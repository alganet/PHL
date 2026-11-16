/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
#include <stdlib.h>   /* getenv(): get_browser()'s CLI user agent */
#include <stdio.h>    /* fopen(): the browscap file php opens at startup */
#if defined(__UNIXES__)
/* usleep(), which uniqid() spends a microsecond in so two ids cannot collide --
 * php's own POSIX-only guarantee. */
#include <unistd.h>
#endif
/*
 * Section:
 *    Language-level builtins: define/defined/constant and the enum
 *    helpers, the rand/random_* family, echo/print/exit, version and
 *    credits, parse_url, compact/extract and import_request_variables.
 *    Registration rows stay in vm.c's aVmFunc[].
 * Status:
 *    Stable.
 */
/*
 * What a "C::K" constant NAME resolved to. php's defined() and constant() ask the same
 * question of the same string and only differ in how they REPORT the answer — defined()
 * turns every miss into `false`, constant() into a catchable Error — so the resolution
 * itself lives here once.
 */
#define VM_CCONST_PLAIN     0 /* no "::" in the name: a global constant, not this form */
#define VM_CCONST_OK        1 /* class and constant found, and visible from here */
#define VM_CCONST_NOCLASS   2 /* the class part names nothing (autoload already tried) */
#define VM_CCONST_NOSCOPE   3 /* self/parent/static named with no class scope active */
#define VM_CCONST_NOCONST   4 /* the class exists but declares no such constant */
#define VM_CCONST_NOACCESS  5 /* it exists but is private/protected out of scope */
#define VM_CCONST_NOPARENT  6 /* `parent` named from a class that has none */
#define VM_CCONST_TRAIT     7 /* a TRAIT constant, which php refuses to hand out through the trait */
/*
 * Split "C::K" and resolve both halves. The class half goes through
 * PH7_VmResolveCallableScope, so `self`/`parent`/`static` (in any case) answer against the live class
 * context and a plain name AUTOLOADS on a miss (php does both here). The constant half
 * is looked up without evaluating anything: an unmaterialized enum case or an on-demand
 * constant initializer must not run just because someone ASKED whether the name exists.
 * The class name is case-insensitive and the constant name is not, exactly as php.
 */
static int VmClassConstLookup(
	ph7_vm *pVm,             /* Target VM */
	const char *zName,       /* Constant name, possibly of the "C::K" form */
	int nLen,                /* zName length */
	ph7_class **ppClass,     /* OUT: resolved class (may be 0) */
	ph7_class_attr **ppAttr, /* OUT: resolved constant (may be 0) */
	int *pSep                /* OUT: offset of the "::" separator */
	)
{
	ph7_class_attr *pAttr;
	ph7_class *pClass;
	int iSep;
	*ppClass = 0;
	*ppAttr = 0;
	for( iSep = 0; iSep + 1 < nLen; iSep++ ){
		if( zName[iSep] == ':' && zName[iSep+1] == ':' ){
			break;
		}
	}
	if( iSep + 1 >= nLen ){
		return VM_CCONST_PLAIN;
	}
	*pSep = iSep;
	pClass = iSep > 0 ? PH7_VmResolveCallableScope(&(*pVm),zName,(sxu32)iSep) : 0;
	if( pClass == 0 ){
		if( iSep > 0 && PH7_VmIsScopeKeyword(zName,(sxu32)iSep) ){
			/* php separates the two ways a keyword can fail to resolve, so tell them
			 * apart here: `parent` inside a class that simply has no parent is a
			 * different sentence from a keyword named with no class scope at all. */
			if( iSep == 6 && SyStrnicmp(zName,"parent",6) == 0
			 && (PH7_VmPeekTopClass(&(*pVm)) || PH7_VmPeekDeclaringClass(&(*pVm))) ){
				return VM_CCONST_NOPARENT;
			}
			return VM_CCONST_NOSCOPE;
		}
		return VM_CCONST_NOCLASS;
	}
	*ppClass = pClass;
	if( iSep + 2 >= nLen ){
		return VM_CCONST_NOCONST; /* "C::" names no constant */
	}
	/* This form names a class CONSTANT or an enum case (hConst), never a property. */
	pAttr = PH7_ClassExtractConstant(pClass,&zName[iSep+2],(sxu32)(nLen - iSep - 2));
	if( pAttr == 0 || (pAttr->iFlags & PH7_CLASS_ATTR_CONSTANT) == 0 ){
		return VM_CCONST_NOCONST;
	}
	if( (pClass->iFlags & PH7_CLASS_TRAIT) != 0 ){
		/* A trait constant belongs to the classes that COMPOSE the trait: php refuses
		 * `constant("T::K")` outright, and answers `defined("T::K")` with false. */
		*ppAttr = pAttr;
		return VM_CCONST_TRAIT;
	}
	if( pAttr->iProtection == PH7_CLASS_PROT_PRIVATE
	 && pAttr->pDeclClass && pAttr->pDeclClass != pClass ){
		/* php does not put a private constant in a SUBCLASS's table at all, so naming it
		 * through the child is not an access denial but a plain miss — `Sub::P` reports
		 * `Undefined constant Sub::P` even from inside the declaring class, and
		 * defined("Sub::P") is false there too. Only the declaring class can answer. */
		return VM_CCONST_NOCONST;
	}
	*ppAttr = pAttr;
	/* php answers by the CALLING scope, the same rule the direct `C::K` access uses:
	 * a private constant is invisible from outside its declaring class even to a
	 * subclass, and a protected one is visible down the hierarchy. */
	if( !PH7_VmClassMemberAccess(&(*pVm),pClass,&pAttr->sName,pAttr->iProtection,FALSE) ){
		return VM_CCONST_NOACCESS;
	}
	return VM_CCONST_OK;
}
/*
 * Raise the Error php raises for a "C::K" name that did not resolve. php prints the class
 * part exactly as the caller WROTE it — `c::Q`, `self::P`, `parent::P` — rather than the
 * canonical class name, so the message quotes the source span. Never called with
 * VM_CCONST_OK or VM_CCONST_PLAIN.
 */
static int VmClassConstError(
	ph7_context *pCtx,      /* Call context */
	int rc,                 /* VmClassConstLookup() verdict */
	const char *zName,      /* The whole "C::K" name */
	int nLen,               /* zName length */
	int iSep,               /* Offset of the "::" */
	ph7_class_attr *pAttr   /* The constant, when one was found */
	)
{
	if( nLen > 0 && zName[0] == '\\' ){
		/* The global-namespace anchor is not part of the name php echoes back: `\C::P`
		 * reports `C::P` (exactly ONE leading backslash goes, the rest stays). */
		zName++;
		nLen--;
		iSep--;
	}
	switch( rc ){
		case VM_CCONST_NOCLASS:
			return PH7_VmThrowException(pCtx,"Error","Class \"%.*s\" not found",iSep,zName);
		case VM_CCONST_NOSCOPE: {
			/* php names the keyword as it folded it, whatever case it was written in. */
			char zKw[8];
			int i;
			for( i = 0 ; i < iSep && i < (int)sizeof(zKw) ; ++i ){
				zKw[i] = (zName[i] >= 'A' && zName[i] <= 'Z') ? (char)(zName[i] + 32) : zName[i];
			}
			return PH7_VmThrowException(pCtx,"Error",
				"Cannot access \"%.*s\" when no class scope is active",i,zKw);
		}
		case VM_CCONST_NOPARENT:
			return PH7_VmThrowException(pCtx,"Error",
				"Cannot access \"parent\" when current class scope has no parent");
		case VM_CCONST_NOACCESS:
			return PH7_VmThrowException(pCtx,"Error","Cannot access %s constant %.*s",
				(pAttr && pAttr->iProtection == PH7_CLASS_PROT_PRIVATE) ? "private" : "protected",
				nLen,zName);
		case VM_CCONST_TRAIT:
			return PH7_VmThrowException(pCtx,"Error",
				"Cannot access trait constant %.*s directly",nLen,zName);
		default:
			break;
	}
	return PH7_VmThrowException(pCtx,"Error","Undefined constant %.*s",nLen,zName);
}
/*
 * bool defined(string $name)
 *  Checks whether a given named constant exists.
 * Parameter:
 *  Name of the desired constant.
 * Return
 *  TRUE if the given constant exists.FALSE otherwise.
 */
PH7_PRIVATE int vm_builtin_defined(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_attr *pAttr;
	ph7_class *pClass;
	const char *zName;
	int nLen = 0;
	int iSep = 0;
	int res = 0;
	if( nArg < 1 ){
		/* Missing constant name,return FALSE */
		ph7_context_throw_error(pCtx,PH7_CTX_NOTICE,"Missing constant name");
		ph7_result_bool(pCtx,0);
		return SXRET_OK;
	}
	/* Extract constant name */
	zName = ph7_value_to_string(apArg[0],&nLen);
	/* Class-constant form "C::K": every miss — unknown class, unknown constant, or one
	 * that is not visible from here — is a plain FALSE, since asking whether a name is
	 * defined is exactly what defined() is for (this used to consult the
	 * global constant table only, so EVERY class constant answered false while
	 * constant() read the same name correctly). */
	if( nLen > 0 ){
		int iRc = VmClassConstLookup(pCtx->pVm,zName,nLen,&pClass,&pAttr,&iSep);
		switch( iRc ){
			case VM_CCONST_PLAIN:
				break;
			case VM_CCONST_OK:
				ph7_result_bool(pCtx,1);
				return SXRET_OK;
			case VM_CCONST_NOSCOPE:
			case VM_CCONST_NOPARENT:
				/* php refuses the question rather than answering it: naming `self` where
				 * no class scope is active is an Error, not a `false`. Every OTHER miss
				 * is a false, so only these two reach the shared thrower. */
				return VmClassConstError(pCtx,iRc,zName,nLen,iSep,pAttr);
			default:
				ph7_result_bool(pCtx,0);
				return SXRET_OK;
		}
	}
	/* Perform the lookup */
	if( PH7_VmConstantFetch(pCtx->pVm,zName,(sxu32)nLen,1) != 0 ){
		/* Already defined */
		res = 1;
	}
	ph7_result_bool(pCtx,res);
	return SXRET_OK;
}
/*
 * Constant expansion callback used by the [define()] function defined
 * below.
 */
PH7_PRIVATE void VmExpandUserConstant(ph7_value *pVal,void *pUserData)
{
	ph7_value *pConstantValue = (ph7_value *)pUserData;
	/* Expand constant value */
	PH7_MemObjStore(pConstantValue,pVal);
}
/*
 * Whether define() or a `const` statement must refuse zName, raising php's warning
 * when it must. php refuses the three keyword constants and __COMPILER_HALT_OFFSET__
 * by spelling, then any name the table already holds; the message names the folded
 * key, namespace part lowercased. A user constant a reused VM's EARLIER run made is
 * not a redefinition: each run is a fresh php request.
 */
PH7_PRIVATE int PH7_VmConstantNameTaken(ph7_vm *pVm,const char *zName,sxu32 nLen)
{
	SyHashEntry *pEntry;
	ph7_constant *pCons = 0;
	const char *zShow = zName;
	if( (nLen == 4 && (SyStrnicmp(zName,"null",4) == 0 || SyStrnicmp(zName,"true",4) == 0))
	 || (nLen == 5 && SyStrnicmp(zName,"false",5) == 0)
	 || (nLen == 24 && SyMemcmp(zName,"__COMPILER_HALT_OFFSET__",24) == 0) ){
		goto Taken;
	}
	pEntry = PH7_VmConstantFetch(pVm,zName,nLen,0);
	if( pEntry == 0 ){
		return 0;
	}
	pCons = (ph7_constant *)pEntry->pUserData;
	if( pCons->bUserDefined && pCons->nRunGen != pVm->nRunGen ){
		return 0;
	}
	if( pCons->zKey ){
		zShow = pCons->zKey;
	}
Taken:
	PH7_VmThrowWarningFmt(pVm,"Constant %.*s already defined, this will be an error in PHP 9",
		(int)nLen,zShow);
	return 1;
}
/*
 * bool define(string $constant_name,expression value)
 *  Defines a named constant at runtime.
 * Parameter:
 *  $constant_name
 *   The name of the constant
 *  $value
 *   Constant value
 * Return:
 *   TRUE on success,FALSE on failure.
 */
PH7_PRIVATE int vm_builtin_define(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zName;  /* Constant name */
	ph7_value *pValue;  /* Duplicated constant value */
	int nLen = 0;       /* Name length */
	sxi32 rc;
	if( nArg < 2 ){
		/* Missing arguments,throw a ntoice and return false */
		ph7_context_throw_error(pCtx,PH7_CTX_NOTICE,"Missing constant name/value pair");
		ph7_result_bool(pCtx,0);
		return SXRET_OK;
	}
	if( !ph7_value_is_string(apArg[0]) && (apArg[0]->iFlags & (MEMOBJ_INT|MEMOBJ_REAL|MEMOBJ_BOOL)) ){
		/* the name is a weak-mode `string`: `define(1, ...)` names the constant "1" */
		PH7_MemObjToString(apArg[0]);
	}
	if( !ph7_value_is_string(apArg[0]) ){
		ph7_context_throw_error(pCtx,PH7_CTX_NOTICE,"Invalid constant name");
		ph7_result_bool(pCtx,0);
		return SXRET_OK;
	}
	/* Extract constant name -- "" included: php defines a constant of that name,
	 * which only constant('') can then read */
	zName = ph7_value_to_string(apArg[0],&nLen);
	/* php's refusals, in its order: a class-constant name throws, the retired third
	 * argument only warns, and a name already taken answers FALSE under a warning
	 * and KEEPS the first value -- engine constants (M_PI, E_ALL) included. */
	{
		int i;
		for( i = 0 ; i + 1 < nLen ; ++i ){
			if( zName[i] == ':' && zName[i+1] == ':' ){
				return PH7_VmThrowException(pCtx,"ValueError",
					"define(): Argument #1 ($constant_name) cannot be a class constant");
			}
		}
	}
	if( nArg > 2 && ph7_value_to_bool(apArg[2]) ){
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Argument #3 ($case_insensitive) is ignored "
			"since declaration of case-insensitive constants is no longer supported");
	}
	if( PH7_VmConstantNameTaken(pCtx->pVm,zName,(sxu32)nLen) ){
		ph7_result_bool(pCtx,0);
		return SXRET_OK;
	}
	/* Duplicate constant value */
	pValue = (ph7_value *)SyMemBackendPoolAlloc(&pCtx->pVm->sAllocator,sizeof(ph7_value));
	if( pValue == 0 ){
		ph7_context_throw_error(pCtx,PH7_CTX_NOTICE,"Cannot register constant due to a memory failure");
		ph7_result_bool(pCtx,0);
		return SXRET_OK;
	}
	/* Initialize the memory object */
	PH7_MemObjInit(pCtx->pVm,pValue);
	/* Register the constant */
	{
		SyString sConsName;
		SyStringInitFromBuf(&sConsName,zName,(sxu32)nLen);
		rc = PH7_VmRegisterConstantEx(pCtx->pVm,&sConsName,VmExpandUserConstant,pValue,
			(SyString *)SySetPeek(&pCtx->pVm->aFiles),0,1);
	}
	if( rc != SXRET_OK ){
		SyMemBackendPoolFree(&pCtx->pVm->sAllocator,pValue);
		ph7_context_throw_error(pCtx,PH7_CTX_NOTICE,"Cannot register constant due to a memory failure");
		ph7_result_bool(pCtx,0);
		return SXRET_OK;
	}
	/* Duplicate constant value */
	PH7_MemObjStore(apArg[1],pValue);
	/* All done,return TRUE */
	ph7_result_bool(pCtx,1);
	return SXRET_OK;
}
/*
 * value constant(string $name)
 *  Returns the value of a constant
 * Parameter
 *  $name
 *    Name of the constant.
 * Return
 *  Constant value or NULL if not defined.
 */
/*
 * Enum method thunks (PHP 8.1). Every enum's synthesized cases()/from()/
 * tryFrom() methods (GenStateCompileEnumMethods, compile.c) forward here with
 * the enum's FQN as a literal first argument — the same forwarder pattern the
 * Generator/Fiber/Reflection builtins use.
 */
/* array __phl_enum_cases(string $enumFqn) — declaration-order case list */
PH7_PRIVATE int vm_builtin_enum_cases(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class_attr **apCase;
	ph7_class *pClass;
	ph7_value *pArray;
	sxu32 n;
	sxi32 rc;
	if( nArg < 1 || (pClass = VmExtractEnumClass(pVm,apArg[0])) == 0 ){
		ph7_result_null(pCtx);
		return SXRET_OK;
	}
	rc = VmEnumMaterializeAll(pVm,pClass);
	if( rc != SXRET_OK ){
		return rc;
	}
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		ph7_result_null(pCtx);
		return SXRET_OK;
	}
	apCase = (ph7_class_attr **)SySetBasePtr(&pClass->aEnumCases);
	for( n = 0 ; n < SySetUsed(&pClass->aEnumCases) ; n++ ){
		ph7_value *pSlot = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,apCase[n]->nIdx);
		if( pSlot ){
			ph7_array_add_elem(pArray,0,pSlot); /* Copies; the object ref is retained */
		}
	}
	ph7_result_value(pCtx,pArray);
	return SXRET_OK;
}
/*
 * php declares from()/tryFrom() as `string|int $value` on the BackedEnum
 * prototype, so the argument arrives in either form and the enum's own backing
 * type decides what happens next -- which is why the refusal is worded against
 * the BACKING type ("must be of type int, string given" for an int-backed enum
 * given "2x") and not against the declared union. php words the union only when
 * the value is neither a string nor an int and the enum is string-backed; the
 * asymmetry is php's own.
 *
 * Everything else is ordinary weak coercion, so an int-backed enum accepts "02"
 * and " 2" as 2, and a string-backed one takes an int (or a bool, or a
 * non-lossy float) through the INT arm first: S::from(1.0) looks for "1", not
 * "1.0", and S::from(false) for "0". A LOSSY float and a null are php
 * DEPRECATIONS, so PH7_IntArgResolve refuses them (the scope policy scope policy) with the
 * TypeError php will eventually raise.
 */
