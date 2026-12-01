/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
#include <stddef.h>
#include <stdlib.h>
#ifndef PH7_OMIT_FLOATING_POINT
#include <math.h>
#endif
/* Signed 64-bit integer overflow detection lives in ph7int.h as the shared
 * PH7_{ADD,SUB,MUL}_OVERFLOW64 macros (GCC/Clang intrinsics, MSVC fallbacks in
 * memobj.c). The executor uses them to promote an overflowing integer
 * operation to a float, matching PHP. */
/*
 * The code in this file implements execution method of the PH7 Virtual Machine.
 * The PH7 compiler (implemented in 'compiler.c' and 'parse.c') generates a bytecode program
 * which is then executed by the virtual machine implemented here to do the work of the PHP
 * statements.
 * PH7 bytecode programs are similar in form to assembly language. The program consists
 * of a linear sequence of operations .Each operation has an opcode and 3 operands.
 * Operands P1 and P2 are integers where the first is signed while the second is unsigned.
 * Operand P3 is an arbitrary pointer specific to each instruction. The P2 operand is usually
 * the jump destination used by the OP_JMP,OP_JZ,OP_JNZ,... instructions.
 * Opcodes will typically ignore one or more operands. Many opcodes ignore all three operands.
 * Computation results are stored on a stack. Each entry on the stack is of type ph7_value.
 * PH7 uses the ph7_value object to represent all values that can be stored in a PHP variable.
 * Since PHP uses dynamic typing for the values it stores. Values stored in ph7_value objects
 * can be integers,floating point values,strings,arrays,class instances (object in the PHP jargon)
 * and so on.
 * Internally,the PH7 virtual machine manipulates nearly all PHP values as ph7_values structures.
 * Each ph7_value may cache multiple representations(string,integer etc.) of the same value.
 * An implicit conversion from one type to the other occurs as necessary.
 * Most of the code in this file is taken up by the [VmByteCodeExec()] function which does
 * the work of interpreting a PH7 bytecode program. But other routines are also provided
 * to help in building up a program instruction by instruction. Also note that sepcial
 * functions that need access to the underlying virtual machine details such as [die()],
 * [func_get_args()],[call_user_func()],[ob_start()] and many more are implemented here.
 */
/* VmFrame struct and VM_FRAME_* defines moved to ph7int.h */
/*
 * When a user defined variable is released (via manual unset($x) or garbage collected)
 * memory object index is stored in an instance of the following structure and put
 * in the free object table so that it can be reused again without allocating
 * a new memory object.
 */
/* VmSlot struct moved to ph7int.h */
/*
 * An entry in the reference table is represented by an instance of the
 * follwoing table.
 * The implementation of the reference mechanism in the PH7 engine
 * differ greatly from the one used by the zend engine. That is,
 * the reference implementation is consistent,solid and it's
 * behavior resemble the C++ reference mechanism.
 * Refer to the official for more information on this powerful
 * extension.
 */
/* struct VmRefObj + VM_REF_IDX_KEEP moved to ph7int.h */
/*
 * Each installed shutdown callback (registered using [register_shutdown_function()] )
 * is stored in an instance of the following structure.
 * Refer to the implementation of [register_shutdown_function(()] for more information.
 */
/* VmShutdownCB struct moved to ph7int.h */
/*
 * Each installed autoload callback (registered using [spl_autoload_register()] )
 * is stored in an instance of the following structure.
 * Refer to the implementation of [spl_autoload_register()] for more information.
 */
/* VmAutoloadCB struct moved to ph7int.h */

/*
 * TRUE when php compares these two operands as UNORDERED -- a NaN against
 * something php reads as a NUMBER or as a STRING. php answers 1 for that
 * comparison in BOTH directions, which is what makes `==`, `<`, `>`, `<=` and
 * `>=` all false at once while `<=>` is 1 either way round.
 *
 * Two rules ride on this predicate and both were wrong without them.
 *
 * It must be asked BEFORE PH7_MemObjCmp runs: the comparator converts its
 * operands IN PLACE, so a NaN that took the string path is a MEMOBJ_STRING by
 * the time the answer comes back and the float is gone. That is how
 * `NAN == "NAN"` was TRUE here (php: false) and `NAN < "abc"` was TRUE
 * (php: false) -- the screen ran on two strings and saw no NaN at all.
 *
 * And php's own precedence comes FIRST: a comparison against null, a bool, an
 * array or an object never reaches the numeric/string rule, so `NAN == true`
 * is TRUE (both truthy) and `NAN < []` is TRUE (an array is greater). Those
 * flags are exactly the branches PH7_MemObjCmp answers ahead of its numeric
 * one. A RESOURCE is not among them: php reads it as its ID there, so a NaN
 * against one is as unordered as a NaN against any other number.
 */
PH7_PRIVATE sxi32 VmIsUnorderedCmp(ph7_value *pLeft,ph7_value *pRight)
{
	if( (pLeft->iFlags | pRight->iFlags)
	  & (MEMOBJ_NULL|MEMOBJ_BOOL|MEMOBJ_HASHMAP|MEMOBJ_OBJ) ){
		return FALSE;
	}
	if( (pLeft->iFlags & MEMOBJ_REAL) && PH7_IS_NAN(pLeft->rVal) ){
		return TRUE;
	}
	if( (pRight->iFlags & MEMOBJ_REAL) && PH7_IS_NAN(pRight->rVal) ){
		return TRUE;
	}
	return FALSE;
}
/*
 * Return TRUE if the value should take the Perl-style string-increment path:
 * any MEMOBJ_STRING that is empty, or whose contents are not a complete
 * number (matching PHP's is_numeric semantics — the whole string must parse
 * as a number, with optional surrounding whitespace).  Strings with a
 * numeric prefix followed by non-whitespace bytes (e.g. "5foo") take the
 * Perl path, like PHP.  Strict numeric strings ("5", "1.5", "5e2", "  5  ")
 * still go through the existing numeric coercion.
 */
PH7_PRIVATE int VmStringWantsPerlIncr(ph7_value *pVal)
{
	SyString sStr;
	sxu8 bReal = FALSE;
	const char *zTail = 0;
	const char *zEnd;
	if( (pVal->iFlags & MEMOBJ_STRING) == 0 ){
		return FALSE;
	}
	SyStringInitFromBuf(&sStr,SyBlobData(&pVal->sBlob),SyBlobLength(&pVal->sBlob));
	if( sStr.nByte == 0 ){
		return TRUE;
	}
	if( SyStrIsNumeric(sStr.zString,sStr.nByte,&bReal,&zTail) != SXRET_OK ){
		return TRUE;
	}
	/* SyStrIsNumeric accepts a leading numeric prefix; require the
	 * remainder to be whitespace only so leading-numeric junk like "5foo"
	 * still takes the Perl path. */
	zEnd = sStr.zString + sStr.nByte;
	while( zTail < zEnd && (unsigned char)*zTail < 0xc0 && SyisSpace(*zTail) ){
		zTail++;
	}
	return zTail < zEnd;
}
/* SyhttpUri, SyhttpHeader and HTTP method/protocol defines moved to ph7int.h */
/* Constant expander used by define(); used below to recognise user-defined
 * (vs. host/built-in) constants so their owned value object can be freed when
 * a define() overwrites them. */
/*
 * Register a constant and it's associated expansion callback so that
 * it can be expanded from the target PHP program.
 * The constant expansion mechanism under PH7 is extremely powerful yet
 * simple and work as follows:
 * Each registered constant have a C procedure associated with it.
 * This procedure known as the constant expansion callback is responsible
 * of expanding the invoked constant to the desired value,for example:
 * The C procedure associated with the "__PI__" constant expands to 3.14 (the value of PI).
 * The "__OS__" constant procedure expands to the name of the host Operating Systems
 * (Windows,Linux,...) and so on.
 * Please refer to the official documentation for additional information.
 */
/*
 * php compares a constant name's NAMESPACE part without regard to case and its
 * final segment byte for byte: with `Aa\Bb\DEE` defined, `aa\BB\DEE` answers
 * and `Aa\Bb\dee` does not. A LOOKUP also drops one leading backslash, so
 * `\Aa\Bb\DEE` answers -- while define() keeps whatever it was handed, which is
 * why the constant `define('\X\Y')` makes can never be named again.
 *
 * hConstant is a plain byte hash, so a name is folded to that canonical key
 * before it reaches the table -- everything up to and including the LAST
 * backslash lowercased, the rest untouched -- at the insert door as well as at
 * every read door, or the two sides would stop meeting. The declared spelling
 * survives in ph7_constant.sName, which is what get_defined_constants() and
 * Reflection report.
 *
 * Length of the leading run a name folds: past its last backslash, or 0 when it
 * has none -- in which case the name IS its own key and nothing is copied.
 */
static sxu32 VmConstantFoldLen(const char *zName,sxu32 nName)
{
	sxu32 n = nName;
	while( n > 0 && zName[n-1] != '\\' ){
		--n;
	}
	return n;
}
/*
 * Write zName's canonical key into zOut (nName bytes): ASCII-lowercase the
 * first nFold, copy the rest. php folds with the ASCII table only.
 */
static void VmConstantFoldKey(char *zOut,const char *zName,sxu32 nName,sxu32 nFold)
{
	sxu32 i;
	for( i = 0 ; i < nFold ; ++i ){
		int c = zName[i];
		zOut[i] = (char)( (c >= 'A' && c <= 'Z') ? (c - 'A' + 'a') : c );
	}
	for( ; i < nName ; ++i ){
		zOut[i] = zName[i];
	}
}
/*
 * The hConstant entry a name resolves to under that rule, or NULL. Every read
 * door goes through here. bStripLead drops one leading backslash, which is what
 * a lookup does and an insert does not.
 */
PH7_PRIVATE SyHashEntry * PH7_VmConstantFetch(ph7_vm *pVm,const char *zName,sxu32 nName,int bStripLead)
{
	char zStack[128];
	char *zKey;
	sxu32 nFold;
	SyHashEntry *pEntry;
	if( bStripLead && nName > 0 && zName[0] == '\\' ){
		zName++;
		nName--;
	}
	if( nName < 1 ){
		/* "" is a name define() accepts, and only constant()/defined() can ask for it */
		return SyHashGet(&pVm->hConstant,(const void *)"",0);
	}
	if( (nName == 4 && (SyStrnicmp(zName,"true",4) == 0 || SyStrnicmp(zName,"null",4) == 0))
	 || (nName == 5 && SyStrnicmp(zName,"false",5) == 0) ){
		/* php's three keyword constants answer to any spelling, under their
		 * upper-case name. */
		return SyHashGet(&pVm->hConstant,(const void *)(zName[0] == 't' || zName[0] == 'T' ? "TRUE"
			: zName[0] == 'n' || zName[0] == 'N' ? "NULL" : "FALSE"),nName);
	}
	nFold = VmConstantFoldLen(zName,nName);
	if( nFold < 1 ){
		/* No namespace part: the common case, matched byte for byte. */
		return SyHashGet(&pVm->hConstant,(const void *)zName,nName);
	}
	zKey = zStack;
	if( nName > (sxu32)sizeof(zStack) ){
		zKey = (char *)SyMemBackendAlloc(&pVm->sAllocator,nName);
		if( zKey == 0 ){
			return 0;
		}
	}
	VmConstantFoldKey(zKey,zName,nName,nFold);
	pEntry = SyHashGet(&pVm->hConstant,(const void *)zKey,nName);
	if( zKey != zStack ){
		SyMemBackendFree(&pVm->sAllocator,zKey);
	}
	return pEntry;
}
PH7_PRIVATE sxi32 PH7_VmRegisterConstant(
	ph7_vm *pVm,            /* Target VM */
	const SyString *pName,  /* Constant name */
	ProcConstant xExpand,   /* Constant expansion callback */
	void *pUserData         /* Last argument to xExpand() */
	)
{
	return PH7_VmRegisterConstantEx(&(*pVm),pName,xExpand,pUserData,0,0,0);
}
/*
 * Like PH7_VmRegisterConstant, additionally recording the constant's
 * origin (file/line/user-defined) for ReflectionConstant.
 */
PH7_PRIVATE sxi32 PH7_VmRegisterConstantEx(
	ph7_vm *pVm,            /* Target VM */
	const SyString *pName,  /* Constant name */
	ProcConstant xExpand,   /* Constant expansion callback */
	void *pUserData,        /* Last argument to xExpand() */
	const SyString *pFile,  /* Defining file (VM-lifetime buffer) or NULL */
	sxu32 nLine,            /* Declaration line, 0 = unknown */
	int bUser               /* 1 when defined by user code */
	)
{
	ph7_constant *pCons;
	SyHashEntry *pEntry;
	char *zDupName;
	char *zKeyBuf = 0;   /* folded key, when the name has a namespace part */
	sxi32 rc;
	/* Install under the canonical key, so a later `aa\bb\NAME` finds what
	 * `Aa\Bb\NAME` declared -- and so php's refusal to redefine it fires. */
	{
		sxu32 nFold = VmConstantFoldLen(pName->zString,pName->nByte);
		if( nFold > 0 ){
			zKeyBuf = (char *)SyMemBackendAlloc(&pVm->sAllocator,pName->nByte);
			if( zKeyBuf == 0 ){
				return 0;
			}
			VmConstantFoldKey(zKeyBuf,pName->zString,pName->nByte,nFold);
		}
	}
	pEntry = SyHashGet(&pVm->hConstant,
		(const void *)(zKeyBuf ? zKeyBuf : pName->zString),pName->nByte);
	if( pEntry ){
		/* Overwrite the old definition and return immediately */
		pCons = (ph7_constant *)pEntry->pUserData;
		/* A user-defined (define()) constant owns a heap ph7_value as its
		 * pUserData; free it before overwriting so repeated define()s — e.g.
		 * the same script re-run on a reused VM — don't leak the old value. */
		if( pCons->xExpand == VmExpandUserConstant && pCons->pUserData
		 && pCons->pUserData != pUserData ){
			PH7_MemObjRelease((ph7_value *)pCons->pUserData);
			SyMemBackendPoolFree(&pVm->sAllocator,pCons->pUserData);
		}
		pCons->xExpand = xExpand;
		pCons->pUserData = pUserData;
		if( pFile ){
			SyStringDupPtr(&pCons->sFile,pFile);
		}else{
			SyStringInitFromBuf(&pCons->sFile,0,0);
		}
		pCons->nLine = nLine;
		pCons->nRunGen = pVm->nRunGen;
		pCons->bUserDefined = (sxu8)(bUser ? 1 : 0);
		pCons->zDeprecated = 0;     /* ...and its deprecation, which was the old symbol's */
		SySetReset(&pCons->aAttrs); /* redefinition drops the old attributes */
		if( zKeyBuf ){
			SyMemBackendFree(&pVm->sAllocator,zKeyBuf);
		}
		return SXRET_OK;
	}
	/* Allocate a new constant instance */
	pCons = (ph7_constant *)SyMemBackendPoolAlloc(&pVm->sAllocator,sizeof(ph7_constant));
	if( pCons == 0 ){
		if( zKeyBuf ){
			SyMemBackendFree(&pVm->sAllocator,zKeyBuf);
		}
		return 0;
	}
	/* Duplicate constant name */
	zDupName = SyMemBackendStrDup(&pVm->sAllocator,pName->zString,pName->nByte);
	if( zDupName == 0 ){
		SyMemBackendPoolFree(&pVm->sAllocator,pCons);
		if( zKeyBuf ){
			SyMemBackendFree(&pVm->sAllocator,zKeyBuf);
		}
		return 0;
	}
	pCons->zKey = zKeyBuf;
	SyStringInitFromBuf(&pCons->sFile,0,0);
	if( pFile ){
		SyStringDupPtr(&pCons->sFile,pFile);
	}
	pCons->nLine = nLine;
	pCons->nRunGen = pVm->nRunGen;
	pCons->bUserDefined = (sxu8)(bUser ? 1 : 0);
	pCons->zDeprecated = 0;
	/* Install the constant */
	SyStringInitFromBuf(&pCons->sName,zDupName,pName->nByte);
	pCons->xExpand = xExpand;
	pCons->pUserData = pUserData;
	SySetInit(&pCons->aAttrs,&pVm->sAllocator,sizeof(ph7_attribute));
	rc = SyHashInsert(&pVm->hConstant,(const void *)(zKeyBuf ? zKeyBuf : zDupName),
		SyStringLength(&pCons->sName),pCons);
	/* A name that was not a constant is one now, so every PH7_OP_LOADC site that
	 * remembers what its name resolved to has to ask again -- including one whose
	 * namespaced candidate used to MISS and fall through to the global literal. */
	pVm->nConstGen++;
	if( rc != SXRET_OK ){
		SyMemBackendFree(&pVm->sAllocator,zDupName);
		if( zKeyBuf ){
			SyMemBackendFree(&pVm->sAllocator,zKeyBuf);
		}
		SyMemBackendPoolFree(&pVm->sAllocator,pCons);
		return rc;
	}
	/* All done,constant can be invoked from PHP code */
	return SXRET_OK;
}
/*
 * Allocate a new foreign function instance.
 * This function return SXRET_OK on success. Any other
 * return value indicates failure.
 * Please refer to the official documentation for an introduction to
 * the foreign function mechanism.
 */
PH7_PRIVATE sxi32 PH7_NewForeignFunction(
	ph7_vm *pVm,              /* Target VM */
	const SyString *pName,    /* Foreign function name */
	ProchHostFunction xFunc,  /* Foreign function implementation */
	void *pUserData,          /* Foreign function private data */
	ph7_user_func **ppOut     /* OUT: VM image of the foreign function */
	)
{
	ph7_user_func *pFunc;
	char *zDup;
	/* Allocate a new user function */
	pFunc = (ph7_user_func *)SyMemBackendPoolAlloc(&pVm->sAllocator,sizeof(ph7_user_func));
	if( pFunc == 0 ){
		return SXERR_MEM;
	}
	/* Duplicate function name */
	zDup = SyMemBackendStrDup(&pVm->sAllocator,pName->zString,pName->nByte);
	if( zDup == 0 ){
		SyMemBackendPoolFree(&pVm->sAllocator,pFunc);
		return SXERR_MEM;
	}
	/* Zero the structure */
	SyZero(pFunc,sizeof(ph7_user_func));
	/* Initialize structure fields */
	SyStringInitFromBuf(&pFunc->sName,zDup,pName->nByte);
	pFunc->pVm   = pVm;
	pFunc->xFunc = xFunc;
	pFunc->pUserData = pUserData;
	SySetInit(&pFunc->aAux,&pVm->sAllocator,sizeof(ph7_aux_data));
	/* Write a pointer to the new function */
	*ppOut = pFunc;
	return SXRET_OK;
}
/*
 * Install a foreign function and it's associated callback so that
 * it can be invoked from the target PHP code.
 * This function return SXRET_OK on successful registration. Any other
 * return value indicates failure.
 * Please refer to the official documentation for an introduction to
 * the foreign function mechanism.
 */
PH7_PRIVATE sxi32 PH7_VmInstallForeignFunction(
	ph7_vm *pVm,              /* Target VM */
	const SyString *pName,    /* Foreign function name */
	ProchHostFunction xFunc,  /* Foreign function implementation */
	void *pUserData           /* Foreign function private data */
	)
{
	ph7_user_func *pFunc;
	SyHashEntry *pEntry;
	sxi32 rc;
	/* Overwrite any previously registered function with the same name */
	pEntry = SyHashGet(&pVm->hHostFunction,pName->zString,pName->nByte);
	if( pEntry ){
		pFunc = (ph7_user_func *)pEntry->pUserData;
		pFunc->pUserData = pUserData;
		pFunc->xFunc = xFunc;
		SySetReset(&pFunc->aAux);
		/* A replacement implementation carries its own (unknown) arity, so drop
		 * any minimum-arity metadata stamped on the previous holder of this name
		 * — otherwise an embedder overriding a listed builtin (e.g. a 1-arg
		 * custom "substr") would inherit the old ArgumentCountError threshold. */
		pFunc->nMinArg  = 0;
		pFunc->nMaxArg  = 0;
		pFunc->bHasMaxArg = 0; /* no too-many-arguments check until a signature stamps one */
		pFunc->bAtLeast = 0;
		return SXRET_OK;
	}
	/* Create a new user function */
	rc = PH7_NewForeignFunction(&(*pVm),&(*pName),xFunc,pUserData,&pFunc);
	if( rc != SXRET_OK ){
		return rc;
	}
	/* Install the function in the corresponding hashtable */
	rc = SyHashInsert(&pVm->hHostFunction,SyStringData(&pFunc->sName),pName->nByte,pFunc);
	pVm->nCallableGen++; /* a name that was not callable may be now (OP_CALL_INIT) */
	if( rc != SXRET_OK ){
		SyMemBackendFree(&pVm->sAllocator,(void *)SyStringData(&pFunc->sName));
		SyMemBackendPoolFree(&pVm->sAllocator,pFunc);
		return rc;
	}
	/* User function successfully installed */
	return SXRET_OK;
}
/*
 * Initialize a VM function.
 */
PH7_PRIVATE sxi32 PH7_VmInitFuncState(
	ph7_vm *pVm,        /* Target VM */
	ph7_vm_func *pFunc, /* Target Fucntion */
	const char *zName,  /* Function name */
	sxu32 nByte,        /* zName length */
	sxi32 iFlags,       /* Configuration flags */
	void *pUserData     /* Function private data */
	)
{
	/* Zero the structure */
	SyZero(pFunc,sizeof(ph7_vm_func));
	/* Initialize structure fields */
	/* Arguments container */
	SySetInit(&pFunc->aArgs,&pVm->sAllocator,sizeof(ph7_vm_func_arg));
	/* Static variable container */
	SySetInit(&pFunc->aStatic,&pVm->sAllocator,sizeof(ph7_vm_func_static_var));
	/* Bytecode container */
	SySetInit(&pFunc->aByteCode,&pVm->sAllocator,sizeof(VmInstr));
    /* Preallocate some instruction slots */
	SySetAlloc(&pFunc->aByteCode,0x10);
	/* Closure environment */
	SySetInit(&pFunc->aClosureEnv,&pVm->sAllocator,sizeof(ph7_vm_func_closure_env));
	/* The parser's record of the body's variable names (php's CV order): made
	 * on the first name it notes (GenCvSet) */
	pFunc->pCvSrc = 0;
	/* Return-type union alternatives (empty unless declared as a union) */
	SySetInit(&pFunc->aReturnUnion,&pVm->sAllocator,sizeof(ph7_type_alt));
	/* Declared #[...] attributes */
	SySetInit(&pFunc->aAttrs,&pVm->sAllocator,sizeof(ph7_attribute));
	pFunc->iFlags = iFlags;
	pFunc->pUserData = pUserData;
	/* Capture the defining file's strict_types mode. PHP scopes return-type
	 * coercion by the callee's file, so we freeze it at definition time. */
	pFunc->bStrictTypes = (sxu8)(pVm->sCodeGen.bStrictTypes ? 1 : 0);
	if( pVm->bCompilingBuiltin ){
		/* Defined by an embedded builtin chunk: internal, no defining file */
		pFunc->iFlags |= VM_FUNC_INTERNAL;
	}else{
		/* Alias the VM-lifetime path dup on top of the include stack. eval()
		 * chunks push nothing, so eval-defined functions report the includer's
		 * file (documented divergence from PHP's "eval()'d code" pseudo-path). */
		SyString *pFile = (SyString *)SySetPeek(&pVm->aFiles);
		if( pFile ){
			SyStringDupPtr(&pFunc->sFile,pFile);
		}
	}
	SyStringInitFromBuf(&pFunc->sName,zName,nByte);
	return SXRET_OK;
}
/*
 * Look a name up in the compiled-function table AS A SCRIPT SPELLS IT.
 *
 * hFunction is the ENGINE's table, not the script's. Besides the functions a program
 * declared it holds every mounted class METHOD -- VmMountUserClassMethods installs each
 * one under the engine name `[__Class@meth_xxxxxxxxxx]` that compile_class.c mints -- and
 * every compiled CLOSURE, under `[closure_N]`. Neither is a php function name (no php
 * label may hold a `[`, an `@` or a `]`), and php has no table in which a script can find
 * one.
 *
 * A plain SyHashGet therefore answered a name that does not exist to every surface that
 * asks whether a function does: function_exists(), is_callable() and the whole callback
 * screen behind it, ReflectionFunction, `new Fiber(name)` -- and the dispatch itself.
 * Reaching a METHOD that way really did run it: the body assumes the receiver frame the
 * plain-function path never builds, so `$n = '[__Foo@bar_...]'; $n();` popped past the
 * bottom of the operand stack (SIGSEGV in the release build, an ASan heap-buffer-overflow
 * READ in VmByteCodeExecBody).
 *
 * bEngineName is for the engine's OWN dispatch of those same entries, which is by name
 * too: OP_MEMBER pushes a resolved method's `sVmName` onto the callee slot, the closure
 * machinery unwraps a Closure to its `[closure_N]`, and the two synthetic call builders
 * do both without an OP_MEMBER ahead of them. Each of those marks its own call site
 * (MEMOBJ_AUX_MEMBERCALL / MEMOBJ_AUX_ENGINEFN / the OP_CALL local); nothing a program
 * wrote ever passes 1.
 */
PH7_PRIVATE SyHashEntry * PH7_VmGetUserFunction(
	ph7_vm *pVm,        /* Target VM */
	const void *pName,  /* Function name */
	sxu32 nByte,        /* Name length */
	int bEngineName     /* TRUE when the engine, not the script, spelled it */
	)
{
	SyHashEntry *pEntry = SyHashGet(&pVm->hFunction,pName,nByte);
	if( pEntry && !bEngineName ){
		ph7_vm_func *pFunc = (ph7_vm_func *)pEntry->pUserData;
		if( pFunc == 0 || (pFunc->iFlags & (VM_FUNC_CLASS_METHOD|VM_FUNC_CLOSURE)) ){
			return 0;
		}
	}
	return pEntry;
}
/*
 * Look a name up in the HOST function table as a script spells it -- the twin of
 * PH7_VmGetUserFunction above, and for the same reason.
 *
 * Nine of the engine's host functions are php LANGUAGE CONSTRUCTS: `empty`, `isset`,
 * `unset`, `eval`, `print`, `include`, `include_once`, `require` and `require_once`.
 * php has none of them in its function table -- they are grammar, and the compiler emits
 * an opcode -- so `function_exists('empty')` is false there, `is_callable('isset')` is
 * false, `get_defined_functions()` lists neither, and `$f = 'include'; $f($p);` is
 * `Call to undefined function include()`. Here the construct's codegen dispatches each
 * one as an ordinary call to a host function of the same name, so a plain SyHashGet
 * answered every one of those doors YES: phpstan's bundled better-reflection enumerates
 * the internal function list, wrote `function empty() {}` into a stub, and its own parser
 * refused the file.
 *
 * bEngineName is the construct codegen's own dispatch, marked at the call SITE with
 * PH7_CALL_CONSTRUCT. Nothing a program wrote ever passes 1: all nine names are lexer
 * keywords, so the construct compiler is the only thing that can emit an OP_CALL naming
 * one. (`exit`, `die` and `clone` are NOT here -- php 8.5 really does have those three as
 * functions.)
 */
PH7_PRIVATE SyHashEntry * PH7_VmGetHostFunction(
	ph7_vm *pVm,        /* Target VM */
	const void *pName,  /* Function name */
	sxu32 nByte,        /* Name length */
	int bEngineName     /* TRUE when the engine, not the script, spelled it */
	)
{
	SyHashEntry *pEntry = SyHashGet(&pVm->hHostFunction,pName,nByte);
	if( pEntry && !bEngineName ){
		ph7_user_func *pFunc = (ph7_user_func *)pEntry->pUserData;
		if( pFunc == 0 || pFunc->bConstruct ){
			return 0;
		}
	}
	return pEntry;
}
/*
 * The one copy of a callee name that every call site spelling it shares, made on first
 * demand. 0 when it cannot be made, which just costs the caller its cache.
 */
static const char * VmCallNameIntern(ph7_vm *pVm,const SyString *pName)
{
	SyHashEntry *pEntry = SyHashGet(&pVm->hCallName,pName->zString,pName->nByte);
	char *zCopy;
	if( pEntry ){
		return (const char *)pEntry->pKey;
	}
	zCopy = (char *)SyMemBackendDup(&pVm->sAllocator,pName->zString,pName->nByte);
	if( zCopy == 0 ){
		return 0;
	}
	if( SyHashInsert(&pVm->hCallName,zCopy,pName->nByte,zCopy) != SXRET_OK ){
		SyMemBackendFree(&pVm->sAllocator,zCopy);
		return 0;
	}
	return zCopy;
}
/*
 * Are these two names the same bytes? Equality only -- the guard below never orders.
 *
 * SyMemcmp is a byte loop (SX_MACRO_FAST_CMP, four bytes unrolled with a branch each)
 * behind a call, and THIS ONE SITE walked 1,737,378,747 bytes of callee name on the
 * ecosystem gate's phpcs step: 42,994,248 guards averaging forty bytes, because a
 * namespaced function name is long. It was the second-largest SyMemcmp caller in the
 * engine, above the one inside SyHashGetHashed. Eight bytes at a time turns forty
 * comparisons into five and drops the call.
 *
 * The load is through memcpy rather than a cast: an unaligned sxu64 read through a
 * char pointer is what UBSan exists to catch, and every compiler in the matrix folds a
 * constant-size memcpy into the one load anyway.
 *
 * This is NOT a case for widening SyMemcmp itself. It was measured, and widening it read
 * neutral, because most of its callers compare short property names where a word loop
 * never gets going -- the same reason glibc's memcmp measured 1.3% SLOWER there.
 */
static int VmCallNameEq(const char *zA,const char *zB,sxu32 nByte)
{
	/* Declared and seeded out here for MSVC: /WX turns C4701 ("potentially
	 * uninitialized local variable used") into an error, and cl cannot see that the
	 * memmove below is what writes them. Both compilers drop the two stores. */
	sxu64 a = 0,b = 0;
	while( nByte >= sizeof(sxu64) ){
		SX_MACRO_FAST_MEMCPY(zA,&a,sizeof(a));
		SX_MACRO_FAST_MEMCPY(zB,&b,sizeof(b));
		if( a != b ){
			return 0;
		}
		zA += sizeof(sxu64);
		zB += sizeof(sxu64);
		nByte -= (sxu32)sizeof(sxu64);
	}
	while( nByte-- > 0 ){
		if( *zA++ != *zB++ ){
			return 0;
		}
	}
	return 1;
}
/*
 * The VmCallSite record a PH7_OP_CALL site owns. bClaim says which of the two doors is
 * asking: the RECORDING one may create the record, the ASKING one only reads it.
 *
 * Answers 0 whenever the site has to resolve the long way -- it has no record yet, it
 * has been marked dead, it is asking about a name it did not ask about before (which is
 * what marks it dead), or the bookkeeping could not be allocated.
 */
static VmCallSite * VmCallSiteFor(ph7_vm *pVm,VmInstr *pInstr,const SyString *pName,
	int bEngineName,int bClaim)
{
	VmCallSite *pSite;
	if( pName->nByte < 1 || pName->zString == 0 ){
		return 0;
	}
	if( pInstr->nSite == 0 ){
		/* No record yet. Claim one only on this site's SECOND execution, because a
		 * record costs more memory than a site that runs once can ever save -- a
		 * bootstrap, a one-shot branch, a sniff that matches nothing. pInstr->nAux is
		 * free on a PH7_OP_CALL (OP_LOAD and OP_CALL_INIT are the only opcodes that
		 * use it), so the site counts its own first two executions there.
		 *
		 * Only the ASKING door counts, and only the RECORDING door claims: both run on
		 * one dispatch, so a shared counter would reach two before the first call has
		 * finished and the site would pay on its first execution after all. */
		VmCallSite sNew;
		const char *zCopy;
		if( !bClaim ){
			if( pInstr->nAux < 2 ){
				pInstr->nAux++;
			}
			return 0;
		}
		if( pInstr->nAux < 2 ){
			return 0;
		}
		zCopy = VmCallNameIntern(&(*pVm),pName);
		if( zCopy == 0 ){
			return 0;
		}
		sNew.zName = zCopy;
		sNew.nName = pName->nByte;
		sNew.pEntry = 0;
		sNew.nGen = 0;
		sNew.nNextFree = 0;
		sNew.bHost = 0;
		sNew.bEngine = (sxu8)(bEngineName ? 1 : 0);
		sNew.bDead = 0;
		if( pVm->nFreeCallSite ){
			pSite = (VmCallSite *)SySetAt(&pVm->aCallSite,pVm->nFreeCallSite - 1);
			if( pSite ){
				pInstr->nSite = pVm->nFreeCallSite;
				pVm->nFreeCallSite = pSite->nNextFree;
				*pSite = sNew;
				return pSite;
			}
			pVm->nFreeCallSite = 0; /* corrupt link: give up on reuse rather than on the cache */
		}
		if( SySetPut(&pVm->aCallSite,(const void *)&sNew) != SXRET_OK ){
			return 0; /* the interned name stays; another site may still want it */
		}
		pInstr->nSite = SySetUsed(&pVm->aCallSite); /* index + 1 */
		return (VmCallSite *)SySetAt(&pVm->aCallSite,pInstr->nSite - 1);
	}
	pSite = (VmCallSite *)SySetAt(&pVm->aCallSite,pInstr->nSite - 1);
	if( pSite == 0 || pSite->bDead ){
		return 0;
	}
	if( pSite->nName != pName->nByte
	 || pSite->bEngine != (sxu8)(bEngineName ? 1 : 0)
	 || !VmCallNameEq(pSite->zName,pName->zString,pSite->nName) ){
		/* A second name at one site: the callee is a variable (or a closure key), and
		 * re-interning it on every call would cost more than the lookup it saves. */
		pSite->zName = 0;
		pSite->nName = 0;
		pSite->pEntry = 0;
		pSite->nGen = 0;
		pSite->bDead = 1;
		return 0;
	}
	return pSite;
}
/*
 * The function-table entry this call site resolved its callee to last time, or 0 if it
 * has to be resolved again. *pbHost says which table the answer is in.
 */
PH7_PRIVATE SyHashEntry * PH7_VmCallSiteAnswer(
	ph7_vm *pVm,          /* Target VM */
	VmInstr *pInstr,      /* The PH7_OP_CALL being dispatched */
	const SyString *pName,/* Callee name, as this dispatch spelled it */
	int bEngineName,      /* TRUE when the engine, not the script, spelled it */
	int *pbHost           /* OUT: 1 when the answer lives in hHostFunction */
	)
{
	VmCallSite *pSite = VmCallSiteFor(&(*pVm),pInstr,pName,bEngineName,0);
	if( pSite == 0 || pSite->nGen != pVm->nCallableGen ){
		return 0;
	}
	*pbHost = pSite->bHost;
	return pSite->pEntry;
}
/*
 * Remember what this call site's callee name resolved to, so the next execution can
 * skip the lookups. Silently does nothing for a site that has no record to write to.
 */
PH7_PRIVATE void PH7_VmCallSiteRecord(
	ph7_vm *pVm,          /* Target VM */
	VmInstr *pInstr,      /* The PH7_OP_CALL being dispatched */
	const SyString *pName,/* Callee name, as this dispatch spelled it */
	int bEngineName,      /* TRUE when the engine, not the script, spelled it */
	int bHost,            /* TRUE when pEntry lives in hHostFunction */
	SyHashEntry *pEntry   /* The entry the name resolved to */
	)
{
	VmCallSite *pSite;
	if( pEntry == 0 ){
		return;
	}
	pSite = VmCallSiteFor(&(*pVm),pInstr,pName,bEngineName,1);
	if( pSite == 0 ){
		return;
	}
	pSite->pEntry = pEntry;
	pSite->bHost = (sxu8)(bHost ? 1 : 0);
	pSite->nGen = pVm->nCallableGen;
}
/*
 * The hConstant entry a PH7_OP_LOADC site resolved its constant to last time, or 0 when
 * it has to be resolved the long way.
 *
 * A LOADC site looks up as many as TWO names on every execution -- the compile-time
 * candidate in p3 (a `use const` import's FQN, or `current-namespace\NAME`) and then the
 * bare literal -- and on the ecosystem gate's phpcs step those two were 104M of the
 * engine's 724M hash lookups and 3.0 GB of its 7.5 GB of hashed key bytes. The candidate
 * alone hashed 2.3 GB to miss 91% of the time, because a namespace-qualified name is
 * long and usually is not a constant.
 *
 * Which of the two wins, and what it resolves to, can only change when a name enters or
 * leaves hConstant. So the site stamps the pVm->nConstGen it resolved at, and a site
 * whose stamp is current answers without hashing anything.
 *
 * The record is claimed on the site's SECOND execution, for VmCallSiteFor's reason: a
 * bootstrap or a one-shot branch would pay for bookkeeping it never reads. pInstr->nAux
 * is free on a PH7_OP_LOADC, so the site counts its first two executions there.
 */
PH7_PRIVATE SyHashEntry * PH7_VmConstSiteAnswer(ph7_vm *pVm,VmInstr *pInstr)
{
	VmCallSite *pSite;
	if( pInstr->nSite == 0 ){
		if( pInstr->nAux < 2 ){
			pInstr->nAux++;
		}
		return 0;
	}
	pSite = (VmCallSite *)SySetAt(&pVm->aCallSite,pInstr->nSite - 1);
	if( pSite == 0 || pSite->nGen != pVm->nConstGen ){
		return 0;
	}
	return pSite->pEntry;
}
/*
 * Remember what this PH7_OP_LOADC site's constant name resolved to. Silently does
 * nothing when the site has not earned a record yet or one cannot be allocated -- the
 * lookup path above is always correct on its own.
 */
PH7_PRIVATE void PH7_VmConstSiteRecord(ph7_vm *pVm,VmInstr *pInstr,SyHashEntry *pEntry)
{
	VmCallSite *pSite;
	if( pEntry == 0 ){
		return;
	}
	if( pInstr->nSite == 0 ){
		VmCallSite sNew;
		if( pInstr->nAux < 2 ){
			return;
		}
		sNew.zName = 0;   /* a LOADC site's name is its instruction; nothing to guard */
		sNew.nName = 0;
		sNew.pEntry = 0;
		sNew.nGen = 0;
		sNew.nNextFree = 0;
		sNew.bHost = 0;
		sNew.bEngine = 0;
		sNew.bDead = 0;
		if( pVm->nFreeCallSite ){
			pSite = (VmCallSite *)SySetAt(&pVm->aCallSite,pVm->nFreeCallSite - 1);
			if( pSite ){
				pInstr->nSite = pVm->nFreeCallSite;
				pVm->nFreeCallSite = pSite->nNextFree;
				*pSite = sNew;
			}else{
				pVm->nFreeCallSite = 0; /* corrupt link: give up on reuse, not on the cache */
			}
		}
		if( pInstr->nSite == 0 ){
			if( SySetPut(&pVm->aCallSite,(const void *)&sNew) != SXRET_OK ){
				return;
			}
			pInstr->nSite = SySetUsed(&pVm->aCallSite); /* index + 1 */
		}
	}
	pSite = (VmCallSite *)SySetAt(&pVm->aCallSite,pInstr->nSite - 1);
	if( pSite == 0 ){
		return;
	}
	pSite->pEntry = pEntry;
	pSite->nGen = pVm->nConstGen;
}
/*
 * Give back every site record the instructions in a bytecode container claimed -- a
 * PH7_OP_CALL's callee answer and a PH7_OP_LOADC's constant answer alike. Called just
 * before the container itself is released -- which happens exactly once, for the chunk an
 * eval() or an include compiles -- so that a program evaluating chunks in a loop reuses
 * the records instead of accumulating one per chunk for ever.
 */
PH7_PRIVATE void PH7_VmCallSiteReleaseChunk(ph7_vm *pVm,SySet *pByteCode)
{
	VmInstr *aInstr = (VmInstr *)SySetBasePtr(pByteCode);
	sxu32 n = SySetUsed(pByteCode);
	sxu32 i;
	if( aInstr == 0 ){
		return;
	}
	for( i = 0 ; i < n ; ++i ){
		VmCallSite *pSite;
		sxu32 nSite = aInstr[i].nSite;
		if( nSite == 0
		 || (aInstr[i].iOp != PH7_OP_CALL && aInstr[i].iOp != PH7_OP_LOADC) ){
			continue;
		}
		aInstr[i].nSite = 0;
		pSite = (VmCallSite *)SySetAt(&pVm->aCallSite,nSite - 1);
		if( pSite == 0 ){
			continue;
		}
		pSite->zName = 0; /* the name itself is hCallName's, and other sites may share it */
		pSite->nName = 0;
		pSite->pEntry = 0;
		pSite->nGen = 0;
		pSite->bDead = 0;
		pSite->nNextFree = pVm->nFreeCallSite;
		pVm->nFreeCallSite = nSite;
	}
}
/*
 * Free the argument maps (VmCallArgMap) a chunk's call sites carry, just before
 * the chunk -- an eval()'s code, an include's top level -- is released: nothing
 * else holds them once its instructions go, and a program including the same
 * file in a loop grew by one map per call site per include (112 bytes each).
 * Only the chunk's OWN instructions are walked: a function or closure body it
 * declares has its own container and lives on. The maps ride on PH7_OP_CALL,
 * on PH7_OP_NEW (but an anonymous class's carries the class instead) and on
 * the PH7_OP_NAMED_SEND instructions that share their call's map, so each is
 * freed once.
 */
static int VmPtrCmp(const void *a,const void *b)
{
	const char *pa = *(char * const *)a,*pb = *(char * const *)b;
	return pa < pb ? -1 : pa > pb ? 1 : 0;
}
static void VmReleaseChunkArgMapsOnly(ph7_vm *pVm,SySet *pByteCode);
static void VmReleaseChunkRecords(ph7_vm *pVm,SySet *pByteCode,int nDepth);
PH7_PRIVATE void PH7_VmReleaseChunkArgMaps(ph7_vm *pVm,SySet *pByteCode)
{
	VmReleaseChunkArgMapsOnly(pVm,pByteCode);
	VmReleaseChunkRecords(pVm,pByteCode,0);
}
static void VmReleaseChunkArgMapsOnly(ph7_vm *pVm,SySet *pByteCode)
{
	VmInstr *aInstr = (VmInstr *)SySetBasePtr(pByteCode);
	sxu32 n = SySetUsed(pByteCode),i,nMap = 0;
	void **aMap;
	if( aInstr == 0 || n == 0 ){
		return;
	}
	aMap = (void **)SyMemBackendAlloc(&pVm->sAllocator,n * sizeof(void *));
	if( aMap == 0 ){
		return;   /* (left behind, as before) */
	}
	for( i = 0 ; i < n ; ++i ){
		VmInstr *pI = &aInstr[i];
		if( pI->p3 && (pI->iOp == PH7_OP_CALL || pI->iOp == PH7_OP_NAMED_SEND
			|| (pI->iOp == PH7_OP_NEW && pI->iP1 >= 0)) ){
			aMap[nMap++] = pI->p3;
			pI->p3 = 0;
		}
	}
	if( nMap > 1 ){
		qsort(aMap,nMap,sizeof(void *),VmPtrCmp);
	}
	for( i = 0 ; i < nMap ; ++i ){
		VmCallArgMap *pMap;
		if( i > 0 && aMap[i] == aMap[i - 1] ){
			continue;
		}
		pMap = (VmCallArgMap *)aMap[i];
		if( pMap->aArgLine ){
			SyMemBackendFree(&pVm->sAllocator,pMap->aArgLine);
		}
		SyMemBackendFree(&pVm->sAllocator,pMap);
	}
	SyMemBackendFree(&pVm->sAllocator,aMap);
}
/*
 * The other records a released chunk's statements own: each foreach statement's
 * ph7_foreach_info (the P3 of its OP_FOREACH_INIT/STEP/FREE) and each try's compiled
 * ph7_exception (the P3 of its OP_LOAD_EXCEPTION and of the try's other opcodes),
 * whose detached catch bodies are chunks of their own -- released the same way,
 * call sites, argument maps and records. A program including a file with a loop
 * or a try in a loop grew by each of them per include (~230 B a loop, ~1.2 KB a
 * try); php frees a unit's op_array when the include returns.
 *
 * Only what nothing can reach any more goes: a foreach record no live walk still
 * lists (a unit that threw can leave a walk on the frame it shares with its
 * includer, to be ended later), and a try record no activation on aException is
 * a clone of (activations share its catch blocks). While any try record stays,
 * every foreach record stays too: its aWalks compares their addresses. A catch
 * clause's class names are its own and go with it; its variable name is the
 * compiler's interned one, which a frame may key the variable under.
 */
static int VmPtrUnique(void **aPtr,sxu32 n)
{
	sxu32 i,nOut = 0;
	if( n > 1 ){
		qsort(aPtr,n,sizeof(void *),VmPtrCmp);
	}
	for( i = 0 ; i < n ; ++i ){
		if( nOut == 0 || aPtr[nOut - 1] != aPtr[i] ){
			aPtr[nOut++] = aPtr[i];
		}
	}
	return (int)nOut;
}
static int VmTryRecordLive(ph7_vm *pVm,ph7_exception *pCompiled)
{
	ph7_exception **apExc = (ph7_exception **)SySetBasePtr(&pVm->aException);
	sxu32 n = SySetUsed(&pVm->aException),i;
	for( i = 0 ; i < n ; ++i ){
		if( apExc[i] && VmExcMatches(apExc[i],pCompiled) ){
			return 1;
		}
	}
	return 0;
}
static void VmAnonTplOrphanIn(ph7_vm *pVm,void *pChunk,sxu32 nSerial);
/*
 * One chunk a released record owns -- a catch or finally body, a switch case's
 * value, a match arm's condition or result: its own call sites, argument maps
 * and records, and the anonymous functions declared in it, go with it.
 */
static void VmReleaseSubChunk(ph7_vm *pVm,SySet *pChunk,int nDepth)
{
	if( SySetUsed(&pVm->aAnonTpl) > 0 ){
		VmAnonTplOrphanIn(&(*pVm),(void *)pChunk,0);
	}
	PH7_VmCallSiteReleaseChunk(pVm,pChunk);
	VmReleaseChunkArgMapsOnly(pVm,pChunk);
	VmReleaseChunkRecords(pVm,pChunk,nDepth + 1);
	SySetRelease(pChunk);
}
static void VmReleaseChunkRecords(ph7_vm *pVm,SySet *pByteCode,int nDepth)
{
	VmInstr *aInstr = (VmInstr *)SySetBasePtr(pByteCode);
	sxu32 n = SySetUsed(pByteCode),i;
	void **aInfo,**aTry,**aSel;
	int nInfo = 0,nTry = 0,nSel = 0,k,bKeepInfo = 0;
	if( aInstr == 0 || n == 0 || nDepth > 64 ){
		return;
	}
	aInfo = (void **)SyMemBackendAlloc(&pVm->sAllocator,3 * n * sizeof(void *));
	if( aInfo == 0 ){
		return;   /* (left behind, as before) */
	}
	aTry = &aInfo[n];
	aSel = &aInfo[2 * n];
	for( i = 0 ; i < n ; ++i ){
		if( aInstr[i].p3 == 0 ){
			continue;
		}
		if( aInstr[i].iOp == PH7_OP_FOREACH_INIT ){
			aInfo[nInfo++] = aInstr[i].p3;
		}else if( aInstr[i].iOp == PH7_OP_LOAD_EXCEPTION ){
			aTry[nTry++] = aInstr[i].p3;
		}else if( aInstr[i].iOp == PH7_OP_UNSET_VAR && aInstr[i].iP2 ){
			/* the name record is the instruction's own (iP2); a destructuring
			 * source's name (2) is free for the next compile to take */
			SyString *pName = (SyString *)aInstr[i].p3;
			aInstr[i].p3 = 0;
			if( aInstr[i].iP2 == 2 && pName->zString ){
				char **azFree = (char **)SySetBasePtr(&pVm->aListSrcFree);
				sxu32 m;
				for( m = 0 ; m < SySetUsed(&pVm->aListSrcFree) ; ++m ){
					if( azFree[m] == pName->zString ){
						break;
					}
				}
				if( m >= SySetUsed(&pVm->aListSrcFree) ){
					SySetPut(&pVm->aListSrcFree,(const void *)&pName->zString);
				}
			}
			SyMemBackendFree(&pVm->sAllocator,pName);
		}else if( aInstr[i].iOp == PH7_OP_STATIC ){
			/* A top-level static (a function's own carry no record): the unit's,
			 * gone with it. Its value stays for whoever names it -- the frame the
			 * statement ran in -- and goes when that frame does. */
			ph7_vm_func_static_var *pStatic = (ph7_vm_func_static_var *)aInstr[i].p3;
			aInstr[i].p3 = 0;
			if( pStatic->nIdx != SXU32_HIGH ){
				VmUnpinMemObjSlot(&(*pVm),pStatic->nIdx);
				PH7_VmSlotReadopt(&(*pVm),pStatic->nIdx);
			}
			VmReleaseSubChunk(pVm,&pStatic->aByteCode,nDepth);
			SyMemBackendFree(&pVm->sAllocator,pStatic);
		}else if( aInstr[i].iOp == PH7_OP_SWITCH || aInstr[i].iOp == PH7_OP_MATCH ){
			/* (the low bit tells a match from a switch: both are heap blocks) */
			aSel[nSel++] = (void *)((char *)aInstr[i].p3 + (aInstr[i].iOp == PH7_OP_MATCH ? 1 : 0));
			aInstr[i].p3 = 0;
		}
	}
	nInfo = VmPtrUnique(aInfo,(sxu32)nInfo);
	nTry = VmPtrUnique(aTry,(sxu32)nTry);
	nSel = VmPtrUnique(aSel,(sxu32)nSel);
	/* A switch's case values and a match's arms are chunks of their own; only
	 * the instruction that names the record ever runs them. */
	for( k = 0 ; k < nSel ; ++k ){
		sxu32 a,c;
		if( SX_PTR_TO_INT(aSel[k]) & 1 ){
			ph7_match *pMatch = (ph7_match *)((char *)aSel[k] - 1);
			ph7_match_arm *aArm = (ph7_match_arm *)SySetBasePtr(&pMatch->aArms);
			for( a = 0 ; a < SySetUsed(&pMatch->aArms) ; ++a ){
				SySet *aCond = (SySet *)SySetBasePtr(&aArm[a].aConds);
				for( c = 0 ; c < SySetUsed(&aArm[a].aConds) ; ++c ){
					VmReleaseSubChunk(pVm,&aCond[c],nDepth);
				}
				SySetRelease(&aArm[a].aConds);
				VmReleaseSubChunk(pVm,&aArm[a].aResult,nDepth);
			}
			SySetRelease(&pMatch->aArms);
			SyMemBackendFree(&pVm->sAllocator,pMatch);
		}else{
			ph7_switch *pSwitch = (ph7_switch *)aSel[k];
			ph7_case_expr *aCase = (ph7_case_expr *)SySetBasePtr(&pSwitch->aCaseExpr);
			for( c = 0 ; c < SySetUsed(&pSwitch->aCaseExpr) ; ++c ){
				VmReleaseSubChunk(pVm,&aCase[c].aByteCode,nDepth);
			}
			SySetRelease(&pSwitch->aCaseExpr);
			SyMemBackendFree(&pVm->sAllocator,pSwitch);
		}
	}
	for( k = 0 ; k < nTry ; ++k ){
		ph7_exception *pExc = (ph7_exception *)aTry[k];
		ph7_exception_block *aBlock;
		sxu32 nBlock,b;
		if( pExc->pCompiled != 0 || VmTryRecordLive(pVm,pExc) ){
			bKeepInfo = 1;
			continue;
		}
		aBlock = (ph7_exception_block *)SySetBasePtr(&pExc->sEntry);
		nBlock = SySetUsed(&pExc->sEntry);
		for( b = 0 ; b < nBlock ; ++b ){
			if( aBlock[b].pByteCode ){
				VmReleaseSubChunk(pVm,aBlock[b].pByteCode,nDepth);
				SyMemBackendFree(&pVm->sAllocator,aBlock[b].pByteCode);
			}
			{
				/* the class names are this record's own copies (the variable
				 * name is the interned one: frames key variables under it) */
				SyString *aName = (SyString *)SySetBasePtr(&aBlock[b].aClasses);
				sxu32 m;
				for( m = 0 ; m < SySetUsed(&aBlock[b].aClasses) ; ++m ){
					if( aName[m].zString ){
						SyMemBackendFree(&pVm->sAllocator,(void *)aName[m].zString);
					}
				}
			}
			SySetRelease(&aBlock[b].aClasses);
		}
		VmReleaseSubChunk(pVm,&pExc->sFinally,nDepth);
		SySetRelease(&pExc->sEntry);
		SySetRelease(&pExc->aWalks);
		SyMemBackendFree(&pVm->sAllocator,pExc);
	}
	for( k = 0 ; !bKeepInfo && k < nInfo ; ++k ){
		ph7_foreach_info *pInfo = (ph7_foreach_info *)aInfo[k];
		SyString *apName[2];
		int j;
		if( SySetUsed(&pInfo->aStep) > 0 ){
			continue;
		}
		/* a hidden temporary's name (a complex `as` target's) is free for the
		 * next compile to take, as a destructuring source's is */
		apName[0] = &pInfo->sKey;
		apName[1] = &pInfo->sValue;
		for( j = 0 ; j < 2 ; ++j ){
			const char *zN = apName[j]->zString;
			if( zN && apName[j]->nByte > sizeof("[__") - 1
			 && SyMemcmp(zN,"[__",sizeof("[__") - 1) == 0 ){
				char **azFree = (char **)SySetBasePtr(&pVm->aListSrcFree);
				sxu32 m;
				for( m = 0 ; m < SySetUsed(&pVm->aListSrcFree) ; ++m ){
					if( azFree[m] == zN ){
						break;
					}
				}
				if( m >= SySetUsed(&pVm->aListSrcFree) ){
					SySetPut(&pVm->aListSrcFree,(const void *)&zN);
				}
			}
		}
		SySetRelease(&pInfo->aStep);
		SyMemBackendFree(&pVm->sAllocator,pInfo);
	}
	SyMemBackendFree(&pVm->sAllocator,aInfo);
}
/*
 * Namespace-aware function lookup.
 * Resolution order: exact name -> use imports -> current NS\name -> global fallback.
 * For functions (unlike classes), PHP falls back to global if not found in current NS.
 */
/*
 * Record one declaration the unit being compiled installed (see VmUnitDecl).
 */
static void VmUnitDeclLog(ph7_vm *pVm,void *pDecl,const SyString *pName,int bClass)
{
	VmUnitDecl sDecl;
	sDecl.pDecl = pDecl;
	sDecl.sName = *pName;
	sDecl.bClass = (sxu8)bClass;
	SySetPut(&pVm->aUnitDecl,(const void *)&sDecl);
}
/*
 * Take one declaration back out of its table: the name answers whatever it answered
 * before the install, or nothing.
 */
static void VmUnitDeclUnlink(ph7_vm *pVm,const VmUnitDecl *pDecl)
{
	SyHash *pTable = pDecl->bClass ? &pVm->hClass : &pVm->hFunction;
	SyHashEntry *pEntry = SyHashGet(pTable,(const void *)pDecl->sName.zString,pDecl->sName.nByte);
	if( pEntry == 0 ){
		return;
	}
	if( pDecl->bClass ){
		ph7_class *pClass = (ph7_class *)pDecl->pDecl;
		ph7_class **ppLink = (ph7_class **)&pEntry->pUserData;
		while( *ppLink && *ppLink != pClass ){
			ppLink = &(*ppLink)->pNextName;
		}
		if( *ppLink == 0 ){
			return;
		}
		*ppLink = pClass->pNextName;
		pClass->pNextName = 0;
		if( pClass->pBase ){
			/* ...and out of its parent's subclass table, which is keyed by NAME: a
			 * later, unrelated class spelled the same would answer is_subclass_of(). */
			SyHashEntry *pSub = SyHashGet(&pClass->pBase->hDerived,
				(const void *)SyStringData(&pClass->sName),SyStringLength(&pClass->sName));
			if( pSub && pSub->pUserData == (void *)pClass ){
				SyHashDeleteEntry2(pSub);
			}
		}
	}else{
		ph7_vm_func *pFunc = (ph7_vm_func *)pDecl->pDecl;
		ph7_vm_func **ppLink = (ph7_vm_func **)&pEntry->pUserData;
		while( *ppLink && *ppLink != pFunc ){
			ppLink = &(*ppLink)->pNextName;
		}
		if( *ppLink == 0 ){
			return;
		}
		*ppLink = pFunc->pNextName;
		pFunc->pNextName = 0;
	}
	if( pEntry->pUserData == 0 ){
		SyHashDeleteEntry2(pEntry);
	}
}
/*
 * The unit VmEvalChunk compiled from aUnitDecl[nMark] on is finished: a failed one
 * takes everything it installed back out, newest first; either way the log drops it.
 */
PH7_PRIVATE void PH7_VmUnitDeclEnd(ph7_vm *pVm,sxu32 nMark,int bFailed)
{
	VmUnitDecl *aDecl = (VmUnitDecl *)SySetBasePtr(&pVm->aUnitDecl);
	sxu32 n = SySetUsed(&pVm->aUnitDecl);
	if( bFailed && n > nMark ){
		while( n > nMark ){
			n--;
			VmUnitDeclUnlink(pVm,&aDecl[n]);
		}
		/* A call site may hold the entry just deleted. */
		pVm->nCallableGen++;
	}
	SySetTruncate(&pVm->aUnitDecl,nMark);
}
/*
 * Hide every class aHiddenClass lists from nMark on: its unit has compiled it,
 * and php declares it only where its statement runs (PH7_OP_CLASS_DECLARE). It
 * keeps its slot in hClass -- php files it at compile time too, under a key no
 * lookup matches, so get_declared_classes() lists it in FILE order -- and every
 * lookup by name passes over it (PH7_VmClassEntry) until then.
 */
PH7_PRIVATE void PH7_VmHideClasses(ph7_vm *pVm,sxu32 nMark)
{
	ph7_class **apClass = (ph7_class **)SySetBasePtr(&pVm->aHiddenClass);
	sxu32 n;
	for( n = nMark ; n < SySetUsed(&pVm->aHiddenClass) ; n++ ){
		apClass[n]->iFlags |= PH7_CLASS_HIDDEN;
	}
	SySetTruncate(&pVm->aHiddenClass,nMark);
}
/*
 * The hClass entry a lookup BY NAME finds: none when every class filed under the
 * name still waits for its statement.
 */
PH7_PRIVATE SyHashEntry * PH7_VmClassEntry(ph7_vm *pVm,const char *zName,sxu32 nByte)
{
	SyHashEntry *pEntry = SyHashGet(&pVm->hClass,(const void *)zName,nByte);
	ph7_class *pClass;
	if( pEntry == 0 ){
		return 0;
	}
	for( pClass = (ph7_class *)pEntry->pUserData ; pClass ; pClass = pClass->pNextName ){
		if( (pClass->iFlags & PH7_CLASS_HIDDEN) == 0 ){
			return pEntry;
		}
	}
	return 0;
}
/*
 * Say the link-time deprecations kept for a class's declaration point
 * (ph7_class::pDeclDiag) -- once, at the line each was raised for -- through the
 * runtime error path: the user handler, `@`, error_get_last().
 */
PH7_PRIVATE void PH7_VmFlushDeclDiag(ph7_vm *pVm,ph7_class *pClass)
{
	ph7_decl_diag *pDiag = pClass->pDeclDiag;
	sxu32 nSavedLine = pVm->nCurLine;
	pClass->pDeclDiag = 0;
	while( pDiag ){
		ph7_decl_diag *pNext = pDiag->pNext;
		if( pDiag->nLine ){
			pVm->nCurLine = pDiag->nLine;
		}
		if( pDiag->pTrait ){
			PH7_VmDeprecatedAttrNotice(&(*pVm),&pDiag->pTrait->aAttrs,pDiag->zMsg);
		}else if( pDiag->iSev == 128 ){
			/* php's E_COMPILE_WARNING, raised by the link at run time: the
			 * compile-diagnostic split (no user handler, its own bit, label
			 * "Warning"), located where the declaration is */
			SyString *pFile = PH7_VmExecutingUnitFile(&(*pVm));
			sxu32 nMsg = (sxu32)SyStrlen(pDiag->zMsg);
			SyBlob sOut;
			SyBlobInit(&sOut,&pVm->sAllocator);
			SyBlobAppend(&sOut,pDiag->zMsg,nMsg);
			if( pFile ){
				SyBlobFormat(&sOut," in %.*s on line %u",(int)pFile->nByte,pFile->zString,pDiag->nLine);
			}
			PH7_VmEmitCompileDiagnostic(&(*pVm),128,"Warning",
				(const char *)SyBlobData(&sOut),SyBlobLength(&sOut),pDiag->zMsg,nMsg,pDiag->nLine);
			SyBlobRelease(&sOut);
		}else{
			PH7_VmThrowError(&(*pVm),0,E_DEPRECATED,pDiag->zMsg);
		}
		pVm->nCurLine = nSavedLine;
		SyMemBackendFree(&pVm->sAllocator,pDiag);
		pDiag = pNext;
	}
}
/*
 * The link refusal php raises from a declaration that RUNS (see ph7_class
 * zDeclFatal): a class statement php did not early-bind, or the `new` that
 * declares an anonymous class. Parked by the compile, said here with the frames
 * that reached it, and the end of the run.
 */
PH7_PRIVATE sxi32 PH7_VmDeclFatal(ph7_vm *pVm,ph7_class *pClass)
{
	ph7_gen_state *pGen = &pVm->sCodeGen;
	ProcConsumer xSavedErr = pGen->xErr;
	void *pSavedErrData = pGen->pErrData;
	sxu32 nErr = pGen->nErr;
	pGen->xErr = pVm->pEngine->xConf.xErr;
	pGen->pErrData = pVm->pEngine->xConf.pErrData;
	pGen->iFatalTrace = PH7_FATAL_TRACE_RUNTIME;
	pGen->bErrLocUnknown = pClass->bDeclFatalUnknown;
	PH7_GenCompileError(pGen,E_ERROR,pClass->nDeclFatalLine ? pClass->nDeclFatalLine : pClass->nLine,
		"%s",pClass->zDeclFatal);
	pGen->bErrLocUnknown = 0;
	pGen->iFatalTrace = PH7_FATAL_TRACE_COMPILE;
	pGen->nErr = nErr;
	pGen->xErr = xSavedErr;
	pGen->pErrData = pSavedErrData;
	PH7_VmFatalHalt(pVm);
	return SXERR_ABORT;
}
/*
 * PH7_OP_CLASS_DECLARE: the statement of a class php did not early-bind runs, and
 * the class takes its name only now. A name something else took meanwhile (an
 * autoloader asked for it above the statement) is php's redeclaration fatal.
 */
PH7_PRIVATE sxi32 PH7_VmDeclareHiddenClass(ph7_vm *pVm,ph7_class *pClass)
{
	ph7_gen_state *pGen = &pVm->sCodeGen;
	SyHashEntry *pEntry;
	ph7_class *pPrev;
	if( (pClass->iFlags & PH7_CLASS_HIDDEN) == 0 ){
		return SXRET_OK;
	}
	if( pClass->pDeclDiag ){
		PH7_VmFlushDeclDiag(&(*pVm),pClass);
	}
	if( pClass->zDeclFatal ){
		return PH7_VmDeclFatal(&(*pVm),pClass);
	}
	pEntry = SyHashGet(&pVm->hClass,(const void *)pClass->sName.zString,pClass->sName.nByte);
	for( pPrev = pEntry ? (ph7_class *)pEntry->pUserData : 0 ; pPrev ; pPrev = pPrev->pNextName ){
		const char *zKind;
		if( pPrev == pClass || (pPrev->iFlags & PH7_CLASS_HIDDEN) ){
			continue;
		}
		zKind = (pPrev->iFlags & PH7_CLASS_INTERFACE) ? "interface"
			: (pPrev->iFlags & PH7_CLASS_TRAIT) ? "trait"
			: (pPrev->iFlags & PH7_CLASS_ENUM) ? "enum" : "class";
		/* php's compile fatal, raised from the declaration (PH7_ClassSettleObligations
		 * borrows the generator the same way). */
		{
			ProcConsumer xSavedErr = pGen->xErr;
			void *pSavedErrData = pGen->pErrData;
			sxu32 nErr = pGen->nErr;
			pGen->xErr = pVm->pEngine->xConf.xErr;
			pGen->pErrData = pVm->pEngine->xConf.pErrData;
			pGen->iFatalTrace = PH7_FATAL_TRACE_RUNTIME;
			if( pPrev->sFile.nByte > 0 ){
				PH7_GenCompileError(pGen,E_ERROR,pClass->nLine,
					"Cannot redeclare %s %z (previously declared in %.*s:%u)",
					zKind,&pPrev->sDisp,pPrev->sFile.nByte,pPrev->sFile.zString,pPrev->nLine);
			}else{
				PH7_GenCompileError(pGen,E_ERROR,pClass->nLine,
					"Cannot redeclare %s %z",zKind,&pPrev->sDisp);
			}
			pGen->iFatalTrace = PH7_FATAL_TRACE_COMPILE;
			pGen->nErr = nErr;
			pGen->xErr = xSavedErr;
			pGen->pErrData = pSavedErrData;
		}
		PH7_VmFatalHalt(pVm);
		return SXERR_ABORT;
	}
	pClass->iFlags &= ~(PH7_CLASS_HIDDEN|PH7_CLASS_LATEBIND);
	return SXRET_OK;
}
/*
 * Install a user defined function in the corresponding VM container.
 */
PH7_PRIVATE sxi32 PH7_VmInstallUserFunction(
	ph7_vm *pVm,        /* Target VM */
	ph7_vm_func *pFunc, /* Target function */
	SyString *pName     /* Function name */
	)
{
	SyHashEntry *pEntry;
	sxi32 rc;
	if( pName == 0 ){
		/* Use the built-in name */
		pName = &pFunc->sName;
	}
	/* Check for duplicates (functions with the same name) first */
	pEntry = SyHashGet(&pVm->hFunction,pName->zString,pName->nByte);
	if( pEntry ){
		ph7_vm_func *pLink = (ph7_vm_func *)pEntry->pUserData;
		if( pLink != pFunc ){
			/* Link */
			pFunc->pNextName = pLink;
			pEntry->pUserData = pFunc;
			if( pVm->bUnitDecl ){
				VmUnitDeclLog(pVm,(void *)pFunc,pName,0);
			}
		}
		return SXRET_OK;
	}
	if( pVm->bUnitDecl ){
		VmUnitDeclLog(pVm,(void *)pFunc,pName,0);
	}
	/* First time seen */
	pFunc->pNextName = 0;
	rc = SyHashInsert(&pVm->hFunction,pName->zString,pName->nByte,pFunc);
	if( (pFunc->iFlags & (VM_FUNC_CLASS_METHOD|VM_FUNC_CLOSURE)) == 0 ){
		/* A name a SCRIPT can now call. This table also holds every method and every
		 * per-instantiation closure copy -- names PH7_VmGetUserFunction refuses to a
		 * script -- and counting those would retire OP_CALL_INIT's screened-at stamps
		 * on every closure EXPRESSION a program evaluates, which is most of them. */
		pVm->nCallableGen++;
	}
	return rc;
}
/*
 * Install a user defined class in the corresponding VM container.
 */
PH7_PRIVATE sxi32 PH7_VmInstallClass(
	ph7_vm *pVm,      /* Target VM  */
	ph7_class *pClass /* Target Class */
	)
{
	SyString *pName = &pClass->sName;
	SyHashEntry *pEntry;
	sxi32 rc;
	if( pVm->sCodeGen.bDeclCheck ){
		/* A deferred declaration compiled only for its refusals: it, and any
		 * anonymous class in its methods, is declared when the real compile runs. */
		return SXRET_OK;
	}
	if( pVm->bUnitDecl ){
		VmUnitDeclLog(pVm,(void *)pClass,pName,1);
	}
	/* Check for duplicates */
	pEntry = SyHashGet(&pVm->hClass,(const void *)pName->zString,pName->nByte);
	if( pEntry ){
		ph7_class *pLink = (ph7_class *)pEntry->pUserData;
		/* Link entry with the same name */
		pClass->pNextName = pLink;
		pEntry->pUserData = pClass;
		return SXRET_OK;
	}
	pClass->pNextName = 0;
	/* Perform a simple hashtable insertion */
	rc = SyHashInsert(&pVm->hClass,(const void *)pName->zString,pName->nByte,pClass);
	return rc;
}
/*
 * Instruction builder interface.
 */
PH7_PRIVATE sxi32 PH7_VmEmitInstr(
	ph7_vm *pVm,  /* Target VM */
	sxi32 iOp,    /* Operation to perform */
	sxi32 iP1,    /* First operand */
	sxu32 iP2,    /* Second operand */
	void *p3,     /* Third operand */
	sxu32 *pIndex /* Instruction index. NULL otherwise */
	)
{
	VmInstr sInstr;
	ph7_gen_state *pGen = &pVm->sCodeGen;
	sxi32 rc;
	/* Fill the VM instruction */
	sInstr.iOp = (sxu8)iOp;
	sInstr.iP1 = iP1;
	sInstr.iP2 = iP2;
	sInstr.p3  = p3;
	/* Stamp the source line. The node handlers point pGen->pIn at the token being
	 * compiled (that is how they read its text), so the current token IS this
	 * instruction's source position; pIn can sit one past the end of the stream
	 * between statements, hence the range check. */
	sInstr.bStrict = (sxu8)(pGen->bStrictTypes ? 1 : 0);
	/* Nothing is discarded until the statement that owns this call says so
	 * (GenStateMarkDiscardedCall, after the fact) — but the field must not be
	 * this stack frame's leftovers in the meantime. */
	sInstr.bDiscard = 0;
	/* ...and neither must the reference-source marker: the codegen stamps it on the
	 * one OP_MEMBER it belongs to, AFTER this returns. */
	sInstr.bRefSrc = 0;
	sInstr.nAux = 0;
	/* ...nor the call site's cache index: a stale one would point this site at
	 * another site's remembered callee. */
	sInstr.nSite = 0;
	sInstr.nLine = 0;
	if( pGen->pIn && pGen->pEnd && pGen->pIn < pGen->pEnd ){
		sInstr.nLine = pGen->pIn->nLine;
	}else if( pGen->pIn && pGen->pEnd && pGen->pIn >= pGen->pEnd && pGen->pEnd > (SyToken *)0 ){
		/* Past the end (statement tail): blame the last real token. */
		sInstr.nLine = pGen->pEnd[-1].nLine;
	}
	if( pGen->nExprLine && pGen->nExprLine < sInstr.nLine ){
		/* php stamps an op with the line of the expression it compiled last, which
		 * for an op emitted after a multi-line operand is that operand's last node */
		sInstr.nLine = pGen->nExprLine;
	}
	if( pIndex ){
		/* Instruction index in the bytecode array */
		*pIndex = SySetUsed(pVm->pByteContainer);
	}
	/* Finally,record the instruction */
	rc = SySetPut(pVm->pByteContainer,(const void *)&sInstr);
	if( rc != SXRET_OK ){
		PH7_GenCompileError(&pVm->sCodeGen,E_ERROR,1,"Fatal,Cannot emit instruction due to a memory failure");
		/* Fall throw */
	}
	return rc;
}
/*
 * Swap the current bytecode container with the given one.
 */
PH7_PRIVATE sxi32 PH7_VmSetByteCodeContainer(ph7_vm *pVm,SySet *pContainer)
{
	if( pContainer == 0 ){
		/* Point to the default container */
		pVm->pByteContainer = &pVm->aByteCode;
	}else{
		/* Change container */
		pVm->pByteContainer = &(*pContainer);
	}
	return SXRET_OK;
}
/*
 * Return the current bytecode container.
 */
PH7_PRIVATE SySet * PH7_VmGetByteCodeContainer(ph7_vm *pVm)
{
	return pVm->pByteContainer;
}
/*
 * Extract the VM instruction rooted at nIndex.
 */
PH7_PRIVATE VmInstr * PH7_VmGetInstr(ph7_vm *pVm,sxu32 nIndex)
{
	VmInstr *pInstr;
	pInstr = (VmInstr *)SySetAt(pVm->pByteContainer,nIndex);
	return pInstr;
}
/*
 * Return the total number of VM instructions recorded so far.
 */
PH7_PRIVATE sxu32 PH7_VmInstrLength(ph7_vm *pVm)
{
	return SySetUsed(pVm->pByteContainer);
}
/*
 * Pop the last VM instruction.
 */
PH7_PRIVATE VmInstr * PH7_VmPopInstr(ph7_vm *pVm)
{
	return (VmInstr *)SySetPop(pVm->pByteContainer);
}
/*
 * Peek the last VM instruction.
 */
PH7_PRIVATE VmInstr * PH7_VmPeekInstr(ph7_vm *pVm)
{
	return (VmInstr *)SySetPeek(pVm->pByteContainer);
}
PH7_PRIVATE VmInstr * PH7_VmPeekNextInstr(ph7_vm *pVm)
{
	VmInstr *aInstr;
	sxu32 n;
	n = SySetUsed(pVm->pByteContainer);
	if( n < 2 ){
		return 0;
	}
	aInstr = (VmInstr *)SySetBasePtr(pVm->pByteContainer);
	return &aInstr[n - 2];
}
/*
 * Allocate a new virtual machine frame.
 */
PH7_PRIVATE VmFrame * VmNewFrame(
	ph7_vm *pVm,              /* Target VM */
	void *pUserData,          /* Upper-layer private data */
	ph7_class_instance *pThis /* Top most class instance [i.e: Object in the PHP jargon]. NULL otherwise */
	)
{
	VmFrame *pFrame;
	/* Allocate a new vm frame */
	pFrame = (VmFrame *)SyMemBackendPoolAlloc(&pVm->sAllocator,sizeof(VmFrame));
	if( pFrame == 0 ){
		return 0;
	}
	/* Zero the structure */
	SyZero(pFrame,sizeof(VmFrame));
	/* Initialize frame fields */
	pFrame->pUserData = pUserData;
	pFrame->pThis = pThis;
	pFrame->pVm = pVm;
	SyHashInit(&pFrame->hVar,&pVm->sAllocator,0,0);
	SySetInit(&pFrame->sArg,&pVm->sAllocator,sizeof(VmSlot));
	SySetInit(&pFrame->sLocal,&pVm->sAllocator,sizeof(VmSlot));
	SySetInit(&pFrame->sRef,&pVm->sAllocator,sizeof(VmSlot));
	SySetInit(&pFrame->aDupName,&pVm->sAllocator,sizeof(char *));
	pFrame->nActualArgs = -1; /* unknown until an arg-install site stamps it */
	/* Per-frame pending catch/finally return slot (always-init so release is
	 * unconditional; bHasRet is already 0 from SyZero). */
	PH7_MemObjInit(&(*pVm),&pFrame->sRet);
	return pFrame;
}
/* See ph7int.h. Run once the frame's hVar is released: its keys are these. */
PH7_PRIVATE void PH7_VmFrameFreeDupNames(ph7_vm *pVm,VmFrame *pFrame)
{
	char **azName = (char **)SySetBasePtr(&pFrame->aDupName);
	sxu32 n;
	for( n = 0 ; n < SySetUsed(&pFrame->aDupName) ; ++n ){
		SyMemBackendFree(&pVm->sAllocator,azName[n]);
	}
	SySetRelease(&pFrame->aDupName);
}
/* Forward declaration */
static void VmSpreadCaptureReset(ph7_vm *pVm);
/*
 * The file the code RUNNING RIGHT NOW is written in -- what php would call the
 * executing op array's filename, and what a trace frame records as its call site.
 *
 * Three answers, in order. An include/require/eval started from the current frame
 * means that unit's own top-level code is what is running, so the include stack's
 * top is the file (a frame is SHARED with the unit it includes: php gives the unit
 * an op array of its own, this engine does not). Otherwise it is the defining file
 * of the function whose frame this is -- the include stack is no help there, since
 * a call chain spanning files leaves it pointing at the outermost unit. And for
 * top-level code with no function at all, the include stack's top again.
 *
 * A `try` block pushes a frame of its own carrying no function, so the search for
 * the running function looks past those.
 */
PH7_PRIVATE SyString * PH7_VmExecutingUnitFile(ph7_vm *pVm)
{
	VmFrame *pFrame = pVm->pFrame;
	sxu32 nInc;
	while( pFrame && pFrame->pParent
	    && (pFrame->iFlags & (VM_FRAME_EXCEPTION|VM_FRAME_CATCH)) ){
		pFrame = pFrame->pParent;
	}
	nInc = SySetUsed(&pVm->aIncFrame);
	while( nInc > 0 && ((VmIncFrame *)SySetAt(&pVm->aIncFrame,nInc - 1))->bOpening ){
		nInc--;   /* a construct still opening its file runs no unit yet */
	}
	if( nInc > 0 ){
		VmIncFrame *pInc = (VmIncFrame *)SySetAt(&pVm->aIncFrame,nInc - 1);
		if( pInc && pInc->pFrame == (void *)pFrame ){
			return (SyString *)SySetPeek(&pVm->aFiles);
		}
	}
	if( pFrame && pFrame->pUserData ){
		ph7_vm_func *pFunc = (ph7_vm_func *)pFrame->pUserData;
		if( SyStringLength(&pFunc->sFile) > 0 ){
			return &pFunc->sFile;
		}
	}
	return (SyString *)SySetPeek(&pVm->aFiles);
}
/*
 * The name a diagnostic raised from inside this builtin belongs to, php's way:
 * the prelude builtin under whose body it is running when there is one, and
 * otherwise the builtin's own name. `zBuf` is scratch the caller owns -- a
 * compiled function's name aliases the chunk it was parsed from and is not
 * NUL-terminated, and every one of these messages is built with `%s`.
 *
 * See PH7_VmPreludeBuiltinFrame for why the outer name is the right one.
 */
PH7_PRIVATE const char * PH7_CtxDiagFuncName(ph7_context *pCtx,char *zBuf,int nBuf)
{
	ph7_vm_func *pFunc = PH7_VmPreludeBuiltinFrame(pCtx->pVm,0,0);
	int nName;
	if( pFunc == 0 ){
		return ph7_function_name(pCtx);
	}
	nName = (int)SyStringLength(&pFunc->sName);
	if( nName < 1 || nName >= nBuf ){
		return ph7_function_name(pCtx);
	}
	SyMemcpy(SyStringData(&pFunc->sName),zBuf,(sxu32)nName);
	zBuf[nName] = 0;
	return zBuf;
}
/*
 * The prelude builtin whose body is RUNNING, or 0 -- and the call site the
 * program wrote for it.
 *
 * ~24 builtins (scandir, glob, tempnam, tmpfile, hex2bin, checkdate, ...) are
 * written as embedded PHP in the builtin chunk, so each one runs in a VM frame
 * of its own. php has no such frame: every one of them is an INTERNAL function
 * there, whose C body is not PHP code and carries no line at all. So everything
 * a diagnostic asks about position has to be answered from the frame BELOW --
 * the file and line of the call the program wrote -- and the builtin has to
 * name ITSELF rather than whichever host builtin it reached for.
 *
 * Neither held. The whole chunk is one source line, so every diagnostic raised
 * anywhere under one of these reported `on line 1`, and so did the getFile()/
 * getLine() of every exception they throw: `scandir('')` said line 1 where php
 * says the caller's. And scandir()'s failed open said `opendir(/nope): Failed
 * to open directory` where php says `scandir(...)`, because the message names
 * the host builtin that raised it.
 *
 * The walk skips `try`/`catch` frames, which carry no function, and stops at
 * the first frame that is not a prelude builtin -- a user callback reached from
 * one is ordinary user code and keeps its own position. It walks past a RUN of
 * them (a prelude builtin calling another) so the site is always userland's,
 * while the name reported is the innermost, which is the internal function php
 * would have been inside.
 *
 * Only plain functions qualify. A method declared in a builtin chunk carries
 * VM_FUNC_INTERNAL too, and so does a native class's method shell, but those
 * have a receiver and php gives several of them real PHP frames.
 */
PH7_PRIVATE ph7_vm_func * PH7_VmPreludeBuiltinFrame(
	ph7_vm *pVm,        /* Target VM */
	SyString **ppFile,  /* OUT: file of the call the program wrote, or untouched */
	sxu32 *pnLine       /* OUT: its line, or untouched */
	)
{
	VmFrame *pFrame = pVm->pFrame;
	ph7_vm_func *pInner = 0;
	for(;;){
		ph7_vm_func *pFunc;
		while( pFrame && pFrame->pParent
		    && (pFrame->iFlags & (VM_FRAME_EXCEPTION|VM_FRAME_CATCH)) ){
			pFrame = pFrame->pParent;
		}
		if( pFrame == 0 || pFrame->pUserData == 0 ){
			break;
		}
		pFunc = (ph7_vm_func *)pFrame->pUserData;
		if( (pFunc->iFlags & (VM_FUNC_INTERNAL|VM_FUNC_CLASS_METHOD|VM_FUNC_CLOSURE))
			!= VM_FUNC_INTERNAL ){
			break;
		}
		if( pInner == 0 ){
			pInner = pFunc;
		}
		if( ppFile && SyStringLength(&pFrame->sCallFile) > 0 ){
			*ppFile = &pFrame->sCallFile;
		}
		if( pnLine ){
			*pnLine = pFrame->nCallLine;
		}
		pFrame = pFrame->pParent;
	}
	return pInner;
}
/* Defined with the variable-slot machinery below; VmEnterFrame is what arms it. */
static void VmNumberLocals(VmInstr *aInstr,sxu32 nInstr,sxu16 *pnName);
static void VmFrameNumberBody(VmFrame *pFrame,ph7_vm_func *pFunc);
/*
 * Enter a VM frame.
 */
PH7_PRIVATE sxi32 VmEnterFrame(
	ph7_vm *pVm,               /* Target VM */
	void *pUserData,           /* Upper-layer private data */
	ph7_class_instance *pThis, /* Top most class instance [i.e: Object in the PHP jargon]. NULL otherwise */
	VmFrame **ppFrame          /* OUT: Top most active frame */
	)
{
	VmFrame *pFrame;
	/* Allocate a new frame */
	pFrame = VmNewFrame(&(*pVm),pUserData,pThis);
	if( pFrame == 0 ){
		return SXERR_MEM;
	}
	pFrame->pSelfClass = pThis ? pThis->pClass : 0; /* the caller overwrites it for a static call */
	if( pUserData ){
		/* A function frame runs a body whose variables can be numbered; do it once,
		 * here, so every push site inherits it (the OP_CALL trampoline, a generator
		 * or fiber resume, a closure, an engine-dispatched magic method). A frame
		 * with no function -- the global one, a try's -- leaves pCodeBase 0 and its
		 * variables take the hash path. */
		VmFrameNumberBody(pFrame,(ph7_vm_func *)pUserData);
	}
	/* The line currently executing IS the call site for the frame being pushed. */
	pFrame->nCallLine = pVm->nCurLine;
	{
		/* ...and the file that line is in, which has to be read NOW: the include
		 * stack has moved on by the time a backtrace is taken. */
		SyString *pCallFile = PH7_VmExecutingUnitFile(&(*pVm));
		if( pCallFile ){
			pFrame->sCallFile = *pCallFile;
		}
	}
	/* Link to the list of active VM frame */
	pFrame->pParent = pVm->pFrame;
	pVm->pFrame = pFrame;
	if( ppFrame ){
		/* Write a pointer to the new VM frame */
		*ppFrame = pFrame;
	}
	return SXRET_OK;
}
/*
 * Link a foreign variable with the TOP most active frame.
 * Refer to the PH7_OP_UPLINK instruction implementation for more
 * information.
 */
PH7_PRIVATE sxi32 VmFrameLink(ph7_vm *pVm,SyString *pName)
{
	VmFrame *pTarget,*pGlobal;
	SyHashEntry *pEntry;
	sxi32 rc;
	pTarget = VmSkipExceptionFrames(pVm->pFrame);
	/* php's `global` names the GLOBAL scope and nothing else. PH7 walked the frame
	 * chain and linked the FIRST frame that happened to hold the name — and that
	 * chain is the CALL STACK, so `global $v` inside a callee bound the CALLER's
	 * local `$v`: the function read a value that depended on who called it, and its
	 * writes never reached the real global. */
	pGlobal = pTarget;
	while( pGlobal->pParent ){
		pGlobal = pGlobal->pParent;
	}
	if( pGlobal == pTarget ){
		/* Already the global scope: php's `global $x` is a no-op there. */
		return SXRET_OK;
	}
	/* A superglobal is already global storage; link ITS slot rather than creating a
	 * plain global that would shadow it. */
	pEntry = PH7_VmSuperGet(&(*pVm),pName->zString,pName->nByte);
	if( pEntry == 0 ){
		pEntry = SyHashGet(&pGlobal->hVar,(const void *)pName->zString,pName->nByte);
	}
	if( pEntry == 0 ){
		/* php CREATES the global (NULL) at the declaration, which is what makes the
		 * `global $out; $out = …;` initializer idiom work; PH7 left it unlinked and
		 * the assignment went to a local nobody could read. */
		rc = PH7_VmInstallGlobalVar(&(*pVm),pName->zString,pName->nByte,0,SXU32_HIGH);
		if( rc != SXRET_OK ){
			return rc;
		}
		pEntry = SyHashGet(&pGlobal->hVar,(const void *)pName->zString,pName->nByte);
		if( pEntry == 0 ){
			return SXERR_NOTFOUND;
		}
	}
	/* Bind the name in the calling frame to that slot — a REBIND when the frame
	 * already has a local of the same name, which php's `global` also replaces.
	 * A NEW binding keeps its name as the table's key, and a dynamic one
	 * (`global ${f()}`) is only on loan from an operand that is about to be
	 * popped: give it a copy of its own that goes with the activation, as a
	 * variable created by name gets. */
	if( SyHashGet(&pTarget->hVar,(const void *)pName->zString,pName->nByte) == 0 ){
		char *zDup = SyMemBackendStrDup(&pVm->sAllocator,pName->zString,pName->nByte);
		if( zDup == 0 ){
			return SXERR_MEM;
		}
		SySetPut(&pTarget->aDupName,(const void *)&zDup);
		PH7_VmBindVarSlot(&(*pVm),pTarget,zDup,pName->nByte,
			(sxu32)SX_PTR_TO_INT(pEntry->pUserData));
		return SXRET_OK;
	}
	PH7_VmBindVarSlot(&(*pVm),pTarget,pName->zString,pName->nByte,
		(sxu32)SX_PTR_TO_INT(pEntry->pUserData));
	return SXRET_OK;
}
/*
 * Invalidate a recorded in-place-catch resume target (ROOT B) that still points at
 * a frame about to be pool-freed, so a later VmRecordedResume can't match (and walk)
 * a dangling/reused frame. Called from every VmFrame free site (VmLeaveFrame and the
 * detached generator/fiber frame in VmReleaseExecCtx). In normal flow the target is
 * consumed before its catching body unwinds (the body is a pinned ancestor), so this
 * is defensive; it never fires for an intermediate exception wrapper popped during a
 * resume — pVm->pResumeFrame is always a real body, never a wrapper.
 */
PH7_PRIVATE void VmDropResumeTarget(ph7_vm *pVm, VmFrame *pFrame)
{
	if( pVm->pResumeFrame == pFrame ){
		VmClearResumeTarget(&(*pVm));
	}
}
/*
 * The four resume fields are ONE record: a frame, the landing pad inside it, the
 * bytecode array that pad indexes, and the operand-stack base to drain to. They
 * were written together but cleared, saved and restored INDIVIDUALLY (only the
 * frame), so a live frame could end up paired with a dead try's pad and depth —
 * which drains the operand stack to a foreign base and lands mid-statement, one
 * slot below the stack. These four functions are the only writers.
 */
PH7_PRIVATE void VmSetResumeTarget(ph7_vm *pVm,VmFrame *pFrame,sxu32 iPc,void *pInstr,sxi32 iStackDepth)
{
	pVm->pResumeFrame = pFrame;
	pVm->iResumePc = iPc;
	pVm->pResumeInstr = pInstr;
	pVm->iResumeStackDepth = iStackDepth;
}
PH7_PRIVATE void VmClearResumeTarget(ph7_vm *pVm)
{
	VmSetResumeTarget(&(*pVm),0,0,0,0);
}
PH7_PRIVATE void VmSaveResumeTarget(ph7_vm *pVm,VmResumeTarget *pSave)
{
	pSave->pFrame = pVm->pResumeFrame;
	pSave->iPc = pVm->iResumePc;
	pSave->pInstr = pVm->pResumeInstr;
	pSave->iStackDepth = pVm->iResumeStackDepth;
}
PH7_PRIVATE void VmRestoreResumeTarget(ph7_vm *pVm,const VmResumeTarget *pSave)
{
	VmSetResumeTarget(&(*pVm),pSave->pFrame,pSave->iPc,pSave->pInstr,pSave->iStackDepth);
}
/*
 * Leave the top-most active frame.
 */
/*
 * php's compiled-variable order for a body (ph7_vm_func::aCvOrder): parameters
 * first, then `use` captures, then each name the bytecode spells, by first
 * appearance -- the order zend assigns CV slots in, and so the order a returning
 * call frees them in. Built once; the names point into VM-lifetime storage.
 */
/* One name into ph7_vm_func::aCvOrder (VmFuncCvOrder), keeping its earliest line */
static void VmCvAdd(ph7_vm_func *pFunc,sxu32 *aLine,const char *zCv,sxu32 nCv,sxu32 nLine)
{
	sxu32 nLn = nLine ? nLine : SXU32_HIGH;
	sxu32 j;
	for( j = 0 ; j < pFunc->nCvOrder ; ++j ){
		if( pFunc->aCvOrder[j].nByte == nCv && SyMemcmp(pFunc->aCvOrder[j].zString,zCv,nCv) == 0 ){
			if( nLn < aLine[j] ){
				aLine[j] = nLn;
			}
			return;
		}
	}
	if( pFunc->nCvOrder >= pFunc->nCvCap ){
		return;
	}
	SyStringInitFromBuf(&pFunc->aCvOrder[pFunc->nCvOrder],zCv,nCv);
	aLine[pFunc->nCvOrder] = nLn;
	pFunc->nCvOrder++;
}
/*
 * The names an instruction array spells, into aCvOrder -- and those of the catch
 * bodies a try compiles DETACHED from it (ph7_exception_block::pByteCode), with
 * their `catch (E $e)` variable. The caller sized aCvOrder for the function's own
 * array; a detached body can only repeat names or add a few, so the array is
 * capped at its capacity (nCap) rather than grown.
 */
static void VmCvScan(ph7_vm_func *pFunc,sxu32 *aLine,VmInstr *aInstr,sxu32 nInstr,int iDepth)
{
	sxu32 i;
	if( iDepth > 32 || aInstr == 0 ){
		return;
	}
	for( i = 0 ; i < nInstr ; ++i ){
		if( pFunc->nCvOrder >= pFunc->nCvCap ){
			return;
		}
		if( (aInstr[i].iOp == PH7_OP_LOAD || aInstr[i].iOp == PH7_OP_STORE) && aInstr[i].p3 ){
			const char *zName = (const char *)aInstr[i].p3;
			VmCvAdd(pFunc,aLine,zName,(sxu32)SyStrlen(zName),aInstr[i].nLine);
		}else if( aInstr[i].iOp == PH7_OP_FOREACH_INIT && aInstr[i].p3 ){
			/* php's compiler takes the VALUE variable, then the key */
			const ph7_foreach_info *pInfo = (const ph7_foreach_info *)aInstr[i].p3;
			if( pInfo->sValue.nByte > 0 ){
				VmCvAdd(pFunc,aLine,pInfo->sValue.zString,pInfo->sValue.nByte,aInstr[i].nLine);
			}
			if( pInfo->sKey.nByte > 0 && pFunc->nCvOrder < pFunc->nCvCap ){
				VmCvAdd(pFunc,aLine,pInfo->sKey.zString,pInfo->sKey.nByte,aInstr[i].nLine);
			}
		}else if( aInstr[i].iOp == PH7_OP_LOAD_EXCEPTION && aInstr[i].p3 ){
			ph7_exception *pExc = (ph7_exception *)aInstr[i].p3;
			ph7_exception_block *aBlock = (ph7_exception_block *)SySetBasePtr(&pExc->sEntry);
			sxu32 k;
			for( k = 0 ; k < SySetUsed(&pExc->sEntry) ; ++k ){
				if( aBlock[k].sThis.nByte > 0 && pFunc->nCvOrder < pFunc->nCvCap ){
					/* The parser noted the catch variable at its own line; the
					 * LOAD_EXCEPTION's is the `try`'s, earlier -- add it only when
					 * nothing did. */
					sxu32 m;
					for( m = 0 ; m < pFunc->nCvOrder ; ++m ){
						if( pFunc->aCvOrder[m].nByte == aBlock[k].sThis.nByte
						 && SyMemcmp(pFunc->aCvOrder[m].zString,aBlock[k].sThis.zString,aBlock[k].sThis.nByte) == 0 ){
							break;
						}
					}
					if( m == pFunc->nCvOrder ){
						VmCvAdd(pFunc,aLine,aBlock[k].sThis.zString,aBlock[k].sThis.nByte,aInstr[i].nLine);
					}
				}
				if( aBlock[k].pByteCode ){
					VmCvScan(pFunc,aLine,(VmInstr *)SySetBasePtr(aBlock[k].pByteCode),
						SySetUsed(aBlock[k].pByteCode),iDepth + 1);
				}
			}
			if( pExc->iHasFinally ){
				VmCvScan(pFunc,aLine,(VmInstr *)SySetBasePtr(&pExc->sFinally),
					SySetUsed(&pExc->sFinally),iDepth + 1);
			}
		}
	}
}
PH7_PRIVATE void VmFuncCvOrder(ph7_vm *pVm,ph7_vm_func *pFunc)
{
	ph7_vm_func_arg *aArg = (ph7_vm_func_arg *)SySetBasePtr(&pFunc->aArgs);
	ph7_vm_func_closure_env *aEnv = (ph7_vm_func_closure_env *)SySetBasePtr(&pFunc->aClosureEnv);
	VmInstr *aInstr = (VmInstr *)SySetBasePtr(&pFunc->aByteCode);
	sxu32 nMax = SySetUsed(&pFunc->aArgs) + SySetUsed(&pFunc->aClosureEnv) + SySetUsed(&pFunc->aByteCode);
	sxu32 *aLine;
	sxu32 i,j,nBody,nSrcEnd;
	SXUNUSED(j);
	if( pFunc->bCvOrdered ){
		return;
	}
	pFunc->bCvOrdered = 1;
	pFunc->nCvOrder = 0;
	if( nMax < 1 ){
		return;
	}
	nMax += 64 + (pFunc->pCvSrc ? SySetUsed(pFunc->pCvSrc) : 0);   /* room for the names only a detached
	                                          * catch/finally body or the parser spells */
	pFunc->aCvOrder = (SyString *)SyMemBackendAlloc(&pVm->sAllocator,nMax * sizeof(SyString));
	pFunc->nCvCap = nMax;
	if( pFunc->aCvOrder == 0 ){
		return;
	}
	/* The source line each name first appears on: the bytecode is not in source
	 * order everywhere (a catch body is compiled out of line), the lines are. */
	aLine = (sxu32 *)SyMemBackendAlloc(&pVm->sAllocator,nMax * sizeof(sxu32));
	if( aLine == 0 ){
		return;
	}
#define CV_ADD(Z,N,L) VmCvAdd(pFunc,aLine,(Z),(N),(L))
	for( i = 0 ; i < SySetUsed(&pFunc->aArgs) ; ++i ){
		if( aArg[i].iFlags & VM_FUNC_ARG_VARIADIC ){
			continue; /* ranked LAST, below */
		}
		CV_ADD(aArg[i].sName.zString,aArg[i].sName.nByte,0);
	}
	for( i = 0 ; i < SySetUsed(&pFunc->aClosureEnv) ; ++i ){
		if( aEnv[i].sName.nByte == sizeof("this")-1
		 && SyMemcmp(aEnv[i].sName.zString,"this",sizeof("this")-1) == 0 ){
			continue; /* $this is no compiled variable */
		}
		CV_ADD(aEnv[i].sName.zString,aEnv[i].sName.nByte,0);
	}
	nBody = pFunc->nCvOrder;   /* parameters and captures stay first, as declared */
	{
		/* The parser's names first, in SOURCE order: within one line that is the
		 * order php's compiler meets them, which the bytecode does not keep. */
		VmCvSrc *aSrc = pFunc->pCvSrc ? (VmCvSrc *)SySetBasePtr(pFunc->pCvSrc) : 0;
		sxu32 nSrc = pFunc->pCvSrc ? SySetUsed(pFunc->pCvSrc) : 0;
		for( i = 0 ; i < nSrc ; ++i ){
			VmCvAdd(pFunc,aLine,aSrc[i].sName.zString,aSrc[i].sName.nByte,aSrc[i].nLine);
		}
	}
	nSrcEnd = pFunc->nCvOrder;
	VmCvScan(pFunc,aLine,aInstr,SySetUsed(&pFunc->aByteCode),0);
	{
		/* A name the parser noted keeps the line it noted it on: a loop condition's
		 * bytecode sits on the loop's FIRST line, but php compiles it after the body
		 * (PH7_GenCvDefer moved those names, and their line, behind it). */
		VmCvSrc *aSrc = pFunc->pCvSrc ? (VmCvSrc *)SySetBasePtr(pFunc->pCvSrc) : 0;
		sxu32 nSrc = pFunc->pCvSrc ? SySetUsed(pFunc->pCvSrc) : 0;
		for( i = 0 ; i < nSrc ; ++i ){
			if( aSrc[i].nLine < 1 ){
				continue;
			}
			for( j = nBody ; j < nSrcEnd ; ++j ){
				if( pFunc->aCvOrder[j].nByte == aSrc[i].sName.nByte
				 && SyMemcmp(pFunc->aCvOrder[j].zString,aSrc[i].sName.zString,aSrc[i].sName.nByte) == 0 ){
					aLine[j] = aSrc[i].nLine;
					break;
				}
			}
		}
	}
#undef CV_ADD
	/* Stable insertion sort of the body's names by first line */
	for( i = nBody + 1 ; i < pFunc->nCvOrder ; ++i ){
		SyString sCur = pFunc->aCvOrder[i];
		sxu32 nCur = aLine[i];
		for( j = i ; j > nBody && aLine[j-1] > nCur ; --j ){
			pFunc->aCvOrder[j] = pFunc->aCvOrder[j-1];
			aLine[j] = aLine[j-1];
		}
		pFunc->aCvOrder[j] = sCur;
		aLine[j] = nCur;
	}
	/* `foreach ($a as $k => $v)`: the parser meets the key first, php's compiler
	 * takes the VALUE first. Where both are first seen at that foreach, put the
	 * value ahead of the key. */
	for( i = 0 ; i < SySetUsed(&pFunc->aByteCode) ; ++i ){
		const ph7_foreach_info *pInfo;
		sxu32 k,iKey = SXU32_HIGH,iVal = SXU32_HIGH;
		if( aInstr[i].iOp != PH7_OP_FOREACH_INIT || aInstr[i].p3 == 0 ){
			continue;
		}
		pInfo = (const ph7_foreach_info *)aInstr[i].p3;
		if( pInfo->sKey.nByte < 1 || pInfo->sValue.nByte < 1 ){
			continue;
		}
		for( k = nBody ; k < pFunc->nCvOrder ; ++k ){
			if( pFunc->aCvOrder[k].nByte == pInfo->sKey.nByte
			 && SyMemcmp(pFunc->aCvOrder[k].zString,pInfo->sKey.zString,pInfo->sKey.nByte) == 0 ){
				iKey = k;
			}else if( pFunc->aCvOrder[k].nByte == pInfo->sValue.nByte
			 && SyMemcmp(pFunc->aCvOrder[k].zString,pInfo->sValue.zString,pInfo->sValue.nByte) == 0 ){
				iVal = k;
			}
		}
		if( iKey != SXU32_HIGH && iVal != SXU32_HIGH && iKey < iVal
		 && aLine[iKey] == aInstr[i].nLine && aLine[iVal] == aInstr[i].nLine ){
			SyString sVal = pFunc->aCvOrder[iVal];
			sxu32 nVal = aLine[iVal];
			for( k = iVal ; k > iKey ; --k ){
				pFunc->aCvOrder[k] = pFunc->aCvOrder[k-1];
				aLine[k] = aLine[k-1];
			}
			pFunc->aCvOrder[iKey] = sVal;
			aLine[iKey] = nVal;
		}
	}
	/* A variadic parameter goes LAST: php's call frame keeps the collected
	 * arguments as its own extra slots too, and frees those after every
	 * compiled variable -- so the elements outlive the body's other locals. */
	for( i = 0 ; i < SySetUsed(&pFunc->aArgs) ; ++i ){
		if( aArg[i].iFlags & VM_FUNC_ARG_VARIADIC ){
			sxu32 k;
			for( k = 0 ; k < pFunc->nCvOrder ; ++k ){
				if( pFunc->aCvOrder[k].nByte == aArg[i].sName.nByte
				 && SyMemcmp(pFunc->aCvOrder[k].zString,aArg[i].sName.zString,aArg[i].sName.nByte) == 0 ){
					break;
				}
			}
			if( k < pFunc->nCvOrder ){
				/* the body spelled it: take that entry out */
				for( ; k + 1 < pFunc->nCvOrder ; ++k ){
					pFunc->aCvOrder[k] = pFunc->aCvOrder[k+1];
				}
				pFunc->nCvOrder--;
			}
			VmCvAdd(pFunc,aLine,aArg[i].sName.zString,aArg[i].sName.nByte,0);
		}
	}
	SyMemBackendFree(&pVm->sAllocator,aLine);
	if( pFunc->nCvOrder < pFunc->nCvCap ){
		/* The capacity was an upper bound -- one slot per INSTRUCTION, the names a
		 * body could at most spell -- and nothing adds to the order once it is
		 * built (bCvOrdered), so it keeps only the names it found: a 300-instruction
		 * body was holding 5 KB for its dozen locals, for the life of the run. */
		SyString *aFit = (SyString *)SyMemBackendRealloc(&pVm->sAllocator,pFunc->aCvOrder,
			(pFunc->nCvOrder > 0 ? pFunc->nCvOrder : 1) * sizeof(SyString));
		if( aFit ){
			pFunc->aCvOrder = aFit;
			pFunc->nCvCap = pFunc->nCvOrder > 0 ? pFunc->nCvOrder : 1;
		}
	}
}
/*
 * Put a returning frame's locals in the order php frees them: by compiled
 * variable (ph7_vm_func::aCvOrder), and the names the body never spells
 * ($$n, extract()) after them in the order they appeared. Only the ORDER of
 * objects (and the containers that may hold them) is observable -- in which
 * destructors run and which handle a later `new` takes -- so a frame with
 * fewer than two such locals is left as it is.
 */
PH7_PRIVATE void VmOrderFrameLocals(ph7_vm *pVm,VmFrame *pFrame)
{
	ph7_vm_func *pFunc = (ph7_vm_func *)pFrame->pUserData;
	VmSlot *aSlot = (VmSlot *)SySetBasePtr(&pFrame->sLocal);
	sxu32 nSlot = SySetUsed(&pFrame->sLocal);
	sxu32 aRankBuf[16],*aRank = aRankBuf;
	SyHashEntry *pEntry;
	sxu32 i,j,nHeavy = 0;
	if( pFunc == 0 || nSlot < 2 ){
		return;
	}
	for( i = 0 ; i < nSlot && nHeavy < 2 ; ++i ){
		ph7_value *pVal = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,aSlot[i].nIdx);
		if( pVal && (pVal->iFlags & (MEMOBJ_OBJ|MEMOBJ_HASHMAP|MEMOBJ_RES)) ){
			nHeavy++;
		}
	}
	if( nHeavy < 2 ){
		return;
	}
	if( !pFunc->bCvOrdered ){
		if( pFunc->iFlags & VM_FUNC_CLOSURE ){
			return; /* a copy that was not handed its template's order */
		}
		VmFuncCvOrder(&(*pVm),pFunc);
	}
	if( pFunc->nCvOrder < 1 ){
		return;
	}
	if( nSlot > SX_ARRAYSIZE(aRankBuf) ){
		aRank = (sxu32 *)SyMemBackendAlloc(&pVm->sAllocator,nSlot * sizeof(sxu32));
		if( aRank == 0 ){
			return;
		}
	}
	for( i = 0 ; i < nSlot ; ++i ){
		aRank[i] = pFunc->nCvOrder + i;   /* unnamed: after every CV, as they came */
	}
	for( pEntry = SyHashFirstEntry(&pFrame->hVar) ; pEntry ; pEntry = SyHashEntryNext(pEntry) ){
		sxu32 nIdx = (sxu32)SX_PTR_TO_INT(pEntry->pUserData);
		sxu32 r;
		for( r = 0 ; r < pFunc->nCvOrder ; ++r ){
			if( pFunc->aCvOrder[r].nByte == pEntry->nKeyLen
			 && SyMemcmp(pFunc->aCvOrder[r].zString,pEntry->pKey,pEntry->nKeyLen) == 0 ){
				break;
			}
		}
		if( r == pFunc->nCvOrder ){
			continue;
		}
		for( i = 0 ; i < nSlot ; ++i ){
			if( aSlot[i].nIdx == nIdx && r < aRank[i] ){
				aRank[i] = r;
			}
		}
	}
	/* Stable insertion sort of the slots by rank */
	for( i = 1 ; i < nSlot ; ++i ){
		VmSlot sCur = aSlot[i];
		sxu32 nCur = aRank[i];
		for( j = i ; j > 0 && aRank[j-1] > nCur ; --j ){
			aSlot[j] = aSlot[j-1];
			aRank[j] = aRank[j-1];
		}
		aSlot[j] = sCur;
		aRank[j] = nCur;
	}
	if( aRank != aRankBuf ){
		SyMemBackendFree(&pVm->sAllocator,aRank);
	}
}
/*
 * A name of this frame bound by reference to a slot it does NOT own -- an element
 * (`$r = &$a[0]`), or a local of a frame already gone -- was the slot's last holder
 * when the array (or that frame) died first: `$r = &$a[0]; unset($a);`. The frame's
 * own locals are released by the sLocal pass that follows; nothing else would ever
 * release this one, so the element leaked with every call. php frees it with its
 * last reference.
 */
PH7_PRIVATE void VmFrameReleaseForeignSlot(ph7_vm *pVm,VmFrame *pFrame,sxu32 nIdx)
{
	VmSlot *aLocal = (VmSlot *)SySetBasePtr(&pFrame->sLocal);
	sxu32 n;
	for( n = 0 ; n < SySetUsed(&pFrame->sLocal) ; ++n ){
		if( aLocal[n].nIdx == nIdx ){
			return;
		}
	}
	PH7_VmReleaseUnheldSlot(&(*pVm),nIdx);
}
/*
 * Free a finished activation's locals, php's i_free_compiled_variables: its NAME
 * bindings leave the reference table first, then every local whose last holder
 * the frame was goes, in compiled-variable order, each destructor running with
 * the throws before it held back and chained (see PH7_HashmapRelease). Both sets
 * are emptied, so a later VmLeaveFrame of the same frame frees nothing twice.
 * Answers the newest exception the destructors threw (one reference), or 0.
 */
PH7_PRIVATE ph7_class_instance * PH7_VmFrameDropLocals(ph7_vm *pVm,VmFrame *pFrame)
{
	VmSlot *aSlot;
	sxu32 n;
	sxu32 nFenceIn;
	ph7_class_instance *pExcIn;
	ph7_class_instance *pThrown = 0;
	/* Remove this frame's NAME bindings from the reference table FIRST: a local
	 * is a holder of its own slot, and the release decision below counts holders
	 * (it also stops the record keeping pointers to hash entries this teardown
	 * is about to free). */
	aSlot = (VmSlot *)SySetBasePtr(&pFrame->sRef);
	for(n = 0 ; n < SySetUsed(&pFrame->sRef) ; ++n ){
		PH7_VmRefObjRemove(&(*pVm),aSlot[n].nIdx,(SyHashEntry *)aSlot[n].pUserData,0);
		VmFrameReleaseForeignSlot(&(*pVm),pFrame,aSlot[n].nIdx);
	}
	/* Restore local variable to the free pool so that they can be reused again,
	 * in php's compiled-variable order. Every local goes even when a destructor
	 * throws: its throw is held back from the outer handlers, the next one
	 * chains onto it, and the newest leaves once all are gone -- as an array's
	 * release does it (PH7_HashmapRelease). */
	nFenceIn = pVm->nThrowFence;
	pExcIn = pVm->pFencedExc;
	pVm->pFencedExc = 0;
	pVm->nThrowFence = SySetUsed(&pVm->aException) + 1;
	VmOrderFrameLocals(&(*pVm),pFrame);
	aSlot = (VmSlot *)SySetBasePtr(&pFrame->sLocal);
	for(n = 0 ; n < SySetUsed(&pFrame->sLocal) ; ++n ){
		if( PH7_VmSlotHolderCount(&(*pVm),aSlot[n].nIdx) > 0 ){
			/* Something OUTSIDE this frame refers to the local: an array element
			 * bound to it (`function f(){ $v = 9; return [1, &$v]; }`) or another
			 * name. php keeps the VALUE for whoever is left holding it — PH7 tore
			 * down the slot and the reference table took the holders with it, so
			 * the returned array came back one element SHORT. The last holder to
			 * die releases the slot (PH7_VmReleaseUnheldSlot). */
			continue;
		}
		/* Unset the local variable */
		PH7_VmUnsetMemObj(&(*pVm),aSlot[n].nIdx,FALSE);
		if( pVm->pFencedExc ){
			ph7_class_instance *pNew = pVm->pFencedExc;
			pVm->pFencedExc = 0;
			if( pThrown ){
				PH7_VmExceptionChainPrevious(pNew,pThrown);
				PH7_ClassInstanceUnref(pThrown);
			}
			pThrown = pNew; /* (the fence's reference) */
		}
		aSlot = (VmSlot *)SySetBasePtr(&pFrame->sLocal); /* (a destructor may grow it) */
	}
	pVm->nThrowFence = nFenceIn;
	pVm->pFencedExc = pExcIn;
	SySetReset(&pFrame->sRef);
	SySetReset(&pFrame->sLocal);
	return pThrown;
}
/*
 * The part of a frame's teardown php's unwind makes OBSERVABLE before the handler
 * that takes a throw runs: the destructors. Each local holding an OBJECT that
 * nothing outside the frame refers to is released IN PLACE (the value becomes
 * null), in compiled-variable order, throws held back and chained as
 * PH7_VmFrameDropLocals does. Everything else -- strings, arrays, the slots and
 * name bindings themselves -- stays for the frame's real teardown: the frame is
 * still in the middle of an instruction whose native code may hold the bytes of
 * one of its operands (a callable's name it formats an error with once the
 * autoloader it ran has thrown). Answers the newest exception thrown, or 0.
 */
PH7_PRIVATE ph7_class_instance * PH7_VmFrameReleaseLocalObjects(ph7_vm *pVm,VmFrame *pFrame)
{
	VmSlot *aSlot;
	sxu32 n;
	sxu32 nFenceIn = pVm->nThrowFence;
	ph7_class_instance *pExcIn = pVm->pFencedExc;
	ph7_class_instance *pThrown = 0;
	pVm->pFencedExc = 0;
	pVm->nThrowFence = SySetUsed(&pVm->aException) + 1;
	VmOrderFrameLocals(&(*pVm),pFrame);
	aSlot = (VmSlot *)SySetBasePtr(&pFrame->sLocal);
	for(n = 0 ; n < SySetUsed(&pFrame->sLocal) ; ++n ){
		ph7_value *pVal;
		VmSlot *aRef = (VmSlot *)SySetBasePtr(&pFrame->sRef);
		sxu32 r,nOwn = 0;
		/* the frame's own name bindings stay (the slot does), and each counts
		 * as a holder: only a holder BEYOND them keeps the value */
		for( r = 0 ; r < SySetUsed(&pFrame->sRef) ; ++r ){
			if( aRef[r].nIdx == aSlot[n].nIdx ){
				nOwn++;
			}
		}
		if( PH7_VmSlotHolderCount(&(*pVm),aSlot[n].nIdx) > nOwn ){
			continue;      /* held outside the frame: not this frame's to free */
		}
		pVal = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,aSlot[n].nIdx);
		if( pVal == 0 || (pVal->iFlags & MEMOBJ_OBJ) == 0 ){
			continue;
		}
		PH7_MemObjRelease(pVal);
		if( pVm->pFencedExc ){
			ph7_class_instance *pNew = pVm->pFencedExc;
			pVm->pFencedExc = 0;
			if( pThrown ){
				PH7_VmExceptionChainPrevious(pNew,pThrown);
				PH7_ClassInstanceUnref(pThrown);
			}
			pThrown = pNew;
		}
		aSlot = (VmSlot *)SySetBasePtr(&pFrame->sLocal); /* (a destructor may grow it) */
	}
	pVm->nThrowFence = nFenceIn;
	pVm->pFencedExc = pExcIn;
	return pThrown;
}
PH7_PRIVATE void VmLeaveFrame(ph7_vm *pVm)
{
		VmFrame *pCurFrame = pVm->pFrame;
	if( pCurFrame ){
		/* Unlink from the list of active VM frame */
		pVm->pFrame = pCurFrame->pParent;
		/* End the foreach walks this activation never finished, before its locals go:
		 * a step retains its subject, and an object walk holds a cursor registered on
		 * the instance. */
		VmReleaseFrameForeachSteps(&(*pVm),pCurFrame);
		if( pCurFrame->pParent && (pCurFrame->iFlags & VM_FRAME_EXCEPTION) == 0 ){
			ph7_class_instance *pThrown;
			sxu32 nSaveLine = pVm->nCurLine;
			if( pCurFrame->nCallLine ){
				/* php frees a function's locals once its frame is left: a destructor
				 * that runs for one is called from the CALLER's line */
				pVm->nCurLine = pCurFrame->nCallLine;
			}
			pThrown = PH7_VmFrameDropLocals(&(*pVm),pCurFrame);
			if( pThrown ){
				VmBoundaryPark(pVm,VmThrowException(pVm,pThrown));
				PH7_ClassInstanceUnref(pThrown);
			}
			pVm->nCurLine = nSaveLine;
		}
		/* Release internal containers */
		SyHashRelease(&pCurFrame->hVar);
		PH7_VmFrameFreeDupNames(&(*pVm),pCurFrame);
		SySetRelease(&pCurFrame->sArg);
		SySetRelease(&pCurFrame->sLocal);
		SySetRelease(&pCurFrame->sRef);
		/* Release the per-frame pending-return slot (a frame-level resource like the
		 * containers above — released for every frame, including transparent
		 * exception/catch wrappers, which never own a return so it is empty there). */
		PH7_MemObjRelease(&pCurFrame->sRet);
		/* Drop a recorded in-place-catch resume target pointing at this frame (ROOT B). */
		VmDropResumeTarget(pVm,pCurFrame);
		/* This activation no longer needs the function it was running. For a
		 * run-time closure that is one of the two holds on its per-instantiation
		 * copy -- the other is the Closure object -- and the copy goes when both
		 * are gone. pUserData is a ph7_vm_func for a user-function frame and 0 for
		 * every other kind (the global frame, an exception wrapper, a local exec). */
		if( pCurFrame->pUserData ){
			PH7_VmClosureFuncUnref(&(*pVm),(ph7_vm_func *)pCurFrame->pUserData);
		}
		/* ...and the Closure it was called through, last, as php releases it. */
		if( pCurFrame->pClosureObj ){
			PH7_ClassInstanceUnref(pCurFrame->pClosureObj);
		}
		/* Release the whole structure */
		SyMemBackendPoolFree(&pVm->sAllocator,pCurFrame);
	}
}
/*
 * Pin a memory-object slot past its owning frame: remove it from whichever
 * active frame's local-teardown set records it (walking the parent chain
 * covers by-ref argument aliases whose slot belongs to a caller), and flag
 * its reference record VM_REF_IDX_KEEP so unset() cannot recycle the index.
 * Used for by-reference closure captures (`use (&$x)`), whose slot must stay
 * alive as long as the closure itself: the slot then lives until VM reset —
 * php frees it by refcount, PHL trades that for a script-lifetime pin.
 */
/*
 * Remove a memobj slot from whichever active frame's local-teardown set (sLocal)
 * records it — walking the parent chain covers by-reference aliases whose slot is
 * owned by a caller. Returns TRUE if an entry was dropped.
 *
 * A slot lands in sLocal so VmLeaveFrame frees it when the frame exits. But a slot
 * can leave its frame's ownership EARLY — pinned past the frame (VmPinMemObjSlot),
 * or returned to the free pool by unset() — and once the index is recycled for a
 * different owner (an object property reserved with VM_REF_IDX_KEEP, say) a stale
 * sLocal entry makes VmLeaveFrame release that unrelated owner's value. Dropping the
 * entry at the point the slot leaves the frame closes that use-after-free.
 */
PH7_PRIVATE int VmDropFrameLocalSlot(ph7_vm *pVm,sxu32 nIdx)
{
	VmFrame *pFrame;
	for( pFrame = pVm->pFrame ; pFrame ; pFrame = pFrame->pParent ){
		VmSlot *aSlot = (VmSlot *)SySetBasePtr(&pFrame->sLocal);
		sxu32 n;
		for( n = 0 ; n < SySetUsed(&pFrame->sLocal) ; ++n ){
			if( aSlot[n].nIdx == nIdx ){
				/* Swap-remove: teardown order over sLocal is immaterial */
				aSlot[n] = aSlot[SySetUsed(&pFrame->sLocal)-1];
				(void)SySetPop(&pFrame->sLocal);
				return TRUE; /* Slot owned by exactly one frame */
			}
		}
	}
	return FALSE;
}
/*
 * The superglobal table, asked the cheap question first.
 *
 * Every variable access consults hSuper before the frame -- php resolves $_SERVER
 * the same in every scope, so the order is the semantics and cannot change -- and
 * for the ~9 names that are superglobals ($GLOBALS and the $_* set) the answer is
 * no. Hashing a whole variable name to learn that was, measured on the ecosystem
 * gate's phpcs step, 101M of the engine's 325M hash-table lookups.
 *
 * aSuperFirst is the set of first bytes any INSTALLED superglobal name starts
 * with, so a name whose first byte is not in it cannot be one and never reaches
 * the table. It is a set and not a fixed 'G'/'_' test because an embedder may
 * install a superglobal of its own (PH7_VM_CONFIG_CREATE_SUPER).
 */
PH7_PRIVATE SyHashEntry * PH7_VmSuperGet(ph7_vm *pVm,const char *zName,sxu32 nByte)
{
	unsigned char c;
	if( nByte < 1 || zName == 0 ){
		return 0;
	}
	c = (unsigned char)zName[0];
	if( (pVm->aSuperFirst[c >> 5] & (1u << (c & 31))) == 0 ){
		return 0;
	}
	return SyHashGet(&pVm->hSuper,(const void *)zName,nByte);
}
/* Record a name just installed in hSuper. Every insertion into that table must
 * come through here, or the lookup above stops finding it. */
PH7_PRIVATE void PH7_VmSuperNote(ph7_vm *pVm,const char *zName,sxu32 nByte)
{
	VmFrame *pFrame;
	unsigned char c;
	if( nByte < 1 || zName == 0 ){
		return;
	}
	c = (unsigned char)zName[0];
	pVm->aSuperFirst[c >> 5] |= (1u << (c & 31));
	/* A name the frames may already have memoized as an ordinary variable now
	 * resolves through hSuper instead, and hSuper is consulted FIRST. Installing a
	 * superglobal is a VM-configuration act with only the global frame live, so the
	 * active chain is every frame there is to correct. */
	for( pFrame = pVm->pFrame ; pFrame ; pFrame = pFrame->pParent ){
		VmVarMemoFlush(pFrame);
	}
}
/*
 * php's $GLOBALS is its symbol table, and a superglobal is in it only once
 * something put it there: the CLI's argv and argc, then _GET, _POST, _COOKIE,
 * _FILES and _SERVER at request startup, then _ENV and _REQUEST
 * (auto_globals_jit) as compiled code first names them, and _SESSION at
 * session_start(). The built-in server has no argv or argc, and builds _SERVER
 * the way it builds _ENV. PHL installs every superglobal at once, so just
 * before the main program runs the view is put in that order and the ones
 * nothing has named yet leave it. They stay superglobals, reachable by name.
 */
static int VmSuperIsUndef(ph7_vm *pVm,sxu32 nIdx);
static const char * const azGlobalsHead[] = {
	"argv", "argc", "_GET", "_POST", "_COOKIE", "_FILES", "_SERVER"
};
/* The names compiled code can bring in, numbered from 1 in aSuperNamed[]. */
static const char * const azGlobalsJit[] = { "_ENV", "_REQUEST", "_SERVER" };
static ph7_hashmap_node * VmGlobalsNode(ph7_hashmap *pMap,const char *zName)
{
	ph7_hashmap_node *pNode = 0;
	if( HashmapLookupBlobKey(pMap,(const void *)zName,(sxu32)SyStrlen(zName),&pNode) != SXRET_OK ){
		return 0;
	}
	return pNode;
}
static int VmGlobalsNamed(ph7_vm *pVm,sxu32 iJit)
{
	sxu32 i;
	for( i = 0 ; i < pVm->nSuperNamed ; ++i ){
		if( pVm->aSuperNamed[i] == iJit + 1 ){
			return 1;
		}
	}
	return 0;
}
/* Take pNode out of the map's insertion list and put it back FIRST (oldest).
 * The list runs pFirst -> pPrev -> ... -> pLast; pNext points at the older
 * neighbour. */
static void VmGlobalsMoveFirst(ph7_hashmap *pMap,ph7_hashmap_node *pNode)
{
	if( PH7_HashmapFirst(pMap) == pNode ){
		return;
	}
	if( pNode->pPrev ){
		pNode->pPrev->pNext = pNode->pNext;
	}else{
		pMap->pTail = pNode->pNext;
	}
	if( pNode->pNext ){
		pNode->pNext->pPrev = pNode->pPrev;
	}
	pNode->pNext = 0;
	pNode->pPrev = PH7_HashmapFirst(pMap);
	PH7_HashmapFirst(pMap)->pNext = pNode;
	pMap->pHead = pNode;
}
PH7_PRIVATE void PH7_VmArrangeGlobals(ph7_vm *pVm)
{
	/* Never listed up front; the last two only by the CLI. */
	static const char * const azDrop[] = { "_SESSION", "argv", "argc" };
	ph7_hashmap *pMap = pVm->pGlobal;
	ph7_hashmap_node *apHead[SX_ARRAYSIZE(azGlobalsHead) + SX_ARRAYSIZE(azGlobalsJit) + 2];
	ph7_hashmap_node *pNode;
	int bHttp = pVm->bHttpContext;
	sxu32 nHead = 0;
	sxu32 n;
	if( pMap == 0 || pVm->bGlobalsArranged ){
		return;
	}
	pVm->bGlobalsArranged = 1;
	/* What nothing has put in the symbol table yet leaves the view. The
	 * superglobal's own slot is held by hSuper and survives. */
	for( n = 0 ; n < SX_ARRAYSIZE(azDrop) ; ++n ){
		if( n < 1 || bHttp ){
			if( (pNode = VmGlobalsNode(pMap,azDrop[n])) != 0 ){
				PH7_HashmapUnlinkNode(pNode,1);
			}
		}
	}
	if( !PH7_VmIniGetBool(&(*pVm),"auto_globals_jit",1) ){
		/* auto_globals_jit off: php builds every superglobal as the request
		 * starts, in its registration order (php_startup_auto_globals), and a
		 * session.auto_start session's _SESSION joins after them. Nothing waits
		 * for compiled code to name it. */
		static const char * const azEager[] = {
			"argv", "argc", "_GET", "_POST", "_COOKIE", "_SERVER", "_ENV", "_REQUEST", "_FILES"
		};
		SyHashEntry *pSess;
		for( n = 0 ; n < SX_ARRAYSIZE(azEager) ; ++n ){
			if( (pNode = VmGlobalsNode(pMap,azEager[n])) != 0 ){
				apHead[nHead++] = pNode;
			}
		}
		pSess = PH7_VmSuperGet(&(*pVm),"_SESSION",sizeof("_SESSION")-1);
		if( pSess && !VmSuperIsUndef(&(*pVm),(sxu32)SX_PTR_TO_INT(pSess->pUserData)) ){
			VmHashmapRefInsert(pMap,"_SESSION",sizeof("_SESSION")-1,(sxu32)SX_PTR_TO_INT(pSess->pUserData));
			if( (pNode = VmGlobalsNode(pMap,"_SESSION")) != 0 ){
				apHead[nHead++] = pNode;
			}
		}
		while( nHead > 0 ){
			VmGlobalsMoveFirst(pMap,apHead[--nHead]);
		}
		pMap->pCurNode = PH7_HashmapFirst(pMap);
		pVm->nGlobalsHead = pMap->nEntry;
		return;
	}
	for( n = 0 ; n < SX_ARRAYSIZE(azGlobalsJit) ; ++n ){
		/* _SERVER (the last) is named only under the server */
		if( (n < 2 || bHttp) && !VmGlobalsNamed(pVm,n)
		 && (pNode = VmGlobalsNode(pMap,azGlobalsJit[n])) != 0 ){
			PH7_HashmapUnlinkNode(pNode,1);
		}
	}
	/* The rest go first, in php's order: the startup set (whose _SERVER is a
	 * named one under the server), then the named ones in naming order. A
	 * session.auto_start session is started between the two halves of the
	 * startup set, and that is where _SESSION joins (even when it failed
	 * reading: php's track init came first). */
	for( n = 0 ; n < SX_ARRAYSIZE(azGlobalsHead) ; ++n ){
		int bJit = bHttp && n == SX_ARRAYSIZE(azGlobalsHead) - 1; /* _SERVER */
		if( n == SX_ARRAYSIZE(azGlobalsHead) - 1 ){
			SyHashEntry *pSess = PH7_VmSuperGet(&(*pVm),"_SESSION",sizeof("_SESSION")-1);
			if( pSess && !VmSuperIsUndef(&(*pVm),(sxu32)SX_PTR_TO_INT(pSess->pUserData)) ){
				VmHashmapRefInsert(pMap,"_SESSION",sizeof("_SESSION")-1,
					(sxu32)SX_PTR_TO_INT(pSess->pUserData));
				if( (pNode = VmGlobalsNode(pMap,"_SESSION")) != 0 ){
					apHead[nHead++] = pNode;
				}
			}
		}
		if( !bJit && (pNode = VmGlobalsNode(pMap,azGlobalsHead[n])) != 0 ){
			apHead[nHead++] = pNode;
		}
	}
	for( n = 0 ; n < pVm->nSuperNamed ; ++n ){
		sxu32 iJit = pVm->aSuperNamed[n] - 1;
		if( (iJit < 2 || bHttp) && (pNode = VmGlobalsNode(pMap,azGlobalsJit[iJit])) != 0 ){
			apHead[nHead++] = pNode;
		}
	}
	while( nHead > 0 ){
		VmGlobalsMoveFirst(pMap,apHead[--nHead]);
	}
	pMap->pCurNode = PH7_HashmapFirst(pMap);
	/* Everything the table holds now came before the script's first statement. */
	pVm->nGlobalsHead = pMap->nEntry;
}
static int VmSuperIsUndef(ph7_vm *pVm,sxu32 nIdx)
{
	sxu32 i;
	for( i = 0 ; i < pVm->nSuperUndef ; ++i ){
		if( pVm->aSuperUndef[i] == nIdx ){
			return 1;
		}
	}
	return 0;
}
PH7_PRIVATE void PH7_VmSuperSetUndef(ph7_vm *pVm,sxu32 nIdx,int bUndef)
{
	sxu32 i;
	for( i = 0 ; i < pVm->nSuperUndef ; ++i ){
		if( pVm->aSuperUndef[i] == nIdx ){
			if( !bUndef ){
				pVm->aSuperUndef[i] = pVm->aSuperUndef[--pVm->nSuperUndef];
			}
			return;
		}
	}
	if( bUndef && pVm->nSuperUndef < SX_ARRAYSIZE(pVm->aSuperUndef) ){
		pVm->aSuperUndef[pVm->nSuperUndef++] = nIdx;
	}
}
/* Superglobal zName joins $GLOBALS at the end, unless it is listed already
 * (bMoveLast: listed or not, it ends up last). */
static void VmGlobalsJoin(ph7_vm *pVm,const char *zName,sxu32 nByte,int bMoveLast)
{
	ph7_hashmap_node *pNode = 0;
	SyHashEntry *pEntry;
	if( pVm->pGlobal == 0 || (pEntry = PH7_VmSuperGet(&(*pVm),zName,nByte)) == 0 ){
		return;
	}
	/* Joining the symbol table is what defines it. */
	PH7_VmSuperSetUndef(&(*pVm),(sxu32)SX_PTR_TO_INT(pEntry->pUserData),0);
	if( HashmapLookupBlobKey(pVm->pGlobal,(const void *)zName,nByte,&pNode) == SXRET_OK && pNode ){
		if( !bMoveLast ){
			return;
		}
		PH7_HashmapUnlinkNode(pNode,1);
	}
	VmHashmapRefInsert(pVm->pGlobal,zName,nByte,(sxu32)SX_PTR_TO_INT(pEntry->pUserData));
}
/*
 * unset($_GET) -- or unset($GLOBALS['_GET']), in any scope: php drops the name
 * from its symbol table. The superglobal stays one (a later write from anywhere
 * recreates it, last in $GLOBALS), but until then it is undefined: isset() is
 * false and a read warns. Its value goes with the name.
 */
PH7_PRIVATE sxi32 PH7_VmSuperUnset(ph7_vm *pVm,const char *zName,sxu32 nByte)
{
	SyHashEntry *pEntry = PH7_VmSuperGet(&(*pVm),zName,nByte);
	ph7_hashmap_node *pNode = 0;
	ph7_value *pObj;
	VmFrame *pFrame;
	sxu32 nIdx;
	if( pEntry == 0 ){
		return SXRET_OK;
	}
	nIdx = (sxu32)SX_PTR_TO_INT(pEntry->pUserData);
	if( nIdx == pVm->nGlobalIdx || VmSuperIsUndef(&(*pVm),nIdx) ){
		return SXRET_OK;
	}
	if( pVm->pGlobal
	 && HashmapLookupBlobKey(pVm->pGlobal,(const void *)zName,nByte,&pNode) == SXRET_OK && pNode ){
		PH7_HashmapUnlinkNode(pNode,1);
	}
	/* The name moves to a fresh, empty slot; the old value stays with whatever
	 * still refers to it (`$r = &$_GET; unset($_GET);` leaves $r the array) and
	 * goes with its last holder, as an ordinary unset's does. */
	pObj = PH7_ReserveMemObj(&(*pVm));
	if( pObj == 0 ){
		return SXERR_MEM;
	}
	PH7_VmRefObjRemove(&(*pVm),nIdx,pEntry,0);
	pEntry->pUserData = SX_INT_TO_PTR(pObj->nIdx);
	PH7_VmRefObjInstall(&(*pVm),pObj->nIdx,pEntry,0,0);
	if( pVm->iSessStatus == 2 /* PHP_SESSION_ACTIVE */
	 && nByte == sizeof("_SESSION")-1 && SyMemcmp(zName,"_SESSION",nByte) == 0 ){
		/* php's session module holds the array itself, and writes it back at the
		 * end whatever the symbol table says: the NAME goes to a new, unrelated
		 * slot, and the session keeps the old one (vm_builtin_session.c). */
		if( pVm->nSessHeldIdx != SXU32_HIGH ){
			VmUnpinMemObjSlot(&(*pVm),pVm->nSessHeldIdx);
		}
		VmPinMemObjSlotCounted(&(*pVm),nIdx);
		pVm->nSessHeldIdx = nIdx;
	}else{
		PH7_VmReleaseUnheldSlot(&(*pVm),nIdx);
	}
	PH7_VmSuperSetUndef(&(*pVm),pObj->nIdx,1);
	/* A frame may have the slot memoized for the name (see VmFrame). */
	for( pFrame = pVm->pFrame ; pFrame ; pFrame = pFrame->pParent ){
		VmVarMemoFlush(pFrame);
	}
	return SXRET_OK;
}
/*
 * The warning for reading a variable that does not exist: php says "global" for
 * a superglobal ($_SESSION before any session started).
 */
PH7_PRIVATE const char * PH7_VmUndefinedVarFmt(ph7_vm *pVm,const SyString *pName)
{
	return PH7_VmSuperGet(&(*pVm),pName->zString,pName->nByte)
		? "Undefined global variable $%z" : "Undefined variable $%z";
}
/*
 * Code naming superglobal zName has been compiled, or (for _SESSION) a session
 * has started: before the first run the name is remembered for
 * PH7_VmArrangeGlobals; after it, the superglobal joins $GLOBALS now, at the
 * end -- and php's session start puts _SESSION back at the end every time.
 */
PH7_PRIVATE void PH7_VmSuperNamed(ph7_vm *pVm,const char *zName,sxu32 nByte)
{
	sxu32 n;
	if( !pVm->bGlobalsArranged ){
		if( nByte == sizeof("_SESSION")-1 && SyMemcmp(zName,"_SESSION",nByte) == 0 ){
			/* A session.auto_start session: defined now, and listed where
			 * PH7_VmArrangeGlobals puts it. */
			SyHashEntry *pSess = PH7_VmSuperGet(&(*pVm),zName,nByte);
			if( pSess ){
				PH7_VmSuperSetUndef(&(*pVm),(sxu32)SX_PTR_TO_INT(pSess->pUserData),0);
			}
			return;
		}
		for( n = 0 ; n < SX_ARRAYSIZE(azGlobalsJit) ; ++n ){
			if( nByte == SyStrlen(azGlobalsJit[n])
			 && SyMemcmp(zName,azGlobalsJit[n],nByte) == 0 && !VmGlobalsNamed(pVm,n) ){
				pVm->aSuperNamed[pVm->nSuperNamed++] = (sxu8)(n + 1);
			}
		}
		return;
	}
	VmGlobalsJoin(&(*pVm),zName,nByte,
		nByte == sizeof("_SESSION")-1 && SyMemcmp(zName,"_SESSION",nByte) == 0);
}
/*
 * Skip exception frames to reach the nearest non-exception frame.
 * Exception frames are transparent wrappers pushed by try/catch and
 * should be skipped when looking for the real execution context.
 */
PH7_PRIVATE VmFrame * VmSkipExceptionFrames(VmFrame *pFrame)
{
	while( pFrame->pParent && (pFrame->iFlags & VM_FRAME_EXCEPTION) ){
		pFrame = pFrame->pParent;
	}
	return pFrame;
}
/*
 * After a `catch` ran IN PLACE inside VmThrowException, the throwing site — which
 * may be several frames below the frame that caught the exception — must resume at
 * the CATCHING body's landing pad, not the lexically/stack-nearest try. To make that
 * possible VmThrowException records the catching body frame (pVm->pResumeFrame) and
 * its post-try landing pad (pVm->iResumePc) when it handles a throw in place.
 *
 * This predicate, consulted at every resume site, returns TRUE and sets *pResumePc
 * when the CURRENT exec is the one that owns the catching frame — so the landing pc
 * is valid against this exec's bytecode array. It returns FALSE to mean "propagate"
 * (goto Exception / return PH7_EXCEPTION), so the exception keeps unwinding until it
 * reaches the exec that actually caught it, which then matches and lands. A
 * catch/finally mini-program (bReturnPropagates) NEVER resumes: an in-place catch's
 * landing pad indexes the enclosing function's bytecode, never the mini-program's
 * small array — so it always propagates to its enclosing body. The recorded target
 * is consumed one-shot on a match. pEntryFrame is the running exec's entry frame;
 * VmSkipExceptionFrames yields its real body frame.
 *
 * This replaces the older "is there a resumable try frame here" test
 * (VmTryFrameInCurrentExec on pVm->pFrame), which answered presence-of-a-try rather
 * than identity-of-the-catcher and so resumed at the wrong landing pad whenever the
 * catching frame was not the nearest try (ROOT B).
 */
PH7_PRIVATE int VmRecordedResume(ph7_vm *pVm,sxi32 *pResumePc,VmFrame *pEntryFrame,VmInstr *aInstr)
{
	if( pVm->pResumeFrame == 0 ){
		return FALSE; /* no in-place catch recorded for this in-flight throw */
	}
	if( pEntryFrame == 0 ){
		/* A SYNTHETIC exec state — VmReDriveStep runs a single LOAD_IDX/MEMBER on a
		 * two-slot stack with a zeroed VmExecState, so it has no entry frame and no
		 * landing pad of its own. It can never be the exec that owns the catching
		 * try, so propagate (the re-drive's caller turns that into PH7_EXCEPTION at
		 * the OP_CALL site). Without the guard VmSkipExceptionFrames dereferences
		 * NULL and the process dies. */
		return FALSE;
	}
	/* Resume here only when THIS exec is the one that owns the catching try: same
	 * body frame AND same bytecode array. The bytecode-array check is essential
	 * because a catch/finally mini-program runs in its enclosing body's frame (no
	 * new frame), so the body-frame test alone cannot tell a mini-program apart from
	 * the body that shares it — and the recorded landing pad indexes only the array
	 * the try was compiled into. A mismatch on either means the exception was caught
	 * in a different exec, so we propagate (return/goto Exception) and let the owning
	 * exec's resume site match and land. */
	if( VmSkipExceptionFrames(pEntryFrame) != pVm->pResumeFrame
	 || (void *)aInstr != pVm->pResumeInstr
	 || pVm->iResumePc == 0 ){
		/* iResumePc is a try's post-construct landing pad (OP_LOAD_EXCEPTION's iP2),
		 * always >= 1 in practice; the ==0 guard keeps a malformed record from
		 * underflowing `*pResumePc = iResumePc - 1` to -1 (which the dispatcher's pc++
		 * would turn into a re-run from index 0) and from making the pop loop below
		 * never match a real frame. */
		return FALSE;
	}
	/* The catch may have run at an OUTER try, several call-levels above the throw.
	 * VmThrowException runs the catch in place and then leaves pVm->pFrame at the
	 * THROW SITE (its pThrowSite restore), so between here and the catching try's
	 * landing pad the chain can hold: the intermediate try's own VM_FRAME_EXCEPTION
	 * frames (each normally torn down by its OWN OP_POP_EXCEPTION, which we are about
	 * to skip), AND — when the throw was raised in a DEEPER call than the one that
	 * declared the catching try — the dead body frames of those abandoned callees
	 * (the exception unwound past them, but the in-place-catch resume short-circuits
	 * the per-record VmCallFinish that would otherwise have popped them). Pop them ALL
	 * so exactly one frame (the catching try's exception frame) is left for the
	 * OP_POP_EXCEPTION we land on; without this the skipped inner tries and the
	 * dangling callee frames leak, and — worse — the landing code runs with pVm->pFrame
	 * pointing at a dead callee, so its locals resolve against the wrong scope (a live
	 * caller variable reads as an uninitialised fresh one). Their handlers/finally
	 * already ran in place during VmThrowException. The loop stops on either term, both
	 * load-bearing: the catching try's exception frame is reached (its iExceptionJump ==
	 * the recorded landing); or this exec's entry is reached (structural floor). Landing
	 * pads are unique per try within one bytecode array, and the function guard above
	 * pins (frame,array) to this exec, so the iExceptionJump match cannot stop at the
	 * wrong try. OP_POP_EXCEPTION's frame-leave is guarded on VM_FRAME_EXCEPTION, so
	 * leaving the catching exception frame here (rather than the body) lands cleanly.
	 *
	 * The record is CONSUMED FIRST — snapshotted whole and cleared — because the pop
	 * loop below runs USER CODE: leaving a frame releases its locals, and a local's
	 * last reference dying runs that object's __destruct(). A destructor allocates,
	 * calls, and may throw; a throw re-enters VmThrowException, whose first act is to
	 * invalidate the in-flight resume record. Reading pVm->iResumePc AFTER the loop
	 * therefore read a ZERO the destructor had left behind, and `iResumePc - 1` handed
	 * the dispatcher -1, which its pc++ turned into a re-run of the whole body from
	 * index 0: monolog's suite restarted its top-level script forever. The loop's own
	 * landing-pad test has to read the snapshot for the same reason. */
	{
		VmResumeTarget sTarget;
		VmSaveResumeTarget(&(*pVm),&sTarget);
		VmClearResumeTarget(&(*pVm)); /* one-shot consume: the whole record, before any teardown */
		while( pVm->pFrame != pEntryFrame
		    && !((pVm->pFrame->iFlags & VM_FRAME_EXCEPTION)
		         && pVm->pFrame->iExceptionJump == sTarget.iPc) ){
			VmLeaveFrame(&(*pVm));
		}
		*pResumePc = (sxi32)sTarget.iPc - 1;
		/* The drain that follows reads the base from here: the record it was in has
		 * just been cleared, and a cleared depth is 0 -- one slot ABOVE an empty
		 * stack's -1, so every caught throw left the bottom operand standing (an
		 * object there lived on past its catch and, in the main script, never
		 * destructed). */
		pVm->iResumeDrainDepth = sTarget.iStackDepth;
	}
	/* Landing at the catch pad consumes any C-boundary parked copy of the same
	 * in-flight throw (VmBoundaryPark): the status is routed now, so the fetch-
	 * point router must not re-fire it after this resume. */
	pVm->nBoundaryRc = 0;
	return TRUE;
}
/*
 * Drain pending finally blocks for the try/catch contexts pushed during the
 * current VmByteCodeExec invocation (those above nExceptionBase). Invoked when
 * control leaves a function/try via 'return' (OP_DONE) or via a 'return' issued
 * inside a catch/finally (the OP_THROW / OP_POP_EXCEPTION consumers, and a
 * nested try/finally inside a catch body). Each finally runs with
 * bReturnPropagates=TRUE so a 'return' inside it overrides the pending value on
 * its body frame's sRet slot. Returns SXERR_ABORT if a finally aborted, PH7_EXCEPTION if a
 * finally threw an exception that escaped it (the caller must then unwind as an
 * exception rather than return its pending value — PHP: a throwing finally
 * discards the in-flight return), SXRET_OK otherwise.
 */
/*
 * BYTECODE stage 2b — per-activation try state.
 *
 * A lexical try compiles to ONE ph7_exception (pInstr->p3). Pushing that
 * object itself onto pVm->aException meant every recursive activation of the
 * same try shared one pFrame/iFinallyDone/iInCatch/pInflight — unwinding a
 * deep throw then ran every level's catch/finally against the deepest frame
 * (silent wrong answers; see the try_unwind_recursive_frames
 * twins). OP_LOAD_EXCEPTION now pushes a pool-allocated ACTIVATION: a shallow
 * copy of the compiled object (sEntry/sFinally share the read-only compiled
 * containers) with fresh mutable state and pCompiled pointing at the origin.
 * Opcodes that only know the compiled p3 find their live activation with
 * VmExcLive. Activations are freed at the sites that discard an entry for
 * good: OP_POP_EXCEPTION, VmDrainFinally, VmThrowException's discard paths,
 * VmThrowInline's non-repush paths, VmReleaseExecCtx (parked handlers of an
 * abandoned coroutine) and VM reset. This also retires TICKET 1433-60's
 * "never free" constraint: a `goto` re-entering the try simply mints a fresh
 * activation.
 */
PH7_PRIVATE ph7_exception * VmExcActivate(ph7_vm *pVm,ph7_exception *pCompiled)
{
	ph7_exception *pClone = (ph7_exception *)SyMemBackendPoolAlloc(&pVm->sAllocator,sizeof(ph7_exception));
	if( pClone == 0 ){
		return 0;
	}
	*pClone = *pCompiled;
	pClone->pCompiled = pCompiled;
	pClone->iFinallyDone = 0;
	pClone->iInCatch = 0;
	pClone->pInflight = 0;
	pClone->pFrame = 0;
	return pClone;
}
PH7_PRIVATE void VmExcRelease(ph7_vm *pVm,ph7_exception *pExc)
{
	if( pExc && pExc->pCompiled ){
		/* Only activations are freed; the compiled object is compiler-owned.
		 * An unconsumed pInflight (VmThrowInline's iRef++ hold that OP_CATCH
		 * never ran to release — abort/reset between the pc-redirect and the
		 * catch) is dropped here so the exception instance cannot leak. */
		if( pExc->pInflight ){
			PH7_ClassInstanceUnref(pExc->pInflight);
			pExc->pInflight = 0;
		}
		SyMemBackendPoolFree(&pVm->sAllocator,pExc);
	}
}
/*
 * TRUE when the aException entry pExc is (an activation of) the compiled try
 * pCompiled. One home for the identity rule (VmExcLive, OP_POP_EXCEPTION).
 */
PH7_PRIVATE int VmExcMatches(ph7_exception *pExc,ph7_exception *pCompiled)
{
	return pExc == pCompiled || pExc->pCompiled == pCompiled;
}
/*
 * Free every activation held in an exception-entry container (leftovers at VM
 * reset, a discarded hide/restore set, an abandoned coroutine's parked
 * handlers). The set itself is reset by the caller.
 */
PH7_PRIVATE void VmExcReleaseAll(ph7_vm *pVm,SySet *pSet)
{
	sxu32 n = SySetUsed(pSet);
	if( n > 0 ){
		ph7_exception **ap = (ph7_exception **)SySetBasePtr(pSet);
		sxu32 i;
		for( i = 0; i < n; i++ ){
			VmExcRelease(pVm,ap[i]);
		}
	}
}
/*
 * Drain the topmost nCross try activations — the ones a jump is leaving without
 * reaching their OP_POP_EXCEPTION, so nothing else would run their finally. nFloor is
 * the running execution's exception base: never drain below it, or a jump would tear
 * down a try belonging to the caller.
 */
PH7_PRIVATE sxi32 VmDrainCrossedTrys(ph7_vm *pVm,sxu32 nCross,sxu32 nFloor)
{
	sxu32 nUsed = SySetUsed(&pVm->aException);
	sxu32 nBase = nUsed > nCross ? nUsed - nCross : 0;
	if( nBase < nFloor ){
		nBase = nFloor;
	}
	return VmDrainFinally(&(*pVm),nBase);
}
/*
 * The live activation of a lexical try: the topmost aException entry cloned
 * from pCompiled. Used by the inline opcodes (OP_CATCH) whose instruction
 * only carries the compiled pointer.
 */
PH7_PRIVATE ph7_exception * VmExcLive(ph7_vm *pVm,ph7_exception *pCompiled)
{
	ph7_exception **ap = (ph7_exception **)SySetBasePtr(&pVm->aException);
	sxu32 n = SySetUsed(&pVm->aException);
	while( n > 0 ){
		n--;
		if( VmExcMatches(ap[n],pCompiled) ){
			return ap[n];
		}
	}
	return 0;
}
static sxi32 VmDrainInlineFinally(ph7_vm *pVm,ph7_exception *pExc)
{
	VmFinallyAction sAct;
	sxu32 nAct = SySetUsed(&pVm->aFinallyAction);
	sxu32 nInstr = pExc->iEndCatchPc > pExc->iFinallyPc ? pExc->iEndCatchPc - pExc->iFinallyPc : 1;
	ph7_value *pStack;
	sxu32 nCap;
	sxi32 rc;
	pExc->iFinallyDone = 1;
	SyZero(&sAct,sizeof(sAct));
	sAct.eKind = PH7_FA_DRAIN;
	PH7_MemObjInit(pVm,&sAct.sRet);
	if( SySetPut(&pVm->aFinallyAction,(const void *)&sAct) != SXRET_OK ){
		return SXERR_MEM;
	}
	pStack = VmNewOperandStack(&(*pVm),nInstr);
	if( pStack == 0 ){
		SySetTruncate(&pVm->aFinallyAction,nAct);
		return SXERR_MEM;
	}
	nCap = nInstr + VM_STACK_GUARD;
	/* bReturnPropagates: a `return` written in the finally parks on the body
	 * frame, exactly as one in a detached finally does */
	rc = VmByteCodeExec(&(*pVm),(VmInstr *)pExc->pOwnerInstr,pStack,-1,0,0,FALSE,
		pExc->iFinallyPc,0,TRUE,0,&pStack,&nCap,nCap);
	SyMemBackendFree(&pVm->sAllocator,pStack);
	if( SySetUsed(&pVm->aFinallyAction) > nAct ){
		/* ...ended some other way (a throw): the DRAIN record is still ours */
		VmFinallyAction *aA = (VmFinallyAction *)SySetBasePtr(&pVm->aFinallyAction);
		sxu32 i;
		for( i = nAct ; i < SySetUsed(&pVm->aFinallyAction) ; ++i ){
			if( aA[i].pExc ){
				PH7_ClassInstanceUnref(aA[i].pExc);
			}
			PH7_MemObjRelease(&aA[i].sRet);
		}
		SySetTruncate(&pVm->aFinallyAction,nAct);
	}
	return rc;
}
PH7_PRIVATE sxi32 VmDrainFinally(ph7_vm *pVm, sxu32 nExceptionBase)
{
	sxu32 nUsed;
	sxi32 rcOut = SXRET_OK;
	while( (nUsed = SySetUsed(&pVm->aException)) > nExceptionBase ){
		ph7_exception **apExc = (ph7_exception **)SySetBasePtr(&pVm->aException);
		ph7_exception *pExc = apExc[nUsed - 1];
		(void)SySetPop(&pVm->aException);
		pExc->pFrame = 0;
		if( pExc->iInlined && pExc->iHasFinally && !pExc->iFinallyDone && pExc->pOwnerInstr ){
			/* An INLINE try -- a plain function's, compiled that way because a goto
			 * may land in one of its catch bodies -- left by a `return` (OP_DONE
			 * drains here, after the type check and the by-reference binding). Its
			 * finally is no mini-program: run the owning bytecode from the finally's
			 * first instruction to its OP_END_FINALLY, which a DRAIN action ends.
			 * The try's transparent frame stays for OP_END_FINALLY to leave. */
			sxi32 rcF;
			rcF = VmDrainInlineFinally(&(*pVm),pExc);
			VmExcRelease(&(*pVm),pExc);
			if( rcF == SXERR_ABORT || rcF == PH7_ABORT ){
				return SXERR_ABORT;
			}
			if( rcF == PH7_EXCEPTION ){
				rcOut = PH7_EXCEPTION;
			}
			continue;
		}
		/* Leave the try's exception frame — but only a genuine one. For a RESUMED
		 * generator/fiber body the handler was restored from the parked ctx and its
		 * exception frame was discarded at suspend, so pVm->pFrame is the coroutine
		 * body itself; popping it would free the entry frame OP_DONE still reads
		 * (same guard as OP_POP_EXCEPTION's). */
		if( pVm->pFrame->iFlags & VM_FRAME_EXCEPTION ){
			VmLeaveFrame(&(*pVm));
		}
		if( pExc->iHasFinally && !pExc->iFinallyDone ){
			sxi32 rcF;
			pExc->iFinallyDone = 1;
			rcF = VmLocalExec(&(*pVm),&pExc->sFinally,0,TRUE);
			VmExcRelease(&(*pVm),pExc); /* nothing re-references a popped activation */
			if( rcF == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			if( rcF == PH7_EXCEPTION ){
				/* The finally threw past itself (its catch, if any, ran in place).
				 * Remember it so the caller unwinds as an exception; keep draining
				 * the remaining outer finallys so the frame stack stays balanced. */
				rcOut = PH7_EXCEPTION;
			}
		}else{
			VmExcRelease(&(*pVm),pExc);
		}
	}
	return rcOut;
}
/*
 * Drop a body frame's pending catch/finally ACTION — the `return` parked on sRet and
 * the `break`/`continue` parked by OP_CATCH_JMP. Both mean "when this try's landing
 * pad is reached, do X instead of falling through", and every path that abandons the
 * frame or lets an exception supersede it has to drop both. Safe on a frame with
 * nothing pending (the slot is then an empty MEMOBJ_NULL value, release is a no-op).
 */
PH7_PRIVATE void VmClearFramePending(VmFrame *pFrame)
{
	pFrame->bHasRet = 0;
	PH7_MemObjRelease(&pFrame->sRet);
	pFrame->nCatchJmpPc = 0;
}
/*
 * Materialize a `return` issued inside a catch/finally mini-program: copy the
 * value deferred on the enclosing body frame (the body under pEntryFrame) into the
 * function's result, clear the per-frame slot, and tear down any try frames left
 * open above pEntryFrame whose OP_POP_EXCEPTION the return bypassed (bounded by
 * pEntryFrame so a tangled exception-in-finally chain can't over-leave). Only the
 * real function body (bReturnPropagates=FALSE) calls this; a nested mini-program
 * leaves the slot set so it materializes at its own enclosing body.
 */
PH7_PRIVATE void VmMaterializeCatchReturn(ph7_vm *pVm, ph7_value *pResult, VmFrame *pEntryFrame)
{
	/* The value is parked on the BODY frame. An exec entered under an open try --
	 * an eval() or an include written inside one -- has that try's transparent
	 * frame as its entry, and the try is still the caller's: read and clear the
	 * body's slot, leave frames only down to the entry. */
	VmFrame *pBody = VmSkipExceptionFrames(pEntryFrame);
	if( pResult ){
		PH7_MemObjStore(&pBody->sRet,pResult);
	}
	VmClearFramePending(pBody);
	while( pVm->pFrame && pVm->pFrame != pEntryFrame ){
		VmLeaveFrame(&(*pVm));
	}
}
/*
 * Compare two functions signature and return the comparison result.
 */
static int VmOverloadCompare(SyString *pFirst,SyString *pSecond)
{
	const char *zSend = &pSecond->zString[pSecond->nByte];
	const char *zFend = &pFirst->zString[pFirst->nByte];
	const char *zSin = pSecond->zString;
	const char *zFin = pFirst->zString;
	const char *zPtr = zFin;
	for(;;){
		if( zFin >= zFend || zSin >= zSend ){
			break;
		}
		if( zFin[0] != zSin[0] ){
			/* mismatch */
			break;
		}
		zFin++;
		zSin++;
	}
	return (int)(zFin-zPtr);
}
/*
 * Select the appropriate VM function for the current call context.
 * This is the implementation of the powerful 'function overloading' feature
 * introduced by the version 2 of the PH7 engine.
 * Refer to the official documentation for more information.
 */
PH7_PRIVATE ph7_vm_func * VmOverload(
	ph7_vm *pVm,         /* Target VM */
	ph7_vm_func *pList,  /* Linked list of candidates for overloading */
	ph7_value *aArg,     /* Array of passed arguments */
	int nArg             /* Total number of passed arguments  */
	)
{
	int iTarget,i,j,iCur,iMax;
	ph7_vm_func *apSet[10];   /* Maximum number of candidates */
	ph7_vm_func *pLink;
	SyString sArgSig;
	SyBlob sSig;

	pLink = pList;
	i = 0;
	/* Put functions expecting the same number of passed arguments */
	while( i < (int)SX_ARRAYSIZE(apSet) ){
		if( pLink == 0 ){
			break;
		}
		if( (int)SySetUsed(&pLink->aArgs) == nArg ){
			/* Candidate for overloading */
			apSet[i++] = pLink;
		}
		/* Point to the next entry */
		pLink = pLink->pNextName;
	}
	if( i < 1 ){
		/* No candidates,return the head of the list */
		return pList;
	}
	if( nArg < 1 || i < 2 ){
		/* Return the only candidate */
		return apSet[0];
	}
	/* Calculate function signature */
	SyBlobInit(&sSig,&pVm->sAllocator);
	for( j = 0 ; j < nArg ; j++ ){
		int c = 'n'; /* null */
		if( aArg[j].iFlags & MEMOBJ_HASHMAP ){
			/* Hashmap */
			c = 'h';
		}else if( aArg[j].iFlags & MEMOBJ_BOOL ){
			/* bool */
			c = 'b';
		}else if( aArg[j].iFlags & MEMOBJ_INT ){
			/* int */
			c = 'i';
		}else if( aArg[j].iFlags & MEMOBJ_STRING ){
			/* String */
			c = 's';
		}else if( aArg[j].iFlags & MEMOBJ_REAL ){
			/* Float */
			c = 'f';
		}else if( aArg[j].iFlags & MEMOBJ_OBJ ){
			/* Class instance — prefix with 'o' to match formal object/class signatures */
			int marker = 'o';
			ph7_class *pClass = ((ph7_class_instance *)aArg[j].x.pOther)->pClass;
			SyString *pName = &pClass->sName;
			SyBlobAppend(&sSig,(const void *)&marker,sizeof(char));
			SyBlobAppend(&sSig,(const void *)pName->zString,pName->nByte);
			c = -1;
		}
		if( c > 0 ){
			SyBlobAppend(&sSig,(const void *)&c,sizeof(char));
		}
	}
	SyStringInitFromBuf(&sArgSig,SyBlobData(&sSig),SyBlobLength(&sSig));
	iTarget = 0;
	iMax = -1;
	/* Select the appropriate function */
	for( j = 0 ; j < i ; j++ ){
		/* Compare the two signatures */
		iCur = VmOverloadCompare(&sArgSig,&apSet[j]->sSignature);
		if( iCur > iMax ){
			iMax = iCur;
			iTarget = j;
		}
	}
	SyBlobRelease(&sSig);
	/* Appropriate function for the current call context */
	return apSet[iTarget];
}
/* Forward declaration */
/* VmLocalExec and VmErrorFormat forward declarations removed - now PH7_PRIVATE in ph7int.h */
/*
 * Evaluate a constant/default initializer bytecode into a pool memory-object slot.
 *
 * VmLocalExec writes its result through the caller's pResult pointer at
 * end-of-exec. When the pool was one doubling buffer, an initializer that
 * allocated pool memobjs — a large array literal reserves one per element —
 * reallocated and FREED that buffer, so a pResult pointing into it dangled and
 * the final store was a heap use-after-free (confirmed via ASan on a >=~227
 * element class-const array; it is what blocked Composer's autoload class-map).
 * The answer was to evaluate into a stable local and store into the slot
 * re-fetched by its index, which is what this does. Redundant since P1 -- the
 * pool's segments are fixed, so a slot's address never moves. Left for the
 * harvest sweep; the history above is why it was ever needed.
 *
 * On return *ppMemObj points at the valid post-eval slot. PH7_MemObjStore
 * preserves the destination slot's nIdx (excluded from its memcpy), so the slot
 * identity is kept. Mirrors the enum-case backing path.
 */
PH7_PRIVATE sxi32 VmLocalExecIntoObj(ph7_vm *pVm,SySet *pByteCode,ph7_value **ppMemObj,int bReturnPropagates)
{
	ph7_value sVal;
	sxu32 nIdx = (*ppMemObj)->nIdx;
	sxi32 rc;
	PH7_MemObjInit(&(*pVm),&sVal);
	rc = VmLocalExec(&(*pVm),pByteCode,&sVal,bReturnPropagates);
	/* Re-fetch by the reserved index (redundant since P1: see above). */
	*ppMemObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nIdx);
	if( *ppMemObj ){
		PH7_MemObjStore(&sVal,*ppMemObj);
	}
	PH7_MemObjRelease(&sVal);
	return rc;
}
/*
 * The two halves of the THROW MUTING both callers below share. Hiding the live
 * try activations is what makes a swallowed throw local: a callee's OWN tries
 * push onto the emptied set and still catch normally, while nothing OUTSIDE the
 * muted region can see the throw — which matters because PHL dispatches a throw
 * raised under a C call site INLINE, running an enclosing user catch before the
 * C caller ever regains control.
 */
typedef struct VmMuteState {
	ph7_exception **apSaved;   /* try activations hidden for the duration */
	sxu32 nSaved;
	sxi32 iSaveStatus;
	sxi32 iSaveBoundary;
	VmResumeTarget sSaveResume;
	ph7_class_attr *pSaveCycleAttr;
	ph7_class *pSaveCycleClass;
} VmMuteState;
static void VmMuteEnter(ph7_vm *pVm,VmMuteState *pSave)
{
	pSave->apSaved = 0;
	pSave->nSaved = SySetUsed(&pVm->aException);
	pSave->iSaveStatus = pVm->iExitStatus;
	pSave->iSaveBoundary = pVm->nBoundaryRc;
	VmSaveResumeTarget(&(*pVm),&pSave->sSaveResume);
	pSave->pSaveCycleAttr = pVm->pConstCycleAttr;
	pSave->pSaveCycleClass = pVm->pConstCycleClass;
	if( pSave->nSaved > 0 ){
		pSave->apSaved = (ph7_exception **)SyMemBackendAlloc(&pVm->sAllocator,
			pSave->nSaved * sizeof(ph7_exception *));
		if( pSave->apSaved ){
			SyMemcpy(SySetBasePtr(&pVm->aException),pSave->apSaved,
				pSave->nSaved * sizeof(ph7_exception *));
			SySetReset(&pVm->aException);
		}
	}
	pVm->nMuteThrow++;
}
/*
 * Undo everything a swallowed throw stamped: the frame flag an enclosing
 * execution would read as "an unwind is in progress", the uncaught exit status,
 * the C-boundary park and any recorded in-place-catch resume target. Returns
 * TRUE when a throw was actually swallowed.
 */
static int VmMuteLeave(ph7_vm *pVm,VmMuteState *pSave,sxi32 rc)
{
	VmFrame *pFrame;
	pVm->nMuteThrow--;
	/* Nothing may be left on the hidden stack (the muted region has no try of its
	 * own that survives it), but a muted throw unwinding out of one would leave an
	 * activation behind: release whatever is there whether or not anything was
	 * hidden. */
	VmExcReleaseAll(&(*pVm),&pVm->aException);
	SySetReset(&pVm->aException);
	if( pSave->apSaved ){
		sxu32 k;
		for( k = 0 ; k < pSave->nSaved ; ++k ){
			SySetPut(&pVm->aException,(const void *)&pSave->apSaved[k]);
		}
		SyMemBackendFree(&pVm->sAllocator,pSave->apSaved);
		pSave->apSaved = 0;
	}
	if( rc != PH7_EXCEPTION && rc != PH7_ABORT ){
		return FALSE;
	}
	pFrame = pVm->pFrame;
	if( pFrame ){
		pFrame = VmSkipExceptionFrames(pFrame);
		pFrame->iFlags &= ~VM_FRAME_THROW;
	}
	pVm->iExitStatus = pSave->iSaveStatus;
	pVm->nBoundaryRc = pSave->iSaveBoundary;
	VmRestoreResumeTarget(&(*pVm),&pSave->sSaveResume);
	pVm->pConstCycleAttr = pSave->pSaveCycleAttr;
	pVm->pConstCycleClass = pSave->pSaveCycleClass;
	return TRUE;
}
/*
 * Call a class method from C and SWALLOW any throw it raises — php's
 * zend_clear_exception() at a C call site, which nothing else here can spell.
 * *pbThrew (optional) reports whether one was swallowed; the return status is
 * SXRET_OK either way, because to the caller a swallowed throw is not a failure.
 *
 * RecursiveIteratorIterator's RIT_CATCH_GET_CHILD is the first user: php clears
 * the exception a hasChildren()/getChildren() raised and carries the traversal
 * on to the next element. Reach for this ONLY where php itself clears — a
 * swallowed throw is invisible, and every other C call site wants the status.
 */
PH7_PRIVATE sxi32 PH7_VmCallMethodSwallow(
	ph7_vm *pVm,                 /* Target VM */
	ph7_class_instance *pThis,   /* Receiver */
	ph7_class_method *pMethod,   /* Method to run */
	ph7_value *pResult,          /* OUT: return value, or 0 */
	int nArg,                    /* Argument count */
	ph7_value **apArg,           /* Arguments */
	int *pbThrew                 /* OUT: TRUE if a throw was swallowed, or 0 */
	)
{
	VmMuteState sSave;
	sxi32 rc;
	VmMuteEnter(&(*pVm),&sSave);
	rc = PH7_VmCallClassMethod(&(*pVm),pThis,pMethod,pResult,nArg,apArg);
	if( VmMuteLeave(&(*pVm),&sSave,rc) ){
		if( pbThrew ){
			*pbThrew = TRUE;
		}
		return SXRET_OK;
	}
	if( pbThrew ){
		*pbThrew = FALSE;
	}
	return rc;
}
/*
 * Evaluate an initializer with the engine's THROW machinery muted: the live
 * try activations are hidden for the duration (so no user catch runs IN PLACE),
 * no exception handler is invoked, no uncaught report is printed, and the exit
 * status, the C-boundary park and any recorded in-place-catch resume are
 * restored on the way out. A throw comes back only as the returned status.
 *
 * This is what lets a class STATIC property's default be evaluated EAGERLY at
 * mount while php evaluates it LAZILY: php has not reached the initializer at
 * declaration time, so a throw there is not the declaration's business. Muted,
 * the failed attempt leaves NO trace — the attribute is flagged
 * PH7_CLASS_ATTR_STATIC_DEFER and the initializer re-runs, unmuted, at the
 * first static-table materialization (PH7_VmMaterializeClassStatics), which is
 * where php raises it. Without the muting the throw would be dispatched here:
 * a `try { include "decl.php"; } catch` ran its catch at the DECLARATION and
 * then carried on into the include, and a top-level declaration merely stamped
 * exit status 255 with no diagnostic at all (mount runs before bErrReport).
 */
static sxi32 VmEvalDefaultMuted(ph7_vm *pVm,SySet *pByteCode,ph7_value **ppMemObj)
{
	VmMuteState sSave;
	sxi32 rc;
	sxu32 nDiag;
	VmMuteEnter(&(*pVm),&sSave);
	/* ...and its diagnostics too: a deprecated constant the initializer reads
	 * warns where php evaluates it -- at the first use, with the class's other
	 * initializers -- so one said here (at mount, often before error reporting
	 * is even on, where it was simply lost) defers the initializer like a throw */
	pVm->nSpeculative++;
	nDiag = pVm->nSpecDiag;
	rc = VmLocalExecIntoObj(&(*pVm),pByteCode,ppMemObj,FALSE);
	pVm->nSpeculative--;
	if( rc == SXRET_OK && pVm->nSpecDiag != nDiag ){
		rc = PH7_EXCEPTION;
	}
	if( rc == SXRET_OK && pVm->pConstCycleAttr != sSave.pSaveCycleAttr ){
		/* The initializer named a SELF-REFERENCING constant. That does not throw
		 * where it is found — the innermost evaluation only records it for an
		 * outer level to raise — but the value is unusable and php raises at the
		 * access, so report it as a throw: the caller defers, and the re-run
		 * records the cycle again and raises it there. */
		rc = PH7_EXCEPTION;
	}
	/* VmMuteLeave rolls the attempt back whole — including pConstCycleAttr, which
	 * a self-referencing constant reached by the abandoned initializer only
	 * RECORDS for an outer level to raise. Left standing it would be raised,
	 * unmuted, by the next attribute whose default happens to succeed — at the
	 * declaration site, and blamed on the wrong member. The deferred re-run
	 * detects the cycle again. */
	VmMuteLeave(&(*pVm),&sSave,rc);
	return rc;
}
/*
 * Run a compiled constant expression only to LOOK at the value it produces, and
 * report whether php's own compiler would have FOLDED it.
 *
 * php folds a parameter default at compile time and keeps the folded zval; what
 * it cannot reduce stays an AST and prints as `<expression>` in the declaration
 * php renders for an incompatible-override fatal (see PH7_ClassRenderDecl).
 * "Cannot reduce" is not a syntactic property -- `2 * 1024` folds and `1 / 0`
 * does not -- so the question is asked by RUNNING the program and watching for
 * anything php's folder would have refused on.
 *
 * The window is doubly sealed, because this runs at CLASS-LINK time: a program
 * php has not reached, in the middle of compiling one it has. VmMuteEnter hides
 * the live try activations and swallows a throw (`1/0`, `"a"+1`), and
 * nSpeculative drops every diagnostic without running a user error handler or
 * touching error_get_last() (`[1,2][5]`). Either one having happened is exactly
 * php's "did not fold".
 *
 * Returns TRUE with *pOut holding the value, or FALSE (caller prints
 * `<expression>`). The caller must have SCREENED the program first: only a run
 * built from literal loads and pure value operators belongs here -- a constant
 * NAME, a class constant and a `new` are all things php keeps unfolded and this
 * would happily evaluate (or construct).
 */
PH7_PRIVATE int PH7_VmEvalConstExpr(ph7_vm *pVm,SySet *pByteCode,ph7_value *pOut)
{
	VmMuteState sSave;
	sxu32 nDiag;
	sxi32 rc;
	int bFolded;
	int bFramePushed = 0;
	if( pVm->pFrame == 0 ){
		/* CLASS-LINK time: the script has not started, so there is no frame at all --
		 * and the reference table, the array builder and the throw path all read one.
		 * Stand a global-shaped frame up for the duration (pParent == 0, so its
		 * teardown is the global frame's: nothing of the caller's is torn down with
		 * it). Without this an array default segfaulted the compiler. */
		if( VmEnterFrame(&(*pVm),0,0,0) != SXRET_OK ){
			return 0;
		}
		bFramePushed = 1;
	}
	VmMuteEnter(&(*pVm),&sSave);
	pVm->nSpeculative++;
	nDiag = pVm->nSpecDiag;
	rc = VmLocalExec(&(*pVm),pByteCode,pOut,FALSE);
	pVm->nSpeculative--;
	bFolded = ( rc == SXRET_OK && pVm->nSpecDiag == nDiag );
	if( VmMuteLeave(&(*pVm),&sSave,rc) ){
		bFolded = 0; /* a throw was swallowed */
	}
	if( bFramePushed ){
		VmLeaveFrame(&(*pVm));
	}
	return bFolded;
}
/*
 * Mount a compiled class into the freshly created vitual machine so that
 * it can be instanciated from the executed PHP script.
 */
/*
 * Reserve and initialize the static/constant attribute slots of a class.
 * This is the per-execution part of mounting a class: every static/const
 * attribute gets a fresh memory object, its default initializer is run, the
 * slot is pinned in the reference table (VM_REF_IDX_KEEP) and typed static
 * properties register their enforcement slot. It is factored out of
 * VmMountUserClass() so that ph7_vm_reset() can rebuild these slots on a VM
 * reuse without re-installing the (compile-time) methods.
 */
/*
 * Does a constant initializer need the running engine -- a class member fetch, an
 * object, a closure, a call -- rather than what php's compiler folds?
 */
static int VmConstInitIsDeferred(SySet *pByteCode)
{
	VmInstr *aI = (VmInstr *)SySetBasePtr(pByteCode);
	sxu32 n;
	for( n = 0 ; n < SySetUsed(pByteCode) ; n++ ){
		switch( aI[n].iOp ){
		case PH7_OP_MEMBER:
		case PH7_OP_NEW:
		case PH7_OP_LOAD_CLOSURE:
		case PH7_OP_LOAD_FCC:
		case PH7_OP_CALL:
			return 1;
		default:
			break;
		}
	}
	return 0;
}
static sxi32 VmMountUserClassAttrs(
	ph7_vm *pVm,      /* Target VM */
	ph7_class *pClass /* Class whose static/const attributes are mounted */
	)
{
	ph7_class_attr *pAttr;
	SyHashEntry *pEntry;
	/* Static properties live in hAttr, constants (incl. enum cases) in hConst —
	 * separate php member namespaces. Both need their slots reserved, so mount
	 * over both tables. */
	SyHash *apMount[2];
	int iMount;
	apMount[0] = &pClass->hAttr;
	apMount[1] = &pClass->hConst;
	for( iMount = 0 ; iMount < 2 ; iMount++ ){
	/* Reset the loop cursor */
	SyHashResetLoopCursor(apMount[iMount]);
	/* Process only static and constant attribute */
	while( (pEntry = SyHashGetNextEntry(apMount[iMount])) != 0 ){
		/* Extract the current attribute */
		pAttr = (ph7_class_attr *)pEntry->pUserData;
		if( (pAttr->iFlags & PH7_CLASS_ATTR_CONSTANT)
		 && ((pAttr->iFlags & PH7_CLASS_ATTR_TYPED) == 0
			|| (pAttr->iFlags & PH7_CLASS_ATTR_ENUMCASE) != 0) ){
			/* Untyped class constants and enum cases are evaluated LAZILY, on
			 * first access (VmClassConstEvalOnDemand / VmEnumMaterializeCase),
			 * matching php. Eager evaluation here ran BEFORE execution for
			 * top-level classes (PH7_VmMakeReady), so an initializer error
			 * (self-reference, enum backing mismatch) could never reach a
			 * user catch, and initializers referencing constants of a class
			 * mounted later in hash order silently read NULL. TYPED constants
			 * stay eager: php validates them at DECLARATION time ("Cannot use
			 * %s as value for class constant" fatal without any access). */
			continue;
		}
		if( (pAttr->iFlags & (PH7_CLASS_ATTR_CONSTANT|PH7_CLASS_ATTR_TYPED))
				== (PH7_CLASS_ATTR_CONSTANT|PH7_CLASS_ATTR_TYPED)
		 && VmConstInitIsDeferred(&pAttr->aByteCode) ){
			/* ...but only one php could fold while compiling: a typed constant
			 * whose value reads another class's member (`const E X = E::A`) or
			 * builds an object is php's AST, evaluated -- and type-checked -- on
			 * first access like any other. Evaluating it here built an enum case
			 * or a closure before the script ran, taking an object handle the
			 * script's first object should have had. */
			continue;
		}
		if( (pAttr->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT|PH7_CLASS_ATTR_TYPED))
				== PH7_CLASS_ATTR_TYPED
		 && pAttr->pNativeValue == 0 && SySetUsed(&pAttr->aByteCode) > 0 ){
			/* A typed INSTANCE default: php holds it to its type when the class
			 * first resolves, so the class owes PH7_VmMaterializeClassStatics a
			 * pass even with a whole static table. */
			pClass->iFlags |= PH7_CLASS_STATIC_DEFER;
			continue;
		}
		if( pAttr->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT) ){
			ph7_value *pMemObj;
			if( pAttr->nIdx != SXU32_HIGH ){
				/* Already materialized (an attr shared with an earlier-mounted
				 * class). PH7_VmReset invalidates every nIdx before its
				 * re-mount pass, so VM reuse still re-evaluates. Propagate a
				 * pending static-default failure — a deferred EVALUATION or a
				 * failed TYPE check — to THIS class too, so a subclass's static
				 * access / instantiation throws like php's. */
				if( (pAttr->iFlags & PH7_CLASS_ATTR_CONSTANT) == 0 ){
					if( pAttr->iFlags & PH7_CLASS_ATTR_STATIC_DEFER ){
						/* Its default threw at the other class's mount and is
						 * pending re-evaluation (php: the shared slot belongs to
						 * both static tables). */
						pClass->iFlags |= PH7_CLASS_STATIC_DEFER;
					}else if( pAttr->iFlags & PH7_CLASS_ATTR_TYPED ){
						SyHashEntry *pSlotD = SyHashGet(&pVm->hTypedSlot,
							(const void *)&pAttr->nIdx,sizeof(sxu32));
						if( pSlotD && (((VmClassAttr *)pSlotD->pUserData)->iState & VM_CLASS_ATTR_TYPE_DEFER) ){
							pClass->iFlags |= PH7_CLASS_STATIC_DEFER;
						}
					}
				}
				continue;
			}
			/* Reserve a memory object for this constant/static attribute */
			pMemObj = PH7_ReserveMemObj(&(*pVm));
			if( pMemObj == 0 ){
				VmErrorFormat(&(*pVm),PH7_CTX_ERR,
					"Cannot reserve a memory object for class attribute '%z->%z' due to a memory failure",
					&pClass->sDisp,&pAttr->sName
					);
				return SXERR_MEM;
			}
			if( pAttr->pNativeValue ){
				/* A native class's literal initializer: no expression to run. */
				PH7_NativeLiteralValue(&(*pVm),pAttr->pNativeValue,pMemObj);
			}else if( SySetUsed(&pAttr->aByteCode) > 0 ){
				/* Initialize attribute default value (any complex expression).
				 * pConstEvalClass lets self::/parent:: in the initializer
				 * resolve (VmLocalExec runs without a method frame). */
				ph7_class *pSaveCtx = pVm->pConstEvalClass;
				void *pSaveFrame = pVm->pConstEvalFrame;
				int bStaticProp = (pAttr->iFlags & PH7_CLASS_ATTR_CONSTANT) == 0;
				sxi32 rcExec;
				pVm->pConstEvalClass = PH7_VmMemberOwnerClass(pAttr->pDeclClass,pClass);
				/* ...and the frame marker is what makes that fallback reachable when a
				 * frame IS current: a class declared inside a METHOD mounts here, and
				 * without the marker PH7_VmPeekDeclaringClass answers that method's
				 * class instead (`class G { function go(){ eval('class Q { const K=5;
				 * public static $s = self::K; }'); } }` read G::K). */
				pVm->pConstEvalFrame = (void *)VmSkipExceptionFrames(pVm->pFrame);
				pAttr->iFlags |= PH7_CLASS_ATTR_EVALING; /* cycle guard, shared with the on-demand path */
				pAttr->iFlags &= ~PH7_CLASS_ATTR_STATIC_DEFER; /* re-armed below; matters on a VM reset */
				pVm->nConstEvalDepth++;
				/* MUTED, for both kinds. php evaluates a class-level initializer
				 * when the member is first USED, so a throw at declaration time is
				 * not something it can see. What reaches this line is a static
				 * property's default (php-lazy throughout) or a TYPED constant's —
				 * which php does validate here, but only when the initializer
				 * actually produced a value: `const int A = "x"` and
				 * `const int A = PHP_EOL` are both declaration-time fatals, while
				 * `const int A = UNDEF` says nothing until the constant is read. */
				rcExec = VmEvalDefaultMuted(&(*pVm),&pAttr->aByteCode,&pMemObj);
				pVm->nConstEvalDepth--;
				pAttr->iFlags &= ~PH7_CLASS_ATTR_EVALING;
				pVm->pConstEvalClass = pSaveCtx;
				pVm->pConstEvalFrame = pSaveFrame;
				if( rcExec == PH7_EXCEPTION || rcExec == PH7_ABORT ){
					/* php has not reached this initializer: defer it whole to the
					 * first USE, where the throw is raised at the access site and is
					 * catchable there. The leftover value is null and must NOT be
					 * type-checked — a spurious TypeError/fatal would replace the
					 * real Error (the instance path's bDefThrew rule). A static
					 * property keeps its (already reserved) slot and re-runs through
					 * PH7_VmMaterializeClassStatics; a constant gives its slot back
					 * and re-runs through the on-demand path, which is keyed on an
					 * unset nIdx. */
					if( bStaticProp ){
						pAttr->iFlags |= PH7_CLASS_ATTR_STATIC_DEFER;
						pClass->iFlags |= PH7_CLASS_STATIC_DEFER;
					}else{
						/* Release before recycling: the value a muted eval that
						 * only recorded a CYCLE left here must go before the
						 * slot's dead nIdx word becomes the free-list link. */
						PH7_MemObjRelease(pMemObj);
						VmMemPoolFreeSlot(&pVm->aMemObj,pMemObj->nIdx);
						continue;
					}
				}else if( (pAttr->iFlags & (PH7_CLASS_ATTR_CONSTANT|PH7_CLASS_ATTR_TYPED))
					== (PH7_CLASS_ATTR_CONSTANT|PH7_CLASS_ATTR_TYPED) ){
					/* Typed class constant (PHP 8.3): enforce the computed value
					 * against the declared type. A mismatch is a non-catchable
					 * fatal, raised here at definition time (matching PHP). */
					sxi32 rcType;
					if( pAttr->iFlags & PH7_CLASS_ATTR_TYPE_LAZY ){
						/* php did not fold it: a mismatch is the first READ's TypeError,
						 * so the slot is given back and the on-demand path re-runs it */
						SyBlob sMsg;
						int bRefused;
						SyBlobInit(&sMsg,&pVm->sAllocator);
						bRefused = VmConstantTypeRefusal(&(*pVm),pClass,pAttr,pMemObj,&sMsg);
						SyBlobRelease(&sMsg);
						if( bRefused ){
							PH7_MemObjRelease(pMemObj);
							VmMemPoolFreeSlot(&pVm->aMemObj,pMemObj->nIdx);
							continue;
						}
					}
					rcType = VmEnforceConstantType(&(*pVm),pClass,pAttr,pMemObj,0 /* at the declaration */);
					if( rcType != SXRET_OK ){
						return rcType;
					}
				}
			}
			/* Record attribute index */
			pAttr->nIdx = pMemObj->nIdx;
			/* Install static attribute in the reference table */
			PH7_VmRefObjInstall(&(*pVm),pMemObj->nIdx,0,0,VM_REF_IDX_KEEP);
			/* If this is a typed static property, register the slot so the
			 * STORE path can enforce the declared type. We allocate a tiny
			 * VmClassAttr to uniformize with instance properties; the key
			 * points at its own nIdx field (stable for the VM lifetime).
			 * Typed *constants* are excluded — they are immutable and were
			 * already enforced above, so they need no store-time slot. */
			if( (pAttr->iFlags & PH7_CLASS_ATTR_TYPED)
				&& (pAttr->iFlags & PH7_CLASS_ATTR_CONSTANT) == 0 ){
				VmClassAttr *pVmAttrS = (VmClassAttr *)SyMemBackendPoolAlloc(&pVm->sAllocator,sizeof(VmClassAttr));
				if( pVmAttrS == 0 ){
					return SXERR_MEM;
				}
				pVmAttrS->pAttr = pAttr;
				pVmAttrS->nIdx = pMemObj->nIdx;
				pVmAttrS->iState = 0;
				PH7_VmAttrSetClass(pVmAttrS,pClass);   /* the class's own slot: no instance behind it */
				/* Static typed property with no default starts uninitialized
				 * (constants are already excluded by the enclosing condition). */
				if( SySetUsed(&pAttr->aByteCode) == 0 ){
					pVmAttrS->iState |= VM_CLASS_ATTR_UNINIT;
				}else if( (pAttr->iFlags & PH7_CLASS_ATTR_STATIC_DEFER) == 0 ){
					/* The default was evaluated EAGERLY above, but php validates a
					 * typed static default LAZILY at the first static-property
					 * access / instantiation (a never-touched bad default is
					 * silent). Check now WITHOUT throwing — a pass coerces in
					 * place (int -> float widening, whole-real materialization,
					 * matching php's access-time value) and a failure is DEFERRED:
					 * the slot and the class are flagged, and the access sites
					 * throw via PH7_VmMaterializeClassStatics. A default whose own
					 * EVALUATION was deferred (it threw) has no value to check yet:
					 * the materializer checks it after the re-run. */
					if( VmCheckTypedDefault(&(*pVm),pClass,pAttr,pMemObj) != SXRET_OK ){
						pVmAttrS->iState |= VM_CLASS_ATTR_TYPE_DEFER;
						pClass->iFlags |= PH7_CLASS_STATIC_DEFER;
					}
				}
				if( PH7_VmStoreFilterRegister(&(*pVm),pVmAttrS) != SXRET_OK ){
					SyMemBackendPoolFree(&pVm->sAllocator,pVmAttrS);
					return SXERR_MEM;
				}
			}
		}
	}
	} /* for iMount */
	return SXRET_OK;
}
/*
 * The other half of mounting: install the class's invocable methods. Split from
 * the attribute half above because PH7_VmMakeReady must run it for EVERY class
 * BEFORE any attribute initializer executes — see the two-pass loop there.
 */
static sxi32 VmMountUserClassMethods(
	ph7_vm *pVm,      /* Target VM */
	ph7_class *pClass /* Class whose methods are installed */
	)
{
	ph7_class_method *pMeth;
	SyHashEntry *pEntry;
	sxi32 rc;
	/* Install class methods. A TRAIT's are mounted too: php still runs `T::m()` called
	 * on the trait itself (a deprecated spelling, but no refusal), and the method key
	 * the static resolution pushed must then name an installed function -- it reported
	 * "Call to undefined function [__T@m_...]()" for a trait no class had composed. A
	 * class composing the trait shares the method by pointer, so mounting it again
	 * there is a no-op. */
	/* PHP-4-style constructors (a method named like the class) were REMOVED in
	 * PHP 8.0: such a method is now a plain method, never the constructor. We used
	 * to alias it to __construct here, which made `new C` on `class C{function c(){}}`
	 * invoke c() as the ctor (and a required param there fataled at construction).
	 * No alias now — only an explicit __construct is the constructor. */
	/* Install the methods now */
	SyHashResetLoopCursor(&pClass->hMethod);
	while((pEntry = SyHashGetNextEntry(&pClass->hMethod)) != 0 ){
		pMeth = (ph7_class_method *)pEntry->pUserData;
		/* A DECLARED abstract method (an interface's included) is installed too: php
		 * runs its EMPTY body through the two doors that do not refuse it, and every
		 * other door refuses on the flag first. The compiler gave it that body; one the
		 * engine synthesized has none and stays uninstalled. */
		if( (pMeth->iFlags & PH7_CLASS_ATTR_ABSTRACT) == 0
		 || SySetUsed(&pMeth->sFunc.aByteCode) > 0 ){
			rc = PH7_VmInstallUserFunction(&(*pVm),&pMeth->sFunc,&pMeth->sVmName);
			if( rc != SXRET_OK ){
				return rc;
			}
		}
	}
	/* Mark class as mounted to avoid redundant mounting */
	pClass->bMounted = TRUE;
	return SXRET_OK;
}
PH7_PRIVATE sxi32 VmMountUserClass(
	ph7_vm *pVm,      /* Target VM */
	ph7_class *pClass /* Class to be mounted */
	)
{
	/* Reserve/initialize the static and constant attribute slots, then install
	 * the methods. Mid-execution mounts (include/require, a deferred declaration)
	 * take this whole-class form: every builtin class is mounted by then, so an
	 * initializer that throws finds the exception classes ready. */
	sxi32 rc = VmMountUserClassAttrs(&(*pVm),pClass);
	if( rc != SXRET_OK ){
		return rc;
	}
	return VmMountUserClassMethods(&(*pVm),pClass);
}
/* The resolved default at hAttr position nPos of pClass, or 0 (aDefCache) */
PH7_PRIVATE ph7_value * PH7_VmDefCacheGet(ph7_vm *pVm,ph7_class *pClass,sxu32 nPos)
{
	sxu32 *aSlot = (sxu32 *)SySetBasePtr(&pClass->aDefCache);
	if( nPos >= SySetUsed(&pClass->aDefCache) || aSlot[nPos] == 0 ){
		return 0;
	}
	return (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,aSlot[nPos] - 1);
}
/* Keep a copy of pVal as the resolved default at hAttr position nPos */
PH7_PRIVATE void PH7_VmDefCachePut(ph7_vm *pVm,ph7_class *pClass,sxu32 nPos,ph7_value *pVal)
{
	sxu32 nZero = 0, *aSlot;
	ph7_value *pKeep;
	while( SySetUsed(&pClass->aDefCache) <= nPos ){
		if( SySetPut(&pClass->aDefCache,(const void *)&nZero) != SXRET_OK ){
			return;
		}
	}
	pKeep = PH7_ReserveMemObj(&(*pVm));
	if( pKeep == 0 ){
		return;
	}
	PH7_MemObjStore(pVal,pKeep);
	aSlot = (sxu32 *)SySetBasePtr(&pClass->aDefCache);
	aSlot[nPos] = pKeep->nIdx + 1;
}
/*
 * The default pClass's resolution left for the INSTANCE property pAttr, or 0 while
 * the class has not resolved it. php reads a resolved class's updated default
 * table, so a reader (get_class_vars(), getDefaultProperties(), getDefaultValue(),
 * the export) that finds one here must not run the initializer -- nor say its
 * deprecations -- again. The caller may be walking the same table, so its cursor
 * is kept.
 */
PH7_PRIVATE ph7_value * PH7_VmResolvedDefaultCached(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr)
{
	SyHashEntry_Pr *pSaveCursor;
	SyHashEntry *pEntry;
	ph7_value *pFound = 0;
	sxu32 nPos = 0;
	if( pClass == 0 || SySetUsed(&pClass->aDefCache) < 1
	 || (pAttr->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT)) ){
		return 0;
	}
	pSaveCursor = pClass->hAttr.pCurrent;
	SyHashResetLoopCursor(&pClass->hAttr);
	while( (pEntry = SyHashGetNextEntry(&pClass->hAttr)) != 0 ){
		if( pEntry->pUserData == (void *)pAttr ){
			pFound = PH7_VmDefCacheGet(&(*pVm),pClass,nPos);
			break;
		}
		nPos++;
	}
	pClass->hAttr.pCurrent = pSaveCursor;
	return pFound;
}
/*
 * Allocate a private frame for attributes of the given
 * class instance (Object in the PHP jargon).
 */
PH7_PRIVATE sxi32 PH7_VmCreateClassInstanceFrame(
	ph7_vm *pVm, /* Target VM */
	ph7_class_instance *pObj /* Class instance */
	)
{
	ph7_class *pClass = pObj->pClass;
	ph7_class_attr *pAttr;
	SyHashEntry *pEntry;
	sxi32 rc;
	int bDefThrew = 0; /* one throw per instantiation: php aborts construction
	                    * at the FIRST bad default; a second registered throw
	                    * would escape the catch as an uncaught fatal. */
	sxu32 nPos = 0;   /* hAttr position: this walk's own, a nested `new` keeps its own */
	/* Install class attribute in the private frame associated with this instance */
	SyHashResetLoopCursor(&pClass->hAttr);
	while( (pEntry = SyHashGetNextEntry(&pClass->hAttr)) != 0 ){
		VmClassAttr *pVmAttr;
		sxu32 nThisPos = nPos++;
		/* The KEY the class filed it under, not the attribute's own name: an
		 * inherited PRIVATE instance property lives under php's mangled storage
		 * name (PH7_ClassAttrStorageName), which is what keeps a base's `$q` and a
		 * child's `$q` two slots on one object instead of one. */
		const void *pKey = pEntry->pKey;
		sxu32 nKeyLen = pEntry->nKeyLen;
		/* Extract the current attribute */
		pAttr = (ph7_class_attr *)pEntry->pUserData;
		if( pAttr->iFlags & PH7_CLASS_ATTR_NATIVE_NOSLOT ){
			/* php's VIRTUAL property: the class declares the name and answers it
			 * from its own state, and the OBJECT has no slot for it at all -- so
			 * every table walk (the (array) cast, get_object_vars, foreach,
			 * json_encode, var_export, serialize) finds nothing, and a read, a
			 * write or an isset() takes the miss path to the class's magic trio.
			 * Nothing ever installs one; unlike the LAZY kind there is no C body
			 * behind it that would. */
			continue;
		}
		if( pAttr->iFlags & PH7_CLASS_ATTR_NATIVE_LAZY ){
			/* A property php's own object does not HOLD until its constructor
			 * fills it: no slot, no hAttr entry, nothing for a read, an isset()
			 * or a property walk to find. PH7_NativeMaterializeLazy installs the
			 * whole set the first time a C body writes one. */
			continue;
		}
		pVmAttr = (VmClassAttr *)SyMemBackendPoolAlloc(&pVm->sAllocator,sizeof(VmClassAttr));
		if( pVmAttr == 0 ){
			return SXERR_MEM;
		}
		pVmAttr->pAttr = pAttr;
		if( (pAttr->iFlags & (PH7_CLASS_ATTR_CONSTANT|PH7_CLASS_ATTR_STATIC)) == 0 ){
			ph7_value *pMemObj;
			/* Reserve a memory object for this attribute */
			pMemObj = PH7_ReserveMemObj(&(*pVm));
			if( pMemObj == 0 ){
				SyMemBackendPoolFree(&pVm->sAllocator,pVmAttr);
				return SXERR_MEM;
			}
			pVmAttr->nIdx = pMemObj->nIdx;
			pVmAttr->iState = 0;
			PH7_VmAttrSetInst(pVmAttr,pObj);
			if( pAttr->pNativeValue ){
				/* Native class, literal default: no initializer to execute, so none
				 * of the throw/typed-default machinery below can apply either — a
				 * literal cannot throw and the builder states the type itself. */
				PH7_NativeLiteralValue(&(*pVm),pAttr->pNativeValue,pMemObj);
			}else if( SySetUsed(&pAttr->aByteCode) > 0 && PH7_VmDefCacheGet(&(*pVm),pClass,nThisPos) ){
				/* Resolved by an earlier `new` of this class: php copies the
				 * class's updated default table, with no second evaluation (no
				 * second deprecation, no second ini-dependent conversion) and no
				 * second type check. */
				PH7_MemObjStore(PH7_VmDefCacheGet(&(*pVm),pClass,nThisPos),pMemObj);
			}else if( SySetUsed(&pAttr->aByteCode) > 0 ){
				/* Initialize attribute default value (any complex expression).
				 * pConstEvalClass: self::CONST in a property default resolves
				 * against the declaring class. This runs at `new`, i.e. at an
				 * arbitrary point in execution -- typically inside some OTHER
				 * class's method, whose frame is still current because
				 * VmLocalExec pushes none of its own. Mark that frame, or
				 * PH7_VmPeekDeclaringClass answers the caller's class and
				 * `public $v = self::K` read F::K when `new` ran in F::make(). */
				ph7_class *pSaveCtx = pVm->pConstEvalClass;
				void *pSaveFrame = pVm->pConstEvalFrame;
				/* The default may run user code (an autoloader, a __toString) that
				 * instantiates THIS class again, walking the same table with its one
				 * shared cursor -- which a finished walk resets to the FIRST entry, so
				 * this walk would start over and evaluate every default a second time.
				 * Keep this walk's place. */
				SyHashEntry_Pr *pSaveCursor = pClass->hAttr.pCurrent;
				sxi32 rcExec;
				int bCxSite;
				pVm->pConstEvalClass = PH7_VmMemberOwnerClass(pAttr->pDeclClass,pClass);
				pVm->pConstEvalFrame = (void *)VmSkipExceptionFrames(pVm->pFrame);
				bCxSite = VmConstExprSitePush(&(*pVm),&pAttr->aByteCode,0);   /* (php's `[constant expression]()`) */
				rcExec = VmLocalExecIntoObj(&(*pVm),&pAttr->aByteCode,&pMemObj,FALSE);
				if( bCxSite ){
					pVm->nConstExprSite--;
				}
				pClass->hAttr.pCurrent = pSaveCursor;
				pVm->pConstEvalClass = pSaveCtx;
				pVm->pConstEvalFrame = pSaveFrame;
				if( rcExec == PH7_EXCEPTION || rcExec == PH7_ABORT ){
					/* The initializer itself threw (undefined constant, throwing
					 * enum case): its exception is already registered — do NOT
					 * also type-check the leftover value (a spurious second
					 * TypeError would escape the user's catch), and throw
					 * nothing further for the remaining attributes.
					 *
					 * PARK the status too, exactly as the typed-default branch
					 * below does. The initializer is a mini-program (VmLocalExec)
					 * sharing this frame, so an enclosing try caught it IN PLACE
					 * and the throw came back as a status nobody read: this
					 * function answered SXRET_OK, so OP_NEW finished the object
					 * and the whole statement RESUMED after the catch — php
					 * abandons it. Parking hands the same status to OP_NEW's
					 * existing construction-aborted route. */
					VmBoundaryPark(&(*pVm),rcExec);
					bDefThrew = 1;
				}else if( !bDefThrew && (pAttr->iFlags & PH7_CLASS_ATTR_TYPED) ){
					/* Typed property DEFAULT: php validates the computed value
					 * with the typed-CONSTANT rule (exact match or int->float
					 * widening — no weak coercion, `public int $p = "5"` throws)
					 * as a CATCHABLE TypeError when the default materializes,
					 * i.e. here at `new`. Park the throw for OP_NEW (which
					 * aborts construction) / the fetch-point router. */
					sxi32 rcDef = VmEnforceTypedDefault(&(*pVm),pClass,pAttr,pMemObj);
					if( rcDef != SXRET_OK ){
						VmBoundaryPark(&(*pVm),rcDef);
						bDefThrew = 1;
					}
				}
				if( !bDefThrew ){
					/* resolved: the class keeps it for every later instance (one
					 * that threw stays unresolved, and is tried again, as php's) */
					PH7_VmDefCachePut(&(*pVm),pClass,nThisPos,pMemObj);
				}
			}else if( pAttr->iFlags & PH7_CLASS_ATTR_TYPED ){
				/* Typed property without a default: mark uninitialized. Reading
				 * it before the first write is an Error in PHP 7.4+. */
				pVmAttr->iState |= VM_CLASS_ATTR_UNINIT;
			}
			rc = SyHashInsertTail(&pObj->hAttr,pKey,nKeyLen,pVmAttr);
			if( rc != SXRET_OK ){
				/* Restore the reserved (NULL-valued) slot to the free list */
				VmMemPoolFreeSlot(&pVm->aMemObj,pMemObj->nIdx);
				SyMemBackendPoolFree(&pVm->sAllocator,pVmAttr);
				return SXERR_MEM;
			}
			/* Install attribute in the reference table */
			PH7_VmRefObjInstall(&(*pVm),pMemObj->nIdx,0,0,VM_REF_IDX_KEEP);
			/* Register the slot with the store filter -- a declared TYPE to
			 * enforce, a native class's write handler, or both. On failure roll
			 * back the just-installed hAttr entry and the reserved memobj so the
			 * caller sees a consistent instance. */
			rc = PH7_VmStoreFilterRegister(&(*pVm),pVmAttr);
			if( rc != SXRET_OK ){
				SyHashDeleteEntry(&pObj->hAttr,pKey,nKeyLen,0);
				VmMemPoolFreeSlot(&pVm->aMemObj,pMemObj->nIdx);
				SyMemBackendPoolFree(&pVm->sAllocator,pVmAttr);
				return SXERR_MEM;
			}
		}else{
			/* Install static/constant attribute */
			pVmAttr->nIdx = pAttr->nIdx;
			pVmAttr->iState = 0;
			PH7_VmAttrSetClass(pVmAttr,pClass);   /* a static slot belongs to the class, not to this object */
			rc = SyHashInsertTail(&pObj->hAttr,pKey,nKeyLen,pVmAttr);
			if( rc != SXRET_OK ){
				SyMemBackendPoolFree(&pVm->sAllocator,pVmAttr);
				return SXERR_MEM;
			}
		}
	}
	return SXRET_OK;
}
/*
 * Whether [pClass] permits runtime-created (dynamic) properties: stdClass, and
 * any class php's own `#[AllowDynamicProperties]` opts in (the attribute is
 * inherited, so the ancestry is walked -- VmClassHasAttributeNamed does that).
 *
 * The attribute half used to be spelled out at each caller, and one of the three
 * did not have it: the by-REFERENCE binder (VmBindPropByRef) asked this alone, so
 * an opted-in class refused `f($o->undeclared)` with the scope policy's `Cannot create dynamic
 * property` on a write php performs -- while `$o->undeclared = 1` next to it
 * worked. One decision, one site.
 */
PH7_PRIVATE int VmClassAllowsDynamicProps(ph7_vm *pVm,ph7_class *pClass)
{
	if( pVm->pStdClass != 0 ){
		/* ...and stdClass's own permission is INHERITED, exactly as the attribute
		 * is: php deprecates nothing for `class C extends stdClass`, so the scope policy must
		 * refuse nothing there either. Only the class ITSELF was recognized, so a
		 * subclass of the one class php lets a script build freely could not take a
		 * property at all. */
		ph7_class *pAncestor = pClass;
		while( pAncestor ){
			if( pAncestor == pVm->pStdClass ){
				return TRUE;
			}
			pAncestor = pAncestor->pBase;
		}
	}
	return VmClassHasAttributeNamed(pClass,"AllowDynamicProperties",
		sizeof("AllowDynamicProperties")-1);
}
/*
 * Whether pClass carries a #[...] attribute of the given (resolved) name —
 * band A #3b uses it for #[AllowDynamicProperties], which suppresses the
 * php 8.2 dynamic-property deprecation. Inherited attributes do not apply
 * (php: the attribute must be on the class itself... except php DOES honor
 * it on parents for AllowDynamicProperties — walk the ancestry).
 */
PH7_PRIVATE int VmClassHasAttributeNamed(ph7_class *pClass,const char *zName,sxu32 nName)
{
	while( pClass ){
		ph7_attribute *aAttr = (ph7_attribute *)SySetBasePtr(&pClass->aAttrs);
		sxu32 n;
		for( n = 0; n < SySetUsed(&pClass->aAttrs); ++n ){
			if( aAttr[n].sName.nByte == nName
			 && SyMemcmp((const void *)aAttr[n].sName.zString,(const void *)zName,nName) == 0 ){
				return TRUE;
			}
		}
		pClass = pClass->pBase;
	}
	return FALSE;
}
/*
 * Is [pClass] the __PHP_Incomplete_Class carrier? Every script-level property
 * access or method call on such an instance is php's incomplete-object
 * diagnostic; only the engine's own surfaces (serialize, var_dump, foreach,
 * (array), get_object_vars) read its attribute table freely.
 */
PH7_PRIVATE int PH7_VmIsIncompleteClass(ph7_vm *pVm,ph7_class *pClass)
{
	return pVm->pIncClass != 0 && pClass == pVm->pIncClass;
}
/*
 * Build php's incomplete-object diagnostic body into pOut. zWhat is the verb
 * phrase php varies — "access a property" (E_WARNING), "modify a property" /
 * "call a method" (both Error) — and the class named is the ORIGINAL one the
 * payload spelled, read from the magic member; a hand-built carrier that never
 * had one says "unknown", like php.
 */
PH7_PRIVATE void PH7_VmIncompleteMsg(ph7_vm *pVm,ph7_class_instance *pThis,const char *zWhat,SyBlob *pOut)
{
	const char *zName = "unknown";
	sxu32 nName = sizeof("unknown")-1;
	SyHashEntry *pEntry = SyHashGet(&pThis->hAttr,
		(const void *)PH7_INCOMPLETE_MAGIC_MEMBER,sizeof(PH7_INCOMPLETE_MAGIC_MEMBER)-1);
	if( pEntry ){
		VmClassAttr *pVmAttr = (VmClassAttr *)pEntry->pUserData;
		ph7_value *pVal = pVmAttr ? (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pVmAttr->nIdx) : 0;
		if( pVal && (pVal->iFlags & MEMOBJ_STRING) && SyBlobLength(&pVal->sBlob) > 0 ){
			zName = (const char *)SyBlobData(&pVal->sBlob);
			nName = SyBlobLength(&pVal->sBlob);
		}
	}
	SyBlobFormat(pOut,"The script tried to %s on an incomplete object. "
		"Please ensure that the class definition \"%.*s\" of the object you are "
		"trying to operate on was loaded _before_ unserialize() gets called or "
		"provide an autoloader to load the class definition",zWhat,(int)nName,zName);
}
/*
 * php's E_WARNING for READING (or isset()-probing) a property of an incomplete
 * object. The message body carries php's `func(): ` docref qualifier: the
 * CURRENT function for an engine-raised access (`main` at global scope,
 * `C::m` inside a method), or the builtin's own name when one raises it
 * (property_exists() passes its name in pFuncName).
 */
PH7_PRIVATE void PH7_VmIncompleteAccessWarn(ph7_vm *pVm,ph7_class_instance *pThis,SyString *pFuncName)
{
	SyBlob sMsg;
	SyBlobInit(&sMsg,&pVm->sAllocator);
	if( pFuncName ){
		SyBlobAppend(&sMsg,pFuncName->zString,pFuncName->nByte);
	}else{
		VmFrame *pFrame = pVm->pFrame ? VmSkipExceptionFrames(pVm->pFrame) : 0;
		ph7_vm_func *pFunc = (pFrame && pFrame->pParent) ? (ph7_vm_func *)pFrame->pUserData : 0;
		if( pFunc == 0 ){
			SyBlobAppend(&sMsg,"main",sizeof("main")-1);
		}else{
			const char *zDisp = 0;
			int nDisp;
			if( (pFunc->iFlags & VM_FUNC_CLASS_METHOD) && pFunc->pUserData ){
				SyString *pCls = &((ph7_class *)pFunc->pUserData)->sName;
				SyBlobAppend(&sMsg,pCls->zString,pCls->nByte);
				SyBlobAppend(&sMsg,"::",2);
			}
			nDisp = PH7_VmFuncDisplayName(pVm,pFunc,&zDisp);
			SyBlobAppend(&sMsg,zDisp,(sxu32)nDisp);
		}
	}
	SyBlobAppend(&sMsg,"(): ",sizeof("(): ")-1);
	PH7_VmIncompleteMsg(pVm,pThis,"access a property",&sMsg);
	VmErrorFormat(&(*pVm),PH7_CTX_WARNING,"%.*s",
		(int)SyBlobLength(&sMsg),(const char *)SyBlobData(&sMsg));
	SyBlobRelease(&sMsg);
}
/*
 * Create a dynamic (runtime-added) property named [zName:nName] on a class
 * instance and return its freshly reserved value slot (the caller stores the
 * value via PH7_MemObjStore). If [ppAttr] is non-NULL it receives the new
 * VmClassAttr (saving the caller a re-lookup). Returns NULL on OOM.
 *
 * Mirrors the non-static declared-attribute path in PH7_VmCreateClassInstanceFrame,
 * but the ph7_class_attr is SYNTHESIZED and instance-owned: a single allocation
 * holds the attr struct followed by the name bytes (so the SyHash key, which
 * SyHashInsert stores by pointer, stays valid for the entry's lifetime). The
 * attr carries PH7_CLASS_ATTR_DYNAMIC; PH7_ClassInstanceRelease frees it (and its
 * inline name) on that flag — the only place a per-instance pAttr is freed.
 * The property is public + untyped, so the iFlags/sName dereferences in the
 * member-read, type-enforcement and destruction paths all behave normally.
 */
PH7_PRIVATE ph7_value * PH7_VmCreateDynamicAttr(ph7_vm *pVm,ph7_class_instance *pThis,const char *zName,sxu32 nName,VmClassAttr **ppAttr)
{
	ph7_class_attr *pAttr;
	VmClassAttr *pVmAttr = 0;
	ph7_value *pMemObj = 0;
	char *zCopy;
	/* One block: ph7_class_attr struct + inline NUL-terminated name. */
	pAttr = (ph7_class_attr *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(ph7_class_attr) + nName + 1);
	if( pAttr == 0 ){
		return 0;
	}
	SyZero(pAttr,sizeof(ph7_class_attr));
	zCopy = (char *)&pAttr[1];
	if( nName > 0 ){
		SyMemcpy((const void *)zName,(void *)zCopy,nName);
	}
	zCopy[nName] = 0;
	SyStringInitFromBuf(&pAttr->sName,zCopy,nName);
	pAttr->iFlags = PH7_CLASS_ATTR_DYNAMIC;
	pAttr->iProtection = PH7_CLASS_PROT_PUBLIC;
	pAttr->pDeclClass = pThis->pClass;
	/* nType / aByteCode / aUnionAlts left zeroed by SyZero: untyped, no default
	 * value, never a union. */
	pVmAttr = (VmClassAttr *)SyMemBackendPoolAlloc(&pVm->sAllocator,sizeof(VmClassAttr));
	if( pVmAttr == 0 ){
		goto fail_attr;
	}
	pMemObj = PH7_ReserveMemObj(&(*pVm));
	if( pMemObj == 0 ){
		goto fail_vmattr;
	}
	pVmAttr->pAttr = pAttr;
	pVmAttr->nIdx = pMemObj->nIdx;
	pVmAttr->iState = 0;
	PH7_VmAttrSetInst(pVmAttr,pThis);
	/* Tail-insert so iteration (json_encode/foreach/(array)/var_dump) follows
	 * property-creation order, matching PHP. */
	if( SyHashInsertTail(&pThis->hAttr,SyStringData(&pAttr->sName),SyStringLength(&pAttr->sName),pVmAttr) != SXRET_OK ){
		goto fail_slot;
	}
	/* Install in the reference table so COW/refcount tracks the slot. */
	PH7_VmRefObjInstall(&(*pVm),pMemObj->nIdx,0,0,VM_REF_IDX_KEEP);
	/* php walks the LIVE property table: a `foreach`/`array_walk` that has run off
	 * the end re-arms onto a property the body just created. */
	PH7_ClassInstanceAttrAppended(pThis,
		SyHashGet(&pThis->hAttr,SyStringData(&pAttr->sName),SyStringLength(&pAttr->sName)));
	if( ppAttr ){
		*ppAttr = pVmAttr;
	}
	return pMemObj;
fail_slot:
	VmMemPoolFreeSlot(&pVm->aMemObj,pMemObj->nIdx);
fail_vmattr:
	SyMemBackendPoolFree(&pVm->sAllocator,pVmAttr);
fail_attr:
	SyMemBackendFree(&pVm->sAllocator,pAttr);
	return 0;
}
/*
 * Recreate a DECLARED (non-static/non-constant) instance property that was removed by unset() and is
 * now being re-assigned: PHP re-creates it, appended at the end (creation order) like a dynamic
 * property. Unlike PH7_VmCreateDynamicAttr the ph7_class_attr is the CLASS-owned declared attr (no
 * DYNAMIC flag), so PH7_ClassInstanceRelease must NOT free it. Returns the new VmClassAttr via *ppAttr
 * (left untouched on OOM, so the caller still sees pObjAttr==0 and degrades gracefully).
 */
PH7_PRIVATE void VmRecreateDeclaredAttr(ph7_vm *pVm,ph7_class_instance *pThis,ph7_class_attr *pAttr,VmClassAttr **ppAttr)
{
	VmClassAttr *pVmAttr;
	ph7_value *pMemObj;
	/* php's storage name: a base's private goes back into the slot it came out
	 * of, beside (not over) a same-named property of the object's own class. */
	const SyString *pKey = PH7_ClassAttrStorageName(&(*pVm),pThis->pClass,pAttr);
	pVmAttr = (VmClassAttr *)SyMemBackendPoolAlloc(&pVm->sAllocator,sizeof(VmClassAttr));
	if( pVmAttr == 0 ){
		return;
	}
	pMemObj = PH7_ReserveMemObj(&(*pVm));
	if( pMemObj == 0 ){
		SyMemBackendPoolFree(&pVm->sAllocator,pVmAttr);
		return;
	}
	pVmAttr->pAttr = pAttr;
	pVmAttr->nIdx = pMemObj->nIdx;
	pVmAttr->iState = 0;
	PH7_VmAttrSetInst(pVmAttr,pThis);
	/* Do NOT re-run the declared default initializer. A property recreated after unset() is a fresh
	 * UNDEFINED property — PHP applies the class default only at construction, not on re-creation. The
	 * reserved slot stays NULL, so a read-modify-write that triggered this (`$o->p += 1`, `.=`, `??=`)
	 * sees null/0/"" as PHP does; a plain `$o->p = v` overwrites it either way. For a typed property,
	 * mark it uninitialized so a read before the (re)assignment is an Error, matching PHP. */
	if( pAttr->iFlags & PH7_CLASS_ATTR_TYPED ){
		pVmAttr->iState |= VM_CLASS_ATTR_UNINIT;
	}
	/* Tail-insert: a re-created property appends (creation order), consistent with a dynamic prop.
	 * PHP keeps a re-added DECLARED property in its original declared position; replicating that
	 * exactly needs a keep-entry/mark-unset model across every iteration site — deferred. The value
	 * is always correct; only the relative order of a declared prop re-added after unset differs. */
	if( SyHashInsertTail(&pThis->hAttr,SyStringData(pKey),SyStringLength(pKey),pVmAttr) != SXRET_OK ){
		VmMemPoolFreeSlot(&pVm->aMemObj,pMemObj->nIdx);
		SyMemBackendPoolFree(&pVm->sAllocator,pVmAttr);
		return;
	}
	PH7_VmRefObjInstall(&(*pVm),pMemObj->nIdx,0,0,VM_REF_IDX_KEEP);
	if( PH7_VmStoreFilterRegister(&(*pVm),pVmAttr) != SXRET_OK ){
		SyHashDeleteEntry(&pThis->hAttr,SyStringData(pKey),SyStringLength(pKey),0);
		VmMemPoolFreeSlot(&pVm->aMemObj,pMemObj->nIdx);
		SyMemBackendPoolFree(&pVm->sAllocator,pVmAttr);
		return;
	}
	/* Re-armed only once the entry is here to stay: the rollback above deletes it. */
	PH7_ClassInstanceAttrAppended(pThis,
		SyHashGet(&pThis->hAttr,SyStringData(pKey),SyStringLength(pKey)));
	if( ppAttr ){
		*ppAttr = pVmAttr;
	}
}
/* Forward declaration */
/*
 * Dummy read-only buffer used for slot reservation.
 */
static const char zDummy[sizeof(ph7_value)] = { 0 }; /* Must be >= sizeof(ph7_value) */
/*
 * Reserve a constant memory object.
 * Return a pointer to the raw ph7_value on success. NULL on failure.
 */
PH7_PRIVATE ph7_value * PH7_ReserveConstObj(ph7_vm *pVm,sxu32 *pIndex)
{
	ph7_value *pObj;
	sxi32 rc;
	if( pIndex ){
		/* Object index in the object table */
		*pIndex = SySetUsed(&pVm->aLitObj);
	}
	/* Reserve a slot for the new object */
	rc = SySetPut(&pVm->aLitObj,(const void *)zDummy);
	if( rc != SXRET_OK ){
		/* If the supplied memory subsystem is so sick that we are unable to allocate
		 * a tiny chunk of memory, there is no much we can do here.
		 */
		return 0;
	}
	pObj = (ph7_value *)SySetPeek(&pVm->aLitObj);
	return pObj;
}
/*
 * The segmented memory-object pool. See VmMemPool in ph7int.h.
 * A slot's ADDRESS never moves once it exists, which is the whole point: the
 * engine's standing "a pointer into aMemObj dangles across a reserve" hazard
 * (written down at pointers-die-across-a-user-callback) exists only because the
 * old table reallocated. Growth here appends a VM_MEMPOOL_SEG_SLOTS segment --
 * one allocation, no copy -- and a fully-free trailing segment is returned on
 * truncate, so a reused VM (-S server, in-process .phpt runner) hands the pool
 * back most of what a large run grew.
 */
PH7_PRIVATE sxi32 VmMemPoolInit(VmMemPool *pPool,SyMemBackend *pAllocator)
{
	ph7_value *pSeg;
	SyZero(pPool,sizeof(VmMemPool));
	pPool->pAllocator = pAllocator;
	/* The first segment up front, mirroring the SySetAlloc(&pVm->aMemObj,0xFF)
	 * the pool replaced: an aMemObj exists the moment the VM does, and at 256
	 * slots it costs the same 16 KB that opening bid did. This allocation IS the
	 * per-VM floor -- see the segment-size note on VmMemPool in ph7int.h before
	 * raising VM_MEMPOOL_SEG_SHIFT. */
	pSeg = (ph7_value *)SyMemBackendAlloc(pAllocator,sizeof(ph7_value) * VM_MEMPOOL_SEG_SLOTS);
	if( pSeg == 0 ){
		return SXERR_MEM;
	}
	pPool->apSeg = (ph7_value **)SyMemBackendAlloc(pAllocator,sizeof(ph7_value *) * 16);
	if( pPool->apSeg == 0 ){
		SyMemBackendFree(pAllocator,pSeg);
		return SXERR_MEM;
	}
	pPool->apSeg[0] = pSeg;
	pPool->nSeg = 1;
	pPool->nCap = 16;
	pPool->nFreeHead = SXU32_HIGH; /* 0 is a valid slot; the empty-list mark cannot be it */
	return SXRET_OK;
}
/*
 * Return a freed slot to the pool's intrusive free list. The slot's value must
 * already have been RELEASED by the caller (the sites that push NULL-valued
 * freshly-reserved slots on error have nothing to release): the link is written
 * into the slot's own dead nIdx word, so a slot in the list must be a dead slot.
 * O(1), and zero memory beyond the pool's single head word.
 *
 * Freeing an index that is already on the list is a NO-OP, not a corruption:
 * see MEMOBJ_POOLFREE. That is the one behaviour the old aFreeObj stack had for
 * free and this list does not, so it is bought back explicitly.
 */
PH7_PRIVATE void VmMemPoolFreeSlot(VmMemPool *pPool,sxu32 nIdx)
{
	ph7_value *pObj = PH7_MemObjAt(pPool,nIdx);
	if( pObj == 0 ){
		return;   /* stale index -- the caller's own contract, and truncate's */
	}
	if( pObj->iFlags & MEMOBJ_POOLFREE ){
		/* Already on the list. The old aFreeObj stack tolerated a double free by
		 * handing the index out twice and draining; this list would write the head
		 * into the slot the head already names, and every reserve after it would
		 * return that one slot forever. Refusing leaks nothing -- the slot stays
		 * exactly where it already is, on the list. */
		return;
	}
	pObj->iFlags |= MEMOBJ_POOLFREE;
	pObj->nIdx = pPool->nFreeHead;
	pPool->nFreeHead = nIdx;
}
/*
 * Reserve a slot at the end of the pool. Returns the raw slot (uninitialized --
 * callers PH7_MemObjInit it, as they did the SySetPeek of the set this replaced)
 * and stores its index. Appending a slot never relocates an existing one.
 */
PH7_PRIVATE ph7_value * VmMemPoolReserve(VmMemPool *pPool,sxu32 *pIndex)
{
	sxu32 nIdx;
	sxu32 nSeg;
	if( pPool->nUsed >= (pPool->nSeg << VM_MEMPOOL_SEG_SHIFT) ){
		ph7_value *pSeg;
		if( pPool->nSeg >= pPool->nCap ){
			/* The segment table itself doubles. It is a few hundred pointers at
			 * the engine's real peaks, so this is cheap and does not touch the
			 * values. */
			ph7_value **apNew;
			sxu32 nNew = pPool->nCap ? pPool->nCap * 2 : 16;
			apNew = (ph7_value **)SyMemBackendRealloc(pPool->pAllocator,pPool->apSeg,sizeof(ph7_value *) * nNew);
			if( apNew == 0 ){
				return 0;
			}
			pPool->apSeg = apNew;
			pPool->nCap = nNew;
		}
		pSeg = (ph7_value *)SyMemBackendAlloc(pPool->pAllocator,sizeof(ph7_value) * VM_MEMPOOL_SEG_SLOTS);
		if( pSeg == 0 ){
			return 0;
		}
		pPool->apSeg[pPool->nSeg++] = pSeg;
	}
	nIdx = pPool->nUsed;
	pPool->nUsed++;
	nSeg = nIdx >> VM_MEMPOOL_SEG_SHIFT;
	if( pIndex ){
		*pIndex = nIdx;
	}
	return &pPool->apSeg[nSeg][nIdx & VM_MEMPOOL_SEG_MASK];
}
/*
 * Shrink the pool's logical size. Fully-free trailing segments are RETURNED to
 * the allocator; the segment table itself keeps its capacity (a few hundred
 * pointers), so a reset does not realloc the table that describes the pool.
 */
PH7_PRIVATE sxi32 VmMemPoolTruncate(VmMemPool *pPool,sxu32 nNewSize)
{
	sxu32 nSegNeed;
	sxu32 nGuard;
	sxu32 nCur;
	sxu32 n;
	/* Abandon the free list: its chain threads through slots that are about to be
	 * truncated away (and through segments about to be freed). The retained
	 * segments' free slots are simply forgotten -- they become fresh reserves,
	 * exactly as the SySetReset(&pVm->aFreeObj) this replaces emptied the old
	 * stack. Walk it FIRST, while nUsed still resolves every link, to take
	 * MEMOBJ_POOLFREE back off the slots that survive: the bit means "on the
	 * list", and a slot still wearing it after the list is gone would refuse the
	 * next legitimate free of that index. nGuard bounds the walk by the slot
	 * count so a chain corrupted from outside cannot spin here. */
	nCur = pPool->nFreeHead;
	for( nGuard = pPool->nUsed ; nGuard > 0 && nCur != SXU32_HIGH ; --nGuard ){
		ph7_value *pFree = PH7_MemObjAt(pPool,nCur);
		if( pFree == 0 ){
			break;
		}
		pFree->iFlags &= ~MEMOBJ_POOLFREE;
		nCur = pFree->nIdx;
	}
	pPool->nFreeHead = SXU32_HIGH;
	if( nNewSize < pPool->nUsed ){
		pPool->nUsed = nNewSize;
	}
	/* Return every segment past the one that still holds a slot. nSeg is kept
	 * rounded UP to cover nUsed, so a slot index already handed out never stops
	 * resolving. */
	nSegNeed = (pPool->nUsed + VM_MEMPOOL_SEG_SLOTS - 1) >> VM_MEMPOOL_SEG_SHIFT;
	if( nSegNeed < pPool->nSeg ){
		for( n = nSegNeed ; n < pPool->nSeg ; ++n ){
			SyMemBackendFree(pPool->pAllocator,pPool->apSeg[n]);
			pPool->apSeg[n] = 0;
		}
		pPool->nSeg = nSegNeed;
	}
	return SXRET_OK;
}
/*
 * Point an instance property at somebody else's value slot -- php's `$o->p =& $x`,
 * and the same bind an `R:` back-reference asks for when unserialize() reads a
 * payload whose two properties shared one reference.
 *
 * The property gives back whatever it was holding first: a slot it was already
 * bound to gets its pin returned (which frees it when this property was the last
 * holder), and its OWN slot is unset outright. Either way the typed-slot
 * enforcement entry goes with the old slot -- a reference-bound property bypasses
 * php's typed coercion -- and the new slot takes a counted pin so no frame
 * teardown recycles it underneath the property.
 */
PH7_PRIVATE void PH7_VmBindAttrRef(ph7_vm *pVm,VmClassAttr *pVmAttr,sxu32 nSrcIdx)
{
	sxu32 nOldIdx = pVmAttr->nIdx;
	sxi32 iOldState = pVmAttr->iState;
	sxi32 bWasBound;
	if( nOldIdx == nSrcIdx ){
		return;
	}
	bWasBound = (pVmAttr->iState & (VM_CLASS_ATTR_REFBOUND|VM_CLASS_ATTR_REFSRCPIN)) != 0;
	if( pVmAttr->iState & VM_CLASS_ATTR_REFTYPED ){
		/* the filter this property registered on the slot it leaves */
		PH7_VmStoreFilterDrop(&(*pVm),pVmAttr->pAttr,nOldIdx);
		pVmAttr->iState &= ~VM_CLASS_ATTR_REFTYPED;
	}
	if( (pVmAttr->iState & VM_CLASS_ATTR_REFBOUND) == 0 ){
		/* A SOURCE (`$r =& $o->p; $o->p =& $y;`) still owns its declaration, so
		 * its enforcement entry goes with the repoint. */
		PH7_VmStoreFilterDrop(&(*pVm),pVmAttr->pAttr,nOldIdx);
	}
	/* Bind FIRST, give the old value back after: releasing it can run its
	 * destructor, and php's property already names the new reference by then --
	 * a destructor writing the property writes the bound variable. */
	pVmAttr->nIdx = nSrcIdx;
	pVmAttr->iState |= VM_CLASS_ATTR_REFBOUND;
	pVmAttr->iState &= ~(VM_CLASS_ATTR_UNINIT|VM_CLASS_ATTR_REFSRCPIN);
	VmPinMemObjSlotCounted(&(*pVm),nSrcIdx);
	if( PH7_ATTR_STORE_FILTERED(pVmAttr->pAttr) && !PH7_VM_STORE_FILTERED(pVm,nSrcIdx)
	 && PH7_VmStoreFilterRegister(&(*pVm),pVmAttr) == SXRET_OK ){
		/* php's typed reference: the reference now carries this property's type, so
		 * a write through the variable it was bound to is checked as one through the
		 * property ("Cannot assign string to reference held by property C::$n") */
		pVmAttr->iState |= VM_CLASS_ATTR_REFTYPED;
	}
	if( bWasBound ){
		PH7_VmAttrDropSlotHold(&(*pVm),iOldState,nOldIdx);
	}else{
		PH7_VmUnsetMemObj(&(*pVm),nOldIdx,TRUE);
	}
}
/*
 * The way back: a property at either end of a reference takes a slot of its own
 * again, holding a copy of pValue -- php replacing a property's value rather than
 * writing through it (mb_convert_variables() does), so the other holder keeps
 * what it had. The old slot gets the property's counted pin back, a SOURCE's
 * enforcement entry with it, and the new one is held the way a re-created
 * property's is, its typed-slot enforcement registered again.
 */
PH7_PRIVATE sxi32 PH7_VmUnbindAttrRef(ph7_vm *pVm,VmClassAttr *pVmAttr,ph7_value *pValue)
{
	sxu32 nOldIdx = pVmAttr->nIdx;
	ph7_value *pMemObj;
	if( (pVmAttr->iState & (VM_CLASS_ATTR_REFBOUND|VM_CLASS_ATTR_REFSRCPIN)) == 0 ){
		return SXERR_INVALID;
	}
	if( pVmAttr->iState & VM_CLASS_ATTR_REFTYPED ){
		PH7_VmStoreFilterDrop(&(*pVm),pVmAttr->pAttr,nOldIdx);
		pVmAttr->iState &= ~VM_CLASS_ATTR_REFTYPED;
	}
	pMemObj = PH7_ReserveMemObj(&(*pVm));
	if( pMemObj == 0 ){
		return SXERR_MEM;
	}
	PH7_MemObjStore(pValue,pMemObj);
	if( (pVmAttr->iState & VM_CLASS_ATTR_REFBOUND) == 0 ){
		PH7_VmStoreFilterDrop(&(*pVm),pVmAttr->pAttr,nOldIdx);
	}
	PH7_VmAttrDropSlotHold(&(*pVm),pVmAttr->iState,nOldIdx);
	pVmAttr->nIdx = pMemObj->nIdx;
	pVmAttr->iState &= ~(VM_CLASS_ATTR_REFBOUND|VM_CLASS_ATTR_REFSRCPIN|VM_CLASS_ATTR_UNINIT);
	PH7_VmRefObjInstall(&(*pVm),pMemObj->nIdx,0,0,VM_REF_IDX_KEEP);
	return PH7_VmStoreFilterRegister(&(*pVm),pVmAttr);
}
/*
 * Reserve a memory object.
 * Return a pointer to the raw ph7_value on success. NULL on failure.
 */
PH7_PRIVATE ph7_value * VmReserveMemObj(ph7_vm *pVm,sxu32 *pIndex)
{
	ph7_value *pObj;
	pObj = VmMemPoolReserve(&pVm->aMemObj,pIndex);
	if( pObj == 0 ){
		return 0;
	}
	/* The slot this replaced came from a SySetPut of a zeroed filler, so a slot
	 * the caller leaves untouched (a static without an initializer, say) reads as
	 * a null value. Keep that: zero the fresh slot. */
	SyZero(pObj,sizeof(ph7_value));
	return pObj;
}
/* Forward declaration */
/* Forward declarations for Fiber C functions */
/* Forward declarations for Fiber/Generator infrastructure */
/* Forward declarations for Generator helpers and C functions */
/*
 * Built-in classes/interfaces and some functions that cannot be implemented
 * directly as foreign functions.
 */

/*
 * Initialize a freshly allocated PH7 Virtual Machine so that we can
 * start compiling the target PHP program.
 */
/* Forward declaration */
static sxi32 VmRegisterSpecialFunction(ph7_vm *pVm);
PH7_PRIVATE sxi32 PH7_VmInit(
	 ph7_vm *pVm, /* Initialize this */
	 ph7 *pEngine /* Master engine */
	 )
{
	ph7_value *pObj;
	sxi32 rc;
	/* Zero the structure */
	SyZero(pVm,sizeof(ph7_vm));
	/* Initialize VM fields */
	pVm->pEngine = &(*pEngine);
	pVm->bGcEnabled = 1; /* php default: the cycle collector is enabled */
#ifdef PH7_ENABLE_PCRE
	/* php's pcre.* defaults */
	pVm->iPcreBacktrackLimit = 1000000;
	pVm->iPcreRecursionLimit = 100000;
	pVm->bPcreJit = 1;
#endif
	PH7_GcInit(&(*pVm));
	SySetInit(&pVm->aDeadClosure,&pVm->sAllocator,sizeof(ph7_vm_func *));
	SySetInit(&pVm->aAnonTpl,&pVm->sAllocator,sizeof(ph7_vm_func *));
	SySetInit(&pVm->aListSrcFree,&pVm->sAllocator,sizeof(char *));
	/* php CLI diagnostic-stream defaults: display_errors off (program stdout stays
	 * clean), log_errors on (the log copy goes to stderr). -d/-c and ini_set()
	 * override these; bErrReport is the separate master gate installed by the CLI. */
	pVm->iDisplayErrors = PH7_DISPLAY_ERRORS_OFF;
	pVm->bLogErrors = 1;
	/* php's own default; its CLI turns it off before reading php.ini, and so
	 * does this one's (phl.c). */
	pVm->bHtmlErrors = 1;
	/* mbstring's substitute character, php's default (the internal encoding
	 * beside it is UTF-8, which is the zero the struct already holds) */
	pVm->iMbSubstitute = '?';
	SyMemBackendInitFromParent(&pVm->sAllocator,&pEngine->sAllocator);
	/* Instructions containers */
	SySetInit(&pVm->aByteCode,&pVm->sAllocator,sizeof(VmInstr));
	SySetAlloc(&pVm->aByteCode,0xFF);
	pVm->pByteContainer = &pVm->aByteCode;
	/* Object containers */
	rc = VmMemPoolInit(&pVm->aMemObj,&pVm->sAllocator);
	if( rc != SXRET_OK ){
		return rc;
	}
	/* Argument-unpacking key capture (see VmSpreadRun/VmSpreadKey in vm.c) */
	SySetInit(&pVm->aSpreadRun,&pVm->sAllocator,sizeof(VmSpreadRun));
	SySetInit(&pVm->aSpreadKey,&pVm->sAllocator,sizeof(VmSpreadKey));
	SyBlobInit(&pVm->sSpreadKeyBlob,&pVm->sAllocator);
	SySetInit(&pVm->aEffArgName,&pVm->sAllocator,sizeof(SyString));
	SySetInit(&pVm->aEffArgRun,&pVm->sAllocator,sizeof(sxu32));
	SySetInit(&pVm->aFreeObjId,&pVm->sAllocator,sizeof(sxu32));
	SySetInit(&pVm->aNewObjId,&pVm->sAllocator,sizeof(VmNewObjId));
	SySetInit(&pVm->aMainCvSrc,&pVm->sAllocator,sizeof(VmCvSrc));
	SyHashInit(&pVm->hMainCvRank,&pVm->sAllocator,0,0);
	/* Virtual machine internal containers */
	SyBlobInit(&pVm->sConsumer,&pVm->sAllocator);
	SyBlobInit(&pVm->sWorker,&pVm->sAllocator);
	SyBlobInit(&pVm->sLastErrMsg,&pVm->sAllocator);
	SyBlobInit(&pVm->sLastErrFile,&pVm->sAllocator);
	/* The http:// wrapper's last response headers (see PH7_HttpPublishHeaders). */
	SyBlobInit(&pVm->sHttpRespHdrs,&pVm->sAllocator);
	SySetInit(&pVm->aLitObj,&pVm->sAllocator,sizeof(ph7_value));
	SySetAlloc(&pVm->aLitObj,0xFF);
	/* php FUNCTION names are case-insensitive — `STRLEN("x")`, `MyFn()` and
	 * `is_callable('STRLEN')` all resolve, and `function myFn(){} function MYFN(){}` is a
	 * redeclaration — so both function tables hash and compare case-INSENSITIVELY, exactly
	 * like hClass/hMethod below. Every lookup site (OP_CALL, function_exists, is_callable,
	 * string/array callables, Reflection, the redeclare guards) goes through SyHashGet, so
	 * this one pair of comparators covers them all. The stored KEY keeps the declared
	 * spelling, which is what `__FUNCTION__` and ReflectionFunction::getName() report.
	 * (Only the constant tables stay byte-exact: php constants ARE case-sensitive.) */
	SyHashInit(&pVm->hHostFunction,&pVm->sAllocator,SyStrHash,SyStrnmicmp);
	SyHashInit(&pVm->hFunction,&pVm->sAllocator,SyStrHash,SyStrnmicmp);
	/* 0 means "this call site has never been screened", so the first generation is 1. */
	pVm->nCallableGen = 1;
	pVm->nConstGen = 1; /* likewise for a PH7_OP_LOADC site (PH7_VmConstSiteAnswer) */
	SyHashInit(&pVm->hClass,&pVm->sAllocator,SyStrHash,SyStrnmicmp);
	SyHashInit(&pVm->hConstant,&pVm->sAllocator,0,0);
	SyHashInit(&pVm->hSuper,&pVm->sAllocator,0,0);
	SyZero(pVm->aSuperFirst,sizeof(pVm->aSuperFirst));
	SyHashInit(&pVm->hPDO,&pVm->sAllocator,0,0);
	SySetInit(&pVm->aCallSite,&pVm->sAllocator,sizeof(VmCallSite));
	SyHashInit(&pVm->hCallName,&pVm->sAllocator,0,0);
	SySetInit(&pVm->aUnitDecl,&pVm->sAllocator,sizeof(VmUnitDecl));
	SySetInit(&pVm->aHiddenClass,&pVm->sAllocator,sizeof(ph7_class *));
	pVm->bUnitDecl = 0;
	pVm->nFreeCallSite = 0;
	SySetInit(&pVm->aSelf,&pVm->sAllocator,sizeof(ph7_class *));
	SySetInit(&pVm->aShutdown,&pVm->sAllocator,sizeof(VmShutdownCB));
	SySetInit(&pVm->aTick,&pVm->sAllocator,sizeof(VmTickCB));
	SySetInit(&pVm->aIniCli,&pVm->sAllocator,sizeof(VmIniEntry));
	SySetInit(&pVm->aIniTab,&pVm->sAllocator,sizeof(VmIniSlot));
	SySetInit(&pVm->aPersistSock,&pVm->sAllocator,sizeof(VmPersistSock));
	pVm->bIniSeeded = 0;
	pVm->pGettext = 0;   /* ext/gettext binds its first domain lazily */
	pVm->pPcntl = 0;     /* ext/pcntl allocates its handler table on the first call */
	pVm->pSyslog = 0;    /* openlog() allocates the prefix it has to keep alive */
	pVm->iPosixErr = 0;  /* ext/posix has seen no failure yet */
	pVm->iSessStatus = 1; /* PHP_SESSION_NONE */
	pVm->nSessHeldIdx = SXU32_HIGH;
	PH7_MemObjInit(&(*pVm),&pVm->sSessHandler);
	SyBlobInit(&pVm->sSessData,&pVm->sAllocator);
	SyBlobInit(&pVm->sSessId,&pVm->sAllocator);
	SyBlobInit(&pVm->sSessName,&pVm->sAllocator);
	SyBlobInit(&pVm->sSessPath,&pVm->sAllocator);
	SyBlobInit(&pVm->sErrLogPath,&pVm->sAllocator);
	SyBlobInit(&pVm->sOpenBasedir,&pVm->sAllocator);
	SyBlobInit(&pVm->sMaxMemLimit,&pVm->sAllocator);
	SyBlobInit(&pVm->sBasedirName,&pVm->sAllocator);
	SyBlobInit(&pVm->sMainDefer,&pVm->sAllocator);
	SyBlobInit(&pVm->sUwrapOpened,&pVm->sAllocator);
	SyBlobInit(&pVm->aStatCacheKey[0],&pVm->sAllocator);
	SyBlobInit(&pVm->aStatCacheKey[1],&pVm->sAllocator);
	pVm->aStatCacheEpoch[0] = pVm->aStatCacheEpoch[1] = 0;
	SyBlobInit(&pVm->sOutStartFile,&pVm->sAllocator);
	PH7_MemObjInit(&(*pVm),&pVm->sHeaderCb);
	SyBlobInit(&pVm->sStatusLine,&pVm->sAllocator);
	SyBlobInit(&pVm->sSapiMimeType,&pVm->sAllocator);
	pVm->iPrecision = 14;
	pVm->iSerialPrecision = -1;
	SyBlobInit(&pVm->sDefaultType,&pVm->sAllocator);
	SyBlobInit(&pVm->sSessStartFile,&pVm->sAllocator);
	SyBlobInit(&pVm->sIniStartup,&pVm->sAllocator);
	SyBlobInit(&pVm->sBrowscap,&pVm->sAllocator);
	SyBlobInit(&pVm->sHttpBody,&pVm->sAllocator);
	SyBlobInit(&pVm->sHttpCType,&pVm->sAllocator);
	SyBlobAppend(&pVm->sSessName,"PHPSESSID",sizeof("PHPSESSID")-1);
	SySetInit(&pVm->aAutoload,&pVm->sAllocator,sizeof(VmAutoloadCB));
	SyBlobInit(&pVm->sAutoloadExt,&pVm->sAllocator);
	SyBlobAppend(&pVm->sAutoloadExt,PH7_SPL_AUTOLOAD_EXT,sizeof(PH7_SPL_AUTOLOAD_EXT)-1);
	SyHashInit(&pVm->hAutoloadActive,&pVm->sAllocator,0,0);
	SyHashInit(&pVm->hInternName,&pVm->sAllocator,0,0);
	SyHashInit(&pVm->hLazy,&pVm->sAllocator,0,0);
	SyHashInit(&pVm->hWeakCell,&pVm->sAllocator,0,0);
	SySetInit(&pVm->aWeakMap,&pVm->sAllocator,sizeof(ph7_class_instance *));
	SyHashInit(&pVm->hDirHandle,&pVm->sAllocator,0,0);
	SyHashInit(&pVm->hTypedSlot,&pVm->sAllocator,0,0);
	SyHashInit(&pVm->hResourceId,&pVm->sAllocator,0,0);
	pVm->nResourceIdNext = PH7_RES_ID_FIRST;
	SySetInit(&pVm->aException,&pVm->sAllocator,sizeof(ph7_exception *));
	SySetInit(&pVm->aMagicGuard,&pVm->sAllocator,sizeof(VmMagicGuard));
	SySetInit(&pVm->aShutClose,&pVm->sAllocator,sizeof(io_private *));
	pVm->pMagicSetThis = 0;
	SyBlobInit(&pVm->sMagicSetName,&pVm->sAllocator);
	pVm->pHookSetThis = 0;
	pVm->pHookSetAttr = 0;
	SySetInit(&pVm->aHookRmw,&pVm->sAllocator,sizeof(VmHookRmw));
	pVm->pMagicCallThis = 0;
	pVm->pMagicCallClass = 0;
	pVm->pMagicCallLsb = 0;
	SyBlobInit(&pVm->sMagicCallName,&pVm->sAllocator);
	pVm->pIdleCallFrames = 0;
	SyZero(pVm->apIdleOperandStack,sizeof(pVm->apIdleOperandStack));
	pVm->nIdleOperandStacks = 0;
	pVm->nIdleOperandSlots = 0;
	pVm->pIdleStackNodes = 0;
	SySetInit(&pVm->aFinallyAction,&pVm->sAllocator,sizeof(VmFinallyAction));
	pVm->bInlineTryCatch = 1; /* ROOT C: enable inline generator try/catch/finally */
	pVm->pPendingException = 0;
	pVm->pInflightException = 0;
	pVm->nInflightExcBase = 0;
	VmClearResumeTarget(&(*pVm));
	pVm->nBoundaryRc = 0;
	PH7_CmpRefusalClear(&(*pVm));
	pVm->pConstEvalClass = 0;
	pVm->nConstEvalDepth = 0;
	pVm->pConstCycleAttr = 0;
	pVm->pConstCycleClass = 0;
	SySetReset(&pVm->aMagicGuard);
	if( pVm->pMagicSetThis ){
		PH7_ClassInstanceUnref(pVm->pMagicSetThis);
		pVm->pMagicSetThis = 0;
	}
	SyBlobRelease(&pVm->sMagicSetName);
	if( pVm->pHookSetThis ){
		PH7_ClassInstanceUnref(pVm->pHookSetThis);
		pVm->pHookSetThis = 0;
	}
	pVm->pHookSetAttr = 0;
	if( pVm->pMagicCallThis ){
		PH7_ClassInstanceUnref(pVm->pMagicCallThis);
		pVm->pMagicCallThis = 0;
	}
	pVm->pMagicCallClass = 0;
	pVm->pMagicCallLsb = 0;
	SyBlobRelease(&pVm->sMagicCallName);
	/* Configuration containers */
	SySetInit(&pVm->aFiles,&pVm->sAllocator,sizeof(SyString));
	SyBlobInit(&pVm->sHaltFiles,&pVm->sAllocator);
	SySetInit(&pVm->aIncFrame,&pVm->sAllocator,sizeof(VmIncFrame));
	SyBlobInit(&pVm->sReflectConstName,&pVm->sAllocator);
	SySetInit(&pVm->aPaths,&pVm->sAllocator,sizeof(SyString));
	SySetInit(&pVm->aIncluded,&pVm->sAllocator,sizeof(SyString));
	SySetInit(&pVm->aEvalFile,&pVm->sAllocator,sizeof(SyString));
	SySetInit(&pVm->aOB,&pVm->sAllocator,sizeof(VmObEntry));
	SySetInit(&pVm->aResponseHeaders,&pVm->sAllocator,sizeof(VmResponseHeader));
	/* 0 is php's "no code set": a CLI run reads FALSE until something sets
	 * one, and a request-driven run is put at 200 when the request arrives. */
	pVm->iResponseStatus = 0;
	SyBlobReset(&pVm->sStatusLine);
	SyBlobReset(&pVm->sSapiMimeType);
	pVm->bContentTypeSet = 0;
	pVm->bHeadersSent = 0;
	pVm->bProgramSentHeaders = 0;
	SyBlobReset(&pVm->sOutStartFile);
	pVm->nOutStartLine = 0;
	if( pVm->bHeaderCb ){
		PH7_MemObjRelease(&pVm->sHeaderCb);
		pVm->bHeaderCb = 0;
	}
	SyBlobReset(&pVm->sSessStartFile);
	pVm->nSessStartLine = 0;
	SySetInit(&pVm->aIOstream,&pVm->sAllocator,sizeof(ph7_io_stream *));
	SySetInit(&pVm->aSuppressedIo,&pVm->sAllocator,sizeof(ph7_io_stream *));
	/* Error callbacks containers */
	PH7_MemObjInit(&(*pVm),&pVm->sExceptionCB);
	PH7_MemObjInit(&(*pVm),&pVm->sErrCB);
	/* php's user_error_handler_error_reporting starts at 0, not E_ALL: the level
	 * travels apart from the handler, and a restore that pops the very first entry
	 * brings this 0 back (see VmHandlerPop). */
	pVm->iErrCBLevels = 0;
	SySetInit(&pVm->aExceptionCBSaved,&pVm->sAllocator,sizeof(VmHandlerSlot));
	SySetInit(&pVm->aErrCBSaved,&pVm->sAllocator,sizeof(VmHandlerSlot));
	PH7_MemObjInit(&(*pVm),&pVm->sAssertCallback);
	/* Recursion policy. PHP call depth is heap-bound since
	 * the iterative executor, so the host default is UNBOUNDED (0) — real PHP runs
	 * deep userland recursion until memory_limit, and so must PHL; an embedder opts
	 * back into a cap via PH7_VM_CONFIG_RECURSION_DEPTH. What still needs guarding
	 * is NATIVE VmByteCodeExec nesting (eval/include towers, coroutine-resume
	 * chains, self-recursive C->PHP callbacks) — sized to the platform stack. */
#if defined(__WINNT__) || defined(__UNIXES__)
	pVm->nMaxDepth = 0;         /* host: unbounded PHP call depth (memory-bound) */
	pVm->nMaxNativeDepth = 256; /* host: proven the safe ceiling under ASan (the
	                             * usort-in-comparator path overflows at 1024) */
#else
	/* Small-stack embedders (e.g. ESP32 16 KB task, 8 MB PSRAM): PHP recursion is
	 * iterative/heap-bound, but a tiny device still wants a runaway-recursion
	 * bound, so keep a PHP-depth default here (~3.5 KB/frame × 512 ≈ 1.8 MB PSRAM
	 * at max depth). The embedder tunes both via config verbs. */
	pVm->nMaxDepth = 512;
	pVm->nMaxNativeDepth = 16;
#endif
	/* Default assertion flags: zend.assertions defaults to -1 on the php CLI, so
	 * assert() is compiled out (a no-op) unless -d zend.assertions=1 turns it on.
	 * ASSERT_ACTIVE (PH7_ASSERT_DISABLE) stays independently enabled, matching php. */
	pVm->iAssertFlags = PH7_ASSERT_ZEND_OFF|PH7_ASSERT_ZEND_GONE;
	/* JSON return status */
	pVm->json_rc = JSON_ERROR_NONE;
	/* PRNG context */
	SyRandomnessInit(&pVm->sPrng,0,0);
	/* MT19937 is seeded lazily on the first rand()/mt_rand() draw (or eagerly by
	 * srand()/mt_srand()), matching PHP's auto-seed-on-first-use behavior. */
	pVm->mtSeeded = FALSE;
	/* Install the null constant */
	pObj = PH7_ReserveConstObj(&(*pVm),0);
	if( pObj == 0 ){
		rc = SXERR_MEM;
		goto Err;
	}
	PH7_MemObjInit(pVm,pObj);
	/* Install the boolean TRUE constant */
	pObj = PH7_ReserveConstObj(&(*pVm),0);
	if( pObj == 0 ){
		rc = SXERR_MEM;
		goto Err;
	}
	PH7_MemObjInitFromBool(pVm,pObj,1);
	/* Install the boolean FALSE constant */
	pObj = PH7_ReserveConstObj(&(*pVm),0);
	if( pObj == 0 ){
		rc = SXERR_MEM;
		goto Err;
	}
	PH7_MemObjInitFromBool(pVm,pObj,0);
	/* Install a shared empty string constant so that every "" literal can
	 * reuse the same slot rather than allocating a new one.
	 * This mirrors the NULL/TRUE/FALSE handling above. */
	pObj = PH7_ReserveConstObj(&(*pVm),&pVm->nEmptyStringIdx);
	if( pObj == 0 ){
		rc = SXERR_MEM;
		goto Err;
	}
	PH7_MemObjInitFromString(pVm,pObj,0);
	/* Allocate the reference table. It belongs to VM INIT rather than to
	 * PH7_VmMakeReady because the COMPILER now runs bytecode of its own: the
	 * constant-expression evaluation behind a declaration message
	 * (PH7_VmEvalConstExpr) builds the array a parameter defaults to, and every
	 * hashmap insert installs a reference-table entry. (While the table was a
	 * HASH, an unallocated one made that lookup index `apRefObj[hash & (0 - 1)]`
	 * and segfaulted the compiler; the slot-indexed table answers "no record"
	 * for an out-of-range index instead, so this is now a head start rather than
	 * the thing standing between the compiler and a crash.) */
	pVm->nRefSize = 0x10;
	pVm->apRefObj = (void **)SyMemBackendAlloc(&pVm->sAllocator,sizeof(void *) * pVm->nRefSize);
	if( pVm->apRefObj == 0 ){
		rc = SXERR_MEM;
		goto Err;
	}
	/* Zero the reference table */
	SyZero(pVm->apRefObj,sizeof(void *) * pVm->nRefSize);
	/* Create the global frame */
	rc = VmEnterFrame(&(*pVm),0,0,0);
	if( rc != SXRET_OK ){
		goto Err;
	}
	/* Initialize the code generator */
	rc = PH7_InitCodeGenerator(pVm,pEngine->xConf.xErr,pEngine->xConf.pErrData);
	if( rc != SXRET_OK ){
		goto Err;
	}
	/* VM correctly initialized,set the magic number */
	pVm->nMagic = PH7_VM_INIT;
	/* Classes/functions defined by the embedded builtin chunks below are
	 * flagged INTERNAL (Reflection: isInternal() true, getFileName() false). */
	pVm->bCompilingBuiltin = 1;
	/* Compile the built-in class library (vm_builtin_lib.c owns the chunk) */
	PH7_VmInstallBuiltinLib(&(*pVm));
	/* bCompilingBuiltin stays set until the Reflection library below has
	 * compiled — its classes are internal too. */
	/* Cache built-in interface pointers used on hot dispatch paths */
	pVm->pArrayAccessClass = PH7_VmExtractClass(pVm,"ArrayAccess",sizeof("ArrayAccess")-1,0,0);
	pVm->pCountableClass   = PH7_VmExtractClass(pVm,"Countable",sizeof("Countable")-1,0,0);
	pVm->pStringableClass  = PH7_VmExtractClass(pVm,"Stringable",sizeof("Stringable")-1,0,0);
	pVm->pJsonSerializableClass = PH7_VmExtractClass(pVm,"JsonSerializable",sizeof("JsonSerializable")-1,0,0);
	pVm->pTraversableClass = PH7_VmExtractClass(pVm,"Traversable",sizeof("Traversable")-1,0,0);
	/* Initialize null-coalesce-assign scratch slot */
	pVm->pCoalesceObj = 0;
	pVm->bCoalesceArmed = 0;
	PH7_MemObjInit(pVm,&pVm->sCoalesceKey);
	/* Declare Fiber -- class, private slots and every method are C now, so it does
	 * not exist until this runs. Cache the pointer only AFTER: a NULL cache here
	 * segfaults the first `new Fiber`. */
	PH7_VmInstallFiberNative(&(*pVm));
	pVm->pFiberClass = PH7_VmExtractClass(pVm,"Fiber",5,0,0);
	/* Declare Closure -- class, the three hidden engine slots and all five methods
	 * are C now, so it does not exist until this runs. Cache the pointer only AFTER
	 * (rule 2): every closure created by the engine is an instance of it, and a NULL
	 * cache is a segfault on the first one. Its no-serialize rule rides the spec
	 * rather than being stamped on afterwards. */
	PH7_VmInstallClosureNative(&(*pVm));
	pVm->pClosureClass = PH7_VmExtractClass(pVm,"Closure",7,0,0);
	pVm->pClosureThis = 0; /* transient bound-$this slot, consumed per call */
	pVm->pClosureScope = 0; /* transient bound-scope slot, consumed per call */
	pVm->pCallClosure = 0;
	SyZero(pVm->apFilterIn,sizeof(pVm->apFilterIn)); /* the pool they lived in is going */
	pVm->nSessHeldIdx = SXU32_HIGH;
	pVm->bClosureUnbound = 0;
	pVm->pClosureMethodCls = 0;
	/* Cache the stdClass pointer ((object) cast target + dynamic-property owner) */
	pVm->pStdClass = PH7_VmExtractClass(pVm,"stdClass",sizeof("stdClass")-1,0,0);
	/* ... and unserialize()'s incomplete-object carrier, declared beside it. */
	pVm->pIncClass = PH7_VmExtractClass(pVm,"__PHP_Incomplete_Class",
		sizeof("__PHP_Incomplete_Class")-1,0,0);
	/* Declare Generator, THEN cache the pointer -- it no longer exists until the
	 * native install creates it, and a NULL cache here segfaults the first `yield`.
	 * Iterator must already be compiled: the install attaches `implements Iterator`
	 * after the methods, which is why the class cannot live in the chunk. */
	PH7_VmInstallGeneratorNative(&(*pVm));
	pVm->pGeneratorClass = PH7_VmExtractClass(pVm,"Generator",9,0,0);
	/* InternalIterator: what a native IteratorAggregate answers where the PHP it
	 * replaced returned a Generator. Declared before the subsystems that hand one
	 * out (DatePeriod, WeakMap); Iterator comes from the builtin lib chunk above. */
	PH7_VmInstallNativeIterator(&(*pVm));
	/* Install the Reflection library (embedded classes + __reflect_* thunks).
	 * Still inside the bCompilingBuiltin window so its classes are flagged
	 * internal; the Traversable pointer above must already be cached. */
	PH7_VmInstallReflection(&(*pVm));
	PH7_VmInstallDateTime(&(*pVm));
	PH7_VmInstallSpl(&(*pVm));
#ifndef PH7_DISABLE_HASH_FUNC
	PH7_VmInstallHashContext(&(*pVm));
#endif
#ifndef PH7_DISABLE_DISK_IO
	/* php_user_filter and StreamBucket: the classes stream_filter_register()
	 * builds its filters out of. */
	PH7_VmInstallStreamFilter(&(*pVm));
#endif
	PH7_VmInstallTokenizer(&(*pVm));
#ifndef PH7_DISABLE_BUILTIN_FUNC
	/* php 8.4's RoundingMode, round()'s declared third argument. It rides the
	 * builtin guard because round() -- and bcround() -- do: a build with no
	 * consumer for the symbol does not ship the symbol. */
	PH7_VmInstallRoundingMode(&(*pVm));
	/* Pcntl\QosClass: php registers this pure enum on every platform, even the
	 * ones whose build has no function that reads it. */
	PH7_VmInstallPcntl(&(*pVm));
	/* BcMath\Number: after RoundingMode, whose cases its round() reads. */
	PH7_VmInstallBcMath(&(*pVm));
	/* php's ext/random object surface. It rides the builtin guard for the same
	 * reason bcmath does: the tiny build ships no consumer for it. */
	PH7_VmInstallRandom(&(*pVm));
	/* php 8.5's ext/uri: Uri\Rfc3986\Uri and its exceptions (builtin guard too) */
	PH7_VmInstallUri(&(*pVm));
	/* php's ext/fileinfo: the finfo class. It rides the builtin guard with the
	 * two above -- the tiny build ships none of its six functions. */
	PH7_VmInstallFileinfo(&(*pVm));
	/* ext/phar stands on SPL's directory iterators (a Phar IS one) and on
	 * ext/zlib for a compressed entry, so it mounts after both. */
	PH7_VmInstallPhar(&(*pVm));
#endif
	PH7_VmInstallSession(&(*pVm));
	PH7_VmInstallIni(&(*pVm));
	PH7_RegisterPsTitleFunctions(&(*pVm));
#ifdef PH7_ENABLE_LIBXML
	/* libxml2-backed surfaces: shared plumbing first, then the ext/xml push
	 * parser and the DOM and XMLWriter class libraries that build on it. */
	PH7_VmInstallLibxml(&(*pVm));
	PH7_VmInstallXml(&(*pVm));
	PH7_VmInstallDom(&(*pVm));
	PH7_VmInstallXmlWriter(&(*pVm));
	/* ext/simplexml stands on ext/dom's document shells and hands nodes back to
	 * it (dom_import_simplexml), so it mounts after DOMDocument exists. */
	PH7_VmInstallSimpleXml(&(*pVm));
#endif
#ifdef PH7_ENABLE_SQLITE
	/* ext/pdo's class library first: `Pdo\Sqlite` extends PDO, so the driver's
	 * installer needs the parent already mounted. */
	PH7_VmInstallPdo(&(*pVm));
	PH7_VmInstallPdoSqlite(&(*pVm));
	/* ext/sqlite3: php's other sqlite surface, independent of both. */
	PH7_VmInstallSqlite3(&(*pVm));
#endif
#ifdef PH7_ENABLE_CURL
	/* ext/curl: the libcurl binding. */
	PH7_VmInstallCurl(&(*pVm));
#endif
#if defined(PH7_ENABLE_NET) && !defined(PH7_DISABLE_BUILTIN_FUNC)
	/* ext/sockets: the Socket/AddressInfo handle classes and php's BSD socket
	 * API over the descriptors net.c already drives for the stream wrappers. */
	{
		const ph7_builtin_func *aSock;
		sxu32 nSock = 0,n;
		PH7_VmInstallSockets(&(*pVm));
		aSock = PH7_SocketsFuncTable(&nSock);
		for( n = 0 ; n < nSock ; ++n ){
			ph7_create_function(&(*pVm),aSock[n].zName,aSock[n].xFunc,pVm);
		}
	}
#endif
#ifdef PH7_ENABLE_OPENSSL
	/* ext/openssl: the three opaque handle classes and the extension's own
	 * functions, in two units -- the library-wide/cipher half and the
	 * certificate half. */
	{
		const ph7_builtin_func *aSsl;
		sxu32 nSsl = 0,n;
		PH7_VmInstallOpenSsl(&(*pVm));
		aSsl = PH7_OpenSslFuncTable(&nSsl);
		for( n = 0 ; n < nSsl ; ++n ){
			ph7_create_function(&(*pVm),aSsl[n].zName,aSsl[n].xFunc,pVm);
		}
		aSsl = PH7_OpenSslX509FuncTable(&nSsl);
		for( n = 0 ; n < nSsl ; ++n ){
			ph7_create_function(&(*pVm),aSsl[n].zName,aSsl[n].xFunc,pVm);
		}
	}
#endif
#ifdef PH7_ENABLE_ZLIB
	/* ext/zlib: the two context classes and the extension's own functions.
	 * Its gz* handle verbs are aliases registered beside the stream functions
	 * they are (vfs.c), and its device beside the other wrappers. */
	{
		const ph7_builtin_func *aZlib;
		sxu32 nZlib = 0,n;
		PH7_VmInstallZlib(&(*pVm));
		aZlib = PH7_ZlibFuncTable(&nZlib);
		for( n = 0 ; n < nZlib ; ++n ){
			ph7_create_function(&(*pVm),aZlib[n].zName,aZlib[n].xFunc,pVm);
		}
	}
	/* ext/zip: the ZipArchive class and the ten deprecated procedural verbs.
	 * It stands ON ext/zlib -- a deflated member is the format's normal case,
	 * and php's own build requires the library for the same reason -- so it
	 * mounts inside that guard and after it. */
	{
		const ph7_builtin_func *aZip;
		sxu32 nZip = 0,n;
		PH7_VmInstallZip(&(*pVm));
		aZip = PH7_ZipFuncTable(&nZip);
		for( n = 0 ; n < nZip ; ++n ){
			ph7_create_function(&(*pVm),aZip[n].zName,aZip[n].xFunc,pVm);
		}
	}
#endif
	/* Every class is mounted: mark the ones php gives their own create_object */
	PH7_VmMarkCtorStateClasses(&(*pVm));
	/* Register the C builtins, LAST so that the order every name was inserted in
	 * is the order it was inserted in when these ran from PH7_VmMakeReady -- a hash
	 * walk is reverse-insertion, and get_defined_functions() and Reflection's
	 * extension surfaces both read one.
	 *
	 * They run HERE, and not after compilation as they used to, because the
	 * declaration guard has to be able to see them: a program is compiled between
	 * VM init and PH7_VmMakeReady, and `function strlen(){}` in it silently WON
	 * while the ~650 core names arrived too late to be found. php has its whole
	 * internal function table before it compiles anything, and now so does this.
	 * Nothing else the compiler does reads hHostFunction.
	 *
	 * What still belongs to PH7_VmMakeReady is everything STAMPED on top of these
	 * registrations -- arity, signatures, the deprecation marks and the
	 * language-construct mark -- which needs every extension's own pass to have run
	 * first, and the constants, which a compile-time constant expression resolves
	 * through its own table. */
	rc = VmRegisterSpecialFunction(&(*pVm));
	if( rc != SXRET_OK ){
		goto Err;
	}
	PH7_RegisterBuiltInFunction(&(*pVm));
	PH7_RegisterHttpResponseFunctions(&(*pVm));
#ifdef PH7_ENABLE_PCRE
	PH7_RegisterPcreFunctions(&(*pVm));
#endif
	/* The engine's constants too: php has them before it compiles anything, so a
	 * class name (`new (M_PI)`) or a default the compiler judges can name one. */
	/* Register built-in constants [i.e: PHP_EOL, PHP_OS...] */
	PH7_RegisterBuiltInConstant(&(*pVm));
	/* Register the tokenizer T_* / TOKEN_PARSE constants */
	PH7_RegisterTokenizerConstants(&(*pVm));
	/* Register ext/pcntl's signal, priority and namespace constants (none of
	 * which exist on Windows, where php builds no ext/pcntl either) */
	PH7_RegisterPcntlConstants(&(*pVm));
	/* Register the LOG_* constants ext/standard's syslog trio reads */
	PH7_RegisterSyslogConstants(&(*pVm));
	/* Register nl_langinfo()'s item constants (not on Windows, as in php) */
	PH7_RegisterLanginfoConstants(&(*pVm));
#if defined(PH7_ENABLE_NET) && !defined(PH7_DISABLE_BUILTIN_FUNC)
	/* Register ext/sockets' AF_, SOCK_, SO_ and SOCKET_E family. php builds this
	 * extension on every platform, so unlike pcntl's these are not #ifdef'd
	 * away on Windows -- only the names that platform has no macro for are. */
	PH7_RegisterSocketsConstants(&(*pVm));
	/* ...and ext/standard's DNS_* record-type bits */
	PH7_RegisterDnsConstants(&(*pVm));
#endif
#ifdef PH7_ENABLE_PCRE
	/* Register PCRE constants [i.e: PREG_SPLIT_NO_EMPTY, PREG_PATTERN_ORDER, etc.] */
	PH7_RegisterPcreConstants(&(*pVm));
#endif
#ifdef PH7_ENABLE_LIBXML
	/* Register the LIBXML_* / XML_*_NODE constants */
	PH7_RegisterLibxmlConstants(&(*pVm));
#endif
#ifdef PH7_ENABLE_CURL
	/* Register the CURLOPT_* / CURLINFO_* / CURLE_* family */
	PH7_RegisterCurlConstants(&(*pVm));
#endif
	pVm->bCompilingBuiltin = 0;
	/* Reset the code generator */
	PH7_ResetCodeGenerator(&(*pVm),pEngine->xConf.xErr,pEngine->xConf.pErrData);
	return SXRET_OK;
Err:
	SyMemBackendRelease(&pVm->sAllocator);
	return rc;
}
/*
 * Default VM output consumer callback.That is,all VM output is redirected to this
 * routine which store the output in an internal blob.
 * The output can be extracted later after program execution [ph7_vm_exec()] via
 * the [ph7_vm_config()] interface with a configuration verb set to
 * PH7_VM_CONFIG_EXTRACT_OUTPUT.
 * Refer to the official docurmentation for additional information.
 * Note that for performance reason it's preferable to install a VM output
 * consumer callback via (PH7_VM_CONFIG_OUTPUT) rather than waiting for the VM
 * to finish executing and extracting the output.
 */
PH7_PRIVATE sxi32 PH7_VmBlobConsumer(
	const void *pOut,   /* VM Generated output*/
	unsigned int nLen,  /* Generated output length */
	void *pUserData     /* User private data */
	)
{
	 sxi32 rc;
	 /* Store the output in an internal BLOB */
	 rc = SyBlobAppend((SyBlob *)pUserData,pOut,nLen);
	 return rc;
}
/*
 * WHERE the response body began -- the file and the line php names in every
 * headers-already-sent diagnostic and hands back through headers_sent()'s two
 * by-ref out-params. Answers 0 while nothing has been emitted, which is php's
 * "" and 0 rather than a missing answer.
 */
PH7_PRIVATE int PH7_VmOutputOrigin(ph7_vm *pVm,SyString *pFile,sxu32 *pnLine)
{
	if( pFile ){
		SyStringInitFromBuf(pFile,(const char *)SyBlobData(&pVm->sOutStartFile),
			SyBlobLength(&pVm->sOutStartFile));
	}
	if( pnLine ){
		*pnLine = pVm->nOutStartLine;
	}
	return SyBlobLength(&pVm->sOutStartFile) > 0;
}
/*
 * WHERE the active session was started, which is the other half php names --
 * a session directive refused because a session is ACTIVE points at the
 * session_start() that opened it.
 */
PH7_PRIVATE int PH7_VmSessionOrigin(ph7_vm *pVm,SyString *pFile,sxu32 *pnLine)
{
	if( pFile ){
		SyStringInitFromBuf(pFile,(const char *)SyBlobData(&pVm->sSessStartFile),
			SyBlobLength(&pVm->sSessStartFile));
	}
	if( pnLine ){
		*pnLine = pVm->nSessStartLine;
	}
	return SyBlobLength(&pVm->sSessStartFile) > 0;
}
/*
 * php's provenance clause, appended to a session refusal: a session that is
 * ACTIVE points at the session_start() that opened it, and a response that has
 * already begun points at the output. Appends nothing when the place is not
 * known, which is the message php prints for a session no script started.
 */
PH7_PRIVATE void PH7_VmAppendWhere(ph7_vm *pVm,SyBlob *pMsg,int bSessionActive)
{
	SyString sFile;
	sxu32 nLine = 0;
	char zTail[64];
	int bHave = bSessionActive ? PH7_VmSessionOrigin(pVm,&sFile,&nLine)
	                           : PH7_VmOutputOrigin(pVm,&sFile,&nLine);
	if( !bHave ){
		if( bSessionActive && PH7_VmIniGetBool(pVm,"session.auto_start",0) ){
			/* No script started it: php's session.auto_start one. */
			SyBlobAppend(pMsg," (session started automatically)",
				sizeof(" (session started automatically)")-1);
		}
		return;
	}
	{
		const char *zOpen = bSessionActive ? " (started from " : " (sent from ";
		SyBlobAppend(pMsg,zOpen,(sxu32)SyStrlen(zOpen));
	}
	SyBlobAppend(pMsg,sFile.zString,sFile.nByte);
	SyBufferFormat(zTail,sizeof(zTail)," on line %u)",nLine);
	SyBlobAppend(pMsg,zTail,(sxu32)SyStrlen(zTail));
}
/*
 * Record where the session now going ACTIVE was started.
 */
PH7_PRIVATE void PH7_VmSetSessionOrigin(ph7_vm *pVm)
{
	SyString *pFile = (SyString *)SySetPeek(&pVm->aFiles);
	SyBlobReset(&pVm->sSessStartFile);
	if( pFile && pFile->nByte > 0 ){
		SyBlobAppend(&pVm->sSessStartFile,pFile->zString,pFile->nByte);
	}
	pVm->nSessStartLine = pVm->nCurLine;
}
/*
 * Track output length and mark headers as sent when output reaches
 * a real external consumer (not the internal blob or OB buffer).
 */
/*
 * Output just reached xCons, the consumer under every output buffer: if that
 * is a real one, the response has begun and its headers are sent. The
 * internal blob is real too when it holds a web response: the server sends
 * it, and php -S has sent its headers by the time the first byte of the body
 * goes out. A flush out of ob_start()'s buffers lands here as well.
 */
/*
 * header_register_callback()'s callback, taken out of its slot first so it
 * runs once: php's sapi_send_headers() calls it just BEFORE the headers are
 * marked sent, so a header() inside it still goes out -- unless the callback
 * writes something first, which sends them from inside it.
 */
PH7_PRIVATE void PH7_VmRunHeaderCallback(ph7_vm *pVm)
{
	ph7_value sCb,sRet;
	if( !pVm->bHeaderCb ){
		return;
	}
	PH7_MemObjInit(pVm,&sCb);
	PH7_MemObjInit(pVm,&sRet);
	PH7_MemObjStore(&pVm->sHeaderCb,&sCb);
	PH7_MemObjRelease(&pVm->sHeaderCb);
	pVm->bHeaderCb = 0;
	pVm->bHeaderCbRunning = 1;
	{
		/* What the callback writes goes straight out: when a flush is what
		 * sends the headers, the buffer being flushed is no longer php's
		 * active one, so "[cb]" lands BEFORE the buffered bytes. */
		ProcConsumer xSaved = pVm->sVmConsumer.xConsumer;
		void *pSaved = pVm->sVmConsumer.pUserData;
		int bBypass = xSaved == VmObConsumer && pVm->sVmConsumer.xDef != 0;
		if( bBypass ){
			pVm->sVmConsumer.xConsumer = pVm->sVmConsumer.xDef;
			pVm->sVmConsumer.pUserData = pVm->sVmConsumer.pDefData;
		}
		(void)PH7_VmCallUserFunction(pVm,&sCb,0,0,&sRet);
		if( bBypass && pVm->sVmConsumer.xConsumer == pVm->sVmConsumer.xDef ){
			pVm->sVmConsumer.xConsumer = xSaved;
			pVm->sVmConsumer.pUserData = pSaved;
		}
	}
	pVm->bHeaderCbRunning = 0;
	PH7_MemObjRelease(&sRet);
	PH7_MemObjRelease(&sCb);
}
PH7_PRIVATE void PH7_VmOutputReached(ph7_vm *pVm, ProcConsumer xCons)
{
	if( !pVm->bHeadersSent && (xCons != PH7_VmBlobConsumer || pVm->bHttpContext) ){
		/* The ORIGIN of the output is recorded with the flag, once: php's
		 * four headers-sent diagnostics all name the place the response
		 * body began, and headers_sent() hands the same pair back through
		 * its two by-ref out-params. Output a header callback makes keeps the
		 * place of the output that triggered it. */
		if( !pVm->bHeaderCbRunning ){
			SyString *pFile = (SyString *)SySetPeek(&pVm->aFiles);
			SyBlobReset(&pVm->sOutStartFile);
			if( pFile && pFile->nByte > 0 ){
				SyBlobAppend(&pVm->sOutStartFile,pFile->zString,pFile->nByte);
			}
			pVm->nOutStartLine = pVm->nCurLine;
		}
		if( pVm->bHeaderCb ){
			PH7_VmRunHeaderCallback(pVm);
		}
		pVm->bHeadersSent = 1;
	}
}
PH7_PRIVATE void VmTrackOutput(ph7_vm *pVm, sxu32 nLen)
{
	ProcConsumer xCons = pVm->sVmConsumer.xConsumer;
	if( xCons != VmObConsumer ){
		pVm->nOutputLen += nLen;
		PH7_VmOutputReached(pVm,xCons);
	}
}
/*
 * Static operand-stack depth analysis.
 *
 * The safe upper bound on a body's operand-stack depth is its instruction count
 * (no instruction pushes more than one net slot), and that is what
 * VmNewOperandStack allocates by default. For DEEP recursion that over-allocates
 * badly — one operand stack per live frame, each sized to the whole body — so
 * this pass computes a TIGHT bound (typically single digits) for the common
 * shape of a recursive function, letting the OP_CALL path allocate small stacks.
 *
 * Undersizing an operand stack is a heap overflow, so the analysis is
 * conservative BY CONSTRUCTION:
 *   - Every modeled opcode uses pushmax = 1 (the engine invariant) and a popmin
 *     that never exceeds its real pop on any path (verified per handler). Over-
 *     estimating height is safe; the only unsafe direction — over-crediting a
 *     pop — makes height go negative, which triggers fallback.
 *   - A body is sized by this analysis only if EVERY instruction is in the
 *     verified modeled set (VmInstrStackEffect). Any other opcode (try/catch,
 *     yield, foreach, switch/match, spread, string/array builders, …) returns
 *     VM_STACK_UNMODELED for the whole body -> caller keeps the instruction-count
 *     bound. There is no partial/unsafe middle.
 *   - Control flow follows real edges (JMP/JZ/JNZ + the fused comparison-branch
 *     forms). An out-of-range jump, a negative height, or a height exceeding the
 *     instruction-count bound -> fallback.
 *   - VM_STACK_GUARD slack is still added by the operand-stack allocator on top
 *     of the returned depth, and the full corpus runs under ASan (which catches
 *     any undersize as a heap-buffer-overflow) as the standing validation.
 *
 * The exception-resume `pc =` reassignments inside some modeled handlers
 * (STORE/CALL/DONE/comparisons) only fire when this activation OWNS a catch
 * frame — impossible in a modeled body, since OP_LOAD_EXCEPTION is unmodeled and
 * forces fallback — so they are dead in analyzed bodies and need no edge.
 *
 * Drift safety (for whoever adds an opcode or changes a handler's stack effect):
 * VmInstrStackEffect is a hand-maintained model that must stay in sync with the
 * real handlers. Two things keep a drift from becoming a silent undersize: a NEW
 * opcode is unmodeled by default (its `default:` return forces the safe
 * instruction-count bound), so only *changing a modeled opcode's real pop count*
 * to exceed its popmin can undersize — and that is caught deterministically by
 * the standing ASan-over-corpus run (an undersize is a heap-buffer-overflow on
 * the operand stack). When touching a modeled handler's push/pop, re-check its
 * entry here.
 */
/*
 * Fill the stack effect of one modeled instruction: *pPush is its transient
 * push (0/1, added to the height for the peak), and the *pN successor edges
 * (absolute instruction index in aSucc[k], height delta in aDelta[k]). Returns
 * 1 if modeled, 0 if the opcode is outside the verified set (whole-body
 * fallback). pc is this instruction's own index (fall-through = pc+1).
 */
static int VmInstrStackEffect(VmInstr *pI, sxu32 pc, int *pPush, int *pN, sxu32 aSucc[2], sxi32 aDelta[2])
{
	int push = 0, n = 0;
	sxi32 d;
	switch( pI->iOp ){
	/* Pushers (+1). LOAD pushes only with an inline name operand (p3 != 0); with
	 * the name taken from the stack (p3 == 0) it reuses that slot -> net 0. */
	case PH7_OP_LOADC:
	case PH7_OP_DUP:
	case PH7_OP_PICK:
		push = 1; aSucc[0] = pc + 1; aDelta[0] = 1; n = 1; break;
	case PH7_OP_LOAD:
		if( pI->p3 ){ push = 1; d = 1; }else{ push = 0; d = 0; }
		aSucc[0] = pc + 1; aDelta[0] = d; n = 1; break;
	case PH7_OP_LOAD_REF:
		aSucc[0] = pc + 1; aDelta[0] = 0; n = 1; break;
	/* Binary ops: 2-in/1-out, computed in place then one pop -> net -1. */
	case PH7_OP_ADD: case PH7_OP_SUB: case PH7_OP_MUL: case PH7_OP_DIV:
	case PH7_OP_MOD: case PH7_OP_POW: case PH7_OP_BAND: case PH7_OP_BOR:
	case PH7_OP_BXOR: case PH7_OP_SHL: case PH7_OP_SHR: case PH7_OP_SPACESHIP:
		aSucc[0] = pc + 1; aDelta[0] = -1; n = 1; break;
	/* Comparisons: value-form (iP2 == 0) pops 1 in place. Fused branch-form
	 * (iP2 != 0) pops 1 on the fall-through edge and 2 on the taken edge (-> iP2). */
	case PH7_OP_LT: case PH7_OP_LE: case PH7_OP_GT: case PH7_OP_GE:
	case PH7_OP_EQ: case PH7_OP_NEQ: case PH7_OP_TEQ: case PH7_OP_TNE:
		if( pI->iP2 == 0 ){
			aSucc[0] = pc + 1; aDelta[0] = -1; n = 1;
		}else{
			aSucc[0] = pc + 1; aDelta[0] = -1;
			aSucc[1] = pI->iP2; aDelta[1] = -2; n = 2;
		}
		break;
	/* In-place unary / casts: net 0. (CVT_NULL aborts, CVT_ARRAY/CVT_OBJ are not
	 * verified here -> all three fall through to the unmodeled default.) */
	case PH7_OP_LNOT: case PH7_OP_UMINUS: case PH7_OP_UPLUS: case PH7_OP_BITNOT:
	case PH7_OP_CVT_INT: case PH7_OP_CVT_REAL: case PH7_OP_CVT_STR:
	case PH7_OP_CVT_BOOL: case PH7_OP_CVT_NUMC:
	case PH7_OP_NOOP:
	case PH7_OP_SNAPSHOT:
		aSucc[0] = pc + 1; aDelta[0] = 0; n = 1; break;
	/* Stores: member (iP2) and name-from-stack (p3 == 0) pop 1; inline-name
	 * (p3 != 0) pops 0. The rvalue is left as the expression result either way. */
	case PH7_OP_STORE:
		d = ( pI->iP2 || pI->p3 == 0 ) ? -1 : 0;
		aSucc[0] = pc + 1; aDelta[0] = d; n = 1; break;
	/* Explicit multi-slot pops (operand-encoded count). */
	case PH7_OP_POP:
	case PH7_OP_CONSUME:
		aSucc[0] = pc + 1; aDelta[0] = -(sxi32)pI->iP1; n = 1; break;
	/* Callee rotation: turns the call's operand region over in place — no slot is
	 * pushed and none is popped, on any path. */
	case PH7_OP_ROT_CALLEE:
	case PH7_OP_NAMED_SEND:
		aSucc[0] = pc + 1; aDelta[0] = 0; n = 1; break;
	/* Call: net -iP1 (args + callable consumed, result reuses the callable slot).
	 * Spread is excluded: OP_SPREAD is unmodeled, so a call with `...$x` — whose
	 * true pop count is a runtime value — never reaches here. */
	case PH7_OP_CALL:
		aSucc[0] = pc + 1; aDelta[0] = -(sxi32)pI->iP1; n = 1; break;
	/* Jumps. */
	case PH7_OP_JMP:
		aSucc[0] = pI->iP2; aDelta[0] = 0; n = 1; break;
	case PH7_OP_JZ: case PH7_OP_JNZ:
		d = ( pI->iP1 == 0 ) ? -1 : 0; /* pops the condition on BOTH edges unless P1 says peek */
		aSucc[0] = pc + 1; aDelta[0] = d; aSucc[1] = pI->iP2; aDelta[1] = d; n = 2; break;
	/* Terminal: ends the path (its optional result pop does not propagate). */
	case PH7_OP_DONE:
		n = 0; break;
	default:
		return 0; /* unmodeled opcode -> whole-body fallback */
	}
	*pPush = push; *pN = n;
	return 1;
}
/*
 * Compute a tight upper bound on the operand-stack depth of a compiled body, or
 * VM_STACK_UNMODELED to request the safe instruction-count bound. See the block
 * comment above. Never underestimates a modelable body's true peak depth.
 */
PH7_PRIVATE sxu32 VmComputeMaxStack(ph7_vm *pVm, VmInstr *aInstr, sxu32 nInstr)
{
	void *pScratch;
	sxi32 *aH; sxu32 *aQ; unsigned char *aIn;
	sxu32 nQ, i, nIter, nCap;
	sxi32 iMax;
	int push, n, k;
	sxu32 succ[2]; sxi32 delta[2];
	if( nInstr == 0 || nInstr > 8192 ){
		/* Empty, or large enough that the analysis cost/benefit isn't worth it. */
		return VM_STACK_UNMODELED;
	}
	/* Pre-scan: any unmodeled opcode -> bail before allocating scratch. */
	for( i = 0; i < nInstr; i++ ){
		if( !VmInstrStackEffect(&aInstr[i], i, &push, &n, succ, delta) ){
			return VM_STACK_UNMODELED;
		}
	}
	/* aH (entry height per pc), aQ (worklist), aIn (queued flag) share one lifetime
	 * and count -> one allocation, carved into three regions with the 4-byte arrays
	 * first (the byte array last needs no alignment). */
	pScratch = SyMemBackendAlloc(&pVm->sAllocator, nInstr * (sizeof(sxi32) + sizeof(sxu32) + 1));
	if( pScratch == 0 ){
		return VM_STACK_UNMODELED;
	}
	aH  = (sxi32 *)pScratch;
	aQ  = (sxu32 *)(aH + nInstr);
	aIn = (unsigned char *)(aQ + nInstr);
	for( i = 0; i < nInstr; i++ ){ aH[i] = -1; aIn[i] = 0; }
	aH[0] = 0; aQ[0] = 0; aIn[0] = 1; nQ = 1; iMax = 0;
	nIter = 0; nCap = nInstr * 16 + 1024; /* convergence backstop (fallback if hit) */
	while( nQ > 0 ){
		sxu32 pc = aQ[--nQ];
		sxi32 h;
		aIn[pc] = 0;
		h = aH[pc];
		if( ++nIter > nCap ){ iMax = -1; break; }
		(void)VmInstrStackEffect(&aInstr[pc], pc, &push, &n, succ, delta);
		if( h + push > iMax ){ iMax = h + push; }
		if( iMax > (sxi32)nInstr ){ iMax = -1; break; } /* over the safe bound: not worth it */
		for( k = 0; k < n; k++ ){
			sxi32 hn = h + delta[k];
			sxu32 t = succ[k];
			if( t >= nInstr || hn < 0 ){ iMax = -1; break; } /* bad jump / imbalance */
			if( hn > aH[t] ){
				aH[t] = hn;
				if( !aIn[t] ){ aIn[t] = 1; aQ[nQ++] = t; }
			}
		}
		if( iMax < 0 ){ break; }
	}
	SyMemBackendFree(&pVm->sAllocator, pScratch);
	return ( iMax < 0 ) ? VM_STACK_UNMODELED : (sxu32)iMax;
}
/*
 * Allocate a new operand stack so that we can start executing
 * our compiled PHP program.
 * Return a pointer to the operand stack (array of ph7_values)
 * on success. NULL (Fatal error) on failure.
 *
 * This is the RAW allocator (always mallocs + inits nInstr + VM_STACK_GUARD
 * slots). The OP_CALL hot path goes through VmOperandStackAlloc, which recycles a
 * parked buffer when it can and falls back to this; the other entries (top-level,
 * eval, coroutine, callbacks) call this directly.
 */
PH7_PRIVATE ph7_value * VmNewOperandStack(
	ph7_vm *pVm, /* Target VM */
	sxu32 nInstr /* Total numer of generated byte-code instructions */
	)
{
	ph7_value *pStack;
  /* No instruction ever pushes more than a single element onto the
  ** stack and the stack never grows on successive executions of the
  ** same loop. So the total number of instructions is an upper bound
  ** on the maximum stack depth required.
  **
  ** Allocation all the stack space we will ever need.
  */
	nInstr += VM_STACK_GUARD;
	pStack = (ph7_value *)SyMemBackendAlloc(&pVm->sAllocator,nInstr * sizeof(ph7_value));
	if( pStack == 0 ){
		return 0;
	}
	/* Initialize the operand stack. PH7_MemObjInit per slot is one call, one
	 * sizeof(ph7_value) SyZero and one SyBlobInit each; the whole buffer is
	 * contiguous, so zero it ONCE and fill in only the three fields a null value
	 * needs that are not zero. This is a hot path in its own right -- an OP_CALL
	 * that misses the recycling pool inits the callee's whole stack, and the fill
	 * loop below was 11% of a phpcs run. */
	SyZero(pStack,nInstr * sizeof(ph7_value));
	while( nInstr > 0 ){
		ph7_value *pSlot = &pStack[--nInstr];
		pSlot->pVm = pVm;
		pSlot->sBlob.pAllocator = &pVm->sAllocator;
		pSlot->iFlags = MEMOBJ_NULL;
	}
	/* Ready for bytecode execution */
	return pStack;
}
/*
 * Operand-stack recycling.
 *
 * After tight sizing, a PHP call still allocates + inits an operand stack on the
 * way in and frees it on the way out. For recursion and hot call loops the freed
 * stack is exactly the size the next call needs, so instead of freeing it at the
 * normal OP_CALL return (VmCallFinish) we park it on a small per-VM freelist and
 * hand it back to the next same-size call — skipping the buffer allocation and
 * the per-slot PH7_MemObjInit.
 *
 * The freelist holds plain allocator blocks (no header): a parked buffer is just
 * a ph7_value array whose slots were all released at recycle time, so it is
 * clean to reuse, cannot leak a stale value, and can still be raw-freed by the
 * cold/suspend/abort paths that never route through here. A buffer is reused
 * only for a request of exactly its size (never over-allocated), and the pool is
 * bounded three ways so it can't grow without end: entry count, per-buffer size,
 * and -- the one that actually bounds the MEMORY -- a total parked-slot budget.
 *
 * Only an EXACT size is reusable, so the size picks the chain: the pool is
 * PH7_STACK_POOL_BUCKETS separate LIFO lists indexed by `nCap & (BUCKETS-1)`, with
 * the size still checked per node. It used to be ONE list walked end to end. That
 * replaced a head-only match, which was tuned for the design target -- recursion, or
 * a hot loop calling one function: one size, near-total reuse -- and which real code
 * (a dozen differently-sized functions in turn) missed on nearly every call, falling
 * back to a fresh buffer whose every slot had to be initialized: 11% of a phpcs run
 * sat in that init. Walking the whole list fixed the misses and bought its own
 * problem, because the cap that makes the reuse work is 256 buffers and a call
 * compared itself against all of them: 2.2% of the run, nearly all of it against
 * sizes it could never take. Keying by size keeps the hit rate and drops the walk.
 */
typedef struct VmIdleStack VmIdleStack;
struct VmIdleStack {
	ph7_value *pStack;   /* Parked buffer (nCap slots, all released) */
	sxu32 nCap;          /* Its allocated slot count (VmNewOperandStack size) */
	VmIdleStack *pNext;  /* LIFO link */
};
#define VM_STACK_POOL_MAX 256      /* max buffers parked at once. A program calls far more
                                    * than 64 distinct-sized functions in its hot loop, and a
                                    * pool that is FULL turns every recycle into a free and
                                    * every call after it into a fresh, freshly-initialized
                                    * buffer: at 64 entries a phpcs run refused 86k of its
                                    * 400k recycles for being full and missed 24% of its
                                    * allocations. The memory this could cost is bounded by
                                    * the slot budget below, not by this count. */
#define VM_STACK_POOL_MAXSLOTS 4096 /* never pool a buffer bigger than this: one outlier
                                    * (an unmodelable body falls back to its whole
                                    * instruction count — 8000+ slots is real) must not sit
                                    * in the pool holding half a megabyte for a size nothing
                                    * asks for again */
#define VM_STACK_POOL_SLOTS 65536  /* total slots parked across the pool: ~4 MB of ph7_values,
                                    * the real bound on what recycling costs. Entry count and
                                    * per-buffer size are shape limits; this is the budget. */
/*
 * Allocate an operand stack of nSlots (+ VM_STACK_GUARD) usable slots, reusing a
 * parked same-size buffer when one is available (its slots are already clean).
 */
PH7_PRIVATE ph7_value * VmOperandStackAlloc(ph7_vm *pVm, sxu32 nSlots)
{
	sxu32 nCap = nSlots + VM_STACK_GUARD;
	/* Only this size's own chain can hold a buffer this call can take. */
	VmIdleStack **ppIdle =
		(VmIdleStack **)&pVm->apIdleOperandStack[nCap & (PH7_STACK_POOL_BUCKETS - 1)];
	while( *ppIdle ){
		VmIdleStack *pIdle = *ppIdle;
		if( pIdle->nCap == nCap ){
			ph7_value *pStack = pIdle->pStack;
			*ppIdle = pIdle->pNext;
			pVm->nIdleOperandStacks--;
			pVm->nIdleOperandSlots -= nCap;
			/* Keep the wrapper node on the spare-node freelist for the next recycle
			 * instead of returning it to the pool (mirrors pIdleCallFrames). */
			pIdle->pNext = (VmIdleStack *)pVm->pIdleStackNodes;
			pVm->pIdleStackNodes = pIdle;
			return pStack; /* slots already released -> reusable without re-init */
		}
		ppIdle = &pIdle->pNext;
	}
	return VmNewOperandStack(&(*pVm),nSlots);
}
/*
 * Return an operand stack to the freelist (or free it if the pool is full).
 * nCap is its full allocated slot count (== the VmNewOperandStack size); a parked
 * buffer must leave here with every slot released, so it can be handed to the next
 * call without re-initialization and can never retain a live value.
 *
 * nLive is how many slots the finishing activation could have touched -- its
 * operand-stack WATERMARK, the deepest its top ever reached (VmByteCodeExecBody
 * keeps it; the callee's record carries it here). Above that the buffer is still
 * exactly as it was handed out: clean. Releasing the whole capacity instead was
 * 1,044,870,548 releases on the phpcs step of record -- 38% of every release the
 * engine makes -- of which 34,354 found a value and 1,044,836,194 found a slot
 * that owned nothing. 11.85 million recycles walking 88 slots each, to free 34
 * thousand values, all of which live in the first handful of slots. The watermark
 * bounds the same sweep at 44.5 million slots (-95.7%) and finds every one of
 * those values; both corpora and the phpcs step agree that NOTHING above it is
 * ever dirty (the value-primitive census is what found it).
 *
 * The bound has to be the watermark and not the final top: a call abandons its
 * argument slots by lowering the top past them (`pTos = &pTos[-nCallArgs]`), so a
 * body's own stack routinely carries dirt ABOVE where its top ends up -- 28,343
 * of those 11.85 million recycles. The watermark is above both by construction.
 */
PH7_PRIVATE void VmOperandStackRecycle(ph7_vm *pVm, ph7_value *pStack, sxu32 nCap, sxu32 nLive)
{
	VmIdleStack *pIdle;
	sxu32 i;
	if( pStack == 0 ){
		return;
	}
	if( pVm->nIdleOperandStacks >= VM_STACK_POOL_MAX
	 || nCap > VM_STACK_POOL_MAXSLOTS
	 || pVm->nIdleOperandSlots + nCap > VM_STACK_POOL_SLOTS ){
		SyMemBackendFree(&pVm->sAllocator,pStack);
		return;
	}
	/* Take a spare wrapper node (reused across cycles, mirroring pIdleCallFrames);
	 * pool-allocate only when the spare list is empty. */
	pIdle = (VmIdleStack *)pVm->pIdleStackNodes;
	if( pIdle ){
		pVm->pIdleStackNodes = pIdle->pNext;
	}else{
		pIdle = (VmIdleStack *)SyMemBackendPoolAlloc(&pVm->sAllocator,sizeof(VmIdleStack));
		if( pIdle == 0 ){
			SyMemBackendFree(&pVm->sAllocator,pStack);
			return;
		}
	}
	if( nLive > nCap ){
		nLive = nCap;   /* defensive: never walk past the buffer */
	}
	for( i = 0; i < nLive; i++ ){
		PH7_MemObjRelease(&pStack[i]);
		/* Reset the global-slot index to the "temporary / not a variable" marker.
		 * A released slot is already reusable (the dispatch reuses released slots
		 * mid-call, and every push sets nIdx before the slot is read), but marking
		 * it here means a stale index can never masquerade as a live variable slot
		 * across invocations — cheap defense in depth. The slots ABOVE nLive keep
		 * whatever index they had, which is exactly what a FRESH buffer looks like:
		 * VmNewOperandStack zeroes the array and never writes nIdx, so slot 0's
		 * index is what an untouched slot has always carried. */
		pStack[i].nIdx = SXU32_HIGH;
	}
	pIdle->pStack = pStack;
	pIdle->nCap = nCap;
	pIdle->pNext = (VmIdleStack *)pVm->apIdleOperandStack[nCap & (PH7_STACK_POOL_BUCKETS - 1)];
	pVm->apIdleOperandStack[nCap & (PH7_STACK_POOL_BUCKETS - 1)] = pIdle;
	pVm->nIdleOperandStacks++;
	pVm->nIdleOperandSlots += nCap;
}
/*
 * Prepare the Virtual Machine for byte-code execution.
 * This routine gets called by the PH7 engine after
 * successful compilation of the target PHP program.
 */
PH7_PRIVATE sxi32 PH7_VmMakeReady(
	ph7_vm *pVm /* Target VM */
	)
{
	SyHashEntry *pEntry;
	sxi32 rc;
	if( pVm->nMagic != PH7_VM_INIT ){
		/* Initialize your VM first */
		return SXERR_CORRUPT;
	}
	/* Mark the VM ready for byte-code execution */
	pVm->nMagic = PH7_VM_RUN;
	/* The default zone every run of this VM starts from. */
	SyMemcpy(pVm->zDefTz,pVm->zBootTz,sizeof(pVm->zBootTz));
	pVm->nBootTz = pVm->nDefTz;
	/* Release the code generator now we have compiled our program, but keep its
	 * error consumer wired to the engine's: class mounting below (e.g. typed
	 * class-constant enforcement) still reports definition-time fatals through
	 * it, and the host VM output consumer is not installed until afterwards. */
	PH7_ResetCodeGenerator(pVm,pVm->pEngine->xConf.xErr,pVm->pEngine->xConf.pErrData);
	/* Emit the DONE instruction */
	rc = PH7_VmEmitInstr(&(*pVm),PH7_OP_DONE,0,0,0,0);
	if( rc != SXRET_OK ){
		return SXERR_MEM;
	}
	/* Script return value */
	PH7_MemObjInit(&(*pVm),&pVm->sExec); /* Assume a NULL return value */
	/* Allocate a new operand stack */
	pVm->aOps = VmNewOperandStack(&(*pVm),SySetUsed(pVm->pByteContainer));
	if( pVm->aOps == 0 ){
		return SXERR_MEM;
	}
	/* Set the default VM output consumer callback and it's
	 * private data. */
	pVm->sVmConsumer.xConsumer = PH7_VmBlobConsumer;
	pVm->sVmConsumer.pUserData = &pVm->sConsumer;
	/* The host functions themselves -- the special ones, the core builtins, the HTTP
	 * response verbs and PCRE's -- were registered by PH7_VmInit, which runs before
	 * the program compiles; a declaration that shadows one has to be refused where
	 * php refuses it, and that is at compile time. Their constants and the metadata
	 * stamped onto them are still this routine's, below. */
	/* Snapshot the runtime object-pool watermark. Everything reserved from this
	 * index up (the $GLOBALS array, the superglobals, class static/const slots and
	 * every object/variable created during execution) is per-exec state that
	 * ph7_vm_reset() releases and truncates away before rebuilding; everything
	 * below it is compile-time/init state that survives a reset. */
	pVm->nSuperBaseline = pVm->aMemObj.nUsed;
	/* Create superglobals [i.e: $GLOBALS, $_GET, $_POST...] */
	rc = PH7_HashmapCreateSuper(&(*pVm));
	if( rc != SXRET_OK ){
		/* Don't worry about freeing memory, everything will be released shortly */
		return rc;
	}
	/* Every extension has registered its own constants by now, so the
	 * deprecation marks can be stamped on the names they cover wherever those
	 * were installed -- a name a build does not carry is simply skipped. */
	PH7_MarkDeprecatedConstants(&(*pVm));
	/* Same stamp for the FUNCTIONS and native methods php deprecated; the
	 * classes were installed by PH7_VmInit, well before this runs. */
	PH7_MarkDeprecatedFunctions(&(*pVm));
	/* Stamp PHP-8 minimum-arity metadata onto the registered builtins so the
	 * OP_CALL choke point can raise ArgumentCountError on too few arguments. */
	VmSetBuiltinArity(&(*pVm));
	/* Attach PHP-style parameter signatures for reflection over builtins */
	VmSetBuiltinSignatures(&(*pVm));
	/* ...and hide the nine registrations that are language CONSTRUCTS rather than
	 * functions, now every table that could hold one has been filled. */
	PH7_VmMarkLanguageConstructs(&(*pVm));
	/* Initialize and install static and constants class attributes.
	 * NOTE: the per-exec object graph created from nSuperBaseline onward (the
	 * global frame via VmEnterFrame above, the superglobals via CreateSuper, and
	 * these class static/const slots) is rebuilt on every ph7_vm_reset() — keep
	 * that function in sync when changing what is reserved here. */
	/* TWO passes, methods first: evaluating an attribute initializer can THROW,
	 * and building the Error instance for that throw calls Error::__construct —
	 * which only exists once ITS class has been method-mounted. hClass iterates
	 * in hash order, so a one-class-at-a-time loop could reach a user class's
	 * static default while the exception classes were still unmounted: the throw
	 * failed to construct its own exception, that failure threw again, and the
	 * pair recursed to the native-nesting cap. The visible result was a process
	 * that exited 255 with no diagnostic at all (mount runs before bErrReport).
	 * The passes are independent — attribute initializers reference constants and
	 * enum cases, which materialize on demand, never a method table. */
	/* First object handle id handed out is 1 (matches PHP's first userland object #1),
	 * set before the mount: a default that builds an object (`public static $f =
	 * static function () {}`) takes its handle there, and took #0. */
	pVm->nNextObjId = 1;
	SySetReset(&pVm->aFreeObjId);
	SySetReset(&pVm->aNewObjId);
	pVm->nTakenObjId = 0;
	SyHashResetLoopCursor(&pVm->hClass);
	while((pEntry = SyHashGetNextEntry(&pVm->hClass)) != 0 ){
		rc = VmMountUserClassMethods(&(*pVm),(ph7_class *)pEntry->pUserData);
		if( rc != SXRET_OK ){
			return rc;
		}
	}
	SyHashResetLoopCursor(&pVm->hClass);
	while((pEntry = SyHashGetNextEntry(&pVm->hClass)) != 0 ){
		rc = VmMountUserClassAttrs(&(*pVm),(ph7_class *)pEntry->pUserData);
		if( rc != SXRET_OK ){
			return rc;
		}
	}
	/* VM is ready for bytecode execution */
	return SXRET_OK;
}
/*
 * Tear down the whole reference table. Unlinks every referenced object,
 * deleting the hash entries (frame variables) and array nodes it points at.
 * Called by ph7_vm_reset() while the frames and the object pool are still
 * intact: doing it first means a later release of a by-ref array does not leave
 * a dangling node pointer in some other object's reference record.
 */
static void VmResetRefTable(ph7_vm *pVm)
{
	/* VmRefSlotUnlink empties the cell it is given and decrements nRefUsed, so a
	 * sweep of the table leaves it empty and nRefUsed at 0 — no extra clearing
	 * needed. The cell array and nRefSize survive.
	 *
	 * Unlinking one cell deletes the names and array nodes it holds, which
	 * releases values, which can unlink OTHER cells — including ones this sweep
	 * has already passed, and (through a destructor) ones it has not created yet.
	 * So the sweep repeats while it is still making progress rather than trusting
	 * one pass, and stops the moment a pass frees nothing so it cannot spin. */
	for(;;){
		sxu32 n, nBefore = pVm->nRefUsed;
		if( nBefore == 0 ){
			break;
		}
		for( n = 0 ; n < pVm->nRefSize ; ++n ){
			while( pVm->apRefObj[n] ){
				void *pWord = pVm->apRefObj[n];
				PH7_VmSlotUnlink(&(*pVm),n);
				if( pVm->apRefObj[n] == pWord ){
					break; /* unlink did not clear it: do not spin on this cell */
				}
			}
		}
		if( pVm->nRefUsed >= nBefore ){
			break;
		}
	}
}
/*
 * Release a standing per-exec ph7_value slot and re-initialise it to NULL.
 * The reset idiom for the VM's long-lived value fields (return value, the
 * error/exception handler callbacks, the assertion callback, the coalesce key).
 */
static void VmReinitMemObj(ph7_vm *pVm,ph7_value *pObj)
{
	PH7_MemObjRelease(pObj);
	PH7_MemObjInit(&(*pVm),pObj);
}
/*
 * Empty a set_error_handler()/set_exception_handler() stack, releasing every
 * saved handler. The SySet itself keeps its buffer for the next request; the
 * whole thing dies with the VM allocator either way.
 */
static void VmReleaseHandlerStack(SySet *pStack)
{
	VmHandlerSlot *aSlot = (VmHandlerSlot *)SySetBasePtr(pStack);
	sxu32 n;
	for( n = 0 ; n < SySetUsed(pStack) ; ++n ){
		PH7_MemObjRelease(&aSlot[n].sCb);
	}
	SySetReset(pStack);
}
/*
 * Reset a function's static-variable sentinels to SXU32_HIGH so the next call
 * re-reserves their slots and re-runs the initializers (PHP's per-request reset
 * of statics).
 */
static void VmResetFuncStatics(ph7_vm_func *pFunc)
{
	ph7_vm_func_static_var *aStatic = (ph7_vm_func_static_var *)SySetBasePtr(&pFunc->aStatic);
	sxu32 k;
	for( k = 0 ; k < SySetUsed(&pFunc->aStatic) ; ++k ){
		aStatic[k].nIdx = SXU32_HIGH;
	}
}
/*
 * Anonymous-function templates. A unit compiled again -- each eval() of new
 * code, each include -- declares templates of its own, and nothing gave them
 * back: ~1.7 KB per closure per compile, where php keeps a few hundred bytes.
 * A template is needed while the code that declares it can still run it (its
 * OP_LOAD_CLOSURE) and while a copy made of it lives (copies share its
 * arguments, bytecode and attributes). The unit's end orphans the templates its
 * own top-level code declared; freeing a template orphans those its body
 * declared; an orphan goes with its last copy. A template declared inside a
 * function or a method stays with it: that code can still run.
 */
static void VmAnonTplFree(ph7_vm *pVm,ph7_vm_func *pTpl);
static void VmAnonTplOrphanIn(ph7_vm *pVm,void *pChunk,sxu32 nSerial)
{
	sxu32 n = SySetUsed(&pVm->aAnonTpl);
	while( n > 0 ){
		ph7_vm_func **ap = (ph7_vm_func **)SySetBasePtr(&pVm->aAnonTpl);
		ph7_vm_func *pTpl;
		n--;
		if( n >= SySetUsed(&pVm->aAnonTpl) || ap[n]->pDeclChunk != pChunk
		 || ap[n]->nDeclUnit != nSerial ){
			continue;
		}
		pTpl = ap[n];
		/* out of the list: the last entry takes its place */
		ap[n] = ap[SySetUsed(&pVm->aAnonTpl) - 1];
		(void)SySetPop(&pVm->aAnonTpl);
		pTpl->bTplOrphan = 1;
		if( pTpl->nTplCopies == 0 ){
			VmAnonTplFree(&(*pVm),pTpl);   /* (may orphan more, and shrink the list) */
			n = SySetUsed(&pVm->aAnonTpl);
		}
	}
}
/* Release one compiled chunk a template owns. */
static void VmAnonTplReleaseChunk(ph7_vm *pVm,SySet *pChunk)
{
	PH7_VmCallSiteReleaseChunk(&(*pVm),pChunk);
	PH7_VmReleaseChunkArgMaps(&(*pVm),pChunk);
	SySetRelease(pChunk);
}
static void VmAnonTplFree(ph7_vm *pVm,ph7_vm_func *pTpl)
{
	ph7_vm_func_arg *aArg;
	ph7_vm_func_static_var *aStatic;
	sxu32 k;
	if( pVm->bInReset ){
		return;
	}
	if( (pTpl->iFlags & VM_FUNC_CLOSURE) == 0 ){
		/* a plain lambda is also in the function table, under its [lambda_N]
		 * name; one that is not the entry there (an overload chain) is left
		 * for the VM's teardown rather than guessed at */
		SyHashEntry *pEntry = SyHashGet(&pVm->hFunction,(const void *)SyStringData(&pTpl->sName),
			SyStringLength(&pTpl->sName));
		if( pEntry ){
			if( pEntry->pUserData != (void *)pTpl || pTpl->pNextName ){
				return;
			}
			SyHashDeleteEntry(&pVm->hFunction,(const void *)SyStringData(&pTpl->sName),
				SyStringLength(&pTpl->sName),0);
			pVm->nCallableGen++;   /* (a call site may hold the entry just deleted) */
		}
	}
	/* the templates its own body declares cannot run any more either */
	VmAnonTplOrphanIn(&(*pVm),(void *)&pTpl->aByteCode,0);
	VmAnonTplReleaseChunk(&(*pVm),&pTpl->aByteCode);
	aArg = (ph7_vm_func_arg *)SySetBasePtr(&pTpl->aArgs);
	for( k = 0 ; k < SySetUsed(&pTpl->aArgs) ; ++k ){
		VmAnonTplReleaseChunk(&(*pVm),&aArg[k].aByteCode);
		if( SyStringData(&aArg[k].sName) ){
			SyMemBackendFree(&pVm->sAllocator,(void *)SyStringData(&aArg[k].sName));
		}
	}
	SySetRelease(&pTpl->aArgs);
	aStatic = (ph7_vm_func_static_var *)SySetBasePtr(&pTpl->aStatic);
	for( k = 0 ; k < SySetUsed(&pTpl->aStatic) ; ++k ){
		VmAnonTplReleaseChunk(&(*pVm),&aStatic[k].aByteCode);
	}
	SySetRelease(&pTpl->aStatic);
	{
		/* the declared captures: their values were only ever initialized, and
		 * their names are the compiler's interned ones -- a by-reference capture
		 * of a variable not yet there creates it keyed by those bytes */
		ph7_vm_func_closure_env *aEnv = (ph7_vm_func_closure_env *)SySetBasePtr(&pTpl->aClosureEnv);
		for( k = 0 ; k < SySetUsed(&pTpl->aClosureEnv) ; ++k ){
			PH7_MemObjRelease(&aEnv[k].sValue);
		}
	}
	SySetRelease(&pTpl->aClosureEnv);
	SySetRelease(&pTpl->aReturnUnion);
	SySetRelease(&pTpl->aAttrs);
	/* the compiled-variable records (its copies shared the order, never built
	 * their own) and its php-visible `{closure:...}` name */
	if( pTpl->pCvSrc ){
		SySetRelease(pTpl->pCvSrc);
		SyMemBackendFree(&pVm->sAllocator,pTpl->pCvSrc);
	}
	if( pTpl->aCvOrder ){
		SyMemBackendFree(&pVm->sAllocator,pTpl->aCvOrder);
	}
	if( SyStringData(&pTpl->sClosureName) ){
		SyMemBackendFree(&pVm->sAllocator,(void *)SyStringData(&pTpl->sClosureName));
	}
	if( SyStringData(&pTpl->sName) ){
		SyMemBackendFree(&pVm->sAllocator,(void *)SyStringData(&pTpl->sName));
	}
	SyMemBackendPoolFree(&pVm->sAllocator,pTpl);
}
/* A copy made of pTpl is gone. */
static void VmAnonTplCopyGone(ph7_vm *pVm,ph7_vm_func *pTpl)
{
	if( pTpl->nTplCopies > 0 ){
		pTpl->nTplCopies--;
	}
	if( pTpl->nTplCopies == 0 && pTpl->bTplOrphan ){
		VmAnonTplFree(&(*pVm),pTpl);
	}
}
/* The compiler declared an anonymous function: remember where its code lives. */
PH7_PRIVATE void PH7_VmAnonTplDeclared(ph7_vm *pVm,ph7_vm_func *pFunc)
{
	if( pFunc->pDeclChunk ){
		return;
	}
	pFunc->pDeclChunk = (void *)PH7_VmGetByteCodeContainer(&(*pVm));
	pFunc->nDeclUnit = (pVm->pUnitChunk && pFunc->pDeclChunk == pVm->pUnitChunk) ? pVm->nUnitSerial : 0;
	if( SySetPut(&pVm->aAnonTpl,(const void *)&pFunc) != SXRET_OK ){
		pFunc->pDeclChunk = 0;
	}
}
/*
 * A chunk compiled apart and then COPIED into its record (a match arm's condition
 * or result, a switch case's value) is not where its code ends up: the templates
 * declared in it since nMark go with the container the record's instruction is in.
 */
PH7_PRIVATE void PH7_VmAnonTplRehome(ph7_vm *pVm,sxu32 nMark,void *pFrom,void *pTo)
{
	ph7_vm_func **ap = (ph7_vm_func **)SySetBasePtr(&pVm->aAnonTpl);
	sxu32 n;
	for( n = nMark ; n < SySetUsed(&pVm->aAnonTpl) ; ++n ){
		if( ap[n]->pDeclChunk == pFrom && ap[n]->nDeclUnit == 0 ){
			ap[n]->pDeclChunk = pTo;
			ap[n]->nDeclUnit = (pVm->pUnitChunk && pTo == pVm->pUnitChunk) ? pVm->nUnitSerial : 0;
		}
	}
}
/* A unit's top-level code is gone (VmEvalChunk's chunk, about to be freed). */
PH7_PRIVATE void PH7_VmAnonTplUnitEnd(ph7_vm *pVm,void *pChunk,sxu32 nSerial)
{
	if( nSerial != 0 && SySetUsed(&pVm->aAnonTpl) > 0 ){
		VmAnonTplOrphanIn(&(*pVm),pChunk,nSerial);
	}
}
/*
 * Tear down one run-time closure's per-instantiation ph7_vm_func: release its own
 * statics, release its captured-by-value environment, then free
 * the name buffer and the structure. The caller owns unlinking the hFunction row.
 */
static void VmFreeRuntimeClosure(ph7_vm *pVm,ph7_vm_func *pFunc)
{
	ph7_vm_func_closure_env *aEnv = (ph7_vm_func_closure_env *)SySetBasePtr(&pFunc->aClosureEnv);
	const char *zName = SyStringData(&pFunc->sName);
	ph7_vm_func_static_var *aStatic = (ph7_vm_func_static_var *)SySetBasePtr(&pFunc->aStatic);
	sxu32 k;
	/* Its statics are its own (OP_LOAD_CLOSURE copied the records), so they go
	 * with it: the slot's pin is the static's one hold on its value. */
	for( k = 0 ; k < SySetUsed(&pFunc->aStatic) ; ++k ){
		if( aStatic[k].nIdx != SXU32_HIGH ){
			VmUnpinMemObjSlot(&(*pVm),aStatic[k].nIdx);
			aStatic[k].nIdx = SXU32_HIGH;
		}
	}
	SySetRelease(&pFunc->aStatic);
	for( k = 0 ; k < SySetUsed(&pFunc->aClosureEnv) ; ++k ){
		PH7_MemObjRelease(&aEnv[k].sValue);
		if( (aEnv[k].iFlags & VM_FUNC_ARG_BY_REF) && aEnv[k].nIdx != SXU32_HIGH ){
			/* the `use (&$x)` capture's hold on the shared slot */
			VmUnpinMemObjSlot(&(*pVm),aEnv[k].nIdx);
			PH7_VmSlotReadopt(&(*pVm),aEnv[k].nIdx);
		}
	}
	SySetRelease(&pFunc->aClosureEnv);
	if( pFunc->nObjHandle ){
		SySetPut(&pVm->aFreeObjId,(const void *)&pFunc->nObjHandle);
	}
	if( zName ){
		SyMemBackendFree(&pVm->sAllocator,(void *)zName);
	}
	{
		ph7_vm_func *pTpl = pFunc->pTemplate;
		SyMemBackendPoolFree(&pVm->sAllocator,pFunc);
		if( pTpl ){
			VmAnonTplCopyGone(&(*pVm),pTpl);
		}
	}
}
/*
 * The run-time closure this name belongs to, or NULL when the name is anything
 * else -- a named user function, a host function, a method. Only a
 * per-instantiation copy (VM_FUNC_CLOSURE, minted by OP_LOAD_CLOSURE) is owned by
 * the Closure objects that name it; everything else in hFunction outlives them.
 */
PH7_PRIVATE ph7_vm_func * PH7_VmRuntimeClosure(ph7_vm *pVm,const char *zName,sxu32 nByte)
{
	SyHashEntry *pEntry;
	ph7_vm_func *pFunc;
	if( zName == 0 || nByte < 1 ){
		return 0;
	}
	pEntry = SyHashGet(&pVm->hFunction,(const void *)zName,nByte);
	if( pEntry == 0 ){
		return 0;
	}
	pFunc = (ph7_vm_func *)pEntry->pUserData;
	if( pFunc == 0 || (pFunc->iFlags & VM_FUNC_CLOSURE) == 0 ){
		return 0;
	}
	return pFunc;
}
PH7_PRIVATE void PH7_VmClosureFuncRef(ph7_vm_func *pFunc)
{
	if( pFunc && (pFunc->iFlags & VM_FUNC_CLOSURE) ){
		pFunc->nRef++;
	}
}
/*
 * Give back one hold on a run-time closure. At zero nothing can reach it any more
 * -- no Closure object names it and no activation is running it -- so it leaves
 * the function table and the memory goes back.
 */
PH7_PRIVATE void PH7_VmClosureFuncUnref(ph7_vm *pVm,ph7_vm_func *pFunc)
{
	if( pFunc == 0 || (pFunc->iFlags & VM_FUNC_CLOSURE) == 0 ){
		return;
	}
	pFunc->nRef--;
	if( pFunc->nRef > 0 || pVm->bInReset || pFunc->bQueued ){
		return;
	}
	/* Queued, not freed on the spot. The drop that brings a closure to zero is
	 * usually OP_CALL releasing the Closure OBJECT it just unwrapped -- and the
	 * dispatch that did it is about to look the function up BY NAME. Freeing here
	 * turned `(function(){ yield 1; })()` into "Call to undefined function
	 * [closure_6]()". The list is drained at the VM's fetch point, where no dispatch
	 * is half-done; anything that took the function up again in between (the call's
	 * own frame does, one instruction later) is simply dropped from the list. */
	pFunc->bQueued = 1;
	if( SySetPut(&pVm->aDeadClosure,(const void *)&pFunc) != SXRET_OK ){
		pFunc->bQueued = 0;
		return; /* no room to remember it: it goes with the wholesale teardown */
	}
	pVm->bClosurePurge = 1;
}
/*
 * Free the run-time closures nothing needs any more. Called only from the VM's
 * fetch point, between two instructions, where no dispatch is half-resolved.
 *
 * Drained by POPPING: freeing one releases its captured environment, which can
 * release the last Closure object naming ANOTHER one and queue it mid-drain.
 */
PH7_PRIVATE void PH7_VmPurgeDeadClosures(ph7_vm *pVm)
{
	pVm->bClosurePurge = 0;
	for(;;){
		ph7_vm_func **ppFunc = (ph7_vm_func **)SySetPop(&pVm->aDeadClosure);
		ph7_vm_func *pFunc;
		SyHashEntry *pEntry;
		if( ppFunc == 0 ){
			break;
		}
		pFunc = *ppFunc;
		pFunc->bQueued = 0;
		if( pFunc->nRef > 0 || pVm->bInReset ){
			continue; /* taken up again between the drop and here */
		}
		pEntry = SyHashGet(&pVm->hFunction,(const void *)SyStringData(&pFunc->sName),
			SyStringLength(&pFunc->sName));
		if( pEntry == 0 || pEntry->pUserData != (void *)pFunc ){
			/* The name is not this copy's any more (an overload chain, a reset in
			 * flight): leave it to the wholesale teardown rather than guess. */
			continue;
		}
		SyHashDeleteEntry2(pEntry);
		VmFreeRuntimeClosure(&(*pVm),pFunc);
	}
}
/*
 * php's clone of a Closure -- `clone $f`, and bind()/bindTo()/call(), which clone --
 * copies its static variables: the copy starts from the values the original has now
 * and counts on its own from there. A per-instantiation copy holds its statics
 * (OP_LOAD_CLOSURE), so a Closure object pClone that names one with statics gets a
 * DUPLICATE function: the same declaration, a fresh name, the captured environment
 * copied (a by-reference capture is one more holder of the same slot) and each
 * initialized static copied into a slot of its own. pClone's `$__fn` is rewritten and
 * takes its hold on the duplicate. Answers 0, touching nothing, when there is no such
 * function, which leaves the caller to take its hold on the shared one.
 */
PH7_PRIVATE ph7_vm_func * PH7_VmClosureDupForClone(ph7_vm *pVm,ph7_class_instance *pClone)
{
	ph7_value *pFn;
	ph7_vm_func *pSrc,*pDup;
	ph7_vm_func_closure_env *aEnv;
	ph7_vm_func_static_var *aStatic;
	SyString sAttr;
	char *zName;
	sxu32 mLen,k;
	if( pClone == 0 || pVm->pClosureClass == 0 || pClone->pClass != pVm->pClosureClass ){
		return 0;
	}
	SyStringInitFromBuf(&sAttr,"__fn",4);
	pFn = PH7_ClassInstanceFetchAttr(pClone,&sAttr);
	if( pFn == 0 || (pFn->iFlags & MEMOBJ_STRING) == 0 ){
		return 0;
	}
	pSrc = PH7_VmRuntimeClosure(&(*pVm),(const char *)SyBlobData(&pFn->sBlob),SyBlobLength(&pFn->sBlob));
	if( pSrc == 0 || SySetUsed(&pSrc->aStatic) == 0 ){
		return 0;
	}
	pDup = (ph7_vm_func *)SyMemBackendPoolAlloc(&pVm->sAllocator,sizeof(ph7_vm_func));
	zName = (char *)SyMemBackendAlloc(&pVm->sAllocator,sizeof("[closure_]")+64);
	if( pDup == 0 || zName == 0 ){
		if( pDup ){ SyMemBackendPoolFree(&pVm->sAllocator,pDup); }
		if( zName ){ SyMemBackendFree(&pVm->sAllocator,zName); }
		return 0;
	}
	mLen = SyBufferFormat(zName,sizeof("[closure_]")+64,"[closure_%d]",pVm->closure_cnt++);
	while( SyHashGet(&pVm->hFunction,zName,mLen) != 0 && mLen < (sizeof("[closure_]")+60) ){
		mLen = SyBufferFormat(zName,sizeof("[closure_]")+64,"[closure_%d]",pVm->closure_cnt++);
	}
	/* The declaration's shared parts (arguments, bytecode, attributes, ...) are shared
	 * by every copy already; what a copy OWNS is redone below. */
	*pDup = *pSrc;
	pDup->nRef = 0;
	pDup->bQueued = 0;
	pDup->nObjHandle = 0;
	pDup->pNextName = 0;
	/* ...and so does the template behind them, which this copy holds too */
	pDup->nTplCopies = 0;
	pDup->bTplOrphan = 0;
	pDup->pDeclChunk = 0;
	pDup->nDeclUnit = 0;
	if( pDup->pTemplate == 0 && pSrc->pDeclChunk != 0 ){
		pDup->pTemplate = pSrc;    /* (a template itself: the copy holds it) */
	}
	if( pDup->pTemplate ){
		pDup->pTemplate->nTplCopies++;
	}
	SyStringInitFromBuf(&pDup->sName,zName,mLen);
	SySetInit(&pDup->aClosureEnv,&pVm->sAllocator,sizeof(ph7_vm_func_closure_env));
	aEnv = (ph7_vm_func_closure_env *)SySetBasePtr(&pSrc->aClosureEnv);
	for( k = 0 ; k < SySetUsed(&pSrc->aClosureEnv) ; ++k ){
		ph7_vm_func_closure_env sEnv = aEnv[k];
		PH7_MemObjInit(pVm,&sEnv.sValue);
		PH7_MemObjStore(&aEnv[k].sValue,&sEnv.sValue);
		if( (sEnv.iFlags & VM_FUNC_ARG_BY_REF) && sEnv.nIdx != SXU32_HIGH ){
			VmPinMemObjSlotCounted(&(*pVm),sEnv.nIdx);
		}
		SySetPut(&pDup->aClosureEnv,(const void *)&sEnv);
	}
	SySetInit(&pDup->aStatic,&pVm->sAllocator,sizeof(ph7_vm_func_static_var));
	aStatic = (ph7_vm_func_static_var *)SySetBasePtr(&pSrc->aStatic);
	for( k = 0 ; k < SySetUsed(&pSrc->aStatic) ; ++k ){
		ph7_vm_func_static_var sOwn = aStatic[k];
		sOwn.nIdx = SXU32_HIGH;
		if( aStatic[k].nIdx != SXU32_HIGH ){
			ph7_value *pFrom = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,aStatic[k].nIdx);
			ph7_value *pTo = PH7_ReserveMemObjIdx(&(*pVm),&sOwn.nIdx);
			if( pTo ){
				PH7_MemObjInit(pVm,pTo);
				if( pFrom ){
					PH7_MemObjStore(pFrom,pTo);
				}
				pTo->nIdx = sOwn.nIdx;
				VmPinMemObjSlotCounted(&(*pVm),sOwn.nIdx); /* given back by VmFreeRuntimeClosure */
			}else{
				sOwn.nIdx = SXU32_HIGH;
			}
		}
		SySetPut(&pDup->aStatic,(const void *)&sOwn);
	}
	PH7_VmInstallUserFunction(pVm,pDup,0);
	SyBlobReset(&pFn->sBlob);
	PH7_MemObjStringAppend(pFn,zName,mLen);
	PH7_VmClosureFuncRef(pDup);
	return pDup;
}
/* Does the Closure object pObj name pFunc as its `$__fn` (without taking a hold)? */
PH7_PRIVATE int PH7_VmClosureNamesFunc(ph7_vm *pVm,ph7_class_instance *pObj,ph7_vm_func *pFunc)
{
	ph7_value *pFn;
	SyString sAttr;
	if( pObj == 0 || pFunc == 0 || pVm->pClosureClass == 0 || pObj->pClass != pVm->pClosureClass ){
		return 0;
	}
	SyStringInitFromBuf(&sAttr,"__fn",4);
	pFn = PH7_ClassInstanceFetchAttr(pObj,&sAttr);
	return pFn && (pFn->iFlags & MEMOBJ_STRING)
		&& SyBlobLength(&pFn->sBlob) == SyStringLength(&pFunc->sName)
		&& SyMemcmp(SyBlobData(&pFn->sBlob),SyStringData(&pFunc->sName),SyStringLength(&pFunc->sName)) == 0;
}
/*
 * A Closure OBJECT taking or giving back its hold on the function `$__fn` names.
 * One door for all of them: `function(){}` (OP_LOAD_CLOSURE via VmCreateClosure),
 * `clone`, and `bindTo`/`bind`, which clones. Answers that run-time closure, or
 * NULL when `$__fn` names none.
 */
PH7_PRIVATE ph7_vm_func * PH7_VmClosureInstanceRef(ph7_vm *pVm,ph7_class_instance *pObj,int iDelta)
{
	ph7_value *pFn;
	ph7_vm_func *pFunc;
	SyString sAttr;
	if( pObj == 0 || pVm->pClosureClass == 0 || pObj->pClass != pVm->pClosureClass ){
		return 0;
	}
	SyStringInitFromBuf(&sAttr,"__fn",4);
	pFn = PH7_ClassInstanceFetchAttr(pObj,&sAttr);
	if( pFn == 0 || (pFn->iFlags & MEMOBJ_STRING) == 0 ){
		return 0;
	}
	pFunc = PH7_VmRuntimeClosure(&(*pVm),(const char *)SyBlobData(&pFn->sBlob),
		SyBlobLength(&pFn->sBlob));
	if( pFunc == 0 ){
		return 0;
	}
	if( iDelta > 0 ){
		PH7_VmClosureFuncRef(pFunc);
	}else{
		PH7_VmClosureFuncUnref(&(*pVm),pFunc);
	}
	return pFunc;
}
/*
 * Reset per-execution function-table state in a single pass over hFunction:
 *  - run-time closures (VM_FUNC_CLOSURE) are freed. Closure templates are never
 *    installed in hFunction (see compile.c) and closure names are unique, so any
 *    such entry is a standalone instance created by OP_LOAD_CLOSURE; it owns its
 *    captured environment values, its name buffer and its structure (the
 *    bytecode/args/static sets are shared with the template and must NOT be
 *    freed). Its template-shared static sentinels are reset too.
 *  - every other function (and its pNextName overloads, including class methods)
 *    has its static sentinels reset.
 * The head flag of each entry fully classifies it, so one walk handles both.
 * Deleting the just-returned entry mid-walk is safe: SyHashGetNextEntry advances
 * the cursor past it before returning and the delete never touches the cursor.
 */
static void VmResetFunctionState(ph7_vm *pVm)
{
	SyHashEntry *pEntry;
	SyHashResetLoopCursor(&pVm->hFunction);
	while( (pEntry = SyHashGetNextEntry(&pVm->hFunction)) != 0 ){
		ph7_vm_func *pFunc = (ph7_vm_func *)pEntry->pUserData;
		if( pFunc && (pFunc->iFlags & VM_FUNC_CLOSURE) ){
			/* Whatever run-time closures outlived their objects (one being executed
			 * when its last holder went, one the engine still names) go here. */
			/* SyHashDeleteEntry2 frees only the entry, not the key buffer. */
			SyHashDeleteEntry2(pEntry);
			VmFreeRuntimeClosure(&(*pVm),pFunc);
			continue;
		}
		/* Named function: reset statics for every overload sharing this name. */
		while( pFunc ){
			VmResetFuncStatics(pFunc);
			pFunc = pFunc->pNextName;
		}
	}
	pVm->closure_cnt = 0;
}
/*
 * Free the typed-property enforcement slots left in hTypedSlot. Instance slots
 * are already gone (each object's destructor removed its own during the object
 * pool release above), so only the class *static* typed-property slots remain;
 * the class re-mount registers fresh ones.
 */
static void VmResetTypedSlots(ph7_vm *pVm)
{
	SyHashEntry *pEntry;
	/* The bitmap in front of the table goes with it, whether or not the table has
	 * anything left in it: a bit that outlived its entry would send a store into a
	 * lookup that answers nothing, and the class re-mount registers fresh ones. */
	if( pVm->pFilterBits ){
		SyZero(pVm->pFilterBits,pVm->nFilterBits >> 3);
	}
	/* The table is emptied with it, so a bitmap that had been switched off can be
	 * trusted again from here. */
	pVm->bFilterBitsOff = 0;
	/* Common case: no class static typed properties — table already empty. */
	if( SyHashTotalEntry(&pVm->hTypedSlot) == 0 ){
		return;
	}
	/* Free each VmClassAttr payload in a plain walk (no entry deletion), then
	 * drop and re-init the table — SyHashRelease frees the entries themselves. */
	SyHashResetLoopCursor(&pVm->hTypedSlot);
	while( (pEntry = SyHashGetNextEntry(&pVm->hTypedSlot)) != 0 ){
		if( pEntry->pUserData ){
			SyMemBackendPoolFree(&pVm->sAllocator,pEntry->pUserData);
		}
	}
	SyHashRelease(&pVm->hTypedSlot);
	SyHashInit(&pVm->hTypedSlot,&pVm->sAllocator,0,0);
	pVm->nNativeSetSlot = 0;
}
/*
 * php-visible id of a resource. PHL's resource value is a bare void*, so the
 * mapping lives in a per-VM registry: the first time a pointer is asked about it
 * takes the next id, and every later lookup returns the same one. That is what
 * makes (int)$res the id php prints, and what keeps two live resources from
 * comparing equal — both used to cast to 1.
 *
 * The record's own `pRes` field is the hash key: SyHash stores the key POINTER
 * (it does not copy), so the key has to outlive the entry. Returns 0 when the
 * registry cannot grow, which renders as php's "closed/unknown" id rather than
 * aborting a cast.
 */
static sxu32 VmResourceIdBind(ph7_vm *pVm,void *pRes,sxu32 nFixed)
{
	SyHashEntry *pEntry;
	phl_res_id *pRec;
	if( pVm == 0 || pRes == 0 ){
		return 0;
	}
	pEntry = SyHashGet(&pVm->hResourceId,(const void *)&pRes,sizeof(void *));
	if( pEntry ){
		return ((phl_res_id *)pEntry->pUserData)->nId;
	}
	pRec = (phl_res_id *)SyMemBackendPoolAlloc(&pVm->sAllocator,sizeof(phl_res_id));
	if( pRec == 0 ){
		return 0;
	}
	pRec->pRes = pRes;
	pRec->nId = nFixed ? nFixed : pVm->nResourceIdNext++;
	if( SyHashInsert(&pVm->hResourceId,(const void *)&pRec->pRes,sizeof(void *),pRec) != SXRET_OK ){
		SyMemBackendPoolFree(&pVm->sAllocator,pRec);
		return 0;
	}
	return pRec->nId;
}
PH7_PRIVATE sxu32 PH7_VmResourceId(ph7_vm *pVm,void *pRes)
{
	return VmResourceIdBind(pVm,pRes,0);
}
/*
 * A resource value has just been made: number it now, as php does when it
 * registers one. A pointer already numbered keeps its number, and a stream an
 * open has already numbered (PH7_VmResourceOpened) takes that one.
 */
PH7_PRIVATE void PH7_VmResourceBorn(ph7_vm *pVm,void *pRes)
{
	io_private *pDev = (io_private *)pRes;
	sxu32 nFixed = 0;
	if( pVm == 0 || pRes == 0 ){
		return;
	}
	if( SyHashGet(&pVm->hResourceId,(const void *)&pRes,sizeof(void *)) ){
		return;
	}
	/* A stream made from the handle the last open returned is that open's
	 * resource: it takes the number the open already took. The device has to
	 * match as well as the handle, so a freed handle's address reused by some
	 * other kind of stream cannot claim it. */
	if( pVm->nOpenResId && pDev->iHead == IO_PRIVATE_HEAD_MAGIC && pDev->iMagic == IO_PRIVATE_MAGIC
	 && pDev->pStream == pVm->pOpenResStream && pDev->pHandle == pVm->pOpenResHandle ){
		nFixed = pVm->nOpenResId;
		pVm->nOpenResId = 0;
		pVm->pOpenResStream = 0;
		pVm->pOpenResHandle = 0;
	}
	VmResourceIdBind(pVm,pRes,nFixed);
}
/*
 * A device open succeeded. php registers the stream right there -- a builtin
 * that reads a file and closes it has used up a resource number -- so the
 * number is taken now and parked for the stream value, if one is made. A
 * temp-stream wrapper's inner stream takes the number after it; a filter
 * wrapper, which is the stream it opened, passes that open's number on.
 */
PH7_PRIVATE void PH7_VmResourceOpened(ph7_vm *pVm,const ph7_io_stream *pStream,void *pHandle)
{
	int nIds;
	if( pVm == 0 ){
		return;
	}
	nIds = PH7_StreamOpenIds(pStream,pHandle);
	if( nIds > 0 || pVm->nOpenResId == 0 ){
		pVm->nOpenResId = pVm->nResourceIdNext++;
		if( nIds > 1 ){
			pVm->nResourceIdNext += (sxu32)(nIds - 1);
		}
	}
	pVm->pOpenResStream = pStream;
	pVm->pOpenResHandle = pHandle;
}
/*
 * The open that just returned pHandle is a C library's own file, not a php
 * stream -- libzip reads and writes its archive with stdio, so php registers
 * nothing for it. Give back the number the open took. Nothing can have been
 * numbered since: the open has only just returned.
 */
PH7_PRIVATE void PH7_VmResourceUnopened(ph7_vm *pVm,void *pHandle)
{
	if( pVm == 0 || pHandle == 0 || pVm->nOpenResId == 0 || pVm->pOpenResHandle != pHandle ){
		return;
	}
	pVm->nResourceIdNext = pVm->nOpenResId;
	pVm->nOpenResId = 0;
	pVm->pOpenResStream = 0;
	pVm->pOpenResHandle = 0;
}
/*
 * The resource behind pRes is gone, or is about to stand for a new one: drop
 * its number, so a pointer the allocator hands out again is numbered afresh
 * instead of answering with the old resource's id.
 */
PH7_PRIVATE void PH7_VmResourceForget(ph7_vm *pVm,void *pRes)
{
	void *pRec = 0;
	if( pVm == 0 || pRes == 0 ){
		return;
	}
	if( SyHashDeleteEntry(&pVm->hResourceId,(const void *)&pRes,sizeof(void *),&pRec) == SXRET_OK && pRec ){
		SyMemBackendPoolFree(&pVm->sAllocator,pRec);
	}
}
/*
 * php's stat cache (php_stat in ext/standard/filestat.c) holds ONE answer for a
 * stat and one for an lstat, keyed by the name asked, and drops them whenever the
 * plain-files layer does something that may have changed one: a plain stream is
 * opened, read, written or flushed, a plain path is unlinked, renamed, removed,
 * touched or has its owner or mode changed -- and a plain path's own stat takes
 * the entry over. A userland wrapper's unlink() or rename() drops NOTHING, which
 * is why php answers is_file('vfs://f') TRUE after unlink('vfs://f') until
 * clearstatcache().
 *
 * PHL serves only the WRAPPER half from a cache (the plain files answer from the
 * system every time), so all those events collapse into one counter that the
 * plain layer bumps and the cache compares against: a bump can only cost an
 * extra url_stat() call, never an answer php would not give.
 */
static sxu32 g_nPhlStatEpoch = 1;
PH7_PRIVATE void PH7_VfsStatChanged(void)
{
	g_nPhlStatEpoch++;
	if( g_nPhlStatEpoch == 0 ){
		g_nPhlStatEpoch = 1;
	}
}
PH7_PRIVATE sxu32 PH7_VfsStatEpoch(void)
{
	return g_nPhlStatEpoch;
}
/*
 * php opened a stream here that it never hands to the script -- a
 * DirectoryIterator's directory stream -- and it took a resource number.
 */
PH7_PRIVATE void PH7_VmResourceSkip(ph7_vm *pVm)
{
	if( pVm ){
		pVm->nResourceIdNext++;
	}
}
/*
 * ...and the resource that number turns out to stand for, once the call that
 * took it succeeds: numbered and registered, so get_resources() lists it.
 */
PH7_PRIVATE void PH7_VmResourceBindId(ph7_vm *pVm,void *pRes,sxu32 nId)
{
	if( pVm && pRes && nId ){
		(void)VmResourceIdBind(pVm,pRes,nId);
	}
}
/*
 * php's CLI registers STDIN, STDOUT and STDERR before the script runs, so they
 * are resources 1, 2 and 3 whether or not the script ever names them, and the
 * script's own first resource is 4. PHL makes the three handles on demand;
 * each takes its reserved number when it is made.
 */
/*
 * Remove a constant from this VM: ph7_delete_constant() without the API's
 * locking, for the engine's own use. Answers PH7_OK, or SXERR_NOTFOUND.
 */
PH7_PRIVATE int PH7_VmDeleteConstant(ph7_vm *pVm,const char *zName)
{
	ph7_constant *pCons;
	/* Query the constant hashtable -- under php's matching rule, so a namespaced
	 * name reaches the entry it was folded into (PH7_VmConstantFetch). */
	SyHashEntry *pEntry = PH7_VmConstantFetch(pVm,zName,SyStrlen(zName),1);
	if( pEntry == 0 ){
		return SXERR_NOTFOUND;
	}
	pCons = (ph7_constant *)SyHashEntryGetUserData(pEntry);
	SyHashDeleteEntry2(pEntry);
	/* A name that WAS a constant is not any more, and the entry every LOADC site
	 * that resolved to it remembers is about to be freed (PH7_VmConstSiteAnswer). */
	pVm->nConstGen++;
	SyMemBackendFree(&pVm->sAllocator,(void *)SyStringData(&pCons->sName));
	if( pCons->zKey ){
		SyMemBackendFree(&pVm->sAllocator,pCons->zKey);
	}
	SyMemBackendPoolFree(&pVm->sAllocator,pCons);
	return PH7_OK;
}
PH7_PRIVATE void PH7_VmResourceIdStdio(ph7_vm *pVm,void *pRes,sxu32 nId)
{
	/* php's cli-server has no standard handles to reserve numbers for (see
	 * PH7_VM_CONFIG_HTTP_REQUEST): one made there is numbered like any other. */
	VmResourceIdBind(pVm,pRes,pVm->bHttpContext ? 0 : nId);
}
/*
 * Drop the resource-id registry, freeing each phl_res_id record. Ids restart
 * after the standard handles for the next run, matching a fresh php process;
 * the handles themselves outlive a reset, so they keep their numbers.
 */
static void VmResetResourceIds(ph7_vm *pVm)
{
	SyHashEntry *pEntry;
	pVm->nOpenResId = 0;
	pVm->pOpenResStream = 0;
	pVm->pOpenResHandle = 0;
	if( SyHashTotalEntry(&pVm->hResourceId) == 0 ){
		pVm->nResourceIdNext = PH7_RES_ID_FIRST;
		return;
	}
	SyHashResetLoopCursor(&pVm->hResourceId);
	while( (pEntry = SyHashGetNextEntry(&pVm->hResourceId)) != 0 ){
		if( pEntry->pUserData ){
			SyMemBackendPoolFree(&pVm->sAllocator,pEntry->pUserData);
		}
	}
	SyHashRelease(&pVm->hResourceId);
	SyHashInit(&pVm->hResourceId,&pVm->sAllocator,0,0);
	pVm->nResourceIdNext = PH7_RES_ID_FIRST;
	VmResourceIdBind(pVm,pVm->pStdin,1);
	VmResourceIdBind(pVm,pVm->pStdout,2);
	VmResourceIdBind(pVm,pVm->pStderr,3);
}
/*
 * Reset a Virtual Machine to its post-compile (PH7_VmMakeReady) state so the
 * same compiled program can be executed again (compile-once / execute-many).
 *
 * Definitions are preserved (treated like compile-time state): the bytecode,
 * the operand stack, the function/class/interface tables, user-defined constants
 * (a re-run define() overwrites the value in place: nRunGen tells it from a
 * redefinition inside one run, which php refuses), included-file markers
 * (so include_once/require_once stay satisfied — definitions and their
 * define()s survive without re-compiling), the literal pool, the cached
 * interface pointers, the output-consumer configuration and the IO streams.
 *
 * Per-execution state is cleared: global variables and the global frame, the
 * superglobals (re-fed afterwards via PH7_VM_CONFIG_HTTP_REQUEST), function and
 * class statics, run-time closures, the output buffers and response headers, the
 * exception/error-handler state, the reference table and every object/array
 * reserved during the run.
 *
 * Object __destruct methods are NOT run during reset (see bInReset) — releasing
 * the pool runs engine-level teardown only, matching PH7's prior behaviour where
 * global-scope destructors never fired.
 */
PH7_PRIVATE sxi32 PH7_VmReset(ph7_vm *pVm)
{
	sxu32 nWater,n;
	if( pVm->nMagic != PH7_VM_RUN && pVm->nMagic != PH7_VM_EXEC ){
		return SXERR_CORRUPT;
	}
	if( pVm->bRanUnits || pVm->iMainDefer ){
		/* What an include or eval() declared cannot be taken back, and php starts
		 * every request without it: the next request recompiles instead (the
		 * -S server drops a VM whose reset fails). Reusing it skipped every
		 * include_once'd file and redeclared every included function. A main
		 * script compiled at exec, behind an auto_prepend_file, is such a unit too. */
		return SXERR_LOCKED;
	}
	nWater = pVm->nSuperBaseline;
	/* The $GLOBALS array is normally protected from deletion; drop the guard so
	 * its hashmap is actually released below, then rebuilt by CreateSuper. */
	pVm->pGlobal = 0;
	/* Defensive: a bound-closure $this transient is consumed within the same OP_CALL it is set,
	 * so it is normally 0 here. But if a prior request aborted (e.g. OOM) between set and consume,
	 * a stale pointer must not survive into the next reused (-S server) request — the object pool
	 * is about to be truncated, which would dangle it. Just null it (the pool free reclaims the
	 * object); unref'ing here would race the teardown below. */
	pVm->pClosureThis = 0;
	pVm->pClosureScope = 0;
	pVm->pCallClosure = 0;
	SyZero(pVm->apFilterIn,sizeof(pVm->apFilterIn)); /* the pool they lived in is going */
	pVm->nSessHeldIdx = SXU32_HIGH;
	pVm->bClosureUnbound = 0;
	pVm->pClosureMethodCls = 0;
	/* Suppress user __destruct while we tear down the per-exec object pool: the
	 * reference table is gone and $GLOBALS is nulled, so running arbitrary PHP
	 * here is unsafe. Engine memory is still reclaimed. Mirrors prior behaviour
	 * (global destructors never ran). */
	pVm->bInReset = 1;
	/* (0) Forget every buffered cycle root. The object pool is about to go, and a
	 * row that outlived it would name freed memory on the next run. */
	PH7_GcResetBuffer(&(*pVm));
	/* (1) Unlink the whole reference table while frames and objects are intact. */
	VmResetRefTable(&(*pVm));
	/* (1b) The pending-free list names functions the wholesale teardown below is
	 * about to free anyway; forget it rather than leave rows pointing at them. */
	SySetReset(&pVm->aDeadClosure);
	SySetReset(&pVm->aAnonTpl);
	SySetReset(&pVm->aListSrcFree);
	pVm->bClosurePurge = 0;
	/* (2) Free run-time closures and reset every function/method static sentinel
	 * in a single pass over hFunction. User-defined constants are treated like
	 * function/class registrations and intentionally persist across reuse (a
	 * re-run define() overwrites the value in place -- see nRunGen). */
	VmResetFunctionState(&(*pVm));
	/* (3) Release every object/variable reserved during the run. Re-reading the
	 * used count each iteration tolerates a destructor reserving a fresh slot. */
	for( n = nWater ; n < pVm->aMemObj.nUsed ; ++n ){
		ph7_value *pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,n);
		if( pObj ){
			PH7_MemObjRelease(pObj);
		}
	}
	/* (4) Free the class static typed-property slots (instance ones are already
	 * gone — object release in step 3 removes each instance's own slot). */
	VmResetTypedSlots(&(*pVm));
	/* (4b) Drop the resource-id registry: the resources it named are gone with
	 * the object pool, and a re-executed program should number from 1 again. */
	VmResetResourceIds(&(*pVm));
	/* (5) Unwind any active frames back to none. */
	while( pVm->pFrame ){
		VmLeaveFrame(&(*pVm));
	}
	/* Object teardown is complete; user __destruct may run normally again. */
	pVm->bInReset = 0;
	/* (6) Truncate the object pool back to the watermark and forget stale free
	 * slots (their indices no longer exist). Fully-free trailing segments are
	 * returned by VmMemPoolTruncate. */
	VmMemPoolTruncate(&pVm->aMemObj,nWater);
	/* (7) Reset the superglobal name table and namespace scratch. */
	SyHashRelease(&pVm->hSuper);
	SyHashInit(&pVm->hSuper,&pVm->sAllocator,0,0);
	SyZero(pVm->aSuperFirst,sizeof(pVm->aSuperFirst));
	pVm->pSettling = 0;
	/* A reused VM (the -S server, the in-process .phpt runner) starts the next run
	 * with the bytecode of the last one still holding its screened-at stamps. */
	pVm->nCallableGen++;
	pVm->nConstGen++;
	pVm->nRunGen++;
	/* (8) Drain remaining per-exec containers. */
	SySetReset(&pVm->aSelf);
	/* Shutdown callbacks are normally drained+released by VmInvokeShutdownCallbacks
	 * at the end of exec; release any that survived an abandoned run (e.g. exit()
	 * inside a shutdown callback) so their owned callback/arg values don't leak. */
	for( n = 0 ; n < SySetUsed(&pVm->aShutdown) ; ++n ){
		VmShutdownCB *pCB = (VmShutdownCB *)SySetAt(&pVm->aShutdown,n);
		if( pCB ){
			PH7_VmShutdownCBRelease(&(*pVm),pCB);
		}
	}
	SySetReset(&pVm->aShutdown);
	PH7_VmTicksRelease(&(*pVm));
	/* Stage 2b: free any leftover per-activation exception clones (an
	 * aborted program can leave entries behind). */
	VmExcReleaseAll(&(*pVm),&pVm->aException);
	SySetReset(&pVm->aException);
	SySetReset(&pVm->aFinallyAction);
	pVm->pPendingException = 0;
	pVm->pInflightException = 0;
	pVm->nInflightExcBase = 0;
	VmClearResumeTarget(&(*pVm));
	pVm->nBoundaryRc = 0;
	PH7_CmpRefusalClear(&(*pVm));
	pVm->pConstEvalClass = 0;
	pVm->nConstEvalDepth = 0;
	pVm->pConstCycleAttr = 0;
	pVm->pConstCycleClass = 0;
	SySetReset(&pVm->aMagicGuard);
	SySetReset(&pVm->aShutClose);
	{
		/* Drop any pending write-back entries (each owns one instance ref;
		 * MAGIC entries own a name blob; scratch slots die with aMemObj) */
		VmHookRmw *aRmw = (VmHookRmw *)SySetBasePtr(&pVm->aHookRmw);
		sxu32 nRmw = SySetUsed(&pVm->aHookRmw);
		sxu32 iRmw;
		for( iRmw = 0 ; iRmw < nRmw ; ++iRmw ){
			SyBlobRelease(&aRmw[iRmw].sName);
			PH7_ClassInstanceUnref(aRmw[iRmw].pThis);
		}
		SySetReset(&pVm->aHookRmw);
	}
	if( pVm->pMagicSetThis ){
		PH7_ClassInstanceUnref(pVm->pMagicSetThis);
		pVm->pMagicSetThis = 0;
	}
	SyBlobRelease(&pVm->sMagicSetName);
	if( pVm->pHookSetThis ){
		PH7_ClassInstanceUnref(pVm->pHookSetThis);
		pVm->pHookSetThis = 0;
	}
	pVm->pHookSetAttr = 0;
	if( pVm->pMagicCallThis ){
		PH7_ClassInstanceUnref(pVm->pMagicCallThis);
		pVm->pMagicCallThis = 0;
	}
	pVm->pMagicCallClass = 0;
	pVm->pMagicCallLsb = 0;
	SyBlobRelease(&pVm->sMagicCallName);
	pVm->nExceptDepth = 0;
	/* spl_autoload_register() callbacks are per request */
	for( n = 0 ; n < SySetUsed(&pVm->aAutoload) ; ++n ){
		VmAutoloadCB *pCB = (VmAutoloadCB *)SySetAt(&pVm->aAutoload,n);
		if( pCB && !pCB->bHole ){
			PH7_MemObjRelease(&pCB->sCallback);
			PH7_MemObjRelease(&pCB->sInvoke);
		}
	}
	SySetReset(&pVm->aAutoload);
	pVm->nAutoloadTable = 0;
	/* ...and so is the extension list they are searched with. */
	SyBlobReset(&pVm->sAutoloadExt);
	SyBlobAppend(&pVm->sAutoloadExt,PH7_SPL_AUTOLOAD_EXT,sizeof(PH7_SPL_AUTOLOAD_EXT)-1);
	/* The reentrancy guard is empty outside an active autoload (the common case);
	 * only rebuild the table when an aborted autoload left entries behind. */
	if( SyHashTotalEntry(&pVm->hAutoloadActive) ){
		SyHashRelease(&pVm->hAutoloadActive);
		SyHashInit(&pVm->hAutoloadActive,&pVm->sAllocator,0,0);
	SyHashInit(&pVm->hWeakCell,&pVm->sAllocator,0,0);
	}
	/* Output buffers */
	for( n = 0 ; n < SySetUsed(&pVm->aOB) ; ++n ){
		VmObEntry *pOb = (VmObEntry *)SySetAt(&pVm->aOB,n);
		if( pOb ){
			PH7_MemObjRelease(&pOb->sCallback);
			SyBlobRelease(&pOb->sOB);
		}
	}
	SySetReset(&pVm->aOB);
	pVm->nObDepth = 0;
	pVm->bObDeactivated = 0;
	PH7_VmUrlRewriterReset(&(*pVm));   /* php's request end deactivates it */
	/* (9) Rebuild the global frame and the superglobals. */
	{
		sxi32 rc = VmEnterFrame(&(*pVm),0,0,0);
		if( rc == SXRET_OK ){
			rc = PH7_HashmapCreateSuper(&(*pVm));
		}
		if( rc != SXRET_OK ){
			return rc;
		}
	}
	/* (10) Re-mount the static/const attribute slots of every class. First
	 * invalidate every const/static slot index across ALL classes: the object
	 * pool was truncated, so the old indexes are stale, and the mount loop
	 * (plus the on-demand constant evaluator it can trigger) skips attributes
	 * whose nIdx is already set. Enum case singletons re-materialize lazily. */
	{
		SyHashEntry *pEntry;
		SyHashResetLoopCursor(&pVm->hClass);
		while( (pEntry = SyHashGetNextEntry(&pVm->hClass)) != 0 ){
			ph7_class *pClass = (ph7_class *)pEntry->pUserData;
			ph7_class_attr *pAttr;
			SyHashEntry *pAttrEntry;
			SyHashResetLoopCursor(&pClass->hAttr);
			while( (pAttrEntry = SyHashGetNextEntry(&pClass->hAttr)) != 0 ){
				pAttr = (ph7_class_attr *)pAttrEntry->pUserData;
				if( pAttr->iFlags & (PH7_CLASS_ATTR_CONSTANT|PH7_CLASS_ATTR_STATIC) ){
					pAttr->nIdx = SXU32_HIGH;
					pAttr->iFlags &= ~PH7_CLASS_ATTR_EVALING;
				}
			}
			/* Constants live in the separate hConst namespace; invalidate their
			 * slots too so VM reuse re-evaluates them. */
			SyHashResetLoopCursor(&pClass->hConst);
			while( (pAttrEntry = SyHashGetNextEntry(&pClass->hConst)) != 0 ){
				pAttr = (ph7_class_attr *)pAttrEntry->pUserData;
				pAttr->nIdx = SXU32_HIGH;
				pAttr->iFlags &= ~PH7_CLASS_ATTR_EVALING;
			}
			pClass->iFlags &= ~PH7_CLASS_CONSTS_DONE;
			/* ...and so are the resolved instance defaults (aDefCache): the
			 * slots were reserved at run time, above the baseline, so the
			 * truncation handed them back -- a later request's `new` copied
			 * whatever value took the slot next. The next resolution refills. */
			SySetReset(&pClass->aDefCache);
			pClass->bDefsResolved = 0;
		}
		/* Restart object handle ids per exec so a reused VM (e.g. the -S server)
		 * looks like a fresh process, matching PH7_VmMakeReady() -- before the
		 * remount, whose defaults can build objects. */
		pVm->nNextObjId = 1;
		SySetReset(&pVm->aFreeObjId);
		SySetReset(&pVm->aNewObjId);
		pVm->nTakenObjId = 0;
		SyHashResetLoopCursor(&pVm->hClass);
		while( (pEntry = SyHashGetNextEntry(&pVm->hClass)) != 0 ){
			sxi32 rc = VmMountUserClassAttrs(&(*pVm),(ph7_class *)pEntry->pUserData);
			if( rc != SXRET_OK ){
				return rc;
			}
		}
	}
	/* php's configuration is per REQUEST: every directive a run moved goes back
	 * to its startup value, and so does the default zone and its latch. */
	SyMemcpy(pVm->zBootTz,pVm->zDefTz,sizeof(pVm->zDefTz));
	pVm->nDefTz = pVm->nBootTz;
	pVm->bDefTzExplicit = 0;
	PH7_VmIniRestoreAll(&(*pVm));
	/* (11) Reset the remaining scalar/per-exec fields. */
	SyBlobReset(&pVm->sConsumer);
	pVm->nOutputLen = 0;
	VmReinitMemObj(&(*pVm),&pVm->sExec);
	PH7_VmReleaseResponseHeaders(pVm);
	/* 0 is php's "no code set": a CLI run reads FALSE until something sets
	 * one, and a request-driven run is put at 200 when the request arrives. */
	pVm->iResponseStatus = 0;
	SyBlobReset(&pVm->sStatusLine);
	SyBlobReset(&pVm->sSapiMimeType);
	pVm->bContentTypeSet = 0;
	pVm->bHeadersSent = 0;
	pVm->bProgramSentHeaders = 0;
	SyBlobReset(&pVm->sOutStartFile);
	pVm->nOutStartLine = 0;
	if( pVm->bHeaderCb ){
		PH7_MemObjRelease(&pVm->sHeaderCb);
		pVm->bHeaderCb = 0;
	}
	SyBlobReset(&pVm->sSessStartFile);
	pVm->nSessStartLine = 0;
	pVm->bHttpContext = 0;
	VmReinitMemObj(&(*pVm),&pVm->sExceptionCB);
	VmReinitMemObj(&(*pVm),&pVm->sErrCB);
	pVm->iErrCBLevels = 0;
	VmReleaseHandlerStack(&pVm->aExceptionCBSaved);
	VmReleaseHandlerStack(&pVm->aErrCBSaved);
	VmReinitMemObj(&(*pVm),&pVm->sAssertCallback);
	/* The session's userland save handler belongs to the request that installed
	 * it; a reused VM (the -S server's) must not route the next request's store
	 * through the previous script's object. */
	VmReinitMemObj(&(*pVm),&pVm->sSessHandler);
	pVm->bSessOpened = 0;
	pVm->bSessParentOpen = 0;
	pVm->bSessDefaultMod = 0;
	pVm->bSessCloseAtExit = 0;
	pVm->bSessAtExit = 0;
	pVm->bSessVars = 0;
	SyBlobReset(&pVm->sSessData);
	pVm->json_rc = JSON_ERROR_NONE;
#ifdef PH7_ENABLE_PCRE
	pVm->iPcreLastError = 0;
#endif
#ifdef PH7_ENABLE_LIBXML
	/* Drop the libxml error queue and the previous request's documents */
	PH7_LibxmlVmReset(&(*pVm));
#endif
#ifdef PH7_ENABLE_SQLITE
	/* Close the previous request's databases: a reused VM (the -S server's)
	 * must not answer the next request through a handle that request opened. */
	PH7_PdoVmReset(&(*pVm));
	PH7_Sqlite3VmReset(&(*pVm));
#endif
#ifdef PH7_ENABLE_CURL
	/* Same rule for the previous request's curl handles, which hold sockets
	 * and a connection cache of their own. */
	PH7_CurlVmReset(&(*pVm));
#endif
#if defined(PH7_ENABLE_NET) && !defined(PH7_DISABLE_BUILTIN_FUNC)
	/* And every ext/sockets descriptor: a reused VM must not leave the previous
	 * request's listener bound to its port. */
	PH7_SocketsVmReset(&(*pVm));
#endif
	/* php's "last opened directory stream" is per REQUEST: a reused VM must not
	 * let readdir() with no argument reach the previous one's handle. */
	pVm->pLastDir = 0;
#ifdef PH7_ENABLE_ZLIB
	/* And its deflate/inflate contexts: a z_stream's window is libz's own
	 * allocation, which the wholesale release below would not reach. */
	PH7_ZlibVmReset(&(*pVm));
	PH7_ZipVmReset(&(*pVm));
#endif
#ifdef PH7_ENABLE_OPENSSL
	/* And every certificate, key and signing request still held: each is
	 * OpenSSL's own allocation, outside the backend the release below wipes. */
	PH7_SslVmReset(&(*pVm));
#endif
	/* And every archive it opened: php's phar cache is per-request too. */
	PH7_PharVmReset(&(*pVm));
	/* Drop the stream contexts this run created, the default one included: a
	 * reused VM (the -S server's) must not answer the next request from the
	 * previous one's stream_context_set_default(). */
	PH7_StreamCtxVmReset(&(*pVm));
	/* And every filter INSTANCE it created: a chain that was never removed
	 * still owns memory the next request must not inherit. */
	PH7_StreamFilterVmReset(&(*pVm));
	/* And the last http:// exchange's response headers, for the same reason:
	 * http_get_last_response_headers() must not answer the previous request's. */
	PH7_HttpClearResponseHeaders(&(*pVm));
	pVm->iCmpCallbackExc = 0;
	pVm->bHaltRequested = 0;
	pVm->bFatalBailout = 0;
	pVm->iExitStatus = 0;
	pVm->nSpreadCallBase = 0;
	VmSpreadCaptureReset(pVm);
	pVm->nRecursionDepth = 0;
	pVm->pActiveCtx = 0;
	pVm->pCurFiber = 0;
	pVm->pCoalesceObj = 0;
	pVm->bCoalesceArmed = 0;
	VmReinitMemObj(&(*pVm),&pVm->sCoalesceKey);
	/* Set the ready flag */
	pVm->nMagic = PH7_VM_RUN;
	return SXRET_OK;
}
/*
 * Release a Virtual Machine.
 * Every virtual machine must be destroyed in order to avoid memory leaks.
 */
PH7_PRIVATE sxi32 PH7_VmRelease(ph7_vm *pVm)
{
	/* Set the stale magic number */
	pVm->nMagic = PH7_VM_STALE;
	/* A timer still armed would fire into whatever runs next in this process */
	PH7_VmApplyTimeLimit(pVm,0);
#ifdef PH7_ENABLE_PCRE
	PH7_PcreVmRelease(pVm);
#endif
#ifdef PH7_ENABLE_LIBXML
	/* Free the libxml document registry (libxml2 allocations live outside
	 * SyMemBackend, so the wholesale release below would leak them). */
	PH7_LibxmlVmRelease(pVm);
#endif
#ifdef PH7_ENABLE_SQLITE
	/* Same rule for the sqlite3 handles behind still-open PDO objects. */
	PH7_PdoVmRelease(pVm);
	PH7_Sqlite3VmRelease(pVm);
#endif
#ifdef PH7_ENABLE_CURL
	/* Same rule for the libcurl handles behind still-open CurlHandle objects. */
	PH7_CurlVmRelease(pVm);
#endif
#if defined(PH7_ENABLE_NET) && !defined(PH7_DISABLE_BUILTIN_FUNC)
	/* Same rule for the descriptors behind still-open Socket objects. */
	PH7_SocketsVmRelease(pVm);
#endif
#ifdef PH7_ENABLE_ZLIB
	/* Same rule for the z_streams behind still-open Deflate/InflateContexts. */
	PH7_ZlibVmRelease(pVm);
	/* ...and for the archives behind still-open ZipArchives, whose entry
	 * tables are this allocator's but whose lifetime is not the object's. */
	PH7_ZipVmRelease(pVm);
#endif
#ifdef PH7_ENABLE_OPENSSL
	/* Same rule for the X509/EVP_PKEY handles behind still-open objects. */
	PH7_SslVmRelease(pVm);
#endif
	/* ext/pcntl put a C signal handler in front of this VM's handler table;
	 * every disposition it took over goes back to SIG_DFL before the allocator
	 * that table lives in disappears. */
	PH7_PcntlVmRelease(pVm);
	/* ...and for the syslog prefix a still-open openlog() points at. */
	PH7_SyslogVmRelease(pVm);
	PH7_PharVmRelease(pVm);
	/* Same rule for the OS directory streams behind still-open directory
	 * iterators: the DIR lives outside the backend. */
	PH7_SplDirVmRelease(pVm);
	SySetRelease(&pVm->aDeadClosure);
	SySetRelease(&pVm->aAnonTpl);
	SySetRelease(&pVm->aListSrcFree);
	PH7_GcRelease(pVm);
	/* Release the private memory subsystem */
	SyMemBackendRelease(&pVm->sAllocator);
	return SXRET_OK;
}
/*
 * Initialize a foreign function call context.
 * The context in which a foreign function executes is stored in a ph7_context object.
 * A pointer to a ph7_context object is always first parameter to application-defined foreign
 * functions.
 * The application-defined foreign function implementation will pass this pointer through into
 * calls to dozens of interfaces,these includes ph7_result_int(), ph7_result_string(), ph7_result_value(),
 * ph7_context_new_scalar(), ph7_context_alloc_chunk(), ph7_context_output(), ph7_context_throw_error()
 * and many more. Refer to the C/C++ Interfaces documentation for additional information.
 */
PH7_PRIVATE sxi32 VmInitCallContext(
	ph7_context *pOut,    /* Call Context */
	ph7_vm *pVm,          /* Target VM */
	ph7_user_func *pFunc, /* Foreign function to execute shortly */
	ph7_value *pRet,      /* Store return value here*/
	sxi32 iFlags          /* Control flags */
	)
{
	pOut->pFunc = pFunc;
	pOut->pVm   = pVm;
	SySetInit(&pOut->sVar,&pVm->sAllocator,sizeof(ph7_value *));
	SySetInit(&pOut->sChunk,&pVm->sAllocator,sizeof(ph7_aux_data));
	/* Assume a null return value */
	MemObjSetType(pRet,MEMOBJ_NULL);
	pOut->pRet = pRet;
	pOut->iFlags = iFlags;
	pOut->nThrowRc = 0; /* Set by PH7_VmThrowException, read back by VmHostFuncThrowRc */
	pOut->pArgMap = 0; /* Set by the OP_CALL dispatcher for named-arg-aware builtins */
	/* Native-method receiver: left empty here and filled in by the OP_CALL dispatcher
	 * for a VM_FUNC_NATIVE callee only, so a plain host function always sees 0. The
	 * sThis view stays uninitialized until PH7_ContextThisValue() asks for it —
	 * bThisInit is the gate, and VmReleaseCallContext tears it down. */
	pOut->pThis = 0;
	pOut->pCalledClass = 0;
	pOut->bThisInit = 0;
	/* Only the scratch context a native PROPERTY handler runs on carries one; every
	 * ordinary call leaves it empty, so a refusal there throws as it always did. */
	pOut->pPropCtx = 0;
	return SXRET_OK;
}
/*
 * Release a foreign function call context and cleanup the mess
 * left behind.
 */
PH7_PRIVATE void VmReleaseCallContext(ph7_context *pCtx)
{
	sxu32 n;
	if( pCtx->bThisInit ){
		/* The lazy $this view. It only ever aliases the receiver (MEMOBJ_OBJ pointing
		 * at pThis without a refcount bump — see PH7_ContextThisValue), so releasing
		 * it must NOT unref the instance: clear the object flag first and let
		 * PH7_MemObjRelease free nothing but the (empty) blob. */
		pCtx->sThis.iFlags = MEMOBJ_NULL;
		pCtx->sThis.x.pOther = 0;
		PH7_MemObjRelease(&pCtx->sThis);
		pCtx->bThisInit = 0;
	}
	if( SySetUsed(&pCtx->sVar) > 0 ){
		ph7_value **apObj = (ph7_value **)SySetBasePtr(&pCtx->sVar);
		for( n = 0 ; n < SySetUsed(&pCtx->sVar) ; ++n ){
			ph7_value *pObj;
			apObj = (ph7_value **)SySetBasePtr(&pCtx->sVar);
			pObj = apObj[n];
			if( pObj == 0 ){
				/* Already released */
				continue;
			}
			/* cleared first: what the release runs (a destructor, a resource's
			 * close) may release a value of this same context */
			apObj[n] = 0;
			PH7_MemObjRelease(pObj);
			SyMemBackendPoolFree(&pCtx->pVm->sAllocator,pObj);
		}
	}
	/* released whether or not anything is left in it: a call that released
	 * every value it made has an empty set holding its buffer still */
	SySetRelease(&pCtx->sVar);
	if( SySetUsed(&pCtx->sChunk) > 0 ){
		ph7_aux_data *aAux;
		void *pChunk;
		/* Automatic release of dynamically allocated chunk
		 * using [ph7_context_alloc_chunk()].
		 */
		aAux = (ph7_aux_data *)SySetBasePtr(&pCtx->sChunk);
		for( n = 0; n < SySetUsed(&pCtx->sChunk) ; ++n ){
			pChunk = aAux[n].pAuxData;
			/* Release the chunk */
			if( pChunk ){
				SyMemBackendFree(&pCtx->pVm->sAllocator,pChunk);
			}
		}
		SySetRelease(&pCtx->sChunk);
	}
}
/*
 * Release a ph7_value allocated from the body of a foreign function.
 * Refer to [ph7_context_release_value()] for additional information.
 */
PH7_PRIVATE void PH7_VmReleaseContextValue(
	ph7_context *pCtx, /* Call context */
	ph7_value *pValue  /* Release this value */
	)
{
	if( pValue == 0 ){
		/* NULL value is a harmless operation */
		return;
	}
	if( SySetUsed(&pCtx->sVar) > 0 ){
		ph7_value **apObj = (ph7_value **)SySetBasePtr(&pCtx->sVar);
		sxu32 n,nUsed = SySetUsed(&pCtx->sVar);
		/* From the newest end: a builtin that makes and releases one value per
		 * element (a match, an array entry) releases what it made last, and a
		 * scan from the front over every slot it ever filled made each such loop
		 * quadratic -- preg_match_all() over a million matches took seconds per
		 * hundred thousand. A released slot at the end is dropped, so the set
		 * stays as short as what is still alive; the teardown below frees the
		 * rest in the order they were made, as before. */
		for( n = nUsed ; n > 0 ; --n ){
			if( apObj[n - 1] == pValue ){
				PH7_MemObjRelease(pValue);
				SyMemBackendPoolFree(&pCtx->pVm->sAllocator,pValue);
				/* Mark as released */
				apObj[n - 1] = 0;
				while( nUsed > 0 && apObj[nUsed - 1] == 0 ){
					nUsed--;
				}
				SySetTruncate(&pCtx->sVar,nUsed);
				break;
			}
		}
	}
}
/*
 * Pop and release as many memory object from the operand stack -- the DEEPEST
 * first, as php frees a call's arguments and an instruction's operands (first
 * to last): it is the order their destructors run and their handles go back.
 */
PH7_PRIVATE void VmPopOperand(
	ph7_value **ppTos, /* Operand stack */
	sxi32 nPop         /* Total number of memory objects to pop */
	)
{
	ph7_value *pTos = *ppTos;
	sxi32 n;
	for( n = nPop - 1 ; n >= 0 ; --n ){
		PH7_MemObjRelease(&pTos[-n]);
	}
	/* Top of the stack */
	*ppTos = nPop > 0 ? &pTos[-nPop] : pTos;
}
/*
 * Reserve a memory object.
 * Return a pointer to the raw ph7_value on success. NULL on failure.
 */
PH7_PRIVATE ph7_value * PH7_ReserveMemObj(ph7_vm *pVm)
{
	ph7_value *pObj = 0;
	sxu32 nIdx;
	/* Check for a free slot. The head is a slot index, and the freed slot's own
	 * (dead) nIdx word holds the next one -- one load past the bounds test, the
	 * same shape as the SySetPop of the stack this replaced. The PH7_MemObjInit
	 * below is what takes MEMOBJ_POOLFREE back off: every acquire runs it, so the
	 * bit means "on the list" and nothing else. */
	nIdx = SXU32_HIGH; /* cc warning */
	if( pVm->aMemObj.nFreeHead != SXU32_HIGH ){
		nIdx = pVm->aMemObj.nFreeHead;
		pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nIdx);
		if( pObj == 0 || (pObj->iFlags & MEMOBJ_POOLFREE) == 0 ){
			/* Stale or corrupted chain (defensive -- truncate clears the head and
			 * clears the bit): abandon it rather than hand out a LIVE slot. */
			pVm->aMemObj.nFreeHead = SXU32_HIGH;
			pObj = 0;
		}else{
			pVm->aMemObj.nFreeHead = pObj->nIdx;
		}
	}
	if( pObj == 0 ){
		/* Reserve a new memory object */
		pObj = VmReserveMemObj(&(*pVm),&nIdx);
		if( pObj == 0 ){
			return 0;
		}
	}
	/* Set a null default value */
	PH7_MemObjInit(&(*pVm),pObj);
	pObj->nIdx = nIdx;
	return pObj;
}
/*
 * The same, answering the index too: a slot from the free list first. The raw
 * reserve (VmReserveMemObj) only ever APPENDS, so a caller that took it for a
 * slot that dies again -- a closure's static, given back with the closure; a
 * user filter's by-reference $consumed -- never got a freed index back, and the
 * pool grew by one value per closure per static (~90 bytes) for good.
 */
PH7_PRIVATE ph7_value * PH7_ReserveMemObjIdx(ph7_vm *pVm,sxu32 *pIndex)
{
	ph7_value *pObj = PH7_ReserveMemObj(&(*pVm));
	if( pObj ){
		*pIndex = pObj->nIdx;
	}
	return pObj;
}
/*
 * Insert an entry by reference (not copy) in the given hashmap.
 */
/*
 * The place a MAIN-script variable holds among its peers (1-based), or 0 for any
 * other name. The ranks are the compiled-variable order -- the parser's record,
 * sorted by line the way a function's is (VmFuncCvOrder) -- built once.
 */
static sxu32 VmMainCvRank(ph7_vm *pVm,const char *zName,sxu32 nByte)
{
	SyHashEntry *pEntry;
	if( !pVm->bMainCvRanked ){
		VmCvSrc *aSrc = (VmCvSrc *)SySetBasePtr(&pVm->aMainCvSrc);
		sxu32 n = SySetUsed(&pVm->aMainCvSrc),i,j;
		sxu32 *aOrd = n ? (sxu32 *)SyMemBackendAlloc(&pVm->sAllocator,n * sizeof(sxu32)) : 0;
		pVm->bMainCvRanked = 1;
		if( aOrd ){
			for( i = 0 ; i < n ; ++i ){
				/* stable insertion sort of the record's indices by line */
				for( j = i ; j > 0 && aSrc[aOrd[j-1]].nLine > aSrc[i].nLine ; --j ){
					aOrd[j] = aOrd[j-1];
				}
				aOrd[j] = i;
			}
			{
				/* `foreach ($a as $k => $v)`: php's compiler takes the VALUE before the
				 * key, the parser met the key first -- VmFuncCvOrder's rule, for the
				 * main program's own foreach loops. */
				VmInstr *aInstr = (VmInstr *)SySetBasePtr(&pVm->aByteCode);
				sxu32 nInstr = SySetUsed(&pVm->aByteCode),k;
				for( k = 0 ; k < nInstr ; ++k ){
					const ph7_foreach_info *pInfo;
					sxu32 iKey = SXU32_HIGH,iVal = SXU32_HIGH;
					if( aInstr[k].iOp != PH7_OP_FOREACH_INIT || aInstr[k].p3 == 0 ){
						continue;
					}
					pInfo = (const ph7_foreach_info *)aInstr[k].p3;
					if( pInfo->sKey.nByte < 1 || pInfo->sValue.nByte < 1 ){
						continue;
					}
					for( j = 0 ; j < n ; ++j ){
						const SyString *pN = &aSrc[aOrd[j]].sName;
						if( pN->nByte == pInfo->sKey.nByte && SyMemcmp(pN->zString,pInfo->sKey.zString,pN->nByte) == 0 ){
							iKey = j;
						}else if( pN->nByte == pInfo->sValue.nByte && SyMemcmp(pN->zString,pInfo->sValue.zString,pN->nByte) == 0 ){
							iVal = j;
						}
					}
					if( iKey != SXU32_HIGH && iVal != SXU32_HIGH && iKey < iVal
					 && aSrc[aOrd[iKey]].nLine == aInstr[k].nLine && aSrc[aOrd[iVal]].nLine == aInstr[k].nLine ){
						sxu32 nV = aOrd[iVal];
						for( j = iVal ; j > iKey ; --j ){
							aOrd[j] = aOrd[j-1];
						}
						aOrd[iKey] = nV;
					}
				}
			}
			for( i = 0 ; i < n ; ++i ){
				SyHashInsert(&pVm->hMainCvRank,(const void *)aSrc[aOrd[i]].sName.zString,
					aSrc[aOrd[i]].sName.nByte,SX_INT_TO_PTR(i + 1));
			}
			SyMemBackendFree(&pVm->sAllocator,aOrd);
		}
	}
	pEntry = SyHashGet(&pVm->hMainCvRank,(const void *)zName,nByte);
	return pEntry ? (sxu32)SX_PTR_TO_INT(pEntry->pUserData) : 0;
}
static sxu32 VmGlobalsNodeRank(ph7_vm *pVm,ph7_hashmap_node *pNode)
{
	if( pNode->iType != HASHMAP_BLOB_NODE ){
		return 0;
	}
	return VmMainCvRank(pVm,(const char *)SyBlobData(&pNode->xKey.sKey),SyBlobLength(&pNode->xKey.sKey));
}
/*
 * php attaches every compiled variable of the main script to the global symbol
 * table before the script runs, so one created late still LISTS where its
 * compiled position puts it: after the startup superglobals and the main
 * variables ahead of it, before anything else created since (a dynamic name, an
 * include's variable, a superglobal named later). pNode was just appended.
 */
static void VmGlobalsPlaceCv(ph7_vm *pVm,ph7_hashmap *pMap,ph7_hashmap_node *pNode)
{
	ph7_hashmap_node *pAt = PH7_HashmapFirst(pMap);
	sxu32 nRank = VmGlobalsNodeRank(pVm,pNode),n;
	if( nRank == 0 ){
		return;
	}
	for( n = 0 ; n < pVm->nGlobalsHead && pAt && pAt != pNode ; ++n ){
		pAt = pAt->pPrev;
	}
	for( ; pAt && pAt != pNode ; pAt = pAt->pPrev ){
		sxu32 nAt = VmGlobalsNodeRank(pVm,pAt);
		if( nAt == 0 || nAt > nRank ){
			break;
		}
	}
	if( pAt == 0 || pAt == pNode ){
		return; /* its place is where it was appended */
	}
	/* Unlink the newest node... */
	if( pNode->pPrev ){
		pNode->pPrev->pNext = pNode->pNext;
	}else{
		pMap->pTail = pNode->pNext;
	}
	if( pNode->pNext ){
		pNode->pNext->pPrev = pNode->pPrev;
	}else{
		pMap->pHead = pNode->pPrev;
	}
	/* ...and put it on pAt's older side. */
	pNode->pPrev = pAt;
	pNode->pNext = pAt->pNext;
	if( pAt->pNext ){
		pAt->pNext->pPrev = pNode;
	}else{
		pMap->pHead = pNode;
	}
	pAt->pNext = pNode;
}
PH7_PRIVATE sxi32 VmHashmapRefInsert(
	ph7_hashmap *pMap, /* Target hashmap */
	const char *zKey,  /* Entry key */
	sxu32 nByte,       /* Key length */
	sxu32 nRefIdx      /* Entry index in the object pool */
	)
{
	ph7_value sKey;
	sxu32 nEntry = pMap->nEntry;
	sxi32 rc;
	PH7_MemObjInitFromString(pMap->pVm,&sKey,0);
	PH7_MemObjStringAppend(&sKey,zKey,nByte);
	/* Perform the insertion */
	rc = PH7_HashmapInsertByRef(&(*pMap),&sKey,nRefIdx);
	PH7_MemObjRelease(&sKey);
	if( rc == SXRET_OK && pMap == pMap->pVm->pGlobal && pMap->pVm->bGlobalsArranged
	 && pMap->nEntry > nEntry && PH7_HashmapLast(pMap) ){
		VmGlobalsPlaceCv(pMap->pVm,pMap,PH7_HashmapLast(pMap));
	}
	return rc;
}
/*
 * The write side of php 8.1's $GLOBALS semantics: `$GLOBALS['x'] = $v` (or
 * `=& $v`) from ANY scope behaves like a global-frame `$x = $v`, so a new
 * key must create a real global variable — linked into the bottom frame's
 * hVar and registered by reference in the $GLOBALS hashmap, exactly like a
 * variable created by top-level code — so later reads and writes alias one
 * slot. Called from the hashmap layer when an insertion targets pGlobal.
 *   - pValue mode (nRefIdx == SXU32_HIGH): the named global receives a copy
 *     of pValue (NULL pValue nullifies), overwriting an existing global or
 *     superglobal in place.
 *   - reference mode (nRefIdx != SXU32_HIGH): the name is bound to that
 *     existing memobj slot ($GLOBALS['y'] =& $x). An EXISTING name is
 *     RE-BOUND (PH7_VmRebindVarSlot), the same rule OP_STORE_REF applies to
 *     a plain variable.
 */
PH7_PRIVATE sxi32 PH7_VmInstallGlobalVar(ph7_vm *pVm,const char *zName,sxu32 nByte,ph7_value *pValue,sxu32 nRefIdx)
{
	VmFrame *pFrame = pVm->pFrame;
	SyHashEntry *pEntry;
	ph7_value *pObj;
	int bSuper;
	char *zDup;
	sxu32 nIdx;
	sxi32 rc;
	/* Walk down to the global frame */
	while( pFrame->pParent ){
		pFrame = pFrame->pParent;
	}
	/* An existing global (or superglobal) is overwritten in place */
	pEntry = PH7_VmSuperGet(&(*pVm),zName,nByte);
	if( pEntry && (sxu32)SX_PTR_TO_INT(pEntry->pUserData) == pVm->nGlobalIdx ){
		/* $GLOBALS['GLOBALS'] = ... must NOT clobber the live $GLOBALS slot:
		 * php creates an ordinary symbol-table entry named GLOBALS while the
		 * auto-global keeps resolving to the array. Fall through to the
		 * create-a-real-entry path (the hSuper lookup still wins for reads
		 * of $GLOBALS itself). */
		pEntry = 0;
	}
	bSuper = pEntry != 0;
	if( pEntry == 0 ){
		pEntry = SyHashGet(&pFrame->hVar,(const void *)zName,nByte);
	}
	if( pEntry ){
		if( nRefIdx != SXU32_HIGH ){
			/* `$GLOBALS['y'] =& $x` on an EXISTING global re-binds it, exactly as
			 * `$y = &$x` in global scope does (PH7_VmRebindVarSlot). */
			PH7_VmRebindVarSlot(&(*pVm),pFrame,pEntry,zName,nByte,nRefIdx);
			return SXRET_OK;
		}
		pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,(sxu32)SX_PTR_TO_INT(pEntry->pUserData));
		if( pObj == 0 ){
			return SXERR_NOTFOUND;
		}
		if( pValue ){
			PH7_MemObjStore(pValue,pObj);
		}else{
			PH7_MemObjToNull(pObj);
		}
		if( bSuper ){
			/* A superglobal $GLOBALS does not list yet is put there by the write,
			 * as php's symbol-table store does. */
			VmGlobalsJoin(&(*pVm),zName,nByte,0);
		}
		return SXRET_OK;
	}
	if( nRefIdx == SXU32_HIGH ){
		/* Reserve a fresh slot for the new global */
		pObj = PH7_ReserveMemObj(&(*pVm));
		if( pObj == 0 ){
			return SXERR_MEM;
		}
		nIdx = pObj->nIdx;
	}else{
		/* Reference assignment: bind the name to the existing slot */
		pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nRefIdx);
		if( pObj == 0 ){
			return SXERR_NOTFOUND;
		}
		nIdx = nRefIdx;
	}
	zDup = SyMemBackendStrDup(&pVm->sAllocator,zName,nByte);
	if( zDup == 0 ){
		if( nRefIdx == SXU32_HIGH ){
			/* Return the reserved slot to the free pool (as VmExtractMemObj
			 * does) so an OOM here doesn't burn aMemObj slots. */
			VmMemPoolFreeSlot(&pVm->aMemObj,nIdx);
		}
		return SXERR_MEM;
	}
	rc = SyHashInsert(&pFrame->hVar,(const void *)zDup,nByte,SX_INT_TO_PTR(nIdx));
	if( rc != SXRET_OK ){
		if( nRefIdx == SXU32_HIGH ){
			VmMemPoolFreeSlot(&pVm->aMemObj,nIdx);
		}
		SyMemBackendFree(&pVm->sAllocator,zDup);
		return rc;
	}
	/* Register in the $GLOBALS array (by reference, like any global) */
	VmHashmapRefInsert(pVm->pGlobal,zName,nByte,nIdx);
	PH7_VmRefObjInstall(&(*pVm),nIdx,SyHashLastEntry(&pFrame->hVar),0,0);
	if( nRefIdx == SXU32_HIGH ){
		pObj->nIdx = nIdx;
		if( pValue ){
			PH7_MemObjStore(pValue,pObj);
		}
	}
	return SXRET_OK;
}
/*
 * Extract a variable value from the top active VM frame.
 * Return a pointer to the variable value on success.
 * NULL otherwise (non-existent variable/Out-of-memory,...).
 *
 * pnIdx, when given, receives the SLOT the name resolved to -- which the value's own
 * nIdx does not always carry (a superglobal's does not), and which the caller cannot
 * ask for afterwards without repeating the lookup this function just did.
 */
static ph7_value * VmExtractMemObjEx(
	ph7_vm *pVm,           /* Target VM */
	const SyString *pName, /* Variable name */
	int bDup,              /* True to duplicate variable name */
	int bCreate,           /* True to create the variable if non-existent */
	sxu32 *pnIdx           /* OUT: the slot the name is bound to (may be NULL) */
	)
{
	int bNullify = FALSE;
	SyHashEntry *pEntry;
	VmFrame *pFrame;
	ph7_value *pObj;
	sxu32 nIdx;
	sxi32 rc;
	/* Point to the top active frame */
	pFrame = pVm->pFrame;
	pFrame = VmSkipExceptionFrames(pFrame);
	/* Perform the lookup */
	if( pName == 0 ){
		static const SyString sAnnon = { " " , sizeof(char) };
		pName = &sAnnon;
		/* Always nullify the object */
		bNullify = TRUE;
		bDup = FALSE;
	}else if( pName->nByte < 1 ){
		/* php's variable named "" (`${''}`, `$$n` with $n = ''): a variable
		 * like any other, kept under the empty key. */
		static const SyString sEmpty = { "" , 0 };
		pName = &sEmpty;
		bDup = FALSE;
	}
	/* Check the superglobals table first */
	pEntry = PH7_VmSuperGet(&(*pVm),pName->zString,pName->nByte);
	if( pEntry == 0 ){
		/* Query the top active frame */
		pEntry = SyHashGet(&pFrame->hVar,(const void *)pName->zString,pName->nByte);
		if( pEntry == 0 ){
			char *zName = (char *)pName->zString;
			VmSlot sLocal;
			if( !bCreate ){
				/* Do not create the variable,return NULL instead */
				return 0;
			}
			/* No such variable,automatically create a new one and install
			 * it in the current frame.
			 */
			pObj = PH7_ReserveMemObj(&(*pVm));
			if( pObj == 0 ){
				return 0;
			}
			nIdx = pObj->nIdx;
			if( bDup ){
				/* Duplicate name */
				zName = SyMemBackendStrDup(&pVm->sAllocator,pName->zString,pName->nByte);
				if( zName == 0 ){
					return 0;
				}
			}
			/* Link to the top active VM frame */
			rc = SyHashInsert(&pFrame->hVar,zName,pName->nByte,SX_INT_TO_PTR(nIdx));
			if( rc != SXRET_OK ){
				/* Return the slot to the free pool */
				VmMemPoolFreeSlot(&pVm->aMemObj,nIdx);
				if( bDup ){
					SyMemBackendFree(&pVm->sAllocator,zName);
				}
				return 0;
			}
			if( bDup && pFrame->pParent != 0 ){
				/* the copy is this activation's, and goes with it (a global's
				 * name lives as long as the VM) */
				SySetPut(&pFrame->aDupName,(const void *)&zName);
			}
			if( pFrame->pParent != 0 ){
				/* Local variable */
				sLocal.nIdx = nIdx;
				SySetPut(&pFrame->sLocal,(const void *)&sLocal);
			}else if( !PH7_VmVarNameIsInternal(pName->zString,pName->nByte) ){
				/* Register in the $GLOBALS array */
				VmHashmapRefInsert(pVm->pGlobal,pName->zString,pName->nByte,nIdx);
			}
			/* Install in the reference table */
			PH7_VmRefObjInstall(&(*pVm),nIdx,SyHashLastEntry(&pFrame->hVar),0,0);
			/* Save object index */
			pObj->nIdx = nIdx;
		}else{
			/* Extract variable contents */
			nIdx = (sxu32)SX_PTR_TO_INT(pEntry->pUserData);
			pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nIdx);
			if( bNullify && pObj ){
				PH7_MemObjRelease(pObj);
			}
		}
	}else{
		/* Superglobal */
		nIdx = (sxu32)SX_PTR_TO_INT(pEntry->pUserData);
		if( pVm->nSuperUndef > 0 && VmSuperIsUndef(&(*pVm),nIdx) ){
			/* $_SESSION before anything defined it, or a superglobal unset(): a read
			 * finds nothing, and a write defines it, as php's symbol-table store
			 * does. */
			if( !bCreate ){
				return 0;
			}
			VmGlobalsJoin(&(*pVm),pName->zString,pName->nByte,0);
		}
		pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nIdx);
	}
	if( pnIdx ){
		*pnIdx = nIdx;
	}
	return pObj;
}
PH7_PRIVATE ph7_value * VmExtractMemObj(
	ph7_vm *pVm,           /* Target VM */
	const SyString *pName, /* Variable name */
	int bDup,              /* True to duplicate variable name */
	int bCreate            /* True to create the variable if non-existent */
	)
{
	return VmExtractMemObjEx(&(*pVm),pName,bDup,bCreate,0);
}
/*
 * Number a body's variables, once, from the body itself.
 *
 * Every instruction that names a variable the compiler wrote down -- OP_LOAD and
 * OP_STORE with a p3 -- gets a small NUMBER in its nSite, and the running frame then
 * answers that number out of an array instead of hashing the name (see VmFrame's
 * aLocalSlot). Two instructions naming the same variable get the same number, so the
 * frame holds one entry per NAME and not one per site.
 *
 * Names are compared by ADDRESS, which is exact and not an approximation: the compiler
 * interns every variable name it emits into one VM-lifetime buffer (pGen->hVar), so
 * within a body the same spelling is the same pointer. Two pointers for one spelling
 * would only cost a body two numbers for one name, which stays correct -- both entries
 * hold the same slot and both are emptied together.
 *
 * A body with more distinct names than PH7_VAR_SLOT_MAX numbers its most REFERENCED
 * ones: the pass counts static references first and hands the numbers out in that
 * order, so what a hot loop reads is what fits. The rest keep nSite = 0 and take the
 * hash path, exactly as every site did before this existed.
 *
 * Lazy and self-computing, like nMaxStack: a body that has not been walked yet just
 * walks. There is no path that can produce a WRONG number -- an unwalked body has 0
 * everywhere, which means "ask the table".
 */
#define VM_LOCAL_SCAN_MAX 32   /* distinct names the pass will rank; past this it stops
                                * counting and numbers what it has. A body naming more
                                * than this has long since stopped fitting the frame, and
                                * the three arrays below are C STACK -- 352 bytes at this
                                * width, which matters on a 16-frame embedded target. */
static int VmInstrNamesVar(const VmInstr *pInstr)
{
	return ( pInstr->iOp == PH7_OP_LOAD || pInstr->iOp == PH7_OP_STORE ) && pInstr->p3 != 0;
}
static void VmNumberLocals(VmInstr *aInstr,sxu32 nInstr,sxu16 *pnName)
{
	const char *azName[VM_LOCAL_SCAN_MAX];
	sxu16 aRef[VM_LOCAL_SCAN_MAX];   /* references, then re-used as name -> number+1 */
	sxu8 aRank[VM_LOCAL_SCAN_MAX];
	sxu32 nName = 0;
	sxu32 i,j,n;
	*pnName = 0;
	if( aInstr == 0 ){
		return;
	}
	/* Pass one: the distinct names, and how many instructions reach for each. */
	for( i = 0 ; i < nInstr ; ++i ){
		const char *zName;
		if( !VmInstrNamesVar(&aInstr[i]) ){
			continue;
		}
		zName = (const char *)aInstr[i].p3;
		/* The length belongs to the name and not to the execution: measure it here,
		 * once, for the handlers that used to call SyStrlen on every pass. */
		if( aInstr[i].nAux == 0 ){
			aInstr[i].nAux = (sxu32)SyStrlen(zName);
		}
		for( j = 0 ; j < nName ; ++j ){
			if( azName[j] == zName ){
				if( aRef[j] < SXU16_HIGH ){
					aRef[j]++;   /* a count that saturates still ranks first */
				}
				break;
			}
		}
		if( j == nName ){
			if( nName >= VM_LOCAL_SCAN_MAX ){
				continue;
			}
			azName[nName] = zName;
			aRef[nName] = 1;
			nName++;
		}
	}
	if( nName < 1 ){
		return;
	}
	/* Rank by static reference count, first appearance breaking ties -- an insertion
	 * sort over at most VM_LOCAL_SCAN_MAX entries, run once per body. aRank[k] is the
	 * name that gets number k. */
	for( i = 0 ; i < nName ; ++i ){
		for( j = i ; j > 0 && aRef[aRank[j-1]] < aRef[i] ; --j ){
			aRank[j] = aRank[j-1];
		}
		/* aRank holds name INDICES, so VM_LOCAL_SCAN_MAX must fit an sxu8. */
		aRank[j] = (sxu8)i;
	}
	n = nName > PH7_VAR_SLOT_MAX ? PH7_VAR_SLOT_MAX : nName;
	/* aRef is re-used as name -> number+1, so pass two is a single lookup. */
	for( i = 0 ; i < nName ; ++i ){
		aRef[i] = 0;
	}
	for( i = 0 ; i < n ; ++i ){
		aRef[aRank[i]] = (sxu16)(i + 1);
	}
	/* Pass two: stamp the number on every instruction that names one. */
	for( i = 0 ; i < nInstr ; ++i ){
		const char *zName;
		if( !VmInstrNamesVar(&aInstr[i]) ){
			continue;
		}
		zName = (const char *)aInstr[i].p3;
		for( j = 0 ; j < nName ; ++j ){
			if( azName[j] == zName ){
				aInstr[i].nSite = aRef[j];
				break;
			}
		}
	}
	*pnName = (sxu16)n;
}
/*
 * Number a function body if it has not been numbered, and tell the frame about to run
 * it which body its numbers belong to. One branch per activation; the walk itself
 * happens once per function for the life of the VM.
 */
static void VmFrameNumberBody(VmFrame *pFrame,ph7_vm_func *pFunc)
{
	if( !pFunc->bNumbered ){
		VmNumberLocals((VmInstr *)SySetBasePtr(&pFunc->aByteCode),
			SySetUsed(&pFunc->aByteCode),&pFunc->nLocalName);
		pFunc->bNumbered = 1;
	}
	if( pFunc->nLocalName > 0 ){
		pFrame->pCodeBase = (const VmInstr *)SySetBasePtr(&pFunc->aByteCode);
	}
}
/*
 * Forget where this frame's variables live. Called from the doors that can move a NAME
 * to a different slot; a door that only ever INSTALLS a name the frame did not have
 * does not need it, because a lookup that found nothing is never filed.
 */
PH7_PRIVATE void VmVarMemoFlush(VmFrame *pFrame)
{
	sxu32 i;
	for( i = 0 ; i < PH7_VAR_SLOT_MAX ; ++i ){
		pFrame->aLocalSlot[i] = 0;
	}
}
/*
 * VmExtractMemObj for a name the CALLER guarantees outlives the lookup -- a variable
 * name the compiler interned into the bytecode, and nothing else.
 *
 * Every variable access consults the superglobal table and then hashes the name into
 * the frame's symbol table; measured on the ecosystem gate's phpcs step that was the
 * largest single row in the engine's whole name-lookup census, and the hash is over a
 * name whose answer cannot change between two accesses in the same frame unless
 * something re-binds it. So the answer is remembered on the frame, BY NUMBER (see
 * VmFrame's aLocalSlot), and the second and later reads of a variable inside one
 * activation cost an array index.
 *
 * nSlot is the number the body gave this name plus one, and aCode the instruction
 * array it was numbered in -- 0 for a caller that has neither, which then pays the
 * lookup it always did. The aCode compare is what keeps an included unit, an eval and
 * a default-argument mini-program from reading numbers that are not theirs: they share
 * the frame, so their instructions must not index its array.
 *
 * bDup is deliberately absent: a name that has to be COPIED to become a symbol-table
 * key is by definition not one that outlives the lookup.
 */
PH7_PRIVATE ph7_value * PH7_VmExtractVarSlot(
	ph7_vm *pVm,           /* Target VM */
	const SyString *pName, /* Variable name -- interned, NUL-terminated, VM-lifetime */
	int bCreate,           /* True to create the variable if non-existent */
	sxu32 nSlot,           /* The body's number for this name, plus one (0 = none) */
	const VmInstr *aCode   /* The instruction array nSlot was numbered in */
	)
{
	VmFrame *pFrame;
	ph7_value *pObj;
	sxu32 nIdx;
	if( pName->nByte < 1 || pName->zString == 0 ){
		return VmExtractMemObjEx(&(*pVm),pName,FALSE,bCreate,0);
	}
	pFrame = VmSkipExceptionFrames(pVm->pFrame);
	if( nSlot > 0 && pFrame->pCodeBase == aCode ){
		sxu32 nCached = pFrame->aLocalSlot[nSlot - 1];
		if( nCached > 0 ){
			pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nCached - 1);
			if( pObj ){
				return pObj;
			}
		}
	}else{
		nSlot = 0;
	}
	nIdx = SXU32_HIGH;
	pObj = VmExtractMemObjEx(&(*pVm),pName,FALSE,bCreate,&nIdx);
	if( pObj && nSlot > 0 && nIdx != SXU32_HIGH ){
		/* VmExtractMemObjEx may have grown the frame chain's tables, but never the
		 * chain itself, so the frame the answer belongs to is still this one. */
		pFrame->aLocalSlot[nSlot - 1] = nIdx + 1;
	}
	return pObj;
}
/*
 * The script arguments: $argv is an ordinary GLOBAL in php (not a superglobal --
 * a function does not see it, and the built-in server has none), which the
 * first PH7_VM_CONFIG_ARGV_ENTRY creates. NULL when there is none.
 */
PH7_PRIVATE ph7_value * PH7_VmGlobalArgv(ph7_vm *pVm)
{
	VmFrame *pFrame = pVm->pFrame;
	SyHashEntry *pEntry;
	if( pFrame == 0 ){
		return 0;
	}
	while( pFrame->pParent ){
		pFrame = pFrame->pParent;
	}
	pEntry = SyHashGet(&pFrame->hVar,(const void *)"argv",sizeof("argv")-1);
	if( pEntry == 0 ){
		return 0;
	}
	return (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,(sxu32)SX_PTR_TO_INT(pEntry->pUserData));
}
/*
 * php CLI's $_SERVER and $_ENV (php_cli's sapi_cli_register_variables): the
 * environment, in its own order, goes into $_ENV when variables_order has E and
 * into $_SERVER when it has S; $_SERVER then gets PHP_SELF, SCRIPT_NAME,
 * SCRIPT_FILENAME, PATH_TRANSLATED, DOCUMENT_ROOT, REQUEST_TIME_FLOAT,
 * REQUEST_TIME, argv and argc. For -r or stdin code the script is "Standard
 * input code" and the two file names are empty. Without the letter the array
 * is still there, empty.
 */
static sxi32 VmBuildCliServer(ph7_vm *pVm,const char *zScript,char **azEnv)
{
	ph7_value *pServer,*pEnv,*pKey,*pVal,*pArgv;
	const char *zSelf = zScript ? zScript : "Standard input code";
	const char *zFile = zScript ? zScript : "";
	int bE = 0,bS = 0;
	double rNow;
	SyBlob sOrder;
	sxu32 n;
	SyBlobInit(&sOrder,&pVm->sAllocator);
	PH7_VmIniGetStr(&(*pVm),"variables_order",&sOrder);
	for( n = 0 ; n < SyBlobLength(&sOrder) ; ++n ){
		char c = ((const char *)SyBlobData(&sOrder))[n];
		bE |= (c == 'E' || c == 'e');
		bS |= (c == 'S' || c == 's');
	}
	SyBlobRelease(&sOrder);
	pServer = ph7_new_array(&(*pVm));
	pEnv = ph7_new_array(&(*pVm));
	pKey = ph7_new_scalar(&(*pVm));
	pVal = ph7_new_scalar(&(*pVm));
	if( pServer == 0 || pEnv == 0 || pKey == 0 || pVal == 0 ){
		return SXERR_MEM;
	}
	for( ; azEnv && *azEnv && (bE || bS) ; ++azEnv ){
		const char *zEq = *azEnv;
		while( *zEq && *zEq != '=' ){
			zEq++;
		}
		if( *zEq != '=' ){
			continue;
		}
		ph7_value_string(pKey,*azEnv,(int)(zEq - *azEnv));
		ph7_value_string(pVal,zEq+1,-1);
		if( bS ){
			ph7_array_add_elem(pServer,pKey,pVal);
		}
		if( bE ){
			ph7_array_add_elem(pEnv,pKey,pVal);
		}
		ph7_value_reset_string_cursor(pKey);
		ph7_value_reset_string_cursor(pVal);
	}
	if( bS ){
		static const char * const azSelf[] = { "PHP_SELF", "SCRIPT_NAME" };
		static const char * const azFile[] = { "SCRIPT_FILENAME", "PATH_TRANSLATED" };
		for( n = 0 ; n < 2 ; ++n ){
			ph7_value_string(pVal,zSelf,-1);
			ph7_array_add_strkey_elem(pServer,azSelf[n],pVal);
			ph7_value_reset_string_cursor(pVal);
		}
		for( n = 0 ; n < 2 ; ++n ){
			ph7_value_string(pVal,zFile,-1);
			ph7_array_add_strkey_elem(pServer,azFile[n],pVal);
			ph7_value_reset_string_cursor(pVal);
		}
		ph7_value_string(pVal,"",0);
		ph7_array_add_strkey_elem(pServer,"DOCUMENT_ROOT",pVal);
		rNow = PH7_VmNowFloat(&(*pVm));
		ph7_value_double(pVal,rNow);
		ph7_array_add_strkey_elem(pServer,"REQUEST_TIME_FLOAT",pVal);
		ph7_value_int64(pVal,(ph7_int64)rNow);
		ph7_array_add_strkey_elem(pServer,"REQUEST_TIME",pVal);
		pArgv = PH7_VmGlobalArgv(&(*pVm));
		if( pArgv && (pArgv->iFlags & MEMOBJ_HASHMAP) ){
			ph7_array_add_strkey_elem(pServer,"argv",pArgv);
			ph7_value_int64(pVal,(ph7_int64)((ph7_hashmap *)pArgv->x.pOther)->nEntry);
			ph7_array_add_strkey_elem(pServer,"argc",pVal);
		}
	}
	ph7_vm_config(&(*pVm),PH7_VM_CONFIG_CREATE_SUPER,"_SERVER",pServer);
	ph7_vm_config(&(*pVm),PH7_VM_CONFIG_CREATE_SUPER,"_ENV",pEnv);
	ph7_release_value(&(*pVm),pVal);
	ph7_release_value(&(*pVm),pKey);
	ph7_release_value(&(*pVm),pEnv);
	ph7_release_value(&(*pVm),pServer);
	return SXRET_OK;
}
/* $_ENV for the built-in server: the environment when variables_order has E. */
static void VmFillEnvSuper(ph7_vm *pVm,char **azEnv,int *pbS)
{
	ph7_value *pEnv,*pKey,*pVal;
	int bE = 0;
	SyBlob sOrder;
	sxu32 n;
	SyBlobInit(&sOrder,&pVm->sAllocator);
	PH7_VmIniGetStr(&(*pVm),"variables_order",&sOrder);
	*pbS = 0;
	for( n = 0 ; n < SyBlobLength(&sOrder) ; ++n ){
		char c = ((const char *)SyBlobData(&sOrder))[n];
		bE |= (c == 'E' || c == 'e');
		*pbS |= (c == 'S' || c == 's');
	}
	SyBlobRelease(&sOrder);
	pEnv = ph7_new_array(&(*pVm));
	pKey = ph7_new_scalar(&(*pVm));
	pVal = ph7_new_scalar(&(*pVm));
	if( pEnv && pKey && pVal ){
		for( ; bE && azEnv && *azEnv ; ++azEnv ){
			const char *zEq = *azEnv;
			while( *zEq && *zEq != '=' ){
				zEq++;
			}
			if( *zEq != '=' ){
				continue;
			}
			ph7_value_string(pKey,*azEnv,(int)(zEq - *azEnv));
			ph7_value_string(pVal,zEq+1,-1);
			ph7_array_add_elem(pEnv,pKey,pVal);
			ph7_value_reset_string_cursor(pKey);
			ph7_value_reset_string_cursor(pVal);
		}
		ph7_vm_config(&(*pVm),PH7_VM_CONFIG_CREATE_SUPER,"_ENV",pEnv);
	}
	if( pVal ){ ph7_release_value(&(*pVm),pVal); }
	if( pKey ){ ph7_release_value(&(*pVm),pKey); }
	if( pEnv ){ ph7_release_value(&(*pVm),pEnv); }
}
/* The keys php -S registers first, in its order (sapi_cli_server_register_variables);
 * every other one follows in the order it was set, then the request time. */
static const char * const azHttpServerHead[] = {
	"DOCUMENT_ROOT", "REMOTE_ADDR", "REMOTE_PORT", "SERVER_SOFTWARE", "SERVER_PROTOCOL",
	"SERVER_NAME", "SERVER_PORT", "REQUEST_URI", "REQUEST_METHOD", "SCRIPT_NAME",
	"SCRIPT_FILENAME", "PATH_INFO", "PHP_SELF", "QUERY_STRING"
};
static int VmHttpServerRestWalker(ph7_value *pKey,ph7_value *pValue,void *pUserData)
{
	ph7_value *pOut = (ph7_value *)pUserData;
	sxu32 n;
	int nKey = 0;
	const char *zKey;
	if( ph7_value_is_string(pKey) ){
		zKey = ph7_value_to_string(pKey,&nKey);
		for( n = 0 ; n < SX_ARRAYSIZE(azHttpServerHead) ; ++n ){
			if( (sxu32)nKey == SyStrlen(azHttpServerHead[n])
			 && SyMemcmp(zKey,azHttpServerHead[n],(sxu32)nKey) == 0 ){
				return PH7_OK;
			}
		}
		if( (nKey == (int)sizeof("REQUEST_TIME")-1 && SyMemcmp(zKey,"REQUEST_TIME",(sxu32)nKey) == 0)
		 || (nKey == (int)sizeof("REQUEST_TIME_FLOAT")-1
		  && SyMemcmp(zKey,"REQUEST_TIME_FLOAT",(sxu32)nKey) == 0) ){
			return PH7_OK;
		}
	}
	ph7_array_add_elem(pOut,pKey,pValue);
	return PH7_OK;
}
static sxi32 VmFinishHttpServer(ph7_vm *pVm,char **azEnv)
{
	ph7_value *pServer = PH7_VmExtractSuper(&(*pVm),"_SERVER",sizeof("_SERVER")-1);
	ph7_value *pOut,*pVal;
	double rNow;
	int bS;
	sxu32 n;
	VmFillEnvSuper(&(*pVm),azEnv,&bS);
	if( pServer == 0 || (pServer->iFlags & MEMOBJ_HASHMAP) == 0 ){
		return SXRET_OK;
	}
	pOut = ph7_new_array(&(*pVm));
	pVal = ph7_new_scalar(&(*pVm));
	if( pOut == 0 || pVal == 0 ){
		return SXERR_MEM;
	}
	if( bS ){
		for( n = 0 ; n < SX_ARRAYSIZE(azHttpServerHead) ; ++n ){
			ph7_value *pElem = ph7_array_fetch(pServer,azHttpServerHead[n],-1);
			if( pElem ){
				ph7_array_add_strkey_elem(pOut,azHttpServerHead[n],pElem);
			}
		}
		ph7_array_walk(pServer,VmHttpServerRestWalker,pOut);
		rNow = PH7_VmNowFloat(&(*pVm));
		ph7_value_double(pVal,rNow);
		ph7_array_add_strkey_elem(pOut,"REQUEST_TIME_FLOAT",pVal);
		ph7_value_int64(pVal,(ph7_int64)rNow);
		ph7_array_add_strkey_elem(pOut,"REQUEST_TIME",pVal);
	}
	ph7_vm_config(&(*pVm),PH7_VM_CONFIG_CREATE_SUPER,"_SERVER",pOut);
	ph7_release_value(&(*pVm),pVal);
	ph7_release_value(&(*pVm),pOut);
	return SXRET_OK;
}
/*
 * Extract a superglobal variable such as $_GET,$_POST,$_HEADERS,....
 * Return a pointer to the variable value on success.NULL otherwise.
 */
PH7_PRIVATE ph7_value * PH7_VmExtractSuper(
	ph7_vm *pVm,       /* Target VM */
	const char *zName, /* Superglobal name: NOT NULL TERMINATED */
	sxu32 nByte        /* zName length */
	)
{
	SyHashEntry *pEntry;
	ph7_value *pValue;
	sxu32 nIdx;
	/* Query the superglobal table */
	pEntry = PH7_VmSuperGet(&(*pVm),zName,nByte);
	if( pEntry == 0 ){
		/* No such entry */
		return 0;
	}
	/* Extract the superglobal index in the global object pool */
	nIdx = SX_PTR_TO_INT(pEntry->pUserData);
	/* Extract the variable value  */
	pValue = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nIdx);
	return pValue;
}
/*
 * Perform a raw hashmap insertion.
 * Refer to the [PH7_VmConfigure()] implementation for additional information.
 */
PH7_PRIVATE sxi32 PH7_VmHashmapInsert(
	ph7_hashmap *pMap,  /* Target hashmap  */
	const char *zKey,   /* Entry key */
	int nKeylen,        /* zKey length*/
	const char *zData,  /* Entry data */
	int nLen            /* zData length */
	)
{
	ph7_value sKey,sValue;
	sxi32 rc;
	PH7_MemObjInitFromString(pMap->pVm,&sKey,0);
	PH7_MemObjInitFromString(pMap->pVm,&sValue,0);
	if( zKey ){
		if( nKeylen < 0 ){
			nKeylen = (int)SyStrlen(zKey);
		}
		PH7_MemObjStringAppend(&sKey,zKey,(sxu32)nKeylen);
	}
	if( zData ){
		if( nLen < 0 ){
			/* Compute length automatically */
			nLen = (int)SyStrlen(zData);
		}
		PH7_MemObjStringAppend(&sValue,zData,(sxu32)nLen);
	}
	/* Perform the insertion. A NULL zKey means "append": pass a NULL key, NOT the empty
	 * string sKey — an empty string is a real key now ($a[""]), it no longer collapses
	 * into an automatic index. $argv is built through here, so getting this wrong files
	 * every argument under "". */
	rc = PH7_HashmapInsert(&(*pMap),zKey ? &sKey : 0,&sValue);
	PH7_MemObjRelease(&sKey);
	PH7_MemObjRelease(&sValue);
	return rc;
}
/*
 * Parse a php.ini boolean value the way zend_ini does: "on"/"yes"/"true"
 * (case-insensitive) are true, any other string is true iff it parses as a
 * non-zero integer ("1" -> on; "0"/""/"off"/"false"/"no" -> off).
 */
static int VmIniBool(const char *zValue,sxu32 nValue)
{
	sxi64 iVal = 0;
	if( nValue == 0 ){
		return 0;
	}
	if( (nValue == 2 && SyStrnicmp(zValue,"on",2) == 0)
	 || (nValue == 3 && SyStrnicmp(zValue,"yes",3) == 0)
	 || (nValue == 4 && SyStrnicmp(zValue,"true",4) == 0) ){
		return 1;
	}
	SyStrToInt64(zValue,nValue,(void *)&iVal,0);
	return iVal != 0;
}
/*
 * php's php.ini VALUE grammar, over one directive's value.
 *
 * An ini value is not a literal. zend_ini_parser reads it as an expression over
 * `|`, `&`, `^`, unary `~` and `!` and parentheses, in which a bare identifier
 * stands for the constant of that name -- which is what makes
 * `error_reporting = E_ALL & ~E_DEPRECATED` mean 22527 rather than 0. Three
 * facts about it are not the C ones and were all read off php 8.5:
 *
 *   . The three binary operators share ONE precedence and associate left, so
 *     `1 | 2 & 4` is `(1|2) & 4` = 0 where C reads it as 1. The unary pair binds
 *     tighter and nests (`~~2` is 2).
 *   . Operands are STRINGS. zend_ini_do_op() runs each side through atoi(),
 *     computes in a 32-bit int, and writes the decimal text of the result back
 *     as the value -- so an undefined constant is its own name (and therefore
 *     0), a quoted "E_ALL" is four letters and not 30719, and adjacent pieces
 *     concatenate: `E_NOTICE E_WARNING` is the string "8 2", which is 8.
 *   . A value carrying no operator at all keeps its substituted TEXT. That text
 *     is what ini_get() shows and what ini_restore() re-applies, so it is what
 *     gets stored, not the number it happens to read as.
 *
 * The boolean words are a whole-value shape rather than an operand: `On` is 1
 * even in `On|E_NOTICE`, where the word itself still commits and the `|` is
 * a separate syntax error over the leftover text (see VmIniEvalValue).
 */
#define VM_INI_EXPR_MAX_DEPTH 32
/*
 * What php's ini parser would report over one value, in the pieces its
 * ini_error() prints. php names the token it could not take, and it has three
 * ways of naming one: zTok is the SYMBOL its grammar declares for a token made
 * of more than one shape (`TC_CONSTANT`, `TC_NUMBER`, `TC_STRING`, `TC_RAW`,
 * `TC_DOLLAR_CURLY`), cChar is the byte itself for the tokens bison prints as
 * a quoted character, and neither set means the value ran out -- which php
 * names END_OF_LINE and dates to the line after the directive. bExpect adds
 * the token list it appends when the stop happened inside an unclosed '('.
 * bSet is the whole question "was this value a syntax error", which is what
 * decides both the warning and php's abort of the rest of the source.
 */
typedef struct VmIniBad VmIniBad;
struct VmIniBad {
	int bSet;
	const char *zTok;
	int cChar;
	int bExpect;
	/* An expect-list that is not the value grammar's own: `${` has two of its
	 * own (TC_VARNAME, and "TC_FALLBACK or '}'"), so the list is text here
	 * rather than the single flag bExpect still carries. */
	const char *zExpect;
	/* How many lines below the directive's own the stop happened. A value is
	 * one scanner input and a double-quoted run inside it crosses newlines,
	 * so `x = "a\nb")` is dated to the line the `)` is written on and not to
	 * the line `x` is. Only the double-quoted run moves it: php's raw-string
	 * rule is a single match that never touches the line counter. */
	sxu32 nLine;
};
typedef struct VmIniExpr VmIniExpr;
struct VmIniExpr {
	ph7_vm *pVm;
	const char *zCur;
	const char *zEnd;
	/* Newlines a double-quoted run carried the scanner over before the stop --
	 * php's ST_DOUBLE_QUOTES counts every one of them, and dates whatever it
	 * reports next that many lines below the directive. */
	sxu32 nLine;
	/* A raw string with no closing quote: php's `['][^']*[']` is ONE match, so
	 * it does not match at all and the scanner runs off the end of the source.
	 * Whatever the value already holds still commits; only a value that had
	 * nothing yet becomes an error, and php names that one end of file. */
	int bRawEof;
	/* Where a failed parse stopped, in the two pieces php's ini_error() prints.
	 * cStop is the byte the grammar could not take, or 0 when the value simply
	 * ran out -- php calls that one END_OF_LINE and dates it to the line AFTER
	 * the directive, because its scanner has already eaten the newline. bExpect
	 * is set at the one place php's parser has a complete expression in hand and
	 * an unclosed '(' behind it, which is the whole of when it appends its
	 * "expecting '^' or '|' or '&' or ')'" list -- `(E_ALL` and `(1~2)` both get
	 * it, `~(` and `1 ^` do not. Only the FIRST stop is kept: the recursive
	 * descent unwinds through every caller and php reports one error per parse. */
	int bStop;
	int cStop;
	int bExpect;
	/* The `${` substitution names its own token and its own expect-list; every
	 * other stop leaves both 0 and is described by cStop/bExpect alone. */
	const char *zTok;
	const char *zExpect;
};
static void VmIniExprStop(VmIniExpr *p,int cStop,int bExpect)
{
	if( p->bStop ){
		return;
	}
	p->bStop = 1;
	/* `;` opens a comment rather than a token, so a value that stops there ran
	 * out as far as the grammar is concerned. */
	p->cStop = cStop == ';' ? 0 : cStop;
	p->bExpect = bExpect;
}
/*
 * A stop php names itself rather than by the byte it choked on. zTok is the
 * symbol printed with no quotes ("end of file", "TC_FALLBACK"), cStop the byte
 * when there is one, and zExpect the list appended behind either.
 */
static void VmIniExprStopAt(VmIniExpr *p,const char *zTok,int cStop,const char *zExpect)
{
	if( p->bStop ){
		return;
	}
	p->bStop = 1;
	p->cStop = cStop;
	p->bExpect = 0;
	p->zTok = zTok;
	p->zExpect = zExpect;
}
static void VmIniExprSpace(VmIniExpr *p)
{
	while( p->zCur < p->zEnd && (p->zCur[0] == ' ' || p->zCur[0] == '\t') ){
		p->zCur++;
	}
}
static int VmIniExprIsOp(int c)
{
	return c == '|' || c == '&' || c == '^';
}
/*
 * One VALUE_CHARS unit: php's value scanner takes any byte that is not one of
 * its own delimiters, plus a `$` that does NOT open `${` -- which carries the
 * byte behind it, and one more when that byte is a backslash. Answers how many
 * bytes the unit spends, or 0 when the run stops here. A `$` with NOTHING
 * behind it matches nothing at all, so it is not a unit and the run stops in
 * front of it -- a value that ends on `$` keeps the newline that followed it,
 * because the reader hands the run-on over whole rather than trimming it.
 */
static int VmIniValueCharLen(const char *zCur,const char *zEnd)
{
	int c = (unsigned char)zCur[0];
	if( c == '$' ){
		if( &zCur[1] >= zEnd || zCur[1] == '{' ){
			return 0;
		}
		return zCur[1] == '\\' && &zCur[2] < zEnd ? 3 : 2;
	}
	if( c == '=' || c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == ';'
	 || c == '&' || c == '|' || c == '^' || c == '~' || c == '(' || c == ')'
	 || c == '!' || c == '"' || c == '\'' || c == 0 ){
		return 0;
	}
	return 1;
}
/*
 * Name the token php's value scanner would make of the text left standing
 * where the grammar cannot take it -- the two shapes VmIniEvalValue hands back
 * as "committed, but here is what php would separately warn about": a leftover
 * right after a boolean word short-circuits (`On X`, `On|E_NOTICE`) and one
 * right after a parenthesised expression closes (`(1)x`, `(1)=`). Blanks are
 * already behind zCur, and `;` opens a comment rather than a token.
 *
 * php's ST_VALUE rules compete by longest match and, on a tie, by the order
 * they are written in: TC_CONSTANT, then TC_NUMBER, then the catch-all
 * TC_STRING. Every byte those first two can take is also a VALUE_CHARS byte,
 * so the longest run is always the catch-all's and the tie IS the test --
 * `x1` is a constant, `1x` is a string, `-1` is a number and `-1x` is not.
 */
static void VmIniBadToken(const char *zCur,const char *zEnd,VmIniBad *pBad)
{
	const char *zWalk;
	sxu32 nVal,nCons,nNum;
	int c;
	if( zCur >= zEnd ){
		return;
	}
	c = (unsigned char)zCur[0];
	if( c == ';' ){
		return;   /* a comment, not a token */
	}
	/* The tokens bison prints as a quoted character: the operators and
	 * parentheses of the value grammar itself, the `"` that opens a double
	 * quoted run, and the `=` php hands back to statement position. */
	if( c == '&' || c == '|' || c == '^' || c == '~' || c == '('
	 || c == ')' || c == '!' || c == '"' || c == '=' ){
		pBad->bSet = 1;
		pBad->cChar = c;
		return;
	}
	if( c == '\'' ){
		/* A raw string is one token only when it closes, and it needs at least
		 * one byte inside: `''` matches nothing at all and php reports no
		 * error over it. */
		for( zWalk = &zCur[1] ; zWalk < zEnd ; zWalk++ ){
			if( zWalk[0] == '\'' ){
				if( zWalk > &zCur[1] ){
					pBad->bSet = 1;
					pBad->zTok = "TC_RAW";
				}
				return;
			}
		}
		return;
	}
	if( c == '$' && &zCur[1] < zEnd && zCur[1] == '{' ){
		pBad->bSet = 1;
		pBad->zTok = "TC_DOLLAR_CURLY";
		return;
	}
	nVal = 0;
	for( zWalk = zCur ; zWalk < zEnd ; ){
		int nUnit = VmIniValueCharLen(zWalk,zEnd);
		if( nUnit < 1 ){
			break;
		}
		zWalk += nUnit;
		nVal += (sxu32)nUnit;
	}
	if( nVal < 1 ){
		return;
	}
	nCons = 0;
	if( c < 0xc0 && (SyisAlpha(c) || c == '_') ){
		for( zWalk = zCur ; zWalk < zEnd ; zWalk++ ){
			if( (unsigned char)zWalk[0] >= 0xc0
			 || (!SyisAlphaNum((unsigned char)zWalk[0]) && zWalk[0] != '_') ){
				break;
			}
			nCons++;
		}
	}
	/* php's NUMBER is `[-]?[0-9]+` or a decimal run with a dot on either side
	 * of it; the sign belongs to the integer form alone. */
	nNum = 0;
	for( zWalk = c == '-' ? &zCur[1] : zCur ; zWalk < zEnd ; zWalk++ ){
		if( !SyisDigit((unsigned char)zWalk[0]) ){
			break;
		}
		nNum++;
	}
	if( nNum > 0 && c == '-' ){
		nNum++;
	}else if( c != '-' && zWalk < zEnd && zWalk[0] == '.' ){
		sxu32 nFrac = 0;
		const char *zFrac;
		for( zFrac = &zWalk[1] ; zFrac < zEnd ; zFrac++ ){
			if( !SyisDigit((unsigned char)zFrac[0]) ){
				break;
			}
			nFrac++;
		}
		if( nNum > 0 || nFrac > 0 ){
			nNum += nFrac + 1;
		}
	}
	pBad->bSet = 1;
	pBad->zTok = nCons == nVal ? "TC_CONSTANT"
	           : (nNum == nVal ? "TC_NUMBER" : "TC_STRING");
}
/*
 * atoi() over an operand: php stops at the first byte that is not part of a
 * number and answers 0 when there is none.
 */
static sxi32 VmIniExprInt(SyBlob *pVal)
{
	sxi32 iVal = 0;
	if( SyBlobLength(pVal) > 0 ){
		SyStrToInt32((const char *)SyBlobData(pVal),SyBlobLength(pVal),(void *)&iVal,0);
	}
	return iVal;
}
static void VmIniExprSetInt(SyBlob *pOut,sxi32 iVal)
{
	char zBuf[32];
	int nBuf = SyBufferFormat(zBuf,sizeof(zBuf),"%d",(int)iVal);
	SyBlobReset(pOut);
	SyBlobAppend(pOut,zBuf,(sxu32)nBuf);
}
/*
 * php's `${NAME}` substitution, and php 8.5's `${NAME:-fallback}`. The name is
 * answered in three steps (zend_ini_get_var): a directive ALREADY SET in this
 * source wins -- `precision=77` then `${precision}` is "77" whatever the
 * environment says -- then the environment, then the fallback, then the empty
 * string. Only names that were set are visible: a directive left at its
 * built-in default is not in the table, so `${memory_limit}` is empty.
 *
 * The name run is php's LABEL_CHAR: any byte that is not one of the value
 * grammar's own delimiters, `{`/`}`/`[`/`]`, or the `:` of a `:-`. Blanks are
 * IN the run and trimmed off both ends afterwards, so `${ FOO }` is FOO and
 * `${F OO}` is the three-word name "F OO".
 */
static int VmIniVarNameStop(int c)
{
	return c == '=' || c == '\n' || c == '\r' || c == '\t' || c == ';'
	    || c == '&' || c == '|' || c == '^' || c == '$' || c == '~'
	    || c == '(' || c == ')' || c == '{' || c == '}' || c == '!'
	    || c == '"' || c == '[' || c == ']' || c == 0;
}
/*
 * php's eight bool words. Its ini scanner has a rule for each of them, and
 * that rule stands AHEAD of the one that reads a LABEL -- so the same word is
 * a value's `1`/`""`/null and, at a statement position, a token no statement
 * of php's grammar starts with. `on = 1` is `syntax error, unexpected
 * BOOL_TRUE` where `onx = 1` is the entry "onx".
 */
static const struct {
	const char *zWord;
	sxu32 nWord;
	const char *zText;   /* what the word reduces to inside a value */
	const char *zTok;    /* how php's parser names it when it refuses one */
} aVmIniBool[] = {
	{ "on"  ,2,"1","BOOL_TRUE"  }, { "yes"  ,3,"1","BOOL_TRUE"  },
	{ "true",4,"1","BOOL_TRUE"  }, { "off"  ,3,"" ,"BOOL_FALSE" },
	{ "no"  ,2,"" ,"BOOL_FALSE" }, { "false",5,"" ,"BOOL_FALSE" },
	{ "none",4,"" ,"BOOL_FALSE" }, { "null" ,4,"" ,"NULL_NULL"  }
};
/*
 * Screen the text standing where php's scanner reads a directive NAME, for a
 * host that walks a php.ini source itself (PH7_INI_STOP_STMT).
 *
 * php's INITIAL is not "everything up to the `=`": a `{LABEL}` run stops at
 * every byte its operators, brackets and line ends are made of, and each of
 * those has a rule of its own behind it. A TAB, a `;` and a `[` open another
 * statement, a comment and an offset, so a name may legitimately be several
 * runs -- but the twelve bytes below are tokens the grammar has no statement
 * for, and meeting one refuses the source from here down whether it opens the
 * name or sits in the middle of it. Three rules compete for the first run and
 * flex ranks them by length, then by the order they are written in:
 * `{LABEL}"["` outruns everything, the bool words come next, and `{LABEL}` is
 * last. A word has to OPEN the run, and its `{TABS_AND_SPACES}*` tail is what
 * lets it outrun a LABEL, which stops dead at a TAB -- so `on\t= 1` is
 * BOOL_TRUE, `on x = 1` is the entry "on x", and `none = 1` is BOOL_FALSE
 * only because the four-byte word outruns the two-byte one inside it.
 *
 * Answers 0 when php reads a name here, and otherwise the token it refuses
 * the statement under: a bool word by name, or the byte itself in quotes,
 * written into zBuf.
 */
static const char * VmIniStmtToken(const char *z,sxu32 nByte,char *zBuf)
{
	const char *zEnd = &z[nByte];
	int bFirst = 1;
	for(;;){
		const char *zRun = z;
		while( zRun < zEnd && !VmIniVarNameStop((unsigned char)zRun[0]) ){
			zRun++;
		}
		if( bFirst && zRun > z && (zRun >= zEnd || zRun[0] != '[') ){
			const char *zTok = 0;
			int nBest = 0;
			sxu32 i;
			for( i = 0 ; i < SX_ARRAYSIZE(aVmIniBool) ; ++i ){
				const char *zTail;
				int nMatch;
				if( (sxu32)(zEnd - z) < aVmIniBool[i].nWord
				 || SyStrnicmp(z,aVmIniBool[i].zWord,aVmIniBool[i].nWord) != 0 ){
					continue;
				}
				zTail = &z[aVmIniBool[i].nWord];
				while( zTail < zEnd && (zTail[0] == ' ' || zTail[0] == '\t') ){
					zTail++;
				}
				nMatch = (int)(zTail - z);
				if( nMatch > nBest ){
					nBest = nMatch;
					zTok = aVmIniBool[i].zTok;
				}
			}
			if( zTok && nBest >= (int)(zRun - z) ){
				return zTok;
			}
		}
		bFirst = 0;
		z = zRun;
		if( z >= zEnd || z[0] == 0 ){
			return 0;   /* the statement ran out: nothing left to refuse */
		}
		if( z[0] == '\t' || z[0] == ' ' ){
			z++;        /* blanks the LABEL rule left behind are thrown away */
			continue;
		}
		if( z[0] == ';' || z[0] == '\n' || z[0] == '\r' || z[0] == '[' ){
			return 0;   /* the comment, the newline and the offset own these */
		}
		zBuf[0] = '\'';
		zBuf[1] = z[0];
		zBuf[2] = '\'';
		zBuf[3] = 0;
		return zBuf;
	}
}
/*
 * Name the token php's parser finds where an offset statement's `=` has to be.
 * The `]` that closes an offset pops the scanner back to INITIAL, and every
 * token INITIAL can make there is a refusal because the grammar has no other
 * statement to build: `foo[bar]]` is `']'`, `foo[bar]x` is TC_LABEL, and
 * `foo[bar]on` is BOOL_TRUE even though the same word inside a value is a 1.
 * The three INITIAL runs rank as they do at any other statement position --
 * `{LABEL}"["` first, then the bool words, then `{LABEL}` -- so a second
 * offset behind the first is TC_OFFSET rather than the label inside it.
 *
 * Answers 0 when the text names nothing, which is php's END_OF_LINE, and
 * otherwise the token: a symbol by name, or the byte in quotes in zBuf.
 */
static const char * VmIniOffsetToken(const char *z,sxu32 nByte,char *zBuf)
{
	const char *zEnd = &z[nByte];
	const char *zRun,*zTok = 0;
	int nBest = 0;
	sxu32 i;
	while( z < zEnd && (z[0] == ' ' || z[0] == '\t') ){
		z++;   /* every INITIAL rule that can match here eats its own blanks */
	}
	if( z >= zEnd || z[0] == '\n' || z[0] == '\r' ){
		return 0;   /* the newline rule, which is an END_OF_LINE */
	}
	if( z[0] == ';' ){
		return 0;   /* so is the comment rule: it ends on the same newline */
	}
	if( z[0] == '[' ){
		return "TC_SECTION";
	}
	zRun = z;
	while( zRun < zEnd && !VmIniVarNameStop((unsigned char)zRun[0]) ){
		zRun++;
	}
	if( zRun == z ){
		/* one of the bytes no run of php's takes: it reaches the parser as
		 * itself, and bison prints it as a quoted character */
		zBuf[0] = '\'';
		zBuf[1] = z[0];
		zBuf[2] = '\'';
		zBuf[3] = 0;
		return zBuf;
	}
	if( zRun < zEnd && zRun[0] == '[' ){
		return "TC_OFFSET";
	}
	for( i = 0 ; i < SX_ARRAYSIZE(aVmIniBool) ; ++i ){
		const char *zTail;
		int nMatch;
		if( (sxu32)(zEnd - z) < aVmIniBool[i].nWord
		 || SyStrnicmp(z,aVmIniBool[i].zWord,aVmIniBool[i].nWord) != 0 ){
			continue;
		}
		zTail = &z[aVmIniBool[i].nWord];
		while( zTail < zEnd && (zTail[0] == ' ' || zTail[0] == '\t') ){
			zTail++;
		}
		nMatch = (int)(zTail - z);
		if( nMatch > nBest ){
			nBest = nMatch;
			zTok = aVmIniBool[i].zTok;
		}
	}
	if( zTok && nBest >= (int)(zRun - z) ){
		return zTok;
	}
	return "TC_LABEL";
}
/*
 * The first two steps of that lookup. FALSE means the name is nowhere, which
 * is what hands the question on to a fallback.
 */
static int VmIniVarLookup(ph7_vm *pVm,const char *zName,sxu32 nName,SyBlob *pOut)
{
	VmIniEntry *aEntry;
	const char *zEnv;
	char zName0[256];
	sxu32 n;
	if( nName < 1 ){
		return 0;
	}
	aEntry = (VmIniEntry *)SySetBasePtr(&pVm->aIniCli);
	/* Backwards: a directive written twice answers with the last one, which is
	 * also the one that stands. */
	for( n = SySetUsed(&pVm->aIniCli) ; n > 0 ; n-- ){
		SyString *pName = &aEntry[n-1].sName;
		if( pName->nByte == nName && SyMemcmp(pName->zString,zName,nName) == 0 ){
			SyBlobAppend(pOut,aEntry[n-1].sValue.zString,aEntry[n-1].sValue.nByte);
			return 1;
		}
	}
	/* getenv() wants a C string and the name is a slice of the ini source. A
	 * name longer than any real environment variable is simply absent.
	 *
	 * It also trips MSVC's C4996 "may be unsafe" deprecation under /WX -- the
	 * same standard function used deliberately, suppressed the same way vfs.c
	 * suppresses it for strerror(), and _MSC_VER-guarded so the GCC build never
	 * sees an unknown pragma. */
	if( nName >= sizeof(zName0) ){
		return 0;
	}
	SyMemcpy(zName,zName0,nName);
	zName0[nName] = 0;
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable:4996)
#endif
	zEnv = getenv(zName0);
#if defined(_MSC_VER)
#pragma warning(pop)
#endif
	if( zEnv == 0 ){
		return 0;
	}
	SyBlobAppend(pOut,zEnv,(sxu32)SyStrlen(zEnv));
	return 1;
}
static int VmIniExprVar(VmIniExpr *p,SyBlob *pOut,int nDepth);
/*
 * One quoted run. php collapses exactly three escapes inside a double-quoted
 * run and keeps both bytes of every other one; a single-quoted run carries no
 * escapes at all and no substitution either, so `'${FOO}'` is its own seven
 * bytes. A tool that has to put a quote in an ini value writes `\"` -- PHPUnit's
 * job runner does -- and reading that as the end of the run cut the value in
 * half.
 */
static int VmIniExprQuoted(VmIniExpr *p,SyBlob *pOut,int nDepth)
{
	int c = (unsigned char)p->zCur[0];
	p->zCur++;
	while( p->zCur < p->zEnd && (unsigned char)p->zCur[0] != c ){
		if( c == '"' && (p->zCur[0] == '\n' || p->zCur[0] == '\r') ){
			/* ST_DOUBLE_QUOTES is the only quoted run that counts what it eats. */
			if( p->zCur[0] == '\r' && &p->zCur[1] < p->zEnd && p->zCur[1] == '\n' ){
				SyBlobAppend(pOut,p->zCur,sizeof(char));
				p->zCur++;
			}
			p->nLine++;
			SyBlobAppend(pOut,p->zCur,sizeof(char));
			p->zCur++;
			continue;
		}
		if( c == '"' && p->zCur[0] == '\\' && &p->zCur[1] < p->zEnd ){
			int e = (unsigned char)p->zCur[1];
			if( e == '"' || e == '\\' || e == '$' ){
				SyBlobAppend(pOut,&p->zCur[1],sizeof(char));
			}else{
				SyBlobAppend(pOut,p->zCur,2*sizeof(char));
			}
			p->zCur += 2;
			continue;
		}
		if( c == '"' && p->zCur[0] == '$' && &p->zCur[1] < p->zEnd && p->zCur[1] == '{' ){
			/* ST_DOUBLE_QUOTES takes `${` too. */
			if( !VmIniExprVar(p,pOut,nDepth+1) ){
				return 0;
			}
			continue;
		}
		SyBlobAppend(pOut,p->zCur,sizeof(char));
		p->zCur++;
	}
	if( p->zCur >= p->zEnd ){
		/* php's ST_DOUBLE_QUOTES runs to the end of the SOURCE, not to the end
		 * of the line, so a quote with no partner is the end of file and the
		 * whole value is refused. Dropping the quote and keeping the letters
		 * made `a"b` the two bytes "ab". The caller names the token: this one is
		 * also reached from inside `${NAME:-...}`, which has an expect-list of
		 * its own. */
		return 0;
	}
	p->zCur++;    /* the closing quote */
	return 1;
}
/*
 * `${` ... `}`, with p->zCur on the `$`. Everything it can refuse refuses the
 * whole VALUE -- php's parser never reduces the directive -- so the directive
 * keeps its default and the rest of the source is dropped, exactly as any other
 * ini syntax error is.
 *
 * The three refusals are php's own, and the middle one is php's scanner being
 * literal about a one-byte name: `<ST_VARNAME>{LABEL_CHAR}` matches ONE byte and
 * then looks ahead, and when what follows is `:-` it jumps straight to the
 * fallback state WITHOUT returning the name it just read. So `${NN:-x}` is
 * "x" and `${N:-x}` is a syntax error over a token the parser never got.
 */
static int VmIniExprVar(VmIniExpr *p,SyBlob *pOut,int nDepth)
{
	const char *zName,*zRaw;
	SyBlob sFallback;
	sxu32 nName,nRaw;
	int bFallback = 0;
	if( nDepth > VM_INI_EXPR_MAX_DEPTH ){
		VmIniExprStopAt(p,"end of file",0,"'}'");
		return 0;
	}
	/* Seeded here rather than under the `:-` branch that fills it: MSVC cannot
	 * prove bFallback gates every use and rejects the blob as possibly
	 * uninitialised under /WX. */
	SyBlobInit(&sFallback,&p->pVm->sAllocator);
	p->zCur += 2;    /* `${` */
	zRaw = p->zCur;
	while( p->zCur < p->zEnd ){
		int c = (unsigned char)p->zCur[0];
		if( VmIniVarNameStop(c) ){
			break;
		}
		if( c == ':' && &p->zCur[1] < p->zEnd && p->zCur[1] == '-' ){
			break;
		}
		p->zCur++;
	}
	nRaw = (sxu32)(p->zCur - zRaw);
	if( nRaw < 1 ){
		/* Nothing the name rule could take at all. `${}` names the brace;
		 * anything else -- a delimiter, or the source running out -- reaches
		 * php's scanner with no rule left and reads as the end of file. */
		if( p->zCur < p->zEnd && p->zCur[0] == '}' ){
			VmIniExprStopAt(p,0,'}',"TC_VARNAME");
		}else{
			VmIniExprStopAt(p,"end of file",0,"TC_VARNAME");
		}
		SyBlobRelease(&sFallback);
		return 0;
	}
	if( nRaw == 1 && p->zCur < p->zEnd && p->zCur[0] == ':' ){
		VmIniExprStopAt(p,"TC_FALLBACK",0,"TC_VARNAME");
		SyBlobRelease(&sFallback);
		return 0;
	}
	zName = zRaw;
	nName = nRaw;
	while( nName > 0 && (zName[0] == ' ' || zName[0] == '\t') ){
		zName++;
		nName--;
	}
	while( nName > 0 && (zName[nName-1] == ' ' || zName[nName-1] == '\t') ){
		nName--;
	}
	if( p->zCur < p->zEnd && p->zCur[0] == ':' ){
		/* The fallback state takes text, `\<byte>` pairs kept WHOLE, nested
		 * substitutions and double-quoted runs -- and nothing else: a newline,
		 * a `;` or a raw quote leaves php with no rule and it reports the end
		 * of file. Blanks here are content, so `${NN:- }` is one space. */
		p->zCur += 2;
		bFallback = 1;
		while( p->zCur < p->zEnd ){
			int c = (unsigned char)p->zCur[0];
			if( c == '}' ){
				break;
			}
			if( c == '\\' && &p->zCur[1] < p->zEnd ){
				SyBlobAppend(&sFallback,p->zCur,2*sizeof(char));
				p->zCur += 2;
				continue;
			}
			if( c == '$' && &p->zCur[1] < p->zEnd && p->zCur[1] == '{' ){
				if( !VmIniExprVar(p,&sFallback,nDepth+1) ){
					SyBlobRelease(&sFallback);
					return 0;
				}
				continue;
			}
			if( c == '"' ){
				if( !VmIniExprQuoted(p,&sFallback,nDepth) ){
					/* The run reaches the end of the SOURCE, and what php
					 * names there is its double-quote state's own expect-list
					 * rather than the `}` the fallback around it still wants:
					 * `${A:-"x` and `${A:-x"` both stop under it. */
					SyBlobRelease(&sFallback);
					VmIniExprStopAt(p,"end of file",0,
						"TC_DOLLAR_CURLY or TC_QUOTED_STRING or '\"'");
					return 0;
				}
				continue;
			}
			if( c == '\n' || c == '\r' || c == ';' || c == '\'' ){
				break;
			}
			SyBlobAppend(&sFallback,p->zCur,sizeof(char));
			p->zCur++;
		}
		if( p->zCur >= p->zEnd || p->zCur[0] != '}' ){
			SyBlobRelease(&sFallback);
			VmIniExprStopAt(p,"end of file",0,"'}'");
			return 0;
		}
	}
	if( p->zCur >= p->zEnd || p->zCur[0] != '}' ){
		SyBlobRelease(&sFallback);
		VmIniExprStopAt(p,"end of file",0,"TC_FALLBACK or '}'");
		return 0;
	}
	p->zCur++;    /* `}` */
	if( !VmIniVarLookup(p->pVm,zName,nName,pOut) && bFallback ){
		SyBlobAppend(pOut,SyBlobData(&sFallback),SyBlobLength(&sFallback));
	}
	SyBlobRelease(&sFallback);
	return 1;
}
/*
 * One operand: everything up to the next operator, parenthesis or `;` comment,
 * with each bare identifier replaced by the constant of that name when one is
 * defined and left standing as its own text when none is, and each quoted run
 * taken literally. Trailing blanks are not part of the token, so `E_ALL ; x`
 * stores "30719" and not "30719 ".
 */
/* STDIN, STDOUT and STDERR: php's CLI defines them only after it has read its
 * php.ini, so `display_errors=stderr` there is the word, not the resource. */
static int VmIniIsCliStream(const char *zName,sxu32 nName)
{
	return (nName == 5 && SyStrnicmp(zName,"STDIN",5) == 0)
		|| (nName == 6 && (SyStrnicmp(zName,"STDOUT",6) == 0 || SyStrnicmp(zName,"STDERR",6) == 0));
}
static int VmIniExprOperand(VmIniExpr *p,SyBlob *pOut,int nDepth)
{
	const char *zPend = 0;   /* blanks held back: trailing ones are not part of the
	                          * token, interior ones are ("E_NOTICE E_WARNING" is "8 2") */
	sxu32 nPend = 0;
	int bAny = 0;
	SyBlobReset(pOut);
	VmIniExprSpace(p);
	while( p->zCur < p->zEnd ){
		int c = (unsigned char)p->zCur[0];
		if( VmIniExprIsOp(c) || c == '(' || c == ')'
		 || c == '~' || c == '!' || c == ';' ){
			break;
		}
		if( c == ' ' || c == '\t' ){
			if( nPend == 0 ){
				zPend = p->zCur;
			}
			nPend++;
			p->zCur++;
			continue;
		}
		if( nPend > 0 ){
			SyBlobAppend(pOut,zPend,nPend);
			nPend = 0;
		}
		if( c == '$' && &p->zCur[1] < p->zEnd && p->zCur[1] == '{' ){
			if( !VmIniExprVar(p,pOut,nDepth) ){
				return 0;
			}
			/* A substitution that answered nothing still MADE a value: the
			 * directive lands as the empty string rather than keeping its
			 * default. */
			bAny = 1;
			continue;
		}
		if( c == '\'' ){
			const char *zQ = &p->zCur[1];
			while( zQ < p->zEnd && zQ[0] != '\'' ){
				zQ++;
			}
			if( zQ >= p->zEnd ){
				/* php's raw-string rule is one match spanning as many newlines
				 * as it needs; with no closing quote it matches nothing and the
				 * scanner leaves for the end of the source. The operand ends
				 * here, and what it already holds is still a value: `x = A'b`
				 * stores "A" and reports nothing at all. */
				p->bRawEof = 1;
				break;
			}
		}
		if( c == '"' || c == '\'' ){
			if( !VmIniExprQuoted(p,pOut,nDepth) ){
				/* Only the double-quoted run can get here now, and php names its
				 * refusal with the tokens ST_DOUBLE_QUOTES was still willing to
				 * take. */
				VmIniExprStopAt(p,"end of file",0,
					"TC_DOLLAR_CURLY or TC_QUOTED_STRING or '\"'");
				return 0;
			}
			bAny = 1;
			continue;
		}
		if( c < 0xc0 && (SyisAlpha(c) || c == '_') ){
			const char *zTok = p->zCur;
			ph7_value sCons;
			while( p->zCur < p->zEnd
			 && (unsigned char)p->zCur[0] < 0xc0
			 && (SyisAlphaNum((unsigned char)p->zCur[0]) || p->zCur[0] == '_') ){
				p->zCur++;
			}
			PH7_MemObjInit(p->pVm,&sCons);
			/* php reads php.ini before a single extension has registered a
			 * constant, so only the ENGINE's own answer here: `M_PI`,
			 * `SORT_ASC` and `DIRECTORY_SEPARATOR` are ext/standard's and
			 * store their own NAMES, while the same text through
			 * parse_ini_file() at runtime stores the constant. */
			if( PH7_VmExtOfConstant(zTok,(int)(p->zCur - zTok)) == PH7_EXT_CORE
			 && !VmIniIsCliStream(zTok,(sxu32)(p->zCur - zTok))
			 && (PH7_ExpandBuiltinConstant(p->pVm,zTok,(sxu32)(p->zCur - zTok),&sCons)
			  || PH7_VmQueryConstant(p->pVm,zTok,(sxu32)(p->zCur - zTok),&sCons)) ){
				int nCons = 0;
				const char *zCons = ph7_value_to_string(&sCons,&nCons);
				SyBlobAppend(pOut,zCons,(sxu32)nCons);
			}else{
				SyBlobAppend(pOut,zTok,(sxu32)(p->zCur - zTok));
			}
			PH7_MemObjRelease(&sCons);
			bAny = 1;
			continue;
		}
		{
			/* Everything else is VALUE_CHARS, and the run spends whole UNITS
			 * of it: a byte that opens no unit is not part of the operand and
			 * ends it. `=` and a bare newline are two of those, so a value
			 * cannot walk down into the statement below on its own -- the one
			 * way through is the `$` unit, which carries whatever byte follows
			 * it and hands the run-on the next line's text. */
			int nUnit = VmIniValueCharLen(p->zCur,p->zEnd);
			if( nUnit < 1 ){
				break;
			}
			SyBlobAppend(pOut,p->zCur,(sxu32)nUnit);
			p->zCur += nUnit;
			bAny = 1;
		}
	}
	return bAny;
}
static int VmIniExprEval(VmIniExpr *p,SyBlob *pOut,int nDepth);
static int VmIniExprUnary(VmIniExpr *p,SyBlob *pOut,int nDepth)
{
	int c;
	if( nDepth > VM_INI_EXPR_MAX_DEPTH ){
		return 0;
	}
	VmIniExprSpace(p);
	if( p->zCur >= p->zEnd ){
		VmIniExprStop(p,0,0);
		return 0;
	}
	c = p->zCur[0];
	if( c == '~' || c == '!' ){
		p->zCur++;
		if( !VmIniExprUnary(p,pOut,nDepth+1) ){
			return 0;
		}
		VmIniExprSetInt(pOut,c == '~' ? ~VmIniExprInt(pOut)
		                              : (sxi32)(VmIniExprInt(pOut) == 0));
		return 1;
	}
	if( c == '(' ){
		p->zCur++;
		if( !VmIniExprEval(p,pOut,nDepth+1) ){
			return 0;
		}
		VmIniExprSpace(p);
		if( p->zCur >= p->zEnd || p->zCur[0] != ')' ){
			/* A complete expression with an unclosed '(' behind it: php's parser
			 * can still take an operator or the ')', and says so. */
			VmIniExprStop(p,p->zCur >= p->zEnd ? 0 : (unsigned char)p->zCur[0],1);
			return 0;
		}
		p->zCur++;
		return 1;
	}
	if( !VmIniExprOperand(p,pOut,nDepth) ){
		if( p->bRawEof ){
			/* Nothing had reduced yet, so the scanner's leap to the end of the
			 * source is the token php's parser chokes on -- and it is the end of
			 * the FILE, not the end of a line, so it does not move the line the
			 * refusal is dated to. */
			VmIniExprStopAt(p,"end of file",0,0);
		}else{
			VmIniExprStop(p,(unsigned char)p->zCur[0],0);
		}
		return 0;
	}
	return 1;
}
static int VmIniExprEval(VmIniExpr *p,SyBlob *pOut,int nDepth)
{
	if( nDepth > VM_INI_EXPR_MAX_DEPTH ){
		return 0;
	}
	if( !VmIniExprUnary(p,pOut,nDepth) ){
		return 0;
	}
	for(;;){
		SyBlob sRhs;
		sxi32 iLhs,iRhs,iRes;
		int c;
		VmIniExprSpace(p);
		if( p->zCur >= p->zEnd || !VmIniExprIsOp(p->zCur[0]) ){
			break;
		}
		c = p->zCur[0];
		p->zCur++;
		iLhs = VmIniExprInt(pOut);
		SyBlobInit(&sRhs,&p->pVm->sAllocator);
		if( !VmIniExprUnary(p,&sRhs,nDepth+1) ){
			SyBlobRelease(&sRhs);
			return 0;
		}
		iRhs = VmIniExprInt(&sRhs);
		SyBlobRelease(&sRhs);
		iRes = c == '|' ? (iLhs | iRhs) : (c == '&' ? (iLhs & iRhs) : (iLhs ^ iRhs));
		VmIniExprSetInt(pOut,iRes);
	}
	return 1;
}
/*
 * Evaluate one php.ini value into the text php would store for it. FALSE means
 * nothing ever reduced to a complete value at all -- a dangling operator or an
 * unmatched '(' -- and php leaves the directive at its default rather than at
 * zero: `error_reporting = E_ALL &` keeps whatever was there before.
 *
 * A syntax error elsewhere does NOT mean FALSE: php's yacc grammar reduces
 * `string_or_value` (and fires the assignment) as soon as the lookahead byte
 * cannot extend it further, and only THEN discovers that byte cannot start
 * anything either. `error_reporting = E_ALL)` stores 30719 and separately
 * warns about the ')' -- the value most be committed even though the whole
 * directive text was not clean.
 *
 * *pBad is what php would REPORT over this value, and it is filled on both
 * paths: a leftover byte over a value that committed, and, when the parse
 * failed outright, wherever the expression walker stopped. Its bSet is the
 * question "was this a syntax error at all" -- the caller prints php's
 * warning over it AND stops feeding the rest of that ini source, which php
 * does because it hands each source to its parser whole (see
 * VmSetIniEntry and PH7_VmApplyEngineIni).
 */
static int VmIniEvalValue(ph7_vm *pVm,const char *zVal,sxu32 nVal,SyBlob *pOut,VmIniBad *pBad)
{
	VmIniExpr sIn;
	sxu32 i;
	pBad->bSet = 0;
	pBad->zTok = 0;
	pBad->cChar = 0;
	pBad->bExpect = 0;
	pBad->zExpect = 0;
	pBad->nLine = 0;
	SyBlobReset(pOut);
	while( nVal > 0 && (zVal[0] == ' ' || zVal[0] == '\t') ){
		zVal++;
		nVal--;
	}
	while( nVal > 0 && (zVal[nVal-1] == ' ' || zVal[nVal-1] == '\t') ){
		nVal--;
	}
	if( nVal == 0 ){
		return 1;   /* `-d name=` carries the empty value, not an expression */
	}
	/* A boolean word is its own token, taken whenever it is the longest match
	 * AT THE FRONT of the value -- i.e. whenever the byte right behind it is
	 * not one php's scanner would fold into the same run. `onx`/`ontology`
	 * are not "on" at all (VALUE_CHARS+ outruns the word there and reads the
	 * whole run as one unresolved identifier instead), while `On|E_NOTICE`
	 * IS "on" followed by a token the boolean production cannot take -- the
	 * word still commits, the '|' is a separate, later syntax error. */
	for( i = 0 ; i < SX_ARRAYSIZE(aVmIniBool) ; i++ ){
		int c;
		if( nVal < aVmIniBool[i].nWord
		 || SyStrnicmp(zVal,aVmIniBool[i].zWord,aVmIniBool[i].nWord) != 0 ){
			continue;
		}
		c = nVal == aVmIniBool[i].nWord ? -1 : (unsigned char)zVal[aVmIniBool[i].nWord];
		if( c < 0 || VmIniExprIsOp(c) || c == '(' || c == ')' || c == '~'
		 || c == '!' || c == '"' || c == '\'' || c == '$' || c == ';'
		 || c == ' ' || c == '\t' ){
			if( c > 0 ){
				/* The word production eats the blanks behind it, so what php
				 * scans next starts at the first non-blank. */
				const char *zRest = &zVal[aVmIniBool[i].nWord];
				const char *zStop = &zVal[nVal];
				while( zRest < zStop && (zRest[0] == ' ' || zRest[0] == '\t') ){
					zRest++;
				}
				VmIniBadToken(zRest,zStop,pBad);
			}
			SyBlobAppend(pOut,aVmIniBool[i].zText,(sxu32)SyStrlen(aVmIniBool[i].zText));
			return 1;
		}
	}
	sIn.pVm = pVm;
	sIn.zCur = zVal;
	sIn.zEnd = &zVal[nVal];
	sIn.nLine = 0;
	sIn.bRawEof = 0;
	sIn.bStop = 0;
	sIn.cStop = 0;
	sIn.bExpect = 0;
	sIn.zTok = 0;
	sIn.zExpect = 0;
	if( !VmIniExprEval(&sIn,pOut,0) ){
		pBad->bSet = 1;
		pBad->zTok = sIn.zTok;
		pBad->cChar = sIn.cStop;
		pBad->bExpect = sIn.bExpect;
		pBad->zExpect = sIn.zExpect;
		pBad->nLine = sIn.nLine;
		return 0;
	}
	/* Whatever is left -- `)`, `1&&2`'s second `&`, an unresolved `~`, and
	 * after a closing paren anything at all (`(1)x`, `(1)0`, `(1)'a'`) -- is a
	 * separate token the grammar cannot take from here, but the expr already
	 * reduced and its value already stands. */
	VmIniBadToken(sIn.zCur,sIn.zEnd,pBad);
	pBad->nLine = sIn.nLine;
	return 1;
}
/*
 * php's own unbuffered ini-parser warning: `PHP:  syntax error, unexpected
 * '<c>' in <file> on line <N>\n`, written straight to the engine's error
 * consumer with none of error_reporting/display_errors/log_errors in the
 * way. That is php's own rule (zend_ini_parser.c's ini_error(), the
 * ini_parser_unbuffered_errors branch): those three knobs are not
 * trustworthy gates here because the refusal may be setting one of them.
 * Silent when the host never wired PH7_CONFIG_ERR_OUTPUT, or never supplied
 * a file for this entry (an embedder that does not pass one gets nothing,
 * same as it gets nothing from any other early diagnostic).
 */
static void VmIniSyntaxWarning(ph7_vm *pVm,SyString *pFile,sxu32 nLine,int iStop,const VmIniBad *pBad)
{
	SyBlob sMsg;
	ProcConsumer xErr = pVm->pEngine->xConf.xErr;
	if( xErr == 0 || pFile == 0 || pFile->nByte == 0 ){
		return;
	}
	SyBlobInit(&sMsg,&pVm->sAllocator);
	/* A value is one scanner input: a double-quoted run inside it may have
	 * carried php's line counter past several newlines before the stop. */
	nLine += pBad->nLine;
	SyBlobAppend(&sMsg,"PHP:  syntax error, unexpected ",sizeof("PHP:  syntax error, unexpected ")-1);
	if( pBad->zTok ){
		/* A token php's grammar declares under a symbol of its own prints as
		 * that symbol, with no quotes around it. */
		SyBlobAppend(&sMsg,pBad->zTok,(sxu32)SyStrlen(pBad->zTok));
	}else if( pBad->cChar != 0 ){
		SyBlobFormat(&sMsg,"'%c'",pBad->cChar);
	}else if( iStop == PH7_INI_STOP_COMMENT ){
		/* A value that ran out inside a `;` comment no newline ever closed: the
		 * comment rule wants that newline, so nothing matches at all and what
		 * the parser is handed is the end of the input rather than a line's end.
		 * It stays on the directive's own line. */
		SyBlobAppend(&sMsg,"end of file",sizeof("end of file")-1);
	}else{
		/* A value that ran out: php's scanner has already taken the newline, so
		 * its token is END_OF_LINE and it is dated to the line after the one the
		 * directive was written on -- but only when there WAS a newline to take.
		 * The last line of a source that ends without one is still refused under
		 * END_OF_LINE, and stays where it was written. */
		SyBlobAppend(&sMsg,"END_OF_LINE",sizeof("END_OF_LINE")-1);
		if( iStop == PH7_INI_STOP_EOL ){
			nLine++;
		}
	}
	if( pBad->bExpect ){
		SyBlobAppend(&sMsg,", expecting '^' or '|' or '&' or ')'",
			sizeof(", expecting '^' or '|' or '&' or ')'")-1);
	}else if( pBad->zExpect ){
		SyBlobFormat(&sMsg,", expecting %s",pBad->zExpect);
	}
	SyBlobFormat(&sMsg," in %.*s on line %u\n",
		(int)pFile->nByte,pFile->zString,(unsigned)nLine);
	xErr(SyBlobData(&sMsg),SyBlobLength(&sMsg),pVm->pEngine->xConf.pErrData);
	SyBlobRelease(&sMsg);
}
/*
 * Apply one php.ini directive to a VM: queue an allocator-owned copy for the INI
 * chunk's lazy seed, then arm the C-side knobs that have to hold whether or not
 * the script ever touches the INI API. Shared by PH7_VM_CONFIG_INI_ENTRY, which
 * hands a directive to a VM that already exists, and by the engine-level replay a
 * fresh VM runs before it compiles anything (PH7_VmApplyEngineIni). zFile/nLine
 * locate the directive for VmIniSyntaxWarning; an empty zFile leaves a refusal
 * silent, matching an embedder that never supplied one.
 */
static sxi32 VmSetIniEntry(ph7_vm *pVm,const char *zName,const char *zValue,
	const char *zFile,sxu32 nLine,int iStop,int *pbBad)
{
	sxi32 rc = SXRET_OK;
	VmIniEntry sEntry;
	SyBlob sEval;
	SyString sFile;
	int bLevel = 0;
	VmIniBad sBad;
	char *zDupN,*zDupV;
	sxu32 nName,nValue;
	if( pbBad ){
		*pbBad = 0;
	}
	if( iStop == PH7_INI_STOP_STMT ){
		/* Not a directive either: the text a host's scanner found where php
		 * reads a directive NAME. php reads a name out of most of it and
		 * needs nothing done -- its php.ini callback ignores a statement
		 * carrying no value, and one carrying a value arrives on its own --
		 * but where its scanner hands the parser a token instead, the source
		 * is refused from here down. The table that decides is the ini value
		 * grammar's own, one file away from here rather than copied into
		 * every host that walks a source. */
		char zTok[8];
		const char *zBad = VmIniStmtToken(zName,(sxu32)SyStrlen(zName),zTok);
		if( zBad == 0 ){
			return SXRET_OK;
		}
		SyZero(&sBad,sizeof(sBad));
		sBad.zTok = zBad;
		SyStringInitFromBuf(&sFile,zFile,zFile ? SyStrlen(zFile) : 0);
		VmIniSyntaxWarning(pVm,&sFile,nLine,iStop,&sBad);
		if( pbBad ){
			*pbBad = 1;
		}
		return SXRET_OK;
	}
	if( iStop == PH7_INI_STOP_OFFSET || iStop == PH7_INI_STOP_OFFSET_EOF ){
		/* Not a directive: an offset statement whose `]` was not followed by
		 * the `=` its grammar demands. php refuses the source from here down
		 * the way any other statement-position token does, and appends the one
		 * thing it could have taken. */
		char zTok[8];
		const char *zBad = VmIniOffsetToken(zName,(sxu32)SyStrlen(zName),zTok);
		SyZero(&sBad,sizeof(sBad));
		if( zBad ){
			if( zBad == zTok ){
				sBad.cChar = (unsigned char)zTok[1];
			}else{
				sBad.zTok = zBad;
			}
		}else if( iStop == PH7_INI_STOP_OFFSET_EOF ){
			/* nothing left to read at all: the newline rule the END_OF_LINE
			 * comes from needs a newline, and there is none */
			sBad.zTok = "end of file";
		}else{
			/* END_OF_LINE, and php's newline rule has already counted it */
			sBad.nLine = 1;
		}
		sBad.zExpect = "'='";
		SyStringInitFromBuf(&sFile,zFile,zFile ? SyStrlen(zFile) : 0);
		VmIniSyntaxWarning(pVm,&sFile,nLine,iStop,&sBad);
		if( pbBad ){
			*pbBad = 1;
		}
		return SXRET_OK;
	}
	if( iStop == PH7_INI_STOP_SECTION_VAR ){
		/* A `${` run written inside a section name or an offset. php's
		 * ST_VARNAME and ST_VAR_FALLBACK are pushed from its section, offset
		 * and value states alike, so the run is read by the value grammar's
		 * own variable rule and refused under the same tokens -- a source that
		 * writes `[${A:-x}]` is refused for the one-letter name php's scanner
		 * loses to its fallback rule, exactly as `p = ${A:-x}` is. Where php
		 * reads the substitution there is nothing to say and nothing to store:
		 * the host walks a section header for its extent, not for a directive. */
		VmIniExpr sVar;
		SyBlob sOut;
		int bRead;
		nName = (sxu32)SyStrlen(zName);
		if( nName < 2 ){
			return SXRET_OK;
		}
		SyZero(&sVar,sizeof(sVar));
		sVar.pVm = pVm;
		sVar.zCur = zName;
		sVar.zEnd = &zName[nName];
		SyBlobInit(&sOut,&pVm->sAllocator);
		bRead = VmIniExprVar(&sVar,&sOut,0);
		SyBlobRelease(&sOut);
		if( bRead ){
			return SXRET_OK;
		}
		SyZero(&sBad,sizeof(sBad));
		sBad.zTok = sVar.zTok;
		sBad.cChar = sVar.cStop;
		sBad.bExpect = sVar.bExpect;
		sBad.zExpect = sVar.zExpect;
		sBad.nLine = sVar.nLine;
		SyStringInitFromBuf(&sFile,zFile,zFile ? SyStrlen(zFile) : 0);
		VmIniSyntaxWarning(pVm,&sFile,nLine,iStop,&sBad);
		if( pbBad ){
			*pbBad = 1;
		}
		return SXRET_OK;
	}
	if( iStop >= PH7_INI_STOP_SECTION ){
		/* Not a directive: a `[` the host's scanner never found a `]` for. php's
		 * section name is one scanner run that ends at the `]` -- a newline is
		 * not an end, so the run reaches the end of the FILE and refuses it
		 * there, dated to where the run stopped counting. The directives above
		 * it stand, and everything below is inside a section header that never
		 * closed, so nothing below is ever seen. */
		SyZero(&sBad,sizeof(sBad));
		sBad.zTok = "end of file";
		sBad.zExpect = iStop == PH7_INI_STOP_SECTION_STR
			? "TC_DOLLAR_CURLY or TC_QUOTED_STRING or '\"'"
			: "']'";
		SyStringInitFromBuf(&sFile,zFile,zFile ? SyStrlen(zFile) : 0);
		VmIniSyntaxWarning(pVm,&sFile,nLine,iStop,&sBad);
		if( pbBad ){
			*pbBad = 1;
		}
		return SXRET_OK;
	}
	if( SX_EMPTY_STR(zName) ){
		return SXERR_EMPTY;
	}
	if( zValue == 0 ){
		zValue = "";
	}
	SyStringInitFromBuf(&sFile,zFile,zFile ? SyStrlen(zFile) : 0);
	nName = (sxu32)SyStrlen(zName);
	nValue = (sxu32)SyStrlen(zValue);
	SyBlobInit(&sEval,&pVm->sAllocator);
	bLevel = nName == sizeof("error_reporting")-1
	      && SyMemcmp(zName,"error_reporting",nName) == 0;
	/* php stores what its ini parser MADE of the value, not what was typed, and
	 * it runs that parser over EVERY directive: ini_get() shows "30711" for
	 * `E_ALL & ~E_NOTICE` and "1" for `On` whatever the name in front of it, and
	 * ini_restore() then has that text to re-apply rather than an expression the
	 * runtime setter would read as 0. */
	if( !VmIniEvalValue(pVm,zValue,nValue,&sEval,&sBad) ){
		/* php's ini parser calls this a syntax error, and a refused directive
		 * never lands at all -- its default stands, rather than the raw text or
		 * a zero standing in for it. It is still an error it REPORTS, and one
		 * that stops the rest of the source: `precision = 1 & )` leaves
		 * precision alone, warns, and takes every later line down with it. */
		VmIniSyntaxWarning(pVm,&sFile,nLine,iStop,&sBad);
		if( pbBad ){
			*pbBad = 1;
		}
		SyBlobRelease(&sEval);
		return SXRET_OK;
	}
	if( sBad.bSet ){
		VmIniSyntaxWarning(pVm,&sFile,nLine,iStop,&sBad);
		if( pbBad ){
			*pbBad = 1;
		}
	}
	nValue = SyBlobLength(&sEval);
	zValue = nValue > 0 ? (const char *)SyBlobData(&sEval) : "";
	zDupN = SyMemBackendStrDup(&pVm->sAllocator,zName,nName);
	zDupV = SyMemBackendStrDup(&pVm->sAllocator,zValue,nValue);
	SyBlobRelease(&sEval);
	/* From here on the evaluated TEXT is the allocator's copy: the blob it was
	 * built in is gone, and every knob armed below reads this value. */
	zValue = zDupV ? zDupV : "";
	if( zDupN == 0 || zDupV == 0 ){
		return SXERR_MEM;
	}
	SyStringInitFromBuf(&sEntry.sName,zDupN,nName);
	SyStringInitFromBuf(&sEntry.sValue,zDupV,nValue);
	sEntry.sFile.zString = 0;
	sEntry.sFile.nByte = 0;
	sEntry.nLine = 0;
	rc = SySetPut(&pVm->aIniCli,(const void *)&sEntry);
	if( rc == SXRET_OK ){
		if( bLevel ){
			/* The LEVEL, not an on/off gate. It used to move bErrReport alone, so
			 * `-d error_reporting=2` left the mask at E_ALL and printed every
			 * severity it was set to hide. The text read here is the grammar's,
			 * so it is always a number: a value php's ini parser refuses never
			 * reaches this far, and reading one as 0 silenced the whole run over
			 * one stray operator. */
			sxi64 iLevel = 0;
			if( nValue > 0 ){
				SyStrToInt64(zDupV,nValue,(void *)&iLevel,0);
			}
			pVm->iErrMask = (sxi32)iLevel;
			pVm->bErrReport = pVm->iErrMask != 0;
			pVm->bErrMaskSet = 1;
		}else if( nName == sizeof("precision")-1
		 && SyMemcmp(zName,"precision",nName) == 0 ){
			/* Live from the first conversion, as php's startup sets it. */
			(void)PH7_VmPrecisionParse(zDupV,(sxu32)nValue,&pVm->iPrecision);
		}else if( nName == sizeof("serialize_precision")-1
		 && SyMemcmp(zName,"serialize_precision",nName) == 0 ){
			(void)PH7_VmPrecisionParse(zDupV,(sxu32)nValue,&pVm->iSerialPrecision);
#ifndef PH7_DISABLE_BUILTIN_FUNC
		}else if( nName == sizeof("memory_limit")-1
		 && SyMemcmp(zName,"memory_limit",nName) == 0 ){
			/* Arm the allocator ceiling now: `-d memory_limit=32M` has to hold
			 * for the whole run, and the INI chunk that would otherwise carry it
			 * is seeded lazily -- by which time a runaway script has already
			 * taken the box.
			 *
			 * Guarded because the applier lives in vm_builtin_ini.c, which the
			 * tiny build compiles away wholesale: an unguarded call here links
			 * fine in `full` and fails ONLY in tiny, which is the one build the
			 * ASan and Windows gates do not cover. */
			PH7_VmApplyMemoryLimit(&(*pVm),zValue,nValue);
#endif
		}else if( nName == sizeof("date.timezone")-1
		 && SyMemcmp(zName,"date.timezone",nName) == 0 ){
			/* `-d date.timezone=...` takes what the directive takes: a
			 * tz-database identifier, or UTC/GMT when there is no database.
			 * Anything else leaves the default at UTC, silently, which is
			 * php's answer for an ini value it cannot resolve at startup. */
#ifdef PH7_ENABLE_TZDB
			if( nValue > 0 && (sxu32)nValue < sizeof(pVm->zDefTz)
			 && PH7_TzFind(zValue,nValue) >= 0 ){
				SyMemcpy(zValue,pVm->zDefTz,(sxu32)nValue);
				pVm->zDefTz[nValue] = 0;
				pVm->nDefTz = (sxu32)nValue;
			}else
#endif
			if( nValue == 3
			 && (SyStrnicmp(zValue,"UTC",3) == 0 || SyStrnicmp(zValue,"GMT",3) == 0) ){
				SyMemcpy(zValue,pVm->zDefTz,3);
				pVm->zDefTz[3] = 0;
				pVm->nDefTz = 3;
			}
		}else if( nName == sizeof("zend.assertions")-1
		 && SyMemcmp(zName,"zend.assertions",nName) == 0 ){
			/* zend.assertions is a compile-time switch: 1 makes assert()
			 * active, 0 or -1 makes it a no-op. Applied here so it takes
			 * effect even before the INI chunk is seeded. */
			sxi64 iZend = 0;
			SyStrToInt64(zValue,nValue,(void *)&iZend,0);
			if( iZend >= 1 ){
				pVm->iAssertFlags &= ~(PH7_ASSERT_ZEND_OFF|PH7_ASSERT_ZEND_GONE);
			}else if( iZend == 0 ){
				pVm->iAssertFlags |= PH7_ASSERT_ZEND_OFF;
				pVm->iAssertFlags &= ~PH7_ASSERT_ZEND_GONE;
			}else{
				pVm->iAssertFlags |= PH7_ASSERT_ZEND_OFF|PH7_ASSERT_ZEND_GONE;
			}
		}else if( nName == sizeof("display_errors")-1
		 && SyMemcmp(zName,"display_errors",nName) == 0 ){
			/* Mirror the display_errors DESTINATION C-side so it takes effect
			 * even if the script never touches the INI API (ini_set keeps it in
			 * sync at runtime via __ini_apply_err). */
			pVm->iDisplayErrors = PH7_VmDisplayErrorsMode(zValue,nValue);
		}else if( nName == sizeof("log_errors")-1
		 && SyMemcmp(zName,"log_errors",nName) == 0 ){
			pVm->bLogErrors = VmIniBool(zValue,nValue);
		}else if( nName == sizeof("html_errors")-1
		 && SyMemcmp(zName,"html_errors",nName) == 0 ){
			pVm->bHtmlErrors = VmIniBool(zValue,nValue);
		}else if( nName == sizeof("short_open_tag")-1
		 && SyMemcmp(zName,"short_open_tag",nName) == 0 ){
			/* -d short_open_tag=0: the main script compiles under it, before the
			 * lazy seed could apply it */
			pVm->bShortTagOff = !VmIniBool(zValue,nValue);
		}else if( nName == sizeof("zend.enable_gc")-1
		 && SyMemcmp(zName,"zend.enable_gc",nName) == 0 ){
			/* -d zend.enable_gc=0: the collector starts off, before the lazy seed */
			pVm->bGcEnabled = VmIniBool(zValue,nValue);
		}else if( nName == sizeof("max_execution_time")-1
		 && SyMemcmp(zName,"max_execution_time",nName) == 0 ){
			/* -d max_execution_time=N: php's timer starts with the request, so the
			 * compile counts as well as the run */
			sxi64 iSec = 0;
			(void)SyStrToInt64(zValue,nValue,(void *)&iSec,0);
			PH7_VmApplyTimeLimit(&(*pVm),iSec);
#ifdef PH7_ENABLE_PCRE
		}else if( nName == sizeof("pcre.backtrack_limit")-1
		 && SyMemcmp(zName,"pcre.backtrack_limit",nName) == 0 ){
			pVm->iPcreBacktrackLimit = 0;
			(void)SyStrToInt64(zValue,nValue,(void *)&pVm->iPcreBacktrackLimit,0);
		}else if( nName == sizeof("pcre.recursion_limit")-1
		 && SyMemcmp(zName,"pcre.recursion_limit",nName) == 0 ){
			pVm->iPcreRecursionLimit = 0;
			(void)SyStrToInt64(zValue,nValue,(void *)&pVm->iPcreRecursionLimit,0);
		}else if( nName == sizeof("pcre.jit")-1
		 && SyMemcmp(zName,"pcre.jit",nName) == 0 ){
			pVm->bPcreJit = VmIniBool(zValue,nValue);
#endif
		}else if( nName == sizeof("error_log")-1
		 && SyMemcmp(zName,"error_log",nName) == 0 ){
			/* The destination has to reach the VM here and not only through the
			 * INI chunk, whose seed is lazy: `-d error_log=…` is set precisely so
			 * that the diagnostics of a run that never touches the INI API land
			 * in the file. Empty clears it back to the SAPI logger, which is what
			 * php's unset destination means. */
			SyBlobReset(&pVm->sErrLogPath);
			if( nValue > 0 ){
				SyBlobAppend(&pVm->sErrLogPath,zValue,nValue);
			}
			SyBlobNullAppend(&pVm->sErrLogPath);
		}else if( nName == sizeof("open_basedir")-1
		 && SyMemcmp(zName,"open_basedir",nName) == 0 ){
			/* A system-stage value: taken as written, with no tightening rule
			 * (php's OnUpdateBaseDir at STARTUP). */
			SyBlobReset(&pVm->sOpenBasedir);
			if( nValue > 0 ){
				SyBlobAppend(&pVm->sOpenBasedir,zValue,nValue);
			}
			SyBlobNullAppend(&pVm->sOpenBasedir);
		}else if( nName == sizeof("include_path")-1
		 && SyMemcmp(zName,"include_path",nName) == 0
		 && nValue > 0 ){
			/* The path SET is the store this directive names, and the INI
			 * chunk's seed is lazy -- so `-d include_path=…` has to reach it
			 * here or a script that never touches the INI API keeps looking
			 * in the default directory. Empty is refused, as php's
			 * OnUpdateStringUnempty refuses it. */
			PH7_VmSetIncludePath(pVm,zValue,nValue);
		}
	}
	return rc;
}
/*
 * Seed a brand-new VM from the ENGINE's configuration: the reporting level, then
 * the php.ini directives the host handed over with PH7_CONFIG_INI_ENTRY. Called
 * before the unit is compiled, because a compile diagnostic owes the same three
 * gates a runtime one does and ph7_compile_file is what creates the VM -- a
 * directive that only ever reached the FINISHED VM arrived after every diagnostic
 * the unit's own compile could raise. The ini replay runs last so
 * `-d error_reporting=0` still lowers what PH7_CONFIG_ERR_REPORT raised.
 */
PH7_PRIVATE void PH7_VmApplyEngineIni(ph7_vm *pVm)
{
	ph7_conf *pConf = &pVm->pEngine->xConf;
	VmIniEntry *aEntry;
	SyString sSkip;
	sxu32 i;
	if( pConf->bErrReport ){
		pVm->bErrReport = 1;
		pVm->iErrMask = PH7_E_ALL_MASK;
		pVm->bErrMaskSet = 1;
	}
	/* php hands each ini SOURCE to its parser whole -- the php.ini file is one
	 * parse and the CLI's joined -d buffer is another -- so a syntax error does
	 * not just drop its own directive: bison stops, and every directive still to
	 * come in that source is never seen. A bad php.ini line therefore takes the
	 * lines under it down while leaving -d alone, and a bad -d takes the -d's
	 * behind it while leaving php.ini alone. The queue here is per directive, so
	 * the source is the file it came from; an entry with no file is an embedder
	 * handing over one directive at a time rather than a parsed source, and
	 * nothing follows it into the skip. */
	sSkip.zString = 0;
	sSkip.nByte = 0;
	aEntry = (VmIniEntry *)SySetBasePtr(&pConf->aIniEntry);
#ifndef PH7_DISABLE_BUILTIN_FUNC
	/* php's max_memory_limit is registered ahead of memory_limit, so it holds
	 * whatever order the configuration names them in: the last one wins, and it
	 * is in place before memory_limit is clamped against it. */
	for( i = 0 ; i < SySetUsed(&pConf->aIniEntry) ; ++i ){
		if( aEntry[i].sName.nByte == sizeof("max_memory_limit")-1
		 && SyMemcmp(aEntry[i].sName.zString,"max_memory_limit",sizeof("max_memory_limit")-1) == 0 ){
			PH7_VmApplyMaxMemoryLimit(pVm,aEntry[i].sValue.zString,aEntry[i].sValue.nByte);
		}
	}
#endif
	for( i = 0 ; i < SySetUsed(&pConf->aIniEntry) ; ++i ){
		int bBad = 0;
		if( sSkip.nByte > 0 && aEntry[i].sFile.nByte == sSkip.nByte
		 && SyMemcmp(aEntry[i].sFile.zString,sSkip.zString,sSkip.nByte) == 0 ){
			continue;
		}
		VmSetIniEntry(pVm,aEntry[i].sName.zString,aEntry[i].sValue.zString,
			aEntry[i].sFile.zString,aEntry[i].nLine,aEntry[i].iStop,&bBad);
		if( bBad && aEntry[i].sFile.nByte > 0 ){
			sSkip = aEntry[i].sFile;
		}
	}
}
/*
 * Configure a working virtual machine instance.
 *
 * This routine is used to configure a PH7 virtual machine obtained by a prior
 * successful call to one of the compile interface such as ph7_compile()
 * ph7_compile_v2() or ph7_compile_file().
 * The second argument to this function is an integer configuration option
 * that determines what property of the PH7 virtual machine is to be configured.
 * Subsequent arguments vary depending on the configuration option in the second
 * argument. There are many verbs but the most important are PH7_VM_CONFIG_OUTPUT,
 * PH7_VM_CONFIG_HTTP_REQUEST and PH7_VM_CONFIG_ARGV_ENTRY.
 * Refer to the official documentation for the list of allowed verbs.
 */
PH7_PRIVATE sxi32 PH7_VmConfigure(
	ph7_vm *pVm, /* Target VM */
	sxi32 nOp,   /* Configuration verb */
	va_list ap   /* Subsequent option arguments */
	)
{
	sxi32 rc = SXRET_OK;
	switch(nOp){
	case PH7_VM_CONFIG_OUTPUT: {
		ProcConsumer xConsumer = va_arg(ap,ProcConsumer);
		void *pUserData = va_arg(ap,void *);
		/* VM output consumer callback */
#ifdef UNTRUST
		if( xConsumer == 0 ){
			rc = SXERR_CORRUPT;
			break;
		}
#endif
		/* Install the output consumer */
		pVm->sVmConsumer.xConsumer = xConsumer;
		pVm->sVmConsumer.pUserData = pUserData;
		break;
							   }
	case PH7_VM_CONFIG_ERR_STREAM: {
		ProcConsumer xConsumer = va_arg(ap,ProcConsumer);
		void *pUserData = va_arg(ap,void *);
		/* Diagnostics (stderr) consumer: runtime warnings/notices/deprecations and
		 * uncaught-exception fatals route their LOG copy here (gated by log_errors)
		 * instead of the program-output stream. */
#ifdef UNTRUST
		if( xConsumer == 0 ){
			rc = SXERR_CORRUPT;
			break;
		}
#endif
		pVm->sVmErrConsumer.xConsumer = xConsumer;
		pVm->sVmErrConsumer.pUserData = pUserData;
		break;
								   }
	case PH7_VM_CONFIG_IMPORT_PATH: {
		/* Import path */
		  const char *zPath;
		  SyString sPath;
		  zPath = va_arg(ap,const char *);
#if defined(UNTRUST)
		  if( zPath == 0 ){
			  rc = SXERR_EMPTY;
			  break;
		  }
#endif
		  SyStringInitFromBuf(&sPath,zPath,SyStrlen(zPath));
		  /* Remove trailing slashes and backslashes */
#ifdef __WINNT__
		  SyStringTrimTrailingChar(&sPath,'\\');
#endif
		  SyStringTrimTrailingChar(&sPath,'/');
		  /* Remove leading and trailing white spaces */
		  SyStringFullTrim(&sPath);
		  if( sPath.nByte > 0 ){
			  /* Store the path in the corresponding conatiner */
			  rc = SySetPut(&pVm->aPaths,(const void *)&sPath);
		  }
		  break;
									 }
	case PH7_VM_CONFIG_ERR_REPORT:
		/* Run-Time Error report */
		pVm->bErrReport = 1;
		pVm->iErrMask = PH7_E_ALL_MASK; /* E_ALL (php 8: E_STRICT/2048 is no longer part of E_ALL) */
		pVm->bErrMaskSet = 1;
		break;
	case PH7_VM_CONFIG_RECURSION_DEPTH:{
		/* PHP call-depth cap (OP_CALL frames). The host default is UNBOUNDED
		 * (nMaxDepth == 0) — PHP frames are heap-bound since the iterative
		 * executor, so recursion is limited by memory like the main PHP engine.
		 * This is an embedder opt-in: any non-negative value installs a cap of that
		 * many frames; 0 restores the unbounded default. No upper clamp (the old
		 * <1024 clamp guarded the native stack the recursion no longer grows — that
		 * role is now PH7_VM_CONFIG_NATIVE_DEPTH). A negative value is ignored (it
		 * would otherwise read as an enormous positive cap). */
		int nDepth = va_arg(ap,int);
		if( nDepth >= 0 ){
			pVm->nMaxDepth = nDepth;
		}
		break;
									   }
	case PH7_VM_CONFIG_NATIVE_DEPTH:{
		/* Native VmByteCodeExec nesting cap: the C-stack guard for the re-entry
		 * classes the trampoline does not flatten (eval/include towers, nested
		 * coroutine resume, self-recursive C->PHP callbacks). Sized to the
		 * platform stack; the default (256 host / 16 small-stack embedders) is
		 * set in VmInit. A value > 1 overrides it (1 would forbid any re-entry,
		 * so it is rejected as a footgun). */
		int nDepth = va_arg(ap,int);
		if( nDepth > 1 ){
			pVm->nMaxNativeDepth = nDepth;
		}
		break;
									   }
	case PH7_VM_OUTPUT_LENGTH: {
		/* VM output length in bytes */
		sxu32 *pOut = va_arg(ap,sxu32 *);
#ifdef UNTRUST
		if( pOut == 0 ){
			rc = SXERR_CORRUPT;
			break;
		}
#endif
		*pOut = pVm->nOutputLen;
		break;
							   }

	case PH7_VM_CONFIG_CREATE_SUPER:
	case PH7_VM_CONFIG_CREATE_VAR: {
		/* Create a new superglobal/global variable */
		const char *zName = va_arg(ap,const char *);
		ph7_value *pValue = va_arg(ap,ph7_value *);
		SyHashEntry *pEntry;
		ph7_value *pObj;
		sxu32 nByte;
		sxu32 nIdx;
#ifdef UNTRUST
		if( SX_EMPTY_STR(zName) || pValue == 0 ){
			rc = SXERR_CORRUPT;
			break;
		}
#endif
		nByte = SyStrlen(zName);
		if( nOp == PH7_VM_CONFIG_CREATE_SUPER ){
			/* Check if the superglobal is already installed */
			pEntry = PH7_VmSuperGet(&(*pVm),zName,nByte);
		}else{
			/* Query the top active VM frame */
			pEntry = SyHashGet(&pVm->pFrame->hVar,(const void *)zName,nByte);
		}
		if( pEntry ){
			/* Variable already installed */
			nIdx = SX_PTR_TO_INT(pEntry->pUserData);
			/* Extract contents */
			pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nIdx);
			if( pObj ){
				/* Overwrite old contents */
				PH7_MemObjStore(pValue,pObj);
			}
		}else{
			/* Install a new variable */
			pObj = PH7_ReserveMemObj(&(*pVm));
			if( pObj == 0 ){
				rc = SXERR_MEM;
				break;
			}
			nIdx = pObj->nIdx;
			/* Copy value */
			PH7_MemObjStore(pValue,pObj);
			if( nOp == PH7_VM_CONFIG_CREATE_SUPER ){
				/* Install the superglobal */
				rc = SyHashInsert(&pVm->hSuper,(const void *)zName,nByte,SX_INT_TO_PTR(nIdx));
				if( rc == SXRET_OK ){
					PH7_VmSuperNote(&(*pVm),zName,nByte);
				}
			}else{
				/* Install in the current frame */
				rc = SyHashInsert(&pVm->pFrame->hVar,(const void *)zName,nByte,SX_INT_TO_PTR(nIdx));
			}
			if( rc == SXRET_OK ){
				SyHashEntry *pRef;
				if( nOp == PH7_VM_CONFIG_CREATE_SUPER ){
					pRef = SyHashLastEntry(&pVm->hSuper);
				}else{
					pRef = SyHashLastEntry(&pVm->pFrame->hVar);
				}
				/* Install in the reference table */
				PH7_VmRefObjInstall(&(*pVm),nIdx,pRef,0,0);
				if( nOp == PH7_VM_CONFIG_CREATE_SUPER || pVm->pFrame->pParent == 0){
					/* Register in the $GLOBALS array */
					VmHashmapRefInsert(pVm->pGlobal,zName,nByte,nIdx);
				}
			}
		}
		break;
									}
	case PH7_VM_CONFIG_SERVER_ATTR:
	case PH7_VM_CONFIG_ENV_ATTR:
	case PH7_VM_CONFIG_SESSION_ATTR:
	case PH7_VM_CONFIG_POST_ATTR:
	case PH7_VM_CONFIG_GET_ATTR:
	case PH7_VM_CONFIG_COOKIE_ATTR: {
		const char *zKey   = va_arg(ap,const char *);
		const char *zValue = va_arg(ap,const char *);
		int nLen = va_arg(ap,int);
		ph7_hashmap *pMap;
		ph7_value *pValue;
		if( nOp == PH7_VM_CONFIG_ENV_ATTR ){
			/* Extract the $_ENV superglobal */
			pValue = PH7_VmExtractSuper(&(*pVm),"_ENV",sizeof("_ENV")-1);
		}else if(nOp == PH7_VM_CONFIG_POST_ATTR ){
			/* Extract the $_POST superglobal */
			pValue = PH7_VmExtractSuper(&(*pVm),"_POST",sizeof("_POST")-1);
		}else if(nOp == PH7_VM_CONFIG_GET_ATTR ){
			/* Extract the $_GET superglobal */
			pValue = PH7_VmExtractSuper(&(*pVm),"_GET",sizeof("_GET")-1);
		}else if(nOp == PH7_VM_CONFIG_COOKIE_ATTR ){
			/* Extract the $_COOKIE superglobal */
			pValue = PH7_VmExtractSuper(&(*pVm),"_COOKIE",sizeof("_COOKIE")-1);
		}else if(nOp == PH7_VM_CONFIG_SESSION_ATTR ){
			/* Extract the $_SESSION superglobal */
			pValue = PH7_VmExtractSuper(&(*pVm),"_SESSION",sizeof("_SESSION")-1);
		}else{
			/* Extract the $_SERVER superglobal */
			pValue = PH7_VmExtractSuper(&(*pVm),"_SERVER",sizeof("_SERVER")-1);
		}
		if( pValue == 0 || (pValue->iFlags & MEMOBJ_HASHMAP) == 0 ){
			/* No such entry */
			rc = SXERR_NOTFOUND;
			break;
		}
		/* Point to the hashmap */
		pMap = (ph7_hashmap *)pValue->x.pOther;
		/* Perform the insertion */
		rc = PH7_VmHashmapInsert(pMap,zKey,-1,zValue,nLen);
		break;
								   }
	case PH7_VM_CONFIG_ARGV_ENTRY:{
		/* Script arguments */
		const char *zValue = va_arg(ap,const char *);
		ph7_hashmap *pMap;
		ph7_value *pValue;
		sxu32 n;
		/* An EMPTY argument is a real argv element — `phl s.php "" x` gives php
		 * $argv[1] === "" and $argc 3. This used to reject it (SX_EMPTY_STR is
		 * true for "" as well as NULL), silently renumbering every later element
		 * and shortening $argc. Only a NULL is refused now. */
		if( zValue == 0 ){
			rc = SXERR_EMPTY;
			break;
		}
		/* Extract the $argv array, which the first entry creates */
		pValue = PH7_VmGlobalArgv(&(*pVm));
		if( pValue == 0 ){
			ph7_value *pArr = ph7_new_array(&(*pVm));
			if( pArr == 0 ){
				rc = SXERR_MEM;
				break;
			}
			ph7_vm_config(&(*pVm),PH7_VM_CONFIG_CREATE_VAR,"argv",pArr);
			ph7_release_value(&(*pVm),pArr);
			pValue = PH7_VmGlobalArgv(&(*pVm));
		}
		if( pValue == 0 || (pValue->iFlags & MEMOBJ_HASHMAP) == 0 ){
			/* No such entry */
			rc = SXERR_NOTFOUND;
			break;
		}
		/* Point to the hashmap */
		pMap = (ph7_hashmap *)pValue->x.pOther;
		/* Perform the insertion */
		n = (sxu32)SyStrlen(zValue);
		rc = PH7_VmHashmapInsert(pMap,0,0,zValue,(int)n);
		break;
								  }
	case PH7_VM_CONFIG_NEXT_SCRIPT: {
		/* (through a typedef: MSVC's va_arg cannot take a function-pointer
		 * type spelled out) */
		typedef const char *(*VmNextScriptFn)(ph7_vm *,void *);
		pVm->xNextScript = va_arg(ap,VmNextScriptFn);
		pVm->pNextScriptData = va_arg(ap,void *);
		break;
	}
	case PH7_VM_CONFIG_INI_REPORT: {
		int bDiff = va_arg(ap,int);
		ProcIniReportOut xOut = va_arg(ap,ProcIniReportOut);
		void *pUser = va_arg(ap,void *);
#ifndef PH7_DISABLE_BUILTIN_FUNC
		rc = PH7_VmIniReport(&(*pVm),bDiff,xOut,pUser);
#else
		SXUNUSED(bDiff);
		SXUNUSED(xOut);
		SXUNUSED(pUser);
		rc = SXERR_NOTIMPLEMENTED;
#endif
		break;
	}
	case PH7_VM_CONFIG_CLI_STDIN_LOOP: {
		pVm->zCliBegin = va_arg(ap,const char *);
		pVm->zCliRun = va_arg(ap,const char *);
		pVm->zCliFile = va_arg(ap,const char *);
		pVm->zCliEnd = va_arg(ap,const char *);
		pVm->bCliLoop = 1;
		break;
	}
	case PH7_VM_CONFIG_HTTP_SERVER_DONE: {
		char **azEnv = va_arg(ap,char **);
		pVm->iFilterSapi = 2;
		rc = VmFinishHttpServer(&(*pVm),azEnv);
		break;
	}
	case PH7_VM_CONFIG_CLI_SERVER: {
		const char *zScript = va_arg(ap,const char *);
		char **azEnv = va_arg(ap,char **);
		pVm->iFilterSapi = 1;
		rc = VmBuildCliServer(&(*pVm),zScript,azEnv);
		break;
	}
	case PH7_VM_CONFIG_SERVER_ARGV: {
		/* php CLI exposes the script arguments in $_SERVER['argv'] and their
		 * count in $_SERVER['argc'], in addition to the top-level $argv/$argc.
		 * Mirror the already-populated $argv array into $_SERVER once, after
		 * all PH7_VM_CONFIG_ARGV_ENTRY calls are done. */
		ph7_value *pArgv,*pServer;
		ph7_hashmap *pServerMap,*pArgvMap,*pDup;
		ph7_value sArgvVal,sKey,sCount;
		pArgv   = PH7_VmGlobalArgv(&(*pVm));
		pServer = PH7_VmExtractSuper(&(*pVm),"_SERVER",sizeof("_SERVER")-1);
		if( pArgv == 0 || (pArgv->iFlags & MEMOBJ_HASHMAP) == 0
		 || pServer == 0 || (pServer->iFlags & MEMOBJ_HASHMAP) == 0 ){
			rc = SXERR_NOTFOUND;
			break;
		}
		pArgvMap   = (ph7_hashmap *)pArgv->x.pOther;
		pServerMap = (ph7_hashmap *)pServer->x.pOther;
		/* Deep-copy $argv so $_SERVER['argv'] is an independent array. */
		pDup = PH7_NewHashmap(&(*pVm),0,0);
		if( pDup == 0 ){
			rc = SXERR_MEM;
			break;
		}
		PH7_HashmapDup(pArgvMap,pDup);
		PH7_MemObjInitFromArray(&(*pVm),&sArgvVal,pDup);
		PH7_MemObjInitFromString(&(*pVm),&sKey,0);
		PH7_MemObjStringAppend(&sKey,"argv",sizeof("argv")-1);
		PH7_HashmapInsert(pServerMap,&sKey,&sArgvVal);
		PH7_MemObjRelease(&sArgvVal); /* drops the duplicated array */
		PH7_MemObjRelease(&sKey);
		/* $_SERVER['argc'] = count($argv). */
		PH7_MemObjInitFromInt(&(*pVm),&sCount,(sxi64)pArgvMap->nEntry);
		PH7_MemObjInitFromString(&(*pVm),&sKey,0);
		PH7_MemObjStringAppend(&sKey,"argc",sizeof("argc")-1);
		PH7_HashmapInsert(pServerMap,&sKey,&sCount);
		PH7_MemObjRelease(&sCount);
		PH7_MemObjRelease(&sKey);
		rc = SXRET_OK;
		break;
								  }
	case PH7_VM_CONFIG_INI_ENTRY: {
		/* A php.ini directive handed to a VM that already exists (the CLI's -d/-c
		 * queue reaches a fresh one through PH7_CONFIG_INI_ENTRY instead). */
		const char *zName = va_arg(ap,const char *);
		const char *zValue = va_arg(ap,const char *);
		const char *zFile = va_arg(ap,const char *);
		unsigned int nLine = va_arg(ap,unsigned int);
		int iStop = va_arg(ap,int);
		rc = VmSetIniEntry(pVm,zName,zValue,zFile,(sxu32)nLine,iStop,0);
		break;
								  }
	case PH7_VM_CONFIG_ERR_LOG_HANDLER: {
		/* error_log() consumer */
		ProcErrLog xErrLog = va_arg(ap,ProcErrLog);
		pVm->xErrLog = xErrLog;
		break;
										}
	case PH7_VM_CONFIG_EXEC_VALUE: {
		/* Script return value */
		ph7_value **ppValue = va_arg(ap,ph7_value **);
#ifdef UNTRUST
		if( ppValue == 0 ){
			rc = SXERR_CORRUPT;
			break;
		}
#endif
		*ppValue = &pVm->sExec;
		break;
								   }
	case PH7_VM_CONFIG_IO_STREAM: {
		/* Register an IO stream device */
		const ph7_io_stream *pStream = va_arg(ap,const ph7_io_stream *);
		/* Make sure we are dealing with a valid IO stream. A wrapper has to be
		 * able to do ONE of the two things a wrapper does -- open a byte stream
		 * or open a directory. php's glob:// is a dir_opener and nothing else,
		 * and demanding xOpen here would leave `opendir('glob://…')` with no
		 * device to reach. */
		if( pStream == 0 || pStream->zName == 0 || pStream->zName[0] == 0 ||
			((pStream->xOpen == 0 || pStream->xRead == 0) && pStream->xOpenDir == 0) ){
				/* Invalid stream */
				rc = SXERR_INVALID;
				break;
		}
		if( pVm->pDefStream == 0 && SyStrnicmp(pStream->zName,"file",sizeof("file")-1) == 0 ){
			/* Make the 'file://' stream the defaut stream device */
			pVm->pDefStream = pStream;
		}
		/* Insert in the appropriate container */
		rc = SySetPut(&pVm->aIOstream,(const void *)&pStream);
		break;
								  }
	case PH7_VM_CONFIG_EXTRACT_OUTPUT: {
		/* Point to the VM internal output consumer buffer */
		const void **ppOut = va_arg(ap,const void **);
		unsigned int *pLen = va_arg(ap,unsigned int *);
#ifdef UNTRUST
		if( ppOut == 0 || pLen == 0 ){
			rc = SXERR_CORRUPT;
			break;
		}
#endif
		*ppOut = SyBlobData(&pVm->sConsumer);
		*pLen  = SyBlobLength(&pVm->sConsumer);
		break;
									   }
	case PH7_VM_CONFIG_HTTP_REQUEST:{
		/* Raw HTTP request*/
		const char *zRequest = va_arg(ap,const char *);
		int nByte = va_arg(ap,int);
		if( SX_EMPTY_STR(zRequest) ){
			rc = SXERR_EMPTY;
			break;
		}
		if( nByte < 0 ){
			/* Compute length automatically */
			nByte = (int)SyStrlen(zRequest);
		}
		/* Process the request */
		rc = PH7_VmHttpProcessRequest(&(*pVm),zRequest,nByte);
		/* Mark this VM as operating in HTTP context only on success */
		if( rc == SXRET_OK ){
			pVm->bHttpContext = 1;
			/* php's cli-server is not the CLI: it defines no STDIN, STDOUT or
			 * STDERR, so a request that names one meets an undefined constant. */
			PH7_VmDeleteConstant(pVm,"STDIN");
			PH7_VmDeleteConstant(pVm,"STDOUT");
			PH7_VmDeleteConstant(pVm,"STDERR");
			/* php's cli-server registers no STDIN, STDOUT or STDERR, and opens
			 * the requested script as a stream: that is resource 1, and the
			 * script's own first resource is 2. A VM that has numbered something
			 * already (standard handles a reused VM keeps) stays where it is. */
			if( SyHashTotalEntry(&pVm->hResourceId) == 0 ){
				pVm->nResourceIdNext = 2;
			}
			if( pVm->iResponseStatus == 0 ){
				/* A request-driven run starts at 200, which is what
				 * http_response_code() reads back before anything sets one. */
				pVm->iResponseStatus = 200;
			}
			/* php's expose_php: every web response starts out naming the
			 * engine (php_request_startup), first in headers_list(). */
			if( PH7_VmIniGetBool(pVm,"expose_php",1) ){
				PH7_VmSetResponseHeader(pVm,"X-Powered-By","PHP/" PHP_COMPAT_VERSION,
					sizeof("PHP/" PHP_COMPAT_VERSION)-1);
			}
		}
		break;
									}
	case PH7_VM_CONFIG_DEFAULT_CONTENT_TYPE: {
		const char **pzType = va_arg(ap, const char **);
		unsigned int *pnType = va_arg(ap, unsigned int *);
		PH7_VmDefaultContentType(pVm,&pVm->sDefaultType);
		if( pzType && pnType ){
			*pzType = (const char *)SyBlobData(&pVm->sDefaultType);
			*pnType = SyBlobLength(&pVm->sDefaultType);
		}
		break;
	}
	case PH7_VM_CONFIG_RESPONSE_STATUS_LINE: {
		const char **pzLine = va_arg(ap, const char **);
		unsigned int *pnLine = va_arg(ap, unsigned int *);
		if( pzLine && pnLine ){
			*pzLine = (const char *)SyBlobData(&pVm->sStatusLine);
			*pnLine = SyBlobLength(&pVm->sStatusLine);
		}
		break;
	}
	case PH7_VM_CONFIG_RESPONSE_STATUS: {
		/* Extract HTTP response status code */
		int *pStatus = va_arg(ap, int *);
		if( pStatus ){
			/* A response nothing set a code for goes out as 200. */
			*pStatus = pVm->iResponseStatus ? pVm->iResponseStatus : 200;
		}
		break;
										}
	case PH7_VM_CONFIG_RESPONSE_LINES: {
		typedef int (*ProcLineConsumer)(const char *,unsigned int,void *);
		ProcLineConsumer xCallback = va_arg(ap, ProcLineConsumer);
		void *pUserData = va_arg(ap, void *);
		if( xCallback ){
			VmResponseHeader *aHdr = (VmResponseHeader *)SySetBasePtr(&pVm->aResponseHeaders);
			sxu32 k, nHdr = SySetUsed(&pVm->aResponseHeaders);
			SyBlob sLine;
			SyBlobInit(&sLine,&pVm->sAllocator);
			for( k = 0; k < nHdr; k++ ){
				PH7_VmResponseHeaderLine(&aHdr[k],&sLine);
				rc = xCallback((const char *)SyBlobData(&sLine),SyBlobLength(&sLine),pUserData);
				if( rc != PH7_OK ){
					break;
				}
			}
			SyBlobRelease(&sLine);
		}
		break;
										 }
	case PH7_VM_CONFIG_RESPONSE_HEADERS: {
		/* Iterate response headers via callback */
		typedef int (*ProcHeaderConsumer)(const char *,unsigned int,const char *,unsigned int,void *);
		ProcHeaderConsumer xCallback = va_arg(ap, ProcHeaderConsumer);
		void *pUserData = va_arg(ap, void *);
		if( xCallback ){
			VmResponseHeader *aHdr = (VmResponseHeader *)SySetBasePtr(&pVm->aResponseHeaders);
			sxu32 k, nHdr = SySetUsed(&pVm->aResponseHeaders);
			for( k = 0; k < nHdr; k++ ){
				rc = xCallback(aHdr[k].sName.zString, aHdr[k].sName.nByte,
							   aHdr[k].sValue.zString, aHdr[k].sValue.nByte,
							   pUserData);
				if( rc != PH7_OK ){
					break;
				}
			}
		}
		break;
										 }
	default:
		/* Unknown configuration option */
		rc = SXERR_UNKNOWN;
		break;
	}
	return rc;
}
/* Forward declaration */
static const char * VmInstrToString(sxi32 nOp);
/*
 * This routine is used to dump PH7 byte-code instructions to a human readable
 * format.
 * The dump is redirected to the given consumer callback which is responsible
 * of consuming the generated dump perhaps redirecting it to its standard output
 * (STDOUT).
 */
static sxi32 VmByteCodeDump(
	SySet *pByteCode,       /* Bytecode container */
	ProcConsumer xConsumer, /* Dump consumer callback */
	void *pUserData         /* Last argument to xConsumer() */
	)
{
	static const char zDump[] = {
		"====================================================\n"
		"PH7 VM Dump\n"
		"====================================================\n"
	};
	VmInstr *pInstr,*pEnd;
	sxi32 rc = SXRET_OK;
	sxu32 n;
	/* Point to the PH7 instructions */
	pInstr = (VmInstr *)SySetBasePtr(pByteCode);
	pEnd   = &pInstr[SySetUsed(pByteCode)];
	n = 0;
	xConsumer((const void *)zDump,sizeof(zDump)-1,pUserData);
	/* Dump instructions */
	for(;;){
		if( pInstr >= pEnd ){
			/* No more instructions */
			break;
		}
		/* Format and call the consumer callback */
		rc = SyProcFormat(xConsumer,pUserData,"%s %8d %8u %#8x [%u] L%u\n",
			VmInstrToString(pInstr->iOp),pInstr->iP1,pInstr->iP2,
			SX_PTR_TO_INT(pInstr->p3),n,pInstr->nLine);
		if( rc != SXRET_OK ){
			/* Consumer routine request an operation abort */
			return rc;
		}
		++n;
		pInstr++; /* Next instruction in the stream */
	}
	return rc;
}
/*
 * Save the execution state of a fiber/generator context.
 * This may be called multiple times as PH7_SUSPEND propagates up through
 * nested VmByteCodeExec calls. Each level overwrites pc/nTos with its own
 * values, so the last (outermost) call wins — which is the fiber's own level.
 * Frame detachment is NOT done here; it's handled by VmStartCtx/VmResumeCtx
 * when VmByteCodeExec returns.
 */
PH7_PRIVATE sxi32 VmSuspendCtx(
	ph7_vm *pVm,
	ph7_exec_ctx *pCtx,
	sxi32 pc,
	sxi32 nTos
	)
{
	(void)pVm; /* unused — frame detach moved to VmStartCtx/VmResumeCtx */
	pCtx->pc = pc;
	pCtx->nTos = nTos;
	pCtx->iState = PH7_CTX_STATE_SUSPENDED;
	return PH7_SUSPEND;
}
/*
 * Resolve named-argument mapping.
 *
 * For each actual argument in the call, determine which formal parameter it
 * maps to (by name or by position).  On success, aSlot[i] contains the
 * formal-parameter index for actual arg i, -1 if it overflows into the
 * variadic collector, or -2 if still unresolved.  aUsed[k] is set to 1 for
 * every formal parameter that received a value.
 *
 * Returns SXRET_OK on success.  On error (duplicate, unknown parameter,
 * positional-overlaps-named) it raises php's CATCHABLE \Error via
 * VmThrowNamedArgError and returns that status: PH7_EXCEPTION (route it to the
 * enclosing try, as the OP_CALL arg-binding throws do) or PH7_ABORT.
 */
PH7_PRIVATE sxi32 VmResolveNamedArgs(
	ph7_vm *pVm,
	VmCallArgMap *pMap,           /* Named-arg metadata from the instruction */
	ph7_vm_func_arg *aFormalArg,  /* Formal parameter array */
	sxu32 nNonVariadic,           /* Number of non-variadic formal params */
	sxi32 iVariadicIdx,           /* Index of the variadic param, or -1 */
	sxu32 nActual,                /* Number of actual arguments on the stack */
	sxi32 *aSlot,                 /* OUT: mapping actual->formal */
	sxu8  *aUsed                  /* OUT: which formals are used */
)
{
	sxi32 posIdx = 0;
	sxi32 nNamedHigh = 0; /* php's num_args as the names left it: highest formal + 1 */
	sxu32 i;
	int bSeenNamed = 0;
	sxu32 nNamedRun = 0;  /* the written argument the last named slot came from */
	char zErrMsg[256];
	SyZero(aUsed, nNonVariadic * sizeof(sxu8));
	for( i = 0; i < nActual; i++ ){
		aSlot[i] = -2;
	}
	for( i = 0; i < nActual; i++ ){
		if( i < pMap->nTotal && pMap->aNames[i].nByte > 0 ){
			/* Named argument — find formal by name */
			int found = 0;
			bSeenNamed = 1;
			nNamedRun = pMap->aRun ? pMap->aRun[i] : 0;
			sxu32 k;
			for( k = 0; k < nNonVariadic; k++ ){
				if( aFormalArg[k].sName.nByte == pMap->aNames[i].nByte
					&& SyMemcmp(aFormalArg[k].sName.zString,
						pMap->aNames[i].zString,
						pMap->aNames[i].nByte) == 0 ){
					if( aUsed[k] ){
						SyBufferFormat(zErrMsg,sizeof(zErrMsg),
							"Named parameter $%.*s overwrites previous argument",
							(int)pMap->aNames[i].nByte,pMap->aNames[i].zString);
						return VmThrowNamedArgError(&(*pVm),zErrMsg,(sxu32)SyStrlen(zErrMsg));
					}
					aSlot[i] = (sxi32)k;
					aUsed[k] = 1;
					if( (sxi32)k >= nNamedHigh ){
						nNamedHigh = (sxi32)k + 1;
					}
					found = 1;
					break;
				}
			}
			if( !found ){
				if( iVariadicIdx >= 0 ){
					/* An extra the variadic collects is keyed by its name, so a second
					 * one under the same name would overwrite the first in the collected
					 * array: php refuses it with the same Error a named formal gets.
					 * Only a NAMED earlier extra can collide -- a positional overflow
					 * is keyed by index. */
					sxu32 j;
					for( j = 0; j < i; j++ ){
						if( aSlot[j] == -1 && j < pMap->nTotal
							&& pMap->aNames[j].nByte == pMap->aNames[i].nByte
							&& SyMemcmp(pMap->aNames[j].zString,pMap->aNames[i].zString,
								pMap->aNames[i].nByte) == 0 ){
							SyBufferFormat(zErrMsg,sizeof(zErrMsg),
								"Named parameter $%.*s overwrites previous argument",
								(int)pMap->aNames[i].nByte,pMap->aNames[i].zString);
							return VmThrowNamedArgError(&(*pVm),zErrMsg,(sxu32)SyStrlen(zErrMsg));
						}
					}
					aSlot[i] = -1; /* goes to variadic with string key */
				}else{
					SyBufferFormat(zErrMsg,sizeof(zErrMsg),
						"Unknown named parameter $%.*s",
						(int)pMap->aNames[i].nByte,pMap->aNames[i].zString);
					return VmThrowNamedArgError(&(*pVm),zErrMsg,(sxu32)SyStrlen(zErrMsg));
				}
			}
		}else{
			/* Positional argument. Source-syntax calls can't reach here after a
			 * named arg (the parser rejects it at compile time), but a call
			 * reconstructed from an array — call_user_func_array(['b'=>9, 'x']) —
			 * can, so enforce PHP's rule at this shared choke point. php holds the
			 * rule per UNPACK: `f(...['a'=>1], ...[2])` is legal, and its 2 binds
			 * after the highest parameter a name filled (zend's num_args), so a
			 * hole a name jumped over stays a hole. */
			if( bSeenNamed && (pMap->aRun == 0 || pMap->aRun[i] == nNamedRun) ){
				/* php has two sentences for the one rule: the argument list an
				 * UNPACK produced ends with ` during unpacking`, and the one
				 * call_user_func_array() rebuilt from an array does not. */
				if( pMap->bFromUnpack ){
					return VmThrowNamedArgError(&(*pVm),
						"Cannot use positional argument after named argument during unpacking",
						sizeof("Cannot use positional argument after named argument during unpacking") - 1);
				}
				return VmThrowNamedArgError(&(*pVm),
					"Cannot use positional argument after named argument",
					sizeof("Cannot use positional argument after named argument") - 1);
			}
			if( posIdx < nNamedHigh ){
				posIdx = nNamedHigh;
			}
			if( (sxu32)posIdx < nNonVariadic ){
				if( aUsed[posIdx] ){
					SyBufferFormat(zErrMsg,sizeof(zErrMsg),
						"Named parameter $%.*s overwrites previous argument",
						(int)aFormalArg[posIdx].sName.nByte,aFormalArg[posIdx].sName.zString);
					return VmThrowNamedArgError(&(*pVm),zErrMsg,(sxu32)SyStrlen(zErrMsg));
				}
				aSlot[i] = posIdx;
				aUsed[posIdx] = 1;
			}else if( iVariadicIdx >= 0 ){
				aSlot[i] = -1; /* overflow to variadic */
			}
			posIdx++;
		}
	}
	return SXRET_OK;
}
/*
 * Is this value an object implementing Traversable (Iterator / IteratorAggregate
 * / Generator)? Used by the spread sites to decide whether to unpack it.
 */
PH7_PRIVATE int VmValueIsTraversable(ph7_vm *pVm, ph7_value *pVal)
{
	if( (pVal->iFlags & MEMOBJ_OBJ) == 0 || pVal->x.pOther == 0 || pVm->pTraversableClass == 0 ){
		return 0;
	}
	return PH7_VmInstanceOf(((ph7_class_instance *)pVal->x.pOther)->pClass, pVm->pTraversableClass);
}
/*
 * Shared body of the two Traversable-spread steps. An ARRAY source can only hand
 * over the two key types an array holds, but an ITERATOR may answer key() with
 * anything at all, so php screens it: `Keys must be of type int|string during
 * {array,argument} unpacking` is an Error raised at the offending element, and it
 * refuses a float (a WHOLE one included), a bool, a null and a resource as well as
 * the two containers — this is not the offset rule set, which folds all four.
 *
 * What survives the screen follows php's ordinary 8.1 unpack rules, which are the
 * ones an array source already gets: a key that stays a STRING is kept, a key that
 * FOLDS to an integer — a canonical numeric string like "7" among them — is
 * renumbered. PH7_HashmapKeyIsInt answers that fold, and asking it is what keeps
 * `yield "7" => v` off the integer key 7 the raw insert would have written.
 *
 * On the ARGUMENT path the kept string key is what makes the element a NAMED
 * argument: VmSpreadCaptureRun reads the temp map's node keys, so binding, the
 * unknown-name Error and the duplicate-name Error all come for free. Before this,
 * both steps threw the key away — `[...$gen]` silently renumbered a key php
 * refuses, and `f(...$gen)` passed a named argument positionally, which is a
 * DIFFERENT parameter's value with no diagnostic at all.
 */
static sxi32 VmSpreadKeyedStep(ph7_vm *pVm, ph7_value *pKey, ph7_value *pValue,
                               ph7_hashmap *pMap, int bArgs)
{
	SyBlob sMsg;
	sxi32 rc;
	int bKeep;
	if( (pKey->iFlags & (MEMOBJ_STRING|MEMOBJ_INT)) == 0
	 || (pKey->iFlags & (MEMOBJ_REAL|MEMOBJ_BOOL|MEMOBJ_NULL|MEMOBJ_OBJ|MEMOBJ_HASHMAP|MEMOBJ_RES)) ){
		SyBlobInit(&sMsg,&pVm->sAllocator);
		SyBlobFormat(&sMsg,"Keys must be of type int|string during %s unpacking",
			bArgs ? "argument" : "array");
		rc = VmThrowFromVm(&(*pVm),"Error",(const char *)SyBlobData(&sMsg),SyBlobLength(&sMsg));
		SyBlobRelease(&sMsg);
		return (rc == SXERR_ABORT) ? PH7_ABORT : PH7_EXCEPTION;
	}
	/* PH7_HashmapKeyIsInt may cast pKey to a string to answer; pKey is the walk's
	 * own temporary, released the moment this step returns. */
	bKeep = (pKey->iFlags & MEMOBJ_STRING) && !PH7_HashmapKeyIsInt(pKey);
	if( bKeep && bArgs && PH7_HashmapLookup(pMap,pKey,0) == SXRET_OK ){
		/* Two elements under the same string key are two NAMED arguments with the
		 * same name, which php refuses. The array path lets the later one win (that
		 * IS php's array-unpack rule), but here the collision would silently drop an
		 * argument: the temp map keeps one element, so the callee would be handed a
		 * shorter list with no diagnostic. The message is the binder's own — a
		 * duplicate spread ACROSS two sources still reaches it there. */
		SyBlobInit(&sMsg,&pVm->sAllocator);
		SyBlobFormat(&sMsg,"Named parameter $%.*s overwrites previous argument",
			(int)SyBlobLength(&pKey->sBlob),(const char *)SyBlobData(&pKey->sBlob));
		rc = VmThrowFromVm(&(*pVm),"Error",(const char *)SyBlobData(&sMsg),SyBlobLength(&sMsg));
		SyBlobRelease(&sMsg);
		return (rc == SXERR_ABORT) ? PH7_ABORT : PH7_EXCEPTION;
	}
	PH7_HashmapInsert(pMap, bKeep ? pKey : 0 /* auto-index */, pValue);
	return SXRET_OK;
}
/*
 * PH7_VmIteratorWalk step for array-literal Traversable spread `[...$it]`:
 * merge each element with PHP 8.1 array-unpack key rules — string keys are
 * preserved (later wins), integer keys are renumbered.
 */
PH7_PRIVATE sxi32 VmSpreadMergeStep(ph7_vm *pVm, ph7_value *pKey, ph7_value *pValue, void *pUserData)
{
	return VmSpreadKeyedStep(pVm,pKey,pValue,(ph7_hashmap *)pUserData,0);
}
/*
 * PH7_VmIteratorWalk step for call-argument Traversable spread `f(...$it)`:
 * collect the elements into a temp array, keeping a string key so the CALL
 * replays it as a named argument.
 */
PH7_PRIVATE sxi32 VmSpreadValuesStep(ph7_vm *pVm, ph7_value *pKey, ph7_value *pValue, void *pUserData)
{
	return VmSpreadKeyedStep(pVm,pKey,pValue,(ph7_hashmap *)pUserData,1);
}
/*
 * Shared OP_SPREAD expansion tail: replace the stack slot holding an
 * array-to-unpack with the map's elements in insertion order, capturing one
 * VmSpreadRun (CALL/NEW derive their own arg-count growth from it). Used by both
 * the plain-array path (*ppTos holds the map value) and the materialized-Traversable
 * path (*ppTos holds the iterator object; pMap is the temp).
 * The map is kept alive across the walk — the stack slot may hold its ONLY
 * reference (literal / call-result temp), and releasing it mid-walk restores
 * the nodes' value slots to the freelist (the old open-coded copy then read
 * the reset slots and pushed nulls: f(...[1,2]) bound null/null). A
 * sole-owner temp's elements are deep-copied (PH7_MemObjStore) so nested
 * containers and blobs survive the trailing unref; a shared map keeps the
 * historical zero-copy aliasing (PH7_MemObjLoad) for f(...$var).
 */
/*
 * Record one OP_SPREAD expansion for PHP 8.1 named-key replay: a run anchored at
 * the first stack slot written (pFirst) plus one key entry per element, walked in
 * insertion order (string key -> named, integer key -> positional). Best-effort —
 * on OOM the capture is skipped and the call falls back to positional binding
 * (pre-8.1 behavior). Must run while pMap's nodes are still alive (before unref).
 */
static void VmSpreadCaptureRun(ph7_vm *pVm, ph7_value *pFirst, ph7_hashmap *pMap, sxu32 nCount)
{
	VmSpreadRun sRun;
	ph7_hashmap_node *pNode;
	sxu32 i;
	sRun.pStart = pFirst;
	sRun.nCount = nCount;
	sRun.nKeyStart = SySetUsed(&pVm->aSpreadKey);
	sRun.nBlobStart = SyBlobLength(&pVm->sSpreadKeyBlob);
	if( SySetPut(&pVm->aSpreadRun, (const void *)&sRun) != SXRET_OK ){
		return;
	}
	pNode = PH7_HashmapFirst(pMap);
	for( i = 0; i < nCount && pNode; i++ ){
		VmSpreadKey sKey;
		if( pNode->iType == HASHMAP_BLOB_NODE && SyBlobLength(&pNode->xKey.sKey) > 0 ){
			/* String key -> named argument. Copy the bytes so the name survives
			 * the source map's release before CALL replays them. */
			sKey.nOff = (sxu32)SyBlobLength(&pVm->sSpreadKeyBlob);
			sKey.nLen = (sxu32)SyBlobLength(&pNode->xKey.sKey);
			SyBlobAppend(&pVm->sSpreadKeyBlob, SyBlobData(&pNode->xKey.sKey), sKey.nLen);
		}else{
			/* Integer key (or empty-string key, treated positionally) */
			sKey.nOff = 0;
			sKey.nLen = 0;
		}
		SySetPut(&pVm->aSpreadKey, (const void *)&sKey);
		pNode = pNode->pPrev; /* forward link */
	}
}
/* Clear the spread-key capture buffers (runs/keys/blob). aEffArgName is left
 * intact — it is rebuilt (and its blob dependency retired) at the next build. */
static void VmSpreadCaptureReset(ph7_vm *pVm)
{
	SySetReset(&pVm->aSpreadRun);
	SySetReset(&pVm->aSpreadKey);
	SyBlobReset(&pVm->sSpreadKeyBlob);
}
/* Truncate THIS call's captured spread runs — the suffix [nSpreadCallBase, end)
 * that VmSpreadOwnExtra assigned to the dispatching CALL/NEW — restoring the
 * buffers to the enclosing call's state. A no-op when this call owns no run.
 * Every spread-bearing CALL/NEW MUST invoke this (directly, or via
 * VmBuildEffectiveArgMap which ends with it) before returning — an unconsumed run
 * outlives the call in the VM-global buffers and corrupts a later call in the
 * same interpreter (e.g. across .phpt files sharing one VM). Indexing by the
 * pre-computed run base (not a pStart scan) is what keeps an enclosing empty
 * `...[]` run — which shares its zero-width anchor with a nested call's base
 * slot — from being consumed by that nested call. */
PH7_PRIVATE void VmSpreadConsume(ph7_vm *pVm)
{
	sxu32 nRun = SySetUsed(&pVm->aSpreadRun);
	sxu32 rStart = pVm->nSpreadCallBase;
	VmSpreadRun *aRun;
	if( rStart >= nRun ){
		return; /* this call owns no run (none captured, or already consumed) */
	}
	aRun = (VmSpreadRun *)SySetBasePtr(&pVm->aSpreadRun);
	SySetTruncate(&pVm->aSpreadKey, aRun[rStart].nKeyStart);
	if( aRun[rStart].nBlobStart <= SyBlobLength(&pVm->sSpreadKeyBlob) ){
		pVm->sSpreadKeyBlob.nByte = aRun[rStart].nBlobStart;
	}
	SySetTruncate(&pVm->aSpreadRun, rStart);
}
/*
 * Net operand-slot growth contributed by THIS call/NEW's own argument unpacks —
 * the captured spread runs anchored in this call's argument region at the top of
 * the stack. iP1 is the compile-time argument count; pTos points one past the
 * last pushed argument (the callable slot for CALL, the class-name slot for NEW).
 *
 * Walks the compile-time argument positions right-to-left, matching each against
 * the captured runs top-down: a position whose slots end at the current top is a
 * non-empty unpack (nCount slots, +nCount-1 net); an empty run anchored at the
 * current boundary is a `...[]` (one compile position, zero slots, -1 net); any
 * other position is a single ordinary slot. Stopping after iP1 positions leaves
 * an ENCLOSING call's runs (which sit BELOW this call's arguments) untouched, so
 * they are counted only by that call. This replaces the old shared
 * pVm->iSpreadExtra accumulator, which a spread-bearing call nested in another
 * call's argument list (`h(...$a, k: g(...$b))`) both over-read and then zeroed.
 *
 * ALSO records pVm->nSpreadCallBase — the index of the first run this walk
 * assigned to the call — so VmBuildEffectiveArgMap / VmSpreadConsume partition by
 * that exact boundary rather than re-deriving it from pStart (which is ambiguous
 * for a zero-width `...[]` run that shares a nested call's base slot).
 */
PH7_PRIVATE sxi32 VmSpreadOwnExtra(ph7_vm *pVm, sxi32 iP1, ph7_value *pTos)
{
	sxu32 nRun = SySetUsed(&pVm->aSpreadRun);
	VmSpreadRun *aRun;
	ph7_value *pEnd = pTos;
	sxi32 nPos = iP1;
	sxi32 ri, extra = 0;
	if( nRun == 0 ){
		pVm->nSpreadCallBase = 0;
		return 0;
	}
	aRun = (VmSpreadRun *)SySetBasePtr(&pVm->aSpreadRun);
	ri = (sxi32)nRun - 1;
	while( nPos > 0 ){
		if( ri >= 0 && aRun[ri].nCount > 0 && aRun[ri].pStart + aRun[ri].nCount == pEnd ){
			/* A non-empty unpack occupying nCount slots. */
			pEnd = aRun[ri].pStart;
			extra += (sxi32)aRun[ri].nCount - 1;
			ri--;
		}else if( ri >= 0 && aRun[ri].nCount == 0 && aRun[ri].pStart == pEnd ){
			/* An empty unpack (`...[]`): one compile position, zero slots. */
			extra -= 1;
			ri--;
		}else{
			/* An ordinary single-slot argument. */
			pEnd--;
		}
		nPos--;
	}
	/* Runs (ri, nRun) were matched to this call; ri is the last one left for an
	 * enclosing call (or -1). This call's runs begin at ri+1. */
	pVm->nSpreadCallBase = (sxu32)(ri + 1);
	return extra;
}
PH7_PRIVATE void VmSpreadExpandMap(ph7_vm *pVm, ph7_value **ppTos, ph7_hashmap *pMap, int bVarSource)
{
	ph7_value *pTos = *ppTos;
	sxu32 nEntry = pMap->nEntry;
	if( nEntry == 0 ){
		/* Nothing to unpack — remove the source from the stack */
		VmSpreadCaptureRun(pVm, pTos, pMap, 0); /* empty run: keeps compile-arg alignment */
		VmPopOperand(&pTos, 1);
	}else{
		ph7_hashmap_node *pNode;
		ph7_value *pElem;
		sxu32 i;
		int bTemp;
		/* An unpacked element can be BOUND by reference (see the nIdx assignment below),
		 * so a source array that other variables share has to separate first — otherwise
		 * the callee's write-back lands in the shared map and `$k = $j; f(...$j);` with
		 * `function f(&$x)` changes `$k` too. Separating a SOLE owner is a no-op, so the
		 * ordinary spread pays nothing for this. */
		if( bVarSource
		 && pMap != pVm->pGlobal
		 && ((*ppTos)->iFlags & MEMOBJ_HASHMAP)
		 && (ph7_hashmap *)(*ppTos)->x.pOther == pMap ){
			/* Only when the stack slot IS this array: the Traversable path hands us a
			 * temporary map materialized from an ITERATOR, and the slot still holds the
			 * object. */
			ph7_hashmap *pSep = PH7_HashmapCowSeparate(pVm,*ppTos);
			if( pSep ){
				pMap = pSep;
				nEntry = pMap->nEntry;
			}
		}
		pMap->iRef++;
		bTemp = (pMap->iRef == 2); /* the stack slot held the only reference */
		/* Record the run + element keys before any release (nodes still alive).
		 * pTos is the source slot, which becomes the first element's slot. */
		VmSpreadCaptureRun(pVm, pTos, pMap, nEntry);
		/* Overwrite the source slot with the first element */
		pNode = PH7_HashmapFirst(pMap);
		pElem = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj, pNode->nValIdx);
		PH7_MemObjRelease(pTos);
		if( pElem ){
			if( bTemp ){
				PH7_MemObjStore(pElem, pTos);
			}else{
				PH7_MemObjLoad(pElem, pTos);
			}
		}
		/* php binds an UNPACKED argument by reference when the callee asks for one: the
		 * element itself is the lvalue, and `f(...$a)` with `function f(&$x)` writes back
		 * into `$a[0]`. Carrying the element's memory-object index is what lets the
		 * ordinary by-ref binder do that — without it every unpacked argument looked like
		 * a literal and the whole call was refused. A TEMPORARY source array (`f(...[1])`)
		 * is exempt: its elements die with it, so they stay unbound (php writes into a
		 * temporary nothing can observe). The source array outlives the call — it is
		 * pinned on the operand stack until the arguments are consumed. */
		pTos->nIdx = (bVarSource && !bTemp) ? pNode->nValIdx : SXU32_HIGH;
		if( !bVarSource || bTemp ){
			pTos->iFlags |= MEMOBJ_AUX_CUFVAL;
		}
		/* Traverse in insertion order (pPrev is the forward link
		 * in PHL's circular doubly-linked hashmap node list). */
		pNode = pNode->pPrev;
		/* Push the remaining elements */
		for( i = 1; i < nEntry; i++ ){
			pTos++;
			PH7_MemObjInit(pVm, pTos);
			pElem = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj, pNode->nValIdx);
			if( pElem ){
				if( bTemp ){
					PH7_MemObjStore(pElem, pTos);
				}else{
					PH7_MemObjLoad(pElem, pTos);
				}
			}
			pTos->nIdx = (bVarSource && !bTemp) ? pNode->nValIdx : SXU32_HIGH; /* see the first element */
			if( !bVarSource || bTemp ){
				pTos->iFlags |= MEMOBJ_AUX_CUFVAL;
			}
			pNode = pNode->pPrev;
		}
		PH7_HashmapUnref(pMap);
	}
	*ppTos = pTos;
}
/*
 * Build the effective per-actual-slot argument-name map for a CALL/NEW whose
 * argument list contained an unpack (spread). `pCompile` is the compile-time
 * VmCallArgMap (indexed by compile-time argument position); pArg/nActual describe
 * the flattened actual arguments on the stack. Replays the captured spread runs +
 * element keys, interleaving them with the compile-time names at their real
 * post-expansion positions, into pVm->aEffArgName (one SyString per actual slot).
 *
 * Per-call scope: OP_SPREAD accumulates runs from EVERY currently-evaluating call
 * (an inner spread-bearing call runs between two of an outer call's spreads), so a
 * call's runs are the contiguous SUFFIX whose pStart lands in [pArg, top). Runs
 * below pArg belong to an enclosing, not-yet-built call and are skipped. Before
 * returning, this call's runs (and their keys/blob bytes) are TRUNCATED away,
 * restoring the buffers to the enclosing call's state — this is the per-call reset
 * (there is no global lazy flag). MUST run once per spread call, hence the caller
 * invokes it against the FINAL argument base (methods rebuild after their
 * method-name slot pop shifts pArg).
 *
 * Returns 1 and fills *pEff (nTotal == nActual, aNames -> aEffArgName base,
 * bHasNamed set) when at least one actual slot is named; returns 0 to keep the
 * positional fast path. The returned names alias pVm->sSpreadKeyBlob (spread keys)
 * and the compile map (compile names); both stay valid until the next OP_SPREAD,
 * which is after this call's synchronous named-arg resolution.
 */
static int VmBuildEffectiveArgMap(ph7_vm *pVm, VmCallArgMap *pCompile,
	ph7_value *pArg, sxu32 nActual, VmCallArgMap *pEff)
{
	sxu32 nRun = SySetUsed(&pVm->aSpreadRun);
	VmSpreadRun *aRun;
	VmSpreadKey *aKey;
	const char *zKeyBase;
	sxu32 nTotal = pCompile ? pCompile->nTotal : 0;
	int bAnyNamed = 0;
	sxu32 ai, ci, ri, rStart;
	if( nRun == 0 ){
		/* No spread captured at all — the compile map is already aligned. */
		return 0;
	}
	aRun = (VmSpreadRun *)SySetBasePtr(&pVm->aSpreadRun);
	aKey = (VmSpreadKey *)SySetBasePtr(&pVm->aSpreadKey);
	zKeyBase = (const char *)SyBlobData(&pVm->sSpreadKeyBlob);
	/* This call's runs begin at the boundary VmSpreadOwnExtra assigned (runs below
	 * it belong to an enclosing, not-yet-built call). Indexing by that boundary —
	 * rather than a pStart scan — is what keeps an enclosing zero-width `...[]` run
	 * that shares this call's base slot from being mis-attributed here. */
	ri = pVm->nSpreadCallBase;
	rStart = ri;
	if( rStart >= nRun ){
		/* No run anchored in this call's argument region — nothing to realign. */
		return 0;
	}
	SySetReset(&pVm->aEffArgName);
	SySetReset(&pVm->aEffArgRun);
	ci = 0;
	ai = 0;
	while( ai < nActual ){
		SyString sName;
		sxu32 nRunId;
		SyZero(&sName, sizeof(sName)); /* positional by default (nByte == 0) */
		/* Empty runs (spread of []) anchored here consumed a compile arg but no
		 * slot — skip past their compile-name entry to keep alignment. */
		while( ri < nRun && aRun[ri].pStart == &pArg[ai] && aRun[ri].nCount == 0 ){
			ci++; ri++;
		}
		if( ri < nRun && aRun[ri].pStart == &pArg[ai] && aRun[ri].nCount > 0 ){
			/* A run of spread elements: one name per element from its key. Keys
			 * are indexed by the run's own nKeyStart, so a non-matching (leaked)
			 * run never desyncs the key stream. */
			sxu32 j, K = aRun[ri].nCount, ks = aRun[ri].nKeyStart;
			nRunId = ci + 1;
			for( j = 0; j < K; j++ ){
				SyZero(&sName, sizeof(sName));
				if( aKey[ks + j].nLen > 0 ){
					SyStringInitFromBuf(&sName, zKeyBase + aKey[ks + j].nOff, aKey[ks + j].nLen);
					bAnyNamed = 1;
				}
				SySetPut(&pVm->aEffArgName, (const void *)&sName);
				SySetPut(&pVm->aEffArgRun, (const void *)&nRunId);
			}
			ai += K;
			ci++; ri++;
		}else{
			/* Non-spread compile argument: carry its compile-time name (if any). */
			if( ci < nTotal && pCompile->aNames[ci].nByte > 0 ){
				sName = pCompile->aNames[ci];
				bAnyNamed = 1;
			}
			nRunId = ci + 1;
			SySetPut(&pVm->aEffArgName, (const void *)&sName);
			SySetPut(&pVm->aEffArgRun, (const void *)&nRunId);
			ai++;
			ci++;
		}
	}
	/* Consume this call's runs, restoring the buffers to the enclosing call's
	 * state. The just-built names still alias the (now logically-truncated) blob
	 * bytes until this call's synchronous resolution completes, before the next
	 * spread — the truncation only lowers the length, it does not free. */
	VmSpreadConsume(pVm);
	if( !bAnyNamed ){
		/* Every actual slot is positional — keep the fast positional path. */
		return 0;
	}
	/* pEff is the caller's stack local: every field this map does not set is
	 * zero, the per-slot side tables (aKeepRef, aArgLine) included */
	SyZero(pEff,sizeof(VmCallArgMap));
	pEff->bHasNamed = 1;
	pEff->bFromUnpack = 1; /* picks php's ` during unpacking` refusal wording */
	pEff->bIsNamespaced = pCompile ? pCompile->bIsNamespaced : 0;
	pEff->bStrict = pCompile ? pCompile->bStrict : 0;
	pEff->nOrigNameLit = pCompile ? pCompile->nOrigNameLit : 0;
	if( pCompile ){
		/* what describes the CALL rather than its argument positions */
		pEff->nNewClassInstr = pCompile->nNewClassInstr;
		pEff->sNewAnon = pCompile->sNewAnon;
	}
	/* This map is only ever built for a SPREAD call, whose runtime positions do not
	 * match the ones the compiler classified — so it carries no argument shapes and
	 * the by-ref binders fall back to their runtime test. Zeroed explicitly: pStorage
	 * is the caller's stack local. */
	pEff->bArgShapes = 0;
	pEff->nNonLvalMask = 0;
	pEff->nTempCallMask = 0;
	pEff->nTempDimMask = 0;
	pEff->nTotal = nActual;
	pEff->aNames = (SyString *)SySetBasePtr(&pVm->aEffArgName);
	pEff->aRun = (const sxu32 *)SySetBasePtr(&pVm->aEffArgRun);
	return 1;
}
/*
 * One-stop resolver for a CALL/NEW dispatch site: returns the effective argument
 * name map (the built spread-key map when it contributes names, else the compile
 * map) AND guarantees this call's captured spread runs are consumed. The build is
 * only meaningful with actual slots (nActual > 0); a net-zero-arg spread (`f(...[])`
 * — one compile arg, zero elements) still captured an empty run that MUST be
 * truncated, else it desyncs a later call in the VM-global buffers. So consume
 * unconditionally for a spread call when the build didn't run (after a build that
 * ran, VmSpreadConsume already fired and the second call is a harmless no-op).
 * pArg must be the site's FINAL argument base.
 */
PH7_PRIVATE VmCallArgMap *VmEffCallArgMap(ph7_vm *pVm, VmInstr *pInstr,
	ph7_value *pArg, sxu32 nActual, VmCallArgMap *pStorage)
{
	VmCallArgMap *pCompile = (VmCallArgMap *)pInstr->p3;
	if( pInstr->iP2 == 0 ){
		return pCompile; /* no spread: compile map already aligned, nothing captured */
	}
	if( nActual > 0 && VmBuildEffectiveArgMap(pVm, pCompile, pArg, nActual, pStorage) ){
		return pStorage;
	}
	VmSpreadConsume(pVm);
	return pCompile;
}
/*
 * Raise the PHP "Cannot use <type> as array" warning for a non-array source used in a
 * list / array-destructuring assignment. Shared by the positional OP_LOAD_LIST path and the
 * keyed OP_LOAD_IDX (iP2=7) path. The CALLER decides whether to warn at all — both paths
 * silence ONLY null (a bool source warns, php 8) — this only maps the type name and emits.
 */
PH7_PRIVATE void VmWarnCannotUseAsArray(ph7_vm *pVm, sxi32 iFlags)
{
	const char *zType = "unknown";
	char zMsg[64];
	if( iFlags & MEMOBJ_STRING ){
		zType = "string";
	}else if( iFlags & MEMOBJ_REAL ){
		/* REAL before INT: a whole-valued real carries MEMOBJ_REAL|MEMOBJ_INT (see the
		 * float-identity note), and PHP names it "float" here, not "int". A pure int has no
		 * REAL flag, so it still falls through to the int arm. */
		zType = "float";
	}else if( iFlags & MEMOBJ_INT ){
		zType = "int";
	}else if( iFlags & MEMOBJ_BOOL ){
		zType = "bool";
	}else if( iFlags & MEMOBJ_OBJ ){
		zType = "object";
	}else if( iFlags & MEMOBJ_RES ){
		zType = "resource";
	}
	SyBufferFormat(zMsg,sizeof(zMsg),"Cannot use %s as array",zType);
	PH7_VmThrowError(&(*pVm),0,PH7_CTX_WARNING,zMsg);
}
/*
 * A member access in isset()/empty()/`??` context (OP_MEMBER iP2 = PH7_MEMBER_ISSET/EMPTY/COALESCE)
 * is a silent lookup: a read-miss must not raise the "Undefined class attribute" / "Expecting class
 * instance" warnings, mirroring the array isset/empty path. What the access ANSWERS still differs
 * per context — see VmMemberCtxWantsValue.
 */
PH7_PRIVATE int VmMemberCtxIsLookup(sxi32 iP2)
{
	return iP2 == PH7_MEMBER_ISSET || iP2 == PH7_MEMBER_EMPTY || iP2 == PH7_MEMBER_COALESCE;
}
/*
 * Of the three silent lookups, the two that take the property's VALUE rather than a truth:
 * empty() judges emptiness on the value, and `??` IS the value (php's BP_VAR_IS read). Only
 * isset() stops at the truth.
 */
PH7_PRIVATE int VmMemberCtxWantsValue(sxi32 iP2)
{
	return iP2 == PH7_MEMBER_EMPTY || iP2 == PH7_MEMBER_COALESCE;
}
/*
 * In-flight magic-accessor guard (band A #3a) — php's property guard.
 * A __get body reading the SAME property of the SAME instance must not
 * re-enter __get (php falls back to the undefined-property path); entries
 * are pushed around the dispatch and popped after, so unrelated nested
 * reads (other names / other instances) still dispatch.
 */
static int VmGuardHeldIn(ph7_vm *pVm,void *pThis,const SyString *pName,void *pScope,sxu8 cKind)
{
	VmMagicGuard *aG;
	sxu32 nHash;
	sxu32 n;
	if( SySetUsed(&pVm->aMagicGuard) == 0 ){
		/* Common case (no accessor in flight): skip the name hash entirely —
		 * every hooked-property access consults the guard, often twice. */
		return FALSE;
	}
	aG = (VmMagicGuard *)SySetBasePtr(&pVm->aMagicGuard);
	nHash = SyBinHash((const void *)pName->zString,pName->nByte);
	for( n = 0; n < SySetUsed(&pVm->aMagicGuard); ++n ){
		if( aG[n].pThis == pThis && aG[n].nNameHash == nHash && aG[n].cKind == cKind
		 && aG[n].pScope == pScope ){
			return TRUE;
		}
	}
	return FALSE;
}
PH7_PRIVATE int VmMagicGuardHeld(ph7_vm *pVm,void *pThis,const SyString *pName,sxu8 cKind)
{
	VmMagicGuard *aG;
	sxu32 n;
	if( VmGuardHeldIn(&(*pVm),pThis,pName,0,cKind) ){
		return TRUE;
	}
	/* An access a lazy PROXY forwarded to its real instance from inside the
	 * proxy's own magic method carries that method's guard over (php's
	 * forward_write_to_lazy_object): the instance's magic is not entered again. */
	aG = (VmMagicGuard *)SySetBasePtr(&pVm->aMagicGuard);
	for( n = 0; n < SySetUsed(&pVm->aMagicGuard); ++n ){
		ph7_class_instance *pG = (ph7_class_instance *)aG[n].pThis;
		if( aG[n].cKind == cKind && aG[n].pScope == 0 && pG != 0 && pG != (ph7_class_instance *)pThis
		 && (pG->iFlags & VM_INSTANCE_LAZY_PROXY)
		 && PH7_ClassInstanceLazyTarget(&(*pVm),pG) == (ph7_class_instance *)pThis
		 && aG[n].nNameHash == SyBinHash((const void *)pName->zString,pName->nByte) ){
			return TRUE;
		}
	}
	return FALSE;
}
static void VmGuardPushIn(ph7_vm *pVm,void *pThis,const SyString *pName,void *pScope,sxu8 cKind)
{
	VmMagicGuard sG;
	sG.pThis = pThis;
	sG.nNameHash = SyBinHash((const void *)pName->zString,pName->nByte);
	sG.pScope = pScope;
	sG.cKind = cKind;
	SySetPut(&pVm->aMagicGuard,(const void *)&sG);
}
PH7_PRIVATE void VmMagicGuardPush(ph7_vm *pVm,void *pThis,const SyString *pName,sxu8 cKind)
{
	VmGuardPushIn(&(*pVm),pThis,pName,0,cKind);
}
PH7_PRIVATE void VmMagicGuardPop(ph7_vm *pVm)
{
	(void)SySetPop(&pVm->aMagicGuard);
}
/*
 * Whether the instruction immediately following an OP_MEMBER that missed (property absent) is a
 * write/modify of the member slot that lands DIRECTLY on it — so a fresh property should be
 * auto-created (PHP-style auto-vivification) for the op to work. Covers the read-modify-write forms
 * whose op immediately follows OP_MEMBER: increment/decrement and the compound-assign family
 * (`$o->n++`, `$o->s .= "x"`, `$o->c += 1`), plus a plain member store. Subscript-writes
 * (`$o->arr[] = x`, `$o->m[$k] = x`, `??=`) are NOT detectable here — the key sits between OP_MEMBER
 * and OP_STORE_IDX — so those are marked by the compiler instead (OP_MEMBER iP2 == PH7_MEMBER_WRITE).
 * One-token lookahead only.
 */
PH7_PRIVATE int VmMemberNextIsWrite(const VmInstr *pNext)
{
	switch( pNext->iOp ){
		case PH7_OP_STORE:
			return pNext->iP2 != 0;                          /* member store ($o->p = v) */
		case PH7_OP_STORE_REF:
			return pNext->iP2 != 0;                          /* member ref store ($o->p =& $x) */
		case PH7_OP_INCR: case PH7_OP_DECR:
		case PH7_OP_ADD_STORE: case PH7_OP_SUB_STORE: case PH7_OP_MUL_STORE:
		case PH7_OP_DIV_STORE: case PH7_OP_MOD_STORE: case PH7_OP_POW_STORE:
		case PH7_OP_CAT_STORE:
		case PH7_OP_SHL_STORE: case PH7_OP_SHR_STORE:
		case PH7_OP_BAND_STORE: case PH7_OP_BOR_STORE: case PH7_OP_BXOR_STORE:
			return 1;
		default:
			return 0;
	}
}
/*
 * The READ-MODIFY-WRITE subset of VmMemberNextIsWrite: the ops that need the
 * member's CURRENT value before they produce the new one (`$o->n++`, `$o->n .= 'x'`,
 * `$o->n += 1`). A plain store and a reference store are writes but not
 * read-modify-writes — neither reads the member — so an accessor class must not
 * treat them as one.
 */
PH7_PRIVATE int VmMemberNextIsRmw(const VmInstr *pNext)
{
	return pNext->iOp == PH7_OP_INCR || pNext->iOp == PH7_OP_DECR
	    || VmNextIsCompoundAssign(pNext);
}
/*
 * The `op=` family alone — php's ASSIGN_OP, which on a CONTAINER compiles to
 * ASSIGN_DIM_OP / ASSIGN_OBJ_OP: read the element, compute, write it back
 * through the container's own handlers. `++`/`--` are deliberately NOT here:
 * they are php's separate INC/DEC opcodes, and on an overloaded ELEMENT they
 * fetch for WRITING instead — which is why `$o['n'] += 2` stores through
 * offsetSet where `$o['n']++` only notices.
 */
PH7_PRIVATE int VmNextIsCompoundAssign(const VmInstr *pNext)
{
	switch( pNext->iOp ){
		case PH7_OP_ADD_STORE: case PH7_OP_SUB_STORE: case PH7_OP_MUL_STORE:
		case PH7_OP_DIV_STORE: case PH7_OP_MOD_STORE: case PH7_OP_POW_STORE:
		case PH7_OP_CAT_STORE:
		case PH7_OP_SHL_STORE: case PH7_OP_SHR_STORE:
		case PH7_OP_BAND_STORE: case PH7_OP_BOR_STORE: case PH7_OP_BXOR_STORE:
			return 1;
		default:
			return 0;
	}
}
/*
 * Which property a hook guard names beyond its name: a PRIVATE property is its
 * own, so a subclass's same-named property -- or a parent's private one met
 * from a subclass's hook -- is another property whose hooks still run. php
 * asks the same of the property's prototype, which only a private one does
 * not share with its namesakes. 0 for every other property.
 */
static void * VmHookScope(ph7_class_attr *pAttr)
{
	return pAttr->iProtection == PH7_CLASS_PROT_PRIVATE ? (void *)pAttr->pDeclClass : 0;
}
/*
 * Whether execution is currently INSIDE one of pAttr's own hook bodies on this
 * instance. php's rule: within ANY hook of property x (get or set alike),
 * `$this->x` addresses the raw backing store for BOTH reads and writes — so
 * every hook-dispatch decision checks both guard kinds, not just its own.
 */
static int VmHookGuardHeldOne(ph7_vm *pVm,void *pThis,ph7_class_attr *pAttr);
PH7_PRIVATE int VmHookGuardHeld(ph7_vm *pVm,void *pThis,ph7_class_attr *pAttr)
{
	VmFrame *pFrame;
	if( VmHookGuardHeldOne(&(*pVm),pThis,pAttr) ){
		return TRUE;
	}
	/* A lazy PROXY's hook ran on the proxy, and the backing access it made was
	 * forwarded to the real instance: there it is still the backing store. */
	pFrame = pVm->pFrame;
	while( pFrame && pFrame->pParent && (pFrame->iFlags & (VM_FRAME_EXCEPTION|VM_FRAME_CATCH)) ){
		pFrame = pFrame->pParent;
	}
	if( pFrame && pFrame->pThis && pFrame->pThis != (ph7_class_instance *)pThis
	 && (pFrame->pThis->iFlags & VM_INSTANCE_LAZY_PROXY)
	 && PH7_ClassInstanceLazyTarget(&(*pVm),pFrame->pThis) == (ph7_class_instance *)pThis ){
		return VmHookGuardHeldOne(&(*pVm),(void *)pFrame->pThis,pAttr);
	}
	return FALSE;
}
static int VmHookGuardHeldOne(ph7_vm *pVm,void *pThis,ph7_class_attr *pAttr)
{
	static const sxu32 nPfx = sizeof("__phl_hook_get_")-1;
	const SyString *pName = &pAttr->sName;
	void *pScope = VmHookScope(pAttr);
	ph7_class_attr *pRunAttr;
	ph7_class *pRunClass;
	ph7_vm_func *pFunc;
	VmFrame *pFrame;
	const SyString *pFn;
	if( VmGuardHeldIn(pVm,pThis,pName,pScope,'G') || VmGuardHeldIn(pVm,pThis,pName,pScope,'S') ){
		return TRUE;
	}
	/* php's own test is the RUNNING function: a hook body reached through a door
	 * that is not the engine's dispatch -- ReflectionMethod::invoke(), a closure
	 * from getClosure() -- pushed no guard, and its `$this->x` must still
	 * address the backing store rather than run the hook again. */
	pFrame = pVm->pFrame;
	while( pFrame && pFrame->pParent && (pFrame->iFlags & (VM_FRAME_EXCEPTION|VM_FRAME_CATCH)) ){
		pFrame = pFrame->pParent;
	}
	if( pFrame == 0 || pFrame->pThis != (ph7_class_instance *)pThis || pFrame->pUserData == 0 ){
		return FALSE;
	}
	pFunc = (ph7_vm_func *)pFrame->pUserData;
	pFn = &pFunc->sName;
	if( pFn->nByte != nPfx + pName->nByte
	 || !PH7_ClassMethodIsHook(pFn->zString,pFn->nByte)
	 || SyMemcmp((const void *)&pFn->zString[nPfx],(const void *)pName->zString,pName->nByte) != 0 ){
		return FALSE;
	}
	/* The running hook is one of THIS property's only when it is the same private
	 * property, or both are not private: its class's own declaration says which. */
	pRunClass = (pFunc->iFlags & VM_FUNC_CLASS_METHOD) ? (ph7_class *)pFunc->pUserData : 0;
	pRunAttr = pRunClass ? PH7_ClassExtractAttribute(pRunClass,pName->zString,pName->nByte) : 0;
	return (pRunAttr ? VmHookScope(pRunAttr) : 0) == pScope;
}
/*
 * The class whose method table holds pAttr's hooks. A hook is a method named
 * after its property, so the instance's class finds a subclass's same-named
 * hook first -- right for an overridable property, wrong for a PRIVATE one,
 * which a subclass cannot override: its own `$x` is another property, and
 * the parent's hooks must still run for the parent's. php keys hooks on the
 * property itself; asking the declaring class (the using class, for a trait's)
 * is that rule.
 */
static ph7_class * VmHookMethodClass(ph7_class *pClass,ph7_class_attr *pAttr)
{
	if( pAttr->iProtection == PH7_CLASS_PROT_PRIVATE && pAttr->pDeclClass ){
		return PH7_VmMemberOwnerClass(pAttr->pDeclClass,pClass);
	}
	return pClass;
}
/*
 * Call pAttr's set hook on pThis with pValue under the property's own guard.
 * SXERR_NOTFOUND when the class holds no such hook; otherwise the call's own
 * return code.
 */
static sxi32 VmHookCallSet(ph7_vm *pVm,ph7_class_instance *pThis,ph7_class_attr *pAttr,ph7_value *pValue)
{
	char zHName[384];
	sxu32 nHName;
	ph7_class_method *pSetHook;
	ph7_value sHookRet;
	ph7_value *apHArg[1];
	sxi32 rc;
	nHName = SyBufferFormat(zHName,sizeof(zHName),"__phl_hook_set_%z",&pAttr->sName);
	pSetHook = PH7_ClassExtractMethod(VmHookMethodClass(pThis->pClass,pAttr),zHName,nHName);
	if( pSetHook == 0 ){
		return SXERR_NOTFOUND;
	}
	apHArg[0] = pValue;
	PH7_MemObjInit(pVm,&sHookRet);
	VmGuardPushIn(pVm,(void *)pThis,&pAttr->sName,VmHookScope(pAttr),'S');
	rc = PH7_VmCallClassMethod(&(*pVm),pThis,pSetHook,&sHookRet,1,apHArg);
	VmMagicGuardPop(pVm);
	PH7_MemObjRelease(&sHookRet);
	return rc;
}
/*
 * Dispatch the SET side of a hooked-property write: a plain backing-store write
 * when a BACKED property has no set hook, php's read-only Error when a virtual
 * one has none, the asymmetric set-visibility check (php checks
 * it before the hook runs), then __phl_hook_set_NAME with pValue (a
 * `set => expr` hook stores to its backing slot itself, as php compiles it).
 * Errors park on the boundary rail (the caller's opcode completes benignly; the
 * fetch-point router lands them). Shared by the plain-store consume (OP_STORE),
 * the coalesce-assign consume (OP_NULLC_STORE) and the read-modify-write
 * write-back (VmHookRmwConsume). Does NOT release the caller's reference on
 * pHThis. Returns SXRET_OK.
 */
PH7_PRIVATE sxi32 VmHookSetDispatch(ph7_vm *pVm,ph7_class_instance *pHThis,ph7_class_attr *pHAttr,ph7_value *pValue)
{
	if( (pHAttr->iFlags & (PH7_CLASS_ATTR_HOOK_SET|PH7_CLASS_ATTR_HOOK_VIRTUAL)) == 0 ){
		/* A BACKED property with only a get hook: php has no set hook to call, so
		 * the write lands on the backing store as on a plain property -- the set
		 * visibility, then the declared type (which may coerce pValue in place,
		 * the assignment's own result included). Only a VIRTUAL one refuses. */
		SyHashEntry *pEntry = SyHashGet(&pHThis->hAttr,(const void *)SyStringData(&pHAttr->sName),
			SyStringLength(&pHAttr->sName));
		VmClassAttr *pVmAttr = pEntry ? (VmClassAttr *)pEntry->pUserData : 0;
		if( pVmAttr && pVmAttr->pAttr == pHAttr ){
			ph7_value *pSlot;
			sxi32 rc;
			if( pHAttr->iFlags & (PH7_CLASS_ATTR_PRIVATE_SET|PH7_CLASS_ATTR_PROTECTED_SET) ){
				rc = VmCheckSetVisibility(&(*pVm),pHThis->pClass,pHAttr);
				if( rc != SXRET_OK ){
					VmBoundaryPark(&(*pVm),rc);
					return SXRET_OK;
				}
			}
			rc = VmEnforcePropertyTypeOnStore(&(*pVm),pVmAttr->nIdx,pValue,0);
			if( rc == PH7_ABORT ){
				return PH7_ABORT;
			}
			if( rc != SXRET_OK ){
				VmBoundaryPark(&(*pVm),rc);
				return SXRET_OK;
			}
			pSlot = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pVmAttr->nIdx);
			if( pSlot ){
				PH7_MemObjStore(pValue,pSlot);
			}
			return SXRET_OK;
		}
	}
	if( (pHAttr->iFlags & PH7_CLASS_ATTR_HOOK_SET) == 0 ){
		/* get-only VIRTUAL property: php's read-only Error */
		SyBlob sErrMsg;
		SyBlobInit(&sErrMsg,&pVm->sAllocator);
		SyBlobFormat(&sErrMsg,"Property %z::$%z is read-only",
			&pHThis->pClass->sDisp,&pHAttr->sName);
		VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"Error",sizeof("Error")-1,&sErrMsg));
		return SXRET_OK;
	}
	if( pHAttr->iFlags & (PH7_CLASS_ATTR_PRIVATE_SET|PH7_CLASS_ATTR_PROTECTED_SET) ){
		/* Asymmetric set-visibility is checked BEFORE the hook dispatches (php) */
		sxi32 rcVis = VmCheckSetVisibility(&(*pVm),pHThis->pClass,pHAttr);
		if( rcVis != SXRET_OK ){
			VmBoundaryPark(&(*pVm),rcVis);
			return SXRET_OK;
		}
	}
	(void)VmHookCallSet(&(*pVm),pHThis,pHAttr,pValue);
	return SXRET_OK;
}
/*
 * clone($o, [...])'s write to a property with a SET hook, or a virtual one with
 * none: php runs the hook (or raises the read-only Error) as an assignment would,
 * and a throw stops the remaining updates -- so the answer is RETURNED here rather
 * than parked on the boundary rail. SXERR_NOTFOUND: no hook applies, the caller
 * writes the slot itself.
 */
PH7_PRIVATE sxi32 VmHookSetForCloneWith(ph7_vm *pVm,ph7_class_instance *pThis,ph7_class_attr *pAttr,
	ph7_value *pValue)
{
	if( (pAttr->iFlags & PH7_CLASS_ATTR_HOOK_SET) == 0 ){
		if( pAttr->iFlags & PH7_CLASS_ATTR_HOOK_VIRTUAL ){
			SyBlob sErrMsg;
			SyBlobInit(&sErrMsg,&pVm->sAllocator);
			SyBlobFormat(&sErrMsg,"Property %z::$%z is read-only",
				&pThis->pClass->sDisp,&pAttr->sName);
			return VmThrowBuiltinError(&(*pVm),"Error",sizeof("Error")-1,&sErrMsg);
		}
		return SXERR_NOTFOUND;
	}
	return VmHookCallSet(&(*pVm),pThis,pAttr,pValue);
}
/*
 * Consume the top pending hook-RMW entry if it targets slot nIdx — called from
 * the tail of every read-modify-write opcode (++/--/compound-assign) with the
 * slot it just wrote. A non-matching top (an ordinary variable RMW running
 * inside a nested exec while an outer write-back is pending) is left alone.
 * On match: copy the computed value out of the scratch slot, return the slot
 * to the free pool, and dispatch the set side (VmHookSetDispatch) — unless a
 * throw parked during the modify op, which wins (php: the exception discards
 * the write). Returns SXERR_NOTFOUND when nothing was consumed, PH7_ABORT to
 * propagate the enforcement abort, SXRET_OK otherwise.
 */
/*
 * Hook-aware attribute read for the C-side object walks — foreach over an
 * object, get_object_vars(), json_encode(), var_export(): php dispatches the
 * GET hook on these surfaces, while var_dump / (array) / print_r / serialize
 * read the raw backing store. Fills pOut (an initialized ph7_value the caller
 * owns) with the hook's return value and returns SXRET_OK — or the call's
 * PH7_EXCEPTION/PH7_ABORT when the hook threw (also parked on the boundary
 * rail like any C-boundary callee). Returns SXERR_NOTFOUND when the property
 * has no get hook (or execution is inside one of its own hook bodies): the
 * caller reads the raw slot then.
 */
PH7_PRIVATE sxi32 PH7_VmHookGetAttrValue(ph7_class_instance *pThis,VmClassAttr *pVmAttr,ph7_value *pOut)
{
	ph7_vm *pVm = pThis->pVm;
	char zHName[384];
	sxu32 nHName;
	ph7_class_method *pGetHook;
	sxi32 rc;
	if( (pVmAttr->pAttr->iFlags & PH7_CLASS_ATTR_HOOK_GET) == 0
	 || VmHookGuardHeld(pVm,(void *)pThis,pVmAttr->pAttr)
	 || pVm->nBoundaryRc != 0 ){
		/* The boundary-rc gate keeps a C-side walk (get_object_vars/var_export/
		 * foreach) from running FURTHER hooks after one already threw — php
		 * aborts the whole builtin at the first throw; the walk falls back to
		 * raw values whose output the routed throw then discards. */
		return SXERR_NOTFOUND;
	}
	nHName = SyBufferFormat(zHName,sizeof(zHName),"__phl_hook_get_%z",&pVmAttr->pAttr->sName);
	pGetHook = PH7_ClassExtractMethod(VmHookMethodClass(pThis->pClass,pVmAttr->pAttr),zHName,nHName);
	if( pGetHook == 0 ){
		return SXERR_NOTFOUND;
	}
	VmGuardPushIn(pVm,(void *)pThis,&pVmAttr->pAttr->sName,VmHookScope(pVmAttr->pAttr),'G');
	rc = PH7_VmCallClassMethod(&(*pVm),pThis,pGetHook,pOut,0,0);
	VmMagicGuardPop(pVm);
	return rc;
}
/*
 * The read above through a `&get` hook, for a fetch that writes or binds: *pnRef
 * takes the variable the hook returned (SXU32_HIGH when it had none to give).
 * SXERR_NOTFOUND -- nothing called -- when the property's get hook is no
 * by-reference one, or when the plain getter would not run either.
 */
PH7_PRIVATE sxi32 PH7_VmHookGetAttrRef(ph7_class_instance *pThis,VmClassAttr *pVmAttr,ph7_value *pOut,sxu32 *pnRef)
{
	ph7_vm *pVm = pThis->pVm;
	char zHName[384];
	sxu32 nHName;
	ph7_class_method *pGetHook;
	sxi32 rc;
	*pnRef = SXU32_HIGH;
	if( (pVmAttr->pAttr->iFlags & PH7_CLASS_ATTR_HOOK_GET) == 0
	 || VmHookGuardHeld(pVm,(void *)pThis,pVmAttr->pAttr)
	 || pVm->nBoundaryRc != 0 ){
		return SXERR_NOTFOUND;
	}
	nHName = SyBufferFormat(zHName,sizeof(zHName),"__phl_hook_get_%z",&pVmAttr->pAttr->sName);
	pGetHook = PH7_ClassExtractMethod(VmHookMethodClass(pThis->pClass,pVmAttr->pAttr),zHName,nHName);
	if( pGetHook == 0 || (pGetHook->sFunc.iFlags & VM_FUNC_REF_RETURN) == 0 ){
		return SXERR_NOTFOUND;
	}
	VmGuardPushIn(pVm,(void *)pThis,&pVmAttr->pAttr->sName,VmHookScope(pVmAttr->pAttr),'G');
	pVm->pMethodLastRef = pnRef;
	rc = PH7_VmCallClassMethod(&(*pVm),pThis,pGetHook,pOut,0,0);
	pVm->pMethodLastRef = 0;
	VmMagicGuardPop(pVm);
	return rc;
}
/*
 * Hook-aware attribute WRITE for a C caller that is not an assignment opcode
 * -- ReflectionProperty::setValue(), which php sends through the set hook.
 * No set-visibility check: php writes there from the declaring class's own
 * scope. Returns SXERR_NOTFOUND when the property has no set hook (or
 * execution is inside one of its own hook bodies) and the caller writes the
 * raw slot; otherwise the hook call's own return code.
 */
PH7_PRIVATE sxi32 PH7_VmHookSetAttrValue(ph7_class_instance *pThis,ph7_class_attr *pAttr,ph7_value *pValue)
{
	ph7_vm *pVm = pThis->pVm;
	sxi32 rc;
	if( (pAttr->iFlags & PH7_CLASS_ATTR_HOOK_SET) == 0
	 || VmHookGuardHeld(pVm,(void *)pThis,pAttr) ){
		return SXERR_NOTFOUND;
	}
	/* An internal function makes this call: the value binds weakly whatever the
	 * caller's strict_types, and a refusal names no call site. */
	pVm->bCallbackWeak = 1;
	rc = VmHookCallSet(&(*pVm),pThis,pAttr,pValue);
	pVm->bCallbackWeak = 0; /* clear if the dispatch never reached an OP_CALL */
	return rc;
}
/*
 * Release a hook-RMW SCRATCH slot: drop its contents and return the index to
 * the free pool. Scratch slots come from PH7_ReserveMemObj and are never
 * ref-linked, so this bypasses PH7_VmUnsetMemObj's VmRefObj bookkeeping.
 */
PH7_PRIVATE void VmHookRmwFreeScratch(ph7_vm *pVm,sxu32 nIdx)
{
	ph7_value *pScr = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nIdx);
	if( pScr ){
		PH7_MemObjRelease(pScr);
	}
	VmMemPoolFreeSlot(&pVm->aMemObj,nIdx);
}
/*
 * Drop the top pending write-back entry without dispatching its set side: the
 * arming statement was abandoned by a throw, or a ??= short-circuit jump
 * skipped its assign (php: the throw/skip discards the write). Releases the
 * scratch slot (RMW kind), the name blob (MAGIC kind) and the entry's
 * instance reference.
 */
PH7_PRIVATE void VmHookRmwDropTop(ph7_vm *pVm)
{
	VmHookRmw *pEnt = (VmHookRmw *)SySetPeek(&pVm->aHookRmw);
	if( pEnt == 0 ){
		return;
	}
	if( pEnt->nScratchIdx != SXU32_HIGH ){
		VmHookRmwFreeScratch(&(*pVm),pEnt->nScratchIdx);
	}
	if( pEnt->iKind == VM_HOOK_PEND_RMW_DIM && pEnt->nBackIdx != SXU32_HIGH ){
		/* The DIM kind's nBackIdx is a reserved KEY slot of its own, not a
		 * property's backing store — this entry owns it. */
		VmHookRmwFreeScratch(&(*pVm),pEnt->nBackIdx);
	}
	SyBlobRelease(&pEnt->sName);
	PH7_ClassInstanceUnref(pEnt->pThis);
	(void)SySetPop(&pVm->aHookRmw);
}
PH7_PRIVATE sxi32 VmHookRmwConsume(ph7_vm *pVm,sxu32 nIdx)
{
	VmHookRmw sEnt;
	VmHookRmw *pEnt;
	ph7_value *pScr;
	ph7_value sVal;
	ph7_value sKey;
	sxi32 rc = SXRET_OK;
	pEnt = (VmHookRmw *)SySetPeek(&pVm->aHookRmw);
	if( pEnt == 0 || !VM_HOOK_PEND_IS_RMW(pEnt->iKind) || pEnt->nScratchIdx != nIdx ){
		return SXERR_NOTFOUND;
	}
	sEnt = *pEnt;
	(void)SySetPop(&pVm->aHookRmw);
	/* Copy the computed value out of the scratch slot, then free the slot:
	 * once it is back on the pool's free list the next reserve may hand it to
	 * someone else, so nothing may read the scratch index past this point. The
	 * DIM kind's KEY slot goes the same way, for the same reason. (The pool
	 * itself no longer MOVES -- P1 -- but a freed index is still a freed index.) */
	PH7_MemObjInit(pVm,&sVal);
	pScr = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,sEnt.nScratchIdx);
	if( pScr ){
		PH7_MemObjStore(pScr,&sVal);
	}
	VmHookRmwFreeScratch(&(*pVm),sEnt.nScratchIdx);
	sVal.nIdx = SXU32_HIGH;
	PH7_MemObjInit(pVm,&sKey);
	if( sEnt.iKind == VM_HOOK_PEND_RMW_DIM && sEnt.nBackIdx != SXU32_HIGH ){
		ph7_value *pKeySlot = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,sEnt.nBackIdx);
		if( pKeySlot ){
			PH7_MemObjStore(pKeySlot,&sKey);
		}
		VmHookRmwFreeScratch(&(*pVm),sEnt.nBackIdx);
		sKey.nIdx = SXU32_HIGH;
	}
	if( pVm->nBoundaryRc == 0 ){
		if( sEnt.iKind == VM_HOOK_PEND_RMW_MAGIC ){
			/* Overloaded property: the write side is __set($name, $computed) —
			 * php's second half of `$o->n++` on a class with both accessors. With
			 * __get alone it is the ordinary write, which makes the property. */
			SyString sPropName;
			SyStringInitFromBuf(&sPropName,SyBlobData(&sEnt.sName),SyBlobLength(&sEnt.sName));
			if( PH7_ClassExtractMethod(sEnt.pThis->pClass,"__set",sizeof("__set")-1) == 0
			 && !PH7_ClassNativePropOwns(sEnt.pThis,&sPropName) ){
				SyHashEntry *pHas = SyHashGet(&sEnt.pThis->hAttr,(const void *)sPropName.zString,sPropName.nByte);
				ph7_value *pDst = 0;
				if( pHas ){
					pDst = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,((VmClassAttr *)pHas->pUserData)->nIdx);
				}else if( (sEnt.pThis->pClass->iFlags & PH7_CLASS_READONLY)
				 || !VmClassAllowsDynamicProps(&(*pVm),sEnt.pThis->pClass) ){
					/* the write would make a dynamic property, which php only
					 * deprecates and PHL refuses (the scope policy) -- AFTER __get
					 * has answered, as php's own write comes after its read.
					 * Parked: this runs at an op's tail, not a throw boundary. */
					SyBlob sMsg;
					SyBlobInit(&sMsg,&pVm->sAllocator);
					SyBlobFormat(&sMsg,"Cannot create dynamic property %z::$%z",
						&sEnt.pThis->pClass->sDisp,&sPropName);
					VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"Error",sizeof("Error")-1,&sMsg));
				}else{
					pDst = PH7_VmCreateDynamicAttr(&(*pVm),sEnt.pThis,sPropName.zString,sPropName.nByte,0);
				}
				if( pDst ){
					PH7_MemObjStore(&sVal,pDst);
				}
			}else{
				VmMagicSetDispatch(&(*pVm),sEnt.pThis,&sPropName,&sVal);
			}
		}else if( sEnt.iKind == VM_HOOK_PEND_RMW_DIM ){
			/* ArrayAccess element: php's ASSIGN_DIM_OP writes the computed value
			 * back through offsetSet($key, $value). */
			ph7_class_method *pSet = PH7_ClassExtractMethod(sEnt.pThis->pClass,
				"offsetSet",sizeof("offsetSet")-1);
			if( pSet ){
				ph7_value *apArg[2];
				apArg[0] = &sKey;
				apArg[1] = &sVal;
				PH7_VmCallDimAccessor(&(*pVm),sEnt.pThis,pSet,0,2,apArg);
			}else{
				/* A container that answers a READ and no ArrayAccess: its own
				 * dimension handler gets the computed value first -- php's
				 * SimpleXMLElement stores it, which is what makes `$x['a'] .= 'x'`
				 * work there. A handler that stores nothing (DOMNodeList, PDORow)
				 * leaves the write, and php's read-then-write pair then ends in the
				 * plain store's Error, so `$list[9] .= 'x'` says what
				 * `$list[9] = 'x'` says. Parked: this runs at an arithmetic op's
				 * tail, not at a throw boundary. */
				PH7_NativeDimCtx sDim;
				if( PH7_ClassNativeDimStore(sEnt.pThis,PH7_NATIVE_DIM_WRITE,
					&sKey,&sVal,&sDim) ){
					if( sDim.zThrowClass ){
						VmBoundaryPark(&(*pVm),VmThrowFromVm(&(*pVm),sDim.zThrowClass,
							sDim.zThrowMsg,(sxu32)SyStrlen(sDim.zThrowMsg)));
					}
				}else{
					char zMsg[256];
					sxu32 nMsg = PH7_ClassNativeDimRefusal(sEnt.pThis,PH7_NATIVE_DIM_WRITE,
						zMsg,sizeof(zMsg));
					VmBoundaryPark(&(*pVm),VmThrowFromVm(&(*pVm),"Error",zMsg,nMsg));
				}
			}
		}else{
			rc = VmHookSetDispatch(&(*pVm),sEnt.pThis,sEnt.pAttr,&sVal);
		}
	}
	SyBlobRelease(&sEnt.sName);
	PH7_MemObjRelease(&sKey);
	PH7_MemObjRelease(&sVal);
	PH7_ClassInstanceUnref(sEnt.pThis);
	return rc;
}
/*
 * Dispatch __set($name, $value) on pSetThis — the shared consume for a pending
 * magic-set: OP_STORE's plain-store transient and OP_NULLC_STORE's coalesce
 * entry both funnel here. The guard makes a same-name write inside __set fall
 * through to creation, like php. Does NOT release the caller's reference.
 */
PH7_PRIVATE void VmMagicSetDispatch(ph7_vm *pVm,ph7_class_instance *pSetThis,const SyString *pName,ph7_value *pValue)
{
	ph7_class_method *pSetMeth;
	if( PH7_ClassNativePropOwns(pSetThis,pName) ){
		/* php's write_property handler for a name the class's own table carries:
		 * it answers BEFORE the standard path, so a subclass's `__set` never sees
		 * a DOM property and the handler's refusal is the one a program catches.
		 * Every overloaded write funnels through here -- the plain store, the
		 * compound assign's write-back, the `??=` and Reflection -- so this is the
		 * one door the handler needs. The refusal is PARKED: this runs at an
		 * opcode's tail rather than at a throw boundary. */
		PH7_NativePropCtx sNat;
		if( PH7_ClassNativePropAsk(pSetThis,&sNat,PH7_NATIVE_PROP_STORE,pName,pValue)
		 && sNat.zThrowClass ){
			VmBoundaryPark(&(*pVm),VmThrowFixedErrorCode(&(*pVm),sNat.zThrowClass,
				sNat.iThrowCode,sNat.zThrowMsg));
		}
		return;
	}
	pSetMeth = PH7_ClassExtractMethod(pSetThis->pClass,"__set",sizeof("__set")-1);
	if( pSetMeth ){
		ph7_value sNameVal;
		ph7_value *apSetArg[2];
		PH7_MemObjInitFromString(pVm,&sNameVal,pName);
		sNameVal.nIdx = SXU32_HIGH;
		apSetArg[0] = &sNameVal;
		apSetArg[1] = pValue;
		VmMagicGuardPush(pVm,(void *)pSetThis,pName,'s');
		PH7_VmCallMagicMethod(&(*pVm),pSetThis,pSetMeth,0,2,apSetArg);
		VmMagicGuardPop(pVm);
		PH7_MemObjRelease(&sNameVal);
	}
}
/*
 * Abandon an ITERATOR-mode foreach step: release the aggregate owner (if this
 * was an IteratorAggregate foreach), free the step, pop it off the info's
 * step stack and drop the step's retain on the iterator instance. The single
 * home for this teardown — it runs on iterator exhaustion AND on every
 * iterator-protocol throw path (next/valid/current/key); a per-site copy that
 * drifts produces a leak or pool-masked use-after-free on exactly one throw
 * path (the SyHash-layout incident class).
 */
/*
 * Remove pStep's pointer from the per-statement aStep set. The step being torn
 * down is not necessarily the last one pushed — two generator/fiber instances
 * of the same foreach suspend and finish out of LIFO order — so find it by
 * pointer. Removal is ORDER-PRESERVING (shift the tail down): OP_FOREACH_STEP's
 * top-down scan relies on the running activation's step (always the most-recent
 * push for its statement) sitting ABOVE any leaked older step that may share a
 * recycled frame address. A swap-with-last would move a newer step below such a
 * leaked step and let the scan match the stale one. A no-op if the step was
 * never linked (INIT error path).
 */
PH7_PRIVATE void VmForeachStepUnlink(ph7_foreach_info *pInfo,ph7_foreach_step *pStep)
{
	ph7_foreach_step **apStep = (ph7_foreach_step **)SySetBasePtr(&pInfo->aStep);
	sxu32 n = SySetUsed(&pInfo->aStep);
	sxu32 i;
	/* Drop the owning activation's claim on it first: the frame list is what
	 * guarantees a step cannot outlive the frame that made it, so it has to be
	 * left in step with aStep by the same door. A step that never made it onto
	 * aStep never made it onto the frame list either (INIT links both together,
	 * after the SySetPut), so the walk below simply finds nothing. */
	if( pStep->pFrame ){
		ph7_foreach_step **ppLink = &pStep->pFrame->pForeachSteps;
		while( *ppLink ){
			if( *ppLink == pStep ){
				*ppLink = pStep->pNextFrameStep;
				break;
			}
			ppLink = &(*ppLink)->pNextFrameStep;
		}
		pStep->pNextFrameStep = 0;
	}
	for( i = 0 ; i < n ; ++i ){
		if( apStep[i] == pStep ){
			for( ; i + 1 < n ; ++i ){
				apStep[i] = apStep[i + 1];
			}
			(void)SySetPop(&pInfo->aStep);
			return;
		}
	}
}
/*
 * End every foreach walk this activation still owns, because the activation is
 * about to die.
 *
 * A loop left through `break`, `return`, `goto` or an exception never reaches the
 * "no more entries" arm that frees its step. OP_FOREACH_INIT reclaims such a
 * leftover, but only one whose owning frame is the frame running INIT -- so a step
 * belonging to an activation that had already returned stayed on the per-STATEMENT
 * aStep for the life of the VM, holding ~140 bytes and a retain of the subject, and
 * INIT's reclaim scan walked past all of them on every single iteration of every
 * enclosing loop. That is quadratic in the number of broken loops a program runs:
 * phpcs over one 318-line file reached 3600 dead steps and spent 60% of its time in
 * that scan.
 *
 * The frame that made a step is the one that can always end it. Called from both
 * VmFrame free sites (VmLeaveFrame and VmFreeDetachedFrame), after the frame has
 * left the active chain and before its locals are torn down -- the same point, and
 * the same order, the loop's own last iteration would have released it at.
 */
PH7_PRIVATE void VmReleaseFrameForeachSteps(ph7_vm *pVm, VmFrame *pFrame)
{
	VmReleaseFrameForeachStepsTo(&(*pVm),pFrame,0);
}
/*
 * The same, for the walks a unit opened on a frame it SHARES: an included file's, an
 * eval()'d chunk's or the main script's top level. php frees a loop's iterator where
 * `return` (or exit) leaves the unit, so a walk over a temporary object destructs it
 * there; the frame lives on, so only the steps above pKeep -- the head the frame had
 * when the unit started -- are the unit's to end.
 */
PH7_PRIVATE void VmReleaseFrameForeachStepsTo(ph7_vm *pVm, VmFrame *pFrame, ph7_foreach_step *pKeep)
{
	if( pFrame == 0 ){
		return;
	}
	while( pFrame->pForeachSteps && pFrame->pForeachSteps != pKeep ){
		ph7_foreach_step *pStep = pFrame->pForeachSteps;
		/* Detach BEFORE releasing rather than letting the release do it. The release
		 * runs teardown that can re-enter the VM (an instance losing its last retain
		 * runs __destruct), and a head that is still linked when that happens is a
		 * step whose frame is dying being handed back out. It also makes the loop
		 * unconditionally terminate: nothing here depends on the release finding this
		 * step to unlink, which VmForeachStepUnlink then simply doesn't. */
		pFrame->pForeachSteps = pStep->pNextFrameStep;
		pStep->pNextFrameStep = 0;
		if( pStep->pInfo == 0 ){
			/* Never linked to a statement, so nothing else can free it. */
			SyMemBackendPoolFree(&pVm->sAllocator,pStep);
			continue;
		}
		VmForeachStepRelease(&(*pVm),pStep->pInfo,pStep);
	}
}
/*
 * The uncaught-exception unwind's share of the above: only a foreach whose subject is a
 * SUSPENDED generator is ended early (php frees the loop's iterator as the frame unwinds,
 * running the generator's pending finally before the report). Every other walk -- one the
 * throw may have come from the middle of, a generator it is running -- is left for the
 * frame's own teardown.
 */
PH7_PRIVATE void VmReleaseFrameSuspendedGenSteps(ph7_vm *pVm, VmFrame *pFrame)
{
	ph7_foreach_step **ppStep;
	if( pFrame == 0 || pVm->pGeneratorClass == 0 ){
		return;
	}
	ppStep = &pFrame->pForeachSteps;
	while( *ppStep ){
		ph7_foreach_step *pStep = *ppStep;
		if( (pStep->iFlags & (PH7_4EACH_STEP_OBJECT|PH7_4EACH_STEP_ITERATOR)) && pStep->xIter.pThis
		 && pStep->xIter.pThis->pClass == pVm->pGeneratorClass ){
			ph7_value sGen;
			ph7_generator *pGen;
			SyZero(&sGen,sizeof(sGen));
			sGen.iFlags = MEMOBJ_OBJ;
			sGen.x.pOther = pStep->xIter.pThis;
			pGen = VmGeneratorExtractCtx(&(*pVm),&sGen);
			if( pGen && pGen->pCtx && pGen->pCtx->iState == PH7_CTX_STATE_SUSPENDED ){
				*ppStep = pStep->pNextFrameStep;
				pStep->pNextFrameStep = 0;
				if( pStep->pInfo == 0 ){
					SyMemBackendPoolFree(&pVm->sAllocator,pStep);
				}else{
					VmForeachStepRelease(&(*pVm),pStep->pInfo,pStep);
				}
				/* (the release may have run user code: walk again from the head) */
				ppStep = &pFrame->pForeachSteps;
				continue;
			}
		}
		ppStep = &pStep->pNextFrameStep;
	}
}
PH7_PRIVATE void VmForeachStepAbandon(ph7_vm *pVm,ph7_foreach_info *pInfo,ph7_foreach_step *pStep,ph7_class_instance *pThis)
{
	if( pStep->pOwner ){
		PH7_ClassInstanceUnref(pStep->pOwner);
	}
	if( pStep->iFlags & PH7_4EACH_STEP_LETGO ){
		pThis = 0;   /* already let go before the catch ran */
	}
	VmForeachStepUnlink(pInfo,pStep);
	SyMemBackendPoolFree(&pVm->sAllocator,pStep);
	if( pThis ){
		PH7_ClassInstanceUnref(pThis);
	}
}
/*
 * Release ONE foreach step of any kind — the single door OP_FOREACH_INIT uses to
 * reclaim a step its loop never exhausted.
 *
 * A `foreach` that leaves through `break`, `return`, `goto` or an exception never
 * reaches the "no more entries" arm, so its step stayed on pInfo->aStep forever
 * (~140 bytes and one retain of the subject per execution: 200k broken loops leaked
 * 28 MB). Worse for an OBJECT loop, whose cursor is REGISTERED on the instance —
 * every abandoned walk left an entry that each later property add/remove had to
 * walk past. A step for THIS pInfo whose owning frame is the running one cannot be
 * mid-loop when INIT runs again (the frame executes one instruction at a time), so
 * INIT reclaims it before pushing its own.
 */
PH7_PRIVATE void VmForeachStepRelease(ph7_vm *pVm,ph7_foreach_info *pInfo,ph7_foreach_step *pStep)
{
	ph7_class_instance *pThis;
	if( pStep->iFlags & PH7_4EACH_STEP_HASHMAP ){
		VmForeachHashmapStepRelease(&(*pVm),pInfo,pStep,TRUE);
		return;
	}
	/* Object-shaped step (plain attribute walk or the Iterator protocol): both
	 * retain xIter.pThis, and only the plain one holds a registered cursor. */
	pThis = ((pStep->iFlags & (PH7_4EACH_STEP_OBJECT|PH7_4EACH_STEP_ITERATOR))
	         && !(pStep->iFlags & PH7_4EACH_STEP_LETGO))
		? pStep->xIter.pThis : 0;
	if( pStep->iFlags & PH7_4EACH_STEP_OBJECT ){
		PH7_ClassInstanceIterClose(pStep->xIter.pThis,&pStep->sAttrIter);
	}
	if( pStep->pOwner ){
		PH7_ClassInstanceUnref(pStep->pOwner);
	}
	VmForeachStepUnlink(pInfo,pStep);
	SyMemBackendPoolFree(&pVm->sAllocator,pStep);
	if( pThis ){
		PH7_ClassInstanceUnref(pThis);
	}
}
/*
 * Tear down a HASHMAP-mode foreach step: unhook its private cursor from the
 * map's active-step registry, free the step, optionally pop it off the info's
 * step stack, then drop the step's map reference. The single home for this
 * teardown (the hashmap twin of VmForeachStepAbandon above) — the ordering is
 * load-bearing: a step freed while still registered is walked by the next
 * PH7_HashmapUnlinkNode as a recycled pool slot (the SyHash-layout incident
 * class), and the unregister must precede the unref in case the step held the
 * map's last reference.
 */
PH7_PRIVATE void VmForeachHashmapStepRelease(ph7_vm *pVm,ph7_foreach_info *pInfo,ph7_foreach_step *pStep,int bPop)
{
	ph7_hashmap *pMap = pStep->xIter.pMap;
	PH7_HashmapUnregisterForeachStep(pMap,pStep);
	if( bPop ){
		/* Remove by pointer, not position: an out-of-LIFO-order generator/fiber
		 * teardown may leave this step below newer ones on the shared aStep. */
		VmForeachStepUnlink(pInfo,pStep);
	}
	SyMemBackendPoolFree(&pVm->sAllocator,pStep);
	PH7_HashmapUnref(pMap);
}
/* VmExecState / VmCallRecord / VmCallFrame / VmParkedSegment structs moved to ph7int.h */
/*
 * Execute as much of a local PH7 bytecode program as we can then return.
 * This function is a wrapper around [VmByteCodeExec()].
 * See block-comment on that function for additional information.
 */
PH7_PRIVATE sxi32 VmLocalExec(ph7_vm *pVm,SySet *pByteCode,ph7_value *pResult,int bReturnPropagates)
{
	ph7_value *pStack;
	sxu32 nCap;
	sxi32 rc;
	/* Allocate a new operand stack */
	pStack = VmNewOperandStack(&(*pVm),SySetUsed(pByteCode));
	if( pStack == 0 ){
		return SXERR_MEM;
	}
	nCap = SySetUsed(pByteCode) + VM_STACK_GUARD; /* what VmNewOperandStack handed out */
	/* Execute the program. A base-level OP_SPREAD may realloc pStack (updating it +
	 * nCap through the owner slots) — free whatever pStack ends up pointing at. */
	rc = VmByteCodeExec(&(*pVm),(VmInstr *)SySetBasePtr(pByteCode),pStack,-1,&(*pResult),0,FALSE,0,0,bReturnPropagates,0,&pStack,&nCap,nCap);
	/* Free the operand stack */
	SyMemBackendFree(&pVm->sAllocator,pStack);
	/* Execution result */
	return rc;
}
/*
 * Did the mini-program VmLocalExec just ran end in a THROW that its HOST
 * statement must honour?
 *
 * A mini-program (a match arm or condition, a switch case expression, a
 * property default) is compiled into its own bytecode container but shares the
 * caller's VM frame, so an enclosing try/catch is found and its catch body runs
 * IN PLACE at the throw site — and then VmByteCodeExec unwinds out of the nested
 * exec with PH7_EXCEPTION, having recorded where the catching body should resume
 * (pResumeFrame / pInlineInstr). A host site that ignores that status carries on
 * as if the arm had produced a value: php ABANDONS the whole statement, PHL ran
 * the rest of it (`match` picked its default arm AFTER the catch, `switch` fell
 * through to its default case). The status is what PH7_THROW_ROUTE_MIDEXPR
 * consumes; this predicate is its guard, named once so the host sites cannot
 * drift apart.
 *
 * The two recorded-resume fields are compared against a SNAPSHOT taken before
 * the nested exec, not against 0 — the same rule PH7_VmClassLookupRaised follows
 * for an autoloader's throw. Testing them for non-zero would misread a record
 * this opcode did not create as its own throw.
 *
 * PH7_ABORT is deliberately NOT folded in — it is not a throw and its host must
 * exit the loop, not route to a landing pad, so each caller screens it first.
 */
/*
 * Is this an AUTO-GLOBAL ($GLOBALS, $_SERVER, $_GET, ...)?
 *
 * php's auto-globals are visible in every scope without importing them, and it
 * REFUSES to let one be captured: `use ($GLOBALS)` is the compile fatal
 * `Cannot use auto-global as lexical variable`, and an arrow function does not
 * auto-capture one either. That is not cosmetic. A capture resolves the name
 * through VmExtractMemObj, which consults hSuper FIRST, so installing the
 * captured value writes over the superglobal's own slot: calling
 * `fn() => $GLOBALS['a']` replaced the live symbol-table view with the by-value
 * SNAPSHOT taken when the closure was created, and every later global became
 * invisible to every reader in the program. extract() already screens for the
 * same reason (VmExtractIsProtected), but through hSuper, which cannot be used
 * here — hSuper is filled by PH7_VmMakeReady, which runs AFTER compilation.
 *
 * Hence the static list. It is php's nine, and it
 * deliberately does NOT include `argv`: PHL installs $argv as a superglobal for
 * convenience, but php's is an ordinary global and `use ($argv)` /
 * `fn() => $argv` are legal there, so screening it would reject valid php.
 */
PH7_PRIVATE int PH7_VmIsAutoGlobal(const char *zName,sxu32 nByte)
{
	static const char *const azAuto[] = {
		"GLOBALS", "_SERVER", "_GET", "_POST", "_FILES",
		"_COOKIE", "_SESSION", "_REQUEST", "_ENV"
	};
	sxu32 n;
	for( n = 0 ; n < SX_ARRAYSIZE(azAuto) ; ++n ){
		sxu32 nLen = (sxu32)SyStrlen(azAuto[n]);
		if( nLen == nByte && SyMemcmp(azAuto[n],zName,nByte) == 0 ){
			return 1;
		}
	}
	return 0;
}
PH7_PRIVATE int VmLocalExecThrew(ph7_vm *pVm,sxi32 rc,const void *pResumeBefore,const void *pInlineBefore)
{
	return rc == PH7_EXCEPTION
		|| (const void *)pVm->pResumeFrame != pResumeBefore
		|| (const void *)pVm->pInlineInstr != pInlineBefore;
}
/*
 * Evaluate an attribute-argument bytecode with the attribute's DECLARING class
 * installed as the const-eval scope, so `self::`/`parent::`/`self::CONST` inside
 * the argument resolve against that class (like php) rather than the reflection
 * machinery's scope. pDeclCls == 0 (a free function or global constant) leaves
 * the ambient scope untouched. Mirrors the property/const-initializer path.
 */
PH7_PRIVATE sxi32 PH7_VmExecAttrArg(ph7_vm *pVm,SySet *pByteCode,ph7_class *pDeclCls,ph7_value *pResult)
{
	ph7_class *pSaveCtx = pVm->pConstEvalClass;
	void *pSaveFrame = pVm->pConstEvalFrame;
	sxi32 rc;
	if( pDeclCls ){
		pVm->pConstEvalClass = pDeclCls;
		pVm->pConstEvalFrame = (void *)VmSkipExceptionFrames(pVm->pFrame);
	}
	rc = VmLocalExec(&(*pVm),pByteCode,pResult,FALSE);
	pVm->pConstEvalClass = pSaveCtx;
	pVm->pConstEvalFrame = pSaveFrame;
	return rc;
}
/*
 * Flush every still-open output buffer at the end of execution. php implicitly
 * ends+flushes all ob_start() levels on shutdown (normal end, exit()/die(), or
 * fatal); PHL used to DISCARD them, so a script that never called ob_end_flush()
 * — e.g. PHPUnit, which buffers its result summary and then exit()s with a
 * non-zero status — lost that output entirely.
 *
 * PH7_VmObFlushAll() does it the way php does: one FINAL operation per buffer,
 * innermost first, so each handler's answer is what the buffer under it is
 * handed.
 */
static void VmFlushOutputBuffers(ph7_vm *pVm)
{
	PH7_VmObFlushAll(&(*pVm));
}
/*
 * After a fatal error (PH7_VmFatalHalt), flag every object still alive as destructed and
 * stand the fatal down: php marked them all before it bailed out, and an object the
 * shutdown phase makes from here on destructs as usual. Run at the start of each
 * shutdown stage, since a shutdown callback can raise a fatal of its own. Reaches the
 * objects the way the shutdown destructor pass does, through the value pool.
 */
static void VmFatalMarkDestructed(ph7_vm *pVm)
{
	sxu32 n;
	if( !pVm->bFatalBailout ){
		return;
	}
	for( n = 0 ; n < pVm->aMemObj.nUsed ; ++n ){
		ph7_value *pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,n);
		if( pObj && (pObj->iFlags & MEMOBJ_OBJ) && pObj->x.pOther ){
			((ph7_class_instance *)pObj->x.pOther)->iFlags |= CLASS_INSTANCE_DTOR_CALLED;
		}
	}
	pVm->bFatalBailout = 0;
}
/*
 * Shutdown callbacks are kept in a stack and are registered using one
 * or more calls to [register_shutdown_function()].
 * These callbacks are invoked by the virtual machine when the program
 * execution ends.
 * Refer to the implementation of [register_shutdown_function()] for
 * additional information.
 */
/*
 * Release one queued shutdown callback: the callback, its scope binding, and the
 * block its arguments live in.
 */
PH7_PRIVATE void PH7_VmShutdownCBRelease(ph7_vm *pVm,VmShutdownCB *pCB)
{
	int i;
	PH7_MemObjRelease(&pCB->sCallback);
	PH7_MemObjRelease(&pCB->sInvoke);
	if( pCB->aArg ){
		for( i = 0 ; i < pCB->nArg ; ++i ){
			PH7_MemObjRelease(&pCB->aArg[i]);
		}
		SyMemBackendFree(&pVm->sAllocator,pCB->aArg);
		pCB->aArg = 0;
	}
	pCB->nArg = 0;
}
static void VmInvokeShutdownCallbacks(ph7_vm *pVm)
{
	VmShutdownCB *pEntry;
	sxu32 n;
	sxi32 rc = SXRET_OK;
	int i;
	VmFatalMarkDestructed(&(*pVm));
	/* A halt that led us here is consumed; a fresh one set by a callback
	 * (i.e. exit() inside a shutdown function) skips the remaining
	 * callbacks, mirroring PHP.
	 */
	pVm->bHaltRequested = 0;
	/* The count is read again on every round: a callback that registers another
	 * appends it, and php runs it after the ones already queued. */
	for( n = 0 ; n < SySetUsed(&pVm->aShutdown) ; ++n ){
		pEntry = (VmShutdownCB *)SySetAt(&pVm->aShutdown,n);
		if( pEntry ){
			ph7_value **apArg = 0;
			int nArg = pEntry->nArg;
			/* Prepare callback arguments if any */
			if( nArg > 0 ){
				apArg = (ph7_value **)SyMemBackendAlloc(&pVm->sAllocator,(sxu32)nArg * sizeof(ph7_value *));
				if( apArg == 0 ){
					nArg = 0;
				}
				for( i = 0 ; i < nArg ; i++ ){
					apArg[i] = &pEntry->aArg[i];
				}
			}
			/* Invoke the callback -- with no PHP frame under it */
			pVm->bNoActiveFile = 1;
			rc = PH7_VmCallUserFunction(&(*pVm),
				(pEntry->sInvoke.iFlags & MEMOBJ_OBJ) ? &pEntry->sInvoke : &pEntry->sCallback,
				nArg,apArg,0);
			pVm->bNoActiveFile = 0;
			if( apArg ){
				SyMemBackendFree(&pVm->sAllocator,apArg);
			}
			/*
			 * TICKET 1433-56: Try re-access the same entry since the invoked
			 * callback may call [register_shutdown_function()] in it's body.
			 */
			pEntry = (VmShutdownCB *)SySetAt(&pVm->aShutdown,n);
			if( pEntry ){
				/* Through the entry just fetched again: the registration that grew
				 * the set may have moved it. */
				PH7_VmShutdownCBRelease(&(*pVm),pEntry);
			}
			if( pVm->bHaltRequested || rc == SXERR_ABORT ){
				/* exit() inside the callback, or a throwable it never caught: php
				 * abandons the remaining callbacks either way (the bailout leaves
				 * php_call_shutdown_functions), and goes on to the destructors. */
				break;
			}
		}
	}
	SySetReset(&pVm->aShutdown);
}
/*
 * One name of the global symbol table, snapshotted for the shutdown pass below.
 * Held as an offset into a private blob rather than a pointer: a destructor is
 * arbitrary PHP and may unset any global, which frees the key the table owns.
 */
typedef struct VmShutdownName VmShutdownName;
struct VmShutdownName
{
	sxu32 nOfft;  /* Offset of the name in the caller's snapshot blob */
	sxu32 nByte;  /* Its length */
};
/*
 * TRUE when this slot is held by exactly ONE name and nothing else -- the state php
 * spells `Z_TYPE_P(zv) == IS_OBJECT` with a refcount of 1 on a symbol-table entry.
 *
 * php's symbol-table pass tests the ZVAL, and a name written with `&` is not an object
 * zval at all: `$g = new T; $r = &$g;` makes both entries IS_REFERENCE, which the test
 * rejects outright and leaves to the object-store pass. This engine has no separate
 * reference cell -- the two names simply share one slot -- so the equivalent question
 * is how many names the slot's reference record still lists, plus whether anything the
 * record cannot name pins it (a `use (&$x)` capture, a static, a reference-bound
 * property), which php would also be carrying as a reference.
 *
 * The $GLOBALS entry for the name is not a holder for this purpose: it is how this
 * engine spells the symbol table, not a second reference to the value.
 */
static int VmSlotHeldByOneName(ph7_vm *pVm,sxu32 nIdx)
{
	if( PH7_VmSlotSelfPinned(&(*pVm),nIdx) || PH7_VmSlotWasShared(&(*pVm),nIdx) ){
		/* A name that was ever a reference (`global $g` in a function, `$r = &$g`)
		 * stays one in php after the other holder goes: the walk sees IS_REFERENCE,
		 * not IS_OBJECT, and leaves it to the object-store pass. */
		return 0;
	}
	return PH7_VmSlotEntryCount(&(*pVm),nIdx) == 1;
}
/*
 * php's shutdown destructor phase, first half: the GLOBAL SYMBOL TABLE.
 *
 * `shutdown_destructors()` walks the symbol table in REVERSE and drops every entry
 * holding an object nothing else refers to, repeating the walk while the table keeps
 * shrinking. That reverse walk is observable -- `$a = new T; $b = new T;` destructs
 * $b before $a -- and it is the half that actually FREES its objects, which is why a
 * destructor here sees the rest of the program's globals still standing.
 *
 * `iRef == 1` plus VmSlotHeldByOneName is this engine's spelling of php's
 * `Z_TYPE_P(zv) == IS_OBJECT && Z_REFCOUNT_P(zv) == 1`: exactly one memory object holds
 * the instance and exactly one name holds that, so dropping the name ends it. Everything
 * else -- an object two names share, one an array or a property also holds, one a name
 * written with `&` reaches -- is left to the second half.
 */
static void VmShutdownGlobalPass(ph7_vm *pVm)
{
	VmFrame *pFrame;
	for( pFrame = pVm->pFrame ; pFrame && pFrame->pParent ; pFrame = pFrame->pParent ){}
	if( pFrame == 0 ){
		return;
	}
	for(;;){
		ph7_hashmap_node *pNode;
		VmShutdownName *aName;
		SyBlob sNames;
		SySet aEntry;
		sxu32 n;
		int bDropped = 0;
		if( pVm->pGlobal == 0 || pVm->pGlobal->nEntry < 1 ){
			return;
		}
		/* Snapshot the names, last-declared first. The map's insertion list runs
		 * pFirst -> pPrev -> ... -> pLast, so walking it BACKWARDS is pLast and the
		 * pNext chain (the two link names read the other way round here). */
		SyBlobInit(&sNames,&pVm->sAllocator);
		SySetInit(&aEntry,&pVm->sAllocator,sizeof(VmShutdownName));
		for( pNode = PH7_HashmapLast(pVm->pGlobal) ; pNode ; pNode = pNode->pNext ){
			VmShutdownName sName;
			if( pNode->iType != HASHMAP_BLOB_NODE || SyBlobLength(&pNode->xKey.sKey) < 1 ){
				continue;
			}
			sName.nOfft = SyBlobLength(&sNames);
			sName.nByte = SyBlobLength(&pNode->xKey.sKey);
			if( SyBlobAppend(&sNames,SyBlobData(&pNode->xKey.sKey),sName.nByte) != SXRET_OK
			 || SySetPut(&aEntry,(const void *)&sName) != SXRET_OK ){
				/* Out of memory: go on with the names already gathered. */
				break;
			}
		}
		aName = (VmShutdownName *)SySetBasePtr(&aEntry);
		for( n = 0 ; n < SySetUsed(&aEntry) ; ++n ){
			const char *zName = (const char *)SyBlobData(&sNames) + aName[n].nOfft;
			ph7_class_instance *pThis;
			SyHashEntry *pHash;
			ph7_value *pObj;
			pHash = SyHashGet(&pFrame->hVar,(const void *)zName,aName[n].nByte);
			if( pHash == 0 ){
				continue;  /* An earlier destructor already dropped this one */
			}
			pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,(sxu32)SX_PTR_TO_INT(pHash->pUserData));
			if( pObj == 0 || (pObj->iFlags & MEMOBJ_OBJ) == 0 ){
				continue;
			}
			pThis = (ph7_class_instance *)pObj->x.pOther;
			if( pThis->iRef != 1
			 || !VmSlotHeldByOneName(&(*pVm),(sxu32)SX_PTR_TO_INT(pHash->pUserData)) ){
				continue;
			}
			VmUnsetVarByNameEx(&(*pVm),pFrame,zName,aName[n].nByte,FALSE);
			bDropped = 1;
			if( pVm->bHaltRequested || pVm->bShutdownAborted ){
				break;
			}
		}
		SySetRelease(&aEntry);
		SyBlobRelease(&sNames);
		if( !bDropped || pVm->bHaltRequested || pVm->bShutdownAborted ){
			return;
		}
	}
}
/*
 * Order the collected instances by their object handle -- php's object store is
 * walked front to back, and a handle is handed out in creation order, so this is
 * "oldest object first". Shell sort: no allocation, no recursion, and the array is
 * the objects a finished program left alive.
 */
static void VmSortByObjId(ph7_class_instance **apObj,sxu32 nUsed)
{
	static const sxu32 aGap[] = { 701, 301, 132, 57, 23, 10, 4, 1 };
	sxu32 g;
	for( g = 0 ; g < SX_ARRAYSIZE(aGap) ; ++g ){
		sxu32 nGap = aGap[g], i;
		for( i = nGap ; i < nUsed ; ++i ){
			ph7_class_instance *pCur = apObj[i];
			sxu32 j = i;
			while( j >= nGap && apObj[j-nGap]->nObjId > pCur->nObjId ){
				apObj[j] = apObj[j-nGap];
				j -= nGap;
			}
			apObj[j] = pCur;
		}
	}
}
/*
 * php's shutdown destructor phase, second half: the OBJECT STORE.
 *
 * `zend_objects_store_call_destructors()` reaches every object still alive after the
 * symbol-table pass -- one a class static, a function static, an array or another
 * object holds, and one that is only part of a cycle -- and calls its destructor in
 * CREATION order without freeing it. The free comes later, from the teardown proper,
 * which is why the destructor is flagged as already run (CLASS_INSTANCE_DTOR_CALLED).
 *
 * Every object is reachable from the memory-object pool, so that pool is the store.
 * A destructor may create objects of its own (php destructs those too), so the sweep
 * repeats until a round finds nothing new.
 */
static void VmShutdownObjectPass(ph7_vm *pVm)
{
	while( !pVm->bHaltRequested && !pVm->bShutdownAborted ){
		ph7_class_instance **apObj;
		SySet aObj;
		sxu32 n,nUsed;
		SySetInit(&aObj,&pVm->sAllocator,sizeof(ph7_class_instance *));
		for( n = 0 ; n < pVm->aMemObj.nUsed ; ++n ){
			ph7_value *pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,n);
			if( pObj && (pObj->iFlags & MEMOBJ_OBJ) && pObj->x.pOther ){
				ph7_class_instance *pThis = (ph7_class_instance *)pObj->x.pOther;
				if( (pThis->iFlags & CLASS_INSTANCE_DTOR_CALLED) == 0 ){
					SySetPut(&aObj,(const void *)&pThis);
				}
			}
		}
		/* ...and the userland stream wrappers, which only their streams hold */
		PH7_StreamShutdownInstances(&(*pVm),&aObj);
		/* ...and the objects a `const`/define() holds, whose value lives outside the
		 * pool (`const FOO = new Foo;`) */
		{
			SyHashEntry *pCEntry;
			SyHashResetLoopCursor(&pVm->hConstant);
			while( (pCEntry = SyHashGetNextEntry(&pVm->hConstant)) != 0 ){
				ph7_constant *pCons = (ph7_constant *)pCEntry->pUserData;
				ph7_value *pCVal;
				if( pCons == 0 || pCons->xExpand != VmExpandUserConstant || pCons->pUserData == 0 ){
					continue;
				}
				pCVal = (ph7_value *)pCons->pUserData;
				if( (pCVal->iFlags & MEMOBJ_OBJ) && pCVal->x.pOther ){
					ph7_class_instance *pThis = (ph7_class_instance *)pCVal->x.pOther;
					if( (pThis->iFlags & CLASS_INSTANCE_DTOR_CALLED) == 0 ){
						SySetPut(&aObj,(const void *)&pThis);
					}
				}
			}
		}
		nUsed = SySetUsed(&aObj);
		if( nUsed < 1 ){
			SySetRelease(&aObj);
			return;
		}
		apObj = (ph7_class_instance **)SySetBasePtr(&aObj);
		VmSortByObjId(apObj,nUsed);
		/* Pin every one of them BEFORE the first body runs: a destructor is free to
		 * unset whatever holds another object on this list, and the release that
		 * follows would free a pointer still to be visited. php pins the same way,
		 * one at a time, because its store can tell a dead bucket from a live one. */
		for( n = 0 ; n < nUsed ; ++n ){
			if( n > 0 && apObj[n] == apObj[n-1] ){
				continue;  /* Several names for one object: sorted, so duplicates adjoin */
			}
			apObj[n]->iRef++;
		}
		for( n = 0 ; n < nUsed ; ++n ){
			if( n > 0 && apObj[n] == apObj[n-1] ){
				continue;
			}
			if( !pVm->bHaltRequested && !pVm->bShutdownAborted ){
				/* A body that leaves an uncaught throwable raises bShutdownAborted
				 * itself, which is what stops this loop and the sweep around it:
				 * php abandons the whole phase on the first one, leaving every
				 * remaining object undestructed. */
				PH7_ClassInstanceCallDestructor(apObj[n]);
			}
		}
		for( n = 0 ; n < nUsed ; ++n ){
			if( n > 0 && apObj[n] == apObj[n-1] ){
				continue;
			}
			PH7_ClassInstanceUnref(apObj[n]);
		}
		SySetRelease(&aObj);
	}
}
/*
 * Run every destructor a finished program still owes, between the shutdown callbacks
 * and the output-buffer flush -- php's `zend_call_destructors()`, in that same slot of
 * `php_request_shutdown()`, which is why a destructor's own echo still lands inside an
 * open output buffer.
 *
 * Before this existed, an object a program left in a global (or a static, or any
 * container) was torn down by PH7_VmReset with user destructors suppressed, so a
 * destructor that closes a file, flushes a buffer or commits a transaction simply
 * never fired. The two passes below are php's two, in php's order.
 */
static void VmCallShutdownDestructors(ph7_vm *pVm)
{
	if( pVm->bInReset ){
		return;
	}
	VmFatalMarkDestructed(&(*pVm));
	/* A halt is consumed the same way the shutdown callbacks consume theirs: php runs
	 * the destructor phase after an exit(), and after a shutdown callback that threw. */
	pVm->bHaltRequested = 0;
	pVm->bShutdownAborted = 0;
	pVm->bInShutdownDtor = 1;
	VmShutdownGlobalPass(&(*pVm));
	VmShutdownObjectPass(&(*pVm));
	pVm->bInShutdownDtor = 0;
}
/*
 * Execute as much of a PH7 bytecode program as we can then return.
 * This function is a wrapper around [VmByteCodeExec()].
 * See block-comment on that function for additional information.
 */
/*
 * auto_prepend_file / auto_append_file: php requires them around the main script
 * (not around `-r` code), in the global scope. Answers FALSE when the file ended
 * the run -- exit, or an exception nothing caught -- so what follows it must not
 * run.
 */
static int VmRunAutoFile(ph7_vm *pVm,const char *zIni)
{
	SyBlob sPath,sChunk;
	SyString sStr;
	const char *z;
	sxu32 n;
	sxi32 rc;
	int bHaltIn = pVm->bHaltRequested;
	int iExitIn = pVm->iExitStatus;
	if( pVm->bMainPhpOnly ){
		return 1;
	}
	SyBlobInit(&sPath,&pVm->sAllocator);
	PH7_VmIniGetStr(&(*pVm),zIni,&sPath);
	if( SyBlobLength(&sPath) < 1 ){
		SyBlobRelease(&sPath);
		return 1;
	}
	/* `require '<path>';` -- the construct is not reachable by name from C. */
	SyBlobInit(&sChunk,&pVm->sAllocator);
	SyBlobAppend(&sChunk,"require '",sizeof("require '")-1);
	z = (const char *)SyBlobData(&sPath);
	for( n = 0 ; n < SyBlobLength(&sPath) ; ++n ){
		if( z[n] == '\\' || z[n] == '\'' ){
			SyBlobAppend(&sChunk,"\\",1);
		}
		SyBlobAppend(&sChunk,&z[n],1);
	}
	SyBlobAppend(&sChunk,"';",2);
	SyStringInitFromBuf(&sStr,SyBlobData(&sChunk),SyBlobLength(&sChunk));
	pVm->bAutoFileLoad = 1;
	rc = VmEvalChunk(&(*pVm),0,&sStr,PH7_PHP_ONLY,FALSE);
	pVm->bAutoFileLoad = 0;
	SyBlobRelease(&sChunk);
	SyBlobRelease(&sPath);
	/* An uncaught exception or a fatal comes back as a finished chunk; its report
	 * is what stamped the 255. */
	return rc != SXERR_ABORT && rc != PH7_ABORT && (!pVm->bHaltRequested || bHaltIn)
		&& (pVm->iExitStatus != 255 || iExitIn == 255);
}
/*
 * A script the host runs after the main program in the same request -- php -S
 * running the one its router declined, through php_execute_script: a PRIMARY
 * script of the request, in the global scope, so it sees what the router left
 * (variables, functions, headers) and lists among the included files; a compile
 * error in it is said as the compile error it is (never a ParseError a handler
 * could catch), and an exception it leaves uncaught goes to the handler as any
 * script's does.
 */
static void VmRunNextScript(ph7_vm *pVm,const char *zPath)
{
#ifdef PH7_DISABLE_BUILTIN_FUNC
	/* (no stream layer, and so no file a unit could come from) */
	SXUNUSED(pVm);
	SXUNUSED(zPath);
#else
	const ph7_io_stream *pStream = pVm->pDefStream;
	SyBlob sContents;
	SyString sScript;
	void *pHandle;
	int isNew = 0;
	if( pStream == 0 ){
		return;
	}
	SyBlobInit(&sContents,&pVm->sAllocator);
	/* opened the way an include is, which names the unit (aFiles) and lists it */
	pHandle = PH7_StreamOpenHandle(&(*pVm),pStream,zPath,PH7_IO_OPEN_RDONLY,TRUE,0,TRUE,&isNew,"require");
	if( pHandle == 0 ){
		SyBlobRelease(&sContents);
		return;
	}
	(void)PH7_StreamReadWholeFile(pHandle,pStream,&sContents);
	PH7_StreamCloseHandle(pStream,pHandle);
	SyStringInitFromBuf(&sScript,SyBlobData(&sContents),SyBlobLength(&sContents));
	pVm->bRanUnits = 1;
	(void)VmEvalChunk(&(*pVm),0,&sScript,0,TRUE);
	if( SySetUsed(&pVm->aFiles) > 0 ){
		(void)SySetPop(&pVm->aFiles);
	}
	SyBlobRelease(&sContents);
#endif
}
/*
 * One code of php CLI's stdin loop, as zend_eval_string_ex runs it: a unit of its
 * own named zName ("Command line run code"), in the global scope, its compile
 * errors said through the engine's consumer -- or, for -F, the file required
 * again. An exit() inside it ends THAT code only; the loop asks the exit status.
 * Answers TRUE for php's bailout -- a fatal error, not an exception nothing
 * caught -- which ends the whole run, the end code included.
 */
static int VmCliChunk(ph7_vm *pVm,const char *zName,const char *zCode,const char *zFile)
{
	SyBlob sChunk;
	SyString sStr,sName;
	int bName;
	SyBlobInit(&sChunk,&pVm->sAllocator);
	if( zFile ){
		const char *z = zFile;
		SyBlobAppend(&sChunk,"require '",sizeof("require '")-1);
		for( ; *z ; z++ ){
			if( *z == '\\' || *z == '\'' ){
				SyBlobAppend(&sChunk,"\\",1);
			}
			SyBlobAppend(&sChunk,z,1);
		}
		SyBlobAppend(&sChunk,"';",2);
	}else{
		/* php compiles it as code that began right after a `<?php` */
		SyBlobAppend(&sChunk,"<?php ",sizeof("<?php ")-1);
		SyBlobAppend(&sChunk,zCode,(sxu32)SyStrlen(zCode));
	}
	SyStringInitFromBuf(&sStr,SyBlobData(&sChunk),SyBlobLength(&sChunk));
	SyStringInitFromBuf(&sName,zName,SyStrlen(zName));
	bName = SySetPut(&pVm->aFiles,(const void *)&sName) == SXRET_OK;
	pVm->bRanUnits = 1;
	/* (an -F file runs as a script does: its handler is called) */
	pVm->bEvalOwnsUncaught = zFile == 0;
	(void)VmEvalChunk(&(*pVm),0,&sStr,zFile ? PH7_PHP_ONLY : 0,TRUE);
	pVm->bEvalOwnsUncaught = 0;
	if( bName ){
		(void)SySetPop(&pVm->aFiles);
	}
	if( pVm->nLastEvalErr > 0 ){
		/* a parse error ends the code, and the request's status is php's 255 */
		pVm->iExitStatus = 255;
	}
	SyBlobRelease(&sChunk);
	if( pVm->bFatalBailout ){
		return 1;
	}
	/* php's exit() unwinds the evaluated code alone */
	pVm->bHaltRequested = 0;
	return 0;
}
/*
 * php CLI's -B/-R/-F/-E (PHP_CLI_MODE_PROCESS_STDIN): the begin code, then for
 * each line of STDIN -- read through the script's own STDIN stream, which the
 * code may read too -- $argn (the line without its line end) and $argi (its
 * number) and the run code or file, while the exit status is 0; then, whatever
 * stopped the loop, the end code.
 */
static void VmCliStdinLoop(ph7_vm *pVm)
{
	SyHashEntry *pEntry;
	ph7_value sStdin,sFn,sLine,sNum;
	ph7_value *apArg[1];
	sxi64 nIndex = 0;
	if( pVm->zCliBegin && VmCliChunk(&(*pVm),"Command line begin code",pVm->zCliBegin,0) ){
		return;
	}
	PH7_MemObjInit(&(*pVm),&sStdin);
	PH7_MemObjInit(&(*pVm),&sFn);
	PH7_MemObjInit(&(*pVm),&sLine);
	PH7_MemObjInit(&(*pVm),&sNum);
	pEntry = PH7_VmConstantFetch(&(*pVm),"STDIN",sizeof("STDIN")-1,0);
	if( pEntry ){
		ph7_constant *pCons = (ph7_constant *)pEntry->pUserData;
		pCons->xExpand(&sStdin,pCons->pUserData);
	}
	PH7_MemObjStringAppend(&sFn,"fgets",sizeof("fgets")-1);
	apArg[0] = &sStdin;
	while( pEntry && pVm->iExitStatus == 0 ){
		const char *zIn;
		int nIn,n;
		PH7_MemObjRelease(&sLine);
		PH7_MemObjInit(&(*pVm),&sLine);
		if( PH7_VmCallUserFunction(&(*pVm),&sFn,1,apArg,&sLine) != SXRET_OK
		 || (sLine.iFlags & MEMOBJ_STRING) == 0 ){
			break;
		}
		zIn = (const char *)SyBlobData(&sLine.sBlob);
		nIn = (int)SyBlobLength(&sLine.sBlob);
		/* php's own trim of the line end, quirk and all: a line that is nothing
		 * but its end keeps ONE byte, which its NUL now is */
		n = nIn;
		{
			char *zMut = (char *)zIn;
			while( n > 0 && n-- && (zMut[n] == '\n' || zMut[n] == '\r') ){
				zMut[n] = 0;
			}
		}
		{
			ph7_value sArgn;
			PH7_MemObjInit(&(*pVm),&sArgn);
			PH7_MemObjStringAppend(&sArgn,zIn,(sxu32)(nIn > 0 ? n + 1 : 0));
			ph7_vm_config(&(*pVm),PH7_VM_CONFIG_CREATE_VAR,"argn",&sArgn);
			PH7_MemObjRelease(&sArgn);
		}
		PH7_MemObjRelease(&sNum);
		PH7_MemObjInitFromInt(&(*pVm),&sNum,++nIndex);
		ph7_vm_config(&(*pVm),PH7_VM_CONFIG_CREATE_VAR,"argi",&sNum);
		if( pVm->zCliRun ? VmCliChunk(&(*pVm),"Command line run code",pVm->zCliRun,0)
		 : pVm->zCliFile ? VmCliChunk(&(*pVm),"Command line run code",0,pVm->zCliFile) : 0 ){
			PH7_MemObjRelease(&sLine);
			PH7_MemObjRelease(&sNum);
			PH7_MemObjRelease(&sFn);
			PH7_MemObjRelease(&sStdin);
			return;
		}
	}
	PH7_MemObjRelease(&sLine);
	PH7_MemObjRelease(&sNum);
	PH7_MemObjRelease(&sFn);
	PH7_MemObjRelease(&sStdin);
	if( pVm->zCliEnd ){
		(void)VmCliChunk(&(*pVm),"Command line end code",pVm->zCliEnd,0);
	}
}
/*
 * Compile the main script ProcessScript held back for an auto_prepend_file, now
 * the prepend has run: into the main program's own container, as the main
 * program (its names, its classes mounted and hidden as ProcessScript does it).
 * A refusal has printed itself through the engine's consumer, like any main
 * script's, and it ends the run as php's does: exit 255, the shutdown functions
 * still called, no append file. Answers TRUE when the program may run.
 */
static int VmCompileDeferredMain(ph7_vm *pVm,sxu32 *pOpsCap)
{
	SyString sSrc;
	SyHashEntry *pEntry;
	sxu32 nHiddenMark = SySetUsed(&pVm->aHiddenClass);
	ph7_value *aOps;
	pVm->iMainDefer = 2;
	/* the OP_DONE PH7_VmMakeReady closed the empty program with */
	SySetReset(pVm->pByteContainer);
	PH7_ResetCodeGenerator(pVm,pVm->pEngine->xConf.xErr,pVm->pEngine->xConf.pErrData);
	SyStringInitFromBuf(&sSrc,SyBlobData(&pVm->sMainDefer),SyBlobLength(&pVm->sMainDefer));
	pVm->bCompilingMain = 1;
	PH7_CompileScript(pVm,&sSrc,pVm->iMainDeferFlags);
	pVm->bCompilingMain = 0;
	if( pVm->sCodeGen.nErr == 0 ){
		SyHashResetLoopCursor(&pVm->hClass);
		while( (pEntry = SyHashGetNextEntry(&pVm->hClass)) != 0 ){
			ph7_class *pClass = (ph7_class *)pEntry->pUserData;
			if( !pClass->bMounted && VmMountUserClass(pVm,pClass) != SXRET_OK ){
				break;
			}
		}
	}
	if( pVm->sCodeGen.nErr > 0 || pVm->bHaltRequested ){
		SySetTruncate(&pVm->aHiddenClass,nHiddenMark);
		SySetReset(pVm->pByteContainer);
		PH7_VmFatalHalt(pVm);
		return FALSE;
	}
	PH7_VmHideClasses(pVm,nHiddenMark);
	if( PH7_VmEmitInstr(pVm,PH7_OP_DONE,0,0,0,0) != SXRET_OK ){
		return FALSE;
	}
	PH7_ResetCodeGenerator(pVm,pVm->pEngine->xConf.xErr,pVm->pEngine->xConf.pErrData);
	/* the operand stack is sized by the program it runs */
	aOps = VmNewOperandStack(pVm,SySetUsed(pVm->pByteContainer));
	if( aOps == 0 ){
		return FALSE;
	}
	SyMemBackendFree(&pVm->sAllocator,pVm->aOps);
	pVm->aOps = aOps;
	*pOpsCap = SySetUsed(pVm->pByteContainer) + VM_STACK_GUARD;
	return TRUE;
}
/*
 * php's filter extension keeps a copy of each request array as the SAPI
 * registered it, and filter_input()/filter_has_var()/filter_input_array() read
 * THAT -- what the script writes to $_GET, or unsets, never reaches them. The
 * $_SERVER copy holds only what passed php's input filter: in the CLI the five
 * script keys (not the environment, the request time or argv/argc, which the
 * CLI adds around it), under -S the query string and the request headers.
 */
static const char * const azFilterCliServer[] = {
	"PHP_SELF", "SCRIPT_NAME", "SCRIPT_FILENAME", "PATH_TRANSLATED", "DOCUMENT_ROOT"
};
typedef struct VmFilterCopy { ph7_value *pOut; int iRule; } VmFilterCopy;
static int VmFilterCopyWalker(ph7_value *pKey,ph7_value *pValue,void *pUserData)
{
	VmFilterCopy *pCopy = (VmFilterCopy *)pUserData;
	if( pCopy->iRule != 0 ){
		int nKey = 0;
		const char *zKey;
		int bKeep = 0;
		if( !ph7_value_is_string(pKey) ){
			return PH7_OK;
		}
		zKey = ph7_value_to_string(pKey,&nKey);
		if( pCopy->iRule == 1 ){
			sxu32 n;
			for( n = 0 ; n < SX_ARRAYSIZE(azFilterCliServer) ; ++n ){
				if( (sxu32)nKey == SyStrlen(azFilterCliServer[n])
				 && SyMemcmp(zKey,azFilterCliServer[n],(sxu32)nKey) == 0 ){
					bKeep = 1;
					break;
				}
			}
		}else if( pCopy->iRule == 2 ){
			bKeep = (nKey == (int)sizeof("QUERY_STRING")-1 && SyMemcmp(zKey,"QUERY_STRING",(sxu32)nKey) == 0)
			     || (nKey > 5 && SyMemcmp(zKey,"HTTP_",5) == 0);
		}else{
			/* an embedder's $_SERVER: all of it but the CLI's argv/argc */
			bKeep = !((nKey == 4 && SyMemcmp(zKey,"argv",4) == 0)
			       || (nKey == 4 && SyMemcmp(zKey,"argc",4) == 0));
		}
		if( !bKeep ){
			return PH7_OK;
		}
	}
	ph7_array_add_elem(pCopy->pOut,pKey,pValue);
	return PH7_OK;
}
static void VmFilterInputSnapshot(ph7_vm *pVm)
{
	static const struct { int iType; const char *zName; } aIn[] = {
		{ 0, "_POST" }, { 1, "_GET" }, { 2, "_COOKIE" }, { 4, "_ENV" }, { 5, "_SERVER" }
	};
	sxu32 n;
	for( n = 0 ; n < SX_ARRAYSIZE(aIn) ; ++n ){
		ph7_value *pSuper = PH7_VmExtractSuper(&(*pVm),aIn[n].zName,(sxu32)SyStrlen(aIn[n].zName));
		VmFilterCopy sCopy;
		if( pVm->apFilterIn[aIn[n].iType] ){
			ph7_release_value(&(*pVm),pVm->apFilterIn[aIn[n].iType]);
			pVm->apFilterIn[aIn[n].iType] = 0;
		}
		sCopy.pOut = ph7_new_array(&(*pVm));
		if( sCopy.pOut == 0 ){
			continue;
		}
		sCopy.iRule = aIn[n].iType == 5 ? (pVm->iFilterSapi == 1 ? 1 : pVm->iFilterSapi == 2 ? 2 : 3) : 0;
		if( pSuper && ph7_value_is_array(pSuper) ){
			ph7_array_walk(pSuper,VmFilterCopyWalker,&sCopy);
		}
		pVm->apFilterIn[aIn[n].iType] = sCopy.pOut;
	}
}
/*
 * The request array an INPUT_* type names, as the filter functions see it: the
 * copy taken when the run started, or the live superglobal before there is one.
 */
PH7_PRIVATE ph7_value * PH7_VmFilterInput(ph7_vm *pVm,int iType,const char *zSuper,sxu32 nSuper)
{
	if( iType >= 0 && iType < (int)SX_ARRAYSIZE(pVm->apFilterIn) && pVm->apFilterIn[iType] ){
		return pVm->apFilterIn[iType];
	}
	return PH7_VmExtractSuper(&(*pVm),zSuper,nSuper);
}
PH7_PRIVATE sxi32 PH7_VmByteCodeExec(ph7_vm *pVm)
{
	/* Make sure we are ready to execute this program */
	if( pVm->nMagic != PH7_VM_RUN ){
		return pVm->nMagic == PH7_VM_EXEC ? SXERR_LOCKED /* Locked VM */ : SXERR_CORRUPT; /* Stale VM */
	}
	/* Set the execution magic number  */
	pVm->nMagic = PH7_VM_EXEC;
	PH7_VmIniStartupReport(&(*pVm));
	if( pVm->bStartupAbort ){
		/* php's module startup failed: it reported why and runs nothing */
		pVm->iExitStatus = 254;
		return SXRET_OK;
	}
	VmFilterInputSnapshot(&(*pVm));
	PH7_VmSessionAutoStart(&(*pVm));
	PH7_VmArrangeGlobals(&(*pVm));
	/* Execute the program. A top-level OP_SPREAD may realloc the operand stack;
	 * pass &pVm->aOps so the growth updates the field that VM release frees. */
	{
		sxu32 nOpsCap = SySetUsed(pVm->pByteContainer) + VM_STACK_GUARD;
		/* Top-level code is a body like any other, and the global frame is the one
		 * frame that was pushed long before there was anything to number. Number it
		 * here, where the program about to run is finally known. */
		if( pVm->pFrame && pVm->pFrame->pCodeBase == 0 ){
			sxu16 nMainName = 0;
			VmNumberLocals((VmInstr *)SySetBasePtr(pVm->pByteContainer),
				SySetUsed(pVm->pByteContainer),&nMainName);
			if( nMainName > 0 ){
				pVm->pFrame->pCodeBase = (const VmInstr *)SySetBasePtr(pVm->pByteContainer);
			}
		}
		if( VmRunAutoFile(&(*pVm),"auto_prepend_file")
		 && (pVm->iMainDefer != 1 || VmCompileDeferredMain(&(*pVm),&nOpsCap)) ){
			sxi32 rcMain;
			if( pVm->iMainDefer == 2 && pVm->pFrame && pVm->pFrame->pCodeBase == 0 ){
				/* ...and a main script compiled only now is numbered only now */
				sxu16 nMainName = 0;
				VmNumberLocals((VmInstr *)SySetBasePtr(pVm->pByteContainer),
					SySetUsed(pVm->pByteContainer),&nMainName);
				if( nMainName > 0 ){
					pVm->pFrame->pCodeBase = (const VmInstr *)SySetBasePtr(pVm->pByteContainer);
				}
			}
			/* -r code is php's zend_eval_string_ex with its exceptions handled */
			pVm->bEvalOwnsUncaught = (sxu8)(pVm->bMainPhpOnly != 0);
			rcMain = VmByteCodeExec(&(*pVm),(VmInstr *)SySetBasePtr(pVm->pByteContainer),pVm->aOps,-1,&pVm->sExec,0,FALSE,0,0,FALSE,0,&pVm->aOps,&nOpsCap,nOpsCap);
			pVm->bEvalOwnsUncaught = 0;
			if( (rcMain != SXERR_ABORT || pVm->bHaltRequested) && !pVm->bFatalBailout ){
				/* a top-level `return` or exit() inside a loop: php frees the loop's
				 * iterator as it leaves the script, before the shutdown functions --
				 * a destructor that runs for one is called from that line */
				pVm->nCurLine = pVm->nExecEndLine;
				VmReleaseFrameForeachSteps(&(*pVm),pVm->pFrame);
			}
			/* An exception nothing handled, a fatal or exit() ends the request
			 * before php reaches the append file. */
			if( rcMain != SXERR_ABORT && !pVm->bHaltRequested ){
				(void)VmRunAutoFile(&(*pVm),"auto_append_file");
				if( pVm->bCliLoop ){
					VmCliStdinLoop(&(*pVm));
				}
				if( pVm->xNextScript && !pVm->bHaltRequested ){
					/* the host's next script, in this same request */
					const char *zNext = pVm->xNextScript(&(*pVm),pVm->pNextScriptData);
					if( zNext ){
						VmRunNextScript(&(*pVm),zNext);
					}
				}
			}
		}
	}
	/* Whether the program's own output sent the headers, before shutdown can */
	pVm->bProgramSentHeaders = pVm->bHeadersSent;
	/* Invoke any shutdown callbacks */
	VmInvokeShutdownCallbacks(&(*pVm));
	/* Then every destructor the program still owes: php's zend_call_destructors(),
	 * which sits exactly here -- after the shutdown callbacks, before the buffers. */
	VmCallShutdownDestructors(&(*pVm));
	/* php flushes every still-open output buffer on shutdown — after the
	 * shutdown callbacks, which may still write into them. */
	VmFlushOutputBuffers(&(*pVm));
	/* An open session is written back LAST, from php's own module shutdown: after
	 * the script's shutdown callbacks (which may still write to $_SESSION) and
	 * after the buffers are flushed (which is why its diagnostics land outside
	 * them). */
	PH7_VmSessionShutdown(&(*pVm));
	/* php's output layer goes down last and sends the headers if nothing has:
	 * a header callback that no output triggered runs here. */
	if( !pVm->bHeadersSent && pVm->bHeaderCb ){
		PH7_VmRunHeaderCallback(&(*pVm));
	}
	/* Then php's resource list goes, and with it every stream the script left
	 * open; for a tmpfile() that is when its file is deleted. */
	PH7_StreamShutdownClose(&(*pVm));
	/* ...and last of all php's configuration goes back to what it was configured
	 * as, which is where a bad configured quantity is said again */
	PH7_VmIniShutdownReport(&(*pVm));
	/*
	 * TICKET 1433-100: Do not remove the PH7_VM_EXEC magic number
	 * so that any following call to [ph7_vm_exec()] without calling
	 * [ph7_vm_reset()] first would fail.
	 */
	return SXRET_OK;
}
/* ======================== Fiber Infrastructure ======================== */
/*
 * Invoke the installed VM output consumer callback to consume
 * the desired message.
 * Refer to the implementation of [ph7_context_output()] defined
 * in 'api.c' for additional information.
 */
PH7_PRIVATE sxi32 PH7_VmOutputConsume(
	ph7_vm *pVm,      /* Target VM */
	SyString *pString /* Message to output */
	)
{
	ph7_output_consumer *pCons = &pVm->sVmConsumer;
	sxi32 rc = SXRET_OK;
	/* Call the output consumer */
	if( pString->nByte > 0 ){
		ProcConsumer xCons = pCons->xConsumer;
		void *pUser = pCons->pUserData;
		VmTrackOutput(pVm, pString->nByte);   /* before: a header callback runs first */
		rc = xCons((const void *)pString->zString,pString->nByte,pUser);
	}
	return rc;
}
/*
 * Format a message and invoke the installed VM output consumer
 * callback to consume the formatted message.
 * Refer to the implementation of [ph7_context_output_format()] defined
 * in 'api.c' for additional information.
 */
PH7_PRIVATE sxi32 PH7_VmOutputConsumeAp(
	ph7_vm *pVm,         /* Target VM */
	const char *zFormat, /* Formatted message to output */
	va_list ap           /* Variable list of arguments */
	)
{
	ph7_output_consumer *pCons = &pVm->sVmConsumer;
	sxi32 rc = SXRET_OK;
	SyBlob sWorker;
	/* Format the message and call the output consumer */
	SyBlobInit(&sWorker,&pVm->sAllocator);
	SyBlobFormatAp(&sWorker,zFormat,ap);
	if( SyBlobLength(&sWorker) > 0 ){
		/* Consume the formatted message, tracked first: a header callback
		 * runs before the first output */
		ProcConsumer xCons = pCons->xConsumer;
		void *pUser = pCons->pUserData;
		VmTrackOutput(pVm, SyBlobLength(&sWorker));
		rc = xCons(SyBlobData(&sWorker),SyBlobLength(&sWorker),pUser);
	}
	/* Release the working buffer */
	SyBlobRelease(&sWorker);
	return rc;
}
/*
 * Return a string representation of the given PH7 OP code.
 * This function never fail and always return a pointer
 * to a null terminated string.
 */
static const char * VmInstrToString(sxi32 nOp)
{
	const char *zOp = "Unknown     ";
	switch(nOp){
	case PH7_OP_DONE:       zOp = "DONE       "; break;
	case PH7_OP_HALT:       zOp = "HALT       "; break;
	case PH7_OP_LOAD:       zOp = "LOAD       "; break;
	case PH7_OP_LOADC:      zOp = "LOADC      "; break;
	case PH7_OP_LOAD_MAP:   zOp = "LOAD_MAP   "; break;
	case PH7_OP_LOAD_LIST:  zOp = "LOAD_LIST  "; break;
	case PH7_OP_LOAD_IDX:   zOp = "LOAD_IDX   "; break;
	case PH7_OP_LOAD_CLOSURE:
		                    zOp = "LOAD_CLOSR "; break;
	case PH7_OP_LOAD_FCC:
		                    zOp = "LOAD_FCC   "; break;
	case PH7_OP_NOOP:       zOp = "NOOP       "; break;
	case PH7_OP_SNAPSHOT:   zOp = "SNAPSHOT   "; break;
	case PH7_OP_JMP:        zOp = "JMP        "; break;
	case PH7_OP_JZ:         zOp = "JZ         "; break;
	case PH7_OP_JNZ:        zOp = "JNZ        "; break;
	case PH7_OP_POP:        zOp = "POP        "; break;
	case PH7_OP_CAT:        zOp = "CAT        "; break;
	case PH7_OP_CVT_INT:    zOp = "CVT_INT    "; break;
	case PH7_OP_CVT_STR:    zOp = "CVT_STR    "; break;
	case PH7_OP_CVT_REAL:   zOp = "CVT_REAL   "; break;
	case PH7_OP_CALL:       zOp = "CALL       "; break;
	case PH7_OP_ROT_CALLEE: zOp = "ROT_CALLEE "; break;
	case PH7_OP_CALL_INIT:  zOp = "CALL_INIT  "; break;
	case PH7_OP_NAMED_SEND: zOp = "NAMED_SEND "; break;
	case PH7_OP_UMINUS:     zOp = "UMINUS     "; break;
	case PH7_OP_UPLUS:      zOp = "UPLUS      "; break;
	case PH7_OP_BITNOT:     zOp = "BITNOT     "; break;
	case PH7_OP_LNOT:       zOp = "LOGNOT     "; break;
	case PH7_OP_MUL:        zOp = "MUL        "; break;
	case PH7_OP_DIV:        zOp = "DIV        "; break;
	case PH7_OP_MOD:        zOp = "MOD        "; break;
	case PH7_OP_ADD:        zOp = "ADD        "; break;
	case PH7_OP_SUB:        zOp = "SUB        "; break;
	case PH7_OP_SHL:        zOp = "SHL        "; break;
	case PH7_OP_SHR:        zOp = "SHR        "; break;
	case PH7_OP_LT:         zOp = "LT         "; break;
	case PH7_OP_LE:         zOp = "LE         "; break;
	case PH7_OP_GT:         zOp = "GT         "; break;
	case PH7_OP_GE:         zOp = "GE         "; break;
	case PH7_OP_SPACESHIP:  zOp = "SPACESHIP  "; break;
	case PH7_OP_EQ:         zOp = "EQ         "; break;
	case PH7_OP_NEQ:        zOp = "NEQ        "; break;
	case PH7_OP_TEQ:        zOp = "TEQ        "; break;
	case PH7_OP_TNE:        zOp = "TNE        "; break;
	case PH7_OP_BAND:       zOp = "BITAND     "; break;
	case PH7_OP_BXOR:       zOp = "BITXOR     "; break;
	case PH7_OP_BOR:        zOp = "BITOR      "; break;
	case PH7_OP_LAND:       zOp = "LOGAND     "; break;
	case PH7_OP_LOR:        zOp = "LOGOR      "; break;
	case PH7_OP_LXOR:       zOp = "LOGXOR     "; break;
	case PH7_OP_STORE:      zOp = "STORE      "; break;
	case PH7_OP_STORE_IDX:  zOp = "STORE_IDX  "; break;
	case PH7_OP_STORE_IDX_REF:
		                    zOp = "STORE_IDX_R"; break;
	case PH7_OP_PULL:       zOp = "PULL       "; break;
	case PH7_OP_DUP:        zOp = "DUP        "; break;
	case PH7_OP_PICK:       zOp = "PICK       "; break;
	case PH7_OP_SWAP:       zOp = "SWAP       "; break;
	case PH7_OP_YIELD:      zOp = "YIELD      "; break;
	case PH7_OP_YIELD_FROM: zOp = "YIELD_FROM "; break;
	case PH7_OP_NULLC:      zOp = "NULLC      "; break;
	case PH7_OP_NULLC_JMP:  zOp = "NULLC_JMP  "; break;
	case PH7_OP_NULLC_STORE:zOp = "NULLC_STORE"; break;
	case PH7_OP_NULLSAFE_JMP:zOp = "NULLSAFE_JMP"; break;
	case PH7_OP_SPREAD:     zOp = "SPREAD     "; break;
	case PH7_OP_FLAG_SPREAD:zOp = "FLAG_SPREAD"; break;
	case PH7_OP_CVT_BOOL:   zOp = "CVT_BOOL   "; break;
	case PH7_OP_CVT_NULL:   zOp = "CVT_NULL   "; break;
	case PH7_OP_CVT_ARRAY:  zOp = "CVT_ARRAY  "; break;
	case PH7_OP_CVT_OBJ:    zOp = "CVT_OBJ    "; break;
	case PH7_OP_CVT_NUMC:   zOp = "CVT_NUMC   "; break;
	case PH7_OP_INCR:       zOp = "INCR       "; break;
	case PH7_OP_DECR:       zOp = "DECR       "; break;
	case PH7_OP_NEW:        zOp = "NEW        "; break;
	case PH7_OP_CLONE:      zOp = "CLONE      "; break;
	case PH7_OP_ADD_STORE:  zOp = "ADD_STORE  "; break;
	case PH7_OP_SUB_STORE:  zOp = "SUB_STORE  "; break;
	case PH7_OP_MUL_STORE:  zOp = "MUL_STORE  "; break;
	case PH7_OP_DIV_STORE:  zOp = "DIV_STORE  "; break;
	case PH7_OP_MOD_STORE:  zOp = "MOD_STORE  "; break;
	case PH7_OP_CAT_STORE:  zOp = "CAT_STORE  "; break;
	case PH7_OP_SHL_STORE:  zOp = "SHL_STORE  "; break;
	case PH7_OP_SHR_STORE:  zOp = "SHR_STORE  "; break;
	case PH7_OP_BAND_STORE: zOp = "BAND_STORE "; break;
	case PH7_OP_BOR_STORE:  zOp = "BOR_STORE  "; break;
	case PH7_OP_BXOR_STORE: zOp = "BXOR_STORE "; break;
	case PH7_OP_CONSUME:    zOp = "CONSUME    "; break;
	case PH7_OP_LOAD_REF:   zOp = "LOAD_REF   "; break;
	case PH7_OP_STORE_REF:  zOp = "STORE_REF  "; break;
	case PH7_OP_MEMBER:     zOp = "MEMBER     "; break;
	case PH7_OP_UPLINK:     zOp = "UPLINK     "; break;
	case PH7_OP_ERR_CTRL:   zOp = "ERR_CTRL   "; break;
	case PH7_OP_UNSET_VAR:  zOp = "UNSET_VAR  "; break;
	case PH7_OP_IS_A:       zOp = "IS_A       "; break;
	case PH7_OP_SWITCH:     zOp = "SWITCH     "; break;
	case PH7_OP_MATCH:      zOp = "MATCH      "; break;
	case PH7_OP_FUNC_DECL:  zOp = "FUNC_DECL  "; break;
	case PH7_OP_CLASS_DEFER:zOp = "CLASS_DEFER"; break;
	case PH7_OP_CLASS_OBLIGE:zOp = "CLASS_OBLIGE"; break;
	case PH7_OP_CLASS_DECLARE:zOp = "CLASS_DECLARE"; break;
	case PH7_OP_CONST_DECL: zOp = "CONST_DECL "; break;
	case PH7_OP_TICKS:      zOp = "TICKS      "; break;
	case PH7_OP_STATIC:     zOp = "STATIC     "; break;
	case PH7_OP_LOAD_EXCEPTION:
		                    zOp = "LOAD_EXCEP "; break;
	case PH7_OP_POP_EXCEPTION:
		                    zOp = "POP_EXCEP  "; break;
	case PH7_OP_THROW:      zOp = "THROW      "; break;
	case PH7_OP_FOREACH_INIT:
		                    zOp = "4EACH_INIT "; break;
	case PH7_OP_FOREACH_STEP:
						    zOp = "4EACH_STEP "; break;
	case PH7_OP_FOREACH_FREE:
						    zOp = "4EACH_FREE "; break;
	default:
		break;
	}
	return zOp;
}
/*
 * Dump PH7 bytecodes instructions to a human readable format.
 * The xConsumer() callback which is an used defined function
 * is responsible of consuming the generated dump.
 */
PH7_PRIVATE sxi32 PH7_VmDump(
	ph7_vm *pVm,            /* Target VM */
	ProcConsumer xConsumer, /* Output [i.e: dump] consumer callback */
	void *pUserData         /* Last argument to xConsumer() */
	)
{
	sxi32 rc;
	rc = VmByteCodeDump(pVm->pByteContainer,xConsumer,pUserData);
	return rc;
}
/*
 * Section:
 *  Function handling functions.
 * Status:
 *    Stable.
 */
/* call_user_func and call_user_func_array moved to vm_builtin_class.c */
static const ph7_builtin_func aVmFunc[] = {
	{ "enum_exists",        vm_builtin_enum_exists },
	{ "func_num_args"  , vm_builtin_func_num_args },
	{ "func_get_arg"   , vm_builtin_func_get_arg  },
	{ "func_get_args"  , vm_builtin_func_get_args },
	{ "function_exists", vm_builtin_func_exists   },
	{ "is_callable"    , vm_builtin_is_callable   },
	{ "get_defined_functions", vm_builtin_get_defined_func },
	{ "register_shutdown_function",vm_builtin_register_shutdown_function },
	{ "register_tick_function",vm_builtin_register_tick_function },
	{ "unregister_tick_function",vm_builtin_unregister_tick_function },
	{ "call_user_func",        vm_builtin_call_user_func   },
	{ "call_user_func_array",  vm_builtin_call_user_func_array    },
	{ "forward_static_call",   vm_builtin_call_user_func   },
	{ "forward_static_call_array",vm_builtin_call_user_func_array },
	    /* Constants management */
	{ "defined",  vm_builtin_defined              },
	{ "define",   vm_builtin_define               },
	{ "constant", vm_builtin_constant             },
	{ "get_defined_constants", vm_builtin_get_defined_constants },
	   /* Class/Object functions */
	{ "class_alias",     vm_builtin_class_alias       },
	{ "class_exists",    vm_builtin_class_exists      },
	{ "property_exists", vm_builtin_property_exists   },
	{ "method_exists",   vm_builtin_method_exists     },
	{ "interface_exists",vm_builtin_interface_exists  },
	{ "trait_exists",    vm_builtin_trait_exists      },
	{ "class_parents",   vm_builtin_class_parents     },
	{ "class_implements",vm_builtin_class_implements  },
	{ "class_uses",      vm_builtin_class_uses        },
	{ "get_class",       vm_builtin_get_class         },
	{ "get_parent_class",vm_builtin_get_parent_class  },
	{ "get_called_class",vm_builtin_get_called_class  },
	{ "get_declared_classes",    vm_builtin_get_declared_classes   },
	{ "get_declared_interfaces", vm_builtin_get_declared_interfaces},
	{ "get_declared_traits",     vm_builtin_get_declared_traits    },
	{ "get_class_methods",       vm_builtin_get_class_methods },
	{ "get_class_vars",          vm_builtin_get_class_vars    },
	{ "get_object_vars",         vm_builtin_get_object_vars   },
	{ "get_mangled_object_vars", vm_builtin_get_mangled_object_vars },
	{ "is_subclass_of",          vm_builtin_is_subclass_of    },
	{ "is_a", vm_builtin_is_a },
	   /* php 8.5: clone is a real internal function (the clone-with call form) */
	{ "clone",           vm_builtin_clone             },
	   /* SPL object identity */
	{ "spl_object_id",   vm_builtin_spl_object_id   },
	{ "spl_object_hash", vm_builtin_spl_object_hash },
	   /* SPL Autoloading */
	{ "spl_autoload_register",   vm_builtin_spl_autoload_register   },
	{ "spl_autoload_unregister", vm_builtin_spl_autoload_unregister },
	{ "spl_autoload_functions",  vm_builtin_spl_autoload_functions  },
	{ "spl_autoload",            vm_builtin_spl_autoload            },
	{ "spl_autoload_extensions", vm_builtin_spl_autoload_extensions },
	{ "spl_autoload_call",       vm_builtin_spl_autoload_call       },
	{ "spl_classes",             vm_builtin_spl_classes             },
	   /* Random numbers/strings generators */
	{ "rand",          vm_builtin_rand            },
	{ "mt_rand",       vm_builtin_rand            },
	{ "getrandmax",    vm_builtin_getrandmax      },
	{ "mt_getrandmax", vm_builtin_getrandmax      },
	{ "random_int",    vm_builtin_random_int      },
	{ "random_bytes",  vm_builtin_random_bytes    },
#ifndef PH7_DISABLE_BUILTIN_FUNC
#if !defined(PH7_DISABLE_HASH_FUNC)
	{ "uniqid",        vm_builtin_uniqid          },
#endif /* PH7_DISABLE_HASH_FUNC */
#endif /* PH7_DISABLE_BUILTIN_FUNC */
	   /* Language constructs functions.
	    *
	    * `echo` is not among them: it is the one construct whose codegen emits an
	    * OPCODE and no call at all (PH7_OP_CONSUME, PH7_CompileEcho), so the name was
	    * a registration nothing could ever dispatch -- and one more row php has no
	    * function for. The rest stay, hidden (PH7_VmGetHostFunction). */
	{ "print", vm_builtin_print                   },
	{ "exit",  vm_builtin_exit                    },
	{ "die",   vm_builtin_exit                    },
	{ "eval",  vm_builtin_eval                    },
	  /* Variable handling functions */
	{ "get_defined_vars",vm_builtin_get_defined_vars},
	{ "gettype",   vm_builtin_gettype              },
	{ "get_debug_type", vm_builtin_get_debug_type      },
	{ "settype",   vm_builtin_settype              },
	{ "get_resource_type", vm_builtin_get_resource_type},
	{ "get_resource_id", vm_builtin_get_resource_id},
	{ "get_resources",   vm_builtin_get_resources },
	{ "isset",     vm_builtin_isset                },
	{ "unset",     vm_builtin_unset                },
	{ "var_dump",  vm_builtin_var_dump             },
	{ "print_r",   vm_builtin_print_r              },
	{ "var_export",vm_builtin_var_export           },
	  /* Ouput control functions */
	{ "flush",        vm_builtin_flush             },
	{ "ob_clean",     vm_builtin_ob_clean          },
	{ "ob_end_clean", vm_builtin_ob_end_clean      },
	{ "ob_end_flush", vm_builtin_ob_end_flush      },
	{ "ob_flush",     vm_builtin_ob_flush          },
	{ "ob_get_clean", vm_builtin_ob_get_clean      },
	{ "ob_get_contents", vm_builtin_ob_get_contents},
	{ "ob_get_flush",    vm_builtin_ob_get_flush   },
	{ "ob_get_length",   vm_builtin_ob_get_length  },
	{ "ob_get_level",    vm_builtin_ob_get_level   },
	{ "ob_implicit_flush", vm_builtin_ob_implicit_flush},
	{ "ob_get_status",     vm_builtin_ob_get_status },
	{ "ob_list_handlers",  vm_builtin_ob_list_handlers },
	{ "ob_start",          vm_builtin_ob_start     },
#ifndef PH7_DISABLE_BUILTIN_FUNC
	{ "output_add_rewrite_var",   vm_builtin_output_add_rewrite_var },
	{ "output_reset_rewrite_vars", vm_builtin_output_reset_rewrite_vars },
#endif
	  /* Assertion functions */
	{ "assert",          vm_builtin_assert         },
	  /* Error reporting functions */
	{ "trigger_error",vm_builtin_trigger_error     },
	{ "user_error",   vm_builtin_trigger_error     },
	{ "error_reporting",vm_builtin_error_reporting },
	{ "error_log",       vm_builtin_error_log      },
	{ "restore_exception_handler", vm_builtin_restore_exception_handler },
	{ "set_exception_handler",     vm_builtin_set_exception_handler     },
	{ "restore_error_handler", vm_builtin_restore_error_handler },
	{ "set_error_handler",vm_builtin_set_error_handler },
	{ "get_error_handler", vm_builtin_get_error_handler },
	{ "get_exception_handler", vm_builtin_get_exception_handler },
	{ "debug_backtrace",  vm_builtin_debug_backtrace},
	{ "error_get_last" ,  vm_builtin_error_get_last },
	{ "error_clear_last", vm_builtin_error_clear_last },
	{ "debug_print_backtrace", vm_builtin_debug_print_backtrace  },
	  /* Release info */
	{"phpversion",       vm_builtin_phpversion    },
	{"extension_loaded", vm_builtin_extension_loaded },
	{"get_loaded_extensions", vm_builtin_get_loaded_extensions },
	{"get_extension_funcs",   vm_builtin_get_extension_funcs   },
	{"php_sapi_name",    vm_builtin_php_sapi_name },
	{"php_ini_loaded_file",   vm_builtin_php_ini_loaded_file },
	{"get_browser",           vm_builtin_get_browser },
	{"php_ini_scanned_files", vm_builtin_php_ini_scanned_files },
	{"phpinfo",          vm_builtin_ph7_credits  },
	  /* hashmap */
	{"compact",          vm_builtin_compact       },
	{"extract",          vm_builtin_extract       },
	  /* URL related function */
	{"parse_url",        vm_builtin_parse_url     },
	 /* Refer to 'builtin.c' for others string processing functions. */
	   /* Command line processing */
	{"getopt",         vm_builtin_getopt     },
	   /* JSON encoding/decoding */
	{"json_encode",    vm_builtin_json_encode },
	{"json_last_error",vm_builtin_json_last_error},
	{"json_last_error_msg",vm_builtin_json_last_error_msg},
	{"json_decode",    vm_builtin_json_decode },
	{"json_validate",  vm_builtin_json_validate },
	{"serialize",      vm_builtin_serialize },
	{"unserialize",    vm_builtin_unserialize },
	   /* Files/URI inclusion facility */
	{ "get_include_path",  vm_builtin_get_include_path },
	{ "set_include_path",  vm_builtin_set_include_path },
	{ "get_included_files",vm_builtin_get_included_files},
	/* php's alias: the same list under the name a `require` reader
	 * reaches for. */
	{ "get_required_files",vm_builtin_get_included_files},
	{ "include",      vm_builtin_include          },
	{ "include_once", vm_builtin_include_once     },
	{ "require",      vm_builtin_require          },
	{ "require_once", vm_builtin_require_once     },
};
/*
 * Register the built-in VM functions defined above.
 */
static sxi32 VmRegisterSpecialFunction(ph7_vm *pVm)
{
	sxi32 rc;
	sxu32 n;
	for( n = 0 ; n < SX_ARRAYSIZE(aVmFunc) ; ++n ){
		/* Note that these special functions have access
		 * to the underlying virtual machine as their
		 * private data.
		 */
		rc = ph7_create_function(&(*pVm),aVmFunc[n].zName,aVmFunc[n].xFunc,&(*pVm));
		if( rc != SXRET_OK ){
			return rc;
		}
	}
	return SXRET_OK;
}
/*
 * The nine host functions that are php LANGUAGE CONSTRUCTS. Their implementations stay
 * registered -- each construct's codegen dispatches an OP_CALL to the name -- and the
 * mark hides the name from every door a SCRIPT can ask through (PH7_VmGetHostFunction).
 *
 * `echo` is NOT here: it is the one construct with no call at all (PH7_CompileEcho emits
 * OP_CONSUME), so its host function was simply dropped rather than hidden. `exit`, `die`
 * and `clone` are not here either -- php 8.5 has all three as real internal functions.
 */
static const char * const azLangConstruct[] = {
	"print", "isset", "unset", "empty", "eval",
	"include", "include_once", "require", "require_once"
};
/*
 * Stamp the mark. Runs once at VM init, after every registration pass: the nine live in
 * two different tables (`empty` in builtin.c's, the rest in this file's), and one list
 * walked at the end covers both without either table having to know.
 */
PH7_PRIVATE void PH7_VmMarkLanguageConstructs(ph7_vm *pVm)
{
	sxu32 n;
	for( n = 0 ; n < SX_ARRAYSIZE(azLangConstruct) ; ++n ){
		SyHashEntry *pEntry = SyHashGet(&pVm->hHostFunction,
			(const void *)azLangConstruct[n],SyStrlen(azLangConstruct[n]));
		if( pEntry && pEntry->pUserData ){
			((ph7_user_func *)pEntry->pUserData)->bConstruct = 1;
		}
	}
}
/*
 * Is this name already an INTERNAL function, in the sense php's redeclaration fatal
 * means it? Both doors of a function declaration ask it -- the compiler for a
 * top-level one, OP_FUNC_DECL for a conditional one -- so they refuse the same set.
 *
 * Every name in hHostFunction is one php has too: the engine carries no internal
 * function of its own (PH7's extras are gone, since a name php leaves free is one a
 * program may declare -- WordPress's size_format(), the php-5 each() polyfill). A
 * name php has that this engine has not implemented is simply not here, and
 * shadowing it stays allowed -- that is the capability gap, not this. Re-check by
 * diffing the internal half of get_defined_functions() against the oracle's.
 */
PH7_PRIVATE int PH7_VmNameIsInternalFunc(ph7_vm *pVm,const char *zName,sxu32 nByte)
{
	return nByte > 0 && SyHashGet(&pVm->hHostFunction,(const void *)zName,nByte) != 0;
}
/*
 * disable_functions: take one internal function out of the tables a call, a
 * callable check and the declaration guard read -- the host table, or the user
 * table for one of the embedded-PHP builtins -- so it is undefined from here on
 * and a program may declare its own. A name php would not know (none at all, or
 * a user one) is left alone, as php's lookup of a missing key is.
 */
PH7_PRIVATE void PH7_VmDisableInternalFunc(ph7_vm *pVm,const char *zName,sxu32 nByte)
{
	SyHashEntry *pEntry;
	sxu32 n;
	if( nByte < 1 ){
		return;
	}
	/* php's table is keyed by the LOWER-CASE name and this lookup is exact, so
	 * `LCFIRST` finds nothing; the tables here fold case on their own. */
	for( n = 0 ; n < nByte ; ++n ){
		if( zName[n] >= 'A' && zName[n] <= 'Z' ){
			return;
		}
	}
	if( SyHashGet(&pVm->hHostFunction,(const void *)zName,nByte) ){
		char zBuf[256];
		if( nByte < sizeof(zBuf) ){
			SyMemcpy(zName,zBuf,nByte);
			zBuf[nByte] = 0;
			ph7_delete_function(pVm,zBuf);
		}
		return;
	}
	pEntry = SyHashGet(&pVm->hFunction,(const void *)zName,nByte);
	if( pEntry && (((ph7_vm_func *)pEntry->pUserData)->iFlags & VM_FUNC_INTERNAL) ){
		SyHashDeleteEntry2(pEntry);
		pVm->nCallableGen++;
	}
}
/*
 * Helper: Apply loadable filter to a class pointer.
 * Returns the first concrete (non-interface, non-abstract, non-trait) class
 * in the name collision chain, or NULL if none qualifies.
 */
static ph7_class * VmFilterLoadableClass(ph7_class *pClass,sxi32 iLoadable)
{
	sxi32 iSkip = PH7_CLASS_HIDDEN;
	if( iLoadable ){
		iSkip |= PH7_CLASS_INTERFACE|PH7_CLASS_ABSTRACT|PH7_CLASS_TRAIT;
	}
	while(pClass){
		if( (pClass->iFlags & iSkip) == 0 ){
			return pClass;
		}
		pClass = pClass->pNextName;
	}
	return 0;
}
/*
 * Trigger the autoload mechanism for a class that was not found.
 * Iterates through registered spl_autoload callbacks, calling each one
 * with the class name. After each callback, checks if the class is now
 * registered in the VM's class table.
 * Returns a pointer to the class on success, NULL on failure.
 * Uses hAutoloadActive to prevent infinite recursion.
 */
/* How many activations deep the VM is, exception bookkeeping frames not counted. */
static sxu32 VmAutoloadDepth(ph7_vm *pVm)
{
	VmFrame *pFrame;
	sxu32 nDepth = 0;
	for( pFrame = pVm->pFrame ; pFrame ; pFrame = pFrame->pParent ){
		if( (pFrame->iFlags & (VM_FRAME_EXCEPTION|VM_FRAME_CATCH)) == 0 ){
			nDepth++;
		}
	}
	return nDepth;
}
static ph7_class * VmTriggerAutoload(ph7_vm *pVm,const char *zName,sxu32 nByte,sxi32 iLoadable)
{
	VmAutoloadCB *pEntry;
	ph7_value sArg,sResult;
	SyString *pSavedTrace;
	SyHashEntry *pHashEntry;
	ph7_class *pClass;
	sxu32 n,nEntry;
	sxi32 rc;
	SyBlob sKey;
	nEntry = SySetUsed(&pVm->aAutoload);
	if( nEntry < 1 || pVm->bSyntaxCheck ){
		/* (a parse-only compile -- phl -l, TOKEN_PARSE -- asks no loader) */
		return 0;
	}
	for( n = 0 ; n < nByte ; ++n ){
		/* php's zend_is_valid_class_name: a name holding anything but label bytes
		 * and namespace separators (`new $s` over "../BUG") is no class any loader
		 * could declare, and is never handed to one */
		unsigned char c = (unsigned char)zName[n];
		if( !(c >= 0x80 || SyisAlphaNum(c) || c == '_' || c == '\\') ){
			return 0;
		}
	}
	/* Reentrancy guard: check if this class is already being autoloaded. Keyed
	 * case-INSENSITIVELY, as php's in-progress table is: a loader that asks
	 * class_exists() for its own class in another spelling is not called again. */
	SyBlobInit(&sKey,&pVm->sAllocator);
	SyBlobAppend(&sKey,(const void *)zName,nByte);
	for( n = 0 ; n < nByte ; ++n ){
		char *zK = (char *)SyBlobData(&sKey);
		if( zK[n] >= 'A' && zK[n] <= 'Z' ){
			zK[n] = (char)(zK[n] + ('a' - 'A'));
		}
	}
	{
		SyHashEntry *pActive = SyHashGet(&pVm->hAutoloadActive,SyBlobData(&sKey),nByte);
		if( pActive != 0 ){
			/* Already in progress -- while the loader's activation is still on the frame
			 * chain. A loader that THREW is not: the catch that took its exception runs
			 * at the throw site here, with the guard still registered, and php (whose
			 * stack is unwound by then) asks the loaders again. */
			if( VmAutoloadDepth(pVm) > (sxu32)SX_PTR_TO_INT(pActive->pUserData) ){
				SyBlobRelease(&sKey);
				return 0;
			}
			SyHashDeleteEntry2(pActive);
		}
	}
	if( pVm->nCbScreen > 0 && pVm->nCbMiss == nByte
	 && SyMemcmp(pVm->zCbMiss,SyBlobData(&sKey),nByte) == 0 ){
		SyBlobRelease(&sKey);
		return 0; /* (the screen already asked, and nothing loaded it) */
	}
	/* Mark this class as being autoloaded, at the frame depth the loaders are called from */
	SyHashInsert(&pVm->hAutoloadActive,SyBlobData(&sKey),nByte,SX_INT_TO_PTR(VmAutoloadDepth(pVm)));
	/* Prepare the class name argument */
	PH7_MemObjInit(pVm,&sArg);
	PH7_MemObjInit(pVm,&sResult);
	PH7_MemObjStringAppend(&sArg,zName,nByte);
	pClass = 0;
	/* The LIVE list, walked by bucket position as php's spl_perform_autoload does
	 * (PH7_VmAutoloadNextPos): a loader that registers another while it runs has
	 * the new one asked in this same pass, and one that unregisters leaves a hole
	 * the position steps over. */
	for( n = 0 ; ; n = PH7_VmAutoloadNextPos(pVm,n) ){
		ph7_value *apArg[1];
		ph7_value sCb;
		n = PH7_VmAutoloadValidPos(pVm,n);
		if( n >= SySetUsed(&pVm->aAutoload) ){
			break;
		}
		pEntry = (VmAutoloadCB *)SySetAt(&pVm->aAutoload,n);
		/* The call runs on a COPY: the loader may register another (the set
		 * grows and moves) or unregister itself (its record is released). */
		PH7_MemObjInit(pVm,&sCb);
		PH7_MemObjStore((pEntry->sInvoke.iFlags & MEMOBJ_OBJ) ? &pEntry->sInvoke : &pEntry->sCallback,&sCb);
		apArg[0] = &sArg;
		/* NOT PH7_VmCallUserFunction: that wrapper marks the dispatch as an internal
		 * function reaching for a callback, which binds the argument weakly. php's
		 * autoload call is the one such dispatch that is NOT weak -- it reads the
		 * strict_types of the code whose class reference triggered it, and says so in
		 * its own diagnostic ("called in <that file> on line <that line>"). An
		 * autoloader declaring anything but `string` therefore RAISES under a strict
		 * caller, where PHL coerced the class name (`bool $c` got true) and ran the
		 * loader on a value that no longer named anything. */
		/* ...but a builtin that asked for the class (class_exists(), is_a(), `new
		 * ReflectionClass`) is still a frame of php's trace, between the loader's and
		 * the caller's. Consume-once, so put back whatever a loader never reached. */
		pSavedTrace = pVm->pNativeTraceName;
		pVm->pNativeTraceName = PH7_VmReachingNativeName(pVm);
		{
			/* A constant expression that reached for a class (`const C = D::X`) has
			 * no frame of its own in the loader's trace: php's loader is called from
			 * the ACCESS that started the evaluation, at its line. */
			VmFrame *pInner = pVm->pFrame ? VmSkipExceptionFrames(pVm->pFrame) : 0;
			sxu32 nSavedSite = pVm->nConstExprSite, nSavedLine = pVm->nCurLine;
			if( pInner && pVm->nConstExprSite > 0
			 && pVm->aConstExprSite[pVm->nConstExprSite - 1].pFrame == (void *)pInner ){
				pVm->nCurLine = pVm->aConstExprSite[pVm->nConstExprSite - 1].nLine;
				pVm->nConstExprSite--;
			}
			rc = PH7_VmCallUserFunctionWithMap(pVm,&sCb,1,apArg,&sResult,0);
			PH7_MemObjRelease(&sCb);
			pVm->nConstExprSite = nSavedSite;
			pVm->nCurLine = nSavedLine;
		}
		pVm->pNativeTraceName = pSavedTrace;
		if( PH7_CALLBACK_UNWOUND(rc) ){
			/* The loader threw or exited: php stops the chain there, so no later
			 * loader is asked for a class the unwinding frame will never use. */
			break;
		}
		if( rc != SXRET_OK ){
			/* Callback could not be invoked — skip to next autoloader */
			continue;
		}
		/* Check if the class is now available */
		pHashEntry = SyHashGet(&pVm->hClass,(const void *)zName,nByte);
		if( pHashEntry ){
			pClass = VmFilterLoadableClass((ph7_class *)pHashEntry->pUserData,iLoadable);
			if( pClass ){
				break;
			}
		}
	}
	PH7_MemObjRelease(&sArg);
	PH7_MemObjRelease(&sResult);
	if( pClass == 0 && pVm->nCbScreen > 0 && nByte < sizeof(pVm->zCbMiss) ){
		SyMemcpy(SyBlobData(&sKey),pVm->zCbMiss,nByte);
		pVm->nCbMiss = nByte;
	}
	/* Remove reentrancy guard */
	SyHashDeleteEntry(&pVm->hAutoloadActive,SyBlobData(&sKey),nByte,0);
	SyBlobRelease(&sKey);
	return pClass;
}
/*
 * A class whose declaration is LINKING -- its parent, traits or interfaces being
 * autoloaded -- sits in php's class table unlinked, and a lookup of it answers
 * nothing without asking a loader (zend_lookup_class_ex): `new ReflectionClass(
 * A::class)` inside the loader asked for A's interface throws "Class "A" does not
 * exist". The in-progress guard says the same thing to every loader below this
 * frame. Answers whether this call took the name (it may already be in progress:
 * a loader for A itself is what is declaring it), which is what the release needs.
 */
PH7_PRIVATE char * PH7_VmAutoloadHoldLinking(ph7_vm *pVm,const char *zName,sxu32 nByte)
{
	char *zKey;
	sxu32 n;
	if( nByte == 0 ){
		return 0;
	}
	/* (the table keeps the key's POINTER: it lives until the release) */
	zKey = (char *)SyMemBackendAlloc(&pVm->sAllocator,nByte);
	if( zKey == 0 ){
		return 0;
	}
	for( n = 0 ; n < nByte ; ++n ){
		char c = zName[n];
		zKey[n] = (c >= 'A' && c <= 'Z') ? (char)(c + ('a' - 'A')) : c;
	}
	if( SyHashGet(&pVm->hAutoloadActive,zKey,nByte) != 0
	 || SyHashInsert(&pVm->hAutoloadActive,zKey,nByte,SX_INT_TO_PTR(VmAutoloadDepth(pVm))) != SXRET_OK ){
		SyMemBackendFree(&pVm->sAllocator,zKey);
		return 0;
	}
	return zKey;
}
PH7_PRIVATE void PH7_VmAutoloadReleaseLinking(ph7_vm *pVm,char *zKey,sxu32 nByte)
{
	SyHashEntry *pEntry = SyHashGet(&pVm->hAutoloadActive,zKey,nByte);
	if( pEntry && pEntry->pKey == (const void *)zKey ){
		SyHashDeleteEntry2(pEntry);
	}
	SyMemBackendFree(&pVm->sAllocator,zKey);
}
/*
 * A NUL-terminated copy of a name, kept for the VM's life and shared by every
 * caller asking for the same bytes: what a stack marker can point at when the
 * name it carries was computed at run time (a variable-variable deferred as a
 * call argument) and the value holding it is about to be released. 0 on OOM.
 */
PH7_PRIVATE const char * PH7_VmInternName(ph7_vm *pVm,const char *zName,sxu32 nByte)
{
	SyHashEntry *pEntry;
	char *zCopy;
	if( nByte == 0 ){
		return "";
	}
	pEntry = SyHashGet(&pVm->hInternName,zName,nByte);
	if( pEntry ){
		return (const char *)pEntry->pUserData;
	}
	zCopy = SyMemBackendStrDup(&pVm->sAllocator,zName,nByte);
	if( zCopy == 0 ){
		return 0;
	}
	if( SyHashInsert(&pVm->hInternName,zCopy,nByte,zCopy) != SXRET_OK ){
		SyMemBackendFree(&pVm->sAllocator,zCopy);
		return 0;
	}
	return zCopy;
}
/*
 * Trigger autoload for external callers (e.g. class_exists).
 * Same as VmTriggerAutoload but exposed as PH7_PRIVATE.
 */
PH7_PRIVATE ph7_class * PH7_VmTriggerAutoload(ph7_vm *pVm,const char *zName,sxu32 nByte,sxi32 iLoadable)
{
	return VmTriggerAutoload(pVm,zName,nByte,iLoadable);
}
/*
 * php: a leading '\' anchors a class/interface/trait/enum name to the global
 * namespace root. A stored name never carries one (the compiler qualifies to
 * "Foo\Bar", and a top-level class stores as "Foo"), so strip EXACTLY ONE
 * leading backslash before a hClass lookup — only one, since a literal
 * "\\Foo" names a non-global "\Foo" php also fails to find. Stripping a
 * lookup key is universally safe: no stored key begins with '\', so it can
 * only turn a failing lookup into a match, never break an existing one.
 * Shared by PH7_VmExtractClass (the central resolver — string `new`,
 * is_a/is_subclass_of/method_exists via PH7_VmExtractClassFromValue,
 * enum_exists via VmExtractEnumClass, instanceof over a string) and the
 * *_exists()/class_alias() builtins that hash hClass directly.
 */
PH7_PRIVATE void PH7_VmClassNameAnchor(const char **pzName,sxu32 *pnByte)
{
	if( *pnByte > 0 && (*pzName)[0] == '\\' ){
		(*pzName)++;
		(*pnByte)--;
	}
}
/*
 * Check if the given name refer to an installed class.
 * Return a pointer to that class on success. NULL on failure.
 */
PH7_PRIVATE ph7_class * PH7_VmExtractClass(
	ph7_vm *pVm,        /* Target VM */
	const char *zName,  /* Name of the target class */
	sxu32 nByte,        /* zName length */
	sxi32 iLoadable,    /* TRUE to return only loadable class
						 * [i.e: no abstract classes or interfaces]
						 */
	sxi32 iNest         /* Nesting level (Not used) */
	)
{
	SyHashEntry *pEntry;
	ph7_class *pClass;
	SXUNUSED(iNest);
	/* Exact class lookup.
	 * Static names are already namespace-qualified by the compiler.
	 * Dynamic names (from variables) use exact match only, matching PHP behavior.
	 * A dynamic name may carry a leading '\' (the global-namespace anchor) — strip
	 * one so "\Foo" resolves to the stored "Foo" (php-exact; see the helper above). */
	PH7_VmClassNameAnchor(&zName,&nByte);
	/* An empty stripped name names no class: neither a truly empty "" nor a lone
	 * "\" is looked up or handed to the autoloader (php 8.5.11, GH-23232). */
	if( nByte < 1 ){
		return 0;
	}
	pEntry = PH7_VmClassEntry(pVm,zName,nByte);
	if( pEntry == 0 ){
		/* Class not found in hash table — try autoload before giving up */
		return VmTriggerAutoload(pVm,zName,nByte,iLoadable);
	}
	pClass = (ph7_class *)pEntry->pUserData;
	return VmFilterLoadableClass(pClass,iLoadable);
}
/*
 * PH7_VmExtractClass without the autoloader: php's ZEND_FETCH_CLASS_NO_AUTOLOAD,
 * which every RELATION question asks -- `instanceof`, a type declaration's class
 * check, the class argument of is_a() and is_subclass_of(). Nothing can be an
 * instance of a class that is not loaded yet, so the answer is the same either way;
 * what the autoloader would add is a call php never makes.
 */
PH7_PRIVATE ph7_class * PH7_VmLookupClass(ph7_vm *pVm,const char *zName,sxu32 nByte)
{
	SyHashEntry *pEntry;
	PH7_VmClassNameAnchor(&zName,&nByte);
	if( nByte < 1 ){
		return 0;
	}
	pEntry = PH7_VmClassEntry(pVm,zName,nByte);
	return pEntry ? VmFilterLoadableClass((ph7_class *)pEntry->pUserData,FALSE) : 0;
}
/*
 * Reference Table Implementation
 * Status: stable <chm@symisc.net>
 * Intro
 *  The implementation of the reference mechanism in the PH7 engine
 *  differ greatly from the one used by the zend engine. That is,
 *  the reference implementation is consistent,solid and it's
 *  behavior resemble the C++ reference mechanism.
 *  Refer to the official for more information on this powerful
 *  extension.
 */
/*
 * ---------------------------------------------------------------------------
 * The reference table.
 *
 * One TAGGED WORD per memory-object slot (pVm->apRefObj[nIdx]; see VM_REF_TAG_*
 * in ph7int.h for the five shapes). The table answers one question -- who still
 * holds this slot -- and that answer decides when a value is freed, so every
 * accessor below is asked BY SLOT INDEX: a slot whose answer fits in its word has
 * no record for a caller to hold on to.
 *
 * A record (VmRefObj) is the fallback for the answers a word cannot carry: two or
 * more names, two or more nodes, or a pin standing beside a named holder.
 * ---------------------------------------------------------------------------
 */
/* The word for a slot the table has been grown to cover; 0 otherwise. */
static void * VmRefWord(ph7_vm *pVm,sxu32 nIdx)
{
	if( nIdx >= pVm->nRefSize ){
		return 0;
	}
	return pVm->apRefObj[nIdx];
}
/*
 * Grow the table to cover a slot. Doubling keeps the growth amortized and, unlike
 * the hash table this replaced, nothing has to be MOVED: the cells that exist keep
 * their index, so the copy is one memcpy and the tail is zeroed.
 */
static sxi32 VmRefTableGrow(ph7_vm *pVm,sxu32 nIdx)
{
	void **apNew;
	sxu32 nNew;
	if( nIdx < pVm->nRefSize ){
		return SXRET_OK;
	}
	nNew = pVm->nRefSize ? pVm->nRefSize : 0x10;
	while( nIdx >= nNew ){
		nNew <<= 1;
	}
	apNew = (void **)SyMemBackendAlloc(&pVm->sAllocator,sizeof(void *) * nNew);
	if( apNew == 0 ){
		return SXERR_MEM;
	}
	if( pVm->nRefSize > 0 ){
		SyMemcpy((const void *)pVm->apRefObj,(void *)apNew,pVm->nRefSize * sizeof(void *));
	}
	SyZero((void *)&apNew[pVm->nRefSize],(nNew - pVm->nRefSize) * sizeof(void *));
	SyMemBackendFree(&pVm->sAllocator,pVm->apRefObj);
	pVm->apRefObj = apNew;
	pVm->nRefSize = nNew;
	return SXRET_OK;
}
/*
 * Store a word. The ONE place nRefUsed moves: it counts FILLED CELLS, so a cell
 * that goes from one shape to another (a name dropped to a bare mark, a word
 * promoted to a record) does not move it. The caller must already have grown the
 * table -- this cannot fail, which is what lets the callers below commit a state
 * change and a holder in the same breath.
 */
static void VmRefWordSet(ph7_vm *pVm,sxu32 nIdx,void *pWord)
{
	void *pOld = pVm->apRefObj[nIdx];
	if( pOld == 0 && pWord != 0 ){
		pVm->nRefUsed++;
	}else if( pOld != 0 && pWord == 0 ){
		pVm->nRefUsed--;
	}
	pVm->apRefObj[nIdx] = pWord;
}
/* A holder pointer carried in a word, with its tag taken back off. */
#define VM_REF_UNTAG(W,T) ((void *)&((char *)(W))[-(T)])
/*
 * May this pointer be tagged? The pool allocator keeps every chunk 8-aligned (the
 * C library's own alignment, a SyMemBlock that is a multiple of 8, and a
 * pointer-sized SyMemHeader -- see the alignment note on sxmem.c's OS methods), so
 * this is true everywhere it is asked -- but a word whose low bits are not free
 * would read back as another shape entirely, so the question is asked rather than
 * assumed and a stray pointer simply takes the record path.
 */
static int VmRefTaggable(void *pPtr)
{
	return pPtr != 0 && (SX_PTR_TO_INT(pPtr) & VM_REF_TAG_MASK) == 0;
}
/* Build a MARK word out of a pin count and the flags. */
static void * VmRefMarkWord(sxu32 nPin,sxi32 iFlags)
{
	int iWord = VM_REF_TAG_MARK;
	if( iFlags & VM_REF_IDX_KEEP ){
		iWord |= VM_REF_MARK_KEEP;
	}
	if( iFlags & VM_REF_VEC_HOLD ){
		iWord |= VM_REF_MARK_VEC;
	}
	iWord |= (int)(nPin * VM_REF_MARK_PIN);
	return SX_INT_TO_PTR(iWord);
}
static sxu32 VmRefMarkPin(void *pWord)
{
	return ((sxu32)SX_PTR_TO_INT(pWord)) / VM_REF_MARK_PIN;
}
static int VmRefMarkKeep(void *pWord)
{
	return (SX_PTR_TO_INT(pWord) & VM_REF_MARK_KEEP) != 0;
}
static int VmRefMarkVec(void *pWord)
{
	return (SX_PTR_TO_INT(pWord) & VM_REF_MARK_VEC) != 0;
}
/* A MARK word rewritten from an old one keeps the old one's vector hold: that holder
 * is not the rewriting door's to give back. */
#define VmRefMarkWithVec(W,OLD) SX_INT_TO_PTR(SX_PTR_TO_INT(W) | (SX_PTR_TO_INT(OLD) & VM_REF_MARK_VEC))
/*
 * Allocate a new reference record.
 *
 * Reached only by a slot whose holders will not fit in its word -- two names, two
 * nodes, or a pin beside a named holder. It used to be allocated for EVERY variable
 * a frame binds and EVERY element an array inserts, which made its size the engine's
 * per-value memory overhead.
 */
static VmRefObj * VmNewRefObj(ph7_vm *pVm,sxu32 nIdx)
{
	VmRefObj *pRef;
	pRef = (VmRefObj *)SyMemBackendPoolAlloc(&pVm->sAllocator,sizeof(VmRefObj));
	if( pRef == 0 ){
		return 0;
	}
	/* Zero the structure */
	SyZero(pRef,sizeof(VmRefObj));
	pRef->nIdx = nIdx;
	return pRef;
}
/*
 * The spill sets of a record that has just been given a second holder, created on
 * demand. NULL on OOM, in which case the caller drops the row -- the same
 * degradation SySetPut's own failure already produced.
 */
static VmRefSpill * VmRefSpillGet(ph7_vm *pVm,VmRefObj *pRef)
{
	VmRefSpill *pSpill;
	if( pRef->pSpill ){
		return pRef->pSpill;
	}
	pSpill = (VmRefSpill *)SyMemBackendPoolAlloc(&pVm->sAllocator,sizeof(VmRefSpill));
	if( pSpill == 0 ){
		return 0;
	}
	SySetInit(&pSpill->aReference,&pVm->sAllocator,sizeof(SyHashEntry *));
	SySetInit(&pSpill->aArrEntries,&pVm->sAllocator,sizeof(ph7_hashmap_node *));
	pRef->pSpill = pSpill;
	return pSpill;
}
/*
 * File one holder on a record, ignoring a name that is already on it -- a name can be
 * RE-BOUND to the same slot any number of times, and a table that only ever grew made
 * both the install and the holder count O(rows).
 */
static sxu32 VmRefEntryCount(VmRefObj *pRef);
static void VmRefAddEntry(ph7_vm *pVm,VmRefObj *pRef,SyHashEntry *pEntry)
{
	VmRefSpill *pSpill;
	SyHashEntry **apEntry;
	sxu32 n, nFree = SXU32_HIGH;
	if( pRef->pEntry0 == pEntry ){
		return;
	}
	if( pRef->pEntry0 == 0 ){
		pRef->pEntry0 = pEntry;
		if( VmRefEntryCount(pRef) > 1 || pRef->nPin > 0 || (pRef->iFlags & VM_REF_IDX_KEEP) ){
			/* (a name on a slot something else keeps -- a property's own slot --
			 * is the second holder too: `$r = &$o->p`) */
			pRef->iFlags |= VM_REF_WAS_SHARED;
		}
		return;
	}
	pRef->iFlags |= VM_REF_WAS_SHARED;
	pSpill = VmRefSpillGet(&(*pVm),pRef);
	if( pSpill == 0 ){
		return;
	}
	apEntry = (SyHashEntry **)SySetBasePtr(&pSpill->aReference);
	for( n = 0 ; n < SySetUsed(&pSpill->aReference) ; ++n ){
		if( apEntry[n] == pEntry ){
			return; /* already recorded: never file one holder twice */
		}
		if( apEntry[n] == 0 && nFree == SXU32_HIGH ){
			nFree = n; /* a row a dead holder left behind */
		}
	}
	if( nFree != SXU32_HIGH ){
		apEntry[nFree] = pEntry;
	}else{
		SySetPut(&pSpill->aReference,(const void *)&pEntry);
	}
}
static void VmRefAddNode(ph7_vm *pVm,VmRefObj *pRef,ph7_hashmap_node *pNode)
{
	VmRefSpill *pSpill;
	ph7_hashmap_node **apNode;
	sxu32 n, nFree = SXU32_HIGH;
	if( pRef->pNode0 == pNode ){
		return;
	}
	if( pRef->pNode0 == 0 ){
		pRef->pNode0 = pNode;
		return;
	}
	pSpill = VmRefSpillGet(&(*pVm),pRef);
	if( pSpill == 0 ){
		return;
	}
	apNode = (ph7_hashmap_node **)SySetBasePtr(&pSpill->aArrEntries);
	for( n = 0 ; n < SySetUsed(&pSpill->aArrEntries) ; ++n ){
		if( apNode[n] == pNode ){
			return;
		}
		if( apNode[n] == 0 && nFree == SXU32_HIGH ){
			nFree = n;
		}
	}
	if( nFree != SXU32_HIGH ){
		apNode[nFree] = pNode;
	}else{
		SySetPut(&pSpill->aArrEntries,(const void *)&pNode);
	}
}
/*
 * Drop one holder from a record. Every row that names it goes, inline or spilled:
 * the table has never promised a holder appears once, and the count below reads
 * whatever is left.
 */
static void VmRefDropEntry(VmRefObj *pRef,SyHashEntry *pEntry)
{
	if( pRef->pEntry0 == pEntry ){
		pRef->pEntry0 = 0;
	}
	if( pRef->pSpill ){
		SyHashEntry **apEntry = (SyHashEntry **)SySetBasePtr(&pRef->pSpill->aReference);
		sxu32 n;
		for( n = 0 ; n < SySetUsed(&pRef->pSpill->aReference) ; ++n ){
			if( apEntry[n] == pEntry ){
				apEntry[n] = 0;
			}
		}
	}
}
static void VmRefDropNode(VmRefObj *pRef,ph7_hashmap_node *pNode)
{
	if( pRef->pNode0 == pNode ){
		pRef->pNode0 = 0;
	}
	if( pRef->pSpill ){
		ph7_hashmap_node **apNode = (ph7_hashmap_node **)SySetBasePtr(&pRef->pSpill->aArrEntries);
		sxu32 n;
		for( n = 0 ; n < SySetUsed(&pRef->pSpill->aArrEntries) ; ++n ){
			if( apNode[n] == pNode ){
				apNode[n] = 0;
			}
		}
	}
}
/*
 * How many LIVE holders of each kind a RECORD still carries. A node counts only while
 * it still points HERE -- a slot index travels through the free list, so a record can
 * outlive the node that filed the row.
 */
static sxu32 VmRefEntryCount(VmRefObj *pRef)
{
	sxu32 n, nLive = pRef->pEntry0 ? 1 : 0;
	if( pRef->pSpill ){
		SyHashEntry **apEntry = (SyHashEntry **)SySetBasePtr(&pRef->pSpill->aReference);
		for( n = 0 ; n < SySetUsed(&pRef->pSpill->aReference) ; ++n ){
			if( apEntry[n] ){
				nLive++;
			}
		}
	}
	return nLive;
}
static sxu32 VmRefNodeCount(VmRefObj *pRef,sxu32 nIdx)
{
	sxu32 n, nLive = (pRef->pNode0 && pRef->pNode0->nValIdx == nIdx) ? 1 : 0;
	if( pRef->pSpill ){
		ph7_hashmap_node **apNode = (ph7_hashmap_node **)SySetBasePtr(&pRef->pSpill->aArrEntries);
		for( n = 0 ; n < SySetUsed(&pRef->pSpill->aArrEntries) ; ++n ){
			if( apNode[n] && apNode[n]->nValIdx == nIdx ){
				nLive++;
			}
		}
	}
	return nLive;
}
/*
 * The RECORD behind a slot, or 0 when the slot's answer is in its word (which,
 * unlike the old VmRefObjExtract, does NOT mean the slot is unheld). Nothing
 * outside this section may hold one: every question is asked by index below.
 */
static VmRefObj * VmRefFull(ph7_vm *pVm,sxu32 nIdx)
{
	void *pWord = VmRefWord(&(*pVm),nIdx);
	if( pWord == 0 || VM_REF_TAGOF(pWord) != VM_REF_TAG_FULL ){
		return 0;
	}
	return (VmRefObj *)pWord;
}
/*
 * Promote whatever a slot has into a real record, creating one if the slot has
 * nothing yet. 0 on OOM (the table cannot be grown, or the record cannot be
 * allocated), which every caller degrades to "the slot records nothing", exactly
 * as a failed install always has.
 */
static VmRefObj * VmRefMaterialize(ph7_vm *pVm,sxu32 nIdx)
{
	void *pWord;
	VmRefObj *pRef;
	int iTag;
	if( VmRefTableGrow(&(*pVm),nIdx) != SXRET_OK ){
		return 0;
	}
	pWord = pVm->apRefObj[nIdx];
	iTag = pWord ? VM_REF_TAGOF(pWord) : VM_REF_TAG_MARK;
	if( pWord != 0 && iTag == VM_REF_TAG_FULL ){
		return (VmRefObj *)pWord;
	}
	pRef = VmNewRefObj(&(*pVm),nIdx);
	if( pRef == 0 ){
		return 0;
	}
	if( pWord != 0 ){
		switch( iTag ){
		case VM_REF_TAG_NAME:
			pRef->pEntry0 = (SyHashEntry *)VM_REF_UNTAG(pWord,VM_REF_TAG_NAME);
			break;
		case VM_REF_TAG_NODE:
			pRef->pNode0 = (ph7_hashmap_node *)VM_REF_UNTAG(pWord,VM_REF_TAG_NODE);
			break;
		default: /* VM_REF_TAG_MARK */
			pRef->nPin = VmRefMarkPin(pWord);
			pRef->iFlags = (VmRefMarkKeep(pWord) ? VM_REF_IDX_KEEP : 0)
				| (VmRefMarkVec(pWord) ? VM_REF_VEC_HOLD : 0);
			break;
		}
	}
	VmRefWordSet(&(*pVm),nIdx,(void *)pRef);
	return pRef;
}
/*
 * ---------------------------------------------------------------------------
 * The questions, all asked by slot index.
 * ---------------------------------------------------------------------------
 */
/* Has anything ever been registered against this slot? A slot that answers NO has
 * never been in the table at all, which is what keeps it out of the free pool. */
PH7_PRIVATE int PH7_VmSlotRegistered(ph7_vm *pVm,sxu32 nIdx)
{
	if( nIdx == SXU32_HIGH ){
		return 0;
	}
	return VmRefWord(&(*pVm),nIdx) != 0;
}
/*
 * The BARE MARK -- the one word that decides a slot's whole teardown by itself.
 *
 * VM_REF_TAG_MARK with nothing above the tag means "registered, held by nothing,
 * pinned by nothing", which is what a dropped holder leaves behind and therefore
 * what an array element's slot looks like once its node has been unlinked. For
 * that word all three of the questions below are already answered -- registered
 * yes, keep no, holders none -- and PH7_VmSlotUnlink has nothing to unlink but the
 * cell itself, so this empties it and says it did.
 *
 * A throwaway counter build over the ecosystem gate's phpcs step (built with the
 * counter, read once, then reverted) says it is not an edge case:
 * 22,831,962 of the 23,016,949 slots PH7_VmReleaseUnheldSlot is handed carry
 * exactly this word -- 99.20% -- and none of them carry a name or a node. The
 * teardown of one of those used to ask the same cell seven separate loads across
 * eight out-of-line calls.
 *
 * It cannot be confused with a real holder: a name or a node word is a pointer the
 * allocator has kept 4-aligned, tagged with 1 or 2, so its low two bits are never
 * 3; a record pointer's are 0; and a mark carrying a pin or a keep has bits set
 * above the tag. Only the bare mark is the integer 3.
 */
PH7_PRIVATE int PH7_VmSlotDropIfBare(ph7_vm *pVm,sxu32 nIdx)
{
	if( nIdx >= pVm->nRefSize
	 || SX_PTR_TO_INT(pVm->apRefObj[nIdx]) != VM_REF_TAG_MARK ){
		return 0;
	}
	VmRefWordSet(&(*pVm),nIdx,0);
	return 1;
}
/* The names bound to the slot. */
PH7_PRIVATE sxu32 PH7_VmSlotEntryCount(ph7_vm *pVm,sxu32 nIdx)
{
	void *pWord;
	if( nIdx == SXU32_HIGH ){
		return 0;
	}
	pWord = VmRefWord(&(*pVm),nIdx);
	if( pWord == 0 ){
		return 0;
	}
	switch( VM_REF_TAGOF(pWord) ){
	case VM_REF_TAG_NAME: return 1;
	case VM_REF_TAG_NODE: /* fall through */
	case VM_REF_TAG_MARK: return 0;
	default:              return VmRefEntryCount((VmRefObj *)pWord);
	}
}
/* The array nodes still pointing HERE -- a node that has moved on does not count. */
PH7_PRIVATE sxu32 PH7_VmSlotNodeCount(ph7_vm *pVm,sxu32 nIdx)
{
	void *pWord;
	if( nIdx == SXU32_HIGH ){
		return 0;
	}
	pWord = VmRefWord(&(*pVm),nIdx);
	if( pWord == 0 ){
		return 0;
	}
	switch( VM_REF_TAGOF(pWord) ){
	case VM_REF_TAG_NODE: {
		ph7_hashmap_node *pNode = (ph7_hashmap_node *)VM_REF_UNTAG(pWord,VM_REF_TAG_NODE);
		return pNode->nValIdx == nIdx ? 1 : 0;
	}
	case VM_REF_TAG_NAME: /* fall through */
	case VM_REF_TAG_MARK: return 0;
	default:              return VmRefNodeCount((VmRefObj *)pWord,nIdx);
	}
}
/* The counted pins (a reference-bound property, one per binding). */
PH7_PRIVATE sxu32 PH7_VmSlotPinCount(ph7_vm *pVm,sxu32 nIdx)
{
	void *pWord;
	if( nIdx == SXU32_HIGH ){
		return 0;
	}
	pWord = VmRefWord(&(*pVm),nIdx);
	if( pWord == 0 ){
		return 0;
	}
	if( VM_REF_TAGOF(pWord) == VM_REF_TAG_MARK ){
		return VmRefMarkPin(pWord);
	}
	if( VM_REF_TAGOF(pWord) == VM_REF_TAG_FULL ){
		return ((VmRefObj *)pWord)->nPin;
	}
	return 0;
}
/* The permanent pin (VM_REF_IDX_KEEP): a use(&$x) capture, a static, an enum case,
 * and the hold a declared property has on its own value slot. */
PH7_PRIVATE int PH7_VmSlotKeepPinned(ph7_vm *pVm,sxu32 nIdx)
{
	void *pWord;
	if( nIdx == SXU32_HIGH ){
		return 0;
	}
	pWord = VmRefWord(&(*pVm),nIdx);
	if( pWord == 0 ){
		return 0;
	}
	if( VM_REF_TAGOF(pWord) == VM_REF_TAG_MARK ){
		return VmRefMarkKeep(pWord);
	}
	if( VM_REF_TAGOF(pWord) == VM_REF_TAG_FULL ){
		return (((VmRefObj *)pWord)->iFlags & VM_REF_IDX_KEEP) != 0;
	}
	return 0;
}
/*
 * Is pNode the FIRST node filed against this slot, and the only live one? The cycle
 * collector's "is this element held by its own array and nothing else" test; the
 * first-filed row is the one an ordinary insert leaves, so any other answer means
 * somebody else is pointing at the same slot.
 */
PH7_PRIVATE int PH7_VmSlotSoleNodeIs(ph7_vm *pVm,sxu32 nIdx,ph7_hashmap_node *pNode)
{
	void *pWord;
	if( nIdx == SXU32_HIGH ){
		return 0;
	}
	pWord = VmRefWord(&(*pVm),nIdx);
	if( pWord == 0 ){
		return 0;
	}
	if( VM_REF_TAGOF(pWord) == VM_REF_TAG_NODE ){
		return VM_REF_UNTAG(pWord,VM_REF_TAG_NODE) == (void *)pNode
			&& pNode->nValIdx == nIdx;
	}
	if( VM_REF_TAGOF(pWord) == VM_REF_TAG_FULL ){
		VmRefObj *pRef = (VmRefObj *)pWord;
		return pRef->pNode0 == pNode && VmRefNodeCount(pRef,nIdx) == 1;
	}
	return 0;
}
/*
 * How many LIVE holders still refer to a memory-object slot: the symbol-table
 * names bound to it plus the array nodes pointing at it, plus the holders the
 * table cannot name. php refcounts a reference set and keeps the VALUE alive
 * while any holder remains, so this is the count every "may I release this
 * slot?" decision asks for.
 */
PH7_PRIVATE sxu32 PH7_VmSlotHolderCount(ph7_vm *pVm,sxu32 nIdx)
{
	void *pWord;
	sxu32 nLive = 0;
	if( nIdx == SXU32_HIGH ){
		return 0;
	}
	pWord = VmRefWord(&(*pVm),nIdx);
	if( pWord == 0 ){
		return 0;
	}
	switch( VM_REF_TAGOF(pWord) ){
	case VM_REF_TAG_NAME:
		return 1;
	case VM_REF_TAG_NODE: {
		ph7_hashmap_node *pNode = (ph7_hashmap_node *)VM_REF_UNTAG(pWord,VM_REF_TAG_NODE);
		return pNode->nValIdx == nIdx ? 1 : 0;
	}
	case VM_REF_TAG_MARK: {
		sxu32 nPin = VmRefMarkPin(pWord);
		sxu32 nVec = VmRefMarkVec(pWord) ? 1 : 0; /* a vector element's own hold */
		if( nPin > 0 ){
			return nPin + nVec;
		}
		/* A permanent pin -- a `use (&$x)` capture, a static, an enum case. It is the
		 * reason the slot is alive, so it counts as a holder: `$o->p = &$a[0]` leaves
		 * that element a reference for as long as the property aliases it, exactly as
		 * php's refcount does. */
		return (VmRefMarkKeep(pWord) ? 1 : 0) + nVec;
	}
	default: {
		VmRefObj *pRef = (VmRefObj *)pWord;
		if( pRef->iFlags & VM_REF_VEC_HOLD ){
			nLive++;
		}
		if( pRef->nPin > 0 ){
			nLive += pRef->nPin;
			if( pRef->iFlags & VM_REF_OWNER_KEEP ){
				nLive++; /* ...and the owner's own hold under them */
			}
		}else if( pRef->iFlags & VM_REF_IDX_KEEP ){
			nLive++;
		}
		nLive += VmRefEntryCount(pRef);
		nLive += VmRefNodeCount(pRef,nIdx);
		return nLive;
	}
	}
}
/*
 * Does this slot's holder count include the OWNER's own hold?
 *
 * A property's slot is installed in the reference table with a permanent pin
 * (VM_REF_IDX_KEEP) when the property was created dynamically or re-created after
 * unset(), with a COUNTED pin when the property was BOUND to somebody else's slot
 * (`$o->p =& $x`), and with nothing at all when it came straight from the class
 * declaration. PH7_VmSlotHolderCount counts those pins as holders, so a renderer
 * asking "is this value a REFERENCE" has to subtract the one hold that is the
 * property itself -- an array ELEMENT, which is its own first holder in the table,
 * asks the same question with a threshold of two.
 */
/* Was the slot ever shared by two holders -- php's sticky IS_REFERENCE? */
PH7_PRIVATE int PH7_VmSlotWasShared(ph7_vm *pVm,sxu32 nIdx)
{
	VmRefObj *pRef;
	if( nIdx == SXU32_HIGH ){
		return 0;
	}
	pRef = VmRefFull(&(*pVm),nIdx);
	return pRef != 0 && (pRef->iFlags & VM_REF_WAS_SHARED) != 0;
}
PH7_PRIVATE int PH7_VmSlotSelfPinned(ph7_vm *pVm,sxu32 nIdx)
{
	return PH7_VmSlotPinCount(&(*pVm),nIdx) > 0 || PH7_VmSlotKeepPinned(&(*pVm),nIdx);
}
/*
 * Delete every holder a slot has and empty its cell.
 *
 * Each row is cleared BEFORE the call that acts on it: unlinking a node runs the
 * value's release, which can re-enter this table for the same slot, and a row still
 * filled when that happens is a holder being handed out twice. The base pointer is
 * re-read per row for the same reason -- a re-entrant install may have grown the set
 * out from under it.
 */
PH7_PRIVATE void PH7_VmSlotUnlink(ph7_vm *pVm,sxu32 nIdx)
{
	VmRefSpill *pSpill;
	VmRefObj *pRef;
	void *pWord;
	sxu32 n;
	pWord = VmRefWord(&(*pVm),nIdx);
	if( pWord == 0 ){
		return;
	}
	/* Empty the cell first: everything below can re-enter the table for this slot. */
	VmRefWordSet(&(*pVm),nIdx,0);
	switch( VM_REF_TAGOF(pWord) ){
	case VM_REF_TAG_NAME:
		SyHashDeleteEntry2((SyHashEntry *)VM_REF_UNTAG(pWord,VM_REF_TAG_NAME));
		return;
	case VM_REF_TAG_NODE:
		PH7_HashmapUnlinkNode((ph7_hashmap_node *)VM_REF_UNTAG(pWord,VM_REF_TAG_NODE),FALSE);
		return;
	case VM_REF_TAG_MARK:
		return; /* pins and flags name nothing to delete */
	default:
		break;
	}
	pRef = (VmRefObj *)pWord;
	if( pRef->pEntry0 ){
		SyHashEntry *pEntry = pRef->pEntry0;
		pRef->pEntry0 = 0;
		SyHashDeleteEntry2(pEntry);
	}
	if( pRef->pNode0 ){
		ph7_hashmap_node *pNode = pRef->pNode0;
		pRef->pNode0 = 0;
		PH7_HashmapUnlinkNode(pNode,FALSE);
	}
	pSpill = pRef->pSpill;
	if( pSpill ){
		for( n = 0 ; n < SySetUsed(&pSpill->aReference) ; n++ ){
			SyHashEntry **apEntry = (SyHashEntry **)SySetBasePtr(&pSpill->aReference);
			SyHashEntry *pEntry = apEntry[n];
			if( pEntry ){
				apEntry[n] = 0;
				SyHashDeleteEntry2(pEntry);
			}
		}
		for(n = 0 ; n < SySetUsed(&pSpill->aArrEntries) ; ++n ){
			ph7_hashmap_node **apNode = (ph7_hashmap_node **)SySetBasePtr(&pSpill->aArrEntries);
			ph7_hashmap_node *pNode = apNode[n];
			if( pNode ){
				apNode[n] = 0;
				PH7_HashmapUnlinkNode(pNode,FALSE);
			}
		}
		SySetRelease(&pRef->pSpill->aReference);
		SySetRelease(&pRef->pSpill->aArrEntries);
		SyMemBackendPoolFree(&pVm->sAllocator,pRef->pSpill);
		pRef->pSpill = 0;
	}
	SyMemBackendPoolFree(&pVm->sAllocator,pRef);
}
/*
 * Install a memory object [i.e: a variable] in the reference table.
 *
 * iFlags is applied only when the slot has NOTHING registered against it yet; a slot
 * already in the table keeps the flags it has (VmPinMemObjSlot is the door that adds
 * one). That has always been the rule -- it is now spelled out because the word for a
 * fresh slot is chosen from it.
 *
 * The implementation of the reference mechanism in the PH7 engine differ greatly from
 * the one used by the zend engine. That is, the reference implementation is
 * consistent,solid and it's behavior resemble the C++ reference mechanism.
 */
PH7_PRIVATE sxi32 PH7_VmRefObjInstall(
	ph7_vm *pVm,                 /* Target VM */
	sxu32 nIdx,                  /* Memory object index in the global object pool */
	SyHashEntry *pEntry,         /* Hash entry of this object */
	ph7_hashmap_node *pMapEntry, /* != NULL if the memory object is an array entry */
	sxi32 iFlags                 /* Control flags */
	)
{
	VmFrame *pFrame;
	VmRefObj *pRef;
	void *pWord;
	/* Cover the slot up front: everything below commits without a way to fail, and a
	 * table that cannot be grown records nothing at all -- the same degradation a
	 * failed record allocation has always produced. */
	if( VmRefTableGrow(&(*pVm),nIdx) != SXRET_OK ){
		return SXERR_MEM;
	}
	pFrame = VmSkipExceptionFrames(pVm->pFrame);
	if( pFrame->pParent != 0 && pEntry ){
		VmSlot sRef;
		/* Local frame,record referenced entry so that it can
		 * be deleted when we leave this frame.
		 */
		sRef.nIdx = nIdx;
		sRef.pUserData = pEntry;
		if( SXRET_OK != SySetPut(&pFrame->sRef,(const void *)&sRef)) {
			pEntry = 0; /* Do not record this entry */
		}
	}
	pWord = pVm->apRefObj[nIdx];
	if( pWord == 0 ){
		/* A slot nothing has claimed yet. This is the common case by three orders of
		 * magnitude, and every shape of it fits in the word. */
		if( iFlags == 0 && pEntry != 0 && pMapEntry == 0 && VmRefTaggable(pEntry) ){
			VmRefWordSet(&(*pVm),nIdx,(void *)&((char *)pEntry)[VM_REF_TAG_NAME]);
			return SXRET_OK;
		}
		if( iFlags == 0 && pMapEntry != 0 && pEntry == 0 && VmRefTaggable(pMapEntry) ){
			VmRefWordSet(&(*pVm),nIdx,(void *)&((char *)pMapEntry)[VM_REF_TAG_NODE]);
			return SXRET_OK;
		}
		if( pEntry == 0 && pMapEntry == 0 && (iFlags & ~VM_REF_IDX_KEEP) == 0 ){
			/* A pin with no named holder -- every declared property's own hold on its
			 * value slot -- and the empty registration a dropped holder leaves behind. */
			VmRefWordSet(&(*pVm),nIdx,VmRefMarkWord(0,iFlags));
			return SXRET_OK;
		}
	}else{
		switch( VM_REF_TAGOF(pWord) ){
		case VM_REF_TAG_NAME:
			/* A name RE-BOUND to the slot it already names changes nothing, which is
			 * the frame-local variable written to in a loop. */
			if( pMapEntry == 0
			 && (pEntry == 0 || VM_REF_UNTAG(pWord,VM_REF_TAG_NAME) == (void *)pEntry) ){
				return SXRET_OK;
			}
			break;
		case VM_REF_TAG_NODE:
			if( pEntry == 0
			 && (pMapEntry == 0 || VM_REF_UNTAG(pWord,VM_REF_TAG_NODE) == (void *)pMapEntry) ){
				return SXRET_OK;
			}
			break;
		case VM_REF_TAG_MARK:
			if( pEntry == 0 && pMapEntry == 0 ){
				return SXRET_OK; /* iFlags is ignored on a slot already registered */
			}
			if( SX_PTR_TO_INT(pWord) == VM_REF_TAG_MARK ){
				/* A bare mark says "registered, held by nothing"; a holder on top of it
				 * says exactly what the pointer words say. */
				if( pMapEntry == 0 && VmRefTaggable(pEntry) ){
					VmRefWordSet(&(*pVm),nIdx,(void *)&((char *)pEntry)[VM_REF_TAG_NAME]);
					return SXRET_OK;
				}
				if( pEntry == 0 && VmRefTaggable(pMapEntry) ){
					VmRefWordSet(&(*pVm),nIdx,(void *)&((char *)pMapEntry)[VM_REF_TAG_NODE]);
					return SXRET_OK;
				}
			}
			break;
		default:
			break;
		}
	}
	/* More than one word can say. */
	pRef = VmRefMaterialize(&(*pVm),nIdx);
	if( pRef == 0 ){
		return SXERR_MEM;
	}
	if( pWord == 0 ){
		pRef->iFlags = iFlags;
	}
	if( pEntry ){
		/* The name bound to this slot */
		VmRefAddEntry(&(*pVm),pRef,pEntry);
	}
	if( pMapEntry ){
		/* The hashmap node [i.e: Array entry] pointing at it */
		VmRefAddNode(&(*pVm),pRef,pMapEntry);
	}
	return SXRET_OK;
}
/*
 * Remove a memory object [i.e: a variable] from the reference table.
 *
 * The slot stays REGISTERED with no holders (a bare mark) rather than leaving the
 * table: that is what still returns the index to the free pool when the value goes.
 */
PH7_PRIVATE sxi32 PH7_VmRefObjRemove(
	ph7_vm *pVm,                 /* Target VM */
	sxu32 nIdx,                  /* Memory object index in the global object pool */
	SyHashEntry *pEntry,         /* Hash entry of this object */
	ph7_hashmap_node *pMapEntry  /* != NULL if the memory object is an array entry */
	)
{
	VmRefObj *pRef;
	void *pWord;
	pWord = VmRefWord(&(*pVm),nIdx);
	if( pWord == 0 ){
		/* Not such entry */
		return SXERR_NOTFOUND;
	}
	switch( VM_REF_TAGOF(pWord) ){
	case VM_REF_TAG_NAME:
		if( pEntry != 0 && VM_REF_UNTAG(pWord,VM_REF_TAG_NAME) == (void *)pEntry ){
			VmRefWordSet(&(*pVm),nIdx,VmRefMarkWord(0,0));
		}
		return SXRET_OK;
	case VM_REF_TAG_NODE:
		if( pMapEntry != 0 && VM_REF_UNTAG(pWord,VM_REF_TAG_NODE) == (void *)pMapEntry ){
			VmRefWordSet(&(*pVm),nIdx,VmRefMarkWord(0,0));
		}
		return SXRET_OK;
	case VM_REF_TAG_MARK:
		return SXRET_OK; /* nothing named to drop */
	default:
		break;
	}
	pRef = (VmRefObj *)pWord;
	/* Remove the desired entry */
	if( pEntry ){
		VmRefDropEntry(pRef,pEntry);
	}
	if( pMapEntry ){
		VmRefDropNode(pRef,pMapEntry);
	}
	return SXRET_OK;
}
/*
 * Pin a slot past its frame: a `use (&$x)` capture, a static, an enum case, a
 * reference-bound property. A pin is a holder the table cannot NAME.
 */
PH7_PRIVATE void VmPinMemObjSlot(ph7_vm *pVm,sxu32 nIdx)
{
	void *pWord;
	VmRefObj *pRef;
	VmDropFrameLocalSlot(&(*pVm),nIdx);
	pWord = VmRefWord(&(*pVm),nIdx);
	if( pWord != 0 && VM_REF_TAGOF(pWord) == VM_REF_TAG_MARK ){
		VmRefWordSet(&(*pVm),nIdx,VmRefMarkWithVec(VmRefMarkWord(VmRefMarkPin(pWord),VM_REF_IDX_KEEP),pWord));
		return;
	}
	if( pWord == 0 ){
		/* No record yet -- a pin on a slot nothing refers to was silently a NO-OP, so the
		 * slot stayed releasable and (since a pin is a holder) nothing counted it. */
		PH7_VmRefObjInstall(&(*pVm),nIdx,0,0,VM_REF_IDX_KEEP);
		return;
	}
	pRef = VmRefMaterialize(&(*pVm),nIdx);
	if( pRef ){
		pRef->iFlags |= VM_REF_IDX_KEEP;
	}
}
/*
 * A pin that can be GIVEN BACK: a reference-bound property (`$o->p =& $x`) holds the slot
 * only while the property does. The permanent pins (a `use (&$x)` capture, a static, an
 * enum case) stay on VmPinMemObjSlot, which never counts down.
 */
PH7_PRIVATE void VmPinMemObjSlotCounted(ph7_vm *pVm,sxu32 nIdx)
{
	void *pWord;
	VmRefObj *pRef;
	pWord = VmRefWord(&(*pVm),nIdx);
	if( pWord != 0 && PH7_VmSlotKeepPinned(&(*pVm),nIdx) ){
		/* A PERMANENT pin (a static, an enum case) is KEEP with no count. A
		 * counted pin on top of it would be given back later and take the KEEP
		 * with it -- `static $s; ... use (&$s)` lost the static's value when the
		 * closure went. It holds the slot for good already: nothing to count. */
		sxu32 nPin = VM_REF_TAGOF(pWord) == VM_REF_TAG_MARK ? VmRefMarkPin(pWord)
			: (VmRefFull(&(*pVm),nIdx) ? VmRefFull(&(*pVm),nIdx)->nPin : 0);
		if( nPin == 0 ){
			/* ...so the count goes on TOP of it, the owner's hold kept beside it
			 * (VM_REF_OWNER_KEEP): giving the pin back must not take the static's
			 * value, and the owner's release must not free a slot this holder
			 * still uses (`$q->p =& $o->p; unset($o);`). It IS a second holder
			 * (`$o->a = &$o->b`, `C::$r = &C::$s`): the slot is a reference from
			 * here on, as php's stays. */
			pRef = VmRefMaterialize(&(*pVm),nIdx);
			if( pRef ){
				pRef->iFlags |= VM_REF_OWNER_KEEP|VM_REF_IDX_KEEP|VM_REF_WAS_SHARED;
				pRef->nPin = 1;
			}
			return;
		}
	}
	VmPinMemObjSlot(&(*pVm),nIdx);
	pWord = VmRefWord(&(*pVm),nIdx);
	if( pWord != 0 && VM_REF_TAGOF(pWord) == VM_REF_TAG_MARK ){
		sxu32 nPin = VmRefMarkPin(pWord);
		if( nPin < VM_REF_MARK_PINMAX ){
			VmRefWordSet(&(*pVm),nIdx,VmRefMarkWithVec(VmRefMarkWord(nPin + 1,VM_REF_IDX_KEEP),pWord));
			return;
		}
	}
	pRef = VmRefFull(&(*pVm),nIdx);
	if( pRef == 0 && pWord != 0 ){
		pRef = VmRefMaterialize(&(*pVm),nIdx);
	}
	if( pRef ){
		pRef->nPin++;
		if( VmRefEntryCount(pRef) > 0 ){
			pRef->iFlags |= VM_REF_WAS_SHARED;
		}
	}
}
/*
 * Give back a counted pin. The slot goes when it was the last holder -- without this the
 * value a released property was pinning stayed alive for the rest of the script (the pin
 * used to be a flag, so nothing could tell one holder from two).
 */
PH7_PRIVATE void VmUnpinMemObjSlot(ph7_vm *pVm,sxu32 nIdx)
{
	void *pWord = VmRefWord(&(*pVm),nIdx);
	VmRefObj *pRef;
	if( pWord == 0 ){
		return;
	}
	if( VM_REF_TAGOF(pWord) == VM_REF_TAG_MARK ){
		sxu32 nPin = VmRefMarkPin(pWord);
		if( nPin < 1 ){
			return;
		}
		nPin--;
		VmRefWordSet(&(*pVm),nIdx,VmRefMarkWithVec(VmRefMarkWord(nPin,nPin < 1 ? 0 : VM_REF_IDX_KEEP),pWord));
		if( nPin < 1 ){
			PH7_VmReleaseUnheldSlot(&(*pVm),nIdx);
		}
		return;
	}
	pRef = VmRefFull(&(*pVm),nIdx);
	if( pRef == 0 || pRef->nPin < 1 ){
		return;
	}
	pRef->nPin--;
	if( pRef->nPin < 1 && (pRef->iFlags & VM_REF_OWNER_KEEP) == 0 ){
		pRef->iFlags &= ~VM_REF_IDX_KEEP;
		PH7_VmReleaseUnheldSlot(&(*pVm),nIdx);
	}
}
/*
 * A slot a pin took out of its frame's teardown (VmPinMemObjSlot drops it from
 * sLocal) and whose last pin is now gone, while a NAME in a live frame still holds
 * it: hand it back to that frame, so it goes when the frame does -- as php's value
 * goes with the last reference. Without this a `use (&$x)` closure that died
 * before its frame left $x's value alive to the end of the script.
 */
PH7_PRIVATE void PH7_VmSlotReadopt(ph7_vm *pVm,sxu32 nIdx)
{
	VmFrame *pFrame;
	if( nIdx == SXU32_HIGH || !PH7_VmSlotRegistered(&(*pVm),nIdx)
	 || PH7_VmSlotKeepPinned(&(*pVm),nIdx) || PH7_VmSlotHolderCount(&(*pVm),nIdx) < 1 ){
		return;
	}
	for( pFrame = pVm->pFrame ; pFrame ; pFrame = pFrame->pParent ){
		SyHashEntry *pEntry;
		if( pFrame->pParent == 0 ){
			break;   /* the global frame's variables go with the script */
		}
		for( pEntry = SyHashFirstEntry(&pFrame->hVar) ; pEntry ; pEntry = SyHashEntryNext(pEntry) ){
			if( (sxu32)SX_PTR_TO_INT(pEntry->pUserData) == nIdx ){
				VmSlot *aSlot = (VmSlot *)SySetBasePtr(&pFrame->sLocal);
				VmSlot sSlot;
				sxu32 n;
				for( n = 0 ; n < SySetUsed(&pFrame->sLocal) ; ++n ){
					if( aSlot[n].nIdx == nIdx ){
						return;   /* never left it */
					}
				}
				sSlot.nIdx = nIdx;
				sSlot.pUserData = 0;
				SySetPut(&pFrame->sLocal,(const void *)&sSlot);
				return;
			}
		}
	}
}
/*
 * Give up the OWNER's own hold on a slot, and say whether anybody else still has one.
 *
 * A property that is released -- with its object, or by `unset($o->p)` -- used to
 * take its VALUE SLOT with it unconditionally, which is right only while the
 * property is the one thing naming it. php's refcount keeps the value alive for
 * whoever else holds a reference to it (`$r =& $o->p; unset($o->p);` leaves $r
 * holding the value, and `$a[] =& $o->p` leaves the element), where unlinking the
 * slot here dropped the array element and left the VARIABLE undefined.
 *
 * Returns TRUE when the caller must NOT free the slot. The owner's own hold is the
 * permanent pin a dynamically created / re-created property carries; a declared one
 * holds nothing at all, so there is nothing to give back for it.
 */
PH7_PRIVATE int PH7_VmSlotDropOwnerHold(ph7_vm *pVm,sxu32 nIdx)
{
	void *pWord;
	VmRefObj *pRef;
	if( nIdx == SXU32_HIGH ){
		return 0;
	}
	pWord = VmRefWord(&(*pVm),nIdx);
	if( pWord == 0 ){
		return 0;
	}
	if( VM_REF_TAGOF(pWord) == VM_REF_TAG_MARK ){
		if( VmRefMarkPin(pWord) == 0 ){
			VmRefWordSet(&(*pVm),nIdx,VmRefMarkWithVec(VmRefMarkWord(0,0),pWord));
		}
	}else if( VM_REF_TAGOF(pWord) == VM_REF_TAG_FULL ){
		pRef = (VmRefObj *)pWord;
		pRef->iFlags &= ~VM_REF_OWNER_KEEP;
		if( pRef->nPin == 0 ){
			pRef->iFlags &= ~VM_REF_IDX_KEEP;
		}
	}
	/* A word carrying a name or a node has no pin to give back; its holder is the
	 * one the count below reports. */
	return PH7_VmSlotHolderCount(&(*pVm),nIdx) > 0;
}
/*
 * A property becomes the SOURCE of a reference (`$r =& $o->p`, `foreach ($o->p as
 * &$v)`): its hold on its own value slot is the owner's permanent one, which the
 * table already counts -- a counted pin on top of it would be a second hold the
 * property never gives back as such. A slot without it yet gets it. The slot is a
 * reference from here on, as php's stays.
 */
PH7_PRIVATE void PH7_VmPinRefSource(ph7_vm *pVm,sxu32 nIdx)
{
	VmRefObj *pRef;
	if( nIdx == SXU32_HIGH ){
		return;
	}
	if( !PH7_VmSlotKeepPinned(&(*pVm),nIdx) ){
		VmPinMemObjSlot(&(*pVm),nIdx);
	}
	pRef = VmRefMaterialize(&(*pVm),nIdx);
	if( pRef ){
		pRef->iFlags |= VM_REF_WAS_SHARED;
	}
}
/*
 * A property lets go of the slot it holds -- released, unset, or re-bound. BOUND to
 * somebody else's slot it holds a counted pin, given back; the SOURCE of a reference
 * holds its own slot as the owner, so that hold goes, and the slot with it unless a
 * reference to it is still alive.
 */
PH7_PRIVATE void PH7_VmAttrDropSlotHold(ph7_vm *pVm,sxi32 iState,sxu32 nIdx)
{
	if( iState & VM_CLASS_ATTR_REFBOUND ){
		VmUnpinMemObjSlot(&(*pVm),nIdx);
	}else if( !PH7_VmSlotDropOwnerHold(&(*pVm),nIdx) ){
		PH7_VmUnsetMemObj(&(*pVm),nIdx,TRUE);
	}
}
/*
 * Release a slot whose last holder just went away. A no-op while anything still
 * holds it (php frees the value with the last reference, not with the first one
 * to die) and for a slot deliberately pinned past its frame (VM_REF_IDX_KEEP:
 * `use (&$x)` captures, statics, reference-bound properties).
 */
PH7_PRIVATE void PH7_VmReleaseUnheldSlot(ph7_vm *pVm,sxu32 nIdx)
{
	if( nIdx == SXU32_HIGH ){
		return;
	}
	if( nIdx < pVm->nRefSize
	 && SX_PTR_TO_INT(pVm->apRefObj[nIdx]) == VM_REF_TAG_MARK ){
		/* A bare mark (PH7_VmSlotDropIfBare): registered, unpinned, unheld. The three
		 * calls below would load this same word three more times to say so, and this
		 * is 99.2% of the door. Fall through to the release. */
	}else if( PH7_VmSlotRegistered(&(*pVm),nIdx) ){
		if( PH7_VmSlotKeepPinned(&(*pVm),nIdx) ){
			return; /* pinned past its frame — its holder is not in the table */
		}
		if( PH7_VmSlotHolderCount(&(*pVm),nIdx) > 0 ){
			return; /* somebody still holds it */
		}
	}
	/* Nothing registered at all means nothing was ever recorded against the slot,
	 * which is the same answer as a count of zero — release it (this is what every
	 * caller did unconditionally before the holder rule). */
	PH7_VmUnsetMemObj(&(*pVm),nIdx,FALSE);
	/* The slot is back in the free pool; drop its stale local-teardown entry so a
	 * later reuse of the index is not double-freed (see VmDropFrameLocalSlot). */
	VmDropFrameLocalSlot(&(*pVm),nIdx);
}
/*
 * The slot of an element an array keeps in its VECTOR form (hashmap.c), where no node
 * exists to be the holder a NODE word names. The map's hold is its own kind of holder
 * instead (VM_REF_VEC_HOLD): the table counts it -- PH7_VmSlotHolderCount answers 1
 * for it, what the node word would have answered -- and anything that binds to the
 * slot later binds beside it. It is deliberately NOT a pin: a door that asks whether
 * a slot is pinned for good (a by-reference return, a closure's capture) must still
 * take its own hold on an element, which goes when its array does.
 */
#define VM_REF_VEC_WORD (VM_REF_TAG_MARK|VM_REF_MARK_VEC)
PH7_PRIVATE void PH7_VmSlotVecHold(ph7_vm *pVm,sxu32 nIdx)
{
	VmRefObj *pRef;
	void *pWord;
	if( VmRefTableGrow(&(*pVm),nIdx) != SXRET_OK ){
		return;
	}
	pWord = pVm->apRefObj[nIdx];
	if( pWord == 0 ){
		/* A freshly reserved slot: its cell is always empty */
		VmRefWordSet(&(*pVm),nIdx,SX_INT_TO_PTR(VM_REF_VEC_WORD));
		return;
	}
	if( VM_REF_TAGOF(pWord) == VM_REF_TAG_MARK ){
		VmRefWordSet(&(*pVm),nIdx,SX_INT_TO_PTR(SX_PTR_TO_INT(pWord) | VM_REF_MARK_VEC));
		return;
	}
	pRef = VmRefMaterialize(&(*pVm),nIdx);
	if( pRef ){
		pRef->iFlags |= VM_REF_VEC_HOLD;
	}
}
/* Does a vector element hold the slot? */
PH7_PRIVATE int PH7_VmSlotVecHeld(ph7_vm *pVm,sxu32 nIdx)
{
	void *pWord;
	if( nIdx == SXU32_HIGH ){
		return 0;
	}
	pWord = VmRefWord(&(*pVm),nIdx);
	if( pWord == 0 ){
		return 0;
	}
	if( VM_REF_TAGOF(pWord) == VM_REF_TAG_MARK ){
		return VmRefMarkVec(pWord);
	}
	if( VM_REF_TAGOF(pWord) == VM_REF_TAG_FULL ){
		return (((VmRefObj *)pWord)->iFlags & VM_REF_VEC_HOLD) != 0;
	}
	return 0;
}
/* ...and nothing else does: no name, no node, no pin (the collector's "owned"). */
PH7_PRIVATE int PH7_VmSlotVecSole(ph7_vm *pVm,sxu32 nIdx)
{
	return nIdx < pVm->nRefSize && SX_PTR_TO_INT(pVm->apRefObj[nIdx]) == VM_REF_VEC_WORD;
}
/* The vector element lets go of the slot (the slot itself is the caller's business). */
static void VmSlotVecDrop(ph7_vm *pVm,sxu32 nIdx)
{
	void *pWord = VmRefWord(&(*pVm),nIdx);
	if( pWord == 0 ){
		return;
	}
	if( VM_REF_TAGOF(pWord) == VM_REF_TAG_MARK ){
		VmRefWordSet(&(*pVm),nIdx,SX_INT_TO_PTR(SX_PTR_TO_INT(pWord) & ~VM_REF_MARK_VEC));
	}else if( VM_REF_TAGOF(pWord) == VM_REF_TAG_FULL ){
		((VmRefObj *)pWord)->iFlags &= ~VM_REF_VEC_HOLD;
	}
}
/* ...the vector turns into nodes: pNode takes over the element's hold. */
PH7_PRIVATE void PH7_VmSlotVecToNode(ph7_vm *pVm,sxu32 nIdx,ph7_hashmap_node *pNode)
{
	if( nIdx < pVm->nRefSize && SX_PTR_TO_INT(pVm->apRefObj[nIdx]) == VM_REF_VEC_WORD ){
		VmRefWordSet(&(*pVm),nIdx,0); /* held by the map alone: the node is all it needs */
	}else{
		VmSlotVecDrop(&(*pVm),nIdx);
	}
	PH7_VmRefObjInstall(&(*pVm),nIdx,0,pNode,0);
}
/* ...the vector lets the element go: the value goes with it unless somebody else
 * still holds the slot (PH7_HashmapUnlinkNode explains why that must be honoured). */
PH7_PRIVATE void PH7_VmSlotVecRelease(ph7_vm *pVm,sxu32 nIdx)
{
	VmSlotVecDrop(&(*pVm),nIdx);
	if( PH7_VmSlotHolderCount(&(*pVm),nIdx) > 0 || PH7_VmSlotKeepPinned(&(*pVm),nIdx) ){
		return;
	}
	PH7_VmUnsetMemObj(&(*pVm),nIdx,TRUE);
	VmDropFrameLocalSlot(&(*pVm),nIdx);
}
/*
 * Drop a frame's record of "this NAME refers to this slot" (sRef), used when the name
 * stops referring to it — a rebind, or an unset of the name. The rows are otherwise only
 * consumed at frame exit, so a name re-bound (or re-created) in a loop files one per step
 * and the set is pure growth; they are also pointers to a symbol-table entry that unset()
 * frees, which the teardown would later compare against a live entry at the same address.
 */
PH7_PRIVATE void VmDropFrameRefEntry(ph7_vm *pVm,sxu32 nIdx,SyHashEntry *pEntry)
{
	VmFrame *pFrame;
	for( pFrame = pVm->pFrame ; pFrame ; pFrame = pFrame->pParent ){
		VmSlot *aSlot = (VmSlot *)SySetBasePtr(&pFrame->sRef);
		sxu32 n = 0;
		while( n < SySetUsed(&pFrame->sRef) ){
			if( aSlot[n].nIdx == nIdx && aSlot[n].pUserData == (void *)pEntry ){
				/* Swap-remove: teardown order over sRef is immaterial. Re-test the
				 * same index — it now holds the row swapped in from the tail. */
				aSlot[n] = aSlot[SySetUsed(&pFrame->sRef)-1];
				(void)SySetPop(&pFrame->sRef);
				continue;
			}
			n++;
		}
	}
}
/*
 * Is this the name of an ENGINE temporary rather than a variable the program wrote?
 *
 * The compiler parks a step's value in a synthetic local when a construct's target
 * cannot be installed by name — foreach's list()/[...] destructuring and its
 * non-name `as` targets. php has no such variable at all (its temporaries live in
 * compiled slots), so these must not surface as locals: they were showing up in
 * get_defined_vars() and, at file scope, in $GLOBALS. The bracketed spelling is
 * what makes the name unwritable in source, so it is also what identifies it here.
 */
PH7_PRIVATE int PH7_VmVarNameIsInternal(const char *zName,sxu32 nByte)
{
	return nByte > 0 && zName[0] == '[';
}
/*
 * Bind a NAME to an existing slot, creating the symbol-table entry when the name is
 * new and RE-BINDING it when it is not. This is what a by-reference `foreach` does to
 * its value variable on every step, and it goes through the reference table like any
 * other alias: a binding that is not registered there is not a HOLDER, so the element
 * it aliases did not count as referenced (no `&` in var_dump, and an array COPY quietly
 * stopped sharing it) and nothing kept its value alive when the array let go.
 */
PH7_PRIVATE void PH7_VmBindVarSlot(ph7_vm *pVm,VmFrame *pFrame,const char *zName,sxu32 nByte,
	sxu32 nIdx)
{
	SyHashEntry *pEntry = SyHashGet(&pFrame->hVar,(const void *)zName,nByte);
	if( pEntry ){
		PH7_VmRebindVarSlot(&(*pVm),pFrame,pEntry,zName,nByte,nIdx);
		return;
	}
	if( SXRET_OK != SyHashInsert(&pFrame->hVar,(const void *)zName,nByte,SX_INT_TO_PTR(nIdx)) ){
		return;
	}
	/* The name may already be memoized against the slot it had before this frame
	 * installed it -- a by-reference `foreach` re-binds its value variable on every
	 * step, and the first step is an INSERT. */
	VmVarMemoFlush(pFrame);
	if( pFrame->pParent == 0 && !PH7_VmVarNameIsInternal(zName,nByte) ){
		/* A global is also an entry of the $GLOBALS view */
		VmHashmapRefInsert(pVm->pGlobal,zName,nByte,nIdx);
	}
	PH7_VmRefObjInstall(&(*pVm),nIdx,SyHashLastEntry(&pFrame->hVar),0,0);
}
/*
 * Point an EXISTING symbol-table entry at another slot — php's `=&` on a name that
 * is already bound (`$y = 2; $y = &$x;`, `$r = &$a[$k]` a second time round a loop,
 * a by-ref parameter re-bound inside the callee). php drops the name's old binding,
 * releasing its value when nothing else holds it, and aliases the new slot; PH7
 * refused the whole statement with `Referenced variable name '%z' already exists`
 * and left the OLD binding standing, so every later write through the name went to
 * the wrong variable.
 *
 * The entry's ADDRESS is deliberately reused rather than deleted and re-inserted:
 * the frame's sRef teardown set records that pointer, and the reference table
 * compares it by identity.
 */
PH7_PRIVATE void PH7_VmRebindVarSlot(
	ph7_vm *pVm,          /* Target VM */
	VmFrame *pFrame,      /* Frame owning the symbol-table entry */
	SyHashEntry *pEntry,  /* The existing name binding */
	const char *zName,    /* Variable name */
	sxu32 nByte,          /* Name length */
	sxu32 nIdx            /* Slot the name must alias from now on */
	)
{
	sxu32 nOld = (sxu32)SX_PTR_TO_INT(pEntry->pUserData);
	if( nOld == nIdx ){
		/* Already this slot: `$r = &$x` twice over is a no-op, not a rebind */
		return;
	}
	/* This name now means another slot; every memo this frame holds goes. */
	VmVarMemoFlush(pFrame);
	/* Forget this name in the old slot's reference record, and in the frame's own
	 * "release this reference at exit" set */
	PH7_VmRefObjRemove(&(*pVm),nOld,pEntry,0);
	VmDropFrameRefEntry(&(*pVm),nOld,pEntry);
	pEntry->pUserData = SX_INT_TO_PTR(nIdx);
	if( pFrame->pParent == 0 ){
		/* A global is ALSO a $GLOBALS entry pointing at the old slot; re-point that node.
		 * Done against the node directly rather than through VmHashmapRefInsert, whose
		 * ph7_value key allocates a blob on every call — this runs once per step of a
		 * global-scope `foreach ($a as &$v)`. */
		ph7_hashmap_node *pGlobalNode = 0;
		if( SXRET_OK == HashmapLookupBlobKey(pVm->pGlobal,(const void *)zName,nByte,&pGlobalNode)
		 && pGlobalNode ){
			if( pGlobalNode->nValIdx != nIdx ){
				PH7_VmRefObjRemove(&(*pVm),pGlobalNode->nValIdx,0,pGlobalNode);
				pGlobalNode->nValIdx = nIdx;
				PH7_VmRefObjInstall(&(*pVm),nIdx,0,pGlobalNode,0);
			}
		}else{
			/* No node under that exact blob key (a numeric name is filed as an INT key) */
			VmHashmapRefInsert(pVm->pGlobal,zName,nByte,nIdx);
		}
	}
	PH7_VmRefObjInstall(&(*pVm),nIdx,pEntry,0,0);
	/* The old value dies with its last holder — and only then */
	PH7_VmReleaseUnheldSlot(&(*pVm),nOld);
}
/*
 * Is there a SCHEME at the front of this name, and how long is it?
 *
 * php reads one only at the START, and only as a URL scheme: a run of
 * [A-Za-z0-9+.-] at least TWO characters long, followed immediately by "://".
 * PHL used to hunt for the first "://" ANYWHERE in the name and then trim
 * whitespace off whatever preceded it, which made four ordinary FILENAMES into
 * URLs: " php://memory" and "php ://memory" opened the memory stream php opens
 * a file called that, "./sub://z" and "a b://c" were looked up as schemes
 * "./sub" and "a b". The two-character minimum is php's, and it is what keeps a
 * Windows drive letter ("C://tmp") a path rather than a "C" scheme.
 */
static int VmUrlScheme(const char *zIn,int nByte,int *pnScheme)
{
	int i = 0;
	while( i < nByte ){
		int c = zIn[i];
		if( (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
		 || c == '+' || c == '-' || c == '.' ){
			i++;
			continue;
		}
		break;
	}
	/* php also accepts a scheme with NOTHING after it ("zzz://" is an unknown
	 * wrapper, not a file called "zzz://"), which the old scan refused. */
	if( i > 1 && i + 2 < nByte && zIn[i] == ':' && zIn[i+1] == '/' && zIn[i+2] == '/' ){
		*pnScheme = i;
		return 1;
	}
	return 0;
}
/*
 * The same question from outside vm.c: how long is the scheme, or 0 for a name
 * that has none. stream_resolve_include_path() asks it to decide whether a name
 * is walkable at all.
 */
PH7_PRIVATE int PH7_VmUrlSchemeLen(const char *zIn,int nByte)
{
	int nScheme = 0;
	if( zIn == 0 ){
		return 0;
	}
	if( nByte < 0 ){
		nByte = (int)SyStrlen(zIn);
	}
	return VmUrlScheme(zIn,nByte,&nScheme) ? nScheme : 0;
}
/*
 * The bytes the FILE wrapper is handed for a file:// URL.
 *
 * A file:// URL has an AUTHORITY, and php only accepts two of them: an empty
 * one and `localhost` (case-insensitively, and only with its slash). Anything
 * else is a remote host it refuses to reach -- where PHL stripped exactly
 * "file://" and opened whatever was left, so `file://tmp/passwd` silently read
 * the RELATIVE path tmp/passwd. What survives the strip is the LAST slash of
 * the leading run, so `file:////x` is /x, `file://localhost//x` is /x, and
 * `file://` on its own is the root directory.
 *
 * Returns 0 for an authority php will not reach; the caller answers "no
 * wrapper", as php does.
 */
static int VmFileUrlPath(const char *zIn,int nByte,int nScheme,const char **pzPath)
{
	static const char zLocal[] = "file://localhost/";
	const char *zPath = &zIn[nScheme+1]; /* the first slash of "://" */
	const char *zEnd = &zIn[nByte];
	if( nScheme + 3 < nByte && zIn[nScheme+3] != '/'
#ifdef __WINNT__
	 /* php's own Windows allowance: `file://C:/x` is a DRIVE, not a host. */
	 && !(nScheme + 4 < nByte && zIn[nScheme+4] == ':')
#endif
	){
		if( nByte < (int)sizeof(zLocal)-1
		 || SyStrnicmp(zIn,zLocal,(sxu32)sizeof(zLocal)-1) != 0 ){
			return 0; /* a host this build (and php) will not fetch from */
		}
		zPath = &zIn[nScheme+3+sizeof("localhost")-1];
	}
	while( &zPath[1] < zEnd && zPath[1] == '/' ){
		zPath++;
	}
#ifdef __WINNT__
	/* php's locate_url_wrapper keeps that last slash only when no DRIVE
	 * follows it: file:///C:/x and file://localhost/C:/x both open C:/x. It
	 * was the stat family alone that knew this, so fopen() of any file:// url
	 * with a drive opened "/C:/x" and failed. */
	if( &zPath[3] <= zEnd && zPath[0] == '/' && zPath[2] == ':' ){
		zPath++;
	}
#endif
	*pzPath = zPath;
	return 1;
}
/*
 * The same rule for the VFS side, which stats and unlinks a name without ever
 * going through a stream device. It carried a second, shorter copy of the
 * strip -- no slash-run collapse and nothing for a bare `file://` -- so
 * `is_dir('file://')` was false where php names the root. A host this build
 * will not reach is handed back UNCHANGED: the syscall then fails on a name
 * that is not a path, which is the FALSE php answers for it.
 */
PH7_PRIVATE const char * PH7_VmFileUrlLocalPath(const char *zPath)
{
	const char *zOut;
	int nByte,nScheme = 0;
	if( zPath == 0 ){
		return zPath;
	}
	nByte = (int)SyStrlen(zPath);
	if( !VmUrlScheme(zPath,nByte,&nScheme)
	 || nScheme != (int)sizeof("file")-1
	 || SyStrnicmp(zPath,"file",sizeof("file")-1) != 0 ){
		return zPath;
	}
	if( !VmFileUrlPath(zPath,nByte,nScheme,&zOut) ){
		return zPath;
	}
	return zOut;
}
#if !defined(PH7_DISABLE_BUILTIN_FUNC) || !defined(PH7_DISABLE_DISK_IO)
/*
 * Has a script taken this device out of service with stream_wrapper_unregister()?
 */
PH7_PRIVATE int PH7_VmStreamDeviceSuppressed(ph7_vm *pVm,const ph7_io_stream *pStream)
{
	const ph7_io_stream **apOff = (const ph7_io_stream **)SySetBasePtr(&pVm->aSuppressedIo);
	sxu32 n;
	for( n = 0 ; n < SySetUsed(&pVm->aSuppressedIo) ; n++ ){
		if( apOff[n] == pStream ){
			return 1;
		}
	}
	return 0;
}
/*
 * The device currently answering to a scheme name, or NULL. The scan runs to
 * the END rather than stopping at the first hit: once a built-in has been
 * unregistered a userland wrapper can be registered under the same name, both
 * sit in the list, and the LIVE one is the later of the two.
 */
PH7_PRIVATE ph7_io_stream * PH7_VmFindStreamDevice(ph7_vm *pVm,const char *zName,int nName)
{
	ph7_io_stream **apStream = (ph7_io_stream **)SySetBasePtr(&pVm->aIOstream);
	ph7_io_stream *pHit = 0;
	sxu32 n,nEntry = SySetUsed(&pVm->aIOstream);
	if( nName < 0 ){
		nName = (int)SyStrlen(zName);
	}
	/* php's php_stream_locate_url_wrapper(): the name AS WRITTEN first, and only
	 * when nothing is registered under it, the name lowercased -- so a protocol a
	 * script registered as `WW` answers `WW://` alone, and `Ww://` reaches `ww`.
	 * Every built-in is registered lowercase, which makes the second pass the
	 * case-insensitive match it always was for them. The LIVE entry is the last. */
	for( n = 0 ; n < nEntry ; n++ ){
		ph7_io_stream *pStream = apStream[n];
		if( (int)SyStrlen(pStream->zName) != nName
		 || SyMemcmp(pStream->zName,zName,(sxu32)nName) != 0 ){
			continue;
		}
		if( PH7_VmStreamDeviceSuppressed(pVm,pStream) ){
			continue;
		}
		pHit = pStream;
	}
	if( pHit ){
		return pHit;
	}
	for( n = 0 ; n < nEntry ; n++ ){
		ph7_io_stream *pStream = apStream[n];
		int i;
		if( (int)SyStrlen(pStream->zName) != nName ){
			continue;
		}
		for( i = 0 ; i < nName ; i++ ){
			if( pStream->zName[i] != (char)SyToLower(zName[i]) ){
				break;
			}
		}
		if( i < nName || PH7_VmStreamDeviceSuppressed(pVm,pStream) ){
			continue;
		}
		pHit = pStream;
	}
	return pHit;
}
/*
 * Is this scheme one the build HAS but the script has switched off? php words
 * that differently from a scheme nothing was ever registered under -- but only
 * for file://, whose plain-files fallback is the branch that reports it.
 */
PH7_PRIVATE int PH7_VmStreamSchemeDisabled(ph7_vm *pVm,const char *zName,int nName)
{
	ph7_io_stream **apStream = (ph7_io_stream **)SySetBasePtr(&pVm->aIOstream);
	sxu32 n,nEntry = SySetUsed(&pVm->aIOstream);
	int bSeen = 0;
	if( nName < 0 ){
		nName = (int)SyStrlen(zName);
	}
	for( n = 0 ; n < nEntry ; n++ ){
		ph7_io_stream *pStream = apStream[n];
		if( (int)SyStrlen(pStream->zName) != nName
		 || SyStrnicmp(pStream->zName,zName,(sxu32)nName) != 0 ){
			continue;
		}
		if( !PH7_VmStreamDeviceSuppressed(pVm,pStream) ){
			return 0; /* it is live */
		}
		bSeen = 1;
	}
	return bSeen;
}
/*
 * Extract the IO stream device associated with a given scheme.
 * Return a pointer to an instance of ph7_io_stream when the scheme
 * have an associated IO stream registered with it. NULL otherwise.
 * If no scheme:// is avalilable then the file:// scheme is assumed.
 * For more information on how to register IO stream devices,please
 * refer to the official documentation.
 */
PH7_PRIVATE const ph7_io_stream * PH7_VmGetStreamDevice(
	ph7_vm *pVm,           /* Target VM */
	const char **pzDevice, /* Full path,URI,... */
	int nByte              /* *pzDevice length*/
	)
{
	const char *zIn,*zNext;
	ph7_io_stream *pStream;
	int nScheme = 0;
	/* A failed open names the URI the SCRIPT wrote, and every caller from here
	 * on holds only what is left after the scheme -- so both halves are
	 * remembered as the scheme comes off, and forgotten on every arm that does
	 * not take one off (see VfsThrowOpenWarning). */
	if( pVm->nOpenDepth < 1 ){
		pVm->zOpenUri = 0;
		pVm->zOpenUriTail = 0;
		pVm->nOpenUri = 0;
		/* The reason goes with them: a caller that resolves a device and then
		 * declines to open it (dom asks for xRead/xWrite first) must not report
		 * the PREVIOUS open's wrapper reason. */
		pVm->zOpenErr = 0;
	}
	/* Check if a scheme [i.e: file://,http://,zip://...] is available */
	zIn = *pzDevice;
	if( nByte >= (int)sizeof("data:")-1 && SyMemcmp(zIn,"data:",sizeof("data:")-1) == 0
	 && !(nByte >= (int)sizeof("data://")-1 && SyMemcmp(zIn,"data://",sizeof("data://")-1) == 0) ){
		/* RFC 2397 writes no slashes, and php's wrapper lookup has the one
		 * exception for it: a name starting with exactly `data:` (lowercase --
		 * `DATA:,x` is a file name) reaches the data wrapper as if it had been
		 * written `data://`. */
		pStream = PH7_VmFindStreamDevice(pVm,"data",(int)sizeof("data")-1);
		if( pStream == 0 ){
			return 0;
		}
		zNext = &zIn[sizeof("data:")-1];
		*pzDevice = zNext;
		if( pVm->nOpenDepth < 1 ){
			pVm->zOpenUri = zIn;
			pVm->nOpenUri = nByte;
			pVm->zOpenUriTail = zNext;
		}
		return pStream;
	}
	if( !VmUrlScheme(zIn,nByte,&nScheme) ){
		/* No scheme: php's default is the plain-files wrapper, and it is the
		 * SAME slot file:// names -- so a script that unregisters file:// loses
		 * the bare-path open too, and one that registers its own wrapper over
		 * file:// gets bare paths routed through it. Looking the name up rather
		 * than answering pDefStream is what makes both true. */
		return PH7_VmFindStreamDevice(pVm,"file",(int)sizeof("file")-1);
	}
	zNext = &zIn[nScheme+sizeof("://")-1];
	/* php applies the file:// authority rules by the SCHEME NAME, before it
	 * cares who is registered under it -- a userland wrapper that replaced
	 * file:// is handed the stripped path too. */
	if( nScheme == (int)sizeof("file")-1 && SyStrnicmp(zIn,"file",sizeof("file")-1) == 0 ){
		if( !VmFileUrlPath(zIn,nByte,nScheme,&zNext) ){
			return 0;
		}
	}
	pStream = PH7_VmFindStreamDevice(pVm,zIn,nScheme);
	if( pStream == 0 ){
		/* No such stream -- or one a script has taken out of service. */
		return 0;
	}
	*pzDevice = zNext;
	if( pVm->nOpenDepth < 1 ){
		pVm->zOpenUri = zIn;
		pVm->nOpenUri = nByte;
		pVm->zOpenUriTail = zNext;
	}
	return pStream;
}
/*
 * Why did PH7_VmGetStreamDevice() answer nothing for this name? php raises a
 * REASON of its own before the operation's own failure, and the two a caller
 * can hit here are different sentences. Re-derived from the name rather than
 * threaded out of the lookup, so every call site stays one line.
 *
 * Answers TRUE for the file:// authority php will not reach; otherwise FALSE
 * with *pnScheme set to the length of the scheme that has no wrapper.
 */
PH7_PRIVATE int PH7_VmStreamDeviceIsRemoteHost(const char *zUri,int nByte,int *pnScheme)
{
	const char *zPath;
	int nScheme = 0;
	if( nByte < 0 ){
		nByte = (int)SyStrlen(zUri);
	}
	if( !VmUrlScheme(zUri,nByte,&nScheme) ){
		*pnScheme = 0;
		return 0;
	}
	*pnScheme = nScheme;
	return nScheme == (int)sizeof("file")-1
		&& SyStrnicmp(zUri,"file",sizeof("file")-1) == 0
		&& !VmFileUrlPath(zUri,nByte,nScheme,&zPath);
}
#endif /* PH7_DISABLE_BUILTIN_FUNC || PH7_DISABLE_DISK_IO */
/* HTTP/URI routines moved to vm_http.c */
