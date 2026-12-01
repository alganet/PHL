/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#ifndef __COMPILE_INT_H__
#define __COMPILE_INT_H__
/*
 * Internal contract shared by the compile*.c translation units (and no one
 * else): the code-generator block/jump/label structures, compilation flags
 * and the cross-unit GenState/PH7_Compile* prototypes. Include after
 * ph7int.h.
 */
/* Forward declaration */
typedef struct LangConstruct LangConstruct;
typedef struct JumpFixup     JumpFixup;
typedef struct Label         Label;
/* Block [i.e: set of statements] control flags */
#define GEN_BLOCK_LOOP        0x001    /* Loop block [i.e: for,while,...] */
#define GEN_BLOCK_PROTECTED   0x002    /* Protected block */
#define GEN_BLOCK_COND        0x004    /* Conditional block [i.e: if(condition){} ]*/
#define GEN_BLOCK_FUNC        0x008    /* Function body */
#define GEN_BLOCK_GLOBAL      0x010    /* Global block (always set)*/
#define GEN_BLOC_NESTED_FUNC  0x020    /* Nested function body */
#define GEN_BLOCK_EXPR        0x040    /* Expression */
#define GEN_BLOCK_STD         0x080    /* Standard block */
#define GEN_BLOCK_EXCEPTION   0x100    /* Exception block [i.e: try{ } }*/
#define GEN_BLOCK_SWITCH      0x200    /* Switch statement */
#define GEN_BLOCK_DETACHED    0x400    /* A catch/finally body compiled into its OWN bytecode
                                        * container (legacy try), run detached by VmLocalExec.
                                        * A break/continue crossing one cannot be a plain jump:
                                        * its target indexes the OWNING body's array. */
#define GEN_BLOCK_FINALLY     0x800    /* A `finally` body (as opposed to a catch body). php
                                        * forbids jumping OUT of one, which is the only rule
                                        * that tells the two apart. Set on BOTH the legacy
                                        * (detached) and the ROOT C inline finally. */
#define GEN_BLOCK_FOREACH     0x1000   /* A foreach loop (with GEN_BLOCK_LOOP): pUserData is its
                                        * ph7_foreach_info, so a break/continue that LEAVES it
                                        * can end its walk (PH7_OP_FOREACH_FREE) on the way out */
#define GEN_BLOCK_TOPLIST     0x2000   /* A brace block at the top of a unit, or a braced
                                        * namespace's body: php's zend_compile_top_stmt walks
                                        * into its statement list, so a declaration in it binds
                                        * (and ticks) as one written outside every block */
/* Kinds of try/catch scope recorded in ph7_gen_state.aScope. */
#define GEN_SCOPE_TRY        1  /* a legacy try, whose finally is a detached mini-program */
#define GEN_SCOPE_TRY_INLINE 2  /* a ROOT C inline try (generator body) */
#define GEN_SCOPE_DETACHED   3  /* a catch BODY compiled into its own array */
#define GEN_SCOPE_FINALLY    4  /* a `finally` body — jumping OUT of one is a php compile error */
typedef struct GenScope GenScope;
struct GenScope
{
	sxu32 nParent;    /* Enclosing try/catch scope id, 0 at the top */
	void *pUserData;  /* The try's ph7_exception, for the POP_EXCEPTION a break emits */
	void *pTry;       /* The ph7_exception whose `finally` (if it gets one) a jump OUT of
	                   * this scope runs: the try's own for a try body, the try's for one of
	                   * its catch bodies, NULL for a finally body */
	sxu8 iKind;       /* One of GEN_SCOPE_* */
};
/*
 * What a jump crosses on its way out of the try/catch structures it sits in — the
 * result of walking the scope chain between its two ends (GenStateJumpScope).
 */
typedef struct GenJumpScope GenJumpScope;
struct GenJumpScope
{
	sxu16 nDet;    /* DETACHED catch/finally bodies left (jump target is in another array) */
	sxu16 nTry;    /* legacy trys left whose OP_POP_EXCEPTION the jump skips */
	sxu16 nInline; /* ROOT C inline trys left (crossed with OP_SET_FINALLY_JMP) */
	sxu16 nFinally;/* `finally` bodies left. php rejects the jump outright when this is > 0, so
	                * the three fields above are then NOT computed — every caller must test
	                * this one first, and none may read the others when it is set. */
};
/*
 * Each label seen in the input is recorded in an instance
 * of the following structure.
 * A label is a target point [i.e: a jump destination] that is specified
 * by an identifier followed by a colon.
 * Example
 *  LABEL:
 *		echo "hello\n";
 */
