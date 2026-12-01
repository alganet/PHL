/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
/*
 * Section:
 *    Iteration opcode handlers extracted from vm.c's dispatch loop. Each
 *    handler runs one opcode arm against the caller's VmExecState: the loop
 *    syncs pTos/pc in, calls the handler, reloads them and routes the
 *    returned VmOpRc onto its labels (same idiom as VmCallFinish).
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
 * OP_FOREACH_FREE: the foreach statement p3 ends here, so this activation's walk
 * of it ends too -- and with it every walk the activation began INSIDE that loop
 * and left unfinished (`break 2` out of an inner foreach), which are the steps
 * pushed after it, newest first. A walk that ran dry has already ended, and a
 * subject that was never iterable began none, so then there is nothing to find.
 *
 * Ending a walk drops its hold on the subject, which can be the last one: a
 * generator left suspended runs its `finally`, an object runs __destruct(), and
 * either may throw -- parked by the boundary rail and routed here, as unset()
 * routes one.
 */
PH7_PRIVATE VmOpRc VmExecOpForeachFree(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr)
{
	ph7_value *pTos = pState->pTos;
	ph7_value *pStack = pState->pStack;
	VmInstr *aInstr = pState->aInstr;
	sxi32 pc = pState->pc;
	sxi32 rc;
	ph7_foreach_info *pInfo = (ph7_foreach_info *)pInstr->p3;
	VmFrame *pFrame = VmSkipExceptionFrames(pVm->pFrame);
	ph7_foreach_step *pStep;
	SXUNUSED(pStack); SXUNUSED(aInstr); SXUNUSED(rc);
	if( pFrame == 0 || pInfo == 0 ){
		VM_EXIT_BREAK;
	}
	for( pStep = pFrame->pForeachSteps ; pStep ; pStep = pStep->pNextFrameStep ){
		if( pStep->pInfo == pInfo ){
			break;
		}
	}
	if( pStep == 0 ){
		VM_EXIT_BREAK;
	}
	for(;;){
		ph7_foreach_step *pHead = pFrame->pForeachSteps;
		int bLast;
		if( pHead == 0 ){
			break;
		}
		bLast = (pHead == pStep);
		/* Detach before releasing, as VmReleaseFrameForeachSteps does: the
		 * release can re-enter the VM. */
		pFrame->pForeachSteps = pHead->pNextFrameStep;
		pHead->pNextFrameStep = 0;
		if( pHead->pInfo ){
			VmForeachStepRelease(&(*pVm),pHead->pInfo,pHead);
		}else{
			SyMemBackendPoolFree(&pVm->sAllocator,pHead);
		}
		if( bLast ){
			break;
		}
	}
	if( pVm->nBoundaryRc != 0 ){
		rc = pVm->nBoundaryRc;
		pVm->nBoundaryRc = 0;
		if( rc == PH7_ABORT ){
			VM_EXIT_ABORT;
		}
		PH7_THROW_ROUTE_MIDEXPR(rc)
	}
	VM_EXIT_BREAK;
}
/*
 * OP_FOREACH_STEP: advance one foreach iteration (hashmap cursor, Iterator
 * protocol, or object-attribute walk). Body moved verbatim from the
 * OP_FOREACH_STEP arm of VmByteCodeExecBody; arm-terminal breaks became
 * VM_EXIT_BREAK.
 */