static sxi32 VmEnumCoerceNeedle(ph7_context *pCtx,ph7_class *pClass,ph7_value *pArg,
	ph7_value *pOut)
{
	int bStrBacked = pClass->nEnumBacking != MEMOBJ_INT;
	sxi64 iVal = 0;
	sxi32 rc;
	PH7_MemObjInit(pCtx->pVm,pOut);
	if( ph7_value_is_string(pArg) && bStrBacked ){
		PH7_MemObjLoad(pArg,pOut);
		return SXRET_OK;
	}
	/* A native method's own name is already qualified ("I2::from"). */
	rc = PH7_IntArgResolve(pCtx,pArg,ph7_function_name(pCtx),1,"$value",
		bStrBacked ? "string|int" : "int",&iVal);
	if( rc != PH7_OK ){
		return rc;
	}
	if( bStrBacked ){
		char zNum[32];
		int nNum = SyBufferFormat(zNum,sizeof(zNum),"%qd",iVal);
		PH7_MemObjStringAppend(pOut,zNum,(sxu32)nNum);
	}else{
		pOut->x.iVal = iVal;
		MemObjSetType(pOut,MEMOBJ_INT);
	}
	return SXRET_OK;
}
/* Shared scan for from()/tryFrom(): return the slot of the case whose backing
 * value equals *pNeedle (already coerced to the backing type), or 0 on miss. */
static ph7_value * VmEnumFindCaseByValue(ph7_vm *pVm,ph7_class *pClass,ph7_value *pNeedle)
{
	ph7_class_attr **apCase = (ph7_class_attr **)SySetBasePtr(&pClass->aEnumCases);
	sxu32 n;
	for( n = 0 ; n < SySetUsed(&pClass->aEnumCases) ; n++ ){
		ph7_value *pVal = VmEnumCaseBackingValue(pVm,apCase[n]);
		int bMatch = 0;
		if( pVal ){
			if( pClass->nEnumBacking == MEMOBJ_INT ){
				bMatch = (pNeedle->iFlags & MEMOBJ_INT) && pVal->x.iVal == pNeedle->x.iVal;
			}else{
				bMatch = (pNeedle->iFlags & MEMOBJ_STRING)
					&& SyBlobLength(&pVal->sBlob) == SyBlobLength(&pNeedle->sBlob)
					&& SyMemcmp(SyBlobData(&pVal->sBlob),SyBlobData(&pNeedle->sBlob),
						SyBlobLength(&pNeedle->sBlob)) == 0;
			}
		}
		if( bMatch ){
			return (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,apCase[n]->nIdx);
		}
	}
	return 0;
}
/* static from(int|string $value) / static tryFrom(int|string $value) */
static int VmEnumFromCommon(ph7_context *pCtx,int nArg,ph7_value **apArg,int bTry)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class *pClass;
	ph7_value *pFound;
	ph7_value sNeedle;
	sxi32 rc;
	if( nArg < 2 || (pClass = VmExtractEnumClass(pVm,apArg[0])) == 0 ){
		ph7_result_null(pCtx);
		return SXRET_OK;
	}
	/* php checks the argument's type before the cases are made */
	rc = VmEnumCoerceNeedle(pCtx,pClass,apArg[1],&sNeedle);
	if( rc != SXRET_OK ){
		PH7_MemObjRelease(&sNeedle);
		return rc;
	}
	rc = VmEnumMaterialize(pVm,pClass);
	if( rc != SXRET_OK ){
		PH7_MemObjRelease(&sNeedle);
		return rc;
	}
	pFound = VmEnumFindCaseByValue(pVm,pClass,&sNeedle);
	if( pFound ){
		ph7_result_value(pCtx,pFound);
		PH7_MemObjRelease(&sNeedle);
		return SXRET_OK;
	}
	if( bTry ){
		ph7_result_null(pCtx);
		PH7_MemObjRelease(&sNeedle);
		return SXRET_OK;
	}
	if( pClass->nEnumBacking == MEMOBJ_INT ){
		char zVal[32];
		SyBufferFormat(zVal,sizeof(zVal),"%qd",sNeedle.x.iVal);
		rc = PH7_VmThrowException(pCtx,"ValueError",
			"%s is not a valid backing value for enum %z",zVal,&pClass->sDisp);
	}else{
		rc = PH7_VmThrowException(pCtx,"ValueError",
			"\"%.*s\" is not a valid backing value for enum %z",
			(int)SyBlobLength(&sNeedle.sBlob),(const char *)SyBlobData(&sNeedle.sBlob),
			&pClass->sDisp);
	}
	PH7_MemObjRelease(&sNeedle);
	return rc;
}
PH7_PRIVATE int vm_builtin_enum_from(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return VmEnumFromCommon(pCtx,nArg,apArg,FALSE);
}
PH7_PRIVATE int vm_builtin_enum_tryfrom(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return VmEnumFromCommon(pCtx,nArg,apArg,TRUE);
}
/*
 * bool enum_exists(string $enum, bool $autoload = true)
 *  TRUE only for a declared enum (PHP 8.1); a plain class/interface is FALSE.
 *
 * $autoload was declared and never read: VmExtractEnumClass resolves through
 * PH7_VmExtractClass, which always asks the autoloader, so `enum_exists($n,false)`
 * ran the loader anyway. That is the one spelling a program uses to ask "is this
 * already loaded" WITHOUT paying for a load, and its whole point is the refusal.
 */
PH7_PRIVATE int vm_builtin_enum_exists(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class *pClass = 0;
	if( nArg > 0 ){
		if( nArg >= 2 && !ph7_value_to_bool(apArg[1]) ){
			/* Declared-only lookup: probe the class table directly, then filter
			 * the same-name chain down to an enum exactly as VmExtractEnumClass does. */
			const char *zName;
			int nLen;
			sxu32 nName;
			zName = ph7_value_to_string(apArg[0],&nLen);
			nName = (sxu32)nLen;
			PH7_VmClassNameAnchor(&zName,&nName);
			if( nName > 0 ){
				SyHashEntry *pEntry = PH7_VmClassEntry(pCtx->pVm,zName,nName);
				if( pEntry ){
					pClass = (ph7_class *)pEntry->pUserData;
					while( pClass && (pClass->iFlags & PH7_CLASS_ENUM) == 0 ){
						pClass = pClass->pNextName;
					}
				}
			}
		}else{
			pClass = VmExtractEnumClass(pCtx->pVm,apArg[0]);
		}
	}
	ph7_result_bool(pCtx,pClass != 0);
	return SXRET_OK;
}
PH7_PRIVATE int vm_builtin_constant(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SyHashEntry *pEntry;
	ph7_constant *pCons;
	const char *zName; /* Constant name */
	ph7_value sVal;    /* Constant value */
	int nLen;
	if( nArg > 0 && !ph7_value_is_string(apArg[0]) && (apArg[0]->iFlags & (MEMOBJ_INT|MEMOBJ_REAL|MEMOBJ_BOOL)) ){
		PH7_MemObjToString(apArg[0]);   /* weak-mode `string $name` */
	}
	if( nArg < 1 || !ph7_value_is_string(apArg[0]) ){
		/* Invallid argument,return NULL */
		ph7_context_throw_error(pCtx,PH7_CTX_NOTICE,"Missing/Invalid constant name");
		ph7_result_null(pCtx);
		return SXRET_OK;
	}
	/* Extract the constant name */
	zName = ph7_value_to_string(apArg[0],&nLen);
	/* Class-constant form "C::K" (band A #4): resolve the class — interfaces
	 * included — and read the mounted constant slot; php throws a catchable
	 * Error for an unknown class or constant (pre-fix this path warned
	 * "Undefined constant" and returned NULL without ever looking at the
	 * class). The resolution is defined()'s: it also answers `self`/`parent`/`static`
	 * against the live class scope and refuses a constant that is not VISIBLE from
	 * here — both of which this used to walk straight past, so a `private const` was
	 * readable from anywhere through the string form while the direct `C::K` access
	 * threw. */
	{
		ph7_class_attr *pAttr = 0;
		ph7_class *pClass = 0;
		int iSep = 0;
		int iRc = VmClassConstLookup(pCtx->pVm,zName,nLen,&pClass,&pAttr,&iSep);
		if( iRc != VM_CCONST_PLAIN ){
			if( iRc != VM_CCONST_OK ){
				return VmClassConstError(pCtx,iRc,zName,nLen,iSep,pAttr);
			}
			if( pAttr->nIdx == SXU32_HIGH ){
				/* Unmaterialized: enum case → materialize THAT singleton (php's
				 * zend_get_class_constant_ex updates the one constant it fetches;
				 * only the opcode's access updates the whole class, so a broken
				 * sibling case does not throw here); plain constant → run its
				 * initializer. Unlike defined(), reading the value has to force
				 * this. */
				sxi32 rcEnum;
				sxi8 bSaveVisits = pCtx->pVm->bConstFetchVisits;
				/* php fetches it through zend_get_class_constant_ex, which marks it
				 * visited first: a cycle back to it is seen at once (the opcode's
				 * access is evaluated once more before that) */
				pCtx->pVm->bConstFetchVisits = 1;
				if( pAttr->iFlags & PH7_CLASS_ATTR_ENUMCASE ){
					rcEnum = VmEnumMaterializeCase(pCtx->pVm,pClass,pAttr);
				}else{
					rcEnum = VmClassConstEvalOnDemand(pCtx->pVm,pClass,pAttr);
				}
				pCtx->pVm->bConstFetchVisits = bSaveVisits;
				if( rcEnum != SXRET_OK ){
					return rcEnum;
				}
			}
			{
				ph7_value *pValue = (ph7_value *)PH7_MemObjAt(&pCtx->pVm->aMemObj,pAttr->nIdx);
				if( pValue ){
					if( SySetUsed(&pAttr->aAttrs) > 0 ){
						/* #[\Deprecated] warns through constant() too (php) */
						VmDeprecatedConstNotice(pCtx->pVm,pClass,pAttr);
					}
					ph7_result_value(pCtx,pValue);
					return SXRET_OK;
				}
			}
			/* Declared but with no slot to read: the same dead end the pre-fix code
			 * fell through to. */
			return VmClassConstError(pCtx,VM_CCONST_NOCONST,zName,nLen,iSep,pAttr);
		}
	}
	/* Perform the query */
	pEntry = PH7_VmConstantFetch(pCtx->pVm,zName,(sxu32)nLen,1);
	if( pEntry == 0 ){
		/* php 8: a catchable Error, not a notice + NULL (band A #4) */
		return PH7_VmThrowException(pCtx,"Error",
			"Undefined constant \"%.*s\"",nLen,zName);
	}
	PH7_MemObjInit(pCtx->pVm,&sVal);
	/* Point to the structure that describe the constant */
	pCons = (ph7_constant *)SyHashEntryGetUserData(pEntry);
	/* Extract constant value by calling it's associated callback
	 * (emits the #[\Deprecated] notice first when attributed, php) */
	VmExpandConstantWithNotice(pCtx->pVm,pCons,&sVal);
	/* Return that value */
	ph7_result_value(pCtx,&sVal);
	/* Cleanup */
	PH7_MemObjRelease(&sVal);
	return SXRET_OK;
}
/*
 * Hash walker callback used by the [get_defined_constants()] function defined
 * below. php's answer is a MAP -- the constant's name is the KEY and its VALUE
 * is the element -- which is what makes `get_defined_constants()['PHP_EOL']`
 * the documented way to read one. PHL used to answer a LIST of names, so every
 * such lookup was an `Undefined array key` and NULL, and `in_array($n, $c)`
 * answered where php wants `isset($c[$n])`: the array had the right length and
 * the wrong shape.
 */
static int VmHashConstStep(SyHashEntry *pEntry,void *pUserData)
{
	/* SNAPSHOT ONLY -- nothing is expanded during the walk. A `const` whose
	 * initializer is a bytecode program runs USER CODE when it expands, and user
	 * code can `define()`: that grows hConstant while SyHashForEach is holding a
	 * fixed entry count, and the walk then runs off the end of the bucket chain
	 * (a segfault, reproducible from a const initializer that constructs an
	 * object whose __construct defines a constant). Collect first, expand after. */
	SySet *pOut = (SySet *)pUserData;
	if( pEntry == 0 || pEntry->pUserData == 0 ){
		return SXRET_OK;
	}
	SySetPut(pOut,(const void *)&pEntry);
	return SXRET_OK;
}
/*
 * Add one snapshotted constant to the answer, under its name.
 */
static sxi32 VmConstDumpEntry(ph7_value *pTarget,SyHashEntry *pEntry)
{
	ph7_constant *pCons = (ph7_constant *)pEntry->pUserData;
	ph7_value sName,sVal;
	sxi32 rc;
	/* Prepare the constant name for insertion */
	PH7_MemObjInitFromString(pTarget->pVm,&sName,0);
	/* ...under the spelling it was DECLARED with. The entry KEY is the folded
	 * one hConstant matches on (PH7_VmConstantFetch); php lists `Aa\Bb\DEE`. */
	PH7_MemObjStringAppend(&sName,SyStringData(&pCons->sName),SyStringLength(&pCons->sName));
	/* ...and its VALUE, through the SAME evaluate-once path an ordinary read
	 * takes -- so a `const C = new Foo();` reported here is the object the
	 * program itself sees, not a second one. The `#[\Deprecated]` NOTICE is what
	 * is skipped (VmExpandConstantOnce rather than …WithNotice): describing a
	 * constant is not reading one, and php raises nothing here either. */
	PH7_MemObjInit(pTarget->pVm,&sVal);
	rc = VmExpandConstantOnce(pTarget->pVm,pCons,&sVal);
	if( rc == SXRET_OK ){
		ph7_array_add_elem(pTarget,&sName,&sVal); /* Will make its own copy */
	}
	PH7_MemObjRelease(&sVal);
	PH7_MemObjRelease(&sName);
	return rc;
}
/*
 * array get_defined_constants(bool $categorize = false)
 *  Returns an associative array with the names AND VALUES of all defined
 *  constants.
 * Parameters
 *  $categorize
 *   TRUE groups the map one level deeper, by the extension each constant
 *   belongs to. This engine has no extension partition (the same limitation
 *   ReflectionFunction::getExtensionName() records), so it answers php's two
 *   buckets it CAN tell apart: `user` for everything a script defined with
 *   define()/const, and `Core` for the engine's own -- where php would spread
 *   the latter over standard/date/pcre/json/… as well.
 * Returns
 *  The constants currently defined, name => value.
 */
/*
 * One category of get_defined_constants(true): the constants ONE extension
 * registers that this build actually has, expanded in php's own registration
 * order. Answers 0 while it is filling; a raising initializer stops the walk
 * the way the flat pass does.
 */
typedef struct VmConstBucket VmConstBucket;
struct VmConstBucket {
	ph7_vm *pVm;
	ph7_value *pOut;
	sxi32 rc;
};
static int VmConstBucketStep(const char *zName,int nName,void *pData)
{
	VmConstBucket *p = (VmConstBucket *)pData;
	SyHashEntry *pEntry;
	if( !PH7_VmInternalNameExists(p->pVm,PH7_EXT_KIND_CONST,zName,nName) ){
		return 0;
	}
	pEntry = PH7_VmConstantFetch(p->pVm,zName,(sxu32)nName,1);
	if( pEntry == 0 ){
		return 0;
	}
	p->rc = VmConstDumpEntry(p->pOut,pEntry);
	return p->rc == SXRET_OK ? 0 : 1;
}
PH7_PRIVATE int vm_builtin_get_defined_constants(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_value *pArray,*pAll,*pUser = 0;
	ph7_value *apBucket[PH7_EXT_MAX];   /* one per extension; filled below when categorizing */
	SySet aSnap;
	SyHashEntry **apEntry;
	sxu32 n,nSnap;
	int iExt,nExt = 0;
	int bCategorize = nArg > 0 && ph7_value_to_bool(apArg[0]);
	for( iExt = 0 ; iExt < PH7_EXT_MAX ; ++iExt ){
		apBucket[iExt] = 0;
	}
	/* Create the array first*/
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		/* Return NULL */
		ph7_result_null(pCtx);
		return SXRET_OK;
	}
	pAll = pArray;
	if( bCategorize ){
		/* php's categories are the extensions, in the order get_loaded_extensions()
		 * lists them and each in its OWN registration order, with `user` last --
		 * and php OMITS a category with nothing in it. Before this engine had an
		 * extension partition all 1314 answers sat under a single `Core`.
		 *
		 * The per-extension pass runs first so that each bucket is in php's
		 * order; the table walk that follows only has to place what the
		 * partition has no row for, which rides with Core. */
		nExt = PH7_VmExtensionCount();
		if( nExt > PH7_EXT_MAX ){
			nExt = PH7_EXT_MAX;
		}
		for( iExt = 0 ; iExt < nExt ; ++iExt ){
			apBucket[iExt] = PH7_VmExtensionAvailable(iExt) ? ph7_context_new_array(pCtx) : 0;
		}
		pUser = ph7_context_new_array(pCtx);
		pAll = apBucket[PH7_EXT_CORE];
		if( pAll == 0 || pUser == 0 ){
			ph7_result_null(pCtx);
			return SXRET_OK;
		}
		for( iExt = 0 ; iExt < nExt ; ++iExt ){
			VmConstBucket sBucket;
			if( apBucket[iExt] == 0 ){
				continue;
			}
			sBucket.pVm = pCtx->pVm;
			sBucket.pOut = apBucket[iExt];
			sBucket.rc = SXRET_OK;
			pCtx->pVm->bConstEnum++;
			PH7_VmExtWalk(iExt,PH7_EXT_KIND_CONST,VmConstBucketStep,&sBucket);
			pCtx->pVm->bConstEnum--;
			if( sBucket.rc != SXRET_OK ){
				return sBucket.rc;
			}
		}
	}
	/* Snapshot the table, then expand: expanding runs user code, which may
	 * define() and grow the table under the walk (see VmHashConstStep). The
	 * walk runs tail to head: hConstant head-pushes, so a forward walk listed
	 * the newest constant first where php lists them in definition order. */
	SySetInit(&aSnap,&pCtx->pVm->sAllocator,sizeof(SyHashEntry *));
	SyHashForEachReverse(&pCtx->pVm->hConstant,VmHashConstStep,&aSnap);
	apEntry = (SyHashEntry **)SySetBasePtr(&aSnap);
	nSnap = SySetUsed(&aSnap);
	/* Describing the table is not READING its entries: php's deprecated constants
	 * report when a program names one, and get_defined_constants() lists them in
	 * silence. */
	pCtx->pVm->bConstEnum++;
	for( n = 0 ; n < nSnap ; ++n ){
		ph7_constant *pCons = (ph7_constant *)apEntry[n]->pUserData;
		sxi32 rcExp;
		if( bCategorize && !pCons->bUserDefined
		 && PH7_VmExtHasName(PH7_EXT_KIND_CONST,SyStringData(&pCons->sName),
				(int)SyStringLength(&pCons->sName)) ){
			/* the per-extension pass already placed it -- asked by its DECLARED
			 * name, which is what the table holds: the key folds a namespace
			 * (`dom\INDEX_SIZE_ERR`), and every Dom\ constant was listed twice */
			continue;
		}
		rcExp = VmConstDumpEntry(pUser && pCons->bUserDefined ? pUser : pAll,apEntry[n]);
		if( rcExp != SXRET_OK ){
			/* An initializer raised while being described: stop, exactly as any
			 * other builtin does when the php it invoked did not return.
			 * Carrying on would run every LATER initializer past a throw that has
			 * already been landed. */
			pCtx->pVm->bConstEnum--;
			SySetRelease(&aSnap);
			return rcExp;
		}
	}
	pCtx->pVm->bConstEnum--;
	SySetRelease(&aSnap);
	if( bCategorize ){
		for( iExt = 0 ; iExt < nExt ; ++iExt ){
			if( apBucket[iExt] == 0 ){
				continue;
			}
			if( ph7_array_count(apBucket[iExt]) > 0 ){
				ph7_array_add_strkey_elem(pArray,PH7_VmExtensionName(iExt),apBucket[iExt]);
			}
			ph7_context_release_value(pCtx,apBucket[iExt]);
		}
		if( ph7_array_count(pUser) > 0 ){
			ph7_array_add_strkey_elem(pArray,"user",pUser);
		}
		ph7_context_release_value(pCtx,pUser);
	}
	/* Return the created array */
	ph7_result_value(pCtx,pArray);
	return SXRET_OK;
}
/* Output buffering builtins moved to vm_builtin_ob.c */
/*
 * Section:
 *  Random numbers/string generators.
 * Status:
 *    Stable.
 */
