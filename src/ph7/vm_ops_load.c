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
 * OP_STORE_REF: body moved verbatim from the OP_STORE_REF arm of
 * VmByteCodeExecBody; arm-terminal breaks became VM_EXIT_BREAK.
 */
PH7_PRIVATE VmOpRc VmExecOpStoreRef(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr)
{
	ph7_value *pTos = pState->pTos;
	ph7_value *pStack = pState->pStack;
	VmInstr *aInstr = pState->aInstr;
	sxi32 pc = pState->pc;
	sxi32 rc;
	SXUNUSED(pInstr); SXUNUSED(pStack); SXUNUSED(aInstr); SXUNUSED(rc);
	 SyString sName = { 0 , 0 };
	 VmFrame *pFrameLocal;
	SyHashEntry *pEntry;
	sxu32 nIdx;
#ifdef UNTRUST
	if( pTos < pStack ){
		VM_EXIT_ABORT;
	}
#endif
	if( pInstr->iP1 & PH7_STOREREF_LISTSRC ){
		/* The marker names THIS destructuring's source or nothing: a source that
		 * IS a reference leaves no mark, and the previous one's must not survive
		 * it -- its slot may be free by now and handed to the very value this
		 * source refers to (a closure's static is), which then read as "no
		 * reference" and refused every `&` fetch out of it. */
		pVm->nListSrcNonRef = 0;
	}
	if( pInstr->iP2 == 1 ){
		/* Member reference target: `$o->p =& $x` / `self::$s =& $x`. The
		 * preceding OP_MEMBER (PH7_MEMBER_REF_TARGET) resolved the property slot
		 * and stashed it. Stack: [ ... , source, member-result(top) ]. Rebind the
		 * property's nIdx to alias the source variable's slot and pin that slot
		 * past its owning frame (like a use(&$x) capture) so neither frame
		 * teardown nor a later unset recycles it while the property aliases it. */
		ph7_value *pSrc = &pTos[-1];
		sxu32 nSrcIdx = pSrc->nIdx;
		VmClassAttr *pVmAttr = pVm->pRefTargetAttr;
		ph7_class_attr *pStAttr = pVm->pRefTargetStaticAttr;
		if( pSrc->iFlags & MEMOBJ_AUX_STROFFSET ){
			/* `$o->p =& $s[1]`: a string offset is not a slot (its index is the
			 * BASE STRING's), and php refuses the reference outright. Settle the
			 * stashed target state exactly as the success path does, then throw. */
			if( pVm->pRefTargetThis ){
				PH7_ClassInstanceUnref(pVm->pRefTargetThis);
			}
			pVm->pRefTargetAttr = 0;
			pVm->pRefTargetStaticAttr = 0;
			pVm->pRefTargetThis = 0;
			VmPopOperand(&pTos,1); /* the member result */
			rc = VmThrowFromVm(&(*pVm),"Error","Cannot create references to/from string offsets",
				sizeof("Cannot create references to/from string offsets")-1);
			if( rc == SXERR_ABORT ){ VM_EXIT_ABORT; }
			PH7_THROW_ROUTE_MIDEXPR(rc)
		}
		if( nSrcIdx == SXU32_HIGH ){
			/* No slot behind the SOURCE (`$o->p =& f()`, `C::$s =& f()`). php makes a
			 * fresh reference holding the value and binds the property to THAT; PHL
			 * refused the bind with `Reference operator require a variable not a
			 * constant as it's right operand` and left the property untouched. A
			 * source WRITTEN as a call takes php's notice with it. */
			ph7_value *pFresh;
			if( pVmAttr || pStAttr ){
				/* …only when there IS a property to bind it to: with no resolved
				 * target the bind is a no-op and the slot would never be pinned. */
				if( pInstr->iP1 & PH7_STOREREF_CALLSRC ){
					PH7_VmThrowError(&(*pVm),0,PH7_CTX_NOTICE,
						"Only variables should be assigned by reference");
				}
				pFresh = PH7_ReserveMemObj(&(*pVm));
				if( pFresh ){
					nSrcIdx = pFresh->nIdx;
					PH7_MemObjStore(pSrc,pFresh);
					pSrc->nIdx = nSrcIdx;
				}
			}
		}
		if( nSrcIdx != SXU32_HIGH && (pVmAttr || pStAttr)
		 && (pVmAttr ? pVmAttr->nIdx : pStAttr->nIdx) != nSrcIdx
		 && PH7_VM_STORE_FILTERED(pVm,pVmAttr ? pVmAttr->nIdx : pStAttr->nIdx) ){
			/* php checks the VARIABLE against a typed property as the reference is
			 * made: coerced in place where the mode allows (`"123"` becomes int 123
			 * in the variable itself), refused as an assignment would be otherwise,
			 * and then nothing is bound. A static property is checked the same way. */
			ph7_value *pSrcVal = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nSrcIdx);
			VmClassAttr *pTgt = pVmAttr;
			VmClassAttr sStTgt;
			sxi32 rcT;
			if( pTgt == 0 ){
				/* a static's own enforcement entry, or -- when it gave that away to
				 * a slot another property already filters -- a stand-in for it */
				SyHashEntry *pStE = SyHashGet(&pVm->hTypedSlot,(const void *)&pStAttr->nIdx,sizeof(sxu32));
				if( pStE && pStE->pUserData && ((VmClassAttr *)pStE->pUserData)->pAttr == pStAttr ){
					pTgt = (VmClassAttr *)pStE->pUserData;
				}else{
					SyZero(&sStTgt,sizeof(sStTgt));
					sStTgt.pAttr = pStAttr;
					sStTgt.nIdx = pStAttr->nIdx;
					PH7_VmAttrSetClass(&sStTgt,pStAttr->pDeclClass);
					pTgt = &sStTgt;
				}
			}
			rcT = pSrcVal ? VmEnforcePropertyTypeOnRefBind(&(*pVm),pTgt,nSrcIdx,pSrcVal) : SXRET_OK;
			if( rcT != SXRET_OK ){
				if( pVm->pRefTargetThis ){
					PH7_ClassInstanceUnref(pVm->pRefTargetThis);
				}
				pVm->pRefTargetAttr = 0;
				pVm->pRefTargetStaticAttr = 0;
				pVm->pRefTargetThis = 0;
				VmPopOperand(&pTos,1); /* the member result */
				if( rcT == PH7_ABORT ){ VM_EXIT_ABORT; }
				PH7_THROW_ROUTE_MIDEXPR(rcT)
			}
		}
		if( nSrcIdx != SXU32_HIGH ){
			/* The operand's copy of the source is a second hold php does not have
			 * (its operand IS the variable): a destructor the bind runs that writes
			 * the property must free what it overwrites right there. The value is
			 * read back from the slot below. */
			PH7_MemObjRelease(pSrc);
		}
		if( nSrcIdx == SXU32_HIGH ){
			/* Reservation failed: nothing to bind to. */
		}else if( pVmAttr ){
			PH7_VmBindAttrRef(&(*pVm),pVmAttr,nSrcIdx);
		}else if( pStAttr ){
			sxu32 nOldIdx = pStAttr->nIdx;
			if( nOldIdx != nSrcIdx ){
				/* Give the previous target back, exactly as the instance arm above does.
				 * A permanent pin was left on every slot the property had ever named, so
				 * each of them stayed a REFERENCE for the rest of the script — which an
				 * ordinary array COPY then shared (`$d = $a; $d[0] = 99;` wrote through
				 * to `$a[0]`, silently), since "is this element a reference" is answered
				 * by who still holds it. */
				sxi32 bWasBound = (pStAttr->iFlags & (PH7_CLASS_ATTR_REFBOUND|PH7_CLASS_ATTR_REFSRCPIN)) != 0;
				VmClassAttr *pStSlot = 0;
				if( PH7_VM_STORE_FILTERED(pVm,nOldIdx) ){
					/* the static's enforcement entry, on its own slot or on the
					 * reference it was bound to before (VM_CLASS_ATTR_REFTYPED) */
					SyHashEntry *pSlotE = SyHashGet(&pVm->hTypedSlot,(const void *)&nOldIdx,sizeof(sxu32));
					if( pSlotE && pSlotE->pUserData
					 && ((VmClassAttr *)pSlotE->pUserData)->pAttr == pStAttr ){
						pStSlot = (VmClassAttr *)pSlotE->pUserData;
					}
				}
				if( pStSlot ){
					/* it leaves the slot with the property; the key is its own nIdx,
					 * so it is dropped before that changes */
					PH7_VmStoreFilterDrop(&(*pVm),pStAttr,nOldIdx);
				}
				/* Bind first, then give the old slot back: its value's destructor
				 * may write the static, which must reach the new reference. */
				pStAttr->nIdx = nSrcIdx;
				pStAttr->iFlags |= PH7_CLASS_ATTR_REFBOUND;
				pStAttr->iFlags &= ~PH7_CLASS_ATTR_REFSRCPIN;
				VmPinMemObjSlotCounted(&(*pVm),nSrcIdx);
				if( pStSlot ){
					/* php's typed reference: a write through the variable it was bound
					 * to is checked as one through the property ("Cannot assign string
					 * to reference held by property C::$n"), as PH7_VmBindAttrRef does
					 * for an instance. A slot another property already filters keeps
					 * that one, and this entry is given back. */
					pStSlot->nIdx = nSrcIdx;
					pStSlot->iState &= ~(VM_CLASS_ATTR_UNINIT|VM_CLASS_ATTR_REFSRCPIN);
					if( !PH7_VM_STORE_FILTERED(pVm,nSrcIdx)
					 && PH7_VmStoreFilterRegister(&(*pVm),pStSlot) == SXRET_OK ){
						pStSlot->iState |= VM_CLASS_ATTR_REFTYPED;
					}else{
						SyMemBackendPoolFree(&pVm->sAllocator,pStSlot);
					}
				}
				if( bWasBound ){
					VmUnpinMemObjSlot(&(*pVm),nOldIdx);
				}else{
					/* The static's own (unshared) slot. */
					PH7_VmUnsetMemObj(&(*pVm),nOldIdx,TRUE);
				}
			}
		}
		if( pVm->pRefTargetThis ){
			PH7_ClassInstanceUnref(pVm->pRefTargetThis);
		}
		pVm->pRefTargetAttr = 0;
		pVm->pRefTargetStaticAttr = 0;
		pVm->pRefTargetThis = 0;
		/* Pop the member-result; leave the source as the expression value -- read
		 * again from the slot now bound: releasing the property's OLD value can run
		 * a destructor that writes the property, which writes that very slot. */
		VmPopOperand(&pTos,1);
		if( nSrcIdx != SXU32_HIGH ){
			ph7_value *pBound = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nSrcIdx);
			if( pBound && pBound != pTos ){
				PH7_MemObjStore(pBound,pTos);
				pTos->nIdx = nSrcIdx;
			}
		}
		VM_EXIT_BREAK;
	}
	if( pInstr->p3 == 0 ){
		char *zName;
		/* Take the variable name from the Next on the stack */
		if( (pTos->iFlags & MEMOBJ_STRING) == 0 ){
			/* Force a string cast */
			PH7_MemObjToString(pTos);
		}
		if( SyBlobLength(&pTos->sBlob) > 0 ){
			zName = SyMemBackendStrDup(&pVm->sAllocator,
				(const char *)SyBlobData(&pTos->sBlob),SyBlobLength(&pTos->sBlob));
			if( zName ){
				SyStringInitFromBuf(&sName,zName,SyBlobLength(&pTos->sBlob));
			}
		}
		PH7_MemObjRelease(pTos);
		pTos--;
	}else{
		SyStringInitFromBuf(&sName,pInstr->p3,SyStrlen((const char *)pInstr->p3));
	}
	if( pTos->iFlags & MEMOBJ_AUX_STROFFSET ){
		/* php: a string OFFSET cannot be either end of a reference. The value read
		 * out of a string still carries the BASE VARIABLE's slot, so binding it
		 * aliased the whole string and a later write through the reference REPLACED
		 * it ($s = "abc"; $r = &$s[1]; $r = "Z"; left $s === "Z"). Same Error the
		 * by-ref ARGUMENT path raises for f($s[1]). */
		rc = VmThrowFromVm(&(*pVm),"Error","Cannot create references to/from string offsets",
			sizeof("Cannot create references to/from string offsets")-1);
		PH7_MemObjRelease(pTos);
		MemObjSetType(pTos,MEMOBJ_NULL);
		pTos->nIdx = SXU32_HIGH;
		if( rc == SXERR_ABORT ){ VM_EXIT_ABORT; }
		PH7_THROW_ROUTE_MIDEXPR(rc)
	}
	nIdx = pTos->nIdx;
	if( PH7_VmGuardedObjectByCopy(&(*pVm),nIdx) ){
		/* a readonly or set-guarded property's object binds as a copy (see the helper) */
		nIdx = SXU32_HIGH;
		pTos->nIdx = SXU32_HIGH;
	}
	{
		/* `$r = &$o->p` on a property no write may reach: php refuses the BIND,
		 * because the alias would let a later write through $r reach the property
		 * with nothing in the way. PHL bound it, so `$r = 99` afterwards rewrote a
		 * readonly property and a DatePeriod's recurrence count alike. */
		sxi32 rcNw = PH7_VmCheckIndirectModify(&(*pVm),nIdx);
		if( rcNw != SXRET_OK ){
			PH7_MemObjRelease(pTos);
			MemObjSetType(pTos,MEMOBJ_NULL);
			pTos->nIdx = SXU32_HIGH;
			if( pInstr->p3 == 0 && sName.zString ){
				SyMemBackendFree(&pVm->sAllocator,(void *)sName.zString);
			}
			if( rcNw == PH7_ABORT ){ VM_EXIT_ABORT; }
			PH7_THROW_ROUTE_MIDEXPR(rcNw)
		}
	}
	if(nIdx == SXU32_HIGH ){
		{
			/* No slot behind the source. php binds a FRESH variable holding the value
			 * — whatever its type — and the only thing it ever says about it is the
			 * notice below, so PHL's `Reference operator require a variable not a
			 * constant as it's right operand` fired on every scalar: `$r =& f()`,
			 * `$r =& f()[0]` and `$r =& mk()->p` all refused the bind and left $r
			 * undefined too. (Object/array/resource sources already took this path.)
			 * A source WRITTEN as a call is php's `Only variables should be assigned
			 * by reference`, raised when the callee did not return by reference —
			 * the compiler marked it, since a temporary the call was only the BASE of
			 * (`f()[0]`) is silent. */
			ph7_value *pObj;
			if( (pInstr->iP1 & PH7_STOREREF_CALLSRC)
			 && (pTos->iFlags & (MEMOBJ_AUX_NATIVEPROP|MEMOBJ_AUX_REFRET)) == 0 ){
				PH7_VmThrowError(&(*pVm),0,PH7_CTX_NOTICE,
					"Only variables should be assigned by reference");
			}
			/* Extract the desired variable and if not available dynamically create it */
			pObj = VmExtractMemObj(&(*pVm),&sName,FALSE,TRUE);
			if( pObj == 0 ){
				VmErrorFormat(&(*pVm),PH7_CTX_ERR,
					"Fatal, PH7 engine is running out of memory while loading variable '%z'",&sName);
				VM_EXIT_ABORT;
			}
			/* Perform the store operation */
			PH7_MemObjStore(pTos,pObj);
			pTos->nIdx = pObj->nIdx;
			if( (pInstr->iP1 & PH7_STOREREF_LISTSRC)
			 && (pTos->iFlags & (MEMOBJ_AUX_NATIVEPROP|MEMOBJ_AUX_REFRET)) == 0 ){
				pVm->nListSrcNonRef = pObj->nIdx + 1;
			}
		}
	}else if( sName.nByte > 0){
		if( (pTos->iFlags & MEMOBJ_HASHMAP) && (pVm->pGlobal == (ph7_hashmap *)pTos->x.pOther) ){
			/* php 8.1's non-catchable fatal (compile-time there) */
			PH7_VmThrowError(&(*pVm),0,PH7_CTX_ERR,"Cannot acquire reference to $GLOBALS");
			PH7_VmFatalHalt(pVm);
			VM_EXIT_ABORT;
		}else{
			pFrameLocal = pVm->pFrame;
			pFrameLocal = VmSkipExceptionFrames(pFrameLocal);
			/* Query the local frame */
			pEntry = SyHashGet(&pFrameLocal->hVar,(const void *)sName.zString,sName.nByte);
			if( pEntry ){
				/* php RE-BINDS a name that already exists (`$y = 2; $y = &$x;`, and the
				 * `$r = &$a[$k]` idiom from the second loop step on) — the old binding
				 * goes, its value with it if nothing else holds it. The operand's copy
				 * of the source goes first: php's operand IS the variable, so a
				 * destructor the rebind runs frees what it overwrites right there. */
				PH7_MemObjRelease(pTos);
				PH7_VmRebindVarSlot(&(*pVm),pFrameLocal,pEntry,sName.zString,sName.nByte,nIdx);
				{
					/* The rebind released the name's OLD value, which can run its
					 * destructor -- and one that writes the variable writes the slot
					 * just bound (`$GLOBALS['a'] = null` nulls $tmp too). php's
					 * `$a = &$tmp` answers the VARIABLE, read after all that: take
					 * the expression's value from the slot again. */
					ph7_value *pBound = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nIdx);
					if( pBound && pBound != pTos ){
						PH7_MemObjStore(pBound,pTos);
						pTos->nIdx = nIdx;
					}
				}
				if( pInstr->p3 == 0 && sName.zString ){
					/* The name was duplicated for a symbol-table key this rebind does
					 * not need — the entry keeps the key it was created with. */
					SyMemBackendFree(&pVm->sAllocator,(void *)sName.zString);
				}
			}else{
				rc = SyHashInsert(&pFrameLocal->hVar,(const void *)sName.zString,sName.nByte,SX_INT_TO_PTR(nIdx));
				/* Installing a name is a rebind too, for a frame that may still
				 * remember where the name USED to live -- the same reason
				 * PH7_VmBindVarSlot flushes on its own insert branch. */
				VmVarMemoFlush(pFrameLocal);
				if( pFrameLocal->pParent == 0 ){
					/* Insert in the $GLOBALS array */
					VmHashmapRefInsert(pVm->pGlobal,sName.zString,sName.nByte,nIdx);
				}
				if( rc == SXRET_OK ){
					PH7_VmRefObjInstall(&(*pVm),nIdx,SyHashLastEntry(&pFrameLocal->hVar),0,0);
				}
			}
		}
	}
	VM_EXIT_BREAK;
	VM_EXIT_BREAK;
}

/* LOAD_IDX's own iP2 context codes (they do NOT line up with PH7_MEMBER_*).
 * The two UNSET codes live in ph7int.h: the property opcode has to recognize an
 * unset-subscript BASE, which is an indirect modification of what the base holds. */
#define VM_IDX_CTX_ISSET 4
#define VM_IDX_CTX_EMPTY 6
/*
 * php rejects an OBJECT or an ARRAY used as an array offset, naming the offending
 * type the way get_debug_type() does — the CLASS name for an object, "array" for
 * an array — and wording the failure by context:
 *
 *   read/write   Cannot access offset of type Foo on array
 *   isset/empty  Cannot access offset of type Foo in isset or empty
 *   unset        Cannot unset offset of type Foo on array
 *
 * A RESOURCE is deliberately absent: php does not reject it, it warns
 * ("Resource ID#N used as offset, casting to integer (N)") and uses the id as an
 * integer key. PH7_VmOffsetResourceWarn() below handles that half.
 *
 * Returns TRUE and fills pMsg when the key must be rejected. iCtx is the
 * instruction's iP2 (any value other than the isset/unset/empty codes reads as
 * an access).
 */
static int VmOffsetTypeRejected(ph7_vm *pVm,ph7_value *pKey,int iCtx,SyBlob *pMsg)
{
	const char *zType;
	SyString *pClass = 0;
	if( pKey == 0 ){
		return FALSE;
	}
	if( pKey->iFlags & MEMOBJ_OBJ ){
		ph7_class_instance *pInst = (ph7_class_instance *)pKey->x.pOther;
		if( pInst && pInst->pClass ){
			/* the display name: php formats the identity with %s, which stops at
			 * an anonymous class's NUL ("class@anonymous") */
			pClass = &pInst->pClass->sDisp;
		}
		zType = "object";
	}else if( pKey->iFlags & MEMOBJ_HASHMAP ){
		zType = "array";
	}else{
		return FALSE;
	}
	SyBlobInit(pMsg,&pVm->sAllocator);
	if( VM_IDX_IS_UNSET(iCtx) ){
		SyBlobAppend(pMsg,"Cannot unset offset of type ",sizeof("Cannot unset offset of type ")-1);
	}else{
		SyBlobAppend(pMsg,"Cannot access offset of type ",sizeof("Cannot access offset of type ")-1);
	}
	if( pClass ){
		SyBlobAppend(pMsg,pClass->zString,pClass->nByte);
	}else{
		SyBlobAppend(pMsg,zType,(sxu32)SyStrlen(zType));
	}
	if( iCtx == VM_IDX_CTX_ISSET || iCtx == VM_IDX_CTX_EMPTY ){
		SyBlobAppend(pMsg," in isset or empty",sizeof(" in isset or empty")-1);
	}else{
		SyBlobAppend(pMsg," on array",sizeof(" on array")-1);
	}
	return TRUE;
}
/*
 * php reads a FLOAT array key with zend_dval_to_lval_safe, the operators' rule:
 * out of the int range it is the cast WARNING and the wrapped int (INF is 0,
 * 1e20 is 7766279631452241920) -- the key is rewritten to that int here -- and
 * only a float that fits and is not integral, or NaN, is the deprecation the
 * scope policy refuses. Answers TRUE for that lossy case.
 */
PH7_PRIVATE int PH7_VmFloatKeyLossy(ph7_vm *pVm,ph7_value *pKey)
{
#ifndef PH7_OMIT_FLOATING_POINT
	double r;
	SXUNUSED(pVm); /* the warning goes to the key's own VM */
	if( pKey == 0 || (pKey->iFlags & MEMOBJ_REAL) == 0 ){
		return FALSE;
	}
	r = (double)pKey->rVal;
	if( r != r ){
		PH7_MemObjWarnIntCast(pKey);
		return TRUE;
	}
	if( !PH7_RealFitsInt64(r) ){
		PH7_MemObjWarnIntCast(pKey);
		PH7_MemObjToInteger(pKey);
		return FALSE;
	}
	return r != (double)(sxi64)r;
#else
	SXUNUSED(pVm);
	SXUNUSED(pKey);
	return FALSE;
#endif
}
/*
 * php's other half of the offset-type rules: a RESOURCE offset is accepted, with
 * `Warning: Resource ID#N used as offset, casting to integer (N)`, and the key
 * becomes that integer. Rewrites pKey in place so the normal integer-key path
 * takes over.
 */
PH7_PRIVATE void PH7_VmOffsetResourceWarn(ph7_vm *pVm,ph7_value *pKey)
{
	sxu32 nId;
	if( pKey == 0 || (pKey->iFlags & MEMOBJ_RES) == 0 ){
		return;
	}
	nId = PH7_VmResourceId(pVm,pKey->x.pOther);
	VmErrorFormat(&(*pVm),PH7_CTX_WARNING,
		"Resource ID#%u used as offset, casting to integer (%u)",nId,nId);
	PH7_MemObjRelease(pKey);
	pKey->x.iVal = (sxi64)nId;
	MemObjSetType(pKey,MEMOBJ_INT);
}
/*
 * php DEPRECATES (it does not reject) a NULL array offset, then normalizes it to
 * the empty-string key "": `$a[null]`, `$a[$undef]` and `[null => v]` all warn
 * `Using null as an array offset is deprecated, use an empty string instead` and
 * then read/write the "" slot. Emit that E_DEPRECATED notice and return TRUE so
 * the caller falls through to the ordinary lookup/insert, which already casts
 * NULL->"" (HashmapLookup / HashmapInsert). A LOSSY-FLOAT offset stays a rejected
 * TypeError: PHL deliberately targets php's NON-deprecated surface for the
 * float->int truncation (VmRejectFloatOperand policy), so only the null case
 * is coerced here. Returns FALSE (no notice) for a non-null key.
 */
