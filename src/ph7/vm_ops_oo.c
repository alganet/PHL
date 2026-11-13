/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
/*
 * Section:
 *    Opcode handlers extracted from vm.c's dispatch loop. Each handler runs
 *    one opcode arm against the caller's VmExecState: the loop syncs pTos/pc
 *    in, calls the handler, reloads them and routes the returned VmOpRc onto
 *    its labels (same idiom as VmCallFinish).
 * Status:
 *    Stable.
 */
/* Bind the dispatch-routing exits to handler semantics (see vm_dispatch.h),
 * and map the macros' sState references onto our state parameter. */
#define VM_EXIT_BREAK      { pState->pTos = pTos; pState->pc = pc; return VM_OP_NEXT; }
#define VM_EXIT_ABORT      { pState->pTos = pTos; pState->pc = pc; return VM_OP_ABORT; }
#define VM_EXIT_EXCEPTION  { pState->pTos = pTos; pState->pc = pc; return VM_OP_EXCEPTION; }
#include "vm_dispatch.h"
#define sState (*pState)

/*
 * OP_NEW: body moved verbatim from the OP_NEW arm of
 * VmByteCodeExecBody; arm-terminal breaks became VM_EXIT_BREAK.
 */
/*
 * php's abstract-method refusal for an ANONYMOUS class, raised where php raises
 * it: at the `new`. Answers 1 (and has reported the fatal and requested the halt)
 * when the class leaves one unimplemented, 0 when it does not.
 */
static int VmAnonAbstractGapFatal(ph7_vm *pVm,ph7_class *pClass)
{
	SyBlob sMsg;
	int bGap;
	SyBlobInit(&sMsg,&pVm->sAllocator);
	bGap = PH7_ClassAbstractGap(&(*pVm),pClass,&sMsg) != 0;
	if( bGap ){
		PH7_VmFatalError(&(*pVm),"%.*s",
			(int)SyBlobLength(&sMsg),(const char *)SyBlobData(&sMsg));
		PH7_VmFatalHalt(pVm);
	}
	SyBlobRelease(&sMsg);
	return bGap;
}
/*
 * A `new`'s screen pass: php's object exists before the constructor arguments run, so
 * it holds its HANDLE before anything they create -- `new A(new B)` is A #1 and B #2.
 * Take the handle now and park it for the real pass, keyed to the slot the arguments
 * start at (VmNewObjId). A reservation still parked on this stack ABOVE that slot is
 * one whose `new` a throw abandoned without a catch draining it (php freed that object
 * while unwinding): its handle goes back first.
 */
static void VmNewTakeObjId(ph7_vm *pVm,ph7_value *pStack,sxu32 nSlot,int bAnon)
{
	VmNewObjId sTaken;
	while( SySetUsed(&pVm->aNewObjId) > 0 ){
		VmNewObjId *pTop = (VmNewObjId *)SySetPeek(&pVm->aNewObjId);
		if( pTop->pStack != pStack || pTop->nSlot <= nSlot ){
			break;
		}
		SySetPut(&pVm->aFreeObjId,(const void *)&pTop->nObjId);
		(void)SySetPop(&pVm->aNewObjId);
	}
	sTaken.pStack = pStack;
	sTaken.nSlot = nSlot;
	sTaken.bAnon = bAnon;
	sTaken.nObjId = PH7_VmTakeObjHandle(&(*pVm));
	SySetPut(&pVm->aNewObjId,(const void *)&sTaken);
}
PH7_PRIVATE VmOpRc VmExecOpNew(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr)
{
	ph7_value *pTos = pState->pTos;
	ph7_value *pStack = pState->pStack;
	VmInstr *aInstr = pState->aInstr;
	sxi32 pc = pState->pc;
	sxi32 rc;
	/* Constructor arg count: compile-time args plus THIS new's own unpack
	 * expansion (iP2 = hasSpread, transferred from the popped OP_CALL —
	 * `new C(...$args)` used to ignore the extras, leaving the expanded
	 * elements ABOVE the class-name slot and fataling "Class ' ' is not
	 * defined"). VmSpreadOwnExtra counts only this new's own runs, so a nested
	 * spread call in the ctor arg list stays scoped to itself. */
	/* iP1 < 0 is the SCREEN pass: php's NEW resolves the class, refuses everything a
	 * `new` can be refused for and allocates the object BEFORE the constructor arguments
	 * are evaluated — only the constructor body runs after them. PHL evaluated the whole
	 * argument list first, so `new NoSuchClass(s(1))`, `new AbstractC(s(1))` and
	 * `new PrivateCtorC(s(1))` all ran `s(1)` on a `new` php never performs. The screen
	 * is this same handler with no arguments on the stack, returning just before the
	 * allocation and LEAVING the class name for the real pass that follows it — one code
	 * path, so the two can never disagree about what a refusal is. */
	int bScreenOnly = pInstr->iP1 < 0;
	if( pInstr->iP1 == -2 ){
		/* An anonymous class's DECLARATION screen: the class is in p3, the stack is
		 * untouched and the constructor arguments have not run yet (see
		 * PH7_CompileAnnonClass). */
		if( pInstr->p3 && VmAnonAbstractGapFatal(&(*pVm),(ph7_class *)pInstr->p3) ){
			VM_EXIT_ABORT;
		}
		/* (its arguments go on above this top, and the class name above them) */
		VmNewTakeObjId(&(*pVm),pStack,(sxu32)(pTos + 1 - pStack),1);
		VM_EXIT_BREAK;
	}
	sxi32 nCtorArgs = bScreenOnly ? 0
		: pInstr->iP1 + (pInstr->iP2 ? VmSpreadOwnExtra(pVm,pInstr->iP1,pTos) : 0);
	ph7_value *pArg;
	ph7_class *pClass = 0;
	ph7_class_instance *pNew;
	/* Resolving the class below can run an AUTOLOADER that throws. Snapshot the boundary
	 * rail so the "not found" report can tell a missing class from an autoloader that
	 * raised — php propagates the autoloader's exception and reports nothing else, while
	 * this arm used to throw its own Error on top of it (uncaught, killing the script
	 * right after the real exception had been handled). */
	sxi32 nNewBrc = pVm->nBoundaryRc;
	const void *pNewRes = (const void *)pVm->pResumeFrame;
	pArg = &pTos[-nCtorArgs]; /* Constructor arguments (if available) */
	/* Same PHP 8.1 spread-key realignment as OP_CALL: build a per-actual-slot name
	 * map when the ctor arg list unpacked string-keyed elements. NEW keeps the
	 * class-name slot at pTos (above the args), so pArg is already the correct base;
	 * the build also truncates this call's captured runs. */
	VmCallArgMap sEffNewMap;
	/* The screen pass has no arguments and no runs of its own: building (and
	 * truncating) an effective map there would speak for the enclosing call. */
	VmCallArgMap *pEffNewMap = bScreenOnly ? 0 : VmEffCallArgMap(pVm,pInstr,pArg,
		nCtorArgs > 0 ? (sxu32)nCtorArgs : 0,&sEffNewMap);
	if( (pTos->iFlags & MEMOBJ_STRING) && SyBlobLength(&pTos->sBlob) > 0 ){
		const char *zCls = (const char *)SyBlobData(&pTos->sBlob);
		sxu32 nCls = SyBlobLength(&pTos->sBlob);
		if( pInstr->bDiscard /* the keyword was WRITTEN: `new $c` never resolves one */
		 && ((nCls == sizeof("self")-1 && SyMemcmp(zCls,"self",sizeof("self")-1) == 0)
		 || (nCls == sizeof("static")-1 && SyMemcmp(zCls,"static",sizeof("static")-1) == 0)
		 || (nCls == sizeof("parent")-1 && SyMemcmp(zCls,"parent",sizeof("parent")-1) == 0)) ){
			/* new self() / new static() / new parent(): resolve against the live
			 * class context (LSB for static), sharing the FCC resolver. */
			pClass = VmFccResolveScope(&(*pVm),pTos);
			if( pClass && (pClass->iFlags & (PH7_CLASS_INTERFACE|PH7_CLASS_ABSTRACT|PH7_CLASS_TRAIT)) ){
				/* Not new-able (the named path's iLoadable extract excludes these
				 * before it ever gets here): php's wording, with the RESOLVED name.
				 *
				 * It is the SAME refusal the named path makes a few lines below and it
				 * is thrown the same way -- a catchable `Error`. This arm used to print
				 * an uncatchable engine diagnostic and abort with exit status 0, so
				 * `new parent()` on an abstract base could neither be caught nor even
				 * be told apart from a clean run by the shell. */
				SyBlob sErrAbs;
				sxi32 rcAbs;
				const char *zKindAbs = (pClass->iFlags & PH7_CLASS_INTERFACE) ? "interface"
					: (pClass->iFlags & PH7_CLASS_TRAIT) ? "trait" : "abstract class";
				SyBlobInit(&sErrAbs,&pVm->sAllocator);
				SyBlobFormat(&sErrAbs,"Cannot instantiate %s %z",zKindAbs,&pClass->sDisp);
				if( nCtorArgs > 0 ){
					VmPopOperand(&pTos,nCtorArgs);
				}
				PH7_MemObjRelease(pTos);
				MemObjSetType(pTos,MEMOBJ_NULL);
				pTos->nIdx = SXU32_HIGH;
				rcAbs = VmThrowFromVm(&(*pVm),"Error",(const char *)SyBlobData(&sErrAbs),
					SyBlobLength(&sErrAbs));
				SyBlobRelease(&sErrAbs);
				if( rcAbs == SXERR_ABORT ){ VM_EXIT_ABORT; }
				rc = rcAbs;
				PH7_THROW_ROUTE_MIDEXPR(rc)
			}
		}else{
			/* Try to extract the desired class */
			pClass = PH7_VmExtractClass(&(*pVm),zCls,nCls,
				TRUE /* Only loadable class but not 'interface' or 'abstract' class*/,0);
		}
	}else if( pTos->iFlags & MEMOBJ_OBJ ){
		/* Take the base class from the loaded instance */
		pClass = ((ph7_class_instance *)pTos->x.pOther)->pClass;
	}
	if( pClass == 0 ){
		/* php: `new NoSuch()` is a CATCHABLE Error ('Class "NoSuch" not found'), not a
		 * hard stop. Aborting here killed the script outright -- and with exit status 0,
		 * so a caller could not even tell it had failed. */
		SyBlob sErrM;
		sxi32 rcErr;
		ph7_class *pNotNew = 0;
		if( PH7_VmClassLookupRaised(&(*pVm),nNewBrc,pNewRes) ){
			/* The autoloader threw: land THAT (an in-place catch leaves 0 behind plus a
			 * recorded resume frame, which the router picks up). */
			sxi32 rcAuto = pVm->nBoundaryRc;
			pVm->nBoundaryRc = 0;
			if( nCtorArgs > 0 ){
				VmPopOperand(&pTos,nCtorArgs);
			}
			PH7_MemObjRelease(pTos);
			MemObjSetType(pTos,MEMOBJ_NULL);
			pTos->nIdx = SXU32_HIGH;
			if( rcAuto == PH7_ABORT ){
				VM_EXIT_ABORT;
			}
			rc = PH7_EXCEPTION;
			PH7_THROW_ROUTE_MIDEXPR(rc)
		}
		SyBlobInit(&sErrM,&pVm->sAllocator);
		if( (pTos->iFlags & MEMOBJ_STRING) && SyBlobLength(&pTos->sBlob) > 0 ){
			/* The extract above only accepts NEW-able classes, so an interface, an
			 * abstract class or a trait comes back as 0 and used to be reported as
			 * "not found". Look again without that filter so php's real message can be
			 * given — but through the table DIRECTLY, never PH7_VmExtractClass: that
			 * one fires the autoloader when the name is absent, so a genuinely missing
			 * class ran every registered autoloader TWICE where php runs them once. */
			const char *zNotNew = (const char *)SyBlobData(&pTos->sBlob);
			sxu32 nNotNew = SyBlobLength(&pTos->sBlob);
			SyHashEntry *pNotNewEntry;
			PH7_VmClassNameAnchor(&zNotNew,&nNotNew);
			pNotNewEntry = nNotNew > 0 ? PH7_VmClassEntry(pVm,zNotNew,nNotNew) : 0;
			pNotNew = pNotNewEntry ? (ph7_class *)pNotNewEntry->pUserData : 0;
		}
		if( pNotNew && (pNotNew->iFlags & (PH7_CLASS_INTERFACE|PH7_CLASS_ABSTRACT|PH7_CLASS_TRAIT)) ){
			/* php names WHAT it will not instantiate; a trait is one of the three, and
			 * PH7's loadable-only extract rejected it as "not found" — the one shape of
			 * `new` whose refusal did not say why. */
			const char *zKind = (pNotNew->iFlags & PH7_CLASS_INTERFACE) ? "interface"
				: (pNotNew->iFlags & PH7_CLASS_TRAIT) ? "trait" : "abstract class";
			SyBlobFormat(&sErrM,"Cannot instantiate %s %z",zKind,&pNotNew->sDisp);
		}else if( (pTos->iFlags & (MEMOBJ_STRING|MEMOBJ_OBJ)) == 0 ){
			/* php refuses the OPERAND before it ever has a name to look up: a `new`
			 * takes an object or a string and nothing else, and every other value --
			 * int, float, bool, null, array, resource -- is
			 * `Class name must be a valid object or a string`. PHL string-cast the
			 * slot's raw blob instead, so all six answered `Class "" not found`, a
			 * sentence that names a class the program never wrote. (An EMPTY string
			 * really is `Class "" not found` in php, so the test is the TYPE.) The
			 * `::` twin of this refusal is already at the bottom of VmExecOpMember. */
			SyBlobAppend(&sErrM,"Class name must be a valid object or a string",
				sizeof("Class name must be a valid object or a string")-1);
		}else{
			/* `new self` / `new static` / `new parent` with no class behind the keyword. */
			char zKwBuf[96];
			const char *zKwWhy = pInstr->bDiscard ? PH7_VmScopeKeywordRefusal(&(*pVm),
				(const char *)SyBlobData(&pTos->sBlob),SyBlobLength(&pTos->sBlob),
				FALSE,zKwBuf,(int)sizeof(zKwBuf)) : 0;
			if( zKwWhy ){
				SyBlobAppend(&sErrM,zKwWhy,(sxu32)SyStrlen(zKwWhy));
			}else{
				SyBlobFormat(&sErrM,"Class \"%.*s\" not found",
					SyBlobLength(&pTos->sBlob),(const char *)SyBlobData(&pTos->sBlob));
			}
		}
		/* Settle the stack BEFORE throwing: the class-name slot becomes the (NULL)
		 * expression result and the ctor arguments go. */
		if( nCtorArgs > 0 ){
			VmPopOperand(&pTos,nCtorArgs);
		}
		PH7_MemObjRelease(pTos);
		MemObjSetType(pTos,MEMOBJ_NULL);
		pTos->nIdx = SXU32_HIGH;
		rcErr = VmThrowFromVm(&(*pVm),"Error",(const char *)SyBlobData(&sErrM),
			SyBlobLength(&sErrM));
		SyBlobRelease(&sErrM);
		if( rcErr == SXERR_ABORT ){ VM_EXIT_ABORT; }
		rc = rcErr;
		PH7_THROW_ROUTE_MIDEXPR(rc)
	}else if( pClass->iFlags & PH7_CLASS_NOINSTANTIATE ){
		/* php refuses this one in the create_object handler, so the refusal names the
		 * INSTANTIATION and never reaches the constructor — which matters because the
		 * class may still declare a private __construct that Reflection prints. Same
		 * shape as the enum reject below: no instance, no __destruct. */
		SyBlob sErrMsg;
		SyBlobInit(&sErrMsg,&pVm->sAllocator);
		if( pClass->zNewRefusal ){
			/* php words a few of these per class — Directory's names dir() as the
			 * way to get one — so the spec's own sentence wins when it has one. */
			SyBlobAppend(&sErrMsg,pClass->zNewRefusal,SyStrlen(pClass->zNewRefusal));
		}else{
			SyBlobFormat(&sErrMsg,"Instantiation of class %z is not allowed",&pClass->sDisp);
		}
		{
			const char *zRefCls = pClass->zNewRefusalClass ? pClass->zNewRefusalClass : "Error";
			VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),zRefCls,
				(sxu32)SyStrlen(zRefCls),&sErrMsg));
		}
		if( nCtorArgs > 0 ){
			VmPopOperand(&pTos,nCtorArgs);
		}
		PH7_MemObjRelease(pTos);
		pTos->nIdx = SXU32_HIGH;
		VM_EXIT_BREAK;
	}else if( pClass->iFlags & PH7_CLASS_ENUM ){
		/* php 8.1: enums cannot be instantiated — a catchable Error, raised
		 * BEFORE any construction (no instance, no __destruct). */
		SyBlob sErrMsg;
		SyBlobInit(&sErrMsg,&pVm->sAllocator);
		SyBlobFormat(&sErrMsg,"Cannot instantiate enum %z",&pClass->sDisp);
		VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"Error",sizeof("Error")-1,&sErrMsg));
		if( nCtorArgs > 0 ){
			VmPopOperand(&pTos,nCtorArgs);
		}
		PH7_MemObjRelease(pTos);
		pTos->nIdx = SXU32_HIGH;
		VM_EXIT_BREAK;
	}else if( (pClass->iFlags & PH7_CLASS_ANON) && pClass->pDeclDiag
	       && (PH7_VmFlushDeclDiag(&(*pVm),pClass), 0) ){
		/* An anonymous class's link-time deprecations, said where its `new` first
		 * runs (see GenStateCompileClassBody's pAnonDefer). Never taken. */
	}else if( (pClass->iFlags & PH7_CLASS_ANON) && pClass->zDeclFatal ){
		/* ...and its link refusal (`Cannot override final method`, an
		 * incompatible declaration), which php raises from the same place */
		(void)PH7_VmDeclFatal(&(*pVm),pClass);
		VM_EXIT_ABORT;
	}else if( (pClass->iFlags & PH7_CLASS_ANON)
	       && VmAnonAbstractGapFatal(&(*pVm),pClass) ){
		/* An anonymous class's DECLARATION is an expression, so php asks whether it
		 * leaves an abstract method unimplemented when the `new` RUNS -- not when the
		 * unit compiles. The refusal therefore carries the frame chain that reached
		 * it, and a `new` on a branch nothing takes is never asked at all. PHL mounts
		 * the class at compile time and used to ask there, which failed the whole FILE
		 * on a `new` php never performs. Uncatchable in php too, so nothing user
		 * written depends on either timing. */
		VM_EXIT_ABORT;
	}else if( PH7_VmClassResolving(pClass)
	       && (rc = PH7_VmMaterializeClassStatics(&(*pVm),pClass)) != SXRET_OK ){
		/* php materializes the static table at instantiation too, so a default
		 * that THREW at the declaration (or failed its type check) raises BEFORE
		 * any construction (no instance, no __destruct) — same shape as the enum
		 * reject above: park the status, settle the stack, and let the
		 * fetch-point router land it. */
		VmBoundaryPark(&(*pVm),rc);
		if( nCtorArgs > 0 ){
			VmPopOperand(&pTos,nCtorArgs);
		}
		PH7_MemObjRelease(pTos);
		pTos->nIdx = SXU32_HIGH;
		VM_EXIT_BREAK;
	}else{
		ph7_class_method *pCons;
		/* Check if a constructor is available — BEFORE instantiation: a
		 * visibility-denied `new` must not construct (nor later destruct)
		 * the object (band A #4). */
		/* Only an explicit __construct is the constructor. PHP-4-style class-name
		 * constructors were removed in PHP 8.0 — a method named like the class is a
		 * plain method, so no same-name fallback here. */
		pCons = PH7_ClassExtractMethod(pClass,"__construct",sizeof("__construct")-1);
		/* Constructor visibility (band A #4): __construct now KEEPS its
		 * declared protection (PH7_NewClassMethod no longer forces it
		 * public), so `new C()` on a private/protected constructor from
		 * the wrong scope is php's catchable Error. Reflection's
		 * newInstance path sets bReflectBypass like method invoke. */
		if( pCons && pCons->iProtection != PH7_CLASS_PROT_PUBLIC ){
			/* php binds non-public access by the member's DECLARING class, not the
			 * instantiated class: a private constructor declared in a base is
			 * reachable from that base's own methods even when instantiating a
			 * subclass (`new Child()` inside Base::factory()). __construct is a
			 * method, so pass its declaring class (sFunc.pUserData) — mirroring the
			 * method-call visibility check — rather than pClass, whose hAttr lookup
			 * for a method name always misses and falls to a wrong exact-class test. */
			ph7_class *pCtorDecl = pCons->sFunc.pUserData ? (ph7_class *)pCons->sFunc.pUserData : pClass;
			int bCtorOk;
			if( pVm->bReflectBypass ){
				bCtorOk = 1;
			}else if( pCons->iProtection == PH7_CLASS_PROT_PROTECTED
			       && (pCtorDecl->iFlags & PH7_CLASS_TRAIT) == 0 ){
				/* A constructor has no prototype in php unless it overrides an ABSTRACT
				 * one, so the class its protected access is judged against is the one
				 * declaring it -- not the ancestor that first declared a method of
				 * that name, which is what lets a SIBLING call an ordinary protected
				 * method (`new C4` from B4, both under A4, is refused) */
				ph7_class *pRoot = pCtorDecl, *pUp, *pScope = PH7_VmCallerScope(&(*pVm));
				for( pUp = pCtorDecl->pBase ; pUp ; pUp = pUp->pBase ){
					ph7_class_method *pUpCtor = PH7_ClassExtractMethod(pUp,"__construct",sizeof("__construct")-1);
					if( pUpCtor == 0 || (pUpCtor->iFlags & PH7_CLASS_ATTR_ABSTRACT) == 0 ){
						break;
					}
					pRoot = pUpCtor->sFunc.pUserData ? (ph7_class *)pUpCtor->sFunc.pUserData : pUp;
				}
				bCtorOk = pScope != 0 && (PH7_VmInstanceOf(pScope,pRoot) || PH7_VmInstanceOf(pRoot,pScope));
			}else{
				bCtorOk = PH7_VmClassMemberAccess(&(*pVm),pCtorDecl,&pCons->sFunc.sName,pCons->iProtection,FALSE);
			}
			if( pVm->bReflectBypass ){
				pVm->bReflectBypass = 0;
			}else if( !bCtorOk ){
				SyBlob sErrMsg;
				const char *zVis = pCons->iProtection == PH7_CLASS_PROT_PRIVATE ? "private" : "protected";
				/* php NAMES the calling scope when there is one (see the method twin in
				 * OP_CALL); "global scope" is only for code outside every class. */
				ph7_class *pCtorScope = PH7_VmCallerScope(&(*pVm));
				/* And it names the constructor's DECLARING class, not the class the
				 * `new` asked for: `new Child()` on a private constructor inherited
				 * from Base reports Base::__construct(). The method twin says this
				 * through PH7_VmMethodScopeName, which is also the door that turns a
				 * trait declarer into the class that COMPOSED it — php names the using
				 * class, never the trait. The access test above still asks pCtorDecl,
				 * the raw declarer, because the trait grants are decided there. */
				ph7_class *pCtorName = PH7_VmMethodScopeName(&(*pVm),pClass,pCons);
				SyBlobInit(&sErrMsg,&pVm->sAllocator);
				if( pCtorScope ){
					SyBlobFormat(&sErrMsg,"Call to %s %z::__construct() from scope %z",
						zVis,&pCtorName->sDisp,&pCtorScope->sDisp);
				}else{
					SyBlobFormat(&sErrMsg,"Call to %s %z::__construct() from global scope",
						zVis,&pCtorName->sDisp);
				}
				VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"Error",sizeof("Error")-1,&sErrMsg));
				/* Pop ctor args + release the class-name operand, leave NULL
				 * as the expression value; the fetch-point router lands the
				 * throw. No instance was created. */
				if( nCtorArgs > 0 ){
					VmPopOperand(&pTos,nCtorArgs);
				}
				PH7_MemObjRelease(pTos);
				pTos->nIdx = SXU32_HIGH;
				VM_EXIT_BREAK;
			}
		}
		if( bScreenOnly ){
			/* Every refusal above has been asked. Leave the class name standing for
			 * the real pass and let the arguments run.
			 *
			 * php's object exists from here on, so it holds its HANDLE before anything
			 * the arguments create: `new A(new B)` is A #1 and B #2, the order
			 * var_dump's `#N` and spl_object_id() show (VmNewTakeObjId). */
			VmNewTakeObjId(&(*pVm),pStack,(sxu32)(pTos - pStack),0);
			VM_EXIT_BREAK;
		}
		if( nCtorArgs > 0 ){
			/* D1: a `new`'s arguments are ARGUMENTS. An element/property one whose
			 * target was absent at load time rides a deferred carrier that only OP_CALL
			 * resolved, and the ctor call reaches its callee by pointer rather than
			 * through that opcode — so `new C($a['missing'])` passed a silent NULL where
			 * php warns, and a by-REFERENCE ctor parameter (`new C($a['fresh'])` with
			 * `__construct(&$x)`) never vivified the target at all: php writes the
			 * element, PHL left it uncreated. Resolve here, where the constructor is
			 * known and pVm->pFrame is still the caller, exactly as every OP_CALL
			 * dispatch branch does. A class with NO constructor still resolves — the
			 * arguments were evaluated and php reports what reading them found. */
			ph7_class_method *pCtorArgs = pCons;
			sxi32 rcDA;
			if( pCtorArgs == 0 ){
				rcDA = PH7_VmResolveDeferredArgs(&(*pVm),pArg,pTos,0,0,0,0,0,pEffNewMap);
			}else if( pCtorArgs->sFunc.iFlags & VM_FUNC_NATIVE ){
				/* A native constructor has no compiled formals; its by-ref positions
				 * come from the signature-derived mask, the builtin way (a named
				 * argument by the parameter its name picks). */
				rcDA = PH7_VmResolveDeferredArgs(&(*pVm),pArg,pTos,0,0,
					pCtorArgs->sFunc.pNative
						? PH7_VmHostSlotByRefMask(pCtorArgs->sFunc.pNative,pEffNewMap,(sxu32)(pTos - pArg)) : 0,
					0,0,pEffNewMap);
			}else{
				rcDA = PH7_VmResolveDeferredArgs(&(*pVm),pArg,pTos,
					(ph7_vm_func_arg *)SySetBasePtr(&pCtorArgs->sFunc.aArgs),
					SySetUsed(&pCtorArgs->sFunc.aArgs),0,0,0,pEffNewMap);
			}
			if( rcDA == PH7_ABORT || rcDA == PH7_EXCEPTION ){
				/* Reading an argument raised (a string-offset Error, a magic accessor's
				 * throw): no object is created, and the stack is tidied exactly as the
				 * constructor-throw path below tidies it. */
				sxi32 iResumeDA;
				if( rcDA == PH7_ABORT ){
					VM_EXIT_ABORT;
				}
				if( VmRecordedResume(pVm,&iResumeDA,pState->pEntryFrame,aInstr) ){
					VmPopOperand(&pTos,nCtorArgs);
					PH7_MemObjRelease(pTos);
					PH7_RESUME_DRAIN()
					pc = iResumeDA;
					VM_EXIT_BREAK;
				}
				VM_EXIT_EXCEPTION;
			}
		}
		if( pCons == 0 && nCtorArgs > 0 && pEffNewMap && pEffNewMap->bHasNamed ){
			/* A class with no constructor still takes a call: php sends the arguments to
			 * a pass-through function that declares no parameter, so the first NAME --
			 * written, or a string key an unpack produced -- is `Unknown named
			 * parameter` at the call site, and the object php allocated for the `new` is
			 * dropped unconstructed (no __destruct). PHL built the object and ignored the
			 * name. Refuse before the instance exists; the stack is tidied exactly as the
			 * argument-read throw above tidies it. */
			sxu32 iNamed;
			for( iNamed = 0; iNamed < (sxu32)nCtorArgs && iNamed < pEffNewMap->nTotal; iNamed++ ){
				if( pEffNewMap->aNames[iNamed].nByte > 0 ){
					char zNamedErr[160];
					sxi32 rcNamed,iResumeNamed;
					SyBufferFormat(zNamedErr,sizeof(zNamedErr),"Unknown named parameter $%.*s",
						(int)pEffNewMap->aNames[iNamed].nByte,pEffNewMap->aNames[iNamed].zString);
					rcNamed = VmThrowNamedArgError(&(*pVm),zNamedErr,(sxu32)SyStrlen(zNamedErr));
					if( rcNamed == PH7_ABORT ){
						VM_EXIT_ABORT;
					}
					if( VmRecordedResume(pVm,&iResumeNamed,pState->pEntryFrame,aInstr) ){
						VmPopOperand(&pTos,nCtorArgs);
						PH7_MemObjRelease(pTos);
						PH7_RESUME_DRAIN()
						pc = iResumeNamed;
						VM_EXIT_BREAK;
					}
					VM_EXIT_EXCEPTION;
				}
			}
		}
		/* Create a new class instance -- under the handle its screen pass took, when
		 * one of this kind is parked for the slot its first argument stands on */
		if( SySetUsed(&pVm->aNewObjId) > 0 ){
			VmNewObjId *pTop = (VmNewObjId *)SySetPeek(&pVm->aNewObjId);
			if( pTop->pStack == pStack && pTop->nSlot == (sxu32)(pTos - nCtorArgs - pStack)
			 && pTop->bAnon == ((pClass->iFlags & PH7_CLASS_ANON) != 0) ){
				pVm->nTakenObjId = pTop->nObjId;
				(void)SySetPop(&pVm->aNewObjId);
			}
		}
		pNew = PH7_NewClassInstance(&(*pVm),pClass);
		pVm->nTakenObjId = 0;
		if( pNew == 0 ){
			VmErrorFormat(&(*pVm),PH7_CTX_ERR,
				"Cannot create new class '%z' instance due to a memory failure,PH7 is loading NULL",
				&pClass->sDisp
			);
			PH7_MemObjRelease(pTos);
			if( nCtorArgs > 0 ){
				/* Pop given arguments */
				VmPopOperand(&pTos,nCtorArgs);
			}
			VM_EXIT_BREAK;
		}
		if( pVm->nBoundaryRc != 0 ){
			/* A typed property DEFAULT failed its type check during instance-
			 * frame creation (parked catchable TypeError): php aborts the
			 * construction — no constructor call, no object. Consume the
			 * parked status here and route exactly like a constructor throw
			 * (the exception object is already registered). */
			sxi32 rcDef = pVm->nBoundaryRc;
			sxi32 iDefResumePc;
			pVm->nBoundaryRc = 0;
			/* php never reaches a __destruct here either: object_init_ex evaluates the
			 * defaults BEFORE the object exists, so a failing one leaves nothing to
			 * destruct. PHL builds the instance first, so it marks it instead. */
			PH7_ClassInstanceCtorFailed(pNew);
			PH7_ClassInstanceUnref(pNew);
			if( rcDef == PH7_ABORT ){
				VM_EXIT_ABORT;
			}
			if( VmRecordedResume(pVm,&iDefResumePc,pState->pEntryFrame,aInstr) ){
				/* This frame's own try caught it in-place: tidy the stack
				 * (pop ctor args + release the class-name slot, then drain any
				 * abandoned outer-expression operands to the try's base — the
				 * class-name slot itself sits above it) and resume. */
				if( nCtorArgs > 0 ){
					VmPopOperand(&pTos,nCtorArgs);
				}
				PH7_MemObjRelease(pTos);
				PH7_RESUME_DRAIN()
				pc = iDefResumePc;
				VM_EXIT_BREAK;
			}
			VM_EXIT_EXCEPTION;
		}
		if( pCons ){
			/* Call the class constructor.  Collect args in stack order and
			 * forward any VmCallArgMap from the NEW instruction so the
			 * receiving OP_CALL path runs its named-argument matching
			 * (including variadic string-key packing). */
			VmCallArgMap *pNewMap = pEffNewMap;
			sxi32 rcCons;
			SySet aArg; /* ctor argument scratch (the loop's shared set stays with OP_CALL) */
			SySetInit(&aArg,&pVm->sAllocator,sizeof(ph7_value *));
			while( pArg < pTos ){
				SySetPut(&aArg,(const void *)&pArg);
				pArg++;
			}
			/* Too-few-arguments is php's catchable ArgumentCountError, raised
			 * by the shared OP_CALL install path this ctor call routes through
			 * (was a PHL-only notice here). */
			rcCons = VmCallClassMethodWithMap(&(*pVm),pNew,pCons,0,(int)SySetUsed(&aArg),(ph7_value **)SySetBasePtr(&aArg),pNewMap);
			SySetRelease(&aArg); /* scratch dies here, on every exit path */
			/* TICKET 1433-52: Unsetting $this in the constructor body */
			if( pNew->iRef < 1 ){
				pNew->iRef = 1;
			}
			if( rcCons == PH7_ABORT || rcCons == PH7_EXCEPTION ){
				/* The constructor raised: the half-constructed object must not
				 * become the NEW result. Drop our reference so it is destroyed.
				 * The class-name operand (and any leftover args) are released by
				 * the Abort/Exception unwind, or explicitly on the resume path. */
				sxi32 iResumePc;
				/* php's ctor-failed mark: no __destruct for an object whose
				 * constructor threw, here or ever (see PH7_ClassInstanceCtorFailed). */
				PH7_ClassInstanceCtorFailed(pNew);
				PH7_ClassInstanceUnref(pNew);
				if( rcCons == PH7_ABORT ){
					VM_EXIT_ABORT;
				}
				if( VmRecordedResume(pVm,&iResumePc,pState->pEntryFrame,aInstr) ){
					/* This frame's own try caught it in-place: tidy the stack
					 * (pop ctor args + release the class-name slot, then drain any
					 * abandoned outer-expression operands to the try's base — the
					 * class-name slot itself sits above it) and resume. */
					if( nCtorArgs > 0 ){
						VmPopOperand(&pTos,nCtorArgs);
					}
					PH7_MemObjRelease(pTos);
					PH7_RESUME_DRAIN()
					pc = iResumePc;
					VM_EXIT_BREAK;
				}
				VM_EXIT_EXCEPTION;
			}
		}
		if( nCtorArgs > 0 ){
			/* Pop given arguments */
			VmPopOperand(&pTos,nCtorArgs);
		}
		PH7_MemObjRelease(pTos);
		pTos->x.pOther = pNew;
		MemObjSetType(pTos,MEMOBJ_OBJ);
	}
	VM_EXIT_BREAK;
	VM_EXIT_BREAK;
}

