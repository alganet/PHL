/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
/*
 * Output buffering, php's model.
 *
 * A buffer holds the RAW bytes written into it and its handler runs on the way
 * OUT — at a flush, a clean, or when the buffer is removed — not on the way in.
 * The engine used to filter at WRITE time, which is a different program in four
 * visible ways: ob_get_contents() answered filtered text php answers raw,
 * a handler saw one call per echo instead of one per operation, the `$phase`
 * argument that tells it WHICH operation was always 0, and $chunk_size (which
 * only means anything to a write-out) was declared and never read.
 *
 * VmObPerform() is that operation: it takes the raw bytes out of the buffer, runs
 * the handler over them once with the phase php would pass, and hands the answer
 * to VmObDeliver(), which is the buffer BELOW or the real output.
 */
static void VmObRestore(ph7_vm *pVm,VmObEntry *pEntry);
static sxi32 VmObDeliver(ph7_vm *pVm,sxu32 nIdx,const void *pData,sxu32 nLen);
static sxi32 VmObSink(ph7_vm *pVm,sxi32 iIdx,const void *pData,sxu32 nLen);
static ph7_int64 VmObInitSize(VmObEntry *pEntry);
static void VmObGrow(VmObEntry *pEntry,sxu32 nIncoming);
static void VmObDeprecateOutput(ph7_vm *pVm,VmObEntry *pEntry);
/* The shutdown flush's caller: php names it, with no function behind it. */
static SyString sObShutdown = { "PHP Request Shutdown", sizeof("PHP Request Shutdown")-1 };
/*
 * TRUE while an output handler's own body is running.
 *
 * php discards everything a handler prints and refuses every ob call that would
 * mutate the stack under it. The test is not merely "a handler is running": when
 * the handler THROWS, this engine runs the enclosing catch IN PLACE, before the
 * dispatch call returns — and that catch is ordinary code in the frame that
 * called ob_flush(), so what IT prints belongs in the buffer and the ob calls it
 * makes are allowed. Comparing the running frame against the one that entered
 * the handler tells the two apart.
 */
static int VmObInHandler(ph7_vm *pVm)
{
	VmFrame *pCur;
	if( pVm->nObDepth < 1 ){
		return 0;
	}
	if( (pVm->pFrame->iFlags & VM_FRAME_EXCEPTION) == 0 ){
		/* The handler's own body — a php function running in its own frame, or a C
		 * builtin handler running in the caller's, which pushes none at all. */
		return 1;
	}
	/* A CATCH body, which runs in an exception frame. This engine runs the catch
	 * for a throw inside the handler IN PLACE, before the dispatch call returns, so
	 * a catch is only "inside the handler" when it belongs to a frame BELOW the one
	 * that entered it — the handler catching its own throw. A catch in that frame,
	 * or in any frame above it, is ordinary code: what it prints belongs in the
	 * buffer and the ob calls it makes are allowed. */
	pCur = VmSkipExceptionFrames(pVm->pFrame);
	if( pCur == pVm->pObFrame ){
		return 0;
	}
	while( pCur ){
		if( pCur == pVm->pObFrame ){
			return 1;
		}
		pCur = pCur->pParent;
	}
	return 0;
}
/*
 * How many buffers the ob functions can SEE right now. php truncates the stack at
 * the buffer whose handler is running: from inside one, ob_get_level() answers
 * that buffer's level and ob_get_contents() its bytes, not those of whatever was
 * stacked on top of it (reachable when a chunked buffer writes out while an inner
 * buffer is open).
 */
static sxu32 VmObVisible(ph7_vm *pVm)
{
	sxu32 nUsed = SySetUsed(&pVm->aOB);
	if( VmObInHandler(pVm) && pVm->nObActive > 0 && pVm->nObActive < nUsed ){
		return pVm->nObActive;
	}
	return nUsed;
}
static sxi32 VmObPerform(ph7_vm *pVm,sxu32 nIdx,int iOp,SyBlob *pRaw,ph7_class_instance **ppExc);
static sxi32 VmObRethrow(ph7_vm *pVm,ph7_class_instance *pExc,sxi32 rc);
/*
 * Perform one output-buffer operation on the buffer at index nIdx.
 *
 *   iOp   one of PH7_OB_WRITE / PH7_OB_FLUSH / PH7_OB_CLEAN, optionally with
 *         PH7_OB_FINAL (the buffer is going away). PH7_OB_START is added here
 *         while the handler has not run yet, exactly as php does.
 *   pRaw  when non-NULL, receives a copy of the buffer as it was BEFORE the
 *         handler ran — ob_get_clean()/ob_get_flush() answer that, not the
 *         handler's output.
 *   ppExc when non-NULL, receives the exception the handler threw (one
 *         reference) instead of having it raised here: a door that removes the
 *         buffer raises it after the removal (VmObRethrow), as php's pending
 *         exception surfaces only once the whole operation is over.
 *
 * The buffer is left empty; removing it is the caller's job. A CLEAN still runs
 * the handler (php gives it the chance to reset its own state) and then throws
 * the answer away.
 */
static sxi32 VmObPerform(ph7_vm *pVm,sxu32 nIdx,int iOp,SyBlob *pRaw,ph7_class_instance **ppExc)
{
	VmObEntry *pEntry = (VmObEntry *)SySetAt(&pVm->aOB,nIdx);
	ph7_class_instance *pExc = 0;
	SyBlob sData;
	sxi32 rc = PH7_OK;
	sxu32 nRawLen;
	int bDrop = 0;
	if( ppExc ){
		*ppExc = 0;
	}
	if( pEntry == 0 ){
		return PH7_OK;
	}
	/* Take the bytes OUT of the entry before anything else runs: the handler is
	 * php code, and php code reaching back into the buffer stack reallocates it —
	 * every pointer into the set, this entry's own blob included, dies with it. */
	SyBlobInit(&sData,&pVm->sAllocator);
	if( SyBlobLength(&pEntry->sOB) > 0 ){
		SyBlobDup(&pEntry->sOB,&sData);
		if( pRaw ){
			SyBlobDup(&pEntry->sOB,pRaw);
		}
	}
	nRawLen = SyBlobLength(&sData);
	if( pEntry->xNative ){
		/* An internal handler: C, so nothing it does can reach the buffer stack;
		 * its answer replaces the bytes, and php counts it started and processed
		 * from the first operation on. */
		SyBlob sOut;
		int iPhase = iOp | ((pEntry->iFlags & PH7_OB_STARTED) ? 0 : PH7_OB_START);
		SyBlobInit(&sOut,&pVm->sAllocator);
		pEntry->xNative(&(*pVm),(const char *)SyBlobData(&sData),SyBlobLength(&sData),iPhase,&sOut);
		pEntry = (VmObEntry *)SySetAt(&pVm->aOB,nIdx);
		if( pEntry ){
			pEntry->iFlags |= PH7_OB_STARTED | PH7_OB_PROCESSED;
		}
		SyBlobReset(&sData);
		if( SyBlobLength(&sOut) > 0 ){
			SyBlobAppend(&sData,SyBlobData(&sOut),SyBlobLength(&sOut));
		}
		SyBlobRelease(&sOut);
	}else if( !ph7_value_is_callable(&pEntry->sCallback) ){
		/* No handler: php's internal one, which "runs" for every operation and is
		 * always taken to have produced its output. ob_get_status() reports both
		 * bits from the first operation on, empty buffer included. */
		pEntry->iFlags |= PH7_OB_STARTED | PH7_OB_PROCESSED;
	}
	if( ph7_value_is_callable(&pEntry->sCallback)
		&& (pEntry->iFlags & PH7_OB_DISABLED) == 0 ){
		ph7_value sArg,sPhase,sResult,*apArg[2];
		int iPhase = iOp | ((pEntry->iFlags & PH7_OB_STARTED) ? 0 : PH7_OB_START);
		int bRefused = 0;
		ph7_value sCallback;
		sxi32 rcCall;
		/* The callback is copied out for the same reason the bytes are. */
		PH7_MemObjInit(pVm,&sCallback);
		PH7_MemObjStore(&pEntry->sCallback,&sCallback);
		/* Marked failed for the DURATION of the call, and cleared again when it comes
		 * back with an answer. A disabled buffer is transparent, and that is exactly
		 * what this buffer is while its handler runs: whatever the in-place catch for
		 * a throwing handler prints belongs to the level BELOW, which is where php —
		 * whose catch runs after the operation finished — puts it too. */
		pEntry->iFlags |= PH7_OB_DISABLED;
		PH7_MemObjInitFromString(pVm,&sArg,0);
		PH7_MemObjStringAppend(&sArg,(const char *)SyBlobData(&sData),SyBlobLength(&sData));
		/* php calls the handler as ($buffer, int $phase) — a handler declaring
		 * both as required must not trip the arity check. */
		PH7_MemObjInitFromInt(pVm,&sPhase,iPhase);
		apArg[0] = &sArg;
		apArg[1] = &sPhase;
		PH7_MemObjInit(pVm,&sResult);
		/* What the handler prints lands back in this buffer, after the bytes it was
		 * handed (VmObConsumer): an answer discards it, a failure sends it on. It
		 * may not open a buffer of its own.
		 * Through the callback dispatcher, not PH7_VmCallUserFunction: php builds
		 * both arguments itself and passes them BY VALUE, so a handler declaring
		 * `&$buffer` gets php's warning and a copy rather than the fatal a direct
		 * call raises. Behind a throw fence: php's exception stays PENDING until
		 * the operation is over, so the caller's catch must not run in place
		 * ahead of the bytes this failure still delivers. */
		{
			VmFrame *pSaveFrame = pVm->pObFrame;
			sxu32 nSaveActive = pVm->nObActive;
			int bSaveRefused = pVm->bObRefused;
			sxi32 nBrcIn = pVm->nBoundaryRc;
			sxu32 nFenceIn = pVm->nThrowFence;
			ph7_class_instance *pExcIn = pVm->pFencedExc;
			pVm->pObFrame = pVm->pFrame;
			pVm->nObActive = nIdx + 1;
			pVm->bObRefused = 0;
			pVm->pFencedExc = 0;
			pVm->nThrowFence = SySetUsed(&pVm->aException) + 1;
			pVm->nObDepth++;
			/* The end-of-request flush is made with no PHP frame under it: an
			 * internal function used as the handler is php's `[internal function]`,
			 * and what it raises is `in [no active file]:0` */
			pVm->bNoActiveFile = pVm->pCalleeName == &sObShutdown;
			rcCall = PH7_VmCallCallbackByValue(pVm,&sCallback,2,apArg,&sResult,0);
			pVm->bNoActiveFile = 0;
			pVm->nObDepth--;
			pVm->nThrowFence = nFenceIn;
			pExc = pVm->pFencedExc;
			pVm->pFencedExc = pExcIn;
			if( pExc ){
				if( pVm->nBoundaryRc == PH7_ABORT && nBrcIn != PH7_ABORT ){
					PH7_ClassInstanceUnref(pExc);
					pExc = 0;
				}else{
					pVm->nBoundaryRc = nBrcIn; /* nothing was caught in place yet */
				}
			}
			if( pExc && pVm->pCalleeName == &sObShutdown ){
				/* With no frame left to throw into, php's throw is fatal right
				 * there and the request bails out: nothing more is delivered. */
				bDrop = 1;
			}
			bRefused = pVm->bObRefused;
			pVm->bObRefused = bSaveRefused;
			pVm->nObActive = nSaveActive;
			pVm->pObFrame = pSaveFrame;
		}
		/* php code ran: the slot may have moved, or gone. */
		pEntry = (VmObEntry *)SySetAt(&pVm->aOB,nIdx);
		if( pEntry ){
			/* Set AFTER the call: php's own STARTED is not visible to the first
			 * invocation, only to the ones that follow it. */
			pEntry->iFlags |= PH7_OB_STARTED;
		}
		if( pEntry && (pEntry->iFlags & PH7_OB_PRODUCED) && !PH7_CALLBACK_UNWOUND(rcCall) && pExc == 0 ){
			/* php 8.4: the handler printed, and answered. Raised while
			 * the buffer is still disabled, so the diagnostic's own display lands
			 * in the level below -- and, the handler still counting as running,
			 * marks THAT buffer in turn. A handler that threw or exited is not
			 * deprecated. */
			pEntry->iFlags &= ~PH7_OB_PRODUCED;
			VmObDeprecateOutput(pVm,pEntry);
			pEntry = (VmObEntry *)SySetAt(&pVm->aOB,nIdx);
		}
		if( PH7_CALLBACK_UNWOUND(rcCall) || pExc
			|| (ph7_value_is_bool(&sResult) && !ph7_value_to_bool(&sResult)) ){
			/* php's two FAILURE shapes — the handler answered FALSE, or it threw
			 * (or exited) and never answered at all. Both send the ORIGINAL bytes,
			 * so `sData` keeps them, and both leave the handler
			 * DISABLED: it is not called again (which is what keeps a throwing
			 * handler from throwing a second time out of the shutdown flush) and the
			 * buffer stops buffering. What the handler printed goes on with them. */
			if( pEntry && SyBlobLength(&pEntry->sOB) > nRawLen ){
				SyBlobAppend(&sData,(const char *)SyBlobData(&pEntry->sOB) + nRawLen,
					SyBlobLength(&pEntry->sOB) - nRawLen);
			}
		}else if( ph7_value_is_bool(&sResult) ){
			/* TRUE: "no data" — the operation produces nothing at all, and php
			 * counts that as the handler having processed the buffer. */
			if( pEntry ){
				pEntry->iFlags &= ~PH7_OB_DISABLED;
				pEntry->iFlags |= PH7_OB_PROCESSED;
			}
			SyBlobReset(&sData);
		}else{
			/* Anything else is cast to a string, NULL included — php's own
			 * user-visible conversion, so an ARRAY comes out as "Array" and an
			 * object with no __toString() throws. php converts while the handler
			 * still counts as running and its buffer still takes output, so what
			 * the conversion prints -- the warning's display, a user error
			 * handler's echo -- lands in this buffer and goes with it (error_get_last()
			 * still has the warning). A throw is held back like the handler's own:
			 * the operation delivers nothing and finishes, then it is raised. */
			const char *zOut;
			int nOut;
			sxi32 rcConv;
			sxi32 nBrcIn = pVm->nBoundaryRc;
			sxu32 nFenceIn = pVm->nThrowFence;
			ph7_class_instance *pExcIn = pVm->pFencedExc;
			if( pEntry ){
				pEntry->iFlags &= ~PH7_OB_DISABLED;
			}
			pVm->pFencedExc = 0;
			pVm->nThrowFence = SySetUsed(&pVm->aException) + 1;
			rcConv = PH7_MemObjToStringUV(&sResult);
			pVm->nThrowFence = nFenceIn;
			pExc = pVm->pFencedExc;
			pVm->pFencedExc = pExcIn;
			if( pExc ){
				if( pVm->nBoundaryRc == PH7_ABORT && nBrcIn != PH7_ABORT ){
					PH7_ClassInstanceUnref(pExc);
					pExc = 0;
				}else{
					pVm->nBoundaryRc = nBrcIn;
				}
				if( pExc && pVm->pCalleeName == &sObShutdown ){
					bDrop = 1;
				}
			}else if( rcConv == PH7_ABORT || rcConv == SXERR_ABORT ){
				rcCall = PH7_ABORT;   /* an exit() inside __toString() */
			}
			SyBlobReset(&sData);
			if( rcConv == SXRET_OK && pExc == 0 ){
				zOut = ph7_value_to_string(&sResult,&nOut);
				if( nOut > 0 ){
					SyBlobAppend(&sData,zOut,(sxu32)nOut);
				}
			}
			/* php code may have run (__toString(), an error handler) */
			pEntry = (VmObEntry *)SySetAt(&pVm->aOB,nIdx);
			if( pEntry ){
				pEntry->iFlags &= ~PH7_OB_DISABLED;
				pEntry->iFlags |= PH7_OB_PROCESSED;
			}
		}
		PH7_MemObjRelease(&sArg);
		PH7_MemObjRelease(&sPhase);
		PH7_MemObjRelease(&sResult);
		PH7_MemObjRelease(&sCallback);
		/* A throw or an exit() inside the handler is the CALLER's to act on: the
		 * enclosing catch runs, or the program ends. */
		if( PH7_CALLBACK_UNWOUND(rcCall) ){
			rc = rcCall;
		}
		/* An ob call the handler was not allowed to make ends the request, and php
		 * delivers nothing more. An ordinary exit() from inside one is NOT that:
		 * php still sends what the buffer held. */
		if( bRefused ){
			bDrop = 1;
		}
	}
	/* The buffer is empty now: what the operation took, and what the handler
	 * printed after it, went with the answer or with the failure. Re-resolved
	 * because php code may have moved the set. */
	pEntry = (VmObEntry *)SySetAt(&pVm->aOB,nIdx);
	if( pEntry ){
		SyBlobReset(&pEntry->sOB);
	}
	if( (iOp & PH7_OB_CLEAN) == 0 && SyBlobLength(&sData) > 0 && !bDrop ){
		sxi32 rcOut = VmObDeliver(pVm,nIdx,SyBlobData(&sData),SyBlobLength(&sData));
		if( rc == PH7_OK ){
			rc = rcOut;
		}
	}
	SyBlobRelease(&sData);
	if( ppExc ){
		*ppExc = pExc;
		return rc;
	}
	return VmObRethrow(pVm,pExc,rc);
}
/*
 * Raise the exception a handler threw (VmObPerform held it back), consuming the
 * reference; rc passes through when there is none.
 */