/*
 * Generate a random 32-bit unsigned integer.
 * PH7 uses its own private PRNG (the SQLite3-derived RC4 generator
 * implemented in src/sx/sxrand.c).
 */
PH7_PRIVATE sxu32 PH7_VmRandomNum(ph7_vm *pVm)
{
	sxu32 iNum;
	SyRandomness(&pVm->sPrng,(void *)&iNum,sizeof(sxu32));
	return iNum;
}
/*
 * The MT19937 generator that backs PHP's rand()/mt_rand() family. It is kept
 * separate from the RC4 SyRandomness above so that srand()/mt_srand() give
 * userland PHP's reproducible sequence without perturbing the engine's internal
 * entropy (object ids, uniqid, quicksort pivots stay on the RC4 generator, as
 * they are in PHP too — srand does not touch those).
 */
/*
 * Reset the MT19937 state to a 32-bit seed (PHP truncates its int seed likewise).
 */
PH7_PRIVATE void PH7_VmMtSrand(ph7_vm *pVm,sxu32 nSeed,int bLegacyTwist)
{
	SyMT19937Seed(&pVm->sMt,nSeed,bLegacyTwist);
	pVm->mtSeeded = TRUE;
}
/*
 * Draw the next full 32-bit MT19937 word, seeding lazily from the OS CSPRNG on
 * first use exactly as PHP auto-seeds when rand()/mt_rand() runs before srand().
 */
PH7_PRIVATE sxu32 PH7_VmMtRand(ph7_vm *pVm)
{
	if( !pVm->mtSeeded ){
		sxu32 nSeed;
		if( SyOSCSPRNG((void *)&nSeed,sizeof(nSeed)) != SXRET_OK ){
			/* No OS entropy source: fall back to the RC4 generator's output. */
			nSeed = PH7_VmRandomNum(pVm);
		}
		/* An un-seeded generator is php's default one, never MT_RAND_PHP. */
		SyMT19937Seed(&pVm->sMt,nSeed,FALSE);
		pVm->mtSeeded = TRUE;
	}
	return SyMT19937Next(&pVm->sMt);
}
/*
 * Map a full 32-bit draw uniformly into [0,uMax] (uMax is the range width, i.e.
 * max-min). Rejection sampling against the largest unbiased ceiling, matching
 * PHP's php_random_range32().
 */
static sxu32 VmMtRange32(ph7_vm *pVm,sxu32 uMax)
{
	sxu32 result,limit;
	result = PH7_VmMtRand(pVm);
	/* Whole 32-bit domain: no scaling needed. */
	if( uMax == 0xFFFFFFFFU ){
		return result;
	}
	/* Make the range inclusive of max. */
	uMax++;
	/* Powers of two are unbiased under a plain mask. */
	if( (uMax & (uMax - 1)) == 0 ){
		return result & (uMax - 1);
	}
	/* Ceiling under which 0xFFFFFFFF % uMax == 0; discard draws above it. */
	limit = 0xFFFFFFFFU - (0xFFFFFFFFU % uMax) - 1;
	while( result > limit ){
		result = PH7_VmMtRand(pVm);
	}
	return result % uMax;
}
/*
 * 64-bit-wide range: assemble two draws (high word first, as PHP does) and
 * reject-sample. Matches PHP's php_random_range64().
 */
static sxu64 VmMtRange64(ph7_vm *pVm,sxu64 uMax)
{
	sxu64 result,limit;
	/* First draw fills the low word, second draw the high word — order is
	 * significant and matches php's php_random_range64() assembly. */
	result = (sxu64)PH7_VmMtRand(pVm);
	result |= (sxu64)PH7_VmMtRand(pVm) << 32;
	if( uMax == 0xFFFFFFFFFFFFFFFFULL ){
		return result;
	}
	uMax++;
	if( (uMax & (uMax - 1)) == 0 ){
		return result & (uMax - 1);
	}
	limit = 0xFFFFFFFFFFFFFFFFULL - (0xFFFFFFFFFFFFFFFFULL % uMax) - 1;
	while( result > limit ){
		result = (sxu64)PH7_VmMtRand(pVm);
		result |= (sxu64)PH7_VmMtRand(pVm) << 32;
	}
	return result % uMax;
}
/*
 * Return a value uniformly in the inclusive range [iMin,iMax]. The caller
 * guarantees iMin <= iMax. Mirrors PHP's php_mt_rand_range(): a range that fits
 * in 32 bits takes the 32-bit path, a wider one the 64-bit path.
 */
PH7_PRIVATE sxi64 PH7_VmMtRandRange(ph7_vm *pVm,sxi64 iMin,sxi64 iMax)
{
	sxu64 uMax = (sxu64)iMax - (sxu64)iMin;
	if( uMax > 0xFFFFFFFFULL ){
		return (sxi64)(VmMtRange64(pVm,uMax) + (sxu64)iMin);
	}
	return (sxi64)((sxu64)VmMtRange32(pVm,(sxu32)uMax) + (sxu64)iMin);
}
/*
 * Generate a random string (English Alphabet) of length nLen.
 * Note that the generated string is NOT null terminated.
 * PH7 uses its own private PRNG (the SQLite3-derived RC4 generator
 * implemented in src/sx/sxrand.c).
 */
PH7_PRIVATE void PH7_VmRandomString(ph7_vm *pVm,char *zBuf,int nLen)
{
	static const char zBase[] = {"abcdefghijklmnopqrstuvwxyz"}; /* English Alphabet */
	int i;
	/* Generate a binary string first */
	SyRandomness(&pVm->sPrng,zBuf,(sxu32)nLen);
	/* Turn the binary string into english based alphabet */
	for( i = 0 ; i < nLen ; ++i ){
		 zBuf[i] = zBase[zBuf[i] % (sizeof(zBase)-1)];
	 }
}
/*
 * int rand()
 * int mt_rand()
 * int rand(int $min,int $max)
 * int mt_rand(int $min,int $max)
 *  Generate a random (unsigned 32-bit) integer.
 * Parameter
 *  $min
 *    The lowest value to return (default: 0)
 *  $max
 *   The highest value to return (default: getrandmax())
 * Return
 *   A pseudo random value between min (or 0) and max (or getrandmax(), inclusive).
 * Note:
 *  PH7 use it's own private PRNG which is based on the one used
 *  by te SQLite3 library.
 */
PH7_PRIVATE int vm_builtin_rand(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SyString *pName = &pCtx->pFunc->sName;
	int bMt = (pName->nByte == sizeof("mt_rand")-1
		&& SyMemcmp(pName->zString,"mt_rand",sizeof("mt_rand")-1) == 0);
	/* php accepts exactly 0 or exactly 2 arguments (min,max); 1 or 3+ is an
	 * ArgumentCountError. The central arity table can't express "0 or 2", so
	 * it is enforced here (was a silent wrong result for the raw draw). */
	if( nArg == 1 || nArg > 2 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"%z() expects exactly 2 arguments, %d given",
			pName, nArg
			);
	}
	if( nArg == 2 ){
		sxi64 iMin,iMax;
		/* Signed 64-bit endpoints: the old unsigned math wrapped negative
		 * ranges to huge positives (rand(-10,-1) -> ~4e9) and mis-handled
		 * min==max. */
		iMin = ph7_value_to_int64(apArg[0]);
		iMax = ph7_value_to_int64(apArg[1]);
		if( iMin > iMax ){
			if( bMt ){
				/* mt_rand() is strict: php throws a catchable ValueError. */
				return PH7_VmThrowException(pCtx,
					"ValueError",
					"mt_rand(): Argument #2 ($max) must be greater than or equal to argument #1 ($min)"
					);
			}
			/* rand() swaps the bounds for backward compatibility (php keeps
			 * this quirk; only mt_rand() rejects a reversed range). */
			{ sxi64 iTmp = iMin; iMin = iMax; iMax = iTmp; }
		}
		if( pCtx->pVm->sMt.bLegacyTwist ){
			/* MT_RAND_PHP is a whole generator, mapping included: php keeps its old
			 * RAND_RANGE_BADSCALING here — a 31-bit draw scaled through a double,
			 * which is biased and is exactly what the recorded sequence a caller
			 * asked for was produced with. */
			double rNum = (double)(PH7_VmMtRand(pCtx->pVm) >> 1);
			double rSpan = (double)iMax - (double)iMin + 1.0;
			/* php's own arithmetic, types included: the product lands in an
			 * unsigned 64-bit result, so a span wider than the SIGNED range keeps
			 * its value and wraps around the minimum rather than saturating. The
			 * product is never negative (the span is at least 1, the fraction at
			 * least 0), so the unsigned conversion is total. */
			sxu64 uOut = (sxu64)iMin + (sxu64)(rSpan * (rNum / (2147483647.0 + 1.0)));
			ph7_result_int64(pCtx,(sxi64)uOut);
			return SXRET_OK;
		}
		/* MT19937-backed uniform draw over [iMin,iMax], bit-for-bit as php. */
		ph7_result_int64(pCtx,PH7_VmMtRandRange(pCtx->pVm,iMin,iMax));
		return SXRET_OK;
	}
	/* No-argument form: a 31-bit value in [0, mt_getrandmax()]. php returns
	 * php_mt_rand() >> 1 for the bare draw (the full 32-bit word feeds the
	 * range form above, but the bare form drops the low bit). */
	ph7_result_int64(pCtx,(sxi64)(PH7_VmMtRand(pCtx->pVm) >> 1));
	return SXRET_OK;
}
/*
 * int getrandmax(void)
 * int mt_getrandmax(void)
 * int rc4_getrandmax(void)
 *   Show largest possible random value
 * Return
 *  The largest possible random value returned by rand()/mt_rand(): php's
 *  MT19937 backing makes this 2^31-1 (2147483647) for both.
 */
PH7_PRIVATE int vm_builtin_getrandmax(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); /* cc warning */
	SXUNUSED(apArg);
	/* php: PHP_MT_RAND_MAX == (1<<31)-1; bare rand()/mt_rand() draw >> 1 lands
	 * exactly in [0, this]. */
	ph7_result_int64(pCtx,2147483647);
	return SXRET_OK;
}
/*
 * string rand_str()
 * string rand_str(int $len)
 *  Generate a random string (English alphabet).
 * Parameter
 *  $len
 *    Length of the desired string (default: 16,Min: 1,Max: 1024)
 * Return
 *   A pseudo random string.
 * Note:
 *  PH7 use it's own private PRNG which is based on the one used
 *  by te SQLite3 library.
 *  This function is a symisc extension.
 */
PH7_PRIVATE int vm_builtin_rand_str(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zString[1024];
	int iLen = 0x10;
	if( nArg > 0 ){
		/* Get the desired length */
		iLen = ph7_value_to_int(apArg[0]);
		if( iLen < 1 || iLen > 1024 ){
			/* Default length */
			iLen = 0x10;
		}
	}
	/* Generate the random string */
	PH7_VmRandomString(pCtx->pVm,zString,iLen);
	/* Return the generated string */
	ph7_result_string(pCtx,zString,iLen); /* Will make it's own copy */
	return SXRET_OK;
}
/*
 * Reject non-numeric values (array/object/resource and non-numeric strings)
 * the same way intdiv() does. Returns SXRET_OK if the value is acceptable as
 * an int (PHP coerces float and numeric string silently).
 */
static int VmRandomCheckIntArg(ph7_context *pCtx,ph7_value *pArg,const char *zFunc,int iArgPos,const char *zParamName)
{
	char zGiven[64];
	if( ph7_value_is_array(pArg) || ph7_value_is_object(pArg)
		|| ph7_value_is_resource(pArg) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"%s(): Argument #%d (%s) must be of type int, %s given",
			zFunc,iArgPos,zParamName,
			VmValueGivenName(pArg,zGiven,sizeof(zGiven))
			);
	}
	if( ph7_value_is_string(pArg) ){
		int len;
		const char *zStr = ph7_value_to_string(pArg, &len);
		if( SyStrIsNumeric(zStr, (sxu32)len, 0, 0) != SXRET_OK ){
			return PH7_VmThrowException(pCtx,
				"TypeError",
				"%s(): Argument #%d (%s) must be of type int, string given",
				zFunc,iArgPos,zParamName
				);
		}
	}
	return SXRET_OK;
}
/*
 * int random_int(int $min, int $max)
 *  Generate a cryptographically secure pseudo-random integer in [$min, $max].
 *  Mirrors PHP 7.0+ random_int(). Uses the OS CSPRNG via SyOSCSPRNG().
 *  Distribution is uniform via rejection sampling against the smallest
 *  power-of-two mask covering the range.
 */
PH7_PRIVATE int vm_builtin_random_int(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	sxi64 iMin,iMax;
	sxu64 uRange,uMask,uResult;
	unsigned int nAttempt;
	int rc;
	if( nArg != 2 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"random_int() expects exactly 2 arguments, %d given",
			nArg
			);
	}
	rc = VmRandomCheckIntArg(pCtx,apArg[0],"random_int",1,"$min");
	if( rc != SXRET_OK ){ return rc; }
	rc = VmRandomCheckIntArg(pCtx,apArg[1],"random_int",2,"$max");
	if( rc != SXRET_OK ){ return rc; }
	iMin = ph7_value_to_int64(apArg[0]);
	iMax = ph7_value_to_int64(apArg[1]);
	if( iMin > iMax ){
		return PH7_VmThrowException(pCtx,
			"ValueError",
			"random_int(): Argument #1 ($min) must be less than or equal to argument #2 ($max)"
			);
	}
	if( iMin == iMax ){
		ph7_result_int64(pCtx,iMin);
		return SXRET_OK;
	}
	uRange = (sxu64)iMax - (sxu64)iMin;
	uMask = uRange;
	uMask |= uMask >> 1;
	uMask |= uMask >> 2;
	uMask |= uMask >> 4;
	uMask |= uMask >> 8;
	uMask |= uMask >> 16;
	uMask |= uMask >> 32;
	uResult = 0;
	for( nAttempt = 0 ; nAttempt < 50 ; ++nAttempt ){
		/* Always draw a full 8 bytes so endianness of the cast doesn't matter
		 * (a 4-byte fill into a sxu64 would land in the high half on big-endian
		 * and the low-half mask would always read 0). */
		sxu64 uDraw;
		if( SyOSCSPRNG(&uDraw,sizeof(uDraw)) != SXRET_OK ){
			return PH7_VmThrowException(pCtx,
				"Random\\RandomException",
				"Cannot gather sufficient random data"
				);
		}
		uDraw &= uMask;
		if( uDraw <= uRange ){
			uResult = uDraw;
			break;
		}
	}
	if( nAttempt >= 50 ){
		return PH7_VmThrowException(pCtx,
			"Random\\RandomException",
			"Cannot gather sufficient random data"
			);
	}
	ph7_result_int64(pCtx,(sxi64)((sxu64)iMin + uResult));
	return SXRET_OK;
}
/*
 * string random_bytes(int $length)
 *  Generate $length cryptographically secure random bytes via SyOSCSPRNG().
 *  Mirrors PHP 7.0+ random_bytes().
 */
PH7_PRIVATE int vm_builtin_random_bytes(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	sxi64 iLen;
	unsigned char zStack[256];
	void *pBuf;
	int rc;
	int bHeap = 0;
	if( nArg != 1 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"random_bytes() expects exactly 1 argument, %d given",
			nArg
			);
	}
	rc = VmRandomCheckIntArg(pCtx,apArg[0],"random_bytes",1,"$length");
	if( rc != SXRET_OK ){ return rc; }
	iLen = ph7_value_to_int64(apArg[0]);
	if( iLen < 1 ){
		return PH7_VmThrowException(pCtx,
			"ValueError",
			"random_bytes(): Argument #1 ($length) must be greater than 0"
			);
	}
	/* The PH7 allocator and ph7_result_string both take sxu32/int sizes,
	 * so we can't honor a length above 2 GiB. Reject early rather than
	 * silently truncating via the (sxu32) cast below. */
	if( iLen > 0x7FFFFFFF ){
		return PH7_VmThrowException(pCtx,
			"ValueError",
			"random_bytes(): Argument #1 ($length) is too large"
			);
	}
	if( iLen <= (sxi64)sizeof(zStack) ){
		pBuf = zStack;
	}else{
		pBuf = SyMemBackendAlloc(&pCtx->pVm->sAllocator,(sxu32)iLen);
		if( pBuf == 0 ){
			return PH7_VmThrowException(pCtx,
				"Exception",
				"random_bytes(): Failed to allocate %qd bytes",
				iLen
				);
		}
		bHeap = 1;
	}
	if( SyOSCSPRNG(pBuf,(sxu32)iLen) != SXRET_OK ){
		if( bHeap ){
			SyMemBackendFree(&pCtx->pVm->sAllocator,pBuf);
		}
		return PH7_VmThrowException(pCtx,
			"Random\\RandomException",
			"Cannot gather sufficient random data"
			);
	}
	ph7_result_string(pCtx,(const char *)pBuf,(int)iLen);
	if( bHeap ){
		SyMemBackendFree(&pCtx->pVm->sAllocator,pBuf);
	}
	return SXRET_OK;
}
#ifndef PH7_DISABLE_BUILTIN_FUNC
/* uniqid() used to be gated on PH7_DISABLE_HASH_FUNC as well, because PH7 built
 * its id out of a SHA1. php's is the clock, so the hash guard has nothing to say
 * about it any more. */