PH7_PRIVATE VmOpRc VmExecOpForeachStep(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr)
{
	ph7_value *pTos = pState->pTos;
	ph7_value *pStack = pState->pStack;
	VmInstr *aInstr = pState->aInstr;
	sxi32 pc = pState->pc;
	sxi32 rc;
	ph7_foreach_info *pInfo = (ph7_foreach_info *)pInstr->p3;
	ph7_foreach_step **apStep,*pStep;
	ph7_value *pValue;
	VmFrame *pFrameLocal;
	sxu32 nStep;
	pFrameLocal = pVm->pFrame;
	pFrameLocal = VmSkipExceptionFrames(pFrameLocal);
	/* Select THIS activation's step. aStep is per-STATEMENT and shared by every
	 * activation, so peeking the last entry resumes onto a sibling's cursor when
	 * two instances of one generator/fiber are suspended in the same textual
	 * foreach. Scan from the top (most-recent push) for the step whose owning
	 * frame matches the running activation; top-down makes the current push win
	 * over any leaked older step that happens to share a recycled frame address. */
	apStep = (ph7_foreach_step **)SySetBasePtr(&pInfo->aStep);
	nStep = SySetUsed(&pInfo->aStep);
	if( nStep < 1 ){
		/* Defensive: OP_FOREACH_INIT always pushes this activation's step before
		 * STEP runs (and jumps past the loop when the push fails), so an empty
		 * set is unreachable — guard the apStep[-1] read anyway. Jump out. */
		pc = pInstr->iP2 - 1;
		VM_EXIT_BREAK;
	}
	pStep = apStep[nStep - 1];
	while( nStep > 0 ){
		if( apStep[nStep - 1]->pFrame == pFrameLocal ){
			pStep = apStep[nStep - 1];
			break;
		}
		nStep--;
	}
StepHashmap:
	if( pStep->iFlags & PH7_4EACH_STEP_HASHMAP ){
		ph7_hashmap_node *pNode;
		sxu32 nSlot = 0;
		sxi64 iKey = 0;
		if( pStep->iFlags & PH7_4EACH_STEP_VARSRC ){
			ph7_value *pSrc = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pStep->nSrcSlot);
			if( pSrc && ((pSrc->iFlags & MEMOBJ_HASHMAP) == 0
			 || (ph7_hashmap *)pSrc->x.pOther != pStep->xIter.pMap) ){
				/* Something changed. Believe the slot only while the variable's name
				 * still names it: an unset() of the name, or a `$a = &$other`, leaves
				 * php's walk on the reference it took at the start -- the array it had. */
				ph7_value *pVar = VmExtractMemObj(&(*pVm),&pInfo->sSrc,FALSE,FALSE);
				if( pVar == 0 || pVar != pSrc ){
					pStep->iFlags &= ~PH7_4EACH_STEP_VARSRC;
					pSrc = 0;
				}
			}
			if( pSrc && (pSrc->iFlags & MEMOBJ_HASHMAP) ){
				if( (ph7_hashmap *)pSrc->x.pOther != pStep->xIter.pMap ){
					/* The variable was given another array: php's iterator moves onto
					 * it (separated, as the by-reference walk separates its array at
					 * the start), at that array's INTERNAL pointer. */
					ph7_hashmap *pOld = pStep->xIter.pMap,*pNew;
					PH7_HashmapUnregisterForeachStep(pOld,pStep);
					PH7_HashmapCowSeparate(&(*pVm),pSrc);
					pNew = (ph7_hashmap *)pSrc->x.pOther;
					pNew->iRef++;
					pStep->xIter.pMap = pNew;
					PH7_HashmapRegisterForeachStep(pNew,pStep);
					pStep->pCursor = pNew->bCurOff ? 0 : PH7_HashmapCur(pNew);
					PH7_HashmapUnref(pOld);
				}
			}else if( pSrc && (pSrc->iFlags & MEMOBJ_OBJ) && pSrc->x.pOther != 0 ){
				/* An object: the walk moves onto its PROPERTIES from the first, a lazy
				 * ghost initialized as the start of a walk does, and goes on as the
				 * object step it now is (the object step's reverse move) */
				ph7_hashmap *pOld = pStep->xIter.pMap;
				ph7_class_instance *pObj = (ph7_class_instance *)pSrc->x.pOther;
				PH7_HashmapUnregisterForeachStep(pOld,pStep);
				pObj->iRef++;
				pStep->iFlags = (pStep->iFlags & ~PH7_4EACH_STEP_HASHMAP) | PH7_4EACH_STEP_OBJECT;
				pStep->xIter.pThis = pObj;
				pStep->pCursor = 0;
				PH7_HashmapUnref(pOld);
				if( pObj->iFlags & VM_INSTANCE_LAZY_GHOST ){
					rc = PH7_ClassInstanceLazyTouch(&(*pVm),0,pObj);
					if( rc == PH7_ABORT || rc == PH7_EXCEPTION ){
						VmForeachStepUnlink(pInfo,pStep);
						SyMemBackendPoolFree(&pVm->sAllocator,pStep);
						PH7_ClassInstanceUnref(pObj);
						PH7_DISPATCH_ITER_RC(rc,0)
					}
				}
				if( PH7_ClassInstanceLazyTarget(&(*pVm),pObj) != pObj ){
					/* a lazy proxy's properties are its real instance's */
					ph7_class_instance *pReal = PH7_ClassInstanceLazyTarget(&(*pVm),pObj);
					pReal->iRef++;
					PH7_ClassInstanceUnref(pObj);
					pObj = pReal;
					pStep->xIter.pThis = pObj;
				}
				PH7_ClassInstanceIterOpen(pObj,&pStep->sAttrIter);
				goto StepHashmap;
			}else if( pSrc && (pSrc->iFlags & MEMOBJ_OBJ) == 0 ){
				/* No longer an array or an object: php warns and leaves the loop */
				VmErrorFormat(&(*pVm),PH7_CTX_WARNING,
					"foreach() argument must be of type array|object, %s given",
					VmArithValueName(pSrc));
				pc = pInstr->iP2 - 1;
				VmForeachHashmapStepRelease(&(*pVm),pInfo,pStep,TRUE);
				VM_EXIT_BREAK;
			}
		}
		/* Extract the current element via this loop's PRIVATE cursor (php:
		 * nested foreach over the same array are independent iterations) */
		if( !PH7_HashmapStepNext(pStep,&nSlot,&pNode,&iKey) ){
			/* No more entry to process */
			pc = pInstr->iP2 - 1; /* Jump to this destination */
			/* php does NOT break the binding: the value variable stays a reference to the
			 * LAST element after the loop — that is what makes a second `foreach ($a as $v)`
			 * write through it (the famous gotcha), and what the `unset($v)` idiom exists to
			 * undo. Deleting the name here left $v undefined instead. */
			/* Cleanup the mess left behind */
			VmForeachHashmapStepRelease(&(*pVm),pInfo,pStep,TRUE);
		}else{
			/* (the step has moved past the element already, as php's iterator has
			 * when the body runs) */
			/* Bind the VALUE before the KEY: on the first iteration this is where
			 * both locals are created in the frame table, and php's symbol table
			 * lists the value ahead of the key (get_defined_vars() order). Only the
			 * creation ORDER matters here; the stored values are independent. */
			if( pStep->iFlags & PH7_4EACH_STEP_REF ){
				/* Pass by reference — a REGISTERED binding (PH7_VmBindVarSlot), so the element
				 * counts the loop variable as a holder for as long as it is bound, exactly as
				 * php's reference does. */
				PH7_VmBindVarSlot(&(*pVm),pFrameLocal,SyStringData(&pInfo->sValue),
					SyStringLength(&pInfo->sValue),nSlot);
			}else{
				/* Make a copy of the entry value */
				pValue = VmExtractMemObj(&(*pVm),&pInfo->sValue,FALSE,TRUE);
				if( pValue ){
					PH7_HashmapExtractSlotValue(pStep->xIter.pMap,nSlot,pValue,TRUE);
				}
			}
			if( (pStep->iFlags & PH7_4EACH_STEP_KEY) && SyStringLength(&pInfo->sKey) > 0 ){
				ph7_value *pKey = VmExtractMemObj(&(*pVm),&pInfo->sKey,FALSE,TRUE);
				if( pKey ){
					PH7_HashmapStepKey(pNode,iKey,pKey);
				}
			}
		}
	}else if( pStep->iFlags & PH7_4EACH_STEP_ITERATOR ){
		/* Iterator-based iteration.
		 * Sequence: on first call just check valid/current/key.
		 * On subsequent calls, advance with next() first, then check.
		 */
		ph7_class_instance *pThis = pStep->xIter.pThis;
		ph7_class_method *pMethod;
		ph7_value sResult;
		int isValid = 0;
		/* Call next() to advance — but skip on the first iteration */
		if( pStep->iFlags & PH7_4EACH_STEP_FIRST ){
			pStep->iFlags &= ~PH7_4EACH_STEP_FIRST;
		}else{
			pMethod = PH7_ClassExtractMethod(pThis->pClass,"next",sizeof("next")-1);
			if( pMethod ){
				rc = PH7_VmCallIteratorMethod(&(*pVm),pThis,pMethod,0);
				if( VmIterCallThrew(rc) ){
					/* next() threw (generator body / userland Iterator): tear the
					 * step down like exhaustion does, then route the exception —
					 * the loop must not silently end with execution continuing. */
					VmForeachStepAbandon(pVm,pInfo,pStep,pThis);
					PH7_DISPATCH_ITER_RC(rc,0)
				}
			}
		}
		/* Call valid() */
		PH7_MemObjInit(pVm,&sResult);
		pMethod = PH7_ClassExtractMethod(pThis->pClass,"valid",sizeof("valid")-1);
		if( pMethod ){
			rc = PH7_VmCallIteratorMethod(&(*pVm),pThis,pMethod,&sResult);
			if( VmIterCallThrew(rc) ){
				/* valid() threw: same teardown-and-route as next() above. */
				PH7_MemObjRelease(&sResult);
				VmForeachStepAbandon(pVm,pInfo,pStep,pThis);
				PH7_DISPATCH_ITER_RC(rc,0)
			}
			PH7_MemObjToBool(&sResult);
			isValid = (sResult.x.iVal != 0);
		}
		PH7_MemObjRelease(&sResult);
		if( !isValid ){
			/* Iterator exhausted */
			pc = pInstr->iP2 - 1;
			/* Release the aggregate owner if this was an IteratorAggregate foreach */
			VmForeachStepAbandon(pVm,pInfo,pStep,pThis);
		}else{
			sxu32 nBindSlot = SXU32_HIGH;
			if( (pStep->iFlags & PH7_4EACH_STEP_REF) && pStep->pBindVia ){
				/* The container's OWN element under the current key, bound as the
				 * array step binds one: the walk is native through and through, so
				 * asking key() ahead of current() is invisible. */
				ph7_value sBindKey;
				PH7_MemObjInit(pVm,&sBindKey);
				pMethod = PH7_ClassExtractMethod(pThis->pClass,"key",sizeof("key")-1);
				if( pMethod && !VmIterCallThrew(PH7_VmCallIteratorMethod(&(*pVm),pThis,pMethod,&sBindKey)) ){
					nBindSlot = PH7_SplDimElemSlot(&(*pVm),pStep->pBindVia,&sBindKey,FALSE);
				}
				PH7_MemObjRelease(&sBindKey);
			}
			if( nBindSlot != SXU32_HIGH ){
				PH7_VmBindVarSlot(&(*pVm),pFrameLocal,SyStringData(&pInfo->sValue),
					SyStringLength(&pInfo->sValue),nBindSlot);
			}else{
				/* Call current() to get value */
				PH7_MemObjInit(pVm,&sResult);
				pMethod = PH7_ClassExtractMethod(pThis->pClass,"current",sizeof("current")-1);
				if( pMethod ){
					rc = PH7_VmCallIteratorMethod(&(*pVm),pThis,pMethod,&sResult);
					if( VmIterCallThrew(rc) ){
						/* current() threw: same teardown-and-route as next() above. */
						PH7_MemObjRelease(&sResult);
						VmForeachStepAbandon(pVm,pInfo,pStep,pThis);
						PH7_DISPATCH_ITER_RC(rc,0)
					}
				}
				if( (pStep->iFlags & PH7_4EACH_STEP_REF) && PH7_VmGeneratorYieldsByRef(&(*pVm),pThis) > 0 ){
					/* A `function &` generator: current() has run it to its yield, and the
					 * variable it yielded is what the loop variable becomes. */
					nBindSlot = PH7_VmGeneratorYieldSlot(&(*pVm),pThis);
				}
				if( nBindSlot != SXU32_HIGH ){
					PH7_VmBindVarSlot(&(*pVm),pFrameLocal,SyStringData(&pInfo->sValue),
						SyStringLength(&pInfo->sValue),nBindSlot);
				}else{
					pValue = VmExtractMemObj(&(*pVm),&pInfo->sValue,FALSE,TRUE);
					if( pValue ){
						PH7_MemObjStore(&sResult,pValue);
					}
				}
				PH7_MemObjRelease(&sResult);
			}
			/* Call key() if needed */
			if( (pStep->iFlags & PH7_4EACH_STEP_KEY) && SyStringLength(&pInfo->sKey) > 0 ){
				ph7_value sKey;
				PH7_MemObjInit(pVm,&sKey);
				pMethod = PH7_ClassExtractMethod(pThis->pClass,"key",sizeof("key")-1);
				if( pMethod ){
					rc = PH7_VmCallIteratorMethod(&(*pVm),pThis,pMethod,&sKey);
					if( VmIterCallThrew(rc) ){
						/* key() threw: same teardown-and-route as next() above. */
						PH7_MemObjRelease(&sKey);
						VmForeachStepAbandon(pVm,pInfo,pStep,pThis);
						PH7_DISPATCH_ITER_RC(rc,0)
					}
				}
				pValue = VmExtractMemObj(&(*pVm),&pInfo->sKey,FALSE,TRUE);
				if( pValue ){
					PH7_MemObjStore(&sKey,pValue);
				}
				PH7_MemObjRelease(&sKey);
			}
		}
	}else{
		ph7_class_instance *pThis = pStep->xIter.pThis;
		VmClassAttr *pVmAttr = 0; /* Stupid cc -06 warning */
		SyHashEntry *pEntry;
		if( pStep->iFlags & PH7_4EACH_STEP_VARSRC ){
			ph7_value *pSrc = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pStep->nSrcSlot);
			if( pSrc && (pSrc->iFlags & MEMOBJ_OBJ)
			 && PH7_ClassInstanceLazyTarget(&(*pVm),(ph7_class_instance *)pSrc->x.pOther) == pThis ){
				/* the variable still holds the object being walked (or the lazy proxy
				 * whose real instance it is) */
				pSrc = 0;
			}else if( pSrc ){
				/* As the hashmap step: believe the slot only while the name names it */
				ph7_value *pVar = VmExtractMemObj(&(*pVm),&pInfo->sSrc,FALSE,FALSE);
				if( pVar == 0 || pVar != pSrc ){
					pStep->iFlags &= ~PH7_4EACH_STEP_VARSRC;
					pSrc = 0;
				}
			}
			if( pSrc && (pSrc->iFlags & MEMOBJ_OBJ) ){
				/* The variable was given another object: its PROPERTIES are walked from
				 * the first (an Iterator's too -- this is no longer the walk that asked
				 * it), a lazy ghost initialized first as the start of a walk does. */
				ph7_class_instance *pNewObj = (ph7_class_instance *)pSrc->x.pOther;
				if( pNewObj == 0 ){
					pStep->iFlags &= ~PH7_4EACH_STEP_VARSRC;
				}else{
					PH7_ClassInstanceIterClose(pThis,&pStep->sAttrIter);
					pNewObj->iRef++;
					PH7_ClassInstanceUnref(pThis);
					pThis = pNewObj;
					pStep->xIter.pThis = pThis;
					if( pThis->iFlags & VM_INSTANCE_LAZY_GHOST ){
						rc = PH7_ClassInstanceLazyTouch(&(*pVm),0,pThis);
						if( rc == PH7_ABORT || rc == PH7_EXCEPTION ){
							VmForeachStepUnlink(pInfo,pStep);
							SyMemBackendPoolFree(&pVm->sAllocator,pStep);
							PH7_ClassInstanceUnref(pThis);
							PH7_DISPATCH_ITER_RC(rc,0)
						}
					}
					if( PH7_ClassInstanceLazyTarget(&(*pVm),pThis) != pThis ){
						/* a lazy proxy's properties are its real instance's */
						ph7_class_instance *pReal = PH7_ClassInstanceLazyTarget(&(*pVm),pThis);
						pReal->iRef++;
						PH7_ClassInstanceUnref(pThis);
						pThis = pReal;
						pStep->xIter.pThis = pThis;
					}
					PH7_ClassInstanceIterOpen(pThis,&pStep->sAttrIter);
				}
			}else if( pSrc && (pSrc->iFlags & MEMOBJ_HASHMAP) ){
				/* An array: the walk moves onto it at its INTERNAL pointer, separated,
				 * and goes on as the hashmap step it now is */
				ph7_hashmap *pNewMap;
				PH7_ClassInstanceIterClose(pThis,&pStep->sAttrIter);
				PH7_HashmapCowSeparate(&(*pVm),pSrc);
				pNewMap = (ph7_hashmap *)pSrc->x.pOther;
				pNewMap->iRef++;
				pStep->iFlags = (pStep->iFlags & ~PH7_4EACH_STEP_OBJECT) | PH7_4EACH_STEP_HASHMAP;
				pStep->xIter.pMap = pNewMap;
				PH7_HashmapRegisterForeachStep(pNewMap,pStep);
				pStep->pCursor = pNewMap->bCurOff ? 0 : PH7_HashmapCur(pNewMap);
				PH7_ClassInstanceUnref(pThis);
				goto StepHashmap;
			}else if( pSrc ){
				/* No longer an array or an object: php warns and leaves the loop */
				VmErrorFormat(&(*pVm),PH7_CTX_WARNING,
					"foreach() argument must be of type array|object, %s given",
					VmArithValueName(pSrc));
				pc = pInstr->iP2 - 1;
				PH7_ClassInstanceIterClose(pThis,&pStep->sAttrIter);
				VmForeachStepUnlink(pInfo,pStep);
				SyMemBackendPoolFree(&pVm->sAllocator,pStep);
				PH7_ClassInstanceUnref(pThis);
				VM_EXIT_BREAK;
			}
		}
		/* Point to the next attribute (this loop's own cursor) */
		while((pEntry = PH7_ClassInstanceIterNext(&pStep->sAttrIter)) != 0 ){
			pVmAttr = (VmClassAttr *)pEntry->pUserData;
			if( PH7_ATTR_UNPRESENTED(pVmAttr) ){
				/* A static property belongs to the CLASS, never to an object: php
				 * iterates only the instance's own properties. PHL's instance
				 * attribute table carries an entry for every declared member
				 * (statics share the class slot), so it has to filter here — the
				 * same test var_dump/get_object_vars/json/serialize already make. */
				continue;
			}
			if( (pVmAttr->pAttr->iFlags & (PH7_CLASS_ATTR_HOOK_GET|PH7_CLASS_ATTR_HOOK_VIRTUAL))
			 == PH7_CLASS_ATTR_HOOK_VIRTUAL ){
				continue; /* virtual set-only property: iteration skips it (php) */
			}
			if( PH7_ClassAttrUninitializedForRead(pVmAttr) ){
				continue; /* typed, never written: not there yet (php) */
			}
			/* Check access permission */
			if( PH7_ClassInstanceAttrShadowed(&(*pVm),pThis,pEntry) ){
				continue; /* an earlier accessible slot already answers for this name */
			}
			if( PH7_VmClassAttrAccess(&(*pVm),pThis->pClass,pVmAttr->pAttr,FALSE) ){
					break; /* Access is granted */
			}
		}
		if( pEntry == 0 ){
			/* Clean up the mess left behind */
			pc = pInstr->iP2 - 1; /* Jump to this destination */
			/* The binding survives the loop (see the hashmap step) */
			PH7_ClassInstanceIterClose(pThis,&pStep->sAttrIter);
			VmForeachStepUnlink(pInfo,pStep);
			SyMemBackendPoolFree(&pVm->sAllocator,pStep);
			PH7_ClassInstanceUnref(pThis);
		}else{
			SyString *pAttrName = &pVmAttr->pAttr->sName;
			ph7_value *pAttrValue;
			if( (pStep->iFlags & PH7_4EACH_STEP_KEY) && SyStringLength(&pInfo->sKey) > 0){
				/* Fill with the current attribute name. A MANGLED name — only the
				 * __PHP_Incomplete_Class carrier stores those — yields its plain
				 * part: php's iterator unmangles the key it hands out. */
				ph7_value *pKey = VmExtractMemObj(&(*pVm),&pInfo->sKey,FALSE,TRUE);
				if( pKey ){
					SyString sUnmCls, sUnmName;
					SyStringInitFromBuf(&sUnmName,pAttrName->zString,pAttrName->nByte);
					if( pAttrName->nByte > 0 && pAttrName->zString[0] == 0 ){
						PH7_UnmangleAttrName(pAttrName->zString,pAttrName->nByte,&sUnmCls,&sUnmName);
					}
					SyBlobReset(&pKey->sBlob);
					SyBlobAppend(&pKey->sBlob,sUnmName.zString,sUnmName.nByte);
					MemObjSetType(pKey,MEMOBJ_STRING);
				}
			}
			if( (pStep->iFlags & PH7_4EACH_STEP_REF)
			 && (pVmAttr->pAttr->iFlags & PH7_CLASS_ATTR_HOOK_GET) ){
				/* ...except through a `&get` hook, which hands the loop variable
				 * the variable it returned (a copy of its value when it had none) */
				ph7_value sHookRef;
				sxu32 nHookRef;
				PH7_MemObjInit(pVm,&sHookRef);
				if( PH7_VmHookGetAttrRef(pThis,pVmAttr,&sHookRef,&nHookRef) != SXERR_NOTFOUND ){
					if( pVm->nBoundaryRc == 0 ){
						if( nHookRef != SXU32_HIGH ){
							PH7_VmBindVarSlot(&(*pVm),pFrameLocal,SyStringData(&pInfo->sValue),
								SyStringLength(&pInfo->sValue),nHookRef);
						}else{
							pValue = VmExtractMemObj(&(*pVm),&pInfo->sValue,FALSE,TRUE);
							if( pValue ){
								PH7_MemObjStore(&sHookRef,pValue);
							}
						}
					}
					PH7_MemObjRelease(&sHookRef);
					VM_EXIT_BREAK;
				}
				PH7_MemObjRelease(&sHookRef);
			}
			if( (pStep->iFlags & PH7_4EACH_STEP_REF)
			 && (((pVmAttr->pAttr->iFlags & (PH7_CLASS_ATTR_HOOK_GET|PH7_CLASS_ATTR_HOOK_SET))
			   && !VmHookGuardHeld(pVm,(void *)pThis,pVmAttr->pAttr))
			  || (pVmAttr->pAttr->iFlags & PH7_CLASS_ATTR_READONLY)) ){
				/* php: a hooked property (virtual or backed) cannot be iterated
				 * by reference, nor can an initialized readonly one (an
				 * uninitialized one was skipped above) — catchable Error. Tear
				 * the step down like the exhausted-iteration path (break the
				 * by-ref binding, unlink, free, drop the instance retain) so
				 * nothing leaks and a re-entered foreach starts fresh; the
				 * fetch-point router lands the parked throw right after this op.
				 * Inside a hooked property's own hook body the guard keeps raw
				 * semantics (no Error). */
				SyBlob sErrMsg;
				SyBlobInit(&sErrMsg,&pVm->sAllocator);
				if( pVmAttr->pAttr->iFlags & (PH7_CLASS_ATTR_HOOK_GET|PH7_CLASS_ATTR_HOOK_SET) ){
					SyBlobFormat(&sErrMsg,"Cannot create reference to property %z::$%z",
						&pThis->pClass->sDisp,&pVmAttr->pAttr->sName);
				}else{
					SyBlobFormat(&sErrMsg,"Cannot acquire reference to readonly property %z::$%z",
						&PH7_VmMemberOwnerClass(pVmAttr->pAttr->pDeclClass,pThis->pClass)->sDisp,
						&pVmAttr->pAttr->sName);
				}
				VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"Error",sizeof("Error")-1,&sErrMsg));
				SyHashDeleteEntry(&pFrameLocal->hVar,SyStringData(&pInfo->sValue),SyStringLength(&pInfo->sValue),0);
				/* ...and with the binding gone, the frame's memo of it (see VmFrame). */
				VmVarMemoFlush(pFrameLocal);
				PH7_ClassInstanceIterClose(pThis,&pStep->sAttrIter);
				VmForeachStepUnlink(pInfo,pStep);
				SyMemBackendPoolFree(&pVm->sAllocator,pStep);
				PH7_ClassInstanceUnref(pThis);
				VM_EXIT_BREAK;
			}
			if( (pStep->iFlags & PH7_4EACH_STEP_REF) == 0
			 && (pVmAttr->pAttr->iFlags & PH7_CLASS_ATTR_HOOK_GET) != 0 ){
				/* PHP 8.4 property hooks: object iteration reads through the
				 * get hook (virtual properties included; the flag gate keeps
				 * hook-free classes on the raw zero-copy path below). The
				 * step carries its own registered cursor, so a hook that
				 * re-enters an hAttr walk on this instance (get_object_vars,
				 * json_encode of $this) cannot truncate THIS iteration, and one
				 * that unset()s the property the cursor is parked on has that
				 * cursor advanced under it. */
				ph7_value sHookVal;
				sxi32 rcHk;
				PH7_MemObjInit(pVm,&sHookVal);
				rcHk = PH7_VmHookGetAttrValue(pThis,pVmAttr,&sHookVal);
				if( rcHk != SXERR_NOTFOUND ){
					if( rcHk == SXRET_OK ){
						pValue = VmExtractMemObj(&(*pVm),&pInfo->sValue,FALSE,TRUE);
						if( pValue ){
							PH7_MemObjStore(&sHookVal,pValue);
						}
					}
					/* a throw parked on the boundary rail: the fetch-point
					 * router lands it right after this op */
					PH7_MemObjRelease(&sHookVal);
					VM_EXIT_BREAK;
				}
				PH7_MemObjRelease(&sHookVal);
			}
			/* Extract attribute value */
			pAttrValue = PH7_ClassInstanceExtractAttrValue(pThis,pVmAttr);
			if( pAttrValue ){
				if( pStep->iFlags & PH7_4EACH_STEP_REF ){
					/* Pass by reference (registered — see the hashmap step) */
					PH7_VmBindVarSlot(&(*pVm),pFrameLocal,SyStringData(&pInfo->sValue),
						SyStringLength(&pInfo->sValue),pVmAttr->nIdx);
				}else{
					/* Make a copy of the attribute value */
					pValue = VmExtractMemObj(&(*pVm),&pInfo->sValue,FALSE,TRUE);
					if( pValue ){
						PH7_MemObjStore(pAttrValue,pValue);
					}
				}
			}
		}
	}
	VM_EXIT_BREAK;
}

