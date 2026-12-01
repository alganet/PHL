/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
#include "compile_int.h"
/*
 * This file implement a thread-safe and full-reentrant compiler for the PH7 engine.
 * That is, routines defined in this file takes a stream of tokens and output
 * PH7 bytecode instructions.
 */
/* Forward declaration */
/*
 * Local utility routines used in the code generation phase.
 */
/*
 * Check if the given name refer to a valid label declared in the given function
 * (NULL = file scope).
 * Return SXRET_OK and write a pointer to that label on success.
 * Any other return value indicates no such label.
 *
 * Labels are scoped PER FUNCTION in php, so the owning function is part of the key:
 * the same name may be declared in as many functions as one likes, and each goto sees
 * only its own. Matching on the name alone made the first declaration win everywhere,
 * which rejected `function a(){ done: } function b(){ goto done; done: }` — ordinary
 * php — as a jump to an undefined label.
 *
 * Also serves PH7_CompileLabel, which asks the same question at DECLARATION time to reject
 * a name its function already declared.
 */
PH7_PRIVATE sxi32 GenStateGetLabel(ph7_gen_state *pGen,SyString *pName,ph7_vm_func *pFunc,Label **ppOut)
{
	Label *aLabel;
	sxu32 n;
	/* Perform a linear scan on the label table */
	aLabel = (Label *)SySetBasePtr(&pGen->aLabel);
	for( n = 0 ; n < SySetUsed(&pGen->aLabel) ; ++n ){
		if( aLabel[n].pFunc == pFunc && SyStringCmp(&aLabel[n].sName,pName,SyMemcmp) == 0 ){
			/* Jump destination found */
			if( ppOut ){
				*ppOut = &aLabel[n];
			}
			return SXRET_OK;
		}
	}
	/* No such destination */
	return SXERR_NOTFOUND;
}
/*
 * Fetch a block that correspond to the given criteria from the stack of
 * compiled blocks.
 * Return a pointer to that block on success. NULL otherwise.
 */
/*
 * Is the declaration the generator is standing on CONDITIONAL -- php's "not early
 * bound"? A `function` or `class` written at the top level of a unit is bound when
 * the unit compiles, and one written anywhere else -- inside an `if`, a loop, a
 * `try`, another function's body -- is bound when execution REACHES it, and not
 * before.
 *
 * The difference is not academic: `if (!function_exists('mb_convert_encoding')) {
 * function mb_convert_encoding(...) {...} }` is how every symfony/polyfill-* package
 * is written, and binding that body unconditionally REPLACED the engine's own
 * builtin with the polyfill -- in a tree that has one, which is nearly every real
 * project. `if (false) { function f(){} }` declared `f` too.
 */
PH7_PRIVATE int GenStateDeclIsConditional(ph7_gen_state *pGen)
{
	GenBlock *pBlock = pGen->pCurrent;
	/* A plain `{ }` at the top level, and a braced namespace's body, are still
	 * the top level to php. */
	while( pBlock != 0 && (pBlock->iFlags & GEN_BLOCK_TOPLIST) ){
		pBlock = pBlock->pParent;
	}
	return pBlock != 0 && (pBlock->iFlags & GEN_BLOCK_GLOBAL) == 0;
}

PH7_PRIVATE GenBlock * GenStateFetchBlock(GenBlock *pCurrent,sxi32 iBlockType,sxi32 iCount)
{
	GenBlock *pBlock = pCurrent;
	for(;;){
		if( pBlock->iFlags & iBlockType ){
			iCount--; /* Decrement nesting level */
			if( iCount < 1 ){
				/* Block meet with the desired criteria */
				return pBlock;
			}
		}
		/* Point to the upper block */
		pBlock = pBlock->pParent;
		if( pBlock == 0 || (pBlock->iFlags & (GEN_BLOCK_PROTECTED|GEN_BLOCK_FUNC)) ){
			/* Forbidden */
			break;
		}
	}
	/* No such block */
	return 0;
}
/*
 * Initialize a freshly allocated block instance.
 */
static void GenStateInitBlock(
	ph7_gen_state *pGen, /* Code generator state */
	GenBlock *pBlock,    /* Target block */
	sxi32 iType,         /* Block type [i.e: loop, conditional, function body, etc.]*/
	sxu32 nFirstInstr,   /* First instruction to compile */
	void *pUserData      /* Upper layer private data */
	)
{
	/* Initialize block fields */
	pBlock->nFirstInstr = nFirstInstr;
	pBlock->pUserData   = pUserData;
	pBlock->pGen        = pGen;
	pBlock->iFlags      = iType;
	pBlock->pParent     = 0;
	SySetInit(&pBlock->aJumpFix,&pGen->pVm->sAllocator,sizeof(JumpFixup));
	SySetInit(&pBlock->aPostContFix,&pGen->pVm->sAllocator,sizeof(JumpFixup));
}
/*
 * Allocate a new block instance.
 * Return SXRET_OK and write a pointer to the new instantiated block
 * on success.Otherwise generate a compile-time error and abort
 * processing on failure.
 */
PH7_PRIVATE sxi32 GenStateEnterBlock(
	ph7_gen_state *pGen,  /* Code generator state */
	sxi32 iType,          /* Block type [i.e: loop, conditional, function body, etc.]*/
	sxu32 nFirstInstr,    /* First instruction to compile */
	void *pUserData,      /* Upper layer private data */
	GenBlock **ppBlock    /* OUT: instantiated block */
	)
{
	GenBlock *pBlock;
	/* Allocate a new block instance */
	pBlock = (GenBlock *)SyMemBackendPoolAlloc(&pGen->pVm->sAllocator,sizeof(GenBlock));
	if( pBlock == 0 ){
		/* If the supplied memory subsystem is so sick that we are unable to allocate
		 * a tiny chunk of memory, there is no much we can do here.
		 */
		PH7_GenCompileError(&(*pGen),E_ERROR,1,"Fatal, PH7 engine is running out-of-memory");
		/* Abort processing immediately */
		return SXERR_ABORT;
	}
	/* Zero the structure */
	SyZero(pBlock,sizeof(GenBlock));
	GenStateInitBlock(&(*pGen),pBlock,iType,nFirstInstr,pUserData);
	/* Link to the parent block */
	pBlock->pParent = pGen->pCurrent;
	/* A loop or switch gets an id, and remembers the loop it nests inside, so a goto's
	 * and a label's positions can be compared after compilation (see aLoopParent). */
	if( iType & (GEN_BLOCK_LOOP|GEN_BLOCK_SWITCH) ){
		sxu32 nParent = pGen->nCurLoopId;
		pGen->nLoopId++;
		SySetPut(&pGen->aLoopParent,(const void *)&nParent);
		pBlock->nLoopId = pGen->nLoopId;
		pBlock->nOuterLoopId = nParent;
		pGen->nCurLoopId = pGen->nLoopId;
	}
	/* A try/catch/finally block gets a scope id, and remembers the scope it nests inside,
	 * so the chain between any two points can be walked after compilation (aScope). Every
	 * other block simply inherits the scope in effect. */
	pBlock->nOuterScopeId = pGen->nCurScopeId;
	pBlock->nScopeId = pGen->nCurScopeId;
	if( iType & GEN_BLOCK_EXCEPTION ){
		GenScope sScope;
		sScope.nParent = pGen->nCurScopeId;
		sScope.pUserData = pUserData;
		sScope.pTry = (iType & (GEN_BLOCK_FINALLY|GEN_BLOCK_DETACHED)) ? 0 : pUserData;
		if( iType & GEN_BLOCK_FINALLY ){
			sScope.iKind = GEN_SCOPE_FINALLY;
		}else if( iType & GEN_BLOCK_DETACHED ){
			sScope.iKind = GEN_SCOPE_DETACHED;
		}else{
			/* A try. pUserData is its ph7_exception, which every try-block site passes at
			 * ENTRY precisely so this can classify it. */
			sScope.iKind = (GenStateInlineTryCatch(pGen)
				|| (pUserData && ((ph7_exception *)pUserData)->iInlined))
				? GEN_SCOPE_TRY_INLINE : GEN_SCOPE_TRY;
		}
		if( SySetPut(&pGen->aScope,(const void *)&sScope) == SXRET_OK ){
			pBlock->nScopeId = SySetUsed(&pGen->aScope);
			pGen->nCurScopeId = pBlock->nScopeId;
		}
	}
	/* Mark as the current block */
	pGen->pCurrent = pBlock;
	if( ppBlock ){
		/* Write a pointer to the new instance */
		*ppBlock = pBlock;
	}
	return SXRET_OK;
}
/*
 * Release block fields without freeing the whole instance.
 */
static void GenStateReleaseBlock(GenBlock *pBlock)
{
	SySetRelease(&pBlock->aPostContFix);
	SySetRelease(&pBlock->aJumpFix);
}
/*
 * Release a block.
 */
static void GenStateFreeBlock(GenBlock *pBlock)
{
	ph7_gen_state *pGen = pBlock->pGen;
	GenStateReleaseBlock(&(*pBlock));
	/* Free the instance */
	SyMemBackendPoolFree(&pGen->pVm->sAllocator,pBlock);
}
/*
 * POP and release a block from the stack of compiled blocks.
 */
PH7_PRIVATE sxi32 GenStateLeaveBlock(ph7_gen_state *pGen,GenBlock **ppBlock)
{
	GenBlock *pBlock = pGen->pCurrent;
	if( pBlock == 0 ){
		/* No more block to pop */
		return SXERR_EMPTY;
	}
	if( pBlock->iFlags & (GEN_BLOCK_LOOP|GEN_BLOCK_SWITCH) ){
		pGen->nCurLoopId = pBlock->nOuterLoopId;
	}
	if( pBlock->iFlags & GEN_BLOCK_EXCEPTION ){
		pGen->nCurScopeId = pBlock->nOuterScopeId;
	}
	/* Point to the upper block */
	pGen->pCurrent = pBlock->pParent;
	if( ppBlock ){
		/* Write a pointer to the popped block */
		*ppBlock = pBlock;
	}else{
		/* Safely release the block */
		GenStateFreeBlock(&(*pBlock));
	}
	return SXRET_OK;
}
/*
 * PHP-parity redeclaration guard.
 *
 * PHP raises a fatal "Cannot redeclare ..." when a class/interface/trait/enum
 * or a function is declared a second time. PHL hoists every declaration into
 * the VM at compile time (so `if(false){class C{}}` already makes C exist), and
 * historically it silently *overwrote* duplicates. We reproduce PHP for the
 * case that matters and that real code hits: a declaration that is
 * UNCONDITIONAL and at file top level, whose name is already bound by another
 * unconditional top-level declaration (or by a builtin). Conditional
 * declarations (inside if/loops/switch/try or nested in a function) are left
 * hoisting as before, so the `if(!class_exists('C')){class C{}}` and
 * `if(false){class C{}} class C{}` guard idioms keep working.
 *
 * Included files compile at include time (i.e. at run time relative to the main
 * script), so this compile-time check surfaces the fatal at the same moment PHP
 * does for the cross-include case too.
 */
PH7_PRIVATE int GenStateUnconditionalTopLevel(ph7_gen_state *pGen)
{
	GenBlock *pBlock = pGen->pCurrent;
	while( pBlock ){
		if( pBlock->iFlags & (GEN_BLOCK_COND|GEN_BLOCK_LOOP|GEN_BLOCK_FUNC|GEN_BLOCK_SWITCH|GEN_BLOCK_EXCEPTION) ){
			return 0; /* conditional / nested */
		}
		if( pBlock->iFlags & GEN_BLOCK_GLOBAL ){
			return 1; /* reached the global block with no conditional ancestor */
		}
		pBlock = pBlock->pParent;
	}
	return 1;
}
/*
 * Guard a top-level function about to be installed. Same contract as the class
 * guard above.
 */
PH7_PRIVATE sxi32 GenStateGuardFuncRedeclaration(ph7_gen_state *pGen,ph7_vm_func *pFunc)
{
	SyHashEntry *pEntry;
	if( !GenStateUnconditionalTopLevel(pGen) ){
		return SXRET_OK;
	}
	pFunc->iFlags |= VM_FUNC_BOUND;
	if( pGen->pVm->bCompilingBuiltin ){
		return SXRET_OK;
	}
	/* An INTERNAL function of this name makes the declaration php's fatal, and every
	 * one of them can be seen from here: PH7_VmInit registers the whole host table
	 * before a program compiles, the way php has its own before it compiles. php
	 * names no previous declaration for this arm -- an internal function has no file
	 * and no line to name -- so the sentence is the short one.
	 *
	 * The bCompilingBuiltin early-return above keeps the prelude itself exempt: ~22
	 * builtins ARE embedded PHP, and each of them declares its own name. */
	if( PH7_VmNameIsInternalFunc(pGen->pVm,pFunc->sName.zString,pFunc->sName.nByte) ){
		PH7_GenCompileError(pGen,E_ERROR,pFunc->nLine,
			"Cannot redeclare function %z()",&pFunc->sName);
		return SXERR_ABORT;
	}
	pEntry = SyHashGet(&pGen->pVm->hFunction,(const void *)pFunc->sName.zString,pFunc->sName.nByte);
	if( pEntry ){
		ph7_vm_func *pPrev = (ph7_vm_func *)pEntry->pUserData;
		while( pPrev ){
			if( pPrev->iFlags & VM_FUNC_BOUND ){
				if( pPrev->sFile.nByte > 0 ){
					PH7_GenCompileError(pGen,E_ERROR,pFunc->nLine,
						"Cannot redeclare function %z() (previously declared in %.*s:%u)",
						&pFunc->sName,pPrev->sFile.nByte,pPrev->sFile.zString,pPrev->nLine);
				}else{
					PH7_GenCompileError(pGen,E_ERROR,pFunc->nLine,
						"Cannot redeclare function %z()",&pFunc->sName);
				}
				return SXERR_ABORT;
			}
			pPrev = pPrev->pNextName;
		}
	}
	return SXRET_OK;
}
/*
 * Emit a forward jump.
 * Notes on forward jumps
 *  Compilation of some PHP constructs such as if,for,while and the logical or
 *  (||) and logical and (&&) operators in expressions requires the
 *  generation of forward jumps.
 *  Since the destination PC target of these jumps isn't known when the jumps
 *  are emitted, we record each forward jump in an instance of the following
 *  structure. Those jumps are fixed later when the jump destination is resolved.
 */
PH7_PRIVATE sxi32 GenStateNewJumpFixup(GenBlock *pBlock,sxi32 nJumpType,sxu32 nInstrIdx)
{
	JumpFixup sJumpFix;
	sxi32 rc;
	/* Init the JumpFixup structure */
	sJumpFix.nJumpType = nJumpType;
	sJumpFix.nInstrIdx = nInstrIdx;
	/* Remember which bytecode array the emitted instruction lives in: the block whose
	 * table this lands in may be resolved after a container swap (see JumpFixup). */
	sJumpFix.pContainer = PH7_VmGetByteCodeContainer(pBlock->pGen->pVm);
	/* Insert in the jump fixup table */
	rc = SySetPut(&pBlock->aJumpFix,(const void *)&sJumpFix);
	return rc;
}
/*
 * TRUE when the body being compiled has its try/catch/finally compiled INLINE
 * (ROOT C, generator bodies) rather than into detached mini-programs.
 */
PH7_PRIVATE int GenStateInlineTryCatch(ph7_gen_state *pGen)
{
	return pGen->bInGenerator && pGen->pVm->bInlineTryCatch;
}
/*
 * Outside a generator a try compiles inline only where a goto may land in one of
 * its catch bodies (see GenStateTryCatchHasLabel), and then so does every try
 * nested in it, so that no detached try ever sits under an inline one in the
 * same bytecode. Answers 1 when the code being compiled sits in such a try (its
 * body or a catch) with no DETACHED catch body anywhere above; *pbDetached, when
 * given, says whether a detached body is above at all -- a try with a finally is
 * not inlined there, since a return in a detached body parks its value rather
 * than reaching the OP_DONE whose drain runs an inline finally.
 */
PH7_PRIVATE int GenStateInInlineTry(ph7_gen_state *pGen,int *pbDetached)
{
	GenScope *aScope = (GenScope *)SySetBasePtr(&pGen->aScope);
	sxu32 nUsed = SySetUsed(&pGen->aScope);
	sxu32 nCur = pGen->nCurScopeId;
	int bInline = 0;
	if( pbDetached ){
		*pbDetached = 0;
	}
	while( nCur != 0 && nCur <= nUsed ){
		if( aScope[nCur - 1].iKind == GEN_SCOPE_DETACHED ){
			if( pbDetached ){
				*pbDetached = 1;
			}
			return 0;
		}
		if( aScope[nCur - 1].iKind == GEN_SCOPE_TRY_INLINE ){
			bInline = 1;
		}
		nCur = aScope[nCur - 1].nParent;
	}
	return bInline;
}
/*
 * Walk the scope chain from nFrom (where a jump is) out to nTo (where it lands) and
 * describe what it crosses. One walk serves `break`, `continue` and `goto` alike,
 * because they all ask the same question of the same chain — only the two endpoints
 * differ, and for a goto they are not both known until compilation ends.
 *
 * Returns TRUE when nTo was actually reached, i.e. the target's scope ENCLOSES the
 * jump. FALSE means the target sits inside a try/catch the jump is not in — jumping
 * into one, which PHL cannot express (its handler is pushed by the try's
 * OP_LOAD_EXCEPTION, and a catch body is a mini-program entered at instruction 0).
 * Depth counting cannot answer this: two sibling trys have the same depth.
 *
 * What is counted, for the opcode the caller then picks:
 *  nDet    — DETACHED catch/finally bodies left. Each is its own bytecode array, so a
 *            jump out of one cannot be a plain OP_JMP: it parks and travels out through
 *            one OP_POP_EXCEPTION landing pad per boundary (OP_CATCH_JMP);
 *  nTry    — legacy trys left whose OP_POP_EXCEPTION the jump SKIPS, so nothing else
 *            would run their finally. Trys BELOW the first boundary do not qualify: a
 *            break/continue emits their OP_POP_EXCEPTION right here (bEmitPops), and a
 *            goto drains them where it parks — hence the reset when one is reached;
 *  nInline — ROOT C inline trys left. Their finallys are driven by VmFinallyAdvance,
 *            not by the aException drain, so they are crossed with OP_SET_FINALLY_JMP;
 *  nFinally — `finally` bodies left, which php forbids outright. When this is non-zero the
 *            three above are NOT computed: callers must test it first and reject.
 */
PH7_PRIVATE int GenStateJumpScope(ph7_gen_state *pGen,sxu32 nFrom,sxu32 nTo,int bEmitPops,
	GenJumpScope *pScope)
{
	GenScope *aScope = (GenScope *)SySetBasePtr(&pGen->aScope);
	sxu32 nUsed = SySetUsed(&pGen->aScope);
	sxu32 nCur = nFrom;
	SyZero(pScope,sizeof(*pScope));
	while( nCur != nTo ){
		GenScope *pScopeEnt;
		if( nCur == 0 || nCur > nUsed ){
			return FALSE; /* ran off the top without meeting nTo */
		}
		pScopeEnt = &aScope[nCur - 1];
		if( pScopeEnt->iKind == GEN_SCOPE_FINALLY ){
			/* php: `jump out of a finally block is disallowed`. Counted rather than
			 * rejected here because the caller owns the diagnostic and its line — but
			 * ONLY counted: the jump is illegal, so the other three fields are left as
			 * they are rather than pretending to describe a crossing that will never be
			 * emitted. (They could not be right anyway: this kind covers both the legacy
			 * detached finally and the generator's INLINE one, which is not a separate
			 * bytecode container.) Every caller tests nFinally first. A jump that stays
			 * INSIDE the finally never reaches this scope, so it stays legal. */
			pScope->nFinally++;
		}else if( pScopeEnt->iKind == GEN_SCOPE_DETACHED ){
			if( pScope->nDet == 0 ){
				pScope->nTry = 0;    /* below the first boundary: not the landing pad's */
				pScope->nInline = 0;
			}
			pScope->nDet++;
		}else if( pScopeEnt->iKind == GEN_SCOPE_TRY_INLINE ){
			pScope->nInline++;
		}else if( pScope->nDet == 0 && bEmitPops ){
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_POP_EXCEPTION,0,0,pScopeEnt->pUserData,0);
		}else{
			pScope->nTry++;
		}
		nCur = pScopeEnt->nParent;
	}
	return TRUE;
}
/*
 * Does a jump from scope nFrom to a label in scope nTo land inside a `finally`
 * the jump is not in -- php's one refusal of a jump INTO a block?
 */
static int GenStateJumpEntersFinally(ph7_gen_state *pGen,sxu32 nFrom,sxu32 nTo)
{
	GenScope *aScope = (GenScope *)SySetBasePtr(&pGen->aScope);
	sxu32 nUsed = SySetUsed(&pGen->aScope);
	sxu32 nCur;
	for( nCur = nTo ; nCur != 0 && nCur <= nUsed ; nCur = aScope[nCur - 1].nParent ){
		sxu32 nAnc;
		for( nAnc = nFrom ; nAnc != 0 && nAnc <= nUsed && nAnc != nCur ; nAnc = aScope[nAnc - 1].nParent ){}
		if( nAnc == nCur ){
			return 0;   /* the scope both are in: nothing below it was entered */
		}
		if( aScope[nCur - 1].iKind == GEN_SCOPE_FINALLY ){
			return 1;
		}
	}
	return 0;
}
/*
 * Pick the jump opcode for a crossing described by GenStateJumpScope, and its iP1.
 * Shared by break/continue (which know their target at emit time) and goto (which
 * settles this in GenStateFixGoto, once the label fixes the counts).
 */
PH7_PRIVATE sxi32 GenStateScopeJumpOp(const GenJumpScope *pCross,sxi32 *piP1)
{
	if( pCross->nDet > 0 || pCross->nTry > 0 ){
		*piP1 = PH7_CATCH_JMP_P1(pCross->nDet,pCross->nTry);
		return PH7_OP_CATCH_JMP;
	}
	if( pCross->nInline > 0 ){
		*piP1 = (sxi32)pCross->nInline;
		return PH7_OP_SET_FINALLY_JMP;
	}
	*piP1 = 0;
	return PH7_OP_JMP;
}
/*
 * Resolve a recorded fixup to its VM instruction, in the container it was emitted
 * into (see JumpFixup.pContainer) rather than whichever one is current now.
 */
PH7_PRIVATE VmInstr * GenStateFixupInstr(const JumpFixup *pFix)
{
	return (VmInstr *)SySetAt(pFix->pContainer,pFix->nInstrIdx);
}
/*
 * Fix a forward jump now the jump destination is resolved.
 * Return the total number of fixed jumps.
 * Notes on forward jumps:
 *  Compilation of some PHP constructs such as if,for,while and the logical or
 *  (||) and logical and (&&) operators in expressions requires the
 *  generation of forward jumps.
 *  Since the destination PC target of these jumps isn't known when the jumps
 *  are emitted, we record each forward jump in an instance of the following
 *  structure.Those jumps are fixed later when the jump destination is resolved.
 */
PH7_PRIVATE sxu32 GenStateFixJumps(GenBlock *pBlock,sxi32 nJumpType,sxu32 nJumpDest)
{
	JumpFixup *aFix;
	VmInstr *pInstr;
	sxu32 nFixed;
	sxu32 n;
	/* Point to the jump fixup table */
	aFix = (JumpFixup *)SySetBasePtr(&pBlock->aJumpFix);
	/* Fix the desired jumps */
	for( nFixed = n = 0 ; n < SySetUsed(&pBlock->aJumpFix) ; ++n ){
		if( aFix[n].nJumpType < 0 ){
			/* Already fixed */
			continue;
		}
		if( nJumpType > 0 && aFix[n].nJumpType != nJumpType ){
			/* Not of our interest */
			continue;
		}
		/* Point to the instruction to fix */
		pInstr = GenStateFixupInstr(&aFix[n]);
		if( pInstr ){
			pInstr->iP2 = nJumpDest;
			nFixed++;
			/* Mark as fixed */
			aFix[n].nJumpType = -1;
		}
	}
	/* Total number of fixed jumps */
	return nFixed;
}
/*
 * Does a jump from scope nFrom out to scope nTo leave a try (or one of its catch
 * bodies) that has a `finally`? Asked once every try is compiled.
 */
static int GenStateFinallyBetween(ph7_gen_state *pGen,sxu32 nFrom,sxu32 nTo)
{
	GenScope *aScope = (GenScope *)SySetBasePtr(&pGen->aScope);
	sxu32 nScope = nFrom;
	while( nScope != 0 && nScope != nTo && nScope <= SySetUsed(&pGen->aScope) ){
		GenScope *pEnt = &aScope[nScope - 1];
		if( pEnt->pTry && ((ph7_exception *)pEnt->pTry)->iHasFinally ){
			return 1;
		}
		nScope = pEnt->nParent;
	}
	return 0;
}
/*
 * php lets a goto land INSIDE a try (its handlers are instruction ranges), where PHL
 * pushes a try's handler with the OP_LOAD_EXCEPTION at its entry. For the plain shape --
 * the goto's own scope encloses the label's, and every scope entered on the way is an
 * ordinary try of this array -- the jump goes through a pad appended to the goto's
 * array that enters those trys the way their entry does (each OP_LOAD_EXCEPTION again,
 * outermost first) and then jumps to the label. The pad opens with a jump over itself,
 * so nothing ever falls into it. TRUE when the goto was routed so; FALSE leaves it for
 * the caller's refusal (into a DETACHED catch body, which runs as a mini-program of its
 * own -- a try whose catch body declares a label compiles inline unless it has a
 * finally, see GenStateTryCatchHasLabel -- or a goto that also leaves a scope on its
 * way in).
 */
static int GenStateGotoIntoTry(ph7_gen_state *pGen,JumpFixup *pJump,Label *pLabel,
	sxu32 nFrom,const GenJumpScope *pLeave)
{
	GenScope *aScope = (GenScope *)SySetBasePtr(&pGen->aScope);
	sxu32 nUsed = SySetUsed(&pGen->aScope);
	sxu32 aEnter[32];
	sxi32 aLand[32];
	sxu32 nEnter = 0,nCur,k,i,nInstr,nStart;
	VmInstr *pGoto = GenStateFixupInstr(pJump);
	VmInstr *aIn;
	SySet *pSave,*pCont;
	if( pGoto == 0 || (pGoto->iOp != PH7_OP_JMP && !(pLeave && pGoto->iOp == PH7_OP_CATCH_JMP)) ){
		return FALSE;
	}
	for( nCur = pLabel->nScopeId ; nCur != nFrom ; nCur = aScope[nCur - 1].nParent ){
		if( nCur == 0 || nCur > nUsed || nEnter >= SX_ARRAYSIZE(aEnter) ){
			return FALSE;   /* the goto's scope does not enclose the label's */
		}
		/* a legacy try or a generator's inline one: both are entered by an
		 * OP_LOAD_EXCEPTION naming their record */
		if( (aScope[nCur - 1].iKind != GEN_SCOPE_TRY && aScope[nCur - 1].iKind != GEN_SCOPE_TRY_INLINE)
		 || aScope[nCur - 1].pUserData == 0 ){
			return FALSE;
		}
		aEnter[nEnter++] = nCur;
	}
	if( nEnter == 0 ){
		return FALSE;
	}
	/* each entered try's landing pad, from its own OP_LOAD_EXCEPTION -- in the
	 * LABEL's array, which is where a leaving goto's destination indexes (a goto
	 * out of a catch body travels out of its own mini-program to get there) */
	pCont = pLeave ? pLabel->pContainer : pJump->pContainer;
	if( pCont == 0 ){
		return FALSE;
	}
	aIn = (VmInstr *)SySetBasePtr(pCont);
	nInstr = SySetUsed(pCont);
	for( k = 0 ; k < nEnter ; ++k ){
		void *pExc = aScope[aEnter[k] - 1].pUserData;
		for( i = 0 ; i < nInstr ; ++i ){
			if( aIn[i].iOp == PH7_OP_LOAD_EXCEPTION && aIn[i].p3 == pExc ){
				break;
			}
		}
		if( i >= nInstr ){
			return FALSE;
		}
		aLand[k] = aIn[i].iP2;
	}
	pSave = PH7_VmGetByteCodeContainer(pGen->pVm);
	PH7_VmSetByteCodeContainer(pGen->pVm,pCont);
	nStart = PH7_VmInstrLength(pGen->pVm);
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_JMP,0,(sxi32)(nStart + nEnter + 2),0,0);
	for( k = nEnter ; k > 0 ; --k ){
		/* aEnter runs innermost first: enter the outermost try first. A scope
		 * that is one of the try's CATCH bodies (an inline catch, registered
		 * after the try's own body under the same record) is entered as the
		 * throw path leaves it, in-catch: P1 1. */
		void *pExc = aScope[aEnter[k - 1] - 1].pUserData;
		sxi32 iInCatch = 0;
		for( i = 0 ; i + 1 < aEnter[k - 1] ; ++i ){
			if( aScope[i].pUserData == pExc ){
				iInCatch = 1;
				break;
			}
		}
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOAD_EXCEPTION,iInCatch,aLand[k - 1],pExc,0);
	}
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_JMP,0,(sxi32)pLabel->nJumpDest,0,0);
	PH7_VmSetByteCodeContainer(pGen->pVm,pSave);
	/* (the emit may have grown the array: fetch the goto again) */
	pGoto = GenStateFixupInstr(pJump);
	if( pGoto ){
		pGoto->iP2 = (sxi32)(nStart + 1);
		if( pLeave ){
			/* the scopes the goto LEAVES on its way to the pad (a try whose finally
			 * runs first): the crossing picks the opcode, as for any leaving jump */
			sxi32 iP1 = 0;
			pGoto->iOp = (sxu8)GenStateScopeJumpOp(pLeave,&iP1);
			pGoto->iP1 = iP1;
		}
	}
	return TRUE;
}
/*
 * php ends a foreach's walk that a jump leaves AFTER the `finally` of a try the
 * jump crosses -- the walk's free sits past that finally. Here the frees are
 * emitted before the jump: move the ones still live between nFirst and the jump
 * (innermost first) into a stub that the jump lands on once the finally has run,
 * and from there on to where it was going. Only for a legacy try crossing that
 * leaves no detached body (the stub must index the same array as the target).
 * Answers FALSE when the shape does not allow it; the caller neuters instead.
 */
/* How many try scopes lie between nFrom (inner) and nTo (an enclosing scope). */
static sxu32 GenStateTrysBetween(ph7_gen_state *pGen,sxu32 nFrom,sxu32 nTo)
{
	GenScope *aScope = (GenScope *)SySetBasePtr(&pGen->aScope);
	sxu32 nUsed = SySetUsed(&pGen->aScope);
	sxu32 n = 0;
	while( nFrom != 0 && nFrom != nTo && nFrom <= nUsed ){
		if( aScope[nFrom - 1].iKind == GEN_SCOPE_TRY ){
			n++;
		}
		nFrom = aScope[nFrom - 1].nParent;
	}
	return n;
}
static int GenStateDeferLoopFrees(ph7_gen_state *pGen,SySet *pCont,sxu32 nFirst,sxu32 nJumpIdx,
	sxu32 nJumpScope)
{
	VmInstr *aIn,*pJmp;
	VmInstr aMove[32];
	sxu32 nMove = 0,i,nStart,nTarget;
	SySet *pSave;
	if( pCont == 0 || nJumpIdx >= SySetUsed(pCont) || nFirst >= nJumpIdx ){
		return FALSE;
	}
	aIn = (VmInstr *)SySetBasePtr(pCont);
	pJmp = &aIn[nJumpIdx];
	if( pJmp->iOp == PH7_OP_JMP ){
		/* A break/continue runs the crossed trys' finallys inline, with the
		 * POP_EXCEPTIONs it emitted between its frees and its jump: the run is
		 * this statement's own, so the live frees simply move to just before the
		 * jump (their order kept), after the finallys */
		/* ... each after the finallys of the trys INSIDE its foreach (the
		 * POP_EXCEPTIONs run innermost first), before those outside it */
		VmInstr aPop[32];
		sxu32 aAfter[32];
		sxu32 nPop = 0,o,j;
		for( i = nFirst ; i < nJumpIdx ; ++i ){
			if( aIn[i].iOp == PH7_OP_FOREACH_FREE && aIn[i].p3 != 0 ){
				if( nMove >= SX_ARRAYSIZE(aMove) ){
					return FALSE;
				}
				aAfter[nMove] = GenStateTrysBetween(&(*pGen),nJumpScope,(sxu32)aIn[i].iP1);
				aMove[nMove] = aIn[i];
				aMove[nMove].iP1 = 0;
				aMove[nMove].iP2 = (sxu32)-1;   /* (settled: see the caller) */
				nMove++;
			}else if( aIn[i].iOp == PH7_OP_POP_EXCEPTION ){
				if( nPop >= SX_ARRAYSIZE(aPop) ){
					return FALSE;
				}
				aPop[nPop++] = aIn[i];
			}else if( aIn[i].iOp == PH7_OP_FOREACH_FREE ){
				aPop[nPop++] = aIn[i];   /* (a neutered free: order is free) */
				if( nPop > SX_ARRAYSIZE(aPop) - 1 ){
					return FALSE;
				}
			}else{
				return FALSE;            /* not this statement's run alone */
			}
		}
		if( nMove == 0 || nPop == 0 ){
			return FALSE;
		}
		o = nFirst;
		for( j = 0 ; j <= nPop ; ++j ){
			for( i = 0 ; i < nMove ; ++i ){
				if( aAfter[i] == j || (j == nPop && aAfter[i] > nPop) ){
					aIn[o++] = aMove[i];
				}
			}
			if( j < nPop ){
				aIn[o++] = aPop[j];
			}
		}
		return TRUE;
	}
	if( pJmp->iOp != PH7_OP_CATCH_JMP || PH7_CATCH_JMP_LEVELS(pJmp->iP1) != 0 ){
		return FALSE;
	}
	{
		/* The frees sit at different depths when the jump crosses several trys
		 * with foreaches between them: php frees each after the finally of the
		 * trys inside it. The crossing then runs as a CHAIN of hops, one try
		 * each, with the frees of that depth between them -- the handlers are a
		 * stack here, so a stub past the first hop is still inside the next try. */
		sxu32 nCross = PH7_CATCH_JMP_CROSS(pJmp->iP1);
		sxu32 aDepth[32];
		int bChain = 0;
		for( i = nFirst ; i < nJumpIdx ; ++i ){
			if( aIn[i].iOp == PH7_OP_FOREACH_FREE && aIn[i].p3 != 0 ){
				sxu32 k = GenStateTrysBetween(&(*pGen),nJumpScope,(sxu32)aIn[i].iP1);
				if( nMove >= SX_ARRAYSIZE(aMove) || k == 0 || k > nCross ){
					return FALSE;
				}
				if( k != nCross ){
					bChain = 1;
				}
				aDepth[nMove] = k;
				aMove[nMove] = aIn[i];
				aMove[nMove].iP1 = 0;
				aMove[nMove].iP2 = 0;
				nMove++;
			}
		}
		if( nMove == 0 ){
			return FALSE;
		}
		if( bChain ){
			sxu32 j,nSeg;
			nTarget = (sxu32)pJmp->iP2;
			pSave = PH7_VmGetByteCodeContainer(pGen->pVm);
			PH7_VmSetByteCodeContainer(pGen->pVm,pCont);
			nStart = PH7_VmInstrLength(pGen->pVm);
			/* the stub's length: one jump over it, the frees, a hop per try but
			 * the first (the original jump is that one), and the final jump */
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_JMP,0,(sxi32)(nStart + 1 + nMove + nCross),0,0);
			nSeg = nStart + 1;
			for( j = 1 ; j <= nCross ; ++j ){
				for( i = 0 ; i < nMove ; ++i ){
					if( aDepth[i] == j ){
						PH7_VmEmitInstr(pGen->pVm,PH7_OP_FOREACH_FREE,0,0,aMove[i].p3,0);
					}
				}
				if( j < nCross ){
					/* the next hop: one more try left, landing on what follows */
					sxu32 nHere = PH7_VmInstrLength(pGen->pVm);
					PH7_VmEmitInstr(pGen->pVm,PH7_OP_CATCH_JMP,(sxi32)PH7_CATCH_JMP_P1(0,1),
						(sxi32)(nHere + 1),0,0);
				}else{
					PH7_VmEmitInstr(pGen->pVm,PH7_OP_JMP,0,(sxi32)nTarget,0,0);
				}
			}
			PH7_VmSetByteCodeContainer(pGen->pVm,pSave);
			aIn = (VmInstr *)SySetBasePtr(pCont);
			aIn[nJumpIdx].iP1 = (sxi32)PH7_CATCH_JMP_P1(0,1);   /* the first hop */
			aIn[nJumpIdx].iP2 = (sxi32)nSeg;
			for( i = nFirst ; i < nJumpIdx ; ++i ){
				if( aIn[i].iOp == PH7_OP_FOREACH_FREE ){
					aIn[i].p3 = 0;
				}
			}
			return TRUE;
		}
		nMove = 0;   /* (one depth: the single stub below) */
	}
	for( i = nFirst ; i < nJumpIdx ; ++i ){
		if( aIn[i].iOp == PH7_OP_FOREACH_FREE && aIn[i].p3 != 0 ){
			if( nMove >= SX_ARRAYSIZE(aMove) ){
				return FALSE;
			}
			aMove[nMove] = aIn[i];
			aMove[nMove].iP1 = 0;
			aMove[nMove].iP2 = 0;
			nMove++;
		}
	}
	if( nMove == 0 ){
		return FALSE;
	}
	nTarget = (sxu32)pJmp->iP2;
	pSave = PH7_VmGetByteCodeContainer(pGen->pVm);
	PH7_VmSetByteCodeContainer(pGen->pVm,pCont);
	nStart = PH7_VmInstrLength(pGen->pVm);
	/* the stub opens with a jump over itself, so nothing falls into it */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_JMP,0,(sxi32)(nStart + nMove + 2),0,0);
	for( i = 0 ; i < nMove ; ++i ){
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_FOREACH_FREE,0,0,aMove[i].p3,0);
	}
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_JMP,0,(sxi32)nTarget,0,0);
	PH7_VmSetByteCodeContainer(pGen->pVm,pSave);
	/* (the emits may have grown the array) */
	aIn = (VmInstr *)SySetBasePtr(pCont);
	aIn[nJumpIdx].iP2 = (sxi32)(nStart + 1);
	for( i = nFirst ; i < nJumpIdx ; ++i ){
		if( aIn[i].iOp == PH7_OP_FOREACH_FREE ){
			aIn[i].p3 = 0;
		}
	}
	return TRUE;
}
/*
 * Fix a 'goto' now the jump destination is resolved.
 * The goto statement can be used to jump to another section
 * in the program.
 * Refer to the routine responsible of compiling the goto
 * statement for more information.
 */
PH7_PRIVATE sxi32 GenStateFixGoto(ph7_gen_state *pGen,sxu32 nOfft)
{
	JumpFixup *pJump,*aJumps;
	GenJumpScope sCross;
	Label *pLabel;
	VmInstr *pInstr;
	sxu32 nDeferFrom = 0;
	int bPad;
	sxi32 rc;
	sxu32 n;
	/* Point to the goto table */
	aJumps = (JumpFixup *)SySetBasePtr(&pGen->aGoto);
	/* Fix */
	for( n = nOfft ; n < SySetUsed(&pGen->aGoto) ; ++n ){
		pJump = &aJumps[n];
		if( pJump->nJumpType == GEN_FIX_LOOP_FREE ){
			/* A break/continue's free (see GenStateLoopJumpOp): inert when a try whose
			 * finally the jump runs lies between the jump and the foreach. */
			VmInstr *pFree = GenStateFixupInstr(pJump);
			if( pFree && pFree->iOp == PH7_OP_FOREACH_FREE && pFree->iP2 == (sxu32)-1 ){
				/* moved past the finallys by an earlier record of the same jump */
				pFree->iP2 = 0;
				pFree->iP1 = 0;
				continue;
			}
			if( pFree && pFree->iOp == PH7_OP_FOREACH_FREE ){
				if( pFree->p3 != 0
				 && GenStateFinallyBetween(&(*pGen),pJump->nScopeId,(sxu32)pFree->iP1) ){
					/* the jump follows its frees and the trys' POP_EXCEPTIONs */
					sxu32 nAt = pJump->nInstrIdx + 1;
					VmInstr *aIn = (VmInstr *)SySetBasePtr(pJump->pContainer);
					sxu32 nAll = SySetUsed(pJump->pContainer);
					while( nAt < nAll && (aIn[nAt].iOp == PH7_OP_FOREACH_FREE
					 || aIn[nAt].iOp == PH7_OP_POP_EXCEPTION) ){
						nAt++;
					}
					if( !GenStateDeferLoopFrees(&(*pGen),pJump->pContainer,pJump->nInstrIdx,nAt,
							pJump->nScopeId) ){
						pFree = GenStateFixupInstr(pJump);
						if( pFree ){
							pFree->p3 = 0;
							pFree->iP1 = 0;
						}
					}
					continue;
				}
				pFree->iP1 = 0;
			}
			continue;
		}
		/* Extract the target label */
		/* A label declared in ANOTHER function is not a destination: the lookup is keyed
		 * on the goto's own function, so a same-named label elsewhere simply does not
		 * answer and this reports php's undefined-label fatal. */
		rc = GenStateGetLabel(&(*pGen),&pJump->sLabel,pJump->pFunc,&pLabel);
		if( rc != SXRET_OK ){
			/* No such label */
			rc = PH7_GenCompileError(&(*pGen),E_ERROR,pJump->nLine,"'goto' to undefined label '%z'",&pJump->sLabel);
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			continue;
		}
		/* php's one goto restriction: you may not jump INTO a loop or a switch. The label
		 * is inside one exactly when it carries a loop id; that is legal only if the same
		 * loop also encloses the goto, i.e. the label's loop is the goto's loop or one of
		 * its ancestors. Walk up from the goto's loop looking for the label's. */
		if( pLabel->nLoopId != 0 ){
			sxu32 *aParent = (sxu32 *)SySetBasePtr(&pGen->aLoopParent);
			sxu32 nCur = pJump->nLoopId;
			int bInside = 0;
			while( nCur != 0 ){
				if( nCur == pLabel->nLoopId ){
					bInside = 1;
					break;
				}
				nCur = (nCur <= SySetUsed(&pGen->aLoopParent)) ? aParent[nCur - 1] : 0;
			}
			if( !bInside ){
				rc = PH7_GenCompileError(&(*pGen),E_ERROR,pJump->nLine,
					"'goto' into loop or switch statement is disallowed");
				if( rc == SXERR_ABORT ){
					return SXERR_ABORT;
				}
				continue;
			}
		}
		/* What the jump crosses, and whether it is legal at all: the label's scope must
		 * ENCLOSE the goto. Jumping INTO a try/catch/finally is fine in php (its handlers
		 * are instruction RANGES, so landing anywhere in the body is being in the try),
		 * but PHL pushes a handler at the try's OP_LOAD_EXCEPTION, which the pad repeats;
		 * a DETACHED catch body is a mini-program entered at its first instruction, with
		 * no way to arrive mid-body (an inline one is entered through the pad, in-catch).
		 * Say so rather than jump nowhere in silence, skip a finally, or land in a
		 * foreign array. */
		bPad = 0;
		if( !GenStateJumpScope(&(*pGen),pJump->nScopeId,pLabel->nScopeId,FALSE,&sCross)
		 && !GenStateJumpEntersFinally(&(*pGen),pJump->nScopeId,pLabel->nScopeId)
		 && GenStateGotoIntoTry(&(*pGen),pJump,pLabel,pJump->nScopeId,0) ){
			/* routed through the pad that enters the trys: it leaves nothing, and its
			 * jump is already aimed (the foreach frees below still need settling) */
			bPad = 1;
			SyZero(&sCross,sizeof(sCross));
		}else if( !GenStateJumpScope(&(*pGen),pJump->nScopeId,pLabel->nScopeId,FALSE,&sCross)
		 && !GenStateJumpEntersFinally(&(*pGen),pJump->nScopeId,pLabel->nScopeId) ){
			/* A goto that LEAVES a try for a sibling one (`try { goto L; } finally {}
			 * try { L: }`): out to the nearest scope enclosing both -- running what
			 * it leaves, as a plain leaving goto does -- then in through the pad. */
			GenScope *aSc = (GenScope *)SySetBasePtr(&pGen->aScope);
			GenJumpScope sLeave;
			sxu32 nAnc = pLabel->nScopeId;
			int bRouted = 0;
			while( nAnc != 0 && nAnc <= SySetUsed(&pGen->aScope) ){
				nAnc = aSc[nAnc - 1].nParent;
				if( GenStateJumpScope(&(*pGen),pJump->nScopeId,nAnc,FALSE,&sLeave) ){
					break;
				}
			}
			if( (nAnc == 0 || nAnc <= SySetUsed(&pGen->aScope))
			 && GenStateJumpScope(&(*pGen),pJump->nScopeId,nAnc,FALSE,&sLeave)
			 && sLeave.nFinally == 0
			 && GenStateGotoIntoTry(&(*pGen),pJump,pLabel,nAnc,&sLeave) ){
				bRouted = 1;
			}
			if( !bRouted ){
				rc = PH7_GenCompileError(&(*pGen),E_ERROR,pJump->nLine,
					"'goto' into a try, catch or finally block is disallowed");
				if( rc == SXERR_ABORT ){
					return SXERR_ABORT;
				}
				continue;
			}
			bPad = 1;
			SyZero(&sCross,sizeof(sCross));
		}else if( !GenStateJumpScope(&(*pGen),pJump->nScopeId,pLabel->nScopeId,FALSE,&sCross) ){
			rc = PH7_GenCompileError(&(*pGen),E_ERROR,pJump->nLine,
				GenStateJumpEntersFinally(&(*pGen),pJump->nScopeId,pLabel->nScopeId)
				? "jump into a finally block is disallowed"   /* (php's own sentence) */
				: "'goto' into a try, catch or finally block is disallowed");
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			continue;
		}
		if( sCross.nFinally > 0 ){
			/* php's other structural rule, shared with break/continue. Tested AFTER the
			 * reach test above, so a goto that both leaves a finally and lands somewhere
			 * that does not enclose it reports the into-a-try wording instead of this
			 * one. Both are fatal on the same line, and the two cannot be told apart
			 * without a second walk outward from the LABEL — php accepts one of them
			 * (`finally { goto L; try { L: … } }`), which is the recorded divergence, and
			 * rejects the other. Not worth a second walk for a message on input that is
			 * rejected either way. */
			if( GenStateJumpOutOfFinally(&(*pGen),pJump->nLine) == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			continue;
		}
		/* The foreach walks the goto ends (see PH7_CompileGoto): a loop the label also
		 * sits in is not left, so its free goes inert (no walk named). So does one
		 * outside a try whose `finally` the jump runs: php frees such a loop only AFTER
		 * that finally, and the frees sit before the jump that runs it -- that walk is
		 * left to end with the activation, as it did before. */
		{
			sxu32 *aParent = (sxu32 *)SySetBasePtr(&pGen->aLoopParent);
			int bPastFinally = 0;
			sxu32 k;
			nDeferFrom = 0;
			for( k = pJump->nFree ; k >= 1 ; --k ){
				/* innermost first: the first free sits nFree instructions before the jump */
				VmInstr *pFree = k <= pJump->nInstrIdx
					? (VmInstr *)SySetAt(pJump->pContainer,pJump->nInstrIdx - k) : 0;
				sxu32 nCur = pLabel->nLoopId;
				if( pFree == 0 || pFree->iOp != PH7_OP_FOREACH_FREE ){
					continue;
				}
				if( !bPastFinally ){
					bPastFinally = GenStateFinallyBetween(&(*pGen),pJump->nScopeId,(sxu32)pFree->iP1);
				}
				if( bPastFinally && nDeferFrom == 0 ){
					/* deferred past the finally once the jump is aimed (below) */
					nDeferFrom = pJump->nInstrIdx - k + 1;
				}
				while( nCur != 0 ){
					if( nCur == (sxu32)pFree->iP2 ){
						pFree->p3 = 0;
						break;
					}
					nCur = (nCur <= SySetUsed(&pGen->aLoopParent)) ? aParent[nCur - 1] : 0;
				}
				if( !bPastFinally || pFree->p3 == 0 ){
					pFree->iP1 = 0;   /* (a deferred one keeps its scope for the stub) */
				}
				pFree->iP2 = 0;
			}
		}
		/* Fix the jump now the destination is resolved — in the container the goto was
		 * emitted into, which for a goto inside a catch/finally body is not the one
		 * current here (gotos resolve at end of compilation, after every swap back). */
		pInstr = bPad ? 0 : GenStateFixupInstr(pJump);
		if( pInstr ){
			pInstr->iP2 = pLabel->nJumpDest;
			if( pInstr->iOp == PH7_OP_CATCH_JMP ){
				/* Emitted as a structure-crossing jump because the goto sits inside a
				 * try or a detached body. Now that the crossing is known it may well
				 * turn out to leave nothing, and downgrade to a plain OP_JMP. */
				sxi32 iP1 = 0;
				pInstr->iOp = (sxu8)GenStateScopeJumpOp(&sCross,&iP1);
				pInstr->iP1 = iP1;
			}
		}
		if( nDeferFrom != 0 ){
			/* the walks of the foreaches outside a try whose finally the goto runs
			 * end after that finally: on a stub the goto lands on (or, where the
			 * shape does not allow one, with the activation, as before) */
			int bMoved = GenStateDeferLoopFrees(&(*pGen),pJump->pContainer,nDeferFrom - 1,
				pJump->nInstrIdx,pJump->nScopeId);
			VmInstr *aIn = (VmInstr *)SySetBasePtr(pJump->pContainer);
			sxu32 q;
			for( q = nDeferFrom - 1 ; q < pJump->nInstrIdx ; ++q ){
				if( aIn[q].iOp == PH7_OP_FOREACH_FREE ){
					if( !bMoved ){
						aIn[q].p3 = 0;
					}
					aIn[q].iP1 = 0;
					if( aIn[q].iP2 == (sxu32)-1 ){
						aIn[q].iP2 = 0;
					}
				}
			}
		}
	}
	/* php says nothing about a label nobody jumps to — the old "defined but not
	 * referenced" warning was a PH7-ism with no counterpart in the oracle. */
	return SXRET_OK;
}
/*
 * Check if a given token value is installed in the literal table.
 */
PH7_PRIVATE sxi32 GenStateFindLiteral(ph7_gen_state *pGen,const SyString *pValue,sxu32 *pIdx)
{
	SyHashEntry *pEntry;
	pEntry = SyHashGet(&pGen->hLiteral,(const void *)pValue->zString,pValue->nByte);
	if( pEntry == 0 ){
		return SXERR_NOTFOUND;
	}
	*pIdx = (sxu32)SX_PTR_TO_INT(pEntry->pUserData);
	return SXRET_OK;
}
/*
 * Install a given constant index in the literal table.
 * In order to be installed, the ph7_value must be of type string.
 *
 * NOTE: empty strings are deliberately omitted here.  The VM reserves a
 * single shared constant for "" during initialization (pVm->nEmptyStringIdx)
 * and the compiler emits a LOADC referencing that slot whenever an empty
 * literal is encountered.  This keeps the literal hash from growing when
 * many "" literals appear in user code.
 */
PH7_PRIVATE sxi32 GenStateInstallLiteral(ph7_gen_state *pGen,ph7_value *pObj,sxu32 nIdx)
{
	if( SyBlobLength(&pObj->sBlob) > 0 ){
		SyHashInsert(&pGen->hLiteral,SyBlobData(&pObj->sBlob),SyBlobLength(&pObj->sBlob),SX_INT_TO_PTR(nIdx));
	}
	return SXRET_OK;
}
/*
 * A STRING literal a site has just reserved and filled (slot nIdx): when the
 * table already holds the same value, that slot is the answer -- and the fresh
 * one, still the newest, goes back -- otherwise this one is installed for the
 * next. What a compile names (a file, a function, a class) is the same on every
 * compile of a unit included again, and used to cost a slot each time.
 */
PH7_PRIVATE sxu32 GenStateShareStrLiteral(ph7_gen_state *pGen,sxu32 nIdx)
{
	ph7_vm *pVm = pGen->pVm;
	ph7_value *pObj = (ph7_value *)SySetAt(&pVm->aLitObj,nIdx);
	SyString sVal;
	sxu32 nOld;
	if( pObj && (pObj->iFlags & MEMOBJ_STRING) && SyBlobLength(&pObj->sBlob) < 1
	 && nIdx != pVm->nEmptyStringIdx ){
		/* "" has its one slot from the VM's start */
		if( nIdx + 1 == SySetUsed(&pVm->aLitObj) ){
			PH7_MemObjRelease(pObj);
			SySetTruncate(&pVm->aLitObj,nIdx);
		}
		return pVm->nEmptyStringIdx;
	}
	if( pObj == 0 || (pObj->iFlags & MEMOBJ_STRING) == 0
	 || SyBlobLength(&pObj->sBlob) < 1 || SyBlobLength(&pObj->sBlob) >= 1024 ){
		return nIdx;
	}
	SyStringInitFromBuf(&sVal,SyBlobData(&pObj->sBlob),SyBlobLength(&pObj->sBlob));
	if( GenStateFindLiteral(pGen,&sVal,&nOld) == SXRET_OK ){
		pObj = (ph7_value *)SySetAt(&pVm->aLitObj,nOld);
		if( pObj == 0 || (pObj->iFlags & MEMOBJ_STRING) == 0 ){
			return nIdx;   /* (a cached index always names a string) */
		}
		if( nIdx + 1 == SySetUsed(&pVm->aLitObj) ){
			PH7_MemObjRelease((ph7_value *)SySetAt(&pVm->aLitObj,nIdx));
			SySetTruncate(&pVm->aLitObj,nIdx);
		}
		return nOld;
	}
	GenStateInstallLiteral(pGen,pObj,nIdx);
	return nIdx;
}
/*
 * The same for a FLOAT literal just reserved at nIdx: one slot per value, keyed
 * in the numeric table by its exact bits behind an 'R' (nine bytes, which no
 * integer's eight-byte key can equal).
 */
PH7_PRIVATE sxu32 GenStateShareRealLiteral(ph7_gen_state *pGen,sxu32 nIdx)
{
	ph7_vm *pVm = pGen->pVm;
	ph7_value *pObj = (ph7_value *)SySetAt(&pVm->aLitObj,nIdx);
	unsigned char aKey[1 + sizeof(ph7_real)];
	SyHashEntry *pEntry;
	void *pKey;
	if( pObj == 0 || (pObj->iFlags & MEMOBJ_REAL) == 0 ){
		return nIdx;
	}
	aKey[0] = 'R';
	SyMemcpy((const void *)&pObj->rVal,(void *)&aKey[1],sizeof(ph7_real));
	pEntry = SyHashGet(&pGen->hNumLiteral,(const void *)aKey,sizeof(aKey));
	if( pEntry ){
		sxu32 nOld = (sxu32)SX_PTR_TO_INT(pEntry->pUserData);
		if( nIdx + 1 == SySetUsed(&pVm->aLitObj) ){
			PH7_MemObjRelease(pObj);
			SySetTruncate(&pVm->aLitObj,nIdx);
		}
		return nOld;
	}
	pKey = SyMemBackendDup(&pVm->sAllocator,(const void *)aKey,sizeof(aKey));
	if( pKey ){
		SyHashInsert(&pGen->hNumLiteral,pKey,sizeof(aKey),SX_INT_TO_PTR(nIdx));
	}
	return nIdx;
}
/*
 * The constant-table slot for an integer literal. Literals live as long as the
 * VM, so one slot per VALUE: every compile of a unit used to reserve a fresh one
 * per integer it wrote, which grew the table on each eval() and include of the
 * same code. The table keys its entries by pointer, so each key is a copy of
 * its own. Answers the slot, or -1 out of memory (the error raised).
 */
PH7_PRIVATE sxi32 GenStateIntLiteralSlot(ph7_gen_state *pGen,sxi64 iValue,sxu32 *pIdx)
{
	SyHashEntry *pEntry;
	ph7_value *pObj;
	sxi64 *pKey;
	pEntry = SyHashGet(&pGen->hNumLiteral,(const void *)&iValue,sizeof(iValue));
	if( pEntry ){
		*pIdx = (sxu32)SX_PTR_TO_INT(pEntry->pUserData);
		return SXRET_OK;
	}
	pObj = PH7_ReserveConstObj(pGen->pVm,pIdx);
	pKey = pObj ? (sxi64 *)SyMemBackendDup(&pGen->pVm->sAllocator,(const void *)&iValue,sizeof(iValue)) : 0;
	if( pKey == 0 ){
		PH7_GenCompileError(&(*pGen),E_ERROR,1,"PH7 engine is running out of memory");
		return -1;
	}
	PH7_MemObjInitFromInt(pGen->pVm,pObj,iValue);
	SyHashInsert(&pGen->hNumLiteral,(const void *)pKey,sizeof(iValue),SX_INT_TO_PTR(*pIdx));
	return SXRET_OK;
}
/*
 * Implementation of the PHP language constructs.
 */
/*
 * Ensure the about-to-be-emitted CALL/NEW opcode carries a VmCallArgMap
 * that reflects the caller file's strict_types mode. Returns the (possibly
 * newly allocated and zero-initialized) map pointer. In weak-mode files
 * this is a no-op and the caller's p3 is returned unchanged.
 *
 * NOTE: on allocation failure the call reverts to weak semantics rather
 * than aborting compilation — out-of-memory during a map allocation is
 * vanishingly unlikely and silently dropping to weak mode matches the
 * surrounding callsites' zero-check fallback pattern.
 */
PH7_PRIVATE void *GenStateAttachStrictFlag(ph7_gen_state *pGen, void *p3)
{
	VmCallArgMap *pMap;
	if( !pGen->bStrictTypes ) return p3;
	if( p3 == 0 ){
		pMap = (VmCallArgMap *)SyMemBackendAlloc(&pGen->pVm->sAllocator,sizeof(VmCallArgMap));
		if( pMap == 0 ) return 0;
		SyZero(pMap,sizeof(VmCallArgMap));
		p3 = (void *)pMap;
	}
	((VmCallArgMap *)p3)->bStrict = 1;
	return p3;
}
/* Forward declaration */
static sxi32 GenStateCompileAttrSpan(ph7_gen_state *pGen,ph7_trivia *pTrivia,SySet *pOut);
static int GenFirstRefusedCloser(ph7_gen_state *pGen,SyToken *pTok,SyToken **ppBad,char *pcTop,sxu32 *pnTopLine);
/* Forward declarations */
/*
 * Recover from a compile-time error. In other words synchronize
 * the token stream cursor with the first semi-colon seen.
 */
static sxi32 PH7_ErrorRecover(ph7_gen_state *pGen)
{
	/* Synchronize with the next-semi-colon and avoid compiling this erroneous statement */
	while( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_SEMI /*';'*/) == 0){
		pGen->pIn++;
	}
	return SXRET_OK;
}
/*
 * Check if the given identifier name is reserved or not.
 * Return TRUE if reserved.FALSE otherwise.
 */
PH7_PRIVATE int GenStateIsReservedConstant(SyString *pName)
{
	if( pName->nByte == sizeof("null") - 1 ){
		if( SyStrnicmp(pName->zString,"null",sizeof("null")-1) == 0 ){
			return TRUE;
		}else if( SyStrnicmp(pName->zString,"true",sizeof("true")-1) == 0 ){
			return TRUE;
		}
	}else if( pName->nByte == sizeof("false") - 1 ){
		if( SyStrnicmp(pName->zString,"false",sizeof("false")-1) == 0 ){
			return TRUE;
		}
	}
	/* Not a reserved constant */
	return FALSE;
}
/*
 * Chain operators participate in a postfix member-access chain.
 * A `?->` emitted inside such a chain must short-circuit to the end of
 * the chain, not just past its own member access. Any non-chain ancestor
 * terminates the chain and is where pending NULLSAFE_JMP targets are patched.
 */
#define GEN_IS_CHAIN_OP(iOp) \
  ((iOp) == EXPR_OP_ARROW || (iOp) == EXPR_OP_NULLSAFE_ARROW || \
   (iOp) == EXPR_OP_DC    || (iOp) == EXPR_OP_SUBSCRIPT     || \
   (iOp) == EXPR_OP_FUNC_CALL)
/*
 * The chain operators that ACCESS a container -- the same four minus the call,
 * whose result is an ordinary value however the chain around it is read. Used
 * to spot an INTERMEDIATE link of an isset()/empty() chain, which php reads for
 * its value rather than for a truth.
 */
#define GEN_IS_ACCESS_OP(iOp) \
  ((iOp) == EXPR_OP_ARROW || (iOp) == EXPR_OP_NULLSAFE_ARROW || \
   (iOp) == EXPR_OP_DC    || (iOp) == EXPR_OP_SUBSCRIPT)

/*
 * Patch every pending NULLSAFE_JMP recorded after the given baseline so
 * that it jumps to the current end-of-emission instruction. Then drop the
 * patched entries from the pending set.
 */
static void GenStatePatchNullsafeJumps(ph7_gen_state *pGen, sxu32 nBaseline)
{
	sxu32 nCur = SySetUsed(&pGen->aNullsafeJmp);
	sxu32 nTarget;
	sxu32 *aIdx;
	sxu32 i;
	if( nCur <= nBaseline ){
		return;
	}
	aIdx = (sxu32 *)SySetBasePtr(&pGen->aNullsafeJmp);
	nTarget = PH7_VmInstrLength(pGen->pVm);
	for( i = nBaseline ; i < nCur ; ++i ){
		VmInstr *pInstr = PH7_VmGetInstr(pGen->pVm, aIdx[i]);
		if( pInstr ){
			pInstr->iP2 = (sxi32)nTarget;
		}
	}
	SySetTruncate(&pGen->aNullsafeJmp, nBaseline);
}

/*
 * Does this call-argument node reach its target THROUGH a property? `$o->p`,
 * `$this->m['k']`, `$o->a->b` all do; `$a['k']`, `$a[$i][$j]` and a plain `$var`
 * do not.
 *
 * Only the SUBSCRIPT spine is walked, because that is the only operator whose
 * base is still part of the same lvalue: everything else (a call, a cast, `::`,
 * `?->`) either ends the path or is not writable through at all.
 */
static int GenStateArgHasPropertyStep(ph7_expr_node *pNode)
{
	while( pNode && pNode->pOp ){
		if( pNode->pOp->iOp == EXPR_OP_ARROW ){
			return 1;
		}
		if( pNode->pOp->iOp != EXPR_OP_SUBSCRIPT ){
			return 0;
		}
		pNode = pNode->pLeft;
	}
	return 0;
}
/*
 * By-reference out-parameters of builtin functions.
 *
 * PH7 foreign/builtin functions carry no parameter signature, so the call
 * compiler cannot otherwise know that e.g. preg_match()'s 3rd argument
 * ($matches) is passed by reference. Without that knowledge an *undefined*
 * variable argument is compiled as a read-only load (EXPR_FLAG_RDONLY_LOAD)
 * and reaches the builtin tagged nIdx == SXU32_HIGH, so the builtin's write-
 * back is a silent no-op — the caller's variable stays null unless it was
 * pre-initialised. This table maps a builtin name to a bitmask of the argument
 * positions it writes back through, letting the caller auto-vivify just those
 * argument variables (PHP's exact "passing an undefined var by reference
 * creates it" behaviour).
 *
 * Bit N (1u<<N) set => the argument at position N is by reference. Out-params
 * live at low indices, so a 32-bit mask is sufficient.
 */
static sxu32 GenStateByRefBuiltinMask(SyString *pName)
{
	static const struct {
		const char *zName;
		sxu32 nByte;
		sxu32 mask;
	} aByRef[] = {
		{ "parse_str",              9, 1u<<1 },  /* &$result (apArg[1]) */
		{ "mb_parse_str",          12, 1u<<1 },  /* &$result (apArg[1]) */
		{ "settype",                7, 1u<<0 },  /* &$var    (apArg[0]) */
		{ "preg_match",            10, 1u<<2 },  /* $matches (apArg[2]) */
		{ "preg_match_all",        14, 1u<<2 },  /* $matches (apArg[2]) */
		{ "preg_replace",          12, 1u<<4 },  /* &$count  (apArg[4]) */
		{ "preg_replace_callback", 21, 1u<<4 },  /* &$count  (apArg[4]) */
		{ "flock",                  5, 1u<<2 },  /* &$would_block (apArg[2]) */
		{ "getopt",                 6, 1u<<2 },  /* &$rest_index (apArg[2]) */
		{ "is_callable",           11, 1u<<2 },  /* &$callable_name (apArg[2]) */
		{ "similar_text",          12, 1u<<2 },  /* &$percent (apArg[2]) */
		{ "headers_sent",         12, (1u<<0)|(1u<<1) },  /* &$filename, &$line */
		{ "str_replace",           11, 1u<<3 },  /* &$count  (apArg[3]) */
		{ "str_ireplace",          12, 1u<<3 },  /* &$count  (apArg[3]) */
		{ "fsockopen",              9, (1u<<2)|(1u<<3) },  /* &$error_code, &$error_message */
		{ "pfsockopen",            10, (1u<<2)|(1u<<3) },  /* same */
		{ "stream_socket_client",  20, (1u<<1)|(1u<<2) },  /* &$error_code, &$error_message */
		{ "stream_socket_server",  20, (1u<<1)|(1u<<2) },  /* same pair */
		{ "stream_socket_accept",  20, 1u<<2 },            /* &$peer_name (apArg[2]) */
		{ "stream_select",         13, (1u<<0)|(1u<<1)|(1u<<2) }, /* &$read, &$write, &$except */
		{ "stream_socket_recvfrom",22, 1u<<3 },            /* &$address (apArg[3]) */
		{ "proc_open",              9, 1u<<2 },  /* &$pipes (apArg[2]) */
		{ "exec",                   4, (1u<<1)|(1u<<2) },  /* &$output, &$result_code */
		{ "getmxrr",                7, (1u<<1)|(1u<<2) },  /* &$hosts, &$weights */
		{ "dns_get_mx",            10, (1u<<1)|(1u<<2) },  /* &$hosts, &$weights */
		{ "dns_get_record",        14, (1u<<2)|(1u<<3) },  /* &$authoritative_name_servers, &$additional_records */
		{ "system",                 6, 1u<<1 },  /* &$result_code (apArg[1]) */
		{ "passthru",               8, 1u<<1 },  /* &$result_code (apArg[1]) */
		/* A by-ref VARIADIC tail: every actual from the third on is one of
		 * sscanf()'s `&...$vars`, so each is created rather than read. */
		/* ext/openssl's out-params. Each is the argument php declares `&$x`;
		 * the certificate half adds its own rows beside these. */
		{ "openssl_encrypt",             15, 1u<<5 },  /* &$tag (apArg[5]) */
		{ "openssl_random_pseudo_bytes", 27, 1u<<1 },  /* &$strong_result */
		{ "openssl_pkey_export",         19, 1u<<1 },  /* &$output */
		{ "openssl_sign",                12, 1u<<1 },  /* &$signature */
		{ "openssl_private_encrypt",     23, 1u<<1 },  /* &$encrypted_data */
		{ "openssl_private_decrypt",     23, 1u<<1 },  /* &$decrypted_data */
		{ "openssl_public_encrypt",      22, 1u<<1 },  /* &$encrypted_data */
		{ "openssl_public_decrypt",      22, 1u<<1 },  /* &$decrypted_data */
		{ "openssl_seal",                12, (1u<<1)|(1u<<2)|(1u<<5) },
		{ "openssl_open",                12, 1u<<1 },  /* &$output */
		{ "openssl_x509_export",         19, 1u<<1 },  /* &$output */
		{ "openssl_csr_export",          18, 1u<<1 },  /* &$output */
		{ "openssl_csr_new",             15, 1u<<1 },  /* &$private_key */
		{ "openssl_pkcs12_export",       21, 1u<<1 },  /* &$output */
		{ "openssl_pkcs12_read",         19, 1u<<1 },  /* &$certificates */
		{ "openssl_pkcs7_read",          18, 1u<<1 },  /* &$certificates */
		{ "openssl_cms_read",            16, 1u<<1 },  /* &$certificates */
		/* ext/pcntl's out-params. `pcntl_signal_dispatch` has none; every
		 * other by-reference argument in the extension is one of these. */
		{ "pcntl_waitpid",         13, (1u<<1)|(1u<<3) }, /* &$status, &$resource_usage */
		{ "pcntl_wait",            10, (1u<<0)|(1u<<2) }, /* &$status, &$resource_usage */
		{ "pcntl_waitid",          12, (1u<<2)|(1u<<4) }, /* &$info,   &$resource_usage */
		{ "pcntl_sigprocmask",     17, 1u<<2 },           /* &$old_signals */
		{ "pcntl_sigwaitinfo",     17, 1u<<1 },           /* &$info */
		{ "pcntl_sigtimedwait",    18, 1u<<1 },           /* &$info */
		{ "sscanf",                 6, ~((1u<<2) - 1u) },
		{ "fscanf",                 6, ~((1u<<2) - 1u) },
		{ "mb_convert_variables",  20, ~((1u<<2) - 1u) },  /* &$var, &...$vars */
	};
	sxu32 i;
	if( pName == 0 || pName->zString == 0 || pName->nByte == 0 ){
		return 0;
	}
	for( i = 0 ; i < SX_ARRAYSIZE(aByRef) ; ++i ){
		if( pName->nByte == aByRef[i].nByte
		 && SyStrnicmp(pName->zString, aByRef[i].zName, pName->nByte) == 0 ){
			return aByRef[i].mask;
		}
	}
	return 0;
}
/*
 * What may be passed by REFERENCE is decided from the argument's SHAPE, at compile
 * time, exactly as php decides it (zend_compile_args -> zend_is_variable).
 *
 * php sorts every actual argument into three buckets:
 *
 *   GEN_ARG_LVALUE   a variable, an element, a property, a static property. It has a
 *                    slot, so a by-ref parameter aliases it.
 *   GEN_ARG_TEMPCALL the result of a call or of `new`. It has no slot, but php cannot
 *                    know at compile time whether the callee returns a reference, so it
 *                    defers: E_NOTICE "Only variables should be passed by reference",
 *                    then it operates on the temporary.
 *   GEN_ARG_NONE     everything else — a literal, an operator/cast result, a class
 *                    constant, `@$x`, `$o?->p`, an assignment. Binding one to a by-ref
 *                    parameter is a catchable Error at the CALL.
 *
 * Deciding it from the argument's runtime memobj instead does not work and was silently
 * wrong in both directions: an arithmetic or concatenation result keeps its LEFT operand's
 * slot index, so `f($i + 1)` with `function f(&$x)` aliased and overwrote `$i`; and a
 * builtin's by-ref row saw only "no slot", which a call result has too.
 */
#define GEN_ARG_LVALUE   0
#define GEN_ARG_TEMPCALL 1
#define GEN_ARG_NONE     2
static void GenStateCallBuiltinName(ph7_expr_node *pLeft, SyString *pOut);
static int GenStateCallIsSpecialized(ph7_gen_state *pGen,ph7_expr_node *pCall,SyString *pName);
/* A call php compiles to an opcode of its own -- a specialized built-in, or a
 * first-class callable -- whose result is a temporary, not a call's VAR */
static int GenStateCallYieldsTemp(ph7_gen_state *pGen,ph7_expr_node *pCall)
{
	SyString sName;
	if( SySetUsed(&pCall->aNodeArgs) == 1
	 && ((*(ph7_expr_node **)SySetBasePtr(&pCall->aNodeArgs))->iFlags & EXPR_NODE_FCC) ){
		return 1;
	}
	GenStateCallBuiltinName(pCall->pLeft,&sName);
	return GenStateCallIsSpecialized(pGen,pCall,&sName);
}
/*
 * Does php stamp this call with the line its ARGUMENTS ended on? A builtin it
 * compiles to an opcode of its own takes CG(zend_lineno) as the arguments left
 * it, and so do call_user_func()/call_user_func_array(), whose INIT_USER_CALL and
 * DO_FCALL get no line of their own -- `strlen(\n[]\n)` fails on the `[]` line.
 * Only where the name is resolved while compiling: written `\strlen`, or outside
 * any namespace. Every other call stands on its callee's name.
 */
static int GenStateCallStandsOnArgs(ph7_gen_state *pGen,ph7_expr_node *pCall)
{
	ph7_expr_node **apArg = (ph7_expr_node **)SySetBasePtr(&pCall->aNodeArgs);
	sxu32 nArg = SySetUsed(&pCall->aNodeArgs), n;
	SyString sName;
	GenStateCallBuiltinName(pCall->pLeft,&sName);
	if( sName.nByte < 1 || ((pCall->pLeft->pStart->nType & PH7_TK_NSSEP) == 0
	 && SyBlobLength(&pGen->sNamespace) > 0) ){
		return 0;
	}
	if( (sName.nByte == sizeof("call_user_func")-1
	  && SyStrnicmp(sName.zString,"call_user_func",sName.nByte) == 0 && nArg >= 1)
	 || (sName.nByte == sizeof("call_user_func_array")-1
	  && SyStrnicmp(sName.zString,"call_user_func_array",sName.nByte) == 0 && nArg == 2) ){
		for( n = 0 ; n < nArg ; ++n ){
			if( apArg[n] && (apArg[n]->iFlags & (EXPR_NODE_SPREAD|EXPR_NODE_NAMED_ARG|EXPR_NODE_FCC)) ){
				return 0;
			}
		}
		return 1;
	}
	return GenStateCallIsSpecialized(&(*pGen),pCall,&sName);
}
static int GenStateArgShape(ph7_gen_state *pGen,ph7_expr_node *pNode)
{
	if( pNode == 0 ){
		return GEN_ARG_NONE;
	}
	if( pNode->pOp == 0 ){
		/* A leaf: only the `$…` family is a variable. Everything else the parser
		 * files here — a literal, an array/list constructor, a closure, `match`,
		 * `clone` — is a temporary. */
		return pNode->xCode == PH7_CompileVariable ? GEN_ARG_LVALUE : GEN_ARG_NONE;
	}
	switch( pNode->pOp->iOp ){
	case EXPR_OP_SUBSCRIPT: /* $a[k], and any base: php accepts g()[0] and C::m()[0] */
	case EXPR_OP_ARROW:     /* $o->p */
		return GEN_ARG_LVALUE;
	case EXPR_OP_DC:
		/* `C::$s` is a static property (an lvalue); `C::K` is a class constant and
		 * `C::CASE` an enum case, neither of which php will bind. The right operand
		 * tells them apart. */
		return ( pNode->pRight && pNode->pRight->pOp == 0
		      && pNode->pRight->xCode == PH7_CompileVariable )
			? GEN_ARG_LVALUE : GEN_ARG_NONE;
	case EXPR_OP_FUNC_CALL:
		/* ...but `strlen("d")`, `count($a)`, `strlen(...)` are compiled to an
		 * opcode of their own, whose temporary no reference can be taken of */
		return GenStateCallYieldsTemp(pGen,pNode) ? GEN_ARG_NONE : GEN_ARG_TEMPCALL;
	case EXPR_OP_NEW:
		return GEN_ARG_TEMPCALL;
	case EXPR_OP_REF:
		/* `take($q = &$p)`: a reference ASSIGNMENT hands back the reference it
		 * made, so php passes it on to a by-ref parameter and all three names end
		 * up aliasing one slot. A plain `$q = $p` does not -- php's ASSIGN yields
		 * a temporary where ASSIGN_REF yields the VAR -- which is why only this
		 * one arm moves. */
		return GEN_ARG_LVALUE;
	default:
		/* Includes `?->` (php: "Cannot use nullsafe operator in write context"),
		 * `@$x`, `$q = …`, `clone $o` and every arithmetic/logical operator. */
		return GEN_ARG_NONE;
	}
}
/*
 * Is this argument an ELEMENT of a temporary -- `[1, 2][0]`, `"abc"[0]`, `K[0]`,
 * `C::K[0][1]`? Its shape is an lvalue's, but php fetches a by-reference argument
 * for WRITING, and a write into a container that is no variable (a literal, a
 * constant, an operator's result) is "Cannot use temporary expression in write
 * context". A call's or `new`'s result is a variable to php, and so is a property.
 */
static int GenStateArgIsTempDim(ph7_gen_state *pGen,ph7_expr_node *pNode)
{
	if( pNode == 0 || pNode->pOp == 0 || pNode->pOp->iOp != EXPR_OP_SUBSCRIPT
	 || (pNode->iFlags & EXPR_NODE_SPREAD) != 0 ){
		return 0;
	}
	while( pNode->pOp && pNode->pOp->iOp == EXPR_OP_SUBSCRIPT ){   /* (a group is no node to php) */
		pNode = pNode->pLeft;
		if( pNode == 0 ){
			return 0;
		}
	}
	return GenStateArgShape(pGen,pNode) == GEN_ARG_NONE && !PH7_ExprContainsNullsafe(pNode);
}
/*
 * Is this argument a string php's compiler can read -- a quoted literal with nothing
 * interpolated? A double-quoted or heredoc body is one only when it names no `$` at
 * all (an escaped `\$` is refused too, which errs towards "not a constant").
 */
static int GenStateArgIsConstString(ph7_expr_node *pNode)
{
	if( pNode == 0 || pNode->pOp != 0 || pNode->pStart == 0
	 || (pNode->iFlags & EXPR_NODE_SPREAD) != 0 ){
		return 0;
	}
	if( pNode->xCode == PH7_CompileSimpleString || pNode->xCode == PH7_CompileNowDoc ){
		return 1;
	}
	if( pNode->xCode == PH7_CompileString || pNode->xCode == PH7_CompileHereDoc ){
		const SyString *pData = &pNode->pStart->sData;
		sxu32 nPos;
		return SyByteFind(pData->zString,pData->nByte,'$',&nPos) != SXRET_OK;
	}
	return 0;
}
/*
 * Can evaluating this argument expression RUN anything?
 *
 * php materializes every by-value argument where it is written, so an argument already
 * pushed cannot see what a later one does. PHL pushes an aliasing view of the source's
 * bytes instead, which is only equivalent while nothing between the two pushes can write.
 * This is the question that decides it, asked of every argument that FOLLOWS the one in
 * hand: a plain `$var` read and a scalar literal execute nothing, so the alias is safe
 * beside them; every other shape -- an assignment, a call, `new`, `++`, a property or
 * element fetch (which may reach __get / offsetGet), an interpolated string, an array
 * constructor, `match`, a closure with a by-reference `use` -- either writes or hands
 * control to code that can, so the earlier arguments are copied first (PH7_OP_SNAPSHOT).
 *
 * Deliberately answered from the SHAPE and not from what the shape is likely to do: the
 * cost of a false yes is one copy of an argument the callee was about to copy anyway,
 * and the cost of a false no is a silent wrong value.
 */
static int GenStateArgRunsCode(ph7_expr_node *pNode)
{
	if( pNode == 0 ){
		return 0;
	}
	if( pNode->pOp == 0 ){
		/* A leaf. Only these read without running: `$x` (and `$$x`, whose name
		 * comes off the stack and still runs nothing), a number, and a string with no
		 * interpolation in it. A bare identifier is a constant lookup -- a table read
		 * with no user code behind it in php either. */
		return !( pNode->xCode == PH7_CompileVariable
		       || pNode->xCode == PH7_CompileLiteral
		       || pNode->xCode == PH7_CompileNumLiteral
		       || pNode->xCode == PH7_CompileSimpleString
		       || pNode->xCode == PH7_CompileNowDoc );
	}
	/* An operator node, and none of them is whitelisted: `.` and the arithmetic
	 * operators reach __toString, the fetches reach __get and offsetGet, and the rest
	 * write outright. Answering yes for the whole family also spares this a subtree
	 * walk -- a nested call is an operator node at its own root. */
	return 1;
}
/*
 * Is this node the plain variable `$name`?
 *
 * `$$name`, `${expr}`, `$a[0]`, `$o->p` and `C::$s` are all excluded: php materializes
 * every one of those where it is written and re-reads only a compiled variable, so the
 * two halves of the operand rule below turn on exactly this question.
 */
static int GenStateNodeIsSimpleVar(ph7_expr_node *pNode)
{
	SyToken *pTok;
	if( pNode == 0 || pNode->pOp != 0 || pNode->xCode != PH7_CompileVariable ){
		return 0;
	}
	pTok = pNode->pStart;
	if( pTok == 0 || pNode->pEnd != &pTok[2] ){
		return 0;
	}
	return (pTok[0].nType & PH7_TK_DOLLAR) != 0
	    && (pTok[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) != 0;
}
/*
 * `$this`, which php fetches as its own opcode even where the answer is dropped.
 */
static int GenStateNodeIsThis(ph7_expr_node *pNode)
{
	return pNode && pNode->pStart && pNode->pStart[1].sData.nByte == sizeof("this")-1
		&& SyMemcmp(pNode->pStart[1].sData.zString,"this",sizeof("this")-1) == 0;
}
/*
 * Does this operator take the VALUE of both operands, with nothing between them?
 *
 * The concatenation, arithmetic, shift, bitwise, comparison and `xor` operators, which
 * evaluate their left operand, then their right, and then read both. `&&`, `||` and `??`
 * are excluded because they may not evaluate the right operand at all -- and when they do,
 * the left one has already been consumed by the short-circuit test. Everything else here
 * is either unary, an assignment (whose operands parse.c has swapped), or an access.
 */
/*
 * The kind php's compiler gives an operand -- IS_CONST 1, IS_TMP_VAR 2, IS_VAR 4,
 * IS_CV 16 -- as far as one written operand decides it: a literal (or one folded
 * from literals) is a constant, a plain variable a CV, a call or a fetch through
 * a property, a subscript or a static property a VAR, and anything else a
 * temporary. php's VM swaps a COMMUTATIVE operator's operands when the first
 * ranks below the second (zend_vm_set_opcode_handler), and a refusal then names
 * them in that order: `1 & $o` and `f() & $o` are "stdClass & int", `$i & $o` is
 * "int & stdClass".
 */
static int GenStateTokenIsEngineConstant(ph7_gen_state *pGen,SyToken *pTok,int bAbsolute)
{
	SyHashEntry *pEntry;
	if( (pTok->nType & PH7_TK_ID) == 0 || (!bAbsolute && SyBlobLength(&pGen->sNamespace) > 0) ){
		return 0;   /* (unqualified in a namespace, it may name the namespace's own) */
	}
	pEntry = SyHashGet(&pGen->pVm->hConstant,(const void *)pTok->sData.zString,pTok->sData.nByte);
	if( pEntry == 0 || ((ph7_constant *)pEntry->pUserData)->bUserDefined ){
		return 0;
	}
	/* ...and php substitutes only those it may (can_ct_eval_const): not a deprecated
	 * one, and not one whose value is a resource -- STDIN, STDOUT and STDERR are
	 * fetched when the code runs, a temporary like any other */
	if( ((ph7_constant *)pEntry->pUserData)->zDeprecated ){
		return 0;
	}
	if( (pTok->sData.nByte == 5 && SyMemcmp(pTok->sData.zString,"STDIN",5) == 0)
	 || (pTok->sData.nByte == 6 && (SyMemcmp(pTok->sData.zString,"STDOUT",6) == 0
	                             || SyMemcmp(pTok->sData.zString,"STDERR",6) == 0)) ){
		return 0;
	}
	return 1;
}
static int GenStateOperandRank(ph7_gen_state *pGen,ph7_expr_node *pNode)
{
	if( pNode == 0 ){
		return 2;
	}
	if( pNode->pOp == 0 ){
		SyToken *pTok = pNode->pStart;
		if( GenStateNodeIsSimpleVar(pNode) ){
			return GenStateNodeIsThis(pNode) ? 2 : 16;
		}
		if( pTok && pNode->pEnd == &pTok[1] ){
			if( pTok->nType & (PH7_TK_INTEGER|PH7_TK_REAL|PH7_TK_SSTR|PH7_TK_NOWDOC) ){
				return 1;
			}
			if( (pTok->nType & PH7_TK_DSTR)
			 && SyByteFind(pTok->sData.zString,pTok->sData.nByte,'$',0) != SXRET_OK ){
				return 1;   /* no interpolation */
			}
			if( (pTok->nType & (PH7_TK_ID|PH7_TK_KEYWORD))
			 && ( (pTok->sData.nByte == 4 && (SyStrnicmp(pTok->sData.zString,"true",4) == 0
			                                || SyStrnicmp(pTok->sData.zString,"null",4) == 0))
			   || (pTok->sData.nByte == 5 && SyStrnicmp(pTok->sData.zString,"false",5) == 0) ) ){
				return 1;
			}
			if( GenStateTokenIsEngineConstant(pGen,pTok,0) ){
				return 1;   /* php substitutes the engine's own constants (PHP_INT_MAX) */
			}
		}
		if( pTok && pNode->pEnd == &pTok[2] && (pTok->nType & PH7_TK_NSSEP)
		 && GenStateTokenIsEngineConstant(pGen,&pTok[1],1) ){
			return 1;   /* `\PHP_EOL` */
		}
		if( (pNode->xCode == PH7_CompileShortArray || pNode->xCode == PH7_CompileArray) && pTok ){
			/* an array of literals is one constant */
			SyToken *p;
			for( p = pTok ; p < pNode->pEnd ; p++ ){
				if( p->nType & (PH7_TK_DOLLAR|PH7_TK_LPAREN|PH7_TK_DSTR|PH7_TK_HEREDOC|PH7_TK_ID) ){
					return 2;
				}
			}
			return 1;
		}
		return 2;
	}
	switch( pNode->pOp->iOp ){
	case EXPR_OP_FUNC_CALL: case EXPR_OP_NEW:
	case EXPR_OP_ARROW: case EXPR_OP_NULLSAFE_ARROW: case EXPR_OP_SUBSCRIPT:
		return 4;
	case EXPR_OP_DC:
		return PH7_ExprNodeIsClassConst(pNode) ? 2 : 4;
	case EXPR_OP_UMINUS: case EXPR_OP_UPLUS:
		return GenStateOperandRank(pGen,pNode->pLeft) == 1 ? 1 : 2;
	case EXPR_OP_ADD: case EXPR_OP_SUB: case EXPR_OP_MUL: case EXPR_OP_DOT:
		/* folded from two constants */
		return (GenStateOperandRank(pGen,pNode->pLeft) == 1 && GenStateOperandRank(pGen,pNode->pRight) == 1) ? 1 : 2;
	default:
		return 2;
	}
}
static int GenStateBinOpReadsBothOperands(sxi32 iVmOp)
{
	switch( iVmOp ){
	case PH7_OP_CAT:
	case PH7_OP_ADD: case PH7_OP_SUB: case PH7_OP_MUL:
	case PH7_OP_DIV: case PH7_OP_MOD: case PH7_OP_POW:
	case PH7_OP_SHL: case PH7_OP_SHR:
	case PH7_OP_BAND: case PH7_OP_BOR: case PH7_OP_BXOR: case PH7_OP_LXOR:
	case PH7_OP_LT: case PH7_OP_LE: case PH7_OP_GT: case PH7_OP_GE:
	case PH7_OP_EQ: case PH7_OP_NEQ: case PH7_OP_TEQ: case PH7_OP_TNE:
	case PH7_OP_SPACESHIP:
		return 1;
	default:
		return 0;
	}
}
/*
 * Can the value this expression leaves on the stack be a VIEW of storage user code can
 * still write to?
 *
 * A variable read of any spelling -- `$x`, `$$x`, `$a[0]`, `$o->p`, `C::$s` -- pushes the
 * source's own bytes (PH7_MemObjLoad sets SXBLOB_RDONLY and points at them), and so does
 * anything that merely SELECTS one of those: a ternary, `??`, `@`, an assignment (which
 * hands back what it stored), a short-circuit `&&`/`||` (whose jump keeps the operand
 * itself), and a CAST, which for a string already a string is a no-op that keeps the view.
 * An operator's own result, a call's or `new`'s return, a literal, an array constructor and
 * a closure are values the expression owns and nobody can reach.
 *
 * Answered from the SHAPE, and the unknown shape answers YES: a needless copy costs one
 * instruction, a missed one is a silently wrong value.
 */
static int GenStateNodeMayAliasStorage(ph7_expr_node *pNode)
{
	if( pNode == 0 ){
		return 0;
	}
	if( pNode->pOp == 0 ){
		return pNode->xCode == PH7_CompileVariable;
	}
	if( GenStateBinOpReadsBothOperands(pNode->pOp->iVmOp) ){
		return 0;
	}
	switch( pNode->pOp->iVmOp ){
	case PH7_OP_CALL: case PH7_OP_NEW: case PH7_OP_CLONE: case PH7_OP_IS_A:
	case PH7_OP_UMINUS: case PH7_OP_UPLUS: case PH7_OP_BITNOT: case PH7_OP_LNOT:
		return 0;
	default:
		return 1;
	}
}
/*
 * Re-emit an instruction that was popped, exactly as it stood.
 *
 * PH7_VmEmitInstr stamps the CURRENT token's line and strict_types mode, which for a
 * moved instruction is the wrong position -- the codegen cursor has walked past the
 * operand it belongs to. Overwriting the fresh entry with the saved one keeps the source
 * line a diagnostic will name.
 */
static void GenStateReEmitInstr(ph7_gen_state *pGen,const VmInstr *pSaved)
{
	VmInstr *pNew;
	PH7_VmEmitInstr(pGen->pVm,pSaved->iOp,pSaved->iP1,pSaved->iP2,pSaved->p3,0);
	pNew = PH7_VmPeekInstr(pGen->pVm);
	if( pNew ){
		*pNew = *pSaved;
	}
}
/*
 * Recover the bare global-builtin name from a call's callee node.
 *
 * Handles the unqualified form `preg_match(...)` (a single PH7_TK_ID token) and
 * the absolute single-component form `\preg_match(...)` (a leading PH7_TK_NSSEP
 * then one identifier) — both resolve to the global builtin. A deeper-qualified
 * name (`Foo\preg_match`, `\Foo\bar`) is a *different* function, so no name is
 * returned for it. pEnd is exclusive (one past the last name token). Returns
 * {NULL,0} in *pOut when the callee is not a plain global function name.
 */
static void GenStateCallBuiltinName(ph7_expr_node *pLeft, SyString *pOut)
{
	SyToken *p, *pEnd;
	pOut->zString = 0;
	pOut->nByte = 0;
	if( pLeft == 0 || pLeft->pStart == 0 || pLeft->pEnd == 0 ){
		return;
	}
	p = pLeft->pStart;
	pEnd = pLeft->pEnd;
	/* Optional single leading namespace separator (absolute path). */
	if( p < pEnd && (p->nType & PH7_TK_NSSEP) ){
		p++;
	}
	if( p >= pEnd || (p->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0 ){
		return;
	}
	/* Must be a single component: nothing follows the name token. */
	if( p + 1 != pEnd ){
		return;
	}
	*pOut = p->sData;
}
/*
 * Is this expression node the bare variable `$this`?
 */
PH7_PRIVATE int PH7_ExprNodeIsThis(ph7_expr_node *pNode)
{
	SyToken *pTok;
	if( pNode == 0 || pNode->pOp != 0 || pNode->xCode != PH7_CompileVariable ){
		return 0;
	}
	pTok = pNode->pStart;
	if( pTok == 0 || pNode->pEnd == 0 || pNode->pEnd < &pTok[2] ){
		return 0;
	}
	return (pTok[0].nType & PH7_TK_DOLLAR) != 0
		&& (pTok[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) != 0
		&& pTok[1].sData.nByte == sizeof("this")-1
		&& SyMemcmp((const void *)pTok[1].sData.zString,(const void *)"this",sizeof("this")-1) == 0;
}
/*
 * php's is_globals_fetch(): the plain variable `$GLOBALS`, or `${'GLOBALS'}` --
 * a braced name that is one constant string is the same fetch. php's parser
 * folds a `.` between two literals into one (zend_ast_create_concat_op), so
 * `${"GLOB"."ALS"}` is that string too, parentheses or not; a constant is not
 * folded there. The name is case-sensitive, as every variable name is.
 */
static int GenStateNodeIsGlobals(ph7_expr_node *pNode)
{
	SyToken *pTok,*pCur,*pLast;
	sxu32 nOff = 0;
	int bWantLiteral = 1;
	if( pNode == 0 || pNode->pOp != 0 || pNode->xCode != PH7_CompileVariable ){
		return 0;
	}
	pTok = pNode->pStart;
	if( pTok == 0 || pNode->pEnd == 0 || (pTok[0].nType & PH7_TK_DOLLAR) == 0 ){
		return 0;
	}
	if( pNode->pEnd == &pTok[2] && (pTok[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
		return pTok[1].sData.nByte == sizeof("GLOBALS")-1
			&& SyMemcmp((const void *)pTok[1].sData.zString,(const void *)"GLOBALS",sizeof("GLOBALS")-1) == 0;
	}
	pLast = &pNode->pEnd[-1];
	if( pNode->pEnd < &pTok[4] || (pTok[1].nType & PH7_TK_OCB) == 0 || (pLast->nType & PH7_TK_CCB) == 0 ){
		return 0;
	}
	for( pCur = &pTok[2] ; pCur < pLast ; pCur++ ){
		if( pCur->nType & (PH7_TK_LPAREN|PH7_TK_RPAREN) ){
			continue;
		}
		if( bWantLiteral ){
			const SyString *pData = &pCur->sData;
			if( (pCur->nType & PH7_TK_SSTR) == 0
			 && ((pCur->nType & PH7_TK_DSTR) == 0
			  || SyByteFind(pData->zString,pData->nByte,'$',0) == SXRET_OK
			  || SyByteFind(pData->zString,pData->nByte,'\\',0) == SXRET_OK) ){
				return 0;
			}
			if( nOff + pData->nByte > sizeof("GLOBALS")-1
			 || SyMemcmp((const void *)pData->zString,(const void *)&"GLOBALS"[nOff],pData->nByte) != 0 ){
				return 0;
			}
			nOff += pData->nByte;
		}else if( (pCur->nType & PH7_TK_OP) == 0 || pCur->sData.nByte != 1 || pCur->sData.zString[0] != '.' ){
			return 0;
		}
		bWantLiteral = !bWantLiteral;
	}
	return !bWantLiteral && nOff == sizeof("GLOBALS")-1;
}
/*
 * TRUE when codegen is inside a real FUNCTION body — php's
 * `CG(active_op_array)->function_name`. A synthetic block (a match() arm's
 * throw-fixup) carries no ph7_vm_func and is not a scope.
 */
static int GenStateInFunction(ph7_gen_state *pGen)
{
	GenBlock *pBlock = pGen->pCurrent;
	while( pBlock ){
		if( (pBlock->iFlags & GEN_BLOCK_FUNC) && pBlock->pUserData ){
			return 1;
		}
		pBlock = pBlock->pParent;
	}
	return 0;
}
/*
 * php's SPECIALIZED builtins — the list behind `Cannot use result of built-in
 * function in write context`.
 *
 * The wording says "built-in function" but the rule is not about builtins: php
 * refuses the write when the call was compiled to an OPCODE of its own rather
 * than a real call, because a specialized opcode leaves a TMP where a call
 * leaves a VAR (`zend_separate_if_call_and_write`). So `strlen("x")[0] = 1` and
 * `count([1])[0] = 1` are compile fatals while `array_values([1])[0] = 2`,
 * `str_split("ab")[0] = "z"` and `get_object_vars($o)["k"] = 2` all RUN — the
 * difference being php's `zend_try_compile_special_func_ex` table, reproduced
 * here name for name with the ARITY each entry demands.
 *
 * Six of php's names are deliberately absent, and only the last pair is a
 * simplification — the other four are not refusals of php's at all:
 *   `chr`/`ord` gate on BP_VAR_R, so they are never special in a WRITE context;
 *   `call_user_func`/`call_user_func_array` emit a REAL call, so their result is
 *     a VAR and php does not refuse a write through it either;
 *   `in_array` and `array_slice` gate on the CONTENTS of a literal array
 *     argument and on a `func_get_args()`-shaped first argument — value-dependent
 *     shapes no program writes through, left out under the scope policy. Leaving them out
 *     ACCEPTS where php refuses, which is the direction that keeps running a
 *     program php runs.
 * Verified by sweeping every internal function of both engines at arities 0-3:
 * the two specialized sets are identical, 27 names at the same arities.
 */
#define SPECFN_LITERAL_ARG0 0x01 /* php gives up unless argument #1 is a literal */
#define SPECFN_ANY_ARGS     0x02 /* …and `assert` is decided BEFORE php's unpack/named
                                  * bail, so it stays special even for `assert(...$a)` */
#define SPECFN_IN_FUNC      0x04 /* php's gate reads CG(active_op_array)->function_name:
                                  * at GLOBAL scope it emits a real call, whose runtime
                                  * Error ("cannot be called from the global scope") is
                                  * what the program actually gets */
#define SPECFN_FORMAT_ARG0  0x08 /* …and `sprintf` also needs php's format arithmetic
                                  * (implies SPECFN_LITERAL_ARG0) */
#define SPECFN_ASSERT       0x10 /* only while zend.assertions is -1 (PH7_ASSERT_ZEND_GONE) */
static const struct {
	const char *zName;
	int nMinArg;   /* inclusive */
	int nMaxArg;   /* inclusive; -1 = variadic */
	int iFlags;
} aSpecialFunc[] = {
	{ "strlen",           1,  1, 0 },
	{ "is_null",          1,  1, 0 },  { "is_bool",          1,  1, 0 },
	{ "is_long",          1,  1, 0 },  { "is_int",           1,  1, 0 },
	{ "is_integer",       1,  1, 0 },  { "is_float",         1,  1, 0 },
	{ "is_double",        1,  1, 0 },  { "is_string",        1,  1, 0 },
	{ "is_array",         1,  1, 0 },  { "is_object",        1,  1, 0 },
	{ "is_resource",      1,  1, 0 },  { "is_scalar",        1,  1, 0 },
	{ "boolval",          1,  1, 0 },  { "intval",           1,  1, 0 },
	{ "floatval",         1,  1, 0 },  { "doubleval",        1,  1, 0 },
	{ "strval",           1,  1, 0 },
	{ "count",            1,  1, 0 },  { "sizeof",           1,  1, 0 },
	{ "get_class",        0,  1, 0 },  { "get_called_class", 0,  0, 0 },
	{ "gettype",          1,  1, 0 },
	{ "func_num_args",    0,  0, SPECFN_IN_FUNC },
	{ "func_get_args",    0,  0, SPECFN_IN_FUNC },
	{ "array_key_exists", 2,  2, 0 },
	{ "defined",          1,  1, SPECFN_LITERAL_ARG0 },
	{ "sprintf",          1, -1, SPECFN_LITERAL_ARG0|SPECFN_FORMAT_ARG0 },
	/* php compiles assert() to its own opcode pair "independently of compiler
	 * flags", in zend_compile_call BEFORE the special-func table is consulted —
	 * so every arity counts and an unpacked argument does not exempt it. Its
	 * result is a temporary only when zend.assertions is -1 and the call is
	 * compiled out to `true`; under 0 or 1 a real call stays (SPECFN_ASSERT). */
	{ "assert",           0, -1, SPECFN_ANY_ARGS|SPECFN_ASSERT },
};
/*
 * TRUE when this call node is one php compiles to an opcode of its own, so a
 * write THROUGH its result is php's built-in-function refusal. pName is the
 * callee's bare global name, already resolved by GenStateCallBuiltinName.
 */
static int GenStateCallIsSpecialized(ph7_gen_state *pGen,ph7_expr_node *pCall,SyString *pName)
{
	ph7_expr_node **apArg;
	sxu32 nArg, n;
	sxu32 i;
	if( pName->nByte < 1 ){
		return 0;
	}
	apArg = (ph7_expr_node **)SySetBasePtr(&pCall->aNodeArgs);
	nArg = SySetUsed(&pCall->aNodeArgs);
	for( i = 0 ; i < SX_ARRAYSIZE(aSpecialFunc) ; ++i ){
		SyString sEntry;
		SyStringInitFromBuf(&sEntry,aSpecialFunc[i].zName,SyStrlen(aSpecialFunc[i].zName));
		if( sEntry.nByte != pName->nByte
		 || SyStrnicmp(sEntry.zString,pName->zString,pName->nByte) != 0 ){
			continue;
		}
		if( (int)nArg < aSpecialFunc[i].nMinArg
		 || (aSpecialFunc[i].nMaxArg >= 0 && (int)nArg > aSpecialFunc[i].nMaxArg) ){
			return 0;
		}
		/* php bails out of the whole table when any argument unpacks or is named
		 * (`zend_args_contain_unpack_or_named`), so `strlen(...$a)[0] = 1` RUNS. */
		if( (aSpecialFunc[i].iFlags & SPECFN_ANY_ARGS) == 0 ){
			for( n = 0 ; n < nArg ; ++n ){
				if( apArg[n] && (apArg[n]->iFlags & (EXPR_NODE_SPREAD|EXPR_NODE_NAMED_ARG)) ){
					return 0;
				}
			}
		}
		if( (aSpecialFunc[i].iFlags & SPECFN_IN_FUNC) && !GenStateInFunction(pGen) ){
			return 0;
		}
		if( (aSpecialFunc[i].iFlags & SPECFN_ASSERT) && (pGen->pVm->iAssertFlags & PH7_ASSERT_ZEND_GONE) == 0 ){
			return 0;
		}
		/* `defined` and `sprintf` specialize only over a LITERAL first argument;
		 * php gives up on a computed one and emits an ordinary call. */
		if( aSpecialFunc[i].iFlags & SPECFN_LITERAL_ARG0 ){
			if( nArg < 1 || apArg[0] == 0 || apArg[0]->pOp != 0
			 || apArg[0]->pStart == 0
			 || (apArg[0]->pStart->nType & (PH7_TK_SSTR|PH7_TK_DSTR)) == 0 ){
				return 0;
			}
		}
		if( (aSpecialFunc[i].iFlags & SPECFN_FORMAT_ARG0) && nArg >= 1 && apArg[0] ){
			/* php's own sprintf gate, and it is arithmetic: a format under 256
			 * bytes carrying nothing but `%s`, `%d` and `%%`, with exactly one
			 * VALUE per placeholder. `sprintf("a","b")` fails it (no placeholder,
			 * one value) and compiles to an ordinary call, which is why the write
			 * through it RUNS. */
			const SyString *pFmt = &apArg[0]->pStart->sData;
			sxu32 nPlace = 0, k;
			if( pFmt->nByte >= 256 ){
				return 0;
			}
			/* An escape or an interpolation makes php's argument something other
			 * than a plain literal; leave those to the ordinary call. */
			for( k = 0 ; k < pFmt->nByte ; ++k ){
				if( pFmt->zString[k] == '\\'
				 || ((apArg[0]->pStart->nType & PH7_TK_DSTR)
				  && (pFmt->zString[k] == '$' || pFmt->zString[k] == '{')) ){
					return 0;
				}
			}
			for( k = 0 ; k < pFmt->nByte ; ++k ){
				if( pFmt->zString[k] != '%' ){
					continue;
				}
				if( k + 1 >= pFmt->nByte ){
					return 0; /* a trailing '%' */
				}
				k++;
				if( pFmt->zString[k] == 's' || pFmt->zString[k] == 'd' ){
					nPlace++;
				}else if( pFmt->zString[k] != '%' ){
					return 0; /* any other conversion */
				}
			}
			if( nPlace != nArg - 1 ){
				return 0;
			}
		}
		return 1;
	}
	return 0;
}
/*
 * The two write-target rules php decides at COMPILE time, in one place because
 * every write site has to make both of them.
 *
 * **`$this`** is not a variable a program may re-point: php refuses the
 * assignment, the reference bind, a foreach/list target and `unset()` where they
 * are WRITTEN. PHL performed all of them, so `$this = 5;` inside a method
 * replaced the receiver with an int for the rest of the call and every later
 * `$this->x` failed somewhere else entirely.
 *
 * **A temporary** cannot be written THROUGH: `(new A)->p = 1` and `"s"->p = 1`
 * modify an object/value that no longer exists after the statement, so php
 * refuses the whole chain — every write kind, including `+=`, `++`, `=&` and
 * `unset()`. The base of the access chain decides: a variable and a userland
 * CALL are writable (`f()->p = 1` is php-legal), a `new`, a literal and any
 * other computed value are not, and an internal function's result gets php's own
 * separate wording — which is what `(clone $o)->p = 1` is, `clone` being a
 * function in php 8.5.
 *
 * **A call is writable THROUGH but not writable INTO.** The distinction is
 * php's, and it is made in two different places: `zend_compile_var_inner` lets
 * a call be the base of a chain, while `zend_ensure_writable_variable` refuses
 * the call when it is the target ITSELF, with a wording that says which kind of
 * call it was. So `f()[0] = 5` compiles and `f() = 5` does not. The one write
 * site that does not ask the second question is the SOURCE of `=&`, which is
 * why `$r =& f()` is a runtime notice rather than a compile error.
 */
PH7_PRIVATE sxi32 GenStateWriteTargetCheck(ph7_gen_state *pGen,ph7_expr_node *pTarget,int iCtx)
{
	ph7_expr_node *pBase = pTarget;
	const char *zMsg = 0;
	int bNotWritable = 0;   /* a verdict a list() element words php's own way */
	sxi32 rc;
	if( pTarget == 0 ){
		return SXRET_OK;
	}
	if( (iCtx & PH7_WTC_LIST) == 0 && pTarget->xCode != PH7_CompileList
	 && PH7_ExprTargetOpensNoVariable(pTarget,&zMsg) ){
		/* `--isset($a)`, `$r =& eval("")`: a construct no variable opens with
		 * is php's parse error, whatever the call shape */
		return PH7_ExprOperandNotAVariable(&(*pGen),pTarget);
	}
	zMsg = 0;
	if( GenStateNodeIsGlobals(pTarget) ){
		/* php 8.1's $GLOBALS is a read-only COPY of the symbol table: an element
		 * may be written (`$GLOBALS['x'] = 1`), the array itself may not -- not
		 * assigned, compounded, incremented, unset, used as a foreach/list target
		 * or as an `array(&…)` element, all one sentence. As the SOURCE of `=&`
		 * it has its own. Every one is a compile error: nothing before it runs. */
		zMsg = (iCtx & PH7_WTC_REFSRC)
			? "Cannot acquire reference to $GLOBALS"
			: "$GLOBALS can only be modified using the $GLOBALS[$name] = $value syntax";
	}else if( PH7_ExprNodeIsThis(pTarget) && (iCtx & (PH7_WTC_REFSRC|PH7_WTC_RMW|PH7_WTC_THISSRC)) == 0 ){
		/* Only as the TARGET. php refuses `$this = …`, `$this =& …`, a
		 * foreach/list target and `unset($this)` -- but the SOURCE of a `=&` is
		 * compiled in write context WITHOUT zend_ensure_writable_variable, and
		 * that is the function that holds the $this rule. So `$t =& $this` binds
		 * the receiver, and so do `$a[] =& $this`, `$this->p =& $this` and
		 * `self::$s =& $this`; a $this that has no object behind it is the
		 * ordinary RUNTIME "Using $this when not in object context". Refusing the
		 * source here cost react/promise's `$target =& $this` -- Composer's whole
		 * async download layer.
		 *
		 * And only for an ASSIGNMENT. php makes this rule in the assignment
		 * compiler, so a READ-MODIFY-WRITE (`$this += 1`, `$this .= "x"`,
		 * `$this++`) compiles and raises the ordinary operand error at run time
		 * (`Unsupported operand types: C + int`, `Cannot increment C`) -- which
		 * this engine already words for any other object. */
		zMsg = (iCtx & PH7_WTC_UNSET) ? "Cannot unset $this" : "Cannot re-assign $this";
	}else if( pTarget->pOp && pTarget->pOp->iOp == EXPR_OP_FUNC_CALL && (iCtx & PH7_WTC_REFSRC)
	       && GenStateCallYieldsTemp(&(*pGen),pTarget) ){
		/* `$f = &strlen(...)`, `$r =& strlen("x")`: php compiles a first-class
		 * callable and a specialized built-in to a result no reference is taken of */
		zMsg = "Cannot use result of built-in function in write context";
	}else if( pTarget->pOp && pTarget->pOp->iOp == EXPR_OP_FUNC_CALL
	       && (iCtx & PH7_WTC_REFSRC) == 0 ){
		/* The target is the call itself (`f() = 5`, `f()++`, `unset(f())`,
		 * `foreach (… as f())`). php names the kind of call: a METHOD callee —
		 * `$o->m()`, `C::m()` — reports "method", everything else "function".
		 * A PARENTHESISED member callee is php's variable-invocation
		 * (`($o->p)()` calls the property's VALUE), which is an ordinary
		 * function call, exactly the distinction the OP_CALL codegen makes. */
		int bMethod = pTarget->pLeft
			&& pTarget->pLeft->pOp
			&& (pTarget->pLeft->pOp->iOp == EXPR_OP_ARROW
			 || pTarget->pLeft->pOp->iOp == EXPR_OP_NULLSAFE_ARROW
			 || pTarget->pLeft->pOp->iOp == EXPR_OP_DC)
			&& (pTarget->pLeft->iFlags & EXPR_NODE_PARENS) == 0;
		zMsg = bMethod
			? "Can't use method return value in write context"
			: "Can't use function return value in write context";
	}else if( pTarget->pOp && (iCtx & PH7_WTC_REFSRC) == 0
	       && ( pTarget->pOp->iOp == EXPR_OP_PIPE
	         || (pTarget->pOp->iOp == EXPR_OP_CLONE && (iCtx & PH7_WTC_LIST)) ) ){
		/* `[$a |> f] = $v`, `[clone $a] = $v`: a pipe is a call to php
		 * (zend_is_call), and so is `clone` since it became a function in 8.5;
		 * the write-context refusal is the function one. The grammar keeps both
		 * out of every other write position. */
		zMsg = "Can't use function return value in write context";
	}else if( PH7_ExprContainsNullsafe(pTarget) ){
		/* php asks this AFTER the call question (`$o?->m()++` is a method return
		 * value, not a nullsafe chain) and BEFORE the base one (`(new A)?->p = 1`
		 * is the nullsafe refusal, not the temporary). A reference SOURCE has its
		 * own sentence for it. The `=`/`+=`/`unset()`/foreach paths screened this
		 * themselves; `++`/`--`, `??=` and `array(&…)` did not, so `$o?->p++` ran. */
		zMsg = (iCtx & PH7_WTC_REFSRC)
			? "Cannot take reference of a nullsafe chain"
			: "Can't use nullsafe operator in write context";
		bNotWritable = (iCtx & PH7_WTC_REFSRC) == 0;
	}else{
		/* Walk to the base of the access chain; the links themselves are writable. */
		while( pBase && pBase->pOp ){
			if( pBase->pOp->iOp == EXPR_OP_DC && !PH7_ExprNodeIsClassConst(pBase) ){
				/* A `::` left operand is a CLASS reference, not a value — `C::$s = 1`
				 * and even `(new C)::$s = 1` write class-level storage that outlives
				 * any temporary, so the chain stops being about a base here. A `::`
				 * naming a CONSTANT is not storage, though: `A::K[0] = 5` subscripts
				 * a COPY, so it falls through to the computed-base verdict below —
				 * php's "Cannot use temporary expression in write context", where
				 * PHL wrote into the copy and answered nothing. */
				return SXRET_OK;
			}
			if( pBase->pOp->iOp != EXPR_OP_ARROW && pBase->pOp->iOp != EXPR_OP_NULLSAFE_ARROW
			 && pBase->pOp->iOp != EXPR_OP_SUBSCRIPT ){
				break;
			}
			pBase = pBase->pLeft;
		}
		if( pBase == 0 || pBase == pTarget ){
			/* No chain: a non-variable target of its own is the caller's business
			 * (php reports its parse error / "Assignments can only happen to
			 * writable values" there, and so does PHL). */
			return SXRET_OK;
		}
		if( pBase->pOp == 0 ){
			if( pBase->xCode != PH7_CompileVariable ){
				zMsg = "Cannot use temporary expression in write context";
				bNotWritable = 1;
			}
		}else if( pBase->pOp->iOp == EXPR_OP_FUNC_CALL ){
			/* php refuses a write through the result of a call it SPECIALIZED into
			 * an opcode — see aSpecialFunc above. The old test asked whether the
			 * name was a host function AT ALL, which would have refused every
			 * builtin (php specializes 28 of them), and asked it of the CALL node
			 * where GenStateCallBuiltinName wants the CALLEE node — so it never
			 * matched anything and `clone` below was the only arm that ever fired.
			 * The name table IS the resolution here: php looks the callee up in a
			 * function table that is fully populated at compile time, and PHL's is
			 * not — the ~650 core builtins register in PH7_VmMakeReady, which runs
			 * AFTER compilation (see the redeclaration guard near the top of this
			 * file), so hHostFunction has no `strlen` to find. */
			SyString sName;
			GenStateCallBuiltinName(pBase->pLeft,&sName);
			if( GenStateCallIsSpecialized(&(*pGen),pBase,&sName)
			 || ( SySetUsed(&pBase->aNodeArgs) == 1
			   && ((*(ph7_expr_node **)SySetBasePtr(&pBase->aNodeArgs))->iFlags & EXPR_NODE_FCC) ) ){
				/* (a first-class callable, `f(...)->x = 1`, is a built-in's result
				 * to php whatever it names) */
				zMsg = "Cannot use result of built-in function in write context";
			}
		}else if( pBase->pOp->iOp == EXPR_OP_CLONE ){
			/* php 8.5 implements `clone` AS a function, so a write through its result
			 * takes the internal-function wording rather than the temporary one. */
			zMsg = "Cannot use result of built-in function in write context";
		}else{
			/* `new`, and every other computed base. */
			zMsg = "Cannot use temporary expression in write context";
			bNotWritable = 1;
		}
	}
	if( zMsg == 0 ){
		return SXRET_OK;
	}
	if( bNotWritable && (iCtx & PH7_WTC_LIST) ){
		/* php's list() asks "is it a variable" of the whole element before it
		 * compiles one: a temporary or nullsafe base never gets as far as its own
		 * sentence (`[$a, [1][0]] =`, `[$a, $o?->p] =`); a call result does */
		zMsg = "Assignments can only happen to writable values";
	}
	rc = PH7_GenCompileError(&(*pGen),E_ERROR,
		pTarget->pStart ? pTarget->pStart->nLine : 0,"%s",zMsg);
	return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_INVALID;
}
/*
 * What emitting a call's ARGUMENT LIST decided, handed back to the CALL codegen.
 * The arguments are emitted from their own routine because php evaluates them
 * AFTER the callee has been resolved, so this runs between the callee's emission
 * and the OP_CALL — see GenStateEmitCallArgs.
 */
typedef struct GenCallArgs GenCallArgs;
struct GenCallArgs {
	sxi32 iP1;      /* OP_CALL.iP1: the compile-time argument count */
	sxu32 iP2;      /* OP_CALL.iP2: 1 if any argument unpacks (`...$a`) */
	void *p3;       /* OP_CALL.p3: the VmCallArgMap, which may ALREADY carry the callee's
	                 * namespace qualification — the callee is emitted first now */
	int bFcc;       /* First-class callable `f(...)`: no arguments, OP_LOAD_FCC follows */
	int bAnySpread; /* Any `...` argument (iP2 says the same; kept for the shape masks) */
	int bNewCallee; /* IN: the list is a `new`'s — the slot below it is a CLASS operand, whose
	                 * constructor a named argument's send-time screen asks (PH7_ROT_NEW) */
};
static sxi32 GenStateEmitCallArgs(ph7_gen_state *pGen,ph7_expr_node *pNode,sxi32 iFlags,
	GenCallArgs *pArgs);
/* Is literal nLit the scope keyword `parent` (the compiler stores it lower-case)? */
/* TRUE when literal nLit is the keyword `self`, however it was cased. */
static int GenStateLitIsSelfKw(ph7_gen_state *pGen,sxu32 nLit)
{
	ph7_value *pLit = (ph7_value *)SySetAt(&pGen->pVm->aLitObj,nLit);
	return pLit && (pLit->iFlags & MEMOBJ_STRING) && SyBlobLength(&pLit->sBlob) == 4
		&& SyStrnicmp((const char *)SyBlobData(&pLit->sBlob),"self",4) == 0;
}
static int GenStateLitIsParent(ph7_gen_state *pGen,sxu32 nLit)
{
	ph7_value *pLit = (ph7_value *)SySetAt(&pGen->pVm->aLitObj,nLit);
	return pLit && (pLit->iFlags & MEMOBJ_STRING) && SyBlobLength(&pLit->sBlob) == 6
		&& SyMemcmp(SyBlobData(&pLit->sBlob),"parent",6) == 0;
}
/*
 * TRUE when literal nLit is the keyword `self`, `static` or `parent` -- the
 * class operand of `self::`, `new static`, `$x instanceof parent`. php resolves the
 * three only where they are WRITTEN: the same string reaching a `::`, `new` or
 * `instanceof` through a variable is an ordinary class name, and no class can be
 * called that, so `$c = 'self'; $c::m()` is `Class "self" not found`. The run-time
 * doors see a string either way, so the codegen marks the consuming instruction
 * (VmInstr::bDiscard's second meaning) and they resolve the keyword under that
 * mark only.
 */
static int GenStateLitIsScopeKeyword(ph7_gen_state *pGen,sxu32 nLit)
{
	ph7_value *pLit = (ph7_value *)SySetAt(&pGen->pVm->aLitObj,nLit);
	const char *z;
	sxu32 n;
	if( pLit == 0 || (pLit->iFlags & MEMOBJ_STRING) == 0 ){
		return 0;
	}
	z = (const char *)SyBlobData(&pLit->sBlob);
	n = (sxu32)SyBlobLength(&pLit->sBlob);
	return (n == 4 && SyMemcmp(z,"self",4) == 0)
		|| (n == 6 && SyMemcmp(z,"static",6) == 0)
		|| (n == 6 && SyMemcmp(z,"parent",6) == 0);
}
/*
 * TRUE while a CLASS-BODY constant expression compiles -- a class constant, a
 * property default, a parameter default of a method -- rather than code inside
 * a method body: no function block stands between here and the block the class
 * body was entered from.
 */
static int GenStateInClassConstExpr(ph7_gen_state *pGen)
{
	GenBlock *pBlock = pGen->pCurrent;
	if( pGen->pCurClass == 0 ){
		return 0;
	}
	if( pGen->iInMemberDefault > 0 ){
		return 1;
	}
	while( pBlock && pBlock != pGen->pCurClassBlock ){
		if( (pBlock->iFlags & GEN_BLOCK_FUNC) && pBlock->pUserData ){
			return 0;
		}
		pBlock = pBlock->pParent;
	}
	return 1;
}
/*
 * php's COMPILE-time refusal of a written `self`/`parent`/`static` class operand
 * (zend_ensure_valid_class_fetch_type), for literal nLit about to feed a `::`, a `new`
 * or an `instanceof`. php asks only where the scope is KNOWN while the body compiles
 * (zend_is_scope_known): a named function has none, even written inside a method, and
 * a method has its class -- unless that class is a trait, whose `self` is the user.
 * Everywhere else the question waits for run time: top-level code (an include can run
 * inside a method), a closure or arrow function (it can be rebound), and a
 * const-expression -- a parameter, property or constant default, which php compiles
 * lazily. Those keep the run-time Error the member door already raises.
 */
static sxi32 GenStateScreenScopeKeyword(ph7_gen_state *pGen,sxu32 nLit,sxu32 nLine)
{
	ph7_value *pLit = (ph7_value *)SySetAt(&pGen->pVm->aLitObj,nLit);
	GenBlock *pBlock = pGen->pCurrent;
	ph7_vm_func *pFunc = 0;
	ph7_class *pScope = 0;
	const char *zKw;
	if( pGen->iInMemberDefault > 0 || pLit == 0 ){
		return SXRET_OK;
	}
	zKw = (const char *)SyBlobData(&pLit->sBlob); /* not NUL-terminated */
	while( pBlock ){
		if( (pBlock->iFlags & GEN_BLOCK_FUNC) && pBlock->pUserData ){
			pFunc = (ph7_vm_func *)pBlock->pUserData;
			break;
		}
		pBlock = pBlock->pParent;
	}
	/* VM_FUNC_CLOSURE is only set on a closure that captures: a capture-less static
	 * one carries VM_FUNC_STATIC_CL alone. */
	if( pFunc == 0 || (pFunc->iFlags & (VM_FUNC_CLOSURE|VM_FUNC_ARROW|VM_FUNC_STATIC_CL)) ){
		return SXRET_OK;
	}
	if( pGen->pCurClass ){
		/* A function block at or above the class body's is OUTSIDE it: this is a
		 * class-body const-expression of a class declared inside that function. */
		GenBlock *pUp = pGen->pCurClassBlock;
		while( pUp ){
			if( pUp == pBlock ){
				return SXRET_OK;
			}
			pUp = pUp->pParent;
		}
	}
	if( pFunc->iFlags & VM_FUNC_CLASS_METHOD ){
		pScope = pGen->pCurClass;
		if( pScope && (pScope->iFlags & PH7_CLASS_TRAIT) ){
			return SXRET_OK;
		}
	}
	if( pScope == 0 ){
		return PH7_GenCompileError(pGen,E_ERROR,nLine,
			"Cannot use \"%.*s\" when no class scope is active",
			(int)SyBlobLength(&pLit->sBlob),zKw);
	}
	if( zKw[0] == 'p' && pGen->pCurBase == 0 && (pScope->iFlags & PH7_CLASS_LINT_UNBOUND) == 0 ){
		return PH7_GenCompileError(pGen,E_ERROR,nLine,
			"Cannot use \"parent\" when current class scope has no parent");
	}
	return SXRET_OK;
}
/*
 * TRUE when the `instanceof` SUBJECT that just compiled into the instruction
 * stream starting at nFirst is what zend calls IS_CONST -- the shape whose
 * whole expression its compiler folds to FALSE, without ever compiling the
 * class operand.
 *
 * php decides this from its own constant FOLDER: `zend_compile_expr` on the
 * subject comes back IS_CONST for a literal, for `null`/`true`/`false`, for an
 * engine constant, for an array literal, and for arithmetic or concatenation
 * over any of those -- and `5 instanceof $x` is then false whatever $x holds,
 * while `$v instanceof $x` with the same 5 in $v reaches the runtime opcode and
 * is refused when $x is neither an object nor a string. The two spellings really
 * do answer differently, so OP_IS_A's screen has to be told which one it is.
 *
 * PHL has no constant folder, so the question is asked of the INSTRUCTIONS the
 * subject compiled to: a run built only from LITERAL loads and pure value
 * operators is a constant expression, and anything that reads a variable, names
 * a constant, calls something or touches an object is not. php's own folder
 * reaches two shapes further -- an ENGINE constant (`PHP_EOL`) and a builtin
 * call it ct-evaluates (`strlen("a")`) -- where php answers false and this
 * refuses; the pair is recorded under the constant-folding family.
 */
/*
 * TRUE when constant load pIn names one of the engine's own constants -- which
 * exist before anything compiles, as php's persistent ones do -- in a place
 * where the name cannot resolve to a namespaced constant instead: written
 * fully qualified, or outside any namespace.
 */
static int GenStateLoadsEngineConstant(ph7_gen_state *pGen,VmInstr *pIn)
{
	ph7_value *pLit = (ph7_value *)SySetAt(&pGen->pVm->aLitObj,(sxu32)pIn->iP2);
	const char *zName;
	sxu32 nName;
	SyHashEntry *pEntry;
	if( pLit == 0 || (pLit->iFlags & MEMOBJ_STRING) == 0 ){
		return 0;
	}
	if( (pIn->iP1 & PH7_LOADC_ABSOLUTE) == 0 && SyBlobLength(&pGen->sNamespace) > 0 ){
		return 0;
	}
	zName = (const char *)SyBlobData(&pLit->sBlob);
	nName = SyBlobLength(&pLit->sBlob);
	while( nName > 0 && zName[0] == '\\' ){
		zName++;
		nName--;
	}
	if( nName > 2 && zName[0] == '_' && zName[1] == '_' ){
		return 0; /* a magic constant left to the run time (a trait's __CLASS__) */
	}
	if( pGen->nNoConstSubst > 0 ){
		return 0; /* a parameter default: ZEND_COMPILE_NO_PERSISTENT_CONSTANT_SUBSTITUTION */
	}
	pEntry = SyHashGet(&pGen->pVm->hConstant,(const void *)zName,nName);
	return pEntry && ((ph7_constant *)pEntry->pUserData)->bUserDefined == 0;
}
/*
 * The first token an expression node was written with: a binary operator's node
 * starts at its operator, so its left operand is followed down.
 */
static SyToken * GenStateNodeFirstToken(ph7_expr_node *pNode)
{
	SyToken *pFirst = pNode ? pNode->pStart : 0;
	while( pNode && pNode->pOp && pNode->pLeft && pNode->pLeft->pStart
	 && pFirst && pNode->pLeft->pStart < pFirst ){
		pNode = pNode->pLeft;
		pFirst = pNode->pStart;
	}
	return pFirst;
}
/*
 * The line a call (or a `new`) is stamped with, which is the line its backtrace
 * frame names. php takes it from the token that NAMES what is called: a function
 * name (`foo` in `foo\n(`), the member after `->`, `?->` or `::` (its first token,
 * `$m` or the braced expression's), the class after `new`. A callee that is an
 * expression -- `$f`, a string, a closure, anything parenthesised -- names nothing,
 * and the call stands on its `(`.
 */
static sxu32 GenStateCallSiteLine(ph7_expr_node *pNode,sxi32 iVmOp)
{
	ph7_expr_node *pCallee = pNode->pLeft;
	SyToken *pTok;
	if( iVmOp == PH7_OP_NEW ){
		if( pCallee && pCallee->pOp && pCallee->pOp->iOp == EXPR_OP_FUNC_CALL ){
			pCallee = pCallee->pLeft;
		}
		pTok = GenStateNodeFirstToken(pCallee);
		if( pTok && pTok > pNode->pStart && !(pTok->nType & PH7_TK_KEYWORD) ){
			return pTok->nLine;
		}
		return pNode->pStart->nLine;
	}
	if( pNode->pOp == 0 || pNode->pOp->iOp != EXPR_OP_FUNC_CALL || pCallee == 0 ){
		return pNode->pStart->nLine;
	}
	if( pCallee->pOp && (pCallee->pOp->iOp == EXPR_OP_ARROW
	 || pCallee->pOp->iOp == EXPR_OP_NULLSAFE_ARROW || pCallee->pOp->iOp == EXPR_OP_DC) ){
		pTok = GenStateNodeFirstToken(pCallee->pRight);
		return (pTok && pTok < pNode->pStart) ? pTok->nLine : pNode->pStart->nLine;
	}
	if( pCallee->pOp == 0 && pCallee->pStart && pCallee->pStart < pNode->pStart ){
		/* a plain name: nothing but name pieces between it and the `(` */
		for( pTok = &pNode->pStart[-1] ; pTok >= pCallee->pStart ; --pTok ){
			if( !(pTok->nType & (PH7_TK_ID|PH7_TK_NSSEP))
			 && !(pTok == pCallee->pStart && (pTok->nType & PH7_TK_KEYWORD)
			  && (pTok[1].nType & PH7_TK_NSSEP)) ){
				/* (`namespace\f` is a name too) */
				return pNode->pStart->nLine;
			}
		}
		return pCallee->pStart->nLine;
	}
	return pNode->pStart->nLine;
}
/* Is the expression written in braces, `{(1)}` too (the parentheses are skipped)? */
static int GenStateNodeBraced(ph7_gen_state *pGen,ph7_expr_node *pNode)
{
	SyToken *p = GenStateNodeFirstToken(pNode);
	SyToken *pBase = pGen->pTokenSet ? (SyToken *)SySetBasePtr(pGen->pTokenSet) : 0;
	if( p == 0 ){
		return 0;
	}
	if( pBase && p >= pBase && p <= &pBase[SySetUsed(pGen->pTokenSet)] ){
		/* the walk back stops at the unit's first token: an expression that
		 * starts the unit (`f(...)->x = 1;`) has nothing before it */
		while( p > pBase ){
			--p;
			if( (p->nType & PH7_TK_LPAREN) == 0 ){
				return (p->nType & PH7_TK_OCB) != 0;
			}
		}
		return 0;
	}
	--p;
	while( p->nType & PH7_TK_LPAREN ){
		--p;
	}
	return (p->nType & PH7_TK_OCB) != 0;
}
static int GenStateFoldsFrom(ph7_gen_state *pGen,sxu32 nFirst,int bSpread)
{
	sxu32 n;
	sxu32 nLen = PH7_VmInstrLength(pGen->pVm);
	for( n = nFirst ; n < nLen ; ++n ){
		VmInstr *pIn = PH7_VmGetInstr(pGen->pVm,n);
		if( pIn == 0 ){
			return 0;
		}
		if( bSpread && pIn->iOp == PH7_OP_FLAG_SPREAD ){
			continue;   /* (an array literal's own `...` marker) */
		}
		if( pIn->iOp == PH7_OP_NOOP && pIn->iP1 == PH7_NOOP_ARRAYKEY ){
			continue;   /* (an array literal's key check) */
		}
		switch( pIn->iOp ){
		case PH7_OP_LOADC:
			/* A LOADC that still carries EXPAND is a NAME the runtime resolves --
			 * a constant -- and that is exactly what php does NOT fold: its
			 * compiler substitutes only the engine's own persistent constants, so
			 * a userland `const OBJ = new C();` reaches the runtime opcode and
			 * `OBJ instanceof C` is a real question. Folding it answered FALSE for
			 * every constant that holds an object. An ENGINE constant (M_PI,
			 * E_ALL) php does fold, when the name cannot mean a namespaced one. */
			if( (pIn->iP1 & PH7_LOADC_EXPAND) && !GenStateLoadsEngineConstant(pGen,pIn) ){
				return 0;
			}
			break;
		case PH7_OP_LOAD_MAP:
		case PH7_OP_CAT:
		case PH7_OP_CVT_INT: case PH7_OP_CVT_STR: case PH7_OP_CVT_REAL:
		case PH7_OP_CVT_BOOL: case PH7_OP_CVT_NUMC: case PH7_OP_CVT_NULL:
		case PH7_OP_UMINUS: case PH7_OP_UPLUS: case PH7_OP_BITNOT: case PH7_OP_LNOT:
		case PH7_OP_MUL: case PH7_OP_DIV: case PH7_OP_MOD: case PH7_OP_POW:
		case PH7_OP_ADD: case PH7_OP_SUB: case PH7_OP_SHL: case PH7_OP_SHR:
		case PH7_OP_LT: case PH7_OP_LE: case PH7_OP_GT: case PH7_OP_GE:
		case PH7_OP_SPACESHIP: case PH7_OP_EQ: case PH7_OP_NEQ:
		case PH7_OP_TEQ: case PH7_OP_TNE:
		case PH7_OP_BAND: case PH7_OP_BXOR: case PH7_OP_BOR:
			break;
		default:
			return 0;
		}
	}
	return nLen > nFirst;
}
static int GenStateInstanceofFoldsLhs(ph7_gen_state *pGen,sxu32 nFirst)
{
	return GenStateFoldsFrom(pGen,nFirst,0);
}
/*
 * Is everything compiled from instruction nFirst on a value php's compiler holds
 * as a constant -- literals, engine constants, pure operators, nested array
 * literals and their spreads? zend_try_ct_eval_array folds an array literal
 * only then, and only then refuses a spread of a non-array at compile time.
 */
PH7_PRIVATE int PH7_GenRangeIsConstant(ph7_gen_state *pGen,sxu32 nFirst)
{
	return GenStateFoldsFrom(pGen,nFirst,1);
}
/*
 * The child flags a subscript/property NAME is compiled under: whatever the access itself
 * was given, minus every context that belongs to the ACCESS rather than to the expression
 * that names it. Kept beside the LOAD_IDX arm that uses the same mask, since the two have
 * to agree -- a name parked ahead of the assigned value is compiled here and read back
 * there, and a difference between the two would compile one expression two ways.
 */
#define GEN_ACCESS_NAME_MASK  (~(EXPR_FLAG_LOAD_IDX_STORE \
	|EXPR_FLAG_LOAD_IDX_ISSET|EXPR_FLAG_LOAD_IDX_UNSET \
	|EXPR_FLAG_LOAD_IDX_UNSET_BASE \
	|EXPR_FLAG_LOAD_IDX_EMPTY|EXPR_FLAG_MEMBER_WRITE \
	|EXPR_FLAG_MEMBER_COALESCE \
	|EXPR_FLAG_QUIET_VAR|EXPR_FLAG_RMW_LOAD|EXPR_FLAG_DEFER_ARG))
/*
 * The NAME expression of one access, or 0 when the access has none to run.
 *
 * A subscript names its element with its single index node; `->` and `?->` name their
 * property with the right operand. `::` is left out on purpose: a static property's name
 * is folded into the OP_MEMBER itself rather than pushed, and the append form `[]` names
 * nothing.
 */
static ph7_expr_node * GenStateAccessNameNode(ph7_expr_node *pAccess)
{
	if( pAccess == 0 || pAccess->pOp == 0 ){
		return 0;
	}
	if( pAccess->pOp->iOp == EXPR_OP_SUBSCRIPT ){
		ph7_expr_node **apArg = (ph7_expr_node **)SySetBasePtr(&pAccess->aNodeArgs);
		return SySetUsed(&pAccess->aNodeArgs) == 1 ? apArg[0] : 0;
	}
	if( pAccess->pOp->iOp == EXPR_OP_ARROW || pAccess->pOp->iOp == EXPR_OP_NULLSAFE_ARROW ){
		return pAccess->pRight;
	}
	return 0;
}
/*
 * A static property's `${expr}` name whose expression can RUN (`C::${f()}`): php compiles
 * it where it is written, ahead of an assigned value, as any other dynamic name. A plain
 * `${$x}`, `$$x` or literal name is the fetch's own operand, read at the fetch.
 */
static int GenStateStaticNameRuns(ph7_expr_node *pAccess)
{
	ph7_expr_node *pName;
	SyToken *pIn,*pEnd;
	sxu32 nTok;
	if( pAccess == 0 || pAccess->pOp == 0 || pAccess->pOp->iOp != EXPR_OP_DC ){
		return 0;
	}
	pName = pAccess->pRight;
	if( pName == 0 || pName->pOp != 0 || pName->xCode != PH7_CompileVariable
	 || (pName->iFlags & EXPR_NODE_BRACED) || pName->pStart == 0
	 || pName->pEnd - pName->pStart < 3 ){
		return 0;
	}
	pIn = pName->pStart;
	pEnd = pName->pEnd;
	if( (pIn[0].nType & PH7_TK_DOLLAR) == 0 || (pIn[1].nType & PH7_TK_OCB) == 0
	 || (pEnd[-1].nType & PH7_TK_CCB) == 0 ){
		return 0;
	}
	nTok = (sxu32)((pEnd - 1) - (pIn + 2));
	if( nTok == 2 && (pIn[2].nType & PH7_TK_DOLLAR) && (pIn[3].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
		return 0;
	}
	if( nTok == 1 && (pIn[2].nType & (PH7_TK_NUM|PH7_TK_SSTR|PH7_TK_NOWDOC)) ){
		return 0;
	}
	return 1;
}
/*
 * Collect an assignment TARGET's dynamic names, in the order php evaluates them.
 *
 * php compiles `$a[k()][j()] = v()` as: the two subscript expressions, then the assigned
 * value, and only then the fetches that use them -- so `k()` and `j()` run before `v()`
 * does, while the array is still untouched by the write. PHL emits the value first and the
 * whole target after it, which reverses every one of those side effects.
 *
 * Only a name that can RUN is collected. php reads a plain `$var` or a literal name off the
 * fetch opline's own operand, at the fetch, which is AFTER the value: `$k = 'A'; $a[$k] =
 * f();` with an `f()` that assigns `'B'` to `$k` stores under `B` there, and under `B` here
 * for the same reason. Parking one of those would answer `A`, so the same shape test the
 * operand-snapshot rule turns on decides this too.
 *
 * Returns the count (0 = nothing to park, compile as before), or -1 when more than
 * PH7_STORE_KEY_MAX names in one target can run -- which compiles as before, in the old
 * order. The ceiling is a real one and it is set well past anything written: it takes NINE
 * running subscripts on a single assignment target to reach it.
 */
static int GenStateCollectStoreNames(ph7_expr_node *pTarget,ph7_expr_node **apOut,ph7_expr_node **ppBase)
{
	ph7_expr_node *apChain[32];
	ph7_expr_node *p = pTarget;
	int nChain = 0;
	int nOut = 0;
	int n;
	*ppBase = 0;
	while( p && p->pOp && (p->pOp->iOp == EXPR_OP_SUBSCRIPT
	    || p->pOp->iOp == EXPR_OP_ARROW || p->pOp->iOp == EXPR_OP_NULLSAFE_ARROW
	    || p->pOp->iOp == EXPR_OP_DC) ){
		if( nChain >= (int)SX_ARRAYSIZE(apChain) ){
			return -1;
		}
		apChain[nChain++] = p;
		p = p->pLeft;
	}
	if( nChain > 0 && p && GenStateArgRunsCode(p) && apChain[nChain-1]->pOp->iOp != EXPR_OP_SUBSCRIPT ){
		/* ...and before them the chain's BASE when it runs (`o()->p = v()`,
		 * `c()::$h = v()`): php compiles a call there where it is written, ahead of
		 * the value, as it does a dynamic name. A plain `$var` it fetches at the
		 * write, after the value. (A subscripted base, `f()[0] = v()`, is a write
		 * into a temporary whose type screen its own load raises: left in place.) */
		apOut[nOut++] = p;
		*ppBase = p;
	}
	/* The chain was walked outermost-first; php names them base-first. */
	for( n = nChain - 1 ; n >= 0 ; --n ){
		ph7_expr_node *pName = GenStateAccessNameNode(apChain[n]);
		if( GenStateStaticNameRuns(apChain[n]) ){
			pName = apChain[n]->pRight;
			pName->iFlags |= EXPR_NODE_STATIC_NAME;
		}else if( pName == 0 || !GenStateArgRunsCode(pName) ){
			continue;
		}
		if( nOut >= PH7_STORE_KEY_MAX ){
			return -1;
		}
		apOut[nOut++] = pName;
	}
	return nOut;
}
/*
 * TRUE when a piece of an assignment target that can RUN is not among the names
 * GenStateCollectStoreNames parked: a subscripted call base (`f()[0]`, written through as
 * its own temporary), or a static property's computed name (`C::${f()}`, compiled into
 * its access). A target compiled twice -- `??=`'s read and its write -- would run it twice.
 */
static int GenStateStoreChainUnparked(ph7_expr_node *pTarget,ph7_expr_node **apName,int nName)
{
	ph7_expr_node *p = pTarget;
	int n;
	while( p && p->pOp && (p->pOp->iOp == EXPR_OP_SUBSCRIPT
	    || p->pOp->iOp == EXPR_OP_ARROW || p->pOp->iOp == EXPR_OP_NULLSAFE_ARROW
	    || p->pOp->iOp == EXPR_OP_DC) ){
		if( p->pOp->iOp == EXPR_OP_DC ){
			SyToken *pTok;
			/* (a parked `${f()}` name runs once, ahead of the value) */
			for( n = 0 ; n < nName && apName[n] != p->pRight ; ++n );
			for( pTok = (n < nName || p->pRight == 0) ? 0 : p->pRight->pStart ; pTok && pTok < p->pRight->pEnd ; ++pTok ){
				if( pTok->nType & (PH7_TK_OCB|PH7_TK_LPAREN) ){
					return 1;
				}
			}
		}else{
			ph7_expr_node *pName = GenStateAccessNameNode(p);
			if( pName && GenStateArgRunsCode(pName) ){
				for( n = 0 ; n < nName && apName[n] != pName ; ++n );
				if( n >= nName ){
					return 1;
				}
			}
		}
		p = p->pLeft;
	}
	if( p && GenStateArgRunsCode(p) ){
		for( n = 0 ; n < nName && apName[n] != p ; ++n );
		if( n >= nName ){
			return 1;
		}
	}
	return 0;
}
/*
 * Where the parked name at index iSlot sits, counted down from the top of the stack, at the
 * moment the access that owns it is emitted.
 *
 * Above the parked run the stack holds exactly two things by then: the assigned value, and
 * the container this access is about to read -- every level of the chain consumes a
 * container and a name and leaves one element in their place, so the shape is the same at
 * every level. The parked names sit under that in push order, so the FIRST one parked is
 * the deepest.
 */
#define GEN_STORE_KEY_DEPTH(nParked,iSlot)  ((sxi32)((nParked) + 1 - (iSlot)))
static sxi32 GenStateEmitExprCode(ph7_gen_state *pGen,ph7_expr_node *pNode,sxi32 iFlags);
static sxi32 GenStatePropNameFold(ph7_gen_state *pGen,sxu32 nFirst,ph7_expr_node *pName);
static int GenStateIsPropNameExpr(ph7_gen_state *pGen,ph7_expr_node *pName);
/*
 * Compile the names GenStateCollectStoreNames picked, in its order, each leaving its value
 * on the stack: the run an assignment's access chain reads back with OP_PICK.
 */
static sxi32 GenStateParkStoreNames(ph7_gen_state *pGen,ph7_expr_node **apParked,int nParked,sxi32 iFlags)
{
	int nAt;
	sxi32 rc = SXRET_OK;
	for( nAt = 0 ; nAt < nParked ; ++nAt ){
		sxu32 nParkNsBase = SySetUsed(&pGen->aNullsafeJmp);
		/* The same flags the access arm would have compiled this name under:
		 * the access's own contexts masked off, and the reference-source
		 * marker with them -- the target emission strips that before it
		 * reaches a name too, since a name is never the source of a bind. */
		sxu32 nParkFirst = PH7_VmInstrLength(pGen->pVm);
		rc = GenStateEmitExprCode(&(*pGen),apParked[nAt],
			(iFlags & GEN_ACCESS_NAME_MASK & ~EXPR_FLAG_MEMBER_REFSRC)
				|EXPR_FLAG_RDONLY_LOAD);
		if( rc == SXRET_OK && (apParked[nAt]->iFlags & EXPR_NODE_STATIC_NAME) ){
			/* `C::${f()}`: the name alone -- the variable-variable read that closes
			 * it is the static access's to drop, as it does where it compiles one */
			VmInstr *pNameLoad = PH7_VmPeekInstr(pGen->pVm);
			if( pNameLoad && pNameLoad->iOp == PH7_OP_LOAD && pNameLoad->p3 == 0 ){
				(void)PH7_VmPopInstr(pGen->pVm);
			}
		}else if( rc == SXRET_OK && GenStateIsPropNameExpr(pGen,apParked[nAt]) ){
			rc = GenStatePropNameFold(&(*pGen),nParkFirst,apParked[nAt]);   /* (`$o->{[]} = v`) */
		}
		if( rc != SXRET_OK ){
			return rc;
		}
		/* Each name is its own nullsafe scope, exactly as it is where the
		 * subscript arm compiles it. */
		GenStatePatchNullsafeJumps(pGen, nParkNsBase);
	}
	return rc;
}
/*
 * Generate bytecode for a given expression tree.
 * If something goes wrong while generating bytecode
 * for the expression tree (A very unlikely scenario)
 * this function takes care of generating the appropriate
 * error message.
 */
/*
 * php's `zend_is_variable_or_call`: what may sit on the right of a destructuring
 * assignment whose target list binds BY REFERENCE. A variable, a property, a
 * static property, a subscript and a CALL can each hand a slot over; an array
 * literal, a string, `new`, and any computed value cannot, and php refuses those
 * at compile time rather than binding to a temporary.
 */
/* php's zend_is_call: a call, and a pipe, which php compiles to the call of
 * its right side (`$v |> f(...)` is `f($v)`). */
static int GenStateNodeIsCall(ph7_expr_node *pNode)
{
	return pNode && pNode->pOp
		&& (pNode->pOp->iOp == EXPR_OP_FUNC_CALL || pNode->pOp->iOp == EXPR_OP_PIPE);
}
static int GenStateNodeIsRefSource(ph7_expr_node *pNode)
{
	if( pNode == 0 ){
		return 0;
	}
	if( pNode->pOp ){
		return pNode->pOp->iOp == EXPR_OP_SUBSCRIPT
		    || pNode->pOp->iOp == EXPR_OP_ARROW
		    || pNode->pOp->iOp == EXPR_OP_NULLSAFE_ARROW
		    || pNode->pOp->iOp == EXPR_OP_DC
		    || GenStateNodeIsCall(pNode);
	}
	return pNode->xCode == PH7_CompileVariable;
}
/*
 * php's `zend_is_variable`: what isset() may ask about -- a variable (`$$a`
 * included), a subscript, a property, a nullsafe property and a static
 * property. A call, a constant, a class constant, a literal and every computed
 * value is the compile fatal "Cannot use isset() on the result of an
 * expression"; php never runs a program that writes one.
 */
static int GenStateNodeIsIssetOperand(ph7_expr_node *pNode)
{
	if( pNode == 0 ){
		return 0;
	}
	if( pNode->pOp == 0 ){
		return pNode->xCode == PH7_CompileVariable;
	}
	switch( pNode->pOp->iOp ){
	case EXPR_OP_SUBSCRIPT:
	case EXPR_OP_ARROW:
	case EXPR_OP_NULLSAFE_ARROW:
		return 1;
	case EXPR_OP_DC:
		/* `C::$s` is a static property; `C::K` a class constant */
		return pNode->pRight && pNode->pRight->pOp == 0
		    && pNode->pRight->xCode == PH7_CompileVariable;
	default:
		return 0;
	}
}
/*
 * The line php's AST gives an expression: a node takes its FIRST child's line, so
 * `$a\n+ 1` is the line of `$a`, not of the `+`.
 */
static sxu32 GenStateNodeAstLine(ph7_expr_node *pNode)
{
	while( pNode->pOp ){
		/* a ternary's condition is its first child */
		ph7_expr_node *pChild = pNode->pCond ? pNode->pCond
			: pNode->pLeft ? pNode->pLeft : pNode->pRight;
		if( pChild == 0 || pChild->pStart == 0 ){
			break;
		}
		pNode = pChild;
	}
	return pNode->pStart->nLine;
}
/*
 * Is this call node's callee the `isset` KEYWORD itself?
 *
 * isset() is a language construct, not a name: it reaches the call path as a
 * keyword token whose literal the compiler canonicalizes to "isset" (see
 * compile_node.c). A keyword used as a MEMBER name is excluded here for the same
 * reason it is excluded there — `$o->isset(...)` names a method — and so is any
 * callee that is an operator node rather than a bare literal.
 */
static int GenStateCalleeIsIsset(ph7_expr_node *pCallee)
{
	SyString *pName;
	if( pCallee == 0 || pCallee->pOp != 0 || pCallee->pStart == 0 ){
		return 0;
	}
	if( (pCallee->pStart->nType & PH7_TK_KEYWORD) == 0
	 || (pCallee->pStart->nType & PH7_TK_MEMBER_NAME) ){
		return 0;
	}
	pName = &pCallee->pStart->sData;
	return pName->nByte == sizeof("isset")-1
		&& SyStrnicmp(pName->zString,"isset",sizeof("isset")-1) == 0;
}
/*
 * Is this callee the keyword of a language CONSTRUCT that compiles to a call --
 * `isset`, `empty` or `eval`? (`unset`, `print` and the four file-inclusion words have
 * their own codegen and mark their OP_CALL directly.)
 *
 * The answer rides the emitted call as PH7_CALL_CONSTRUCT, which is what lets the
 * construct's hidden host function answer it and nothing else: see
 * PH7_VmGetHostFunction. Read off the token's KEYWORD ID, never its text -- only a
 * keyword token can produce one of these calls, and that is what makes the mark
 * unforgeable by a program.
 */
static int GenStateCalleeIsConstruct(ph7_expr_node *pCallee)
{
	sxu32 nKw;
	if( pCallee == 0 || pCallee->pOp != 0 || pCallee->pStart == 0 ){
		return 0;
	}
	if( (pCallee->pStart->nType & PH7_TK_KEYWORD) == 0
	 || (pCallee->pStart->nType & PH7_TK_MEMBER_NAME) ){
		return 0;
	}
	nKw = (sxu32)SX_PTR_TO_INT(pCallee->pStart->pUserData);
	return nKw == PH7_TKWRD_ISSET || nKw == PH7_TKWRD_EMPTY || nKw == PH7_TKWRD_EVAL;
}
/*
 * php folds a `new (expr)` class operand -- compiled here from instruction
 * nFirst on -- at compile time, and one that folds to anything but a string
 * (`new (1)`, `new (null)`, `new ([])`, `new (2 * 3)`) is its compile fatal
 * "Illegal class name". A folded string is still a run-time lookup, and so is
 * anything php's folder gives up on (`1 / 0`). pOpen is the group's '('.
 */
/*
 * Is this node a LITERAL to php's parser -- a number or a string with nothing
 * interpolated, or a concatenation of two such, which zend_ast_create_concat_op
 * joins while it parses? (A string that interpolates never folds anyway.)
 */
static int GenStateNodeIsLiteralValue(ph7_expr_node *pNode)
{
	if( pNode == 0 ){
		return 0;
	}
	if( pNode->pOp == 0 ){
		return pNode->xCode == PH7_CompileNumLiteral || pNode->xCode == PH7_CompileString
			|| pNode->xCode == PH7_CompileSimpleString || pNode->xCode == PH7_CompileHereDoc
			|| pNode->xCode == PH7_CompileNowDoc;
	}
	return pNode->pOp->iOp == EXPR_OP_DOT
		&& GenStateNodeIsLiteralValue(pNode->pLeft) && GenStateNodeIsLiteralValue(pNode->pRight);
}
/*
 * Does php's compiler fold this callee expression into a constant? Literals and
 * their concatenation fold while it parses, and chr()/ord()/strlen() of a literal
 * are evaluated as they compile; a cast, a ternary, `??`, any other call and a
 * user constant are left to run, which makes the call DYNAMIC (PH7_CALL_DYNAMIC).
 */
static int GenStateCalleeFolds(ph7_expr_node *pNode)
{
	ph7_expr_node **apArg;
	SyString *pName;
	if( GenStateNodeIsLiteralValue(pNode) ){
		return 1;
	}
	if( pNode->pOp == 0 ){
		return 0;
	}
	if( pNode->pOp->iOp == EXPR_OP_DOT ){
		return GenStateCalleeFolds(pNode->pLeft) && GenStateCalleeFolds(pNode->pRight);
	}
	if( pNode->pOp->iOp != EXPR_OP_FUNC_CALL || pNode->pLeft == 0 || pNode->pLeft->pOp != 0
	 || pNode->pLeft->xCode != PH7_CompileLiteral || pNode->pLeft->pStart == 0
	 || SySetUsed(&pNode->aNodeArgs) != 1 ){
		return 0;
	}
	apArg = (ph7_expr_node **)SySetBasePtr(&pNode->aNodeArgs);
	if( apArg[0] == 0 || apArg[0]->iFlags & (EXPR_NODE_SPREAD|EXPR_NODE_NAMED_ARG|EXPR_NODE_FCC)
	 || !GenStateNodeIsLiteralValue(apArg[0]) ){
		return 0;
	}
	pName = &pNode->pLeft->pStart->sData;
	return (pName->nByte == 3 && (SyStrnicmp(pName->zString,"chr",3) == 0
			|| SyStrnicmp(pName->zString,"ord",3) == 0))
		|| (pName->nByte == 6 && SyStrnicmp(pName->zString,"strlen",6) == 0);
}
static int GenStateCalleeIsDynamic(ph7_expr_node *pCallee)
{
	if( pCallee == 0 ){
		return 0;
	}
	if( pCallee->pOp == 0 ){
		/* `(NAME)(...)`: a constant, which php does not substitute */
		return (pCallee->iFlags & EXPR_NODE_PARENS) && pCallee->xCode == PH7_CompileLiteral
			&& pCallee->pStart && (pCallee->pStart->nType & PH7_TK_ID);
	}
	switch( pCallee->pOp->iOp ){
	case EXPR_OP_TYPECAST: case EXPR_OP_QUESTY: case EXPR_OP_NULLC:
	case EXPR_OP_FUNC_CALL: case EXPR_OP_DOT:
		return !GenStateCalleeFolds(pCallee);
	default:
		return 0;
	}
}
/*
 * Fold the operand compiled from instruction nFirst on as php's compiler does:
 * literals, engine constants and pure operators, a cast only when bCastsFold.
 * Answers 1 with *pOut set (the caller releases it) when it folded.
 */
static int GenStateFoldOperand(ph7_gen_state *pGen,sxu32 nFirst,int bCastsFold,ph7_value *pOut)
{
	SySet sBc;
	VmInstr sDone;
	sxu32 n;
	int bCast = 0, bFolded;
	PH7_MemObjInit(pGen->pVm,pOut);
	if( nFirst >= PH7_VmInstrLength(pGen->pVm) || !GenStateInstanceofFoldsLhs(pGen,nFirst) ){
		return 0;
	}
	SySetInit(&sBc,&pGen->pVm->sAllocator,sizeof(VmInstr));
	for( n = nFirst ; n < PH7_VmInstrLength(pGen->pVm) ; ++n ){
		VmInstr *pIn = PH7_VmGetInstr(pGen->pVm,n);
		switch( pIn->iOp ){
		case PH7_OP_CVT_INT: case PH7_OP_CVT_STR: case PH7_OP_CVT_REAL:
		case PH7_OP_CVT_BOOL: case PH7_OP_CVT_NUMC: case PH7_OP_CVT_NULL:
			bCast = 1;
			break;
		default:
			break;
		}
		SySetPut(&sBc,(const void *)pIn);
	}
	SyZero(&sDone,sizeof(VmInstr));
	sDone.iOp = PH7_OP_DONE;
	sDone.iP1 = 1;
	SySetPut(&sBc,(const void *)&sDone);
	/* GenStateInstanceofFoldsLhs admitted literals, engine constants and pure
	 * operators only, so the run below is the fold php's compiler makes. */
	bFolded = (bCastsFold || !bCast) && PH7_VmEvalConstExpr(pGen->pVm,&sBc,pOut);
	SySetRelease(&sBc);
	return bFolded;
}
/*
 * php's zend_try_ct_eval_class_const: a class constant php substitutes while it
 * compiles -- `K::C` naming a class already in its class table (declared earlier
 * and bound early, or loaded before this file compiled), a constant it may read
 * from anywhere (public, not #[\Deprecated], not a trait's own) whose value is a
 * literal. The operand compiled from nFirst is exactly that fetch: the class and
 * constant names loaded, then OP_MEMBER's class-constant form. A class still
 * waiting for its declaration statement is none php knows yet.
 */
static int GenStateConstAttrValue(ph7_gen_state *pGen,ph7_class *pClass,ph7_class_attr *pAttr,int iDepth,int bInScope,ph7_value *pOut);
/*
 * Was pRef declared in pClass before pUser? The constant table walks in
 * declaration order, so the one met FIRST is the older.
 */
static int GenStateConstDeclaredBefore(ph7_class *pClass,ph7_class_attr *pRef,ph7_class_attr *pUser)
{
	SyHashEntry *pEntry;
	SyHashResetLoopCursor(&pClass->hConst);
	while( (pEntry = SyHashGetNextEntry(&pClass->hConst)) != 0 ){
		ph7_class_attr *p = (ph7_class_attr *)pEntry->pUserData;
		if( p == pRef ){
			return 1;
		}
		if( p == pUser ){
			return 0;
		}
	}
	return 0;
}
/*
 * One class-constant fetch inside another constant's initializer, as php's
 * compiler reduces it while it compiles the declaration: `self::C` (or the
 * class's own name) for a constant DECLARED EARLIER in that class, or `K::C` of
 * another class php already knows, the constant its own -- never an inherited
 * one (php has not linked the parent yet) nor `parent::`.
 */
static int GenStateConstFetchValue(ph7_gen_state *pGen,ph7_class *pCtx,ph7_class_attr *pUser,
	const char *zCls,sxu32 nCls,const char *zName,sxu32 nName,int iDepth,ph7_value *pOut)
{
	ph7_class *pClass;
	ph7_class_attr *pAttr;
	while( nCls > 0 && zCls[0] == '\\' ){
		zCls++;
		nCls--;
	}
	if( nCls == 4 && SyStrnicmp(zCls,"self",4) == 0 ){
		pClass = pCtx;
	}else if( nCls == 0 || (nCls == 6 && (SyStrnicmp(zCls,"parent",6) == 0 || SyStrnicmp(zCls,"static",6) == 0)) ){
		return 0;
	}else{
		/* a class php already KNOWS: its compiler never runs an autoloader (and one
		 * here would compile another file under this compile's literal table) */
		pClass = PH7_VmLookupClass(pGen->pVm,zCls,nCls);
		if( pClass == 0 || (pClass->iFlags & (PH7_CLASS_LATEBIND|PH7_CLASS_HIDDEN|PH7_CLASS_TRAIT)) ){
			return 0;
		}
	}
	if( pClass == 0 ){
		return 0;
	}
	pAttr = PH7_ClassExtractConstant(pClass,zName,nName);
	if( pAttr == 0 || (pAttr->pDeclClass && pAttr->pDeclClass != pClass) ){
		return 0;
	}
	if( pClass == pCtx && !GenStateConstDeclaredBefore(pClass,pAttr,pUser) ){
		return 0;
	}
	return GenStateConstAttrValue(pGen,pClass,pAttr,iDepth + 1,pClass == pCtx,pOut);
}
/*
 * The value php's compiler holds for constant pAttr of pClass: its initializer
 * folded, the class-constant fetches inside it reduced first (php's
 * zend_eval_const_expr), when it is a literal php could substitute -- public,
 * not #[\Deprecated], not a trait's own.
 */
static int GenStateConstAttrValue(ph7_gen_state *pGen,ph7_class *pClass,ph7_class_attr *pAttr,int iDepth,int bInScope,ph7_value *pOut)
{
	VmInstr *aIn;
	SySet sSub;
	sxu32 n,nIn;
	int bFolded;
	PH7_MemObjInit(pGen->pVm,pOut);
	if( iDepth > 16 || (pAttr->iFlags & PH7_CLASS_ATTR_CONSTANT) == 0
	 || (pAttr->iProtection != PH7_CLASS_PROT_PUBLIC && !bInScope) || SySetUsed(&pAttr->aAttrs) > 0
	 || SySetUsed(&pAttr->aByteCode) == 0
	 || (pAttr->pDeclClass && (pAttr->pDeclClass->iFlags & PH7_CLASS_TRAIT)) ){
		return 0;
	}
	aIn = (VmInstr *)SySetBasePtr(&pAttr->aByteCode);
	nIn = SySetUsed(&pAttr->aByteCode);
	SySetInit(&sSub,&pGen->pVm->sAllocator,sizeof(VmInstr));
	for( n = 0 ; n < nIn ; ++n ){
		if( n + 2 < nIn && aIn[n].iOp == PH7_OP_LOADC && aIn[n+1].iOp == PH7_OP_LOADC
		 && aIn[n+2].iOp == PH7_OP_MEMBER && aIn[n+2].iP1 == 1 && aIn[n+2].p3 == 0 ){
			ph7_value *pLitCls = (ph7_value *)SySetAt(&pGen->pVm->aLitObj,(sxu32)aIn[n].iP2);
			ph7_value *pLitName = (ph7_value *)SySetAt(&pGen->pVm->aLitObj,(sxu32)aIn[n+1].iP2);
			ph7_value sRef;
			if( pLitCls && pLitName && (pLitCls->iFlags & MEMOBJ_STRING) && (pLitName->iFlags & MEMOBJ_STRING)
			 && GenStateConstFetchValue(pGen,pClass,pAttr,
				(const char *)SyBlobData(&pLitCls->sBlob),SyBlobLength(&pLitCls->sBlob),
				(const char *)SyBlobData(&pLitName->sBlob),SyBlobLength(&pLitName->sBlob),iDepth,&sRef) ){
				sxu32 nIdx;
				ph7_value *pLit = PH7_ReserveConstObj(pGen->pVm,&nIdx);
				VmInstr sLoad;
				if( pLit == 0 ){
					PH7_MemObjRelease(&sRef);
					SySetRelease(&sSub);
					return 0;
				}
				PH7_MemObjInit(pGen->pVm,pLit);
				PH7_MemObjStore(&sRef,pLit);
				PH7_MemObjRelease(&sRef);
				sLoad = aIn[n];
				sLoad.iP1 = 0;
				sLoad.iP2 = (sxi32)nIdx;
				SySetPut(&sSub,(const void *)&sLoad);
				n += 2;
				continue;
			}
		}
		SySetPut(&sSub,(const void *)&aIn[n]);
	}
	bFolded = PH7_GenFoldsCompiled(pGen,&sSub,pOut);
	SySetRelease(&sSub);
	return bFolded;
}
/*
 * php's zend_is_scope_known(): code whose class php can tell while it compiles
 * -- a method's body. A closure (an arrow function too) is bound later, and a
 * named function declared inside a method has no class at all.
 */
static int GenStateScopeKnown(ph7_gen_state *pGen)
{
	GenBlock *pBlock;
	for( pBlock = pGen->pCurrent ; pBlock ; pBlock = pBlock->pParent ){
		if( (pBlock->iFlags & GEN_BLOCK_FUNC) && pBlock->pUserData ){
			ph7_vm_func *pFunc = (ph7_vm_func *)pBlock->pUserData;
			return (pFunc->iFlags & (VM_FUNC_CLOSURE|VM_FUNC_ARROW)) == 0
				&& (pFunc->iFlags & VM_FUNC_CLASS_METHOD) != 0;
		}
	}
	return 0;
}
static int GenStateClassConstFold(ph7_gen_state *pGen,sxu32 nFirst,ph7_value *pOut)
{
	VmInstr *pCls,*pName,*pMember;
	ph7_value *pLitCls,*pLitName;
	ph7_class *pClass;
	ph7_class_attr *pAttr;
	const char *zCls;
	sxu32 nCls;
	if( PH7_VmInstrLength(pGen->pVm) != nFirst + 3 ){
		return 0;
	}
	pCls = PH7_VmGetInstr(pGen->pVm,nFirst);
	pName = PH7_VmGetInstr(pGen->pVm,nFirst + 1);
	pMember = PH7_VmGetInstr(pGen->pVm,nFirst + 2);
	if( pCls == 0 || pName == 0 || pMember == 0 || pCls->iOp != PH7_OP_LOADC || pName->iOp != PH7_OP_LOADC
	 || pMember->iOp != PH7_OP_MEMBER || pMember->iP1 != 1 || pMember->p3 != 0 ){
		return 0;
	}
	pLitCls = (ph7_value *)SySetAt(&pGen->pVm->aLitObj,(sxu32)pCls->iP2);
	pLitName = (ph7_value *)SySetAt(&pGen->pVm->aLitObj,(sxu32)pName->iP2);
	if( pLitCls == 0 || pLitName == 0 || (pLitCls->iFlags & MEMOBJ_STRING) == 0
	 || (pLitName->iFlags & MEMOBJ_STRING) == 0 ){
		return 0;
	}
	zCls = (const char *)SyBlobData(&pLitCls->sBlob);
	nCls = SyBlobLength(&pLitCls->sBlob);
	while( nCls > 0 && zCls[0] == '\\' ){
		zCls++;
		nCls--;
	}
	if( nCls == 0 || (nCls == 6 && (SyStrnicmp(zCls,"parent",6) == 0 || SyStrnicmp(zCls,"static",6) == 0)) ){
		return 0;
	}
	if( pGen->pCurClass && (pGen->pCurClass->iFlags & PH7_CLASS_TRAIT) == 0 && GenStateScopeKnown(pGen)
	 && ((nCls == 4 && SyStrnicmp(zCls,"self",4) == 0)
	  || (SyStringLength(&pGen->pCurClass->sName) == nCls
	   && SyStrnicmp(SyStringData(&pGen->pCurClass->sName),zCls,nCls) == 0)) ){
		/* inside the body php is compiling (class_name_refers_to_active_ce):
		 * the constants that body has declared so far, of any visibility --
		 * its parent's are not there yet */
		pClass = pGen->pCurClass;
		pAttr = PH7_ClassExtractConstant(pClass,(const char *)SyBlobData(&pLitName->sBlob),SyBlobLength(&pLitName->sBlob));
		if( pAttr == 0 || (pAttr->pDeclClass && pAttr->pDeclClass != pClass) ){
			return 0;
		}
		return GenStateConstAttrValue(pGen,pClass,pAttr,0,1,pOut);
	}
	if( nCls == 4 && SyStrnicmp(zCls,"self",4) == 0 ){
		return 0;
	}
	/* (no autoloader at compile time: see GenStateConstFetchValue) */
	pClass = PH7_VmLookupClass(pGen->pVm,zCls,nCls);
	if( pClass == 0 || (pClass->iFlags & (PH7_CLASS_LATEBIND|PH7_CLASS_HIDDEN|PH7_CLASS_TRAIT)) ){
		return 0;
	}
	pAttr = PH7_ClassExtractConstant(pClass,(const char *)SyBlobData(&pLitName->sBlob),SyBlobLength(&pLitName->sBlob));
	if( pAttr == 0 ){
		return 0;
	}
	/* (an inherited constant's initializer reads `self::` as the class that
	 * declared it) */
	return GenStateConstAttrValue(pGen,pAttr->pDeclClass ? pAttr->pDeclClass : pClass,pAttr,0,0,pOut);
}
/*
 * php's zend_compile_binary_op turns a CONSTANT operand of `.` into a string at
 * compile time -- a literal, an engine constant, a folded expression -- so it is
 * written with the precision in force when the file was COMPILED: after
 * `ini_set('precision', 17)`, `'x' . 0.1` is still `x0.1` while `'x' . $f` with
 * the same 0.1 is `x0.10000000000000001`. An array keeps php's run-time cast (its
 * "Array to string conversion"), and a string needs nothing. A NAN warns while
 * the file compiles (at nLine), ahead of anything the script prints. A CONSTANT
 * EXPRESSION (a default, a constant's value) is no compiled `.` in php but an AST
 * kept as written -- Reflection exports `PHP_INT_MAX . K` with the int -- so it
 * is left alone.
 */
static sxi32 GenStateCatOperandToString(ph7_gen_state *pGen,sxu32 nFirst,sxu32 nLine)
{
	ph7_value sVal;
	ph7_value *pStr;
	sxu32 nIdx;
	if( pGen->nConstExpr > 0 ){
		return SXRET_OK;
	}
	if( !(GenStateFoldOperand(pGen,nFirst,0,&sVal) || GenStateClassConstFold(pGen,nFirst,&sVal))
	 || (sVal.iFlags & (MEMOBJ_STRING|MEMOBJ_HASHMAP|MEMOBJ_OBJ|MEMOBJ_RES)) ){
		PH7_MemObjRelease(&sVal);
		return SXRET_OK;
	}
	if( (sVal.iFlags & MEMOBJ_REAL) && PH7_IS_NAN(sVal.rVal)
	 && PH7_GenCompileError(pGen,E_WARNING,nLine,"unexpected NAN value was coerced to string") == SXERR_ABORT ){
		PH7_MemObjRelease(&sVal);
		return SXERR_ABORT;
	}
	PH7_MemObjToString(&sVal);
	pStr = PH7_ReserveConstObj(pGen->pVm,&nIdx);
	if( pStr == 0 ){
		PH7_MemObjRelease(&sVal);
		PH7_GenCompileError(pGen,E_ERROR,1,"PH7 engine is running out of memory");
		return SXERR_ABORT;
	}
	PH7_MemObjInit(pGen->pVm,pStr);
	PH7_MemObjStore(&sVal,pStr);
	PH7_MemObjRelease(&sVal);
	nIdx = GenStateShareStrLiteral(&(*pGen),nIdx);   /* (one slot per value) */
	while( PH7_VmInstrLength(pGen->pVm) > nFirst ){
		(void)PH7_VmPopInstr(pGen->pVm);
	}
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,(sxi32)nIdx,0,0);
	return SXRET_OK;
}
/*
 * The same question of an expression compiled into a container of its own (pBc,
 * ended by the OP_DONE its compiler appends): does php's compiler fold it, and to
 * what? A match condition is one (see GenStateMatchNoteCond).
 */
PH7_PRIVATE int PH7_GenFoldsCompiled(ph7_gen_state *pGen,SySet *pBc,ph7_value *pOut)
{
	SySet *pSave = PH7_VmGetByteCodeContainer(pGen->pVm);
	VmInstr *aIn = (VmInstr *)SySetBasePtr(pBc);
	SySet sProg;
	sxu32 n;
	int bFolded;
	SySetInit(&sProg,&pGen->pVm->sAllocator,sizeof(VmInstr));
	for( n = 0 ; n < SySetUsed(pBc) && aIn[n].iOp != PH7_OP_DONE ; ++n ){
		SySetPut(&sProg,(const void *)&aIn[n]);
	}
	PH7_VmSetByteCodeContainer(pGen->pVm,&sProg);
	bFolded = GenStateFoldOperand(pGen,0,0,pOut);
	PH7_VmSetByteCodeContainer(pGen->pVm,pSave);
	SySetRelease(&sProg);
	return bFolded;
}
/*
 * Is pName written as a property name's EXPRESSION -- `$o->{e}`, `C::${e}`? (A
 * subscript key is in `[ ]`, a plain name is no expression at all.)
 */
static int GenStateIsPropNameExpr(ph7_gen_state *pGen,ph7_expr_node *pName)
{
	SyToken *p;
	if( pName == 0 ){
		return 0;
	}
	if( GenStateNodeBraced(pGen,pName) ){
		return 1;
	}
	p = pName->pStart;
	return p && (p->nType & PH7_TK_DOLLAR) && (p[1].nType & PH7_TK_OCB);
}
/*
 * A variable or property name written as an expression, compiled from instruction
 * nFirst on: php's compiler turns one it can fold into a string while it compiles,
 * so an ARRAY there is "Array", with the conversion's warning raised before the
 * script runs (at nLine) and none at run time.
 */
PH7_PRIVATE sxi32 PH7_GenNameFoldArray(ph7_gen_state *pGen,sxu32 nFirst,sxu32 nLine)
{
	ph7_value sName;
	sxi32 rc = SXRET_OK;
	if( GenStateFoldOperand(pGen,nFirst,0,&sName) && (sName.iFlags & MEMOBJ_HASHMAP) ){
		SyString sArray = { "Array", sizeof("Array")-1 };
		ph7_value *pConst;
		sxu32 nIdx;
		rc = PH7_GenCompileError(pGen,E_WARNING,nLine,"Array to string conversion");
		if( rc != SXERR_ABORT ){
			while( PH7_VmInstrLength(pGen->pVm) > nFirst ){
				(void)PH7_VmPopInstr(pGen->pVm);
			}
			pConst = PH7_ReserveConstObj(pGen->pVm,&nIdx);
			if( pConst == 0 ){
				PH7_GenCompileError(&(*pGen),E_ERROR,1,"PH7 engine is running out of memory");
				rc = SXERR_ABORT;
			}else{
				PH7_MemObjInitFromString(pGen->pVm,pConst,&sArray);
				nIdx = GenStateShareStrLiteral(&(*pGen),nIdx);
				PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,(sxi32)nIdx,0,0);
				rc = SXRET_OK;
			}
		}
	}
	PH7_MemObjRelease(&sName);
	return rc;
}
/* (the same, for a property name: its warning stands on the expression's first line) */
static sxi32 GenStatePropNameFold(ph7_gen_state *pGen,sxu32 nFirst,ph7_expr_node *pName)
{
	SyToken *pTok = GenStateNodeFirstToken(pName);
	return PH7_GenNameFoldArray(pGen,nFirst,pTok ? pTok->nLine : 0);
}
/*
 * php evaluates a constant expression that did not fold by walking its AST
 * (zend_ast_evaluate), and that walker's array literal spreads an ARRAY only:
 * a Traversable from `new`, an enum case or a constant holding null is "Only
 * arrays can be unpacked in constant expression" where ordinary code would walk
 * the iterator or name the type. Its property fetch reads an ENUM case's and
 * nothing else's: any other object is "Fetching properties on non-enums in
 * constant expressions is not allowed", and its `[]` takes no object at all
 * ("Cannot use [] on objects in constant expression"). Its class-constant fetch
 * names a missing constant by the class AS WRITTEN (`Undefined constant self::B`).
 * Mark every LOAD_MAP, member fetch and subscript an initializer emitted from
 * nFirst on; a
 * closure body inside it compiled into a container of its own and stays
 * ordinary code.
 */
PH7_PRIVATE void PH7_GenMarkConstExpr(ph7_gen_state *pGen,sxu32 nFirst)
{
	sxu32 n;
	for( n = nFirst ; n < PH7_VmInstrLength(pGen->pVm) ; ++n ){
		VmInstr *pI = PH7_VmGetInstr(pGen->pVm,n);
		if( pI->iOp == PH7_OP_LOAD_MAP ){
			pI->iP2 |= PH7_LOADMAP_CONSTEXPR;
		}else if( pI->iOp == PH7_OP_FLAG_SPREAD ){
			pI->iP1 = 1;        /* (the walker unpacks it, arrays only) */
		}else if( pI->iOp == PH7_OP_NOOP && pI->iP1 == PH7_NOOP_ARRAYKEY ){
			pI->iP1 = 0;        /* (the walker's LOAD_MAP checks its keys) */
		}else if( (pI->iOp == PH7_OP_MEMBER && pI->iP1 == 0) || pI->iOp == PH7_OP_LOAD_IDX ){
			pI->bDiscard = 1;   /* VmInstr::bDiscard's third meaning */
		}else if( pI->iOp == PH7_OP_MEMBER && pI->p3 == 0 && pI->iP1 != 2 && pI->bRefSrc == 0 ){
			pI->bRefSrc = 6;    /* a CLASS CONSTANT fetch of a constant expression */
		}
	}
}
/* GenStateFoldOperand for the other compiler units (an array literal's spread). */
PH7_PRIVATE int PH7_GenFoldOperand(ph7_gen_state *pGen,sxu32 nFirst,int bCastsFold,ph7_value *pOut)
{
	return GenStateFoldOperand(pGen,nFirst,bCastsFold,pOut);
}
/* The line php names for a folded operand starting at pOpen: the line its last
 * token was read at (a redundant group's or an array literal's closers aside). */
static sxu32 GenStateFoldedOperandLine(ph7_gen_state *pGen,SyToken *pOpen)
{
	SyToken *pLast = pOpen;
	if( pOpen < pGen->pEnd && (pOpen->nType & (PH7_TK_LPAREN|PH7_TK_OSB)) ){
		SyToken *pClose;
		PH7_DelimitNestedTokens(&pOpen[1],pGen->pEnd,(pOpen->nType & PH7_TK_LPAREN) ? PH7_TK_LPAREN : PH7_TK_OSB,
			(pOpen->nType & PH7_TK_LPAREN) ? PH7_TK_RPAREN : PH7_TK_CSB,&pClose);
		pLast = &pClose[-1];
		/* A folded operand cannot end in a call or a subscript, so every ')'
		 * or ']' before the group's own closes a redundant group or an array
		 * literal, and php's folded value carries its last ELEMENT's line. */
		while( pLast > pOpen && (pLast->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_COMMA)) ){
			pLast--;
		}
	}
	return pLast->nLine;
}
/*
 * php folds a `new (expr)` class operand -- compiled here from instruction
 * nFirst on -- at compile time, and one that folds to anything but a string
 * (`new (1)`, `new (null)`, `new ([])`, `new (2 * 3)`) is its compile fatal
 * "Illegal class name". A folded string is still a run-time lookup, and so is
 * anything php's folder gives up on (`1 / 0`). pOpen is the group's '('. The
 * folder leaves a cast alone under `new` (`new ((int) "5")` is the run-time
 * refusal); a `::` constant's class operand folds one (bCastsFold).
 */
static sxi32 GenStateNewOperandScreen(ph7_gen_state *pGen,sxu32 nFirst,SyToken *pOpen,int bCastsFold)
{
	ph7_value sVal;
	int bIllegal = GenStateFoldOperand(pGen,nFirst,bCastsFold,&sVal) && (sVal.iFlags & MEMOBJ_STRING) == 0;
	sxi32 rc;
	PH7_MemObjRelease(&sVal);
	if( bIllegal ){
		rc = PH7_GenCompileError(pGen,E_ERROR,GenStateFoldedOperandLine(pGen,pOpen),"Illegal class name");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	return SXRET_OK;
}
/*
 * Has the compile recursed so deep that the native stack is nearly gone? php's
 * parser keeps a stack of its own, and a source nested past it is its "memory
 * exhausted" parse error -- or, where only its compiler recurses (a long chain
 * of a left-associative operator), its "Maximum call stack size" fatal. PHL's
 * parser and compiler recurse on the C stack instead, and one nested deep enough
 * crashed. Asked at the recursive steps; once it said so (bStackOut) every one
 * answers yes, and the compile unwinds. A thread or a coroutine stack outside
 * the one the first compile found is not judged.
 */
PH7_PRIVATE int PH7_GenStackExhausted(ph7_gen_state *pGen,int bCompiling)
{
#if defined(__GNUC__)
	/* the FRAME's address: a local's or a parameter's is not on this stack at all
	 * under AddressSanitizer's fake stack, and the guard then never judged */
	const char *zHere = (const char *)__builtin_frame_address(0);
#else
	const char *zHere = (const char *)&pGen;
#endif
	sxu32 nLine = 0;
	if( pGen->bStackOut ){
		return 1;
	}
	if( pGen->zStackLow == 0 || zHere >= pGen->zStackFloor || zHere < pGen->zStackLow ){
		return 0;
	}
	pGen->bStackOut = 1;
	if( pGen->pTokenSet && SySetUsed(pGen->pTokenSet) > 0 ){
		/* the token being read, which a sub-slice's end may already have passed */
		SyToken *pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
		SyToken *pLast = &pBase[SySetUsed(pGen->pTokenSet) - 1];
		SyToken *pAt = pGen->pIn;
		if( pAt == 0 || pAt < pBase || pAt > pLast ){
			pAt = pLast;
		}
		nLine = pAt->nLine;
	}
	if( bCompiling ){
		PH7_GenCompileError(pGen,E_ERROR,nLine,
			"Maximum call stack size of %u bytes (zend.max_allowed_stack_size - zend.reserved_stack_size)"
			" reached during compilation. Try splitting expression",
			(sxu32)(pGen->zStackHigh - pGen->zStackLow) - (48u << 10));
	}else{
		PH7_GenCompileError(pGen,E_PARSE,nLine,"memory exhausted");
	}
	return 1;
}
static sxi32 GenStateEmitExprCode(
	ph7_gen_state *pGen,  /* Code generator state */
	ph7_expr_node *pNode, /* Root of the expression tree */
	sxi32 iFlags /* Control flags */
	)
{
	VmInstr *pInstr;
	sxu32 nJmpIdx;
	sxi32 iP1 = 0;
	sxu32 iP2 = 0;
	void *p3  = 0;
	sxi32 iVmOp;
	sxi32 rc;
	if( PH7_GenStackExhausted(pGen,pNode && pNode->pOp && pNode->pLeft && pNode->pRight
	   && pNode->pOp->iAssoc == 0x01 /* parse.c's EXPR_OP_ASSOC_LEFT */) ){
		return SXERR_ABORT;
	}
	int bIsChainOp = 0; /* Set below once we know pNode->pOp */
	int bFcc = 0;       /* First-class callable `f(...)`: emit OP_LOAD_FCC, not OP_CALL */
	int bFccInstance = 0; /* a first-class callable of an instance method: `$o->m(...)` */
	int bScopeKw = 0;   /* The class operand is a literal self/static/parent (see
	                     * GenStateLitIsScopeKeyword): stamped on the emitted op */
	sxu32 nRhsNsBase = 0;
	sxi32 iRhsFlags = 0; /* control flags the RIGHT operand is compiled under */
	sxu32 nLhsFirst = 0; /* instruction index the LEFT operand starts at */
	int bCeBadClass = 0;  /* a constant expression's `X::{name}` of a folded non-string X */
	int bMoveLhs = 0;    /* the LEFT operand's load was lifted past the RIGHT one */
	int bNewValueOperand = 0; /* a `new` whose whole operand is a `( expr )` group */
	VmInstr sMovedLhs;   /* ...and this is it, verbatim */
	/* Consumed here so it describes THIS node only — the direct operand of a `new` —
	 * and never travels down into the operand's own sub-expressions. */
	int bNewCallee = (iFlags & EXPR_FLAG_NEW_CALLEE) != 0;
	/* ...and whether this `::` is a call's callee, read before anything below
	 * compiles a call of its own */
	int bDcIsCallee = pGen->pCalleeDc != 0 && pGen->pCalleeDc == pNode;
	int nParked = 0;                          /* assignment target names parked on the stack */
	int nPreParked = 0;                       /* ...by a `??=` before its read (it drops them) */
	int iOuterLift = 0;
	int nOuterParked = 0;                     /* ...and what an enclosing emission had parked */
	ph7_expr_node **apOuterParked = 0;
	ph7_expr_node *pOuterBase = 0, *pParkedBase = 0;
	ph7_expr_node *apParked[PH7_STORE_KEY_MAX];
	iFlags &= ~EXPR_FLAG_NEW_CALLEE;
	if( bDcIsCallee ){
		/* (spent: a later tree's node may be allocated at the same address) */
		pGen->pCalleeDc = 0;
	}
	if( pGen->nStoreKey > 0 ){
		/* This node is a target name that was already compiled and parked, ahead of the
		 * assigned value; its access is being emitted now, so read it back rather than
		 * running it a second time. */
		int iSlot;
		for( iSlot = 0 ; iSlot < pGen->nStoreKey ; ++iSlot ){
			if( pGen->apStoreKey[iSlot] == pNode ){
				/* (the base is read back before any container sits above the value) */
				PH7_VmEmitInstr(pGen->pVm,PH7_OP_PICK,
					GEN_STORE_KEY_DEPTH(pGen->nStoreKey,iSlot) - (pNode == pGen->pStoreBase ? 1 : 0)
						- pGen->iStoreKeyLift,0,0,0);
				return SXRET_OK;
			}
		}
	}
	if( pNode->pStart ){
		/* php's zend_compile_expr: entering a node moves CG(zend_lineno) to it */
		SyToken *pFirst = GenStateNodeFirstToken(pNode);
		sxu32 nLine = pFirst ? pFirst->nLine : pNode->pStart->nLine;
		/* php enters its nodes parent-first, left to right, so the line only grows;
		 * a node phl comes back to after its operands (a parked assignment
		 * target) does not move it back */
		if( nLine > pGen->nExprLine ){
			pGen->nExprLine = nLine;
		}
	}
	if( pNode->xCode ){
		SyToken *pTmpIn,*pTmpEnd;
		/* Compile node */
		SWAP_DELIMITER(pGen,pNode->pStart,pNode->pEnd);
		rc = pNode->xCode(&(*pGen),iFlags);
		RE_SWAP_DELIMITER(pGen);
		return rc;
	}
	if( pNode->pOp == 0 ){
		PH7_GenCompileError(&(*pGen),E_ERROR,pNode->pStart->nLine,
			"Invalid expression node,PH7 is aborting compilation");
		return SXERR_ABORT;
	}
	iVmOp = pNode->pOp->iVmOp;
	if( iVmOp == PH7_OP_STORE_REF && pNode->pLeft && PH7_ExprNodeIsThis(pNode->pLeft) ){
		/* `$t =& $this` is a VALUE assignment. php's `$this` is not a slot a
		 * reference can name -- the receiver lives in the frame's own field, not
		 * in a variable -- so the bind quietly degrades to a copy of the object
		 * HANDLE: `$t` gets a slot of its own, `$t->v = 9` still reaches the same
		 * object (that is identity, not reference), and `$t = 5` leaves `$this`
		 * an object. Binding the slot instead let a write through the alias
		 * REPLACE the receiver for the rest of the call. The operands were
		 * swapped in parse.c, so the source is pLeft. */
		iVmOp = PH7_OP_STORE;
	}
	if( iVmOp == PH7_OP_CVT_NULL ){
		/* php 8 removed the (unset) cast. Error recorded (nErr>0 fails the
		 * whole compile); keep emitting so expression codegen stays aligned
		 * and later errors are still reported. */
		rc = PH7_GenCompileError(&(*pGen),E_ERROR,pNode->pStart->nLine,
			"The (unset) cast is no longer supported");
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
	}
	if( pNode->pOp->iOp == EXPR_OP_NULLC_ASSIGN ){
		sxu32 nJmp = 0;
		sxu32 nNcNsBase;
		VmInstr *pInstrFix;
		/* Null coalescing assignment requires a custom compile order: the LHS
		 * target (pRight for prec-18 right-assoc ops) must be evaluated first
		 * so we can short-circuit the RHS when LHS is non-null. Pass
		 * EXPR_FLAG_LOAD_IDX_STORE so subscript LHS auto-vivifies and the
		 * stack slot carries a writable nIdx. */
		if( pNode->pRight ){
			/* `$a[] ??= v` READS its target before deciding to write, so php refuses the
			 * append form anywhere in that target's chain (`$a[][0] ??= v` too), even
			 * though the same tag makes every other `[]` on this path a legal write
			 * target. Only the container chain is walked — a `[]` inside an INDEX
			 * expression is an ordinary read and the subscript codegen refuses it. */
			ph7_expr_node *pTgt = pNode->pRight;
			while( pTgt && pTgt->pOp && (pTgt->pOp->iOp == EXPR_OP_SUBSCRIPT
			      || pTgt->pOp->iOp == EXPR_OP_ARROW || pTgt->pOp->iOp == EXPR_OP_DC) ){
				if( pTgt->pOp->iOp == EXPR_OP_SUBSCRIPT && SySetUsed(&pTgt->aNodeArgs) < 1 ){
					break;
				}
				pTgt = pTgt->pLeft;
			}
			if( pTgt && pTgt->pOp && pTgt->pOp->iOp == EXPR_OP_SUBSCRIPT
			 && SySetUsed(&pTgt->aNodeArgs) < 1 ){
				rc = PH7_GenCompileError(&(*pGen),E_ERROR,
					pNode->pRight->pStart ? pNode->pRight->pStart->nLine : 0,
					GenStateNodeIsGlobals(pTgt->pLeft) ? "Cannot append to $GLOBALS" : "Cannot use [] for reading");
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			/* …and only THEN the write-target rules, php's order: `strval(1)[] ??= 3`
			 * is the append refusal, not the specialized-builtin one. `??=` compiles
			 * its own way and so never reached this check at all, which is why
			 * `(new A)->p ??= 3` and `"lit"->p->q ??= 3` used to run. */
			rc = GenStateWriteTargetCheck(&(*pGen),pNode->pRight,0);
			if( rc != SXRET_OK ){
				return rc;
			}
			if( pNode->pLeft && pNode->pRight->pOp
			 && (pNode->pRight->pOp->iOp == EXPR_OP_SUBSCRIPT || pNode->pRight->pOp->iOp == EXPR_OP_ARROW
			  || pNode->pRight->pOp->iOp == EXPR_OP_DC) ){
				/* php's zend_compile_assign_coalesce: the target is READ (BP_VAR_IS, `??`'s
				 * quiet fetch), and only when that answers null is the value computed and
				 * the target fetched again for the WRITE -- an ordinary assignment, after
				 * the value. Nothing is created before the value runs: it sees the
				 * container as it was (`$a[0] ??= $a`, `$a[k] ??= count($a)`), and a value
				 * that throws leaves no key, and no array, behind. The target's names
				 * that run code are compiled once, ahead of both fetches, and read back
				 * by each (php memoizes them the same way). */
				ph7_expr_node *apName[PH7_STORE_KEY_MAX];
				ph7_expr_node *pNameBase = 0;
				int nName = GenStateCollectStoreNames(pNode->pRight,apName,&pNameBase);
				if( nName >= 0 && !GenStateStoreChainUnparked(pNode->pRight,apName,nName) ){
					static const SyString sEq = { "=", sizeof(char) };
					ph7_expr_node **apSavedKey = pGen->apStoreKey;
					int nSavedKey = pGen->nStoreKey;
					ph7_expr_node *pSavedBase = pGen->pStoreBase;
					int iSavedLift = pGen->iStoreKeyLift;
					ph7_expr_node sAssign;
					int nAt;
					if( nName > 0 ){
						rc = GenStateParkStoreNames(&(*pGen),apName,nName,iFlags);
						if( rc != SXRET_OK ){
							return rc;
						}
						/* the read may run user code too (offsetGet, __get) */
						PH7_VmEmitInstr(pGen->pVm,PH7_OP_SNAPSHOT,nName,0,0,0);
					}
					pGen->apStoreKey = apName;
					pGen->nStoreKey = nName;
					pGen->pStoreBase = pNameBase;
					pGen->iStoreKeyLift = 1;
					nNcNsBase = SySetUsed(&pGen->aNullsafeJmp);
					rc = GenStateEmitExprCode(&(*pGen),pNode->pRight,
						(iFlags & GEN_ACCESS_NAME_MASK)|EXPR_FLAG_QUIET_VAR|EXPR_FLAG_MEMBER_COALESCE|EXPR_FLAG_RDONLY_LOAD);
					GenStatePatchNullsafeJumps(pGen, nNcNsBase);
					pGen->iStoreKeyLift = 0;
					if( rc == SXRET_OK ){
						/* set: that value is the answer; null: drop it and assign */
						PH7_VmEmitInstr(pGen->pVm,PH7_OP_NULLC,0,0,0,&nJmp);
						sAssign = *pNode;
						sAssign.pOp = PH7_ExprExtractOperator((SyString *)&sEq,0);
						pGen->pPreParked = nName > 0 ? pNode->pRight : 0;
						rc = GenStateEmitExprCode(&(*pGen),&sAssign,iFlags);
						pGen->pPreParked = 0;
					}
					pGen->apStoreKey = apSavedKey;
					pGen->nStoreKey = nSavedKey;
					pGen->pStoreBase = pSavedBase;
					pGen->iStoreKeyLift = iSavedLift;
					if( rc != SXRET_OK ){
						return rc;
					}
					pInstrFix = PH7_VmGetInstr(pGen->pVm,nJmp);
					if( pInstrFix ){
						pInstrFix->iP2 = PH7_VmInstrLength(pGen->pVm);
					}
					/* both outcomes meet with the answer above the parked names */
					for( nAt = 0 ; nAt < nName ; ++nAt ){
						PH7_VmEmitInstr(pGen->pVm,PH7_OP_SWAP,0,0,0,0);
						PH7_VmEmitInstr(pGen->pVm,PH7_OP_POP,1,0,0,0);
					}
					return SXRET_OK;
				}
			}
			nNcNsBase = SySetUsed(&pGen->aNullsafeJmp);
			rc = GenStateEmitExprCode(&(*pGen),pNode->pRight,iFlags|EXPR_FLAG_LOAD_IDX_STORE|EXPR_FLAG_MEMBER_WRITE);
			if( rc != SXRET_OK ){
				return rc;
			}
			GenStatePatchNullsafeJumps(pGen, nNcNsBase);
			/* Optimisation: if the outermost LHS access is a subscript, demote
			 * its LOAD_IDX from write-context (iP2=1, eager COW separation +
			 * insert) to peek-mode (iP2=3, separate-only-on-null/missing). On
			 * the common "already set" path the upcoming NULLC_JMP will skip
			 * the store, so the parent array does not need to be copied at
			 * all. Inner levels of a nested LHS keep iP2=1 so the separation
			 * cascade for the actual write path stays correct. */
			pInstrFix = PH7_VmPeekInstr(pGen->pVm);
			if( pInstrFix && pInstrFix->iOp == PH7_OP_LOAD_IDX && pInstrFix->iP2 == 1 ){
				pInstrFix->iP2 = 3;
			}
		}
		/* Short-circuit: if LHS is non-null, jump past the RHS + store. */
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_NULLC_JMP,0,0,0,&nJmp);
		/* Compile the RHS value (pLeft for prec-18 right-assoc). */
		if( pNode->pLeft ){
			nNcNsBase = SySetUsed(&pGen->aNullsafeJmp);
			rc = GenStateEmitExprCode(&(*pGen),pNode->pLeft,iFlags);
			if( rc != SXRET_OK ){
				return rc;
			}
			GenStatePatchNullsafeJumps(pGen, nNcNsBase);
		}
		/* Store RHS into LHS's memobj slot; leave RHS as the result on stack. */
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_NULLC_STORE,0,0,0,0);
		/* Patch the short-circuit jump to land after the store. */
		if( nJmp > 0 ){
			pInstrFix = PH7_VmGetInstr(pGen->pVm,nJmp);
			if( pInstrFix ){
				pInstrFix->iP2 = PH7_VmInstrLength(pGen->pVm);
			}
		}
		return SXRET_OK;
	}
	if( pNode->pOp->iOp == EXPR_OP_QUESTY ){
		sxu32 nJz,nJmp;
		sxu32 nTernaryNsBase;
		/* Ternary operator require special handling. Its operands are READ, as
		 * php's are wherever the answer goes (`$a ? 1 : 2;` dropped at a
		 * statement's root warns for an undefined $a): no context but a write
		 * one may vivify them. */
		if( (iFlags & (EXPR_FLAG_LOAD_IDX_STORE|EXPR_FLAG_MEMBER_WRITE|EXPR_FLAG_MEMBER_REFSRC)) == 0 ){
			iFlags |= EXPR_FLAG_RDONLY_LOAD;
		}
		/* Phase#1: Compile the condition */
		nTernaryNsBase = SySetUsed(&pGen->aNullsafeJmp);
		rc = GenStateEmitExprCode(&(*pGen),pNode->pCond,iFlags);
		if( rc != SXRET_OK ){
			return rc;
		}
		/* Ternary is not a chain operator: any nullsafe jumps emitted while
		 * compiling the condition must short-circuit to the end of the
		 * condition expression, not leak past the ternary. */
		GenStatePatchNullsafeJumps(pGen, nTernaryNsBase);
		nJz = nJmp = 0; /* cc -O6 warning */
		if( pNode->pLeft ){
			/* Standard ternary: (expr) ? (then) : (else) */
			/* Phase#2: Emit the false jump (pops condition) */
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_JZ,0,0,0,&nJz);
			/* Phase#3: Compile the 'then' expression  */
			nTernaryNsBase = SySetUsed(&pGen->aNullsafeJmp);
			rc = GenStateEmitExprCode(&(*pGen),pNode->pLeft,iFlags);
			if( rc != SXRET_OK ){
				return rc;
			}
			GenStatePatchNullsafeJumps(pGen, nTernaryNsBase);
		}else{
			/* Elvis operator: (expr) ?: (else)
			 * Duplicate condition so original value is the 'then' result.
			 * JZ consumes the copy; original stays on stack if truthy. */
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_DUP,0,0,0,0);
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_JZ,0,0,0,&nJz);
		}
		/* Phase#4: Emit the unconditional jump */
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_JMP,0,0,0,&nJmp);
		/* Phase#5: Fix the false jump now the jump destination is resolved. */
		pInstr = PH7_VmGetInstr(pGen->pVm,nJz);
		if( pInstr ){
			pInstr->iP2 = PH7_VmInstrLength(pGen->pVm);
		}
		if( !pNode->pLeft ){
			/* Elvis operator: discard the falsy condition value before evaluating 'else' */
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_POP,1,0,0,0);
		}
		/* Phase#6: Compile the 'else' expression */
		if( pNode->pRight ){
			nTernaryNsBase = SySetUsed(&pGen->aNullsafeJmp);
			rc = GenStateEmitExprCode(&(*pGen),pNode->pRight,iFlags);
			if( rc != SXRET_OK ){
				return rc;
			}
			GenStatePatchNullsafeJumps(pGen, nTernaryNsBase);
		}
		if( nJmp > 0 ){
			/* Phase#7: Fix the unconditional jump */
			pInstr = PH7_VmGetInstr(pGen->pVm,nJmp);
			if( pInstr ){
				pInstr->iP2 = PH7_VmInstrLength(pGen->pVm);
			}
		}
		/* All done */
		return SXRET_OK;
	}
	if( pNode->pOp->iOp == EXPR_OP_PIPE ){
		/* PHP 8.5 pipe: `$lhs |> $rhs` invokes the RHS callable with the LHS
		 * value as its sole argument [i.e. `$rhs($lhs)`]. Evaluate the LHS (the
		 * argument) first, then the RHS callable, then emit a one-argument
		 * OP_CALL — the same stack shape the function-call path builds (the
		 * argument sits below the callee). The RHS is any callable expression:
		 * an FCC `f(...)` (an OP_LOAD_FCC Closure), a closure variable, an
		 * `[obj,method]` pair, or a callable string. */
		sxu32 nPipeNsBase;
		VmCallArgMap *pPipeMap;
		sxi32 iOperandFlags = iFlags & ~(EXPR_FLAG_LOAD_IDX_STORE|EXPR_FLAG_MEMBER_WRITE
			|EXPR_FLAG_MEMBER_REFSRC|EXPR_FLAG_RDONLY_LOAD);
		if( pNode->pLeft == 0 || pNode->pRight == 0 ){
			rc = PH7_GenCompileError(&(*pGen),E_ERROR,pNode->pStart->nLine,
				"'|>': Missing operand");
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( pNode->pRight->xCode == PH7_CompileArrowFunc
		 && (pNode->pRight->iFlags & EXPR_NODE_PARENS) == 0 ){
			/* `$x |> fn($y) => $y + 1` would read as `fn($y) => ($y + 1 |> ...)`
			 * for every later pipe, so php refuses it unparenthesized -- on the
			 * line the chain starts, its leftmost operand's. */
			ph7_expr_node *pFirst = pNode;
			while( pFirst->pLeft && (pFirst->iFlags & EXPR_NODE_PARENS) == 0 ){
				pFirst = pFirst->pLeft;
			}
			rc = PH7_GenCompileError(&(*pGen),E_ERROR,pFirst->pStart->nLine,
				"Arrow functions on the right hand side of |> must be parenthesized");
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		/* Argument: the LHS value. */
		nPipeNsBase = SySetUsed(&pGen->aNullsafeJmp);
		rc = GenStateEmitExprCode(&(*pGen),pNode->pLeft,iOperandFlags);
		if( rc != SXRET_OK ){
			return rc;
		}
		GenStatePatchNullsafeJumps(pGen, nPipeNsBase);
		/* Callable: the RHS. */
		nPipeNsBase = SySetUsed(&pGen->aNullsafeJmp);
		rc = GenStateEmitExprCode(&(*pGen),pNode->pRight,iOperandFlags);
		if( rc != SXRET_OK ){
			return rc;
		}
		GenStatePatchNullsafeJumps(pGen, nPipeNsBase);
		/* Invoke the callable with the single piped argument. php sends the LHS
		 * as a VALUE whatever it is written as (`$a`, `$o->p`, `f()`), so a
		 * by-reference parameter refuses it: the argument's shape is a hard
		 * non-lvalue (see VmCallArgMap.nNonLvalMask). */
		pPipeMap = (VmCallArgMap *)SyMemBackendAlloc(&pGen->pVm->sAllocator,sizeof(VmCallArgMap));
		if( pPipeMap == 0 ){
			PH7_GenCompileError(&(*pGen),E_ERROR,pNode->pStart->nLine,"Fatal, PH7 engine is running out of memory");
			return SXERR_ABORT;
		}
		SyZero(pPipeMap,sizeof(VmCallArgMap));
		pPipeMap->bArgShapes = 1;
		pPipeMap->nNonLvalMask = 1;
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_CALL,1,0,GenStateAttachStrictFlag(pGen,pPipeMap),0);
		if( pNode->pRight && PH7_VmPeekInstr(pGen->pVm) ){
			/* the call stands on its callable's (last) line, not wherever the
			 * chain ends */
			SyToken *pMin = 0, *pMax = 0;
			PH7_ExprSubtreeSpan(pNode->pRight,&pMin,&pMax);
			if( pNode->pRight->pOp && pNode->pRight->pOp->iOp == EXPR_OP_FUNC_CALL && pNode->pRight->pStart ){
				/* a first-class callable is a call node: the name's line */
				PH7_VmPeekInstr(pGen->pVm)->nLine = pNode->pRight->pStart->nLine;
			}else if( pMax ){
				/* (pMax is one past the last token; a group's own `)` is not the
				 * callable's) */
				SyToken *pLast = (pMin && pMax > pMin) ? &pMax[-1] : pMax;
				if( (pNode->pRight->iFlags & EXPR_NODE_PARENS) && pLast > pMin
				 && (pLast->nType & PH7_TK_RPAREN) ){
					pLast--;
				}
				PH7_VmPeekInstr(pGen->pVm)->nLine = pLast->nLine;
			}
		}
		return SXRET_OK;
	}
	/*
	 * php compiles the multi-operand `isset($a, $b, ...)` as a short-circuit CHAIN --
	 * `isset($a) && isset($b) && ...` -- so nothing after the first operand that is not
	 * set is ever evaluated. isset() is a host function here, and a call evaluates every
	 * argument before dispatching, so the later operands ran for real: the ordinary
	 * `isset($info['k'], $data[$info['k']])` answered false through an `Undefined array
	 * key` warning and a null-offset deprecation php never raises, and
	 * `isset($a['no'], $b[side()])` CALLED side(). Doctrine's hydrator guards its
	 * discriminator lookup in exactly that shape, so every hydrated row of every query
	 * carried two diagnostics php does not.
	 *
	 * Emit the chain the compiler owes: one SINGLE-operand isset() per argument, joined
	 * by a keep-the-value JZ to the end (the false it left IS the answer) and a POP on
	 * the fall-through. Each link is the ordinary call path below, re-entered with the
	 * argument set narrowed to one node, so every operand keeps the exact isset context
	 * it already had -- LOAD_IDX iP2=4, the quiet intermediates of an access chain,
	 * ArrayAccess::offsetExists -- and only the ORDER changes. A spread or named operand
	 * opts out: php refuses both in this position, and neither maps to one link.
	 */
	if( iVmOp == PH7_OP_CALL && SySetUsed(&pNode->aNodeArgs) > 1
	 && GenStateCalleeIsIsset(pNode->pLeft) ){
		ph7_expr_node **apIsset = (ph7_expr_node **)SySetBasePtr(&pNode->aNodeArgs);
		sxu32 nIsset = SySetUsed(&pNode->aNodeArgs);
		SySet sSaved = pNode->aNodeArgs;
		SySet sJz;
		sxu32 n;
		int bPlain = 1;
		for( n = 0 ; n < nIsset ; ++n ){
			if( apIsset[n] == 0
			 || (apIsset[n]->iFlags & (EXPR_NODE_SPREAD|EXPR_NODE_NAMED_ARG)) ){
				bPlain = 0;
				break;
			}
		}
		if( bPlain ){
			SySetInit(&sJz,&pGen->pVm->sAllocator,sizeof(sxu32));
			rc = SXRET_OK;
			for( n = 0 ; n < nIsset ; ++n ){
				pNode->aNodeArgs.pBase = (void *)&apIsset[n];
				pNode->aNodeArgs.nUsed = 1;
				pNode->aNodeArgs.nSize = 1;
				pNode->aNodeArgs.nCursor = 0;
				rc = GenStateEmitExprCode(&(*pGen),pNode,iFlags);
				pNode->aNodeArgs = sSaved;
				if( rc != SXRET_OK ){
					break;
				}
				if( n + 1 < nIsset ){
					sxu32 nJz = 0;
					PH7_VmEmitInstr(pGen->pVm,PH7_OP_JZ,
						1 /* keep the false on the stack: it is the answer */,0,0,&nJz);
					SySetPut(&sJz,(const void *)&nJz);
					/* Truthy link: drop it and ask the next operand. */
					PH7_VmEmitInstr(pGen->pVm,PH7_OP_POP,1,0,0,0);
				}
			}
			if( rc == SXRET_OK ){
				sxu32 *aJz = (sxu32 *)SySetBasePtr(&sJz);
				sxu32 nEnd = PH7_VmInstrLength(pGen->pVm);
				for( n = 0 ; n < SySetUsed(&sJz) ; ++n ){
					VmInstr *pFix = PH7_VmGetInstr(pGen->pVm,aJz[n]);
					if( pFix ){
						pFix->iP2 = nEnd;
					}
				}
			}
			SySetRelease(&sJz);
			return rc;
		}
	}
	/* php evaluates an assignment TARGET's dynamic subscript and property names before the
	 * assigned value, and performs the fetches they belong to after it -- `$a[k()] = v()`
	 * runs k() first, and the array it is about to write is untouched while v() runs, so a
	 * recursive memoization (`$cache[$k] = compute()` whose compute() asks whether $k is
	 * already there) sees the truth. PHL emitted the value first and the whole target after
	 * it, which reversed every side effect in the target and answered `v k`.
	 *
	 * Both halves are wanted, and in a stack machine they need three pieces: the names are
	 * compiled HERE, ahead of the value; the value lands on top of them; and the access
	 * chain is emitted last, reading each name back from where it was parked (OP_PICK) so
	 * nothing it creates is visible to the value. The names are snapshotted for the same
	 * reason a call's earlier arguments are -- the value runs between the push and the
	 * consumer, and a pushed value only borrows the bytes it was loaded from. */
	if( pNode->pOp->iPrec == 18 && pNode->pOp->iOp != EXPR_OP_REF
	 && pNode->pLeft && pNode->pRight
	 && pNode->pRight->xCode != PH7_CompileList
	 && pNode->pRight->xCode != PH7_CompileShortList ){
		if( pGen->pPreParked != 0 && pGen->pPreParked == pNode->pRight ){
			/* the store half of a `??=`: its names were parked ahead of its read */
			nParked = pGen->nStoreKey;
			for( nPreParked = 0 ; nPreParked < nParked ; ++nPreParked ){
				apParked[nPreParked] = pGen->apStoreKey[nPreParked];
			}
			pParkedBase = pGen->pStoreBase;
			pGen->pPreParked = 0;
		}else{
			nParked = GenStateCollectStoreNames(pNode->pRight,apParked,&pParkedBase);
			if( nParked > 0 ){
				rc = GenStateParkStoreNames(&(*pGen),apParked,nParked,iFlags);
				if( rc != SXRET_OK ){
					return rc;
				}
				if( GenStateArgRunsCode(pNode->pLeft) ){
					PH7_VmEmitInstr(pGen->pVm,PH7_OP_SNAPSHOT,nParked,0,0,0);
				}
			}else{
				nParked = 0; /* nothing to park, or a chain longer than the parking area */
			}
		}
	}
	bIsChainOp = GEN_IS_CHAIN_OP(pNode->pOp->iOp);
	if( pNode->pOp->iOp == EXPR_OP_FUNC_CALL && pNode->pLeft && pNode->pLeft->pOp
	 && pNode->pLeft->pOp->iOp == EXPR_OP_DC && (pNode->pLeft->iFlags & EXPR_NODE_PARENS) == 0 ){
		/* a static call's `::`: see bDcIsCallee. A PARENTHESISED one is a value
		 * the call invokes (`(A::class)(...)`, `new (A::class)(...)`), not a method */
		pGen->pCalleeDc = pNode->pLeft;
	}
	if( pNode->pOp->iOp == EXPR_OP_FUNC_CALL && pNode->pLeft && pNode->pLeft->pOp
	 && (pNode->pLeft->pOp->iOp == EXPR_OP_ARROW || pNode->pLeft->pOp->iOp == EXPR_OP_NULLSAFE_ARROW
	  || pNode->pLeft->pOp->iOp == EXPR_OP_DC) ){
		pGen->pCalleeMember = pNode->pLeft;
	}
	nLhsFirst = PH7_VmInstrLength(pGen->pVm);
	if( pNode->pOp->iOp == EXPR_OP_DC && pNode->pLeft && pNode->pLeft->pOp == 0
	 && pNode->pLeft->xCode == PH7_CompileLiteral && (pNode->pLeft->iFlags & EXPR_NODE_PARENS) == 0 ){
		/* `null::E`, `true::f()`: before `::` the word is a class NAME to php,
		 * never the value -- a plain identifier, as a member name is */
		SyToken *pWord = pNode->pLeft->pStart;
		if( (pWord->sData.nByte == 4 && (SyStrnicmp(pWord->sData.zString,"null",4) == 0
		                              || SyStrnicmp(pWord->sData.zString,"true",4) == 0))
		 || (pWord->sData.nByte == 5 && SyStrnicmp(pWord->sData.zString,"false",5) == 0) ){
			pWord->nType |= PH7_TK_MEMBER_NAME;
		}
	}
	/* Generate code for the left tree */
	if( pNode->pLeft ){
		sxu32 nLhsNsBase = SySetUsed(&pGen->aNullsafeJmp);
		GenCallArgs sArgs;
		int bArgsEmitted = 0;
		sxu32 nNewClassInstr = 0; /* index+1 of a `new` operand's class-name push */
		SyZero(&sArgs,sizeof(sArgs));
		{
			/* The unset() target is the OUTERMOST access. When the intermediate container — the left
			 * operand of `->`/`::`/`[]` — is itself a MEMBER access (`unset($o->a->b)` /
			 * `unset($o->arr[$k])`), strip the UNSET context from it: OP_MEMBER's iP2=2 unset mode is
			 * DESTRUCTIVE (it removes the property), but the inner $o->a / $o->arr is only a read.
			 * A SUBSCRIPT intermediate is left alone — its LOAD_IDX iP2=5 must keep firing to
			 * COW-separate the parent array (e.g. `$c['k'][1]` on a copy must not mutate the
			 * original). isset/empty are never stripped: PHP stays silent on a missing intermediate
			 * in `isset($o->a->b)`, which the suppression modes mirror. */
			sxi32 iLeftFlags = iFlags;
			/* D1 commit 2: a deferred element/property call arg records its lvalue chain, but
			 * that chain must be CONTIGUOUS. Only propagate DEFER_ARG to the base when the base
			 * is itself a continuable lvalue — a plain variable (an undefined base auto-defers),
			 * another subscript, or a `->` member. If the base is anything else (most importantly
			 * a method CALL, e.g. `$o->items()->prop` or `$r->attributes->item(0)->nodeName`),
			 * strip DEFER so that intermediate read is a NORMAL read, not a record-mode carrier. */
			if( iLeftFlags & EXPR_FLAG_DEFER_ARG ){
				int bContinuable = pNode->pLeft
					&& ( (pNode->pLeft->pOp == 0 && pNode->pLeft->xCode == PH7_CompileVariable)
					  || (pNode->pLeft->pOp != 0 && (pNode->pLeft->pOp->iOp == EXPR_OP_SUBSCRIPT
					                              || pNode->pLeft->pOp->iOp == EXPR_OP_ARROW)) );
				if( !bContinuable ){
					iLeftFlags &= ~EXPR_FLAG_DEFER_ARG;
				}
			}
			/*
			 * An isset()/empty() CHAIN reads its intermediate links for their
			 * VALUE, not for a truth. php walks `isset($o->a->b)` by fetching
			 * `$o->a` in BP_VAR_IS mode -- silent, but a real read that runs
			 * __isset AND THEN __get (or offsetExists and then offsetGet) --
			 * and only the LAST link answers the isset question. PHL gave every
			 * link the terminal context, so the intermediate pushed a bool and
			 * the final `->b` was a property of `true`: `isset($model->rel->id)`
			 * was FALSE for every class with accessors, and so was
			 * `isset($container['k']['j'])` over ArrayAccess -- a silently wrong
			 * guard, not a diagnostic.
			 *
			 * The intermediate context is `??`'s (PH7_MEMBER_COALESCE for a
			 * member, LOAD_IDX iP2=8 for a subscript, patched over the emitted
			 * range below), which is exactly "silent, and the value": EMPTY's
			 * would read a shade differently, since a class declaring __get with
			 * no __isset is read through __get for an intermediate link and is
			 * NOT for a terminal isset()/empty().
			 */
			if( (iLeftFlags & (EXPR_FLAG_LOAD_IDX_ISSET|EXPR_FLAG_LOAD_IDX_EMPTY))
				&& pNode->pOp && pNode->pLeft && pNode->pLeft->pOp
				&& GEN_IS_ACCESS_OP(pNode->pOp->iOp)
				&& GEN_IS_ACCESS_OP(pNode->pLeft->pOp->iOp) ){
				iLeftFlags &= ~(EXPR_FLAG_LOAD_IDX_ISSET|EXPR_FLAG_LOAD_IDX_EMPTY);
				iLeftFlags |= EXPR_FLAG_MEMBER_COALESCE|EXPR_FLAG_QUIET_VAR;
			}
			if( (iLeftFlags & (EXPR_FLAG_LOAD_IDX_ISSET|EXPR_FLAG_LOAD_IDX_EMPTY))
				&& pNode->pOp && GEN_IS_ACCESS_OP(pNode->pOp->iOp)
				&& pNode->pLeft && pNode->pLeft->pOp == 0
				&& GenStateNodeIsThis(pNode->pLeft) ){
				/* `isset($this->a)`, `empty($this[0])`: only a BARE `isset($this)` is
				 * php's silent question. As a base `$this` is FETCH_THIS, which throws
				 * "Using $this when not in object context" -- `??`'s quiet read, the
				 * one that still refuses a missing receiver. */
				iLeftFlags &= ~(EXPR_FLAG_LOAD_IDX_ISSET|EXPR_FLAG_LOAD_IDX_EMPTY);
				iLeftFlags |= EXPR_FLAG_QUIET_VAR;
			}
			if( (iLeftFlags & EXPR_FLAG_LOAD_IDX_UNSET) && pNode->pOp && pNode->pOp->iOp == EXPR_OP_ARROW
			 && pNode->pLeft && pNode->pLeft->pOp == 0 && pNode->pLeft->xCode == PH7_CompileVariable
			 && !GenStateNodeIsThis(pNode->pLeft) ){
				/* `unset($a->p)`, `unset($$n->p)`: php's UNSET_OBJ fetches its object
				 * as an UNSET operand, so an undefined variable there is skipped in
				 * silence (a deeper `unset($a->b->c)` still reads `$a`, and warns;
				 * so does the name of a variable-variable) */
				iLeftFlags |= EXPR_FLAG_QUIET_VAR;
			}
			if( pNode->pLeft && pNode->pLeft->pOp
				&& (pNode->pLeft->pOp->iOp == EXPR_OP_ARROW
					|| pNode->pLeft->pOp->iOp == EXPR_OP_NULLSAFE_ARROW
					|| pNode->pLeft->pOp->iOp == EXPR_OP_DC) ){
				if( (iLeftFlags & EXPR_FLAG_LOAD_IDX_UNSET)
				 && pNode->pLeft->pOp->iOp == EXPR_OP_ARROW ){
					/* The property an unset() reaches through is php's UNSET fetch: a
					 * missing one is created null, silently, and a non-object there
					 * answers null without a word (VmInstr::bRefSrc 5). Deeper `->`
					 * containers inherit it through the write-container rule below. */
					iLeftFlags |= EXPR_FLAG_MEMBER_REFSRC|EXPR_FLAG_MEMBER_CONTAINER
						|EXPR_FLAG_LOAD_IDX_UNSET_BASE;
				}
				iLeftFlags &= ~EXPR_FLAG_LOAD_IDX_UNSET;
			}else if( iLeftFlags & EXPR_FLAG_LOAD_IDX_UNSET ){
				/* A SUBSCRIPT intermediate of an unset chain (`unset($a['k']['n'])`) keeps
				 * the unset context — it must COW-separate the parent and must NOT vivify a
				 * missing key — but it is a READ of the container, not an unset of it. The
				 * UNSET_BASE context says exactly that: `$a['k']` is loaded, where the
				 * plain unset context would have removed the ELEMENT (and, for an
				 * ArrayAccess base, called offsetUnset() on the intermediate key). */
				iLeftFlags &= ~EXPR_FLAG_LOAD_IDX_UNSET;
				iLeftFlags |= EXPR_FLAG_LOAD_IDX_UNSET_BASE;
			}
			/* Only the OUTERMOST access of a reference SOURCE is the reference fetch;
			 * every container under it is php's ordinary write base (`$r =& $o->arr['k']`
			 * creates `arr` the way `$o->arr['k'] = v` does). So the flag never travels
			 * down as itself -- it decays to the write-lvalue flag, which the strip just
			 * below then applies its own `->`-intermediate rule to. */
			if( iLeftFlags & EXPR_FLAG_MEMBER_REFSRC ){
				iLeftFlags &= ~(EXPR_FLAG_MEMBER_REFSRC|EXPR_FLAG_MEMBER_CONTAINER);
				iLeftFlags |= EXPR_FLAG_MEMBER_WRITE;
			}
			/* Write-lvalue propagation: EXPR_FLAG_MEMBER_WRITE marks the write target of an
			 * assignment and flows through a SUBSCRIPT to its base member ($o->arr[$k]=v →
			 * create arr) -- and through a `->` to its CONTAINER as well: php fetches the
			 * object a property is written on for writing too, so `$o->a->b = v` with no
			 * `a` CREATES `a` as null (silently; after `Undefined property` for `++` or
			 * `.=`) and then refuses `Attempt to assign property "b" on null`. Objects are
			 * never vivified -- the created property is null -- and an object held is
			 * only a handle, so the container fetch is the reference SOURCE's: a read
			 * (readonly, hooked and handler-backed properties answer as they do for one)
			 * that creates a missing name. A `::` container is a class and a `?->` one is
			 * php's compile error in a write, so those are plain reads.
			 * (The flag is ADDED to the lvalue at the precedence-18 site below / the `??=`
			 * site, since `=` is right-associative and its lvalue is pNode->pRight.) */
			if( pNode->pOp
				&& (pNode->pOp->iOp == EXPR_OP_NULLSAFE_ARROW
					|| pNode->pOp->iOp == EXPR_OP_DC) ){
				iLeftFlags &= ~EXPR_FLAG_MEMBER_WRITE;
			}else if( pNode->pOp && pNode->pOp->iOp == EXPR_OP_ARROW
				&& (iLeftFlags & EXPR_FLAG_MEMBER_WRITE) ){
				iLeftFlags &= ~EXPR_FLAG_MEMBER_WRITE;
				iLeftFlags |= EXPR_FLAG_MEMBER_REFSRC|EXPR_FLAG_MEMBER_CONTAINER;
			}else if( pNode->pOp && pNode->pOp->iOp == EXPR_OP_SUBSCRIPT
				&& (iLeftFlags & (EXPR_FLAG_MEMBER_WRITE|EXPR_FLAG_LOAD_IDX_UNSET_BASE))
				   == (EXPR_FLAG_MEMBER_WRITE|EXPR_FLAG_LOAD_IDX_UNSET_BASE)
				&& pNode->pLeft && pNode->pLeft->pOp && pNode->pLeft->pOp->iOp == EXPR_OP_ARROW ){
				/* `unset($a->b['x'])`: the property an unset()'s subscript reaches
				 * through stays the unset container it was made above (bRefSrc 5),
				 * not a write base -- php's UNSET fetch answers null for a
				 * non-object there, where a write throws */
				iLeftFlags &= ~EXPR_FLAG_MEMBER_WRITE;
				iLeftFlags |= EXPR_FLAG_MEMBER_REFSRC|EXPR_FLAG_MEMBER_CONTAINER;
			}
			/* `++`/`--` mutate their operand in place — the operand is a write
			 * lvalue exactly like a compound assign's (`$o->m[0]++` must tag the
			 * member base PH7_MEMBER_WRITE the way `$o->m[0] += 1` does: hooked
			 * properties throw php's Indirect-modification Error, missing ones
			 * auto-vivify). The prec-18 site below handles the assign family;
			 * `++`/`--` are unary, their operand is pLeft. */
			if( pNode->pOp
				&& (pNode->pOp->iVmOp == PH7_OP_INCR || pNode->pOp->iVmOp == PH7_OP_DECR) ){
				/* `(new A)->p++` writes through a temporary exactly as `= 1` does --
				 * but a `$this++` is a read-modify-write php leaves to run time. */
				rc = GenStateWriteTargetCheck(&(*pGen),pNode->pLeft,PH7_WTC_RMW);
				if( rc != SXRET_OK ){
					return rc;
				}
				iLeftFlags |= EXPR_FLAG_LOAD_IDX_STORE | EXPR_FLAG_MEMBER_WRITE
					| EXPR_FLAG_RMW_LOAD /* php warns before seeding `$undef++` */;
			}
			/* The SOURCE of a `=&` (pLeft, the operands having been swapped in
			 * parse.c) is compiled in WRITE context by php too —
			 * `zend_compile_var(source, BP_VAR_W, 1)` — which is what makes
			 * `$r =& $undef` and `$r =& $a[5]` CREATE the thing they bind to,
			 * silently. PHL READ it, so both warned about what was missing and then
			 * refused the bind outright, leaving $r undefined as well. No
			 * RMW_LOAD: a bind does not read the source's value, and no
			 * MEMBER_WRITE: a handler-backed native property has no pointer for
			 * php to hand out either, so `$r =& $iv->s` must keep taking the
			 * read COPY it takes in php. */
			if( pNode->pOp && pNode->pOp->iOp == EXPR_OP_REF ){
				iLeftFlags |= EXPR_FLAG_LOAD_IDX_STORE | EXPR_FLAG_MEMBER_REFSRC;
			}
			/* A destructuring target list that binds BY REFERENCE reads its SOURCE
			 * in write context for the same reason: the bind must reach the thing
			 * the source NAMES. That is what keeps `[&$t] = $undef;` from warning
			 * about what it is on the point of creating. */
			if( iVmOp == PH7_OP_STORE && pNode->pRight && pNode->pRight->pStart
			 && (pNode->pRight->xCode == PH7_CompileList
			  || pNode->pRight->xCode == PH7_CompileShortList)
			 && PH7_GenStateListSpanHasRef(pNode->pRight->pStart,pNode->pRight->pEnd) ){
				iLeftFlags |= EXPR_FLAG_LOAD_IDX_STORE | EXPR_FLAG_MEMBER_REFSRC;
			}
			/* `??` reads its LEFT operand in isset-context: an undefined or
			 * UNINITIALIZED typed PROPERTY must yield the default rather than a
			 * warning/Error (php). Tag a member-access LHS so its OP_MEMBER takes
			 * the silent-lookup path (iP2 = ISSET), which still loads a present
			 * value. A SUBSCRIPT LHS is left untagged: LOAD_IDX's ISSET mode means
			 * offsetExists (a bool), but `$o[$k] ?? d` needs the offsetGet value —
			 * that path is already handled correctly by OP_NULLC. */
			if( pNode->pOp && pNode->pOp->iOp == EXPR_OP_NULLC && pNode->pLeft ){
				/* php reads the ENTIRE left operand of `??` in isset-context: no
				 * "Undefined variable" for `$x ?? d` OR for the base of
				 * `$x['k'] ?? d`. QUIET_VAR silences the variable read wherever it
				 * sits in the chain. */
				iLeftFlags |= EXPR_FLAG_QUIET_VAR;
				if( pNode->pLeft->pOp
					&& (pNode->pLeft->pOp->iOp == EXPR_OP_ARROW
						|| pNode->pLeft->pOp->iOp == EXPR_OP_NULLSAFE_ARROW
						|| pNode->pLeft->pOp->iOp == EXPR_OP_DC) ){
					/* A member-access LHS additionally takes OP_MEMBER's SILENT
					 * lookup so an uninitialized typed property yields the default
					 * instead of an Error. It used to borrow isset()'s context for
					 * that, which is the same mistake the comment below records for
					 * subscripts: silence is shared, but isset() context makes every
					 * ACCESSOR answer a truth, and `$o->p ?? d` needs the accessor's
					 * VALUE — so `??` has its own member context. A SUBSCRIPT LHS
					 * still takes neither: LOAD_IDX's ISSET mode means offsetExists
					 * (a bool), while `$o[$k] ?? d` needs the offsetGet value —
					 * OP_NULLC already handles that path. */
					iLeftFlags |= EXPR_FLAG_MEMBER_COALESCE;
				}else if( pNode->pLeft->pOp && pNode->pLeft->pOp->iOp == EXPR_OP_SUBSCRIPT ){
					/* ...and so does every `->` in a SUBSCRIPT's base chain: php fetches
					 * `$o->col->options['values'] ?? d` link by link in isset-mode, so a
					 * null `col` is no "Attempt to read property" and a missing one no
					 * "Undefined property". The subscript itself keeps its own handling
					 * (offsetGet, not offsetExists -- see above); the flag only travels
					 * down the base, never into an index expression, which php reads out
					 * loud. */
					iLeftFlags |= EXPR_FLAG_MEMBER_COALESCE;
				}
			}
			if( iVmOp == PH7_OP_ERR_CTRL ){
				/* '@' must suppress the diagnostics raised WHILE its operand runs, so
				 * open the window here; the trailing emit below closes it (iP1 = 0). */
				PH7_VmEmitInstr(pGen->pVm,PH7_OP_ERR_CTRL,1,0,0,0);
			}
			if( iVmOp == PH7_OP_NEW ){
				/* php's `new (expr)`: a parenthesised class operand is a VALUE, the class
				 * name it evaluates to -- `new (f())` calls f, `new (K)` reads the constant
				 * -- and never a constructor call or a class-name reference. It compiles as
				 * any expression does and takes no constructor arguments. */
				bNewValueOperand = pNode->pLeft && (pNode->pLeft->iFlags & EXPR_NODE_PARENS);
				/* Mark the direct operand so a call node under it (`new C($a)`) keeps the
				 * emission order OP_NEW is assembled from — see the bNewCallee branch above. */
				if( !bNewValueOperand ){
					iLeftFlags |= EXPR_FLAG_NEW_CALLEE;
				}
			}
			if( pNode->pOp && pNode->pOp->iOp == EXPR_OP_DC ){
				/* The CLASS operand of `::` is always php's plain read (BP_VAR_R),
				 * whatever context the access sits in: `isset($a::$b)`, `$a::$b ?? d`
				 * and `$a::$b = v` all warn "Undefined variable $a" before the Error,
				 * and `isset($o->c::$p)` reads `$o->c` out loud. */
				iLeftFlags &= GEN_ACCESS_NAME_MASK;
			}
			if( pNode->pOp && pNode->pOp->iOp == EXPR_OP_COMMA
			 && GenStateNodeIsSimpleVar(pNode->pLeft) && !GenStateNodeIsThis(pNode->pLeft) ){
				/* A comma's left operand is dropped like a statement's answer: a plain
				 * variable there is never fetched (`for (; $a, $b; )` reads only $b). */
				iLeftFlags |= EXPR_FLAG_QUIET_VAR;
			}
			rc = GenStateEmitExprCode(&(*pGen),pNode->pLeft,iLeftFlags|EXPR_FLAG_RDONLY_LOAD);
			/* Every subscript of the quiet left chain takes iP2=8 from the coalesce
			 * flag at its own emission (see the LOAD_IDX arm). It used to be patched
			 * over the whole emitted RANGE, which also silenced a subscript inside
			 * an index expression -- `$a[$b['x']] ?? d` said nothing about `x`. */
		}
		if( rc != SXRET_OK ){
			return rc;
		}
		if( !bIsChainOp
		 || ( pNode->pOp->iOp == EXPR_OP_DC && !bDcIsCallee && pNode->pRight && pNode->pRight->pOp == 0
		   && pNode->pRight->xCode != PH7_CompileVariable ) ){
			/* Non-chain parent: any nullsafe jumps produced by the LHS sub-tree
			 * target the end of that LHS chain, which is right here. A class
			 * constant or `::class` is one too: php's short-circuit stops at its
			 * class operand, so `$a?->b::C` with $a null is `null::C`. */
			GenStatePatchNullsafeJumps(pGen, nLhsNsBase);
		}
		if( iVmOp == PH7_OP_CALL ){
			pInstr = PH7_VmPeekInstr(pGen->pVm);
			if( pInstr ){
				/* A PARENTHESISED literal callee is a value, not a function name:
				 * `(K)('x')` calls what the constant K holds, and `('strlen')('x')`
				 * the string as written -- php's `(expr)(args)`. Its LOADC keeps the
				 * constant expansion and is never namespace-qualified. */
				if( pInstr->iOp == PH7_OP_LOADC && pNode->pLeft && pNode->pLeft->pOp == 0
				 && (pNode->pLeft->iFlags & EXPR_NODE_PARENS) ){
					/* nothing to rewrite */
				}else if ( pInstr->iOp == PH7_OP_LOADC ){
					sxu32 nOrig = (sxu32)pInstr->iP2;
					sxu32 nQual;
					int bAbsolute = (pInstr->iP1 & PH7_LOADC_ABSOLUTE) != 0;
					/* Prevent constant expansion but preserve the absolute flag
					 * so the later NEW handler (if any) can see it. */
					pInstr->iP1 &= ~PH7_LOADC_EXPAND;
					/* Namespace-qualify the function name for CALL, unless the
					 * literal is absolute (`\Foo(...)`). Only check function
					 * imports — class imports must NOT affect function
					 * resolution. For `new Foo()`, the CALL handler fires
					 * before NEW; we store the original literal index in the
					 * CALL instruction's iP2 so the NEW handler can recover
					 * the unqualified name and re-qualify with class imports. */
					if( bAbsolute ){
						pInstr->iP2 = (sxi32)nOrig;
					}else{
						int fromImport = 0;
						nQual = GenStateNsQualifyName(pGen,nOrig,&pGen->hUseFuncImports,&fromImport);
						pInstr->iP2 = (sxi32)nQual;
						if( nQual != nOrig ){
							/* Record the original literal index in the arg map
							 * (NOT in the CALL's iP2 — that is the hasSpread
							 * flag) so the NEW handler can recover the
							 * unqualified name and re-qualify with CLASS
							 * imports. */
							if( p3 == 0 ){
								VmCallArgMap *pMap = (VmCallArgMap *)SyMemBackendAlloc(
									&pGen->pVm->sAllocator, sizeof(VmCallArgMap));
								if( pMap ){
									SyZero(pMap, sizeof(VmCallArgMap));
									p3 = (void *)pMap;
								}
							}
							if( p3 ){
								((VmCallArgMap *)p3)->nOrigNameLit = nOrig + 1;
								if( !fromImport ){
									/* Mark as namespace-qualified */
									((VmCallArgMap *)p3)->bIsNamespaced = 1;
								}
							}
						}
					}
				}else if( (pInstr->iOp == PH7_OP_MEMBER /* $a->b(1,2,3) */
						&& !bNewCallee
						&& !(pNode->pLeft && (pNode->pLeft->iFlags & EXPR_NODE_PARENS)))
					|| pInstr->iOp == PH7_OP_NEW ){
					/* Method call,flag that. But NOT when the callee was an explicitly
					 * PARENTHESISED member access: `($o->p)(...)` / `($o::$p)(...)` invokes
					 * the VALUE of the property (php's variable-invocation), so the OP_MEMBER
					 * must stay a plain property READ (leaving the callable on the stack for
					 * OP_CALL to invoke) rather than being rewritten into a method-name
					 * resolution — the parens are exactly what distinguishes `($o->p)()` from
					 * the method call `$o->p()`. */
					pInstr->iP2 = 1;
					/* …and a `new`'s operand is the third shape that is NOT a method
					 * call: after `new`, php's class expression is a `new_variable`,
					 * which has no call in it, so the parentheses that follow are
					 * always the CONSTRUCTOR's. `new $config->defType()` -- how
					 * nette/di spells every service it builds -- read the property as
					 * a METHOD and died on `Call to undefined method
					 * stdClass::defType()`. Same exception, same reason, as the
					 * parenthesised member above: the OP_MEMBER stays a property READ
					 * and leaves the class NAME for OP_NEW. */
					/* This OP_MEMBER is where php SCREENS a method call -- an undefined
					 * or inaccessible method, a class that is not there -- and php
					 * reports that refusal at the line the CALL BEGINS on. The emitter
					 * stamped it with the token the generator was standing on, which
					 * for a call spanning several lines is its closing ')'. Same rule,
					 * same source, as the OP_CALL/OP_NEW stamp further down. */
					if( pInstr->iOp == PH7_OP_MEMBER && pNode->pStart ){
						pInstr->nLine = GenStateCallSiteLine(pNode,PH7_OP_CALL);
					}
					/* A static call with a DYNAMIC method name (`C::$m(...)`): the
					 * static-`::` codegen folded the variable NAME into OP_MEMBER->p3
					 * as if it were a static-PROPERTY read (`C::$m`), but in a CALL the
					 * method name is the variable's VALUE. Rebuild the sequence
					 * [class, OP_LOAD $m -> value, OP_MEMBER(static, method)] so the
					 * dynamic name is read off the stack, matching the instance
					 * (`$o->$m()`) path. iP1==1 marks a static member. */
					if( pInstr->iOp == PH7_OP_MEMBER && pInstr->iP1 == 1 && pInstr->p3 == 0 ){
						/* A LITERAL `X::__construct()`, any case: php's compiler drops the
						 * name and the call asks for the class's constructor itself, which
						 * refuses differently from a method lookup. The name's LOADC is the
						 * instruction just below; a dynamic `X::$m()` never reaches here
						 * with one (see VmInstr::bRefSrc). */
						VmInstr *pNameLit = PH7_VmPeekNextInstr(pGen->pVm);
						if( pNameLit && pNameLit->iOp == PH7_OP_LOADC ){
							ph7_value *pLit = (ph7_value *)SySetAt(&pGen->pVm->aLitObj,(sxu32)pNameLit->iP2);
							if( pLit && (pLit->iFlags & MEMOBJ_STRING)
							 && SyBlobLength(&pLit->sBlob) == sizeof("__construct")-1
							 && SyStrnicmp((const char *)SyBlobData(&pLit->sBlob),"__construct",
								sizeof("__construct")-1) == 0 ){
								pInstr->bRefSrc = 1;
							}
						}
						/* The hidden hook method a `parent::$x::get()` was rewritten into:
						 * the only spelling that may reach it by name. */
						if( pNode->pLeft && pNode->pLeft->pRight && pNode->pLeft->pRight->pStart
						 && (pNode->pLeft->pRight->pStart->nType & PH7_TK_HOOK_CALL) ){
							SyToken *pHookTok = pNode->pLeft->pRight->pStart;
							SyString sHProp,sHKind;
							const sxu32 nPfx = sizeof("__phl_hook_")-1;
							pInstr->bRefSrc = 2;
							if( pHookTok->sData.nByte > nPfx + 4 ){
								SyStringInitFromBuf(&sHKind,&pHookTok->sData.zString[nPfx],3);
								SyStringInitFromBuf(&sHProp,&pHookTok->sData.zString[nPfx+4],
									pHookTok->sData.nByte - (nPfx + 4));
								rc = PH7_GenParentHookMisplaced(&(*pGen),pHookTok,&sHProp,&sHKind);
								if( rc != 0 ){
									return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
								}
							}
						}
					}
					if( pInstr->iOp == PH7_OP_MEMBER && pInstr->iP1 == 1 && pInstr->p3 ){
						void *pDynName = pInstr->p3;
						sxu8 bKwClass = pInstr->bDiscard;
						(void)PH7_VmPopInstr(pGen->pVm);
						/* (read, never made: OP_MEMBER warns for an undefined one) */
						PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOAD,1,1,pDynName,0);
						PH7_VmEmitInstr(pGen->pVm,PH7_OP_MEMBER,1,PH7_MEMBER_METHOD,0,0);
						PH7_VmPeekInstr(pGen->pVm)->bDiscard = bKwClass;
					}
				}
			}
			/* The callee is resolved; NOW emit the arguments. php's order — the callee
			 * first, at its INIT_FCALL / INIT_METHOD_CALL, and the arguments only after
			 * it — is what makes `(new C)->priv(boom())` report php's `Call to private
			 * method` instead of whatever the argument threw, and what keeps `$o?->m(f())`
			 * from running `f()` on a null receiver. It also puts the callee in reach of
			 * the argument ops one opcode EARLIER than OP_CALL.
			 *
			 * The stack that leaves here is therefore [callee][args…] — the mirror of the
			 * layout OP_CALL's whole dispatch is written against (the method-name pair
			 * below the arguments, the spread runs counted down from the top, the
			 * deferred-argument re-walk). OP_ROT_CALLEE turns the region back over just
			 * before the call, so nothing downstream of it changes. */
			if( !bArgsEmitted ){
				int bTwoSlot;
				sArgs.p3 = p3; /* the namespace map built just above, if any */
				/* A METHOD callee leaves TWO slots — [receiver][method name] — which
				 * OP_CALL reads as one callee (the receiver answers $this and the
				 * late-static-binding class); anything else leaves one. The instruction
				 * just emitted is what decides it. */
				pInstr = PH7_VmPeekInstr(pGen->pVm);
				bTwoSlot = pInstr && pInstr->iOp == PH7_OP_MEMBER
					&& pInstr->iP2 == PH7_MEMBER_METHOD
					/* …unless the member NAME was folded into p3 rather than pushed:
					 * that shape pushes the target alone, so the op leaves one slot,
					 * which is the same distinction vm_ops_oo.c makes before popping. */
					&& pInstr->p3 == 0;
				/* Screen the callee HERE, where php screens it: an undefined function, a
				 * callable string/array naming nothing, a value that is not callable at
				 * all. A METHOD callee needs none — its OP_MEMBER just did it, against
				 * the entry it chose. An FCC needs none either: OP_LOAD_FCC runs the same
				 * screen, and nothing runs before it. And with NO arguments the call
				 * itself is already the first thing to happen, so there is nothing to
				 * order and no reason to pay for a second resolution. */
				{
					ph7_expr_node **apCallArg = (ph7_expr_node **)SySetBasePtr(&pNode->aNodeArgs);
					sxi32 nCallArg = (sxi32)SySetUsed(&pNode->aNodeArgs);
					int bNodeFcc = nCallArg == 1 && apCallArg[0]
						&& (apCallArg[0]->iFlags & EXPR_NODE_FCC);
					if( bNewCallee && pNode->pLeft && (pNode->pLeft->iFlags & EXPR_NODE_PARENS) ){
						/* `new (expr)(args)`: the parenthesised class operand is the
						 * same folded value it is without arguments. */
						SyToken *pGroupMin = 0, *pGroupMax = 0;
						PH7_ExprSubtreeSpan(pNode->pLeft,&pGroupMin,&pGroupMax);
						rc = GenStateNewOperandScreen(&(*pGen),nLhsFirst,pGroupMin,0);
						if( rc != SXRET_OK ){
							return rc;
						}
					}
					if( bNewCallee && bNodeFcc ){
						/* `new A(...)`: an object is no closure to take */
						rc = PH7_GenCompileError(&(*pGen),E_ERROR,pNode->pStart ? pNode->pStart->nLine : 0,
							"Cannot create Closure for new expression");
						return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					}
					if( bNewCallee ){
						/* A `new`'s operand: the screen is OP_NEW itself, run with no
						 * arguments on the stack (iP1 = -1). It asks every refusal the
						 * real pass asks and leaves the class name standing, so the two
						 * cannot disagree. Record where that push is — the NEW codegen
						 * used to find it one instruction behind the trailing OP_CALL,
						 * and the argument list now sits in between. */
						nNewClassInstr = PH7_VmInstrLength(pGen->pVm);
						if( nCallArg > 0 ){
							PH7_VmEmitInstr(pGen->pVm,PH7_OP_NEW,-1,0,0,0);
							SyToken *pClassTok = GenStateNodeFirstToken(pNode->pLeft);
							if( PH7_VmPeekInstr(pGen->pVm) && (pClassTok || pNode->pStart) ){
								/* (php's NEW stands on the line its class is named on) */
								PH7_VmPeekInstr(pGen->pVm)->nLine = pClassTok
									? pClassTok->nLine : pNode->pStart->nLine;
							}
						}
					}else if( nCallArg > 0 && !bTwoSlot && !bNodeFcc ){
						/* This screen is where a `Call to undefined function` is
						 * raised for a call that HAS arguments, and php reports such a
						 * call at the line the CALLEE is written on -- not at the
						 * closing parenthesis, which is where the emitter's token
						 * cursor has reached by now. The callee's own load is the
						 * instruction immediately behind (`pInstr`, peeked just above
						 * for bTwoSlot), so its line is the one to carry. A call with
						 * no arguments needs nothing: OP_CALL itself is then the first
						 * thing to run and already reports the callee's line. */
						sxu32 nInitIdx = PH7_VmInstrLength(pGen->pVm);
						sxu32 nCalleeLine = pNode->pStart
							? GenStateCallSiteLine(pNode,PH7_OP_CALL) : (pInstr ? pInstr->nLine : 0);
						PH7_VmEmitInstr(pGen->pVm,PH7_OP_CALL_INIT,0,
							((p3 && ((VmCallArgMap *)p3)->bIsNamespaced)
								? PH7_CALLINIT_NAMESPACED : 0)
							| (GenStateCalleeIsConstruct(pNode->pLeft)
								? PH7_CALLINIT_CONSTRUCT : 0),0,0);
						if( nCalleeLine ){
							VmInstr *pInitInstr = PH7_VmGetInstr(pGen->pVm,nInitIdx);
							if( pInitInstr ){
								pInitInstr->nLine = nCalleeLine;
							}
						}
					}
				}
				sArgs.bNewCallee = bNewCallee;
				/* php 8.4 compiles an unqualified call inside a namespace that could be a
				 * FRAMELESS builtin (PH7_VmFramelessArity) as two branches, and to keep
				 * them from nesting, a namespaced call in its arguments is never made
				 * frameless -- in either branch, however deep. The mark rides the inner
				 * call's map; the outer one is decided at run time, as php decides it. */
				{
					VmCallArgMap *pNsMap = (VmCallArgMap *)p3;
					int bOuterFrameless = 0;
					if( pNsMap && pNsMap->bIsNamespaced ){
						if( pGen->bInFramelessNsArgs ){
							pNsMap->bNotFrameless = 1;
						}else if( !bNewCallee && !bTwoSlot && pNsMap->nOrigNameLit > 0 ){
							ph7_expr_node **apA = (ph7_expr_node **)SySetBasePtr(&pNode->aNodeArgs);
							sxi32 nA = (sxi32)SySetUsed(&pNode->aNodeArgs);
							ph7_value *pLit = (ph7_value *)SySetAt(&pGen->pVm->aLitObj,pNsMap->nOrigNameLit - 1);
							sxi32 k;
							bOuterFrameless = pLit && (pLit->iFlags & MEMOBJ_STRING);
							for( k = 0 ; k < nA && bOuterFrameless ; ++k ){
								if( apA[k] == 0 || (apA[k]->iFlags & (EXPR_NODE_SPREAD|EXPR_NODE_NAMED_ARG|EXPR_NODE_FCC)) ){
									bOuterFrameless = 0;
								}
							}
							if( bOuterFrameless ){
								SyString sLitName;
								SyStringInitFromBuf(&sLitName,SyBlobData(&pLit->sBlob),SyBlobLength(&pLit->sBlob));
								bOuterFrameless = PH7_VmFramelessArity(&sLitName,(int)nA);
							}
						}
					}
					if( bOuterFrameless ){
						pGen->bInFramelessNsArgs = 1;
					}
					{
						/* An argument's own body compiles here, after the list was
						 * parsed: an arrow function's wants the list's `)` too. */
						const char *zSaveCloser = pGen->zClauseCloser;
						pGen->zClauseCloser = "\")\"";
						rc = GenStateEmitCallArgs(&(*pGen),pNode,iFlags,&sArgs);
						pGen->zClauseCloser = zSaveCloser;
					}
					if( bOuterFrameless ){
						pGen->bInFramelessNsArgs = 0;
					}
				}
				if( rc != SXRET_OK ){
					return rc;
				}
				iP1 = sArgs.iP1;
				iP2 = sArgs.iP2;
				p3  = sArgs.p3;
				bFcc = sArgs.bFcc;
				if( iP1 > 0 || (iP2 & PH7_CALL_SPREAD) ){
					PH7_VmEmitInstr(pGen->pVm,PH7_OP_ROT_CALLEE,iP1,
						((iP2 & PH7_CALL_SPREAD) ? PH7_ROT_SPREAD : 0)
						| (bTwoSlot ? PH7_ROT_TWOSLOT : 0),0,0);
				}
				if( bNewCallee && nNewClassInstr > 0 ){
					if( p3 == 0 ){
						VmCallArgMap *pMap = (VmCallArgMap *)SyMemBackendAlloc(
							&pGen->pVm->sAllocator,sizeof(VmCallArgMap));
						if( pMap ){
							SyZero(pMap,sizeof(VmCallArgMap));
							p3 = (void *)pMap;
						}
					}
					if( p3 ){
						((VmCallArgMap *)p3)->nNewClassInstr = nNewClassInstr;
					}
				}
			}
		}else if( iVmOp == PH7_OP_LOAD_IDX ){
			ph7_expr_node **apNode;
			sxi32 n;
			sxi32 iChildMask = GEN_ACCESS_NAME_MASK;
			/* Recurse and generate bytecodes for array index */
			apNode = (ph7_expr_node **)SySetBasePtr(&pNode->aNodeArgs);
			if( SySetUsed(&pNode->aNodeArgs) == 1 && GenStateArgRunsCode(apNode[0])
			 && GenStateNodeIsSimpleVar(pNode->pLeft)
			 && (iFlags & (EXPR_FLAG_LOAD_IDX_STORE|EXPR_FLAG_LOAD_IDX_ISSET|EXPR_FLAG_LOAD_IDX_UNSET
			              |EXPR_FLAG_LOAD_IDX_EMPTY|EXPR_FLAG_LOAD_IDX_UNSET_BASE|EXPR_FLAG_MEMBER_WRITE
			              |EXPR_FLAG_RMW_LOAD|EXPR_FLAG_QUIET_VAR|EXPR_FLAG_MEMBER_COALESCE|EXPR_FLAG_DEFER_ARG
			              |EXPR_FLAG_MEMBER_REFSRC|EXPR_FLAG_MEMBER_CONTAINER|EXPR_FLAG_RETURN_REF)) == 0 ){
				/* A subscript READ of a plain `$var` reads the variable at the fetch,
				 * after an index that can run code (`$a[g()]` sees what g() stored in
				 * $a, `$u[f()]` runs f() before `Undefined variable $u`): its load is
				 * lifted past the index, as a binary operator's left one is (below) */
				VmInstr *pLhsLoad = PH7_VmPeekInstr(pGen->pVm);
				if( pLhsLoad && pLhsLoad->iOp == PH7_OP_LOAD
				 && PH7_VmInstrLength(pGen->pVm) == nLhsFirst + 1 ){
					sMovedLhs = *pLhsLoad;
					(void)PH7_VmPopInstr(pGen->pVm);
					bMoveLhs = 1;
				}
			}
			for( n = 0 ; n < (sxi32)SySetUsed(&pNode->aNodeArgs) ; ++n ){
				sxu32 nIdxNsBase = SySetUsed(&pGen->aNullsafeJmp);
				rc = GenStateEmitExprCode(&(*pGen),apNode[n],iFlags&iChildMask);
				if( rc != SXRET_OK ){
					return rc;
				}
				/* Each subscript index is an independent nullsafe scope. */
				GenStatePatchNullsafeJumps(pGen, nIdxNsBase);
			}
			if( SySetUsed(&pNode->aNodeArgs) > 0 ){
				iP1 = 1; /* Node have an index associated with it */
			}else{
				/* `[]` names the element a WRITE is about to create, so php allows it
				 * only where a write lands: an assignment target (plain, compound,
				 * `=&`, a list()/foreach target) and a by-reference argument. Every
				 * other placement is a COMPILE error there — PHL accepted them all and
				 * answered NULL after a PH7-worded notice, so `$x = $a[];`,
				 * `isset($a[])` and `unset($a[][0])` were silent no-ops on source php
				 * refuses to run. A call ARGUMENT is the one shape php also leaves to
				 * runtime (it cannot know the parameter's by-ref-ness at compile time),
				 * which is what DEFER_ARG marks. */
				if( GenStateNodeIsGlobals(pNode->pLeft)
				 && (iFlags & (EXPR_FLAG_LOAD_IDX_UNSET|EXPR_FLAG_LOAD_IDX_ISSET|EXPR_FLAG_LOAD_IDX_EMPTY)) == 0 ){
					/* php asks this while compiling the subscript, before it knows
					 * whether it reads or writes: everywhere except as the direct
					 * target of isset()/empty()/unset(), which ask their own first. */
					rc = PH7_GenCompileError(&(*pGen),E_ERROR,
						pNode->pStart ? pNode->pStart->nLine : 0,
						"Cannot append to $GLOBALS");
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
				if( iFlags & (EXPR_FLAG_LOAD_IDX_UNSET|EXPR_FLAG_LOAD_IDX_UNSET_BASE) ){
					rc = PH7_GenCompileError(&(*pGen),E_ERROR,
						pNode->pStart ? pNode->pStart->nLine : 0,
						"Cannot use [] for unsetting");
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
				if( (iFlags & (EXPR_FLAG_LOAD_IDX_STORE|EXPR_FLAG_DEFER_ARG)) == 0 ){
					rc = PH7_GenCompileError(&(*pGen),E_ERROR,
						pNode->pStart ? pNode->pStart->nLine : 0,
						"Cannot use [] for reading");
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
			}
			if( iFlags & EXPR_FLAG_LOAD_IDX_ISSET ){
				/* offsetExists for ArrayAccess; peek-only for arrays */
				iP2 = 4;
			}else if( iFlags & EXPR_FLAG_LOAD_IDX_UNSET ){
				/* offsetUnset for ArrayAccess; for an array, remove the ELEMENT. */
				iP2 = 5;
			}else if( iFlags & EXPR_FLAG_LOAD_IDX_UNSET_BASE ){
				/* An unset chain's intermediate container: read it, but with the
				 * unset context's COW-separate and no-vivify rules. */
				iP2 = 10;
			}else if( iFlags & EXPR_FLAG_LOAD_IDX_EMPTY ){
				/* offsetExists+offsetGet for ArrayAccess so empty() can
				 * short-circuit on missing keys without invoking offsetGet
				 * unnecessarily; peek-only for arrays (same as iP2=0). */
				iP2 = 6;
			}else if( iFlags & EXPR_FLAG_LOAD_IDX_STORE ){
				/* Create an empty entry when the desired index is not found.
				 * A read-modify-write target (`$a[k] += v`, `$a[k]++`) creates it
				 * the same way but READS it first, so php warns about the missing
				 * key before seeding it — the RMW context says which of the two
				 * this is (VM_IDX_CTX_RMW). The flag rides the whole LHS chain, so
				 * an intermediate level gets it too, as php's BP_VAR_RW fetch does. */
				iP2 = (iFlags & EXPR_FLAG_RMW_LOAD) ? VM_IDX_CTX_RMW : 1;
			}else if( iFlags & EXPR_FLAG_DEFER_ARG ){
				/* D1 commit 2: deferred by-ref/by-value element arg. Behaves as a read but,
				 * on a lookup miss, records the lvalue path instead of warning; OP_CALL
				 * re-walks it in vivify (by-ref) or read+warn (by-value) mode. */
				iP2 = 9;
			}else if( iFlags & EXPR_FLAG_MEMBER_COALESCE ){
				/* A link of a `??` operand's base chain (or an isset() chain's
				 * intermediate): silent, and the VALUE (offsetGet, not offsetExists).
				 * The flag reaches the base chain only -- an index expression is
				 * compiled under GEN_ACCESS_NAME_MASK, which strips it -- so
				 * `$a[$b['x']] ?? d` still warns for the missing `x`, as php does. */
				iP2 = 8;
			}
		}else if( pNode->pOp->iOp == EXPR_OP_COMMA ){
			/* POP the left node — its answer is dropped exactly as a statement's is,
			 * so a #[\NoDiscard] callee warns for it too (php warns for every
			 * element of a `for` clause list, not just the last). */
			GenStateMarkDiscardedCall(&(*pGen));
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_POP,1,0,0,0);
		}
	}
	rc = SXRET_OK;
	nJmpIdx = 0;
	if( iVmOp == PH7_OP_MEMBER && pNode->pOp->iOp == EXPR_OP_DC && pNode->pLeft && pGen->nConstExpr > 0
	 && !bDcIsCallee && pNode->pRight
	 && ( (pNode->pRight->pOp == 0 && pNode->pRight->xCode != PH7_CompileVariable)
	   || (pNode->pRight->iFlags & EXPR_NODE_BRACED) )
	 && !(pNode->pRight->pStart && (pNode->pRight->pStart->nType & PH7_TK_KEYWORD)
	      && SX_PTR_TO_INT(pNode->pRight->pStart->pUserData) == PH7_TKWRD_CLASS)
	 && !(pNode->pLeft->pOp == 0 && pNode->pLeft->xCode == PH7_CompileLiteral
	      && (pNode->pLeft->iFlags & EXPR_NODE_PARENS) == 0) ){
		/* A class constant of a constant expression, taken of no class name
		 * (`[]::A`, `(1+1)::{A}`, `(new C)::A`): php folds the operand first
		 * (zend_eval_const_expr), and one that did not fold is a dynamic class
		 * name; one that folded to anything but a string is "Illegal class name"
		 * when the constant's name folded too, the run-time sentence when it
		 * did not (zend_compile_const_expr_class_const). */
		ph7_value sVal;
		int bFolded = GenStateFoldOperand(pGen,nLhsFirst,1,&sVal);
		int bString = bFolded && (sVal.iFlags & MEMOBJ_STRING);
		SyToken *pGroupMin = 0, *pGroupMax = 0;
		PH7_MemObjRelease(&sVal);
		PH7_ExprSubtreeSpan(pNode->pLeft,&pGroupMin,&pGroupMax);
		if( !bFolded ){
			rc = PH7_GenCompileError(pGen,E_ERROR,pNode->pStart->nLine,
				"Dynamic class names are not allowed in compile-time class constant references");
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( !bString ){
			if( (pNode->pRight->iFlags & EXPR_NODE_BRACED) == 0 ){
				rc = PH7_GenCompileError(pGen,E_ERROR,GenStateFoldedOperandLine(pGen,pGroupMin),"Illegal class name");
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			bCeBadClass = 1;   /* judged once the name is compiled */
		}
	}else if( iVmOp == PH7_OP_MEMBER && pNode->pOp->iOp == EXPR_OP_DC && pNode->pLeft
	 && ( (pNode->pLeft->iFlags & EXPR_NODE_PARENS)
	   || (pNode->pLeft->pOp == 0 && (pNode->pLeft->xCode == PH7_CompileShortArray
	                               || pNode->pLeft->xCode == PH7_CompileArray)) ) ){
		/* `(2)::B`, `[1]::$p`: php folds the class operand of `::` as it does a
		 * `new (expr)`'s, and refuses one that folds to anything but a string. A
		 * constant's fold takes a cast too (`((int) "1")::B`), a property's or a
		 * call's not; `::class` names the folded type, but for a lone number */
		SyToken *pGroupMin = 0, *pGroupMax = 0;
		int bClassName = pNode->pRight && pNode->pRight->pStart && (pNode->pRight->pStart->nType & PH7_TK_KEYWORD)
			&& SX_PTR_TO_INT(pNode->pRight->pStart->pUserData) == PH7_TKWRD_CLASS;
		int bConst = !bClassName && !bDcIsCallee && pNode->pRight && pNode->pRight->pOp == 0
			&& pNode->pRight->xCode != PH7_CompileVariable;
		PH7_ExprSubtreeSpan(pNode->pLeft,&pGroupMin,&pGroupMax);
		if( bClassName && !(pNode->pLeft->pOp == 0 && pNode->pLeft->xCode == PH7_CompileNumLiteral) ){
			ph7_value sVal;
			const char *zType = 0;
			if( GenStateFoldOperand(pGen,nLhsFirst,0,&sVal) && (sVal.iFlags & MEMOBJ_STRING) == 0 ){
				zType = (sVal.iFlags & MEMOBJ_NULL) ? "null"
					: (sVal.iFlags & MEMOBJ_BOOL) ? (sVal.x.iVal ? "true" : "false")
					: (sVal.iFlags & MEMOBJ_INT) ? "int"
					: (sVal.iFlags & MEMOBJ_REAL) ? "float"
					: (sVal.iFlags & MEMOBJ_HASHMAP) ? "array" : 0;
			}
			PH7_MemObjRelease(&sVal);
			if( zType ){
				rc = PH7_GenCompileError(pGen,E_ERROR,GenStateFoldedOperandLine(pGen,pGroupMin),
					"Cannot use \"::class\" on %s",zType);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}else{
			rc = GenStateNewOperandScreen(&(*pGen),nLhsFirst,pGroupMin,bConst);
			if( rc != SXRET_OK ){
				return rc;
			}
		}
	}
	if( iVmOp == PH7_OP_MEMBER && pNode->pOp->iOp == EXPR_OP_DC && pNode->pLeft && !bDcIsCallee
	 && (pNode->pLeft->iFlags & EXPR_NODE_PARENS) && pNode->pRight && pNode->pRight->pStart
	 && (pNode->pRight->pStart->nType & PH7_TK_KEYWORD)
	 && SX_PTR_TO_INT(pNode->pRight->pStart->pUserData) == PH7_TKWRD_CLASS ){
		/* `("C")::class`, `("A" . "B")::class`: php folds the group, and a string
		 * it folded to is a class name resolved right here -- fully qualified, a
		 * leading `\` dropped, the namespace not applied (zend_compile_class_name) */
		ph7_value sVal;
		if( GenStateFoldOperand(pGen,nLhsFirst,0,&sVal) && (sVal.iFlags & MEMOBJ_STRING)
		 && !GenStateNodeIsLiteralValue(pNode->pLeft) ){
			/* ...but only a LITERAL is a value already in php's tree (its parser
			 * joins a literal concatenation too); a constant it folds while
			 * compiling the group (`(PHP_EOL)::class`) is refused right there */
			PH7_MemObjRelease(&sVal);
			rc = PH7_GenCompileError(pGen,E_ERROR,pNode->pStart->nLine,"Cannot use \"::class\" on string");
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( sVal.iFlags & MEMOBJ_STRING ){
			SyString sName;
			ph7_value *pName;
			sxu32 nNameIdx;
			SyStringInitFromBuf(&sName,SyBlobData(&sVal.sBlob),SyBlobLength(&sVal.sBlob));
			if( sName.nByte > 0 && sName.zString[0] == '\\' ){
				sName.zString++;
				sName.nByte--;
			}
			while( PH7_VmInstrLength(pGen->pVm) > nLhsFirst ){
				(void)PH7_VmPopInstr(pGen->pVm);
			}
			pName = PH7_ReserveConstObj(pGen->pVm,&nNameIdx);
			if( pName == 0 ){
				PH7_MemObjRelease(&sVal);
				PH7_GenCompileError(&(*pGen),E_ERROR,1,"PH7 engine is running out of memory");
				return SXERR_ABORT;
			}
			PH7_MemObjInitFromString(pGen->pVm,pName,&sName);
			PH7_MemObjRelease(&sVal);
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,(sxi32)nNameIdx,0,0);
			return SXRET_OK;
		}
		PH7_MemObjRelease(&sVal);
	}
	/* For :: (static member access), namespace-qualify the class name (left operand).
	 * The left child was just compiled; its LOADC is the last instruction.
	 * Skip self/static/parent — these are keywords, not class names. A
	 * PARENTHESISED name is no class name either: `(K)::A` reads the constant
	 * K and takes the class its value names (php compiles the group as an
	 * expression), `(self)::A` the constant "self". */
	if( iVmOp == PH7_OP_MEMBER && pNode->pOp->iOp == EXPR_OP_DC
	 && !(pNode->pLeft && (pNode->pLeft->iFlags & EXPR_NODE_PARENS)) ){
		pInstr = PH7_VmPeekInstr(pGen->pVm);
		if( pInstr && pInstr->iOp == PH7_OP_LOADC ){
			int isSpecial = GenStateLitIsScopeKeyword(&(*pGen),(sxu32)pInstr->iP2);
			bScopeKw = isSpecial;
			if( isSpecial && pGen->pCurClass == 0 && pNode->pLeft && pNode->pLeft->pStart
			 && GenStateIsParentHookCallAt(pNode->pLeft->pStart,pGen->pEnd) ){
				/* `parent::$x::get()` names the hook of the class being compiled, so
				 * php asks for one right here, wherever the call stands
				 * (zend_compile_parent_property_hook_call) */
				rc = PH7_GenCompileError(&(*pGen),E_ERROR,pNode->pLeft->pStart->nLine,
					"Cannot use \"parent\" when no class scope is active");
				if( rc == SXERR_ABORT ){
					return SXERR_ABORT;
				}
			}
			/* `parent::$x::get()` is not screened: php compiles it whatever the
			 * class, and refuses a missing parent when the call runs. */
			if( isSpecial && !(pNode->pRight && pNode->pRight->pStart
			  && (pNode->pRight->pStart->nType & PH7_TK_HOOK_CALL))
			 && GenStateScreenScopeKeyword(&(*pGen),(sxu32)pInstr->iP2,
					pNode->pLeft && pNode->pLeft->pStart ? pNode->pLeft->pStart->nLine
					: pNode->pStart->nLine) == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			pInstr->iP1 = 0;
			/* A leading `\` (NSSEP) makes the class name ABSOLUTE: it names the
			 * global class, so it must NOT be re-qualified with the current namespace.
			 * `\Closure::bind(...)` inside `namespace X` is Closure, not X\Closure.
			 * (Multi-component `\A\B::m` already resolves absolutely because its
			 * literal keeps a backslash; the single-component `\Closure` lost it.) */
			{
				int bAbsolute = (pNode->pLeft && pNode->pLeft->pStart
					&& (pNode->pLeft->pStart->nType & PH7_TK_NSSEP));
				if( !isSpecial && !bAbsolute ){
					pInstr->iP2 = (sxi32)GenStateNsQualifyName(pGen,(sxu32)pInstr->iP2,&pGen->hUseImports,0);
				}
			}
			if( isSpecial && pNode->pRight && pNode->pRight->pStart
			 && (pNode->pRight->pStart->nType & PH7_TK_KEYWORD)
			 && SX_PTR_TO_INT(pNode->pRight->pStart->pUserData) == PH7_TKWRD_CLASS
			 && GenStateLitIsParent(&(*pGen),(sxu32)pInstr->iP2)
			 && GenStateInClassConstExpr(&(*pGen))
			 && (pGen->pCurClass->iFlags & (PH7_CLASS_TRAIT|PH7_CLASS_LINT_UNBOUND)) == 0
			 && pGen->pCurBase == 0 ){
				/* php resolves `parent::class` in a constant expression while it
				 * compiles, so a class with no parent is refused there and then */
				rc = PH7_GenCompileError(&(*pGen),E_ERROR,pNode->pLeft && pNode->pLeft->pStart
					? pNode->pLeft->pStart->nLine : pNode->pStart->nLine,
					"Cannot use \"parent\" when current class scope has no parent");
				if( rc == SXERR_ABORT ){
					return SXERR_ABORT;
				}
			}
			if( isSpecial && !bDcIsCallee && pNode->pRight && pNode->pRight->pStart
			 && (pNode->pRight->pStart->nType & PH7_TK_KEYWORD)
			 && SX_PTR_TO_INT(pNode->pRight->pStart->pUserData) == PH7_TKWRD_CLASS
			 && GenStateLitIsSelfKw(&(*pGen),(sxu32)pInstr->iP2)
			 && GenStateInClassConstExpr(&(*pGen))
			 && pGen->iSigScope != PH7_SIGSCOPE_CLOSURE
			 && (pGen->pCurClass->iFlags & (PH7_CLASS_TRAIT|PH7_CLASS_LINT_UNBOUND|PH7_CLASS_ANON)) == 0 ){
				/* php's zend_try_compile_const_expr_resolve_class_name: where the
				 * scope is KNOWN (a class, not a trait, not a closure) `self::class`
				 * in a constant expression IS the class's name, a literal the rest of
				 * the expression folds with -- so Reflection prints `= 'NS\P'`, and
				 * `self::class . 'x'` is one string */
				ph7_value *pName;
				sxu32 nNameIdx;
				pName = PH7_ReserveConstObj(pGen->pVm,&nNameIdx);
				if( pName == 0 ){
					PH7_GenCompileError(&(*pGen),E_ERROR,1,"PH7 engine is running out of memory");
					return SXERR_ABORT;
				}
				PH7_MemObjInitFromString(pGen->pVm,pName,&pGen->pCurClass->sDisp);
				pInstr->iP2 = (sxi32)nNameIdx;
				return SXRET_OK;
			}
			/* Foo::class — resolve at compile time. The LOADC already holds the
			 * namespace-qualified name. self/static/parent need runtime resolution.
			 * `Foo::class()` is no name: it calls the method named class. */
			if( !isSpecial && !bDcIsCallee && pNode->pRight && pNode->pRight->pStart ){
				SyToken *pRightTok = pNode->pRight->pStart;
				if( (pRightTok->nType & PH7_TK_KEYWORD) &&
				    SX_PTR_TO_INT(pRightTok->pUserData) == PH7_TKWRD_CLASS ){
					return SXRET_OK;
				}
			}
		}
	}
	if( iVmOp == PH7_OP_NEW && bNewValueOperand ){
		rc = GenStateNewOperandScreen(&(*pGen),nLhsFirst,&pNode->pStart[1],0); /* the group's '(' after `new` */
		if( rc != SXRET_OK ){
			return rc;
		}
	}
	if( iVmOp == PH7_OP_IS_A && nLhsFirst < PH7_VmInstrLength(pGen->pVm)
	 && GenStateInstanceofFoldsLhs(&(*pGen),nLhsFirst) ){
		/* php never even compiles the class operand when the SUBJECT of `instanceof`
		 * is a compile-time constant: zend_compile_instanceof folds the whole
		 * expression to FALSE the moment its left operand comes back IS_CONST, so
		 * `5 instanceof $x` is false whatever $x holds -- while `$v instanceof $x`
		 * with the same 5 in $v reaches the runtime opcode and is refused when $x is
		 * neither an object nor a string. The two spellings really do answer
		 * differently, so the screen added to OP_IS_A has to be told which one this
		 * is, and GenStateInstanceofFoldsLhs reads it off the subject's own
		 * instructions. */
		ph7_value *pFalse;
		sxu32 nFalseIdx;
		/* The subject's own instructions go with it: php frees the folded operand
		 * (zend_do_free) rather than leaving it to be computed and dropped. */
		while( PH7_VmInstrLength(pGen->pVm) > nLhsFirst ){
			(void)PH7_VmPopInstr(pGen->pVm);
		}
		pFalse = PH7_ReserveConstObj(pGen->pVm,&nFalseIdx);
		if( pFalse == 0 ){
			PH7_GenCompileError(&(*pGen),E_ERROR,1,"PH7 engine is running out of memory");
			return SXERR_ABORT;
		}
		PH7_MemObjInitFromBool(pGen->pVm,pFalse,0);
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,(sxi32)nFalseIdx,0,0);
		return SXRET_OK;
	}
	/* php's zend_compile_short_circuiting: a LEFT operand its compiler folds to a
	 * constant that already decides the answer (`false && ...`, `true || ...`) is
	 * the whole expression, a bool, and the RIGHT operand is never compiled -- a
	 * compile error in it does not exist (`false && new class { public $p { get; } }`
	 * runs) and nothing in it is declared. It is still PARSED, so it is read into a
	 * scratch container where only the grammar may complain. */
	if( (iVmOp == PH7_OP_LAND || iVmOp == PH7_OP_LOR) && pNode->pRight
	 && nLhsFirst < PH7_VmInstrLength(pGen->pVm) ){
		ph7_value sLhs;
		int bDecided = 0, bTrue = 0;
		if( GenStateFoldOperand(pGen,nLhsFirst,0,&sLhs) ){
			bTrue = ph7_value_to_bool(&sLhs);
			bDecided = bTrue == (iVmOp == PH7_OP_LOR);
		}
		PH7_MemObjRelease(&sLhs);
		if( bDecided ){
			ph7_value *pBool;
			sxu32 nBoolIdx;
			SySet aScratch;
			SySet *pInstrContainer;
			GenBlock *pScratchBlock = 0;
			sxu32 nNsBase = SySetUsed(&pGen->aNullsafeJmp);
			while( PH7_VmInstrLength(pGen->pVm) > nLhsFirst ){
				(void)PH7_VmPopInstr(pGen->pVm);
			}
			pBool = PH7_ReserveConstObj(pGen->pVm,&nBoolIdx);
			if( pBool == 0 ){
				PH7_GenCompileError(&(*pGen),E_ERROR,1,"PH7 engine is running out of memory");
				return SXERR_ABORT;
			}
			PH7_MemObjInitFromBool(pGen->pVm,pBool,bTrue);
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,(sxi32)nBoolIdx,0,0);
			SySetInit(&aScratch,&pGen->pVm->sAllocator,sizeof(VmInstr));
			pInstrContainer = PH7_VmGetByteCodeContainer(pGen->pVm);
			PH7_VmSetByteCodeContainer(pGen->pVm,&aScratch);
			rc = GenStateEnterBlock(&(*pGen),GEN_BLOCK_PROTECTED|GEN_BLOCK_FUNC,0,0,&pScratchBlock);
			if( rc == SXRET_OK ){
				pGen->nParseOnly++;
				rc = GenStateEmitExprCode(&(*pGen),pNode->pRight,
					(iFlags & ~EXPR_FLAG_MEMBER_REFSRC)|EXPR_FLAG_RDONLY_LOAD);
				pGen->nParseOnly--;
				GenStateLeaveBlock(&(*pGen),0);
			}
			PH7_VmSetByteCodeContainer(pGen->pVm,pInstrContainer);
			SySetRelease(&aScratch);
			/* a `?->` in the dropped operand jumped inside the scratch code */
			if( SySetUsed(&pGen->aNullsafeJmp) > nNsBase ){
				SySetTruncate(&pGen->aNullsafeJmp,nNsBase);
			}
			return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
		}
	}
	if( iVmOp == PH7_OP_CAT && pNode->pOp && pNode->pOp->iOp == EXPR_OP_DOT && pNode->pRight
	 && nLhsFirst < PH7_VmInstrLength(pGen->pVm)
	 && GenStateCatOperandToString(&(*pGen),nLhsFirst,pNode->pStart->nLine) == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	/* An operand waiting on the stack BORROWS its source's string bytes: PH7_MemObjLoad
	 * hands back a read-only view -- a pointer plus the length the source had at the push
	 * -- so a right operand that can RUN (an assignment, a call, `++`, a fetch that may
	 * reach __get) writes through a left operand that is already there. `$a[0] . ($a[0] =
	 * 'new')` answered `newnew` for php's `oldnew`, and when the write REALLOCATES the
	 * buffer instead of overwriting it the view is a use-after-free.
	 *
	 * php has no such window, and its rule has two halves that point opposite ways: it
	 * materializes every operand where it is written EXCEPT a plain `$var`, which it never
	 * pushes at all -- the operator reads the compiled variable itself, so `$x . ($x =
	 * 'new')` is `newnew` there and `$n = 1; $n - ($n = 5)` is 0. A copy is the answer for
	 * one half and the wrong answer for the other.
	 *
	 * So: copy the shapes php copies, and for the plain variable MOVE its load past the
	 * right operand (OP_SWAP puts the two back in the operator's order), which is what
	 * "read it at the operator" means in a stack machine. Both arms are gated on the right
	 * operand being able to run something, so an ordinary `$a . $b` emits neither. */
	if( ( GenStateBinOpReadsBothOperands(iVmOp)
	   /* ...and so does a property read through a computed name (`$o->{g()}`),
	    * as the subscript above does through its index */
	   || ( iVmOp == PH7_OP_MEMBER && pNode->pOp->iOp == EXPR_OP_ARROW
	     && (iFlags & (EXPR_FLAG_LOAD_IDX_STORE|EXPR_FLAG_LOAD_IDX_ISSET|EXPR_FLAG_LOAD_IDX_UNSET
	                  |EXPR_FLAG_LOAD_IDX_EMPTY|EXPR_FLAG_LOAD_IDX_UNSET_BASE|EXPR_FLAG_MEMBER_WRITE
	                  |EXPR_FLAG_RMW_LOAD|EXPR_FLAG_QUIET_VAR|EXPR_FLAG_MEMBER_COALESCE|EXPR_FLAG_DEFER_ARG
	                  |EXPR_FLAG_MEMBER_REFSRC|EXPR_FLAG_MEMBER_CONTAINER|EXPR_FLAG_RETURN_REF)) == 0 ) )
	 && pNode->pLeft && pNode->pRight
	 && GenStateArgRunsCode(pNode->pRight) ){
		if( GenStateNodeIsSimpleVar(pNode->pLeft) ){
			VmInstr *pLhsLoad = PH7_VmPeekInstr(pGen->pVm);
			if( pLhsLoad && pLhsLoad->iOp == PH7_OP_LOAD
			 && PH7_VmInstrLength(pGen->pVm) == nLhsFirst + 1 ){
				sMovedLhs = *pLhsLoad;
				(void)PH7_VmPopInstr(pGen->pVm);
				bMoveLhs = 1;
			}
		}else if( GenStateNodeMayAliasStorage(pNode->pLeft) ){
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_SNAPSHOT,0,0,0,0);
		}
	}
	/* Generate code for the right tree */
	if( pNode->pRight ){
		if( iVmOp == PH7_OP_LAND ){
			/* Emit the false jump so we can short-circuit the logical and */
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_JZ,1/* Keep the value on the stack */,0,0,&nJmpIdx);
		}else if (iVmOp == PH7_OP_LOR ){
			/* Emit the true jump so we can short-circuit the logical or*/
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_JNZ,1/* Keep the value on the stack */,0,0,&nJmpIdx);
		}else if( pNode->pOp && pNode->pOp->iOp == EXPR_OP_NULLC ){
			/* Null coalescing: if LHS is not null, jump past RHS */
			iVmOp = 0; /* No binary operator to emit */
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_NULLC,0,0,0,&nJmpIdx);
		}else if( pNode->pOp && pNode->pOp->iOp == EXPR_OP_NULLSAFE_ARROW ){
			/* Nullsafe operator `?->` (PHP 8.0): if LHS is null, short-circuit
			 * the entire containing postfix chain to null. The jump target is
			 * patched later by the innermost non-chain ancestor (or by
			 * PH7_CompileExpr at the outer boundary). Leaves NULL on the stack
			 * when taken; otherwise falls through, leaving the object on stack
			 * so the PH7_OP_MEMBER that follows can consume it. */
			sxu32 nNsJmp = 0;
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_NULLSAFE_JMP,0,0,0,&nNsJmp);
			SySetPut(&pGen->aNullsafeJmp,(const void *)&nNsJmp);
		}else if( pNode->pOp->iPrec == 18 /* Combined binary operators [i.e: =,'.=','+=',*=' ...] precedence */
			|| pNode->pOp->iOp == EXPR_OP_REF /* `=&` reference bind */ ){
			/* The lvalue is the RIGHT operand (prec-18 ops are right-associative; `=&`
			 * swaps its operands in parse.c so its target is pRight too). Mark it a write
			 * target so a missing base (the container of a subscript-write, or a bare
			 * `$o->p`) is auto-created — PHP auto-vivifies on a plain write AND on a `=&`
			 * bind (`$a[0] =& $x` creates $a as [0 => &$x], it does not warn). */
			/* php's compile-time write-target rules first ($this, a temporary base,
			 * the call that is the target itself). A COMPOUND assignment is a
			 * read-modify-write: php's $this rule does not reach it. */
			rc = GenStateWriteTargetCheck(&(*pGen),pNode->pRight,
				(iVmOp == PH7_OP_STORE || pNode->pOp->iOp == EXPR_OP_REF)
					? 0 : PH7_WTC_RMW);
			if( rc != SXRET_OK ){
				return rc;
			}
			if( pNode->pOp->iOp == EXPR_OP_REF ){
				/* php compiles a reference SOURCE in write context too
				 * (`zend_compile_var(source, BP_VAR_W, 1)`), so `$r =& (new A)->p`
				 * and `$r =& (clone $o)->p` are the same two compile refusals a
				 * write to them would be. Only the call-as-target question is not
				 * asked here: `$r =& f()` is legal. The operands were swapped in
				 * parse.c, so the source is pLeft. */
				rc = GenStateWriteTargetCheck(&(*pGen),pNode->pLeft,PH7_WTC_REFSRC);
				if( rc != SXRET_OK ){
					return rc;
				}
			}
			iFlags |= EXPR_FLAG_LOAD_IDX_STORE | EXPR_FLAG_MEMBER_WRITE;
			if( iVmOp != PH7_OP_STORE && pNode->pOp->iOp != EXPR_OP_REF ){
				/* COMPOUND assignment (`.=`, `+=`, ...) READS the target first, so
				 * php warns when it is undefined and then seeds it; a plain `=` and a
				 * `=&` rebind write without reading the target and stay silent. */
				iFlags |= EXPR_FLAG_RMW_LOAD;
			}
		}
		nRhsNsBase = SySetUsed(&pGen->aNullsafeJmp);
		/* The RIGHT operand is never the reference source: for an assignment it is the
		 * TARGET (the operands were swapped), and for a member access it is the property
		 * NAME -- and a name written as an expression (`$r =& $o->{$a->b}`) would
		 * otherwise be compiled as a write-context fetch of its own. */
		iRhsFlags = iFlags & ~EXPR_FLAG_MEMBER_REFSRC;
		if( pNode->pOp && (pNode->pOp->iOp == EXPR_OP_ARROW || pNode->pOp->iOp == EXPR_OP_NULLSAFE_ARROW
		                   || pNode->pOp->iOp == EXPR_OP_DC) ){
			/* ...and that NAME, when it is an expression (`$o->$n`, `$o->{$n}`,
			 * `K::$$n`), is php's plain read like a subscript's index: the access's
			 * isset/coalesce/write context is the PROPERTY's, so `isset($o->$n)` and
			 * `$o->$n ?? d` still warn "Undefined variable $n". */
			iRhsFlags &= GEN_ACCESS_NAME_MASK;
		}
		if( nParked > 0 ){
			/* The target's own emission is the only place a PICK may stand in for a
			 * name; a nested assignment inside the value has already been compiled
			 * with nothing parked, and one inside the target's container answers for
			 * itself through this save and the restore below. */
			apOuterParked = pGen->apStoreKey;
			nOuterParked = pGen->nStoreKey;
			pOuterBase = pGen->pStoreBase;
			iOuterLift = pGen->iStoreKeyLift;
			pGen->apStoreKey = apParked;
			pGen->nStoreKey = nParked;
			pGen->pStoreBase = pParkedBase;
			pGen->iStoreKeyLift = 0;
		}
		if( iVmOp == PH7_OP_STORE && pNode->pRight
		 && (pNode->pRight->xCode == PH7_CompileList
		  || pNode->pRight->xCode == PH7_CompileShortList) ){
			/* A destructuring target list may bind BY REFERENCE (`[&$t] = $src`),
			 * and php asks at COMPILE time whether the source can hold one --
			 * `zend_is_variable_or_call`, which takes a variable, a property, a
			 * static property, a subscript and a CALL, and refuses everything else
			 * with `Cannot assign reference to non referenceable value`. The list
			 * body cannot ask: by the time it emits a bind the source is an
			 * anonymous value on the stack. Carry the answer to it. */
			sxi8 bSavedSrcRef = pGen->bListSrcNotRef;
			sxi8 bSavedSrcCall = pGen->bListSrcCall;
			/* A source that can hold one is still refused when a `?->` in its
			 * access chain may cut it short (zend_assert_not_short_circuited):
			 * 2 carries that second answer. */
			pGen->bListSrcNotRef = (sxi8)(!GenStateNodeIsRefSource(pNode->pLeft) ? 1
				: PH7_ExprChainHasNullsafe(pNode->pLeft) ? 2
				/* (a pipe passes php's question but is then compiled for writing,
				 * which no expression that is not a variable or a real call takes) */
				: (pNode->pLeft->pOp && pNode->pLeft->pOp->iOp == EXPR_OP_PIPE) ? 3 : 0);
			pGen->bListSrcCall = (sxi8)GenStateNodeIsCall(pNode->pLeft);
			rc = GenStateEmitExprCode(&(*pGen),pNode->pRight,iRhsFlags|EXPR_FLAG_RDONLY_LOAD);
			pGen->bListSrcNotRef = bSavedSrcRef;
			pGen->bListSrcCall = bSavedSrcCall;
		}else{
			if( pNode->pOp && pNode->pOp->iOp == EXPR_OP_COMMA && (pNode->iFlags & EXPR_NODE_DROPPED)
			 && GenStateNodeIsSimpleVar(pNode->pRight) && !GenStateNodeIsThis(pNode->pRight) ){
				iRhsFlags |= EXPR_FLAG_QUIET_VAR; /* see EXPR_NODE_DROPPED */
			}
			{
				sxu32 nRhsFirst = PH7_VmInstrLength(pGen->pVm);
				sxu32 nMemberNsBase = SySetUsed(&pGen->aNullsafeJmp);
				rc = GenStateEmitExprCode(&(*pGen),pNode->pRight,iRhsFlags|EXPR_FLAG_RDONLY_LOAD);
				if( rc == SXRET_OK && iVmOp == PH7_OP_CAT && pNode->pOp->iOp == EXPR_OP_DOT
				 && nRhsFirst < PH7_VmInstrLength(pGen->pVm)
				 && GenStateCatOperandToString(&(*pGen),nRhsFirst,pNode->pStart->nLine) == SXERR_ABORT ){
					return SXERR_ABORT;
				}
				if( iVmOp == PH7_OP_MEMBER ){
					/* A member NAME written as an expression (`T::{$n?->m}()`,
					 * `$o->{$n?->p}`) is its own nullsafe scope, as a subscript's
					 * index is: a `?->` cut short in it answers null for the NAME,
					 * which the access then refuses -- it does not skip the access. */
					GenStatePatchNullsafeJumps(pGen,nMemberNsBase);
				}
				if( rc == SXRET_OK && bCeBadClass ){
					ph7_value sName;
					int bNameStr = GenStateFoldOperand(pGen,nRhsFirst,1,&sName) && (sName.iFlags & MEMOBJ_STRING);
					PH7_MemObjRelease(&sName);
					rc = PH7_GenCompileError(pGen,E_ERROR,pNode->pStart->nLine,"%s",bNameStr
						? "Illegal class name" : "Class name must be a valid object or a string");
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
				if( rc == SXRET_OK && iVmOp == PH7_OP_MEMBER && pNode == pGen->pCalleeMember
				 && GenStateNodeBraced(pGen,pNode->pRight) ){
					/* `$o->{0}()`, `C::{true}()`: a written method name php's compiler
					 * folds to a constant that is not a string is refused before the
					 * script runs; one that does not fold -- a cast among them -- is
					 * the run-time Error */
					ph7_value sName;
					int bNotStr = GenStateFoldOperand(pGen,nRhsFirst,0,&sName)
						&& (sName.iFlags & MEMOBJ_STRING) == 0;
					PH7_MemObjRelease(&sName);
					if( bNotStr ){
						rc = PH7_GenCompileError(pGen,E_ERROR,pNode->pStart->nLine,
							"Method name must be a string");
						return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					}
				}
				if( rc == SXRET_OK && iVmOp == PH7_OP_MEMBER && pNode != pGen->pCalleeMember
				 && GenStateIsPropNameExpr(pGen,pNode->pRight)
				 /* (a class CONSTANT's `C::{e}` is no property name: php takes its
				  * value as it is, and refuses one that is not a string) */
				 && !(pNode->pOp->iOp == EXPR_OP_DC && (pNode->pRight->iFlags & EXPR_NODE_BRACED)) ){
					rc = GenStatePropNameFold(&(*pGen),nRhsFirst,pNode->pRight);
					if( rc == SXERR_ABORT ){
						return SXERR_ABORT;
					}
				}
				if( rc == SXRET_OK && iVmOp == PH7_OP_IS_A && (pNode->pRight->iFlags & EXPR_NODE_PARENS) ){
					/* `$a instanceof (1)`: php folds a parenthesised class operand as
					 * it does `new`'s, and anything but a string is its compile fatal */
					rc = GenStateNewOperandScreen(&(*pGen),nRhsFirst,pNode->pRight->pStart,0);
				}
				if( rc == SXRET_OK && iVmOp == PH7_OP_IS_A && nRhsFirst == nLhsFirst + 1 ){
					/* `$v instanceof <expr>`: php's INSTANCEOF reads a plain variable
					 * subject itself, AFTER the class operand ran and was fetched -- so
					 * an undefined $b's refusal comes with no word about an undefined
					 * $a, and `$a instanceof ($a = new C)` asks about the new $a. The
					 * subject's load leaves it unread (iP2 = 5) for OP_IS_A to read. A
					 * written class name has nothing to run first. */
					VmInstr *pSubj = PH7_VmGetInstr(pGen->pVm,nLhsFirst);
					VmInstr *pLast = PH7_VmPeekInstr(pGen->pVm);
					int bWritten = PH7_VmInstrLength(pGen->pVm) == nRhsFirst + 1 && pLast
						&& pLast->iOp == PH7_OP_LOADC && !(pNode->pRight->iFlags & EXPR_NODE_PARENS);
					if( !bWritten && pSubj && pSubj->iOp == PH7_OP_LOAD && pSubj->iP1 == 1
					 && pSubj->iP2 == 0 && pSubj->p3
					 && SyStrncmp((const char *)pSubj->p3,"this",sizeof("this")) != 0 ){
						pSubj->iP2 = 5;
					}
				}
			}
		}
		if( nParked > 0 ){
			pGen->apStoreKey = apOuterParked;
			pGen->nStoreKey = nOuterParked;
			pGen->pStoreBase = pOuterBase;
			pGen->iStoreKeyLift = iOuterLift;
		}
		if( !bIsChainOp ){
			/* Non-chain parent: RHS nullsafe chain ends here, before the
			 * operator instruction is emitted. */
			GenStatePatchNullsafeJumps(pGen, nRhsNsBase);
		}
		if( iVmOp == PH7_OP_STORE ){
			if( pNode->pRight && (pNode->pRight->xCode == PH7_CompileList ||
				pNode->pRight->xCode == PH7_CompileShortList) ){
				/* list()/[] destructuring handles assignment internally via LOAD_LIST;
				 * suppress the STORE instruction entirely.  This check uses the node's
				 * compile handler rather than peeking at the last opcode, because nested
				 * list entries emit extra instructions (DUP, LOAD_IDX, POP) after the
				 * outer LOAD_LIST, which would fool an opcode-based check.
				 */
				iVmOp = 0;
			}else if( (pInstr = PH7_VmPeekInstr(pGen->pVm)) != 0 ){
				if(pInstr->iOp == PH7_OP_MEMBER ){
					/* Perform a member store operation [i.e: $this->x = 50] */
					iP2 = 1;
				}else{
					if( pInstr->iOp == PH7_OP_LOAD_IDX ){
						/* Transform the STORE instruction to STORE_IDX instruction */
						iVmOp = PH7_OP_STORE_IDX;
						iP1 = pInstr->iP1;
						/* php reads a plain-variable VALUE at the store itself, after
						 * the subscript -- the key's `Undefined variable` and its
						 * null-offset deprecation come first, and `$a[$b = 5] = $b`
						 * stores 5. Leave its load unread (iP2 = 5) for STORE_IDX to
						 * read then. (The operands were swapped: pLeft is the value.) */
						if( !bMoveLhs && GenStateNodeIsSimpleVar(pNode->pLeft) ){
							VmInstr *pVal = PH7_VmGetInstr(pGen->pVm,nLhsFirst);
							VmInstr *pBase = PH7_VmGetInstr(pGen->pVm,nLhsFirst + 1);
							if( pVal && pVal->iOp == PH7_OP_LOAD && pVal->iP1 == 1
							 && pVal->iP2 == 0 && pVal->p3
							 && SyStrncmp((const char *)pVal->p3,"this",sizeof("this")) != 0
							 /* ...but not the store's own base variable (`$a[0] = $a`,
							  * `$b[0][0] = $b`, `$a[0] ??= $a`): php reads that one
							  * before the container is fetched for writing, which
							  * vivifies and separates it */
							 && !(pBase && pBase->iOp == PH7_OP_LOAD && pBase->p3
							   && SyStrlen((const char *)pBase->p3) == SyStrlen((const char *)pVal->p3)
							   && SyStrncmp((const char *)pBase->p3,(const char *)pVal->p3,
							       SyStrlen((const char *)pVal->p3)) == 0) ){
								pVal->iP2 = 5;
							}
						}
					}else{
						p3 = pInstr->p3;
					}
					/* POP the last dynamic load instruction */
					(void)PH7_VmPopInstr(pGen->pVm);
				}
			}
		}else if( ( iVmOp == PH7_OP_CAT_STORE || iVmOp == PH7_OP_ADD_STORE || iVmOp == PH7_OP_SUB_STORE
		         || iVmOp == PH7_OP_MUL_STORE || iVmOp == PH7_OP_DIV_STORE || iVmOp == PH7_OP_MOD_STORE
		         || iVmOp == PH7_OP_POW_STORE || iVmOp == PH7_OP_BAND_STORE || iVmOp == PH7_OP_BOR_STORE
		         || iVmOp == PH7_OP_BXOR_STORE || iVmOp == PH7_OP_SHL_STORE || iVmOp == PH7_OP_SHR_STORE )
		         && !bMoveLhs && GenStateNodeIsSimpleVar(pNode->pLeft)
		         && (pInstr = PH7_VmPeekInstr(pGen->pVm)) != 0
		         && ( pInstr->iOp == PH7_OP_LOAD_IDX
		           || (pInstr->iOp == PH7_OP_MEMBER && pNode->pRight && pNode->pRight->pOp
		             && pNode->pRight->pOp->iOp == EXPR_OP_ARROW) ) ){
			/* An ELEMENT's compound assignment (`$a[$k] .= $v`) reads a plain-variable
			 * value after the element, as the plain store does (see STORE_IDX): leave
			 * its load unread, unless it is the target's own base variable. */
			VmInstr *pVal = PH7_VmGetInstr(pGen->pVm,nLhsFirst);
			VmInstr *pBase = PH7_VmGetInstr(pGen->pVm,nLhsFirst + 1);
			if( pVal && pVal->iOp == PH7_OP_LOAD && pVal->iP1 == 1 && pVal->iP2 == 0 && pVal->p3
			 && SyStrncmp((const char *)pVal->p3,"this",sizeof("this")) != 0
			 && !(pBase && pBase->iOp == PH7_OP_LOAD && pBase->p3
			   && SyStrlen((const char *)pBase->p3) == SyStrlen((const char *)pVal->p3)
			   && SyStrncmp((const char *)pBase->p3,(const char *)pVal->p3,
			       SyStrlen((const char *)pVal->p3)) == 0) ){
				pVal->iP2 = 5;
			}
		}else if( iVmOp == PH7_OP_STORE_REF ){
			/* php records at COMPILE time whether the reference SOURCE was written
			 * as a CALL (ZEND_RETURNS_FUNCTION), so the bind can raise `Only
			 * variables should be assigned by reference` when the callee turns out
			 * not to return by reference. It is the direct call only: `$r =& f()`
			 * warns where `$r =& f()[0]` and `$r =& f()->p` are silent. The operands
			 * were swapped in parse.c, so the source is pLeft. */
			if( pNode->pLeft && pNode->pLeft->pOp
			 && pNode->pLeft->pOp->iOp == EXPR_OP_FUNC_CALL ){
				iP1 |= PH7_STOREREF_CALLSRC;
			}
			/* Peek first: a member LHS ($o->p =& $x, C::$s =& $x) keeps its
			 * OP_MEMBER in place (it resolves + stashes the target slot at
			 * runtime), unlike the variable/array shapes which fold their load
			 * away. Mirrors the normal member-store fold above (iP2 kept-MEMBER). */
			pInstr = PH7_VmPeekInstr(pGen->pVm);
			if( pInstr && pInstr->iOp == PH7_OP_MEMBER ){
				/* Tag the member as a reference target and flag STORE_REF (iP2=1)
				 * to take the member-rebind path in the VM. */
				pInstr->iP2 = PH7_MEMBER_REF_TARGET;
				iP2 = 1;
			}else{
				pInstr = PH7_VmPopInstr(pGen->pVm);
				if( pInstr ){
					if( pInstr->iOp == PH7_OP_LOAD_IDX ){
						/* Array insertion by reference [i.e: $pArray[] =& $some_var; ]
						 * We have to convert the STORE_REF instruction into STORE_IDX_REF
						 */
						iVmOp = PH7_OP_STORE_IDX_REF;
						iP1 = pInstr->iP1 | (iP1 & PH7_STOREREF_CALLSRC);
						iP2 = pInstr->iP2;
						p3  = pInstr->p3;
					}else{
						p3 = pInstr->p3;
					}
				}
			}
		}
	}
	if( iVmOp == PH7_OP_NEW && pNode->pLeft && pNode->pLeft->pOp == 0
		&& pNode->pLeft->xCode == PH7_CompileAnnonClass ){
		/* `new class {…}`: PH7_CompileAnnonClass already emitted the args, the
		 * class-name constant, and OP_NEW. Suppress this redundant OP_NEW. */
		iVmOp = 0;
	}
	if( bMoveLhs ){
		/* The left operand's load, lifted to here so it reads the variable AFTER the
		 * right operand ran -- php's compiled-variable read. Unconditional, and ahead
		 * of every branch below: the instruction was taken OUT of the stream, so there
		 * is no path this may be skipped on. */
		GenStateReEmitInstr(&(*pGen),&sMovedLhs);
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_SWAP,0,0,0,0);
	}
	if( iVmOp > 0 ){
		if( iVmOp == PH7_OP_INCR || iVmOp == PH7_OP_DECR ){
			if( pNode->iFlags & EXPR_NODE_PRE_INCR ){
				/* Pre-increment/decrement operator [i.e: ++$i,--$j ] */
				iP1 = 1;
			}
		}else if( iVmOp == PH7_OP_NEW && !bNewValueOperand ){
			/* Namespace-qualify the class name for NEW */ {
				VmInstr *pPeek = PH7_VmPeekInstr(pGen->pVm);
				VmInstr *pCallInstr = 0;
				if( pPeek && pPeek->iOp == PH7_OP_CALL ){
					VmCallArgMap *pNewMap = (VmCallArgMap *)pPeek->p3;
					pCallInstr = pPeek;
					/* The class-name push sits one instruction back only when this `new`
					 * takes no arguments; with an argument list the reorder puts the whole
					 * list (and its screen and rotation) in between, so the call node
					 * recorded where the push is. */
					pPeek = (pNewMap && pNewMap->nNewClassInstr > 0)
						? PH7_VmGetInstr(pGen->pVm,pNewMap->nNewClassInstr - 1)
						: PH7_VmPeekNextInstr(pGen->pVm);
				}
				/* `new (K)(…)`: the class part is a parenthesised value, the constant's,
				 * so its LOADC is neither a class-name literal nor namespace-qualified. */
				int bParenClass = pNode->pLeft && pNode->pLeft->pOp
					&& pNode->pLeft->pOp->iOp == EXPR_OP_FUNC_CALL
					&& pNode->pLeft->pLeft && pNode->pLeft->pLeft->pOp == 0
					&& (pNode->pLeft->pLeft->iFlags & EXPR_NODE_PARENS);
				if( pPeek && pPeek->iOp == PH7_OP_LOADC && !bParenClass ){
					int bAbsolute = (pPeek->iP1 & PH7_LOADC_ABSOLUTE) != 0;
					sxu32 nLitForClass;
					VmCallArgMap *pCallNsMap = pCallInstr ? (VmCallArgMap *)pCallInstr->p3 : 0;
					/* If the CALL handler qualified the name with FUNCTION
					 * imports, recover the original literal (recorded in the
					 * arg map — OP_CALL's iP2 is the hasSpread flag, and
					 * misreading it as a literal index made `new C(...$args)`
					 * fatal with "Class ' ' is not defined") and re-qualify
					 * with class imports. */
					if( pCallNsMap && pCallNsMap->nOrigNameLit > 0 ){
						nLitForClass = pCallNsMap->nOrigNameLit - 1;
					}else{
						nLitForClass = (sxu32)pPeek->iP2;
					}
					pPeek->iP1 = 0;
					if( !bAbsolute ){
						/* self/static/parent are resolved at runtime against the
						 * current class — never namespace-qualify them (else
						 * `new self` in namespace N becomes "N\self"). Mirrors the
						 * instanceof (IS_A) guard below. */
						int isSpecialNew = GenStateLitIsScopeKeyword(&(*pGen),nLitForClass);
						bScopeKw = isSpecialNew;
						if( isSpecialNew && GenStateScreenScopeKeyword(&(*pGen),nLitForClass,
								pNode->pStart->nLine) == SXERR_ABORT ){
							return SXERR_ABORT;
						}
						if( isSpecialNew && pCallNsMap && pCallNsMap->nNewClassInstr > 0 ){
							/* The screen pass (iP1 -1) resolves the class too. */
							VmInstr *pScreen = PH7_VmGetInstr(pGen->pVm,pCallNsMap->nNewClassInstr);
							if( pScreen && pScreen->iOp == PH7_OP_NEW && pScreen->iP1 == -1 ){
								pScreen->bDiscard = 1;
							}
						}
						if( isSpecialNew ){
							pPeek->iP2 = (sxi32)nLitForClass;
						}else{
							pPeek->iP2 = (sxi32)GenStateNsQualifyName(pGen,nLitForClass,&pGen->hUseImports,0);
						}
					}else{
						pPeek->iP2 = (sxi32)nLitForClass;
					}
				}
			}
			pInstr = PH7_VmPeekInstr(pGen->pVm);
			if( pInstr && pInstr->iOp == PH7_OP_CALL ){
				VmInstr *pPrev;
				int bPrevMember;
				pPrev = PH7_VmPeekNextInstr(pGen->pVm);
				/* "Was the callee a MEMBER access?" — which, once the reorder puts a
				 * rotation between the callee and its call, is the question the rotation
				 * already answers (a method callee is the two-slot one). */
				bPrevMember = pPrev && (pPrev->iOp == PH7_OP_ROT_CALLEE
					? (pPrev->iP2 & PH7_ROT_TWOSLOT) != 0
					/* …and only a METHOD member is one. A `new`'s class expression may
					 * BE a property read (`new $config->defType()`), which leaves an
					 * OP_MEMBER in PH7_MEMBER_READ mode with the class NAME on the
					 * stack -- the trailing OP_CALL is the constructor's and must be
					 * folded away like any other. Reading the opcode alone kept it, so
					 * the property's VALUE was then called as a function. */
					: (pPrev->iOp == PH7_OP_MEMBER && pPrev->iP2 == PH7_MEMBER_METHOD));
				if( !bPrevMember ){
					/* Pop the call instruction, preserve named-arg map and
					 * the hasSpread flag (OP_NEW consumes the spread
					 * accumulator exactly like OP_CALL would have). */
					iP1 = pInstr->iP1;
					iP2 = pInstr->iP2 & PH7_CALL_SPREAD;
					if( pInstr->p3 ){
						p3 = pInstr->p3; /* Transfer VmCallArgMap to NEW */
					}
					(void)PH7_VmPopInstr(pGen->pVm);
				}
			}
		}else if( iVmOp == PH7_OP_IS_A ){
			/* instanceof: right operand is a class name, not a constant.
			 * Namespace-qualify it, but skip self/static/parent and absolute refs.
			 * A parenthesised name is a constant: `$o instanceof (K)` takes the
			 * class K's value names. */
			pInstr = PH7_VmPeekInstr(pGen->pVm);
			if( pInstr && pInstr->iOp == PH7_OP_LOADC
			 && !(pNode->pRight && (pNode->pRight->iFlags & EXPR_NODE_PARENS)) ){
				int bAbsolute = (pInstr->iP1 & PH7_LOADC_ABSOLUTE) != 0;
				int isSpecialIs = GenStateLitIsScopeKeyword(&(*pGen),(sxu32)pInstr->iP2);
				if( isSpecialIs && GenStateScreenScopeKeyword(&(*pGen),(sxu32)pInstr->iP2,
						pNode->pRight && pNode->pRight->pStart ? pNode->pRight->pStart->nLine
						: pNode->pStart->nLine) == SXERR_ABORT ){
					return SXERR_ABORT;
				}
				/* OP_IS_A's iP1: the class operand is the written keyword, which is
				 * the only shape its handler resolves as one. */
				iP1 = isSpecialIs;
				pInstr->iP1 = 0;
				if( !isSpecialIs && !bAbsolute ){
					pInstr->iP2 = (sxi32)GenStateNsQualifyName(pGen,(sxu32)pInstr->iP2,&pGen->hUseImports,0);
				}
			}
		}else if( iVmOp == PH7_OP_MEMBER){
			/* Prevent constant expansion for member/property names.
			 * The right child (member name) was just compiled — its LOADC
			 * should not trigger constant lookup. (`C::{K}` reads the constant K
			 * itself: its value is the name.) */
			int bBraced = pNode->pOp->iOp == EXPR_OP_DC && pNode->pRight
				&& (pNode->pRight->iFlags & EXPR_NODE_BRACED);
			/* ...and any name written in braces is an expression whose VALUE is
			 * the name: `$o->{M}`, `$o->{M}()`, `C::{M}()` read the constant M */
			int bBracedExpr = pNode->pRight && pNode->pRight->pOp == 0 && pNode->pRight->pStart
				/* (the member operator always stands before the name's token) */
				&& (pNode->pRight->pStart[-1].nType & PH7_TK_OCB);
			pInstr = PH7_VmPeekInstr(pGen->pVm);
			if( pInstr && pInstr->iOp == PH7_OP_LOADC && !bBraced && !bBracedExpr ){
				pInstr->iP1 = 0;
			}
			if( bBraced ){
				/* `C::{$k}` (php 8.3): the computed name stays on the stack, the
				 * shape of `C::K`, and names a class constant -- one that must be a
				 * string (iP1 == 3, OP_MEMBER) */
				iP1 = 3;
			}else if( pNode->pOp->iOp == EXPR_OP_DC /* '::' */){
				/* Static member access,remember that */
				iP1 = 1;
				pInstr = PH7_VmPeekInstr(pGen->pVm);
				if( pInstr && pInstr->iOp == PH7_OP_PICK && pNode->pRight
				 && (pNode->pRight->iFlags & EXPR_NODE_STATIC_NAME) && pGen->nStoreKey > 0 ){
					iP1 = 2; /* a parked `${f()}` name, read back: the dynamic shape */
				}else if( pInstr && pInstr->iOp == PH7_OP_LOAD ){
					p3 = pInstr->p3;
					/* A `$`-form (`C::$s`, `C::$$x`, `C::${$e}`) is a STATIC PROPERTY
					 * access, never a constant. A LITERAL name folds into p3 (non-zero)
					 * and the exec side reads it there; a DYNAMIC name (`$$x`/`${$e}`)
					 * leaves p3==0 with the computed name on the stack — the SAME shape
					 * as a bareword constant `C::C`. Mark iP1=2 so exec still routes it
					 * to the property table (hAttr), not the constant table (hConst). */
					if( p3 == 0 ){
						iP1 = 2;
					}
					(void)PH7_VmPopInstr(pGen->pVm);
				}
			}
			/* Attribute access (iP2==0, not a method call which is iP2==1) in unset()/isset()/empty()
			 * context: tag the OP_MEMBER so the VM removes the property (unset) or suppresses the
			 * read-miss "Undefined class attribute" warning (isset/empty) — mirrors the same
			 * EXPR_FLAG_LOAD_IDX_* → LOAD_IDX iP2=5/4/6 mapping used for array subscripts above. */
			if( iP2 == PH7_MEMBER_READ ){
				if( iFlags & EXPR_FLAG_LOAD_IDX_UNSET ){
					iP2 = PH7_MEMBER_UNSET;
				}else if( iFlags & EXPR_FLAG_LOAD_IDX_ISSET ){
					iP2 = PH7_MEMBER_ISSET;
				}else if( iFlags & EXPR_FLAG_LOAD_IDX_EMPTY ){
					iP2 = PH7_MEMBER_EMPTY;
				}else if( iFlags & EXPR_FLAG_MEMBER_COALESCE ){
					iP2 = PH7_MEMBER_COALESCE;
				}else if( iFlags & EXPR_FLAG_MEMBER_WRITE ){
					/* Write-lvalue base ($o->arr[$k]=v, $o->p ??= v, $o->a->b=v): auto-create
					 * a missing prop. */
					iP2 = PH7_MEMBER_WRITE;
				}else if( iFlags & EXPR_FLAG_DEFER_ARG ){
					/* D1 commit 2: deferred by-ref/by-value property arg ($o->p). */
					iP2 = PH7_MEMBER_DEFPATH;
				}
			}
		}
		/* First-class callable: emit OP_LOAD_FCC to wrap the callee in a Closure instead of
		 * calling it. For a plain function the callee's OP_LOADC left its name on the stack
		 * (iP1=1). For a method/static callee the callee compiled to ... OP_MEMBER, which we
		 * DROP — the OP_MEMBER would dispatch and mangle the method name; popping it leaves
		 * [target, real-method-name] on the stack for OP_LOAD_FCC to bind (iP1=2). */
		if( bFcc ){
			iVmOp = PH7_OP_LOAD_FCC;
			/* php's global fallback applies to a first-class callable exactly as it does
			 * to the call it stands for: inside a namespace, `strlen(...)` is the global
			 * function when the current namespace has none. The callee's literal was
			 * namespace-qualified above and the arg map that records it is dropped here
			 * (an FCC has no arguments), so carry the one bit the resolution needs in the
			 * instruction itself — without it `strlen(...)` in a namespaced file was
			 * `Call to undefined function A\B\strlen()`, a fatal on ordinary php. */
			iP2 = (p3 && ((VmCallArgMap *)p3)->bIsNamespaced) ? 1 : 0;
			p3 = 0;
			pInstr = PH7_VmPeekInstr(pGen->pVm);
			if( pInstr && pInstr->iOp == PH7_OP_MEMBER && pInstr->iP2 == PH7_MEMBER_METHOD ){
				/* A static call with a DYNAMIC method name (`C::$m(...)`) folded that name
				 * into OP_MEMBER->p3 and left only [class] on the stack (the name's OP_LOAD
				 * was popped at the static-`::` codegen above). Re-load it so OP_LOAD_FCC
				 * sees the [target, method-name] pair the iP1=2 handler expects. */
				void *pMemberName = pInstr->p3;
				bScopeKw = pInstr->bDiscard; /* `self::m(...)`: the member's mark moves here */
				bFccInstance = (pInstr->iP1 == 0); /* `->`, not `::` */
				if( pInstr->iP1 == 1 && pMemberName == 0 && pInstr->bRefSrc == 1 ){
					/* A literal `X::__construct(...)`, marked above: the class's constructor
					 * (iP2==2), not a method lookup. The namespace bit is a plain callee's. */
					iP2 = 2;
				}
				(void)PH7_VmPopInstr(pGen->pVm);
				if( pMemberName ){
					PH7_VmEmitInstr(pGen->pVm, PH7_OP_LOAD, 0, 0, pMemberName, 0);
				}
				iP1 = 2;
			}else{
				/* Only a METHOD member is the callee's NAME. A parenthesised PROPERTY read
				 * (`($o->cb)(...)`, `(C::$cb)(...)`) is php's variable-invocation: the member
				 * op stays, its VALUE is the callable, and this is the iP1=1 wrap. Dropping it
				 * here read the property NAME as a method name and answered
				 * `Call to undefined method H::cb()` for a closure the object was holding —
				 * the CALL codegen above already made the distinction (it leaves the member a
				 * plain read for a parenthesised callee) and this branch undid it. */
				iP1 = 1;
			}
		}
		/* Tag CALL/NEW sites with the caller file's strict_types flag.
		 * This is the primary emit path for user-visible calls. */
		if( iVmOp == PH7_OP_CALL || iVmOp == PH7_OP_NEW ){
			p3 = GenStateAttachStrictFlag(pGen,p3);
		}
		/* Finally,emit the VM instruction associated with this operator */
		PH7_VmEmitInstr(pGen->pVm,iVmOp,iP1,iP2,p3,0);
		if( iVmOp == PH7_OP_CAT && pGen->nConstExpr > 0 && pNode->pOp
		 && pNode->pOp->iOp == EXPR_OP_DOT && nLhsFirst < PH7_VmInstrLength(pGen->pVm) ){
			/* In a CONSTANT EXPRESSION php folds a `.` whose two sides are both
			 * literal (zend_eval_const_expr) into the string it makes, under the
			 * precision in force at compile time: a parameter's `'a' . 0.1` is
			 * `a0.1` whenever the default is taken, and `'b' . 0.1 . K` keeps
			 * `'b0.1' . K`. A side that names a constant leaves the node alone. */
			ph7_value sCat;
			if( GenStateFoldOperand(pGen,nLhsFirst,0,&sCat) && (sCat.iFlags & MEMOBJ_STRING) ){
				ph7_value *pCat;
				sxu32 nCatIdx;
				pCat = PH7_ReserveConstObj(pGen->pVm,&nCatIdx);
				if( pCat == 0 ){
					PH7_MemObjRelease(&sCat);
					PH7_GenCompileError(&(*pGen),E_ERROR,1,"PH7 engine is running out of memory");
					return SXERR_ABORT;
				}
				PH7_MemObjInit(pGen->pVm,pCat);
				PH7_MemObjStore(&sCat,pCat);
				while( PH7_VmInstrLength(pGen->pVm) > nLhsFirst ){
					(void)PH7_VmPopInstr(pGen->pVm);
				}
				PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,(sxi32)nCatIdx,0,0);
			}
			PH7_MemObjRelease(&sCat);
		}
		if( (iVmOp == PH7_OP_MUL || iVmOp == PH7_OP_BAND || iVmOp == PH7_OP_BOR || iVmOp == PH7_OP_BXOR)
		 && iP2 == 0 && pNode->pLeft && pNode->pRight
		 && GenStateOperandRank(pGen,pNode->pLeft) < GenStateOperandRank(pGen,pNode->pRight) ){
			/* php's VM runs this one with its operands swapped (GenStateOperandRank) */
			PH7_VmPeekInstr(pGen->pVm)->iP2 = 1;
		}
		if( iVmOp == PH7_OP_LOAD_FCC && bFccInstance ){
			/* `$o->m(...)`: the receiver must be an object, whatever else it is
			 * (OP_LOAD_FCC reads bRefSrc 1) */
			VmInstr *pFcc = PH7_VmPeekInstr(pGen->pVm);
			if( pFcc ){
				pFcc->bRefSrc = 1;
			}
		}else if( iVmOp == PH7_OP_LOAD_FCC && iP1 == 2 && pGen->nConstExpr > 0 ){
			/* `const C = Foo::m(...)`: a static callable made in a constant
			 * expression, which php refuses to route through __callStatic
			 * (OP_LOAD_FCC reads bRefSrc 2) */
			VmInstr *pFcc = PH7_VmPeekInstr(pGen->pVm);
			if( pFcc ){
				pFcc->bRefSrc = 2;
			}
		}
		if( iVmOp == PH7_OP_MEMBER && iP1 == 0 && iP2 == PH7_MEMBER_WRITE
		 && (iFlags & EXPR_FLAG_RMW_LOAD) ){
			/* The container of a read-modify-write (`$o->arr['k'] .= 'x'`,
			 * `$o->a->n++`) is fetched RW: a name it creates warns first, as the
			 * modified property itself does (VmInstr::bRefSrc 3). */
			VmInstr *pMemb = PH7_VmPeekInstr(pGen->pVm);
			if( pMemb ){
				pMemb->bRefSrc = 3;
			}
		}
		if( bScopeKw && iVmOp != PH7_OP_IS_A ){
			PH7_VmPeekInstr(pGen->pVm)->bDiscard = 1;
		}
		if( iVmOp == PH7_OP_MEMBER && iP2 == PH7_MEMBER_READ && iP1 == 0
		 && (iFlags & EXPR_FLAG_LOAD_IDX_UNSET_BASE) && !(iFlags & EXPR_FLAG_MEMBER_REFSRC) ){
			/* A property under an unset()'s subscript (`unset($o->arr['x']->p)`): the
			 * same UNSET fetch as one it reaches through directly. */
			iFlags |= EXPR_FLAG_MEMBER_REFSRC|EXPR_FLAG_MEMBER_CONTAINER;
		}
		if( iVmOp == PH7_OP_MEMBER && iP2 == PH7_MEMBER_READ
		 && (iFlags & EXPR_FLAG_MEMBER_REFSRC) ){
			/* The reference SOURCE keeps its READ mode -- php hands back a copy for a
			 * handler-backed property, and dispatches __get for an overloaded one -- and
			 * carries the write-context marker beside it (see VmInstr::bRefSrc). */
			VmInstr *pRefSrc = PH7_VmPeekInstr(pGen->pVm);
			if( pRefSrc ){
				/* 3: the container of a read-modify-write warns before it creates;
				 * 4: any other container of a property write; 5: one an unset()
				 * reaches through */
				pRefSrc->bRefSrc = (iFlags & EXPR_FLAG_RMW_LOAD) ? 3
					: (iFlags & EXPR_FLAG_MEMBER_CONTAINER)
						? ((iFlags & EXPR_FLAG_LOAD_IDX_UNSET_BASE) ? 5 : 4) : 1;
			}
		}
		if( (iVmOp == PH7_OP_CALL || iVmOp == PH7_OP_NEW) && pNode->pStart ){
			/* A call's own line is where it BEGINS, not where its argument list
			 * closes. The emitter stamps every instruction with the token the
			 * generator is standing on, which for a call is the ')' -- so a call
			 * written across several lines went into the backtrace at its LAST one
			 * and php records its first. */
			VmInstr *pCallInstr = PH7_VmPeekInstr(pGen->pVm);
			if( pCallInstr ){
				pCallInstr->nLine = GenStateCallSiteLine(pNode,iVmOp);
				if( iVmOp == PH7_OP_CALL && pGen->nExprLine > pCallInstr->nLine
				 && GenStateCallStandsOnArgs(&(*pGen),pNode) ){
					pCallInstr->nLine = pGen->nExprLine;
				}
				if( iVmOp == PH7_OP_CALL && pNode->pLeft && pNode->pLeft->pOp == 0
				 && pNode->pLeft->pStart && (pNode->pLeft->pStart->nType & PH7_TK_KEYWORD)
				 && SX_PTR_TO_INT(pNode->pLeft->pStart->pUserData) == PH7_TKWRD_EVAL
				 && SySetUsed(&pNode->aNodeArgs) == 1 ){
					/* `eval` is no call to php: its node takes the line its OPERAND
					 * starts on, which is the site an eval()'d unit names */
					SyToken *pArgTok = GenStateNodeFirstToken(
						*(ph7_expr_node **)SySetBasePtr(&pNode->aNodeArgs));
					if( pArgTok ){
						/* (a heredoc's string starts on the line after its `<<<`) */
						pCallInstr->nLine = pArgTok->nLine
							+ ((pArgTok->nType & (PH7_TK_HEREDOC|PH7_TK_NOWDOC)) ? 1 : 0);
					}
				}
			}
		}
	}
	if( nParked > 0 && nPreParked == 0 ){
		/* The store consumed the value and the target and left the assignment's own
		 * result on top; the parked names are still under it. Lift the result over each
		 * one and drop it -- php's temporaries are freed at the same point. (A `??=`
		 * that parked them drops them itself, where its two outcomes meet.) */
		int nAt;
		for( nAt = 0 ; nAt < nParked ; ++nAt ){
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_SWAP,0,0,0,0);
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_POP,1,0,0,0);
		}
	}
	if( nJmpIdx > 0 ){
		/* Fix short-circuited jumps now the destination is resolved */
		pInstr = PH7_VmGetInstr(pGen->pVm,nJmpIdx);
		if( pInstr ){
			pInstr->iP2 = PH7_VmInstrLength(pGen->pVm);
		}
	}
	return rc;
}
/*
 * Emit a call's ARGUMENT LIST, and decide everything about it the OP_CALL then carries:
 * the count, the unpack flag, the named-argument / assert-source / argument-shape map.
 *
 * Split out of GenStateEmitExprCode because php resolves a callee BEFORE it evaluates
 * the arguments, so this now runs AFTER the callee sub-tree has been emitted (the one
 * exception is a `new`'s constructor list — see EXPR_FLAG_NEW_CALLEE). It is otherwise
 * the same code, and reads only the node: nothing here inspects the instructions the
 * callee left behind.
 *
 * pArgs->p3 may arrive non-NULL — the callee's own namespace qualification builds the
 * VmCallArgMap first now — and every allocation site below reuses it.
 */
/*
 * Does the member chain of the first-class callable whose callee is pNode go
 * through a nullsafe `?->`? php asks a METHOD's object only: a static callee
 * (`$a?->b::f(...)`) is no short-circuited chain, and a class constant ends one
 * (`$a?->b::C->g(...)`); a static call or a static property inside it does not
 * (`$a?->b::f()->g(...)`, `$a?->b::$c->f(...)`).
 */
static int GenStateChainHasNullsafe(ph7_expr_node *pNode)
{
	int bInCall = 0;   /* pNode is the callee of the call node just walked */
	if( pNode && pNode->pOp && pNode->pOp->iOp == EXPR_OP_DC ){
		return 0;
	}
	while( pNode && pNode->pOp ){
		if( pNode->pOp->iOp == EXPR_OP_NULLSAFE_ARROW ){
			return 1;
		}
		if( pNode->pOp->iOp != EXPR_OP_ARROW && pNode->pOp->iOp != EXPR_OP_DC
		 && pNode->pOp->iOp != EXPR_OP_FUNC_CALL && pNode->pOp->iOp != EXPR_OP_SUBSCRIPT ){
			return 0;
		}
		if( pNode->pOp->iOp == EXPR_OP_DC && !bInCall
		 && !(pNode->pRight && pNode->pRight->pOp == 0 && pNode->pRight->xCode == PH7_CompileVariable) ){
			return 0;   /* a class constant */
		}
		bInCall = pNode->pOp->iOp == EXPR_OP_FUNC_CALL;
		pNode = pNode->pLeft;
	}
	return 0;
}
static int GenStateArgChainAppends(ph7_expr_node *pArg)
{
	/* `$a[]`, `$a->b[]`, `$a[][0]`, `$a[]->p`: a `[]` anywhere on the chain the
	 * argument fetch walks */
	while( pArg && pArg->pOp && (pArg->pOp->iOp == EXPR_OP_SUBSCRIPT || pArg->pOp->iOp == EXPR_OP_ARROW) ){
		if( pArg->pOp->iOp == EXPR_OP_SUBSCRIPT && SySetUsed(&pArg->aNodeArgs) == 0 ){
			return 1;
		}
		pArg = pArg->pLeft;
	}
	return 0;
}
/* The position of the formal parameter a named argument names, or -1 (php's
 * parameter names are case-sensitive). A name only a variadic collects is -1 too. */
static int GenStateFormalByName(ph7_vm_func *pFunc,const SyString *pName)
{
	ph7_vm_func_arg *aArg = (ph7_vm_func_arg *)SySetBasePtr(&pFunc->aArgs);
	sxu32 k;
	for( k = 0 ; k < SySetUsed(&pFunc->aArgs) ; ++k ){
		if( (aArg[k].iFlags & VM_FUNC_ARG_VARIADIC) == 0 && aArg[k].sName.nByte == pName->nByte
		 && SyMemcmp(aArg[k].sName.zString,pName->zString,pName->nByte) == 0 ){
			return (int)k;
		}
	}
	return -1;
}
/*
 * How does php compile argument n of this call? It knows the callee while the call
 * compiles when it is an internal function, or one declared unconditionally earlier
 * on, named so that no namespace fallback stands between (global code, or a fully
 * qualified name). Answers 1 for a by-value parameter (`f($a[])` is then its compile
 * fatal), 2 for a by-reference one (`f([0][0])` is), and 0 whenever the callee is not
 * known yet: that call is php's runtime Error instead.
 */
static int GenStateCallArgKnownMode(ph7_gen_state *pGen,ph7_expr_node *pCall,int n,const SyString *pArgName)
{
	SyString sName;
	SyHashEntry *pEntry;
	SyToken *pFirst = pCall->pLeft ? pCall->pLeft->pStart : 0;
	const char *zSig;
	char zLow[64];
	sxu32 k;
	int iParam,iDepth;
	char zQual[256];
	ph7_vm_func *pKnown = 0;
	if( pCall->pLeft && pCall->pLeft->pOp && pCall->pLeft->pOp->iOp == EXPR_OP_DC ){
		/* `C::m(...)`: php knows a static callee's method when the class is one it
		 * BOUND while compiling (an early-bound declaration earlier in the file, see
		 * PH7_CLASS_EARLY_BOUND), or the class being compiled (`self::m()`), and the
		 * method is declared by then and callable from here. */
		ph7_expr_node *pCls = pCall->pLeft->pLeft, *pMeth = pCall->pLeft->pRight;
		ph7_class *pClass = 0;
		ph7_class_method *pMethod;
		if( pCls == 0 || pCls->pOp != 0 || pCls->pStart == 0 || pMeth == 0 || pMeth->pOp != 0
		 || pMeth->pStart == 0 || pMeth->pEnd != &pMeth->pStart[1]
		 || (pMeth->pStart->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0
		 || (pMeth->pStart > pCall->pLeft->pStart && (pMeth->pStart[-1].nType & PH7_TK_OCB)) ){
			return 0;
		}
		if( (pCls->pStart->nType & PH7_TK_KEYWORD)
		 && SX_PTR_TO_INT(pCls->pStart->pUserData) == PH7_TKWRD_SELF ){
			if( pCls->pEnd == &pCls->pStart[1] && pGen->pCurClass
			 && (pGen->pCurClass->iFlags & PH7_CLASS_TRAIT) == 0 ){
				pClass = pGen->pCurClass;
			}
		}else{
			SyToken *p = pCls->pStart;
			sxu32 nQual = 0;
			int bAbs = (p->nType & PH7_TK_NSSEP) != 0, bName = 1;
			if( bAbs ){
				p++;
			}else if( SyHashGet(&pGen->hUseImports,(const void *)p->sData.zString,p->sData.nByte) ){
				return 0;   /* (a name an import resolves: left to run time) */
			}else if( SyBlobLength(&pGen->sNamespace) > 0 ){
				/* a class name has no global fallback: it IS the namespace's */
				nQual = SyBlobLength(&pGen->sNamespace);
				if( nQual + 1 >= sizeof(zQual) ){
					return 0;
				}
				SyMemcpy(SyBlobData(&pGen->sNamespace),zQual,nQual);
				zQual[nQual++] = '\\';
			}
			for( ; p < pCls->pEnd ; ++p ){
				if( bName && (p->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) && nQual + p->sData.nByte < sizeof(zQual) ){
					SyMemcpy(p->sData.zString,&zQual[nQual],p->sData.nByte);
					nQual += p->sData.nByte;
					bName = 0;
				}else if( !bName && (p->nType & PH7_TK_NSSEP) && nQual + 1 < sizeof(zQual) ){
					zQual[nQual++] = '\\';
					bName = 1;
				}else{
					return 0;
				}
			}
			if( bName || nQual == 0 ){
				return 0;
			}
			/* a class php already bound: its compiler never runs an autoloader */
			pClass = PH7_VmLookupClass(pGen->pVm,zQual,nQual);
			if( pClass && (pClass->iFlags & PH7_CLASS_EARLY_BOUND) == 0 ){
				pClass = 0;
			}
		}
		if( pClass == 0 ){
			return 0;
		}
		pMethod = PH7_ClassExtractMethod(pClass,pMeth->pStart->sData.zString,pMeth->pStart->sData.nByte);
		if( pMethod == 0 || (pMethod->sFunc.iFlags & VM_FUNC_NATIVE)
		 || (pMethod->iProtection != PH7_CLASS_PROT_PUBLIC && pClass != pGen->pCurClass) ){
			return 0;
		}
		pKnown = &pMethod->sFunc;
	}
	if( pKnown ){
		ph7_vm_func_arg *aArg = (ph7_vm_func_arg *)SySetBasePtr(&pKnown->aArgs);
		sxu32 nArg = SySetUsed(&pKnown->aArgs);
		if( pArgName && pArgName->nByte > 0 ){
			n = GenStateFormalByName(pKnown,pArgName);
			if( n < 0 ){
				return 0;
			}
		}
		if( (sxu32)n < nArg ){
			return (aArg[n].iFlags & VM_FUNC_ARG_BY_REF) ? 2 : 1;
		}
		if( nArg > 0 && (aArg[nArg - 1].iFlags & VM_FUNC_ARG_VARIADIC) ){
			return (aArg[nArg - 1].iFlags & VM_FUNC_ARG_BY_REF) ? 2 : 1;
		}
		return 1;
	}
	GenStateCallBuiltinName(pCall->pLeft,&sName);
	if( sName.nByte == 0 && pFirst && (pFirst->nType & PH7_TK_NSSEP) && pCall->pLeft->pEnd ){
		/* `\N\test($a[])`: a fully qualified name of several segments names one
		 * user function and no fallback, so php knows it as well once it is
		 * declared earlier on (no internal function lives in a namespace) */
		SyToken *p = &pFirst[1];
		sxu32 nQual = 0;
		int bName = 1;
		for( ; p < pCall->pLeft->pEnd ; ++p ){
			if( bName && (p->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) && nQual + p->sData.nByte < sizeof(zQual) ){
				SyMemcpy(p->sData.zString,&zQual[nQual],p->sData.nByte);
				nQual += p->sData.nByte;
				bName = 0;
			}else if( !bName && (p->nType & PH7_TK_NSSEP) && nQual + 1 < sizeof(zQual) ){
				zQual[nQual++] = '\\';
				bName = 1;
			}else{
				return 0;
			}
		}
		if( bName || nQual == 0 ){
			return 0;
		}
		pEntry = SyHashGet(&pGen->pVm->hFunction,(const void *)zQual,nQual);
		if( pEntry == 0 ){
			return 0;
		}
		sName.zString = zQual;
		sName.nByte = nQual;
	}
	if( sName.nByte == 0 || sName.nByte >= sizeof(zLow) ){
		return 0;
	}
	if( SyBlobLength(&pGen->sNamespace) > 0 && (pFirst == 0 || (pFirst->nType & PH7_TK_NSSEP) == 0) ){
		return 0;
	}
	pEntry = SyHashGet(&pGen->pVm->hFunction,(const void *)sName.zString,sName.nByte);
	if( pEntry ){
		ph7_vm_func *pFunc = (ph7_vm_func *)pEntry->pUserData;
		ph7_vm_func_arg *aArg;
		sxu32 nArg;
		if( (pFunc->iFlags & VM_FUNC_BOUND) == 0 || pFunc->pNextName ){
			return 0;
		}
		aArg = (ph7_vm_func_arg *)SySetBasePtr(&pFunc->aArgs);
		nArg = SySetUsed(&pFunc->aArgs);
		if( pArgName && pArgName->nByte > 0 ){
			n = GenStateFormalByName(pFunc,pArgName);
			if( n < 0 ){
				return 0;
			}
		}
		if( (sxu32)n < nArg ){
			return (aArg[n].iFlags & VM_FUNC_ARG_BY_REF) ? 2 : 1;
		}
		if( nArg > 0 && (aArg[nArg - 1].iFlags & VM_FUNC_ARG_VARIADIC) ){
			return (aArg[nArg - 1].iFlags & VM_FUNC_ARG_BY_REF) ? 2 : 1;
		}
		return 1; /* past the list: passed by value */
	}
	for( k = 0 ; k < sName.nByte ; k++ ){
		zLow[k] = (char)SyToLower(sName.zString[k]);
	}
	zSig = PH7_VmBuiltinSigLookup(zLow,sName.nByte,0);
	if( zSig == 0 ){
		return 0;
	}
	/* the n-th parameter of the signature text (the last, when it is variadic) */
	iParam = 0;
	iDepth = 0;
	for( ;; ){
		const char *zStart = zSig;
		int bRef = 0,bVariadic = 0;
		char cQuote = 0;
		while( *zSig ){
			if( cQuote ){
				if( *zSig == '\\' && zSig[1] ){
					zSig++;
				}else if( *zSig == cQuote ){
					cQuote = 0;
				}
			}else if( *zSig == '"' || *zSig == '\'' ){
				cQuote = *zSig;
			}else if( *zSig == '[' || *zSig == '(' ){
				iDepth++;
			}else if( *zSig == ']' || *zSig == ')' ){
				iDepth--;
			}else if( *zSig == ',' && iDepth == 0 ){
				break;
			}else if( *zSig == '&' && iDepth == 0 ){
				bRef = 1;
			}else if( *zSig == '.' && zSig[1] == '.' && zSig[2] == '.' && iDepth == 0 ){
				bVariadic = 1;
			}
			zSig++;
		}
		if( zSig == zStart && *zSig == 0 ){
			return pArgName && pArgName->nByte > 0 ? 0 : 1; /* no parameter at all */
		}
		if( pArgName && pArgName->nByte > 0 ){
			/* a named argument: the parameter whose `$name` it is (one only a
			 * variadic would collect is left to run time) */
			const char *z;
			for( z = zStart ; z + pArgName->nByte < zSig ; ++z ){
				if( *z == '$' && SyMemcmp(&z[1],pArgName->zString,pArgName->nByte) == 0
				 && !SyisAlphaNum((unsigned char)z[1 + pArgName->nByte]) && z[1 + pArgName->nByte] != '_' ){
					return bVariadic ? 0 : (bRef ? 2 : 1);
				}
			}
		}else if( iParam == n || bVariadic ){
			return bRef ? 2 : 1;
		}
		if( *zSig == 0 ){
			return pArgName && pArgName->nByte > 0 ? 0 : 1; /* past the list: passed by value */
		}
		zSig++;
		iParam++;
	}
}
static sxi32 GenStateEmitCallArgs(
	ph7_gen_state *pGen,  /* Code generator state */
	ph7_expr_node *pNode, /* The call node */
	sxi32 iFlags,         /* Control flags of the call site */
	GenCallArgs *pArgs    /* OUT: what the OP_CALL needs */
	)
{
	void *p3 = pArgs->p3;
	sxi32 iP1 = 0;
	sxu32 iP2 = 0;
	int bFcc = 0;
	sxi32 rc;
	ph7_expr_node **apNode;
	int hasSpread = 0;
	int hasNamed = 0;
	sxu32 byRefMask = 0;
	sxi32 nArgs;
	sxi32 n;
	int bAnySpread = 0;
	sxi32 nLastRunner = 0;
	int bConstruct = 0; /* the callee is a language construct's keyword -- PH7_CALL_CONSTRUCT */
	sxu32 aNamedSend[16]; /* the PH7_OP_NAMED_SEND screens emitted, patched with the map below */
	sxu32 nNamedSend = 0;
	sxu32 aReadSend[16];  /* the positional reads emitted, patched with whichever map the call ends with */
	sxu32 nReadSend = 0;
	int bFramelessSite = 0; /* php would compile this call as a frameless instruction */
	const char *zOrderBad = 0; /* the first argument the order rules refuse, and which */
	sxi32 nOrderBad = -1;
	int bAssertDesc = 0;  /* assert(): the rendered source was appended as the description */
	/* Recurse and generate bytecodes for function arguments */
	apNode = (ph7_expr_node **)SySetBasePtr(&pNode->aNodeArgs);
	nArgs = (sxi32)SySetUsed(&pNode->aNodeArgs);
	/* First-class callable `f(...)`: the sole argument is the lone-ellipsis marker.
	 * Emit no arguments; the callee (pNode->pLeft) is still compiled below, then we
	 * emit OP_LOAD_FCC instead of OP_CALL to wrap it in a Closure. */
	if( nArgs == 1 && apNode[0] && (apNode[0]->iFlags & EXPR_NODE_FCC) ){
		bFcc = 1;
		nArgs = 0;
		if( GenStateChainHasNullsafe(pNode->pLeft) ){
			/* `$o?->m(...)`: php's compile refusal -- a nullsafe chain cannot end
			 * in a Closure creation */
			rc = PH7_GenCompileError(&(*pGen),E_ERROR,pNode->pStart->nLine,
				"Cannot combine nullsafe operator with Closure creation");
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
	}
	/* Validate argument order like php: no positional argument after a
	 * named one OR after unpacking, and `name: ...$x` is a parse error. php
	 * makes the order rules as it compiles each argument, so the first one
	 * refused is only RECORDED here and raised when the loop below reaches it:
	 * a compile fatal in an earlier argument (`f(yield 1, b: 2, ...$c)`) is
	 * php's answer. */
	{
		int seenNamed = 0;
		int seenSpread = 0;
		for( n = 0; n < nArgs; ++n ){
			const char *zBad = 0;
			if( apNode[n]->iFlags & EXPR_NODE_SPREAD ){
				bAnySpread = 1;
				seenSpread = 1;
				if( apNode[n]->iFlags & EXPR_NODE_NAMED_ARG ){
					rc = PH7_GenCompileError(&(*pGen),E_PARSE,apNode[n]->pStart->nLine,
						"syntax error, unexpected token \"...\"");
					return SXERR_SYNTAX;
				}
				if( seenNamed ){
					/* The mirror of the positional-after-named rule: php refuses the
					 * UNPACK too, and at compile time. Without it `f(x: 1, ...$a)` ran
					 * and reported whatever the runtime binder made of the flattened
					 * list -- a different sentence, raised too late, on a program php
					 * never starts. */
					zBad = "Cannot use argument unpacking after named arguments";
				}
			}else if( apNode[n]->iFlags & EXPR_NODE_NAMED_ARG ){
				seenNamed = 1;
				hasNamed = 1;
			}else if( seenNamed ){
				zBad = "Cannot use positional argument after named argument";
			}else if( seenSpread ){
				zBad = "Cannot use positional argument after argument unpacking";
			}
			if( zBad && zOrderBad == 0 ){
				zOrderBad = zBad;
				nOrderBad = n;
			}
		}
	}
	/* An argument is php's plain read (or a reference to bind), whatever context
	 * the CALL sits in: the quiet lookup of `f($r) ?? d` and of `isset(f($r)->p)`
	 * is the call's answer's, and never reached `$r` -- which, by reference,
	 * stayed undefined. (isset()/empty() add their own context back below.) */
	iFlags &= GEN_ACCESS_NAME_MASK;
	/* Read-only load */
	iFlags |= EXPR_FLAG_RDONLY_LOAD;
	/* Route subscript-argument LOAD_IDX through a special iP2 code
	 * for the language constructs `isset` and `empty` so ArrayAccess
	 * objects dispatch to the right method (offsetExists for both;
	 * empty also needs offsetGet to evaluate emptiness on hits). */
	if( pNode->pLeft && pNode->pLeft->pStart ){
		SyString *pCallName = &pNode->pLeft->pStart->sData;
		int bIsset = pCallName->nByte == 5
			&& SyStrnicmp(pCallName->zString,"isset",5) == 0;
		int bEmpty = pCallName->nByte == 5
			&& SyStrnicmp(pCallName->zString,"empty",5) == 0;
		/* `isset`, `empty` and `eval` reach the VM as a call to a host function of
		 * their own name, and php has no such function -- so the SITE has to say that
		 * the engine, not the program, spelled it (PH7_CALL_CONSTRUCT). */
		bConstruct = GenStateCalleeIsConstruct(pNode->pLeft);
		/* isset()/empty() are language CONSTRUCTS, not functions: php parses
		 * their argument list in the grammar and a missing operand is a parse
		 * error on the ')'. They compile through this ordinary call loop, which
		 * never checked arity, so `empty()` quietly evaluated to true and
		 * `isset()` to false. (empty() also takes exactly one operand in php,
		 * unlike isset(), which is variadic.) */
		if( (bIsset || bEmpty) && nArgs < 1 ){
			/* php names the ')' itself as the unexpected token, so point at the
			 * node's last token rather than pGen->pIn (which has already moved
			 * past the call to the statement's ';'). */
			SyToken *pTok = pNode->pEnd;
			if( pTok && pTok > pNode->pStart && (pTok->nType & PH7_TK_RPAREN) == 0 ){
				pTok--;
			}
			PH7_GenSyntaxError(&(*pGen),pTok,0);
			return SXERR_ABORT;
		}
		if( bIsset && GenStateCalleeIsIsset(pNode->pLeft) ){
			for( n = 0; n < nArgs; ++n ){
				if( !GenStateNodeIsIssetOperand(apNode[n]) ){
					rc = PH7_GenCompileError(&(*pGen),E_ERROR,GenStateNodeAstLine(apNode[n]),
						"Cannot use isset() on the result of an expression"
						" (you can use \"null !== expression\" instead)");
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
			}
		}
		if( bIsset ){
			iFlags |= EXPR_FLAG_LOAD_IDX_ISSET;
		}else if( bEmpty ){
			iFlags |= EXPR_FLAG_LOAD_IDX_EMPTY;
		}
		/* Auto-vivify by-reference out-params of known builtins so an
		 * undefined variable argument (e.g. preg_match($p,$s,$m) with
		 * $m never assigned) gets a real memobj slot for the builtin to
		 * write back through. Skipped when spread/named args are present:
		 * the compile-time positional index no longer maps to the
		 * runtime apArg[] slot (and spread elements can't be by-ref). */
		if( !bAnySpread && !hasNamed ){
			SyString sBuiltin;
			GenStateCallBuiltinName(pNode->pLeft, &sBuiltin);
			byRefMask = GenStateByRefBuiltinMask(&sBuiltin);
		}
	}
	/* The last argument position AFTER which nothing in this list can run code.
	 * Every by-value argument before it is pushed as a view of somebody's bytes and
	 * has to be given its own copy (PH7_OP_SNAPSHOT); at or after it, nothing between
	 * the push and the call can write, so the view is exactly php's answer and costs
	 * nothing. A list whose arguments are all plain variables and literals -- which is
	 * most of them -- leaves this at 0 and emits nothing. */
	nLastRunner = 0;
	for( n = nArgs - 1 ; n >= 0 ; --n ){
		if( GenStateArgRunsCode(apNode[n]) ){
			nLastRunner = n;
			break;
		}
	}
	/* php compiles a direct call to one of its FRAMELESS builtins, at a listed arity, as
	 * one instruction that reads a plain `$var` operand itself -- at the call, after every
	 * other argument has run: `max($u, s())` runs s() first. So does a call it SPECIALIZES
	 * into an opcode (`array_key_exists`, a `sprintf` it rewrites), though only where the
	 * name cannot be a namespace's own. The positional read below leaves such an operand
	 * to the call, and is told so in case the name turns out to be a function of the
	 * namespace's own, which php calls the ordinary way. */
	if( !hasNamed && !bAnySpread && !pArgs->bNewCallee ){
		SyString sFrameless;
		GenStateCallBuiltinName(pNode->pLeft,&sFrameless);
		bFramelessSite = sFrameless.nByte > 0 && PH7_VmFramelessArity(&sFrameless,(int)nArgs);
		if( !bFramelessSite && !bConstruct && (p3 == 0 || !((VmCallArgMap *)p3)->bIsNamespaced)
		 && GenStateCallIsSpecialized(&(*pGen),pNode,&sFrameless) ){
			bFramelessSite = 1;
		}
	}
	for( n = 0 ; n < nArgs ; ++n ){
		sxu32 nArgNsBase = SySetUsed(&pGen->aNullsafeJmp);
		sxi32 iArgFlags = iFlags & ~(EXPR_FLAG_LOAD_IDX_STORE|EXPR_FLAG_MEMBER_WRITE
			|EXPR_FLAG_MEMBER_REFSRC);
		if( zOrderBad && n == nOrderBad ){
			/* the argument the order rules refused, now that the ones before it compiled */
			rc = PH7_GenCompileError(&(*pGen),E_ERROR,apNode[n]->pStart->nLine,"%s",zOrderBad);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( !bAnySpread && GenStateArgChainAppends(apNode[n])
		 && (iFlags & (EXPR_FLAG_LOAD_IDX_ISSET|EXPR_FLAG_LOAD_IDX_EMPTY|EXPR_FLAG_LOAD_IDX_UNSET)) == 0
		 && GenStateCallArgKnownMode(&(*pGen),pNode,(int)n,&apNode[n]->sArgName) == 1 ){
			/* `f($a[])` for a callee php already knows, by value there: the
			 * argument compiles as a read, which `[]` cannot be */
			rc = PH7_GenCompileError(&(*pGen),E_ERROR,
				apNode[n]->pStart ? apNode[n]->pStart->nLine : 0,"Cannot use [] for reading");
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( !bAnySpread && GenStateArgIsTempDim(&(*pGen),apNode[n])
		 && (iFlags & (EXPR_FLAG_LOAD_IDX_ISSET|EXPR_FLAG_LOAD_IDX_EMPTY|EXPR_FLAG_LOAD_IDX_UNSET)) == 0
		 && GenStateCallArgKnownMode(&(*pGen),pNode,(int)n,&apNode[n]->sArgName) == 2 ){
			/* `f([0][0])`, `sort([3, 1][0])`: by reference to a callee php already
			 * knows, the argument compiles as a WRITE fetch of an element of a
			 * temporary -- its compile fatal (the run-time screen answers the
			 * calls it does not know: VmCallArgMap.nTempDimMask) */
			rc = PH7_GenCompileError(&(*pGen),E_ERROR,
				apNode[n]->pStart ? apNode[n]->pStart->nLine : 0,
				"Cannot use temporary expression in write context");
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		/* For a by-ref argument position, drop the read-only flag so the
		 * variable is created if absent (PH7_OP_LOAD iP1=0 => bCreate), and
		 * set write-context so a subscript target (preg_match($p,$s,$a['k']))
		 * auto-vivifies its element and exposes a writable memobj slot for the
		 * builtin to write back through. A plain $var target is unaffected
		 * (iP1=0 either way).
		 *
		 * A PROPERTY target is the one shape this eager path cannot express, so it
		 * is left to the deferred one below: what php's `FETCH_OBJ_W` does to
		 * `$o->p` is not what an ASSIGNMENT does to it — a missing property is
		 * CREATED, an overloaded one takes `Indirect modification of overloaded
		 * property` and is passed by VALUE (rather than reaching `__set`), and a
		 * non-object base is the catchable `Attempt to modify property`. The
		 * deferred resolver already encodes all of that (VmBindPropByRef) and
		 * already reads a host function's by-ref mask, so routing the property
		 * shapes through it is what makes `preg_match($p, $s, $this->matches)` —
		 * the ordinary spelling — write anything at all. */
		if( n < 31 && (byRefMask & (1u<<n))
		 && !GenStateArgHasPropertyStep(apNode[n]) ){
			iArgFlags &= ~EXPR_FLAG_RDONLY_LOAD;
			iArgFlags |= EXPR_FLAG_LOAD_IDX_STORE;
		}
		/* D1: a plain `$var` argument may bind to a by-ref parameter whose signature
		 * is unknown at compile time (forward reference, dynamic call, or method
		 * dispatch — e.g. PHPUnit's `willReturnReference($undef)`). We used to clear
		 * the read-only flag here so an undefined variable vivified a real slot the
		 * by-ref write-back could reach — but that also invented the variable as NULL
		 * in the caller when the parameter turned out by-VALUE, and suppressed php's
		 * `Undefined variable $x` warning. Instead mark it DEFERRED: OP_LOAD leaves an
		 * undefined variable uncreated and carries a lazy-lvalue marker, and OP_CALL
		 * materializes it ONLY for a by-ref parameter once the callee is resolved
		 * (VmResolveDeferredArgs). Excludes isset()/empty()/unset(), which compile
		 * through this same call loop but must NEVER create their operand, and
		 * spread args (whose elements have no positional index of their own). A NAMED
		 * arg defers too: it binds to the formal its NAME picks, which the resolver
		 * looks up through the call's own argument map — excluding it left
		 * `r(x: $a['new'])` warning `Undefined array key` and passing NULL where php
		 * creates the element for the by-ref parameter `$x`.
		 *
		 * D1 commit 2: the same reasoning extends to an array-element ($a["k"]) or
		 * property ($o->p) argument — a by-ref user-function parameter must vivify the
		 * element/property, a by-value one must warn and NOT vivify. Those nodes carry a
		 * subscript/arrow operator (pOp != 0). The DEFER flag rides down to the base LOAD
		 * (undefined base auto-defers via commit 1) and to the LOAD_IDX/MEMBER, which
		 * record the lvalue path on a lookup miss. Static `::` and nullsafe `?->` stay
		 * eager. */
		if( (iFlags & (EXPR_FLAG_LOAD_IDX_ISSET|EXPR_FLAG_LOAD_IDX_EMPTY|EXPR_FLAG_LOAD_IDX_UNSET
		               |EXPR_FLAG_MEMBER_COALESCE)) == 0
		 && (iArgFlags & EXPR_FLAG_RDONLY_LOAD) /* not a known builtin by-ref slot (kept eager above) */
		 && (apNode[n]->iFlags & EXPR_NODE_SPREAD) == 0
		 && ( (apNode[n]->pOp == 0 && apNode[n]->xCode == PH7_CompileVariable)
		   || (apNode[n]->pOp != 0 && (apNode[n]->pOp->iOp == EXPR_OP_SUBSCRIPT
		                            || apNode[n]->pOp->iOp == EXPR_OP_ARROW)) ) ){
			iArgFlags |= EXPR_FLAG_DEFER_ARG;
		}
		rc = GenStateEmitExprCode(&(*pGen),apNode[n],iArgFlags);
		if( rc != SXRET_OK ){
			return rc;
		}
		/* Each argument is an independent nullsafe scope. */
		GenStatePatchNullsafeJumps(pGen, nArgNsBase);
		if( bFramelessSite && n < nLastRunner && (iArgFlags & EXPR_FLAG_DEFER_ARG)
		 && apNode[n]->pOp == 0 ){
			/* The frameless instruction reads a DEFINED `$var` at the call too: in
			 * `max($x, h())` a write h() makes to $x is what max() sees. So the load
			 * leaves the slot unread whether or not the variable exists (OP_LOAD
			 * iP2 = 5), and the call reads it. */
			VmInstr *pLoad = PH7_VmPeekInstr(pGen->pVm);
			if( pLoad && pLoad->iOp == PH7_OP_LOAD && pLoad->iP2 == 3 && pLoad->p3
			 && SyStrncmp((const char *)pLoad->p3,"this",sizeof("this")) != 0 ){
				pLoad->iP2 = 5;
			}
		}
		if( n < nLastRunner && (iArgFlags & EXPR_FLAG_DEFER_ARG) && !bConstruct
		 && (apNode[n]->iFlags & EXPR_NODE_NAMED_ARG) == 0
		 && nReadSend < sizeof(aReadSend)/sizeof(aReadSend[0]) ){
			/* php reads a deferred operand at its own SEND, against the formal it binds
			 * to, so `f($u, s())` warns `Undefined variable $u` before s() runs -- and a
			 * by-reference formal creates the variable before s() can see it. A NAMED
			 * one is read by its own screen below, once its name has passed. The map is
			 * attached once the list is complete: a named argument REPLACES the one the
			 * callee's qualification built, and frees it. Past the patch table's room the
			 * operand is simply left to the call, as it was. */
			aReadSend[nReadSend++] = PH7_VmInstrLength(pGen->pVm);
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_NAMED_SEND,n,PH7_ROT_READ|PH7_ROT_POSITIONAL
				| (pArgs->bNewCallee ? PH7_ROT_NEW : 0)
				| ((bFramelessSite && apNode[n]->pOp == 0) ? PH7_ROT_FRAMELESS : 0),0,0);
		}
		if( n < nLastRunner && (apNode[n]->iFlags & EXPR_NODE_SPREAD) == 0 ){
			/* Something later in this list can write to whatever this argument was
			 * loaded from, so take the bytes now. A spread argument is an array,
			 * which is reference-counted rather than aliased, and is skipped. */
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_SNAPSHOT,0,0,0,0);
		}
		if( (apNode[n]->iFlags & EXPR_NODE_NAMED_ARG) && !bConstruct
		 && nNamedSend < sizeof(aNamedSend)/sizeof(aNamedSend[0]) ){
			/* php resolves a NAME at the send of its argument: `f(zz: $u, b: g())` is
			 * `Unknown named parameter $zz` without reading `$u` or running `g()`. The
			 * screen runs after this argument's own expression (a subscript or a call in
			 * it has already run in php too) and is handed the call's map once the list
			 * is complete. A plain `$var` operand is a deferred load here, so its
			 * `Undefined variable` is still unspoken when the screen throws. A `new`'s
			 * list asks the constructor of the class its screen pass left below. */
			aNamedSend[nNamedSend++] = PH7_VmInstrLength(pGen->pVm);
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_NAMED_SEND,n,(bAnySpread ? PH7_ROT_SPREAD : 0)
				| (pArgs->bNewCallee ? PH7_ROT_NEW : 0)
				| ((n < nLastRunner && (iArgFlags & EXPR_FLAG_DEFER_ARG)) ? PH7_ROT_READ : 0),0,0);
		}
		if( apNode[n]->iFlags & EXPR_NODE_SPREAD ){
			/* Emit spread opcode to unpack this array argument. iP1 marks a
			 * source php will unpack BY REFERENCE: only a plain `$var` (php
			 * fetches every other shape — `$a[0]`, `$o->p`, `C::$s`, a cast, a
			 * call — as an R-value, so a by-ref parameter binds its elements in
			 * a temporary and the write-back is invisible). The expander needs
			 * the distinction because it carries each element's slot for the
			 * by-ref binder; without it `r(...$a[0])` wrote through to the real
			 * element, which php leaves alone. */
			PH7_VmEmitInstr(pGen->pVm, PH7_OP_SPREAD,
				(apNode[n]->pOp == 0 && apNode[n]->xCode == PH7_CompileVariable) ? 1 : 0,
				0, 0, 0);
			hasSpread = 1;
		}
	}
	/* assert(): php's compiler keeps a copy of the assertion's AST, and a call
	 * holding only the assertion is compiled with its rendered SOURCE APPENDED as
	 * the description argument (`assert(1 == 2)` runs as `assert(1 == 2,
	 * 'assert(1 == 2)')`) -- a real argument, so a stack trace shows it, a named
	 * assertion gets it as `description:` (and `assert(description: 'x')` then
	 * names $description twice), and a spread assertion is refused as a
	 * positional argument after unpacking. Only a DIRECT unqualified/absolute
	 * call qualifies: an indirect one (call_user_func, a callable variable) has
	 * no source and fails with an empty message. Under zend.assertions=-1 php
	 * compiles no call at all, so nothing is appended or refused. */
	if( nArgs == 1 && !bFcc && (pGen->pVm->iAssertFlags & PH7_ASSERT_ZEND_GONE) == 0 ){
		SyString sCallee;
		GenStateCallBuiltinName(pNode->pLeft,&sCallee);
		if( sCallee.nByte == sizeof("assert")-1
		 && SyStrnicmp(sCallee.zString,"assert",sizeof("assert")-1) == 0 ){
			/* An operator root's pStart/pEnd name only the operator token
			 * (`1 == 2` roots at `==`); the subtree walk recovers the whole
			 * raw extent, re-adding parens the grouping pass consumed. */
			SyToken *pSpanIn = 0;
			SyToken *pSpanEnd = 0;
			ph7_value *pDesc;
			sxu32 nDescIdx;
			SyBlob sSrc;
			if( apNode[0]->iFlags & EXPR_NODE_SPREAD ){
				rc = PH7_GenCompileError(&(*pGen),E_ERROR,apNode[0]->pStart->nLine,
					"Cannot use positional argument after argument unpacking");
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			PH7_ExprSubtreeSpan(apNode[0],&pSpanIn,&pSpanEnd);
			SyBlobInit(&sSrc,&pGen->pVm->sAllocator);
			SyBlobAppend(&sSrc,"assert(",sizeof("assert(")-1);
			if( apNode[0]->iFlags & EXPR_NODE_NAMED_ARG ){
				/* php renders the name too: `assert(assertion: 1 == 2)`. */
				SyBlobAppend(&sSrc,apNode[0]->sArgName.zString,apNode[0]->sArgName.nByte);
				SyBlobAppend(&sSrc,": ",2);
			}
			if( pSpanIn && pSpanEnd && pSpanIn < pSpanEnd ){
				PH7_GenRenderAssertSpan(pGen,pSpanIn,pSpanEnd,&sSrc);
			}
			SyBlobAppend(&sSrc,")",1);
			pDesc = PH7_ReserveConstObj(pGen->pVm,&nDescIdx);
			if( pDesc == 0 ){
				SyBlobRelease(&sSrc);
				PH7_GenCompileError(&(*pGen),E_ERROR,1,"PH7 engine is running out of memory");
				return SXERR_ABORT;
			}
			PH7_MemObjInitFromString(pGen->pVm,pDesc,0);
			PH7_MemObjStringAppend(pDesc,(const char *)SyBlobData(&sSrc),SyBlobLength(&sSrc));
			SyBlobRelease(&sSrc);
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,(sxi32)nDescIdx,0,0);
			bAssertDesc = 1;
		}
	}
	/* Total number of given arguments */
	iP1 = nArgs + bAssertDesc;
	iP2 = (hasSpread ? PH7_CALL_SPREAD : 0) | (bConstruct ? PH7_CALL_CONSTRUCT : 0)
		| (GenStateCalleeIsDynamic(pNode->pLeft) ? PH7_CALL_DYNAMIC : 0);
	/* Build VmCallArgMap if named arguments are present.
	 * Deep-copy name strings so they survive token stream cleanup. */
	if( hasNamed ){
		sxu32 nStrBytes = 0;
		char *zBuf;
		for( n = 0; n < nArgs; ++n ){
			if( apNode[n]->iFlags & EXPR_NODE_NAMED_ARG ){
				nStrBytes += (sxu32)apNode[n]->sArgName.nByte;
			}
		}
		{
		sxu32 mapSize = sizeof(VmCallArgMap) + (nArgs + bAssertDesc) * sizeof(SyString)
			+ nStrBytes + (bAssertDesc ? sizeof("description")-1 : 0);
		VmCallArgMap *pMap = (VmCallArgMap *)SyMemBackendAlloc(
			&pGen->pVm->sAllocator, mapSize);
		if( pMap ){
			SyZero(pMap, mapSize);
			/* The names need their own contiguous allocation, so this map REPLACES
			 * whatever the callee's namespace qualification built -- and it has to
			 * carry that map's findings across. Dropping them lost the ORIGINAL
			 * name literal, which is the only thing the `new` codegen can
			 * re-qualify with CLASS imports: `new Imported(x: 1)` then resolved
			 * against the current namespace and the class was not found, while
			 * the same `new` with positional arguments worked. */
			if( p3 ){
				VmCallArgMap *pPrior = (VmCallArgMap *)p3;
				pMap->nOrigNameLit = pPrior->nOrigNameLit;
				pMap->bIsNamespaced = pPrior->bIsNamespaced;
				pMap->bNotFrameless = pPrior->bNotFrameless;
				pMap->nNewClassInstr = pPrior->nNewClassInstr;
				pMap->bStrict = pPrior->bStrict;
				/* Nothing else holds it: it is attached to no instruction yet. */
				SyMemBackendFree(&pGen->pVm->sAllocator,pPrior);
			}
			pMap->bHasNamed = 1;
			pMap->nTotal = (sxu32)(nArgs + bAssertDesc);
			pMap->aNames = (SyString *)&pMap[1];
			zBuf = (char *)&pMap->aNames[nArgs + bAssertDesc]; /* string storage after SyString array */
			for( n = 0; n < nArgs; ++n ){
				if( apNode[n]->iFlags & EXPR_NODE_NAMED_ARG ){
					sxu32 nb = (sxu32)apNode[n]->sArgName.nByte;
					SyMemcpy(apNode[n]->sArgName.zString, zBuf, nb);
					SyStringInitFromBuf(&pMap->aNames[n], zBuf, nb);
					zBuf += nb;
				}
				/* else: aNames[n] remains {NULL, 0} for positional */
			}
			if( bAssertDesc ){
				/* php appends the source NAMED when the assertion was (mixing the
				 * two kinds is not allowed). */
				SyMemcpy("description",zBuf,sizeof("description")-1);
				SyStringInitFromBuf(&pMap->aNames[nArgs],zBuf,sizeof("description")-1);
			}
			p3 = (void *)pMap;
			for( n = 0 ; n < (sxi32)nNamedSend ; ++n ){
				VmInstr *pSend = PH7_VmGetInstr(pGen->pVm,aNamedSend[n]);
				if( pSend ){
					pSend->p3 = (void *)pMap;
				}
			}
		}
		}
	}
	/* Record each argument's compile-time SHAPE so the by-ref binders can
	 * refuse a non-variable where php refuses it — at the CALL, before the
	 * callee's ZPP runs. Skipped when the call SPREADS (one compile-time
	 * argument becomes N runtime slots, so the positions no longer line up)
	 * or when it carries more arguments than the masks can hold; a call
	 * without the flag keeps the old runtime nIdx test. Named arguments are
	 * fine: they change which FORMAL a slot binds to, not the slot's index. */
	if( !bAnySpread && nArgs > 0 && nArgs <= 31 && !bFcc ){
		sxu32 nNonLval = 0;
		sxu32 nTempCall = 0;
		sxu32 nConstStr = 0;
		sxu32 nTempDim = 0;
		for( n = 0 ; n < nArgs ; ++n ){
			int iShape = GenStateArgShape(pGen,apNode[n]);
			if( GenStateArgIsConstString(apNode[n]) ){
				nConstStr |= (1u << n);
			}
			if( GenStateArgIsTempDim(pGen,apNode[n]) ){
				nTempDim |= (1u << n);
			}
			if( iShape == GEN_ARG_NONE ){
				nNonLval |= (1u << n);
			}else if( iShape == GEN_ARG_TEMPCALL ){
				nTempCall |= (1u << n);
			}
		}
		if( p3 == 0 ){
			VmCallArgMap *pMap = (VmCallArgMap *)SyMemBackendAlloc(
				&pGen->pVm->sAllocator,sizeof(VmCallArgMap));
			if( pMap ){
				SyZero(pMap,sizeof(VmCallArgMap));
				p3 = (void *)pMap;
			}
		}
		if( p3 && nTempCall && pNode && pNode->pStart ){
			/* (only a temp-call argument on a line of its own needs its line) */
			sxu32 *aLine = 0;
			for( n = 0 ; n < nArgs ; ++n ){
				if( (nTempCall & (1u << n)) && apNode[n]->pStart
				 && apNode[n]->pStart->nLine != pNode->pStart->nLine ){
					aLine = (sxu32 *)SyMemBackendAlloc(&pGen->pVm->sAllocator,sizeof(sxu32)*(sxu32)nArgs);
					break;
				}
			}
			if( aLine ){
				for( n = 0 ; n < nArgs ; ++n ){
					aLine[n] = apNode[n]->pStart ? apNode[n]->pStart->nLine : 0;
				}
				((VmCallArgMap *)p3)->aArgLine = aLine;
			}
		}
		if( p3 ){
			((VmCallArgMap *)p3)->bArgShapes = 1;
			((VmCallArgMap *)p3)->nNonLvalMask = nNonLval;
			((VmCallArgMap *)p3)->nTempCallMask = nTempCall;
			((VmCallArgMap *)p3)->nConstStrMask = nConstStr;
			((VmCallArgMap *)p3)->nTempDimMask = nTempDim;
		}
	}
	for( n = 0 ; n < (sxi32)nReadSend ; ++n ){
		/* The map the call ended with: the global fallback of a name written in a
		 * namespace is read off it. */
		VmInstr *pRead = PH7_VmGetInstr(pGen->pVm,aReadSend[n]);
		if( pRead ){
			pRead->p3 = p3;
		}
	}
	pArgs->iP1 = iP1;
	pArgs->iP2 = iP2;
	pArgs->p3  = p3;
	pArgs->bFcc = bFcc;
	pArgs->bAnySpread = bAnySpread;
	return SXRET_OK;
}
/*
 * Compile a PHP expression.
 * According to the PHP language reference manual:
 *  Expressions are the most important building stones of PHP.
 *  In PHP, almost anything you write is an expression.
 *  The simplest yet most accurate way to define an expression
 *  is "anything that has a value".
 * If something goes wrong while compiling the expression,this
 * function takes care of generating the appropriate error
 * message.
 */
/*
 * Does this expression tree contain a comma OPERATOR node?
 *
 * PH7 shipped `,` as a lowest-precedence binary operator (IMP-0139-COMMA), so
 * `(1, 2)` and `$x = (f(), $y)` compile and evaluate to the right operand.
 * php 8 has no comma operator: its grammar only allows comma-separated
 * expression LISTS inside for(...) clauses (call arguments, array literals and
 * list() are split by the parser, never by this node). Accepting it changes the
 * meaning of source php rejects, which the scope policy classes as a bug — so every context
 * except for() now reports php's parse error.
 */
static int GenStateTreeHasComma(ph7_expr_node *pNode)
{
	ph7_expr_node **apArg;
	sxu32 n;
	if( pNode == 0 ){
		return 0;
	}
	if( pNode->pOp && pNode->pOp->iOp == EXPR_OP_COMMA ){
		return 1;
	}
	if( GenStateTreeHasComma(pNode->pLeft) || GenStateTreeHasComma(pNode->pRight)
	 || GenStateTreeHasComma(pNode->pCond) ){
		return 1;
	}
	apArg = (ph7_expr_node **)SySetBasePtr(&pNode->aNodeArgs);
	for( n = 0 ; n < SySetUsed(&pNode->aNodeArgs) ; n++ ){
		if( GenStateTreeHasComma(apArg[n]) ){
			return 1;
		}
	}
	return 0;
}
PH7_PRIVATE sxi32 PH7_CompileExpr(
	ph7_gen_state *pGen, /* Code generator state */
	sxi32 iFlags,        /* Control flags */
	sxi32 (*xTreeValidator)(ph7_gen_state *,ph7_expr_node *) /* Node validator callback.NULL otherwise */
	)
{
	ph7_expr_node *pRoot;
	SySet sExprNode;
	SyToken *pEnd;
	sxi32 nExpr;
	sxi32 iNest;
	sxi32 rc;
	sxu32 nNullsafeBase;
	if( PH7_GenStackExhausted(pGen,0) ){
		return SXERR_ABORT;
	}
	/* Initialize worker variables */
	nExpr = 0;
	pRoot = 0;
	/* Any nullsafe jumps still pending belong to an outer scope; isolate
	 * this expression so its `?->` short-circuits don't leak out. */
	nNullsafeBase = SySetUsed(&pGen->aNullsafeJmp);
	SySetInit(&sExprNode,&pGen->pVm->sAllocator,sizeof(ph7_expr_node *));
	SySetAlloc(&sExprNode,0x10);
	rc = SXRET_OK;
	/* Delimit the expression */
	pEnd = pGen->pIn;
	iNest = 0;
	while( pEnd < pGen->pEnd ){
		if( pEnd->nType & PH7_TK_OCB /* '{' */ ){
			/* Ticket 1433-30: Annonymous/Closure functions body */
			iNest++;
		}else if(pEnd->nType & PH7_TK_CCB /* '}' */ ){
			iNest--;
		}else if( pEnd->nType & PH7_TK_SEMI /* ';' */ ){
			if( iNest <= 0 ){
				break;
			}
		}
		pEnd++;
	}
	if( iFlags & EXPR_FLAG_COMMA_STATEMENT ){
		SyToken *pEnd2 = pGen->pIn;
		iNest = 0;
		/* Stop at the first comma */
		while( pEnd2 < pEnd ){
			if( pEnd2->nType & (PH7_TK_OCB/*'{'*/|PH7_TK_OSB/*'['*/|PH7_TK_LPAREN/*'('*/) ){
				iNest++;
			}else if(pEnd2->nType & (PH7_TK_CCB/*'}'*/|PH7_TK_CSB/*']'*/|PH7_TK_RPAREN/*')'*/)){
				iNest--;
			}else if( pEnd2->nType & PH7_TK_COMMA /*','*/ ){
				if( iNest <= 0 ){
					break;
				}
			}
			pEnd2++;
		}
		if( pEnd2 <pEnd ){
			pEnd = pEnd2;
		}
	}
	if( pEnd > pGen->pIn ){
		SyToken *pTmp = pGen->pEnd;
		SyToken *pTopComma = 0;   /* the first comma at the top level, if any */
		if( pGen->pCurClass ){
			/* A hook body's `parent::$x::get()` was rewritten before it got here, so
			 * one still spelled that way is outside every hook: php's compile-time
			 * refusal. (Without a class, `parent` itself is what php refuses.) */
			SyToken *pScan;
			for( pScan = pGen->pIn ; pScan < pEnd ; pScan++ ){
				SyString sHProp;
				SyToken *pHKind;
				if( pScan->sData.nByte == sizeof("parent")-1 && GenStateParentHookCallShape(pScan,pEnd,&sHProp,&pHKind) ){
					rc = PH7_GenParentHookMisplaced(&(*pGen),pScan,&sHProp,&pHKind->sData);
					if( rc != 0 ){
						SySetRelease(&sExprNode);
						pGen->pIn = pEnd;
						return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
					}
				}
			}
		}
		/* Swap delimiter */
		pGen->pEnd = pEnd;
		if( pGen->nCommaExprOk < 1 ){
			/* php has no comma operator outside a for() clause, and its parser reads
			 * left to right: it parses what stands before the FIRST comma at the top
			 * level, then names the comma. Build that prefix alone, so an error in
			 * it is the answer (`() , 1`) and one after it never is (`g , ()`,
			 * `$x = 1,` with the input running out). */
			SyToken *pScan;
			int iDepth = 0;
			for( pScan = pGen->pIn ; pScan < pEnd ; pScan++ ){
				if( pScan->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
					iDepth++;
				}else if( pScan->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
					iDepth--;
				}else if( iDepth == 0 && (pScan->nType & PH7_TK_KEYWORD)
				 && SX_PTR_TO_INT(pScan->pUserData) == PH7_TKWRD_IMPLEMENTS ){
					/* `new class implements A, B {`: that list's commas are the
					 * class header's, up to its body */
					while( &pScan[1] < pEnd && (pScan[1].nType & PH7_TK_OCB) == 0 ){
						pScan++;
					}
				}else if( iDepth == 0 && (pScan->nType & PH7_TK_COMMA) ){
					pTopComma = pScan;
					break;
				}
			}
			if( pTopComma == pGen->pIn ){
				rc = PH7_GenSyntaxError(&(*pGen),pTopComma,pGen->zClauseCloser);
				pGen->pEnd = pTmp;
				pGen->pIn = pEnd;
				SySetRelease(&sExprNode);
				SySetTruncate(&pGen->aNullsafeJmp,nNullsafeBase);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
			}
			if( pTopComma ){
				pGen->pEnd = pTopComma;
			}
		}
		/* Try to get an expression tree */
		rc = PH7_ExprMakeTree(&(*pGen),&sExprNode,&pRoot);
		if( rc == SXRET_OK && pRoot && pTopComma ){
			/* The prefix stood: the comma is php's error, naming what the
			 * statement wanted there when its grammar says (`return 1, 2`) --
			 * once the bodies of any match, closure or anonymous class in the
			 * prefix, which the tree took whole, have stood too. */
			rc = PH7_ExprProbeBodiesBefore(&(*pGen),(ph7_expr_node **)SySetBasePtr(&sExprNode),(sxi32)SySetUsed(&sExprNode));
			if( rc == SXRET_OK ){
				/* (right after a `$` the comma stands where its name was wanted:
				 * `$b = $ , $c`) */
				rc = PH7_GenSyntaxError(&(*pGen),pTopComma,(pTopComma[-1].nType & PH7_TK_DOLLAR)
					? "variable or \"{\" or \"$\"" : pGen->zClauseCloser);
			}
			pGen->pEnd = pTmp;
			PH7_ExprFreeTree(&(*pGen),&sExprNode);
			if( rc == SXERR_ABORT ){
				SySetRelease(&sExprNode);
				return SXERR_ABORT;
			}
			pGen->pIn = pEnd;
			SySetRelease(&sExprNode);
			SySetTruncate(&pGen->aNullsafeJmp,nNullsafeBase);
			return SXRET_OK;
		}
		if( rc == SXRET_OK && pRoot && pGen->nCommaExprOk < 1
		 && GenStateTreeHasComma(pRoot) ){
			/* php has no comma operator outside a for() clause; it names what the
			 * statement wanted there, when its grammar says (`return 1, 2`). */
			rc = pGen->zClauseCloser
				? PH7_GenCompileError(&(*pGen),E_PARSE,pRoot->pStart->nLine,
					"syntax error, unexpected token \",\", expecting %s",pGen->zClauseCloser)
				: PH7_GenCompileError(&(*pGen),E_PARSE,pRoot->pStart->nLine,
					"syntax error, unexpected token \",\"");
			pGen->pEnd = pTmp;
			/* This refusal leaves by its own door, so it owes the release the
			 * ordinary path makes below -- the set owns every node the
			 * expression produced, and a bare SySetRelease drops the pointers
			 * without freeing what they point at. */
			PH7_ExprFreeTree(&(*pGen),&sExprNode);
			if( rc == SXERR_ABORT ){
				SySetRelease(&sExprNode);
				return SXERR_ABORT;
			}
			pGen->pIn = pEnd;
			SySetRelease(&sExprNode);
			SySetTruncate(&pGen->aNullsafeJmp,nNullsafeBase);
			return SXRET_OK;
		}
		if( rc == SXRET_OK && pRoot ){
			rc = SXRET_OK;
			if( xTreeValidator ){
				/* Call the upper layer validator callback */
				rc = xTreeValidator(&(*pGen),pRoot);
			}
			if( iFlags & EXPR_FLAG_STMT_ROOT ){
				/* `$x;`: php compiles a variable whose answer is dropped to nothing at
				 * all. A silent load that creates nothing is the same thing here. */
				iFlags &= ~EXPR_FLAG_STMT_ROOT;
				if( GenStateNodeIsSimpleVar(pRoot) && !GenStateNodeIsThis(pRoot) ){
					iFlags |= EXPR_FLAG_RDONLY_LOAD|EXPR_FLAG_QUIET_VAR;
				}else{
					/* A comma LIST in statement position drops every element, the
					 * last one included (`for ($i, $j; ...)`). */
					ph7_expr_node *pComma = pRoot;
					while( pComma && pComma->pOp && pComma->pOp->iOp == EXPR_OP_COMMA ){
						pComma->iFlags |= EXPR_NODE_DROPPED;
						pComma = pComma->pLeft;
					}
				}
			}
			if( rc != SXERR_ABORT && (iFlags & EXPR_FLAG_RETURN_REF) ){
				/* A by-reference return: php's zend_is_variable_or_call of the root
				 * picks write context or a plain read (see EXPR_FLAG_RETURN_REF). */
				iFlags &= ~EXPR_FLAG_RETURN_REF;
				pGen->bRetNotVar = (sxi8)!GenStateNodeIsRefSource(pRoot);
				pGen->bRetVarOnly = (sxi8)(!pGen->bRetNotVar && !GenStateNodeIsCall(pRoot));
				iFlags |= pGen->bRetNotVar ? EXPR_FLAG_RDONLY_LOAD
				                           : (EXPR_FLAG_LOAD_IDX_STORE|EXPR_FLAG_MEMBER_REFSRC);
				if( !pGen->bRetNotVar && pRoot->pOp
				 && ( pRoot->pOp->iOp == EXPR_OP_SUBSCRIPT || pRoot->pOp->iOp == EXPR_OP_ARROW
				   || pRoot->pOp->iOp == EXPR_OP_NULLSAFE_ARROW || pRoot->pOp->iOp == EXPR_OP_DC ) ){
					/* ...and in write context php refuses a chain a reference cannot
					 * be taken through (`return C[3];`, `yield (new A)->p;`,
					 * `return $a?->b;`), as it does an `=&` source */
					sxi32 rcW = GenStateWriteTargetCheck(&(*pGen),pRoot,PH7_WTC_REFSRC);
					if( rcW != SXRET_OK ){
						rc = rcW == SXERR_ABORT ? SXERR_ABORT : SXERR_INVALID;
					}
				}
			}
			if( rc == SXERR_INVALID ){
				/* refused above: nothing to emit */
			}else if( rc != SXERR_ABORT ){
				/* Generate code for the given tree */
				rc = GenStateEmitExprCode(&(*pGen),pRoot,iFlags);
				/* Patch any unresolved nullsafe jumps emitted by this
				 * expression so they short-circuit to its end. */
				GenStatePatchNullsafeJumps(pGen, nNullsafeBase);
			}
			nExpr = 1;
		}
		/* Release the whole tree */
		PH7_ExprFreeTree(&(*pGen),&sExprNode);
		/* Synchronize token stream */
		pGen->pEnd = pTmp;
		pGen->pIn  = pEnd;
		if( rc == SXERR_ABORT ){
			SySetRelease(&sExprNode);
			return SXERR_ABORT;
		}
	}
	SySetRelease(&sExprNode);
	return nExpr > 0 ? SXRET_OK : SXERR_EMPTY;
}
/*
 * Return a pointer to the node construct handler associated
 * with a given node type [i.e: string,integer,float,...].
 */
PH7_PRIVATE ProcNodeConstruct PH7_GetNodeHandler(sxu32 nNodeType)
{
	if( nNodeType & PH7_TK_NUM ){
		/* Numeric literal: Either real or integer */
		return PH7_CompileNumLiteral;
	}else if( nNodeType & PH7_TK_DSTR ){
		/* Double quoted string */
		return PH7_CompileString;
	}else if( nNodeType & PH7_TK_SSTR ){
		/* Single quoted string */
		return PH7_CompileSimpleString;
	}else if( nNodeType & PH7_TK_HEREDOC ){
		/* Heredoc */
		return PH7_CompileHereDoc;
	}else if( nNodeType & PH7_TK_NOWDOC ){
		/* Nowdoc */
		return PH7_CompileNowDoc;
	}else if( nNodeType & PH7_TK_BSTR ){
		/* Backtick quoted string */
		return PH7_CompileBacktic;
	}
	return 0;
}
/*
 * Tree validator for unset() arguments — php's write-target rules, then its
 * "Can't use nullsafe operator in write context", then the grammar: `unset()`
 * takes a `variable`, so `unset(GK)`, `unset("s")` and `unset(A::K)` are php
 * PARSE errors where PHL let them reach the VM and answer with a PH7-ism.
 */
static sxi32 GenStateUnsetValidator(ph7_gen_state *pGen, ph7_expr_node *pNode)
{
	sxi32 rc;
	if( pNode ){
		/* a literal's own body is read before it is refused as no variable
		 * (`unset([$b 1])` names the 1) */
		rc = PH7_ExprProbeBodiesBefore(&(*pGen),&pNode,1);
		if( rc != SXRET_OK ){
			return rc;
		}
	}
	rc = GenStateWriteTargetCheck(&(*pGen),pNode,PH7_WTC_UNSET);
	if( rc != SXRET_OK ){
		return rc;
	}
	if( PH7_ExprContainsNullsafe(pNode) ){
		rc = PH7_GenCompileError(pGen,E_ERROR,
			pNode ? pNode->pStart->nLine : 1,
			"Can't use nullsafe operator in write context");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	if( pNode && PH7_ExprIsModifiableValue(pNode) == FALSE ){
		return PH7_ExprOperandNotAVariable(pGen,pNode);
	}
	return SXRET_OK;
}
/*
 * The operator after an unset() element's variable (`unset($a + )`): php wants a
 * dereference there, and names the operator. Answers it, or 0 (two operands side
 * by side are the compile's to name).
 */
static SyToken * GenStateUnsetOperatorAt(SyToken *pStart,SyToken *pEnd)
{
	SyToken *t;
	sxi32 nDepth = 0;
	for( t = pStart ; t < pEnd ; t++ ){
		if( t->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
			nDepth++;
		}else if( t->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			nDepth--;
		}else if( t == pStart ){
			continue;
		}else if( nDepth == 0 && (t->nType & (PH7_TK_DOLLAR|PH7_TK_NUM|PH7_TK_SSTR|PH7_TK_DSTR))
		 && (t[-1].nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_CSB|PH7_TK_CCB|PH7_TK_RPAREN))
		 && (t[-1].nType & PH7_TK_OP) == 0 ){
			return 0;   /* `unset($a $d = 1)` */
		}else if( nDepth == 0 && (t->nType & (PH7_TK_OP|PH7_TK_EQUAL|PH7_TK_AMPER))
		 && (t->nType & PH7_TK_DOLLAR) == 0
		 && !(t->sData.nByte == 2 && (SyMemcmp(t->sData.zString,"->",2) == 0 || SyMemcmp(t->sData.zString,"::",2) == 0))
		 && !(t->sData.nByte == 3 && SyMemcmp(t->sData.zString,"?->",3) == 0)
		 && (t[-1].nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_CSB|PH7_TK_CCB|PH7_TK_RPAREN)) ){
			return t;
		}
	}
	return 0;
}
/*
 * Compile an unset() statement.
 * unset($var, $arr[$key], ...);
 * Each argument is compiled with EXPR_FLAG_LOAD_IDX_STORE so that
 * PH7_OP_LOAD_IDX emits iP2=1, triggering COW separation on the
 * parent array before extracting the element to unset.
 */
#define PH7_UNSET_TAIL "\"->\" or \"?->\" or \"[\""
static sxi32 PH7_CompileUnset(ph7_gen_state *pGen)
{
	SyToken *pTmp,*pEnd,*pNext = 0;
	SyToken *pAttrAt = 0;  /* the first attribute group in the list, keyed to it */
	const char *zOpenTail = 0;
	sxu32 nIdx = 0;
	SyString sName;
	sxu32 nErr;
	sxi32 rc;
	/* Jump the 'unset' keyword */
	pGen->pIn++;
	/* Save delimiter */
	pTmp = pGen->pEnd;
	/* Skip optional opening parenthesis and find the matching close */
	pEnd = pTmp; /* Default: scan to statement end */
	if( pGen->pIn < pTmp && (pGen->pIn->nType & PH7_TK_LPAREN) ){
		/* Find matching ')' — start scanning AFTER the '(' */
		SyToken *pClose;
		pGen->pIn++;   /* Skip '(' */
		PH7_DelimitNestedTokens(pGen->pIn,pTmp,PH7_TK_LPAREN,PH7_TK_RPAREN,&pClose);
		pEnd = pClose; /* Stop at ')' */
		/* `unset($a, $b[1(])`: an element php's parser refuses before the
		 * crossed `]` its scanner would */
		rc = PH7_GenProbeBeforeCrossedCloser(&(*pGen),pGen->pIn,pTmp,PH7_PROBE_SPLIT_COMMA,PH7_UNSET_TAIL);
		if( rc != SXRET_OK ){
			pGen->pIn = pGen->pEnd = pTmp;
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		{
			SyToken *pSemi;
			int nBrace = 0;
			for( pSemi = pGen->pIn ; pSemi < pClose && pSemi < pTmp ; pSemi++ ){
				if( pSemi->nType & PH7_TK_OCB ){
					nBrace++;
				}else if( (pSemi->nType & PH7_TK_CCB) && nBrace > 0 ){
					nBrace--;
				}else if( nBrace == 0 && (pSemi->nType & PH7_TK_SEMI) ){
					/* A `;` inside the list, outside any body (`unset($a ; $b)`):
					 * php's parser meets it where the list could still go on, before
					 * anything after it -- wanting a variable's continuation after
					 * one, the list's `)` after a comma, nothing right after the `(` --
					 * once the elements before it have stood (`unset($a[1] $c ;`) */
					{
						/* (an operator after an element's variable first, as the
						 * element loop below would name it: `unset($a . ;`) */
						SyToken *pEl = pGen->pIn, *pScan, *pOp = 0;
						sxi32 nDepth = 0;
						for( pScan = pGen->pIn ; pScan <= pSemi && pOp == 0 ; pScan++ ){
							if( pScan->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
								nDepth++;
							}else if( pScan->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
								nDepth--;
							}else if( pScan == pSemi || (nDepth == 0 && (pScan->nType & PH7_TK_COMMA)) ){
								pOp = GenStateUnsetOperatorAt(pEl,pScan);
								pEl = &pScan[1];
							}
						}
						if( pOp ){
							rc = PH7_GenSyntaxError(&(*pGen),pOp,PH7_UNSET_TAIL);
							pGen->pIn = pGen->pEnd = pTmp;
							return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
						}
					}
					rc = PH7_GenProbeListElements(&(*pGen),pGen->pIn,pSemi,PH7_PROBE_SPLIT_COMMA,PH7_UNSET_TAIL);
					if( rc == SXRET_OK )
					rc = PH7_GenSyntaxError(&(*pGen),pSemi,(pSemi[-1].nType & PH7_TK_LPAREN) ? 0
						: (pSemi[-1].nType & PH7_TK_COMMA) ? "\")\"" : PH7_UNSET_TAIL);
					pGen->pIn = pGen->pEnd = pTmp;
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
			}
		}
		if( SySetUsed(&pGen->aTrivia) > 0 ){
			/* `unset(#[A] $a)`: an attribute group opens no variable, nor goes on
			 * one -- php names its `#[` with what the list wanted there, once the
			 * elements before it have stood (the element loop, below) */
			SyToken *pAt;
			int nDepth = 0;
			for( pAt = pGen->pIn ; pAt <= pClose && pAt < pTmp ; pAt++ ){
				if( nDepth == 0 && PH7_GenAttrKeyedTo(pGen,pAt) ){
					pAttrAt = pAt;
					break;
				}
				if( pAt->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
					nDepth++;
				}else if( pAt->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
					nDepth--;
				}
			}
		}
		if( pClose >= pTmp ){
			char cOpen;
			sxu32 nOpenLine;
			if( PH7_GenOpenBracketAtEof(pGen,&cOpen,&nOpenLine) ){
				/* The FILE ran out inside the list: php's scanner names the
				 * bracket still open before its parser can judge the list. */
				rc = PH7_GenSyntaxError(&(*pGen),0,0);
				pGen->pIn = pGen->pEnd = pTmp;
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}
	}
	SyStringInitFromBuf(&sName,"unset",sizeof("unset")-1);
	/* Resolve the 'unset' builtin name once */
	if( SXRET_OK != GenStateFindLiteral(&(*pGen),&sName,&nIdx) ){
		ph7_value *pObj = PH7_ReserveConstObj(pGen->pVm,&nIdx);
		if( pObj == 0 ){
			return SXERR_ABORT;
		}
		PH7_MemObjInitFromString(pGen->pVm,pObj,&sName);
		GenStateInstallLiteral(&(*pGen),pObj,nIdx);
	}
	/* php's unset_variables: at least one element, comma-separated, an optional
	 * trailing comma. `unset()` and a leading comma are its parse error naming the
	 * token; an empty element after a comma names the comma, expecting ")". */
	if( pEnd < pTmp && pGen->pIn < pTmp && (pGen->pIn == pEnd || (pGen->pIn->nType & PH7_TK_COMMA)) ){
		rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,0);
		pGen->pEnd = pTmp;
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	/* Compile each comma-separated argument */
	while( SXRET_OK == PH7_GetNextExpr(pGen->pIn,pEnd,&pNext) ){
		if( pAttrAt && pAttrAt <= pGen->pIn ){
			/* (the group opens this element: the list wanted a variable there) */
			break;
		}
		nErr = pGen->nErr;
		if( pGen->pIn < pNext ){
			/*
			 * A PLAIN variable (`unset($x)`, exactly two tokens: '$' and the name) drops a
			 * single NAME binding, which the unset() builtin cannot express — all it ever
			 * receives is the value's slot index, and unsetting the slot destroys whatever
			 * else aliases it. Emit OP_UNSET_VAR with the name instead. Subscripts and
			 * properties (`unset($a[k])`, `unset($o->p)`) keep the existing path, which
			 * already removes just the element/property.
			 */
			if( &pGen->pIn[2] == pNext
				&& (pGen->pIn[0].nType & PH7_TK_DOLLAR)
				&& (pGen->pIn[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD))
				&& PH7_TokenFollowsDollar(&pGen->pIn[1]) ){
				SyString *pVarName;
				/* php refuses `unset($this)` and `unset($GLOBALS)` where they are
				 * written. The tree validator cannot see them — this fast path never
				 * builds a tree. */
				const char *zRefuse = 0;
				if( pGen->pIn[1].sData.nByte == sizeof("this")-1
				 && SyMemcmp((const void *)pGen->pIn[1].sData.zString,
				             (const void *)"this",sizeof("this")-1) == 0 ){
					zRefuse = "Cannot unset $this";
				}else if( pGen->pIn[1].sData.nByte == sizeof("GLOBALS")-1
				 && SyMemcmp((const void *)pGen->pIn[1].sData.zString,
				             (const void *)"GLOBALS",sizeof("GLOBALS")-1) == 0 ){
					zRefuse = "$GLOBALS can only be modified using the $GLOBALS[$name] = $value syntax";
				}
				if( zRefuse ){
					rc = PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn->nLine,"%s",zRefuse);
					if( rc == SXERR_ABORT ){
						return SXERR_ABORT;
					}
					/* php stops compiling at its own fatal; this generator carries
					 * on to a budget of fifteen, so leave the cursor PAST the whole
					 * `unset(...)` rather than on the operand it refused. Resuming
					 * there re-read the closing ')' as a statement of its own and
					 * printed an "Unmatched ')'" under the fatal that php never
					 * reaches. */
					pGen->pIn = pEnd;
					if( pGen->pIn < pTmp && (pGen->pIn->nType & PH7_TK_RPAREN) ){
						pGen->pIn++;
					}
					pGen->pEnd = pTmp;
					return SXERR_SYNTAX;
				}
				/* the interned spelling; the record is the instruction's own (iP2),
				 * given back with its unit (VmReleaseChunkRecords) */
				char *zDup = (char *)PH7_GenInternVarName(&(*pGen),&pGen->pIn[1].sData);
				pVarName = (SyString *)SyMemBackendAlloc(&pGen->pVm->sAllocator,sizeof(SyString));
				if( zDup == 0 || pVarName == 0 ){
					PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn->nLine,
						"Fatal, PH7 is running out of memory");
					return SXERR_ABORT;
				}
				SyStringInitFromBuf(pVarName,zDup,pGen->pIn[1].sData.nByte);
				PH7_VmEmitInstr(pGen->pVm,PH7_OP_UNSET_VAR,0,1,pVarName,0);
				if( pAttrAt && pAttrAt <= pNext ){
					break;   /* `unset($a #[A])`: the group after it, below */
				}
				pGen->pIn = pNext;
				if( pGen->pIn < pEnd ){
					pGen->pIn++; /* Jump the trailing comma */
					if( pGen->pIn < pEnd && (pGen->pIn->nType & PH7_TK_COMMA) ){
						rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,"\")\"");
						pGen->pEnd = pTmp;
						return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					}
				}
				continue;
			}
			{
				/* `unset($$n)`, `unset(${"a" . $b})`: a variable named at run time is
				 * unset by that NAME, exactly as a plain `unset($x)` is (the unset()
				 * builtin only ever sees the value's slot, and freeing that left the
				 * name bound to it -- the next read of the variable crashed). The
				 * element is the whole variable: `$`s, then a name or a `{...}`. */
				SyToken *pName = pGen->pIn, *pNameEnd = pNext;
				while( pName < pNext && (pName->nType & PH7_TK_DOLLAR) ){
					pName++;
				}
				if( pGen->pIn->nType & PH7_TK_DOLLAR ){
					if( pName == &pGen->pIn[1] && pName < pNext && (pName->nType & PH7_TK_OCB)
					 && (pNext[-1].nType & PH7_TK_CCB) && &pName[1] < &pNext[-1] ){
						SyToken *pClose = 0;
						PH7_DelimitNestedTokens(&pName[1],pNext,PH7_TK_OCB,PH7_TK_CCB,&pClose);
						if( pClose == &pNext[-1] ){
							pName = &pName[1];      /* `${expr}`: the name is expr */
							pNameEnd = pClose;
						}else{
							pName = 0;
						}
					}else if( pName > &pGen->pIn[1] && pName < pNext
					 && ( (&pName[1] == pNext && (pName->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) && PH7_TokenFollowsDollar(pName))
					   || (pName->nType & PH7_TK_OCB) ) ){
						SyToken *pClose = 0;
						if( pName->nType & PH7_TK_OCB ){
							PH7_DelimitNestedTokens(&pName[1],pNext,PH7_TK_OCB,PH7_TK_CCB,&pClose);
						}
						if( (pName->nType & PH7_TK_OCB) == 0 || pClose == &pNext[-1] ){
							pName = &pGen->pIn[1];   /* `$$n`: the name is `$n`'s value */
						}else{
							pName = 0;
						}
					}else{
						pName = 0;
					}
				}else{
					pName = 0;
				}
				if( pName && pName < pNameEnd ){
					SyToken *pSaveEnd = pGen->pEnd;
					pGen->pIn = pName;
					pGen->pEnd = pNameEnd;
					rc = PH7_CompileExpr(&(*pGen),EXPR_FLAG_RDONLY_LOAD,0);
					pGen->pEnd = pSaveEnd;
					if( rc == SXERR_ABORT ){
						return SXERR_ABORT;
					}
					PH7_VmEmitInstr(pGen->pVm,PH7_OP_UNSET_VAR,1/* name on the stack */,0,0,0);
					pGen->pIn = pNext;
					if( pGen->pIn < pEnd ){
						pGen->pIn++; /* Jump the trailing comma */
						if( pGen->pIn < pEnd && (pGen->pIn->nType & PH7_TK_COMMA) ){
							rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,"\")\"");
							pGen->pEnd = pTmp;
							return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
						}
					}
					continue;
				}
			}
			if( (pGen->pIn->nType & (PH7_TK_DOLLAR|PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_NSSEP|PH7_TK_LPAREN
			                           |PH7_TK_SSTR|PH7_TK_DSTR|PH7_TK_OSB|PH7_TK_HEREDOC|PH7_TK_NOWDOC)) == 0
			 || PH7_ExprTokenOpensNoVariable(pGen->pIn,pNext,&zOpenTail) ){
				/* `unset($a, 1)`, `unset(1 $a)`, `unset($a, isset[1])`: an element
				 * opens on what no variable starts with, and php names it before
				 * anything after it -- wanting the list's `)` after a comma, the
				 * list being allowed to close after a trailing one */
				SyToken *pOpener = PH7_ExprTokenOpensNoVariable(pGen->pIn,pNext,&zOpenTail);
				rc = PH7_GenSyntaxError(&(*pGen),pOpener ? pOpener : pGen->pIn,
					zOpenTail ? zOpenTail : (pGen->pIn[-1].nType & PH7_TK_COMMA) ? "\")\"" : 0);
				pGen->pEnd = pTmp;
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			{
				/* `unset($a + )`, `unset($a->b &, $c)`: after the variable php wants a
				 * dereference, and an operator there is its error -- named before
				 * the expression could miss the operand the operator owes */
				SyToken *t = GenStateUnsetOperatorAt(pGen->pIn,pNext);
				if( t ){
					rc = PH7_GenSyntaxError(&(*pGen),t,PH7_UNSET_TAIL);
					pGen->pEnd = pTmp;
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
			}
			pGen->pEnd = pNext;
			{
				/* php's unset_variable is a `variable`, after which it wants a
				 * dereference: a stray token names those three */
				const char *zSaveCloser = pGen->zClauseCloser;
				pGen->zClauseCloser = PH7_UNSET_TAIL;
				rc = PH7_CompileExpr(&(*pGen),
					EXPR_FLAG_RDONLY_LOAD|EXPR_FLAG_LOAD_IDX_UNSET,
					GenStateUnsetValidator);
				pGen->zClauseCloser = zSaveCloser;
			}
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			if( rc != SXERR_EMPTY ){
				/* Emit call for this single argument. PH7_CALL_CONSTRUCT: `unset` is a
				 * language construct, so the host function this dispatches to is hidden
				 * from every name a script can spell (PH7_VmGetHostFunction). */
				PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,nIdx,0,0);
				PH7_VmEmitInstr(pGen->pVm,PH7_OP_CALL,1,PH7_CALL_CONSTRUCT,
					GenStateAttachStrictFlag(pGen,0),0);
				PH7_VmEmitInstr(pGen->pVm,PH7_OP_POP,1,0,0,0);
			}
			if( pAttrAt && pAttrAt <= pNext ){
				if( pGen->nErr != nErr ){
					pAttrAt = 0;   /* (the element's own refusal came first) */
				}
				break;
			}
		}
		/* Jump the one comma that ends this element */
		if( pNext < pEnd && (pNext->nType & PH7_TK_COMMA) ){
			pNext++;
			if( pNext < pEnd && (pNext->nType & PH7_TK_COMMA) ){
				rc = PH7_GenSyntaxError(&(*pGen),pNext,"\")\"");
				pGen->pEnd = pTmp;
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}
		pGen->pIn = pNext;
	}
	if( pAttrAt ){
		/* The group stood where the list wanted a variable (after its `(`, or a
		 * comma that may also end it) or a variable's continuation */
		PH7_GenAttrStrayAt(pGen,pAttrAt,(pAttrAt[-1].nType & PH7_TK_LPAREN) && pAttrAt <= pGen->pIn ? 0
			: (pAttrAt[-1].nType & PH7_TK_COMMA) && pAttrAt <= pGen->pIn ? "\")\"" : PH7_UNSET_TAIL,&rc);
		pGen->pIn = pGen->pEnd = pTmp;
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	/* Skip past the closing ')' if present */
	if( pGen->pIn < pTmp && (pGen->pIn->nType & PH7_TK_RPAREN) ){
		pGen->pIn++;
		/* php's unset is a statement, `unset(...) ;` and nothing else: a stray token
		 * there is its parse error naming the token, where the loop compiled it as
		 * the next statement. */
		if( pGen->pIn < pTmp && PH7_GenAttrStrayAt(pGen,pGen->pIn,"\";\"",&rc) ){
			/* (`unset($a) #[A];`: the group is that stray token) */
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
		}else if( pGen->pIn < pTmp && (pGen->pIn->nType & PH7_TK_SEMI) == 0
		 && PH7_GenSyntaxError(&(*pGen),pGen->pIn,"\";\"") == SXERR_ABORT ){
			return SXERR_ABORT;
		}
	}
	/* Restore token stream */
	pGen->pEnd = pTmp;
	return SXRET_OK;
}
/*
 * PHP Language construct table.
 */
static const LangConstruct aLangConstruct[] = {
	{ PH7_TKWRD_ECHO,     PH7_CompileEcho     }, /* echo language construct */
	{ PH7_TKWRD_IF,       PH7_CompileIf       }, /* if statement */
	{ PH7_TKWRD_FOR,      PH7_CompileFor      }, /* for statement */
	{ PH7_TKWRD_WHILE,    PH7_CompileWhile    }, /* while statement */
	{ PH7_TKWRD_FOREACH,  PH7_CompileForeach  }, /* foreach statement */
	{ PH7_TKWRD_FUNCTION, PH7_CompileFunction }, /* function statement */
	{ PH7_TKWRD_CONTINUE, PH7_CompileContinue }, /* continue statement */
	{ PH7_TKWRD_BREAK,    PH7_CompileBreak    }, /* break statement */
	{ PH7_TKWRD_RETURN,   PH7_CompileReturn   }, /* return statement */
	{ PH7_TKWRD_SWITCH,   PH7_CompileSwitch   }, /* Switch statement */
	{ PH7_TKWRD_DO,       PH7_CompileDoWhile  }, /* do{ }while(); statement */
	{ PH7_TKWRD_GLOBAL,   PH7_CompileGlobal   }, /* global statement */
	{ PH7_TKWRD_STATIC,   PH7_CompileStatic   }, /* static statement */
	{ PH7_TKWRD_DIE,      PH7_CompileHalt     }, /* die language construct */
	{ PH7_TKWRD_EXIT,     PH7_CompileHalt     }, /* exit language construct */
	{ PH7_TKWRD_TRY,      PH7_CompileTry      }, /* try statement */
	{ PH7_TKWRD_THROW,    PH7_CompileThrow    }, /* throw statement */
	{ PH7_TKWRD_GOTO,     PH7_CompileGoto     }, /* goto statement */
	{ PH7_TKWRD_CONST,    PH7_CompileConstant }, /* const statement */
	{ PH7_TKWRD_VAR,      PH7_CompileVar      }, /* var statement */
	{ PH7_TKWRD_NAMESPACE, PH7_CompileNamespace }, /* namespace statement */
	{ PH7_TKWRD_USE,      PH7_CompileUse      },  /* use statement */
	{ PH7_TKWRD_DECLARE,  PH7_CompileDeclare  },  /* declare statement */
	{ PH7_TKWRD_UNSET,    PH7_CompileUnset   }   /* unset statement */
};
/*
 * Return a pointer to the statement handler routine associated
 * with a given PHP keyword [i.e: if,for,while,...].
 */
static ProcLangConstruct GenStateGetStatementHandler(
	sxu32 nKeywordID,   /* Keyword  ID*/
	SyToken *pLookahed  /* Look-ahead token */
	)
{
	sxu32 n = 0;
	for(;;){
		if( n >= SX_ARRAYSIZE(aLangConstruct) ){
			break;
		}
		if( aLangConstruct[n].nID == nKeywordID ){
			if( nKeywordID == PH7_TKWRD_STATIC && pLookahed && (pLookahed->nType & PH7_TK_OP)){
				const ph7_expr_op *pOp = (const ph7_expr_op *)pLookahed->pUserData;
				if( pOp && pOp->iOp == EXPR_OP_DC /*::*/){
					/* 'static' (class context),return null */
					return 0;
				}
			}
			if( nKeywordID == PH7_TKWRD_STATIC && pLookahed
				&& (pLookahed->nType & PH7_TK_KEYWORD)
				&& SX_PTR_TO_INT(pLookahed->pUserData) == PH7_TKWRD_FN ){
				/* 'static fn(...)' arrow function — compile as expression */
				return 0;
			}
			/* Return a pointer to the handler.
			*/
			return aLangConstruct[n].xConstruct;
		}
		n++;
	}
	if( pLookahed ){
		if(nKeywordID == PH7_TKWRD_INTERFACE && PH7_IsClassNameToken(pLookahed) ){
			return PH7_CompileClassInterface;
		}else if(nKeywordID == PH7_TKWRD_CLASS && PH7_IsClassNameToken(pLookahed) ){
			return PH7_CompileClass;
		}else if(nKeywordID == PH7_TKWRD_TRAIT && PH7_IsClassNameToken(pLookahed) ){
			return PH7_CompileTrait;
		}
		/* `final`/`abstract` (and `readonly`, an ID) class modifiers — possibly
		 * combined — are routed via GenStateStartsModifiedClass in the chunk
		 * compiler, which can scan the whole modifier run (the lookahead here is
		 * a single token and cannot see past `final readonly …`). */
	}
	/* Not a language construct */
	return 0;
}
/*
 * Which words may NAME a class, an interface, a trait or an enum, and which may
 * not — php has two separate answers and this file used to have one.
 *
 * php's SCANNER decides the first: a reserved keyword is not an identifier, so
 * `class list {}` and `class callable {}` are parse errors. Its COMPILER decides
 * the second, for a handful of words the scanner does hand over as identifiers:
 * `zend_is_reserved_class_name` refuses `int`, `bool`, `void`, `null`, `self`
 * and their neighbours with `Cannot use "X" as a class name as it is reserved`.
 *
 * PHL's keyword set is not php's, which is where the divergence came from in both
 * directions. `integer` and `boolean` are CAST words here and identifiers in php,
 * so `class Integer extends Base {}` — phpseclib writes exactly that, three times
 * — did not compile at all. And `void`, `never`, `null`, `false`, `true`, `mixed`
 * and `iterable` arrive as plain identifiers here, so declaring a class with one
 * of those names SUCCEEDED where php refuses.
 */
static int GenStateNameIs(const SyString *pName,const char *zWord)
{
	sxu32 n = (sxu32)SyStrlen(zWord);
	/* Length FIRST: the token's bytes point into the source and are not
	 * NUL-terminated, so a shorter name must never be compared over its end. */
	return pName->nByte == n && SyStrnicmp(pName->zString,zWord,n) == 0;
}
static int GenStateClassNameKeywordOk(const SyString *pName)
{
	/* The only two words PHL lexes as keywords that php lets name a class. */
	return GenStateNameIs(pName,"integer") || GenStateNameIs(pName,"boolean");
}
PH7_PRIVATE int PH7_IsClassNameToken(const SyToken *pTok)
{
	if( pTok == 0 ){
		return 0;
	}
	if( pTok->nType & PH7_TK_KEYWORD ){
		/* `int`, `self`, `object`... are keywords here and identifiers in php's
		 * scanner, which hands them to its compiler to refuse as RESERVED names --
		 * so they name a class far enough to be refused that way. `static` is a
		 * keyword in php too. */
		return GenStateClassNameKeywordOk(&pTok->sData)
			|| (PH7_IsReservedClassName(&pTok->sData) && !GenStateNameIs(&pTok->sData,"static"));
	}
	if( (pTok->nType & PH7_TK_ID) == 0 ){
		return 0;
	}
	if( pTok->nType & PH7_TK_OP ){
		/* php's alpha-stream operators — `and`, `or`, `xor`, `new`, `clone`,
		 * `instanceof` — are keywords in its scanner and cannot be identifiers.
		 * They reach here carrying both flags, and were accepted as names. */
		return 0;
	}
	/* The words php reserves that PHL lexes as identifiers: `callable`,
	 * `readonly`, `__halt_compiler`, the magic constants. */
	return PH7_ReservedWordKind(pTok) == PH7_RSV_NONE;
}
/*
 * php's zend_is_reserved_class_name: a word its scanner DOES hand over as an
 * identifier but its compiler refuses to name a class with. The check is
 * case-insensitive and the refusal quotes the name as WRITTEN.
 */
PH7_PRIVATE int PH7_IsReservedClassName(const SyString *pName)
{
	static const char *const azReserved[] = {
		"bool", "int", "float", "string", "null", "false", "true", "void",
		"never", "iterable", "object", "mixed", "self", "parent", "static"
	};
	sxu32 i;
	for( i = 0 ; i < SX_ARRAYSIZE(azReserved) ; ++i ){
		if( GenStateNameIs(pName,azReserved[i]) ){
			return 1;
		}
	}
	return 0;
}
/*
 * Check if the given keyword is in fact a PHP language construct.
 * Return TRUE on success. FALSE otheriwse.
 */
static int GenStateisLangConstruct(sxu32 nKeyword)
{
	int rc;
	rc = PH7_IsLangConstruct(nKeyword,TRUE);
	if( rc == FALSE ){
		if( nKeyword == PH7_TKWRD_SELF || nKeyword == PH7_TKWRD_PARENT || nKeyword == PH7_TKWRD_STATIC
			|| nKeyword == PH7_TKWRD_YIELD
			/* `match` is an EXPRESSION, and php takes an expression statement made of
			 * one: `match (true) { ... };` is how a dispatch table is written when the
			 * answer is not wanted. Without this the statement dispatcher refused the
			 * keyword outright, and Doctrine's DQL parser -- which dispatches its tree
			 * walkers exactly that way -- did not compile. */
			|| nKeyword == PH7_TKWRD_MATCH
			/* php reserves NONE of `int`/`integer`/`bool`/`boolean`/`float`/
			 * `string`/`object`: its scanner hands every one of them back as a
			 * plain T_STRING, and only a TYPE position gives them a meaning. A
			 * statement that begins with one is therefore an ordinary expression
			 * -- `Integer::setModulo($id, $m);`, which is how phpseclib's
			 * BinaryField spells the class it imported under that name, and which
			 * this dispatcher answered `Unexpected keyword 'Integer'` for. The
			 * same word after `$x = ` already compiled, so only the STATEMENT head
			 * was refusing it. */
			|| nKeyword == PH7_TKWRD_INT || nKeyword == PH7_TKWRD_BOOL
			|| nKeyword == PH7_TKWRD_FLOAT || nKeyword == PH7_TKWRD_STRING
			|| nKeyword == PH7_TKWRD_OBJECT
			/*|| nKeyword == PH7_TKWRD_CLASS || nKeyword == PH7_TKWRD_FINAL || nKeyword == PH7_TKWRD_EXTENDS
			  || nKeyword == PH7_TKWRD_ABSTRACT || nKeyword == PH7_TKWRD_INTERFACE
			  || nKeyword == PH7_TKWRD_PUBLIC || nKeyword == PH7_TKWRD_PROTECTED
			  || nKeyword == PH7_TKWRD_PRIVATE || nKeyword == PH7_TKWRD_IMPLEMENTS
			*/
			){
				rc = TRUE;
		}
	}
	return rc;
}
/*
 * TRUE when the statement head is a keyword that opens no statement and starts
 * no expression -- `else`, `endwhile`, `case`, `public` -- which php's parser
 * refuses before anything else is asked of the statement.
 */
static int GenStateIsStrayKeyword(ph7_gen_state *pGen)
{
	sxu32 nKeyword;
	if( (pGen->pIn->nType & PH7_TK_KEYWORD) == 0 ){
		return FALSE;
	}
	nKeyword = (sxu32)SX_PTR_TO_INT(pGen->pIn->pUserData);
	return GenStateGetStatementHandler(nKeyword,(&pGen->pIn[1] < pGen->pEnd) ? &pGen->pIn[1] : 0) == 0
		&& GenStateisLangConstruct(nKeyword) == FALSE;
}
/*
 * Compile a PHP chunk.
 * If something goes wrong while compiling the PHP chunk,this function
 * takes care of generating the appropriate error message.
 */
/*
 * Update pGen->sPendingDoc for the statement whose first token is
 * pGen->pIn: when a docblock trivia is keyed to that token's index in
 * the chunk token set it becomes the pending docblock. An existing
 * pending docblock is LEFT in place otherwise: Zend keeps the last-seen
 * doc comment until a declaration consumes it, so a docblock survives
 * intervening non-declaration statements.
 */
/*
 * The first attribute group keyed to pTok -- the token right after it -- or 0. A group
 * keyed to a list's END (the `}` of a block, the end of the token stream) is one
 * nothing follows. pTok may be one past the stream's last token.
 */
PH7_PRIVATE ph7_trivia * PH7_GenAttrKeyedGroup(ph7_gen_state *pGen,SyToken *pTok)
{
	SyToken *pBase;
	ph7_trivia *aT = (ph7_trivia *)SySetBasePtr(&pGen->aTrivia);
	sxu32 n,nIdx;
	if( pGen->pTokenSet == 0 || pGen->pTokenSet != pGen->pTriviaSet || SySetUsed(&pGen->aTrivia) < 1 ){
		return 0;   /* (a re-tokenized span's indexes count in a set of its own) */
	}
	pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
	if( pTok < pBase || pTok > &pBase[SySetUsed(pGen->pTokenSet)] ){
		return 0;   /* a re-tokenized substream */
	}
	nIdx = (sxu32)(pTok - pBase);
	{
		/* the lexer appends the records in token order: the first keyed at or
		 * after nIdx, then each keyed to it (an expression asks per node) */
		sxu32 nLo = 0, nHi = SySetUsed(&pGen->aTrivia);
		while( nLo < nHi ){
			sxu32 nMid = nLo + (nHi - nLo) / 2;
			if( aT[nMid].nTokIdx < nIdx ){
				nLo = nMid + 1;
			}else{
				nHi = nMid;
			}
		}
		for( n = nLo ; n < SySetUsed(&pGen->aTrivia) && aT[n].nTokIdx == nIdx ; n++ ){
			if( aT[n].iKind == PH7_TRIVIA_ATTR ){
				return &aT[n];
			}
		}
	}
	return 0;
}
/*
 * An attribute group written where a declaration's grammar takes none (`function
 * f #[A] ()`, `int #[A] $a`): php's parser names its `#[`, wanting what that
 * position wanted. Answers 1 with *pRc when the group keyed to pTok was refused.
 */
PH7_PRIVATE int PH7_GenAttrStrayAt(ph7_gen_state *pGen,SyToken *pTok,const char *zWant,sxi32 *pRc)
{
	ph7_trivia *pGroup = PH7_GenAttrKeyedGroup(pGen,pTok);
	if( pGroup == 0 ){
		return 0;
	}
	*pRc = PH7_GenCompileError(pGen,E_PARSE,pGroup->nLine,"syntax error, unexpected token \"#[\"%s%s",
		zWant ? ", expecting " : "",zWant ? zWant : "");
	return 1;
}
/*
 * An attribute group standing where a statement's operand was owed and none
 * came (`return #[A] ;`, `echo #[A] ;`): it can only open a closure there, and
 * php names the token after it wanting one. pTok is that token, or 0 for the
 * one just past the slice. Answers 1, with *pRc, when it refused.
 */
PH7_PRIVATE int PH7_GenOperandGroupRefused(ph7_gen_state *pGen,SyToken *pTok,sxi32 *pRc)
{
	SyToken *pAt = pTok;
	if( pAt == 0 && pGen->pTokenSet ){
		SyToken *pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
		if( pGen->pEnd >= pBase && pGen->pEnd < &pBase[SySetUsed(pGen->pTokenSet)] ){
			pAt = pGen->pEnd;
		}
	}
	if( pAt == 0 || SySetUsed(&pGen->aTrivia) < 1 || !PH7_GenAttrKeyedTo(pGen,pAt) ){
		return 0;
	}
	*pRc = PH7_GenSyntaxError(pGen,pAt,"\"function\" or \"fn\" or \"static\" or \"#[\"");
	return 1;
}
/*
 * A value owed and none written (`const A = ;`): php's error at the token there,
 * which wants a closure when only an attribute group stood before it
 * (`const A = #[A] ;`). pTok is that token, or 0 for the one past the slice.
 */
PH7_PRIVATE sxi32 PH7_GenEmptyValueError(ph7_gen_state *pGen,SyToken *pTok)
{
	sxi32 rc;
	if( PH7_GenOperandGroupRefused(pGen,pTok,&rc) ){
		return rc;
	}
	return PH7_GenSyntaxError(pGen,pTok,0);
}
/* Whether an attribute group is keyed to pTok (PH7_GenAttrKeyedGroup). */
PH7_PRIVATE int PH7_GenAttrKeyedTo(ph7_gen_state *pGen,SyToken *pTok)
{
	return PH7_GenAttrKeyedGroup(pGen,pTok) != 0;
}
PH7_PRIVATE void GenStateSetPendingDoc(ph7_gen_state *pGen)
{
	SyToken *pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
	ph7_trivia *aT = (ph7_trivia *)SySetBasePtr(&pGen->aTrivia);
	sxu32 nT = SySetUsed(&pGen->aTrivia);
	sxu32 nIdx, n;
	if( nT < 1 || pGen->pTokenSet == 0 || pGen->pTokenSet != pGen->pTriviaSet
	 || pGen->pIn < pBase || pGen->pIn >= &pBase[SySetUsed(pGen->pTokenSet)] ){
		/* Re-tokenized substream (string interpolation, synthesized code):
		 * indexes do not map to the sidecar */
		return;
	}
	nIdx = (sxu32)(pGen->pIn - pBase);
	/* Attributes must be adjacent to their declaration (unlike docblocks):
	 * reset at every boundary, then collect the groups keyed to this token. */
	SySetReset(&pGen->aPendingAttrs);
	for( n = 0 ; n < nT ; n++ ){
		if( aT[n].nTokIdx != nIdx ){
			continue;
		}
		if( aT[n].iKind == PH7_TRIVIA_DOC ){
			pGen->sPendingDoc = aT[n].sText;
		}else if( aT[n].iKind == PH7_TRIVIA_ATTR ){
			SySetPut(&pGen->aPendingAttrs,(const void *)&aT[n]);
		}
	}
}
/*
 * php's lexer keeps the LAST doc comment it read pending until a declaration takes
 * it, so one written inside an expression counts too: before the `function` of
 * `$f = function(){}`, before the `$b` of `public $a, $b`, before the `Y` of
 * `const X = 1, Y = 2`. The statement-start binding
 * above cannot see those; a declaration that starts mid-statement asks for the doc
 * keyed to its own first token here, which replaces whatever was pending.
 */
PH7_PRIVATE void GenStateDocAt(ph7_gen_state *pGen,SyToken *pTok)
{
	SyToken *pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
	ph7_trivia *aT = (ph7_trivia *)SySetBasePtr(&pGen->aTrivia);
	sxu32 nT = SySetUsed(&pGen->aTrivia);
	sxu32 nIdx, n;
	if( nT < 1 || pTok == 0 || pGen->pTokenSet == 0 || pGen->pTokenSet != pGen->pTriviaSet
	 || pTok < pBase || pTok >= &pBase[SySetUsed(pGen->pTokenSet)] ){
		return;
	}
	nIdx = (sxu32)(pTok - pBase);
	for( n = 0 ; n < nT ; n++ ){
		if( aT[n].nTokIdx == nIdx && aT[n].iKind == PH7_TRIVIA_DOC ){
			pGen->sPendingDoc = aT[n].sText;
		}
	}
}
/*
 * Hand the pending docblock (if any) to a declaration: duplicate it into
 * the VM allocator (the raw script buffer dies after compilation) and
 * clear the pending slot so sibling declarations do not inherit it.
 */
PH7_PRIVATE void GenStateConsumeDoc(ph7_gen_state *pGen,SyString *pOut)
{
	char *zDup;
	if( SyStringLength(&pGen->sPendingDoc) < 1 ){
		return;
	}
	zDup = SyMemBackendStrDup(&pGen->pVm->sAllocator,
		SyStringData(&pGen->sPendingDoc),SyStringLength(&pGen->sPendingDoc));
	if( zDup ){
		SyStringInitFromBuf(pOut,zDup,SyStringLength(&pGen->sPendingDoc));
	}
	SyStringInitFromBuf(&pGen->sPendingDoc,0,0);
}
/*
 * The innermost bracket an attribute group's RAW text leaves open, when an
 * attribute nested in it (`#[A(1, #[B`) is still open at the end: php's scanner
 * keeps one bracket stack and counts `#[` as a `[` on it, but the group's own
 * tokens never show the nested group -- it is re-read as trivia of its own. Strings
 * and comments are skipped as the lexer skips them. Answers 0 when no nested group
 * is open, and the tokens then answer as before.
 */
static int GenStateAttrNestedOpen(const ph7_trivia *pTrivia,char *pcOpen,sxu32 *pnLine)
{
	const char *z = SyStringData(&pTrivia->sText);
	const char *zEnd = &z[SyStringLength(&pTrivia->sText)];
	char aC[64];
	sxu32 aL[64];
	int aGroup[64];
	int nOpen = 0,nDeep = 0,nGroups = 0;
	sxu32 nLine = pTrivia->nLine;
	while( z < zEnd ){
		char c = z[0];
		if( c == '\n' ){
			nLine++;
			z++;
		}else if( c == '\'' || c == '"' ){
			for( z++ ; z < zEnd && z[0] != c ; z++ ){
				if( z[0] == '\\' && &z[1] < zEnd ){
					z++;
				}
				if( z[0] == '\n' ){
					nLine++;
				}
			}
			z++;
		}else if( c == '#' && &z[1] < zEnd && z[1] == '[' ){
			if( nOpen < (int)SX_ARRAYSIZE(aC) ){
				aC[nOpen] = '[';
				aL[nOpen] = nLine;
				aGroup[nOpen] = 1;
				nOpen++;
				nGroups++;
			}else{
				nDeep++;
			}
			z += 2;
		}else if( c == '#' || (c == '/' && &z[1] < zEnd && z[1] == '/') ){
			while( z < zEnd && z[0] != '\n' ){
				z++;
			}
		}else if( c == '/' && &z[1] < zEnd && z[1] == '*' ){
			for( z += 2 ; z < zEnd && !(z[0] == '*' && &z[1] < zEnd && z[1] == '/') ; z++ ){
				if( z[0] == '\n' ){
					nLine++;
				}
			}
			z += 2;
		}else{
			if( c == '(' || c == '[' || c == '{' ){
				if( nOpen < (int)SX_ARRAYSIZE(aC) ){
					aC[nOpen] = c;
					aL[nOpen] = nLine;
					aGroup[nOpen] = 0;
					nOpen++;
				}else{
					nDeep++;
				}
			}else if( c == ')' || c == ']' || c == '}' ){
				if( nDeep > 0 ){
					nDeep--;
				}else if( nOpen > 0 ){
					nOpen--;
					nGroups -= aGroup[nOpen];
				}
			}
			z++;
		}
	}
	if( nOpen == 0 || nDeep > 0 || nGroups < 1 ){
		return 0;
	}
	*pcOpen = aC[nOpen-1];
	*pnLine = aL[nOpen-1];
	return 1;
}
/*
 * An attribute's argument list that the input ended inside ([pIn,pEnd): what follows
 * its `(`). The `;` rule and the element probe are a closed list's (see below); past
 * them, the end of the file is refused at its innermost open bracket -- a nested
 * group's, when one is still open (GenStateAttrNestedOpen).
 */
static sxi32 GenStateAttrArgsToEnd(ph7_gen_state *pGen,const ph7_trivia *pTrivia,SyToken *pIn,SyToken *pEnd)
{
	SyToken *apOpen[64];
	SyToken *pTok,*pSemi,*pBad = 0,*pBadTop = 0;
	sxu32 nOpen = 1,nBr = 0;
	sxi32 rc;
	/* The scanner's bracket stack, the list's own `(` at its bottom: a closer that
	 * does not match the innermost open bracket is refused where it stands (php's
	 * lexer, so after any parse error before it), and the stack left at the end
	 * names the innermost bracket the file leaves open. */
	apOpen[0] = &pIn[-1];
	for( pTok = pIn ; pTok < pEnd ; pTok++ ){
		if( pTok->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
			if( nOpen < SX_ARRAYSIZE(apOpen) ){
				apOpen[nOpen] = pTok;
			}
			nOpen++;
		}else if( pTok->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			SyToken *pTop = apOpen[(nOpen <= SX_ARRAYSIZE(apOpen) ? nOpen : SX_ARRAYSIZE(apOpen)) - 1];
			char cOpen = pTop->sData.zString[0];
			char cClose = pTok->sData.zString[0];
			if( (cOpen == '(' && cClose != ')') || (cOpen == '[' && cClose != ']')
			 || (cOpen == '{' && cClose != '}') ){
				pBad = pTok;
				pBadTop = pTop;
				break;
			}
			nOpen--;
		}
	}
	if( pBad ){
		pEnd = pBad;
	}
	for( pSemi = pIn ; pSemi < pEnd ; pSemi++ ){
		if( pSemi->nType & PH7_TK_OCB ){
			nBr++;
		}else if( (pSemi->nType & PH7_TK_CCB) && nBr > 0 ){
			nBr--;
		}else if( nBr == 0 && (pSemi->nType & PH7_TK_SEMI) ){
			break;
		}
	}
	rc = PH7_GenProbeListElements(&(*pGen),pIn,pSemi,PH7_PROBE_SPLIT_COMMA|PH7_PROBE_LABELS,"\")\"");
	if( rc != SXRET_OK ){
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	if( pSemi < pEnd ){
		rc = PH7_GenSyntaxError(pGen,pSemi,pSemi == pIn ? 0 : "\")\"");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	if( pBad ){
		if( pBad->nLine != pBadTop->nLine ){
			rc = PH7_GenCompileError(pGen,E_PARSE,pBad->nLine,"Unclosed '%c' on line %u does not match '%c'",
				pBadTop->sData.zString[0],pBadTop->nLine,pBad->sData.zString[0]);
		}else{
			rc = PH7_GenCompileError(pGen,E_PARSE,pBad->nLine,"Unclosed '%c' does not match '%c'",
				pBadTop->sData.zString[0],pBad->sData.zString[0]);
		}
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	pTok = apOpen[(nOpen <= SX_ARRAYSIZE(apOpen) ? nOpen : SX_ARRAYSIZE(apOpen)) - 1];
	{
		char cOpen = pTok->sData.zString[0];
		sxu32 nOpenLine = pTok->nLine;
		(void)GenStateAttrNestedOpen(pTrivia,&cOpen,&nOpenLine);
		if( pGen->nChunkEofLine > nOpenLine ){
			rc = PH7_GenCompileError(pGen,E_PARSE,pGen->nChunkEofLine,"Unclosed '%c' on line %u",
				cOpen,nOpenLine);
		}else{
			rc = PH7_GenCompileError(pGen,E_PARSE,nOpenLine,"Unclosed '%c'",cOpen);
		}
	}
	return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
}
/*
 * php's grammar for an attribute group, `#[ A, B(...), ]`: one attribute or more,
 * each a class name and an optional argument list, comma-separated with an
 * optional trailing comma. The lexer keeps the group as trivia, so its grammar is
 * judged here: a token out of place is named -- wanting the group's `]` where it
 * could have closed, nothing where only a name could stand first -- an empty
 * group names its `]`, and an argument list the `]` cuts short is the scanner's
 * crossing. [pIn,pEnd) is the group re-tokenized, pGen->pTokenSet its set.
 * Answers SXRET_OK when the group is sound.
 */
static sxi32 GenStateAttrGroupRefused(ph7_gen_state *pGen,ph7_trivia *pTrivia,SyToken *pIn,SyToken *pEnd)
{
	SyToken *p = pIn;
	int bFirst = 1;
	sxu32 nCloseLine = pTrivia->nLine;
	sxu32 n;
	sxi32 rc;
	for( n = 0 ; n < SyStringLength(&pTrivia->sText) ; n++ ){
		if( SyStringData(&pTrivia->sText)[n] == '\n' ){
			nCloseLine++;
		}
	}
	for(;;){
		if( p >= pEnd ){
			if( bFirst ){
				rc = PH7_GenCompileError(pGen,E_PARSE,nCloseLine,"syntax error, unexpected token \"]\"");
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			return SXRET_OK;   /* a trailing comma */
		}
		if( p->nType & PH7_TK_NSSEP ){
			p++;
		}else if( p < pEnd && PH7_ReservedWordKind(p) != PH7_RSV_NONE && PH7_ReservedWordKind(p) != PH7_RSV_STATIC
		 && !(&p[1] < pEnd && (p[1].nType & PH7_TK_NSSEP) && GenStateTokensGlued(p,&p[1])) ){
			/* a bare reserved word names no class (`#[default]`); `static` is
			 * php's class_name, `\default` and `default\A` are names */
			rc = PH7_GenSyntaxError(pGen,p,bFirst ? 0 : "\"]\"");
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( p >= pEnd || (p->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0 ){
			rc = PH7_GenSyntaxError(pGen,p < pEnd ? p : 0,bFirst ? 0 : "\"]\"");
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		p++;
		while( p < pEnd && (p->nType & PH7_TK_NSSEP) ){
			if( &p[1] >= pEnd || (p[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0 ){
				rc = PH7_GenSyntaxError(pGen,p,"\"]\"");   /* `A\]` */
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			p += 2;
		}
		if( p < pEnd && (p->nType & PH7_TK_LPAREN) ){
			SyToken *pClose;
			PH7_DelimitNestedTokens(&p[1],pEnd,PH7_TK_LPAREN,PH7_TK_RPAREN,&pClose);
			if( pClose >= pEnd && pTrivia->iCut == PH7_ATTR_CUT_IN_ARGS ){
				/* The input ended inside the argument list: php's parser reads the rest
				 * of the file as the call's arguments and names the first token they
				 * cannot take; when they stand up to the end, its scanner refuses the
				 * innermost bracket left open there. */
				return GenStateAttrArgsToEnd(&(*pGen),pTrivia,&p[1],pEnd);
			}
			if( pClose >= pEnd ){
				rc = p->nLine != nCloseLine
					? PH7_GenCompileError(pGen,E_PARSE,nCloseLine,"Unclosed '(' on line %u does not match ']'",p->nLine)
					: PH7_GenCompileError(pGen,E_PARSE,nCloseLine,"Unclosed '(' does not match ']'");
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			{
				/* `#[A(1 ; 2)]`: php's parser reads the arguments as a call's and
				 * stops on a `;` outside a closure's braces, once the arguments
				 * before it have stood */
				SyToken *pSemi;
				sxi32 nBr = 0;
				for( pSemi = &p[1] ; pSemi < pClose ; pSemi++ ){
					if( pSemi->nType & PH7_TK_OCB ){
						nBr++;
					}else if( (pSemi->nType & PH7_TK_CCB) && nBr > 0 ){
						nBr--;
					}else if( nBr == 0 && (pSemi->nType & PH7_TK_SEMI) ){
						break;
					}
				}
				if( pSemi < pClose ){
					rc = PH7_GenProbeListElements(&(*pGen),&p[1],pSemi,PH7_PROBE_SPLIT_COMMA,"\")\"");
					if( rc == SXRET_OK ){
						rc = PH7_GenSyntaxError(pGen,pSemi,(pSemi[-1].nType & PH7_TK_LPAREN) ? 0 : "\")\"");
					}
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
			}
			{
				/* `#[A(1,,2)]`, `#[A(b: , 1)]`, `#[A(b:)]`: an empty argument is php's
				 * parse error at the token in its place, before any of the attribute
				 * compiler's refusals below; a comma wants the `)` once an argument
				 * has been read, as a call's does; and an argument's syntax is read
				 * before them too (`#[A(a: 1, 2, 1 +)]`) */
				SyToken *pArg;
				sxi32 iLvl = 0;
				for( pArg = &p[1] ; pArg < pClose ; pArg++ ){
					if( iLvl == 0 && (pArg == &p[1] || (pArg[-1].nType & PH7_TK_COMMA)) ){
						if( pArg->nType & PH7_TK_COMMA ){
							rc = PH7_GenSyntaxError(pGen,pArg,pArg == &p[1] ? 0 : "\")\"");
							return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
						}
						if( (pArg->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) && &pArg[1] < pClose
						 && (pArg[1].nType & PH7_TK_COLON)
						 && (&pArg[2] == pClose || (pArg[2].nType & PH7_TK_COMMA)) ){
							rc = PH7_GenSyntaxError(pGen,&pArg[2],0);
							return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
						}
						if( (pArg->nType & PH7_TK_ELLIPSIS) && (&pArg[1] == pClose || (pArg[1].nType & PH7_TK_COMMA))
						 && !(pArg == &p[1] && &pArg[1] == pClose) ){
							/* `#[A(1, ...)]`, `#[A(..., 1)]`: the callable form is a whole
							 * list, and php names the token after it */
							rc = PH7_GenSyntaxError(pGen,&pArg[1],0);
							return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
						}
					}
					if( pArg->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
						iLvl++;
					}else if( pArg->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
						iLvl--;
					}
				}
				rc = PH7_GenProbeListElements(&(*pGen),&p[1],pClose,PH7_PROBE_SPLIT_COMMA|PH7_PROBE_LABELS,"\")\"");
				if( rc != SXRET_OK ){
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
			}
			if( !pGen->bAttrParseOnly ){
				/* `#[A(...$a)]`: php's attribute compiler refuses an unpacking where an
				 * argument opens, at the list's own level (a first-class callable
				 * deeper, `strlen(...)`, is no argument of the attribute) */
				SyToken *pArg;
				SyToken *apNamed[16];
				sxi32 iLvl = 0, nNamed = 0, k;
				for( pArg = &p[1] ; pArg < pClose ; pArg++ ){
					int bStart = iLvl == 0 && (pArg == &p[1] || (pArg[-1].nType & PH7_TK_COMMA));
					if( bStart && (pArg->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) && &pArg[1] < pClose
					 && (pArg[1].nType & PH7_TK_COLON) ){
						/* a named argument: its name once only (`#[A(a: 1, a: 2)]`) */
						for( k = 0 ; k < nNamed ; k++ ){
							if( apNamed[k]->sData.nByte == pArg->sData.nByte
							 && SyMemcmp(apNamed[k]->sData.zString,pArg->sData.zString,pArg->sData.nByte) == 0 ){
								rc = PH7_GenCompileError(pGen,E_ERROR,pArg->nLine,
									"Duplicate named parameter $%z",&pArg->sData);
								return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
							}
						}
						if( nNamed < (sxi32)SX_ARRAYSIZE(apNamed) ){
							apNamed[nNamed++] = pArg;
						}
					}else if( bStart && nNamed > 0 && (pArg->nType & PH7_TK_ELLIPSIS) == 0 ){
						/* `#[A(a: 1, 2)]` */
						rc = PH7_GenCompileError(pGen,E_ERROR,pArg->nLine,
							"Cannot use positional argument after named argument");
						return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					}
					if( pArg->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
						iLvl++;
					}else if( pArg->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
						iLvl--;
					}else if( iLvl == 0 && (pArg->nType & PH7_TK_ELLIPSIS)
					 && (pArg == &p[1] || (pArg[-1].nType & PH7_TK_COMMA)) ){
						rc = PH7_GenCompileError(pGen,E_ERROR,pArg->nLine,&pArg[1] == pClose
							? "Cannot create Closure as attribute argument"   /* `#[A(...)]` */
							: "Cannot use unpacking in attribute argument list");
						return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					}
				}
			}
			p = &pClose[1];
		}
		if( p >= pEnd ){
			return SXRET_OK;
		}
		if( (p->nType & PH7_TK_COMMA) == 0 ){
			rc = PH7_GenSyntaxError(pGen,p,"\"]\"");
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		p++;
		bFirst = 0;
	}
}
/*
 * An attribute group the input never closed (lex.c LexAttrGroupWalk cut it where
 * php's grammar for it stops): php's parse error for it, which comes before the
 * chunk compiles -- the group's own tokens first (`#[A(1,,2)` names the comma),
 * then the token it stopped at, wanting the `]` (`#[A function` names `function`)
 * or, where only a first name could stand, nothing (`#[1`); the end of the file
 * with the group sound so far is the scanner's `Unclosed '['`. Answers SXRET_OK
 * when the chunk has no such group.
 */
static sxi32 GenStateAttrCutRefused(ph7_gen_state *pGen)
{
	ph7_trivia *aT = (ph7_trivia *)SySetBasePtr(&pGen->aTrivia);
	ph7_trivia *pCut = 0;
	SyToken *pBase,*pTok;
	sxu32 n,nErr = pGen->nErr;
	sxi32 rc;
	for( n = 0 ; n < SySetUsed(&pGen->aTrivia) ; n++ ){
		if( aT[n].iKind == PH7_TRIVIA_ATTR && aT[n].iCut ){
			pCut = &aT[n];
			break;
		}
	}
	if( pGen->pTokenSet == 0 || pGen->pTokenSet != pGen->pTriviaSet ){
		return SXRET_OK;
	}
	if( pCut == 0 && pGen->bChunkLast ){
		/* A closed group standing after the file's last token (`#[A(1 ; 2)]` then the
		 * end): php's parser reads its grammar before it meets the end of the file,
		 * so a fault there is named first -- the attribute compiler's refusals come
		 * after the parse, and lose to the end of the file. */
		for( n = 0 ; n < SySetUsed(&pGen->aTrivia) ; n++ ){
			ph7_trivia *pT = &aT[n];
			if( pT->iKind != PH7_TRIVIA_ATTR || pT->nTokIdx < SySetUsed(pGen->pTokenSet) ){
				continue;
			}
			pGen->bAttrParseOnly = 1;
			if( SyStringLength(&pT->sText) < 1 ){
				rc = GenStateAttrGroupRefused(&(*pGen),pT,0,0);
			}else{
				SySet sToken,*pSavedTokens = pGen->pTokenSet;
				SyToken *pSavedIn = pGen->pIn,*pSavedEnd = pGen->pEnd;
				sxi8 bSavedAtEof = pGen->bChunkAtEof;
				SySetInit(&sToken,&pGen->pVm->sAllocator,sizeof(SyToken));
				PH7_TokenizePHP(SyStringData(&pT->sText),SyStringLength(&pT->sText),pT->nLine,&sToken,0);
				rc = SXRET_OK;
				if( SySetUsed(&sToken) > 0 ){
					SyToken *pIn = (SyToken *)SySetBasePtr(&sToken);
					pGen->pTokenSet = &sToken;
					pGen->bChunkAtEof = 0;
					rc = GenStateAttrGroupRefused(&(*pGen),pT,pIn,&pIn[SySetUsed(&sToken)]);
					pGen->pTokenSet = pSavedTokens;
					pGen->pIn = pSavedIn;
					pGen->pEnd = pSavedEnd;
					pGen->bChunkAtEof = bSavedAtEof;
				}
				SySetRelease(&sToken);
			}
			pGen->bAttrParseOnly = 0;
			if( rc == SXERR_ABORT || pGen->nErr != nErr ){
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}
		return SXRET_OK;
	}
	if( pCut == 0 ){
		return SXRET_OK;
	}
	if( pCut->iCut != PH7_ATTR_CUT_WANT_NAME && SyStringLength(&pCut->sText) > 0 ){
		SySet sToken,*pSavedTokens = pGen->pTokenSet;
		SyToken *pSavedIn = pGen->pIn,*pSavedEnd = pGen->pEnd;
		sxi8 bSavedAtEof = pGen->bChunkAtEof;
		SySetInit(&sToken,&pGen->pVm->sAllocator,sizeof(SyToken));
		PH7_TokenizePHP(SyStringData(&pCut->sText),SyStringLength(&pCut->sText),pCut->nLine,&sToken,0);
		rc = SXRET_OK;
		if( SySetUsed(&sToken) > 0 ){
			SyToken *pIn = (SyToken *)SySetBasePtr(&sToken);
			pGen->pTokenSet = &sToken;
			pGen->bChunkAtEof = 0;
			rc = GenStateAttrGroupRefused(&(*pGen),pCut,pIn,&pIn[SySetUsed(&sToken)]);
			pGen->pTokenSet = pSavedTokens;
			pGen->pIn = pSavedIn;
			pGen->pEnd = pSavedEnd;
			pGen->bChunkAtEof = bSavedAtEof;
		}
		SySetRelease(&sToken);
		if( rc == SXERR_ABORT || pGen->nErr != nErr ){
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
	}
	if( pCut->iCut != PH7_ATTR_CUT_AT_END && pCut < &aT[SySetUsed(&pGen->aTrivia) - 1] ){
		/* `#[A(1) #[B]`: the walk stopped at another group's `#[`, which the lexer
		 * took as that group -- php's parser is handed the `#[` token there */
		ph7_trivia *pNext;
		for( pNext = &pCut[1] ; pNext < &aT[SySetUsed(&pGen->aTrivia)] ; pNext++ ){
			if( pNext->nTokIdx != pCut->nTokIdx ){
				break;
			}
			if( pNext->iKind == PH7_TRIVIA_ATTR ){
				return PH7_GenCompileError(pGen,E_PARSE,pNext->nLine,
					pCut->iCut == PH7_ATTR_CUT_WANT_NAME ? "syntax error, unexpected token \"#[\""
					: "syntax error, unexpected token \"#[\", expecting \"]\"");
			}
		}
	}
	pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
	pTok = pCut->nTokIdx < SySetUsed(pGen->pTokenSet) ? &pBase[pCut->nTokIdx] : 0;
	if( pTok == 0 && pGen->bChunkLast ){
		if( pGen->nChunkEofLine > pCut->nLine ){
			return PH7_GenCompileError(pGen,E_PARSE,pGen->nChunkEofLine,"Unclosed '[' on line %u",pCut->nLine);
		}
		return PH7_GenCompileError(pGen,E_PARSE,pCut->nLine,"Unclosed '['");
	}
	if( pTok && (pTok->nType & (PH7_TK_RPAREN|PH7_TK_CCB)) ){
		/* `#[A}`, `#[A)`: the group's `[` is the innermost bracket php's scanner
		 * holds, and it refuses the closer before its parser stops there -- unless
		 * a closer before the group was refused first */
		SyToken *pBad = 0;
		char cTop = 0;
		sxu32 nTopLine = 0;
		char cClose = (pTok->nType & PH7_TK_RPAREN) ? ')' : '}';
		if( pTok > pBase && GenFirstRefusedCloser(pGen,&pTok[-1],&pBad,&cTop,&nTopLine) ){
			return PH7_GenUnmatchedCloser(pGen,pBad);
		}
		if( pTok->nLine != pCut->nLine ){
			return PH7_GenCompileError(pGen,E_PARSE,pTok->nLine,
				"Unclosed '[' on line %u does not match '%c'",pCut->nLine,cClose);
		}
		return PH7_GenCompileError(pGen,E_PARSE,pTok->nLine,"Unclosed '[' does not match '%c'",cClose);
	}
	return PH7_GenSyntaxError(pGen,pTok,pCut->iCut == PH7_ATTR_CUT_WANT_NAME ? 0 : "\"]\"");
}
/*
 * Compile one recorded #[...] attribute group (the span between the group
 * delimiters) into ph7_attribute records appended to pOut. The span is
 * duplicated into the VM allocator FIRST (compiled bytecode and interned
 * names may point into the token text, which must outlive the raw script
 * buffer), then re-tokenized on its own. Each argument expression compiles
 * with the container-swap idiom into its own OP_DONE-terminated set,
 * evaluated lazily at ReflectionAttribute time (PHP semantics).
 */
static sxi32 GenStateCompileAttrSpan(ph7_gen_state *pGen,ph7_trivia *pTrivia,SySet *pOut)
{
	SySet *pToken,*pSavedTokens;
	sxi8 bSavedAtEof;
	SyToken *pIn, *pEnd, *pSavedIn, *pSavedEnd;
	char *zSpan;
	sxi32 rc = SXRET_OK;
	if( SyStringLength(&pTrivia->sText) < 1 ){
		/* `#[]`: php's parser names the `]` where an attribute belongs */
		rc = GenStateAttrGroupRefused(&(*pGen),pTrivia,0,0);
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
	}
	zSpan = SyMemBackendStrDup(&pGen->pVm->sAllocator,
		SyStringData(&pTrivia->sText),SyStringLength(&pTrivia->sText));
	if( zSpan == 0 ){
		return SXRET_OK;
	}
	/* The token set must outlive compilation too: interned operands may
	 * reference token payloads. Pool-allocated, never released — bounded by
	 * the number of attribute declarations in the program. */
	pToken = (SySet *)SyMemBackendPoolAlloc(&pGen->pVm->sAllocator,sizeof(SySet));
	if( pToken == 0 ){
		return SXRET_OK;
	}
	SySetInit(pToken,&pGen->pVm->sAllocator,sizeof(SyToken));
	PH7_TokenizePHP(zSpan,SyStringLength(&pTrivia->sText),pTrivia->nLine,pToken,0);
	/* It lives as long as the program, and a group is usually a name or two:
	 * keep its tokens, not the set's opening capacity (~280 bytes for one
	 * token -- what made each eval() of an attributed closure cost half as
	 * much again as php's). Before any pointer into it is taken. */
	SySetShrinkToFit(pToken);
	pIn = (SyToken *)SySetBasePtr(pToken);
	pEnd = &pIn[SySetUsed(pToken)];
	pSavedIn = pGen->pIn;
	pSavedEnd = pGen->pEnd;
	/* The group's tokens are its own set: the error namer reads a token's
	 * neighbours (`$` and its name, the `)` after an operand) through
	 * pTokenSet, and the set's end is no end of the FILE. */
	pSavedTokens = pGen->pTokenSet;
	bSavedAtEof = pGen->bChunkAtEof;
	pGen->pTokenSet = pToken;
	pGen->bChunkAtEof = 0;
	rc = GenStateAttrGroupRefused(&(*pGen),pTrivia,pIn,pEnd);
	if( rc != SXRET_OK ){
		pGen->pIn = pSavedIn;
		pGen->pEnd = pSavedEnd;
		pGen->pTokenSet = pSavedTokens;
		pGen->bChunkAtEof = bSavedAtEof;
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
	}
	while( pIn < pEnd ){
		ph7_attribute sAttr;
		SyBlob sFQN;
		int bAbsolute = 0;
		if( PH7_GenFqScopeWordRefused(pGen,pIn,pEnd,&rc) ){
			break;   /* `#[\self]` */
		}
		SyZero(&sAttr,sizeof(sAttr));
		SySetInit(&sAttr.aArgs,&pGen->pVm->sAllocator,sizeof(ph7_attr_arg));
		sAttr.nLine = pIn->nLine;
		if( pIn->nType & PH7_TK_NSSEP ){
			bAbsolute = 1;
			pIn++;
		}
		SyBlobInit(&sFQN,&pGen->pVm->sAllocator);
		/* `#[namespace\Attr]` — the current namespace, absolute from there. */
		if( !bAbsolute && GenStateNsRelPrefix(pGen,&pIn,pEnd,&sFQN) ){
			bAbsolute = 1;
		}
		while( pIn < pEnd && (pIn->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
			SyBlobAppend(&sFQN,pIn->sData.zString,pIn->sData.nByte);
			pIn++;
			if( pIn < pEnd && (pIn->nType & PH7_TK_NSSEP) ){
				SyBlobAppend(&sFQN,"\\",1);
				pIn++;
				continue;
			}
			break;
		}
		if( SyBlobLength(&sFQN) < 1 ){
			/* Malformed group: stop quietly (the group was inert trivia before
			 * this feature; never turn it into a new fatal) */
			SyBlobRelease(&sFQN);
			break;
		}
		/* Resolve to an FQN: absolute names verbatim; else use-import alias,
		 * else current-namespace prefix (PHP attribute name resolution) */
		{
			const char *zName = (const char *)SyBlobData(&sFQN);
			sxu32 nName = SyBlobLength(&sFQN);
			char *zDup = 0;
			if( !bAbsolute && nName == sizeof("static")-1 && SyStrnicmp(zName,"static",nName) == 0 ){
				/* php's token for it, `static` however it was spelled */
				zName = "static";
				bAbsolute = 1;
			}else if( !bAbsolute && ( (nName == sizeof("self")-1 && SyStrnicmp(zName,"self",nName) == 0)
			 || (nName == sizeof("parent")-1 && SyStrnicmp(zName,"parent",nName) == 0) ) ){
				bAbsolute = 1;   /* a scope word resolves to nothing: kept as written */
			}
			if( !bAbsolute ){
				/* An attribute name resolves exactly the way every other class name
				 * does -- the LEADING segment through the use imports, else the
				 * current-namespace prefix. This looked the WHOLE qualified string up
				 * in the import table, which can never match a single-segment alias,
				 * and then prefixed the namespace anyway: `use Vv as Rule;` with
				 * `#[Rule\\A]` asked for `App\\Rule\\A` and got
				 * `Attribute class ... not found`. It is the same mistake
				 * GenStateResolveName was written to fix for the other name positions,
				 * so it is that function's job here too. */
				SyBlob sTmp;
				SyString sRaw;
				SyStringInitFromBuf(&sRaw,zName,nName);
				SyBlobInit(&sTmp,&pGen->pVm->sAllocator);
				GenStateResolveName(&(*pGen),&sRaw,&sTmp);
				if( SyBlobLength(&sTmp) > 0 ){
					zDup = SyMemBackendStrDup(&pGen->pVm->sAllocator,
						(const char *)SyBlobData(&sTmp),SyBlobLength(&sTmp));
					if( zDup ){
						SyStringInitFromBuf(&sAttr.sName,zDup,SyBlobLength(&sTmp));
					}
				}
				SyBlobRelease(&sTmp);
			}
			if( SyStringLength(&sAttr.sName) < 1 ){
				zDup = SyMemBackendStrDup(&pGen->pVm->sAllocator,zName,nName);
				if( zDup ){
					SyStringInitFromBuf(&sAttr.sName,zDup,nName);
				}
			}
		}
		SyBlobRelease(&sFQN);
		if( pIn < pEnd && (pIn->nType & PH7_TK_LPAREN) ){
			SyToken *pArgsEnd;
			pIn++;
			PH7_DelimitNestedTokens(pIn,pEnd,PH7_TK_LPAREN,PH7_TK_RPAREN,&pArgsEnd);
			while( pIn < pArgsEnd ){
				SyToken *pArgStart = pIn, *pArgStop = pIn;
				sxi32 iDepth = 0;
				ph7_attr_arg sArgRec;
				while( pArgStop < pArgsEnd ){
					if( pArgStop->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
						iDepth++;
					}else if( pArgStop->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
						iDepth--;
					}else if( (pArgStop->nType & PH7_TK_COMMA) && iDepth == 0 ){
						break;
					}
					pArgStop++;
				}
				SyZero(&sArgRec,sizeof(sArgRec));
				SySetInit(&sArgRec.aByteCode,&pGen->pVm->sAllocator,sizeof(VmInstr));
				if( pArgStart < pArgStop && (pArgStart->nType & (PH7_TK_ID|PH7_TK_KEYWORD))
				 && &pArgStart[1] < pArgStop && (pArgStart[1].nType & PH7_TK_COLON) ){
					char *zN = SyMemBackendStrDup(&pGen->pVm->sAllocator,
						pArgStart->sData.zString,pArgStart->sData.nByte);
					if( zN ){
						SyStringInitFromBuf(&sArgRec.sName,zN,pArgStart->sData.nByte);
					}
					pArgStart += 2;
				}
				if( pArgStart < pArgStop ){
					SySet *pInstrContainer;
					const char *zCErr;
					pGen->pIn = pArgStart;
					pGen->pEnd = pArgStop;
					/* An attribute argument is a constant expression -- php applies the
					 * same rules it applies to a class constant, `new` excepted (an
					 * attribute argument takes one). This is the argument's own rule,
					 * not the malformed-group case a few lines up, so it IS a fatal. */
					zCErr = PH7_GenStateConstExprError(pGen,1,"\")\"");
					if( zCErr ){
						rc = PH7_GenCompileError(pGen,E_ERROR,pArgStart->nLine,"%s",zCErr);
						pGen->pIn = pSavedIn;
						pGen->pEnd = pSavedEnd;
						pGen->pTokenSet = pSavedTokens;
						pGen->bChunkAtEof = bSavedAtEof;
						return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
					}
					pInstrContainer = PH7_VmGetByteCodeContainer(pGen->pVm);
					PH7_VmSetByteCodeContainer(pGen->pVm,&sArgRec.aByteCode);
					{
						/* a stray token: php wants the argument list's `)` */
						const char *zSaveCloser = pGen->zClauseCloser;
						pGen->zClauseCloser = "\")\"";
						pGen->nConstExpr++;
						rc = PH7_CompileExpr(&(*pGen),EXPR_FLAG_COMMA_STATEMENT,0);
						pGen->nConstExpr--;
						pGen->zClauseCloser = zSaveCloser;
					}
					PH7_GenMarkConstExpr(&(*pGen),0);
					PH7_VmEmitInstr(pGen->pVm,PH7_OP_DONE,1,0,0,0);
					PH7_VmSetByteCodeContainer(pGen->pVm,pInstrContainer);
					if( rc == SXERR_ABORT ){
						pGen->pIn = pSavedIn;
						pGen->pEnd = pSavedEnd;
						pGen->pTokenSet = pSavedTokens;
						pGen->bChunkAtEof = bSavedAtEof;
						return SXERR_ABORT;
					}
					SySetPut(&sAttr.aArgs,(const void *)&sArgRec);
				}
				pIn = pArgStop;
				if( pIn < pArgsEnd && (pIn->nType & PH7_TK_COMMA) ){
					pIn++;
				}
			}
			pIn = (pArgsEnd < pEnd) ? &pArgsEnd[1] : pEnd;
		}
		SySetPut(pOut,(const void *)&sAttr);
		if( pIn < pEnd && (pIn->nType & PH7_TK_COMMA) ){
			pIn++;
			continue;
		}
		break;
	}
	pGen->pIn = pSavedIn;
	pGen->pEnd = pSavedEnd;
	pGen->pTokenSet = pSavedTokens;
	pGen->bChunkAtEof = bSavedAtEof;
	return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
}
/*
 * Hand the pending attribute groups (if any) to a declaration: compile
 * every recorded group into pOut and clear the pending list.
 */
PH7_PRIVATE sxi32 GenStateConsumeAttrs(ph7_gen_state *pGen,SySet *pOut)
{
	SySet aMine;
	ph7_trivia *aT;
	sxu32 n;
	sxi32 rc = SXRET_OK;
	if( SySetUsed(&pGen->aPendingAttrs) < 1 ){
		/* (the hint is one-shot: a declaration with no attributes spends it too,
		 * or a class written later inside this function's body took its line) */
		pGen->nAttrLineHint = 0;
		return SXRET_OK;
	}
	/* The groups are this declaration's alone: take them off the pending list
	 * BEFORE compiling them, or a closure in their own arguments
	 * (`#[A(function () {})]`) took them as ITS attributes and compiled them
	 * again, without end -- a stack overflow. */
	SySetInit(&aMine,&pGen->pVm->sAllocator,sizeof(ph7_trivia));
	aT = (ph7_trivia *)SySetBasePtr(&pGen->aPendingAttrs);
	for( n = 0 ; n < SySetUsed(&pGen->aPendingAttrs) ; n++ ){
		SySetPut(&aMine,(const void *)&aT[n]);
	}
	SySetReset(&pGen->aPendingAttrs);
	aT = (ph7_trivia *)SySetBasePtr(&aMine);
	{
		/* php compiles the groups with the DECLARATION's line current, and a
		 * compile error in their arguments names it (not the group's own) */
		sxu32 nSaveLine = pGen->nAttrTargetLine;
		if( pGen->nAttrLineHint ){
			pGen->nAttrTargetLine = pGen->nAttrLineHint;
		}else if( pGen->pIn < pGen->pEnd ){
			pGen->nAttrTargetLine = pGen->pIn->nLine;
		}
		pGen->nAttrLineHint = 0;
		for( n = 0 ; n < SySetUsed(&aMine) ; n++ ){
			rc = GenStateCompileAttrSpan(&(*pGen),&aT[n],pOut);
			if( rc == SXERR_ABORT ){
				break;
			}
		}
		pGen->nAttrTargetLine = nSaveLine;
	}
	SySetRelease(&aMine);
	return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
}
/*
 * Compile the attribute groups keyed to the given token (a parameter's
 * first token inside a signature) into pOut. Parameters are parsed from
 * the main token stream, so the sidecar indexes map directly.
 */
PH7_PRIVATE sxi32 GenStateCollectParamAttrs(ph7_gen_state *pGen,SyToken *pTok,SySet *pOut)
{
	SyToken *pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
	ph7_trivia *aT = (ph7_trivia *)SySetBasePtr(&pGen->aTrivia);
	sxu32 nT = SySetUsed(&pGen->aTrivia);
	sxu32 nIdx, n;
	sxi32 rc;
	if( nT < 1 || pGen->pTokenSet == 0 || pGen->pTokenSet != pGen->pTriviaSet
	 || pTok < pBase || pTok >= &pBase[SySetUsed(pGen->pTokenSet)] ){
		/* (a re-tokenized span -- an attribute group's own arguments -- counts its
		 * tokens from 0 in a set of its own: matching its indexes against the
		 * file's sidecar handed a closure in `#[\A(static function () {})]` the
		 * group it sits in, and compiling that group again recursed forever) */
		return SXRET_OK;
	}
	nIdx = (sxu32)(pTok - pBase);
	for( n = 0 ; n < nT ; n++ ){
		if( aT[n].nTokIdx == nIdx && aT[n].iKind == PH7_TRIVIA_ATTR ){
			/* (the parameter's, closure's or class's own first token: its line is
			 * the one php's compile errors in the group name) */
			sxu32 nSaveLine = pGen->nAttrTargetLine;
			pGen->nAttrTargetLine = pTok->nLine;
			rc = GenStateCompileAttrSpan(&(*pGen),&aT[n],pOut);
			pGen->nAttrTargetLine = nSaveLine;
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
		}
	}
	return SXRET_OK;
}
/*
 * The same two collections, for the attributes of a function, a method or a closure
 * and of their parameters: php compiles those in the function's own op array, so a
 * closure written in one is named after the function (GenStateClosureName).
 */
PH7_PRIVATE sxi32 GenStateCollectAttrsFor(ph7_gen_state *pGen,ph7_vm_func *pScope,SyToken *pTok,SySet *pOut)
{
	ph7_vm_func *pSavedScope = pGen->pAttrScope;
	GenBlock *pSavedBlock = pGen->pAttrBlock;
	sxi32 rc;
	pGen->pAttrScope = pScope;
	pGen->pAttrBlock = pGen->pCurrent;
	rc = GenStateCollectParamAttrs(&(*pGen),pTok,pOut);
	pGen->pAttrScope = pSavedScope;
	pGen->pAttrBlock = pSavedBlock;
	return rc;
}
PH7_PRIVATE sxi32 GenStateConsumeAttrsFor(ph7_gen_state *pGen,ph7_vm_func *pScope,SySet *pOut)
{
	ph7_vm_func *pSavedScope = pGen->pAttrScope;
	GenBlock *pSavedBlock = pGen->pAttrBlock;
	sxi32 rc;
	pGen->pAttrScope = pScope;
	pGen->pAttrBlock = pGen->pCurrent;
	rc = GenStateConsumeAttrs(&(*pGen),pOut);
	pGen->pAttrScope = pSavedScope;
	pGen->pAttrBlock = pSavedBlock;
	return rc;
}
/*
 * ---------------------------------------------------------------------------
 * Where php's OWN attributes may be written.
 *
 * php's seven internal attribute classes each carry a target mask and a
 * validator, and the engine runs them where the declaration COMPILES: a
 * misplaced `#[\Attribute]`, `#[\Override]` or `#[\NoDiscard]` is a fatal at
 * the line it sits on, before anything else in the file runs. A USERLAND
 * attribute is different — php checks its mask only when someone asks for it,
 * at `newInstance()` — so this table is closed on purpose and unknown names go
 * unchecked, which is php's behaviour and not an omission.
 *
 * The masks are the same seven the classes declare (see VmInstallAttributes);
 * they are repeated here because the compiler runs before any class exists.
 * None of the seven is IS_REPEATABLE, so a second one is php's own refusal.
 * ---------------------------------------------------------------------------
 */
/* php's Attribute::TARGET_* names, in bit order (TARGET_CLASS is bit 0). */
static const char *const azGenAttrTarget[] = {
	"class","function","method","property","class constant","parameter","constant"
};
static const struct {
	const char *zName;
	int iMask;
} aGenInternalAttr[] = {
	{ "Attribute",              1  },
	{ "Deprecated",             87 },
	{ "AllowDynamicProperties", 1  },
	{ "SensitiveParameter",     32 },
	{ "ReturnTypeWillChange",   4  },
	{ "Override",               12 },
	{ "NoDiscard",              6  },
};
/*
 * The extra validator php gives three of them, asked only once the target is
 * known to be a CLASS: the mask says "a class" and these say WHICH kinds.
 * Answers php's noun for the refused kind, or 0 when the class is acceptable.
 */
static const char * GenStateAttrClassRefusal(const char *zAttr,sxi32 iFlags)
{
	/* zAttr is a row of aGenInternalAttr, so an exact compare is the whole test. */
	int bAttr = SyStrncmp(zAttr,"Attribute",sizeof("Attribute")) == 0;
	int bDyn  = SyStrncmp(zAttr,"AllowDynamicProperties",sizeof("AllowDynamicProperties")) == 0;
	int bDep  = SyStrncmp(zAttr,"Deprecated",sizeof("Deprecated")) == 0;
	if( !bAttr && !bDyn && !bDep ){
		return 0;
	}
	if( iFlags & PH7_CLASS_INTERFACE ){ return "interface"; }
	if( iFlags & PH7_CLASS_ENUM ){ return "enum"; }
	if( iFlags & PH7_CLASS_TRAIT ){
		/* php 8.5 DOES mark a deprecated trait; the other two refuse one. */
		return bDep ? 0 : "trait";
	}
	if( bAttr ){
		/* An attribute class must be instantiable. */
		return (iFlags & PH7_CLASS_ABSTRACT) ? "abstract class" : 0;
	}
	if( bDyn ){
		/* A readonly class has no dynamic property to allow. */
		return (iFlags & PH7_CLASS_READONLY) ? "readonly class" : 0;
	}
	return "class";   /* #[\Deprecated] on any other class kind */
}
/* The same rule for ReflectionAttribute::newInstance(), where a
 * #[\DelayedTargetValidation] declaration has it judged instead. */
PH7_PRIVATE const char * PH7_GenAttrClassRefusal(const char *zAttr,sxi32 iFlags)
{
	return GenStateAttrClassRefusal(zAttr,iFlags);
}
/*
 * Validate one declaration's attribute set against php's placement rules.
 *
 * iTarget is the single Attribute::TARGET_* bit php NAMES for this declaration
 * and iAccept the mask it accepts, which differ in exactly one place: a PROMOTED
 * constructor parameter is a parameter and a property both, so it takes either
 * bit while still reporting "parameter". pClassName/iClassFlags describe the
 * subject when the target is a class (0 and 0 otherwise).
 *
 * nLine is the line php blames, which is the DECLARATION's, never the attribute's:
 * php validates the set while compiling the declaration's AST node, whose line is
 * the `function`/`fn`/`class`/`interface`/`trait`/`enum` keyword for those, the
 * type (else the name) for a property or a parameter, and the first name for a
 * constant or an enum case -- modifiers in front of any of them move nothing.
 */
PH7_PRIVATE sxi32 GenStateCheckAttrPlacement(ph7_gen_state *pGen,SySet *pAttrs,sxu32 nLine,
	int iTarget,int iAccept,const SyString *pClassName,sxi32 iClassFlags)
{
	ph7_attribute *aAttr = (ph7_attribute *)SySetBasePtr(pAttrs);
	sxu32 n,k;
	int bDelayed = 0;
	for( n = 0 ; n < SySetUsed(pAttrs) ; ++n ){
		/* php 8.5's #[\DelayedTargetValidation]: the internal attributes' TARGET
		 * rules -- placement and the class-kind refusals -- move to
		 * ReflectionAttribute::newInstance(), and a misplaced one simply has no
		 * effect. Repetition is still the compiler's. */
		SyString *pD = &aAttr[n].sName;
		if( pD->nByte == sizeof("DelayedTargetValidation")-1
		 && SyStrnicmp(pD->zString,"DelayedTargetValidation",pD->nByte) == 0 ){
			bDelayed = 1;
		}
	}
	for( n = 0 ; n < SySetUsed(pAttrs) ; ++n ){
		SyString *pName = &aAttr[n].sName;
		sxu32 iRow;
		for( iRow = 0 ; iRow < SX_ARRAYSIZE(aGenInternalAttr) ; ++iRow ){
			if( pName->nByte == (sxu32)SyStrlen(aGenInternalAttr[iRow].zName)
			 && SyStrnicmp(pName->zString,aGenInternalAttr[iRow].zName,pName->nByte) == 0 ){
				break;
			}
		}
		if( iRow >= SX_ARRAYSIZE(aGenInternalAttr) ){
			continue;   /* a userland attribute: judged at newInstance(), not here */
		}
		if( (aGenInternalAttr[iRow].iMask & iAccept) == 0 && !bDelayed ){
			SyBlob sAllowed;
			int iBit;
			sxi32 rc;
			SyBlobInit(&sAllowed,&pGen->pVm->sAllocator);
			for( iBit = 0 ; iBit < (int)SX_ARRAYSIZE(azGenAttrTarget) ; iBit++ ){
				if( (aGenInternalAttr[iRow].iMask & (1 << iBit)) == 0 ){
					continue;
				}
				if( SyBlobLength(&sAllowed) > 0 ){
					SyBlobAppend(&sAllowed,", ",sizeof(", ")-1);
				}
				SyBlobAppend(&sAllowed,azGenAttrTarget[iBit],
					(sxu32)SyStrlen(azGenAttrTarget[iBit]));
			}
			SyBlobAppend(&sAllowed,"",sizeof(char));   /* NUL for the %s below */
			for( iBit = 0 ; iBit < (int)SX_ARRAYSIZE(azGenAttrTarget) ; iBit++ ){
				if( iTarget == (1 << iBit) ){
					break;
				}
			}
			rc = PH7_GenCompileError(pGen,E_ERROR,nLine,
				"Attribute \"%z\" cannot target %s (allowed targets: %s)",pName,
				iBit < (int)SX_ARRAYSIZE(azGenAttrTarget) ? azGenAttrTarget[iBit] : "",
				SyBlobData(&sAllowed));
			SyBlobRelease(&sAllowed);
			return rc;
		}
		/* ...then repetition, which is what php checks second: the FIRST of a
		 * misplaced pair reports its target instead. */
		for( k = 0 ; k < n ; ++k ){
			if( aAttr[k].sName.nByte == pName->nByte
			 && SyStrnicmp(aAttr[k].sName.zString,pName->zString,pName->nByte) == 0 ){
				return PH7_GenCompileError(pGen,E_ERROR,nLine,
					"Attribute \"%z\" must not be repeated",pName);
			}
		}
		if( iTarget == 1 && pClassName && !bDelayed ){
			const char *zRefused = GenStateAttrClassRefusal(aGenInternalAttr[iRow].zName,
				iClassFlags);
			if( zRefused ){
				return PH7_GenCompileError(pGen,E_ERROR,nLine,
					"Cannot apply #[\\%s] to %s %z",aGenInternalAttr[iRow].zName,
					zRefused,pClassName);
			}
		}
	}
	return SXRET_OK;
}
/*
 * php 8.5's `(void)` cast is a STATEMENT prefix, not an expression operator:
 * `$x = (void) f();` and `return (void) f();` are parse errors there too, and
 * the only thing it does is say that dropping the answer is DELIBERATE, which
 * silences a #[\NoDiscard] callee. The lexer already assembled the three tokens
 * into one (PH7_TK_VOID_CAST); this consumes it and answers 1.
 */
PH7_PRIVATE int GenStateTakeVoidCast(ph7_gen_state *pGen)
{
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_VOID_CAST) ){
		pGen->pIn++;
		return 1;
	}
	return 0;
}
/*
 * php's grammar takes a `(void)` cast at the head of an expression STATEMENT and
 * at the head of each element of a `for` clause list — `for ((void) f(), $i = 0;
 * $i < 1; $i++, (void) g())` is all valid, while `for ($i = (void) f();;)` is
 * not. The statement head is consumed by GenStateTakeVoidCast; a clause is one
 * expression with comma operators in it, so its element heads are marked HERE,
 * before it compiles: the token becomes the no-op cast operator parse.c declares,
 * and every other `(void)` in the clause stays unrecognized, which is php's own
 * refusal. Nothing is moved or removed — the token stream is shared with the
 * rest of the file.
 */
PH7_PRIVATE int GenStateEnableClauseVoidCasts(ph7_gen_state *pGen,int bLastToo)
{
	SyToken *pTok = pGen->pIn,*pLastMark = 0;
	int iDepth = 0,bHead = 1,bCommaAfter = 0;
	for( ; pTok < pGen->pEnd ; pTok++ ){
		if( pTok->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
			iDepth++;
		}else if( pTok->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			iDepth--;
		}else if( iDepth == 0 && (pTok->nType & PH7_TK_SEMI) ){
			/* The three clauses share one token range (only the post one is
			 * delimited), so this scan stops where its own clause does. */
			break;
		}else if( iDepth == 0 && (pTok->nType & PH7_TK_COMMA) ){
			bHead = 1;
			bCommaAfter = 1;
			continue;
		}else if( iDepth == 0 && bHead && (pTok->nType & PH7_TK_VOID_CAST) ){
			pTok->nType |= PH7_TK_OP;
			pTok->pUserData = (void *)PH7_ExprExtractOperator(&pTok->sData,0);
			pLastMark = pTok;
			bCommaAfter = 0;
		}
		bHead = 0;
	}
	/* The CONDITION clause's last element is the condition VALUE, so php refuses a
	 * `(void)` on that one and only that one: `for (;(void) f();)` is a parse error
	 * where `for (;(void) f(), $i < 1;)` is fine. */
	if( !bLastToo && pLastMark && !bCommaAfter ){
		pLastMark->nType &= ~(sxu32)PH7_TK_OP;
		pLastMark->pUserData = 0;
		return 1;
	}
	return 0;
}
/*
 * The statement is about to throw its expression's value away. When that value
 * came straight out of a CALL, mark the call: php's !RETURN_VALUE_USED, which is
 * what a #[\NoDiscard] callee reads. `f() + 1;` drops the ADD's result, not the
 * call's, so only the last instruction is looked at.
 */
PH7_PRIVATE void GenStateMarkDiscardedCall(ph7_gen_state *pGen)
{
	VmInstr *pInstr = PH7_VmPeekInstr(pGen->pVm);
	if( pInstr && pInstr->iOp == PH7_OP_CALL ){
		pInstr->bDiscard = 1;
	}
}
/* TRUE when the cursor has run past the LAST token of a chunk that met the end of
 * the file. A statement slice can end early (a single statement inside a `for`
 * header), so `pIn >= pEnd` alone is not the question. */
static int GenStateAtChunkEof(ph7_gen_state *pGen)
{
	SyToken *pBase;
	if( !pGen->bChunkAtEof || pGen->pTokenSet == 0 ){
		return 0;
	}
	pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
	return pGen->pIn >= &pBase[SySetUsed(pGen->pTokenSet)];
}
/*
 * php's grammar wants a TERMINATOR after a statement, and the end of the file is
 * not one: `<?php echo "a"` is `syntax error, unexpected end of file, expecting
 * "," or ";"` there, while PHL ran it and exited 0. (A `?>` IS a terminator, which
 * is why `<?php echo "a" ?>` is legal in both engines and why the check only
 * applies to a chunk that met the end of the FILE.)
 *
 * A statement that ends in `}` -- a block, a declaration, a braced control
 * structure -- needs nothing, and neither does one whose `;` the loop just
 * stepped over; everything else was left unfinished.
 *
 * Answers the "expecting" clause php names for the statement that ran out, or 0
 * when php names none. php reports the set its parser was in, which for a
 * statement is decided by the KEYWORD it opened with -- the comma-list statements
 * may take another element, `return`/`break`/`continue`/`goto`/`unset` and a
 * do-while may not, `namespace` still wants its block -- except when the last
 * token consumed was an alternative-syntax `end*`, whose own `;` is what is
 * missing.
 */
static const char * GenStateEofExpecting(SyToken *pStmt,SyToken *pLast)
{
	sxu32 nKw;
	if( pLast && (pLast->nType & PH7_TK_KEYWORD) ){
		nKw = (sxu32)SX_PTR_TO_INT(pLast->pUserData);
		if( nKw == PH7_TKWRD_ENDIF || nKw == PH7_TKWRD_ENDWHILE || nKw == PH7_TKWRD_ENDFOR
		 || nKw == PH7_TKWRD_END4EACH || nKw == PH7_TKWRD_ENDSWITCH || nKw == PH7_TKWRD_ENDDEC ){
			return "\";\"";
		}
		if( nKw == PH7_TKWRD_GOTO ){
			return "identifier";   /* `goto` at the end: its label is still owed */
		}
	}
	if( pStmt == 0 || (pStmt->nType & PH7_TK_KEYWORD) == 0 ){
		return 0;
	}
	nKw = (sxu32)SX_PTR_TO_INT(pStmt->pUserData);
	if( nKw == PH7_TKWRD_USE && pLast && (pLast->nType & PH7_TK_KEYWORD)
	 && SX_PTR_TO_INT(pLast->pUserData) == PH7_TKWRD_AS ){
		return "identifier";   /* `use A\B as`: the alias is still owed */
	}
	if( nKw == PH7_TKWRD_USE && pLast && (pLast->nType & PH7_TK_CCB) ){
		return "\";\"";   /* `use A\{B, C}`: a group ends the clause list */
	}
	if( nKw == PH7_TKWRD_ECHO || nKw == PH7_TKWRD_GLOBAL || nKw == PH7_TKWRD_STATIC
	 || nKw == PH7_TKWRD_CONST || nKw == PH7_TKWRD_USE ){
		return "\",\" or \";\"";
	}
	if( nKw == PH7_TKWRD_RETURN || nKw == PH7_TKWRD_BREAK || nKw == PH7_TKWRD_CONTINUE
	 || nKw == PH7_TKWRD_GOTO || nKw == PH7_TKWRD_UNSET || nKw == PH7_TKWRD_DO ){
		return "\";\"";
	}
	if( nKw == PH7_TKWRD_NAMESPACE ){
		return "\"{\"";
	}
	return 0;
}
/* Does this script spell `__halt_compiler` at all, in any case? A cheap scan
 * that keeps the token pass below off every ordinary file. */
static int GenStateMentionsHalt(const char *zIn,sxu32 nIn)
{
	static const char zWord[] = "__halt_compiler";
	sxu32 nWord = (sxu32)sizeof(zWord)-1;
	sxu32 i;
	for( i = 0 ; i + nWord <= nIn ; ++i ){
		if( zIn[i] != '_' ){
			continue;
		}
		if( SyStrnicmp(&zIn[i],zWord,nWord) == 0 ){
			return 1;
		}
	}
	return 0;
}
/* Is this token the `__halt_compiler` identifier? It is not a keyword in this
 * lexer (the generated table takes nothing longer than twelve bytes), so it
 * arrives as an ordinary identifier and is recognised by NAME -- case
 * insensitively, as php's own scanner does. */
static int GenStateIsHaltCompiler(SyToken *pTok,SyToken *pEnd)
{
	return pTok < pEnd && PH7_TokIsHaltCompiler(pTok);
}
/*
 * The same question for one token. php's scanner makes `__halt_compiler` a token of
 * its own wherever it does not read a plain name, and that token is the one word
 * its `identifier` rule leaves out: a class constant, an enum case, a method, an
 * adaptation's method or alias and a name after `::` cannot be called it (after
 * `->` the scanner reads a plain name, and a property can).
 */
PH7_PRIVATE int PH7_TokIsHaltCompiler(const SyToken *pTok)
{
	return (pTok->nType & PH7_TK_ID)
	    && pTok->sData.nByte == sizeof("__halt_compiler")-1
	    && SyStrnicmp(pTok->sData.zString,"__halt_compiler",sizeof("__halt_compiler")-1) == 0;
}
/*
 * The `echo` a `<?=` tag stands for (PH7_GenMergeOpenChunks spells it with this very
 * buffer). php's scanner makes it T_ECHO with the text "<?=", and a grammar rule
 * that takes a reserved word as a name refuses that one: "Cannot use "<?=" as an
 * identifier" (zend_lex_tstring).
 */
static const char zShortEchoWord[] = "echo";
PH7_PRIVATE int PH7_TokIsShortEcho(const SyToken *pTok)
{
	return pTok->sData.zString == zShortEchoWord;
}
/*
 * The pre-scan behind `__COMPILER_HALT_OFFSET__`: find the halt statement in
 * whichever PHP chunk holds it and remember the byte just past its `;`. The
 * chunks are tokenized a second time here -- the compile below tokenizes each
 * one as it reaches it -- because the constant's value has to be known before
 * the first statement compiles. Only a file that spells the identifier gets
 * here at all.
 *
 * A `__halt_compiler` in a scope php refuses is still found: the statement
 * compiler raises php's fatal when it reaches it, and the offset is never read.
 */
static void GenStateScanHaltOffset(ph7_gen_state *pGen,SySet *pRawToken,const char *zFileBase)
{
	SyToken *pRaw = (SyToken *)SySetBasePtr(pRawToken);
	SyToken *pRawEnd = &pRaw[SySetUsed(pRawToken)];
	SySet aTok,aTriv;
	SySetInit(&aTok,&pGen->pVm->sAllocator,sizeof(SyToken));
	SySetInit(&aTriv,&pGen->pVm->sAllocator,sizeof(SyToken));
	for( ; pRaw < pRawEnd && pGen->bHaltSeen == 0 ; pRaw++ ){
		SyToken *pTok,*pEnd;
		if( (pRaw->nType & PH7_TOKEN_PHP) == 0 ){
			continue;
		}
		SySetReset(&aTok);
		SySetReset(&aTriv);
		PH7_TokenizePHP(SyStringData(&pRaw->sData),SyStringLength(&pRaw->sData),
			pRaw->nLine,&aTok,&aTriv);
		pTok = (SyToken *)SySetBasePtr(&aTok);
		pEnd = &pTok[SySetUsed(&aTok)];
		for( ; pTok < pEnd ; pTok++ ){
			if( !GenStateIsHaltCompiler(pTok,pEnd) ){
				continue;
			}
			if( pTok + 3 < pEnd
			 && (pTok[1].nType & PH7_TK_LPAREN)
			 && (pTok[2].nType & PH7_TK_RPAREN)
			 && (pTok[3].nType & PH7_TK_SEMI) ){
				const char *zSemi = SyStringData(&pTok[3].sData);
				if( zSemi > zFileBase ){
					pGen->nHaltOffset = (sxu32)((zSemi - zFileBase) + 1);
					pGen->bHaltSeen = 1;
				}
			}else if( pTok + 3 == pEnd
			 && (pTok[1].nType & PH7_TK_LPAREN) && (pTok[2].nType & PH7_TK_RPAREN)
			 && SX_PTR_TO_INT(pRaw->pUserData) != 0 ){
				/* `__halt_compiler() ?>`: the close tag ends the statement, and the
				 * data starts past it and the one newline it swallows. */
				const char *zAfter = SyStringData(&pRaw->sData) + SyStringLength(&pRaw->sData);
				int nLook = 0;
				while( nLook < 8 && (zAfter[0] != '?' || zAfter[1] != '>') ){
					zAfter++;
					nLook++;
				}
				if( nLook < 8 ){
					zAfter += 2;
					if( zAfter[0] == '\r' && zAfter[1] == '\n' ){
						zAfter += 2;
					}else if( zAfter[0] == '\n' || zAfter[0] == '\r' ){
						zAfter++;
					}
					pGen->nHaltOffset = (sxu32)(zAfter - zFileBase);
					pGen->bHaltSeen = 1;
				}
			}
			break;
		}
	}
	SySetRelease(&aTok);
	SySetRelease(&aTriv);
}
/*
 * ---------------------------------------------------------------------------
 * `__halt_compiler();`
 *
 * php's scanner STOPS at it: the rest of the file is not code and is never
 * output either, which is what lets a .phar carry a binary archive in the bytes
 * behind its stub. Three rules come with it, all php's:
 *
 *   - it is only legal at the OUTERMOST scope -- inside a function, a class or
 *     even a plain `if` block it is a compile-time fatal, not a parse error;
 *   - the parentheses and the semicolon are part of the construct, and php's
 *     parser names what it wanted when one is missing;
 *   - `__COMPILER_HALT_OFFSET__` expands to the byte just past that `;`.
 *
 * It is NOT a keyword in this lexer (the generated table takes nothing longer
 * than twelve bytes), so it arrives as an ordinary identifier in statement
 * position and is recognised by name -- case-insensitively, as php does.
 * ---------------------------------------------------------------------------
 */
static sxi32 GenStateCompileHaltCompiler(ph7_gen_state *pGen)
{
	sxu32 nLine = pGen->pIn->nLine;
	if( pGen->bInNsBlock && pGen->pCurrent->pParent == &pGen->sGlobal
	 && pGen->nNsBraceLine > 0 ){
		/* A braced namespace's body is php's top-level statement list, so the
		 * construct is legal there -- and php's scanner stops at it with the
		 * namespace's `{` still open, which is its parse error. */
		return PH7_GenCompileError(&(*pGen),E_PARSE,nLine,
			pGen->nNsBraceLine != nLine ? "Unclosed '{' on line %u" : "Unclosed '{'",
			pGen->nNsBraceLine);
	}
	if( pGen->pCurrent != &pGen->sGlobal ){
		/* php's own sentence: a FATAL rather than a parse error, and one its
		 * PARSER makes -- so it prints no stack trace under it. */
		pGen->iFatalTrace = PH7_FATAL_TRACE_NONE;
		return PH7_GenCompileError(&(*pGen),PH7_E_COMPILE_THROW,nLine,
			"__HALT_COMPILER() can only be used from the outermost scope");
	}
	pGen->pIn++;
	if( SySetUsed(&pGen->aTrivia) > 0 ){
		/* An attribute group among its `(`, `)` and `;`: php names its `#[`
		 * wanting the token that stands after it */
		sxi32 rc;
		SyToken *pTok = pGen->pIn;
		static const char *azWant[] = { "\"(\"", "\")\"", "\";\"" };
		int i;
		for( i = 0 ; i < 3 ; i++, pTok++ ){
			SyToken *pAt = pTok < pGen->pEnd ? pTok : PH7_ExprTokenInStream(pGen,pGen->pEnd);
			if( pAt == 0 ){
				break;
			}
			if( PH7_GenAttrStrayAt(pGen,pAt,azWant[i],&rc) ){
				return rc;
			}
			if( pTok >= pGen->pEnd ){
				break;
			}
		}
	}
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_LPAREN) == 0 ){
		return PH7_GenSyntaxError(&(*pGen),
			pGen->pIn < pGen->pEnd ? pGen->pIn : 0,"\"(\"");
	}
	/* php's scanner ran out INSIDE the parentheses: it names the `(` it never
	 * closed rather than the token it wanted, and reports it where the INPUT
	 * ends rather than where the `(` is. */
#define PHL_HALT_UNCLOSED() ((pGen->bChunkAtEof && pGen->nChunkEofLine > nLine) \
	? PH7_GenCompileError(&(*pGen),E_PARSE,pGen->nChunkEofLine,"Unclosed '(' on line %u",nLine) \
	: PH7_GenCompileError(&(*pGen),E_PARSE,nLine,"Unclosed '('"))
	/* ...naming the `(`'s line only when the input ends on another one. */
	if( pGen->pIn >= pGen->pEnd ){
		return PHL_HALT_UNCLOSED();
	}
	pGen->pIn++;
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_RPAREN) == 0 ){
		return pGen->pIn >= pGen->pEnd
			? PHL_HALT_UNCLOSED()
			: PH7_GenSyntaxError(&(*pGen),pGen->pIn,"\")\"");
	}
	pGen->pIn++;
	if( pGen->pIn >= pGen->pEnd && !pGen->bChunkAtEof ){
		/* `__halt_compiler() ?>`: the close tag is php's other statement end, and
		 * what follows it is data like everything after a `;`. */
		pGen->bHalted = 1;
		return SXRET_OK;
	}
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_SEMI) == 0 ){
		return PH7_GenSyntaxError(&(*pGen),
			pGen->pIn < pGen->pEnd ? pGen->pIn : 0,"\";\"");
	}
	pGen->pIn++;
	/* Nothing after it is code, in this chunk or in any that follows. */
	pGen->pIn = pGen->pEnd;
	pGen->bHalted = 1;
#undef PHL_HALT_UNCLOSED
	return SXRET_OK;
}
/* One segment of a declaration header's name: a word php does not reserve, or
 * any word a `\` is glued to -- `namespace\A` and `list\A` are single names to
 * php's scanner. */
static int GenStateIsNameSegment(const SyToken *pTok,const SyToken *pEnd)
{
	if( (pTok->nType & ((PH7_TK_ID|PH7_TK_KEYWORD))) == 0 || (pTok->nType & PH7_TK_OP) ){
		return 0;
	}
	return PH7_ReservedWordKind(pTok) == PH7_RSV_NONE
		|| (&pTok[1] < pEnd && (pTok[1].nType & PH7_TK_NSSEP)
		    && GenStateTokensGlued((SyToken *)pTok,(SyToken *)&pTok[1]));
}
/* Past one name (`A`, `A\B`, `\A\B`) at p, or 0 when there is none. */
static SyToken * GenStateSkipHeaderName(SyToken *p,SyToken *pEnd)
{
	if( p < pEnd && (p->nType & PH7_TK_FQNAME) ){
		return &p[1];
	}
	if( p < pEnd && (p->nType & PH7_TK_NSSEP) ){
		/* after a `\` any word is a segment: `\list`, `A\static` are names */
		p++;
		if( p >= pEnd || (p->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0 ){
			return 0;
		}
	}else if( p >= pEnd || !GenStateIsNameSegment(p,pEnd) ){
		return 0;
	}
	p++;
	while( &p[1] < pEnd && (p->nType & PH7_TK_NSSEP) && (p[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
		p += 2;
	}
	return p;
}
/*
 * Whether pTok is the word `enum` where php's scanner makes it its T_ENUM token:
 * before another name, unless that name is `extends` or `implements`. Such a
 * word names nothing (`class enum E`, `extends enum B`).
 */
PH7_PRIVATE int PH7_TokIsEnumKeyword(const SyToken *pTok,const SyToken *pEnd)
{
	if( (pTok->nType & PH7_TK_ID) == 0 || (pTok->nType & PH7_TK_OP)
	 || pTok->sData.nByte != sizeof("enum")-1 || SyStrnicmp(pTok->sData.zString,"enum",sizeof("enum")-1) != 0
	 || &pTok[1] >= pEnd || (pTok[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0 ){
		return 0;
	}
	if( (pTok[1].nType & PH7_TK_KEYWORD)
	 && ( SX_PTR_TO_INT(pTok[1].pUserData) == PH7_TKWRD_EXTENDS
	   || SX_PTR_TO_INT(pTok[1].pUserData) == PH7_TKWRD_IMPLEMENTS ) ){
		return 0;
	}
	return 1;
}
/* A parent, an interface or a trait a declaration names: php's class_name, so a
 * bare `static` too (refused by name later, `extends static`). */
static SyToken * GenStateSkipHeaderClassName(SyToken *p,SyToken *pEnd)
{
	if( p < pEnd && PH7_TokIsEnumKeyword(p,pEnd) ){
		return 0;   /* `extends enum B` */
	}
	if( p < pEnd && (p->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(p->pUserData) == PH7_TKWRD_STATIC
	 && !(&p[1] < pEnd && (p[1].nType & PH7_TK_NSSEP) && GenStateTokensGlued(p,&p[1])) ){
		return &p[1];
	}
	return GenStateSkipHeaderName(p,pEnd);
}
/* GenStateSkipHeaderClassName for the class body's trait `use` list. */
PH7_PRIVATE SyToken * PH7_GenSkipHeaderName(SyToken *p,SyToken *pEnd)
{
	return GenStateSkipHeaderClassName(p,pEnd);
}
/*
 * A class-like declaration's header -- its name, an enum's `: type`, the
 * `extends` and `implements` lists -- runs into its `{`. php's parser reads the
 * whole header before anything is linked, so a header that ends anywhere else is
 * refused on the token standing there; here the parents were looked up first,
 * and `class Foo extends Bar;` said `Nonexistent base class 'Bar'`. Answers 1,
 * with *ppBad (0 at the end of input), only for a header well formed up to that
 * token: any other shape is the declaration compiler's to word.
 */
/* Past `kw Name[, Name...]` at p; 0 with *ppAt where a name is missing. */
static SyToken * GenStateSkipHeaderList(SyToken *p,SyToken *pEnd,sxu32 nKw,int bMany,SyToken **ppAt)
{
	if( p == 0 || p >= pEnd || (p->nType & PH7_TK_KEYWORD) == 0 || (sxu32)SX_PTR_TO_INT(p->pUserData) != nKw ){
		return p;
	}
	p++;
	for(;;){
		*ppAt = p;
		p = GenStateSkipHeaderClassName(p,pEnd);
		if( p == 0 || !bMany || p >= pEnd || (p->nType & PH7_TK_COMMA) == 0 ){
			return p;
		}
		p++;
	}
}
static int GenStateHeaderMissesBrace(SyToken *pName,SyToken *pEnd,sxu32 nDecl,SyToken **ppBad,const char **pzWant)
{
	SyToken *p = &pName[1];
	SyToken *pAt = 0;
	if( PH7_TokIsEnumKeyword(pName,pEnd) ){
		/* `class enum E`: php's T_ENUM where the name belongs */
		*ppBad = pName;
		*pzWant = "identifier";
		return 1;
	}
	if( nDecl == PH7_TKWRD_CLASS ){
		p = GenStateSkipHeaderList(p,pEnd,PH7_TKWRD_EXTENDS,0,&pAt);       /* one parent */
		p = GenStateSkipHeaderList(p,pEnd,PH7_TKWRD_IMPLEMENTS,1,&pAt);
	}else if( nDecl == PH7_TKWRD_INTERFACE ){
		p = GenStateSkipHeaderList(p,pEnd,PH7_TKWRD_EXTENDS,1,&pAt);
	}else if( nDecl != PH7_TKWRD_TRAIT ){
		/* an enum: its backing type -- a whole type to php's parser, refused
		 * by the compiler unless `int` or `string` -- then what it implements */
		if( p < pEnd && (p->nType & PH7_TK_COLON) ){
			pAt = &p[1];
			p = &p[1];
			if( p < pEnd && (p->nType & PH7_TK_OP) && p->sData.nByte == 1 && p->sData.zString[0] == '?' ){
				p++;   /* (only the whole type's) */
			}
			for(;;){
				pAt = p;   /* where a missing part is named */
				if( p < pEnd && (p->nType & PH7_TK_LPAREN) ){
					SyToken *pClose;
					PH7_DelimitNestedTokens(&p[1],pEnd,PH7_TK_LPAREN,PH7_TK_RPAREN,&pClose);
					if( pClose >= pEnd ){
						return 0;   /* a group nothing closes: the type reader's to word */
					}
					p = &pClose[1];
				}else if( p < pEnd && ( ((p->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(p->pUserData) == PH7_TKWRD_ARRAY)
				 || ( (p->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) && p->sData.nByte == sizeof("callable")-1
				   && SyStrnicmp(p->sData.zString,"callable",sizeof("callable")-1) == 0 ) ) ){
					p++;   /* a type no class names, which the compiler refuses there */
				}else{
					p = GenStateSkipHeaderClassName(p,pEnd);
				}
				if( p && p < pEnd && ( (p->nType & PH7_TK_AMPER)
				 || ((p->nType & PH7_TK_OP) && p->sData.nByte == 1 && p->sData.zString[0] == '|') ) ){
					p++;
					continue;
				}
				break;
			}
		}
		p = GenStateSkipHeaderList(p,pEnd,PH7_TKWRD_IMPLEMENTS,1,&pAt);
	}
	if( p == 0 ){
		/* A list keyword (or an enum's `:`) with no name after it: php names the
		 * token standing there, and wants nothing it can list. */
		*ppBad = pAt < pEnd ? pAt : 0;
		*pzWant = 0;
		return 1;
	}
	if( p < pEnd && (p->nType & PH7_TK_OCB) ){
		return 0;
	}
	*ppBad = p < pEnd ? p : 0;
	*pzWant = "\"{\"";
	return 1;
}
/*
 * An attribute group inside a class-like declaration's header (`class #[A] C`,
 * `class C #[A] {`, `extends #[A] B`): php names its `#[`, wanting the name in
 * the name's place and the `{` in the brace's, nothing it lists in between. The
 * scan runs from the name to the `{`, or through pBad when the header screen
 * refused that token (a group before it is php's error first). Answers 1 with
 * *pRc when it refused.
 */
/* Does pTok end a name in a class header's `extends`/`implements` list, after
 * which php's parser lists only the `{`? */
static int GenStateTokEndsHeaderName(const SyToken *pTok)
{
	return (pTok->nType & PH7_TK_ID) && PH7_ReservedWordKind(pTok) == PH7_RSV_NONE
		&& !(pTok->sData.nByte == sizeof("extends")-1 && SyStrnicmp(pTok->sData.zString,"extends",sizeof("extends")-1) == 0)
		&& !(pTok->sData.nByte == sizeof("implements")-1 && SyStrnicmp(pTok->sData.zString,"implements",sizeof("implements")-1) == 0);
}
static int GenStateHeaderAttrStray(ph7_gen_state *pGen,SyToken *pName,SyToken *pBad,int bEnum,sxi32 *pRc)
{
	SyToken *p;
	for( p = pName ; p < pGen->pEnd ; p++ ){
		/* (right after the name php lists only the `{`, `extends` standing there;
		 * an enum's `enum` is a keyword only before a name, so a group there is
		 * named bare, and after its backing type only the `{` is listed) */
		if( PH7_GenAttrStrayAt(pGen,p,p == pName ? (bEnum ? 0 : "identifier")
			: ((p->nType & PH7_TK_OCB) || p == &pName[1] || GenStateTokEndsHeaderName(&p[-1])
			   || (bEnum && p > &pName[1] && (p[-2].nType & PH7_TK_COLON))) ? "\"{\"" : 0,pRc) ){
			return 1;
		}
		if( p == pBad || (p->nType & PH7_TK_OCB) ){
			break;
		}
	}
	return 0;
}
/*
 * The same screen for an anonymous class, whose header follows its `class`
 * keyword or the `)` of its constructor arguments (pLast): `new class 1 {}` is
 * php's `expecting "{"` at the 1, and an `extends` naming nothing is refused on
 * the token there. The token past the slice is still the stream's, so `new
 * class(1);` names the `;`. Answers 1, with *pRc, when the header was refused.
 */
PH7_PRIVATE int PH7_GenAnonClassHeaderFails(ph7_gen_state *pGen,SyToken *pLast,SyToken *pEnd,sxi32 *pRc)
{
	SyToken *pBad = 0;
	const char *zWant = 0;
	SyToken *p;
	int bMiss;
	if( (pLast->nType & PH7_TK_RPAREN) && SySetUsed(&pGen->aTrivia) > 0 ){
		/* (the arguments' `(` stands where the `{` was wanted too: `class #[A] (1)`) */
		sxi32 iDepth = 0;
		for( p = pLast ; p > (SyToken *)SySetBasePtr(pGen->pTokenSet) ; p-- ){
			if( p->nType & PH7_TK_RPAREN ){
				iDepth++;
			}else if( (p->nType & PH7_TK_LPAREN) && --iDepth == 0 ){
				break;
			}
		}
		if( iDepth == 0 && PH7_GenAttrStrayAt(pGen,p,"\"{\"",pRc) ){
			return 1;
		}
	}
	bMiss = GenStateHeaderMissesBrace(pLast,pEnd,PH7_TKWRD_CLASS,&pBad,&zWant);
	for( p = &pLast[1] ; p < pEnd && SySetUsed(&pGen->aTrivia) > 0 ; p++ ){
		/* `new class implements Q #[A] {`: a group in the header is php's error
		 * at its `#[`, wanting the `{` in the brace's place (and right after the
		 * `class` or its arguments), nothing it lists in between -- up to a token
		 * the header refuses, which php meets first (`new class 1 ) ... #[A]`) */
		if( PH7_GenAttrStrayAt(pGen,p,((p->nType & PH7_TK_OCB) || p == &pLast[1] || GenStateTokEndsHeaderName(&p[-1]))
			? "\"{\"" : 0,pRc) ){
			return 1;
		}
		if( (p->nType & PH7_TK_OCB) || (bMiss && p == pBad) ){
			break;
		}
	}
	if( !bMiss ){
		return 0;
	}
	if( SySetUsed(&pGen->aTrivia) > 0 ){
		/* (one keyed to the token past the slice stands in the brace's place too:
		 * `new class extends P #[A] ;`) */
		SyToken *pAt = pBad ? pBad : PH7_ExprTokenInStream(pGen,pEnd);
		if( pAt && pAt >= pEnd && PH7_GenAttrStrayAt(pGen,pAt,"\"{\"",pRc) ){
			return 1;
		}
	}
	*pRc = PH7_GenSyntaxError(pGen,pBad ? pBad : PH7_ExprTokenInStream(pGen,pEnd),zWant);
	return 1;
}
static const char * GenStateQualifiedNameAt(ph7_gen_state *pGen,SyToken *pTok,SyString *pName);
/*
 * A declaration names ONE identifier: `class A\B {}`, `function D\e()`,
 * `const A\B = 1;` and `goto A\B;` are php's parse error at the whole
 * qualified name, which its scanner reads as one token (wanting the name, or a
 * closure's `(` after `function`). Here the first piece read as the name and
 * the `\` after it was named. Answers 1, with *pRc, for such a name at pName
 * after the declaration word at pKw.
 */
static int GenStateDeclNameIsQualified(ph7_gen_state *pGen,SyToken *pKw,SyToken *pName,sxi32 *pRc)
{
	SyString sQual;
	sxu32 nKw;
	int bEnum = (pKw->nType & PH7_TK_ID) && (pKw->nType & PH7_TK_OP) == 0
		&& pKw->sData.nByte == sizeof("enum")-1 && SyStrnicmp(pKw->sData.zString,"enum",4) == 0;
	if( !bEnum ){
		if( (pKw->nType & PH7_TK_KEYWORD) == 0 ){
			return 0;
		}
		nKw = (sxu32)SX_PTR_TO_INT(pKw->pUserData);
		if( nKw != PH7_TKWRD_CLASS && nKw != PH7_TKWRD_TRAIT && nKw != PH7_TKWRD_INTERFACE
		 && nKw != PH7_TKWRD_FUNCTION && nKw != PH7_TKWRD_CONST && nKw != PH7_TKWRD_GOTO ){
			return 0;
		}
	}else{
		nKw = 0;
	}
	if( (pName->nType & PH7_TK_NSSEP) || GenStateQualifiedNameAt(pGen,pName,&sQual) == 0 ){
		return 0;   /* a leading `\` is each declaration's own to refuse */
	}
	*pRc = PH7_GenSyntaxError(pGen,pName,nKw == PH7_TKWRD_FUNCTION ? "\"(\"" : "identifier");
	return 1;
}
/*
 * A statement's HEAD word names, in php's grammar, the one token that may come
 * next: a modifier run wants another modifier or `class`, `class`/`trait`/
 * `interface`/`enum` a name, `fn` its `(`, `global` a variable, `try` its block,
 * `unset` its `(`, `use` a name. When the token there is anything else php's
 * parser stops ON it and says what it wanted -- this named the head word itself
 * (`unexpected token "abstract", expecting end of file`), compiled `global;` and
 * `unset;` to nothing, and said its own sentences for `try;` and `global 1`.
 *
 * Two positions take fewer heads. A control structure's UNBRACED body is php's
 * `statement`, which holds no declaration: a modifier, `class`, `trait`,
 * `interface` and `enum` are refused AT the word there, and `function` can only
 * open a closure, so a name after it is refused for its `(`. And `use` is a
 * top-level statement only.
 * Answers 1, with *pRc, when the statement was refused.
 */
static int GenStateRefuseHeadWord(ph7_gen_state *pGen,sxi32 iFlags,sxi32 *pRc)
{
	SyToken *pIn = pGen->pIn;
	SyToken *pNext = &pIn[1] < pGen->pEnd ? &pIn[1] : 0;
	const char *zWant = 0;
	sxu32 nKw;
	if( pNext && (pIn->nType & PH7_TK_KEYWORD) && SySetUsed(&pGen->aTrivia) > 0 ){
		/* An attribute group right after a statement word whose grammar takes none
		 * there (`goto #[A] a`, `global #[A] $a`, `unset #[A] (`): php names its
		 * `#[`, wanting what the word wanted */
		const char *zAttrWant = 0;
		int bAttr = 1;
		nKw = (sxu32)SX_PTR_TO_INT(pIn->pUserData);
		if( nKw == PH7_TKWRD_GOTO ){
			zAttrWant = "identifier";
		}else if( nKw == PH7_TKWRD_GLOBAL ){
			zAttrWant = "variable or \"$\"";
		}else if( nKw == PH7_TKWRD_UNSET || nKw == PH7_TKWRD_LIST
		       || nKw == PH7_TKWRD_IF || nKw == PH7_TKWRD_SWITCH || nKw == PH7_TKWRD_WHILE
		       || nKw == PH7_TKWRD_FOR || nKw == PH7_TKWRD_FOREACH || nKw == PH7_TKWRD_DECLARE ){
			zAttrWant = "\"(\"";   /* (`if #[A] (`: the head's `(` was wanted) */
		}else if( nKw == PH7_TKWRD_TRY ){
			zAttrWant = "\"{\"";
		}else{
			bAttr = 0;
		}
		if( bAttr && PH7_GenAttrStrayAt(pGen,pNext,zAttrWant,pRc) ){
			return 1;
		}
	}
	if( iFlags & PH7_COMPILE_BARE_BODY ){
		int bDecl = 0;
		if( (pIn->nType & PH7_TK_CCB) && pGen->pTokenSet ){
			/* `{ if ($x) echo 1; else }`: a `}` that closes a brace opened before
			 * it ends no statement, and php's parser names it where the body
			 * should start (one with nothing to close is its scanner's) */
			const SyToken *p;
			sxi32 nDepth = 0;
			for( p = (const SyToken *)SySetBasePtr(pGen->pTokenSet) ; p < pIn ; p++ ){
				if( p->nType & PH7_TK_OCB ){
					nDepth++;
				}else if( p->nType & PH7_TK_CCB ){
					nDepth--;
				}
			}
			if( nDepth > 0 ){
				*pRc = PH7_GenSyntaxError(pGen,pIn,0);
				return 1;
			}
		}
		if( pIn->nType & PH7_TK_KEYWORD ){
			nKw = (sxu32)SX_PTR_TO_INT(pIn->pUserData);
			if( nKw == PH7_TKWRD_FUNCTION ){
				if( pNext && ( (pNext->nType & PH7_TK_AMPER)
				    || (pNext->sData.nByte == 1 && pNext->sData.zString[0] == '&') ) ){
					pNext = &pNext[1] < pGen->pEnd ? &pNext[1] : 0;   /* `function &` */
				}
				if( pNext == 0 || (pNext->nType & PH7_TK_LPAREN) == 0 ){
					*pRc = PH7_GenNameLookahead(pGen,pNext,"\"(\"");
					return 1;
				}
				return 0;
			}
			bDecl = nKw == PH7_TKWRD_ABSTRACT || nKw == PH7_TKWRD_FINAL || nKw == PH7_TKWRD_CLASS
				|| nKw == PH7_TKWRD_TRAIT || nKw == PH7_TKWRD_INTERFACE || nKw == PH7_TKWRD_USE;
		}else if( GenStateIsReadonly(pIn) ){
			if( !(pNext && (pNext->nType & PH7_TK_LPAREN)) ){
				/* no class can be declared here, so php's scanner left `readonly` the
				 * NAME its `readonly()` compatibility keeps, and a name wants the
				 * call's `(` (`if ($a) readonly;` names the `;`) */
				SyToken *pAfter = PH7_ExprTokenInStream(pGen,&pIn[1]);
				*pRc = PH7_GenSyntaxError(pGen,pAfter && pAfter < pGen->pEnd ? pAfter : pNext,"\"(\"");
				return 1;
			}
		}else if( GenStateStartsEnumDecl(pIn,pGen->pEnd)
		 || ( (pIn->nType & PH7_TK_ID) && (pIn->nType & PH7_TK_OP) == 0
		   && pIn->sData.nByte == sizeof("enum")-1 && SyStrnicmp(pIn->sData.zString,"enum",4) == 0
		   && pNext && PH7_ReservedWordKind(pNext) != PH7_RSV_NONE ) ){
			/* php's scanner made it the `enum` TOKEN, which an identifier reads as. */
			*pRc = PH7_GenCompileError(pGen,E_PARSE,pIn->nLine,"syntax error, unexpected token \"enum\"");
			return 1;
		}
		if( bDecl ){
			*pRc = PH7_GenSyntaxError(pGen,pIn,0);
			return 1;
		}
	}
	if( (pIn->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pIn->pUserData) == PH7_TKWRD_USE
	 && pGen->pCurrent != &pGen->sGlobal
	 && !(pGen->bInNsBlock && pGen->pCurrent->pParent == &pGen->sGlobal) ){
		*pRc = PH7_GenSyntaxError(pGen,pIn,PH7_GenStrayStatementTail(pGen));
		return 1;
	}
	if( pNext && GenStateDeclNameIsQualified(pGen,pIn,pNext,pRc) ){
		return 1;
	}
	if( GenStateStartsEnumDecl(pIn,pGen->pEnd) ){
		SyToken *pBad = 0;
		int bMiss;
		if( pNext && PH7_ReservedWordKind(pNext) != PH7_RSV_NONE ){
			/* `enum clone E {}`: the word after `enum` is its name, and a reserved
			 * one is none -- php's parser stops on it, wanting an identifier, before
			 * it reads on to the brace */
			*pRc = PH7_GenNameLookahead(pGen,pNext,"identifier");
			return 1;
		}
		bMiss = pNext && GenStateHeaderMissesBrace(pNext,pGen->pEnd,0,&pBad,&zWant);
		if( pNext && GenStateHeaderAttrStray(pGen,pNext,bMiss ? pBad : 0,1,pRc) ){
			return 1;
		}
		if( bMiss ){
			*pRc = PH7_GenNameLookahead(pGen,pBad,zWant);
			return 1;
		}
		return 0;
	}
	if( (pIn->nType & PH7_TK_KEYWORD) == 0 ){
		if( GenStateIsReadonly(pIn) && !(pNext && (pNext->nType & PH7_TK_LPAREN)) ){
			nKw = PH7_TKWRD_FINAL;   /* a modifier run that starts with `readonly` */
		}else if( (pIn->nType & PH7_TK_ID) && (pIn->nType & PH7_TK_OP) == 0
		 && pIn->sData.nByte == sizeof("enum")-1 && SyStrnicmp(pIn->sData.zString,"enum",4) == 0
		 && pNext && PH7_ReservedWordKind(pNext) != PH7_RSV_NONE
		 && !((pNext->nType & PH7_TK_KEYWORD) && ( SX_PTR_TO_INT(pNext->pUserData) == PH7_TKWRD_EXTENDS
		                                        || SX_PTR_TO_INT(pNext->pUserData) == PH7_TKWRD_IMPLEMENTS )) ){
			/* php's scanner takes `enum` as the keyword before any word but
			 * extends/implements; a reserved one is no name. */
			*pRc = PH7_GenNameLookahead(pGen,pNext,"identifier");
			return 1;
		}else{
			return 0;
		}
	}else{
		nKw = (sxu32)SX_PTR_TO_INT(pIn->pUserData);
	}
	switch( nKw ){
	case PH7_TKWRD_ABSTRACT:
	case PH7_TKWRD_FINAL: {
		SyToken *pRun = pIn;
		int iClash;
		sxi32 iMods = GenStateScanClassModifiers(&pRun,pGen->pEnd);
		if( iMods == 0 ){
			return 0;
		}
		{
			/* `abstract #[A] class`: no group goes inside the modifier run */
			SyToken *pT;
			for( pT = &pIn[1] ; pT <= pRun && pT < pGen->pEnd ; pT++ ){
				if( PH7_GenAttrStrayAt(pGen,pT,"\"abstract\" or \"final\" or \"readonly\" or \"class\"",pRc) ){
					return 1;
				}
			}
		}
		if( pRun < pGen->pEnd && (pRun->nType & PH7_TK_KEYWORD)
		 && SX_PTR_TO_INT(pRun->pUserData) == PH7_TKWRD_CLASS ){
			/* A modified class: its own handler, once its header is whole. */
			SyToken *pBad;
			if( &pRun[1] < pGen->pEnd && GenStateHeaderAttrStray(pGen,&pRun[1],0,0,pRc) ){
				return 1;
			}
			if( &pRun[1] < pGen->pEnd && GenStateDeclNameIsQualified(pGen,pRun,&pRun[1],pRc) ){
				return 1;
			}
			if( &pRun[1] < pGen->pEnd && PH7_IsClassNameToken(&pRun[1])
			 && GenStateHeaderMissesBrace(&pRun[1],pGen->pEnd,PH7_TKWRD_CLASS,&pBad,&zWant) ){
				/* php refused the run while reducing it, before it read the header. */
				iClash = GenStateClassModifierClash(&(*pGen),pIn,pGen->pEnd);
				*pRc = iClash < 0 ? SXERR_ABORT
					: iClash > 0 ? SXRET_OK : PH7_GenNameLookahead(pGen,pBad,zWant);
				return 1;
			}
			return 0;
		}
		iClash = GenStateClassModifierClash(&(*pGen),pIn,pGen->pEnd);
		if( iClash ){
			*pRc = iClash < 0 ? SXERR_ABORT : SXRET_OK;
			return 1;
		}
		pNext = pRun < pGen->pEnd ? pRun : 0;
		zWant = "\"abstract\" or \"final\" or \"readonly\" or \"class\"";
		break;
	}
	case PH7_TKWRD_CLASS:
	case PH7_TKWRD_TRAIT:
	case PH7_TKWRD_INTERFACE:
		if( pNext && ( PH7_IsClassNameToken(pNext)
		    || ( (pNext->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) && PH7_ReservedWordKind(pNext) == PH7_RSV_NONE ) ) ){
			/* A name to php's grammar -- `int` too, whose refusal comes later --
			 * whose header has to reach its `{` first. */
			SyToken *pBad = 0;
			int bMiss = GenStateHeaderMissesBrace(pNext,pGen->pEnd,nKw,&pBad,&zWant);
			if( GenStateHeaderAttrStray(pGen,pNext,bMiss ? pBad : 0,0,pRc) ){
				return 1;
			}
			if( bMiss ){
				*pRc = PH7_GenNameLookahead(pGen,pBad,zWant);
				return 1;
			}
			return 0;
		}
		zWant = "identifier";
		break;
	case PH7_TKWRD_FN:
		if( pNext && ( (pNext->nType & (PH7_TK_LPAREN|PH7_TK_AMPER))
		    || (pNext->sData.nByte == 1 && pNext->sData.zString[0] == '&') ) ){
			return 0;
		}
		zWant = "\"(\"";
		break;
	case PH7_TKWRD_GLOBAL:
		if( pNext && (pNext->nType & PH7_TK_DOLLAR) ){
			return 0;
		}
		zWant = "variable or \"$\"";
		break;
	case PH7_TKWRD_TRY:
		if( pNext && (pNext->nType & PH7_TK_OCB) ){
			return 0;
		}
		zWant = "\"{\"";
		break;
	case PH7_TKWRD_UNSET:
		if( pNext && (pNext->nType & PH7_TK_LPAREN) ){
			return 0;
		}
		zWant = "\"(\"";
		break;
	case PH7_TKWRD_USE:
		if( pNext && (pNext->nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_NSSEP|PH7_TK_FQNAME)) ){
			return 0;
		}
		zWant = 0;
		break;
	default:
		return 0;
	}
	*pRc = PH7_GenNameLookahead(pGen,pNext,zWant);
	return 1;
}
/*
 * A byte php's scanner has no rule for -- a control byte other than tab, newline
 * and carriage return, or DEL -- which it hands the parser as T_BAD_CHARACTER.
 */
static int GenStateIsBadCharacter(const SyToken *pTok)
{
	unsigned char c;
	if( pTok == 0 || pTok->sData.nByte != 1 ){
		return 0;
	}
	c = (unsigned char)pTok->sData.zString[0];
	return (c < 0x20 && c != '\t' && c != '\n' && c != '\r') || c == 0x7F;
}
/*
 * php's zend_emit_tick(), after a statement compiled under `declare(ticks=N)`.
 * Not when the statement's last instruction already is a tick, php's own rule:
 * an `if` whose body ended in one does not tick again, and a declaration that
 * emitted nothing (a top-level function, an early-bound class) does not tick.
 */
PH7_PRIVATE void GenStateEmitTick(ph7_gen_state *pGen)
{
	VmInstr *pLast;
	if( pGen->nTicks == 0 ){
		return;
	}
	pLast = PH7_VmPeekInstr(pGen->pVm);
	if( pLast && pLast->iOp == PH7_OP_TICKS ){
		return;
	}
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_TICKS,pGen->nTicks,0,0,0);
}
static SyToken * GenStateBlockCloserAhead(ph7_gen_state *pGen);
static int GenStateTokenOpensNoStatement(SyToken *pTok);
PH7_PRIVATE sxi32 GenStateCompileChunk(
	ph7_gen_state *pGen, /* Code generator state */
	sxi32 iFlags         /* Compile flags */
	)
{
	ProcLangConstruct xCons;
	sxi32 rc;
	rc = SXRET_OK; /* Prevent compiler warning */
	for(;;){
		int bStmtIsDeclare = 0;
		int bStmtIsNamespace = 0;
		int bStmtIsNop;
		int bTickless = 0;   /* a statement php never ticks after (zend_is_unticked_stmt) */
		/* Whether php's grammar wants a TERMINATOR after this statement: a block, a
		 * declaration and a LABEL end themselves, everything else -- an expression
		 * statement included, even one that ends in the `}` of a closure or a match
		 * -- has to be closed. */
		int bStmtWantsSemi = 1;
		SyToken *pStmtStart;
		if( pGen->pIn >= pGen->pEnd ){
			/* No more input to process */
			if( PH7_GenAttrKeyedTo(pGen,pGen->pEnd) ){
				/* An attribute group nothing follows (`if (1) { #[A] }`, `#[A]` at
				 * the end of the file): php's parser names what ends the list */
				rc = PH7_GenSyntaxError(pGen,0,0);
			}
			break;
		}
		pStmtStart = pGen->pIn; /* The keyword this statement opened with, for the
		                         * end-of-input check below */
		if( PH7_TokenIsInlineText(pGen->pIn) ){
			/* Text between a `?>` and a `<?php` a merged stream carries (php's
			 * T_INLINE_HTML): an echo statement of its own, ticking like one */
			ph7_value *pObj;
			sxu32 nIdx;
			pObj = PH7_ReserveConstObj(pGen->pVm,&nIdx);
			if( pObj == 0 ){
				PH7_GenCompileError(pGen,E_ERROR,pGen->pIn->nLine,"Fatal, PH7 engine is running out of memory");
				return SXERR_ABORT;
			}
			PH7_MemObjInitFromString(pGen->pVm,pObj,&pGen->pIn->sData);
			nIdx = GenStateShareStrLiteral(pGen,nIdx);
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,nIdx,0,0);
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_CONSUME,1,0,0,0);
			GenStateEmitTick(&(*pGen));
			pGen->pIn++;
			if( iFlags & PH7_COMPILE_SINGLE_STMT ){
				break;
			}
			continue;
		}
		if( GenStateIsBadCharacter(pGen->pIn) ){
			/* A statement cannot start with a byte php has no token for; at the top
			 * level php's parser wanted the end of the file there. */
			rc = PH7_GenSyntaxError(pGen,pGen->pIn,
				pGen->pCurrent == &pGen->sGlobal && !pGen->bInNsBlock ? "end of file" : 0);
			if( rc == SXERR_ABORT ){
				break;
			}
			pGen->pIn++;
			continue;
		}
		/* Bind a directly-preceding docblock to this statement */
		GenStateSetPendingDoc(&(*pGen));
		if( SySetUsed(&pGen->aPendingAttrs) > 0 ){
			/* php: a statement-position attribute group must be followed by a
			 * declaration (function/class-like/const) — `#[A] $x = 1;` is a
			 * parse error, never a silent discard. `static`/`fn`/`function`
			 * cover bare closure-expression statements; `readonly`/`enum` are
			 * context-sensitive IDs handled by the modified-class/enum scans. */
			int bAttrTarget = 0;
			if( GenStateStartsModifiedClass(pGen->pIn,pGen->pEnd)
			 || GenStateStartsEnumDecl(pGen->pIn,pGen->pEnd) ){
				bAttrTarget = 1;
			}else if( pGen->pIn->nType & PH7_TK_KEYWORD ){
				sxu32 nKw = (sxu32)SX_PTR_TO_INT(pGen->pIn->pUserData);
				if( nKw == PH7_TKWRD_FUNCTION || nKw == PH7_TKWRD_CLASS
				 || nKw == PH7_TKWRD_INTERFACE || nKw == PH7_TKWRD_TRAIT
				 || nKw == PH7_TKWRD_ABSTRACT || nKw == PH7_TKWRD_FINAL
				 || nKw == PH7_TKWRD_CONST || nKw == PH7_TKWRD_STATIC
				 || nKw == PH7_TKWRD_FN ){
					bAttrTarget = 1;
				}
			}
			int bUnbraced = (iFlags & PH7_COMPILE_BARE_BODY) != 0;
			if( bUnbraced && bAttrTarget
			 && ( (pGen->pIn->nType & PH7_TK_KEYWORD) == 0
			   || ( SX_PTR_TO_INT(pGen->pIn->pUserData) != PH7_TKWRD_FUNCTION
			     && SX_PTR_TO_INT(pGen->pIn->pUserData) != PH7_TKWRD_STATIC
			     && SX_PTR_TO_INT(pGen->pIn->pUserData) != PH7_TKWRD_FN ) ) ){
				bAttrTarget = 0;   /* an unbraced body holds no declaration */
			}
			if( !bAttrTarget ){
				/* (in a control structure's unbraced body, a `statement`, the group
				 * can only open a closure: `if (1) #[A] echo 1;` wants one) */
				rc = PH7_GenSyntaxError(pGen,pGen->pIn,bUnbraced
					? "\"function\" or \"fn\" or \"static\" or \"#[\"" : 0);
				if( rc == SXERR_ABORT ){
					break;
				}
				SySetReset(&pGen->aPendingAttrs);
			}
		}
		/* Peek to detect a top-level `declare` so the strict_types lock
		 * below doesn't fire before the directive has a chance to run. */
		if( pGen->pIn->nType & PH7_TK_KEYWORD ){
			sxu32 nPeek = (sxu32)SX_PTR_TO_INT(pGen->pIn->pUserData);
			if( nPeek == PH7_TKWRD_DECLARE ){
				bStmtIsDeclare = 1;
			}else if( nPeek == PH7_TKWRD_NAMESPACE && !GenStateIsNsRelName(pGen->pIn,pGen->pEnd) ){
				/* A namespace DECLARATION asks the lock itself -- php's rule is that
				 * the first one must be the first statement, nops and declares
				 * aside -- and then sets it, since it is code for the declares
				 * after it. */
				bStmtIsNamespace = 1;
			}
		}
		/* php's zend_is_first_statement walks past a null statement: an empty `;`
		 * before `declare(strict_types=1)` or before `namespace` is not code. */
		bStmtIsNop = (pGen->pIn->nType & PH7_TK_SEMI) != 0;
		if( !bStmtIsDeclare && !bStmtIsNamespace && !bStmtIsNop && pGen->pCurrent == &pGen->sGlobal ){
			/* Any non-declare top-level statement locks the strict_types
			 * directive: it's now too late for declare(strict_types=1). */
			pGen->bStrictTypesLocked = 1;
		}
		if( !bStmtIsDeclare && pGen->pCurrent == &pGen->sGlobal ){
			pGen->bEncodingLocked = 1;
		}
		if( pGen->pCurrent == &pGen->sGlobal && pGen->bNsBracketed && !pGen->bInNsBlock
		 && !bStmtIsNamespace && !bStmtIsNop && !GenStateIsHaltCompiler(pGen->pIn,pGen->pEnd)
		 && !GenStateIsStrayKeyword(&(*pGen)) ){
			/* php's zend_verify_namespace: once a file has used the bracketed form,
			 * every statement outside a block but another `namespace` (or the halt)
			 * is a compile fatal. A word that opens no statement is not one: php's
			 * parser refuses it first. */
			rc = PH7_GenCompileError(pGen,E_ERROR,pGen->pIn->nLine,
				"No code may exist outside of namespace {}");
			if( rc == SXERR_ABORT ){
				break;
			}
			if( pGen->bFatalHeld ){
				/* php verifies the namespaces once the whole file has parsed: a
				 * syntax error anywhere after it is php's answer instead */
				pGen->bFatalArmed = 1;
			}
		}
		if( GenStateIsHaltCompiler(pGen->pIn,pGen->pEnd) ){
			/* Everything from here on is DATA. php's own scanner stops in exactly
			 * the same place, which is what lets a .phar carry its archive in the
			 * bytes after its stub. */
			rc = GenStateCompileHaltCompiler(&(*pGen));
			break;
		}
		pGen->nExprLine = 0;   /* (php's zend_compile_stmt restarts CG(zend_lineno)) */
		if( pGen->pIn->nType & PH7_TK_OCB /* '{' */ ){
			/* Compile block */
			bStmtWantsSemi = 0;
			bTickless = 1;   /* php's statement list: its statements tick, it does not */
			pGen->bTopListNext = (sxi8)!GenStateDeclIsConditional(&(*pGen));
			rc = PH7_CompileBlock(&(*pGen),0);
			if( rc == SXERR_ABORT ){
				break;
			}
		}else{
			xCons = 0;
			if( GenStateRefuseHeadWord(&(*pGen),iFlags,&rc) ){
				if( rc == SXERR_ABORT ){
					break;
				}
				/* Synchronize with the first semi-colon */
				xCons = PH7_ErrorRecover;
			}else if( GenStateStartsModifiedClass(pGen->pIn,pGen->pEnd) ){
				/* `final`/`abstract`/`readonly` (any order) before `class`. Handled
				 * here rather than the keyword-only dispatcher because `readonly`
				 * is a context-sensitive ID and combos need a full-run scan. */
				xCons = PH7_CompileClassModifiers;
			}else if( GenStateStartsEnumDecl(pGen->pIn,pGen->pEnd) ){
				/* `enum Name …` (PHP 8.1) — `enum` is a context-sensitive ID,
				 * so it is detected here rather than the keyword dispatcher. */
				xCons = PH7_CompileEnum;
			}else if( GenStateStartsClosureExpr(pGen->pIn,pGen->pEnd) ){
				/* `function () {…};` / `fn (…) => …;` at STATEMENT position is an
				 * expression statement in php, not a declaration — the `(` where a
				 * named function has its name is what says so. */
				xCons = 0;
			}else if( GenStateIsNsRelName(pGen->pIn,pGen->pEnd) ){
				/* A statement that STARTS with php's `namespace\X` name operator
				 * (`namespace\Cee::m();`) is an expression, not a namespace
				 * DECLARATION — the glued `\` is what tells the two apart. */
				xCons = 0;
			}else if( (pGen->pIn->nType & (PH7_TK_KEYWORD|PH7_TK_ID)) && (&pGen->pIn[1] < pGen->pEnd)
				&& (pGen->pIn[1].nType & PH7_TK_COLON /*':'*/)
				&& PH7_ReservedWordKind(pGen->pIn) == PH7_RSV_NONE ){
				/* Label found [i.e: Out: ],point to the routine responsible of compiling it.
				 * Any name php does not reserve labels a statement -- the words this
				 * lexer keeps as keywords for its own use (`self:`, `int:`) too -- and
				 * a reserved one never does (`callable:`). */
				xCons = PH7_CompileLabel;
			}else if( pGen->pIn->nType & PH7_TK_KEYWORD ){
				sxu32 nKeyword = (sxu32)SX_PTR_TO_INT(pGen->pIn->pUserData);
				/* Try to extract a language construct handler */
				xCons = GenStateGetStatementHandler(nKeyword,(&pGen->pIn[1] < pGen->pEnd) ? &pGen->pIn[1] : 0);
				if( xCons == 0 && GenStateisLangConstruct(nKeyword) == FALSE ){
					/* A word that opens no statement (`else`, `endwhile`, `case`,
					 * `public`...): php's parser names it as a token. */
					rc = PH7_GenSyntaxError(pGen,pGen->pIn,PH7_GenStrayStatementTail(pGen));
					if( rc == SXERR_ABORT ){
						break;
					}
					/* Synchronize with the first semi-colon and avoid compiling
					 * this erroneous statement.
					 */
					xCons = PH7_ErrorRecover;
				}
			}
			if( xCons == 0 && (pGen->pIn->nType & PH7_TK_OP) && pGen->pIn->pUserData
			 && ((const ph7_expr_op *)pGen->pIn->pUserData)->iOp == EXPR_OP_REF ){
				/* `= & $o;`: this lexer's `=&` is php's `=` then `&`, and php names the
				 * `=` with the statement position's tail */
				const char *zTail = PH7_GenStrayStatementTail(pGen);
				rc = PH7_GenCompileError(pGen,E_PARSE,pGen->pIn->nLine,"syntax error, unexpected token \"=\"%s%s",
					zTail ? ", expecting " : "",zTail ? zTail : "");
				if( rc == SXERR_ABORT ){
					break;
				}
				xCons = PH7_ErrorRecover;
			}
			if( xCons == 0 && GenStateTokenOpensNoStatement(pGen->pIn) ){
				/* An operator no expression can open with (`= 2;`, `=> $x`, `, $a`,
				 * `?-> b`): php's parser names it with the statement position's
				 * own tail, `expecting end of file` in the file's statement list. */
				rc = PH7_GenSyntaxError(pGen,pGen->pIn,PH7_GenStrayStatementTail(pGen));
				if( rc == SXERR_ABORT ){
					break;
				}
				xCons = PH7_ErrorRecover;
			}
			if( xCons == 0 && (pGen->pIn->nType & PH7_TK_KEYWORD) == 0
			 && PH7_ReservedWordKind(pGen->pIn) == PH7_RSV_STRAY
			 && !(&pGen->pIn[1] < pGen->pEnd && (pGen->pIn[1].nType & PH7_TK_NSSEP)) ){
				/* The reserved words this lexer reads as an identifier or an operator
				 * (`callable`, `and`, `or`, `xor`, `instanceof`) open no statement
				 * either: named with the statement position's own tail, as the
				 * keyword ones above are. */
				rc = PH7_GenSyntaxError(pGen,pGen->pIn,PH7_GenStrayStatementTail(pGen));
				if( rc == SXERR_ABORT ){
					break;
				}
				xCons = PH7_ErrorRecover;
			}
			if( xCons == 0 ){
				/* Assume an expression an try to compile it. A leading php 8.5
				 * `(void)` cast is consumed here — statement head is one of the two
				 * places its grammar takes one — and says the answer is dropped
				 * DELIBERATELY, so the call below is not marked. */
				int bVoid = GenStateTakeVoidCast(&(*pGen));
				if( bVoid && pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_SEMI) ){
					/* php's grammar wants an expression after the cast: `(void);`
					 * is `syntax error, unexpected token ";"` there. */
					rc = PH7_GenCompileError(pGen,E_PARSE,pGen->pIn->nLine,
						"syntax error, unexpected token \";\"");
				}else{
					rc = PH7_CompileExpr(&(*pGen),EXPR_FLAG_STMT_ROOT,0);
					if( rc != SXERR_EMPTY ){
						if( !bVoid ){
							GenStateMarkDiscardedCall(&(*pGen));
						}
						/* Pop l-value */
						PH7_VmEmitInstr(pGen->pVm,PH7_OP_POP,1,0,0,0);
					}
				}
			}else{
				/* Go compile the sucker */
				if( xCons == PH7_CompileLabel || xCons == PH7_ErrorRecover ){
					bTickless = 1;
				}else if( !GenStateDeclIsConditional(&(*pGen))
				       && (xCons == PH7_CompileClassModifiers || xCons == PH7_CompileEnum
				        || ((pGen->pIn->nType & PH7_TK_KEYWORD)
				         && (SX_PTR_TO_INT(pGen->pIn->pUserData) == PH7_TKWRD_FUNCTION
				          || SX_PTR_TO_INT(pGen->pIn->pUserData) == PH7_TKWRD_CLASS
				          || SX_PTR_TO_INT(pGen->pIn->pUserData) == PH7_TKWRD_INTERFACE
				          || SX_PTR_TO_INT(pGen->pIn->pUserData) == PH7_TKWRD_TRAIT
				          || SX_PTR_TO_INT(pGen->pIn->pUserData) == PH7_TKWRD_ABSTRACT
				          || SX_PTR_TO_INT(pGen->pIn->pUserData) == PH7_TKWRD_FINAL))) ){
					/* php compiles a top-level class-like or function declaration
					 * outside its statement compiler (zend_compile_top_stmt), so it
					 * never ticks -- however it binds. One inside an `if` does. */
					bTickless = 1;
				}
				if( pGen->pCurClass && (xCons == PH7_CompileClass || xCons == PH7_CompileClassInterface
				   || xCons == PH7_CompileTrait || xCons == PH7_CompileEnum || xCons == PH7_CompileClassModifiers) ){
					/* a named class-like declaration in a class's method (or a closure
					 * or a hook in one): php's compile fatal; the declaration is read
					 * on, so a syntax error after it is the answer instead */
					rc = PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn->nLine,"Class declarations may not be nested");
					if( rc == SXERR_ABORT ){
						return SXERR_ABORT;
					}
					if( pGen->bFatalHeld ){
						pGen->bFatalArmed = 1;
					}
				}
				rc = xCons(&(*pGen));
				if( xCons == PH7_CompileLabel
				 || ( pGen->pTokenSet
				   && pGen->pIn > (SyToken *)SySetBasePtr(pGen->pTokenSet)
				   && (pGen->pIn[-1].nType & PH7_TK_CCB/*'}'*/)
				   /* (a statement that takes an expression is no block: the `}` of
				    * `return function () {}` or `echo match (1) {...}` ends the
				    * expression, and the `;` is still owed) */
				   && xCons != PH7_CompileReturn && xCons != PH7_CompileEcho
				   && xCons != PH7_CompileThrow && xCons != PH7_CompileConstant
				   && xCons != PH7_CompileStatic && xCons != PH7_CompileGlobal
				   && xCons != PH7_CompileUse ) ){   /* (`use A\{B, C}` too) */
					/* A label, and any construct that ends with its own block, close
					 * themselves. (An EXPRESSION statement never does, which is why
					 * this asks the construct and not just the last token: the `}` of
					 * `$f = function () {}` is not a terminator.) */
					bStmtWantsSemi = 0;
				}
				if( rc == SXERR_ABORT && pGen->bFatalHeld && !bStmtWantsSemi
				 && xCons != PH7_CompileLabel ){
					/* A declaration refused once its whole body was read (a
					 * redeclaration, a signature, an abstract method in a concrete
					 * class). php raises that only after the file parsed, so the
					 * fatal is held (PH7_GenFlushHeldFatal) and the parse carries on:
					 * a syntax error further down is what php reports instead. */
					rc = SXRET_OK;
				}
			}
			if( rc == SXERR_ABORT ){
				/* Request to abort compilation */
				break;
			}
		}
		if( !bTickless && !bStmtIsNop && !pGen->bSkipTick ){
			GenStateEmitTick(&(*pGen));
		}
		pGen->bSkipTick = 0;
		/* Ignore trailing semi-colons ';' */
		{
			/* Terminated when a `;` is sitting there for the loop to step over, or
			 * when the construct consumed its own (the alternative-syntax bodies
			 * take the `;` after their `endif`/`endwhile`/… themselves). */
			int bTerminated = (pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_SEMI)) != 0;
			if( !bTerminated && pGen->pTokenSet
			 && pGen->pIn > (SyToken *)SySetBasePtr(pGen->pTokenSet)
			 && (pGen->pIn[-1].nType & PH7_TK_SEMI) ){
				bTerminated = 1;
			}
			if( (iFlags & PH7_COMPILE_SINGLE_STMT) && pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_SEMI) ){
				/* ONE statement: its own `;` and no more. A `;` after it is an empty
				 * statement of its own, which ends an `if` body (php refuses the
				 * `else` after `if ($x) f(); ;`). */
				pGen->pIn++;
			}else{
				SyToken *pFirstSemi = pGen->pIn;
				while( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_SEMI) ){
					if( (pGen->pIn > pFirstSemi || !bTerminated || !bStmtWantsSemi) && SySetUsed(&pGen->aTrivia) > 0
					 && PH7_GenAttrKeyedTo(pGen,pGen->pIn) ){
						break;   /* `echo 1; #[A] ;`: an empty statement a group opens, the loop's to refuse */
					}
					pGen->pIn++;
				}
			}
			if( !bTerminated && bStmtWantsSemi
			 && (pGen->nErr < 1 || (pGen->bFatalHeld && pGen->nErr == (sxu32)pGen->nFatal))
			 && GenStateAtChunkEof(&(*pGen))
			 && pGen->pIn > (SyToken *)SySetBasePtr(pGen->pTokenSet) ){
				/* (GenStateAtChunkEof already answered no for a NULL token set.) */
				/* Ran out of input with the statement still open -- php's parse
				 * error ahead of a compile fatal held from an earlier statement
				 * (`yield 1; $v = 2` outside a function) */
				if( pGen->bFatalHeld ){
					pGen->bFatalArmed = 1;
				}
				rc = PH7_GenSyntaxError(&(*pGen),0,GenStateEofExpecting(pStmtStart,&pGen->pIn[-1]));
				if( rc == SXERR_ABORT ){
					break;
				}
			}else if( !bTerminated && bStmtWantsSemi && pGen->pIn > pStmtStart
			 && (pGen->nErr < 1 || (pGen->bFatalHeld && pGen->nErr == (sxu32)pGen->nFatal))
			 && GenStateBlockCloserAhead(&(*pGen)) ){
				if( pGen->bFatalHeld ){
					/* php had not got as far as compiling (`{ break }` outside a
					 * loop): the missing `;` is the file's error */
					pGen->bFatalArmed = 1;
				}
				/* The statement ran into the `}` that closes its block, no `;`
				 * between: php's parser names the brace, wanting what the
				 * statement takes (`;` after a return, `,` or `;` after an echo). */
				rc = PH7_GenSyntaxError(&(*pGen),GenStateBlockCloserAhead(&(*pGen)),
					GenStateEofExpecting(pStmtStart,&pGen->pIn[-1]));
				if( rc == SXERR_ABORT ){
					break;
				}
			}
			if( pGen->bFatalHeld && (bTerminated || !bStmtWantsSemi) ){
				/* The statement the held fatal came from ended where php's grammar
				 * ends it: the parse is back in step (bFatalArmed). */
				pGen->bFatalArmed = 1;
			}
		}
		if( iFlags & PH7_COMPILE_SINGLE_STMT ){
			/* Compile a single statement and return */
			break;
		}
		/* LOOP ONE */
		/* LOOP TWO */
		/* LOOP THREE */
		/* LOOP FOUR */
	}
	/* Return compilation status */
	return rc;
}
/*
 * TRUE when the SOURCE bytes of a double-quoted string interpolate -- `$name`,
 * `${`, or `{$` -- which is what decides whether php's scanner produced ONE
 * string token for it or an opening quote followed by parts. A backslash escapes
 * whatever follows it, so `"\\$b"` does not interpolate.
 */
PH7_PRIVATE int GenStateDqInterpolates(SyString *pStr)
{
	const unsigned char *z = (const unsigned char *)pStr->zString;
	const unsigned char *zEnd = &z[pStr->nByte];
	while( z < zEnd ){
		if( z[0] == '\\' ){
			z += 2;
			continue;
		}
		if( z[0] == '$' && &z[1] < zEnd
		 && (z[1] == '{' || z[1] >= 0x80 || SyisAlpha(z[1]) || z[1] == '_') ){
			return 1;
		}
		if( z[0] == '{' && &z[1] < zEnd && z[1] == '$' ){
			return 1;
		}
		z++;
	}
	return 0;
}
/* php's label bytes (LEX_LABEL_START / LEX_LABEL_PART in lex.c) */
#define GEN_DQ_LABEL_START(c) ( (unsigned char)(c) >= 0x80 || SyisAlpha(c) || (c) == '_' )
#define GEN_DQ_LABEL_PART(c)  ( GEN_DQ_LABEL_START(c) || SyisDigit(c) )
/*
 * A double-quoted string the input ran out in because a `{$name` in it never
 * closed: this lexer nests the brace and runs on to the end, where php's scanner,
 * in code after the variable, reads on as code -- and its parser stops on the
 * first token that cannot continue the chain: the would-be closing quote, which
 * opens a string of its own (a whole literal when a later quote closes it, else a
 * bare double-quote mark), or a word or number written there (`{$b c"`). Answers
 * 1, with *pRc, when it reported.
 */
static int GenStateDqCurlyRanOut(ph7_gen_state *pGen,SyToken *pTok,sxi32 *pRc)
{
	const char *z = pTok->sData.zString,*zEnd = &z[pTok->sData.nByte],*zStop;
	const char *zTail = "\"->\" or \"?->\" or \"[\"";
	SyString sLit;
	sxu32 nLine;
	/* the first `{$`, escapes skipped */
	while( z < zEnd && !(z[0] == '{' && &z[1] < zEnd && z[1] == '$') ){
		z += (z[0] == '\\' && &z[1] < zEnd) ? 2 : 1;
	}
	if( z >= zEnd || &z[2] >= zEnd || !GEN_DQ_LABEL_START(z[2]) ){
		return 0;
	}
	/* the variable chain: names, `->name`, `[...]` */
	for( z += 2 ; z < zEnd ; ){
		if( GEN_DQ_LABEL_PART(z[0]) ){
			z++;
		}else if( z[0] == '-' && &z[1] < zEnd && z[1] == '>' ){
			z += 2;
		}else if( z[0] == '[' ){
			while( z < zEnd && z[0] != ']' && z[0] != '"' ){
				z++;
			}
			if( z >= zEnd || z[0] == '"' ){
				zTail = "\"]\"";
				break;
			}
			z++;
		}else{
			break;
		}
	}
	while( z < zEnd && (z[0] == ' ' || z[0] == '\t' || z[0] == '\n' || z[0] == '\r') ){
		z++;
	}
	if( z >= zEnd ){
		return 0;
	}
	nLine = pTok->nLine;
	for( zStop = pTok->sData.zString ; zStop < z ; zStop++ ){
		if( zStop[0] == '\n' ){
			nLine++;
		}
	}
	if( z[0] == '"' ){
		for( zStop = &z[1] ; zStop < zEnd && zStop[0] != '"' ; ){
			zStop += (zStop[0] == '\\' && &zStop[1] < zEnd) ? 2 : 1;
		}
		SyStringInitFromBuf(&sLit,&z[1],(sxu32)(zStop - &z[1]));
		*pRc = ( zStop >= zEnd || GenStateDqInterpolates(&sLit) )
			? PH7_GenCompileError(pGen,E_PARSE,nLine,
				"syntax error, unexpected double-quote mark, expecting %s",zTail)
			: PH7_GenCompileError(pGen,E_PARSE,nLine,
				"syntax error, unexpected double-quoted string \"%z\", expecting %s",&sLit,zTail);
		return 1;
	}
	if( GEN_DQ_LABEL_START(z[0]) || SyisDigit(z[0]) ){
		int bWord = GEN_DQ_LABEL_START(z[0]);
		for( zStop = z ; zStop < zEnd && (bWord ? GEN_DQ_LABEL_PART(zStop[0]) : SyisDigit(zStop[0])) ; zStop++ ){
		}
		SyStringInitFromBuf(&sLit,z,(sxu32)(zStop - z));
		*pRc = PH7_GenCompileError(pGen,E_PARSE,nLine,
			"syntax error, unexpected %s \"%z\", expecting %s",bWord ? "identifier" : "integer",&sLit,zTail);
		return 1;
	}
	{
		/* an operator or a punctuation mark (`{$b + 1`): the longest operator the
		 * scanner reads there, named as a token */
		sxu32 n;
		for( n = 3 ; n > 0 ; n-- ){
			if( &z[n] <= zEnd ){
				SyStringInitFromBuf(&sLit,z,n);
				if( PH7_ExprExtractOperator(&sLit,0) || (n == 1 && z[0] == ';') ){
					*pRc = PH7_GenCompileError(pGen,E_PARSE,nLine,
						"syntax error, unexpected token \"%z\", expecting %s",&sLit,zTail);
					return 1;
				}
			}
		}
	}
	return 0;
}
/*
 * Compile a Raw PHP chunk.
 * If something goes wrong while compiling the PHP chunk,this function
 * takes care of generating the appropriate error message.
 */
/* One non-canonical cast the chunk's token pass found (aCastDepr). */
/* A compile-phase diagnostic held to the end of its unit (ph7_gen_state::aHeldDiag) */
typedef struct GenHeldDiag {
	sxi32 iPhpErr;        /* php's error_reporting bit */
	const char *zLabel;   /* "Warning", "Deprecated"... */
	char *zText;          /* the body: sentence, location */
	sxu32 nText;
	sxu32 nBare;          /* where the sentence ends in zText */
	sxu32 nLine;
} GenHeldDiag;
/* Say (or, after a parse error, drop) the diagnostics held since nBase. */
static void GenFlushHeldDiag(ph7_gen_state *pGen,sxu32 nBase,int bDrop)
{
	GenHeldDiag *aHeld = (GenHeldDiag *)SySetBasePtr(&pGen->aHeldDiag);
	sxu32 n;
	for( n = nBase ; n < SySetUsed(&pGen->aHeldDiag) ; ++n ){
		if( !bDrop ){
			PH7_VmEmitCompileDiagnostic(pGen->pVm,aHeld[n].iPhpErr,aHeld[n].zLabel,
				aHeld[n].zText,aHeld[n].nText,aHeld[n].zText,aHeld[n].nBare,aHeld[n].nLine);
			aHeld = (GenHeldDiag *)SySetBasePtr(&pGen->aHeldDiag);
		}
		SyMemBackendFree(&pGen->pVm->sAllocator,aHeld[n].zText);
	}
	SySetTruncate(&pGen->aHeldDiag,nBase);
}
typedef struct GenCastDepr {
	sxu32 nLine;      /* The token's line */
	sxu32 nIdx;       /* Its index in the chunk's token set */
	sxu32 iAlias;     /* Which of the four spellings (aCastAlias[]) */
} GenCastDepr;
static const struct { const char *zCanon; int nCanon; const char *zAlias; } aCastAlias[] = {
	{ "(int)",    5, "integer" }, { "(bool)",   6, "boolean" },
	{ "(float)",  7, "double"  }, { "(string)", 8, "binary"  }
};
/*
 * Announce the held casts. php's scanner says each as it meets it, and its parser
 * stops at the first syntax error, so a cast the scanner had not yet reached by then
 * is never announced: `$x = ; echo (integer) 1;` is the parse error alone. bParse
 * names that case -- the casts ahead of the parser's position go out and the rest
 * are dropped. Any other diagnostic comes from a compile php runs only after the
 * whole file parsed, so every cast goes out ahead of it.
 */
/*
 * Raise the compile fatal PH7_GenCompileError held back: the unit parsed to its
 * end, so php went on to compile it and met this.
 */
static void PH7_GenFlushHeldFatal(ph7_gen_state *pGen)
{
	SyBlob sMsg;
	if( !pGen->bFatalHeld ){
		return;
	}
	pGen->bFatalHeld = 0;
	if( pGen->xErr == 0 ){
		/* Nobody prints: the text already waits in the error buffer. */
		return;
	}
	SyBlobInit(&sMsg,&pGen->pVm->sAllocator);
	SyBlobDup(&pGen->sFirstErr,&sMsg);
	pGen->bFatalReplay = 1;
	pGen->iFatalTrace = pGen->iHeldTrace;
	pGen->bErrLocUnknown = pGen->bHeldLocUnknown;
	PH7_GenCompileError(pGen,E_ERROR,pGen->nFirstErrLine,"%.*s",
		(int)SyBlobLength(&sMsg),(const char *)SyBlobData(&sMsg));
	pGen->bErrLocUnknown = 0;
	pGen->bHeldLocUnknown = 0;
	pGen->bFatalReplay = 0;
	SyBlobRelease(&sMsg);
}
static void PH7_GenFlushCastDepr(ph7_gen_state *pGen,int bParse,sxu32 nLine)
{
	GenCastDepr *aCast = (GenCastDepr *)SySetBasePtr(&pGen->aCastDepr);
	sxu32 n = SySetUsed(&pGen->aCastDepr);
	sxu32 nAt = SXU32_HIGH;
	int nParseOnly = pGen->nParseOnly;
	int bDeclQuiet = pGen->bDeclQuiet;
	sxu32 i;
	if( n < 1 || pGen->bCastFlush ){
		return;
	}
	if( pGen->pTokenSet && pGen->pIn >= (SyToken *)SySetBasePtr(pGen->pTokenSet)
	 && pGen->pIn <= &((SyToken *)SySetBasePtr(pGen->pTokenSet))[SySetUsed(pGen->pTokenSet)] ){
		nAt = (sxu32)(pGen->pIn - (SyToken *)SySetBasePtr(pGen->pTokenSet));
	}
	pGen->bCastFlush = 1;
	pGen->nParseOnly = 0;
	pGen->bDeclQuiet = 0;
	for( i = 0 ; i < n ; ++i ){
		if( bParse && (aCast[i].nLine > nLine || (aCast[i].nLine == nLine && aCast[i].nIdx >= nAt)) ){
			break;
		}
		PH7_GenCompileError(pGen,8192 /* E_DEPRECATED */,aCast[i].nLine,
			"Non-canonical cast (%s) is deprecated, use the %s cast instead",
			aCastAlias[aCast[i].iAlias].zAlias,aCastAlias[aCast[i].iAlias].zCanon);
	}
	pGen->nParseOnly = nParseOnly;
	pGen->bDeclQuiet = bDeclQuiet;
	pGen->bCastFlush = 0;
	SySetReset(&pGen->aCastDepr);
}
/*
 * php's sentence for a quoted string the input ends inside, once its parser has
 * read up to it: a single-quoted one is handed over as the CONTENT read, a
 * double-quoted one wants what could still come before its quote.
 */
static sxi32 GenStateUntermStrEof(ph7_gen_state *pGen,SyToken *pTok)
{
	const char *zExp;
	PH7_GenFlushCastDepr(pGen,0,0);
	if( pTok->nType & (PH7_TK_HEREDOC|PH7_TK_NOWDOC) ){
		/* An EMPTY body, or one that interpolates, leaves php's parser with
		 * nothing to expect but the end it just met -- the body php read being
		 * the RAW rest of the input from its first byte: this lexer's stream
		 * drops a final line end and the body's own last one is stripped, so the
		 * token text alone comes back empty for a body of blank lines. The error
		 * is on the line the input ends on. */
		const char *zBody = pTok->sData.zString;
		const char *zOpen = 0,*zScan;
		sxu32 nEofLine = pTok->nLine + 1;
		int bSet;
		if( pGen->zScriptEnd && pGen->zScriptBase && zBody >= pGen->zScriptBase && zBody <= pGen->zScriptEnd ){
			/* the `<<<` the token began at, a label and a line end before the body */
			for( zScan = zBody ; zScan - 3 >= pGen->zScriptBase && zBody - zScan < 512 ; zScan-- ){
				if( zScan[-1] == '<' && zScan[-2] == '<' && zScan[-3] == '<' ){
					zOpen = zScan;
					break;
				}
			}
		}
		if( zOpen ){
			const char *zAfterLabel = zOpen;
			nEofLine = pTok->nLine;
			while( zAfterLabel < pGen->zScriptEnd && zAfterLabel[0] != '\n' ){
				zAfterLabel++;
			}
			if( zAfterLabel < pGen->zScriptEnd ){
				zAfterLabel++;
			}
			for( zScan = zOpen ; zScan < pGen->zScriptEnd ; zScan++ ){
				if( zScan[0] == '\n' ){
					nEofLine++;
				}
			}
			bSet = zAfterLabel < pGen->zScriptEnd;
		}else{
			for( zScan = zBody ; zScan < &zBody[pTok->sData.nByte] ; zScan++ ){
				if( zScan[0] == '\n' ){
					nEofLine++;
				}
			}
			bSet = pTok->sData.nByte > 0;
		}
		bSet = bSet && !((pTok->nType & PH7_TK_HEREDOC) && GenStateDqInterpolates(&pTok->sData));
		return bSet
			? PH7_GenCompileError(pGen,E_PARSE,nEofLine,
				"syntax error, unexpected end of file, "
				"expecting variable or heredoc end or \"${\" or \"{$\"")
			: PH7_GenCompileError(pGen,E_PARSE,nEofLine,
				"syntax error, unexpected end of file");
	}
	if( pTok->nType & PH7_TK_SSTR ){
		return PH7_GenCompileError(pGen,E_PARSE,pTok->nLine,
			"syntax error, unexpected string content \"%z\"",&pTok->sData);
	}
	zExp = pTok->sData.nByte < 1
		? "variable or string content or \"${\" or \"{$\""
		: (GenStateDqInterpolates(&pTok->sData) ? 0
		                                       : "variable or \"${\" or \"{$\"");
	return zExp
		? PH7_GenCompileError(pGen,E_PARSE,pTok->nLine,
			"syntax error, unexpected end of file, expecting %s",zExp)
		: PH7_GenCompileError(pGen,E_PARSE,pTok->nLine,
			"syntax error, unexpected end of file");
}
/*
 * Inline text a merged stream carries (PH7_GenMergeOpenChunks): a PH7_TK_OTHER
 * token whose pUserData is this marker and whose text is the run between a `?>`
 * and the next `<?php`, php's T_INLINE_HTML.
 */
static const int aInlineTextMark = 0;
PH7_PRIVATE int PH7_TokenIsInlineText(const SyToken *pTok)
{
	return (pTok->nType & PH7_TK_OTHER) && pTok->pUserData == (void *)&aInlineTextMark;
}
/* The line a raw PHP chunk's closing `?>` sits on: its first line plus the
 * newlines in its text and in the blank run the splitter trimmed off before
 * the tag (0 when the input's end closed it). */
PH7_PRIVATE sxu32 PH7_GenChunkCloseLine(const SyToken *pRaw)
{
	const char *z = pRaw->sData.zString;
	sxu32 n, nLine = pRaw->nLine;
	if( (SX_PTR_TO_INT(pRaw->pUserData) & 1) == 0 || z == 0 ){
		return 0;
	}
	for( n = 0 ; n < pRaw->sData.nByte ; n++ ){
		if( z[n] == '\n' ){
			nLine++;
		}
	}
	/* (the chunk's bytes are a slice of the script, and its `?>` follows) */
	for( z += pRaw->sData.nByte ; z[0] == ' ' || z[0] == '\t' || z[0] == '\r' || z[0] == '\n' ; z++ ){
		if( z[0] == '\n' ){
			nLine++;
		}
	}
	return nLine;
}
/*
 * A chunk that leaves a `{` open -- a class body, a closure's, an anonymous
 * class's around a method that prints a template (`function f() { ?>x<?php }`)
 * -- has its body delimited inside ONE token stream, and php's grammar runs
 * through the `?>` as if it were a `;` and the text after it as an echo
 * statement. Append the chunks that follow to this one's stream, each `?>` as
 * a `;` and each run of text as an inline-text token, until the brackets close
 * (or the file ends) -- a `(` or `[` left open too, where that `;` is php's
 * error. Only before any pointer into the set is taken: it grows.
 */
PH7_PRIVATE void PH7_GenMergeOpenChunks(ph7_gen_state *pGen,SySet *pTokenSet,const SyToken *pChunk)
{
	SyToken *pTok;
	sxi32 nNet = 0;
	sxu32 n;
	for( n = 0 ; n < SySetUsed(pTokenSet) ; n++ ){
		pTok = &((SyToken *)SySetBasePtr(pTokenSet))[n];
		if( pTok->nType & (PH7_TK_OCB|PH7_TK_LPAREN|PH7_TK_OSB) ){
			nNet++;
		}else if( pTok->nType & (PH7_TK_CCB|PH7_TK_RPAREN|PH7_TK_CSB) ){
			nNet--;
		}
	}
	while( nNet > 0 && (SX_PTR_TO_INT(pChunk->pUserData) & 1) && pGen->pRawIn < pGen->pRawEnd ){
		SyToken *pRaw = pGen->pRawIn;
		SyToken sTok;
		sxu32 nBase;
		while( pRaw < pGen->pRawEnd && pRaw->nType != PH7_TOKEN_PHP ){
			pRaw++;
		}
		/* the `?>`: php's `;` */
		SyZero(&sTok,sizeof(SyToken));
		sTok.nType = PH7_TK_SEMI;
		SyStringInitFromBuf(&sTok.sData,";",1);
		sTok.nLine = PH7_GenChunkCloseLine(pChunk);   /* (the `?>`'s own line) */
		if( sTok.nLine == 0 ){
			sTok.nLine = SySetUsed(pTokenSet) > 0
				? ((SyToken *)SySetPeek(pTokenSet))->nLine : pChunk->nLine;
		}
		SySetPut(pTokenSet,(const void *)&sTok);
		for( ; pGen->pRawIn < pRaw ; pGen->pRawIn++ ){
			if( pGen->pRawIn->sData.nByte < 1 ){
				continue;   /* an empty run prints nothing, and is no statement */
			}
			SyZero(&sTok,sizeof(SyToken));
			sTok.nType = PH7_TK_OTHER;
			sTok.pUserData = (void *)&aInlineTextMark;
			sTok.sData = pGen->pRawIn->sData;
			sTok.nLine = pGen->pRawIn->nLine;
			SySetPut(pTokenSet,(const void *)&sTok);
		}
		if( pRaw >= pGen->pRawEnd ){
			/* the file ends in text: the stream is the file's last, and the
			 * brace still open is php's `Unclosed '{'` at its end */
			pGen->bChunkAtEof = pGen->bChunkLast = 1;
			break;
		}
		nBase = SySetUsed(pTokenSet);
		PH7_TokenizePHP(SyStringData(&pRaw->sData),SyStringLength(&pRaw->sData),pRaw->nLine,pTokenSet,&pGen->aTrivia);
		if( (SX_PTR_TO_INT(pRaw->pUserData) & 2) && nBase < SySetUsed(pTokenSet) ){
			/* `<?=`: its `=` opens an echo statement (PH7_CompilePHP) */
			pTok = &((SyToken *)SySetBasePtr(pTokenSet))[nBase];
			if( pTok->nType & PH7_TK_EQUAL ){
				pTok->nType = PH7_TK_KEYWORD;
				pTok->pUserData = SX_INT_TO_PTR(PH7_TKWRD_ECHO);
				SyStringInitFromBuf(&pTok->sData,zShortEchoWord,sizeof(zShortEchoWord)-1);
			}
		}
		for( n = nBase ; n < SySetUsed(pTokenSet) ; n++ ){
			pTok = &((SyToken *)SySetBasePtr(pTokenSet))[n];
			if( pTok->nType & (PH7_TK_OCB|PH7_TK_LPAREN|PH7_TK_OSB) ){
				nNet++;
			}else if( pTok->nType & (PH7_TK_CCB|PH7_TK_RPAREN|PH7_TK_CSB) ){
				nNet--;
			}
		}
		pChunk = pRaw;
		pGen->pRawIn = &pRaw[1];
		pGen->bChunkAtEof = (sxi8)((SX_PTR_TO_INT(pRaw->pUserData) & 1) == 0);
		pGen->bChunkLast = pGen->bChunkAtEof;
		pGen->nChunkCloseLine = PH7_GenChunkCloseLine(pRaw);
	}
}
/* The parse ran through without the string's end coming up: its sentence now,
 * ahead of a compile fatal held for the end (nothing else was refused). */
static void GenStateUntermStrAfter(ph7_gen_state *pGen)
{
	SyToken *pTok = pGen->pUntermStr;
	if( pTok == 0 ){
		return;
	}
	pGen->pUntermStr = 0;
	if( pGen->nErr == 0 || (pGen->bFatalHeld && pGen->nErr == (sxu32)pGen->nFatal) ){
		if( pGen->bFatalHeld ){
			pGen->bFatalArmed = 1;
		}
		GenStateUntermStrEof(pGen,pTok);
	}
}
/* Likewise a block comment the input ends inside. */
static void GenStateUntermCommentAfter(ph7_gen_state *pGen)
{
	sxu32 nLine = pGen->nUntermComment;
	if( nLine == 0 ){
		return;
	}
	pGen->nUntermComment = 0;
	if( pGen->nErr == 0 || (pGen->bFatalHeld && pGen->nErr == (sxu32)pGen->nFatal) ){
		if( pGen->bFatalHeld ){
			pGen->bFatalArmed = 1;
		}
		PH7_GenFlushCastDepr(pGen,0,0);
		PH7_GenCompileError(pGen,E_PARSE,nLine,"Unterminated comment starting line %u",nLine);
	}
}
static sxi32 PH7_CompilePHP(
	ph7_gen_state *pGen,  /* Code generator state */
	SySet *pTokenSet,     /* Token set */
	int is_expr           /* TRUE if we are dealing with a simple expression */
	)
{
	SyToken *pScript = pGen->pRawIn; /* Script to compile */
	sxi32 rc;
	if( pGen->pTokenSet == pTokenSet ){
		/* An earlier chunk of this unit; a nested unit's first chunk finds its
		 * includer's set here instead. */
		PH7_GenCarryBraces(pGen);
	}
	/* Reset the token set (and its trivia sidecar) */
	SySetReset(&(*pTokenSet));
	SySetReset(&pGen->aTrivia);
	/* Mark as the default token set */
	pGen->pTokenSet = &(*pTokenSet);
	/* Advance the stream cursor */
	pGen->pRawIn++;
	pGen->pUntermStr = 0;
	pGen->nUntermComment = 0;
	/* Tokenize the PHP chunk first */
	PH7_TokenizePHP(SyStringData(&pScript->sData),SyStringLength(&pScript->sData),pScript->nLine,&(*pTokenSet),&pGen->aTrivia);
	pGen->pTriviaSet = &(*pTokenSet);
	/* The raw tokenizer marked whether this chunk was closed by a `?>`; only one
	 * that met the end of the FILE can leave a statement unterminated. */
	pGen->bChunkAtEof = (sxi8)((SX_PTR_TO_INT(pScript->pUserData) & 1) == 0);
	pGen->bChunkLast = pGen->bChunkAtEof;
	pGen->nChunkCloseLine = PH7_GenChunkCloseLine(pScript);
	pGen->bInputDone = 0;
	if( !is_expr ){
		PH7_GenMergeOpenChunks(pGen,pTokenSet,pScript);   /* (a `{` left open across a `?>`) */
	}
	/* Point to the head and tail of the token stream. */
	pGen->pIn  = (SyToken *)SySetBasePtr(pTokenSet);
	pGen->pEnd = &pGen->pIn[SySetUsed(pTokenSet)];
	rc = GenStateAttrCutRefused(&(*pGen));
	if( rc != SXRET_OK ){
		return rc;
	}
	/* php REMOVED `(real)` in its SCANNER, so the refusal belongs to the chunk and
	 * not to the expression the cast sits in: `strlen(real)` -- where the token is
	 * never an operator at all -- reports the same sentence, and reports it as a
	 * PARSE error rather than the fatal `(unset)` gets from the compiler. */
	{
		SyToken *pTok;
		sxi32 nBraceOpen = 0;
		for( pTok = pGen->pIn ; pTok < pGen->pEnd ; pTok++ ){
			if( pTok->nType & PH7_TK_OCB ){
				nBraceOpen++;
			}else if( pTok->nType & PH7_TK_CCB ){
				nBraceOpen--;
			}
		}
		pGen->nBraceNet += nBraceOpen;
		if( nBraceOpen > 0 ){
			/* A `{` this chunk never closes: php's parser reports THAT at the end of
			 * the file, ahead of any statement it left open and ahead of a string or
			 * heredoc the scanner was still inside. Stand the end-of-input questions
			 * down and let the block compiler say its own `Unclosed '{'`. */
			pGen->bChunkAtEof = 0;
		}
		for( pTok = pGen->pIn ; pTok < pGen->pEnd ; pTok++ ){
			if( pTok->nType & PH7_TK_ALIAS_CAST ){
				/* php 8.5 announces the four alias SPELLINGS -- (integer), (boolean),
				 * (double), (binary) -- from its SCANNER, not from the compiler: the
				 * sentence comes out for `strlen(integer)`, where the token is never a
				 * cast at all, and it comes out ahead of a parse error further down the
				 * file -- but not for a cast past one (PH7_GenFlushCastDepr). It is one
				 * line per OCCURRENCE in the source, not per execution: a cast inside a
				 * function nobody calls still announces itself, and one inside a loop
				 * announces itself once. Nothing about the cast changes -- the spelling
				 * is what is deprecated -- so this only reports.
				 *
				 * Each of the four is the only alias of its target, so the canonical
				 * token text the lexer left behind names both halves of the sentence. */
				GenCastDepr sCast;
				for( sCast.iAlias = 0 ; sCast.iAlias < SX_ARRAYSIZE(aCastAlias) ; ++sCast.iAlias ){
					if( pTok->sData.nByte == (sxu32)aCastAlias[sCast.iAlias].nCanon
					 && SyMemcmp((const void *)pTok->sData.zString,
					             (const void *)aCastAlias[sCast.iAlias].zCanon,pTok->sData.nByte) == 0 ){
						sCast.nLine = pTok->nLine;
						sCast.nIdx = (sxu32)(pTok - pGen->pIn);
						SySetPut(&pGen->aCastDepr,(const void *)&sCast);
						break;
					}
				}
			}
			if( (pTok->nType & PH7_TK_OP) && pTok->sData.nByte == sizeof("(real)")-1
			 && SyMemcmp((const void *)pTok->sData.zString,(const void *)"(real)",sizeof("(real)")-1) == 0 ){
				PH7_GenFlushCastDepr(pGen,0,0);
				return PH7_GenCompileError(pGen,E_PARSE,pTok->nLine,
					"The (real) cast has been removed, use (float) instead");
			}
			if( (pTok->nType & PH7_TK_UNTERM)
			 && (pTok->nType & (PH7_TK_DSTR|PH7_TK_HEREDOC|PH7_TK_NOWDOC))
			 && pGen->bChunkAtEof == 0 ){
				/* php's parser reaches the end of file with the string still open and
				 * reports the UNCLOSED BRACE first -- the scanner is mid-interpolation
				 * there and has nothing of its own to say. (A single-quoted string and
				 * a block comment do: their sentences win over the brace, which is why
				 * only these three yield.) Leave it to the compile below. */
				continue;
			}
			if( (pTok->nType & PH7_TK_UNTERM) && (pTok->nType & PH7_TK_NUM) == 0 ){
				/* Every cast the scanner met on its way here is announced first. */
				PH7_GenFlushCastDepr(pGen,0,0);
				/* A quote, heredoc or block comment the input ran out under. php
				 * refuses the file for each; this used to take the rest of it as the
				 * lexeme's body and RUN the program (`<?php echo 'a` printed `a`).
				 * The wording is php's own per shape -- its scanner reports what it
				 * was still waiting for. */
				if( pTok->nType & (PH7_TK_SSTR|PH7_TK_DSTR) ){
					sxi32 rcDq;
					if( (pTok->nType & PH7_TK_DSTR) && GenStateDqCurlyRanOut(pGen,pTok,&rcDq) ){
						return rcDq;
					}
					/* php's parser reads up to the string first: one it refuses
					 * where it stands (`1 "abc`) is named there, a bracket left
					 * open at the end is the scanner's, and only a string the parse
					 * reaches cleanly ends in its own sentence (GenStateUntermStrEof),
					 * raised when the parse runs out -- or after it. */
					pGen->pUntermStr = pTok;
					continue;
				}
				if( pTok->nType & (PH7_TK_HEREDOC|PH7_TK_NOWDOC) ){
					/* ...and a heredoc: its sentence once the parse reaches it, a
					 * refusal before it (another heredoc's indentation, a stray
					 * token) going first (GenStateUntermStrEof) */
					pGen->pUntermStr = pTok;
					continue;
				}
				/* A block comment, whose sentence names where it began -- once the
				 * parse asks for a token past the last (`$a = + ;` before it is the `;`).
				 * The scanner left it last: it is no token of the stream. */
				pGen->nUntermComment = pTok->nLine;
				SySetTruncate(pTokenSet,(sxu32)(pTok - pGen->pIn));
				pGen->pEnd = pTok;
				break;
			}
		}
	}
	if( is_expr ){
		rc = SXERR_EMPTY;
		if( pGen->pIn < pGen->pEnd ){
			/* A simple expression,compile it */
			rc = PH7_CompileExpr(pGen,0,0);
		}
		GenStateUntermStrAfter(pGen);
		GenStateUntermCommentAfter(pGen);
		PH7_GenFlushCastDepr(pGen,0,0);
		/* Emit the DONE instruction */
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_DONE,(rc != SXERR_EMPTY ? 1 : 0),0,0,0);
		return SXRET_OK;
	}
	if( pGen->pIn < pGen->pEnd && ( pGen->pIn->nType & PH7_TK_EQUAL )
	 && (SX_PTR_TO_INT(pScript->pUserData) & 2) ){
		static const sxu32 nKeyID = PH7_TKWRD_ECHO;
		/*
		 * Shortcut syntax for the 'echo' language construct -- for the `<?=` tag
		 * alone, whose `=` is glued to the tag: php has no such shortcut after
		 * `<?php`, where `<?php = 2;` is its parse error at the `=`.
		 * According to the PHP reference manual:
		 *  echo() also has a shortcut syntax, where you can
		 *  immediately follow
		 *  the opening tag with an equals sign as follows:
		 *  <?= 4+5?> is the same as <?echo 4+5?>
		 * Symisc extension:
		 *   This short syntax works with all PHP opening
		 *   tags unlike the default PHP engine that handle
		 *   only short tag.
		 */
		/* `<?=` opens the block with an `echo` STATEMENT, and the block goes on
		 * after it: `<?= 2; echo 3 ?>` prints both, and `<?= 2` at the end of the
		 * input wants its `;` as `<?php echo 2` does. Rename the token and let
		 * the statement loop compile the whole block. */
		pGen->pIn->nType = PH7_TK_KEYWORD;
		pGen->pIn->pUserData = SX_INT_TO_PTR(nKeyID);
		SyStringInitFromBuf(&pGen->pIn->sData,"echo",sizeof("echo")-1);
	}
	/* Compile the PHP chunk */
	rc = GenStateCompileChunk(pGen,0);
	GenStateUntermStrAfter(pGen);
	GenStateUntermCommentAfter(pGen);
	PH7_GenFlushCastDepr(pGen,0,0);
	/* Fix exceptions jumps */
	GenStateFixJumps(pGen->pCurrent,PH7_OP_THROW,PH7_VmInstrLength(pGen->pVm));
	/* (the gotos are fixed once the whole script has compiled: a label may stand
	 * in a later `<?php` block, `goto a; ?>x<?php a:`) */
	SySetReset(&pGen->aNullsafeJmp);
	/* Compilation result */
	return rc;
}
/*
 * Compile a raw chunk. The raw chunk can contain PHP code embedded
 * in HTML, XML and so on. This function handle all the stuff.
 * This is the only compile interface exported from this file.
 */
PH7_PRIVATE sxi32 PH7_CompileScript(
	ph7_vm *pVm,        /* Generate PH7 byte-codes for this Virtual Machine */
	SyString *pScript,  /* Script to compile */
	sxi32 iFlags        /* Compile flags */
	)
{
	SySet aPhpToken,aRawToken;
	ph7_gen_state *pCodeGen;
	ph7_value *pRawObj;
	sxu32 nObjIdx;
	sxi32 nRawObj;
	sxu32 nRawLen;
	int is_expr;
	sxi8 bSavedStrict;
	sxi8 bSavedStrictLocked;
	sxi8 bSavedEncodingLocked;
	sxi32 nSavedTicks;
	sxi8 bSavedNsNamed,bSavedNsBracketed,bSavedInNsBlock;
	sxi8 bSavedHalted,bSavedHaltSeen;
	sxu32 aSavedBraceCarry[PHL_BRACE_CARRY];
	sxi32 nSavedBraceCarry;
	sxu32 nSavedHaltOffset;
	const char *zSavedScriptBase,*zSavedScriptEnd;
	const char *zFileBase;
	SyToken *pSavedIn,*pSavedEnd;
	sxu32 nGotoBase,nLabelBase;   /* this script's own gotos and labels start here */
	sxu32 nHeldDiagBase,nSavedParseErr;   /* this script's held diagnostics start here */
	sxi32 rc;
	sxu32 nBaseLine = 1;
	if( pScript->nByte < 1 ){
		/* Nothing to compile */
		return PH7_OK;
	}
	/* Kept before the shebang skip below: php counts __COMPILER_HALT_OFFSET__
	 * from the first byte on DISK, shebang line included. */
	zFileBase = pScript->zString;
	/* php skips a "#!" shebang on the first line of a CLI script: consume it
	 * (including its newline) so it is not echoed as inline text, and bump the
	 * base line to 2 so the code below still reports php-matching line numbers. */
	if( pScript->nByte >= 2 && pScript->zString[0]=='#' && pScript->zString[1]=='!' ){
		const char *z = pScript->zString;
		const char *zEnd = &z[pScript->nByte];
		while( z < zEnd && z[0] != '\n' ){ z++; }
		if( z < zEnd ){ z++; } /* consume the newline too */
		pScript->nByte -= (sxu32)(z - pScript->zString);
		pScript->zString = z;
		nBaseLine = 2;
		if( pScript->nByte < 1 ){
			return PH7_OK;
		}
	}
	/* Each compiled file has its own strict_types scope. Save the outer
	 * file's flags so include/require restore them on return. */
	pCodeGen = &pVm->sCodeGen;
#if defined(__UNIXES__) || defined(__WINNT__)
	if( pCodeGen->zStackLow == 0 && PH7_OsStackBounds(&pCodeGen->zStackLow,&pCodeGen->zStackHigh)
	 && pCodeGen->zStackHigh - pCodeGen->zStackLow > (512 << 10) ){
		/* what the refusal leaves for itself: the message and the unwinding */
		pCodeGen->zStackFloor = pCodeGen->zStackLow + (192 << 10);
	}else if( pCodeGen->zStackFloor == 0 ){
		pCodeGen->zStackLow = 0;
	}
#endif
	/* aPhpToken below is a LOCAL token set: once it is released at `cleanup`, any
	 * pGen->pIn/pEnd still pointing into it DANGLE. PH7_VmEmitInstr reads pIn to stamp
	 * each instruction's source line, and instructions are still emitted after this
	 * function returns (VmEvalChunk's trailing OP_DONE) -- a use-after-free ASan caught
	 * immediately. Save the caller's cursor and restore it on the way out, so an
	 * enclosing compile keeps its (live) tokens and the top level goes back to NULL. */
	pSavedIn = pCodeGen->pIn;
	pSavedEnd = pCodeGen->pEnd;
	bSavedStrict = pCodeGen->bStrictTypes;
	bSavedStrictLocked = pCodeGen->bStrictTypesLocked;
	bSavedEncodingLocked = pCodeGen->bEncodingLocked;
	pCodeGen->bStrictTypes = 0;
	pCodeGen->bStrictTypesLocked = 0;
	pCodeGen->bEncodingLocked = 0;
	/* ...and so is declare(ticks): an included file, and eval()'d code, start
	 * without it. */
	nSavedTicks = pCodeGen->nTicks;
	pCodeGen->nTicks = 0;
	/* The namespace placement state is per FILE as well (php's file_context). */
	bSavedNsNamed = pCodeGen->bNsNamed;
	bSavedNsBracketed = pCodeGen->bNsBracketed;
	bSavedInNsBlock = pCodeGen->bInNsBlock;
	pCodeGen->bNsNamed = 0;
	pCodeGen->bNsBracketed = 0;
	pCodeGen->bInNsBlock = 0;
	/* The halt is per-FILE too, and an include compiles inside its includer. */
	bSavedHalted = pCodeGen->bHalted;
	bSavedHaltSeen = pCodeGen->bHaltSeen;
	nSavedHaltOffset = pCodeGen->nHaltOffset;
	zSavedScriptBase = pCodeGen->zScriptBase;
	zSavedScriptEnd = pCodeGen->zScriptEnd;
	pCodeGen->bHalted = 0;
	pCodeGen->bHaltSeen = 0;
	pCodeGen->nHaltOffset = 0;
	pCodeGen->zScriptBase = zFileBase;
	pCodeGen->zScriptEnd = &pScript->zString[pScript->nByte];
	/* So is the scanner's bracket stack. */
	SyMemcpy((const void *)pCodeGen->aBraceCarry,(void *)aSavedBraceCarry,sizeof(aSavedBraceCarry));
	nSavedBraceCarry = pCodeGen->nBraceCarry;
	/* Initialize the tokens containers */
	SySetInit(&aRawToken,&pVm->sAllocator,sizeof(SyToken));
	SySetInit(&aPhpToken,&pVm->sAllocator,sizeof(SyToken));
	SySetAlloc(&aPhpToken,0xc0);
	is_expr = 0;
	if( iFlags & PH7_PHP_ONLY ){
		SyToken sTmp;
		/* PHP only: -*/
		sTmp.nLine = 1;
		sTmp.nType = PH7_TOKEN_PHP;
		sTmp.pUserData = 0;
		SyStringDupPtr(&sTmp.sData,pScript);
		SySetPut(&aRawToken,(const void *)&sTmp);
		if( iFlags & PH7_PHP_EXPR ){
			/* A simple PHP expression */
			is_expr = 1;
		}
	}else{
		/* Tokenize raw text */
		SySetAlloc(&aRawToken,32);
		PH7_TokenizeRawText(pScript->zString,pScript->nByte,&aRawToken,nBaseLine,!pVm->bShortTagOff);
	}
	/* Where the end of INPUT sits. php reports `unexpected end of file` at the line
	 * the file ENDS on, which is past the last token whenever anything follows it --
	 * a trailing newline always does -- and the chunk a statement was cut off in
	 * does not carry that: the raw splitter hands it the source up to its last byte
	 * of code, newline excluded. Counted here, where the whole script is still in
	 * hand, and read back by PH7_GenSyntaxError's end-of-file branch. */
	{
		sxu32 i;
		pCodeGen->nChunkEofLine = nBaseLine;
		pCodeGen->nBraceNet = 0;
		pCodeGen->nBraceCarry = 0;
		for( i = 0 ; i < pScript->nByte ; ++i ){
			if( pScript->zString[i] == '\n' ){
				pCodeGen->nChunkEofLine++;
			}
		}
	}
	/* Process high-level tokens */
	pCodeGen->pRawIn = (SyToken *)SySetBasePtr(&aRawToken);
	pCodeGen->pRawEnd = &pCodeGen->pRawIn[SySetUsed(&aRawToken)];
	/*
	 * Where `__halt_compiler();` sits, decided BEFORE anything compiles: the
	 * constant it defines may be read ahead of the statement that sets it (and
	 * in an earlier chunk than the one holding it), exactly as it may under php,
	 * whose compiler registers the constant for the whole file. The scan costs a
	 * second tokenization of every PHP chunk, so it only runs when the file
	 * contains the identifier at all -- which no ordinary program does.
	 */
	if( GenStateMentionsHalt(pScript->zString,pScript->nByte) ){
		GenStateScanHaltOffset(pCodeGen,&aRawToken,zFileBase);
		if( pCodeGen->bHaltSeen ){
			/* ...which the file keeps for as long as its code does. */
			SyString *pFile = (SyString *)SySetPeek(&pVm->aFiles);
			if( pFile && pFile->nByte > 0 ){
				SyBlobAppend(&pVm->sHaltFiles,pFile->zString,pFile->nByte);
				SyBlobAppend(&pVm->sHaltFiles,"",1);
			}
		}
	}
	rc = PH7_OK;
	pCodeGen->nCompiling++;
	nHeldDiagBase = SySetUsed(&pCodeGen->aHeldDiag);
	nSavedParseErr = pCodeGen->nParseErr;
	pCodeGen->nParseErr = 0;
	nGotoBase = SySetUsed(&pCodeGen->aGoto);
	nLabelBase = SySetUsed(&pCodeGen->aLabel);
	if( is_expr ){
		/* Compile the expression */
		rc = PH7_CompilePHP(pCodeGen,&aPhpToken,TRUE);
		goto cleanup;
	}
	nObjIdx = 0;
	/* Start the compilation process */
	for(;;){
		if( pCodeGen->pRawIn >= pCodeGen->pRawEnd ){
			break; /* No more tokens to process */
		}
		if( pCodeGen->pRawIn->nType & PH7_TOKEN_PHP ){
			/* Compile the PHP chunk */
			rc = PH7_CompilePHP(pCodeGen,&aPhpToken,FALSE);
			if( rc == SXERR_ABORT ){
				break;
			}
			if( pCodeGen->bHalted ){
				/* `__halt_compiler();` -- the rest of the FILE is data, inline
				 * text between later chunks included. */
				break;
			}
			{
				/* The `?>` that ended the chunk is php's `;`: an empty statement of
				 * its own unless it ended the last one -- after a `;`, a `}` or no
				 * statement at all -- and declare(encoding) allows none before it. */
				SyToken *pTok = (SyToken *)SySetBasePtr(&aPhpToken);
				sxu32 nTok = SySetUsed(&aPhpToken);
				if( nTok == 0 || (pTok[nTok-1].nType & (PH7_TK_SEMI|PH7_TK_CCB)) ){
					pCodeGen->bEncodingLocked = 1;
				}
			}
			continue;
		}
		/* Raw chunk: [i.e: HTML, XML, etc.] */
		nRawObj = 0;
		nRawLen = 0;
		while( (pCodeGen->pRawIn < pCodeGen->pRawEnd) && (pCodeGen->pRawIn->nType != PH7_TOKEN_PHP) ){
			if( pCodeGen->pRawIn->sData.nByte < 1 ){
				/* An empty run -- what eval()'s `<?php` wrapper leaves in front of
				 * the code -- prints nothing, and must not cost a literal slot per
				 * compile. */
				pCodeGen->pRawIn++;
				continue;
			}
			/* Consume the raw chunk without any processing. Its value is its
			 * bytes, so it shares the literal table: one slot per text, not one
			 * per compile of a unit included again and again. */
			if( GenStateFindLiteral(pCodeGen,&pCodeGen->pRawIn->sData,&nObjIdx) != SXRET_OK ){
				pRawObj = PH7_ReserveConstObj(&(*pVm),&nObjIdx);
				if( pRawObj == 0 ){
					rc = SXERR_MEM;
					break;
				}
				PH7_MemObjInitFromString(pVm,pRawObj,&pCodeGen->pRawIn->sData);
				if( pCodeGen->pRawIn->sData.nByte < 1024 ){
					GenStateInstallLiteral(pCodeGen,pRawObj,nObjIdx);
				}
			}
			/* Emit the load constant instruction */
			PH7_VmEmitInstr(&(*pVm),PH7_OP_LOADC,0,nObjIdx,0,0);
			++nRawObj;
			nRawLen += pCodeGen->pRawIn->sData.nByte;
			pCodeGen->pRawIn++; /* Next chunk */
		}
		if( nRawObj > 0 ){
			/* Emit the consume instruction */
			PH7_VmEmitInstr(&(*pVm),PH7_OP_CONSUME,nRawObj,0,0,0);
			/* inline text is an echo statement to php, and ticks like one -- when
			 * there is text: an empty run between `?>` and `<?php` is no statement */
			if( nRawLen > 0 ){
				GenStateEmitTick(pCodeGen);
				/* ...and code: a declare after it comes too late */
				pCodeGen->bStrictTypesLocked = 1;
				pCodeGen->bEncodingLocked = 1;
			}
		}
	}
cleanup:
	/* Fix the gotos now: every label of the script is known, whichever `<?php`
	 * block it stands in */
	if( rc != SXERR_ABORT && GenStateFixGoto(pCodeGen,nGotoBase) == SXERR_ABORT ){
		rc = SXERR_ABORT;
	}
	SySetTruncate(&pCodeGen->aGoto,nGotoBase);
	SySetTruncate(&pCodeGen->aLabel,nLabelBase);
	GenFlushHeldDiag(pCodeGen,nHeldDiagBase,pCodeGen->nParseErr > 0);
	pCodeGen->nParseErr = nSavedParseErr;
	PH7_GenFlushHeldFatal(pCodeGen);
	pCodeGen->nCompiling--;
	/* Drop the cursor into the token set BEFORE the set is freed (see above). */
	pCodeGen->pIn = pSavedIn;
	pCodeGen->pEnd = pSavedEnd;
	SySetRelease(&aRawToken);
	SySetRelease(&aPhpToken);
	/* Restore outer file's strict_types scope */
	pCodeGen->bStrictTypes = bSavedStrict;
	pCodeGen->bStrictTypesLocked = bSavedStrictLocked;
	pCodeGen->bEncodingLocked = bSavedEncodingLocked;
	pCodeGen->nTicks = nSavedTicks;
	pCodeGen->bNsNamed = bSavedNsNamed;
	pCodeGen->bNsBracketed = bSavedNsBracketed;
	pCodeGen->bInNsBlock = bSavedInNsBlock;
	/* ...and its halt state. */
	pCodeGen->bHalted = bSavedHalted;
	pCodeGen->bHaltSeen = bSavedHaltSeen;
	pCodeGen->nHaltOffset = nSavedHaltOffset;
	pCodeGen->zScriptBase = zSavedScriptBase;
	pCodeGen->zScriptEnd = zSavedScriptEnd;
	SyMemcpy((const void *)aSavedBraceCarry,(void *)pCodeGen->aBraceCarry,sizeof(aSavedBraceCarry));
	pCodeGen->nBraceCarry = nSavedBraceCarry;
	return rc;
}
/*
 * Utility routines.Initialize the code generator.
 */
PH7_PRIVATE sxi32 PH7_InitCodeGenerator(
	ph7_vm *pVm,       /* Target VM */
	ProcConsumer xErr, /* Error log consumer callabck  */
	void *pErrData     /* Last argument to xErr() */
	)
{
	ph7_gen_state *pGen = &pVm->sCodeGen;
	/* Zero the structure */
	SyZero(pGen,sizeof(ph7_gen_state));
	/* Initial state */
	pGen->pVm  = &(*pVm);
	pGen->xErr = xErr;
	pGen->pErrData = pErrData;
	SySetInit(&pGen->aLabel,&pVm->sAllocator,sizeof(Label));
	SySetInit(&pGen->aGoto,&pVm->sAllocator,sizeof(JumpFixup));
	SySetInit(&pGen->aLoopParent,&pVm->sAllocator,sizeof(sxu32));
	SySetInit(&pGen->aScope,&pVm->sAllocator,sizeof(GenScope));
	pGen->nLoopId = pGen->nCurLoopId = 0;
	SySetInit(&pGen->aNullsafeJmp,&pVm->sAllocator,sizeof(sxu32));
	SySetInit(&pGen->aMainStatic,&pVm->sAllocator,sizeof(SyString));
	SySetInit(&pGen->aTrivia,&pVm->sAllocator,sizeof(ph7_trivia));
	SySetInit(&pGen->aCastDepr,&pVm->sAllocator,sizeof(GenCastDepr));
	SySetInit(&pGen->aHeldDiag,&pVm->sAllocator,sizeof(GenHeldDiag));
	SySetInit(&pGen->aPendingAttrs,&pVm->sAllocator,sizeof(ph7_trivia));
	SyHashInit(&pGen->hLiteral,&pVm->sAllocator,0,0);
	SyHashInit(&pGen->hNumLiteral,&pVm->sAllocator,0,0);
	SyHashInit(&pGen->hVar,&pVm->sAllocator,0,0);
	/* Error log buffer */
	SyBlobInit(&pGen->sErrBuf,&pVm->sAllocator);
	SyBlobInit(&pGen->sFirstErr,&pVm->sAllocator);
	/* General purpose working buffer */
	SyBlobInit(&pGen->sWorker,&pVm->sAllocator);
	/* Namespace state */
	SyBlobInit(&pGen->sNamespace,&pVm->sAllocator);
	GenStateInitUseImports(&(*pGen),&(*pVm));
	GenStateInitSeenSymbols(&(*pGen),&(*pVm));
	/* Create the global scope */
	GenStateInitBlock(pGen,&pGen->sGlobal,GEN_BLOCK_GLOBAL,PH7_VmInstrLength(&(*pVm)),0);
	/* Point to the global scope */
	pGen->pCurrent = &pGen->sGlobal;
	return SXRET_OK;
}
/*
 * Utility routines. Reset the code generator to it's initial state.
 */
PH7_PRIVATE sxi32 PH7_ResetCodeGenerator(
	ph7_vm *pVm,       /* Target VM */
	ProcConsumer xErr, /* Error log consumer callabck  */
	void *pErrData     /* Last argument to xErr() */
	)
{
	ph7_gen_state *pGen = &pVm->sCodeGen;
	GenBlock *pBlock,*pParent;
	/* Reset state */
	SySetReset(&pGen->aLabel);
	SySetReset(&pGen->aGoto);
	SySetReset(&pGen->aNullsafeJmp);
	SySetReset(&pGen->aMainStatic);
	/* The loop and try/catch/finally block tables only relate this unit's labels
	 * and gotos (both just reset): an eval() of a try in a loop grew them by an
	 * entry per block per compile, each scope naming a try record long freed */
	SySetReset(&pGen->aLoopParent);
	SySetReset(&pGen->aScope);
	pGen->nLoopId = pGen->nCurLoopId = 0;
	pGen->nCurScopeId = 0;
	SySetReset(&pGen->aTrivia);
	pGen->pTriviaSet = 0;
	SySetReset(&pGen->aPendingAttrs);
	SySetReset(&pGen->aCastDepr);
	SyStringInitFromBuf(&pGen->sPendingDoc,0,0);
	SyBlobRelease(&pGen->sErrBuf);
	SyBlobRelease(&pGen->sFirstErr);
	SyBlobRelease(&pGen->sWorker);
	SyBlobRelease(&pGen->sNamespace);
	SyBlobInit(&pGen->sNamespace,&pVm->sAllocator);
	GenStateResetUseImports(&(*pGen),&(*pVm));
	/* A fresh compile unit has declared nothing yet. */
	GenStateResetSeenSymbols(&(*pGen),&(*pVm));
	/* Note: pGen->hVar and pGen->hLiteral are intentionally NOT reset here.
	 * They intern variable names and literal strings that are referenced by
	 * compiled bytecode (pInstr->p3) and runtime frame hash tables (pFrame->hVar).
	 * Releasing them would either leak the interned strings or require freeing
	 * memory still in use.  The entries use pool memory but are bounded by the
	 * number of unique names, which is acceptable. */
	/* Point to the global scope */
	pBlock = pGen->pCurrent;
	while( pBlock->pParent != 0 ){
		pParent = pBlock->pParent;
		GenStateFreeBlock(pBlock);
		pBlock = pParent;
	}
	/* ...whose forward jumps were the last unit's: every one is fixed by the end
	 * of its compile (a fixed entry stays marked, never removed), so the list
	 * grew by an entry per top-level throw expression per compile */
	SySetReset(&pGen->sGlobal.aJumpFix);
	SySetReset(&pGen->sGlobal.aPostContFix);
	pGen->xErr = xErr;
	pGen->pErrData = pErrData;
	pGen->pCurrent = &pGen->sGlobal;
	pGen->pRawIn = pGen->pRawEnd = 0;
	pGen->pIn = pGen->pEnd = 0;
	pGen->nErr = 0;
	pGen->bFatalHeld = 0;
	pGen->nFatal = 0;
	pGen->nFirstErrLine = 0;
	pGen->iFirstErrTrace = PH7_FATAL_TRACE_COMPILE;
	pGen->bFirstErrCompile = 0;
	pGen->bParseThrows = 0;
	pGen->bMemberBlockEnd = 0;
	pGen->bDeclCheck = 0;
	pGen->pOblige = 0;     /* an outer class's unresolved pairs are not this unit's */
	pGen->bObligeRun = 0;
	pGen->bDeclQuiet = pVm->bDeclQuietNext;
	pVm->bDeclQuietNext = 0;
	pGen->iFatalTrace = PH7_FATAL_TRACE_COMPILE;
	/* Clear the class-body context (a prior compile aborted mid-class-body would
	 * otherwise leave these live for the next eval/include on this VM). */
	pGen->pCurClass = 0;
	pGen->pCurClassBlock = 0;
	pGen->iInMemberDefault = 0;
	pGen->nConstExpr = 0;
	pGen->nAttrTargetLine = 0;
	pGen->nAttrLineHint = 0;
	pGen->nNoConstSubst = 0;
	pGen->pDeclProp = 0;
	pGen->pDeclPropBlock = 0;
	return SXRET_OK;
}
/*
 * Save the code generator's compile-position state and hand the live generator a
 * fresh, empty one for a NESTED compilation unit.
 *
 * A require/include normally runs at execution time, when no compile is in flight,
 * so VmEvalChunk can call PH7_ResetCodeGenerator to wipe the generator. But an
 * autoload can fire in the MIDDLE of compiling a class: resolving `class Child
 * extends Base` calls PH7_VmExtractClass, which triggers the autoloader, whose
 * body `require`s Base's file — a nested compile while the outer one is mid-token.
 * PH7_ResetCodeGenerator would then blow away the outer compile's cursor
 * (pIn/pEnd), current block, use-imports, labels, etc.; the outer parse resumes
 * with pIn == NULL and reports a bogus "Expected '{' after class 'Child'". (Common
 * in every real framework: Composer autoloads parent classes on demand.)
 *
 * This snapshots the position/scope fields into *pSaved (a caller-stack
 * ph7_gen_state used purely as storage) and re-initializes the live generator's
 * position containers to FRESH, empty ones WITHOUT releasing the outer's (the
 * snapshot now owns those). hLiteral/hNumLiteral/hVar are intentionally left LIVE
 * and shared — compiled bytecode interns names/literals into them and they grow
 * monotonically (exactly why PH7_ResetCodeGenerator keeps them); restoring an old
 * copy of those headers after a nested grow would use-after-free the bucket array.
 */
PH7_PRIVATE void PH7_CompilerSaveState(ph7_vm *pVm,ph7_gen_state *pSaved,ProcConsumer xErr,void *pErrData)
{
	ph7_gen_state *pGen = &pVm->sCodeGen;
	/* Shallow-copy every field; the position containers below are then replaced
	 * with fresh ones on the live struct, so *pSaved keeps the outer's memory. */
	*pSaved = *pGen;
	SySetInit(&pGen->aLabel,&pVm->sAllocator,sizeof(Label));
	SySetInit(&pGen->aGoto,&pVm->sAllocator,sizeof(JumpFixup));
	SySetInit(&pGen->aNullsafeJmp,&pVm->sAllocator,sizeof(sxu32));
	SySetInit(&pGen->aMainStatic,&pVm->sAllocator,sizeof(SyString));
	SySetInit(&pGen->aLoopParent,&pVm->sAllocator,sizeof(sxu32));
	SySetInit(&pGen->aScope,&pVm->sAllocator,sizeof(GenScope));
	SySetInit(&pGen->aTrivia,&pVm->sAllocator,sizeof(ph7_trivia));
	SySetInit(&pGen->aCastDepr,&pVm->sAllocator,sizeof(GenCastDepr));
	SySetInit(&pGen->aHeldDiag,&pVm->sAllocator,sizeof(GenHeldDiag));
	SySetInit(&pGen->aPendingAttrs,&pVm->sAllocator,sizeof(ph7_trivia));
	SyBlobInit(&pGen->sWorker,&pVm->sAllocator);
	pGen->pTriviaSet = 0;   /* (the fresh sidecar indexes nothing yet) */
	SyBlobInit(&pGen->sErrBuf,&pVm->sAllocator);
	SyBlobInit(&pGen->sFirstErr,&pVm->sAllocator);
	SyBlobInit(&pGen->sNamespace,&pVm->sAllocator);
	GenStateInitUseImports(&(*pGen),&(*pVm));
	GenStateInitSeenSymbols(&(*pGen),&(*pVm));
	/* Fresh global scope for the nested unit (address of the embedded sGlobal is
	 * stable, so any outer block still parented to it stays valid across restore). */
	GenStateInitBlock(pGen,&pGen->sGlobal,GEN_BLOCK_GLOBAL,PH7_VmInstrLength(pVm),0);
	pGen->pCurrent = &pGen->sGlobal;
	pGen->pIn = pGen->pEnd = 0;
	pGen->pRawIn = pGen->pRawEnd = 0;
	pGen->pTokenSet = 0;
	pGen->nErr = 0;
	pGen->bFatalHeld = 0;
	pGen->nFatal = 0;
	pGen->nFirstErrLine = 0;
	pGen->iFirstErrTrace = PH7_FATAL_TRACE_COMPILE;
	pGen->bFirstErrCompile = 0;
	pGen->bParseThrows = 0;
	pGen->bMemberBlockEnd = 0;
	pGen->bDeclCheck = 0;
	pGen->pOblige = 0;     /* an outer class's unresolved pairs are not this unit's */
	pGen->bObligeRun = 0;
	pGen->bDeclQuiet = pVm->bDeclQuietNext;
	pVm->bDeclQuietNext = 0;
	pGen->iFatalTrace = PH7_FATAL_TRACE_COMPILE;
	pGen->nLoopId = pGen->nCurLoopId = 0;
	pGen->nCommaExprOk = 0;
	pGen->bInFramelessNsArgs = 0;
	pGen->zClauseCloser = 0;
	pGen->bInGenerator = 0;
	pGen->bStrictTypes = 0;
	pGen->bStrictTypesLocked = 0;
	pGen->bEncodingLocked = 0;
	pGen->bNsNamed = 0;
	pGen->bNsBracketed = 0;
	pGen->bInNsBlock = 0;
	/* The nested unit is a fresh top-level compile: it is not lexically inside the
	 * outer's class body nor its member default, so a __TRAIT__ in the nested file
	 * must not inherit the outer's trait. (Restore below carries the outer's values
	 * back, so only the nested unit sees these zeros.) */
	pGen->pCurClass = 0;
	pGen->pCurClassBlock = 0;
	pGen->iInMemberDefault = 0;
	pGen->nConstExpr = 0;
	pGen->nAttrTargetLine = 0;
	pGen->nAttrLineHint = 0;
	pGen->nNoConstSubst = 0;
	pGen->pDeclProp = 0;
	pGen->pDeclPropBlock = 0;
	SyStringInitFromBuf(&pGen->sPendingDoc,0,0);
	pGen->xErr = xErr;
	pGen->pErrData = pErrData;
}
/*
 * Restore the outer compile-position state saved by PH7_CompilerSaveState,
 * releasing the nested unit's position containers first. The shared
 * hLiteral/hNumLiteral/hVar tables (grown by the nested compile) are carried
 * forward, NOT rolled back to the snapshot's stale headers.
 */
PH7_PRIVATE void PH7_CompilerRestoreState(ph7_vm *pVm,ph7_gen_state *pSaved)
{
	ph7_gen_state *pGen = &pVm->sCodeGen;
	GenBlock *pBlock,*pParent;
	SyHash hVar,hLiteral,hNumLiteral;
	/* Free any nested blocks left open (e.g. an aborted nested compile), then the
	 * nested global block's own fixup sets. */
	pBlock = pGen->pCurrent;
	while( pBlock && pBlock->pParent != 0 ){
		pParent = pBlock->pParent;
		GenStateFreeBlock(pBlock);
		pBlock = pParent;
	}
	GenStateReleaseBlock(&pGen->sGlobal);
	/* Release the nested unit's position containers. */
	SySetRelease(&pGen->aLabel);
	SySetRelease(&pGen->aGoto);
	SySetRelease(&pGen->aNullsafeJmp);
	SySetRelease(&pGen->aMainStatic);
	SySetRelease(&pGen->aLoopParent);
	SySetRelease(&pGen->aScope);
	SySetRelease(&pGen->aTrivia);
	SySetRelease(&pGen->aCastDepr);
	SySetRelease(&pGen->aHeldDiag);
	SySetRelease(&pGen->aPendingAttrs);
	SyBlobRelease(&pGen->sWorker);
	SyBlobRelease(&pGen->sErrBuf);
	SyBlobRelease(&pGen->sFirstErr);
	SyBlobRelease(&pGen->sNamespace);
	GenStateReleaseUseImports(&(*pGen));
	GenStateReleaseSeenSymbols(&(*pGen));
	/* Preserve the (possibly grown) shared intern tables across the restore. */
	hVar = pGen->hVar;
	hLiteral = pGen->hLiteral;
	hNumLiteral = pGen->hNumLiteral;
	*pGen = *pSaved;
	pGen->hVar = hVar;
	pGen->hLiteral = hLiteral;
	pGen->hNumLiteral = hNumLiteral;
}
/*
 * Raise php's parse error for an unexpected token: E_PARSE with the exact text
 * php's parser prints, e.g.
 *
 *   syntax error, unexpected token ";", expecting "{"
 *   syntax error, unexpected identifier "invalid", expecting "("
 *   syntax error, unexpected end of file
 *
 * php names the token by CLASS, not just by text: an identifier, a variable and
 * a number each get their own noun, while everything else (keywords, operators,
 * punctuation) is a "token". zExpecting is the optional ", expecting ..." tail
 * — pass NULL when the site cannot say what it wanted (php often can't either).
 * pTok == NULL means the input ran out: "unexpected end of file".
 *
 * PHL's hand-written recursive-descent parser has no bison expectation sets, so
 * a site can only claim an "expecting" clause it genuinely knows; every clause
 * emitted here was verified against php 8.5.7 for the construct in question.
 */
/*
 * Rebuild the `<<<LABEL` marker of a heredoc/nowdoc token from the source the
 * token's BODY points into: the header always sits immediately above it. Answers
 * FALSE when no marker is found within reach, in which case the caller falls back
 * to the generic noun rather than guessing.
 */
static int GenStateHeredocMarker(SyString *pBody,SyString *pOut)
{
	const unsigned char *z = (const unsigned char *)pBody->zString;
	const unsigned char *zLabelEnd;
	/* Walk the header BACKWARDS from the body, which begins one byte past the
	 * terminator of the marker's own line: line terminator, trailing blanks, the
	 * closing quote, the LABEL, the opening quote, leading blanks, `<<<`. Every
	 * step stops on a byte the next step owns, so the walk cannot leave the
	 * header -- `<` is not a label byte and a label is what sits above the body. */
	z--;
	if( z[0] == '\n' ){
		z--;
		if( z[0] == '\r' ){
			z--;
		}
	}
	while( z[0] == ' ' || z[0] == '\t' ){
		z--;
	}
	if( z[0] == '"' || z[0] == '\'' ){
		z--;
	}
	zLabelEnd = &z[1];
	while( z[0] >= 0x80 || SyisAlphaNum(z[0]) || z[0] == '_' ){
		z--;
	}
	if( zLabelEnd == &z[1] ){
		return 0; /* No label: not a header this routine can read back */
	}
	if( z[0] == '"' || z[0] == '\'' ){
		z--;
	}
	while( z[0] == ' ' || z[0] == '\t' ){
		z--;
	}
	if( !(z[0] == '<' && z[-1] == '<' && z[-2] == '<') ){
		return 0;
	}
	/* php's token text runs from `<<<` to the end of the LABEL -- the opening
	 * quote of a nowdoc is inside it, the closing one is not. */
	SyStringInitFromBuf(pOut,&z[-2],(sxu32)(zLabelEnd - &z[-2]));
	return 1;
}
/*
 * The chunk the compiler is about to leave: whatever `{` it still holds open
 * stays on php's scanner stack under the next one.
 */
PH7_PRIVATE void PH7_GenCarryBraces(ph7_gen_state *pGen)
{
	SyToken *pTok,*pChunkEnd;
	if( pGen->pTokenSet == 0 ){
		return;
	}
	pTok = (SyToken *)SySetBasePtr(pGen->pTokenSet);
	pChunkEnd = &pTok[SySetUsed(pGen->pTokenSet)];
	for( ; pTok < pChunkEnd ; pTok++ ){
		if( pTok->nType & PH7_TK_OCB ){
			if( pGen->nBraceCarry < PHL_BRACE_CARRY ){
				pGen->aBraceCarry[pGen->nBraceCarry] = pTok->nLine;
			}
			pGen->nBraceCarry++;
		}else if( (pTok->nType & PH7_TK_CCB) && pGen->nBraceCarry > 0 ){
			pGen->nBraceCarry--;
		}
	}
}
/*
 * A `)`, `]` or `}` the expression compiler found nothing to match. php's
 * SCANNER refuses it before any parser sees it, against ONE stack of the
 * brackets open in the file -- the `{` of an enclosing block or function body
 * included, and one an earlier `<?php` block left open -- and names the
 * innermost: `Unclosed '{' does not match ')'`, plus the line it was opened on
 * when that is another line. Only a closer with nothing open at all is
 * `Unmatched`. Replay that stack up to the closer.
 */
/*
 * Replay that stack up to pTok. Answers 0 when every closer up to it found its
 * opener, else fills *ppBad with the first one refused and, for a crossed pair
 * (answer 2), the innermost opener and its line.
 */
static int GenFirstRefusedCloser(ph7_gen_state *pGen,SyToken *pTok,SyToken **ppBad,char *pcTop,sxu32 *pnTopLine)
{
	struct { char c; sxu32 nLine; } aNest[PHL_BRACE_CARRY];
	SyToken *pBase,*pCur;
	sxi32 nNest = 0;
	sxi32 n;
	if( pGen->pTokenSet == 0 ){
		return 0;
	}
	pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
	if( pTok < pBase || pTok >= &pBase[SySetUsed(pGen->pTokenSet)] ){
		return 0;
	}
	nNest = pGen->nBraceCarry;
	for( n = 0 ; n < nNest && n < PHL_BRACE_CARRY ; n++ ){
		aNest[n].c = '{';
		aNest[n].nLine = pGen->aBraceCarry[n];
	}
	/* The first closer the stack refuses is the one php names -- an earlier
	 * one than this when the compiler let a crossed pair through
	 * (`[(2 ]]` delimits its array at the first `]`). */
	for( pCur = pBase ; pCur <= pTok ; pCur++ ){
		char cOpen = 0,cClose = 0,cTop;
		if( pCur->nType & PH7_TK_LPAREN ){
			cOpen = '(';
		}else if( pCur->nType & PH7_TK_OSB ){
			cOpen = '[';
		}else if( pCur->nType & PH7_TK_OCB ){
			cOpen = '{';
		}else if( pCur->nType & PH7_TK_RPAREN ){
			cClose = ')';
		}else if( pCur->nType & PH7_TK_CSB ){
			cClose = ']';
		}else if( pCur->nType & PH7_TK_CCB ){
			cClose = '}';
		}
		if( cOpen ){
			if( nNest < PHL_BRACE_CARRY ){
				aNest[nNest].c = cOpen;
				aNest[nNest].nLine = pCur->nLine;
			}
			nNest++;
			continue;
		}
		if( cClose == 0 ){
			continue;
		}
		if( nNest == 0 ){
			*ppBad = pCur;
			return 1;
		}
		if( nNest > PHL_BRACE_CARRY ){
			/* Deeper than the stack keeps: trust the pair. */
			nNest--;
			continue;
		}
		cTop = aNest[nNest-1].c;
		if( (cTop == '(' && cClose == ')') || (cTop == '[' && cClose == ']') || (cTop == '{' && cClose == '}') ){
			nNest--;
			continue;
		}
		*ppBad = pCur;
		*pcTop = cTop;
		*pnTopLine = aNest[nNest-1].nLine;
		return 2;
	}
	return 0;
}
/*
 * Whether php's scanner refuses a closer at or before pTok: the parser never
 * sees the token after a reserved word when that token is such a closer.
 */
PH7_PRIVATE int PH7_GenCloserRefused(ph7_gen_state *pGen,SyToken *pTok)
{
	SyToken *pBad;
	char cTop;
	sxu32 nTopLine;
	return GenFirstRefusedCloser(pGen,pTok,&pBad,&cTop,&nTopLine) != 0;
}
/*
 * Name pNext -- the lookahead php's parser stopped on, or, when the slice ran out,
 * the token just past it -- with what the parser wanted there. A closer php's
 * scanner refuses never reaches the parser: that refusal is the answer.
 */
PH7_PRIVATE sxi32 PH7_GenNameLookahead(ph7_gen_state *pGen,SyToken *pNext,const char *zWant)
{
	SyToken *pTok = pNext;
	if( pTok == 0 && pGen->pTokenSet ){
		SyToken *pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
		if( pGen->pEnd >= pBase && pGen->pEnd < &pBase[SySetUsed(pGen->pTokenSet)] ){
			pTok = pGen->pEnd;
		}
	}
	if( pTok && (pTok->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) && PH7_GenCloserRefused(pGen,pTok) ){
		return PH7_GenUnmatchedCloser(pGen,pTok);
	}
	if( pTok && SySetUsed(&pGen->aTrivia) > 0 ){
		/* an attribute group keyed to it stands there first (`array #[A] ;`) */
		sxi32 rc;
		if( PH7_GenAttrStrayAt(pGen,pTok,zWant,&rc) ){
			return rc;
		}
	}
	return PH7_GenSyntaxError(pGen,pNext,zWant);
}
/*
 * A list whose own `(` php's parser has read -- unset(), list(), match's
 * subject -- and that holds a closer crossing a bracket opened inside it
 * (`unset($b[1(])`): php's scanner refuses that closer only once its parser
 * has read every token before it. Read each element up to it for its syntax
 * alone (split where iSplit says: PH7_PROBE_SPLIT_COMMA, _ARROW) so an
 * element the parser refuses first is the answer. [pFrom,pTo) is the list past its `(`;
 * a `)` closing the list ends the walk. SXRET_OK when nothing was refused.
 */
PH7_PRIVATE sxi32 PH7_GenProbeBeforeCrossedCloser(ph7_gen_state *pGen,SyToken *pFrom,SyToken *pTo,int iSplit,const char *zCloser)
{
	sxu32 aOpen[64];
	sxi32 nOpen = 0;
	SyToken *p,*pBad = 0;
	for( p = pFrom ; p < pTo && pBad == 0 ; p++ ){
		sxu32 nType;
		if( p->nType & PH7_TK_SEMI ){
			return SXRET_OK;   /* the statement's end comes first */
		}
		nType = p->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB|PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB);
		if( nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
			if( nOpen >= (sxi32)SX_ARRAYSIZE(aOpen) ){
				return SXRET_OK;
			}
			aOpen[nOpen++] = nType;
		}else if( nType ){
			sxu32 nWant = (nType & PH7_TK_RPAREN) ? PH7_TK_LPAREN : ((nType & PH7_TK_CSB) ? PH7_TK_OSB : PH7_TK_OCB);
			if( nOpen == 0 ){
				if( nType & PH7_TK_RPAREN ){
					return SXRET_OK;   /* the list's own `)` */
				}
				pBad = p;
			}else if( aOpen[nOpen-1] != nWant ){
				pBad = p;
			}else{
				nOpen--;
			}
		}
	}
	if( pBad == 0 ){
		return SXRET_OK;
	}
	/* ...the last element takes the refused closer too */
	return PH7_GenProbeListElements(&(*pGen),pFrom,&pBad[1],iSplit,zCloser);
}
/*
 * Read the elements of a list over [pFrom,pUpTo) for their syntax alone, each
 * ending at a comma (or a `=>`, as iSplit says) outside every bracket opened
 * in the list, and an argument's past its label when iSplit allows one.
 * Answers the first refusal, else SXRET_OK.
 */
PH7_PRIVATE sxi32 PH7_GenProbeListElements(ph7_gen_state *pGen,SyToken *pFrom,SyToken *pUpTo,int iSplit,const char *zCloser)
{
	SyToken *p,*pPiece;
	sxi32 nOpen = 0;
	sxi32 rc;
	pPiece = pFrom;
	for( p = pFrom ; p < pUpTo ; p++ ){
		int bSplit = 0;
		if( p->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
			nOpen++;
		}else if( p->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			nOpen--;
		}else if( nOpen == 0 && ( ((iSplit & PH7_PROBE_SPLIT_COMMA) && (p->nType & PH7_TK_COMMA))
		                       || ((iSplit & PH7_PROBE_SPLIT_ARROW) && (p->nType & PH7_TK_ARRAY_OP)) ) ){
			bSplit = 1;
		}
		if( bSplit && (p->nType & PH7_TK_COMMA) && p == pFrom
		 && (iSplit & (PH7_PROBE_SPLIT_ARROW|PH7_PROBE_TARGETS)) == 0 ){
			/* `isset ( , $b`: an argument list opening on a comma (a list() and a
			 * literal may hold an empty element; a call's list may not) */
			return PH7_GenSyntaxError(&(*pGen),p,0);
		}
		if( bSplit && (p->nType & PH7_TK_COMMA) && pPiece == p && p > pFrom
		 && (iSplit & (PH7_PROBE_SPLIT_ARROW|PH7_PROBE_TARGETS)) == 0 ){
			/* `isset ( $a , , $b`: an argument owed between two commas, and php
			 * names the second wanting the list's `)` (every list split on commas
			 * alone is a parenthesised one) */
			return PH7_GenSyntaxError(&(*pGen),p,"\")\"");
		}
		if( bSplit && (p->nType & PH7_TK_ARRAY_OP) && pPiece == p && p > pFrom && (p[-1].nType & PH7_TK_ARRAY_OP) ){
			/* `"b" => => $y`: a value owed between two arrows, and php names the
			 * second wanting nothing */
			return PH7_GenSyntaxError(&(*pGen),p,0);
		}
		if( bSplit || &p[1] == pUpTo ){
			SyToken *pPieceEnd = bSplit ? p : &p[1];
			if( (iSplit & PH7_PROBE_LABELS) && &pPiece[1] < pPieceEnd
			 && (pPiece->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) && (pPiece[1].nType & PH7_TK_COLON) ){
				pPiece += 2;   /* `a: 1` */
			}
			if( (iSplit & PH7_PROBE_LABELS) && &pPiece[1] == pPieceEnd && (pPiece->nType & PH7_TK_ELLIPSIS)
			 && pPiece == pFrom && pPieceEnd == pUpTo ){
				pPiece = pPieceEnd;   /* `f(...)`, the callable form: the whole list */
			}
			if( pPiece < pPieceEnd && (pPiece->nType & PH7_TK_ELLIPSIS) ){
				if( &pPiece[1] == pPieceEnd ){
					/* `[1, , ...]`: a spread of nothing, and php names what follows */
					return PH7_GenSyntaxError(&(*pGen),PH7_ExprTokenInStream(pGen,pPieceEnd),0);
				}
				pPiece++;   /* `...$b`: an element or an argument spread, its operand read */
			}
			if( (iSplit & PH7_PROBE_TARGETS) && &pPiece[1] < pPieceEnd
			 && (pPiece->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pPiece->pUserData) == PH7_TKWRD_LIST
			 && (pPiece[1].nType & PH7_TK_LPAREN) ){
				/* a nested level: its elements are targets in turn, and a token
				 * after its `)` wants the enclosing list's closer */
				SyToken *pClose = 0;
				PH7_DelimitNestedTokens(&pPiece[2],pPieceEnd,PH7_TK_LPAREN,PH7_TK_RPAREN,&pClose);
				if( pClose < pPieceEnd ){
					rc = PH7_GenProbeListElements(&(*pGen),&pPiece[2],pClose,iSplit,"\")\"");
					if( rc != SXRET_OK ){
						return rc;
					}
					if( &pClose[1] < pPieceEnd ){
						return PH7_GenSyntaxError(&(*pGen),&pClose[1],zCloser);
					}
					pPiece = pPieceEnd;
				}
			}
			if( pPiece < pPieceEnd ){
				rc = PH7_GenProbeExprSyntax(&(*pGen),pPiece,pPieceEnd,zCloser);
				if( rc != SXRET_OK ){
					return rc;
				}
			}
			pPiece = &p[1];
		}
	}
	return SXRET_OK;
}
/*
 * php's refusal of `\self`, `\parent` or `\static` where a CLASS is named (`new
 * \self`, `extends \parent`, `\static::X`): a scope word is relative to where it
 * is written, and a fully qualified one names nothing. pSep is the leading `\`,
 * the word after it alone (`\self\A` is a name). Answers TRUE when it reported,
 * *pRc then holding what the report answered.
 */
PH7_PRIVATE int PH7_TokIsFqScopeWord(const SyToken *pSep,const SyToken *pEnd)
{
	const SyString *pWord;
	if( (pSep->nType & PH7_TK_NSSEP) == 0 || &pSep[1] >= pEnd
	 || (pSep[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0
	 || (&pSep[2] < pEnd && (pSep[2].nType & PH7_TK_NSSEP)) ){
		return 0;
	}
	pWord = &pSep[1].sData;
	return (pWord->nByte == sizeof("self")-1 && SyStrnicmp(pWord->zString,"self",sizeof("self")-1) == 0)
	    || (pWord->nByte == sizeof("parent")-1 && SyStrnicmp(pWord->zString,"parent",sizeof("parent")-1) == 0)
	    || (pWord->nByte == sizeof("static")-1 && SyStrnicmp(pWord->zString,"static",sizeof("static")-1) == 0);
}
PH7_PRIVATE int PH7_GenFqScopeWordRefused(ph7_gen_state *pGen,const SyToken *pSep,const SyToken *pEnd,sxi32 *pRc)
{
	if( !PH7_TokIsFqScopeWord(pSep,pEnd) ){
		return 0;
	}
	*pRc = PH7_GenCompileError(pGen,E_ERROR,pSep->nLine,"'\\%z' is an invalid class name",&pSep[1].sData);
	return 1;
}
/*
 * The `)` of the first group holding nothing (`( )`, PH7_ExprEmptyGroupAt) in
 * the statement before pTok, or 0: php's parser stops on it before anything
 * after it.
 */
PH7_PRIVATE SyToken * PH7_GenEmptyGroupBefore(ph7_gen_state *pGen,SyToken *pTok)
{
	SyToken *pBase, *pScan, *pFirst = 0;
	if( pGen->pTokenSet == 0 || pTok == 0 ){
		return 0;
	}
	pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
	for( pScan = &pTok[-1] ; pScan > pBase && (pScan->nType & (PH7_TK_SEMI|PH7_TK_OCB|PH7_TK_CCB)) == 0 ; pScan-- ){
		if( (pScan->nType & PH7_TK_LPAREN) && &pScan[1] < pTok && PH7_ExprEmptyGroupAt(pGen,pScan) ){
			pFirst = &pScan[1];
		}
	}
	return pFirst;
}
PH7_PRIVATE sxi32 PH7_GenUnmatchedCloser(ph7_gen_state *pGen,SyToken *pTok)
{
	SyToken *pBad = 0;
	char cTop = 0,cClose;
	sxu32 nTopLine = 0;
	int iRefused = GenFirstRefusedCloser(pGen,pTok,&pBad,&cTop,&nTopLine);
	if( iRefused && pGen->pTokenSet ){
		/* a heredoc before it whose indentation php's scanner refuses comes first */
		SyToken *pScan;
		sxi32 rcHd;
		for( pScan = (SyToken *)SySetBasePtr(pGen->pTokenSet) ; pScan < pBad ; pScan++ ){
			if( PH7_GenHeredocIndentRefused(pGen,pScan,&rcHd) ){
				return rcHd;
			}
		}
	}
	if( iRefused ){
		/* ...unless the parser stopped before it, on the `)` of a group holding
		 * nothing earlier in the same statement (`( ) bool ) $c . ( match )`) */
		SyToken *pFirst = PH7_GenEmptyGroupBefore(pGen,pBad);
		if( pFirst ){
			return PH7_GenCompileError(pGen,E_PARSE,pFirst->nLine,"syntax error, unexpected token \")\"");
		}
	}
	if( iRefused ){
		cClose = (pBad->nType & PH7_TK_RPAREN) ? ')' : ((pBad->nType & PH7_TK_CSB) ? ']' : '}');
		if( iRefused == 1 ){
			return PH7_GenCompileError(&(*pGen),E_PARSE,pBad->nLine,"Unmatched '%c'",cClose);
		}
		if( nTopLine != pBad->nLine ){
			return PH7_GenCompileError(&(*pGen),E_PARSE,pBad->nLine,
				"Unclosed '%c' on line %u does not match '%c'",cTop,nTopLine,cClose);
		}
		return PH7_GenCompileError(&(*pGen),E_PARSE,pBad->nLine,
			"Unclosed '%c' does not match '%c'",cTop,cClose);
	}
	/* The scanner had nothing to say: the compiler's own sentence. */
	return PH7_GenCompileError(&(*pGen),E_PARSE,pTok->nLine,"Unmatched '%c'",
		(pTok->nType & PH7_TK_RPAREN) ? ')' : ((pTok->nType & PH7_TK_CSB) ? ']' : '}'));
}
/*
 * The ", expecting" tail php's parser prints for a token that cannot open a
 * statement where one was wanted. A block whose grammar names what it still
 * takes (an alternative-syntax if/elseif body, a switch's case list) says so;
 * the file's own statement list -- outside every block, a braced namespace's
 * included -- is waiting for its end; every other block names nothing.
 */
/*
 * A token no expression can OPEN with -- a binary or assignment operator, `=>`, a
 * member or scope operator, the ternary's `?` and `:`, a comma, a `...`, a `\` no name
 * is glued to (`\ 1;`: php 8 lexes a name whole, so a lone separator is a token of its
 * own and names nothing). A statement that
 * starts with one is php's parse error right there. (A unary operator, a cast, an
 * opening bracket and the reserved words are not here: they open expressions, or
 * have their own rules.)
 */
static int GenStateTokenOpensNoStatement(SyToken *pTok)
{
	static const char *azNever[] = {
		"=", "=>", ",", "->", "?->", "::", "?", ":", "*", "/", "%", ".", "**", "??",
		"==", "!=", "===", "!==", "<>", "<", ">", "<=", ">=", "<=>", "&&", "||", "|",
		"^", "&", "<<", ">>", "+=", "-=", "*=", "/=", ".=", "%=", "**=", "?\?=", "&=",
		"|=", "^=", "<<=", ">>=", "\\", 0
	};
	sxu32 n;
	if( pTok->nType & PH7_TK_ELLIPSIS ){
		return 1;   /* `... $a;`: a spread stands only in a call or an array literal */
	}
	if( (pTok->nType & (PH7_TK_OP|PH7_TK_EQUAL|PH7_TK_COMMA|PH7_TK_COLON|PH7_TK_ARRAY_OP|PH7_TK_AMPER|PH7_TK_OTHER)) == 0
	 || (pTok->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
		return 0;
	}
	for( n = 0 ; azNever[n] ; n++ ){
		if( SyStringLength(&pTok->sData) == SyStrlen(azNever[n])
		 && SyMemcmp(SyStringData(&pTok->sData),azNever[n],SyStringLength(&pTok->sData)) == 0 ){
			return 1;
		}
	}
	return 0;
}
/*
 * The `}` the statement just compiled ran into with no `;` (PH7_CompileBlock cut
 * it there), or 0.
 */
static SyToken * GenStateBlockCloserAhead(ph7_gen_state *pGen)
{
	if( pGen->pBlockCloser == 0 ){
		return 0;
	}
	if( pGen->pIn == pGen->pBlockCloser || (pGen->pIn >= pGen->pEnd && pGen->pEnd == pGen->pBlockCloser) ){
		return pGen->pBlockCloser;
	}
	return 0;
}
PH7_PRIVATE const char *PH7_GenStrayStatementTail(ph7_gen_state *pGen)
{
	if( pGen->pCurrent->zInnerTail ){
		return pGen->pCurrent->zInnerTail;
	}
	if( pGen->pCurrent == &pGen->sGlobal && !pGen->bInNsBlock ){
		return "end of file";
	}
	return 0;
}
/*
 * The bracket php's scanner would still have open when the input ends: the
 * innermost `(`, `[` or `{` of the chunk that met the end of the FILE that no
 * later token closes. php reports it as "Unclosed 'c'" the moment its parser asks
 * for a token past the last one, whatever statement was left unfinished.
 * Answers 0 when the chunk is not the file's last or nothing is left open.
 */
PH7_PRIVATE int PH7_GenOpenBracketAtEof(ph7_gen_state *pGen,char *pcOpen,sxu32 *pnLine);
/*
 * A variable name the parser just met (pName is the token after its `$`): record
 * it, once, on the function whose body is compiling -- php's compiled-variable
 * order is the order its compiler meets them, which is SOURCE order and not the
 * bytecode's (an assignment stores its target last). See ph7_vm_func::pCvSrc.
 */
/*
 * The name record of the body that is compiling: its function's, or the main
 * script's for top-level code (ph7_vm::aMainCvSrc).
 */
static SySet *GenCvSet(ph7_gen_state *pGen)
{
	GenBlock *pBlock;
	for( pBlock = pGen->pCurrent ; pBlock ; pBlock = pBlock->pParent ){
		if( (pBlock->iFlags & GEN_BLOCK_FUNC) && pBlock->pUserData ){
			ph7_vm_func *pFunc = (ph7_vm_func *)pBlock->pUserData;
			if( pFunc->pCvSrc == 0 ){
				/* the body's first name: its record is made now */
				pFunc->pCvSrc = (SySet *)SyMemBackendAlloc(&pGen->pVm->sAllocator,sizeof(SySet));
				if( pFunc->pCvSrc == 0 ){
					return 0;
				}
				SySetInit(pFunc->pCvSrc,&pGen->pVm->sAllocator,sizeof(VmCvSrc));
			}
			return pFunc->pCvSrc;
		}
	}
	/* Top-level code: the MAIN script's own names, compiled before it runs. An
	 * include or an eval() compiles while the program runs, and php attaches its
	 * names when it runs too -- in creation order, which is what $GLOBALS keeps.
	 * A main script held for an auto_prepend_file compiles at exec, as the main. */
	if( (pGen->pVm->nMagic != PH7_VM_EXEC || pGen->pVm->bCompilingMain)
	 && !pGen->pVm->bCompilingBuiltin ){
		return &pGen->pVm->aMainCvSrc;
	}
	return 0;
}
/*
 * How many names the compiling function has noted so far (PH7_GenCvDefer).
 */
PH7_PRIVATE sxu32 PH7_GenCvMark(ph7_gen_state *pGen)
{
	SySet *pSet = GenCvSet(pGen);
	return pSet ? SySetUsed(pSet) : 0;
}
/*
 * Move the names first noted in [nFrom,nTo) behind every name noted since, as
 * first met on nLine. php compiles a loop's condition AFTER its body (and a for's
 * step clause between the two), so a name the condition introduces is numbered
 * after the body's -- while this parser met it first.
 */
PH7_PRIVATE void PH7_GenCvDefer(ph7_gen_state *pGen,sxu32 nFrom,sxu32 nTo,sxu32 nLine)
{
	SySet *pSet = GenCvSet(pGen);
	VmCvSrc *aSrc,*aTmp;
	sxu32 n,nUsed,nMove;
	if( pSet == 0 ){
		return;
	}
	nUsed = SySetUsed(pSet);
	if( nTo > nUsed || nFrom >= nTo || nTo == nUsed ){
		return; /* nothing to move, or nothing noted after it */
	}
	nMove = nTo - nFrom;
	aSrc = (VmCvSrc *)SySetBasePtr(pSet);
	aTmp = (VmCvSrc *)SyMemBackendAlloc(&pGen->pVm->sAllocator,nMove * sizeof(VmCvSrc));
	if( aTmp == 0 ){
		return;
	}
	SyMemcpy((const void *)&aSrc[nFrom],(void *)aTmp,nMove * sizeof(VmCvSrc));
	for( n = nTo ; n < nUsed ; ++n ){
		aSrc[n - nMove] = aSrc[n];
	}
	for( n = 0 ; n < nMove ; ++n ){
		aTmp[n].nLine = nLine;
		aSrc[nUsed - nMove + n] = aTmp[n];
	}
	SyMemBackendFree(&pGen->pVm->sAllocator,aTmp);
}
PH7_PRIVATE void PH7_GenNoteCvName(ph7_gen_state *pGen,const SyToken *pName)
{
	SySet *pSet;
	VmCvSrc *aSrc;
	VmCvSrc sSrc;
	sxu32 n;
	if( pName == 0 || pName->sData.nByte < 1
	 || (pName->sData.nByte == sizeof("this")-1
	  && SyMemcmp(pName->sData.zString,"this",sizeof("this")-1) == 0) ){
		return;
	}
	pSet = GenCvSet(pGen);
	if( pSet == 0 || SySetUsed(pSet) >= 4096 ){
		return;
	}
	aSrc = (VmCvSrc *)SySetBasePtr(pSet);
	for( n = 0 ; n < SySetUsed(pSet) ; ++n ){
		if( aSrc[n].sName.nByte == pName->sData.nByte
		 && SyMemcmp(aSrc[n].sName.zString,pName->sData.zString,pName->sData.nByte) == 0 ){
			return;
		}
	}
	/* The token's bytes live as long as the source chunk, which a function can
	 * outlive (eval()): keep the interned copy the codegen makes of every name
	 * (one per spelling, so a record set released frees no name) */
	sSrc.sName.zString = PH7_GenInternVarName(&(*pGen),&pName->sData);
	if( sSrc.sName.zString == 0 ){
		return;
	}
	sSrc.sName.nByte = pName->sData.nByte;
	sSrc.nLine = pName->nLine;
	SySetPut(pSet,(const void *)&sSrc);
}
/* Is pTok a piece of a name: a word (any, php 8 takes reserved ones in a
 * qualified name), as opposed to an operator or a literal? */
static int GenStateTokIsNamePiece(const SyToken *pTok)
{
	return (pTok->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) && pTok->sData.nByte > 0
		&& (SyisAlpha(pTok->sData.zString[0]) || pTok->sData.zString[0] == '_'
		    || (unsigned char)pTok->sData.zString[0] >= 0x80);
}
/* Does pNext start where pTok's text ends, nothing between them? */
static int GenStateTokGlued(const SyToken *pTok,const SyToken *pNext)
{
	return pTok->sData.zString + pTok->sData.nByte == pNext->sData.zString;
}
/*
 * php's scanner reads a qualified name as ONE token -- `\A\B` a fully qualified
 * name, `A\B` a namespaced name, `namespace\B` a namespace-relative name -- when
 * its pieces are written together. This lexer leaves the pieces apart. When pTok
 * starts such a run, answer php's noun for it and its text (*pName, a slice of
 * the source); 0 otherwise, and for a `\` in the middle of one.
 */
static const char * GenStateQualifiedNameAt(ph7_gen_state *pGen,SyToken *pTok,SyString *pName)
{
	SyToken *pBase,*pStreamEnd,*pLast;
	const char *zNoun;
	if( pGen->pTokenSet == 0 || (pTok->nType & PH7_TK_FQNAME) ){
		return 0;
	}
	pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
	pStreamEnd = &pBase[SySetUsed(pGen->pTokenSet)];
	if( pTok < pBase || pTok >= pStreamEnd ){
		return 0;
	}
	if( pTok->nType & PH7_TK_NSSEP ){
		if( pTok > pBase && GenStateTokIsNamePiece(&pTok[-1]) && GenStateTokGlued(&pTok[-1],pTok) ){
			return 0;   /* inside `A\B`: that name starts at the `A` */
		}
		if( &pTok[1] >= pStreamEnd || !GenStateTokIsNamePiece(&pTok[1]) || !GenStateTokGlued(pTok,&pTok[1]) ){
			return 0;
		}
		zNoun = "fully qualified name";
		pLast = &pTok[1];
	}else if( GenStateTokIsNamePiece(pTok) && &pTok[2] < pStreamEnd
	 && (pTok[1].nType & PH7_TK_NSSEP) && GenStateTokGlued(pTok,&pTok[1])
	 && GenStateTokIsNamePiece(&pTok[2]) && GenStateTokGlued(&pTok[1],&pTok[2]) ){
		zNoun = (pTok->sData.nByte == sizeof("namespace")-1
			&& SyStrnicmp(pTok->sData.zString,"namespace",sizeof("namespace")-1) == 0)
			? "namespace-relative name" : "namespaced name";
		pLast = &pTok[2];
	}else{
		return 0;
	}
	while( &pLast[2] < pStreamEnd && (pLast[1].nType & PH7_TK_NSSEP) && GenStateTokGlued(pLast,&pLast[1])
	 && GenStateTokIsNamePiece(&pLast[2]) && GenStateTokGlued(&pLast[1],&pLast[2]) ){
		pLast += 2;
	}
	SyStringInitFromBuf(pName,pTok->sData.zString,
		(sxu32)(pLast->sData.zString + pLast->sData.nByte - pTok->sData.zString));
	return zNoun;
}
/*
 * php's compile-time screen for `parent::$x::get()` / `set()`: legal only in the
 * same hook of the same property, written directly in its body (a closure there
 * is outside it). pProp/pKind are the name and the hook as written; the function
 * being compiled says where the call stands. Returns 0 when it may stand there,
 * else the refusal's status.
 */
PH7_PRIVATE sxi32 PH7_GenParentHookMisplaced(ph7_gen_state *pGen,SyToken *pAt,const SyString *pProp,const SyString *pKind)
{
	GenBlock *pBlock = pGen->pCurrent;
	ph7_vm_func *pFunc = 0;
	SyString sOwnProp;
	const char *zOwnKind = 0;
	while( pBlock ){
		if( (pBlock->iFlags & GEN_BLOCK_FUNC) && pBlock->pUserData ){
			pFunc = (ph7_vm_func *)pBlock->pUserData;
			break;
		}
		pBlock = pBlock->pParent;
	}
	if( pFunc == 0 || !PH7_VmHookSplitName(&pFunc->sName,&sOwnProp,&zOwnKind) ){
		return PH7_GenCompileError(pGen,E_ERROR,pAt->nLine,
			"Must not use parent::$%z::%z() outside a property hook",pProp,pKind);
	}
	if( sOwnProp.nByte != pProp->nByte || SyMemcmp(sOwnProp.zString,pProp->zString,pProp->nByte) != 0 ){
		return PH7_GenCompileError(pGen,E_ERROR,pAt->nLine,
			"Must not use parent::$%z::%z() in a different property ($%z)",pProp,pKind,&sOwnProp);
	}
	if( SyStrnicmp(zOwnKind,pKind->zString,3) != 0 ){
		return PH7_GenCompileError(pGen,E_ERROR,pAt->nLine,
			"Must not use parent::$%z::%z() in a different property hook (%s)",pProp,pKind,zOwnKind);
	}
	return 0;
}
PH7_PRIVATE int PH7_GenOpenBracketAtEof(ph7_gen_state *pGen,char *pcOpen,sxu32 *pnLine)
{
	SyToken *pBase,*pTok,*pStreamEnd;
	char aC[64];
	sxu32 aL[64];
	int nNest = 0,nDeep = 0;
	if( !pGen->bChunkLast || pGen->pTokenSet == 0 ){
		return 0;
	}
	/* One stack for the whole file, as php's scanner keeps it: a `{` an earlier
	 * `<?php` block left open is still open here (PH7_GenCarryBraces) */
	for( ; nNest < (int)pGen->nBraceCarry ; nNest++ ){
		if( nNest >= PHL_BRACE_CARRY || nNest >= (int)SX_ARRAYSIZE(aC) ){
			nDeep = (int)pGen->nBraceCarry - nNest;
			break;
		}
		aC[nNest] = '{';
		aL[nNest] = pGen->aBraceCarry[nNest];
	}
	pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
	pStreamEnd = &pBase[SySetUsed(pGen->pTokenSet)];
	for( pTok = pBase ; pTok < pStreamEnd ; pTok++ ){
		char c = 0;
		if( pTok->nType & PH7_TK_LPAREN ){
			c = '(';
		}else if( pTok->nType & PH7_TK_OSB ){
			c = '[';
		}else if( pTok->nType & PH7_TK_OCB ){
			c = '{';
		}
		if( c ){
			if( nNest < (int)SX_ARRAYSIZE(aC) ){
				aC[nNest] = c;
				aL[nNest] = pTok->nLine;
				nNest++;
			}else{
				nDeep++;
			}
		}else if( pTok->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			if( nDeep > 0 ){
				nDeep--;
			}else if( nNest > 0 ){
				nNest--;
			}
		}
	}
	if( nNest == 0 || nDeep > 0 ){
		return 0;
	}
	*pcOpen = aC[nNest-1];
	*pnLine = aL[nNest-1];
	return 1;
}
/*
 * php's parse error at a run of inline HTML (`?> x` where its grammar takes no
 * statement): the token's text up to its first newline, cut to 30 bytes and
 * "..." past 33, on the line the token ENDS on.
 */
PH7_PRIVATE sxi32 PH7_GenInlineHtmlError(ph7_gen_state *pGen,const SyToken *pRaw,const char *zExpect)
{
	const char *zText = pRaw->sData.zString;
	sxu32 nLen = pRaw->sData.nByte, nLine = pRaw->nLine, nShow, i;
	SyString sShow;
	for( i = 0 ; i < nLen ; i++ ){
		if( zText[i] == '\n' ){
			nLine++;
		}
	}
	for( nShow = 0 ; nShow < nLen && zText[nShow] != '\n' ; nShow++ ){}
	SyStringInitFromBuf(&sShow,zText,nShow > 33 ? 30 : nShow);
	return PH7_GenCompileError(pGen,E_PARSE,nLine,"syntax error, unexpected T_INLINE_HTML \"%z%s\"%s%s",
		&sShow,nShow > 33 ? "..." : "",zExpect ? ", expecting " : "",zExpect ? zExpect : "");
}
PH7_PRIVATE sxi32 PH7_GenSyntaxError(
	ph7_gen_state *pGen,   /* Code generator state */
	SyToken *pTok,         /* Offending token, or NULL for end of file */
	const char *zExpecting /* ", expecting <this>" tail, or NULL */
	)
{
	/* php's noun for the offending token. An ALPHA-stream operator (`and`, `or`,
	 * `xor`, `new`, `clone`, `instanceof`) is lexed ID|OP here but php calls it a
	 * TOKEN, like every other reserved word — only a real identifier gets the
	 * "identifier" noun. */
	const char *zNoun = "token";
	sxu32 nLine;
	if( pTok && pGen->pTokenSet
	 && pTok == &((SyToken *)SySetBasePtr(pGen->pTokenSet))[SySetUsed(pGen->pTokenSet)] ){
		/* A slice that ran to the end of the input names its end: that is the
		 * end of the file, not a token (only THIS stream's end: an interpolated
		 * string's tokens live in a stream of their own) */
		pTok = 0;
	}
	if( pTok && PH7_TokenIsInlineText(pTok) ){
		/* text a merged stream carries is php's T_INLINE_HTML */
		return PH7_GenInlineHtmlError(pGen,pTok,zExpecting);
	}
	if( pTok == 0 && pGen->pTokenSet ){
		/* The caller ran out of tokens inside its own slice — but a statement's slice stops
		 * BEFORE its terminator, so the token php actually names (typically the ';') is the
		 * one sitting just past the slice, still inside the chunk's token stream. Reach for
		 * it before concluding "end of file". */
		SyToken *pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
		SyToken *pStreamEnd = &pBase[SySetUsed(pGen->pTokenSet)];
		if( pGen->pEnd >= pBase && pGen->pEnd < pStreamEnd ){
			pTok = pGen->pEnd;
		}
	}
	if( pGen->pTokenSet && SySetUsed(pGen->pTokenSet) > 0 ){
		/* php's scanner runs one token ahead of its parser, and refuses a closer
		 * that does not match the innermost open bracket the moment it reads it:
		 * a refused closer at or before the token the parser stopped on -- any,
		 * when the input ran out -- is the file's error, not this one. */
		SyToken *pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
		SyToken *pUpTo = pTok ? pTok : &pBase[SySetUsed(pGen->pTokenSet) - 1];
		SyToken *pBad = 0;
		char cTop = 0;
		sxu32 nTopLine = 0;
		if( GenFirstRefusedCloser(pGen,pUpTo,&pBad,&cTop,&nTopLine) ){
			return PH7_GenUnmatchedCloser(pGen,pBad);
		}
	}
	nLine = pTok ? pTok->nLine : (pGen->pIn > (SyToken *)SySetBasePtr(pGen->pTokenSet) ? pGen->pIn[-1].nLine : 1);
	if( pTok == 0 && !pGen->bChunkAtEof && pGen->nChunkCloseLine > 0 ){
		/* The slice ran to a `?>`: php names the `;` it stands for on its line */
		nLine = pGen->nChunkCloseLine;
	}
	if( pTok == 0 && pGen->bChunkAtEof && pGen->nChunkEofLine > nLine ){
		/* End of INPUT is reported where it sits, not where the last token ended. */
		nLine = pGen->nChunkEofLine;
	}
	if( pTok == 0 ){
		char cOpen;
		sxu32 nOpenLine;
		if( PH7_GenOpenBracketAtEof(pGen,&cOpen,&nOpenLine) ){
			/* php's scanner answers the end of the file itself while a bracket is
			 * still open: the parser never gets to ask for the token after the last. */
			nLine = pGen->nChunkEofLine > nOpenLine ? pGen->nChunkEofLine : nOpenLine;
			if( nLine != nOpenLine ){
				return PH7_GenCompileError(pGen,E_PARSE,nLine,"Unclosed '%c' on line %u",cOpen,nOpenLine);
			}
			return PH7_GenCompileError(pGen,E_PARSE,nLine,"Unclosed '%c'",cOpen);
		}
		if( pGen->pUntermStr ){
			/* the input ended inside a quoted string the parse had reached */
			SyToken *pStr = pGen->pUntermStr;
			pGen->pUntermStr = 0;
			return GenStateUntermStrEof(pGen,pStr);
		}
		if( !pGen->bChunkAtEof && !pGen->bInputDone ){
			/* the chunk a `?>` ended: php's scanner hands the tag over as a `;` */
			return PH7_GenCompileError(pGen,E_PARSE,nLine,
				zExpecting ? "syntax error, unexpected token \";\", expecting %s"
				           : "syntax error, unexpected token \";\"",
				zExpecting);
		}
		return PH7_GenCompileError(pGen,E_PARSE,nLine,
			zExpecting ? "syntax error, unexpected end of file, expecting %s"
			           : "syntax error, unexpected end of file",
			zExpecting);
	}
	if( GenStateIsBadCharacter(pTok) ){
		/* php's T_BAD_CHARACTER is named by its code rather than quoted (PHL
		 * quoted the raw control byte). */
		return PH7_GenCompileError(pGen,E_PARSE,nLine,
			zExpecting ? "syntax error, unexpected character 0x%02X, expecting %s"
			           : "syntax error, unexpected character 0x%02X",
			(unsigned int)(unsigned char)pTok->sData.zString[0],zExpecting);
	}
	{
		SyString sQual;
		const char *zQual = GenStateQualifiedNameAt(pGen,pTok,&sQual);
		if( zQual ){
			/* `\A\B`, `A\B`, `namespace\B`: one token to php's scanner, named
			 * whole; here they are a run of pieces glued together */
			return PH7_GenCompileError(pGen,E_PARSE,nLine,
				zExpecting ? "syntax error, unexpected %s \"%z\", expecting %s"
				           : "syntax error, unexpected %s \"%z\"",zQual,&sQual,zExpecting);
		}
	}
	if( (pTok->nType & PH7_TK_OP) && pTok->pUserData
	 && ((const ph7_expr_op *)pTok->pUserData)->iOp == EXPR_OP_REF ){
		/* `=&` is two tokens to php's scanner, `=` and `&`, which this lexer glues
		 * together (`= &` too). After an operand's end the `=` was php's to take
		 * and the `&` is what it refuses (`function f($b =& null)`, `list($a)
		 * =& $b`): named alone -- unless what the site wants after that operand
		 * is a dereference (`"{$a =& $b}"`, `unset($a =& $b)`), the `=` being
		 * refused then. Anywhere else the `=` itself is refused (`echo =& $a`),
		 * wanting what the caller says. */
		const SyToken *pBefore = pGen->pTokenSet && pTok > (SyToken *)SySetBasePtr(pGen->pTokenSet) ? &pTok[-1] : 0;
		if( pBefore && !(zExpecting && SyStrncmp(zExpecting,"\"->\"",sizeof("\"->\"")-1) == 0)
		 && ( (pBefore->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB|PH7_TK_NUM|PH7_TK_SSTR|PH7_TK_DSTR))
		  || ( (pBefore->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) && (pBefore->nType & PH7_TK_OP) == 0
		    && ( PH7_ReservedWordKind(pBefore) == PH7_RSV_NONE
		      || ( pBefore > (SyToken *)SySetBasePtr(pGen->pTokenSet) && (pBefore[-1].nType & PH7_TK_DOLLAR) ) ) ) ) ){
			return PH7_GenCompileError(pGen,E_PARSE,nLine,"syntax error, unexpected token \"&\"");
		}
		return PH7_GenCompileError(pGen,E_PARSE,nLine,
			zExpecting ? "syntax error, unexpected token \"=\", expecting %s"
			           : "syntax error, unexpected token \"=\"",zExpecting);
	}
	if( (pTok->nType & PH7_TK_OP) && pTok->pUserData
	 && ((const ph7_expr_op *)pTok->pUserData)->iOp == EXPR_OP_TYPECAST ){
		/* php names a cast by its token, which is the canonical spelling
		 * whatever was written: `( INT )` and `(integer)` are both "(int)". */
		const SyString *pCast = &((const ph7_expr_op *)pTok->pUserData)->sOp;
		return PH7_GenCompileError(pGen,E_PARSE,pTok->nLine,
			zExpecting ? "syntax error, unexpected token \"%z\", expecting %s"
			           : "syntax error, unexpected token \"%z\"",pCast,zExpecting);
	}
	if( pGen->pTokenSet && PH7_TokIsEnumKeyword(pTok,
	      &((SyToken *)SySetBasePtr(pGen->pTokenSet))[SySetUsed(pGen->pTokenSet)]) ){
		/* `enum` before a name is php's T_ENUM token, named in lower case */
		return PH7_GenCompileError(pGen,E_PARSE,nLine,"syntax error, unexpected token \"enum\"%s%s",
			zExpecting ? ", expecting " : "",zExpecting ? zExpecting : "");
	}
	if( PH7_ReservedWordKind(pTok) != PH7_RSV_NONE ){
		/* A reserved word is a TOKEN to php, named by its grammar name -- lower
		 * case however it was spelled (`ABSTRACT` is `"abstract"`), `callable`
		 * included, which this lexer reads as an identifier. */
		char zLow[sizeof("__halt_compiler")];
		SyString sLow;
		sxu32 n;
		for( n = 0 ; n < pTok->sData.nByte && n < sizeof(zLow) ; ++n ){
			zLow[n] = (char)SyToLower(pTok->sData.zString[n]);
		}
		SyStringInitFromBuf(&sLow,zLow,n);
		if( PH7_ReservedWordKind(pTok) == PH7_RSV_MAGIC ){
			/* a magic constant's grammar name is upper case (`__LINE__`) */
			for( n = 0 ; n < sLow.nByte ; ++n ){
				zLow[n] = (char)SyToUpper(zLow[n]);
			}
		}
		if( n == sizeof("die")-1 && SyMemcmp(zLow,"die",n) == 0 ){
			SyStringInitFromBuf(&sLow,"exit",sizeof("exit")-1);   /* one token, T_EXIT */
		}
		if( n == sizeof("yield")-1 && SyMemcmp(zLow,"yield",n) == 0 && pGen->pTokenSet
		 && &pTok[1] < &((SyToken *)SySetBasePtr(pGen->pTokenSet))[SySetUsed(pGen->pTokenSet)]
		 && pTok[1].sData.nByte == sizeof("from")-1
		 && SyStrnicmp(pTok[1].sData.zString,"from",sizeof("from")-1) == 0 ){
			/* `yield from` is ONE token to php's scanner, T_YIELD_FROM */
			SyStringInitFromBuf(&sLow,"yield from",sizeof("yield from")-1);
		}
		if( zExpecting ){
			return PH7_GenCompileError(pGen,E_PARSE,nLine,
				"syntax error, unexpected token \"%z\", expecting %s",&sLow,zExpecting);
		}
		return PH7_GenCompileError(pGen,E_PARSE,nLine,"syntax error, unexpected token \"%z\"",&sLow);
	}
	if( pTok->nType & PH7_TK_FQNAME ){
		zNoun = "fully qualified name";
	}else if( (pTok->nType & PH7_TK_KEYWORD) && (pTok->nType & PH7_TK_MEMBER_NAME) == 0 ){
		/* A word this lexer keeps as a keyword and php does not reserve -- `int`,
		 * `string`, `self`, `parent` -- is a plain name to php's parser. */
		zNoun = "identifier";
	}else if( (pTok->nType & PH7_TK_ID) && (pTok->nType & PH7_TK_OP) == 0 ){
		zNoun = "identifier";
	}else if( pTok->nType & PH7_TK_DOLLAR ){
		/* A '$' no name follows (`$$n`, `${...}`) is php's `token "$"` */
		zNoun = "token";
		/* The '$' is its own token and carries only "$" as text; the NAME is the
		 * token after it. php names the whole variable, so `$x` was being reported
		 * as the nameless `variable "$"`. Stitch the two back together. */
		if( pGen->pTokenSet ){
			SyToken *pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
			SyToken *pStreamEnd = &pBase[SySetUsed(pGen->pTokenSet)];
			SyToken *pName = &pTok[1];
			if( pTok >= pBase && pName < pStreamEnd
				&& (pName->nType & (PH7_TK_ID|PH7_TK_KEYWORD))
				&& pName->sData.nByte > 0 && PH7_TokenFollowsDollar(pName) ){
				zNoun = "variable";
				SyBlobReset(&pGen->sWorker);
				SyBlobAppend(&pGen->sWorker,"$",sizeof(char));
				SyBlobAppend(&pGen->sWorker,pName->sData.zString,pName->sData.nByte);
				{
					SyString sVar;
					SyStringInitFromBuf(&sVar,SyBlobData(&pGen->sWorker),
						SyBlobLength(&pGen->sWorker));
					if( zExpecting ){
						return PH7_GenCompileError(pGen,E_PARSE,nLine,
							"syntax error, unexpected %s \"%z\", expecting %s",
							zNoun,&sVar,zExpecting);
					}
					return PH7_GenCompileError(pGen,E_PARSE,nLine,
						"syntax error, unexpected %s \"%z\"",zNoun,&sVar);
				}
			}
		}
	}else if( pTok->nType & PH7_TK_INTEGER ){
		zNoun = "integer";
	}else if( pTok->nType & PH7_TK_REAL ){
		/* php's noun, which is not the type name: `float` is what the CAST is
		 * called, `floating-point number` what a stray literal is called. */
		zNoun = "floating-point number";
	}else if( pTok->nType & (PH7_TK_SSTR|PH7_TK_DSTR) ){
		/* php names a string literal by the QUOTE it was written with, and prints
		 * the SOURCE bytes between the quotes -- escapes unresolved, which is what
		 * the token already holds here. A double-quoted string that INTERPOLATES is
		 * not one token in php at all: its scanner emits the opening quote on its
		 * own, so the parser has nothing to quote and the noun stands alone. */
		if( (pTok->nType & PH7_TK_DSTR)
		 && ( GenStateDqInterpolates(&pTok->sData) || (pTok->nType & PH7_TK_UNTERM) ) ){
			/* (nor is one the input ends inside: its closing quote never came,
			 * `ph"p else: endif;`) */
			if( zExpecting ){
				return PH7_GenCompileError(pGen,E_PARSE,nLine,
					"syntax error, unexpected double-quote mark, expecting %s",zExpecting);
			}
			return PH7_GenCompileError(pGen,E_PARSE,nLine,
				"syntax error, unexpected double-quote mark");
		}
		zNoun = (pTok->nType & PH7_TK_SSTR)
			? ((pTok->nType & PH7_TK_UNTERM) ? "string content" : "single-quoted string")
			: "double-quoted string";
	}else if( pTok->nType & PH7_TK_BSTR ){
		/* A shell-exec string is no one token to php's scanner either: the
		 * opening backtick comes on its own, and is what the parser names. */
		if( zExpecting ){
			return PH7_GenCompileError(pGen,E_PARSE,nLine,
				"syntax error, unexpected token \"`\", expecting %s",zExpecting);
		}
		return PH7_GenCompileError(pGen,E_PARSE,nLine,"syntax error, unexpected token \"`\"");
	}else if( pTok->nType & (PH7_TK_HEREDOC|PH7_TK_NOWDOC) ){
		/* php names the OPENING marker -- `<<<EOT`, or `<<<'EOT` for a nowdoc, the
		 * closing quote dropped because the token text ends at the label -- and
		 * reports it on the line AFTER the marker's, its scanner having consumed
		 * that line's terminator before the token is handed over. The token here
		 * carries the BODY, so the marker is read back off the source it points
		 * into. */
		SyString sMark;
		if( GenStateHeredocMarker(&pTok->sData,&sMark) ){
			if( zExpecting ){
				return PH7_GenCompileError(pGen,E_PARSE,nLine + 1,
					"syntax error, unexpected heredoc start \"%z\", expecting %s",&sMark,zExpecting);
			}
			return PH7_GenCompileError(pGen,E_PARSE,nLine + 1,
				"syntax error, unexpected heredoc start \"%z\"",&sMark);
		}
	}
	if( zExpecting ){
		return PH7_GenCompileError(pGen,E_PARSE,nLine,
			"syntax error, unexpected %s \"%z\", expecting %s",zNoun,&pTok->sData,zExpecting);
	}
	return PH7_GenCompileError(pGen,E_PARSE,nLine,
		"syntax error, unexpected %s \"%z\"",zNoun,&pTok->sData);
}
/*
 * Generate a compile-time error message.
 * If the error count limit is reached (usually 15 error message)
 * this function return SXERR_ABORT.In that case upper-layers must
 * abort compilation immediately.
 */
/*
 * php's `Stack trace:` block under a compile-time FATAL: the activations that are
 * live at the refusal -- the enclosing functions, and the include/require/eval that
 * loaded the unit being compiled -- then the `#N {main}` marker. A parse error gets
 * none: that one is the parser's own refusal and php reports it as an E_PARSE.
 *
 * A refusal raised while the VM is still INITIALIZING is the main script's own
 * compile: there is no runtime state to walk (and no object pool to build the array
 * in), and php's answer there is the bare bottom marker.
 */
PH7_PRIVATE void PH7_GenAppendFatalTrace(ph7_vm *pVm,SyBlob *pOut,int iTraceKind)
{
	ph7_value *pTrace;
	if( pVm == 0 || iTraceKind == PH7_FATAL_TRACE_NONE ){
		return;
	}
	/* php 8.5's fatal_error_backtraces, on by default: off, a fatal error is
	 * the sentence and its location alone. An uncaught exception's trace is
	 * the exception's own and does not ask. */
	if( !PH7_VmIniGetBool(pVm,"fatal_error_backtraces",1) ){
		return;
	}
	SyBlobAppend(pOut,"\nStack trace:\n",sizeof("\nStack trace:\n")-1);
	if( pVm->nMagic == PH7_VM_INIT ){
		SyBlobAppend(pOut,"#0 {main}",sizeof("#0 {main}")-1);
		return;
	}
	pTrace = ph7_new_array(&(*pVm));
	if( pTrace == 0 ){
		SyBlobAppend(pOut,"#0 {main}",sizeof("#0 {main}")-1);
		return;
	}
	/* php's fatal trace carries an argument list only while zend.exception_ignore_args
	 * is Off. Nor, unless this is one of the refusals php makes at RUN time, does it
	 * carry the include/require/eval that loaded the unit being compiled: php raises
	 * a compile error before it pushes that activation. */
	VmBuildBacktrace(&(*pVm),
		(PH7_VmIniGetBool(&(*pVm),"zend.exception_ignore_args",1) ? 0x2 : 0)
		| (iTraceKind == PH7_FATAL_TRACE_RUNTIME || iTraceKind == PH7_FATAL_TRACE_NATIVE ? 0 : 0x4)
		| (iTraceKind == PH7_FATAL_TRACE_NATIVE ? 0x8 : 0),0,pTrace);
	PH7_VmTraceToString(&(*pVm),pTrace,TRUE,pOut);
	/* ...and the same array is what error_get_last() reports as `trace` */
	if( pVm->bFatalTraceWanted ){
		pVm->bFatalTraceWanted = 0;
		if( pVm->pFatalTrace ){
			ph7_release_value(&(*pVm),pVm->pFatalTrace);
		}
		pVm->pFatalTrace = pTrace;
	}else{
		if( pVm->pFatalTracePending ){
			ph7_release_value(&(*pVm),pVm->pFatalTracePending);
		}
		pVm->pFatalTracePending = pTrace;
	}
}
/*
 * Is zFormat a refusal at the end of the input -- one the parser met asking
 * for a token past the last: `unexpected end of file`, or the scanner's
 * `Unclosed '('` (not its `does not match`, which stands at a closer)?
 */
static int GenFormatIsAtEof(const char *zFormat)
{
	const char *z;
	if( SyStrncmp(zFormat,"syntax error, unexpected end of file",sizeof("syntax error, unexpected end of file")-1) == 0 ){
		return 1;
	}
	if( SyStrncmp(zFormat,"Unclosed '",sizeof("Unclosed '")-1) != 0 ){
		return 0;
	}
	for( z = zFormat ; *z ; z++ ){
		if( SyStrncmp(z,"does not match",sizeof("does not match")-1) == 0 ){
			return 0;
		}
	}
	return 1;
}
PH7_PRIVATE sxi32 PH7_GenCompileError(ph7_gen_state *pGen,sxi32 nErrType,sxu32 nLine,const char *zFormat,...)
{
	SyBlob *pWorker = &pGen->sErrBuf;
	SyBlob sLocal;
	int bLocal = 0;
	const char *zErr = "Error";
	SyString *pFile;
	va_list ap;
	sxu32 nBare = 0;
	sxi32 rc;
	if( pGen->nAttrTargetLine && nErrType == E_ERROR ){
		nLine = pGen->nAttrTargetLine;   /* (an attribute argument's compile error) */
	}
	if( pGen->nParseOnly > 0 && nErrType != E_PARSE && nErrType != PH7_E_COMPILE_THROW ){
		/* Code php never compiles: nothing but its grammar may be refused. */
		if( nErrType == E_ERROR ){
			pGen->nParseOnlyFatal++;
		}
		return SXRET_OK;
	}
	if( nErrType == E_PARSE && pGen->nUntermComment > 0 && GenFormatIsAtEof(zFormat) ){
		/* The input ran out inside a block comment: where the parse wanted a
		 * token past the last, php's scanner said that instead. */
		sxu32 nComment = pGen->nUntermComment;
		pGen->nUntermComment = 0;
		return PH7_GenCompileError(pGen,E_PARSE,nComment,"Unterminated comment starting line %u",nComment);
	}
	if( SySetUsed(&pGen->aCastDepr) > 0 && !pGen->bCastFlush ){
		/* The casts the scanner announced before getting here (PH7_GenFlushCastDepr). */
		PH7_GenFlushCastDepr(pGen,nErrType == E_PARSE || nErrType == PH7_E_COMPILE_THROW,nLine);
	}
	if( pGen->nErr > 0 && nErrType != E_ERROR && nErrType != E_PARSE
	 && nErrType != PH7_E_COMPILE_THROW ){
		/* php stopped at the first refusal; a warning this generator's recovery
		 * finds past it (`$x = ; echo "\400";`) is one php never reaches. */
		return SXRET_OK;
	}
	if( (pGen->pDeclDefer || pGen->pAnonDefer) && nErrType == E_ERROR ){
		/* A link refusal of a class php links where its declaration runs: the
		 * first one is what that statement raises (PH7_VmDeclareHiddenClass) --
		 * for an anonymous class, the `new` that declares it (PH7_VmDeclFatal). */
		ph7_class *pDefer = pGen->pDeclDefer ? pGen->pDeclDefer : pGen->pAnonDefer;
		if( pDefer->zDeclFatal == 0 ){
			SyBlob sMsg;
			SyBlobInit(&sMsg,&pGen->pVm->sAllocator);
			va_start(ap,zFormat);
			SyBlobFormatAp(&sMsg,zFormat,ap);
			va_end(ap);
			pDefer->zDeclFatal = SyMemBackendStrDup(&pGen->pVm->sAllocator,
				(const char *)SyBlobData(&sMsg),SyBlobLength(&sMsg));
			pDefer->nDeclFatalLine = nLine;
			pDefer->bDeclFatalUnknown = pGen->bErrLocUnknown;
			SyBlobRelease(&sMsg);
		}
		return SXRET_OK;
	}
	if( (nErrType == 8192 /* E_DEPRECATED */ || (nErrType == 128 /* E_COMPILE_WARNING */ && pGen->bLinkWarn))
	 && (pGen->pDeclDefer || pGen->pAnonDefer) ){
		/* A link-time deprecation of a class php links where its declaration RUNS:
		 * said there, through the runtime error path -- so a handler installed by
		 * then sees it, and `@` around the statement holds it back
		 * (PH7_VmFlushDeclDiag). Said in the order the link raised them. The one
		 * link-time WARNING php has goes the same way, at its own severity. */
		ph7_class *pDefer = pGen->pDeclDefer ? pGen->pDeclDefer : pGen->pAnonDefer;
		ph7_decl_diag *pDiag,**ppTail;
		SyBlob sMsg;
		SyBlobInit(&sMsg,&pGen->pVm->sAllocator);
		va_start(ap,zFormat);
		SyBlobFormatAp(&sMsg,zFormat,ap);
		va_end(ap);
		pDiag = (ph7_decl_diag *)SyMemBackendAlloc(&pGen->pVm->sAllocator,
			(sxu32)(sizeof(ph7_decl_diag) + SyBlobLength(&sMsg)));
		if( pDiag ){
			pDiag->pNext = 0;
			pDiag->nLine = nLine;
			pDiag->pTrait = 0;
			pDiag->iSev = nErrType == 128 ? 128 : 0;
			SyMemcpy(SyBlobData(&sMsg),pDiag->zMsg,SyBlobLength(&sMsg));
			pDiag->zMsg[SyBlobLength(&sMsg)] = 0;
			for( ppTail = &pDefer->pDeclDiag ; *ppTail ; ppTail = &(*ppTail)->pNext ){
			}
			*ppTail = pDiag;
		}
		SyBlobRelease(&sMsg);
		return SXRET_OK;
	}
	if( pGen->bDeclQuiet && nErrType != E_ERROR && nErrType != E_PARSE
	 && nErrType != PH7_E_COMPILE_THROW ){
		/* A deferred declaration's re-compile: the file's own compile already said
		 * this, where php says it. */
		return SXRET_OK;
	}
	if( pGen->xErr == 0 && nErrType != E_ERROR && nErrType != E_PARSE
	 && nErrType != PH7_E_COMPILE_THROW ){
		/* Nobody is logging -- an eval()'d chunk -- and this is NOT a refusal. The
		 * generator's buffer is that chunk's one-message store, holding the text a
		 * ParseError will carry, so a deprecation or a warning must neither displace
		 * it nor append to it. php still prints these from inside an eval, so build
		 * the sentence somewhere of our own and emit it. */
		SyBlobInit(&sLocal,&pGen->pVm->sAllocator);
		pWorker = &sLocal;
		bLocal = 1;
	}
	/* Reset the working buffer. NOT when nobody is logging: there the buffer is a
	 * one-message store eval() reads its ParseError text out of, and php stops at
	 * the FIRST error where this generator carries on to a budget of fifteen -- so
	 * resetting handed eval the LAST message. `eval('echo 1 foo;')` reported
	 * `unexpected token ";"`, the synchronizer's own complaint, where php names the
	 * `identifier "foo"` it choked on. */
	if( pGen->xErr ){
		SyBlobReset(pWorker);
	}
	/* Peek the processed file path if available */
	pFile = (SyString *)SySetPeek(&pGen->pVm->aFiles);
	if( pGen->bFatalHeld && pGen->bFatalArmed && !pGen->bFatalReplay
	 && (nErrType == E_PARSE || nErrType == PH7_E_COMPILE_THROW
	  || (nErrType == E_ERROR && pGen->iHeldTrace == PH7_FATAL_TRACE_RUNTIME)) ){
		/* php had not got as far as compiling: the syntax error is the file's one
		 * refusal, and the fatal held back for the end of the parse is never raised.
		 * One php raises at RUN time (a class name already taken) also loses to a
		 * compile fatal anywhere in the file. */
		pGen->bFatalHeld = 0;
		pGen->nErr = 0;
		pGen->nFatal = 0;
		if( pGen->xErr == 0 ){
			SyBlobReset(pWorker);
		}
	}
	if( nErrType == E_PARSE && !pGen->bFatalReplay ){
		pGen->nParseErr++;   /* (the held compile-phase diagnostics are dropped) */
	}
	if( (nErrType == E_ERROR || nErrType == E_PARSE || nErrType == PH7_E_COMPILE_THROW)
	 && !pGen->bFatalReplay ){
		/* Increment the error counter. A PARSE error is every bit as fatal as an
		 * E_ERROR one: php compiles nothing, runs nothing and exits 255. Counting
		 * only E_ERROR let a parse error print its diagnostic and then fall through
		 * into execution with a 0 exit status. */
		pGen->nErr++;
		if( nErrType == E_ERROR && pGen->nErr == (sxu32)pGen->nFatal + 1 ){
			/* php's E_COMPILE_ERROR: an uncatchable fatal, where a parse error is a
			 * catchable ParseError. The include path reads this to tell them apart.
			 * Only while every refusal so far was one: after a parse error, php
			 * never compiled, and a fatal this generator's recovery meets later
			 * (`$x = ; goto nowhere;`) must not turn that ParseError into one. */
			pGen->nFatal++;
		}
		if( pGen->nErr == 1 ){
			/* Keep the FIRST refusal's bare text and line: it is the one php reports,
			 * and it is the message an include's ParseError carries. */
			va_list apF;
			SyBlobReset(&pGen->sFirstErr);
			va_start(apF,zFormat);
			SyBlobFormatAp(&pGen->sFirstErr,zFormat,apF);
			va_end(apF);
			pGen->nFirstErrLine = nLine;
			pGen->bFirstErrCompile = (nErrType == PH7_E_COMPILE_THROW);
			pGen->iFirstErrTrace = pGen->iFatalTrace;
			if( nErrType == E_ERROR && pGen->nCompiling > 0 && !pGen->bObligeRun ){
				/* php compiles only once the whole file has parsed, so a syntax error
				 * further down is what it reports instead. Hold this one to the end of
				 * the unit (PH7_GenFlushHeldFatal). */
				pGen->bFatalHeld = 1;
				pGen->bFatalArmed = 0;
				pGen->iHeldTrace = pGen->iFatalTrace;
				pGen->bHeldLocUnknown = pGen->bErrLocUnknown;
				pGen->iFatalTrace = PH7_FATAL_TRACE_COMPILE;
				if( pGen->xErr == 0 ){
					va_start(ap,zFormat);
					SyBlobFormatAp(pWorker,zFormat,ap);
					va_end(ap);
				}
				return SXRET_OK;
			}
		}else{
			/* php stops at the first one. This generator recovers and carries on so
			 * that the rest of the unit is still walked (a later pass needs the
			 * symbols), but everything it says after the first refusal is its own
			 * recovery talking -- and printing it put diagnostics on the user's
			 * screen that php, having stopped, never reaches.
			 *
			 * The recovery is still bounded, and now SILENTLY: the old limit
			 * announced itself with a `Error count limit reached` line of PH7's own
			 * invention, which no php prints and which would land on top of the one
			 * diagnostic php does. The unit has already failed and its first message
			 * is already recorded, so there is nothing left to say. */
			return (pGen->nErr > 15) ? SXERR_ABORT : SXRET_OK;
		}
	}
	if( (nErrType == E_PARSE || nErrType == PH7_E_COMPILE_THROW) && pGen->bParseThrows ){
		/* An include/require unit: php's parser throws a ParseError rather than
		 * printing, and the text only reaches the screen if nobody catches it.
		 * The caller (VmEvalChunk) raises it from sFirstErr. */
		return SXRET_OK;
	}
	if( pGen->xErr == 0 && !bLocal ){
		/* No consumer — but keep the BARE message in the error buffer so a caller
		 * that needs the text can read it back. eval() compiles with logging off
		 * (a parse error there is php's catchable ParseError, not a printed
		 * diagnostic) and needs exactly this string for the exception message. The
		 * first message stands: everything after it is this generator's recovery
		 * talking, and php never got that far. */
		if( SyBlobLength(pWorker) < 1 ){
			va_start(ap,zFormat);
			SyBlobFormatAp(pWorker,zFormat,ap);
			va_end(ap);
		}
		return SXRET_OK;
	}
	switch(nErrType){
	case E_ERROR:   zErr = "Fatal error"; break;
	case PH7_E_COMPILE_THROW: zErr = "Fatal error"; break;
	case E_WARNING: zErr = "Warning";     break;
	case 128 /* E_COMPILE_WARNING */: zErr = "Warning"; break;
	case E_PARSE:   zErr = "Parse error"; break;
	case E_NOTICE:  zErr = "Notice";      break;
	case E_USER_ERROR:   zErr = "User error";   break;
	case E_USER_WARNING: zErr = "User warning"; break;
	case E_USER_NOTICE:  zErr = "User notice";  break;
	case 8192 /* E_DEPRECATED */: zErr = "Deprecated"; break;
	case 16384 /* E_USER_DEPRECATED */: zErr = "Deprecated"; break;
	default:
		break;
	}
	rc = SXRET_OK;
	/* The BODY only -- `<message> in <file> on line <line>` plus a fatal's trace.
	 * The label and the two copies php wraps it in are the emitter's
	 * (PH7_VmEmitCompileDiagnostic): a compile diagnostic owes the same log/display
	 * pair a runtime one does, and this used to write a single log-shaped copy to
	 * the engine's compile-error consumer whatever the ini said. */
	va_start(ap,zFormat);
	SyBlobFormatAp(pWorker,zFormat,ap);
	va_end(ap);
	/* Where php's own sentence ENDS. Everything appended below is the location
	 * tail and a fatal's trace, which belong to the printed copies alone -- the
	 * user handler and error_get_last() get the sentence and the line as
	 * separate fields, the way a runtime diagnostic hands them over. */
	nBare = SyBlobLength(pWorker);
	if( pGen->bErrLocUnknown ){
		SyBlobAppend(pWorker," in Unknown on line 0",sizeof(" in Unknown on line 0")-1);
	}else if( pFile ){
		SyBlobFormat(pWorker," in %.*s on line %u",pFile->nByte,pFile->zString,nLine);
	}
	if( nErrType == E_ERROR ){
		PH7_GenAppendFatalTrace(pGen->pVm,pWorker,pGen->iFatalTrace);
	}
	/* iFatalTrace is a ONE-SHOT: a site that raises one of php's non-compiler
	 * refusals sets it just before the call and this consumes it, so no site has to
	 * remember to put it back and none of them can leak it onto a later refusal. */
	pGen->iFatalTrace = PH7_FATAL_TRACE_COMPILE;
	if( SyBlobLength(pWorker) > 0 ){
		/* php's error_reporting BIT for this diagnostic. The compiler's own
		 * refusals are E_COMPILE_ERROR and E_PARSE rather than E_ERROR, and a
		 * site that means php's E_COMPILE_WARNING says 128 outright; everything
		 * else (a compile-time E_WARNING, which is what php raises for the
		 * `continue`-targeting-switch and magic-visibility rules) passes its own
		 * level through. */
		sxi32 iPhpErr;
		switch( nErrType ){
		case E_ERROR: iPhpErr = 64 /* E_COMPILE_ERROR */; break;
		case PH7_E_COMPILE_THROW: iPhpErr = 64 /* an uncaught CompileError */; break;
		case E_PARSE: iPhpErr = 4  /* E_PARSE */;         break;
		default:      iPhpErr = nErrType;                 break;
		}
		if( pGen->nCompiling > 0 && !pGen->bCastFlush && !pGen->bScanDiag
		 && (nErrType == E_WARNING || nErrType == E_NOTICE || nErrType == 8192 || nErrType == 16384
		  || nErrType == 128) ){
			/* a compile-phase diagnostic: said at the end of the unit, unless a
			 * parse error shows php never compiled it (GenFlushHeldDiag) */
			GenHeldDiag sHeld;
			sHeld.iPhpErr = iPhpErr;
			sHeld.zLabel = zErr;
			sHeld.nText = SyBlobLength(pWorker);
			sHeld.nBare = nBare;
			sHeld.nLine = nLine;
			sHeld.zText = (char *)SyMemBackendAlloc(&pGen->pVm->sAllocator,sHeld.nText + 1);
			if( sHeld.zText ){
				SyMemcpy(SyBlobData(pWorker),sHeld.zText,sHeld.nText);
				sHeld.zText[sHeld.nText] = 0;
				SySetPut(&pGen->aHeldDiag,(const void *)&sHeld);
			}
		}else{
			PH7_VmEmitCompileDiagnostic(pGen->pVm,iPhpErr,zErr,
				(const char *)SyBlobData(pWorker),SyBlobLength(pWorker),
				(const char *)SyBlobData(pWorker),nBare,nLine);
		}
	}
	if( bLocal ){
		SyBlobRelease(&sLocal);
	}
	return rc;
}
/*
 * php 8.5's #[\Deprecated] trait: composing it is "Trait T used by C is deprecated",
 * an E_USER_DEPRECATED with the attribute's "since"/message clauses, raised where
 * the using class LINKS -- at run time for a class php links where its declaration
 * runs (queued on it, like the link's other deprecations), else now. The clauses are
 * the attribute's arguments, evaluated when the notice is said.
 */
PH7_PRIVATE sxi32 PH7_GenTraitDeprecation(ph7_gen_state *pGen,ph7_class *pUser,ph7_class *pTrait)
{
	ph7_attribute *aA = (ph7_attribute *)SySetBasePtr(&pTrait->aAttrs);
	ph7_class *pDefer = pGen->pDeclDefer ? pGen->pDeclDefer : pGen->pAnonDefer;
	SyBlob sMsg;
	sxu32 n;
	for( n = 0 ; n < SySetUsed(&pTrait->aAttrs) ; ++n ){
		SyString *pN = &aA[n].sName;
		if( pN->nByte == sizeof("Deprecated")-1
		 && SyStrnicmp(pN->zString,"Deprecated",sizeof("Deprecated")-1) == 0 ){
			break;
		}
	}
	if( n >= SySetUsed(&pTrait->aAttrs) ){
		return SXRET_OK;
	}
	SyBlobInit(&sMsg,&pGen->pVm->sAllocator);
	SyBlobFormat(&sMsg,"Trait %z used by %z is deprecated",&pTrait->sDisp,&pUser->sDisp);
	if( pDefer ){
		ph7_decl_diag *pDiag,**ppTail;
		pDiag = (ph7_decl_diag *)SyMemBackendAlloc(&pGen->pVm->sAllocator,
			(sxu32)(sizeof(ph7_decl_diag) + SyBlobLength(&sMsg)));
		if( pDiag ){
			pDiag->pNext = 0;
			pDiag->nLine = pUser->nLine;
			pDiag->pTrait = pTrait;
			pDiag->iSev = 0;
			SyMemcpy(SyBlobData(&sMsg),pDiag->zMsg,SyBlobLength(&sMsg));
			pDiag->zMsg[SyBlobLength(&sMsg)] = 0;
			for( ppTail = &pDefer->pDeclDiag ; *ppTail ; ppTail = &(*ppTail)->pNext ){
			}
			*ppTail = pDiag;
		}
	}else{
		/* linked while the file compiles: the compiler's own diagnostic */
		PH7_VmDeprecatedAttrClauses(pGen->pVm,&pTrait->aAttrs,&sMsg);
		if( PH7_GenCompileError(pGen,16384 /* E_USER_DEPRECATED */,pUser->nLine,"%.*s",
			(int)SyBlobLength(&sMsg),(const char *)SyBlobData(&sMsg)) == SXERR_ABORT ){
			SyBlobRelease(&sMsg);
			return SXERR_ABORT;
		}
	}
	SyBlobRelease(&sMsg);
	return SXRET_OK;
}