struct Label
{
	ph7_vm_func *pFunc;  /* Compiled function where the label was declared.NULL otherwise */
	sxu32 nJumpDest;     /* Jump destination */
	SyString sName;      /* Label name */
	sxu32 nLine;         /* Line number this label occurs */
	sxu32 nLoopId;       /* Innermost loop/switch enclosing this label (0 = none) */
	SySet *pContainer;   /* Bytecode container nJumpDest indexes (see JumpFixup.pContainer) */
	sxu32 nScopeId;      /* Try/catch scope it sits in (ph7_gen_state.aScope; 0 = none) */
};
/*
 * Compilation of some PHP constructs such as if, for, while, the logical or
 * (||) and logical and (&&) operators in expressions requires the
 * generation of forward jumps.
 * Since the destination PC target of these jumps isn't known when the jumps
 * are emitted, we record each forward jump in an instance of the following
 * structure. Those jumps are fixed later when the jump destination is resolved.
 */
#define GEN_FIX_LOOP_FREE (-2) /* aGoto entry that is no goto: the OP_FOREACH_FREE a break/
                                * continue emitted at nInstrIdx, settled with the gotos once
                                * every try's finally is known (GenStateFixGoto) */
struct JumpFixup
{
	sxi32 nJumpType;     /* Jump type. Either TRUE jump, FALSE jump or Unconditional jump */
	sxu32 nInstrIdx;     /* Instruction index to fix later when the jump destination is resolved. */
	/* The following fields are only used by the goto statement */
	SyString sLabel;    /* Label name */
	ph7_vm_func *pFunc; /* Compiled function inside which the goto was emitted. NULL otherwise */
	SySet *pContainer;  /* Bytecode container nInstrIdx indexes. Instruction indices are
	                     * container-RELATIVE, but a fixup outlives the container swap it was
	                     * emitted under: a catch/finally body compiles into its own array
	                     * (GEN_BLOCK_DETACHED) while its enclosing loop resolves the fixup
	                     * later, with the function's array current again. Resolving through
	                     * pVm->pByteContainer then patched an unrelated instruction of the
	                     * enclosing function. Every producer sets this. */
	sxu32 nLine;        /* Track line number */
	sxu32 nLoopId;      /* Innermost loop/switch enclosing this goto (0 = none) */
	sxu32 nScopeId;     /* goto only: try/catch scope it sits in (0 = none) */
	sxu32 nFree;        /* goto only: the OP_FOREACH_FREEs emitted just before the jump, one
	                     * per enclosing foreach, innermost first; each parks its loop id in
	                     * iP2 until GenStateFixGoto neuters those whose loop holds the label */
};
/*
 * Each language construct is represented by an instance
 * of the following structure.
 */
struct LangConstruct
{
	sxu32 nID;                     /* Language construct ID [i.e: PH7_TKWRD_WHILE,PH7_TKWRD_FOR,PH7_TKWRD_IF...] */
	ProcLangConstruct xConstruct;  /* C function implementing the language construct */
};
/* Compilation flags */
#define PH7_COMPILE_SINGLE_STMT 0x001 /* Compile a single statement */
#define PH7_COMPILE_BARE_BODY   0x002 /* ...that is a control structure's whole, unbraced body */
/* Token stream synchronization macros */
#define SWAP_TOKEN_STREAM(GEN,START,END)\
	pTmp  = GEN->pEnd;\
	pGen->pIn  = START;\
	pGen->pEnd = END
#define UPDATE_TOKEN_STREAM(GEN)\
	if( GEN->pIn < pTmp ){\
	    GEN->pIn++;\
	}\
	GEN->pEnd = pTmp
#define SWAP_DELIMITER(GEN,START,END)\
	pTmpIn  = GEN->pIn;\
	pTmpEnd = GEN->pEnd;\
	GEN->pIn = START;\
	GEN->pEnd = END
#define RE_SWAP_DELIMITER(GEN)\
	GEN->pIn  = pTmpIn;\
	GEN->pEnd = pTmpEnd