static sxi32 VmObRethrow(ph7_vm *pVm,ph7_class_instance *pExc,sxi32 rc)
{
	VmFrame *pFrame;
	if( pExc == 0 ){
		return rc;
	}
	pFrame = pVm->pFrame;
	if( pFrame ){
		pFrame = VmSkipExceptionFrames(pFrame);
		pFrame->iFlags |= VM_FRAME_THROW;
	}
	rc = VmThrowException(&(*pVm),pExc);
	PH7_ClassInstanceUnref(pExc);
	rc = rc == SXERR_ABORT ? PH7_ABORT : PH7_EXCEPTION;
	/* The callers with no status channel (an echo that filled a chunked buffer)
	 * have it routed at the next fetch, as the dispatcher would have. */
	VmBoundaryPark(&(*pVm),rc);
	return rc;
}
/*
 * Hand nLen bytes to the buffer at index iIdx, or to whatever is under it.
 *
 * php's stack is a stack — a nested flush lands in the enclosing buffer, not on
 * stdout — and a DISABLED buffer is transparent: once a handler has failed php
 * stops buffering through it (the level is still there and still counts, but
 * everything written to it passes straight down), which is why the catch that
 * follows a throwing handler prints immediately and ob_get_contents() answers "".
 */
static sxi32 VmObSink(ph7_vm *pVm,sxi32 iIdx,const void *pData,sxu32 nLen)
{
	sxi32 rc;
	while( iIdx >= 0 ){
		VmObEntry *pEntry = (VmObEntry *)SySetAt(&pVm->aOB,(sxu32)iIdx);
		if( pEntry == 0 ){
			break; /* the buffer went away underneath: fall through to the output */
		}
		if( (pEntry->iFlags & PH7_OB_DISABLED) == 0 ){
			if( pVm->bObRaising && nLen > 0 ){
				pEntry->iFlags |= PH7_OB_PRODUCED;
			}
			VmObGrow(pEntry,nLen);
			SyBlobAppend(&pEntry->sOB,pData,nLen);
			/* A buffer with a chunk size writes out as soon as it holds one. */
			if( pEntry->nChunk > 0 && SyBlobLength(&pEntry->sOB) >= pEntry->nChunk ){
				return VmObPerform(pVm,(sxu32)iIdx,PH7_OB_WRITE,0,0);
			}
			return PH7_OK;
		}
		iIdx--;
	}
	/* Call the VM output consumer */
	if( nLen > 0 ){
		PH7_VmOutputReached(pVm,pVm->sVmConsumer.xDef);
	}
	rc = pVm->sVmConsumer.xDef(pData,(unsigned int)nLen,pVm->sVmConsumer.pDefData);
	/* Increment VM output counter */
	pVm->nOutputLen += nLen;
	if( rc != PH7_ABORT ){
		rc = PH7_OK;
	}
	return rc;
}
/*
 * Deliver what is leaving the buffer at nIdx to whatever is under it.
 */
static sxi32 VmObDeliver(ph7_vm *pVm,sxu32 nIdx,const void *pData,sxu32 nLen)
{
	return VmObSink(pVm,(sxi32)nIdx - 1,pData,nLen);
}
/*
 * Output Buffer(OB) default VM consumer routine.All VM output is now redirected
 * to a stackable internal buffer,until the user call [ob_get_clean(),ob_end_clean(),...].
 * Refer to the implementation of [ob_start()] for more information.
 */
PH7_PRIVATE int VmObConsumer(const void *pData,unsigned int nDataLen,void *pUserData)
{
	ph7_vm *pVm = (ph7_vm *)pUserData;
	sxu32 nUsed = SySetUsed(&pVm->aOB);
	if( nUsed < 1 ){
		/* CAN'T HAPPEN */
		return PH7_OK;
	}
	if( VmObInHandler(pVm) ){
		/* Inside a handler: php stores it in the topmost buffer still taking
		 * bytes (the running one counts: it is disabled here only for the
		 * duration of its call), with no write-out, remembers that something
		 * was written there, and deprecates the handler for it afterwards. In
		 * the running buffer it sits after the bytes the handler was handed. */
		if( nDataLen > 0 ){
			sxi32 i;
			for( i = (sxi32)nUsed - 1 ; i >= 0 ; i-- ){
				VmObEntry *pEntry = (VmObEntry *)SySetAt(&pVm->aOB,(sxu32)i);
				if( (pEntry->iFlags & PH7_OB_DISABLED) == 0 || (sxu32)i + 1 == pVm->nObActive ){
					pEntry->iFlags |= PH7_OB_PRODUCED;
					VmObGrow(pEntry,nDataLen);
					SyBlobAppend(&pEntry->sOB,pData,nDataLen);
					break;
				}
			}
		}
		return PH7_OK;
	}
	return VmObSink(pVm,(sxi32)nUsed - 1,pData,nDataLen);
}
/*
 * Pop the topmost buffer and release it, restoring the default consumer when the
 * stack empties out.
 */
static void VmObPop(ph7_vm *pVm)
{
	VmObEntry *pEntry = (VmObEntry *)SySetPop(&pVm->aOB);
	if( pEntry ){
		VmObRestore(pVm,pEntry);
	}
}
/*
 * Restore the default consumer.
 * Refer to the implementation of [ob_end_clean()] for more
 * information.
 */