/*
 * php's `php_combined_lcg()`: L'Ecuyer's combined linear congruential generator,
 * two streams whose difference is the answer.
 *
 * It is not the engine's general randomness -- PH7_VmRandomNum is -- and it is
 * here for one reason: it is what php's uniqid() puts in the `$more_entropy`
 * tail, and what its lcg_value() answers. The seed is the clock and the engine's
 * own entropy, taken once, the way php seeds its pair once per process (from the
 * clock and the pid); the STREAM is therefore not reproducible between two runs
 * of either engine, and no test pins its value -- only the SHAPE it lands in.
 */
#define PH7_LCG_MODMULT(a,b,c,m,s) { \
	sxi32 q = (s) / (a); \
	(s) = (b) * ((s) % (a)) - (c) * q; \
	if( (s) < 0 ){ (s) += (m); } \
}
PH7_PRIVATE double PH7_VmCombinedLcg(ph7_vm *pVm)
{
	sxi32 z;
	if( !pVm->bLcgSeeded ){
		ph7_int64 iSec = 0,iUsec = 0;
		PH7_VmClockNow(pVm,&iSec,&iUsec);
		pVm->iLcgS1 = (sxi32)(iSec ^ (iUsec << 11));
		pVm->iLcgS2 = (sxi32)PH7_VmRandomNum(&(*pVm));
		PH7_VmClockNow(pVm,&iSec,&iUsec);
		pVm->iLcgS2 ^= (sxi32)(iUsec << 11);
		/* Both streams must start inside their own modulus and away from zero,
		 * which a raw clock word is not. */
		if( pVm->iLcgS1 < 1 ){
			pVm->iLcgS1 = -pVm->iLcgS1;
		}
		if( pVm->iLcgS2 < 1 ){
			pVm->iLcgS2 = -pVm->iLcgS2;
		}
		pVm->iLcgS1 = (pVm->iLcgS1 % 2147483562) + 1;
		pVm->iLcgS2 = (pVm->iLcgS2 % 2147483398) + 1;
		pVm->bLcgSeeded = 1;
	}
	PH7_LCG_MODMULT(53668,40014,12211,2147483563L,pVm->iLcgS1)
	PH7_LCG_MODMULT(52774,40692,3791,2147483399L,pVm->iLcgS2)
	z = pVm->iLcgS1 - pVm->iLcgS2;
	if( z < 1 ){
		z += 2147483562;
	}
	return z * 4.656613e-10;
}
/*
 * string uniqid(string $prefix = "", bool $more_entropy = false)
 *  Generate a unique ID
 *
 * php's id is the CLOCK, not a random number: eight hex digits of epoch seconds
 * and five of the microseconds within them (`%08x%05x`, the microseconds masked
 * to 0x100000 because five hex digits is all they need). Three things follow,
 * and PH7's SHA1-of-a-random-string answered none of them -- it was 14 hex
 * characters where php's is 13, it did not increase, and it was all DIGITS about
 * once in 1200 calls where php's, carrying the current epoch, effectively never
 * is. That last one is not cosmetic: Respect\Validation feeds a uniqid() through
 * `ctype_digit()`, and an all-digit id becomes an int on one side of a
 * comparison and stays a string on the other.
 *
 * php also SLEEPS a microsecond first when `$more_entropy` is false, so two
 * calls in a row cannot land in the same microsecond and the ids are strictly
 * increasing. It does that on POSIX only -- its own Windows build has no
 * usleep() there and makes no such promise -- and so does this.
 */
PH7_PRIVATE int vm_builtin_uniqid(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_int64 iSec = 0,iUsec = 0;
	const char *zPrefix = 0;
	int nPrefix = 0;
	int bEntropy = 0;
	if( nArg > 0 ){
		zPrefix = ph7_value_to_string(apArg[0],&nPrefix);
		if( nArg > 1 ){
			bEntropy = ph7_value_to_bool(apArg[1]);
		}
	}
#if defined(__UNIXES__)
	if( !bEntropy ){
		usleep(1);
	}
#endif
	PH7_VmClockNow(pVm,&iSec,&iUsec);
	if( nPrefix > 0 ){
		ph7_result_string(pCtx,zPrefix,nPrefix);
	}
	/* The seconds are php's `(int) tv.tv_sec` -- a 32-bit field, so the eight
	 * hex digits are the low word and stay eight after 2038 rather than growing
	 * a ninth. */
	ph7_result_string_format(pCtx,"%08x%05x",(unsigned int)(sxu32)iSec,
		(unsigned int)(iUsec % 0x100000));
	if( bEntropy ){
		/* php's `%.8F` of the LCG times ten: one digit, a point and eight more. */
		ph7_result_string_format(pCtx,"%.8f",PH7_VmCombinedLcg(pVm) * 10);
	}
	return PH7_OK;
}
#endif /* PH7_DISABLE_BUILTIN_FUNC */
/*
 * Section:
 *  Language construct implementation as foreign functions.
 * Status:
 *    Stable.
 */
/*
 * The user-visible string coercion an OUTPUT construct performs on one of its
 * arguments (echo/print reached as host functions rather than as OP_CONSUME).
 * An ARRAY warns and still renders as "Array"; an object whose class has no
 * __toString() is php's catchable "could not be converted to string" Error,
 * and the construct outputs nothing for it. The status is recorded on the
 * context too, so OP_CALL cannot treat the throwing call as a normal return.
 */
static sxi32 VmOutputArgToString(ph7_context *pCtx,ph7_value *pArg,const char **pzData,int *pnLen)
{
	sxi32 rc = PH7_MemObjToStringUV(pArg);
	if( rc != SXRET_OK ){
		pCtx->nThrowRc = rc;
		return rc;
	}
	*pzData = ph7_value_to_string(pArg,pnLen);
	return SXRET_OK;
}
/*
 * int print($string...)
 *  Output one or more messages.
 * Parameters
 *  $string
 *   Message to output.
 * Return
 *  1 always.
 */
PH7_PRIVATE int vm_builtin_print(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zData;
	int nDataLen = 0;
	ph7_vm *pVm;
	int i,rc;
	/* Point to the target VM */
	pVm = pCtx->pVm;
	/* Output */
	for( i = 0 ; i < nArg ; ++i ){
		sxi32 rcSv = VmOutputArgToString(pCtx,apArg[i],&zData,&nDataLen);
		if( rcSv != SXRET_OK ){
			return rcSv;
		}
		if( nDataLen > 0 ){
			/* tracked BEFORE the write: the first output runs a header
			 * callback, whose own output goes out ahead of this */
			ProcConsumer xCons = pVm->sVmConsumer.xConsumer;
			void *pUser = pVm->sVmConsumer.pUserData;
			VmTrackOutput(pVm, (sxu32)nDataLen);
			rc = xCons((const void *)zData,(unsigned int)nDataLen,pUser);
			if( rc == SXERR_ABORT ){
				/* Output consumer callback request an operation abort */
				return PH7_ABORT;
			}
		}
	}
	/* Return 1 */
	ph7_result_int(pCtx,1);
	return SXRET_OK;
}
/*
 * void exit(string $msg)
 * void exit(int $status)
 * void die(string $ms)
 * void die(int $status)
 *   Output a message and terminate program execution.
 * Parameter
 *  If status is a string, this function prints the status just before exiting.
 *  If status is an integer, that value will be used as the exit status
 *  and not printed
 * Return
 *  NULL
 */
/*
 * The exit status a non-string `exit()` operand gives (php's `string|int
 * $status`, coerced): an int as it is, a bool as 0 or 1, a float that loses
 * nothing as its int. Answers 0 for an operand that sets none (left as it was).
 */
PH7_PRIVATE int PH7_VmExitStatusOf(ph7_value *pVal,sxi32 *piStatus)
{
	if( pVal->iFlags & MEMOBJ_INT ){
		*piStatus = (sxi32)pVal->x.iVal;
		return 1;
	}
	if( pVal->iFlags & MEMOBJ_BOOL ){
		*piStatus = pVal->x.iVal ? 1 : 0;
		return 1;
	}
	if( (pVal->iFlags & MEMOBJ_REAL) && !VmValueIsLossyToInt(pVal) ){
		*piStatus = (sxi32)(sxi64)pVal->rVal;
		return 1;
	}
	return 0;
}
PH7_PRIVATE int vm_builtin_exit(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	if( nArg > 0 ){
		sxi32 iExitStatus;
		if( ph7_value_is_string(apArg[0]) ){
			ph7_vm *pVm = pCtx->pVm;
			sxi32 nBrc = pVm->nBoundaryRc;
			const void *pResume = (const void *)pVm->pResumeFrame;
			const char *zData;
			int iLen = 0;
			/* Print exit message */
			zData = ph7_value_to_string(apArg[0],&iLen);
			ph7_context_output(pCtx,zData,iLen);
			if( PH7_VmClassLookupRaised(pVm,nBrc,pResume) ){
				/* An output handler threw while the message went out: php's
				 * exit() returns with that exception instead of exiting (zif_exit),
				 * so a try around it catches it and the script goes on. */
				return PH7_OK;
			}
		}else if( PH7_VmExitStatusOf(apArg[0],&iExitStatus) ){
			/* Record exit status code */
			pCtx->pVm->iExitStatus = iExitStatus;
		}else if( apArg[0]->iFlags & MEMOBJ_REAL ){
			/* A float `string|int $status` cannot take as an int: one beyond the
			 * int range (INF too) becomes the STRING php prints, NAN with php's
			 * warning; a fractional one in range is the deprecated truncation,
			 * which the scope policy refuses as the type error it implies. */
			double r = apArg[0]->rVal;
			if( r != r || r >= 9223372036854775808.0 || r < -9223372036854775808.0 ){
				ph7_value sStr;
				const char *zData;
				int iLen = 0;
				if( r != r ){
					PH7_VmThrowError(pCtx->pVm,0,PH7_CTX_WARNING,"unexpected NAN value was coerced to string");
				}
				PH7_MemObjInit(pCtx->pVm,&sStr);
				PH7_MemObjStore(apArg[0],&sStr);
				zData = ph7_value_to_string(&sStr,&iLen);
				ph7_context_output(pCtx,zData,iLen);
				PH7_MemObjRelease(&sStr);
			}else{
				return PH7_VmThrowException(pCtx,"TypeError",
					"exit(): Argument #1 ($status) must be of type string|int, float given");
			}
		}
	}
	/* Request a VM-wide halt (see PH7_OP_HALT) and abort processing
	 * immediately; the abort unwinds enclosing frames and execution units.
	 */
	pCtx->pVm->bHaltRequested = 1;
	return PH7_ABORT;
}
/*
 * Section:
 *  Version,Credits and Copyright related functions.
 * Status:
 *    Stable.
 */
/*
 * string ph7version(void)
 *  Returns the running version of the PH7 version.
 * Parameters
 *  None
 * Return
 * Current PH7 version.
 */
PH7_PRIVATE int vm_builtin_ph7_version(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg);
	SXUNUSED(apArg); /* cc warning */
	/* Current engine version */
	ph7_result_string(pCtx,PH7_VERSION,sizeof(PH7_VERSION) - 1);
	return PH7_OK;
}
/*
 * string|false phpversion([ ?string $extension = null ])
 *  Returns the PHP-compatibility version PHL advertises (see PHP_COMPAT_VERSION).
 * Parameters
 *  $extension (optional): an extension name, matched case-insensitively against
 *  the ones this engine reports as loaded.
 * Return
 *  The version string — for the engine with no argument (or an explicit NULL),
 *  and for a loaded extension, whose version IS the engine's since every one of
 *  them is part of it — or FALSE for a name it does not report.
 */