/* Flags related to expression compilation */
#define EXPR_FLAG_LOAD_IDX_STORE    0x001 /* Set the iP2 flag when dealing with the LOAD_IDX instruction */
#define EXPR_FLAG_RDONLY_LOAD       0x002 /* Read-only load, refer to the 'PH7_OP_LOAD' VM instruction for more information */
#define EXPR_FLAG_COMMA_STATEMENT   0x004 /* Treat comma expression as a single statement (used by class attributes) */
#define EXPR_FLAG_LOAD_IDX_ISSET    0x008 /* LOAD_IDX argument is the LHS of isset() — emit iP2=4 (offsetExists) */
#define EXPR_FLAG_LOAD_IDX_UNSET    0x010 /* LOAD_IDX argument is the LHS of unset() — emit iP2=5 (offsetUnset) */
#define EXPR_FLAG_LOAD_IDX_EMPTY    0x020 /* LOAD_IDX argument is the LHS of empty() — emit iP2=6 (offsetExists+offsetGet) */
#define EXPR_FLAG_LOAD_IDX_UNSET_BASE 0x800 /* LOAD_IDX is an INTERMEDIATE subscript of an unset()
                                           * chain (`unset($a['k']['n'])`) — emit iP2=10: the
                                           * unset context's COW-separate and no-vivify rules,
                                           * but a READ of the container (offsetGet for an
                                           * ArrayAccess base), never a removal */
#define EXPR_FLAG_MEMBER_WRITE      0x040 /* Sub-tree is the write lvalue of an assignment: tag a target
                                           * OP_MEMBER iP2=PH7_MEMBER_WRITE so the VM auto-creates a missing
                                           * property (e.g. `$o->arr[$k] = v`, `$o->p ??= v`). Propagated
                                           * from the precedence-18 lvalue through SUBSCRIPT to the base
                                           * member; stripped when descending into an intermediate `->`
                                           * container (the container is read, not the write target). */
#define EXPR_FLAG_RMW_LOAD          0x080 /* Operand is a read-modify-write target (`$x++`, `$x .= 'a'`,
                                           * `$x += 1`): php WARNS that the variable is undefined and then
                                           * creates it, unlike a plain `=` which is silent. Emits
                                           * OP_LOAD iP2=2 — warn-then-create. */
#define EXPR_FLAG_QUIET_VAR         0x100 /* A VARIABLE read in this sub-tree must not warn when the
                                           * variable is undefined (`isset`/`empty`, and the whole left
                                           * operand of `??` — php treats that chain as isset-context,
                                           * including the BASE of a subscript). Distinct from
                                           * EXPR_FLAG_LOAD_IDX_ISSET, which also switches LOAD_IDX to
                                           * offsetExists — wrong for `$o[$k] ?? d`, which needs the
                                           * offsetGet value. Emits OP_LOAD iP2=1. */
#define EXPR_FLAG_MEMBER_COALESCE   0x400 /* Sub-tree is the member LHS of `??`: tag a target OP_MEMBER
                                           * iP2=PH7_MEMBER_COALESCE. Distinct from
                                           * EXPR_FLAG_LOAD_IDX_ISSET, which the coalesce used to
                                           * borrow: both are SILENT on a miss, but isset() context
                                           * makes every accessor answer a truth where `??` needs the
                                           * accessor's VALUE. */
#define EXPR_FLAG_DEFER_ARG         0x200 /* A plain `$var` call argument whose callee signature is unknown
                                           * at compile time. Emits OP_LOAD iP1=1,iP2=3 (deferred): an
                                           * undefined variable is NOT created and does NOT warn at load;
                                           * it carries a deferred-lvalue marker resolved at OP_CALL once
                                           * the callee's by-ref/by-value flags are known (D1). Mutually
                                           * exclusive with the isset/empty/unset LOAD_IDX flags. */
#define EXPR_FLAG_NEW_CALLEE      0x1000 /* This sub-tree is the operand of `new`. A call node under it
                                           * (`new C($a)` parses as NEW over the call `C($a)`) keeps the
                                           * pre-reorder emission order — arguments, then the class-name
                                           * literal — because OP_NEW is built by POPPING that trailing
                                           * OP_CALL and re-reading the literal behind it. Set for the
                                           * DIRECT operand only: GenStateEmitExprCode strips it on
                                           * entry so it cannot reach a nested expression. */