static void VmObRestore(ph7_vm *pVm,VmObEntry *pEntry)
{
	ph7_output_consumer *pCons = &pVm->sVmConsumer;
	if( SySetUsed(&pVm->aOB) < 1 ){
		/* No more stackable OB */
		pCons->xConsumer = pCons->xDef;
		pCons->pUserData = pCons->pDefData;
	}
	/* Release OB data */
	PH7_MemObjRelease(&pEntry->sCallback);
	SyBlobRelease(&pEntry->sOB);
}
/*
 * Whether a callback's internal caller is the end-of-request flush. That one is no
 * function: php's trace shows the handler it runs as `[internal function]` and gives
 * the flush no frame of its own.
 */
PH7_PRIVATE int PH7_VmObIsShutdownCaller(const SyString *pName)
{
	return pName == &sObShutdown;
}
/*
 * php ends and FLUSHES every still-open buffer at shutdown — innermost first, so
 * an inner handler's answer is what the outer one is handed. A script that never
 * called ob_end_flush() (PHPUnit, which buffers its summary and then exit()s with
 * a non-zero status) would otherwise lose that output entirely.
 */
PH7_PRIVATE void PH7_VmObFlushAll(ph7_vm *pVm)
{
	SyString *pSaveCallee = pVm->pCalleeName;
	if( pVm->bObDeactivated ){
		/* (deactivated output runs no handler: the buffers are just dropped) */
		while( SySetUsed(&pVm->aOB) > 0 ){
			VmObPop(pVm);
		}
		pVm->nObDepth = 0;
		return;
	}
	pVm->pCalleeName = &sObShutdown;
	while( SySetUsed(&pVm->aOB) > 0 ){
		ph7_class_instance *pExc;
		VmObPerform(pVm,SySetUsed(&pVm->aOB) - 1,PH7_OB_FINAL,0,&pExc);
		VmObPop(pVm);
		if( pExc ){
			/* A handler threw: php reports it fatal and bails out of the flush,
			 * discarding every buffer still open without running its handler. A
			 * display of the report meant for the OUTPUT is written nowhere: php's
			 * output stack still counts the handler as running. The log copy, and a
			 * display sent to stderr, go out as usual. */
			pVm->bFatalNoDisplay = 1;
			VmObRethrow(pVm,pExc,PH7_OK);
			pVm->bFatalNoDisplay = 0;
			while( SySetUsed(&pVm->aOB) > 0 ){
				VmObPop(pVm);
			}
		}
	}
	pVm->pCalleeName = pSaveCallee;
	pVm->nObDepth = 0;
}
/* Is an output handler running (php's php_output_handler_hook GET_FLAGS succeeding)? */
PH7_PRIVATE int PH7_VmObInHandler(ph7_vm *pVm)
{
	return VmObInHandler(pVm);
}
/*
 * php refuses every ob call that MUTATES the stack while a handler is running —
 * the handler IS an operation on that stack, so cleaning, flushing, removing or
 * pushing under it has nowhere sane to land. The read-only members
 * (ob_get_contents/ob_get_length/ob_get_level/ob_list_handlers) are allowed and
 * still answer for the buffer being processed.
 *
 * Returns TRUE when the call was refused; the caller returns PH7_ABORT.
 */
static int VmObRefuseInHandler(ph7_context *pCtx)
{
	ph7_vm *pVm = pCtx->pVm;
	if( !VmObInHandler(pVm) ){
		return 0;
	}
	/* php deactivates output first (php_output_lock_error), so its fatal --
	 * an E_ERROR, with the trace -- reaches the client rather than the buffer
	 * whose handler is running, and no handler runs again after it. */
	pVm->bObDeactivated = 1;
	pVm->sVmConsumer.xConsumer = pVm->sVmConsumer.xDef;
	pVm->sVmConsumer.pUserData = pVm->sVmConsumer.pDefData;
	PH7_VmFatalError(pVm,"%s(): Cannot use output buffering in output buffering display handlers",
		ph7_function_name(pCtx));
	ph7_result_bool(pCtx,0);
	PH7_VmFatalHalt(pVm);
	pVm->bObRefused = 1;
	return 1;
}
/*
 * php_output_start_default() from a C builtin that renders its answer through
 * the output layer (php_strip_whitespace(), highlight_*($x, true)): from inside
 * an output handler php refuses it like ob_start(). Answers TRUE when refused;
 * the caller returns PH7_ABORT.
 */
PH7_PRIVATE int PH7_VmObRefuseCapture(ph7_context *pCtx)
{
	return VmObRefuseInHandler(pCtx);
}
/*
 * php's name for one buffer's handler: the callable's own display name (a plain
 * function name, `Class::method`, `{closure:file:line}`) or, with no handler at
 * all, the literal "default output handler". It reaches ob_list_handlers(),
 * ob_get_status() and the refusal notices below — where PHL used to answer
 * "Class Method" for every array callback and "default output handler" for every
 * CLOSURE, so a closure handler was indistinguishable from none.
 */
static void VmObHandlerName(ph7_vm *pVm,VmObEntry *pEntry,SyBlob *pOut)
{
	if( pEntry->zNativeName ){
		SyBlobAppend(pOut,pEntry->zNativeName,(sxu32)SyStrlen(pEntry->zNativeName));
		return;
	}
	if( ph7_value_is_callable(&pEntry->sCallback) ){
		PH7_VmCallableName(pVm,&pEntry->sCallback,pOut);
		if( SyBlobLength(pOut) > 0 ){
			return;
		}
	}
	SyBlobAppend(pOut,"default output handler",sizeof("default output handler")-1);
}
/*
 * TRUE when the running builtin is not the innermost function: it called back
 * into php code (`array_map('g', ...)`), and php names `g` for what g's echo does.
 * pCalleeName is restored only when the builtin RETURNS, so the frame entered on
 * its behalf is what tells the two apart.
 */
static int VmObCalleeIsBelow(ph7_vm *pVm)
{
	VmFrame *pFrame = pVm->pFrame ? VmSkipExceptionFrames(pVm->pFrame) : 0;
	return pFrame && pFrame->pParent && (pFrame->iFlags & VM_FRAME_NATIVE_CALLER)
		&& pFrame->pNativeCaller == pVm->pCalleeName;
}
/*
 * php's "Producing output from user output handler %s is deprecated", qualified
 * the way php_error_docref() qualifies it: by the function running when the
 * handler was invoked -- the ob_* member, the function whose echo filled a
 * chunked buffer ("main" at the top level), or "PHP Request Shutdown" for the
 * shutdown flush, which names itself through pCalleeName.
 */
static void VmObDeprecateOutput(ph7_vm *pVm,VmObEntry *pEntry)
{
	SyBlob sName,sWho,sMsg;
	SyString sFunc;
	int bSave = pVm->bObRaising;
	int bShutdown = pVm->pCalleeName == &sObShutdown;
	sxu8 bSaveNoLoc = pVm->bNoFrameLoc;
	SyBlobInit(&sName,&pVm->sAllocator);
	SyBlobInit(&sWho,&pVm->sAllocator);
	SyBlobInit(&sMsg,&pVm->sAllocator);
	VmObHandlerName(pVm,pEntry,&sName);
	if( bShutdown ){
		/* No function and no frame: php words the caller itself, with no "()",
		 * and reports it "in Unknown on line 0". */
		SyBlobAppend(&sMsg,"PHP Request Shutdown: ",sizeof("PHP Request Shutdown: ")-1);
		SyStringInitFromBuf(&sFunc,"",0);
		pVm->bNoFrameLoc = 1;
	}else if( pVm->pCalleeName && pVm->pCalleeName->nByte > 0 && !VmObCalleeIsBelow(pVm) ){
		SyStringInitFromBuf(&sFunc,pVm->pCalleeName->zString,pVm->pCalleeName->nByte);
	}else{
		PH7_VmActiveFuncName(pVm,&sWho);
		SyStringInitFromBuf(&sFunc,SyBlobData(&sWho),SyStrlen((const char *)SyBlobData(&sWho)));
	}
	SyBlobFormat(&sMsg,"Producing output from user output handler %.*s is deprecated",
		(int)SyBlobLength(&sName),(const char *)SyBlobData(&sName));
	SyBlobNullAppend(&sMsg);
	pVm->bObRaising = 1;
	PH7_VmThrowError(pVm,&sFunc,E_DEPRECATED,(const char *)SyBlobData(&sMsg));
	pVm->bObRaising = bSave;
	pVm->bNoFrameLoc = bSaveNoLoc;
	SyBlobRelease(&sMsg);
	SyBlobRelease(&sWho);
	SyBlobRelease(&sName);
}
/*
 * Copy one buffer's bytes out. Anything that can run php code — a notice reaching
 * a user error handler included — may realloc the buffer stack, so nothing holds
 * a VmObEntry pointer across it.
 */
static void VmObSnapshot(ph7_vm *pVm,sxu32 nIdx,SyBlob *pOut)
{
	VmObEntry *pEntry = (VmObEntry *)SySetAt(&pVm->aOB,nIdx);
	if( pEntry && SyBlobLength(&pEntry->sOB) > 0 ){
		SyBlobAppend(pOut,SyBlobData(&pEntry->sOB),SyBlobLength(&pEntry->sOB));
	}
}
/*
 * ob_start()'s $flags decide what may be done to the buffer afterwards, and every
 * member tests its own bit before it touches anything: CLEANABLE for ob_clean(),
 * FLUSHABLE for ob_flush(), REMOVABLE for the four that take the buffer away. A
 * refused operation does NOT run the handler and leaves the buffer exactly as it
 * was. The argument was declared in `aBuiltinSig[]` and read by nothing, so a
 * buffer opened as un-removable — the standard way a framework pins its own
 * output layer in place — could be torn out by any library that called
 * ob_end_clean().
 *
 * `zWhat` is php's verb for this member ("delete"/"flush"/"discard"/"send").
 * Returns TRUE when the operation may proceed.
 */
static int VmObAllows(ph7_context *pCtx,sxu32 nIdx,int iNeed,const char *zWhat)
{
	ph7_vm *pVm = pCtx->pVm;
	VmObEntry *pEntry = (VmObEntry *)SySetAt(&pVm->aOB,nIdx);
	SyBlob sName;
	if( pEntry == 0 || (pEntry->iFlags & iNeed) != 0 ){
		return 1;
	}
	SyBlobInit(&sName,&pVm->sAllocator);
	VmObHandlerName(pVm,pEntry,&sName);
	ph7_context_throw_error_format(pCtx,PH7_CTX_NOTICE,
		"Failed to %s buffer of %.*s (%u)",zWhat,
		(int)SyBlobLength(&sName),(const char *)SyBlobData(&sName),nIdx);
	SyBlobRelease(&sName);
	return 0;
}
/*
 * bool ob_clean(void)
 *  This function discards the contents of the output buffer.
 *  This function does not destroy the output buffer like ob_end_clean() does.
 * Parameter
 *  None
 * Return
 *  TRUE on success, FALSE (with a notice) when no buffer is active. This used to
 *  return NOTHING, so `if (!ob_clean())` fired on the successful call.
 */