/*
 * Is this OP_MEMBER the SOURCE of a reference bind — `$r =& $o->p`, `$a[] =& $o->p`,
 * `[&$o->p]`, a by-reference `foreach ($o->p as &$v)`, a by-reference destructuring
 * source? php compiles all of them with `zend_compile_var(source, BP_VAR_W)`, so the
 * fetch is a WRITE context: a missing property is CREATED, not warned about. PHL
 * leaves the instruction a PH7_MEMBER_READ on purpose -- a handler-backed property
 * still hands back a copy there, and an overloaded one still dispatches __get -- and
 * carries the context in a flag the compiler stamps beside it.
 */
static int VmMemberFetchIsRefSource(const VmInstr *pInstr)
{
	return pInstr->iP2 == PH7_MEMBER_READ && pInstr->bRefSrc != 0;
}
/*
 * Is this OP_MEMBER fetching the property for WRITING — php's BP_VAR_W / BP_VAR_RW
 * fetch, the one that asks the object for something to MODIFY? The compiler tags
 * the base of a subscript-write / `??=` PH7_MEMBER_WRITE, so that answers most of
 * it once the shapes that share the tag are excluded: a plain store and a `??=`
 * write through their own paths, and a direct read-modify-write is the accessor
 * pair (VmMagicRmwArm), not a write fetch. The shapes php compiles as plain READS —
 * a reference SOURCE, in all its spellings — carry the compiler's own marker
 * (VmMemberFetchIsRefSource). `$o->p =& $x` is NOT one of them: the member is
 * the reference TARGET there and carries its own iP2.
 */
static int VmMemberFetchForWrite(const VmInstr *pInstr)
{
	const VmInstr *pNext = pInstr + 1;
	if( pInstr->iP2 == PH7_MEMBER_WRITE ){
		int bPlainStore = (pNext->iOp == PH7_OP_STORE && pNext->iP2 != 0);
		int bCoalesceW = (pNext->iOp == PH7_OP_NULLC_JMP);
		return !bPlainStore && !bCoalesceW && !VmMemberNextIsRmw(pNext);
	}
	return VmMemberFetchIsRefSource(pInstr);
}
/*
 * A native class's property is a field of php's own C struct, and the only writes
 * that reach one are the writes the store filter converts (ph7_class::xSet). So
 * the fetched value keeps its slot index for exactly the shapes that end in such
 * a store -- a plain assignment, `??=`, a destructuring target and the
 * read-modify-write forms -- and is a TEMPORARY for every other use. That is
 * php's own answer: it has no ptr_ptr handler for such a property, so a reference
 * bind (`$r = &$i->f`), a by-reference argument (`preg_match($p,$s,$i->s)`) and a
 * by-reference foreach all get a copy whose writes are SILENTLY lost -- silently,
 * unlike the overloaded case, which php has a notice for.
 */
static int VmMemberNativeSetKeepsSlot(const VmInstr *pInstr)
{
	if( pInstr->iP2 == PH7_MEMBER_WRITE ){
		/* Every fetch the compiler tags for writing: a plain store, `??=`, a
		 * compound assign, and the base of a subscript write — that last one has
		 * to reach the real value so `$i->y[0] = 5` is php's "Cannot use a scalar
		 * value as an array" rather than a write nobody notices. */
		return 1;
	}
	if( pInstr->iP2 == PH7_MEMBER_LIST_TARGET ){
		return 1;   /* list()/foreach destructuring target */
	}
	return VmMemberNextIsWrite(pInstr + 1);   /* ++/-- and the compound assigns */
}
/*
 * `$doc->encoding ??= 'UTF-8'` on a name a native class's own property-handler
 * table carries.
 *
 * The member opcode's handler gate answers a READ and can only REFUSE a write,
 * because the value does not exist yet -- and a coalesce that finds null must
 * make one. Only the overloaded-coalesce rail carries a pending store to the
 * point the value arrives, so this shape is left to it: the read it makes goes
 * through the same handler anyway.
 */
static int VmMemberCoalOwned(ph7_class_instance *pThis,const VmInstr *pInstr,const SyString *pName)
{
	return pInstr->iP2 == PH7_MEMBER_WRITE
	    && pInstr[1].iOp == PH7_OP_NULLC_JMP
	    && PH7_ClassNativePropOwns(pThis,pName);
}
/*
 * php's `Indirect modification of overloaded property C::$p has no effect`: the
 * write-context fetch above landed on a property only __get answers for, so what
 * comes back is a VALUE and whatever the rest of the expression writes into it is
 * thrown away. php says so and carries on.
 *
 * PHL had the notice at one site only (a by-reference ARGUMENT, VmBindPropByRef)
 * and, worse, the value was not a copy: __get's return still shared the object's
 * own nested hashmap by COW, so `$o->a['b'] = 9`, `$o->a[] = 5` and a by-reference
 * foreach modified the object php leaves untouched. Separating it here is what
 * makes the write land nowhere.
 *
 * An ENGINE __get is not this — php routes those through the class's own property
 * handler, which hands back the real element (ArrayObject's ARRAY_AS_PROPS reads
 * and writes through, in both engines). php stays silent for an OBJECT value too:
 * a handle is shared, so nothing about the write is indirect.
 */
PH7_PRIVATE void PH7_VmOverloadedPropNotice(ph7_vm *pVm,ph7_class *pClass,const SyString *pName,ph7_value *pVal)
{
	ph7_class_method *pGet = PH7_ClassExtractMethod(pClass,"__get",sizeof("__get")-1);
	if( pGet == 0 || (pGet->sFunc.iFlags & VM_FUNC_NATIVE) ){
		return;
	}
	if( pVal->iFlags & MEMOBJ_OBJ ){
		return;
	}
	VmErrorFormat(&(*pVm),PH7_CTX_NOTICE,
		"Indirect modification of overloaded property %z::$%z has no effect",
		&pClass->sDisp,pName);
	if( pVal->iFlags & MEMOBJ_HASHMAP ){
		PH7_HashmapCowSeparate(&(*pVm),pVal);
	}
}
/*
 * Does an OVERLOADED read-modify-write apply to this property access? php runs
 * one only when the class answers BOTH sides; the guard means we are already
 * inside this property's own __get, where php behaves as if the accessor were
 * absent.
 */
static int VmMagicRmwEligible(ph7_vm *pVm,ph7_class *pClass,ph7_class_instance *pThis,const SyString *pName)
{
	if( PH7_ClassNativePropOwns(pThis,pName) ){
		/* A native class's own property handler answers BOTH halves -- php reads
		 * `$doc->version .= '.1'` through read_property and writes the result back
		 * through write_property, with no magic accessor involved either way. */
		return 1;
	}
	/* ...or __get alone: php's write half is then the ordinary one, which creates
	 * the property -- or, on a class that may not grow one, is the scope policy's
	 * refusal, raised by the write-back AFTER __get answered (a __get that throws
	 * is the whole answer) */
	return PH7_ClassExtractMethod(pClass,"__get",sizeof("__get")-1) != 0
	    && !VmMagicGuardHeld(pVm,(void *)pThis,pName,'g');
}
/*
 * php's read-modify-write of an OVERLOADED property — `$o->n++`, `--$o->n`,
 * `$o->n += 2`, `$o->n .= 'x'` on a name the instance does not expose. php reads
 * the current value through __get, lets the modify op compute on it, and writes
 * the result back through __set; PHL fell through to dynamic-property creation
 * instead, so the ordinary shape (a class declaring BOTH accessors) died on
 * `Cannot create dynamic property C::$n` — or, when the name IS declared but
 * inaccessible from this scope, on `Cannot access private property C::$n` —
 * for a statement php runs.
 *
 * The write-back rides the same pending-entry rail property HOOKS use: the
 * current value goes into a fresh SCRATCH memobj the modify op mutates in
 * place, and the entry makes that op's tail (PH7_HOOK_RMW_WRITEBACK) dispatch
 * __set with the computed value.
 *
 * __get is required: with only __set php warns `Undefined property` and reads
 * null, which is not this path. With __get alone the write-back is the ordinary
 * write, which creates the property (or, where PHL's scope policy refuses a
 * dynamic property, raises that refusal after __get answered).
 *
 * *pOut takes __get's value and *pnScratch the slot the modify op must address;
 * the caller does its own stack surgery afterwards, because pName still aliases
 * the NAME operand when the name is dynamic (`$o->$k++`) and releasing that
 * operand first would leave it dangling. *pnScratch stays SXU32_HIGH when __get
 * threw (nothing is armed — the fetch-point router lands the parked throw and
 * php's __set never runs) or when the scratch reservation failed.
 */
static void VmMagicRmwArm(
	ph7_vm *pVm,
	ph7_class_instance *pThis,
	ph7_class *pClass,
	const SyString *pName,
	ph7_value *pOut,
	sxu32 *pnScratch,
	void *pOwnerStack,
	void *pInstrs,
	sxu32 nPc
	)
{
	ph7_value *pScr;
	VmHookRmw sRmw;
	*pnScratch = SXU32_HIGH;
	VmMagicGuardPush(pVm,(void *)pThis,pName,'g');
	PH7_ClassInstanceCallMagicMethod(&(*pVm),pClass,pThis,"__get",sizeof("__get")-1,pName,pOut);
	VmMagicGuardPop(pVm);
	if( pVm->nBoundaryRc != 0 ){
		PH7_MemObjRelease(pOut);
		return;
	}
	pScr = PH7_ReserveMemObj(&(*pVm));
	if( pScr == 0 ){
		/* OOM: loud allocator diagnostics already fired; the value still stands. */
		return;
	}
	PH7_MemObjStore(pOut,pScr);
	sRmw.iKind = VM_HOOK_PEND_RMW_MAGIC;
	sRmw.pThis = pThis;
	sRmw.pAttr = 0;
	sRmw.nBackIdx = SXU32_HIGH;
	sRmw.nScratchIdx = pScr->nIdx;
	SyBlobInit(&sRmw.sName,&pVm->sAllocator);
	SyBlobAppend(&sRmw.sName,(const void *)pName->zString,pName->nByte);
	sRmw.pOwnerStack = pOwnerStack;
	sRmw.pInstrs = pInstrs;
	sRmw.nJmpPc = nPc;  /* the modify op ... */
	sRmw.nPc = nPc;     /* ... is the whole window */
	pThis->iRef++;
	SySetPut(&pVm->aHookRmw,(const void *)&sRmw);
	*pnScratch = pScr->nIdx;
}
/*
 * The property php's `C::$name` form finds. That form reads the class's whole
 * property table -- instance properties and constants included, answering on
 * visibility before static-ness (see the arm that uses it) -- and php's table
 * carries a base's PRIVATE instance property as a SHADOW entry, so `B::$q` on
 * `class A { private $q; }` is "Cannot access private property B::$q" and not the
 * undeclared-static sentence. Here that member lives under its mangled STORAGE
 * name, which the plain probe cannot see, so the ancestry answers for it: the
 * nearest base that declares one under the plain name.
 */
static ph7_class_attr * VmClassAttrWithShadow(ph7_class *pClass,const char *zName,sxu32 nName)
{
	ph7_class *pWalk;
	ph7_class_attr *pAttr = PH7_ClassExtractAttribute(pClass,zName,nName);
	if( pAttr ){
		return pAttr;
	}
	for( pWalk = pClass->pBase ; pWalk ; pWalk = pWalk->pBase ){
		pAttr = PH7_ClassExtractAttribute(pWalk,zName,nName);
		if( pAttr ){
			return (pAttr->iProtection == PH7_CLASS_PROT_PRIVATE
			     && (pAttr->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT)) == 0)
				? pAttr : 0;
		}
	}
	return 0;
}
/*
 * May the executing scope touch this class-level member reached through an
 * INSTANCE (`$o->s` on a static, or on a class constant)?
 *
 * The ordinary attribute rule, plus php's shadow re-lookup: when the member the
 * object's class holds under this name is a private one the scope may not touch,
 * php asks the SCOPE's own table for the name and uses what it finds there. With
 * `class A { private static $q; } class B extends A { private static $q; }` that
 * is how `$b->q` from inside A reaches A's own -- the as-non-static notice and
 * then the ordinary undefined-property answer, rather than a visibility refusal
 * about B's.
 */
static int VmStaticThroughInstanceVisible(ph7_vm *pVm,ph7_class *pClass,
	ph7_class_attr *pAttr,const SyString *pName)
{
	ph7_class *pScope;
	ph7_class_attr *pShadow;
	if( PH7_VmClassAttrAccess(&(*pVm),pClass,pAttr,FALSE) ){
		return 1;
	}
	if( pAttr->iProtection != PH7_CLASS_PROT_PRIVATE || pName->nByte < 1 ){
		return 0;
	}
	pScope = PH7_VmCallerScope(&(*pVm));
	if( pScope == 0 || !PH7_VmInstanceOf(pClass,pScope) ){
		return 0;
	}
	pShadow = PH7_ClassExtractAttribute(pScope,pName->zString,pName->nByte);
	return pShadow != 0
		&& pShadow != pAttr
		&& pShadow->iProtection == PH7_CLASS_PROT_PRIVATE
		&& PH7_VmMemberOwnerClass(pShadow->pDeclClass,pScope) == pScope;
}
/*
 * `$o->p =& $x` where only a user __get answers for p (missing, or out of scope):
 * php's get_property_ptr_ptr has no slot to hand out, so it falls back to
 * read_property -- __get RUNS, a by-value answer is the indirect-modification
 * notice -- and the bind is then refused. Parks the throw (or __get's own).
 * VmRefTargetIsOverloaded asks whether this route applies.
 */
static int VmRefTargetIsOverloaded(ph7_vm *pVm,ph7_class *pClass,ph7_class_instance *pThis,
	const SyString *pName)
{
	ph7_class_method *pGet = PH7_ClassExtractMethod(pClass,"__get",sizeof("__get")-1);
	return pGet != 0 && (pGet->sFunc.iFlags & VM_FUNC_NATIVE) == 0
		&& !VmMagicGuardHeld(pVm,(void *)pThis,pName,'g');
}
static void VmRefTargetOverloaded(ph7_vm *pVm,ph7_class *pClass,ph7_class_instance *pThis,
	const SyString *pName)
{
	ph7_class_method *pGet = PH7_ClassExtractMethod(pClass,"__get",sizeof("__get")-1);
	ph7_value sRet;
	SyBlob sErr;
	PH7_MemObjInit(pVm,&sRet);
	VmMagicGuardPush(pVm,(void *)pThis,pName,'g');
	PH7_ClassInstanceCallMagicMethod(&(*pVm),pClass,pThis,"__get",sizeof("__get")-1,pName,&sRet);
	VmMagicGuardPop(pVm);
	if( pVm->nBoundaryRc != 0 ){
		PH7_MemObjRelease(&sRet);
		return;
	}
	if( pGet && (pGet->sFunc.iFlags & VM_FUNC_REF_RETURN) == 0 ){
		PH7_VmOverloadedPropNotice(&(*pVm),pClass,pName,&sRet);
	}
	PH7_MemObjRelease(&sRet);
	SyBlobInit(&sErr,&pVm->sAllocator);
	SyBlobAppend(&sErr,"Cannot assign by reference to overloaded object",
		sizeof("Cannot assign by reference to overloaded object")-1);
	VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"Error",sizeof("Error")-1,&sErr));
}
/*
 * php's `Accessing static property C::$s as non static`, for an instance access
 * that reached a declared static. Silent where php is silent: isset()/empty(), and
 * any class that declares the MAGIC accessor this context would dispatch (php passes
 * `silent = ce->__get/__set/__unset != NULL` to its property-offset lookup). Once per
 * access, too: the deferred call-argument PRE-PASS (PH7_MEMBER_DEFPATH) re-runs this
 * op for the same source `$o->s` and the value pass carries the notice -- the BY-REF
 * form has no value pass and notices at its own site (VmBindPropByRef). A PRESENT
 * property (bPresent: a dynamic one beside the static) is never re-walked, so its
 * pre-pass is the only pass and notices.
 */
static void VmStaticAsInstanceNotice(ph7_vm *pVm,const VmInstr *pInstr,ph7_class *pClass,
	ph7_class_attr *pAttr,int bPresent)
{
	const char *zMagic;
	if( VmMemberCtxIsLookup(pInstr->iP2) || (pInstr->iP2 == PH7_MEMBER_DEFPATH && !bPresent) ){
		return;
	}
	if( pInstr->iP2 == PH7_MEMBER_UNSET ){
		zMagic = "__unset";
	}else if( pInstr->iP2 == PH7_MEMBER_LIST_TARGET || VmMemberNextIsWrite(pInstr + 1) ){
		zMagic = "__set";
	}else{
		zMagic = "__get";
	}
	if( PH7_ClassExtractMethod(pClass,zMagic,(sxu32)SyStrlen(zMagic)) == 0 ){
		VmErrorFormat(&(*pVm),PH7_CTX_NOTICE,
			"Accessing static property %z::$%z as non static",
			&pClass->sDisp,&pAttr->sName);
	}
}
/*
 * Would a magic method answer this access to pName? The method php asks depends on
 * the access: __unset for unset(), __get for a read and for a fetch that writes
 * THROUGH the property (a subscript or a reference), __isset for isset()/empty()/??,
 * __set for a store -- each only while its own guard for that name is down. A quiet
 * read whose __isset is absent or busy is __get's.
 */
static int VmMemberMagicAnswers(ph7_vm *pVm,ph7_class_instance *pThis,ph7_class *pClass,
	VmInstr *pInstr,SyString *pName)
{
	const char *zMagic;
	sxu8 cGuard;
	if( pName->nByte == 0 ){
		return 0;
	}
	if( pInstr->iP2 == PH7_MEMBER_UNSET ){
		zMagic = "__unset"; cGuard = 'u';
	}else if( VmMemberFetchForWrite(pInstr) ){
		zMagic = "__get"; cGuard = 'g';
	}else if( pInstr->iP2 == PH7_MEMBER_ISSET || pInstr->iP2 == PH7_MEMBER_EMPTY
	       || pInstr->iP2 == PH7_MEMBER_COALESCE ){
		zMagic = "__isset"; cGuard = 'i';
	}else if( pInstr->iP2 == PH7_MEMBER_WRITE || pInstr->iP2 == PH7_MEMBER_REF_TARGET
	       || pInstr->iP2 == PH7_MEMBER_LIST_TARGET || VmMemberNextIsWrite(pInstr + 1) ){
		zMagic = "__set"; cGuard = 's';
	}else{
		zMagic = "__get"; cGuard = 'g';
	}
	if( pInstr->iP2 == PH7_MEMBER_COALESCE
	 && !(PH7_ClassExtractMethod(pClass,zMagic,(sxu32)SyStrlen(zMagic))
	   && !VmMagicGuardHeld(pVm,(void *)pThis,pName,cGuard)) ){
		zMagic = "__get"; cGuard = 'g';
	}
	return PH7_ClassExtractMethod(pClass,zMagic,(sxu32)SyStrlen(zMagic)) != 0
		&& !VmMagicGuardHeld(pVm,(void *)pThis,pName,cGuard);
}
/*
 * OP_MEMBER: body moved verbatim from the OP_MEMBER arm of
 * VmByteCodeExecBody; arm-terminal breaks became VM_EXIT_BREAK.
 */
/* The slot the executing scope means by pName on pThis (a parent's private is keyed
 * under its own mangled name), or 0. */
static VmClassAttr * VmLazyScopedSlot(ph7_vm *pVm,ph7_class_instance *pThis,SyString *pName)
{
	SyHashEntry *pEntry = PH7_ClassInstanceScopedAttrEntry(&(*pVm),pThis,pName->zString,pName->nByte,
		pName->nByte > 0 ? SyHashKey(&pThis->hAttr,(const void *)pName->zString,pName->nByte) : 0);
	return pEntry ? (VmClassAttr *)pEntry->pUserData : 0;
}
/*
 * Does an access to a LAZY object (an uninitialized one, or an initialized proxy)
 * stop short of the backing store? php reaches for it last: a name the class
 * declares with HOOKS runs its hook (whose own backing access is what initializes
 * or forwards), and a name it does not declare goes to the magic method first when
 * there is one -- __get for a read, __set for a write, __isset for
 * isset()/empty()/??, __unset for unset() -- unless that method's guard is up.
 */