#define EXPR_FLAG_MEMBER_REFSRC   0x2000 /* Sub-tree is the SOURCE of a reference bind (`$r =& $o->p`,
                                           * `$a[] =& $o->p`, `[&$o->p]`): php compiles it in WRITE
                                           * context, so a missing property is created instead of
                                           * warned about. Marks the OUTERMOST member of the source
                                           * (VmInstr::bRefSrc); every container UNDER it is an
                                           * ordinary write base, so the flag decays to
                                           * EXPR_FLAG_MEMBER_WRITE on the way down. */
#define EXPR_FLAG_MEMBER_CONTAINER 0x8000 /* Rides with EXPR_FLAG_MEMBER_REFSRC on the OBJECT a property
                                           * write reaches through (`$o->a` of `$o->a->b = v`): the same
                                           * creating read, but an uninitialized typed property answers
                                           * null instead of the by-reference refusal (VmInstr::bRefSrc 4). */
#define EXPR_FLAG_STMT_ROOT     0x10000 /* The expression is a STATEMENT whose answer is dropped (an
                                           * expression statement, a `for` init or step clause): a
                                           * plain variable as its root is php's dropped CV -- no fetch,
                                           * no warning, nothing defined (PH7_CompileExpr). */
#define EXPR_FLAG_RETURN_REF      0x4000 /* The operand of a `return` in a function declared `&`:
                                           * PH7_CompileExpr asks php's zend_is_variable_or_call of
                                           * the ROOT and compiles a variable or call in write
                                           * context (the source of a reference bind), anything else
                                           * as a read, noting that in ph7_gen_state::bRetNotVar. */
/* compile.c GenState substrate — shared with the other compile*.c units */
PH7_PRIVATE int GenStateDqInterpolates(SyString *pStr);
PH7_PRIVATE sxi32 GenStateEnterBlock(ph7_gen_state *pGen,sxi32 iType,sxu32 nFirstInstr,void *pUserData,GenBlock **ppBlock);
PH7_PRIVATE sxi32 GenStateLeaveBlock(ph7_gen_state *pGen,GenBlock **ppBlock);
PH7_PRIVATE sxu32 GenStateFixJumps(GenBlock *pBlock,sxi32 nJumpType,sxu32 nJumpDest);
PH7_PRIVATE sxi32 PH7_CompileExpr(ph7_gen_state *pGen,sxi32 iFlags,sxi32 (*xTreeValidator)(ph7_gen_state *,ph7_expr_node *));
PH7_PRIVATE sxi32 GenStateCompileArrayEntry(ph7_gen_state *pGen,SyToken *pIn,SyToken *pEnd,sxi32 iFlags,sxi32 (*xValidator)(ph7_gen_state *,ph7_expr_node *));
PH7_PRIVATE sxi32 GenStateCompileFuncBody(ph7_gen_state *pGen,ph7_vm_func *pFunc);
PH7_PRIVATE int GenStateRangeHasOwnYield(SyToken *pIn,SyToken *pEnd);
PH7_PRIVATE sxi32 GenStateCollectFuncArgs(ph7_vm_func *pFunc,ph7_gen_state *pGen,SyToken *pEnd,int bCtorCtx,int bAbstractCtx);
PH7_PRIVATE sxi32 GenStateCollectParamAttrs(ph7_gen_state *pGen,SyToken *pTok,SySet *pOut);
PH7_PRIVATE sxi32 GenStateConsumeAttrs(ph7_gen_state *pGen,SySet *pOut);
PH7_PRIVATE sxi32 GenStateCollectAttrsFor(ph7_gen_state *pGen,ph7_vm_func *pScope,SyToken *pTok,SySet *pOut);
PH7_PRIVATE sxi32 GenStateConsumeAttrsFor(ph7_gen_state *pGen,ph7_vm_func *pScope,SySet *pOut);
PH7_PRIVATE void GenStateConsumeDoc(ph7_gen_state *pGen,SyString *pOut);
PH7_PRIVATE void GenStateDocAt(ph7_gen_state *pGen,SyToken *pTok);
PH7_PRIVATE void GenStateSetPendingDoc(ph7_gen_state *pGen);
PH7_PRIVATE void GenStateInitUseImports(ph7_gen_state *pGen,ph7_vm *pVm);
PH7_PRIVATE void GenStateResetUseImports(ph7_gen_state *pGen,ph7_vm *pVm);
PH7_PRIVATE void GenStateReleaseUseImports(ph7_gen_state *pGen);
PH7_PRIVATE void GenStateInitSeenSymbols(ph7_gen_state *pGen,ph7_vm *pVm);
PH7_PRIVATE void GenStateResetSeenSymbols(ph7_gen_state *pGen,ph7_vm *pVm);
PH7_PRIVATE void GenStateReleaseSeenSymbols(ph7_gen_state *pGen);
PH7_PRIVATE void GenStateRecordDeclaredName(ph7_gen_state *pGen,int bFunc,const SyString *pFqn);
PH7_PRIVATE sxi32 GenStateGuardImportRedeclare(ph7_gen_state *pGen,int iKind,
	const SyString *pShort,const SyString *pFqn,sxu32 nLine);