PH7_PRIVATE int vm_builtin_ob_clean(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	sxu32 nUsed = SySetUsed(&pVm->aOB);
	sxi32 rc;
	SXUNUSED(nArg); /* cc warning */
	SXUNUSED(apArg);
	if( VmObRefuseInHandler(pCtx) ){
		return PH7_ABORT;
	}
	if( nUsed < 1 ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_NOTICE,
			"Failed to delete buffer. No buffer to delete");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( !VmObAllows(pCtx,nUsed - 1,PH7_OB_CLEANABLE,"delete") ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	rc = VmObPerform(pVm,nUsed - 1,PH7_OB_CLEAN,0,0);
	ph7_result_bool(pCtx,1);
	return rc;
}
/*
 * bool ob_end_clean(void)
 *  Clean (erase) the output buffer and turn off output buffering
 *  This function discards the contents of the topmost output buffer and turns
 *  off this output buffering. If you want to further process the buffer's contents
 *  you have to call ob_get_contents() before ob_end_clean() as the buffer contents
 *  are discarded when ob_end_clean() is called.
 * Parameter
 *  None
 * Return
 *  Returns TRUE on success or FALSE on failure. Reasons for failure are first that you called
 *  the function without an active buffer or that for some reason a buffer could not be deleted
 * (possible for special buffer)
 */
PH7_PRIVATE int vm_builtin_ob_end_clean(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class_instance *pExc;
	sxu32 nUsed = SySetUsed(&pVm->aOB);
	sxi32 rc;
	SXUNUSED(nArg); /* cc warning */
	SXUNUSED(apArg);
	if( VmObRefuseInHandler(pCtx) ){
		return PH7_ABORT;
	}
	if( nUsed < 1 ){
		/* No such OB,return FALSE */
		ph7_context_throw_error_format(pCtx,PH7_CTX_NOTICE,
			"Failed to delete buffer. No buffer to delete");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( !VmObAllows(pCtx,nUsed - 1,PH7_OB_REMOVABLE,"discard") ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	rc = VmObPerform(pVm,nUsed - 1,PH7_OB_CLEAN|PH7_OB_FINAL,0,&pExc);
	VmObPop(pVm);
	ph7_result_bool(pCtx,1);
	return VmObRethrow(pVm,pExc,rc);
}
/*
 * string ob_get_contents(void)
 *  Gets the contents of the output buffer without clearing it.
 * Parameter
 *  None
 * Return
 *  This will return the contents of the output buffer or FALSE, if output buffering isn't active.
 *  The bytes are the RAW ones: php runs the handler on the way out, so what a
 *  handler will make of them has not happened yet.
 */
PH7_PRIVATE int vm_builtin_ob_get_contents(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	sxu32 nSeen = VmObVisible(pVm);
	VmObEntry *pOb = nSeen > 0 ? (VmObEntry *)SySetAt(&pVm->aOB,nSeen - 1) : 0;
	if( pOb == 0 ){
		/* No active OB,return FALSE */
		ph7_result_bool(pCtx,0);
		SXUNUSED(nArg); /* cc warning */
		SXUNUSED(apArg);
	}else{
		/* Return contents */
		ph7_result_string(pCtx,(const char *)SyBlobData(&pOb->sOB),(int)SyBlobLength(&pOb->sOB));
	}
	return PH7_OK;
}
/*
 * string ob_get_clean(void)
 *  Get current buffer contents and delete current output buffer.
 * Parameter
 *  None
 * Return
 *  This will return the contents of the output buffer or FALSE, if output buffering isn't active.
 */
PH7_PRIVATE int vm_builtin_ob_get_clean(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class_instance *pExc;
	sxu32 nUsed = SySetUsed(&pVm->aOB);
	SyBlob sRaw;
	sxi32 rc;
	if( VmObRefuseInHandler(pCtx) ){
		return PH7_ABORT;
	}
	if( nUsed < 1 ){
		/* No active OB,return FALSE. php reports every other empty-stack call and
		 * stays silent for this one. */
		ph7_result_bool(pCtx,0);
		SXUNUSED(nArg); /* cc warning */
		SXUNUSED(apArg);
		return PH7_OK;
	}
	SyBlobInit(&sRaw,&pVm->sAllocator);
	/* Snapshot BEFORE the refusal is even tested: the notices below reach a user
	 * error handler, which is php code that may print into this very buffer, and
	 * php answers the contents as they were when the call was made. */
	VmObSnapshot(pVm,nUsed - 1,&sRaw);
	if( !VmObAllows(pCtx,nUsed - 1,PH7_OB_REMOVABLE,"discard") ){
		/* php reports the CLEAN and the REMOVAL separately, and still answers the
		 * contents it could not take away — as they were BEFORE those reports,
		 * which may run a user error handler that writes into this very buffer. */
		VmObAllows(pCtx,nUsed - 1,0,"delete");
		ph7_result_string(pCtx,(const char *)SyBlobData(&sRaw),(int)SyBlobLength(&sRaw));
		SyBlobRelease(&sRaw);
		return PH7_OK;
	}
	SyBlobReset(&sRaw);
	rc = VmObPerform(pVm,nUsed - 1,PH7_OB_CLEAN|PH7_OB_FINAL,&sRaw,&pExc);
	VmObPop(pVm);
	ph7_result_string(pCtx,(const char *)SyBlobData(&sRaw),(int)SyBlobLength(&sRaw)); /* Will make it's own copy */
	SyBlobRelease(&sRaw);
	return VmObRethrow(pVm,pExc,rc);
}
/*
 * string ob_get_flush(void)
 *  Flush the output buffer, return it as a string and turn off output buffering.
 * Parameter
 *  None
 * Return
 *  The contents of the output buffer, or FALSE if output buffering isn't active.
 * Note
 *  This used to be registered as ob_get_clean(), which DISCARDS the buffer: the
 *  string came back correctly and the output it names never reached the terminal.
 */
PH7_PRIVATE int vm_builtin_ob_get_flush(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class_instance *pExc;
	sxu32 nUsed = SySetUsed(&pVm->aOB);
	SyBlob sRaw;
	sxi32 rc;
	if( VmObRefuseInHandler(pCtx) ){
		return PH7_ABORT;
	}
	if( nUsed < 1 ){
		/* No active OB,return FALSE. php's silent member here is ob_get_CLEAN;
		 * this one reports, and the two wordings are php's own. */
		ph7_context_throw_error_format(pCtx,PH7_CTX_NOTICE,
			"Failed to delete and flush buffer. No buffer to delete or flush");
		ph7_result_bool(pCtx,0);
		SXUNUSED(nArg); /* cc warning */
		SXUNUSED(apArg);
		return PH7_OK;
	}
	SyBlobInit(&sRaw,&pVm->sAllocator);
	/* Snapshot BEFORE the refusal is even tested: the notices below reach a user
	 * error handler, which is php code that may print into this very buffer, and
	 * php answers the contents as they were when the call was made. */
	VmObSnapshot(pVm,nUsed - 1,&sRaw);
	if( !VmObAllows(pCtx,nUsed - 1,PH7_OB_REMOVABLE,"send") ){
		VmObAllows(pCtx,nUsed - 1,0,"delete");
		ph7_result_string(pCtx,(const char *)SyBlobData(&sRaw),(int)SyBlobLength(&sRaw));
		SyBlobRelease(&sRaw);
		return PH7_OK;
	}
	SyBlobReset(&sRaw);
	rc = VmObPerform(pVm,nUsed - 1,PH7_OB_FINAL,&sRaw,&pExc);
	VmObPop(pVm);
	/* The answer is the RAW buffer, not what the handler made of it */
	ph7_result_string(pCtx,(const char *)SyBlobData(&sRaw),(int)SyBlobLength(&sRaw));
	SyBlobRelease(&sRaw);
	return VmObRethrow(pVm,pExc,rc);
}
/*
 * int ob_get_length(void)
 *  Return the length of the output buffer.
 * Parameter
 *  None
 * Return
 *  Returns the length of the output buffer contents or FALSE if no buffering is active.
 */
PH7_PRIVATE int vm_builtin_ob_get_length(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	sxu32 nSeen = VmObVisible(pVm);
	VmObEntry *pOb = nSeen > 0 ? (VmObEntry *)SySetAt(&pVm->aOB,nSeen - 1) : 0;
	if( pOb == 0 ){
		/* No active OB,return FALSE */
		ph7_result_bool(pCtx,0);
		SXUNUSED(nArg); /* cc warning */
		SXUNUSED(apArg);
	}else{
		/* Return OB length */
		ph7_result_int64(pCtx,(ph7_int64)SyBlobLength(&pOb->sOB));
	}
	return PH7_OK;
}
/*
 * int ob_get_level(void)
 *  Returns the nesting level of the output buffering mechanism.
 * Parameter
 *  None
 * Return
 *  Returns the level of nested output buffering handlers or zero if output buffering is not active.
 */
PH7_PRIVATE int vm_builtin_ob_get_level(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	int iNest;
	SXUNUSED(nArg); /* cc warning */
	SXUNUSED(apArg);
	/* Nesting level */
	iNest = (int)VmObVisible(pVm);
	/* Return the nesting value */
	ph7_result_int(pCtx,iNest);
	return PH7_OK;
}
/*
 * bool ob_start([ callback $output_callback[, int $chunk_size = 0[, int $flags]]] )
 * This function will turn output buffering on. While output buffering is active no output
 *  is sent from the script (other than headers), instead the output is stored in an internal
 *  buffer.
 * Parameter
 *  $output_callback
 *   An optional output_callback function may be specified. This function takes a string
 *   as a parameter and should return a string. The function is called when the buffer is
 *   flushed, cleaned or removed, and its second argument says WHICH of those it is (the
 *   PHP_OUTPUT_HANDLER_* phase bits). Returning FALSE sends the original bytes and
 *   disables the handler for good; returning TRUE sends nothing.
 *  $chunk_size
 *   Write out as soon as the buffer holds this many bytes.
 * Return
 *   Returns TRUE on success or FALSE on failure.
 */
PH7_PRIVATE int vm_builtin_ob_start(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	VmObEntry sOb;
	sxi32 rc;
	/* php has nowhere to put a buffer opened from inside a handler — that handler
	 * is mid-operation on the stack this would push onto — and refuses outright. */
	if( VmObRefuseInHandler(pCtx) ){
		return PH7_ABORT;
	}
	/* php screens the handler BEFORE it opens the buffer, and a handler it cannot
	 * call is a refusal rather than a silent downgrade to the default one: the
	 * warning names why (zend's own callable reason) and the notice says no buffer
	 * was created. This used to answer TRUE with a buffer whose handler never ran,
	 * so `if (!ob_start('my_filter'))` never fired on a misspelled name and the
	 * output came out unfiltered. */
	if( nArg > 0 && (apArg[0]->iFlags & MEMOBJ_NULL) == 0 ){
		rc = PH7_VmCallableDeprecation(pVm,apArg[0]);
		if( rc != PH7_OK ){
			return rc; /* the handler threw on it: no buffer, no warning */
		}
		if( !PH7_VmIsCallable(pVm,apArg[0],TRUE) ){
			char zBuf[256];
			const char *zReason = PH7_VmCallableReason(pVm,apArg[0],zBuf,(int)sizeof(zBuf));
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"%s",zReason);
			ph7_context_throw_error_format(pCtx,PH7_CTX_NOTICE,"Failed to create buffer");
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
	}
	/* Initialize the OB entry (zeroed: a field it does not set -- the native
	 * handler hook -- must read 0) */
	SyZero(&sOb,sizeof(sOb));
	PH7_MemObjInit(pCtx->pVm,&sOb.sCallback);
	SyBlobInit(&sOb.sOB,&pVm->sAllocator);
	/* php keeps whatever it is given except the two nibbles it reserves for
	 * itself — the phase bits and the STARTED/DISABLED/PROCESSED state — and
	 * reports the rest back verbatim, sign included. */
	sOb.iFlags = nArg > 2 ? (ph7_value_to_int64(apArg[2]) & PH7_OB_FLAGMASK) : PH7_OB_STDFLAGS;
	sOb.nChunk = 0;
	sOb.nSize = 0;
	if( nArg > 0 && (apArg[0]->iFlags & (MEMOBJ_STRING|MEMOBJ_HASHMAP|MEMOBJ_OBJ)) ){
		/* Save the callback name for later invocation (MEMOBJ_OBJ = a Closure callback). */
		PH7_MemObjStore(apArg[0],&sOb.sCallback);
		sOb.iFlags |= PH7_OB_USER;
	}
	if( nArg > 1 ){
		ph7_int64 nChunk = ph7_value_to_int64(apArg[1]);
		/* A negative chunk size is no chunk size at all, which is what php
		 * reports back for one. */
		if( nChunk > 0 ){
			sOb.nChunk = nChunk;
		}
	}
	sOb.nSize = VmObInitSize(&sOb);
	/* Push in the stack */
	rc = SySetPut(&pVm->aOB,(const void *)&sOb);
	if( rc != SXRET_OK ){
		PH7_MemObjRelease(&sOb.sCallback);
	}else{
		ph7_output_consumer *pCons = &pVm->sVmConsumer;
		/* Substitute the default VM consumer */
		if( pCons->xConsumer != VmObConsumer ){
			pCons->xDef = pCons->xConsumer;
			pCons->pDefData = pCons->pUserData;
			/* Install the new consumer */
			pCons->xConsumer = VmObConsumer;
			pCons->pUserData = pVm;
		}
	}
	ph7_result_bool(pCtx,rc == SXRET_OK);
	return PH7_OK;
}
/*
 * php's startup buffer (php_output_activate): when the output_buffering
 * directive is anything but 0 a run starts inside one buffer of php's own,
 * the "default output handler", whose chunk size is the value when it is
 * above 1 and none otherwise (1, "On", or a negative number). The value is
 * read as php reads a quantity: digits and an optional K, M or G.
 */
/*
 * php's output_handler, which request startup prefers to output_buffering: a
 * buffer whose handler is the function the directive names, with no chunk size.
 * It runs before any of the script's own code, so only a BUILT-IN function can
 * be named; anything else is php's request-startup warning and no buffer at all.
 * Answers 1 when the directive was set, whatever came of it.
 */
static int VmObStartupHandler(ph7_vm *pVm)
{
	VmObEntry sOb;
	SyBlob sName;
	const char *zName;
	sxu32 nName,i;
	char zLow[128];
	SyBlobInit(&sName,&pVm->sAllocator);
	PH7_VmIniGetStr(pVm,"output_handler",&sName);
	zName = (const char *)SyBlobData(&sName);
	nName = SyBlobLength(&sName);
	if( nName == 0 ){
		SyBlobRelease(&sName);
		return 0;
	}
	for( i = 0 ; i < nName && i < sizeof(zLow) ; i++ ){
		zLow[i] = (char)SyToLower(zName[i]);
	}
	if( nName >= sizeof(zLow) || SyHashGet(&pVm->hHostFunction,(const void *)zLow,nName) == 0 ){
		char zMsg[320];
		SyBufferFormat(zMsg,sizeof(zMsg),
			"PHP Request Startup: function \"%.*s\" not found or invalid function name",
			(int)(nName > 200 ? 200 : nName),zName);
		PH7_VmIniRequestStartupWarning(pVm,zMsg);
		SyBlobRelease(&sName);
		return 1;
	}
	SyZero(&sOb,sizeof(sOb));
	PH7_MemObjInit(pVm,&sOb.sCallback);
	ph7_value_string(&sOb.sCallback,zName,(int)nName);
	SyBlobInit(&sOb.sOB,&pVm->sAllocator);
	sOb.iFlags = PH7_OB_STDFLAGS|PH7_OB_USER;
	sOb.nChunk = 0;
	sOb.nSize = VmObInitSize(&sOb);
	SyBlobRelease(&sName);
	if( SySetPut(&pVm->aOB,(const void *)&sOb) != SXRET_OK ){
		PH7_MemObjRelease(&sOb.sCallback);
		return 1;
	}
	{
		ph7_output_consumer *pCons = &pVm->sVmConsumer;
		if( pCons->xConsumer != VmObConsumer ){
			pCons->xDef = pCons->xConsumer;
			pCons->pDefData = pCons->pUserData;
			pCons->xConsumer = VmObConsumer;
			pCons->pUserData = pVm;
		}
	}
	return 1;
}
/*
 * php_output_start_default() / php_output_end() / php_output_discard() for a C
 * builtin that renders its answer through the output layer: php_strip_whitespace()
 * and highlight_file($f, true) start php's default buffer BEFORE they open the file,
 * so whatever runs meanwhile -- a userland wrapper's own echo, the warnings of its
 * open and read -- lands in their answer. Begin answers the level to hand back to
 * End, or -1. End with a blob TAKES the contents and drops the buffer (php's
 * get_contents + discard); with none it flushes them to the level below (php's
 * output_end, the failure path).
 */
PH7_PRIVATE int PH7_VmObCaptureBegin(ph7_vm *pVm)
{
	VmObEntry sOb;
	ph7_output_consumer *pCons = &pVm->sVmConsumer;
	SyZero(&sOb,sizeof(sOb));
	PH7_MemObjInit(pVm,&sOb.sCallback);
	SyBlobInit(&sOb.sOB,&pVm->sAllocator);
	sOb.iFlags = PH7_OB_STDFLAGS;
	sOb.nChunk = 0;
	sOb.nSize = VmObInitSize(&sOb);
	if( SySetPut(&pVm->aOB,(const void *)&sOb) != SXRET_OK ){
		PH7_MemObjRelease(&sOb.sCallback);
		return -1;
	}
	if( pCons->xConsumer != VmObConsumer ){
		pCons->xDef = pCons->xConsumer;
		pCons->pDefData = pCons->pUserData;
		pCons->xConsumer = VmObConsumer;
		pCons->pUserData = pVm;
	}
	return (int)SySetUsed(&pVm->aOB) - 1;
}
PH7_PRIVATE void PH7_VmObCaptureEnd(ph7_vm *pVm,int iLevel,SyBlob *pTake)
{
	ph7_class_instance *pExc = 0;
	sxu32 nUsed = SySetUsed(&pVm->aOB);
	if( iLevel < 0 || nUsed != (sxu32)iLevel + 1 ){
		/* Not ours on top any more (the code that ran started or ended a buffer
		 * of its own and left it): leave the stack to its owner. */
		return;
	}
	if( pTake ){
		VmObEntry *pEntry = (VmObEntry *)SySetAt(&pVm->aOB,nUsed - 1);
		SyBlobAppend(pTake,SyBlobData(&pEntry->sOB),SyBlobLength(&pEntry->sOB));
	}else{
		(void)VmObPerform(pVm,nUsed - 1,PH7_OB_FINAL,0,&pExc);
	}
	VmObPop(pVm);
}
PH7_PRIVATE void PH7_VmObStartup(ph7_vm *pVm)
{
	VmObEntry sOb;
	SyBlob sIni;
	const char *z,*zEnd;
	ph7_int64 iVal = 0;
	int bNeg = 0;
	if( SySetUsed(&pVm->aOB) == 0 && VmObStartupHandler(pVm) ){
		return;
	}
	SyBlobInit(&sIni,&pVm->sAllocator);
	PH7_VmIniGetStr(pVm,"output_buffering",&sIni);
	z = (const char *)SyBlobData(&sIni);
	zEnd = &z[SyBlobLength(&sIni)];
	while( z < zEnd && (*z == ' ' || *z == '\t') ){
		z++;
	}
	if( z < zEnd && (*z == '-' || *z == '+') ){
		bNeg = *z == '-';
		z++;
	}
	while( z < zEnd && *z >= '0' && *z <= '9' ){
		if( iVal < ((ph7_int64)1 << 40) ){
			iVal = iVal * 10 + (*z - '0');
		}
		z++;
	}
	if( z < zEnd ){
		switch( *z ){
		case 'k': case 'K': iVal <<= 10; break;
		case 'm': case 'M': iVal <<= 20; break;
		case 'g': case 'G': iVal <<= 30; break;
		default: break;
		}
	}
	SyBlobRelease(&sIni);
	if( bNeg ){
		iVal = -iVal;
	}
	if( iVal == 0 || SySetUsed(&pVm->aOB) > 0 ){
		return;
	}
	SyZero(&sOb,sizeof(sOb));
	PH7_MemObjInit(pVm,&sOb.sCallback);
	SyBlobInit(&sOb.sOB,&pVm->sAllocator);
	sOb.iFlags = PH7_OB_STDFLAGS;
	sOb.nChunk = iVal > 1 ? iVal : 0;
	sOb.nSize = VmObInitSize(&sOb);
	if( SySetPut(&pVm->aOB,(const void *)&sOb) != SXRET_OK ){
		PH7_MemObjRelease(&sOb.sCallback);
		return;
	}
	{
		ph7_output_consumer *pCons = &pVm->sVmConsumer;
		if( pCons->xConsumer != VmObConsumer ){
			pCons->xDef = pCons->xConsumer;
			pCons->pDefData = pCons->pUserData;
			pCons->xConsumer = VmObConsumer;
			pCons->pUserData = pVm;
		}
	}
}
/*
 * bool ob_flush(void)
 *  Flush (send) the output buffer.
 * Parameter
 *  None
 * Return
 *  TRUE on success, FALSE (with a notice) when no buffer is active.
 */
PH7_PRIVATE int vm_builtin_ob_flush(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	sxu32 nUsed = SySetUsed(&pVm->aOB);
	sxi32 rc;
	SXUNUSED(nArg); /* cc warning */
	SXUNUSED(apArg);
	if( VmObRefuseInHandler(pCtx) ){
		return PH7_ABORT;
	}
	if( nUsed < 1 ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_NOTICE,
			"Failed to flush buffer. No buffer to flush");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( !VmObAllows(pCtx,nUsed - 1,PH7_OB_FLUSHABLE,"flush") ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	rc = VmObPerform(pVm,nUsed - 1,PH7_OB_FLUSH,0,0);
	ph7_result_bool(pCtx,1);
	return rc;
}
/*
 * void flush(void)
 *  Flush the output layer to the SAPI. It does NOT touch the userland output
 *  buffers: `ob_start(); echo "a"; flush();` leaves "a" in the buffer under php,
 *  where this used to be registered as ob_flush() and SENT it — so a progress-bar
 *  idiom (echo, flush(), keep working) emptied a buffer the script meant to read
 *  back later, and ob_get_contents() answered "".
 *  This engine's own consumer writes with an unbuffered write(2)/WriteFile(), so
 *  there is nothing left to push and the call is a no-op that answers nothing,
 *  which is php's `void` return.
 * Parameter
 *  None
 * Return
 *  No value is returned.
 */
PH7_PRIVATE int vm_builtin_flush(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(pCtx);
	SXUNUSED(nArg); /* cc warning */
	SXUNUSED(apArg);
	return PH7_OK;
}
/*
 * bool ob_end_flush(void)
 *  Flush (send) the output buffer and turn off output buffering.
 * Parameter
 *  None
 * Return
 *  Returns TRUE on success or FALSE on failure. Reasons for failure are first
 *  that you called the function without an active buffer or that for some reason
 *  a buffer could not be deleted (possible for special buffer).
 */
PH7_PRIVATE int vm_builtin_ob_end_flush(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class_instance *pExc;
	sxu32 nUsed = SySetUsed(&pVm->aOB);
	sxi32 rc;
	SXUNUSED(nArg); /* cc warning */
	SXUNUSED(apArg);
	if( VmObRefuseInHandler(pCtx) ){
		return PH7_ABORT;
	}
	if( nUsed < 1 ){
		/* Empty stack,return FALSE */
		ph7_context_throw_error_format(pCtx,PH7_CTX_NOTICE,
			"Failed to delete and flush buffer. No buffer to delete or flush");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( !VmObAllows(pCtx,nUsed - 1,PH7_OB_REMOVABLE,"send") ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	rc = VmObPerform(pVm,nUsed - 1,PH7_OB_FINAL,0,&pExc);
	VmObPop(pVm);
	/* Return true */
	ph7_result_bool(pCtx,1);
	return VmObRethrow(pVm,pExc,rc);
}
/*
 * void ob_implicit_flush([int $flag = true ])
 *  ob_implicit_flush() will turn implicit flushing on or off.
 *  Implicit flushing will result in a flush operation after every
 *  output call, so that explicit calls to flush() will no longer be needed.
 * Parameter
 *  $flag
 *   TRUE to turn implicit flushing on, FALSE otherwise.
 * Return
 *   Nothing
 */
PH7_PRIVATE int vm_builtin_ob_implicit_flush(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	/* NOTE: As of this version,this function is a no-op.
	 * PH7 is smart enough to flush it's internal buffer when appropriate.
	 */
	SXUNUSED(pCtx);
	SXUNUSED(nArg); /* cc warning */
	SXUNUSED(apArg);
	return PH7_OK;
}
/*
 * php's buffer SIZE bookkeeping, reproduced so ob_get_status() answers php's
 * number rather than this engine's blob capacity. The initial allocation is
 * 16 KB, or the chunk size rounded up to a 4 KB boundary when one was asked for;
 * a write that would not fit grows it by whichever is larger of that initial size
 * and the shortfall rounded the same way.
 */
#define PH7_OB_ALIGN(n)   ((((ph7_int64)(n)) + 0xFFF) & ~(ph7_int64)0xFFF)
#define PH7_OB_DEFSIZE    0x4000
static ph7_int64 VmObInitSize(VmObEntry *pEntry)
{
	return pEntry->nChunk > 0 ? PH7_OB_ALIGN(pEntry->nChunk) : PH7_OB_DEFSIZE;
}
static void VmObGrow(VmObEntry *pEntry,sxu32 nIncoming)
{
	ph7_int64 nUsed = (ph7_int64)SyBlobLength(&pEntry->sOB);
	ph7_int64 nFree = pEntry->nSize > nUsed ? pEntry->nSize - nUsed : 0;
	if( nFree <= (ph7_int64)nIncoming ){
		ph7_int64 nInit = VmObInitSize(pEntry);
		ph7_int64 nGrow = PH7_OB_ALIGN((ph7_int64)nIncoming - nFree);
		pEntry->nSize += nGrow > nInit ? nGrow : nInit;
	}
}
/*
 * Describe one buffer the way ob_get_status() does.
 */
static void VmObStatusEntry(ph7_context *pCtx,VmObEntry *pEntry,sxu32 nIdx,ph7_value *pOut)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_value *pVal = ph7_context_new_scalar(pCtx);
	ph7_int64 iFlags = pEntry->iFlags;
	SyBlob sName;
	if( pVal == 0 ){
		return;
	}
	if( VmObInHandler(pVm) && pVm->nObActive == nIdx + 1 ){
		/* Asking from inside this buffer's own handler: the DISABLED mark it wears
		 * for the duration of the call is bookkeeping, not an answer. */
		iFlags &= ~PH7_OB_DISABLED;
	}
	SyBlobInit(&sName,&pVm->sAllocator);
	VmObHandlerName(pVm,pEntry,&sName);
	ph7_value_string_format(pVal,"%.*s",(int)SyBlobLength(&sName),(const char *)SyBlobData(&sName));
	ph7_array_add_strkey_elem(pOut,"name",pVal);
	SyBlobRelease(&sName);
	ph7_value_int(pVal,(iFlags & PH7_OB_USER) ? 1 : 0);
	ph7_array_add_strkey_elem(pOut,"type",pVal);
	ph7_value_int64(pVal,iFlags);
	ph7_array_add_strkey_elem(pOut,"flags",pVal);
	ph7_value_int64(pVal,(ph7_int64)nIdx);
	ph7_array_add_strkey_elem(pOut,"level",pVal);
	ph7_value_int64(pVal,pEntry->nChunk);
	ph7_array_add_strkey_elem(pOut,"chunk_size",pVal);
	/* A buffer whose handler failed is not buffering at all, and php reports the
	 * allocation it dropped: 0. */
	ph7_value_int64(pVal,(iFlags & PH7_OB_DISABLED) ? 0 : pEntry->nSize);
	ph7_array_add_strkey_elem(pOut,"buffer_size",pVal);
	ph7_value_int64(pVal,(ph7_int64)SyBlobLength(&pEntry->sOB));
	ph7_array_add_strkey_elem(pOut,"buffer_used",pVal);
	ph7_context_release_value(pCtx,pVal);
}
/*
 * array ob_get_status([bool $full_status = false])
 *  Describe the active output buffers: the TOPMOST one by default (an empty array
 *  when nothing is buffering), or every one of them, outermost first, when asked
 *  for the full status.
 * Note
 *  This function did not exist here at all, so the standard way to ask what an
 *  output handler is and what it may do — `ob_get_status()['flags']` — was an
 *  undefined-function fatal, and so was every framework probe that guards on it.
 */
PH7_PRIVATE int vm_builtin_ob_get_status(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	sxu32 nSeen = VmObVisible(pVm);
	int bFull = nArg > 0 && ph7_value_to_bool(apArg[0]);
	ph7_value *pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	if( bFull ){
		sxu32 n;
		for( n = 0 ; n < nSeen ; ++n ){
			VmObEntry *pEntry = (VmObEntry *)SySetAt(&pVm->aOB,n);
			ph7_value *pOne = ph7_context_new_array(pCtx);
			if( pEntry == 0 || pOne == 0 ){
				continue;
			}
			VmObStatusEntry(pCtx,pEntry,n,pOne);
			ph7_array_add_elem(pArray,0,pOne);
			ph7_context_release_value(pCtx,pOne);
		}
	}else if( nSeen > 0 ){
		VmObEntry *pEntry = (VmObEntry *)SySetAt(&pVm->aOB,nSeen - 1);
		if( pEntry ){
			VmObStatusEntry(pCtx,pEntry,nSeen - 1,pArray);
		}
	}
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * array ob_list_handlers(void)
 *  Lists all output handlers in use.
 * Parameter
 *  None
 * Return
 *  This will return an array with the output handlers in use (if any).
 */
PH7_PRIVATE int vm_builtin_ob_list_handlers(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_value *pArray;
	VmObEntry *aEntry;
	ph7_value sVal;
	sxu32 n;
	/* Create a new array. php answers an EMPTY array when nothing is buffering
	 * (`foreach (ob_list_handlers() as ...)` over the NULL this used to answer is
	 * a TypeError), so the array is built before the stack is looked at. */
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		/* Out of memory,return NULL */
		SXUNUSED(nArg); /* cc warning */
		SXUNUSED(apArg);
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	PH7_MemObjInit(pVm,&sVal);
	/* Point to the installed OB entries */
	aEntry = (VmObEntry *)SySetBasePtr(&pVm->aOB);
	/* Perform the requested operation */
	for( n = 0 ; n < VmObVisible(pVm) ; n++ ){
		VmObEntry *pEntry = &aEntry[n];
		/* Extract handler name */
		SyBlobReset(&sVal.sBlob);
		VmObHandlerName(pVm,pEntry,&sVal.sBlob);
		sVal.iFlags = MEMOBJ_STRING;
		/* Perform the insertion */
		ph7_array_add_elem(pArray,0/* Automatic index assign */,&sVal /* Will make it's own copy */);
	}
	PH7_MemObjRelease(&sVal);
	/* Return the freshly created array */
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
#ifndef PH7_DISABLE_BUILTIN_FUNC
/*
 * ===== The URL rewriter: output_add_rewrite_var() =====
 *
 * php's URL-Rewriter output handler. Once a variable is added, everything the
 * script prints passes through a small HTML scanner that appends the variables
 * to the URL of each tag/attribute pair url_rewriter.tags names (`a=href`), and
 * writes a hidden <input> for each one right after a <form ...> tag (`form=`,
 * php's default and only entry). An absolute URL is touched only when its host
 * is in url_rewriter.hosts, and only an http/https one; a `#mark`, a mailto: and
 * the like pass as written.
 *
 * The scanner is php's own state machine (url_scanner_ex.re), and so are the
 * places it STOPS: every state looks ahead a fixed number of bytes -- two where
 * an argument, a value or the space before one may start, one elsewhere -- and
 * a run that reaches the end of what it was given is kept back for the next
 * call. Output reaches the handler when its buffer flushes, and at a flush what
 * is still kept back goes out as written: a page that ENDS at a form tag's `>`
 * gets no hidden input. Its other quirks are kept too -- the action attribute is
 * any name that begins "action" (`a=` included), a form's action is remembered
 * into the next form that has none, and the state survives a flush.
 */
#define URLRW_PLAIN      0
#define URLRW_TAG        1
#define URLRW_NEXT_ARG   2
#define URLRW_ARG        3
#define URLRW_BEFORE_VAL 4
#define URLRW_VAL        5
typedef struct PH7_UrlRw PH7_UrlRw;
struct PH7_UrlRw {
	int bActive;      /* the handler was started (php never starts a second) */
	int iState;
	int bFormTag;     /* the tag being scanned is a <form> */
	int bAction;      /* ...and the argument just read is its action */
	SyBlob sUrlApp;   /* name=value pairs, raw-url-encoded, arg_separator.output */
	SyBlob sFormApp;  /* the hidden inputs, html-escaped */
	SyBlob sBuf;      /* what the scanner kept back */
	SyBlob sTag;      /* the current tag's name, lower case */
	SyBlob sArg;      /* the current argument's name */
	SyBlob sLookup;   /* the attribute url_rewriter.tags names for this tag */
	SyBlob sAttrVal;  /* the last form action seen */
	SyBlob sResult;
};
static PH7_UrlRw * UrlRwState(ph7_vm *pVm,int bCreate)
{
	PH7_UrlRw *pRw = (PH7_UrlRw *)pVm->pUrlRw;
	if( pRw == 0 && bCreate ){
		pRw = (PH7_UrlRw *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(PH7_UrlRw));
		if( pRw == 0 ){
			return 0;
		}
		SyZero(pRw,sizeof(PH7_UrlRw));
		SyBlobInit(&pRw->sUrlApp,&pVm->sAllocator);
		SyBlobInit(&pRw->sFormApp,&pVm->sAllocator);
		SyBlobInit(&pRw->sBuf,&pVm->sAllocator);
		SyBlobInit(&pRw->sTag,&pVm->sAllocator);
		SyBlobInit(&pRw->sArg,&pVm->sAllocator);
		SyBlobInit(&pRw->sLookup,&pVm->sAllocator);
		SyBlobInit(&pRw->sAttrVal,&pVm->sAllocator);
		SyBlobInit(&pRw->sResult,&pVm->sAllocator);
		pVm->pUrlRw = (void *)pRw;
	}
	return pRw;
}
PH7_PRIVATE void PH7_VmUrlRewriterReset(ph7_vm *pVm)
{
	PH7_UrlRw *pRw = (PH7_UrlRw *)pVm->pUrlRw;
	if( pRw == 0 ){
		return;
	}
	SyBlobRelease(&pRw->sUrlApp);
	SyBlobRelease(&pRw->sFormApp);
	SyBlobRelease(&pRw->sBuf);
	SyBlobRelease(&pRw->sTag);
	SyBlobRelease(&pRw->sArg);
	SyBlobRelease(&pRw->sLookup);
	SyBlobRelease(&pRw->sAttrVal);
	SyBlobRelease(&pRw->sResult);
	SyMemBackendFree(&pVm->sAllocator,pRw);
	pVm->pUrlRw = 0;
}
static int UrlRwIsAlpha(int c){ return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
static int UrlRwBlobIs(SyBlob *p,const char *z){
	sxu32 n = (sxu32)SyStrlen(z);
	return SyBlobLength(p) == n && (n == 0 || SyStrnicmp((const char *)SyBlobData(p),z,n) == 0);
}
/* Is pHost (n bytes) one of the comma-separated, lower-cased url_rewriter.hosts
 * entries? (php keys the list lower case and matches the host as given.) */
static int UrlRwHostListed(ph7_vm *pVm,const char *zHost,sxu32 nHost,int bFold)
{
	SyBlob sHosts;
	const char *z,*zEnd;
	int bFound = 0;
	SyBlobInit(&sHosts,&pVm->sAllocator);
	PH7_VmIniGetStr(&(*pVm),"url_rewriter.hosts",&sHosts);
	z = (const char *)SyBlobData(&sHosts);
	zEnd = z + SyBlobLength(&sHosts);
	while( z && z < zEnd && !bFound ){
		const char *zItem = z;
		sxu32 n,i;
		while( z < zEnd && *z != ',' ){
			z++;
		}
		n = (sxu32)(z - zItem);
		if( n > 0 && n == nHost ){
			bFound = 1;
			for( i = 0 ; i < n ; ++i ){
				int a = (unsigned char)zItem[i],b = (unsigned char)zHost[i];
				if( a >= 'A' && a <= 'Z' ){ a += 32; }
				if( bFold && b >= 'A' && b <= 'Z' ){ b += 32; }
				if( a != b ){
					bFound = 0;
					break;
				}
			}
		}
		if( z < zEnd ){
			z++;
		}
	}
	SyBlobRelease(&sHosts);
	return bFound;
}
static int UrlRwHostsEmpty(ph7_vm *pVm)
{
	SyBlob sHosts;
	const char *z;
	sxu32 n,i;
	int bEmpty = 1;
	SyBlobInit(&sHosts,&pVm->sAllocator);
	PH7_VmIniGetStr(&(*pVm),"url_rewriter.hosts",&sHosts);
	z = (const char *)SyBlobData(&sHosts);
	n = SyBlobLength(&sHosts);
	for( i = 0 ; i < n ; ++i ){
		if( z[i] != ',' ){
			bEmpty = 0;
			break;
		}
	}
	SyBlobRelease(&sHosts);
	return bEmpty;
}
static int UrlRwSchemeOk(VmUrlParts *pU)
{
	return !pU->bScheme
		|| (pU->sScheme.nByte == 4 && SyStrnicmp(pU->sScheme.zString,"http",4) == 0)
		|| (pU->sScheme.nByte == 5 && SyStrnicmp(pU->sScheme.zString,"https",5) == 0);
}
/* php's append_modified_url(): the URL with the variables in its query. */
static void UrlRwAppendUrl(ph7_vm *pVm,PH7_UrlRw *pRw,const char *zUrl,sxu32 nUrl,SyBlob *pOut)
{
	VmUrlParts sU;
	SyBlob sSep;
	if( !PH7_VmUrlSplit(zUrl,(int)nUrl,&sU) ){
		SyBlobAppend(pOut,zUrl,nUrl);
		return;
	}
	if( (sU.bFragment && nUrl > 0 && zUrl[0] == '#') || !UrlRwSchemeOk(&sU)
	 || (sU.bHost && !UrlRwHostListed(pVm,sU.sHost.zString,sU.sHost.nByte,1)) ){
		SyBlobAppend(pOut,zUrl,nUrl);
		return;
	}
	if( !sU.bPath && !sU.bQuery && !sU.bFragment ){
		/* a bare http://host: php adds "/?" */
		SyBlobAppend(pOut,zUrl,nUrl);
		SyBlobAppend(pOut,"/?",2);
		SyBlobAppend(pOut,SyBlobData(&pRw->sUrlApp),SyBlobLength(&pRw->sUrlApp));
		return;
	}
	if( sU.bScheme ){
		SyBlobAppend(pOut,sU.sScheme.zString,sU.sScheme.nByte);
		SyBlobAppend(pOut,"://",3);
	}else if( nUrl > 1 && zUrl[0] == '/' && zUrl[1] == '/' ){
		SyBlobAppend(pOut,"//",2);
	}
	if( sU.bUser ){
		/* (php writes the password BEFORE the colon) */
		SyBlobAppend(pOut,sU.sUser.zString,sU.sUser.nByte);
		if( sU.bPass ){
			SyBlobAppend(pOut,sU.sPass.zString,sU.sPass.nByte);
			SyBlobAppend(pOut,":",1);
		}
		SyBlobAppend(pOut,"@",1);
	}
	if( sU.bHost ){
		SyBlobAppend(pOut,sU.sHost.zString,sU.sHost.nByte);
	}
	if( sU.bPort && sU.iPort != 0 ){
		char zPort[24];
		SyBufferFormat(zPort,sizeof(zPort),":%d",sU.iPort);
		SyBlobAppend(pOut,zPort,(sxu32)SyStrlen(zPort));
	}
	if( sU.bPath ){
		SyBlobAppend(pOut,sU.sPath.zString,sU.sPath.nByte);
	}
	SyBlobAppend(pOut,"?",1);
	if( sU.bQuery ){
		SyBlobAppend(pOut,sU.sQuery.zString,sU.sQuery.nByte);
		SyBlobInit(&sSep,&pVm->sAllocator);
		PH7_VmIniGetStr(&(*pVm),"arg_separator.output",&sSep);
		SyBlobAppend(pOut,SyBlobData(&sSep),SyBlobLength(&sSep));
		SyBlobRelease(&sSep);
	}
	SyBlobAppend(pOut,SyBlobData(&pRw->sUrlApp),SyBlobLength(&pRw->sUrlApp));
	if( sU.bFragment ){
		SyBlobAppend(pOut,"#",1);
		SyBlobAppend(pOut,sU.sFragment.zString,sU.sFragment.nByte);
	}
}
/* php's check_host_whitelist() for a form's action. */
static int UrlRwFormOk(ph7_vm *pVm,PH7_UrlRw *pRw)
{
	VmUrlParts sU;
	if( SyBlobLength(&pRw->sAttrVal) == 0 ){
		return 1;
	}
	if( !PH7_VmUrlSplit((const char *)SyBlobData(&pRw->sAttrVal),(int)SyBlobLength(&pRw->sAttrVal),&sU) ){
		return 0;
	}
	if( !UrlRwSchemeOk(&sU) ){
		return 0;
	}
	if( !sU.bHost ){
		return 1;
	}
	if( UrlRwHostsEmpty(pVm) ){
		/* no list: the request's own HTTP_HOST (port dropped) is the one host */
		ph7_value *pServer = PH7_VmExtractSuper(&(*pVm),"_SERVER",sizeof("_SERVER")-1);
		ph7_value *pHost = (pServer && ph7_value_is_array(pServer))
			? ph7_array_fetch(pServer,"HTTP_HOST",-1) : 0;
		if( pHost && ph7_value_is_string(pHost) ){
			int nHost = 0;
			const char *zHost = ph7_value_to_string(pHost,&nHost);
			int nCut = 0;
			while( nCut < nHost && zHost[nCut] != ':' ){
				nCut++;
			}
			if( (sxu32)nCut == sU.sHost.nByte && SyStrnicmp(zHost,sU.sHost.zString,(sxu32)nCut) == 0 ){
				return 1;
			}
		}
	}
	return UrlRwHostListed(pVm,sU.sHost.zString,sU.sHost.nByte,0);
}
/* The attribute url_rewriter.tags names for the tag in sTag, into sLookup;
 * FALSE when the tag is not listed. Keys fold to lower case, the first entry
 * of a name wins, and an entry with no `=` is no entry. */
static int UrlRwLookupTag(ph7_vm *pVm,PH7_UrlRw *pRw)
{
	SyBlob sTags;
	const char *z,*zEnd;
	int bFound = 0;
	SyBlobInit(&sTags,&pVm->sAllocator);
	PH7_VmIniGetStr(&(*pVm),"url_rewriter.tags",&sTags);
	z = (const char *)SyBlobData(&sTags);
	zEnd = z + SyBlobLength(&sTags);
	SyBlobReset(&pRw->sLookup);
	while( z && z < zEnd && !bFound ){
		const char *zItem = z,*zEq = 0;
		while( z < zEnd && *z != ',' ){
			if( *z == '=' && zEq == 0 ){
				zEq = z;
			}
			z++;
		}
		if( zEq && (sxu32)(zEq - zItem) == SyBlobLength(&pRw->sTag)
		 && (zEq == zItem || SyStrnicmp(zItem,(const char *)SyBlobData(&pRw->sTag),(sxu32)(zEq - zItem)) == 0) ){
			bFound = 1;
			SyBlobAppend(&pRw->sLookup,zEq + 1,(sxu32)(z - zEq - 1));
		}
		if( z < zEnd ){
			z++;
		}
	}
	SyBlobRelease(&sTags);
	return bFound;
}
/* One value: rewritten when its argument is the tag's listed attribute. */
static void UrlRwValue(ph7_vm *pVm,PH7_UrlRw *pRw,const char *zVal,sxu32 nVal,char cQuote)
{
	int bMine = SyBlobLength(&pRw->sArg) > 0 && SyBlobLength(&pRw->sArg) == SyBlobLength(&pRw->sLookup)
		&& SyStrnicmp((const char *)SyBlobData(&pRw->sArg),(const char *)SyBlobData(&pRw->sLookup),
			SyBlobLength(&pRw->sArg)) == 0;
	if( pRw->bFormTag && pRw->bAction ){
		SyBlobReset(&pRw->sAttrVal);
		SyBlobAppend(&pRw->sAttrVal,zVal,nVal);
	}
	if( cQuote ){
		SyBlobAppend(&pRw->sResult,&cQuote,1);
	}
	if( bMine ){
		UrlRwAppendUrl(&(*pVm),pRw,zVal,nVal,&pRw->sResult);
	}else{
		SyBlobAppend(&pRw->sResult,zVal,nVal);
	}
	if( cQuote ){
		SyBlobAppend(&pRw->sResult,&cQuote,1);
	}
}
/* The scanner over sBuf + the new bytes; what it cannot finish stays in sBuf. */
static void UrlRwScan(ph7_vm *pVm,PH7_UrlRw *pRw,const char *zIn,sxu32 nIn)
{
	const unsigned char *zBase,*p,*zEnd,*zStart;
	SyBlob sWork;
	if( nIn > 0 ){
		SyBlobAppend(&pRw->sBuf,zIn,nIn);
	}
	SyBlobInit(&sWork,&pVm->sAllocator);
	SyBlobAppend(&sWork,SyBlobData(&pRw->sBuf),SyBlobLength(&pRw->sBuf));
	zBase = (const unsigned char *)SyBlobData(&sWork);
	p = zBase;
	zEnd = zBase + SyBlobLength(&sWork);
#define RW_EMIT(A,B) SyBlobAppend(&pRw->sResult,(const void *)(A),(sxu32)((B) - (A)))
	for(;;){
		zStart = p;
		switch( pRw->iState ){
		case URLRW_PLAIN:
			if( zEnd - p < 1 ){
				goto stop;
			}
			if( *p == '<' ){
				p++;
				RW_EMIT(zStart,p);
				pRw->iState = URLRW_TAG;
				break;
			}
			while( p < zEnd && *p != '<' ){
				p++;
			}
			if( p >= zEnd ){
				p = zStart;
				goto stop;
			}
			RW_EMIT(zStart,p);
			break;
		case URLRW_TAG:
			if( zEnd - p < 1 ){
				goto stop;
			}
			if( UrlRwIsAlpha(*p) || *p == ':' ){
				sxu32 i;
				while( p < zEnd && (UrlRwIsAlpha(*p) || *p == ':') ){
					p++;
				}
				if( p >= zEnd ){
					p = zStart;
					goto stop;
				}
				SyBlobReset(&pRw->sTag);
				for( i = 0 ; zStart + i < p ; ++i ){
					char c = (char)zStart[i];
					if( c >= 'A' && c <= 'Z' ){ c = (char)(c + 32); }
					SyBlobAppend(&pRw->sTag,&c,1);
				}
				RW_EMIT(zStart,p);
				if( UrlRwLookupTag(&(*pVm),pRw) ){
					pRw->bFormTag = UrlRwBlobIs(&pRw->sTag,"form");
					pRw->iState = URLRW_NEXT_ARG;
				}else{
					pRw->iState = URLRW_PLAIN;
				}
				break;
			}
			p++;
			RW_EMIT(zStart,p);
			pRw->iState = URLRW_PLAIN;
			break;
		case URLRW_NEXT_ARG:
			if( zEnd - p < 2 ){
				goto stop;
			}
			if( *p == '>' || (*p == '/' && p[1] == '>') ){
				p += (*p == '/') ? 2 : 1;
				RW_EMIT(zStart,p);
				if( SyBlobLength(&pRw->sFormApp) > 0 && UrlRwBlobIs(&pRw->sTag,"form")
				 && UrlRwFormOk(&(*pVm),pRw) ){
					SyBlobAppend(&pRw->sResult,SyBlobData(&pRw->sFormApp),SyBlobLength(&pRw->sFormApp));
				}
				pRw->iState = URLRW_PLAIN;
				break;
			}
			if( *p == ' ' || *p == '\v' || *p == '\r' || *p == '\t' || *p == '\n' ){
				while( p < zEnd && (*p == ' ' || *p == '\v' || *p == '\r' || *p == '\t' || *p == '\n') ){
					p++;
				}
				if( p >= zEnd ){
					p = zStart;
					goto stop;
				}
				RW_EMIT(zStart,p);
				break;
			}
			if( UrlRwIsAlpha(*p) ){
				pRw->iState = URLRW_ARG;
				break;
			}
			p++;
			RW_EMIT(zStart,p);
			pRw->iState = URLRW_PLAIN;
			break;
		case URLRW_ARG:
			if( zEnd - p < 1 ){
				goto stop;
			}
			if( UrlRwIsAlpha(*p) ){
				p++;
				while( p < zEnd && (UrlRwIsAlpha(*p) || *p == '-') ){
					p++;
				}
				if( p >= zEnd ){
					p = zStart;
					goto stop;
				}
				RW_EMIT(zStart,p);
				SyBlobReset(&pRw->sArg);
				SyBlobAppend(&pRw->sArg,zStart,(sxu32)(p - zStart));
				/* php's strncasecmp(arg, "action", strlen(arg)): any PREFIX */
				pRw->bAction = pRw->bFormTag && (p - zStart) <= 6
					&& SyStrnicmp((const char *)zStart,"action",(sxu32)(p - zStart)) == 0;
				pRw->iState = URLRW_BEFORE_VAL;
				break;
			}
			p++;
			RW_EMIT(zStart,p);
			pRw->iState = URLRW_NEXT_ARG;
			break;
		case URLRW_BEFORE_VAL: {
			const unsigned char *q;
			if( zEnd - p < 2 ){
				goto stop;
			}
			q = p;
			while( q < zEnd && *q == ' ' ){
				q++;
			}
			if( q >= zEnd ){
				goto stop;   /* spaces up to the end: wait for more */
			}
			if( *q != '=' ){
				pRw->iState = URLRW_NEXT_ARG;   /* nothing consumed */
				break;
			}
			q++;
			while( q < zEnd && *q == ' ' ){
				q++;
			}
			if( q >= zEnd ){
				goto stop;
			}
			p = q;
			RW_EMIT(zStart,p);
			pRw->iState = URLRW_VAL;
			break;
		}
		case URLRW_VAL:
			if( zEnd - p < 2 ){
				goto stop;
			}
			if( *p == '"' || *p == '\'' ){
				unsigned char cq = *p;
				const unsigned char *q = p + 1;
				if( *q == '>' ){
					p++;
					RW_EMIT(zStart,p);
					pRw->iState = URLRW_NEXT_ARG;
					break;
				}
				while( q < zEnd && *q != cq && *q != '>' ){
					q++;
				}
				if( q >= zEnd ){
					goto stop;
				}
				if( *q == '>' ){
					p++;   /* the quote alone passes */
					RW_EMIT(zStart,p);
					pRw->iState = URLRW_NEXT_ARG;
					break;
				}
				UrlRwValue(&(*pVm),pRw,(const char *)(p + 1),(sxu32)(q - p - 1),(char)cq);
				p = q + 1;
				pRw->iState = URLRW_NEXT_ARG;
				break;
			}
			if( *p == ' ' || *p == '\r' || *p == '\t' || *p == '\n' || *p == '>' ){
				p++;
				RW_EMIT(zStart,p);
				pRw->iState = URLRW_NEXT_ARG;
				break;
			}
			while( p < zEnd && *p != ' ' && *p != '\r' && *p != '\t' && *p != '\n'
			 && *p != '>' && *p != '\'' && *p != '"' ){
				p++;
			}
			if( p >= zEnd ){
				p = zStart;
				goto stop;
			}
			UrlRwValue(&(*pVm),pRw,(const char *)zStart,(sxu32)(p - zStart),0);
			pRw->iState = URLRW_NEXT_ARG;
			break;
		default:
			pRw->iState = URLRW_PLAIN;
			break;
		}
	}
stop:
#undef RW_EMIT
	SyBlobReset(&pRw->sBuf);
	if( zEnd > zStart ){
		SyBlobAppend(&pRw->sBuf,zStart,(sxu32)(zEnd - zStart));
	}
	SyBlobRelease(&sWork);
}
/* The handler: php_url_scanner_output_handler. */
static void UrlRwHandler(ph7_vm *pVm,const char *zIn,sxu32 nIn,int iPhase,SyBlob *pOut)
{
	PH7_UrlRw *pRw = UrlRwState(&(*pVm),0);
	if( pRw == 0 ){
		SyBlobAppend(pOut,zIn,nIn);
		return;
	}
	if( SyBlobLength(&pRw->sUrlApp) == 0 ){
		/* no variables (reset): what was kept back goes first, then this */
		if( SyBlobLength(&pRw->sBuf) > 0 ){
			SyBlobAppend(pOut,SyBlobData(&pRw->sBuf),SyBlobLength(&pRw->sBuf));
			SyBlobReset(&pRw->sBuf);
		}
		SyBlobAppend(pOut,zIn,nIn);
		return;
	}
	SyBlobReset(&pRw->sResult);
	UrlRwScan(&(*pVm),pRw,zIn,nIn);
	SyBlobAppend(pOut,SyBlobData(&pRw->sResult),SyBlobLength(&pRw->sResult));
	SyBlobReset(&pRw->sResult);
	if( iPhase & (PH7_OB_FLUSH|PH7_OB_FINAL) ){
		/* a flush hands on what the scanner kept back, as written */
		SyBlobAppend(pOut,SyBlobData(&pRw->sBuf),SyBlobLength(&pRw->sBuf));
		SyBlobReset(&pRw->sBuf);
		SyBlobReset(&pRw->sAttrVal);
	}
}
/*
 * bool output_add_rewrite_var(string $name, string $value)
 *  The first call starts the "URL-Rewriter" buffer on top of the stack; every
 *  call adds the pair to the URL part (raw-url-encoded, joined by
 *  arg_separator.output) and a hidden input (html-escaped) to the form part.
 */
PH7_PRIVATE int vm_builtin_output_add_rewrite_var(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	int nName = 0,nValue = 0;
	const char *zName = nArg > 0 ? ph7_value_to_string(apArg[0],&nName) : "";
	const char *zValue = nArg > 1 ? ph7_value_to_string(apArg[1],&nValue) : "";
	PH7_UrlRw *pRw = UrlRwState(&(*pVm),1);
	int bStart;
	if( pRw == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	bStart = !pRw->bActive;
	if( bStart ){
		pRw->bActive = 1;
		pRw->iState = URLRW_PLAIN;
	}
	if( SyBlobLength(&pRw->sUrlApp) > 0 ){
		SyBlob sSep;
		SyBlobInit(&sSep,&pVm->sAllocator);
		PH7_VmIniGetStr(&(*pVm),"arg_separator.output",&sSep);
		SyBlobAppend(&pRw->sUrlApp,SyBlobData(&sSep),SyBlobLength(&sSep));
		SyBlobRelease(&sSep);
	}
	SyUriEncodeRaw(zName,(sxu32)nName,PH7_VmBlobConsumer,&pRw->sUrlApp);
	SyBlobAppend(&pRw->sUrlApp,"=",1);
	SyUriEncodeRaw(zValue,(sxu32)nValue,PH7_VmBlobConsumer,&pRw->sUrlApp);
	SyBlobAppend(&pRw->sFormApp,"<input type=\"hidden\" name=\"",sizeof("<input type=\"hidden\" name=\"")-1);
	PH7_HtmlSpecialCharsBlob(&pRw->sFormApp,zName,nName,PH7_ENT_QUOTES|PH7_ENT_SUBSTITUTE,0);
	SyBlobAppend(&pRw->sFormApp,"\" value=\"",sizeof("\" value=\"")-1);
	PH7_HtmlSpecialCharsBlob(&pRw->sFormApp,zValue,nValue,PH7_ENT_QUOTES|PH7_ENT_SUBSTITUTE,0);
	SyBlobAppend(&pRw->sFormApp,"\" />",sizeof("\" />")-1);
	if( bStart ){
		VmObEntry sOb;
		SyZero(&sOb,sizeof(sOb));
		PH7_MemObjInit(pVm,&sOb.sCallback);
		SyBlobInit(&sOb.sOB,&pVm->sAllocator);
		sOb.iFlags = PH7_OB_STDFLAGS;
		sOb.nChunk = 0;
		sOb.nSize = VmObInitSize(&sOb);
		sOb.xNative = UrlRwHandler;
		sOb.zNativeName = "URL-Rewriter";
		if( SySetPut(&pVm->aOB,(const void *)&sOb) == SXRET_OK ){
			ph7_output_consumer *pCons = &pVm->sVmConsumer;
			if( pCons->xConsumer != VmObConsumer ){
				pCons->xDef = pCons->xConsumer;
				pCons->pDefData = pCons->pUserData;
				pCons->xConsumer = VmObConsumer;
				pCons->pUserData = pVm;
			}
		}else{
			PH7_MemObjRelease(&sOb.sCallback);
		}
	}
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/* bool output_reset_rewrite_vars(): both parts emptied; the buffer stays. */
PH7_PRIVATE int vm_builtin_output_reset_rewrite_vars(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	PH7_UrlRw *pRw = UrlRwState(pCtx->pVm,0);
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	if( pRw ){
		SyBlobReset(&pRw->sUrlApp);
		SyBlobReset(&pRw->sFormApp);
	}
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
#else /* PH7_DISABLE_BUILTIN_FUNC: no rewriter in the tiny build */
PH7_PRIVATE void PH7_VmUrlRewriterReset(ph7_vm *pVm)
{
	SXUNUSED(pVm);
}
#endif /* PH7_DISABLE_BUILTIN_FUNC */