static int VmLazyAccessSkips(ph7_vm *pVm,ph7_class_instance *pThis,ph7_class *pClass,
	VmInstr *pInstr,SyString *pName,VmClassAttr *pLzSlot)
{
	int bLzSkip = 0;
	SyString sName = *pName;
	{
		ph7_class_attr *pLzDecl = PH7_ClassExtractAttribute(pClass,sName.zString,sName.nByte);
		int bLzWrite = pInstr->iP2 == PH7_MEMBER_WRITE
			|| pInstr->iP2 == PH7_MEMBER_REF_TARGET
			|| pInstr->iP2 == PH7_MEMBER_LIST_TARGET
			|| VmMemberNextIsWrite(pInstr + 1)
			|| VmMemberFetchForWrite(pInstr);
		if( pLzDecl && (pLzDecl->iFlags & PH7_CLASS_ATTR_STATIC) == 0
		 && (pLzDecl->iFlags & (PH7_CLASS_ATTR_HOOK_VIRTUAL
		     | (bLzWrite ? PH7_CLASS_ATTR_HOOK_SET : PH7_CLASS_ATTR_HOOK_GET)))
		 && !VmHookGuardHeld(pVm,(void *)pThis,pLzDecl) ){
			/* (inside the property's own hook it is the backing store) */
			bLzSkip = 1;
		}else if( pLzSlot == 0 && sName.nByte > 0 ){
			const char *zLzMagic;
			sxu8 cLzGuard;
			if( pInstr->iP2 == PH7_MEMBER_UNSET ){
				zLzMagic = "__unset"; cLzGuard = 'u';
			}else if( VmMemberFetchForWrite(pInstr) ){
				/* a reference or a subscript write fetches the property itself, which
				 * php asks __get for (get_property_ptr_ptr), never __set */
				zLzMagic = "__get"; cLzGuard = 'g';
			}else if( pInstr->iP2 == PH7_MEMBER_ISSET || pInstr->iP2 == PH7_MEMBER_EMPTY
			       || pInstr->iP2 == PH7_MEMBER_COALESCE ){
				zLzMagic = "__isset"; cLzGuard = 'i';
			}else if( bLzWrite ){
				zLzMagic = "__set"; cLzGuard = 's';
			}else{
				zLzMagic = "__get"; cLzGuard = 'g';
			}
			/* (inside that very magic method its guard is up, and the name
			 * reaches the backing store -- which initializes) */
			if( pInstr->iP2 == PH7_MEMBER_COALESCE
			 && !(PH7_ClassExtractMethod(pClass,zLzMagic,(sxu32)SyStrlen(zLzMagic))
			   && !VmMagicGuardHeld(pVm,(void *)pThis,&sName,cLzGuard)) ){
				/* a quiet READ (`$o->p[k] ?? d`, `isset($o->p[k])`) whose __isset is
				 * absent or busy is __get's to answer, as it is on a plain object */
				zLzMagic = "__get"; cLzGuard = 'g';
			}
			if( PH7_ClassExtractMethod(pClass,zLzMagic,(sxu32)SyStrlen(zLzMagic))
			 && !VmMagicGuardHeld(pVm,(void *)pThis,&sName,cLzGuard) ){
				bLzSkip = 1;
				if( (pThis->iFlags & (VM_INSTANCE_LAZY_PROXY|VM_INSTANCE_LAZY_GHOST)) == VM_INSTANCE_LAZY_PROXY ){
					/* ...and an initialized proxy whose REAL INSTANCE is inside that
					 * magic method already forwards straight to it (GH-21478) */
					ph7_class_instance *pReal = PH7_ClassInstanceLazyTarget(pVm,pThis);
					if( pReal != pThis && VmMagicGuardHeld(pVm,(void *)pReal,&sName,cLzGuard) ){
						bLzSkip = 0;
					}
				}
			}
		}
	}
	return bLzSkip;
}
/* The read-modify-write stores a property target can feed (`$o->p .= $v`) */
static int VmOpIsCompoundStore(sxi32 iOp)
{
	return iOp == PH7_OP_CAT_STORE || iOp == PH7_OP_ADD_STORE || iOp == PH7_OP_SUB_STORE
		|| iOp == PH7_OP_MUL_STORE || iOp == PH7_OP_DIV_STORE || iOp == PH7_OP_MOD_STORE
		|| iOp == PH7_OP_POW_STORE || iOp == PH7_OP_BAND_STORE || iOp == PH7_OP_BOR_STORE
		|| iOp == PH7_OP_BXOR_STORE || iOp == PH7_OP_SHL_STORE || iOp == PH7_OP_SHR_STORE;
}
PH7_PRIVATE VmOpRc VmExecOpMember(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr)
{
	ph7_value *pTos = pState->pTos;
	ph7_value *pStack = pState->pStack;
	VmInstr *aInstr = pState->aInstr;
	sxi32 pc = pState->pc;
	sxi32 rc;
	ph7_class_instance *pThis;
	ph7_value *pNos;
	SyString sName;
	int bStaticHidden = 0; /* a `::$name` already refused for VISIBILITY */
	VmClassAttr *pUnsetTyped = 0; /* a typed property unset() emptied, which __get answers for */
	if( !pInstr->iP1 ){
		pNos = &pTos[-1];
#ifdef UNTRUST
		if( pNos < pStack ){
			VM_EXIT_ABORT;
		}
#endif
		/* What a dynamic NAME may BE, decided before the receiver is looked at --
		 * php settles this in the opcode handler's first lines, and the two name
		 * positions settle it differently.
		 *
		 * A METHOD name must ALREADY be a string: zend's INIT_METHOD_CALL refuses
		 * anything else outright with `Method name must be a string`, before the
		 * receiver's type, before __call, and before the name would be looked up.
		 * A PROPERTY name is COERCED instead, with the user-visible rules -- an
		 * array warns `Array to string conversion` and renders "Array", a float,
		 * bool or null spells itself out, an object hands over its __toString()
		 * and one without it is php's catchable `Object of class X could not be
		 * converted to string`.
		 *
		 * PHL read the name slot's RAW BLOB, which is empty for every value that
		 * is not already a string, so `$o->{5}`, `$o->{1.5}`, `$o->{true}` and
		 * `$o->{$stringable}` all named the property "" -- one shared property per
		 * object, silently, on every access shape (read, write, isset, unset,
		 * increment, by-ref) -- and `$o->{[1]}` on an object with no such property
		 * SEGFAULTED, because an empty blob hands out a NULL pointer that the
		 * dynamic-property path dereferences.
		 *
		 * php's own exception is the one shape that answers before it ever asks
		 * for the name: a lookup (isset/empty/`??`) or an unset() whose receiver
		 * is not an object short-circuits, so no coercion and no diagnostic. A
		 * `?->` on null never reaches here at all -- OP_NULLSAFE_JMP has already
		 * jumped past both the name expression and this op.
		 */
		if( pInstr->iP2 == PH7_MEMBER_METHOD ){
			if( (pTos->iFlags & MEMOBJ_STRING) == 0 ){
				sxi32 rcMn;
				VmPopOperand(&pTos,1);
				PH7_MemObjRelease(pTos);
				MemObjSetType(pTos,MEMOBJ_NULL);
				pTos->nIdx = SXU32_HIGH;
				rcMn = VmThrowFromVm(&(*pVm),"Error","Method name must be a string",
					sizeof("Method name must be a string")-1);
				if( rcMn == SXERR_ABORT ){ VM_EXIT_ABORT; }
				rc = rcMn;
				PH7_THROW_ROUTE_MIDEXPR(rc)
			}
		}else if( (pNos->iFlags & MEMOBJ_OBJ)
		       || (pInstr->iP2 != PH7_MEMBER_UNSET && !VmMemberCtxIsLookup(pInstr->iP2)) ){
			sxi32 rcNm = PH7_MemObjToStringUV(pTos);
			if( rcNm != SXRET_OK ){
				VmPopOperand(&pTos,1);
				PH7_MemObjRelease(pTos);
				MemObjSetType(pTos,MEMOBJ_NULL);
				pTos->nIdx = SXU32_HIGH;
				if( rcNm == PH7_ABORT ){ VM_EXIT_ABORT; }
				rc = rcNm;
				PH7_THROW_ROUTE_MIDEXPR(rc)
			}
		}
		if( &pTos[-2] >= pStack && (pTos[-2].iFlags & MEMOBJ_AUX_DEFERRED)
		 && VmOpIsCompoundStore(pInstr[1].iOp) ){
			/* A property's compound assignment (`$o->{$k} .= $v`) reads a plain-variable
			 * VALUE after the name and before the property: php's ASSIGN_OBJ_OP takes
			 * its OP_DATA there. The compiler left the load unread (OP_LOAD iP2 = 5). */
			sxi32 rcDv = PH7_VmResolveDeferredArgs(&(*pVm),&pTos[-2],&pTos[-1],0,0,0,0,1,0);
			if( rcDv != SXRET_OK ){
				if( rcDv == PH7_ABORT || rcDv == SXERR_ABORT ){ VM_EXIT_ABORT; }
				VmPopOperand(&pTos,2);
				PH7_MemObjRelease(pTos);
				MemObjSetType(pTos,MEMOBJ_NULL);
				pTos->nIdx = SXU32_HIGH;
				rc = rcDv;
				PH7_THROW_ROUTE_MIDEXPR(rc)
			}
		}
		if( pInstr->iP2 == PH7_MEMBER_DEFPATH
		 && (pNos->iFlags & (MEMOBJ_AUX_DEFPATH|MEMOBJ_AUX_DEFERRED)) ){
			/* D1 commit 2: deferred property arg ($o->p) whose base is itself a deferred lvalue
			 * (a nested chain `$a["k"]->p`, or an undefined base object). Append a property step
			 * to the base's captured path; OP_CALL re-walks it. */
			SyString sProp;
			VmDeferredPath *pPath = 0;
			SyStringInitFromBuf(&sProp,(const char *)SyBlobData(&pTos->sBlob),SyBlobLength(&pTos->sBlob));
			if( pNos->iFlags & MEMOBJ_AUX_DEFPATH ){
				pPath = (VmDeferredPath *)pNos->x.pOther;
				VmDeferPathPushProp(pPath,&sProp);
			}else{
				SyString sRootName;
				SyStringInitFromBuf(&sRootName,(const char *)pNos->x.pOther,
					pNos->x.pOther ? SyStrlen((const char *)pNos->x.pOther) : 0);
				pPath = VmDeferPathNew(&(*pVm),1,SXU32_HIGH,&sRootName);
				if( pPath ){
					pNos->iFlags &= ~MEMOBJ_AUX_DEFERRED; /* borrowed name */
					pNos->x.pOther = pPath;
					pNos->iFlags |= MEMOBJ_AUX_DEFPATH;
					pNos->nIdx = SXU32_HIGH;
					VmDeferPathPushProp(pPath,&sProp);
				}
			}
			VmPopOperand(&pTos,1); /* drop the property name; the carrier stays as pTos */
			VM_EXIT_BREAK;
		}
		if( pNos->iFlags & MEMOBJ_OBJ ){
			ph7_class *pClass;
			/* Class already instantiated */
			pThis = (ph7_class_instance *)pNos->x.pOther;
			/* Point to the instantiated class */
			pClass = pThis->pClass;
			/* Extract attribute name first */
			SyStringInitFromBuf(&sName,(const char *)SyBlobData(&pTos->sBlob),SyBlobLength(&pTos->sBlob));
			if( PH7_VmIsIncompleteClass(&(*pVm),pClass) ){
				/* __PHP_Incomplete_Class: every property access and method call is
				 * php's incomplete-object diagnostic — the carrier's OWN entries are
				 * for the engine's surfaces only. A READ (isset/empty/?? included)
				 * is an E_WARNING answering NULL; every WRITE shape and unset() is
				 * a catchable Error; a method call is its own Error, raised where
				 * the undefined-method twin raises (before any argument runs). The
				 * DEFPATH pre-pass defers like a MISSING property would — the slot
				 * fast path must not hand out the carrier's storage — so the by-ref
				 * resolve (VmBindPropByRef) raises the Error and the by-value
				 * re-drive lands back here in READ context for the warning.
				 * `??=` reads before it refuses, so it takes BOTH, php's order. */
				VmInstr *pIncNext = pInstr + 1;
				if( pInstr->iP2 == PH7_MEMBER_DEFPATH && pNos->nIdx != SXU32_HIGH ){
					SyString sIncProp;
					VmDeferredPath *pIncPath = VmDeferPathNew(&(*pVm),0,pNos->nIdx,0);
					SyStringInitFromBuf(&sIncProp,sName.zString,sName.nByte);
					if( pIncPath && VmDeferPathPushProp(pIncPath,&sIncProp) == SXRET_OK ){
						VmPopOperand(&pTos,1);       /* drop the property name */
						pThis->iRef++;
						PH7_MemObjRelease(pTos);     /* collapse the object slot into the carrier */
						pTos->x.pOther = pIncPath;
						pTos->iFlags = MEMOBJ_NULL | MEMOBJ_AUX_DEFPATH;
						pTos->nIdx = SXU32_HIGH;
						PH7_ClassInstanceUnref(pThis);
						VM_EXIT_BREAK;
					}
					if( pIncPath ){
						VmFreeDeferredPath(pIncPath);
					}
					/* allocation failure (or a temporary base below): the read
					 * verdict is all that is left — fall through to warn + NULL. */
				}
				int bIncCall = (pInstr->iP2 == PH7_MEMBER_METHOD);
				int bIncCoalW = (pInstr->iP2 == PH7_MEMBER_WRITE && pIncNext->iOp == PH7_OP_NULLC_JMP);
				int bIncModify = pInstr->iP2 != PH7_MEMBER_DEFPATH
					&& (pInstr->iP2 == PH7_MEMBER_UNSET
					 || pInstr->iP2 == PH7_MEMBER_WRITE
					 || pInstr->iP2 == PH7_MEMBER_REF_TARGET
					 || pInstr->iP2 == PH7_MEMBER_LIST_TARGET
					 || VmMemberNextIsWrite(pIncNext)
					 || VmMemberFetchForWrite(pInstr));
				if( bIncCall ){
					SyBlob sIncErr;
					sxi32 rcInc;
					SyBlobInit(&sIncErr,&pVm->sAllocator);
					PH7_VmIncompleteMsg(&(*pVm),pThis,"call a method",&sIncErr);
					VmPopOperand(&pTos,1);
					PH7_MemObjRelease(pTos);
					pTos->nIdx = SXU32_HIGH;
					rcInc = VmThrowFromVm(&(*pVm),"Error",(const char *)SyBlobData(&sIncErr),
						SyBlobLength(&sIncErr));
					SyBlobRelease(&sIncErr);
					if( rcInc == SXERR_ABORT ){ VM_EXIT_ABORT; }
					rc = rcInc;
					PH7_THROW_ROUTE_MIDEXPR(rc)
				}
				if( bIncCoalW ){
					PH7_VmIncompleteAccessWarn(&(*pVm),pThis,0);
				}
				if( bIncModify ){
					SyBlob sIncErr;
					SyBlobInit(&sIncErr,&pVm->sAllocator);
					PH7_VmIncompleteMsg(&(*pVm),pThis,"modify a property",&sIncErr);
					VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"Error",sizeof("Error")-1,&sIncErr));
				}else{
					PH7_VmIncompleteAccessWarn(&(*pVm),pThis,0);
				}
				VmPopOperand(&pTos,1);   /* pop the attribute name */
				PH7_MemObjRelease(pTos); /* the object slot becomes the NULL answer */
				pTos->nIdx = SXU32_HIGH;
				VM_EXIT_BREAK;
			}
			if( (pThis->iFlags & VM_INSTANCE_LAZY_GHOST) && pInstr->iP2 != PH7_MEMBER_METHOD ){
				/* php 8.4: touching a property of a lazy GHOST runs its initializer
				 * first -- read, write, isset, unset, by-reference alike -- unless
				 * the property named is one the program already took out of the
				 * lazy set (skipLazyInitialization(),
				 * setRawValueWithoutLazyInitialization()). A method call does not:
				 * only what the method then touches does. */
				/* the slot the executing scope means: a parent's private is keyed
				 * under its own mangled name */
				SyHashEntry *pLzEntry = PH7_ClassInstanceScopedAttrEntry(&(*pVm),pThis,
					sName.zString,sName.nByte,
					sName.nByte > 0 ? SyHashKey(&pThis->hAttr,(const void *)sName.zString,sName.nByte) : 0);
				VmClassAttr *pLzSlot = pLzEntry ? (VmClassAttr *)pLzEntry->pUserData : 0;
				int bLzSkip = VmLazyAccessSkips(&(*pVm),pThis,pClass,pInstr,&sName,pLzSlot);
				if( !bLzSkip && (pLzSlot == 0 || (pLzSlot->iState & VM_CLASS_ATTR_LAZY)) ){
					sxi32 rcLz;
					pThis->iRef++;   /* the initializer may drop every other holder */
					rcLz = PH7_ClassInstanceLazyInit(&(*pVm),pThis,1);
					PH7_ClassInstanceUnref(pThis);
					if( rcLz == SXERR_INVALID ){
						rcLz = PH7_ClassInstanceLazyThrow(&(*pVm),0);
					}
					if( rcLz == PH7_ABORT ){ VM_EXIT_ABORT; }
					if( rcLz == PH7_EXCEPTION ){
						VmPopOperand(&pTos,1);
						PH7_MemObjRelease(pTos);
						MemObjSetType(pTos,MEMOBJ_NULL);
						pTos->nIdx = SXU32_HIGH;
						rc = rcLz;
						PH7_THROW_ROUTE_MIDEXPR(rc)
					}
				}
			}
			if( (pThis->iFlags & (VM_INSTANCE_LAZY_PROXY|VM_INSTANCE_LAZY_GHOST)) == VM_INSTANCE_LAZY_PROXY
			 && pInstr->iP2 != PH7_MEMBER_METHOD
			 && PH7_ClassInstanceLazyTarget(&(*pVm),pThis) == pThis ){
				/* A proxy whose factory is RUNNING is no lazy object to php: a write
				 * lands on its own slot, which shows from then on (and stays if the
				 * factory fails; a factory that succeeds wipes it). */
				VmClassAttr *pOwnSlot = VmLazyScopedSlot(&(*pVm),pThis,&sName);
				if( pOwnSlot && (pOwnSlot->iState & VM_CLASS_ATTR_LAZY)
				 && (pInstr->iP2 == PH7_MEMBER_WRITE || VmMemberNextIsWrite(pInstr + 1)
				  || VmMemberFetchForWrite(pInstr)) ){
					pOwnSlot->iState &= ~(VM_CLASS_ATTR_LAZY|VM_CLASS_ATTR_UNSEEN);
				}
			}
			if( (pThis->iFlags & (VM_INSTANCE_LAZY_PROXY|VM_INSTANCE_LAZY_GHOST)) == VM_INSTANCE_LAZY_PROXY
			 && pInstr->iP2 != PH7_MEMBER_METHOD
			 && !VmLazyAccessSkips(&(*pVm),pThis,pClass,pInstr,&sName,
					VmLazyScopedSlot(&(*pVm),pThis,&sName)) ){
				/* An initialized lazy PROXY holds no property of its own: php forwards
				 * every access to the real instance it was given. Re-target the object
				 * slot and carry on down the ordinary path against that instance. */
				ph7_class_instance *pReal = PH7_ClassInstanceLazyTarget(&(*pVm),pThis);
				if( pReal && pReal != pThis ){
					ph7_class_instance *pProxy = pThis;
					pReal->iRef++;
					pNos->x.pOther = pReal;
					PH7_ClassInstanceUnref(pProxy);
					pThis = pReal;
					pClass = pReal->pClass;
					if( pThis->iFlags & VM_INSTANCE_LAZY_GHOST ){
						/* the real instance was itself made lazy again (reset behind
						 * its proxy): the access initializes it in turn, and goes on
						 * to whatever that gave */
						sxi32 rcLz;
						pThis->iRef++;
						rcLz = PH7_ClassInstanceLazyInit(&(*pVm),pThis,1);
						PH7_ClassInstanceUnref(pThis);
						if( rcLz == SXERR_INVALID ){
							rcLz = PH7_ClassInstanceLazyThrow(&(*pVm),0);
						}
						if( rcLz == PH7_ABORT ){ VM_EXIT_ABORT; }
						if( rcLz == PH7_EXCEPTION ){
							VmPopOperand(&pTos,1);
							PH7_MemObjRelease(pTos);
							MemObjSetType(pTos,MEMOBJ_NULL);
							pTos->nIdx = SXU32_HIGH;
							rc = rcLz;
							PH7_THROW_ROUTE_MIDEXPR(rc)
						}
						pReal = PH7_ClassInstanceLazyTarget(&(*pVm),pThis);
						if( pReal && pReal != pThis ){
							pReal->iRef++;
							pNos->x.pOther = pReal;
							PH7_ClassInstanceUnref(pThis);
							pThis = pReal;
							pClass = pReal->pClass;
						}
					}
				}
			}
			if( pInstr->iP2 == PH7_MEMBER_METHOD ){
				/* Method call */
				ph7_class_method *pMeth = 0;
				int bFwdCall = 0; /* re-targeted to a dual iterator's inner: no scope check */
				if( sName.nByte > 0 && !PH7_ClassMethodIsHook(sName.zString,sName.nByte) ){
					/* Extract the target method. A property hook's hidden method is no
					 * method in php: its name is undefined here, or __call's. */
					pMeth = PH7_ClassExtractMethod(pClass,sName.zString,sName.nByte);
				}
				if( pMeth == 0 ){
					/* php's dual iterators forward an unknown method to the one they
					 * WRAP (spl_dual_it_get_method), ahead of the undefined-method
					 * Error -- but after a __call of the iterator's own, which the
					 * standard lookup they ask first already answers. Re-target the
					 * receiver slot the call below binds `$this` from and carry on down
					 * the ordinary path, so the visibility rules and the screened-name
					 * marking are the same ones every other method call takes. */
					ph7_class_instance *pFwdInner = 0;
					ph7_class_method *pFwdMeth = 0;
					if( PH7_ClassExtractMethod(pClass,"__call",sizeof("__call")-1) == 0
					 && PH7_SplOuterForward(&(*pVm),pThis,&sName,&pFwdInner,&pFwdMeth) ){
						ph7_class_instance *pOuter = pThis;
						pFwdInner->iRef++;      /* the stack slot's new reference */
						pNos->x.pOther = pFwdInner;
						PH7_ClassInstanceUnref(pOuter); /* ...and drop its old one */
						pThis = pFwdInner;
						pClass = pFwdInner->pClass;
						pMeth = pFwdMeth;
						/* php's forward is a direct zend_call_method with no calling
						 * scope, so the inner's own visibility does not apply: a
						 * PROTECTED method on the wrapped iterator answers. */
						bFwdCall = 1;
					}
				}
				if( pMeth == 0 ){
					ph7_class_method *pCallMagic = PH7_ClassExtractMethod(pClass,"__call",sizeof("__call")-1);
					if( pCallMagic ){
						/* php: a missing method dispatches __call($name, $args) — the
						 * args are only collected by the following OP_CALL, so stash the
						 * receiver + class + original name and MARK the callee slot
						 * (band A #3b; pre-fix the name-only call discarded everything
						 * and the call site failed with "Invalid function name"). Stack:
						 * pop the method name, then the receiver slot becomes the marked
						 * carrier OP_CALL routes through the packing body. */
						VmMagicCall *pPend = VmMagicCallNew(&(*pVm),pThis,pClass,&sName);
						if( pPend == 0 ){
							VM_EXIT_ABORT;
						}
						VmPopOperand(&pTos,1);
						PH7_MemObjRelease(pTos);
						pTos->x.pOther = pPend;
						pTos->iFlags = MEMOBJ_NULL|MEMOBJ_AUX_MAGICCALL;
					}else{
						{
							/* php raises a catchable Error here; PH7 printed a notice and CARRIED ON
							 * with NULL, so the call silently produced nothing. */
							SyBlob sErrM;
							sxi32 rcErr;
							SyBlobInit(&sErrM,&pVm->sAllocator);
							SyBlobFormat(&sErrM,"Call to undefined method %z::%z()",&pClass->sDisp,&sName);
							VmPopOperand(&pTos,1);
							PH7_MemObjRelease(pTos);
							pTos->nIdx = SXU32_HIGH;
							rcErr = VmThrowFromVm(&(*pVm),"Error",(const char *)SyBlobData(&sErrM),
								SyBlobLength(&sErrM));
							SyBlobRelease(&sErrM);
							if( rcErr == SXERR_ABORT ){ VM_EXIT_ABORT; }
							rc = rcErr;
							PH7_THROW_ROUTE_MIDEXPR(rc)
						}
					}
				}else{
					ph7_class_method *pDeniedCall = 0;
					int bDenied = 0;
					/* php decides a method's visibility against the class that OWNS it,
					 * which for a trait method is the class that composed it — a trait is
					 * a compile-time construct php has flattened away by now. Deciding
					 * against the trait instead made every rule a question of who USES it:
					 * a protected trait method was denied to a SUBCLASS of the composing
					 * class (not a trait user itself) and granted to an unrelated class
					 * that happened to use the same trait. */
					ph7_class *pOwner = 0;
					ph7_class *pPrivScope = 0; /* the caller's class, when its OWN private answered */
					if( !bFwdCall ){
						ph7_class_method *pFound = pMeth;
						pMeth = PH7_VmParentPrivateMethod(&(*pVm),pClass,pMeth,sName.zString,sName.nByte);
						if( pMeth != pFound ){
							pPrivScope = PH7_VmCallerScope(&(*pVm));
						}
					}
					if( !bFwdCall && pMeth->iProtection != PH7_CLASS_PROT_PUBLIC
					 && !PH7_VmClassMemberAccess(&(*pVm),
						(pOwner = PH7_VmMethodScopeName(&(*pVm),pClass,pMeth)),
						&sName,pMeth->iProtection,FALSE) ){
						int bRebound = 0;
						if( pMeth->iProtection == PH7_CLASS_PROT_PRIVATE ){
							/* php: when the instance's class SHADOWS the caller's
							 * private method (child redeclares private m), code in
							 * the caller's class dispatches its OWN private m, not
							 * the shadow. Rebind to the calling scope's method when
							 * that scope declares a private one of this name. */
							VmFrame *pFrameLocal = VmSkipExceptionFrames(pVm->pFrame);
							ph7_vm_func *pCallerFunc = (ph7_vm_func *)pFrameLocal->pUserData;
							if( pCallerFunc && (pCallerFunc->iFlags & VM_FUNC_CLASS_METHOD) && pCallerFunc->pUserData ){
								ph7_class *pScope = (ph7_class *)pCallerFunc->pUserData;
								ph7_class_method *pOwn = PH7_ClassExtractMethod(pScope,sName.zString,sName.nByte);
								/* (a trait's private method is the composing class's own:
								 * `use T` in both the scope and the instance's class
								 * shares one method entry) */
								if( pOwn && pOwn->iProtection == PH7_CLASS_PROT_PRIVATE
								 && PH7_VmMethodScopeName(&(*pVm),pScope,pOwn) == pScope
								 /* (only on an instance of the scope: php's
								  * zend_get_parent_private_method) */
								 && PH7_VmInstanceOf(pClass,pScope) ){
									pMeth = pOwn;
									pPrivScope = pScope;
									bRebound = 1;
								}
							}
						}
						if( !bRebound ){
							/* Inaccessible from this scope: php routes through __call when
							 * declared (band A #3b); without it the refusal is raised right
							 * here, beside the undefined-method and abstract-method twins. */
							pDeniedCall = PH7_ClassExtractMethod(pClass,"__call",sizeof("__call")-1);
							bDenied = pDeniedCall == 0;
						}
					}
					if( bDenied ){
						/* php's visibility Error for `$o->m()`. It is raised HERE, at the
						 * member resolution, and not left to OP_CALL: the method OP_CALL
						 * would re-derive is looked up by the FUNCTION's own name against
						 * its declaring class, which a trait adaptation splits away from
						 * the entry this lookup actually chose — `hi as private pHi` gave
						 * OP_CALL the trait's public `hi`, so the private alias ran from
						 * global scope in silence. The entry that answered is right here,
						 * with its composed protection.
						 *
						 * php names the method as the CALL SPELLS it (`$o->PQ()` on a
						 * private `pQ()` reports `PQ`) and the class that OWNS the method,
						 * which for a trait method is the composing class. */
						SyBlob sErrM;
						sxi32 rcErr;
						ph7_class *pScope = PH7_VmCallerScope(&(*pVm));
						const char *zVis = pMeth->iProtection == PH7_CLASS_PROT_PRIVATE
							? "private" : "protected";
						SyBlobInit(&sErrM,&pVm->sAllocator);
						if( pScope ){
							SyBlobFormat(&sErrM,"Call to %s method %z::%z() from scope %z",
								zVis,&pOwner->sDisp,&sName,&pScope->sDisp);
						}else{
							SyBlobFormat(&sErrM,"Call to %s method %z::%z() from global scope",
								zVis,&pOwner->sDisp,&sName);
						}
						VmPopOperand(&pTos,1);
						PH7_MemObjRelease(pTos);
						pTos->nIdx = SXU32_HIGH;
						rcErr = VmThrowFromVm(&(*pVm),"Error",(const char *)SyBlobData(&sErrM),
							SyBlobLength(&sErrM));
						SyBlobRelease(&sErrM);
						if( rcErr == SXERR_ABORT ){ VM_EXIT_ABORT; }
						rc = rcErr;
						PH7_THROW_ROUTE_MIDEXPR(rc)
					}
					if( pDeniedCall ){
						VmMagicCall *pPend = VmMagicCallNew(&(*pVm),pThis,pClass,&sName);
						if( pPend == 0 ){
							VM_EXIT_ABORT;
						}
						VmPopOperand(&pTos,1);
						PH7_MemObjRelease(pTos);
						pTos->x.pOther = pPend;
						pTos->iFlags = MEMOBJ_NULL|MEMOBJ_AUX_MAGICCALL;
					}else{
						/* Push method name on the stack, MARKED as already screened: the
						 * decision above was made against the entry this lookup chose,
						 * which is the only place a trait adaptation's composed
						 * protection is visible. */
						PH7_MemObjRelease(pTos);
						SyBlobAppend(&pTos->sBlob,SyStringData(&pMeth->sVmName),SyStringLength(&pMeth->sVmName));
						MemObjSetType(pTos,MEMOBJ_STRING);
						pTos->iFlags |= MEMOBJ_AUX_MEMBERCALL;
						/* (reached through the receiver: see the static twin) -- unless the
						 * caller's own private method answered, whose trait composition is
						 * the CALLER's class: `__CLASS__` there names it, not the receiver's */
						pTos->x.pOther = pPrivScope;
					}
				}
				pTos->nIdx = SXU32_HIGH;
			}else{
				/* Attribute access. iP2: 0 = read, 2 = unset, 3 = isset, 4 = empty. */
				VmClassAttr *pObjAttr = 0;
				SyHashEntry *pEntry = 0;
				/* A LAZY native property read before anything installed it, whose
				 * class answers such a read from its zeroed struct rather than
				 * calling the name undefined (PH7_CLASS_ATTR_NATIVE_LAZY_DEFAULT).
				 * Set by the miss handling below and answered after the pop. */
				ph7_class_attr *pLazyDefault = 0;
				/* An UNINITIALIZED typed slot handed to the deferred call-argument rail
				 * below, which records it whether or not the class declares __get: php
				 * consults no magic accessor for a typed property that was never written
				 * (only an unset() one reaches __get there), and the two diagnostics it
				 * DOES have -- one for a by-value binding, one for a by-reference one --
				 * are exactly what the rail exists to tell apart. */
				int bDeferUninit = 0;
				if( pInstr->bDiscard && (pClass->iFlags & PH7_CLASS_ENUM) == 0 ){
					/* a constant expression's `->` reads an enum case and nothing else
					 * (zend_ast_evaluate), asked before the property is looked up */
					sxi32 rcEnum;
					VmPopOperand(&pTos,1);   /* pop the attribute name */
					PH7_MemObjRelease(pTos); /* the object slot becomes the NULL answer */
					pTos->nIdx = SXU32_HIGH;
					rcEnum = VmThrowFromVm(&(*pVm),"Error",
						"Fetching properties on non-enums in constant expressions is not allowed",
						sizeof("Fetching properties on non-enums in constant expressions is not allowed")-1);
					if( rcEnum == SXERR_ABORT ){ VM_EXIT_ABORT; }
					rc = rcEnum;
					PH7_THROW_ROUTE_MIDEXPR(rc)
				}
				if( sName.nByte > 0 && sName.zString[0] == 0
				 && !PH7_VmIsIncompleteClass(&(*pVm),pClass) ){
					/* php refuses a property name beginning with a NUL outright:
					 * `Cannot access property starting with "\0"`. Those bytes are
					 * the ENGINE's private mangling — "\0Cls\0p" is C1::$p and
					 * "\0*\0p" is a protected slot — so a script that could write one
					 * would forge a private member of any class it names, and every
					 * display surface would then render the forgery as the real thing.
					 * Two rules ride with it, both probe-verified: a MAGIC accessor
					 * wins (php dispatches __get/__set/__isset/__unset with the raw
					 * name and says nothing), and a LOOKUP context is silent — isset()
					 * is false, empty() true, `??` takes the default — which is what
					 * the existing miss handling below already answers. The refusal
					 * does not depend on whether such a property exists: php raises it
					 * on the NAME, before any lookup, and the one place a NUL-keyed
					 * property legitimately lives is the __PHP_Incomplete_Class
					 * carrier, whose own gate above has already answered for it.
					 * A METHOD name is not covered — php lets `$o->{"\0m"}()` reach
					 * the ordinary undefined-method Error — so this sits in the
					 * attribute branch only. */
					const char *zNulMagic;
					int cNulGuard;
					if( pInstr->iP2 == PH7_MEMBER_UNSET ){
						zNulMagic = "__unset";
						cNulGuard = 'u';
					}else if( pInstr->iP2 == PH7_MEMBER_LIST_TARGET
					       || VmMemberNextIsWrite(pInstr + 1) ){
						zNulMagic = "__set";
						cNulGuard = 's';
					}else{
						zNulMagic = "__get";
						cNulGuard = 'g';
					}
					/* ...and inside that accessor, for that same name, the recursion
					 * guard keeps php from dispatching it again: the refusal stands */
					if( !VmMemberCtxIsLookup(pInstr->iP2)
					 && (PH7_ClassExtractMethod(pClass,zNulMagic,(sxu32)SyStrlen(zNulMagic)) == 0
					  || VmMagicGuardHeld(pVm,(void *)pThis,&sName,cNulGuard)) ){
						SyBlob sNulErr;
						sxi32 rcNul;
						SyBlobInit(&sNulErr,&pVm->sAllocator);
						SyBlobAppend(&sNulErr,"Cannot access property starting with \"\\0\"",
							sizeof("Cannot access property starting with \"\\0\"")-1);
						VmPopOperand(&pTos,1);   /* pop the attribute name */
						PH7_MemObjRelease(pTos); /* the object slot becomes the NULL answer */
						pTos->nIdx = SXU32_HIGH;
						rcNul = VmThrowFromVm(&(*pVm),"Error",(const char *)SyBlobData(&sNulErr),
							SyBlobLength(&sNulErr));
						SyBlobRelease(&sNulErr);
						if( rcNul == SXERR_ABORT ){ VM_EXIT_ABORT; }
						rc = rcNul;
						PH7_THROW_ROUTE_MIDEXPR(rc)
					}
				}
				/* Extract the target attribute, as the class whose code is RUNNING
				 * sees it: a scope that declares a private of this name owns a slot
				 * of its own on every instance below it (php's mangled storage name)
				 * and means THAT one, whatever the object's class holds under the
				 * plain name. The EMPTY name is a real property name in php —
				 * `$o->{''} = 1` creates one and `$o->{''}` reads it back — and it is
				 * the one name SyHashGet cannot answer for, so it takes a
				 * list-walking lookup inside.
				 *
				 * The name is hashed ONCE, here, and reused by both questions
				 * underneath -- the scope's private-name screen and the slot probe
				 * on this object -- because every property table shares one hash
				 * function and hashing is what a lookup spends. */
				pEntry = PH7_ClassInstanceScopedAttrEntry(&(*pVm),pThis,sName.zString,sName.nByte,
					sName.nByte > 0 ? SyHashKey(&pThis->hAttr,(const void *)sName.zString,sName.nByte) : 0);
				if( pEntry ){
					/* Point to the attribute value */
					pObjAttr = (VmClassAttr *)pEntry->pUserData;
				}
				if( pObjAttr
				 && (pObjAttr->iState & (VM_CLASS_ATTR_UNINIT|VM_CLASS_ATTR_UNSET))
				    == (VM_CLASS_ATTR_UNINIT|VM_CLASS_ATTR_UNSET)
				 && VmMemberMagicAnswers(&(*pVm),pThis,pClass,pInstr,&sName) ){
					/* a typed property unset() emptied: php asks the magic method, as
					 * for a property the object does not have -- and holds its answer
					 * to the property's type */
					if( pObjAttr->pAttr && (pObjAttr->pAttr->iFlags & PH7_CLASS_ATTR_TYPED) ){
						pUnsetTyped = pObjAttr;
					}
					pEntry = 0;
					pObjAttr = 0;
				}
				if( pObjAttr
				 && (pObjAttr->pAttr->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT))
				 && !VmStaticThroughInstanceVisible(&(*pVm),pClass,pObjAttr->pAttr,&sName) ){
					/* A private static this scope may not touch. When it is an INHERITED
					 * one php's instance path does not see it at all: `$b->s` is an
					 * ordinary MISSING property (warn and null, a dynamic write, a silent
					 * unset), with none of the visibility refusal the DECLARING class's
					 * own instance gets. The declaring class's own keeps the refusal. */
					if( PH7_VmMemberOwnerClass(pObjAttr->pAttr->pDeclClass,pClass) != pClass ){
						pEntry = 0;
						pObjAttr = 0;
					}
				}else if( pObjAttr
				 && (pObjAttr->pAttr->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT)) ){
					/* A static property (or a constant) belongs to the CLASS: php does
					 * not find it through an instance at all. It notices the attempt —
					 * `Accessing static property C::$s as non static` — and then treats
					 * the name as an ordinary MISSING property: a read warns and answers
					 * null, isset() is false, a write goes to a dynamic property (which
					 * PHL rejects by the scope policy, like any other undeclared write).
					 * PHL's instance table carries an entry for every declared member
					 * (statics share the class slot), so `$o->s` used to READ and — far
					 * worse — WRITE the class's own static in silence. isset()/empty()
					 * pass silently, as php's do. */
					VmStaticAsInstanceNotice(&(*pVm),pInstr,pClass,pObjAttr->pAttr,0);
					pEntry = 0;
					pObjAttr = 0;
				}else if( pObjAttr && (pObjAttr->pAttr->iFlags & PH7_CLASS_ATTR_DYNAMIC)
				 && SyHashTotalEntry(&pClass->hAttr) > 0 ){
					/* ...and php asks the CLASS first on every access, so once a write
					 * has made a dynamic property beside the static of that name, each
					 * later access still notices before it reaches the dynamic one. */
					ph7_class_attr *pDecl = PH7_ClassExtractAttribute(pClass,sName.zString,sName.nByte);
					if( pDecl && (pDecl->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT))
					     == PH7_CLASS_ATTR_STATIC
					 && VmStaticThroughInstanceVisible(&(*pVm),pClass,pDecl,&sName) ){
						VmStaticAsInstanceNotice(&(*pVm),pInstr,pClass,pDecl,1);
					}
				}
				/* ...and a LAZY SLOT is the second door into the same handler: the
				 * name IS on the object from `new`, in its declared position and
				 * uninitialized, so the miss test above would never fire for it and
				 * the read would raise the uninitialized-typed Error instead of
				 * asking the class. php fills such a slot from its own read_property
				 * (`Dom\Element::$children`), so the first read goes to the handler
				 * and every read after it is answered by the filled slot. */
				if( pObjAttr != 0
				 && (pObjAttr->iState & VM_CLASS_ATTR_UNINIT) != 0
				 && (pObjAttr->pAttr->iFlags & PH7_CLASS_ATTR_NATIVE_LAZYSLOT) != 0
				 && pInstr->iP2 != PH7_MEMBER_UNSET ){
					pEntry = 0;
					pObjAttr = 0;
				}
				if( pObjAttr == 0 && PH7_ClassHasNativeProp(pClass)
				 && !VmMemberCoalOwned(pThis,pInstr,&sName) ){
					/* php's read_property / has_property / write_property /
					 * unset_property handlers, for a class whose properties are not
					 * storage at all: PDORow answers every read from the statement's
					 * current ROW, holds no slot for any of them, and refuses every
					 * write. It comes first among the miss paths, and before the
					 * declared-but-absent one: a name this class owns is neither a
					 * dynamic property to create, nor an "Undefined property" to warn
					 * about, nor a __get to dispatch.
					 *
					 * Which handler php asks is what the CONTEXT says: a plain store,
					 * a destructuring target and a read-modify-write all end in a
					 * write; `??=` reads first and writes only when the read answered
					 * null; a subscript-write base (`$o->p[0] = 1`) is a READ whose
					 * value the subscript then refuses; and isset() stops at the
					 * truth while empty() and `??` take the value. */
					VmInstr *pPropNext = pInstr + 1;
					int bPropStore = (pPropNext->iOp == PH7_OP_STORE && pPropNext->iP2 != 0);
					int bPropCoal = (pInstr->iP2 == PH7_MEMBER_WRITE
						&& pPropNext->iOp == PH7_OP_NULLC_JMP);
					PH7_NativePropCtx sProp;
					ph7_value sPropVal;
					PH7_MemObjInit(&(*pVm),&sPropVal);
					if( pInstr->iP2 == PH7_MEMBER_UNSET ){
						sProp.iMode = PH7_NATIVE_PROP_UNSET;
					}else if( pInstr->iP2 == PH7_MEMBER_LIST_TARGET || bPropStore
					       || VmMemberNextIsRmw(pPropNext) ){
						sProp.iMode = PH7_NATIVE_PROP_WRITE;
					}else if( pInstr->iP2 == PH7_MEMBER_ISSET ){
						sProp.iMode = PH7_NATIVE_PROP_ISSET;
					}else if( pInstr->iP2 == PH7_MEMBER_EMPTY ){
						/* php's empty() asks has_property with a non-zero
						 * check_empty and takes THAT for the answer -- it never
						 * reads the value. The two are not the same question:
						 * `empty($row->queryString)` is TRUE on a name the
						 * handler does not know, while reading it works. */
						sProp.iMode = PH7_NATIVE_PROP_NOTEMPTY;
					}else{
						sProp.iMode = PH7_NATIVE_PROP_READ;
					}
					sProp.pName = &sName;
					sProp.pResult = &sPropVal;
					sProp.bAnswered = 0;
					sProp.zThrowClass = 0;
					sProp.zThrowMsg[0] = 0;
					sProp.iThrowCode = 0;
					/* php's `??` is its THIRD accessor level: it takes the property's
					 * VALUE and says nothing about a name that is not there. */
					sProp.bQuiet = (pInstr->iP2 == PH7_MEMBER_COALESCE);
					/* ...and a fetch in WRITE context is php's get_property_ptr_ptr,
					 * which a handler whose property is a real element answers with
					 * the element itself -- so `$ao->list[] = 1` lands in the store
					 * rather than in a temporary, and creates the key it is missing.
					 * A reference SOURCE asks the same handler: `$r =& $ao->z` creates
					 * the key and binds to it, where a VIRTUAL property (no slot to
					 * give) ignores the flag and hands back its value copy. */
					sProp.bWriteCtx = VmMemberNativeSetKeepsSlot(pInstr)
						|| VmMemberFetchIsRefSource(pInstr);
					sProp.nSlot = SXU32_HIGH;
					if( PH7_ClassNativeProp(pThis,&sProp) ){
						if( sProp.zThrowClass == 0 && bPropCoal
						 && sProp.iMode == PH7_NATIVE_PROP_READ
						 && (sPropVal.iFlags & MEMOBJ_NULL) ){
							/* `$o->p ??= v` on a name that reads null: the store php
							 * skips for a non-null one is the one it now makes, so the
							 * refusal is the WRITE handler's. */
							sProp.iMode = PH7_NATIVE_PROP_WRITE;
							sProp.bAnswered = 0;
							PH7_ClassNativeProp(pThis,&sProp);
						}
						if( sProp.zThrowClass ){
							/* Parked, like every other refusal this op makes: the
							 * fetch-point router lands it and abandons this slot. */
							VmBoundaryPark(&(*pVm),
								VmThrowFixedErrorCode(&(*pVm),sProp.zThrowClass,
									sProp.iThrowCode,sProp.zThrowMsg));
							PH7_MemObjRelease(&sPropVal);
							VmPopOperand(&pTos,1);      /* the property name */
							PH7_MemObjRelease(pTos);    /* the object slot is the answer */
							pTos->nIdx = SXU32_HIGH;
							VM_EXIT_BREAK;
						}
						VmPopOperand(&pTos,1);          /* the property name */
						pThis->iRef++;
						PH7_MemObjRelease(pTos);
						if( sProp.iMode == PH7_NATIVE_PROP_ISSET ){
							/* isset() only tests null-ness: a non-null marker for
							 * true, NULL for false — what the __isset arm pushes. */
							if( ph7_value_to_bool(&sPropVal) ){
								pTos->x.iVal = 1;
								MemObjSetType(pTos,MEMOBJ_BOOL);
							}
						}else if( sProp.iMode != PH7_NATIVE_PROP_UNSET ){
							/* EMPTY pushes the handler's BOOL, which the op then
							 * judges for emptiness -- the same answer php takes. */
							PH7_MemObjStore(&sPropVal,pTos);
						}
						/* SXU32_HIGH unless the handler handed back a real element's
						 * slot: a virtual property is a VALUE and never an lvalue,
						 * while ArrayObject's storage element is the thing itself. */
						pTos->nIdx = sProp.nSlot;
						PH7_MemObjRelease(&sPropVal);
						PH7_ClassInstanceUnref(pThis);
						VM_EXIT_BREAK;
					}
					PH7_MemObjRelease(&sPropVal);
				}
				if( pInstr->iP2 == PH7_MEMBER_UNSET ){
					/* unset($o->prop): remove the property entirely so it disappears from
					 * foreach / json_encode / get_object_vars / (array) — matching PHP (a value-only
					 * release would leave a zombie null entry). Leave a NULL constant on the stack so
					 * the trailing generic unset() builtin is a no-op (mirrors LOAD_IDX iP2=5).
					 * php dispatches __unset($name) for a MISSING or INACCESSIBLE property
					 * (band A #3b — pre-fix an inaccessible private was silently DELETED from
					 * outside the class); without __unset, an inaccessible unset is php's
					 * catchable "Cannot access ..." Error and a missing one stays a no-op. */
					int bUnsAccessible = pEntry ? PH7_VmClassAttrAccess(&(*pVm),pClass,pObjAttr->pAttr,FALSE) : 0;
					ph7_class_attr *pUnsNoWrite = pEntry ? pObjAttr->pAttr
						: PH7_ClassScopedAttribute(&(*pVm),pClass,sName.zString,sName.nByte);
					sxi32 rcUnsRo = SXRET_OK;
					if( pEntry && (pObjAttr->iState & VM_CLASS_ATTR_RDONLY) != 0 ){
						/* php's read-only handler answers an unset with the same sentence
						 * it answers a store: `Property p is read only`. */
						VmBoundaryPark(&(*pVm),VmThrowNativeReadOnly(&(*pVm),pObjAttr->pAttr));
					}else if( pUnsNoWrite && (pUnsNoWrite->iFlags & (PH7_CLASS_ATTR_NATIVE_NOWRITE
					                                                |PH7_CLASS_ATTR_NATIVE_NOSLOT)) != 0 ){
						/* php's own unset handler for this class refuses, and words it
						 * without either "readonly" or "property": `Cannot unset C::$p`.
						 * It runs whether the object has a struct or not, so an
						 * unconstructed one -- which holds no slot at all -- refuses too
						 * rather than falling through to the missing-property no-op.
						 * A VIRTUAL property (NOSLOT) is the same answer for the same
						 * reason: php's unset_property handler for one has nothing to
						 * remove, so `unset($doc->preserveWhiteSpace)` is this Error and
						 * not the silent no-op a name the object lacks would take. */
						VmBoundaryPark(&(*pVm),
							VmThrowNativeNoUnset(&(*pVm),pThis->pClass,pUnsNoWrite));
					}else if( pEntry && (pObjAttr->pAttr->iFlags & PH7_CLASS_ATTR_NATIVE_SET) != 0 ){
						/* A native class's property is php's own C struct field, and
						 * unset() is a std handler that looks for a REAL property and
						 * finds none: nothing happens, nothing is said, and the next
						 * read still answers the struct. Removing the slot here left
						 * `unset($i->y); $i->y` an Undefined property warning and NULL
						 * for a statement php ignores. */
					}else if( pEntry && (pObjAttr->pAttr->iFlags & (PH7_CLASS_ATTR_HOOK_GET|PH7_CLASS_ATTR_HOOK_SET)) != 0 ){
						/* php 8.4: a hooked property (virtual or backed) can never be
						 * unset — catchable Error, even from inside its own hook body
						 * (probe-verified). */
						SyBlob sErrMsg;
						SyBlobInit(&sErrMsg,&pVm->sAllocator);
						SyBlobFormat(&sErrMsg,"Cannot unset hooked property %z::$%z",
							&pThis->pClass->sDisp,&pObjAttr->pAttr->sName);
						VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"Error",sizeof("Error")-1,&sErrMsg));
					}else if( pEntry && bUnsAccessible
					       && (pObjAttr->pAttr->iFlags & (PH7_CLASS_ATTR_READONLY|PH7_CLASS_ATTR_PRIVATE_SET
					                                     |PH7_CLASS_ATTR_PROTECTED_SET)) != 0
					       && (rcUnsRo = VmCheckReadonlyUnset(&(*pVm),pThis->pClass,pObjAttr)) != SXRET_OK ){
						/* php refuses to destroy a readonly property: an initialized
						 * one from every scope, and an uninitialized one -- or any
						 * with a set visibility -- from a scope that may not write it. Deleting it here re-armed the
						 * write-once latch, so a `readonly` value could be replaced by
						 * anything in two statements. The refusal is thrown inside the
						 * check; parking it is what routes it like every other one
						 * raised from this opcode. */
						VmBoundaryPark(&(*pVm),rcUnsRo);
					}else if( pEntry && bUnsAccessible ){
						if( (pObjAttr->pAttr->iFlags & PH7_CLASS_ATTR_TYPED) != 0
						 && (pObjAttr->iState & VM_CLASS_ATTR_REFBOUND) == 0 ){
							/* A TYPED property keeps its DECLARATION: php's unset makes
							 * it uninitialized, so var_dump still names it
							 * `uninitialized(T)`, a read is "must not be accessed before
							 * initialization" rather than an Undefined property, and a
							 * later write lands back in its declared position instead of
							 * appending a dynamic one at the end. The seven other
							 * presentation surfaces leave an uninitialized property out,
							 * which is what made the delete look right. */
							ph7_value *pUnsSlot;
							if( pObjAttr->iState & VM_CLASS_ATTR_REFSRCPIN ){
								/* the SOURCE of a reference (`$x =& $this->p`): php's
								 * unset breaks the reference -- $x keeps its value and
								 * loses the property's type -- so the property takes a
								 * slot of its own before it goes uninitialized */
								ph7_value sUnsNull;
								PH7_MemObjInit(pVm,&sUnsNull);
								PH7_VmUnbindAttrRef(&(*pVm),pObjAttr,&sUnsNull);
							}
							pUnsSlot = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pObjAttr->nIdx);
							if( pUnsSlot ){
								PH7_MemObjRelease(pUnsSlot);
								MemObjSetType(pUnsSlot,MEMOBJ_NULL);
							}
							/* ...and UNSET, which is not quite uninitialized: the magic
							 * methods answer for it now (VmMemberMagicAnswers) */
							pObjAttr->iState |= VM_CLASS_ATTR_UNINIT|VM_CLASS_ATTR_UNSET;
						}else{
							PH7_VmReleaseInstanceAttr(&(*pVm),pObjAttr);
							/* Through the instance's own door: a `foreach`/`array_walk`
							 * standing one property short of this one is holding the
							 * entry about to be freed. */
							PH7_ClassInstanceDeleteAttrEntry(pThis,pEntry);
						}
					}else{
						ph7_class_method *pUnsetMagic = PH7_ClassExtractMethod(pClass,"__unset",sizeof("__unset")-1);
						if( pUnsetMagic && !VmMagicGuardHeld(pVm,(void *)pThis,&sName,'u') ){
							VmMagicGuardPush(pVm,(void *)pThis,&sName,'u');
							PH7_ClassInstanceCallMagicMethod(&(*pVm),pClass,pThis,"__unset",sizeof("__unset")-1,&sName,0);
							VmMagicGuardPop(pVm);
						}else if( pEntry ){
							/* Inaccessible and no __unset: php's catchable Error. Parked on
							 * the boundary rail; the op completes benignly and the
							 * fetch-point router lands it. */
							SyBlob sErrMsg;
							const char *zVis = pObjAttr->pAttr->iProtection == PH7_CLASS_PROT_PRIVATE ? "private" : "protected";
							SyBlobInit(&sErrMsg,&pVm->sAllocator);
							SyBlobFormat(&sErrMsg,"Cannot access %s property %z::$%z",zVis,&pClass->sDisp,&sName);
							VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"Error",sizeof("Error")-1,&sErrMsg));
						}
						/* Missing property without __unset: silent no-op (php). */
					}
					VmPopOperand(&pTos,1);    /* pop the attribute name */
					PH7_MemObjRelease(pTos);  /* release the object on the stack ($o's stack ref) */
					pTos->nIdx = SXU32_HIGH;  /* NULL constant */
					VM_EXIT_BREAK;
				}
				if( pObjAttr == 0 ){
					/* Member not present on the instance and the next instruction writes/modifies it
					 * (store, array-append/keyed-write, `??=`, ++/--, or a compound-assign — see
					 * VmMemberNextIsWrite; the compiler always emits a terminating PH7_OP_DONE so
					 * pInstr+1 is in-bounds). Create the property so the operation lands on a real slot
					 * (PHP auto-vivifies a fresh property for all these forms, not just `=`):
					 *   - a DECLARED prop that was unset() and is re-assigned → recreate it
					 *     (PHP re-appends it at the end), OR
					 *   - a dynamic prop on a dynamic-allowing class (stdClass).
					 * The created slot is NULL with a real nIdx, which the modify-op then vivifies
					 * (NULL→array for [], NULL→0/"" for ++/.=) and writes back in place.
					 * Two signals: the compiler tags the member itself iP2=PH7_MEMBER_WRITE when it is
					 * the base of a write-subscript / `??=` (the modify-op is not the immediately-next
					 * instruction there), and for ++/--/compound-assign/store the next opcode is the
					 * modify-op directly (VmMemberNextIsWrite). */
					VmInstr *pNext = pInstr + 1;
					/* A reference SOURCE is php's write-context fetch too (`$r =& $o->p`,
					 * `[&$o->p]`, `foreach ($o->p as &$v)`): the name it does not find is
					 * CREATED, silently, and the bind reaches the created slot. PHL read
					 * it, so every such source warned about what php was on the point of
					 * creating and then bound a fresh variable of its own -- a write
					 * through the reference never reached the object. */
					int bRefSrcMiss = VmMemberFetchIsRefSource(pInstr);
					if( pInstr->iP2 == PH7_MEMBER_REF_TARGET
					 && VmRefTargetIsOverloaded(&(*pVm),pClass,pThis,&sName) ){
						/* `$o->missing =& $x` on a class with __get: refused, not created. */
						VmRefTargetOverloaded(&(*pVm),pClass,pThis,&sName);
						pVm->pRefTargetAttr = 0;
						pVm->pRefTargetThis = 0;
						pVm->pRefTargetStaticAttr = 0;
						VmPopOperand(&pTos,1);    /* pop the attribute name */
						PH7_MemObjRelease(pTos);  /* release the object slot */
						pTos->nIdx = SXU32_HIGH;
						VM_EXIT_BREAK;
					}
					if( pInstr->iP2 == PH7_MEMBER_WRITE || pInstr->iP2 == PH7_MEMBER_LIST_TARGET
					 || VmMemberNextIsWrite(pNext) || bRefSrcMiss ){
						ph7_class_attr *pDecl = PH7_ClassScopedAttribute(&(*pVm),pThis->pClass,sName.zString,sName.nByte);
						if( pDecl && PH7_ATTR_LAZY_ABSENT(pDecl,pThis) ){
							/* The object has never held this name. A class whose handler
							 * REFUSES every write answers the same sentence with or
							 * without a struct, and nothing is created; otherwise php's
							 * own write goes to the standard handler and CREATES a
							 * dynamic property beside the struct, which PHL refuses
							 * (the scope policy) -- so fall through to the dynamic branch and let it.
							 * Once the constructor has installed the set, an `unset()`
							 * and a re-write are the ordinary declared path again. */
							if( pDecl->iFlags & PH7_CLASS_ATTR_NATIVE_NOWRITE ){
								VmBoundaryPark(&(*pVm),
									VmThrowNativeNoWrite(&(*pVm),pThis->pClass,pDecl));
								VmPopOperand(&pTos,1);    /* pop the attribute name */
								PH7_MemObjRelease(pTos);  /* the object slot becomes the answer */
								pTos->nIdx = SXU32_HIGH;
								VM_EXIT_BREAK;
							}
							pDecl = 0;
						}
						if( pDecl && (pDecl->iFlags & PH7_CLASS_ATTR_NATIVE_NOSLOT) != 0 ){
							/* A VIRTUAL property: php keeps no slot to re-create, and its
							 * write goes to the class's own write_property handler, which
							 * the rails below reach through PH7_ClassNativePropOwns.
							 * Creating one would give the object a real property php has
							 * none of, and would take the read with it
							 * (`$doc->formatOutput = false` then answered out of the slot
							 * rather than out of the extension's state). */
							pDecl = 0;
						}
						if( pDecl && (pDecl->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT)) == 0
						 && ( ( pNext->iOp == PH7_OP_STORE && pNext->iP2 != 0
						     && PH7_ClassExtractMethod(pClass,"__set",sizeof("__set")-1) != 0
						     && !VmMagicGuardHeld(pVm,(void *)pThis,&sName,'s') )
						   || ( pInstr->iP2 == PH7_MEMBER_WRITE && pNext->iOp == PH7_OP_NULLC_JMP
						     && PH7_ClassExtractMethod(pClass,"__set",sizeof("__set")-1) != 0 )
						   || ( VmMemberNextIsRmw(pNext) && VmMagicRmwEligible(pVm,pClass,pThis,&sName) )
						   || ( VmMemberFetchForWrite(pInstr)
						     && PH7_ClassExtractMethod(pClass,"__get",sizeof("__get")-1) != 0
						     && !VmMagicGuardHeld(pVm,(void *)pThis,&sName,'g') ) ) ){
							/* A DECLARED property the object unset() is php's undefined
							 * slot with its "uninitialized" mark cleared, so the accessors
							 * answer for it like a missing name's -- a plain store goes to
							 * __set, `??=` too, `++`/`.=` through the magic pair, and a
							 * write fetch (`$r = &$o->p`, `$o->p[] = v`) to __get -- where
							 * PHL recreated the property and wrote past them. Only forms
							 * the branch below takes through an accessor, so a declared
							 * name is never handed to its dynamic-creation fallback (a
							 * `??=` with no __set writes the declared slot in php too). */
							pDecl = 0;
						}
						if( pDecl && (pDecl->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT)) == 0
						 && PH7_ClassNativePropOwns(pThis,&sName) ){
							/* ...and a class whose own write_property handler owns the
							 * name asks has_property first: a declared property the
							 * object unset() is no property then, so the write is the
							 * handler's (ArrayObject's ARRAY_AS_PROPS lands it in the
							 * storage) and the slot stays gone. */
							pDecl = 0;
						}
						if( pDecl && (pDecl->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT)) == 0 ){
							VmRecreateDeclaredAttr(&(*pVm),pThis,pDecl,&pObjAttr);
						}else{
							/* php 8 semantics (band A #3b): a PLAIN store to a missing
							 * property dispatches __set($name,$value) when declared —
							 * the value only exists at the following OP_STORE, so park
							 * the receiver+name for it (one-instruction lifetime; the
							 * guard makes a same-name write inside __set fall through
							 * to dynamic creation, like php). Without __set — or for a
							 * subscript-write base / read-modify-write, which php does
							 * NOT route through __set — create a dynamic property on
							 * ANY class with the 8.2 deprecation (suppressed for
							 * stdClass and #[AllowDynamicProperties]); a readonly
							 * class raises php's catchable Error instead. */
							ph7_class_method *pSetMagic = 0;
							ph7_class_method *pCoalIsset = 0, *pCoalGet = 0, *pCoalSet = 0;
							int bPlainStore = (pNext->iOp == PH7_OP_STORE && pNext->iP2 != 0);
							/* A name the class's OWN property-handler table carries is
							 * overloaded exactly the way a `__set` class's is -- php's
							 * write_property stands where `__set` would -- so every rail
							 * below takes it, and the one door they all end at
							 * (VmMagicSetDispatch) asks the handler first. */
							int bOwnedSet = PH7_ClassNativePropOwns(pThis,&sName);
							if( bPlainStore || pInstr->iP2 == PH7_MEMBER_LIST_TARGET ){
								pSetMagic = PH7_ClassExtractMethod(pClass,"__set",sizeof("__set")-1);
							}
							if( (pSetMagic || bOwnedSet) && pInstr->iP2 == PH7_MEMBER_LIST_TARGET ){
								/* php dispatches __set($name, element) for a missing
								 * destructuring target, but the element value only exists
								 * at the following OP_LOAD_LIST — the dispatch is
								 * unsupported (recorded residual). Leave the miss: the
								 * property stays uncreated, matching php's observable
								 * state (its __set did not store either). */
							}else if( (bOwnedSet && bPlainStore)
							 || (pSetMagic && !VmMagicGuardHeld(pVm,(void *)pThis,&sName,'s')) ){
								pThis->iRef++;
								pVm->pMagicSetThis = pThis;
								SyBlobReset(&pVm->sMagicSetName);
								SyBlobAppend(&pVm->sMagicSetName,(const void *)sName.zString,sName.nByte);
								/* pObjAttr stays NULL; the miss path below stays silent. */
							}else if( !bPlainStore && pInstr->iP2 == PH7_MEMBER_WRITE
							 && pNext->iOp == PH7_OP_NULLC_JMP
							 && (bOwnedSet
							  || (pCoalIsset = PH7_ClassExtractMethod(pClass,"__isset",sizeof("__isset")-1)) != 0
							  || (pCoalGet = PH7_ClassExtractMethod(pClass,"__get",sizeof("__get")-1)) != 0
							  || (pCoalSet = PH7_ClassExtractMethod(pClass,"__set",sizeof("__set")-1)) != 0) ){
								/* `$o->p ??= v` on a missing property with magic accessors:
								 * php consults __isset first when declared — false means
								 * assign directly through __set with NO __get call (the
								 * test value stays null); true (or no __isset) means __get
								 * provides the test value. A COAL_MAGIC entry is pushed
								 * for the OP_NULLC_STORE at the jump target; the
								 * fetch-point sweep drops it when the short-circuit jump
								 * skips the assign or a throw abandons the RHS. Without
								 * __set the assign side keeps the pre-existing loud
								 * "Cannot perform assignment" path (php would create a
								 * dynamic property there — recorded residual). Note the
								 * condition's short-circuit assignment chain: a hit on an
								 * earlier method leaves the later pointers unresolved, so
								 * re-resolve the leftovers here (each is one hash probe,
								 * only on this ??=-miss path). */
								ph7_value sTest;
								int bMiss = 0; /* __isset said false: skip __get, test value stays null */
								if( pCoalIsset != 0 ){
									pCoalGet = PH7_ClassExtractMethod(pClass,"__get",sizeof("__get")-1);
								}
								if( pCoalIsset != 0 || pCoalGet != 0 ){
									pCoalSet = PH7_ClassExtractMethod(pClass,"__set",sizeof("__set")-1);
								}
								PH7_MemObjInit(pVm,&sTest);
								if( pCoalIsset && !VmMagicGuardHeld(pVm,(void *)pThis,&sName,'i') ){
									ph7_value sIssetRet;
									PH7_MemObjInit(pVm,&sIssetRet);
									VmMagicGuardPush(pVm,(void *)pThis,&sName,'i');
									PH7_ClassInstanceCallMagicMethod(&(*pVm),pClass,pThis,"__isset",sizeof("__isset")-1,&sName,&sIssetRet);
									VmMagicGuardPop(pVm);
									PH7_MemObjToBool(&sIssetRet);
									bMiss = sIssetRet.x.iVal == 0;
									PH7_MemObjRelease(&sIssetRet);
								}
								if( bOwnedSet && !bMiss ){
									/* php's ASSIGN_COALESCE fetches BP_VAR_IS, which
									 * asks has_property before read_property -- so a
									 * name the handler answers nothing for is never
									 * READ, and the assign it makes says nothing about
									 * a key that was not there. */
									ph7_value sOwnIs;
									PH7_MemObjInit(pVm,&sOwnIs);
									PH7_ClassInstanceCallMagicMethod(&(*pVm),pClass,pThis,
										"__isset",sizeof("__isset")-1,&sName,&sOwnIs);
									PH7_MemObjToBool(&sOwnIs);
									bMiss = sOwnIs.x.iVal == 0;
									PH7_MemObjRelease(&sOwnIs);
								}
								if( !bMiss && (pCoalGet || bOwnedSet)
								 && !VmMagicGuardHeld(pVm,(void *)pThis,&sName,'g') ){
									VmMagicGuardPush(pVm,(void *)pThis,&sName,'g');
									PH7_ClassInstanceCallMagicMethod(&(*pVm),pClass,pThis,"__get",sizeof("__get")-1,&sName,&sTest);
									VmMagicGuardPop(pVm);
								}
								if( (pCoalSet || bOwnedSet)
								 && !VmMagicGuardHeld(pVm,(void *)pThis,&sName,'s')
								 && pVm->nBoundaryRc == 0 ){
									VmHookRmw sPend;
									sPend.iKind = VM_HOOK_PEND_COAL_MAGIC;
									sPend.pThis = pThis;
									sPend.pAttr = 0;
									sPend.nBackIdx = SXU32_HIGH;
									sPend.nScratchIdx = SXU32_HIGH;
									SyBlobInit(&sPend.sName,&pVm->sAllocator);
									SyBlobAppend(&sPend.sName,(const void *)sName.zString,sName.nByte);
									sPend.pOwnerStack = (void *)pStack;
									sPend.pInstrs = (void *)aInstr;
									sPend.nJmpPc = (sxu32)(pc + 1);        /* the OP_NULLC_JMP */
									sPend.nPc = (sxu32)(pNext->iP2 - 1);   /* the OP_NULLC_STORE */
									pThis->iRef++;
									SySetPut(&pVm->aHookRmw,(const void *)&sPend);
								}
								/* Pop the attribute name; the test value becomes the
								 * expression slot (a temp, not an lvalue). */
								VmPopOperand(&pTos,1);
								pThis->iRef++;
								PH7_MemObjRelease(pTos);
								PH7_MemObjStore(&sTest,pTos);
								pTos->nIdx = SXU32_HIGH;
								PH7_MemObjRelease(&sTest);
								PH7_ClassInstanceUnref(pThis);
								VM_EXIT_BREAK;
							}else if( VmMemberNextIsRmw(pNext)
							 && VmMagicRmwEligible(pVm,pClass,pThis,&sName) ){
								/* ++/--/compound-assign on an overloaded property: php
								 * reads through __get and writes the computed value back
								 * through __set. Arm the scratch slot the modify op will
								 * mutate and finish the op here — the pre-existing path
								 * vivified a dynamic property instead, which on any
								 * ordinary accessor class is PHL's
								 * "Cannot create dynamic property" Error. */
								ph7_value sRmwVal;
								sxu32 nRmwScratch;
								PH7_MemObjInit(pVm,&sRmwVal);
								VmMagicRmwArm(&(*pVm),pThis,pClass,&sName,&sRmwVal,&nRmwScratch,
									(void *)pStack,(void *)aInstr,(sxu32)(pc + 1));
								VmPopOperand(&pTos,1);   /* drop the property name */
								pThis->iRef++;
								PH7_MemObjRelease(pTos); /* collapse the object slot */
								PH7_MemObjStore(&sRmwVal,pTos);
								pTos->nIdx = nRmwScratch;
								PH7_MemObjRelease(&sRmwVal);
								PH7_ClassInstanceUnref(pThis);
								VM_EXIT_BREAK;
							}else if( bRefSrcMiss
							 && (bOwnedSet
							  || PH7_ClassExtractMethod(pClass,"__get",sizeof("__get")-1)) ){
								/* An OVERLOADED name is php's exception to the rule above:
								 * get_property_ptr_ptr has nothing to hand out for one, so
								 * php falls back to read_property in write mode -- __get
								 * (or the class's own read handler) answers, and the
								 * `Indirect modification of overloaded property` notice
								 * comes with it. Leave the miss: the read gate below is
								 * where both of those live. */
							}else if( !bPlainStore && pInstr->iP2 == PH7_MEMBER_WRITE
							 && !VmMemberNextIsWrite(pNext)
							 && PH7_ClassExtractMethod(pClass,"__get",sizeof("__get")-1) ){
								/* Subscript-write base on a class with __get: php reads
								 * through the magic layer (the write lands on the temp and
								 * is lost, like php's indirect-modification case). A PLAIN
								 * store (bPlainStore — the compiler tags those
								 * PH7_MEMBER_WRITE too) is NOT this case: it falls through
								 * to dynamic creation. Leave the miss path — the read gate
								 * below dispatches __get. */
							}else if( pThis->pClass->iFlags & PH7_CLASS_READONLY ){
								SyBlob sErrMsg;
								SyBlobInit(&sErrMsg,&pVm->sAllocator);
								SyBlobFormat(&sErrMsg,"Cannot create dynamic property %z::$%z",
									&pThis->pClass->sDisp,&sName);
								VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"Error",sizeof("Error")-1,&sErrMsg));
							}else if( !VmClassAllowsDynamicProps(pVm,pThis->pClass) ){
								/* php 8.2 only DEPRECATES creating a dynamic property on a
								 * class without #[AllowDynamicProperties]; PHL rejects it.
								 * stdClass / __set / declared props are unaffected. */
								SyBlob sErrMsg;
								SyBlobInit(&sErrMsg,&pVm->sAllocator);
								SyBlobFormat(&sErrMsg,"Cannot create dynamic property %z::$%z",
									&pThis->pClass->sDisp,&sName);
								VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"Error",sizeof("Error")-1,&sErrMsg));
							}else{
								PH7_VmCreateDynamicAttr(&(*pVm),pThis,sName.zString,sName.nByte,&pObjAttr);
							}
						}
						if( pObjAttr && (VmMemberNextIsRmw(pNext) || pInstr->bRefSrc == 3) ){
							/* A read-modify-write READS the property before it writes it,
							 * so php warns that the name it just created was undefined and
							 * then goes on with null — `$o->hits++` on a fresh object is
							 * `Undefined property: C::$hits` and then int(1). PHL created
							 * the slot in silence. Only the read-modify-write forms:
							 * a subscript-write base (`$o->arr[] = 1`) and a `??=` read
							 * nothing, and php says nothing for either. */
							VmErrorFormat(&(*pVm),PH7_CTX_WARNING,"Undefined property: %z::$%z",
								&pClass->sDisp,&sName);
							{
								/* The warning ran the user's error handler, which may have
								 * unset the name again and freed this record. php's slot
								 * survives that (it only goes back to undefined), so the
								 * write still lands: ask the table again, and make the
								 * property once more if it is gone. */
								SyHashEntry *pAgain = SyHashGet(&pThis->hAttr,
									(const void *)sName.zString,sName.nByte);
								if( pAgain ){
									pObjAttr = (VmClassAttr *)pAgain->pUserData;
								}else{
									pObjAttr = 0;
									PH7_VmCreateDynamicAttr(&(*pVm),pThis,sName.zString,sName.nByte,&pObjAttr);
								}
							}
						}
					}
				}
				/* An UNINITIALIZED typed property is deferred for the same reason a missing
				 * one is: which diagnostic php raises depends on the parameter. A by-VALUE
				 * binding is the ordinary read Error (`Typed property ... must not be
				 * accessed before initialization`), a by-REFERENCE one is php's other
				 * sentence (`Cannot access uninitialized non-nullable property ... by
				 * reference`) -- or a NULL bind when the type admits null. A HOOKED
				 * property is not one of these: its backing store is never what answers,
				 * and the hook rail below has php's own refusal for it -- and neither is an
				 * INACCESSIBLE one: php screens visibility first, so `f($o->privateSlot)`
				 * is `Cannot access private property` whether the slot was written or not. */
				if( pObjAttr && (pObjAttr->iState & VM_CLASS_ATTR_UNINIT)
				 && (pObjAttr->pAttr->iFlags & PH7_CLASS_ATTR_TYPED)
				 && (pObjAttr->pAttr->iFlags & (PH7_CLASS_ATTR_HOOK_GET|PH7_CLASS_ATTR_HOOK_SET
				                                |PH7_CLASS_ATTR_HOOK_VIRTUAL)) == 0
				 && PH7_VmClassAttrAccess(&(*pVm),pClass,pObjAttr->pAttr,FALSE)
				 && pInstr->iP2 == PH7_MEMBER_DEFPATH && pNos->nIdx != SXU32_HIGH ){
					pObjAttr = 0;
					bDeferUninit = 1;
				}
				if( pObjAttr == 0 && pInstr->iP2 == PH7_MEMBER_DEFPATH && pNos->nIdx != SXU32_HIGH
				 && (bDeferUninit
				  || !(PH7_ClassExtractMethod(pClass,"__get",sizeof("__get")-1)
				    && !VmMagicGuardHeld(pVm,(void *)pThis,&sName,'g'))) ){
					/* D1 commit 2: deferred property arg, property absent on a REACHABLE object
					 * base ($o is a real slot). Record a property step rooted at $o so OP_CALL can
					 * vivify+bind (by-ref) or read via __get / warn (by-value). A magic __get/__set
					 * class is recorded the same way; the resolve step emits php's Notice for the
					 * by-ref case and dispatches __get for by-value. */
					SyString sProp;
					VmDeferredPath *pPath = VmDeferPathNew(&(*pVm),0,pNos->nIdx,0);
					SyStringInitFromBuf(&sProp,sName.zString,sName.nByte);
					if( pPath && VmDeferPathPushProp(pPath,&sProp) == SXRET_OK ){
						VmPopOperand(&pTos,1);       /* drop the property name */
						pThis->iRef++;
						PH7_MemObjRelease(pTos);     /* collapse the object slot into the carrier */
						pTos->x.pOther = pPath;
						pTos->iFlags = MEMOBJ_NULL | MEMOBJ_AUX_DEFPATH;
						pTos->nIdx = SXU32_HIGH;
						PH7_ClassInstanceUnref(pThis);
						VM_EXIT_BREAK;
					}
					if( pPath ){
						VmFreeDeferredPath(pPath);
					}
					/* fall through to the normal miss handling on allocation failure */
				}
				if( pObjAttr == 0
				 && (pInstr->iP2 == PH7_MEMBER_READ || pInstr->iP2 == PH7_MEMBER_COALESCE) ){
					/* A LAZY native property whose class answers a read from its ZEROED
					 * struct (DatePeriod), asked before anything installed the set. php
					 * consults that read handler in the plain read AND in `??` -- its third
					 * accessor level takes the property's VALUE, so `$p->recurrences ?? 'd'`
					 * is 0 there -- while isset()/empty() go to the has_property handler,
					 * which answers false for an object that has no struct at all. */
					ph7_class_attr *pLz = PH7_ClassExtractAttribute(pClass,
						SyStringData(&sName),SyStringLength(&sName));
					if( pLz && (pLz->iFlags & PH7_CLASS_ATTR_NATIVE_LAZY_DEFAULT)
					 && PH7_ATTR_LAZY_ABSENT(pLz,pThis) ){
						pLazyDefault = pLz;
					}
				}
				if( pObjAttr == 0 ){
					/* Missing property. On a plain READ, php dispatches __get($name) and the
					 * expression takes its RETURN VALUE (band A #3a — pre-fix the result was
					 * discarded and a PHL-native warn fired even when __get existed). isset/
					 * empty context consults __isset first (then __get for empty()'s value
					 * test); a plain-store write context parked a pending __set above. A
					 * self-recursive read of the same property falls back to the
					 * undefined-property path via the guard, like php's property guard. */
					ph7_class_method *pGetMagic = 0;
					if( VmMemberCtxIsLookup(pInstr->iP2) ){
						ph7_class_method *pIssetMagic = PH7_ClassExtractMethod(pClass,"__isset",sizeof("__isset")-1);
						if( pIssetMagic && !VmMagicGuardHeld(pVm,(void *)pThis,&sName,'i') ){
							ph7_value sIssetRet;
							int bSet;
							/* A dynamic name only BORROWS the bytes of the variable it was
							 * read from (PH7_MemObjLoad), and __isset can assign that very
							 * variable before __get is handed the same name (`$o->$n ?? d`).
							 * Both calls get a copy of their own, gone when this answers. */
							SyBlob sNameCopy;
							SyBlobInit(&sNameCopy,&pVm->sAllocator);
							SyBlobAppend(&sNameCopy,(const void *)sName.zString,sName.nByte);
							SyStringInitFromBuf(&sName,(const char *)SyBlobData(&sNameCopy),SyBlobLength(&sNameCopy));
							PH7_MemObjInit(pVm,&sIssetRet);
							VmMagicGuardPush(pVm,(void *)pThis,&sName,'i');
							PH7_ClassInstanceCallMagicMethod(&(*pVm),pClass,pThis,"__isset",sizeof("__isset")-1,&sName,&sIssetRet);
							VmMagicGuardPop(pVm);
							PH7_MemObjToBool(&sIssetRet);
							bSet = sIssetRet.x.iVal != 0;
							PH7_MemObjRelease(&sIssetRet);
							if( bSet && VmMemberCtxWantsValue(pInstr->iP2) ){
								/* empty() and `??`: __isset said set, so php goes on to
								 * __get for the VALUE — emptiness is judged on it, and the
								 * coalesce simply IS it (a null answer then takes the
								 * default, which OP_NULLC does for free). */
								ph7_class_method *pEmptyGet = PH7_ClassExtractMethod(pClass,"__get",sizeof("__get")-1);
								ph7_value sEmptyVal;
								PH7_MemObjInit(pVm,&sEmptyVal);
								if( pEmptyGet && !VmMagicGuardHeld(pVm,(void *)pThis,&sName,'g') ){
									VmMagicGuardPush(pVm,(void *)pThis,&sName,'g');
									PH7_ClassInstanceCallMagicMethod(&(*pVm),pClass,pThis,"__get",sizeof("__get")-1,&sName,&sEmptyVal);
									VmMagicGuardPop(pVm);
								}
								VmPopOperand(&pTos,1);
								pThis->iRef++;
								PH7_MemObjRelease(pTos);
								PH7_MemObjStore(&sEmptyVal,pTos);
								pTos->nIdx = SXU32_HIGH;
								PH7_MemObjRelease(&sEmptyVal);
								PH7_ClassInstanceUnref(pThis);
								SyBlobRelease(&sNameCopy);
								VM_EXIT_BREAK;
							}
							/* isset(): the truth of __isset IS the answer — push a non-null
							 * marker for true, NULL for false (isset only tests null-ness). */
							VmPopOperand(&pTos,1);
							pThis->iRef++;
							PH7_MemObjRelease(pTos);
							if( bSet ){
								pTos->x.iVal = 1;
								MemObjSetType(pTos,MEMOBJ_BOOL);
							}
							pTos->nIdx = SXU32_HIGH;
							PH7_ClassInstanceUnref(pThis);
							SyBlobRelease(&sNameCopy);
							VM_EXIT_BREAK;
						}
					}
					if( (!VmMemberCtxIsLookup(pInstr->iP2) || pInstr->iP2 == PH7_MEMBER_COALESCE)
					 && pInstr->iP2 != PH7_MEMBER_LIST_TARGET
					 && !VmMemberNextIsWrite(pInstr + 1) ){
						/* Plain reads AND the ??=/subscript write-base (PH7_MEMBER_WRITE,
						 * which php reads through __get); read-modify-write forms are
						 * excluded (they vivified above — approximate, recorded), and so is
						 * a destructuring target (a pure write — php never reads it).
						 * `??` reaches here only when the class declares NO __isset — the
						 * branch above has returned otherwise — so php's gate is absent and
						 * __get answers on its own. */
						pGetMagic = PH7_ClassExtractMethod(pClass,"__get",sizeof("__get")-1);
					}
					if( pGetMagic && !VmMagicGuardHeld(pVm,(void *)pThis,&sName,'g') ){
						ph7_value sMagicRet;
						/* A `&__get` asked for a reference or a write hands out the slot
						 * it returned: php's read_property answers that reference, and
						 * the bind or the write lands in it. Its answer IS a reference
						 * even when the method had no variable to give (it said so at
						 * its return), so the indirect-modification notice, which is
						 * about a by-value answer, never follows one. */
						sxu32 nGetRef = SXU32_HIGH;
						int bGetRef = (pGetMagic->sFunc.iFlags & VM_FUNC_REF_RETURN) != 0
							&& (VmMemberFetchForWrite(pInstr) || pInstr->iP2 == PH7_MEMBER_DEFPATH);
						sxi32 nGetBrc = pVm->nBoundaryRc;
						const void *pGetRes = (const void *)pVm->pResumeFrame;
						PH7_MemObjInit(pVm,&sMagicRet);
						VmMagicGuardPush(pVm,(void *)pThis,&sName,'g');
						pVm->pMethodLastRef = bGetRef ? &nGetRef : 0;
						PH7_ClassInstanceCallMagicMethod(&(*pVm),pClass,pThis,"__get",sizeof("__get")-1,&sName,&sMagicRet);
						pVm->pMethodLastRef = 0;
						VmMagicGuardPop(pVm);
						if( bGetRef && pUnsetTyped && pVm->nBoundaryRc == nGetBrc
						 && (const void *)pVm->pResumeFrame == pGetRes ){
							/* the reference answered for a typed property unset() emptied
							 * is held to its type as well, and a weak-mode coercion lands
							 * in the variable it refers to */
							sxu32 iTypeBits = sMagicRet.iFlags & MEMOBJ_ALL;
							sxi32 rcGt = VmMagicGetTypeCheck(&(*pVm),pUnsetTyped,&sMagicRet,
								pGetMagic->sFunc.bStrictTypes);
							if( rcGt != SXRET_OK ){
								VmPopOperand(&pTos,1);
								pThis->iRef++;
								PH7_MemObjRelease(pTos);
								MemObjSetType(pTos,MEMOBJ_NULL);
								pTos->nIdx = SXU32_HIGH;
								PH7_MemObjRelease(&sMagicRet);
								PH7_ClassInstanceUnref(pThis);
								if( rcGt == PH7_ABORT ){ VM_EXIT_ABORT; }
								rc = rcGt;
								PH7_THROW_ROUTE_MIDEXPR(rc)
							}
							if( nGetRef != SXU32_HIGH && (sMagicRet.iFlags & MEMOBJ_ALL) != iTypeBits ){
								ph7_value *pRefd = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nGetRef);
								if( pRefd ){
									PH7_MemObjStore(&sMagicRet,pRefd);
								}
							}
						}
						if( bGetRef ){
							VmPopOperand(&pTos,1);
							pThis->iRef++;
							PH7_MemObjRelease(pTos);
							PH7_MemObjStore(&sMagicRet,pTos);
							pTos->nIdx = nGetRef;
							pTos->iFlags |= MEMOBJ_AUX_REFRET;
							PH7_MemObjRelease(&sMagicRet);
							PH7_ClassInstanceUnref(pThis);
							VM_EXIT_BREAK;
						}
						if( pUnsetTyped && pVm->nBoundaryRc == nGetBrc
						 && (const void *)pVm->pResumeFrame == pGetRes ){
							sxi32 rcGt = VmMagicGetTypeCheck(&(*pVm),pUnsetTyped,&sMagicRet,
								pGetMagic->sFunc.bStrictTypes);
							if( rcGt != SXRET_OK ){
								VmPopOperand(&pTos,1);
								pThis->iRef++;
								PH7_MemObjRelease(pTos);
								MemObjSetType(pTos,MEMOBJ_NULL);
								pTos->nIdx = SXU32_HIGH;
								PH7_MemObjRelease(&sMagicRet);
								PH7_ClassInstanceUnref(pThis);
								if( rcGt == PH7_ABORT ){ VM_EXIT_ABORT; }
								rc = rcGt;
								PH7_THROW_ROUTE_MIDEXPR(rc)
							}
						}
						if( VmMemberFetchForWrite(pInstr) ){
							/* php's indirect-modification notice, and the separation
							 * that makes the write it describes land nowhere. Raised
							 * BEFORE the pop below: sName still aliases the NAME
							 * operand when the name is dynamic (`$o->$k[0] = v`). */
							PH7_VmOverloadedPropNotice(&(*pVm),pClass,&sName,&sMagicRet);
						}else if( pInstr->iP2 == PH7_MEMBER_DEFPATH ){
							/* A deferred call ARGUMENT: __get has answered — php calls it
							 * where the property is WRITTEN, whatever the parameter turns
							 * out to be — and only the by-ref verdict is still pending.
							 * Carry the value with the class and name that produced it, so
							 * the notice lands at the call for a by-REFERENCE parameter and
							 * nothing is said for a by-value one, without __get running
							 * twice or a second read arriving after a later argument's side
							 * effects. */
							VmDeferredPath *pPre = VmDeferPathNewPrefetch(&(*pVm),VM_OVER_PROP,
								pClass,&sName,&sMagicRet);
							if( pPre ){
								VmPopOperand(&pTos,1);   /* drop the property name */
								pThis->iRef++;
								PH7_MemObjRelease(pTos); /* collapse the object slot into the carrier */
								pTos->x.pOther = pPre;
								pTos->iFlags = MEMOBJ_NULL | MEMOBJ_AUX_DEFPATH;
								pTos->nIdx = SXU32_HIGH;
								PH7_MemObjRelease(&sMagicRet);
								PH7_ClassInstanceUnref(pThis);
								VM_EXIT_BREAK;
							}
						}
						/* Pop the attribute name, replace the object slot with the magic
						 * result (a temp, not an lvalue — nIdx stays constant). A throw
						 * from __get parked at the boundary; the fetch-point router lands
						 * it and abandons this slot. */
						VmPopOperand(&pTos,1);
						pThis->iRef++;
						PH7_MemObjRelease(pTos);
						PH7_MemObjStore(&sMagicRet,pTos);
						pTos->nIdx = SXU32_HIGH;
						PH7_MemObjRelease(&sMagicRet);
						PH7_ClassInstanceUnref(pThis);
						VM_EXIT_BREAK;
					}
					/* No __get (or guard held): load null. In isset()/empty() context (iP2 3/4)
					 * PHP returns false/true SILENTLY, so suppress the read-miss warning there
					 * (mirrors the array LOAD_IDX iP2=4/6 suppression); likewise when a
					 * pending __set was parked above (the following OP_STORE dispatches it —
					 * nothing is "undefined" about that write) or a throw is parked on the
					 * boundary rail (e.g. the readonly-class dynamic-property Error — the
					 * fetch-point router lands it right after this op). */
					if( !VmMemberCtxIsLookup(pInstr->iP2) && pInstr->iP2 != PH7_MEMBER_LIST_TARGET
					 && pVm->pMagicSetThis == 0
					 && pVm->nBoundaryRc == 0 ){
						/* A property missing from the INSTANCE may still be DECLARED by the
						 * class — that is what `unset($o->p)` leaves behind, and php keeps
						 * answering for the declaration rather than calling the name
						 * undefined: the visibility screen still applies, and a TYPED slot
						 * is back to uninitialized (the same Error a never-written one
						 * raises). Only a name the class does not declare at all is the
						 * "Undefined property" warning. A destructuring target is silent
						 * either way: php created the property above or dispatched __set. */
						ph7_class_attr *pDeclAttr = PH7_ClassScopedAttribute(&(*pVm),pClass,
							SyStringData(&sName),SyStringLength(&sName));
						/* A static property, a class constant and a native engine slot are
						 * not instance properties; a dynamic one is gone for good once it
						 * is unset, since nothing declares it. */
						if( pDeclAttr
						 && (pDeclAttr->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT
						                          |PH7_CLASS_ATTR_HIDDEN|PH7_CLASS_ATTR_DYNAMIC)) ){
							pDeclAttr = 0;
						}
						if( pDeclAttr && PH7_ATTR_LAZY_ABSENT(pDeclAttr,pThis) ){
							/* The object has never held this name. php has two answers and
							 * the class says which: a read handler over the ZEROED struct
							 * (DatePeriod -- null/0/false, in silence), or nothing at all
							 * (DateInterval), which is the ordinary "Undefined property"
							 * warning. Either way the DECLARATION is not what answers, so
							 * the typed-slot Error below must not fire on a name php keeps
							 * no slot for. */
							if( pDeclAttr->iFlags & PH7_CLASS_ATTR_NATIVE_LAZY_DEFAULT ){
								pLazyDefault = pDeclAttr;
							}
							pDeclAttr = 0;
						}
						if( pDeclAttr && (pDeclAttr->iFlags & PH7_CLASS_ATTR_NATIVE_NOSLOT) != 0 ){
							/* ...and a VIRTUAL property is answered by the class's handler
							 * too, so the DECLARATION must not raise the typed-slot Error
							 * for a name php keeps no slot for either. */
							pDeclAttr = 0;
						}
						if( pLazyDefault ){
							/* php's read handler answered: say nothing. */
						}else if( pDeclAttr
						 && !PH7_VmClassAttrAccess(&(*pVm),pClass,pDeclAttr,FALSE) ){
							SyBlob sErrMsg;
							const char *zVis = pDeclAttr->iProtection == PH7_CLASS_PROT_PRIVATE
								? "private" : "protected";
							SyBlobInit(&sErrMsg,&pVm->sAllocator);
							SyBlobFormat(&sErrMsg,"Cannot access %s property %z::$%z",
								zVis,&pClass->sDisp,&sName);
							VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"Error",
								sizeof("Error")-1,&sErrMsg));
						}else if( pDeclAttr && (pDeclAttr->iFlags & PH7_CLASS_ATTR_TYPED) ){
							VmBoundaryPark(&(*pVm),
								VmThrowUninitializedPropertyError(&(*pVm),pClass,pDeclAttr));
						}else{
							VmErrorFormat(&(*pVm),PH7_CTX_WARNING,"Undefined property: %z::$%z",
								&pClass->sDisp,&sName);
						}
					}
				}
				if( pObjAttr && (pObjAttr->iState & VM_CLASS_ATTR_RDONLY)
				 && (pInstr->iP2 == PH7_MEMBER_LIST_TARGET
				  || ((pInstr + 1)->iOp == PH7_OP_STORE && (pInstr + 1)->iP2 != 0)) ){
					/* php's write_property handler refuses the plain store and the
					 * destructuring one that goes through it; everything that takes a
					 * POINTER to the property instead -- a compound assign, `++`, `??=`,
					 * a reference bind -- bypasses the handler in php and is left alone
					 * here too. */
					VmBoundaryPark(&(*pVm),VmThrowNativeReadOnly(&(*pVm),pObjAttr->pAttr));
					VmPopOperand(&pTos,1);
					PH7_MemObjRelease(pTos);
					pTos->nIdx = SXU32_HIGH;
					VM_EXIT_BREAK;
				}
				VmPopOperand(&pTos,1);
				/* TICKET 1433-49: Deffer garbage collection until attribute loading.
				 * This is due to the following case:
				 *     (new TestClass())->foo;
				 */
				pThis->iRef++;
				PH7_MemObjRelease(pTos);
				pTos->nIdx = SXU32_HIGH; /* Assume we are loading a constant */
				if( pInstr->iP2 == PH7_MEMBER_REF_TARGET ){
					sxi32 rcRefInd = SXRET_OK;
					/* `$o->p =& $x`: stash the resolved instance property slot for the
					 * following member-marked OP_STORE_REF, which rebinds it to alias the
					 * source variable. Do NOT run the read/hook/magic/uninit machinery
					 * below — a reference bind neither reads the value nor triggers
					 * get/set hooks or an uninitialized-typed Error. pThis stays retained
					 * (the iRef++ above); OP_STORE_REF releases it. */
					if( pObjAttr && !PH7_VmClassAttrAccess(&(*pVm),pClass,pObjAttr->pAttr,FALSE) ){
						/* An out-of-scope protected/private target: php resolves the slot
						 * through the same visibility check a read gets, so the bind is
						 * the read's refusal -- PHL skipped the check and rebound it.
						 * A user __get answers first, as it does for the read. */
						if( VmRefTargetIsOverloaded(&(*pVm),pClass,pThis,&sName) ){
							VmRefTargetOverloaded(&(*pVm),pClass,pThis,&sName);
						}else{
							SyBlob sErrMsg;
							SyBlobInit(&sErrMsg,&pVm->sAllocator);
							SyBlobFormat(&sErrMsg,"Cannot access %s property %z::$%z",
								pObjAttr->pAttr->iProtection == PH7_CLASS_PROT_PRIVATE ? "private" : "protected",
								&pClass->sDisp,&sName);
							VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"Error",sizeof("Error")-1,&sErrMsg));
						}
						pVm->pRefTargetAttr = 0;
						pVm->pRefTargetThis = 0;
						pVm->pRefTargetStaticAttr = 0;
						PH7_ClassInstanceUnref(pThis);
					}else if( pObjAttr && (pObjAttr->pAttr->iFlags
					  & (PH7_CLASS_ATTR_READONLY|PH7_CLASS_ATTR_PRIVATE_SET|PH7_CLASS_ATTR_PROTECTED_SET))
					 && (rcRefInd = PH7_VmCheckIndirectModifyAttr(&(*pVm),pClass,pObjAttr->pAttr)) != SXRET_OK ){
						/* `$o->ro =& $x`, `foreach (... as &$o->ro)`: a readonly property
						 * never becomes a reference -- every write through the alias would
						 * skip the once-only check -- and an asymmetric one only from a
						 * scope its set-visibility admits. php refuses the bind with its
						 * indirect-modification sentence (PH7_VmCheckIndirectModify has
						 * just raised it); PHL rebound the slot, and an enum case's
						 * `value` changed under every holder of the case. */
						VmBoundaryPark(&(*pVm),rcRefInd);
						pVm->pRefTargetAttr = 0;
						pVm->pRefTargetThis = 0;
						pVm->pRefTargetStaticAttr = 0;
						PH7_ClassInstanceUnref(pThis);
					}else if( pObjAttr && (pObjAttr->pAttr->iFlags & PH7_CLASS_ATTR_NATIVE_NOWRITE) ){
						/* A reference bind is a WRITE, and php's refusing handler answers
						 * it with the same sentence a plain store gets. */
						VmBoundaryPark(&(*pVm),
							VmThrowNativeNoWrite(&(*pVm),PH7_VmAttrOwner(pObjAttr),pObjAttr->pAttr));
						pVm->pRefTargetAttr = 0;
						pVm->pRefTargetThis = 0;
						pVm->pRefTargetStaticAttr = 0;
						PH7_ClassInstanceUnref(pThis);
					}else if( pObjAttr && (pObjAttr->pAttr->iFlags & (PH7_CLASS_ATTR_NATIVE_SET|PH7_CLASS_ATTR_HOOK_GET|PH7_CLASS_ATTR_HOOK_SET))
					 && ((pObjAttr->pAttr->iFlags & PH7_CLASS_ATTR_NATIVE_SET)
					  || !VmHookGuardHeld(pVm,(void *)pThis,pObjAttr->pAttr)) ){
						/* `$i->f =& $x`: php REFUSES to make a handler-backed property
						 * the target of a reference — there is no slot to rebind, and
						 * every write through the alias would skip the conversion the
						 * handler is there to do. PHL rebound the slot instead, so
						 * `$x = 2.5` afterwards wrote 2.5 microseconds-free into the
						 * interval. A HOOKED property is refused the same way (php
						 * routes it through the same handler) -- except from inside
						 * one of its own hooks, where `$this->p` is the backing store. */
						SyBlob sErrMsg;
						sxi32 iHookFlags = pObjAttr->pAttr->iFlags;
						int bHookThrew = 0;
						SyBlobInit(&sErrMsg,&pVm->sAllocator);
						if( (iHookFlags & PH7_CLASS_ATTR_NATIVE_SET) == 0
						 && (iHookFlags & PH7_CLASS_ATTR_HOOK_GET) == 0 ){
							/* a set hook alone: php's write fetch refuses the property
							 * itself, before anything is asked */
							SyBlobFormat(&sErrMsg,"Indirect modification of %z::$%z is not allowed",
								&pThis->pClass->sDisp,&pObjAttr->pAttr->sName);
						}else{
							if( (iHookFlags & PH7_CLASS_ATTR_NATIVE_SET) == 0 ){
								/* ...and with a get hook, php's write fetch asks it first
								 * (it is what answers the property) and refuses what it
								 * hands back */
								ph7_value sHookVal;
								sxi32 nHookBrc = pVm->nBoundaryRc;
								PH7_MemObjInit(pVm,&sHookVal);
								PH7_VmHookGetAttrValue(pThis,pObjAttr,&sHookVal);
								PH7_MemObjRelease(&sHookVal);
								bHookThrew = pVm->nBoundaryRc != nHookBrc;
							}
							SyBlobAppend(&sErrMsg,"Cannot assign by reference to overloaded object",
								sizeof("Cannot assign by reference to overloaded object")-1);
						}
						if( !bHookThrew ){
							VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"Error",sizeof("Error")-1,&sErrMsg));
						}else{
							SyBlobRelease(&sErrMsg);
						}
						pVm->pRefTargetAttr = 0;
						pVm->pRefTargetThis = 0;
						pVm->pRefTargetStaticAttr = 0;
						PH7_ClassInstanceUnref(pThis);
					}else if( pObjAttr ){
						pVm->pRefTargetAttr = pObjAttr;
						pVm->pRefTargetThis = pThis;
						pVm->pRefTargetStaticAttr = 0;
						pTos->nIdx = pObjAttr->nIdx;
					}else{
						/* Missing/inaccessible target: leave nothing stashed; OP_STORE_REF
						 * no-ops. Balance the retain. */
						pVm->pRefTargetAttr = 0;
						pVm->pRefTargetThis = 0;
						pVm->pRefTargetStaticAttr = 0;
						PH7_ClassInstanceUnref(pThis);
					}
					VM_EXIT_BREAK;
				}
				if( pLazyDefault && pLazyDefault->pNativeValue ){
					/* A LAZY native property read before its class installed the set,
					 * on a class that answers such a read from its ZEROED struct. The
					 * declared literal IS that struct's field (the 76th session moved
					 * DatePeriod's seven defaults onto it), and the answer is a
					 * TEMPORARY: nothing was installed, so there is no slot to address
					 * and nIdx stays the constant sentinel the pop left. */
					PH7_NativeLiteralValue(&(*pVm),pLazyDefault->pNativeValue,pTos);
				}
				if( pObjAttr ){
					ph7_value *pValue = 0; /* cc warning */
					/* Check attribute access */
					if( PH7_VmClassAttrAccess(&(*pVm),pClass,pObjAttr->pAttr,FALSE) ){
						if( (pObjAttr->pAttr->iFlags & (PH7_CLASS_ATTR_HOOK_GET|PH7_CLASS_ATTR_HOOK_SET))
						 && !VmHookGuardHeld(pVm,(void *)pThis,pObjAttr->pAttr) ){
							/* PHP 8.4 property hooks: route reads, writes, and the
							 * read-modify-write forms through the synthesized hook
							 * methods. A held guard (either kind) means we are INSIDE
							 * one of this property's own hook bodies — fall through to
							 * the raw backing slot for BOTH directions (php: `$this->x`
							 * within any of x's hooks addresses the backing store). */
							VmInstr *pNextH = pInstr + 1;
							int bPlainStore = (pNextH->iOp == PH7_OP_STORE && pNextH->iP2 != 0);
							int bCoalesceW = pInstr->iP2 == PH7_MEMBER_WRITE
								&& pNextH->iOp == PH7_OP_NULLC_JMP;
							/* ++/--/compound-assign: the modify op FOLLOWS the member
							 * directly (the compiler tags compound-assign members
							 * PH7_MEMBER_WRITE too, so classify by the next op, not iP2;
							 * the !bPlainStore term is load-bearing — VmMemberNextIsWrite
							 * returns 1 for a member OP_STORE too) */
							int bRmwNext = !bPlainStore && VmMemberNextIsWrite(pNextH);
							int bSubscriptW = !bPlainStore && !bCoalesceW && !bRmwNext
								&& pInstr->iP2 == PH7_MEMBER_WRITE;
							if( bPlainStore ){
								/* Arm the pending hook-set for the following OP_STORE — it
								 * dispatches the set hook, or throws the read-only Error
								 * when the property only has a get hook. (The scalar
								 * transient is safe here: its window is exactly one
								 * instruction, MEMBER -> STORE, nothing runs in between.) */
								pThis->iRef++;
								pVm->pHookSetThis = pThis;
								pVm->pHookSetAttr = pObjAttr->pAttr;
								pTos->nIdx = SXU32_HIGH; /* sentinel slot for OP_STORE */
								PH7_ClassInstanceUnref(pThis);
								VM_EXIT_BREAK;
							}
							if( bSubscriptW || (VmMemberFetchIsRefSource(pInstr) && pInstr->bRefSrc == 1) ){
								/* Subscript write base ($o->m[] = v, $o->m[$k] = v), or the
								 * SOURCE of a reference (`$r =& $o->m`, `[&$o->m]`, a
								 * by-reference foreach over it; bRefSrc 1 -- the CONTAINER of
								 * a write, `$o->m->x = v`, reads through the get hook):
								 * php's catchable Error, with
								 * or without a set hook (a by-ref `&get` hook allows it, below).
								 * The op completes benignly
								 * with a null temp; the fetch-point router lands the throw.
								 * A subscript write READS through the get hook first (php's
								 * read_property in write mode): an OBJECT it answers is a
								 * handle, and takes the write itself (`$o->coll[] = v` on an
								 * ArrayAccess); only anything else is the Error. */
								SyBlob sErrMsg;
								{
									/* a `&get` hook hands out a reference: the write, or
									 * the bind, reaches the variable it returned */
									ph7_value sHookRef;
									sxu32 nHookRef;
									PH7_MemObjInit(pVm,&sHookRef);
									if( PH7_VmHookGetAttrRef(pThis,pObjAttr,&sHookRef,&nHookRef) != SXERR_NOTFOUND ){
										PH7_MemObjStore(&sHookRef,pTos);
										pTos->nIdx = nHookRef;
										pTos->iFlags |= MEMOBJ_AUX_REFRET;
										PH7_MemObjRelease(&sHookRef);
										PH7_ClassInstanceUnref(pThis);
										VM_EXIT_BREAK;
									}
									PH7_MemObjRelease(&sHookRef);
								}
								if( bSubscriptW ){
									ph7_value sHookObj;
									PH7_MemObjInit(pVm,&sHookObj);
									if( PH7_VmHookGetAttrValue(pThis,pObjAttr,&sHookObj) != SXERR_NOTFOUND
									 && (pVm->nBoundaryRc != 0 || (sHookObj.iFlags & MEMOBJ_OBJ)) ){
										/* (a throw from the hook is parked: the router lands it) */
										PH7_MemObjStore(&sHookObj,pTos);
										pTos->nIdx = SXU32_HIGH;
										PH7_MemObjRelease(&sHookObj);
										PH7_ClassInstanceUnref(pThis);
										VM_EXIT_BREAK;
									}
									PH7_MemObjRelease(&sHookObj);
								}
								SyBlobInit(&sErrMsg,&pVm->sAllocator);
								SyBlobFormat(&sErrMsg,"Indirect modification of %z::$%z is not allowed",
									&pThis->pClass->sDisp,&pObjAttr->pAttr->sName);
								VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"Error",sizeof("Error")-1,&sErrMsg));
								PH7_ClassInstanceUnref(pThis);
								VM_EXIT_BREAK;
							}
							if( (pObjAttr->pAttr->iFlags & (PH7_CLASS_ATTR_HOOK_GET|PH7_CLASS_ATTR_HOOK_VIRTUAL))
							 == PH7_CLASS_ATTR_HOOK_VIRTUAL ){
								/* VIRTUAL set-only property: there is no backing store to
								 * fall back to, so EVERY read context — plain read,
								 * isset()/empty() (php throws there too, probe-verified),
								 * the ??= test, an RMW read — is php's catchable
								 * write-only Error. */
								SyBlob sErrMsg;
								SyBlobInit(&sErrMsg,&pVm->sAllocator);
								SyBlobFormat(&sErrMsg,"Property %z::$%z is write-only",
									&pThis->pClass->sDisp,&pObjAttr->pAttr->sName);
								VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"Error",sizeof("Error")-1,&sErrMsg));
								PH7_ClassInstanceUnref(pThis);
								VM_EXIT_BREAK;
							}
							if( VmMemberCtxIsLookup(pInstr->iP2) ){
								/* isset()/empty()/`??` on a hooked property all call the get
								 * hook (php): isset is "get() !== null", empty tests the
								 * value, and `??` IS the value. */
								ph7_value sHookRet;
								PH7_MemObjInit(pVm,&sHookRet);
								if( PH7_VmHookGetAttrValue(pThis,pObjAttr,&sHookRet) != SXERR_NOTFOUND ){
									if( !VmMemberCtxWantsValue(pInstr->iP2) ){
										/* isset(): the trailing builtin tests NULL-ness of what
										 * it is handed, so "not set" has to BE null. Storing
										 * bool(FALSE) here made `isset($o->p)` answer TRUE for
										 * a get hook returning null — the same non-null marker
										 * convention the __isset path uses. */
										if( (sHookRet.iFlags & MEMOBJ_NULL) == 0 ){
											pTos->x.iVal = 1;
											MemObjSetType(pTos,MEMOBJ_BOOL);
										}else{
											MemObjSetType(pTos,MEMOBJ_NULL);
										}
									}else{
										/* empty() judges the value; `??` IS the value. */
										PH7_MemObjStore(&sHookRet,pTos);
									}
									pTos->nIdx = SXU32_HIGH;
									PH7_MemObjRelease(&sHookRet);
									PH7_ClassInstanceUnref(pThis);
									VM_EXIT_BREAK;
								}
								PH7_MemObjRelease(&sHookRet);
							}
							if( !bCoalesceW && !bRmwNext && !VmMemberCtxIsLookup(pInstr->iP2) ){
								/* Read: dispatch __phl_hook_get_NAME (inheritance-aware) */
								ph7_value sHookRet;
								PH7_MemObjInit(pVm,&sHookRet);
								if( pInstr->iP2 == PH7_MEMBER_DEFPATH ){
									/* a deferred ARGUMENT through a `&get` hook: the
									 * variable it returned is what a by-reference
									 * parameter binds, and its value a by-value one's */
									sxu32 nHookRef;
									if( PH7_VmHookGetAttrRef(pThis,pObjAttr,&sHookRet,&nHookRef) != SXERR_NOTFOUND ){
										PH7_MemObjStore(&sHookRet,pTos);
										pTos->nIdx = nHookRef;
										pTos->iFlags |= MEMOBJ_AUX_REFRET;
										PH7_MemObjRelease(&sHookRet);
										PH7_ClassInstanceUnref(pThis);
										VM_EXIT_BREAK;
									}
								}
								if( PH7_VmHookGetAttrValue(pThis,pObjAttr,&sHookRet) != SXERR_NOTFOUND ){
									if( pInstr->iP2 == PH7_MEMBER_DEFPATH ){
										/* A deferred call ARGUMENT of a HOOKED property. The
										 * get hook has answered, as php's does; what a
										 * by-REFERENCE parameter then gets is not a notice
										 * but php's refusal — a by-value hook has no slot
										 * to alias (a `&get` one answered above) — while a
										 * by-VALUE one simply takes the hook's value. */
										VmDeferredPath *pPre = VmDeferPathNewPrefetch(&(*pVm),
											VM_OVER_HOOK,pThis->pClass,&pObjAttr->pAttr->sName,&sHookRet);
										if( pPre ){
											PH7_MemObjRelease(pTos);
											pTos->x.pOther = pPre;
											pTos->iFlags = MEMOBJ_NULL | MEMOBJ_AUX_DEFPATH;
											pTos->nIdx = SXU32_HIGH;
											PH7_MemObjRelease(&sHookRet);
											PH7_ClassInstanceUnref(pThis);
											VM_EXIT_BREAK;
										}
									}
									PH7_MemObjStore(&sHookRet,pTos);
									pTos->nIdx = SXU32_HIGH;
									PH7_MemObjRelease(&sHookRet);
									PH7_ClassInstanceUnref(pThis);
									VM_EXIT_BREAK;
								}
								PH7_MemObjRelease(&sHookRet);
							}
							if( bCoalesceW || bRmwNext ){
								/* `$o->x ??= v` (bCoalesceW) and the read-modify-write
								 * forms `$o->x++`, `$o->x .= v`, … (bRmwNext): php reads
								 * through the get hook (raw backing when the property is
								 * set-only) and writes through the set hook.
								 *   - ??=: the test value goes on the stack and a
								 *     COAL_HOOK entry is pushed for the OP_NULLC_STORE
								 *     at the jump target; the fetch-point sweep drops it
								 *     when the short-circuit jump skips the assign or a
								 *     throw abandons the RHS (the entry is NOT a scalar
								 *     transient — nested stores/coalesces in the RHS
								 *     stack their own entries above it).
								 *   - RMW: the value goes into a fresh SCRATCH slot the
								 *     modify op mutates in place; the entry makes the
								 *     op's tail dispatch the set side with the computed
								 *     value (PH7_HOOK_RMW_WRITEBACK). */
								ph7_value sCur;
								sxi32 rcCur;
								PH7_MemObjInit(pVm,&sCur);
								rcCur = PH7_VmHookGetAttrValue(pThis,pObjAttr,&sCur);
								if( rcCur == SXERR_NOTFOUND ){
									/* set-only hook (or guard edge): the read side is the
									 * raw backing store (php) */
									ph7_value *pBack = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pObjAttr->nIdx);
									if( pBack ){
										PH7_MemObjStore(pBack,&sCur);
									}
								}else if( pVm->nBoundaryRc != 0 ){
									/* the get hook threw: leave the null temp; the
									 * fetch-point router lands the parked throw —
									 * nothing is armed. */
									PH7_MemObjRelease(&sCur);
									PH7_ClassInstanceUnref(pThis);
									VM_EXIT_BREAK;
								}
								if( bCoalesceW ){
									VmHookRmw sPend;
									PH7_MemObjStore(&sCur,pTos);
									pTos->nIdx = SXU32_HIGH;
									PH7_MemObjRelease(&sCur);
									sPend.iKind = VM_HOOK_PEND_COAL_HOOK;
									sPend.pThis = pThis;
									sPend.pAttr = pObjAttr->pAttr;
									sPend.nBackIdx = SXU32_HIGH;
									sPend.nScratchIdx = SXU32_HIGH;
									SyBlobInit(&sPend.sName,&pVm->sAllocator);
									sPend.pOwnerStack = (void *)pStack;
									sPend.pInstrs = (void *)aInstr;
									sPend.nJmpPc = (sxu32)(pc + 1);            /* the OP_NULLC_JMP */
									sPend.nPc = (sxu32)(pNextH->iP2 - 1);      /* the OP_NULLC_STORE */
									pThis->iRef++;
									SySetPut(&pVm->aHookRmw,(const void *)&sPend);
									PH7_ClassInstanceUnref(pThis);
									VM_EXIT_BREAK;
								}
								{
									ph7_value *pScr = PH7_ReserveMemObj(&(*pVm));
									if( pScr ){
										VmHookRmw sRmw;
										PH7_MemObjStore(&sCur,pScr);
										PH7_MemObjStore(&sCur,pTos);
										pTos->nIdx = pScr->nIdx;
										sRmw.iKind = VM_HOOK_PEND_RMW;
										sRmw.pThis = pThis;
										sRmw.pAttr = pObjAttr->pAttr;
										sRmw.nBackIdx = SXU32_HIGH;
										sRmw.nScratchIdx = pScr->nIdx;
										SyBlobInit(&sRmw.sName,&pVm->sAllocator);
										sRmw.pOwnerStack = (void *)pStack;
										sRmw.pInstrs = (void *)aInstr;
										sRmw.nJmpPc = (sxu32)(pc + 1);  /* the modify op ... */
										sRmw.nPc = (sxu32)(pc + 1);     /* ... is the whole window */
										pThis->iRef++;
										SySetPut(&pVm->aHookRmw,(const void *)&sRmw);
									}
									/* OOM: pScr == 0 — leave the null temp (loud allocator
									 * diagnostics already fired) */
									PH7_MemObjRelease(&sCur);
									PH7_ClassInstanceUnref(pThis);
									VM_EXIT_BREAK;
								}
							}
						}
						/* `$o->p[$k] = v`, `$o->p[] = v` and `unset($o->p[$k])`: the
						 * property is the BASE of a subscript write, so the write lands
						 * inside whatever it holds. php screens that where it screens a
						 * store -- `Cannot indirectly modify readonly property C::$p` --
						 * and it screens it BEFORE the uninitialized-typed read below,
						 * which is why this sits in front. PHL wrote through to the
						 * array a readonly property held. */
						{
							VmInstr *pNextI = pInstr + 1;
							int bStoreI = (pNextI->iOp == PH7_OP_STORE && pNextI->iP2 != 0);
							int bCoalI = pNextI->iOp == PH7_OP_NULLC_JMP;
							/* The next op being an unset()'s subscript is not enough: a
							 * property read as the KEY (`unset($a[$this->k])`) is followed
							 * by that same op. Only the container the unset reaches
							 * through carries the unset-container mark (bRefSrc 5). */
							int bUnsetBase = pInstr->iP2 == PH7_MEMBER_READ && pInstr->bRefSrc == 5
								&& pNextI->iOp == PH7_OP_LOAD_IDX && VM_IDX_IS_UNSET(pNextI->iP2);
							int bBaseW = bUnsetBase
								|| (pInstr->iP2 == PH7_MEMBER_WRITE
								    && !bStoreI && !bCoalI && !VmMemberNextIsWrite(pNextI));
							if( bUnsetBase && (pObjAttr->iState & VM_CLASS_ATTR_UNINIT) ){
								/* an unset() reaching through an uninitialized property
								 * finds nothing to remove, and php says nothing (its
								 * BP_VAR_UNSET fetch answers the undefined value) */
								bBaseW = 0;
							}
							if( bBaseW && !PH7_VmGuardedObjectByCopy(&(*pVm),pObjAttr->nIdx) ){
								/* (an object it holds takes the subscript write itself) */
								sxi32 rcInd = PH7_VmCheckIndirectModify(&(*pVm),pObjAttr->nIdx);
								if( rcInd != SXRET_OK ){
									VmBoundaryPark(&(*pVm),rcInd);
									PH7_MemObjRelease(pTos);
									pTos->nIdx = SXU32_HIGH;
									PH7_ClassInstanceUnref(pThis);
									VM_EXIT_BREAK;
								}
							}
						}
						/* PHP 7.4+: reading an uninitialized typed property is an Error.
						 * We can only raise it on a real read, not when the slot is the
						 * LHS of an assignment — peek at the next instruction to decide.
						 * Safe: the compiler always emits a terminating PH7_OP_DONE, so
						 * pInstr+1 is in-bounds while we are inside a non-DONE opcode. */
						if( (pObjAttr->iState & VM_CLASS_ATTR_UNINIT)
						 && (pObjAttr->pAttr->iFlags & PH7_CLASS_ATTR_TYPED) ){
							VmInstr *pNext = pInstr + 1;
							int bIsLhs = 0;
							if( pNext->iOp == PH7_OP_STORE && pNext->iP2 ){
								bIsLhs = 1;
							}
							if( pInstr->iP2 == PH7_MEMBER_LIST_TARGET ){
								/* Destructuring target: the OP_LOAD_LIST store (typed-
								 * enforced) initializes it — never a read (php). */
								bIsLhs = 1;
							}
							/* isset()/empty()/`??` read an uninitialized typed property
							 * as "not set" — a silent miss, NOT the Error a plain read
							 * raises (php). The compiler tags such an access iP2 =
							 * ISSET/EMPTY; treat it like the assignment-LHS case and fall
							 * through to load the slot's NULL. */
							if( VmMemberCtxIsLookup(pInstr->iP2) ){
								bIsLhs = 1;
							}
							/* A WRITE base is not a read either. `$o->p ??= v` takes the
							 * slot's NULL and assigns over it, and a DIMENSION write
							 * (`$o->t['n'] = v`) AUTO-INITIALIZES an array when the
							 * declared type has room for one -- php's
							 * zend_handle_fetch_obj_flags -- or refuses with its own
							 * TypeError when it does not. Raising the read Error here
							 * instead is what stopped Doctrine's ClassMetadata, whose
							 * `public array $table;` is filled exactly that way. */
							if( (pInstr + 1)->iOp == PH7_OP_NULLC_JMP ){
								bIsLhs = 1;   /* `$o->p ??= v` assigns over the unset slot */
							}else if( pInstr->iP2 == PH7_MEMBER_READ && pInstr->bRefSrc == 3 ){
								/* The container of a read-modify-write (`$o->p->q += 1`,
								 * `$o->p->q++`) is READ first, and php's read of an
								 * uninitialized typed property is the Error below. */
							}else if( pInstr->iP2 == PH7_MEMBER_READ && pInstr->bRefSrc >= 4 ){
								/* The OBJECT a property write reaches through: php's write
								 * fetch of an uninitialized typed property answers its
								 * undefined value and initializes nothing, so the write
								 * after it is `Attempt to assign property ... on null` --
								 * unless the property is readonly, whose write fetch is
								 * refused outright (zend_std_read_property, BP_VAR_W). */
								sxi32 rcCont = SXRET_OK;
								if( pInstr->bRefSrc == 4 && pObjAttr->pAttr
								 && (pObjAttr->pAttr->iFlags
								     & (PH7_CLASS_ATTR_READONLY|PH7_CLASS_ATTR_PRIVATE_SET|PH7_CLASS_ATTR_PROTECTED_SET))
								 && (rcCont = PH7_VmCheckIndirectModifyAttr(&(*pVm),pClass,pObjAttr->pAttr)) != SXRET_OK ){
									/* (and an asymmetric one's, from a scope its
									 * set-visibility excludes: php's indirect sentence) */
									VmBoundaryPark(&(*pVm),rcCont);
									PH7_ClassInstanceUnref(pThis);
									VM_EXIT_BREAK;
								}
								bIsLhs = 1;
							}else if( VmMemberFetchIsRefSource(pInstr) ){
								/* A REFERENCE fetch has a rule of its own: php seeds NULL
								 * and binds when the declared type admits one, and refuses
								 * with `Cannot access uninitialized non-nullable property
								 * ... by reference` when it does not. The auto-initialize
								 * rule below belongs to a DIMENSION write, and running it
								 * here turned `?int $t` into an ARRAY. */
								sxi32 rcRs = VmRefUninitTypedProperty(&(*pVm),pClass,pObjAttr,
									(ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pObjAttr->nIdx));
								if( rcRs != SXRET_OK ){
									VmBoundaryPark(&(*pVm),rcRs);
									PH7_ClassInstanceUnref(pThis);
									VM_EXIT_BREAK;
								}
								bIsLhs = 1;
							}else if( VmMemberFetchForWrite(pInstr) ){
								sxi32 rcAI = VmAutoInitArrayProperty(&(*pVm),pObjAttr,
									(ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pObjAttr->nIdx));
								if( rcAI != SXRET_OK ){
									VmBoundaryPark(&(*pVm),rcAI);
									PH7_ClassInstanceUnref(pThis);
									VM_EXIT_BREAK;
								}
								bIsLhs = 1;
							}
							if( !bIsLhs ){
								sxi32 rcU = VmThrowUninitializedPropertyError(&(*pVm),pClass,pObjAttr->pAttr);
								PH7_ClassInstanceUnref(pThis);
								if( rcU == PH7_ABORT ){
									VM_EXIT_ABORT;
								}
								{
									sxi32 iRp;
									if( VmRecordedResume(pVm,&iRp,pState->pEntryFrame,aInstr) ){
										PH7_RESUME_DRAIN()
										pc = iRp;
										VM_EXIT_BREAK;
									}
								}
								VM_EXIT_EXCEPTION;
							}
						}
						if( (pObjAttr->iState & VM_CLASS_ATTR_UNINIT) == 0
						 && pInstr->iP2 == PH7_MEMBER_WRITE && VmMemberFetchForWrite(pInstr)
						 && (pObjAttr->pAttr->iFlags & PH7_CLASS_ATTR_TYPED) ){
							/* A dimension write promotes null and false to an array too, and
							 * php holds that to the declared type just as for an
							 * uninitialized property (zend_handle_fetch_obj_flags) */
							sxi32 rcAI = VmAutoInitArrayRefused(&(*pVm),pObjAttr,
								(ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pObjAttr->nIdx));
							if( rcAI != SXRET_OK ){
								VmBoundaryPark(&(*pVm),rcAI);
								PH7_ClassInstanceUnref(pThis);
								VM_EXIT_BREAK;
							}
						}
						/* Load attribute */
						pValue = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pObjAttr->nIdx);
						if( pValue ){
							if( pThis->iRef < 2 ){
								/* Perform a store operation,rather than a load operation since
								 * the class instance '$this' will be deleted shortly.
								 */
								PH7_MemObjStore(pValue,pTos);
							}else{
								/* Simple load */
								PH7_MemObjLoad(pValue,pTos);
							}
							if( (pObjAttr->pAttr->iFlags & PH7_CLASS_ATTR_CONSTANT) == 0 ){
								if( pThis->iRef > 1 ){
									/* Load attribute index */
									pTos->nIdx = pObjAttr->nIdx;
									if( VmMemberFetchIsRefSource(pInstr)
									 && (pObjAttr->iState & (VM_CLASS_ATTR_REFBOUND|VM_CLASS_ATTR_REFSRCPIN)) == 0
									 && !PH7_VmPropertyRefusesReference(&(*pVm),pObjAttr) ){
										/* This fetch is about to become a reference, so php makes
										 * THIS property a reference too. The table cannot name a
										 * property as a holder, so without a pin of its own the
										 * slot's only recorded holder is the other end's -- and
										 * `$q->p =& $o->p` followed by $q's death freed the value
										 * and left $o->p reading NULL. One counted pin, given back
										 * when the property is released; the bit makes it
										 * idempotent, so a source fetched in a loop pins once.
										 * A property no reference can reach is no source: its
										 * bind copies or refuses, and a pin there kept the
										 * value alive past its owner. */
										pObjAttr->iState |= VM_CLASS_ATTR_REFSRCPIN;
										PH7_VmPinRefSource(&(*pVm),pObjAttr->nIdx);
									}
								}
							}
							if( (pObjAttr->pAttr->iFlags & PH7_CLASS_ATTR_NATIVE_SET)
							 && !VmMemberNativeSetKeepsSlot(pInstr) ){
								pTos->nIdx = SXU32_HIGH;
								pTos->iFlags |= MEMOBJ_AUX_NATIVEPROP;
							}
						}
						if( pInstr->iP2 == PH7_MEMBER_ISSET ){
							/* isset() tests null-ness and nothing else, so reduce the loaded
							 * value to the same non-null marker the __isset and get-hook
							 * paths push. A property read off a TEMPORARY receiver
							 * (`isset(f()->p)`, `isset((new C)->p)`, and now every
							 * intermediate link of an accessor chain) leaves no variable
							 * index behind, and the trailing builtin read that as a
							 * CONSTANT and warned -- a diagnostic php has no equivalent of,
							 * its isset() being a language construct rather than a call. */
							int bSet = (pTos->iFlags & MEMOBJ_NULL) == 0;
							PH7_MemObjRelease(pTos);
							if( bSet ){
								pTos->x.iVal = 1;
								MemObjSetType(pTos,MEMOBJ_BOOL);
							}
							pTos->nIdx = SXU32_HIGH;
						}
					}else{
						/* Inaccessible (private/protected) from this scope. php consults
						 * __get here exactly like a missing property (band A #3a) before
						 * erroring; the guard keeps a self-recursive read from looping. */
						ph7_class_method *pGetMagic = 0;
						/* A WRITE-context fetch (the base of `$o->p[k] = v`) reads through
						 * __get in php too — the write then lands on the value it answered
						 * and is lost, with php's indirect-modification notice. PHL refused
						 * the whole statement with `Cannot access private property` instead,
						 * a fatal on a program php runs. A plain store and a `??=` keep
						 * their own paths below. */
						if( !VmMemberCtxIsLookup(pInstr->iP2)
						 && (VmMemberFetchForWrite(pInstr)
						  || (pInstr->iP2 != PH7_MEMBER_WRITE && !VmMemberNextIsWrite(pInstr + 1))) ){
							pGetMagic = PH7_ClassExtractMethod(pClass,"__get",sizeof("__get")-1);
						}
						/* ++/--/compound-assign on a DECLARED but inaccessible property:
						 * php's accessors answer for it exactly as they do for a missing
						 * one (__get, modify, __set), where PHL raised
						 * `Cannot access private property C::$n`. A plain store keeps its
						 * own __set park below — it is a write, but not a read-modify-write. */
						if( VmMemberNextIsRmw(pInstr + 1)
						 && VmMagicRmwEligible(pVm,pClass,pThis,&sName) ){
							/* The name was already popped and pTos released above, so
							 * sName is the instruction's own literal here. */
							ph7_value sRmwVal;
							sxu32 nRmwScratch;
							PH7_MemObjInit(pVm,&sRmwVal);
							VmMagicRmwArm(&(*pVm),pThis,pClass,&sName,&sRmwVal,&nRmwScratch,
								(void *)pStack,(void *)aInstr,(sxu32)(pc + 1));
							PH7_MemObjStore(&sRmwVal,pTos);
							pTos->nIdx = nRmwScratch;
							PH7_MemObjRelease(&sRmwVal);
							PH7_ClassInstanceUnref(pThis);
							VM_EXIT_BREAK;
						}
						if( pGetMagic && !VmMagicGuardHeld(pVm,(void *)pThis,&sName,'g') ){
							ph7_value sMagicRet;
							PH7_MemObjInit(pVm,&sMagicRet);
							VmMagicGuardPush(pVm,(void *)pThis,&sName,'g');
							PH7_ClassInstanceCallMagicMethod(&(*pVm),pClass,pThis,"__get",sizeof("__get")-1,&sName,&sMagicRet);
							VmMagicGuardPop(pVm);
							if( VmMemberFetchForWrite(pInstr) ){
								PH7_VmOverloadedPropNotice(&(*pVm),pClass,&sName,&sMagicRet);
							}
							/* The name was already popped and pTos released above; just
							 * take the magic result as the expression value. */
							PH7_MemObjStore(&sMagicRet,pTos);
							pTos->nIdx = SXU32_HIGH;
							PH7_MemObjRelease(&sMagicRet);
							PH7_ClassInstanceUnref(pThis);
							VM_EXIT_BREAK;
						}
						if( VmMemberCtxIsLookup(pInstr->iP2) ){
							/* isset/empty on an inaccessible property: php consults __isset
							 * (band A #3b), and is silently false without it — never an
							 * Error (pre-fix PHL fataled here). */
							ph7_class_method *pIssetMagic = PH7_ClassExtractMethod(pClass,"__isset",sizeof("__isset")-1);
							int bSet = 0;
							if( pIssetMagic && !VmMagicGuardHeld(pVm,(void *)pThis,&sName,'i') ){
								ph7_value sIssetRet;
								PH7_MemObjInit(pVm,&sIssetRet);
								VmMagicGuardPush(pVm,(void *)pThis,&sName,'i');
								PH7_ClassInstanceCallMagicMethod(&(*pVm),pClass,pThis,"__isset",sizeof("__isset")-1,&sName,&sIssetRet);
								VmMagicGuardPop(pVm);
								PH7_MemObjToBool(&sIssetRet);
								bSet = sIssetRet.x.iVal != 0;
								PH7_MemObjRelease(&sIssetRet);
							}
							if( pInstr->iP2 == PH7_MEMBER_COALESCE && pIssetMagic == 0 ){
								/* `??` with no __isset to gate it: php reads straight through
								 * __get, exactly as it does for a MISSING property. The
								 * __get dispatch just above this block is gated on a
								 * non-lookup context, so answer here. */
								ph7_class_method *pCoalGet = PH7_ClassExtractMethod(pClass,"__get",sizeof("__get")-1);
								if( pCoalGet && !VmMagicGuardHeld(pVm,(void *)pThis,&sName,'g') ){
									ph7_value sCoalRet;
									PH7_MemObjInit(pVm,&sCoalRet);
									VmMagicGuardPush(pVm,(void *)pThis,&sName,'g');
									PH7_ClassInstanceCallMagicMethod(&(*pVm),pClass,pThis,"__get",sizeof("__get")-1,&sName,&sCoalRet);
									VmMagicGuardPop(pVm);
									PH7_MemObjStore(&sCoalRet,pTos);
									pTos->nIdx = SXU32_HIGH;
									PH7_MemObjRelease(&sCoalRet);
								}
								PH7_ClassInstanceUnref(pThis);
								VM_EXIT_BREAK;
							}
							if( bSet ){
								if( VmMemberCtxWantsValue(pInstr->iP2) ){
									ph7_class_method *pEmptyGet = PH7_ClassExtractMethod(pClass,"__get",sizeof("__get")-1);
									ph7_value sEmptyVal;
									PH7_MemObjInit(pVm,&sEmptyVal);
									if( pEmptyGet && !VmMagicGuardHeld(pVm,(void *)pThis,&sName,'g') ){
										VmMagicGuardPush(pVm,(void *)pThis,&sName,'g');
										PH7_ClassInstanceCallMagicMethod(&(*pVm),pClass,pThis,"__get",sizeof("__get")-1,&sName,&sEmptyVal);
										VmMagicGuardPop(pVm);
									}
									PH7_MemObjStore(&sEmptyVal,pTos);
									pTos->nIdx = SXU32_HIGH;
									PH7_MemObjRelease(&sEmptyVal);
								}else{
									pTos->x.iVal = 1;
									MemObjSetType(pTos,MEMOBJ_BOOL);
									pTos->nIdx = SXU32_HIGH;
								}
							}
							PH7_ClassInstanceUnref(pThis);
							VM_EXIT_BREAK;
						}
						{
							/* A plain store to an inaccessible property dispatches __set
							 * (band A #3b): park the receiver+name for the following
							 * OP_STORE, exactly like the missing-property case. */
							VmInstr *pNextW = pInstr + 1;
							if( pNextW->iOp == PH7_OP_STORE && pNextW->iP2 != 0 ){
								ph7_class_method *pSetMagic = PH7_ClassExtractMethod(pClass,"__set",sizeof("__set")-1);
								if( pSetMagic && !VmMagicGuardHeld(pVm,(void *)pThis,&sName,'s') ){
									pThis->iRef++;
									pVm->pMagicSetThis = pThis;
									SyBlobReset(&pVm->sMagicSetName);
									SyBlobAppend(&pVm->sMagicSetName,(const void *)sName.zString,sName.nByte);
									pTos->nIdx = SXU32_HIGH; /* sentinel slot for OP_STORE */
									PH7_ClassInstanceUnref(pThis);
									VM_EXIT_BREAK;
								}
							}
						}
						if( ((pInstr + 1)->iOp == PH7_OP_NULLC || (pInstr + 1)->iOp == PH7_OP_NULLC_JMP)
						 && pInstr->iP2 != PH7_MEMBER_WRITE ){
							/* `$o->priv ?? default` (OP_NULLC; NULLC_JMP is the `??=`
							 * pre-test): php treats `??` as an isset-style lookup — an
							 * inaccessible property yields null SILENTLY (the
							 * __isset/__get consults already ran above), letting the
							 * coalesce pick the default. */
							PH7_ClassInstanceUnref(pThis);
							VM_EXIT_BREAK; /* pTos is already the null temp */
						}
						/* A subclass reading a PARENT's PRIVATE property used to be
						 * special-cased into an "Undefined property" warning here. It is
						 * php's answer, but not because of the SCOPE: the base's private
						 * lives under its mangled storage name, so the subclass's plain
						 * lookup never reaches this point at all -- and reading the SAME
						 * property on an instance of the declaring class, which does, is
						 * php's ordinary visibility refusal. Deciding it from the scope
						 * turned that one into a warning too. */
						/* Genuinely inaccessible: php's CATCHABLE Error (parked on the
						 * boundary rail; the fetch-point router lands it — it was an
						 * uncatchable VmReportUncaughtException+Abort before). */
						{
						SyBlob sErrMsg;
						const char *zVis = pObjAttr->pAttr->iProtection == PH7_CLASS_PROT_PRIVATE ? "private" : "protected";
						SyBlobInit(&sErrMsg,&pVm->sAllocator);
						SyBlobFormat(&sErrMsg,"Cannot access %s property %z::$%z",
							zVis,&pClass->sDisp,&sName);
						PH7_ClassInstanceUnref(pThis);
						VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"Error",sizeof("Error")-1,&sErrMsg));
						SyBlobRelease(&sErrMsg);
						VM_EXIT_BREAK;
						}
					}
				}
				/* Safely unreference the object */
				PH7_ClassInstanceUnref(pThis);
			}
		}else{
			if( (pNos->iFlags & MEMOBJ_AUX_STROFFSET)
			 && (pInstr->iP2 == PH7_MEMBER_WRITE || pInstr->iP2 == PH7_MEMBER_UNSET
			  || pInstr->iP2 == PH7_MEMBER_LIST_TARGET || pInstr->iP2 == PH7_MEMBER_REF_TARGET
			  /* A reference SOURCE (`$r =& $s[0]->p`) is compiled as a READ here on
			   * purpose — php hands back a copy for a handler-backed property — so the
			   * bind that follows is what makes it a reach-inside, exactly as it does
			   * for a subscript. */
			  || (pInstr->iP2 == PH7_MEMBER_READ
			      && ((pInstr + 1)->iOp == PH7_OP_STORE_REF
			       || (pInstr + 1)->iOp == PH7_OP_LOAD_REF
			       || (pInstr + 1)->iOp == PH7_OP_STORE_IDX_REF))) ){
				/* The base is a string OFFSET and this reaches INSIDE it. php refuses every
				 * such reach and words the refusal from what is doing the reaching, so a
				 * PROPERTY is `Cannot use string offset as an object` where a subscript is
				 * `... as an array` — `$s[0]->p = 1`, `$s[0]->p += 1`, `$s[0]->p ??= 1` and
				 * `unset($s[0]->p)` alike. PHL reported the generic non-object write
				 * (`Attempt to assign property "p" on string`) and said nothing at all for
				 * the unset. A METHOD CALL is not one of these: php keeps `Call to a member
				 * function p() on string` there, and so does the path below. */
				sxi32 rcSo;
				VmPopOperand(&pTos,1);
				PH7_MemObjRelease(pTos);
				MemObjSetType(pTos,MEMOBJ_NULL);
				pTos->nIdx = SXU32_HIGH;
				rcSo = VmThrowFromVm(&(*pVm),"Error","Cannot use string offset as an object",
					sizeof("Cannot use string offset as an object")-1);
				if( rcSo == SXERR_ABORT ){ VM_EXIT_ABORT; }
				rc = rcSo;
				PH7_THROW_ROUTE_MIDEXPR(rc)
			}
			/* `->` on a non-object (e.g. a null intermediate). Silent in isset()/empty()/unset()
			 * context (iP2 2/3/4) so `isset($o->missing->x)` / `unset($o->missing->x)` match PHP. */
			if( pInstr->iP2 != PH7_MEMBER_UNSET && !VmMemberCtxIsLookup(pInstr->iP2)
			 && !(pInstr->iP2 == PH7_MEMBER_READ && pInstr->bRefSrc == 5) /* an unset()'s container */ ){
				/* php draws a sharp line here, and PH7 drew none: CALLING a method on a
				 * non-object is a catchable Error, while READING a property off one is a
				 * Warning that yields NULL. PH7 raised the same notice for both and
				 * carried on with NULL, so `$null->m()` silently did nothing. */
				SyString sMemb;
				const char *zVerb = 0;
				SyStringInitFromBuf(&sMemb,(const char *)SyBlobData(&pTos->sBlob),SyBlobLength(&pTos->sBlob));
				if( pInstr->iP2 == PH7_MEMBER_DEFPATH && pNos->nIdx != SXU32_HIGH ){
					/* A deferred call ARGUMENT (`f($u->p)`): which diagnostic php raises
					 * depends on the parameter, and this op does not know it — a by-VALUE
					 * binding is the read warning below, a by-REFERENCE one is php's
					 * `Attempt to modify property` Error. Record the step rooted at the
					 * base and let OP_CALL re-drive it in the mode the callee decides,
					 * exactly as a property MISSING on a real object is recorded. */
					VmDeferredPath *pPath = VmDeferPathNew(&(*pVm),0,pNos->nIdx,0);
					if( pPath && VmDeferPathPushProp(pPath,&sMemb) == SXRET_OK ){
						VmPopOperand(&pTos,1);   /* drop the property name */
						PH7_MemObjRelease(pTos); /* collapse the base slot into the carrier */
						pTos->x.pOther = pPath;
						pTos->iFlags = MEMOBJ_NULL | MEMOBJ_AUX_DEFPATH;
						pTos->nIdx = SXU32_HIGH;
						VM_EXIT_BREAK;
					}
					if( pPath ){
						VmFreeDeferredPath(pPath);
					}
					/* fall through to the immediate warning on allocation failure */
				}
				/* WRITING one is an Error too, and php picks its verb from what the
				 * write actually is. PH7 warned about a READ it never performed and
				 * then let the store fail into its own
				 * "Cannot perform assignment on a constant class attribute", so the
				 * script carried on past a statement php stops it for. The kind is
				 * read off the following instruction, the way every other write
				 * classification in this handler is (VmMemberFetchForWrite). */
				if( pInstr->iP2 == PH7_MEMBER_WRITE ){
					const VmInstr *pNextW = pInstr + 1;
					if( (pNextW->iOp == PH7_OP_STORE && pNextW->iP2 != 0)
					 || pNextW->iOp == PH7_OP_NULLC_JMP /* `$u->p ??= v` */
					 || VmNextIsCompoundAssign(pNextW) ){
						zVerb = "assign";
					}else if( pNextW->iOp == PH7_OP_INCR || pNextW->iOp == PH7_OP_DECR ){
						zVerb = "increment/decrement";
					}else{
						/* The base of a subscript write (`$u->p[] = v`): php asks the
						 * property for something to modify, and there is no property. */
						zVerb = "modify";
					}
				}else if( pInstr->iP2 == PH7_MEMBER_LIST_TARGET ){
					zVerb = "assign";
				}else if( pInstr->iP2 == PH7_MEMBER_REF_TARGET ){
					zVerb = "modify";
				}else if( VmMemberFetchIsRefSource(pInstr) ){
					/* `$r =& $o->missing->p`: the intermediate is null and php asks it
					 * for something to bind to, which is its `modify` sentence -- not
					 * the read warning this used to fall through to. */
					zVerb = "modify";
				}
				if( pInstr->iP2 == PH7_MEMBER_METHOD || zVerb ){
					SyBlob sErrM;
					sxi32 rcErr;
					SyBlobInit(&sErrM,&pVm->sAllocator);
					if( zVerb ){
						SyBlobFormat(&sErrM,"Attempt to %s property \"%z\" on %s",
							zVerb,&sMemb,VmArithValueName(pNos));
					}else{
						SyBlobFormat(&sErrM,"Call to a member function %z() on %s",
							&sMemb,VmArithValueName(pNos));
					}
					VmPopOperand(&pTos,1);
					PH7_MemObjRelease(pTos);
					MemObjSetType(pTos,MEMOBJ_NULL);
					pTos->nIdx = SXU32_HIGH;
					rcErr = VmThrowFromVm(&(*pVm),"Error",(const char *)SyBlobData(&sErrM),
						SyBlobLength(&sErrM));
					SyBlobRelease(&sErrM);
					if( rcErr == SXERR_ABORT ){ VM_EXIT_ABORT; }
					rc = rcErr;
					PH7_THROW_ROUTE_MIDEXPR(rc)
				}
				VmErrorFormat(&(*pVm),PH7_CTX_WARNING,"Attempt to read property \"%z\" on %s",
					&sMemb,VmArithValueName(pNos));
			}
			VmPopOperand(&pTos,1);
			PH7_MemObjRelease(pTos);
			pTos->nIdx = SXU32_HIGH; /* Assume we are loading a constant */
		}
	}else{
		/* Static member access using class name */
		pNos = pTos;
		pThis = 0;
		if( !pInstr->p3 ){
			SyStringInitFromBuf(&sName,(const char *)SyBlobData(&pTos->sBlob),SyBlobLength(&pTos->sBlob));
			pNos--;
#ifdef UNTRUST
			if( pNos < pStack ){
				VM_EXIT_ABORT;
			}
#endif
		}else{
			/* Attribute name already computed */
			SyStringInitFromBuf(&sName,pInstr->p3,SyStrlen((const char *)pInstr->p3));
		}
		if( (pNos->iFlags & MEMOBJ_OBJ) == 0 && !pInstr->bDiscard
		 && pInstr->p3 == 0 && pInstr->iP1 != 2 && pInstr->iP1 != 3 && pInstr->iP2 != PH7_MEMBER_METHOD
		 && sName.nByte == sizeof("class")-1
		 && SyStrnicmp(sName.zString,"class",sizeof("class")-1) == 0 ){
			/* `$expr::class` takes an OBJECT and nothing else: php compiles it to
			 * ZEND_FETCH_CLASS_NAME, which refuses every other operand -- a class NAME
			 * held in a string included -- with `Cannot use "::class" on <value>`. A
			 * written keyword (self::class) or a literal name (A::class, ('A')::class)
			 * is folded before it gets here. PHL looked the string up as a class, so
			 * `$c::class` answered the name back, or `Class "x" not found`. */
			SyBlob sErrCn;
			sxi32 rcCn;
			SyBlobInit(&sErrCn,&pVm->sAllocator);
			SyBlobFormat(&sErrCn,"Cannot use \"::class\" on %s",VmArithValueName(pNos));
			if( !pInstr->p3 ){
				VmPopOperand(&pTos,1);
			}
			PH7_MemObjRelease(pTos);
			MemObjSetType(pTos,MEMOBJ_NULL);
			pTos->nIdx = SXU32_HIGH;
			rcCn = VmThrowFromVm(&(*pVm),"TypeError",(const char *)SyBlobData(&sErrCn),
				SyBlobLength(&sErrCn));
			SyBlobRelease(&sErrCn);
			if( rcCn == SXERR_ABORT ){ VM_EXIT_ABORT; }
			rc = rcCn;
			PH7_THROW_ROUTE_MIDEXPR(rc)
		}
		if( pNos->iFlags & (MEMOBJ_STRING|MEMOBJ_OBJ) ){
			ph7_class *pClass = 0;
			/* A FORWARDING static call — self::/parent::/static:: — preserves the
			 * caller's late-static-binding class (php); a non-forwarding C::m() resets
			 * it to C. The receiver slot below keeps the literal keyword, which OP_CALL
			 * can't resolve, so it would fall back to the callee's DECLARING class and
			 * lose LSB. Remember the live LSB class here and stamp it onto the receiver
			 * after the method name is pushed. */
			int bForwardingCall = 0;
			ph7_class *pForwardLsb = 0;
			/* The class operand as WRITTEN (`self`, `Foo`): a self-referencing
			 * constant's Error names it so. Copied, since the evaluation that may
			 * need it can move the operand stack. */
			char zWrittenCls[128];
			sxu32 nWrittenCls = 0;
			/* Same rail snapshot as OP_NEW: the lookup below can run an autoloader that
			 * throws, and php then reports that exception and nothing else. */
			sxi32 nMbBrc = pVm->nBoundaryRc;
			const void *pMbRes = (const void *)pVm->pResumeFrame;
			if( pNos->iFlags & MEMOBJ_OBJ ){
				/* Class already instantiated */
				pThis = (ph7_class_instance *)pNos->x.pOther;
				pClass = pThis->pClass;
				pThis->iRef++; /* Deffer garbage collection */
			}else{
				/* Try to extract the target class */
				if( SyBlobLength(&pNos->sBlob) > 0 ){
					const char *zCls = (const char *)SyBlobData(&pNos->sBlob);
					sxu32 nCls = (sxu32)SyBlobLength(&pNos->sBlob);
					if( nCls < sizeof(zWrittenCls) ){
						SyMemcpy(zCls,zWrittenCls,nCls);
						nWrittenCls = nCls;
					}
					/* Handle self/static/parent keywords -- WRITTEN ones only
					 * (VmInstr::bDiscard): `$c::m()` over `$c = 'self'` looks the
					 * name up as a class, and php finds none. */
					if( !pInstr->bDiscard ){
						pClass = PH7_VmExtractClass(&(*pVm),zCls,nCls,FALSE,0);
					}else if( nCls == 4 && SyMemcmp(zCls,"self",4) == 0 ){
						/* In a trait method, self:: resolves to the USING class */
						pClass = PH7_VmPeekSelfClass(&(*pVm));
						bForwardingCall = 1;
						pForwardLsb = PH7_VmPeekTopClass(&(*pVm));
					}else if( nCls == 6 && SyMemcmp(zCls,"static",6) == 0 ){
						pClass = PH7_VmPeekTopClass(&(*pVm));
						bForwardingCall = 1;
						pForwardLsb = pClass;
					}else if( nCls == 6 && SyMemcmp(zCls,"parent",6) == 0 ){
						pClass = PH7_VmResolveParentClass(&(*pVm));
						bForwardingCall = 1;
						pForwardLsb = PH7_VmPeekTopClass(&(*pVm));
					}else{
						pClass = PH7_VmExtractClass(&(*pVm),zCls,nCls,FALSE,0);
					}
				}
			}
			if( pClass == 0 ){
				/* Undefined class: php throws a catchable Error */
				SyBlob sErrM;
				sxi32 rcErr;
				if( PH7_VmClassLookupRaised(&(*pVm),nMbBrc,pMbRes) ){
					/* ...unless an autoloader raised: land THAT instead of reporting the
					 * class missing on top of it. */
					sxi32 rcAutoM = pVm->nBoundaryRc;
					pVm->nBoundaryRc = 0;
					if( !pInstr->p3 ){
						VmPopOperand(&pTos,1);
					}
					PH7_MemObjRelease(pTos);
					MemObjSetType(pTos,MEMOBJ_NULL);
					pTos->nIdx = SXU32_HIGH;
					if( rcAutoM == PH7_ABORT ){
						VM_EXIT_ABORT;
					}
					rc = PH7_EXCEPTION;
					PH7_THROW_ROUTE_MIDEXPR(rc)
				}
				SyBlobInit(&sErrM,&pVm->sAllocator);
				{
					/* A WRITTEN keyword with no class behind it is php's scope refusal,
					 * and `self::class` (the bareword `class`) is its own sentence. */
					const char *zKwWhy = 0;
					char zKwBuf[96];
					if( pInstr->bDiscard ){
						/* A `parent::$x::get()` hook call says "use", as the
						 * class-name fetch does (it always runs inside a hook). */
						int bClassName = pInstr->bRefSrc == 2 || (pInstr->p3 == 0 && pInstr->iP1 != 2
							&& pInstr->iP2 != PH7_MEMBER_METHOD
							&& (pTos->iFlags & MEMOBJ_STRING)
							&& SyBlobLength(&pTos->sBlob) == sizeof("class")-1
							&& SyStrnicmp((const char *)SyBlobData(&pTos->sBlob),"class",
								sizeof("class")-1) == 0);
						/* (a constant expression's `self::class` is php's const-expr
						 * evaluation, which words it as zend_fetch_class does) */
						zKwWhy = PH7_VmScopeKeywordRefusal(&(*pVm),
							(const char *)SyBlobData(&pNos->sBlob),SyBlobLength(&pNos->sBlob),
							bClassName && pInstr->bRefSrc == 6 ? 2 : bClassName,zKwBuf,(int)sizeof(zKwBuf));
					}
					if( zKwWhy ){
						SyBlobAppend(&sErrM,zKwWhy,(sxu32)SyStrlen(zKwWhy));
					}else{
						SyBlobFormat(&sErrM,"Class \"%.*s\" not found",
							SyBlobLength(&pNos->sBlob),(const char *)SyBlobData(&pNos->sBlob));
					}
				}
				if( !pInstr->p3 ){
					VmPopOperand(&pTos,1);
				}
				PH7_MemObjRelease(pTos);
				pTos->nIdx = SXU32_HIGH;
				rcErr = VmThrowFromVm(&(*pVm),"Error",(const char *)SyBlobData(&sErrM),
					SyBlobLength(&sErrM));
				SyBlobRelease(&sErrM);
				if( rcErr == SXERR_ABORT ){ VM_EXIT_ABORT; }
				rc = rcErr;
				PH7_THROW_ROUTE_MIDEXPR(rc)
			}else{
				/* The static twin of the name rule at the top of this handler, and it
				 * runs HERE rather than up there because php resolves the CLASS first:
				 * `NoSuchClass::${$arr}` is the class refusal alone, with no coercion
				 * and no `Array to string conversion` behind it, while the same name on
				 * a class that exists warns and then reports `Access to undeclared
				 * static property C::$Array`. A `::` METHOD name is refused the same way
				 * an instance one is -- once the class is known. */
				if( !pInstr->p3 && pInstr->iP1 == 3 && (pTos->iFlags & MEMOBJ_STRING) == 0 ){
					/* `C::{$k}` (php 8.3): the name a dynamic class-constant fetch
					 * computed is used as it is, and only a string names one */
					SyBlob sErrK;
					const char *zType = PH7_MemObjTypeDump(pTos);
					sxi32 rcK;
					if( zType[0] == 'd' ){
						zType = "float";   /* php's word for a double */
					}
					SyBlobInit(&sErrK,&pVm->sAllocator);
					SyBlobFormat(&sErrK,"Cannot use value of type %s as class constant name",zType);
					VmPopOperand(&pTos,1);
					PH7_MemObjRelease(pTos);
					MemObjSetType(pTos,MEMOBJ_NULL);
					pTos->nIdx = SXU32_HIGH;
					if( pThis ){
						PH7_ClassInstanceUnref(pThis);
						pThis = 0;
					}
					rcK = VmThrowFromVm(&(*pVm),"TypeError",(const char *)SyBlobData(&sErrK),SyBlobLength(&sErrK));
					SyBlobRelease(&sErrK);
					if( rcK == SXERR_ABORT ){ VM_EXIT_ABORT; }
					rc = rcK;
					PH7_THROW_ROUTE_MIDEXPR(rc)
				}
				if( !pInstr->p3 && pInstr->iP1 == 3 && SyBlobLength(&pTos->sBlob) == sizeof("class")-1
				 && SyStrnicmp((const char *)SyBlobData(&pTos->sBlob),"class",sizeof("class")-1) == 0 ){
					/* a COMPUTED name `class` (`C::{strtolower('CLASS')}`) is php's
					 * class-name fetch: the class's own name, whatever case asked */
					VmPopOperand(&pTos,1);
					PH7_MemObjRelease(pTos);
					PH7_MemObjInitFromString(pVm,pTos,&pClass->sDisp);
					pTos->nIdx = SXU32_HIGH;
					if( pThis ){
						PH7_ClassInstanceUnref(pThis);
						pThis = 0;
					}
					VM_EXIT_BREAK;
				}
				if( !pInstr->p3 ){
					if( pInstr->iP2 == PH7_MEMBER_METHOD ){
						if( (pTos->iFlags & MEMOBJ_STRING) == 0 ){
							sxi32 rcMn;
							sxi32 nBrcIn = pVm->nBoundaryRc;
							VmInstr *pNameLoad = pInstr > pState->aInstr ? pInstr - 1 : 0;
							if( pNameLoad && pNameLoad->iOp == PH7_OP_LOAD && pNameLoad->p3
							 && pNameLoad->iP1 == 1 && pNameLoad->iP2 == 1
							 && (pTos->iFlags & MEMOBJ_NULL) ){
								/* `C::$m()`: php reads the name only once the class is
								 * known, so an undefined $m warns here, after a missing
								 * class has had its say (the load was quiet) */
								SyString sVar;
								SyStringInitFromBuf(&sVar,pNameLoad->p3,SyStrlen((const char *)pNameLoad->p3));
								if( PH7_VmExtractVarSlot(&(*pVm),&sVar,FALSE,pNameLoad->nSite,pState->aInstr) == 0 ){
									VmErrorFormat(&(*pVm),PH7_CTX_WARNING,PH7_VmUndefinedVarFmt(&(*pVm),&sVar),&sVar);
								}
							}
							VmPopOperand(&pTos,1);
							PH7_MemObjRelease(pTos);
							MemObjSetType(pTos,MEMOBJ_NULL);
							pTos->nIdx = SXU32_HIGH;
							if( pThis ){
								PH7_ClassInstanceUnref(pThis);
								pThis = 0;
							}
							if( pVm->nBoundaryRc != nBrcIn ){
								/* the warning's handler threw: that throw is parked, and
								 * it is the one php raises */
								VM_EXIT_BREAK;
							}
							rcMn = VmThrowFromVm(&(*pVm),"Error","Method name must be a string",
								sizeof("Method name must be a string")-1);
							if( rcMn == SXERR_ABORT ){ VM_EXIT_ABORT; }
							rc = rcMn;
							PH7_THROW_ROUTE_MIDEXPR(rc)
						}
					}else{
						sxi32 rcNm = PH7_MemObjToStringUV(pTos);
						if( rcNm != SXRET_OK ){
							VmPopOperand(&pTos,1);
							PH7_MemObjRelease(pTos);
							MemObjSetType(pTos,MEMOBJ_NULL);
							pTos->nIdx = SXU32_HIGH;
							if( pThis ){
								PH7_ClassInstanceUnref(pThis);
								pThis = 0;
							}
							if( rcNm == PH7_ABORT ){ VM_EXIT_ABORT; }
							rc = rcNm;
							PH7_THROW_ROUTE_MIDEXPR(rc)
						}
					}
					/* The coercion rewrote the slot the name was read from. */
					SyStringInitFromBuf(&sName,(const char *)SyBlobData(&pTos->sBlob),
						SyBlobLength(&pTos->sBlob));
				}
				if( pInstr->iP2 == PH7_MEMBER_METHOD ){
					/* Method call */
					ph7_class_method *pMeth = 0;
					/* A LITERAL `X::__construct()` (any case) is not a method lookup in php:
					 * the compiler drops the name and the call asks for the class's
					 * constructor itself. So no visibility screen and no __callStatic
					 * fallback -- a class without one is "Cannot call constructor", and the
					 * only refusal is a PRIVATE constructor called with a `$this` whose class
					 * is not the constructor's own. That compares the OBJECT's class, not the
					 * calling scope: `self::__construct()` in A's own method refuses on a
					 * subclass instance, and a protected one is never refused here. Anything
					 * else falls to the non-static rule below. A dynamic name is an ordinary
					 * lookup and keeps the ordinary messages; the compiler marks the literal
					 * (VmInstr::bRefSrc). A property hook's hidden method answers only the
					 * `parent::$x::get()` the compiler rewrote into it (bRefSrc 2); any other
					 * spelling of its name is undefined, or __callStatic's. */
					int bCtorLiteral = pInstr->bRefSrc == 1;
					if( sName.nByte > 0
					 && (pInstr->bRefSrc == 2 || !PH7_ClassMethodIsHook(sName.zString,sName.nByte)) ){
						/* An INTERFACE's methods are looked up too: they are all abstract,
						 * so the arm below reports php's "Cannot call abstract method
						 * I::m()" rather than claiming the name does not exist. */
						pMeth = PH7_ClassExtractMethod(pClass,sName.zString,sName.nByte);
					}
					if( bCtorLiteral ){
						ph7_class_instance *pRawThis = PH7_VmCallerThis(&(*pVm));
						int bCtorRefused = pMeth == 0 || ( pRawThis
							&& pMeth->iProtection == PH7_CLASS_PROT_PRIVATE
							&& pRawThis->pClass != PH7_VmMethodScopeName(&(*pVm),pClass,pMeth) );
						if( bCtorRefused ){
							SyBlob sErrM;
							sxi32 rcErr;
							SyBlobInit(&sErrM,&pVm->sAllocator);
							if( pMeth == 0 ){
								SyBlobAppend(&sErrM,"Cannot call constructor",sizeof("Cannot call constructor")-1);
							}else{
								SyBlobFormat(&sErrM,"Cannot call private %z::__construct()",&pClass->sDisp);
							}
							if( !pInstr->p3 ){
								VmPopOperand(&pTos,1);
							}
							PH7_MemObjRelease(pTos);
							pTos->nIdx = SXU32_HIGH;
							if( pThis ){
								PH7_ClassInstanceUnref(pThis);
								pThis = 0;
							}
							rcErr = VmThrowFromVm(&(*pVm),"Error",(const char *)SyBlobData(&sErrM),
								SyBlobLength(&sErrM));
							SyBlobRelease(&sErrM);
							if( rcErr == SXERR_ABORT ){ VM_EXIT_ABORT; }
							rc = rcErr;
							PH7_THROW_ROUTE_MIDEXPR(rc)
						}
					}
					/* A `parent::$x::get()`/`set()` whose parent declares no such hook
					 * reads or writes the property's store, as php's does: parked like
					 * a __call routing, with the store access as the body. */
					if( pMeth == 0 && pInstr->bRefSrc == 2 ){
						ph7_class_instance *pHookThis = PH7_VmCallerThisFor(&(*pVm),pClass);
						if( pHookThis ){
							VmMagicCall *pPend = VmMagicCallNew(&(*pVm),pHookThis,pClass,&sName);
							if( pPend == 0 ){
								VM_EXIT_ABORT;
							}
							pPend->bHookStore = 1;
							if( !pInstr->p3 ){
								VmPopOperand(&pTos,1);
							}
							PH7_MemObjRelease(pTos);
							if( pThis ){
								PH7_ClassInstanceUnref(pThis);
								pThis = 0;
							}
							pTos->x.pOther = pPend;
							pTos->iFlags = MEMOBJ_NULL|MEMOBJ_AUX_MAGICCALL;
							pTos->nIdx = SXU32_HIGH;
							VM_EXIT_BREAK;
						}
					}
					/* The constructor request never asks whether the constructor is
					 * abstract: php runs an abstract (or interface) one as its empty body. */
					if( pMeth == 0 || ((pMeth->iFlags & PH7_CLASS_ATTR_ABSTRACT) && !bCtorLiteral) ){
						if( pMeth ){
							SyBlob sErrM;
							sxi32 rcErr;
							SyBlobInit(&sErrM,&pVm->sAllocator);
							SyBlobFormat(&sErrM,"Cannot call abstract method %z::%z()",
								&pClass->sDisp,&sName);
							if( !pInstr->p3 ){
								VmPopOperand(&pTos,1);
							}
							PH7_MemObjRelease(pTos);
							pTos->nIdx = SXU32_HIGH;
							/* The `$obj::m()` form took a reference on the receiver at the
							 * top of this branch; every exit has to give it back, and only
							 * the fall-through at the end of the arm used to. */
							if( pThis ){
								PH7_ClassInstanceUnref(pThis);
								pThis = 0;
							}
							rcErr = VmThrowFromVm(&(*pVm),"Error",(const char *)SyBlobData(&sErrM),
								SyBlobLength(&sErrM));
							SyBlobRelease(&sErrM);
							if( rcErr == SXERR_ABORT ){ VM_EXIT_ABORT; }
							rc = rcErr;
							PH7_THROW_ROUTE_MIDEXPR(rc)
						}else{
							ph7_class_instance *pMagicThis = PH7_VmStaticFallbackThis(&(*pVm),pClass);
							ph7_class_method *pCallStaticMagic = pMagicThis
								? PH7_ClassExtractMethod(pMagicThis->pClass,"__call",sizeof("__call")-1)
								: PH7_ClassExtractMethod(pClass,"__callStatic",sizeof("__callStatic")-1);
							if( pCallStaticMagic && pMagicThis == 0
							 && (pCallStaticMagic->iFlags & PH7_CLASS_ATTR_ABSTRACT) ){
								/* an abstract (or interface) __callStatic has no body to
								 * run: php refuses the call, naming the method asked for */
								SyBlob sErrM;
								sxi32 rcErr;
								SyBlobInit(&sErrM,&pVm->sAllocator);
								SyBlobFormat(&sErrM,"Cannot call abstract method %z::%z()",
									&pClass->sDisp,&sName);
								if( !pInstr->p3 ){
									VmPopOperand(&pTos,1);
								}
								PH7_MemObjRelease(pTos);
								pTos->nIdx = SXU32_HIGH;
								if( pThis ){
									PH7_ClassInstanceUnref(pThis);
									pThis = 0;
								}
								rcErr = VmThrowFromVm(&(*pVm),"Error",(const char *)SyBlobData(&sErrM),
									SyBlobLength(&sErrM));
								SyBlobRelease(&sErrM);
								if( rcErr == SXERR_ABORT ){ VM_EXIT_ABORT; }
								rc = rcErr;
								PH7_THROW_ROUTE_MIDEXPR(rc)
							}
							if( pCallStaticMagic ){
								/* php: C::missing(...) dispatches __callStatic($name,$args)
								 * through the packing body (see the instance twin) — or
								 * __call($name,$args) on the calling frame's own $this when
								 * that receiver fits C (VmStaticCallMagicThis). */
								VmMagicCall *pPend = VmMagicCallNew(&(*pVm),pMagicThis,
									pMagicThis ? pMagicThis->pClass : pClass,&sName);
								if( pPend == 0 ){
									VM_EXIT_ABORT;
								}
								/* `parent::missing()` forwards the caller's called class
								 * into __callStatic, as the named-method twin below does. */
								if( pMagicThis == 0 && bForwardingCall ){
									pPend->pLsb = pForwardLsb;
								}
								if( !pInstr->p3 ){
									VmPopOperand(&pTos,1);
								}
								PH7_MemObjRelease(pTos);
								if( pThis ){
									PH7_ClassInstanceUnref(pThis);
									pThis = 0;
								}
								pTos->x.pOther = pPend;
								pTos->iFlags = MEMOBJ_NULL|MEMOBJ_AUX_MAGICCALL;
								pTos->nIdx = SXU32_HIGH;
								VM_EXIT_BREAK;
							}
							{
								/* php: the STATIC form reports the same "Call to undefined
								 * method C::m()" as the instance one. */
								SyBlob sErrM;
								sxi32 rcErr;
								SyBlobInit(&sErrM,&pVm->sAllocator);
								SyBlobFormat(&sErrM,"Call to undefined method %z::%z()",
									&pClass->sDisp,&sName);
								if( !pInstr->p3 ){
									VmPopOperand(&pTos,1);
								}
								PH7_MemObjRelease(pTos);
								pTos->nIdx = SXU32_HIGH;
								if( pThis ){
									PH7_ClassInstanceUnref(pThis);
									pThis = 0;
								}
								rcErr = VmThrowFromVm(&(*pVm),"Error",(const char *)SyBlobData(&sErrM),
									SyBlobLength(&sErrM));
								SyBlobRelease(&sErrM);
								if( rcErr == SXERR_ABORT ){ VM_EXIT_ABORT; }
								rc = rcErr;
								PH7_THROW_ROUTE_MIDEXPR(rc)
							}
						}
						/* Pop the method name from the stack */
						if( !pInstr->p3 ){
							VmPopOperand(&pTos,1);
						}
						PH7_MemObjRelease(pTos);
					}else{
						/* Inaccessible from this scope: php routes through the same fallback a
						 * MISSING name takes — __call on a compatible `$this`, else
						 * __callStatic — which is why `C::privateStatic()` runs a catch-all
						 * instead of the "Call to private method" Error OP_CALL would raise
						 * below. */
						ph7_class_method *pDeniedStatic = 0;
						ph7_class_instance *pDeniedThis = 0;
						int bDeniedStatic = 0;
						if( pMeth->iProtection != PH7_CLASS_PROT_PUBLIC && !bCtorLiteral ){
							/* The OWNING class decides, as in the instance twin above: a
							 * trait method's rules belong to the class that composed it. */
							ph7_class *pOwnerCls = PH7_VmMethodScopeName(&(*pVm),pClass,pMeth);
							if( !PH7_VmClassMemberAccess(&(*pVm),pOwnerCls,&sName,pMeth->iProtection,FALSE) ){
								pDeniedThis = PH7_VmStaticFallbackThis(&(*pVm),pClass);
								pDeniedStatic = pDeniedThis
									? PH7_ClassExtractMethod(pDeniedThis->pClass,"__call",
										sizeof("__call")-1)
									: PH7_ClassExtractMethod(pClass,"__callStatic",
										sizeof("__callStatic")-1);
								bDeniedStatic = pDeniedStatic == 0;
							}
						}
						if( bDeniedStatic ){
							/* No catch-all answers for it: php's visibility Error, raised at
							 * the resolution like the instance twin above. OP_CALL's own
							 * screen re-derives the method from the FUNCTION's name against
							 * its declaring class, which cannot see a trait adaptation's
							 * composed protection — `sHi as private sPriv` ran from global
							 * scope in silence. */
							SyBlob sErrM;
							sxi32 rcErr;
							ph7_class *pOwner = PH7_VmMethodScopeName(&(*pVm),pClass,pMeth);
							ph7_class *pScope = PH7_VmCallerScope(&(*pVm));
							const char *zVis = pMeth->iProtection == PH7_CLASS_PROT_PRIVATE
								? "private" : "protected";
							SyBlobInit(&sErrM,&pVm->sAllocator);
							if( pScope ){
								SyBlobFormat(&sErrM,"Call to %s method %z::%z() from scope %z",
									zVis,&pOwner->sDisp,&sName,&pScope->sDisp);
							}else{
								SyBlobFormat(&sErrM,"Call to %s method %z::%z() from global scope",
									zVis,&pOwner->sDisp,&sName);
							}
							if( !pInstr->p3 ){
								VmPopOperand(&pTos,1);
							}
							PH7_MemObjRelease(pTos);
							pTos->nIdx = SXU32_HIGH;
							if( pThis ){
								PH7_ClassInstanceUnref(pThis);
								pThis = 0;
							}
							rcErr = VmThrowFromVm(&(*pVm),"Error",(const char *)SyBlobData(&sErrM),
								SyBlobLength(&sErrM));
							SyBlobRelease(&sErrM);
							if( rcErr == SXERR_ABORT ){ VM_EXIT_ABORT; }
							rc = rcErr;
							PH7_THROW_ROUTE_MIDEXPR(rc)
						}
						if( pDeniedStatic ){
							/* The packing body takes no receiver slot: drop the method-name
							 * slot so the MARK lands on the receiver slot, exactly as the
							 * missing-method twin above does (leaving the class name in place
							 * would pack it as the first $args entry). */
							VmMagicCall *pPend = VmMagicCallNew(&(*pVm),pDeniedThis,
								pDeniedThis ? pDeniedThis->pClass : pClass,&sName);
							if( pPend == 0 ){
								VM_EXIT_ABORT;
							}
							if( pDeniedThis == 0 && bForwardingCall ){
								pPend->pLsb = pForwardLsb;
							}
							if( !pInstr->p3 ){
								VmPopOperand(&pTos,1);
							}
							PH7_MemObjRelease(pTos);
							if( pThis ){
								PH7_ClassInstanceUnref(pThis);
								pThis = 0;
							}
							pTos->x.pOther = pPend;
							pTos->iFlags = MEMOBJ_NULL|MEMOBJ_AUX_MAGICCALL;
							pTos->nIdx = SXU32_HIGH;
							VM_EXIT_BREAK;
						}
						/* php refuses a NON-STATIC method named through `::` unless the
						 * CALLING frame holds a `$this` the class accepts: that is what
						 * makes `self::`/`parent::`/`static::` and `C::m()` from inside a
						 * C method work, and every other spelling — from global scope,
						 * from a static method, from an unrelated class, and `$obj::m()`
						 * — an Error. PHL ran the body instead, with `$this` unset or
						 * (for the object form) bound to the object the `::` was written
						 * on, which php never uses: it takes the CALLER's. The message
						 * names the DECLARING class, so `D::m()` reports B::m(). */
						if( (pMeth->iFlags & PH7_CLASS_ATTR_STATIC) == 0 ){
							ph7_class_instance *pCallerThis = PH7_VmCallerThisFor(&(*pVm),pClass);
							if( pCallerThis == 0 ){
								SyBlob sErrM;
								sxi32 rcErr;
								ph7_class *pOwner = PH7_VmMethodScopeName(&(*pVm),pClass,pMeth);
								SyBlobInit(&sErrM,&pVm->sAllocator);
								SyBlobFormat(&sErrM,"Non-static method %z::%z() cannot be called statically",
									&pOwner->sDisp,&pMeth->sFunc.sName);
								if( !pInstr->p3 ){
									VmPopOperand(&pTos,1);
								}
								PH7_MemObjRelease(pTos);
								pTos->nIdx = SXU32_HIGH;
								if( pThis ){
									PH7_ClassInstanceUnref(pThis);
									pThis = 0;
								}
								rcErr = VmThrowFromVm(&(*pVm),"Error",(const char *)SyBlobData(&sErrM),
									SyBlobLength(&sErrM));
								SyBlobRelease(&sErrM);
								if( rcErr == SXERR_ABORT ){ VM_EXIT_ABORT; }
								rc = rcErr;
								PH7_THROW_ROUTE_MIDEXPR(rc)
							}
							/* The receiver is that `$this` — never the object the `::`
							 * was written on, and never nothing. Naming it here is also
							 * what makes the call work inside a CLOSURE declared in a
							 * method: php gives such a closure a `$this`, PHL carries it
							 * as a frame variable rather than on the frame itself, and
							 * OP_CALL reads only the frame, so `self::m()` in a closure
							 * used to run with no receiver at all. */
							PH7_MemObjRelease(pNos);
							pNos->x.pOther = pCallerThis;
							MemObjSetType(pNos,MEMOBJ_OBJ);
							pCallerThis->iRef++;
							pNos->nIdx = SXU32_HIGH;
						}
						/* Push method name on the stack, MARKED as already screened (see the
						 * instance twin: OP_CALL cannot re-derive a composed protection). */
						PH7_MemObjRelease(pTos);
						SyBlobAppend(&pTos->sBlob,SyStringData(&pMeth->sVmName),SyStringLength(&pMeth->sVmName));
						MemObjSetType(pTos,MEMOBJ_STRING);
						pTos->iFlags |= MEMOBJ_AUX_MEMBERCALL;
						/* ...with the class the method was FOUND in: a trait method is shared
						 * by pointer, and `parent::m()` reaching the base's composed copy
						 * must run as the base's (OP_CALL's pSelfClass), whatever the
						 * forwarded LSB class is */
						pTos->x.pOther = (void *)pClass;
					}
					pTos->nIdx = SXU32_HIGH;
					/* Forwarding call (self::/parent::/static::): overwrite the receiver
					 * slot (pNos, one below the method name) with the live LSB class name
					 * so OP_CALL pushes THAT onto aSelf — preserving `static::` inside the
					 * callee. Without this the literal keyword falls through to the
					 * callee's declaring class. Only when an LSB class is actually in
					 * scope (a static call from global scope has none). */
					if( bForwardingCall && pForwardLsb && (pNos->iFlags & MEMOBJ_STRING) ){
						SyBlobReset(&pNos->sBlob);
						SyBlobAppend(&pNos->sBlob,pForwardLsb->sName.zString,pForwardLsb->sName.nByte);
					}
				}else{
					/* Attribute access */
					ph7_class_attr *pAttr = 0;
					if( pInstr->iP2 == PH7_MEMBER_UNSET ){
						/* unset(C::$x): php refuses it, unconditionally and before any
						 * lookup -- an undeclared name, a private one and one reached
						 * through a subclass all read the same, and the class named is
						 * whatever the `::` resolved to (so `parent::$b` says Base and
						 * `Child::$b` says Child even when Base declares it). Only the
						 * class NAME is resolved first, so an unknown one still answers
						 * `Class "X" not found`.
						 *
						 * The refusal is php's CATCHABLE Error; PHL reported it uncaught
						 * and ABORTED, so `try { unset(C::$s); } catch (Throwable)` never
						 * ran its catch and everything after the try was dropped with exit
						 * status 0. Parked on the boundary rail like the other refusals in
						 * this arm, with the op completing as a NULL that carries no slot
						 * index -- the trailing generic unset() then has nothing to clear,
						 * which is what stops it silently NULLing (and de-typing) the
						 * shared static slot on the way out.
						 *
						 * The name is the DISPLAY name: an anonymous class's identity
						 * carries php's NUL-separated `class@anonymous\0file:line$hash`,
						 * and formatting that through a C string truncated the message at
						 * the NUL -- it lost `::$x` entirely. */
						SyBlob sErrUn;
						SyBlobInit(&sErrUn,&pVm->sAllocator);
						SyBlobFormat(&sErrUn,"Attempt to unset static property %z::$%z",
							&pClass->sDisp,&sName);
						VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"Error",
							sizeof("Error")-1,&sErrUn));
						if( !pInstr->p3 ){
							VmPopOperand(&pTos,1);
						}
						PH7_MemObjRelease(pTos);
						MemObjSetType(pTos,MEMOBJ_NULL);
						pTos->nIdx = SXU32_HIGH;
						if( pThis ){
							PH7_ClassInstanceUnref(pThis);
						}
						VM_EXIT_BREAK;
					}
					/* Check for special ::class pseudo-constant -- the BAREWORD form
					 * only (p3==0, iP1!=2, as bConstForm below). `C::$class` is an
					 * ordinary static property that happens to be named "class";
					 * matching it here answered the class name for every read. */
					if( pInstr->p3 == 0 && pInstr->iP1 != 2 &&
					    sName.nByte == sizeof("class")-1 &&
					    SyStrnicmp(sName.zString,"class",sizeof("class")-1) == 0 ){
						/* ::class returns the fully qualified class name */
						/* Pop the attribute name from the stack */
						if( !pInstr->p3 ){
							VmPopOperand(&pTos,1);
						}
						PH7_MemObjRelease(pTos);
						/* Load the class name */
						ph7_value_string(pTos,pClass->sName.zString,(int)pClass->sName.nByte);
						pTos->nIdx = SXU32_HIGH;
					}else{
						/* Extract the target attribute. php keeps constants and
						 * (static) properties in separate namespaces; the source
						 * form disambiguates (set by the `::` codegen, compile.c):
						 * a `$`-form is a STATIC PROPERTY (hAttr) — either a literal
						 * name folded into pInstr->p3 (`C::$s`) or a dynamic name on
						 * the stack marked iP1==2 (`C::$$x`, `C::${$e}`); a bareword
						 * (p3==0, iP1==1) is a CONSTANT or enum case (hConst). This
						 * is what lets `const C` and `public $C` coexist and resolve
						 * to the right member. */
						/* php gives a class CONSTANT no silent-lookup mode at all: there is
						 * no BP_VAR_IS fetch for one, so `empty(C::K)` and `C::K ?? $d` raise
						 * the same Error a plain read does -- undefined OR inaccessible --
						 * where the same two shapes over a static PROPERTY answer quietly.
						 * PHL silenced both, so a typo'd or private class constant read
						 * through `??` handed back the default. (isset() over one is a php
						 * COMPILE error, so it never reaches this.) */
						int bConstForm = (pInstr->p3 == 0 && pInstr->iP1 != 2);
						if( sName.nByte > 0 ){
							pAttr = bConstForm
								? PH7_ClassExtractConstant(pClass,sName.zString,sName.nByte)
								: VmClassAttrWithShadow(pClass,sName.zString,sName.nByte);
						}
						if( pAttr && bConstForm && (pClass->iFlags & PH7_CLASS_TRAIT) != 0
						 && !VmMemberCtxIsLookup(pInstr->iP2) ){
							/* A trait constant belongs to the classes that COMPOSE the trait
							 * and to no one else: php refuses `T::K` outright, from inside a
							 * trait method as readily as from outside. (PHP 8.2 introduced
							 * trait constants; this refusal came with them.) */
							SyBlob sErrTr;
							SyBlobInit(&sErrTr,&pVm->sAllocator);
							SyBlobFormat(&sErrTr,"Cannot access trait constant %z::%z directly",
								&pClass->sDisp,&pAttr->sName);
							VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"Error",
								sizeof("Error")-1,&sErrTr));
							pAttr = 0;
							bStaticHidden = 1;
						}
						if( pAttr && !bConstForm
						 && (pAttr->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT))
						     != PH7_CLASS_ATTR_STATIC ){
							/* php's `::$name` reads the class's PROPERTY table -- which holds
							 * the INSTANCE properties and the constants too -- and answers in
							 * a fixed order: visibility first, then static-ness. So a private
							 * instance property is `Cannot access private property H::$pi`,
							 * a public one and a CONSTANT named with the `$` form are
							 * `Access to undeclared static property H::$inst`, and neither
							 * ever yields a value: the static table simply has no such row.
							 * PHL matched only the constant case; an instance property
							 * reached through `::` printed PH7's own uncatchable "Access to a
							 * non-static class attribute ... PH7 is loading NULL" and CARRIED
							 * ON -- reading null, and letting `H::$inst = 'w'` report success
							 * for a write php refuses. Fold it into the not-found arm below,
							 * raising the visibility refusal first when that is what php
							 * answers. */
							if( !VmMemberCtxIsLookup(pInstr->iP2)
							 && !PH7_VmClassAttrAccess(&(*pVm),pClass,pAttr,FALSE) ){
								SyBlob sErrVis;
								SyBlobInit(&sErrVis,&pVm->sAllocator);
								SyBlobFormat(&sErrVis,"Cannot access %s property %z::$%z",
									pAttr->iProtection == PH7_CLASS_PROT_PRIVATE ? "private" : "protected",
									&pClass->sDisp,&pAttr->sName);
								VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"Error",
									sizeof("Error")-1,&sErrVis));
								bStaticHidden = 1;
							}
							pAttr = 0;
						}
						if( pAttr == 0 && !bStaticHidden ){
							/* No such member. php raises a catchable Error whose wording
							 * depends on the ACCESS form (the same p3/iP1 signal used above):
							 * a bareword `C::MISSING` (constant form) is "Undefined constant
							 * C::MISSING", a `$`-form `C::$missing` is "Access to undeclared
							 * static property C::$missing". Instance magic (__get) is never
							 * consulted for statics (band A #3b). isset()/empty() context
							 * stays silently false. Parked on the boundary rail; the op
							 * completes benignly with NULL and the fetch-point router lands
							 * the throw. */
							if( bConstForm || !VmMemberCtxIsLookup(pInstr->iP2) ){
								SyBlob sErrMsg;
								SyBlobInit(&sErrMsg,&pVm->sAllocator);
								if( bConstForm && pInstr->bRefSrc == 6 && pInstr->bDiscard /* written keyword */
								 && ((nWrittenCls == 4 && SyStrnicmp(zWrittenCls,"self",4) == 0)
								  || (nWrittenCls == 6 && SyStrnicmp(zWrittenCls,"parent",6) == 0)) ){
									/* php's constant-expression evaluator names the
									 * scope keyword it was given, not the class it
									 * stands for (ordinary code says the class). */
									SyBlobFormat(&sErrMsg,"Undefined constant %.*s::%z",
										(int)nWrittenCls,zWrittenCls,&sName);
								}else if( bConstForm ){
									SyBlobFormat(&sErrMsg,"Undefined constant %z::%z",
										&pClass->sDisp,&sName);
								}else{
									SyBlobFormat(&sErrMsg,"Access to undeclared static property %z::$%z",
										&pClass->sDisp,&sName);
								}
								VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"Error",sizeof("Error")-1,&sErrMsg));
							}
						}
						/* Pop the attribute name from the stack */
						if( !pInstr->p3 ){
							VmPopOperand(&pTos,1);
						}
						PH7_MemObjRelease(pTos);
						pTos->nIdx = SXU32_HIGH;
						if( pInstr->iP2 == PH7_MEMBER_REF_TARGET ){
							sxi32 rcStRefInd = SXRET_OK;
							/* `self::$s =& $x` / `C::$s =& $x`: stash the static property slot
							 * for the following member-marked OP_STORE_REF (class-level, shared
							 * across instances — matches php). Skip the read machinery below. */
							if( pAttr && (pAttr->iFlags & PH7_CLASS_ATTR_STATIC)
							 && (pAttr->iFlags & PH7_CLASS_ATTR_CONSTANT) == 0
							 && PH7_VmClassResolving(pClass) ){
								/* Binding a reference TO a static touches the table, so it
								 * materializes first, like every other static access. */
								sxi32 rcRt = PH7_VmMaterializeClassStatics(&(*pVm),pClass);
								if( rcRt != SXRET_OK ){
									pVm->pRefTargetStaticAttr = 0;
									pVm->pRefTargetAttr = 0;
									pVm->pRefTargetThis = 0;
									if( pThis ){
										PH7_ClassInstanceUnref(pThis);
									}
									if( rcRt == PH7_ABORT ){
										VM_EXIT_ABORT;
									}
									{
										sxi32 iRpR;
										if( VmRecordedResume(pVm,&iRpR,pState->pEntryFrame,aInstr) ){
											PH7_RESUME_DRAIN()
											pc = iRpR;
											VM_EXIT_BREAK;
										}
									}
									VM_EXIT_EXCEPTION;
								}
							}
							if( pAttr && (pAttr->iFlags & PH7_CLASS_ATTR_STATIC)
							 && PH7_VmClassAttrAccess(&(*pVm),pClass,pAttr,FALSE)
							 && (pAttr->iFlags & (PH7_CLASS_ATTR_PRIVATE_SET|PH7_CLASS_ATTR_PROTECTED_SET))
							 && (rcStRefInd = PH7_VmCheckIndirectModifyAttr(&(*pVm),pClass,pAttr)) != SXRET_OK ){
								/* (a static, too, becomes a reference only from a scope its
								 * set-visibility admits: the instance rule) */
								VmBoundaryPark(&(*pVm),rcStRefInd);
								pVm->pRefTargetStaticAttr = 0;
								pVm->pRefTargetAttr = 0;
								pVm->pRefTargetThis = 0;
							}else if( pAttr && (pAttr->iFlags & PH7_CLASS_ATTR_STATIC)
							 && PH7_VmClassAttrAccess(&(*pVm),pClass,pAttr,FALSE) ){
								pVm->pRefTargetStaticAttr = pAttr;
								pVm->pRefTargetAttr = 0;
								pVm->pRefTargetThis = 0;
								pTos->nIdx = pAttr->nIdx;
							}else{
								if( pAttr && (pAttr->iFlags & PH7_CLASS_ATTR_STATIC) ){
									/* Out of scope: the bind is refused as a read is
									 * (PHL dropped it silently). */
									SyBlob sErrVis;
									SyBlobInit(&sErrVis,&pVm->sAllocator);
									SyBlobFormat(&sErrVis,"Cannot access %s property %z::$%z",
										pAttr->iProtection == PH7_CLASS_PROT_PRIVATE ? "private" : "protected",
										&pClass->sDisp,&pAttr->sName);
									VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"Error",
										sizeof("Error")-1,&sErrVis));
								}
								pVm->pRefTargetStaticAttr = 0;
								pVm->pRefTargetAttr = 0;
								pVm->pRefTargetThis = 0;
							}
							if( pThis ){
								PH7_ClassInstanceUnref(pThis);
							}
							VM_EXIT_BREAK;
						}
						if( pAttr ){
							{
								ph7_value *pValue;
								/* php materializes the class's static table at the FIRST
								 * static-property access (any property, any context — read,
								 * write, even isset): a default whose evaluation was DEFERRED
								 * (it threw at the declaration) runs here, and a typed one that
								 * failed its check throws its catchable TypeError here. Class
								 * constants and static method calls do not trigger the
								 * materialization (php-exact). */
								if( (pAttr->iFlags & PH7_CLASS_ATTR_STATIC)
								 && (pAttr->iFlags & PH7_CLASS_ATTR_CONSTANT) == 0
								 && PH7_VmClassResolving(pClass) ){
									sxi32 rcD = PH7_VmMaterializeClassStatics(&(*pVm),pClass);
									if( rcD != SXRET_OK ){
										if( pThis ){
											PH7_ClassInstanceUnref(pThis);
										}
										if( rcD == PH7_ABORT ){
											VM_EXIT_ABORT;
										}
										{
											sxi32 iRpD;
											if( VmRecordedResume(pVm,&iRpD,pState->pEntryFrame,aInstr) ){
												PH7_RESUME_DRAIN()
												pc = iRpD;
												VM_EXIT_BREAK;
											}
										}
										VM_EXIT_EXCEPTION;
									}
								}
								/* Check if the access to the attribute is allowed */
								if( PH7_VmClassAttrAccess(&(*pVm),pClass,pAttr,FALSE) ){
									if( (pAttr->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT)) == PH7_CLASS_ATTR_STATIC
									 && (pAttr->iFlags & (PH7_CLASS_ATTR_PRIVATE_SET|PH7_CLASS_ATTR_PROTECTED_SET))
									 && (VmMemberFetchForWrite(pInstr) || VmMemberNextIsRmw(pInstr + 1))
									 && !(pInstr->iP2 == PH7_MEMBER_READ && pInstr->bRefSrc >= 4
									      && pAttr->nIdx != SXU32_HIGH
									      && (((ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pAttr->nIdx))->iFlags & MEMOBJ_OBJ)) ){
										/* php's write fetch of a static (`C::$p++`, `C::$p .= x`,
										 * `C::$a[] = v`, `$r = &C::$p`) is refused by its
										 * set-visibility as an INDIRECT modification, before
										 * anything is read; a plain store keeps its own sentence.
										 * An OBJECT it holds is a handle, and writing one of ITS
										 * properties (`C::$o->p = v`) modifies nothing here. */
										sxi32 rcInd = PH7_VmCheckIndirectModifyAttr(&(*pVm),pClass,pAttr);
										if( rcInd != SXRET_OK ){
											VmBoundaryPark(&(*pVm),rcInd);
											if( pThis ){
												PH7_ClassInstanceUnref(pThis);
											}
											VM_EXIT_BREAK;
										}
									}
									/* PHP 7.4+: uninitialized typed static read.
									 * Same LHS-of-store peek as the instance path. */
									if( (pAttr->iFlags & PH7_CLASS_ATTR_TYPED) != 0
									 && (pAttr->iFlags & PH7_CLASS_ATTR_CONSTANT) == 0 ){
										SyHashEntry *pS = SyHashGet(&pVm->hTypedSlot,
											(const void *)&pAttr->nIdx,sizeof(sxu32));
										if( pS ){
											VmClassAttr *pV = (VmClassAttr *)pS->pUserData;
											if( pV && (pV->iState & VM_CLASS_ATTR_UNINIT) ){
												VmInstr *pNext = pInstr + 1;
												int bIsLhs = 0;
												if( pNext->iOp == PH7_OP_STORE && pNext->iP2 ){
													bIsLhs = 1;
												}
												if( pInstr->iP2 == PH7_MEMBER_LIST_TARGET ){
													/* Destructuring target ([S::$s] = [...]):
													 * initialized by the OP_LOAD_LIST store. */
													bIsLhs = 1;
												}
												/* isset()/empty()/`??` ask whether the property
												 * HAS a value and read an uninitialized one as
												 * "not set" -- a silent miss, not the Error a
												 * plain read raises. The instance path has had
												 * this since typed properties landed; the STATIC
												 * one never did, so `isset(C::$n)` threw where php
												 * answers false. (`??=` is the NULLC_JMP branch
												 * below -- it is a write base, not a lookup.) */
												if( VmMemberCtxIsLookup(pInstr->iP2) ){
													bIsLhs = 1;
												}
												/* And a WRITE base is not a read: same
												 * auto-initialize rule as the instance path. A
												 * read-MODIFY-write (`C::$n++`, `.=`) is not one
												 * of these -- it reads the property first, so
												 * php's Error stands. */
												if( (pInstr + 1)->iOp == PH7_OP_NULLC_JMP ){
													bIsLhs = 1;
												}else if( VmMemberFetchIsRefSource(pInstr) ){
													/* A reference fetch has the instance path's own
													 * rule: NULL and bind when the type admits it,
													 * php's by-reference refusal when it does not. */
													sxi32 rcRs = VmRefUninitTypedProperty(&(*pVm),pClass,pV,
														(ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pAttr->nIdx));
													if( rcRs != SXRET_OK ){
														VmBoundaryPark(&(*pVm),rcRs);
														if( pThis ){
															PH7_ClassInstanceUnref(pThis);
														}
														VM_EXIT_BREAK;
													}
													bIsLhs = 1;
												}else if( VmMemberFetchForWrite(pInstr) ){
													sxi32 rcAI = VmAutoInitArrayProperty(&(*pVm),pV,
														(ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pAttr->nIdx));
													if( rcAI != SXRET_OK ){
														VmBoundaryPark(&(*pVm),rcAI);
														if( pThis ){
															PH7_ClassInstanceUnref(pThis);
														}
														VM_EXIT_BREAK;
													}
													bIsLhs = 1;
												}
												if( !bIsLhs ){
													sxi32 rcU = VmThrowUninitializedPropertyError(&(*pVm),pClass,pAttr);
													if( pThis ){
														PH7_ClassInstanceUnref(pThis);
													}
													if( rcU == PH7_ABORT ){
														VM_EXIT_ABORT;
													}
													{
														sxi32 iRp;
														if( VmRecordedResume(pVm,&iRp,pState->pEntryFrame,aInstr) ){
															PH7_RESUME_DRAIN()
															pc = iRp;
															VM_EXIT_BREAK;
														}
													}
													VM_EXIT_EXCEPTION;
												}
											}else if( pV && pInstr->iP2 == PH7_MEMBER_WRITE && VmMemberFetchForWrite(pInstr) ){
												/* null and false promote to an array as well (see the instance path) */
												sxi32 rcAI = VmAutoInitArrayRefused(&(*pVm),pV,
													(ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pAttr->nIdx));
												if( rcAI != SXRET_OK ){
													VmBoundaryPark(&(*pVm),rcAI);
													if( pThis ){
														PH7_ClassInstanceUnref(pThis);
													}
													VM_EXIT_BREAK;
												}
											}
										}
									}
									if( (pAttr->iFlags & PH7_CLASS_ATTR_CONSTANT)
									 && SySetUsed(&pAttr->aAttrs) > 0 ){
										/* php 8.4 #[\Deprecated] on a class constant:
										 * every access re-warns. */
										VmDeprecatedConstNotice(&(*pVm),pClass,pAttr);
									}
									/* php updates a BACKED enum's constants (and checks its
									 * backing values) at any of its constant fetches until
									 * one pass is clean: a failed check raises again. A pure
									 * enum has no table to build, so php evaluates only the
									 * constant fetched -- each case is made at its own first
									 * access, which is the order spl_object_id() and the
									 * sorts see. */
									int bEnumCheck = (pClass->iFlags & (PH7_CLASS_ENUM|PH7_CLASS_ENUM_VALID)) == PH7_CLASS_ENUM
										&& pClass->nEnumBacking != 0
										&& (pAttr->iFlags & PH7_CLASS_ATTR_CONSTANT)
										&& pVm->nConstEvalDepth == 0;
									if( pAttr->nIdx == SXU32_HIGH || bEnumCheck ){
										/* Unmaterialized slot, or an unchecked enum. Enum case: first access
										 * materializes ALL the singletons. Plain constant: its
										 * initializer hasn't run yet (mount-order-dependent
										 * cross-constant reference) — evaluate on demand. A
										 * raised TypeError/Error (backing mismatch, duplicate
										 * value, self-reference) parks on the boundary rail;
										 * the op completes benignly with NULL and the
										 * fetch-point router lands the throw. */
										sxi32 rcEnum;
										if( pAttr->iFlags & PH7_CLASS_ATTR_ENUMCASE ){
											/* php: a DIRECT static access of a backed enum
											 * evaluates every case (whole-class constant
											 * update) — a broken sibling case throws here too.
											 * A pure enum's, and a reference from inside
											 * another constant's initializer (nConstEvalDepth
											 * > 0), evaluates only the requested case. */
											if( pVm->nConstEvalDepth > 0 || pClass->nEnumBacking == 0 ){
												const char *zSaveRef = pVm->zConstRefCls;
												sxu32 nSaveRef = pVm->nConstRefCls;
												pVm->zConstRefCls = nWrittenCls ? zWrittenCls : 0;
												pVm->nConstRefCls = nWrittenCls;
												rcEnum = VmEnumMaterializeCase(&(*pVm),pClass,pAttr);
												pVm->zConstRefCls = zSaveRef;
												pVm->nConstRefCls = nSaveRef;
											}else{
												rcEnum = VmEnumMaterialize(&(*pVm),pClass);
											}
										}else{
											const char *zSaveRef = pVm->zConstRefCls;
											sxu32 nSaveRef = pVm->nConstRefCls;
											pVm->zConstRefCls = nWrittenCls ? zWrittenCls : 0;
											pVm->nConstRefCls = nWrittenCls;
											rcEnum = pAttr->nIdx == SXU32_HIGH
												? VmClassConstEvalOnDemand(&(*pVm),pClass,pAttr) : SXRET_OK;
											pVm->zConstRefCls = zSaveRef;
											pVm->nConstRefCls = nSaveRef;
											if( rcEnum == SXRET_OK && bEnumCheck ){
												rcEnum = VmEnumMaterialize(&(*pVm),pClass);
											}
										}
										if( rcEnum != SXRET_OK ){
											VmBoundaryPark(&(*pVm),rcEnum);
										}
									}
									/* Load the desired attribute */
									pValue = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pAttr->nIdx);
									if( pValue ){
										PH7_MemObjLoad(pValue,pTos);
										if( pAttr->iFlags & PH7_CLASS_ATTR_STATIC ){
											/* Load index number */
											pTos->nIdx = pAttr->nIdx;
											if( VmMemberFetchIsRefSource(pInstr)
											 && (pAttr->iFlags & (PH7_CLASS_ATTR_REFBOUND|PH7_CLASS_ATTR_REFSRCPIN)) == 0 ){
												/* The instance path's rule, for a class static:
												 * one counted pin so the other end's unpin cannot
												 * free the static's value. `$o->p =& C::$s;` then
												 * dropping $o read C::$s as NULL. */
												pAttr->iFlags |= PH7_CLASS_ATTR_REFSRCPIN;
												PH7_VmPinRefSource(&(*pVm),pAttr->nIdx);
											}
										}
									}
								}else if( bConstForm || !VmMemberCtxIsLookup(pInstr->iP2) ){
									/* Denied by visibility. php's Error is CATCHABLE here
									 * exactly as it is for an instance property, and PHL
									 * reported it uncaught and ABORTED the script -- so a
									 * `try { C::$protectedStatic; } catch` never ran its
									 * catch, and everything after the try was dropped with
									 * exit status 0. Parked on the boundary rail like the
									 * instance twin; the op completes with the NULL already
									 * in the slot and the fetch-point router lands the throw.
									 * A lookup (isset/empty/`??`) stays silent and false, as
									 * php's is. The name is built with the ATTRIBUTE's own
									 * spelling, which is the declaration's. */
									SyBlob sErrVis;
									const char *zVis = pAttr->iProtection == PH7_CLASS_PROT_PRIVATE
										? "private" : "protected";
									SyBlobInit(&sErrVis,&pVm->sAllocator);
									if( pAttr->iFlags & PH7_CLASS_ATTR_CONSTANT ){
										SyBlobFormat(&sErrVis,"Cannot access %s constant %z::%z",
											zVis,&pClass->sDisp,&pAttr->sName);
									}else{
										SyBlobFormat(&sErrVis,"Cannot access %s property %z::$%z",
											zVis,&pClass->sDisp,&pAttr->sName);
									}
									VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"Error",
										sizeof("Error")-1,&sErrVis));
								}
							}
						}
					}
				}
				if( pThis ){
					/* Safely unreference the object */
					PH7_ClassInstanceUnref(pThis);
				}
			}
		}else{
			/* `$v::X` where $v holds neither an object nor a class NAME. php's
			 * catchable Error, which STOPS the statement; PH7 raised its own
			 * uncatchable wording and carried on with NULL, so a `$obj::$s = 1`
			 * through a null base went on to fail again in OP_STORE. */
			sxi32 rcCn;
			if( !pInstr->p3 ){
				VmPopOperand(&pTos,1);
			}
			PH7_MemObjRelease(pTos);
			MemObjSetType(pTos,MEMOBJ_NULL);
			pTos->nIdx = SXU32_HIGH;
			rcCn = VmThrowFromVm(&(*pVm),"Error","Class name must be a valid object or a string",
				sizeof("Class name must be a valid object or a string")-1);
			if( rcCn == SXERR_ABORT ){ VM_EXIT_ABORT; }
			rc = rcCn;
			PH7_THROW_ROUTE_MIDEXPR(rc)
		}
	}
	VM_EXIT_BREAK;
	VM_EXIT_BREAK;
}