PH7_PRIVATE void GenStateBuildFQN(ph7_gen_state *pGen,const SyString *pName,SyBlob *pOut);
PH7_PRIVATE void GenStateResolveName(ph7_gen_state *pGen,const SyString *pName,SyBlob *pOut);
PH7_PRIVATE int GenStateUnconditionalTopLevel(ph7_gen_state *pGen);
PH7_PRIVATE int GenStateIsReservedConstant(SyString *pName);
PH7_PRIVATE void *GenStateAttachStrictFlag(ph7_gen_state *pGen,void *p3);
PH7_PRIVATE sxi32 GenStateParseReturnType(ph7_gen_state *pGen,ph7_vm_func *pFunc,const char *zAfter);
/* php 8.5 #[\NoDiscard]: its declaration-time refusals, and the two codegen
 * halves of the `(void)` cast that silences it. */
PH7_PRIVATE sxi32 GenStateApplyNoDiscard(ph7_gen_state *pGen,ph7_vm_func *pFunc,
	ph7_class *pClass,int bCtor);
PH7_PRIVATE sxi32 GenStateCheckAttrPlacement(ph7_gen_state *pGen,SySet *pAttrs,sxu32 nLine,
	int iTarget,int iAccept,const SyString *pClassName,sxi32 iClassFlags);
PH7_PRIVATE int GenStateTakeVoidCast(ph7_gen_state *pGen);
PH7_PRIVATE int GenStateEnableClauseVoidCasts(ph7_gen_state *pGen,int bLastToo);
PH7_PRIVATE void GenStateMarkDiscardedCall(ph7_gen_state *pGen);
PH7_PRIVATE sxi32 GenStateParseUnionTypeDecl(ph7_gen_state *pGen,sxu32 *pnType,SyString *pClass,SySet *pAlts,
	sxi32 *piTypeFlags,SyString *pTypeText,int iNullableFlag,int iUnionFlag,int bAllowVoid,int bParamCtx,const char *zAfter,sxu32 nLine);
PH7_PRIVATE int SyMemcmpNoCase(const char *zA,const char *zB,sxu32 n);
/*
 * Stack-scratch size for stripping PHP 7.4 numeric separators. A typical
 * literal (INT64_MAX decimal is 19 digits, binary 64-bit with per-nibble
 * separators is ~80 chars) fits comfortably, so the fast path never touches
 * the heap. The language itself imposes no upper bound on the length of a
 * well-formed literal — the stripper falls back to a VM-allocator buffer
 * for anything larger, so correctness is preserved even for pathological
 * inputs like a thousand-digit number.
 */
#define GEN_NUM_SCRATCH 128
PH7_PRIVATE sxi32 GenStateFindLiteral(ph7_gen_state *pGen,const SyString *pValue,sxu32 *pIdx);
PH7_PRIVATE sxi32 GenStateInstallLiteral(ph7_gen_state *pGen,ph7_value *pObj,sxu32 nIdx);
PH7_PRIVATE sxi32 GenStateStripNumericSeparators(SyMemBackend *pAlloc,const SyString *pToken,
	char *zScratch,sxu32 nScratch,SyString *pOut,char **pzAlloc);