/*
 * php's get_iterator(by_ref): a by-reference foreach over a Traversable object is
 * refused before the walk starts. Every Iterator's handler throws, the one
 * exception being the ArrayObject/ArrayIterator family's (spl_array_get_iterator)
 * -- and that only while none of the five Iterator methods is a user override,
 * since one override switches the class to zend_user_it_get_iterator, which
 * throws too. A generator answers its own Exception unless it was declared
 * `function &`. pIter is the Iterator at the END of an aggregate chain: php asks
 * each getIterator() first, and the object it lands on is what refuses -- unless
 * the aggregate itself, pAgg, has a handler of its own that walks by reference:
 * WeakMap's, and ArrayObject's while getIterator() is not overridden (php never
 * calls it then, whatever iterator class was set).
 * Answers whether it refused; *pRc is the throw's status, which is PH7_OK after
 * a catch that ran in place. When it walks, *ppVia is the container whose own
 * element the loop variable is bound to (php's handlers hand the element out
 * indirectly), or 0 for a by-reference generator.
 */
static int VmForeachRefScreen(ph7_vm *pVm,ph7_class_instance *pAgg,ph7_class_instance *pIter,sxi32 *pRc,
	ph7_class_instance **ppVia)
{
	static const char zIterMsg[] = "An iterator cannot be used with foreach by reference";
	static const char zGenMsg[] = "You can only iterate a generator by-reference if it declared that it yields by-reference";
	static const char *azIterMeth[] = { "rewind", "valid", "key", "current", "next" };
	ph7_class *pArrIt;
	int bRefGen = PH7_VmGeneratorYieldsByRef(pVm,pIter);
	sxu32 n;
	if( pAgg ){
		ph7_class *pWm = PH7_VmExtractClass(pVm,"WeakMap",sizeof("WeakMap")-1,FALSE,0);
		ph7_class *pAo = PH7_VmExtractClass(pVm,"ArrayObject",sizeof("ArrayObject")-1,FALSE,0);
		ph7_class_method *pGet = PH7_ClassExtractMethod(pAgg->pClass,"getIterator",sizeof("getIterator")-1);
		if( (pWm && pAgg->pClass == pWm) || (pAo && PH7_VmInstanceOf(pAgg->pClass,pAo)
		 && pGet && (pGet->sFunc.iFlags & VM_FUNC_NATIVE)) ){
			*ppVia = pAgg;
			return 0;
		}
	}
	if( bRefGen >= 0 ){
		if( bRefGen ){
			return 0;
		}
		*pRc = VmThrowFromVm(pVm,"Exception",zGenMsg,sizeof(zGenMsg)-1);
		return 1;
	}
	pArrIt = PH7_VmExtractClass(pVm,"ArrayIterator",sizeof("ArrayIterator")-1,FALSE,0);
	for( n = 0 ; pArrIt && PH7_VmInstanceOf(pIter->pClass,pArrIt) && n < SX_ARRAYSIZE(azIterMeth) ; n++ ){
		ph7_class_method *pMeth = PH7_ClassExtractMethod(pIter->pClass,azIterMeth[n],SyStrlen(azIterMeth[n]));
		if( pMeth && (pMeth->sFunc.iFlags & VM_FUNC_NATIVE) == 0 ){
			break;
		}
	}
	if( n == SX_ARRAYSIZE(azIterMeth) ){
		*ppVia = pIter;
		return 0;
	}
	*pRc = VmThrowFromVm(pVm,"Error",zIterMsg,sizeof(zIterMsg)-1);
	return 1;
}
/*
 * php's get_iterator for a native ITERATOR class that has one of its own (the
 * SplDoublyLinkedList family): the foreach walks a separate cursor, an
 * InternalIterator over the object made through the class's pIterVtab -- the
 * same rail a native IteratorAggregate answers from getIterator(). Only while
 * none of the five Iterator methods is a user override: one override switches
 * php's class to zend_user_it, which calls the methods on the object itself.
 * Answers the fresh iterator, holding the one reference the walk takes, or 0.
 */
