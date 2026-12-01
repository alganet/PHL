/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
#include <math.h>
/*
 * Section:
 *    The bytecode interpreter: VmByteCodeExec, its dispatch loop
 *    (VmByteCodeExecBody) and the operand-stack growth + trampoline
 *    call-finish machinery the loop is welded to. Split from vm.c after the
 *    vm_ops_* extractions shrank the loop enough to fit its own unit; the
 *    remaining inline arms (CALL, YIELD/YIELD_FROM, the finally family,
 *    SPREAD, and the hot loads/stores/arith) share loop-invocation state
 *    (pCallTop, ppBaseOwner/pnBaseCap, Suspend/SkipFuncBody/Done labels)
 *    that must stay inside one function.
 * Status:
 *    Stable.
 */
/*
 * OP_SPREAD stack growth (removes the old VM_STACK_GUARD expansion cap).
 *
 * The operand stack of the CURRENTLY-RUNNING activation is about to receive more
 * spread elements than its remaining slack holds. Realloc the buffer so the
 * expansion — and the rest of the body's normal pushes — fit, then fix up every
 * pointer that aimed into the old buffer. Returns 1 on success (the caller may
 * proceed with the expansion), 0 on OOM (the caller keeps the old buffer and
 * raises the historical guard error, preserving pre-growth soundness).
 *
 * nNeed is the live-slot count the stack must hold after the pending expansion;
 * the grown capacity adds VM_STACK_GUARD back on top so the remainder of the body
 * keeps its slack. ONLY this activation's references move, and they are all here:
 *   - the dispatch locals pStack/pTos (via *ppStack / *ppTos) and the boundary
 *     copies in sState (pState->pStack/pTos + the tracked capacity nStackCap)
 *   - the owner slot: for a trampoline callee, its record's pFrameStack and the
 *     recycle capacity nStackCap; for the base activation (top-level, mini-program,
 *     coroutine body, callback), *ppBaseOwner / *pnBaseCap — whatever storage the
 *     native entry frees (a local, pVm->aOps, or pCtx->pStack/nStackCap)
 *   - aSpreadRun[].pStart entries anchored in the OLD buffer (this call's earlier
 *     spreads) — an unfixed pStart would desync PHP 8.1 named-arg replay after the
 *     realloc. Enclosing activations own DISTINCT buffers, so their runs (pStart
 *     outside [pOld, pOld+nOldCap)) are deliberately left untouched.
 */
/*
 * Does the instruction after a value's OP_LOAD start the assignment that reads it --
 * a named STORE (`$x = $u`), or a property / static property target's fetch and its
 * STORE (`$o->p = $u`: LOAD $o, LOADC 'p', MEMBER, STORE)? php's assignment opcodes
 * read a plain-variable value themselves.
 */
static int VmLoadFeedsStore(const VmInstr *p)
{
	int n;
	if( p->iOp == PH7_OP_STORE ){
		return p->iP2 == 0 && p->p3 != 0;
	}
	for( n = 0 ; n < 2 ; ++n, ++p ){
		if( p->iOp == PH7_OP_LOADC
		 || (p->iOp == PH7_OP_LOAD && p->p3 != 0 && (p->iP2 == 0 || p->iP2 == 6)) ){
			continue;
		}
		break;
	}
	return n >= 1 && p[0].iOp == PH7_OP_MEMBER && p[0].iP2 == PH7_MEMBER_WRITE
		&& p[1].iOp == PH7_OP_STORE && p[1].iP2 == 1;
}
static int VmGrowOperandStack(ph7_vm *pVm, sxu32 nNeed,
	ph7_value **ppStack, ph7_value **ppTos, VmExecState *pState,
	VmCallFrame *pCallTop, ph7_value **ppBaseOwner, sxu32 *pnBaseCap)
{
	ph7_value *pOld = *ppStack;
	sxu32 nOldCap = pState->nStackCap;
	sxu32 nNewCap, nReq, nMaxCap, i, nRun;
	ph7_value *pNew;
	VmSpreadRun *aRun;
	/* Size the grown buffer to the post-expansion live depth (nNeed) PLUS the
	 * activation's original full budget (nStackOrig = nMaxStack + VM_STACK_GUARD) as
	 * headroom. That headroom is essential: only OP_SPREAD re-checks capacity, so any
	 * ordinary arg pushes that FOLLOW this spread in the same call (e.g.
	 * `foo(...$big, a1..aN)`) must fit — and the rest of the body adds at most
	 * nMaxStack above the current point. Crucially the headroom is relative to the
	 * ORIGINAL capacity, NOT the grown nOldCap: basing it on nOldCap would ratchet
	 * capacity up on every spread (nOldCap already includes prior growth), leaking
	 * without bound across statements that share one operand stack until it pins at
	 * nMaxCap. nNeed resets between statements (the stack pops back), so this does not. */
	nReq = nNeed + pState->nStackOrig;
	if( nReq < nNeed ){ /* wrap guard (nNeed + nStackOrig overflowed sxu32) */
		nReq = SXU32_HIGH;
	}
	/* SyMemBackendRealloc's size argument is sxu32, so the byte count
	 * nNewCap*sizeof(ph7_value) must not overflow 32 bits — a huge unpack
	 * (~2^32/sizeof elements) would otherwise truncate to a tiny allocation and
	 * the init loop below would run off it. If the true requirement exceeds the
	 * representable cap, treat it as OOM (the caller raises the guard error). */
	nMaxCap = SXU32_HIGH / (sxu32)sizeof(ph7_value);
	if( nReq > nMaxCap ){
		return 0;
	}
	if( nReq <= nOldCap ){
		return 1; /* already fits — no growth needed */
	}
	nNewCap = nReq;
	/* Amortize repeated spreads in one argument list: at least double, but never
	 * past the byte-count cap. (nOldCap <= nMaxCap < 2^31, so nOldCap*2 can't
	 * itself overflow.) */
	if( nNewCap < nOldCap * 2 ){
		sxu32 nDbl = nOldCap * 2;
		if( nDbl > nMaxCap ){ nDbl = nMaxCap; }
		if( nNewCap < nDbl ){ nNewCap = nDbl; }
	}
	pNew = (ph7_value *)SyMemBackendRealloc(&pVm->sAllocator, pOld,
		nNewCap * sizeof(ph7_value));
	if( pNew == 0 ){
		return 0; /* OOM: caller keeps pOld and raises the guard error */
	}
	/* realloc preserves [0, nOldCap); initialize the freshly grown slots. */
	for( i = nOldCap; i < nNewCap; i++ ){
		PH7_MemObjInit(pVm, &pNew[i]);
		pNew[i].nIdx = SXU32_HIGH;
	}
	/* Fix up every pointer into the old buffer (delta = pNew - pOld). */
	*ppTos = pNew + (*ppTos - pOld);
	*ppStack = pNew;
	{
		/* a `new` parked on this activation's stack finds it again by its base */
		VmNewObjId *aTaken = (VmNewObjId *)SySetBasePtr(&pVm->aNewObjId);
		for( i = 0; i < SySetUsed(&pVm->aNewObjId); i++ ){
			if( aTaken[i].pStack == pState->pStack ){
				aTaken[i].pStack = pNew + (pState->pStack - pOld);
			}
		}
	}
	{
		/* ...and so does a try this activation opened (the dispatch chain finds
		 * its owner by the stack, see ph7_exception.pOwnerStack) */
		ph7_exception **apExc = (ph7_exception **)SySetBasePtr(&pVm->aException);
		for( i = 0; i < SySetUsed(&pVm->aException); i++ ){
			if( apExc[i] && apExc[i]->pOwnerStack == (void *)pOld ){
				apExc[i]->pOwnerStack = (void *)pNew;
			}
		}
	}
	pState->pStack = pNew + (pState->pStack - pOld);
	pState->pTos = pNew + (pState->pTos - pOld);
	pState->nStackCap = nNewCap;
	if( pCallTop ){
		/* This activation is a trampoline callee: its record owns the buffer. */
		pCallTop->sCall.pFrameStack = pNew;
		pCallTop->sCall.nStackCap = nNewCap;
	}else{
		/* Base activation: the native entry frees *ppBaseOwner (and, for a
		 * resumable coroutine, persists *pnBaseCap across suspend/resume). */
		if( ppBaseOwner ){ *ppBaseOwner = pNew; }
		if( pnBaseCap ){ *pnBaseCap = nNewCap; }
	}
	/* Re-anchor this activation's captured spread runs (pStart into the old
	 * buffer). Enclosing-activation runs live in other buffers — leave them. */
	nRun = SySetUsed(&pVm->aSpreadRun);
	aRun = (VmSpreadRun *)SySetBasePtr(&pVm->aSpreadRun);
	for( i = 0; i < nRun; i++ ){
		if( aRun[i].pStart >= pOld && aRun[i].pStart < pOld + nOldCap ){
			aRun[i].pStart = pNew + (aRun[i].pStart - pOld);
		}
	}
	return 1;
}
/*
 * Ensure the running activation's operand stack can hold a spread of nEntry
 * elements pushed at *ppTos (the source slot becomes the first element, so the
 * net new slots are nEntry-1). Grows via VmGrowOperandStack when it can't.
 * Returns 1 if the caller may proceed with VmSpreadExpandMap, 0 on OOM.
 */
static int VmSpreadEnsureCapacity(ph7_vm *pVm, sxu32 nEntry,
	ph7_value **ppStack, ph7_value **ppTos, VmExecState *pState,
	VmCallFrame *pCallTop, ph7_value **ppBaseOwner, sxu32 *pnBaseCap)
{
	sxu32 nNeed;
	if( nEntry == 0 ){
		return 1; /* empty spread never grows the stack */
	}
	nNeed = (sxu32)(*ppTos - *ppStack + 1) + (nEntry - 1);
	return VmGrowOperandStack(pVm, nNeed, ppStack, ppTos, pState,
		pCallTop, ppBaseOwner, pnBaseCap);
}
/*
 * Terminal teardown of one VmByteCodeExec activation — the former
 * Done/Suspend/Abort/Exception label bodies, one home.
 *
 * SXRET_OK (Done): whenever the REAL body returns, its pending-return slot
 * must be empty — the materialize at OP_DONE/OP_POP_EXCEPTION already moved
 * the value into pResult and cleared bHasRet, so the clear is normally a
 * no-op; it only fires on a path that reached Done with a stale slot,
 * preventing a leak. The !bReturnPropagates guard is essential: a
 * catch/finally MINI-PROGRAM runs in its body's own frame (VmLocalExec adds
 * no frame), so pEntryFrame is that body — wiping its slot would destroy the
 * return the body is about to take.
 * PH7_SUSPEND: a generator/fiber body never suspends mid-completion of a
 * catch/finally return, so its frame's slot is empty (nothing to clear) and
 * its operand stack is preserved in place — the ctx owns it.
 * PH7_ABORT / PH7_EXCEPTION: abnormal unwind — discard the body's pending
 * return (an escaping exception supersedes it, per PHP) and release every
 * live operand slot down to the activation's stack base.
 */
static void VmDiscardFinallyActions(ph7_vm *pVm, sxu32 nBase);
static void VmUnwindDiscardFinally(ph7_vm *pVm, sxu32 nBase);
static sxi32 VmExecFinalize(ph7_vm *pVm,VmExecState *pState,SySet *pArg,ph7_value *pTos,sxi32 rcTerm)
{
	if( rcTerm != PH7_SUSPEND ){
		/* ...and the bottom of an exec is the same door: a generator body that a
		 * `yield from` drives ends here, and the rethrow its delegator's finally is
		 * waiting for must survive it. */
		VmUnwindDiscardFinally(&(*pVm),pState->nFinallyActBase);
	}
	if( rcTerm != PH7_SUSPEND && !pState->bReturnPropagates ){
		VmClearFramePending(pState->pEntryFrame);
	}
	SySetRelease(pArg);
	if( rcTerm == PH7_ABORT || rcTerm == PH7_EXCEPTION ){
		while( pTos >= pState->pStack ){
			PH7_MemObjRelease(pTos);
			pTos--;
		}
	}
	return rcTerm;
}
/*
 * Discard the pending finally ACTIONS an activation queued but never consumed,
 * releasing what they own (an FA_RETHROW's held exception ref; an FA_RETURN's
 * value). A `return` inside a finally that was ENTERED VIA THE THROW REDIRECT
 * (VmThrowInline queued an FA_RETHROW and jumped into the finally body)
 * short-circuits that finally's OP_END_FINALLY — OP_SET_FINALLY_RET finds no
 * remaining handler and completes the body directly — so the queued action was
 * ORPHANED on pVm->aFinallyAction. Left there, an ENCLOSING function's next
 * OP_END_FINALLY pops the orphan instead of its own action (re-raising a
 * swallowed exception / hijacking control), and on a coroutine body it leaks
 * into the resumer's scope. Called at every activation end (record pop and
 * exec finalize), never on SUSPEND (a suspended body's pending actions are
 * parked base-relative by VmParkCtxState and must survive).
 */
static void VmDiscardFinallyActions(ph7_vm *pVm, sxu32 nBase);
/*
 * The unwind of one finishing callee: its own unconsumed finally actions go, but
 * NOT the rethrow VmThrowInline queued for the in-place finally it is unwinding
 * TOWARD. A throw from a callee into a caller's `try { ... } finally { ... }`
 * queues that rethrow while the callee is still the running activation, so it
 * sits above the callee's base; dropping it ran the finally and then fell
 * through, losing the exception -- a generator whose body called the thrower
 * ended normally and the throw vanished.
 */
static void VmUnwindDiscardFinally(ph7_vm *pVm, sxu32 nBase)
{
	VmFinallyAction sKeep;
	int bKeep = 0;
	if( pVm->pInlineInstr != 0 && SySetUsed(&pVm->aFinallyAction) > nBase ){
		VmFinallyAction *pTop = (VmFinallyAction *)SySetPeek(&pVm->aFinallyAction);
		if( pTop->eKind == PH7_FA_RETHROW && pTop->pOwnerFrame != 0
		 && pTop->pOwnerFrame == pVm->pInlineFrame ){
			sKeep = *pTop;
			(void)SySetPop(&pVm->aFinallyAction);
			bKeep = 1;
		}
	}
	VmDiscardFinallyActions(&(*pVm),nBase);
	if( bKeep ){
		SySetPut(&pVm->aFinallyAction,(const void *)&sKeep);
	}
}
static void VmDiscardFinallyActions(ph7_vm *pVm, sxu32 nBase)
{
	while( SySetUsed(&pVm->aFinallyAction) > nBase ){
		VmFinallyAction *pAct = (VmFinallyAction *)SySetPeek(&pVm->aFinallyAction);
		if( pAct->eKind == PH7_FA_RETHROW && pAct->pExc ){
			PH7_ClassInstanceUnref(pAct->pExc);
		}else if( pAct->eKind == PH7_FA_RETURN ){
			PH7_MemObjRelease(&pAct->sRet);
		}
		(void)SySetPop(&pVm->aFinallyAction);
	}
}
/*
 * Finish one user-function call at the "pop" boundary of the callee's
 * activation: pop-time accounting (recursion depth, aSelf), by-ref-return
 * fixup, callee-threw routing (inline resume / recorded resume / propagate),
 * operand-stack free and frame teardown. Extracted verbatim from the OP_CALL
 * epilogue so the trampoline that pops records can run the same
 * code when a record is popped at OP_DONE instead of after a native return.
 * pCaller->pc / pCaller->pTos are authoritative across this boundary; the
 * dispatch loop syncs its locals around the call. Returns PH7_OK (continue
 * the caller, possibly at a redirected pc), PH7_ABORT, PH7_SUSPEND (the ctx
 * state was re-saved at the caller's level) or PH7_EXCEPTION.
 */
/*
 * A diagnostic is about to reach a USER error handler, which may rewrite any
 * variable -- and the operands waiting below on this activation's stack may
 * BORROW a variable's bytes (PH7_MemObjLoad), which the rewrite would free under
 * them. php's operands there are snapshots, so they own their bytes first; with
 * no handler set the diagnostic runs no code and nothing is copied.
 */
static void VmOwnBorrowedOperands(ph7_vm *pVm,ph7_value *pStack,ph7_value *pTop)
{
	ph7_value *p;
	if( ph7_value_is_null(&pVm->sErrCB) ){
		return;
	}
	for( p = pStack ; p < pTop ; p++ ){
		if( p->sBlob.nFlags & SXBLOB_RDONLY ){
			SyBlobMakePrivate(&p->sBlob);
		}
	}
}
static sxi32 VmCallFinish(ph7_vm *pVm,VmExecState *pCaller,VmCallRecord *pCallee,sxi32 rc)
{
	sxu32 nRetPin = SXU32_HIGH; /* the slot a by-reference return pinned (counted) */
	/* Decrement nesting level */
	pVm->nRecursionDepth--;
	if( pCallee->bSelfPushed ){
		/* Pop class name */
		(void)SySetPop(&pVm->aSelf);
	}
	if( (pCallee->pVmFunc->iFlags & VM_FUNC_REF_RETURN) && rc == SXRET_OK ){
		/* Return by reference: the caller binds to the very slot the `return`
		 * named. php keeps that slot alive because the reference holds it, and
		 * the slot may well be one the frame about to be torn down owns -- a
		 * local, a parameter, or an element of a local array. PIN it here, the
		 * way a by-reference closure capture is pinned (VmPinMemObjSlot's own
		 * comment records the same trade: php frees by refcount, PHL by a
		 * script-lifetime pin). Before this the engine DROPPED the reference for
		 * a local (behind two notices php does not have) and left the caller
		 * aimed at an element the frame had already released, so
		 * `function &f($x){ $a = [$x]; return $a[0]; }` handed back NULL.
		 * A return with nothing to bind is reported at the RETURN instead, in
		 * php's own words -- see the terminal OP_DONE.
		 * The pin is COUNTED, and given back once the frame is gone (below) when
		 * something else still holds the slot -- an element of the caller's array,
		 * a global, the caller's variable. php's reference is a refcount the
		 * discarded result gives back, and a pin kept for good is one more holder:
		 * the element went on reading as a reference (`&` in var_dump) and a COPY
		 * of its array shared it, so `$c2 = $c; $c2['k'] = 5;` wrote into $c.
		 * A slot the frame owned alone (a local, an element of a local array) has
		 * no other holder and keeps the pin for the run (~0.6 KB a call). A slot
		 * pinned for good already -- a static, a property -- needs nothing. */
		if( pCallee->nLastRef != SXU32_HIGH && !PH7_VmSlotKeepPinned(&(*pVm),pCallee->nLastRef) ){
			VmPinMemObjSlotCounted(&(*pVm),pCallee->nLastRef);
			nRetPin = pCallee->nLastRef;
		}
		pCaller->pTos->nIdx = pCallee->nLastRef;
		/* The callee PROMISED a reference, whether or not it had one to give:
		 * php says nothing further at the call site either way. */
		pCaller->pTos->iFlags |= MEMOBJ_AUX_REFRET;
	}else{
		/* A by-VALUE return is a TEMPORARY — php's IS_TMP_VAR — and must not look like
		 * an lvalue. The result lands in the slot the call's first ARGUMENT occupied,
		 * which still carried that argument's variable index, so the returned value
		 * inherited it: `f(id($z))` with `function f(&$x)` aliased and overwrote `$z`,
		 * a variable neither function was given by reference. Every call form was
		 * affected (function, method, static, closure, nested) and every one of them
		 * silently. Clearing it here also lets the call site see the temporary for what
		 * it is, which is what php's "Only variables should be passed by reference"
		 * notice is raised on. */
		pCaller->pTos->nIdx = SXU32_HIGH;
	}
	if( rc != PH7_ABORT && ((pCallee->pFrame->iFlags & VM_FRAME_THROW) || rc == PH7_EXCEPTION) ){
		/* The callee threw (or its finally threw past it). If an in-place catch
		 * recorded a resume target owned by THIS caller's body, resume there and
		 * consume the target (VmRecordedResume); when the catcher is an outer exec
		 * — or this is a callback with no bytecode to resume into — propagate so
		 * the owning exec lands. This replaces the old "is the caller's parent a
		 * resumable try frame" test, which resumed at the caller's OWN try even
		 * when the finally's throw was caught further out, losing that catch's
		 * return (ROOT B, face c). */
		sxi32 iResumePc;
		VmFrame *pParentFrame = pCallee->pFrame->pParent;
		if( !pCaller->is_callback && VmInlineOwnedBy(pVm,pCaller->aInstr,pCaller->pEntryFrame) ){
			/* ROOT C: the callee's throw was caught by an inline try in THIS caller
			 * (generator body). Drain the operand stack (incl. the unwritten result
			 * slot) to the try's base and land at its catch/finally. */
			while( (sxi32)(pCaller->pTos - pCaller->pStack) > pVm->iInlineDrain ){
				PH7_MemObjRelease(pCaller->pTos);
				pCaller->pTos--;
			}
			if( SySetUsed(&pVm->aNewObjId) > 0 ){
				PH7_VmNewObjIdUnwind(pVm,pCaller->pStack,pVm->iInlineDrain);
			}
			pCaller->pc = (sxi32)pVm->iInlinePc - 1;
			pVm->pInlineInstr = 0;
			pVm->pInlineFrame = 0;
			rc = PH7_OK;
		}else if( !pCaller->is_callback && VmRecordedResume(pVm,&iResumePc,pCaller->pEntryFrame,pCaller->aInstr) ){
			/* Pop the result, then drain any abandoned outer-expression operands
			 * to the catching try's base (like the inline branch above) — the
			 * ops that would have consumed them were abandoned by the throw, and
			 * leaving them leaks one slot per caught throw (`try { $a = 1 + f(); }`
			 * in a loop overflowed the operand stack). */
			VmPopOperand(&pCaller->pTos,1);
			while( (sxi32)(pCaller->pTos - pCaller->pStack) > pVm->iResumeDrainDepth ){
				PH7_MemObjRelease(pCaller->pTos);
				pCaller->pTos--;
			}
			if( SySetUsed(&pVm->aNewObjId) > 0 ){
				PH7_VmNewObjIdUnwind(pVm,pCaller->pStack,pVm->iResumeDrainDepth);
			}
			pCaller->pc = iResumePc;
			rc = PH7_OK;
		}else{
			if( pParentFrame->pParent ){
				rc = PH7_EXCEPTION;
			}else{
				/* Continue normal execution */
				rc = PH7_OK;
			}
		}
	}
	/* Recycle the operand stack for the next same-size call (BYTECODE stage 7),
	 * or free it if the pool is full. Its allocated size is tracked in
	 * pCallee->nStackCap (nMaxStack + VM_STACK_GUARD, or larger if an OP_SPREAD grew
	 * it) — exactly what the buffer holds. (NULL when the function body was skipped.)
	 *
	 * Never on rc == PH7_SUSPEND: that path (unreachable in the stage-4 model,
	 * where a deep suspend parks its whole record segment before reaching here)
	 * would leave the callee stack owned by the suspended ctx, so recycling it
	 * would hand a live fiber's operand stack to the next call. The guard keeps
	 * that invariant explicit and robust to future coroutine changes. */
	if( rc != PH7_SUSPEND && pCallee->pFrameStack ){
		/* nStackCap is nMaxStack+VM_STACK_GUARD unless an OP_SPREAD in this callee
		 * grew the buffer (VmGrowOperandStack updated the record) — recycle exactly
		 * the allocated slot count either way. */
		VmOperandStackRecycle(pVm,pCallee->pFrameStack,pCallee->nStackCap,pCallee->nLiveTos);
	}
	/* Leave the frame. A throw that left this callee through a try it had OPEN
	 * never reached that try's OP_POP_EXCEPTION, so the try's transparent wrapper
	 * frames are still stacked ON TOP of the callee's own frame — the shape
	 * `function f(){ try { g(); } catch (NoMatch $e) {} }` leaves behind for every
	 * throw g() raises. Popping once here then tore the WRAPPER down and left the
	 * callee's real frame on the chain for good: its locals were never released,
	 * every frame above it was attributed to the wrong activation, and a generator
	 * body that ended this way failed VmFinishCtxRun's identity test — so its ctx
	 * frame was freed while the leftover still pointed at it, and the next frame
	 * the pool handed out at that address closed pParent into a CYCLE that hung
	 * every later walk of the chain. Drop the wrappers first, exactly as the
	 * coroutine suspend/finish paths do (VmFreeSuspendedExceptionFrames): they are
	 * transient, and OP_LOAD_EXCEPTION builds a fresh one when the try is next
	 * entered. */
	{
		VmFrame *pW;
		/* Only when every frame between the top and the callee's own is such a
		 * wrapper: anything else means this callee's frame is already gone and the
		 * chain above belongs to somebody else — leave it alone. */
		for( pW = pVm->pFrame ; pW && pW != pCallee->pFrame ; pW = pW->pParent ){
			if( (pW->iFlags & VM_FRAME_EXCEPTION) == 0 ){
				break;
			}
		}
		if( pW == pCallee->pFrame ){
			while( pVm->pFrame != pCallee->pFrame ){
				VmLeaveFrame(&(*pVm));
			}
		}
	}
	VmLeaveFrame(&(*pVm));
	if( nRetPin != SXU32_HIGH && PH7_VmSlotHolderCount(&(*pVm),nRetPin) > 1 ){
		/* The frame is gone and the returned slot is still held by someone else:
		 * the caller's operand names it by index, so that holder keeps it alive
		 * until the result is bound or dropped. */
		VmUnpinMemObjSlot(&(*pVm),nRetPin);
	}
	if( rc == PH7_ABORT ){
		return PH7_ABORT;
	}
	if( rc == PH7_SUSPEND && pVm->pActiveCtx ){
		/* A Fiber::suspend() was called somewhere inside this function.
		 * Re-save the fiber's state at THIS level (the fiber's body),
		 * overwriting the state saved by the inner level.
		 * pTos points to the result slot (not yet written).
		 * Save nTos one below so resume pushes at the result slot. */
		VmSuspendCtx(pVm,pVm->pActiveCtx,pCaller->pc + 1,(sxi32)(pCaller->pTos - pCaller->pStack) - 1);
		return PH7_SUSPEND;
	}
	if( rc == PH7_EXCEPTION ){
		return PH7_EXCEPTION;
	}
	return PH7_OK;
}
/*
 * memory_limit: an allocation asked for more than the script's remaining budget
 * and was refused. The allocator cannot raise anything itself -- it has no VM and
 * no unwind -- so it recorded the size and disarmed the ceiling, and the executor
 * raises php's fatal at the first safe place: right after the builtin that made
 * the allocation returns (while it is still the running native frame, which is
 * php's trace), or at the next fetch point for an allocation an opcode made.
 *
 * php's text exactly, including the two byte counts: this is the message every
 * framework's OOM triage greps for. It is a bailing E_ERROR -- error_get_last()
 * type 1, exit status 255, the trace, the shutdown functions still run.
 *
 * The refused allocation has already returned NULL into whatever asked for it, so
 * the abort is not optional: the caller is holding a failure it may not check,
 * and the next instruction must not run. Always answers PH7_ABORT.
 */
static sxi32 VmMemoryLimitFatal(ph7_vm *pVm)
{
	sxu32 nLimit = pVm->sAllocator.nMemLimitHit;
	sxu32 nTried = pVm->sAllocator.nMemTried;
	pVm->sAllocator.nMemTried = 0;
	PH7_VmFatalError(&(*pVm),
		"Allowed memory size of %u bytes exhausted (tried to allocate %u bytes)",
		nLimit,nTried);
	return PH7_VmFatalHalt(&(*pVm));
}
/*
 * Execute as much of a PH7 bytecode program as we can then return.
 *
 * [PH7_VmMakeReady()] must be called before this routine in order to
 * close the program with a final OP_DONE and to set up the default
 * consumer routines and other stuff. Refer to the implementation
 * of [PH7_VmMakeReady()] for additional information.
 * If the installed VM output consumer callback ever returns PH7_ABORT
 * then the program execution is halted.
 * After this routine has finished, [PH7_VmRelease()] or [PH7_VmReset()]
 * should be used respectively to clean up the mess that was left behind
 * or to reset the VM to it's initial state.
 */
/*
 * The body frame a `return` parked by a catch/finally of THIS exec's code waits on:
 * the entry frame, or -- for an eval() or an include written inside an open try,
 * entered on that try's transparent frame -- the body under it. A callback stub (a
 * method or constructor called from C) runs someone else's call on whatever frame
 * was current, and never takes a return parked there.
 */
static VmFrame * VmParkedReturnBody(VmExecState *pState)
{
	return pState->is_callback ? pState->pEntryFrame : VmSkipExceptionFrames(pState->pEntryFrame);
}
static sxi32 VmByteCodeExecBody(ph7_vm *pVm,VmInstr *aInstr,ph7_value *pStack,int nTos,
	ph7_value *pResult,sxu32 *pLastRef,int is_callback,sxi32 nPc,
	ph7_vm_func *pEnforceRetFunc,int bReturnPropagates,VmParkedSegment *pAdoptSegment,
	ph7_value **ppBaseOwner,sxu32 *pnBaseCap,sxu32 nStackOrig);
/*
 * Native-nesting guard around the executor. PHP->PHP calls run iteratively
 * (the stage-2 trampoline), but every OTHER (re-)entry — mini-programs,
 * C->PHP callbacks, ctx start/resume, eval/include — is still one real C
 * activation of VmByteCodeExecBody. nMaxDepth no longer bounds them (it is
 * PHP call depth, raisable to memory-bound values since the clamp removal),
 * so this counter is what actually protects the C stack: recursive
 * eval/include towers, nested coroutine-resume chains and self-recursive
 * C-callback compositions hit a clean fatal instead of overflowing. The limit
 * lives in pVm->nMaxNativeDepth — a per-platform default (256 host / 16 small-
 * stack embedders, VmInit) overridable via PH7_VM_CONFIG_NATIVE_DEPTH. This is
 * still a coarse frame-count net rather than php's stack-byte measurement, so
 * the host default is conservative — well below the old config clamp's <1024
 * ceiling so it holds on the fattest frames (the callback path drags in
 * usort/mergesort/trampoline C frames per re-entry, and instrumented builds
 * inflate every frame), while far beyond any realistic eval/include/callback
 * nesting.
 */
PH7_PRIVATE sxi32 VmByteCodeExec(
	ph7_vm *pVm,         /* Target VM */
	VmInstr *aInstr,     /* PH7 bytecode program */
	ph7_value *pStack,   /* Operand stack */
	int nTos,            /* Top entry in the operand stack (usually -1) */
	ph7_value *pResult,  /* Store program return value here. NULL otherwise */
	sxu32 *pLastRef,     /* Last referenced ph7_value index */
	int is_callback,     /* TRUE if we are executing a callback */
	sxi32 nPc,           /* Starting program counter (0 for normal, >0 for resume) */
	ph7_vm_func *pEnforceRetFunc, /* NULL except when this invocation is a user-fn body; when set, the terminating OP_DONE validates the return value against pEnforceRetFunc's declared type. */
	int bReturnPropagates, /* TRUE only for a catch/finally mini-program: an explicit-return OP_DONE (iP2=1) defers its value onto the enclosing body frame's sRet slot for that body to return. */
	VmParkedSegment *pAdoptSegment, /* NULL except on a deep-fiber RESUME (VmResumeCtx): the parked record segment this body invocation re-enters inside (BYTECODE stage 4). */
	ph7_value **ppBaseOwner, /* Storage slot the native entry frees for this invocation's BASE (pCallTop==0) operand stack — a local, pVm->aOps or pCtx->pStack. An OP_SPREAD that grows the base stack writes the new pointer here so the entry frees the right buffer. */
	sxu32 *pnBaseCap, /* Storage for the base stack's capacity (resumable coroutines persist it across suspend/resume); updated alongside *ppBaseOwner on base-stack growth. Also the initial capacity read at entry. */
	sxu32 nStackOrig /* The base stack's ORIGINAL (ungrown) allocation size. Unlike *pnBaseCap (which is the CURRENT, possibly-grown capacity on a coroutine resume), this is fixed, so OP_SPREAD growth headroom stays bounded across resumes. */
	)
{
	sxi32 rc;
	sxi32 nSavedBrc;
	sxu32 nSavedLine;
	if( VmNativeNestingExceeded(pVm) ){
		return VmNativeNestingFatal(pVm);
	}
	/* A fresh native exec entered while a C-boundary throw is parked
	 * (nBoundaryRc — e.g. a __destruct fired by an operand release inside the
	 * very opcode that swallowed the throw) must run CLEAN: the parked status
	 * belongs to the interrupted outer exec's fetch-point router, not to this
	 * one. Save+clear on entry, merge back on exit — the outer status is
	 * restored unless this exec parked its own unconsumed (newer) one, with
	 * PH7_ABORT dominating either way. */
	nSavedBrc = pVm->nBoundaryRc;
	pVm->nBoundaryRc = 0;
	/* The executing source line belongs to the ACTIVATION. A nested body -- a called
	 * function, but equally an attribute-default or default-argument mini-program --
	 * runs its own bytecode with its own lines, so it must not leave the caller
	 * reporting the callee's position: `new Exception` stamped line 1 because the
	 * class's `protected $message = '';` default ran (from the embedded chunk) between
	 * OP_NEW and the stamp. Save on entry, restore on exit. */
	nSavedLine = pVm->nCurLine;
	pVm->nVmExecDepth++;
	{
		/* Link this invocation into the dispatch chain; the body fills the link in */
		VmExecLink sLink;
		sLink.pState = 0;
		sLink.ppCallTop = 0;
		sLink.pPrev = pVm->pExecLink;
		pVm->pExecLink = &sLink;
		rc = VmByteCodeExecBody(&(*pVm),aInstr,pStack,nTos,pResult,pLastRef,is_callback,nPc,
			pEnforceRetFunc,bReturnPropagates,pAdoptSegment,ppBaseOwner,pnBaseCap,nStackOrig);
		pVm->pExecLink = sLink.pPrev;
	}
	pVm->nVmExecDepth--;
	pVm->nExecEndLine = pVm->nCurLine;
	pVm->nCurLine = nSavedLine;
	if( nSavedBrc != 0 && (nSavedBrc == PH7_ABORT || pVm->nBoundaryRc == 0) ){
		pVm->nBoundaryRc = nSavedBrc;
	}
	return rc;
}
/*
 * D1 commit 2: allocate a captured lvalue path for a deferred element/property call arg.
 * eRoot picks the root container: 0 = a real aMemObj slot (nRootIdx), 1 = an undefined
 * variable to vivify by name at resolve time (pName, a VM-lifetime bytecode string, borrowed),
 * 2 = a string base (subscripting a string -> php refuses a by-ref bind). The struct owns its
 * step array and each step's key/name; PH7_MemObjRelease frees it via VmFreeDeferredPath.
 */
PH7_PRIVATE VmDeferredPath * VmDeferPathNew(ph7_vm *pVm,int eRoot,sxu32 nRootIdx,const SyString *pName)
{
	VmDeferredPath *pPath = (VmDeferredPath *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(VmDeferredPath));
	if( pPath == 0 ){
		return 0;
	}
	SyZero(pPath,sizeof(VmDeferredPath));
	pPath->pAlloc = &pVm->sAllocator;
	pPath->eRoot = eRoot;
	pPath->nRootIdx = nRootIdx;
	if( eRoot == 1 && pName ){
		pPath->sRootName = *pName; /* borrowed VM-lifetime bytes, not copied */
	}
	return pPath;
}
/*
 * A carrier for a fetch that ALREADY HAPPENED: an overloaded container answered with a
 * value, and only the by-ref verdict is still pending (VM_DEFER_ROOT_PREFETCH). Takes a
 * copy of the value; the caller keeps its own.
 */
PH7_PRIVATE VmDeferredPath * VmDeferPathNewPrefetch(ph7_vm *pVm,int nKind,ph7_class *pClass,
	const SyString *pName,ph7_value *pVal)
{
	VmDeferredPath *pPath = VmDeferPathNew(&(*pVm),VM_DEFER_ROOT_PREFETCH,SXU32_HIGH,0);
	if( pPath == 0 ){
		return 0;
	}
	pPath->nOverKind = (sxu8)nKind;
	pPath->pOverClass = pClass;
	if( pName && pName->nByte > 0 ){
		pPath->zOverName = SyMemBackendStrDup(pPath->pAlloc,pName->zString,pName->nByte);
		if( pPath->zOverName == 0 ){
			VmFreeDeferredPath(pPath);
			return 0;
		}
		SyStringInitFromBuf(&pPath->sOverName,pPath->zOverName,pName->nByte);
	}
	PH7_MemObjInit(&(*pVm),&pPath->sPrefetch);
	PH7_MemObjStore(pVal,&pPath->sPrefetch);
	return pPath;
}
/*
 * The verdict a prefetched value gets when the callee turns out to want it BY REFERENCE:
 * php asked the object for something to modify and it could only answer with a value.
 * Two of the three are notices php carries on from; a HOOKED property is the one php
 * refuses outright. All three stay silent for a by-VALUE parameter, which is the whole
 * reason the fetch could not decide them itself.
 */
static sxi32 VmPrefetchByRefVerdict(ph7_vm *pVm,VmDeferredPath *pPath,ph7_value *pVal)
{
	if( pPath->nOverKind == VM_OVER_PROP ){
		PH7_VmOverloadedPropNotice(&(*pVm),pPath->pOverClass,&pPath->sOverName,pVal);
		return SXRET_OK;
	}
	if( pPath->nOverKind == VM_OVER_HOOK ){
		SyBlob sErrMsg;
		sxi32 rcH;
		SyBlobInit(&sErrMsg,&pVm->sAllocator);
		SyBlobFormat(&sErrMsg,"Indirect modification of %z::$%z is not allowed",
			&pPath->pOverClass->sDisp,&pPath->sOverName);
		rcH = VmThrowBuiltinError(&(*pVm),"Error",sizeof("Error")-1,&sErrMsg);
		SyBlobRelease(&sErrMsg);
		return (rcH == SXERR_ABORT) ? PH7_ABORT : PH7_EXCEPTION;
	}
	PH7_VmOverloadedElemNotice(&(*pVm),pPath->pOverClass,pVal);
	return SXRET_OK;
}
static VmDeferStep * VmDeferPathGrow(VmDeferredPath *pPath)
{
	if( pPath->nStep >= pPath->nAlloc ){
		sxu32 nNew = pPath->nAlloc ? pPath->nAlloc * 2 : 4;
		VmDeferStep *aNew = (VmDeferStep *)SyMemBackendRealloc(pPath->pAlloc,pPath->aStep,
			nNew * sizeof(VmDeferStep));
		if( aNew == 0 ){
			return 0;
		}
		pPath->aStep = aNew;
		pPath->nAlloc = nNew;
	}
	return &pPath->aStep[pPath->nStep];
}
/* Append an array-element step, deep-copying the index value (the caller releases pKey). */
PH7_PRIVATE sxi32 VmDeferPathPushElem(VmDeferredPath *pPath,ph7_value *pKey)
{
	VmDeferStep *pStep = VmDeferPathGrow(pPath);
	if( pStep == 0 ){
		return SXERR_MEM;
	}
	pStep->isProp = 0;
	pStep->bAppend = 0;
	pStep->sProp.zString = 0; pStep->sProp.nByte = 0; pStep->zProp = 0;
	PH7_MemObjInit(pKey->pVm,&pStep->sKey);
	PH7_MemObjStore(pKey,&pStep->sKey);
	pPath->nStep++;
	return SXRET_OK;
}
/* Append a KEYLESS element step — the `[]` of `f($a[])`. It carries no index at all,
 * so the two resolvers differ on it: by reference it creates the next element (php
 * binds the parameter to it), by value it is php's `Cannot use [] for reading`. */
PH7_PRIVATE sxi32 VmDeferPathPushAppend(VmDeferredPath *pPath)
{
	VmDeferStep *pStep = VmDeferPathGrow(pPath);
	if( pStep == 0 ){
		return SXERR_MEM;
	}
	pStep->isProp = 0;
	pStep->bAppend = 1;
	pStep->sProp.zString = 0; pStep->sProp.nByte = 0; pStep->zProp = 0;
	SyZero((void *)&pStep->sKey,sizeof(ph7_value));
	pPath->nStep++;
	return SXRET_OK;
}
/* Append an object-property step, owning a private copy of the name bytes. */
PH7_PRIVATE sxi32 VmDeferPathPushProp(VmDeferredPath *pPath,const SyString *pName)
{
	VmDeferStep *pStep = VmDeferPathGrow(pPath);
	char *zCopy;
	if( pStep == 0 ){
		return SXERR_MEM;
	}
	zCopy = SyMemBackendStrDup(pPath->pAlloc,pName->zString,pName->nByte);
	if( zCopy == 0 ){
		return SXERR_MEM;
	}
	pStep->isProp = 1;
	pStep->bAppend = 0;
	pStep->zProp = zCopy;
	SyStringInitFromBuf(&pStep->sProp,zCopy,pName->nByte);
	pPath->nStep++;
	return SXRET_OK;
}
/* Release a captured lvalue path and everything it owns (element keys, property names). */
/*
 * The pending offset of a `$s[k] ??= v`: a heap copy of the RAW key, owned by the
 * peek's MEMOBJ_AUX_COALSTROFF result on the operand stack. One carrier per
 * pending ??=, so `$s[9] ??= ($t[9] ??= "q")` nests — a single VM-wide slot could
 * not (the inner peek overwrote the outer's offset, and the outer store then
 * replaced the whole string).
 */
PH7_PRIVATE VmCoalStrOff * VmCoalStrOffNew(ph7_vm *pVm,ph7_value *pKey)
{
	VmCoalStrOff *pCoal = (VmCoalStrOff *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(VmCoalStrOff));
	if( pCoal == 0 ){
		return 0;
	}
	pCoal->pAlloc = &pVm->sAllocator;
	PH7_MemObjInit(&(*pVm),&pCoal->sKey);
	if( pKey ){
		PH7_MemObjStore(pKey,&pCoal->sKey);
	}
	return pCoal;
}
PH7_PRIVATE void VmFreeCoalStrOff(VmCoalStrOff *pCoal)
{
	SyMemBackend *pAlloc;
	if( pCoal == 0 ){
		return;
	}
	pAlloc = pCoal->pAlloc;
	PH7_MemObjRelease(&pCoal->sKey);
	SyMemBackendFree(pAlloc,pCoal);
}
/*
 * Build the pending __call/__callStatic routing OP_MEMBER hands to the OP_CALL that
 * follows it, and hang it off the marked carrier slot. One record per routed call, so a
 * routed call evaluated inside another routed call's ARGUMENT LIST — which is where they
 * now sit, php's order — keeps its own {receiver, class, name}. Takes the receiver
 * reference; the record owns it from here.
 */
PH7_PRIVATE VmMagicCall * VmMagicCallNew(ph7_vm *pVm,ph7_class_instance *pRecv,
	ph7_class *pClass,const SyString *pName)
{
	VmMagicCall *pPend = (VmMagicCall *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(VmMagicCall));
	if( pPend == 0 ){
		return 0;
	}
	pPend->pAlloc = &pVm->sAllocator;
	pPend->pRecv = pRecv;
	pPend->pClass = pClass;
	pPend->pLsb = 0;
	pPend->bHookStore = 0;
	SyBlobInit(&pPend->sName,&pVm->sAllocator);
	if( pName && pName->nByte > 0 ){
		SyBlobAppend(&pPend->sName,(const void *)pName->zString,pName->nByte);
	}
	if( pRecv ){
		pRecv->iRef++;
	}
	return pPend;
}
PH7_PRIVATE void VmFreeMagicCall(VmMagicCall *pPend)
{
	SyMemBackend *pAlloc;
	if( pPend == 0 ){
		return;
	}
	pAlloc = pPend->pAlloc;
	if( pPend->pRecv ){
		PH7_ClassInstanceUnref(pPend->pRecv);
	}
	SyBlobRelease(&pPend->sName);
	SyMemBackendFree(pAlloc,pPend);
}
PH7_PRIVATE void VmFreeDeferredPath(VmDeferredPath *pPath)
{
	sxu32 i;
	if( pPath == 0 ){
		return;
	}
	for( i = 0 ; i < pPath->nStep ; ++i ){
		VmDeferStep *pStep = &pPath->aStep[i];
		if( pStep->isProp ){
			if( pStep->zProp ){
				SyMemBackendFree(pPath->pAlloc,pStep->zProp);
			}
		}else if( !pStep->bAppend ){
			/* An append step holds no key at all — its sKey was never initialized. */
			PH7_MemObjRelease(&pStep->sKey);
		}
	}
	if( pPath->eRoot == VM_DEFER_ROOT_PREFETCH ){
		PH7_MemObjRelease(&pPath->sPrefetch);
		if( pPath->zOverName ){
			SyMemBackendFree(pPath->pAlloc,pPath->zOverName);
		}
	}
	if( pPath->aStep ){
		SyMemBackendFree(pPath->pAlloc,pPath->aStep);
	}
	SyMemBackendFree(pPath->pAlloc,pPath);
}
/* Map an op-handler VmOpRc into the main-loop rc convention used by VmByteCodeExecBody. */
static sxi32 VmOpRcToExecRc(VmOpRc rcOp)
{
	if( rcOp == VM_OP_ABORT ){
		return PH7_ABORT;
	}
	if( rcOp == VM_OP_EXCEPTION ){
		return PH7_EXCEPTION;
	}
	return SXRET_OK;
}
/*
 * D1 commit 2: re-drive ONE captured lvalue step by invoking the real LOAD_IDX / MEMBER
 * handler on a synthetic 2-slot stack. This reuses the proven COW / vivify / warning / magic
 * machinery instead of hand-walking it. pBase carries the current container (its nIdx must be
 * a real aMemObj slot for a by-ref write to vivify in place). iP2 selects the mode:
 * LOAD_IDX 1=write(vivify,by-ref) / 0=read(by-value); MEMBER PH7_MEMBER_READ=by-value read.
 * On success pOut receives the result value and its nIdx (the aliasable element slot for a
 * vivified by-ref element).
 */
static sxi32 VmReDriveStep(ph7_vm *pVm,sxi32 iOp,sxu32 iP2,ph7_value *pBase,ph7_value *pKey,ph7_value *pOut)
{
	ph7_value mini[2];
	VmInstr aI[2];
	VmExecState st;
	VmOpRc rcOp;
	/* A NULL key is the APPEND form (`$a[]`): LOAD_IDX takes no index operand, so the
	 * base is the whole stack and iP1 says so. */
	int bAppend = (pKey == 0);
	PH7_MemObjInit(pVm,&mini[0]);
	PH7_MemObjInit(pVm,&mini[1]);
	PH7_MemObjLoad(pBase,&mini[0]);
	mini[0].nIdx = pBase->nIdx;
	if( !bAppend ){
		PH7_MemObjStore(pKey,&mini[1]);
	}
	SyZero((void *)aI,sizeof(aI));
	/* LOAD_IDX: iP1=1 means "an index is present". MEMBER: iP1=0 means an INSTANCE member
	 * (iP1=1 would be a static `::` access). */
	aI[0].iOp = (sxu8)iOp; aI[0].iP1 = (iOp == PH7_OP_LOAD_IDX && !bAppend) ? 1 : 0; aI[0].iP2 = iP2;
	SyZero((void *)&st,sizeof(st));
	st.pStack = mini; st.pTos = bAppend ? &mini[0] : &mini[1]; st.aInstr = aI; st.pc = 0;
	if( iOp == PH7_OP_LOAD_IDX ){
		rcOp = VmExecOpLoadIdx(&(*pVm),&st,&aI[0]);
	}else{
		rcOp = VmExecOpMember(&(*pVm),&st,&aI[0]);
	}
	/* The handler popped the key/name and left the result in the (now top) base slot.
	 * DEEP-COPY it into pOut (MemObjStore, not MemObjLoad): the result is chained as the next
	 * step's base and must OWN its buffer — mini[0] is released immediately below, and a
	 * read-only view (MemObjLoad) would leave pOut dangling into freed memory. */
	PH7_MemObjStore(st.pTos,pOut);
	pOut->nIdx = st.pTos->nIdx;
	PH7_MemObjRelease(&mini[0]);
	return VmOpRcToExecRc(rcOp);
}
/*
 * D1 commit 2: resolve an object property as a by-ref target. Given the object's aMemObj
 * slot, return the property value's slot index in *pnOut so the by-ref binder can alias it.
 * A present property binds directly; a missing one is created (recreate a declared+unset
 * property, or a dynamic property on a dynamic-allowing class); a magic __get/__set property
 * emits php's Notice and does NOT bind (*pbNoBind), handing __get's value back through
 * pValOut (optional) for the by-VALUE pass php makes instead. Mirrors VmExecOpMember's
 * write-create.
 */
static sxi32 VmBindPropByRef(ph7_vm *pVm,ph7_value *pObj,const SyString *pName,sxu32 *pnOut,int *pbNoBind,ph7_value *pValOut)
{
	ph7_class_instance *pThis;
	ph7_class *pClass;
	SyHashEntry *pEntry;
	VmClassAttr *pAttr = 0;
	*pbNoBind = 0;
	if( pObj == 0 ){
		/* The root slot is gone (a detached frame): nothing to bind and nothing to say. */
		*pbNoBind = 1;
		return SXRET_OK;
	}
	if( (pObj->iFlags & MEMOBJ_OBJ) == 0 ){
		/* A non-object base has no property to alias, and php does not pass NULL and carry
		 * on: asking one for something to MODIFY is its catchable Error, the same one every
		 * other write shape through a null/int/string base raises. PHL warned about a READ
		 * it never performed and handed the by-ref parameter a NULL, so `f($u->p)` with
		 * `function f(&$x)` wrote into nothing on a statement php stops the script for. The
		 * by-VALUE binding still takes the read warning — that half is php-exact — and is
		 * what the value re-drive next door produces. */
		SyBlob sErrM;
		sxi32 rcErr;
		SyBlobInit(&sErrM,&pVm->sAllocator);
		SyBlobFormat(&sErrM,"Attempt to modify property \"%z\" on %s",
			pName,VmArithValueName(pObj));
		rcErr = VmThrowFromVm(&(*pVm),"Error",(const char *)SyBlobData(&sErrM),
			SyBlobLength(&sErrM));
		SyBlobRelease(&sErrM);
		*pbNoBind = 1;
		return (rcErr == SXERR_ABORT) ? PH7_ABORT : PH7_EXCEPTION;
	}
	pThis = (ph7_class_instance *)pObj->x.pOther;
	pClass = pThis->pClass;
	if( PH7_VmIsIncompleteClass(&(*pVm),pClass) ){
		/* A by-reference argument asks the incomplete object for something to
		 * MODIFY: php's catchable Error, the same one every direct write raises. */
		SyBlob sIncErr;
		sxi32 rcInc;
		SyBlobInit(&sIncErr,&pVm->sAllocator);
		PH7_VmIncompleteMsg(&(*pVm),pThis,"modify a property",&sIncErr);
		rcInc = VmThrowFromVm(&(*pVm),"Error",(const char *)SyBlobData(&sIncErr),
			SyBlobLength(&sIncErr));
		SyBlobRelease(&sIncErr);
		*pbNoBind = 1;
		return (rcInc == SXERR_ABORT) ? PH7_ABORT : PH7_EXCEPTION;
	}
	pEntry = SyHashGet(&pThis->hAttr,(const void *)pName->zString,pName->nByte);
	if( pEntry ){
		pAttr = (VmClassAttr *)pEntry->pUserData;
		if( (pAttr->pAttr->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT)) == 0 ){
			if( pAttr->pAttr->iFlags & PH7_CLASS_ATTR_NATIVE_NOWRITE ){
				/* A by-reference argument asks for something to MODIFY, and this
				 * class's handler refuses every write: php's catchable Error, the
				 * same sentence a plain store gets. */
				*pbNoBind = 1;
				return VmThrowNativeNoWrite(&(*pVm),PH7_VmAttrOwner(pAttr),pAttr->pAttr);
			}
			if( pAttr->pAttr->iFlags & PH7_CLASS_ATTR_NATIVE_SET ){
				/* A native class's property is a field of php's own C struct, not
				 * storage a script may alias: php has no ptr_ptr handler for one, so
				 * `g($i->s)` with `function g(&$x)` passes the VALUE and the callee's
				 * write is lost — in SILENCE, unlike the overloaded case below, which
				 * php has a notice for. `preg_match($p,$s,$i->s)` is the same answer. */
				ph7_value *pCur = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pAttr->nIdx);
				*pbNoBind = 1;
				if( pValOut && pCur ){
					PH7_MemObjStore(pCur,pValOut);
				}
				return SXRET_OK;
			}
			if( (pAttr->iState & VM_CLASS_ATTR_UNINIT)
			 && (pAttr->pAttr->iFlags & PH7_CLASS_ATTR_TYPED) ){
				/* php's rule for a REFERENCE fetch of an uninitialized typed property:
				 * seed NULL and bind when the declared type admits one, refuse with
				 * `Cannot access uninitialized non-nullable property ... by reference`
				 * when it does not. A by-VALUE argument takes the ordinary read Error,
				 * which the value re-drive next door produces. */
				sxi32 rcRs = VmRefUninitTypedProperty(&(*pVm),pClass,pAttr,
					(ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pAttr->nIdx));
				if( rcRs != SXRET_OK ){
					*pbNoBind = 1;
					return (rcRs == SXERR_ABORT) ? PH7_ABORT : PH7_EXCEPTION;
				}
			}
			*pnOut = pAttr->nIdx;
			return SXRET_OK;
		}
		/* A static property is the CLASS's: php does not find it through an
		 * instance, so binding `f($o->s)` by reference must not hand out the
		 * class slot — that let a by-ref callee overwrite shared class state
		 * through an object, and with no diagnostic at all (the value pass that
		 * carries the notice at the fetch site never runs for a by-ref arg).
		 * Notice here and fall through to the missing-property handling. */
		if( PH7_VmClassMemberAccess(&(*pVm),pClass,&pAttr->pAttr->sName,
			pAttr->pAttr->iProtection,FALSE) ){
			VmErrorFormat(&(*pVm),PH7_CTX_NOTICE,
				"Accessing static property %z::$%z as non static",
				&pClass->sDisp,pName);
		}
		pAttr = 0;
	}
	if( PH7_ClassExtractMethod(pClass,"__get",sizeof("__get")-1) ){
		/* Overloaded (magic) property: php passes it by-value with a Notice and drops the
		 * write-back — "has no effect". The value it passes is __get's, which the caller
		 * takes through pValOut; leaving the argument NULL instead turned
		 * `sort($o->magic)` — a statement php performs on a temporary — into
		 * `sort(): Argument #1 ($array) must be of type array, null given`.
		 *
		 * `__get` ALONE decides it, which is php's own test
		 * (zend_std_get_property_ptr_ptr consults `ce->__get` and nothing else): a
		 * class carrying only `__set` has no way to ANSWER the fetch, so php falls
		 * through and creates an ordinary dynamic property instead — which is the scope policy's
		 * refusal here, not this notice.
		 *
		 * The notice is the OVERLOAD's, though, not the fetch's: a native class's
		 * VIRTUAL property is a declared name php answers from a handler, and php's
		 * own get_property_ptr_ptr declines it in SILENCE — `$r = &$doc->formatOutput`
		 * binds a temporary there and says nothing. */
		ph7_class_attr *pVirt = PH7_ClassExtractAttribute(pClass,pName->zString,pName->nByte);
		if( pVirt == 0 || (pVirt->iFlags & PH7_CLASS_ATTR_NATIVE_NOSLOT) == 0 ){
			VmErrorFormat(&(*pVm),PH7_CTX_NOTICE,
				"Indirect modification of overloaded property %z::$%z has no effect",
				&pClass->sDisp,pName);
		}
		*pbNoBind = 1;
		if( pValOut && PH7_ClassExtractMethod(pClass,"__get",sizeof("__get")-1)
		 && !VmMagicGuardHeld(pVm,(void *)pThis,pName,'g') ){
			VmMagicGuardPush(pVm,(void *)pThis,pName,'g');
			PH7_ClassInstanceCallMagicMethod(&(*pVm),pClass,pThis,"__get",sizeof("__get")-1,pName,pValOut);
			VmMagicGuardPop(pVm);
		}
		return SXRET_OK;
	}
	{
		ph7_class_attr *pDecl = PH7_ClassExtractAttribute(pClass,pName->zString,pName->nByte);
		if( pDecl && PH7_ATTR_LAZY_ABSENT(pDecl,pThis) ){
			if( pDecl->iFlags & PH7_CLASS_ATTR_NATIVE_NOWRITE ){
				/* Refused with or without a struct behind it. */
				*pbNoBind = 1;
				return VmThrowNativeNoWrite(&(*pVm),pClass,pDecl);
			}
			pDecl = 0;   /* never held: php creates a dynamic property, PHL refuses (the scope policy) */
		}
		if( pDecl && (pDecl->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT)) == 0 ){
			VmRecreateDeclaredAttr(&(*pVm),pThis,pDecl,&pAttr);
		}else if( VmClassAllowsDynamicProps(&(*pVm),pClass) ){
			PH7_VmCreateDynamicAttr(&(*pVm),pThis,pName->zString,pName->nByte,&pAttr);
		}else{
			SyBlob sMsg;
			sxi32 rcT;
			SyBlobInit(&sMsg,&pVm->sAllocator);
			SyBlobFormat(&sMsg,"Cannot create dynamic property %z::$%z",&pClass->sDisp,pName);
			rcT = VmThrowFromVm(&(*pVm),"Error",(const char *)SyBlobData(&sMsg),SyBlobLength(&sMsg));
			SyBlobRelease(&sMsg);
			*pbNoBind = 1;
			return (rcT == SXERR_ABORT) ? PH7_ABORT : PH7_EXCEPTION;
		}
		if( pAttr ){
			*pnOut = pAttr->nIdx;
		}else{
			*pbNoBind = 1;
		}
	}
	return SXRET_OK;
}
/*
 * Walk a captured path's steps over SLOTS: each step vivifies in place and answers the
 * next one, so the terminal slot is what the by-ref binder aliases. Split out of the
 * resolver below because the VALUE walk hands control back to it — an accessor that
 * answered with an OBJECT is a handle, not a temporary, and everything under it is
 * addressable again.
 */
static sxi32 VmWalkStepsFromSlot(ph7_vm *pVm,VmDeferredPath *pPath,sxu32 iFrom,sxu32 nCur,
	ph7_value *pSlot)
{
	sxu32 i;
	sxi32 rc;
	for( i = iFrom ; i < pPath->nStep ; ++i ){
		VmDeferStep *pStep = &pPath->aStep[i];
		if( pStep->isProp ){
			sxu32 nOut = SXU32_HIGH;
			int bNoBind = 0;
			ph7_value sMagicVal;
			int bLastStep = (i + 1 == pPath->nStep);
			PH7_MemObjInit(&(*pVm),&sMagicVal);
			rc = VmBindPropByRef(&(*pVm),(ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nCur),
				&pStep->sProp,&nOut,&bNoBind,bLastStep ? &sMagicVal : 0);
			if( rc != SXRET_OK ){
				PH7_MemObjRelease(&sMagicVal);
				return rc;
			}
			if( bNoBind ){
				/* magic/non-object: nothing to alias, so the argument is passed BY
				 * VALUE — which for an overloaded property is what __get answered,
				 * not the NULL this used to leave behind. */
				if( bLastStep ){
					PH7_MemObjStore(&sMagicVal,pSlot);
					pSlot->nIdx = SXU32_HIGH;
				}
				PH7_MemObjRelease(&sMagicVal);
				return SXRET_OK;
			}
			PH7_MemObjRelease(&sMagicVal);
			nCur = nOut;
		}else{
			ph7_value out;
			ph7_value *pContainer = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nCur);
			if( pContainer == 0 ){
				return SXRET_OK;
			}
			PH7_MemObjInit(&(*pVm),&out);
			/* `f($a[])` bound to a by-reference parameter: php CREATES the next element
			 * and aliases the parameter to it. */
			rc = VmReDriveStep(&(*pVm),PH7_OP_LOAD_IDX,1,pContainer,
				pStep->bAppend ? 0 : &pStep->sKey,&out);
			nCur = out.nIdx;
			PH7_MemObjRelease(&out);
			if( rc != SXRET_OK ){
				return rc;
			}
			if( nCur == SXU32_HIGH ){
				return SXRET_OK; /* no aliasable slot (e.g. a non-lvalue container): pass by value */
			}
		}
	}
	{
		/* The terminal slot is what the by-ref binder aliases, but the argument also has
		 * to CARRY the element's value: a builtin reads what it is handed and writes back
		 * through the slot. That was invisible while a path was only ever captured on a
		 * MISS — the vivified element is NULL and so was the carrier — and stopped being
		 * true when a WRITABLE container's existing element started riding one
		 * (`sort($ao['a'])` reached sort() as NULL). */
		ph7_value *pFinal = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nCur);
		if( pFinal ){
			PH7_MemObjLoad(pFinal,pSlot);
		}
	}
	pSlot->nIdx = nCur;
	return SXRET_OK;
}
/*
 * Walk a captured path's remaining steps over a VALUE rather than a slot — the
 * continuation both resolvers need once the chain has left addressable storage: an
 * overloaded container's answer is a temporary, and everything subscripted off it is a
 * temporary too. bWrite picks php's fetch mode for those steps: a by-REFERENCE argument
 * makes them W fetches, which vivify inside the temporary in SILENCE (php's
 * `f($o['a']['zz'])` says only its notice), while a by-VALUE one reads and warns about a
 * key that is not there.
 */
static sxi32 VmWalkStepsOverValue(ph7_vm *pVm,VmDeferredPath *pPath,sxu32 iFrom,
	ph7_value *pCur,int bWrite,ph7_value *pSlot)
{
	sxi32 rc = SXRET_OK;
	sxi32 nBrc = pVm->nBoundaryRc;
	const void *pResume = (const void *)pVm->pResumeFrame;
	sxu32 i;
	for( i = iFrom ; i < pPath->nStep ; ++i ){
		VmDeferStep *pStep = &pPath->aStep[i];
		ph7_value out;
		if( PH7_VmClassLookupRaised(&(*pVm),nBrc,pResume) ){
			/* The previous step's diagnostic reached an error handler that threw: php's
			 * fetch ends there, and no later step runs (or warns). The resolver hands
			 * the throw on. */
			return SXRET_OK;
		}
		PH7_MemObjInit(&(*pVm),&out);
		if( pStep->isProp && bWrite && (pCur->iFlags & MEMOBJ_OBJ) ){
			/* php's "indirect" only ever describes a VALUE: an object is a HANDLE, so a
			 * write through one lands however the handle was obtained — which is also why
			 * the notice above stays silent for an object. `f($o->magic->p)` with
			 * `function f(&$x)` really does create and write `p` on the object __get
			 * answered with. Bind the property and let the slot walk finish the chain. */
			sxu32 nOut = SXU32_HIGH;
			int bNoBind = 0;
			int bLastStep = (i + 1 == pPath->nStep);
			ph7_value sMagicVal;
			PH7_MemObjRelease(&out);
			PH7_MemObjInit(&(*pVm),&sMagicVal);
			rc = VmBindPropByRef(&(*pVm),pCur,&pStep->sProp,&nOut,&bNoBind,
				bLastStep ? &sMagicVal : 0);
			if( rc != SXRET_OK || bNoBind ){
				if( rc == SXRET_OK && bLastStep ){
					/* An overloaded property one level down: its own notice has been
					 * raised and what __get answered is what php passes. */
					PH7_MemObjStore(&sMagicVal,pSlot);
					pSlot->nIdx = SXU32_HIGH;
				}
				PH7_MemObjRelease(&sMagicVal);
				return rc;
			}
			PH7_MemObjRelease(&sMagicVal);
			return VmWalkStepsFromSlot(&(*pVm),pPath,i + 1,nOut,pSlot);
		}
		if( pStep->isProp ){
			ph7_value nameVal;
			PH7_MemObjInitFromString(&(*pVm),&nameVal,&pStep->sProp);
			rc = VmReDriveStep(&(*pVm),PH7_OP_MEMBER,PH7_MEMBER_READ,pCur,&nameVal,&out);
			PH7_MemObjRelease(&nameVal);
		}else if( pStep->bAppend ){
			/* `f($o['a'][])`: the append lands in the temporary either way. A by-VALUE
			 * binding is php's runtime `Cannot use [] for reading`, the same Error the
			 * slot-based walk raises for it. */
			sxi32 rcAp;
			if( bWrite ){
				/* The appended element is a fresh NULL that nothing else can see —
				 * php binds the parameter to it and the temporary is dropped. */
				PH7_MemObjRelease(pCur);
				*pCur = out;
				continue;
			}
			PH7_MemObjRelease(&out);
			rcAp = VmThrowFromVm(&(*pVm),"Error","Cannot use [] for reading",
				sizeof("Cannot use [] for reading")-1);
			return (rcAp == SXERR_ABORT) ? PH7_ABORT : PH7_EXCEPTION;
		}else{
			rc = VmReDriveStep(&(*pVm),PH7_OP_LOAD_IDX,bWrite ? 1 : 0,pCur,&pStep->sKey,&out);
		}
		PH7_MemObjRelease(pCur);
		*pCur = out;
		if( rc != SXRET_OK ){
			return rc;
		}
	}
	PH7_MemObjStore(pCur,pSlot);
	pSlot->nIdx = SXU32_HIGH;
	return SXRET_OK;
}
/* Resolve a captured lvalue path as a BY-REF target: vivify the whole chain in place and
 * leave pSlot->nIdx pointing at the terminal (aliasable) slot for the by-ref binder. */
static sxi32 VmResolvePathByRef(ph7_vm *pVm,VmDeferredPath *pPath,ph7_value *pSlot)
{
	sxu32 nCur;
	sxi32 rc;
	if( pPath->eRoot == VM_DEFER_ROOT_PREFETCH ){
		/* An overloaded container was asked for something to MODIFY and could only hand
		 * back a value: php notices that the write has no effect and carries on with the
		 * temporary. The notice is raised HERE — the fetch itself cannot know whether the
		 * parameter it feeds is by-reference, and a by-VALUE one is silent. */
		ph7_value cur;
		PH7_MemObjInit(&(*pVm),&cur);
		PH7_MemObjStore(&pPath->sPrefetch,&cur);
		rc = VmPrefetchByRefVerdict(&(*pVm),pPath,&cur);
		if( rc == SXRET_OK ){
			rc = VmWalkStepsOverValue(&(*pVm),pPath,0,&cur,TRUE,pSlot);
		}
		PH7_MemObjRelease(&cur);
		return rc;
	}
	if( pPath->eRoot == 2 ){
		/* Subscripting a string: php refuses a by-ref bind to a string offset — but
		 * it applies its OFFSET rules first, so `f($s["p"])` is the offset TypeError
		 * and `f($s[1.5])` warns about the cast before this Error is raised. */
		sxi32 rcT;
		if( pPath->nStep > 0 && !pPath->aStep[0].isProp ){
			SyBlob sTypeMsg;
			sxi64 iOfft = 0;
			if( VmStringOffsetResolve(&(*pVm),&pPath->aStep[0].sKey,VM_STROFF_LOUD,&iOfft,&sTypeMsg)
				== VM_STROFF_REJECT ){
				rcT = VmThrowBuiltinError(&(*pVm),"TypeError",sizeof("TypeError")-1,&sTypeMsg);
				return (rcT == SXERR_ABORT) ? PH7_ABORT : PH7_EXCEPTION;
			}
		}
		{
			/* WHICH refusal is php's depends on what the argument fetch was reaching
			 * for: the offset ITSELF (`f($s[1])`, one step) cannot be referenced, while
			 * a step INTO it is the same reach-inside every other consumer gets, named
			 * for the STEP — `f($s[0][1])` is `... as an array` and `f($s[0]->p)` is
			 * `... as an object`. php derives all three from the opcode that consumes
			 * the fetch; here the step count and the last step's kind are that. */
			const char *zSoMsg = (pPath->nStep > 1)
				? (pPath->aStep[pPath->nStep-1].isProp
					? "Cannot use string offset as an object"
					: "Cannot use string offset as an array")
				: "Cannot create references to/from string offsets";
			rcT = VmThrowFromVm(&(*pVm),"Error",zSoMsg,SyStrlen(zSoMsg));
		}
		return (rcT == SXERR_ABORT) ? PH7_ABORT : PH7_EXCEPTION;
	}
	if( pPath->eRoot == 1 ){
		ph7_value *pRoot;
		if( pPath->nStep > 0 && pPath->aStep[0].isProp
		 && VmExtractMemObj(&(*pVm),&pPath->sRootName,FALSE,FALSE) == 0 ){
			/* `f($u->a)` with no $u: php's write fetch of a compiled variable does not
			 * create it for a PROPERTY step (a subscript does) -- the null it reads is
			 * refused as the object to modify, and $u stays undefined. */
			SyBlob sMsg;
			sxi32 rcM;
			SyBlobInit(&sMsg,&pVm->sAllocator);
			SyBlobFormat(&sMsg,"Attempt to modify property \"%z\" on null",&pPath->aStep[0].sProp);
			rcM = VmThrowBuiltinError(&(*pVm),"Error",sizeof("Error")-1,&sMsg);
			return (rcM == SXERR_ABORT) ? PH7_ABORT : PH7_EXCEPTION;
		}
		pRoot = VmExtractMemObj(&(*pVm),&pPath->sRootName,FALSE,TRUE); /* vivify $a */
		if( pRoot == 0 ){
			return SXRET_OK;
		}
		nCur = pRoot->nIdx;
	}else{
		nCur = pPath->nRootIdx;
	}
	return VmWalkStepsFromSlot(&(*pVm),pPath,0,nCur,pSlot);
}
/* Resolve a captured lvalue path as a BY-VALUE argument: read the chain (emitting php's
 * undefined-key/property/offset warnings) WITHOUT vivifying, leaving the terminal value in
 * pSlot. Re-drives the read handlers so the warning sequence matches php exactly. */
static sxi32 VmResolvePathByValue(ph7_vm *pVm,VmDeferredPath *pPath,ph7_value *pSlot)
{
	ph7_value cur;
	sxi32 rc;
	PH7_MemObjInit(&(*pVm),&cur);
	if( pPath->eRoot == VM_DEFER_ROOT_PREFETCH ){
		/* The accessor already ran, where php runs it: a by-VALUE argument simply takes
		 * what it answered, in silence. */
		PH7_MemObjStore(&pPath->sPrefetch,&cur);
	}else if( pPath->nStep > 0 && pPath->aStep[0].bAppend ){
		/* `f($a[])`: php's read refuses the `[]` before it looks at $a at all, so an
		 * undefined variable says nothing; the walk below raises the Error */
	}else if( pPath->eRoot == 1 ){
		ph7_value *pRoot = VmExtractMemObj(&(*pVm),&pPath->sRootName,FALSE,FALSE);
		if( pRoot == 0 ){
			sxi32 nBrc = pVm->nBoundaryRc;
			const void *pResume = (const void *)pVm->pResumeFrame;
			VmErrorFormat(&(*pVm),PH7_CTX_WARNING,PH7_VmUndefinedVarFmt(&(*pVm),&pPath->sRootName),&pPath->sRootName);
			if( PH7_VmClassLookupRaised(&(*pVm),nBrc,pResume) ){
				/* The error handler threw: php's fetch ends there, and the steps
				 * after the root never run (or warn) at all. */
				return SXRET_OK;
			}
		}else{
			PH7_MemObjLoad(pRoot,&cur);
			cur.nIdx = pRoot->nIdx;
		}
	}else{
		ph7_value *pRoot = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pPath->nRootIdx);
		if( pRoot ){
			PH7_MemObjLoad(pRoot,&cur);
			cur.nIdx = pRoot->nIdx;
		}
	}
	rc = VmWalkStepsOverValue(&(*pVm),pPath,0,&cur,FALSE,pSlot);
	PH7_MemObjRelease(&cur);
	return rc;
}
/*
 * Is this actual argument REFUSED by a by-reference parameter?
 *
 * php answers from the argument's compile-time SHAPE, which the call site carries in
 * VmCallArgMap.nNonLvalMask (GenStateArgShape, compile.c): a literal, an operator or
 * cast result, a class constant, `@$x`, `$o?->p` or an assignment is a hard non-lvalue
 * and binding one is `Argument #N ($p) could not be passed by reference`.
 *
 * nPos is the argument's position on the operand stack, which is the position the
 * compiler classified — named arguments change which FORMAL a slot binds to, not the
 * slot's index, so both binders index the mask the same way.
 *
 * Without a shape mask (a SPREAD call, an engine-synthesized call, an indirect dispatch
 * through call_user_func or an array callable) this falls back to the runtime test the
 * binders used before: no slot to write back through, and not one of the values PH7 has
 * always passed by value instead. That test cannot tell a literal from a call RESULT —
 * php accepts the latter — which is exactly why the mask exists.
 */
PH7_PRIVATE int PH7_VmArgRefusedByRef(VmCallArgMap *pMap,sxu32 nPos,ph7_value *pVal)
{
	if( pMap && pMap->bArgShapes && nPos < 31 ){
		return (pMap->nNonLvalMask & (1u << nPos)) != 0;
	}
	if( pVal->nIdx != SXU32_HIGH ){
		return 0;
	}
	return (pVal->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_OBJ|MEMOBJ_RES|MEMOBJ_NULL)) == 0
	    && (pVal->iFlags & MEMOBJ_AUX_CUFVAL) == 0;
}
/*
 * An ELEMENT of a temporary (`[1, 2][0]`, `K[0]`) bound to a by-reference parameter
 * (VmCallArgMap.nTempDimMask). php fetches such an argument for writing, and a write
 * into a container that is no variable is "Cannot use temporary expression in write
 * context" -- thrown as the argument is sent, before the callee runs. (php refuses it
 * at compile time instead when it already knows the callee.) Answers 0 when the
 * position is not one, else the throw's status.
 */
PH7_PRIVATE sxi32 PH7_VmTempDimByRef(ph7_vm *pVm,ph7_vm_func *pCallee,VmCallArgMap *pMap,sxu32 nPos)
{
	SyBlob sMsg;
	sxi32 rc;
	if( pMap == 0 || !pMap->bArgShapes || nPos >= 31 || (pMap->nTempDimMask & (1u << nPos)) == 0 ){
		return 0;
	}
	SyBlobInit(&sMsg,&pVm->sAllocator);
	SyBlobAppend(&sMsg,"Cannot use temporary expression in write context",
		sizeof("Cannot use temporary expression in write context")-1);
	rc = PH7_VmThrowCallSiteError(&(*pVm),pCallee,&sMsg);
	return rc == PH7_ABORT ? PH7_ABORT : PH7_EXCEPTION;
}
/*
 * The same call site's OTHER answer: the argument is the RESULT of a call or of `new`.
 *
 * php cannot know at compile time whether the callee returns a reference, so it defers
 * to the value: one that arrived WITH a reference binds silently, and one without gets
 * php's E_NOTICE and the callee then operates on the temporary. Emitting it is all this
 * does — a temp-call argument is never refused.
 */
/*
 * A typed by-REFERENCE parameter's coercion belongs to the CALLER's variable. php
 * converts the actual in weak mode and the REFERENCE then holds the conversion, so
 * `$v = 1.0; f($v);` with `function f(int &$x)` leaves both views int(1). PHL ran the
 * declared-type check on the operand-stack COPY while the binder aliases the caller's
 * slot by index, so the conversion reached neither the callee (which reads through the
 * alias) nor the caller: both stayed float, and every other pair did the same
 * (`float &$y` given an int, `string &$s` given an int, `bool &$b` given an int).
 *
 * Writes back only when the check actually changed the value's TYPE — an untyped
 * parameter, or one the actual already satisfies, copies nothing.
 */
PH7_PRIVATE void PH7_VmByRefArgWriteBack(ph7_vm *pVm,ph7_value *pArg,sxi32 iPreFlags)
{
	ph7_value *pSlot;
	if( pArg->nIdx == SXU32_HIGH
	 || (pArg->iFlags & MEMOBJ_ALL) == (iPreFlags & MEMOBJ_ALL) ){
		return;
	}
	pSlot = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pArg->nIdx);
	if( pSlot && pSlot != pArg ){
		PH7_MemObjStore(pArg,pSlot);
	}
}
PH7_PRIVATE void PH7_VmArgTempCallNotice(ph7_vm *pVm,VmCallArgMap *pMap,sxu32 nPos,ph7_value *pVal)
{
	if( pMap == 0 || !pMap->bArgShapes || nPos >= 31 ){
		return;
	}
	if( (pMap->nTempCallMask & (1u << nPos)) == 0 ){
		return;
	}
	if( pVal->nIdx != SXU32_HIGH ){
		return; /* a by-reference RETURN: php is silent and binds it */
	}
	if( pMap->aArgLine && pMap->aArgLine[nPos] ){
		/* php's notice is the argument's SEND, on the argument's own line */
		sxu32 nSave = pVm->nCurLine;
		pVm->nCurLine = pMap->aArgLine[nPos];
		VmErrorFormat(&(*pVm),PH7_CTX_NOTICE,"Only variables should be passed by reference");
		pVm->nCurLine = nSave;
		return;
	}
	VmErrorFormat(&(*pVm),PH7_CTX_NOTICE,"Only variables should be passed by reference");
}
/*
 * A GENERATOR's arguments are bound at the `g(...)` that BUILDS the Generator object,
 * before any resume — php's rule, and where php also refuses a by-reference parameter
 * handed a non-variable. That branch collects its actuals into a vector of its own (and
 * reorders it for named arguments), so neither of the two OP_CALL binders ever sees them
 * and `function g(&$x){ yield; } g(1 + 1);` built a Generator in silence.
 *
 * Answers PH7_EXCEPTION (or PH7_ABORT) for the first refused position, having raised the
 * throw; SXRET_OK otherwise, with php's temp-call notice emitted along the way. Named
 * arguments are resolved by NAME against the formals here rather than through the
 * branch's own mapping, which is built later and freed inside its block.
 */
static sxi32 VmScreenGenByRefArgs(ph7_vm *pVm,ph7_vm_func *pFunc,VmCallArgMap *pMap,
	ph7_value *pArg,sxu32 nActual,ph7_class *pSelfHint)
{
	ph7_vm_func_arg *aFormal = (ph7_vm_func_arg *)SySetBasePtr(&pFunc->aArgs);
	sxu32 nFormal = SySetUsed(&pFunc->aArgs);
	sxu32 i;
	for( i = 0 ; i < nActual ; ++i ){
		sxu32 n = i;
		if( pMap && pMap->bHasNamed && i < pMap->nTotal && pMap->aNames[i].nByte > 0 ){
			for( n = 0 ; n < nFormal ; ++n ){
				if( pMap->aNames[i].nByte == SyStringLength(&aFormal[n].sName)
				 && SyMemcmp(pMap->aNames[i].zString,SyStringData(&aFormal[n].sName),
					pMap->aNames[i].nByte) == 0 ){
					break;
				}
			}
		}
		if( n >= nFormal || (aFormal[n].iFlags & VM_FUNC_ARG_BY_REF) == 0 ){
			continue;
		}
		{
			sxi32 rcTd = PH7_VmTempDimByRef(&(*pVm),pFunc,pMap,i);
			if( rcTd ){
				return rcTd;
			}
		}
		if( PH7_VmArgRefusedByRef(pMap,i,&pArg[i]) ){
			sxi32 rcT = VmThrowByRefRefusal(&(*pVm),
				(pFunc->iFlags & VM_FUNC_CLASS_METHOD) ? pSelfHint : 0,
				&pFunc->sName,pFunc,n + 1,&aFormal[n].sName);
			return (rcT == PH7_ABORT) ? PH7_ABORT : PH7_EXCEPTION;
		}
		PH7_VmArgTempCallNotice(&(*pVm),pMap,i,&pArg[i]);
	}
	return SXRET_OK;
}
/*
 * The status a resolver answers once a diagnostic it raised reached an error handler that
 * threw: the parked C-boundary status, taken over (the caller routes it now, so the fetch
 * point must not fire it again), or PH7_EXCEPTION when a try caught it in place and only
 * the resume record says so.
 */
static sxi32 VmResolveRaisedRc(ph7_vm *pVm,sxi32 nBrcBefore)
{
	sxi32 rc = pVm->nBoundaryRc;
	if( rc != nBrcBefore && rc != 0 ){
		pVm->nBoundaryRc = nBrcBefore;
		return rc;
	}
	return PH7_EXCEPTION;
}
/*
 * A host function's by-reference mask over the STACK slots of one call: a named
 * actual is by-reference when the parameter its NAME picks is (PH7_VmSigNamedParam),
 * not the one at its stack position -- `is_callable('f', callable_name: $n)` is slot
 * 1 and parameter 2. A name no declared parameter takes binds by value.
 */
static sxu32 VmHostSlotByRefMask(const ph7_user_func *pFunc,const VmCallArgMap *pMap,sxu32 nSlot)
{
	sxu32 nMask = 0, n;
	if( pMap == 0 || !pMap->bHasNamed ){
		return pFunc->nByRefMask;
	}
	for( n = 0 ; n < nSlot && n < 31 ; ++n ){
		sxu32 iPos = n;
		if( n < pMap->nTotal && pMap->aNames[n].nByte > 0 ){
			int bVariadic;
			int iNamed = PH7_VmSigNamedParam(pFunc->zSig,&pMap->aNames[n],&bVariadic);
			if( iNamed < 0 ){
				continue;
			}
			iPos = (sxu32)iNamed;
		}
		if( iPos < 31 && (pFunc->nByRefMask & (1u << iPos)) ){
			nMask |= 1u << n;
		}
	}
	return nMask;
}
PH7_PRIVATE sxu32 PH7_VmHostSlotByRefMask(const ph7_user_func *pFunc,const VmCallArgMap *pMap,sxu32 nSlot)
{
	return VmHostSlotByRefMask(pFunc,pMap,nSlot);
}
/*
 * D1: resolve deferred call arguments in [pArg, pTos) before the callee consumes them.
 *
 * A plain `$var` call argument whose callee signature is unknown at compile time is
 * emitted as a DEFERRED load (OP_LOAD iP1=1,iP2=3): when the variable does not exist it
 * yields a NULL slot tagged MEMOBJ_AUX_DEFERRED that carries the variable name in x.pOther
 * (a VM-lifetime bytecode string). This helper runs at each OP_CALL dispatch branch, while
 * pVm->pFrame is still the CALLER frame, once the callee's by-ref shape is known:
 *
 *   by-ref position  -> create the variable in the caller frame now and give the slot its
 *                       real nIdx so the ordinary by-ref binder aliases it (silent, as php).
 *   by-value position-> raise php's "Undefined variable $x" and pass a clean NULL WITHOUT
 *                       creating the variable in the caller.
 *
 * The by-ref decision for positional argument n comes from, in priority order:
 *   bAllByValue  -> everything by-value (an unresolvable/erroring callee);
 *   bAllByRef    -> everything by-ref (the indirect array-callable/__invoke dispatch paths,
 *                   which historically over-vivified every plain-var arg — preserved here
 *                   rather than regressed; their by-value refinement is a later slice);
 *   pFormal      -> a user function's formal-argument array (honoring a trailing variadic);
 *   nByRefMask   -> a builtin by-ref position bitmask (used when pFormal == 0).
 *
 * A DEFINED variable never carries the marker (it loads with its real nIdx), so this is a
 * no-op for it; a call with no deferred args pays only one flag test per slot.
 */
PH7_PRIVATE sxi32 PH7_VmResolveDeferredArgs(
	ph7_vm *pVm,
	ph7_value *pArg,
	ph7_value *pTos,
	ph7_vm_func_arg *pFormal,
	sxu32 nFormal,
	sxu32 nByRefMask,
	int bAllByRef,
	int bAllByValue,
	VmCallArgMap *pCallMap)
{
	ph7_value *p;
	sxu32 n = 0;
	sxi32 nBrc = pVm->nBoundaryRc;
	const void *pResume = (const void *)pVm->pResumeFrame;
	for( p = pArg ; p < pTos ; ++p, ++n ){
		int bByRef = 0;
		int bDeferred = (p->iFlags & (MEMOBJ_AUX_DEFERRED|MEMOBJ_AUX_DEFPATH)) != 0;
		SyString sName;
		if( !bDeferred && (p->iFlags & MEMOBJ_AUX_STROFFSET) == 0
		 && (bAllByValue || SyHashTotalEntry(&pVm->hTypedSlot) == 0) ){
			/* Nothing deferred in this position, and no slot in the VM could refuse
			 * being aliased -- the ordinary case, out through one test. */
			continue;
		}
		if( bAllByValue ){
			bByRef = 0;
		}else if( bAllByRef ){
			/* bAllByRef comes ONLY from the array-callable-value and __invoke dispatch paths,
			 * which cannot expose the target's per-parameter by-ref flags here. Commit 1 chose
			 * to over-vivify every deferred PLAIN-VAR arg on those paths (harmless: it just
			 * materializes the caller variable), and that is preserved. But a deferred
			 * ELEMENT/PROPERTY (MEMOBJ_AUX_DEFPATH) must NOT be blanket-vivified there: a missing
			 * property would fatal ("Cannot create dynamic property") and a missing element would
			 * silently vivify + swallow php's "Undefined array key" warning. Resolve those
			 * by-value (warn + pass NULL), which matches php for a by-VALUE __invoke/callable —
			 * the genuine by-ref-out-param-into-an-element case stays unsupported here, exactly
			 * as it was before this slice. */
			bByRef = (p->iFlags & MEMOBJ_AUX_DEFPATH) ? 0 : 1;
		}else if( pFormal ){
			sxu32 idx = n;
			if( pCallMap && pCallMap->bHasNamed && n < pCallMap->nTotal
			 && pCallMap->aNames[n].nByte > 0 ){
				/* A NAMED actual binds to the formal its NAME picks, not to the one at its
				 * stack position: `r(x: $a["k"])` is argument #1 on the stack and parameter
				 * $x in the declaration. Reading the by-ref-ness positionally consulted the
				 * wrong formal, so a by-reference named argument naming a missing element
				 * warned `Undefined array key` and passed NULL where php creates it. */
				sxu32 f;
				idx = SXU32_HIGH;
				for( f = 0 ; f < nFormal ; ++f ){
					if( pCallMap->aNames[n].nByte == SyStringLength(&pFormal[f].sName)
					 && SyMemcmp(pCallMap->aNames[n].zString,
						SyStringData(&pFormal[f].sName),pCallMap->aNames[n].nByte) == 0 ){
						idx = f;
						break;
					}
				}
			}else if( idx >= nFormal ){
				/* Beyond the declared formals: a trailing variadic absorbs the tail
				 * (and dictates its by-ref-ness); otherwise the extra arg is by-value. */
				idx = (nFormal > 0 && (pFormal[nFormal-1].iFlags & VM_FUNC_ARG_VARIADIC))
					? nFormal - 1 : SXU32_HIGH;
			}
			if( idx != SXU32_HIGH ){
				bByRef = (pFormal[idx].iFlags & VM_FUNC_ARG_BY_REF) != 0;
			}
		}else{
			bByRef = (n < 31 && (nByRefMask & (1u << n))) ? 1 : 0;
		}
		if( !bDeferred ){
			/* An argument that ALREADY resolved to a slot, in a by-reference
			 * position: php screens the property behind it here, because binding
			 * the callee's parameter to it is an INDIRECT modification -- the
			 * callee's write would reach a readonly property, or a native one whose
			 * handler refuses every write, with nothing in the way. This is the one
			 * place both kinds of callee agree on: a user function's formals and a
			 * builtin's signature-derived mask both arrive here. */
			if( bByRef && (p->iFlags & MEMOBJ_AUX_STROFFSET)
			 && !(pCallMap && pCallMap->bArgShapes && n < 31 && (pCallMap->nTempDimMask & (1u << n))) ){
				/* a string OFFSET -- of a variable or of a call's result (`f(g()[0])`)
				 * -- is no slot to bind, and php refuses it as every reference
				 * to one (a LITERAL's, `"abc"[0]`, is the temporary-expression
				 * refusal PH7_VmTempDimByRef raises at the bind) */
				sxi32 rcSo = VmThrowFromVm(&(*pVm),"Error","Cannot create references to/from string offsets",
					sizeof("Cannot create references to/from string offsets")-1);
				return (rcSo == SXERR_ABORT) ? PH7_ABORT : PH7_EXCEPTION;
			}
			if( bByRef && PH7_VmGuardedObjectByCopy(&(*pVm),p->nIdx) ){
				/* a readonly or set-guarded property's object goes to the callee as a copy */
				p->nIdx = SXU32_HIGH;
				p->iFlags |= MEMOBJ_AUX_CUFVAL;
			}else if( bByRef ){
				sxi32 rcInd = PH7_VmCheckIndirectModify(&(*pVm),p->nIdx);
				if( rcInd != SXRET_OK ){
					return rcInd;
				}
			}
			continue;
		}
		if( p->iFlags & MEMOBJ_AUX_DEFPATH ){
			/* D1 commit 2: a deferred array-element/property lvalue. Detach the descriptor
			 * FIRST (so an exception mid-resolve, or a later stack release, cannot double-free
			 * it) then re-walk it in the chosen mode. */
			VmDeferredPath *pPath = (VmDeferredPath *)p->x.pOther;
			sxi32 rc;
			p->iFlags &= ~MEMOBJ_AUX_DEFPATH;
			p->x.pOther = 0;
			MemObjSetType(p,MEMOBJ_NULL);
			p->nIdx = SXU32_HIGH;
			if( bByRef ){
				rc = VmResolvePathByRef(&(*pVm),pPath,p);
			}else{
				rc = VmResolvePathByValue(&(*pVm),pPath,p);
			}
			VmFreeDeferredPath(pPath);
			if( rc != SXRET_OK ){
				return rc;
			}
			if( PH7_VmClassLookupRaised(&(*pVm),nBrc,pResume) ){
				/* A diagnostic of the walk reached an error handler that threw. php
				 * stops at that SEND: no later operand is read, and the call is not
				 * made. The throw is the caller's to route, as if this had raised it. */
				return VmResolveRaisedRc(&(*pVm),nBrc);
			}
			continue;
		}
		/* Recover the deferred variable name and drop the marker + carrier. */
		SyStringInitFromBuf(&sName,(const char *)p->x.pOther,
			p->x.pOther ? SyStrlen((const char *)p->x.pOther) : 0);
		p->iFlags &= ~MEMOBJ_AUX_DEFERRED;
		p->x.pOther = 0;
		if( bByRef ){
			/* Materialize in the caller frame; the value stays NULL, only the slot
			 * back-reference (nIdx) matters for the by-ref binder / write-back. */
			ph7_value *pObj = VmExtractMemObj(&(*pVm),&sName,FALSE,TRUE);
			if( pObj ){
				p->nIdx = pObj->nIdx;
			}
		}else{
			/* A variable a frameless call's operand names may exist by now -- it was
			 * left unread on purpose (OP_LOAD iP2 = 5), or a later argument created
			 * it -- and is read here. */
			ph7_value *pObj = VmExtractMemObj(&(*pVm),&sName,FALSE,FALSE);
			if( pObj ){
				PH7_MemObjLoad(pObj,p);
				p->nIdx = pObj->nIdx;
				continue;
			}
			/* php warns and passes NULL without creating the variable; the slot is
			 * already a clean NULL with nIdx == SXU32_HIGH from the deferred load. */
			VmErrorFormat(&(*pVm),PH7_CTX_WARNING,PH7_VmUndefinedVarFmt(&(*pVm),&sName),&sName);
			if( PH7_VmClassLookupRaised(&(*pVm),nBrc,pResume) ){
				return VmResolveRaisedRc(&(*pVm),nBrc); /* likewise */
			}
		}
	}
	return SXRET_OK;
}
/*
 * Did resolving a class NAME raise?
 *
 * The lookup can run an AUTOLOADER, and that autoloader can throw. The boundary rail
 * either parks the status in nBoundaryRc or — when a try caught it in place — records a
 * resume frame; either way the throw is already the engine's to land. A call site that
 * sees the class "missing" and piles its own `Class "X" not found` Error on top reports a
 * failure php never reports, and that second Error belongs to nobody: it came back
 * UNCAUGHT and killed the script right after the real exception had been handled.
 *
 * Snapshot (nBoundaryRc, pResumeFrame) before the lookup and pass them here after.
 */
PH7_PRIVATE int PH7_VmClassLookupRaised(ph7_vm *pVm,sxi32 nBrcBefore,const void *pResumeBefore)
{
	return pVm->nBoundaryRc != nBrcBefore || (const void *)pVm->pResumeFrame != pResumeBefore;
}
/*
 * Name php's error for a class+method callable that the DIRECT `$cb()` dispatch cannot
 * call, or return 0 when it resolves.
 *
 * The shared dispatcher (PH7_VmCallUserFunctionWithMap) answers SXRET_OK with a NULL
 * result for an unresolvable pair — silence a caller cannot detect — so the direct call
 * site has to decide for itself. It used to do that only for the ARRAY form; the
 * `"Class::method"` STRING form went straight to the dispatcher, and `$cb='C::nosuch'`
 * evaluated to NULL with no diagnostic at all where php throws.
 *
 * pClass is the resolved target class (0 when the name named nothing); zCls/nCls is the
 * class name AS WRITTEN, which is what php's not-found message quotes. bStaticForm says the
 * target was a class NAME rather than an object. Messages that interpolate a name are built
 * into zBuf.
 *
 * Visibility is NOT decided here: an inaccessible method is diagnosed downstream by the
 * dispatch itself ("Call to private method C::p() from global scope"), php-exact already —
 * and php reports visibility BEFORE staticness, so the static rule below has to stay quiet
 * for a method this scope could not reach anyway.
 */
static const char * VmCallableClassMethodError(
	ph7_vm *pVm,
	ph7_class *pClass,             /* Resolved target class, or 0 */
	const char *zCls,sxu32 nCls,   /* Its name as the callable wrote it */
	const char *zMeth,sxu32 nMeth, /* The method name */
	int bStaticForm,               /* TRUE when the target is a class NAME, not an object */
	char *zBuf,int nBuf            /* Scratch for the messages that quote a name */
	)
{
	ph7_class_method *pMethod;
	SyString sMeth;
	/* php's fallback for a name this class cannot reach: when the CALLER holds a `$this`
	 * that is an instance of it, the name resolves to the __call TRAMPOLINE rather than to
	 * __callStatic — and a trampoline is a NON-STATIC function, so this dispatch, which
	 * carries no object, refuses it exactly as it refuses any other non-static method named
	 * through a class. The callback spellings bind that receiver and run (php's
	 * direct-vs-callback asymmetry, one rule apart). The message names the class the
	 * callable WROTE and the name as written, even when the name is a declared static
	 * method: it is the trampoline being refused, not the method. */
	int bFallback = bStaticForm && PH7_VmStaticFallbackThis(&(*pVm),pClass) != 0;
	if( pClass == 0 ){
		SyBufferFormat(zBuf,nBuf,"Class \"%.*s\" not found",(int)nCls,zCls);
		return zBuf;
	}
	pMethod = PH7_ClassMethodIsHook(zMeth,nMeth) ? 0 : PH7_ClassExtractMethod(pClass,zMeth,nMeth);
	if( pMethod == 0 ){
		if( bFallback ){
			SyBufferFormat(zBuf,nBuf,"Non-static method %z::%.*s() cannot be called statically",
				&pClass->sDisp,(int)nMeth,zMeth);
			return zBuf;
		}
		/* A class that answers for unknown names through the catch-all has nothing to
		 * report: php runs __callStatic (class-name target) / __call (object target) for
		 * ANY method name, and the dispatcher below routes it. */
		const char *zMagic = bStaticForm ? "__callStatic" : "__call";
		if( PH7_ClassExtractMethod(pClass,zMagic,(sxu32)SyStrlen(zMagic)) ){
			return 0;
		}
		SyBufferFormat(zBuf,nBuf,"Call to undefined method %z::%.*s()",
			&pClass->sDisp,(int)nMeth,zMeth);
		return zBuf;
	}
	/* An ABSTRACT method (an interface's included) has no body to call — the same message
	 * the `C::m()` SYNTAX raises in vm_ops_oo.c, which this dispatch reached only as a
	 * mangled internal function name. */
	SyStringInitFromBuf(&sMeth,zMeth,nMeth);
	if( pMethod->iFlags & PH7_CLASS_ATTR_ABSTRACT ){
		SyBufferFormat(zBuf,nBuf,"Cannot call abstract method %z::%z()",&pClass->sDisp,&sMeth);
		return zBuf;
	}
	/* Named through a class NAME, a non-static method is never callable: php refuses even
	 * when the CALLER has a compatible $this (unlike call_user_func, which binds it). The
	 * message names the OWNING class and the method's declared spelling. */
	{
		SyString sDecl;
		int bAccessible;
		SyStringInitFromBuf(&sDecl,SyStringData(&pMethod->sFunc.sName),
			SyStringLength(&pMethod->sFunc.sName));
		bAccessible = pMethod->iProtection == PH7_CLASS_PROT_PUBLIC
			|| PH7_VmClassMemberAccess(&(*pVm),PH7_VmMethodScopeName(&(*pVm),pClass,pMethod),
				&sDecl,pMethod->iProtection,FALSE);
		if( !bAccessible && bFallback ){
			/* Inaccessible goes the same way as missing: php never reports the visibility,
			 * because the name resolved to the trampoline before visibility could matter. */
			SyBufferFormat(zBuf,nBuf,"Non-static method %z::%.*s() cannot be called statically",
				&pClass->sDisp,(int)nMeth,zMeth);
			return zBuf;
		}
		if( bStaticForm && (pMethod->iFlags & PH7_CLASS_ATTR_STATIC) == 0 && bAccessible ){
			/* Deciding class vs NAMED class: a trait is php's compile-time construct, so
			 * every message names the class that composed it (PH7_VmMethodScopeName). */
			SyBufferFormat(zBuf,nBuf,"Non-static method %z::%z() cannot be called statically",
				&PH7_VmMethodScopeName(&(*pVm),pClass,pMethod)->sName,&sDecl);
			return zBuf;
		}
	}
	return 0;
}
/*
 * php's visibility refusal for a method call, worded once: "Call to private A::m() from
 * scope S" (or "from global scope"). Two sites raise it — OP_CALL's screen and the
 * first-class-callable one below — and php names the DECLARING class, not the class the
 * lookup went through.
 */
static const char * VmMethodVisibilityMsg(ph7_vm *pVm,ph7_class *pDecl,
	const char *zMeth,sxu32 nMeth,sxi32 iProtection,char *zBuf,int nBuf)
{
	const char *zVis = iProtection == PH7_CLASS_PROT_PRIVATE ? "private" : "protected";
	ph7_class *pScope = PH7_VmCallerScope(&(*pVm));
	if( pScope ){
		SyBufferFormat(zBuf,nBuf,"Call to %s method %z::%.*s() from scope %z",
			zVis,&pDecl->sDisp,(int)nMeth,zMeth,&pScope->sDisp);
	}else{
		SyBufferFormat(zBuf,nBuf,"Call to %s method %z::%.*s() from global scope",
			zVis,&pDecl->sDisp,(int)nMeth,zMeth);
	}
	return zBuf;
}
/*
 * Is this class+method pair one a call would reach DIRECTLY from here — a real method (not
 * abstract, not a name only the catch-all answers) that the current scope may call? php
 * decides exactly this when it BUILDS a method Closure, and stores the resolved function; the
 * answer is what the VM_INSTANCE_FCC_SCREENED mark records, so the invocation never asks again.
 * A pair that answers FALSE here is the __call/__callStatic trampoline's, and its closure must
 * keep routing there.
 */
PH7_PRIVATE int PH7_VmFccMethodIsDirect(ph7_vm *pVm,ph7_class *pClass,const char *zName,sxu32 nName)
{
	ph7_class_method *pMethod;
	SyString sDecl;
	if( pClass == 0 || nName < 1 ){
		return 0;
	}
	pMethod = PH7_ClassMethodIsHook(zName,nName) ? 0 : PH7_ClassExtractMethod(pClass,zName,nName);
	if( pMethod == 0 || (pMethod->iFlags & PH7_CLASS_ATTR_ABSTRACT) ){
		return 0;
	}
	if( pMethod->iProtection == PH7_CLASS_PROT_PUBLIC ){
		return 1;
	}
	SyStringInitFromBuf(&sDecl,SyStringData(&pMethod->sFunc.sName),
		SyStringLength(&pMethod->sFunc.sName));
	/* The OWNING class decides (a trait method is owned by the class that composed it) — the
	 * same argument every other visibility site passes. */
	return PH7_VmClassMemberAccess(&(*pVm),PH7_VmMethodScopeName(&(*pVm),pClass,pMethod),
		&sDecl,pMethod->iProtection,FALSE) ? 1 : 0;
}
/*
 * Resolve `$o->m(...)` / `C::m(...)` the way php resolves the CALL it stands for, and say
 * why when it cannot. php builds a first-class callable through the same member lookup a
 * real call goes through, so every refusal a call would raise happens HERE, at creation:
 * an undefined method, an inaccessible one, an abstract one, and a non-static one named
 * through a class with no receiver to run on. PHL created a Closure for all four and only
 * discovered the problem when (and if) it was invoked — a closure that is built and dropped
 * reported nothing at all.
 *
 * The receiver is the other half of the same lookup. php's ZEND_INIT_STATIC_METHOD_CALL
 * binds the CALLING frame's `$this` when the resolved method is non-static and that object
 * is an instance of the named class, which is what makes `self::m(...)` inside an instance
 * method a working callable rather than a static one; PHL bound only the scope, so the
 * closure could never run. *ppRecv is that object, or 0 for a genuinely static callable.
 *
 * Answers 0 when the callable is valid. Messages that quote a name are built into zBuf.
 */
static const char * VmFccMemberError(ph7_vm *pVm,ph7_class *pClass,
	const char *zCls,sxu32 nCls,const char *zMeth,sxu32 nMeth,int bStaticForm,
	ph7_class_instance **ppRecv,char *zBuf,int nBuf)
{
	ph7_class_method *pMethod;
	SyString sDecl;
	*ppRecv = 0;
	if( pClass == 0 ){
		SyBufferFormat(zBuf,nBuf,"Class \"%.*s\" not found",(int)nCls,zCls);
		return zBuf;
	}
	pMethod = nMeth > 0 && !PH7_ClassMethodIsHook(zMeth,nMeth) ? PH7_ClassExtractMethod(pClass,zMeth,nMeth) : 0;
	if( pMethod == 0 ){
		/* A name the class answers through the catch-all is callable, and the catch-all
		 * the STATIC spelling reaches depends on the receiver, exactly as it does for a
		 * call (PH7_VmStaticFallbackThis). */
		if( bStaticForm ){
			*ppRecv = PH7_VmStaticFallbackThis(&(*pVm),pClass);
			if( *ppRecv
			 || PH7_ClassExtractMethod(pClass,"__callStatic",sizeof("__callStatic")-1) ){
				return 0;
			}
		}else if( PH7_ClassExtractMethod(pClass,"__call",sizeof("__call")-1) ){
			return 0;
		}
		SyBufferFormat(zBuf,nBuf,"Call to undefined method %z::%.*s()",
			&pClass->sDisp,(int)nMeth,zMeth);
		return zBuf;
	}
	SyStringInitFromBuf(&sDecl,SyStringData(&pMethod->sFunc.sName),
		SyStringLength(&pMethod->sFunc.sName));
	if( pMethod->iFlags & PH7_CLASS_ATTR_ABSTRACT ){
		/* Named through the CLASS only: an instance of an abstract class cannot exist, so
		 * the object spelling never reaches an abstract body. */
		SyBufferFormat(zBuf,nBuf,"Cannot call abstract method %z::%.*s()",
			&pClass->sDisp,(int)nMeth,zMeth);
		return zBuf;
	}
	if( pMethod->iProtection != PH7_CLASS_PROT_PUBLIC
	 && !(!bStaticForm && PH7_VmScopeOwnsPrivateMethod(&(*pVm),pClass,pMethod))
	 && !PH7_VmClassMemberAccess(&(*pVm),PH7_VmMethodScopeName(&(*pVm),pClass,pMethod),
			&sDecl,pMethod->iProtection,FALSE) ){
		/* Inaccessible: the catch-all answers for it, on the same receiver a call would use. */
		*ppRecv = bStaticForm ? PH7_VmStaticFallbackThis(&(*pVm),pClass) : 0;
		if( *ppRecv ){
			return 0;
		}
		if( bStaticForm
			? PH7_ClassExtractMethod(pClass,"__callStatic",sizeof("__callStatic")-1) != 0
			: PH7_ClassExtractMethod(pClass,"__call",sizeof("__call")-1) != 0 ){
			return 0;
		}
		/* The DECIDING class is the declaring one (its trait grants live there); the class
		 * php NAMES is the composing one — a trait has no runtime existence in php. */
		return VmMethodVisibilityMsg(&(*pVm),PH7_VmMethodScopeName(&(*pVm),pClass,pMethod),
			zMeth,nMeth,pMethod->iProtection,zBuf,nBuf);
	}
	if( bStaticForm && (pMethod->iFlags & PH7_CLASS_ATTR_STATIC) == 0 ){
		*ppRecv = PH7_VmCallerThisFor(&(*pVm),pClass);
		if( *ppRecv == 0 ){
			SyBufferFormat(zBuf,nBuf,"Non-static method %z::%z() cannot be called statically",
				&PH7_VmMethodScopeName(&(*pVm),pClass,pMethod)->sName,&sDecl);
			return zBuf;
		}
	}
	return 0;
}
/*
 * The receiver a callable VALUE naming a method through a class (`'C::m'`, `['C','m']`)
 * binds when Closure::fromCallable() turns it into a closure: the same one the syntactic
 * `C::m(...)` binds, so the closure keeps the caller's `$this` after it leaves the method
 * that made it. 0 for a static method, or when there is no compatible receiver.
 */
PH7_PRIVATE ph7_class_instance * PH7_VmFccClassReceiver(ph7_vm *pVm,ph7_class *pClass,
	const char *zMeth,sxu32 nMeth)
{
	ph7_class_instance *pRecv = 0;
	char zBuf[160];
	if( pClass == 0 || VmFccMemberError(&(*pVm),pClass,0,0,zMeth,nMeth,TRUE,
			&pRecv,zBuf,(int)sizeof(zBuf)) != 0 ){
		return 0;
	}
	return pRecv;
}
/*
 * The same resolution for a LITERAL `X::__construct(...)`, which php's compiler turns into a
 * request for the class's constructor rather than a method lookup -- the call's own rule
 * (vm_ops_oo.c, the static OP_MEMBER): a class with none is "Cannot call constructor" with
 * no catch-all, the only visibility refusal is a PRIVATE constructor reached with a `$this`
 * whose class is not the constructor's own, and anything else needs a receiver that is an
 * instance of the class, or it is the non-static Error.
 */
static const char * VmFccCtorError(ph7_vm *pVm,ph7_class *pClass,ph7_class_instance **ppRecv,
	char *zBuf,int nBuf)
{
	ph7_class_method *pMethod = PH7_ClassExtractMethod(pClass,"__construct",sizeof("__construct")-1);
	ph7_class_instance *pRawThis = PH7_VmCallerThis(&(*pVm));
	*ppRecv = 0;
	if( pMethod == 0 ){
		return "Cannot call constructor";
	}
	if( pRawThis && pMethod->iProtection == PH7_CLASS_PROT_PRIVATE
	 && pRawThis->pClass != PH7_VmMethodScopeName(&(*pVm),pClass,pMethod) ){
		SyBufferFormat(zBuf,nBuf,"Cannot call private %z::__construct()",&pClass->sDisp);
		return zBuf;
	}
	*ppRecv = PH7_VmCallerThisFor(&(*pVm),pClass);
	if( *ppRecv == 0 ){
		SyBufferFormat(zBuf,nBuf,"Non-static method %z::%z() cannot be called statically",
			&PH7_VmMethodScopeName(&(*pVm),pClass,pMethod)->sName,&pMethod->sFunc.sName);
		return zBuf;
	}
	return 0;
}
/*
 * A static `self::sf(...)` / `parent::sf(...)` is a FORWARDING call in php: it keeps the
 * caller's late-static-binding class, so `static::` inside the closure (and
 * getClosureCalledClass) answers that class rather than the one the keyword resolved to. An
 * explicit class name does not forward, and `static::` already resolved to the caller's.
 * Recorded beside $__scope, which stays the class the callee was resolved in.
 */
static void VmFccForwardCalled(ph7_vm *pVm,ph7_class_instance *pCloObj,ph7_class *pFccCls,
	ph7_value *pTarget,const SyString *pName)
{
	const char *zKw = (const char *)SyBlobData(&pTarget->sBlob);
	sxu32 nKw = SyBlobLength(&pTarget->sBlob);
	ph7_class_method *pMethod;
	ph7_class *pCalled;
	ph7_value *pAttr;
	SyString sAttr;
	if( !((nKw == 4 && SyMemcmp(zKw,"self",4) == 0) || (nKw == 6 && SyMemcmp(zKw,"parent",6) == 0)) ){
		return;
	}
	pMethod = PH7_ClassExtractMethod(pFccCls,SyStringData(pName),SyStringLength(pName));
	if( !PH7_VmFccMethodIsDirect(&(*pVm),pFccCls,SyStringData(pName),SyStringLength(pName)) ){
		/* A name only __callStatic answers is php's static trampoline, and it forwards
		 * like any static method; the __call route on the caller's `$this` does not. */
		if( PH7_VmStaticFallbackThis(&(*pVm),pFccCls) != 0 ){
			return;
		}
	}else if( (pMethod->iFlags & PH7_CLASS_ATTR_STATIC) == 0 ){
		return;
	}
	pCalled = PH7_VmPeekTopClass(&(*pVm));
	if( pCalled == 0 || pCalled == pFccCls || !PH7_VmInstanceOf(pCalled,pFccCls) ){
		return;
	}
	SyStringInitFromBuf(&sAttr,"__called",8);
	pAttr = PH7_ClassInstanceFetchAttr(pCloObj,&sAttr);
	if( pAttr ){
		PH7_MemObjStringAppend(pAttr,SyStringData(&pCalled->sName),SyStringLength(&pCalled->sName));
	}
}
/*
 * The same check for the ARRAY form, whose two members carry php's own shape messages
 * before anything is resolved: the target must be an object or a class-name string, the
 * method must be a string. php probes them in that order (`[5,5]` names the FIRST member,
 * `['NoSuch',5]` the SECOND — the member shape decides before the class is looked up).
 */
static const char * VmDirectArrayCallableError(ph7_vm *pVm,ph7_value *pTarget,ph7_value *pMethod,
	char *zBuf,int nBuf)
{
	ph7_class *pClass;
	if( (pTarget->iFlags & (MEMOBJ_OBJ|MEMOBJ_STRING)) == 0 ){
		return "First array member is not a valid class name or object";
	}
	if( (pMethod->iFlags & MEMOBJ_STRING) == 0 ){
		return "Second array member is not a valid method";
	}
	pClass = PH7_VmExtractClassFromValue(&(*pVm),pTarget);
	if( (pTarget->iFlags & MEMOBJ_OBJ) && pClass
	 && PH7_ClassExtractMethod(pClass,(const char *)SyBlobData(&pMethod->sBlob),SyBlobLength(&pMethod->sBlob)) == 0
	 && PH7_ClassExtractMethod(pClass,"__call",sizeof("__call")-1) == 0 ){
		/* a dual iterator's inner answers it: the dispatch forwards (PH7_VmSplForwardCallable) */
		ph7_class_instance *pIn = 0;
		ph7_class_method *pInMeth = 0;
		SyString sMeth;
		SyStringInitFromBuf(&sMeth,SyBlobData(&pMethod->sBlob),SyBlobLength(&pMethod->sBlob));
		if( PH7_SplOuterForward(&(*pVm),(ph7_class_instance *)pTarget->x.pOther,&sMeth,&pIn,&pInMeth) ){
			return 0;
		}
	}
	return VmCallableClassMethodError(&(*pVm),pClass,
		(const char *)SyBlobData(&pTarget->sBlob),SyBlobLength(&pTarget->sBlob),
		(const char *)SyBlobData(&pMethod->sBlob),SyBlobLength(&pMethod->sBlob),
		/* An OBJECT target carries its own $this; only a class NAME is the static form. */
		(pTarget->iFlags & MEMOBJ_OBJ) ? FALSE : TRUE,
		zBuf,nBuf);
}
/*
 * php's Closure::__invoke is fabricated per closure FROM the closure's own function
 * (zend_get_closure_invoke_method copies its arg_info), so `$c->__invoke($x)` binds
 * a by-reference parameter exactly as `$c($x)` does. PHL's __invoke is one native
 * method with no signature, whose by-ref mask is empty: every argument went by value,
 * an undefined variable warned, and the callee's write never reached the caller.
 *
 * When pFn is that native method and pThis a Closure, answer the function the closure
 * runs -- its $__fn, a method of the bound class for one made from a method -- or, for
 * a C builtin, 0 with the builtin in *ppHost. Anything else answers pFn unchanged.
 */
static ph7_vm_func * VmClosureInvokeShape(ph7_vm *pVm,ph7_vm_func *pFn,ph7_class_instance *pThis,
	ph7_user_func **ppHost)
{
	int nHop;
	for( nHop = 0 ; nHop < 8 ; ++nHop ){
		ph7_value *pName,*pBound;
		SyString sAttr;
		SyHashEntry *pEntry;
		if( pFn == 0 || (pFn->iFlags & VM_FUNC_NATIVE) == 0 || pFn->pNative == 0
		 || pFn->pNative->xFunc != vm_builtin_Closure_invoke
		 || pThis == 0 || pThis->pClass != pVm->pClosureClass ){
			return pFn;
		}
		SyStringInitFromBuf(&sAttr,"__fn",4);
		pName = PH7_ClassInstanceFetchAttr(pThis,&sAttr);
		if( pName == 0 || (pName->iFlags & MEMOBJ_STRING) == 0 ){
			return pFn;
		}
		if( pThis->iFlags & VM_INSTANCE_FCC_METHOD ){
			ph7_class *pClass = 0;
			ph7_class_method *pMeth;
			SyStringInitFromBuf(&sAttr,"__this",6);
			pBound = PH7_ClassInstanceFetchAttr(pThis,&sAttr);
			if( pBound && (pBound->iFlags & MEMOBJ_OBJ) && pBound->x.pOther ){
				pClass = ((ph7_class_instance *)pBound->x.pOther)->pClass;
			}else{
				SyStringInitFromBuf(&sAttr,"__scope",7);
				pBound = PH7_ClassInstanceFetchAttr(pThis,&sAttr);
				pClass = pBound ? PH7_VmExtractClassFromValue(&(*pVm),pBound) : 0;
				pBound = 0;
			}
			pMeth = pClass ? PH7_ClassExtractMethod(pClass,(const char *)SyBlobData(&pName->sBlob),
				SyBlobLength(&pName->sBlob)) : 0;
			if( pMeth == 0 ){
				return pFn;
			}
			/* `$c->__invoke(...)` is a method closure whose method is __invoke again. */
			pFn = &pMeth->sFunc;
			pThis = pBound ? (ph7_class_instance *)pBound->x.pOther : 0;
			continue;
		}
		pEntry = PH7_VmGetUserFunction(&(*pVm),(const void *)SyBlobData(&pName->sBlob),
			SyBlobLength(&pName->sBlob),1);
		if( pEntry ){
			return (ph7_vm_func *)pEntry->pUserData;
		}
		pEntry = PH7_VmGetHostFunction(&(*pVm),(const void *)SyBlobData(&pName->sBlob),
			SyBlobLength(&pName->sBlob),1);
		*ppHost = pEntry ? (ph7_user_func *)pEntry->pUserData : 0;
		return 0;
	}
	return pFn;
}
/*
 * The by-reference SHAPE of the callee an INDIRECT dispatch is about to reach — an
 * array callable VALUE (`$cb = [$o,'m']; $cb($a['k']);`) and an __invoke object.
 * Both go through a shared helper that hides the target from OP_CALL, so the two
 * sites used to materialize EVERY deferred plain-var argument by reference and every
 * deferred element/property by value: a genuine by-ref out-param into an element was
 * unsupported (`$cb($a['new'])` warned `Undefined array key` and handed the callee a
 * NULL where php creates the element and writes it), and a by-VALUE parameter
 * swallowed php's `Undefined variable` and CREATED the caller's variable.
 *
 * The target is knowable here: the pair resolves to a class and a method, an object to
 * its __invoke. Answers 0 when nothing resolves — a name routed through
 * __call/__callStatic (php packs those into an ARRAY, so they are by-value anyway) or
 * a pair the screen above is about to refuse.
 */
static ph7_vm_func * VmIndirectCalleeFunc(ph7_vm *pVm,ph7_value *pCallable,ph7_user_func **ppHost)
{
	ph7_class_method *pMeth = 0;
	ph7_class_instance *pRecv = 0;
	if( pCallable->iFlags & MEMOBJ_HASHMAP ){
		ph7_hashmap *pMap = (ph7_hashmap *)pCallable->x.pOther;
		ph7_value *pTarget = 0,*pName = 0;
		ph7_class *pClass;
		if( pMap == 0 || pMap->nEntry != 2
		 || !PH7_VmArrayCallableParts(&(*pVm),pMap,&pTarget,&pName)
		 || (pName->iFlags & MEMOBJ_STRING) == 0 ){
			return 0;
		}
		pClass = PH7_VmExtractClassFromValue(&(*pVm),pTarget);
		if( pClass == 0 ){
			return 0;
		}
		pMeth = PH7_ClassExtractMethod(pClass,(const char *)SyBlobData(&pName->sBlob),
			SyBlobLength(&pName->sBlob));
		if( pTarget->iFlags & MEMOBJ_OBJ ){
			pRecv = (ph7_class_instance *)pTarget->x.pOther;
		}
	}else if( pCallable->iFlags & MEMOBJ_OBJ ){
		ph7_class_instance *pThis = (ph7_class_instance *)pCallable->x.pOther;
		if( pThis == 0 ){
			return 0;
		}
		pMeth = PH7_ClassExtractMethod(pThis->pClass,"__invoke",sizeof("__invoke")-1);
		pRecv = pThis;
	}
	return pMeth ? VmClosureInvokeShape(&(*pVm),&pMeth->sFunc,pRecv,ppHost) : 0;
}
/*
 * Materialize an indirect dispatch's deferred arguments against that callee — the same
 * split OP_CALL makes for a direct one: a native method's by-ref positions come from its
 * signature mask, a PHP one's from its compiled formals, and an unresolved callee binds
 * everything by value (php's answer for the magic route it is about to take).
 */
static sxi32 VmResolveIndirectArgs(ph7_vm *pVm,ph7_value *pCallable,ph7_value *pArg,ph7_value *pTos,
	VmCallArgMap *pCallMap)
{
	ph7_user_func *pHost = 0;
	ph7_vm_func *pFn = VmIndirectCalleeFunc(&(*pVm),pCallable,&pHost);
	if( pFn == 0 ){
		return PH7_VmResolveDeferredArgs(&(*pVm),pArg,pTos,0,0,
			pHost ? VmHostSlotByRefMask(pHost,pCallMap,(sxu32)(pTos - pArg)) : 0,0,0,pCallMap);
	}
	if( pFn->iFlags & VM_FUNC_NATIVE ){
		return PH7_VmResolveDeferredArgs(&(*pVm),pArg,pTos,0,0,
			pFn->pNative ? VmHostSlotByRefMask(pFn->pNative,pCallMap,(sxu32)(pTos - pArg)) : 0,0,0,pCallMap);
	}
	return PH7_VmResolveDeferredArgs(&(*pVm),pArg,pTos,
		(ph7_vm_func_arg *)SySetBasePtr(&pFn->aArgs),SySetUsed(&pFn->aArgs),0,0,0,pCallMap);
}
/*
 * The METHOD a callable value will run, for OP_NAMED_SEND to screen a name against: an
 * array pair, a `"Class::method"` string, an __invoke object, and a Closure bound to a
 * method -- the shapes whose callee OP_CALL finds through a class rather than by a name
 * the function tables answer. Nothing here changes a thing: OP_CALL_INIT has already
 * refused (and autoloaded for) every one of them php refuses before its arguments.
 *
 * Answers 0 whenever the call will not land on that method as found -- a name only
 * __call/__callStatic answers (php packs those into an array), one the calling scope
 * cannot reach (OP_CALL's own refusal, or the catch-all again), an abstract one, a
 * `parent::m` spelled inside a pair -- and for a Closure whose `$__fn` is a FUNCTION,
 * which the plain-closure screen reads instead.
 */
static ph7_vm_func * VmNamedSendMethod(ph7_vm *pVm,ph7_value *pCallee)
{
	ph7_class *pClass = 0;
	ph7_class_method *pMeth;
	const char *zMeth = 0;
	sxu32 nMeth = 0;
	int bScreened = 0;
	if( pCallee->iFlags & MEMOBJ_HASHMAP ){
		ph7_hashmap *pMap = (ph7_hashmap *)pCallee->x.pOther;
		ph7_value *pTarget = 0,*pName = 0;
		if( pMap == 0 || pMap->nEntry != 2
		 || !PH7_VmArrayCallableParts(&(*pVm),pMap,&pTarget,&pName)
		 || (pName->iFlags & MEMOBJ_STRING) == 0 ){
			return 0;
		}
		pClass = PH7_VmExtractClassFromValue(&(*pVm),pTarget);
		zMeth = (const char *)SyBlobData(&pName->sBlob);
		nMeth = SyBlobLength(&pName->sBlob);
	}else if( pCallee->iFlags & MEMOBJ_STRING ){
		const char *zCls = 0;
		sxu32 nCls = 0;
		SyString sName;
		if( pCallee->iFlags & (MEMOBJ_AUX_MEMBERCALL|MEMOBJ_AUX_ENGINEFN) ){
			return 0; /* the engine's own key, which the function tables answer */
		}
		SyStringInitFromBuf(&sName,SyBlobData(&pCallee->sBlob),SyBlobLength(&pCallee->sBlob));
		if( sName.nByte > 0 && sName.zString[0] == '\\' ){
			sName.zString++;
			sName.nByte--;
		}
		if( !PH7_VmCallableStringParts(sName.zString,sName.nByte,&zCls,&nCls,&zMeth,&nMeth) ){
			return 0;
		}
		pClass = PH7_VmExtractClass(&(*pVm),zCls,nCls,FALSE,0);
	}else if( VmValueIsClosure(pVm,pCallee) ){
		/* VmClosureUnwrap's own split, read without the latches it arms for a dispatch: a
		 * bound or static Closure calls a METHOD when it was built from one or its class
		 * answers `$__fn`, and a method Closure's `$__scope` names the class its callee was
		 * resolved in (`parent::m(...)`). Its visibility was decided where it was built. */
		ph7_class_instance *pClo = (ph7_class_instance *)pCallee->x.pOther;
		ph7_value *pFn,*pBound,*pScope;
		ph7_class *pScopeCls = 0;
		SyString sAttr;
		if( (pClo->iFlags & VM_INSTANCE_FCC_BOUND) == 0 ){
			return 0;
		}
		SyStringInitFromBuf(&sAttr,"__fn",4);
		pFn = PH7_ClassInstanceFetchAttr(pClo,&sAttr);
		SyStringInitFromBuf(&sAttr,"__this",6);
		pBound = PH7_ClassInstanceFetchAttr(pClo,&sAttr);
		SyStringInitFromBuf(&sAttr,"__scope",7);
		pScope = PH7_ClassInstanceFetchAttr(pClo,&sAttr);
		if( pFn == 0 || (pFn->iFlags & MEMOBJ_STRING) == 0 || SyBlobLength(&pFn->sBlob) == 0 ){
			return 0;
		}
		zMeth = (const char *)SyBlobData(&pFn->sBlob);
		nMeth = SyBlobLength(&pFn->sBlob);
		if( pScope && (pScope->iFlags & MEMOBJ_STRING) && SyBlobLength(&pScope->sBlob) > 0 ){
			pScopeCls = PH7_VmExtractClass(&(*pVm),(const char *)SyBlobData(&pScope->sBlob),
				SyBlobLength(&pScope->sBlob),FALSE,0);
		}
		if( pBound && (pBound->iFlags & MEMOBJ_OBJ) ){
			pClass = ((ph7_class_instance *)pBound->x.pOther)->pClass;
			if( (pClo->iFlags & VM_INSTANCE_FCC_METHOD) && pScopeCls && pScopeCls != pClass
			 && PH7_VmInstanceOf(pClass,pScopeCls) && PH7_ClassExtractMethod(pScopeCls,zMeth,nMeth) ){
				pClass = pScopeCls;
			}
		}else{
			pClass = pScopeCls;
		}
		if( pClass && (pClo->iFlags & VM_INSTANCE_FCC_METHOD) == 0
		 && PH7_ClassExtractMethod(pClass,zMeth,nMeth) == 0 ){
			return 0; /* a bound plain closure: `$__fn` is a function */
		}
		bScreened = 1;
	}else if( pCallee->iFlags & MEMOBJ_OBJ ){
		/* `$o(...)` dispatches __invoke from any scope, whatever its visibility. */
		ph7_class_instance *pObj = (ph7_class_instance *)pCallee->x.pOther;
		pMeth = pObj ? PH7_ClassExtractMethod(pObj->pClass,"__invoke",sizeof("__invoke")-1) : 0;
		return pMeth ? &pMeth->sFunc : 0;
	}
	if( pClass == 0 || nMeth < 1 ){
		return 0;
	}
	pMeth = PH7_ClassExtractMethod(pClass,zMeth,nMeth);
	if( pMeth == 0 || (pMeth->iFlags & PH7_CLASS_ATTR_ABSTRACT)
	 || (!bScreened && !PH7_VmFccMethodIsDirect(&(*pVm),pClass,zMeth,nMeth)) ){
		return 0;
	}
	return &pMeth->sFunc;
}
/*
 * Why a VALUE cannot be made into a first-class callable. php answers `($v)(...)` with
 * exactly what it answers `($v)()` — the taxonomy is the DIRECT dispatch's, word for word —
 * so this walks the same three shapes the OP_CALL sites do and reuses their builders. PHL
 * left a non-callable value STANDING instead: `$x = 5; $f = ($x)(...);` evaluated to int(5),
 * an array to the array, a misspelled function name to its own string — a value that is not
 * a Closure where php throws, silently, on every shape.
 *
 * Returns 0 when the value IS callable (unreachable through the FCC caller, which asks only
 * after the wrap declined, but it keeps the helper honest for a direct reader).
 */
static const char * VmFccValueError(ph7_vm *pVm,ph7_value *pValue,char *zBuf,int nBuf)
{
	if( pValue->iFlags & MEMOBJ_HASHMAP ){
		ph7_hashmap *pMap = (ph7_hashmap *)pValue->x.pOther;
		ph7_value *pTarget = 0,*pMeth = 0;
		const char *zWhy;
		if( pMap == 0 || pMap->nEntry != 2 ){
			return "Array callback must have exactly two elements";
		}
		if( !PH7_VmArrayCallableParts(&(*pVm),pMap,&pTarget,&pMeth) ){
			return "Array callback has to contain indices 0 and 1";
		}
		zWhy = VmDirectArrayCallableError(&(*pVm),pTarget,pMeth,zBuf,nBuf);
		if( zWhy ){
			return zWhy;
		}
		/* That check deliberately leaves VISIBILITY to OP_CALL's own screen, which raises it
		 * when the pair is finally called — and a first-class callable never gets there: php
		 * refuses `[$o,'priv'](...)` at the creation, with the direct dispatch's wording.
		 * Reached only for a pair PH7_VmIsCallable already declined, so a class routing the
		 * name through __call (which makes it callable) cannot arrive here. */
		if( (pMeth->iFlags & MEMOBJ_STRING) && SyBlobLength(&pMeth->sBlob) > 0 ){
			ph7_class *pCbCls = PH7_VmExtractClassFromValue(&(*pVm),pTarget);
			const char *zM = (const char *)SyBlobData(&pMeth->sBlob);
			sxu32 nM = SyBlobLength(&pMeth->sBlob);
			ph7_class_method *pCbMeth = pCbCls ? PH7_ClassExtractMethod(pCbCls,zM,nM) : 0;
			if( pCbMeth && pCbMeth->iProtection != PH7_CLASS_PROT_PUBLIC
			 && !PH7_VmFccMethodIsDirect(&(*pVm),pCbCls,zM,nM) ){
				return VmMethodVisibilityMsg(&(*pVm),
					PH7_VmMethodScopeName(&(*pVm),pCbCls,pCbMeth),
					zM,nM,pCbMeth->iProtection,zBuf,nBuf);
			}
		}
		return 0;
	}
	if( pValue->iFlags & MEMOBJ_OBJ ){
		ph7_class_instance *pObj = (ph7_class_instance *)pValue->x.pOther;
		if( pObj == 0 ){
			return "Value of type object is not callable";
		}
		if( PH7_ClassExtractMethod(pObj->pClass,"__invoke",sizeof("__invoke")-1) ){
			return 0;
		}
		SyBufferFormat(zBuf,nBuf,"Object of type %z is not callable",&pObj->pClass->sDisp);
		return zBuf;
	}
	if( pValue->iFlags & MEMOBJ_STRING ){
		const char *zCls = 0,*zMeth = 0;
		sxu32 nCls = 0,nMeth = 0;
		SyString sName;
		SyStringInitFromBuf(&sName,SyBlobData(&pValue->sBlob),SyBlobLength(&pValue->sBlob));
		/* A leading backslash only anchors the name to the global namespace. */
		if( sName.nByte > 0 && sName.zString[0] == '\\' ){
			sName.zString++;
			sName.nByte--;
		}
		if( PH7_VmCallableStringParts(sName.zString,sName.nByte,&zCls,&nCls,&zMeth,&nMeth) ){
			/* "Class::method" carries the class/method taxonomy, not the function one. */
			return VmCallableClassMethodError(&(*pVm),
				PH7_VmExtractClass(&(*pVm),zCls,nCls,FALSE,0),
				zCls,nCls,zMeth,nMeth,TRUE,zBuf,nBuf);
		}
		SyBufferFormat(zBuf,nBuf,"Call to undefined function %z()",&sName);
		return zBuf;
	}
	SyBufferFormat(zBuf,nBuf,"Value of type %s is not callable",VmArithTypeName(pValue));
	return zBuf;
}
/*
 * Split a `"Class::method"` callable string. php scans for the LAST "::" (zend_memrchr),
 * so `"C::s::x"` names the class `C::s` — not `C` — and reports it not found. Returns TRUE
 * and the two halves (either may be empty: `"C::"` and `"::s"` are shapes php accepts here
 * and rejects further down), FALSE when the string carries no "::" at all.
 */
PH7_PRIVATE int PH7_VmCallableStringParts(const char *zName,sxu32 nName,
	const char **pzCls,sxu32 *pnCls,const char **pzMeth,sxu32 *pnMeth)
{
	sxu32 i;
	for( i = nName ; i >= 2 ; --i ){
		if( zName[i-2] == ':' && zName[i-1] == ':' ){
			*pzCls = zName;
			*pnCls = i - 2;
			*pzMeth = &zName[i];
			*pnMeth = nName - i;
			return TRUE;
		}
	}
	return FALSE;
}
/*
 * php 8.4's FRAMELESS functions, and the arities their stubs list (a bit per argument
 * count, read back from the oracle's own opcode dump): a direct call of one of these at a
 * listed arity pushes no frame of its own. Asked by the call dispatch and by the compiler,
 * which needs the same answer for the argument list of an unqualified namespaced call.
 */
PH7_PRIVATE int PH7_VmFramelessArity(const SyString *pName,int nArgs)
{
	static const struct { const char *zName; int nLen; int mArity; } aFrameless[] = {
		{ "implode",         sizeof("implode")-1,         0x6 },
		{ "in_array",        sizeof("in_array")-1,        0xC },
		{ "str_replace",     sizeof("str_replace")-1,     0x8 },
		{ "strtr",           sizeof("strtr")-1,           0xC },
		{ "trim",            sizeof("trim")-1,            0x6 },
		{ "substr",          sizeof("substr")-1,          0xC },
		{ "strpos",          sizeof("strpos")-1,          0xC },
		{ "strstr",          sizeof("strstr")-1,          0xC },
		{ "str_contains",    sizeof("str_contains")-1,    0x4 },
		{ "str_starts_with", sizeof("str_starts_with")-1, 0x4 },
		{ "dirname",         sizeof("dirname")-1,         0x6 },
		{ "preg_match",      sizeof("preg_match")-1,      0x4 },
		{ "preg_replace",    sizeof("preg_replace")-1,    0x8 },
		{ "min",             sizeof("min")-1,             0x4 },
		{ "max",             sizeof("max")-1,             0x4 },
		{ "dechex",          sizeof("dechex")-1,          0x2 },
		{ "is_numeric",      sizeof("is_numeric")-1,      0x2 },
		{ "class_exists",    sizeof("class_exists")-1,    0x6 },
		{ "property_exists", sizeof("property_exists")-1, 0x4 },
	};
	sxu32 iF;
	if( nArgs < 1 || nArgs > 3 ){
		return 0;
	}
	for( iF = 0 ; iF < SX_ARRAYSIZE(aFrameless) ; ++iF ){
		if( (int)pName->nByte == aFrameless[iF].nLen
		 && (aFrameless[iF].mArity & (1 << nArgs)) != 0
		 && SyStrnicmp(pName->zString,aFrameless[iF].zName,(sxu32)aFrameless[iF].nLen) == 0 ){
			return 1;
		}
	}
	return 0;
}
/*
 * php 8.4's compiler rewrites `sprintf()` into string concatenation when it can read the
 * format: a string LITERAL under 256 bytes whose every `%` is `%s`, `%d` or `%%`, with
 * exactly one argument per placeholder. That call is no call at all -- a __toString it
 * reaches, or a conversion warning it raises, has the caller's frame under it and no
 * `sprintf` one. The format's literal-ness is the compiler's to say (nConstStrMask).
 */
static int VmSprintfFolds(const VmInstr *pInstr,const ph7_value *pArg,int nCallArgs)
{
	const VmCallArgMap *pMap = (const VmCallArgMap *)pInstr->p3;
	const char *zIn,*zEnd;
	int nHole = 0;
	if( pMap == 0 || !pMap->bArgShapes || (pMap->nConstStrMask & 1) == 0
	 || (pArg[0].iFlags & MEMOBJ_STRING) == 0 || SyBlobLength(&pArg[0].sBlob) >= 256 ){
		return 0;
	}
	zIn = (const char *)SyBlobData(&pArg[0].sBlob);
	zEnd = &zIn[SyBlobLength(&pArg[0].sBlob)];
	for( ; zIn < zEnd ; zIn++ ){
		if( zIn[0] != '%' ){
			continue;
		}
		if( ++zIn >= zEnd ){
			return 0;
		}
		if( zIn[0] == 's' || zIn[0] == 'd' ){
			nHole++;
		}else if( zIn[0] != '%' ){
			return 0;
		}
	}
	return nHole == nCallArgs - 1;
}
/*
 * A parameter DEFAULT is a mini-program run in the callee's frame before the body
 * starts, and `self::K` inside one means the class that DECLARED the method -- for
 * a method composed from a trait, the class that composed it. That answer is not
 * reachable by the ordinary route here: the call's self stack is not pushed until
 * the body begins, so the trait rule has nothing to walk from and `self` was left
 * unresolved -- read as a class of that name, and thrown as `Class "self" not
 * found` for a default php evaluates without a word.
 *
 * Mark the declaring class explicitly for the duration, the way a member
 * initializer's evaluation does (PH7_VmPeekDeclaringClass reads the frame-keyed
 * pair). A non-trait method resolves to the class it already did, so nothing else
 * moves. The pair is saved and restored around each default because one default
 * may CALL something that evaluates defaults of its own.
 */
typedef struct VmDefaultScope VmDefaultScope;
struct VmDefaultScope {
	ph7_class *pClass; void *pFrame;
	/* A default runs while the arguments bind, and a call it makes (`= new P`)
	 * publishes -- then clears -- its own binding: the one a later argument's
	 * trace reads is put back (see VmBindingFrameArgs) */
	ph7_value *pBindArgs; ph7_value **apBindArgv; const SyString *aBindName;
	ph7_hashmap *pBindVariadic; sxu32 nBindArgs, nBindAt; void *pBindFrame;
};
static void VmDefaultScopeEnter(ph7_vm *pVm,VmFrame *pFrame,ph7_vm_func *pVmFunc,
	ph7_class *pSelf,VmDefaultScope *pSave)
{
	pSave->pClass = pVm->pConstEvalClass;
	pSave->pFrame = pVm->pConstEvalFrame;
	pSave->pBindArgs = pVm->pBindArgs;
	pSave->apBindArgv = pVm->apBindArgv;
	pSave->aBindName = pVm->aBindName;
	pSave->pBindVariadic = pVm->pBindVariadic;
	pSave->nBindArgs = pVm->nBindArgs;
	pSave->nBindAt = pVm->nBindAt;
	pSave->pBindFrame = pVm->pBindFrame;
	if( pVmFunc && (pVmFunc->iFlags & VM_FUNC_CLASS_METHOD) && pVmFunc->pUserData ){
		pVm->pConstEvalClass = PH7_VmMemberOwnerClass((ph7_class *)pVmFunc->pUserData,
			pSelf ? pSelf : (ph7_class *)pVmFunc->pUserData);
		pVm->pConstEvalFrame = (void *)pFrame;
	}
}
static void VmDefaultScopeLeave(ph7_vm *pVm,VmDefaultScope *pSave)
{
	pVm->pConstEvalClass = pSave->pClass;
	pVm->pConstEvalFrame = pSave->pFrame;
	pVm->pBindArgs = pSave->pBindArgs;
	pVm->apBindArgv = pSave->apBindArgv;
	pVm->aBindName = pSave->aBindName;
	pVm->pBindVariadic = pSave->pBindVariadic;
	pVm->nBindArgs = pSave->nBindArgs;
	pVm->nBindAt = pSave->nBindAt;
	pVm->pBindFrame = pSave->pBindFrame;
}
static sxi32 VmByteCodeExecBody(
	ph7_vm *pVm,         /* Target VM */
	VmInstr *aInstr,     /* PH7 bytecode program */
	ph7_value *pStack,   /* Operand stack */
	int nTos,            /* Top entry in the operand stack (usually -1) */
	ph7_value *pResult,  /* Store program return value here. NULL otherwise */
	sxu32 *pLastRef,     /* Last referenced ph7_value index */
	int is_callback,     /* TRUE if we are executing a callback */
	sxi32 nPc,           /* Starting program counter (0 for normal, >0 for resume) */
	ph7_vm_func *pEnforceRetFunc, /* NULL except when this invocation is a user-fn body; when set, the terminating OP_DONE validates the return value against pEnforceRetFunc's declared type. */
	int bReturnPropagates, /* TRUE only for a catch/finally mini-program: an explicit-return OP_DONE (iP2=1) defers its value onto the enclosing body frame's sRet slot for that body to return. */
	VmParkedSegment *pAdoptSegment, /* NULL except on a deep-fiber RESUME (VmResumeCtx): the parked record segment this body invocation re-enters inside (BYTECODE stage 4). */
	ph7_value **ppBaseOwner, /* Base (pCallTop==0) operand-stack owner slot the native entry frees; OP_SPREAD growth of the base stack writes the new pointer here (see VmGrowOperandStack). */
	sxu32 *pnBaseCap, /* Base stack capacity (persisted across coroutine suspend/resume); read for the initial capacity and updated on base-stack growth. */
	sxu32 nStackOrig /* Base stack's ORIGINAL (ungrown) allocation size — the fixed headroom reference for OP_SPREAD growth (see nStackOrig in VmExecState). */
	)
{
	VmInstr *pInstr;
	ph7_value *pTos;
	/* The activation's operand-stack WATERMARK: the deepest pTos has been at any
	 * instruction boundary. A local for the same reason pTos and pc are -- it is
	 * touched once per instruction -- and synced into sState at the same boundaries.
	 * Its whole purpose is the teardown sweep: nothing above it was ever written, so
	 * VmOperandStackRecycle walks to it instead of walking the whole buffer. */
	ph7_value *pHigh;
	SySet aArg;
	ph7_vm_func *pRefNoticeFunc; /* OP_DONE: the by-ref function owed php's notice */
	ph7_vm_func *pDoneFunc;      /* OP_DONE: the function returning, kept past its type check */
	sxu32 nRetSlot;              /* OP_DONE: the variable a by-ref return names, across its finally */
	VmCallFrame *pCallTop = 0; /* Top of this invocation's in-loop call-record
	                            * stack (BYTECODE stage 2); NULL = executing the
	                            * bottom activation. */
	VmExecState sState; /* This activation's boundary state:
	                     * everything a suspended/nested activation must restore.
	                     * pc/pTos stay in locals for the hot loop and are synced
	                     * into sState only around the call epilogue (stage 2 turns
	                     * that boundary into an explicit record push/pop). */
	sxi32 pc;
	sxi32 rc;
	int bCallInitStamp = 0; /* PH7_OP_CALL_INIT: may this site's verdict be remembered? */
	if( pVm->pExecLink && pVm->pExecLink->pState == 0 ){
		/* (VmByteCodeExec linked this invocation just now) */
		pVm->pExecLink->pState = &sState;
		pVm->pExecLink->ppCallTop = &pCallTop;
	}
	sState.aInstr = aInstr;
	sState.pStack = pStack;
	sState.pHeldFrom = 0;
	sState.nStackCap = pnBaseCap ? *pnBaseCap : 0; /* CURRENT capacity (grown on a coroutine resume) */
	sState.nStackOrig = nStackOrig;                /* ORIGINAL capacity — fixed headroom reference */
	sState.pResult = pResult;
	sState.pLastRef = pLastRef;
	sState.pEnforceRetFunc = pEnforceRetFunc;
	sState.is_callback = (sxu8)(is_callback ? 1 : 0);
	sState.bReturnPropagates = (sxu8)(bReturnPropagates ? 1 : 0);
	/* Argument container */
	SySetInit(&aArg,&pVm->sAllocator,sizeof(ph7_value *));
	if( nTos < 0 ){
		pTos = &pStack[-1];
	}else{
		pTos = &pStack[nTos];
	}
	sState.pTos = pTos;
	pHigh = pTos;
	sState.pHigh = pHigh;
	sState.pc = nPc;
	/* Finally-drain base. For a resumed generator/fiber TOP-LEVEL body, its own
	 * exception handlers were just re-published above the caller depth
	 * (VmRestoreCtxState), so the live SySetUsed over-counts; take the
	 * caller-depth base recorded on the ctx instead.
	 *
	 * The discriminator is the OPERAND STACK, not the frame: the body exec runs on
	 * the ctx's own pStack, whereas every nested frame-less mini-program run within
	 * it — a default-argument / constructor trampoline, or a catch/finally body via
	 * VmLocalExec — runs on a FRESH operand stack while SHARING pVm->pFrame (those
	 * mini-programs do not push a VM frame). A pFrame-only guard therefore misfires
	 * for such a mini-program and hands it the generator's low caller-base; its
	 * terminal OP_DONE then drains VmDrainFinally down to that base, tearing down a
	 * live try that the surrounding finally had just opened (e.g. `finally { try {
	 * throw new E(); } catch (E) {} }` in a generator: the `new E()` trampoline's
	 * OP_DONE popped the inner try before its OP_THROW ran, so the throw escaped
	 * uncaught). Requiring pStack == pCtx->pStack pins the override to the resumed
	 * body itself; nested mini-programs fall through to the correct live depth. */
	if( pVm->pActiveCtx && pVm->pActiveCtx->pFrame == pVm->pFrame
	 && pStack == pVm->pActiveCtx->pStack ){
		sState.nExceptionBase = pVm->pActiveCtx->nExceptionBase;
		sState.nFinallyActBase = pVm->pActiveCtx->nFinallyBase;
	}else{
		sState.nExceptionBase = SySetUsed(&pVm->aException);
		sState.nFinallyActBase = SySetUsed(&pVm->aFinallyAction);
	}
	sState.pEntryFrame = pVm->pFrame;
	pc = nPc;
	/* BYTECODE stage 4: a resumed fiber whose suspend was deep in a nested call
	 * adopts its parked record segment here. VmResumeCtx hands the segment in
	 * explicitly (pAdoptSegment) — set only for the body invocation, never for a
	 * nested mini-program/callback run inside the resumed body — after it rebased
	 * the segment's exception floors and pushed the resume value into the innermost
	 * stack. Locals switch to the innermost activation so the dispatch loop
	 * continues inside the callee; the record chain is restored so its completion
	 * unwinds back through the body. */
	if( pAdoptSegment ){
		VmParkedSegment *pSeg = pAdoptSegment;
		pCallTop = pSeg->pCallTop;
		sState = pSeg->sState;
		/* (parked inside the builtin that suspended; that call is over for this side) */
		sState.pHeldFrom = 0;
		aInstr = sState.aInstr;
		pStack = sState.pStack;
		/* pc is already nPc (== pCtx->pc, the innermost's post-suspend pc) from the
		 * init above; only the stack/top move to the innermost activation. */
		pTos = &pStack[nTos];   /* nTos == pCtx->nTos — innermost, resume value pushed */
		/* The parked state carries the innermost activation's watermark; the resume
		 * value was pushed above it, so take whichever is higher. */
		pHigh = ( sState.pHigh > pTos ) ? sState.pHigh : pTos;
		SyMemBackendFree(&pVm->sAllocator,pSeg); /* holder only; its contents are now live */
	}
/*
 * Route an enforcement helper's (or yield-from delegate's) return code from inside
 * the main switch: proceed on SXRET_OK, abort on PH7_ABORT, and on PH7_EXCEPTION
 * resume at the landing pad of the body that actually caught the exception in place
 * (VmRecordedResume) or, when it was caught by an outer exec, unwind out of the VM
 * loop. Replaces the old "jump to pVm->pFrame's nearest iExceptionJump" which ran
 * the statement after the try even when the catch was at an enclosing frame (ROOT B,
 * face b — `yield from` over a throwing sub-generator).
 */
/* Dispatch-routing macros: bodies live in vm_dispatch.h, written against the
 * VM_EXIT_* primitives. Here they bind to the loop's own control flow. */
#define VM_EXIT_BREAK break
#define VM_EXIT_ABORT goto Abort
#define VM_EXIT_EXCEPTION goto Exception
#include "vm_dispatch.h"
	/* Generator::throw() inject-at-yield: when this invocation is a resumed generator/fiber
	 * body carrying a pending injected exception, raise it HERE — once, before the dispatch
	 * loop (pc is already at the resume point) — so the existing OP_THROW route
	 * (VmThrowException + VmRecordedResume) lands it at the generator's own try/catch landing
	 * pad WITHOUT reconstructing the suspended exception frame on pVm->pFrame. Because
	 * pVm->pFrame stays the body, the return/finally/sRet subsystem is untouched (this is why
	 * the reverted frame-reconstruction approach's regression cannot recur). Behaviorally
	 * identical to a `throw` executed at the yield point: if the generator's own try catches
	 * it we resume after the try; otherwise it propagates to the throw() caller (ROOT B lands
	 * the caller's handler) and the ctx closes. pInjected is one-shot and only meaningful at
	 * the resume pc, so this is checked once at entry — NOT per-instruction — keeping the hot
	 * dispatch loop untouched for all normal code. The pFrame gate keeps a nested call / catch
	 * mini-program sharing the ctx (a separate VmByteCodeExec entry) from re-firing.
	 *
	 * Exception: when this body is suspended mid `yield from` over an inner Generator
	 * (iDelegateState==3), a Generator::throw() on the OUTER generator must be forwarded
	 * INTO the delegate (PHP yield-from transparency), not raised here. Leave pInjected
	 * set and skip; the resume pc is that OP_YIELD_FROM, which consumes and forwards it. */
	/* pAdoptSegment says the same thing for a DEEP suspend: this invocation IS the
	 * resume, but the adopt above moved sState to the innermost parked activation,
	 * so its entry frame is that callee's and no longer the body's. Fiber::throw()
	 * on a fiber suspended inside a nested call has to raise THERE -- at the
	 * `Fiber::suspend()` the callee is parked on -- which is where pVm->pFrame and
	 * the adopted aInstr already point. */
	if( pVm->pActiveCtx && pVm->pActiveCtx->pInjected
	 && (pAdoptSegment != 0 || pVm->pActiveCtx->pFrame == sState.pEntryFrame)
	 && pVm->pActiveCtx->iDelegateState != 3 ){
		ph7_class_instance *pInj = pVm->pActiveCtx->pInjected;
		VmFrame *pThrowFrame;
		sxi32 iResumePc;
		pVm->pActiveCtx->pInjected = 0; /* one-shot consume */
		/* Raising the injection at the yield-from point abandons any array/Iterator
		 * delegation in progress (state 1/2 — state 3 was forwarded, not raised here).
		 * Tear the delegate down so that if the generator's own try catches this and
		 * runs on to a LATER `yield from`, that opcode classifies its operand fresh
		 * instead of resuming this now-stale delegate cursor. */
		if( pVm->pActiveCtx->iDelegateState != 0 ){
			PH7_MemObjRelease(&pVm->pActiveCtx->sDelegate);
			pVm->pActiveCtx->pDelegateNode = 0;
			pVm->pActiveCtx->iDelegateState = 0;
		}
		pThrowFrame = VmSkipExceptionFrames(pVm->pFrame);
		pThrowFrame->iFlags |= VM_FRAME_THROW;
		rc = VmThrowException(&(*pVm),pInj);
		if( rc == SXERR_ABORT ){
			goto Abort;
		}
		if( VmInlineOwnedBy(pVm,aInstr,sState.pEntryFrame) ){
			/* ROOT C: the inject was caught by an inline try in THIS generator. Drain the
			 * abandoned mid-expression operands and land at the catch/finally body. This is
			 * the pre-loop path (the first fetch uses pc directly), so no -1 adjustment. */
			while( (sxi32)(pTos - pStack) > pVm->iInlineDrain ){
				PH7_MemObjRelease(pTos);
				pTos--;
			}
			if( SySetUsed(&pVm->aNewObjId) > 0 ){
				PH7_VmNewObjIdUnwind(pVm,pStack,pVm->iInlineDrain);
			}
			pc = (sxi32)pVm->iInlinePc;
			pVm->pInlineInstr = 0;
			pVm->pInlineFrame = 0;
		}else if( VmRecordedResume(pVm,&iResumePc,sState.pEntryFrame,aInstr) ){
			/* Caught by THIS generator's own try. (VmRecordedResume returns FALSE unless a
			 * catch recorded a resume target for this exec, so rc need not be pre-checked;
			 * unlike OP_THROW there is no lexical-try fallthrough here — the else just
			 * propagates.) Drain the abandoned mid-expression operand slots back to the
			 * catching try's base, then land at its pad (iResumePc is landing-1 for the
			 * dispatcher's trailing pc++; the loop below fetches at pc with no leading pc++,
			 * so add 1 to land on the pad itself). */
			while( (sxi32)(pTos - pStack) > pVm->iResumeDrainDepth ){
				PH7_MemObjRelease(pTos);
				pTos--;
			}
			if( SySetUsed(&pVm->aNewObjId) > 0 ){
				PH7_VmNewObjIdUnwind(pVm,pStack,pVm->iResumeDrainDepth);
			}
			pc = iResumePc + 1;
		}else{
			/* Not caught in this generator (no match, or caught by an outer/caller frame
			 * that ROOT B will land at its own OP_CALL site): propagate out so the ctx
			 * closes and the caller sees the exception. */
			goto Exception;
		}
	}
	/* Force-close entry (VmCloseCtx): a suspended generator being destroyed runs its
	 * pending `finally` blocks. Instead of resuming at the yield, redirect straight
	 * into the innermost open try's finally as if a `return` had crossed every
	 * enclosing finally (mirrors OP_SET_FINALLY_RET; OP_END_FINALLY then threads the
	 * PH7_FA_RETURN out through the whole chain and completes the body). Gate on the
	 * BODY bytecode (aInstr == the function program) so nested mini-programs sharing
	 * this ctx/frame never re-fire it; bClosing stays set so OP_YIELD can reject a
	 * yield reached inside one of these finallys. */
	if( pVm->pActiveCtx && pVm->pActiveCtx->bClosing
	 && pVm->pActiveCtx->pFrame == sState.pEntryFrame
	 && aInstr == (VmInstr *)SySetBasePtr(&pVm->pActiveCtx->pFunc->aByteCode) ){
		VmFinallyAction sAct;
		sxu32 iFpc = 0;
		int nCross = -1; /* cross every enclosing finally of this body */
		SyZero(&sAct,sizeof(sAct));
		sAct.eKind = PH7_FA_RETURN;
		sAct.pTargetBody = (void *)VmSkipExceptionFrames(pVm->pFrame);
		PH7_MemObjInit(pVm,&sAct.sRet); /* discarded return; getReturn() is moot post-close */
		if( VmFinallyAdvance(&(*pVm),aInstr,&nCross,&iFpc) ){
			sAct.nCross = nCross;
			SySetPut(&pVm->aFinallyAction,(const void *)&sAct);
			pc = (sxi32)iFpc; /* pre-loop: the first fetch uses pc directly (no -1) */
		}else{
			/* No open try had a finally: nothing to run, complete the body. */
			PH7_MemObjRelease(&sAct.sRet);
			goto Done;
		}
	}
	/* Execute as much as we can */
	for(;;){
VmLoopFetch:
		/* C-boundary throw routing (band A #1): a PHP callee invoked from a C
		 * site with no status channel — a __toString/__toInt cast, __get/__set/
		 * offsetGet/offsetSet, __clone, __destruct, a user callback inside a
		 * builtin — raised, and the site continued with a fallback value; the
		 * invocation boundary parked the status here (VmBoundaryPark). Route it
		 * exactly as the throw site's dispatch macro would have: abort, land at
		 * an inline-try redirect, resume at a recorded in-place catch (draining
		 * the abandoned mid-expression operands to the catching try's base), or
		 * propagate out of this exec. Checked at the fetch point, so a swallowed
		 * throw outlives at most the C remainder of ONE opcode instead of
		 * silently resuming the surrounding PHP code with a bogus value.
		 * The pending write-back sweep shares this one guard so the hot
		 * no-hooks path pays a single predicted branch per fetch. */
		if( pVm->nBoundaryRc != 0 || SySetUsed(&pVm->aHookRmw) > 0
		 || PH7_PcntlAsyncPending || pVm->sAllocator.nMemTried != 0
		 || pVm->bGcWanted || pVm->bClosurePurge ){
			if( pVm->bClosurePurge ){
				/* Run-time closures whose last holder went. Freed HERE and not at the
				 * drop, because the drop is usually a dispatch releasing the Closure
				 * object it has just unwrapped and is about to look up by name. */
				PH7_VmPurgeDeadClosures(&(*pVm));
			}
			if( pVm->bGcWanted ){
				/* The cycle collector's root buffer filled. HERE is the only place
				 * it may run: between two instructions, with the operand stack
				 * consistent and no C builtin holding a raw ph7_value* across it.
				 * The drop that buffered the root was in the middle of an opcode's
				 * C body, which is no place to be running destructors. */
				PH7_GcCollect(&(*pVm));
			}
			if( pVm->sAllocator.nMemTried != 0 ){
				/* memory_limit refused an allocation an opcode made: the same safe
				 * point the pcntl handlers and the C-boundary throws use. */
				VmMemoryLimitFatal(&(*pVm));
				goto Abort;
			}
			if( PH7_TimeLimitPending ){
				/* max_execution_time ran out (PH7_VmApplyTimeLimit's timer): php's
				 * bailing E_ERROR, its trace and exit status 255, at the line running
				 * when the timer fired. The shared flag stays up for the pcntl drain. */
				PH7_TimeLimitPending = 0;
				PH7_VmFatalError(&(*pVm),"Maximum execution time of %qd second%s exceeded",
					pVm->iTimeLimit,pVm->iTimeLimit == 1 ? "" : "s");
				PH7_VmFatalHalt(&(*pVm));
				goto Abort;
			}
			if( PH7_PcntlAsyncPending && pVm->nBoundaryRc == 0 ){
				/* ext/pcntl with pcntl_async_signals(true): a C signal handler
				 * recorded a delivery and raised this flag, and HERE is the
				 * safe point php's EG(vm_interrupt) picks too -- between two
				 * instructions, with the operand stack consistent. The PHP
				 * handlers run now; a throw from one of them is parked in
				 * nBoundaryRc by the callback dispatcher and routed by the
				 * very next branch, exactly as any other C-boundary throw.
				 * A throw that is ALREADY parked wins: running a handler on
				 * top of somebody else's unwind is not a safe point at all,
				 * so the flag is left standing for the next fetch. */
				PH7_PcntlDrainAsync(&(*pVm));
			}
			if( pVm->nBoundaryRc != 0 ){
				sxi32 rcBr = pVm->nBoundaryRc;
				pVm->nBoundaryRc = 0;
				if( rcBr == PH7_ABORT ){
					goto Abort;
				}
				if( VmInlineOwnedBy(pVm,aInstr,sState.pEntryFrame) ){
					/* Caught by an inline try (generator body) THIS exec owns: drain
					 * and land (pre-fetch path: pc is used directly, no trailing ++). */
					while( (sxi32)(pTos - pStack) > pVm->iInlineDrain ){
						PH7_MemObjRelease(pTos);
						pTos--;
					}
					if( SySetUsed(&pVm->aNewObjId) > 0 ){
						PH7_VmNewObjIdUnwind(pVm,pStack,pVm->iInlineDrain);
					}
					pc = (sxi32)pVm->iInlinePc;
					pVm->pInlineInstr = 0;
					pVm->pInlineFrame = 0;
				}else{
					sxi32 iBrPc;
					if( VmRecordedResume(pVm,&iBrPc,sState.pEntryFrame,aInstr) ){
						/* Caught in place by a try THIS exec owns: drain the abandoned
						 * operands to the catching try's base and land at its pad
						 * (iBrPc is landing-1 for the dispatcher's trailing pc++;
						 * pre-fetch here, so +1 lands on the pad itself). */
						while( (sxi32)(pTos - pStack) > pVm->iResumeDrainDepth ){
							PH7_MemObjRelease(pTos);
							pTos--;
						}
						if( SySetUsed(&pVm->aNewObjId) > 0 ){
							PH7_VmNewObjIdUnwind(pVm,pStack,pVm->iResumeDrainDepth);
						}
						pc = iBrPc + 1;
					}else{
						/* Caught by an outer exec (or uncaught-with-report pending):
						 * unwind out of this exec; the owner's macros/router land it. */
						goto Exception;
					}
				}
			}
			/* Stale write-back sweep: a pending entry whose OWNING activation is
			 * fetching any pc outside its armed window [nJmpPc, nPc] is dead — for
			 * an RMW entry (window = the modify op alone) a routed throw abandoned
			 * the arming statement mid-flight; for a ??= entry either a throw
			 * abandoned the RHS or the short-circuit jump landed past the
			 * OP_NULLC_STORE (the assign is skipped). Drop it — no set dispatch
			 * (php: the throw/skip discards the write). A nested exec (even a
			 * recursive one over the same bytecode) has a different operand-stack
			 * base and leaves enclosing entries alone; entries below a live top
			 * are reached as the drops expose them. */
			while( SySetUsed(&pVm->aHookRmw) > 0 ){
				VmHookRmw *pTopRmw = (VmHookRmw *)SySetPeek(&pVm->aHookRmw);
				if( pTopRmw->pOwnerStack != (void *)pStack || pTopRmw->pInstrs != (void *)aInstr
				 || ((sxu32)pc >= pTopRmw->nJmpPc && (sxu32)pc <= pTopRmw->nPc) ){
					break; /* not ours, or legitimately in flight */
				}
				VmHookRmwDropTop(&(*pVm));
			}
		}
		if( pTos > pHigh ){
			pHigh = pTos;   /* the activation's high-water mark; see pHigh's declaration */
		}
		/* Fetch the instruction to execute */
		pInstr = &aInstr[pc];
		if( pInstr->nLine ){
			/* Publish the source position for diagnostics, debug_backtrace() and
			 * Throwable. Instructions the compiler could not attribute (nLine 0)
			 * leave the last known line standing rather than reporting line 0.
			 * The compilation unit's strict_types mode rides the same gate: a
			 * SYNTHETIC instruction (nLine 0) must not claim to speak for a file. */
			pVm->nCurLine = pInstr->nLine;
			pVm->bCurStrict = pInstr->bStrict;
		}
		rc = SXRET_OK;
/*
 * What follows here is a massive switch statement where each case implements a
 * separate instruction in the virtual machine.  If we follow the usual
 * indentation convention each case should be indented by 6 spaces.  But
 * that is a lot of wasted space on the left margin.  So the code within
 * the switch statement will break with convention and be flush-left.
 */
		switch(pInstr->iOp){
/*
 * DONE: P1 * *
 *
 * Program execution completed: Clean up the mess left behind
 * and return immediately.
 */
case PH7_OP_DONE:
	if( pInstr->iP2 && sState.bReturnPropagates ){
		/* Explicit `return` inside a catch/finally mini-program. Defer the value
		 * onto the body frame this catch/finally returns from (skip the transparent
		 * exception/catch wrappers); the enclosing body's OP_DONE / OP_POP_EXCEPTION
		 * materializes it into sState.pResult. Drain any finally opened within this body
		 * first (nested try/finally inside the catch), which may overwrite the same
		 * frame's slot (finally-over-catch). */
		VmFrame *pTgt = VmSkipExceptionFrames(pVm->pFrame);
		ph7_vm_func *pTgtFunc = pTgt->pParent ? (ph7_vm_func *)pTgt->pUserData : 0;
		if( pTgtFunc && (pTgtFunc->iFlags & VM_FUNC_GENERATOR) == 0 && VmFuncHasReturnType(pTgtFunc) ){
			/* php verifies the declared return type AT the return statement
			 * (ZEND_VERIFY_RETURN_TYPE comes before the finally call), so the
			 * value parked here is checked -- and coerced -- now, and a refusal
			 * is thrown from inside this catch/finally like any other throw. The
			 * body's terminal check never sees a parked return. */
			rc = VmEnforceReturnType(&(*pVm),pTgtFunc,(pInstr->iP1 && pTos >= pStack) ? pTos : 0);
			if( rc == PH7_ABORT ){
				goto Abort;
			}
			if( rc == PH7_EXCEPTION ){
				if( pInstr->iP1 && pTos >= pStack ){
					VmPopOperand(&pTos,1);
				}
				goto Exception;
			}
		}
		if( pInstr->iP1 && pTos >= pStack ){
			PH7_MemObjStore(pTos,&pTgt->sRet);
			VmPopOperand(&pTos,1);
		}else{
			PH7_MemObjRelease(&pTgt->sRet); /* bare `return;` -> null */
		}
		pTgt->bHasRet = 1;
		pTgt->nRetGen++;
		{
			sxu32 nParkedGen = pTgt->nRetGen;
			ph7_class_instance *pPendBefore = pVm->pPendingException;
			rc = VmDrainFinally(&(*pVm),sState.nExceptionBase);
			if( rc == SXERR_ABORT ){
				goto Abort;
			}
			if( rc == SXRET_OK && pVm->pPendingException && pVm->pPendingException != pPendBefore
			 && pTgt->bHasRet && pTgt->nRetGen == nParkedGen ){
				/* Inside a catch body the finally's throw is DEFERRED (the handlers
				 * above are hidden) and the drain answers OK: it still supersedes this
				 * return, which the catch's completion would otherwise read as a
				 * `return` swallowing it. */
				VmClearFramePending(pTgt);
			}
			if( rc == PH7_EXCEPTION ){
				/* A drained finally threw past itself — it discards this return. It
				 * has to be DROPPED, not just stepped over: an outer finally running
				 * for an earlier exception reads a parked return as its own `return`,
				 * which swallows that exception, and the throw superseding both was
				 * lost while the call answered the discarded value. */
				if( pTgt->bHasRet && pTgt->nRetGen == nParkedGen ){
					VmClearFramePending(pTgt);
				}
				goto Exception;
			}
		}
		goto Done;
	}
	if( sState.pEnforceRetFunc
	 && (sState.pEnforceRetFunc->iFlags & VM_FUNC_REF_RETURN)
	 && (sState.pEnforceRetFunc->iFlags & VM_FUNC_GENERATOR) == 0
	 && !(VmSkipExceptionFrames(pVm->pFrame)->iFlags & VM_FRAME_THROW)
	 && pInstr->iP1 && pTos >= pStack && (pTos->iFlags & MEMOBJ_AUX_STROFFSET) ){
		/* `return $s[1]` from a function declared `&`: php's write fetch of a string
		 * OFFSET is the Error every other reference to one raises (OP_LOAD_REF). */
		rc = VmThrowFromVm(&(*pVm),"Error","Cannot create references to/from string offsets",
			sizeof("Cannot create references to/from string offsets")-1);
		if( rc == PH7_ABORT || rc == SXERR_ABORT ) goto Abort;
		VmPopOperand(&pTos,1);
		/* ...raised mid-statement, as the fetch is in php: a try around the return
		 * catches it in this frame (PH7_THROW_ROUTE_MIDEXPR), and its catch may
		 * return in turn. */
		PH7_THROW_ROUTE_MIDEXPR(rc)
	}
	/* php's `Only variable references should be returned by reference`, raised at
	 * the RETURN and nowhere else: a function DECLARED `&` whose return expression
	 * is not a variable has nothing to bind, and php says so whether the caller
	 * went on to take the answer by reference or by value. Falling off the end and
	 * a bare `return;` count too -- both leave it with no variable. The
	 * VM_FRAME_THROW guard is the one the return-type check below uses: a function
	 * unwinding through this terminal OP_DONE never returned anything. php says it
	 * AFTER verifying the return type (ZEND_VERIFY_RETURN_TYPE precedes
	 * ZEND_RETURN_BY_REF), so a value the type refuses gets no notice. */
	pRefNoticeFunc = 0;
	pDoneFunc = sState.pEnforceRetFunc;
	if( sState.pEnforceRetFunc
	 && (sState.pEnforceRetFunc->iFlags & VM_FUNC_REF_RETURN)
	 && (sState.pEnforceRetFunc->iFlags & VM_FUNC_GENERATOR) == 0
	 && !(VmSkipExceptionFrames(pVm->pFrame)->iFlags & VM_FRAME_THROW)
	 && ( !(pInstr->iP1 && pTos >= pStack)
	   /* (a by-reference function's answer is php's reference already -- the callee
	    * said its notice if it had no variable -- so passing it on says nothing) */
	   /* (a variable FETCH that came back a value -- an overloaded property, a
	    * miss -- is still no call: php asks that only of a call's answer, iP2 bit 4) */
	   || (pTos->nIdx == SXU32_HIGH && (pTos->iFlags & MEMOBJ_AUX_REFRET) == 0
	       && (pInstr->iP2 & 4) == 0)
	   || (pInstr->iP2 & 2) /* the compiler saw no variable (EXPR_FLAG_RETURN_REF) */ ) ){
		pRefNoticeFunc = sState.pEnforceRetFunc;   /* said below, once the type passed */
	}
	/* Return-type enforcement: only the user-function CALL handler (and
	 * the fiber start/resume paths) set sState.pEnforceRetFunc, so this branch is
	 * skipped for default-value bytecode, class-method mini-programs,
	 * callback trampolines, and the main script. */
	if( sState.pEnforceRetFunc && VmFuncHasReturnType(sState.pEnforceRetFunc)
	 && !(VmSkipExceptionFrames(pVm->pFrame)->iFlags & VM_FRAME_THROW) ){
		/* The VM_FRAME_THROW guard skips enforcement when the function is
		 * unwinding because an exception was thrown (the compiler routes an
		 * uncaught throw to this terminal OP_DONE): PHP does not type-check a
		 * value the function never actually returned, so enforcing here would
		 * raise a spurious "Return value must be of type X" over the real
		 * exception. */
		ph7_value *pRetVal = 0;
		sxu32 nSavedLine = pVm->nCurLine;
		if( pInstr->iP1 && pTos >= pStack ){
			pRetVal = pTos;
		}else if( sState.pEnforceRetFunc->nEndLine > 0 ){
			/* Falling off the END of the body has no return to report on: php
			 * names the closing brace (the implicit return's line) */
			pVm->nCurLine = sState.pEnforceRetFunc->nEndLine;
		}
		{
			sxi32 iRetFlags = pRetVal ? pRetVal->iFlags : 0;
			rc = VmEnforceReturnType(&(*pVm), sState.pEnforceRetFunc, pRetVal);
			if( rc == SXRET_OK && pRetVal && pRetVal->iFlags != iRetFlags
			 && (sState.pEnforceRetFunc->iFlags & VM_FUNC_REF_RETURN)
			 && pRetVal->nIdx != SXU32_HIGH ){
				/* a by-REFERENCE return is coerced in the variable it names (php
				 * verifies the reference itself): `return $abc;` from a `: string`
				 * function turns the caller's int into "123" */
				ph7_value *pRefd = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pRetVal->nIdx);
				if( pRefd && pRefd != pRetVal ){
					PH7_MemObjStore(pRetVal,pRefd);
				}
			}
		}
		pVm->nCurLine = nSavedLine;
		if( rc == PH7_ABORT ) goto Abort;
		if( rc == PH7_EXCEPTION ){
			if( pInstr->iP1 && pTos >= pStack ){
				PH7_MemObjRelease(pTos);
				pTos--;
			}
			/* ...raised AT the return statement, so inside the try that encloses
			 * it: its catch has already run in place and the body resumes at the
			 * landing it recorded, as after any throw from mid-statement */
			PH7_THROW_ROUTE_MIDEXPR(rc)
		}
		/* Don't enforce twice if the function loops through multiple
		 * OP_DONEs (it shouldn't — compilers emit one terminal DONE — but
		 * defensively we clear the pointer after a successful check). */
		sState.pEnforceRetFunc = 0;
	}
	if( pRefNoticeFunc ){
		/* A `return` reports on its own line; falling off the END of the body has no
		 * return to report on, and php names the closing brace there. */
		sxu32 nSavedLine = pVm->nCurLine;
		if( !(pInstr->iP1 && pTos >= pStack) && pRefNoticeFunc->nEndLine > 0 ){
			/* (a bare `return;` -- iP2 bit 1 -- reports on its own line) */
			pVm->nCurLine = ((pInstr->iP2 & 1) && pInstr->nLine > 0) ? pInstr->nLine
				: pRefNoticeFunc->nEndLine;
		}
		PH7_VmThrowError(&(*pVm),0,PH7_CTX_NOTICE,
			"Only variable references should be returned by reference");
		pVm->nCurLine = nSavedLine;
		if( (pInstr->iP2 & 2) && pInstr->iP1 && pTos >= pStack ){
			/* A temporary: an operand's slot index may still ride on it (`$a && $b`
			 * answers on $a's stack entry), and a caller binding by reference must
			 * get the answer, not that variable. */
			pTos->nIdx = SXU32_HIGH;
		}
	}
	if( pInstr->iP1 && pTos >= pStack ){
		if( sState.pLastRef ){
			*sState.pLastRef = pTos->nIdx;
		}
		if( sState.pResult ){
			/* Execution result */
			PH7_MemObjStore(pTos,sState.pResult);
		}
		VmPopOperand(&pTos,1);
	}else{
		if( pInstr->iP1 == 0 && pInstr->iP2 && sState.pResult ){
			/* An EXPLICIT `return;` with no value answers NULL. It reads as a
			 * no-op for a function (whose result slot starts out null anyway)
			 * and matters for an included CHUNK, whose slot is seeded with the 1
			 * a file that returns nothing answers: `<?php return;` is php's
			 * NULL, not that 1. */
			PH7_MemObjRelease(sState.pResult);
		}
		/* Nothing referenced — also the throw-unwind path: the compiler routes
		 * an uncaught exception to this terminal OP_DONE with iP1 set but an
		 * empty operand stack (pTos == pStack-1), so there is no return value to
		 * store. Guarding on pTos >= pStack (matching the sibling branch above)
		 * avoids the below-base read that crashed under glibc/ASan. */
		if( sState.pLastRef ){
			*sState.pLastRef = SXU32_HIGH;
		}
	}
	/* Execute pending finally blocks for any try/catch contexts pushed during
	 * this execution. When 'return' is used inside a try block,
	 * PH7_OP_POP_EXCEPTION is bypassed. We must run finally blocks before
	 * returning. Only drain entries above sState.nExceptionBase to avoid interfering
	 * with exception contexts from an outer VmByteCodeExec invocation.
	 * This runs AFTER storing the return value so that 'return' in a finally
	 * block can override it (the finally writes this body frame's sRet slot,
	 * materialized below).
	 */
	nRetSlot = SXU32_HIGH;
	if( SySetUsed(&pVm->aException) > sState.nExceptionBase && pDoneFunc
	 && (pDoneFunc->iFlags & VM_FUNC_REF_RETURN)
	 && (pDoneFunc->iFlags & VM_FUNC_GENERATOR) == 0
	 && sState.pLastRef ){
		/* a by-REFERENCE return hands out the variable (recorded just above), so
		 * what a finally then writes into it is what the caller gets */
		nRetSlot = *sState.pLastRef;
	}
	rc = VmDrainFinally(&(*pVm),sState.nExceptionBase);
	if( rc == SXERR_ABORT ){
		goto Abort;
	}
	if( rc == SXRET_OK && nRetSlot != SXU32_HIGH && sState.pResult
	 && !VmParkedReturnBody(&sState)->bHasRet ){
		ph7_value *pSlotNow = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nRetSlot);
		if( pSlotNow ){
			PH7_MemObjStore(pSlotNow,sState.pResult);
			if( VmFuncHasReturnType(pDoneFunc) ){
				/* ...and that is the value php's type check sees: a finally that
				 * wrote a string into the variable makes `: int` refuse it */
				rc = VmEnforceReturnType(&(*pVm),pDoneFunc,sState.pResult);
				if( rc == PH7_ABORT ){
					goto Abort;
				}
			}
		}
	}
	if( rc == PH7_EXCEPTION ){
		/* A drained finally threw past itself, discarding the value this OP_DONE
		 * stored into sState.pResult. If an enclosing try IN THIS function caught the new
		 * exception in place, resume at its landing pad; otherwise unwind (the
		 * caller's exception-resume pops the stored result). */
		sxi32 iResumePc;
		if( VmRecordedResume(pVm,&iResumePc,sState.pEntryFrame,aInstr) ){
			pc = iResumePc;
			break;
		}
		goto Exception;
	}
	if( VmParkedReturnBody(&sState)->bHasRet && !sState.bReturnPropagates ){
		/* A catch/finally issued a 'return' targeting THIS body (parked on the body
		 * frame, under the open try an eval()/include may have been entered in).
		 * If the body is actually unwinding because an exception escaped it
		 * (terminal OP_DONE on the throw-unwind path, VM_FRAME_THROW set — same
		 * guard as the return-type enforcement above), that exception supersedes
		 * the return: discard it. Otherwise materialize it as this function's result. */
		if( VmSkipExceptionFrames(pVm->pFrame)->iFlags & VM_FRAME_THROW ){
			VmClearFramePending(VmParkedReturnBody(&sState));
		}else{
			VmMaterializeCatchReturn(&(*pVm),sState.pResult,sState.pEntryFrame);
		}
	}
	goto Done;
/*
 * HALT: P1 * *
 *
 * Program execution aborted: Clean up the mess left behind
 * and abort immediately.
 */
case PH7_OP_HALT:
	if( pInstr->iP1 ){
#ifdef UNTRUST
		if( pTos < pStack ){
			goto Abort;
		}
#endif
		if( sState.pLastRef ){
			*sState.pLastRef = pTos->nIdx;
		}
		if( pTos->iFlags & MEMOBJ_STRING ){
			if( SyBlobLength(&pTos->sBlob) > 0 ){
				/* Output the exit message, tracked first (a header callback
				 * runs before the first output) */
				ProcConsumer xCons = pVm->sVmConsumer.xConsumer;
				void *pUser = pVm->sVmConsumer.pUserData;
				VmTrackOutput(pVm, SyBlobLength(&pTos->sBlob));
				xCons(SyBlobData(&pTos->sBlob),SyBlobLength(&pTos->sBlob),pUser);
			}
		}else{
			/* Record exit status (a bool and an integral float coerce, as
			 * php's `string|int $status` does) */
			sxi32 iStatus;
			if( PH7_VmExitStatusOf(pTos,&iStatus) ){
				pVm->iExitStatus = iStatus;
			}
		}
		VmPopOperand(&pTos,1);
	}else if( sState.pLastRef ){
		/* Nothing referenced */
		*sState.pLastRef = SXU32_HIGH;
	}
	/* Request a VM-wide halt so the abort cascades out of any enclosing
	 * include/require/eval execution unit; shutdown callbacks then run
	 * at the top level (PHP semantics) instead of hard-exiting here.
	 */
	pVm->bHaltRequested = 1;
	goto Abort;
/*
 * JMP: * P2 *
 *
 * Unconditional jump: The next instruction executed will be
 * the one at index P2 from the beginning of the program.
 */
case PH7_OP_JMP:
	pc = pInstr->iP2 - 1;
	break;
/*
 * JZ: P1 P2 *
 *
 * Take the jump if the top value is zero (FALSE jump).Pop the top most
 * entry in the stack if P1 is zero.
 */
case PH7_OP_JZ:
#ifdef UNTRUST
	if( pTos < pStack ){
		goto Abort;
	}
#endif
	/* Get a boolean value */
	if((pTos->iFlags & MEMOBJ_BOOL) == 0 ){
		PH7_MemObjToBool(pTos);
	}
	if( !pTos->x.iVal ){
		/* Take the jump */
		pc = pInstr->iP2 - 1;
	}
	if( !pInstr->iP1 ){
		VmPopOperand(&pTos,1);
	}
	break;
/*
 * JNZ: P1 P2 *
 *
 * Take the jump if the top value is not zero (TRUE jump).Pop the top most
 * entry in the stack if P1 is zero.
 */
case PH7_OP_JNZ:
#ifdef UNTRUST
	if( pTos < pStack ){
		goto Abort;
	}
#endif
	/* Get a boolean value */
	if((pTos->iFlags & MEMOBJ_BOOL) == 0 ){
		PH7_MemObjToBool(pTos);
	}
	if( pTos->x.iVal ){
		/* Take the jump */
		pc = pInstr->iP2 - 1;
	}
	if( !pInstr->iP1 ){
		VmPopOperand(&pTos,1);
	}
	break;
/*
 * NOOP: * * *
 *
 * Do nothing. This instruction is often useful as a jump
 * destination.
 */
case PH7_OP_NOOP:
	if( pInstr->iP1 == PH7_NOOP_ARRAYKEY ){
		/* an array literal's explicit key, checked as its pair is inserted:
		 * a refusal ends the literal here, before the pairs after it run */
		sxi32 rcKey = PH7_VmArrayLiteralKey(&(*pVm),&pTos[-1]);
		if( rcKey != SXRET_OK ){
			sxi32 rcRoute = SXRET_OK;
			if( rcKey == PH7_ABORT ){ goto Abort; }
			PH7_THROW_ROUTE_MIDEXPR(rcRoute)
		}
	}
	break;
/*
 * SNAPSHOT: P1 * *
 *
 * Give the top P1 stack slots their own copy of the string bytes they are borrowing
 * (P1 = 0 means the top slot alone).
 *
 * A value copy aliases the source's buffer rather than duplicating it, so a value pushed
 * from `$x` is a pointer into `$x` plus the length `$x` had at the push. Anything that
 * runs before the push is consumed and assigns to `$x` overwrites those bytes in place,
 * and the pushed value then reads the NEW content through the OLD length --
 * `show($x, $x = 'second')` printed "secon" for an argument php had already copied as
 * "first", and `[$x, $x = 'second']` built the same truncated element. The compiler emits
 * this only where something that can run code still sits between a push and its consumer,
 * so ordinary code pays for it exactly where php's own SEND_VAR pays for a reference.
 */
case PH7_OP_SNAPSHOT: {
	sxi32 nSnap = pInstr->iP1 > 0 ? pInstr->iP1 : 1;
	ph7_value *pSnap;
#ifdef UNTRUST
	if( pTos < pStack ){
		goto Abort;
	}
#endif
	if( &pTos[-nSnap+1] < pStack ){
		nSnap = (sxi32)(pTos - pStack) + 1;
	}
	for( pSnap = pTos ; nSnap > 0 ; --nSnap, --pSnap ){
		SyBlobMakePrivate(&pSnap->sBlob);
	}
	break;
					   }
/*
 * PICK: P1 * *
 *
 * Push a copy of the stack slot P1 below the top (P1 = 0 duplicates the top, as DUP does).
 *
 * An assignment target's dynamic subscript and property NAMES are evaluated before the
 * assigned value in php and the fetches they belong to run after it, so the compiler pushes
 * those names first, puts the value on top of them, and emits the access chain last. Each
 * access then reads its name back from the slot it was parked in -- which is at a depth the
 * compiler knows exactly, since every level of the chain consumes a container and a name and
 * leaves one element behind it.
 */
case PH7_OP_PICK: {
	ph7_value *pPick;
#ifdef UNTRUST
	if( &pTos[-pInstr->iP1] < pStack ){
		goto Abort;
	}
#endif
	pPick = &pTos[-pInstr->iP1];
	pTos++;
	PH7_MemObjInit(pVm,pTos);
	PH7_MemObjStore(pPick,pTos);
	break;
				 }
/*
 * POP: P1 * *
 *
 * Pop P1 elements from the operand stack.
 */
case PH7_OP_POP: {
	sxi32 n = pInstr->iP1;
	if( &pTos[-n+1] < pStack ){
		/* TICKET 1433-51 Stack underflow must be handled at run-time */
		n = (sxi32)(pTos - pStack);
	}
	VmPopOperand(&pTos,n);
	break;
				 }
/*
 * DUP: * * *
 *
 * Duplicate the top of the stack.
 */
case PH7_OP_DUP:
#ifdef UNTRUST
	if( pTos < pStack ){
		goto Abort;
	}
#endif
	pTos++;
	PH7_MemObjInit(pVm,pTos);
	PH7_MemObjStore(pTos - 1,pTos);
	break;
/*
 * SWAP: * * *
 *
 * Exchange the top two stack slots.
 *
 * Emitted for one shape only: a binary operator whose LEFT operand is a plain `$var` and
 * whose RIGHT operand can run code. php never materializes a plain variable operand -- it
 * reads the compiled variable AT the operator -- so `$n = 1; $n - ($n = 5)` is 0 there and
 * the assignment's value is what BOTH sides see. Copying the left operand would answer the
 * pre-assignment 1; the load has to MOVE instead, which puts it on the stack above the
 * right operand and needs the two put back in the operator's order. The whole ph7_value
 * moves, pVm included -- it is the same pointer in both -- and no jump can land between
 * the two pushes and this, so nothing is holding either slot's address.
 */
case PH7_OP_SWAP: {
	ph7_value sSwap;
#ifdef UNTRUST
	if( pTos < &pStack[1] ){
		goto Abort;
	}
#endif
	sSwap  = pTos[0];
	pTos[0] = pTos[-1];
	pTos[-1] = sSwap;
	break;
				  }
/*
 * OP_FUNC_DECL * * P3
 *
 * Bind the function p3 names, here, where the declaration STATEMENT sits. Only a
 * conditional declaration takes this route: a top-level one is bound while its unit
 * compiles, exactly as php early-binds it.
 */
case PH7_OP_FUNC_DECL: {
	ph7_vm_func *pDeclFunc = (ph7_vm_func *)pInstr->p3;
	if( pDeclFunc ){
		SyHashEntry *pDeclEntry = SyHashGet(&pVm->hFunction,
			SyStringData(&pDeclFunc->sName),SyStringLength(&pDeclFunc->sName));
		if( pDeclFunc->nLine > 0 && pInstr->iP1 == 0 && (pDeclEntry
		 || PH7_VmNameIsInternalFunc(pVm,SyStringData(&pDeclFunc->sName),SyStringLength(&pDeclFunc->sName))) ){
			/* php's refusal is raised by the declaration's own opline, so it names
			 * the line the declaration STARTS on -- not the statement after it,
			 * which is where this instruction leaves the line counter. */
			pVm->nCurLine = pDeclFunc->nLine;
		}
		if( pInstr->iP1 == 0
		 && PH7_VmNameIsInternalFunc(pVm,SyStringData(&pDeclFunc->sName),
				SyStringLength(&pDeclFunc->sName)) ){
			/* An INTERNAL function of this name. php refuses a conditional
			 * declaration of one exactly as it refuses a top-level one -- being
			 * reached at run time buys it nothing -- and names no previous
			 * declaration, an internal function having no file and no line.
			 *
			 * A polyfill does not land here: it asks function_exists() first, and
			 * for a name this engine carries that answers true and the body is
			 * never reached. Where it answers false the name is not internal and
			 * this test does not fire. */
			PH7_VmFatalError(&(*pVm),"Cannot redeclare function %z()",&pDeclFunc->sName);
			PH7_VmFatalHalt(pVm);
			goto Abort;
		}
		if( pDeclEntry && pInstr->iP1 == 0 ){
			/* php's runtime redeclaration fatal -- the same sentence the compiler
			 * raises for two top-level declarations of one name, and now in the same
			 * SHAPE: `PHP Fatal error:  ` and a `Stack trace:` block, which the plain
			 * diagnostic printer this used to go through gives neither of. A BUILTIN
			 * of that name is not in this table, so a polyfill body that reaches here
			 * beside one is the `function_exists()` guard having answered false.
			 *
			 * The name is taken whenever this statement RUNS, so running the same
			 * declaration a second time collides with itself -- `function mk(){
			 * function h(){} } mk(); mk();` is php's fatal, naming one line as both
			 * the refusal and the previous declaration. Testing the installed entry
			 * for IDENTITY instead made the second run a silent no-op. */
			ph7_vm_func *pPrevDecl = (ph7_vm_func *)pDeclEntry->pUserData;
			if( pPrevDecl && pPrevDecl->sFile.nByte > 0 ){
				PH7_VmFatalError(&(*pVm),
					"Cannot redeclare function %z() (previously declared in %.*s:%u)",
					&pDeclFunc->sName,pPrevDecl->sFile.nByte,pPrevDecl->sFile.zString,
					pPrevDecl->nLine);
			}else{
				PH7_VmFatalError(&(*pVm),"Cannot redeclare function %z()",&pDeclFunc->sName);
			}
			PH7_VmFatalHalt(pVm);
			goto Abort;
		}
		if( pDeclEntry == 0 || pDeclEntry->pUserData != (void *)pDeclFunc ){
			PH7_VmInstallUserFunction(&(*pVm),pDeclFunc,0);
		}
	}
	break;
				}
/*
 * CONST_DECL * * P3
 *
 * Bind the global constant p3 (VmConstDecl) names to the value on top of the stack,
 * here, where its `const` statement runs, and pop it. A name already taken is the
 * warning define() raises, blamed on the `const` keyword's line, and the first value
 * stays; the value just computed is dropped.
 */
case PH7_OP_CONST_DECL: {
	VmConstDecl *pDecl = (VmConstDecl *)pInstr->p3;
#ifdef UNTRUST
	if( pTos < pStack ){
		goto Abort;
	}
#endif
	if( pDecl ){
		sxu32 nSavedLine = pVm->nCurLine;
		pVm->nCurLine = pDecl->nLine;
		if( !PH7_VmConstantNameTaken(&(*pVm),pDecl->sName.zString,pDecl->sName.nByte) ){
			ph7_value *pKeep = (ph7_value *)SyMemBackendPoolAlloc(&pVm->sAllocator,sizeof(ph7_value));
			if( pKeep ){
				PH7_MemObjInit(&(*pVm),pKeep);
				PH7_MemObjStore(pTos,pKeep);
				if( PH7_VmRegisterConstantEx(&(*pVm),&pDecl->sName,VmExpandUserConstant,pKeep,
						pDecl->sFile.nByte > 0 ? &pDecl->sFile : 0,pDecl->nLine,1) == SXRET_OK ){
					if( SySetUsed(&pDecl->aAttrs) > 0 ){
						SyHashEntry *pEntry = PH7_VmConstantFetch(&(*pVm),pDecl->sName.zString,
							pDecl->sName.nByte,0);
						if( pEntry ){
							ph7_constant *pCons = (ph7_constant *)pEntry->pUserData;
							ph7_attribute *aAttr = (ph7_attribute *)SySetBasePtr(&pDecl->aAttrs);
							sxu32 n;
							for( n = 0 ; n < SySetUsed(&pDecl->aAttrs) ; ++n ){
								SySetPut(&pCons->aAttrs,(const void *)&aAttr[n]);
							}
						}
					}
				}else{
					PH7_MemObjRelease(pKeep);
					SyMemBackendPoolFree(&pVm->sAllocator,pKeep);
				}
			}
		}
		pVm->nCurLine = nSavedLine;
	}
	VmPopOperand(&pTos,1);
	break;
				}
/*
 * CLASS_DEFER: * * P3
 *
 * Execute a class declaration whose parent/interface/trait could not be
 * resolved when the enclosing file compiled (its autoloader had not RUN yet).
 * P3 is the VmDeferredClass record captured by the compiler. A dependency
 * that is STILL missing throws php's catchable `... not found` Error; a
 * failed re-compile aborts (its errors were already reported). See the
 * deferral block comment in compile_class.c.
 */
case PH7_OP_CLASS_DEFER: {
	VmDeferredClass *pDefer = (VmDeferredClass *)pInstr->p3;
	VmDeferredReq *pMissing = 0;
	sxi32 rcDecl = SXRET_OK;
	sxi32 nDeferBrc = pVm->nBoundaryRc;
	const void *pDeferRes = (const void *)pVm->pResumeFrame;
	if( pDefer ){
		rcDecl = VmExecDeferredClass(&(*pVm),pDefer,&pMissing);
	}
	if( rcDecl != SXERR_ABORT && PH7_VmClassLookupRaised(&(*pVm),nDeferBrc,pDeferRes) ){
		/* An autoloader asked for a requirement THREW: php's declaration ends
		 * there with that exception, and no "not found" Error is piled on top --
		 * one that came back uncaught, and left the engine unable to ask the
		 * loader again when the declaration ran a second time */
		sxi32 rcAuto = pVm->nBoundaryRc;
		pVm->nBoundaryRc = 0;
		if( rcAuto == PH7_ABORT ){
			goto Abort;
		}
		rc = PH7_EXCEPTION;
		PH7_THROW_ROUTE_MIDEXPR(rc)
	}
	if( pMissing ){
		static const char *azDeferKind[] = { "Class", "Interface", "Trait" };
		char zDeclMsg[520];
		sxu32 nDeclMsg;
		if( rcDecl == SXERR_NOTFOUND ){
			/* `use B;` where B is a class, an interface or an enum */
			ph7_class *pNot = PH7_VmExtractClass(&(*pVm),pMissing->sName.zString,
				pMissing->sName.nByte,FALSE,0);
			sxu32 nSelf = 0;
			/* (an anonymous class's name stops at its NUL, as php's %s does) */
			while( nSelf < pDefer->sSelfName.nByte && pDefer->sSelfName.zString[nSelf] != 0 ){
				nSelf++;
			}
			nDeclMsg = SyBufferFormat(zDeclMsg,sizeof(zDeclMsg),"%.*s cannot use %.*s - it is not a trait",
				(int)nSelf,pDefer->sSelfName.zString,
				pNot ? (int)pNot->sDisp.nByte : (int)pMissing->sName.nByte,
				pNot ? pNot->sDisp.zString : pMissing->sName.zString);
			rcDecl = SXRET_OK;
		}else{
			nDeclMsg = SyBufferFormat(zDeclMsg,sizeof(zDeclMsg),"%s \"%.*s\" not found",
				azDeferKind[pMissing->cKind < 3 ? pMissing->cKind : 0],
				(int)pMissing->sName.nByte,pMissing->sName.zString);
		}
		rc = VmThrowFromVm(&(*pVm),"Error",zDeclMsg,nDeclMsg);
		if( rc == SXERR_ABORT ){
			goto Abort;
		}
		PH7_THROW_ROUTE_MIDEXPR(rc)
	}
	if( rcDecl == SXERR_ABORT ){
		goto Abort;
	}
	break;
				}
/*
 * CLASS_OBLIGE: * * P3
 *
 * Settle the variance pairs a class's compile-time link left unresolved (P3, a
 * VmClassObligeSet): autoload what they name, check them again, and halt on a
 * refusal -- php's compile fatal, raised where the declaration runs.
 */
case PH7_OP_CLASS_OBLIGE:
	if( pInstr->p3 && PH7_ClassSettleObligations(&(*pVm),(VmClassObligeSet *)pInstr->p3) == SXERR_ABORT ){
		goto Abort;
	}
	break;
/*
 * CLASS_DECLARE: * * P3
 *
 * Declare P3, a top-level class php does not early-bind, where its statement runs.
 */
case PH7_OP_CLASS_DECLARE:
	if( pInstr->p3 && PH7_VmDeclareHiddenClass(&(*pVm),(ph7_class *)pInstr->p3) == SXERR_ABORT ){
		goto Abort;
	}
	break;
/*
 * TICKS: P1 * *
 *
 * One tick of `declare(ticks=P1)`: every P1th one, counted across the whole run
 * as php counts them, runs the register_tick_function() callbacks.
 */
case PH7_OP_TICKS:
	if( ++pVm->nTickCount >= (sxu32)pInstr->iP1 ){
		pVm->nTickCount = 0;
		if( pVm->pPcntl ){
			/* ext/pcntl's own tick function, first in php's list */
			pVm->nFiberSwitchBlock++;
			rc = PH7_PcntlDrainTick(&(*pVm));
			pVm->nFiberSwitchBlock--;
			if( rc == SXERR_ABORT || rc == PH7_ABORT ){
				goto Abort;
			}
			if( rc == PH7_EXCEPTION ){
				PH7_THROW_ROUTE_MIDEXPR(rc)
			}
		}
		if( SySetUsed(&pVm->aTick) > 0 ){
			pVm->nFiberSwitchBlock++;
			rc = PH7_VmRunTicks(&(*pVm));
			pVm->nFiberSwitchBlock--;
			if( rc == SXERR_ABORT ){
				goto Abort;
			}
			if( rc == PH7_EXCEPTION ){
				PH7_THROW_ROUTE_MIDEXPR(rc)
			}
		}
	}
	break;
/*
 * CVT_INT: * * *
 *
 * Force the top of the stack to be an integer.
 */
case PH7_OP_CVT_INT:
#ifdef UNTRUST
	if( pTos < pStack ){
		goto Abort;
	}
#endif
	if((pTos->iFlags & MEMOBJ_INT) == 0 ){
		/* php warns from the conversion itself when no int can hold the float
		 * (`(int)1e19`); the value it then answers is the modular wrap. */
		PH7_MemObjWarnIntCast(pTos);
		PH7_MemObjToInteger(pTos);
	}
	/* Invalidate any prior representation */
	MemObjSetType(pTos,MEMOBJ_INT);
	break;
/*
 * CVT_REAL: * * *
 *
 * Force the top of the stack to be a real.
 */
case PH7_OP_CVT_REAL:
#ifdef UNTRUST
	if( pTos < pStack ){
		goto Abort;
	}
#endif
	if((pTos->iFlags & MEMOBJ_REAL) == 0 ){
		PH7_MemObjToReal(pTos);
	}
	/* Invalidate any prior representation */
	MemObjSetType(pTos,MEMOBJ_REAL);
	break;
/*
 * CVT_STR: * * *
 *
 * Force the top of the stack to be a string.
 */
case PH7_OP_CVT_STR:
#ifdef UNTRUST
	if( pTos < pStack ){
		goto Abort;
	}
#endif
	/* (string) cast + string interpolation "$arr": php's user-visible
	 * array->string warning site, and the not-stringable-object throw. */
	{
		sxi32 rcSv = PH7_MemObjToStringUV(pTos);
		PH7_DISPATCH_TOSTRING_RC(rcSv)
	}
	break;
/*
 * CVT_BOOL: * * *
 *
 * Force the top of the stack to be a boolean.
 */
case PH7_OP_CVT_BOOL:
#ifdef UNTRUST
	if( pTos < pStack ){
		goto Abort;
	}
#endif
	if( (pTos->iFlags & MEMOBJ_BOOL) == 0 ){
		PH7_MemObjToBool(pTos);
	}
	break;
/* PH7_OP_CVT_NULL, the '(unset)' cast, must never execute: emitting it
 * always raises "The (unset) cast is no longer supported" (php 8 removed
 * the cast), so a program containing it never compiles. The switch has no
 * default arm, so abort loudly rather than fall through as a silent no-op
 * if a future emitter ever produces one without the compile error. */
case PH7_OP_CVT_NULL:
	goto Abort;
/*
 * CVT_NUMC: * * *
 *
 * Force the top of the stack to be a numeric type (integer,real or both).
 */
case PH7_OP_CVT_NUMC:
#ifdef UNTRUST
	if( pTos < pStack ){
		goto Abort;
	}
#endif
	/* Force a numeric cast */
	PH7_MemObjToNumeric(pTos);
	break;
/*
 * CVT_ARRAY: * * *
 *
 * Force the top of the stack to be a hashmap aka 'array'.
 */
case PH7_OP_CVT_ARRAY:
#ifdef UNTRUST
	if( pTos < pStack ){
		goto Abort;
	}
#endif
	/* Force a hashmap cast */
	PH7_MemObjNanCoercionWarn(pTos,"array");
	rc = PH7_MemObjToHashmap(pTos);
	if( rc != SXRET_OK ){
		/* Not so fatal,emit a simple warning */
		PH7_VmThrowError(&(*pVm),0,PH7_CTX_WARNING,
			"PH7 engine is running out of memory while performing an array cast");
	}
	break;
/*
 * CVT_OBJ: * * *
 *
 * Force the top of the stack to be a class instance (Object in the PHP jargon).
 */
case PH7_OP_CVT_OBJ:
#ifdef UNTRUST
	if( pTos < pStack ){
		goto Abort;
	}
#endif
	if( (pTos->iFlags & MEMOBJ_OBJ) == 0 ){
		/* Force a 'stdClass()' cast */
		PH7_MemObjNanCoercionWarn(pTos,"object");
		PH7_MemObjToObject(pTos);
	}
	break;
/*
 * ERR_CTRL * * *
 *
 * Error control operator.
 */
case PH7_OP_UNSET_VAR: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpUnsetVar(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
case PH7_OP_ERR_CTRL:
	/*
	 * Error-control operator '@'. Emitted as a PAIR around the suppressed
	 * expression: iP1=1 opens the window (before the operand is evaluated),
	 * iP1=0 closes it (after). It was historically a no-op (ticket 1433-038),
	 * which went unnoticed only because the engine raised so few diagnostics;
	 * every warning/notice/deprecation the parity work added leaked straight
	 * through `@`. The window nests, and php 8 does NOT let '@' swallow
	 * fatals or exceptions — those unwind past the closing instruction, so
	 * the depth is reset on the exception path rather than decremented here.
	 */
	if( pInstr->iP1 ){
		PH7_VmErrSilenceOpen(pVm);
	}else if( pVm->nErrSilence > 0 ){
		PH7_VmErrSilenceUnwind(pVm,pVm->nErrSilence - 1);
	}else if( pVm->nErrSuppress > 0 ){
		pVm->nErrSuppress--;
	}
	break;
/*
 * IS_A * * *
 *
 * Pop the top two operands from the stack and check whether the first operand
 * is an object and is an instance of the second operand (which must be a string
 * holding a class name or an object).
 * Push TRUE on success. FALSE otherwise.
 */
case PH7_OP_IS_A:{
	ph7_value *pNos = &pTos[-1];
	sxi32 iRes = 0; /* assume false by default */
#ifdef UNTRUST
	if( pNos < pStack ){
		goto Abort;
	}
#endif
	/* php screens the CLASS operand before it looks at the subject: zend_fetch_class
	 * takes an object or a string and refuses everything else with
	 * `Class name must be a valid object or a string`, whatever is on the left --
	 * `5 instanceof $arr` and `$obj instanceof $arr` are the same Error. PHL answered
	 * FALSE for every one of them, so a typo'd or wrongly-typed class expression read
	 * as a clean "no" and the program carried on. The same refusal already guards `::`
	 * (VmExecOpMember) and now `new` (VmExecOpNew); this is the third door. */
	if( (pTos->iFlags & (MEMOBJ_STRING|MEMOBJ_OBJ)) == 0 ){
		VmPopOperand(&pTos,1);
		PH7_MemObjRelease(pTos);
		MemObjSetType(pTos,MEMOBJ_NULL);
		pTos->iFlags &= ~MEMOBJ_AUX_DEFERRED; /* a subject never read (below) */
		pTos->x.pOther = 0;
		pTos->nIdx = SXU32_HIGH;
		rc = VmThrowFromVm(&(*pVm),"Error","Class name must be a valid object or a string",
			sizeof("Class name must be a valid object or a string")-1);
		if( rc == SXERR_ABORT ){
			goto Abort;
		}
		PH7_THROW_ROUTE_MIDEXPR(rc)
	}
	if( pNos->iFlags & MEMOBJ_AUX_DEFERRED ){
		/* A plain-variable subject the compiler left unread: php's INSTANCEOF
		 * reads it here, once the class operand ran and passed the screen. */
		sxi32 rcSubj = PH7_VmResolveDeferredArgs(&(*pVm),pNos,pTos,0,0,0,0,1,0);
		PH7_DISPATCH_ENFORCE_RC(rcSubj)
	}
	if( pNos->iFlags& MEMOBJ_OBJ ){
		ph7_class_instance *pThis = (ph7_class_instance *)pNos->x.pOther;
		ph7_class *pClass = 0;
		/* Extract the target class */
		if( pTos->iFlags & MEMOBJ_OBJ ){
			/* Instance already loaded */
			pClass = ((ph7_class_instance *)pTos->x.pOther)->pClass;
		}else if( pTos->iFlags & MEMOBJ_STRING && SyBlobLength(&pTos->sBlob) > 0 ){
			/* self/static/parent, through the shared rail (PH7_VmResolveScopeName), and
			 * an ordinary name through the non-autoloading lookup (php never
			 * autoloads for instanceof; PH7_VmExtractClass here did).
			 *
			 * This handler open-coded the three keywords and answered `self` with the
			 * DECLARING class, which for a trait method is the TRAIT — and no object is
			 * ever an instance of a trait, so `$x instanceof self` inside a trait method
			 * was FALSE for every $x, including one of the very class that used it.
			 * php composes a trait into the class, so `self` there is the USING class
			 * (PH7_VmPeekSelfClass states the rule once, and `self::`/`__CLASS__`/
			 * `new self` all already asked it). The same silent false answered inside a
			 * CLOSURE declared in a trait method, whose stamped scope is the trait too.
			 *
			 * phpstan is where it showed: JustNullableTypeTrait::isSuperTypeOf() begins
			 * `if ($type instanceof self)`, and with that never taken the trait fell
			 * through to `$type->isSubTypeOf($this)` — a mutual recursion with
			 * IntegerRangeType::isSubTypeOf() that php terminates on the first line. */
			/* Only a WRITTEN keyword (iP1) is one: `$x instanceof $c` over
			 * `$c = 'self'` names a class nothing can be called, and answers false. */
			pClass = pInstr->iP1
				? PH7_VmResolveScopeName(&(*pVm),
					(const char *)SyBlobData(&pTos->sBlob),(sxu32)SyBlobLength(&pTos->sBlob))
				: PH7_VmLookupClass(&(*pVm),
					(const char *)SyBlobData(&pTos->sBlob),(sxu32)SyBlobLength(&pTos->sBlob));
		}
		if( pClass ){
			/* Perform the query */
			iRes = PH7_VmInstanceOf(pThis->pClass,pClass);
		}else if( pInstr->iP1 && (pTos->iFlags & MEMOBJ_STRING) ){
			/* a written self/static/parent with no class to name: php fetches the
			 * class for an object subject, and the fetch refuses */
			char zWhy[96];
			const char *zRefusal = PH7_VmScopeKeywordRefusal(&(*pVm),
				(const char *)SyBlobData(&pTos->sBlob),(sxu32)SyBlobLength(&pTos->sBlob),0,
				zWhy,(int)sizeof(zWhy));
			if( zRefusal ){
				VmPopOperand(&pTos,1);
				PH7_MemObjRelease(pTos);
				MemObjSetType(pTos,MEMOBJ_NULL);
				pTos->nIdx = SXU32_HIGH;
				rc = VmThrowFromVm(&(*pVm),"Error",zRefusal,(sxu32)SyStrlen(zRefusal));
				if( rc == SXERR_ABORT ){
					goto Abort;
				}
				PH7_THROW_ROUTE_MIDEXPR(rc)
			}
		}
	}
	/* Push result */
	VmPopOperand(&pTos,1);
	PH7_MemObjRelease(pTos);
	pTos->x.iVal = iRes;
	MemObjSetType(pTos,MEMOBJ_BOOL);
	break;
				 }

/*
 * LOADC P1 P2 *
 *
 * Load a constant [i.e: PHP_EOL,PHP_OS,__TIME__,...] indexed at P2 in the constant pool.
 * If P1 is set,then this constant is candidate for expansion via user installable callbacks.
 */
case PH7_OP_LOADC: {
	ph7_value *pObj;
	/* Reserve a room */
	pTos++;
	if( pInstr->iP1 & PH7_LOADC_NOKEY ){
		/* Absent array-literal key: mark it so LOAD_MAP auto-indexes without a diagnostic */
		MemObjSetType(pTos,MEMOBJ_NULL);
		SyBlobReset(&pTos->sBlob);
		pTos->iFlags |= MEMOBJ_AUX_NOKEY;
		pTos->nIdx = SXU32_HIGH;
		break;
	}
	if( pInstr->iP1 & PH7_LOADC_CLASSMAGIC ){
		/* a trait's __CLASS__: the class using it, as this runs */
		MemObjSetType(pTos,MEMOBJ_NULL);
		SyBlobReset(&pTos->sBlob);
		PH7_VmClassMagicValue(&(*pVm),pTos);
		pTos->nIdx = SXU32_HIGH;
		break;
	}
	if( (pObj = (ph7_value *)SySetAt(&pVm->aLitObj,pInstr->iP2)) != 0 ){
		if( (pInstr->iP1 & PH7_LOADC_EXPAND) && SyBlobLength(&pObj->sBlob) <= 64 ){
			SyHashEntry *pEntry;
			/* The name php looks up FIRST for an unqualified constant is decided at
			 * COMPILE time and travels in p3: a `use const` import's FQN, or
			 * `current-namespace\NAME`. Absent (global scope, or an already-qualified
			 * literal), the bare literal is the only name there is. Resolving it here
			 * rather than against the RUNTIME namespace is what makes a function keep
			 * its own namespace when it is called from another one, and what lets a
			 * namespaced constant shadow a global one of the same short name. */
			const char *zCand = (const char *)pInstr->p3;
			const char *zLit = (const char *)SyBlobData(&pObj->sBlob);
			sxu32 nLit = (sxu32)SyBlobLength(&pObj->sBlob);
			/* Both names are fixed by the instruction, so which one wins and what it
			 * resolves to can only change when hConstant does. A site that has already
			 * answered under the current generation answers again without hashing
			 * either -- see PH7_VmConstSiteAnswer for what that was costing. */
			pEntry = PH7_VmConstSiteAnswer(&(*pVm),pInstr);
			if( pEntry == 0 ){
				if( zCand ){
					pEntry = PH7_VmConstantFetch(&(*pVm),zCand,SyStrlen(zCand),1);
				}
				/* The GLOBAL step — skipped when the candidate came from an import,
				 * which php resolves without any fallback. */
				if( pEntry == 0 && (pInstr->iP1 & PH7_LOADC_NOGLOBAL) == 0 ){
					pEntry = PH7_VmConstantFetch(&(*pVm),zLit,nLit,1);
				}
				PH7_VmConstSiteRecord(&(*pVm),pInstr,pEntry);
			}
			if( pEntry ){
				ph7_constant *pCons = (ph7_constant *)pEntry->pUserData;
				/* Set a NULL default value */
				MemObjSetType(pTos,MEMOBJ_NULL);
				SyBlobReset(&pTos->sBlob);
				/* Invoke the callback and deal with the expanded value */
				VmExpandConstantWithNotice(&(*pVm),pCons,pTos);
				/* Mark as constant */
				pTos->nIdx = SXU32_HIGH;
				break;
			}
			{
				/*
				 * php 8 has no bare-word fallback: an unresolved constant is a catchable
				 * Error, not its own name as a string. PH7 answered "X" for an unknown
				 * X, so a typo — or a constant php REMOVED, like ASSERT_QUIET_EVAL —
				 * silently became a string and flowed on. php names the name it looked
				 * for FIRST, so the message reports the candidate when there was one
				 * ("Undefined constant \"B\NOPE\"" inside `namespace B;`).
				 *
				 * Routed through PH7_THROW_ROUTE_MIDEXPR: OP_LOADC is not a call
				 * boundary, so neither a bare `break` nor `goto Exception` is correct
				 * here (see the macro).
				 */
				SyBlob sMsg;
				SyBlobInit(&sMsg,&pVm->sAllocator);
				if( zCand ){
					SyBlobFormat(&sMsg,"Undefined constant \"%s\"",zCand);
				}else{
					SyBlobFormat(&sMsg,"Undefined constant \"%.*s\"",nLit,zLit);
				}
				MemObjSetType(pTos,MEMOBJ_NULL);
				SyBlobReset(&pTos->sBlob);
				pTos->nIdx = SXU32_HIGH;
				rc = VmThrowFromVm(&(*pVm),"Error",(const char *)SyBlobData(&sMsg),
					SyBlobLength(&sMsg));
				SyBlobRelease(&sMsg);
				if( rc == SXERR_ABORT ){
					goto Abort;
				}
				PH7_THROW_ROUTE_MIDEXPR(rc)
			}
		}
		PH7_MemObjLoad(pObj,pTos);
	}else{
		/* Set a NULL value */
		MemObjSetType(pTos,MEMOBJ_NULL);
	}
	/* Mark as constant */
	pTos->nIdx = SXU32_HIGH;
	break;
				  }
/*
 * LOAD: P1 * P3
 *
 * Load a variable where it's name is taken from the top of the stack or
 * from the P3 operand.
 * If P1 is set,then perform a lookup only.In other words do not create
 * the variable if non existent and push the NULL constant instead.
 */
case PH7_OP_LOAD:{
	ph7_value *pObj;
	SyString sName;
	if( pInstr->p3 == 0 ){
		/* Take the variable name from the top of the stack */
#ifdef UNTRUST
		if( pTos < pStack ){
			goto Abort;
		}
#endif
		/* Force a string cast — variable-variable name $$arr (user-visible) */
		{
			sxi32 rcSv = PH7_MemObjToStringUV(pTos);
			PH7_DISPATCH_TOSTRING_RC(rcSv)
		}
		if( pTos->sBlob.nFlags & SXBLOB_RDONLY ){
			/* The name only BORROWS the bytes of the variable it was read from, and
			 * the warning a read-modify-write raises (`$$x++` on an undefined one)
			 * runs a handler that can assign that very variable: own them first. */
			SyBlobMakePrivate(&pTos->sBlob);
		}
		SyStringInitFromBuf(&sName,SyBlobData(&pTos->sBlob),SyBlobLength(&pTos->sBlob));
		if( pInstr->iP1 == 0 && sName.nByte == sizeof("this")-1
		 && SyMemcmp(sName.zString,"this",sizeof("this")-1) == 0
		 && ( VmMemberNextIsWrite(pInstr + 1)
		   || (pInstr + 1)->iOp == PH7_OP_STORE_IDX || (pInstr + 1)->iOp == PH7_OP_STORE_IDX_REF
		   || (pInstr + 1)->iOp == PH7_OP_STORE_REF ) ){
			/* A variable-variable fetched to be WRITTEN (`$$n .= 'x'`, `$$n[] = 1`,
			 * `$$n++`, a reference target) that names `this`: php's BP_VAR_W fetch
			 * refuses it outright. */
			PH7_MemObjRelease(pTos);
			MemObjSetType(pTos,MEMOBJ_NULL);
			pTos->nIdx = SXU32_HIGH;
			rc = VmThrowFromVm(&(*pVm),"Error","Cannot re-assign $this",
				sizeof("Cannot re-assign $this")-1);
			if( rc == SXERR_ABORT ){
				goto Abort;
			}
			PH7_THROW_ROUTE_MIDEXPR(rc)
		}
	}else{
		if( pInstr->nAux == 0 ){
			/* Measured once: the name is a compile-time buffer that never changes.
			 * VmNumberLocals fills this in for a body it walks; this is the door for
			 * one it does not (an include, an eval, a mini-program). */
			pInstr->nAux = (sxu32)SyStrlen((const char *)pInstr->p3);
		}
		SyStringInitFromBuf(&sName,pInstr->p3,pInstr->nAux);
		/* Reserve a room for the target object */
		pTos++;
		if( pInstr->iP2 == 5 ){
			/* An operand php's frameless instruction reads itself, at the call, after
			 * the arguments that follow it ran: leave it unread whether or not the
			 * variable exists yet, for PH7_VmResolveDeferredArgs to read then. */
			MemObjSetType(pTos,MEMOBJ_NULL);
			pTos->nIdx = SXU32_HIGH;
			pTos->iFlags |= MEMOBJ_AUX_DEFERRED;
			pTos->x.pOther = pInstr->p3;
			break;
		}
	}
	{
	/* A name the compiler put in the instruction has a NUMBER in this body, so the
	 * frame answers it out of an array (PH7_VmExtractVarSlot); a variable-variable's
	 * name is a string on the stack and gets the plain door. */
	int bThis = ( sName.nByte == sizeof("this")-1
	           && SyMemcmp(sName.zString,"this",sizeof("this")-1) == 0
	           && pInstr->iP2 != 1 /* isset()/empty() ask a QUESTION -- see below */
	           && pInstr->p3 != 0  /* a variable-variable naming `this` is an ordinary
	                                * symbol-table lookup in php: undefined (a warning)
	                                * in a function, the receiver in a method */ );
	if( bThis || pInstr->iP2 == 2 ){
		/* One PEEK (no create) answers both questions below -- `$this` in a frame
		 * with no receiver, and php's read-before-write warning -- where two
		 * separate lookups used to ask the same table the same thing twice for
		 * every `$this` in every method body. */
		ph7_value *pPeek = pInstr->p3
			? PH7_VmExtractVarSlot(&(*pVm),&sName,FALSE,pInstr->nSite,aInstr)
			: VmExtractMemObj(&(*pVm),&sName,FALSE,FALSE);
		if( pPeek == 0 ){
			if( bThis ){
				/* `$this` is not a variable: a frame with no receiver answers a READ
				 * of it with php's catchable Error, not the undefined-variable
				 * warning and a NULL. The null was the hazard -- `$this->m()` in a
				 * plain function became "Call to a member function m() on null",
				 * `var_dump($this)` printed NULL, and `f($this)` passed one on --
				 * each a wrong ANSWER a few frames from the mistake. Asked BEFORE the
				 * extract so the vivifying contexts (`$this ?? 'd'`, which php throws
				 * for even though it swallows an ordinary undefined variable) reach it
				 * too; `isset($this)`/`empty($this)` are php's one exemption, and they
				 * answer false/true in silence. */
				rc = VmThrowFromVm(&(*pVm),"Error","Using $this when not in object context",
					sizeof("Using $this when not in object context")-1);
				if( rc == SXERR_ABORT ){
					goto Abort;
				}
				PH7_THROW_ROUTE_MIDEXPR(rc)
			}else{
				/* Read-modify-write target (`$x++`, `$x .= 'a'`): php reads the
				 * variable before writing, so it warns when it does not exist and
				 * THEN seeds it. The load below still creates the slot the operator
				 * needs. A plain `=` never gets here -- it writes without reading,
				 * and stays silent, as php does. */
				VmOwnBorrowedOperands(&(*pVm),pStack,pTos);
				VmErrorFormat(&(*pVm),PH7_CTX_WARNING,PH7_VmUndefinedVarFmt(&(*pVm),&sName),&sName);
			}
		}
	}
	/* Extract the requested memory object */
	pObj = pInstr->p3
		? PH7_VmExtractVarSlot(&(*pVm),&sName,pInstr->iP1 != 1,pInstr->nSite,aInstr)
		: VmExtractMemObj(&(*pVm),&sName,TRUE,pInstr->iP1 != 1);
	}
	if( pObj == 0 ){
		if( pInstr->iP1 ){
			/* Reading a variable that does not exist. php raises E_WARNING
			 * "Undefined variable $x" and evaluates it as NULL; PHL used to
			 * yield NULL silently, which hid typo'd names. iP2 marks the reads
			 * that must stay quiet (isset/empty — see PH7_CompileVariable);
			 * vivifying contexts never get here because they pass iP1 = 0. */
			const char *zDeferName = (const char *)pInstr->p3;
			if( pInstr->iP2 == 0 && pInstr->p3 != 0 && VmLoadFeedsStore(&pInstr[1]) ){
				/* `$x = $u`, `$o->p = $u`, `C::$s = $u`: php's assignment reads the
				 * value itself, and an error handler that throws on its warning does
				 * not stop the store -- the target becomes NULL, then the exception
				 * leaves. Hold it back for the STORE (and, until then, call no user
				 * code: php calls none while an exception is pending). */
				sxi32 nBrcIn = pVm->nBoundaryRc;
				sxu32 nFenceIn = pVm->nThrowFence;
				ph7_class_instance *pExcIn = pVm->pFencedExc;
				VmOwnBorrowedOperands(&(*pVm),pStack,pTos);
				pVm->pFencedExc = 0;
				pVm->nThrowFence = SySetUsed(&pVm->aException) + 1;
				VmErrorFormat(&(*pVm),PH7_CTX_WARNING,PH7_VmUndefinedVarFmt(&(*pVm),&sName),&sName);
				pVm->nThrowFence = nFenceIn;
				if( pVm->pFencedExc ){
					if( pVm->nBoundaryRc == PH7_ABORT && nBrcIn != PH7_ABORT ){
						PH7_ClassInstanceUnref(pVm->pFencedExc);
					}else{
						pVm->nBoundaryRc = nBrcIn; /* nothing was caught in place */
						if( pVm->pHeldStoreExc ){
							PH7_ClassInstanceUnref(pVm->pHeldStoreExc);
						}
						pVm->pHeldStoreExc = pVm->pFencedExc;
					}
				}
				pVm->pFencedExc = pExcIn;
			}else if( pInstr->iP2 == 0 || pInstr->iP2 == 7 ){
				VmOwnBorrowedOperands(&(*pVm),pStack,pTos);
				VmErrorFormat(&(*pVm),PH7_CTX_WARNING,PH7_VmUndefinedVarFmt(&(*pVm),&sName),&sName);
			}
			if( pInstr->iP2 == 3 && zDeferName == 0 ){
				/* a variable-variable's name lives in the value released below */
				zDeferName = PH7_VmInternName(&(*pVm),sName.zString,sName.nByte);
			}
			/* Variable not found,load NULL */
			if( !pInstr->p3 ){
				PH7_MemObjRelease(pTos);
			}else{
				MemObjSetType(pTos,MEMOBJ_NULL);
			}
			pTos->nIdx = SXU32_HIGH; /* Mark as constant */
			if( pInstr->iP2 == 7 ){
				/* An array literal's key variable: php's insert keys an undefined
				 * one as "" -- the warning above, and no null-offset deprecation. */
				SyBlobReset(&pTos->sBlob);
				MemObjSetType(pTos,MEMOBJ_STRING);
			}
			if( pInstr->iP2 == 3 ){
				/* D1 deferred call argument: the variable does not exist, but we do not
				 * know yet whether the callee wants it by-ref (materialize + bind) or
				 * by-value (warn + pass NULL). Tag the slot and stash the variable name
				 * (a VM-lifetime bytecode string, nothing to free) so OP_CALL's
				 * PH7_VmResolveDeferredArgs can decide once the callee is resolved. */
				pTos->iFlags |= MEMOBJ_AUX_DEFERRED;
				pTos->x.pOther = (void *)zDeferName;
			}
			break;
		}else{
			/* Fatal error */
			VmErrorFormat(&(*pVm),PH7_CTX_ERR,"Fatal, PH7 engine is running out of memory while loading variable '%z'",&sName);
			goto Abort;
		}
	}
	/* Load variable contents */
	PH7_MemObjLoad(pObj,pTos);
	pTos->nIdx = pObj->nIdx;
	break;
				   }
/*
 * LOAD_MAP P1 * *
 *
 * Allocate a new empty hashmap (array in the PHP jargon) and push it on the stack.
 * If the P1 operand is greater than zero then pop P1 elements from the
 * stack and insert them (key => value pair) in the new hashmap.
 */
case PH7_OP_LOAD_MAP: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpLoadMap(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/*
 * LOAD_LIST: P1 * *
 *
 * Assign hashmap entries values to the top P1 entries.
 * This is the VM implementation of the list() PHP construct.
 * Caveats:
 *  This implementation support only a single nesting level.
 */
case PH7_OP_LOAD_LIST: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpLoadList(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/*
 * LOAD_IDX: P1 P2 *
 *
 * Load a hasmap entry where it's index (either numeric or string) is taken
 * from the stack.
 * If the index does not refer to a valid element,then push the NULL constant
 * instead.
 */
case PH7_OP_LOAD_IDX: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpLoadIdx(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/*
 * LOAD_CLOSURE * * P3
 *
 * Set-up closure environment described by the P3 oeprand and push the closure
 * name in the stack.
 */
case PH7_OP_LOAD_CLOSURE: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpLoadClosure(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/*
 * LOAD_FCC P1 * *
 *
 * First-class callable: wrap the callee in a Closure object instead of calling it.
 *  P1 == 1: a plain function/host callable — its NAME string is already on the TOS
 *           (from the callee's OP_LOADC). Replace it in place with a Closure whose
 *           $__fn is that name; the existing string-callable dispatch resolves it.
 *           (OOM degrades to leaving the name string on the stack — still callable.)
 *  P1 == 2: a method/static callee — the stack is [ target (pTos[-1]), real-method-name
 *           (pTos) ] (the OP_MEMBER was popped at compile time). An object target binds
 *           $this (scope = its class); a class-name-string target is a static callable
 *           (scope = that class, self/parent/static resolved now). (OOM degrades to NULL —
 *           the popped target leaves no name string to keep.)
 */
case PH7_OP_LOAD_FCC:{
	if( pInstr->iP1 == 1 ){
		/* Plain-callee FCC: TOS holds the callee value. An existing Closure (`$closure(...)`)
		 * is idempotent (left unchanged, matching PHP). Any other validated callable VALUE —
		 * a function-NAME string (the common case, from the callee's OP_LOADC), a [target,
		 * method] array callable, or an __invoke object via `($expr)(...)` — is normalized to a
		 * fresh Closure (PHP always yields a Closure). A non-callable value is left as-is
		 * (graceful degradation), and so is the original on OOM — still whatever it was. */
		ph7_class_instance *pCloObj;
		sxi32 nFccBrc;
		const void *pFccRes;
		if( VmValueIsClosure(pVm, pTos) ){
			break;
		}
		/* php's global fallback for an UNQUALIFIED function name written inside a
		 * namespace: the current namespace first, the global one after. The compiler
		 * qualified this name and marks the instruction (iP2==1) when it did, so the
		 * fallback happens here — the OP_CALL path does the same thing from its arg map,
		 * which an FCC has none of. `strlen(...)` in a namespaced file was
		 * `Call to undefined function A\B\strlen()`, a fatal on ordinary php. */
		if( pInstr->iP2 == 1 && (pTos->iFlags & MEMOBJ_STRING)
			&& !PH7_VmIsCallable(pVm,pTos,TRUE) ){
			const char *zFccName = (const char *)SyBlobData(&pTos->sBlob);
			sxu32 nFccName = SyBlobLength(&pTos->sBlob);
			const char *zFccShort = zFccName;
			sxu32 iFccPos;
			for( iFccPos = 0 ; iFccPos < nFccName ; ++iFccPos ){
				if( zFccName[iFccPos] == '\\' ){
					zFccShort = &zFccName[iFccPos + 1];
				}
			}
			if( zFccShort != zFccName ){
				ph7_value sFccShort;
				PH7_MemObjInit(pVm,&sFccShort);
				PH7_MemObjStringAppend(&sFccShort,zFccShort,
					(sxu32)(nFccName - (sxu32)(zFccShort - zFccName)));
				if( PH7_VmIsCallable(pVm,&sFccShort,TRUE) ){
					PH7_MemObjStore(&sFccShort,pTos);
				}
				PH7_MemObjRelease(&sFccShort);
			}
		}
		/* The array shape's class lookup can run an autoloader that throws; php propagates
		 * THAT exception and never reports the callable bad, exactly as at the OP_CALL sites. */
		nFccBrc = pVm->nBoundaryRc;
		pFccRes = (const void *)pVm->pResumeFrame;
		pCloObj = VmFccWrapValue(pVm, pTos, FALSE);
		if( pCloObj ){
			pCloObj->iFlags |= VM_INSTANCE_FCC_SYNTAX;
			PH7_MemObjRelease(pTos);
			/* The fresh instance's own reference is this stack slot's (see OP_LOAD_CLOSURE) */
			pTos->x.pOther = pCloObj;
			MemObjSetType(pTos, MEMOBJ_OBJ);
		}else{
			/* php refuses a non-callable HERE, with the direct dispatch's own wording — the
			 * `(...)` does not make a bad callable acceptable, it just defers the call. */
			char zFccMsg[192];
			const char *zFccBad = VmFccValueError(&(*pVm),pTos,zFccMsg,sizeof(zFccMsg));
			int bFccRaised = PH7_VmClassLookupRaised(&(*pVm),nFccBrc,pFccRes);
			if( zFccBad || bFccRaised ){
				sxi32 rcFcc;
				PH7_MemObjRelease(pTos);
				MemObjSetType(pTos,MEMOBJ_NULL);
				pTos->nIdx = SXU32_HIGH;
				if( bFccRaised ){
					rcFcc = pVm->nBoundaryRc;
					pVm->nBoundaryRc = 0;
					if( rcFcc == PH7_ABORT ){ goto Abort; }
					rc = PH7_EXCEPTION;
					PH7_THROW_ROUTE_MIDEXPR(rc)
				}
				rcFcc = VmThrowFromVm(&(*pVm),"Error",zFccBad,(sxu32)SyStrlen(zFccBad));
				if( rcFcc == SXERR_ABORT ){ goto Abort; }
				rc = rcFcc;
				PH7_THROW_ROUTE_MIDEXPR(rc)
			}
		}
	}else{
		/* iP1 == 2: method/static. Stack is [ target (pTos[-1]), real-method-name (pTos) ]
		 * left standing by the popped OP_MEMBER. An object target binds $this (scope = its
		 * class); a class-name string target is a static callable (scope = that class). */
		ph7_value *pTarget = &pTos[-1];
		SyString sName;
		ph7_class_instance *pCloObj;
		ph7_class *pFccCls = 0;
		ph7_class_instance *pFccRecv = 0;
		const char *zFccErr = 0;
		char zFccMsg[192];
		SyStringInitFromBuf(&sName, SyBlobData(&pTos->sBlob), SyBlobLength(&pTos->sBlob));
		if( pInstr->bRefSrc == 1 && (pTarget->iFlags & MEMOBJ_OBJ) == 0 ){
			/* `$o->m(...)` resolves the method at CREATION: on anything but an object it
			 * is php's call Error, raised here (a string receiver is no class name) */
			SyBlob sNotObj;
			sxi32 rcNotObj;
			SyBlobInit(&sNotObj,&pVm->sAllocator);
			SyBlobFormat(&sNotObj,"Call to a member function %z() on %s",&sName,VmArithValueName(pTarget));
			VmPopOperand(&pTos,1);       /* the method name */
			PH7_MemObjRelease(pTos);     /* the target slot becomes the NULL result */
			MemObjSetType(pTos,MEMOBJ_NULL);
			pTos->nIdx = SXU32_HIGH;
			rcNotObj = VmThrowFromVm(&(*pVm),"Error",(const char *)SyBlobData(&sNotObj),SyBlobLength(&sNotObj));
			SyBlobRelease(&sNotObj);
			if( rcNotObj == SXERR_ABORT ){ goto Abort; }
			rc = rcNotObj;
			PH7_THROW_ROUTE_MIDEXPR(rc)
		}
		if( pTarget->iFlags & MEMOBJ_OBJ ){
			ph7_class_instance *pFwdIn = 0;
			ph7_class_method *pFwdMeth = 0;
			pFccRecv = (ph7_class_instance *)pTarget->x.pOther;
			pFccCls = pFccRecv->pClass;
			if( PH7_ClassExtractMethod(pFccCls,SyStringData(&sName),SyStringLength(&sName)) == 0
			 && PH7_ClassExtractMethod(pFccCls,"__call",sizeof("__call")-1) == 0
			 && PH7_SplOuterForward(&(*pVm),pFccRecv,&sName,&pFwdIn,&pFwdMeth) ){
				/* a dual iterator's get_method: the inner iterator's method, bound to it */
				pFccRecv = pFwdIn;
				pFccCls = pFwdIn->pClass;
			}
			if( PH7_VmIsIncompleteClass(&(*pVm),pFccCls) ){
				/* `$inc->m(...)` resolves the method at CREATION, so php's
				 * incomplete-object call Error is raised here, not at a later
				 * invocation. */
				SyBlob sIncErr;
				sxi32 rcInc;
				SyBlobInit(&sIncErr,&pVm->sAllocator);
				PH7_VmIncompleteMsg(&(*pVm),pFccRecv,"call a method",&sIncErr);
				VmPopOperand(&pTos,1);       /* the method name */
				PH7_MemObjRelease(pTos);     /* the target slot becomes the NULL result */
				MemObjSetType(pTos,MEMOBJ_NULL);
				pTos->nIdx = SXU32_HIGH;
				rcInc = VmThrowFromVm(&(*pVm),"Error",(const char *)SyBlobData(&sIncErr),
					SyBlobLength(&sIncErr));
				SyBlobRelease(&sIncErr);
				if( rcInc == SXERR_ABORT ){ goto Abort; }
				rc = rcInc;
				PH7_THROW_ROUTE_MIDEXPR(rc)
			}
		}else if( pTarget->iFlags & MEMOBJ_STRING ){
			/* Static `T::m(...)`: resolve T (incl. a WRITTEN self/static/parent) to the
			 * real class now, so the closure binds the concrete scope (matching PHP). */
			pFccCls = pInstr->bDiscard ? VmFccResolveScope(pVm, pTarget)
				: PH7_VmExtractClass(&(*pVm),(const char *)SyBlobData(&pTarget->sBlob),
					(sxu32)SyBlobLength(&pTarget->sBlob),FALSE,0);
		}
		if( pTarget->iFlags & (MEMOBJ_OBJ|MEMOBJ_STRING) ){
			/* php resolves the member HERE, through the same lookup the call would use:
			 * every refusal a call would raise is raised at CREATION, and a non-static
			 * method named through a class binds the calling frame's own $this. */
			ph7_class_instance *pRecvOut = 0;
			if( pInstr->iP2 == 2 && pFccCls ){
				/* A LITERAL `X::__construct(...)`: the class's constructor, as for the call
				 * (vm_ops_oo.c) -- not a method lookup. */
				zFccErr = VmFccCtorError(&(*pVm),pFccCls,&pRecvOut,zFccMsg,sizeof(zFccMsg));
			}else if( pFccCls == 0 && pInstr->bDiscard
			       && PH7_VmScopeKeywordRefusal(&(*pVm),(const char *)SyBlobData(&pTarget->sBlob),
			             SyBlobLength(&pTarget->sBlob),FALSE,zFccMsg,sizeof(zFccMsg)) ){
				/* a WRITTEN `static::m(...)` with no class scope is php's "Cannot
				 * access"; one held in a variable is a class name, not found */
				zFccErr = zFccMsg;
			}else{
				zFccErr = VmFccMemberError(&(*pVm),pFccCls,
					(const char *)SyBlobData(&pTarget->sBlob),SyBlobLength(&pTarget->sBlob),
					SyStringData(&sName),SyStringLength(&sName),
					(pTarget->iFlags & MEMOBJ_OBJ) ? FALSE : TRUE,
					&pRecvOut,zFccMsg,sizeof(zFccMsg));
			}
			if( pRecvOut ){
				pFccRecv = pRecvOut; /* the receiver php binds into a `C::m(...)` callable */
			}else if( zFccErr == 0 && pInstr->bRefSrc == 2 && pFccCls && pInstr->iP2 != 2
			 && (pTarget->iFlags & MEMOBJ_STRING) ){
				/* In a constant expression php makes the callable from the method it
				 * resolves and nothing else: a name only __callStatic answers is
				 * refused there */
				ph7_class_method *pFccM = PH7_ClassExtractMethod(pFccCls,
					SyStringData(&sName),SyStringLength(&sName));
				if( pFccM == 0 || (pFccM->iProtection != PH7_CLASS_PROT_PUBLIC
				 && !PH7_VmClassMemberAccess(&(*pVm),PH7_VmMethodScopeName(&(*pVm),pFccCls,pFccM),
					&pFccM->sFunc.sName,pFccM->iProtection,FALSE)) ){
					zFccErr = "Creating a callable for the magic __callStatic() method is not "
						"supported in constant expressions";
				}
			}
		}
		if( zFccErr ){
			sxi32 rcFcc;
			VmPopOperand(&pTos,1);       /* the method name */
			PH7_MemObjRelease(pTos);     /* the target slot becomes the NULL result */
			MemObjSetType(pTos,MEMOBJ_NULL);
			pTos->nIdx = SXU32_HIGH;
			rcFcc = VmThrowFromVm(&(*pVm),"Error",zFccErr,(sxu32)SyStrlen(zFccErr));
			if( rcFcc == SXERR_ABORT ){ goto Abort; }
			rc = rcFcc;
			PH7_THROW_ROUTE_MIDEXPR(rc)
		}
		if( pFccCls == 0 ){
			pCloObj = 0;
		}else if( pFccRecv ){
			/* The scope is the class the member was RESOLVED in, which for `parent::m(...)`
			 * or `A::m(...)` is not the receiver's: php keeps that function, and the unwrap
			 * reads this to call it rather than the receiver's override (VmClosureUnwrap). */
			pCloObj = VmCreateClosure(pVm, &sName, pFccRecv, &pFccCls->sName);
		}else{
			pCloObj = VmCreateClosure(pVm, &sName, 0, &pFccCls->sName);
			if( pCloObj && (pTarget->iFlags & MEMOBJ_STRING) ){
				VmFccForwardCalled(&(*pVm),pCloObj,pFccCls,pTarget,&sName);
			}
		}
		if( pCloObj ){
			/* `$o->m(...)` / `C::m(...)` names a METHOD, whatever the class turns out to
			 * declare: the unwrap must not go looking for a FUNCTION of that name, and a
			 * name the class answers only through __call is still a method call. */
			pCloObj->iFlags |= VM_INSTANCE_FCC_METHOD|VM_INSTANCE_FCC_SYNTAX;
			/* The screen above already ran, HERE, where php runs it — so record that this
			 * closure's callee is settled and the invocation must not re-decide it. A name
			 * that resolved to the catch-all instead keeps routing there. */
			if( PH7_VmFccMethodIsDirect(&(*pVm),pFccCls,SyStringData(&sName),SyStringLength(&sName)) ){
				pCloObj->iFlags |= VM_INSTANCE_FCC_SCREENED;
			}
		}
		/* Pop the method name and the target, push the Closure. */
		PH7_MemObjRelease(pTos);
		pTos--;
		PH7_MemObjRelease(pTos);
		if( pCloObj ){
			/* The fresh instance's own reference is this stack slot's (see OP_LOAD_CLOSURE) */
			pTos->x.pOther = pCloObj;
			MemObjSetType(pTos, MEMOBJ_OBJ);
		}else{
			pTos->nIdx = SXU32_HIGH; /* OOM: NULL */
		}
	}
	break;
					 }
/*
 * STORE * P2 P3
 *
 * Perform a store (Assignment) operation.
 */
/* The value's warning threw (OP_LOAD, VmLoadFeedsStore): raise it now the store is done */
#define PH7_RAISE_HELD_STORE_EXC() \
	if( pVm->pHeldStoreExc ){ \
		ph7_class_instance *_pHeldX = pVm->pHeldStoreExc; \
		pVm->pHeldStoreExc = 0; \
		rc = PH7_VmThrowHeldInstance(&(*pVm),_pHeldX); \
		if( rc == SXERR_ABORT ){ \
			goto Abort; \
		} \
		PH7_THROW_ROUTE_MIDEXPR(rc) \
	}
case PH7_OP_STORE: {
	ph7_value *pObj;
	SyString sName;
#ifdef UNTRUST
	if( pTos < pStack ){
		goto Abort;
	}
#endif
	if( pInstr->iP2 ){
		sxu32 nIdx;
		sxi32 rcT;
		/* Member store operation */
		nIdx = pTos->nIdx;
		VmPopOperand(&pTos,1);
		if( pVm->pMagicSetThis ){
			/* Pending __set (band A #3b): the preceding OP_MEMBER detected a plain
			 * store to a missing/inaccessible property on a class declaring __set.
			 * Dispatch __set($name, $value) with the rvalue (pTos), which stays on
			 * the stack as the assignment expression's result — php's semantics
			 * (no property is created; a throw rides the boundary rail). */
			ph7_class_instance *pSetThis = pVm->pMagicSetThis;
			SyString sSetName;
			pVm->pMagicSetThis = 0;
			SyStringInitFromBuf(&sSetName,SyBlobData(&pVm->sMagicSetName),SyBlobLength(&pVm->sMagicSetName));
			if( pVm->pHeldStoreExc == 0 ){ /* (php calls no __set with one pending) */
				VmMagicSetDispatch(&(*pVm),pSetThis,&sSetName,pTos);
			}
			PH7_ClassInstanceUnref(pSetThis);
			SyBlobReset(&pVm->sMagicSetName);
			PH7_RAISE_HELD_STORE_EXC()
			break;
		}
		if( pVm->pHookSetThis ){
			/* Pending property-hook set (PHP 8.4): the preceding OP_MEMBER found a
			 * plain store to a hooked property. Dispatch __phl_hook_set_NAME with
			 * the rvalue (which stays on the stack as the assignment expression's
			 * result). A property with
			 * only a get hook is php's catchable "is read-only" Error. */
			ph7_class_instance *pHThis = pVm->pHookSetThis;
			ph7_class_attr *pHAttr = pVm->pHookSetAttr;
			sxi32 rcHs;
			pVm->pHookSetThis = 0;
			pVm->pHookSetAttr = 0;
			rcHs = pVm->pHeldStoreExc ? SXRET_OK /* (no hook with one pending) */
				: VmHookSetDispatch(&(*pVm),pHThis,pHAttr,pTos);
			PH7_ClassInstanceUnref(pHThis);
			if( rcHs == PH7_ABORT ){
				goto Abort;
			}
			PH7_RAISE_HELD_STORE_EXC()
			break;
		}
		if( nIdx == SXU32_HIGH ){
			/* No slot behind the property: the receiver is a TEMPORARY nothing else
			 * holds (`mk()->p = 5` on a freshly built object, `(new A)->p` where the
			 * compile-time screen lets it through). php performs the write on the
			 * doomed object and says nothing — the object is gone at the end of the
			 * statement, so the store is unobservable either way. PHL announced it
			 * with `Cannot perform assignment on a constant class attribute,PH7 is
			 * loading NULL`, a diagnostic php has no equivalent of. Every case that
			 * IS a refusal — a class constant, a hooked or handler-backed property —
			 * is decided before this point now. */
			pTos->nIdx = SXU32_HIGH;
		}else{
			/* Enforce typed property declaration if any. May coerce the
			 * incoming value in place (weak mode) or throw TypeError. */
			if( pVm->pHeldStoreExc ){
				/* the value's warning threw: php refuses a NULL the type does not
				 * take without a TypeError of its own -- the property keeps its
				 * value and the held exception leaves */
				ph7_class_instance *pHeldT = pVm->pHeldStoreExc;
				sxu32 nFenceIn = pVm->nThrowFence;
				ph7_class_instance *pExcIn = pVm->pFencedExc;
				sxi32 nBrcIn = pVm->nBoundaryRc;
				pVm->pHeldStoreExc = 0;
				pVm->pFencedExc = 0;
				pVm->nThrowFence = SySetUsed(&pVm->aException) + 1;
				rcT = VmEnforcePropertyTypeOnStore(&(*pVm),nIdx,pTos,0);
				pVm->nThrowFence = nFenceIn;
				if( pVm->pFencedExc ){
					PH7_ClassInstanceUnref(pVm->pFencedExc);
					pVm->nBoundaryRc = nBrcIn;
				}
				pVm->pFencedExc = pExcIn;
				pVm->pHeldStoreExc = pHeldT;
				if( rcT == PH7_ABORT ){
					goto Abort;
				}
				if( rcT != SXRET_OK ){
					PH7_RAISE_HELD_STORE_EXC()
					break;
				}
			}else{
				rcT = VmEnforcePropertyTypeOnStore(&(*pVm),nIdx,pTos,0);
			}
			if( rcT == PH7_ABORT ){
				goto Abort;
			}
			if( rcT == PH7_EXCEPTION ){
				/* TypeError was thrown. Pop the rejected rvalue and hand
				 * control to the nearest catch block if any (draining any
				 * abandoned outer-expression operands to the try's base),
				 * otherwise propagate out of the VM loop. */
				VmPopOperand(&pTos,1);
				{
					sxi32 iRp;
					if( VmRecordedResume(pVm,&iRp,sState.pEntryFrame,aInstr) ){
						PH7_RESUME_DRAIN()
						pc = iRp;
						break;
					}
				}
				goto Exception;
			}
			/* Point to the desired memory object */
			pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nIdx);
			if( pObj ){
				/* Perform the store operation */
				PH7_MemObjStore(pTos,pObj);
			}
		}
		PH7_RAISE_HELD_STORE_EXC()
		break;
	}else if( pInstr->p3 == 0 ){
		/* Take the variable name from the next on the stack (user-visible: a
		 * variable-variable NAME $$arr warns on an array) */
		{
			sxi32 rcSv = PH7_MemObjToStringUV(pTos);
			PH7_DISPATCH_TOSTRING_RC(rcSv)
		}
		SyStringInitFromBuf(&sName,SyBlobData(&pTos->sBlob),SyBlobLength(&pTos->sBlob));
		pTos--;
#ifdef UNTRUST
		if( pTos < pStack  ){
			goto Abort;
		}
#endif
		if( sName.nByte == sizeof("this")-1
		 && SyMemcmp(sName.zString,"this",sizeof("this")-1) == 0 ){
			/* `$$n = v` naming `this`: php's store refuses it (a literal `$this = v`
			 * is the compile-time refusal) */
			PH7_MemObjRelease(&pTos[1]);
			VmPopOperand(&pTos,1);
			rc = VmThrowFromVm(&(*pVm),"Error","Cannot re-assign $this",
				sizeof("Cannot re-assign $this")-1);
			if( rc == SXERR_ABORT ){
				goto Abort;
			}
			PH7_THROW_ROUTE_MIDEXPR(rc)
		}
	}else{
		if( pInstr->nAux == 0 ){
			/* Measured once, like OP_LOAD's: the name is a compile-time buffer.
			 * VmNumberLocals fills it in for a body it walks. */
			pInstr->nAux = (sxu32)SyStrlen((const char *)pInstr->p3);
		}
		SyStringInitFromBuf(&sName,pInstr->p3,pInstr->nAux);
	}
	if( sName.nByte == sizeof("GLOBALS")-1
	 && SyMemcmp((const void *)sName.zString,(const void *)"GLOBALS",sName.nByte) == 0 ){
		if( pInstr->p3 ){
			/* php 8.1 forbids re-assigning the literal $GLOBALS (compile-time
			 * fatal there; raised at the store site here with the same
			 * message and the same non-catchable outcome). Element writes
			 * are unaffected. */
			PH7_VmThrowError(&(*pVm),0,PH7_CTX_ERR,
				"$GLOBALS can only be modified using the $GLOBALS[$name] = $value syntax");
			PH7_VmFatalHalt(pVm);
			goto Abort;
		}
		/* A DYNAMIC-name write (${'GLOBALS'} = v, $$n = v) is not php's
		 * compile-time case: php quietly creates an ordinary symbol-table
		 * entry named GLOBALS, leaving the auto-global view intact. */
		PH7_VmInstallGlobalVar(&(*pVm),"GLOBALS",sizeof("GLOBALS")-1,pTos,SXU32_HIGH);
		PH7_MemObjRelease(&pTos[1]);
		break;
	}
	/* Extract the desired variable and if not available dynamically create it */
	pObj = pInstr->p3
		? PH7_VmExtractVarSlot(&(*pVm),&sName,TRUE,pInstr->nSite,aInstr)
		: VmExtractMemObj(&(*pVm),&sName,TRUE,TRUE);
	if( pObj == 0 ){
		VmErrorFormat(&(*pVm),PH7_CTX_ERR,
			"Fatal, PH7 engine is running out of memory while loading variable '%z'",&sName);
		goto Abort;
	}
	if( !pInstr->p3 ){
		PH7_MemObjRelease(&pTos[1]);
	}
	/* A plain VARIABLE can BE a typed property's slot: `$r = &$o->n` aliases it,
	 * and so does a by-ref parameter bound to one. php enforces the declared type
	 * on this store exactly as on `$o->n = v` -- with a sentence of its own, which
	 * names the property HOLDING the reference -- and PHL wrote through it
	 * unchecked, leaving a string in an `int` property and an array in a `string`
	 * one. The store filter's table answers in one lookup and is skipped outright
	 * when nothing has registered a slot; measured at noise level on an
	 * object-and-array workload (a loop of nothing but plain stores is where the
	 * lookup shows at all). */
	if( SyHashTotalEntry(&pVm->hTypedSlot) > 0 && pObj->nIdx != SXU32_HIGH ){
		sxi32 rcRef = VmEnforcePropertyTypeOnStore(&(*pVm),pObj->nIdx,pTos,
			VM_TYPED_STORE_VIA_REF);
		/* (a refusal of its own took a held exception as its previous) */
		if( rcRef == PH7_ABORT ){
			goto Abort;
		}
		if( rcRef == PH7_EXCEPTION ){
			VmPopOperand(&pTos,1);
			{
				sxi32 iRp;
				if( VmRecordedResume(pVm,&iRp,sState.pEntryFrame,aInstr) ){
					PH7_RESUME_DRAIN()
					pc = iRp;
					break;
				}
			}
			goto Exception;
		}
	}
	/* Perform the store operation */
	PH7_MemObjStore(pTos,pObj);
	PH7_RAISE_HELD_STORE_EXC()
	break;
				   }
/*
 * STORE_IDX:   P1 * P3
 * STORE_IDX_R: P1 * P3
 *
 * Perfrom a store operation an a hashmap entry.
 */
case PH7_OP_STORE_IDX:
case PH7_OP_STORE_IDX_REF: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpStoreIdxRef(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/*
 * INCR: P1 * *
 *
 * Force a numeric cast and increment the top of the stack by 1.
 * If the P1 operand is set then perform a duplication of the top of
 * the stack and increment after that.
 */
case PH7_OP_INCR:
#ifdef UNTRUST
	if( pTos < pStack ){
		goto Abort;
	}
#endif
	/* `++` on a readonly property is forbidden regardless of the current value's
	 * type (it bypasses the store path), so enforce before the type guard below
	 * — which otherwise skips object/array/resource operands. */
	PH7_ENFORCE_READONLY_MUTATE(pTos->nIdx);
	/* php refuses to increment a string OFFSET, whatever byte it holds. */
	PH7_REJECT_STROFFSET_INCDEC()
	/* A hooked property whose get hook returned an array/object/resource:
	 * php's TypeError, raised BEFORE any set dispatch (the type guard below
	 * would skip the mutation and the tail write-back would otherwise call
	 * the set hook with the unchanged value). */
	if( (pTos->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_OBJ|MEMOBJ_RES)) != 0
	 && SySetUsed(&pVm->aHookRmw) > 0 ){
		VmHookRmw *pTopInc = (VmHookRmw *)SySetPeek(&pVm->aHookRmw);
		if( VM_HOOK_PEND_IS_RMW(pTopInc->iKind) && pTopInc->nScratchIdx == pTos->nIdx ){
			SyBlob sErrMsg;
			SyBlobInit(&sErrMsg,&pVm->sAllocator);
			VmIncDecTypeErrorMsg(pTos,TRUE,&sErrMsg);
			VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"TypeError",sizeof("TypeError")-1,&sErrMsg));
			VmHookRmwDropTop(&(*pVm));
			pTos->nIdx = SXU32_HIGH;
			break;
		}
	}
	PH7_INCDEC_NATIVE_ARITH("+")
	if( (pTos->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_OBJ|MEMOBJ_RES)) != 0 ){
		/* php's ++ operand contract: an array, object or resource is a catchable
		 * TypeError, not the silent no-op this used to be. Settle the operand
		 * (the op's result slot) BEFORE throwing, like the arithmetic sites. */
		SyBlob sIncMsg;
		sxi32 rcInc;
		SyBlobInit(&sIncMsg,&pVm->sAllocator);
		VmIncDecTypeErrorMsg(pTos,TRUE,&sIncMsg);
		PH7_MemObjRelease(pTos);
		MemObjSetType(pTos,MEMOBJ_NULL);
		pTos->nIdx = SXU32_HIGH;
		rcInc = VmThrowFromVm(&(*pVm),"TypeError",(const char *)SyBlobData(&sIncMsg),
			SyBlobLength(&sIncMsg));
		SyBlobRelease(&sIncMsg);
		if( rcInc == SXERR_ABORT ){ goto Abort; }
		rc = rcInc;
		PH7_THROW_ROUTE_MIDEXPR(rc)
	}
	/* php 8.3+: `++` on a BOOL is a no-op it warns about (E_WARNING, errno 2 —
	 * same shape as the null `--` below), where PH7 coerced true to int 2. */
	if( pTos->iFlags & MEMOBJ_BOOL ){
		VmErrorFormat(&(*pVm),PH7_CTX_WARNING,
			"Increment on type bool has no effect, this will change in the next major version of PHP");
	}
	if( (pTos->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_OBJ|MEMOBJ_RES|MEMOBJ_BOOL)) == 0 ){
		if( pTos->nIdx != SXU32_HIGH ){
			ph7_value *pObj;
			if( (pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pTos->nIdx)) != 0 ){
				if( VmStringWantsPerlIncr(pObj) ){
					/* php 8.3 only DEPRECATES the Perl-style increment of a non-numeric
					 * string (it points at str_increment() instead); PHL rejects it. */
					SyBlob sErrMsg;
					SyBlobInit(&sErrMsg,&pVm->sAllocator);
					SyBlobAppend(&sErrMsg,
						"Increment on a non-numeric string is not supported, use str_increment() instead",
						sizeof("Increment on a non-numeric string is not supported, use str_increment() instead")-1);
					VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"TypeError",sizeof("TypeError")-1,&sErrMsg));
					VmHookRmwDropTop(&(*pVm));
					pTos->nIdx = SXU32_HIGH;
					break;
				}else{
					/* Numeric coercion. Post-increment must preserve pTos's
					 * original value: pTos may alias pObj's blob via
					 * SXBLOB_RDONLY (set by PH7_MemObjLoad), and
					 * PH7_MemObjToNumeric calls SyBlobRelease on a STRING
					 * pObj. Force pTos to take ownership of its blob first
					 * so its old-value view survives the coercion. */
					ph7_value sTyOld;
					int bTyped = VmIncDecTypedCheck(&(*pVm),pTos->nIdx);
					if( pInstr->iP1 == 0 && (pTos->iFlags & MEMOBJ_STRING) ){
						SyBlobMakePrivate(&pTos->sBlob);
					}
					if( bTyped ){
						PH7_MemObjInit(pVm,&sTyOld);
						PH7_MemObjStore(pObj,&sTyOld);
					}
					/* Force a numeric cast on the variable */
					PH7_MemObjToNumeric(pObj);
					if( pObj->iFlags & MEMOBJ_REAL ){
						pObj->rVal++;
						/* Refresh the cached integer (x.iVal/MEMOBJ_INT) so it
						 * stays consistent with the new rVal; otherwise (int)$a,
						 * ===, intdiv() etc. read a stale int for an
						 * integer-valued real. */
						PH7_MemObjTryInteger(pObj);
					}else{
						/* PHP promotes PHP_INT_MAX++ to float; the integer-only
						 * build wraps like OP_POW's OMIT path. */
						sxi64 r;
						sxi32 rcOv = SXRET_OK;
						if( PH7_ADD_OVERFLOW64(pObj->x.iVal,1,&r)
						 && (rcOv = VmIncDecTypedOverflow(&(*pVm),pTos->nIdx,1)) != SXRET_OK ){
							/* a typed int property refuses the overflow; the value stays */
							VmBoundaryPark(&(*pVm),rcOv);
							VmHookRmwDropTop(&(*pVm));
							pTos->nIdx = SXU32_HIGH;
							break;
						}else if( PH7_ADD_OVERFLOW64(pObj->x.iVal,1,&r) ){
#ifndef PH7_OMIT_FLOATING_POINT
							pObj->rVal = (ph7_real)pObj->x.iVal + 1.0;
							MemObjSetType(pObj,MEMOBJ_REAL);
#else
							pObj->x.iVal = r;
#endif
						}else{
							pObj->x.iVal = r;
						}
					}
					if( bTyped ){
						/* a typed property takes the new value as an assignment would:
						 * coerced in weak mode (a `string` one gets "101" back), refused
						 * in strict mode, the value then staying what it was */
						sxi32 rcTy = VmEnforcePropertyTypeOnStore(&(*pVm),pTos->nIdx,pObj,
							PH7_VmSlotWasShared(pVm,pTos->nIdx) ? VM_TYPED_STORE_VIA_REF : 0);
						if( rcTy != SXRET_OK ){
							PH7_MemObjStore(&sTyOld,pObj);
							PH7_MemObjRelease(&sTyOld);
							VmBoundaryPark(&(*pVm),rcTy);
							VmHookRmwDropTop(&(*pVm));
							pTos->nIdx = SXU32_HIGH;
							break;
						}
						PH7_MemObjRelease(&sTyOld);
					}
					if( pInstr->iP1 ){
						/* Pre-increment: result is the new value. */
						PH7_MemObjStore(pObj,pTos);
					}
					/* Post-increment: pTos retains the old value (a string
					 * for "5"++, an int/float for direct numeric operands). */
					/* A NATIVE class's property is php's own C struct field, and
					 * `++` writes it BACK through the write handler there — so the
					 * conversion runs on the mutated slot. php's own answer, and
					 * the EXPRESSION's value is the unconverted sum either way:
					 * `$i->f = 1.456008; var_dump(++$i->f, $i->f)` prints
					 * 2.4560079999999997 then 2.456007. */
					PH7_NATIVE_SET_AFTER_MUTATE(pTos->nIdx,pObj)
				}
			}
		}else{
			if( pInstr->iP1 ){
				if( VmStringWantsPerlIncr(pTos) ){
					PH7_MemObjStringIncrement(pTos);
				}else{
					/* Force a numeric cast */
					PH7_MemObjToNumeric(pTos);
					/* Pre-increment */
					if( pTos->iFlags & MEMOBJ_REAL ){
						pTos->rVal++;
						/* Try to get an integer representation */
						PH7_MemObjTryInteger(pTos);
					}else{
						/* PHP promotes PHP_INT_MAX++ to float; the integer-only
						 * build wraps like OP_POW's OMIT path. */
						sxi64 r;
						if( PH7_ADD_OVERFLOW64(pTos->x.iVal,1,&r) ){
#ifndef PH7_OMIT_FLOATING_POINT
							pTos->rVal = (ph7_real)pTos->x.iVal + 1.0;
							MemObjSetType(pTos,MEMOBJ_REAL);
#else
							pTos->x.iVal = r;
							MemObjSetType(pTos,MEMOBJ_INT);
#endif
						}else{
							pTos->x.iVal = r;
							MemObjSetType(pTos,MEMOBJ_INT);
						}
					}
				}
			}
		}
	}
	PH7_HOOK_RMW_WRITEBACK(pTos->nIdx,pTos);
	break;
/*
 * DECR: P1 * *
 *
 * Force a numeric cast and decrement the top of the stack by 1.
 * If the P1 operand is set then perform a duplication of the top of the stack
 * and decrement after that.
 */
case PH7_OP_DECR:
#ifdef UNTRUST
	if( pTos < pStack ){
		goto Abort;
	}
#endif
	/* `--` on a readonly property is forbidden regardless of the current value's
	 * type (it bypasses the store path), so enforce before the type guard below
	 * — which otherwise skips null/object/array/resource operands (e.g. a readonly
	 * property currently holding null). */
	PH7_ENFORCE_READONLY_MUTATE(pTos->nIdx);
	/* php refuses to decrement a string OFFSET, whatever byte it holds. */
	PH7_REJECT_STROFFSET_INCDEC()
	/* A hooked property whose get hook returned an array/object/resource:
	 * php's TypeError, raised BEFORE any set dispatch (null stays excluded —
	 * `--` on null is php's no-op and its write-back still dispatches set). */
	if( (pTos->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_OBJ|MEMOBJ_RES)) != 0
	 && SySetUsed(&pVm->aHookRmw) > 0 ){
		VmHookRmw *pTopDec = (VmHookRmw *)SySetPeek(&pVm->aHookRmw);
		if( VM_HOOK_PEND_IS_RMW(pTopDec->iKind) && pTopDec->nScratchIdx == pTos->nIdx ){
			SyBlob sErrMsg;
			SyBlobInit(&sErrMsg,&pVm->sAllocator);
			VmIncDecTypeErrorMsg(pTos,FALSE,&sErrMsg);
			VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"TypeError",sizeof("TypeError")-1,&sErrMsg));
			VmHookRmwDropTop(&(*pVm));
			pTos->nIdx = SXU32_HIGH;
			break;
		}
	}
	PH7_INCDEC_NATIVE_ARITH("-")
	if( (pTos->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_OBJ|MEMOBJ_RES)) != 0 ){
		/* php's `--` operand contract, the mirror of INCR's: an array, object or
		 * resource is a catchable TypeError, not a silent no-op. */
		SyBlob sDecMsg;
		sxi32 rcDec;
		SyBlobInit(&sDecMsg,&pVm->sAllocator);
		VmIncDecTypeErrorMsg(pTos,FALSE,&sDecMsg);
		PH7_MemObjRelease(pTos);
		MemObjSetType(pTos,MEMOBJ_NULL);
		pTos->nIdx = SXU32_HIGH;
		rcDec = VmThrowFromVm(&(*pVm),"TypeError",(const char *)SyBlobData(&sDecMsg),
			SyBlobLength(&sDecMsg));
		SyBlobRelease(&sDecMsg);
		if( rcDec == SXERR_ABORT ){ goto Abort; }
		rc = rcDec;
		PH7_THROW_ROUTE_MIDEXPR(rc)
	}
	/* NULL and BOOL stay excluded: PHP leaves `--` on either untouched (no-op) --
	 * but 8.3 warns about both no-ops, same as the non-numeric-string one below. */
	if( pTos->iFlags & (MEMOBJ_NULL|MEMOBJ_BOOL) ){
		/* E_WARNING, not E_DEPRECATED -- php reports these at errno 2. */
		VmErrorFormat(&(*pVm),PH7_CTX_WARNING,
			"Decrement on type %s has no effect, this will change in the next major version of PHP",
			(pTos->iFlags & MEMOBJ_NULL) ? "null" : "bool");
	}
	if( (pTos->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_OBJ|MEMOBJ_RES|MEMOBJ_NULL|MEMOBJ_BOOL)) == 0 ){
		if( pTos->nIdx != SXU32_HIGH ){
			ph7_value *pObj;
			if( (pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pTos->nIdx)) != 0 ){
				if( VmStringWantsPerlIncr(pObj) ){
					/* php 8.3 only DEPRECATES the no-op `--` of a non-numeric string
					 * (php has no string decrement); PHL rejects it. */
					SyBlob sErrMsg;
					SyBlobInit(&sErrMsg,&pVm->sAllocator);
					SyBlobAppend(&sErrMsg,
						"Decrement on a non-numeric string is not supported",
						sizeof("Decrement on a non-numeric string is not supported")-1);
					VmBoundaryPark(&(*pVm),VmThrowBuiltinError(&(*pVm),"TypeError",sizeof("TypeError")-1,&sErrMsg));
					VmHookRmwDropTop(&(*pVm));
					pTos->nIdx = SXU32_HIGH;
					break;
				}else{
					/* Numeric coercion. Mirror INCR's aliasing care: a
					 * post-decrement must preserve pTos's original value, which
					 * may alias pObj's blob via SXBLOB_RDONLY (PH7_MemObjLoad).
					 * Force pTos to own its blob before coercing pObj. */
					ph7_value sTyOld;
					int bTyped = VmIncDecTypedCheck(&(*pVm),pTos->nIdx);
					if( pInstr->iP1 == 0 && (pTos->iFlags & MEMOBJ_STRING) ){
						SyBlobMakePrivate(&pTos->sBlob);
					}
					if( bTyped ){
						PH7_MemObjInit(pVm,&sTyOld);
						PH7_MemObjStore(pObj,&sTyOld);
					}
					PH7_MemObjToNumeric(pObj);
					if( pObj->iFlags & MEMOBJ_REAL ){
						pObj->rVal--;
						/* Refresh the cached integer (x.iVal/MEMOBJ_INT) so it
						 * stays consistent with the new rVal; otherwise (int)$a,
						 * ===, intdiv() etc. read a stale int for an
						 * integer-valued real. */
						PH7_MemObjTryInteger(pObj);
					}else{
						/* PHP promotes PHP_INT_MIN-- to float; the integer-only
						 * build wraps like OP_POW's OMIT path. */
						sxi64 r;
						sxi32 rcOv = SXRET_OK;
						if( PH7_SUB_OVERFLOW64(pObj->x.iVal,1,&r)
						 && (rcOv = VmIncDecTypedOverflow(&(*pVm),pTos->nIdx,0)) != SXRET_OK ){
							/* a typed int property refuses the overflow; the value stays */
							VmBoundaryPark(&(*pVm),rcOv);
							VmHookRmwDropTop(&(*pVm));
							pTos->nIdx = SXU32_HIGH;
							break;
						}else if( PH7_SUB_OVERFLOW64(pObj->x.iVal,1,&r) ){
#ifndef PH7_OMIT_FLOATING_POINT
							pObj->rVal = (ph7_real)pObj->x.iVal - 1.0;
							MemObjSetType(pObj,MEMOBJ_REAL);
#else
							pObj->x.iVal = r;
#endif
						}else{
							pObj->x.iVal = r;
						}
					}
					if( bTyped ){
						/* see OP_INCR: the typed property's own coercion or refusal */
						sxi32 rcTy = VmEnforcePropertyTypeOnStore(&(*pVm),pTos->nIdx,pObj,
							PH7_VmSlotWasShared(pVm,pTos->nIdx) ? VM_TYPED_STORE_VIA_REF : 0);
						if( rcTy != SXRET_OK ){
							PH7_MemObjStore(&sTyOld,pObj);
							PH7_MemObjRelease(&sTyOld);
							VmBoundaryPark(&(*pVm),rcTy);
							VmHookRmwDropTop(&(*pVm));
							pTos->nIdx = SXU32_HIGH;
							break;
						}
						PH7_MemObjRelease(&sTyOld);
					}
					if( pInstr->iP1 ){
						/* Pre-decrement: result is the new value. */
						PH7_MemObjStore(pObj,pTos);
					}
					/* Post-decrement: pTos retains the old value. */
					PH7_NATIVE_SET_AFTER_MUTATE(pTos->nIdx,pObj)   /* see OP_INCR */
				}
			}
		}else{
			if( pInstr->iP1 ){
				if( VmStringWantsPerlIncr(pTos) ){
					/* Non-numeric string, no lvalue: no-op (value unchanged). */
				}else{
					/* Force a numeric cast */
					PH7_MemObjToNumeric(pTos);
					/* Pre-decrement */
					if( pTos->iFlags & MEMOBJ_REAL ){
						pTos->rVal--;
						/* Keep the cached int consistent with the new rVal. */
						PH7_MemObjTryInteger(pTos);
					}else{
						/* PHP promotes PHP_INT_MIN-- to float; the integer-only
						 * build wraps like OP_POW's OMIT path. */
						sxi64 r;
						if( PH7_SUB_OVERFLOW64(pTos->x.iVal,1,&r) ){
#ifndef PH7_OMIT_FLOATING_POINT
							pTos->rVal = (ph7_real)pTos->x.iVal - 1.0;
							MemObjSetType(pTos,MEMOBJ_REAL);
#else
							pTos->x.iVal = r;
							MemObjSetType(pTos,MEMOBJ_INT);
#endif
						}else{
							pTos->x.iVal = r;
							MemObjSetType(pTos,MEMOBJ_INT);
						}
					}
				}
			}
		}
	}
	PH7_HOOK_RMW_WRITEBACK(pTos->nIdx,pTos);
	break;
/*
 * UMINUS: * * *
 *
 * Perform a unary minus operation.
 */
case PH7_OP_UMINUS:
#ifdef UNTRUST
	if( pTos < pStack ){
		goto Abort;
	}
#endif
	/* php's `$x * -1` operand contract: an array, object, resource or
	 * non-numeric string is a TypeError, not a warned int(-1). */
	PH7_UNARY_ARITH_CONTRACT(-1)
	/* Force a numeric (integer,real or both) cast */
	PH7_MemObjToNumeric(pTos);
	if( pTos->iFlags & MEMOBJ_REAL ){
		pTos->rVal = -pTos->rVal;
	}
	if( pTos->iFlags & MEMOBJ_INT ){
		if( pTos->x.iVal == SMALLEST_INT64 ){
			/* -PHP_INT_MIN overflows sxi64; PHP promotes it to float. When a
			 * REAL representation is already present it is the negated
			 * authoritative value, so just drop the now-stale cached int. The
			 * integer-only build has no float type, so it wraps (two's
			 * complement -INT_MIN == INT_MIN) like OP_POW's OMIT path. */
#ifndef PH7_OMIT_FLOATING_POINT
			if( (pTos->iFlags & MEMOBJ_REAL) == 0 ){
				pTos->rVal = -(ph7_real)pTos->x.iVal;
				MemObjSetType(pTos,MEMOBJ_REAL);
			}else{
				pTos->iFlags &= ~MEMOBJ_INT;
			}
#else
			pTos->x.iVal = (sxi64)(0 - (sxu64)pTos->x.iVal);
#endif
		}else{
			pTos->x.iVal = -pTos->x.iVal;
		}
	}
	break;
/*
 * UPLUS: * * *
 *
 * Perform a unary plus operation.
 */
case PH7_OP_UPLUS:
#ifdef UNTRUST
	if( pTos < pStack ){
		goto Abort;
	}
#endif
	/* Unary plus is php's `$x * 1`, so it answers the same TypeError as unary
	 * minus -- naming `int` as the other operand, exactly as php does. */
	PH7_UNARY_ARITH_CONTRACT(1)
	/* Force a numeric (integer,real or both) cast */
	PH7_MemObjToNumeric(pTos);
	if( pTos->iFlags & MEMOBJ_REAL ){
		pTos->rVal = +pTos->rVal;
	}
	if( pTos->iFlags & MEMOBJ_INT ){
		pTos->x.iVal = +pTos->x.iVal;
	}
	break;
/*
 * OP_LNOT: * * *
 *
 * Interpret the top of the stack as a boolean value.  Replace it
 * with its complement.
 */
case PH7_OP_LNOT:
#ifdef UNTRUST
	if( pTos < pStack ){
		goto Abort;
	}
#endif
	/* Force a boolean cast */
	if( (pTos->iFlags & MEMOBJ_BOOL) == 0 ){
		PH7_MemObjToBool(pTos);
	}
	pTos->x.iVal = !pTos->x.iVal;
	break;
/*
 * OP_BITNOT: * * *
 *
 * Interpret the top of the stack as an value.Replace it
 * with its ones-complement.
 */
case PH7_OP_BITNOT:
#ifdef UNTRUST
	if( pTos < pStack ){
		goto Abort;
	}
#endif
	if( pTos->iFlags & MEMOBJ_STRING ){
		/* php's `~` over a STRING is a per-BYTE ones-complement of the same
		 * length — a binary string, not an integer operation, so `~"abc"` is
		 * "\x9e\x9d\x9c" where PHL cast the string to an int and answered
		 * int(-1). The operand's blob can be a READ-ONLY VIEW of the variable's
		 * own buffer (PH7_MemObjLoad), so complement into a fresh blob and swap
		 * it in rather than writing through the view. */
		SyBlob sNotBuf;
		const unsigned char *zNotIn = (const unsigned char *)SyBlobData(&pTos->sBlob);
		sxu32 nNotIn = SyBlobLength(&pTos->sBlob), iNot;
		SyBlobInit(&sNotBuf,&pVm->sAllocator);
		for( iNot = 0 ; iNot < nNotIn ; ++iNot ){
			unsigned char cNot = (unsigned char)~zNotIn[iNot];
			SyBlobAppend(&sNotBuf,(const void *)&cNot,sizeof(char));
		}
		PH7_MemObjRelease(pTos);
		MemObjSetType(pTos,MEMOBJ_STRING);
		if( SyBlobLength(&sNotBuf) > 0 ){
			SyBlobAppend(&pTos->sBlob,SyBlobData(&sNotBuf),SyBlobLength(&sNotBuf));
		}
		SyBlobRelease(&sNotBuf);
		break;
	}
	if( (pTos->iFlags & (MEMOBJ_INT|MEMOBJ_REAL)) == 0 ){
		/* Everything else — null, a bool, an array, an object, a resource — has
		 * no bitwise-not in php at all: a catchable TypeError naming the operand,
		 * where PHL cast it to an int and answered ~0 / ~1. */
		SyBlob sNotMsg;
		sxi32 rcNot;
		SyBlobInit(&sNotMsg,&pVm->sAllocator);
		VmBitNotTypeErrorMsg(pTos,&sNotMsg);
		PH7_MemObjRelease(pTos);
		MemObjSetType(pTos,MEMOBJ_NULL);
		pTos->nIdx = SXU32_HIGH;
		rcNot = VmThrowFromVm(&(*pVm),"TypeError",(const char *)SyBlobData(&sNotMsg),
			SyBlobLength(&sNotMsg));
		SyBlobRelease(&sNotMsg);
		if( rcNot == SXERR_ABORT ){ goto Abort; }
		rc = rcNot;
		PH7_THROW_ROUTE_MIDEXPR(rc)
	}
	/* Force an integer cast (php deprecates a lossy float here too) */
	rc = VmRejectFloatOperand(&(*pVm),pTos);
	PH7_DISPATCH_ENFORCE_RC(rc)
	if( (pTos->iFlags & MEMOBJ_INT) == 0 ){
		PH7_MemObjToInteger(pTos);
	}
	pTos->x.iVal = ~pTos->x.iVal;
	/* An INTEGRAL float carries a cached MEMOBJ_INT beside MEMOBJ_REAL, so the
	 * cast above is skipped and the value kept rendering as a float: `~2.0`
	 * answered 2.0 instead of -3. `~` always yields an int. */
	MemObjSetType(pTos,MEMOBJ_INT);
	break;
/* OP_MUL * * *
 * OP_MUL_STORE * * *
 *
 * Pop the top two elements from the stack, multiply them together,
 * and push the result back onto the stack.
 */
case PH7_OP_MUL:
case PH7_OP_MUL_STORE: {
	VmOpRc rcOp;
	/* php refuses a compound assignment THROUGH a string offset. */
	PH7_REJECT_STROFFSET_ASSIGNOP()
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpMulStore(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/* OP_POW * * *
 * OP_POW_STORE * * *
 *
 * Pop the top two elements from the stack, raise the second to the
 * power of the first, and push the result. PHP semantics: int**int
 * stays integer iff the exponent is non-negative and the exact result
 * fits in sxi64; otherwise the result is a double.
 */
case PH7_OP_POW:
case PH7_OP_POW_STORE: {
	VmOpRc rcOp;
	/* php refuses a compound assignment THROUGH a string offset. */
	PH7_REJECT_STROFFSET_ASSIGNOP()
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpPowStore(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/* OP_ADD * * *
 *
 * Pop the top two elements from the stack, add them together,
 * and push the result back onto the stack.
 */
case PH7_OP_ADD:{
	ph7_value *pNos = &pTos[-1];
	/* php's do_operation: an operand whose class declares one decides the pair. */
	int rcNa;
	const char *zArCls = "TypeError";
#ifdef UNTRUST
	if( pNos < pStack ){
		goto Abort;
	}
#endif
	{
		/* php's operand contract (VmArithOperandCheck): a non-numeric string, array,
		 * object or resource operand is a TypeError, not a silent 0. Settle the stack
		 * BEFORE throwing, so the catch does not run over the abandoned operands. */
		SyBlob sArMsg;
		SyBlobInit(&sArMsg,&pVm->sAllocator);
		rcNa = VmArithOperandStep(&(*pVm),pNos,pTos,"+",pNos,&zArCls,&sArMsg);
		if( rcNa == PH7_ARITH_REFUSED ){
			sxi32 rcAr;
			VmPopOperand(&pTos,1);
			PH7_MemObjRelease(pTos);
			MemObjSetType(pTos,MEMOBJ_NULL);
			pTos->nIdx = SXU32_HIGH;
			rcAr = VmThrowFromVm(&(*pVm),zArCls,(const char *)SyBlobData(&sArMsg),
				SyBlobLength(&sArMsg));
			SyBlobRelease(&sArMsg);
			if( rcAr == SXERR_ABORT ){ goto Abort; }
			rc = rcAr;
			PH7_THROW_ROUTE_MIDEXPR(rc)
		}
		SyBlobRelease(&sArMsg);
	}
	/* Perform the addition (unless a do_operation handler already answered) */
	if( rcNa == PH7_ARITH_ORDINARY ){
		PH7_MemObjAdd(pNos,pTos,FALSE);
	}
	VmPopOperand(&pTos,1);
	break;
				}
/*
 * OP_ADD_STORE * * *
 *
 * Pop the top two elements from the stack, add them together,
 * and push the result back onto the stack.
 */
case PH7_OP_ADD_STORE:{
	ph7_value *pNos = &pTos[-1];
	ph7_value *pObj;
	sxu32 nIdx;
	/* php's do_operation: an operand whose class declares one decides the pair. */
	int rcNa;
	const char *zArCls = "TypeError";
#ifdef UNTRUST
	if( pNos < pStack ){
		goto Abort;
	}
#endif
	/* php refuses a compound assignment THROUGH a string offset. */
	PH7_REJECT_STROFFSET_ASSIGNOP()
	{
		/* php's operand contract: a compound-assign with a non-numeric string,
		 * array, object or resource operand is a TypeError too. */
		SyBlob sArMsg;
		SyBlobInit(&sArMsg,&pVm->sAllocator);
		rcNa = VmArithOperandStep(&(*pVm),pTos,pNos,"+",pTos,&zArCls,&sArMsg);
		if( rcNa == PH7_ARITH_REFUSED ){
			sxi32 rcAr;
			VmPopOperand(&pTos,1);
			PH7_MemObjRelease(pTos);
			MemObjSetType(pTos,MEMOBJ_NULL);
			pTos->nIdx = SXU32_HIGH;
			rcAr = VmThrowFromVm(&(*pVm),zArCls,(const char *)SyBlobData(&sArMsg),
				SyBlobLength(&sArMsg));
			SyBlobRelease(&sArMsg);
			if( rcAr == SXERR_ABORT ){ goto Abort; }
			rc = rcAr;
			PH7_THROW_ROUTE_MIDEXPR(rc)
		}
		SyBlobRelease(&sArMsg);
	}
	/* Perform the addition */
	nIdx = pTos->nIdx;
	if( nIdx == pVm->nGlobalIdx ){
		/* php 8.1: $GLOBALS += [...] is forbidden like any re-assignment
		 * (a compile-time fatal in php; raised here, same message). */
		PH7_VmThrowError(&(*pVm),0,PH7_CTX_ERR,
			"$GLOBALS can only be modified using the $GLOBALS[$name] = $value syntax");
		PH7_VmFatalHalt(pVm);
		goto Abort;
	}
	if( rcNa == PH7_ARITH_ORDINARY ){
		PH7_MemObjAdd(pTos,pNos,TRUE);
	}
	/* Peform the store operation */
	if( nIdx == SXU32_HIGH ){
		/* A read-modify-write THROUGH a temporary (`f()[0] += 5`): php computes it,
		 * drops it and stays silent. See the OP_STORE member note above. */
	}else if( (pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nIdx)) != 0 ){
		PH7_ENFORCE_TYPED_STORE(nIdx,pTos);
		PH7_MemObjStore(pTos,pObj);
	}
	PH7_HOOK_RMW_WRITEBACK(nIdx,0);
	/* Ticket 1433-35: Perform a stack dup */
	PH7_MemObjStore(pTos,pNos);
	VmPopOperand(&pTos,1);
	break;
				}
/* OP_SUB * * *
 *
 * Pop the top two elements from the stack, subtract the
 * first (what was next on the stack) from the second (the
 * top of the stack) and push the result back onto the stack.
 */
case PH7_OP_SUB: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpSub(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/* OP_SUB_STORE * * *
 *
 * Pop the top two elements from the stack, subtract the
 * first (what was next on the stack) from the second (the
 * top of the stack) and push the result back onto the stack.
 */
case PH7_OP_SUB_STORE: {
	VmOpRc rcOp;
	/* php refuses a compound assignment THROUGH a string offset. */
	PH7_REJECT_STROFFSET_ASSIGNOP()
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpSubStore(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }

/*
 * OP_MOD * * *
 *
 * Pop the top two elements from the stack, divide the
 * first (what was next on the stack) from the second (the
 * top of the stack) and push the remainder after division
 * onto the stack.
 * Note: Only integer arithemtic is allowed.
 */
case PH7_OP_MOD: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpMod(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/*
 * OP_MOD_STORE * * *
 *
 * Pop the top two elements from the stack, divide the
 * first (what was next on the stack) from the second (the
 * top of the stack) and push the remainder after division
 * onto the stack.
 * Note: Only integer arithemtic is allowed.
 */
case PH7_OP_MOD_STORE: {
	VmOpRc rcOp;
	/* php refuses a compound assignment THROUGH a string offset. */
	PH7_REJECT_STROFFSET_ASSIGNOP()
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpModStore(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/*
 * OP_DIV * * *
 *
 * Pop the top two elements from the stack, divide the
 * first (what was next on the stack) from the second (the
 * top of the stack) and push the result onto the stack.
 * Note: Only floating point arithemtic is allowed.
 */
case PH7_OP_DIV: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpDiv(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/*
 * OP_DIV_STORE * * *
 *
 * Pop the top two elements from the stack, divide the
 * first (what was next on the stack) from the second (the
 * top of the stack) and push the result onto the stack.
 * Note: Only floating point arithemtic is allowed.
 */
case PH7_OP_DIV_STORE:{
	ph7_value *pNos = &pTos[-1];
	ph7_value *pObj;
	ph7_real a,b,r;
	/* php's do_operation: an operand whose class declares one decides the pair. */
	int rcNa;
	const char *zArCls = "TypeError";
#ifdef UNTRUST
	if( pNos < pStack ){
		goto Abort;
	}
#endif
	/* php refuses a compound assignment THROUGH a string offset. */
	PH7_REJECT_STROFFSET_ASSIGNOP()
	{
		/* php's operand contract: a compound-assign with a non-numeric string,
		 * array, object or resource operand is a TypeError too. */
		SyBlob sArMsg;
		SyBlobInit(&sArMsg,&pVm->sAllocator);
		rcNa = VmArithOperandStep(&(*pVm),pTos,pNos,"/",pNos,&zArCls,&sArMsg);
		if( rcNa == PH7_ARITH_REFUSED ){
			sxi32 rcAr;
			VmPopOperand(&pTos,1);
			PH7_MemObjRelease(pTos);
			MemObjSetType(pTos,MEMOBJ_NULL);
			pTos->nIdx = SXU32_HIGH;
			rcAr = VmThrowFromVm(&(*pVm),zArCls,(const char *)SyBlobData(&sArMsg),
				SyBlobLength(&sArMsg));
			SyBlobRelease(&sArMsg);
			if( rcAr == SXERR_ABORT ){ goto Abort; }
			rc = rcAr;
			PH7_THROW_ROUTE_MIDEXPR(rc)
		}
		SyBlobRelease(&sArMsg);
	}
	if( rcNa == PH7_ARITH_ORDINARY ){
		/* php's `/` answers an INT when both operands are ints and the division is
		 * exact (`6/3 === 2`, not `2.0`), and `$x /= $y` is that same operator: php
		 * has one division and the compound form only decides where the answer goes.
		 * OP_DIV grew the rule (the int-boundary work) and this arm, a separate copy
		 * of it, did not — so `$x = 6; $x /= 3;` left a FLOAT where `$x = $x / 3` left
		 * an int, visible through `===`, `var_dump`, `json_encode` and `is_int`.
		 * The divisor is screened BEFORE `ia % ib`: x86 computes the overflowing
		 * PHP_INT_MIN/-1 quotient alongside the remainder and traps (OP_DIV and OP_MOD
		 * guard the same hazard the same way). */
		int bExactDiv = 0;
		PH7_MemObjToNumeric(pTos);
		PH7_MemObjToNumeric(pNos);
		if( ((pTos->iFlags|pNos->iFlags) & MEMOBJ_REAL) == 0 ){
			sxi64 ia = pTos->x.iVal;   /* the lvalue: php's dividend */
			sxi64 ib = pNos->x.iVal;   /* the right operand: the divisor */
			sxi64 iQuot = 0;
			if( ib == 0 ){
				rc = VmThrowFixedError(&(*pVm),"DivisionByZeroError","Division by zero");
				PH7_DISPATCH_ENFORCE_RC(rc)
			}else if( ib == -1 ){
#ifdef PH7_OMIT_FLOATING_POINT
				iQuot = ( ia != SMALLEST_INT64 ) ? -ia : SMALLEST_INT64;
				bExactDiv = 1;
#else
				if( ia != SMALLEST_INT64 ){
					iQuot = -ia;
					bExactDiv = 1;
				}
#endif
			}else if( ia % ib == 0 ){
				iQuot = ia / ib;
				bExactDiv = 1;
			}
			if( bExactDiv ){
				pNos->x.iVal = iQuot;
				MemObjSetType(pNos,MEMOBJ_INT);
			}
		}
		if( !bExactDiv ){
			/* Force the operands to be real */
			if( (pTos->iFlags & MEMOBJ_REAL) == 0 ){
				PH7_MemObjToReal(pTos);
			}
			if( (pNos->iFlags & MEMOBJ_REAL) == 0 ){
				PH7_MemObjToReal(pNos);
			}
			/* Perform the requested operation */
			a = pTos->rVal;
			b = pNos->rVal;
			if( b == 0 ){
				/* Division by zero: php throws a catchable DivisionByZeroError (8.0),
				 * not the old non-catchable warning that continued with a 0 result. */
				rc = VmThrowFixedError(&(*pVm),"DivisionByZeroError","Division by zero");
				PH7_DISPATCH_ENFORCE_RC(rc)
			}else{
				r = a/b;
				/* Push the result */
				pNos->rVal = r;
				MemObjSetType(pNos,MEMOBJ_REAL);
			}
		}
	}
	if( pTos->nIdx == SXU32_HIGH ){
		/* A read-modify-write THROUGH a temporary: php drops it in silence. */
	}else if( (pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pTos->nIdx)) != 0 ){
		PH7_ENFORCE_TYPED_STORE(pTos->nIdx,pNos);
		PH7_MemObjStore(pNos,pObj);
	}
	PH7_HOOK_RMW_WRITEBACK(pTos->nIdx,0);
	VmPopOperand(&pTos,1);
	break;
				}
/* OP_BAND * * *
 *
 * Pop the top two elements from the stack.  Convert both elements
 * to integers.  Push back onto the stack the bit-wise AND of the
 * two elements.
*/
/* OP_BOR * * *
 *
 * Pop the top two elements from the stack.  Convert both elements
 * to integers.  Push back onto the stack the bit-wise OR of the
 * two elements.
 */
/* OP_BXOR * * *
 *
 * Pop the top two elements from the stack.  Convert both elements
 * to integers.  Push back onto the stack the bit-wise XOR of the
 * two elements.
 */
case PH7_OP_BAND:
case PH7_OP_BOR:
case PH7_OP_BXOR:{
	ph7_value *pNos = &pTos[-1];
	sxi64 a,b,r;
	int cBwOp;
#ifdef UNTRUST
	if( pNos < pStack ){
		goto Abort;
	}
#endif
	cBwOp = pInstr->iOp == PH7_OP_BOR ? '|' : (pInstr->iOp == PH7_OP_BXOR ? '^' : '&');
	if( (pNos->iFlags & MEMOBJ_STRING) && (pTos->iFlags & MEMOBJ_STRING) ){
		/* TWO strings: php's per-byte string operation, result a string. */
		PH7_STRING_BITWISE_RESULT(pNos,pNos,pTos,cBwOp)
		VmPopOperand(&pTos,1);
		break;
	}
	{
		char zBwOp[2];
		zBwOp[0] = (char)cBwOp; zBwOp[1] = 0;
		/* Anything else is php's arithmetic operand contract, named for this
		 * operator (`array & int`), not a silent integer cast -- in the order php's
		 * VM holds the operands, which the compiler marks when it swapped them
		 * (iP2 1, see GenStateOperandRank) */
		if( pInstr->iP2 == 1 ){
			PH7_BITWISE_ARITH_CONTRACT(pTos,pNos,zBwOp,0)
		}else{
			PH7_BITWISE_ARITH_CONTRACT(pNos,pTos,zBwOp,0)
		}
	}
	/* Force the operands to be integer (php deprecates a lossy float here) */
	rc = VmRejectFloatOperand(&(*pVm),pNos);
	PH7_DISPATCH_ENFORCE_RC(rc)
	rc = VmRejectFloatOperand(&(*pVm),pTos);
	PH7_DISPATCH_ENFORCE_RC(rc)
	if( (pTos->iFlags & MEMOBJ_INT) == 0 ){
		PH7_MemObjToInteger(pTos);
	}
	if( (pNos->iFlags & MEMOBJ_INT) == 0 ){
		PH7_MemObjToInteger(pNos);
	}
	/* Perform the requested operation */
	a = pNos->x.iVal;
	b = pTos->x.iVal;
	switch(pInstr->iOp){
	case PH7_OP_BOR_STORE:
	case PH7_OP_BOR:  r = a|b; break;
	case PH7_OP_BXOR_STORE:
	case PH7_OP_BXOR: r = a^b; break;
	case PH7_OP_BAND_STORE:
	case PH7_OP_BAND:
	default:          r = a&b; break;
	}
	/* Push the result */
	pNos->x.iVal = r;
	MemObjSetType(pNos,MEMOBJ_INT);
	VmPopOperand(&pTos,1);
	break;
				 }
/* OP_BAND_STORE * * *
 *
 * Pop the top two elements from the stack.  Convert both elements
 * to integers.  Push back onto the stack the bit-wise AND of the
 * two elements.
*/
/* OP_BOR_STORE * * *
 *
 * Pop the top two elements from the stack.  Convert both elements
 * to integers.  Push back onto the stack the bit-wise OR of the
 * two elements.
 */
/* OP_BXOR_STORE * * *
 *
 * Pop the top two elements from the stack.  Convert both elements
 * to integers.  Push back onto the stack the bit-wise XOR of the
 * two elements.
 */
case PH7_OP_BAND_STORE:
case PH7_OP_BOR_STORE:
case PH7_OP_BXOR_STORE:{
	ph7_value *pNos = &pTos[-1];
	ph7_value *pObj;
	sxi64 a,b,r;
	int cBwOp,bBwStr;
#ifdef UNTRUST
	if( pNos < pStack ){
		goto Abort;
	}
#endif
	/* php refuses a compound assignment THROUGH a string offset. */
	PH7_REJECT_STROFFSET_ASSIGNOP()
	cBwOp = pInstr->iOp == PH7_OP_BOR_STORE ? '|' : (pInstr->iOp == PH7_OP_BXOR_STORE ? '^' : '&');
	bBwStr = (pNos->iFlags & MEMOBJ_STRING) != 0 && (pTos->iFlags & MEMOBJ_STRING) != 0;
	if( !bBwStr ){
		char zBwOp[2];
		zBwOp[0] = (char)cBwOp; zBwOp[1] = 0;
		/* `$x &= v` answers the same contract as `$x & v` (php's compound
		 * assignment is the operator plus a store), but through its own error
		 * path, which is POSITIONAL: the lvalue is named first even when the
		 * right operand is the offender (`$x = 1; $x &= $o` is "int & BsocP",
		 * where the plain `1 & $o` is "BsocP & int"). */
		PH7_BITWISE_ARITH_CONTRACT(pTos,pNos,zBwOp,0)
		/* Force the operands to be integer (php deprecates a lossy float here) */
		rc = VmRejectFloatOperand(&(*pVm),pNos);
		PH7_DISPATCH_ENFORCE_RC(rc)
		rc = VmRejectFloatOperand(&(*pVm),pTos);
		PH7_DISPATCH_ENFORCE_RC(rc)
		if( (pTos->iFlags & MEMOBJ_INT) == 0 ){
			PH7_MemObjToInteger(pTos);
		}
		if( (pNos->iFlags & MEMOBJ_INT) == 0 ){
			PH7_MemObjToInteger(pNos);
		}
	}
	if( bBwStr ){
		/* TWO strings: php's per-byte string operation, result a string. The
		 * result lands in pNos, which the store tail below writes into the
		 * lvalue's slot exactly like the integer result. */
		PH7_STRING_BITWISE_RESULT(pNos,pTos,pNos,cBwOp)
	}else{
	/* Perform the requested operation */
	a = pTos->x.iVal;
	b = pNos->x.iVal;
	switch(pInstr->iOp){
	case PH7_OP_BOR_STORE:
	case PH7_OP_BOR:  r = a|b; break;
	case PH7_OP_BXOR_STORE:
	case PH7_OP_BXOR: r = a^b; break;
	case PH7_OP_BAND_STORE:
	case PH7_OP_BAND:
	default:          r = a&b; break;
	}
	/* Push the result */
	pNos->x.iVal = r;
	MemObjSetType(pNos,MEMOBJ_INT);
	}
	if( pTos->nIdx == SXU32_HIGH ){
		/* A read-modify-write THROUGH a temporary: php drops it in silence. */
	}else if( (pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pTos->nIdx)) != 0 ){
		PH7_ENFORCE_TYPED_STORE(pTos->nIdx,pNos);
		PH7_MemObjStore(pNos,pObj);
	}
	PH7_HOOK_RMW_WRITEBACK(pTos->nIdx,0);
	VmPopOperand(&pTos,1);
	break;
				 }
/* OP_SHL * * *
 *
 * Pop the top two elements from the stack.  Convert both elements
 * to integers.  Push back onto the stack the second element shifted
 * left by N bits where N is the top element on the stack.
 * Note: Only integer arithmetic is allowed.
 */
/* OP_SHR * * *
 *
 * Pop the top two elements from the stack.  Convert both elements
 * to integers.  Push back onto the stack the second element shifted
 * right by N bits where N is the top element on the stack.
 * Note: Only integer arithmetic is allowed.
 */
case PH7_OP_SHL:
case PH7_OP_SHR: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpShr(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/*  OP_SHL_STORE * * *
 *
 * Pop the top two elements from the stack.  Convert both elements
 * to integers.  Push back onto the stack the second element shifted
 * left by N bits where N is the top element on the stack.
 * Note: Only integer arithmetic is allowed.
 */
/* OP_SHR_STORE * * *
 *
 * Pop the top two elements from the stack.  Convert both elements
 * to integers.  Push back onto the stack the second element shifted
 * right by N bits where N is the top element on the stack.
 * Note: Only integer arithmetic is allowed.
 */
case PH7_OP_SHL_STORE:
case PH7_OP_SHR_STORE: {
	VmOpRc rcOp;
	/* php refuses a compound assignment THROUGH a string offset. */
	PH7_REJECT_STROFFSET_ASSIGNOP()
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpShrStore(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/* CAT:  P1 * *
 *
 * Pop P1 elements from the stack. Concatenate them togeher and push the result
 * back.
 */
case PH7_OP_CAT:{
	ph7_value *pNos,*pCur;
	if( pInstr->iP1 < 1 ){
		pNos = &pTos[-1];
	}else{
		pNos = &pTos[-pInstr->iP1+1];
	}
#ifdef UNTRUST
	if( pNos < pStack ){
		goto Abort;
	}
#endif
	/* Force a string cast (user-visible: warns on an array operand).
	 * php coerces the operands left to right, so the leftmost not-stringable
	 * object is the one that throws. */
	{
		sxi32 rcSv = PH7_MemObjToStringUV(pNos);
		PH7_DISPATCH_TOSTRING_RC(rcSv)
	}
	pCur = &pNos[1];
	{
		/* An operand may only BORROW a variable's bytes, and converting an object
		 * (__toString, and through its output an ob callback) or an array (its
		 * warning reaches the error handler) runs user code that can rewrite that
		 * variable and free the bytes. Every borrowed operand still to be read when
		 * the first such conversion runs owns them first -- the left one's first
		 * append would have copied them anyway. */
		ph7_value *pScan,*pOwn;
		for( pScan = pCur ; pScan <= pTos ; pScan++ ){
			if( pScan->iFlags & (MEMOBJ_OBJ|MEMOBJ_HASHMAP) ){
				SyBlobMakePrivate(&pNos->sBlob);
				for( pOwn = pScan + 1 ; pOwn <= pTos ; pOwn++ ){
					if( pOwn->sBlob.nFlags & SXBLOB_RDONLY ){
						SyBlobMakePrivate(&pOwn->sBlob);
					}
				}
				break;
			}
		}
	}
	{
		/* rcSv leaves the loop with the coercion status: the routing macro expands
		 * to a bare `break` here, which inside the while would fall THROUGH to the
		 * `pTos = pNos` below with a throw pending. Route it at case level. */
		sxi32 rcSv = SXRET_OK;
		while( pCur <= pTos ){
			rcSv = PH7_MemObjToStringUV(pCur);
			if( rcSv != SXRET_OK ){
				break;
			}
			/* Perform the concatenation */
			if( SyBlobLength(&pCur->sBlob) > 0 ){
				if( PH7_MemObjStringAppend(pNos,(const char *)SyBlobData(&pCur->sBlob),SyBlobLength(&pCur->sBlob)) != SXRET_OK ){
					/* Allocation failure: raise a fatal instead of a truncated concat */
					PH7_VmMemoryError(&(*pVm));
					goto Abort;
				}
			}
			SyBlobRelease(&pCur->sBlob);
			pCur++;
		}
		PH7_DISPATCH_TOSTRING_RC(rcSv)
	}
	pTos = pNos;
	break;
				}
/*  CAT_STORE: * * *
 *
 * Pop two elements from the stack. Concatenate them togeher and push the result
 * back.
 */
case PH7_OP_CAT_STORE:{
	ph7_value *pNos = &pTos[-1];
	ph7_value *pObj;
	sxu32 nIdx;
#ifdef UNTRUST
	if( pNos < pStack ){
		goto Abort;
	}
#endif
	/* php refuses a compound assignment THROUGH a string offset. */
	PH7_REJECT_STROFFSET_ASSIGNOP()
	/* Both operands become strings (user-visible), the LEFT one first, as php's
	 * concat_function converts them: `$arr .= $obj` warns "Array to string
	 * conversion" before the object's Error, `$obj .= $arr` throws without the
	 * warning -- and an operand that throws leaves the variable as it was. */
	nIdx = pTos->nIdx;
	/* Fast path: append straight into the lvalue's own (geometrically grown) buffer
	 * instead of copy-on-write-dup'ing the read-only-aliased stack value and then
	 * storing the whole buffer back twice. This turns `$s .= ...` (and the
	 * $a[$i] .= / $obj->prop .= forms) from O(n^2) into amortized O(1).
	 * Guards: a real owned slot; the right operand must NOT alias that same slot
	 * (`$s .= $s`, or a reference to it, would realloc the buffer out from under
	 * the source we copy from — references share the slot index, so one check
	 * covers both); and not a typed property, whose store-time type check/coercion
	 * must run before any mutation (left to the slow path).
	 * NOTE: the explicit `$s = $s . x` form (OP_CAT + OP_STORE) is not covered here
	 * and remains O(n^2) by design. */
	if( nIdx != SXU32_HIGH
	 && nIdx != pNos->nIdx
	 && (pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nIdx)) != 0
	 && !PH7_VM_STORE_FILTERED(pVm,nIdx) ){
		/* e.g. $x = 5; $x .= "a";  ->  "5a" (user-visible: warns if $x is an array,
		 * throws if it is a not-stringable object -- and then the lvalue keeps
		 * holding what it held, since the throw abandons the coercion). A
		 * non-string lvalue is converted as a COPY, so the right operand's own
		 * refusal leaves it untouched too. */
		if( (pObj->iFlags & MEMOBJ_STRING) == 0 ){
			ph7_value sLhs;
			sxi32 rcSv;
			PH7_MemObjInit(&(*pVm),&sLhs);
			PH7_MemObjStore(pObj,&sLhs);
			rcSv = PH7_MemObjToStringUV(&sLhs);
			if( rcSv == SXRET_OK ){
				rcSv = PH7_MemObjToStringUV(pNos);
			}
			if( rcSv == SXRET_OK ){
				PH7_MemObjStore(&sLhs,pObj);
			}
			PH7_MemObjRelease(&sLhs);
			PH7_DISPATCH_TOSTRING_RC(rcSv)
		}else if( pNos->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_OBJ) ){
			/* Converting an array or object runs user code -- the error handler
			 * the "Array to string conversion" warning reaches, a __toString() --
			 * and that code may write the variable. php concatenates onto the
			 * string it read BEFORE, and the write is lost. The variable lends
			 * out a read-only view of its own bytes meanwhile and takes the buffer
			 * back after, so the append still copies nothing. */
			SyBlob sKeep = pObj->sBlob;
			sxi32 rcSv;
			SyBlobReadOnly(&pObj->sBlob,SyBlobData(&sKeep),SyBlobLength(&sKeep));
			rcSv = PH7_MemObjToStringUV(pNos);
			PH7_MemObjRelease(pObj);
			SyBlobRelease(&pObj->sBlob); /* a NULL written there kept its buffer */
			pObj->sBlob = sKeep;
			MemObjSetType(pObj,MEMOBJ_STRING);
			PH7_DISPATCH_TOSTRING_RC(rcSv)
		}else{
			sxi32 rcSv = PH7_MemObjToStringUV(pNos);
			PH7_DISPATCH_TOSTRING_RC(rcSv)
		}
		if( SyBlobLength(&pNos->sBlob) > 0 ){
			if( PH7_MemObjStringAppend(pObj,(const char *)SyBlobData(&pNos->sBlob),SyBlobLength(&pNos->sBlob)) != SXRET_OK ){
				/* Allocation failure: the grow happens before the copy, so pObj
				 * keeps its prior valid contents — raise the fatal uncorrupted. */
				PH7_VmMemoryError(&(*pVm));
				goto Abort;
			}
		}
		/* Produce the expression result. A `.=` result is a temporary, never an
		 * addressable lvalue, so nIdx is SXU32_HIGH (otherwise `f($s .= "x")` with a
		 * by-ref param, or `&($s .= "x")`, would alias the live variable).
		 * In the dominant statement form `$s .= "x";` the result is discarded by the
		 * very next opcode (OP_POP), so we skip building it and leave the (harmless)
		 * RHS operand for the POP to drop — keeping the hot path allocation-free.
		 * Otherwise the result is consumed, so materialize an INDEPENDENT owned copy
		 * of the updated value: a read-only alias into pObj's buffer would dangle if
		 * the same slot is appended to again later in the statement
		 * (e.g. `($s .= "a") . ($s .= "b")` reallocs the buffer the first result
		 * still points at). Peeking pInstr+1 is safe: the compiler always emits a
		 * terminating OP_DONE, so it is in-bounds inside any non-DONE opcode. */
		if( (pInstr+1)->iOp != PH7_OP_POP ){
			PH7_MemObjStore(pObj,pNos);
		}
		/* A hooked lvalue's scratch slot was appended in place — dispatch the
		 * set side now (the consume reads the computed value from the slot). */
		PH7_HOOK_RMW_WRITEBACK(nIdx,0);
		pNos->nIdx = SXU32_HIGH;
		VmPopOperand(&pTos,1);
		break;
	}
	/* Slow path: read-only/typed/constant-attribute/self-aliasing lvalues. */
	/* Force a string cast (user-visible: warns if the lvalue is an array), the
	 * left operand -- a stack copy here -- first */
	{
		sxi32 rcSv = PH7_MemObjToStringUV(pTos);
		PH7_DISPATCH_TOSTRING_RC(rcSv)
	}
	{
		sxi32 rcSv = PH7_MemObjToStringUV(pNos);
		PH7_DISPATCH_TOSTRING_RC(rcSv)
	}
	/* Perform the concatenation (Reverse order) */
	if( SyBlobLength(&pNos->sBlob) > 0 ){
		if( PH7_MemObjStringAppend(pTos,(const char *)SyBlobData(&pNos->sBlob),SyBlobLength(&pNos->sBlob)) != SXRET_OK ){
			/* Allocation failure: raise a fatal before committing the store so
			 * no partially-concatenated value is written to the lvalue. */
			PH7_VmMemoryError(&(*pVm));
			goto Abort;
		}
	}
	/* Perform the store operation */
	if( pTos->nIdx == SXU32_HIGH ){
		/* A read-modify-write THROUGH a temporary: php drops it in silence. */
	}else if( (pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pTos->nIdx)) != 0 ){
		PH7_ENFORCE_TYPED_STORE(pTos->nIdx,pTos);
		PH7_MemObjStore(pTos,pObj);
	}
	PH7_HOOK_RMW_WRITEBACK(pTos->nIdx,0);
	PH7_MemObjStore(pTos,pNos);
	VmPopOperand(&pTos,1);
	break;
				}
/* OP_AND: * * *
 *
 * Pop two values off the stack.  Take the logical AND of the
 * two values and push the resulting boolean value back onto the
 * stack.
 */
/* OP_OR: * * *
 *
 * Pop two values off the stack.  Take the logical OR of the
 * two values and push the resulting boolean value back onto the
 * stack.
 */
case PH7_OP_LAND:
case PH7_OP_LOR: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpLor(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/*
 * OP_NULLC: * * *
 * Null coalescing operator '??'.
 * Pop two values (left=pNos, right=pTos). If left is not NULL, push left.
 * Otherwise push right. This is equivalent to: isset($a) ? $a : $b
 */
/*
 * OP_NULLC: * P2 *
 * Short-circuit null coalescing '??'.
 * If TOS is NOT null, jump to P2 (keeping TOS — the non-null value).
 * If TOS IS null, pop it and fall through to evaluate the RHS.
 */
case PH7_OP_NULLC: {
#ifdef UNTRUST
	if( pTos < pStack ){
		goto Abort;
	}
#endif
	if( (pTos->iFlags & MEMOBJ_NULL) == 0 ){
		/* Left is not null — keep it and skip the RHS */
		pc = pInstr->iP2 - 1; /* Jump (will be incremented by the loop) */
	}else{
		/* Left is null — discard it, fall through to evaluate RHS */
		VmPopOperand(&pTos, 1);
	}
	break;
}
/*
 * OP_NULLC_JMP: * P2 *
 * Null coalescing assignment short-circuit.
 * If TOS is NOT null, jump to P2 (keeping TOS as the expression result).
 * If TOS IS null, fall through with TOS retained — it carries the LHS's
 * nIdx so the upcoming NULLC_STORE can write back into the variable slot.
 */
case PH7_OP_NULLC_JMP: {
#ifdef UNTRUST
	if( pTos < pStack ){
		goto Abort;
	}
#endif
	if( (pTos->iFlags & MEMOBJ_NULL) == 0 ){
		pc = pInstr->iP2 - 1; /* Jump (will be incremented by the loop) —
		 * a pending ??= write-back entry armed by the preceding OP_MEMBER is
		 * dropped by the fetch-point sweep (the landing pc is past its
		 * OP_NULLC_STORE window): the skipped assign never dispatches. */
	}
	break;
}
/*
 * OP_NULLC_STORE: * * *
 * Null coalescing assignment store.
 * Stack: [..., LHS_null(nIdx=X), RHS_value]. Store RHS into aMemObj[X],
 * replace pNos with the RHS value, pop pTos. Leaves the RHS value as the
 * expression result.
 */
/*
 * OP_NULLSAFE_JMP: * P2 *
 * Nullsafe object operator short-circuit (PHP 8.0 `?->`).
 * Peek TOS (the object operand): if it is null, jump to P2 leaving NULL
 * on the stack as the result of the entire containing postfix chain. If
 * non-null, fall through without modifying the stack so the following
 * PH7_OP_MEMBER can consume the object as usual.
 */
case PH7_OP_NULLSAFE_JMP: {
#ifdef UNTRUST
	if( pTos < pStack ){
		goto Abort;
	}
#endif
	if( (pTos->iFlags & MEMOBJ_NULL) || pTos->iFlags == 0 ){
		/* Object operand is NULL (or uninitialized) — short-circuit. The
		 * NULL slot already on TOS becomes the chain's final value. */
		pc = pInstr->iP2 - 1; /* Jump (will be incremented by the loop) */
	}
	break;
}
case PH7_OP_NULLC_STORE: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpNullcStore(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/*
 * OP_SPREAD: * * *
 * Argument unpacking.  TOS must be an array (hashmap).
 * Replace TOS with the array's individual elements pushed onto the stack.
 * Records one VmSpreadRun per expansion so the CALL/NEW that consumes this
 * argument list can derive its own argument-count growth (VmSpreadOwnExtra) —
 * the CALL may not be the next instruction, and may be an inner call whose own
 * spreads must stay scoped to it.
 * The expansion tail is shared between the plain-array and the materialized
 * Traversable paths — see VmSpreadExpandMap right above the dispatch loop.
 */
case PH7_OP_SPREAD: {
#ifdef UNTRUST
	if( pTos < pStack ){
		goto Abort;
	}
#endif
	/* Traversable argument unpacking f(...$it): materialize the iterator into a
	 * temp array (positional values), then expand it onto the operand stack
	 * like an array. Materialising first leaves the stack untouched until the
	 * walk succeeds; values are deep-copied (PH7_MemObjStore) so the temp can
	 * be freed immediately. */
	if( VmValueIsTraversable(pVm,pTos) ){
		ph7_hashmap *pTmpMap = PH7_NewHashmap(&(*pVm),0,0);
		sxi32 rcW;
		if( pTmpMap == 0 ){ goto Abort; }
		rcW = PH7_VmIteratorWalk(&(*pVm),pTos,VmSpreadValuesStep,pTmpMap);
		if( rcW == PH7_EXCEPTION || rcW == PH7_ABORT ){
			sxi32 rcRoute = SXRET_OK; /* the throw already happened; route, do not re-raise */
			PH7_HashmapRelease(pTmpMap,TRUE);
			if( rcW == PH7_ABORT ){ goto Abort; }
			/* A bare `goto Exception` unwinds the whole invocation, which is right at a
			 * CALL boundary and wrong here: an argument list is mid-expression, so a
			 * try/catch around the call catches this and execution must RESUME after
			 * the catch. It did not — the catch ran and every statement after it was
			 * dropped, exit 0 (a throwing rewind()/key() in `f(...$it)` showed it long
			 * before the key screen made the path ordinary). */
			PH7_THROW_ROUTE_MIDEXPR(rcRoute)
		}
		/* Grow the operand stack if this expansion would overflow it (no longer a
		 * VM_STACK_GUARD cap). On OOM keep the old buffer and leave the source as a
		 * single argument — the historical bounded-fallback, now only under OOM. */
		if( !VmSpreadEnsureCapacity(pVm, pTmpMap->nEntry, &pStack, &pTos, &sState,
		                            pCallTop, ppBaseOwner, pnBaseCap) ){
			PH7_HashmapRelease(pTmpMap,TRUE);
			VmErrorFormat(&(*pVm), PH7_CTX_ERR,
				"Argument unpacking: out of memory while expanding %u elements",
				pTmpMap->nEntry);
			break;
		}
		/* The buffer may have MOVED (and grown): re-anchor the watermark at the whole
		 * new capacity rather than carry a pointer into the freed one. Conservative --
		 * this activation's teardown then sweeps everything -- and OP_SPREAD is rare. */
		pHigh = pStack + sState.nStackCap - 1;
		VmSpreadExpandMap(pVm, &pTos, pTmpMap, 0/*a Traversable's values are not the caller's slots*/);
		PH7_HashmapRelease(pTmpMap,TRUE);
		break;
	}
	if( pTos->iFlags & MEMOBJ_HASHMAP ){
		ph7_hashmap *pMap = (ph7_hashmap *)pTos->x.pOther;
		if( !VmSpreadEnsureCapacity(pVm, pMap->nEntry, &pStack, &pTos, &sState,
		                            pCallTop, ppBaseOwner, pnBaseCap) ){
			VmErrorFormat(&(*pVm), PH7_CTX_ERR,
				"Argument unpacking: out of memory while expanding %u elements",
				pMap->nEntry);
			break;
		}
		pHigh = pStack + sState.nStackCap - 1;   /* see the Traversable arm above */
		VmSpreadExpandMap(pVm, &pTos, pMap, pInstr->iP1 != 0);
		break;
	}
	/* Neither an array nor a Traversable: php refuses the unpack rather than
	 * passing the value as one ordinary argument, which is what this used to do —
	 * `f(...'str')` bound "str" to the first parameter and `new C(...null)` bound
	 * null, silently, on source php will not run. The argument site's class is
	 * TypeError for every type (the array-literal site keeps php's plain Error for
	 * a scalar). */
	{
		sxi32 rcBad = VmThrowSpreadError(&(*pVm),pTos,1);
		sxi32 rcRoute = SXRET_OK;
		if( rcBad == PH7_ABORT || rcBad == SXERR_ABORT ){
			goto Abort;
		}
		PH7_THROW_ROUTE_MIDEXPR(rcRoute)
	}
}
/*
 * OP_FLAG_SPREAD: * * *
 * Mark the value at TOS as a spread source for the next LOAD_MAP.
 * Used by array literal unpacking '[...$arr]'.
 */
case PH7_OP_FLAG_SPREAD: {
#ifdef UNTRUST
	if( pTos < pStack ){
		goto Abort;
	}
#endif
	if( pInstr->iP1 == 0 && (pTos->iFlags & MEMOBJ_HASHMAP) == 0 ){
		/* php unpacks as the element is reached (ADD_ARRAY_UNPACK), before the
		 * entries after it are evaluated: a Traversable is walked into an array
		 * right here -- its keys under the 8.1 rules -- and anything else that is
		 * no array is refused here. (A constant expression's walker leaves both
		 * to OP_LOAD_MAP, which spreads arrays only.) */
		if( VmValueIsTraversable(pVm,pTos) ){
			ph7_hashmap *pSpreadMap = PH7_NewHashmap(&(*pVm),0,0);
			sxi32 rcW;
			if( pSpreadMap == 0 ){
				goto Abort;
			}
			rcW = PH7_VmIteratorWalk(&(*pVm),pTos,VmSpreadMergeStep,pSpreadMap);
			if( rcW == PH7_EXCEPTION || rcW == PH7_ABORT ){
				sxi32 rcRoute = SXRET_OK; /* the throw already happened; route it */
				PH7_HashmapRelease(pSpreadMap,TRUE);
				if( rcW == PH7_ABORT ){ goto Abort; }
				PH7_THROW_ROUTE_MIDEXPR(rcRoute)
			}
			PH7_MemObjRelease(pTos);
			pTos->x.pOther = pSpreadMap;
			MemObjSetType(pTos,MEMOBJ_HASHMAP);
			pTos->nIdx = SXU32_HIGH;
		}else{
			sxi32 rcBad = VmThrowSpreadError(&(*pVm),pTos,0);
			sxi32 rcRoute = SXRET_OK;
			if( rcBad == SXERR_ABORT || rcBad == PH7_ABORT ){ goto Abort; }
			PH7_THROW_ROUTE_MIDEXPR(rcRoute)
		}
	}
	pTos->iFlags |= MEMOBJ_AUX_SPREAD;
	break;
}
/* OP_LXOR: * * *
 *
 * Pop two values off the stack. Take the logical XOR of the
 * two values and push the resulting boolean value back onto the
 * stack.
 * According to the PHP language reference manual:
 *  $a xor $b is evaluated to TRUE if either $a or $b is
 *  TRUE,but not both.
 */
case PH7_OP_LXOR:{
	ph7_value *pNos = &pTos[-1];
	sxi32 v = 0;
#ifdef UNTRUST
	if( pNos < pStack ){
		goto Abort;
	}
#endif
	/* Force a boolean cast */
	if((pTos->iFlags & MEMOBJ_BOOL) == 0 ){
		PH7_MemObjToBool(pTos);
	}
	if((pNos->iFlags & MEMOBJ_BOOL) == 0 ){
		PH7_MemObjToBool(pNos);
	}
	if( (pNos->x.iVal && !pTos->x.iVal) || (pTos->x.iVal && !pNos->x.iVal) ){
		v = 1;
	}
	VmPopOperand(&pTos,1);
	pTos->x.iVal = v;
	MemObjSetType(pTos,MEMOBJ_BOOL);
	break;
				 }
/* OP_EQ P1 P2 P3
 *
 * Pop the top two elements from the stack.  If they are equal, then
 * jump to instruction P2.  Otherwise, continue to the next instruction.
 * If P2 is zero, do not jump.  Instead, push a boolean 1 (TRUE) onto the
 * stack if the jump would have been taken, or a 0 (FALSE) if not.
 */
/* OP_NEQ P1 P2 P3
 *
 * Pop the top two elements from the stack. If they are not equal, then
 * jump to instruction P2. Otherwise, continue to the next instruction.
 * If P2 is zero, do not jump.  Instead, push a boolean 1 (TRUE) onto the
 * stack if the jump would have been taken, or a 0 (FALSE) if not.
 */
case PH7_OP_EQ:
case PH7_OP_NEQ: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpNeq(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/* OP_TEQ P1 P2 *
 *
 * Pop the top two elements from the stack. If they have the same type and are equal
 * then jump to instruction P2. Otherwise, continue to the next instruction.
 * If P2 is zero, do not jump. Instead, push a boolean 1 (TRUE) onto the
 * stack if the jump would have been taken, or a 0 (FALSE) if not.
 */
case PH7_OP_TEQ: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpTeq(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/* OP_TNE P1 P2 *
 *
 * Pop the top two elements from the stack.If they are not equal an they are not
 * of the same type, then jump to instruction P2. Otherwise, continue to the next
 * instruction.
 * If P2 is zero, do not jump. Instead, push a boolean 1 (TRUE) onto the
 * stack if the jump would have been taken, or a 0 (FALSE) if not.
 *
 */
case PH7_OP_TNE: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpTne(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/* OP_LT P1 P2 P3
 *
 * Pop the top two elements from the stack. If the second element (the top of stack)
 * is less than the first (next on stack),then jump to instruction P2.Otherwise
 * continue to the next instruction. In other words, jump if pNos<pTos.
 * If P2 is zero, do not jump.Instead, push a boolean 1 (TRUE) onto the
 * stack if the jump would have been taken, or a 0 (FALSE) if not.
 *
 */
/* OP_LE P1 P2 P3
 *
 * Pop the top two elements from the stack. If the second element (the top of stack)
 * is less than or equal to the first (next on stack),then jump to instruction P2.
 * Otherwise continue to the next instruction. In other words, jump if pNos<pTos.
 * If P2 is zero, do not jump.Instead, push a boolean 1 (TRUE) onto the
 * stack if the jump would have been taken, or a 0 (FALSE) if not.
 *
 */
case PH7_OP_LT:
case PH7_OP_LE: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpLe(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/* OP_GT P1 P2 P3
 *
 * Pop the top two elements from the stack. If the second element (the top of stack)
 * is greater than the first (next on stack),then jump to instruction P2.Otherwise
 * continue to the next instruction. In other words, jump if pNos<pTos.
 * If P2 is zero, do not jump.Instead, push a boolean 1 (TRUE) onto the
 * stack if the jump would have been taken, or a 0 (FALSE) if not.
 *
 */
/* OP_GE P1 P2 P3
 *
 * Pop the top two elements from the stack. If the second element (the top of stack)
 * is greater than or equal to the first (next on stack),then jump to instruction P2.
 * Otherwise continue to the next instruction. In other words, jump if pNos<pTos.
 * If P2 is zero, do not jump.Instead, push a boolean 1 (TRUE) onto the
 * stack if the jump would have been taken, or a 0 (FALSE) if not.
 *
 */
case PH7_OP_GT:
case PH7_OP_GE: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpGe(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/* OP_SPACESHIP * * *
 *
 * Pop the top two elements from the stack. Push an integer result:
 *   -1 if left < right
 *    0 if left == right
 *    1 if left > right
 * Uses loose comparison (type juggling), same as <, >, ==.
 */
case PH7_OP_SPACESHIP: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpSpaceship(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/*
 * OP_LOAD_REF * * *
 * Push the index of a referenced object on the stack.
 */
case PH7_OP_LOAD_REF: {
	sxu32 nIdx;
#ifdef UNTRUST
	if( pTos < pStack ){
		goto Abort;
	}
#endif
	if( pTos->iFlags & MEMOBJ_AUX_STROFFSET ){
		/* php: a string OFFSET cannot be either end of a reference. The value read
		 * out of a string still carries the BASE VARIABLE's slot index, so taking a
		 * reference to it aliased the WHOLE STRING — `$x = [&$s[1]]; $x[0] = "Z";`
		 * left $s === "Z". Same Error the `=&` and by-ref-argument paths raise. */
		rc = VmThrowFromVm(&(*pVm),"Error","Cannot create references to/from string offsets",
			sizeof("Cannot create references to/from string offsets")-1);
		PH7_MemObjRelease(pTos);
		MemObjSetType(pTos,MEMOBJ_NULL);
		pTos->nIdx = SXU32_HIGH;
		PH7_DISPATCH_ENFORCE_RC(rc)
		break;
	}
	/* Extract memory object index */
	nIdx = pTos->nIdx;
	if( nIdx != SXU32_HIGH /* Not a constant */ ){
		/* Nullify the object */
		PH7_MemObjRelease(pTos);
		/* Mark as constant and store the index on the top of the stack */
		pTos->x.iVal = (sxi64)nIdx;
		pTos->nIdx = SXU32_HIGH;
		pTos->iFlags = MEMOBJ_INT|MEMOBJ_REFERENCE;
	}
	break;
					  }
/*
 * OP_STORE_REF * * P3
 * Perform an assignment operation by reference.
 */
case PH7_OP_STORE_REF: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpStoreRef(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/*
 * OP_UPLINK P1 * *
 * Link a variable to the top active VM frame.
 * This is used to implement the 'global' PHP construct.
 */
case PH7_OP_UPLINK: {
	if( pVm->pFrame->pParent ){
		ph7_value *pLink = &pTos[-pInstr->iP1+1];
		SyString sName;
		/* rcSv carries the coercion status OUT of the loop: the routing macro is a
		 * bare `break` here, which would only leave the while and then pop the
		 * operands with a throw pending. */
		sxi32 rcSv = SXRET_OK;
		/* Perform the link */
		while( pLink <= pTos ){
			/* Force a string cast — global $$arr link name (user-visible) */
			rcSv = PH7_MemObjToStringUV(pLink);
			if( rcSv != SXRET_OK ){
				break;
			}
			SyStringInitFromBuf(&sName,SyBlobData(&pLink->sBlob),SyBlobLength(&pLink->sBlob));
			VmFrameLink(&(*pVm),&sName);   /* `global ${''}` included */
			pLink++;
		}
		PH7_DISPATCH_TOSTRING_RC(rcSv)
	}else{
		/* In the global scope there is nothing to link to -- but php's `global $x`
		 * still binds $x to the global of that name, so a missing one now EXISTS
		 * (null): no "Undefined variable" after it, and get_defined_vars() lists
		 * it. */
		ph7_value *pLink = &pTos[-pInstr->iP1+1];
		sxi32 rcSv = SXRET_OK;
		SyString sName;
		while( pLink <= pTos ){
			rcSv = PH7_MemObjToStringUV(pLink);
			if( rcSv != SXRET_OK ){
				break;
			}
			SyStringInitFromBuf(&sName,SyBlobData(&pLink->sBlob),SyBlobLength(&pLink->sBlob));
			(void)VmExtractMemObj(&(*pVm),&sName,TRUE,TRUE);
			pLink++;
		}
		PH7_DISPATCH_TOSTRING_RC(rcSv)
	}
	VmPopOperand(&pTos,pInstr->iP1);
	break;
					}
/*
 * OP_LOAD_EXCEPTION * P2 P3
 * Push an exception in the corresponding container so that
 * it can be thrown later by the OP_THROW instruction.
 */
case PH7_OP_LOAD_EXCEPTION: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpLoadException(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/*
 * OP_POP_EXCEPTION * * P3
 * Pop a previously pushed exception from the corresponding container.
 */
case PH7_OP_POP_EXCEPTION: {
	ph7_exception *pCompiledExc = (ph7_exception *)pInstr->p3;
	VmFrame *pBodyFrame;
	/* BYTECODE stage 2b: the stack holds ACTIVATIONS — pop ours when it is on
	 * top (matched by compiled origin). pException == NULL means this try's
	 * activation was already consumed (an in-place catch handled a throw and
	 * ran the finally itself); compiled fields keep coming from p3. */
	ph7_exception *pException = 0;
	if( SySetUsed(&pVm->aException) > 0 ){
		ph7_exception **apTop = (ph7_exception **)SySetBasePtr(&pVm->aException);
		ph7_exception *pTop = apTop[SySetUsed(&pVm->aException) - 1];
		/* Same compiled origin is NOT enough: under recursion, when THIS
		 * level's activation was already consumed by an in-place catch (the
		 * resume lands right here), the top can be an OUTER level's activation
		 * of the same lexical try — popping it would run that level's finally
		 * early and orphan its handler (probed: recursive try/catch/finally
		 * lost the outer catch entirely). The activation must also belong to
		 * the CURRENT body frame. */
		if( VmExcMatches(pTop,pCompiledExc)
		 && pTop->pFrame == VmSkipExceptionFrames(pVm->pFrame) ){
			pException = pTop;
			(void)SySetPop(&pVm->aException);
		}
	}
	if( pCompiledExc->iInlined ){
		/* ROOT C: end of a try body or a catch body on the NORMAL (non-throwing) path.
		 * Pop this try's handler off aException so a throw in the finally propagates to
		 * an outer handler. With a finally, seed a FALLTHROUGH action and KEEP the
		 * transparent frame (OP_END_FINALLY leaves it after the finally runs); the
		 * compiler-emitted JMP falls into the finally. Without a finally, this is the
		 * whole exit: leave the frame and let the JMP reach the post-construct landing. */
		VmExcRelease(&(*pVm),pException); /* activation consumed (may be NULL) */
		if( pCompiledExc->iHasFinally ){
			VmFinallyAction sAct;
			SyZero(&sAct,sizeof(sAct));
			sAct.eKind = PH7_FA_FALLTHROUGH;
			sAct.iNextPc = pCompiledExc->iEndCatchPc;
			SySetPut(&pVm->aFinallyAction,(const void *)&sAct);
			/* keep the transparent frame for OP_END_FINALLY */
		}else if( pVm->pFrame->iFlags & VM_FRAME_EXCEPTION ){
			VmLeaveFrame(&(*pVm));
		}
		break;
	}
	/* Leave the exception frame. It is normally on top here (a try that fell through
	 * normally, or the frame VmRecordedResume left for an in-place catch). But for a
	 * RESUMED generator/fiber body whose yield was inside this try, that exception
	 * frame was discarded at suspend (VmStartCtx/VmResumeCtx save only the body frame),
	 * so pVm->pFrame is the coroutine body itself — popping it would destroy the
	 * coroutine (and defeat the bHasRet materialization just below, which must see the
	 * body). Only leave a genuine exception frame. */
	/* ...and never THIS exec's own entry frame. A catch body runs as a
	 * mini-program entered on the transparent catch frame, which carries
	 * VM_FRAME_EXCEPTION too; a try nested inside that catch body whose own
	 * exception frame is already gone then popped the mini-program's entry
	 * frame instead, and this body's terminal OP_DONE read it back (bHasRet)
	 * after it had been freed. An exec never owns the teardown of the frame it
	 * was entered on -- whoever entered it does. */
	if( (pVm->pFrame->iFlags & VM_FRAME_EXCEPTION) && pVm->pFrame != sState.pEntryFrame ){
		VmLeaveFrame(&(*pVm));
	}
	/* Execute the finally block if present and not already executed by the
	 * catch path. No live activation (pException == NULL) means an in-place
	 * catch consumed it — and that path runs the finally itself — so skip. */
	if( pException && pCompiledExc->iHasFinally && !pException->iFinallyDone ){
		sxi32 rcFinally;
		VmExcRelease(&(*pVm),pException);
		pException = 0;
		rcFinally = VmLocalExec(&(*pVm),&pCompiledExc->sFinally,0,TRUE);
		if( rcFinally == SXERR_ABORT ){
			goto Abort;
		}
		if( rcFinally == PH7_EXCEPTION ){
			/* The finally threw past itself. If an enclosing try IN THIS function
			 * caught the new exception in place, resume at its landing pad;
			 * otherwise it was caught at an outer frame, so unwind this function. */
			sxi32 iResumePc;
			if( VmRecordedResume(pVm,&iResumePc,sState.pEntryFrame,aInstr) ){
				pc = iResumePc;
				break;
			}
			goto Exception;
		}
	}
	VmExcRelease(&(*pVm),pException); /* no-finally / already-done paths (may be NULL) */
	pBodyFrame = VmSkipExceptionFrames(pVm->pFrame);
	if( pBodyFrame->bHasRet ){
		/* `return` inside the finally (normal try completion) returns from the
		 * function. The return targets the body frame this try belongs to. Drain
		 * outer finally blocks first, then — only in the real function body
		 * (sState.pEntryFrame IS that body) — materialize; inside a mini-program (an inline
		 * try within a catch/finally) propagate outward so the owning body returns. */
		sxu32 nParkedGen = pBodyFrame->nRetGen;
		ph7_class_instance *pPendBefore = pVm->pPendingException;
		rc = VmDrainFinally(&(*pVm),sState.nExceptionBase);
		if( rc == SXERR_ABORT ){
			goto Abort;
		}
		if( rc == SXRET_OK && pVm->pPendingException && pVm->pPendingException != pPendBefore
		 && pBodyFrame->bHasRet && pBodyFrame->nRetGen == nParkedGen ){
			VmClearFramePending(pBodyFrame); /* a deferred throw supersedes it (above) */
		}
		if( rc == PH7_EXCEPTION ){
			/* An outer finally threw: the return is discarded, and dropped, as at a
			 * `return` statement's own drain (OP_DONE above). */
			sxi32 iRpF;
			if( pBodyFrame->bHasRet && pBodyFrame->nRetGen == nParkedGen ){
				VmClearFramePending(pBodyFrame);
			}
			if( VmRecordedResume(pVm,&iRpF,sState.pEntryFrame,aInstr) ){
				/* ...and a catch of THIS body already took it in place: the body
				 * goes on after that catch */
				pc = iRpF;
				break;
			}
			goto Exception;
		}
		if( !sState.bReturnPropagates ){
			VmMaterializeCatchReturn(&(*pVm),sState.pResult,sState.pEntryFrame);
		}
		goto Done;
	}
	if( pBodyFrame->nCatchJmpPc > 0 ){
		/* A `break`/`continue` inside the catch (OP_CATCH_JMP) parked its loop-exit
		 * target on this body frame, and this is a landing pad on its way out. */
		if( pBodyFrame->nCatchJmpLevels > 1 ){
			/* Still one or more detached bodies out from the target's array — this try
			 * was declared INSIDE another catch/finally mini-program. End this one and
			 * let the park travel outward; the next landing pad decrements again. */
			pBodyFrame->nCatchJmpLevels--;
			goto Done;
		}
		if( pBodyFrame->nCatchJmpCross > 0 ){
			/* Enclosing trys between the catch and the loop: the jump lands past their
			 * OP_POP_EXCEPTION, so run their finally (and leave their frames) here. */
			sxu32 nCross = pBodyFrame->nCatchJmpCross;
			pBodyFrame->nCatchJmpCross = 0;
			rc = VmDrainCrossedTrys(&(*pVm),nCross,sState.nExceptionBase);
			if( rc == SXERR_ABORT ){
				goto Abort;
			}
			if( rc == PH7_EXCEPTION ){
				/* A drained finally threw past itself — it supersedes the loop exit. */
				pBodyFrame->nCatchJmpPc = 0;
				goto Exception;
			}
		}
		pc = (sxi32)pBodyFrame->nCatchJmpPc - 1;
		pBodyFrame->nCatchJmpPc = 0;
		break;
	}
	break;
							}
/*
 * OP_CATCH_JMP P1(levels,cross) P2(target pc) *
 * Jump to iP2, leaving the try/catch structures iP1 describes (PH7_CATCH_JMP_P1).
 *
 * CROSS enclosing trys are being left without reaching their OP_POP_EXCEPTION, so this
 * runs their finallys itself. LEVELS says whether the target is even addressable from
 * here: 0 means it is in this same array (a `goto` out of a try body) and the jump is
 * taken on the spot; above 0 the jump starts inside a DETACHED catch/finally
 * mini-program whose array is not the target's, so the target is PARKED on the owning
 * body's frame and this mini-program ends — mirroring how an explicit `return` in a
 * catch parks on sRet at OP_DONE above. VmThrowException then runs this try's finally
 * and returns; the resume lands on the try's OP_POP_EXCEPTION, which decrements LEVELS
 * and either re-parks (another mini-program out) or takes the jump.
 */
case PH7_OP_CATCH_JMP: {
	VmFrame *pTgt;
	if( PH7_CATCH_JMP_LEVELS(pInstr->iP1) == 0 ){
		/* No detached body to leave — a `goto` whose target is in THIS array, but which
		 * jumps out of one or more enclosing trys. Nothing to park: run their finallys
		 * (a bare jump would leave them to fire at teardown) and go. */
		rc = VmDrainCrossedTrys(&(*pVm),PH7_CATCH_JMP_CROSS(pInstr->iP1),sState.nExceptionBase);
		if( rc == SXERR_ABORT ){
			goto Abort;
		}
		if( rc == PH7_EXCEPTION ){
			/* A drained finally threw past itself — it supersedes the jump. An
			 * enclosing try in THIS function that caught it in place resumes at its
			 * landing pad (where a return its catch made is materialized). */
			sxi32 iResumePc;
			if( VmRecordedResume(pVm,&iResumePc,sState.pEntryFrame,aInstr) ){
				pc = iResumePc;
				break;
			}
			goto Exception;
		}
		if( VmSkipExceptionFrames(pVm->pFrame)->bHasRet ){
			/* ...and so does a `return` one of them made: the body returns (the
			 * main script ends) instead of landing on the target */
			if( !sState.bReturnPropagates ){
				VmMaterializeCatchReturn(&(*pVm),sState.pResult,sState.pEntryFrame);
			}
			goto Done;
		}
		pc = (sxi32)pInstr->iP2 - 1;
		break;
	}
	pTgt = VmSkipExceptionFrames(pVm->pFrame);
	pTgt->nCatchJmpPc = (sxu32)pInstr->iP2;
	pTgt->nCatchJmpLevels = PH7_CATCH_JMP_LEVELS(pInstr->iP1);
	pTgt->nCatchJmpCross = PH7_CATCH_JMP_CROSS(pInstr->iP1);
	/* A try opened INSIDE this catch body that the jump crosses had its finally run by
	 * the compiler-emitted OP_POP_EXCEPTION; drain anything still pending here. */
	rc = VmDrainFinally(&(*pVm),sState.nExceptionBase);
	if( rc == SXERR_ABORT ){
		goto Abort;
	}
	if( rc == PH7_EXCEPTION ){
		/* A drained finally threw past itself — it discards this jump. */
		pTgt->nCatchJmpPc = 0;
		goto Exception;
	}
	goto Done;
					   }
/*
 * OP_CATCH iP1(catch-index) * P3(ph7_exception)
 * ROOT C: entry of an inline catch body. Bind the in-flight exception (held on
 * pException->pInflight by VmThrowInline) into the catch variable, resolved in the
 * enclosing body's scope (PHP: a catch shares the surrounding variable scope).
 */
case PH7_OP_CATCH: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpCatch(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/*
 * OP_END_FINALLY * P3(ph7_exception)
 * ROOT C: terminate an inline finally. Leave the try's transparent frame and dispatch
 * the pending action queued when the finally was entered (fall-through / re-throw /
 * return / break-continue). A return/break threads out through each enclosing finally
 * via pException->iNextFinallyPc.
 */
case PH7_OP_END_FINALLY: {
	ph7_exception *pExc = (ph7_exception *)pInstr->p3;
	VmFinallyAction sAct;
	int eKind = PH7_FA_FALLTHROUGH;
	/* Leave the try's transparent frame kept alive across the finally. */
	if( pVm->pFrame->iFlags & VM_FRAME_EXCEPTION ){
		VmLeaveFrame(&(*pVm));
	}
	if( SySetUsed(&pVm->aFinallyAction) > 0 ){
		VmFinallyAction *aA = (VmFinallyAction *)SySetBasePtr(&pVm->aFinallyAction);
		sAct = aA[SySetUsed(&pVm->aFinallyAction) - 1];
		(void)SySetPop(&pVm->aFinallyAction);
		eKind = sAct.eKind;
	}else{
		SyZero(&sAct,sizeof(sAct));
		sAct.iNextPc = pExc->iEndCatchPc;
	}
	if( eKind == PH7_FA_FALLTHROUGH ){
		pc = (sxi32)(sAct.iNextPc ? sAct.iNextPc : pExc->iEndCatchPc) - 1;
		break;
	}else if( eKind == PH7_FA_DRAIN ){
		/* The finally VmDrainFinally entered on its own: that run ends here. */
		goto Done;
	}else if( eKind == PH7_FA_JMP ){
		/* break/continue: run the remaining crossed finallys, then take the jump. */
		sxu32 iFpc = 0;
		int nCross = sAct.nCross;
		if( VmFinallyAdvance(&(*pVm),aInstr,&nCross,&iFpc) ){
			sAct.nCross = nCross;
			SySetPut(&pVm->aFinallyAction,(const void *)&sAct);
			pc = (sxi32)iFpc - 1;
			break;
		}
		pc = (sxi32)sAct.iNextPc - 1;
		break;
	}else if( eKind == PH7_FA_RETHROW ){
		ph7_class_instance *pRe = sAct.pExc;
		sxi32 _iRpE;
		rc = VmThrowException(&(*pVm),pRe);
		if( pRe ){ PH7_ClassInstanceUnref(pRe); }
		if( rc == SXERR_ABORT ){ goto Abort; }
		PH7_INLINE_RESUME_BREAK()
		if( VmRecordedResume(pVm,&_iRpE,sState.pEntryFrame,aInstr) ){ pc = _iRpE; break; }
		goto Exception;
	}else{ /* PH7_FA_RETURN */
		sxu32 iFpc = 0;
		int nCross = sAct.nCross;
		if( VmFinallyAdvance(&(*pVm),aInstr,&nCross,&iFpc) ){
			/* Thread the return through the next enclosing finally. */
			sAct.nCross = nCross;
			SySetPut(&pVm->aFinallyAction,(const void *)&sAct);
			pc = (sxi32)iFpc - 1;
			break;
		}
		/* No enclosing finally left: materialize the return from this body. */
		if( sAct.bHasRetVal && sState.pResult ){
			PH7_MemObjStore(&sAct.sRet,sState.pResult);
		}
		PH7_MemObjRelease(&sAct.sRet);
		goto Done;
	}
						 }
/*
 * OP_SET_FINALLY_RET iP1(hasVal) * P3(ph7_exception first finally)
 * ROOT C: a `return` inside an inline try/catch. Pop the return value (if any) into a
 * pending RETURN action and enter the innermost enclosing finally (p3->iFinallyPc);
 * OP_END_FINALLY threads it out through the finally chain and then returns.
 */
case PH7_OP_SET_FINALLY_RET: {
	VmFinallyAction sAct;
	sxu32 iFpc = 0;
	int nCross = -1; /* a return crosses every enclosing finally in this function */
	SyZero(&sAct,sizeof(sAct));
	sAct.eKind = PH7_FA_RETURN;
	sAct.pTargetBody = (void *)VmSkipExceptionFrames(pVm->pFrame);
	PH7_MemObjInit(pVm,&sAct.sRet);
	if( pInstr->iP1 && pTos >= pStack ){
		PH7_MemObjStore(pTos,&sAct.sRet);
		sAct.bHasRetVal = 1;
		VmPopOperand(&pTos,1);
	}
	if( VmFinallyAdvance(&(*pVm),aInstr,&nCross,&iFpc) ){
		sAct.nCross = nCross;
		SySetPut(&pVm->aFinallyAction,(const void *)&sAct);
		pc = (sxi32)iFpc - 1;
		break;
	}
	/* No enclosing finally left: return now. */
	if( sAct.bHasRetVal && sState.pResult ){
		PH7_MemObjStore(&sAct.sRet,sState.pResult);
	}
	PH7_MemObjRelease(&sAct.sRet);
	goto Done;
						 }
/*
 * OP_SET_FINALLY_JMP iP2(target pc) * P3(ph7_exception first finally)
 * ROOT C: a `break`/`continue` crossing an inline try-with-finally. Queue a JMP action
 * (resume at iP2 after the finally chain) and enter the innermost enclosing finally.
 */
case PH7_OP_SET_FINALLY_JMP: {
	VmFinallyAction sAct;
	sxu32 iFpc = 0;
	int nCross = (int)pInstr->iP1; /* number of enclosing trys to cross to reach the loop */
	SyZero(&sAct,sizeof(sAct));
	sAct.eKind = PH7_FA_JMP;
	sAct.iNextPc = pInstr->iP2;
	if( VmFinallyAdvance(&(*pVm),aInstr,&nCross,&iFpc) ){
		sAct.nCross = nCross;
		SySetPut(&pVm->aFinallyAction,(const void *)&sAct);
		pc = (sxi32)iFpc - 1;
		break;
	}
	/* No finally among the crossed trys: just take the break/continue jump. */
	pc = (sxi32)sAct.iNextPc - 1;
	break;
						 }
/*
 * OP_THROW * P2 *
 * Throw an user exception.
 */
case PH7_OP_THROW: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpThrow(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/*
 * OP_FOREACH_INIT * P2 P3
 * Prepare a foreach step.
 */
case PH7_OP_FOREACH_INIT: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	{
		VmFrame *pWalkFrame = VmSkipExceptionFrames(pVm->pFrame);
		ph7_foreach_info *pBusyIn = pWalkFrame->pBusyWalk;
		pWalkFrame->pBusyWalk = (ph7_foreach_info *)pInstr->p3;
		rcOp = VmExecOpForeachInit(&(*pVm),&sState,pInstr);
		pWalkFrame->pBusyWalk = pBusyIn;
	}
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/*
 * OP_FOREACH_STEP * P2 P3
 * Perform a foreach step. Jump to P2 at the end of the step.
 */
case PH7_OP_FOREACH_STEP: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	{
		VmFrame *pWalkFrame = VmSkipExceptionFrames(pVm->pFrame);
		ph7_foreach_info *pBusyIn = pWalkFrame->pBusyWalk;
		pWalkFrame->pBusyWalk = (ph7_foreach_info *)pInstr->p3;
		rcOp = VmExecOpForeachStep(&(*pVm),&sState,pInstr);
		pWalkFrame->pBusyWalk = pBusyIn;
	}
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
						  }
/*
 * OP_FOREACH_FREE * * P3
 * End this activation's walk of the foreach statement P3 (see VmExecOpForeachFree).
 */
case PH7_OP_FOREACH_FREE: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpForeachFree(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
						  }
/*
 * OP_MEMBER P1 P2
 * Load class attribute/method on the stack.
 */
case PH7_OP_MEMBER: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpMember(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/*
 * OP_NEW P1 * * *
 *  Create a new class instance (Object in the PHP jargon) and push that object on the stack.
 */
case PH7_OP_NEW: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpNew(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/*
 * OP_CLONE * * *
 * Perfome a clone operation.
 */
case PH7_OP_CLONE: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpClone(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/*
 * OP_SWITCH * * P3
 *  This is the bytecode implementation of the complex switch() PHP construct.
 */
case PH7_OP_SWITCH: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpSwitch(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/*
 * OP_MATCH * * P3
 *  PHP 8.0 match expression. P3 points to a ph7_match struct holding
 *  the compiled arms. On entry, the subject is on top of the stack.
 *  On exit, the stack slot holds the matched arm's result value.
 *  Comparison is strict (===). No fallthrough. When no arm matches and
 *  no default is present, a fatal UnhandledMatchError is raised.
 */
case PH7_OP_MATCH: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpMatch(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/*
 * OP_STATIC * P2 *
 *  Bind the running function's static variable P2 where its `static`
 *  statement runs, initializing it the first time (see VmExecOpStatic).
 */
case PH7_OP_STATIC: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpStatic(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }
/*
 * OP_YIELD P1 P2 *
 *  Yield a value from a generator function.
 *  P1=1 if value on stack, P1=0 for bare yield.
 *  P2 bit 1 if key=>value syntax (key below value on stack).
 *  P2 bit 2 if the function returns by reference and the compiler saw no
 *  variable in the value (EXPR_FLAG_RETURN_REF).
 */
case PH7_OP_YIELD: {
	ph7_generator *pGen;
	if( pVm->pActiveCtx == 0 || pVm->pActiveCtx->pPrivate == 0 ){
		VmErrorFormat(&(*pVm), PH7_CTX_ERR, "Cannot use yield outside of a generator");
		goto Abort;
	}
	if( pVm->pActiveCtx->bClosing ){
		/* A `finally` reached while VmCloseCtx force-drives this destroyed generator's
		 * pending finallys tried to yield — PHP forbids it. */
		if( VmThrowFixedError(&(*pVm), "Error",
			"Cannot yield from finally in a force-closed generator") == PH7_ABORT ){
			goto Abort;
		}
		goto Exception;
	}
	pGen = (ph7_generator *)pVm->pActiveCtx->pPrivate;
	pGen->nYieldIdx = SXU32_HIGH;
	if( pInstr->iP1 && pVm->pActiveCtx->pFunc && (pVm->pActiveCtx->pFunc->iFlags & VM_FUNC_REF_RETURN) ){
		/* A `function &` generator hands out the VARIABLE it yields, and php says
		 * so when there is none -- a literal, a temporary, a by-value call --
		 * whoever walks it and however. A bare `yield` has nothing to say. */
		if( pTos->iFlags & MEMOBJ_AUX_STROFFSET ){
			/* a string OFFSET is fetched for writing there, which php refuses as
			 * every other reference to one (OP_LOAD_REF, a by-reference return) */
			rc = VmThrowFromVm(&(*pVm),"Error","Cannot create references to/from string offsets",
				sizeof("Cannot create references to/from string offsets")-1);
			if( rc == PH7_ABORT || rc == SXERR_ABORT ) goto Abort;
			VmPopOperand(&pTos,(pInstr->iP2 & 1) ? 2 : 1);
			/* raised mid-statement in the generator's body: a try around the
			 * yield there catches it */
			PH7_THROW_ROUTE_MIDEXPR(rc)
		}
		if( (pInstr->iP2 & 2) || pTos->nIdx == SXU32_HIGH ){
			PH7_VmThrowError(&(*pVm),0,PH7_CTX_NOTICE,
				"Only variable references should be yielded by reference");
		}else{
			pGen->nYieldIdx = pTos->nIdx;
		}
	}
	if( pInstr->iP2 & 1 ){
		/* yield $key => $value: value on top, key below */
#ifdef UNTRUST
		if( pTos < &pStack[1] ) goto Abort;
#endif
		PH7_MemObjStore(pTos, &pGen->sYieldValue);
		VmPopOperand(&pTos, 1);
		PH7_MemObjStore(pTos, &pGen->sYieldKey);
		VmPopOperand(&pTos, 1);
		/* If explicit key is integer, advance iImplicitKey past it (PHP compat) */
		if( pGen->sYieldKey.iFlags & MEMOBJ_INT ){
			sxi64 nKey = pGen->sYieldKey.x.iVal;
			if( nKey >= pGen->iImplicitKey ){
				pGen->iImplicitKey = nKey + 1;
			}
		}
	}else if( pInstr->iP1 ){
		/* yield $value */
#ifdef UNTRUST
		if( pTos < pStack ) goto Abort;
#endif
		PH7_MemObjStore(pTos, &pGen->sYieldValue);
		VmPopOperand(&pTos, 1);
		/* Auto-increment key */
		PH7_MemObjRelease(&pGen->sYieldKey);
		pGen->sYieldKey.x.iVal = pGen->iImplicitKey++;
		MemObjSetType(&pGen->sYieldKey, MEMOBJ_INT);
	}else{
		/* Bare yield — null value, auto-increment key */
		PH7_MemObjRelease(&pGen->sYieldValue);
		PH7_MemObjRelease(&pGen->sYieldKey);
		pGen->sYieldKey.x.iVal = pGen->iImplicitKey++;
		MemObjSetType(&pGen->sYieldKey, MEMOBJ_INT);
	}
	/* Suspend execution — resume will push the send() value as the yield result */
	VmSuspendCtx(pVm, pVm->pActiveCtx, pc + 1, (sxi32)(pTos - pStack));
	goto Suspend;
}
/*
 * OP_YIELD_FROM * * *
 *
 * Generator delegation: `yield from <iterable>`. Re-yield every (key,value) of an
 * array/Traversable/Generator from the OUTER generator, preserving the inner
 * keys; the expression evaluates to the inner Generator's return value (or NULL).
 *
 * This opcode is RE-ENTRANT: it suspends back to its own pc and, on each resume,
 * advances the per-instance delegate cursor stored on the exec context (never the
 * shared foreach aStep, so independent generator instances cannot clash). The
 * iterable operand is consumed on first entry; the expression result is pushed at
 * exhaustion — net stack effect +1, identical to OP_YIELD.
 */
case PH7_OP_YIELD_FROM: {
	ph7_generator *pGenFrom;
	ph7_exec_ctx *pCtxFrom;
	ph7_value sKey,sVal;
	sxi32 rcm = SXRET_OK;   /* delegate iterator-method status */
	int bExhausted = 0;
	if( pVm->pActiveCtx == 0 || pVm->pActiveCtx->pPrivate == 0 ){
		VmErrorFormat(&(*pVm),PH7_CTX_ERR,"Cannot use \"yield from\" outside of a generator");
		goto Abort;
	}
	if( pVm->pActiveCtx->bClosing ){
		/* A `yield from` reached while VmCloseCtx force-drives this destroyed
		 * generator's pending finallys — PHP forbids it (distinct message from a
		 * bare `yield`, mirroring the OP_YIELD guard above). */
		if( VmThrowFixedError(&(*pVm), "Error",
			"Cannot use \"yield from\" in a force-closed generator") == PH7_ABORT ){
			goto Abort;
		}
		goto Exception;
	}
	pCtxFrom = pVm->pActiveCtx;
	pGenFrom = (ph7_generator *)pCtxFrom->pPrivate;
	PH7_MemObjInit(pVm,&sKey);
	PH7_MemObjInit(pVm,&sVal);
	if( pCtxFrom->iDelegateState == 0 ){
		/* First entry: classify the iterable on the stack top. */
		int bIterable = 1;
#ifdef UNTRUST
		if( pTos < pStack ){ goto Abort; }
#endif
		if( pTos->iFlags & MEMOBJ_HASHMAP ){
			PH7_MemObjStore(pTos,&pCtxFrom->sDelegate);
			pCtxFrom->pDelegateNode = PH7_HashmapFirst(((ph7_hashmap *)pCtxFrom->sDelegate.x.pOther));
			pCtxFrom->iDelegateState = 1;
		}else if( pTos->iFlags & MEMOBJ_OBJ ){
			ph7_class_instance *pThis = (ph7_class_instance *)pTos->x.pOther;
			ph7_class *pIterCls = PH7_VmExtractClass(&(*pVm),"Iterator",sizeof("Iterator")-1,FALSE,0);
			ph7_generator *pNewGen = (pVm->pGeneratorClass && PH7_VmInstanceOf(pThis->pClass,pVm->pGeneratorClass))
				? VmGeneratorExtractCtx(&(*pVm),pTos) : 0;
			ph7_generator *pLeaf = pNewGen;
			sxu32 nHop = 0;
			/* follow the source's own delegation to its leaf, the generator a resume
			 * of it would actually run */
			while( pLeaf && pLeaf != pGenFrom && pLeaf->pCtx && pLeaf->pCtx->iDelegateState == 3
			 && nHop++ < 100000 ){
				pLeaf = VmGeneratorExtractCtx(&(*pVm),&pLeaf->pCtx->sDelegate);
			}
			if( pNewGen && ((pNewGen->pCtx && pNewGen->pCtx->iState == PH7_CTX_STATE_RUNNING)
			 || pLeaf == pGenFrom) ){
				/* the generator running now -- or one whose delegation chain ends at
				 * it -- cannot be its own source (zend_generator_get_current): a
				 * cycle of delegations would have no generator left to run */
				VmPopOperand(&pTos,1);
				rc = VmThrowFromVm(&(*pVm),"Error",
					"Impossible to yield from the Generator being currently run",
					sizeof("Impossible to yield from the Generator being currently run")-1);
				rcm = (rc == SXERR_ABORT) ? PH7_ABORT : PH7_EXCEPTION;
				goto yf_propagate;
			}
			if( pVm->pGeneratorClass && PH7_VmInstanceOf(pThis->pClass,pVm->pGeneratorClass) ){
				PH7_MemObjStore(pTos,&pCtxFrom->sDelegate);
				pCtxFrom->iDelegateState = 3;
			}else if( pIterCls && PH7_VmInstanceOf(pThis->pClass,pIterCls) ){
				PH7_MemObjStore(pTos,&pCtxFrom->sDelegate);
				pCtxFrom->iDelegateState = 2;
			}else{
				ph7_class *pAggCls = PH7_VmExtractClass(&(*pVm),"IteratorAggregate",
					sizeof("IteratorAggregate")-1,FALSE,0);
				if( pAggCls && PH7_VmInstanceOf(pThis->pClass,pAggCls) ){
					/* Delegate to the Iterator returned by getIterator() */
					ph7_value sIt;
					PH7_MemObjInit(pVm,&sIt);
					rcm = VmIterCallMethod(pVm,pThis,"getIterator",sizeof("getIterator")-1,&sIt);
					if( rcm == PH7_ABORT || rcm == PH7_EXCEPTION ){
						/* getIterator() threw/aborted: drop it, consume the
						 * operand, and propagate. */
						PH7_MemObjRelease(&sIt);
						VmPopOperand(&pTos,1);
						goto yf_propagate;
					}
					if( (sIt.iFlags & MEMOBJ_OBJ) && sIt.x.pOther && pIterCls
						&& PH7_VmInstanceOf(((ph7_class_instance *)sIt.x.pOther)->pClass,pIterCls) ){
						PH7_MemObjStore(&sIt,&pCtxFrom->sDelegate);
						pCtxFrom->iDelegateState = 2;
					}else{
						bIterable = 0;
					}
					PH7_MemObjRelease(&sIt);
				}else{
					bIterable = 0;
				}
			}
		}else{
			bIterable = 0;
		}
		VmPopOperand(&pTos,1); /* Consume the iterable operand */
		if( !bIterable ){
			/* Non-iterable source: throw a catchable Error (PHP 8.5), then
			 * funnel through the shared teardown/route path. */
			rc = VmThrowFromVm(&(*pVm),"Error",
				"Can use \"yield from\" only with arrays and Traversables",
				sizeof("Can use \"yield from\" only with arrays and Traversables")-1);
			rcm = (rc == SXERR_ABORT) ? PH7_ABORT : PH7_EXCEPTION;
			goto yf_propagate;
		}
		if( pCtxFrom->iDelegateState == 3 ){
			/* A GENERATOR delegate is not rewound: php links it as a child node and
			 * only INITIALIZES it, so `yield from $g` over a half-consumed generator
			 * continues from where it stands. One state it refuses outright, with
			 * its own Error rather than the traverse/rewind wording the other entry
			 * points use — a generator that has already run to its end, which PHL
			 * delegated to in silence and yielded NOTHING from. */
			ph7_class_instance *pDel = (ph7_class_instance *)pCtxFrom->sDelegate.x.pOther;
			if( PH7_VmGeneratorIsClosed(&(*pVm),pDel) ){
				rc = VmThrowFromVm(&(*pVm),"Error",
					"Generator passed to yield from was aborted without proper return and is unable to continue",
					sizeof("Generator passed to yield from was aborted without proper return and is unable to continue")-1);
				rcm = (rc == SXERR_ABORT) ? PH7_ABORT : PH7_EXCEPTION;
				goto yf_propagate;
			}
			rcm = PH7_VmGeneratorPrime(&(*pVm),pDel);
			if( rcm == PH7_ABORT || rcm == PH7_EXCEPTION ){ goto yf_propagate; }
		}else if( pCtxFrom->iDelegateState >= 2 ){
			/* rewind() a plain Iterator delegate */
			rcm = VmIterCallMethod(pVm,(ph7_class_instance *)pCtxFrom->sDelegate.x.pOther,
				"rewind",sizeof("rewind")-1,0);
			if( rcm == PH7_ABORT || rcm == PH7_EXCEPTION ){ goto yf_propagate; }
		}
	}else{
		/* Resume entry: the value VmResumeCtx pushed is the send() value (null for a
		 * plain next()). For a Generator delegate (state 3) PHP forwards send()/throw()
		 * transparently INTO the inner generator; arrays/plain Iterators (state 1/2)
		 * ignore send() and just advance with next(). */
#ifdef UNTRUST
		if( pTos < pStack ){ goto Abort; }
#endif
		if( pCtxFrom->iDelegateState == 3 ){
			ph7_generator *pInner = VmGeneratorExtractCtx(&(*pVm),&pCtxFrom->sDelegate);
			/* A pending Generator::throw() on the outer was parked on pInjected by the
			 * body-entry gate (which skips its own raise for state 3); forward it as a
			 * throw into the delegate, else forward the sent value (pTos, which
			 * VmResumeCtx copies into the inner's own stack). */
			ph7_class_instance *pInjFwd = pCtxFrom->pInjected;
			pCtxFrom->pInjected = 0;
			if( pInner && pInner->pCtx && pInner->pCtx->iState == PH7_CTX_STATE_SUSPENDED ){
				if( pInjFwd ){
					/* Borrowed ref: the outer's Generator::throw() holds it across this
					 * whole resume, so the inner inject path must not unref it. */
					pInner->pCtx->pInjected = pInjFwd;
					rcm = VmResumeCtx(&(*pVm),pInner->pCtx,0,0);
					pInner->pCtx->pInjected = 0;
				}else{
					rcm = VmResumeCtx(&(*pVm),pInner->pCtx,pTos,0);
				}
			}else if( pInjFwd ){
				/* No live delegate to receive the throw (inner already finished/closed):
				 * raise it at the yield-from in the outer generator's own frame. */
				VmFrame *pTF = VmSkipExceptionFrames(pVm->pFrame);
				pTF->iFlags |= VM_FRAME_THROW;
				rcm = (VmThrowException(&(*pVm),pInjFwd) == SXERR_ABORT) ? PH7_ABORT : PH7_EXCEPTION;
			}
			PH7_MemObjRelease(pTos);
			pTos--;
			if( rcm == PH7_ABORT || rcm == PH7_EXCEPTION ){ goto yf_propagate; }
		}else{
			PH7_MemObjRelease(pTos);
			pTos--;
			if( pCtxFrom->iDelegateState >= 2 ){
				rcm = VmIterCallMethod(pVm,(ph7_class_instance *)pCtxFrom->sDelegate.x.pOther,
					"next",sizeof("next")-1,0);
				if( rcm == PH7_ABORT || rcm == PH7_EXCEPTION ){ goto yf_propagate; }
			}
		}
	}
	/* Fetch the current (key,value) of the delegate, or mark exhausted. */
	if( pCtxFrom->iDelegateState == 1 ){
		if( pCtxFrom->pDelegateNode == 0 ){
			bExhausted = 1;
		}else{
			PH7_HashmapExtractNodeKey(pCtxFrom->pDelegateNode,&sKey);
			PH7_HashmapExtractNodeValue(pCtxFrom->pDelegateNode,&sVal,TRUE);
			/* Forward traversal follows pPrev (the hashmap's "reverse link",
			 * matching PH7_HashmapGetNextEntry). */
			pCtxFrom->pDelegateNode = pCtxFrom->pDelegateNode->pPrev;
		}
	}else{
		ph7_class_instance *pThis = (ph7_class_instance *)pCtxFrom->sDelegate.x.pOther;
		ph7_value sValid;
		int isValid;
		PH7_MemObjInit(pVm,&sValid);
		rcm = VmIterCallMethod(pVm,pThis,"valid",sizeof("valid")-1,&sValid);
		PH7_MemObjToBool(&sValid);
		isValid = (sValid.x.iVal != 0);
		PH7_MemObjRelease(&sValid);
		if( rcm == PH7_ABORT || rcm == PH7_EXCEPTION ){ goto yf_propagate; }
		if( !isValid ){
			bExhausted = 1;
		}else{
			rcm = VmIterCallMethod(pVm,pThis,"current",sizeof("current")-1,&sVal);
			if( rcm == PH7_ABORT || rcm == PH7_EXCEPTION ){ goto yf_propagate; }
			rcm = VmIterCallMethod(pVm,pThis,"key",sizeof("key")-1,&sKey);
			if( rcm == PH7_ABORT || rcm == PH7_EXCEPTION ){ goto yf_propagate; }
		}
	}
	if( bExhausted ){
		/* Expression value: inner Generator's return value (state 3) or NULL. */
		ph7_value sResult;
		PH7_MemObjInit(pVm,&sResult);
		if( pCtxFrom->iDelegateState == 3 ){
			ph7_generator *pInner = VmGeneratorExtractCtx(&(*pVm),&pCtxFrom->sDelegate);
			if( pInner && pInner->pCtx && pInner->pCtx->iState != PH7_CTX_STATE_COMPLETED ){
				/* The delegate ended without returning -- it threw into ANOTHER
				 * generator delegating to it -- so this one has no value to take:
				 * php's zend_generator_update_current raises it here */
				rc = VmThrowFromVm(&(*pVm),"ClosedGeneratorException",
					"Generator yielded from aborted, no return value available",
					sizeof("Generator yielded from aborted, no return value available")-1);
				rcm = (rc == SXERR_ABORT) ? PH7_ABORT : PH7_EXCEPTION;
				PH7_MemObjRelease(&sResult);
				goto yf_propagate;
			}
			if( pInner && pInner->pCtx ){
				PH7_MemObjStore(&pInner->pCtx->sRetValue,&sResult);
			}
		}
		PH7_MemObjRelease(&pCtxFrom->sDelegate);
		pCtxFrom->pDelegateNode = 0;
		pCtxFrom->iDelegateState = 0;
		pTos++;
		PH7_MemObjStore(&sResult,pTos);
		PH7_MemObjRelease(&sResult);
		PH7_MemObjRelease(&sKey);
		PH7_MemObjRelease(&sVal);
		break; /* fall through to pc+1 with the result on the stack top */
	}
	/* Re-yield (key,value) from the OUTER generator, preserving the inner key.
	 * The outer generator's implicit auto-key counter is NOT advanced by the
	 * delegated keys — PHP keeps it independent across `yield from`, so a later
	 * plain `yield` continues from the outer's own counter. */
	PH7_MemObjStore(&sVal,&pGenFrom->sYieldValue);
	PH7_MemObjStore(&sKey,&pGenFrom->sYieldKey);
	PH7_MemObjRelease(&sKey);
	PH7_MemObjRelease(&sVal);
	/* Suspend, re-entering this SAME opcode on resume (pc, not pc+1). */
	VmSuspendCtx(pVm,pCtxFrom,pc,(sxi32)(pTos - pStack));
	goto Suspend;
yf_propagate:
	/* A delegate iterator method threw/aborted (or the source was non-iterable):
	 * tear down the delegation, then route via the shared dispatch macro. rcm is
	 * always PH7_EXCEPTION or PH7_ABORT here. */
	PH7_MemObjRelease(&sKey);
	PH7_MemObjRelease(&sVal);
	PH7_MemObjRelease(&pCtxFrom->sDelegate);
	pCtxFrom->pDelegateNode = 0;
	pCtxFrom->iDelegateState = 0;
	PH7_DISPATCH_ENFORCE_RC(rcm)
	goto Exception; /* defensive default — unreachable for ABORT/EXCEPTION */
}
/*
 * OP_CALL P1 * *
 *  Call a PHP or a foreign function and push the return value of the called
 *  function on the stack.
 */
/*
 * OP_CALL_INIT * P2 *
 *  Screen the callee on TOS where it is WRITTEN — before this call's arguments run.
 *
 *  php resolves a call's target at INIT_FCALL / INIT_FCALL_BY_NAME / INIT_DYNAMIC_CALL
 *  and raises there, so `undefinedFn(s(1))`, `$f(s(1))` over a misspelled name and
 *  `$v(s(1))` over an int all refuse BEFORE `s(1)` runs. PHL only ever looked at the
 *  callee inside OP_CALL, one instruction after the whole argument list, so every one
 *  of those programs produced the argument's side effects (or its exception) first and
 *  php's Error second. The messages were already identical; only the order was not.
 *
 *  The verdict is the FIRST-CLASS-CALLABLE creation screen, unchanged and shared: php
 *  gives `f(...)` the direct call's taxonomy word for word, which makes VmFccValueError
 *  the one builder for both. The value is left exactly as it is — OP_CALL still does its
 *  own resolution — so this adds a refusal and changes nothing that succeeds. P2 == 1
 *  when the compiler namespace-qualified the name, which is the one bit php's
 *  global-function fallback needs (an unqualified `strlen(...)` inside a namespace).
 *
 *  Not emitted for a callee whose OP_MEMBER already screened it, for a first-class
 *  callable (OP_LOAD_FCC screens it, with nothing running in between), or for a call
 *  with no arguments at all — there the call IS the first thing that happens.
 */
case PH7_OP_CALL_INIT: {
	/* This screen resolves the callee that OP_CALL is about to resolve again -- it is
	 * here only so php's Error lands before the arguments run -- and it was 4.4% of a
	 * phpcs profile. When the callee is a compile-time constant (the push behind this
	 * instruction is an OP_LOADC) the answer can only change if the set of callable
	 * NAMES changes, and that bumps pVm->nCallableGen. So a site that has passed once
	 * passes for free until something is declared. A dynamic callee is never stamped
	 * and is screened on every call, as it must be. */
	if( pInstr->nAux == pVm->nCallableGen ){
		break;
	}
	if( pInstr->iP2 & PH7_CALLINIT_CONSTRUCT ){
		/* A language construct's call: its callee is a host function hidden from every
		 * name a script can spell, so the callability screen below would refuse the
		 * engine's own dispatch. OP_CALL resolves it through the same mark. */
		break;
	}
	bCallInitStamp = 0;
	if( (pTos->iFlags & (MEMOBJ_AUX_MEMBERCALL|MEMOBJ_AUX_MAGICCALL)) == 0
	 && !VmValueIsClosure(pVm,pTos) ){
		const char *zInitCls = 0,*zInitMeth = 0;
		sxu32 nInitCls = 0,nInitMeth = 0;
		char zInitMsg[192];
		const char *zInitBad = 0;
		SyString sInitName = { 0, 0 };
		int bInitScoped = 0;
		if( pTos->iFlags & MEMOBJ_STRING ){
			SyStringInitFromBuf(&sInitName,SyBlobData(&pTos->sBlob),SyBlobLength(&pTos->sBlob));
			/* A leading backslash only anchors the name to the global namespace. */
			if( sInitName.nByte > 0 && sInitName.zString[0] == '\\' ){
				sInitName.zString++;
				sInitName.nByte--;
			}
			bInitScoped = PH7_VmCallableStringParts(sInitName.zString,sInitName.nByte,
				&zInitCls,&nInitCls,&zInitMeth,&nInitMeth);
			/* A plain function NAME is the one verdict that depends on nothing but the
			 * callable set. A `Class::method` string is screened for VISIBILITY too,
			 * and a trait's body can run under more than one class, so that one is
			 * asked every time. */
			bCallInitStamp = !bInitScoped;
		}
		if( bInitScoped ){
			/* A `"Class::method"` string carries its whole taxonomy in one builder — the
			 * class, the missing/abstract/inaccessible cases and the catch-all routing —
			 * and answers 0 when the call WILL run. It is asked unconditionally because
			 * the predicate below is not the same question: is_callable() accepts a
			 * non-static method named through a class, which the direct call refuses. */
			zInitBad = VmCallableClassMethodError(&(*pVm),
				PH7_VmExtractClass(&(*pVm),zInitCls,nInitCls,FALSE,0),
				zInitCls,nInitCls,zInitMeth,nInitMeth,TRUE,zInitMsg,sizeof(zInitMsg));
		}else if( !PH7_VmIsCallable(&(*pVm),pTos,TRUE) ){
			/* Not callable under the name as WRITTEN. php's global fallback below may
			 * still find it, and that verdict is generation-dependent like any other --
			 * so the stamp is left standing here and only a real refusal retires it,
			 * which it does by throwing before the stamp is written. Most calls in a
			 * namespaced file (every `count()`, `is_array()`, `trim()` in phpcs) take
			 * exactly this path, and it is the expensive one: two callability screens
			 * and a temporary value for the shortened name. */
			int bInitOk = 0;
			if( (pInstr->iP2 & PH7_CALLINIT_NAMESPACED) && (pTos->iFlags & MEMOBJ_STRING) ){
				/* php's global fallback for an UNQUALIFIED name written inside a
				 * namespace: the current namespace first, the global one after. OP_CALL
				 * retries the same way from its argument map; this only has to agree
				 * about whether the call WILL resolve, so the shortened name is tested
				 * and thrown away. */
				const char *zInitShort = sInitName.zString;
				sxu32 iInitPos;
				for( iInitPos = 0 ; iInitPos < sInitName.nByte ; ++iInitPos ){
					if( sInitName.zString[iInitPos] == '\\' ){
						zInitShort = &sInitName.zString[iInitPos + 1];
					}
				}
				if( zInitShort != sInitName.zString ){
					ph7_value sInitShort;
					PH7_MemObjInit(pVm,&sInitShort);
					PH7_MemObjStringAppend(&sInitShort,zInitShort,
						(sxu32)(sInitName.nByte - (sxu32)(zInitShort - sInitName.zString)));
					bInitOk = PH7_VmIsCallable(&(*pVm),&sInitShort,TRUE);
					PH7_MemObjRelease(&sInitShort);
				}
			}
			/* The FIRST-CLASS-CALLABLE creation screen's builder, unchanged and shared:
			 * php gives `f(...)` the direct call's taxonomy word for word. It assumes the
			 * predicate has already declined — a pair a class answers through __call is
			 * callable and never arrives here — which is why it sits under that test. */
			if( !bInitOk ){
				zInitBad = VmFccValueError(&(*pVm),pTos,zInitMsg,sizeof(zInitMsg));
			}
		}
		if( zInitBad ){
			sxi32 rcInit;
			PH7_MemObjRelease(pTos);
			MemObjSetType(pTos,MEMOBJ_NULL);
			pTos->nIdx = SXU32_HIGH;
			rcInit = VmThrowFromVm(&(*pVm),"Error",zInitBad,(sxu32)SyStrlen(zInitBad));
			if( rcInit == SXERR_ABORT ){ goto Abort; }
			rc = rcInit;
			PH7_THROW_ROUTE_MIDEXPR(rc)
		}
	}
	if( bCallInitStamp && pc > 0 && aInstr[pc-1].iOp == PH7_OP_LOADC ){
		/* The callee is the same literal every time this site runs, so record that it
		 * was screened -- and at WHICH generation, because a later `function f(){}`
		 * (or a class, or an unregistered host function) can change the answer. */
		pInstr->nAux = pVm->nCallableGen;
	}
	break;
}
/*
 * OP_NAMED_SEND P1 P2 P3
 *  Screen the NAMED argument just pushed against the callee still waiting below the
 *  argument region, the way php's SEND resolves a name: `Unknown named parameter`, or
 *  `Named parameter $x overwrites previous argument` for a formal a positional argument
 *  already filled, is thrown HERE -- before a later argument runs, and before a plain
 *  `$var` operand (a deferred load, still unread) says `Undefined variable`. The
 *  arguments sent before it have been sent in php, so their deferred reads are settled
 *  first, each against the formal it binds to.
 *
 *  Only a callee whose target is known here is screened: a function name (with the
 *  namespace's global fallback) or an OP_MEMBER method key, from the compiled-function
 *  table or -- by its signature -- the host-function table or a native method's C body,
 *  a plain Closure through the function its `$__fn` names, a `new`'s class operand
 *  through its constructor (none declared takes no name at all), and an array pair, a
 *  `"C::m"` string, an __invoke object or a method Closure through the method
 *  VmNamedSendMethod finds. A __call routing and an unreachable method leave the name to
 *  OP_CALL's own resolution.
 *
 *  The same instruction is the SEND of a deferred operand that a later argument could
 *  run code past (PH7_ROT_READ): php reads `$u` in `f($u, s())` at its own position, so
 *  its `Undefined variable` (or `Undefined array key`, or the by-reference parameter's
 *  vivification) comes before `s()` runs, not at the call. A POSITIONAL argument has no
 *  name to screen and is only read; a named one is read once its name has passed. A
 *  callee not known here leaves the read to OP_CALL, as it always did.
 *
 *  P1 = the argument's compile-time position, P2 = PH7_ROT_SPREAD when an unpack precedes
 *  it, | PH7_ROT_NEW when the list is a `new`'s (| PH7_ROT_ANON for an anonymous class,
 *  whose class the map names), | PH7_ROT_READ / PH7_ROT_POSITIONAL as above, P3 = the
 *  call's VmCallArgMap (none for a positional read in a list without names).
 */
case PH7_OP_NAMED_SEND: {
	VmCallArgMap *pSendMap = (VmCallArgMap *)pInstr->p3;
	sxi32 nSendPushed;
	ph7_value *pSendCallee;
	SyString sSendFn, *pSendName;
	SyHashEntry *pSendEntry = 0;
	ph7_vm_func *pSendFunc = 0;
	ph7_user_func *pSendHost = 0;
	ph7_vm_func_arg *aSendFormal = 0;
	sxu32 nSendFormal = 0, nSendNonVar, k;
	sxi32 iSendVar = -1;
	int bSendEngine = 0, bSendFallback = 0, iSendPass;
	int bSendNew = (pInstr->iP2 & PH7_ROT_NEW) != 0, bSendNoCtor = 0;
	int bSendPositional = (pInstr->iP2 & PH7_ROT_POSITIONAL) != 0;
	char zSendErr[160];
	if( bSendPositional ){
		if( (pTos->iFlags & (MEMOBJ_AUX_DEFERRED|MEMOBJ_AUX_DEFPATH)) == 0 ){
			break; /* a defined variable: read at its push, nothing left to send */
		}
		pSendName = 0;
	}else{
		if( pSendMap == 0 || (sxu32)pInstr->iP1 >= pSendMap->nTotal ){
			break;
		}
		pSendName = &pSendMap->aNames[pInstr->iP1];
	}
	nSendPushed = pInstr->iP1 + 1
		+ ((pInstr->iP2 & PH7_ROT_SPREAD) ? VmSpreadOwnExtra(&(*pVm),pInstr->iP1 + 1,&pTos[1]) : 0);
	pSendCallee = &pTos[-nSendPushed];
	if( bSendPositional && nSendPushed >= 1 && pSendCallee >= pStack
	 && (pInstr->iP2 & PH7_ROT_NEW) == 0 && (pSendCallee->iFlags & MEMOBJ_AUX_MAGICCALL) ){
		/* A __call / __callStatic routing: php packs the list into an array, so every
		 * operand is sent by value. */
		sxi32 rcMagic = PH7_VmResolveDeferredArgs(&(*pVm),pTos,&pTos[1],0,0,0,0,1,0);
		PH7_DISPATCH_ENFORCE_RC(rcMagic)
		break;
	}
	if( (pSendName && pSendName->nByte == 0) || nSendPushed < 1
	 || ( (pInstr->iP2 & PH7_ROT_ANON) == 0
	   && (pSendCallee < pStack || (pSendCallee->iFlags & MEMOBJ_AUX_MAGICCALL)) ) ){
		break;
	}
	SyStringInitFromBuf(&sSendFn,"",0);
	if( bSendNew ){
		/* A `new`'s list: its screen pass (OP_NEW, iP1 -1) resolved the class, refused
		 * every `new` php refuses before the arguments run, and left the operand -- a
		 * name, `self`/`static`/`parent` among them, or an object -- standing here. A
		 * class that declares no constructor takes no name at all. An anonymous class
		 * leaves nothing there: its screen (OP_NEW, iP1 -2) declared it, and the map
		 * names it. */
		ph7_class *pSendClass = 0;
		ph7_class_method *pSendCons;
		if( pInstr->iP2 & PH7_ROT_ANON ){
			if( pSendMap->sNewAnon.nByte > 0 ){
				pSendClass = PH7_VmExtractClass(&(*pVm),pSendMap->sNewAnon.zString,
					pSendMap->sNewAnon.nByte,FALSE,0);
			}
		}else if( (pSendCallee->iFlags & MEMOBJ_STRING) && SyBlobLength(&pSendCallee->sBlob) > 0 ){
			pSendClass = PH7_VmResolveScopeName(&(*pVm),(const char *)SyBlobData(&pSendCallee->sBlob),
				SyBlobLength(&pSendCallee->sBlob));
		}else if( pSendCallee->iFlags & MEMOBJ_OBJ ){
			pSendClass = ((ph7_class_instance *)pSendCallee->x.pOther)->pClass;
		}
		if( pSendClass == 0 ){
			break;
		}
		pSendCons = PH7_ClassExtractMethod(pSendClass,"__construct",sizeof("__construct")-1);
		if( pSendCons ){
			pSendFunc = &pSendCons->sFunc;
		}else{
			bSendNoCtor = 1;
		}
	}else if( (pSendFunc = VmNamedSendMethod(&(*pVm),pSendCallee)) != 0 ){
		/* A pair, a `"C::m"` string, an __invoke object or a method Closure: the
		 * method OP_CALL will land on, found through its class. */
	}else if( pSendCallee->iFlags & MEMOBJ_STRING ){
		bSendEngine = (pSendCallee->iFlags & (MEMOBJ_AUX_MEMBERCALL|MEMOBJ_AUX_ENGINEFN)) != 0;
		bSendFallback = pSendMap && pSendMap->bIsNamespaced;
		SyStringInitFromBuf(&sSendFn,SyBlobData(&pSendCallee->sBlob),SyBlobLength(&pSendCallee->sBlob));
		if( sSendFn.nByte > 0 && sSendFn.zString[0] == '\\' ){
			sSendFn.zString++;
			sSendFn.nByte--;
		}
	}else if( VmValueIsClosure(pVm,pSendCallee)
	 && (((ph7_class_instance *)pSendCallee->x.pOther)->iFlags & VM_INSTANCE_FCC_METHOD) == 0 ){
		/* A plain Closure -- an anonymous function, `f(...)`, `strlen(...)`, or one bound
		 * to an object or a scope -- calls the function its `$__fn` names, an
		 * already-resolved key the engine wrote. One built from a method names a METHOD
		 * there, which a function lookup would mistake; the branch above answered it, or
		 * it is a trampoline OP_CALL routes. */
		ph7_value *pSendFn;
		SyString sSendAttr;
		SyStringInitFromBuf(&sSendAttr,"__fn",4);
		pSendFn = PH7_ClassInstanceFetchAttr((ph7_class_instance *)pSendCallee->x.pOther,&sSendAttr);
		if( pSendFn == 0 || (pSendFn->iFlags & MEMOBJ_STRING) == 0 ){
			break;
		}
		bSendEngine = 1;
		bSendFallback = 0;
		SyStringInitFromBuf(&sSendFn,SyBlobData(&pSendFn->sBlob),SyBlobLength(&pSendFn->sBlob));
	}else{
		break;
	}
	for( iSendPass = 0 ; iSendPass < 2 && pSendFunc == 0 && pSendHost == 0 && !bSendNew ; ++iSendPass ){
		SyString sSendTry = sSendFn;
		if( iSendPass == 1 ){
			/* OP_CALL's global fallback for an unqualified name written in a namespace. */
			const char *zSendEnd = sSendFn.zString + sSendFn.nByte;
			const char *zSendShort = zSendEnd;
			if( !bSendFallback ){
				break;
			}
			while( zSendShort > sSendFn.zString && zSendShort[-1] != '\\' ){
				zSendShort--;
			}
			if( zSendShort == sSendFn.zString || zSendShort == zSendEnd ){
				break;
			}
			SyStringInitFromBuf(&sSendTry,zSendShort,(sxu32)(zSendEnd - zSendShort));
		}
		pSendEntry = PH7_VmGetUserFunction(pVm,(const void *)sSendTry.zString,sSendTry.nByte,bSendEngine);
		if( pSendEntry ){
			pSendFunc = (ph7_vm_func *)pSendEntry->pUserData;
		}else{
			pSendEntry = PH7_VmGetHostFunction(pVm,(const void *)sSendTry.zString,sSendTry.nByte,bSendEngine);
			if( pSendEntry ){
				pSendHost = (ph7_user_func *)pSendEntry->pUserData;
			}
		}
	}
	if( pSendFunc && (pSendFunc->iFlags & VM_FUNC_NATIVE) && !bSendNew ){
		/* Closure::__invoke takes the closure's own parameters (VmClosureInvokeShape),
		 * reached through the receiver the callee names. */
		ph7_class_instance *pSendRecv = 0;
		if( pSendCallee->iFlags & MEMOBJ_OBJ ){
			pSendRecv = (ph7_class_instance *)pSendCallee->x.pOther;
		}else if( pSendCallee->iFlags & MEMOBJ_HASHMAP ){
			ph7_value *pPairObj = 0,*pPairName = 0;
			if( PH7_VmArrayCallableParts(&(*pVm),(ph7_hashmap *)pSendCallee->x.pOther,&pPairObj,&pPairName)
			 && (pPairObj->iFlags & MEMOBJ_OBJ) ){
				pSendRecv = (ph7_class_instance *)pPairObj->x.pOther;
			}
		}else if( (pSendCallee->iFlags & MEMOBJ_AUX_MEMBERCALL) && pSendCallee > pStack
		 && (pSendCallee[-1].iFlags & MEMOBJ_OBJ) ){
			pSendRecv = (ph7_class_instance *)pSendCallee[-1].x.pOther;
		}
		if( pSendRecv ){
			ph7_user_func *pSendInvHost = 0;
			ph7_vm_func *pSendShape = VmClosureInvokeShape(&(*pVm),pSendFunc,pSendRecv,&pSendInvHost);
			if( pSendShape != pSendFunc ){
				pSendFunc = pSendShape;
				if( pSendFunc == 0 ){
					pSendHost = pSendInvHost;
				}
			}
		}
	}
	if( pSendFunc && (pSendFunc->iFlags & VM_FUNC_NATIVE) ){
		/* A C-bodied method: no compiled formals, and OP_CALL binds its names by the
		 * signature its foreign body carries, exactly as it does a builtin's. */
		pSendHost = pSendFunc->pNative;
		pSendFunc = 0;
	}
	if( bSendPositional ){
		/* This one slot alone, against the formal at its position: an earlier operand a
		 * frameless call reads itself is still unread below it, and stays so. */
		sxu32 iSendAt = (sxu32)pInstr->iP1;
		sxi32 rcRead;
		if( pSendFunc ){
			ph7_vm_func_arg *aAt = (ph7_vm_func_arg *)SySetBasePtr(&pSendFunc->aArgs);
			sxu32 nAt = SySetUsed(&pSendFunc->aArgs);
			if( iSendAt < nAt ){
				aAt += iSendAt;
				nAt -= iSendAt;
			}else if( nAt > 0 && (aAt[nAt-1].iFlags & VM_FUNC_ARG_VARIADIC) ){
				aAt += nAt - 1; /* the variadic absorbs the tail */
				nAt = 1;
			}else{
				nAt = 0; /* an extra argument binds by value */
			}
			rcRead = PH7_VmResolveDeferredArgs(&(*pVm),pTos,&pTos[1],aAt,nAt,0,0,0,0);
		}else if( pSendHost && (pInstr->iP2 & PH7_ROT_FRAMELESS) == 0 ){
			rcRead = PH7_VmResolveDeferredArgs(&(*pVm),pTos,&pTos[1],0,0,
				iSendAt < 31 ? (pSendHost->nByRefMask >> iSendAt) & 1u : 0,0,0,0);
		}else if( bSendNoCtor ){
			/* No constructor: php still sends the list, by value, to nothing. */
			rcRead = PH7_VmResolveDeferredArgs(&(*pVm),pTos,&pTos[1],0,0,0,0,1,0);
		}else{
			break;
		}
		PH7_DISPATCH_ENFORCE_RC(rcRead)
		break;
	}
	if( pSendFunc ){
		aSendFormal = (ph7_vm_func_arg *)SySetBasePtr(&pSendFunc->aArgs);
		nSendFormal = SySetUsed(&pSendFunc->aArgs);
		for( k = 0 ; k < nSendFormal ; ++k ){
			if( aSendFormal[k].iFlags & VM_FUNC_ARG_VARIADIC ){
				iSendVar = (sxi32)k;
				break;
			}
		}
		nSendNonVar = iSendVar >= 0 ? (sxu32)iSendVar : nSendFormal;
		for( k = 0 ; k < nSendNonVar ; ++k ){
			if( SyStringLength(&aSendFormal[k].sName) == pSendName->nByte
			 && SyMemcmp(SyStringData(&aSendFormal[k].sName),pSendName->zString,pSendName->nByte) == 0 ){
				break;
			}
		}
	}else if( pSendHost ){
		/* A host function has no compiled formals: its signature names the parameters,
		 * the same string PH7_VmBindNamedArgsToSig binds by at the call. */
		int bSendVariadic;
		int iSendPos = PH7_VmSigNamedParam(pSendHost->zSig,pSendName,&bSendVariadic);
		if( iSendPos == -2 ){
			break;
		}
		iSendVar = bSendVariadic ? 0 : -1;
		nSendNonVar = (sxu32)(iSendPos + 1);
		k = iSendPos >= 0 ? (sxu32)iSendPos : nSendNonVar;
	}else if( bSendNoCtor ){
		nSendNonVar = 0;
		k = 0;
	}else{
		break;
	}
	zSendErr[0] = 0;
	if( k < nSendNonVar ){
		/* A formal an earlier POSITIONAL argument filled. Only asked when no unpack
		 * precedes: an unpack's own string keys are names OP_CALL has to weigh. */
		sxu32 nSendPos = 0;
		if( (pInstr->iP2 & PH7_ROT_SPREAD) == 0 ){
			while( nSendPos < (sxu32)pInstr->iP1 && pSendMap->aNames[nSendPos].nByte == 0 ){
				nSendPos++;
			}
			if( k < nSendPos ){
				SyBufferFormat(zSendErr,sizeof(zSendErr),
					"Named parameter $%.*s overwrites previous argument",
					(int)pSendName->nByte,pSendName->zString);
			}
		}
	}else if( iSendVar < 0 ){
		SyBufferFormat(zSendErr,sizeof(zSendErr),"Unknown named parameter $%.*s",
			(int)pSendName->nByte,pSendName->zString);
	}
	if( zSendErr[0] ){
		sxi32 rcSend;
		if( (pInstr->iP2 & PH7_ROT_SPREAD) == 0 && pInstr->iP1 > 0 ){
			/* The arguments before this one were SENT in php: a deferred `$var` read
			 * warns (or is created, for a by-reference formal) now. */
			rcSend = PH7_VmResolveDeferredArgs(&(*pVm),&pTos[-pInstr->iP1],pTos,
				aSendFormal,nSendFormal,pSendHost ? pSendHost->nByRefMask : 0,0,0,pSendMap);
			PH7_DISPATCH_ENFORCE_RC(rcSend)
		}
		if( pTos->iFlags & MEMOBJ_AUX_DEFPATH ){
			/* A subscript or property operand has been fetched in php by now -- only a
			 * plain variable is read by the SEND itself. */
			rcSend = PH7_VmResolveDeferredArgs(&(*pVm),pTos,&pTos[1],0,0,0,0,1,0);
			PH7_DISPATCH_ENFORCE_RC(rcSend)
		}
		rcSend = VmThrowNamedArgError(&(*pVm),zSendErr,(sxu32)SyStrlen(zSendErr));
		if( rcSend == PH7_ABORT ){ goto Abort; }
		rc = rcSend;
		PH7_THROW_ROUTE_MIDEXPR(rc)
	}
	if( (pInstr->iP2 & (PH7_ROT_READ|PH7_ROT_SPREAD)) == PH7_ROT_READ && !bSendNoCtor ){
		/* The name passed, and a later argument can run code: read the operand now. */
		sxi32 rcRead = PH7_VmResolveDeferredArgs(&(*pVm),&pTos[-pInstr->iP1],&pTos[1],
			aSendFormal,nSendFormal,
			pSendHost ? VmHostSlotByRefMask(pSendHost,pSendMap,(sxu32)pInstr->iP1 + 1) : 0,0,0,pSendMap);
		PH7_DISPATCH_ENFORCE_RC(rcRead)
	}
	break;
}
/*
 * OP_ROT_CALLEE P1 P2 *
 *  Turn a call's operand region over: [callee][arg0..argN] becomes [arg0..argN][callee],
 *  which is the layout OP_CALL's entire dispatch is written against.
 *
 *  The codegen pushes the callee FIRST because php resolves it where it is written —
 *  before a single argument runs — so an undefined or inaccessible method is refused
 *  ahead of the argument list's side effects, and a `?->` on null skips the arguments
 *  altogether. Everything downstream of this instruction still sees the historical
 *  stack, so the reordering costs one memory move per call and nothing else.
 *
 *  P1 is the compile-time argument count; P2 carries PH7_ROT_SPREAD (this call unpacks,
 *  so the runtime count is P1 plus its OWN runs' net growth) and PH7_ROT_TWOSLOT (the
 *  callee is a method pair, [receiver][name]). A __call routing collapses that pair to
 *  one marked carrier at run time, which is read off the slot rather than guessed.
 */
case PH7_OP_ROT_CALLEE: {
	sxi32 nRotArgs = pInstr->iP1
		+ ((pInstr->iP2 & PH7_ROT_SPREAD)
			/* One past the last argument is one past the TOP here: the callee sits
			 * BELOW the region, not above it as at OP_CALL. */
			? VmSpreadOwnExtra(&(*pVm),pInstr->iP1,&pTos[1]) : 0);
	if( nRotArgs < 0 ){
		/* Unreachable: an empty unpack subtracts one per compile-time position, so the
		 * net can reach 0 and no lower. Clamped rather than trusted — reading above the
		 * top to find the callee is not a failure mode worth leaving open. */
		nRotArgs = 0;
	}
	{
		ph7_value aCallee[2];
		ph7_value *pTopCallee = &pTos[-nRotArgs];
		sxi32 nCallee = (pInstr->iP2 & PH7_ROT_TWOSLOT) ? 2 : 1;
		ph7_value *pBase;
		sxi32 i;
		if( nCallee > 1 && (pTopCallee->iFlags & MEMOBJ_AUX_MAGICCALL) ){
			/* OP_MEMBER routed a missing/inaccessible name to __call: it consumed the
			 * receiver and left ONE carrier slot, so the pair the compiler counted on
			 * is not there. */
			nCallee = 1;
		}
		pBase = pTopCallee - (nCallee - 1);
#ifdef UNTRUST
		if( pBase < pStack ){
			goto Abort;
		}
#endif
		if( nRotArgs > 0 ){
			for( i = 0 ; i < nCallee ; ++i ){
				aCallee[i] = pBase[i];
			}
			for( i = 0 ; i < nRotArgs ; ++i ){
				pBase[i] = pBase[i + nCallee];
			}
			for( i = 0 ; i < nCallee ; ++i ){
				pBase[nRotArgs + i] = aCallee[i];
			}
		}
		if( pInstr->iP2 & PH7_ROT_SPREAD ){
			/* The argument region now ends nCallee slots lower than it did, so this
			 * call's captured unpack runs — the suffix VmSpreadOwnExtra just assigned
			 * to it, all of them anchored inside the region — move with it, and OP_CALL
			 * re-derives the same count from them. Unconditional: an `f(...[])` unpack
			 * moves NO argument (its run is zero-width) and still has to be re-anchored,
			 * or the recount reads it as an ordinary slot and eats one slot too many.
			 * An ENCLOSING call's runs sit below the callee and are left alone. */
			sxu32 nRun = SySetUsed(&pVm->aSpreadRun);
			VmSpreadRun *aRun = (VmSpreadRun *)SySetBasePtr(&pVm->aSpreadRun);
			sxu32 r;
			for( r = pVm->nSpreadCallBase ; r < nRun ; ++r ){
				aRun[r].pStart -= nCallee;
			}
		}
	}
	break;
}
case PH7_OP_CALL: {
	/* iP2 is a compile-time bit SET (PH7_CALL_*). PH7_CALL_SPREAD: count only THIS
	 * call's own unpack expansion (VmSpreadOwnExtra, derived from the captured runs on
	 * top of the stack) — an INNER spread-bearing call evaluated inside this argument
	 * list (`f(...$a, k: g(...$b))`) owns its own runs below the boundary and must not
	 * be conflated, which a single shared accumulator could not express. */
	sxi32 nCallArgs = pInstr->iP1
		+ ((pInstr->iP2 & PH7_CALL_SPREAD) ? VmSpreadOwnExtra(pVm,pInstr->iP1,pTos) : 0);
	ph7_value *pArg;
	ph7_class_instance *pViaClosure = 0; /* what THIS call parked in pVm->pCallClosure */
	/* Consume the engine's magic-dispatch latch here, at the head of the ONE call
	 * it was set for, whatever path that call then takes. Left standing it would
	 * describe the next call instead. */
	int bMagicDispatch = pVm->bMagicDispatch;
	/* ...and the member resolution's own verdict, which rides the callee SLOT rather
	 * than the VM: an OP_MEMBER that produced this callee already decided its
	 * visibility against the entry it chose, so the screen below must stand down. */
	int bMemberScreened = (pTos->iFlags & MEMOBJ_AUX_MEMBERCALL) != 0
		|| pVm->bClosureScreened;
	/* ...and the class a STATIC member resolution found the method in (0 otherwise) */
	ph7_class *pMemberFoundIn = (pTos->iFlags & MEMOBJ_AUX_MEMBERCALL)
		? (ph7_class *)pTos->x.pOther : 0;
	/* ...and whether the NAME in that slot is one of the engine's own function-table
	 * keys rather than something the program spelled: an OP_MEMBER method resolution
	 * pushes the method's `sVmName` (`[__Class@meth_xxxxxxxxxx]`), and so do the two
	 * synthetic call builders. Read here because the member mark is cleared just
	 * below; the closure branch adds its own case further down. It is what lets
	 * PH7_VmGetUserFunction refuse those keys to a SCRIPT that spells one. */
	int bEngineCallee = (pTos->iFlags & (MEMOBJ_AUX_MEMBERCALL|MEMOBJ_AUX_ENGINEFN)) != 0;
	int bViaClosure = 0; /* the target was a Closure, unwrapped below: not a DIRECT spelling */
	/* ...and the internal-callback latch, for the same reason: it describes THIS call
	 * (an internal function invoking a userland callback binds its arguments weakly),
	 * and a call the callback body makes must not inherit it. */
	int bCallbackWeak = pVm->bCallbackWeak;
	/* ...and the engine's "no PHP frame under this call" one (VmNativeCall::bSiteless),
	 * which only the call it was armed for may read */
	int bSiteless = pVm->bNoActiveFile;
	pVm->bNoActiveFile = 0;
	/* ...and the autoloader's trace-only one (VM_FRAME_NATIVE_TRACE): an autoloader
	 * that is itself a builtin has no frame to mark, and whatever the file it
	 * includes calls first must not be marked in its place. */
	SyString *pNativeTrace = pVm->pNativeTraceName;
	/* ...and whether this call's ANSWER is thrown away, which is what a
	 * #[\NoDiscard] callee warns about. The compiled call site says so directly
	 * (bDiscard, stamped where the statement pops the value: php's
	 * !RETURN_VALUE_USED); php also propagates the same bit THROUGH
	 * `call_user_func()`/`call_user_func_array()`, which is why
	 * `call_user_func('f');` warns and `array_map('f', $a);` does not, and a
	 * synthetic OP_CALL has no call site of its own to carry it -- so the two
	 * builtins hand it over on this latch. Consumed here like the rest. */
	int bResultDropped = pVm->bDiscardCallback ? 1 : (pInstr->bDiscard != 0);
	/* php's forwarding of that bit through call_user_func() is a COMPILE-time
	 * special case on the literal name, so `$g = "call_user_func"; $g("f");` does
	 * not forward. The callee slot's nIdx says which spelling this is: a compiled
	 * literal is marked constant, a variable read is not. */
	int bLiteralCallee = (pTos->nIdx == SXU32_HIGH) && (pInstr->iP2 & PH7_CALL_DYNAMIC) == 0;
	/* php ELIDES a `call_user_func()`/`call_user_func_array()` frame only when its
	 * compiler can prove the name is the global function -- written in the global
	 * namespace, or fully qualified, or imported. An UNQUALIFIED call inside a
	 * namespace could still resolve to a namespace-local function, so php cannot
	 * fold it and emits the real internal frame: the callback then has no userland
	 * caller, exactly as under array_map. `bIsNamespaced` is that compile-time
	 * question, already recorded on the call's argument map for the global-fallback
	 * resolution. (Every probe behind this rule had been written in the global
	 * namespace, which is why the forwards looked unconditionally elided; pest calls
	 * one from inside `namespace Pest\Concerns`.) */
	int bNsCallee = (pInstr->p3 && ((VmCallArgMap *)pInstr->p3)->bIsNamespaced) ? 1 : 0;
	/* php's ZEND_CALL_DYNAMIC, decided the way php's compiler decides it: a compiled
	 * call is dynamic when its callee is not a literal name (`$n()`, `$c()`, an array
	 * pair; the Closure branch below adds its own case, a temporary holds no slot
	 * index to read). A SYNTHETIC call is one the C dispatcher built, and php's
	 * zend_call_function always marks those -- except for the one forward its
	 * compiler folded into a direct call (`call_user_func('f', ...)` on a literal,
	 * global name), which reaches here with NEITHER latch armed. Read by the host
	 * function's context (PH7_CTX_CALL_DYNAMIC): the six functions that answer from
	 * their caller's frame refuse it. */
	int bDynamicCall = (pInstr->nLine == 0)
		? (bCallbackWeak || pVm->pNativeFrameName != 0 || pVm->bDynamicForward)
		: !bLiteralCallee;
	pVm->bDynamicForward = 0;
	pVm->bDiscardCallback = 0;
	pVm->bMagicDispatch = 0;
	pVm->bClosureScreened = 0;
	pVm->bClosureTramp = 0;
	pVm->bClosureNoNamed = 0;
	pVm->pClosureMethodCls = 0;
	pVm->bCallbackWeak = 0;
	pVm->pNativeTraceName = 0;
	pTos->iFlags &= ~MEMOBJ_AUX_MEMBERCALL;
	pArg = &pTos[-nCallArgs];
	/* PHP 8.1: an unpack whose elements carry string keys binds them as NAMED
	 * arguments, and a spread expanding to !=1 element shifts the actual positions
	 * of any following compile-time named args. The effective per-actual-slot name
	 * map (VmBuildEffectiveArgMap, which also truncates this call's captured runs)
	 * is built PER PATH against that path's finalized arg base — a method call pops
	 * its method-name slot below, shifting pArg — so it is deferred to each dispatch
	 * site rather than built once here. */
	VmCallArgMap sEffMap;
	VmCallArgMap *pEffCallMap = (VmCallArgMap *)pInstr->p3;
	SyHashEntry *pEntry;
	/* What this call SITE remembered about its callee, consulted once and used by
	 * whichever of the two dispatch branches the answer belongs to. */
	SyHashEntry *pSiteEntry = 0;
	int bSiteHost = 0;
	SyString sName;
	/* The host-call trio, hoisted out of the foreign-function branch below so the
	 * NativeCall label there can also be reached from the compiled-function branch:
	 * a VM_FUNC_NATIVE method is a C body wearing a method's clothes, and it runs on
	 * exactly the foreign path (no frame, no call record, no operand stack) once
	 * $this and the called class have been resolved the method way. Jumping into
	 * that branch would otherwise cross these declarations. */
	ph7_user_func *pFunc;
	ph7_context sCtx;
	ph7_value sRet;
	/* Native-METHOD call state; all 0 for a plain host function, which is what the
	 * foreign branch's own fallthrough leaves.
	 *   pNativeOwned — the reference the method path took, released at the shared tail
	 *   pNativeRecv  — what the body actually sees as $this (0 for a static method)
	 *   pNativeClass — the late-static-binding target */
	ph7_class_instance *pNativeOwned = 0;
	ph7_class_instance *pNativeRecv = 0;
	ph7_class *pNativeClass = 0;
	/*   pNativeMethod / pNativeDeclClass — the method record and the class that
	 *   DECLARES it, for the `class`/`type` keys of the trace frame php gives an
	 *   internal call. Left 0 by the plain-builtin fallthrough, whose frame carries
	 *   neither key. */
	ph7_vm_func *pNativeMethod = 0;
	ph7_class *pNativeDeclClass = 0;
	/* php's compiler REWRITES a handful of calls into dedicated opcodes, and a
	 * refusal raised by the opcode has no internal frame to name: `strlen($a)` on an
	 * array reports the CALLER as frame #0 where `str_repeat($a,2)` reports
	 * str_repeat. Which names fold is php's own list (ZEND_STRLEN, ZEND_COUNT,
	 * ZEND_ARRAY_KEY_EXISTS, ZEND_GET_CLASS); the fold needs the exact arity and a
	 * literal callee, so a dynamic name, a spread or a `name:` argument all take the
	 * ordinary path and DO carry the frame. */
	int bFoldedCallee = 0;
	/* ...and whether php's compiler turns it into a FRAMELESS call instead (see
	 * VmNativeCall.bFrameless): it keeps its trace frame, but pushes no frame of its own. */
	int bFramelessCallee = 0;
	/* The engine's own __call/__callStatic routing: the OP_MEMBER immediately below this
	 * call found a missing (or inaccessible) method on a class declaring the magic handler
	 * and MARKED this callee slot, latching {receiver, class, original name} on the VM.
	 * There is no callable here at all — the mark selects the packing body directly, ahead
	 * of every callable decode below, and the record it dispatches carries no PHP name (it
	 * is not in hHostFunction). This is what replaced writing the string
	 * "__phl_magic_call" into the slot and letting the name lookup find a hidden global.
	 * Everything from `NativeCall` down is shared with an ordinary builtin call, which is
	 * what this has always been from the executor's point of view. */
	if( pTos->iFlags & MEMOBJ_AUX_MAGICCALL ){
		/* Move the routing off the carrier and onto the VM, HERE — one instruction
		 * before the packing body reads it, with nothing in between that could set
		 * another. OP_MEMBER used to publish it directly, which only held while the
		 * arguments ran before it; now they run after, and a routed call inside this
		 * one's argument list has already come and gone. */
		VmMagicCall *pPend = (VmMagicCall *)pTos->x.pOther;
		pTos->iFlags &= ~MEMOBJ_AUX_MAGICCALL;
		pTos->x.pOther = 0;
		pVm->pMagicCallThis = pPend ? pPend->pRecv : 0;
		pVm->pMagicCallClass = pPend ? pPend->pClass : 0;
		pVm->pMagicCallLsb = pPend ? pPend->pLsb : 0;
		pVm->bMagicCallHookStore = pPend ? pPend->bHookStore : 0;
		SyBlobReset(&pVm->sMagicCallName);
		if( pPend && SyBlobLength(&pPend->sName) > 0 ){
			SyBlobAppend(&pVm->sMagicCallName,SyBlobData(&pPend->sName),
				SyBlobLength(&pPend->sName));
		}
		if( pPend ){
			/* The receiver reference the record held is now the VM's, which
			 * VmMagicCallDispatch gives back — so drop the record without unref'ing. */
			pPend->pRecv = 0;
			VmFreeMagicCall(pPend);
		}
		pFunc = PH7_VmMagicCallFunc(&(*pVm));
		if( pFunc == 0 ){
			PH7_VmMemoryError(&(*pVm));
			goto Abort;
		}
		if( bResultDropped && pVm->pMagicCallClass ){
			/* php 8.5 #[\NoDiscard] on the __call/__callStatic that answers: the
			 * warning names the method the program called, before the body runs */
			ph7_class_method *pMagicM = PH7_ClassExtractMethod(pVm->pMagicCallClass,
				pVm->pMagicCallThis ? "__call" : "__callStatic",
				pVm->pMagicCallThis ? sizeof("__call")-1 : sizeof("__callStatic")-1);
			if( pMagicM && (pMagicM->sFunc.iFlags & VM_FUNC_NODISCARD) ){
				SyString sCalled;
				SyStringInitFromBuf(&sCalled,SyBlobData(&pVm->sMagicCallName),
					SyBlobLength(&pVm->sMagicCallName));
				VmNoDiscardWarnAs(&(*pVm),&pMagicM->sFunc,
					PH7_VmMethodScopeName(&(*pVm),pVm->pMagicCallClass,pMagicM),&sCalled);
			}
		}
		/* D1: the packing body declares no by-ref parameter (php hands __call a packed
		 * ARRAY), so every deferred argument materializes by value, exactly as it did
		 * through the named trampoline's zero by-ref mask. */
		{
			sxi32 rcDA = PH7_VmResolveDeferredArgs(&(*pVm),pArg,pTos,0,0,0,0,0,pEffCallMap);
			PH7_DISPATCH_ENFORCE_RC(rcDA)
		}
		pEffCallMap = VmEffCallArgMap(pVm,pInstr,pArg,
			nCallArgs > 0 ? (sxu32)nCallArgs : 0,&sEffMap);
		goto NativeCall;
	}
	/* A Closure object is callable: unwrap it to its underlying string callable so the
	 * dispatch below handles it (rather than treating it as a generic object and looking
	 * for __invoke). pTos here is a stack copy of the call target. Gated on VmValueIsClosure
	 * so a plain __invoke object skips the temp-value work entirely. */
	if( VmValueIsClosure(pVm,pTos) ){
		ph7_value sCallable;
		PH7_MemObjInit(pVm,&sCallable);
		if( VmClosureUnwrap(pVm,pTos,&sCallable) == SXRET_OK ){
			if( pVm->pCallClosure ){
				ph7_class_instance *pStale = pVm->pCallClosure;
				pVm->pCallClosure = 0;
				PH7_ClassInstanceUnref(pStale);
			}
			pViaClosure = (ph7_class_instance *)pTos->x.pOther;
			pViaClosure->iRef++;
			pVm->pCallClosure = pViaClosure;
			PH7_MemObjRelease(pTos);
			PH7_MemObjStore(&sCallable,pTos);
			/* The plain-closure shape of the unwrap is the engine's own `[closure_N]`
			 * name, which the lookup below refuses to a name a SCRIPT spelled. */
			bEngineCallee = 1;
			/* ...and a call THROUGH a Closure is dynamic whatever it wraps: php marks
			 * a fake closure's invocation too (`compact(...)` then `$c('a')`). */
			bDynamicCall = 1;
			bViaClosure = 1;
		}
		PH7_MemObjRelease(&sCallable);
	}
	/* Extract function name */
	if( (pTos->iFlags & MEMOBJ_STRING) == 0 ){
		if( pTos->iFlags & MEMOBJ_HASHMAP ){
			ph7_value sResult;
			sxi32 rcArr;
			/* Taken off the VM at the head of the shape check below, not at the dispatch:
			 * everything between the two (the deferred-argument materialization especially)
			 * can throw and jump out of this branch, and a latch left armed would stand the
			 * visibility screen down for whatever call runs next. */
			int bCbScreened;
			ph7_class *pCbFromCls; /* ...and the class its method was resolved in, same lifetime */
			int bCbTramp;          /* ...and whether it is the __callStatic trampoline, same lifetime */
			int bCbNoNamed;        /* ...and whether it is a fromCallable() trampoline, same lifetime */
			{
				/* php validates the SHAPE of an array callable first: it must hold exactly
				 * two elements. PH7 handed any array to the dispatcher, which failed
				 * silently and left NULL behind, so `$a()` on [1] evaluated to nothing. */
				ph7_hashmap *pCbMap = (ph7_hashmap *)pTos->x.pOther;
				char zCbMsg[192];
				const char *zCbErr = 0;
				int bCbRaised = 0; /* the class lookup ran an autoloader that threw */
				/* A pair the closure UNWRAP just built is not an array the program wrote: its
				 * callee was resolved and screened where the closure was BUILT, the way php
				 * resolves one, and it is a well-formed [target, method] by construction.
				 * Re-deciding it here, against the CALLER, is what refused an escaped
				 * `$this->priv(...)` php runs. */
				bCbScreened = pVm->bClosureScreened;
				pVm->bClosureScreened = 0; /* put back for the one dispatch that reads it */
				pCbFromCls = pVm->pClosureMethodCls;
				pVm->pClosureMethodCls = 0;
				bCbTramp = pVm->bClosureTramp;
				pVm->bClosureTramp = 0;
				bCbNoNamed = pVm->bClosureNoNamed;
				pVm->bClosureNoNamed = 0;
				/* The trampoline's pair is the unwrap's too, and the direct spelling's refusal
				 * below would re-ask the caller's `$this` and call the name non-static. */
				if( !bCbScreened && !bCbTramp && pCbMap && pCbMap->nEntry == 2 ){
					/* Shape is right; now check it actually RESOLVES. The shared dispatcher
					 * (PH7_VmCallUserFunctionWithMap) answers SXRET_OK with a NULL result for
					 * an unresolvable [class,method] pair -- silence a caller cannot detect --
					 * and its contract is relied on by call_user_func/usort, so the throw
					 * belongs here at the call site. */
					ph7_value *pCbCls = 0;
					ph7_value *pCbMeth = 0;
					/* php reads the INTEGER indices 0 and 1, not the first two entries in
					 * insertion order. Two entries at other keys are a SHAPE error of their
					 * own ("has to contain indices 0 and 1"), distinct from the
					 * wrong-element-COUNT message below; `[1=>'m',0=>'C']` holds both, so
					 * the target is index 0 -- the reverse of what PH7 walked. */
					if( !PH7_VmArrayCallableParts(&(*pVm),pCbMap,&pCbCls,&pCbMeth) ){
						zCbErr = "Array callback has to contain indices 0 and 1";
					}else{
						/* The resolution below can run an autoloader that throws; when it does,
						 * php propagates THAT exception and never reports the class missing. */
						sxi32 nCbBrc = pVm->nBoundaryRc;
						const void *pCbRes = (const void *)pVm->pResumeFrame;
						zCbErr = VmDirectArrayCallableError(&(*pVm),pCbCls,pCbMeth,
							zCbMsg,sizeof(zCbMsg));
						if( zCbErr && PH7_VmClassLookupRaised(&(*pVm),nCbBrc,pCbRes) ){
							bCbRaised = 1;
						}
					}
				}
				if( !bCbScreened && (pCbMap == 0 || pCbMap->nEntry != 2 || zCbErr) ){
					sxi32 rcCb;
					if( pInstr->iP2 & PH7_CALL_SPREAD ){
						VmSpreadConsume(pVm);
					}
					if( nCallArgs > 0 ){
						VmPopOperand(&pTos,nCallArgs);
					}
					PH7_MemObjRelease(pTos);
					MemObjSetType(pTos,MEMOBJ_NULL);
					pTos->nIdx = SXU32_HIGH;
					if( bCbRaised ){
						/* Land the autoloader's own throw: consume the parked status (an
						 * in-place catch leaves 0 behind plus a recorded resume frame, which
						 * the router below picks up). */
						rcCb = pVm->nBoundaryRc;
						pVm->nBoundaryRc = 0;
						if( rcCb == PH7_ABORT ){ goto Abort; }
						rc = PH7_EXCEPTION;
						PH7_THROW_ROUTE_MIDEXPR(rc)
					}
					if( zCbErr == 0 ){
						zCbErr = "Array callback must have exactly two elements";
					}
					rcCb = VmThrowFromVm(&(*pVm),"Error",zCbErr,(sxu32)SyStrlen(zCbErr));
					if( rcCb == SXERR_ABORT ){ goto Abort; }
					rc = rcCb;
					/* ENFORCE_RC never consulted pResumeFrame, so an in-place catch
					 * (SXRET_OK + recorded resume) FELL THROUGH and kept dispatching
					 * the malformed callable inside the try. Route like OP_THROW. */
					PH7_THROW_ROUTE_MIDEXPR(rc)
				}
			}
			/* Build the effective spread-key map (and consume this call's runs)
			 * against this path's arg base (the array-callable slot isn't popped). */
			pEffCallMap = VmEffCallArgMap(pVm,pInstr,pArg,
				nCallArgs > 0 ? (sxu32)nCallArgs : 0,&sEffMap);
			/* Materialize the deferred arguments against the pair's own method (see
			 * VmIndirectCalleeFunc), not against a blanket by-ref assumption. */
			{
				sxi32 rcDA = VmResolveIndirectArgs(&(*pVm),pTos,pArg,pTos,pEffCallMap);
				PH7_DISPATCH_ENFORCE_RC(rcDA)
			}
			SySetReset(&aArg);
			while( pArg < pTos ){
				SySetPut(&aArg,(const void *)&pArg);
				pArg++;
			}
			PH7_MemObjInit(pVm,&sResult);
			/* May be a class instance and it's static method. Forward this call's named-arg map
			 * (pInstr->p3) so an FCC array callable invoked as `$c(name: …)` binds by name —
			 * mirroring the __invoke-object branch below. */
			pVm->bClosureScreened = bCbScreened; /* see the capture above */
			pVm->pClosureMethodCls = pCbFromCls;
			pVm->bClosureTramp = bCbTramp;
			pVm->bClosureNoNamed = bCbNoNamed;
			/* This call SITE is what decides the answer is dropped, and the
			 * dispatch below builds a synthetic OP_CALL that has no site of its
			 * own — hand the bit over on the latch, so a #[\NoDiscard] callee
			 * reached through an array callable, a "C::m" string or __invoke
			 * warns exactly as a directly-spelled one does. */
			pVm->bDiscardCallback = bResultDropped;
			pVm->bDirectCallable = !bViaClosure;
			rcArr = PH7_VmCallUserFunctionWithMap(pVm,pTos,(int)SySetUsed(&aArg),(ph7_value **)SySetBasePtr(&aArg),&sResult,pEffCallMap);
			if( pViaClosure && pVm->pCallClosure == pViaClosure ){
				/* A Closure of a METHOD (`$o->m(...)`, Closure::fromCallable([$o, 'm']))
				 * unwrapped to the pair just run: the synthetic call that ran it has no
				 * view of the Closure this call parked, so nothing else lets it go -- it
				 * held the Closure, and the object the Closure binds, until the next
				 * call through a Closure, or for good. The call is over. */
				pVm->pCallClosure = 0;
				PH7_ClassInstanceUnref(pViaClosure);
			}
			/* Both latches are consumed by the method OP_CALL this dispatch builds;
			 * clear them here for the paths that never reach one. */
			pVm->bClosureScreened = 0;
			pVm->bClosureTramp = 0;
			pVm->bClosureNoNamed = 0;
			pVm->pClosureMethodCls = 0;
			pVm->bDiscardCallback = 0;
			SySetReset(&aArg);
			/* Pop given arguments */
			if( nCallArgs > 0 ){
				VmPopOperand(&pTos,nCallArgs);
			}
			if( rcArr == PH7_ABORT ){
				PH7_MemObjRelease(&sResult);
				goto Abort;
			}
			if( rcArr == PH7_EXCEPTION ){
				/* An array callable ([$obj,'m']()) raised: resume after this frame's
				 * try if it caught the exception in-place, otherwise propagate. */
				sxi32 iResumePc;
				PH7_MemObjRelease(&sResult);
				if( VmRecordedResume(pVm,&iResumePc,sState.pEntryFrame,aInstr) ){
					PH7_MemObjRelease(pTos);
					/* Drain the abandoned outer-expression operands (`1 + $cb()`)
					 * to the try's base — one leaked slot per caught throw
					 * otherwise (ASan heap-buffer-overflow in a catch loop). */
					PH7_RESUME_DRAIN()
					pc = iResumePc;
					break;
				}
				goto Exception;
			}
			/* Copy result */
			PH7_MemObjStore(&sResult,pTos);
			PH7_MemObjRelease(&sResult);
		}else if( pTos->iFlags & MEMOBJ_OBJ ){
			/* An __invoke object is a METHOD CALL wearing one slot: `$o(...)` is
			 * `$o->__invoke(...)` with the name resolved by the ENGINE rather than
			 * spelled by the source. So give it the layout OP_MEMBER leaves for a
			 * spelled method call -- [args..., receiver, method vm-name] -- and let
			 * the one dispatch below run it, on the stage-2 trampoline like every
			 * other PHP->PHP call.
			 *
			 * It used to be handed to VmCallObjectInvoke, which builds a synthetic
			 * OP_CALL and a fresh VmByteCodeExec: one real C activation per call,
			 * and two user-visible consequences.
			 *
			 *   - Recursion through an invokable object died at nMaxNativeDepth
			 *     (256) where php runs to memory: `$i()` calling `($this)()` hit
			 *     "Maximum native nesting depth reached" at 256 and php reached
			 *     20000. A plain closure, a method and a static call were all
			 *     already iterative; only this shape was not.
			 *   - A Fiber::suspend() reached through `$o(...)` was refused with
			 *     "Cannot suspend across an internal call boundary", because the
			 *     fiber body's nBodyExecDepth and the suspend's nVmExecDepth no
			 *     longer matched. The trampoline PARKS a nested PHP call
			 *     (pParkedSegment); a native re-entry it cannot. That is the whole
			 *     of what stopped phpstan's FiberNodeScopeResolver, whose fiber body
			 *     calls a ClassStatementsGatherer OBJECT and suspends inside it.
			 *
			 * call_user_func(), array_map() and the rest of the C-callback doors
			 * still reach __invoke through VmCallObjectInvoke, and those ARE the
			 * internal boundaries php's fibers cross and PHL's do not (a recorded
			 * generator/fiber divergence). This changes only the dispatch a call site
			 * SPELLS as `$o(...)`. */
			ph7_class_instance *pThis = (ph7_class_instance *)pTos->x.pOther;
			ph7_class_method *pInvMeth = pThis
				? PH7_ClassExtractMethod(pThis->pClass,"__invoke",sizeof("__invoke")-1) : 0;
			if( pInvMeth ){
				/* The compiler sized this body for a ONE-slot callee here, so the
				 * name slot is one more than it budgeted. Ask for it properly rather
				 * than spend VM_STACK_GUARD's slack: the growth is a no-op whenever
				 * the slack is there (which is every ordinary call), and the slot is
				 * released a few lines below by the method branch's own pop, so at
				 * most one is ever outstanding. */
				ph7_value *pInvOldBase = pStack;
				if( !VmGrowOperandStack(pVm,(sxu32)(pTos - pStack) + 2,
				                        &pStack,&pTos,&sState,
				                        pCallTop,ppBaseOwner,pnBaseCap) ){
					PH7_VmMemoryError(&(*pVm));
					goto Abort;
				}
				if( pStack != pInvOldBase ){
					/* The buffer moved: the watermark is a pointer INTO it. Unlike
					 * OP_SPREAD (which re-anchors at the whole capacity), keep it tight —
					 * nLiveTos is what the recycle sweep walks, and this runs on every
					 * `$o(...)`. */
					pHigh = pStack + (pHigh - pInvOldBase);
				}
				pTos++;
				if( pTos > pHigh ){
					/* The name slot is above this activation's high-water mark until the
					 * next fetch point raises it, and an exit between here and the pop
					 * below (an unresolvable callee, the recursion cap) would leave its
					 * blob unswept. */
					pHigh = pTos;
				}
				PH7_MemObjRelease(pTos);
				SyBlobAppend(&pTos->sBlob,(const void *)SyStringData(&pInvMeth->sVmName),
					SyStringLength(&pInvMeth->sVmName));
				MemObjSetType(pTos,MEMOBJ_STRING);
				/* The engine's own function-table key, not a name the program spelled --
				 * the mark VmCallClassMethodLsb writes on its synthetic callee slot, and
				 * what lets PH7_VmGetUserFunction answer for it. */
				pTos->iFlags |= MEMOBJ_AUX_ENGINEFN;
				pTos->nIdx = SXU32_HIGH;
				pArg = &pTos[-1-nCallArgs];
				bEngineCallee = 1;
				/* php dispatches a non-public __invoke through `$o()` from any scope
				 * (it only WARNS at the declaration) -- the second half of what
				 * VmCallObjectInvoke stated, with pVm->bMagicDispatch. */
				bMagicDispatch = 1;
				goto CalleeByName;
			}
			{
				/* No __invoke: php's catchable Error, named after the class.
				 * Building the effective map is what CONSUMES this call's captured
				 * unpack runs, which a refused callee owes just as a dispatched one
				 * does — the map itself is never read from here. */
				pEffCallMap = VmEffCallArgMap(pVm,pInstr,pArg,
					nCallArgs > 0 ? (sxu32)nCallArgs : 0,&sEffMap);
				/* Pin pThis BEFORE popping operands: VmPopOperand releases the callable
				 * slot itself (it pops top-down and the callable IS pTos), which for a
				 * temporary like (new Plain())(...) holds the only reference — popping it
				 * would free pThis before VmRaiseNotCallable reads its class name. */
				if( pThis ){
					pThis->iRef++;
				}
				if( nCallArgs > 0 ){
					VmPopOperand(&pTos,nCallArgs);
				}
				PH7_MemObjRelease(pTos);
				MemObjSetType(pTos,MEMOBJ_NULL);
				pTos->nIdx = SXU32_HIGH;
				if( pThis == 0 ){
					/* An object slot with no instance behind it: nothing to name. */
					sxi32 rcNi = VmThrowFromVm(&(*pVm),"Error",
						"Value of type object is not callable",
						sizeof("Value of type object is not callable")-1);
					if( rcNi == SXERR_ABORT ){ goto Abort; }
					rc = rcNi;
					PH7_THROW_ROUTE_MIDEXPR(rc)
				}
				rc = VmRaiseNotCallable(&(*pVm),pThis);
				PH7_ClassInstanceUnref(pThis);
				if( rc == SXERR_ABORT ){
					goto Abort;
				}
				{
					sxi32 iRp;
					if( VmRecordedResume(pVm,&iRp,sState.pEntryFrame,aInstr) ){
						/* Drain the abandoned outer-expression operands
						 * (`1 + $plainObj()`) to the try's base — one leaked
						 * slot per caught throw otherwise. */
						PH7_RESUME_DRAIN()
						pc = iRp;
						break;
					}
				}
				goto Exception;
			}
		}else{
			/* php: calling a non-callable is a catchable Error naming the type
			 * ("Value of type int is not callable"), or -- for an array -- the shape it
			 * expected. PH7 printed "Invalid function name" and CONTINUED with NULL, so
			 * `$x()` on a number quietly evaluated to nothing. */
			sxi32 rcNc;
			char zMsg[128];
			if( pTos->iFlags & MEMOBJ_HASHMAP ){
				SyBufferFormat(zMsg,sizeof(zMsg),"Array callback must have exactly two elements");
			}else{
				SyBufferFormat(zMsg,sizeof(zMsg),"Value of type %s is not callable",
					VmArithTypeName(pTos));
			}
			/* Consume this call's captured spread runs — a non-callable target
			 * (int/float/bool/null) reaches no dispatch build site. */
			if( pInstr->iP2 & PH7_CALL_SPREAD ){
				VmSpreadConsume(pVm);
			}
			/* Pop given arguments */
			if( nCallArgs > 0 ){
				VmPopOperand(&pTos,nCallArgs);
			}
			/* Settle the call's result slot BEFORE throwing. */
			PH7_MemObjRelease(pTos);
			MemObjSetType(pTos,MEMOBJ_NULL);
			pTos->nIdx = SXU32_HIGH;
			rcNc = VmThrowFromVm(&(*pVm),"Error",zMsg,(sxu32)SyStrlen(zMsg));
			if( rcNc == SXERR_ABORT ){ goto Abort; }
			rc = rcNc;
			/* ENFORCE_RC never consulted pResumeFrame, so an in-place catch
			 * (SXRET_OK + recorded resume) FELL THROUGH and resumed the try body
			 * right after the failed call. Route like OP_THROW. */
			PH7_THROW_ROUTE_MIDEXPR(rc)
		}
		break;
	}
	/* The callee is a NAME in pTos, with its arguments (and, for a method, its
	 * receiver) below it. Reached by falling through from the callable decode
	 * above, and jumped to by the __invoke-object branch, which builds exactly
	 * the two-slot method shape and lands here. */
CalleeByName:
	SyStringInitFromBuf(&sName,SyBlobData(&pTos->sBlob),SyBlobLength(&pTos->sBlob));
	/* php: a leading '\\' on a callable string name ("\\trim", "\\Foo\\bar") just
	 * anchors it to the global namespace — strip it before resolving so a
	 * dynamic call `$f()` / array_map('\\trim', …) finds the function. */
	if( sName.nByte > 0 && sName.zString[0] == '\\' ){
		sName.zString++;
		sName.nByte--;
	}
	/* Ask this call SITE what its callee name meant last time. Resolving it costs up
	 * to four case-insensitive hash lookups -- the user table under the qualified name
	 * and then the global one, then the same pair of the host table -- and on a phpcs
	 * run that was 9.2% of everything the engine did. The site's answer is stamped with
	 * pVm->nCallableGen, so declaring anything retires all of them at once; see
	 * VmCallSite. */
	pSiteEntry = PH7_VmCallSiteAnswer(pVm,pInstr,&sName,bEngineCallee,&bSiteHost);
	if( pSiteEntry ){
		pEntry = bSiteHost ? 0 : pSiteEntry;
	}else
	{
	/* Check for a compiled function first.
	 * Static names are already namespace-qualified by the compiler.
	 * Dynamic names (from variables) use exact match only, matching PHP behavior. */
	pEntry = PH7_VmGetUserFunction(pVm,(const void *)sName.zString,sName.nByte,bEngineCallee);
	/* If the compiler qualified this call with a namespace, and the namespaced
	 * function is not found, retry with the global name (strip the namespace
	 * prefix up to the last backslash) before falling back to host functions.
	 * This mirrors PHP's lookup order for unqualified function calls inside
	 * namespaces. The namespace flag is stored in VmCallArgMap.bIsNamespaced. */
	{
	VmCallArgMap *pCallMap = pEffCallMap;
	if( pEntry == 0 && pCallMap && pCallMap->bIsNamespaced ){
		const char *zFunc;
		const char *zEnd;
		const char *z;
		SyString sGlobal;
		zFunc = sName.zString;
		zEnd  = zFunc + sName.nByte;
		z = zEnd;
		/* Find last namespace separator */
		while( z > zFunc ){
			if( z[-1] == '\\' ){
				break;
			}
			z--;
		}
		if( z > zFunc && z < zEnd ){
			/* Retry lookup using the unqualified/global function name */
			SyStringInitFromBuf(&sGlobal,z,(sxu32)(zEnd - z));
			pEntry = PH7_VmGetUserFunction(pVm,(const void *)sGlobal.zString,sGlobal.nByte,bEngineCallee);
		}
	}
	} /* end VmCallArgMap namespace scope */
	/* A user-table hit is the whole answer; a MISS is not (the host branch below
	 * resolves the rest), so only the hit is recorded here. */
	PH7_VmCallSiteRecord(pVm,pInstr,&sName,bEngineCallee,0,pEntry);
	} /* end call-site cache miss */
	if( pEntry ){
		ph7_vm_func_arg *aFormalArg;
		ph7_class_instance *pThis;
		ph7_value *pFrameStack;
		ph7_vm_func *pVmFunc;
		ph7_class *pSelf;
		ph7_class *pSelfHint;
		VmFrame *pFrame;
		ph7_value *pObj;
		VmSlot sArg;
		sxu32 n;
		sxi32 iArgPreFlags = 0; /* the actual's type before its declared-type check */
		int bClosureThis = 0;
		int bClosureUnbound;
		ph7_class *pClosureScope = 0;
		/* initialize fields */
		pVmFunc = (ph7_vm_func *)pEntry->pUserData;
		pThis = 0;
		pSelf = 0;
		/* A bound PLAIN closure stashed its $this in pVm->pClosureThis (VmClosureUnwrap); consume it
		 * here — transferring the owned reference to this frame's $this (teardown unrefs). Only ever
		 * set for a bound plain closure, which dispatches as a function, so the method branch below
		 * is skipped for it. The matching $__scope (private/protected visibility) rides alongside. */
		if( pVm->pClosureThis ){
			pThis = pVm->pClosureThis;
			pVm->pClosureThis = 0;
			bClosureThis = 1;
		}
		if( pVm->pClosureScope ){
			/* May ride alongside a bound $this, or stand alone for a
			 * scope-only rebind (`bindTo(null, Scope::class)`). */
			pClosureScope = pVm->pClosureScope;
			pVm->pClosureScope = 0;
		}
		/* ...and a rebind that left it with NO `$this` rides alongside both (VmClosureUnwrap). */
		bClosureUnbound = pVm->bClosureUnbound;
		pVm->bClosureUnbound = 0;
		if( pVmFunc->iFlags & VM_FUNC_CLASS_METHOD ){
			ph7_class_method *pMeth;
			/* Class method call */
			ph7_value *pTarget = &pTos[-1];
			if( pTarget >= pStack && (pTarget->iFlags & (MEMOBJ_STRING|MEMOBJ_OBJ|MEMOBJ_NULL)) ){
				/* Extract the 'this' pointer */
				if(pTarget->iFlags & MEMOBJ_OBJ ){
					/* Instance already loaded */
					pThis = (ph7_class_instance *)pTarget->x.pOther;
					pThis->iRef++;
					pSelf = pThis->pClass;
				}
				if( pSelf == 0 ){
					if( (pTarget->iFlags & MEMOBJ_STRING) && SyBlobLength(&pTarget->sBlob) > 0 ){
						/* "Late Static Binding" class name */
						pSelf = PH7_VmExtractClass(&(*pVm),(const char *)SyBlobData(&pTarget->sBlob),
							SyBlobLength(&pTarget->sBlob),FALSE,0);
					}
					if( pSelf == 0 ){
						pSelf = (ph7_class *)pVmFunc->pUserData;
					}
				}
				if( pThis == 0  ){
					VmFrame *pFrameLocal = pVm->pFrame;
					pFrameLocal = VmSkipExceptionFrames(pFrameLocal);
					if( pFrameLocal->pParent ){
						/* TICKET-1433-52: Make sure the '$this' variable is available to the current scope */
						pThis = pFrameLocal->pThis;
						if( pThis ){
							/* ...but only a NON-static method runs on it. `self::run()`
							 * from an instance method reaches a static run() with no
							 * `$this` in php: isset($this) is false there, and a
							 * callback it builds ('parent::im') has no receiver. */
							ph7_class *pDecl = pVmFunc->pUserData ? (ph7_class *)pVmFunc->pUserData : pSelf;
							ph7_class_method *pCallee = PH7_ClassExtractMethod(pDecl,
								pVmFunc->sName.zString,pVmFunc->sName.nByte);
							if( pCallee == 0 && pDecl != pSelf ){
								pCallee = PH7_ClassExtractMethod(pSelf,
									pVmFunc->sName.zString,pVmFunc->sName.nByte);
							}
							if( pCallee && &pCallee->sFunc == pVmFunc
							 && (pCallee->iFlags & PH7_CLASS_ATTR_STATIC) ){
								pThis = 0;
							}else{
								pThis->iRef++;
							}
						}
					}
				}
				VmPopOperand(&pTos,1);
				PH7_MemObjRelease(pTos);
				/* Synchronize pointers. The method-name slot popped above sat BETWEEN
				 * this call's arguments and the (already-removed) target — so only now
				 * is pTos one past the last actual argument. Re-derive the unpack
				 * expansion against this corrected top: VmSpreadOwnExtra reconstructs
				 * from run ends, which the extra target slot would otherwise offset,
				 * undercounting a spread method's arguments (`$o->m(...$a, x: 1)`). */
				nCallArgs = pInstr->iP1 + ((pInstr->iP2 & PH7_CALL_SPREAD)
					? VmSpreadOwnExtra(&(*pVm),pInstr->iP1,pTos) : 0);
				pArg = &pTos[-nCallArgs];
				/* TICKET 1433-50: This is a very very unlikely scenario that occurs when the 'genius'
				 * user have already computed the random generated unique class method name
				 * and tries to call it outside it's context [i.e: global scope]. In that
				 * case we have to synchronize pointers to avoid stack underflow.
				 */
				while( pArg < pStack ){
					pArg++;
				}
				if( pSelf && pVm->bReflectBypass ){
					/* ReflectionMethod::invoke()/getClosure(): PHP 8.1+ reflection
					 * ignores visibility. Consume-once so nested calls made by the
					 * invoked body are checked normally. */
					pVm->bReflectBypass = 0;
				}else
				if( pSelf && bMagicDispatch && PH7_MagicMethodMustBePublic(&pVmFunc->sName) ){
					/* The ENGINE reaching for a magic method php requires to be public.
					 * php only WARNS at such a declaration and then dispatches the method
					 * regardless -- the engine calling `__get` is not the outside world
					 * reaching for a private member -- so a non-public
					 * `__get`/`__call`/`__invoke`/`__sleep`/... still runs, where PHL threw
					 * `Call to private method C::__get()` at the ACCESS and killed the
					 * script.
					 *
					 * The latch is set by PH7_VmCallMagicMethod at the engine's own
					 * dispatch sites. It is NOT inferred from the instruction: a
					 * first-class `$o->__get(...)` and `$o->__get('x')` reach the same C
					 * dispatcher, and php denies both. */
				}else
				if( pSelf && !bMemberScreened ){ /* Paranoid edition */
					/* Check if the call is allowed. php binds non-public method
					 * access by the DECLARING class (pVmFunc->pUserData — the class
					 * the callee was compiled in), NOT the instance's class: an
					 * inherited base method calling $this->priv() on a child
					 * instance passes, a child's private SHADOW doesn't hijack the
					 * check for a parent callee, and the denial message names the
					 * declaring class like php. */
					ph7_class *pDeclClass = pVmFunc->pUserData ? (ph7_class *)pVmFunc->pUserData : pSelf;
					ph7_class *pOwnerClass;
					pMeth = PH7_ClassExtractMethod(pDeclClass,pVmFunc->sName.zString,pVmFunc->sName.nByte);
					if( pMeth == 0 && pDeclClass != pSelf ){
						pMeth = PH7_ClassExtractMethod(pSelf,pVmFunc->sName.zString,pVmFunc->sName.nByte);
					}
					if( pMeth && pMeth->iProtection != PH7_CLASS_PROT_PUBLIC ){
						/* ...except that a TRAIT is not a class php still has at run time: it
						 * composed the method INTO the using class, so that class owns the
						 * rule and the name. Deciding against the trait refused a protected
						 * trait method to a SUBCLASS of the composing class (which uses no
						 * trait of its own) — `class Az { use Tz; } class Bz extends Az {
						 * $this->pr(); }` was a fatal php runs. Identity for every non-trait
						 * method. */
						pOwnerClass = PH7_VmMethodScopeName(&(*pVm),pSelf,pMeth);
						if( pThis && PH7_VmScopeOwnsPrivateMethod(&(*pVm),pSelf,pMeth) ){
							/* the caller's OWN private method, composed into its class and
							 * the receiver's alike (a trait both use): php reaches it, and
							 * its `__CLASS__` names the caller's class */
							pMemberFoundIn = PH7_VmCallerScope(&(*pVm));
						}else
						if( !PH7_VmClassMemberAccess(&(*pVm),pOwnerClass,&pVmFunc->sName,pMeth->iProtection,FALSE) ){
							/* php throws a CATCHABLE Error here. The old code merely PRINTED an
							 * uncaught-exception report and aborted, so `try { $o->priv(); }
							 * catch (Error $e)` never caught it and the script died. */
							char zMsg[256];
							sxi32 rcVis;
							/* php NAMES the calling scope when there is one — "from scope C" —
							 * and says "global scope" only outside every class; the wording is
							 * shared with the first-class-callable screen
							 * (VmMethodVisibilityMsg). */
							VmMethodVisibilityMsg(&(*pVm),pOwnerClass,
								pVmFunc->sName.zString,pVmFunc->sName.nByte,
								pMeth->iProtection,zMsg,sizeof(zMsg));
							/* Consume this call's captured spread runs — this visibility
							 * error exits before the pVmFunc build below. */
							if( pInstr->iP2 & PH7_CALL_SPREAD ){
								VmSpreadConsume(pVm);
							}
							/* Pop given arguments, and leave the call's NULL result behind. */
							if( nCallArgs > 0 ){
								VmPopOperand(&pTos,nCallArgs);
							}
							PH7_MemObjRelease(pTos);
							MemObjSetType(pTos,MEMOBJ_NULL);
							pTos->nIdx = SXU32_HIGH;
							rcVis = VmThrowFromVm(&(*pVm),"Error",zMsg,(sxu32)SyStrlen(zMsg));
							if( rcVis == SXERR_ABORT ){ goto Abort; }
							rc = rcVis;
							/* ENFORCE_RC never consulted pResumeFrame, so an in-place
							 * catch (SXRET_OK + recorded resume) FELL THROUGH and
							 * dispatched the DENIED method anyway. Route like OP_THROW. */
							PH7_THROW_ROUTE_MIDEXPR(rc)
						}
					}
				}
			}
		}
		/* pArg is now finalized for every pVmFunc callee (a method call popped its
		 * method-name slot above; functions/closures/generators keep the top base).
		 * Build the PHP 8.1 effective spread-key map here so the generator and the
		 * install path below both see it — and so this call's captured runs are
		 * consumed exactly once, against the correct base. */
		pEffCallMap = VmEffCallArgMap(pVm,pInstr,pArg,
			nCallArgs > 0 ? (sxu32)nCallArgs : 0,&sEffMap);
		/* Check the PHP call-depth cap (the sole site).
		 * Default is unbounded (heap-bound recursion, decoupled from the C stack
		 * by the stage-2 trampoline); the C stack is guarded separately by
		 * nMaxNativeDepth. This fires only when an embedder configures a cap, and
		 * then raises a clean non-catchable fatal (was: silently set NULL and
		 * continue) and halts. */
		if( VmRecursionExceeded(pVm) ){
			/* Args and the function-name slot are released by the Abort label,
			 * which walks the whole operand stack — don't release them here. */
			VmRecursionFatal(&(*pVm));
			goto Abort;
		}
		if( pVmFunc->pNextName ){
			/* Function is candidate for overloading,select the appropriate function to call */
			pVmFunc = VmOverload(&(*pVm),pVmFunc,pArg,(int)(pTos-pArg));
		}
		/* Self class for a param type hint (resolves `self`/`parent` and qualifies the error's
		 * `Class::method`). Computed after overload resolution so it reflects the selected method.
		 * A normal method uses its DECLARING class (pVmFunc->pUserData), so an inherited `self`-typed
		 * param accepts a base instance — matching PHP. A TRAIT method shares one ph7_class_method
		 * whose pUserData is the TRAIT, but PHP resolves `self`/`parent` (and the message) to the
		 * USING class; we don't carry the using class on the shared struct, so fall back to the
		 * runtime class (pSelf) — correct when the trait is used directly (only slightly stricter for
		 * a trait used in a base class then called on a subclass). Free functions/closures → pSelf. */
		pSelfHint = pSelf;
		if( pVmFunc->iFlags & VM_FUNC_CLASS_METHOD ){
			ph7_class *pDecl = (ph7_class *)pVmFunc->pUserData;
			if( pDecl && (pDecl->iFlags & PH7_CLASS_TRAIT) == 0 ){
				pSelfHint = pDecl;
			}
		}
		if( pSelf == 0 && (pVmFunc->iFlags & VM_FUNC_CLOSURE) ){
			/* Push the closure's called-class as this frame's LSB class so
			 * `static::` inside the body resolves like php. An explicit
			 * Closure::bind/bindTo scope rebinds the called-class; otherwise use
			 * the class captured at the closure's creation site. self::/parent::
			 * still use the declaring-class scope (PH7_VmPeekDeclaringClass); done
			 * after pSelfHint so a `self`-typed param is unaffected. */
			if( bClosureThis && pThis ){
				/* A bound receiver IS php's called scope, whatever scope rides with it. */
				pSelf = pThis->pClass;
			}else if( pClosureScope ){
				pSelf = pClosureScope;
			}else if( pVmFunc->pLsbClass && bClosureUnbound != PH7_CLOSURE_UNSCOPED ){
				pSelf = (ph7_class *)pVmFunc->pLsbClass;
			}
		}
		{
			/* (the handler a __call dispatch is entering consumes its latch) */
			SyString sCalledAs = pVm->sDeprecCalled;
			sxu8 bEntryNoLoc = pVm->bEntryNoLoc;
			sxu8 bSaveNoLoc = pVm->bNoFrameLoc;
			SyStringInitFromBuf(&pVm->sDeprecCalled,0,0);
			pVm->bEntryNoLoc = 0;
			if( SySetUsed(&pVmFunc->aAttrs) > 0 ){
				/* (the exception handler is entered with no PHP frame under it) */
				pVm->bNoFrameLoc = bEntryNoLoc ? 1 : bSaveNoLoc;
				/* php 8.4 #[\Deprecated] runtime notice — once per call, before
				 * execution (generators: at the g(...) call site, like php). */
				/* (a closure with a scope is named as a method of it, php's
				 * `Method C::{closure:...}()`) */
				VmDeprecatedAttrNoticeAs(&(*pVm),pVmFunc,
					(pVmFunc->iFlags & VM_FUNC_CLASS_METHOD) ? pSelfHint
					: (SyStringLength(&pVmFunc->sClosureName) > 0
					   && bClosureUnbound != PH7_CLOSURE_UNSCOPED
					   ? (pClosureScope ? pClosureScope : (ph7_class *)pVmFunc->pLsbClass) : 0),
					sCalledAs.nByte > 0 ? &sCalledAs : 0);
				pVm->bNoFrameLoc = bSaveNoLoc;
			}
		}
		/* php 8.5 #[\NoDiscard]: the CALL SITE decided this answer is thrown away
		 * (the codegen's bDiscard, php's !RETURN_VALUE_USED), and a `(void)` cast
		 * in front of the statement is what clears it. Raised before the body, so
		 * a callee that throws has already warned — php's order. */
		if( (pVmFunc->iFlags & VM_FUNC_NODISCARD) && bResultDropped ){
			/* php calls it a "method" whenever the callee has a class SCOPE, and a
			 * closure declared in a class body has one -- `C::{closure:C::go():3}`. */
			ph7_class *pNdClass = 0;
			if( pVmFunc->iFlags & VM_FUNC_CLASS_METHOD ){
				pNdClass = pSelfHint;
			}else if( pVmFunc->iFlags & VM_FUNC_CLOSURE ){
				pNdClass = (ph7_class *)pVmFunc->pLsbClass;
			}
			VmNoDiscardWarn(&(*pVm),pVmFunc,pNdClass);
		}
		/* D1: resolve deferred plain-var arguments against this callee's declaration
		 * now — BEFORE the native/generator splits and VmEnterFrame, while pVm->pFrame is
		 * still the caller. pVmFunc is final here (post-overload). Covers plain functions,
		 * methods, closures, dynamic-name calls, generators and native methods uniformly;
		 * only the SOURCE of the by-ref positions differs between the last one and the
		 * rest (a signature string vs. compiled formal parameters). */
		{
			sxi32 rcDA;
			ph7_user_func *pInvHost = 0;
			ph7_vm_func *pShape = VmClosureInvokeShape(&(*pVm),pVmFunc,pThis,&pInvHost);
			if( pShape != pVmFunc ){
				/* Closure::__invoke: the closure's own parameter list. */
				rcDA = pShape ? PH7_VmResolveDeferredArgs(&(*pVm),pArg,pTos,
					(ph7_vm_func_arg *)SySetBasePtr(&pShape->aArgs),SySetUsed(&pShape->aArgs),
					0,0,0,pEffCallMap)
					: PH7_VmResolveDeferredArgs(&(*pVm),pArg,pTos,0,0,
						pInvHost ? VmHostSlotByRefMask(pInvHost,pEffCallMap,(sxu32)(pTos - pArg)) : 0,
						0,0,pEffCallMap);
			}else if( pVmFunc->iFlags & VM_FUNC_NATIVE ){
				/* A native method declares no formal parameters to match against —
				 * its by-ref positions come from the same signature-derived mask a
				 * builtin uses, so resolve them the builtin way. Sharing this one
				 * site (rather than repeating it in the branch below) keeps the
				 * throw routing identical for both kinds of callee. */
				/* (by the parameter a NAME picks, not the slot it was written in) */
				rcDA = PH7_VmResolveDeferredArgs(&(*pVm),pArg,pTos,0,0,
					VmHostSlotByRefMask(pVmFunc->pNative,pEffCallMap,(sxu32)(pTos - pArg)),0,0,pEffCallMap);
			}else{
				rcDA = PH7_VmResolveDeferredArgs(&(*pVm),pArg,pTos,
					(ph7_vm_func_arg *)SySetBasePtr(&pVmFunc->aArgs),SySetUsed(&pVmFunc->aArgs),
					0,0,0,pEffCallMap);
			}
			PH7_DISPATCH_ENFORCE_RC(rcDA)
		}
		if( pVmFunc->iFlags & VM_FUNC_NATIVE ){
			/* C-bodied method (VM_FUNC_NATIVE): hand it to the foreign-function path.
			 *
			 * Everything a METHOD needs has already happened above — the sVmName
			 * lookup, overload selection, $this / self / late-static-binding
			 * resolution, the visibility check, the #[\Deprecated] notice, deferred
			 * argument materialization — and everything BELOW is exactly what a C
			 * body has no use for: a frame, an operand stack, a call record.
			 *
			 * The stack shape already matches a builtin's, because the method branch
			 * popped both the method-name slot and the target slot: [pArg,pTos) are
			 * this call's arguments and pTos is the slot that receives the result.
			 * So the jump lands on shared code, not a copy of it. */
			pFunc = pVmFunc->pNative;
			pNativeOwned = pThis; /* borrowed; the shared tail drops this reference */
			/* A `C::m()` call reaches the method path with no object in the target
			 * slot, and the path then adopts the CALLER's $this so an instance-context
			 * `self::m()` still finds one. A native STATIC method must not see that —
			 * it would read its argument list one slot off — so the receiver handed to
			 * the body is gated on the declaration, not on what the fallback found. */
			pNativeRecv = (pVmFunc->iFlags & VM_FUNC_NATIVE_STATIC) ? 0 : pThis;
			pNativeClass = pSelf;
			pNativeMethod = pVmFunc;
			/* php's `class` key is the DECLARING class, which oo.c parks on the
			 * method's pUserData -- an inherited native method reports the base,
			 * not the receiver's class (SplTempFileObject->setMaxLineLen() is
			 * `SplFileObject->setMaxLineLen` in php's trace). */
			pNativeDeclClass = pVmFunc->pUserData ? (ph7_class *)pVmFunc->pUserData
				: (pThis ? pThis->pClass : pSelf);
			goto NativeCall;
		}
		if( pVmFunc->iFlags & VM_FUNC_GENERATOR ){
			/* Generator function: return a Generator object instead of executing */
			ph7_exec_ctx *pExecCtx;
			ph7_generator *pGenerator;
			ph7_class_instance *pGenObj;
			ph7_value *pCtxAttr;
			SyString sAttrName;
			ph7_value **apCallArgs;
			SyString *aGenArgName; /* the named extras' names, inside apCallArgs's block */
			int nGenArgs, iArg;
			sxi32 iGenHole = -1; /* a named call's unbound required formal */
			/* Collect arguments from the operand stack */
			nGenArgs = (int)(pTos - pArg);
			apCallArgs = 0;
			aGenArgName = 0;
			if( nGenArgs > 0 ){
				/* php refuses a non-variable in a by-ref position at the CALL, and for
				 * a generator this IS the call. Routed like the branch's other
				 * pre-frame throws below: no callee frame exists yet, so drop the
				 * arguments plus the function-name slot and land the enclosing try. */
				rc = VmScreenGenByRefArgs(&(*pVm),pVmFunc,pEffCallMap,pArg,
					(sxu32)nGenArgs,pSelfHint);
				if( rc != SXRET_OK ){
					if( rc == PH7_ABORT ){
						goto Abort;
					}
					PH7_INLINE_RESUME_BREAK()
					VmPopOperand(&pTos,nCallArgs + 1);
					{
						sxi32 iRpB;
						if( VmRecordedResume(pVm,&iRpB,sState.pEntryFrame,aInstr) ){
							pc = iRpB;
							break;
						}
					}
					goto Exception;
				}
			}
			if( nGenArgs > 0 ){
				/* A named call binds each actual to the formal it NAMES and leaves the
				 * formals BETWEEN two named ones on their defaults, so the reordered
				 * list carries one entry per formal and can be LONGER than the number
				 * of actuals. */
				sxu32 nSpan = (sxu32)nGenArgs + SySetUsed(&pVmFunc->aArgs);
				/* One block: the laid-out list, the actuals it is laid out from, and
				 * the names of the extras the variadic keys (see VmCtxBindNamedArgs). */
				apCallArgs = (ph7_value **)SyMemBackendAlloc(&pVm->sAllocator,
					(nSpan + (sxu32)nGenArgs) * sizeof(ph7_value *) + nSpan * sizeof(SyString));
				if( apCallArgs == 0 ){
					/* OOM: fall back to zero args rather than NULL-deref */
					nGenArgs = 0;
				}else{
					ph7_value **apActual = &apCallArgs[nSpan];
					int didReorder = 0;
					for( iArg = 0; iArg < nGenArgs; iArg++ ){
						apActual[iArg] = &pArg[iArg];
					}
					if( pEffCallMap && pEffCallMap->bHasNamed ){
						int nBound = 0;
						aGenArgName = (SyString *)&apActual[nGenArgs];
						rc = VmCtxBindNamedArgs(&(*pVm),pVmFunc,pEffCallMap,
							(sxu32)nGenArgs,apActual,apCallArgs,aGenArgName,&nBound,&iGenHole);
						if( rc == PH7_ABORT ){
							SyMemBackendFree(&pVm->sAllocator, apCallArgs);
							goto Abort;
						}
						if( rc == PH7_EXCEPTION ){
							/* A named-argument error is php's catchable \Error (a hole's
							 * ArgumentCountError is the body's, thrown on its frame
							 * below). No callee frame exists yet on this
							 * branch (the generator body never runs and VmEnterFrame is
							 * further down), so route it like the other pre-frame
							 * OP_CALL throws: drop the args + the function-name slot and
							 * land the enclosing try. */
							SyMemBackendFree(&pVm->sAllocator, apCallArgs);
							PH7_INLINE_RESUME_BREAK()
							VmPopOperand(&pTos,nCallArgs + 1);
							{
								sxi32 iRpN;
								if( VmRecordedResume(pVm,&iRpN,sState.pEntryFrame,aInstr) ){
									pc = iRpN;
									break;
								}
							}
							goto Exception;
						}
						if( rc == SXRET_OK ){
							nGenArgs = nBound;
							didReorder = 1;
						}else{
							/* Out of memory: keep the positional order rather than
							 * pass an unfilled list. */
							aGenArgName = 0;
						}
					}
					if( !didReorder ){
						for( iArg = 0; iArg < nGenArgs; iArg++ ){
							apCallArgs[iArg] = apActual[iArg];
						}
					}
				}
			}
			/* Create execution context and generator wrapper */
			pExecCtx = VmNewExecCtx(pVm, pVmFunc);
			if( pExecCtx == 0 ){
				if( apCallArgs ) SyMemBackendFree(&pVm->sAllocator, apCallArgs);
				VmErrorFormat(&(*pVm), PH7_CTX_ERR,
					"Out of memory while creating generator for '%z'", &pVmFunc->sName);
				break;
			}
			/* php's called-scope for the generator BODY: its frame is detached and
			 * created before the receiver is known, so stamp it here, where the call
			 * that made the generator still has it. A trait method's executing scope
			 * is found by walking this class (VmTraitScopeFrom), and without it a
			 * generator declared in a trait could not reach the class's protected
			 * members -- the one activation shape the frame walk cannot recover. */
			pExecCtx->pFrame->pSelfClass = pSelf ? pSelf : (pThis ? pThis->pClass : 0);
			/* And the LATE-STATIC-BINDING class, which is a different question: `self::`
			 * is the declaring scope above, `static::` is the class the call was made
			 * THROUGH. The body resumes long after this call returned, so pVm->aSelf no
			 * longer holds it and `static::class` / `new static` / `static::m()` inside a
			 * generator answered `Class "static" not found`. VmStartCtx republishes this
			 * for the body's duration. An instance call means the receiver's class; a
			 * static one means the class the call named. */
			pExecCtx->pLsbClass = pThis ? pThis->pClass : (pSelf ? pSelf : 0);
			pGenerator = VmNewGenerator(pVm, pExecCtx);
			if( pGenerator == 0 ){
				VmReleaseExecCtx(pVm, pExecCtx);
				if( apCallArgs ) SyMemBackendFree(&pVm->sAllocator, apCallArgs);
				VmErrorFormat(&(*pVm), PH7_CTX_ERR,
					"Out of memory while creating generator for '%z'", &pVmFunc->sName);
				break;
			}
			/* Set up the frame with arguments, closure env, $this. A refusal raised
			 * while they bind shows this frame in its trace, called from THIS line;
			 * the detached frame had none, and printed line 1. */
			VmStampCoroutineCallSite(pVm, pExecCtx);
			pExecCtx->bUnboundThis = (sxu8)bClosureUnbound;
			pExecCtx->pFrame->pParent = pVm->pFrame;
			pVm->pFrame = pExecCtx->pFrame;
			if( iGenHole >= 0 ){
				/* A named hole is refused from inside the body too, so on this frame. */
				rc = VmCtxThrowNamedHole(pVm, pVmFunc, pSelfHint, iGenHole);
			}else{
				rc = VmFiberSetupFrame(pVm, pExecCtx, pThis, nGenArgs, apCallArgs, aGenArgName,
					pEffCallMap ? (pEffCallMap->bStrict ? 1 : 0) : (pVm->bCurStrict ? 1 : 0),
					pSelfHint,
					TRUE/*generator: the g(...) call site is in the message*/,
					TRUE/*a source-level call binds a by-ref parameter to the caller's slot*/);
			}
			pVm->pFrame = pExecCtx->pFrame->pParent;
			pExecCtx->pFrame->pParent = 0;
			if( apCallArgs ){
				SyMemBackendFree(&pVm->sAllocator, apCallArgs);
			}
			if( rc != SXRET_OK ){
				VmReleaseGenerator(pVm, pGenerator);
				if( pThis ){
					PH7_ClassInstanceUnref(pThis);
				}
				if( rc == SXERR_ABORT ){
					goto Abort;
				}
				if( rc == PH7_EXCEPTION ){
					/* A declared-type TypeError thrown while binding the
					 * generator's arguments (php binds + type-checks eagerly at
					 * the g(...) call site, before any resume — band A #2). If
					 * an inline try THIS exec owns caught it, land at its
					 * redirect (the drain subsumes the operand pops); else pop
					 * the args + function name and route like the other
					 * OP_CALL throw paths. */
					PH7_INLINE_RESUME_BREAK()
					VmPopOperand(&pTos,nCallArgs + 1);
					{
						sxi32 iRpG;
						if( VmRecordedResume(pVm,&iRpG,sState.pEntryFrame,aInstr) ){
							pc = iRpG;
							break;
						}
					}
					goto Exception;
				}
				break;
			}
			/* Create Generator class instance -- while the Closure it came from is
			 * still held, so the two never share a handle. */
			pGenObj = PH7_NewClassInstance(pVm, pVm->pGeneratorClass);
			if( pGenObj == 0 ){
				VmReleaseGenerator(pVm, pGenerator);
				break;
			}
			if( pViaClosure && pVm->pCallClosure == pViaClosure && pExecCtx->pFrame ){
				/* ...and the body keeps it, as php's generator holds its closure. */
				pExecCtx->pFrame->pClosureObj = pViaClosure;
				pVm->pCallClosure = 0;
			}else if( pExecCtx->pFrame && pExecCtx->pFrame->pClosureObj == 0 && pVm->pCallbackClosure
			 && PH7_VmClosureNamesFunc(pVm,pVm->pCallbackClosure,pVmFunc) ){
				pExecCtx->pFrame->pClosureObj = pVm->pCallbackClosure;
				pExecCtx->pFrame->pClosureObj->iRef++;
				pVm->pCallbackClosure = 0;
			}
			/* Store generator in __ctx attribute */
			SyStringInitFromBuf(&sAttrName, "__ctx", 5);
			pCtxAttr = PH7_ClassInstanceFetchAttr(pGenObj, &sAttrName);
			if( pCtxAttr ){
				pCtxAttr->x.pOther = pGenerator;
				MemObjSetType(pCtxAttr, MEMOBJ_RES);
			}
			/* Pop args and function name, push Generator object. PH7_NewClassInstance
			 * already returns iRef==1, held by this stack value (mirrors OP_NEW) — do
			 * NOT bump again, or the object never unrefs to 0 on unset / out-of-scope
			 * and its __destruct (which runs pending `finally` blocks and frees the
			 * exec context) never fires. */
			{
				/* The body bound its OWN copies of the arguments (VmFiberSetupFrame):
				 * the caller's go now, first to last, like an ordinary call's. Kept,
				 * every one of them outlived the generator -- its destructor never
				 * ran -- and the first was overwritten below without a release. */
				sxi32 k;
				for( k = nCallArgs ; k >= 1 ; --k ){
					PH7_MemObjRelease(&pTos[-k]);
				}
			}
			PH7_MemObjRelease(pTos);
			pTos = &pTos[-nCallArgs];
			pTos->x.pOther = pGenObj;
			MemObjSetType(pTos, MEMOBJ_OBJ);
			if( pThis ){
				PH7_ClassInstanceUnref(pThis);
			}
			break;
		}
		/* Extract the formal argument set */
		aFormalArg = (ph7_vm_func_arg *)SySetBasePtr(&pVmFunc->aArgs);
		/* Create a new VM frame  */
		rc = VmEnterFrame(&(*pVm),pVmFunc,pThis,&pFrame);
		if( rc == SXRET_OK && pFrame && (bCallbackWeak || pVm->pNativeFrameName) ){
			/* An INTERNAL function reached for this callback, so the frame above it
			 * is that builtin's and not user code: php names no call site in an
			 * argument diagnostic raised here. The same latch already decides the
			 * binding mode and the too-few wording; this records it on the frame,
			 * because the type error is raised further down the argument-binding
			 * path than the latch survives. */
			pFrame->iFlags |= VM_FRAME_NATIVE_CALLER;
			/* ...and WHICH builtin, because php gives it a backtrace frame of its own
			 * (the callback's carries no file/line instead). pCalleeName is the host
			 * function currently running, saved/restored around every dispatch. */
			pFrame->pNativeCaller = pVm->pNativeFrameName
				? pVm->pNativeFrameName : pVm->pCalleeName;
			/* Consume: the latch describes ONE call, and a call the callback body
			 * makes must not inherit it. */
			pVm->pNativeFrameName = 0;
		}else if( rc == SXRET_OK && pFrame && pNativeTrace ){
			/* An autoloader a builtin triggered: that builtin's trace frame, and
			 * nothing else of the callback shape (VM_FRAME_NATIVE_TRACE). */
			pFrame->iFlags |= VM_FRAME_NATIVE_TRACE;
			pFrame->pNativeCaller = pNativeTrace;
		}
		if( rc == SXRET_OK ){
			/* This activation now needs the function it is about to run. For a
			 * run-time closure that is a hold on its per-instantiation copy, so the
			 * copy cannot be freed under a body that is still executing when its
			 * last Closure object dies. VmLeaveFrame / VmFreeDetachedFrame give it
			 * back -- and a coroutine's DETACHED body frame keeps it for exactly as
			 * long as the frame lives, which is what a suspended generator needs. */
			PH7_VmClosureFuncRef(pVmFunc);
		}
		if( rc == SXRET_OK && pFrame && pViaClosure && pVm->pCallClosure == pViaClosure ){
			/* The Closure this call went through lives as long as the activation. */
			pFrame->pClosureObj = pViaClosure;
			pVm->pCallClosure = 0;
		}else if( rc == SXRET_OK && pFrame && pFrame->pClosureObj == 0 && pVm->pCallbackClosure
		 && PH7_VmClosureNamesFunc(pVm,pVm->pCallbackClosure,pVmFunc) ){
			/* ...and so does the one a callback dispatch unwrapped. */
			pFrame->pClosureObj = pVm->pCallbackClosure;
			pFrame->pClosureObj->iRef++;
			pVm->pCallbackClosure = 0;
		}
		if( rc == SXRET_OK && pFrame && pSelf ){
			/* php's called-scope: the class this call was made THROUGH. Same as the
			 * receiver's for an instance call, and the named class for a static one --
			 * which is the only way to say which class composed a static TRAIT method. */
			pFrame->pSelfClass = pSelf;
		}
		if( rc == SXRET_OK && pFrame && pMemberFoundIn && (pVmFunc->iFlags & VM_FUNC_CLASS_METHOD)
		 && pVmFunc->pUserData && (((ph7_class *)pVmFunc->pUserData)->iFlags & PH7_CLASS_TRAIT) ){
			/* ...but a FORWARDED static call (`parent::m()`, `self::m()`) keeps the LSB
			 * class on aSelf, and a trait method reached that way was composed into the
			 * class the lookup FOUND it in: the walk for its self/parent/__CLASS__
			 * starts there */
			pFrame->pSelfClass = pMemberFoundIn;
		}
		if( rc == SXRET_OK && pFrame && pFrame->pThis && !bClosureThis ){
			/* A STATIC method reached through an object (`$o->sm()`, `[$o,'sm']`):
			 * the object names the called class and nothing more -- php binds no
			 * `$this` in a static body. The frame does not own a method call's
			 * receiver (the stack does), so it is simply not handed over -- and
			 * the reference taken for it above, which the `$this` variable would
			 * have inherited and released with the frame, goes back now: kept,
			 * it outlived every holder and the object was never destructed. */
			if( pVmFunc->iFlags & VM_FUNC_METHOD_STATIC ){
				if( pSelf == 0 ){
					pFrame->pSelfClass = pFrame->pThis->pClass;
				}
				pFrame->pThis = 0;
				if( pThis ){
					PH7_ClassInstanceUnref(pThis);
					pThis = 0;
				}
			}
		}
		if( rc != SXRET_OK ){
			/* Raise exception: Out of memory */
			VmErrorFormat(&(*pVm),PH7_CTX_ERR,
				"PH7 is running out of memory while calling function '%z',NULL will be returned",
				&pVmFunc->sName);
			/* The frame that would own (and later release) $this never got created; for a bound
			 * plain closure the consumed transient is the object's ONLY ref, so release it here
			 * to avoid a leak (a method call's pThis stays owned by the receiver on the stack). */
			if( bClosureThis && pThis ){
				PH7_ClassInstanceUnref(pThis);
			}
			/* Pop given arguments */
			if( nCallArgs > 0 ){
				VmPopOperand(&pTos,nCallArgs);
			}
			/* Assume a null return value so that the program continue it's execution normally */
			PH7_MemObjRelease(pTos);
			break;
		}
		if( pClosureScope ){
			/* Plain closure with an explicit scope — bound (bindTo($o, Scope::class) /
			 * call($o)) or scope-only (bindTo(null, Scope::class)): private/protected
			 * access inside the body resolves against it. */
			pFrame->pBoundScope = pClosureScope;
		}else if( bClosureUnbound == PH7_CLOSURE_UNSCOPED ){
			pFrame->iFlags |= VM_FRAME_UNSCOPED;
		}
		/* Stamp the ACTUAL call arity for func_num_args()/func_get_args() (band
		 * A #4): sArg over-counts (defaulted params installed, variadic packed
		 * as one entry) so php's answers can't be derived from it. */
		pFrame->nActualArgs = (int)(pTos - pArg);
		pVm->pBindArgs = pArg;
		pVm->nBindArgs = (sxu32)(pTos - pArg);
		pVm->nBindAt = 0;
		pVm->pBindFrame = (void *)pFrame;
		pVm->apBindArgv = 0;
		pVm->pBindVariadic = 0;
		pVm->aBindName = 0;
		if( pThis && (((pVmFunc->iFlags & (VM_FUNC_CLASS_METHOD|VM_FUNC_METHOD_STATIC)) == VM_FUNC_CLASS_METHOD)
		              || bClosureThis) ){
			/* Install the '$this' variable (a method call, or a bound plain closure — Increment 2).
			 * Not for a STATIC method reached through an object: php binds no `$this` there. */
			static const SyString sThis = { "this" , sizeof("this") - 1 };
			pObj = VmExtractMemObj(&(*pVm),&sThis,FALSE,TRUE);
			if( pObj ){
				/* Reflect the change */
				pObj->x.pOther = pThis;
				MemObjSetType(pObj,MEMOBJ_OBJ);
			}
		}else if( (pVmFunc->iFlags & VM_FUNC_CLOSURE) && !bClosureThis && !bClosureUnbound ){
			/* A closure made in a method runs on the receiver it captured, and php has it
			 * from the start of the call: an argument refusal's trace names the frame
			 * `C->{closure:…}()`. The rest of the captured environment is installed after
			 * the arguments bind, below; `$this` alone comes first, where a method's does.
			 * Not once a rebind has dropped it: that clone shares this function, capture and
			 * all, with the closure it was made from. */
			ph7_vm_func_closure_env *aEnv = (ph7_vm_func_closure_env *)SySetBasePtr(&pVmFunc->aClosureEnv);
			for( n = 0 ; n < SySetUsed(&pVmFunc->aClosureEnv) ; ++n ){
				if( SyStringLength(&aEnv[n].sName) == sizeof("this")-1
				 && SyMemcmp(SyStringData(&aEnv[n].sName),"this",sizeof("this")-1) == 0 ){
					if( (aEnv[n].iFlags & VM_FUNC_ARG_IGNORE) == 0
					 || (aEnv[n].sValue.iFlags & MEMOBJ_NULL) == 0 ){
						pObj = VmExtractMemObj(&(*pVm),&aEnv[n].sName,FALSE,TRUE);
						if( pObj ){
							PH7_MemObjRelease(pObj);
							PH7_MemObjStore(&aEnv[n].sValue,pObj);
						}
					}
					break;
				}
			}
		}
		/* (a static variable is bound where its `static` statement runs: OP_STATIC) */
		/* Push arguments in the local frame */
		{
		VmCallArgMap *pCallMap3 = pEffCallMap;
		if( pCallMap3 && pCallMap3->bHasNamed ){
			/* (named arguments sit on the stack in written order, not php's
			 * parameter order: the named path below publishes its own) */
			pVm->pBindFrame = 0;
			pVm->pBindArgs = 0;
		}
		/* Caller file's strict_types mode — governs parameter coercion
		 * (but NOT return coercion, which uses the callee's file). */
		/* A compiled call in a strict file always carries a map with bStrict set
		 * (GenStateAttachStrictFlag); with no map at all the call is either a
		 * compiled WEAK one — where bCurStrict is 0 for the same unit — or an
		 * ENGINE-dispatched one, whose synthetic OP_CALL has no map to carry the
		 * caller's mode. php scopes parameter coercion by the CALLING file either
		 * way, and bCurStrict is that file's mode.
		 *
		 * Unless an INTERNAL function is what reached for this callback (bCallbackWeak):
		 * php has no calling file at that boundary and binds weakly, so
		 * `array_map('takesInt', ["5"])` from a strict file RUNS there — PHL raised a
		 * TypeError on valid php, because the ambient bCurStrict was still the strict
		 * caller's. call_user_func / call_user_func_array are php's two forwards and
		 * carry the caller's mode on a map instead. */
		int bCallIsStrict = pCallMap3 ? (pCallMap3->bStrict ? 1 : 0)
		                   : (bCallbackWeak ? 0 : (pVm->bCurStrict ? 1 : 0));
		if( pCallMap3 && pCallMap3->bHasNamed ){
			/* ============================================================
			 * Named-argument matching path (PHP 8.0)
			 *
			 * Resolve each actual argument to its formal parameter by name
			 * or position, then install them in the frame.
			 * ============================================================ */
			sxu32 nFormal = SySetUsed(&pVmFunc->aArgs);
			sxu32 nActual = (sxu32)(pTos - pArg);
			sxi32 iVariadicIdx = -1;
			sxu32 nNonVariadic;
			sxi32 *aSlot;
			sxu8  *aUsed;
			ph7_value **apBindVec; /* the actuals in php's frame order, for a trace */
			SyString *aBindVecName;
			ph7_value sUnpassed;   /* (what such a trace lists for a hole not passed) */
			sxu32 nVecOff;
			sxu32 i;
			/* Find variadic parameter index */
			for( i = 0; i < nFormal; i++ ){
				if( aFormalArg[i].iFlags & VM_FUNC_ARG_VARIADIC ){
					iVariadicIdx = (sxi32)i;
					break;
				}
			}
			nNonVariadic = iVariadicIdx >= 0 ? (sxu32)iVariadicIdx : nFormal;
			/* Allocate mapping arrays */
			nVecOff = (sxu32)(nActual * sizeof(sxi32) + nNonVariadic * sizeof(sxu8));
			nVecOff = (nVecOff + 15) & ~(sxu32)15;
			aSlot = (sxi32 *)SyMemBackendAlloc(&pVm->sAllocator,nVecOff
				+ (nActual + nNonVariadic) * (sizeof(ph7_value *) + sizeof(SyString)));
			if( aSlot == 0 ){
				VmErrorFormat(&(*pVm),PH7_CTX_ERR,"Out of memory during named argument resolution");
				goto Abort;
			}
			aUsed = (sxu8 *)&aSlot[nActual];
			apBindVec = (ph7_value **)&((char *)aSlot)[nVecOff];
			aBindVecName = (SyString *)&apBindVec[nActual + nNonVariadic];
			PH7_MemObjInit(&(*pVm),&sUnpassed);
			/* Resolve named arguments to formal parameters. php raises every error
			 * this can throw at the CALL SITE, before the callee is entered, so its
			 * trace has no frame for the function being called; the frame is already
			 * entered here, so the resolve runs from the caller's. */
			{
			VmFrame *pEntered = pVm->pFrame;
			pVm->pFrame = pEntered->pParent;
			rc = VmResolveNamedArgs(&(*pVm),pCallMap3,aFormalArg,
				nNonVariadic,iVariadicIdx,nActual,aSlot,aUsed);
			pVm->pFrame = pEntered;
			}
			if( rc == PH7_ABORT ){
				SyMemBackendFree(&pVm->sAllocator, aSlot);
				goto Abort;
			}
			if( rc == PH7_EXCEPTION ){
				/* php's catchable \Error for a bad named argument. The callee
				 * frame is already entered but its body must not run: unwind
				 * exactly like the named-hole ArgumentCountError path below
				 * (release the not-yet-installed actuals — Pass 2's release
				 * loop has not run — pop the callee slot, mark that there is no
				 * callee operand stack, and let VmCallFinish route the throw). */
				sxu32 iRel;
				SyMemBackendFree(&pVm->sAllocator, aSlot);
				for( iRel = 0; iRel < nActual; iRel++ ){
					PH7_MemObjRelease(&pArg[iRel]);
				}
				PH7_MemObjRelease(pTos);
				pTos = &pTos[-nCallArgs];
				pFrameStack = 0;
				goto SkipFuncBody;
			}
			/* Pass 2: install arguments into the frame by formal parameter order */
			{
			/* php's required watermark for the hole check below, plus the
			 * highest formal slot an actual resolved to: php words a hole
			 * BELOW a filled slot `Argument #N ($x) not passed`, but a hole
			 * with nothing filled above it gets the positional count message
			 * (zend's RECV arg_num > EX(num_args) distinction). */
			sxu32 nReqNamed;
			sxu32 nNVNamed;
			sxu32 nMaxFilled = 0;
			nReqNamed = VmFuncRequiredArgCount(pVmFunc,&nNVNamed);
			for( i = 0; i < nActual; i++ ){
				if( aSlot[i] >= 0 && (sxu32)(aSlot[i] + 1) > nMaxFilled ){
					nMaxFilled = (sxu32)(aSlot[i] + 1);
				}
			}
			/* php's call arity runs up to the highest formal a name binds, and
			 * a hole below it -- filled by its default -- is an argument there:
			 * `f(b: 3)` on f($a = 1, $b = 2) is func_num_args() 2 and
			 * func_get_args() [1, 3]. The stamp counted operands only. */
			for( n = 0; n < nMaxFilled; n++ ){
				if( !aUsed[n] ){
					pFrame->nActualArgs++;
				}
			}
			if( pVmFunc->iFlags & VM_FUNC_INTERNAL ){
				/* An INTERNAL callee's variadic does not collect a name it has no
				 * parameter for -- not even its own variadic's name -- unless it is
				 * one of php's forwards: its parameter parsing refuses the extra, at
				 * the moment PH7_VmBuiltinExtraNamedRule records (the host-function
				 * door's rule). Every builtin-chunk variadic is refused after its
				 * arity screen and before its type screens, so a REFUSE row would
				 * need the refusal moved past the loop below. */
				int bExtraNamed = 0;
				int iRule;
				for( i = 0; i < nActual && i < pCallMap3->nTotal; i++ ){
					if( aSlot[i] == -1 && pCallMap3->aNames[i].nByte > 0 ){
						bExtraNamed = 1;
						break;
					}
				}
				iRule = bExtraNamed ? PH7_VmBuiltinExtraNamedRule(&pVmFunc->sName) : VM_XNAMED_TAKE;
				if( iRule != VM_XNAMED_TAKE ){
					int bArityMet = 1;
					for( n = 0; n < nReqNamed && n < nNonVariadic; n++ ){
						if( !aUsed[n] ){
							bArityMet = 0;
							break;
						}
					}
					if( bArityMet || iRule == VM_XNAMED_BEFORE_ARITY ){
						rc = VmThrowBuiltinExtraNamed(&(*pVm),pSelfHint,&pVmFunc->sName);
						SyMemBackendFree(&pVm->sAllocator, aSlot);
						for( i = 0; i < nActual; i++ ){
							PH7_MemObjRelease(&pArg[i]);
						}
						if( rc == PH7_ABORT ){
							goto Abort;
						}
						PH7_MemObjRelease(pTos);
						pTos = &pTos[-nCallArgs];
						pFrameStack = 0;
						rc = PH7_EXCEPTION;
						goto SkipFuncBody;
					}
				}
			}
			for( i = 0; i < nActual && i < pCallMap3->nTotal; i++ ){
				/* php SENDS each argument before it fills a hole: a non-variable given
				 * BY NAME to a by-reference parameter is refused at its send, ahead of
				 * an earlier parameter's `not passed` */
				sxi32 iFormal = aSlot[i];
				if( iFormal >= 0 && (sxu32)iFormal < nNonVariadic && pCallMap3->aNames[i].nByte > 0
				 && (aFormalArg[iFormal].iFlags & VM_FUNC_ARG_BY_REF)
				 && PH7_VmArgRefusedByRef(pCallMap3,i,&pArg[i]) ){
					SyBlob sMsgR;
					sxu32 k;
					SyBlobInit(&sMsgR,&pVm->sAllocator);
					SyBlobFormat(&sMsgR,"%z(): Argument #%d ($%z) could not be passed by reference",
						&pVmFunc->sName,iFormal + 1,&aFormalArg[iFormal].sName);
					rc = PH7_VmThrowCallSiteError(&(*pVm),pVmFunc,&sMsgR);
					SyMemBackendFree(&pVm->sAllocator, aSlot);
					for( k = 0; k < nActual; k++ ){
						PH7_MemObjRelease(&pArg[k]);
					}
					if( rc == PH7_ABORT ){
						goto Abort;
					}
					PH7_MemObjRelease(pTos);
					pTos = &pTos[-nCallArgs];
					pFrameStack = 0;
					rc = PH7_EXCEPTION;
					goto SkipFuncBody;
				}
			}
			{
				/* php fills every hole below the highest formal a name binds before
				 * it checks any argument (zend_handle_undef_args): a default is
				 * evaluated there -- `new` and all -- and a hole with none is refused
				 * `not passed` ahead of an earlier argument's TypeError. The loop
				 * below installs the defaults evaluated here (aUsed 2) in order.
				 * The frame php then holds -- formals in order up to the highest
				 * bound, then the variadic's positional and named extras -- is what
				 * a trace taken while they bind lists (VmBindingFrameArgs). */
				sxu32 nVec = 0;
				for( n = 0; n < nMaxFilled && n < nNonVariadic; n++ ){
					apBindVec[nVec] = &sUnpassed;
					for( i = 0; i < nActual; i++ ){
						if( aSlot[i] == (sxi32)n ){
							apBindVec[nVec] = &pArg[i];
							break;
						}
					}
					SyStringInitFromBuf(&aBindVecName[nVec],0,0);
					nVec++;
				}
				for( i = 0; i < nActual; i++ ){
					if( aSlot[i] < 0 && (i >= pCallMap3->nTotal || pCallMap3->aNames[i].nByte == 0) ){
						apBindVec[nVec] = &pArg[i];
						SyStringInitFromBuf(&aBindVecName[nVec],0,0);
						nVec++;
					}
				}
				for( i = 0; i < nActual && i < pCallMap3->nTotal; i++ ){
					if( aSlot[i] < 0 && pCallMap3->aNames[i].nByte > 0 ){
						apBindVec[nVec] = &pArg[i];
						aBindVecName[nVec] = pCallMap3->aNames[i];
						nVec++;
					}
				}
				pVm->pBindArgs = 0;
				pVm->apBindArgv = apBindVec;
				pVm->aBindName = aBindVecName;
				pVm->pBindVariadic = 0;
				pVm->nBindArgs = nVec;
				pVm->nBindAt = 0;
				pVm->pBindFrame = (void *)pFrame;
				for( n = 0; n < nMaxFilled && n < nNonVariadic; n++ ){
					if( aUsed[n] ){
						continue;
					}
					if( n < nReqNamed ){
						rc = VmThrowArgNotPassed(&(*pVm),pSelfHint,&pVmFunc->sName,pVmFunc,n+1,&aFormalArg[n].sName);
						SyMemBackendFree(&pVm->sAllocator, aSlot);
						for( i = 0; i < nActual; i++ ){
							PH7_MemObjRelease(&pArg[i]);
						}
						if( rc == PH7_ABORT ){
							goto Abort;
						}
						PH7_MemObjRelease(pTos);
						pTos = &pTos[-nCallArgs];
						pFrameStack = 0;
						rc = PH7_EXCEPTION;
						goto SkipFuncBody;
					}
					if( SySetUsed(&aFormalArg[n].aByteCode) > 0 ){
						pObj = VmExtractMemObj(&(*pVm),&aFormalArg[n].sName,FALSE,TRUE);
						if( pObj ){
							VmDefaultScope sDefScope;
							VmDefaultScopeEnter(&(*pVm),pFrame,pVmFunc,pSelf,&sDefScope);
							rc = VmLocalExec(&(*pVm),&aFormalArg[n].aByteCode,pObj,FALSE);
							VmDefaultScopeLeave(&(*pVm),&sDefScope);
							if( rc == PH7_ABORT ) goto Abort;
							if( rc == PH7_EXCEPTION ){
								/* The default's own evaluation threw (a `new` whose
								 * constructor or __toString did): php never enters
								 * the body. */
								SyMemBackendFree(&pVm->sAllocator, aSlot);
								for( i = 0; i < nActual; i++ ){
									PH7_MemObjRelease(&pArg[i]);
								}
								PH7_MemObjRelease(pTos);
								pTos = &pTos[-nCallArgs];
								pFrameStack = 0;
								goto SkipFuncBody;
							}
							apBindVec[n] = pObj;
							aUsed[n] = 2;
						}
					}
				}
			}
			for( n = 0; n < nNonVariadic; n++ ){
				/* Find the stack arg mapped to formal n */
				sxi32 iSrc = -1;
				for( i = 0; i < nActual; i++ ){
					if( aSlot[i] == (sxi32)n ){
						iSrc = (sxi32)i;
						break;
					}
				}
				if( iSrc >= 0 ){
					/* Argument was provided — install with type checking */
					ph7_value *pVal = &pArg[iSrc];
					/* An explicit null is NOT redirected to the default: PHP applies a
					 * default only for an OMITTED argument. An explicit null falls through
					 * to the type check below (TypeError for a non-nullable typed param,
					 * kept as null for a typeless one). An implicitly-nullable `Type $x =
					 * null` param carries VM_FUNC_ARG_NULLABLE, so the check accepts null. */
					/* Type checking (union / class / pseudo / scalar, with weak-mode
					 * coercion and whole-real materialization in place): the shared
					 * per-argument helper — one implementation for both OP_CALL
					 * paths and the generator/fiber binder (a recorded fold). */
					iArgPreFlags = pVal->iFlags; /* did the check COERCE it? (by-ref write-back) */
					rc = VmEnforceArgType(&(*pVm),pVmFunc,&aFormalArg[n],n+1,pVal,bCallIsStrict,pSelfHint);
					if( rc != SXRET_OK ){
						if( rc == PH7_ABORT ) goto Abort;
						SyMemBackendFree(&pVm->sAllocator, aSlot);
						PH7_MemObjRelease(pTos);
						pTos = &pTos[-nCallArgs];
						pFrameStack = 0;
						rc = PH7_EXCEPTION;
						goto SkipFuncBody;
					}
					/* Install: by reference or by value */
					if( aFormalArg[n].iFlags & VM_FUNC_ARG_BY_REF ){
						if( pVal->nIdx == pVm->nGlobalIdx && pVal->nIdx != SXU32_HIGH ){
							/* php 8.1: $GLOBALS cannot be passed by reference */
							SyBlob sMsg;
							SyBlobInit(&sMsg,&pVm->sAllocator);
							SyBlobFormat(&sMsg,"%z(): Argument #%d ($%z) could not be passed by reference",
								&pVmFunc->sName,n+1,&aFormalArg[n].sName);
							rc = PH7_VmThrowCallSiteError(&(*pVm),pVmFunc,&sMsg);
							if( rc == PH7_ABORT ){
								goto Abort;
							}
							SyMemBackendFree(&pVm->sAllocator, aSlot);
							PH7_MemObjRelease(pTos);
							pTos = &pTos[-nCallArgs];
							pFrameStack = 0;
							rc = PH7_EXCEPTION;
							goto SkipFuncBody;
						}
						{
							/* `f([1][0])`: an element of a temporary, fetched for writing */
							sxi32 rcTd = PH7_VmTempDimByRef(&(*pVm),pVmFunc,pCallMap3,(sxu32)iSrc);
							if( rcTd == PH7_ABORT ){
								goto Abort;
							}
							if( rcTd ){
								SyMemBackendFree(&pVm->sAllocator, aSlot);
								PH7_MemObjRelease(pTos);
								pTos = &pTos[-nCallArgs];
								pFrameStack = 0;
								rc = PH7_EXCEPTION;
								goto SkipFuncBody;
							}
						}
						if( PH7_VmArgRefusedByRef(pCallMap3,(sxu32)iSrc,pVal) ){
							/* php refuses a by-ref argument whose EXPRESSION is not a variable, at
							 * the call and before the callee runs. Deciding it from the VALUE that
							 * arrived was wrong both ways: an operator result carries its LEFT
							 * operand's slot, so `f($i + 1)` aliased and overwrote `$i`; and a
							 * literal and a CALL result look alike there, where php accepts the
							 * call. VmArgRefusedByRef reads the call site's compile-time shape mask
							 * and falls back to the old runtime test only when there is none. */
							sxi32 rcRef;
							rcRef = VmThrowByRefRefusal(&(*pVm),
								(pVmFunc->iFlags & VM_FUNC_CLASS_METHOD) ? pSelfHint : 0,
								&pVmFunc->sName,pVmFunc,(sxu32)(n+1),&aFormalArg[n].sName);
							if( rcRef == PH7_ABORT ){
								goto Abort;
							}
							/* Same teardown as the type-check refusal above: free the slot map,
							 * release the result slot and pop the actuals, then let SkipFuncBody
							 * route the throw. */
							SyMemBackendFree(&pVm->sAllocator, aSlot);
							PH7_MemObjRelease(pTos);
							pTos = &pTos[-nCallArgs];
							pFrameStack = 0;
							rc = PH7_EXCEPTION;
							goto SkipFuncBody;
						}
						PH7_VmArgTempCallNotice(&(*pVm),pCallMap3,(sxu32)iSrc,pVal);
						if( pVal->nIdx == SXU32_HIGH ){
							pObj = VmExtractMemObj(&(*pVm),&aFormalArg[n].sName,FALSE,TRUE);
						}else{
							SyHashEntry *pRefEntry;
							/* The declared type's conversion is what the reference holds. */
							PH7_VmByRefArgWriteBack(&(*pVm),pVal,iArgPreFlags);
							pRefEntry = SyHashGet(&pFrame->hVar,
								SyStringData(&aFormalArg[n].sName),SyStringLength(&aFormalArg[n].sName));
							if( pRefEntry == 0 ){
								SyHashInsert(&pFrame->hVar,SyStringData(&aFormalArg[n].sName),
									SyStringLength(&aFormalArg[n].sName),SX_INT_TO_PTR(pVal->nIdx));
								sArg.nIdx = pVal->nIdx;
								sArg.pUserData = 0;
								SySetPut(&pFrame->sArg,(const void *)&sArg);
							}
							pObj = 0;
						}
					}else{
						pObj = VmExtractMemObj(&(*pVm),&aFormalArg[n].sName,FALSE,TRUE);
					}
					if( pObj ){
						PH7_MemObjStore(pVal,pObj);
						sArg.nIdx = pObj->nIdx;
						sArg.pUserData = 0;
						SySetPut(&pFrame->sArg,(const void *)&sArg);
					}
				}else{
					/* Argument was NOT provided — use default or leave unset */
					if( aFormalArg[n].iFlags & VM_FUNC_ARG_VARIADIC ){
						/* Should not reach here; variadic handled separately below */
					}else if( n < nReqNamed ){
						/* php's implicit-required rule applies to named calls
						 * too: a hole below the required watermark throws even
						 * when the formal carries a default — f($a,$b=2,$c)
						 * called as f(a:1,c:3) is `Argument #2 ($b) not
						 * passed` (a hole with NO default is always below the
						 * watermark, so this subsumes the no-default case).
						 * A hole with nothing filled ABOVE it uses php's
						 * positional count wording instead. The passed stack
						 * args were not released yet on this path (that loop
						 * runs after Pass 2) — release them before the exit. */
						if( n + 1 > nMaxFilled ){
							rc = (pVmFunc->iFlags & VM_FUNC_INTERNAL)
								? VmThrowBuiltinTooFewArgs(&(*pVm),pSelfHint,&pVmFunc->sName,
									nMaxFilled,nReqNamed,SySetUsed(&pVmFunc->aArgs))
								: VmThrowTooFewArgs(&(*pVm),pSelfHint,&pVmFunc->sName,pVmFunc,
									nMaxFilled,nReqNamed,nNVNamed,(pFrame->iFlags & VM_FRAME_NATIVE_CALLER) == 0);
						}else{
							rc = VmThrowArgNotPassed(&(*pVm),pSelfHint,&pVmFunc->sName,pVmFunc,n+1,&aFormalArg[n].sName);
						}
						SyMemBackendFree(&pVm->sAllocator, aSlot);
						for( i = 0; i < nActual; i++ ){
							PH7_MemObjRelease(&pArg[i]);
						}
						if( rc == PH7_ABORT ){
							goto Abort;
						}
						PH7_MemObjRelease(pTos);
						pTos = &pTos[-nCallArgs];
						pFrameStack = 0;
						rc = PH7_EXCEPTION;
						goto SkipFuncBody;
					}else if( SySetUsed(&aFormalArg[n].aByteCode) > 0 ){
						pObj = VmExtractMemObj(&(*pVm),&aFormalArg[n].sName,FALSE,TRUE);
						if( pObj ){
							if( n >= nMaxFilled || aUsed[n] != 2 ){
								VmDefaultScope sDefScope;
								VmDefaultScopeEnter(&(*pVm),pFrame,pVmFunc,pSelf,&sDefScope);
								rc = VmLocalExec(&(*pVm),&aFormalArg[n].aByteCode,pObj,FALSE);
								VmDefaultScopeLeave(&(*pVm),&sDefScope);
								if( rc == PH7_ABORT ) goto Abort;
								if( rc == PH7_EXCEPTION ){
									/* (the default threw: no body, as above) */
									SyMemBackendFree(&pVm->sAllocator, aSlot);
									for( i = 0; i < nActual; i++ ){
										PH7_MemObjRelease(&pArg[i]);
									}
									PH7_MemObjRelease(pTos);
									pTos = &pTos[-nCallArgs];
									pFrameStack = 0;
									goto SkipFuncBody;
								}
							}
							sArg.nIdx = pObj->nIdx;
							sArg.pUserData = 0;
							SySetPut(&pFrame->sArg,(const void *)&sArg);
							/* The default is held to the type like a passed argument (see
							 * the positional-path note below). */
							rc = VmEnforceArgType(&(*pVm),pVmFunc,&aFormalArg[n],n+1,pObj,bCallIsStrict,pSelfHint);
							if( rc != SXRET_OK ){
								if( rc == PH7_ABORT ) goto Abort;
								SyMemBackendFree(&pVm->sAllocator, aSlot);
								for( i = 0; i < nActual; i++ ){
									PH7_MemObjRelease(&pArg[i]);
								}
								PH7_MemObjRelease(pTos);
								pTos = &pTos[-nCallArgs];
								pFrameStack = 0;
								rc = PH7_EXCEPTION;
								goto SkipFuncBody;
							}
						}
					}
				}
			}
			} /* end nReqNamed scope */
			/* Handle variadic parameter */
			if( iVariadicIdx >= 0 ){
				pObj = VmExtractMemObj(&(*pVm),&aFormalArg[iVariadicIdx].sName,FALSE,TRUE);
				if( pObj ){
					/* Capture the slot index now: PH7_HashmapInsert below can
					 * PH7_ReserveMemObj, which used to reallocate pVm->aMemObj and
					 * dangle pObj. Redundant since P1 -- the pool's segments are
					 * fixed, so a slot's address never moves. Left for the harvest
					 * sweep. */
					sxu32 nVariadicSlot;
					PH7_MemObjToHashmap(pObj);
					nVariadicSlot = pObj->nIdx;
					{
						ph7_hashmap *pVarMap = (ph7_hashmap *)pObj->x.pOther;
						/* php numbers a failing NAMED variadic element as
						 * max(total positional args, declared non-variadic
						 * formals) + 1 — zend's RECV slots always count —
						 * whichever named element fails; a POSITIONAL element
						 * uses its own 1-based call position. */
						sxu32 nPositional = 0;
						for( i = 0; i < nActual; i++ ){
							if( !(i < pCallMap3->nTotal && pCallMap3->aNames[i].nByte > 0) ){
								nPositional++;
							}
						}
						/* php's variadic holds every positional element before any named
						 * one -- a later unpack's positional follows an earlier unpack's
						 * name -- so the names are a second pass. A positional element is
						 * numbered where it BOUND: after the highest formal a name filled. */
						sxu32 iPass, nArgPos = 0, nNamedHigh = 0, nElem;
						for( iPass = 0; iPass < 2; iPass++ )
						for( i = 0; i < nActual; i++ ){
							int bNamed = (i < pCallMap3->nTotal && pCallMap3->aNames[i].nByte > 0);
							if( iPass == 0 ){
								if( bNamed ){
									if( aSlot[i] >= 0 && (sxu32)aSlot[i] + 1 > nNamedHigh ){
										nNamedHigh = (sxu32)aSlot[i] + 1;
									}
									continue;
								}
								if( nArgPos < nNamedHigh ){
									nArgPos = nNamedHigh;
								}
								nArgPos++;
							}else if( !bNamed ){
								continue;
							}
							nElem = bNamed ? SXMAX(nPositional,nNonVariadic) + 1 : nArgPos;
							if( aSlot[i] == -1 ){
								int bRefElem = 0; /* alias this entry to the caller's slot? */
								/* Same per-element type check + weak coercion as the
								 * positional-only path (shared helper; no `($name)`). */
								rc = VmVariadicElementTypeCheck(&(*pVm),pSelfHint,pVmFunc,
									&aFormalArg[iVariadicIdx],&pArg[i],
									nElem,bCallIsStrict);
								if( rc != SXRET_OK ){
									if( rc == PH7_ABORT ){
										goto Abort;
									}
									SyMemBackendFree(&pVm->sAllocator, aSlot);
									PH7_MemObjRelease(pTos);
									pTos = &pTos[-nCallArgs];
									pFrameStack = 0;
									rc = PH7_EXCEPTION;
									goto SkipFuncBody;
								}
								if( aFormalArg[iVariadicIdx].iFlags & VM_FUNC_ARG_BY_REF ){
									/* php screens a by-ref VARIADIC tail per collected element, in its
									 * no-name wording: a variadic has no per-element parameter name, so
									 * php says `Argument #N could not be passed by reference` and stops
									 * there. Nothing screened this arm at all — the branch that collects
									 * a variadic runs before the by-ref binder ever sees a formal. */
									sxi32 rcTd = PH7_VmTempDimByRef(&(*pVm),pVmFunc,pCallMap3,i);
									if( rcTd == PH7_ABORT ){
										goto Abort;
									}
									if( rcTd ){
										SyMemBackendFree(&pVm->sAllocator, aSlot);
										PH7_MemObjRelease(pTos);
										pTos = &pTos[-nCallArgs];
										pFrameStack = 0;
										rc = PH7_EXCEPTION;
										goto SkipFuncBody;
									}
									if( PH7_VmArgRefusedByRef(pCallMap3,i,&pArg[i]) ){
										SyBlob sMsgV;
										sxi32 rcV;
										SyBlobInit(&sMsgV,&pVm->sAllocator);
										SyBlobFormat(&sMsgV,"%z(): Argument #%u could not be passed by reference",
											&pVmFunc->sName,(unsigned)nElem);
										rcV = PH7_VmThrowCallSiteError(&(*pVm),pVmFunc,&sMsgV);
										if( rcV == PH7_ABORT ){
											goto Abort;
										}
										SyMemBackendFree(&pVm->sAllocator, aSlot);
										PH7_MemObjRelease(pTos);
										pTos = &pTos[-nCallArgs];
										pFrameStack = 0;
										rc = PH7_EXCEPTION;
										goto SkipFuncBody;
									}
									PH7_VmArgTempCallNotice(&(*pVm),pCallMap3,i,&pArg[i]);
								}
								/* A by-ref variadic tail ALIASES its actuals, named entries
								 * included (the positional twin below this branch says why). */
								bRefElem = (aFormalArg[iVariadicIdx].iFlags & VM_FUNC_ARG_BY_REF)
									&& pArg[i].nIdx != SXU32_HIGH;
								if( bNamed ){
									/* Named variadic entry: insert with string key */
									ph7_value sKey;
									PH7_MemObjInit(pVm, &sKey);
									PH7_MemObjStringAppend(&sKey,
										pCallMap3->aNames[i].zString,
										(sxu32)pCallMap3->aNames[i].nByte);
									if( bRefElem ){
										PH7_HashmapInsertByRef(pVarMap, &sKey, pArg[i].nIdx);
									}else{
										PH7_HashmapInsert(pVarMap, &sKey, &pArg[i]);
									}
									PH7_MemObjRelease(&sKey);
								}else if( bRefElem ){
									/* Positional variadic entry, aliased */
									PH7_HashmapInsertByRef(pVarMap, 0, pArg[i].nIdx);
								}else{
									/* Positional variadic entry */
									PH7_HashmapInsert(pVarMap, 0, &pArg[i]);
								}
							}
						}
					}
					sArg.nIdx = nVariadicSlot; /* the saved index (see above; redundant since P1) */
					sArg.pUserData = 0;
					SySetPut(&pFrame->sArg,(const void *)&sArg);
				}
			}else{
				/* No variadic — preserve unresolved positional overflow
				 * (aSlot[i] == -2) as anonymous frame args so
				 * func_get_args() / func_num_args() still see them, matching
				 * the positional-only path's behavior. */
				sxu32 nAnon = nNonVariadic;
				for( i = 0; i < nActual; i++ ){
					if( aSlot[i] == -2 ){
						char zAnonBuf[32];
						SyString sAnonName;
						sAnonName.nByte = SyBufferFormat(zAnonBuf,sizeof(zAnonBuf),
							"[%u]apArg",nAnon);
						sAnonName.zString = zAnonBuf;
						pObj = VmExtractMemObj(&(*pVm),&sAnonName,TRUE,TRUE);
						if( pObj ){
							PH7_MemObjStore(&pArg[i],pObj);
							sArg.nIdx = pObj->nIdx;
							sArg.pUserData = 0;
							SySetPut(&pFrame->sArg,(const void *)&sArg);
						}
						nAnon++;
					}
				}
			}
			/* Release all stack arguments */
			pVm->pBindFrame = 0;
			pVm->apBindArgv = 0;
			pVm->aBindName = 0;
			for( i = 0; i < nActual; i++ ){
				PH7_MemObjRelease(&pArg[i]);
			}
			SyMemBackendFree(&pVm->sAllocator, aSlot);
			/* Set n to nFormal so the defaults loop below is skipped */
			n = nFormal;
		}else{
		/* ============================================================
		 * Positional-only matching path (original)
		 * ============================================================ */
		/* Base of the actual argument stack, for php's per-ELEMENT argument
		 * number in a variadic type-error (php numbers a variadic-collected
		 * element by its overall 1-based call position, not the formal index). */
		ph7_value *pArgBase = pArg;
		n = 0;
		while( pArg < pTos ){
			if( n < SySetUsed(&pVmFunc->aArgs) && (aFormalArg[n].iFlags & VM_FUNC_ARG_VARIADIC) ){
				/* Variadic parameter: collect all remaining args into an array */
				pObj = VmExtractMemObj(&(*pVm),&aFormalArg[n].sName,FALSE,TRUE);
				if( pObj ){
					/* Capture the slot index now: PH7_HashmapInsert below can PH7_ReserveMemObj,
					 * which used to reallocate pVm->aMemObj and dangle pObj (a real UAF, masked by
					 * the pool allocator). Redundant since P1 -- the pool's segments are fixed, so
					 * a slot's address never moves. Left for the harvest sweep. */
					sxu32 nVariadicIdx;
					/* Initialize as empty array */
					PH7_MemObjToHashmap(pObj);
					nVariadicIdx = pObj->nIdx;
					{
						ph7_hashmap *pMap = (ph7_hashmap *)pObj->x.pOther;
						/* (a trace taken while the tail is collected lists what it holds) */
						pVm->pBindVariadic = pMap;
						while( pArg < pTos ){
							pVm->nBindAt = (sxu32)(pArg - pArgBase);
							/* Per-element type check + weak coercion (shared helper,
							 * also used by the named-argument path). The argument
							 * number is the element's overall 1-based call position
							 * ((pArg - pArgBase) + 1) and, like php, the `($name)`
							 * clause is omitted. */
							rc = VmVariadicElementTypeCheck(&(*pVm),pSelfHint,pVmFunc,
								&aFormalArg[n],pArg,(sxu32)(pArg - pArgBase) + 1,bCallIsStrict);
							if( rc != SXRET_OK ){
								if( rc == PH7_ABORT ){
									goto Abort;
								}
								/* Skip function body, route through normal cleanup */
								PH7_MemObjRelease(pTos);
								pTos = &pTos[-nCallArgs];
								pFrameStack = 0;
								rc = PH7_EXCEPTION;
								goto SkipFuncBody;
							}
							if( aFormalArg[n].iFlags & VM_FUNC_ARG_BY_REF ){
								/* The positional twin of the named path's variadic screen above:
								 * php refuses a non-variable collected into a by-ref variadic tail,
								 * in its no-name wording. */
								sxu32 nPosV = (sxu32)(pArg - pArgBase);
								sxi32 rcTd = PH7_VmTempDimByRef(&(*pVm),pVmFunc,pCallMap3,nPosV);
								if( rcTd == PH7_ABORT ){
									goto Abort;
								}
								if( rcTd ){
									PH7_MemObjRelease(pTos);
									pTos = &pTos[-nCallArgs];
									pFrameStack = 0;
									rc = PH7_EXCEPTION;
									goto SkipFuncBody;
								}
								if( PH7_VmArgRefusedByRef(pCallMap3,nPosV,pArg) ){
									SyBlob sMsgV;
									sxi32 rcV;
									SyBlobInit(&sMsgV,&pVm->sAllocator);
									SyBlobFormat(&sMsgV,"%z(): Argument #%u could not be passed by reference",
										&pVmFunc->sName,(unsigned)(nPosV + 1));
									rcV = PH7_VmThrowCallSiteError(&(*pVm),pVmFunc,&sMsgV);
									if( rcV == PH7_ABORT ){
										goto Abort;
									}
									PH7_MemObjRelease(pTos);
									pTos = &pTos[-nCallArgs];
									pFrameStack = 0;
									rc = PH7_EXCEPTION;
									goto SkipFuncBody;
								}
								PH7_VmArgTempCallNotice(&(*pVm),pCallMap3,nPosV,pArg);
								if( pArg->nIdx != SXU32_HIGH ){
									/* php ALIASES each collected element to the caller's slot:
									 * `function f(&...$xs){ $xs[0] = 'A'; }` writes back, and
									 * var_dump($xs) inside the callee shows `&int(1)`. Copying
									 * them left every actual untouched. The node counts as a
									 * holder of the caller's slot, so the frame teardown that
									 * destroys the variadic array gives the hold back. */
									PH7_HashmapInsertByRef(pMap, 0, pArg->nIdx);
									PH7_MemObjRelease(pArg);
									pArg++;
									continue;
								}
							}
							PH7_HashmapInsert(pMap, 0, pArg);
							/* The array took its own copy: the stack slot goes, as an
							 * ordinary argument's does. Kept, every element after the
							 * first (whose slot the return value overwrites) was never
							 * released -- its destructor never ran. */
							PH7_MemObjRelease(pArg);
							pArg++;
						}
						pVm->pBindVariadic = 0;
					}
					sArg.nIdx = nVariadicIdx; /* the saved index (see above; redundant since P1) */
					sArg.pUserData = 0;
					SySetPut(&pFrame->sArg,(const void *)&sArg);
				}
				break; /* All remaining args consumed */
			}
			if( n < SySetUsed(&pVmFunc->aArgs) ){
				/* An explicit null is NOT redirected to the default (PHP applies a
				 * default only for an omitted arg); it falls through to the type check
				 * below — TypeError for a non-nullable typed param, kept as null for a
				 * typeless one. A `Type $x = null` param is flagged VM_FUNC_ARG_NULLABLE
				 * at compile time so its check accepts null. */
				/* Type checking (union / class / pseudo / scalar, with weak-mode
				 * coercion and whole-real materialization in place — nullable
				 * types (?type) let null through): the shared per-argument
				 * helper, one implementation for both OP_CALL paths and the
				 * generator/fiber binder (a recorded fold). */
				iArgPreFlags = pArg->iFlags; /* did the check COERCE it? (by-ref write-back) */
				rc = VmEnforceArgType(&(*pVm),pVmFunc,&aFormalArg[n],n+1,pArg,bCallIsStrict,pSelfHint);
				if( rc != SXRET_OK ){
					if( rc == PH7_ABORT ){
						goto Abort;
					}
					/* Skip function body, route through normal cleanup */
					PH7_MemObjRelease(pTos);
					pTos = &pTos[-nCallArgs];
					pFrameStack = 0;
					rc = PH7_EXCEPTION;
					goto SkipFuncBody;
				}
				if( aFormalArg[n].iFlags & VM_FUNC_ARG_BY_REF ){
					/* Pass by reference */
					if( pArg->nIdx == pVm->nGlobalIdx && pArg->nIdx != SXU32_HIGH ){
						/* php 8.1: $GLOBALS cannot be passed by reference —
						 * a catchable Error with php's exact wording. */
						SyBlob sMsg;
						SyBlobInit(&sMsg,&pVm->sAllocator);
						SyBlobFormat(&sMsg,"%z(): Argument #%d ($%z) could not be passed by reference",
							&pVmFunc->sName,n+1,&aFormalArg[n].sName);
						rc = PH7_VmThrowCallSiteError(&(*pVm),pVmFunc,&sMsg);
						if( rc == PH7_ABORT ){
							goto Abort;
						}
						PH7_MemObjRelease(pTos);
						pTos = &pTos[-nCallArgs];
						pFrameStack = 0;
						rc = PH7_EXCEPTION;
						goto SkipFuncBody;
					}
					{
						/* `f([1][0])`: an element of a temporary, fetched for writing */
						sxi32 rcTd = PH7_VmTempDimByRef(&(*pVm),pVmFunc,pCallMap3,(sxu32)n);
						if( rcTd == PH7_ABORT ){
							goto Abort;
						}
						if( rcTd ){
							PH7_MemObjRelease(pTos);
							pTos = &pTos[-nCallArgs];
							pFrameStack = 0;
							rc = PH7_EXCEPTION;
							goto SkipFuncBody;
						}
					}
					if( PH7_VmArgRefusedByRef(pCallMap3,(sxu32)n,pArg) ){
						/* php's refusal, decided from the argument's compile-time SHAPE (the
						 * companion of the named-argument binder above; see VmArgRefusedByRef). */
						sxi32 rcRef;
						rcRef = VmThrowByRefRefusal(&(*pVm),
							(pVmFunc->iFlags & VM_FUNC_CLASS_METHOD) ? pSelfHint : 0,
							&pVmFunc->sName,pVmFunc,(sxu32)(n+1),&aFormalArg[n].sName);
						if( rcRef == PH7_ABORT ){
							goto Abort;
						}
						/* Route the throw like every other binder refusal: release the result
						 * slot, pop the actuals and let SkipFuncBody finish the call. Returning
						 * from here walked out of the dispatch loop with the callee's frame and
						 * stack still live, so a CAUGHT refusal silently abandoned every
						 * statement after the catch. */
						PH7_MemObjRelease(pTos);
						pTos = &pTos[-nCallArgs];
						pFrameStack = 0;
						rc = PH7_EXCEPTION;
						goto SkipFuncBody;
					}
					PH7_VmArgTempCallNotice(&(*pVm),pCallMap3,(sxu32)n,pArg);
					if( pArg->nIdx == SXU32_HIGH ){
						/* Nothing to alias: pass by value. */
						pObj = VmExtractMemObj(&(*pVm),&aFormalArg[n].sName,FALSE,TRUE);
					}else{
						SyHashEntry *pRefEntry;
						/* The declared type's conversion is what the reference holds. */
						PH7_VmByRefArgWriteBack(&(*pVm),pArg,iArgPreFlags);
						/* Install the referenced variable in the private function frame -- a
						 * REGISTERED binding, as a by-reference foreach's is: the slot counts
						 * the parameter as a holder while it is bound, so an array COPY made
						 * meanwhile shares the element (php's reference) instead of quietly
						 * taking a value of its own the parameter no longer writes */
						pRefEntry = SyHashGet(&pFrame->hVar,SyStringData(&aFormalArg[n].sName),SyStringLength(&aFormalArg[n].sName));
						if( pRefEntry == 0 && PH7_VmSlotRegistered(&(*pVm),pArg->nIdx) ){
							PH7_VmBindVarSlot(&(*pVm),pFrame,SyStringData(&aFormalArg[n].sName),
								SyStringLength(&aFormalArg[n].sName),pArg->nIdx);
							sArg.nIdx = pArg->nIdx;
							sArg.pUserData = 0;
							SySetPut(&pFrame->sArg,(const void *)&sArg);
						}else if( pRefEntry == 0 ){
							/* (a slot nothing files: a plain alias, as before) */
							SyHashInsert(&pFrame->hVar,SyStringData(&aFormalArg[n].sName),
								SyStringLength(&aFormalArg[n].sName),SX_INT_TO_PTR(pArg->nIdx));
							sArg.nIdx = pArg->nIdx;
							sArg.pUserData = 0;
							SySetPut(&pFrame->sArg,(const void *)&sArg);
						}
						pObj = 0;
					}
				}else{
					/* Pass by value,make a copy of the given argument */
					pObj = VmExtractMemObj(&(*pVm),&aFormalArg[n].sName,FALSE,TRUE);
				}
			}else{
				char zName[32];
				SyString sArgName;
				/* Set a dummy name */
				sArgName.nByte = SyBufferFormat(zName,sizeof(zName),"[%u]apArg",n);
				sArgName.zString = zName;
				/* Annonymous argument */
				pObj = VmExtractMemObj(&(*pVm),&sArgName,TRUE,TRUE);
			}
			if( pObj ){
				PH7_MemObjStore(pArg,pObj);
				/* Insert argument index  */
				sArg.nIdx = pObj->nIdx;
				sArg.pUserData = 0;
				SySetPut(&pFrame->sArg,(const void *)&sArg);
			}
			PH7_MemObjRelease(pArg);
			pArg++;
			++n;
		}
		} /* end named vs positional branch */
		/* Set up closure environment */
		if( pVmFunc->iFlags & VM_FUNC_CLOSURE ){
			ph7_vm_func_closure_env *aEnv,*pEnv;
			ph7_value *pValue;
			sxu32 iEnv;
			aEnv = (ph7_vm_func_closure_env *)SySetBasePtr(&pVmFunc->aClosureEnv);
			for(iEnv = 0 ; iEnv < SySetUsed(&pVmFunc->aClosureEnv) ; ++iEnv ){
				pEnv = &aEnv[iEnv];
				if( (pEnv->iFlags & VM_FUNC_ARG_IGNORE) && (pEnv->sValue.iFlags & MEMOBJ_NULL) ){
					/* Do not install null value */
					continue;
				}
				if( SyStringLength(&pEnv->sName) == sizeof("this")-1
				 && SyMemcmp(SyStringData(&pEnv->sName),"this",sizeof("this")-1) == 0 ){
					/* Installed with the frame, above -- or, when the Closure instance
					 * carries an explicit bound $this (bindTo/bind/call), that one wins
					 * over the creation-time captured $this, php-exact. */
					continue;
				}
				if( (pEnv->iFlags & VM_FUNC_ARG_BY_REF) && pEnv->nIdx != SXU32_HIGH ){
					/* Captured by reference: link the name to the shared slot
					 * (no copy), mirroring the by-ref argument install above. */
					if( SyHashGet(&pFrame->hVar,SyStringData(&pEnv->sName),SyStringLength(&pEnv->sName)) == 0 ){
						SyHashInsert(&pFrame->hVar,SyStringData(&pEnv->sName),
							SyStringLength(&pEnv->sName),SX_INT_TO_PTR(pEnv->nIdx));
					}
					continue;
				}
				pValue = VmExtractMemObj(pVm,&pEnv->sName,FALSE,TRUE);
				if( pValue == 0 ){
					continue;
				}
				/* Invalidate any prior representation */
				PH7_MemObjRelease(pValue);
				/* Duplicate bound variable value */
				PH7_MemObjStore(&pEnv->sValue,pValue);
			}
		}
		/* Too-few-arguments check, placed AFTER the passed arguments were
		 * installed and type-checked: php's RECV order means a type error on
		 * a PASSED argument beats the count error (`f(int $x,$y)` called
		 * f("str") is a TypeError, not ArgumentCountError). The passed args
		 * were already released by the install loop, so the standard throw
		 * exit leaks nothing. The named path never fires this (its per-hole
		 * check ran in-loop; n == nNonVariadic >= nRequired here).
		 * Builtins written as embedded PHP in the prelude (VM_FUNC_INTERNAL,
		 * with or without VM_FUNC_CLASS_METHOD) are NOT exempt: their declared
		 * signatures were swept against the php 8.5 oracle, so the derived
		 * required count and wording are php's, and VmThrowBuiltinTooFewArgs
		 * words them as php words an internal callable. */
		if( n < SySetUsed(&pVmFunc->aArgs) ){
			sxu32 nNonVar,nReq;
			nReq = VmFuncRequiredArgCount(pVmFunc,&nNonVar);
			if( n < nReq ){
				sxu32 nPassed = pFrame->nActualArgs >= 0 ? (sxu32)pFrame->nActualArgs : n;
				/* Every passed argument is in the frame's slots by now, and the
				 * operand-stack copies were released: a trace taken for this error
				 * reads the slots. Only a TYPED parameter's check moved nBindAt, so
				 * an untyped f($a, $b) called f(1) listed the released value -- php's
				 * `f(1)` was `f(NULL)`. */
				pVm->nBindAt = n;
				if( pVmFunc->iFlags & VM_FUNC_INTERNAL ){
					rc = VmThrowBuiltinTooFewArgs(&(*pVm),pSelfHint,&pVmFunc->sName,
						nPassed,nReq,SySetUsed(&pVmFunc->aArgs));
				}else{
					/* php names the call SITE only when the caller is user code: an
					 * INTERNAL function reaching for a callback (array_map, usort,
					 * a forward php did not fold) has no calling line to name, which
					 * is exactly what the frame's native-caller mark records. */
					rc = VmThrowTooFewArgs(&(*pVm),pSelfHint,&pVmFunc->sName,pVmFunc,
						nPassed,nReq,nNonVar,(pFrame->iFlags & VM_FRAME_NATIVE_CALLER) == 0);
				}
				if( rc == PH7_ABORT ){
					goto Abort;
				}
				PH7_MemObjRelease(pTos);
				pTos = &pTos[-nCallArgs];
				pFrameStack = 0;
				rc = PH7_EXCEPTION;
				goto SkipFuncBody;
			}
		}else if( (pVmFunc->iFlags & (VM_FUNC_INTERNAL|VM_FUNC_CLASS_METHOD)) == VM_FUNC_INTERNAL ){
			/* Too-MANY arguments, the mirror php enforces for an internal
			 * callable ("count_chars() expects at most 2 arguments, 3 given").
			 * PHL accepted the extras silently — the surplus only ever reached
			 * func_get_args(). Every formal is filled on this branch, so the call
			 * is over the maximum exactly when more actuals arrived than there are
			 * non-variadic formals; a VARIADIC tail means php declares no maximum
			 * at all, so nNonVar below the formal count is exempt. Prelude
			 * FUNCTIONS only: the chunk-backed class METHODS were not swept against
			 * php's signatures (Fiber::start() is declared argless and reads
			 * func_get_args()). */
			sxu32 nNonVar,nReq;
			nReq = VmFuncRequiredArgCount(pVmFunc,&nNonVar);
			if( nNonVar == SySetUsed(&pVmFunc->aArgs)
			 && pFrame->nActualArgs >= 0
			 && (sxu32)pFrame->nActualArgs > nNonVar ){
				rc = VmThrowBuiltinTooManyArgs(&(*pVm),pSelfHint,&pVmFunc->sName,
					(sxu32)pFrame->nActualArgs,nNonVar,nReq);
				if( rc == PH7_ABORT ){
					goto Abort;
				}
				PH7_MemObjRelease(pTos);
				pTos = &pTos[-nCallArgs];
				pFrameStack = 0;
				rc = PH7_EXCEPTION;
				goto SkipFuncBody;
			}
		}
		/* Process default values for remaining formal parameters */
		while( n < SySetUsed(&pVmFunc->aArgs) ){
			if( aFormalArg[n].iFlags & VM_FUNC_ARG_VARIADIC ){
				/* Variadic parameter with no extra args — create empty array */
				pObj = VmExtractMemObj(&(*pVm),&aFormalArg[n].sName,FALSE,TRUE);
				if( pObj ){
					PH7_MemObjToHashmap(pObj);
					sArg.nIdx = pObj->nIdx;
					sArg.pUserData = 0;
					SySetPut(&pFrame->sArg,(const void *)&sArg);
				}
				n++;
				break; /* Variadic is always last */
			}
			if( SySetUsed(&aFormalArg[n].aByteCode) > 0 ){
				pObj = VmExtractMemObj(&(*pVm),&aFormalArg[n].sName,FALSE,TRUE);
				if( pObj ){
					/* Evaluate the default value and extract it's result */
					VmDefaultScope sDefScope;
					VmDefaultScopeEnter(&(*pVm),pFrame,pVmFunc,pSelf,&sDefScope);
					rc = VmLocalExec(&(*pVm),&aFormalArg[n].aByteCode,pObj,FALSE);
					VmDefaultScopeLeave(&(*pVm),&sDefScope);
					if( rc == PH7_ABORT ){
						goto Abort;
					}
					if( rc == PH7_EXCEPTION ){
						/* The default's own evaluation threw (a `new` whose
						 * constructor or __toString did): php never enters the
						 * body, exactly as when a passed argument's type refuses. */
						PH7_MemObjRelease(pTos);
						pTos = &pTos[-nCallArgs];
						pFrameStack = 0;
						goto SkipFuncBody;
					}
					/* Insert argument index */
					sArg.nIdx = pObj->nIdx;
					sArg.pUserData = 0;
					SySetPut(&pFrame->sArg,(const void *)&sArg);
					/* php's RECV_INIT holds the default to the parameter's type
					 * exactly as it holds a passed argument, in the CALLER's mode:
					 * one the compiler could not fold (`int $x = C`, `= new X`) and
					 * the type refuses is the ordinary TypeError, `called in` the
					 * call's line. A blind cast here turned "a" into 0 silently and
					 * an object into a conversion warning. An implicitly-nullable
					 * `int $x = null` carries VM_FUNC_ARG_NULLABLE, so null stays. */
					rc = VmEnforceArgType(&(*pVm),pVmFunc,&aFormalArg[n],n+1,pObj,bCallIsStrict,pSelfHint);
					if( rc != SXRET_OK ){
						if( rc == PH7_ABORT ){
							goto Abort;
						}
						PH7_MemObjRelease(pTos);
						pTos = &pTos[-nCallArgs];
						pFrameStack = 0;
						rc = PH7_EXCEPTION;
						goto SkipFuncBody;
					}
				}
			}
			++n;
		}
		} /* end VmCallArgMap scope */
		/* Pop arguments,function name from the operand stack and assume the function
		 * does not return anything.
		 */
		PH7_MemObjRelease(pTos);
		pTos = &pTos[-nCallArgs];
		/* Allocate an operand stack (via the recycling allocator) and evaluate the
		 * function body. Size it to a tight static bound when the body is statically
		 * modelable — the big memory win for deep recursion,
		 * where one such stack lives per frame — falling back to the safe
		 * instruction-count bound otherwise.
		 *
		 * The bound is computed LAZILY on the first call and cached on the func
		 * (nMaxStack == 0 = not yet computed). Deliberately not a compile-time pass:
		 * self-computing on first use is fail-safe against any body-creation path
		 * (an uncomputed body just computes, never uses a wrong 0 -> undersize),
		 * where undersizing is a heap overflow; the amortized cost is one analysis
		 * per function. */
		{
			sxu32 nSlots = pVmFunc->nMaxStack;
			if( nSlots == 0 ){
				sxu32 nInstr = SySetUsed(&pVmFunc->aByteCode);
				sxu32 nTight = VmComputeMaxStack(&(*pVm),
					(VmInstr *)SySetBasePtr(&pVmFunc->aByteCode),nInstr);
				nSlots = ( nTight == VM_STACK_UNMODELED ) ? nInstr : nTight;
				if( nSlots == 0 ){ nSlots = 1; } /* a 0-depth body still needs a valid, nonzero cache marker */
				pVmFunc->nMaxStack = nSlots;
			}
			pFrameStack = VmOperandStackAlloc(&(*pVm),nSlots);
		}
		if( pFrameStack == 0 ){
			/* Raise exception: Out of memory */
			VmErrorFormat(&(*pVm),PH7_CTX_ERR,"PH7 is running out of memory while calling function '%z',NULL will be returned",
				&pVmFunc->sName);
			if( nCallArgs > 0 ){
				VmPopOperand(&pTos,nCallArgs);
			}
			break;
		}
SkipFuncBody:
		pVm->pBindFrame = 0;   /* (the binding is over, either way) */
		pVm->pBindArgs = 0;
		pVm->nBindArgs = 0;
		pVm->pBindVariadic = 0;
		pVm->apBindArgv = 0;
		pVm->aBindName = 0;
		if( pSelf ){
			/* Push class name */
			SySetPut(&pVm->aSelf,(const void *)&pSelf);
		}
		/* Increment nesting level */
		pVm->nRecursionDepth++;
		if( rc == PH7_EXCEPTION ){
			/* Arg-binding threw: there is no body to run — finish the call
			 * immediately (no record is pushed). */
			VmCallRecord sCallee;
			sCallee.pVmFunc = pVmFunc;
			sCallee.pFrame = pFrame;
			sCallee.pFrameStack = pFrameStack;
			sCallee.nStackCap = pVmFunc->nMaxStack + VM_STACK_GUARD;
			/* The body never ran, so this stack is untouched -- but the path is rare
			 * (an argument's own evaluation threw) and sweeping the whole capacity
			 * costs nothing here, so do that rather than reason about the binder. */
			sCallee.nLiveTos = sCallee.nStackCap;
			sCallee.nLastRef = SXU32_HIGH;
			sCallee.bSelfPushed = (sxu8)(pSelf ? 1 : 0);
			sState.pTos = pTos;
			sState.pc = pc;
			rc = VmCallFinish(&(*pVm),&sState,&sCallee,rc);
			pTos = sState.pTos;
			pc = sState.pc;
			if( rc == PH7_ABORT ){
				/* Abort processing immeditaley */
				goto Abort;
			}else if( rc == PH7_SUSPEND ){
				goto Suspend;
			}else if( rc == PH7_EXCEPTION ){
				goto Exception;
			}
		}else{
			/* BYTECODE stage 2: run the callee in THIS dispatch loop. Push a
			 * call record (caller activation + in-flight call) and switch the
			 * loop's locals to the callee — a PHP->PHP call no longer grows
			 * the native stack. The record node is pool-allocated so
			 * sState.pLastRef (aimed at sCall.nLastRef) stays stable. */
			VmCallFrame *pRec = (VmCallFrame *)pVm->pIdleCallFrames;
			if( pRec ){
				pVm->pIdleCallFrames = (void *)pRec->pPrev;
			}else{
				pRec = (VmCallFrame *)SyMemBackendPoolAlloc(&pVm->sAllocator,sizeof(VmCallFrame));
			}
			if( pRec == 0 ){
				/* OOM: undo the push-time accounting, tear the call down and
				 * raise the non-catchable fatal (the OOM convention —
				 * never a silent NULL). */
				pVm->nRecursionDepth--;
				if( pSelf ){
					(void)SySetPop(&pVm->aSelf);
				}
				SyMemBackendFree(&pVm->sAllocator,pFrameStack);
				VmLeaveFrame(&(*pVm));
				PH7_VmMemoryError(&(*pVm));
				goto Abort;
			}
			sState.pTos = pTos;
			sState.pc = pc;
			sState.pHigh = pHigh;   /* the caller's watermark rides with its pTos */
			pRec->sCaller = sState;
			pRec->sCall.pVmFunc = pVmFunc;
			pRec->sCall.pFrame = pFrame;
			pRec->sCall.pFrameStack = pFrameStack;
			pRec->sCall.nStackCap = pVmFunc->nMaxStack + VM_STACK_GUARD;
			/* Overwritten with the callee's real watermark when the call finishes;
			 * the safe default is "sweep everything", so a path that ever reaches
			 * VmCallFinish without going through the unwind above still cleans the
			 * whole buffer rather than parking a live value in the pool. */
			pRec->sCall.nLiveTos = pRec->sCall.nStackCap;
			pRec->sCall.nLastRef = SXU32_HIGH;
			pRec->sCall.bSelfPushed = (sxu8)(pSelf ? 1 : 0);
			pRec->pPrev = pCallTop;
			pCallTop = pRec;
			/* Switch to the callee activation (what the recursive
			 * VmByteCodeExec entry used to set up). */
			aInstr = (VmInstr *)SySetBasePtr(&pVmFunc->aByteCode);
			pStack = pFrameStack;
			pTos = &pStack[-1];
			pc = 0;
			sState.aInstr = aInstr;
			sState.pStack = pStack;
			pHigh = pTos;             /* the callee starts with an empty stack */
			sState.pHigh = pHigh;
			sState.nStackCap = pRec->sCall.nStackCap; /* callee's operand-stack capacity for OP_SPREAD growth */
			sState.nStackOrig = pRec->sCall.nStackCap; /* fixed headroom reference (never grows) */
			sState.pTos = pTos;
			sState.pc = 0;
			sState.nExceptionBase = SySetUsed(&pVm->aException);
			sState.nFinallyActBase = SySetUsed(&pVm->aFinallyAction);
			sState.pEntryFrame = pVm->pFrame;
			sState.pResult = pRec->sCaller.pTos;
			sState.pLastRef = &pRec->sCall.nLastRef;
			/* Carries the callee for BOTH terminal-OP_DONE screens: the declared
			 * return type (which re-tests VmFuncHasReturnType) and the by-reference
			 * return above. */
			sState.pEnforceRetFunc = ( VmFuncHasReturnType(pVmFunc)
				|| (pVmFunc->iFlags & VM_FUNC_REF_RETURN) ) ? pVmFunc : 0;
			sState.is_callback = 0;
			sState.bReturnPropagates = 0;
			goto VmLoopFetch;
		}
	}else{
		/* Look for an installed foreign function.
		 * Host functions are registered with short names (strlen, etc.).
		 * If the compiler namespace-qualified the name, extract the short
		 * name (last component after \) and try that. This implements PHP's
		 * global fallback for unqualified function calls in namespaces. */
		if( pSiteEntry && bSiteHost ){
			/* The site already knows which host entry this name means (see the
			 * VmCallSite consult above the user-table lookup). */
			pEntry = pSiteEntry;
		}else{
		/* bConstruct: `isset`/`empty`/`unset`/`eval`/`print`/`include*`/`require*` are
		 * registered host functions here and are no function at all in php, so the
		 * registration answers only the call site the CONSTRUCT's codegen emitted
		 * (PH7_CALL_CONSTRUCT). A program's own `$f = 'include'; $f($p);` misses and
		 * gets php's `Call to undefined function include()`. */
		int bConstructSite = (pInstr->iP2 & PH7_CALL_CONSTRUCT) != 0;
		pEntry = PH7_VmGetHostFunction(pVm,(const void *)sName.zString,sName.nByte,bConstructSite);
		{
		VmCallArgMap *pCallMap2 = pEffCallMap;
		if( pEntry == 0 && pCallMap2 && pCallMap2->bIsNamespaced ){
			/* Compiler-qualified: try short name as global fallback */
			const char *zShort = sName.zString;
			sxu32 i;
			for( i = 0; i < sName.nByte; i++ ){
				if( sName.zString[i] == '\\' ){
					zShort = &sName.zString[i + 1];
				}
			}
			if( zShort != sName.zString ){
				sxu32 nShort = (sxu32)(sName.nByte - (sxu32)(zShort - sName.zString));
				pEntry = PH7_VmGetHostFunction(pVm,(const void *)zShort,nShort,bConstructSite);
			}
		}
		} /* end VmCallArgMap namespace scope */
		/* Every builtin call in a namespaced file lands here, having missed the user
		 * table twice on the way -- this is the answer worth remembering. */
		PH7_VmCallSiteRecord(pVm,pInstr,&sName,bEngineCallee,1,pEntry);
		}
		if( pEntry == 0 ){
			/* php accepts the "Class::method" STATIC-callable string everywhere a
			 * callable goes ($f = "C::s"; $f(), call_user_func, array_map, …).
			 * Split on the LAST "::" (php's own zend_memrchr scan) and route through the
			 * shared array-callable machinery ([class-name, method-name]) instead of
			 * warning undefined. */
			const char *zCbCls = 0,*zCbMeth = 0;
			sxu32 nCbCls = 0,nCbMeth = 0;
			int bScoped = PH7_VmCallableStringParts(sName.zString,sName.nByte,
				&zCbCls,&nCbCls,&zCbMeth,&nCbMeth);
			if( bScoped ){
				/* Resolve BEFORE dispatching: the shared dispatcher answers SXRET_OK with
				 * a NULL result for a pair it cannot resolve, so `$cb='C::nosuch'; $cb();`
				 * evaluated to NULL with no diagnostic at all — where php throws the same
				 * Errors the ARRAY form of the same call already raised here. (Its own
				 * `if( bScoped )` block: this scratch buffer and the dispatch block's
				 * hashmap are both block-head declarations, and the check runs between
				 * them.) */
				char zSmMsg[192];
				sxi32 nSmBrc = pVm->nBoundaryRc;
				const void *pSmRes = (const void *)pVm->pResumeFrame;
				const char *zSmErr = VmCallableClassMethodError(&(*pVm),
					PH7_VmExtractClass(&(*pVm),zCbCls,nCbCls,FALSE,0),
					zCbCls,nCbCls,zCbMeth,nCbMeth,TRUE,zSmMsg,sizeof(zSmMsg));
				if( zSmErr ){
					sxi32 rcSmErr;
					int bSmRaised = PH7_VmClassLookupRaised(&(*pVm),nSmBrc,pSmRes);
					if( pInstr->iP2 & PH7_CALL_SPREAD ){
						VmSpreadConsume(pVm);
					}
					if( nCallArgs > 0 ){
						VmPopOperand(&pTos,nCallArgs);
					}
					PH7_MemObjRelease(pTos);
					MemObjSetType(pTos,MEMOBJ_NULL);
					pTos->nIdx = SXU32_HIGH;
					if( bSmRaised ){
						/* The class name's autoloader threw: land THAT, exactly as the array
						 * form does — php never reports the class missing in this case. */
						rcSmErr = pVm->nBoundaryRc;
						pVm->nBoundaryRc = 0;
						if( rcSmErr == PH7_ABORT ){
							goto Abort;
						}
						rc = PH7_EXCEPTION;
						PH7_THROW_ROUTE_MIDEXPR(rc)
					}
					rcSmErr = VmThrowFromVm(&(*pVm),"Error",zSmErr,(sxu32)SyStrlen(zSmErr));
					if( rcSmErr == SXERR_ABORT ){
						goto Abort;
					}
					rc = rcSmErr;
					PH7_THROW_ROUTE_MIDEXPR(rc)
				}
			}
			if( bScoped ){
				/* Resolved: hand the callable STRING itself to the shared dispatcher, which
				 * decodes `Class::method` the same way (it has to, for the callback-argument
				 * callers). This used to build a throwaway [class,method] map here and enter
				 * through the hashmap branch — two decoders for one spelling. */
				ph7_value sResult;
				sxi32 rcSm;
				pEffCallMap = VmEffCallArgMap(pVm,pInstr,pArg,
					nCallArgs > 0 ? (sxu32)nCallArgs : 0,&sEffMap);
				SySetReset(&aArg);
				while( pArg < pTos ){
					SySetPut(&aArg,(const void *)&pArg);
					pArg++;
				}
				PH7_MemObjInit(pVm,&sResult);
				pVm->bDiscardCallback = bResultDropped;   /* see the sibling site */
				pVm->bDirectCallable = !bViaClosure;
				rcSm = PH7_VmCallUserFunctionWithMap(pVm,pTos,(int)SySetUsed(&aArg),
					(ph7_value **)SySetBasePtr(&aArg),&sResult,pEffCallMap);
				pVm->bDiscardCallback = 0;
				SySetReset(&aArg);
				if( nCallArgs > 0 ){
					VmPopOperand(&pTos,nCallArgs);
				}
				if( rcSm == PH7_ABORT ){
					PH7_MemObjRelease(&sResult);
					goto Abort;
				}
				if( rcSm == PH7_EXCEPTION ){
					sxi32 iResumePc;
					PH7_MemObjRelease(&sResult);
					if( VmRecordedResume(pVm,&iResumePc,sState.pEntryFrame,aInstr) ){
						PH7_MemObjRelease(pTos);
						/* Drain the abandoned outer-expression operands
						 * (`1 + "C::m"()`) to the try's base — one leaked
						 * slot per caught throw otherwise. */
						PH7_RESUME_DRAIN()
						pc = iResumePc;
						break;
					}
					goto Exception;
				}
				PH7_MemObjStore(&sResult,pTos);
				PH7_MemObjRelease(&sResult);
				break;
			}
			/* Call to an undefined function is a catchable Error in php 8 — it does
			 * NOT warn and hand back null and carry on, which is what PH7 did (and
			 * which quietly turned a typo into a null-propagating program). */
			{
			SyBlob sMsg;
			SyBlobInit(&sMsg,&pVm->sAllocator);
			SyBlobFormat(&sMsg,"Call to undefined function %z()",&sName);
			/* Consume this call's captured spread runs so they don't leak into a
			 * later call (this path never reaches VmBuildEffectiveArgMap). */
			if( pInstr->iP2 & PH7_CALL_SPREAD ){
				VmSpreadConsume(pVm);
			}
			/* Pop given arguments. nCallArgs (not iP1) — an unpack expanded the
			 * compile-time arg count on the stack, and this early exit skips the
			 * arg-building loop that the normal path uses, so popping only iP1 would
			 * strand the expanded elements and corrupt the enclosing expression. */
			if( nCallArgs > 0 ){
				VmPopOperand(&pTos,nCallArgs);
			}
			PH7_MemObjRelease(pTos);
			rc = VmThrowFromVm(&(*pVm),"Error",(const char *)SyBlobData(&sMsg),
				SyBlobLength(&sMsg));
			SyBlobRelease(&sMsg);
			if( rc == SXERR_ABORT ){
				goto Abort;
			}
			/* A catch may have run IN PLACE inside VmThrowFromVm (SXRET_OK +
			 * recorded resume). An unconditional `goto Exception` here unwound the
			 * exec ANYWAY, so `try { nosuchfn(); } catch (Error $e) {} rest();`
			 * ran the catch and then silently dropped the rest of the script
			 * (exit 0). Route like every other in-exec throw site. */
			PH7_THROW_ROUTE_MIDEXPR(rc)
			}
		}
		pFunc = (ph7_user_func *)pEntry->pUserData;
		/* D1: resolve deferred plain-var arguments against the builtin's by-ref position
		 * mask (derived from its signature). A by-ref out-param (preg_match's $matches, …)
		 * is materialized so PH7_VmStoreArgByRef can write back — this is what keeps a
		 * DYNAMIC-name by-ref builtin (`$f='preg_match'; $f($p,$s,$m)`) working now that the
		 * compile-time mask no longer sees it. Every other (by-value) arg warns + passes
		 * NULL, which is also what call_user_func & friends want. pVm->pFrame is the caller. */
		{
			sxi32 rcDA = PH7_VmResolveDeferredArgs(&(*pVm),pArg,pTos,0,0,
				VmHostSlotByRefMask(pFunc,pEffCallMap,(sxu32)(pTos - pArg)),0,0,pEffCallMap);
			PH7_DISPATCH_ENFORCE_RC(rcDA)
		}
		/* Host function (builtin): build the effective spread-key map so the
		 * name-forwarding builtins (call_user_func & friends) relay string keys as
		 * named args, and — critically — so this call's captured runs are consumed.
		 * pArg is the top base here (a builtin call pops no method-name slot). */
		pEffCallMap = VmEffCallArgMap(pVm,pInstr,pArg,
			nCallArgs > 0 ? (sxu32)nCallArgs : 0,&sEffMap);
		/* Does php's compiler rewrite THIS call into an opcode of its own? Only a
		 * literal, unambiguous global name at the exact arity the rewrite covers --
		 * the same three disqualifiers the call_user_func fold has (an unqualified
		 * name inside a namespace, a name read from a variable, a spread), plus a
		 * `name:` argument, which the rewrite cannot reorder. A call that never came
		 * from the compiler is not one: the C dispatcher's synthetic call (array_map,
		 * usort, Reflection's invoke) and a Closure's unwrap (`strlen(...)`) are real
		 * calls, with a frame. See bFoldedCallee. */
		if( pInstr->nLine != 0 && !bViaClosure && bLiteralCallee && !bNsCallee && (pInstr->iP2 & PH7_CALL_SPREAD) == 0
		 && (pEffCallMap == 0 || !pEffCallMap->bHasNamed) ){
			static const struct { const char *zName; int nLen; int nArg; } aFolded[] = {
				{ "strlen",           sizeof("strlen")-1,           1 },
				{ "count",            sizeof("count")-1,            1 },
				{ "sizeof",           sizeof("sizeof")-1,           1 },
				{ "array_key_exists", sizeof("array_key_exists")-1, 2 },
				{ "get_class",        sizeof("get_class")-1,        1 },
				{ "get_class",        sizeof("get_class")-1,        0 },
				{ "get_called_class", sizeof("get_called_class")-1, 0 },
				/* the casts: `strval($a)` warns and runs __toString with no strval frame */
				{ "strval",           sizeof("strval")-1,           1 },
				{ "intval",           sizeof("intval")-1,           1 },
				{ "floatval",         sizeof("floatval")-1,         1 },
				{ "doubleval",        sizeof("doubleval")-1,        1 },
				{ "boolval",          sizeof("boolval")-1,          1 },
			};
			sxu32 iF;
			for( iF = 0 ; iF < SX_ARRAYSIZE(aFolded) ; ++iF ){
				if( (int)pFunc->sName.nByte == aFolded[iF].nLen
				 && nCallArgs == aFolded[iF].nArg
				 && SyStrnicmp(pFunc->sName.zString,aFolded[iF].zName,(sxu32)aFolded[iF].nLen) == 0 ){
					bFoldedCallee = 1;
					break;
				}
			}
			if( !bFoldedCallee && nCallArgs >= 1 && pFunc->sName.nByte == sizeof("sprintf")-1
			 && SyStrnicmp(pFunc->sName.zString,"sprintf",sizeof("sprintf")-1) == 0 ){
				bFoldedCallee = VmSprintfFolds(pInstr,pArg,nCallArgs);
			}
		}
		/* php 8.4's FRAMELESS calls: the same disqualifiers, except that an unqualified
		 * name inside a namespace still qualifies -- php compiles both branches and picks
		 * the frameless one at run time when no namespace function answers, which is the
		 * only way this dispatch reaches a builtin. Each function is frameless at the
		 * arities its stub lists (a bit per argument count), and at no other. */
		if( pInstr->nLine != 0 && !bViaClosure && bLiteralCallee && (pInstr->iP2 & PH7_CALL_SPREAD) == 0
		 && (pEffCallMap == 0 || !pEffCallMap->bHasNamed) && nCallArgs >= 1 && nCallArgs <= 3 ){
			bFramelessCallee = PH7_VmFramelessArity(&pFunc->sName,nCallArgs)
				/* ...unless its compiler never made it one: nested in the arguments of
				 * another namespaced frameless call (VmCallArgMap.bNotFrameless). */
				&& !(bNsCallee && ((VmCallArgMap *)pInstr->p3)->bNotFrameless);
		}
NativeCall:
		/* A VM_FUNC_NATIVE method joins here, having done the two steps above for
		 * itself: its by-ref mask comes from the same signature machinery, and its
		 * effective arg map was already built (and this call's spread runs already
		 * consumed) on the method path — building it a second time here would
		 * consume them twice. Everything from this point down is shared verbatim:
		 * a native method IS a host call that happens to carry a receiver. */
		/* php raises a deprecated callee's E_DEPRECATED at the CALL, before the
		 * body and before every screen under it: `curl_close()` with no argument
		 * warns first and throws the ArgumentCountError second. A native method
		 * joins this block too, and its notice names the DECLARING class. */
		if( pFunc->pDeprecated ){
			PH7_VmDeprecatedCallNotice(&(*pVm),pFunc->pDeprecated);
		}
		/* Start collecting function arguments */
		SySetReset(&aArg);
		while( pArg < pTos ){
			SySetPut(&aArg,(const void *)&pArg);
			pArg++;
		}
		/* Assume a null return value */
		PH7_MemObjInit(&(*pVm),&sRet);
		/* Init the call context */
		VmInitCallContext(&sCtx,&(*pVm),pFunc,&sRet,(bDynamicCall ? PH7_CTX_CALL_DYNAMIC : 0)
			| ((pInstr->nLine != 0 && bLiteralCallee && !bNsCallee && pNativeMethod == 0
			    && (pInstr->iP2 & PH7_CALL_SPREAD) == 0
			    && (pEffCallMap == 0 || !pEffCallMap->bHasNamed)) ? PH7_CTX_CALL_CT_BOUND : 0)
			| (bFoldedCallee ? PH7_CTX_CALL_FOLDED : 0));
		/* Hand the call-site named-argument map to the builtin so name-forwarding
		 * helpers (call_user_func & friends) can relay name: arguments — and the
		 * caller's strict_types mode — to the inner callback. Forwarded whole (not
		 * gated on bHasNamed) because call_user_func_array reads bStrict from it even
		 * when its own call site is purely positional; only the two forwarding
		 * builtins read pArgMap, so this is inert for every other host function. */
		sCtx.pArgMap = pEffCallMap;
		/* Receiver + late-static-binding class for a native METHOD. Both stay 0 for a
		 * plain host function (the locals are initialized once per OP_CALL), so this
		 * is inert on the builtin path. The reference on pNativeOwned belongs to the
		 * caller for the span of the call — the native body borrows it and must not
		 * unref, exactly as a bytecode method's frame $this is borrowed. */
		sCtx.pThis = pNativeRecv;
		sCtx.pCalledClass = pNativeClass;
		{
		int nGiven = (int)SySetUsed(&aArg);
		/* Trailing actuals the binder collected as unknown-name EXTRAS past a variadic
		 * signature's declared parameters, and the map naming them (aNames is owned
		 * here, released at NativeCallDone). php keeps them out of the argument count
		 * its ZPP screens, so they are subtracted from every screen below and only the
		 * C body sees them. */
		int nExtraNamed = 0;
		int iExtraRule = VM_XNAMED_TAKE;
		VmCallArgMap sTailMap;
		/* The trace frame php gives this internal call. Linked in below, AFTER the
		 * two screens php answers from the caller's own frame (a named argument it
		 * cannot bind, and a non-variable in a by-reference position -- neither
		 * leaves an internal frame in php's trace), and unlinked unconditionally at
		 * NativeCallDone: pPrev is seeded here so the restore is a no-op on the
		 * paths that jump there before the link. */
		VmNativeCall sNativeCall;
		sNativeCall.pName = &pFunc->sName;
		sNativeCall.pClass = 0;
		sNativeCall.bStatic = 0;
		sNativeCall.nLine = pVm->nCurLine;
		sNativeCall.pFrame = (void *)pVm->pFrame;
		sNativeCall.nIncDepth = SySetUsed(&pVm->aIncFrame);
		sNativeCall.bElided = pVm->bElideNativeCall;
		sNativeCall.bFrameless = bFramelessCallee;
		pVm->bElideNativeCall = 0;
		sNativeCall.pPrev = pVm->pNativeCall;
		sNativeCall.pCoroSide = (void *)pVm->pCoroCtx;
		sNativeCall.apArg = 0;
		sNativeCall.nArg = 0;
		sNativeCall.aArgName = 0;
		sNativeCall.nArgAll = 0;
		sNativeCall.bSiteless = bSiteless;
		/* Bind `name:` arguments to the callee's declared POSITIONS before anything
		 * reads the vector — the arity screen, the ZPP screen and the C body all take
		 * it positionally. A host function has no compiled parameter records for
		 * VmResolveNamedArgs to walk, so its signature string is the source of names
		 * and defaults (PH7_VmBindNamedArgsToSig). Without this every named argument
		 * simply stayed where it was WRITTEN. */
		SyZero(&sTailMap,sizeof(sTailMap));
		if( pEffCallMap && pEffCallMap->bHasNamed && nGiven > 0 ){
			rc = PH7_VmBindNamedArgsToSig(&sCtx,pFunc,pEffCallMap,&aArg,&nGiven,
				&nExtraNamed,&sTailMap);
			if( rc != SXRET_OK ){
				goto NativeCallDone;
			}
			if( nExtraNamed > 0 && sTailMap.aNames ){
				sCtx.pArgMap = &sTailMap;
			}
		}
		/* php binds a by-reference argument at the CALL, before the callee runs, so a
		 * non-variable in a `&` position is refused ahead of every ZPP check — and
		 * ahead of the too-MANY-arguments one (`array_pop([1,2],5)` is the reference
		 * Error in php, not an ArgumentCountError). With no argument at all there is
		 * nothing to refuse, which is why the too-FEW check below still speaks first
		 * for `array_pop()`. */
		rc = PH7_VmScreenByRefArgShapes(&sCtx,pFunc,pEffCallMap,nGiven,
			(ph7_value **)SySetBasePtr(&aArg));
		if( rc != SXRET_OK ){
			goto NativeCallDone;
		}
		/* From here down every refusal is one php raises from INSIDE the callee --
		 * the arity screens, the argument-type screen and the C body itself -- so
		 * the internal frame is on the trace for all of them. A native METHOD names
		 * its DECLARING class, which is what php's `class` key holds (an inherited
		 * one reports the base, not the receiver's class). */
		if( pNativeMethod ){
			/* php's `function` key is the BARE method name, with the class in its own
			 * key -- the qualified `Class::method` spelling belongs to the diagnostic
			 * text, and is what the host-function record carries. The method record
			 * holds the name as it was declared. */
			sNativeCall.pName = &pNativeMethod->sName;
			sNativeCall.pClass = pNativeDeclClass;
			sNativeCall.bStatic = (pNativeMethod->iFlags & VM_FUNC_NATIVE_STATIC) != 0;
		}
		/* A php LANGUAGE CONSTRUCT is dispatched here as a host function but is not a
		 * call in php at all: `print`, `isset`, `unset` and `empty` are opcodes with
		 * no frame, and include/require/eval have a frame of their own SHAPE, built
		 * from the include stack further down the walk. Recording one here emitted
		 * that frame twice -- an exception created at the top level of an included
		 * unit listed `include()` once for the unit it was thrown in and once for
		 * the file that loaded it. */
		if( !bFoldedCallee && !pFunc->bConstruct ){
			pVm->pNativeCall = &sNativeCall;
			if( pVm->pHandlerThrew == &sNativeCall ){
				pVm->pHandlerThrew = 0;   /* an older record at this address */
			}
		}
		/* The frame's arguments, for a trace's `args`: php's frame holds them before
		 * its ZPP runs, so an arity or type refusal from the screens below names
		 * them too (`str_repeat('a', 'x')`). An unknown-name extra is no positional
		 * argument (php's ZPP never counts it). */
		sNativeCall.apArg = (ph7_value **)SySetBasePtr(&aArg);
		sNativeCall.nArg = nGiven - nExtraNamed;
		if( nExtraNamed > 0 && sTailMap.aNames && sTailMap.nTotal >= (sxu32)nGiven ){
			/* (php's frame lists them after the positionals, `name: value`) */
			sNativeCall.aArgName = sTailMap.aNames;
			sNativeCall.nArgAll = nGiven;
		}
		/* PHP-8 arity enforcement (band A #5): a builtin declaring a minimum
		 * argument count (aBuiltinArity[]) throws a catchable ArgumentCountError
		 * before the C routine runs when called with too few arguments — instead
		 * of the legacy PH7-ism of silently degrading to a bogus false/-1/""
		 * return. The message wording matches php's ZPP output byte-for-byte. */
		/* An unknown-name extra is refused from the callee's own parameter parsing,
		 * at a moment that depends on how php's C code parses (see
		 * PH7_VmBuiltinExtraNamedRule); the forwards take it instead. */
		iExtraRule = nExtraNamed > 0 ? PH7_VmBuiltinExtraNamedRule(&pFunc->sName) : VM_XNAMED_TAKE;
		if( iExtraRule == VM_XNAMED_BEFORE_ARITY ){
			rc = PH7_VmRefuseExtraNamed(&sCtx,pFunc);
		}else if( pFunc->nMinArg > 0 && nGiven - nExtraNamed < pFunc->nMinArg ){
			rc = PH7_VmThrowException(&sCtx,"ArgumentCountError",
				"%z() expects %s %d argument%s, %d given",
				&pFunc->sName,
				pFunc->bAtLeast ? "at least" : "exactly",
				(int)pFunc->nMinArg,
				pFunc->nMinArg == 1 ? "" : "s",
				nGiven - nExtraNamed);
		}else if( pFunc->bHasMaxArg && nGiven > (int)pFunc->nMaxArg ){
			/* php enforces the MAXIMUM as well, and PHL only did so where a
			 * builtin happened to hand-roll the check (51 of ~650), so
			 * `microtime(1,2)`, `strlen("a","b")` and friends silently ignored
			 * the extras. The count comes from the same signature table as the
			 * minimum; a variadic tail leaves nMaxArg at -1 and is exempt.
			 * php says "exactly" when the bounds coincide, "at most" otherwise. */
			rc = PH7_VmThrowException(&sCtx,"ArgumentCountError",
				"%z() expects %s %d argument%s, %d given",
				&pFunc->sName,
				((int)pFunc->nMinArg == (int)pFunc->nMaxArg && !pFunc->bAtLeast) ? "exactly" : "at most",
				(int)pFunc->nMaxArg,
				pFunc->nMaxArg == 1 ? "" : "s",
				nGiven);
		}else if( iExtraRule == VM_XNAMED_BEFORE_TYPES ){
			rc = PH7_VmRefuseExtraNamed(&sCtx,pFunc);
		}else if( SXRET_OK != (rc = VmEnforceBuiltinArgTypes(&sCtx,pFunc,nGiven - nExtraNamed,
			(ph7_value **)SySetBasePtr(&aArg))) ){
			/* TypeError thrown: rc carries the caught/uncaught status */
		}else if( iExtraRule == VM_XNAMED_REFUSE ){
			rc = PH7_VmRefuseExtraNamed(&sCtx,pFunc);
		}else{
			/* The name of the builtin that is RUNNING, for the few diagnostics
			 * raised so deep inside the engine that no ph7_context reaches them
			 * (a stream filter's, from inside a device read) and which php still
			 * prefixes with the caller. Saved and restored: a builtin can call
			 * back into php and reach this line again. */
			SyString *pSavedCallee = pVm->pCalleeName;
			/* php's two callback FORWARDS pass "the answer is being dropped" on to
			 * the callback they drive; every other builtin ignores this. Saved and
			 * restored for the same reason the callee name is. */
			int bSavedHostDiscard = pVm->bHostDiscard;
			SyString *pSavedNativeFrame = pVm->pNativeFrameName;
			pVm->pCalleeName = &pFunc->sName;
			pVm->bHostDiscard = bResultDropped && (bLiteralCallee || pNativeMethod != 0);
			/* A forward php could not elide invokes its callback the way any other
			 * internal function does: the callback's frame gets no file or line, and
			 * this builtin gets a frame of its own. Only the FRAME shape is affected --
			 * the argument BINDING mode still travels the forward's own map, which is
			 * php's rule and a separate latch (bCallbackWeak). A FRAMELESS call
			 * in a namespace is no such shape: php picks its frameless branch at
			 * run time, and what it calls back is called from the user frame. */
			if( !bFramelessCallee && (bNsCallee || !bLiteralCallee || (pInstr->iP2 & PH7_CALL_SPREAD)) ){
				/* ...and two more shapes php cannot fold, for the same compile-time
				 * reason. A name that is not a literal at all
				 * (`$n = 'call_user_func'; $n($c)`), and an argument list carrying a
				 * SPREAD (`call_user_func_array(...$pair)`) -- the fold rewrites the
				 * call into a direct one and needs the arity at compile time, which a
				 * runtime unpack does not give it. */
				pVm->pNativeFrameName = &pFunc->sName;
			}
			{
				/* A string argument may only BORROW a variable's bytes, and the
				 * builtin's own conversion of an OBJECT argument runs user code
				 * (__toString) that can rewrite that variable before the string is
				 * read -- `explode(new S, &$v)` through call_user_func_array. php's
				 * arguments hold their strings; when an object is among them, make
				 * the borrowed ones own their bytes. */
				ph7_value **apA = (ph7_value **)SySetBasePtr(&aArg);
				int iA,bObj = 0;
				for( iA = 0 ; iA < nGiven ; iA++ ){
					if( apA[iA]->iFlags & MEMOBJ_OBJ ){ bObj = 1; break; }
				}
				if( bObj ){
					for( iA = 0 ; iA < nGiven ; iA++ ){
						if( apA[iA]->sBlob.nFlags & SXBLOB_RDONLY ){
							SyBlobMakePrivate(&apA[iA]->sBlob);
						}
					}
				}
			}
			/* Call the foreign function -- unless the receiver's class gates its native
			 * methods (ph7_class::xGate) and this object fails it: php raises that from
			 * inside the body, after the arguments were parsed, which is here. */
			rc = PH7_OK;
			/* What this call holds, for a throw it raises to see past (the pending
			 * expression below it is what php frees before the handler runs) */
			sState.pTos = pTos;
			sState.pc = pc;
			sState.pHeldFrom = ( pArg < &pTos[-nCallArgs] ) ? pArg : &pTos[-nCallArgs];
			if( pNativeMethod && sCtx.pThis ){
				ph7_class *pGate = sCtx.pThis->pClass;
				while( pGate && pGate->xGate == 0 ){
					pGate = pGate->pBase;
				}
				if( pGate ){
					rc = pGate->xGate(&sCtx,sCtx.pThis,&pNativeMethod->sName,
						(int)nGiven,(ph7_value **)SySetBasePtr(&aArg));
				}
			}
			if( rc == PH7_OK ){
				rc = pFunc->xFunc(&sCtx,nGiven,(ph7_value **)SySetBasePtr(&aArg));
			}
			sState.pHeldFrom = 0;
			if( pVm->sAllocator.nMemTried != 0 && rc != PH7_ABORT ){
				/* memory_limit refused an allocation THIS builtin made. php raises
				 * from inside it, so its trace starts with this call: report it
				 * now, while the call is still the running native frame. */
				rc = VmMemoryLimitFatal(&(*pVm));
			}
			pVm->bHostDiscard = bSavedHostDiscard;
			pVm->pCalleeName = pSavedCallee;
			pVm->pNativeFrameName = pSavedNativeFrame;
			if( PH7_CmpRefusalPending(pVm) ){
				/* A native compare handler refused a pair this builtin compared
				 * (in_array, sort, max and switch all drive the same comparator,
				 * which has no throw boundary of its own and only recorded it).
				 * php raises out of the comparison and the builtin never finishes;
				 * this one finishes first and then throws, the way every builtin
				 * whose failure is predicted rather than raised in flight does.
				 * Reported on the call context, so VmHostFuncThrowRc below lands
				 * it exactly as the builtin's own throws are landed -- unless the
				 * builtin ALREADY raised, in which case the first throw wins and
				 * the record is only dropped. */
				if( rc == PH7_ABORT || rc == PH7_EXCEPTION || rc == PH7_SUSPEND
				 || sCtx.nThrowRc != 0 ){
					PH7_CmpRefusalClear(&(*pVm));
				}else{
					PH7_CmpRefusalRaiseCtx(&sCtx);
				}
			}
			if( pVm->pHeldExc && pVm->pHeldCall == &sNativeCall ){
				/* The exception the body left pending (PH7_VmHoldException) is
				 * php's EG(exception) at the builtin's return -- unless the body
				 * raised one of its own after it, which wins here. */
				ph7_class_instance *pHeld = pVm->pHeldExc;
				pVm->pHeldExc = 0;
				pVm->pHeldCall = 0;
				if( rc == PH7_ABORT || rc == PH7_EXCEPTION || rc == PH7_SUSPEND
				 || sCtx.nThrowRc != 0 ){
					PH7_ClassInstanceUnref(pHeld);
				}else{
					rc = PH7_VmThrowInstance(&sCtx,pHeld);   /* consumes the reference */
				}
			}
			/* A host function that RAISED a catchable throw (PH7_VmThrowException)
			 * and still returned PH7_OK reports it here — the throw's catch has
			 * already run in place, so treating the call as a normal return would
			 * resume execution INSIDE the try body the throw abandoned (and, when
			 * uncaught, run on past the reported fatal). The status is recorded on
			 * the call context, so this covers the shared validation helpers whose
			 * callers have no channel to thread a status back. */
			rc = VmHostFuncThrowRc(&sCtx,rc);
		}
NativeCallDone:
		(void)nGiven; /* the named-arg binder's early exit lands here */
		if( pViaClosure && pVm->pCallClosure == pViaClosure ){
			/* A fake closure of a host function: no frame took it, the call is over. */
			pVm->pCallClosure = 0;
			PH7_ClassInstanceUnref(pViaClosure);
		}
		pVm->pNativeCall = sNativeCall.pPrev;
		if( pVm->pHandlerThrew == &sNativeCall ){
			pVm->pHandlerThrew = 0;
		}
		if( sTailMap.aNames ){
			SyMemBackendFree(&pVm->sAllocator,sTailMap.aNames);
		}
		}
		/* Release the call context */
		VmReleaseCallContext(&sCtx);
		if( pNativeOwned ){
			/* Drop the receiver reference the method branch took (pThis->iRef++ before
			 * the target slot was released). A bytecode method hands this to its frame
			 * and lets the teardown do it; a native method has no frame, so it is
			 * dropped here — the one point EVERY route out of the call passes through,
			 * including the throw/abort/suspend ones below. Ordered after the context
			 * release because sCtx.sThis aliases the instance. Always 0 for a plain
			 * host function. */
			PH7_ClassInstanceUnref(pNativeOwned);
			pNativeOwned = 0;
			pNativeRecv = 0;
		}
		if( rc == PH7_ABORT ){
			/* Release the (possibly partially-built) result slot before unwinding;
			 * the Abort: label only frees the operand stack, not this local
			 * (mirrors the PH7_EXCEPTION branch below). */
			PH7_MemObjRelease(&sRet);
			goto Abort;
		}
		if( rc != PH7_SUSPEND && VmInlineOwnedBy(pVm,aInstr,sState.pEntryFrame) ){
			/* A throw raised inside this host function — directly
			 * (PH7_VmThrowException) or by a PHP callback it invoked — was
			 * caught by an INLINE try (generator body) THIS exec owns.
			 * VmThrowInline records only a pc-redirect: a direct builtin throw
			 * travels back as SXRET_OK and a callback throw as PH7_EXCEPTION
			 * with the redirect pending, so the rc branches below never land
			 * it (pre-existing hole: explode("") or a throwing usort
			 * comparator inside a generator's try lost the catch AND the
			 * yield). Land at the redirect now — its drain to the try's
			 * operand base subsumes the args + name pops. */
			PH7_MemObjRelease(&sRet);
			PH7_INLINE_RESUME_BREAK()
		}
		if( rc == PH7_EXCEPTION ){
			/* A callback invoked by this host function threw. If an in-place catch
			 * recorded a resume target owned by THIS body, resume at its landing pad
			 * (consuming the target); otherwise the exception was caught by an outer
			 * exec (or not caught here) — propagate. Replaces the old "VM_FRAME_THROW
			 * means uncaught, else jump to pVm->pFrame's nearest iExceptionJump", which
			 * resumed at the wrong try when the catcher was not the nearest (ROOT B). */
			sxi32 iResumePc;
			if( !VmRecordedResume(pVm,&iResumePc,sState.pEntryFrame,aInstr) ){
				/* Caught by an outer exec, or not caught here: propagate. */
				goto Exception;
			}
			/* Exception was caught in place by THIS body's try: pop args and the
			 * result slot, then drain any abandoned outer-expression operands to
			 * the try's base and resume. */
			PH7_MemObjRelease(&sRet);
			if( nCallArgs > 0 ){
				VmPopOperand(&pTos,nCallArgs); /* spread-adjusted; see the normal-return path */
			}
			VmPopOperand(&pTos,1);
			PH7_RESUME_DRAIN()
			pc = iResumePc;
			break;
		}
		if( rc == PH7_SUSPEND && pVm->pActiveCtx ){
			/* Fiber::suspend() was called from within a fiber.
			 * Pop arguments (like normal path) but don't push a return value.
			 * Propagate PH7_SUSPEND up. If this is the fiber's own
			 * VmByteCodeExec, the CALL was to a foreign function directly
			 * and we need to save state here. If it's a nested call (method
			 * body), the user-function path above will handle re-saving. */
			PH7_MemObjRelease(&sRet);
			if( nCallArgs > 0 ){
				VmPopOperand(&pTos,nCallArgs); /* spread-adjusted; see the normal-return path */
			}
			/* Save fiber state: pc+1 is the instruction after this CALL.
			 * nTos is one below pTos so resume pushes at the return-value slot. */
			VmSuspendCtx(pVm,pVm->pActiveCtx,pc + 1,(sxi32)(pTos - pStack) - 1);
			goto Suspend;
		}
		if( nCallArgs > 0 ){
			/* Pop the arguments. nCallArgs (spread-adjusted), NOT iP1: an unpack
			 * expanded the compile-time arg count on the stack, so popping iP1
			 * strands the extra elements (or, for an unpack that expanded to fewer
			 * than iP1 — e.g. array_merge(...[]) — underflows the operand stack,
			 * reading a bogus value whose stray flags sent MemObjStore into the
			 * hashmap-release path and hung). Mirrors every other CALL exit. The
			 * function-name slot (pTos) receives the return value below.
			 *
			 * The stack is [arg1 .. argN, callee] and arg1's slot takes the
			 * return value, so arg1 is released FIRST, by hand: php frees the
			 * arguments first to last and then the callee, which is the order
			 * their destructors run and their handles go back. */
			PH7_MemObjRelease(&pTos[-nCallArgs]);
			VmPopOperand(&pTos,nCallArgs);
		}
		/* Save foreign function return value into the (now top) function-name slot */
		PH7_MemObjStore(&sRet,pTos);
		/* ...and clear that slot's index. It is one of the call's own argument slots,
		 * still carrying the variable index the argument was loaded with, and
		 * PH7_MemObjStore does not touch nIdx — so a builtin's return value came back
		 * looking like an lvalue for the caller's variable (`f(strtoupper($b))` with
		 * `function f(&$x)` overwrote `$b`). No host function returns by reference. */
		pTos->nIdx = SXU32_HIGH;
		PH7_MemObjRelease(&sRet);
	}
	break;
				  }
/*
 * OP_CONSUME: P1 * *
 * Consume (Invoke the installed VM output consumer callback) and POP P1 elements from the stack.
 */
case PH7_OP_CONSUME: {
	VmOpRc rcOp;
	sState.pTos = pTos;
	sState.pc = pc;
	rcOp = VmExecOpConsume(&(*pVm),&sState,pInstr);
	pTos = sState.pTos;
	pc = sState.pc;
	if( rcOp == VM_OP_ABORT ){
		goto Abort;
	}else if( rcOp == VM_OP_EXCEPTION ){
		goto Exception;
	}
	break;
					  }

		} /* Switch() */
		pc++; /* Next instruction in the stream */
	} /* For(;;) */
Done:
	/* A stacked callee completing lands here too (its result is already in
	 * sState.pResult — the caller's operand slot); Unwind's first iteration
	 * bottoms out identically for the record-less case. */
	rc = SXRET_OK;
	goto Unwind;
Suspend:
	rc = PH7_SUSPEND;
	if( pCallTop != 0 ){
		/* BYTECODE stage 4: deep Fiber::suspend() — park the record segment
		 * instead of the lossy unwind. pc/nTos of the innermost activation were
		 * already saved into the ctx by VmSuspendCtx; capture the rest (the
		 * record chain, the innermost activation, the suspend-time top frame)
		 * so resume re-enters HERE, inside the innermost callee, like php. The
		 * records / frames / operand stacks stay alive — nothing is freed. Only
		 * fibers reach this (generators yield only at their body level, pCallTop
		 * == 0); a suspend inside a C->PHP callback was already rejected with a
		 * FiberError before it could arrive here. */
		VmParkedSegment *pSeg = (VmParkedSegment *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(VmParkedSegment));
		if( pSeg == 0 ){
			/* OOM on the park allocation. VmSuspendCtx already wrote the INNERMOST
			 * pc/nTos into the ctx, so the lossy body-level fallback would resume
			 * the callee's pc against the body stack — silent corruption, exactly
			 * what stage 4 removed. Take the non-catchable OOM fatal instead (the
			 * the convention shared with the stage-2 record-alloc OOM site). */
			PH7_VmMemoryError(&(*pVm));
			rc = PH7_ABORT;
			goto Unwind;
		}
		sState.pTos = pTos; /* innermost live top (args already popped at the CALL) */
		sState.pHigh = ( pHigh > pTos ) ? pHigh : pTos;
		pSeg->sState = sState;
		pSeg->pCallTop = pCallTop;
		pSeg->pTopFrame = pVm->pFrame;
		pSeg->nOldExcBase = pVm->pActiveCtx ? pVm->pActiveCtx->nExceptionBase : 0;
		pSeg->nOldFinBase = pVm->pActiveCtx ? pVm->pActiveCtx->nFinallyBase : 0;
		{
			VmCallFrame *pRec;
			pSeg->nRecords = 0;
			for( pRec = pCallTop; pRec; pRec = pRec->pPrev ){
				pSeg->nRecords++;
			}
		}
		pVm->pActiveCtx->pParkedSegment = (void *)pSeg;
		/* Return straight to VmStartCtx/VmResumeCtx without touching the records. */
		SySetRelease(&aArg);
		return PH7_SUSPEND;
	}
	goto Unwind;
Abort:
	rc = PH7_ABORT;
	goto Unwind;
Exception:
	rc = PH7_EXCEPTION;
	goto Unwind;
Unwind:
	/* BYTECODE stage 2: unwind this invocation's call records. Each iteration
	 * finishes the top record exactly as the old per-level native return did:
	 * for ABORT/EXCEPTION, first run what the popped activation's own
	 * Abort/Exception label used to do (clear its pending return, release its
	 * operands — a stacked activation never has bReturnPropagates set), then
	 * VmCallFinish routes in the restored caller (an in-place catch there
	 * resumes dispatch; otherwise keep popping). SUSPEND pops with no cleanup —
	 * VmCallFinish re-saves the ctx per level ("last wins"), byte-compatible
	 * with the pre-stage-2 lossy deep-suspend (stage 4 replaces this).
	 * At the bottom, VmExecFinalize hands the status to the native caller. */
	for(;;){
		if( rc == PH7_ABORT || rc == PH7_EXCEPTION ){
			/* Drop any pending hook-RMW write-backs this activation armed — its
			 * statement is abandoned (only the innermost activation at throw time
			 * can own entries: the armed window spans exactly one instruction, so
			 * no OP_CALL record ever intervenes). */
			while( SySetUsed(&pVm->aHookRmw) > 0
			 && ((VmHookRmw *)SySetPeek(&pVm->aHookRmw))->pOwnerStack == (void *)pStack ){
				VmHookRmwDropTop(&(*pVm));
			}
		}
		if( pCallTop == 0 ){
			return VmExecFinalize(&(*pVm),&sState,&aArg,pTos,rc);
		}
		if( rc == PH7_ABORT || rc == PH7_EXCEPTION ){
			VmClearFramePending(sState.pEntryFrame);
			while( pTos >= pStack ){
				PH7_MemObjRelease(pTos);
				pTos--;
			}
		}
		if( rc != PH7_SUSPEND ){
			/* The finishing callee's own leaked finally actions must not survive
			 * into the caller (whose next OP_END_FINALLY would mis-pop them). */
			VmUnwindDiscardFinally(&(*pVm),sState.nFinallyActBase);
		}
		{
			VmCallFrame *pRec = pCallTop;
			/* What the finishing callee ever touched of its own operand stack. The
			 * live top is in it too: an op handler that pushed and then threw hands
			 * control to the drain above without another instruction fetch, so pTos
			 * can be above the last sampled watermark. VmCallFinish's recycle sweeps
			 * exactly this much and leaves the rest of the buffer alone. */
			if( pTos > pHigh ){
				pHigh = pTos;
			}
			pRec->sCall.nLiveTos = (pHigh >= pStack) ? (sxu32)(pHigh - pStack) + 1 : 0;
			sState = pRec->sCaller;
			rc = VmCallFinish(&(*pVm),&sState,&pRec->sCall,rc);
			pCallTop = pRec->pPrev;
			pRec->pPrev = (VmCallFrame *)pVm->pIdleCallFrames;
			pVm->pIdleCallFrames = (void *)pRec;
			aInstr = sState.aInstr;
			pStack = sState.pStack;
			pTos = sState.pTos;
			pHigh = sState.pHigh;
			pc = sState.pc;
		}
		if( rc == PH7_OK ){
			pc++; /* the loop-bottom increment this OP_CALL missed */
			goto VmLoopFetch;
		}
	}
}