PH7_PRIVATE SyToken * GenStateFindTopLevelArrow(SyToken *pStart,SyToken *pEnd);
PH7_PRIVATE int PH7_GenStateListSpanHasRef(SyToken *pStart,SyToken *pEnd);
PH7_PRIVATE sxi32 GenStateCompileChunk(ph7_gen_state *pGen,sxi32 iFlags);
PH7_PRIVATE sxi32 GenStateIntLiteralSlot(ph7_gen_state *pGen,sxi64 iValue,sxu32 *pIdx);
PH7_PRIVATE sxu32 GenStateShareStrLiteral(ph7_gen_state *pGen,sxu32 nIdx);
PH7_PRIVATE sxu32 GenStateShareRealLiteral(ph7_gen_state *pGen,sxu32 nIdx);
PH7_PRIVATE sxi32 PH7_CompileBacktic(ph7_gen_state *pGen,sxi32 iCompileFlag);
PH7_PRIVATE void PH7_GenRenderAssertSpan(ph7_gen_state *pGen,SyToken *pIn,SyToken *pEnd,SyBlob *pOut);
/* compile_class.c — cross-unit prototypes */
PH7_PRIVATE sxi32 PH7_CompileClassInterface(ph7_gen_state *pGen);
PH7_PRIVATE sxi32 PH7_CompileClass(ph7_gen_state *pGen);
PH7_PRIVATE sxi32 PH7_CompileTrait(ph7_gen_state *pGen);
PH7_PRIVATE sxi32 PH7_CompileClassModifiers(ph7_gen_state *pGen);
PH7_PRIVATE sxi32 PH7_CompileEnum(ph7_gen_state *pGen);
PH7_PRIVATE int GenStateStartsModifiedClass(SyToken *pIn,SyToken *pEnd);
PH7_PRIVATE int GenStateStartsEnumDecl(SyToken *pIn,SyToken *pEnd);
PH7_PRIVATE int GenStateIsReadonly(SyToken *pTok);
PH7_PRIVATE sxi32 GenStateScanClassModifiers(SyToken **ppIn,SyToken *pEnd);
PH7_PRIVATE int GenStateClassModifierClash(ph7_gen_state *pGen,SyToken *pIn,SyToken *pEnd);
PH7_PRIVATE sxi32 GenStatePeekSetVisibility(SyToken *pTok,SyToken *pEnd,int *pnTok);
PH7_PRIVATE sxi32 GenStateSetVisFlag(sxi32 nKw);
/* What a member-modifier run turned out to modify (php's zend_modifier_target). */
#define GEN_MODTARGET_PROPERTY 0
#define GEN_MODTARGET_METHOD   1
#define GEN_MODTARGET_CONSTANT 2
#define GEN_MODTARGET_CPP      3
PH7_PRIVATE sxi32 GenStateJudgeModifierRun(ph7_gen_state *pGen,SyToken *pIn,SyToken *pStop,
	SyToken *pEnd,int iTarget);
PH7_PRIVATE sxi32 GenStateCompilePropertyHooks(ph7_gen_state *pGen,ph7_class *pClass,ph7_class_attr *pAttr);
PH7_PRIVATE sxi32 GenStateValidateMemberType(ph7_gen_state *pGen,ph7_class *pClass,const SyString *pMemberName,
	sxu32 nType,const SyString *pTypeClass,const SyString *pTypeText,SySet *pUnionAlts,const char *zErrFmt,sxu32 nLine);
PH7_PRIVATE sxi32 GenStateParseClassReference(ph7_gen_state *pGen,SyBlob *pFqn);
PH7_PRIVATE sxi32 GenStateFixGoto(ph7_gen_state *pGen,sxu32 nOfft);
PH7_PRIVATE sxi32 GenStateGetLabel(ph7_gen_state *pGen,SyString *pName,ph7_vm_func *pFunc,Label **ppOut);
PH7_PRIVATE sxi32 PH7_CompileBlock(ph7_gen_state *pGen,sxi32 nKeywordEnd);
/* compile_func.c — cross-unit prototypes */
PH7_PRIVATE sxi32 GenStateCompileFunc(ph7_gen_state *pGen,SyString *pName,sxi32 iFlags,int bHandleClosure,sxu32 nKwLine,ph7_vm_func **ppFunc);
PH7_PRIVATE sxi32 PH7_CompileFunction(ph7_gen_state *pGen);
PH7_PRIVATE sxi32 GenStateGuardFuncRedeclaration(ph7_gen_state *pGen,ph7_vm_func *pFunc);
/* compile_stmt.c — cross-unit prototypes */
PH7_PRIVATE GenBlock * GenStateFetchBlock(GenBlock *pCurrent,sxi32 iBlockType,sxi32 iCount);
PH7_PRIVATE int PH7_IsClassNameToken(const SyToken *pTok);
PH7_PRIVATE int PH7_IsReservedClassName(const SyString *pName);
PH7_PRIVATE int GenStateDeclIsConditional(ph7_gen_state *pGen);
PH7_PRIVATE void GenStateEmitTick(ph7_gen_state *pGen);
PH7_PRIVATE sxi32 GenStateNewJumpFixup(GenBlock *pBlock,sxi32 nJumpType,sxu32 nInstrIdx);
PH7_PRIVATE VmInstr * GenStateFixupInstr(const JumpFixup *pFix);
PH7_PRIVATE int GenStateInlineTryCatch(ph7_gen_state *pGen);
PH7_PRIVATE int GenStateInInlineTry(ph7_gen_state *pGen,int *pbDetached);
PH7_PRIVATE int GenStateJumpScope(ph7_gen_state *pGen,sxu32 nFrom,sxu32 nTo,int bEmitPops,
	GenJumpScope *pScope);
