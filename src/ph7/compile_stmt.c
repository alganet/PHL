/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
#include "compile_int.h"
/*
 * Section:
 *    Statement compilation: const, continue/break, labels and goto, blocks,
 *    loops (while/do/for/foreach), if, global, return, yield, halt, echo,
 *    static, var, namespace/use/declare, throw, try/catch/finally, switch.
 * Status:
 *    Stable.
 */
/*
 * Compile the 'const' statement.
 * According to the PHP language reference
 *  A constant is an identifier (name) for a simple value. As the name suggests, that value
 *  cannot change during the execution of the script (except for magic constants, which aren't actually constants).
 *  A constant is case-sensitive by default. By convention, constant identifiers are always uppercase.
 *  The name of a constant follows the same rules as any label in PHP. A valid constant name starts
 *  with a letter or underscore, followed by any number of letters, numbers, or underscores.
 *  As a regular expression it would be expressed thusly: [a-zA-Z_\x7f-\xff][a-zA-Z0-9_\x7f-\xff]*
 *  Syntax
 *  You can define a constant by using the define()-function or by using the const keyword outside
 *  a class definition. Once a constant is defined, it can never be changed or undefined.
 *  You can get the value of a constant by simply specifying its name. Unlike with variables
 *  you should not prepend a constant with a $. You can also use the function constant() to read
 *  a constant's value if you wish to obtain the constant's name dynamically. Use get_defined_constants()
 *  to get a list of all defined constants.
 *
 * Symisc eXtension.
 *  PH7 allow any complex expression to be associated with the constant while the zend engine
 *  would allow only simple scalar value.
 *  Example
 *    const HELLO = "Welcome "." guest ".rand_str(3); //Valid under PH7/Generate error using the zend engine
 *    Refer to the official documentation for more information on this feature.
 */
/*
 * The keyword-shaped names php still accepts as a GLOBAL constant name: its lexer
 * does not reserve the type words or the scope words, so `const int = 1;` and
 * `const self = 1;` parse there while every other keyword is a syntax error. Kept
 * as a list rather than a token-class test because the two engines' keyword TABLES
 * are not the same set — PHL lexes some words php leaves as plain identifiers.
 */
static int GenStateConstNameKeywordOk(SyString *pName)
{
	/* `integer` and `boolean` lex to the same tokens as `int` and `bool` here,
	 * but php has no reserved word under either spelling and takes both as a
	 * constant name. */
	static const char *azOk[] = { "bool", "boolean", "float", "int", "integer",
	                              "object", "string", "self", "parent" };
	sxu32 i;
	for( i = 0 ; i < SX_ARRAYSIZE(azOk) ; ++i ){
		sxu32 n = (sxu32)SyStrlen(azOk[i]);
		if( pName->nByte == n && SyStrnicmp(pName->zString,azOk[i],n) == 0 ){
			return 1;
		}
	}
	return 0;
}
/*
 * php's grammar takes `const`, `use` and `namespace` as TOP statements only: at
 * file scope or directly inside a namespace's braces. In a function, a class
 * method, a closure or any block -- a plain `{}` included -- each is a parse
 * error on the keyword itself, with whatever tail the enclosing block names.
 * Answers TRUE when the statement at the cursor stands where php takes one.
 */
static int GenStateAtTopStatement(ph7_gen_state *pGen)
{
	return pGen->pCurrent == &pGen->sGlobal
		|| (pGen->bInNsBlock && pGen->pCurrent->pParent == &pGen->sGlobal);
}
PH7_PRIVATE sxi32 PH7_CompileConstant(ph7_gen_state *pGen)
{
	SyToken *pValStart;   /* where the value after `=` begins */
	sxu32 nLineLocal;
	SyString *pName;
	sxi32 rc;
	/* php forbids attributes on a comma-separated const list. Snapshot whether the
	 * statement carries any now, before the first constant consumes them. */
	int bHadAttrs = SySetUsed(&pGen->aPendingAttrs) > 0;
	SySet *pAttrs = 0;   /* the set the first constant took them into */
	int nDecl = 0;       /* constants this statement declares */
	/* php attributes every const-statement diagnostic to the statement's line, not
	 * the offending list element's own (`const A=1,\nB=strlen()` blames line 1),
	 * and the statement's line is its FIRST NAME's -- `const` on a line of its own
	 * moves nothing. Taken from the keyword here for the refusals before the name,
	 * then from the name itself. */
	nLineLocal = pGen->pIn->nLine;
	/* A top statement only: elsewhere this compiled it and declared the
	 * constant when the statement ran. */
	if( !GenStateAtTopStatement(&(*pGen)) ){
		rc = PH7_GenSyntaxError(pGen,pGen->pIn,pGen->pCurrent->zInnerTail);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		goto Synchronize;
	}
	pGen->pIn++; /* Jump the 'const' keyword */
	/* php allows a single `const` statement to declare several constants at once
	 * (`const A = 1, B = 2;`). Loop over the comma-separated name = value pairs;
	 * PH7_CompileExpr(EXPR_FLAG_COMMA_STATEMENT) stops each value at the first
	 * top-level comma so the next pair starts cleanly. */
Loop:
	if( pGen->pIn < pGen->pEnd && SySetUsed(&pGen->aTrivia) > 0
	 && ( PH7_GenAttrStrayAt(pGen,pGen->pIn,"identifier",&rc)
	   || (&pGen->pIn[1] < pGen->pEnd && PH7_GenAttrStrayAt(pGen,&pGen->pIn[1],"\"=\"",&rc)) ) ){
		/* `const #[A] A = 1`, `const A #[A] = 1`: the group stands where the name
		 * (its `=`) was wanted */
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		goto Synchronize;
	}
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0
	 || PH7_TokIsEnumKeyword(pGen->pIn,pGen->pEnd) ){
		/* Invalid constant name -- a quoted string included: php's grammar takes
		 * an identifier only (`const "C" = 1` is its syntax error), and `enum`
		 * before a name is php's T_ENUM token */
		rc = PH7_GenSyntaxError(pGen,pGen->pIn < pGen->pEnd ? pGen->pIn : 0,"identifier");
		if( rc == SXERR_ABORT ){
			/* Error count limit reached,abort immediately */
			return SXERR_ABORT;
		}
		goto Synchronize;
	}
	/* Peek constant name */
	pName = &pGen->pIn->sData;
	if( nDecl++ == 0 ){
		nLineLocal = pGen->pIn->nLine;
	}
	/* php's global `const` takes an IDENTIFIER: a reserved word is a parse error
	 * there, and only a CLASS constant may carry one (`class C { const list = 5; }`
	 * is php-legal, `const list = 5;` at file scope is not). PHL accepted both, so
	 * `const LIST = 1;` compiled and READ back — source php refuses to parse.
	 * The words php still allows are the ones its lexer does not reserve: the type
	 * names and the scope words. The word OPERATORS (`and`, `or`, `xor`, `new`,
	 * `clone`, `instanceof`) are reserved too — the lexer types those ID|OP rather
	 * than KEYWORD, which is why the test reads both bits. */
	if( ( (pGen->pIn->nType & (PH7_TK_KEYWORD|PH7_TK_OP)) && !GenStateConstNameKeywordOk(pName) )
	 || ( (pGen->pIn->nType & PH7_TK_ID) && PH7_ReservedWordKind(pGen->pIn) != PH7_RSV_NONE ) ){
		/* (`callable`, `readonly`, `__halt_compiler` and the magic constants are
		 * reserved words this lexer reads as identifiers) */
		rc = PH7_GenSyntaxError(pGen,pGen->pIn,"identifier");
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		goto Synchronize;
	}
	/* Make sure the constant name isn't reserved */
	if( GenStateIsReservedConstant(pName) ){
		/* Reserved constant */
		rc = PH7_GenCompileError(pGen,E_ERROR,nLineLocal,"Cannot redeclare constant '%z'",pName);
		if( rc == SXERR_ABORT ){
			/* Error count limit reached,abort immediately */
			return SXERR_ABORT;
		}
		goto Synchronize;
	}
	pGen->pIn++;
	if(pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_EQUAL /* '=' */) == 0 ){
		/* Invalid statement*/
		rc = PH7_GenSyntaxError(pGen,pGen->pIn < pGen->pEnd ? pGen->pIn : 0,"\"=\"");
		if( rc == SXERR_ABORT ){
			/* Error count limit reached,abort immediately */
			return SXERR_ABORT;
		}
		goto Synchronize;
	}
	pGen->pIn++; /*Jump the equal sign */
	/* php's constant-expression rules, first offender wins (see
	 * PH7_GenStateConstExprError). A global `const` DOES take `new` (PHP 8.1's
	 * "new in initializers"), so the `new` rule is off here. */
	{
		const char *zCErr = PH7_GenStateConstExprError(pGen,1,"\",\" or \";\"");
		if( zCErr ){
			rc = PH7_GenCompileError(pGen,E_ERROR,nLineLocal,"%s",zCErr);
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			goto Synchronize;
		}
	}
	/* The initializer is compiled INLINE and the declaration emitted after it: php
	 * evaluates the value where the statement runs and only then binds the name
	 * (ZEND_DECLARE_CONST), so a throw in the initializer is an ordinary throw at
	 * this statement and a name the table already holds is refused there. Binding
	 * at compile time made the name readable before its statement ran and let a
	 * second declaration replace the first in silence.
	 * php: a stray token after `const X = EXPR` is `... expecting "," or ";"`
	 * (const supports a comma-separated list). EXPR_FLAG_COMMA_STATEMENT stops this
	 * value at the first top-level comma so a following declaration is left for the
	 * loop below. */
	pValStart = pGen->pIn;
	{
		const char *zSaveConst = pGen->zClauseCloser;
		sxu32 nValFirst = PH7_VmInstrLength(pGen->pVm);
		pGen->zClauseCloser = "\",\" or \";\"";
		pGen->nConstExpr++;
		rc = PH7_CompileExpr(&(*pGen),EXPR_FLAG_COMMA_STATEMENT,0);
		pGen->nConstExpr--;
		pGen->zClauseCloser = zSaveConst;
		PH7_GenMarkConstExpr(&(*pGen),nValFirst);
	}
	if( rc == SXERR_ABORT ){
		/* Don't worry about freeing memory, everything will be released shortly */
		return SXERR_ABORT;
	}
	/* An empty initializer (`const A = ;`, or a `,B=` list hole) is php's parse
	 * error at the token where the value should begin. */
	if( rc == SXERR_EMPTY ){
		if( PH7_GenEmptyValueError(pGen,pValStart < pGen->pEnd ? pValStart : 0) == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		goto Next;
	}
	/* Declare the constant under its namespace-qualified name */
	{
		VmConstDecl *pDecl;
		SyBlob sFQN;
		SyString sFQNStr;
		pDecl = (VmConstDecl *)SyMemBackendPoolAlloc(&pGen->pVm->sAllocator,sizeof(VmConstDecl));
		if( pDecl == 0 ){
			PH7_GenCompileError(pGen,E_ERROR,nLineLocal,"Fatal, PH7 engine is running out of memory");
			return SXERR_ABORT;
		}
		SyZero(pDecl,sizeof(VmConstDecl));
		SySetInit(&pDecl->aAttrs,&pGen->pVm->sAllocator,sizeof(ph7_attribute));
		pDecl->nLine = nLineLocal;
		if( SySetUsed(&pGen->pVm->aFiles) > 0 ){
			pDecl->sFile = *(SyString *)SySetPeek(&pGen->pVm->aFiles);
		}
		SyBlobInit(&sFQN,&pGen->pVm->sAllocator);
		GenStateBuildFQN(pGen,pName,&sFQN);
		SyStringInitFromBuf(&sFQNStr,(const char *)SyBlobData(&sFQN),SyBlobLength(&sFQN));
		/* php refuses a `const` whose name a local `use const` already took. */
		if( GenStateGuardImportRedeclare(pGen,2,pName,&sFQNStr,nLineLocal) == SXERR_ABORT ){
			SyBlobRelease(&sFQN);
			return SXERR_ABORT;
		}
		GenStateRecordDeclaredName(pGen,2,&sFQNStr);
		/* The instruction outlives this blob: keep the name in VM-lifetime storage. */
		{
			char *zFQN = SyMemBackendStrDup(&pGen->pVm->sAllocator,sFQNStr.zString,sFQNStr.nByte);
			SyBlobRelease(&sFQN);
			if( zFQN == 0 ){
				PH7_GenCompileError(pGen,E_ERROR,nLineLocal,"Fatal, PH7 engine is running out of memory");
				return SXERR_ABORT;
			}
			SyStringInitFromBuf(&pDecl->sName,zFQN,sFQNStr.nByte);
		}
		if( SySetUsed(&pGen->aPendingAttrs) > 0 ){
			/* php 8.5: attributes on `const` statements -- kept for the record the
			 * declaration installs, which is what Reflection reads. */
			if( GenStateConsumeAttrs(&(*pGen),&pDecl->aAttrs) == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			pAttrs = &pDecl->aAttrs;
		}
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_CONST_DECL,0,0,(void *)pDecl,0);
	}
Next:
	/* Another declaration in the same statement: `const A = 1, B = 2;`. */
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_COMMA /* ',' */) ){
		pGen->pIn++; /* Jump the comma */
		goto Loop;
	}
	/* php judges the statement's attributes once every constant has compiled:
	 * a list carrying any is refused outright, and only a single constant's set
	 * reaches the placement rules. */
	if( bHadAttrs && nDecl > 1 ){
		rc = PH7_GenCompileError(pGen,E_ERROR,nLineLocal,
			"Cannot apply attributes to multiple constants at once");
		return ( rc == SXERR_ABORT ) ? SXERR_ABORT : SXRET_OK;
	}
	if( pAttrs && GenStateCheckAttrPlacement(&(*pGen),pAttrs,nLineLocal,64,64,0,0) == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	return SXRET_OK;
Synchronize:
	/* Synchronize with the next top-level semicolon and avoid compiling this
	 * erroneous statement. BRACE-aware (only `{`...`}`): a rejected closure
	 * initializer's body holds inner `;` that are not statement terminators, so
	 * without this its `;` and `}` dangle into a spurious second error where php
	 * halts at the first fatal. Parentheses and brackets are deliberately NOT
	 * tracked -- a lone unbalanced `(`/`[` in erroneous input must not swallow the
	 * following statements (which would drop later error reports); a `{` never
	 * appears in a valid global-const initializer except as a closure body. */
	{
		int iBrace = 0;
		while( pGen->pIn < pGen->pEnd ){
			if( iBrace == 0 && (pGen->pIn->nType & PH7_TK_SEMI) ){
				break;
			}
			if( pGen->pIn->nType & PH7_TK_OCB ){
				iBrace++;
			}else if( pGen->pIn->nType & PH7_TK_CCB ){
				if( iBrace > 0 ){ iBrace--; }
			}
			pGen->pIn++;
		}
	}
	return SXRET_OK;
}
/*
 * Compile the 'continue' statement.
 * According to the PHP language reference
 *  continue is used within looping structures to skip the rest of the current loop iteration
 *  and continue execution at the condition evaluation and then the beginning of the next
 *  iteration.
 *  Note: Note that in PHP the switch statement is considered a looping structure for
 *  the purposes of continue.
 *  continue accepts an optional numeric argument which tells it how many levels
 *  of enclosing loops it should skip to the end of.
 *  Note:
 *   continue 0; and continue 1; is the same as running continue;.
 */
/*
 * Pick the jump opcode for a `break`/`continue` targeting pLoop and fill in its iP1,
 * emitting the POP_EXCEPTIONs for the crossed trys this statement can resolve here and
 * now. All the classification lives in GenStateJumpScope, which `goto` shares.
 */
static sxi32 GenStateLoopJumpOp(ph7_gen_state *pGen,GenBlock *pLoop,sxi32 *piP1,
	GenJumpScope *pCross)
{
	/* A foreach the jump LEAVES -- one nested inside the target loop -- ends its walk
	 * first, innermost out, the way php emits an FE_FREE for each at the jump: `break
	 * 2` and `continue 2` out of an inner foreach release its subject here, and a
	 * generator it was walking runs its pending `finally`. The target loop itself is
	 * not left by a `continue`, and a `break` lands on its own FREE. Emitted at the
	 * jump site, so a try the jump crosses still covers a throw from that release. */
	{
		GenBlock *pBlock = pGen->pCurrent;
		while( pBlock && pBlock != pLoop && (pBlock->iFlags & GEN_BLOCK_FUNC) == 0 ){
			JumpFixup sFree;
			sxu32 nFreeIdx;
			if( (pBlock->iFlags & GEN_BLOCK_FOREACH) && pBlock->pUserData
			 && SXRET_OK == PH7_VmEmitInstr(pGen->pVm,PH7_OP_FOREACH_FREE,(sxi32)pBlock->nScopeId,0,
					pBlock->pUserData,&nFreeIdx) ){
				/* php frees a loop outside a try whose `finally` the jump runs only after
				 * that finally; whether the try has one is known only once it compiled, so
				 * the free is recorded and settled with the gotos (GEN_FIX_LOOP_FREE). The
				 * jump then lands on the target loop's own FREE, which ends this walk too,
				 * after the finally. iP1 parks the scope the foreach sits in. */
				SyZero(&sFree,sizeof(sFree));
				sFree.nInstrIdx = nFreeIdx;
				sFree.nJumpType = GEN_FIX_LOOP_FREE;
				sFree.pContainer = PH7_VmGetByteCodeContainer(pGen->pVm);
				sFree.nScopeId = pGen->nCurScopeId;
				SySetPut(&pGen->aGoto,(const void *)&sFree);
			}
			pBlock = pBlock->pParent;
		}
	}
	/* The loop encloses the break by construction, so the walk always reaches it. Note the
	 * walk EMITS the crossed trys' POP_EXCEPTIONs as it goes, before the caller can see
	 * pCross->nFinally and reject: a statement about to be fatal therefore leaves a few
	 * dead instructions behind. Harmless — the compile error stops the program from
	 * running at all — and the alternative is walking the chain twice on every jump. */
	GenStateJumpScope(&(*pGen),pGen->nCurScopeId,pLoop->nScopeId,TRUE,pCross);
	return GenStateScopeJumpOp(pCross,piP1);
}
/*
 * php compile-rejects a `break`/`continue`/`goto` that leaves a `finally` body (a
 * `return` is fine). One wording, one place, for all three statements.
 */
/* Whether the cursor has run past the LAST token of a chunk that met the end of
 * the FILE -- the shared end-of-input question, asked here by the three statements
 * that would otherwise report a complaint of their own first. */
static int GenStateAtChunkEofStmt(ph7_gen_state *pGen)
{
	SyToken *pBase;
	if( !pGen->bChunkAtEof || pGen->pTokenSet == 0 ){
		return 0;
	}
	pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
	return pGen->pIn >= &pBase[SySetUsed(pGen->pTokenSet)];
}
PH7_PRIVATE sxi32 GenStateJumpOutOfFinally(ph7_gen_state *pGen,sxu32 nLine)
{
	return PH7_GenCompileError(&(*pGen),E_ERROR,nLine,
		"jump out of a finally block is disallowed");
}
/*
 * php's `break`/`continue` grammar is `KEYWORD optional_expr ";"`, and the level is
 * then screened as a compile-time VALUE rather than parsed as a number: an operand
 * that is not a literal at all -- a constant, a variable, `-1`, `(1+0)`, a string
 * that interpolates -- is `'break' operator with non-integer operand is no longer
 * supported`, and one that IS a literal but not a positive integer -- `1.5`, `"1"`,
 * `0` -- is `'break' operator accepts only positive integers`. Parentheses are
 * transparent (`((1))` is 1) because they leave no node of their own, which is
 * also why the arithmetic inside them is not folded away first.
 *
 * The operand is PARSED first, as any expression is, so `break $x[;` and `break
 * isset;` are the expression's parse errors, `break abstract;` names the word, and
 * `break $x` at the end of the file wants its semicolon. It is never COMPILED in
 * php -- the screen above refuses anything that is not a literal -- so it is read
 * into scratch bytecode with every other diagnostic dropped.
 *
 * *pnLine is the line php reports the statement's own refusals on: its operand's,
 * which for a heredoc is the line its body starts on, or the semicolon's when it
 * has none.
 *
 * Answers SXRET_OK with *piLevel set (1 when there is no operand), SXERR_ABORT to
 * abort the compile, or SXERR_SYNTAX once a refusal has been reported.
 */
static sxi32 GenStateJumpLevelArg(ph7_gen_state *pGen,const char *zWhich,sxu32 *pnLine,sxi32 *piLevel)
{
	SyToken *pStart = pGen->pIn,*pEnd,*pStop;
	SySet *pInstrContainer;
	sxi32 nDepth = 0;
	const char *zSave;
	GenBlock *pScratchBlock;
	VmInstr *pInstr;
	SySet aScratch;
	sxu32 nErr;
	int bLiteral;
	sxi32 rc;
	*piLevel = 1;
	if( pStart >= pGen->pEnd || (pStart->nType & PH7_TK_SEMI) ){
		if( pStart < pGen->pEnd ){
			*pnLine = pStart->nLine;
		}
		return SXRET_OK; /* No operand at all: one level */
	}
	/* The operand ends at the statement's semicolon, or at a bracket it did not
	 * open: the `}` closing the block a `break $x }` sits in is the token php
	 * names, wanting the semicolon. */
	for( pEnd = pStart ; pEnd < pGen->pEnd ; pEnd++ ){
		if( pEnd->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
			nDepth++;
		}else if( pEnd->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			if( nDepth-- < 1 ){
				break;
			}
		}else if( nDepth < 1 && (pEnd->nType & PH7_TK_SEMI) ){
			break;
		}
	}
	pStop = pGen->pEnd;
	pGen->pEnd = pEnd;
	SySetInit(&aScratch,&pGen->pVm->sAllocator,sizeof(VmInstr));
	pInstrContainer = PH7_VmGetByteCodeContainer(pGen->pVm);
	PH7_VmSetByteCodeContainer(pGen->pVm,&aScratch);
	/* A function block of its own keeps any jump the operand records (a throw, a
	 * short circuit) off the enclosing blocks, whose instructions live elsewhere. */
	rc = GenStateEnterBlock(&(*pGen),GEN_BLOCK_PROTECTED|GEN_BLOCK_FUNC,0,0,&pScratchBlock);
	if( rc != SXRET_OK ){
		PH7_VmSetByteCodeContainer(pGen->pVm,pInstrContainer);
		SySetRelease(&aScratch);
		pGen->pEnd = pStop;
		return SXERR_ABORT;
	}
	zSave = pGen->zClauseCloser;
	pGen->zClauseCloser = "\";\"";
	nErr = pGen->nErr;
	pGen->nParseOnly++;
	/* Stopped at a comma: php's expression has ENDED there, and the semicolon is
	 * what it wants next. */
	rc = PH7_CompileExpr(&(*pGen),EXPR_FLAG_COMMA_STATEMENT,0);
	pGen->nParseOnly--;
	pGen->zClauseCloser = zSave;
	GenStateLeaveBlock(&(*pGen),0);
	PH7_VmSetByteCodeContainer(pGen->pVm,pInstrContainer);
	pGen->pEnd = pStop;
	pInstr = (VmInstr *)SySetBasePtr(&aScratch);
	bLiteral = SySetUsed(&aScratch) == 1 && pInstr[0].iOp == PH7_OP_LOADC;
	SySetRelease(&aScratch);
	if( rc == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	if( pGen->nErr != nErr ){
		return SXERR_SYNTAX; /* The operand's parse error, reported */
	}
	pEnd = pGen->pIn;
	if( pEnd < pGen->pEnd && (pEnd->nType & PH7_TK_SEMI) == 0 ){
		rc = PH7_GenNameLookahead(&(*pGen),pEnd,"\";\"");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	if( pEnd >= pGen->pEnd && GenStateAtChunkEofStmt(pGen) ){
		/* The parser wants the semicolon before the level is ever screened. */
		rc = PH7_GenSyntaxError(&(*pGen),0,"\";\"");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	/* Peel parenthesis pairs that wrap the WHOLE operand. */
	for(;;){
		SyToken *pTok;
		nDepth = 0;
		if( pEnd - pStart < 2 || !(pStart->nType & PH7_TK_LPAREN) || !(pEnd[-1].nType & PH7_TK_RPAREN) ){
			break;
		}
		for( pTok = pStart ; pTok < pEnd ; pTok++ ){
			if( pTok->nType & PH7_TK_LPAREN ){
				nDepth++;
			}else if( pTok->nType & PH7_TK_RPAREN ){
				nDepth--;
				if( nDepth == 0 ){
					break;
				}
			}
		}
		if( pTok != pEnd - 1 ){
			break; /* The opening paren closes before the end: not a wrap */
		}
		pStart++;
		pEnd--;
	}
	if( pStart >= pEnd ){
		/* The parentheses held nothing (`break ();`): php's expression parser has
		 * no operand to read and names the closing one. */
		rc = PH7_GenSyntaxError(&(*pGen),pStart,0);
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	*pnLine = pStart->nLine + ((pStart->nType & (PH7_TK_HEREDOC|PH7_TK_NOWDOC)) ? 1 : 0);
	if( pEnd - pStart != 1 || !bLiteral
	 || (pStart->nType & (PH7_TK_INTEGER|PH7_TK_REAL|PH7_TK_SSTR|PH7_TK_DSTR|PH7_TK_HEREDOC
	                     |PH7_TK_NOWDOC)) == 0 ){
		/* An operator, a name, a variable, or a string that interpolates: not a
		 * literal node. */
		rc = PH7_GenCompileError(pGen,E_ERROR,*pnLine,
			"'%s' operator with non-integer operand is no longer supported",zWhich);
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	if( pStart->nType & PH7_TK_INTEGER ){
		char zScratch[GEN_NUM_SCRATCH];
		char *zAlloc = 0;
		SyString sNum;
		if( SXRET_OK != GenStateStripNumericSeparators(&pGen->pVm->sAllocator,
				&pStart->sData,zScratch,sizeof(zScratch),&sNum,&zAlloc) ){
			return SXERR_ABORT;
		}
		*piLevel = (sxi32)PH7_TokenValueToInt64(&sNum);
		if( zAlloc ){
			SyMemBackendFree(&pGen->pVm->sAllocator,zAlloc);
		}
		if( *piLevel >= 1 ){
			return SXRET_OK;
		}
	}
	rc = PH7_GenCompileError(pGen,E_ERROR,*pnLine,
		"'%s' operator accepts only positive integers",zWhich);
	return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
}
PH7_PRIVATE sxi32 PH7_CompileContinue(ph7_gen_state *pGen)
{
	GenBlock *pLoop; /* Target loop */
	sxi32 iLevel;    /* How many nesting loop to skip */
	sxi32 iRawLevel; /* The level as WRITTEN, kept for php's diagnostics */
	sxu32 nLineLocal;
	sxi32 rc;
	iRawLevel = 1;
	nLineLocal = pGen->pIn->nLine;
	iLevel = 0;
	/* Jump the 'continue' keyword */
	pGen->pIn++;
	if( (pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_SEMI))
	 && PH7_GenOperandGroupRefused(pGen,pGen->pIn < pGen->pEnd ? pGen->pIn : 0,&rc) ){
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;   /* `continue #[A] ;` */
	}
	rc = GenStateJumpLevelArg(&(*pGen),"continue",&nLineLocal,&iRawLevel);
	if( rc == SXERR_ABORT ){
		return SXERR_ABORT;
	}else if( rc != SXRET_OK ){
		return SXRET_OK; /* Refused and reported */
	}
	if( pGen->pIn >= pGen->pEnd && GenStateAtChunkEofStmt(pGen) ){
		/* php's parser wants the semicolon before it ever asks where the jump
		 * lands, so a `continue` that ends the FILE is its parse error and not a
		 * sentence about the loop this one is not in. */
		rc = PH7_GenSyntaxError(&(*pGen),0,"\";\"");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
	}
	iLevel = iRawLevel < 2 ? 0 : iRawLevel;
	/* Point to the target loop */
	pLoop = GenStateFetchBlock(pGen->pCurrent,GEN_BLOCK_LOOP,iLevel);
	if( pLoop == 0 ){
		/* Same split php makes for `break`: no loop at all keeps the not-in-context
		 * wording, too FEW loops is `Cannot 'continue' N levels`. */
		if( GenStateFetchBlock(pGen->pCurrent,GEN_BLOCK_LOOP,0) != 0 ){
			rc = PH7_GenCompileError(pGen,E_ERROR,nLineLocal,
				"Cannot 'continue' %d level%s",iRawLevel,iRawLevel == 1 ? "" : "s");
		}else{
			rc = PH7_GenCompileError(pGen,E_ERROR,nLineLocal,"'continue' not in the 'loop' or 'switch' context");
		}
		if( rc == SXERR_ABORT ){
			/* Error count limit reached,abort immediately */
			return SXERR_ABORT;
		}
	}else{
		sxu32 nInstrIdx = 0;
		sxi32 iP1 = 0;
		GenJumpScope sCross;
		sxi32 iJmpOp = GenStateLoopJumpOp(&(*pGen),pLoop,&iP1,&sCross);
		if( sCross.nFinally > 0 ){
			if( GenStateJumpOutOfFinally(&(*pGen),nLineLocal) == SXERR_ABORT ){
				return SXERR_ABORT;
			}
		}else if( pLoop->iFlags & GEN_BLOCK_SWITCH ){
			/* `continue` landing on a switch acts like `break` -- which is almost never
			 * what the author meant, so php 7.3+ says so at compile time, whatever level
			 * reached it. It suggests one level more only where there is a loop or
			 * switch outside that one to go to. The generated jump is unchanged. */
			int bOuter = pLoop->pParent != 0
				&& GenStateFetchBlock(pLoop->pParent,GEN_BLOCK_LOOP,1) != 0;
			if( iRawLevel < 2 ){
				rc = PH7_GenCompileError(&(*pGen),E_WARNING,nLineLocal,
					bOuter ? "\"continue\" targeting switch is equivalent to \"break\"."
					         " Did you mean to use \"continue %d\"?"
					       : "\"continue\" targeting switch is equivalent to \"break\"",2);
			}else if( bOuter ){
				rc = PH7_GenCompileError(&(*pGen),E_WARNING,nLineLocal,
					"\"continue %d\" targeting switch is equivalent to \"break %d\"."
					" Did you mean to use \"continue %d\"?",iRawLevel,iRawLevel,iRawLevel + 1);
			}else{
				rc = PH7_GenCompileError(&(*pGen),E_WARNING,nLineLocal,
					"\"continue %d\" targeting switch is equivalent to \"break %d\"",
					iRawLevel,iRawLevel);
			}
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			rc = PH7_VmEmitInstr(pGen->pVm,iJmpOp,iP1,0,0,&nInstrIdx);
			if( rc == SXRET_OK ){
				GenStateNewJumpFixup(pLoop,PH7_OP_JMP,nInstrIdx);
			}
		}else{
			/* Emit the unconditional jump to the beginning of the target loop */
			PH7_VmEmitInstr(pGen->pVm,iJmpOp,iP1,pLoop->nFirstInstr,0,&nInstrIdx);
			if( pLoop->bPostContinue == TRUE ){
				JumpFixup sJumpFix;
				/* Post-continue */
				sJumpFix.nJumpType = PH7_OP_JMP;
				sJumpFix.nInstrIdx = nInstrIdx;
				sJumpFix.pContainer = PH7_VmGetByteCodeContainer(pGen->pVm);
				SySetPut(&pLoop->aPostContFix,(const void *)&sJumpFix);
			}
		}
	}
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_SEMI) == 0
	 && PH7_GenSyntaxError(&(*pGen),pGen->pIn,"\";\"") == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	/* Statement successfully compiled */
	return SXRET_OK;
}
/*
 * Compile the 'break' statement.
 * According to the PHP language reference
 *  break ends execution of the current for, foreach, while, do-while or switch
 *  structure.
 *  break accepts an optional numeric argument which tells it how many nested
 *  enclosing structures are to be broken out of.
 */
PH7_PRIVATE sxi32 PH7_CompileBreak(ph7_gen_state *pGen)
{
	GenBlock *pLoop; /* Target loop */
	sxi32 iLevel;    /* How many nesting loop to skip */
	sxi32 iRawLevel; /* The level as WRITTEN, kept for php's diagnostics */
	sxu32 nLineLocal;
	sxi32 rc;
	iLevel = 0;
	iRawLevel = 1;
	nLineLocal = pGen->pIn->nLine;
	/* Jump the 'break' keyword */
	pGen->pIn++;
	if( (pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_SEMI))
	 && PH7_GenOperandGroupRefused(pGen,pGen->pIn < pGen->pEnd ? pGen->pIn : 0,&rc) ){
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;   /* `break #[A] ;` */
	}
	rc = GenStateJumpLevelArg(&(*pGen),"break",&nLineLocal,&iRawLevel);
	if( rc == SXERR_ABORT ){
		return SXERR_ABORT;
	}else if( rc != SXRET_OK ){
		return SXRET_OK; /* Refused and reported */
	}
	if( pGen->pIn >= pGen->pEnd && GenStateAtChunkEofStmt(pGen) ){
		/* As for `continue` above: the missing semicolon is what php's parser meets
		 * first, before it can ask which loop this breaks out of. */
		rc = PH7_GenSyntaxError(&(*pGen),0,"\";\"");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
	}
	iLevel = iRawLevel < 2 ? 0 : iRawLevel;
	/* Extract the target loop */
	pLoop = GenStateFetchBlock(pGen->pCurrent,GEN_BLOCK_LOOP,iLevel);
	if( pLoop == 0 ){
		/* php distinguishes "there is no loop at all here" from "there is one, but
		 * not N of them": the first keeps the not-in-context wording, the second is
		 * `Cannot 'break' N levels`. */
		if( GenStateFetchBlock(pGen->pCurrent,GEN_BLOCK_LOOP,0) != 0 ){
			rc = PH7_GenCompileError(pGen,E_ERROR,nLineLocal,
				"Cannot 'break' %d level%s",iRawLevel,iRawLevel == 1 ? "" : "s");
		}else{
			rc = PH7_GenCompileError(pGen,E_ERROR,nLineLocal,"'break' not in the 'loop' or 'switch' context");
		}
		if( rc == SXERR_ABORT ){
			/* Error count limit reached,abort immediately */
			return SXERR_ABORT;
		}
	}else{
		sxu32 nInstrIdx;
		sxi32 iP1 = 0;
		GenJumpScope sCross;
		sxi32 iJmpOp = GenStateLoopJumpOp(&(*pGen),pLoop,&iP1,&sCross);
		if( sCross.nFinally > 0 ){
			if( GenStateJumpOutOfFinally(&(*pGen),nLineLocal) == SXERR_ABORT ){
				return SXERR_ABORT;
			}
		}else{
			rc = PH7_VmEmitInstr(pGen->pVm,iJmpOp,iP1,0,0,&nInstrIdx);
			if( rc == SXRET_OK ){
				/* Fix the jump later when the jump destination is resolved */
				GenStateNewJumpFixup(pLoop,PH7_OP_JMP,nInstrIdx);
			}
		}
	}
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_SEMI) == 0
	 && PH7_GenSyntaxError(&(*pGen),pGen->pIn,"\";\"") == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	/* Statement successfully compiled */
	return SXRET_OK;
}
/*
 * The function body a goto or a label sits in, or NULL at file scope. A goto may not
 * cross functions, so GenStateFixGoto pairs the two on this.
 */
static ph7_vm_func * GenStateOwningFunc(ph7_gen_state *pGen)
{
	GenBlock *pBlock = pGen->pCurrent;
	while( pBlock && (pBlock->iFlags & GEN_BLOCK_FUNC) == 0 ){
		pBlock = pBlock->pParent;
	}
	return pBlock ? (ph7_vm_func *)pBlock->pUserData : 0;
}
/*
 * Compile or record a label.
 *  A label is a target point that is specified by an identifier followed by a colon.
 * Example
 *  goto LABEL;
 *   echo 'Foo';
 *  LABEL:
 *   echo 'Bar';
 */
PH7_PRIVATE sxi32 PH7_CompileLabel(ph7_gen_state *pGen)
{
	Label sLabel;
	sxi32 rcAttr;
	if( &pGen->pIn[1] < pGen->pEnd && PH7_GenAttrStrayAt(pGen,&pGen->pIn[1],0,&rcAttr) ){
		/* `a #[A] :`: no group goes between a label's name and its colon */
		pGen->pIn = pGen->pEnd;
		return rcAttr == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
	}
	/* php places almost NO restriction on where a label may be DEFINED — inside a loop, a
	 * switch or a try{} is all fine; the one rule is that a name may not be declared twice
	 * in the same function (below). The rest is on the jump: you may not goto INTO a loop
	 * or switch from outside it, which is checked once the labels are all known (see
	 * GenStateFixJumps). Record the loop this label sits in so that check can run. */
	{
		SyString *pTarget = &pGen->pIn->sData;
		ph7_vm_func *pFunc = GenStateOwningFunc(&(*pGen));
		char *zDup;
		/* One name, one destination: php compile-rejects a label its function already
		 * declares, wherever the two sit (`L: L:`, one per branch of an if, one in a loop
		 * and one after it). PHL used to accept the redeclaration and silently give every
		 * goto the FIRST one. The owning function is part of the key, so the same name in
		 * another function — or at file scope beside it — is untouched by this. On the
		 * duplicate, keep the first declaration and record nothing: the compile has already
		 * failed, and a second entry under the same key would only shadow it. */
		if( SXRET_OK == GenStateGetLabel(&(*pGen),pTarget,pFunc,0) ){
			if( SXERR_ABORT == PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn->nLine,
				"Label '%z' already defined",pTarget) ){
				return SXERR_ABORT;
			}
			pGen->pIn += 2; /* Jump the label name and the semi-colon */
			return SXRET_OK;
		}
		/* Initialize label fields */
		sLabel.nJumpDest = PH7_VmInstrLength(pGen->pVm);
		/* Duplicate label name */
		/* interned (one copy per spelling): the label tables are reset or cut
		 * back after each compile without freeing what they name */
		zDup = (char *)PH7_GenInternVarName(&(*pGen),pTarget);
		if( zDup == 0 ){
			PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn->nLine,"Fatal, PH7 is running out of memory");
			return SXERR_ABORT;
		}
		SyStringInitFromBuf(&sLabel.sName,zDup,pTarget->nByte);
		sLabel.nLine = pGen->pIn->nLine;
		sLabel.nLoopId = pGen->nCurLoopId;
		/* Where the label sits, so a goto from a detached catch/finally body can be told
		 * what it has to cross to reach it (GenStateJumpScope). */
		sLabel.pContainer = PH7_VmGetByteCodeContainer(pGen->pVm);
		sLabel.nScopeId = pGen->nCurScopeId;
		/* The owning FUNCTION, matched against the goto's in GenStateFixGoto. This used
		 * to stop at GEN_BLOCK_EXCEPTION as well, which attributed every label inside a
		 * try or catch body to "no function" — so from anywhere in a function such a
		 * label read as undefined, including from the very catch body declaring it.
		 * Whether a label may be jumped TO is decided by its container, not by this. */
		sLabel.pFunc = pFunc;
		/* Insert in label set */
		SySetPut(&pGen->aLabel,(const void *)&sLabel);
	}
	pGen->pIn += 2; /* Jump the label name and the semi-colon*/
	return SXRET_OK;
}
/*
 * Compile the so hated 'goto' statement.
 * You've probably been taught that gotos are bad, but this sort
 * of rewriting  happens all the time, in fact every time you run
 * a compiler it has to do this.
 * According to the PHP language reference manual
 *   The goto operator can be used to jump to another section in the program.
 *   The target point is specified by a label followed by a colon, and the instruction
 *   is given as goto followed by the desired target label. This is not a full unrestricted goto.
 *   The target label must be within the same file and context, meaning that you cannot jump out
 *   of a function or method, nor can you jump into one. You also cannot jump into any sort of loop
 *   or switch structure. You may jump out of these, and a common use is to use a goto in place
 *   of a multi-level break
 */
PH7_PRIVATE sxi32 PH7_CompileGoto(ph7_gen_state *pGen)
{
	JumpFixup sJump;
	sxi32 rc;
	pGen->pIn++; /* Jump the 'goto' keyword */
	if( pGen->pIn >= pGen->pEnd ){
		/* Missing label: php names what stands in its place (the end of the
		 * file, or the bracket the scanner finds unclosed there) */
		rc = PH7_GenSyntaxError(pGen,pGen->pIn < (SyToken *)SySetBasePtr(pGen->pTokenSet) + SySetUsed(pGen->pTokenSet)
			? pGen->pIn : 0,"identifier");
		if( rc == SXERR_ABORT ){
			/* Error count limit reached,abort immediately */
			return SXERR_ABORT;
		}
		return SXRET_OK;
	}
	if( (pGen->pIn->nType & (PH7_TK_KEYWORD|PH7_TK_ID)) == 0
	 || PH7_ReservedWordKind(pGen->pIn) != PH7_RSV_NONE   /* `goto fn;`: a label is no reserved word */
	 || PH7_TokIsEnumKeyword(pGen->pIn,pGen->pEnd) ){      /* (nor `goto enum E;`'s T_ENUM) */
		rc = PH7_GenSyntaxError(pGen,pGen->pIn,"identifier");
		if( rc == SXERR_ABORT ){
			/* Error count limit reached,abort immediately */
			return SXERR_ABORT;
		}
	}else{
		SyString *pTarget = &pGen->pIn->sData;
		char *zDup;
		/* Prepare the jump destination */
		sJump.nJumpType = PH7_OP_JMP;
		sJump.nLine = pGen->pIn->nLine;
		/* Gotos resolve at end of compilation, well after any container swap. */
		sJump.pContainer = PH7_VmGetByteCodeContainer(pGen->pVm);
		sJump.nScopeId = pGen->nCurScopeId;
		/* Duplicate label name */
		/* interned (one copy per spelling): the label tables are reset or cut
		 * back after each compile without freeing what they name */
		zDup = (char *)PH7_GenInternVarName(&(*pGen),pTarget);
		if( zDup == 0 ){
			PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn->nLine,"Fatal, PH7 is running out of memory");
			return SXERR_ABORT;
		}
		SyStringInitFromBuf(&sJump.sLabel,zDup,pTarget->nByte);
		/* The loop/switch this goto sits in, for the "goto into a loop" check later. */
		sJump.nLoopId = pGen->nCurLoopId;
		/* A goto inside a try{}/catch{} is legal php (jumping OUT of the block is fine);
		 * only the owning function matters here, since a goto may not cross functions. */
		sJump.pFunc = GenStateOwningFunc(&(*pGen));
		/* php ends the walk of every foreach a goto LEAVES at the jump (an FE_FREE per
		 * loop, the ones the label still sits in removed once it is resolved): the
		 * subject is released there, and a generator it was walking runs its pending
		 * `finally` before the code at the label. The label is not known yet, so emit
		 * one for every enclosing foreach and let GenStateFixGoto drop the extras. Each
		 * parks its loop id in iP2 and the scope the foreach sits in in iP1. */
		sJump.nFree = 0;
		{
			GenBlock *pBlock = pGen->pCurrent;
			while( pBlock && (pBlock->iFlags & GEN_BLOCK_FUNC) == 0 ){
				if( (pBlock->iFlags & GEN_BLOCK_FOREACH) && pBlock->pUserData
				 && SXRET_OK == PH7_VmEmitInstr(pGen->pVm,PH7_OP_FOREACH_FREE,(sxi32)pBlock->nScopeId,
						(sxi32)pBlock->nLoopId,pBlock->pUserData,0) ){
					sJump.nFree++;
				}
				pBlock = pBlock->pParent;
			}
		}
		/* Emit the unconditional jump. Inside a DETACHED catch/finally body the target may
		 * lie in another bytecode array, which a plain OP_JMP cannot address; enclosing
		 * trys likewise need their finally run on the way out, which a plain jump would
		 * skip. Emit a structure-crossing jump whenever either is possible — the label is
		 * not known yet, so GenStateFixGoto picks the final opcode (and may downgrade it
		 * back to OP_JMP once the counts prove to cancel). */
		if( SXRET_OK == PH7_VmEmitInstr(pGen->pVm,
			sJump.nScopeId > 0 ? PH7_OP_CATCH_JMP : PH7_OP_JMP,0,0,0,&sJump.nInstrIdx) ){
			SySetPut(&pGen->aGoto,(const void *)&sJump);
		}
	}
	pGen->pIn++; /* Jump the label name */
	if( SySetUsed(&pGen->aTrivia) > 0 && PH7_GenAttrStrayAt(pGen,pGen->pIn,"\";\"",&rc) ){
		/* `goto a #[A] ;`: the group stands where the `;` was wanted */
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
	}
	/* php reads `goto LABEL ;` and nothing else: a stray token there is its parse
	 * error naming the token, where this said so in a sentence of its own. */
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_SEMI) == 0
	 && PH7_GenSyntaxError(&(*pGen),pGen->pIn,"\";\"") == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	/* Statement successfully compiled */
	return SXRET_OK;
}
/*
 * Point to the next PHP chunk that will be processed shortly.
 * Return SXRET_OK on success. Any other return value indicates
 * failure.
 */
static sxi32 GenStateNextChunk(ph7_gen_state *pGen)
{
	ph7_value *pRawObj; /* Raw chunk [i.e: HTML,XML...] */
	sxu32 nRawObj;
	sxu32 nRawLen = 0;
	sxu32 nObjIdx;
	if( pGen->pBlockCloser && pGen->pEnd == pGen->pBlockCloser ){
		/* Not the end of the chunk: the statement was cut at the `}` of the brace
		 * block around it (PH7_CompileBlock). Whatever wanted more names that brace,
		 * the token past the slice. */
		return SXERR_EOF;
	}
	/* Consume raw chunks verbatim without any processing until we get
	 * a PHP block.
	 */
Consume:
	nRawObj = nObjIdx = 0;
	while( pGen->pRawIn < pGen->pRawEnd && pGen->pRawIn->nType != PH7_TOKEN_PHP ){
		if( pGen->pRawIn->sData.nByte < 1 ){
			/* an empty run prints nothing, and costs no literal */
			pGen->pRawIn++;
			continue;
		}
		pRawObj = PH7_ReserveConstObj(pGen->pVm,&nObjIdx);
		if( pRawObj == 0 ){
			PH7_GenCompileError(pGen,E_ERROR,1,"Fatal, PH7 engine is running out of memory");
			return SXERR_ABORT;
		}
		/* Mark as constant and emit the load constant instruction -- the text
		 * shares the literal table, so a unit compiled again reserves nothing */
		PH7_MemObjInitFromString(pGen->pVm,pRawObj,&pGen->pRawIn->sData);
		nObjIdx = GenStateShareStrLiteral(pGen,nObjIdx);
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,nObjIdx,0,0);
		++nRawObj;
		nRawLen += pGen->pRawIn->sData.nByte;
		pGen->pRawIn++; /* Next chunk */
	}
	if( nRawObj > 0 ){
		/* Emit the consume instruction */
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_CONSUME,nRawObj,0,0,0);
		/* inline text is an echo statement to php, and ticks like one -- when
		 * there is text: an empty run between `?>` and `<?php` is no statement */
		if( nRawLen > 0 ){
			GenStateEmitTick(&(*pGen));
		}
	}
	if( pGen->pRawIn < pGen->pRawEnd ){
		SySet *pTokenSet = pGen->pTokenSet;
		PH7_GenCarryBraces(pGen);
		/* Reset the token set (and its trivia sidecar) */
		SySetReset(pTokenSet);
		SySetReset(&pGen->aTrivia);
		/* Tokenize input */
		PH7_TokenizePHP(SyStringData(&pGen->pRawIn->sData),SyStringLength(&pGen->pRawIn->sData),
			pGen->pRawIn->nLine,pTokenSet,&pGen->aTrivia);
		pGen->pTriviaSet = pTokenSet;
		/* Point to the fresh token stream */
		pGen->pIn  = (SyToken *)SySetBasePtr(pTokenSet);
		pGen->pEnd = &pGen->pIn[SySetUsed(pTokenSet)];
		/* Only the chunk that met the end of the FILE can leave a statement
		 * unterminated, and that is as true of a later block as of the first:
		 * `<?php if (1): ?>A<?php endif` wants its `;` in php. */
		pGen->bChunkAtEof = (sxi8)((SX_PTR_TO_INT(pGen->pRawIn->pUserData) & 1) == 0);
		pGen->bChunkLast = pGen->bChunkAtEof;
		pGen->nChunkCloseLine = PH7_GenChunkCloseLine(pGen->pRawIn);
		pGen->bInputDone = 0;
		{
			/* (a `{` this chunk leaves open across a `?>`: the chunks after it join
			 * its stream; the cursor steps past the last of them below) */
			SyToken *pChunk = pGen->pRawIn;
			pGen->pRawIn++;
			PH7_GenMergeOpenChunks(pGen,pTokenSet,pChunk);
			pGen->pRawIn--;
			pGen->pIn  = (SyToken *)SySetBasePtr(pTokenSet);
			pGen->pEnd = &pGen->pIn[SySetUsed(pTokenSet)];
		}
		if( pGen->bChunkAtEof && pGen->pEnd > pGen->pIn && (pGen->pEnd[-1].nType & PH7_TK_UNTERM)
		 && (pGen->pEnd[-1].nType & (PH7_TK_SSTR|PH7_TK_DSTR)) ){
			/* a quoted string the input ends inside, as PH7_CompilePHP marks one in
			 * a file's first chunk: its sentence once the parse reaches it */
			pGen->pUntermStr = &pGen->pEnd[-1];
		}else if( pGen->bChunkAtEof && pGen->pEnd > pGen->pIn && (pGen->pEnd[-1].nType & PH7_TK_UNTERM)
		 && (pGen->pEnd[-1].nType & PH7_TK_OTHER) ){
			/* a block comment it ends inside: no token, but a sentence for the
			 * parse that asks past the last one (PH7_CompilePHP) */
			pGen->nUntermComment = pGen->pEnd[-1].nLine;
			pGen->pEnd--;
			SySetTruncate(pTokenSet,(sxu32)(pGen->pEnd - pGen->pIn));
		}
		/* Advance the stream cursor */
		pGen->pRawIn++;
		{
			SyToken *pTok;
			for( pTok = pGen->pIn ; pTok < pGen->pEnd ; pTok++ ){
				if( pTok->nType & PH7_TK_OCB ){
					pGen->nBraceNet++;
				}else if( pTok->nType & PH7_TK_CCB ){
					pGen->nBraceNet--;
				}
			}
		}
		if( pGen->nBraceNet > 0 ){
			/* A `{` still open at the end of the file is what php reports there, as
			 * in the first chunk: stand the end-of-input questions down. */
			pGen->bChunkAtEof = 0;
		}
		if( pGen->pIn >= pGen->pEnd ){
			/* The chunk held no TOKENS. `<?php // note ?>` is a whole PHP block that
			 * produces none, and so is a block holding only a comment of any kind --
			 * the lexer emits the chunk (its bytes are not empty) and tokenizing it
			 * yields nothing. Handing that empty stream back reads as END OF INPUT to
			 * every caller, so the enclosing block ended there and the real `}` two
			 * lines later was "Unmatched". A php TEMPLATE writes exactly this shape --
			 * `<?php } else { ?>` … `<?php // why ?>` … `<?php } ?>` is symfony's
			 * error-handler view -- so take the NEXT chunk instead. The cursor has
			 * already advanced, so the loop always makes progress. */
			goto Consume;
		}
		/* TICKET 1433-011 */
		if( pGen->pIn < pGen->pEnd && ( pGen->pIn->nType & PH7_TK_EQUAL )
		 && (SX_PTR_TO_INT(pGen->pRawIn[-1].pUserData) & 2) ){
			/* (`<?=` only, as in the first chunk) */
			static const sxu32 nKeyID = PH7_TKWRD_ECHO;
			/* The block opens with an `echo` statement and goes on after it,
			 * exactly as in the first chunk: hand it to the statement loop. */
			pGen->pIn->nType = PH7_TK_KEYWORD;
			pGen->pIn->pUserData = SX_INT_TO_PTR(nKeyID);
			SyStringInitFromBuf(&pGen->pIn->sData,"echo",sizeof("echo")-1);
		}
	}else{
		/* No more chunks to process */
		pGen->pIn = pGen->pEnd;
		pGen->bInputDone = 1;
		return SXERR_EOF;
	}
	return SXRET_OK;
}
/*
 * A `{` the input never closed. php's scanner says so where the input ENDS --
 * past a trailing newline -- and names the line the brace was opened on only
 * when that is another line.
 */
static sxi32 GenStateUnclosedBrace(ph7_gen_state *pGen,sxu32 nOpenLine)
{
	if( pGen->nChunkEofLine > nOpenLine ){
		return PH7_GenCompileError(&(*pGen),E_PARSE,pGen->nChunkEofLine,"Unclosed '{' on line %u",nOpenLine);
	}
	return PH7_GenCompileError(&(*pGen),E_PARSE,nOpenLine,"Unclosed '{'");
}
/*
 * A statement head -- `if (`, `while (`, `switch (`, `for (`, `foreach (` --
 * whose `(` nothing closes. php has no sentence of its own for that: its scanner
 * and its parser go down the same tokens and the first to refuse speaks. The
 * PARSER refuses a `;` or a `{` that cannot continue what the head holds, and
 * names the token; the SCANNER refuses a closer that does not match the innermost
 * open bracket, and the end of the input while one is still open, and names the
 * BRACKET.
 *
 * So walk the tokens the way the scanner does, with its nesting stack, and stop
 * where either would. A `{` continues an expression only where a closure, a
 * match or an anonymous class owes its body, or behind `$`, `->` and `::`.
 *
 * What the parser was still waiting for is part of its sentence and depends on
 * the head: a `for` wants the `;` of its first two clauses and then its `)`, a
 * `foreach` target could still be dereferenced, an argument list or a subscript
 * wants its own closer, and a plain condition could be continued by too many
 * tokens for php to list any.
 */
#define PHL_HEAD_COND    0 /* one expression */
#define PHL_HEAD_FOR     1 /* three clauses, `;` between them */
#define PHL_HEAD_FOREACH 2 /* an expression, `as`, the targets */
#define PHL_HEAD_NEST    32
static int GenStateTokIsText(const SyToken *pTok,const char *zText,sxu32 nLen)
{
	return pTok->sData.nByte == nLen
	    && SyMemcmp((const void *)pTok->sData.zString,(const void *)zText,nLen) == 0;
}
/* Is pTok a symbol operator still owed the operand on its right -- any but a
 * list's comma, a bracket (a call's `(` and a subscript's `[` are operators
 * here too), an `&` (refused on its own) and a postfix `++`/`--` straight
 * after an operand? A word (`new`, `and`) is its own path's to judge. */
static int GenStateOperatorWantsOperand(const SyToken *pTok)
{
	if( (pTok->nType & PH7_TK_OP) == 0
	 || (pTok->nType & (PH7_TK_COMMA|PH7_TK_LPAREN|PH7_TK_RPAREN|PH7_TK_OSB|PH7_TK_CSB))
	 || pTok->sData.nByte == 0 || SyisAlpha(pTok->sData.zString[0]) || GenStateTokIsText(pTok,"&",1) ){
		return 0;
	}
	if( GenStateTokIsText(pTok,"++",2) || GenStateTokIsText(pTok,"--",2) ){
		return (pTok[-1].nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_NUM|PH7_TK_SSTR|PH7_TK_DSTR
			|PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) == 0;
	}
	return 1;
}
/*
 * Past a bracketed group at pT (`[`, `{` or `(`) to the token after its closer, or
 * pStop when it does not close before pStop.
 */
static SyToken * GenStateSkipGroup(SyToken *pT,SyToken *pStop)
{
	sxi32 iDepth = 0;
	for( ; pT < pStop ; pT++ ){
		if( pT->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
			iDepth++;
		}else if( pT->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			if( --iDepth == 0 ){
				return &pT[1];
			}
		}
	}
	return pStop;
}
/*
 * Past one `foreach` target at pT -- `&`, then a variable and its dereferences, a
 * `list(...)` or a `[...]` -- to the first token that goes on with none of it.
 * *pbList says the target was a `list(...)`, which php dereferences no further.
 * Answers 0 for a shape it does not walk.
 */
static SyToken * GenStateForeachTargetEnd(SyToken *pT,SyToken *pStop,int *pbList)
{
	*pbList = 0;
	if( pT < pStop && (pT->nType & PH7_TK_AMPER) ){
		pT++;
	}
	if( pT >= pStop ){
		return 0;
	}
	if( (pT->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pT->pUserData) == PH7_TKWRD_LIST ){
		if( pT + 1 >= pStop || (pT[1].nType & PH7_TK_LPAREN) == 0 ){
			return 0;
		}
		*pbList = 1;
		return GenStateSkipGroup(&pT[1],pStop);
	}
	if( pT->nType & PH7_TK_OSB ){
		pT = GenStateSkipGroup(pT,pStop);
	}else if( pT->nType & PH7_TK_DOLLAR ){
		while( pT < pStop && (pT->nType & PH7_TK_DOLLAR) ){
			pT++;
		}
		if( pT < pStop && (pT->nType & PH7_TK_OCB) ){
			pT = GenStateSkipGroup(pT,pStop);
		}else if( pT < pStop && (pT->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
			pT++;
		}else{
			return 0;
		}
	}else{
		return 0;
	}
	while( pT < pStop ){
		if( pT->nType & (PH7_TK_OSB|PH7_TK_OCB|PH7_TK_LPAREN) ){
			pT = GenStateSkipGroup(pT,pStop);
		}else if( GenStateTokIsText(pT,"->",2) || GenStateTokIsText(pT,"?->",3)
		 || GenStateTokIsText(pT,"::",2) ){
			pT++;
			while( pT < pStop && (pT->nType & PH7_TK_DOLLAR) ){
				pT++;
			}
			if( pT < pStop && (pT->nType & PH7_TK_OCB) ){
				pT = GenStateSkipGroup(pT,pStop);
			}else if( pT < pStop && (pT->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
				pT++;
			}else{
				return 0;
			}
		}else{
			break;
		}
	}
	return pT;
}
/* A construct's head holding nothing (`if ()`) is php's error at its `)`; one
 * holding only an attribute group (`if ( #[A] )`) wants a closure there. */
static sxi32 GenStateEmptyHeadError(ph7_gen_state *pGen,SyToken *pClose)
{
	sxi32 rc;
	if( PH7_GenOperandGroupRefused(pGen,pClose,&rc) ){
		return rc;
	}
	return PH7_GenSyntaxError(pGen,pClose,0);
}
static sxi32 GenStateUnclosedHead(ph7_gen_state *pGen,SyToken *pOpen,sxi32 iKind)
{
	struct { char c; sxu32 nLine; int bGroup; int bList; int bArrow; } aNest[PHL_HEAD_NEST];
	SyToken *pLimit = pGen->pEnd; /* Where the scanner's walk ends */
	SyToken *pStop;
	const char *zExpect = 0;
	sxi32 nNest = 1;   /* The head's own `(` */
	sxi32 nOwed = 0;   /* Bodies a closure, a match or a class has announced */
	sxi32 nSemi = 0;   /* `for` clauses closed so far */
	int bAs = 0;       /* A `foreach` has reached its targets */
	sxi32 rc;
	if( pGen->pTokenSet ){
		/* A function body is compiled in a slice that stops at its `}`, and that
		 * `}` is the closer php's scanner refuses. */
		SyToken *pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
		SyToken *pStreamEnd = &pBase[SySetUsed(pGen->pTokenSet)];
		if( pGen->pEnd >= pBase && pGen->pEnd <= pStreamEnd ){
			pLimit = pStreamEnd;
		}
	}
	aNest[0].c = '(';
	aNest[0].nLine = pOpen->nLine;
	aNest[0].bGroup = 0;
	aNest[0].bList = 0;
	aNest[0].bArrow = 0;
	for( pStop = &pOpen[1] ; pStop < pLimit ; pStop++ ){
		sxu32 nType = pStop->nType;
		char cOpen = 0,cClose = 0;
		if( nType & PH7_TK_KEYWORD ){
			sxi32 nKey = SX_PTR_TO_INT(pStop->pUserData);
			if( nKey == PH7_TKWRD_FUNCTION || nKey == PH7_TKWRD_MATCH
			 || (nKey == PH7_TKWRD_CLASS && !GenStateTokIsText(&pStop[-1],"::",2)) ){
				nOwed++;
			}else if( (nKey == PH7_TKWRD_FN || nKey == PH7_TKWRD_YIELD) && nNest <= PHL_HEAD_NEST ){
				aNest[nNest-1].bArrow = 1;   /* a `=>` of its own follows */
			}else if( nKey == PH7_TKWRD_AS ){
				sxi32 n;
				for( n = 1 ; n < nNest && n < PHL_HEAD_NEST && aNest[n].c != '{' ; n++ );
				if( nNest > 1 && n >= nNest ){
					/* Inside a bracket that is not a closure's body no `as` is
					 * the foreach's own: `foreach (([] as $v)`. Opening a call's
					 * argument it is a named argument's label, wanting its `:`
					 * (`foreach ($arr( as $k`); an `array(`'s element wants the
					 * `)`. */
					if( nNest <= PHL_HEAD_NEST && aNest[nNest-1].c == '(' && !aNest[nNest-1].bGroup
					 && (pStop[-1].nType & (PH7_TK_LPAREN|PH7_TK_COMMA)) ){
						if( aNest[nNest-1].bList ){
							return PH7_GenSyntaxError(&(*pGen),pStop,"\")\"");
						}
						if( &pStop[1] < pLimit && (pStop[1].nType & PH7_TK_COLON) == 0 ){
							return PH7_GenSyntaxError(&(*pGen),&pStop[1],"\":\"");
						}
					}
					break;
				}
				bAs = (nNest == 1);
			}
			continue;
		}
		if( (nType & PH7_TK_COMMA) && nNest > 1 && pStop > pGen->pIn
		 && (pStop[-1].nType & PH7_TK_OP) && GenStateOperatorWantsOperand(&pStop[-1]) ){
			/* A comma right after an operator still wanting its operand
			 * (`for (; ; $i ( ++ , $j -- ) {`): the parser's refusal there */
			return PH7_GenSyntaxError(&(*pGen),pStop,0);
		}
		if( (nType & PH7_TK_ARRAY_OP) && nNest > 1 && nNest <= PHL_HEAD_NEST
		 && aNest[nNest-1].c == '(' && aNest[nNest-1].bGroup && !aNest[nNest-1].bArrow ){
			/* A `=>` directly in a grouping paren no arrow function or yield
			 * owns (`foreach ($m as [ ( "k" => $v ]`): the parser's refusal */
			return PH7_GenSyntaxError(&(*pGen),pStop,0);
		}
		if( (nType & PH7_TK_COMMA) && nNest > 1 && nNest <= PHL_HEAD_NEST
		 && aNest[nNest-1].c == '(' && aNest[nNest-1].bGroup ){
			/* A comma directly in a grouping paren of the head (`for ($i = (0, 1;`):
			 * the parser's refusal, met before the head runs out */
			return PH7_GenSyntaxError(&(*pGen),pStop,0);
		}
		if( bAs && nNest == 1 && (nType & PH7_TK_COLON) && !GenStateTokIsText(pStop,"::",2) ){
			/* `foreach ($a as $v : endforeach;`: no target goes on with a `:`, and
			 * php's parser stops there, before the `;` this scan would reach */
			break;
		}
		if( bAs && nNest == 1 && (nType & PH7_TK_AMPER) && &pStop[1] < pLimit
		 && ( (pStop[-1].nType & PH7_TK_ARRAY_OP)
		   || ((pStop[-1].nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pStop[-1].pUserData) == PH7_TKWRD_AS) )
		 && PH7_ExprByRefOperandRefused(&pStop[1],pLimit) ){
			/* `foreach ($x as & function (`: the value's reference is a variable's,
			 * and php names a token that opens none */
			return PH7_GenSyntaxError(&(*pGen),&pStop[1],0);
		}
		if( (nType & PH7_TK_RPAREN) && pStop > &pOpen[1] && PH7_ExprEmptyGroupAt(pGen,&pStop[-1]) ){
			/* `for ( ; ; ( ) {`: a group holding nothing is php's error at its `)` */
			return PH7_GenSyntaxError(&(*pGen),pStop,0);
		}
		if( nType & PH7_TK_LPAREN ){
			cOpen = '(';
		}else if( nType & PH7_TK_OSB ){
			cOpen = '[';
		}else if( nType & PH7_TK_OCB ){
			if( nOwed > 0 ){
				nOwed--;
			}else if( !(pStop[-1].nType & PH7_TK_DOLLAR)
			 && !GenStateTokIsText(&pStop[-1],"->",2)
			 && !GenStateTokIsText(&pStop[-1],"?->",3)
			 && !GenStateTokIsText(&pStop[-1],"::",2) ){
				break;
			}else if( (pStop[-1].nType & PH7_TK_DOLLAR) == 0 && &pStop[-2] > pOpen
			 && ( (pStop[-2].nType & PH7_TK_NUM)
			   || ( (GenStateTokIsText(&pStop[-2],"++",2) || GenStateTokIsText(&pStop[-2],"--",2))
			     && !GenStateOperatorWantsOperand(&pStop[-2]) ) ) ){
				/* `$i++ -> {`: an increment's result (or a number) has no member,
				 * and php's parser stops on the `->` itself, wanting what the
				 * clause takes next */
				return PH7_GenSyntaxError(&(*pGen),&pStop[-1],nNest == 1 && iKind == PHL_HEAD_FOR
					? (nSemi < 2 ? "\";\"" : "\")\"") : 0);
			}
			cOpen = '{';
		}else if( nType & PH7_TK_RPAREN ){
			cClose = ')';
		}else if( nType & PH7_TK_CSB ){
			cClose = ']';
		}else if( nType & PH7_TK_CCB ){
			cClose = '}';
		}else if( nType & PH7_TK_SEMI ){
			if( nNest <= PHL_HEAD_NEST && aNest[nNest-1].c == '{' ){
				/* A statement of a closure's body */
				continue;
			}
			if( nNest == 1 && iKind == PHL_HEAD_FOR && nSemi < 2 ){
				nSemi++;
				continue;
			}
			break;
		}
		if( nNest > 1 && nNest <= PHL_HEAD_NEST && aNest[nNest-1].c != '{'
		 && (pStop[-1].nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_COMMA))
		 && (nType & (PH7_TK_OP|PH7_TK_EQUAL|PH7_TK_ARRAY_OP))
		 && (nType & (PH7_TK_COMMA|PH7_TK_LPAREN|PH7_TK_RPAREN|PH7_TK_OSB|PH7_TK_CSB|PH7_TK_AMPER)) == 0
		 && !PH7_ExprTokenOpensOperand(pStop) ){
			/* An operator with nothing on its left where an element or an argument
			 * opens (`for (f( =`, `while ([ = 1`): php's parser stops on it, wanting
			 * the list's closer -- a call's only after a comma, a group's never */
			const char *zWant = "\"]\"";
			if( aNest[nNest-1].c == '(' ){
				zWant = ( aNest[nNest-1].bList
				       || (!aNest[nNest-1].bGroup && (pStop[-1].nType & PH7_TK_COMMA)) ) ? "\")\"" : 0;
			}
			return PH7_GenSyntaxError(&(*pGen),pStop,zWant);
		}
		if( (cOpen == '(' || cOpen == '[')
		 && ( (pStop[-1].nType & PH7_TK_NUM)
		   || ( (GenStateTokIsText(&pStop[-1],"++",2) || GenStateTokIsText(&pStop[-1],"--",2))
		     && !GenStateOperatorWantsOperand(&pStop[-1]) ) ) ){
			/* The parser's refusal on the way: a number or an increment's result
			 * is no callee nor container (`for ($i = 0 (`, `if ($i++ [`), named
			 * with what the list around it wanted next -- a `for` clause its
			 * closer, a call's or a subscript's its own, a group nothing */
			const char *zWant = 0;
			if( nNest == 1 ){
				zWant = iKind == PHL_HEAD_FOR ? (nSemi < 2 ? "\";\"" : "\")\"") : 0;
			}else if( nNest <= PHL_HEAD_NEST && aNest[nNest-1].c == '[' ){
				zWant = "\"]\"";
			}else if( nNest <= PHL_HEAD_NEST && aNest[nNest-1].c == '(' && !aNest[nNest-1].bGroup ){
				zWant = "\")\"";
			}
			return PH7_GenSyntaxError(&(*pGen),pStop,zWant);
		}
		if( cOpen ){
			if( nNest < PHL_HEAD_NEST ){
				aNest[nNest].c = cOpen;
				aNest[nNest].nLine = pStop->nLine;
				/* a group: no callee (a name, a literal, a closer) before its `(` */
				aNest[nNest].bGroup = cOpen == '('
					&& ( (pStop[-1].nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_NUM|PH7_TK_SSTR|PH7_TK_DSTR
					                         |PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) == 0
					  || ((pStop[-1].nType & PH7_TK_OP) && (pStop[-1].nType & (PH7_TK_RPAREN|PH7_TK_CSB)) == 0
					     && (pStop[-1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0) );
				/* an `array(`/`list(` literal's own list */
				aNest[nNest].bArrow = 0;
				aNest[nNest].bList = cOpen == '(' && (pStop[-1].nType & PH7_TK_KEYWORD)
					&& ( SX_PTR_TO_INT(pStop[-1].pUserData) == PH7_TKWRD_ARRAY
					  || SX_PTR_TO_INT(pStop[-1].pUserData) == PH7_TKWRD_LIST );
			}
			nNest++;
		}else if( cClose ){
			char cTop = nNest <= PHL_HEAD_NEST ? aNest[nNest-1].c : 0;
			if( cClose != '}' && GenStateOperatorWantsOperand(&pStop[-1]) ){
				/* The parser's refusal on the way: an operator still owed its
				 * operand meets the closer (`$j(--)`, `f(1 +)`), which it names
				 * before the scanner ever finds the head unclosed. */
				return PH7_GenSyntaxError(&(*pGen),pStop,0);
			}
			if( cTop == 0 || (cTop == '(' && cClose == ')') || (cTop == '[' && cClose == ']')
			 || (cTop == '{' && cClose == '}') ){
				/* The head's own `(` is never popped: nothing closes it, which is
				 * what brought us here. */
				nNest--;
				continue;
			}
			/* php's scanner: the innermost bracket, the line it was opened on when
			 * that is another line, and the closer it met instead. */
			if( aNest[nNest-1].nLine != pStop->nLine ){
				return PH7_GenCompileError(&(*pGen),E_PARSE,pStop->nLine,
					"Unclosed '%c' on line %u does not match '%c'",cTop,aNest[nNest-1].nLine,cClose);
			}
			return PH7_GenCompileError(&(*pGen),E_PARSE,pStop->nLine,
				"Unclosed '%c' does not match '%c'",cTop,cClose);
		}
	}
	if( pStop >= pLimit && pGen->bChunkLast && iKind == PHL_HEAD_COND && &pOpen[1] < pLimit ){
		/* The input ended with the bracket open, and php's parser has read the
		 * condition up to there first: a token it could not take among them is
		 * its answer (`if (1 2` names the 2). Read the condition to find one;
		 * only a clean one leaves the end of the file to the scanner. */
		SyToken *pSaveIn = pGen->pIn,*pSaveEnd = pGen->pEnd;
		const char *zSaveCloser = pGen->zClauseCloser;
		sxu32 nErrBefore = pGen->nErr;
		pGen->pIn = &pOpen[1];
		pGen->pEnd = pLimit;
		pGen->zClauseCloser = 0;
		{
			/* The parser's half only: building the tree judges the syntax, and
			 * nothing is emitted, so no compile-time fatal of the condition's own
			 * can speak before php's parse error does. A comma at the condition's
			 * top level is a token no tree takes. */
			SySet sNode;
			ph7_expr_node *pRoot = 0;
			SyToken *pScan,*pComma = 0;
			int iDepth = 0;
			for( pScan = &pOpen[1] ; pScan < pLimit ; pScan++ ){
				if( pScan->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
					iDepth++;
				}else if( pScan->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
					iDepth--;
				}else if( iDepth == 0 && (pScan->nType & PH7_TK_COMMA) ){
					pComma = pScan;
					break;
				}
			}
			if( pComma ){
				rc = PH7_GenSyntaxError(&(*pGen),pComma,0);
			}else{
				SySetInit(&sNode,&pGen->pVm->sAllocator,sizeof(ph7_expr_node *));
				rc = PH7_ExprMakeTree(&(*pGen),&sNode,&pRoot);
				PH7_ExprFreeTree(&(*pGen),&sNode);
				SySetRelease(&sNode);
			}
		}
		pGen->zClauseCloser = zSaveCloser;
		pGen->pIn = pSaveIn;
		pGen->pEnd = pSaveEnd;
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		if( pGen->nErr != nErrBefore ){
			return SXRET_OK;
		}
	}
	if( pStop >= pLimit && pGen->bChunkLast ){
		/* The input ended with the bracket open. */
		char cTop = nNest <= PHL_HEAD_NEST ? aNest[nNest-1].c : '(';
		sxu32 nOpenLine = nNest <= PHL_HEAD_NEST ? aNest[nNest-1].nLine : pOpen->nLine;
		if( pGen->nChunkEofLine > nOpenLine ){
			return PH7_GenCompileError(&(*pGen),E_PARSE,pGen->nChunkEofLine,
				"Unclosed '%c' on line %u",cTop,nOpenLine);
		}
		return PH7_GenCompileError(&(*pGen),E_PARSE,nOpenLine,"Unclosed '%c'",cTop);
	}
	/* The parser's refusal. What it was waiting for: */
	if( nNest > 1 ){
		if( nNest <= PHL_HEAD_NEST && pStop[-1].nType
		     & (PH7_TK_INTEGER|PH7_TK_REAL|PH7_TK_SSTR|PH7_TK_DSTR|PH7_TK_ID|PH7_TK_RPAREN|PH7_TK_CSB) ){
			/* An operand is complete inside an argument list or a subscript. */
			SyToken *pInner = pStop;
			sxi32 nBack = 0;
			while( pInner > pOpen ){
				pInner--;
				if( pInner->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
					nBack++;
				}else if( pInner->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
					if( nBack == 0 ){
						break;
					}
					nBack--;
				}
			}
			if( pInner > pOpen && (pInner->nType & PH7_TK_OSB)
			 && (pInner[-1].nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_RPAREN|PH7_TK_CSB)) ){
				zExpect = "\"]\"";
			}else if( pInner > pOpen && (pInner->nType & PH7_TK_LPAREN)
			 && (pInner[-1].nType & (PH7_TK_ID|PH7_TK_RPAREN|PH7_TK_CSB))
			 && !(pInner[-1].nType & PH7_TK_KEYWORD) ){
				zExpect = "\")\"";
			}
		}
	}else if( iKind == PHL_HEAD_FOR ){
		zExpect = nSemi < 2 ? "\";\"" : "\")\"";
		if( nNest == 1 ){
			/* php's parser was reading one expression of a clause when it met
			 * pStop: a token that expression cannot take is its answer first
			 * (`$i++ = {` names the `=`), and one still owed after a comma is
			 * pStop wanting nothing */
			SyToken *pSeg = pStop;
			sxi32 iDepth = 0;
			while( pSeg > &pOpen[1] ){
				SyToken *pPrev = &pSeg[-1];
				if( pPrev->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
					iDepth++;
				}else if( pPrev->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
					iDepth--;
				}else if( iDepth == 0 && (pPrev->nType & (PH7_TK_SEMI|PH7_TK_COMMA)) ){
					break;
				}
				pSeg--;
			}
			if( pSeg == pStop ){
				if( pSeg > &pOpen[1] && (pSeg[-1].nType & PH7_TK_COMMA) ){
					return PH7_GenSyntaxError(&(*pGen),pStop,0);
				}
			}else{
				rc = PH7_GenProbeExprSyntax(&(*pGen),pSeg,pStop,zExpect);
				if( rc != SXRET_OK ){
					return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
				}
			}
		}
	}else if( iKind == PHL_HEAD_FOREACH ){
		if( bAs ){
			/* A token after a target that goes on with none of it (`as $v X {`,
			 * `as $k => $v 1 {`): php's parser stops on it, wanting a dereference
			 * (or, after a `list(...)`, what a list is followed by) */
			SyToken *pAs = &pOpen[1];
			sxi32 iDepth = 0;
			for( ; pAs < pStop ; pAs++ ){
				if( pAs->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
					iDepth++;
				}else if( pAs->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
					iDepth--;
				}else if( iDepth == 0 && (pAs->nType & PH7_TK_KEYWORD)
				 && SX_PTR_TO_INT(pAs->pUserData) == PH7_TKWRD_AS ){
					break;
				}
			}
			if( pAs < pStop ){
				int bList;
				int bKeyed = 0;
				SyToken *pEndT = GenStateForeachTargetEnd(&pAs[1],pStop,&bList);
				if( pEndT && pEndT < pStop && (pEndT->nType & PH7_TK_ARRAY_OP) ){
					bKeyed = 1;
					pEndT = GenStateForeachTargetEnd(&pEndT[1],pStop,&bList);
				}
				if( pEndT && pEndT < pStop && (pEndT->nType & PH7_TK_RPAREN) == 0 ){
					/* (a second `=>` after a key and its value wants the `)`) */
					return PH7_GenSyntaxError(&(*pGen),pEndT,
						bList ? (bKeyed ? "\")\"" : "\"=>\" or \")\"")
						: (bKeyed && (pEndT->nType & PH7_TK_ARRAY_OP)) ? "\")\""
						: "\"->\" or \"?->\" or \"[\"");
				}
			}
		}
		if( bAs && !(pStop[-1].nType & PH7_TK_ARRAY_OP)
		 && !((pStop[-1].nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pStop[-1].pUserData) == PH7_TKWRD_AS) ){
			zExpect = "\"->\" or \"?->\" or \"[\"";
			{
				/* An operator after the target (`as $v ? {`, `as $k => $v + 1 {`):
				 * php's parser stops on the first one, wanting a dereference */
				SyToken *pT = &pStop[-1];
				sxi32 iDepth = 0;
				for( ; pT > pOpen ; pT-- ){
					if( pT->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
						iDepth++;
					}else if( pT->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
						iDepth--;
					}else if( iDepth == 0 && ( (pT->nType & PH7_TK_ARRAY_OP)
					 || ((pT->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pT->pUserData) == PH7_TKWRD_AS) ) ){
						break;
					}
				}
				const char *zOpWant = zExpect;
				int bAfterAs = (pT->nType & PH7_TK_KEYWORD) != 0;
				pT++;
				if( pT < pStop && (pT->nType & PH7_TK_AMPER) ){
					pT++;   /* a by-reference target's `&` */
				}
				if( pT < pStop && (pT->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pT->pUserData) == PH7_TKWRD_LIST ){
					/* a `list(...)` target dereferences nothing: a key's `=>`, or the `)` */
					zOpWant = bAfterAs ? "\"=>\" or \")\"" : "\")\"";
				}
				for( iDepth = 0 ; pT < pStop ; pT++ ){
					if( pT->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
						iDepth++;
					}else if( pT->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
						iDepth--;
					}else if( iDepth == 0 && (pT->nType & (PH7_TK_OP|PH7_TK_EQUAL|PH7_TK_AMPER))
					 && (pT->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0
					 && !GenStateTokIsText(pT,"->",2) && !GenStateTokIsText(pT,"?->",3)
					 && !GenStateTokIsText(pT,"::",2) ){
						return PH7_GenSyntaxError(&(*pGen),pT,zOpWant);
					}
				}
			}
			if( pStop[-1].nType & PH7_TK_RPAREN ){
				/* A `list(...)` target is no variable to dereference: it wants the
				 * `=>` a key takes, or the head's `)` -- only that after a `=>` */
				SyToken *pBack = &pStop[-1];
				sxi32 iDepth = 0;
				for( ; pBack > pOpen ; pBack-- ){
					if( pBack->nType & PH7_TK_RPAREN ){
						iDepth++;
					}else if( (pBack->nType & PH7_TK_LPAREN) && --iDepth == 0 ){
						break;
					}
				}
				if( pBack > pOpen && (pBack->nType & PH7_TK_LPAREN)
				 && ( (pBack[-1].nType & PH7_TK_ARRAY_OP)
				   || ((pBack[-1].nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pBack[-1].pUserData) == PH7_TKWRD_AS) ) ){
					/* the target is a bare group, whose inside php reads first, as an
					 * expression (`as ( & $v ) {` is its error at the `&`) */
					if( &pBack[1] == &pStop[-1] ){
						return PH7_GenSyntaxError(&(*pGen),&pStop[-1],0);
					}
					rc = PH7_GenProbeExprSyntax(&(*pGen),&pBack[1],&pStop[-1],0);
					if( rc != SXRET_OK ){
						return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
					}
				}
				if( pBack > pOpen && (pBack[-1].nType & PH7_TK_KEYWORD)
				 && SX_PTR_TO_INT(pBack[-1].pUserData) == PH7_TKWRD_LIST ){
					SyToken *pScan;
					int bArrow = 0;
					iDepth = 0;
					for( pScan = &pBack[-2] ; pScan > pOpen ; pScan-- ){
						if( pScan->nType & (PH7_TK_RPAREN|PH7_TK_CSB) ){
							iDepth++;
						}else if( pScan->nType & (PH7_TK_LPAREN|PH7_TK_OSB) ){
							iDepth--;
						}else if( iDepth == 0 && (pScan->nType & PH7_TK_ARRAY_OP) ){
							bArrow = 1;
							break;
						}else if( iDepth == 0 && (pScan->nType & PH7_TK_KEYWORD)
						 && SX_PTR_TO_INT(pScan->pUserData) == PH7_TKWRD_AS ){
							break;
						}
					}
					zExpect = bArrow ? "\")\"" : "\"=>\" or \")\"";
				}
			}
		}
	}else if( pStop <= pGen->pEnd ){
		/* A condition is one expression, and whatever is wrong INSIDE it the parser
		 * met first: `if (1 2 {` names the 2. */
		SyToken *pTmp = pGen->pEnd;
		pGen->pIn = &pOpen[1];
		pGen->pEnd = pStop;
		rc = PH7_CompileExpr(&(*pGen),0,0);
		if( rc != SXERR_ABORT && pGen->pIn < pStop ){
			rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,0);
		}
		pGen->pEnd = pTmp;
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
	}
	if( pStop >= pLimit ){
		/* The block was closed by a `?>`, which is php's `;` -- one a `for` still
		 * owed takes it, and what php then refuses is the text behind the tag. */
		if( zExpect && !(iKind == PHL_HEAD_FOR && nNest == 1 && nSemi < 2) ){
			return PH7_GenCompileError(&(*pGen),E_PARSE,pStop[-1].nLine,
				"syntax error, unexpected token \";\", expecting %s",zExpect);
		}
		return PH7_GenCompileError(&(*pGen),E_PARSE,pStop[-1].nLine,
			"syntax error, unexpected token \";\"");
	}
	return PH7_GenSyntaxError(&(*pGen),pStop,zExpect);
}
/*
 * php's grammar closes an alternative-syntax body with the `end*` keyword AND a
 * `;` -- `endwhile echo 2;` is `unexpected token "echo", expecting ";"` there.
 * A closing tag counts as the `;`, and a chunk that stops right after the keyword
 * stopped at one or at the end of the file, which the statement loop reports.
 */
static sxi32 GenStateEndKeywordSemi(ph7_gen_state *pGen)
{
	sxi32 rc;
	if( pGen->pIn < pGen->pEnd && SySetUsed(&pGen->aTrivia) > 0 && PH7_GenAttrStrayAt(pGen,pGen->pIn,"\";\"",&rc) ){
		return rc;   /* `endwhile #[A] ;`: the group stands where the `;` was wanted */
	}
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_SEMI) ){
		return SXRET_OK;
	}
	if( pGen->pIn->nType & (PH7_TK_RPAREN|PH7_TK_CSB) ){
		/* Never matched here -- the body sits in a `{` or at the top -- so php's
		 * scanner refuses it first, and the expression compiler says so. */
		return SXRET_OK;
	}
	if( pGen->pIn->nType & PH7_TK_CCB ){
		/* Likewise a `}` with no `{` open around it. */
		SyToken *pTok = pGen->pIn;
		SyToken *pStreamEnd = &((SyToken *)SySetBasePtr(pGen->pTokenSet))[SySetUsed(pGen->pTokenSet)];
		sxi32 nOpen = pGen->nBraceNet;
		for( ; pTok < pStreamEnd ; pTok++ ){
			if( pTok->nType & PH7_TK_OCB ){
				nOpen--;
			}else if( pTok->nType & PH7_TK_CCB ){
				nOpen++;
			}
		}
		if( nOpen <= 0 ){
			return SXRET_OK;
		}
	}
	return PH7_GenSyntaxError(&(*pGen),pGen->pIn,"\";\"");
}
/*
 * Compile a PHP block.
 * A block is simply one or more PHP statements and expressions to compile
 * optionally delimited by braces {}.
 * Return SXRET_OK on success. Any other return value indicates failure
 * and this function takes care of generating the appropriate error
 * message.
 */
/*
 * The `}` closing the brace block a statement starting at pIn stands in, when the
 * statement runs into it with no `;` at its own level first; 0 otherwise (a `;`
 * comes first, or a `)`/`]` the statement did not open, which its own compile
 * names). Bracket kinds are not matched here: a crossed pair is the scanner's
 * refusal, reported where the statement meets it.
 */
static SyToken * GenStateBlockCloserOf(SyToken *pIn,SyToken *pEnd)
{
	sxi32 nDepth = 0;
	for( ; pIn < pEnd ; pIn++ ){
		if( pIn->nType & (PH7_TK_OCB|PH7_TK_LPAREN|PH7_TK_OSB) ){
			nDepth++;
		}else if( pIn->nType & (PH7_TK_CCB|PH7_TK_RPAREN|PH7_TK_CSB) ){
			if( nDepth == 0 ){
				return (pIn->nType & PH7_TK_CCB) ? pIn : 0;
			}
			nDepth--;
		}else if( nDepth == 0 && (pIn->nType & PH7_TK_SEMI) ){
			return 0;
		}
	}
	return 0;
}
PH7_PRIVATE sxi32 PH7_CompileBlock(
	ph7_gen_state *pGen, /* Code generator state */
	sxi32 nKeywordEnd    /* EOF-keyword [i.e: endif;endfor;...]. 0 (zero) otherwise */
	)
{
	sxi32 rc;
	sxu32 nLine;
	sxi32 iTopList = pGen->bTopListNext ? GEN_BLOCK_TOPLIST : 0;
	pGen->bTopListNext = 0;
	if( pGen->pIn->nType & PH7_TK_OCB /* '{' */ ){
		if( SySetUsed(&pGen->aTrivia) > 0 && PH7_GenAttrKeyedTo(pGen,pGen->pIn) ){
			/* `else #[A] {`: a body's groups may only open a closure, and php
			 * names the brace wanting one */
			rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,"\"function\" or \"fn\" or \"static\" or \"#[\"");
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		nLine = pGen->pIn->nLine;
		rc = GenStateEnterBlock(&(*pGen),GEN_BLOCK_STD|iTopList,PH7_VmInstrLength(pGen->pVm),0,0);
		if( rc != SXRET_OK ){
			return SXERR_ABORT;
		}
		pGen->pIn++;
		/* Compile until we hit the closing braces '}' */
		for(;;){
			if( pGen->pIn >= pGen->pEnd ){
				rc = GenStateNextChunk(&(*pGen));
				if (rc == SXERR_ABORT ){
			 	   return SXERR_ABORT;
				}
				if( rc == SXERR_EOF ){
					/* No more token to process: the block was never closed. */
					GenStateUnclosedBrace(&(*pGen),nLine);
					break;
				}
			}
			if( pGen->pIn->nType & PH7_TK_CCB/*'}'*/ ){
				/* Closing braces found,break immediately*/
				if( PH7_GenAttrKeyedTo(pGen,pGen->pIn) ){
					/* `{ #[A] }`: an attribute group nothing follows, which php's
					 * parser refuses at the brace */
					rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,0);
					if( rc == SXERR_ABORT ){
						return SXERR_ABORT;
					}
				}
				pGen->pIn++;
				break;
			}
			/* Compile a single statement, cut at this block's `}` when it reaches it
			 * with no `;` of its own: the statement ends there for every handler,
			 * and the missing `;` is named at the brace (GenStateCompileChunk). */
			{
				SyToken *pCloser = GenStateBlockCloserOf(pGen->pIn,pGen->pEnd);
				SyToken *pSaveEnd = pGen->pEnd;
				SyToken *pSaveCloser = pGen->pBlockCloser;
				if( pCloser ){
					pGen->pEnd = pCloser;
					pGen->pBlockCloser = pCloser;
				}
				rc = GenStateCompileChunk(&(*pGen),PH7_COMPILE_SINGLE_STMT);
				if( pCloser && pGen->pEnd == pCloser ){
					pGen->pEnd = pSaveEnd;
				}
				pGen->pBlockCloser = pSaveCloser;
			}
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
		}
		GenStateLeaveBlock(&(*pGen),0);
	}else if( (pGen->pIn->nType & PH7_TK_COLON /* ':' */) && nKeywordEnd > 0 ){
		/* An if/elseif body may still be followed by either branch, an else
		 * body only by its `endif` -- php's parser names the three words for the
		 * first and nothing for the second. The token before the ':' says which. */
		int bIfBody = nKeywordEnd == PH7_TKWRD_ENDIF
			&& !((pGen->pIn[-1].nType & PH7_TK_KEYWORD)
				&& SX_PTR_TO_INT(pGen->pIn[-1].pUserData) == PH7_TKWRD_ELSE);
		pGen->pIn++;
		rc = GenStateEnterBlock(&(*pGen),GEN_BLOCK_STD,PH7_VmInstrLength(pGen->pVm),0,0);
		if( rc != SXRET_OK ){
			return SXERR_ABORT;
		}
		if( bIfBody ){
			pGen->pCurrent->zInnerTail = "\"elseif\" or \"else\" or \"endif\"";
		}
		/* Compile until we hit the EOF-keyword [i.e: endif;endfor;...] */
		for(;;){
			if( pGen->pIn >= pGen->pEnd ){
				rc = GenStateNextChunk(&(*pGen));
				if (rc == SXERR_ABORT ){
			 	   return SXERR_ABORT;
				}
				if( rc == SXERR_EOF || pGen->pIn >= pGen->pEnd ){
					/* No more token to process */
					if( rc == SXERR_EOF && pGen->nBraceNet <= 0 ){
						/* The input ended inside the body: php's parse error, naming
						 * what an if/elseif body wanted. A `{` still open around it is
						 * its scanner's refusal instead, which that block reports. */
						rc = PH7_GenSyntaxError(&(*pGen),0,pGen->pCurrent->zInnerTail);
						if( rc == SXERR_ABORT ){
							return SXERR_ABORT;
						}
					}
					break;
				}
			}
			if( pGen->pIn->nType & PH7_TK_KEYWORD ){
				sxi32 nKwrd;
				/* Keyword found */
				nKwrd = SX_PTR_TO_INT(pGen->pIn->pUserData);
				if( (nKwrd == nKeywordEnd || (nKeywordEnd == PH7_TKWRD_ENDIF && (nKwrd == PH7_TKWRD_ELSE || nKwrd == PH7_TKWRD_ELIF)))
				 && PH7_GenAttrKeyedTo(pGen,pGen->pIn) ){
					/* `: #[A] endforeach`: a group opens a declaration, which the word
					 * is not -- php's parser names it, listing nothing */
					rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,0);
					if( rc == SXERR_ABORT ){
						return SXERR_ABORT;
					}
					break;
				}
				if( nKeywordEnd == PH7_TKWRD_ENDIF && !bIfBody && (nKwrd == PH7_TKWRD_ELSE || nKwrd == PH7_TKWRD_ELIF) ){
					/* An else body is closed by its `endif` alone (`else: else:`):
					 * php's parser names the word, listing nothing */
					rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,0);
					if( rc == SXERR_ABORT ){
						return SXERR_ABORT;
					}
					break;
				}
				if( nKwrd == nKeywordEnd ||
					(nKeywordEnd == PH7_TKWRD_ENDIF && (nKwrd == PH7_TKWRD_ELSE || nKwrd == PH7_TKWRD_ELIF)) ){
						/* Delimiter keyword found,break */
						if( nKwrd != PH7_TKWRD_ELSE && nKwrd != PH7_TKWRD_ELIF ){
							pGen->pIn++; /*  endif;endswitch... */
							if( GenStateEndKeywordSemi(&(*pGen)) == SXERR_ABORT ){
								return SXERR_ABORT;
							}
						}
						break;
				}
			}
			/* Compile a single statement */
			rc = GenStateCompileChunk(&(*pGen),PH7_COMPILE_SINGLE_STMT);
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
		}
		GenStateLeaveBlock(&(*pGen),0);
	}else{
		/* Compile a single statement: php's `statement`, which takes no
		 * declaration -- GenStateRefuseHeadWord asks. */
		rc = GenStateCompileChunk(&(*pGen),PH7_COMPILE_SINGLE_STMT|PH7_COMPILE_BARE_BODY);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
	}
	/* A `;` after the body is an empty statement of the enclosing list, not part
	 * of the body: it ends an `if` (php refuses the `else` after
	 * `if ($x) {} ;`), so it is left there. */
	return SXRET_OK;
}
/*
 * Compile the gentle 'while' statement.
 * According to the PHP language reference
 *  while loops are the simplest type of loop in PHP.They behave just like their C counterparts.
 *  The basic form of a while statement is:
 *  while (expr)
 *   statement
 *  The meaning of a while statement is simple. It tells PHP to execute the nested statement(s)
 *  repeatedly, as long as the while expression evaluates to TRUE. The value of the expression
 *  is checked each time at the beginning of the loop, so even if this value changes during
 *  the execution of the nested statement(s), execution will not stop until the end of the iteration
 *  (each time PHP runs the statements in the loop is one iteration). Sometimes, if the while
 *  expression evaluates to FALSE from the very beginning, the nested statement(s) won't even be run once.
 *  Like with the if statement, you can group multiple statements within the same while loop by surrounding
 *  a group of statements with curly braces, or by using the alternate syntax:
 *  while (expr):
 *    statement
 *   endwhile;
 */
PH7_PRIVATE sxi32 PH7_CompileWhile(ph7_gen_state *pGen)
{
	GenBlock *pWhileBlock = 0;
	SyToken *pTmp,*pEnd = 0;
	sxu32 nFalseJump;
	sxu32 nCvCond,nCvBody; /* the names the condition noted (PH7_GenCvDefer) */
	sxi32 rc;
	/* Jump the 'while' keyword */
	pGen->pIn++;
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_LPAREN) == 0 ){
		/* php's parse error names the token it found instead */
		rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn < pGen->pEnd ? pGen->pIn : 0,"\"(\"");
		if( rc == SXERR_ABORT ){
			/* Error count limit reached,abort immediately */
			return SXERR_ABORT;
		}
		goto Synchronize;
	}
	/* Jump the left parenthesis '(' */
	pGen->pIn++;
	/* Delimit the condition */
	PH7_DelimitNestedTokens(pGen->pIn,pGen->pEnd,PH7_TK_LPAREN /* '(' */,PH7_TK_RPAREN /* ')' */,&pEnd);
	if( pEnd >= pGen->pEnd ){
		rc = GenStateUnclosedHead(&(*pGen),&pGen->pIn[-1],PHL_HEAD_COND);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		goto Synchronize;
	}
	/* Create the loop block */
	rc = GenStateEnterBlock(&(*pGen),GEN_BLOCK_LOOP,PH7_VmInstrLength(pGen->pVm),0,&pWhileBlock);
	if( rc != SXRET_OK ){
		return SXERR_ABORT;
	}
	if( pGen->pIn == pEnd ){
		/* Empty condition. php reports the token that actually stopped it -- for
		 * `while ()` that is the ')' -- not a hand-written "expected expression". */
		rc = GenStateEmptyHeadError(pGen,pGen->pIn < pGen->pEnd ? pGen->pIn : 0);
		if( rc == SXERR_ABORT ){
			/* Error count limit reached,abort immediately */
			return SXERR_ABORT;
		}
	}
	/* Swap token streams */
	pTmp = pGen->pEnd;
	pGen->pEnd = pEnd;
	/* Compile the expression */
	nCvCond = PH7_GenCvMark(pGen);
	rc = PH7_CompileExpr(&(*pGen),EXPR_FLAG_RDONLY_LOAD,0);
	nCvBody = PH7_GenCvMark(pGen);
	if( rc == SXERR_ABORT ){
		/* Expression handler request an operation abort [i.e: Out-of-memory] */
		return SXERR_ABORT;
	}
	/* Update token stream */
	while(pGen->pIn < pEnd ){
		rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,0);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		pGen->pIn++;
	}
	/* Synchronize pointers */
	pGen->pIn  = &pEnd[1];
	pGen->pEnd = pTmp;
	/* Emit the false jump */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_JZ,0,0,0,&nFalseJump);
	/* Save the instruction index so we can fix it later when the jump destination is resolved */
	GenStateNewJumpFixup(pWhileBlock,PH7_OP_JZ,nFalseJump);
	/* Compile the loop body */
	rc = PH7_CompileBlock(&(*pGen),PH7_TKWRD_ENDWHILE);
	if( rc == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	/* php compiles the condition after the body: its new names come second. */
	PH7_GenCvDefer(pGen,nCvCond,nCvBody,pGen->pIn[-1].nLine);
	/* Emit the unconditional jump to the start of the loop */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_JMP,0,pWhileBlock->nFirstInstr,0,0);
	/* Fix all jumps now the destination is resolved */
	GenStateFixJumps(pWhileBlock,-1,PH7_VmInstrLength(pGen->pVm));
	/* Release the loop block */
	GenStateLeaveBlock(pGen,0);
	/* Statement successfully compiled */
	return SXRET_OK;
Synchronize:
	/* Synchronize with the first semi-colon ';' so we can avoid
	 * compiling this erroneous block.
	 */
	while( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & (PH7_TK_SEMI|PH7_TK_OCB)) == 0 ){
		pGen->pIn++;
	}
	return SXRET_OK;
}
/*
 * Compile the ugly do..while() statement.
 * According to the PHP language reference
 *  do-while loops are very similar to while loops, except the truth expression is checked
 *  at the end of each iteration instead of in the beginning. The main difference from regular
 *  while loops is that the first iteration of a do-while loop is guaranteed to run
 *  (the truth expression is only checked at the end of the iteration), whereas it may not
 *  necessarily run with a regular while loop (the truth expression is checked at the beginning
 *  of each iteration, if it evaluates to FALSE right from the beginning, the loop execution
 *  would end immediately).
 *  There is just one syntax for do-while loops:
 *  <?php
 *  $i = 0;
 *  do {
 *   echo $i;
 *  } while ($i > 0);
 * ?>
 */
PH7_PRIVATE sxi32 PH7_CompileDoWhile(ph7_gen_state *pGen)
{
	SyToken *pTmp,*pEnd = 0;
	GenBlock *pDoBlock = 0;
	int bBraced;
	sxi32 rc;
	/* Jump the 'do' keyword */
	pGen->pIn++;
	if( pGen->pIn >= pGen->pEnd && pGen->bChunkAtEof && pGen->pTokenSet
	 && pGen->pIn >= &((SyToken *)SySetBasePtr(pGen->pTokenSet))[SySetUsed(pGen->pTokenSet)] ){
		/* The input ends at `do`: php's parser wanted a body, and names nothing. */
		return PH7_GenSyntaxError(&(*pGen),0,0) == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
	}
	bBraced = pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_OCB);
	/* Create the loop block */
	rc = GenStateEnterBlock(&(*pGen),GEN_BLOCK_LOOP,PH7_VmInstrLength(pGen->pVm),0,&pDoBlock);
	if( rc != SXRET_OK ){
		return SXERR_ABORT;
	}
	/* Deffer 'continue;' jumps until we compile the block */
	pDoBlock->bPostContinue = TRUE;
	rc = PH7_CompileBlock(&(*pGen),0);
	if( rc == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	if( pGen->pIn < pGen->pEnd && SySetUsed(&pGen->aTrivia) > 0 && PH7_GenAttrStrayAt(pGen,pGen->pIn,"\"while\"",&rc) ){
		/* `do {} #[A] while`: the group stands where the `while` was wanted */
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		goto Synchronize;
	}
	if( pGen->pIn >= pGen->pEnd || pGen->pIn->nType != PH7_TK_KEYWORD ||
		SX_PTR_TO_INT(pGen->pIn->pUserData) != PH7_TKWRD_WHILE ){
			/* Missing 'while' statement */
			/* php: `do {} ;` names the ';', while `do {}` at EOF is "unexpected end of
			 * file". The do-block's own slice stops before its terminator, so look at
			 * the whole CHUNK stream: a token still there is the one php names; nothing
			 * left means end of file (NULL). */
			{
				SyToken *pBad = pGen->pIn < pGen->pEnd ? pGen->pIn : 0;
				if( pBad == 0 && pGen->pTokenSet ){
					/* The do-block consumed its terminator, so the token php names is
					 * the one just behind the cursor -- but only when it is a real
					 * terminator (`do {} ;` -> the ';'). If the block simply ended on
					 * its '}' with nothing after it, php reports end of file. */
					SyToken *pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
					/* An UNBRACED body's own `;` ended it (`do ;`, `do f();`): php
					 * met the end of file after it. */
					if( bBraced && pGen->pIn > pBase && (pGen->pIn[-1].nType & PH7_TK_SEMI) ){
						pBad = &pGen->pIn[-1];
					}
				}
				rc = PH7_GenSyntaxError(pGen,pBad,"\"while\"");
			}
			if( rc == SXERR_ABORT ){
				/* Error count limit reached,abort immediately */
				return SXERR_ABORT;
			}
			goto Synchronize;
	}
	/* Jump the 'while' keyword */
	pGen->pIn++;
	if( pGen->pIn < pGen->pEnd && SySetUsed(&pGen->aTrivia) > 0 && PH7_GenAttrStrayAt(pGen,pGen->pIn,"\"(\"",&rc) ){
		/* `while #[A] (` closing a do: the condition's `(` was wanted there */
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		goto Synchronize;
	}
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_LPAREN) == 0 ){
		/* php's parse error names the token it found instead */
		rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn < pGen->pEnd ? pGen->pIn : 0,"\"(\"");
		if( rc == SXERR_ABORT ){
			/* Error count limit reached,abort immediately */
			return SXERR_ABORT;
		}
		goto Synchronize;
	}
	/* Jump the left parenthesis '(' */
	pGen->pIn++;
	/* Delimit the condition */
	PH7_DelimitNestedTokens(pGen->pIn,pGen->pEnd,PH7_TK_LPAREN /* '(' */,PH7_TK_RPAREN /* ')' */,&pEnd);
	if( pEnd >= pGen->pEnd ){
		rc = GenStateUnclosedHead(&(*pGen),&pGen->pIn[-1],PHL_HEAD_COND);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		goto Synchronize;
	}
	if( pGen->pIn == pEnd ){
		/* Empty condition. php reports the token that actually stopped it -- for
		 * `while ()` that is the ')' -- not a hand-written "expected expression". */
		rc = GenStateEmptyHeadError(pGen,pGen->pIn < pGen->pEnd ? pGen->pIn : 0);
		if( rc == SXERR_ABORT ){
			/* Error count limit reached,abort immediately */
			return SXERR_ABORT;
		}
		goto Synchronize;
	}
	/* Fix post-continue jumps now the jump destination is resolved */
	if( SySetUsed(&pDoBlock->aPostContFix) > 0 ){
		JumpFixup *aPost;
		VmInstr *pInstr;
		sxu32 nJumpDest;
		sxu32 n;
		aPost = (JumpFixup *)SySetBasePtr(&pDoBlock->aPostContFix);
		nJumpDest = PH7_VmInstrLength(pGen->pVm);
		for( n = 0 ; n < SySetUsed(&pDoBlock->aPostContFix) ; ++n ){
			pInstr = GenStateFixupInstr(&aPost[n]);
			if( pInstr ){
				/* Fix */
				pInstr->iP2 = nJumpDest;
			}
		}
	}
	/* Swap token streams */
	pTmp = pGen->pEnd;
	pGen->pEnd = pEnd;
	/* Compile the expression */
	rc = PH7_CompileExpr(&(*pGen),EXPR_FLAG_RDONLY_LOAD,0);
	if( rc == SXERR_ABORT ){
		/* Expression handler request an operation abort [i.e: Out-of-memory] */
		return SXERR_ABORT;
	}
	/* Update token stream */
	while(pGen->pIn < pEnd ){
		rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,0);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		pGen->pIn++;
	}
	pGen->pIn  = &pEnd[1];
	pGen->pEnd = pTmp;
	/* php reads `do ... while (cond) ;` and nothing else: a stray token there is its
	 * parse error naming the token, where the loop compiled it as the next statement
	 * (a group keyed to it, `) #[A] ;`, first) */
	{
		SyToken *pAt = pGen->pIn < pGen->pEnd ? pGen->pIn : PH7_ExprTokenInStream(pGen,pGen->pEnd);
		if( pAt && SySetUsed(&pGen->aTrivia) > 0 && PH7_GenAttrStrayAt(pGen,pAt,"\";\"",&rc) ){
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
		}else if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_SEMI) == 0
		 && PH7_GenSyntaxError(&(*pGen),pGen->pIn,"\";\"") == SXERR_ABORT ){
			return SXERR_ABORT;
		}
	}
	/* Emit the true jump to the beginning of the loop */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_JNZ,0,pDoBlock->nFirstInstr,0,0);
	/* Fix all jumps now the destination is resolved */
	GenStateFixJumps(pDoBlock,-1,PH7_VmInstrLength(pGen->pVm));
	/* Release the loop block */
	GenStateLeaveBlock(pGen,0);
	/* Statement successfully compiled */
	return SXRET_OK;
Synchronize:
	/* Synchronize with the first semi-colon ';' so we can avoid
	 * compiling this erroneous block.
	 */
	while( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & (PH7_TK_SEMI|PH7_TK_OCB)) == 0 ){
		pGen->pIn++;
	}
	return SXRET_OK;
}
/*
 * Compile the complex and powerful 'for' statement.
 * According to the PHP language reference
 *  for loops are the most complex loops in PHP. They behave like their C counterparts.
 *  The syntax of a for loop is:
 *  for (expr1; expr2; expr3)
 *   statement
 *  The first expression (expr1) is evaluated (executed) once unconditionally at
 *  the beginning of the loop.
 *  In the beginning of each iteration, expr2 is evaluated. If it evaluates to
 *  TRUE, the loop continues and the nested statement(s) are executed. If it evaluates
 *  to FALSE, the execution of the loop ends.
 *  At the end of each iteration, expr3 is evaluated (executed).
 *  Each of the expressions can be empty or contain multiple expressions separated by commas.
 *  In expr2, all expressions separated by a comma are evaluated but the result is taken
 *  from the last part. expr2 being empty means the loop should be run indefinitely
 *  (PHP implicitly considers it as TRUE, like C). This may not be as useless as you might
 *  think, since often you'd want to end the loop using a conditional break statement instead
 *  of using the for truth expression.
 */
/*
 * The loop's tail -- the step's POP and the jump back to the head -- is emitted
 * after the body, where the current token is whatever FOLLOWS the loop, and took
 * that token's line: `for (;;) { }` closing a function was blamed on the
 * function's `}`. php's are the header's, which is what a timeout or an async
 * signal landing there reports. Every tail instruction takes the line of the
 * header's closing parenthesis.
 */
static void GenStateForHeaderLine(ph7_gen_state *pGen,sxu32 nInstr,const SyToken *pHeadEnd)
{
	VmInstr *pInstr = PH7_VmGetInstr(pGen->pVm,nInstr);
	if( pInstr && pHeadEnd ){
		pInstr->nLine = pHeadEnd->nLine;
	}
}
PH7_PRIVATE sxi32 PH7_CompileFor(ph7_gen_state *pGen)
{
	SyToken *pTmp,*pPostStart,*pEnd = 0;
	GenBlock *pForBlock = 0;
	sxu32 nFalseJump;
	sxu32 nCvCond,nCvStep,nCvBody; /* the names each clause noted (PH7_GenCvDefer) */
	sxu32 nBodyEndLine;
	sxu32 nTailInstr = 0;
	sxi32 rc;
	/* Jump the 'for' keyword */
	pGen->pIn++;
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_LPAREN) == 0 ){
		/* php's parse error names the token it found instead */
		rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn < pGen->pEnd ? pGen->pIn : 0,"\"(\"");
		if( rc == SXERR_ABORT ){
			/* Error count limit reached,abort immediately */
			return SXERR_ABORT;
		}
		return SXRET_OK;
	}
	/* Jump the left parenthesis '(' */
	pGen->pIn++;
	/* Delimit the init-expr;condition;post-expr */
	PH7_DelimitNestedTokens(pGen->pIn,pGen->pEnd,PH7_TK_LPAREN /* '(' */,PH7_TK_RPAREN /* ')' */,&pEnd);
	if( pGen->pIn == pEnd || pEnd >= pGen->pEnd ){
		/* `for ()` wants the `;` of its first clause; a head nothing closes is
		 * the scanner's or the parser's to refuse. */
		rc = pEnd >= pGen->pEnd
			? GenStateUnclosedHead(&(*pGen),&pGen->pIn[-1],PHL_HEAD_FOR)
			: PH7_GenSyntaxError(&(*pGen),pEnd,"\";\"");
		if( rc == SXERR_ABORT ){
			/* Error count limit reached,abort immediately */
			return SXERR_ABORT;
		}
		/* Synchronize */
		pGen->pIn = pEnd;
		if( pGen->pIn < pGen->pEnd ){
			pGen->pIn++;
		}
		return SXRET_OK;
	}
	/* Swap token streams */
	pTmp = pGen->pEnd;
	pGen->pEnd = pEnd;
	/* for() clauses are the ONLY place php's grammar allows a comma-separated
	 * expression list, so the comma operator is permitted for their duration
	 * (see GenStateTreeHasComma). A closure body nested inside a clause is
	 * compiled through this same window — recorded as a known leniency. */
	pGen->nCommaExprOk++;
	pGen->zClauseCloser = "\";\""; /* init/condition clauses close on ';' */
	/* Compile initialization expressions if available. Every element of a `for`
	 * clause is a statement position in php, `(void)` cast included. */
	GenStateEnableClauseVoidCasts(&(*pGen),1);
	rc = PH7_CompileExpr(&(*pGen),EXPR_FLAG_STMT_ROOT,0);
	/* Pop operand lvalues */
	if( rc == SXERR_ABORT ){
		/* Expression handler request an operation abort [i.e: Out-of-memory] */
		return SXERR_ABORT;
	}else if( rc != SXERR_EMPTY ){
		GenStateMarkDiscardedCall(&(*pGen));
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_POP,1,0,0,0);
	}else if( pGen->pIn < pGen->pEnd && PH7_GenOperandGroupRefused(pGen,pGen->pIn,&rc) ){
		/* `for ( #[A] ; ;`: a clause holding only a group */
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
	}
	if( (pGen->pIn->nType & PH7_TK_SEMI) == 0 ){
		/* Syntax error */
		rc = PH7_GenSyntaxError(pGen,pGen->pIn < pGen->pEnd ? pGen->pIn : 0,"\";\"");
		if( rc == SXERR_ABORT ){
			/* Error count limit reached,abort immediately */
			return SXERR_ABORT;
		}
		return SXRET_OK;
	}
	/* Jump the trailing ';' */
	pGen->pIn++;
	/* Create the loop block */
	rc = GenStateEnterBlock(&(*pGen),GEN_BLOCK_LOOP,PH7_VmInstrLength(pGen->pVm),0,&pForBlock);
	if( rc != SXRET_OK ){
		return SXERR_ABORT;
	}
	/* Deffer continue jumps */
	pForBlock->bPostContinue = TRUE;
	/* Compile the condition */
	if( GenStateEnableClauseVoidCasts(&(*pGen),0) ){
		/* php names the clause terminator, not the cast, when the offending
		 * `(void)` is on the element that has to BE the condition. */
		rc = PH7_GenCompileError(pGen,E_PARSE,pGen->pIn->nLine,
			"syntax error, unexpected token \";\", expecting \",\"");
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		return SXRET_OK;
	}
	nCvCond = PH7_GenCvMark(pGen);
	rc = PH7_CompileExpr(&(*pGen),EXPR_FLAG_RDONLY_LOAD,0);
	nCvStep = PH7_GenCvMark(pGen);
	if( rc == SXERR_ABORT ){
		/* Expression handler request an operation abort [i.e: Out-of-memory] */
		return SXERR_ABORT;
	}else if( rc != SXERR_EMPTY ){
		/* Emit the false jump */
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_JZ,0,0,0,&nFalseJump);
		/* Save the instruction index so we can fix it later when the jump destination is resolved */
		GenStateNewJumpFixup(pForBlock,PH7_OP_JZ,nFalseJump);
	}else if( pGen->pIn < pGen->pEnd && PH7_GenOperandGroupRefused(pGen,pGen->pIn,&rc) ){
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;   /* `for ( ; #[A] ;` */
	}
	if( (pGen->pIn->nType & PH7_TK_SEMI) == 0 ){
		/* Syntax error */
		rc = PH7_GenSyntaxError(pGen,pGen->pIn < pGen->pEnd ? pGen->pIn : 0,"\";\"");
		if( rc == SXERR_ABORT ){
			/* Error count limit reached,abort immediately */
			return SXERR_ABORT;
		}
		return SXRET_OK;
	}
	/* Jump the trailing ';' */
	pGen->pIn++;
	/* Save the post condition stream */
	pPostStart = pGen->pIn;
	if( pPostStart >= pEnd && PH7_GenOperandGroupRefused(pGen,pEnd,&rc) ){
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;   /* `for ( ; ; #[A] )` */
	}
	if( pPostStart < pEnd ){
		/* php parses the third clause before the body it compiles after: a token
		 * its parser cannot take there (`for (;;1 2) { $x = ; }`) is the answer,
		 * ahead of any error in the body -- one inside a closure, a match or an
		 * anonymous class the clause holds included. Read the clause for one --
		 * up to a `;` of its own (outside any such body), which is the answer
		 * itself when what stands before it is clean (`for (;; ;)`). */
		SyToken *pScan;
		int bOwnSemi = 0,nBrace = 0;
		for( pScan = pPostStart ; pScan < pEnd ; pScan++ ){
			if( pScan->nType & PH7_TK_OCB ){
				nBrace++;
			}else if( (pScan->nType & PH7_TK_CCB) && nBrace > 0 ){
				nBrace--;
			}else if( (pScan->nType & PH7_TK_SEMI) && nBrace == 0 ){
				bOwnSemi = 1;
				break;
			}
		}
		if( pPostStart < (bOwnSemi ? pScan : pEnd) ){
			/* COMPILED, into a scratch container nothing runs, with nothing but its
			 * grammar allowed to complain (nParseOnly): an array literal or an
			 * interpolated string is only parsed when it is compiled, so building
			 * the tree alone missed `for (;;[1 2])`. */
			SyToken *pSaveIn = pGen->pIn,*pSaveEnd = pGen->pEnd;
			sxu32 nErrBefore = pGen->nErr;
			SySet aScratch;
			SySet *pInstrContainer;
			GenBlock *pScratchBlock = 0;
			pGen->pIn = pPostStart;
			pGen->pEnd = bOwnSemi ? pScan : pEnd;
			SySetInit(&aScratch,&pGen->pVm->sAllocator,sizeof(VmInstr));
			pInstrContainer = PH7_VmGetByteCodeContainer(pGen->pVm);
			PH7_VmSetByteCodeContainer(pGen->pVm,&aScratch);
			rc = GenStateEnterBlock(&(*pGen),GEN_BLOCK_PROTECTED|GEN_BLOCK_FUNC,0,0,&pScratchBlock);
			if( rc == SXRET_OK ){
				/* A closure, a match or an anonymous class in the clause is read the
				 * same way: as a declaration CHECK (bDeclCheck), so a class body is
				 * neither linked nor installed, and the anonymous-class counter the
				 * real compile mints its name from is put back. */
				int bDeclCheck = pGen->bDeclCheck;
				sxu32 nAnonSeq = pGen->pVm->nAnonSeq;
				pGen->zClauseCloser = "\")\"";
				GenStateEnableClauseVoidCasts(&(*pGen),1);
				pGen->nParseOnly++;
				pGen->bDeclCheck = 1;
				rc = PH7_CompileExpr(&(*pGen),EXPR_FLAG_STMT_ROOT,0);
				pGen->bDeclCheck = bDeclCheck;
				pGen->pVm->nAnonSeq = nAnonSeq;
				pGen->nParseOnly--;
				GenStateLeaveBlock(&(*pGen),0);
			}
			PH7_VmSetByteCodeContainer(pGen->pVm,pInstrContainer);
			SySetRelease(&aScratch);
			pGen->zClauseCloser = 0;
			pGen->pIn = pSaveIn;
			pGen->pEnd = pSaveEnd;
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			if( pGen->nErr != nErrBefore ){
				pGen->nCommaExprOk--; /* the header's comma window closes here too */
				return SXRET_OK;
			}
		}
		if( bOwnSemi ){
			/* a fourth clause: php's parser names its `;`, wanting the `)` */
			rc = PH7_GenSyntaxError(&(*pGen),pScan,"\")\"");
			pGen->nCommaExprOk--;
			return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
		}
	}
	/* Compile the loop body — OUTSIDE the comma window (the body is ordinary
	 * php, so `(1, 2)` inside it is the parse error it should be), and with
	 * no clause's closer still wanted (`for (;;) { if ($x $x) }`). */
	pGen->nCommaExprOk--;
	pGen->zClauseCloser = 0;
	pGen->pIn  = &pEnd[1]; /* Jump the trailing parenthesis ')' */
	pGen->pEnd = pTmp;
	nCvBody = PH7_GenCvMark(pGen);
	rc = PH7_CompileBlock(&(*pGen),PH7_TKWRD_ENDFOR);
	if( rc == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	/* php compiles the step clause after the body and the condition after
	 * that: the names each first introduced follow the body's, in that order.
	 * (A step read ahead noted its names before the body; one with a body of
	 * its own is compiled below, after it.) */
	nBodyEndLine = pGen->pIn[-1].nLine;
	PH7_GenCvDefer(pGen,nCvStep,nCvBody,nBodyEndLine);
	/* Fix post-continue jumps */
	if( SySetUsed(&pForBlock->aPostContFix) > 0 ){
		JumpFixup *aPost;
		VmInstr *pInstr;
		sxu32 nJumpDest;
		sxu32 n;
		aPost = (JumpFixup *)SySetBasePtr(&pForBlock->aPostContFix);
		nJumpDest = PH7_VmInstrLength(pGen->pVm);
		for( n = 0 ; n < SySetUsed(&pForBlock->aPostContFix) ; ++n ){
			pInstr = GenStateFixupInstr(&aPost[n]);
			if( pInstr ){
				/* Fix jump */
				pInstr->iP2 = nJumpDest;
			}
		}
	}
	/* compile the post-expressions if available. A `;` here is not skipped: the
	 * post clause closes on ')', so `for (;;;)` is php's parse error. */
	if( pPostStart < pEnd ){
		SyToken *pTmpIn,*pTmpEnd;
		SWAP_DELIMITER(pGen,pPostStart,pEnd);
		pGen->nCommaExprOk++; /* post-expressions are a clause list again */
		pGen->zClauseCloser = "\")\""; /* the post clause closes on ')' */
		GenStateEnableClauseVoidCasts(&(*pGen),1);
		rc = PH7_CompileExpr(&(*pGen),EXPR_FLAG_STMT_ROOT,0);
		pGen->nCommaExprOk--;
		pGen->zClauseCloser = 0;
		if( pGen->pIn < pGen->pEnd ){
			/* php names the token and expects ')'; the post-clause runs to the ')'. */
			rc = PH7_GenSyntaxError(pGen,pGen->pIn,"\")\"");
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			return SXRET_OK;
		}
		RE_SWAP_DELIMITER(pGen);
		if( rc == SXERR_ABORT ){
			/* Expression handler request an operation abort [i.e: Out-of-memory] */
			return SXERR_ABORT;
		}else if( rc != SXERR_EMPTY){
			GenStateMarkDiscardedCall(&(*pGen));
			/* Pop operand lvalue */
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_POP,1,0,0,&nTailInstr);
			GenStateForHeaderLine(pGen,nTailInstr,pEnd);
		}
	}
	PH7_GenCvDefer(pGen,nCvCond,nCvStep,nBodyEndLine);
	/* Emit the unconditional jump to the start of the loop */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_JMP,0,pForBlock->nFirstInstr,0,&nTailInstr);
	GenStateForHeaderLine(pGen,nTailInstr,pEnd);
	/* Fix all jumps now the destination is resolved */
	GenStateFixJumps(pForBlock,-1,PH7_VmInstrLength(pGen->pVm));
	/* Release the loop block */
	GenStateLeaveBlock(pGen,0);
	/* Statement successfully compiled */
	return SXRET_OK;
}
/*
 * Is this keyword token part of a NAME rather than a keyword in its own right?
 *
 * The lexer marks `as` a keyword wherever it appears, and php lets it BE a name
 * in three places the token stream reaches through a preceding operator: a
 * variable ($as lexes as PH7_TK_DOLLAR followed by the identifier), a property
 * ($o->as, $o?->as) and a class constant (A::as). foreach's separator scan has
 * to look at what PRECEDES the keyword, or it splits inside the name and hands
 * the subject compiler a bare `$`.
 */
static int GenStateKeywordIsName(SyToken *pStart,SyToken *pCur)
{
	SyToken *pPrev;
	if( pCur <= pStart ){
		return 0;
	}
	pPrev = pCur - 1;
	if( pPrev->nType & PH7_TK_DOLLAR ){
		return 1;
	}
	if( (pPrev->nType & PH7_TK_OP) == 0 ){
		return 0;
	}
	return (pPrev->sData.nByte == sizeof("->")-1
			&& SyMemcmp(pPrev->sData.zString,"->",sizeof("->")-1) == 0)
		|| (pPrev->sData.nByte == sizeof("::")-1
			&& SyMemcmp(pPrev->sData.zString,"::",sizeof("::")-1) == 0)
		|| (pPrev->sData.nByte == sizeof("?->")-1
			&& SyMemcmp(pPrev->sData.zString,"?->",sizeof("?->")-1) == 0);
}
/* Expression tree validator callback used by the 'foreach' statement.
 *
 * php's `as` target is any WRITABLE expression, not just a variable: a property
 * ($o->p), a static property (C::$s), an array element ($a['k']) and an append
 * ($a[]) are all accepted, on the key side as much as on the value side. The
 * three shapes php rejects get php's own wording; everything else keeps PH7's.
 */
static sxi32 GenStateForEachNodeValidator(ph7_gen_state *pGen,ph7_expr_node *pRoot)
{
	sxi32 rc = SXRET_OK; /* Assume a valid expression tree */
	const char *zMsg = 0;
	/* A loop target is a write target: `as $this` and `as (new A)->p` are php's
	 * own compile fatals. */
	rc = GenStateWriteTargetCheck(&(*pGen),pRoot,0);
	if( rc != SXRET_OK ){
		return rc;
	}
	if( pRoot->pOp ){
		switch( pRoot->pOp->iOp ){
		case EXPR_OP_ARROW:     /* $o->p */
		case EXPR_OP_SUBSCRIPT: /* $a['k'], $a[] */
			return SXRET_OK;
		case EXPR_OP_DC:        /* C::$s — but `as C::K` is php's parse error */
			if( !PH7_ExprNodeIsClassConst(pRoot) ){
				return SXRET_OK;
			}
			break;
		case EXPR_OP_NULLSAFE_ARROW:
			zMsg = "Can't use nullsafe operator in write context";
			break;
		/* A CALL target (`as f()`) never reaches here — GenStateWriteTargetCheck
		 * above already refused it, and with php's function/method distinction. */
		default:
			break;
		}
	}else if( pRoot->xCode == PH7_CompileVariable ){
		return SXRET_OK;
	}
	if( zMsg == 0 ){
		/* Not a `variable` in php's grammar: php's own syntax error, which names
		 * the token that follows the target. */
		return PH7_ExprOperandNotAVariable(&(*pGen),pRoot);
	}
	rc = PH7_GenCompileError(&(*pGen),E_ERROR,pRoot->pStart? pRoot->pStart->nLine : 0,zMsg);
	if( rc != SXERR_ABORT ){
		rc = SXERR_INVALID;
	}
	return rc;
}
/* Skip a balanced bracket run starting AT pOpen; answers the token after its closer. */
static SyToken * GenStateSkipBalanced(SyToken *pOpen,SyToken *pEnd)
{
	sxi32 iDepth = 0;
	SyToken *p;
	for( p = pOpen ; p < pEnd ; p++ ){
		if( p->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
			iDepth++;
		}else if( p->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			if( --iDepth == 0 ){
				return &p[1];
			}
		}
	}
	return pEnd;
}
/*
 * A destructuring target's elements, [pFrom, pAfter) up to and including its
 * closer: a `;` among them (outside a closure's braces), or an `=>` with no key,
 * is php's parse error, wanting the closer of the innermost list around it
 * (`as [ $b , ; ]`, `as [ => $v ]`), once the elements before it have stood.
 * Answers 1, with *pRc, when it refused.
 */
static int GenStateForeachListHoldsSemi(ph7_gen_state *pGen,SyToken *pFrom,SyToken *pAfter,const char *zCloser,sxi32 *pRc)
{
	SyToken *q;
	sxi32 nBrace = 0;
	for( q = pFrom ; q < pAfter ; q++ ){
		if( q->nType & PH7_TK_OCB ){
			nBrace++;
		}else if( (q->nType & PH7_TK_CCB) && nBrace > 0 ){
			nBrace--;
		}else if( nBrace == 0 && (q->nType & PH7_TK_ARRAY_OP)
		       && (q == pFrom || (q[-1].nType & (PH7_TK_COMMA|PH7_TK_OSB|PH7_TK_LPAREN))) ){
			/* (an `=>` with no key comes first: `as [ => ; $v ]`) */
			*pRc = q > pFrom ? PH7_GenProbeListElements(pGen,pFrom,q,
				PH7_PROBE_SPLIT_COMMA|PH7_PROBE_SPLIT_ARROW|PH7_PROBE_TARGETS,zCloser) : SXRET_OK;
			if( *pRc == SXRET_OK ){
				*pRc = PH7_GenSyntaxError(pGen,q,zCloser);
			}
			return 1;
		}else if( nBrace == 0 && (q->nType & PH7_TK_SEMI) ){
			*pRc = q > pFrom ? PH7_GenProbeListElements(pGen,pFrom,q,
				PH7_PROBE_SPLIT_COMMA|PH7_PROBE_SPLIT_ARROW|PH7_PROBE_TARGETS,zCloser) : SXRET_OK;
			if( *pRc == SXRET_OK ){
				/* (right after an `=>` the value was owed: `as [ "k" => ; ]`) */
				*pRc = PH7_GenSyntaxError(pGen,q,(q > pFrom && (q[-1].nType & PH7_TK_ARRAY_OP)) ? 0 : zCloser);
			}
			return 1;
		}
	}
	return 0;
}
/*
 * A destructuring target [pOpen, pAfter) whose closer stands where its last
 * `=>` still owed the value (`as [ "k" => ] $v`): php's parser names the
 * closer, once the elements before it have read, ahead of whatever follows.
 * Answers 1, with *pRc, when it refused.
 */
static int GenStateForeachListValueOwed(ph7_gen_state *pGen,SyToken *pFrom,SyToken *pAfter,const char *zCloser,sxi32 *pRc)
{
	SyToken *pClose = &pAfter[-1];
	if( pClose <= pFrom || (pClose->nType & (PH7_TK_CSB|PH7_TK_RPAREN)) == 0 || (pClose[-1].nType & PH7_TK_ARRAY_OP) == 0 ){
		return 0;
	}
	{
		/* `as [ "k" => $v => ]`: the element already had its key, so its second
		 * `=>` is the token php refuses, wanting the closer */
		SyToken *p, *pSecond = 0;
		sxi32 nDepth = 0, nArrow = 0;
		for( p = pFrom ; p < pClose ; p++ ){
			if( p->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
				nDepth++;
			}else if( p->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
				nDepth--;
			}else if( nDepth == 0 && (p->nType & PH7_TK_COMMA) ){
				nArrow = 0;
				pSecond = 0;
			}else if( nDepth == 0 && (p->nType & PH7_TK_ARRAY_OP) && ++nArrow == 2 ){
				pSecond = p;
			}
		}
		if( pSecond && pSecond > pFrom && (pSecond[-1].nType & PH7_TK_ARRAY_OP) == 0 ){
			*pRc = PH7_GenProbeListElements(pGen,pFrom,pSecond,
				PH7_PROBE_SPLIT_COMMA|PH7_PROBE_SPLIT_ARROW|PH7_PROBE_TARGETS,zCloser);
			if( *pRc == SXRET_OK ){
				*pRc = PH7_GenSyntaxError(pGen,pSecond,zCloser);
			}
			return 1;
		}
	}
	*pRc = PH7_GenProbeListElements(pGen,pFrom,pClose,
		PH7_PROBE_SPLIT_COMMA|PH7_PROBE_SPLIT_ARROW|PH7_PROBE_TARGETS,zCloser);
	if( *pRc == SXRET_OK ){
		*pRc = PH7_GenSyntaxError(pGen,pClose,0);
	}
	return 1;
}
/* Does the token at p dereference what precedes it: `[`, `(`, `->`, `?->`, `::`? */
static int GenStateForeachIsDeref(SyToken *p,SyToken *pEnd)
{
	if( p >= pEnd ){
		return 0;
	}
	if( p->nType & (PH7_TK_OSB|PH7_TK_LPAREN) ){
		return 1;
	}
	return (p->nType & PH7_TK_OP)
		&& ( (p->sData.nByte == 2 && SyMemcmp(p->sData.zString,"->",2) == 0)
		  || (p->sData.nByte == 3 && SyMemcmp(p->sData.zString,"?->",3) == 0)
		  || (p->sData.nByte == 2 && SyMemcmp(p->sData.zString,"::",2) == 0) );
}
/*
 * Where a `variable` of php's grammar starting at p ends: `$name`, `$$name`,
 * `${expr}`, then a name, a parenthesised expression, a quoted string or an
 * array literal only when something dereferences it, then any run of `[...]`,
 * `->name`, `?->name`, `::$name`, `::name` and call parentheses. Answers p
 * itself when no variable starts there. Whether the result may be WRITTEN is
 * the compile's question (`K[0]` and `[$a][0]` are php's "Cannot use temporary
 * expression in write context", not a parse error).
 */
static SyToken * GenStateForeachVarEnd(SyToken *p,SyToken *pEnd)
{
	SyToken *pStart = p;
	if( p >= pEnd ){
		return pStart;
	}
	if( p->nType & PH7_TK_DOLLAR ){
		while( p < pEnd && (p->nType & PH7_TK_DOLLAR) ){
			p++;
		}
		if( p < pEnd && (p->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
			p++;
		}else if( p < pEnd && (p->nType & PH7_TK_OCB) ){
			p = GenStateSkipBalanced(p,pEnd);
		}else{
			return pStart;
		}
	}else if( p->nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_NSSEP) ){
		if( p->nType & PH7_TK_NSSEP ){ p++; }
		if( p >= pEnd || (p->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0 ){
			return pStart;
		}
		p++;
		while( p + 1 < pEnd && (p->nType & PH7_TK_NSSEP) && (p[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
			p += 2;
		}
		if( !GenStateForeachIsDeref(p,pEnd) ){
			return pStart;   /* a constant is no variable */
		}
	}else if( p->nType & PH7_TK_LPAREN ){
		p = GenStateSkipBalanced(p,pEnd);
		if( p >= pEnd || ( (p->nType & (PH7_TK_OSB|PH7_TK_LPAREN)) == 0 && (p->nType & PH7_TK_OP) == 0 ) ){
			return pStart;
		}
	}else if( p->nType & (PH7_TK_OSB|PH7_TK_SSTR|PH7_TK_DSTR) ){
		p = (p->nType & PH7_TK_OSB) ? GenStateSkipBalanced(p,pEnd) : &p[1];
		if( !GenStateForeachIsDeref(p,pEnd) ){
			return pStart;
		}
	}else{
		return pStart;
	}
	for( ;; ){
		if( p >= pEnd ){
			break;
		}
		if( p->nType & (PH7_TK_OSB|PH7_TK_LPAREN) ){
			p = GenStateSkipBalanced(p,pEnd);
			continue;
		}
		if( (p->nType & PH7_TK_OP)
		 && ( (p->sData.nByte == 2 && SyMemcmp(p->sData.zString,"->",2) == 0)
		   || (p->sData.nByte == 3 && SyMemcmp(p->sData.zString,"?->",3) == 0)
		   || (p->sData.nByte == 2 && SyMemcmp(p->sData.zString,"::",2) == 0) ) ){
			p++;
			while( p < pEnd && (p->nType & PH7_TK_DOLLAR) ){
				p++;
			}
			if( p < pEnd && (p->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
				p++;
			}else if( p < pEnd && (p->nType & PH7_TK_OCB) ){
				p = GenStateSkipBalanced(p,pEnd);
			}else{
				break;
			}
			continue;
		}
		break;
	}
	return p;
}
/*
 * php's grammar over a foreach's targets -- `[&]variable`, `list(...)` or
 * `[...]`, optionally keyed `target => target` -- judged before anything in the
 * header compiles, since php parses the whole of it first. An empty target names
 * the token where it should have started; a token left over after one is the one
 * php's parser stopped on, wanting a variable to go on (`"->" or "?->" or "["`), a
 * `list(...)` to end (`"=>" or ")"`), or, after a second `=>`, the `)`. A target
 * that is no variable at all (`1 => $v`) names its first token. Answers
 * SXRET_OK when the targets are well formed for the compile below to judge.
 */
static sxi32 GenStateForeachTargetsParse(ph7_gen_state *pGen,SyToken *pIn,SyToken *pEnd,sxu32 nLine)
{
	SyToken *pArrow = pIn;
	SyToken *apFrom[2],*apTo[2];
	int nPart,i;
	int bKeyRef = 0, bKeyList = 0;
	sxi32 iDepth = 0;
	for( pArrow = pIn ; pArrow < pEnd ; pArrow++ ){
		if( pArrow->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
			iDepth++;
		}else if( pArrow->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			iDepth--;
		}else if( iDepth == 0 && (pArrow->nType & PH7_TK_ARRAY_OP) ){
			break;
		}
	}
	apFrom[0] = pIn;
	apTo[0] = pArrow;
	nPart = 1;
	if( pArrow < pEnd ){
		apFrom[1] = &pArrow[1];
		apTo[1] = pEnd;
		nPart = 2;
	}
	for( i = 0 ; i < nPart ; i++ ){
		SyToken *p = apFrom[i];
		SyToken *pStop = apTo[i];
		const char *zTail = "\"->\" or \"?->\" or \"[\"";
		SyToken *pAfter;
		sxi32 rc;
		int bAmp = 0;
		if( (p < pStop && ( PH7_GenAttrStrayAt(pGen,p,0,&rc)
		  || ((p->nType & PH7_TK_AMPER) && &p[1] <= pStop && PH7_GenAttrStrayAt(pGen,&p[1],0,&rc)) ))
		 || (p == pStop && PH7_GenAttrStrayAt(pGen,p,0,&rc)) ){
			/* `as #[A] $k`, `as & #[A] $v`, `as #[A] )`: no attribute group goes in a target */
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( p < pStop && (p->nType & PH7_TK_AMPER) ){
			p++;
			bAmp = 1;
			bKeyRef = (nPart == 2 && i == 0);
		}
		if( p >= pStop ){
			rc = PH7_GenSyntaxError(pGen,pStop < pGen->pEnd ? pStop : 0,0);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( bAmp && PH7_ExprByRefOperandRefused(p,pStop) ){
			/* `as & clone $x`: the reference is a variable's, and php names a token
			 * that opens none */
			rc = PH7_GenSyntaxError(pGen,p,0);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( bAmp && (p->nType & PH7_TK_OSB) ){
			/* After `&` php wants a variable, so `[...]` is an array LITERAL there,
			 * one a dereference must follow. */
			SyToken *pClose = GenStateSkipBalanced(p,pStop);
			if( pClose >= pStop
			 || !( (pClose->nType & PH7_TK_OSB)
			    || ((pClose->nType & PH7_TK_OP) && pClose->sData.nByte >= 2
			        && (SyMemcmp(pClose->sData.zString,"->",2) == 0 || SyMemcmp(pClose->sData.zString,"?-",2) == 0)) ) ){
				rc = PH7_GenSyntaxError(pGen,pClose < pGen->pEnd ? pClose : 0,"\"->\" or \"?->\" or \"[\"");
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			continue;   /* a dereferenced literal: the compile below judges it */
		}
		if( bAmp && (p->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(p->pUserData) == PH7_TKWRD_LIST ){
			rc = PH7_GenSyntaxError(pGen,p,0);   /* a reference takes a variable */
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( (p->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(p->pUserData) == PH7_TKWRD_LIST
		 && !(&p[1] < pStop && (p[1].nType & PH7_TK_LPAREN)) ){
			/* `list` is a reserved word: only its `(` may follow */
			rc = PH7_GenSyntaxError(pGen,&p[1] < pGen->pEnd ? &p[1] : 0,"\"(\"");
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( (p->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(p->pUserData) == PH7_TKWRD_LIST ){
			pAfter = GenStateSkipBalanced(&p[1],pStop);
			zTail = "\"=>\" or \")\"";
			bKeyList |= (nPart == 2 && i == 0);
			if( GenStateForeachListHoldsSemi(pGen,&p[2],pAfter,"\")\"",&rc)
			 || GenStateForeachListValueOwed(pGen,&p[2],pAfter,"\")\"",&rc) ){
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}else if( (p->nType & PH7_TK_OSB) && GenStateForeachVarEnd(p,pStop) == p ){
			{
				/* A short list nothing closes before the head's `)` (`as [ $b , $c )`):
				 * php's scanner refuses that `)`, once its parser has read the
				 * elements before it */
				SyToken *q;
				char aNest[32];
				sxi32 nNest = 0;
				for( q = p ; q < pStop && nNest >= 0 ; q++ ){
					if( q->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
						if( nNest >= (sxi32)sizeof(aNest) ){
							break;
						}
						aNest[nNest++] = (q->nType & PH7_TK_LPAREN) ? '(' : ((q->nType & PH7_TK_OSB) ? '[' : '{');
					}else if( q->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
						char cClose = (q->nType & PH7_TK_RPAREN) ? ')' : ((q->nType & PH7_TK_CSB) ? ']' : '}');
						char cWant = aNest[nNest-1] == '(' ? ')' : (aNest[nNest-1] == '[' ? ']' : '}');
						if( cClose != cWant ){
							break;   /* a crossing inside: the probe below names what it should */
						}
						if( --nNest == 0 ){
							break;
						}
					}
				}
				if( q >= pStop && nNest > 0 && pStop < pGen->pEnd && (pStop->nType & PH7_TK_RPAREN) ){
					if( GenStateForeachListHoldsSemi(pGen,&p[1],pStop,"\"]\"",&rc) ){
						/* `as [ $b ; )`: the parser stops on the `;` first */
						return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					}
					rc = &p[1] < pStop ? PH7_GenProbeListElements(&(*pGen),&p[1],pStop,
						PH7_PROBE_SPLIT_COMMA|PH7_PROBE_SPLIT_ARROW|PH7_PROBE_TARGETS,"\"]\"") : SXRET_OK;
					if( rc == SXRET_OK ){
						rc = (aNest[nNest-1] == '[' && p->nLine != pStop->nLine && nNest == 1)
							? PH7_GenCompileError(pGen,E_PARSE,pStop->nLine,"Unclosed '[' on line %u does not match ')'",p->nLine)
							: PH7_GenCompileError(pGen,E_PARSE,pStop->nLine,"Unclosed '%c' does not match ')'",aNest[nNest-1]);
					}
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
			}
			pAfter = GenStateSkipBalanced(p,pStop);
			bKeyList |= (nPart == 2 && i == 0);
			if( GenStateForeachListHoldsSemi(pGen,&p[1],pAfter,"\"]\"",&rc)
			 || GenStateForeachListValueOwed(pGen,&p[1],pAfter,"\"]\"",&rc) ){
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			if( pAfter < pStop && (pAfter->nType & (PH7_TK_CSB|PH7_TK_CCB)) && &p[1] < &pAfter[-1] ){
				/* a closer crossing the head right after the list (`as [ $b $c ] ]`):
				 * php's parser read the elements before its scanner met it */
				rc = PH7_GenProbeListElements(&(*pGen),&p[1],&pAfter[-1],
					PH7_PROBE_SPLIT_COMMA|PH7_PROBE_SPLIT_ARROW|PH7_PROBE_TARGETS,"\"]\"");
				if( rc != SXRET_OK ){
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
			}
		}else{
			if( PH7_ReservedWordKind(p) == PH7_RSV_NEW && &p[1] < pStop ){
				/* `as new $k =>`: a `new` target is a call's result only once its
				 * arguments' `(` follows the class -- php names what stands there */
				SyToken *q = &p[1];
				if( (q->nType & PH7_TK_DOLLAR) && &q[1] < pStop && (q[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
					q += 2;
				}else{
					while( q < pStop && ((q->nType & (PH7_TK_NSSEP|PH7_TK_ID)) || ((q->nType & PH7_TK_KEYWORD) && PH7_ReservedWordKind(q) == PH7_RSV_NONE)) ){
						q++;
					}
				}
				if( q > &p[1] && (q >= pStop || (q->nType & PH7_TK_LPAREN) == 0) ){
					rc = PH7_GenSyntaxError(pGen,q < pGen->pEnd ? q : 0,"\"(\"");
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
			}
			if( ( ((p->nType & PH7_TK_KEYWORD) && PH7_ReservedWordKind(p) != PH7_RSV_NONE)
			   || ((p->nType & PH7_TK_OP) && (p->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_AMPER)) == 0) )
			 && PH7_ExprByRefOperandRefused(p,pStop) ){
				/* `as match [`, `=> clone $v`: a reserved word or an operator that
				 * opens no variable is php's error itself, before what follows it */
				rc = PH7_GenSyntaxError(pGen,p,0);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			pAfter = GenStateForeachVarEnd(p,pStop);
			if( pAfter == p && PH7_ReservedWordKind(p) == PH7_RSV_STATIC
			 && !(&p[1] < pStop && GenStateTokIsText(&p[1],"::",2)) ){
				/* `as static )`: the scope word reaches a variable only through `::` */
				rc = PH7_GenSyntaxError(pGen,&p[1] < pGen->pEnd ? &p[1] : 0,"\"::\"");
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			if( pAfter == p && ( (p->nType & (PH7_TK_LPAREN|PH7_TK_ID|PH7_TK_NSSEP|PH7_TK_SSTR|PH7_TK_DSTR))
			   /* (a keyword php lexes as a name: `self`, `int`, `namespace\A`) */
			   || ( (p->nType & PH7_TK_KEYWORD)
			     && ( PH7_ReservedWordKind(p) == PH7_RSV_NONE
			       || (SX_PTR_TO_INT(p->pUserData) == PH7_TKWRD_NAMESPACE && &p[1] < pStop
			           && (p[1].nType & PH7_TK_NSSEP)) ) ) ) ){
				/* A parenthesised group, a quoted string and a constant are a
				 * variable's BASE only: php reads one and stops on what follows,
				 * still wanting the dereference. */
				SyToken *pClose = p;
				if( p->nType & PH7_TK_LPAREN ){
					SyToken *pInnerEnd;
					pClose = GenStateSkipBalanced(p,pStop);
					/* ...whose inside php reads first, as an expression (`( & $v )`
					 * is its error at the `&`) */
					pInnerEnd = (pClose > &p[1] && (pClose[-1].nType & PH7_TK_RPAREN)) ? &pClose[-1] : pClose;
					if( pInnerEnd > &p[1] ){
						/* (a `;` outside a body stops php's parser there: `( $a ; )`) */
						SyToken *pSemi;
						sxi32 nBr = 0;
						for( pSemi = &p[1] ; pSemi < pInnerEnd ; pSemi++ ){
							if( pSemi->nType & PH7_TK_OCB ){
								nBr++;
							}else if( (pSemi->nType & PH7_TK_CCB) && nBr > 0 ){
								nBr--;
							}else if( nBr == 0 && (pSemi->nType & PH7_TK_SEMI) ){
								break;
							}
						}
						if( pSemi < pInnerEnd ){
							rc = pSemi > &p[1] ? PH7_GenProbeExprSyntax(&(*pGen),&p[1],pSemi,0) : SXRET_OK;
							if( rc == SXRET_OK ){
								rc = PH7_GenSyntaxError(pGen,pSemi,0);
							}
							return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
						}
						rc = PH7_GenProbeExprSyntax(&(*pGen),&p[1],pInnerEnd,0);
						if( rc != SXRET_OK ){
							return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
						}
					}else if( pInnerEnd < pStop ){
						rc = PH7_GenSyntaxError(pGen,pInnerEnd,0);   /* `( )` holds nothing */
						return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					}
				}else if( p->nType & (PH7_TK_SSTR|PH7_TK_DSTR) ){
					pClose = &p[1];
				}else{
					if( pClose->nType & PH7_TK_NSSEP ){
						pClose++;
					}
					while( pClose < pStop && (pClose->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
						pClose++;
						if( pClose + 1 < pStop && (pClose->nType & PH7_TK_NSSEP) ){
							pClose++;
						}else{
							break;
						}
					}
				}
				rc = PH7_GenSyntaxError(pGen,pClose < pGen->pEnd ? pClose : 0,"\"->\" or \"?->\" or \"[\"");
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			if( pAfter == p ){
				rc = PH7_GenSyntaxError(pGen,p,0);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}
		if( pAfter <= pStop && pAfter < pGen->pEnd && SySetUsed(&pGen->aTrivia) > 0
		 && PH7_GenAttrStrayAt(pGen,pAfter,zTail,&rc) ){
			/* `as $v #[A] )`: the group stands where the target could go on */
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( pAfter < pStop ){
			if( i == 1 && (pAfter->nType & PH7_TK_ARRAY_OP) ){
				zTail = "\")\"";
			}
			rc = PH7_GenSyntaxError(pGen,pAfter,zTail);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
	}
	if( bKeyRef || bKeyList ){
		/* The header parsed; php's compile refuses these two KEY shapes, the
		 * reference first. */
		sxi32 rc = PH7_GenCompileError(pGen,E_ERROR,nLine,bKeyRef
			? "Key element cannot be a reference" : "Cannot use list as key element");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	return SXRET_OK;
}
/*
 * Is this `as` target the plain `$name` shape?
 *
 * Only that shape can be installed by NAME the way ph7_foreach_info records it
 * (the step writes straight into the frame's symbol table). Every other writable
 * target — including a variable-variable, whose name php re-evaluates per step —
 * goes through a synthetic temporary plus a real store (GenStateForeachStoreTarget).
 */
static int GenStateForeachTargetIsPlainVar(SyToken *pStart,SyToken *pEnd)
{
	return (pEnd == &pStart[2])
		&& (pStart[0].nType & PH7_TK_DOLLAR)
		&& (pStart[1].nType & PH7_TK_ID);
}
/*
 * Reserve the synthetic temporary a complex `as` target's step value lands in.
 * The bracketed name cannot collide with a user variable — the same trick the
 * list()/[...] destructuring path uses.
 */
static sxi32 GenStateForeachTempName(ph7_gen_state *pGen,const char *zTag,SyString *pOut)
{
	static int iForeachTargetCnt = 0;
	char zTmp[128];
	sxu32 nLen;
	char *zDup;
	if( SySetUsed(&pGen->pVm->aListSrcFree) > 0 ){
		/* a hidden name no live code uses any more (its unit was released) */
		zDup = *(char **)SySetPeek(&pGen->pVm->aListSrcFree);
		(void)SySetPop(&pGen->pVm->aListSrcFree);
		SyStringInitFromBuf(pOut,zDup,SyStrlen(zDup));
		return SXRET_OK;
	}else{
		SyString sName;
		nLen = (sxu32)SyBufferFormat(zTmp,sizeof(zTmp),"[__foreach_%s_%d__]",zTag,iForeachTargetCnt++);
		SyStringInitFromBuf(&sName,zTmp,nLen);
		/* interned: a frame keys the variable under these bytes */
		zDup = (char *)PH7_GenInternVarName(&(*pGen),&sName);
	}
	if( zDup == 0 ){
		return SXERR_ABORT;
	}
	SyStringInitFromBuf(pOut,zDup,nLen);
	return SXRET_OK;
}
/*
 * Emit `<target> = <temp>` (or `<target> =& <temp>` for a by-reference value) for
 * one complex `as` target, at the top of the loop body — where php performs the
 * assignment, once per step.
 *
 * The store is folded exactly as the assignment operator's own codegen folds it
 * (compile.c, precedence-18 site): a member LHS keeps its OP_MEMBER, a subscript
 * becomes STORE_IDX, and a plain name folds into the STORE's p3.
 */
static sxi32 GenStateForeachStoreTarget(
	ph7_gen_state *pGen,
	SyString *pTemp,   /* Synthetic variable holding this step's value/key */
	SyToken *pStart,   /* Target expression token range */
	SyToken *pEnd,
	int bRef           /* True for a by-reference value target */
	)
{
	SyToken *pSavedIn = pGen->pIn;
	SyToken *pSavedEnd = pGen->pEnd;
	sxi32 iVmOp = bRef ? PH7_OP_STORE_REF : PH7_OP_STORE;
	VmInstr *pInstr;
	sxi32 iP1 = 0;
	sxi32 iP2 = 0;
	void *p3 = 0;
	sxi32 rc;
	/* The value being stored, below the target — the operand order OP_STORE expects. */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOAD,0,0,(void *)SyStringData(pTemp),0);
	pGen->pIn = pStart;
	pGen->pEnd = pEnd;
	rc = PH7_CompileExpr(&(*pGen),EXPR_FLAG_LOAD_IDX_STORE|EXPR_FLAG_MEMBER_WRITE,
		GenStateForEachNodeValidator);
	pGen->pIn = pSavedIn;
	pGen->pEnd = pSavedEnd;
	if( rc == SXERR_ABORT ){
		return SXERR_ABORT;
	}else if( rc != SXRET_OK ){
		/* The validator already reported it; drop the pushed value and carry on. */
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_POP,1,0,0,0);
		return SXRET_OK;
	}
	pInstr = PH7_VmPeekInstr(pGen->pVm);
	if( pInstr && pInstr->iOp == PH7_OP_MEMBER ){
		/* A member target resolves (and, for a reference, stashes) its own slot. */
		if( bRef ){
			pInstr->iP2 = PH7_MEMBER_REF_TARGET;
		}
		iP2 = 1;
	}else if( pInstr ){
		(void)PH7_VmPopInstr(pGen->pVm);
		if( pInstr->iOp == PH7_OP_LOAD_IDX ){
			iVmOp = bRef ? PH7_OP_STORE_IDX_REF : PH7_OP_STORE_IDX;
			iP1 = pInstr->iP1;
			if( bRef ){
				iP2 = pInstr->iP2;
				p3 = pInstr->p3;
			}
		}else{
			p3 = pInstr->p3;
		}
	}
	PH7_VmEmitInstr(pGen->pVm,iVmOp,iP1,iP2,p3,0);
	/* Discard the stored value the store leaves behind */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_POP,1,0,0,0);
	if( bRef ){
		/* The target now holds the element; drop the temporary's own hold, or it
		 * would keep the element a REFERENCE for the rest of the script — an extra
		 * holder no `unset()` the program can write is able to reach. Dropping the
		 * NAME never releases the slot the target still refers to. */
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_UNSET_VAR,0,0,(void *)pTemp,0);
	}
	return SXRET_OK;
}
/*
 * Read [pStart,pEnd) as an expression for its syntax alone, before what php's
 * parser reads after it is judged: compiled into a scratch container nothing
 * runs, with nothing but its grammar allowed to complain (nParseOnly), a closure,
 * a match or an anonymous class in it read as a declaration CHECK (bDeclCheck).
 * Answers SXERR_ABORT, SXERR_SYNTAX when it reported an error, else SXRET_OK.
 */
PH7_PRIVATE sxi32 PH7_GenProbeExprSyntax(ph7_gen_state *pGen,SyToken *pStart,SyToken *pEnd,const char *zCloser)
{
	SyToken *pSaveIn = pGen->pIn,*pSaveEnd = pGen->pEnd;
	const char *zSaveCloser = pGen->zClauseCloser;
	sxu32 nErrBefore = pGen->nErr;
	SySet aScratch;
	SySet *pInstrContainer;
	GenBlock *pScratchBlock = 0;
	sxi32 rc;
	pGen->pIn = pStart;
	pGen->pEnd = pEnd;
	SySetInit(&aScratch,&pGen->pVm->sAllocator,sizeof(VmInstr));
	pInstrContainer = PH7_VmGetByteCodeContainer(pGen->pVm);
	PH7_VmSetByteCodeContainer(pGen->pVm,&aScratch);
	rc = GenStateEnterBlock(&(*pGen),GEN_BLOCK_PROTECTED|GEN_BLOCK_FUNC,0,0,&pScratchBlock);
	if( rc == SXRET_OK ){
		int bDeclCheck = pGen->bDeclCheck;
		sxu32 nAnonSeq = pGen->pVm->nAnonSeq;
		pGen->zClauseCloser = zCloser;
		pGen->nParseOnly++;
		pGen->bDeclCheck = 1;
		rc = PH7_CompileExpr(&(*pGen),EXPR_FLAG_RDONLY_LOAD,0);
		pGen->bDeclCheck = bDeclCheck;
		pGen->pVm->nAnonSeq = nAnonSeq;
		pGen->nParseOnly--;
		GenStateLeaveBlock(&(*pGen),0);
	}
	PH7_VmSetByteCodeContainer(pGen->pVm,pInstrContainer);
	SySetRelease(&aScratch);
	pGen->zClauseCloser = zSaveCloser;
	pGen->pIn = pSaveIn;
	pGen->pEnd = pSaveEnd;
	if( rc == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	return pGen->nErr != nErrBefore ? SXERR_SYNTAX : SXRET_OK;
}
/*
 * Compile the 'foreach' statement.
 * According to the PHP language reference
 *  The foreach construct simply gives an easy way to iterate over arrays. foreach works
 *  only on arrays (and objects), and will issue an error when you try to use it on a variable
 *  with a different data type or an uninitialized variable. There are two syntaxes; the second
 *  is a minor but useful extension of the first:
 *  foreach (array_expression as $value)
 *    statement
 *  foreach (array_expression as $key => $value)
 *   statement
 *  The first form loops over the array given by array_expression. On each loop, the value
 *  of the current element is assigned to $value and the internal array pointer is advanced
 *  by one (so on the next loop, you'll be looking at the next element).
 *  The second form does the same thing, except that the current element's key will be assigned
 *  to the variable $key on each loop.
 *  Note:
 *  When foreach first starts executing, the internal array pointer is automatically reset to the
 *  first element of the array. This means that you do not need to call reset() before a foreach loop.
 *  Note:
 *  Unless the array is referenced, foreach operates on a copy of the specified array and not the array
 *  itself. foreach has some side effects on the array pointer. Don't rely on the array pointer during
 *  or after the foreach without resetting it.
 *  You can easily modify array's elements by preceding $value with &. This will assign reference instead
 *  of copying the value.
 */
PH7_PRIVATE sxi32 PH7_CompileForeach(ph7_gen_state *pGen)
{
	SyToken *pCur,*pTmp,*pEnd = 0;
	SyToken *pListStart = 0,*pListEnd = 0;
	/* Token ranges of a KEY / VALUE target that is not a plain `$name`: it is
	 * compiled as a real store at the top of the loop body (php assigns the value
	 * first, then the key), against a synthetic temporary the step writes. */
	SyToken *pKeyStart = 0,*pKeyEnd = 0;
	SyToken *pValStart = 0,*pValEnd = 0;
	GenBlock *pForeachBlock = 0;
	ph7_foreach_info *pInfo;
	sxu32 nFalseJump;
	sxu32 nContainerEnd = 0; /* instruction count just after the iterated expression */
	sxu32 nSrcExprLine = 0;  /* ...and the line php's FE_RESET stands on, its last node's */
	SyToken *pSrcName = 0;   /* the iterated expression is a plain `$name`: the name */
	int bSrcNullsafe = 0;    /* ...or a chain a `?->` may cut short: a value, never a variable */
	VmInstr *pInstr;
	sxu32 nLine;
	sxi32 rc;
	nLine = pGen->pIn->nLine;
	/* Jump the 'foreach' keyword */
	pGen->pIn++;
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_LPAREN) == 0 ){
		/* php's parse error names the token it found instead */
		rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn < pGen->pEnd ? pGen->pIn : 0,"\"(\"");
		if( rc == SXERR_ABORT ){
			/* Error count limit reached,abort immediately */
			return SXERR_ABORT;
		}
		goto Synchronize;
	}
	/* Jump the left parenthesis '(' */
	pGen->pIn++;
	/* Create the loop block */
	rc = GenStateEnterBlock(&(*pGen),GEN_BLOCK_LOOP,PH7_VmInstrLength(pGen->pVm),0,&pForeachBlock);
	if( rc != SXRET_OK ){
		return SXERR_ABORT;
	}
	/* Delimit the expression */
	PH7_DelimitNestedTokens(pGen->pIn,pGen->pEnd,PH7_TK_LPAREN /* '(' */,PH7_TK_RPAREN /* ')' */,&pEnd);
	if( pGen->pIn == pEnd || pEnd >= pGen->pEnd ){
		/* `foreach ()` names the `)`; a head nothing closes is the scanner's or
		 * the parser's to refuse. */
		rc = pEnd >= pGen->pEnd
			? GenStateUnclosedHead(&(*pGen),&pGen->pIn[-1],PHL_HEAD_FOREACH)
			: GenStateEmptyHeadError(&(*pGen),pEnd);
		if( rc == SXERR_ABORT ){
			/* Error count limit reached,abort immediately */
			return SXERR_ABORT;
		}
		/* Synchronize */
		pGen->pIn = pEnd;
		if( pGen->pIn < pGen->pEnd ){
			pGen->pIn++;
		}
		return SXRET_OK;
	}
	/* Compile the array expression.
	 *
	 * The separator is the first TOP-LEVEL `as`: one nested inside brackets, parens
	 * or braces belongs to something else the iterated expression contains — a
	 * closure with a `foreach` of its own is the shape that finds this, and cutting
	 * at its inner `as` left the outer expression with an unclosed bracket and made
	 * `foreach ([function(){ foreach ([1] as $k) … }] as $f)` a compile fatal on
	 * source php runs. An `as` that is part of a NAME ($as, $o->as, A::as) is not a
	 * separator either. */
	pCur = pGen->pIn;
	{
		sxi32 iNest = 0;
		while( pCur < pEnd ){
			if( pCur->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
				iNest++;
			}else if( pCur->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
				/* A mismatch here is the expression parser's to report. */
				iNest--;
			}else if( iNest <= 0 && (pCur->nType & PH7_TK_KEYWORD) ){
				sxi32 nKeywrd = SX_PTR_TO_INT(pCur->pUserData);
				if( nKeywrd == PH7_TKWRD_AS && !GenStateKeywordIsName(pGen->pIn,pCur) ){
					break;
				}
			}else if( iNest <= 0 && (pCur->nType & PH7_TK_SEMI) ){
				break;   /* `foreach ($a ; ...`: no `as` will come, the `;` is php's error */
			}
			/* Advance the stream cursor */
			pCur++;
		}
	}
	if( pCur <= pGen->pIn || pCur >= pEnd || (pCur->nType & PH7_TK_SEMI) ){
		/* No expression before `as` (`foreach (as $v)`), or no `as` at all: php's
		 * parse error at that `as`, at the first token the expression cannot take
		 * (`foreach ($a $v)` names the `$v`), or at the header's closing `)`
		 * (`foreach ($a)`) -- naming nothing it expected. */
		if( pCur > pGen->pIn ){
			sxu32 nErrIn = pGen->nErr;
			const char *zSaveCloser = pGen->zClauseCloser;
			pTmp = pGen->pEnd;
			pGen->pEnd = (pCur < pEnd && (pCur->nType & PH7_TK_SEMI)) ? pCur : pEnd;
			pGen->zClauseCloser = 0;
			rc = PH7_CompileExpr(&(*pGen),EXPR_FLAG_RDONLY_LOAD,0);
			pGen->zClauseCloser = zSaveCloser;
			pGen->pEnd = pTmp;
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			if( pGen->nErr != nErrIn ){
				goto Synchronize;
			}
		}
		rc = pCur <= pGen->pIn ? GenStateEmptyHeadError(&(*pGen),pCur) : PH7_GenSyntaxError(&(*pGen),pCur,0);
		if( rc == SXERR_ABORT ){
			/* Don't worry about freeing memory, everything will be released shortly */
			return SXERR_ABORT;
		}
		goto Synchronize;
	}
	if( pCur < pEnd ){
		/* The targets after `as`, judged as php's parser reads them -- before the
		 * iterated expression compiles, since php parses the whole header first,
		 * and after the expression's own syntax, which its parser reads before
		 * them (`foreach ($a $v $k => & as)` names the `$v`). */
		rc = PH7_GenProbeExprSyntax(&(*pGen),pGen->pIn,pCur,0);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		if( rc != SXRET_OK ){
			goto Synchronize;
		}
		rc = GenStateForeachTargetsParse(&(*pGen),&pCur[1],pEnd,nLine);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		if( rc != SXRET_OK ){
			goto Synchronize;
		}
	}
	/* Swap token streams */
	pTmp = pGen->pEnd;
	pGen->pEnd = pCur;
	{
		/* A by-VALUE walk reads its container the way any expression does (php's
		 * BP_VAR_R): an undefined variable warns, and is not created. Only a
		 * by-reference walk needs the variable itself. */
		SyToken *pVal = GenStateFindTopLevelArrow(&pCur[1],pEnd);
		sxi32 iCFlags = EXPR_FLAG_RDONLY_LOAD;
		pSrcName = GenStateForeachTargetIsPlainVar(pGen->pIn,pCur) ? &pGen->pIn[1] : 0;
		pVal = (pVal < pEnd) ? &pVal[1] : &pCur[1];
		if( pVal < pEnd && (pVal->nType & PH7_TK_AMPER) ){
			/* By reference, php fetches the container for WRITING (BP_VAR_W), the
			 * way a reference bind fetches its source: a missing element or
			 * property on the way is created, silently -- `$x['k']`, `$o->a['k']`
			 * and `$x[]` included. A plain variable keeps the load that reaches it
			 * by name. */
			iCFlags = pSrcName ? EXPR_FLAG_RDONLY_LOAD
				: (EXPR_FLAG_LOAD_IDX_STORE|EXPR_FLAG_MEMBER_REFSRC);
			{
				/* ...unless a `?->` may cut the chain short: php cannot write
				 * through one (zend_can_write_to_variable), so it reads the
				 * container as an expression -- an undefined base warns */
				SyToken *pScan;
				sxi32 iDepth = 0;
				for( pScan = pGen->pIn ; pScan < pCur ; pScan++ ){
					if( pScan->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
						iDepth++;
					}else if( pScan->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
						iDepth--;
					}else if( iDepth == 0 && (pScan->nType & PH7_TK_OP) && pScan->pUserData
					       && ((const ph7_expr_op *)pScan->pUserData)->iOp == EXPR_OP_NULLSAFE_ARROW ){
						iCFlags = EXPR_FLAG_RDONLY_LOAD;
						bSrcNullsafe = 1;
						break;
					}
				}
			}
		}
		rc = PH7_CompileExpr(&(*pGen),iCFlags,0);
	}
	if( rc == SXERR_ABORT ){
		/* Expression handler request an operation abort [i.e: Out-of-memory] */
		return SXERR_ABORT;
	}
	/* Remember where the iterated expression ends: whether it was fetched for
	 * WRITING is only known once the `&` after `as` has been read, and a
	 * by-reference walk fetches its container the way a reference bind does
	 * (php's BP_VAR_W) -- so a missing property is created, not warned about. */
	nContainerEnd = PH7_VmInstrLength(pGen->pVm);
	nSrcExprLine = pGen->nExprLine;
	/* Update token stream */
	while(pGen->pIn < pCur ){
		rc = PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn->nLine,"foreach: Unexpected token '%z'",&pGen->pIn->sData);
		if( rc == SXERR_ABORT ){
			/* Don't worry about freeing memory, everything will be released shortly */
			return SXERR_ABORT;
		}
		pGen->pIn++;
	}
	pCur++; /* Jump the 'as' keyword */
	pGen->pIn = pCur;
	if( pGen->pIn >= pEnd ){
		rc = PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn->nLine,"foreach: Missing $key => $value pair");
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
	}
	/* Create the foreach context */
	pInfo = (ph7_foreach_info *)SyMemBackendAlloc(&pGen->pVm->sAllocator,sizeof(ph7_foreach_info));
	if( pInfo == 0 ){
		PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn->nLine,"Fatal, PH7 engine is running out-of-memory");
		return SXERR_ABORT;
	}
	/* Zero the structure */
	SyZero(pInfo,sizeof(ph7_foreach_info));
	pForeachBlock->iFlags |= GEN_BLOCK_FOREACH;
	pForeachBlock->pUserData = pInfo;
	/* Initialize structure fields */
	SySetInit(&pInfo->aStep,&pGen->pVm->sAllocator,sizeof(ph7_foreach_step *));
	{
		/* every try this loop sits in (in this function) learns it: a throw one of
		 * them takes ends the loop's walk before the handler runs */
		GenScope *aScope = (GenScope *)SySetBasePtr(&pGen->aScope);
		sxu32 nScope = pGen->nCurScopeId;
		while( nScope != 0 && nScope <= SySetUsed(&pGen->aScope) ){
			GenScope *pEnt = &aScope[nScope - 1];
			if( (pEnt->iKind == GEN_SCOPE_TRY || pEnt->iKind == GEN_SCOPE_TRY_INLINE) && pEnt->pUserData ){
				SySetPut(&((ph7_exception *)pEnt->pUserData)->aWalks,(const void *)&pInfo);
			}
			nScope = pEnt->nParent;
		}
	}
	/* Check if we have a key field. Scan only for a top-level '=>' so a keyed
	 * value target — foreach ($x as ["k" => $v]) — is not split at its inner
	 * '=>'. */
	pCur = GenStateFindTopLevelArrow(pCur,pEnd);
	if( pCur < pEnd ){
		/* Compile the expression holding the key name */
		if( pGen->pIn >= pCur ){
			rc = PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn->nLine,"foreach: Missing $key");
			if( rc == SXERR_ABORT ){
				/* Don't worry about freeing memory, everything will be released shortly */
				return SXERR_ABORT;
			}
		}else if( !GenStateForeachTargetIsPlainVar(pGen->pIn,pCur) ){
			/* A writable but non-name key target ($o->k, C::$s, $a['k'], $$n): the
			 * step lands in a temporary and the store runs in the loop body. */
			pKeyStart = pGen->pIn;
			pKeyEnd = pCur;
			if( GenStateForeachTempName(&(*pGen),"key",&pInfo->sKey) != SXRET_OK ){
				PH7_GenCompileError(&(*pGen),E_ERROR,nLine,"Fatal, PH7 engine is running out of memory");
				return SXERR_ABORT;
			}
			pInfo->iFlags |= PH7_4EACH_STEP_KEY;
		}else{
			pGen->pEnd = pCur;
			rc = PH7_CompileExpr(&(*pGen),0,GenStateForEachNodeValidator);
			if( rc == SXERR_ABORT ){
				/* Don't worry about freeing memory, everything will be released shortly */
				return SXERR_ABORT;
			}
			pInstr = PH7_VmPopInstr(pGen->pVm);
			if( pInstr->p3 ){
				/* Record key name */
				SyStringInitFromBuf(&pInfo->sKey,pInstr->p3,SyStrlen((const char *)pInstr->p3));
			}
			pInfo->iFlags |= PH7_4EACH_STEP_KEY;
		}
		pGen->pIn = &pCur[1]; /* Jump the arrow */
	}
	pGen->pEnd = pEnd;
	if( pGen->pIn >= pEnd ){
		rc = PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn->nLine,"foreach: Missing $value");
		if( rc == SXERR_ABORT ){
			/* Don't worry about freeing memory, everything will be released shortly */
			return SXERR_ABORT;
		}
		goto Synchronize;
	}
	if( pGen->pIn->nType & PH7_TK_AMPER /*'&'*/){
		pGen->pIn++;
		/* Pass by reference  */
		pInfo->iFlags |= PH7_4EACH_STEP_REF;
	}
	/* Check if the value target is list() */
	if( (pGen->pIn->nType & PH7_TK_KEYWORD) &&
		SX_PTR_TO_INT(pGen->pIn->pUserData) == PH7_TKWRD_LIST ){
		/* foreach ($arr as list($a, $b)) — list unpacking.
		 * Save the list() token range; we'll compile it after FOREACH_STEP.
		 */
		if( GenStateForeachTempName(&(*pGen),"list",&pInfo->sValue) != SXRET_OK ){
			PH7_GenCompileError(&(*pGen),E_ERROR,nLine,"Fatal, PH7 engine is running out of memory");
			return SXERR_ABORT;
		}
		/* Save list() token boundaries */
		pListStart = pGen->pIn;
		/* Advance past list(...) — validate parentheses */
		pGen->pIn++; /* Jump 'list' keyword */
		if( pGen->pIn >= pEnd || (pGen->pIn->nType & PH7_TK_LPAREN) == 0 ){
			/* php: syntax error, unexpected variable "$x", expecting "(" */
			rc = PH7_GenSyntaxError(pGen,pGen->pIn < pEnd ? pGen->pIn : 0,"\"(\"");
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			goto Synchronize;
		}
		pGen->pIn++; /* Jump '(' */
		PH7_DelimitNestedTokens(pGen->pIn,pEnd,PH7_TK_LPAREN,PH7_TK_RPAREN,&pListEnd);
		if( pListEnd >= pEnd ){
			rc = PH7_GenCompileError(pGen,E_ERROR,nLine,
				"foreach: Missing closing ')' after list");
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			goto Synchronize;
		}
		pGen->pIn = &pListEnd[1]; /* Past ')' */
		pListEnd = pGen->pIn;
		pInfo->iFlags |= PH7_4EACH_STEP_LIST;
	}else if( (pGen->pIn->nType & PH7_TK_OSB) && GenStateForeachVarEnd(pGen->pIn,pEnd) == pGen->pIn ){
		/* foreach ($arr as [$a, $b]) — short list unpacking. A DEREFERENCED
		 * array literal (`[$a][0]`) is no list: the write-target compile below
		 * refuses it. Save the [...] token range; we'll compile it after
		 * FOREACH_STEP.
		 */
		if( GenStateForeachTempName(&(*pGen),"slist",&pInfo->sValue) != SXRET_OK ){
			PH7_GenCompileError(&(*pGen),E_ERROR,nLine,"Fatal, PH7 engine is running out of memory");
			return SXERR_ABORT;
		}
		/* Save [...] token boundaries */
		pListStart = pGen->pIn;
		/* Advance past [...] */
		pGen->pIn++; /* Jump '[' */
		PH7_DelimitNestedTokens(pGen->pIn,pEnd,PH7_TK_OSB,PH7_TK_CSB,&pListEnd);
		if( pListEnd >= pEnd ){
			rc = PH7_GenCompileError(pGen,E_ERROR,nLine,
				"foreach: Missing closing ']' after short list");
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			goto Synchronize;
		}
		pGen->pIn = &pListEnd[1]; /* Past ']' */
		pListEnd = pGen->pIn;
		pInfo->iFlags |= PH7_4EACH_STEP_LIST;
	}else if( !GenStateForeachTargetIsPlainVar(pGen->pIn,pEnd) ){
		/* A writable but non-name value target — same treatment as the key above. */
		pValStart = pGen->pIn;
		pValEnd = pEnd;
		if( GenStateForeachTempName(&(*pGen),"val",&pInfo->sValue) != SXRET_OK ){
			PH7_GenCompileError(&(*pGen),E_ERROR,nLine,"Fatal, PH7 engine is running out of memory");
			return SXERR_ABORT;
		}
	}else{
		/* Compile the expression holding the value name */
		rc = PH7_CompileExpr(&(*pGen),0,GenStateForEachNodeValidator);
		if( rc == SXERR_ABORT ){
			/* Don't worry about freeing memory, everything will be released shortly */
			return SXERR_ABORT;
		}
		pInstr = PH7_VmPopInstr(pGen->pVm);
		if( pInstr->p3 ){
			/* Record value name */
			SyStringInitFromBuf(&pInfo->sValue,pInstr->p3,SyStrlen((const char *)pInstr->p3));
		}
	}
	if( (pInfo->iFlags & PH7_4EACH_STEP_LIST) && pListStart && pListEnd
	 && PH7_GenStateListSpanHasRef(pListStart,pListEnd) ){
		/* The list binds by reference, so this step's value has to BE the array
		 * element rather than a copy of it. */
		pInfo->iFlags |= PH7_4EACH_STEP_REF;
	}
	if( (pInfo->iFlags & PH7_4EACH_STEP_REF) && pSrcName ){
		/* the interned spelling (a frame may key the variable under it) */
		char *zSrc = (char *)PH7_GenInternVarName(&(*pGen),&pSrcName->sData);
		if( zSrc ){
			SyStringInitFromBuf(&pInfo->sSrc,zSrc,SyStringLength(&pSrcName->sData));
			pInfo->iFlags |= PH7_4EACH_STEP_VARSRC;
		}
	}
	if( bSrcNullsafe ){
		pInfo->iFlags |= PH7_4EACH_STEP_VALSRC;
	}else if( nContainerEnd > 0 ){
		/* A CAST is a temporary in php: `foreach ((array)$a as &$v)` walks a copy
		 * and never writes into $a -- but the cast of an array leaves the operand
		 * naming $a's slot, which the walk would follow and write through. */
		VmInstr *pLast = PH7_VmGetInstr(pGen->pVm,nContainerEnd - 1);
		if( pLast && (pLast->iOp == PH7_OP_CVT_ARRAY || pLast->iOp == PH7_OP_CVT_OBJ
		 || pLast->iOp == PH7_OP_CVT_INT || pLast->iOp == PH7_OP_CVT_STR
		 || pLast->iOp == PH7_OP_CVT_REAL || pLast->iOp == PH7_OP_CVT_BOOL
		 || pLast->iOp == PH7_OP_CVT_NULL || pLast->iOp == PH7_OP_CVT_NUMC) ){
			pInfo->iFlags |= PH7_4EACH_STEP_VALSRC;
		}
	}
	if( (pInfo->iFlags & PH7_4EACH_STEP_REF) && nContainerEnd > 0 && !bSrcNullsafe ){
		VmInstr *pContainer = PH7_VmGetInstr(pGen->pVm,nContainerEnd - 1);
		if( pContainer && pContainer->iOp == PH7_OP_MEMBER
		 && pContainer->iP2 == PH7_MEMBER_READ ){
			pContainer->bRefSrc = 1;
		}
	}
	/* Emit the 'FOREACH_INIT' instruction: php emits its FE_RESET before the targets
	 * after `as` compile, so it stands on the iterated expression's last node */
	pGen->nExprLine = nSrcExprLine;
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_FOREACH_INIT,0,0,pInfo,&nFalseJump);
	/* Save the instruction index so we can fix it later when the jump destination is resolved */
	GenStateNewJumpFixup(pForeachBlock,PH7_OP_FOREACH_INIT,nFalseJump);
	/* Record the first instruction to execute */
	pForeachBlock->nFirstInstr = PH7_VmInstrLength(pGen->pVm);
	/* Emit the FOREACH_STEP instruction */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_FOREACH_STEP,0,0,pInfo,&nFalseJump);
	/* Save the instruction index so we can fix it later when the jump destination is resolved */
	GenStateNewJumpFixup(pForeachBlock,PH7_OP_FOREACH_STEP,nFalseJump);
	/* If list() unpacking, emit bytecode to destructure the temp variable */
	if( (pInfo->iFlags & PH7_4EACH_STEP_LIST) && pListStart && pListEnd ){
		SyToken *pSavedIn,*pSavedEnd;
		/* Load the temporary variable holding the current value onto the stack.
		 * The LOAD_LIST handler expects the array below the variable entries.
		 */
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOAD,0,0,(void *)SyStringData(&pInfo->sValue),0);
		/* Compile list/short-list body directly — this pushes variables and emits LOAD_LIST.
		 * We position the tokens at the construct start so the appropriate compiler
		 * picks up the delimiter and the variable names inside.
		 */
		pSavedIn = pGen->pIn;
		pSavedEnd = pGen->pEnd;
		pGen->pIn = pListStart;
		pGen->pEnd = pListEnd;
		if( pListStart->nType & PH7_TK_OSB ){
			rc = PH7_CompileShortList(&(*pGen),0);
		}else{
			rc = PH7_CompileList(&(*pGen),0);
		}
		pGen->pIn = pSavedIn;
		pGen->pEnd = pSavedEnd;
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		/* Pop the list result (LOAD_LIST leaves the assigned values on stack) */
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_POP,1,0,0,0);
		if( pInfo->iFlags & PH7_4EACH_STEP_REF ){
			/* The bind is done; drop the STEP's own hold on the element, exactly as
			 * the non-list by-ref target does. Left in place it would keep the row a
			 * REFERENCE for the rest of the script -- php marks the ELEMENT the
			 * target still aliases, never the row. */
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_UNSET_VAR,0,0,(void *)&pInfo->sValue,0);
		}
	}
	/* Store this step's value and key into their non-name targets. php performs the
	 * VALUE assignment first — visible through a __set() pair, and the order the
	 * symbol table records the two locals in for the plain-name shape. */
	if( pValStart ){
		rc = GenStateForeachStoreTarget(&(*pGen),&pInfo->sValue,pValStart,pValEnd,
			(pInfo->iFlags & PH7_4EACH_STEP_REF) != 0);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
	}
	if( pKeyStart ){
		rc = GenStateForeachStoreTarget(&(*pGen),&pInfo->sKey,pKeyStart,pKeyEnd,0);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
	}
	/* Compile the loop body */
	pGen->pIn = &pEnd[1];
	pGen->pEnd = pTmp;
	rc = PH7_CompileBlock(&(*pGen),PH7_TKWRD_END4EACH);
	if( rc == SXERR_ABORT ){
		/* Don't worry about freeing memory, everything will be released shortly */
		return SXERR_ABORT;
	}
	/* Emit the unconditional jump to the start of the loop */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_JMP,0,pForeachBlock->nFirstInstr,0,0);
	/* Fix all jumps now the destination is resolved: the empty subject, the walk
	 * running dry and every `break` land on the FREE that ends the walk. */
	GenStateFixJumps(pForeachBlock,-1,PH7_VmInstrLength(pGen->pVm));
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_FOREACH_FREE,0,0,pInfo,0);
	/* Release the loop block */
	GenStateLeaveBlock(pGen,0);
	/* Statement successfully compiled */
	return SXRET_OK;
Synchronize:
	/* Synchronize with the first semi-colon ';' so we can avoid
	 * compiling this erroneous block.
	 */
	while( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & (PH7_TK_SEMI|PH7_TK_OCB)) == 0 ){
		pGen->pIn++;
	}
	return SXRET_OK;
}
/*
 * Compile the infamous if/elseif/else if/else statements.
 * According to the PHP language reference
 *  The if construct is one of the most important features of many languages PHP included.
 *  It allows for conditional execution of code fragments. PHP features an if structure
 *  that is similar to that of C:
 *  if (expr)
 *   statement
 *  else construct:
 *   Often you'd want to execute a statement if a certain condition is met, and a different
 *   statement if the condition is not met. This is what else is for. else extends an if statement
 *   to execute a statement in case the expression in the if statement evaluates to FALSE.
 *   For example, the following code would display a is greater than b if $a is greater than
 *   $b, and a is NOT greater than b otherwise.
 *   The else statement is only executed if the if expression evaluated to FALSE, and if there
 *   were any elseif expressions - only if they evaluated to FALSE as well
 *  elseif
 *   elseif, as its name suggests, is a combination of if and else. Like else, it extends
 *   an if statement to execute a different statement in case the original if expression evaluates
 *   to FALSE. However, unlike else, it will execute that alternative expression only if the elseif
 *   conditional expression evaluates to TRUE. For example, the following code would display a is bigger
 *   than b, a equal to b or a is smaller than b:
 *   <?php
 *    if ($a > $b) {
 *     echo "a is bigger than b";
 *    } elseif ($a == $b) {
 *     echo "a is equal to b";
 *    } else {
 *     echo "a is smaller than b";
 *    }
 *    ?>
 */
/*
 * One if-branch's body form against the statement's: the first branch sets it
 * (*piForm), every later one must match -- php's grammar has the two forms as
 * separate productions. Answers 1 (and *pRc) when the branch is refused.
 */
static int GenStateIfBranchFormFails(ph7_gen_state *pGen,int *piForm,sxi32 *pRc)
{
	int bAlt = pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_COLON);
	if( *piForm < 0 ){
		*piForm = bAlt;
		return 0;
	}
	if( *piForm == 1 && !bAlt ){
		*pRc = PH7_GenSyntaxError(pGen,pGen->pIn < pGen->pEnd ? pGen->pIn : 0,"\":\"");
		return 1;
	}
	if( *piForm == 0 && bAlt ){
		*pRc = PH7_GenSyntaxError(pGen,pGen->pIn,0);
		return 1;
	}
	return 0;
}
PH7_PRIVATE sxi32 PH7_CompileIf(ph7_gen_state *pGen)
{
	int iForm = -1; /* the branches' form: -1 not seen yet, 1 alternative (`:`), 0 braced/bare */
	SyToken *pToken,*pTmp,*pEnd = 0;
	GenBlock *pCondBlock = 0;
	sxu32 nJumpIdx;
	sxu32 nKeyID;
	sxi32 rc;
	/* Jump the 'if' keyword */
	pGen->pIn++;
	pToken = pGen->pIn;
	/* Create the conditional block */
	rc = GenStateEnterBlock(&(*pGen),GEN_BLOCK_COND,PH7_VmInstrLength(pGen->pVm),0,&pCondBlock);
	if( rc != SXRET_OK ){
		return SXERR_ABORT;
	}
	/* Process as many [if/else if/elseif/else] blocks as we can */
	for(;;){
		if( pToken >= pGen->pEnd || (pToken->nType & PH7_TK_LPAREN) == 0 ){
			/* php's parse error names the token it found instead */
			rc = PH7_GenSyntaxError(&(*pGen),pToken < pGen->pEnd ? pToken : 0,"\"(\"");
			if( rc == SXERR_ABORT ){
				/* Error count limit reached,abort immediately */
				return SXERR_ABORT;
			}
			goto Synchronize;
		}
		/* Jump the left parenthesis '(' */
		pToken++;
		/* Delimit the condition */
		PH7_DelimitNestedTokens(pToken,pGen->pEnd,PH7_TK_LPAREN /* '(' */,PH7_TK_RPAREN /* ')' */,&pEnd);
		if( pToken >= pEnd || pEnd >= pGen->pEnd ){
			/* `if ()` names the `)`; a head nothing closes is the scanner's or the
			 * parser's to refuse. Ask where the delimiter stopped, never what is
			 * there: past the end sits whatever a longer chunk left in the buffer,
			 * and a stale `)` read as this head's closer. */
			rc = pEnd >= pGen->pEnd
				? GenStateUnclosedHead(&(*pGen),&pToken[-1],PHL_HEAD_COND)
				: GenStateEmptyHeadError(&(*pGen),pEnd);
			if( rc == SXERR_ABORT ){
				/* Error count limit reached,abort immediately */
				return SXERR_ABORT;
			}
			goto Synchronize;
		}
		/* Swap token streams */
		SWAP_TOKEN_STREAM(pGen,pToken,pEnd);
		/* Compile the condition */
		rc = PH7_CompileExpr(&(*pGen),EXPR_FLAG_RDONLY_LOAD,0);
		/* Update token stream */
		while(pGen->pIn < pEnd ){
			PH7_GenSyntaxError(&(*pGen),pGen->pIn,0);
			pGen->pIn++;
		}
		pGen->pIn  = &pEnd[1];
		pGen->pEnd = pTmp;
		if( rc == SXERR_ABORT ){
			/* Expression handler request an operation abort [i.e: Out-of-memory] */
			return SXERR_ABORT;
		}
		/* Emit the false jump */
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_JZ,0,0,0,&nJumpIdx);
		/* Save the instruction index so we can fix it later when the jump destination is resolved */
		GenStateNewJumpFixup(pCondBlock,PH7_OP_JZ,nJumpIdx);
		/* Compile the body. Its form is the first branch's for every branch: an
		 * alternative-syntax `if (...):` wants the `:` after each elseif and else
		 * too, and a braced or bare one takes none. */
		if( GenStateIfBranchFormFails(pGen,&iForm,&rc) ){
			GenStateLeaveBlock(pGen,0);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
		}
		rc = PH7_CompileBlock(&(*pGen),PH7_TKWRD_ENDIF);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_KEYWORD) == 0 ){
			break;
		}
		/* Ensure that the keyword ID is 'else if' or 'else' */
		nKeyID = (sxu32)SX_PTR_TO_INT(pGen->pIn->pUserData);
		if( (nKeyID & (PH7_TKWRD_ELSE|PH7_TKWRD_ELIF)) == 0 ){
			break;
		}
		if( SySetUsed(&pGen->aTrivia) > 0 && PH7_GenAttrKeyedTo(pGen,pGen->pIn) ){
			/* `} #[A] elseif`: php's grammar ended the if at the `}` and took the
			 * group for the next statement's, which no `elseif`/`else` opens */
			rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,0);
			GenStateLeaveBlock(pGen,0);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
		}
		/* Emit the unconditional jump */
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_JMP,0,0,0,&nJumpIdx);
		/* Save the instruction index so we can fix it later when the jump destination is resolved */
		GenStateNewJumpFixup(pCondBlock,PH7_OP_JMP,nJumpIdx);
		if( nKeyID & PH7_TKWRD_ELSE ){
			pToken = &pGen->pIn[1];
			if( pToken >= pGen->pEnd || (pToken->nType & PH7_TK_KEYWORD) == 0 ||
				SX_PTR_TO_INT(pToken->pUserData) != PH7_TKWRD_IF ){
					break;
			}
			if( iForm == 1 ){
				/* `else if` in an alternative-syntax if: the `else` wants its `:` */
				rc = PH7_GenSyntaxError(&(*pGen),pToken,"\":\"");
				GenStateLeaveBlock(pGen,0);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
			}
			pGen->pIn++; /* Jump the 'else' keyword */
		}
		pGen->pIn++; /* Jump the 'elseif/if' keyword */
		if( pGen->pIn < pGen->pEnd && SySetUsed(&pGen->aTrivia) > 0
		 && PH7_GenAttrStrayAt(pGen,pGen->pIn,"\"(\"",&rc) ){
			/* `elseif #[A] (`: the condition's `(` was wanted there */
			GenStateLeaveBlock(pGen,0);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
		}
		/* Synchronize cursors */
		pToken = pGen->pIn;
		/* Fix the false jump */
		GenStateFixJumps(pCondBlock,PH7_OP_JZ,PH7_VmInstrLength(pGen->pVm));
	} /* For(;;) */
	/* Fix the false jump */
	GenStateFixJumps(pCondBlock,PH7_OP_JZ,PH7_VmInstrLength(pGen->pVm));
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_KEYWORD) &&
		(SX_PTR_TO_INT(pGen->pIn->pUserData) & PH7_TKWRD_ELSE) ){
			/* Compile the else block */
			pGen->pIn++;
			if( GenStateIfBranchFormFails(pGen,&iForm,&rc) ){
				GenStateLeaveBlock(pGen,0);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
			}
			rc = PH7_CompileBlock(&(*pGen),PH7_TKWRD_ENDIF);
			if( rc == SXERR_ABORT ){

				return SXERR_ABORT;
			}
	}
	nJumpIdx = PH7_VmInstrLength(pGen->pVm);
	/* Fix all unconditional jumps now the destination is resolved */
	GenStateFixJumps(pCondBlock,PH7_OP_JMP,nJumpIdx);
	/* Release the conditional block */
	GenStateLeaveBlock(pGen,0);
	/* Statement successfully compiled */
	return SXRET_OK;
Synchronize:
	/* Synchronize with the first semi-colon ';' so we can avoid compiling this erroneous block.
	 */
	while( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & (PH7_TK_SEMI|PH7_TK_OCB)) == 0 ){
		pGen->pIn++;
	}
	return SXRET_OK;
}
/*
 * Compile the global construct.
 * According to the PHP language reference
 *  In PHP global variables must be declared global inside a function if they are going
 *  to be used in that function.
 *  Example #1 Using global
 *  <?php
 *   $a = 1;
 *   $b = 2;
 *   function Sum()
 *   {
 *    global $a, $b;
 *    $b = $a + $b;
 *   }
 *   Sum();
 *   echo $b;
 *  ?>
 *  The above script will output 3. By declaring $a and $b global within the function
 *  all references to either variable will refer to the global version. There is no limit
 *  to the number of global variables that can be manipulated by a function.
 */
PH7_PRIVATE sxi32 PH7_CompileGlobal(ph7_gen_state *pGen)
{
	SyToken *pTmp,*pNext = 0;
	sxi32 nExpr;
	sxi32 rc;
	/* Jump the 'global' keyword */
	pGen->pIn++;
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_SEMI) ){
		/* Nothing to process */
		return SXRET_OK;
	}
	pTmp = pGen->pEnd;
	nExpr = 0;
	while( SXRET_OK == PH7_GetNextExpr(pGen->pIn,pTmp,&pNext) ){
		if( pGen->pIn < pNext && SySetUsed(&pGen->aTrivia) > 0 ){
			/* `global $g #[A] ;`, `global $g , #[A] $h`: a group stands where a
			 * variable, or the list's `,` or `;`, was wanted */
			SyToken *pAfter = pNext < pTmp ? pNext : PH7_ExprTokenInStream(pGen,pTmp);
			if( PH7_GenAttrStrayAt(pGen,pGen->pIn,"variable or \"$\"",&rc)
			 || (pAfter && PH7_GenAttrStrayAt(pGen,pAfter,"\",\" or \";\"",&rc)) ){
				pGen->pEnd = pTmp;
				pGen->pIn = pGen->pEnd;
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
			}
		}
		if( pGen->pIn < pNext ){
			pGen->pEnd = pNext;
			if( (pGen->pIn->nType & PH7_TK_DOLLAR) == 0 ){
				/* `global $a, 1;`: after the comma php's grammar wants another
				 * variable, and names what stands there */
				rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,"variable or \"$\"");
				pGen->pEnd = pTmp;
				pGen->pIn = pGen->pEnd;
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
			}else if( &pGen->pIn[1] < pGen->pEnd
			 && (pGen->pIn[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD))
			 && pGen->pIn[1].sData.nByte == sizeof("this")-1
			 && SyMemcmp((const void *)pGen->pIn[1].sData.zString,
			             (const void *)"this",sizeof("this")-1) == 0 ){
				/* php refuses `global $this;` at the declaration. */
				rc = PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn->nLine,
					"Cannot use $this as global variable");
				if( rc == SXERR_ABORT ){
					return SXERR_ABORT;
				}
			}else{
				/* php's global_var is a simple_variable: `$name`, `$$...name` or
				 * `${expr}`, and nothing after it -- `global $a[0]`, `global $a->b`
				 * and `global $$n['k']` are its syntax error at the first token past
				 * that. */
				SyToken *pShape = &pGen->pIn[1];
				while( pShape < pGen->pEnd && (pShape->nType & PH7_TK_DOLLAR) ){
					pShape++;
				}
				if( pShape < pGen->pEnd && (pShape->nType & (PH7_TK_ID|PH7_TK_KEYWORD))
				 && !PH7_TokenFollowsDollar(pShape) ){
					/* `global $ x`: a name apart from its '$' is no variable */
					rc = PH7_GenSyntaxError(&(*pGen),pShape,"variable or \"{\" or \"$\"");
					pGen->pEnd = pTmp;
					pGen->pIn = pGen->pEnd;
					return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
				}
				if( pShape < pGen->pEnd && (pShape->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
					pShape++;
				}else if( pShape < pGen->pEnd && (pShape->nType & PH7_TK_OCB) ){
					SyToken *pClose = 0;
					PH7_DelimitNestedTokens(pShape+1,pGen->pEnd,PH7_TK_OCB,PH7_TK_CCB,&pClose);
					pShape = pClose ? &pClose[1] : pGen->pEnd;
				}
				if( pShape < pGen->pEnd ){
					rc = PH7_GenSyntaxError(&(*pGen),pShape,"\",\" or \";\"");
					pGen->pEnd = pTmp;
					pGen->pIn = pGen->pEnd;
					return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
				}
				pGen->pIn++;
				if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
					PH7_GenNoteCvName(pGen,pGen->pIn);   /* `global $a` names a CV */
				}
				if( pGen->pIn >= pGen->pEnd ){
					/* `global $ ;`: a `$` with no name is php's parse error at what
					 * follows it, wanting the variable */
					rc = PH7_GenSyntaxError(&(*pGen),PH7_ExprTokenInStream(pGen,pGen->pEnd),"variable or \"{\" or \"$\"");
					pGen->pEnd = pTmp;
					pGen->pIn = pGen->pEnd;
					return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
				}else if( (pGen->pIn->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) && &pGen->pIn[1] >= pGen->pEnd ){
					/* A plain name, loaded as the literal it is. Compiled as an
					 * expression, a variable spelled like a keyword was read as that
					 * keyword, an alphabetic operator (`new` wanting a class, `clone`,
					 * `instanceof`), a soft keyword (`readonly`) or a folded constant
					 * (`true`, `null`). `$$n` and `${expr}` still take the expression. */
					ph7_value *pName;
					sxu32 nIdx;
					pName = PH7_ReserveConstObj(pGen->pVm,&nIdx);
					if( pName == 0 ){
						PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn->nLine,
							"Fatal, PH7 engine is running out of memory");
						return SXERR_ABORT;
					}
					PH7_MemObjInitFromString(pGen->pVm,pName,&pGen->pIn->sData);
					nIdx = GenStateShareStrLiteral(&(*pGen),nIdx);   /* (one slot per name) */
					PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,nIdx,0,0);
					nExpr++;
				}else{
					/* A name that runs on is php's `expecting "," or ";"`. */
					const char *zSaveCloser = pGen->zClauseCloser;
					if( (pGen->pIn->nType & PH7_TK_OCB) && pGen->pEnd > &pGen->pIn[1]
					 && (pGen->pEnd[-1].nType & PH7_TK_CCB) ){
						/* `${expr}`: the name is what the braces hold (the shape
						 * check above put the `}` last) */
						pGen->pIn++;
						pGen->pEnd--;
						if( pGen->pIn == pGen->pEnd ){
							/* `${}` holds no expression: php names the `}` */
							rc = PH7_GenSyntaxError(&(*pGen),pGen->pEnd,0);
							pGen->pEnd = pTmp;
							pGen->pIn = pGen->pEnd;
							return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
						}
					}
					pGen->zClauseCloser = "\",\" or \";\"";
					rc = PH7_CompileExpr(&(*pGen),0,0);
					pGen->zClauseCloser = zSaveCloser;
					if( rc == SXERR_ABORT ){
						return SXERR_ABORT;
					}else if(rc != SXERR_EMPTY ){
						VmInstr *pLast = PH7_VmPeekInstr(pGen->pVm);
						if( pLast && pLast->iOp == PH7_OP_LOADC ){
							/* Variable name, not a constant */
							pLast->iP1 = 0;
						}
						nExpr++;
					}
				}
			}
		}
		/* Next expression in the stream */
		pGen->pIn = pNext;
		if( pGen->pIn < pTmp && (pGen->pIn->nType & PH7_TK_COMMA) ){
			/* ONE comma separates two variables: another one, or the end of the
			 * statement after it, is php's parse error where the next variable
			 * should begin (`global $a,, $b;`, `global $a,;`) */
			pGen->pIn++;
			if( pGen->pIn >= pTmp || (pGen->pIn->nType & (PH7_TK_COMMA|PH7_TK_SEMI)) ){
				SyToken *pAt = pGen->pIn < pTmp ? pGen->pIn : PH7_ExprTokenInStream(pGen,pTmp);
				pGen->pEnd = pTmp;
				if( pAt && SySetUsed(&pGen->aTrivia) > 0 && PH7_GenAttrStrayAt(pGen,pAt,"variable or \"$\"",&rc) ){
					/* `global $a, #[A];`: the group stands where the variable was wanted */
					pGen->pIn = pTmp;
					return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
				}
				rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn < pTmp ? pGen->pIn : 0,"variable or \"$\"");
				pGen->pIn = pTmp;
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
			}
		}
	}
	/* Restore token stream */
	pGen->pEnd = pTmp;
	if( nExpr > 0 ){
		/* Emit the uplink instruction */
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_UPLINK,nExpr,0,0,0);
	}
	return SXRET_OK;
}
/*
 * php's NOUN for a compile-time return diagnostic is the LEXICAL scope, not the
 * kind of function the `return` sits in: zend reads CG(active_class_entry), so a
 * closure written inside a class body reports "method" and the very same closure
 * written at file scope reports "function". pCurClass is the compiler's exact
 * counterpart (the class/interface/trait/enum whose BODY is being compiled).
 */
static const char * GenStateReturnNoun(ph7_gen_state *pGen)
{
	return pGen->pCurClass ? "method" : "function";
}
/*
 * TRUE when a declared return type ACCEPTS null — the condition under which php
 * appends its `did you mean "return null;"` hint to the missing-value error.
 * That is every nullable declaration (`?T`, `T|null`, and the standalone `null`
 * type, all of which set VM_FUNC_RETURN_NULLABLE) plus `mixed`, which includes
 * null but is stored as a pseudo-CLASS atom rather than through the flag.
 */
static int GenStateReturnTypeAllowsNull(ph7_vm_func *pFunc)
{
	SyString *pCls;
	if( pFunc->iFlags & VM_FUNC_RETURN_NULLABLE ){
		return 1;
	}
	pCls = &pFunc->sReturnClass;
	if( pFunc->nReturnType == SXU32_HIGH && pCls->nByte == sizeof("mixed")-1
	 && SyStrnicmp(pCls->zString,"mixed",sizeof("mixed")-1) == 0 ){
		return 1;
	}
	return 0;
}
/*
 * Compile the return statement.
 * According to the PHP language reference
 *  If called from within a function, the return() statement immediately ends execution
 *  of the current function, and returns its argument as the value of the function call.
 *  return() will also end the execution of an eval() statement or script file.
 *  If called from the global scope, then execution of the current script file is ended.
 *  If the current script file was include()ed or require()ed, then control is passed back
 *  to the calling file. Furthermore, if the current script file was include()ed, then the value
 *  given to return() will be returned as the value of the include() call. If return() is called
 *  from within the main script file, then script execution end.
 *  Note that since return() is a language construct and not a function, the parentheses
 *  surrounding its arguments are not required. It is common to leave them out, and you actually
 *  should do so as PHP has less work to do in this case.
 *  Note: If no parameter is supplied, then the parentheses must be omitted and NULL will be returned.
 */
PH7_PRIVATE sxi32 PH7_CompileReturn(ph7_gen_state *pGen)
{
	sxi32 nRet = 0; /* TRUE if there is a return value */
	sxi32 rc;
	sxu32 nLine = pGen->pIn->nLine;
	GenBlock *pFuncBlock = pGen->pCurrent;
	ph7_vm_func *pFunc;
	sxu32 nInstrBefore;
	/* A `never`-returning function must not contain a `return` statement at all
	 * (PHP compile error), with or without a value. Find the enclosing function
	 * (nearest GEN_BLOCK_FUNC) and check its declared return type. The error is
	 * recorded (nErr>0 fails the whole compile); the statement is still consumed
	 * normally below so token processing stays consistent. */
	while( pFuncBlock && (pFuncBlock->iFlags & GEN_BLOCK_FUNC) == 0 ){
		pFuncBlock = pFuncBlock->pParent;
	}
	pFunc = pFuncBlock ? (ph7_vm_func *)pFuncBlock->pUserData : 0;
	if( pFunc && pFunc->nReturnType == MEMOBJ_NEVER ){
		rc = PH7_GenCompileError(pGen, E_ERROR, nLine,
			"A never-returning %s must not return", GenStateReturnNoun(pGen));
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
	}
	/* Jump the 'return' keyword */
	pGen->pIn++;
	if( (pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & (PH7_TK_SEMI|PH7_TK_COMMA)))
	 && PH7_GenOperandGroupRefused(pGen,pGen->pIn < pGen->pEnd ? pGen->pIn : 0,&rc) ){
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;   /* `return #[A] ;`, `return #[A] , 1;` */
	}
	nInstrBefore = PH7_VmInstrLength(pGen->pVm);
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_VOID_CAST) ){
		/* php's `(void)` cast is a STATEMENT prefix, so `return (void) f();` is a
		 * parse error there — and the expected-token set is the one `return` has,
		 * which is why php names `";"` here and nothing after `$x = (void)`. */
		rc = PH7_GenCompileError(pGen,E_PARSE,pGen->pIn->nLine,
			"syntax error, unexpected token \"(void)\", expecting \";\"");
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		return SXRET_OK;
	}
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_SEMI) == 0 ){
		/* php: a stray token after `return EXPR` is `... expecting ";"`. */
		const char *zSave = pGen->zClauseCloser;
		pGen->zClauseCloser = "\";\"";
		/* A `return` READS its operand (the value is consumed), so compile it
		 * read-only: a lone undefined variable `return $z` must warn at the read
		 * exactly like echo/interpolation, not be loaded quietly (the same quiet
		 * load that correctly keeps a bare `$z;` statement silent). Matches the
		 * arrow-fn implicit-return body fix.
		 * A function that returns BY REFERENCE is the exception: php fetches a
		 * variable, element or property operand for WRITING there, so an undefined
		 * one is created, silently, and the reference handed out is to it -- and
		 * what is no variable or call is php's compile-time "not a variable", the
		 * notice OP_DONE raises (iP2 bit 2). A GENERATOR's `&` is its yields'
		 * alone: its `return` hands a value to getReturn(), read as any other. */
		pGen->bRetNotVar = 0;
		pGen->bRetVarOnly = 0;
		rc = PH7_CompileExpr(&(*pGen),
			(pFunc && (pFunc->iFlags & VM_FUNC_REF_RETURN) && !pGen->bInGenerator)
				? EXPR_FLAG_RETURN_REF : EXPR_FLAG_RDONLY_LOAD,0);
		pGen->zClauseCloser = zSave;
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}else if(rc != SXERR_EMPTY ){
			nRet = 1;
		}
	}
	/* A bare `return;` inside a function that DECLARES a return type is a php
	 * COMPILE error, not the runtime TypeError PHL used to raise on the way out:
	 * php rejects the program before it runs. `void` (which is what `return;`
	 * means) and `never` (handled above) are the two declarations exempt from it,
	 * and a GENERATOR is exempt whatever it declares — there `return;` ends the
	 * generator, and the declared type describes the Generator object the call
	 * produced, never the returned value. */
	if( nRet == 0 && pFunc && !pGen->bInGenerator && VmFuncHasReturnType(pFunc)
	 && pFunc->nReturnType != MEMOBJ_VOID && pFunc->nReturnType != MEMOBJ_NEVER ){
		rc = PH7_GenCompileError(pGen, E_ERROR, nLine,
			"A %s with return type must return a value%s",
			GenStateReturnNoun(pGen),
			GenStateReturnTypeAllowsNull(pFunc)
				? " (did you mean \"return null;\" instead of \"return;\"?)" : "");
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
	}
	/* The mirror rule: a `void` function must not return a VALUE, and php stops
	 * the program at the return statement rather than throwing on the way out.
	 * Generators keep their own diagnostic (a void generator is rejected as
	 * `Generator return type must be a supertype of Generator`), so they are
	 * skipped here exactly as above. php's hint fires when the operand is a
	 * compile-time constant null; PHL folds the `null` KEYWORD (constant index 0,
	 * emitted as a lone OP_LOADC and unchanged by any wrapping parens), which is
	 * every shape real code writes. */
	if( nRet != 0 && pFunc && !pGen->bInGenerator
	 && pFunc->nReturnType == MEMOBJ_VOID ){
		VmInstr *pLast = PH7_VmPeekInstr(pGen->pVm);
		int bNullLiteral = (PH7_VmInstrLength(pGen->pVm) == nInstrBefore + 1)
			&& pLast && pLast->iOp == PH7_OP_LOADC
			&& pLast->iP1 == 0 && pLast->iP2 == 0;
		rc = PH7_GenCompileError(pGen, E_ERROR, nLine,
			"A void %s must not return a value%s",
			GenStateReturnNoun(pGen),
			bNullLiteral
				? " (did you mean \"return;\" instead of \"return null;\"?)" : "");
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
	}
	/* ROOT C: inside a generator body, route `return` through OP_SET_FINALLY_RET so every
	 * enclosing inline finally runs first (threaded at runtime via VmFinallyAdvance over the
	 * live aException stack). With no enclosing try the action materializes immediately, so
	 * this is safe for a plain top-level generator return too. Non-generators: legacy OP_DONE. */
	if( pGen->bInGenerator ){
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_SET_FINALLY_RET,nRet,0,0,0);
		return SXRET_OK;
	}
	/* Emit the done instruction. iP2=1 marks an explicit `return`: when this
	 * OP_DONE terminates a catch/finally mini-program (run via VmLocalExec with
	 * bReturnPropagates), the VM must return from the enclosing function rather
	 * than fall through. Terminal catch/finally DONEs keep iP2=0 (fall-through),
	 * so the VM can tell a real `return` from the body simply ending. */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_DONE,nRet,
		1 | (nRet && pFunc && (pFunc->iFlags & VM_FUNC_REF_RETURN) && pGen->bRetNotVar ? 2 : 0)
		  | (nRet && pFunc && (pFunc->iFlags & VM_FUNC_REF_RETURN) && pGen->bRetVarOnly ? 4 : 0),0,0);
	return SXRET_OK;
}
/*
 * Compile a yield expression.
 * Called from the expression code generator when a yield node is encountered.
 * Handles: yield, yield $value, yield $key => $value
 * The yield expression evaluates to the value passed via Generator::send().
 */
static sxi32 GenStateCompileYieldBody(ph7_gen_state *pGen, sxi32 iCompileFlag);
PH7_PRIVATE sxi32 PH7_CompileYield(ph7_gen_state *pGen, sxi32 iCompileFlag)
{
	GenBlock *pBlock = pGen->pCurrent;
	sxu32 nErrIn = pGen->nErr,nLine = pGen->pIn->nLine;
	sxi32 rc;
	while( pBlock && ((pBlock->iFlags & GEN_BLOCK_FUNC) == 0 || pBlock->pUserData == 0) ){
		pBlock = pBlock->pParent;
	}
	{
	sxu32 nParseIn = pGen->nParseErr;
	rc = GenStateCompileYieldBody(pGen,iCompileFlag);
	if( pBlock == 0 && rc != SXERR_ABORT && nErrIn == 0 && pGen->nErr > 0
	 && pGen->nParseErr == nParseIn && pGen->bFatalHeld && !pGen->bFatalArmed ){
		/* php raises the scope fatal BEFORE it compiles the operand: a compile
		 * fatal of the operand's own (`yield from f() = $v`, a write to a call)
		 * is never reached. Only a held one can be replaced -- nothing printed yet */
		SyBlobReset(&pGen->sFirstErr);
		SyBlobAppend(&pGen->sFirstErr,"The \"yield\" expression can only be used inside a function",
			sizeof("The \"yield\" expression can only be used inside a function")-1);
		pGen->nFirstErrLine = nLine;
		rc = SXRET_OK;
	}
	}
	if( pBlock == 0 && rc != SXERR_ABORT && pGen->nErr == nErrIn ){
		/* The scope fatal comes AFTER the operand: php parses a whole file
		 * before it compiles any of it, so a parse error in the operand (`yield
		 * $a{0}`) is what it reports. */
		rc = PH7_GenCompileError(pGen, E_ERROR, nLine,
			"The \"yield\" expression can only be used inside a function");
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		if( pGen->bFatalHeld ){
			/* the operand parsed whole: a syntax error read after it (the next
			 * element of the list it stands in, `echo yield 1 , 2 3 ;`) is php's */
			pGen->bFatalArmed = 1;
		}
		rc = SXRET_OK;
	}
	return rc;
}
static sxi32 GenStateCompileYieldBody(ph7_gen_state *pGen, sxi32 iCompileFlag)
{
	SyToken *pTmp, *pSplit;
	sxi32 iP1 = 0; /* 1 if value present */
	sxi32 iP2 = 0; /* 1 if key => value */
	sxi32 iValFlags = 0; /* the value operand's compile flags */
	sxu32 nYieldLine;
	GenBlock *pBlock;
	sxi32 rc;
	(void)iCompileFlag;
	/* A yield outside every REAL function body (the main script, an included
	 * file's top level, an eval()'d string) is php's compile fatal: the program
	 * never runs. A synthetic block (a match() arm's throw-fixup) carries no
	 * ph7_vm_func and is not a scope. Inside one, the yield marks the function
	 * it belongs to a generator where it is written, as php's
	 * zend_mark_function_as_generator() does, rather than leaving that to the scan
	 * of the finished body, which reads only the body's own bytecode. */
	pBlock = pGen->pCurrent;
	while( pBlock && ((pBlock->iFlags & GEN_BLOCK_FUNC) == 0 || pBlock->pUserData == 0) ){
		pBlock = pBlock->pParent;
	}
	if( pBlock ){
		((ph7_vm_func *)pBlock->pUserData)->iFlags |= VM_FUNC_GENERATOR;
		/* A `function &` generator yields its value BY REFERENCE: the operand is
		 * fetched the way a by-reference `return` fetches its own. */
		if( ((ph7_vm_func *)pBlock->pUserData)->iFlags & VM_FUNC_REF_RETURN ){
			iValFlags = EXPR_FLAG_RETURN_REF;
		}
	}   /* (outside every function: PH7_CompileYield refuses it once the operand is read) */
	/* pGen->pIn points to 'yield' keyword, skip it */
	nYieldLine = pGen->pIn->nLine;
	pGen->pIn++;
	/* Now pGen->pIn points to the first token after 'yield'
	 * pGen->pEnd points to the delimiter (;, ), ], etc.) */
	/* `yield from <iterable>` — generator delegation (PHP 7.0). 'from' is a
	 * contextual identifier, not a keyword; a variable named $from lexes as
	 * PH7_TK_DOLLAR, never PH7_TK_ID, so `yield $from` cannot match here. */
	if( pGen->pIn < pGen->pEnd && SySetUsed(&pGen->aTrivia) > 0 && PH7_GenAttrKeyedTo(pGen,pGen->pIn)
	 && PH7_ReservedWordKind(pGen->pIn) != PH7_RSV_FUNC && PH7_ReservedWordKind(pGen->pIn) != PH7_RSV_STATIC ){
		/* `yield #[A] from`, `yield from #[A] h`: a group opens the operand, and
		 * only a closure does that -- php names the token after it (the `from`
		 * too: with a group between them, `yield from` is no single token) */
		rc = PH7_GenSyntaxError(pGen,pGen->pIn,"\"function\" or \"fn\" or \"static\" or \"#[\"");
		pGen->pIn = pGen->pEnd;
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_ID)
		&& pGen->pIn->sData.nByte == 4
		&& SyStrnicmp(pGen->pIn->sData.zString, "from", 4) == 0 ){
		pGen->pIn++; /* Skip 'from' */
		if( pGen->pIn < pGen->pEnd && SySetUsed(&pGen->aTrivia) > 0 && PH7_GenAttrKeyedTo(pGen,pGen->pIn)
		 && PH7_ReservedWordKind(pGen->pIn) != PH7_RSV_FUNC && PH7_ReservedWordKind(pGen->pIn) != PH7_RSV_STATIC ){
			rc = PH7_GenSyntaxError(pGen,pGen->pIn,"\"function\" or \"fn\" or \"static\" or \"#[\"");
			pGen->pIn = pGen->pEnd;
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( (iValFlags & EXPR_FLAG_RETURN_REF) && pGen->pIn < pGen->pEnd ){
			/* php refuses the delegation in a by-reference generator before it
			 * compiles the operand (`yield from [ , 3 ]` is this, not the empty
			 * element) -- read on, so a syntax error in it still wins */
			rc = PH7_GenCompileError(pGen, E_ERROR, nYieldLine,
				"Cannot use \"yield from\" inside a by-reference generator");
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			if( pGen->bFatalHeld ){
				pGen->bFatalArmed = 1;
			}
		}
		rc = PH7_CompileExpr(pGen, EXPR_FLAG_RDONLY_LOAD, 0)   /* (a missing variable warns) */;
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		if( rc == SXERR_EMPTY ){
			/* `yield from;`: php's parser names the token where the iterable
			 * should begin -- ahead of the compile fatal below, which it never
			 * reaches */
			rc = PH7_GenSyntaxError(pGen,pGen->pIn < pGen->pEnd ? pGen->pIn : 0,0);
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
		}
		PH7_VmEmitInstr(pGen->pVm, PH7_OP_YIELD_FROM, 0, 0, 0, 0);
		return SXRET_OK;
	}
	if( pGen->pIn >= pGen->pEnd ){
		/* Bare yield — no value */
		PH7_VmEmitInstr(pGen->pVm, PH7_OP_YIELD, 0, 0, 0, 0);
		return SXRET_OK;
	}
	/* Scan for '=>' at nesting level 0 to detect key => value syntax. The shared
	 * array-entry scanner is the one that already knows which '=>' are NOT
	 * separators — an arrow function's body and a match arm's — so `yield fn($x)
	 * => $x` and `yield match($k){ 1 => 2 }` stop being read as `key => value`
	 * pairs (the first was a parse error, the second yielded the wrong pair). */
	pSplit = GenStateFindTopLevelArrow(pGen->pIn,pGen->pEnd);
	if( pSplit >= pGen->pEnd ){
		pSplit = 0;
	}
	pTmp = pGen->pEnd;
	if( pSplit == pGen->pIn ){
		/* `yield => $v`: no key before it, so php's grammar never took the
		 * arrow -- it names it after the bare yield, a whole operand */
		rc = PH7_GenSyntaxError(pGen,pSplit,PH7_ExprStrayTokenTail(pGen,pSplit,1));
		pGen->pIn = pTmp;
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
	}
	if( pSplit ){
		/* yield $key => $value -- both read like any other value, so a variable
		 * that does not exist warns (only a `function &` generator's value is
		 * fetched by reference). A plain `$var` KEY php reads inside the yield
		 * itself, after the value: its load follows the value's, and a swap puts
		 * the pair back in the operator's order. */
		SyToken *pKeyStart = pGen->pIn;
		int bKeyVar = pSplit == &pGen->pIn[2] && (pGen->pIn[0].nType & PH7_TK_DOLLAR)
			&& (pGen->pIn[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD))
			&& !(pGen->pIn[1].sData.nByte == sizeof("this")-1
			  && SyMemcmp(pGen->pIn[1].sData.zString,"this",sizeof("this")-1) == 0);
		if( !bKeyVar ){
			pGen->pEnd = pSplit;
			rc = PH7_CompileExpr(pGen, EXPR_FLAG_RDONLY_LOAD, 0);
			if( rc == SXERR_ABORT ) return SXERR_ABORT;
		}
		pGen->pIn = pSplit + 1; /* Skip '=>' */
		pGen->pEnd = pTmp;
		if( pGen->pIn >= pTmp ){
			/* `yield $k => ;`: a key wants its value, and php's parser names the
			 * token standing in its place */
			rc = PH7_GenSyntaxError(pGen,PH7_ExprTokenInStream(pGen,pTmp),0);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
		}
		if( pGen->pIn->nType & PH7_TK_AMPER ){
			/* `yield 1 => & $x`: a yielded value is an expression, which no `&`
			 * opens -- php's parser names it */
			rc = PH7_GenSyntaxError(pGen,pGen->pIn,0);
			pGen->pIn = pTmp;
			return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
		}
		pGen->bRetNotVar = 0;
		rc = PH7_CompileExpr(pGen, iValFlags ? iValFlags : EXPR_FLAG_RDONLY_LOAD, 0);
		if( rc == SXERR_ABORT ) return SXERR_ABORT;
		if( bKeyVar ){
			SyToken *pAfterValue = pGen->pIn;
			pGen->pIn = pKeyStart;
			pGen->pEnd = pSplit;
			rc = PH7_CompileExpr(pGen, EXPR_FLAG_RDONLY_LOAD, 0);
			if( rc == SXERR_ABORT ) return SXERR_ABORT;
			pGen->pIn = pAfterValue;
			pGen->pEnd = pTmp;
			PH7_VmEmitInstr(pGen->pVm, PH7_OP_SWAP, 0, 0, 0, 0);
		}
		iP1 = 1;
		iP2 = 1;
	}else{
		/* yield $value */
		pGen->bRetNotVar = 0;
		rc = PH7_CompileExpr(pGen, iValFlags ? iValFlags : EXPR_FLAG_RDONLY_LOAD, 0);
		if( rc == SXERR_ABORT ) return SXERR_ABORT;
		if( rc != SXERR_EMPTY ){
			iP1 = 1;
		}
	}
	if( iP1 && iValFlags && pGen->bRetNotVar ){
		iP2 |= 2;
	}
	pGen->pEnd = pTmp;
	PH7_VmEmitInstr(pGen->pVm, PH7_OP_YIELD, iP1, iP2, 0, 0);
	return SXRET_OK;
}
/*
 * Compile the die/exit language construct.
 * The role of these constructs is to terminate execution of the script.
 * Shutdown functions will always be executed even if exit() is called.
 */
PH7_PRIVATE sxi32 PH7_CompileHalt(ph7_gen_state *pGen)
{
	sxi32 rc;
	SyToken *pDeref = PH7_ExprConstructDereferenced(pGen,pGen->pIn);
	if( pDeref ){
		/* `exit()->d`: php's grammar dereferences no exit() */
		rc = PH7_GenSyntaxError(&(*pGen),pDeref,0);
		pGen->pIn = pGen->pEnd;
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
	}
	/* Jump the die/exit keyword */
	pGen->pIn++;
	if( SySetUsed(&pGen->aTrivia) > 0 ){
		/* `exit #[A];`: the group stands where the `(` or the statement's end was
		 * wanted (php lists neither); `exit(#[A])` wanted a closure there */
		SyToken *pAt = pGen->pIn < pGen->pEnd ? pGen->pIn : PH7_ExprTokenInStream(pGen,pGen->pEnd);
		if( pAt && PH7_GenAttrStrayAt(pGen,pAt,0,&rc) ){
			pGen->pIn = pGen->pEnd;
			return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
		}
		if( &pGen->pIn[1] < pGen->pEnd && (pGen->pIn->nType & PH7_TK_LPAREN) && (pGen->pIn[1].nType & PH7_TK_RPAREN)
		 && PH7_GenOperandGroupRefused(pGen,&pGen->pIn[1],&rc) ){
			pGen->pIn = pGen->pEnd;
			return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
		}
	}
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_LPAREN) ){
		/* php 8.4's exit() is a function, and `exit(...)` a call to it: its
		 * ArgumentCountError (`exit(1, 2)`), its TypeError (`exit([])`), a
		 * spread, a named argument and `exit(...)`'s closure are php's, and
		 * `exit("a") . "b"` is a call whose result an operator never sees, not
		 * `exit` over `("a") . "b"`. Compile the statement as that expression. */
		pGen->pIn--;
		rc = PH7_CompileExpr(&(*pGen),0,0);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}else if( rc != SXERR_EMPTY ){
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_POP,1,0,0,0);
		}
		return SXRET_OK;
	}
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_SEMI) == 0 ){
		/* A bare `exit` an operator goes on from (`exit || f();`, `exit . "x";`):
		 * the expression, where the bare word is exit()'s call -- and a value
		 * written after it is the expression's syntax error (`exit 1;`) */
		pGen->pIn--;
		rc = PH7_CompileExpr(&(*pGen),0,0);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}else if( rc != SXERR_EMPTY ){
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_POP,1,0,0,0);
		}
		return SXRET_OK;
	}
	/* Emit the HALT instruction */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_HALT,0,0,0,0);
	return SXRET_OK;
}
/*
 * Compile the 'echo' language construct.
 */
/* Whether the cursor has run past the last token of the chunk's whole stream. */
static int GenStateAtStreamEnd(ph7_gen_state *pGen)
{
	SyToken *pBase;
	if( pGen->pTokenSet == 0 ){
		return 0;
	}
	pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
	return pGen->pIn >= &pBase[SySetUsed(pGen->pTokenSet)];
}
PH7_PRIVATE sxi32 PH7_CompileEcho(ph7_gen_state *pGen)
{
	SyToken *pTmp,*pNext = 0;
	sxu32 nLine = pGen->pIn->nLine;
	int nExpr = 0;      /* expressions actually compiled */
	int bExpectMore = 1;/* after 'echo' or a comma an expression is REQUIRED */
	sxi32 rc;
	/* Jump the 'echo' keyword */
	pGen->pIn++;
	/* Compile arguments one after one. php: a stray token in an echo list is
	 * `... expecting "," or ";"` — set the closer for each argument's compile. */
	pTmp = pGen->pEnd;
	{
	const char *zSaveEcho = pGen->zClauseCloser;
	while( SXRET_OK == PH7_GetNextExpr(pGen->pIn,pTmp,&pNext) ){
		if( pGen->pIn < pNext ){
			pGen->pEnd = pNext;
			pGen->zClauseCloser = "\",\" or \";\"";
			rc = PH7_CompileExpr(&(*pGen),EXPR_FLAG_RDONLY_LOAD/* Do not create variable if inexistant */,0);
			pGen->zClauseCloser = zSaveEcho;
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}else if( rc != SXERR_EMPTY ){
				/* Emit the consume instruction */
				PH7_VmEmitInstr(pGen->pVm,PH7_OP_CONSUME,1,0,0,0);
				/* php makes each argument an echo statement of its own, and each
				 * of those ticks under declare(ticks) */
				GenStateEmitTick(&(*pGen));
				nExpr++;
				bExpectMore = 0;
			}
		}
		/* Jump trailing commas (php: exactly one between expressions; a
		 * dangling or doubled comma is a parse error, enforced below) */
		while( pNext < pTmp && (pNext->nType & PH7_TK_COMMA) ){
			if( bExpectMore && PH7_GenOperandGroupRefused(pGen,pNext,&rc) ){
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;   /* `echo 1, #[A], 2;` */
			}
			if( bExpectMore ){
				/* two commas in a row */
				rc = PH7_GenCompileError(&(*pGen),E_PARSE,pNext->nLine,
					"syntax error, unexpected token \",\"");
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
			}
			bExpectMore = 1;
			pNext++;
		}
		pGen->pIn = pNext;
	}
	}
	/* Restore token stream */
	pGen->pEnd = pTmp;
	if( (nExpr == 0 || bExpectMore)
	 && PH7_GenOperandGroupRefused(pGen,pGen->pIn < pGen->pEnd ? pGen->pIn : 0,&rc) ){
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;   /* `echo #[A] ;` */
	}
	if( nExpr == 0 || bExpectMore ){
		/* `echo ;` or `echo expr, ;` — php rejects both, and names the end of the
		 * file when the list ran into it rather than into a `;` or a `?>`. A `{`
		 * still open stands bChunkAtEof down, but the file ended all the same:
		 * that is php's "Unclosed '{'", which the end-of-file report answers. */
		rc = (pGen->pIn >= pGen->pEnd && (pGen->bChunkAtEof
		       || (pGen->bChunkLast && GenStateAtStreamEnd(pGen))))
			? PH7_GenSyntaxError(&(*pGen),0,0)
			: PH7_GenCompileError(&(*pGen),E_PARSE,
				(pGen->pIn >= pGen->pEnd && !pGen->bChunkAtEof && pGen->nChunkCloseLine > 0) ? pGen->nChunkCloseLine : nLine,
				"syntax error, unexpected token \";\"");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
	}
	return SXRET_OK;
}
/*
 * Is a `static` NAME already declared in this list? The entries are either a
 * function's ph7_vm_func_static_var or the main script's SyString, and both begin
 * with the name (the stride says which). Names compare case-sensitively, as php's
 * variables do.
 */
static int GenStateStaticNameTaken(SySet *pSet,sxu32 nStride,const SyString *pName)
{
	const unsigned char *zBase = (const unsigned char *)SySetBasePtr(pSet);
	sxu32 n;
	for( n = 0 ; n < SySetUsed(pSet) ; n++ ){
		const SyString *pSeen = (const SyString *)&zBase[n * nStride];
		if( pSeen->nByte == pName->nByte && SyMemcmp(pSeen->zString,pName->zString,pName->nByte) == 0 ){
			return 1;
		}
	}
	return 0;
}
/*
 * Compile a `static` declarator's `= value` (pGen->pIn is on the `=`) into its own
 * program, pCode. TICKET 1433-014: Symisc extension to the PHP programming language
 * Static variable can take any complex expression including function call as their
 * initialization value (`static $var = foo(1,4+5,bar());`) -- php 8.3 agrees.
 * Answers SXERR_ABORT, SXERR_SYNTAX when the statement is to be skipped, or SXRET_OK.
 */
static sxi32 GenStateStaticInit(ph7_gen_state *pGen,ph7_vm_func *pFunc,SySet *pCode,sxu32 nLine)
{
	SyToken *pValStart;   /* where the value after `=` begins */
	GenBlock *pInitBlock;
	SySet *pInstrContainer;
	const char *zSaveCloser;
	sxi32 rc;
	pGen->pIn++; /* Jump the equal '=' sign */
	pValStart = pGen->pIn;
	/* The initializer is its own program: a `throw` in it must land at ITS end,
	 * and must not leave a fixup in the body's table pointing at this local
	 * container (the body fixes its throws long after this frame is gone). */
	rc = GenStateEnterBlock(&(*pGen),GEN_BLOCK_PROTECTED|GEN_BLOCK_FUNC,0,pFunc,&pInitBlock);
	if( rc != SXRET_OK ){
		PH7_GenCompileError(&(*pGen),E_ERROR,nLine,"Fatal, PH7 engine is running out of memory");
		return SXERR_ABORT;
	}
	/* Swap bytecode container */
	pInstrContainer = PH7_VmGetByteCodeContainer(pGen->pVm);
	PH7_VmSetByteCodeContainer(pGen->pVm,pCode);
	/* Compile the expression. EXPR_FLAG_COMMA_STATEMENT stops it at the first
	 * top-level comma so the declarator after it is left for the loop. A
	 * declarator that runs on is php's `expecting "," or ";"`. */
	zSaveCloser = pGen->zClauseCloser;
	pGen->zClauseCloser = "\",\" or \";\"";
	rc = PH7_CompileExpr(&(*pGen),EXPR_FLAG_COMMA_STATEMENT,0);
	pGen->zClauseCloser = zSaveCloser;
	/* Emit the done instruction */
	GenStateFixJumps(pGen->pCurrent,PH7_OP_THROW,PH7_VmInstrLength(pGen->pVm));
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_DONE,(rc != SXERR_EMPTY ? 1 : 0),0,0,0);
	/* Restore default bytecode container */
	PH7_VmSetByteCodeContainer(pGen->pVm,pInstrContainer);
	GenStateLeaveBlock(&(*pGen),0);
	if( rc == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	if( rc == SXERR_EMPTY ){
		/* `static $x = ;` -- php's parse error where the value should begin */
		rc = PH7_GenEmptyValueError(pGen,pValStart < pGen->pEnd ? pValStart : 0);
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	return SXRET_OK;
}
/*
 * Compile the static statement.
 * According to the PHP language reference
 *  Another important feature of variable scoping is the static variable.
 *  A static variable exists only in a local function scope, but it does not lose its value
 *  when program execution leaves this scope.
 *  Static variables also provide one way to deal with recursive functions.
 * Symisc eXtension.
 *  PH7 allow any complex expression to be associated with the static variable while
 *  the zend engine would allow only simple scalar value.
 *  Example
 *    static $myVar = "Welcome "." guest ".rand_str(3); //Valid under PH7/Generate error using the zend engine
 *    Refer to the official documentation for more information on this feature.
 */
PH7_PRIVATE sxi32 PH7_CompileStatic(ph7_gen_state *pGen)
{
	ph7_vm_func_static_var sStatic; /* Structure describing the static variable */
	ph7_vm_func *pFunc;             /* Enclosing function */
	GenBlock *pBlock;
	SyString *pName;
	char *zDup;
	sxu32 nLine;
	sxi32 rc;
	/* `static function () {}` / `static fn () =>` at statement position is an
	 * EXPRESSION statement (a bare static closure), not a static-variable
	 * declaration — hand it to the expression compiler (php accepts it). */
	if( &pGen->pIn[1] < pGen->pEnd && (pGen->pIn[1].nType & PH7_TK_KEYWORD)
	 && (SX_PTR_TO_INT(pGen->pIn[1].pUserData) == PH7_TKWRD_FUNCTION
	  || SX_PTR_TO_INT(pGen->pIn[1].pUserData) == PH7_TKWRD_FN) ){
		rc = PH7_CompileExpr(&(*pGen),0,0);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}else if( rc != SXERR_EMPTY ){
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_POP,1,0,0,0);
		}
		return SXRET_OK;
	}
	/* Jump the static keyword */
	nLine = pGen->pIn->nLine;
	pGen->pIn++;
	if( SySetUsed(&pGen->aTrivia) > 0 ){
		/* An attribute group in a static declaration: keyed to `static` it wanted
		 * a closure there (`#[A] static $s` names the `$s`); before a declarator
		 * it stands where the variable was wanted, after a declarator's name
		 * where its `=`, `,` or `;` was */
		SyToken *p = pGen->pIn;
		int bAfterComma = 0;
		if( PH7_GenAttrKeyedTo(pGen,&pGen->pIn[-1]) ){
			rc = PH7_GenSyntaxError(&(*pGen),p < pGen->pEnd ? p : 0,"\"function\" or \"fn\"");
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			goto Synchronize;
		}
		while( p < pGen->pEnd ){
			sxi32 nDepth = 0;
			if( PH7_GenAttrStrayAt(pGen,p,bAfterComma ? "variable" : "\"::\"",&rc)
			 || ( (p->nType & PH7_TK_DOLLAR) && &p[2] <= pGen->pEnd && (p[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD))
			   && PH7_GenAttrStrayAt(pGen,&p[2] < pGen->pEnd ? &p[2] : PH7_ExprTokenInStream(pGen,pGen->pEnd),"\",\" or \";\"",&rc) ) ){
				if( rc == SXERR_ABORT ){
					return SXERR_ABORT;
				}
				goto Synchronize;
			}
			for( ; p < pGen->pEnd ; p++ ){
				if( p->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
					nDepth++;
				}else if( p->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
					nDepth--;
				}else if( nDepth == 0 && (p->nType & (PH7_TK_COMMA|PH7_TK_SEMI)) ){
					break;
				}
			}
			if( p >= pGen->pEnd || (p->nType & PH7_TK_COMMA) == 0 ){
				break;
			}
			p++;
			bAfterComma = 1;
		}
	}
	/* Extract the enclosing function if any */
	pBlock = pGen->pCurrent;
	while( pBlock ){
		if( pBlock->iFlags & GEN_BLOCK_FUNC){
			break;
		}
		/* Point to the upper block */
		pBlock = pBlock->pParent;
	}
	if( pBlock == 0 ){
		/* Static statement,called outside of a function body,treat it as a simple variable.
		 * php's list form applies here too, so each declarator is compiled on its own
		 * and the comma is stepped over rather than reaching the expression parser
		 * (which has no comma operator). */
		int bAfterComma = 0;
		for(;;){
			if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_DOLLAR) == 0 ){
				/* php: `static FOO;` is a syntax error naming FOO and expecting "::"
				 * (the parser is still open to `static::` at that point) -- and
				 * after a comma, where only another declarator can follow,
				 * expecting a variable. */
				rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn < pGen->pEnd ? pGen->pIn : 0,
					bAfterComma ? "variable" : "\"::\"");
				if( rc == SXERR_ABORT ){
					return SXERR_ABORT;
				}
				goto Synchronize;
			}
			if( &pGen->pIn[1] < pGen->pEnd && (pGen->pIn[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
				PH7_GenNoteCvName(pGen,&pGen->pIn[1]);   /* `static $s` names a CV */
				if( pGen->pIn[1].sData.nByte == sizeof("this")-1
				 && SyMemcmp(pGen->pIn[1].sData.zString,"this",sizeof("this")-1) == 0 ){
					/* as in a function: `$this` is no slot a static may own */
					rc = PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn[1].nLine,
						"Cannot use $this as static variable");
					if( rc == SXERR_ABORT ){
						return SXERR_ABORT;
					}
					if( pGen->bFatalHeld ){
						pGen->bFatalArmed = 1;
					}
				}else if( GenStateStaticNameTaken(&pGen->aMainStatic,sizeof(SyString),&pGen->pIn[1].sData) ){
					/* the main script's statics are one list, as a function's are */
					rc = PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn[1].nLine,
						"Duplicate declaration of static variable $%z",&pGen->pIn[1].sData);
					if( rc == SXERR_ABORT ){
						return SXERR_ABORT;
					}
					if( pGen->bFatalHeld ){
						pGen->bFatalArmed = 1;
					}
				}else{
					SySetPut(&pGen->aMainStatic,(const void *)&pGen->pIn[1].sData);
				}
				if( &pGen->pIn[2] < pGen->pEnd
				 && (pGen->pIn[2].nType & (PH7_TK_EQUAL|PH7_TK_COMMA|PH7_TK_SEMI)) == 0 ){
					/* A declarator is `$name` or `$name = value`, here as in a
					 * function: `static $i ++` is php's error at the `++` */
					rc = PH7_GenSyntaxError(&(*pGen),&pGen->pIn[2],"\",\" or \";\"");
					if( rc == SXERR_ABORT ){
						return SXERR_ABORT;
					}
					goto Synchronize;
				}
			}
			if( &pGen->pIn[1] < pGen->pEnd && (pGen->pIn[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
				/* A real static of the script (or of the included file, or the
				 * eval'd code): php gives every compiled unit its own, initialized
				 * the FIRST time the statement runs and kept from then on -- a
				 * plain assignment re-ran the initializer on every pass, so a
				 * `static $n = 0;` in a top-level loop never counted. The
				 * structure rides on the instruction, not on whatever function's
				 * frame an include may run in. */
				ph7_vm_func_static_var *pMain;
				SyString *pMName = &pGen->pIn[1].sData;
				pMain = (ph7_vm_func_static_var *)SyMemBackendAlloc(&pGen->pVm->sAllocator,
					sizeof(ph7_vm_func_static_var));
				/* the interned spelling: the frame the statement runs in keys the
				 * variable under it, and keeps it after the unit is gone */
				zDup = (char *)PH7_GenInternVarName(&(*pGen),pMName);
				if( pMain == 0 || zDup == 0 ){
					PH7_GenCompileError(&(*pGen),E_ERROR,nLine,"Fatal, PH7 engine is running out of memory");
					return SXERR_ABORT;
				}
				SySetInit(&pMain->aByteCode,&pGen->pVm->sAllocator,sizeof(VmInstr));
				pMain->nIdx = SXU32_HIGH;
				SyStringInitFromBuf(&pMain->sName,zDup,pMName->nByte);
				pGen->pIn += 2; /* the `$` and the name */
				if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_EQUAL) ){
					rc = GenStateStaticInit(&(*pGen),0,&pMain->aByteCode,nLine);
					if( rc == SXERR_ABORT ){
						return SXERR_ABORT;
					}else if( rc != SXRET_OK ){
						goto Synchronize;
					}
				}
				PH7_VmEmitInstr(pGen->pVm,PH7_OP_STATIC,0,0,(void *)pMain,0);
			}else{
				/* Compile the expression holding the variable */
				/* A declarator that runs on is php's `expecting "," or ";"`. */
				const char *zSaveCloser = pGen->zClauseCloser;
				pGen->zClauseCloser = "\",\" or \";\"";
				rc = PH7_CompileExpr(&(*pGen),EXPR_FLAG_COMMA_STATEMENT,0);
				pGen->zClauseCloser = zSaveCloser;
				if( rc == SXERR_ABORT ){
					return SXERR_ABORT;
				}else if( rc != SXERR_EMPTY ){
					/* Emit the POP instruction */
					PH7_VmEmitInstr(pGen->pVm,PH7_OP_POP,1,0,0,0);
				}
			}
			if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_COMMA) == 0 ){
				break;
			}
			pGen->pIn++; /* Jump the comma and take the next declarator */
			bAfterComma = 1;
		}
		return SXRET_OK;
	}
	pFunc = (ph7_vm_func *)pBlock->pUserData;
	/* php declares a LIST here -- `static $a, $b = 2, $c;` -- each element its own
	 * slot with its own optional initializer. PHL took the first declarator and
	 * then refused the comma (`static: Unexpected token ','`), which is a fatal on
	 * an everyday spelling: two counters in one statement is how the construct is
	 * usually written. */
Declarator:
	/* Make sure we are dealing with a valid statement */
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_DOLLAR) == 0 || &pGen->pIn[1] >= pGen->pEnd ||
		(pGen->pIn[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0 || !PH7_TokenFollowsDollar(&pGen->pIn[1]) ){
			/* php: `static FOO;` is a syntax error naming FOO and expecting "::"
			 * (the parser is still open to `static::` at that point) -- and after
			 * a comma, where only a declarator can follow, expecting a variable. */
			rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn < pGen->pEnd ? pGen->pIn : 0,
				(pGen->pIn[-1].nType & PH7_TK_COMMA) ? "variable" : "\"::\"");
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			goto Synchronize;
	}
	pGen->pIn++;
	/* Extract variable name */
	pName = &pGen->pIn->sData;
	PH7_GenNoteCvName(pGen,pGen->pIn);   /* `static $s` names a CV */
	/* php refuses `static $this;` at the declaration — the name is not a slot a
	 * function may own. */
	if( pName->nByte == sizeof("this")-1
	 && SyMemcmp((const void *)pName->zString,(const void *)"this",sizeof("this")-1) == 0 ){
		rc = PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn->nLine,
			"Cannot use $this as static variable");
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		goto Synchronize;
	}
	if( GenStateStaticNameTaken(&pFunc->aStatic,sizeof(ph7_vm_func_static_var),pName)
	 || ( (pFunc->iFlags & VM_FUNC_ARROW) == 0
	   && GenStateStaticNameTaken(&pFunc->aClosureEnv,sizeof(ph7_vm_func_closure_env),pName) ) ){
		/* `static $s; ... static $s;` in one body: php's compile fatal at the second
		 * (the declarator is still read: a syntax error in it is php's answer) -- and
		 * a closure's `use ($s)` already declared it, the same way */
		rc = PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn->nLine,
			"Duplicate declaration of static variable $%z",pName);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		if( pGen->bFatalHeld ){
			pGen->bFatalArmed = 1;
		}
	}
	pGen->pIn++; /* Jump the var name */
	if( pGen->pIn < pGen->pEnd
	 && (pGen->pIn->nType & (PH7_TK_SEMI/*';'*/|PH7_TK_EQUAL/*'='*/|PH7_TK_COMMA/*','*/)) == 0 ){
		/* php's parser: the declarator is over, so only "," or ";" goes on. */
		rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,"\",\" or \";\"");
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		goto Synchronize;
	}
	/* Initialize the structure describing the static variable */
	SySetInit(&sStatic.aByteCode,&pGen->pVm->sAllocator,sizeof(VmInstr));
	sStatic.nIdx = SXU32_HIGH; /* Not yet created */
	/* Duplicate variable name */
	zDup = SyMemBackendStrDup(&pGen->pVm->sAllocator,pName->zString,pName->nByte);
	if( zDup == 0 ){
		PH7_GenCompileError(&(*pGen),E_ERROR,nLine,"Fatal, PH7 engine is running out of memory");
		return SXERR_ABORT;
	}
	SyStringInitFromBuf(&sStatic.sName,zDup,pName->nByte);
	/* Check if we have an expression to compile */
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_EQUAL) ){
		rc = GenStateStaticInit(&(*pGen),pFunc,&sStatic.aByteCode,nLine);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}else if( rc != SXRET_OK ){
			goto Synchronize;
		}
	}
	/* Finally save the compiled static variable in the appropriate container, and
	 * bind it where the statement runs */
	SySetPut(&pFunc->aStatic,(const void *)&sStatic);
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_STATIC,0,(sxi32)SySetUsed(&pFunc->aStatic) - 1,0,0);
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_COMMA) ){
		pGen->pIn++; /* Jump the comma and take the next declarator */
		goto Declarator;
	}
	return SXRET_OK;
Synchronize:
	/* Synchronize with the first semi-colon ';',so we can avoid compiling this erroneous
	 * statement.
	 */
	while(pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_SEMI) ==  0 ){
		pGen->pIn++;
	}
	return SXRET_OK;
}
/*
 * Compile the var statement.
 * Symisc Extension:
 *      var statement can be used outside of a class definition.
 */
PH7_PRIVATE sxi32 PH7_CompileVar(ph7_gen_state *pGen)
{
	/* `var` is a PROPERTY modifier and nothing else. A class body's `var $x;`
	 * is compiled by compile_class.c, never here, so reaching this statement
	 * handler means `var` appeared outside a class — which php rejects as a
	 * parse error. PHL used to compile it as an ordinary expression statement,
	 * so top-level `var $x = 1;` silently ran (a Symisc extension). */
	PH7_GenSyntaxError(&(*pGen),pGen->pIn,PH7_GenStrayStatementTail(&(*pGen)));
	return SXERR_ABORT;
}
/*
 * Namespace-qualify a literal in-place for CALL/NEW instructions.
 * Resolution: use imports -> current NS prefix. The VM handles global fallback.
 * Only rewrites unqualified names (no backslash) when a namespace is active.
 */
/*
 * Namespace-qualify a name for CALL/NEW/instanceof instructions.
 * Instead of mutating the interned literal (which would corrupt the literal
 * hash and any shared references), this creates a new literal entry with the
 * qualified name and updates the instruction's operand index.
 *
 * Resolution order:
 *   1. Check the given import table (pImports) — matches even outside namespaces.
 *   2. If no import matches and a namespace is active, prepend the current NS.
 *   3. Otherwise return the original literal index unchanged.
 *
 * If pFromImport is non-NULL, *pFromImport is set to 1 when the resolution
 * came from an import (step 1) and 0 otherwise.
 * Returns the (possibly new) literal index.
 */
PH7_PRIVATE sxu32 GenStateNsQualifyName(ph7_gen_state *pGen,sxu32 nOrigIdx,SyHash *pImports,int *pFromImport)
{
	ph7_value *pLit;
	const char *zLit;
	SyString sQualified;
	sxu32 nLit;
	sxu32 k;
	sxu32 nNewIdx;
	int hasNsSep;
	SyHashEntry *pImport;
	ph7_value *pNew;
	if( pFromImport ){
		*pFromImport = 0;
	}
	pLit = (ph7_value *)SySetAt(&pGen->pVm->aLitObj,nOrigIdx);
	if( !pLit || !(pLit->iFlags & MEMOBJ_STRING) || SyBlobLength(&pLit->sBlob) == 0 ){
		return nOrigIdx;
	}
	zLit = (const char *)SyBlobData(&pLit->sBlob);
	nLit = (sxu32)SyBlobLength(&pLit->sBlob);
	/* Skip if already qualified (contains backslash) */
	hasNsSep = 0;
	for( k = 0; k < nLit; k++ ){
		if( zLit[k] == '\\' ){ hasNsSep = 1; break; }
	}
	if( hasNsSep ){
		return nOrigIdx;
	}
	/* Check use imports first (works even outside namespaces) */
	SyBlobReset(&pGen->sWorker);
	pImport = SyHashGet(pImports,(const void *)zLit,nLit);
	if( pImport ){
		const char *zFQN = (const char *)pImport->pUserData;
		SyBlobAppend(&pGen->sWorker,zFQN,SyStrlen(zFQN));
		if( pFromImport ){
			*pFromImport = 1;
		}
	}else{
		if( SyBlobLength(&pGen->sNamespace) == 0 ){
			return nOrigIdx; /* Not in a namespace and no import match */
		}
		/* Prepend current namespace */
		SyBlobAppend(&pGen->sWorker,SyBlobData(&pGen->sNamespace),SyBlobLength(&pGen->sNamespace));
		SyBlobAppend(&pGen->sWorker,"\\",1);
		SyBlobAppend(&pGen->sWorker,zLit,nLit);
	}
	/* Look up or create a new literal for the qualified name */
	SyStringInitFromBuf(&sQualified,(const char *)SyBlobData(&pGen->sWorker),SyBlobLength(&pGen->sWorker));
	if( SXRET_OK == GenStateFindLiteral(&(*pGen),&sQualified,&nNewIdx) ){
		return nNewIdx; /* Already interned */
	}
	pNew = PH7_ReserveConstObj(pGen->pVm,&nNewIdx);
	if( pNew == 0 ){
		return nOrigIdx; /* OOM, fall back to original */
	}
	PH7_MemObjInitFromString(pGen->pVm,pNew,&sQualified);
	GenStateInstallLiteral(&(*pGen),pNew,nNewIdx);
	return nNewIdx;
}
/*
 * Resolve a class/function name at compile time through use imports and current namespace.
 * Writes the resolved FQN into pOut. Caller must release pOut.
 */
PH7_PRIVATE void GenStateResolveName(ph7_gen_state *pGen,const SyString *pName,SyBlob *pOut)
{
	SyHashEntry *pImport;
	const char *zName = pName->zString;
	sxu32 nName = pName->nByte;
	sxu32 nFirst = 0;
	if( nName > 0 && zName[0] == '\\' ){
		/* `\A\T` is fully qualified already */
		SyBlobAppend(pOut,&zName[1],nName-1);
		return;
	}
	if( nName > sizeof("namespace") && zName[sizeof("namespace")-1] == '\\'
	 && SyStrnicmp(zName,"namespace",sizeof("namespace")-1) == 0 ){
		/* `namespace\T` is the current namespace's T, no import applied */
		if( SyBlobLength(&pGen->sNamespace) > 0 ){
			SyBlobAppend(pOut,SyBlobData(&pGen->sNamespace),SyBlobLength(&pGen->sNamespace));
			SyBlobAppend(pOut,"\\",1);
		}
		SyBlobAppend(pOut,&zName[sizeof("namespace")],nName-sizeof("namespace"));
		return;
	}
	/* php resolves a name through use-imports on its LEADING segment: an
	 * unqualified `C` maps the whole name (`use X\C;` -> X\C), while a QUALIFIED
	 * `A\B\C` maps just `A` (`use X\A;` -> X\A\B\C) and keeps the `\B\C` tail.
	 * The old code looked up the whole qualified string (which never matches a
	 * single-segment import alias) and then blindly prefixed the current
	 * namespace, so `use PHPUnit\Framework; extends Framework\TestCase` resolved
	 * to Ns\Framework\TestCase. Mirror GenStateResolveNamespaceLiteral here. */
	while( nFirst < nName && zName[nFirst] != '\\' ){ nFirst++; }
	pImport = SyHashGet(&pGen->hUseImports,(const void *)zName,nFirst);
	if( pImport ){
		const char *zFQN = (const char *)pImport->pUserData;
		SyBlobAppend(pOut,zFQN,SyStrlen(zFQN));
		SyBlobAppend(pOut,zName + nFirst,nName - nFirst); /* the \B\C tail, if any */
		return;
	}
	/* Prepend current namespace if active */
	if( SyBlobLength(&pGen->sNamespace) > 0 ){
		SyBlobAppend(pOut,SyBlobData(&pGen->sNamespace),SyBlobLength(&pGen->sNamespace));
		SyBlobAppend(pOut,"\\",1);
	}
	SyBlobAppend(pOut,zName,nName);
}
/*
 * Build a fully-qualified name by prepending the current namespace to a short name.
 * If no namespace is active, pOut receives a copy of the short name.
 * The caller must release pOut when done.
 */
PH7_PRIVATE void GenStateBuildFQN(ph7_gen_state *pGen,const SyString *pName,SyBlob *pOut)
{
	if( SyBlobLength(&pGen->sNamespace) > 0 ){
		SyBlobAppend(pOut,SyBlobData(&pGen->sNamespace),SyBlobLength(&pGen->sNamespace));
		SyBlobAppend(pOut,"\\",1);
	}
	SyBlobAppend(pOut,pName->zString,pName->nByte);
}
/*
 * TRUE when pB starts exactly where pA ends. The tokenizer drops whitespace, so
 * source offsets are the only record of it — and php's qualified-name token
 * (`{LABEL}("\\"{LABEL})+`) is matched by its LEXER, which means the `\` has to
 * be glued: `private\Q` is one name, `private \Q` is a modifier and a type, and
 * only this test tells the two apart.
 */
PH7_PRIVATE int GenStateTokensGlued(SyToken *pA,SyToken *pB)
{
	return pA->sData.zString + pA->sData.nByte == pB->sData.zString;
}
/*
 * php's `namespace\X` NAME OPERATOR (5.3): a leading `namespace` keyword glued to
 * a `\` names the CURRENT namespace, and the whole name is then FULLY QUALIFIED —
 * `namespace\X` inside `namespace B;` is `\B\X`, and plain `\X` at global scope.
 * php's lexer matches it as one token (T_NAME_RELATIVE, `"namespace"("\\"{LABEL})+`,
 * case-insensitively), so the `\` must be GLUED to the keyword: `namespace \X` is a
 * php parse error, and this mirrors that by comparing source offsets.
 *
 * This predicate only RECOGNIZES the operator (it consumes nothing), which is what
 * the statement dispatcher needs to tell `namespace\X::m();` from a namespace
 * DECLARATION; GenStateNsRelPrefix below is what the name collectors call.
 */
PH7_PRIVATE int GenStateIsNsRelName(SyToken *pIn,SyToken *pEnd)
{
	if( pIn >= pEnd || (pIn->nType & PH7_TK_KEYWORD) == 0
	 || (sxu32)SX_PTR_TO_INT(pIn->pUserData) != PH7_TKWRD_NAMESPACE ){
		return 0;
	}
	if( &pIn[1] >= pEnd || (pIn[1].nType & PH7_TK_NSSEP) == 0 ){
		return 0;
	}
	if( &pIn[2] >= pEnd || (pIn[2].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0 ){
		return 0; /* php's T_NAME_RELATIVE needs at least one segment after the `\` */
	}
	return GenStateTokensGlued(pIn,&pIn[1]);
}
/*
 * Consume a leading `namespace\` (see GenStateIsNsRelName) at *ppIn and seed pOut
 * with the current namespace plus its separator — nothing at global scope, where
 * the bare name already IS the FQN. Returns TRUE when it fired, and the caller
 * must then treat the name it goes on to collect as ABSOLUTE: no `use` import may
 * apply to it, and the current namespace is already in place.
 */
PH7_PRIVATE int GenStateNsRelPrefix(ph7_gen_state *pGen,SyToken **ppIn,SyToken *pEnd,SyBlob *pOut)
{
	SyToken *pIn = *ppIn;
	if( !GenStateIsNsRelName(pIn,pEnd) ){
		return 0;
	}
	if( SyBlobLength(&pGen->sNamespace) > 0 ){
		SyBlobAppend(pOut,SyBlobData(&pGen->sNamespace),SyBlobLength(&pGen->sNamespace));
		SyBlobAppend(pOut,"\\",1);
	}
	*ppIn = &pIn[2];
	return 1;
}
/*
 * Compile a namespace statement
 * According to the PHP language reference manual
 *  What are namespaces? In the broadest definition namespaces are a way of encapsulating items.
 *  This can be seen as an abstract concept in many places. For example, in any operating system
 *  directories serve to group related files, and act as a namespace for the files within them.
 *  As a concrete example, the file foo.txt can exist in both directory /home/greg and in /home/other
 *  but two copies of foo.txt cannot co-exist in the same directory. In addition, to access the foo.txt
 *  file outside of the /home/greg directory, we must prepend the directory name to the file name using
 *  the directory separator to get /home/greg/foo.txt. This same principle extends to namespaces in the
 *  programming world.
 *  In the PHP world, namespaces are designed to solve two problems that authors of libraries and applications
 *  encounter when creating re-usable code elements such as classes or functions:
 *  Name collisions between code you create, and internal PHP classes/functions/constants or third-party
 *  classes/functions/constants.
 *  Ability to alias (or shorten) Extra_Long_Names designed to alleviate the first problem, improving
 *  readability of source code.
 *  PHP Namespaces provide a way in which to group related classes, interfaces, functions and constants.
 *  Here is an example of namespace syntax in PHP:
 *       namespace my\name; // see "Defining Namespaces" section
 *       class MyClass {}
 *       function myfunction() {}
 *       const MYCONST = 1;
 *       $a = new MyClass;
 *       $c = new \my\name\MyClass;
 *       $a = strlen('hi');
 *       $d = namespace\MYCONST;
 *       $d = __NAMESPACE__ . '\MYCONST';
 *       echo constant($d);
 * NOTE
 *  AS OF THIS VERSION NAMESPACE SUPPORT IS DISABLED. IF YOU NEED A WORKING VERSION THAT IMPLEMENT
 *  NAMESPACE,PLEASE CONTACT SYMISC SYSTEMS VIA contact@symisc.net.
 */
/*
 * Return a PHP-style type name for a token, used in parse error messages.
 */
PH7_PRIVATE const char * TokenTypeName(sxu32 nType)
{
	if( nType & PH7_TK_INTEGER ){ return "integer"; }
	if( nType & PH7_TK_REAL ){ return "float"; }
	if( nType & (PH7_TK_DSTR|PH7_TK_SSTR|PH7_TK_HEREDOC|PH7_TK_NOWDOC) ){ return "string"; }
	/* php's parse errors call a reserved word a "token", never a "keyword" — the
	 * word only ever appears in ITS vocabulary as `unexpected token "while"`. */
	if( nType & PH7_TK_KEYWORD ){ return "token"; }
	if( nType & PH7_TK_FQNAME ){ return "fully qualified name"; }
	if( nType & PH7_TK_ID ){ return "identifier"; }
	if( nType & PH7_TK_DOLLAR ){ return "variable"; }
	return "token";
}
PH7_PRIVATE sxi32 PH7_CompileNamespace(ph7_gen_state *pGen)
{
	SyBlob sName;
	sxu32 nLine;
	sxi32 rc;
	int bBracket;
	int bFirst;
	nLine = pGen->pIn->nLine;
	/* A top statement only: elsewhere this reached the first-statement rule
	 * and compile-fataled where php fails to parse. */
	if( !GenStateAtTopStatement(&(*pGen)) ){
		int iBrace = 0;
		rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,pGen->pCurrent->zInnerTail);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		/* Recover past the whole declaration, a braced body included, and never
		 * past the brace that closes the enclosing block. */
		for( pGen->pIn++ ; pGen->pIn < pGen->pEnd ; pGen->pIn++ ){
			if( pGen->pIn->nType & PH7_TK_OCB ){
				iBrace++;
			}else if( pGen->pIn->nType & PH7_TK_CCB ){
				if( iBrace == 0 ){
					break;
				}
				if( --iBrace == 0 ){
					pGen->pIn++;
					break;
				}
			}else if( iBrace == 0 && (pGen->pIn->nType & PH7_TK_SEMI) ){
				break;
			}
		}
		return SXRET_OK;
	}
	pGen->pIn++; /* Jump the 'namespace' keyword */
	{
		/* `namespace #[A] N`, `namespace N #[A] {`: no attribute group goes in the
		 * header, and php's parser names it wanting the `{` */
		SyToken *pT;
		for( pT = pGen->pIn ; pT < pGen->pEnd ; pT++ ){
			if( (pT[-1].nType & PH7_TK_NSSEP) && PH7_GenAttrKeyedTo(pGen,pT) ){
				break;   /* (`A\#[B]`: the name's dangling `\` is php's error first) */
			}
			if( PH7_GenAttrStrayAt(pGen,pT,"\"{\"",&rc) ){
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
			}
			if( (pT->nType & (PH7_TK_OCB|PH7_TK_SEMI))
			 || ( (pT->nType & (PH7_TK_NSSEP|PH7_TK_ID|PH7_TK_KEYWORD)) == 0
			   || ((pT->nType & PH7_TK_KEYWORD) && PH7_ReservedWordKind(pT) != PH7_RSV_NONE) ) ){
				break;   /* (the header ends with its name: `namespace N function` is the word's) */
			}
		}
	}
	/* php's grammar has three shapes -- `namespace NAME;`, `namespace NAME { }`
	 * and `namespace { }` -- and a bare `namespace;` is none of them. */
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_SEMI) ){
		rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn < pGen->pEnd ? pGen->pIn : 0,"\"{\"");
		return ( rc == SXERR_ABORT ) ? SXERR_ABORT : SXRET_OK;
	}
	if( PH7_TokIsHaltCompiler(pGen->pIn)
	 && !(&pGen->pIn[1] < pGen->pEnd && (pGen->pIn[1].nType & PH7_TK_NSSEP)) ){
		/* `namespace __halt_compiler;`: the one word that is no name (a qualified
		 * `__halt_compiler\A` is one name token to php) */
		rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,"\"{\"");
		return ( rc == SXERR_ABORT ) ? SXERR_ABORT : SXRET_OK;
	}
	if( pGen->pIn->sData.nByte == sizeof("namespace")-1
	 && SyStrnicmp(pGen->pIn->sData.zString,"namespace",sizeof("namespace")-1) == 0
	 && &pGen->pIn[1] < pGen->pEnd && (pGen->pIn[1].nType & PH7_TK_NSSEP)
	 && GenStateTokensGlued(pGen->pIn,&pGen->pIn[1]) ){
		/* `namespace namespace\A;` -- a namespace-relative name, where the
		 * grammar wants a plain one: php names the whole token */
		rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,"\"{\"");
		return ( rc == SXERR_ABORT ) ? SXERR_ABORT : SXRET_OK;
	}
	SyBlobInit(&sName,&pGen->pVm->sAllocator);
	if( pGen->pIn->nType & PH7_TK_NSSEP ){
		/* `namespace \A;` -- php lexed a fully-qualified name where its grammar
		 * wants a plain one, and names the whole token. */
		SyBlobAppend(&sName,"\\",1);
		pGen->pIn++;
		while( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & (PH7_TK_NSSEP|PH7_TK_ID|PH7_TK_KEYWORD)) ){
			if( pGen->pIn->nType & PH7_TK_NSSEP ){
				SyBlobAppend(&sName,"\\",1);
			}else{
				SyBlobAppend(&sName,pGen->pIn->sData.zString,pGen->pIn->sData.nByte);
			}
			pGen->pIn++;
		}
		rc = PH7_GenCompileError(&(*pGen),E_PARSE,nLine,
			"syntax error, unexpected fully qualified name \"%.*s\", expecting \"{\"",
			(int)SyBlobLength(&sName),(const char *)SyBlobData(&sName));
		SyBlobRelease(&sName);
		return ( rc == SXERR_ABORT ) ? SXERR_ABORT : SXRET_OK;
	}
	/* Collect the namespace path: namespace Foo\Bar\Baz. A `\` that is not glued
	 * to a following segment is not a separator token any more (the lexer hands
	 * it over as php's bare T_NS_SEPARATOR), so `namespace A\ B;` and `A\;` stop
	 * here and are named below the way php names them. */
	{
		int bWantSegment = 1; /* a name segment may only open the path or follow a `\` */
		while( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & (PH7_TK_NSSEP|PH7_TK_ID|PH7_TK_KEYWORD)) ){
			if( pGen->pIn->nType & PH7_TK_NSSEP ){
				if( SyBlobLength(&sName) > 0 ){
					SyBlobAppend(&sName,"\\",1);
				}
				bWantSegment = 1;
			}else{
				if( !bWantSegment ){
					/* `namespace namespace N;`: a second name with no separator
					 * before it is the token php's parser stops on, below */
					break;
				}
				SyBlobAppend(&sName,pGen->pIn->sData.zString,pGen->pIn->sData.nByte);
				bWantSegment = 0;
			}
			pGen->pIn++;
		}
	}
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & (PH7_TK_SEMI|PH7_TK_OCB)) == 0 ){
		/* The shared helper names the token as php does: a variable WITH its name
		 * (`$x`, not `$`), a string by its quoting. */
		rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,"\"{\"");
		SyBlobRelease(&sName);
		return ( rc == SXERR_ABORT ) ? SXERR_ABORT : SXRET_OK;
	}
	bBracket = ( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_OCB) ) ? 1 : 0;
	if( SyBlobLength(&sName) == sizeof("namespace")-1
	 && SyStrnicmp((const char *)SyBlobData(&sName),"namespace",sizeof("namespace")-1) == 0 ){
		/* php's zend_compile_namespace refuses the one name its own keyword spells */
		rc = PH7_GenCompileError(&(*pGen),E_ERROR,nLine,"Cannot use '%.*s' as namespace name",
			(int)SyBlobLength(&sName),(const char *)SyBlobData(&sName));
		SyBlobRelease(&sName);
		return ( rc == SXERR_ABORT ) ? SXERR_ABORT : SXRET_OK;
	}
	/* php's zend_compile_namespace, in its order: the two forms never mix in one
	 * file, a block never nests, and the FIRST declaration of either form must be
	 * the first statement -- declares and empty statements aside. */
	rc = SXRET_OK;
	if( !pGen->bNsBracketed ){
		if( pGen->bNsNamed && bBracket ){
			rc = PH7_GenCompileError(&(*pGen),E_ERROR,nLine,
				"Cannot mix bracketed namespace declarations with unbracketed namespace declarations");
		}
	}else if( !bBracket ){
		rc = PH7_GenCompileError(&(*pGen),E_ERROR,nLine,
			"Cannot mix bracketed namespace declarations with unbracketed namespace declarations");
	}else if( pGen->bNsNamed || pGen->bInNsBlock ){
		rc = PH7_GenCompileError(&(*pGen),E_ERROR,nLine,"Namespace declarations cannot be nested");
	}
	if( rc == SXERR_ABORT ){
		SyBlobRelease(&sName);
		return SXERR_ABORT;
	}
	bFirst = ( (!bBracket && !pGen->bNsNamed) || (bBracket && !pGen->bNsBracketed) );
	if( bFirst && pGen->bStrictTypesLocked ){
		rc = PH7_GenCompileError(&(*pGen),E_ERROR,nLine,
			"Namespace declaration statement has to be the very first statement or after any declare call in the script");
		if( rc == SXERR_ABORT ){
			SyBlobRelease(&sName);
			return SXERR_ABORT;
		}
	}
	/* Switch namespace and clear the previous imports, and with them the names
	 * declared so far (zend_reset_import_tables cleans seen_symbols too) */
	SyBlobReset(&pGen->sNamespace);
	GenStateResetUseImports(&(*pGen),pGen->pVm);
	GenStateResetSeenSymbols(&(*pGen),pGen->pVm);
	if( SyBlobLength(&sName) > 0 ){
		SyBlobAppend(&pGen->sNamespace,SyBlobData(&sName),SyBlobLength(&sName));
	}
	pGen->bNsNamed = (sxi8)( SyBlobLength(&sName) > 0 );
	SyBlobRelease(&sName);
	/* A namespace statement is code for what follows: a declare after it is late. */
	pGen->bStrictTypesLocked = 1;
	if( pGen->bFatalHeld ){
		/* php verifies the namespaces once the whole file has parsed: a syntax
		 * error in the block after the header is its answer instead */
		pGen->bFatalArmed = 1;
	}
	if( bBracket ){
		pGen->bNsBracketed = 1;
		pGen->bInNsBlock = 1;
		pGen->nNsBraceLine = pGen->pIn < pGen->pEnd ? pGen->pIn->nLine : 0;
		pGen->bTopListNext = 1;
		rc = PH7_CompileBlock(&(*pGen),0);
		pGen->bInNsBlock = 0;
		/* php's zend_end_namespace: the block's close ends the namespace, and
		 * whatever comes after it outside a block is refused by the dispatcher. */
		SyBlobReset(&pGen->sNamespace);
		GenStateResetUseImports(&(*pGen),pGen->pVm);
		GenStateResetSeenSymbols(&(*pGen),pGen->pVm);
		pGen->bNsNamed = 0;
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
	}
	return SXRET_OK;
}
/*
 * Initialize the three use-import tables of a code generator.
 *
 * php resolves CLASS and FUNCTION imports case-INSENSITIVELY, like every other
 * name in those two families: `use A\Cee;` then `CEE::K`, `use A\Cee as Alias;`
 * then `ALIAS::K`, `use function A\eff;` then `EFF()`, and a wrong-case leading
 * segment of an imported namespace (`use A\B;` then `b\Cee::K`) all resolve.
 * So both tables fold through SyStrHash/SyStrnmicmp, exactly like hClass /
 * hMethod / hFunction.
 *
 * The CONST table stays BYTE-EXACT: php keeps constant names case-sensitive,
 * so `use const A\KAY;` followed by `kay` must remain an undefined constant.
 * That asymmetry is why the three tables exist separately.
 */
PH7_PRIVATE void GenStateInitUseImports(ph7_gen_state *pGen,ph7_vm *pVm)
{
	SyHashInit(&pGen->hUseImports,&pVm->sAllocator,SyStrHash,SyStrnmicmp);
	SyHashInit(&pGen->hUseFuncImports,&pVm->sAllocator,SyStrHash,SyStrnmicmp);
	SyHashInit(&pGen->hUseConstImports,&pVm->sAllocator,0,0);
}
/*
 * Release one of the generator's name tables together with the strings its
 * entries own. The import tables map an alias to a copy of the imported name,
 * the declared-name tables a copy to itself; both copies come from the table's
 * own allocator, and every reader copies the name out before the table changes,
 * so nothing outlives this. SyHashRelease frees the entries only: an eval() of a
 * `use` kept its imported name for the life of the run, one per compile, where
 * php keeps nothing.
 */
static void GenStateReleaseNameTable(SyHash *pHash)
{
	SyHashEntry *pEntry;
	if( pHash->pAllocator != 0 ){
		SyHashResetLoopCursor(pHash);
		while( (pEntry = SyHashGetNextEntry(pHash)) != 0 ){
			if( pEntry->pUserData ){
				SyMemBackendFree(pHash->pAllocator,pEntry->pUserData);
				pEntry->pUserData = 0;
			}
		}
	}
	SyHashRelease(pHash);
}
/*
 * Drop every import in scope, with the names the tables own.
 */
PH7_PRIVATE void GenStateReleaseUseImports(ph7_gen_state *pGen)
{
	GenStateReleaseNameTable(&pGen->hUseImports);
	GenStateReleaseNameTable(&pGen->hUseFuncImports);
	GenStateReleaseNameTable(&pGen->hUseConstImports);
}
/*
 * Drop every import currently in scope and start a fresh set (a namespace
 * switch clears imports).  Keeps the case rules of GenStateInitUseImports.
 */
PH7_PRIVATE void GenStateResetUseImports(ph7_gen_state *pGen,ph7_vm *pVm)
{
	GenStateReleaseUseImports(&(*pGen));
	GenStateInitUseImports(&(*pGen),&(*pVm));
}
/*
 * The DECLARED-name tables (classes, functions and constants declared so far in
 * this compile unit). php refuses an import whose name a declaration already took,
 * and the check is per COMPILE UNIT — a class declared by a file this one later
 * `require`s is invisible to it, because that file compiles after this one has
 * finished — and per NAMESPACE: a namespace switch clears them with the imports
 * (`namespace { class bar {} } namespace { use foo\bar; }` is accepted).
 */
PH7_PRIVATE void GenStateInitSeenSymbols(ph7_gen_state *pGen,ph7_vm *pVm)
{
	SyHashInit(&pGen->hSeenClass,&pVm->sAllocator,SyStrHash,SyStrnmicmp);
	SyHashInit(&pGen->hSeenFunc,&pVm->sAllocator,SyStrHash,SyStrnmicmp);
	SyHashInit(&pGen->hSeenConst,&pVm->sAllocator,0,0);
}
PH7_PRIVATE void GenStateReleaseSeenSymbols(ph7_gen_state *pGen)
{
	GenStateReleaseNameTable(&pGen->hSeenClass);
	GenStateReleaseNameTable(&pGen->hSeenFunc);
	GenStateReleaseNameTable(&pGen->hSeenConst);
}
PH7_PRIVATE void GenStateResetSeenSymbols(ph7_gen_state *pGen,ph7_vm *pVm)
{
	GenStateReleaseSeenSymbols(&(*pGen));
	GenStateInitSeenSymbols(&(*pGen),&(*pVm));
}
/*
 * Record one declared CLASS (iKind = 0), FUNCTION (1) or CONSTANT (2) FQN so a
 * later `use` in this compile unit can see that the name is taken.
 */
PH7_PRIVATE void GenStateRecordDeclaredName(ph7_gen_state *pGen,int iKind,const SyString *pFqn)
{
	SyHash *pHash = iKind == 2 ? &pGen->hSeenConst : iKind == 1 ? &pGen->hSeenFunc : &pGen->hSeenClass;
	char *zDup;
	if( pFqn->nByte < 1 || SyHashGet(pHash,pFqn->zString,pFqn->nByte) != 0 ){
		return;
	}
	zDup = SyMemBackendStrDup(&pGen->pVm->sAllocator,pFqn->zString,pFqn->nByte);
	if( zDup ){
		/* The blob the caller built is released on its way out, so the table owns
		 * a copy (freed with the table, like the import FQNs). */
		SyHashInsert(pHash,zDup,pFqn->nByte,zDup);
	}
}
/*
 * php refuses a DECLARATION whose short name a local `use` import already took:
 *
 *   use A\Cee;  class Cee {}    Cannot redeclare class B\Cee (previously declared as local import)
 *   use function A\eff;  function eff(){}
 *                               Cannot redeclare function B\eff() (previously declared as local import)
 *   use const A\KAY;  const KAY = 1;
 *                               Cannot declare const B\KAY because the name is already in use
 *
 * A SELF-import (`use B\Cee;` inside `namespace B;`) names this very declaration
 * and is a no-op, so it is exempt. iKind: 0 = class family (interface/trait/enum
 * included — php says "class" for all four), 1 = function, 2 = const.
 */
PH7_PRIVATE sxi32 GenStateGuardImportRedeclare(ph7_gen_state *pGen,int iKind,
	const SyString *pShort,const SyString *pFqn,sxu32 nLine)
{
	SyHash *pImports;
	SyHashEntry *pEntry;
	const char *zImported;
	sxu32 nImported;
	switch( iKind ){
		case 1:  pImports = &pGen->hUseFuncImports; break;
		case 2:  pImports = &pGen->hUseConstImports; break;
		default: pImports = &pGen->hUseImports; break;
	}
	pEntry = SyHashGet(pImports,(const void *)pShort->zString,pShort->nByte);
	if( pEntry == 0 ){
		return SXRET_OK;
	}
	zImported = (const char *)pEntry->pUserData;
	nImported = SyStrlen(zImported);
	if( nImported == pFqn->nByte
	 && (iKind == 2 ? SyMemcmp((const void *)zImported,(const void *)pFqn->zString,nImported) == 0
	                : SyStrnicmp(zImported,pFqn->zString,nImported) == 0) ){
		return SXRET_OK; /* the import IS this declaration */
	}
	if( iKind == 2 ){
		return PH7_GenCompileError(&(*pGen),E_ERROR,nLine,
			"Cannot declare const %z because the name is already in use",pFqn);
	}
	return PH7_GenCompileError(&(*pGen),E_ERROR,nLine,
		iKind == 1 ? "Cannot redeclare function %z() (previously declared as local import)"
		           : "Cannot redeclare class %z (previously declared as local import)",pFqn);
}
/*
 * TRUE when pTok is a PHL KEYWORD token that php's lexer nevertheless hands back
 * as a plain T_STRING. php reserves fewer words than PHL's table does, and the
 * `as` clause of a `use` accepts a T_STRING and nothing else — so `use A\Q as
 * integer;` is a legal (if odd) php import while `use A\Q as echo;` is a parse
 * error. These are exactly the type-NAME keywords: php spells its scalar types
 * with ordinary labels, and `self`/`parent` too (only `static` is a real token).
 */
static int GenStateKeywordIsPhpLabel(SyToken *pTok)
{
	sxu32 nKey;
	if( (pTok->nType & PH7_TK_KEYWORD) == 0 ){
		return 0;
	}
	nKey = (sxu32)(SX_PTR_TO_INT(pTok->pUserData));
	return nKey == PH7_TKWRD_BOOL || nKey == PH7_TKWRD_INT || nKey == PH7_TKWRD_FLOAT
		|| nKey == PH7_TKWRD_STRING || nKey == PH7_TKWRD_OBJECT
		|| nKey == PH7_TKWRD_SELF || nKey == PH7_TKWRD_PARENT;
}
/*
 * TRUE for the names php refuses to let a CLASS import occupy — zend's reserved
 * class names. Distinct from compile_func.c's GenStateIsReservedTypeWord, which
 * answers "is this word a built-in TYPE rather than a class name": that one also
 * covers the `boolean`/`integer`/`double` aliases, and php imports those happily
 * (`use A\boolean;` is accepted). Matched case-insensitively, like php.
 */
static int GenStateIsReservedClassName(const SyString *pName)
{
	static const char *azWords[] = {
		"self","parent","static","int","float","string","bool","array","object",
		"null","false","true","void","iterable","mixed","never","callable"
	};
	sxu32 i;
	for( i = 0 ; i < SX_ARRAYSIZE(azWords) ; i++ ){
		sxu32 n = (sxu32)SyStrlen(azWords[i]);
		if( pName->nByte == n && SyStrnicmp(pName->zString,azWords[i],n) == 0 ){
			return 1;
		}
	}
	return 0;
}
/*
 * Register one resolved `use` import: alias -> FQN, in the table its KIND owns
 * (iUseType: 0 = class, 1 = function, 2 = const).  Shared by the plain form
 * (`use A\Cee;`) and by each member of a group (`use A\{Cee, Dee};`).
 */
static sxi32 GenStateAddImport(
	ph7_gen_state *pGen,  /* Code generator state */
	int iUseType,         /* 0=class, 1=function, 2=const */
	SyBlob *pPath,        /* Fully qualified name being imported */
	SyString *pAlias,     /* Short name it is imported under */
	sxu32 nLine           /* Line of the 'use' keyword (for diagnostics) */
	)
{
	SyHash *pGenHash;   /* Compile-time import table */
	const char *zKind;  /* php's kind word in the "already in use" message */
	char *zDup;
	sxi32 rc;
	/* Select the target hash table based on import type. */
	switch( iUseType ){
		case 1:  pGenHash = &pGen->hUseFuncImports; break;
		case 2:  pGenHash = &pGen->hUseConstImports; break;
		default: pGenHash = &pGen->hUseImports; break;
	}
	/* php names the KIND of a non-class import in this message: "Cannot use
	 * function A\eff as eff …" / "Cannot use const A\KAY as KAY …". */
	zKind = iUseType == 1 ? "function " : iUseType == 2 ? "const " : "";
	/* A CLASS import may not take a reserved class name, however it got there:
	 * as the trailing segment (`use A\self;`) or as an explicit alias
	 * (`use A\Q as self;`). Only classes — `use function A\self;` and
	 * `use const A\self;` are both accepted by php. */
	if( iUseType == 0 && GenStateIsReservedClassName(pAlias) ){
		return PH7_GenCompileError(&(*pGen),E_ERROR,nLine,
			"Cannot use %.*s as %z because '%z' is a special class name",
			(int)SyBlobLength(pPath),(const char *)SyBlobData(pPath),pAlias,pAlias);
	}
	/* Check for duplicate import alias (per-type) */
	if( SyHashGet(pGenHash,pAlias->zString,pAlias->nByte) != 0 ){
		rc = PH7_GenCompileError(&(*pGen),E_ERROR,nLine,
			"Cannot use %s%.*s as %z because the name is already in use",
			zKind,(int)SyBlobLength(pPath),(const char *)SyBlobData(pPath),pAlias);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
	}
	/* …and refuses one whose name a DECLARATION in this compile unit already took
	 * (`class Cee {} use A\Cee;`), unless the import names that very declaration.
	 * The name an import occupies is the alias in the CURRENT namespace, which is
	 * what the seen tables key on. php asks it of a constant too, but looks the
	 * name up with the namespace LOWERCASED while the declaration recorded it as
	 * written (zend_compile_use against zend_compile_const_decl): `const bar = 1;
	 * use const foo\bar;` is refused at the top level and in `namespace ab;`,
	 * accepted in `namespace Ab;`. */
	if( iUseType == 2 ){
		SyBlob sTaken;
		sxu32 nNs = SyBlobLength(&pGen->sNamespace), i;
		SyBlobInit(&sTaken,&pGen->pVm->sAllocator);
		for( i = 0 ; i < nNs ; i++ ){
			char c = ((const char *)SyBlobData(&pGen->sNamespace))[i];
			c = (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
			SyBlobAppend(&sTaken,(const void *)&c,1);
		}
		if( nNs > 0 ){
			SyBlobAppend(&sTaken,"\\",1);
		}
		SyBlobAppend(&sTaken,pAlias->zString,pAlias->nByte);
		if( SyHashGet(&pGen->hSeenConst,SyBlobData(&sTaken),SyBlobLength(&sTaken)) != 0
		 && (SyBlobLength(&sTaken) != SyBlobLength(pPath)
			|| SyStrnicmp((const char *)SyBlobData(&sTaken),(const char *)SyBlobData(pPath),
				(sxu32)SyBlobLength(&sTaken)) != 0) ){
			rc = PH7_GenCompileError(&(*pGen),E_ERROR,nLine,
				"Cannot use %s%.*s as %z because the name is already in use",
				zKind,(int)SyBlobLength(pPath),(const char *)SyBlobData(pPath),pAlias);
			if( rc == SXERR_ABORT ){
				SyBlobRelease(&sTaken);
				return SXERR_ABORT;
			}
		}
		SyBlobRelease(&sTaken);
	}else{
		SyBlob sTaken;
		SyBlobInit(&sTaken,&pGen->pVm->sAllocator);
		GenStateBuildFQN(&(*pGen),pAlias,&sTaken);
		if( SyHashGet(iUseType == 1 ? &pGen->hSeenFunc : &pGen->hSeenClass,
				SyBlobData(&sTaken),SyBlobLength(&sTaken)) != 0
		 && (SyBlobLength(&sTaken) != SyBlobLength(pPath)
			|| SyStrnicmp((const char *)SyBlobData(&sTaken),(const char *)SyBlobData(pPath),
				(sxu32)SyBlobLength(&sTaken)) != 0) ){
			rc = PH7_GenCompileError(&(*pGen),E_ERROR,nLine,
				"Cannot use %s%.*s as %z because the name is already in use",
				zKind,(int)SyBlobLength(pPath),(const char *)SyBlobData(pPath),pAlias);
			if( rc == SXERR_ABORT ){
				SyBlobRelease(&sTaken);
				return SXERR_ABORT;
			}
		}
		SyBlobRelease(&sTaken);
	}
	/* Register the import: alias -> FQN. The table owns the copy of the name and
	 * frees it when it is released (GenStateReleaseNameTable). */
	zDup = SyMemBackendStrDup(&pGen->pVm->sAllocator,
		(const char *)SyBlobData(pPath),SyBlobLength(pPath));
	if( zDup ){
		/* All three kinds resolve entirely at COMPILE time — a const import is read
		 * by the OP_LOADC candidate builder (compile_node.c), so no runtime table
		 * is needed for it either. */
		SyHashInsert(pGenHash,pAlias->zString,pAlias->nByte,zDup);
	}
	return SXRET_OK;
}
/*
 * Collect one `\`-separated name into pOut (appending to whatever it holds, with
 * a separator when needed) and return its LAST segment token, or 0 when the
 * cursor is not on a name at all.
 */
static SyToken * GenStateCollectNsPath(ph7_gen_state *pGen,SyBlob *pOut)
{
	SyToken *pLast = 0;
	int bAfterSep = 0;   /* the token just consumed was a `\` */
	int bSegment = 0;    /* ...or a name segment: the next one needs a `\` first */
	while( pGen->pIn < pGen->pEnd ){
		if( pGen->pIn->nType & PH7_TK_NSSEP ){
			bAfterSep = ( pGen->pIn + 1 < pGen->pEnd
				&& GenStateTokensGlued(pGen->pIn,&pGen->pIn[1]) );
			bSegment = 0;
			pGen->pIn++;
			continue;
		}
		if( bSegment ){
			break;   /* `use A B;`: two names are two tokens, the second php's error */
		}
		if( (pGen->pIn->nType & PH7_TK_ID) == 0 ){
			/* php lexes a QUALIFIED name as one T_NAME_QUALIFIED token before it
			 * consults the keyword table, so every reserved word is a legal SEGMENT
			 * of it — `use A\Default\Q;`, `use Default\Q;`, `use A\as;` are all
			 * accepted — while a BARE reserved word is not a name at all
			 * (`use Default;` is a php parse error, and so is `use A\{Default};`).
			 * A `\` on one side or the other is exactly what separates the two, and
			 * it must be the IMMEDIATE neighbour: the `as` of `use A\Cee as Baz;`
			 * carries no separator and must still end the path. */
			if( (pGen->pIn->nType & PH7_TK_KEYWORD) == 0 ){
				break;
			}
			if( !bAfterSep && !GenStateKeywordIsPhpLabel(pGen->pIn)   /* `use int;` is a name */
			 && !(pGen->pIn + 1 < pGen->pEnd && (pGen->pIn[1].nType & PH7_TK_NSSEP)
				&& GenStateTokensGlued(pGen->pIn,&pGen->pIn[1])) ){
				break;
			}
		}else if( PH7_ReservedWordKind(pGen->pIn) != PH7_RSV_NONE && !bAfterSep
		 && !(pGen->pIn + 1 < pGen->pEnd && (pGen->pIn[1].nType & PH7_TK_NSSEP)
			&& GenStateTokensGlued(pGen->pIn,&pGen->pIn[1])) ){
			break;   /* the reserved words this lexer reads as names: `use new;` */
		}
		pLast = pGen->pIn;
		if( SyBlobLength(pOut) > 0 ){
			SyBlobAppend(pOut,"\\",1);
		}
		SyBlobAppend(pOut,pGen->pIn->sData.zString,pGen->pIn->sData.nByte);
		bAfterSep = 0;
		bSegment = 1;
		pGen->pIn++;
	}
	return pLast;
}
/*
 * Park the cursor on the `;` that ends this declaration so a refused `use` does
 * not leave its remaining tokens for the statement dispatcher to read as an
 * expression, which would pile a second diagnostic on the first.
 */
static void GenStateSkipToStatementEnd(ph7_gen_state *pGen)
{
	while( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_SEMI) == 0 ){
		pGen->pIn++;
	}
}
/*
 * `namespace\X` lexes as php's T_NAME_RELATIVE, and a `use` statement takes a
 * plain or fully-qualified name only. php refuses it and NAMES the token kind in
 * the message, a wording TokenTypeName cannot spell. Consumes the name, reports,
 * and answers TRUE when it fired; zExpecting is php's trailing clause (empty for
 * the plain form, the member list for a group).
 */
static int GenStateUseRejectNsRelName(ph7_gen_state *pGen,sxu32 nLine,const char *zExpecting,sxi32 *pRc)
{
	SyBlob sName;
	if( !GenStateIsNsRelName(pGen->pIn,pGen->pEnd) ){
		return 0;
	}
	SyBlobInit(&sName,&pGen->pVm->sAllocator);
	SyBlobAppend(&sName,"namespace",sizeof("namespace")-1);
	pGen->pIn++; /* the `namespace` keyword; the `\` and its segments follow */
	while( pGen->pIn + 1 < pGen->pEnd && (pGen->pIn->nType & PH7_TK_NSSEP)
		&& (pGen->pIn[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
		SyBlobAppend(&sName,"\\",1);
		SyBlobAppend(&sName,pGen->pIn[1].sData.zString,pGen->pIn[1].sData.nByte);
		pGen->pIn += 2;
	}
	*pRc = PH7_GenCompileError(&(*pGen),E_PARSE,nLine,
		"syntax error, unexpected namespace-relative name \"%.*s\"%s",
		(int)SyBlobLength(&sName),(const char *)SyBlobData(&sName),zExpecting);
	SyBlobRelease(&sName);
	return 1;
}
/*
 * TRUE when pTok is a PHL IDENTIFIER that php's lexer nevertheless reserves. The
 * alpha operators (`and`, `or`, `xor`, `new`, `clone`, `instanceof`) reach the
 * parser here as PH7_TK_ID|PH7_TK_OP, and `readonly`/`callable`,
 * `__halt_compiler` and the magic constants as identifiers — php has a real
 * token for every one of them, so none may stand where its grammar asks for a
 * T_STRING.
 */
static int GenStateIdIsPhpKeyword(SyToken *pTok)
{
	return (pTok->nType & PH7_TK_ID) && PH7_ReservedWordKind(pTok) != PH7_RSV_NONE;
}
/*
 * Consume the optional `as Alias` clause, leaving *pAlias untouched when absent.
 * php's grammar takes a T_STRING there and nothing else, so a reserved word is a
 * parse error however PHL's lexer happens to have classified it. Returns TRUE
 * when it reported one, and the caller must then abandon the declaration.
 */
static int GenStateCollectImportAlias(ph7_gen_state *pGen,SyString *pAlias,sxi32 *pRc)
{
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_KEYWORD)
		&& PH7_TKWRD_AS == SX_PTR_TO_INT(pGen->pIn->pUserData) ){
		pGen->pIn++; /* Jump 'as' */
		if( pGen->pIn >= pGen->pEnd ){
			return 0;
		}
		if( &pGen->pIn[1] < pGen->pEnd && (pGen->pIn[1].nType & PH7_TK_NSSEP)
		 && (pGen->pIn->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
			/* `use C as A\B`: an alias is one name, and php's scanner hands over
			 * `A\B` as one namespaced-name token */
			*pRc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,"identifier");
			return 1;
		}
		if( (pGen->pIn->nType & PH7_TK_ID) && !GenStateIdIsPhpKeyword(pGen->pIn) ){
			*pAlias = pGen->pIn->sData;
			pGen->pIn++;
			return 0;
		}
		if( GenStateKeywordIsPhpLabel(pGen->pIn) ){
			/* php spells its scalar types and `self`/`parent` with plain labels,
			 * so those ARE legal aliases — `use A\Q as integer;` compiles, and
			 * `use A\Q as self;` reaches the special-class-name check instead. */
			*pAlias = pGen->pIn->sData;
			pGen->pIn++;
			return 0;
		}
		/* a reserved word by its grammar name, whatever the source spelled:
		 * `use A\Q as Default;` reads `unexpected token "default"` */
		*pRc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,"identifier");
		return 1;
	}
	return 0;
}
/*
 * Park the cursor on whichever of `}` / `;` ends the group, so a refused member
 * does not cascade into the ones after it.
 */
static void GenStateSkipToGroupEnd(ph7_gen_state *pGen)
{
	while( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & (PH7_TK_CCB|PH7_TK_SEMI)) == 0 ){
		pGen->pIn++;
	}
}
/*
 * Compile the members of a GROUP use declaration (php 7.0):
 *
 *      use A\{Cee, Dee as D2, Sub\Eee};
 *      use function A\{f, g as h};
 *      use A\{function f, const K, Cee};   // per-member kind, untyped group only
 *
 * pPrefix holds the path before the brace; the cursor sits on `{`.  Each member
 * is the prefix, a `\`, and the member's own (possibly multi-segment) name.  A
 * trailing comma is allowed, an empty group is not.
 */
static sxi32 GenStateCompileGroupUse(ph7_gen_state *pGen,SyBlob *pPrefix,int iUseType,sxu32 nLine)
{
	SyBlob sPath;
	sxi32 rc = SXRET_OK;
	int bAfterComma = 0;   /* a member was read and a comma followed it */
	pGen->pIn++; /* Jump '{' */
	SyBlobInit(&sPath,&pGen->pVm->sAllocator);
	for(;;){
		int iMemberType = iUseType;
		SyString sAlias;
		SyToken *pLast;
		const char *zWant;   /* what php wanted where the member's name belongs */
		/* `function`/`const` may qualify a single member, but only inside a
		 * group that is not itself typed (php rejects `use function A\{const C}`). */
		if( iUseType == 0 && pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_KEYWORD) ){
			sxu32 nKey = (sxu32)(SX_PTR_TO_INT(pGen->pIn->pUserData));
			if( nKey == PH7_TKWRD_FUNCTION ){
				iMemberType = 1;
				pGen->pIn++;
			}else if( nKey == PH7_TKWRD_CONST ){
				iMemberType = 2;
				pGen->pIn++;
			}
		}
		/* a kind word is followed by a name alone; else, after a comma, php
		 * names only the `}` a trailing comma allows */
		zWant = iMemberType != iUseType ? ", expecting identifier or namespaced name"
			: bAfterComma ? ", expecting \"}\""
			: iUseType == 0 ? ", expecting identifier or namespaced name or \"function\" or \"const\""
			: ", expecting identifier or namespaced name";
		SyBlobReset(&sPath);
		SyBlobAppend(&sPath,SyBlobData(pPrefix),SyBlobLength(pPrefix));
		if( GenStateUseRejectNsRelName(&(*pGen),nLine,zWant,&rc) ){
			GenStateSkipToGroupEnd(&(*pGen));
			break;
		}
		if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_NSSEP) ){
			/* `use A\{\B}`: a member is relative to the prefix, and a fully
			 * qualified name is php's error, named whole */
			rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,&zWant[sizeof(", expecting ")-1]);
			GenStateSkipToGroupEnd(&(*pGen));
			break;
		}
		pLast = GenStateCollectNsPath(pGen,&sPath);
		if( pLast == 0 ){
			/* No member name: `use A\{};` or a stray token.  Report once, then
			 * skip to the end of the group so the statement does not cascade. php
			 * wants a member there -- or, after a comma, the `}` a trailing comma
			 * allows. */
			rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn < pGen->pEnd ? pGen->pIn : 0,
				&zWant[sizeof(", expecting ")-1]);
			GenStateSkipToGroupEnd(&(*pGen));
			break;
		}
		sAlias = pLast->sData; /* Default alias is the member's last component */
		if( GenStateCollectImportAlias(pGen,&sAlias,&rc) ){
			GenStateSkipToGroupEnd(&(*pGen));
			break;
		}
		rc = GenStateAddImport(&(*pGen),iMemberType,&sPath,&sAlias,nLine);
		if( rc == SXERR_ABORT ){
			break;
		}
		rc = SXRET_OK;
		if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_COMMA) ){
			pGen->pIn++;
			if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_CCB) ){
				break; /* Trailing comma before the closing brace */
			}
			bAfterComma = 1;
			continue;
		}
		if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_CCB) == 0 ){
			/* after a member only a comma or the group's `}` */
			rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,"\"}\"");
			GenStateSkipToGroupEnd(&(*pGen));
		}
		break;
	}
	SyBlobRelease(&sPath);
	if( rc == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_CCB) ){
		pGen->pIn++; /* Jump '}' */
	}
	return SXRET_OK;
}
/*
 * Compile the 'use' statement
 * According to the PHP language reference manual
 *  The ability to refer to an external fully qualified name with an alias or importing
 *  is an important feature of namespaces. This is similar to the ability of unix-based
 *  filesystems to create symbolic links to a file or to a directory.
 *  PHP namespaces support three kinds of aliasing or importing: aliasing a class name
 *  aliasing an interface name, and aliasing a namespace name. Note that importing
 *  a function or constant is not supported.
 *  In PHP, aliasing is accomplished with the 'use' operator.
 * NOTE
 *  AS OF THIS VERSION NAMESPACE SUPPORT IS DISABLED. IF YOU NEED A WORKING VERSION THAT IMPLEMENT
 *  NAMESPACE,PLEASE CONTACT SYMISC SYSTEMS VIA contact@symisc.net.
 */
PH7_PRIVATE sxi32 PH7_CompileUse(ph7_gen_state *pGen)
{
	sxu32 nLine;
	sxi32 rc;
	SyBlob sPath;
	SyString sAlias;
	SyToken *pLast;
	int iUseType; /* 0=class, 1=function, 2=const */
	int bGroup;
	const char *zAfter = 0;  /* php's closer for a token left over at the statement's end */
	SyToken *pFirstDecl,*pDeclStart = 0; /* the first declaration, and this one */
	/* The declarations, imported once the statement has PARSED (php parses the
	 * whole file before it compiles any of it): their paths, NUL-separated, and
	 * one UseDecl each */
	SyBlob sPaths;
	SySet aDecl;
	struct UseDecl { sxu32 nOff,nLen; SyString sAlias; int bNoEffect; } sDecl,*aUse;
	sxu32 n;
	sxu32 nErrEntry = pGen->nErr;
	nLine = pGen->pIn->nLine;
	/* A top statement only: elsewhere this imported the name for the rest of
	 * the file where php fails to parse. */
	if( !GenStateAtTopStatement(&(*pGen)) ){
		rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,pGen->pCurrent->zInnerTail);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		pGen->pIn++;
		GenStateSkipToStatementEnd(&(*pGen));
		return SXRET_OK;
	}
	pGen->pIn++; /* Jump the 'use' keyword */
	if( pGen->pIn < pGen->pEnd && PH7_TokIsEnumKeyword(pGen->pIn,pGen->pEnd) ){
		/* `use enum E;`: php's T_ENUM, where a name belongs */
		rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,0);
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
	}
	{
		/* An attribute group inside the statement (`use C\D #[A] as E`): php names
		 * its `#[` wanting what its position wanted -- nothing right after `use`,
		 * the alias after `as`, a name inside a group, else `,` or `;` */
		SyToken *pT;
		sxi32 iGroup = 0;
		for( pT = pGen->pIn ; pT < pGen->pEnd ; pT++ ){
			const SyToken *pPrev = &pT[-1];
			const char *zWant;
			if( (pPrev->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pPrev->pUserData) == PH7_TKWRD_USE ){
				zWant = 0;
			}else if( iGroup == 0 && ( (pPrev->nType & PH7_TK_COMMA) || ( (pPrev->nType & PH7_TK_KEYWORD)
			   && ( SX_PTR_TO_INT(pPrev->pUserData) == PH7_TKWRD_FUNCTION
			     || SX_PTR_TO_INT(pPrev->pUserData) == PH7_TKWRD_CONST ) ) ) ){
				zWant = "identifier or fully qualified name or namespaced name";
			}else if( (pPrev->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pPrev->pUserData) == PH7_TKWRD_AS ){
				zWant = "identifier";
			}else if( iGroup > 0 && (pPrev->nType & PH7_TK_COMMA) ){
				zWant = "\"}\"";   /* (a group takes a trailing comma) */
			}else if( iGroup > 0 && (pPrev->nType & PH7_TK_OCB) ){
				zWant = "identifier or namespaced name or \"function\" or \"const\"";
			}else if( iGroup > 0 && (pPrev->nType & PH7_TK_KEYWORD)
			 && ( SX_PTR_TO_INT(pPrev->pUserData) == PH7_TKWRD_FUNCTION
			   || SX_PTR_TO_INT(pPrev->pUserData) == PH7_TKWRD_CONST ) ){
				zWant = "identifier or namespaced name";
			}else if( iGroup > 0 ){
				zWant = "\"}\"";
			}else if( pPrev->nType & PH7_TK_NSSEP ){
				if( PH7_GenAttrKeyedTo(pGen,pT) ){
					break;   /* (a dangling `\` is php's error first) */
				}
				continue;
			}else{
				zWant = "\",\" or \";\"";
			}
			if( PH7_GenAttrStrayAt(pGen,pT,zWant,&rc) ){
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
			}
			if( pT->nType & PH7_TK_OCB ){
				iGroup++;
			}else if( pT->nType & PH7_TK_CCB ){
				iGroup--;
			}else if( iGroup == 0 && (pT->nType & PH7_TK_SEMI) ){
				break;
			}
		}
	}
	/* Detect 'function' or 'const' keyword after 'use' (PHP 5.6+) */
	iUseType = 0;
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_KEYWORD) ){
		sxu32 nKey = (sxu32)(SX_PTR_TO_INT(pGen->pIn->pUserData));
		if( nKey == PH7_TKWRD_FUNCTION ){
			iUseType = 1;
			pGen->pIn++;
		}else if( nKey == PH7_TKWRD_CONST ){
			iUseType = 2;
			pGen->pIn++;
		}
	}
	SyBlobInit(&sPath,&pGen->pVm->sAllocator);
	SyBlobInit(&sPaths,&pGen->pVm->sAllocator);
	SySetInit(&aDecl,&pGen->pVm->sAllocator,sizeof(struct UseDecl));
	pFirstDecl = pGen->pIn;
	/* Process one or more use declarations separated by commas */
	for(;;){
		if( pGen->pIn >= pGen->pEnd ){
			/* Nothing where a name had to start (`use function ;`, `use A, ;`):
			 * php's parse error at the token past the statement. A bare `use;`
			 * could still have taken `function`/`const`, so it lists nothing. */
			rc = PH7_GenSyntaxError(&(*pGen),0,(iUseType == 0 && pGen->pIn == pFirstDecl) ? 0
				: "identifier or fully qualified name or namespaced name");
			SyBlobRelease(&sPath); SyBlobRelease(&sPaths); SySetRelease(&aDecl);
			return ( rc == SXERR_ABORT ) ? SXERR_ABORT : SXRET_OK;
		}
		pDeclStart = pGen->pIn;
		SyBlobReset(&sPath);
		if( GenStateUseRejectNsRelName(&(*pGen),nLine,"",&rc) ){
			SyBlobRelease(&sPath); SyBlobRelease(&sPaths); SySetRelease(&aDecl);
			GenStateSkipToStatementEnd(&(*pGen));
			return ( rc == SXERR_ABORT ) ? SXERR_ABORT : SXRET_OK;
		}
		/* Collect the full namespace path */
		pLast = GenStateCollectNsPath(pGen,&sPath);
		/* php's group form is `NAME \ {`: the separator before the brace is the
		 * one bare T_NS_SEPARATOR its grammar takes, a token of its own (spaces
		 * on either side are fine), and `use A\B{C}` without it is refused. */
		bGroup = 0;
		if( pGen->pIn + 1 < pGen->pEnd && (pGen->pIn->nType & PH7_TK_OTHER)
		 && pGen->pIn->sData.nByte == 1 && pGen->pIn->sData.zString[0] == '\\'
		 && (pGen->pIn[1].nType & PH7_TK_OCB) ){
			pGen->pIn++;
			bGroup = 1;
		}else if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_OTHER)
		 && pGen->pIn->sData.nByte == 1 && pGen->pIn->sData.zString[0] == '\\' ){
			/* `use A\ B;` -- php's parser is past the separator and wants the brace,
			 * so it names what stood there instead. */
			rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn + 1 < pGen->pEnd ? &pGen->pIn[1] : 0,"\"{\"");
			SyBlobRelease(&sPath); SyBlobRelease(&sPaths); SySetRelease(&aDecl);
			GenStateSkipToStatementEnd(&(*pGen));
			return ( rc == SXERR_ABORT ) ? SXERR_ABORT : SXRET_OK;
		}
		if( bGroup && SyBlobLength(&sPath) > 0 ){
			/* GROUP declaration: what was collected is the shared prefix.  php
			 * does not let a group be comma-combined with another declaration,
			 * so the members close the statement. */
			rc = GenStateCompileGroupUse(&(*pGen),&sPath,iUseType,nLine);
			if( rc == SXERR_ABORT ){
				SyBlobRelease(&sPath); SyBlobRelease(&sPaths); SySetRelease(&aDecl);
				return SXERR_ABORT;
			}
			zAfter = "\";\"";   /* a group closes the statement */
			break;
		}
		if( pLast == 0 ){
			/* Empty path: where a name had to start. Right after a bare `use` the
			 * `function` and `const` keywords could stand there too, too many
			 * tokens for php to list (`use as C;`), so it names none. */
			zAfter = (iUseType == 0 && pDeclStart == pFirstDecl) ? 0
				: "identifier or fully qualified name or namespaced name";
			if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_SEMI) ){
				/* the statement's own `;` is no name either (`use function ;`) */
				rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn < pGen->pEnd ? pGen->pIn : 0,zAfter);
				SyBlobRelease(&sPath); SyBlobRelease(&sPaths); SySetRelease(&aDecl);
				return ( rc == SXERR_ABORT ) ? SXERR_ABORT : SXRET_OK;
			}
			break;
		}
		zAfter = "\",\" or \";\"";
		/* Default alias is the last component of the path */
		sAlias = pLast->sData;
		{
			SyToken *pBeforeAlias = pGen->pIn;
			sxu32 nSepPos;
			/* Check for explicit alias: use Foo\Bar as Baz */
			if( GenStateCollectImportAlias(pGen,&sAlias,&rc) ){
				SyBlobRelease(&sPath); SyBlobRelease(&sPaths); SySetRelease(&aDecl);
				GenStateSkipToStatementEnd(&(*pGen));
				return ( rc == SXERR_ABORT ) ? SXERR_ABORT : SXRET_OK;
			}
			/* In the global namespace a name with no `\` imports itself: php
			 * says so, and goes on */
			sDecl.bNoEffect = pGen->pIn == pBeforeAlias && SyBlobLength(&pGen->sNamespace) == 0
			 && SyByteFind((const char *)SyBlobData(&sPath),SyBlobLength(&sPath),'\\',&nSepPos) != SXRET_OK;
		}
		sDecl.nOff = SyBlobLength(&sPaths);
		sDecl.nLen = SyBlobLength(&sPath);
		sDecl.sAlias = sAlias;
		SyBlobAppend(&sPaths,SyBlobData(&sPath),SyBlobLength(&sPath));
		SyBlobAppend(&sPaths,"\0",1);
		SySetPut(&aDecl,(const void *)&sDecl);
		/* Check for comma (multiple use declarations) */
		if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_COMMA) ){
			pGen->pIn++;
		}else{
			break;
		}
	}
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_SEMI) == 0 ){
		rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,zAfter);
		if( rc == SXERR_ABORT ){
			SyBlobRelease(&sPath); SyBlobRelease(&sPaths); SySetRelease(&aDecl);
			return SXERR_ABORT;
		}
	}
	/* Each declaration in turn: its warning, then the import, whose refusal
	 * (`use Foo, mixed;`) comes after the warnings before it */
	rc = SXRET_OK;
	aUse = (struct UseDecl *)SySetBasePtr(&aDecl);
	for( n = 0 ; pGen->nErr == nErrEntry && n < SySetUsed(&aDecl) ; ++n ){
		const char *zName = (const char *)SyBlobData(&sPaths) + aUse[n].nOff;
		if( aUse[n].bNoEffect ){
			rc = PH7_GenCompileError(&(*pGen),E_WARNING,nLine,
				"The use statement with non-compound name '%.*s' has no effect",(int)aUse[n].nLen,zName);
			if( rc == SXERR_ABORT ){
				break;
			}
		}
		SyBlobReset(&sPath);
		SyBlobAppend(&sPath,zName,aUse[n].nLen);
		rc = GenStateAddImport(&(*pGen),iUseType,&sPath,&aUse[n].sAlias,nLine);
		if( rc == SXERR_ABORT ){
			break;
		}
	}
	SyBlobRelease(&sPath);
	SyBlobRelease(&sPaths); SySetRelease(&aDecl);
	return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
}
/*
 * Compile the stupid 'declare' language construct.
 *
 * According to the PHP language reference manual.
 *  The declare construct is used to set execution directives for a block of code.
 *  The syntax of declare is similar to the syntax of other flow control constructs:
 *  declare (directive)
 *   statement
 * The directive section allows the behavior of the declare block to be set.
 *  Currently only two directives are recognized: the ticks directive and the encoding directive.
 * The statement part of the declare block will be executed - how it is executed and what side
 * effects occur during execution may depend on the directive set in the directive block.
 * The declare construct can also be used in the global scope, affecting all code following
 * it (however if the file with declare was included then it does not affect the parent file).
 * <?php
 * // these are the same:
 * // you can use this:
 * declare(ticks=1) {
 *   // entire script here
 * }
 * // or you can use this:
 * declare(ticks=1);
 * // entire script here
 * ?>
 *
 * Well,actually this language construct is a NO-OP in the current release of the PH7 engine.
 */
/*
 * Where a directive's value ends: the next comma outside any bracket, or the
 * end of the list. The head scan already read the value as an expression.
 */
static SyToken * DeclareValueEnd(SyToken *pVal,SyToken *pEnd)
{
	int iDepth = 0;
	int bClassHead = 0; /* `new class implements I, J {`: its commas are its own */
	while( pVal < pEnd && !(iDepth == 0 && !bClassHead && (pVal->nType & PH7_TK_COMMA)) ){
		if( iDepth == 0 && (pVal->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pVal->pUserData) == PH7_TKWRD_CLASS ){
			bClassHead = 1;
		}
		if( pVal->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
			if( pVal->nType & PH7_TK_OCB ){
				bClassHead = 0;
			}
			iDepth++;
		}else if( pVal->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			iDepth--;
		}
		pVal++;
	}
	return pVal;
}
/*
 * Is a directive's value a LITERAL to php -- one number or string, however many
 * parentheses wrap it, or literals joined by `.` (php's parser folds a concat of
 * two literals into one, zend_ast_create_concat_op)? A sign, a constant, `true`,
 * an array, any other operator or a string with a variable in it is not.
 */
/*
 * A value with the parentheses that wrap all of it taken off: its first token,
 * and *ppEnd moved to the end of what they held.
 */
static SyToken * DeclareValueUnwrap(SyToken *pVal,SyToken **ppEnd)
{
	SyToken *pEnd = *ppEnd;
	for(;;){
		SyToken *pClose = 0;
		if( pEnd - pVal < 3 || (pVal->nType & PH7_TK_LPAREN) == 0 ){
			break;
		}
		PH7_DelimitNestedTokens(&pVal[1],pEnd,PH7_TK_LPAREN,PH7_TK_RPAREN,&pClose);
		if( pClose != &pEnd[-1] ){
			break;  /* `(1) . (2)`: the first ( closes before the end */
		}
		pVal++;
		pEnd--;
	}
	*ppEnd = pEnd;
	return pVal;
}
/*
 * An integer literal's value, in any base, its `_` separators dropped.
 */
static sxi64 DeclareIntegerValue(const SyToken *pTok)
{
	char zDigits[64];
	SyString sDigits;
	sxu32 k,nDigits = 0;
	for( k = 0 ; k < pTok->sData.nByte && nDigits < sizeof(zDigits) ; k++ ){
		if( pTok->sData.zString[k] != '_' ){
			zDigits[nDigits++] = pTok->sData.zString[k];
		}
	}
	SyStringInitFromBuf(&sDigits,zDigits,nDigits);
	return PH7_TokenValueToInt64(&sDigits);
}
static int DeclareValueIsLiteral(SyToken *pVal,SyToken *pEnd)
{
	SyToken *p,*pPiece;
	int iDepth = 0;
	pVal = DeclareValueUnwrap(pVal,&pEnd);
	/* The `.` operators outside any bracket split the value into literals. */
	pPiece = pVal;
	for( p = pVal ; p < pEnd ; ++p ){
		if( p->nType & (PH7_TK_LPAREN|PH7_TK_OSB) ){
			iDepth++;
		}else if( p->nType & (PH7_TK_RPAREN|PH7_TK_CSB) ){
			iDepth--;
		}else if( iDepth == 0 && (p->nType & PH7_TK_OP) && p->pUserData
		 && ((const ph7_expr_op *)p->pUserData)->iOp == EXPR_OP_DOT ){
			if( !DeclareValueIsLiteral(pPiece,p) ){
				return 0;
			}
			pPiece = &p[1];
		}
	}
	if( pPiece != pVal ){
		return DeclareValueIsLiteral(pPiece,pEnd);
	}
	if( pEnd - pVal != 1 ){
		return 0;
	}
	if( pVal->nType & (PH7_TK_INTEGER|PH7_TK_REAL|PH7_TK_SSTR|PH7_TK_NOWDOC) ){
		return 1;
	}
	if( pVal->nType & (PH7_TK_DSTR|PH7_TK_HEREDOC) ){
		sxu32 k;
		for( k = 0 ; k < pVal->sData.nByte ; ++k ){
			if( pVal->sData.zString[k] == '$' ){
				return 0;
			}
		}
		return 1;
	}
	return 0;
}
/*
 * Match a directive name against a known literal (case-insensitive).
 */
static int DeclareNameIs(SyString *pName, const char *zWant, sxu32 nWant)
{
	return SyStringLength(pName) == nWant
	    && SyStrnicmp(SyStringData(pName), zWant, nWant) == 0;
}

/*
 * php's grammar for the head of a `declare`: `( name = expr {, name = expr} )`,
 * read the way its parser reads it -- so the first token that breaks the shape
 * is the one named, with what it wanted there: an identifier (a reserved word
 * is not one), "=", or "," or ")" once a value is complete. Input that ends
 * inside a parenthesis is the scanner's "Unclosed '('" instead, reported where
 * the input ends. pIn is the token after the '('. SXRET_OK when the head is
 * well formed; otherwise the diagnostic's status.
 */
/*
 * Is the `{` at p, outside any bracket of a declare value starting at pVal, a
 * token the value cannot go on with? It can after `->`, `::` or `$`, after
 * the `)` of a match, closure, `use` or anonymous class header, and after a
 * word once the value has named a `class`.
 */
static int DeclareBraceEndsValue(SyToken *pVal,SyToken *p)
{
	SyToken *pPrev = &p[-1],*q;
	sxu32 nKw;
	if( p <= pVal ){
		return 0;
	}
	if( pPrev->nType & PH7_TK_DOLLAR ){
		return 0;
	}
	if( (pPrev->nType & PH7_TK_OP) && pPrev->pUserData
	 && ( ((const ph7_expr_op *)pPrev->pUserData)->iOp == EXPR_OP_ARROW
	   || ((const ph7_expr_op *)pPrev->pUserData)->iOp == EXPR_OP_NULLSAFE_ARROW
	   || ((const ph7_expr_op *)pPrev->pUserData)->iOp == EXPR_OP_DC ) ){
		return 0;
	}
	if( pPrev->nType & PH7_TK_RPAREN ){
		int iDepth = 0;
		for( q = pPrev ; q >= pVal ; q-- ){
			if( q->nType & PH7_TK_RPAREN ){
				iDepth++;
			}else if( (q->nType & PH7_TK_LPAREN) && --iDepth == 0 ){
				break;
			}
		}
		if( q > pVal ){
			q--;
			if( (q->nType & PH7_TK_AMPER) && q > pVal ){
				q--;  /* `function &(` */
			}
			if( q->nType & PH7_TK_KEYWORD ){
				nKw = (sxu32)SX_PTR_TO_INT(q->pUserData);
				if( nKw == PH7_TKWRD_MATCH || nKw == PH7_TKWRD_FUNCTION || nKw == PH7_TKWRD_FN
				 || nKw == PH7_TKWRD_USE || nKw == PH7_TKWRD_CLASS ){
					return 0;
				}
			}
		}
		return 1;
	}
	if( pPrev->nType & (PH7_TK_ID|PH7_TK_KEYWORD) ){
		for( q = pVal ; q < p ; q++ ){
			if( (q->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(q->pUserData) == PH7_TKWRD_CLASS ){
				return 0;
			}
		}
	}
	return 1;
}
static sxi32 GenStateDeclareHeadScan(ph7_gen_state *pGen,SyToken *pOpen,SyToken *pIn)
{
	SyToken *p = pIn, *pEnd = pGen->pEnd, *pVal, *pValEnd;
	sxu32 nOpenLine = pOpen->nLine;
#define DECLARE_REFUSED(RC) ((RC) == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX)
#define DECLARE_UNCLOSED(LINE) DECLARE_REFUSED((pGen->bChunkAtEof && pGen->nChunkEofLine > (LINE)) \
	? PH7_GenCompileError(&(*pGen),E_PARSE,pGen->nChunkEofLine,"Unclosed '(' on line %u",(LINE)) \
	: PH7_GenCompileError(&(*pGen),E_PARSE,(LINE),"Unclosed '('"))
	sxi32 rcAttr;
	int bAttr = SySetUsed(&pGen->aTrivia) > 0;   /* (a group anywhere in the head is php's error at it) */
	for(;;){
		if( p >= pEnd ){
			return DECLARE_UNCLOSED(nOpenLine);
		}
		if( bAttr && PH7_GenAttrStrayAt(pGen,p,"identifier",&rcAttr) ){
			return DECLARE_REFUSED(rcAttr);
		}
		if( (p->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0 || PH7_ReservedWordKind(p) != PH7_RSV_NONE ){
			/* (a word this lexer keeps as a keyword php does not reserve -- `int`,
			 * `self` -- names a directive like any other) */
			return DECLARE_REFUSED(PH7_GenSyntaxError(&(*pGen),p,"identifier"));
		}
		p++;
		if( p >= pEnd ){
			return DECLARE_UNCLOSED(nOpenLine);
		}
		if( bAttr && PH7_GenAttrStrayAt(pGen,p,"\"=\"",&rcAttr) ){
			return DECLARE_REFUSED(rcAttr);
		}
		if( (p->nType & PH7_TK_EQUAL) == 0 ){
			return DECLARE_REFUSED(PH7_GenSyntaxError(&(*pGen),p,"\"=\""));
		}
		p++;
		if( bAttr && p < pEnd && PH7_GenAttrKeyedTo(pGen,p)
		 && PH7_ReservedWordKind(p) != PH7_RSV_FUNC && PH7_ReservedWordKind(p) != PH7_RSV_STATIC ){
			/* `= #[A] 1`: a group in the value opens a closure there */
			return DECLARE_REFUSED(PH7_GenSyntaxError(&(*pGen),p,"\"function\" or \"fn\" or \"static\" or \"#[\""));
		}
		/* Where the value ends, if a "," or ")" outside any bracket ends it: only
		 * a closed value is handed to the expression reader below. */
		pVal = p;
		{
			int iDepth = 0;
			int bClassHead = 0; /* `new class implements I, J {`: its commas are its own */
			for( pValEnd = p ; pValEnd < pEnd ; pValEnd++ ){
				if( iDepth == 0 && (pValEnd->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pValEnd->pUserData) == PH7_TKWRD_CLASS ){
					bClassHead = 1;
				}
				if( pValEnd->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
					if( pValEnd->nType & PH7_TK_OCB ){
						bClassHead = 0;
					}
					iDepth++;
				}else if( pValEnd->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
					if( iDepth == 0 ){
						break;
					}
					iDepth--;
				}else if( iDepth == 0 && (pValEnd->nType & PH7_TK_SEMI) ){
					break;
				}else if( iDepth == 0 && !bClassHead && (pValEnd->nType & PH7_TK_COMMA) ){
					break;
				}
			}
			if( pValEnd >= pEnd || (pValEnd->nType & (PH7_TK_COMMA|PH7_TK_RPAREN)) == 0 ){
				pValEnd = 0;  /* cut by a `;`, a stray closer or the input's end */
			}
		}
		/* The value: operands joined by binary operators. */
		for(;;){
			int bVar = 0;  /* the operand is a variable: an assignment may follow */
			int bList = 0; /* ...or a [...] that can be a destructuring target */
			/* Prefix operators, then one operand. */
			while( p < pEnd && (p->nType & PH7_TK_OP) && p->pUserData
			 && ( ((const ph7_expr_op *)p->pUserData)->iPrec == 4
			   || ((const ph7_expr_op *)p->pUserData)->iOp == EXPR_OP_ADD
			   || ((const ph7_expr_op *)p->pUserData)->iOp == EXPR_OP_SUB ) ){
				p++;
			}
			if( p >= pEnd ){
				return DECLARE_UNCLOSED(nOpenLine);
			}
			if( p->nType & (PH7_TK_LPAREN|PH7_TK_OSB) ){
				SyToken *pClose = 0;
				sxu32 nIn = p->nType & PH7_TK_LPAREN ? PH7_TK_LPAREN : PH7_TK_OSB;
				sxu32 nOut = nIn == PH7_TK_LPAREN ? PH7_TK_RPAREN : PH7_TK_CSB;
				PH7_DelimitNestedTokens(&p[1],pEnd,nIn,nOut,&pClose);
				if( pClose >= pEnd ){
					/* Nothing closes it: the value is php's expression to read as
					 * far as its scanner and parser go together -- a crossing closer
					 * (`declare(a = [1 );`), a `;` the innermost bracket refuses
					 * (`[f(1 ;`), the input's end */
					SyToken *pCut = pVal;
					sxi32 rc, nBr = 0;
					for( ; pCut < pEnd ; pCut++ ){
						if( pCut->nType & PH7_TK_OCB ){
							nBr++;
						}else if( (pCut->nType & PH7_TK_CCB) && nBr > 0 ){
							nBr--;
						}else if( nBr == 0 && (pCut->nType & PH7_TK_SEMI) ){
							break;
						}
					}
					rc = PH7_GenProbeExprSyntax(&(*pGen),pVal,pCut,0);
					if( rc != SXRET_OK ){
						return DECLARE_REFUSED(rc);
					}
					return DECLARE_UNCLOSED(p->nLine);
				}
				{
					/* an empty group (`( )`, `( ( ) )`) is php's error at its `)`;
					 * a call's `()` follows a name, a variable or a closer */
					SyToken *q;
					for( q = p ; q < pClose ; q++ ){
						if( (q->nType & PH7_TK_LPAREN) && (q[1].nType & PH7_TK_RPAREN)
						 && (q == p ? nIn == PH7_TK_LPAREN
						    : (q[-1].nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB|PH7_TK_SSTR|PH7_TK_DSTR)) == 0) ){
							return DECLARE_REFUSED(PH7_GenSyntaxError(&(*pGen),&q[1],0));
						}
					}
				}
				bList = nIn == PH7_TK_OSB;
				p = &pClose[1];
			}else if( p->nType & PH7_TK_DOLLAR ){
				while( p < pEnd && (p->nType & PH7_TK_DOLLAR) ){
					p++;  /* `$$x` */
				}
				if( p < pEnd && (p->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
					p++;
				}else if( p < pEnd && (p->nType & PH7_TK_OCB) ){
					SyToken *pClose = 0;
					PH7_DelimitNestedTokens(&p[1],pEnd,PH7_TK_OCB,PH7_TK_CCB,&pClose);
					if( pClose >= pEnd ){
						return DECLARE_UNCLOSED(p->nLine);
					}
					p = &pClose[1];  /* `${'name'}` */
				}
				bVar = 1;
			}else if( p->nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_INTEGER|PH7_TK_REAL|PH7_TK_DSTR
				|PH7_TK_SSTR|PH7_TK_HEREDOC|PH7_TK_NOWDOC|PH7_TK_NSSEP) ){
				int iKind = PH7_ReservedWordKind(p);
				if( iKind != PH7_RSV_NONE && !(p + 1 < pEnd && (p[1].nType & PH7_TK_NSSEP) && GenStateTokensGlued(p,&p[1])) ){
					if( iKind == PH7_RSV_STRAY ){
						/* `declare(ticks = public 1)`: no value opens with the word */
						return DECLARE_REFUSED(PH7_GenSyntaxError(&(*pGen),p,0));
					}
					if( iKind == PH7_RSV_FUNC && !(p + 1 < pEnd && (p[1].nType & (PH7_TK_LPAREN|PH7_TK_AMPER))) ){
						/* `declare(ticks = fn)`: a closure's `(` belongs after it */
						return DECLARE_REFUSED(PH7_GenSyntaxError(&(*pGen),p + 1 < pEnd ? &p[1] : 0,"\"(\""));
					}
					goto ProbeValue; /* `new`, `match`, a closure...: a construct */
				}
				p++;
				/* `A\B`, `A::B`, `C::class` (not after a number: `1::b`) */
				while( !(p[-1].nType & (PH7_TK_INTEGER|PH7_TK_REAL)) && p + 1 < pEnd && ((p->nType & PH7_TK_NSSEP)
				 || ((p->nType & PH7_TK_OP) && p->sData.nByte == 2 && p->sData.zString[0] == ':'))
				 && (p[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
					p += 2;
				}
			}else if( (p->nType & (PH7_TK_OP|PH7_TK_AMPER|PH7_TK_BSTR)) && (p->nType & PH7_TK_COMMA) == 0 ){
				goto ProbeValue; /* `&`, `@`, `++`, a shell string... */
			}else{
				return DECLARE_REFUSED(PH7_GenSyntaxError(&(*pGen),p,0));
			}
			if( p >= pEnd ){
				return DECLARE_UNCLOSED(nOpenLine);
			}
			if( !(p[-1].nType & (PH7_TK_INTEGER|PH7_TK_REAL)) && (p->nType & (PH7_TK_LPAREN|PH7_TK_OSB)) ){
				goto ProbeValue; /* a call, a subscript (a number takes neither) */
			}
			if( (p->nType & PH7_TK_OP) && p->pUserData
			 && ( ((const ph7_expr_op *)p->pUserData)->iOp == EXPR_OP_ARROW
			   || ((const ph7_expr_op *)p->pUserData)->iOp == EXPR_OP_NULLSAFE_ARROW
			   || ((const ph7_expr_op *)p->pUserData)->iOp == EXPR_OP_QUESTY
			   || ( ((const ph7_expr_op *)p->pUserData)->iOp == EXPR_OP_DC
			     && !(p[-1].nType & (PH7_TK_INTEGER|PH7_TK_REAL)) ) ) ){
				/* a member, a ternary (a number takes no `::`: the list's "," or
				 * ")" is wanted there) */
				goto ProbeValue;
			}
			if( (p->nType & PH7_TK_OP) && p->pUserData && (p->nType & PH7_TK_ID) == 0
			 && ((const ph7_expr_op *)p->pUserData)->iPrec >= 5
			 && ((const ph7_expr_op *)p->pUserData)->iOp != EXPR_OP_COMMA
			 && (((const ph7_expr_op *)p->pUserData)->iPrec != 18 || bVar
			   || (bList && ((const ph7_expr_op *)p->pUserData)->iOp == EXPR_OP_ASSIGN)) ){
				/* (an assignment continues only a variable or a destructuring
				 * `[...] =`: `1 = 2` wants the list's "," or ")" at its `=`) */
				p++;
				continue;
			}
			break;
		}
		goto ValueDone;
ProbeValue:
		{
			/* A construct this walk does not read, in a closed value: the value
			 * is php's whole `expr`, so the expression reader judges it, wanting
			 * the list's "," or ")" at a token that cannot continue it. */
			sxi32 rc;
			if( pValEnd == 0 ){
				/* cut short: read it up to the `;` outside any brace, a `{` it
				 * cannot go on with, or the end of the input; whole, it wants the
				 * list's "," or ")" there */
				int iBrace = 0, iDepth = 0;
				for( p = pVal ; p < pEnd ; p++ ){
					if( p->nType & (PH7_TK_LPAREN|PH7_TK_OSB) ){
						iDepth++;
					}else if( p->nType & (PH7_TK_RPAREN|PH7_TK_CSB) ){
						iDepth--;
					}
					if( p->nType & PH7_TK_OCB ){
						if( iBrace <= 0 && iDepth <= 0 && DeclareBraceEndsValue(pVal,p) ){
							break;  /* `declare(a = f() {`: the value is whole there */
						}
						iBrace++;
					}else if( p->nType & PH7_TK_CCB ){
						iBrace--;
					}else if( iBrace <= 0 && (p->nType & PH7_TK_SEMI) ){
						break;
					}
				}
				rc = PH7_GenProbeExprSyntax(&(*pGen),pVal,p,"\",\" or \")\"");
				if( rc != SXRET_OK ){
					return DECLARE_REFUSED(rc);
				}
				if( p >= pEnd ){
					return DECLARE_UNCLOSED(nOpenLine);
				}
				return DECLARE_REFUSED(PH7_GenSyntaxError(&(*pGen),p,"\",\" or \")\""));
			}
			rc = PH7_GenProbeExprSyntax(&(*pGen),pVal,pValEnd,"\",\" or \")\"");
			if( rc != SXRET_OK ){
				return DECLARE_REFUSED(rc);
			}
			p = pValEnd;
		}
ValueDone:
		if( bAttr && PH7_GenAttrStrayAt(pGen,p,"\",\" or \")\"",&rcAttr) ){
			return DECLARE_REFUSED(rcAttr);
		}
		if( p->nType & PH7_TK_COMMA ){
			p++;
			continue;
		}
		if( p->nType & PH7_TK_RPAREN ){
			return SXRET_OK;
		}
		return DECLARE_REFUSED(PH7_GenSyntaxError(&(*pGen),p,"\",\" or \")\""));
	}
#undef DECLARE_REFUSED
#undef DECLARE_UNCLOSED
}
/*
 * What php's compiler says of a directive that is neither ticks nor
 * strict_types: an encoding past the file's first statement is fatal, any
 * other name a warning. SXERR_SYNTAX when the fatal was raised.
 */
static sxi32 DeclareOtherDirective(ph7_gen_state *pGen,SyString *pName,sxu32 nLine)
{
	sxi32 rc;
	if( DeclareNameIs(pName,"encoding",sizeof("encoding")-1) ){
		if( pGen->pCurrent == &pGen->sGlobal && !pGen->bEncodingLocked ){
			return SXRET_OK;  /* its warning was its parser's */
		}
		rc = PH7_GenCompileError(pGen,E_ERROR,nLine,
			"Encoding declaration pragma must be the very first statement in the script");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	/* Any other name is php's E_COMPILE_WARNING, spelled as written. */
	PH7_GenCompileError(&(*pGen),128 /* E_COMPILE_WARNING */,nLine,"Unsupported declare '%z'",pName);
	return SXRET_OK;
}
PH7_PRIVATE sxi32 PH7_CompileDeclare(ph7_gen_state *pGen)
{
	sxu32 nLine = pGen->pIn->nLine;
	SyToken *pBodyEnd = 0;
	SyToken *pBodyStart;
	SyToken *pCursor;
	int bHasStrictTypes;
	int bBlockForm;
	int bStmtForm;
	int bPlacementOk;
	int bTicks = 0;       /* a ticks directive was given... */
	sxi32 nTicks = 0;     /* ...and its value */
	sxi32 rc;
	pGen->pIn++; /* Jump the 'declare' keyword */
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_LPAREN) == 0 /*'('*/ ){
		rc = PH7_GenSyntaxError(pGen,pGen->pIn < pGen->pEnd ? pGen->pIn : 0,"\"(\"");
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		goto Synchro;
	}
	pGen->pIn++; /* Jump the left parenthesis */
	rc = GenStateDeclareHeadScan(&(*pGen),&pGen->pIn[-1],pGen->pIn);
	if( rc != SXRET_OK ){
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
	}
	pBodyStart = pGen->pIn;
	/* Delimit the directive body (between the outer '(' and its matching ')'). */
	PH7_DelimitNestedTokens(pGen->pIn,pGen->pEnd,PH7_TK_LPAREN/*'('*/,PH7_TK_RPAREN/*')'*/,&pBodyEnd);
	if( pBodyEnd >= pGen->pEnd ){
		rc = PH7_GenSyntaxError(pGen,pGen->pIn < pGen->pEnd ? pGen->pIn : 0,"\")\"");
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		return SXRET_OK;
	}
	/* Update the cursor past the closing ')'. pBodyStart..pBodyEnd (exclusive)
	 * now delimits the comma-separated directive list. */
	pGen->pIn = &pBodyEnd[1];
	if( SySetUsed(&pGen->aTrivia) > 0 ){
		/* `declare(...) #[A] ;`: the group opens the body's statement, which only
		 * a closure takes -- php names the token after it */
		SyToken *pAt = pGen->pIn < pGen->pEnd ? pGen->pIn : PH7_ExprTokenInStream(pGen,pGen->pEnd);
		if( pAt && PH7_GenAttrKeyedTo(pGen,pAt)
		 && PH7_ReservedWordKind(pAt) != PH7_RSV_FUNC && PH7_ReservedWordKind(pAt) != PH7_RSV_STATIC ){
			rc = PH7_GenSyntaxError(pGen,pAt,"\"function\" or \"fn\" or \"static\" or \"#[\"");
			pGen->pIn = pGen->pEnd;
			return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
		}
	}
	/* php judges an encoding directive from its parser, as soon as the `)` is
	 * read (zend_handle_encoding_declaration): before the statement after it,
	 * and before any other directive's compile-time refusal. */
	for( pCursor = pBodyStart ; pCursor < pBodyEnd ; pCursor = &DeclareValueEnd(&pCursor[2],pBodyEnd)[1] ){
		if( !DeclareNameIs(&pCursor->sData,"encoding",sizeof("encoding")-1) ){
			continue;
		}
		if( !DeclareValueIsLiteral(&pCursor[2],DeclareValueEnd(&pCursor[2],pBodyEnd)) ){
			/* php throws a CompileError here, so eval() lets a catch take it;
			 * raised from the parser, so a fatal one has no stack trace */
			pGen->iFatalTrace = PH7_FATAL_TRACE_NONE;
			rc = PH7_GenCompileError(pGen,PH7_E_COMPILE_THROW,nLine,"Encoding must be a literal");
			return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
		}
		/* php always ignores declare(encoding=...) unless it was built with Zend
		 * multibyte, and says so in these exact words (an E_COMPILE_WARNING) */
		PH7_GenCompileError(&(*pGen),128 /* E_COMPILE_WARNING */,nLine,
			"declare(encoding=...) ignored because Zend multibyte feature is turned off by settings");
	}
	if( pGen->pIn >= pGen->pEnd && GenStateAtChunkEofStmt(pGen) ){
		/* Ran out of input: php's parser has an unfinished statement and names
		 * that, not a sentence about `declare` (the shared end-of-input check
		 * in compile.c words every other statement the same way). A chunk that
		 * ends at `?>` instead is php's `;`. */
		rc = PH7_GenSyntaxError(&(*pGen),0,0);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
	}
	/* `declare(...): ... enddeclare;` is php's alternative syntax for the braced
	 * body, and `declare(...) statement` its unbraced one: both count as block
	 * mode. */
	bBlockForm = ( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_SEMI) == 0 ) ? 1 : 0;
	bStmtForm = bBlockForm && (pGen->pIn->nType & (PH7_TK_OCB|PH7_TK_COLON)) == 0;
	bPlacementOk = ( pGen->pCurrent == &pGen->sGlobal && !pGen->bStrictTypesLocked );
	bHasStrictTypes = 0;
	/* First pass: find a strict_types directive. php compiles the directives in
	 * order, each value's literal check first: the ones up to strict_types are
	 * judged before its placement and block-form rules. */
	for( pCursor = pBodyStart ; pCursor < pBodyEnd ; pCursor = &DeclareValueEnd(&pCursor[2],pBodyEnd)[1] ){
		if( DeclareNameIs(&pCursor->sData, "strict_types", sizeof("strict_types")-1) ){
			bHasStrictTypes = 1;
			break;
		}
	}
	if( bHasStrictTypes ){
		/* ...and when its own rules will refuse it, what the directives before
		 * it say is said first */
		SyToken *pStrict = pCursor;
		int bStrictRefused = bBlockForm || !bPlacementOk;
		for( pCursor = pBodyStart ; pCursor <= pStrict ; pCursor = &DeclareValueEnd(&pCursor[2],pBodyEnd)[1] ){
			if( !DeclareValueIsLiteral(&pCursor[2],DeclareValueEnd(&pCursor[2],pBodyEnd)) ){
				rc = PH7_GenCompileError(pGen,E_ERROR,nLine,"declare(%z) value must be a literal",&pCursor->sData);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
			}
			if( bStrictRefused && pCursor < pStrict
			 && !DeclareNameIs(&pCursor->sData,"ticks",sizeof("ticks")-1)
			 && !DeclareNameIs(&pCursor->sData,"strict_types",sizeof("strict_types")-1) ){
				rc = DeclareOtherDirective(&(*pGen),&pCursor->sData,nLine);
				if( rc != SXRET_OK ){
					return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
				}
			}
		}
	}
	/* php asks where the declaration stands before how it is written
	 * (zend_compile_declare: zend_is_first_statement, then the block test) */
	if( bHasStrictTypes && (bBlockForm || !bPlacementOk) ){
		rc = PH7_GenCompileError(pGen,E_ERROR,nLine,!bPlacementOk
			? "strict_types declaration must be the very first statement in the script"
			: "strict_types declaration must not use block mode");
		if( rc == SXERR_ABORT ) return SXERR_ABORT;
		if( bBlockForm && pGen->bFatalHeld ){
			/* php compiles the declare after the whole file parsed: its body,
			 * read on as the next statement, may hold the file's syntax error */
			pGen->bFatalArmed = 1;
			if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_COLON) ){
				/* the `:` form's body, down to its `enddeclare` */
				rc = PH7_CompileBlock(&(*pGen),PH7_TKWRD_ENDDEC);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
			}
			if( bStmtForm ){
				/* ...as the declare's own statement, as the other directives'
				 * is below: `declare(strict_types=1) public;` is the `public`
				 * with nothing wanted, not a stray at the file's top level */
				rc = GenStateEnterBlock(&(*pGen),GEN_BLOCK_STD,PH7_VmInstrLength(pGen->pVm),0,0);
				if( rc != SXRET_OK ){
					return SXERR_ABORT;
				}
				rc = PH7_CompileBlock(&(*pGen),0);
				if( rc == SXERR_ABORT ){
					return SXERR_ABORT;
				}
				GenStateLeaveBlock(&(*pGen),0);
			}
		}
		return SXRET_OK;
	}
	/* Second pass: iterate comma-separated directives and apply each. */
	pCursor = pBodyStart;
	while( pCursor < pBodyEnd ){
		SyToken *pNameTok;
		SyToken *pEqTok;
		SyToken *pValTok;
		SyString *pDirName;
		int bIsStrict;
		int iStrictValue;
		pNameTok = pCursor;
		if( (pNameTok->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0 ){
			rc = PH7_GenCompileError(pGen,E_PARSE,nLine,
				"declare: Expecting a directive name");
			if( rc == SXERR_ABORT ) return SXERR_ABORT;
			return SXRET_OK;
		}
		pEqTok = pNameTok + 1;
		if( pEqTok >= pBodyEnd || (pEqTok->nType & PH7_TK_EQUAL) == 0 ){
			rc = PH7_GenCompileError(pGen,E_PARSE,nLine,
				"declare: Expecting '=' after directive name");
			if( rc == SXERR_ABORT ) return SXERR_ABORT;
			return SXRET_OK;
		}
		pValTok = pEqTok + 1;
		if( pValTok >= pBodyEnd ){
			rc = PH7_GenCompileError(pGen,E_PARSE,nLine,
				"declare: Expecting value after '='");
			if( rc == SXERR_ABORT ) return SXERR_ABORT;
			return SXRET_OK;
		}
		pDirName = &pNameTok->sData;
		if( !DeclareValueIsLiteral(pValTok,DeclareValueEnd(pValTok,pBodyEnd)) ){
			/* php's first word on every directive (an encoding's was its parser's) */
			rc = PH7_GenCompileError(pGen,E_ERROR,nLine,"declare(%z) value must be a literal",pDirName);
			if( rc == SXERR_ABORT ) return SXERR_ABORT;
			return SXRET_OK;
		}
		bIsStrict = DeclareNameIs(pDirName, "strict_types", sizeof("strict_types")-1);
		if( bIsStrict ){
			/* strict_types value must be an integer 0 or 1, written in any base
			 * (a `.` fold is a string) */
			SyToken *pValEnd = DeclareValueEnd(pValTok,pBodyEnd);
			SyToken *pLit = DeclareValueUnwrap(pValTok,&pValEnd);
			iStrictValue = -1;
			if( pValEnd - pLit == 1 && (pLit->nType & PH7_TK_INTEGER) ){
				sxi64 iVal = DeclareIntegerValue(pLit);
				if( iVal == 0 || iVal == 1 ){
					iStrictValue = (int)iVal;
				}
			}
			if( iStrictValue != 0 && iStrictValue != 1 ){
				rc = PH7_GenCompileError(pGen,E_ERROR,nLine,
					"strict_types declaration must have 0 or 1 as its value");
				if( rc == SXERR_ABORT ) return SXERR_ABORT;
				return SXRET_OK;
			}
			pGen->bStrictTypes = (sxi8)iStrictValue;
		}else if( DeclareNameIs(pDirName, "ticks", sizeof("ticks")-1) ){
			/* php's zval_get_long() of the literal. The tick instructions are
			 * emitted by the statement loop (GenStateEmitTick); this sets what
			 * they count to, for the body or for the rest of the file. */
			{
				SyToken *pLitEnd = DeclareValueEnd(pValTok,pBodyEnd);
				SyToken *pLit = DeclareValueUnwrap(pValTok,&pLitEnd);
				if( pLitEnd - pLit > 1 ){
					/* literals joined by `.`: the string php's parser folded them to */
					SyToken *pTmpIn,*pTmpEnd;
					SySet *pSaved = PH7_VmGetByteCodeContainer(pGen->pVm);
					SySet sCode;
					ph7_value sVal;
					SySetInit(&sCode,&pGen->pVm->sAllocator,sizeof(VmInstr));
					PH7_VmSetByteCodeContainer(pGen->pVm,&sCode);
					SWAP_DELIMITER(pGen,pLit,pLitEnd);
					rc = PH7_CompileExpr(&(*pGen),0,0);
					RE_SWAP_DELIMITER(pGen);
					PH7_VmEmitInstr(pGen->pVm,PH7_OP_DONE,1,0,0,0);
					PH7_VmSetByteCodeContainer(pGen->pVm,pSaved);
					if( rc == SXERR_ABORT ){
						SySetRelease(&sCode);
						return SXERR_ABORT;
					}
					PH7_MemObjInit(pGen->pVm,&sVal);
					if( PH7_VmEvalConstExpr(pGen->pVm,&sCode,&sVal) ){
						PH7_MemObjToInteger(&sVal);
						nTicks = (sxi32)sVal.x.iVal;
					}
					PH7_MemObjRelease(&sVal);
					SySetRelease(&sCode);
				}else if( pLit->nType & PH7_TK_INTEGER ){
					nTicks = (sxi32)DeclareIntegerValue(pLit);
				}else{
					ph7_value sVal;
					PH7_MemObjInitFromString(pGen->pVm,&sVal,&pLit->sData);
					PH7_MemObjToInteger(&sVal);
					nTicks = (sxi32)sVal.x.iVal;
					PH7_MemObjRelease(&sVal);
				}
				bTicks = 1;
			}
		}else{
			rc = DeclareOtherDirective(&(*pGen),pDirName,nLine);
			if( rc != SXRET_OK ){
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
			}
		}
		pCursor = DeclareValueEnd(pValTok,pBodyEnd);
		/* Consume separating comma (or end). */
		if( pCursor < pBodyEnd ){
			if( (pCursor->nType & PH7_TK_COMMA) == 0 ){
				rc = PH7_GenCompileError(pGen,E_PARSE,nLine,
					"declare: Expecting ',' or ')' after directive value");
				if( rc == SXERR_ABORT ) return SXERR_ABORT;
				return SXRET_OK;
			}
			pCursor++;
		}
	}
	/* Declares never lock the first-statement rule: PHP allows another
	 * declare(strict_types) to follow immediately, or a declare(ticks)
	 * to precede strict_types. Only non-declare statements lock. */
	if( bTicks && !bBlockForm ){
		/* `declare(ticks=N);` holds for the rest of the FILE, function bodies
		 * written there included. */
		pGen->nTicks = nTicks;
	}
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_COLON) ){
		/* The alternative-syntax body is compiled here, so the whole construct is
		 * one statement (a braced body is left to the caller as a plain block --
		 * unless it is ticked, which scopes the ticks to it as php does). */
		sxi32 nOuter = pGen->nTicks;
		if( bTicks ){
			pGen->nTicks = nTicks;
		}
		rc = PH7_CompileBlock(&(*pGen),PH7_TKWRD_ENDDEC);
		pGen->nTicks = nOuter;
		return rc;
	}
	if( bStmtForm ){
		/* The one statement is the declare's own body, as if braced: no top-level
		 * code that would make a later declare(strict_types) too late, no file
		 * statement list a stray `else` would be ending, and php's `statement`
		 * takes no declaration (CompileBlock's bare body refuses one). */
		sxi32 nOuter = pGen->nTicks;
		if( bTicks ){
			pGen->nTicks = nTicks;
		}
		rc = GenStateEnterBlock(&(*pGen),GEN_BLOCK_STD,PH7_VmInstrLength(pGen->pVm),0,0);
		if( rc != SXRET_OK ){
			return SXERR_ABORT;
		}
		rc = PH7_CompileBlock(&(*pGen),0);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		GenStateLeaveBlock(&(*pGen),0);
		pGen->nTicks = nOuter;
		return SXRET_OK;
	}
	if( bBlockForm ){
		/* The braced body is php's zend_compile_stmt, not its top-level walk: a
		 * declaration in it binds when execution reaches it. */
		sxi32 nOuter = pGen->nTicks;
		if( bTicks ){
			pGen->nTicks = nTicks;
		}
		rc = PH7_CompileBlock(&(*pGen),0);
		pGen->nTicks = nOuter;
		return rc;
	}
	return SXRET_OK;
Synchro:
	/* Sycnhronize with the first semi-colon ';' or curly braces '{' */
	while( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & (PH7_TK_SEMI/*';'*/|PH7_TK_OCB/*'{'*/)) == 0 ){
		pGen->pIn++;
	}
	return SXRET_OK;
}
/*
 * Compile a class constant.
 * According to the PHP language reference manual
 *  Class Constants
 *   It is possible to define constant values on a per-class basis remaining
 *   the same and unchangeable. Constants differ from normal variables in that
 *   you don't use the $ symbol to declare or use them.
 *   The value must be a constant expression, not (for example) a variable,
 *   a property, a result of a mathematical operation, or a function call.
 *   It's also possible for interfaces to have constants.
 * Symisc eXtension.
 *  PH7 allow any complex expression to be associated with the constant while
 *  the zend engine would allow only simple scalar value.
 *  Example:
 *   class Test{
 *        const MyConst = "Hello"."world: ".rand_str(3); //concatenation operation + Function call
 *   };
 *   var_dump(TEST::MyConst);
 *   Refer to the official documentation for more information on the powerful extension
 *   introduced by the PH7 engine to the OO subsystem.
 */
/*
 * Exception handling.
 *  According to the PHP language reference manual
 *    An exception can be thrown, and caught ("catched") within PHP. Code may be surrounded
 *    in a try block, to facilitate the catching of potential exceptions. Each try must have
 *    at least one corresponding catch block. Multiple catch blocks can be used to catch
 *    different classes of exceptions. Normal execution (when no exception is thrown within
 *    the try block, or when a catch matching the thrown exception's class is not present)
 *    will continue after that last catch block defined in sequence. Exceptions can be thrown
 *    (or re-thrown) within a catch block.
 *    When an exception is thrown, code following the statement will not be executed, and PHP
 *    will attempt to find the first matching catch block. If an exception is not caught, a PHP
 *    Fatal Error will be issued with an "Uncaught Exception ..." message, unless a handler has
 *    been defined with set_exception_handler().
 *    The thrown object must be an instance of the Exception class or a subclass of Exception.
 *    Trying to throw an object that is not will result in a PHP Fatal Error.
 */
/*
 * Expression tree validator callback associated with the 'throw' statement.
 * Return SXRET_OK if the tree form a valid expression.Any other error
 * indicates failure.
 */
static sxi32 GenStateThrowNodeValidator(ph7_gen_state *pGen,ph7_expr_node *pRoot)
{
	/* php decides throwability at RUNTIME: `throw 5` compiles and raises the
	 * catchable Error "Can only throw objects" when it executes, and a
	 * non-Throwable object raises "Cannot throw objects that do not implement
	 * Throwable". This used to whitelist a handful of expression shapes and
	 * reject the rest at compile time as a "friendlier" error, which meant the
	 * program never ran and no catch could ever see it — and it was inconsistent
	 * anyway, since `throw $v` (a variable holding an int) always compiled and
	 * fell through to the same runtime path. OP_THROW now owns the whole rule,
	 * so accept any expression here; `throw;` with no operand is still rejected
	 * by PH7_CompileThrow's SXERR_EMPTY branch. */
	SXUNUSED(pGen);
	SXUNUSED(pRoot);
	return SXRET_OK;
}
/*
 * Compile a 'throw' statement.
 * throw: This is how you trigger an exception.
 * Each "throw" block must have at least one "catch" block associated with it.
 */
PH7_PRIVATE sxi32 PH7_CompileThrow(ph7_gen_state *pGen)
{
	GenBlock *pBlock;
	sxu32 nIdx;
	sxi32 rc;
	pGen->pIn++; /* Jump the 'throw' keyword */
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_COMMA)
	 && PH7_GenOperandGroupRefused(pGen,pGen->pIn,&rc) ){
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;   /* `throw #[A] , 1;` */
	}
	/* Compile the expression */
	rc = PH7_CompileExpr(&(*pGen),EXPR_FLAG_RDONLY_LOAD,GenStateThrowNodeValidator);
	if( rc == SXERR_EMPTY && PH7_GenOperandGroupRefused(pGen,pGen->pIn < pGen->pEnd ? pGen->pIn : 0,&rc) ){
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;   /* `throw #[A] ;` */
	}
	if( rc == SXERR_EMPTY ){
		/* php's grammar wants the operand: it names the token standing there. */
		rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn < pGen->pEnd ? pGen->pIn : 0,0);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		return SXRET_OK;
	}
	pBlock = pGen->pCurrent;
	/* Point to the top most function or try block and emit the forward jump */
	while(pBlock->pParent){
		if( pBlock->iFlags & (GEN_BLOCK_EXCEPTION|GEN_BLOCK_FUNC) ){
			break;
		}
		/* Point to the parent block */
		pBlock = pBlock->pParent;
	}
	/* Emit the throw instruction */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_THROW,0,0,0,&nIdx);
	/* Emit the jump */
	GenStateNewJumpFixup(pBlock,PH7_OP_THROW,nIdx);
	return SXRET_OK;
}
/*
 * Compile a PHP 8.0 'throw' expression.
 * Called from the expression code generator when a 'throw' keyword is
 * encountered in an expression context (e.g. `$x ?? throw new E()`).
 * Reuses PH7_OP_THROW and the throw-statement's jump-fixup machinery;
 * the validator guarantees the operand is a valid exception target.
 */
PH7_PRIVATE sxi32 PH7_CompileThrowExpr(ph7_gen_state *pGen, sxi32 iCompileFlag)
{
	sxu32 nLine = pGen->pIn->nLine;
	GenBlock *pBlock;
	sxu32 nIdx;
	sxu32 nErrBefore;
	sxi32 rc;
	(void)iCompileFlag;
	pGen->pIn++; /* Skip 'throw' */
	if( pGen->pIn >= pGen->pEnd ){
		rc = PH7_GenCompileError(&(*pGen),E_ERROR,nLine,
			"throw: Expecting an exception class instance");
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		return SXRET_OK;
	}
	nErrBefore = pGen->nErr;
	rc = PH7_CompileExpr(&(*pGen),EXPR_FLAG_RDONLY_LOAD,GenStateThrowNodeValidator);
	if( rc == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	if( rc == SXERR_EMPTY && pGen->nErr == nErrBefore ){
		/* (an operand whose own syntax error was reported left nothing to compile:
		 * that error is the answer -- a fatal of PHL's own after it turned eval()'s
		 * ParseError into an uncatchable one) */
		rc = PH7_GenCompileError(&(*pGen),E_ERROR,nLine,
			"throw: Expecting an exception class instance");
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		return SXRET_OK;
	}
	/* Walk up to nearest exception/function block for the jump target */
	pBlock = pGen->pCurrent;
	while( pBlock->pParent ){
		if( pBlock->iFlags & (GEN_BLOCK_EXCEPTION|GEN_BLOCK_FUNC) ){
			break;
		}
		pBlock = pBlock->pParent;
	}
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_THROW,0,0,0,&nIdx);
	GenStateNewJumpFixup(pBlock,PH7_OP_THROW,nIdx);
	return SXRET_OK;
}
/*
 * ROOT C: parse a single `catch (A | B $e)` header (no body) into an
 * ph7_exception_block. On success pGen->pIn is positioned at the catch body's
 * opening '{'. Mirrors the header parsing in PH7_CompileCatch but leaves body
 * compilation to the caller (which emits it inline). Returns SXRET_OK, or a
 * compile error propagated from the parser.
 */
/*
 * Whether the catch header from its `(` at pOpen reads well up to pTo -- names
 * joined by `|`, an optional variable, the `)` -- so that an attribute group
 * keyed to pTo is the first thing php's parser refuses there.
 */
static int GenStateCatchHeadCleanTo(SyToken *pOpen,SyToken *pTo)
{
	SyToken *p;
	int iState = 0;   /* 0 a name wanted, 1 after a name, 2 after the variable, 3 after `)` */
	if( pOpen >= pTo || (pOpen->nType & PH7_TK_LPAREN) == 0 ){
		return 1;
	}
	for( p = &pOpen[1] ; p < pTo ; p++ ){
		if( p->nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_NSSEP) ){
			if( iState == 0 || (iState == 1 && ((p->nType & PH7_TK_NSSEP) || (p[-1].nType & PH7_TK_NSSEP))) ){
				iState = 1;
				continue;
			}
			return 0;
		}
		if( p->sData.nByte == 1 && p->sData.zString[0] == '|' ){
			if( iState != 1 ){
				return 0;
			}
			iState = 0;
			continue;
		}
		if( p->nType & PH7_TK_DOLLAR ){
			if( iState != 1 ){
				return 0;
			}
			if( &p[1] < pTo ){
				p++;
			}
			iState = 2;
			continue;
		}
		if( p->nType & PH7_TK_RPAREN ){
			if( iState != 1 && iState != 2 ){
				return 0;
			}
			iState = 3;
			continue;
		}
		return 0;
	}
	return 1;
}
/*
 * php's grammar for a catch header, `catch ( Name ( | Name )* [ $var ] ) {`,
 * judged from the `catch` keyword at pKw before the header is compiled. A
 * missing `(` wants one; where a name must start (first, or after `|`) a
 * stray token is named alone; after a name or the variable it wants the `)`
 * an optional variable allows; after the `)` only the `{` may follow. A
 * scope word (self, parent, static) parses as a name and is then php's
 * compile fatal "Bad class name in the catch statement". Answers SXRET_OK
 * when the header is well formed.
 */
static sxi32 GenStateCatchHeaderGrammar(ph7_gen_state *pGen,SyToken *pKw)
{
	SyToken *pEnd = pGen->pEnd;
	SyToken *p = &pKw[1];
	int bScopeWord = 0;
	SyToken *pFqScope = 0;   /* a `\self` before any bare scope word */
	sxi32 rc;
	if( SySetUsed(&pGen->aTrivia) > 0 ){
		/* No attribute group stands anywhere in a catch header: php names the
		 * first, wanting what that position wanted (`catch #[A] (` its `(`, after
		 * a name its `)`, after the `)` the body's `{`) */
		SyToken *t;
		for( t = p ; t < pEnd ; t++ ){
			if( PH7_GenAttrKeyedTo(pGen,t) ){
				const char *zWant;
				if( !GenStateCatchHeadCleanTo(p,t) ){
					break;   /* a token before the group is the parser's error first (`catch ( E F $e #[A] )`) */
				}
				zWant = t == p ? "\"(\"" : ((t->nType & PH7_TK_OCB) ? "\"{\""
					: ( ((t[-1].nType & PH7_TK_LPAREN) || (t[-1].sData.nByte == 1 && t[-1].sData.zString[0] == '|')) ? 0 : "\")\"" ));
				PH7_GenAttrStrayAt(pGen,t,zWant,&rc);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			if( (t->nType & (PH7_TK_OCB|PH7_TK_SEMI)) || (t == p && (t->nType & PH7_TK_LPAREN) == 0) ){
				break;   /* (a missing `(` is named first: `catch E | F $e #[A] )`) */
			}
		}
	}
	if( p >= pEnd || (p->nType & PH7_TK_LPAREN) == 0 ){
		rc = PH7_GenSyntaxError(pGen,p < pEnd ? p : 0,"\"(\"");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	p++;
	for( ;; ){
		SyToken *pName = p;
		if( p < pEnd && (p->nType & PH7_TK_NSSEP) && &p[1] < pEnd && (p[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
			p++;
		}
		if( p >= pEnd || (p->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0 ){
			rc = PH7_GenSyntaxError(pGen,pName < pEnd ? pName : 0,0);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( pName != p && !bScopeWord && pFqScope == 0 && PH7_TokIsFqScopeWord(pName,pEnd) ){
			pFqScope = pName;   /* `catch (\self $e)`, refused once the clause parsed */
		}
		if( pName == p && (p->nType & PH7_TK_KEYWORD)
		 && ( SX_PTR_TO_INT(p->pUserData) == PH7_TKWRD_STATIC || SX_PTR_TO_INT(p->pUserData) == PH7_TKWRD_SELF
		   || SX_PTR_TO_INT(p->pUserData) == PH7_TKWRD_PARENT ) ){
			bScopeWord = pFqScope == 0;
		}else if( pName == p && ( PH7_TokIsEnumKeyword(p,pEnd)   /* (`catch (enum E $e)`: T_ENUM) */
		  || ( PH7_ReservedWordKind(p) != PH7_RSV_NONE
		    && !(&p[1] < pEnd && (p[1].nType & PH7_TK_NSSEP)
		         && p->sData.zString + p->sData.nByte == p[1].sData.zString) ) ) ){
			/* `catch (finally $e)`, `catch (A | fn $e)`: a reserved word names no
			 * class (`\finally` and `namespace\A` are names, `public \A` is not) */
			rc = PH7_GenSyntaxError(pGen,p,0);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		p++;
		/* one qualified name is one token to php's lexer: `static \A\B` is two
		 * names side by side, the second named */
		while( p + 1 < pEnd && (p->nType & PH7_TK_NSSEP) && (p[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD))
		    && GenStateTokensGlued(&p[-1],p) ){
			p += 2;
		}
		if( p < pEnd && (p->nType & PH7_TK_OP) && p->sData.nByte == 1 && p->sData.zString[0] == '|' ){
			p++;
			continue;
		}
		break;
	}
	if( p < pEnd && (p->nType & PH7_TK_DOLLAR) ){
		if( &p[1] < pEnd && (p[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
			p += 2;
		}else{
			/* a `$` that opens no name is the bare `$` token to php's lexer */
			rc = PH7_GenCompileError(pGen,E_PARSE,p->nLine,"syntax error, unexpected token \"$\", expecting \")\"");
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
	}
	if( p >= pEnd || (p->nType & PH7_TK_RPAREN) == 0 ){
		rc = PH7_GenSyntaxError(pGen,p < pEnd ? p : 0,"\")\"");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	p++;
	if( p >= pEnd || (p->nType & PH7_TK_OCB) == 0 ){
		rc = PH7_GenSyntaxError(pGen,p < pEnd ? p : 0,"\"{\"");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	if( pFqScope ){
		PH7_GenFqScopeWordRefused(pGen,pFqScope,pEnd,&rc);
	}else if( bScopeWord ){
		rc = PH7_GenCompileError(pGen,E_ERROR,pKw->nLine,"Bad class name in the catch statement");
	}else{
		return SXRET_OK;
	}
	if( rc == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	if( pGen->bFatalHeld ){
		/* php's refusal once the file parsed: the clause is well formed, so it is
		 * read on, and a syntax error after it is php's answer instead */
		pGen->bFatalArmed = 1;
		return SXRET_OK;
	}
	return SXERR_SYNTAX;
}
static sxi32 GenStateParseCatchHeader(ph7_gen_state *pGen, ph7_exception_block *pCatch)
{
	SyString sClassName;
	SyToken *pToken;
	SyString *pName;
	char *zDup;
	sxi32 rc;
	SyZero(pCatch,sizeof(ph7_exception_block));
	SySetInit(&pCatch->aClasses,&pGen->pVm->sAllocator,sizeof(SyString));
	pGen->pIn++; /* Jump the 'catch' keyword (first: the caller's loop stops on it) */
	rc = GenStateCatchHeaderGrammar(&(*pGen),&pGen->pIn[-1]);
	if( rc != SXRET_OK ){
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_INVALID;
	}
	/* Inline catches compile into the function's own container; pByteCode stays NULL. */
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_LPAREN) == 0 ){
		pToken = pGen->pIn; if( pToken >= pGen->pEnd ){ pToken--; }
		PH7_GenCompileError(pGen,E_PARSE,pToken->nLine,"syntax error, unexpected %s \"%z\"",
			TokenTypeName(pToken->nType),&pToken->sData);
		return SXERR_INVALID;
	}
	pGen->pIn++; /* '(' */
	for(;;){
		SyBlob sResolved;
		SyBlobInit(&sResolved,&pGen->pVm->sAllocator);
		if( GenStateParseClassReference(pGen,&sResolved) != SXRET_OK ){
			SyBlobRelease(&sResolved);
			pToken = pGen->pIn; if( pToken >= pGen->pEnd ){ pToken--; }
			PH7_GenCompileError(pGen,E_PARSE,pToken->nLine,"syntax error, unexpected %s \"%z\"",
				TokenTypeName(pToken->nType),&pToken->sData);
			return SXERR_INVALID;
		}
		zDup = SyMemBackendStrDup(&pGen->pVm->sAllocator,
			(const char *)SyBlobData(&sResolved),SyBlobLength(&sResolved));
		SyStringInitFromBuf(&sClassName,zDup,SyBlobLength(&sResolved));
		SyBlobRelease(&sResolved);
		if( zDup == 0 ){ return SXERR_ABORT; }
		rc = SySetPut(&pCatch->aClasses,(const void *)&sClassName);
		if( rc != SXRET_OK ){ return SXERR_ABORT; }
		if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_OP) &&
			pGen->pIn->sData.nByte == 1 && pGen->pIn->sData.zString[0] == '|' ){
			pGen->pIn++; continue;
		}
		break;
	}
	/* PHP 8.0 non-capturing catch: `catch (Type)` / `catch (A|B)` with no
	 * variable. sThis stays empty (SyZero'd above) so the runtime skips binding. */
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_RPAREN) ){
		pGen->pIn++; /* ')' */
		return SXRET_OK;
	}
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_DOLLAR) == 0 ||
		&pGen->pIn[1] >= pGen->pEnd || (pGen->pIn[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0
		|| !PH7_TokenFollowsDollar(&pGen->pIn[1]) ){
		pToken = pGen->pIn; if( pToken >= pGen->pEnd ){ pToken--; }
		PH7_GenCompileError(pGen,E_PARSE,pToken->nLine,"syntax error, unexpected %s \"%z\"",
			TokenTypeName(pToken->nType),&pToken->sData);
		return SXERR_INVALID;
	}
	pGen->pIn++; /* '$' */
	PH7_GenNoteCvName(pGen,pGen->pIn);   /* php's CV slot for the catch variable */
	if( pGen->pIn->sData.nByte == sizeof("this")-1
	 && SyMemcmp(pGen->pIn->sData.zString,"this",sizeof("this")-1) == 0 ){
		/* `catch (E $this)`: the catch variable is assigned, and $this never is */
		sxi32 rcThis = PH7_GenCompileError(pGen,E_ERROR,pGen->pIn->nLine,"Cannot re-assign $this");
		if( rcThis == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		if( pGen->bFatalHeld ){
			pGen->bFatalArmed = 1;
		}
	}
	/* the interned spelling: the frame keys the variable under these bytes, and
	 * it outlives this record (an eval()'s catch binds its caller's variable) */
	pName = &pGen->pIn->sData;
	zDup = (char *)PH7_GenInternVarName(&(*pGen),pName);
	if( zDup == 0 ){ return SXERR_ABORT; }
	SyStringInitFromBuf(&pCatch->sThis,zDup,pName->nByte);
	pGen->pIn++;
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_RPAREN) == 0 ){
		pToken = pGen->pIn; if( pToken >= pGen->pEnd ){ pToken--; }
		PH7_GenCompileError(pGen,E_PARSE,pToken->nLine,"syntax error, unexpected %s \"%z\"",
			TokenTypeName(pToken->nType),&pToken->sData);
		return SXERR_INVALID;
	}
	pGen->pIn++; /* ')' */
	return SXRET_OK;
}
/*
 * An attribute group right before a try's `catch` or `finally` (`} #[A] catch`):
 * php's grammar ends the try there, its clauses being optional, and takes the
 * group for a statement's -- which no `catch` opens, so it names the word. Answers
 * 1, with *pRc, when it refused; the cursor is past the try's block.
 */
static int GenStateTryClauseAfterGroup(ph7_gen_state *pGen,sxi32 *pRc)
{
	if( pGen->pIn >= pGen->pEnd || SySetUsed(&pGen->aTrivia) == 0 || (pGen->pIn->nType & PH7_TK_KEYWORD) == 0
	 || ( SX_PTR_TO_INT(pGen->pIn->pUserData) != PH7_TKWRD_CATCH && SX_PTR_TO_INT(pGen->pIn->pUserData) != PH7_TKWRD_FINALLY )
	 || !PH7_GenAttrKeyedTo(pGen,pGen->pIn) ){
		return 0;
	}
	*pRc = PH7_GenSyntaxError(pGen,pGen->pIn,0);
	pGen->pIn = pGen->pEnd;
	return 1;
}
/*
 * ROOT C: compile try/catch/finally INLINE into the current (function) bytecode
 * container. Used only for generator bodies so a `yield` inside a catch/finally
 * suspends correctly (the legacy path runs them via a detached VmLocalExec whose
 * pc/stack a generator resume cannot restore). Layout (see the block comment on
 * VmThrowException):
 *
 *    LOAD_EXCEPTION p3=pExc            ; push handler + transparent frame
 *    <try body>
 *    POP_EXCEPTION  p3=pExc            ; normal completion (seeds finally or pops)
 *    JMP  -> finally|end
 *  Lh: CATCH p3=pExc iP1=k             ; throw lands here, binds $e
 *    <catch body>
 *    JMP  -> finally|end
 *    ... more catches ...
 *  Lfin: <finally body>
 *    END_FINALLY p3=pExc               ; dispatch pending action
 *  Lend:
 */
static sxi32 PH7_CompileTryInline(ph7_gen_state *pGen, ph7_exception *pException)
{
	sxu32 nLine = pGen->pIn->nLine;
	GenBlock *pTry;
	VmInstr *pInstr;
	sxu32 idxLoad = 0, idxNormalJmp = 0, iLpop;
	SySet aCatchJmp;         /* instruction indices of each catch-end JMP, to fix later */
	sxi32 rc;
	SySetInit(&aCatchJmp,&pGen->pVm->sAllocator,sizeof(sxu32));
	/* Marked first: GenStateEnterBlock classifies the try's scopes by it */
	pException->iInlined = 1;
	/* Try block (pUserData=pException so break/continue emit POP_EXCEPTION; passed at
	 * ENTRY so GenStateEnterBlock can classify the scope with it) */
	rc = GenStateEnterBlock(&(*pGen),GEN_BLOCK_EXCEPTION,PH7_VmInstrLength(pGen->pVm),
		pException,&pTry);
	if( rc != SXRET_OK ){ return SXERR_ABORT; }
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOAD_EXCEPTION,0,0,pException,&idxLoad);
	pGen->pIn++; /* Jump the 'try' keyword */
	rc = PH7_CompileBlock(&(*pGen),0);
	if( rc == SXERR_ABORT ){ return SXERR_ABORT; }
	if( GenStateTryClauseAfterGroup(pGen,&rc) ){
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
	}
	GenStateFixJumps(pTry,-1,PH7_VmInstrLength(pGen->pVm));
	iLpop = PH7_VmInstrLength(pGen->pVm);
	/* LOAD_EXCEPTION landing pad = post-try-body (drives inject-drain + break-pop) */
	pInstr = PH7_VmGetInstr(pGen->pVm,idxLoad);
	if( pInstr ){ pInstr->iP2 = iLpop; }
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_POP_EXCEPTION,0,0,pException,0);
	GenStateLeaveBlock(&(*pGen),0);
	/* Normal-completion jump -> finally or end (target fixed after layout) */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_JMP,0,0,0,&idxNormalJmp);
	/* Catch clauses (inline) */
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_KEYWORD) &&
		SX_PTR_TO_INT(pGen->pIn->pUserData) == PH7_TKWRD_CATCH ){
		sxu32 k = 0;
		for(;;){
			ph7_exception_block sCatch;
			GenBlock *pCatchBlk;
			sxu32 idxJmp = 0;
			if( GenStateTryClauseAfterGroup(pGen,&rc) ){
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
			}
			if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_KEYWORD) == 0
				|| SX_PTR_TO_INT(pGen->pIn->pUserData) != PH7_TKWRD_CATCH ){
				break;
			}
			rc = GenStateParseCatchHeader(&(*pGen),&sCatch);
			if( rc == SXERR_ABORT ){ return SXERR_ABORT; }
			if( rc != SXRET_OK ){ return SXERR_INVALID; }
			sCatch.iHandlerPc = PH7_VmInstrLength(pGen->pVm);
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_CATCH,(sxi32)k,0,pException,0);
			/* Tag the catch block with its try so a break/continue leaving the catch counts
			 * this try's finally (VmThrowInline keeps the handler on aException as iInCatch
			 * during the catch, so VmFinallyAdvance can run the finally then take the jump).
			 * Passed at ENTRY: GenStateEnterBlock reads it to classify the block's scope. */
			rc = GenStateEnterBlock(&(*pGen),GEN_BLOCK_EXCEPTION,PH7_VmInstrLength(pGen->pVm),
				pException,&pCatchBlk);
			if( rc != SXRET_OK ){ return SXERR_ABORT; }
			rc = PH7_CompileBlock(&(*pGen),0);
			if( rc == SXERR_ABORT ){ return SXERR_ABORT; }
			{
				VmInstr *pLast = PH7_VmPeekInstr(pGen->pVm);
				pGen->bCatchEndsInTick = (pLast && pLast->iOp == PH7_OP_TICKS) ? 1 : 0;
			}
			GenStateFixJumps(pCatchBlk,-1,PH7_VmInstrLength(pGen->pVm));
			GenStateLeaveBlock(&(*pGen),0);
			/* Pop the handler VmThrowInline re-pushed for this catch (iInCatch) — with a
			 * finally it seeds FALLTHROUGH and keeps the frame; otherwise it tears down. */
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_POP_EXCEPTION,0,0,pException,0);
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_JMP,0,0,0,&idxJmp);
			SySetPut(&aCatchJmp,(const void *)&idxJmp);
			rc = SySetPut(&pException->sEntry,(const void *)&sCatch);
			if( rc != SXRET_OK ){ return SXERR_ABORT; }
			k++;
		}
	}
	if( GenStateTryClauseAfterGroup(pGen,&rc) ){
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
	}
	/* Finally (inline) */
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_KEYWORD) &&
		SX_PTR_TO_INT(pGen->pIn->pUserData) == PH7_TKWRD_FINALLY ){
		GenBlock *pFinBlk;
		pGen->pIn++; /* Jump 'finally' */
		if( pGen->pIn < pGen->pEnd && SySetUsed(&pGen->aTrivia) > 0
		 && PH7_GenAttrStrayAt(pGen,pGen->pIn,"\"{\"",&rc) ){
			pGen->pIn = pGen->pEnd;   /* `finally #[A] {`: only the block may follow */
			return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
		}
		pException->iFinallyPc = PH7_VmInstrLength(pGen->pVm);
		rc = GenStateEnterBlock(&(*pGen),GEN_BLOCK_EXCEPTION|GEN_BLOCK_FINALLY,
			PH7_VmInstrLength(pGen->pVm),0,&pFinBlk);
		if( rc != SXRET_OK ){ return SXERR_ABORT; }
		rc = PH7_CompileBlock(&(*pGen),0);
		if( rc == SXERR_ABORT ){ return SXERR_ABORT; }
		GenStateFixJumps(pFinBlk,-1,PH7_VmInstrLength(pGen->pVm));
		GenStateLeaveBlock(&(*pGen),0);
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_END_FINALLY,0,0,pException,0);
		pException->iHasFinally = 1;
	}
	pException->iEndCatchPc = PH7_VmInstrLength(pGen->pVm);
	/* Fix the normal-completion + catch-end jumps to finally (if any) else end */
	{
		sxu32 iTarget = pException->iHasFinally ? pException->iFinallyPc : pException->iEndCatchPc;
		sxu32 *aJ; sxu32 n;
		pInstr = PH7_VmGetInstr(pGen->pVm,idxNormalJmp);
		if( pInstr ){ pInstr->iP2 = iTarget; }
		aJ = (sxu32 *)SySetBasePtr(&aCatchJmp);
		for( n = 0; n < SySetUsed(&aCatchJmp); ++n ){
			pInstr = PH7_VmGetInstr(pGen->pVm,aJ[n]);
			if( pInstr ){ pInstr->iP2 = iTarget; }
		}
	}
	SySetRelease(&aCatchJmp);
	if( SySetUsed(&pException->sEntry) == 0 && !pException->iHasFinally ){
		PH7_GenCompileError(&(*pGen),E_ERROR,nLine,"Cannot use try without catch or finally");
	}
	/* as PH7_CompileTry: no tick after a try whose last catch body ended in one */
	pGen->bSkipTick = (!pException->iHasFinally && SySetUsed(&pException->sEntry) > 0
		&& pGen->bCatchEndsInTick) ? 1 : 0;
	return SXRET_OK;
}
/*
 * Compile a 'catch' block.
 * Catch: A "catch" block retrieves an exception and creates
 * an object containing the exception information.
 */
static sxi32 PH7_CompileCatch(ph7_gen_state *pGen,ph7_exception *pException)
{
	sxu32 nLine = pGen->pIn->nLine;
	ph7_exception_block sCatch;
	SySet *pInstrContainer;
	SyString sClassName;
	GenBlock *pCatch;
	SyToken *pToken;
	SyString *pName;
	char *zDup;
	sxi32 rc;
	pGen->pIn++; /* Jump the 'catch' keyword */
	rc = GenStateCatchHeaderGrammar(&(*pGen),&pGen->pIn[-1]);
	if( rc != SXRET_OK ){
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_INVALID;
	}
	/* Zero the structure */
	SyZero(&sCatch,sizeof(ph7_exception_block));
	sCatch.nLine = pGen->pIn[-1].nLine; /* (the `catch` keyword, jumped above) */
	/* Initialize fields */
	SySetInit(&sCatch.aClasses,&pException->pVm->sAllocator,sizeof(SyString));
	/* The catch body gets its own bytecode array, allocated (not embedded) so its address
	 * survives both this stack frame and any later growth of pException->sEntry — a
	 * break/continue inside the body records it in its JumpFixup (see JumpFixup). */
	sCatch.pByteCode = (SySet *)SyMemBackendAlloc(&pException->pVm->sAllocator,sizeof(SySet));
	if( sCatch.pByteCode == 0 ){
		goto Mem;
	}
	SySetInit(sCatch.pByteCode,&pException->pVm->sAllocator,sizeof(VmInstr));
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_LPAREN) == 0 /*(*/ ){
			/* Unexpected token,break immediately */
			pToken = pGen->pIn;
			if( pToken >= pGen->pEnd ){
				pToken--;
			}
			rc = PH7_GenCompileError(pGen,E_PARSE,pToken->nLine,
				"syntax error, unexpected %s \"%z\"",
				TokenTypeName(pToken->nType),&pToken->sData);
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			return SXERR_INVALID;
	}
	/* Extract the exception class(es) — supports multi-catch: catch (A | B $e) */
	pGen->pIn++; /* Jump the left parenthesis '(' */
	for(;;){
		SyBlob sResolved;
		SyBlobInit(&sResolved,&pGen->pVm->sAllocator);
		if( GenStateParseClassReference(pGen,&sResolved) != SXRET_OK ){
			SyBlobRelease(&sResolved);
			pToken = pGen->pIn;
			if( pToken >= pGen->pEnd ){
				pToken--;
			}
			rc = PH7_GenCompileError(pGen,E_PARSE,pToken->nLine,
				"syntax error, unexpected %s \"%z\"",
				TokenTypeName(pToken->nType),&pToken->sData);
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			return SXERR_INVALID;
		}
		/* Persist the FQN beyond this function — aClasses outlives the
		 * transient SyBlob allocation. */
		zDup = SyMemBackendStrDup(&pGen->pVm->sAllocator,
			(const char *)SyBlobData(&sResolved),SyBlobLength(&sResolved));
		SyStringInitFromBuf(&sClassName,zDup,SyBlobLength(&sResolved));
		SyBlobRelease(&sResolved);
		if( zDup == 0 ){
			goto Mem;
		}
		rc = SySetPut(&sCatch.aClasses,(const void *)&sClassName);
		if( rc != SXRET_OK ){
			goto Mem;
		}
		/* Check for '|' (multi-catch separator) */
		if( pGen->pIn < pGen->pEnd &&
			(pGen->pIn->nType & PH7_TK_OP) &&
			pGen->pIn->sData.nByte == 1 &&
			pGen->pIn->sData.zString[0] == '|' ){
			pGen->pIn++; /* Consume the '|' */
			continue;
		}
		break;
	}
	/* PHP 8.0 non-capturing catch: `catch (Type)` / `catch (A|B)` with no
	 * variable. sThis stays empty (SyZero'd above) so the runtime skips binding;
	 * jump straight to compiling the block below. */
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_RPAREN) /*)*/ ){
		goto CatchBody;
	}
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_DOLLAR) == 0 /*$*/ ||
		&pGen->pIn[1] >= pGen->pEnd || (pGen->pIn[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0
		|| !PH7_TokenFollowsDollar(&pGen->pIn[1]) ){
			/* Unexpected token,break immediately */
			pToken = pGen->pIn;
			if( pToken >= pGen->pEnd ){
				pToken--;
			}
			if( pToken->nType & PH7_TK_DOLLAR ){
				/* `catch (E $ e)`: a '$' apart from its name is php's lone `token
				 * "$"`, where the variable or the ')' belongs */
				rc = PH7_GenSyntaxError(pGen,pToken,"\")\"");
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_INVALID;
			}
			rc = PH7_GenCompileError(pGen,E_PARSE,pToken->nLine,
				"syntax error, unexpected %s \"%z\"",
				TokenTypeName(pToken->nType),&pToken->sData);
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			return SXERR_INVALID;
	}
	pGen->pIn++; /* Jump the dollar sign */
	PH7_GenNoteCvName(pGen,pGen->pIn);   /* php's CV slot for the catch variable */
	if( pGen->pIn->sData.nByte == sizeof("this")-1
	 && SyMemcmp(pGen->pIn->sData.zString,"this",sizeof("this")-1) == 0 ){
		/* `catch (E $this)`: the catch variable is assigned, and $this never is */
		sxi32 rcThis = PH7_GenCompileError(pGen,E_ERROR,pGen->pIn->nLine,"Cannot re-assign $this");
		if( rcThis == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		if( pGen->bFatalHeld ){
			pGen->bFatalArmed = 1;
		}
	}
	/* The instance name, interned: the frame keys the variable under these bytes,
	 * and it outlives this record (an eval()'s catch binds its caller's variable) */
	pName = &pGen->pIn->sData;
	zDup = (char *)PH7_GenInternVarName(&(*pGen),pName);
	if( zDup == 0 ){
		goto Mem;
	}
	SyStringInitFromBuf(&sCatch.sThis,zDup,pName->nByte);
	pGen->pIn++;
CatchBody:
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_RPAREN) == 0 /*)*/ ){
		/* Unexpected token,break immediately */
		pToken = pGen->pIn;
		if( pToken >= pGen->pEnd ){
			pToken--;
		}
		rc = PH7_GenCompileError(pGen,E_PARSE,pToken->nLine,
			"syntax error, unexpected %s \"%z\"",
			TokenTypeName(pToken->nType),&pToken->sData);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		return SXERR_INVALID;
	}
	/* Compile the block */
	pGen->pIn++; /* Jump the right parenthesis */
	/* Create the catch block. GEN_BLOCK_DETACHED: the body below compiles into
	 * sCatch.pByteCode, not into the enclosing function's array. */
	rc = GenStateEnterBlock(&(*pGen),GEN_BLOCK_EXCEPTION|GEN_BLOCK_DETACHED,PH7_VmInstrLength(pGen->pVm),0,&pCatch);
	if( rc != SXRET_OK ){
		return SXERR_ABORT;
	}
	if( pCatch->nScopeId > 0 && pCatch->nScopeId <= SySetUsed(&pGen->aScope) ){
		/* leaving the catch body runs its try's finally (see GenScope.pTry) */
		((GenScope *)SySetBasePtr(&pGen->aScope))[pCatch->nScopeId - 1].pTry = (void *)pException;
	}
	/* Swap bytecode container */
	pInstrContainer = PH7_VmGetByteCodeContainer(pGen->pVm);
	PH7_VmSetByteCodeContainer(pGen->pVm,sCatch.pByteCode);
	/* Compile the block */
	PH7_CompileBlock(&(*pGen),0);
	{
		VmInstr *pLast = PH7_VmPeekInstr(pGen->pVm);
		pGen->bCatchEndsInTick = (pLast && pLast->iOp == PH7_OP_TICKS) ? 1 : 0;
	}
	/* Fix forward jumps now the destination is resolved  */
	GenStateFixJumps(pCatch,-1,PH7_VmInstrLength(pGen->pVm));
	/* Emit the DONE instruction */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_DONE,0,0,0,0);
	/* Leave the block */
	GenStateLeaveBlock(&(*pGen),0);
	/* Restore the default container */
	PH7_VmSetByteCodeContainer(pGen->pVm,pInstrContainer);
	/* Install the catch block */
	rc = SySetPut(&pException->sEntry,(const void *)&sCatch);
	if( rc != SXRET_OK ){
		goto Mem;
	}
	return SXRET_OK;
Mem:
	PH7_GenCompileError(&(*pGen),E_ERROR,nLine,"Fatal, PH7 engine is running out of memory");
	return SXERR_ABORT;
}
/*
 * Does a catch clause of the try at pGen->pIn (its `try` keyword) declare a
 * label at statement position -- a name and a `:` after a `;`, a brace or
 * another label, the test the statement dispatcher applies? php lets a goto
 * land inside a catch body (its handlers are instruction ranges), and only the
 * inline layout can take one there: a detached catch body is a mini-program
 * entered at its first instruction. Answering yes for a label nothing jumps to
 * only selects that layout.
 */
static SyToken * GenStateSkipPair(SyToken *p,SyToken *pEnd,sxu32 nOpen,sxu32 nClose)
{
	int iDepth = 0;
	for( ; p < pEnd ; p++ ){
		if( p->nType & nOpen ){
			iDepth++;
		}else if( (p->nType & nClose) && --iDepth <= 0 ){
			return p + 1;
		}
	}
	return pEnd;
}
static int GenStateTryCatchHasLabel(ph7_gen_state *pGen)
{
	SyToken *p = pGen->pIn + 1,*pEnd = pGen->pEnd;
	int bLabel = 0;
	if( p >= pEnd || (p->nType & PH7_TK_OCB) == 0 ){
		return 0;
	}
	p = GenStateSkipPair(p,pEnd,PH7_TK_OCB,PH7_TK_CCB);
	while( p < pEnd && (p->nType & PH7_TK_KEYWORD)
	    && SX_PTR_TO_INT(p->pUserData) == PH7_TKWRD_CATCH ){
		SyToken *pOpen;
		p++;
		if( p < pEnd && (p->nType & PH7_TK_LPAREN) ){
			p = GenStateSkipPair(p,pEnd,PH7_TK_LPAREN,PH7_TK_RPAREN);
		}
		if( p >= pEnd || (p->nType & PH7_TK_OCB) == 0 ){
			return 0;
		}
		pOpen = p;
		p = GenStateSkipPair(p,pEnd,PH7_TK_OCB,PH7_TK_CCB);
		for( pOpen++ ; pOpen + 1 < p ; pOpen++ ){
			if( (pOpen->nType & (PH7_TK_KEYWORD|PH7_TK_ID)) && (pOpen[1].nType & PH7_TK_COLON)
			 && (pOpen[-1].nType & (PH7_TK_SEMI|PH7_TK_OCB|PH7_TK_CCB|PH7_TK_COLON))
			 && PH7_ReservedWordKind(pOpen) == PH7_RSV_NONE ){
				bLabel = 1;
			}
		}
	}
	/* A `finally` is fine too: a return leaving the try is OP_DONE, whose drain
	 * runs an inline finally from the owning bytecode (VmDrainFinally) */
	if( bLabel && p < pEnd && (p->nType & PH7_TK_KEYWORD)
	 && SX_PTR_TO_INT(p->pUserData) == PH7_TKWRD_FINALLY ){
		/* With a `finally`, not inside a DETACHED catch body: a return there parks
		 * its value for the enclosing body, and the inline finally chain would not */
		int bDetached;
		(void)GenStateInInlineTry(pGen,&bDetached);
		return !bDetached;
	}
	return bLabel;
}
/*
 * Compile a 'try' block.
 * A function using an exception should be in a "try" block.
 * If the exception does not trigger, the code will continue
 * as normal. However if the exception triggers, an exception
 * is "thrown".
 */
PH7_PRIVATE sxi32 PH7_CompileTry(ph7_gen_state *pGen)
{
	ph7_exception *pException;
	sxu32 nLine = pGen->pIn->nLine;
	GenBlock *pTry;
	sxu32 nJmpIdx;
	int bCatchWritten = 0;
	sxi32 rc;
	/* Create the exception container */
	pException = (ph7_exception *)SyMemBackendAlloc(&pGen->pVm->sAllocator,sizeof(ph7_exception));
	if( pException == 0 ){
		PH7_GenCompileError(&(*pGen),E_ERROR,
			pGen->pIn->nLine,"Fatal, PH7 engine is running out of memory");
		return SXERR_ABORT;
	}
	/* Zero the structure */
	SyZero(pException,sizeof(ph7_exception));
	/* Initialize fields */
	SySetInit(&pException->sEntry,&pGen->pVm->sAllocator,sizeof(ph7_exception_block));
	SySetInit(&pException->sFinally,&pGen->pVm->sAllocator,sizeof(VmInstr));
	SySetInit(&pException->aWalks,&pGen->pVm->sAllocator,sizeof(ph7_foreach_info *));
	pException->iHasFinally = 0;
	pException->iFinallyDone = 0;
	pException->pVm = pGen->pVm;
	/* ROOT C: inside a generator body, compile the whole try/catch/finally inline so a
	 * `yield` in a catch/finally suspends correctly. Non-generators keep the DETACHED path
	 * below — deliberately, not pending migration: it is the proven one, and inlining was
	 * scoped to generators so no other code path changed. `bInlineTryCatch` is 1 since the
	 * inline VM handlers landed, so `bInGenerator` is what actually selects here. */
	if( (pGen->bInGenerator || GenStateTryCatchHasLabel(pGen) || GenStateInInlineTry(pGen,0))
	 && pGen->pVm->bInlineTryCatch ){
		/* ...and wherever a catch body declares a label, which a goto may enter --
		 * and inside such a try, so no detached try sits under an inline one */
		return PH7_CompileTryInline(&(*pGen),pException);
	}
	/* Create the try block */
	/* pUserData is the exception context, passed at ENTRY (not assigned after) because
	 * GenStateEnterBlock reads it to classify the block's try/catch scope — see aScope.
	 * It is also what a break/continue crossing this try emits its POP_EXCEPTION with. */
	rc = GenStateEnterBlock(&(*pGen),GEN_BLOCK_EXCEPTION,PH7_VmInstrLength(pGen->pVm),
		pException,&pTry);
	if( rc != SXRET_OK ){
		return SXERR_ABORT;
	}
	/* Emit the 'LOAD_EXCEPTION' instruction */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOAD_EXCEPTION,0,0,pException,&nJmpIdx);
	/* Fix the jump later when the destination is resolved */
	GenStateNewJumpFixup(pTry,PH7_OP_LOAD_EXCEPTION,nJmpIdx);
	pGen->pIn++; /* Jump the 'try' keyword */
	/* Compile the block */
	rc = PH7_CompileBlock(&(*pGen),0);
	if( rc == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	if( GenStateTryClauseAfterGroup(pGen,&rc) ){
		GenStateLeaveBlock(&(*pGen),0);
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
	}
	/* Fix forward jumps now the destination is resolved */
	GenStateFixJumps(pTry,-1,PH7_VmInstrLength(pGen->pVm));
	/* Emit the 'POP_EXCEPTION' instruction */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_POP_EXCEPTION,0,0,pException,0);
	/* Leave the block */
	GenStateLeaveBlock(&(*pGen),0);
	/* Compile catch block(s) — at least one catch or finally is required */
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_KEYWORD) &&
		SX_PTR_TO_INT(pGen->pIn->pUserData) == PH7_TKWRD_CATCH ){
		/* Compile one or more catch blocks */
		for(;;){
			if( GenStateTryClauseAfterGroup(pGen,&rc) ){
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
			}
			if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_KEYWORD) == 0
				|| SX_PTR_TO_INT(pGen->pIn->pUserData) != PH7_TKWRD_CATCH ){
					break;
			}
			rc = PH7_CompileCatch(&(*pGen),pException);
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			bCatchWritten = 1;
		}
	}
	if( GenStateTryClauseAfterGroup(pGen,&rc) ){
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
	}
	/* Compile optional finally block */
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_KEYWORD) &&
		SX_PTR_TO_INT(pGen->pIn->pUserData) == PH7_TKWRD_FINALLY ){
		SySet *pInstrContainer;
		GenBlock *pFinBlock;
		pGen->pIn++; /* Jump the 'finally' keyword */
		if( pGen->pIn < pGen->pEnd && SySetUsed(&pGen->aTrivia) > 0
		 && PH7_GenAttrStrayAt(pGen,pGen->pIn,"\"{\"",&rc) ){
			pGen->pIn = pGen->pEnd;   /* `finally #[A] {`: only the block may follow */
			return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
		}
		if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_OCB) == 0 ){
			/* php's grammar takes only a block after it (`finally;`, `finally
			 * finally {}`): it names what stands there */
			rc = PH7_GenSyntaxError(&(*pGen),
				pGen->pIn < pGen->pEnd ? pGen->pIn : PH7_ExprTokenInStream(pGen,pGen->pEnd),"\"{\"");
			pGen->pIn = pGen->pEnd;
			return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
		}
		/* Create the finally block for jump fixup bookkeeping (detached: the body
		 * compiles into pException->sFinally, see GEN_BLOCK_DETACHED). */
		rc = GenStateEnterBlock(&(*pGen),GEN_BLOCK_EXCEPTION|GEN_BLOCK_DETACHED|GEN_BLOCK_FINALLY,
			PH7_VmInstrLength(pGen->pVm),0,&pFinBlock);
		if( rc != SXRET_OK ){
			return SXERR_ABORT;
		}
		/* Swap bytecode container */
		pInstrContainer = PH7_VmGetByteCodeContainer(pGen->pVm);
		PH7_VmSetByteCodeContainer(pGen->pVm,&pException->sFinally);
		/* Compile the finally body */
		rc = PH7_CompileBlock(&(*pGen),0);
		if( rc == SXERR_ABORT ){
			PH7_VmSetByteCodeContainer(pGen->pVm,pInstrContainer);
			return SXERR_ABORT;
		}
		/* Fix forward jumps now the destination is resolved */
		GenStateFixJumps(pFinBlock,-1,PH7_VmInstrLength(pGen->pVm));
		/* Emit DONE to terminate the finally block */
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_DONE,0,0,0,0);
		/* Leave the block */
		GenStateLeaveBlock(&(*pGen),0);
		/* Restore the default container */
		PH7_VmSetByteCodeContainer(pGen->pVm,pInstrContainer);
		pException->iHasFinally = 1;
	}
	/* Must have at least one catch or finally -- WRITTEN: a catch whose header was
	 * refused already said why, and php, stopped there, never asks this. */
	if( SySetUsed(&pException->sEntry) == 0 && !pException->iHasFinally && !bCatchWritten ){
		rc = PH7_GenCompileError(&(*pGen),E_ERROR,nLine,
			"Cannot use try without catch or finally");
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
	}
	/* php compiles the catches inline, so a try with no finally ends where its
	 * LAST catch body ends -- in a tick when that body ticked, and then the try
	 * statement adds none. These catches live in containers of their own. */
	pGen->bSkipTick = (!pException->iHasFinally && SySetUsed(&pException->sEntry) > 0
		&& pGen->bCatchEndsInTick) ? 1 : 0;
	return SXRET_OK;
}
/*
 * Compile a switch block.
 *  (See block-comment below for more information)
 */
/*
 * Where a case-list statement starting at pIn ends when it has no `;` of its own:
 * the next `case`, `default` or `endswitch` keyword, or the `}`, at its own level.
 * 0 when a `;` comes first.
 */
static SyToken * GenStateCaseListCutOf(SyToken *pIn,SyToken *pEnd)
{
	SyToken *pStart = pIn;
	sxi32 nDepth = 0;
	for( ; pIn < pEnd ; pIn++ ){
		if( pIn->nType & (PH7_TK_OCB|PH7_TK_LPAREN|PH7_TK_OSB) ){
			nDepth++;
		}else if( pIn->nType & (PH7_TK_CCB|PH7_TK_RPAREN|PH7_TK_CSB) ){
			if( nDepth == 0 ){
				return (pIn->nType & PH7_TK_CCB) ? pIn : 0;
			}
			nDepth--;
		}else if( nDepth == 0 && (pIn->nType & PH7_TK_SEMI) ){
			return 0;
		}else if( nDepth == 0 && (pIn->nType & PH7_TK_KEYWORD)
		 /* a NAME spelled like the keyword is no case label: `$default`,
		  * `$o->default`, `C::default` */
		 && !(pIn > pStart && ((pIn[-1].nType & PH7_TK_DOLLAR)
		   || ((pIn[-1].nType & PH7_TK_OP) && (pIn[-1].sData.nByte == 2 || pIn[-1].sData.nByte == 3)
		     && (SyMemcmp(pIn[-1].sData.zString,"->",2) == 0 || SyMemcmp(pIn[-1].sData.zString,"::",2) == 0
		       || (pIn[-1].sData.nByte == 3 && SyMemcmp(pIn[-1].sData.zString,"?->",3) == 0))))) ){
			sxi32 nKw = SX_PTR_TO_INT(pIn->pUserData);
			if( nKw == PH7_TKWRD_CASE || nKw == PH7_TKWRD_DEFAULT || nKw == PH7_TKWRD_ENDSWITCH ){
				return pIn;
			}
		}
	}
	return 0;
}
/*
 * php 8.5 deprecates the `;` a case or default label still takes in place of
 * its `:`, said when the switch compiles, at the label's expression (the
 * `default` keyword's line for a default).
 */
static sxi32 GenStateCaseSemicolonDeprecated(ph7_gen_state *pGen,sxu32 nLine)
{
	sxi32 rc = PH7_GenCompileError(&(*pGen),8192 /* E_DEPRECATED */,nLine,
		"Case statements followed by a semicolon (;) are deprecated, use a colon (:) instead");
	return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
}
static sxi32 GenStateCompileSwitchBlock(ph7_gen_state *pGen,sxu32 *pBlockStart)
{
	sxi32 rc = SXRET_OK;
	while( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & (PH7_TK_SEMI/*';'*/|PH7_TK_COLON/*':'*/)) == 0 ){
		/* Unexpected token */
		rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,0);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		pGen->pIn++;
	}
	pGen->pIn++;
	/* First instruction to execute in this block. */
	*pBlockStart = PH7_VmInstrLength(pGen->pVm);
	/* Compile the block until we hit a case/default/endswitch keyword
	 * or the '}' token */
	for(;;){
		if( pGen->pIn >= pGen->pEnd ){
			/* A `?>` ended the chunk -- php reads it as a `;` -- and the case body
			 * goes on in the next one, the text between them included. At the end
			 * of the input the caller reports the switch left open. */
			rc = GenStateNextChunk(&(*pGen));
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			if( rc == SXERR_EOF ){
				break;
			}
			continue;
		}
		rc = SXRET_OK;
		if( (pGen->pIn->nType & PH7_TK_KEYWORD) == 0 ){
			if( pGen->pIn->nType & PH7_TK_CCB /*'}' */ ){
				/* The end of the case list either way: the caller judges whether it
				 * is the right one. */
				break;
			}
		}else{
			sxi32 nKwrd;
			/* Extract the keyword */
			nKwrd = SX_PTR_TO_INT(pGen->pIn->pUserData);
			if( nKwrd == PH7_TKWRD_CASE || nKwrd == PH7_TKWRD_DEFAULT || nKwrd == PH7_TKWRD_ENDSWITCH ){
				break;
			}
		}
		if( pGen->pIn->nType & PH7_TK_OCB ){
			/* Compile block */
			rc = PH7_CompileBlock(&(*pGen),0);
		}else{
			/* A case's statement list is php's inner_statement_list, which takes a
			 * declaration -- not a control structure's unbraced body. A statement that
			 * runs into the next `case`/`default` (or the list's end) with no `;` is
			 * cut there, so the missing `;` is named at that keyword, as a brace
			 * block's statement is at its `}` (PH7_CompileBlock). */
			SyToken *pCut = GenStateCaseListCutOf(pGen->pIn,pGen->pEnd);
			SyToken *pSaveEnd = pGen->pEnd;
			SyToken *pSaveCloser = pGen->pBlockCloser;
			if( pCut ){
				pGen->pEnd = pCut;
				pGen->pBlockCloser = pCut;
			}
			rc = GenStateCompileChunk(&(*pGen),PH7_COMPILE_SINGLE_STMT);
			if( pCut && pGen->pEnd == pCut ){
				pGen->pEnd = pSaveEnd;
			}
			pGen->pBlockCloser = pSaveCloser;
			while( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_SEMI)
			 && !(SySetUsed(&pGen->aTrivia) > 0 && PH7_GenAttrKeyedTo(pGen,pGen->pIn)) ){
				/* (a `;` an attribute group stands before is a statement the group
				 * wanted a declaration for: `echo 1; #[A] ;` is compiled, and
				 * refused) */
				pGen->pIn++;
			}
		}
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
	}
	return SXRET_OK;
}
/*
 * Compile a case eXpression.
 *  (See block-comment below for more information)
 */
static sxi32 GenStateCompileCaseExpr(ph7_gen_state *pGen,ph7_case_expr *pExpr)
{
	SySet *pInstrContainer;
	sxu32 nTplMark;
	SyToken *pEnd,*pTmp;
	sxi32 iNest = 0;
	sxi32 iQuesty = 0;  /* `?`s opened in the case expression and still unclosed */
	sxi32 iBrace = 0;   /* a closure's or a match's body inside the label */
	sxi32 rc;
	/* Delimit the expression. The `:` that ends a case label is the one standing
	 * outside every paren AND outside every open ternary: php reads the whole
	 * expression first, so `case \PHP_VERSION_ID < 80100 ? \T_CLASS : \T_ENUM:`
	 * is one label with three colons' worth of punctuation in it. Stopping at the
	 * first colon cut that label at the ternary's, and the leftover `\T_ENUM:`
	 * came back as `syntax error, unexpected token ":"` -- it is how nette/utils
	 * spells its token switch, so no phpstan run got past its own bootstrap. A
	 * `?:` closes itself here (its two tokens are adjacent), and a named
	 * argument's `:` sits at iNest >= 1 where neither test can see it. */
	pEnd = pGen->pIn;
	while( pEnd < pGen->pEnd ){
		if( pEnd->nType & PH7_TK_LPAREN /*(*/ ){
			/* Increment nesting level */
			iNest++;
		}else if( pEnd->nType & PH7_TK_RPAREN /*)*/ ){
			/* Decrement nesting level */
			iNest--;
		}else if( iNest < 1 && (pEnd->nType & PH7_TK_OP)
			&& pEnd->sData.nByte == 1 && pEnd->sData.zString[0] == '?' ){
			/* `??` and `?->` are tokens of their own, so this cannot see them */
			iQuesty++;
		}else if( (pEnd->nType & PH7_TK_COLON) && iNest < 1 ){
			if( iQuesty < 1 ){
				break;
			}
			iQuesty--;
		}else if( (pEnd->nType & PH7_TK_SEMI/*';'*/) && iNest < 1 && iBrace < 1 ){
			break;
		}else if( pEnd->nType & PH7_TK_OCB ){
			iBrace++;
		}else if( pEnd->nType & PH7_TK_CCB ){
			if( iBrace < 1 && iNest < 1 ){
				break;   /* the switch body's own `}` (`case 1 }`): the label ends there */
			}
			iBrace--;
		}
		pEnd++;
	}
	if( pGen->pIn >= pEnd ){
		/* `case :`: php's parser names the token where the expression should
		 * begin -- the `:` or `;` that ended it, the `}` after a bare `case` */
		rc = PH7_GenSyntaxError(pGen,pEnd < pGen->pEnd ? pEnd : 0,0);
		if( rc == SXERR_ABORT ){
			/* Error count limit reached,abort immediately */
			return SXERR_ABORT;
		}
	}
	/* Swap token stream */
	pTmp = pGen->pEnd;
	pGen->pEnd = pEnd;
	pInstrContainer = PH7_VmGetByteCodeContainer(pGen->pVm);
	PH7_VmSetByteCodeContainer(pGen->pVm,&pExpr->aByteCode);
	nTplMark = SySetUsed(&pGen->pVm->aAnonTpl);
	rc = PH7_CompileExpr(&(*pGen),EXPR_FLAG_RDONLY_LOAD,0);
	/* Emit the done instruction */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_DONE,(rc != SXERR_EMPTY ? 1 : 0),0,0,0);
	PH7_VmSetByteCodeContainer(pGen->pVm,pInstrContainer);
	/* the case record is copied into the switch's: what its value declares
	 * lives with the container the switch is in */
	PH7_VmAnonTplRehome(pGen->pVm,nTplMark,(void *)&pExpr->aByteCode,(void *)pInstrContainer);
	/* Update token stream */
	pGen->pIn  = pEnd;
	pGen->pEnd = pTmp;
	if( rc == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	if( pGen->bFatalHeld && pGen->nErr == (sxu32)pGen->nFatal && pEnd < pTmp
	 && (pEnd->nType & (PH7_TK_COLON|PH7_TK_SEMI)) ){
		/* the label ended in step with the grammar: a fatal held in it (`case
		 * yield 1 :` outside a function) gives way to php's parse error after */
		pGen->bFatalArmed = 1;
	}
	return SXRET_OK;
}
/*
 * Compile the smart switch statement.
 * According to the PHP language reference manual
 *  The switch statement is similar to a series of IF statements on the same expression.
 *  In many occasions, you may want to compare the same variable (or expression) with many
 *  different values, and execute a different piece of code depending on which value it equals to.
 *  This is exactly what the switch statement is for.
 *  Note: Note that unlike some other languages, the continue statement applies to switch and acts
 *  similar to break. If you have a switch inside a loop and wish to continue to the next iteration
 *  of the outer loop, use continue 2.
 *  Note that switch/case does loose comparision.
 *  It is important to understand how the switch statement is executed in order to avoid mistakes.
 *  The switch statement executes line by line (actually, statement by statement).
 *  In the beginning, no code is executed. Only when a case statement is found with a value that
 *  matches the value of the switch expression does PHP begin to execute the statements.
 *  PHP continues to execute the statements until the end of the switch block, or the first time
 *  it sees a break statement. If you don't write a break statement at the end of a case's statement list.
 *  In a switch statement, the condition is evaluated only once and the result is compared to each
 *  case statement. In an elseif statement, the condition is evaluated again. If your condition
 *  is more complicated than a simple compare and/or is in a tight loop, a switch may be faster.
 *  The statement list for a case can also be empty, which simply passes control into the statement
 *  list for the next case.
 *  The case expression may be any expression that evaluates to a simple type, that is, integer
 *  or floating-point numbers and strings.
 */
PH7_PRIVATE sxi32 PH7_CompileSwitch(ph7_gen_state *pGen)
{
	GenBlock *pSwitchBlock;
	SyToken *pTmp,*pEnd;
	ph7_switch *pSwitch;
	sxu32 nToken;
	sxu32 nOpenLine;
	int bHead;  /* No case seen yet: php's case list may open with ONE `;` */
	int bSemi;  /* ...and this one has */
	sxi32 rc;
	/* Jump the 'switch' keyword */
	pGen->pIn++;
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_LPAREN) == 0 ){
		/* php's parse error names the token it found instead */
		rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn < pGen->pEnd ? pGen->pIn : 0,"\"(\"");
		if( rc == SXERR_ABORT ){
			/* Error count limit reached,abort immediately */
			return SXERR_ABORT;
		}
		goto Synchronize;
	}
	/* Jump the left parenthesis '(' */
	pGen->pIn++;
	pEnd = 0; /* cc warning */
	/* Create the loop block */
	rc = GenStateEnterBlock(&(*pGen),GEN_BLOCK_LOOP|GEN_BLOCK_SWITCH,
		PH7_VmInstrLength(pGen->pVm),0,&pSwitchBlock);
	if( rc != SXRET_OK ){
		return SXERR_ABORT;
	}
	/* Delimit the condition */
	PH7_DelimitNestedTokens(pGen->pIn,pGen->pEnd,PH7_TK_LPAREN /* '(' */,PH7_TK_RPAREN /* ')' */,&pEnd);
	if( pGen->pIn == pEnd && pEnd < pGen->pEnd ){
		/* `switch ()`: php names the ')' */
		rc = GenStateEmptyHeadError(&(*pGen),pEnd);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
	}else if( pEnd >= pGen->pEnd ){
		rc = GenStateUnclosedHead(&(*pGen),&pGen->pIn[-1],PHL_HEAD_COND);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		GenStateLeaveBlock(&(*pGen),0);
		goto Synchronize;
	}
	/* Swap token streams */
	pTmp = pGen->pEnd;
	{
		/* php reads a plain `$var` subject only from its CASE comparisons: with no
		 * `case` in the body at all, an undefined one is never read and never
		 * warned about (`switch ($u) { default: }`). Anything else is evaluated
		 * as usual. (A `case` of a NESTED switch keeps the ordinary read.) */
		sxi32 iSubjFlags = EXPR_FLAG_RDONLY_LOAD;
		if( pEnd == &pGen->pIn[2] && (pGen->pIn[0].nType & PH7_TK_DOLLAR)
		 && (pGen->pIn[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD))
		 && !(pGen->pIn[1].sData.nByte == sizeof("this")-1
		   && SyMemcmp(pGen->pIn[1].sData.zString,"this",sizeof("this")-1) == 0) ){
			SyToken *pScan, *pBodyEnd = pTmp;
			int bCase = 0, bAlt = 0;
			if( &pEnd[1] < pTmp && (pEnd[1].nType & PH7_TK_OCB) ){
				PH7_DelimitNestedTokens(&pEnd[2],pTmp,PH7_TK_OCB,PH7_TK_CCB,&pBodyEnd);
			}else{
				bAlt = 1;   /* `switch (...):` runs to its `endswitch` */
			}
			for( pScan = &pEnd[1] ; pScan < pBodyEnd ; ++pScan ){
				sxi32 nKw = (pScan->nType & PH7_TK_KEYWORD) ? SX_PTR_TO_INT(pScan->pUserData) : 0;
				if( bAlt && nKw == PH7_TKWRD_ENDSWITCH ){
					break;
				}
				if( nKw == PH7_TKWRD_CASE || (bAlt && nKw == PH7_TKWRD_SWITCH) ){
					bCase = 1;   /* (a nested alternative switch: read as before) */
					break;
				}
			}
			if( !bCase ){
				iSubjFlags |= EXPR_FLAG_LOAD_IDX_ISSET;
			}
		}
		pGen->pEnd = pEnd;
		/* Compile the expression */
		rc = PH7_CompileExpr(&(*pGen),iSubjFlags,0);
	}
	if( rc == SXERR_ABORT ){
		/* Expression handler request an operation abort [i.e: Out-of-memory] */
		return SXERR_ABORT;
	}
	/* Update token stream */
	if( pGen->pIn < pEnd ){
		/* A token the condition left over: php's parse error names it */
		rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,0);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
	}
	pGen->pIn  = &pEnd[1];
	pGen->pEnd = pTmp;
	if( pGen->pIn < pGen->pEnd && SySetUsed(&pGen->aTrivia) > 0
	 && PH7_GenAttrStrayAt(pGen,pGen->pIn,"\":\" or \"{\"",&rc) ){
		/* `switch (1) #[A] {`: the case list's opener was wanted there */
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		goto Synchronize;
	}
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & (PH7_TK_OCB/*'{'*/|PH7_TK_COLON/*:*/)) == 0 ){
		rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn < pGen->pEnd ? pGen->pIn : 0,"\":\" or \"{\"");
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		goto Synchronize;
	}
	nOpenLine = pGen->pIn->nLine;
	/* Set the delimiter token */
	if( pGen->pIn->nType & PH7_TK_COLON ){
		nToken = PH7_TK_KEYWORD;
		/* Stop compilation when the 'endswitch;' keyword is seen */
		pGen->pCurrent->zInnerTail = "\"endswitch\" or \"case\" or \"default\"";
	}else{
		nToken = PH7_TK_CCB; /* '}' */
		pGen->pCurrent->zInnerTail = "\"case\" or \"default\" or \"}\"";
	}
	pGen->pIn++; /* Jump the leading curly braces/colons */
	/* Create the switch blocks container */
	pSwitch = (ph7_switch *)SyMemBackendAlloc(&pGen->pVm->sAllocator,sizeof(ph7_switch));
	if( pSwitch == 0 ){
		/* Abort compilation */
		PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn->nLine,"Fatal, PH7 is running out of memory");
		return SXERR_ABORT;
	}
	/* Zero the structure */
	SyZero(pSwitch,sizeof(ph7_switch));
	/* Initialize fields */
	SySetInit(&pSwitch->aCaseExpr,&pGen->pVm->sAllocator,sizeof(ph7_case_expr));
	/* Emit the switch instruction */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_SWITCH,0,0,pSwitch,0);
	/* Compile case blocks */
	bHead = 1;
	bSemi = 0;
	for(;;){
		sxu32 nKwrd;
		if( pGen->pIn < pGen->pEnd && bHead && PH7_GenAttrStrayAt(pGen,pGen->pIn,pGen->pCurrent->zInnerTail,&rc) ){
			/* `switch (1): #[A] endswitch`: a case list takes no attribute group */
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			break;
		}
		if( pGen->pIn < pGen->pEnd && !bHead && PH7_GenAttrKeyedTo(pGen,pGen->pIn) ){
			/* ...and after a case's statements a group opens a declaration, which
			 * the `case` or the `}` is not: php names the token */
			rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,0);
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			break;
		}
		if( pGen->pIn >= pGen->pEnd ){
			if( bHead ){
				/* A `?>` before the first case is php's `;` there -- the one its
				 * grammar takes -- and any text after it is a token it has no
				 * place for. */
				if( bSemi ){
					rc = PH7_GenCompileError(&(*pGen),E_PARSE,pGen->pEnd[-1].nLine,
						"syntax error, unexpected token \";\", expecting %s",pGen->pCurrent->zInnerTail);
					if( rc == SXERR_ABORT ){
						return SXERR_ABORT;
					}
					break;
				}
				if( pGen->pRawIn < pGen->pRawEnd && pGen->pRawIn->nType != PH7_TOKEN_PHP
				 && pGen->pRawIn->sData.nByte > 0 ){
					rc = PH7_GenInlineHtmlError(&(*pGen),pGen->pRawIn,pGen->pCurrent->zInnerTail);
					if( rc == SXERR_ABORT ){
						return SXERR_ABORT;
					}
					break;
				}
				bSemi = 1;
			}
			/* The case list goes on in the next PHP chunk */
			rc = GenStateNextChunk(&(*pGen));
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			if( rc == SXERR_EOF ){
				/* The input ended inside the switch */
				if( pGen->pBlockCloser && pGen->pEnd == pGen->pBlockCloser ){
					/* Not the input: the `}` of the brace block around the switch */
					rc = PH7_GenSyntaxError(&(*pGen),pGen->pBlockCloser,pGen->pCurrent->zInnerTail);
				}else if( nToken == PH7_TK_CCB ){
					rc = GenStateUnclosedBrace(&(*pGen),nOpenLine);
				}else{
					rc = PH7_GenCompileError(&(*pGen),E_PARSE,
						pGen->nChunkEofLine > nOpenLine ? pGen->nChunkEofLine : nOpenLine,
						"syntax error, unexpected end of file, expecting %s",pGen->pCurrent->zInnerTail);
				}
				if( rc == SXERR_ABORT ){
					return SXERR_ABORT;
				}
				break;
			}
			continue;
		}
		if( (pGen->pIn->nType & PH7_TK_KEYWORD) == 0 ){
			if( bHead && !bSemi && (pGen->pIn->nType & PH7_TK_SEMI) ){
				bSemi = 1;
				pGen->pIn++;
				continue;
			}
			if( (pGen->pIn->nType & PH7_TK_CCB /*}*/) && nToken == PH7_TK_CCB ){
				/* Block compiled */
				break;
			}
			if( pGen->pIn->nType & PH7_TK_CCB ){
				/* A `}` in an endswitch list. php's scanner refuses it as unmatched
				 * when no `{` is open around the switch; otherwise its parser
				 * wanted the list to go on. */
				SyToken *pTok = (SyToken *)SySetBasePtr(pGen->pTokenSet);
				sxi32 nOpen = 0;
				for( ; pTok < pGen->pIn ; pTok++ ){
					if( pTok->nType & PH7_TK_OCB ){
						nOpen++;
					}else if( pTok->nType & PH7_TK_CCB ){
						nOpen--;
					}
				}
				if( nOpen <= 0 ){
					rc = PH7_GenCompileError(&(*pGen),E_PARSE,pGen->pIn->nLine,"Unmatched '}'");
					if( rc == SXERR_ABORT ){
						return SXERR_ABORT;
					}
					break;
				}
			}
			/* php's parse error, naming what the case list wanted */
			rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,pGen->pCurrent->zInnerTail);
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			break;
		}
		/* Extract the keyword */
		nKwrd = SX_PTR_TO_INT(pGen->pIn->pUserData);
		if( nKwrd == PH7_TKWRD_ENDSWITCH /* endswitch; */){
			if( nToken != PH7_TK_KEYWORD ){
				rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,pGen->pCurrent->zInnerTail);
				if( rc == SXERR_ABORT ){
					return SXERR_ABORT;
				}
			}
			/* Block compiled */
			break;
		}
		bHead = 0;
		if( nKwrd == PH7_TKWRD_DEFAULT ){
			/*
			 * Accroding to the PHP language reference manual
			 *  A special case is the default case. This case matches anything
			 *  that wasn't matched by the other cases.
			 */
			if( pSwitch->nDefault > 0 ){
				/* php refuses a second default when it compiles the switch */
				rc = PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn->nLine,
					"Switch statements may only contain one default clause");
				if( rc == SXERR_ABORT ){
					return SXERR_ABORT;
				}
			}
			pGen->pIn++; /* Jump the 'default' keyword */
			if( pGen->pIn < pGen->pEnd && SySetUsed(&pGen->aTrivia) > 0
			 && PH7_GenAttrStrayAt(pGen,pGen->pIn,"\":\" or \";\"",&rc) ){
				/* `default #[A] :`: the label's `:` was wanted where the group stands */
				if( rc == SXERR_ABORT ){
					return SXERR_ABORT;
				}
			}else
			if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & (PH7_TK_COLON|PH7_TK_SEMI)) == 0 ){
				/* `default default:`, `default x:`: php's parser wants the label's
				 * `:` (or the `;` it still takes) and names what stands there */
				rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn < pGen->pEnd ? pGen->pIn : 0,"\":\" or \";\"");
				if( rc == SXERR_ABORT ){
					return SXERR_ABORT;
				}
			}
			if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_SEMI) ){
				rc = GenStateCaseSemicolonDeprecated(&(*pGen),pGen->pIn->nLine);
				if( rc == SXERR_ABORT ){
					return SXERR_ABORT;
				}
			}
			/* Compile the default block */
			rc = GenStateCompileSwitchBlock(pGen,&pSwitch->nDefault);
			if( rc == SXERR_ABORT){
				return SXERR_ABORT;
			}
		}else if( nKwrd == PH7_TKWRD_CASE ){
			ph7_case_expr sCase;
			sxu32 nExprLine;
			/* Standard case block */
			pGen->pIn++; /* Jump the 'case' keyword */
			nExprLine = pGen->pIn < pGen->pEnd ? pGen->pIn->nLine : 0;
			/* initialize the structure */
			SySetInit(&sCase.aByteCode,&pGen->pVm->sAllocator,sizeof(VmInstr));
			/* Compile the case expression */
			rc = GenStateCompileCaseExpr(pGen,&sCase);
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_SEMI) ){
				rc = GenStateCaseSemicolonDeprecated(&(*pGen),nExprLine ? nExprLine : pGen->pIn->nLine);
				if( rc == SXERR_ABORT ){
					return SXERR_ABORT;
				}
			}
			/* Compile the case block */
			rc = GenStateCompileSwitchBlock(pGen,&sCase.nStart);
			/* Insert in the switch container */
			SySetPut(&pSwitch->aCaseExpr,(const void *)&sCase);
			if( rc == SXERR_ABORT){
				return SXERR_ABORT;
			}
		}else{
			/* php's parse error, naming what the case list wanted */
			rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,pGen->pCurrent->zInnerTail);
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			break;
		}
	}
	/* Fix all jumps now the destination is resolved */
	pSwitch->nOut = PH7_VmInstrLength(pGen->pVm);
	GenStateFixJumps(pSwitchBlock,-1,PH7_VmInstrLength(pGen->pVm));
	/* Release the loop block */
	GenStateLeaveBlock(pGen,0);
	if( pGen->pIn < pGen->pEnd ){
		/* Jump the trailing curly braces or the endswitch keyword*/
		int bEndKw = (pGen->pIn->nType & PH7_TK_KEYWORD)
			&& SX_PTR_TO_INT(pGen->pIn->pUserData) == PH7_TKWRD_ENDSWITCH;
		pGen->pIn++;
		if( bEndKw && GenStateEndKeywordSemi(&(*pGen)) == SXERR_ABORT ){
			return SXERR_ABORT;
		}
	}
	/* Statement successfully compiled */
	return SXRET_OK;
Synchronize:
	/* Synchronize with the first semi-colon */
	while( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_SEMI) == 0 ){
		pGen->pIn++;
	}
	return SXRET_OK;
}