PH7_PRIVATE int PH7_VmNullOffsetDeprecate(ph7_vm *pVm,ph7_value *pKey)
{
	if( pKey == 0 || (pKey->iFlags & MEMOBJ_NULL) == 0 ){
		return FALSE;
	}
	PH7_VmThrowError(&(*pVm),0,E_DEPRECATED,
		"Using null as an array offset is deprecated, use an empty string instead");
	return TRUE;
}
/*
 * The three rules above, applied to a BUILTIN's key argument.
 *
 * php's array_key_exists() does not run a `string|int` ZPP row on its $key — it
 * hands the value to the same offset machinery `$a[$key]` uses, so the two agree
 * on every type: an object or an array is the catchable
 * `Cannot access offset of type X on array`, a RESOURCE warns and becomes its
 * integer id, `null` deprecates and reads the "" key, and a bool/float/numeric
 * string folds the way any subscript folds. PHL's builtin had its own narrower
 * check and therefore its own answers — a `string|int` TypeError for the two
 * cases php ACCEPTS (null, lossy float) and a silent `false` for the three php
 * REJECTS or coerces (object, array, resource). The object case was the worst of
 * them: a __toString() object was stringified and could answer TRUE for a key
 * php refuses to look up at all.
 *
 * The same rules are what php applies wherever a key arrives as a VALUE rather
 * than as a subscript — a Traversable's `key()` collected by iterator_to_array()
 * or cached by CachingIterator, and array_column()'s `$index_key` COLUMN — so the
 * rail is shared by all of them. A door that skips it keys the array by the
 * string CAST instead, which is a key php never writes (`"Array"`, `"Object"`,
 * `"Resource id #N"`) and, for an object, a key php refuses outright.
 *
 * iWording picks which of php's sentences the caller reports (PH7_ARRAYKEY_*).
 * php words the illegal-type rejection by DOOR: the compiled array_key_exists() call
 * its compiler folds into ZEND_ARRAY_KEY_EXISTS answers the engine's offset Error,
 * and every real call -- the key_exists alias, a name in a variable, array_map, a
 * first-class callable -- the ZPP `…(): Argument #1 ($key) must be a valid array
 * offset type` (see PH7_CTX_CALL_FOLDED); the
 * null-key DEPRECATION names array_key_exists() for BOTH of those spellings and is
 * the engine's own `Using null as an array offset is deprecated` everywhere else.
 *
 * pKey is rewritten in place (resource -> int), so callers pass a private copy,
 * not the caller's own argument slot. Returns SXRET_OK when the key is usable, or
 * the status of the TypeError thrown.
 */
PH7_PRIVATE sxi32 PH7_VmArrayKeyArg(ph7_context *pCtx,ph7_value *pKey,int iWording)
{
	ph7_vm *pVm = pCtx->pVm;
	SyBlob sMsg;
	if( VmOffsetTypeRejected(pVm,pKey,0,&sMsg) ){
		sxi32 rc;
		if( iWording == PH7_ARRAYKEY_ZPP ){
			SyBlobRelease(&sMsg);
			return PH7_VmThrowException(pCtx,"TypeError",
				"%s(): Argument #1 ($key) must be a valid array offset type",
				ph7_function_name(pCtx));
		}
		rc = PH7_VmThrowException(pCtx,"TypeError","%.*s",
			(int)SyBlobLength(&sMsg),(const char *)SyBlobData(&sMsg));
		SyBlobRelease(&sMsg);
		return rc;
	}
	PH7_VmOffsetResourceWarn(pVm,pKey);
	if( PH7_VmFloatKeyLossy(pVm,pKey) ){
		/* php DEPRECATES the lossy float and truncates; PHL rejects it, here as
		 * everywhere else (the scope policy) — and with the SAME message `$a[5.7]` gives, so
		 * the builtin and the subscript stay one rule. */
		return PH7_VmThrowException(pCtx,"TypeError",
			"Cannot access offset of type float on array");
	}
	if( pKey->iFlags & MEMOBJ_NULL ){
		if( iWording == PH7_ARRAYKEY_OFFSET ){
			PH7_VmNullOffsetDeprecate(pVm,pKey);
		}else{
			/* php names the parameter here rather than "an array offset"; the effect
			 * is the engine's — the lookup below reads the "" key. */
			PH7_VmThrowError(pVm,0,E_DEPRECATED,
				"Using null as the key parameter for array_key_exists() is deprecated, "
				"use an empty string instead");
		}
	}
	return SXRET_OK;
}
/*
 * An explicit key of an array LITERAL, checked as php's ADD_ARRAY_ELEMENT checks
 * it when the pair is inserted: an object or an array is the TypeError, a
 * resource warns and becomes its id, null deprecates and becomes "", a lossy
 * float is the scope policy's TypeError (php deprecates it). pKey is rewritten
 * in place so the insert that follows has nothing left to say. Answers SXRET_OK,
 * or the status of the throw (PH7_EXCEPTION / PH7_ABORT).
 */
PH7_PRIVATE sxi32 PH7_VmArrayLiteralKey(ph7_vm *pVm,ph7_value *pKey)
{
	SyBlob sMsg;
	if( pKey->iFlags & MEMOBJ_AUX_NOKEY ){
		return SXRET_OK;
	}
	if( VmOffsetTypeRejected(&(*pVm),pKey,0,&sMsg) ){
		return VmThrowBuiltinError(&(*pVm),"TypeError",sizeof("TypeError")-1,&sMsg)
			== PH7_ABORT ? PH7_ABORT : PH7_EXCEPTION;
	}
	PH7_VmOffsetResourceWarn(&(*pVm),pKey);
	if( pKey->iFlags & MEMOBJ_NULL ){
		PH7_VmNullOffsetDeprecate(&(*pVm),pKey);
		PH7_MemObjToString(pKey);
	}else if( PH7_VmFloatKeyLossy(&(*pVm),pKey) ){
		const char *zErr = "Cannot access offset of type float on array";
		SyBlobInit(&sMsg,&pVm->sAllocator);
		SyBlobAppend(&sMsg,zErr,(sxu32)SyStrlen(zErr));
		return VmThrowBuiltinError(&(*pVm),"TypeError",sizeof("TypeError")-1,&sMsg)
			== PH7_ABORT ? PH7_ABORT : PH7_EXCEPTION;
	}
	return SXRET_OK;
}
/*
 * Does this string START with an integer php's is_numeric_string would answer
 * IS_LONG for? Returns 0 when it does not — no digits at all ("", "-", "p"), a
 * FLOAT-shaped prefix ("1.5", ".5", "1.", "1e2", "1E2x") or a run that overflows
 * a signed 64-bit int ("9223372036854775808") — 1 when it does and only optional
 * trailing WHITESPACE follows (" 12 ", "+12", "007"), and 2 when it does but
 * trailing DATA follows ("12abc", "0x1", "1e", "1 x"), which is php's
 * `Illegal string offset` warning. *piVal receives the integer for 1 and 2.
 *
 * php reaches the same three answers through is_numeric_string_ex(allow_errors=1)
 * plus its IS_LONG/IS_DOUBLE verdict: a fraction or a well-formed exponent makes
 * the verdict IS_DOUBLE, which a string offset refuses, while a bare 'e' is just
 * trailing data.
 */
static int VmStringOffsetInt(const char *zIn,sxu32 nByte,sxi64 *piVal)
{
	const char *z = zIn, *zEnd = &zIn[nByte], *zDigit;
	sxu64 uVal = 0, uLimit;
	int isNeg = 0, nDigit, i;
	while( z < zEnd && (unsigned char)z[0] < 0xc0 && SyisSpace(z[0]) ){
		z++;
	}
	if( z < zEnd && (z[0] == '+' || z[0] == '-') ){
		isNeg = z[0] == '-';
		z++;
	}
	zDigit = z;
	while( z < zEnd && (unsigned char)z[0] < 0xc0 && SyisDigit(z[0]) ){
		z++;
	}
	nDigit = (int)(z - zDigit);
	if( nDigit < 1 ){
		return 0;
	}
	if( z < zEnd && z[0] == '.' ){
		/* "1." and "1.5" alike: php reads a double from here. */
		return 0;
	}
	if( z < zEnd && (z[0] == 'e' || z[0] == 'E') ){
		const char *zExp = &z[1];
		if( zExp < zEnd && (zExp[0] == '+' || zExp[0] == '-') ){
			zExp++;
		}
		if( zExp < zEnd && (unsigned char)zExp[0] < 0xc0 && SyisDigit(zExp[0]) ){
			return 0;
		}
	}
	/* Accumulate unsigned so PHP_INT_MIN's magnitude (2^63) is representable —
	 * "-9223372036854775808" is a legal offset, "9223372036854775808" is not. */
	while( nDigit > 1 && zDigit[0] == '0' ){
		zDigit++; nDigit--;
	}
	uLimit = isNeg ? (sxu64)SXI64_HIGH + 1 : (sxu64)SXI64_HIGH;
	if( nDigit > 19 ){
		return 0;
	}
	for( i = 0 ; i < nDigit ; ++i ){
		sxu64 d = (sxu64)(zDigit[i] - '0');
		if( uVal > (uLimit - d)/10 ){
			return 0;
		}
		uVal = uVal*10 + d;
	}
	*piVal = isNeg ? (sxi64)(~uVal + 1) : (sxi64)uVal;
	while( z < zEnd && (unsigned char)z[0] < 0xc0 && SyisSpace(z[0]) ){
		z++;
	}
	return z == zEnd ? 1 : 2;
}
/*
 * php's offset rules for a STRING container (zend_check_string_offset, and the
 * isset/empty arm of ZEND_ISSET_ISEMPTY_DIM_OBJ). They are NOT the array rules,
 * and PHL applied none of them: every offset went through an int cast, so
 * `$s[""]`, `$s["-"]` and `$s["p"]` all answered `$s[0]` — a silent wrong answer
 * on code php refuses to run. php's table:
 *
 *   int                     the offset
 *   null / bool / float     Warning: String offset cast occurred, then cast
 *   integer-shaped string   the offset (leading/trailing space and '+' allowed)
 *   int-then-garbage string Warning: Illegal string offset "12abc", then 12
 *   any other string        TypeError: Cannot access offset of type string on string
 *   array/object/resource   TypeError, naming the type (an object's CLASS)
 *
 * isset()/empty() raise NOTHING and answer "not set" for every shape the read
 * path would reject OR warn about: `isset($s["0x1"])` is false even though
 * reading it warns and yields `$s[0]`. A `??` fetch sits BETWEEN that and a real
 * read — it suppresses the not-set diagnostics but still warns about the offset
 * SHAPE and still reads it. iLevel selects which of the three (VM_STROFF_LOUD /
 * _COALESCE / _ISSET).
 */
PH7_PRIVATE int VmStringOffsetResolve(ph7_vm *pVm,ph7_value *pIdx,int iLevel,sxi64 *piOfft,SyBlob *pMsg)
{
	if( (pIdx->iFlags & MEMOBJ_INT) != 0 && (pIdx->iFlags & MEMOBJ_REAL) == 0 ){
		*piOfft = pIdx->x.iVal;
		return VM_STROFF_OK;
	}
	if( pIdx->iFlags & MEMOBJ_STRING ){
		int eInt = VmStringOffsetInt((const char *)SyBlobData(&pIdx->sBlob),
			SyBlobLength(&pIdx->sBlob),piOfft);
		if( eInt == 1 ){
			return VM_STROFF_OK;
		}
		if( eInt == 2 && iLevel != VM_STROFF_ISSET ){
			/* int-then-garbage. This is the one diagnostic a `??` fetch keeps:
			 * `$s["1x"] ?? "d"` warns and answers $s[1] (PHL called it "not set"
			 * and answered the default — a wrong VALUE, not just a missing
			 * warning). Only isset()/empty() — and the intermediate step of an
			 * unset chain, which php keeps quiet about the shape — stay silent. */
			if( iLevel != VM_STROFF_UNSETBASE ){
				SyString sKey;
				SyStringInitFromBuf(&sKey,SyBlobData(&pIdx->sBlob),SyBlobLength(&pIdx->sBlob));
				VmErrorFormat(&(*pVm),PH7_CTX_WARNING,"Illegal string offset \"%z\"",&sKey);
			}
			return VM_STROFF_OK;
		}
		if( iLevel != VM_STROFF_LOUD && iLevel != VM_STROFF_UNSETBASE ){
			return VM_STROFF_MISS;
		}
	}else if( (pIdx->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_OBJ|MEMOBJ_RES)) == 0 ){
		/* null / bool / float: php casts, but says so in a real read or write —
		 * and in the intermediate step of an unset chain, which reads the offset
		 * to hand it on (`unset($s[1.5][0])` warns about the cast). */
		if( iLevel == VM_STROFF_LOUD || iLevel == VM_STROFF_UNSETBASE ){
			PH7_VmThrowError(&(*pVm),0,PH7_CTX_WARNING,"String offset cast occurred");
		}
		PH7_MemObjToInteger(pIdx);
		*piOfft = pIdx->x.iVal;
		return VM_STROFF_OK;
	}else if( iLevel == VM_STROFF_ISSET ){
		/* An array/object/resource offset is "not set" for isset()/empty() — but a
		 * `??` fetch RAISES for it (probed: `$s[[]] ?? "d"` is the TypeError while
		 * `isset($s[[]])` is false), so only the fully-quiet level answers MISS. */
		return VM_STROFF_MISS;
	}
	{
		char zBuf[128];
		SyBlobInit(pMsg,&pVm->sAllocator);
		SyBlobFormat(pMsg,"Cannot access offset of type %s on string",
			VmValueGivenName(pIdx,zBuf,sizeof(zBuf)));
	}
	return VM_STROFF_REJECT;
}
/*
 * `$a[] =& v` on an array whose next index is already taken: php's fetch of the
 * new element throws ("Cannot add element to the array as the next element is
 * already occupied") before the bind can say anything about its source.
 */
static int VmAppendSlotTaken(ph7_hashmap *pMap)
{
	ph7_value sKey;
	int bTaken;
	if( pMap->iNextIdx != SXI64_HIGH ){
		return 0;
	}
	PH7_MemObjInitFromInt(pMap->pVm,&sKey,SXI64_HIGH);
	bTaken = PH7_HashmapLookup(pMap,&sKey,0) == SXRET_OK;
	PH7_MemObjRelease(&sKey);
	return bTaken;
}
/*
 * OP_STORE_IDX_REF: body moved verbatim from the OP_STORE_IDX_REF arm of
 * VmByteCodeExecBody; arm-terminal breaks became VM_EXIT_BREAK.
 */