PH7_PRIVATE sxi32 GenStateScopeJumpOp(const GenJumpScope *pCross,sxi32 *piP1);
PH7_PRIVATE sxi32 GenStateJumpOutOfFinally(ph7_gen_state *pGen,sxu32 nLine);
PH7_PRIVATE const char * TokenTypeName(sxu32 nType);
PH7_PRIVATE sxu32 GenStateNsQualifyName(ph7_gen_state *pGen,sxu32 nOrigIdx,SyHash *pImports,int *pFromImport);
PH7_PRIVATE int GenStateNsRelPrefix(ph7_gen_state *pGen,SyToken **ppIn,SyToken *pEnd,SyBlob *pOut);
PH7_PRIVATE int GenStateIsNsRelName(SyToken *pIn,SyToken *pEnd);
PH7_PRIVATE int GenStateTokensGlued(SyToken *pA,SyToken *pB);
PH7_PRIVATE sxi32 GenStateValidateGeneratorReturnType(ph7_gen_state *pGen,ph7_vm_func *pFunc);
PH7_PRIVATE int GenStateSigTailAttrStray(ph7_gen_state *pGen,SyToken *pFrom,const char *zBodyWant,sxi32 *pRc);
PH7_PRIVATE const char * PH7_GenStateConstExprError(ph7_gen_state *pGen,int bAllowNew,const char *zCloser);
PH7_PRIVATE int PH7_GenStateIsRealLiteral(const SyToken *p,const SyToken *pEnd);
PH7_PRIVATE sxi32 PH7_CompileConstant(ph7_gen_state *pGen);
PH7_PRIVATE sxi32 PH7_CompileContinue(ph7_gen_state *pGen);
PH7_PRIVATE sxi32 PH7_CompileBreak(ph7_gen_state *pGen);
PH7_PRIVATE sxi32 PH7_CompileLabel(ph7_gen_state *pGen);
PH7_PRIVATE sxi32 PH7_CompileGoto(ph7_gen_state *pGen);
PH7_PRIVATE sxi32 PH7_CompileWhile(ph7_gen_state *pGen);
PH7_PRIVATE sxi32 PH7_CompileDoWhile(ph7_gen_state *pGen);
PH7_PRIVATE sxi32 PH7_CompileFor(ph7_gen_state *pGen);
PH7_PRIVATE sxi32 PH7_CompileForeach(ph7_gen_state *pGen);
PH7_PRIVATE sxi32 PH7_CompileIf(ph7_gen_state *pGen);
PH7_PRIVATE sxi32 PH7_CompileGlobal(ph7_gen_state *pGen);
PH7_PRIVATE sxi32 PH7_CompileReturn(ph7_gen_state *pGen);
PH7_PRIVATE sxi32 PH7_CompileHalt(ph7_gen_state *pGen);
PH7_PRIVATE sxi32 PH7_CompileEcho(ph7_gen_state *pGen);
PH7_PRIVATE sxi32 PH7_CompileStatic(ph7_gen_state *pGen);
PH7_PRIVATE sxi32 PH7_CompileVar(ph7_gen_state *pGen);
PH7_PRIVATE sxi32 PH7_CompileNamespace(ph7_gen_state *pGen);
PH7_PRIVATE sxi32 PH7_CompileUse(ph7_gen_state *pGen);
PH7_PRIVATE sxi32 PH7_CompileDeclare(ph7_gen_state *pGen);
PH7_PRIVATE sxi32 PH7_CompileThrow(ph7_gen_state *pGen);
PH7_PRIVATE sxi32 PH7_CompileTry(ph7_gen_state *pGen);
PH7_PRIVATE sxi32 PH7_CompileSwitch(ph7_gen_state *pGen);
#endif /* __COMPILE_INT_H__ */