/*
 * OP_CLONE: body moved verbatim from the OP_CLONE arm of
 * VmByteCodeExecBody; arm-terminal breaks became VM_EXIT_BREAK.
 */
PH7_PRIVATE VmOpRc VmExecOpClone(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr)
{
	ph7_value *pTos = pState->pTos;
	ph7_value *pStack = pState->pStack;
	VmInstr *aInstr = pState->aInstr;
	sxi32 pc = pState->pc;
	sxi32 rc;
	SXUNUSED(pInstr); SXUNUSED(pStack); SXUNUSED(aInstr); SXUNUSED(rc);
	ph7_class_instance *pSrc,*pClone;
#ifdef UNTRUST
	if( pTos < pStack ){
		VM_EXIT_ABORT;
	}
#endif
	/* Make sure we are dealing with a class instance. PHP 8 throws a catchable
	 * TypeError for a non-object operand — for both `clone $x` and clone($x). */
	if( (pTos->iFlags & MEMOBJ_OBJ) == 0 ){
		SyBlob sMsg;
		char zGiven[64];
		SyBlobInit(&sMsg,&pVm->sAllocator);
		/* php names the VALUE for a bool ("true given", not "bool given"), which is
		 * what every other argument diagnostic here already says — the shared helper. */
		SyBlobFormat(&sMsg,"clone(): Argument #1 ($object) must be of type object, %s given",
			VmValueGivenName(pTos,zGiven,sizeof(zGiven)));
		rc = VmThrowBuiltinError(pVm,"TypeError",sizeof("TypeError")-1,&sMsg);
		PH7_MemObjRelease(pTos);
		pTos->nIdx = SXU32_HIGH;
		if( rc == PH7_ABORT ){
			VM_EXIT_ABORT;
		}
		{
			sxi32 iRp;
			if( VmRecordedResume(pVm,&iRp,pState->pEntryFrame,aInstr) ){
				pc = iRp;
				VM_EXIT_BREAK;
			}
		}
		VM_EXIT_EXCEPTION;
	}
	/* Point to the source */
	pSrc = (ph7_class_instance *)pTos->x.pOther;
	/* Enum cases are not cloneable — php's catchable Error (the singleton
	 * identity would break) — and neither is a class whose instances own a
	 * C-side resource a slot-by-slot copy would double-free (PH7_CLASS_NOCLONE),
	 * nor a Generator or a Fiber (their suspended C state is not copyable). php
	 * words all of them the same way and throws the same catchable Error; the
	 * Generator/Fiber pair used to take an older warn-only path here, so
	 * `clone $gen` PRINTED an uncatchable diagnostic and then carried on with the
	 * ORIGINAL object standing in for the copy — the one shape of `clone` that
	 * answered a value php never lets the program reach. */
	if( (pSrc->pClass->iFlags & PH7_CLASS_ENUM) || PH7_ClassIsUncloneable(pSrc->pClass)
		|| pSrc->pClass == pVm->pGeneratorClass || pSrc->pClass == pVm->pFiberClass
		|| PH7_ClassCloneRefusal(pSrc,0) ){
		/* (and one instance its class refuses: a finalized HashContext) */
		const char *zExc = "Error";
		const char *zWhy = PH7_ClassCloneRefusal(pSrc,&zExc);
		SyBlob sMsg;
		SyBlobInit(&sMsg,&pVm->sAllocator);
		if( zWhy ){
			SyBlobAppend(&sMsg,zWhy,SyStrlen(zWhy));
		}else{
			zExc = "Error";
			SyBlobFormat(&sMsg,"Trying to clone an uncloneable object of class %z",
				&pSrc->pClass->sDisp);
		}
		rc = VmThrowBuiltinError(pVm,zExc,SyStrlen(zExc),&sMsg);
		PH7_MemObjRelease(pTos);
		pTos->nIdx = SXU32_HIGH;
		if( rc == PH7_ABORT ){
			VM_EXIT_ABORT;
		}
		{
			sxi32 iRp;
			if( VmRecordedResume(pVm,&iRp,pState->pEntryFrame,aInstr) ){
				pc = iRp;
				VM_EXIT_BREAK;
			}
		}
		VM_EXIT_EXCEPTION;
	}
	if( pSrc->iFlags & VM_INSTANCE_LAZY_GHOST ){
		/* php clones what the ghost becomes: it is initialized first */
		rc = PH7_ClassInstanceLazyTouch(&(*pVm),0,pSrc);
		if( rc == PH7_ABORT ){
			VM_EXIT_ABORT;
		}
		if( rc == PH7_EXCEPTION ){
			PH7_MemObjRelease(pTos);
			pTos->nIdx = SXU32_HIGH;
			{
				sxi32 iRp;
				if( VmRecordedResume(pVm,&iRp,pState->pEntryFrame,aInstr) ){
					pc = iRp;
					VM_EXIT_BREAK;
				}
			}
			VM_EXIT_EXCEPTION;
		}
	}
	/* Perform the clone operation */
	if( (pSrc->iFlags & (VM_INSTANCE_LAZY_PROXY|VM_INSTANCE_LAZY_GHOST)) == VM_INSTANCE_LAZY_PROXY ){
		pClone = PH7_ClassInstanceLazyCloneProxy(&(*pVm),pSrc);
	}else{
		pClone = PH7_CloneClassInstance(pSrc);
	}
	PH7_MemObjRelease(pTos);
	if( pClone == 0 ){
		PH7_VmThrowError(&(*pVm),0,PH7_CTX_ERR,
			"Clone: cannot make an object clone due to a memory failure,PH7 is loading NULL");
	}else{
		/* Load the cloned object */
		pTos->x.pOther = pClone;
		MemObjSetType(pTos,MEMOBJ_OBJ);
	}
	VM_EXIT_BREAK;
	VM_EXIT_BREAK;
}