static VmOpRc VmExecOpStoreIdxRefBody(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr)
{
	ph7_value *pTos = pState->pTos;
	ph7_value *pStack = pState->pStack;
	VmInstr *aInstr = pState->aInstr;
	sxi32 pc = pState->pc;
	sxi32 rc;
	SXUNUSED(pInstr); SXUNUSED(pStack); SXUNUSED(aInstr); SXUNUSED(rc);
	ph7_hashmap *pMap = 0; /* cc  warning */
	ph7_value *pKey;
	sxu32 nIdx;
	int bNullDepDone = 0;
	if( pInstr->iOp == PH7_OP_STORE_IDX ){
		/* A plain-variable value the compiler left unread (OP_LOAD iP2 = 5): php
		 * reads it here, after the subscript -- and after the null-offset
		 * deprecation an array's null key raises, which is therefore raised
		 * first and not again at the insert. */
		ph7_value *pCont = (pInstr->iP1 & 1) ? pTos - 1 : pTos;
		ph7_value *pVal = pCont - 1;
		if( pVal >= pStack && (pVal->iFlags & MEMOBJ_AUX_DEFERRED) ){
			sxi32 rcDef = SXRET_OK;
			if( (pInstr->iP1 & 1) && (pTos->iFlags & MEMOBJ_NULL)
			 && (pCont->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_NULL)) ){
				sxi32 nBrc = pVm->nBoundaryRc;
				const void *pResume = (const void *)pVm->pResumeFrame;
				PH7_VmNullOffsetDeprecate(&(*pVm),pTos);
				bNullDepDone = 1;
				if( PH7_VmClassLookupRaised(&(*pVm),nBrc,pResume) ){
					/* the error handler threw: php's store stops there, the value
					 * never read and nothing written */
					rcDef = pVm->nBoundaryRc;
					if( rcDef != nBrc && rcDef != 0 ){
						pVm->nBoundaryRc = nBrc;
					}else{
						rcDef = PH7_EXCEPTION;
					}
					pVal->iFlags &= ~MEMOBJ_AUX_DEFERRED;
					pVal->x.pOther = 0;
				}
			}
			if( rcDef == SXRET_OK ){
				/* An error handler that throws on the value's `Undefined variable`
				 * does not stop php's store: the warning leaves NULL, the element is
				 * written, and the exception leaves the opcode after it. Fence it. */
				sxi32 nBrcIn = pVm->nBoundaryRc;
				sxu32 nFenceIn = pVm->nThrowFence;
				ph7_class_instance *pExcIn = pVm->pFencedExc;
				pVm->pFencedExc = 0;
				pVm->nThrowFence = SySetUsed(&pVm->aException) + 1;
				rcDef = PH7_VmResolveDeferredArgs(&(*pVm),pVal,pVal + 1,0,0,0,0,1,0);
				pVm->nThrowFence = nFenceIn;
				if( pVm->pFencedExc ){
					if( pVm->nBoundaryRc == PH7_ABORT && nBrcIn != PH7_ABORT ){
						PH7_ClassInstanceUnref(pVm->pFencedExc);
						rcDef = PH7_ABORT;
					}else{
						/* held for the store (pHeldStoreExc): a throw of its own takes
						 * it as its previous, else the wrapper raises it after */
						pVm->nBoundaryRc = nBrcIn; /* nothing was caught in place */
						if( pVm->pHeldStoreExc ){
							PH7_ClassInstanceUnref(pVm->pHeldStoreExc);
						}
						pVm->pHeldStoreExc = pVm->pFencedExc;
						PH7_MemObjRelease(pVal);
						MemObjSetType(pVal,MEMOBJ_NULL);
						pVal->iFlags &= ~MEMOBJ_AUX_DEFERRED;
						pVal->nIdx = SXU32_HIGH;
						rcDef = SXRET_OK;
					}
				}
				pVm->pFencedExc = pExcIn;
			}
			if( rcDef != SXRET_OK ){
				if( rcDef == PH7_ABORT || rcDef == SXERR_ABORT ){
					VM_EXIT_ABORT;
				}
				if( pInstr->iP1 & 1 ){
					PH7_MemObjRelease(pTos);
					pTos--;
				}
				VmPopOperand(&pTos,1);
				rc = rcDef;
				PH7_THROW_ROUTE_MIDEXPR(rc)
			}
		}
	}
	if( pInstr->iP1 & 1 ){
		/* Key is next on stack (bit 1 is PH7_STOREREF_CALLSRC, not a key) */
		pKey = pTos;
		pTos--;
	}else{
		pKey = 0;
	}
		/* php DEPRECATES a null / lossy-float write subscript (then normalizes "" /
		 * truncates); it does not reject either. A null key — by-VALUE (`$a[$k]=v`)
		 * OR by-REF (`$a[$k]=&$x`) — deprecates + coerces to the "" key: the notice is
		 * emitted DOWN AT THE INSERT (below), not here, so a null/false container that
		 * auto-vivifies (`$x=null; $x[null]=v`) gets it too (the base is not yet a
		 * hashmap at this point), and PH7_HashmapInsert / HashmapInsertByRef both cast
		 * NULL->"". A lossy-FLOAT subscript stays a loud TypeError in BOTH forms (the
		 * recorded non-deprecated-surface policy). */
		if( pKey && (pTos->iFlags & MEMOBJ_HASHMAP) ){
			SyBlob sTypeMsg;
			/* An object/array key is php's TypeError; a resource key warns and
			 * becomes its integer id. Both used to be stringified silently. */
			if( VmOffsetTypeRejected(&(*pVm),pKey,0,&sTypeMsg) ){
				sxi32 rcSc;
				PH7_MemObjRelease(pKey);
				VmPopOperand(&pTos,1);
				rcSc = VmThrowBuiltinError(&(*pVm),"TypeError",sizeof("TypeError")-1,&sTypeMsg);
				if( rcSc == SXERR_ABORT ){ VM_EXIT_ABORT; }
				rc = rcSc;
				PH7_THROW_ROUTE_MIDEXPR(rc)
			}
			PH7_VmOffsetResourceWarn(&(*pVm),pKey);
			if( PH7_VmFloatKeyLossy(&(*pVm),pKey) ){
				sxi32 rcSc;
				const char *zErr = "Cannot access offset of type float on array";
				PH7_MemObjRelease(pKey);
				VmPopOperand(&pTos,1);
				rcSc = VmThrowFromVm(&(*pVm),"TypeError",zErr,(sxu32)SyStrlen(zErr));
				if( rcSc == SXERR_ABORT ){ VM_EXIT_ABORT; }
				rc = rcSc;
				PH7_THROW_ROUTE_MIDEXPR(rc)
			}
		}
	if( pTos->iFlags & MEMOBJ_AUX_STROFFSET ){
		/* The CONTAINER is a string offset: `$s[0][1] = 'x'`, `$s[0][] = 'x'`,
		 * `$a['k'][0][1] = 'x'`. php refuses to reach inside one — `Cannot use string
		 * offset as an array`, the same refusal the fetch path raises — and this is
		 * where the outermost level of an ordinary assignment arrives, its LOAD_IDX
		 * folded into the store. The character read out of the string still carries
		 * the BASE STRING's slot, so the write landed ON the base: `$s = 'ab';
		 * $s[0][1] = 'x';` left `$s === 'ax'`, in silence. */
		sxi32 rcSo;
		if( pKey ){
			PH7_MemObjRelease(pKey);
		}
		VmPopOperand(&pTos,1);
		rcSo = VmThrowFromVm(&(*pVm),"Error","Cannot use string offset as an array",
			sizeof("Cannot use string offset as an array")-1);
		if( rcSo == SXERR_ABORT ){ VM_EXIT_ABORT; }
		rc = rcSo;
		PH7_THROW_ROUTE_MIDEXPR(rc)
	}
	nIdx = pTos->nIdx;
	{
		/* ArrayAccess::offsetSet dispatch.
		 * Container may be on the stack as MEMOBJ_OBJ, or referenced via
		 * the backing variable slot at nIdx. */
		ph7_class_instance *pInst = 0;
		if( pTos->iFlags & MEMOBJ_OBJ ){
			pInst = (ph7_class_instance *)pTos->x.pOther;
		}else if( nIdx != SXU32_HIGH ){
			ph7_value *pBacking = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nIdx);
			if( pBacking && (pBacking->iFlags & MEMOBJ_OBJ) ){
				pInst = (ph7_class_instance *)pBacking->x.pOther;
			}
		}
		if( pInst ){
			ph7_class *pArrayAccess = pVm->pArrayAccessClass;
			if( pArrayAccess && PH7_VmInstanceOf(pInst->pClass,pArrayAccess) ){
				ph7_class_method *pMeth;
				ph7_value sNullKey;
				ph7_value *apArg[2];
				if( pInstr->iOp == PH7_OP_STORE_IDX_REF ){
					pMeth = PH7_ClassExtractMethod(pInst->pClass,"offsetGet",sizeof("offsetGet")-1);
					if( pKey == 0 && pMeth && (pMeth->sFunc.iFlags & VM_FUNC_NATIVE) ){
						/* `$o[] =& $x`: php's fetch has nothing to hand back. WeakMap and
						 * SplFixedArray refuse the append outright; ArrayObject answers
						 * no element, which is the notice and then the bind's Error.
						 * No accessor runs. */
						const char *zNoAppend = PH7_SplAppendRefusal(&(*pVm),pInst,"offsetGet");
						if( zNoAppend == 0 && PH7_VmDimFetchWritable(pInst->pClass) ){
							VmErrorFormat(&(*pVm),PH7_CTX_NOTICE,
								"Indirect modification of overloaded element of %z has no effect",
								&pInst->pClass->sDisp);
							zNoAppend = "Cannot assign by reference to an array dimension of an object";
						}
						if( zNoAppend ){
							VmPopOperand(&pTos,2); /* container + value */
							rc = VmThrowFromVm(pVm,"Error",zNoAppend,(sxu32)SyStrlen(zNoAppend));
							if( rc == SXERR_ABORT ){ VM_EXIT_ABORT; }
							PH7_THROW_ROUTE_MIDEXPR(rc)
						}
					}
					if( pMeth && (pMeth->sFunc.iFlags & VM_FUNC_NATIVE)
					 && PH7_VmDimFetchWritable(pInst->pClass)
					 && PH7_SplDimBindRef(&(*pVm),pInst,pKey,pTos[-1].nIdx) ){
						/* ArrayObject, ArrayIterator, WeakMap: php's W fetch answers the
						 * store's own element, and the reference binds to it. */
						if( pKey ){ PH7_MemObjRelease(pKey); }
						VmPopOperand(&pTos,1); /* the container; the value is the result */
						VM_EXIT_BREAK;
					}
					if( pMeth ){
						/* `$o[k] =& $x` on any other ArrayAccess: php fetches the
						 * dimension for WRITING, which is offsetGet (NULL for `$o[]`);
						 * an answer that is neither a reference nor an object draws
						 * the indirect-modification notice, and the bind is then
						 * refused with a catchable Error. PHL raised a non-fatal
						 * message in other words and carried on -- for the SPL
						 * containers that keep php's standard handler (SplFixedArray,
						 * SplDoublyLinkedList, SplObjectStorage) as for userland. */
						ph7_value sGot;
						const char *zRef = "Cannot assign by reference to an array dimension of an object";
						PH7_MemObjInit(&(*pVm),&sGot);
						if( pKey == 0 ){
							PH7_MemObjInit(&(*pVm),&sNullKey);
						}
						apArg[0] = pKey ? pKey : &sNullKey;
						pInst->iRef++;
						PH7_VmCallDimAccessor(&(*pVm),pInst,pMeth,&sGot,1,apArg);
						PH7_ClassInstanceUnref(pInst);
						if( pKey ){ PH7_MemObjRelease(pKey); }else{ PH7_MemObjRelease(&sNullKey); }
						VmPopOperand(&pTos,2); /* container + value */
						if( pVm->nBoundaryRc != 0 ){
							/* offsetGet threw: that is the answer */
							PH7_MemObjRelease(&sGot);
							VM_EXIT_BREAK;
						}
						if( (pMeth->sFunc.iFlags & VM_FUNC_REF_RETURN) == 0
						 && (sGot.iFlags & MEMOBJ_OBJ) == 0 ){
							VmErrorFormat(&(*pVm),PH7_CTX_NOTICE,
								"Indirect modification of overloaded element of %z has no effect",
								&pInst->pClass->sDisp);
						}
						PH7_MemObjRelease(&sGot);
						rc = VmThrowFromVm(pVm,"Error",zRef,(sxu32)SyStrlen(zRef));
						if( rc == SXERR_ABORT ){ VM_EXIT_ABORT; }
						PH7_THROW_ROUTE_MIDEXPR(rc)
					}
					PH7_VmThrowError(&(*pVm),0,PH7_CTX_ERR,
						"Cannot assign by reference to overloaded object");
					if( pKey ){ PH7_MemObjRelease(pKey); }
					VmPopOperand(&pTos,2); /* container + value */
					VM_EXIT_BREAK;
				}
				if( pKey == 0 ){
					/* `$o[] = v` where the class's own handler refuses an append */
					const char *zNoAppend = PH7_SplAppendRefusal(&(*pVm),pInst,"offsetSet");
					if( zNoAppend ){
						VmPopOperand(&pTos,2); /* container + value */
						rc = VmThrowFromVm(pVm,"Error",zNoAppend,(sxu32)SyStrlen(zNoAppend));
						if( rc == SXERR_ABORT ){ VM_EXIT_ABORT; }
						PH7_THROW_ROUTE_MIDEXPR(rc)
					}
				}
				pMeth = PH7_ClassExtractMethod(pInst->pClass,
					"offsetSet",sizeof("offsetSet")-1);
				/* Pop container; pTos now points to the value. The slot may have held
				 * the object's LAST reference -- a temporary offsetGet() answered, as in
				 * `$o[0]['k'] = v` over a proxy -- so the call keeps one of its own. */
				pInst->iRef++;
				VmPopOperand(&pTos,1);
				if( pKey == 0 ){
					PH7_MemObjInit(&(*pVm),&sNullKey);
					apArg[0] = &sNullKey;
				}else{
					apArg[0] = pKey;
				}
				apArg[1] = pTos;
				if( pMeth ){
					PH7_VmCallDimAccessor(&(*pVm),pInst,pMeth,0,2,apArg);
				}
				PH7_ClassInstanceUnref(pInst);
				if( pKey ){
					PH7_MemObjRelease(pKey);
				}else{
					PH7_MemObjRelease(&sNullKey);
				}
				/* The VALUE stays on the stack: a store IS an expression and its
				 * result is what was assigned, which is why `$x = ($c[$k] = 42)`
				 * and `return $this[$k] = 42;` are 42 in php even when offsetSet
				 * stored something else. This arm popped it, so the expression it
				 * belongs to read a slot the stack no longer owned -- `var_dump($c[$k]
				 * = 5)` printed garbage for a native ArrayAccess and SEGFAULTED for a
				 * user one. The ordinary hashmap store below pops only the container,
				 * for exactly this reason. */
				VM_EXIT_BREAK;
			}
			/* Object without ArrayAccess, but with a dimension handler that
			 * really STORES: php's SimpleXMLElement writes an attribute for
			 * `$x['a'] = '1'` and appends an element for `$x->kid[] = 'v'`,
			 * through a write_dimension it has instead of the interface. The
			 * handler is offered the write before the refusal below, and takes
			 * it or leaves it -- DOMNodeList and PDORow leave it. */
			if( pInstr->iOp == PH7_OP_STORE_IDX_REF
			 && PH7_ClassHasNativeDim(pInst->pClass) ){
				/* php words a by-reference store into a class whose OWN handler
				 * answers dimensions differently from one that answers none:
				 * `Cannot assign by reference to an array dimension of an object`
				 * rather than `Cannot use object of type C as array`, which stays
				 * the answer for a plain object. (An ArrayAccess class has its own
				 * third sentence, raised above.) */
				const char *zRef = "Cannot assign by reference to an array dimension of an object";
				rc = VmThrowFromVm(pVm,"Error",zRef,(sxu32)SyStrlen(zRef));
				if( pKey ){ PH7_MemObjRelease(pKey); }
				VmPopOperand(&pTos,2);
				if( rc == SXERR_ABORT ){ VM_EXIT_ABORT; }
				PH7_THROW_ROUTE_MIDEXPR(rc)
			}
			if( pInstr->iOp != PH7_OP_STORE_IDX_REF ){
				PH7_NativeDimCtx sDim;
				/* The stack is [value, container]; the container is popped only
				 * once the handler has taken the write, so the refusal below
				 * still sees both operands. */
				if( PH7_ClassNativeDimStore(pInst,
					pKey == 0 ? PH7_NATIVE_DIM_APPEND : PH7_NATIVE_DIM_WRITE,
					pKey,pTos - 1,&sDim) ){
					if( pKey ){ PH7_MemObjRelease(pKey); }
					if( sDim.zThrowClass ){
						/* The refusal takes BOTH operands, like the ordinary one
						 * below: the store never happened, so its value is not the
						 * expression's result. */
						VmPopOperand(&pTos,2);
						rc = VmThrowFromVm(pVm,sDim.zThrowClass,sDim.zThrowMsg,
							(sxu32)SyStrlen(sDim.zThrowMsg));
						if( rc == SXERR_ABORT ){ VM_EXIT_ABORT; }
						PH7_THROW_ROUTE_MIDEXPR(rc)
					}
					VmPopOperand(&pTos,1);
					/* The VALUE stays on the stack: a store IS an expression. */
					VM_EXIT_BREAK;
				}
			}
			/* Otherwise: PHP throws a fatal Error rather
			 * than silently coercing the object into a hashmap (which is
			 * what the legacy PH7 fall-through would do via MemObjToHashmap
			 * a few lines below). Match PHP -- and let a class whose READ
			 * handler answers word its own refusal, which is how php's
			 * PDORow says `Cannot write to PDORow offset` and, for the
			 * keyless spelling, `Cannot append to PDORow offset`. */
			{
				char zMsg[256];
				sxu32 nMsg = PH7_ClassNativeDimRefusal(pInst,
					pKey == 0 ? PH7_NATIVE_DIM_APPEND : PH7_NATIVE_DIM_WRITE,
					zMsg,sizeof(zMsg));
				rc = VmThrowFromVm(pVm,"Error",zMsg,nMsg);
				if( pKey ){ PH7_MemObjRelease(pKey); }
				VmPopOperand(&pTos,2); /* container + value */
				if( rc == SXERR_ABORT ){ VM_EXIT_ABORT; }
				PH7_THROW_ROUTE_MIDEXPR(rc)
			}
		}
	}
	if( pTos->iFlags & MEMOBJ_HASHMAP ){
		/* Hashmap already loaded on stack — COW separate the backing variable.
		 * The stack holds a temporary ref (from LOAD), so undo it before
		 * checking true sharing count, then re-add after separation. */
		if( nIdx != SXU32_HIGH ){
			ph7_value *pBacking = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nIdx);
			if( pBacking && (pBacking->iFlags & MEMOBJ_HASHMAP) ){
				ph7_hashmap *pCur = (ph7_hashmap *)pTos->x.pOther;
				/* Only adjust refcount / perform COW if the backing variable
				 * is still sharing the same hashmap instance. This mirrors
				 * the guard used by PH7_OP_LOAD_IDX and avoids corrupting
				 * refcounts if the backing array was already separated. */
				if( pBacking->x.pOther == (void *)pCur ){
					pCur->iRef--;  /* Undo stack ref to reveal true sharing count */
					pMap = PH7_HashmapCowSeparate(&(*pVm),pBacking);
					pMap->iRef++;  /* Re-add stack ref */
					pTos->x.pOther = pMap;
				}else{
					/* Backing variable no longer points at pCur: skip COW here
					 * and operate on the hashmap currently on the stack. */
					pMap = pCur;
				}
			}else{
				pMap = (ph7_hashmap *)pTos->x.pOther;
			}
		}else{
			/* No slot behind it: a TEMPORARY (`f()[0] = 1` on an array f() returned by
			 * value). It may share its map with whatever it was copied from -- the
			 * property, static or variable the callee returned -- and the write must
			 * not reach that: separate the temporary's own copy, which dies with it. */
			if( pTos->iFlags & (MEMOBJ_AUX_REFRET|MEMOBJ_AUX_NATIVEPROP) ){
				/* ...unless it IS the array somebody handed out by reference (a
				 * `&offsetGet()`, a native handler's element): that one is written */
				pMap = (ph7_hashmap *)pTos->x.pOther;
			}else{
				pMap = PH7_HashmapCowSeparate(&(*pVm),pTos);
			}
		}
		if( pMap->iRef < 2 ){
			/* TICKET 1433-48: Prevent garbage collection during insertion.
			 * This inflation is safe with COW: VmPopOperand below will call
			 * PH7_HashmapUnref, bringing iRef back down. Between here and there,
			 * no code checks iRef for COW decisions. */
			pMap->iRef = 2;
		}
	}else{
		ph7_value *pObj;
		pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nIdx);
		if( pObj == 0 ){
			/* No slot behind the container: this is a write THROUGH a TEMPORARY
			 * (`f()[0] = 5`, `f()[0][1] = 5`). php still screens the base's TYPE the
			 * same way it does for a variable — writing an index into an int, a
			 * float, a resource or a bool is its catchable "Cannot use a scalar value
			 * as an array" — and only the value it writes is discarded with the
			 * temporary. PHL skipped the screen along with the write, so the whole
			 * statement ran in silence. A NULL base keeps php's silence: the array it
			 * vivifies into dies with the temporary, and so does an offset written
			 * into a temporary STRING. */
			if( (pTos->iFlags & (MEMOBJ_INT|MEMOBJ_REAL|MEMOBJ_RES|MEMOBJ_BOOL)) != 0 ){
				sxi32 rcSc;
				if( pKey ){
					PH7_MemObjRelease(pKey);
				}
				VmPopOperand(&pTos,1);
				rcSc = VmThrowFromVm(&(*pVm),"Error","Cannot use a scalar value as an array",
					sizeof("Cannot use a scalar value as an array")-1);
				if( rcSc == SXERR_ABORT ){ VM_EXIT_ABORT; }
				rc = rcSc;
				PH7_THROW_ROUTE_MIDEXPR(rc)
			}
			if( pKey ){
			  PH7_MemObjRelease(pKey);
			}
			VmPopOperand(&pTos,1);
			VM_EXIT_BREAK;
		}
		/* Phase#1: Load the array */
		if( (pObj->iFlags & MEMOBJ_STRING) && (pInstr->iOp != PH7_OP_STORE_IDX_REF) ){
			VmPopOperand(&pTos,1);
			if( pKey == 0 ){
				/* `$s[] = 'x'` on a STRING: php raises the catchable Error
				 * "[] operator not supported for strings" and leaves the string
				 * untouched. PHL silently APPENDED, so code that meant to build
				 * an array from a variable holding a string quietly produced a
				 * longer string instead of failing — a wrong answer, not a
				 * missing diagnostic. */
				SyBlob sErrMsg;
				SyBlobInit(&sErrMsg,&pVm->sAllocator);
				SyBlobAppend(&sErrMsg,"[] operator not supported for strings",
					sizeof("[] operator not supported for strings")-1);
				VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"Error",sizeof("Error")-1,&sErrMsg));
				VM_EXIT_BREAK;
			}else{
				sxi64 iOfft = 0;
				SyBlob sTypeMsg;
				/* php's offset rules run BEFORE the RHS is looked at: an offset it
				 * refuses is the TypeError alone. The RHS cast below used to happen
				 * first, so every rejected shape — and `$s[] = [1,2]` above — came
				 * with a spurious `Array to string conversion` in front of it. */
				if( VmStringOffsetResolve(&(*pVm),pKey,VM_STROFF_LOUD,&iOfft,&sTypeMsg) == VM_STROFF_REJECT ){
					sxi32 rcSc;
					PH7_MemObjRelease(pKey);
					rcSc = VmThrowBuiltinError(&(*pVm),"TypeError",sizeof("TypeError")-1,&sTypeMsg);
					if( rcSc == SXERR_ABORT ){ VM_EXIT_ABORT; }
					rc = rcSc;
					PH7_THROW_ROUTE_MIDEXPR(rc)
				}
				/* Force a string cast on the RHS (user-visible: an array warns
				 * "Array to string conversion" before the offset write, and a
				 * not-stringable object throws — the target string is untouched) */
				{
					sxi32 rcSv = PH7_MemObjToStringUV(pTos);
					if( rcSv != SXRET_OK ){
						PH7_MemObjRelease(pKey);
						PH7_DISPATCH_TOSTRING_RC(rcSv)
					}
				}
				if( VmStringOffsetWrite(&(*pVm),pObj,iOfft,pTos) != SXRET_OK ){
					sxi32 rcEm;
					PH7_MemObjRelease(pKey);
					rcEm = VmThrowFromVm(&(*pVm),"Error",
						"Cannot assign an empty string to a string offset",
						sizeof("Cannot assign an empty string to a string offset")-1);
					if( rcEm == SXERR_ABORT ){ VM_EXIT_ABORT; }
					rc = rcEm;
					PH7_THROW_ROUTE_MIDEXPR(rc)
				}
			}
			if( pKey ){
			  PH7_MemObjRelease(pKey);
			}
			VM_EXIT_BREAK;
		}else if( (pObj->iFlags & MEMOBJ_HASHMAP) == 0 ){
			/* php: only NULL and FALSE auto-vivify into an array. Writing an index into an
			 * int/float/resource/TRUE is a catchable Error -- PH7 quietly REPLACED the value
			 * with an array, destroying it ($x = 5; $x[0] = 1; left $x === [1]). */
			/* php auto-vivifies false into an array with an 8.1 DEPRECATION; PHL
			 * rejects any scalar base, false included (null still auto-vivifies). */
			int bScalar = (pObj->iFlags & (MEMOBJ_INT|MEMOBJ_REAL|MEMOBJ_RES|MEMOBJ_BOOL)) != 0;
			sxi32 rcAI = VmAutoInitArrayRefusedRef(&(*pVm),nIdx,pObj);
			if( rcAI != SXRET_OK ){
				/* (a reference a typed property holds: the array must fit its type) */
				if( pKey ){
					PH7_MemObjRelease(pKey);
				}
				VmPopOperand(&pTos,1);
				if( rcAI == PH7_ABORT ){ VM_EXIT_ABORT; }
				rc = rcAI;
				PH7_THROW_ROUTE_MIDEXPR(rc)
			}
			if( bScalar ){
				sxi32 rcSc;
				if( pKey ){
					PH7_MemObjRelease(pKey);
				}
				VmPopOperand(&pTos,1);
				rcSc = VmThrowFromVm(&(*pVm),"Error","Cannot use a scalar value as an array",
					sizeof("Cannot use a scalar value as an array")-1);
				if( rcSc == SXERR_ABORT ){ VM_EXIT_ABORT; }
				rc = rcSc;
				PH7_THROW_ROUTE_MIDEXPR(rc)
			}
			/* Force a hashmap cast  */
			rc = PH7_MemObjToHashmap(pObj);
			if( rc != SXRET_OK ){
				VmErrorFormat(&(*pVm),PH7_CTX_ERR,"Fatal, PH7 engine is running out of memory while creating a new array");
				VM_EXIT_ABORT;
			}
		}
		/* COW separate the backing variable before mutation */
		pMap = PH7_HashmapCowSeparate(&(*pVm),pObj);
	}
	VmPopOperand(&pTos,1);
	if( pKey && pMap ){
		/* The key screen above runs only on a base that is ALREADY an array. A null
		 * one has just become an empty array here -- php creates it before it looks
		 * at the key -- and an object or array key is then the same TypeError, not
		 * a silent "Object"/"Array" string key. */
		SyBlob sVivMsg;
		if( VmOffsetTypeRejected(&(*pVm),pKey,0,&sVivMsg) ){
			sxi32 rcViv;
			PH7_MemObjRelease(pKey);
			rcViv = VmThrowBuiltinError(&(*pVm),"TypeError",sizeof("TypeError")-1,&sVivMsg);
			if( rcViv == SXERR_ABORT ){ VM_EXIT_ABORT; }
			rc = rcViv;
			PH7_THROW_ROUTE_MIDEXPR(rc)
		}
	}
	/* Phase#2: Perform the insertion. A null key deprecates + normalizes to "" for
	 * BOTH the by-value and the by-ref store — emitted HERE, after a null/false
	 * container has auto-vivified to an array, so `$x[null]=v` and `$x[null]=&$y` on
	 * an undefined $x get the notice too (the top-of-handler check runs before
	 * vivification, when the base is not yet a hashmap). HashmapInsert /
	 * HashmapInsertByRef both then cast NULL->"". A null pKey==0 (an append, no key)
	 * is not a null OFFSET and is left alone. */
	if( pMap ){
		/* The deprecation runs the user's error handler, which can drop the array
		 * this store is about to write into (`$GLOBALS['a'] = null`). php's write
		 * then lands in an array nobody holds any more, and is lost with it: hold
		 * it across the call, and drop the store when the handler orphaned it. */
		pMap->iRef++;
	}
	if( !bNullDepDone ){
		PH7_VmNullOffsetDeprecate(&(*pVm),pKey);
	}
	if( pMap ){
		if( pMap->iRef == 1 ){
			PH7_HashmapUnref(pMap);
			if( pKey ){
				PH7_MemObjRelease(pKey);
			}
			VM_EXIT_BREAK;
		}
		pMap->iRef--;
	}
	if( pInstr->iOp == PH7_OP_STORE_IDX_REF
	 && (pInstr->iP1 & PH7_STOREREF_CALLSRC)
	 && (pTos->iFlags & MEMOBJ_AUX_STROFFSET) == 0
	 && pTos->nIdx == SXU32_HIGH
	 && !(pKey == 0 && pMap && VmAppendSlotTaken(pMap)) ){
		/* `$a[] =& f()` / `$a[$k] =& f()`: the source was written as a CALL and the
		 * callee did not return by reference, so php binds the value it answered and
		 * says so. Same notice the plain `$r =& f()` bind raises. */
		PH7_VmThrowError(&(*pVm),0,PH7_CTX_NOTICE,
			"Only variables should be assigned by reference");
	}
	if( pInstr->iOp == PH7_OP_STORE_IDX_REF && (pTos->iFlags & MEMOBJ_AUX_STROFFSET) ){
		/* `$a[] = &$s[1]`: the source is a string OFFSET, which php refuses to
		 * reference — and whose slot index is the BASE STRING's, so binding it
		 * aliased the whole string. Same Error the `=&` / by-ref-argument paths
		 * raise. The key is already popped; drop it and abandon the store. */
		sxi32 rcSc;
		if( pKey ){
			PH7_MemObjRelease(pKey);
		}
		rcSc = VmThrowFromVm(&(*pVm),"Error","Cannot create references to/from string offsets",
			sizeof("Cannot create references to/from string offsets")-1);
		if( rcSc == SXERR_ABORT ){ VM_EXIT_ABORT; }
		rc = rcSc;
		PH7_THROW_ROUTE_MIDEXPR(rc)
	}
	if( pInstr->iOp == PH7_OP_STORE_IDX_REF && pTos->nIdx != SXU32_HIGH ){
		if( pMap == pVm->pGlobal ){
			/* php 8.1: $GLOBALS['y'] =& $x binds the global $y to $x's
			 * slot; an append has no name to bind (catchable Error). */
			if( pKey == 0 ){
				rc = PH7_VmThrowGlobalsAppendError(&(*pVm));
			}else{
				if( (pKey->iFlags & MEMOBJ_STRING) == 0 ){
					PH7_MemObjToString(pKey);
				}
				rc = PH7_VmInstallGlobalVar(&(*pVm),
					(const char *)SyBlobData(&pKey->sBlob),SyBlobLength(&pKey->sBlob),
					0,pTos->nIdx);
			}
		}else{
			/* Insertion by reference */
			rc = PH7_HashmapInsertByRef(pMap,pKey,pTos->nIdx);
		}
	}else{
		if( pKey && SyHashTotalEntry(&pVm->hTypedSlot) > 0 ){
			/* An element that IS a typed property's slot (`$a[0] = &$o->i`): php
			 * enforces the declared type on this store as on `$o->i = v`, in the
			 * "reference held by property" sentence, and the assignment answers the
			 * coerced value. PHL wrote through it unchecked. */
			sxu32 nTypedSlot = 0;
			if( PH7_HashmapLookupSlot(pMap,pKey,&nTypedSlot) == SXRET_OK
			 && PH7_VM_STORE_FILTERED(pVm,nTypedSlot) ){
				sxi32 rcT = VmEnforcePropertyTypeOnStore(&(*pVm),nTypedSlot,pTos,
					VM_TYPED_STORE_VIA_REF);
				if( rcT != SXRET_OK ){
					PH7_MemObjRelease(pKey);
					PH7_DISPATCH_ENFORCE_RC(rcT)
				}
			}
		}
		rc = PH7_HashmapInsert(pMap,pKey,pTos);
	}
	if( pKey ){
		PH7_MemObjRelease(pKey);
	}
	/* An append onto the occupied saturated auto-index threw php's catchable
	 * Error (PH7_VmThrowArrayNextIndexError) — dispatch it like any other
	 * store-path throw. Plain failures (OOM) keep their existing routes. */
	PH7_DISPATCH_ENFORCE_RC(rc)
	VM_EXIT_BREAK;
	VM_EXIT_BREAK;
}
/*
 * STORE_IDX / STORE_IDX_REF. The body may hold back an exception the value read raised
 * (see the fence above); it is thrown here once the store has completed.
 */
PH7_PRIVATE VmOpRc VmExecOpStoreIdxRef(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr)
{
	VmOpRc rcOp = VmExecOpStoreIdxRefBody(&(*pVm),pState,pInstr);
	if( pVm->pHeldStoreExc ){
		/* still held: the store raised nothing of its own (a throw would have taken
		 * it as its previous, VmThrowException) */
		ph7_value *pTos = pState->pTos;
		ph7_value *pStack = pState->pStack;
		VmInstr *aInstr = pState->aInstr;
		sxi32 pc = pState->pc;
		sxi32 rc;
		ph7_class_instance *pHeld = pVm->pHeldStoreExc;
		SXUNUSED(pStack);
		pVm->pHeldStoreExc = 0;
		if( rcOp != VM_OP_NEXT ){
			PH7_ClassInstanceUnref(pHeld);
			return rcOp;
		}
		rc = PH7_VmThrowHeldInstance(&(*pVm),pHeld);
		if( rc == SXERR_ABORT ){
			VM_EXIT_ABORT;
		}
		PH7_THROW_ROUTE_MIDEXPR(rc)
	}
	return rcOp;
}

/*
 * OP_LOAD_CLOSURE: body moved verbatim from the OP_LOAD_CLOSURE arm of
 * VmByteCodeExecBody; arm-terminal breaks became VM_EXIT_BREAK.
 */