PH7_PRIVATE int vm_builtin_phpversion(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	/* $extension was declared in the signature and answered NULL for everything:
	 * an unknown one where php answers FALSE (so the documented
	 * `if (phpversion($e) === false)` check never fired and a version comparison
	 * ran against NULL), a KNOWN one where php answers the version string, and
	 * even the explicit NULL that means "no extension" at all.
	 *
	 * Every extension this engine reports as loaded is part of the engine, so its
	 * version IS the engine's — which is also what php answers for its own
	 * bundled ones — and a name it does not report is php's false. */
	if( nArg > 0 && (apArg[0]->iFlags & MEMOBJ_NULL) == 0 ){
		int nName;
		const char *zName = ph7_value_to_string(apArg[0],&nName);
		if( !PH7_VmExtensionIsLoaded(pCtx->pVm,zName,nName) ){
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
	}
	ph7_result_string(pCtx,PHP_COMPAT_VERSION,(int)sizeof(PHP_COMPAT_VERSION) - 1);
	return PH7_OK;
}
/*
 * string php_sapi_name(void)
 *  Returns the type of interface (SAPI) PHL is running under.
 * Parameters
 *  None
 * Return
 *  "cli-server" while serving an HTTP request via the built-in -S server, "cli" otherwise.
 */
PH7_PRIVATE int vm_builtin_php_sapi_name(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zSapi = pCtx->pVm->bHttpContext ? "cli-server" : "cli";
	SXUNUSED(nArg);
	SXUNUSED(apArg); /* cc warning */
	ph7_result_string(pCtx,zSapi,-1);
	return PH7_OK;
}
/*
 * string|false php_ini_loaded_file(void)
 *  Which php.ini this interpreter read.
 * Return
 *  The path of the file, under the name php quotes for it -- absolute and
 *  canonical, which is what the CLI's `-c` door resolved its argument to and
 *  the same string a refusal inside that file is dated by. FALSE when no file
 *  was read at all: PHL has no configuration file of its own, so that is the
 *  answer whenever `-c` was not given, and it is php's OWN answer rather than a
 *  stub -- a php started with `-n`, or built with no php.ini in its search path,
 *  answers exactly this. Composer's XdebugHandler asks on its way to reporting
 *  where a directive came from, and takes "nowhere" for an answer.
 */
PH7_PRIVATE int vm_builtin_php_ini_loaded_file(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SyString *pFile = &pCtx->pVm->pEngine->xConf.sIniFile;
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	if( pFile->nByte < 1 ){
		ph7_result_bool(pCtx,0);
	}else{
		ph7_result_string(pCtx,pFile->zString,(int)pFile->nByte);
	}
	return PH7_OK;
}
/*
 * get_browser(?string $user_agent = null, bool $return_array = false): object|array|false
 *
 * php's answer out of the `browscap` file: its sections are user-agent PATTERNS
 * (`*` any run, `?` any one character, both ASCII-case-blind) and their keys the
 * capabilities. The agent -- $user_agent, else $_SERVER['HTTP_USER_AGENT'] --
 * is looked up as a section name first; failing that, every section is tried
 * in file order, a pattern equal to the agent ends the search, and of the ones
 * that match the one with the most literal characters wins (the earlier on a
 * tie); with no match the "Default Browser Capability Settings" section
 * answers, or false. The answer holds the pattern as a regex and as written,
 * then the section's keys lowercased, then each Parent's keys it lacks; a value
 * of on/yes/true reads "1", one of no/off/none/false "". The file is read in
 * the ini parser's raw mode, as php reads it. (php reads it once at startup and
 * refuses a missing file there; this reads it at the call, and an unreadable
 * file is the unconfigured warning.)
 */
#if !defined(PH7_DISABLE_BUILTIN_FUNC) && !defined(PH7_DISABLE_DISK_IO)
/* `*` and `?` over the agent, both already lowercased */
static int GbMatch(const char *s,const char *se,const char *p,const char *pe)
{
	const char *pStar = 0,*sStar = 0;
	while( s < se ){
		if( p < pe && *p == '*' ){
			while( p < pe && *p == '*' ){ p++; }
			if( p == pe ){
				return 1;
			}
			pStar = p;
			sStar = s;
			continue;
		}
		if( p < pe && (*p == '?' || *p == *s) ){
			p++;
			s++;
			continue;
		}
		if( pStar == 0 ){
			return 0;
		}
		p = pStar;
		s = ++sStar;
	}
	while( p < pe && *p == '*' ){ p++; }
	return p == pe;
}
/*
 * php reads the `browscap` file when the standard module STARTS (browscap_read_file,
 * a plain fopen with no stream wrapper), and one it cannot open stops php from
 * starting at all: `Cannot open "<file>" for reading`, then the E_CORE_ERROR
 * `Unable to start standard module`, and no script runs (exit status 254). An
 * empty value means none; a directory opens.
 *
 * The file is read ONCE, here: a get_browser() later in the run answers from these
 * bytes however the file changed since, as php's parsed table does. php's loader
 * ignores the parser's verdict, so a syntax error is said at startup (in its ini
 * parser's unbuffered form, `PHP:  syntax error, ...`) and every section parsed
 * before it stays.
 */
static void BrowscapStartupParse(ph7_vm *pVm,const char *zFile)
{
	ph7_context sCtx;
	ph7_value sRes;
	SyBlob sErr;
	PH7_MemObjInit(pVm,&sRes);
	SyBlobInit(&sErr,&pVm->sAllocator);
	VmInitCallContext(&sCtx,pVm,0,&sRes,0);
	pVm->pIniLenient = &sErr;
	(void)PH7_ParseIniString(&sCtx,(const char *)SyBlobData(&pVm->sBrowscap),SyBlobLength(&pVm->sBrowscap),
		1,PH7_INI_SCANNER_RAW,zFile);
	pVm->pIniLenient = 0;
	VmReleaseCallContext(&sCtx);
	PH7_MemObjRelease(&sRes);
	if( SyBlobLength(&sErr) > 0 && SyBlobNullAppend(&sErr) == SXRET_OK ){
		PH7_VmIniStartupRaw(pVm,(const char *)SyBlobData(&sErr));
	}
	SyBlobRelease(&sErr);
}
PH7_PRIVATE void PH7_BrowscapStartup(ph7_vm *pVm)
{
	SyBlob sFile;
	FILE *pFile;
	SyBlobInit(&sFile,&pVm->sAllocator);
	if( PH7_VmIniIsSet(pVm,"browscap",&sFile) && SyBlobLength(&sFile) > 0 ){
		SyBlobNullAppend(&sFile);
		pFile = fopen((const char *)SyBlobData(&sFile),"rb");
		if( pFile ){
			char zBuf[4096];
			size_t nRead;
			SyBlobReset(&pVm->sBrowscap);
			while( (nRead = fread(zBuf,1,sizeof(zBuf),pFile)) > 0 ){
				SyBlobAppend(&pVm->sBrowscap,zBuf,(sxu32)nRead);
			}
			fclose(pFile);
			pVm->bBrowscap = 1;
			BrowscapStartupParse(pVm,(const char *)SyBlobData(&sFile));
		}else{
			SyBlob sMsg;
			SyBlobInit(&sMsg,&pVm->sAllocator);
			SyBlobFormat(&sMsg,"Cannot open \"%s\" for reading",(const char *)SyBlobData(&sFile));
			SyBlobNullAppend(&sMsg);
			PH7_VmIniStartupWarning(pVm,(const char *)SyBlobData(&sMsg));
			PH7_VmIniStartupAbort(pVm,"Unable to start standard module");
			SyBlobRelease(&sMsg);
		}
	}
	SyBlobRelease(&sFile);
}
/* a value as php's browscap reads it */
static void GbValue(ph7_value *pSrc,ph7_value *pOut)
{
	static const char *azOn[] = { "on", "yes", "true" };
	static const char *azOff[] = { "no", "off", "none", "false" };
	const char *z;
	int n;
	sxu32 i;
	z = ph7_value_to_string(pSrc,&n);
	for( i = 0 ; i < SX_ARRAYSIZE(azOn) ; ++i ){
		if( (int)SyStrlen(azOn[i]) == n && SyStrnicmp(z,azOn[i],(sxu32)n) == 0 ){
			ph7_value_string(pOut,"1",1);
			return;
		}
	}
	for( i = 0 ; i < SX_ARRAYSIZE(azOff) ; ++i ){
		if( (int)SyStrlen(azOff[i]) == n && SyStrnicmp(z,azOff[i],(sxu32)n) == 0 ){
			ph7_value_string(pOut,"",0);
			return;
		}
	}
	ph7_value_string(pOut,z,n);
}
/* A section's keys into pOut, lowercased; with bIfAbsent only the ones pOut
 * lacks. The Parent key is the caller's. */
static void GbAddKeys(ph7_context *pCtx,ph7_value *pOut,ph7_value *pSection,int bIfAbsent)
{
	ph7_hashmap *pMap;
	ph7_hashmap_node *pNode;
	ph7_value sKey,*pVal,*pNew;
	sxu32 n;
	if( !ph7_value_is_array(pSection) ){
		return;
	}
	pMap = (ph7_hashmap *)pSection->x.pOther;
	PH7_MemObjInit(pCtx->pVm,&sKey);
	for( pNode = pMap->pFirst, n = 0 ; n < pMap->nEntry ; pNode = pNode->pPrev, ++n ){
		const char *zKey;
		int nKey,i;
		char *zLow;
		PH7_HashmapExtractNodeKey(pNode,&sKey);
		zKey = ph7_value_to_string(&sKey,&nKey);
		if( nKey == 6 && SyStrnicmp(zKey,"parent",6) == 0 ){
			continue;
		}
		zLow = (char *)SyMemBackendAlloc(&pCtx->pVm->sAllocator,(sxu32)nKey + 1);
		if( zLow == 0 ){
			break;
		}
		for( i = 0 ; i < nKey ; ++i ){
			zLow[i] = (char)((zKey[i] >= 'A' && zKey[i] <= 'Z') ? zKey[i] + 32 : zKey[i]);
		}
		zLow[nKey] = 0;
		/* php's zend_hash_str_exists / _update: the name stays a STRING key, a
		 * numeric one too (`1=x` is ["1"], which $a[1] does not find) */
		if( bIfAbsent ){
			ph7_hashmap_node *pHave = 0;
			if( HashmapLookupBlobKey((ph7_hashmap *)pOut->x.pOther,zLow,(sxu32)nKey,&pHave) == SXRET_OK ){
				SyMemBackendFree(&pCtx->pVm->sAllocator,zLow);
				continue;
			}
		}
		pVal = HashmapExtractNodeValue(pNode);
		pNew = ph7_context_new_scalar(pCtx);
		if( pVal && pNew ){
			ph7_hashmap_node *pHave = 0;
			GbValue(pVal,pNew);
			if( HashmapLookupBlobKey((ph7_hashmap *)pOut->x.pOther,zLow,(sxu32)nKey,&pHave) == SXRET_OK ){
				ph7_value *pOld = HashmapExtractNodeValue(pHave);
				if( pOld ){
					PH7_MemObjStore(pNew,pOld);
				}
			}else{
				PH7_HashmapInsertRawStrKey((ph7_hashmap *)pOut->x.pOther,zLow,(sxu32)nKey,pNew);
			}
			ph7_context_release_value(pCtx,pNew);
		}
		SyMemBackendFree(&pCtx->pVm->sAllocator,zLow);
	}
	PH7_MemObjRelease(&sKey);
}
/* The Parent a section names, or 0 */
static ph7_value * GbParent(ph7_value *pSection)
{
	ph7_hashmap *pMap;
	ph7_hashmap_node *pNode;
	sxu32 n;
	if( !ph7_value_is_array(pSection) ){
		return 0;
	}
	pMap = (ph7_hashmap *)pSection->x.pOther;
	for( pNode = pMap->pFirst, n = 0 ; n < pMap->nEntry ; pNode = pNode->pPrev, ++n ){
		if( pNode->iType == HASHMAP_BLOB_NODE && SyBlobLength(&pNode->xKey.sKey) == 6
			&& SyStrnicmp((const char *)SyBlobData(&pNode->xKey.sKey),"parent",6) == 0 ){
			return HashmapExtractNodeValue(pNode);
		}
	}
	return 0;
}
PH7_PRIVATE int vm_builtin_get_browser(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	const char *zFile,*zAgent;
	ph7_value *pIni,*pFound = 0,*pBest = 0,*pOut,sKey;
	ph7_hashmap *pMap;
	ph7_hashmap_node *pNode;
	SyBlob sFile,sData;
	char *zLow;
	sxi32 rc;
	int nAgent,i,bArray = nArg > 1 && ph7_value_to_bool(apArg[1]);
	sxu32 n,nBest = 0;
	SyBlobInit(&sFile,&pVm->sAllocator);
	if( !PH7_VmIniIsSet(pVm,"browscap",&sFile) || SyBlobLength(&sFile) < 1 ){
		SyBlobRelease(&sFile);
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"browscap ini directive not set");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	SyBlobNullAppend(&sFile);
	zFile = (const char *)SyBlobData(&sFile);
	if( !pVm->bBrowscap ){
		/* nothing was read as the run started up */
		SyBlobRelease(&sFile);
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"browscap ini directive not set");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nArg > 0 && !ph7_value_is_null(apArg[0]) ){
		zAgent = ph7_value_to_string(apArg[0],&nAgent);
	}else{
		/* php asks the server variables as the request BEGAN, not the
		 * script's $_SERVER: the CLI's come from the environment, the
		 * built-in server's are the request's own */
		ph7_value *pServer = pVm->bHttpContext ? PH7_VmExtractSuper(pVm,"_SERVER",sizeof("_SERVER")-1) : 0;
		ph7_value *pUa = pServer && ph7_value_is_array(pServer)
			? ph7_array_fetch(pServer,"HTTP_USER_AGENT",sizeof("HTTP_USER_AGENT")-1) : 0;
		const char *zEnv = pVm->bHttpContext ? 0 : getenv("HTTP_USER_AGENT");
		if( pUa == 0 && zEnv == 0 ){
			SyBlobRelease(&sFile);
			ph7_context_throw_error(pCtx,PH7_CTX_WARNING,
				"HTTP_USER_AGENT variable is not set, cannot determine user agent name");
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		if( pUa ){
			zAgent = ph7_value_to_string(pUa,&nAgent);
		}else{
			zAgent = zEnv;
			nAgent = (int)SyStrlen(zEnv);
		}
	}
	/* the bytes the run started with; their syntax error, if any, was said
	 * then, and what came before it is the table (BrowscapStartupParse) */
	SyBlobInit(&sData,&pVm->sAllocator);
	pVm->pIniLenient = &sData;
	rc = PH7_ParseIniString(pCtx,(const char *)SyBlobData(&pVm->sBrowscap),SyBlobLength(&pVm->sBrowscap),1,
			PH7_INI_SCANNER_RAW,zFile);
	pVm->pIniLenient = 0;
	SyBlobRelease(&sData);
	SyBlobRelease(&sFile);
	if( rc != PH7_OK ){
		return PH7_ABORT;
	}
	pIni = ph7_context_new_scalar(pCtx);
	if( pIni == 0 || !ph7_value_is_array(pCtx->pRet) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	PH7_MemObjStore(pCtx->pRet,pIni);
	pMap = (ph7_hashmap *)pIni->x.pOther;
	/* the agent, lowercased (ASCII) */
	zLow = (char *)SyMemBackendAlloc(&pVm->sAllocator,(sxu32)nAgent + 1);
	if( zLow == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	for( i = 0 ; i < nAgent ; ++i ){
		zLow[i] = (char)((zAgent[i] >= 'A' && zAgent[i] <= 'Z') ? zAgent[i] + 32 : zAgent[i]);
	}
	zLow[nAgent] = 0;
	/* a section named exactly so (its name as written) */
	pFound = ph7_array_fetch(pIni,zLow,nAgent);
	PH7_MemObjInit(pVm,&sKey);
	for( pNode = pMap->pFirst, n = 0 ; pFound == 0 && n < pMap->nEntry ; pNode = pNode->pPrev, ++n ){
		const char *zPat;
		char *zPl;
		int nPat;
		sxu32 nLit = 0;
		PH7_HashmapExtractNodeKey(pNode,&sKey);
		zPat = ph7_value_to_string(&sKey,&nPat);
		zPl = (char *)SyMemBackendAlloc(&pVm->sAllocator,(sxu32)nPat + 1);
		if( zPl == 0 ){
			break;
		}
		for( i = 0 ; i < nPat ; ++i ){
			zPl[i] = (char)((zPat[i] >= 'A' && zPat[i] <= 'Z') ? zPat[i] + 32 : zPat[i]);
			if( zPat[i] != '*' && zPat[i] != '?' ){
				nLit++;
			}
		}
		if( nPat == nAgent && SyMemcmp(zPl,zLow,(sxu32)nAgent) == 0 ){
			pFound = HashmapExtractNodeValue(pNode);
		}else if( GbMatch(zLow,&zLow[nAgent],zPl,&zPl[nPat]) && (pBest == 0 || nLit > nBest) ){
			/* the most literal characters, the earlier on a tie */
			nBest = nLit;
			pBest = HashmapExtractNodeValue(pNode);
		}
		SyMemBackendFree(&pVm->sAllocator,zPl);
	}
	PH7_MemObjRelease(&sKey);
	SyMemBackendFree(&pVm->sAllocator,zLow);
	if( pFound == 0 ){
		pFound = pBest;
	}
	if( pFound == 0 ){
		pFound = ph7_array_fetch(pIni,"Default Browser Capability Settings",
			sizeof("Default Browser Capability Settings")-1);
	}
	if( pFound == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pOut = ph7_context_new_array(pCtx);
	if( pOut == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	{
		/* the pattern: as a regex, then as written */
		SyBlob sRe;
		ph7_value *pV = ph7_context_new_scalar(pCtx);
		const char *zPat;
		int nPat;
		/* (the section's name is its key in the file's array) */
		ph7_hashmap_node *pN;
		for( pN = pMap->pFirst, n = 0 ; n < pMap->nEntry ; pN = pN->pPrev, ++n ){
			if( HashmapExtractNodeValue(pN) == pFound ){
				break;
			}
		}
		PH7_MemObjInit(pVm,&sKey);
		if( n < pMap->nEntry ){
			PH7_HashmapExtractNodeKey(pN,&sKey);
		}
		PH7_MemObjToString(&sKey);
		zPat = ph7_value_to_string(&sKey,&nPat);
		SyBlobInit(&sRe,&pVm->sAllocator);
		SyBlobAppend(&sRe,"~^",2);
		for( i = 0 ; i < nPat ; ++i ){
			char c = zPat[i];
			switch( c ){
			case '?': SyBlobAppend(&sRe,".",1); break;
			case '*': SyBlobAppend(&sRe,".*",2); break;
			case '.': case '\\': case '(': case ')': case '~': case '+':
				SyBlobAppend(&sRe,"\\",1);
				SyBlobAppend(&sRe,&c,1);
				break;
			default:
				c = (char)((c >= 'A' && c <= 'Z') ? c + 32 : c);
				SyBlobAppend(&sRe,&c,1);
				break;
			}
		}
		SyBlobAppend(&sRe,"$~",2);
		if( pV ){
			ph7_value_string(pV,(const char *)SyBlobData(&sRe),(int)SyBlobLength(&sRe));
			ph7_array_add_strkey_elem(pOut,"browser_name_regex",pV);
			ph7_value_reset_string_cursor(pV);
			ph7_value_string(pV,zPat,nPat);
			ph7_array_add_strkey_elem(pOut,"browser_name_pattern",pV);
			ph7_context_release_value(pCtx,pV);
		}
		SyBlobRelease(&sRe);
		PH7_MemObjRelease(&sKey);
	}
	{
		ph7_value *pParent = GbParent(pFound),*pSec = pFound;
		int nDepth = 0;
		if( pParent ){
			ph7_value *pV = ph7_context_new_scalar(pCtx);
			if( pV ){
				GbValue(pParent,pV);
				ph7_array_add_strkey_elem(pOut,"parent",pV);
				ph7_context_release_value(pCtx,pV);
			}
		}
		GbAddKeys(pCtx,pOut,pSec,0);
		/* each Parent's keys the answer lacks, up the chain */
		while( (pParent = GbParent(pSec)) != 0 && nDepth++ < 64 ){
			const char *zP;
			int nP;
			zP = ph7_value_to_string(pParent,&nP);
			pSec = ph7_array_fetch(pIni,zP,nP);
			if( pSec == 0 ){
				break;
			}
			GbAddKeys(pCtx,pOut,pSec,1);
		}
	}
	if( !bArray ){
		PH7_MemObjToObject(pOut);
	}
	ph7_result_value(pCtx,pOut);
	return PH7_OK;
}
#else
PH7_PRIVATE void PH7_BrowscapStartup(ph7_vm *pVm)
{
	SXUNUSED(pVm);
}
PH7_PRIVATE int vm_builtin_get_browser(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"browscap ini directive not set");
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}
#endif
/*
 * string|false php_ini_scanned_files(void)
 *  Which files the scan directory contributed after php.ini itself.
 * Return
 *  FALSE, always, and this one is not paired with php_ini_loaded_file(): php
 *  answers it from --with-config-file-scan-dir, a build-time directory PHL has
 *  none of. A php built without one answers FALSE here while still naming a
 *  loaded php.ini above.
 */
PH7_PRIVATE int vm_builtin_php_ini_scanned_files(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}
/*
 * PH7 release information HTML page used by the ph7info() and ph7credits() functions.
 */
 #define PH7_HTML_PAGE_HEADER "<!DOCTYPE html PUBLIC \"-//W3C//DTD HTML 4.01//EN\" \"http://www.w3.org/TR/html4/strict.dtd\">"\
 "<html><head>"\
 "<meta content=\"text/html; charset=UTF-8\" http-equiv=\"content-type\"><title>PH7 engine credits</title>"\
 "<style type=\"text/css\">"\
 "div {"\
     "border: 1px solid #cccccc;"\
     "-moz-border-radius-topleft: 10px;"\
     "-moz-border-radius-bottomright: 10px;"\
     "-moz-border-radius-bottomleft: 10px;"\
     "-moz-border-radius-topright: 10px;"\
     "-webkit-border-radius: 10px;"\
     "-o-border-radius: 10px;"\
     "border-radius: 10px;"\
     "padding-left: 2em;"\
     "background-color: white;"\
     "margin-left: auto;"\
     "font-family: verdana;"\
     "padding-right: 2em;"\
     "margin-right: auto;"\
     "}"\
     "body {"\
     "padding: 0.2em;"\
     "font-style: normal;"\
     "font-size: medium;"\
     "background-color: #f2f2f2;"\
     "}"\
     "hr {"\
     "border-style: solid none none;"\
     "border-width: 1px medium medium;"\
     "border-top: 1px solid #cccccc;"\
     "height: 1px;"\
     "}"\
     "a {"\
     "color: #3366cc;"\
     "text-decoration: none;"\
     "}"\
     "a:hover {"\
     "color: #999999;"\
     "}"\
     "a:active {"\
     "color: #663399;"\
     "}"\
     "h1 {"\
     "margin: 0;"\
     "padding: 0;"\
     "font-family: Verdana;"\
     "font-weight: bold;"\
     "font-style: normal;"\
     "font-size: medium;"\
     "text-transform: capitalize;"\
     "color: #0a328c;"\
     "}"\
     "p {"\
     "margin: 0 auto;"\
     "font-size: medium;"\
     "font-style: normal;"\
     "font-family: verdana;"\
     "}"\
"</style></head><body>"\
"<div style=\"background-color: white; width: 699px;\">"\
"<h1 style=\"font-family: Verdana; text-align: right;\"><small><small>PH7 Engine Credits</small></small></h1>"\
"<hr style=\"margin-left: auto; margin-right: auto;\">"\
"<p><small><small><span style=\"font-weight: bold;\">"\
"PH7 Engine</span></small><small>&nbsp;</small></small></p>"\
"<p style=\"text-align: left;\"><small><small>"\
"A highly efficient embeddable bytecode compiler and a Virtual Machine for the PHP Programming Language.</small></small></p>"\
"<p style=\"text-align: left;\"><small><small>Copyright (C) Symisc Systems.<br></small></small></p>"\
"<p style=\"text-align: left;\"><small><small>Copyright (C) Alexandre Gomes Gaigalas.<br></small></small></p>"\
"<p style=\"text-align: left; font-weight: bold;\"><small><small>Engine Version:</small></small></p>"\
"<p style=\"text-align: left; font-weight: bold; margin-left: 40px;\">"

#define PH7_HTML_PAGE_FORMAT "<small><small><span style=\"font-weight: normal;\">%s</span></small></small></p>"\
"<p style=\"text-align: left; font-weight: bold;\"><small><small>Engine ID:</small></small></p>"\
"<p style=\"text-align: left; font-weight: bold; margin-left: 40px;\"><small><small><span style=\"font-weight: normal;\">%s %s</span></small></small></p>"\
"<p style=\"text-align: left; font-weight: bold;\"><small><small>Underlying VFS:</small></small></p>"\
"<p style=\"text-align: left; font-weight: bold; margin-left: 40px;\"><small><small><span style=\"font-weight: normal;\">%s</span></small></small></p>"\
"<p style=\"text-align: left; font-weight: bold;\"><small><small>Total Built-in Functions:</small></small></p>"\
"<p style=\"text-align: left; font-weight: bold; margin-left: 40px;\"><small><small><span style=\"font-weight: normal;\">%d</span></small></small></p>"\
"<p style=\"text-align: left; font-weight: bold;\"><small><small>Total Built-in Classes:</small></small></p>"\
"<p style=\"text-align: left; font-weight: bold; margin-left: 40px;\"><small><small><span style=\"font-weight: normal;\">%d</span></small></small></p>"\
"<p style=\"text-align: left; font-weight: bold;\"><small><small>Host Operating System:</small></small></p>"\
"<p style=\"text-align: left; font-weight: bold; margin-left: 40px;\"><small><small><span style=\"font-weight: normal;\">%s</span></small></small></p>"\
"<p style=\"text-align: left; font-weight: bold;\"><small style=\"font-weight: bold;\"><small><small></small></small></small></p>"\
"<p style=\"text-align: left; font-weight: bold;\"><small><small>Licensed To: &lt;Public Release Under The <a href=\"http://www.symisc.net/spl.txt\">"\
 "Symisc Public License (SPL)</a>&gt;</small></small></p>"

#define PH7_HTML_PAGE_FOOTER "<p style=\"text-align: left; font-weight: bold; margin-left: 40px;\"><small><small><span style=\"font-weight: normal;\">/*<br>"\
"&nbsp;* Copyright (C) 2011, 2012, 2013, 2014 Symisc Systems. All rights reserved.<br>"\
"&nbsp;* Copyright (C) 2025 Alexandre Gomes Gaigalas. All rights reserved.<br>"\
"&nbsp;*<br>"\
"&nbsp;* Redistribution and use in source and binary forms, with or without<br>"\
"&nbsp;* modification, are permitted provided that the following conditions<br>"\
"&nbsp;* are met:<br>"\
"&nbsp;* 1. Redistributions of source code must retain the above copyright<br>"\
"&nbsp;*&nbsp;&nbsp;&nbsp; notice, this list of conditions and the following disclaimer.<br>"\
"&nbsp;* 2. Redistributions in binary form must reproduce the above copyright<br>"\
"&nbsp;*&nbsp;&nbsp;&nbsp; notice, this list of conditions and the following disclaimer in the<br>"\
"&nbsp;*&nbsp;&nbsp;&nbsp; documentation and/or other materials provided with the distribution.<br>"\
"&nbsp;* 3. Redistributions in any form must be accompanied by information on<br>"\
"&nbsp;*&nbsp;&nbsp;&nbsp; how to obtain complete source code for the PH7 engine and any <br>"\
"&nbsp;*&nbsp;&nbsp;&nbsp; accompanying software that uses the PH7 engine software.<br>"\
"&nbsp;*&nbsp;&nbsp;&nbsp; The source code must either be included in the distribution<br>"\
"&nbsp;*&nbsp;&nbsp;&nbsp; or be available for no more than the cost of distribution plus<br>"\
"&nbsp;*&nbsp;&nbsp;&nbsp; a nominal fee, and must be freely redistributable under reasonable<br>"\
"&nbsp;*&nbsp;&nbsp;&nbsp; conditions. For an executable file, complete source code means<br>"\
"&nbsp;*&nbsp;&nbsp;&nbsp; the source code for all modules it contains.It does not include<br>"\
"&nbsp;*&nbsp;&nbsp;&nbsp; source code for modules or files that typically accompany the major<br>"\
"&nbsp;*&nbsp;&nbsp;&nbsp; components of the operating system on which the executable file runs.<br>"\
"&nbsp;*<br>"\
"&nbsp;* THIS SOFTWARE IS PROVIDED BY SYMISC SYSTEMS ``AS IS'' AND ANY EXPRESS<br>"\
"&nbsp;* OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED<br>"\
"&nbsp;* WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE, OR<br>"\
"&nbsp;* NON-INFRINGEMENT, ARE DISCLAIMED.&nbsp; IN NO EVENT SHALL SYMISC SYSTEMS<br>"\
"&nbsp;* BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR<br>"\
"&nbsp;* CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF<br>"\
"&nbsp;* SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR<br>"\
"&nbsp;* BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,<br>"\
"&nbsp;* WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE<br>"\
"&nbsp;* OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN<br>"\
"&nbsp;* IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.<br>"\
"&nbsp;*/<br>"\
"</span></small></small></p>"\
"</div></body></html>"
/*
 * bool ph7credits(void)
 * bool ph7info(void)
 * bool ph7copyright(void)
 *  Prints out the credits for PH7 engine
 * Parameters
 *  None
 * Return
 *  Always TRUE
 */
PH7_PRIVATE int vm_builtin_ph7_credits(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm; /* Point to the underlying VM */
	/* Expand the HTML page above*/
	ph7_context_output(pCtx,PH7_HTML_PAGE_HEADER,(int)sizeof(PH7_HTML_PAGE_HEADER)-1);
	ph7_context_output_format(
		pCtx,
		PH7_HTML_PAGE_FORMAT,
		ph7_lib_version(),   /* Engine version */
		ph7_lib_signature(), /* Engine signature */
		ph7_lib_ident(),     /* Engine ID */
		pVm->pEngine->pVfs ? pVm->pEngine->pVfs->zName : "null_vfs",
		SyHashTotalEntry(&pVm->hFunction) + SyHashTotalEntry(&pVm->hHostFunction),/* # built-in functions */
		SyHashTotalEntry(&pVm->hClass),
#ifdef __WINNT__
		"Windows NT"
#elif defined(__UNIXES__)
		"UNIX-Like"
#else
		"Other OS"
#endif
		);
	ph7_context_output(pCtx,PH7_HTML_PAGE_FOOTER,(int)sizeof(PH7_HTML_PAGE_FOOTER)-1);
	SXUNUSED(nArg); /* cc warning */
	SXUNUSED(apArg);
	/* Return TRUE */
	//ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/*
 * Section:
 *    URL related routines.
 * Status:
 *    Stable.
 */
/*
 * value parse_url(string $url [, int $component = -1 ])
 *  Parse a URL and return its fields.
 * Parameters
 *  $url
 *   The URL to parse.
 * $component
 *  Specify one of PHP_URL_SCHEME, PHP_URL_HOST, PHP_URL_PORT, PHP_URL_USER
 *  PHP_URL_PASS, PHP_URL_PATH, PHP_URL_QUERY or PHP_URL_FRAGMENT to retrieve
 *  just a specific URL component as a string (except when PHP_URL_PORT is given
 *  in which case the return value will be an integer).
 * Return
 *  If the component parameter is omitted, an associative array is returned.
 *  At least one element will be present within the array. Potential keys within
 *  this array are:
 *   scheme - e.g. http
 *   host
 *   port
 *   user
 *   pass
 *   path
 *   query - after the question mark ?
 *   fragment - after the hashmark #
 * Note:
 *  FALSE is returned on failure.
 *  This function work with relative URL unlike the one shipped
 *  with the standard PHP engine.
 */
/*
 * parse_url() component set.
 *
 * A bare SyString cannot express "present but empty", which php needs:
 * parse_url("") is ['path'=>''] and parse_url("?") is ['query'=>''], both
 * distinct from the component being absent. So presence is tracked separately.
 */
static int VmUrlIsAlnum(int c)
{
	return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}
/* scheme = ALNUM *( ALNUM / "+" / "-" / "." ) -- php accepts a digit first. */
static int VmUrlIsSchemeByte(int c)
{
	return VmUrlIsAlnum(c) || c == '+' || c == '-' || c == '.';
}
/* First index in [i,n) holding one of the bytes in zSet, or n. */
static int VmUrlFindAny(const char *z,int i,int n,const char *zSet)
{
	for( ; i < n ; i++ ){
		const char *zc;
		for( zc = zSet ; *zc ; zc++ ){
			if( z[i] == *zc ){
				return i;
			}
		}
	}
	return n;
}
static int VmUrlIsDigit(int c)
{
	return c >= '0' && c <= '9';
}
/*
 * An authority's port span, read the way php reads it: C's strtol over a
 * NUL-terminated copy -- leading white space and one sign allowed, the digits
 * up to the first other byte -- and usable when at least one digit was read
 * and the value fits a port. So ":8a" is 8, ": 8" is 8, "-0" is 0, while
 * ":-1", ":abc" and ":65536" fail the whole URL.
 */
static int VmUrlStrtolPort(const char *z,int n,int *piPort)
{
	int i = 0,iVal = 0,nDigit = 0,bNeg = 0;
	while( i < n && (z[i] == ' ' || (z[i] >= '\t' && z[i] <= '\r')) ){
		i++;
	}
	if( i < n && (z[i] == '+' || z[i] == '-') ){
		bNeg = z[i] == '-';
		i++;
	}
	while( i < n && VmUrlIsDigit((unsigned char)z[i]) ){
		iVal = iVal * 10 + (z[i] - '0'); /* at most five bytes: no overflow */
		nDigit++;
		i++;
	}
	if( nDigit < 1 || (bNeg && iVal != 0) || iVal > 65535 ){
		return 0;
	}
	*piPort = iVal;
	return 1;
}
/*
 * php's URL parser (php_url_parse_ex2), as parse_url() and FILTER_VALIDATE_URL
 * need it, followed step for step because its order IS the behaviour. Returns
 * 0 where php returns FALSE.
 *
 * The first ':' decides the shape before anything else, a leading "//"
 * included: a valid scheme before it; else, when it sits before any '?'/'#',
 * a port ("a:80", and "//a/b:80", whose port is 80 although "/b:80" is its
 * path); else a "//" authority or a plain path. A ':' followed by up to five
 * digits running to the end or to a '/' is a port too, not a scheme ("a:80",
 * not "a:80?q"). Inside an authority the credentials split at the LAST '@'
 * and the first ':' before it, a host that fills the authority as "[...]"
 * keeps every ':' it holds, and otherwise the port hangs off the last ':' --
 * read only when no port was found already, and at most five bytes long. A
 * "file:///" URL has no authority; the path keeps the third slash unless the
 * fifth byte after the scheme's ':' is another ':' (php's drive-letter rule,
 * "file:///c:/x" is the path "c:/x").
 */
PH7_PRIVATE int PH7_VmUrlSplit(const char *z,int n,VmUrlParts *pOut)
{
	int s = 0,e,p,pp,i,iPort;
	SyZero(pOut,sizeof(VmUrlParts));
	for( e = 0 ; e < n && z[e] != ':' ; e++ ){}
	if( e >= n ){
		e = -1;
	}
	if( e > 0 ){
		for( p = 0 ; p < e ; p++ ){
			if( !VmUrlIsSchemeByte((unsigned char)z[p]) ){
				if( e + 1 < n && e < VmUrlFindAny(z,0,n,"?#") ){
					goto parse_port;
				}
				if( n > 1 && z[0] == '/' && z[1] == '/' ){
					s = 2;
					goto parse_host;
				}
				goto just_path;
			}
		}
		if( e + 1 == n ){
			/* "x:" -- the scheme is the whole URL */
			SyStringInitFromBuf(&pOut->sScheme,z,(sxu32)e);
			pOut->bScheme = 1;
			return 1;
		}
		if( z[e+1] != '/' ){
			for( p = e + 1 ; p < n && VmUrlIsDigit((unsigned char)z[p]) ; p++ ){}
			if( (p == n || z[p] == '/') && (p - e) < 7 ){
				goto parse_port;
			}
			SyStringInitFromBuf(&pOut->sScheme,z,(sxu32)e);
			pOut->bScheme = 1;
			s = e + 1;
			goto just_path;
		}
		SyStringInitFromBuf(&pOut->sScheme,z,(sxu32)e);
		pOut->bScheme = 1;
		if( !(e + 2 < n && z[e+2] == '/') ){
			s = e + 1;
			goto just_path;
		}
		s = e + 3;
		if( e == 4 && (z[0]|0x20) == 'f' && (z[1]|0x20) == 'i' && (z[2]|0x20) == 'l' && (z[3]|0x20) == 'e'
		 && e + 3 < n && z[e+3] == '/' ){
			if( e + 5 < n && z[e+5] == ':' ){
				s = e + 4;
			}
			goto just_path;
		}
		goto parse_host;
	}
	if( e == 0 ){
parse_port:
		p = e + 1;
		for( pp = p ; pp < n && pp - p < 6 && VmUrlIsDigit((unsigned char)z[pp]) ; pp++ ){}
		if( pp - p > 0 && pp - p < 6 && (pp == n || z[pp] == '/') ){
			if( !VmUrlStrtolPort(&z[p],pp - p,&iPort) ){
				return 0;
			}
			pOut->iPort = iPort;
			pOut->bPort = 1;
			if( s + 1 < n && z[s] == '/' && z[s+1] == '/' ){
				s += 2;
			}
		}else if( p == pp && pp == n ){
			return 0;
		}else if( s + 1 < n && z[s] == '/' && z[s+1] == '/' ){
			s += 2;
		}else{
			goto just_path;
		}
	}else if( n > 1 && z[0] == '/' && z[1] == '/' ){
		s = 2;
	}else{
		goto just_path;
	}
parse_host:
	e = VmUrlFindAny(z,s,n,"/?#");
	/* the credentials: the LAST '@', and the first ':' before it */
	for( p = e - 1 ; p >= s && z[p] != '@' ; p-- ){}
	if( p >= s ){
		for( pp = s ; pp < p && z[pp] != ':' ; pp++ ){}
		if( pp < p ){
			SyStringInitFromBuf(&pOut->sUser,&z[s],(sxu32)(pp - s));
			SyStringInitFromBuf(&pOut->sPass,&z[pp+1],(sxu32)(p - pp - 1));
			pOut->bUser = pOut->bPass = 1;
		}else{
			SyStringInitFromBuf(&pOut->sUser,&z[s],(sxu32)(p - s));
			pOut->bUser = 1;
		}
		s = p + 1;
	}
	/* the port: none scanned for a "[...]" host, else off the last ':' */
	p = -1;
	if( !(s < n && z[s] == '[' && e > s && z[e-1] == ']') ){
		for( i = e - 1 ; i >= s ; i-- ){
			if( z[i] == ':' ){
				p = i;
				break;
			}
		}
	}
	if( p >= 0 ){
		if( !(pOut->bPort && pOut->iPort != 0) ){
			int nSpan = e - (p + 1),nC;
			if( nSpan > 5 ){
				return 0; /* a port is at most five bytes */
			}
			if( nSpan > 0 ){
				/* strtol stops at a NUL as the C string copy would */
				for( nC = 0 ; nC < nSpan && z[p+1+nC] != 0 ; nC++ ){}
				if( !VmUrlStrtolPort(&z[p+1],nC,&iPort) ){
					return 0;
				}
				pOut->iPort = iPort;
				pOut->bPort = 1;
			}
		}
	}else{
		p = e;
	}
	if( p - s < 1 ){
		/* an authority needs a host: "//", "http://" and ":80" are FALSE */
		return 0;
	}
	SyStringInitFromBuf(&pOut->sHost,&z[s],(sxu32)(p - s));
	pOut->bHost = 1;
	if( e == n ){
		return 1;
	}
	s = e;
just_path:
	/* the fragment is taken first, the query only from what precedes it */
	e = n;
	for( p = s ; p < e && z[p] != '#' ; p++ ){}
	if( p < e ){
		SyStringInitFromBuf(&pOut->sFragment,&z[p+1],(sxu32)(e - p - 1));
		pOut->bFragment = 1;
		e = p;
	}
	for( p = s ; p < e && z[p] != '?' ; p++ ){}
	if( p < e ){
		SyStringInitFromBuf(&pOut->sQuery,&z[p+1],(sxu32)(e - p - 1));
		pOut->bQuery = 1;
		e = p;
	}
	if( s < e || s == n ){
		/* "" is an empty PATH, not a URL with no components */
		SyStringInitFromBuf(&pOut->sPath,&z[s],(sxu32)(e - s));
		pOut->bPath = 1;
	}
	return 1;
}
/*
 * Emit one parsed component into pValue, replacing control bytes with '_'.
 *
 * php runs php_replace_controlchars_ex over every string component it returns,
 * so a URL carrying a raw NUL, newline or DEL cannot smuggle it through into
 * whatever the caller splices the component into (a header, a log line, a
 * redirect). Bytes >= 0x80 are deliberately left alone -- php only folds the
 * ASCII control range.
 */
static void VmUrlSetComponent(ph7_value *pValue,const SyString *pComp)
{
	const char *z = pComp->zString;
	sxu32 n = pComp->nByte,i,iRun = 0;
	if( n < 1 || z == 0 ){
		ph7_value_string(pValue,"",0);
		return;
	}
	for( i = 0 ; i < n ; ++i ){
		unsigned char c = (unsigned char)z[i];
		if( c < 0x20 || c == 0x7f ){
			if( i > iRun ){
				ph7_value_string(pValue,&z[iRun],(int)(i - iRun));
			}
			ph7_value_string(pValue,"_",1);
			iRun = i + 1;
		}
	}
	if( n > iRun ){
		ph7_value_string(pValue,&z[iRun],(int)(n - iRun));
	}
}
PH7_PRIVATE int vm_builtin_parse_url(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zStr; /* Input string */
	VmUrlParts sUrl;  /* Parse of the given URI */
	SyString *pComp;
	int bHave;
	int nLen;
	if( nArg < 1 || !ph7_value_is_string(apArg[0]) ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the given URI. An empty string is NOT a failure: php parses it as
	 * an empty path. */
	zStr = ph7_value_to_string(apArg[0],&nLen);
	if( nLen < 0 ){
		nLen = 0;
	}
	if( !PH7_VmUrlSplit(zStr,nLen,&sUrl) ){
		/* Malformed input,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nArg > 1 && PH7_ValueToIntSat(apArg[1]) >= 0 ){
		/* Refer to constant.c for constants values (php's PHP_URL_* are 0-based;
		 * PHL used to number them from 1, so every literal component id selected
		 * the WRONG field -- and the constants' own tests only asserted "%d",
		 * which any numbering satisfies). A negative id means "the whole array",
		 * which is what the default $component = -1 relies on. */
		int nComponent = PH7_ValueToIntSat(apArg[1]);
		pComp = 0;
		bHave = 0;
		switch(nComponent){
		case 0: /* PHP_URL_SCHEME */   pComp = &sUrl.sScheme;   bHave = sUrl.bScheme;   break;
		case 1: /* PHP_URL_HOST */     pComp = &sUrl.sHost;     bHave = sUrl.bHost;     break;
		case 2: /* PHP_URL_PORT */
			if( sUrl.bPort ){
				ph7_result_int(pCtx,sUrl.iPort);
			}else{
				ph7_result_null(pCtx);
			}
			return PH7_OK;
		case 3: /* PHP_URL_USER */     pComp = &sUrl.sUser;     bHave = sUrl.bUser;     break;
		case 4: /* PHP_URL_PASS */     pComp = &sUrl.sPass;     bHave = sUrl.bPass;     break;
		case 5: /* PHP_URL_PATH */     pComp = &sUrl.sPath;     bHave = sUrl.bPath;     break;
		case 6: /* PHP_URL_QUERY */    pComp = &sUrl.sQuery;    bHave = sUrl.bQuery;    break;
		case 7: /* PHP_URL_FRAGMENT */ pComp = &sUrl.sFragment; bHave = sUrl.bFragment; break;
		default:
			return PH7_VmThrowException(pCtx,"ValueError",
				"parse_url(): Argument #2 ($component) must be a valid URL component identifier, %qd given",
				ph7_value_to_int64(apArg[1]));   /* (the id as given, not its saturated read) */
		}
		if( bHave ){
			ph7_value *pOut = ph7_context_new_scalar(pCtx);
			if( pOut == 0 ){
				ph7_context_throw_error(pCtx,PH7_CTX_ERR,"PH7 engine is running out of memory");
				ph7_result_bool(pCtx,0);
				return PH7_OK;
			}
			VmUrlSetComponent(pOut,pComp);
			ph7_result_value(pCtx,pOut);
		}else{
			/* No available value,return NULL */
			ph7_result_null(pCtx);
		}
	}else{
		ph7_value *pArray,*pValue;
		/* Return an associative array */
		pArray = ph7_context_new_array(pCtx);  /* Empty array */
		pValue = ph7_context_new_scalar(pCtx); /* Array value */
		if( pArray == 0 || pValue == 0 ){
			/* Out of memory */
			ph7_context_throw_error(pCtx,PH7_CTX_ERR,"PH7 engine is running out of memory");
			/* Return false */
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		/* Fill the array, in php's key order. A component is emitted whenever it
		 * is PRESENT, even when empty -- parse_url("?") is ['query'=>'']. */
		if( sUrl.bScheme ){
			VmUrlSetComponent(pValue,&sUrl.sScheme);
			ph7_array_add_strkey_elem(pArray,"scheme",pValue); /* Will make it's own copy */
			ph7_value_reset_string_cursor(pValue);
		}
		if( sUrl.bHost ){
			VmUrlSetComponent(pValue,&sUrl.sHost);
			ph7_array_add_strkey_elem(pArray,"host",pValue);
			ph7_value_reset_string_cursor(pValue);
		}
		if( sUrl.bPort ){
			ph7_value_int(pValue,sUrl.iPort);
			ph7_array_add_strkey_elem(pArray,"port",pValue);
			ph7_value_reset_string_cursor(pValue);
		}
		if( sUrl.bUser ){
			VmUrlSetComponent(pValue,&sUrl.sUser);
			ph7_array_add_strkey_elem(pArray,"user",pValue);
			ph7_value_reset_string_cursor(pValue);
		}
		if( sUrl.bPass ){
			VmUrlSetComponent(pValue,&sUrl.sPass);
			ph7_array_add_strkey_elem(pArray,"pass",pValue);
			ph7_value_reset_string_cursor(pValue);
		}
		if( sUrl.bPath ){
			VmUrlSetComponent(pValue,&sUrl.sPath);
			ph7_array_add_strkey_elem(pArray,"path",pValue);
			ph7_value_reset_string_cursor(pValue);
		}
		if( sUrl.bQuery ){
			VmUrlSetComponent(pValue,&sUrl.sQuery);
			ph7_array_add_strkey_elem(pArray,"query",pValue);
			ph7_value_reset_string_cursor(pValue);
		}
		if( sUrl.bFragment ){
			VmUrlSetComponent(pValue,&sUrl.sFragment);
			ph7_array_add_strkey_elem(pArray,"fragment",pValue);
		}
		/* Return the created array */
		ph7_result_value(pCtx,pArray);
		/* NOTE:
		 * Don't worry about freeing 'pValue',everything will be released
		 * automatically as soon we return from this function.
		 */
	}
	/* All done */
	return PH7_OK;
}

/*
 * Section:
 *   Array related routines.
 * Status:
 *    Stable.
 * Note 2012-5-21 01:04:15:
 *  Array related functions that need access to the underlying
 *  virtual machine are implemented here rather than 'hashmap.c'
 */
/*
 * The [compact()] function store it's state information in an instance
 * of the following structure.
 */
struct compact_data
{
	ph7_value *pArray;  /* Target array */
	int nRecCount;      /* Recursion count */
	ph7_context *pCtx;  /* Call context, for php's two warnings */
	int iArg;           /* 1-based ARGUMENT this element came from: php names the
	                     * argument even for an element found inside a nested
	                     * array, never the element's own position. */
	sxi32 rcThrow;      /* The "Recursion detected" refusal, once raised */
};
/*
 * php's two compact() diagnostics, both E_WARNING and both non-fatal (the entry
 * is skipped and the rest of the call proceeds): a name that is neither a string
 * nor an array of strings, and a string naming a variable the frame does not
 * have. PHL emitted neither, so compact(1) and compact('typo') answered a
 * shorter array with nothing said -- the caller's only clue that a name was
 * dropped was the array's own size.
 */
static void VmCompactBadName(ph7_context *pCtx,int iArg,ph7_value *pValue)
{
	char zGiven[64];
	ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
		"Argument #%d must be string or array of strings, %s given",
		iArg,VmValueGivenName(pValue,zGiven,sizeof(zGiven)));
}
static void VmCompactUndefined(ph7_context *pCtx,SyString *pVar)
{
	if( pVar->nByte == sizeof("this")-1
	 && SyMemcmp(pVar->zString,"this",sizeof("this")-1) == 0 ){
		/* php's one silent miss here: `compact('this')` outside an object context
		 * skips the name and says nothing -- `$this` is not a variable, so it is
		 * not an undefined one either, and compact() is the one door that neither
		 * warns nor throws for it. */
		return;
	}
	ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
		"Undefined variable $%.*s",(int)pVar->nByte,pVar->zString);
}
static int VmCompactCallback(ph7_value *pKey,ph7_value *pValue,void *pUserData);
/*
 * Walk one array of names for [compact()]. php marks every such array while it is
 * inside it (the top-level argument too): meeting a marked one again means the list
 * holds itself, and php throws "Recursion detected" and stops there.
 */
static int VmCompactWalk(ph7_hashmap *pMap,struct compact_data *pData)
{
	int rc;
	if( pMap->iFlags & HASHMAP_COMPACTING ){
		pData->rcThrow = PH7_VmThrowException(pData->pCtx,"Error","Recursion detected");
		return SXERR_ABORT;
	}
	pMap->iFlags |= HASHMAP_COMPACTING;
	rc = PH7_HashmapWalk(pMap,VmCompactCallback,pData);
	pMap->iFlags &= ~HASHMAP_COMPACTING;
	return rc;
}
/*
 * Walker callback for the [compact()] function defined below.
 */
static int VmCompactCallback(ph7_value *pKey,ph7_value *pValue,void *pUserData)
{
	struct compact_data *pData = (struct compact_data *)pUserData;
	ph7_value *pArray = (ph7_value *)pData->pArray;
	ph7_vm *pVm = pArray->pVm;
	/* Act according to the hashmap value */
	if( ph7_value_is_string(pValue) ){
		SyString sVar;
		SyStringInitFromBuf(&sVar,SyBlobData(&pValue->sBlob),SyBlobLength(&pValue->sBlob));
		/* Query the current frame. An EMPTY name is looked up like any other:
		 * php reports it as "Undefined variable $" rather than skipping it. */
		pKey = VmExtractMemObj(pVm,&sVar,FALSE,FALSE);
		/* ^
		 * | Avoid wasting variable and use 'pKey' instead
		 */
		if( pKey ){
			/* Perform the insertion */
			ph7_array_add_elem(pArray,pValue/* Variable name*/,pKey/* Variable value */);
		}else{
			VmCompactUndefined(pData->pCtx,&sVar);
		}
	}else if( ph7_value_is_array(pValue) ){
		/* Recursively traverse this array. Past the depth cap the element is
		 * dropped in silence, as it always was: the cap is PHL's own guard and
		 * the "must be string or array of strings" warning would be a lie about
		 * an argument that IS an array of strings. */
		if( pData->nRecCount < 32 ){
			int rc;
			pData->nRecCount++;
			rc = VmCompactWalk((ph7_hashmap *)pValue->x.pOther,pData);
			pData->nRecCount--;
			return rc;
		}
	}else{
		VmCompactBadName(pData->pCtx,pData->iArg,pValue);
	}
	return SXRET_OK;
}
/*
 * array compact(mixed $varname [, mixed $... ])
 *  Create array containing variables and their values.
 *  For each of these, compact() looks for a variable with that name
 *  in the current symbol table and adds it to the output array such
 *  that the variable name becomes the key and the contents of the variable
 *  become the value for that key. In short, it does the opposite of extract().
 *  Any strings that are not set will simply be skipped.
 * Parameters
 *  $varname
 *   compact() takes a variable number of parameters. Each parameter can be either
 *   a string containing the name of the variable, or an array of variable names.
 *   The array can contain other arrays of variable names inside it; compact() handles
 *   it recursively.
 * Return
 *  The output array with all the variables added to it or NULL on failure
 */
PH7_PRIVATE int vm_builtin_compact(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_value *pArray,*pObj;
	ph7_vm *pVm = pCtx->pVm;
	const char *zName;
	SyString sVar;
	int i,nLen;
	if( nArg < 1 ){
		/* Missing arguments,return NULL */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* php screens the arity first (above, and the arity table before it), then the
	 * call shape: the names are looked up in the CALLER's scope, which a dynamic
	 * call does not have. */
	{
		sxi32 rc = PH7_VmForbidDynamicCall(pCtx);
		if( rc != PH7_OK ){
			return rc;
		}
	}
	/* Create the array */
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		/* Out of memory */
		ph7_context_throw_error(pCtx,PH7_CTX_ERR,"PH7 engine is running out of memory");
		/* Return NULL */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* Perform the requested operation */
	for( i = 0 ; i < nArg ; i++ ){
		if( !ph7_value_is_string(apArg[i]) ){
			if( ph7_value_is_array(apArg[i]) ){
				struct compact_data sData;
				ph7_hashmap *pMap = (ph7_hashmap *)apArg[i]->x.pOther;
				/* Recursively walk the array */
				sData.nRecCount = 0;
				sData.pArray = pArray;
				sData.pCtx = pCtx;
				sData.iArg = i + 1;
				sData.rcThrow = PH7_OK;
				VmCompactWalk(pMap,&sData);
				if( sData.rcThrow != PH7_OK ){
					return sData.rcThrow;
				}
			}else{
				VmCompactBadName(pCtx,i + 1,apArg[i]);
			}
		}else{
			/* Extract variable name. An EMPTY one is looked up like any other:
			 * php reports it as "Undefined variable $" rather than skipping it. */
			zName = ph7_value_to_string(apArg[i],&nLen);
			SyStringInitFromBuf(&sVar,zName,nLen);
			/* Check if the variable is available in the current frame */
			pObj = VmExtractMemObj(pVm,&sVar,FALSE,FALSE);
			if( pObj ){
				ph7_array_add_elem(pArray,apArg[i]/*Variable name*/,pObj/* Variable value */);
			}else{
				VmCompactUndefined(pCtx,&sVar);
			}
		}
	}
	/* Return the array */
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * The [import_request_variables()] function store it's state information
 * in an instance of the following structure.
 */
typedef struct extract_aux_data extract_aux_data;
struct extract_aux_data
{
	ph7_vm *pVm;          /* VM that own this instance */
	int iCount;           /* Number of variables successfully imported  */
	const char *zPrefix;  /* Prefix name */
	int Prefixlen;        /* Prefix  length */
	char zWorker[1024];   /* Working buffer */
};
/*
 * php's php_valid_var_name(): a legal PHP variable name matches
 * [A-Za-z_\x80-\xff][A-Za-z0-9_\x80-\xff]* . Byte-wise and locale-free on
 * purpose (php has been locale-independent here since 8.0); the high-byte
 * range is what lets UTF-8 identifiers through. extract() drops every key
 * that does not pass, instead of installing an unreachable variable.
 */
static int VmIsValidVarName(const char *zName,sxu32 nByte)
{
	unsigned char c;
	sxu32 i;
	if( nByte < 1 ){
		return FALSE;
	}
	c = (unsigned char)zName[0];
	if( c != '_' && !(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') && c < 0x80 ){
		return FALSE;
	}
	for( i = 1 ; i < nByte ; ++i ){
		c = (unsigned char)zName[i];
		if( c != '_' && !(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z')
		 && !(c >= '0' && c <= '9') && c < 0x80 ){
			return FALSE;
		}
	}
	return TRUE;
}
/* TRUE when the name is exactly "this": php refuses to re-assign $this. */
static int VmExtractIsThis(const char *zName,sxu32 nByte)
{
	return nByte == sizeof("this")-1 && SyMemcmp(zName,"this",sizeof("this")-1) == 0;
}
/*
 * TRUE when the name belongs to the superglobal table ($GLOBALS, $_SERVER,
 * $_GET, …). php hands extract() a per-frame symbol table that holds no
 * superglobal, so such a key lands in the LOCAL table and the real superglobal
 * is untouched. In PHL the name resolves to the superglobal SLOT itself
 * (VmExtractMemObj consults hSuper first), so a plain store would replace
 * $GLOBALS/$_SERVER with the imported value and take the whole symbol table /
 * request environment with it. Those keys are dropped instead — a prefixed
 * name ($p__SERVER) is a normal local and stores fine.
 */
static int VmExtractIsProtected(ph7_vm *pVm,const char *zName,sxu32 nByte)
{
	return PH7_VmSuperGet(&(*pVm),zName,nByte) != 0;
}
/*
 * What php does with such a name. Its symbol table is the GLOBAL frame's own
 * table at global scope, and that table holds every superglobal but $GLOBALS
 * (php 8.1 took that one out) -- so there `_GET` is an ordinary variable that
 * extract() finds and overwrites. A function's table holds none of them: the
 * name becomes a local no `$_GET` can ever read, which php still counts. And
 * `GLOBALS` is never in any table, so it is always such a hidden local.
 *   VM_EXTRACT_SUPER_GLOBAL  the superglobal itself is the target
 *   VM_EXTRACT_SUPER_HIDDEN  counted, stored nowhere a script can see
 */
#define VM_EXTRACT_SUPER_GLOBAL 1
#define VM_EXTRACT_SUPER_HIDDEN 2
static int VmExtractSuperKind(ph7_vm *pVm,const char *zName,sxu32 nByte)
{
	VmFrame *pFrame;
	if( !VmExtractIsProtected(pVm,zName,nByte) ){
		return 0;
	}
	if( nByte == sizeof("GLOBALS")-1 && SyMemcmp(zName,"GLOBALS",nByte) == 0 ){
		return VM_EXTRACT_SUPER_HIDDEN;
	}
	pFrame = VmSkipExceptionFrames(pVm->pFrame);
	return (pFrame && pFrame->pParent == 0) ? VM_EXTRACT_SUPER_GLOBAL : VM_EXTRACT_SUPER_HIDDEN;
}
/*
 * TRUE when the calling frame already holds this variable name.
 * "this" and the superglobals always answer FALSE, matching the symbol table
 * php hands extract(): $this is bound implicitly and superglobals live outside
 * the frame. So EXTR_IF_EXISTS/EXTR_PREFIX_IF_EXISTS skip those keys (php-exact)
 * and EXTR_PREFIX_SAME takes its not-a-collision branch.
 */
static int VmExtractVarExists(ph7_vm *pVm,const char *zName,sxu32 nByte)
{
	SyString sVar;
	if( VmExtractIsThis(zName,nByte) ){
		return FALSE;
	}
	if( VmExtractIsProtected(pVm,zName,nByte) ){
		/* (the global scope's table holds the superglobals, $GLOBALS aside) */
		return VmExtractSuperKind(pVm,zName,nByte) == VM_EXTRACT_SUPER_GLOBAL;
	}
	SyStringInitFromBuf(&sVar,zName,nByte);
	return VmExtractMemObj(pVm,&sVar,FALSE,FALSE) != 0;
}
/*
 * Create-or-overwrite a variable of the calling frame with a copy of pValue.
 * Returns TRUE when the variable was written (php counts exactly those).
 */
/*
 * EXTR_REFS: bind the imported NAME to the array element's own slot instead of copying
 * the value, so a later write through the variable reaches the caller's array — php's
 * by-reference extraction. The binding is registered (PH7_VmBindVarSlot), which is what
 * makes the element count the new name as a holder and read as a reference.
 *
 * The name is DUPLICATED: the symbol table keeps the pointer it is given, and the caller's
 * is a scratch blob the next entry reuses.
 */
static int VmExtractBindVar(ph7_vm *pVm,const char *zName,sxu32 nByte,sxu32 nIdx)
{
	VmFrame *pFrame = VmSkipExceptionFrames(pVm->pFrame);
	char *zDup;
	if( nIdx == SXU32_HIGH ){
		return FALSE;
	}
	zDup = SyMemBackendStrDup(&pVm->sAllocator,zName,nByte);
	if( zDup == 0 ){
		return FALSE;
	}
	if( pFrame->pParent != 0 ){
		/* the copy is this activation's, freed with it (PH7_VmFrameFreeDupNames) */
		SySetPut(&pFrame->aDupName,(const void *)&zDup);
	}
	PH7_VmBindVarSlot(&(*pVm),pFrame,zDup,nByte,nIdx);
	return TRUE;
}
/* Answers TRUE when stored, FALSE when not, and the status of a throw (an
 * exception code, never TRUE or FALSE) when a typed property refused it. */
static sxi32 VmExtractStoreVar(ph7_vm *pVm,const char *zName,sxu32 nByte,ph7_value *pValue)
{
	ph7_value *pObj;
	SyString sVar;
	SyStringInitFromBuf(&sVar,zName,nByte);
	/* bDup: the name lives in a scratch blob that is reused by the next entry */
	pObj = VmExtractMemObj(pVm,&sVar,TRUE,TRUE);
	if( pObj == 0 ){
		return FALSE;
	}
	if( pObj->nIdx != SXU32_HIGH && PH7_VM_STORE_FILTERED(pVm,pObj->nIdx) ){
		/* The variable is a reference held by a typed property: php's
		 * ZEND_TRY_ASSIGN_COPY coerces the value to the property's type or
		 * refuses it, and a refusal ends extract() there. */
		sxu32 nIdx = pObj->nIdx;
		ph7_value sVal;
		sxi32 rc;
		PH7_MemObjInit(pVm,&sVal);
		PH7_MemObjStore(pValue,&sVal);
		rc = VmEnforcePropertyTypeOnStore(&(*pVm),nIdx,&sVal,VM_TYPED_STORE_VIA_REF);
		if( rc != SXRET_OK ){
			PH7_MemObjRelease(&sVal);
			return rc;
		}
		pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nIdx);
		if( pObj ){
			PH7_MemObjStore(&sVal,pObj);
		}
		PH7_MemObjRelease(&sVal);
		return TRUE;
	}
	PH7_MemObjStore(pValue,pObj);
	return TRUE;
}
/*
 * Build php's prefixed name "<prefix>_<key>" (php_prefix_varname with
 * add_underscore): the separator is unconditional, so an empty prefix still
 * yields "_key" exactly like php.
 */
static sxi32 VmExtractPrefixName(SyBlob *pOut,const char *zPrefix,int nPrefix,
	const char *zKey,sxu32 nKey)
{
	SyBlobReset(pOut);
	if( nPrefix > 0 && SyBlobAppend(pOut,zPrefix,(sxu32)nPrefix) != SXRET_OK ){
		return SXERR_MEM;
	}
	if( SyBlobAppend(pOut,"_",sizeof(char)) != SXRET_OK ){
		return SXERR_MEM;
	}
	if( nKey > 0 && SyBlobAppend(pOut,zKey,nKey) != SXRET_OK ){
		return SXERR_MEM;
	}
	return SXRET_OK;
}
/* What to do with one array entry, decided by the extract mode. */
#define VM_EXTRACT_DROP     0 /* php skips this key entirely */
#define VM_EXTRACT_PLAIN    1 /* install under the key itself */
#define VM_EXTRACT_PREFIX   2 /* install under "<prefix>_<key>" */
/*
 * int extract(array &$array[,int $flags = EXTR_OVERWRITE[,string $prefix = "" ]])
 *   Import variables into the current symbol table from an array.
 *
 * $flags is php's ENUM (PH7_EXTR_* in ph7int.h), not a bitmask: the mode is
 * (flags & 0xff) and anything above EXTR_IF_EXISTS(6) is a ValueError. The
 * modes, mirroring php's per-mode helpers in ext/standard/array.c:
 *   EXTR_OVERWRITE(0)        collisions overwrite
 *   EXTR_SKIP(1)             collisions keep the existing variable
 *   EXTR_PREFIX_SAME(2)      collisions install "<prefix>_<key>"
 *   EXTR_PREFIX_ALL(3)       every key installs as "<prefix>_<key>"
 *   EXTR_PREFIX_INVALID(4)   only illegal names (and numeric keys) get prefixed
 *   EXTR_PREFIX_IF_EXISTS(5) install "<prefix>_<key>" only if <key> exists
 *   EXTR_IF_EXISTS(6)        overwrite only variables that already exist
 * Modes 2..5 require $prefix (php: `is required when using this extract type`),
 * a non-empty $prefix must itself be a legal identifier, and a key whose final
 * name is not a legal variable name is dropped rather than installed. Only
 * EXTR_PREFIX_ALL/EXTR_PREFIX_INVALID look at numeric keys at all.
 *
 * $this is never a target: php throws `Cannot re-assign $this` where a store
 * would land on it, and skips it where a store would not (EXTR_SKIP), and
 * $GLOBALS is never clobbered.
 * Return
 *   Returns the number of variables successfully imported into the symbol table.
 */
PH7_PRIVATE int vm_builtin_extract(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_hashmap_node *pEntry;
	ph7_hashmap *pMap;
	const char *zPrefix = 0;
	sxi64 iFlags = PH7_EXTR_OVERWRITE;
	sxi64 iCount = 0;
	ph7_value sValue;
	SyBlob sWorker;
	int nPrefix = 0;
	sxi32 rc = PH7_OK;
	int iType;
	sxu32 n;
	if( !ph7_value_is_array(apArg[0]) ){
		char zBuf[64];
		return PH7_VmThrowException(pCtx,"TypeError",
			"extract(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zBuf,sizeof(zBuf)));
	}
	if( nArg > 1 ){
		rc = PH7_IntArgResolve(pCtx,apArg[1],"extract",2,"$flags","int",&iFlags);
		if( rc != PH7_OK ){
			return rc;
		}
	}
	/* php: the mode is the low byte; EXTR_REFS(0x100) rides above it */
	iType = (int)(iFlags & 0xff);
	if( iType > PH7_EXTR_IF_EXISTS ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"extract(): Argument #2 ($flags) must be a valid extract type");
	}
	if( iType > PH7_EXTR_SKIP && iType <= PH7_EXTR_PREFIX_IF_EXISTS && nArg < 3 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"extract(): Argument #3 ($prefix) is required when using this extract type");
	}
	if( nArg > 2 ){
		zPrefix = ph7_value_to_string(apArg[2],&nPrefix);
		if( nPrefix > 0 && !VmIsValidVarName(zPrefix,(sxu32)nPrefix) ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"extract(): Argument #3 ($prefix) must be a valid identifier");
		}
	}
	/* Every argument screen above runs first in php too; the call shape is the last
	 * refusal before the walk, because the walk writes into the CALLER's scope. */
	if( (rc = PH7_VmForbidDynamicCall(pCtx)) != PH7_OK ){
		return rc;
	}
	/* Point to the target hashmap */
	pMap = (ph7_hashmap *)apArg[0]->x.pOther;
	if( pMap->nEntry < 1 ){
		/* Empty map,return  0 */
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	SyBlobInit(&sWorker,&pVm->sAllocator);
	PH7_MemObjInit(pVm,&sValue);
	/* php walks a COPY of the array, so an entry that overwrites the caller's own
	 * array variable ($arr = ['arr'=>1]; extract($arr)) cannot pull the map from
	 * under the walk. Pinning the map for the walk is the same guarantee. */
	pMap->iRef++;
	pEntry = pMap->pFirst;
	/* pFirst walks the insertion order through pPrev — PH7 links the entry list
	 * in reverse (same traversal PH7_HashmapWalk uses). */
	for( n = pMap->nEntry ; n > 0 && pEntry ; --n, pEntry = pEntry->pPrev ){
		const char *zKey, *zFinal;
		sxu32 nKey, nFinal;
		char zNum[32];
		int bIntKey, iAction;
		/* Work off a COPY of the entry value. Installing a variable used to grow
		 * pVm->aMemObj and dangle a pointer into it (this is why the walk API
		 * hands out copies too); P1's fixed segments retired that, but the copy
		 * still earns its place for the reference discipline below. The
		 * release comes FIRST so it covers every continue/goto below: the load
		 * takes a reference on an array/object value and does not drop the one
		 * the previous entry left behind (PH7_HashmapWalk releases per iteration
		 * for the same reason — without it a whole-array extract() pins every
		 * value it copied, and their destructors never run). */
		PH7_MemObjRelease(&sValue);
		PH7_HashmapExtractNodeValue(pEntry,&sValue,FALSE);
		bIntKey = (pEntry->iType == HASHMAP_INT_NODE);
		if( bIntKey ){
			/* Only the two prefixing modes below ever look at a numeric key */
			nKey = SyBufferFormat(zNum,sizeof(zNum),"%qd",pEntry->xKey.iKey);
			zKey = zNum;
		}else{
			zKey = (const char *)SyBlobData(&pEntry->xKey.sKey);
			nKey = SyBlobLength(&pEntry->xKey.sKey);
		}
		iAction = VM_EXTRACT_DROP;
		switch( iType ){
		case PH7_EXTR_OVERWRITE:
			if( bIntKey || !VmIsValidVarName(zKey,nKey) ){
				break;
			}
			if( VmExtractIsThis(zKey,nKey) ){
				goto this_error;
			}
			iAction = VM_EXTRACT_PLAIN;
			break;
		case PH7_EXTR_SKIP:
			if( bIntKey || !VmIsValidVarName(zKey,nKey) || VmExtractIsThis(zKey,nKey) ){
				break;
			}
			if( VmExtractVarExists(pVm,zKey,nKey) ){
				break; /* collision: keep the existing variable */
			}
			iAction = VM_EXTRACT_PLAIN;
			break;
		case PH7_EXTR_IF_EXISTS:
			if( bIntKey || !VmExtractVarExists(pVm,zKey,nKey) ){
				break;
			}
			if( !VmIsValidVarName(zKey,nKey) ){
				break;
			}
			if( VmExtractIsThis(zKey,nKey) ){
				goto this_error;
			}
			iAction = VM_EXTRACT_PLAIN;
			break;
		case PH7_EXTR_PREFIX_SAME:
			if( bIntKey || nKey < 1 ){
				break;
			}
			if( VmExtractVarExists(pVm,zKey,nKey) ){
				iAction = VM_EXTRACT_PREFIX; /* collision */
			}else if( !VmIsValidVarName(zKey,nKey) ){
				break;
			}else{
				/* $this cannot be a target, but its prefixed form can */
				iAction = VmExtractIsThis(zKey,nKey) ? VM_EXTRACT_PREFIX : VM_EXTRACT_PLAIN;
			}
			break;
		case PH7_EXTR_PREFIX_ALL:
			if( !bIntKey && nKey < 1 ){
				break;
			}
			iAction = VM_EXTRACT_PREFIX;
			break;
		case PH7_EXTR_PREFIX_INVALID:
			iAction = (bIntKey || !VmIsValidVarName(zKey,nKey) || VmExtractIsThis(zKey,nKey))
				? VM_EXTRACT_PREFIX : VM_EXTRACT_PLAIN;
			break;
		case PH7_EXTR_PREFIX_IF_EXISTS:
			if( !bIntKey && VmExtractVarExists(pVm,zKey,nKey) ){
				iAction = VM_EXTRACT_PREFIX;
			}
			break;
		default:
			break;
		}
		if( iAction == VM_EXTRACT_DROP ){
			continue;
		}
		if( iAction == VM_EXTRACT_PREFIX ){
			if( VmExtractPrefixName(&sWorker,zPrefix,nPrefix,zKey,nKey) != SXRET_OK ){
				rc = PH7_VmThrowException(pCtx,"Error","PH7 engine is running out of memory");
				goto done;
			}
			zFinal = (const char *)SyBlobData(&sWorker);
			nFinal = SyBlobLength(&sWorker);
			if( !VmIsValidVarName(zFinal,nFinal) ){
				continue; /* php drops a prefixed name that is not an identifier */
			}
			if( VmExtractIsThis(zFinal,nFinal) ){
				goto this_error;
			}
		}else{
			int iSuper = VmExtractSuperKind(pVm,zKey,nKey);
			if( iSuper == VM_EXTRACT_SUPER_HIDDEN ){
				/* php makes a local no script can read, and counts it */
				iCount++;
				continue;
			}
			if( iSuper == VM_EXTRACT_SUPER_GLOBAL && (iFlags & PH7_EXTR_REFS) ){
				/* the superglobal itself, by VALUE: a superglobal slot cannot be
				 * re-bound to another variable here */
				sxi32 rcStore = VmExtractStoreVar(pVm,zKey,nKey,&sValue);
				if( rcStore == TRUE ){
					iCount++;
				}else if( rcStore != FALSE ){
					rc = rcStore;
					goto done;
				}
				continue;
			}
			zFinal = zKey;
			nFinal = nKey;
		}
		if( iFlags & PH7_EXTR_REFS ){
			/* Bind to the element's own slot (php's EXTR_REFS) rather than copying */
			if( VmExtractBindVar(pVm,zFinal,nFinal,pEntry->nValIdx) ){
				iCount++;
			}
		}else{
			sxi32 rcStore = VmExtractStoreVar(pVm,zFinal,nFinal,&sValue);
			if( rcStore == TRUE ){
				iCount++;
			}else if( rcStore != FALSE ){
				rc = rcStore;   /* a typed reference refused the value */
				goto done;
			}
		}
		continue;
this_error:
		rc = PH7_VmThrowException(pCtx,"Error","Cannot re-assign $this");
		goto done;
	}
	/* Number of variables successfully imported */
	ph7_result_int64(pCtx,iCount);
done:
	PH7_MemObjRelease(&sValue);
	SyBlobRelease(&sWorker);
	PH7_HashmapUnref(pMap);
	return rc;
}
/*
 * Worker callback for the [import_request_variables()] function
 * defined below.
 */
static int VmImportRequestCallback(ph7_value *pKey,ph7_value *pValue,void *pUserData)
{
	extract_aux_data *pAux = (extract_aux_data *)pUserData;
	ph7_vm *pVm = pAux->pVm;
	ph7_value *pObj;
	SyString sVar;
	/* Perform a string cast */
	PH7_MemObjToString(pKey);
	if( SyBlobLength(&pKey->sBlob) < 1 ){
		/* Unavailable variable name */
		return SXRET_OK;
	}
	sVar.nByte = 0; /* cc warning */
	if( pAux->Prefixlen > 0 ){
		sVar.nByte = (sxu32)SyBufferFormat(pAux->zWorker,sizeof(pAux->zWorker),"%.*s%.*s",
			pAux->Prefixlen,pAux->zPrefix,
			SyBlobLength(&pKey->sBlob),SyBlobData(&pKey->sBlob)
			);
	}else{
		sVar.nByte = (sxu32) SyMemcpy(SyBlobData(&pKey->sBlob),pAux->zWorker,
			SXMIN(SyBlobLength(&pKey->sBlob),sizeof(pAux->zWorker)));
	}
	sVar.zString = pAux->zWorker;
	/* Extract the variable */
	pObj = VmExtractMemObj(pVm,&sVar,TRUE,TRUE);
	if( pObj ){
		PH7_MemObjStore(pValue,pObj);
	}
	return SXRET_OK;
}
/*
 * bool import_request_variables(string $types[,string $prefix])
 *  Import GET/POST/Cookie variables into the global scope.
 * Parameters
 * $types
 *  Using the types parameter, you can specify which request variables to import.
 *  You can use 'G', 'P' and 'C' characters respectively for GET, POST and Cookie.
 *  These characters are not case sensitive, so you can also use any combination of 'g', 'p' and 'c'.
 *  POST includes the POST uploaded file information.
 *  Note:
 *  Note that the order of the letters matters, as when using "GP", the POST variables will overwrite
 *  GET variables with the same name. Any other letters than GPC are discarded.
 * $prefix
 *  Variable name prefix, prepended before all variable's name imported into the global scope.
 *  So if you have a GET value named "userid", and provide a prefix "pref_", then you'll get a global
 *  variable named $pref_userid.
 * Return
 *  TRUE on success or FALSE on failure.
 */
PH7_PRIVATE int vm_builtin_import_request_variables(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPrefix,*zEnd,*zImport;
	extract_aux_data sAux;
	int nLen,nPrefixLen;
	ph7_value *pSuper;
	ph7_vm *pVm;
	/* By default import only $_GET variables  */
	zImport = "G";
	nLen = (int)sizeof(char);
	zPrefix = 0;
	nPrefixLen = 0;
	if( nArg > 0 ){
		if( ph7_value_is_string(apArg[0]) ){
			zImport = ph7_value_to_string(apArg[0],&nLen);
		}
		if( nArg > 1 && ph7_value_is_string(apArg[1]) ){
			zPrefix = ph7_value_to_string(apArg[1],&nPrefixLen);
		}
	}
	/* Point to the underlying VM */
	pVm = pCtx->pVm;
	/* Initialize the aux data */
	SyZero(&sAux,sizeof(sAux)-sizeof(sAux.zWorker));
	sAux.zPrefix = zPrefix;
	sAux.Prefixlen = nPrefixLen;
	sAux.pVm = pVm;
	/* Extract */
	zEnd = &zImport[nLen];
	while( zImport < zEnd ){
		int c = zImport[0];
		pSuper = 0;
		if( c == 'G' || c == 'g' ){
			/* Import $_GET variables */
			pSuper = PH7_VmExtractSuper(pVm,"_GET",sizeof("_GET")-1);
		}else if( c == 'P' || c == 'p' ){
			/* Import $_POST variables */
			pSuper = PH7_VmExtractSuper(pVm,"_POST",sizeof("_POST")-1);
		}else if( c == 'c' || c == 'C' ){
			/* Import $_COOKIE variables */
			pSuper = PH7_VmExtractSuper(pVm,"_COOKIE",sizeof("_COOKIE")-1);
		}
		if( pSuper ){
			/* Iterate throw array entries */
			ph7_array_walk(pSuper,VmImportRequestCallback,&sAux);
		}
		/* Advance the cursor */
		zImport++;
	}
	/* All done,return TRUE*/
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}