static ph7_class_instance * VmForeachOwnCursor(ph7_vm *pVm,ph7_class_instance *pIter)
{
	static const char *azIterMeth[] = { "rewind", "valid", "key", "current", "next" };
	ph7_class *pClass;
	sxu32 n;
	for( pClass = pIter->pClass ; pClass && pClass->pIterVtab == 0 ; pClass = pClass->pBase ){
	}
	if( pClass == 0 ){
		return 0;
	}
	for( n = 0 ; n < SX_ARRAYSIZE(azIterMeth) ; n++ ){
		ph7_class_method *pMeth = PH7_ClassExtractMethod(pIter->pClass,azIterMeth[n],SyStrlen(azIterMeth[n]));
		if( pMeth && (pMeth->sFunc.iFlags & VM_FUNC_NATIVE) == 0 ){
			return 0;
		}
	}
	return PH7_NativeIteratorNew(&(*pVm),pIter);
}
/*
 * OP_FOREACH_INIT: body moved verbatim from the OP_FOREACH_INIT arm of
 * VmByteCodeExecBody; arm-terminal breaks became VM_EXIT_BREAK.
 */
PH7_PRIVATE VmOpRc VmExecOpForeachInit(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr)
{
	ph7_value *pTos = pState->pTos;
	ph7_value *pStack = pState->pStack;
	VmInstr *aInstr = pState->aInstr;
	sxi32 pc = pState->pc;
	sxi32 rc;
	ph7_foreach_info *pInfo = (ph7_foreach_info *)pInstr->p3;
	void *pName;
#ifdef UNTRUST
	if( pTos < pStack ){
		VM_EXIT_ABORT;
	}
#endif
	if( SyStringLength(&pInfo->sValue) < 1 ){
		/* Take the variable name from the top of the stack */
		if( (pTos->iFlags & MEMOBJ_STRING) == 0 ){
			/* Force a string cast */
			PH7_MemObjToString(pTos);
		}
		/* Duplicate name */
		if( SyBlobLength(&pTos->sBlob) > 0 ){
			pName = SyMemBackendDup(&pVm->sAllocator,SyBlobData(&pTos->sBlob),SyBlobLength(&pTos->sBlob));
			SyStringInitFromBuf(&pInfo->sValue,pName,SyBlobLength(&pTos->sBlob));
		}
		VmPopOperand(&pTos,1);
	}
	if( (pInfo->iFlags & PH7_4EACH_STEP_KEY) && SyStringLength(&pInfo->sKey) < 1 ){
		if( (pTos->iFlags & MEMOBJ_STRING) == 0 ){
			/* Force a string cast */
			PH7_MemObjToString(pTos);
		}
		/* Duplicate name */
		if( SyBlobLength(&pTos->sBlob) > 0 ){
			pName = SyMemBackendDup(&pVm->sAllocator,SyBlobData(&pTos->sBlob),SyBlobLength(&pTos->sBlob));
			SyStringInitFromBuf(&pInfo->sKey,pName,SyBlobLength(&pTos->sBlob));
		}
		VmPopOperand(&pTos,1);
	}
	if( pInfo->iFlags & PH7_4EACH_STEP_VALSRC ){
		pTos->nIdx = SXU32_HIGH;   /* a value: nothing the walk may write back into */
		if( (pInfo->iFlags & PH7_4EACH_STEP_REF) && (pTos->iFlags & MEMOBJ_HASHMAP) ){
			/* ...and an array it shares with the slot it came from is separated
			 * before the walk aliases its elements (php's FE_FETCH_RW) */
			(void)PH7_HashmapCowSeparate(&(*pVm),pTos);
		}
	}
	if( (pInfo->iFlags & PH7_4EACH_STEP_REF) && (pTos->iFlags & MEMOBJ_AUX_STROFFSET) ){
		/* `foreach ($s[0] as &$v)`: the subject is a string OFFSET and the loop wants
		 * to ALIAS its elements. php screens that before it asks whether the subject is
		 * iterable at all, and a string offset is never a reference — same Error the
		 * `=&` and by-ref-argument paths raise, not the not-iterable warning PHL
		 * answered (whose slot index is the BASE STRING's, so binding would have
		 * aliased the whole string). */
		sxi32 rcSo = VmThrowFromVm(&(*pVm),"Error","Cannot create references to/from string offsets",
			sizeof("Cannot create references to/from string offsets")-1);
		if( rcSo == SXERR_ABORT ){ VM_EXIT_ABORT; }
		PH7_THROW_ROUTE_MIDEXPR(rcSo)
	}
	if( (pInfo->iFlags & PH7_4EACH_STEP_REF) && SyStringLength(&pInfo->sValue) > 0 ){
		/* `foreach ($o->p as &$v)` on a property no write may reach: the loop hands
		 * out an ALIAS of every element, so php screens the property where it
		 * screens a store -- and it screens it BEFORE deciding the subject is
		 * iterable at all, which is why an int or a string property is this Error
		 * there and a "must be of type array|object" warning here. PHL walked an
		 * array one and let the body rewrite it. */
		sxi32 rcInd = PH7_VmCheckIndirectModify(&(*pVm),pTos->nIdx);
		if( rcInd != SXRET_OK ){
			if( rcInd == PH7_ABORT ){ VM_EXIT_ABORT; }
			PH7_THROW_ROUTE_MIDEXPR(rcInd)
		}
	}
	if( (pTos->iFlags & MEMOBJ_OBJ)
	 && (((ph7_class_instance *)pTos->x.pOther)->iFlags & VM_INSTANCE_LAZY_GHOST) ){
		/* php 8.4: walking a lazy ghost's PROPERTIES initializes it first (an
		 * Iterator or IteratorAggregate walks its methods, which do their own). */
		ph7_class_instance *pLz = (ph7_class_instance *)pTos->x.pOther;
		ph7_class *pTrav = PH7_VmExtractClass(&(*pVm),"Traversable",sizeof("Traversable")-1,FALSE,0);
		if( pTrav == 0 || !PH7_VmInstanceOf(pLz->pClass,pTrav) ){
			sxi32 rcLz = PH7_ClassInstanceLazyTouch(&(*pVm),0,pLz);
			if( rcLz == PH7_ABORT ){ VM_EXIT_ABORT; }
			if( rcLz == PH7_EXCEPTION ){
				PH7_MemObjRelease(pTos);
				pTos->nIdx = SXU32_HIGH;
				PH7_THROW_ROUTE_MIDEXPR(rcLz)
			}
		}
	}
	if( (pTos->iFlags & MEMOBJ_OBJ)
	 && (((ph7_class_instance *)pTos->x.pOther)->iFlags & (VM_INSTANCE_LAZY_PROXY|VM_INSTANCE_LAZY_GHOST))
	    == VM_INSTANCE_LAZY_PROXY ){
		/* an initialized lazy proxy's properties are its real instance's: walk that */
		ph7_class_instance *pProxy = (ph7_class_instance *)pTos->x.pOther;
		ph7_class_instance *pReal = PH7_ClassInstanceLazyTarget(&(*pVm),pProxy);
		ph7_class *pTrav = PH7_VmExtractClass(&(*pVm),"Traversable",sizeof("Traversable")-1,FALSE,0);
		if( pReal != pProxy && (pTrav == 0 || !PH7_VmInstanceOf(pProxy->pClass,pTrav)) ){
			pReal->iRef++;
			pTos->x.pOther = pReal;
			PH7_ClassInstanceUnref(pProxy);
		}
	}
	/* Make sure we are dealing with a hashmap aka 'array' or an object */
	if( (pTos->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_OBJ)) == 0 || SyStringLength(&pInfo->sValue) < 1 ){
		/* Jump out of the loop */
		if( SyStringLength(&pInfo->sValue) > 0 ){
			/* php warns for EVERY non-iterable, null included (PH7 exempted null). */
			VmErrorFormat(&(*pVm),PH7_CTX_WARNING,
				"foreach() argument must be of type array|object, %s given",
				VmArithValueName(pTos));
		}
		pc = pInstr->iP2 - 1;
	}else{
		ph7_foreach_step *pStep;
		VmFrame *pInitFrame = VmSkipExceptionFrames(pVm->pFrame);
		/* Reclaim this activation's LEFTOVER step for this same foreach statement.
		 * A loop left through break/return/goto/an exception never reaches the
		 * "no more entries" arm that frees its step, so the step, its retain of
		 * the subject and — for an object walk — its registered cursor all
		 * survived until the VM died. The running frame cannot be inside that
		 * loop's body while it is executing INIT, so the step is stale by
		 * construction. */
		{
			ph7_foreach_step **apOld = (ph7_foreach_step **)SySetBasePtr(&pInfo->aStep);
			sxu32 nOld = SySetUsed(&pInfo->aStep);
			while( nOld > 0 ){
				ph7_foreach_step *pOld = apOld[--nOld];
				if( pOld->pFrame == pInitFrame ){
					VmForeachStepRelease(&(*pVm),pInfo,pOld);
					/* The set shifted under us: restart the scan. */
					apOld = (ph7_foreach_step **)SySetBasePtr(&pInfo->aStep);
					nOld = SySetUsed(&pInfo->aStep);
				}
			}
		}
		pStep = (ph7_foreach_step *)SyMemBackendPoolAlloc(&pVm->sAllocator,sizeof(ph7_foreach_step));
		if( pStep == 0 ){
			PH7_VmThrowError(&(*pVm),0,PH7_CTX_ERR,"PH7 is running out of memory while preparing the 'foreach' step");
			/* Jump out of the loop */
			pc = pInstr->iP2 - 1;
		}else{
			/* Zero the structure */
			SyZero(pStep,sizeof(ph7_foreach_step));
			/* Prepare the step */
			pStep->iFlags = pInfo->iFlags;
			/* Record the owning activation so OP_FOREACH_STEP can pick THIS
			 * activation's step out of the per-statement stack — two suspended
			 * generator/fiber instances (or a recursive call) paused in the same
			 * textual foreach otherwise resume onto each other's cursor. */
			pStep->pFrame = pInitFrame;
			if( pTos->iFlags & MEMOBJ_HASHMAP ){
				ph7_hashmap *pMap,*pIterMap;
				/* COW: For by-reference foreach, eagerly separate the
				 * source array so mutations don't affect other sharers. */
				if( (pStep->iFlags & PH7_4EACH_STEP_REF) && pTos->nIdx != SXU32_HIGH ){
					ph7_value *pBacking = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pTos->nIdx);
					if( pBacking && (pBacking->iFlags & MEMOBJ_HASHMAP) ){
						ph7_hashmap *pCur = (ph7_hashmap *)pTos->x.pOther;
						/* Only adjust refcounts/separate if the backing
						 * variable still points at the same hashmap as
						 * the stack value. */
						if( pBacking->x.pOther == (void *)pCur ){
							pCur->iRef--;
							/* Use the returned map, not pBacking->x.pOther: CowSeparate answers
							 * a DIFFERENT hashmap, and reading it back out of pBacking assumes
							 * the separation wrote there. (It also used to move the pool under
							 * pBacking, which P1's fixed segments retired.) */
							pTos->x.pOther = PH7_HashmapCowSeparate(&(*pVm),pBacking);
							((ph7_hashmap *)pTos->x.pOther)->iRef++;
						}
					}
				}
				if( (pStep->iFlags & PH7_4EACH_STEP_REF) && pTos->nIdx == SXU32_HIGH ){
					/* A TEMPORARY can still share its array with a variable -- a
					 * function's by-value answer, a constant -- and php's by-reference
					 * walk (FE_RESET_RW) separates it first: the elements it aliases
					 * are the copy's, never the sharer's. */
					pTos->x.pOther = PH7_HashmapCowSeparate(&(*pVm),pTos);
				}
				pMap = (ph7_hashmap *)pTos->x.pOther;
				pIterMap = pMap;
				if( pMap == pVm->pGlobal && (pStep->iFlags & PH7_4EACH_STEP_REF) == 0 ){
					/* php 8.1: foreach ($GLOBALS as ...) by value iterates a
					 * SNAPSHOT of the symbol table — globals created inside
					 * the loop body must not be visited (the live map would
					 * grow under the cursor). By-ref foreach keeps the live
					 * map, like php. On OOM fall back to the live map. */
					ph7_hashmap *pSnap = PH7_NewHashmap(&(*pVm),0,0);
					if( pSnap && PH7_HashmapDupMaterialized(pMap,pSnap) == SXRET_OK ){
						/* The step consumes the snapshot's initial reference */
						pIterMap = pSnap;
					}else if( pSnap ){
						PH7_HashmapUnref(pSnap);
					}
				}
				pStep->iFlags |= PH7_4EACH_STEP_HASHMAP;
				if( (pStep->iFlags & (PH7_4EACH_STEP_REF|PH7_4EACH_STEP_VARSRC)) == 0 ){
					pStep->iFlags |= PH7_4EACH_STEP_BYPOS; /* reads only through PH7_HashmapStepNext */
				}
				pStep->xIter.pMap = pIterMap;
				if( pIterMap == pMap ){
					pMap->iRef++;
				}
				/* Private cursor + registry (php: nested foreach over one
				 * array are independent; foreach never moves the internal
				 * pointer — see PH7_HashmapRegisterForeachStep) */
				PH7_HashmapRegisterForeachStep(pIterMap,pStep);
				if( (pStep->iFlags & PH7_4EACH_STEP_VARSRC) && pTos->nIdx != SXU32_HIGH
				 && pMap != pVm->pGlobal ){
					/* The step walks the variable, not this one array of it: remember
					 * its slot, so the step can read it again on every iteration. */
					pStep->nSrcSlot = pTos->nIdx;
				}else{
					pStep->iFlags &= ~PH7_4EACH_STEP_VARSRC;
				}
			}else{
				ph7_class_instance *pThis = (ph7_class_instance *)pTos->x.pOther;
				ph7_class *pIteratorClass;
				/* Check if the object implements Iterator */
				pIteratorClass = PH7_VmExtractClass(&(*pVm),"Iterator",sizeof("Iterator")-1,FALSE,0);
				if( PH7_VmGeneratorIsClosed(&(*pVm),pThis) ){
					/* php refuses to START a foreach over a generator that has already
					 * run to its end, and says so BEFORE the rewind that would report
					 * the coarser "already run". PHL walked an EMPTY loop instead, so a
					 * second foreach over the same generator silently did nothing. */
					SyMemBackendPoolFree(&pVm->sAllocator,pStep);
					pStep = 0;
					rc = VmThrowFromVm(&(*pVm),"Exception",
						"Cannot traverse an already closed generator",
						(sxu32)sizeof("Cannot traverse an already closed generator")-1);
					PH7_DISPATCH_ITER_THROW(rc)
				}else if( pIteratorClass && PH7_VmInstanceOf(pThis->pClass,pIteratorClass)
				 && (pStep->iFlags & PH7_4EACH_STEP_REF) && VmForeachRefScreen(&(*pVm),0,pThis,&rc,&pStep->pBindVia) ){
					SyMemBackendPoolFree(&pVm->sAllocator,pStep);
					pStep = 0;
					PH7_DISPATCH_ITER_THROW(rc)
				}else if( pIteratorClass && PH7_VmInstanceOf(pThis->pClass,pIteratorClass) ){
					/* Iterator-based iteration: call rewind() */
					ph7_class_method *pRewind;
					ph7_class_instance *pOwn = VmForeachOwnCursor(&(*pVm),pThis);
					pStep->iFlags |= PH7_4EACH_STEP_ITERATOR|PH7_4EACH_STEP_FIRST;
					if( pOwn ){
						pThis = pOwn; /* its one reference is the walk's */
					}else{
						pThis->iRef++;
					}
					pStep->xIter.pThis = pThis;
					pRewind = PH7_ClassExtractMethod(pThis->pClass,"rewind",sizeof("rewind")-1);
					if( pRewind ){
						rc = PH7_VmCallIteratorMethod(&(*pVm),pThis,pRewind,0);
						if( VmIterCallThrew(rc) ){
							/* rewind() threw (a generator body or userland Iterator):
							 * undo this step's retain, drop the step, and route the
							 * exception instead of silently starting the loop. */
							if( pOwn ){
								PH7_ClassInstanceUnref(pOwn);
							}else{
								pThis->iRef--;
							}
							SyMemBackendPoolFree(&pVm->sAllocator,pStep);
							pStep = 0;
							PH7_DISPATCH_ITER_RC(rc,1)
						}
					}
				}else{
					/* Check if the object implements IteratorAggregate */
					ph7_class *pIterAggClass;
					pIterAggClass = PH7_VmExtractClass(&(*pVm),"IteratorAggregate",
						sizeof("IteratorAggregate")-1,FALSE,0);
					if( pIterAggClass && PH7_VmInstanceOf(pThis->pClass,pIterAggClass) ){
						/* php resolves a CHAIN, not one hop: whatever getIterator()
						 * hands back is asked the same question, so an
						 * IteratorAggregate may return another one and only the
						 * Iterator at the end drives the loop. PHL stopped at the
						 * first hop and refused everything else, which is what
						 * `foreach` over any aggregate-of-an-aggregate hit -- twig's
						 * `in` filter over one is two rows of its suite. The two
						 * ends php still refuses are a receiver that returns ITSELF
						 * and a return that is not Traversable at all; a cycle
						 * between two aggregates is php's stack overflow, and a
						 * bounded walk here (nothing real nests) so the engine
						 * answers instead of spinning. */
						ph7_class_instance *pAgg = pThis;  /* whose getIterator() to ask */
						ph7_class_instance *pAggHold = 0;  /* an intermediate this walk owns */
						ph7_class_instance *pIterObj = 0;
						ph7_class_method *pGetIter;
						int iterAggOk = 0, nHop = 0;
						for(;;){
							ph7_value sResult;
							pGetIter = PH7_ClassExtractMethod(pAgg->pClass,"getIterator",sizeof("getIterator")-1);
							if( pGetIter == 0 ){
								break;
							}
							PH7_MemObjInit(&(*pVm),&sResult);
							rc = PH7_VmCallClassMethod(&(*pVm),pAgg,pGetIter,&sResult,0,0);
							if( VmIterCallThrew(rc) ){
								/* getIterator() threw: drop the step and route the
								 * exception (don't pile the "must be traversable"
								 * error on top of it). */
								PH7_MemObjRelease(&sResult);
								if( pAggHold ){ PH7_ClassInstanceUnref(pAggHold); }
								SyMemBackendPoolFree(&pVm->sAllocator,pStep);
								pStep = 0;
								PH7_DISPATCH_ITER_RC(rc,1)
							}
							pIterObj = ((sResult.iFlags & MEMOBJ_OBJ) && sResult.x.pOther)
								? (ph7_class_instance *)sResult.x.pOther : 0;
							if( pIterObj && pIteratorClass
							 && PH7_VmInstanceOf(pIterObj->pClass,pIteratorClass) ){
								pIterObj->iRef++; /* survive the release below */
								PH7_MemObjRelease(&sResult);
								iterAggOk = 1;
								break;
							}
							if( pIterObj == 0 || pIterObj == pAgg
							 || !PH7_VmInstanceOf(pIterObj->pClass,pIterAggClass)
							 || ++nHop > 256 ){
								PH7_MemObjRelease(&sResult);
								break;
							}
							/* Another aggregate: own it across the next call, exactly
							 * as php's own retval does, and drop the one before it. */
							pIterObj->iRef++;
							if( pAggHold ){ PH7_ClassInstanceUnref(pAggHold); }
							pAggHold = pIterObj;
							pAgg = pIterObj;
							PH7_MemObjRelease(&sResult);
						}
						if( iterAggOk && (pStep->iFlags & PH7_4EACH_STEP_REF)
						 && VmForeachRefScreen(&(*pVm),pThis,pIterObj,&rc,&pStep->pBindVia) ){
							PH7_ClassInstanceUnref(pIterObj); /* the walk's ref */
							if( pAggHold ){ PH7_ClassInstanceUnref(pAggHold); }
							SyMemBackendPoolFree(&pVm->sAllocator,pStep);
							pStep = 0;
							PH7_DISPATCH_ITER_THROW(rc)
						}else if( iterAggOk ){
							ph7_class_method *pRewind;
							ph7_class_instance *pOwn = VmForeachOwnCursor(&(*pVm),pIterObj);
							if( pOwn ){
								/* the cursor holds the iterator now; it takes the walk's ref */
								PH7_ClassInstanceUnref(pIterObj);
								pIterObj = pOwn;
							}
							pStep->iFlags |= PH7_4EACH_STEP_ITERATOR|PH7_4EACH_STEP_FIRST;
							pStep->xIter.pThis = pIterObj; /* ref taken in the walk */
							/* php frees the aggregate once getIterator() has answered (the
							 * iterator keeps whatever it needs of it); the walk holds it only
							 * when a by-reference walk binds into its own store */
							if( pStep->pBindVia == pThis ){
								pStep->pOwner = pThis;
								pThis->iRef++;
							}
							pRewind = PH7_ClassExtractMethod(pIterObj->pClass,"rewind",sizeof("rewind")-1);
							if( pRewind ){
								rc = PH7_VmCallIteratorMethod(&(*pVm),pIterObj,pRewind,0);
								if( VmIterCallThrew(rc) ){
									/* The aggregate's iterator rewind() threw: undo
									 * both retains, drop the step, route the exception. */
									pIterObj->iRef--;
									if( pStep->pOwner ){
										pThis->iRef--;
									}
									if( pAggHold ){ PH7_ClassInstanceUnref(pAggHold); }
									SyMemBackendPoolFree(&pVm->sAllocator,pStep);
									pStep = 0;
									PH7_DISPATCH_ITER_RC(rc,1)
								}
							}
							if( pAggHold ){ PH7_ClassInstanceUnref(pAggHold); }
						}else{
							/* php's own wording, and php's own THROW: a catchable
							 * Exception naming the receiver that answered wrong, where
							 * PHL raised an uncatchable E_ERROR diagnostic. */
							char zMsg[256];
							int nMsg;
							ph7_class *pBad = pAgg->pClass;
							nMsg = (int)SyBufferFormat(zMsg,sizeof(zMsg),
								"Objects returned by %.*s::getIterator() must be traversable or implement interface Iterator",
								(int)SyStringLength(&pBad->sDisp),SyStringData(&pBad->sDisp));
							if( pAggHold ){ PH7_ClassInstanceUnref(pAggHold); }
							SyMemBackendPoolFree(&pVm->sAllocator,pStep);
							pStep = 0; /* Signal: do not store this step */
							rc = VmThrowFromVm(&(*pVm),"Exception",zMsg,(sxu32)nMsg);
							PH7_DISPATCH_ITER_THROW(rc)
						}
					}else{
						/* Plain object iteration via hAttr. A PRIVATE cursor,
						 * registered on the instance -- the table's embedded one
						 * is shared, so a nested loop over the same object rewound
						 * this one (an infinite loop) and an unset() in the body
						 * freed the entry it was parked on. */
						pStep->iFlags |= PH7_4EACH_STEP_OBJECT;
						pStep->xIter.pThis = pThis;
						pThis->iRef++;
						PH7_ClassInstanceIterOpen(pThis,&pStep->sAttrIter);
						if( (pStep->iFlags & PH7_4EACH_STEP_VARSRC) && pTos->nIdx != SXU32_HIGH ){
							/* By reference, php walks the VARIABLE here too (the hashmap
							 * step's rule): remember its slot */
							pStep->nSrcSlot = pTos->nIdx;
						}else{
							pStep->iFlags &= ~PH7_4EACH_STEP_VARSRC;
						}
					}
				}
			}
		}
		if( pStep ){
			if( SXRET_OK == SySetPut(&pInfo->aStep,(const void *)&pStep) ){
				/* Hand the step to its owning activation. Whatever a `break`, a
				 * `return`, a `goto` or an exception leaves behind is released when
				 * that frame dies, so aStep only ever holds LIVE walks -- the scan
				 * above stays short instead of growing for the life of the VM. Linked
				 * only once the step is really on aStep, so the failure arm below has
				 * nothing to unlink. */
				pStep->pInfo = pInfo;
				pStep->pNextFrameStep = pInitFrame->pForeachSteps;
				pInitFrame->pForeachSteps = pStep;
			}else{
				PH7_VmThrowError(&(*pVm),0,PH7_CTX_ERR,"PH7 is running out of memory while preparing the 'foreach' step");
				if( pStep->iFlags & PH7_4EACH_STEP_HASHMAP ){
					VmForeachHashmapStepRelease(&(*pVm),pInfo,pStep,FALSE/*never made it onto aStep*/);
				}else{
					if( pStep->iFlags & PH7_4EACH_STEP_OBJECT ){
						/* Unhook the cursor before the pool slot is recycled: a
						 * registered walker left behind is what the next unset()
						 * on this object would step through. */
						PH7_ClassInstanceIterClose(pStep->xIter.pThis,&pStep->sAttrIter);
					}
					SyMemBackendPoolFree(&pVm->sAllocator,pStep);
				}
				/* Jump out of the loop */
				pc = pInstr->iP2 - 1;
			}
		}
	}
	VmPopOperand(&pTos,1);
	VM_EXIT_BREAK;
	VM_EXIT_BREAK;
}