PH7_PRIVATE VmOpRc VmExecOpLoadClosure(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr)
{
	ph7_value *pTos = pState->pTos;
	ph7_value *pStack = pState->pStack;
	VmInstr *aInstr = pState->aInstr;
	sxi32 pc = pState->pc;
	sxi32 rc;
	SXUNUSED(pInstr); SXUNUSED(pStack); SXUNUSED(aInstr); SXUNUSED(rc);
	ph7_vm_func *pFunc = (ph7_vm_func *)pInstr->p3;
	/* The function whose name the Closure object will wrap: a fresh per-instantiation
	 * copy for a real closure (built below), or the shared lambda function itself for a
	 * plain anonymous function with no captured environment. */
	ph7_vm_func *pTarget = pFunc;
	/* A no-capture lambda declared inside a class method is not VM_FUNC_CLOSURE
	 * (its env is empty), yet php still binds the creation-site class as its scope
	 * so `self::`/private access inside the body works. Detect the enclosing class
	 * here and route such a lambda through the per-instance closure path (a global
	 * no-capture lambda peeks NULL and stays a shared function). */
	ph7_class *pLoadScope = (pFunc->iFlags & VM_FUNC_CLOSURE) ? 0 : PH7_VmPeekDeclaringClass(pVm);
	/* ...and so is one that declares `static` variables: each Closure object counts
	 * its own (two closures one factory returned do not share a counter), which only
	 * a per-instance copy can hold. */
	/* ...and so is EVERY anonymous function now, a plain lambda included: the
	 * Closure object names a copy of its own, so the declaration it came from is
	 * held only by copies and by the code declaring it, and can be given back
	 * when both are gone (a unit compiled again keeps no template it no longer
	 * needs: PH7_VmAnonTplUnitEnd). */
	(void)pLoadScope;
	{
		ph7_vm_func_closure_env *aEnv,*pEnv,sEnv;
		ph7_vm_func *pClosure;
		char *zName;
		sxu32 mLen;
		sxu32 n;
		/* Create a new VM function */
		pClosure = (ph7_vm_func *)SyMemBackendPoolAlloc(&pVm->sAllocator,sizeof(ph7_vm_func));
		/* Generate an unique closure name */
		zName = (char *)SyMemBackendAlloc(&pVm->sAllocator,sizeof("[closure_]")+64);
		if( pClosure == 0 || zName == 0){
			PH7_VmThrowError(pVm,0,E_ERROR,"Fatal: PH7 is running out of memory while creating closure environment");
			VM_EXIT_ABORT;
		}
		mLen = SyBufferFormat(zName,sizeof("[closure_]")+64,"[closure_%d]",pVm->closure_cnt++);
		while( SyHashGet(&pVm->hFunction,zName,mLen) != 0 && mLen < (sizeof("[closure_]")+60/* not 64 */) ){
			mLen = SyBufferFormat(zName,sizeof("[closure_]")+64,"[closure_%d]",pVm->closure_cnt++);
		}
		/* Zero the stucture */
		SyZero(pClosure,sizeof(ph7_vm_func));
		/* Perform a structure assignment on read-only items */
		pClosure->aArgs = pFunc->aArgs;
		pClosure->aByteCode = pFunc->aByteCode;
		/* the parts shared by struct copy are the template's: it stays while
		 * this copy does */
		pClosure->pTemplate = pFunc->pTemplate ? pFunc->pTemplate : pFunc;
		pClosure->pTemplate->nTplCopies++;
		/* Every closure an instantiation makes has statics of its OWN (php: two
		 * closures one factory returned count separately): the records are copied
		 * with their slot unset, so the first call into this copy initializes it.
		 * The initializer bytecode stays the declaration's. */
		SySetInit(&pClosure->aStatic,&pVm->sAllocator,sizeof(ph7_vm_func_static_var));
		{
			ph7_vm_func_static_var *aTpl = (ph7_vm_func_static_var *)SySetBasePtr(&pFunc->aStatic);
			sxu32 k;
			for( k = 0 ; k < SySetUsed(&pFunc->aStatic) ; ++k ){
				ph7_vm_func_static_var sOwn = aTpl[k];
				sOwn.nIdx = SXU32_HIGH;
				SySetPut(&pClosure->aStatic,(const void *)&sOwn);
			}
		}
		pClosure->iFlags = pFunc->iFlags;
		/* An in-class no-capture lambda routed here (pLoadScope set) must be a
		 * real closure so PH7_VmClassMemberAccess honors its pUserData scope. */
		pClosure->iFlags |= VM_FUNC_CLOSURE;
		pClosure->pUserData = pFunc->pUserData;
		pClosure->sSignature = pFunc->sSignature;
		pClosure->nReturnType = pFunc->nReturnType;
		pClosure->sReturnClass = pFunc->sReturnClass;
		pClosure->aReturnUnion = pFunc->aReturnUnion;
		pClosure->sReturnTypeName = pFunc->sReturnTypeName;
		pClosure->bStrictTypes = pFunc->bStrictTypes;
		pClosure->nMaxStack = pFunc->nMaxStack;
		/* The compiled-variable order belongs to the declaration: build it once on
		 * the template and share it, never per copy (VmOrderFrameLocals). */
		VmFuncCvOrder(pVm,pFunc);
		pClosure->aCvOrder = pFunc->aCvOrder;
		pClosure->nCvOrder = pFunc->nCvOrder;
		pClosure->bCvOrdered = pFunc->bCvOrdered;
		if( pClosure->pUserData == 0 ){
			/* Stamp the creation-site class scope (see PH7_VmPeekDeclaringClass):
			 * a closure made in a method — or in another closure, whose own stamp
			 * the peek reads — resolves self::/parent:: against it like php. */
			pClosure->pUserData = (void *)PH7_VmPeekDeclaringClass(pVm);
		}
		/* Capture the creation-site late-static-binding class so `static::` inside
		 * the closure body resolves like php (the "called class", which may differ
		 * from the declaring scope stamped above — e.g. a closure made in an
		 * inherited method). A closure made outside any class captures NULL. */
		pClosure->pLsbClass = (void *)PH7_VmPeekTopClass(pVm);
		/* Reflection descriptor fields (getDocComment/getAttributes/getStartLine/
		 * getEndLine/getFileName read the INSTANTIATED copy via $__fn) */
		pClosure->aAttrs = pFunc->aAttrs;
		pClosure->sDoc = pFunc->sDoc;
		pClosure->sFile = pFunc->sFile;
		pClosure->nLine = pFunc->nLine;
		pClosure->nEndLine = pFunc->nEndLine;
		/* php's visible `{closure:...}` name is a property of the DECLARATION, so every
		 * per-instantiation copy answers the same one (php has a single op_array here). */
		pClosure->sClosureName = pFunc->sClosureName;
		pClosure->sClosureScope = pFunc->sClosureScope;
		SyStringInitFromBuf(&pClosure->sName,zName,mLen);
		/* Register the closure */
		PH7_VmInstallUserFunction(pVm,pClosure,0);
		/* Set up closure environment */
		SySetInit(&pClosure->aClosureEnv,&pVm->sAllocator,sizeof(ph7_vm_func_closure_env));
		aEnv = (ph7_vm_func_closure_env *)SySetBasePtr(&pFunc->aClosureEnv);
		for( n = 0 ; n < SySetUsed(&pFunc->aClosureEnv) ; ++n ){
			ph7_value *pValue;
			pEnv = &aEnv[n];
			sEnv.sName  = pEnv->sName;
			sEnv.iFlags = pEnv->iFlags;
			sEnv.nLine = pEnv->nLine;
			sEnv.nIdx = SXU32_HIGH;
			PH7_MemObjInit(pVm,&sEnv.sValue);
			if( (sEnv.iFlags & (VM_FUNC_ARG_BY_REF|VM_FUNC_ARG_IGNORE)) == VM_FUNC_ARG_BY_REF
			 && !(SyStringLength(&sEnv.sName) == sizeof("this")-1
				&& SyMemcmp(SyStringData(&sEnv.sName),"this",sizeof("this")-1) == 0) ){
				/* Capture by reference: bind the env entry to the variable's
				 * memory slot — creating a fresh null variable when missing,
				 * as php does (`use (&$f)` before $f is assigned) — and pin
				 * the slot past the creating frame's teardown so the closure
				 * can outlive its birth scope. The call-time env install
				 * aliases the name to this slot instead of copying a value. */
				pValue = VmExtractMemObj(pVm,&sEnv.sName,FALSE,TRUE);
				if( pValue ){
					sEnv.nIdx = pValue->nIdx;
					/* A COUNTED pin: the closure holds the slot only while it lives
					 * (VmFreeRuntimeClosure gives it back), as php's reference does. */
					VmPinMemObjSlotCounted(pVm,pValue->nIdx);
				}
			}else{
				/* Standard pass by value */
				pValue = VmExtractMemObj(pVm,&sEnv.sName,FALSE,FALSE);
				if( pValue ){
					/* Copy imported value */
					PH7_MemObjStore(pValue,&sEnv.sValue);
				}else if( (sEnv.iFlags & (VM_FUNC_ARG_BY_REF|VM_FUNC_ARG_IGNORE)) == 0
					&& !(SyStringLength(&sEnv.sName) == sizeof("this")-1
						&& SyMemcmp(SyStringData(&sEnv.sName),"this",sizeof("this")-1) == 0) ){
					if( pFunc->iFlags & VM_FUNC_ARROW ){
						/* An arrow function auto-captures free variables by value, but
						 * php does NOT capture one that is UNDEFINED at creation: the
						 * isolated body scope then simply has no such variable, so a
						 * read of it there raises the normal "Undefined variable"
						 * warning (and reflection's getClosureUsedVariables omits it).
						 * Skip installing the capture so the body READ — not the
						 * creation — warns, matching php. (A later assignment to the
						 * outer variable does not retro-capture: arrow scope is
						 * isolated.) An explicit by-value use() instead warns here and
						 * binds NULL, handled just below. */
						pClosure->nCapSkipped++;
						continue;
					}
					/* php reads a by-value `use ($q)` capture AT CLOSURE CREATION and
					 * warns when the variable is undefined there (the by-ref form
					 * `use (&$q)` above stays silent — it creates the binding). The
					 * auto-injected $this (VM_FUNC_ARG_IGNORE) never warns. The
					 * capture still proceeds as NULL, as php does. php attributes the
					 * warning to the capture's own line (which can differ from the
					 * OP_LOAD_CLOSURE instruction line when the use-clause wraps), so
					 * borrow the recorded line for the emission and restore it. */
					sxu32 nSavedLine = pVm->nCurLine;
					if( sEnv.nLine ){
						pVm->nCurLine = sEnv.nLine;
					}
					VmErrorFormat(pVm,PH7_CTX_WARNING,"Undefined variable $%z",&sEnv.sName);
					pVm->nCurLine = nSavedLine;
				}
			}
			/* Insert the imported variable */
			SySetPut(&pClosure->aClosureEnv,(const void *)&sEnv);
		}
		pTarget = pClosure;
	}
	/* Wrap the target function in a Closure object and push it. Its captured environment
	 * (incl. any `$this`) stays in pTarget->aClosureEnv and is delivered by the normal call
	 * path when the closure is dispatched by name. */
	pTos++;
	{
		ph7_class_instance *pCloObj = VmCreateClosure(pVm, &pTarget->sName, 0, 0);
		if( pCloObj ){
			/* The instance is born holding ONE reference and this stack slot is what
			 * holds it -- the same handover OP_NEW makes. Taking a second one here
			 * meant no Closure object ever reached zero: every closure expression a
			 * program evaluated leaked its object, its three slots and (through the
			 * object) the per-instantiation function body behind it. */
			pTos->x.pOther = pCloObj;
			MemObjSetType(pTos, MEMOBJ_OBJ);
		}else{
			/* OOM fallback: the name string is still a usable callable. */
			PH7_MemObjStringAppend(pTos, pTarget->sName.zString, pTarget->sName.nByte);
		}
	}
	VM_EXIT_BREAK;
	VM_EXIT_BREAK;
}


/*
 * TRUE when this LOAD_IDX feeds a `??`: the coalesce test is the very next
 * instruction. php evaluates the whole left operand of `??` in isset-context,
 * so the access must stay SILENT and, when it misses, must yield NULL — an
 * out-of-range string offset that yielded "" instead made `$s[99] ?? $d`
 * evaluate to "" rather than $d, a wrong answer rather than a stray notice.
 */
static int VmIdxFeedsCoalesce(const VmInstr *pInstr)
{
	return (pInstr+1)->iOp == PH7_OP_NULLC || (pInstr+1)->iOp == PH7_OP_NULLC_JMP;
}
/*
 * php's string-offset STORE, shared by `$s[i] = v` (OP_STORE_IDX) and
 * `$s[i] ??= v` (OP_NULLC_STORE — `??=` is not an assign-op, so php performs a
 * real offset write there): resolve iRawOfft against the string's CURRENT length
 * (a negative offset counts back from the end and, when it still lands before the
 * start, warns `Illegal string offset` and writes NOTHING), refuse an EMPTY
 * replacement, warn when more than one byte was handed over, PAD WITH SPACES up
 * to the offset, then write the first byte.
 *
 * pVal must ALREADY be a string: that coercion is user-visible (it warns for an
 * array, throws for a not-stringable object) and stays with the callers, which
 * are the only places that can route a throw. Answers SXRET_OK when the store
 * happened or was skipped, and SXERR_INVALID for php's `Cannot assign an empty
 * string to a string offset` Error — raised by the caller for the same reason.
 */
PH7_PRIVATE sxi32 VmStringOffsetWrite(ph7_vm *pVm,ph7_value *pStr,sxi64 iRawOfft,ph7_value *pVal)
{
	sxi64 nLen = (sxi64)SyBlobLength(&pStr->sBlob);
	sxi64 iOfft = iRawOfft;
	const char *zVal;
	if( iOfft < 0 ){
		/* php 7.1: a negative offset writes back from the end. */
		iOfft += nLen;
		if( iOfft < 0 ){
			VmErrorFormat(&(*pVm),PH7_CTX_WARNING,"Illegal string offset %qd",iRawOfft);
			/* nothing was written, and the assignment's value is null */
			PH7_MemObjRelease(pVal);
			return SXRET_OK;
		}
	}
	if( SyBlobLength(&pVal->sBlob) < 1 ){
		/* php refuses to write NOTHING into an offset — `$s[2] = ""`, and the
		 * `= null` / `= false` that stringify to "" — where PHL silently ignored
		 * the store. */
		return SXERR_INVALID;
	}
	if( SyBlobLength(&pVal->sBlob) > 1 ){
		VmErrorFormat(&(*pVm),PH7_CTX_WARNING,
			"Only the first byte will be assigned to the string offset");
		/* ...and the assignment's VALUE is the byte that was written: `$b = $s[3] =
		 * 'xyz'` gives $b "x", and a chained `$s[3] = $s[5] = 'xyz'` warns once.
		 * pVal is the caller's string-coerced temporary. */
		pVal->sBlob.nByte = 1;
	}
	zVal = (const char *)SyBlobData(&pVal->sBlob);
	if( iOfft >= nLen ){
		/* php PADS WITH SPACES up to the offset. PH7 simply appended the byte, so
		 * "abc" with [6]="Z" became "abcZ" rather than "abc   Z" -- a silently
		 * wrong string. */
		sxi64 nPad;
		for( nPad = nLen ; nPad < iOfft ; ++nPad ){
			SyBlobAppend(&pStr->sBlob," ",sizeof(char));
		}
		SyBlobAppend(&pStr->sBlob,(const void *)zVal,sizeof(char));
	}else{
		char *zData = (char *)SyBlobData(&pStr->sBlob);
		zData[iOfft] = zVal[0];
	}
	return SXRET_OK;
}
/*
 * Does this LOAD_IDX feed a `??=` (rather than a plain `??`)? The compiler emits
 * the LHS peek, then OP_NULLC_JMP, then the RHS, then OP_NULLC_STORE — so the
 * NULLC_JMP right after is what distinguishes the assigning form, whose store
 * still has to happen when the peek answers null.
 */
static int VmIdxFeedsCoalesceAssign(const VmInstr *pInstr)
{
	return (pInstr+1)->iOp == PH7_OP_NULLC_JMP;
}
/*
 * Arm the write-back half of `$o[$k] op= v` on an ArrayAccess container. The
 * value offsetGet just answered goes into a fresh SCRATCH memobj that pTos
 * points at, so the compound-assign op computes IN that slot the way it would
 * in an ordinary variable; the pending entry then makes the op's tail dispatch
 * `offsetSet($k, computed)`. The KEY gets a reserved slot of its own (pIdx is
 * released as soon as this opcode returns, and the write happens one opcode
 * later); an ABSENT key — `$o[] op= v` — is carried as NULL, which is the value
 * php hands both accessors for that shape.
 *
 * A failed reservation simply leaves the value unarmed: pTos keeps its
 * no-slot temp and the op falls back to the pre-existing refusal.
 */
static void VmDimRmwArm(
	ph7_vm *pVm,
	ph7_class_instance *pInst,
	ph7_value *pIdx,
	ph7_value *pTos,
	void *pOwnerStack,
	void *pInstrs,
	sxu32 nPc
	)
{
	ph7_value *pSlot;
	sxu32 nScratch;
	sxu32 nKey;
	VmHookRmw sRmw;
	pSlot = PH7_ReserveMemObj(&(*pVm));
	if( pSlot == 0 ){
		return;
	}
	nScratch = pSlot->nIdx;
	pSlot = PH7_ReserveMemObj(&(*pVm));
	if( pSlot == 0 ){
		VmHookRmwFreeScratch(&(*pVm),nScratch);
		return;
	}
	nKey = pSlot->nIdx;
	/* Address both slots by index from here on. This guarded a reservation
	 * GROWING the aMemObj set under the pointer the first one handed back;
	 * redundant since P1 -- the pool's segments are fixed, so a slot's address
	 * never moves. Left for the harvest sweep. */
	if( pIdx ){
		PH7_MemObjStore(pIdx,pSlot);
	}
	pSlot = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nScratch);
	if( pSlot == 0 ){
		VmHookRmwFreeScratch(&(*pVm),nKey);
		VmHookRmwFreeScratch(&(*pVm),nScratch);
		return;
	}
	PH7_MemObjStore(pTos,pSlot);
	sRmw.iKind = VM_HOOK_PEND_RMW_DIM;
	sRmw.pThis = pInst;
	sRmw.pAttr = 0;
	sRmw.nBackIdx = nKey;
	sRmw.nScratchIdx = nScratch;
	SyBlobInit(&sRmw.sName,&pVm->sAllocator);
	sRmw.pOwnerStack = pOwnerStack;
	sRmw.pInstrs = pInstrs;
	sRmw.nJmpPc = nPc;  /* the modify op ... */
	sRmw.nPc = nPc;     /* ... is the whole window */
	pInst->iRef++;
	pTos->nIdx = nScratch;
	SySetPut(&pVm->aHookRmw,(const void *)&sRmw);
}
/*
 * Is this LOAD_IDX fetching the dimension for WRITING — php's BP_VAR_W / BP_VAR_RW
 * / BP_VAR_UNSET fetch, the one that asks the container for a slot to MODIFY
 * rather than a value to read?
 *
 * iP2 answers for most of it. The two shapes it cannot are the ones where the
 * fetch is compiled as a plain read and the NEXT instruction is what makes it a
 * write: binding a reference to the element (`$r = &$o[$k]`) and iterating it by
 * reference (`foreach ($o[$k] as &$v)`). A compound assign is the reverse case —
 * iP2 says write, but php compiles it to ASSIGN_DIM_OP, a read plus a write
 * through the container's own handlers (VmDimRmwArm), not a write FETCH.
 */
static int VmIdxFetchForWrite(const VmInstr *pInstr,sxi32 iP2)
{
	const VmInstr *pNext = pInstr + 1;
	if( iP2 == 1 ){
		return !VmNextIsCompoundAssign(pNext);
	}
	if( iP2 == VM_IDX_CTX_UNSET_BASE ){
		/* An INTERMEDIATE subscript of an unset chain: php fetches it for
		 * writing so the removal one level down can land. */
		return 1;
	}
	if( iP2 == 0 ){
		if( pNext->iOp == PH7_OP_STORE_REF ){
			return 1;
		}
		if( pNext->iOp == PH7_OP_FOREACH_INIT && pNext->p3 ){
			return (((ph7_foreach_info *)pNext->p3)->iFlags & PH7_4EACH_STEP_REF) != 0;
		}
	}
	return 0;
}
/*
 * Which fetch contexts may answer out of a WRITABLE container's own storage
 * (PH7_SplDimElemSlot, vm_builtin_spl.c) instead of through `offsetGet`?
 *
 * The ones that ask for a VALUE and may go on to MODIFY it: a plain read — whose
 * result carries the element's slot exactly as an array element's does, which is
 * what lets a by-reference ARGUMENT bind it — a write-context fetch, and the
 * INTERMEDIATE step of an unset chain. isset()/empty()/`??`/`??=` must reach
 * offsetExists, and the OUTERMOST unset must reach offsetUnset, so those keep the
 * accessor. (iP2 is the NORMALIZED context here: the deferred-argument record mode
 * has already become a plain read.)
 *
 * A COMPOUND assign is deliberately not one of them, which is why this asks
 * VmIdxFetchForWrite rather than testing iP2 == 1 itself: `$ao[k] op= v` is php's
 * ASSIGN_DIM_OP on an OBJECT, and that one reads and writes through the accessors
 * whatever the read handler could have offered — a subclass overriding only
 * offsetSet sees its own method called for `+=` and not for `++`.
 */
static int VmDimFastFetchCtx(const VmInstr *pInstr,sxi32 iP2)
{
	return iP2 == 0 || VmIdxFetchForWrite(pInstr,iP2);
}
/*
 * Is this fetch asking the base to BE a container — the question php answers with
 * `Cannot use string offset as an array` when the base is a string offset?
 *
 * Every context that reaches INTO the base to write, vivify or remove: the write
 * contexts (1, the read-modify-write among them) and both halves of an unset chain.
 * The LOOKUPS — a plain read, isset()/empty()/`??`, a destructure, a deferred
 * argument — are php's own silence (`$x = $s[0][1]` reads a character out of a
 * character) and are not this. Neither is the `??=` PEEK (3): it reads, and
 * `$s[0][0] ??= 7` finds a character and never stores at all, so only the peek that
 * comes back EMPTY is a write — that one is refused where the read lands.
 *
 * iP2 is the NORMALIZED context, so VM_IDX_CTX_RMW has already become 1.
 */
static int VmIdxCtxIsContainerWrite(sxi32 iP2)
{
	return iP2 == 1 || VM_IDX_IS_UNSET(iP2);
}
/*
 * php's `Indirect modification of overloaded element of C has no effect`: the
 * write-context fetch above landed on a container that answers with a COPY, so
 * whatever the rest of the expression writes is thrown away. php says so and
 * carries on.
 *
 * PHL had neither half. The notice was missing, and the copy was not a copy: a
 * userland offsetGet returns the container's own nested hashmap by COW, and
 * OP_STORE_IDX on a base with no slot index writes STRAIGHT INTO the shared map —
 * so `$o['a']['b'] = 9`, `$o['a'][] = 5` and `foreach ($o['a'] as &$v)` all
 * modified the object php leaves untouched, silently. Separating the value here
 * is what makes the write land nowhere.
 *
 * php stays silent for an OBJECT, and so does this: an object is a handle, the
 * write through it is not lost, and nothing about it is indirect.
 */
PH7_PRIVATE void PH7_VmOverloadedElemNotice(ph7_vm *pVm,ph7_class *pClass,ph7_value *pVal)
{
	if( pVal->iFlags & MEMOBJ_OBJ ){
		return;
	}
	VmErrorFormat(&(*pVm),PH7_CTX_NOTICE,
		"Indirect modification of overloaded element of %z has no effect",
		&pClass->sDisp);
	if( pVal->iFlags & MEMOBJ_HASHMAP ){
		PH7_HashmapCowSeparate(&(*pVm),pVal);
	}
}
/*
 * php's warning for an array key that was not there to read: `Undefined array
 * key` (an int bare, a string quoted, by the lookup's own fold), or -- on the
 * live $GLOBALS -- `Undefined global variable`. pIdx may be retyped in place.
 */
static void VmIdxMissWarn(ph7_vm *pVm,ph7_value *pTos,ph7_value *pIdx)
{
	SyBlob sMsg;
	SyBlobInit(&sMsg,&pVm->sAllocator);
	if( (ph7_hashmap *)pTos->x.pOther == pVm->pGlobal ){
		/* $GLOBALS is the symbol table, so a key that is not there is a VARIABLE
		 * that is not there, and php says so: `Undefined global variable $x`,
		 * with the subscript spelled RAW after the `$` ($GLOBALS[5] reads
		 * `$5`) rather than folded and quoted the way an array key is. Only the
		 * LIVE map takes this wording — a copy of $GLOBALS is a by-value
		 * snapshot (memobj.c) and warns as the ordinary array it is. */
		SyString sName;
		if( (pIdx->iFlags & MEMOBJ_STRING) == 0 ){
			PH7_MemObjToString(pIdx);
		}
		SyStringInitFromBuf(&sName,SyBlobData(&pIdx->sBlob),SyBlobLength(&pIdx->sBlob));
		SyBlobFormat(&sMsg,"Undefined global variable $%z",&sName);
	}else if( PH7_HashmapKeyIsInt(pIdx) ){
		if( (pIdx->iFlags & MEMOBJ_INT) == 0 ){
			PH7_MemObjToInteger(pIdx);
		}
		SyBlobFormat(&sMsg,"Undefined array key %qd",pIdx->x.iVal);
	}else{
		/* Not an integer key: PH7_HashmapKeyIsInt left it a printable string. */
		SyString sKey;
		SyStringInitFromBuf(&sKey,SyBlobData(&pIdx->sBlob),SyBlobLength(&pIdx->sBlob));
		SyBlobFormat(&sMsg,"Undefined array key \"%z\"",&sKey);
	}
	SyBlobNullAppend(&sMsg);
	PH7_VmThrowError(&(*pVm),0,PH7_CTX_WARNING,(const char *)SyBlobData(&sMsg));
	SyBlobRelease(&sMsg);
}
/*
 * OP_LOAD_IDX: body moved verbatim from the OP_LOAD_IDX arm of
 * VmByteCodeExecBody; arm-terminal breaks became VM_EXIT_BREAK.
 */
static VmOpRc VmExecOpLoadIdxCore(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr);
/* An instance of SplFixedArray or a subclass: php's dimension handlers for the
 * class answer empty() their own way (see OP_LOAD_IDX's empty arm). */
static int VmIsFixedArray(ph7_vm *pVm,ph7_class_instance *pInst)
{
	ph7_class *pFa = PH7_VmExtractClass(&(*pVm),"SplFixedArray",sizeof("SplFixedArray")-1,FALSE,0);
	return pFa && pInst && PH7_VmInstanceOf(pInst->pClass,pFa);
}
PH7_PRIVATE VmOpRc VmExecOpLoadIdx(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr)
{
	if( pInstr->iP2 == VM_IDX_CTX_LIST_W_CALL ){
		/* php's FETCH_LIST_W: out of a container that is no reference -- the call
		 * result named as the source, or a value already read out of one -- it is
		 * the notice and a READ, whose value is no reference either; otherwise
		 * the write fetch. */
		ph7_value *pBase = pInstr->iP1 ? &pState->pTos[-1] : pState->pTos;
		int bRead = pBase->nIdx == SXU32_HIGH || pBase->nIdx + 1 == pVm->nListSrcNonRef;
		VmOpRc rcOp;
		if( bRead ){
			PH7_VmThrowError(&(*pVm),0,PH7_CTX_NOTICE,
				"Attempting to set reference to non referenceable value");
		}
		/* The core reads its context once, on entry; the instruction itself
		 * is passed as it is, since the core looks at its neighbours. */
		pVm->iListFetchCtx = bRead ? 7 : 1;
		rcOp = VmExecOpLoadIdxCore(&(*pVm),pState,pInstr);
		if( bRead && rcOp != VM_OP_ABORT && rcOp != VM_OP_EXCEPTION ){
			pState->pTos->nIdx = SXU32_HIGH;
		}
		return rcOp;
	}
	return VmExecOpLoadIdxCore(&(*pVm),pState,pInstr);
}
static VmOpRc VmExecOpLoadIdxCore(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr)
{
	ph7_value *pTos = pState->pTos;
	ph7_value *pStack = pState->pStack;
	VmInstr *aInstr = pState->aInstr;
	sxi32 pc = pState->pc;
	sxi32 rc;
	SXUNUSED(pInstr); SXUNUSED(pStack); SXUNUSED(aInstr); SXUNUSED(rc);
	ph7_hashmap_node *pNode = 0; /* cc warning */
	sxu32 nSlot = 0; /* the element's value slot, for a plain read (pNode stays 0 then) */
	ph7_hashmap *pMap = 0;
	ph7_value *pIdx;
	sxu32 nGetRef = SXU32_HIGH;  /* the variable a `&offsetGet()` returned, if any */
	/* D1 commit 2: iP2==9 is the deferred-record mode. It behaves exactly like a plain read
	 * (iP2==0) for base dispatch / the read tail, EXCEPT the dedicated block right after the
	 * index is popped, which — on a lookup MISS with a reachable base — captures the lvalue
	 * path (MEMOBJ_AUX_DEFPATH) instead of warning, and exits. Everything else sees iP2. */
	/* A read-modify-write fetch (VM_IDX_CTX_RMW: `$a[k] += v`, `$a[k]++`) IS the
	 * write context for everything below — it COW-separates, it vivifies a missing
	 * key, it refuses the same offset TYPES — so normalize it to 1 here and keep
	 * the single thing that separates the two: php READ the element first, so a key
	 * that was not there to read WARNS before it is created. */
	int bRmwFetch = (pInstr->iP2 == VM_IDX_CTX_RMW);
	int bRmwThrew = 0;
	int bBaseStrOff = 0;
	sxi32 iP2 = (pInstr->iP2 == 9) ? 0 : (bRmwFetch ? 1
		: (pInstr->iP2 == VM_IDX_CTX_LIST_W_CALL ? pVm->iListFetchCtx : (sxi32)pInstr->iP2));
	pIdx = 0;
	if( pInstr->iP1 == 0 ){
		if( !iP2){
			/* `[]` with nothing to append INTO. Every placement php refuses is a compile
			 * error now (compile.c), so the only shape that reaches here is the one php
			 * also settles at runtime: a call ARGUMENT, whose parameter may turn out to be
			 * by-reference (php appends and binds) or by-value (php's Error). Record the
			 * append as a step of the deferred lvalue path and let OP_CALL decide. */
			if( pInstr->iP2 == 9 ){
				VmDeferredPath *pPath = 0;
				if( pTos->iFlags & MEMOBJ_AUX_DEFPATH ){
					pPath = (VmDeferredPath *)pTos->x.pOther;
					if( VmDeferPathPushAppend(pPath) == SXRET_OK ){
						VM_EXIT_BREAK; /* carrier already on pTos */
					}
				}else if( pTos->iFlags & MEMOBJ_AUX_DEFERRED ){
					SyString sRootName;
					SyStringInitFromBuf(&sRootName,(const char *)pTos->x.pOther,
						pTos->x.pOther ? SyStrlen((const char *)pTos->x.pOther) : 0);
					pPath = VmDeferPathNew(&(*pVm),1,SXU32_HIGH,&sRootName);
					if( pPath && VmDeferPathPushAppend(pPath) == SXRET_OK ){
						pTos->iFlags &= ~MEMOBJ_AUX_DEFERRED; /* borrowed name; don't free x.pOther */
						pTos->x.pOther = pPath;
						pTos->iFlags = MEMOBJ_NULL | MEMOBJ_AUX_DEFPATH;
						pTos->nIdx = SXU32_HIGH;
						VM_EXIT_BREAK;
					}
					VmFreeDeferredPath(pPath);
				}else if( pTos->nIdx != SXU32_HIGH ){
					pPath = VmDeferPathNew(&(*pVm),0,pTos->nIdx,0);
					if( pPath && VmDeferPathPushAppend(pPath) == SXRET_OK ){
						PH7_MemObjRelease(pTos);
						pTos->x.pOther = pPath;
						pTos->iFlags = MEMOBJ_NULL | MEMOBJ_AUX_DEFPATH;
						pTos->nIdx = SXU32_HIGH;
						VM_EXIT_BREAK;
					}
					VmFreeDeferredPath(pPath);
				}
			}
			/* Not a deferrable argument (or out of memory recording it): php's own
			 * Error, which replaced PH7's notice-and-NULL. */
			if( pTos >= pStack ){
				PH7_MemObjRelease(pTos);
			}else{
				/* TICKET 1433-020: Empty stack */
				pTos++;
				MemObjSetType(pTos,MEMOBJ_NULL);
				pTos->nIdx = SXU32_HIGH;
			}
			{
			sxi32 rcRd = VmThrowFromVm(&(*pVm),"Error","Cannot use [] for reading",
				sizeof("Cannot use [] for reading")-1);
			if( rcRd == SXERR_ABORT ){ VM_EXIT_ABORT; }
			rc = rcRd;
			PH7_THROW_ROUTE_MIDEXPR(rc)
			}
		}
	}else{
		pIdx = pTos;
		pTos--;
	}
	if( VM_IDX_IS_UNSET(iP2) ){
		/* `unset($o->p[$k])` reaches INTO what the property holds, which is php's
		 * indirect modification of the property itself -- refused for a readonly
		 * one, and for a native property whose handler takes no write. The write
		 * shapes (`$o->p[$k] = v`, `$o->p[] = v`) are screened at OP_MEMBER, which
		 * knows them from its own context tag; an unset BASE is tagged as an
		 * ordinary read there and is only recognizable here. An uninitialized one
		 * holds nothing to reach into, and php is silent. */
		sxi32 rcInd = PH7_VmSlotIsUninitProperty(&(*pVm),pTos->nIdx) ? SXRET_OK
			: PH7_VmCheckIndirectModify(&(*pVm),pTos->nIdx);
		if( rcInd != SXRET_OK ){
			if( pIdx ){
				PH7_MemObjRelease(pIdx);
			}
			PH7_MemObjRelease(pTos);
			MemObjSetType(pTos,MEMOBJ_NULL);
			pTos->nIdx = SXU32_HIGH;
			if( rcInd == PH7_ABORT ){ VM_EXIT_ABORT; }
			PH7_THROW_ROUTE_MIDEXPR(rcInd)
		}
	}
	if( pInstr->iP2 == 9 && pIdx ){
		/* D1 commit 2 record mode. Decide whether to CAPTURE this subscript as a deferred
		 * lvalue step (the by-ref/by-value decision is not known until OP_CALL), or fall
		 * through to a plain read (iP2 was normalized to 0 above). We defer only when the
		 * base can be reached again at resolve time: an existing descriptor (nested), the
		 * commit-1 undefined-variable marker, or a real container/string/scalar slot
		 * (nIdx != SXU32_HIGH). On a present array key we DO NOT defer — a hit already
		 * yields the aliasable read slot the by-ref binder needs. */
		VmDeferredPath *pPath = 0;
		int bDefer = 0, eRoot = 0;
		if( pTos->iFlags & MEMOBJ_AUX_DEFPATH ){
			/* Nested: the base already carries a descriptor — extend it in place. */
			pPath = (VmDeferredPath *)pTos->x.pOther;
			bDefer = 1;
		}else if( pTos->iFlags & MEMOBJ_AUX_DEFERRED ){
			/* Undefined base variable (commit-1 marker): root the descriptor by name. */
			SyString sRootName;
			SyStringInitFromBuf(&sRootName,(const char *)pTos->x.pOther,
				pTos->x.pOther ? SyStrlen((const char *)pTos->x.pOther) : 0);
			pPath = VmDeferPathNew(&(*pVm),1,SXU32_HIGH,&sRootName);
			pTos->iFlags &= ~MEMOBJ_AUX_DEFERRED; /* borrowed name; don't free x.pOther */
			pTos->x.pOther = 0;
			bDefer = (pPath != 0);
		}else if( pTos->nIdx != SXU32_HIGH ){
			/* A real base slot: array/scalar -> eRoot 0 (by-ref may vivify), string -> 2. */
			if( pTos->iFlags & MEMOBJ_HASHMAP ){
				/* Probe hit/miss on a COPY of the key: PH7_HashmapLookup casts a NULL key to
				 * "" in place, which would suppress the fall-through read's null-offset
				 * deprecation (hit) and capture the wrong key in the step (miss). */
				ph7_value idxProbe;
				pMap = (ph7_hashmap *)pTos->x.pOther;
				PH7_MemObjInit(&(*pVm),&idxProbe);
				PH7_MemObjStore(pIdx,&idxProbe);
				if( PH7_HashmapLookup(pMap,&idxProbe,0) == SXRET_OK
				 && !PH7_HashmapCowShared(&(*pVm),pTos) ){
					bDefer = 0; /* present key: fall through and read it as an aliasable slot */
				}else{
					/* A miss -- or a hit in an array another copy still SHARES: its slot
					 * is that copy's too, and a by-reference parameter bound to it wrote
					 * into both. Deferred, the by-reference resolution takes the write
					 * fetch, which separates first; a by-value one still just reads. */
					eRoot = 0; bDefer = 1;
				}
				PH7_MemObjRelease(&idxProbe);
			}else if( pTos->iFlags & MEMOBJ_OBJ ){
				/* An ArrayAccess base splits the way php's read_dimension does. A WRITABLE
				 * container answers out of its own storage with no accessor call, so the
				 * fetch really can wait for the callee: deferring it is what lets a
				 * by-reference argument take php's WRITE fetch, which CREATES a missing key
				 * (`sort($ao['nokey'])`) instead of warning about a read and passing NULL.
				 * Everything else answers through a METHOD, and php runs that method where
				 * the subscript is WRITTEN — so the accessor runs below and its RESULT rides
				 * a prefetch carrier built at the tail of the ArrayAccess branch. */
				ph7_class_instance *pRecInst = (ph7_class_instance *)pTos->x.pOther;
				eRoot = 0;
				bDefer = (pRecInst && pVm->pArrayAccessClass
				       && PH7_VmInstanceOf(pRecInst->pClass,pVm->pArrayAccessClass)
				       && PH7_VmDimFetchWritable(pRecInst->pClass)) ? 1 : 0;
			}else if( pTos->iFlags & MEMOBJ_STRING ){
				eRoot = 2; bDefer = 1;
			}else{
				eRoot = 0; bDefer = 1; /* NULL/other reachable scalar base */
			}
			if( bDefer && pPath == 0 ){
				pPath = VmDeferPathNew(&(*pVm),eRoot,pTos->nIdx,0);
				if( pPath == 0 ){
					bDefer = 0;
				}
			}
		}
		if( bDefer ){
			/* Append this element step (deep-copies pIdx) and leave the carrier on pTos. */
			if( VmDeferPathPushElem(pPath,pIdx) == SXRET_OK ){
				if( (pTos->iFlags & MEMOBJ_AUX_DEFPATH) == 0 ){
					/* Collapse the base value into the descriptor carrier. */
					PH7_MemObjRelease(pTos);
					pTos->x.pOther = pPath;
					pTos->iFlags = MEMOBJ_NULL | MEMOBJ_AUX_DEFPATH;
					pTos->nIdx = SXU32_HIGH;
				}
				PH7_MemObjRelease(pIdx);
				VM_EXIT_BREAK;
			}
			/* Out of memory appending a step. */
			if( pTos->iFlags & MEMOBJ_AUX_DEFPATH ){
				/* Nested base: pPath IS pTos's carrier and stays owned by it — keep it (a
				 * step short) and exit, rather than fall through and misread a NULL-typed
				 * carrier as an array base. Resolves the shorter path; OOM-only degradation. */
				PH7_MemObjRelease(pIdx);
				VM_EXIT_BREAK;
			}
			/* A freshly-allocated path we still own: drop it and fall back to a plain read. */
			VmFreeDeferredPath(pPath);
		}
	}
	if( iP2 == 7 && (pTos->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_OBJ)) == 0 ){
		/* Keyed list destructuring `["k"=>$v] = $src` from a NON-array source: yield NULL
		 * (never char-index a string), warning once per key — matching PHP, which warns per
		 * key here. A NULL source is silent; unlike the positional OP_LOAD_LIST path, a bool
		 * source DOES warn (PHP warns for bool in keyed destructuring).
		 * An OBJECT is not one of these: php destructures it through its
		 * read_dimension handler like any other subscript, so it falls through to
		 * the object dispatch below — which answers out of the accessor and
		 * raises php's `Cannot use object of type C as array` for a class that
		 * has none. `["k"=>$v] = $obj` warned and yielded NULL for every source
		 * but the one shape (a writable container answering out of its own
		 * storage) that reached the fast path underneath. */
		if( (pTos->iFlags & MEMOBJ_NULL) == 0 ){
			VmWarnCannotUseAsArray(&(*pVm),pTos->iFlags);
		}
		if( pIdx ){
			/* Release the key (a string literal for keyed destructuring), like the
			 * normal hashmap-read exit below — otherwise its blob is orphaned. */
			PH7_MemObjRelease(pIdx);
		}
		PH7_MemObjRelease(pTos);
		MemObjSetType(pTos,MEMOBJ_NULL);
		VM_EXIT_BREAK;
	}
	bBaseStrOff = (pTos->iFlags & MEMOBJ_AUX_STROFFSET) != 0;
	if( bBaseStrOff && VmIdxCtxIsContainerWrite(iP2) ){
		/* A string OFFSET used as a CONTAINER. php reaches a string offset through a
		 * marker zval and lets whichever opcode CONSUMES it name the refusal
		 * (`zend_wrong_string_offset_error`); a fetch that wants to reach INSIDE it —
		 * `$s[0][1] = 'x'`, `$s[0][1] += 1`, `unset($s[0][1])`,
		 * `$s[0][] = 'x'`, a by-reference argument — is `Cannot use string offset as
		 * an array`. PHL read the character and handed back a value still carrying the
		 * BASE STRING's slot, so the write landed on the base: `$s = 'ab';
		 * $s[0][1] = 'x';` left `$s === 'ax'` and `$a['k'][0][1] = 'x'` rewrote the
		 * ELEMENT. A READ (`$x = $s[0][1]`) and the lookup contexts are php's own
		 * silence and stay out of this. */
		if( pIdx ){
			PH7_MemObjRelease(pIdx);
		}
		rc = VmThrowFromVm(&(*pVm),"Error","Cannot use string offset as an array",
			sizeof("Cannot use string offset as an array")-1);
		PH7_MemObjRelease(pTos);
		MemObjSetType(pTos,MEMOBJ_NULL);
		pTos->nIdx = SXU32_HIGH;
		if( rc == SXERR_ABORT ){ VM_EXIT_ABORT; }
		PH7_THROW_ROUTE_MIDEXPR(rc)
	}
	if( pTos->iFlags & MEMOBJ_STRING ){
		/* String access */
		if( pIdx == 0 && VmIdxCtxIsContainerWrite(iP2) ){
			/* `$s[] op= v` / `$s[]++`: php refuses an APPEND to a string wherever it
			 * lands — `[] operator not supported for strings` — and the plain
			 * `$s[] = 'x'` store already raises it (OP_STORE_IDX). The
			 * read-modify-write spellings fell through to "load NULL" here and then
			 * wrote the computed value back through the BASE's slot, so `$s[] .= 'x'`
			 * APPENDED to the string and `$s[]++` incremented the whole of it. */
			rc = VmThrowFromVm(&(*pVm),"Error","[] operator not supported for strings",
				sizeof("[] operator not supported for strings")-1);
			PH7_MemObjRelease(pTos);
			MemObjSetType(pTos,MEMOBJ_NULL);
			pTos->nIdx = SXU32_HIGH;
			if( rc == SXERR_ABORT ){ VM_EXIT_ABORT; }
			PH7_THROW_ROUTE_MIDEXPR(rc)
		}
		if( iP2 == VM_IDX_CTX_UNSET ){
			/* php: a string offset cannot be unset AT ALL — `unset($s[0])` is the
			 * catchable `Error: Cannot unset string offsets`, whatever the offset is
			 * and whether or not it is in range. PHL read the character but left the
			 * BASE VARIABLE's slot index on the result, so the trailing unset()
			 * builtin freed the base itself: `$s = "abc"; unset($s[1]);` left $s
			 * UNDEFINED, and `unset($a["k"][0])` deleted the whole element.
			 * An INTERMEDIATE level of the chain (`unset($s[0][1])`,
			 * `unset($s[0]->p)`) is NOT this: that fetch hands the offset on to
			 * something that reaches INSIDE it, and php words the refusal from
			 * whatever that is — so it falls through to the offset resolution below
			 * (a write-shaped fetch) and the consumer raises. */
			rc = VmThrowFromVm(&(*pVm),"Error","Cannot unset string offsets",
				sizeof("Cannot unset string offsets")-1);
			if( pIdx ){
				PH7_MemObjRelease(pIdx);
			}
			PH7_MemObjRelease(pTos);
			MemObjSetType(pTos,MEMOBJ_NULL);
			pTos->nIdx = SXU32_HIGH;
			if( rc == SXERR_ABORT ){ VM_EXIT_ABORT; }
			PH7_THROW_ROUTE_MIDEXPR(rc)
		}
		if( pIdx ){
			sxi64 iOfft = 0, iRaw;
			sxi64 nLen = (sxi64)SyBlobLength(&pTos->sBlob);
			/* LOAD_IDX carries its OWN iP2 codes, which do NOT line up with the
			 * PH7_MEMBER_* ones: 4 = isset, 5 = unset, 6 = empty, 8 = `??` read,
			 * 3 = `??=` peek. All are LOOKUPS, but php splits them into TWO
			 * levels: isset()/empty()/unset() say nothing at all, while a
			 * `??`/`??=` fetch still warns about the offset SHAPE and reads it
			 * (VM_STROFF_COALESCE). The ??= peek is recognised by the NULLC_JMP
			 * that follows it, since its iP2 does not distinguish the base type. */
			int iOfftLevel = (iP2 == 4 || iP2 == VM_IDX_CTX_UNSET || iP2 == 6) ? VM_STROFF_ISSET
				: (iP2 == VM_IDX_CTX_UNSET_BASE ? VM_STROFF_UNSETBASE
				: ((iP2 == 8 || VmIdxFeedsCoalesce(pInstr)) ? VM_STROFF_COALESCE
				: VM_STROFF_LOUD));
			int bQuiet = iOfftLevel != VM_STROFF_LOUD;
			SyBlob sTypeMsg;
			int eOfft;
			VmCoalStrOff *pCoalOff = 0;
			if( VmIdxFeedsCoalesceAssign(pInstr) ){
				/* `$s[k] ??= v`: the OP_NULLC_STORE ahead has to write into the
				 * string OFFSET, and by then the offset is gone — this op consumes
				 * it. Carry the RAW index to the store on the peek's own result
				 * (MEMOBJ_AUX_COALSTROFF), which nests and cannot leak; the copy
				 * must predate the resolution below, which casts a float/null/bool
				 * in place, because php re-resolves the offset LOUDLY at the store:
				 * the peek is the quiet half of its pair. */
				pCoalOff = VmCoalStrOffNew(&(*pVm),pIdx);
			}
			eOfft = VmStringOffsetResolve(&(*pVm),pIdx,iOfftLevel,&iOfft,&sTypeMsg);
			if( eOfft == VM_STROFF_MISS ){
				/* A lookup over an offset php refuses: not set, in silence. */
				PH7_MemObjRelease(pIdx);
				PH7_MemObjRelease(pTos);
				MemObjSetType(pTos,MEMOBJ_NULL);
				if( pCoalOff && bBaseStrOff ){
					/* The store this peek is arming would land INSIDE a string offset:
					 * refused, like every other reach-inside (the same answer the
					 * out-of-range peek below gets). */
					VmFreeCoalStrOff(pCoalOff);
					rc = VmThrowFromVm(&(*pVm),"Error","Cannot use string offset as an array",
						sizeof("Cannot use string offset as an array")-1);
					pTos->nIdx = SXU32_HIGH;
					if( rc == SXERR_ABORT ){ VM_EXIT_ABORT; }
					PH7_THROW_ROUTE_MIDEXPR(rc)
				}
				if( pCoalOff ){
					/* A `??=` whose offset the READ refuses: php raises at the
					 * STORE instead, so keep the base slot reachable and hand the
					 * offset to OP_NULLC_STORE. */
					pTos->x.pOther = (void *)pCoalOff;
					pTos->iFlags |= MEMOBJ_AUX_STROFFSET|MEMOBJ_AUX_COALSTROFF;
				}else{
					pTos->nIdx = SXU32_HIGH;
				}
				VM_EXIT_BREAK;
			}
			if( eOfft == VM_STROFF_REJECT && iOfftLevel == VM_STROFF_UNSETBASE ){
				/* The intermediate step of an unset chain over an offset php cannot
				 * use at all (`unset($s["k"][0])`, `unset($s[""]->p)`): the refusal
				 * is the UNSET's, not the read's TypeError. */
				VmFreeCoalStrOff(pCoalOff);
				SyBlobRelease(&sTypeMsg);
				rc = VmThrowFromVm(&(*pVm),"Error","Cannot unset string offsets",
					sizeof("Cannot unset string offsets")-1);
				PH7_MemObjRelease(pIdx);
				PH7_MemObjRelease(pTos);
				MemObjSetType(pTos,MEMOBJ_NULL);
				pTos->nIdx = SXU32_HIGH;
				if( rc == SXERR_ABORT ){ VM_EXIT_ABORT; }
				PH7_THROW_ROUTE_MIDEXPR(rc)
			}
			if( eOfft == VM_STROFF_REJECT ){
				/* php's TypeError for an offset type a string refuses. PHL cast
				 * every offset to int, so `$s[""]`, `$s["-"]` and `$s["p"]` all
				 * answered `$s[0]`. Routed as a mid-expression throw (this opcode
				 * is not a call boundary), so the rest of the expression is
				 * abandoned the way php abandons it. */
				VmFreeCoalStrOff(pCoalOff);
				rc = VmThrowBuiltinError(&(*pVm),"TypeError",sizeof("TypeError")-1,&sTypeMsg);
				PH7_MemObjRelease(pIdx);
				PH7_MemObjRelease(pTos);
				MemObjSetType(pTos,MEMOBJ_NULL);
				pTos->nIdx = SXU32_HIGH;
				if( rc == SXERR_ABORT ){ VM_EXIT_ABORT; }
				PH7_THROW_ROUTE_MIDEXPR(rc)
			}
			iRaw = iOfft;
			/* php 7.1: a NEGATIVE offset counts back from the end ($s[-1] is the last
			 * character). The offset used to be cast to UNSIGNED, so -1 became a huge
			 * number, ran past the end and quietly produced NULL. */
			if( iOfft < 0 ){
				iOfft += nLen;
			}
			if( iOfft < 0 || iOfft >= nLen ){
				/* Out of range. In an isset()/empty() lookup php answers FALSE, so load
				 * NULL there; everywhere else it WARNS and yields the empty string (PH7
				 * silently produced NULL in both cases). */
				PH7_MemObjRelease(pTos);
				if( bQuiet ){
					MemObjSetType(pTos,MEMOBJ_NULL);
				}else{
					MemObjSetType(pTos,MEMOBJ_STRING);
					if( iP2 != 1 && iP2 != VM_IDX_CTX_UNSET_BASE ){
						/* A WRITE-context fetch never READS the character in php: it
						 * resolves the offset (loudly — the SHAPE diagnostics above are
						 * php's there too) and hands back its offset marker, and the
						 * opcode that consumes it refuses. So `$s[5] .= 'x'` and
						 * `$s[5]++` are the assign-op / incr-decr Error with nothing
						 * said about offset 5, where PHL announced an `Uninitialized
						 * string offset 5` it never had to look at. */
						VmErrorFormat(&(*pVm),PH7_CTX_WARNING,"Uninitialized string offset %qd",
							iRaw);
					}
				}
			}else{
				const char *zData = (const char *)SyBlobData(&pTos->sBlob);
				int c = zData[iOfft];
				PH7_MemObjRelease(pTos);
				MemObjSetType(pTos,MEMOBJ_STRING);
				SyBlobAppend(&pTos->sBlob,(const void *)&c,sizeof(char));
			}
			if( pCoalOff ){
				if( (pTos->iFlags & MEMOBJ_NULL) && bBaseStrOff ){
					/* `$s[0][9] ??= v`: the peek came back empty, so the `??=` WILL
					 * store — and the thing it would store into is a character inside a
					 * string offset, which php refuses like every other reach-inside.
					 * The refusal belongs to the store, which is why the peek that finds
					 * a character (`$s[0][0] ??= 7`) short-circuits and says nothing at
					 * all in php. */
					VmFreeCoalStrOff(pCoalOff);
					rc = VmThrowFromVm(&(*pVm),"Error","Cannot use string offset as an array",
						sizeof("Cannot use string offset as an array")-1);
					PH7_MemObjRelease(pTos);
					MemObjSetType(pTos,MEMOBJ_NULL);
					pTos->nIdx = SXU32_HIGH;
					if( rc == SXERR_ABORT ){ VM_EXIT_ABORT; }
					PH7_THROW_ROUTE_MIDEXPR(rc)
				}
				if( pTos->iFlags & MEMOBJ_NULL ){
					/* Out of range: the `??=` will store, so hand the offset over. */
					pTos->x.pOther = (void *)pCoalOff;
					pTos->iFlags |= MEMOBJ_AUX_COALSTROFF;
				}else{
					/* A real byte: the `??=` short-circuits over the store. */
					VmFreeCoalStrOff(pCoalOff);
				}
			}
			/* The result still carries the BASE VARIABLE's slot index, which is
			 * harmless for a plain read and WRONG for anything that would ALIAS it:
			 * a string offset is not a slot. Mark it so the reference-binding sites
			 * raise php's Error instead of aliasing the whole string --
			 * `$r = &$s[1]; $r = "Z";` REPLACED $s with "Z". */
			pTos->iFlags |= MEMOBJ_AUX_STROFFSET;
		}else{
			/* No available index,load NULL */
			MemObjSetType(pTos,MEMOBJ_NULL);
		}
		VM_EXIT_BREAK;
	}
	if( (pTos->iFlags & MEMOBJ_OBJ) && pInstr->bDiscard ){
		/* a constant expression's `[]` on an object: php refuses it outright, since
		 * an offsetGet would run arbitrary code (zend_ast_evaluate) */
		rc = VmThrowFromVm(pVm,"Error","Cannot use [] on objects in constant expression",
			sizeof("Cannot use [] on objects in constant expression")-1);
		if( pIdx ){ PH7_MemObjRelease(pIdx); }
		PH7_MemObjRelease(pTos);
		MemObjSetType(pTos,MEMOBJ_NULL);
		pTos->nIdx = SXU32_HIGH;
		if( rc == SXERR_ABORT ){ VM_EXIT_ABORT; }
		PH7_THROW_ROUTE_MIDEXPR(rc)
	}
	if( pTos->iFlags & MEMOBJ_OBJ ){
		/* Object subscript: ArrayAccess dispatch.
		 * iP2 codes:
		 *   0 = read       → offsetGet
		 *   3 = ??= peek   → offsetExists; offsetGet on hit; arm coalesce
		 *                    target on miss for the upcoming NULLC_STORE
		 *   4 = isset()    → offsetExists
		 *   5 = unset()    → offsetUnset
		 *   6 = empty()    → offsetExists, then offsetGet on hit
		 *   8 = `??` read  → same probe as 6 (offsetExists, then offsetGet on a
		 *                    hit) and no diagnostics anywhere in this op: php
		 *                    evaluates the whole left operand of `??` in
		 *                    isset-context, and calling offsetGet blindly also
		 *                    surfaced warnings raised INSIDE a userland
		 *                    offsetGet (e.g. ArrayObject's own array read). */
		ph7_class_instance *pInst = (ph7_class_instance *)pTos->x.pOther;
		ph7_class *pArrayAccess = pVm->pArrayAccessClass;
		/* php's read_dimension / has_dimension HANDLERS, which a native class may
		 * carry without implementing ArrayAccess -- `$list[0]` reads a DOMNodeList
		 * there while `$list instanceof ArrayAccess` is false. They come FIRST
		 * because php's interface is implemented THROUGH the handler: a user
		 * subclass declaring ArrayAccess inherits the parent's handler, so its own
		 * offsetGet/offsetExists are not consulted for a READ. The WRITE half is
		 * not here at all -- a store, an append and an unset (iP2 5) fall past
		 * this into php's `Cannot use object of type C as array` unless the class
		 * really implements the interface, which is php's own split (that same
		 * subclass DOES get its offsetSet called). */
		if( pInst && iP2 != 5 && PH7_ClassHasNativeDim(pInst->pClass) ){
			PH7_NativeDimCtx sDim;
			ph7_value sResult;
			/* `$o[$k] op= v` is php's read-then-WRITE pair, and php reports the
			 * WRITE's refusal when the read answered nothing at all: an offset the
			 * handler REFUSED comes back to `zend_binary_assign_op_obj_dim` as a
			 * miss, which raises `Cannot use object of type C as array` and chains
			 * the refusal behind it. `??=` is not that pair -- it reads in
			 * isset-context, so its refusal is what surfaces -- and neither of them
			 * decides the store itself: that goes through the ordinary write path
			 * below, which is offsetSet for a subclass that has one. */
			int bRmwCtx = (iP2 == 1) && VmNextIsCompoundAssign(pInstr + 1);
			int bIsset = (iP2 == 4 || iP2 == 6);
			PH7_MemObjInit(&(*pVm),&sResult);
			sDim.iMode = bIsset ? PH7_NATIVE_DIM_ISSET : PH7_NATIVE_DIM_READ;
			sDim.pOffset = pIdx;
			sDim.pResult = &sResult;
			sDim.zThrowClass = 0;
			sDim.zThrowMsg[0] = 0;
			sDim.bStored = 0;
			sDim.bIsCtx = !bIsset && (iP2 == 3 || iP2 == 8 || VmIdxFeedsCoalesce(pInstr));
			sDim.bWriteCtx = !bIsset && !bRmwCtx && VmIdxFetchForWrite(pInstr,iP2);
			PH7_ClassNativeDim(pInst,&sDim);
			if( iP2 == 6 && sDim.zThrowClass == 0 && ph7_value_to_bool(&sResult) ){
				/* empty(): php asks has_dimension first and reads the VALUE only on
				 * a hit, which is why an out-of-range `empty($map[-1])` is a plain
				 * TRUE where the read of the same offset refuses. The emptiness
				 * question goes to the handler first -- a class that judges it on
				 * something other than the value it would HAND BACK answers here --
				 * and a handler that has no answer leaves the value read below. */
				PH7_MemObjRelease(&sResult);
				PH7_MemObjInit(&(*pVm),&sResult);
				sDim.iMode = PH7_NATIVE_DIM_NOTEMPTY;
				sDim.pResult = &sResult;
				PH7_ClassNativeDim(pInst,&sDim);
				if( (sResult.iFlags & MEMOBJ_NULL) && sDim.zThrowClass == 0 ){
					sDim.iMode = PH7_NATIVE_DIM_READ;
					sDim.pResult = &sResult;
					PH7_ClassNativeDim(pInst,&sDim);
				}
			}
			if( sDim.zThrowClass ){
				char zMsg[256];
				const char *zClass = sDim.zThrowClass;
				const char *zText = sDim.zThrowMsg;
				sxu32 nMsg;
				if( bRmwCtx ){
					SyString *pName = &pInst->pClass->sName;
					zClass = "Error";
					zText = zMsg;
					nMsg = SyBufferFormat(zMsg,sizeof(zMsg),
						"Cannot use object of type %.*s as array",
						(int)pName->nByte,pName->zString);
				}else{
					nMsg = (sxu32)SyStrlen(zText);
				}
				VmCoalesceDisarm(pVm);
				rc = VmThrowFromVm(pVm,zClass,zText,nMsg);
				PH7_MemObjRelease(&sResult);
				if( pIdx ){ PH7_MemObjRelease(pIdx); }
				PH7_MemObjRelease(pTos);
				MemObjSetType(pTos,MEMOBJ_NULL);
				pTos->nIdx = SXU32_HIGH;
				if( rc == SXERR_ABORT ){ VM_EXIT_ABORT; }
				PH7_THROW_ROUTE_MIDEXPR(rc)
			}
			if( iP2 == 4 ){
				/* isset(): push a BOOL, which is also what keeps vm_builtin_isset
				 * from warning about a non-variable operand. */
				int bExists = ph7_value_to_bool(&sResult);
				PH7_MemObjRelease(&sResult);
				PH7_MemObjRelease(pTos);
				pTos->nIdx = SXU32_HIGH;
				if( bExists ){
					MemObjSetType(pTos,MEMOBJ_BOOL);
					pTos->x.iVal = 1;
				}else{
					MemObjSetType(pTos,MEMOBJ_NULL);
				}
			}else if( iP2 == 3 && (sResult.iFlags & MEMOBJ_NULL) ){
				/* `$o[$k] ??= v` and the read found nothing: arm (object, key) so
				 * the NULLC_STORE that follows performs php's store -- offsetSet for
				 * a subclass that declares one, and `Cannot use object of type C as
				 * array` for the collections themselves, which is the same verdict
				 * the plain `$o[$k] = v` gets. */
				VmCoalesceDisarm(pVm);
				/* held BEFORE the operand lets go: a collection a call returned has no
				 * other holder, and the release freed it under the reference taken next */
				pVm->pCoalesceObj = pInst;
				pInst->iRef++;
				PH7_MemObjRelease(pTos);
				MemObjSetType(pTos,MEMOBJ_NULL);
				pTos->nIdx = SXU32_HIGH;
				if( pIdx ){
					PH7_MemObjStore(pIdx,&pVm->sCoalesceKey);
				}
				pVm->bCoalesceArmed = 1;
				PH7_MemObjRelease(&sResult);
			}else{
				/* The base slot may be the only thing holding this instance, and the
				 * write-context tail below still speaks for its CLASS -- hold a
				 * reference across the release, as the ArrayAccess arm does. */
				pInst->iRef++;
				if( iP2 == 3 ){
					VmCoalesceDisarm(pVm); /* a hit short-circuits over the store */
				}
				PH7_MemObjRelease(pTos);
				PH7_MemObjStore(&sResult,pTos);
				pTos->nIdx = SXU32_HIGH;
				if( bRmwCtx ){
					/* php's ASSIGN_DIM_OP: the read gave the current value, the op
					 * computes on it, and the result goes back out through the write
					 * path -- offsetSet where there is one, php's Error where there
					 * is not (VmHookRmwConsume). */
					VmDimRmwArm(&(*pVm),pInst,pIdx,pTos,
						(void *)pStack,(void *)aInstr,(sxu32)(pc + 1));
				}else if( VmIdxFetchForWrite(pInstr,iP2) ){
					/* php's `Indirect modification of overloaded element` -- silent
					 * for an OBJECT, which is every value these containers answer,
					 * and raised for the NULL a miss leaves (`$list[9]++`). */
					PH7_VmOverloadedElemNotice(&(*pVm),pInst->pClass,pTos);
				}else if( pInstr->iP2 == 9 ){
					/* A deferred call ARGUMENT: the read has happened, and whether php
					 * performed a W fetch is the callee's to say. Carry the value plus
					 * the class that answered it so the verdict lands at the call. */
					VmDeferredPath *pPre = VmDeferPathNewPrefetch(&(*pVm),VM_OVER_ELEM,
						pInst->pClass,0,pTos);
					if( pPre ){
						PH7_MemObjRelease(pTos);
						pTos->x.pOther = pPre;
						pTos->iFlags = MEMOBJ_NULL | MEMOBJ_AUX_DEFPATH;
						pTos->nIdx = SXU32_HIGH;
					}
				}
				PH7_ClassInstanceUnref(pInst);
				PH7_MemObjRelease(&sResult);
			}
			if( pIdx ){
				PH7_MemObjRelease(pIdx);
			}
			VM_EXIT_BREAK;
		}
		if( pArrayAccess && pInst && PH7_VmInstanceOf(pInst->pClass,pArrayAccess) ){
			ph7_class_method *pMeth;
			ph7_value sResult;
			ph7_value sNullIdx;
			int bNoKeyFetch = 0; /* `$o[]` on a native container: no accessor runs */
			ph7_value *apArg[1];
			if( pIdx && VmDimFastFetchCtx(pInstr,iP2) && PH7_VmDimFetchWritable(pInst->pClass)
			 && pInst->iRef > 1 ){
				/* php hands a writable container's element back BY SLOT, and that is what
				 * makes an indirect modification through it land. The `iRef > 1` guard is
				 * the object half of the array path's `pMap->iRef < 2` rule: releasing the
				 * base below drops this stack slot's own reference, and a TEMPORARY
				 * container (`(new ArrayObject([1]))[0]`) would be destroyed with its
				 * storage while the result still views it. Such a base has nothing that
				 * could observe the write anyway, so it takes the accessor's copy. */
				sxu32 nElem = PH7_SplDimElemSlot(&(*pVm),pInst,pIdx,
					/* php's write-context vivification, and only there: a W/RW fetch —
					 * including the `$r = &$ao['k']` and by-ref-foreach shapes iP2 alone
					 * cannot name — creates the missing element, while an unset chain's
					 * intermediate step never does. The RW one warns first. */
					(VmIdxFetchForWrite(pInstr,iP2) && !VM_IDX_IS_UNSET(iP2))
						? (bRmwFetch ? 2 : 1) : 0);
				ph7_value *pElem = (nElem == SXU32_HIGH) ? 0
					: (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nElem);
				if( pElem ){
					PH7_MemObjRelease(pTos);
					PH7_MemObjLoad(pElem,pTos);
					pTos->nIdx = nElem;
					PH7_MemObjRelease(pIdx);
					VM_EXIT_BREAK;
				}
			}
			if( (iP2 == 0 || iP2 == 3 || iP2 == 8) && pIdx == 0 ){
				/* `$obj[]` read — PHP rejects this. */
				PH7_VmThrowError(&(*pVm),0,PH7_CTX_WARNING,
					"Cannot use [] for reading");
				PH7_MemObjRelease(pTos);
				pTos->nIdx = SXU32_HIGH;
				VM_EXIT_BREAK;
			}
			PH7_MemObjInit(&(*pVm),&sResult);
			nGetRef = SXU32_HIGH;
			if( pIdx && (pIdx->sBlob.nFlags & SXBLOB_RDONLY) ){
				/* The key only BORROWS a variable's bytes, and offsetExists() can
				 * rewrite that variable before offsetGet() is handed the same key
				 * (`$o[$k] ?? d`): own them for both calls. */
				SyBlobMakePrivate(&pIdx->sBlob);
			}
			if( iP2 == 4 || iP2 == 6 || iP2 == 3 || iP2 == 8 ){
				/* isset, empty, ??= and `??` all start with offsetExists. */
				pMeth = PH7_ClassExtractMethod(pInst->pClass,
					"offsetExists",sizeof("offsetExists")-1);
				apArg[0] = pIdx;
				if( pMeth ){
					PH7_VmCallDimAccessor(&(*pVm),pInst,pMeth,&sResult,pIdx ? 1 : 0,apArg);
				}
			}else if( iP2 == 5 ){
				pMeth = PH7_ClassExtractMethod(pInst->pClass,
					"offsetUnset",sizeof("offsetUnset")-1);
				apArg[0] = pIdx;
				if( pMeth ){
					PH7_VmCallDimAccessor(&(*pVm),pInst,pMeth,&sResult,pIdx ? 1 : 0,apArg);
				}
			}else{
				pMeth = PH7_ClassExtractMethod(pInst->pClass,
					"offsetGet",sizeof("offsetGet")-1);
				if( pIdx == 0 ){
					/* `$o[] op= v` — the one read that reaches here without a key.
					 * php hands the accessors NULL for the absent offset (its
					 * read_dimension substitutes one), so passing NO argument
					 * turned an assignment php performs into an
					 * ArgumentCountError against the class's own offsetGet.
					 *
					 * Only a USERLAND accessor, though. php's own containers answer
					 * the absent offset in their handler: WeakMap and SplFixedArray
					 * refuse it, and ArrayObject hands back nothing at all -- no
					 * `null` key deprecation, no undefined-key warning. */
					const char *zNoAppend = PH7_SplAppendRefusal(&(*pVm),pInst,"offsetGet");
					if( zNoAppend ){
						char zUse[256];
						if( iP2 == 1 && VmNextIsCompoundAssign(pInstr + 1) ){
							/* `$o[] op= v`: the read answered nothing, so php's
							 * assign-op reports the object as no array (as above) */
							SyString *pName = &pInst->pClass->sName;
							SyBufferFormat(zUse,sizeof(zUse),"Cannot use object of type %.*s as array",
								(int)pName->nByte,pName->zString);
							zNoAppend = zUse;
						}
						PH7_MemObjRelease(pTos);
						pTos->nIdx = SXU32_HIGH;
						rc = VmThrowFromVm(pVm,"Error",zNoAppend,(sxu32)SyStrlen(zNoAppend));
						if( rc == SXERR_ABORT ){ VM_EXIT_ABORT; }
						PH7_THROW_ROUTE_MIDEXPR(rc)
					}
					bNoKeyFetch = pMeth && (pMeth->sFunc.iFlags & VM_FUNC_NATIVE)
						&& PH7_VmDimFetchWritable(pInst->pClass);
					PH7_MemObjInit(&(*pVm),&sNullIdx);
					pIdx = &sNullIdx;
				}
				apArg[0] = pIdx;
				if( pMeth && !bNoKeyFetch ){
					/* A write-context fetch whose offsetGet() THROWS ends the
					 * expression there: no `Indirect modification` notice, no
					 * write-back. And `$o[$k] op= v` is php's ASSIGN_DIM_OP, whose
					 * read answering nothing raises `Cannot use object of type C as
					 * array` over the throw -- so that read runs behind the throw
					 * fence, and the throw becomes the Error's $previous. */
					int bRmwGet = (iP2 == 1) && VmNextIsCompoundAssign(pInstr + 1);
					int bWriteGet = bRmwGet || VmIdxFetchForWrite(pInstr,iP2);
					VmFrame *pResumeIn = pVm->pResumeFrame;
					void *pInlineIn = pVm->pInlineInstr;
					sxu32 nFenceIn = pVm->nThrowFence;
					ph7_class_instance *pExcIn = pVm->pFencedExc, *pHeld = 0;
					sxi32 nBrcIn = pVm->nBoundaryRc;
					sxi32 rcGet;
					if( bRmwGet ){
						pVm->pFencedExc = 0;
						pVm->nThrowFence = SySetUsed(&pVm->aException) + 1;
					}
					/* `&offsetGet()` fetched for writing hands out the variable it
					 * returned, as `&__get` does (pMethodLastRef) */
					pVm->pMethodLastRef = ((pMeth->sFunc.iFlags & VM_FUNC_REF_RETURN)
						&& VmIdxFetchForWrite(pInstr,iP2)) ? &nGetRef : 0;
					rcGet = PH7_VmCallDimAccessor(&(*pVm),pInst,pMeth,&sResult,pIdx ? 1 : 0,apArg);
					pVm->pMethodLastRef = 0;
					if( bRmwGet ){
						pVm->nThrowFence = nFenceIn;
						pHeld = pVm->pFencedExc;
						pVm->pFencedExc = pExcIn;
						if( pHeld && pVm->nBoundaryRc == PH7_ABORT && nBrcIn != PH7_ABORT ){
							PH7_ClassInstanceUnref(pHeld); /* an exit, not a throw */
							pHeld = 0;
						}
						if( pHeld ){
							pVm->nBoundaryRc = nBrcIn; /* nothing was caught in place */
						}
					}
					if( pHeld || (bWriteGet && (rcGet == PH7_EXCEPTION || rcGet == PH7_ABORT
					 || pVm->pResumeFrame != pResumeIn || pVm->pInlineInstr != pInlineIn)) ){
						PH7_MemObjRelease(&sResult);
						if( pIdx ){ PH7_MemObjRelease(pIdx); }
						PH7_MemObjRelease(pTos);
						MemObjSetType(pTos,MEMOBJ_NULL);
						pTos->nIdx = SXU32_HIGH;
						if( pHeld ){
							char zMsg[256];
							sxu32 nMsg = SyBufferFormat(zMsg,sizeof(zMsg),
								"Cannot use object of type %.*s as array",
								(int)pInst->pClass->sName.nByte,pInst->pClass->sName.zString);
							rcGet = PH7_VmThrowFromVmPrev(pVm,"Error",zMsg,nMsg,pHeld);
							PH7_ClassInstanceUnref(pHeld);
						}
						if( rcGet == PH7_ABORT || rcGet == SXERR_ABORT ){ VM_EXIT_ABORT; }
						PH7_THROW_ROUTE_MIDEXPR(rcGet)
					}
				}
			}
			if( iP2 == 4 ){
				/* isset: push MEMOBJ_BOOL so vm_builtin_isset reports the
				 * right truth value AND skips its "Expecting a variable not
				 * a constant" warning (keyed on MEMOBJ_BOOL). */
				int bExists = ph7_value_to_bool(&sResult);
				if( bExists && pIdx && pMeth && (pMeth->sFunc.iFlags & VM_FUNC_NATIVE) ){
					/* php's spl_array has_dimension: with its own offsetExists, isset()
					 * also asks the stored VALUE, and a NULL one is not set -- while
					 * the offsetExists() METHOD still says the key is there. */
					sxu32 nElem = PH7_SplDimElemSlot(&(*pVm),pInst,pIdx,0);
					ph7_value *pElem = (nElem == SXU32_HIGH) ? 0
						: (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nElem);
					if( pElem && (pElem->iFlags & MEMOBJ_NULL) ){
						bExists = 0;
					}
				}
				PH7_MemObjRelease(pTos);
				pTos->nIdx = SXU32_HIGH;
				if( bExists ){
					MemObjSetType(pTos,MEMOBJ_BOOL);
					pTos->x.iVal = 1;
				}else{
					MemObjSetType(pTos,MEMOBJ_NULL);
				}
			}else if( iP2 == 5 ){
				/* offsetUnset return is discarded; push NULL so the trailing
				 * vm_builtin_unset is a harmless no-op. */
				PH7_MemObjRelease(pTos);
				pTos->nIdx = SXU32_HIGH;
				MemObjSetType(pTos,MEMOBJ_NULL);
			}else if( iP2 == 6 || iP2 == 8 ){
				/* empty: if offsetExists is false, push NULL so empty=true
				 * without calling offsetGet. If true, call offsetGet and
				 * push the value so PH7_builtin_empty evaluates emptiness.
				 * `??` (8) needs the identical shape: NULL on a miss so the
				 * coalesce takes the default, the real value on a hit. */
				int bExists = ph7_value_to_bool(&sResult);
				/* offsetExists() may have dropped every other reference to the
				 * container (`$GLOBALS['obj'] = 24`): the slot below was the last,
				 * and offsetGet() still has to be found on and called with it. Hold
				 * our own across the release, as the plain read below does. */
				pInst->iRef++;
				PH7_MemObjRelease(&sResult);
				PH7_MemObjRelease(pTos);
				pTos->nIdx = SXU32_HIGH;
				if( !bExists ){
					MemObjSetType(pTos,MEMOBJ_NULL);
				}else if( iP2 == 6 && pMeth && (pMeth->sFunc.iFlags & VM_FUNC_NATIVE) == 0
				 && VmIsFixedArray(pVm,pInst) ){
					/* php's SplFixedArray has_dimension hands an OVERRIDDEN
					 * offsetExists() answer back as it is, for empty() too: the
					 * value is never asked for, and offsetGet() never runs. */
					MemObjSetType(pTos,MEMOBJ_BOOL);
					pTos->x.iVal = 1;
				}else{
					ph7_class_method *pGet = PH7_ClassExtractMethod(pInst->pClass,
						"offsetGet",sizeof("offsetGet")-1);
					ph7_value sValue;
					if( iP2 == 6 && VmIsFixedArray(pVm,pInst) ){
						/* ...and with its own offsetExists(), the ELEMENT is judged
						 * where it lies: a user offsetGet() is not consulted. */
						ph7_class *pFa = PH7_VmExtractClass(&(*pVm),"SplFixedArray",
							sizeof("SplFixedArray")-1,FALSE,0);
						pGet = pFa ? PH7_ClassExtractMethod(pFa,"offsetGet",sizeof("offsetGet")-1) : pGet;
					}
					PH7_MemObjInit(&(*pVm),&sValue);
					apArg[0] = pIdx;
					if( pGet ){
						PH7_VmCallDimAccessor(&(*pVm),pInst,pGet,&sValue,pIdx ? 1 : 0,apArg);
					}
					PH7_MemObjStore(&sValue,pTos);
					PH7_MemObjRelease(&sValue);
				}
				PH7_ClassInstanceUnref(pInst);
				if( pIdx ){ PH7_MemObjRelease(pIdx); }
				VM_EXIT_BREAK; /* skip the duplicate sResult release below */
			}else if( iP2 == 3 ){
				/* ?? null-coalesce peek: emulate PHP semantics —
				 *   if !offsetExists OR offsetGet() === null → arm
				 *     coalesce slot (NULLC_STORE will call offsetSet)
				 *     and push NULL.
				 *   else → push offsetGet's value (NULLC_JMP skips). */
				int bExists = ph7_value_to_bool(&sResult);
				int bShouldArm = !bExists;
				ph7_value sValue;
				pInst->iRef++;   /* (as the empty()/`??` arm above) */
				PH7_MemObjRelease(&sResult);
				/* Reset any prior arming defensively */
				VmCoalesceDisarm(pVm);
				PH7_MemObjInit(&(*pVm),&sValue);
				if( bExists ){
					ph7_class_method *pGet = PH7_ClassExtractMethod(pInst->pClass,
						"offsetGet",sizeof("offsetGet")-1);
					apArg[0] = pIdx;
					if( pGet ){
						PH7_VmCallDimAccessor(&(*pVm),pInst,pGet,&sValue,pIdx ? 1 : 0,apArg);
					}
					if( sValue.iFlags & MEMOBJ_NULL ){
						bShouldArm = 1;
					}
				}
				PH7_MemObjRelease(pTos);
				pTos->nIdx = SXU32_HIGH;
				if( bShouldArm ){
					/* Arm: remember (object, key) so NULLC_STORE dispatches
					 * to offsetSet. Hold a ref on the instance to survive
					 * intervening expression evaluation. */
					MemObjSetType(pTos,MEMOBJ_NULL);
					if( pIdx ){
						PH7_MemObjStore(pIdx,&pVm->sCoalesceKey);
					}
					pVm->pCoalesceObj = pInst;
					pInst->iRef++;
					pVm->bCoalesceArmed = 1;
				}else{
					PH7_MemObjStore(&sValue,pTos);
				}
				PH7_MemObjRelease(&sValue);
				PH7_ClassInstanceUnref(pInst);
				if( pIdx ){ PH7_MemObjRelease(pIdx); }
				VM_EXIT_BREAK;
			}else{
				/* offsetGet: replace pTos with the returned value.
				 *
				 * The base slot may be the only thing holding this instance — a
				 * TEMPORARY container (`f((new C)['a'])`, a getter's return) dies with
				 * it — and everything below still speaks for the object: the writable
				 * test, php's notice and the read-modify-write arming all read its
				 * CLASS, and the deferred-argument carrier records it. Hold a reference
				 * of our own across the release so none of them is left reading freed
				 * memory. */
				pInst->iRef++;
				PH7_MemObjRelease(pTos);
				PH7_MemObjStore(&sResult,pTos);
				pTos->nIdx = SXU32_HIGH;
				if( iP2 == 1 && VmNextIsCompoundAssign(pInstr + 1) ){
					/* `$o[$k] op= v` is php's ASSIGN_DIM_OP: offsetGet gave the
					 * current value, the op computes on it, and the result goes
					 * back through offsetSet($k, …). PHL had no write-back at
					 * all here — the fetched value carried no slot, so every
					 * compound assign on an ArrayAccess element died on
					 * "Cannot perform assignment on a constant class attribute"
					 * and stored nothing. Arm the scratch slot the op mutates;
					 * its tail (PH7_HOOK_RMW_WRITEBACK) dispatches offsetSet. */
					VmDimRmwArm(&(*pVm),pInst,pIdx,pTos,
						(void *)pStack,(void *)aInstr,(sxu32)(pc + 1));
				}else if( VmIdxFetchForWrite(pInstr,iP2)
				       && (bNoKeyFetch || !PH7_VmDimFetchWritable(pInst->pClass)) ){
					PH7_VmOverloadedElemNotice(&(*pVm),pInst->pClass,pTos);
				}else if( VmIdxFetchForWrite(pInstr,iP2) ){
					/* the accessor handed the element out BY REFERENCE (`&offsetGet()`):
					 * the write that follows lands in it, and the store must not take
					 * this value for a temporary to separate */
					pTos->iFlags |= MEMOBJ_AUX_REFRET;
					if( nGetRef != SXU32_HIGH ){
						pTos->nIdx = nGetRef;   /* the very variable it returned */
					}
				}else if( pInstr->iP2 == 9 ){
					/* A deferred call ARGUMENT. The accessor has just run — php runs it
					 * where the subscript is written, whatever the parameter turns out to
					 * be — but WHICH fetch php performed is the callee's to say, and only
					 * OP_CALL knows: a by-reference parameter makes it a W fetch, which on
					 * a container that can only answer with a VALUE is php's
					 * `Indirect modification of overloaded element` notice and a write
					 * thrown away. Carry the result plus the class that answered it, so the
					 * verdict lands at the call without the accessor running twice or the
					 * argument arriving as NULL. The value would otherwise reach the callee
					 * still SHARING the container's own nested map by COW, and a by-ref
					 * `f($o['a']['b'])` wrote straight into the object php leaves untouched. */
					VmDeferredPath *pPre = VmDeferPathNewPrefetch(&(*pVm),VM_OVER_ELEM,pInst->pClass,0,pTos);
					if( pPre ){
						PH7_MemObjRelease(pTos);
						pTos->x.pOther = pPre;
						pTos->iFlags = MEMOBJ_NULL | MEMOBJ_AUX_DEFPATH;
						pTos->nIdx = SXU32_HIGH;
					}
				}
				PH7_ClassInstanceUnref(pInst);
			}
			PH7_MemObjRelease(&sResult);
			if( pIdx ){
				PH7_MemObjRelease(pIdx);
			}
			VM_EXIT_BREAK;
		}
		/* Object without ArrayAccess: PHP throws fatal Error in all subscript
		 * contexts (read, isset, unset, empty). Match it. A class carrying a
		 * READ handler reaches here only for the unset (iP2 5), which the hook
		 * branch above skips, and words that refusal itself. */
		if( pInst && iP2 == 5 ){
			/* unset($o[$k]) on a handler that really removes something: php's
			 * SimpleXMLElement drops the attribute or the element. Offered the
			 * access before the refusal below. */
			PH7_NativeDimCtx sDim;
			if( PH7_ClassNativeDimStore(pInst,PH7_NATIVE_DIM_UNSET,pIdx,0,&sDim)
			 && sDim.zThrowClass == 0 ){
				if( pIdx ){
					PH7_MemObjRelease(pIdx);
				}
				PH7_MemObjRelease(pTos);
				MemObjSetType(pTos,MEMOBJ_NULL);
				pTos->nIdx = SXU32_HIGH;
				VM_EXIT_BREAK;
			}
		}
		if( pInst ){
			char zMsg[256];
			sxu32 nMsg = PH7_ClassNativeDimRefusal(pInst,
				iP2 == 5 ? PH7_NATIVE_DIM_UNSET : PH7_NATIVE_DIM_WRITE,
				zMsg,sizeof(zMsg));
			rc = VmThrowFromVm(pVm,"Error",zMsg,nMsg);
			if( pIdx ){ PH7_MemObjRelease(pIdx); }
			PH7_MemObjRelease(pTos);
			MemObjSetType(pTos,MEMOBJ_NULL);
			pTos->nIdx = SXU32_HIGH;
			if( rc == SXERR_ABORT ){ VM_EXIT_ABORT; }
			/* `break` used to resume at the NEXT instruction: the catch ran and then
			 * execution carried on inside the try block. */
			PH7_THROW_ROUTE_MIDEXPR(rc)
		}
	}
	if( (iP2 == 1 || iP2 == 3 || VM_IDX_IS_UNSET(iP2)) && (pTos->iFlags & MEMOBJ_HASHMAP) == 0 ){
		{
			/* The base's TYPE decides here, whether or not there is a SLOT behind it.
			 * A write THROUGH a temporary — `f()[0] = 5`, `f()[0][1] = 5` — gets the
			 * same verdict from php; the only difference is that what it writes is
			 * discarded afterwards. PHL skipped the whole screen when the base had no
			 * slot, so `ui()[0] += 5` over an int RESULT ran in silence where php
			 * throws. The temporary is screened and vivified in place, on the stack —
			 * there is nowhere to write it back to. */
			ph7_value *pObj = (pTos->nIdx != SXU32_HIGH)
				? (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pTos->nIdx)
				: pTos;
			if( pObj != 0 ){
				/* php 8 write-context auto-vivify rules: NULL converts to array
				 * silently; FALSE converts with the 8.1 deprecation; any other
				 * scalar base — int/float/true/resource — is php's catchable
				 * "Cannot use a scalar value as an array" Error and the variable
				 * stays untouched (pre-fix the base was silently CONVERTED,
				 * corrupting e.g. `$i = 5; $i[0]++` into array(0 => 6); string
				 * bases were intercepted by the string-offset paths above). */
				/* php auto-converts false to an array with an 8.1 DEPRECATION; PHL
				 * rejects it like any other scalar base (null still auto-vivifies —
				 * it is not a bool). */
				if( !VM_IDX_IS_UNSET(iP2) && pObj != pTos ){
					/* (a reference a typed property holds: the array must fit its type) */
					sxi32 rcAI = VmAutoInitArrayRefusedRef(&(*pVm),pTos->nIdx,pObj);
					if( rcAI != SXRET_OK ){
						VmBoundaryPark(&(*pVm),rcAI);
						if( pIdx ){
							PH7_MemObjRelease(pIdx);
						}
						PH7_MemObjRelease(pTos);
						pTos->nIdx = SXU32_HIGH;
						VM_EXIT_BREAK;
					}
				}
				if( (pObj->iFlags & (MEMOBJ_INT|MEMOBJ_REAL|MEMOBJ_RES|MEMOBJ_BOOL)) != 0 ){
					/* unset() has its own wording for the same base: php's
					 * "Cannot unset offset in a non-array variable". */
					const char *zErr = VM_IDX_IS_UNSET(iP2)
						? "Cannot unset offset in a non-array variable"
						: "Cannot use a scalar value as an array";
					SyBlob sErrMsg;
					SyBlobInit(&sErrMsg,&pVm->sAllocator);
					SyBlobAppend(&sErrMsg,zErr,(sxu32)SyStrlen(zErr));
					VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"Error",sizeof("Error")-1,&sErrMsg));
					if( pIdx ){
						PH7_MemObjRelease(pIdx);
					}
					PH7_MemObjRelease(pTos);
					pTos->nIdx = SXU32_HIGH;
					VM_EXIT_BREAK;
				}
				/* unset() CREATES NOTHING: a null/undefined base stays null where PHL
				 * converted it to an empty array (`$n = null; unset($n[0]);` left
				 * $n === []), which is also what materialised the missing intermediate
				 * in `unset($a["y"]["z"])`. Leaving the base alone, the lookup below
				 * misses, the tail loads NULL with no slot index, and the trailing
				 * unset() builtin is the no-op php's is. */
				if( !VM_IDX_IS_UNSET(iP2) ){
					PH7_MemObjToHashmap(pObj);
					if( pObj != pTos ){
						PH7_MemObjLoad(pObj,pTos);
					}
				}
			}
		}
	}
	rc = SXERR_NOTFOUND; /* Assume the index is invalid */
	/* php DEPRECATES both a null offset and a lossy-float subscript (then normalizes
	 * "" / truncates). PHL now matches php on the NULL offset (deprecate + coerce to
	 * the "" key) but still rejects the lossy-FLOAT subscript with a TypeError on
	 * a READ or WRITE (iP2 0/1) — the recorded non-deprecated-surface policy. Both
	 * stay lenient in isset()/empty()/`??`/unset(), where a throw would be wrong. */
	/* An object/array key is rejected in EVERY context, including isset()/empty()/
	 * unset() where php still throws (only the wording changes) — unlike the
	 * null/float deprecations below, which stay lenient there. A resource key is
	 * accepted with a warning and becomes its integer id. */
	if( (pTos->iFlags & MEMOBJ_HASHMAP) && pIdx ){
		SyBlob sTypeMsg;
		if( VmOffsetTypeRejected(&(*pVm),pIdx,iP2,&sTypeMsg) ){
			/* Routed as a mid-expression throw, like the STRING arm above: this
			 * opcode is not a call boundary, so PARKING it let the rest of the
			 * expression run first — `str_repeat($a[$obj], 2)` reached the builtin
			 * with the NULL the abandoned read left and died on its ZPP TypeError
			 * instead, and a CAUGHT one still ran the enclosing call afterwards. */
			rc = VmThrowBuiltinError(&(*pVm),"TypeError",sizeof("TypeError")-1,&sTypeMsg);
			PH7_MemObjRelease(pIdx);
			PH7_MemObjRelease(pTos);
			MemObjSetType(pTos,MEMOBJ_NULL);
			pTos->nIdx = SXU32_HIGH;
			if( rc == SXERR_ABORT ){ VM_EXIT_ABORT; }
			PH7_THROW_ROUTE_MIDEXPR(rc)
		}
		PH7_VmOffsetResourceWarn(&(*pVm),pIdx);
	}
	if( (pTos->iFlags & MEMOBJ_HASHMAP) && pIdx ){
		/* php DEPRECATES a null offset in EVERY subscript context except unset()
		 * (iP2==5), then normalizes it to the "" key — read, write, isset (4),
		 * empty (6), `??`/`??=` (3), the coalesce-chain probe (8), destructure
		 * (2/7). Emit it here so all of them get it, not just read/write; the
		 * lookup/insert below casts NULL->"", and a plain read miss then warns
		 * `Undefined array key ""` on the now-string pIdx (php's exact pair). */
		if( (pIdx->iFlags & MEMOBJ_NULL) && !VM_IDX_IS_UNSET(iP2) ){
			PH7_VmNullOffsetDeprecate(&(*pVm),pIdx);
		}
		/* A lossy-FLOAT subscript stays a rejected TypeError on a READ or WRITE
		 * (iP2 0/1) — the recorded non-deprecated-surface policy; the lenient
		 * contexts (isset/empty/??/unset) truncate quietly as php's value does. */
		/* The out-of-range cast warning is php's in EVERY context, isset() and
		 * unset() included; only the read/write refuses the lossy case. */
		if( PH7_VmFloatKeyLossy(&(*pVm),pIdx) && (iP2 == 0 || iP2 == 1) ){
			SyBlob sErrMsg;
			SyBlobInit(&sErrMsg,&pVm->sAllocator);
			SyBlobAppend(&sErrMsg,"Cannot access offset of type float on array",
				sizeof("Cannot access offset of type float on array")-1);
			VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"TypeError",sizeof("TypeError")-1,&sErrMsg));
			PH7_MemObjRelease(pIdx);
			PH7_MemObjRelease(pTos);
			pTos->nIdx = SXU32_HIGH;
			VM_EXIT_BREAK;
		}
	}
	if( pTos->iFlags & MEMOBJ_HASHMAP ){
		if( iP2 == 1 || VM_IDX_IS_UNSET(iP2) ){
			/* Write-context access (iP2 = create-if-missing).  COW-separate
			 * the parent so nested writes like $b[0][0] = 99 don't leak
			 * through shared outer arrays.  Read-only loads (iP2 == 0) must
			 * NOT separate — that would defeat COW on every element read.
			 * iP2=5 is unset-context, treated like iP2=1 for arrays so the
			 * trailing unset() builtin can drop the slot via pTos->nIdx. */
			PH7_HashmapCowSeparate(&(*pVm),pTos);
		}
		/* Point to the hashmap */
		pMap = (ph7_hashmap *)pTos->x.pOther;
		if( pIdx ){
			/* Load the desired entry. Only unset() needs its NODE (to unlink
			 * it); every other context works on the value slot, which is all a
			 * list kept without nodes can hand out. */
			pNode = 0;
			if( iP2 == VM_IDX_CTX_UNSET ){
				rc = PH7_HashmapLookup(pMap,pIdx,&pNode);
			}else{
				rc = PH7_HashmapLookupSlot(pMap,pIdx,&nSlot);
			}
		}
		if( iP2 == 3 ){
			/* Null coalescing assign peek mode: separate only when we will
			 * actually write back. If the looked-up value is non-null, the
			 * caller's NULLC_JMP will short-circuit and no store happens, so
			 * the parent can stay shared. If the value is null or the key is
			 * missing, separate and re-lookup so the upcoming NULLC_STORE
			 * writes into our own copy. Inner levels of a nested LHS still
			 * use iP2 == 1 (eager separation), which keeps the cascade
			 * correct for the outermost write. */
			int needWrite = (rc != SXRET_OK);
			if( !needWrite ){
				ph7_value *pVal = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nSlot);
				if( pVal == 0 || (pVal->iFlags & MEMOBJ_NULL) ){
					needWrite = 1;
				}
			}
			if( needWrite ){
				PH7_HashmapCowSeparate(&(*pVm),pTos);
				if( pMap != (ph7_hashmap *)pTos->x.pOther ){
					/* The map was actually copied — re-lookup so nSlot is
					 * the new map's element. */
					pMap = (ph7_hashmap *)pTos->x.pOther;
					if( pIdx ){
						rc = PH7_HashmapLookupSlot(pMap,pIdx,&nSlot);
					}
				}
			}
		}
		/* iP2 == 5 (unset) is deliberately NOT here: php's unset() never creates
		 * the key it is about to remove, so a MISS must stay a miss. The
		 * insert-then-unset round trip was invisible on the LAST step but left
		 * every INTERMEDIATE behind -- `unset($a["y"]["z"])` grew an empty
		 * $a["y"]. The COW separation the unset context needs happened above and
		 * does not depend on this insert. */
		if( bRmwFetch && rc != SXRET_OK && pIdx && !VmIdxFeedsCoalesce(pInstr) ){
			/* php's read half missed, and php says so BEFORE it creates the key
			 * (zend_undefined_offset_write): a handler that throws on the warning
			 * leaves the array as it was. Warning after the vivification below kept
			 * the new NULL element -- and a new global -- behind the exception. */
			sxi32 nBrcIn = pVm->nBoundaryRc;
			VmIdxMissWarn(&(*pVm),pTos,pIdx);
			if( pVm->nBoundaryRc != nBrcIn ){
				bRmwThrew = 1; /* the throw is parked: create nothing */
			}
		}
		if( rc != SXRET_OK && !bRmwThrew && (iP2 == 1 || iP2 == 3) ){
			/* Create a new empty entry */
			rc = PH7_HashmapInsert(pMap,pIdx,0);
			if( rc == SXRET_OK ){
				/* Point to the last inserted entry -- which a new global is not:
				 * VmGlobalsPlaceCv may have moved it to its compiled place. */
				PH7_HashmapLastSlot(pMap,&nSlot);
				if( pMap == pVm->pGlobal && pIdx ){
					PH7_HashmapLookupSlot(pMap,pIdx,&nSlot);
				}
			}else{
				/* An append lvalue (`$a[][...] = v`) whose saturated auto-index
				 * is occupied threw php's catchable Error. Dispatch it here —
				 * falling through with a stale pMap->pTail is what silently
				 * overwrote $a[PHP_INT_MAX]. */
				PH7_DISPATCH_ENFORCE_RC(rc)
			}
		}
	}
	if( pIdx && rc != SXRET_OK && (iP2 == 2 || iP2 == 7 || iP2 == 0)
	 && (pTos->iFlags & MEMOBJ_HASHMAP)
	 && !VmIdxFeedsCoalesce(pInstr) ){
		/* `$a['k'] ?? $d` compiles its LHS as a plain read (iP2 == 0) followed
		 * by NULLC/NULLC_JMP — php does NOT warn there, so peek ahead and stay
		 * silent (same guard the magic-accessor read path uses). */
		/* php warns when a missing key is READ (iP2 == 0), destructured -- both
		 * positionally (iP2 == 2) and by KEY (iP2 == 7, which used to stay silent
		 * where php says `Undefined array key "k"` for `['k' => $v] = []`). The
		 * READ half of a read-modify-write warned above, before its insert.
		 * isset/empty/??/unset (iP2 3-6) and plain write-context
		 * vivification (iP2 == 1) stay silent, as does a read on a non-array
		 * base (already diagnosed above). php prints an INT key bare and a
		 * STRING key quoted, and it decides which one the key IS by the same fold
		 * the lookup just used: `$a["10"]` looked for the INTEGER key 10, so php
		 * says `Undefined array key 10`. PHL rendered the operand as WRITTEN --
		 * quoting every string and, worse, printing `$a[false]` as the "" key it
		 * never looked in (false is the integer key 0). The canonical-numeric rule
		 * is the hashmap's own, so ask it rather than re-derive it. */
		VmIdxMissWarn(&(*pVm),pTos,pIdx);
	}
	if( (pTos->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_STRING|MEMOBJ_OBJ)) == 0
	 && iP2 == 0
	 && !VmIdxFeedsCoalesce(pInstr) ){
		/* Subscripting a scalar base is a WARNING in php ("Trying to access array offset
		 * on int") that yields NULL. PH7 yielded NULL in silence. (NOT for iP2 == 2, the
		 * fetch a NESTED destructuring level makes: php never subscripts there -- its
		 * outer list already answered that position with NULL and warned once for it --
		 * so a second sentence about the same byte is one php does not print.) */
		VmErrorFormat(&(*pVm),PH7_CTX_WARNING,"Trying to access array offset on %s",
			VmArithValueName(pTos));
	}
	if( iP2 == VM_IDX_CTX_UNSET && rc == SXRET_OK && pNode != 0
	 && (pTos->iFlags & MEMOBJ_HASHMAP) ){
		/* php's `unset($a[k])` removes the ELEMENT. PH7 left the element's value slot
		 * on the stack and let the trailing unset() builtin drop it — but dropping a
		 * SLOT unlinks everything that holds it, so `$r = &$a['k']; unset($a['k']);`
		 * destroyed $r too (`Undefined variable $r`) where php leaves it reading the
		 * value it still refers to. Unlink the node itself, which releases the value
		 * only when this element was its last holder, and leave the builtin nothing. */
		ph7_hashmap *pTarget = (ph7_hashmap *)pTos->x.pOther;
		int bDone = 0;
		if( pTarget == pVm->pGlobal && pIdx ){
			/* `$GLOBALS['x']` IS the global $x, so this is an unset of the NAME: it has
			 * to drop the symbol-table entry as well as this node, and it must not
			 * destroy the value another holder still refers to — exactly what
			 * VmUnsetVarByName does for `unset($x)`. A superglobal has no entry in the
			 * global frame: PH7_VmSuperUnset drops it the way unset($_GET) does. */
			VmFrame *pGlobalFrame = pVm->pFrame;
			SyHashEntry *pNameEntry;
			while( pGlobalFrame->pParent ){
				pGlobalFrame = pGlobalFrame->pParent;
			}
			if( (pIdx->iFlags & MEMOBJ_STRING) == 0 ){
				PH7_MemObjToString(pIdx);
			}
			pNameEntry = SyHashGet(&pGlobalFrame->hVar,
				(const void *)SyBlobData(&pIdx->sBlob),SyBlobLength(&pIdx->sBlob));
			if( pNameEntry == 0 && pNode->nValIdx != pVm->nGlobalIdx
			 && PH7_VmSuperGet(&(*pVm),(const char *)SyBlobData(&pIdx->sBlob),SyBlobLength(&pIdx->sBlob)) ){
				/* A superglobal listed here: unset($GLOBALS['_GET']) is unset($_GET). */
				PH7_VmSuperUnset(&(*pVm),(const char *)SyBlobData(&pIdx->sBlob),SyBlobLength(&pIdx->sBlob));
				bDone = 1;
			}else if( pNameEntry ){
				sxi32 rcUnset = VmUnsetVarByNameEx(&(*pVm),pGlobalFrame,
					(const char *)SyBlobData(&pIdx->sBlob),SyBlobLength(&pIdx->sBlob),FALSE);
				bDone = 1;
				if( rcUnset == PH7_ABORT ){
					PH7_MemObjRelease(pIdx);
					VM_EXIT_ABORT;
				}
			}
		}
		if( !bDone ){
			PH7_HashmapUnlinkNode(pNode,TRUE);
		}
		if( pIdx ){
			PH7_MemObjRelease(pIdx);
		}
		PH7_MemObjRelease(pTos);
		MemObjSetType(pTos,MEMOBJ_NULL);
		pTos->nIdx = SXU32_HIGH;
		VM_EXIT_BREAK;
	}
	if( pIdx ){
		PH7_MemObjRelease(pIdx);
	}
	if( rc == SXRET_OK ){
		/* Load entry contents */
		if( pNode ){
			nSlot = pNode->nValIdx; /* a write or peek mode found (or made) the node */
		}
		if( pMap->iRef < 2 ){
			/* TICKET 1433-42: Array will be deleted shortly,so we will make a copy
			 * of the entry value,rather than pointing to it.
			 */
			pTos->nIdx = SXU32_HIGH;
			PH7_HashmapExtractSlotValue(pMap,nSlot,pTos,TRUE);
		}else{
			pTos->nIdx = nSlot;
			PH7_HashmapExtractSlotValue(pMap,nSlot,pTos,FALSE);
			PH7_HashmapUnref(pMap);
		}
	}else{
		/* No such entry,load NULL */
		PH7_MemObjRelease(pTos);
		pTos->nIdx = SXU32_HIGH;
	}
	if( iP2 == 4 && (pTos->iFlags & MEMOBJ_NULL) == 0 ){
		/* isset() context: reduce a found element to the same non-null marker the
		 * ArrayAccess arm above pushes. A TEMPORARY array (a call's return value,
		 * or an accessor's -- `isset(f()['k'])`, `isset($o->magic['k'])`) leaves no
		 * variable index behind, and the trailing builtin read that as a CONSTANT
		 * and warned about it; php's isset() is a language construct with no such
		 * diagnostic. */
		PH7_MemObjRelease(pTos);
		pTos->x.iVal = 1;
		MemObjSetType(pTos,MEMOBJ_BOOL);
		pTos->nIdx = SXU32_HIGH;
	}
	VM_EXIT_BREAK;
	VM_EXIT_BREAK;
}

/*
 * OP_LOAD_MAP: body moved verbatim from the OP_LOAD_MAP arm of
 * VmByteCodeExecBody; arm-terminal breaks became VM_EXIT_BREAK.
 */
PH7_PRIVATE VmOpRc VmExecOpLoadMap(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr)
{
	ph7_value *pTos = pState->pTos;
	ph7_value *pStack = pState->pStack;
	VmInstr *aInstr = pState->aInstr;
	sxi32 pc = pState->pc;
	sxi32 rc;
	SXUNUSED(pInstr); SXUNUSED(pStack); SXUNUSED(aInstr); SXUNUSED(rc);
	ph7_hashmap *pMap;
	/* Allocate a new hashmap instance */
	pMap = PH7_NewHashmap(&(*pVm),0,0);
	if( pMap == 0 ){
		VmErrorFormat(&(*pVm),PH7_CTX_ERR,
			"Fatal, PH7 engine is running out of memory while loading array at instruction #:%d",pc);
		VM_EXIT_ABORT;
	}
	if( pInstr->iP1 > 0 ){
		ph7_value *pEntry = &pTos[-pInstr->iP1+1]; /* Point to the first entry */
		sxi32 rcSpread = SXRET_OK;
		/* Perform the insertion */
		while( pEntry < pTos ){
			if( pEntry[1].iFlags & MEMOBJ_AUX_SPREAD ){
				/* Array unpacking: '...$expr'. Merge entries with PHP 8.1
				 * semantics — string keys preserved (later wins), int keys
				 * renumbered. Same routine that backs array_merge. */
				if( pEntry[1].iFlags & MEMOBJ_HASHMAP ){
					sxi32 rcMerge = PH7_HashmapMerge((ph7_hashmap *)pEntry[1].x.pOther,pMap);
					if( rcMerge != SXRET_OK ){
						/* Merge failure (OOM): match the PH7_NewHashmap OOM
						 * path — emit fatal and abort, leaving no partial
						 * map dangling. */
						VmErrorFormat(&(*pVm),PH7_CTX_ERR,
							"Fatal, PH7 engine is running out of memory while spreading array at instruction #:%d",pc);
						rcSpread = PH7_ABORT;
						break;
					}
				}else if( (pInstr->iP2 & PH7_LOADMAP_CONSTEXPR)
				       && pVm->pConstCycleAttr && pVm->nConstEvalDepth > 0 ){
					/* The NULL a self-referencing constant loaded (VmClassConstEvalOnDemand):
					 * the cycle is the error, raised by the outermost evaluation, and
					 * nothing the rest of the expression would have said happens. */
				}else if( pInstr->iP2 & PH7_LOADMAP_CONSTEXPR ){
					/* a constant expression's walker spreads arrays only */
					rcSpread = VmThrowFixedError(&(*pVm),"Error",
						"Only arrays can be unpacked in constant expression");
					break;
				}else if( VmValueIsTraversable(pVm,&pEntry[1]) ){
					/* Traversable unpacking (PHP 8.1): walk it into the map using the
					 * same key rules as array spread (string keys kept, int renumbered). */
					sxi32 rcW = PH7_VmIteratorWalk(&(*pVm),&pEntry[1],VmSpreadMergeStep,pMap);
					if( rcW == PH7_EXCEPTION || rcW == PH7_ABORT ){
						rcSpread = rcW;
						break;
					}
				}else{
					/* Throw a catchable Error matching PHP semantics. */
					rcSpread = VmThrowSpreadError(&(*pVm),&pEntry[1],0);
					break;
				}
			}else if( pEntry[1].iFlags & MEMOBJ_REFERENCE ){
				/* Insertion by reference */
				sxi32 rcIns = PH7_HashmapInsertByRef(pMap,
					(pEntry->iFlags & MEMOBJ_NULL) ? 0 /* Automatic index assign */ : pEntry,
					(sxu32)pEntry[1].x.iVal
					);
				if( rcIns == PH7_EXCEPTION || rcIns == PH7_ABORT ){
					/* an append past PHP_INT_MAX threw: the literal ends there */
					rcSpread = rcIns;
					break;
				}
			}else{
				sxi32 rcIns;
				/* An explicit key: the pair's own diagnostics, unless a key check
				 * after the pair (OP_NOOP PH7_NOOP_ARRAYKEY) already ran them and
				 * left a plain key behind */
				sxi32 rcKey = PH7_VmArrayLiteralKey(&(*pVm),pEntry);
				if( rcKey != SXRET_OK ){
					/* ...and the literal ends there, as php's does at the pair
					 * that threw: routed like a spread refusal, never parked
					 * while later pairs go on to throw */
					rcSpread = rcKey;
					break;
				}
				/* Standard insertion */
				rcIns = PH7_HashmapInsert(pMap,
					(pEntry->iFlags & MEMOBJ_AUX_NOKEY) ? 0 /* Automatic index assign */ : pEntry,
					&pEntry[1]
				);
				if( rcIns == PH7_EXCEPTION || rcIns == PH7_ABORT ){
					rcSpread = rcIns;
					break;
				}
			}
			/* Next pair on the stack */
			pEntry += 2;
		}
		/* Pop P1 elements */
		VmPopOperand(&pTos,pInstr->iP1);
		if( rcSpread != SXRET_OK ){
			/* Discard the partially-built map and propagate the exception. */
			PH7_HashmapRelease(pMap,TRUE);
			if( rcSpread == PH7_ABORT ){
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
	}
	/* Push the hashmap */
	pTos++;
	pTos->nIdx = SXU32_HIGH;
	pTos->x.pOther = pMap;
	MemObjSetType(pTos,MEMOBJ_HASHMAP);
	VM_EXIT_BREAK;
	VM_EXIT_BREAK;
}

/*
 * Can `$o[$k]` be READ at all? php's read_dimension is either the class's own
 * native handler -- which a class may carry WITHOUT implementing ArrayAccess,
 * php's DOMNodeList -- or the standard one, which needs the interface. Neither
 * is php's `Cannot use object of type C as array`.
 */
static int VmObjectDimReadable(ph7_vm *pVm,ph7_class_instance *pInst)
{
	if( pInst == 0 ){
		return 0;
	}
	return PH7_ClassHasNativeDim(pInst->pClass)
	    || (pVm->pArrayAccessClass && PH7_VmInstanceOf(pInst->pClass,pVm->pArrayAccessClass));
}
/*
 * One such READ, into pOut (which the caller inits and owns). The native
 * handler comes first for the same reason it does at the subscript opcode: php
 * implements the interface THROUGH the handler. A refusal is dropped here --
 * the only caller indexes 0..N-1 of its own target list, which no handler
 * refuses -- and pOut is simply left as it was.
 *
 * Answers the accessor's own status so a caller reading a RUN of positions can
 * stop where php stops: a userland offsetGet that THROWS abandons the rest of
 * the destructure, leaving every later target at its previous value.
 */
static sxi32 VmObjectDimRead(ph7_vm *pVm,ph7_class_instance *pInst,ph7_value *pKey,ph7_value *pOut)
{
	ph7_class_method *pGet;
	sxi32 rcCall;
	if( PH7_ClassHasNativeDim(pInst->pClass) ){
		PH7_NativeDimCtx sDim;
		sDim.iMode = PH7_NATIVE_DIM_READ;
		sDim.pOffset = pKey;
		sDim.pResult = pOut;
		sDim.zThrowClass = 0;
		sDim.zThrowMsg[0] = 0;
		sDim.bStored = 0;
		sDim.bIsCtx = 0;
		sDim.bWriteCtx = 0;
		PH7_ClassNativeDim(pInst,&sDim);
		return SXRET_OK;
	}
	pGet = PH7_ClassExtractMethod(pInst->pClass,"offsetGet",sizeof("offsetGet")-1);
	if( pGet == 0 ){
		return SXRET_OK;
	}
	{
		ph7_value *apArg[1];
		apArg[0] = pKey;
		rcCall = PH7_VmCallDimAccessor(&(*pVm),pInst,pGet,pOut,1,apArg);
	}
	return (rcCall == PH7_EXCEPTION || pVm->nBoundaryRc != 0) ? PH7_EXCEPTION : SXRET_OK;
}
/*
 * OP_LOAD_LIST: body moved verbatim from the OP_LOAD_LIST arm of
 * VmByteCodeExecBody; arm-terminal breaks became VM_EXIT_BREAK.
 */
PH7_PRIVATE VmOpRc VmExecOpLoadList(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr)
{
	ph7_value *pTos = pState->pTos;
	ph7_value *pStack = pState->pStack;
	VmInstr *aInstr = pState->aInstr;
	sxi32 pc = pState->pc;
	sxi32 rc;
	SXUNUSED(pInstr); SXUNUSED(pStack); SXUNUSED(aInstr); SXUNUSED(rc);
	ph7_value *pEntry;
	sxi32 rcEnforce = SXRET_OK;
	if( pInstr->iP1 <= 0 ){
		/* Empty list,break immediately */
		VM_EXIT_BREAK;
	}
	pEntry = &pTos[-pInstr->iP1+1];
#ifdef UNTRUST
	if( &pEntry[-1] < pStack ){
		VM_EXIT_ABORT;
	}
#endif
	if( pEntry[-1].iFlags & MEMOBJ_HASHMAP ){
		ph7_hashmap *pMap = (ph7_hashmap *)pEntry[-1].x.pOther;
		sxu32 nSlot = 0;
		ph7_value sKey,*pObj;
		/* Start Copying */
		PH7_MemObjInitFromInt(&(*pVm),&sKey,0);
		while( pEntry <= pTos ){
			if( pEntry->nIdx != SXU32_HIGH /* Variable not constant */  ){
				rc = PH7_HashmapLookupSlot(pMap,&sKey,&nSlot);
				if( (pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pEntry->nIdx)) != 0 ){
					int bTyped = PH7_VM_STORE_FILTERED(pVm,pEntry->nIdx);
					if( rc != SXRET_OK ){
						/* Undefined array key */
						char zMsg[128];
						SyBufferFormat(zMsg,sizeof(zMsg),"Undefined array key %d",(int)sKey.x.iVal);
						PH7_VmThrowError(&(*pVm),0,PH7_CTX_WARNING,zMsg);
					}
					if( !bTyped ){
						if( rc == SXRET_OK ){
							/* Store the element's value */
							PH7_HashmapExtractSlotValue(pMap,nSlot,pObj,TRUE);
						}else{
							PH7_MemObjRelease(pObj);
						}
					}else{
						/* Typed/readonly property target (`[$o->p] = [...]`): a
						 * direct slot write would bypass the typed-slot table, so
						 * enforce on a temp first — a TypeError leaves the property
						 * untouched, and a missing key assigns null, which a
						 * non-nullable type rejects exactly like php (warning, then
						 * "Cannot assign null to property ... of type ..."). */
						ph7_value sVal;
						PH7_MemObjInit(&(*pVm),&sVal);
						if( rc == SXRET_OK ){
							PH7_HashmapExtractSlotValue(pMap,nSlot,&sVal,TRUE);
						}
						rcEnforce = VmEnforcePropertyTypeOnStore(&(*pVm),pEntry->nIdx,&sVal,0);
						if( rcEnforce != SXRET_OK ){
							/* Thrown: stop assigning (php aborts the list at the
							 * first failing element), settle the stack, route. */
							PH7_MemObjRelease(&sVal);
							break;
						}
						PH7_MemObjStore(&sVal,pObj);
						PH7_MemObjRelease(&sVal);
					}
				}
			}
			sKey.x.iVal++; /* Next numeric index */
			pEntry++;
		}
	}else if( (pEntry[-1].iFlags & MEMOBJ_OBJ) && pEntry[-1].x.pOther ){
		/* php destructures an OBJECT through its read_dimension handler, one
		 * READ per POSITION -- `[$a, , $c] = $o` asks for 0 and 2 and never 1 --
		 * so an ArrayObject, an SplFixedArray and (since the handler landed) a
		 * DOMNodeList all come apart the way an array does. PHL treated every
		 * object as a non-array source: it warned `Cannot use object as array`
		 * and assigned NULL to every target, so `[$first, $second] = $list` --
		 * the shape every modern DOM and SPL example is written in -- silently
		 * produced two nulls. An object with NO dimension reader is php's
		 * catchable Error rather than that warning, and it is raised before any
		 * target is touched. (The KEYED spelling `['k' => $a] = $o` never came
		 * here: the compiler routes it through OP_LOAD_IDX, which has had the
		 * accessor dispatch all along.) */
		ph7_class_instance *pInst = (ph7_class_instance *)pEntry[-1].x.pOther;
		ph7_value sKey;
		if( !VmObjectDimReadable(&(*pVm),pInst) ){
			/* Routed mid-expression, like every other catchable Error raised from
			 * an opcode that is not a call boundary: the destructure is abandoned
			 * and an enclosing try in THIS frame lands on its own handler. Settle
			 * the targets AND the source first — the statement's OP_POP is skipped
			 * when a catch resumes at the landing pad. */
			char zMsg[256];
			SyString *pName = &pInst->pClass->sName;
			sxu32 nMsg = SyBufferFormat(zMsg,sizeof(zMsg),
				"Cannot use object of type %.*s as array",
				(int)pName->nByte,pName->zString);
			rc = VmThrowFromVm(&(*pVm),"Error",zMsg,nMsg);
			VmPopOperand(&pTos,pInstr->iP1 + 1);
			if( rc == SXERR_ABORT ){ VM_EXIT_ABORT; }
			PH7_THROW_ROUTE_MIDEXPR(rc)
		}else{
			PH7_MemObjInitFromInt(&(*pVm),&sKey,0);
			while( pEntry <= pTos ){
				if( pEntry->nIdx != SXU32_HIGH /* Variable not constant */ ){
					sxu32 nSlot = pEntry->nIdx;
					int bTyped = PH7_VM_STORE_FILTERED(pVm,nSlot);
					ph7_value sVal,*pObj;
					PH7_MemObjInit(&(*pVm),&sVal);
					if( VmObjectDimRead(&(*pVm),pInst,&sKey,&sVal) != SXRET_OK ){
						/* The accessor threw: php abandons the destructure there,
						 * so every later target keeps the value it had -- and this
						 * target does too, since php assigns nothing for the read
						 * that failed. */
						PH7_MemObjRelease(&sVal);
						rcEnforce = PH7_EXCEPTION;
						break;
					}
					if( bTyped ){
						/* Same rule as the array source's typed target: enforce on
						 * the temp so a TypeError leaves the property untouched. */
						rcEnforce = VmEnforcePropertyTypeOnStore(&(*pVm),nSlot,&sVal,0);
						if( rcEnforce != SXRET_OK ){
							PH7_MemObjRelease(&sVal);
							break;
						}
					}
					/* Re-fetch AFTER the read: a userland offsetGet can reserve
					 * slots, which used to relocate every pointer into the pool.
					 * Redundant now the table is segmented; left for the harvest
					 * sweep. */
					pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nSlot);
					if( pObj ){
						PH7_MemObjStore(&sVal,pObj);
					}
					PH7_MemObjRelease(&sVal);
				}
				sKey.x.iVal++; /* Next numeric index */
				pEntry++;
			}
			PH7_MemObjRelease(&sKey);
		}
	}else{
		/* Source is not an array: php warns first (silencing ONLY null — a bool
		 * source warns too, php 8), then assigns null to every target. A typed
		 * property target receives that null THROUGH enforcement, so a
		 * non-nullable type throws "Cannot assign null to property ..." exactly
		 * like php instead of silently nulling the slot. PHL DIVERGENCE: bool
		 * FALSE stays silent (php warns) — it is the end-of-array sentinel of
		 * the documented each() extension's `while (list(..) = each($a))`
		 * idiom, which would otherwise warn on every normal loop exit. */
		ph7_value *pObj;
		int bFalseSrc = (pTos[-pInstr->iP1].iFlags & MEMOBJ_BOOL) != 0
			&& pTos[-pInstr->iP1].x.iVal == 0;
		sxi32 nWarn = (pTos[-pInstr->iP1].iFlags & MEMOBJ_NULL) == 0 && !bFalseSrc
			? pInstr->iP2 : 0;
		/* php asks the non-array source for each POSITION it means to fill, so the
		 * warning is per ENTRY and not one for the whole list, which is what this
		 * used to raise. An EMPTY slot fills nothing and is not counted -- P2 carries
		 * the count the compiler made. */
		while( nWarn > 0 ){
			VmWarnCannotUseAsArray(&(*pVm),pTos[-pInstr->iP1].iFlags);
			nWarn--;
		}
		while( pEntry <= pTos ){
			if( pEntry->nIdx != SXU32_HIGH ){
				if( (pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pEntry->nIdx)) != 0 ){
					int bTyped = PH7_VM_STORE_FILTERED(pVm,pEntry->nIdx);
					if( !bTyped ){
						PH7_MemObjRelease(pObj);
					}else{
						ph7_value sVal;
						PH7_MemObjInit(&(*pVm),&sVal);
						rcEnforce = VmEnforcePropertyTypeOnStore(&(*pVm),pEntry->nIdx,&sVal,0);
						if( rcEnforce != SXRET_OK ){
							PH7_MemObjRelease(&sVal);
							break;
						}
						PH7_MemObjStore(&sVal,pObj);
						PH7_MemObjRelease(&sVal);
					}
				}
			}
			pEntry++;
		}
	}
	if( rcEnforce != SXRET_OK ){
		/* Settle this op's own operands: the P1 entries AND the source value —
		 * its statement-level OP_POP is skipped when a catch resumes at the
		 * landing pad, so leaving it would leak one operand slot per caught
		 * throw. A NESTED destructure can still have the outer list's operands
		 * abandoned above the try's base, so on an in-place catch drain to the
		 * catching try's recorded depth (like the fetch-point router and the
		 * generator inject path), not just our own pops. */
		VmPopOperand(&pTos,pInstr->iP1 + 1);
		if( rcEnforce == PH7_ABORT ){
			VM_EXIT_ABORT;
		}
		{
			sxi32 _iRpL;
			PH7_INLINE_RESUME_BREAK()
			if( VmRecordedResume(pVm,&_iRpL,pState->pEntryFrame,aInstr) ){
				PH7_RESUME_DRAIN()
				pc = _iRpL;
				VM_EXIT_BREAK;
			}
		}
		VM_EXIT_EXCEPTION;
	}
	VmPopOperand(&pTos,pInstr->iP1);
	VM_EXIT_BREAK;
	VM_EXIT_BREAK;
}

/*
 * OP_UNSET_VAR: body moved verbatim from the OP_UNSET_VAR arm of
 * VmByteCodeExecBody; arm-terminal breaks became VM_EXIT_BREAK.
 */
PH7_PRIVATE VmOpRc VmExecOpUnsetVar(ph7_vm *pVm,VmExecState *pState,VmInstr *pInstr)
{
	ph7_value *pTos = pState->pTos;
	ph7_value *pStack = pState->pStack;
	VmInstr *aInstr = pState->aInstr;
	sxi32 pc = pState->pc;
	sxi32 rc;
	SXUNUSED(pInstr); SXUNUSED(pStack); SXUNUSED(aInstr); SXUNUSED(rc);
	/* unset($name): p3 is the variable name. Drops the NAME only — see VmUnsetVarByName.
	 * With iP1 set the name was computed (`unset($$n)`, `unset(${"a" . $b})`): it is
	 * the string on top of the stack, popped here. */
	SyString *pName = (SyString *)pInstr->p3;
	SyString sDyn;
	if( pInstr->iP1 ){
		if( pTos < pStack ){
			VM_EXIT_ABORT;
		}
		{
			/* the user-visible cast: an array warns, and a __toString() that throws
			 * ends the unset there -- php unsets nothing, where the silent cast
			 * went on to unset `${""}` */
			sxi32 rcSv = PH7_MemObjToStringUV(pTos);
			PH7_DISPATCH_TOSTRING_RC(rcSv)
		}
		SyStringInitFromBuf(&sDyn,SyBlobData(&pTos->sBlob),SyBlobLength(&pTos->sBlob));
		pName = &sDyn;
	}
	if( pName && pVm->pFrame ){
		/* Inside a try{} the VM pushes an EXCEPTION frame; variables live in the body
		 * frame below it, so skip past it exactly as every other variable path does.
		 * Without this, unset($x) inside a try silently found nothing and did nothing. */
		VmFrame *pVarFrame = VmSkipExceptionFrames(pVm->pFrame);
		sxi32 rcU = VmUnsetVarByName(&(*pVm),pVarFrame,pName->zString,pName->nByte);
		if( rcU == PH7_ABORT ){
			VM_EXIT_ABORT;
		}
		/* Releasing the last holder can run a __destruct(), and that destructor may
		 * throw. Such a throw is PARKED in nBoundaryRc by the boundary rail; consume it
		 * here and route it, or the catch runs and execution resumes inside the try
		 * ("resumed-dtor" instead of php's "caught-dtor"). */
		if( pVm->nBoundaryRc != 0 ){
			rc = pVm->nBoundaryRc;
			pVm->nBoundaryRc = 0;
			if( rc == PH7_ABORT ){
				VM_EXIT_ABORT;
			}
			PH7_THROW_ROUTE_MIDEXPR(rc)
		}
	}
	if( pInstr->iP1 ){
		VmPopOperand(&pTos,1);
	}
	VM_EXIT_BREAK;
	VM_EXIT_BREAK;
}
