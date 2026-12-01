/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
#include "compile_int.h"
/*
 * Section:
 *    Expression-node compilation: anonymous functions/closures, arrow
 *    functions and their capture scan, match expressions, backtick,
 *    language constructs, variables and literal/name resolution.
 * Status:
 *    Stable.
 */
/*
 * Build php's VISIBLE name for the closure whose 'function'/'fn' keyword sits on nLine,
 * and hand it to GenStateCompileFunc (or to the arrow-function compiler) through
 * pGen->sPendingClosureName.
 *
 * php 8.4 stopped naming every closure "{closure}" and now writes the SCOPE it was
 * declared in — zend_begin_func_decl (Zend/zend_compile.c):
 *
 *     "{closure:%S%S%S%s:%u}"  <- class, separator, function, parens, start line
 *
 * where the function part is the ENCLOSING function's name and falls back to the
 * FILE at top level. Two details the format string hides, both probed against the
 * oracle: a method contributes `Class::name()` — the class being COMPILED, so a
 * trait method names the TRAIT, not the class that uses it — while an enclosing
 * CLOSURE contributes its own `{closure:...}` name verbatim, with no parens and no
 * class, so nesting reads `{closure:{closure:/f.php:13}:13}`.
 *
 * The name is a compile-time fact (the enclosing scope is not knowable at run time),
 * and it must be recorded BEFORE the body is compiled, since __FUNCTION__ inside the
 * body resolves against it at compile time.
 */
static void GenStateClosureName(ph7_gen_state *pGen,sxu32 nLine)
{
	ph7_vm_func *pOuter = 0;
	GenBlock *pBlock = pGen->pCurrent;
	SyBlob sName;
	char *zDup;
	if( pGen->pAttrScope && pGen->pCurrent == pGen->pAttrBlock ){
		/* written in an attribute: the function the attribute belongs to */
		pOuter = pGen->pAttrScope;
		pBlock = 0;
	}
	/* Innermost REAL function block: a synthetic one (a match() arm's throw-fixup
	 * block) carries no ph7_vm_func and is not a scope. */
	while( pBlock ){
		if( (pBlock->iFlags & GEN_BLOCK_FUNC) && pBlock->pUserData ){
			pOuter = (ph7_vm_func *)pBlock->pUserData;
			break;
		}
		pBlock = pBlock->pParent;
	}
	SyStringInitFromBuf(&pGen->sPendingClosureName,0,0);
	SyStringInitFromBuf(&pGen->sPendingClosureScope,0,0);
	SyBlobInit(&sName,&pGen->pVm->sAllocator);
	SyBlobAppend(&sName,"{closure:",sizeof("{closure:")-1);
	if( pOuter == 0 ){
		/* Top level: php writes the compiled file's path (empty when there is none —
		 * an eval()/direct-API compile — which is php's "{closure::LINE}" there). */
		SyString *pFile = (SyString *)SySetPeek(&pGen->pVm->aFiles);
		if( pFile && SyStringLength(pFile) > 0 ){
			SyBlobAppend(&sName,SyStringData(pFile),SyStringLength(pFile));
		}
	}else if( SyStringLength(&pOuter->sClosureName) > 0 ){
		/* Enclosing closure: its whole name, no parens and no class -- but php's
		 * SCOPE is inherited, so a closure written inside a closure inside a method
		 * still belongs to that class. */
		SyBlobAppend(&sName,SyStringData(&pOuter->sClosureName),
			SyStringLength(&pOuter->sClosureName));
		pGen->sPendingClosureScope = pOuter->sClosureScope;
	}else{
		SyString sProp;
		const char *zKind;
		if( (pOuter->iFlags & VM_FUNC_CLASS_METHOD) && pOuter->pUserData ){
			SyString *pCls = &((ph7_class *)pOuter->pUserData)->sName;
			SyBlobAppend(&sName,SyStringData(pCls),SyStringLength(pCls));
			SyBlobAppend(&sName,"::",2);
			pGen->sPendingClosureScope = *pCls;
		}
		if( (pOuter->iFlags & VM_FUNC_CLASS_METHOD)
		 && PH7_VmHookSplitName(&pOuter->sName,&sProp,&zKind) ){
			/* A property HOOK is php's `$p::get`, not the method PHL compiles it into. */
			SyBlobFormat(&sName,"$%z::%s",&sProp,zKind);
		}else{
			SyBlobAppend(&sName,SyStringData(&pOuter->sName),SyStringLength(&pOuter->sName));
		}
		SyBlobAppend(&sName,"()",2);
	}
	SyBlobFormat(&sName,":%u}",nLine);
	zDup = SyMemBackendStrDup(&pGen->pVm->sAllocator,
		(const char *)SyBlobData(&sName),(sxu32)SyBlobLength(&sName));
	if( zDup ){
		SyStringInitFromBuf(&pGen->sPendingClosureName,zDup,(sxu32)SyBlobLength(&sName));
	}
	SyBlobRelease(&sName);
}
/*
 * Compile an annoynmous function or a closure.
 * According to the PHP language reference
 *  Anonymous functions, also known as closures, allow the creation of functions
 *  which have no specified name. They are most useful as the value of callback
 *  parameters, but they have many other uses. Closures can also be used as
 *  the values of variables; Assigning a closure to a variable uses the same
 *  syntax as any other assignment, including the trailing semicolon:
 *  Example Anonymous function variable assignment example
 * <?php
 * $greet = function($name)
 * {
 *    printf("Hello %s\r\n", $name);
 * };
 * $greet('World');
 * $greet('PHP');
 * ?>
 * Note that the implementation of annoynmous function and closure under
 * PH7 is completely different from the one used by the zend engine.
 */
PH7_PRIVATE sxi32 PH7_CompileAnnonFunc(ph7_gen_state *pGen,sxi32 iCompileFlag)
{
	ph7_vm_func *pAnnonFunc = 0; /* Annonymous function body */
	char zName[512];         /* Unique lambda name */
	static int iCnt = 1;     /* There is no worry about thread-safety here,because only
							  * one thread is allowed to compile the script.
						      */
	SyString sName;
	SyToken *pTokKw = pGen->pIn; /* Attribute-sidecar key: `$f = #[A] function…` trivia
	                              * is keyed to this ['static'] 'function' token */
	sxu32 nKwLine;
	sxi32 iFlags = 0;
	sxu32 nLen;
	sxi32 rc;
	SXUNUSED(iCompileFlag); /* cc warning */

	nKwLine = pGen->pIn->nLine; /* Line of the 'function' keyword (Reflection getStartLine) */
	GenStateDocAt(&(*pGen),pGen->pIn);
	if( (pGen->pIn->nType & PH7_TK_KEYWORD)
		&& SX_PTR_TO_INT(pGen->pIn->pUserData) == PH7_TKWRD_STATIC ){
		/* Static closure: no $this auto-capture, bind refused */
		iFlags |= VM_FUNC_STATIC_CL;
		pGen->pIn++; /* Jump the 'static' keyword */
		GenStateDocAt(&(*pGen),pGen->pIn);
		/* php's line for the declaration is the `function` keyword's, never the
		 * modifier's: getStartLine(), the closure's name and a refused attribute
		 * all read it. */
		if( pGen->pIn < pGen->pEnd ){
			nKwLine = pGen->pIn->nLine;
		}
	}
	pGen->pIn++; /* Jump the 'function' keyword */
	/* `function &(…) {…}` — a closure returns by reference exactly as a named
	 * function does, and the `&` sits in the same place. Nothing consumed it here,
	 * so every by-ref closure was `syntax error, unexpected token "&", expecting
	 * "("`; the arrow form already read its own. */
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_AMPER) && SySetUsed(&pGen->aTrivia) > 0
	 && PH7_GenAttrStrayAt(pGen,pGen->pIn,"\"(\"",&rc) ){
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;   /* `function #[A] &` */
	}
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_AMPER) ){
		iFlags |= VM_FUNC_REF_RETURN;
		pGen->pIn++;
	}
	if( pGen->pIn->nType & (PH7_TK_ID|PH7_TK_KEYWORD) ){
		pGen->pIn++;
	}
	/* Generate a unique name */
	nLen = SyBufferFormat(zName,sizeof(zName),"[lambda_%d]",iCnt++);
	/* Make sure the generated name is unique */
	while( SyHashGet(&pGen->pVm->hFunction,zName,nLen) != 0 && nLen < sizeof(zName) - 2 ){
		nLen = SyBufferFormat(zName,sizeof(zName),"[lambda_%d]",iCnt++);
	}
	SyStringInitFromBuf(&sName,zName,nLen);
	/* php's visible name for this closure, built before the body compiles so a
	 * __FUNCTION__ inside it resolves to the same text php reports. */
	GenStateClosureName(&(*pGen),nKwLine);
	/* Compile the lambda body */
	rc = GenStateCompileFunc(&(*pGen),&sName,iFlags,TRUE,nKwLine,&pAnnonFunc);
	if( rc == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	if( pAnnonFunc ){
		pAnnonFunc->nLine = nKwLine;
		/* Expression-position attributes (`$f = #[A] function () {}`): the trivia
		 * sidecar keys them to the closure's first keyword token. */
		if( GenStateCollectAttrsFor(&(*pGen),pAnnonFunc,pTokKw,&pAnnonFunc->aAttrs) == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		if( GenStateCheckAttrPlacement(&(*pGen),&pAnnonFunc->aAttrs,nKwLine,2,2,0,0) == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		/* A closure's own attributes arrive AFTER its body compiled, so the
		 * #[\NoDiscard] rules are decided here rather than with the signature. */
		if( GenStateApplyNoDiscard(&(*pGen),pAnnonFunc,0,0) == SXERR_ABORT ){
			return SXERR_ABORT;
		}
	}
	/* Every anonymous function is a Closure object in PHP, so emit OP_LOAD_CLOSURE for
	 * both real closures (per-instantiation captured env) and plain lambdas (no captures);
	 * the handler wraps either in a Closure instance. */
	/* php compiles the body, then leaves CG(zend_lineno) on its `}`, the node's
	 * last token */
	pGen->nExprLine = pGen->pEnd[-1].nLine;
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOAD_CLOSURE,0,0,pAnnonFunc,0);
	if( pAnnonFunc ){
		PH7_VmAnonTplDeclared(pGen->pVm,pAnnonFunc);
	}
	/* Node successfully compiled */
	return SXRET_OK;
}
/*
 * Add a free variable to the arrow function's closure environment, unless
 * it is 'this' (handled separately), is shadowed by a parameter at any
 * enclosing arrow level, or has already been captured.
 */
static sxi32 GenStateArrowAddCapture(
	ph7_gen_state *pGen,
	ph7_vm_func *pFunc,
	const char *zName,
	sxu32 nByte,
	SyString *aShadow,
	sxu32 nShadow)
{
	ph7_vm_func_closure_env sEnv;
	ph7_vm_func_closure_env *aEnv;
	sxu32 n, nEnv;
	char *zDup;
	if( nByte == 0 ){
		return SXRET_OK;
	}
	if( nByte == sizeof("this")-1
		&& SyMemcmp(zName,"this",sizeof("this")-1) == 0 ){
		return SXRET_OK;
	}
	if( PH7_VmIsAutoGlobal(zName,nByte) ){
		/* php never auto-captures an auto-global — it is already visible inside
		 * the arrow function. Capturing one was actively destructive here: the
		 * install resolves the name through hSuper and so wrote the by-value
		 * SNAPSHOT over the superglobal's own slot, which for $GLOBALS froze the
		 * whole symbol-table view at closure-creation time for the rest of the
		 * program. */
		return SXRET_OK;
	}
	for( n = 0 ; n < nShadow ; n++ ){
		if( SyStringLength(&aShadow[n]) == nByte
			&& SyMemcmp(SyStringData(&aShadow[n]),zName,nByte) == 0 ){
			return SXRET_OK;
		}
	}
	aEnv = (ph7_vm_func_closure_env *)SySetBasePtr(&pFunc->aClosureEnv);
	nEnv = SySetUsed(&pFunc->aClosureEnv);
	for( n = 0 ; n < nEnv ; n++ ){
		if( SyStringLength(&aEnv[n].sName) == nByte
			&& SyMemcmp(SyStringData(&aEnv[n].sName),zName,nByte) == 0 ){
			return SXRET_OK;
		}
	}
	{
		/* the interned spelling: a capture's name may key a variable that
		 * outlives the declaration */
		SyString sCap;
		SyStringInitFromBuf(&sCap,zName,nByte);
		zDup = (char *)PH7_GenInternVarName(&(*pGen),&sCap);
	}
	if( zDup == 0 ){
		return SXERR_ABORT;
	}
	SyZero(&sEnv,sizeof(ph7_vm_func_closure_env));
	sEnv.iFlags = 0;
	sEnv.nIdx = SXU32_HIGH;
	PH7_MemObjInit(pGen->pVm,&sEnv.sValue);
	SyStringInitFromBuf(&sEnv.sName,zDup,nByte);
	SySetPut(&pFunc->aClosureEnv,(const void *)&sEnv);
	return SXRET_OK;
}
/*
 * Walk the raw body of a double-quoted string or heredoc, extracting every
 * unescaped $<identifier> reference. The semantics mirror the "simple
 * syntax" path in GenStateCompileString: `$name`, `{$name}`, `$obj->prop`,
 * `$arr[...]`, `{$arr['k']}` all capture only the leading identifier.
 */
static sxi32 GenStateArrowScanInterpolatedString(
	ph7_gen_state *pGen,
	ph7_vm_func *pFunc,
	const char *zIn,
	const char *zEnd,
	SyString *aShadow,
	sxu32 nShadow)
{
	sxi32 rc;
	while( zIn < zEnd ){
		if( zIn[0] == '\\' ){
			zIn++;
			if( zIn < zEnd ){
				zIn++;
			}
			continue;
		}
		if( zIn[0] == '$' && &zIn[1] < zEnd
			&& ((unsigned char)zIn[1] >= 0x80
				|| SyisAlpha(zIn[1]) || zIn[1] == '_') ){
			/* php's label bytes, the flat set (LEX_LABEL_START in lex.c). */
			const char *zName;
			zIn++; /* skip '$' */
			zName = zIn;
			while( zIn < zEnd
				&& ((unsigned char)zIn[0] >= 0x80
					|| SyisAlphaNum(zIn[0]) || zIn[0] == '_') ){
				zIn++;
			}
			if( zIn > zName ){
				rc = GenStateArrowAddCapture(pGen,pFunc,zName,
					(sxu32)(zIn - zName),aShadow,nShadow);
				if( rc == SXERR_ABORT ){
					return SXERR_ABORT;
				}
			}
			continue;
		}
		zIn++;
	}
	return SXRET_OK;
}
/*
 * A bracket the FILE ended inside: php's scanner answers that end itself, naming
 * the innermost bracket still open, before its parser can say what it expected.
 * Answers 1 (and *pRc) when it reported, 0 when the input did not run out.
 */
static int GenStateRanOutOpen(ph7_gen_state *pGen,sxi32 *pRc)
{
	char cOpen;
	sxu32 nOpenLine;
	if( !PH7_GenOpenBracketAtEof(pGen,&cOpen,&nOpenLine) ){
		return 0;
	}
	*pRc = PH7_GenSyntaxError(pGen,0,0);
	return 1;
}
/*
 * Scan the body token range of an arrow function for free-variable
 * references and record them in pFunc's closure environment. Handles:
 *   - plain $<id> pairs
 *   - variables inside "..." and heredocs (via interpolation scan)
 *   - nested arrow functions: descends into the inner body with the inner
 *     parameters added to the shadow list, so a variable referenced by a
 *     nested arrow that is not the inner's parameter is captured by the
 *     OUTER (enabling transitive capture), while the inner's own params
 *     are never mistakenly captured.
 */
static sxi32 GenStateArrowCaptureScan(
	ph7_gen_state *pGen,
	ph7_vm_func *pFunc,
	SyToken *pStart,
	SyToken *pEnd,
	SyString *aShadow,
	sxu32 nShadow)
{
	SyToken *pScan = pStart;
	sxi32 rc;
	while( pScan < pEnd ){
		if( pScan->nType & (PH7_TK_DSTR|PH7_TK_HEREDOC) ){
			rc = GenStateArrowScanInterpolatedString(pGen,pFunc,
				pScan->sData.zString,
				pScan->sData.zString + pScan->sData.nByte,
				aShadow,nShadow);
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			pScan++;
			continue;
		}
		if( pScan->nType & PH7_TK_KEYWORD ){
			sxu32 nKw = (sxu32)SX_PTR_TO_INT(pScan->pUserData);
			SyToken *pFnKw = (nKw == PH7_TKWRD_STATIC) ? &pScan[1] : pScan;
			/* A NESTED arrow function, not a `$fn`/`C::fn` name that merely
			 * spells the keyword (see PH7_TokenOpensArrowFunc). */
			if( PH7_TokenOpensArrowFunc(pStart,pScan,pEnd) ){
				SyToken *pInnerSigStart;
				SyToken *pInnerSigEnd;
				SyToken *pInnerBodyEnd;
				SyString *aInnerShadow;
				sxu32 nInnerShadow;
				sxu32 nInnerParamMax;
				SyToken *p;
				int iNestInner;
				pScan = pFnKw + 1; /* past 'fn' */
				if( pScan < pEnd && (pScan->nType & PH7_TK_AMPER) ){
					pScan++;
				}
				if( pScan >= pEnd || (pScan->nType & PH7_TK_LPAREN) == 0 ){
					pScan++;
					continue;
				}
				pInnerSigStart = ++pScan; /* past '(' */
				PH7_DelimitNestedTokens(pScan,pEnd,
					PH7_TK_LPAREN,PH7_TK_RPAREN,&pInnerSigEnd);
				if( pInnerSigEnd >= pEnd ){
					pScan = pEnd;
					continue;
				}
				/* Build an augmented shadow list: inherited + inner params */
				nInnerParamMax = 0;
				for( p = pInnerSigStart ; p < pInnerSigEnd ; p++ ){
					if( p->nType & PH7_TK_DOLLAR ){
						nInnerParamMax++;
					}
				}
				aInnerShadow = (SyString *)SyMemBackendPoolAlloc(
					&pGen->pVm->sAllocator,
					sizeof(SyString) * (nShadow + nInnerParamMax + 1));
				if( aInnerShadow == 0 ){
					return SXERR_ABORT;
				}
				nInnerShadow = 0;
				for( ; nInnerShadow < nShadow ; nInnerShadow++ ){
					aInnerShadow[nInnerShadow] = aShadow[nInnerShadow];
				}
				for( p = pInnerSigStart ; p < pInnerSigEnd ; p++ ){
					if( (p->nType & PH7_TK_DOLLAR) == 0 ){
						continue;
					}
					if( &p[1] >= pInnerSigEnd ){
						break;
					}
					if( (p[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0 ){
						continue;
					}
					aInnerShadow[nInnerShadow++] = p[1].sData;
				}
				pScan = &pInnerSigEnd[1]; /* past ')' */
				if( pScan < pEnd && (pScan->nType & PH7_TK_COLON) ){
					pScan++;
					if( pScan < pEnd && (pScan->nType & PH7_TK_OP)
						&& pScan->sData.nByte == 1
						&& pScan->sData.zString[0] == '?' ){
						pScan++;
					}
					if( pScan < pEnd
						&& (pScan->nType & (PH7_TK_KEYWORD|PH7_TK_ID)) ){
						pScan++;
					}
				}
				if( pScan < pEnd && (pScan->nType & PH7_TK_ARRAY_OP) ){
					pScan++; /* past '=>' */
				}
				pInnerBodyEnd = pScan;
				iNestInner = 0;
				while( pInnerBodyEnd < pEnd ){
					if( iNestInner == 0 && (pInnerBodyEnd->nType &
						(PH7_TK_COMMA|PH7_TK_SEMI|PH7_TK_RPAREN
						 |PH7_TK_CSB|PH7_TK_CCB)) ){
						break;
					}
					if( pInnerBodyEnd->nType &
						(PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
						iNestInner++;
					}else if( pInnerBodyEnd->nType &
						(PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
						iNestInner--;
					}
					pInnerBodyEnd++;
				}
				/* Scan the inner arrow's default-parameter VALUES as part of
				 * the outer's body: a default value is evaluated at call time
				 * in the outer frame, so any free variable it references is
				 * an outer capture. We must NOT scan the parameter-name
				 * declarations themselves (e.g. '$x' in `fn($x = 10) => ...`)
				 * or those names leak into the outer's closure environment.
				 *
				 * Walk the signature argument-by-argument, splitting on
				 * top-level commas, and for each argument scan only the token
				 * range after the '=' sign. */
				{
					SyToken *pArgStart = pInnerSigStart;
					while( pArgStart < pInnerSigEnd ){
						SyToken *pArgEnd = pArgStart;
						SyToken *pEq = 0;
						int iNestArg = 0;
						while( pArgEnd < pInnerSigEnd ){
							if( iNestArg == 0
								&& (pArgEnd->nType & PH7_TK_COMMA) ){
								break;
							}
							if( pArgEnd->nType &
								(PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
								iNestArg++;
							}else if( pArgEnd->nType &
								(PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
								iNestArg--;
							}
							if( pEq == 0 && iNestArg == 0
								&& (pArgEnd->nType & PH7_TK_EQUAL) ){
								pEq = pArgEnd;
							}
							pArgEnd++;
						}
						if( pEq && (pEq + 1) < pArgEnd ){
							rc = GenStateArrowCaptureScan(pGen,pFunc,
								pEq + 1,pArgEnd,aShadow,nShadow);
							if( rc == SXERR_ABORT ){
								return SXERR_ABORT;
							}
						}
						pArgStart = pArgEnd;
						if( pArgStart < pInnerSigEnd
							&& (pArgStart->nType & PH7_TK_COMMA) ){
							pArgStart++;
						}
					}
				}
				rc = GenStateArrowCaptureScan(pGen,pFunc,
					pScan,pInnerBodyEnd,aInnerShadow,nInnerShadow);
				SyMemBackendPoolFree(&pGen->pVm->sAllocator,aInnerShadow);
				if( rc == SXERR_ABORT ){
					return SXERR_ABORT;
				}
				pScan = pInnerBodyEnd;
				continue;
			}
		}
		if( (pScan->nType & PH7_TK_DOLLAR) == 0 ){
			pScan++;
			continue;
		}
		{
			/* Walk past variable-variable chains ($$x) to the base name. */
			SyToken *pDollar = pScan;
			while( &pDollar[1] < pEnd
				&& (pDollar[1].nType & PH7_TK_DOLLAR) ){
				pDollar++;
			}
			if( &pDollar[1] >= pEnd ){
				break;
			}
			if( (pDollar[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0 ){
				pScan = pDollar + 1;
				continue;
			}
			rc = GenStateArrowAddCapture(pGen,pFunc,
				pDollar[1].sData.zString,pDollar[1].sData.nByte,
				aShadow,nShadow);
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			pScan = pDollar + 2;
		}
	}
	return SXRET_OK;
}
/*
 * Compile a PHP 7.4 arrow function: [static] fn([params]) [: ret_type] => expr
 * Arrow functions are always closures that auto-capture enclosing-scope
 * variables by value. The body is a single expression that acts as an
 * implicit return. Unless prefixed with 'static', the enclosing object's
 * $this is also made available.
 */
PH7_PRIVATE sxi32 PH7_CompileArrowFunc(ph7_gen_state *pGen,sxi32 iCompileFlag)
{
	ph7_vm_func *pFunc;
	ph7_vm_func_closure_env sEnv;
	GenBlock *pBlock;
	SySet *pInstrContainer;
	SyToken *pSigEnd;      /* Token just past ')' of the parameter list */
	SyToken *pBodyStart;   /* First token after '=>' */
	SyToken *pBodyEnd;     /* Token just past the last body token */
	SyToken *pSavedEnd;
	ph7_vm_func_arg *aArgs;
	char zName[512];
	static int iCnt = 1;
	char *zDup;
	SyToken *pTokKw;
	sxu32 nLen;
	sxu32 nLine;
	sxi32 iFlags = 0;
	int bStatic = 0;
	sxi32 rc;
	sxu32 n;
	SXUNUSED(iCompileFlag); /* cc warning */

	nLine = pGen->pIn->nLine;
	/* Attribute-sidecar key: `#[A] [static] fn` trivia is keyed to this token */
	pTokKw = pGen->pIn;
	GenStateDocAt(&(*pGen),pGen->pIn);
	/* Optional 'static' prefix */
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_KEYWORD)
		&& SX_PTR_TO_INT(pGen->pIn->pUserData) == PH7_TKWRD_STATIC ){
		bStatic = 1;
		iFlags |= VM_FUNC_STATIC_CL;
		pGen->pIn++;
		GenStateDocAt(&(*pGen),pGen->pIn);
		/* ...and the declaration's line is the `fn` keyword's, not `static`'s. */
		if( pGen->pIn < pGen->pEnd ){
			nLine = pGen->pIn->nLine;
		}
	}
	/* 'fn' keyword (guaranteed by ExprExtractNode's dispatch) */
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_KEYWORD) == 0
		|| SX_PTR_TO_INT(pGen->pIn->pUserData) != PH7_TKWRD_FN ){
		PH7_GenCompileError(&(*pGen),E_PARSE,nLine,
			"Arrow function: expected 'fn' keyword");
		return SXERR_SYNTAX;
	}
	pGen->pIn++; /* Jump 'fn' */
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_AMPER) && SySetUsed(&pGen->aTrivia) > 0
	 && PH7_GenAttrStrayAt(pGen,pGen->pIn,"\"(\"",&rc) ){
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;   /* `fn #[A] &` */
	}
	/* Optional '&' — return by reference */
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_AMPER) ){
		iFlags |= VM_FUNC_REF_RETURN;
		pGen->pIn++;
	}
	if( pGen->pIn < pGen->pEnd && PH7_GenAttrStrayAt(pGen,pGen->pIn,"\"(\"",&rc) ){
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;   /* `fn #[A] ()` */
	}
	/* Expect '(' */
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_LPAREN) == 0 ){
		/* php names the token that stands there -- past this node's slice when
		 * the slice ran out (the statement's `;`), the end of the file only when
		 * the input did. */
		rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn < pGen->pEnd ? pGen->pIn : 0,"\"(\"");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	pGen->pIn++; /* Jump '(' */
	/* Delimit the parameter list */
	PH7_DelimitNestedTokens(pGen->pIn,pGen->pEnd,PH7_TK_LPAREN,PH7_TK_RPAREN,&pSigEnd);
	if( pSigEnd >= pGen->pEnd ){
		if( GenStateParamsRanOutFail(pGen) ){
			/* The parameters' own parse error, ahead of the unclosed bracket --
			 * or of the statement's `;` the slice stopped at (`fn ( $x ; )`) */
			return SXERR_SYNTAX;
		}
		if( GenStateRanOutOpen(pGen,&rc) ){
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		PH7_GenCompileError(&(*pGen),E_PARSE,nLine,
			"syntax error, unexpected end of file, expecting \")\"");
		return SXERR_SYNTAX;
	}
	/* Allocate the function state */
	pFunc = (ph7_vm_func *)SyMemBackendPoolAlloc(&pGen->pVm->sAllocator,sizeof(ph7_vm_func));
	if( pFunc == 0 ){
		PH7_GenCompileError(&(*pGen),E_ERROR,nLine,
			"Fatal, PH7 engine is running out of memory");
		return SXERR_ABORT;
	}
	/* Generate a unique lambda name */
	nLen = SyBufferFormat(zName,sizeof(zName),"[lambda_%d]",iCnt++);
	while( SyHashGet(&pGen->pVm->hFunction,zName,nLen) != 0 && nLen < sizeof(zName) - 2 ){
		nLen = SyBufferFormat(zName,sizeof(zName),"[lambda_%d]",iCnt++);
	}
	zDup = SyMemBackendStrDup(&pGen->pVm->sAllocator,zName,nLen);
	if( zDup == 0 ){
		PH7_GenCompileError(&(*pGen),E_ERROR,nLine,
			"Fatal, PH7 engine is running out of memory");
		return SXERR_ABORT;
	}
	PH7_VmInitFuncState(pGen->pVm,pFunc,zDup,nLen,iFlags,0);
	/* Reflection getStartLine(): line of the 'fn' keyword */
	pFunc->nLine = nLine;
	/* ...and the pending doc comment, which php's arrow function takes as a
	 * closure does (this compiler builds its own function state) */
	GenStateConsumeDoc(&(*pGen),&pFunc->sDoc);
	/* php's visible name — an arrow function is named exactly like a closure. This
	 * compiler builds its own function state, so it consumes the pending name itself. */
	GenStateClosureName(&(*pGen),nLine);
	pFunc->sClosureName = pGen->sPendingClosureName;
	pFunc->sClosureScope = pGen->sPendingClosureScope;
	SyStringInitFromBuf(&pGen->sPendingClosureName,0,0);
	/* Expression-position attributes (`$f = #[A] fn () => …`) */
	if( GenStateCollectAttrsFor(&(*pGen),pFunc,pTokKw,&pFunc->aAttrs) == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	if( GenStateCheckAttrPlacement(&(*pGen),&pFunc->aAttrs,nLine,2,2,0,0) == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	/* An arrow function is a closure: its signature is exempt from the
	 * scope-keyword screen, exactly as `function () {}`'s is (see iSigScope). */
	{
	int iSavedSig = pGen->iSigScope;
	sxu32 nErrSig = pGen->nErr;   /* errors before the parameters are read */
	pGen->iSigScope = PH7_SIGSCOPE_CLOSURE;
	/* Collect function arguments */
	if( pGen->pIn < pSigEnd || (pGen->pIn == pSigEnd && PH7_GenAttrKeyedTo(pGen,pSigEnd)) ){
		rc = GenStateCollectFuncArgs(pFunc,&(*pGen),pSigEnd,0,0);
		if( rc == SXERR_ABORT ){
			pGen->iSigScope = iSavedSig;
			return SXERR_ABORT;
		}
	}
	/* Point past ')' and parse optional return type */
	pGen->pIn = &pSigEnd[1];
	if( pGen->nErr == nErrSig && GenStateSigTailAttrStray(pGen,&pSigEnd[1],"\"=>\"",&rc) ){
		pGen->iSigScope = iSavedSig;
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	rc = GenStateParseReturnType(pGen,pFunc,"\"=>\"");
	pGen->iSigScope = iSavedSig;
	}
	if( rc == SXERR_ABORT ){
		return SXERR_ABORT;
	}else if( rc == SXERR_SYNTAX ){
		return SXERR_SYNTAX;
	}
	if( GenStateApplyNoDiscard(&(*pGen),pFunc,0,0) == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	/* Expect '=>' */
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_ARRAY_OP) == 0 ){
		rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn < pGen->pEnd ? pGen->pIn : 0,"\"=>\"");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	pGen->pIn++; /* Jump '=>' */
	pBodyStart = pGen->pIn;
	pBodyEnd = pGen->pEnd;
	if( pBodyStart >= pBodyEnd ){
		/* `fn () => ;`: the body is one expression, never none -- php's parser
		 * names whatever stands in its place */
		rc = PH7_GenSyntaxError(&(*pGen),pBodyEnd,0);
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	/* Build the initial shadow list from the arrow's own parameters, then
	 * recursively collect free-variable references from the body. The scan
	 * handles plain $<id>, interpolated strings/heredocs, and nested arrow
	 * functions with proper parameter shadowing for transitive capture. */
	aArgs = (ph7_vm_func_arg *)SySetBasePtr(&pFunc->aArgs);
	{
		SyString *aShadow = 0;
		sxu32 nShadow = SySetUsed(&pFunc->aArgs);
		if( nShadow > 0 ){
			aShadow = (SyString *)SyMemBackendPoolAlloc(
				&pGen->pVm->sAllocator,sizeof(SyString) * nShadow);
			if( aShadow == 0 ){
				PH7_GenCompileError(&(*pGen),E_ERROR,nLine,
					"Fatal, PH7 engine is running out of memory");
				return SXERR_ABORT;
			}
			for( n = 0 ; n < nShadow ; n++ ){
				aShadow[n] = aArgs[n].sName;
			}
		}
		rc = GenStateArrowCaptureScan(pGen,pFunc,pBodyStart,pBodyEnd,
			aShadow,nShadow);
		if( aShadow ){
			SyMemBackendPoolFree(&pGen->pVm->sAllocator,aShadow);   /* (the scan's own) */
		}
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
	}
	/* Unless declared static, auto-capture $this so arrow functions used
	 * inside methods can reference it. Flagged VM_FUNC_ARG_IGNORE so the
	 * captured value is silently dropped when the enclosing scope has no
	 * $this. */
	if( !bStatic ){
		char *zThisDup;
		{
			SyString sThisName;
			SyStringInitFromBuf(&sThisName,"this",sizeof("this")-1);
			zThisDup = (char *)PH7_GenInternVarName(&(*pGen),&sThisName);
		}
		if( zThisDup == 0 ){
			PH7_GenCompileError(&(*pGen),E_ERROR,nLine,
				"Fatal, PH7 engine is running out of memory");
			return SXERR_ABORT;
		}
		SyZero(&sEnv,sizeof(ph7_vm_func_closure_env));
		sEnv.iFlags = VM_FUNC_ARG_IGNORE;
		sEnv.nIdx = SXU32_HIGH;
		PH7_MemObjInit(pGen->pVm,&sEnv.sValue);
		SyStringInitFromBuf(&sEnv.sName,zThisDup,sizeof("this")-1);
		SySetPut(&pFunc->aClosureEnv,(const void *)&sEnv);
	}
	/* Arrow functions are always closures; the ARROW mark tells OP_LOAD_CLOSURE
	 * these captures are implicit (auto-scanned) so an undefined one stays silent
	 * at creation — php only warns when the body reads it. */
	pFunc->iFlags |= VM_FUNC_CLOSURE | VM_FUNC_ARROW;
	/* Compile the body expression as an implicit return */
	rc = GenStateEnterBlock(&(*pGen),GEN_BLOCK_PROTECTED|GEN_BLOCK_FUNC,
		PH7_VmInstrLength(pGen->pVm),pFunc,&pBlock);
	if( rc != SXRET_OK ){
		PH7_GenCompileError(&(*pGen),E_ERROR,nLine,
			"PH7 engine is running out-of-memory");
		return SXERR_ABORT;
	}
	pInstrContainer = PH7_VmGetByteCodeContainer(pGen->pVm);
	PH7_VmSetByteCodeContainer(pGen->pVm,&pFunc->aByteCode);
	pSavedEnd = pGen->pEnd;
	pGen->pIn = pBodyStart;
	pGen->pEnd = pBodyEnd;
	/* The body is an implicit `return <expr>`, which READS its operands. Compile
	 * it read-only (like echo / string interpolation) so a lone undefined variable
	 * — e.g. `fn()=>$z` for an auto-capture that was undefined at creation and so
	 * never captured (see VmExecOpLoadClosure) — raises php's "Undefined variable"
	 * warning at the read instead of being loaded quietly as a plain expression
	 * statement (`$z;`, silent in both engines) would be. */
	{
		/* A body of its own: the frameless-arguments mark does not reach into it. */
		int bSavedFl = pGen->bInFramelessNsArgs;
		const char *zSaveCloser = pGen->zClauseCloser;
		if( pGen->pTokenSet && pTokKw >= (SyToken *)SySetBasePtr(pGen->pTokenSet) + 2
		 && (pTokKw[-1].nType & PH7_TK_LPAREN)
		 && ( (pTokKw[-2].nType & PH7_TK_KEYWORD)
		   || (pTokKw[-2].nType & (PH7_TK_ID|PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) == 0 ) ){
			/* Inside a GROUPING parenthesis php still wants an operator or the
			 * `)`, too many to list: a stray token in the body names no tail.
			 * (After a name or a closer the `(` is a call's, whose `)` it wants.) */
			pGen->zClauseCloser = 0;
		}
		pGen->bInFramelessNsArgs = 0;
		rc = PH7_CompileExpr(&(*pGen),EXPR_FLAG_RDONLY_LOAD,0);
		pGen->bInFramelessNsArgs = bSavedFl;
		pGen->zClauseCloser = zSaveCloser;
	}
	if( rc == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	/* The cursor stopped just past the body expression */
	pFunc->nEndLine = (pGen->pIn > pBodyStart) ? pGen->pIn[-1].nLine : nLine;
	/* Emit implicit return: OP_DONE with p1=1 means 'value on stack'.
	 * Any throw-expression inside the body needs a valid jump target and a
	 * stack-balanced exit path — point its fixup at a separate OP_DONE with
	 * p1=0 emitted below, which does not pop the (absent) return value. */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_DONE,(rc != SXERR_EMPTY ? 1 : 0),0,0,0);
	GenStateFixJumps(pGen->pCurrent,PH7_OP_THROW,PH7_VmInstrLength(pGen->pVm));
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_DONE,0,0,0,0);
	PH7_VmSetByteCodeContainer(pGen->pVm,pInstrContainer);
	GenStateLeaveBlock(&(*pGen),0);
	/* Restore cursors; caller will re-synchronize via the node's pEnd */
	pGen->pIn = pBodyEnd;
	pGen->pEnd = pSavedEnd;
	/* An arrow body is one expression, and php takes a `yield` in it: calling
	 * `fn() => yield 7` hands back a Generator, exactly as the `function` form
	 * does. Only the closure/function path scanned for the opcode, so the arrow's
	 * yield ran with no generator frame around it and raised `Cannot use yield
	 * outside of a generator`. Same scan, same definition-time return-type screen. */
	{
		VmInstr *aInstr = (VmInstr *)SySetBasePtr(&pFunc->aByteCode);
		sxu32 i;
		for( i = 0 ; i < SySetUsed(&pFunc->aByteCode) ; i++ ){
			if( aInstr[i].iOp == PH7_OP_YIELD || aInstr[i].iOp == PH7_OP_YIELD_FROM ){
				pFunc->iFlags |= VM_FUNC_GENERATOR;
				break;
			}
		}
	}
	if( pFunc->iFlags & VM_FUNC_GENERATOR ){
		if( SXERR_ABORT == GenStateValidateGeneratorReturnType(&(*pGen),pFunc) ){
			return SXERR_ABORT;
		}
	}
	/* Emit the load-closure instruction */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOAD_CLOSURE,0,0,pFunc,0);
	if( pFunc ){
		PH7_VmAnonTplDeclared(pGen->pVm,pFunc);
	}
	return SXRET_OK;
}
/*
 * Compile a single arm's expression range into a freshly-allocated
 * sub-bytecode container. The caller supplies the token range [pStart, pEnd).
 * The sub-bytecode is terminated with OP_DONE so VmLocalExec returns the
 * expression's value.
 */
static sxi32 GenStateCompileMatchSubExpr(ph7_gen_state *pGen,
	SyToken *pStart,SyToken *pStop,SySet *pOut)
{
	SySet *pInstrContainer;
	SyToken *pTmpIn,*pTmpEnd;
	GenBlock *pArmBlock;
	sxu32 nTplMark = SySetUsed(&pGen->pVm->aAnonTpl);
	sxi32 rc;
	pTmpIn  = pGen->pIn;
	pTmpEnd = pGen->pEnd;
	pGen->pIn  = pStart;
	pGen->pEnd = pStop;
	pInstrContainer = PH7_VmGetByteCodeContainer(pGen->pVm);
	PH7_VmSetByteCodeContainer(pGen->pVm,pOut);
	/* Enter a local FUNC block so any throw-expression fixups register on it
	 * (and not on an outer try/catch whose instruction indices live in a
	 * different bytecode container). We resolve those fixups to a trailing
	 * OP_DONE p1=0 below so a throw inside a match arm cleanly terminates
	 * the sub-bytecode while leaving VM_FRAME_THROW set for propagation. */
	rc = GenStateEnterBlock(&(*pGen),GEN_BLOCK_PROTECTED|GEN_BLOCK_FUNC,
		PH7_VmInstrLength(pGen->pVm),0,&pArmBlock);
	if( rc != SXRET_OK ){
		PH7_VmSetByteCodeContainer(pGen->pVm,pInstrContainer);
		pGen->pIn  = pTmpIn;
		pGen->pEnd = pTmpEnd;
		return SXERR_ABORT;
	}
	rc = PH7_CompileExpr(&(*pGen),EXPR_FLAG_RDONLY_LOAD,0);
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_DONE,(rc != SXERR_EMPTY ? 1 : 0),0,0,0);
	GenStateFixJumps(pArmBlock,PH7_OP_THROW,PH7_VmInstrLength(pGen->pVm));
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_DONE,0,0,0,0);
	GenStateLeaveBlock(&(*pGen),0);
	PH7_VmSetByteCodeContainer(pGen->pVm,pInstrContainer);
	/* pOut is copied into the match record: what it declares lives with the
	 * container the match is in */
	PH7_VmAnonTplRehome(pGen->pVm,nTplMark,(void *)pOut,(void *)pInstrContainer);
	pGen->pIn  = pTmpIn;
	pGen->pEnd = pTmpEnd;
	if( rc == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	if( rc == SXERR_EMPTY ){
		return SXERR_EMPTY;
	}
	return SXRET_OK;
}
/*
 * Compile a PHP 8.0 match expression:
 *     match(subject){ cond_list => result, ..., default => result }
 * Match is an expression — on exit the match result is on top of the stack.
 * Strict comparison (===) is used between the subject and each condition.
 * No fallthrough. If no arm matches and no default is present, a fatal
 * Uncaught UnhandledMatchError is raised at runtime.
 */
/*
 * Emit a parse error for match and propagate SXERR_ABORT if the error
 * count limit has been reached. Otherwise returns SXERR_SYNTAX so the
 * caller can bail out of the current expression.
 */
static sxi32 GenStateMatchError(ph7_gen_state *pGen,sxu32 nLine,const char *zFmt,...)
{
	va_list ap;
	sxi32 rc;
	SyBlob sMsg;
	SyBlobInit(&sMsg,&pGen->pVm->sAllocator);
	va_start(ap,zFmt);
	SyBlobFormatAp(&sMsg,zFmt,ap);
	va_end(ap);
	SyBlobAppend(&sMsg,"",1); /* NUL-terminate */
	rc = PH7_GenCompileError(pGen,E_PARSE,nLine,"%s",(const char *)SyBlobData(&sMsg));
	SyBlobRelease(&sMsg);
	if( rc == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	return SXERR_SYNTAX;
}
/*
 * Scan a top-level token range inside a match body, stopping at the first
 * token whose type is in stopMask (not counting nested parens/brackets/braces).
 * Returns the stop token pointer (or pEnd if none found).
 */
static SyToken * GenStateMatchScanTopLevel(SyToken *pStart,SyToken *pEnd,sxu32 stopMask)
{
	SyToken *pCur = pStart;
	int iNest = 0;
	int nArrowFn = 0;   /* `fn () =>` heads whose `=>` is still ahead: not the arm's */
	while( pCur < pEnd ){
		if( pCur->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
			iNest++;
		}else if( pCur->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			iNest--;
		}else if( iNest == 0 && SX_PTR_TO_INT(pCur->pUserData) == PH7_TKWRD_FN
		 && PH7_TokenOpensArrowFunc(pStart,pCur,pEnd) ){
			nArrowFn++;
		}else if( iNest == 0 && nArrowFn > 0 && (pCur->nType & PH7_TK_ARRAY_OP) ){
			nArrowFn--;
		}else if( iNest == 0 && (pCur->nType & stopMask) ){
			return pCur;
		}
		pCur++;
	}
	return pEnd;
}
/*
 * Compile [pStart,pEnd) of an arm into a container of its own, never used, only
 * to let a syntax error in it speak first (zCloser: what follows the slice in
 * the arm's grammar). Answers 1, with *pRc, when it did.
 */
static int GenStateMatchProbeFails(ph7_gen_state *pGen,SyToken *pStart,SyToken *pEnd,const char *zCloser,sxi32 *pRc)
{
	SySet sProbe;
	sxu32 nErr = pGen->nErr;
	const char *zSaveCloser = pGen->zClauseCloser;
	sxi32 rc;
	SySetInit(&sProbe,&pGen->pVm->sAllocator,sizeof(VmInstr));
	pGen->zClauseCloser = zCloser;
	rc = GenStateCompileMatchSubExpr(pGen,pStart,pEnd,&sProbe);
	pGen->zClauseCloser = zSaveCloser;
	SySetRelease(&sProbe);
	if( rc == SXERR_ABORT || pGen->nErr > nErr ){
		*pRc = rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		return 1;
	}
	return 0;
}
/*
 * A `;` inside an arm's condition or result: an expression stops at it, so the
 * rest of the slice was dropped in silence. php's parser names it, wanting what
 * the arm's grammar wanted there -- `{ ;` the body's `}`, a condition (or the
 * comma after one) its `=>`, a result its `}`; nothing after an operator or a
 * bare `=>`. What stands before it in the slice is judged first (compiled into a
 * container of its own, never used). iKind: 0 an arm's first condition, 1 a
 * later one, 2 the result. Answers 1, with *pRc, when the slice held one.
 */
static int GenStateMatchSemiRefused(ph7_gen_state *pGen,SyToken *pStart,SyToken *pEnd,int iKind,sxi32 *pRc)
{
	SyToken *pSemi = GenStateMatchScanTopLevel(pStart,pEnd,PH7_TK_SEMI);
	const char *zWant = 0;
	if( pSemi >= pEnd ){
		return 0;
	}
	if( pSemi > pStart ){
		if( GenStateMatchProbeFails(pGen,pStart,pSemi,iKind == 2 ? "\"}\"" : "\"=>\"",pRc) ){
			return 1;
		}
		if( (pSemi[-1].nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_NUM|PH7_TK_SSTR|PH7_TK_DSTR
		      |PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB))
		 && ((pSemi[-1].nType & PH7_TK_OP) == 0 || (pSemi[-1].nType & (PH7_TK_RPAREN|PH7_TK_CSB))) ){
			zWant = iKind == 2 ? "\"}\"" : "\"=>\"";   /* an operand ended there */
		}
	}else{
		zWant = iKind == 0 ? "\"}\"" : iKind == 1 ? "\"=>\"" : 0;
	}
	*pRc = PH7_GenSyntaxError(pGen,pSemi,zWant);
	if( *pRc != SXERR_ABORT ){
		*pRc = SXERR_SYNTAX;
	}
	return 1;
}
/*
 * A condition opening on a token no expression starts with (`{ < 2 =>`,
 * `{ 1, & $a =>`, `{ 1, { =>`): php's parser names it, wanting what the arm list
 * wanted there -- the body's `}` before an arm's first condition, the `=>`
 * after a comma. Answers 1, with *pRc, when it did.
 */
static int GenStateMatchCondOpensNothing(ph7_gen_state *pGen,SyToken *pCond,int bFirst,sxi32 *pRc)
{
	if( (pCond->nType & (PH7_TK_OCB|PH7_TK_ELLIPSIS|PH7_TK_VOID_CAST)) == 0 && PH7_ExprTokenOpensOperand(pCond)
	 && PH7_ReservedWordKind(pCond) != PH7_RSV_STRAY   /* `{ 1, default =>` */ ){
		return 0;   /* (a spread and a `(void)` open none either: `{ ... 1 =>`) */
	}
	*pRc = PH7_GenSyntaxError(pGen,pCond,bFirst ? "\"}\"" : "\"=>\"");
	if( *pRc != SXERR_ABORT ){
		*pRc = SXERR_SYNTAX;
	}
	return 1;
}
/*
 * A match() whose arms hold a `yield` of the enclosing generator's own is
 * compiled INLINE, in the function's bytecode: OP_YIELD suspends by pc, and an
 * arm's own sub-bytecode -- run by a nested VmLocalExec -- has no pc a generator
 * can resume at. With the subject on TOS, one condition is
 *     DUP, <cond>, TEQ, JNZ <arm>
 * and an arm is `POP, <result>, JMP <end>`, so the arms test in the order they
 * are written and the default is reached only once every condition has failed.
 * No match and no default lands on an OP_MATCH with no arms, whose UnhandledMatchError
 * is the one the out-of-line form raises.
 */
static sxi32 GenStateMatchInlineExpr(ph7_gen_state *pGen,SyToken *pStart,SyToken *pStop)
{
	SyToken *pTmpIn = pGen->pIn,*pTmpEnd = pGen->pEnd;
	sxi32 rc;
	pGen->pIn  = pStart;
	pGen->pEnd = pStop;
	rc = PH7_CompileExpr(&(*pGen),EXPR_FLAG_RDONLY_LOAD,0);
	pGen->pIn  = pTmpIn;
	pGen->pEnd = pTmpEnd;
	return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
}
static sxi32 GenStateMatchInlineCond(ph7_gen_state *pGen,SyToken *pStart,SyToken *pStop,SySet *pHits)
{
	sxu32 nJnz = 0;
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_DUP,0,0,0,0);
	if( GenStateMatchInlineExpr(&(*pGen),pStart,pStop) == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_TEQ,0,0,0,0);
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_JNZ,0,0,0,&nJnz);
	SySetPut(pHits,(const void *)&nJnz);
	return SXRET_OK;
}
static void GenStateMatchPatch(ph7_gen_state *pGen,SySet *pJumps)
{
	sxu32 *aJmp = (sxu32 *)SySetBasePtr(pJumps);
	sxu32 i;
	for( i = 0 ; i < SySetUsed(pJumps) ; i++ ){
		VmInstr *pInstr = PH7_VmGetInstr(pGen->pVm,aJmp[i]);
		if( pInstr ){
			pInstr->iP2 = PH7_VmInstrLength(pGen->pVm);
		}
	}
	SySetReset(pJumps);
}
/* Is the arm list opening at pOpen (its `{`) a lone `default` arm? */
static int GenStateMatchDefaultOnly(SyToken *pOpen,SyToken *pEnd)
{
	SyToken *pBodyEnd,*pCur = &pOpen[1];
	if( pCur >= pEnd || (pOpen->nType & PH7_TK_OCB) == 0 || (pCur->nType & PH7_TK_KEYWORD) == 0
	 || SX_PTR_TO_INT(pCur->pUserData) != PH7_TKWRD_DEFAULT ){
		return 0;
	}
	PH7_DelimitNestedTokens(pCur,pEnd,PH7_TK_OCB,PH7_TK_CCB,&pBodyEnd);
	if( pBodyEnd >= pEnd ){
		return 0;
	}
	pCur = GenStateMatchScanTopLevel(pCur,pBodyEnd,PH7_TK_ARRAY_OP);
	if( pCur >= pBodyEnd ){
		return 0;
	}
	pCur = GenStateMatchScanTopLevel(&pCur[1],pBodyEnd,PH7_TK_COMMA);
	return pCur >= pBodyEnd || &pCur[1] == pBodyEnd;
}
/*
 * Is the condition [p, pEnd) one php's match may put in its jump table: a single
 * integer literal (a negated one folds to one) or a string literal?
 */
static int GenStateMatchCondJumpable(SyToken *p,SyToken *pEnd)
{
	if( &p[1] < pEnd && (p->nType & PH7_TK_OP) && p->sData.nByte == 1 && p->sData.zString[0] == '-' ){
		p++;   /* `-1` */
		if( (p->nType & PH7_TK_INTEGER) == 0 ){
			return 0;
		}
	}
	if( &p[1] != pEnd ){
		return 0;
	}
	if( p->nType & PH7_TK_INTEGER ){
		return 1;
	}
	if( p->nType & (PH7_TK_SSTR|PH7_TK_DSTR) ){
		sxu32 nPos;
		if( (p->nType & PH7_TK_DSTR) && SyByteFind(p->sData.zString,p->sData.nByte,'$',&nPos) == SXRET_OK ){
			return 0;   /* (an interpolated string is no literal) */
		}
		return 1;   /* (match compares strictly: a numeric string hashes like any) */
	}
	return 0;
}
/*
 * The line php's MATCH_ERROR stands on: it is emitted after the conditions
 * compiled, at whatever line the compiler last stood on -- the subject's when a
 * jump table replaced them (two or more that fold to an int or a string), else the
 * last condition's (GenStateMatchNoteCond).
 */
static sxu32 GenStateMatchErrorLine(sxu32 nSubjLine,sxu32 nConds,int bAllJumpable,sxu32 nLastCondLine)
{
	if( nConds == 0 || (bAllJumpable && nConds >= 2) || nLastCondLine == 0 ){
		return nSubjLine;
	}
	return nLastCondLine;
}
/*
 * The line php's compiler stands on once it has compiled [pStart, pEnd): each node
 * it enters moves it to that node's line, and the last one entered is the rightmost
 * operand -- the last token that closes nothing.
 */
static sxu32 GenStateMatchLastLine(SyToken *pStart,SyToken *pEnd)
{
	SyToken *p = &pEnd[-1];
	while( p > pStart && (p->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB)) ){
		p--;
	}
	if( (p->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(p->pUserData) == PH7_TKWRD_YIELD ){
		return p[1].nLine;   /* a bare `yield` is made when the parser has read past it */
	}
	return p->nLine;
}
/*
 * One condition [pStart, pEnd), compiled into pBc (0 for the inline form), as
 * php's jump-table question sees it. Before it compiles anything, php FOLDS each
 * condition in turn (can_match_use_jumptable), stopping after the first that is not
 * an int or a string: a folded one is a fresh literal stamped with the line the
 * compiler then stood on, the subject's, and compiling it later does not move the
 * line. A literal as written keeps its own; anything else moves the line to its
 * own last operand. *pbChain says whether the folding still runs.
 */
/* Literals joined by `.`, which php's parser makes ONE (zend_ast_create_concat_op) */
static int GenStateMatchConcatLiteral(SyToken *pStart,SyToken *pEnd)
{
	SyToken *p;
	if( ((pEnd - pStart) & 1) == 0 || &pStart[1] == pEnd ){
		return 0;
	}
	for( p = pStart ; p < pEnd ; p += 2 ){
		if( !GenStateMatchCondJumpable(p,&p[1]) && (p->nType & PH7_TK_REAL) == 0 ){
			return 0;
		}
		if( &p[1] < pEnd && !((p[1].nType & PH7_TK_OP) && p[1].sData.nByte == 1 && p[1].sData.zString[0] == '.') ){
			return 0;
		}
	}
	return 1;
}
static void GenStateMatchNoteCond(ph7_gen_state *pGen,SyToken *pStart,SyToken *pEnd,SySet *pBc,
	sxu32 nSubjLine,int *pbChain,sxu32 *pnLastLine)
{
	int bJumpable = 0, bReplaced = 0;
	if( &pStart[1] == pEnd && (GenStateMatchCondJumpable(pStart,pEnd) || (pStart->nType & PH7_TK_REAL)) ){
		bJumpable = (pStart->nType & PH7_TK_REAL) == 0;
	}else if( GenStateMatchConcatLiteral(pStart,pEnd) ){
		/* a string, stamped with the line the parser had read on to: the token after it */
		*pnLastLine = pEnd->nLine;
		return;
	}else if( *pbChain && pBc ){
		ph7_value sVal;
		if( PH7_GenFoldsCompiled(pGen,pBc,&sVal) ){
			bReplaced = 1;
			bJumpable = (sVal.iFlags & (MEMOBJ_INT|MEMOBJ_STRING)) != 0;
		}
		PH7_MemObjRelease(&sVal);
	}else if( !pBc ){
		bJumpable = GenStateMatchCondJumpable(pStart,pEnd);
	}
	*pnLastLine = bReplaced ? nSubjLine : GenStateMatchLastLine(pStart,pEnd);
	if( !bJumpable ){
		*pbChain = 0;
	}
}
static sxi32 GenStateCompileMatchBody(ph7_gen_state *pGen,sxi32 iCompileFlag)
{
	int bRanOut = 0;     /* the FILE ended inside the arm list (see PH7_CompileMatch) */
	ph7_match *pMatch;
	SySet aHits,aEnds;   /* inline form: an arm's condition jumps, the arms' exits */
	sxu32 nDefault = 0;  /* inline form: where the default arm's body starts */
	int bInline;
	SyToken *pSubjStart,*pSubjEnd,*pBodyEnd,*pSavedEnd;
	const char *zSaveCloser = pGen->zClauseCloser; /* the arms set their own, then put it back */
	int bHasDefault = 0;
	sxu32 nLine;
	sxu32 nConds = 0;        /* conditions read, for php's jump-table question... */
	int bAllJumpable = 1;    /* ...whether every one folds to an int or a string... */
	sxu32 nLastCondLine = 0; /* ...and where the last one stands */
	sxu32 nSubjLine;         /* where php's compiler stands once the subject compiled */
	sxi32 rc;
	SXUNUSED(iCompileFlag);
	nLine = pGen->pIn->nLine;
	pGen->pIn++; /* Jump 'match' (dispatch in ExprExtractNode guarantees this token) */
	/* Expect '(' */
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_LPAREN) == 0 ){
		return GenStateMatchError(pGen,nLine,
			"syntax error, unexpected %s, expecting \"(\"",
			pGen->pIn < pGen->pEnd ? "token" : "end of file");
	}
	if( SySetUsed(&pGen->aTrivia) > 0 && PH7_GenAttrStrayAt(pGen,pGen->pIn,"\"(\"",&rc) ){
		/* `match #[A] (`: the subject's `(` was wanted where the group stands */
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	pGen->pIn++; /* Jump '(' */
	pSubjStart = pGen->pIn;
	PH7_DelimitNestedTokens(pGen->pIn,pGen->pEnd,PH7_TK_LPAREN,PH7_TK_RPAREN,&pSubjEnd);
	if( pSubjEnd >= pGen->pEnd ){
		char cOpen;
		sxu32 nOpenLine;
		if( PH7_GenOpenBracketAtEof(pGen,&cOpen,&nOpenLine) ){
			/* The FILE ended in the subject: read it for its grammar, down to the
			 * end (PH7_CompileMatch says the bracket if that found nothing) */
			pGen->zClauseCloser = 0;
			rc = PH7_CompileExpr(&(*pGen),0,0);
			pGen->zClauseCloser = zSaveCloser;
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		return GenStateMatchError(pGen,nLine,
			"syntax error, unexpected end of file, expecting \")\"");
	}
	if( pGen->pIn >= pSubjEnd ){
		return GenStateMatchError(pGen,nLine,
			"syntax error, unexpected \")\", expecting match subject");
	}
	/* Compile subject inline — result stays on the caller's operand stack */
	pSavedEnd = pGen->pEnd;
	pGen->pEnd = pSubjEnd;
	{
		/* The subject sits in parentheses: a stray token there has no tail. */
		int nSaveCommaOk = pGen->nCommaExprOk;
		pGen->zClauseCloser = 0;
		pGen->nCommaExprOk = 0;
		if( &pGen->pIn[2] == pSubjEnd && (pGen->pIn->nType & PH7_TK_DOLLAR)
		 && GenStateMatchDefaultOnly(&pSubjEnd[1],pSavedEnd) ){
			/* `match ($v) { default => … }`: nothing compares the subject, and php
			 * never fetches a plain variable it drops -- no warning, nothing made */
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,0,0,0);
			rc = SXRET_OK;
		}else{
			rc = PH7_CompileExpr(&(*pGen),EXPR_FLAG_RDONLY_LOAD,0);
		}
		pGen->zClauseCloser = zSaveCloser;
		pGen->nCommaExprOk = nSaveCommaOk;
	}
	if( rc == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	pGen->pEnd = pSavedEnd;
	nSubjLine = GenStateMatchLastLine(pSubjStart,pSubjEnd);
	pGen->pIn = &pSubjEnd[1]; /* Jump ')' */
	if( pGen->pIn < pGen->pEnd && SySetUsed(&pGen->aTrivia) > 0 && PH7_GenAttrStrayAt(pGen,pGen->pIn,"\"{\"",&rc) ){
		/* `match ( $x ) #[A] {`: the arms' `{` was wanted where the group stands */
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	/* Expect '{' */
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_OCB) == 0 ){
		return GenStateMatchError(pGen,
			pGen->pIn < pGen->pEnd ? pGen->pIn->nLine : nLine,
			"syntax error, expecting \"{\" after match subject");
	}
	pGen->pIn++; /* Jump '{' */
	PH7_DelimitNestedTokens(pGen->pIn,pGen->pEnd,PH7_TK_OCB,PH7_TK_CCB,&pBodyEnd);
	if( pBodyEnd >= pGen->pEnd ){
		char cOpen;
		sxu32 nOpenLine;
		if( PH7_GenOpenBracketAtEof(pGen,&cOpen,&nOpenLine)
		 || (pGen->pIn < pGen->pEnd && PH7_ExprSpanCrossesBrackets(&pGen->pIn[-1],&pGen->pEnd[-1])) ){
			/* The FILE ended in the arm list, or a bracket crossing inside it cut
			 * it short (`{ 1 => ) }`): the arms are read down to the end */
			pBodyEnd = pGen->pEnd;
			bRanOut = 1;
		}else
		return GenStateMatchError(pGen,nLine,
			"syntax error, unexpected end of file, expecting \"}\"");
	}
	bInline = GenStateRangeHasOwnYield(pGen->pIn,pBodyEnd);
	SySetInit(&aHits,&pGen->pVm->sAllocator,sizeof(sxu32));
	SySetInit(&aEnds,&pGen->pVm->sAllocator,sizeof(sxu32));
	/* Allocate ph7_match container */
	pMatch = (ph7_match *)SyMemBackendAlloc(&pGen->pVm->sAllocator,sizeof(ph7_match));
	if( pMatch == 0 ){
		PH7_GenCompileError(&(*pGen),E_ERROR,nLine,
			"Fatal, PH7 engine is running out of memory");
		return SXERR_ABORT;
	}
	SyZero(pMatch,sizeof(ph7_match));
	SySetInit(&pMatch->aArms,&pGen->pVm->sAllocator,sizeof(ph7_match_arm));
	/* Iterate arms */
	while( pGen->pIn < pBodyEnd ){
		ph7_match_arm sArm;
		SyToken *pArrow,*pCondStart,*pResStart,*pResEnd;
		sxu32 nArmLine = pGen->pIn->nLine;
		if( pGen->bFatalHeld ){
			/* an arm before this one held a compile fatal back (`self::A` with no
			 * class): php had parsed it, and a syntax error in this arm is its
			 * answer instead */
			pGen->bFatalArmed = 1;
		}
		SyZero(&sArm,sizeof(ph7_match_arm));
		SySetInit(&sArm.aConds,&pGen->pVm->sAllocator,sizeof(SySet));
		SySetInit(&sArm.aResult,&pGen->pVm->sAllocator,sizeof(VmInstr));
		/* 'default' arm? */
		if( (pGen->pIn->nType & PH7_TK_KEYWORD)
			&& SX_PTR_TO_INT(pGen->pIn->pUserData) == PH7_TKWRD_DEFAULT
			&& SySetUsed(&pGen->aTrivia) > 0 && PH7_GenAttrKeyedTo(pGen,pGen->pIn) ){
			/* `#[A] default =>`: a group in an arm opens a closure in its
			 * condition, which no `default` is */
			rc = PH7_GenSyntaxError(pGen,pGen->pIn,"\"function\" or \"fn\" or \"static\" or \"#[\"");
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( (pGen->pIn->nType & PH7_TK_KEYWORD)
			&& SX_PTR_TO_INT(pGen->pIn->pUserData) == PH7_TKWRD_DEFAULT ){
			if( bHasDefault ){
				rc = PH7_GenCompileError(pGen,E_ERROR,nArmLine,
					"Match expressions may only contain one default arm");
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			sArm.bDefault = 1;
			bHasDefault = 1;
			pGen->pIn++;
			/* php's `default possible_comma =>`: one trailing comma is allowed */
			if( pGen->pIn < pBodyEnd && (pGen->pIn->nType & PH7_TK_COMMA) ){
				pGen->pIn++;
			}
			if( pGen->pIn < pBodyEnd && SySetUsed(&pGen->aTrivia) > 0
			 && ( PH7_GenAttrStrayAt(pGen,pGen->pIn,"\"=>\"",&rc)
			   || ((pGen->pIn[-1].nType & PH7_TK_COMMA) && PH7_GenAttrStrayAt(pGen,&pGen->pIn[-1],"\"=>\"",&rc)) ) ){
				/* `default #[A] =>`: the arrow was wanted where the group stands */
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			if( pGen->pIn >= pBodyEnd || (pGen->pIn->nType & PH7_TK_ARRAY_OP) == 0 ){
				rc = PH7_GenSyntaxError(pGen,pGen->pIn,"\"=>\"");
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			pGen->pIn++; /* Jump '=>' */
			if( bInline ){
				/* Laid out where it is written, but jumped over: the default is
				 * reached from the end, once every condition has failed. */
				sxu32 nOver = 0;
				PH7_VmEmitInstr(pGen->pVm,PH7_OP_JMP,0,0,0,&nOver);
				SySetPut(&aHits,(const void *)&nOver);
				nDefault = PH7_VmInstrLength(pGen->pVm);
			}
		}else{
			/* Condition list: cond (',' cond)* [','] '=>'. The comma before the
			 * arrow is php's `possible_comma` -- `'a', 'b', => …` is how
			 * symfony/cache's RedisTrait lays a long list out one per line, and
			 * it used to be refused here as an empty condition. */
			pCondStart = pGen->pIn;
			pArrow = GenStateMatchScanTopLevel(pGen->pIn,pBodyEnd,
				PH7_TK_ARRAY_OP|PH7_TK_COMMA);
			while( pArrow < pBodyEnd && (pArrow->nType & PH7_TK_COMMA) ){
				SySet sCondBc;
				if( pCondStart >= pArrow ){
					/* An arm opening on ',' is where php expects the closing
					 * brace; one that runs ',' ',' is missing its arrow. */
					rc = PH7_GenSyntaxError(pGen,pArrow,
						pCondStart == pGen->pIn ? "\"}\"" : "\"=>\"");
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
				if( GenStateMatchCondOpensNothing(pGen,pCondStart,pCondStart == pGen->pIn,&rc) ){
					return rc;
				}
				if( GenStateMatchSemiRefused(pGen,pCondStart,pArrow,pCondStart == pGen->pIn ? 0 : 1,&rc) ){
					return rc;
				}
				SySetInit(&sCondBc,&pGen->pVm->sAllocator,sizeof(VmInstr));
				pGen->zClauseCloser = "\"=>\""; /* a condition is followed by `,` or `=>` */
				rc = bInline ? GenStateMatchInlineCond(pGen,pCondStart,pArrow,&aHits)
					: GenStateCompileMatchSubExpr(pGen,pCondStart,pArrow,&sCondBc);
				pGen->zClauseCloser = zSaveCloser;
				if( rc == SXERR_ABORT ){
					return SXERR_ABORT;
				}
				GenStateMatchNoteCond(pGen,pCondStart,pArrow,bInline ? 0 : &sCondBc,
					nSubjLine,&bAllJumpable,&nLastCondLine);
				SySetPut(&sArm.aConds,(const void *)&sCondBc);
				nConds++;
				pCondStart = &pArrow[1]; /* Skip ',' */
				if( pCondStart < pBodyEnd && (pCondStart->nType & PH7_TK_ARRAY_OP) ){
					pArrow = pCondStart; /* the trailing comma: `cond, =>` */
					if( SySetUsed(&pGen->aTrivia) > 0 && PH7_GenOperandGroupRefused(pGen,pArrow,&rc) ){
						/* `1, #[A] =>`: a group there opens a closure, and none follows */
						return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					}
					break;
				}
				pArrow = GenStateMatchScanTopLevel(pCondStart,pBodyEnd,
					PH7_TK_ARRAY_OP|PH7_TK_COMMA);
			}
			if( pCondStart < pArrow
			 && GenStateMatchCondOpensNothing(pGen,pCondStart,pCondStart == pGen->pIn,&rc) ){
				return rc;
			}
			if( GenStateMatchSemiRefused(pGen,pCondStart,pArrow,pCondStart == pGen->pIn ? 0 : 1,&rc) ){
				return rc;   /* ahead of the arrow it may be missing */
			}
			if( pArrow >= pBodyEnd || (pArrow->nType & PH7_TK_ARRAY_OP) == 0 ){
				/* ...after what stands before it (`{ 1 2 }` names the 2) */
				if( pCondStart < pArrow && GenStateMatchProbeFails(pGen,pCondStart,pArrow,"\"=>\"",&rc) ){
					return rc;
				}
				rc = PH7_GenSyntaxError(pGen,pArrow,"\"=>\"");
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			if( pCondStart >= pArrow && SySetUsed(&sArm.aConds) == 0 ){
				if( SySetUsed(&pGen->aTrivia) > 0 && PH7_GenOperandGroupRefused(pGen,pArrow,&rc) ){
					/* `{ #[A] => …`: the group wanted the closure it opens */
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
				rc = PH7_GenSyntaxError(pGen,pArrow,"\"}\""); /* `{ => …`: no condition at all */
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			if( pCondStart < pArrow ){
				SySet sCondBc;
				SySetInit(&sCondBc,&pGen->pVm->sAllocator,sizeof(VmInstr));
				pGen->zClauseCloser = "\"=>\""; /* a condition is followed by `,` or `=>` */
				rc = bInline ? GenStateMatchInlineCond(pGen,pCondStart,pArrow,&aHits)
					: GenStateCompileMatchSubExpr(pGen,pCondStart,pArrow,&sCondBc);
				pGen->zClauseCloser = zSaveCloser;
				if( rc == SXERR_ABORT ){
					return SXERR_ABORT;
				}
				GenStateMatchNoteCond(pGen,pCondStart,pArrow,bInline ? 0 : &sCondBc,
					nSubjLine,&bAllJumpable,&nLastCondLine);
				SySetPut(&sArm.aConds,(const void *)&sCondBc);
				nConds++;
			}
			pGen->pIn = &pArrow[1]; /* Jump '=>' */
		}
		/* Compile result expression: up to top-level ',' or body end */
		pResStart = pGen->pIn;
		pResEnd = GenStateMatchScanTopLevel(pGen->pIn,pBodyEnd,PH7_TK_COMMA);
		if( GenStateMatchSemiRefused(pGen,pResStart,pResEnd,2,&rc) ){
			return rc;
		}
		if( pResStart >= pResEnd ){
			/* php names the token that stands where the result should: the ','
			 * of the next arm, or the body's '}' */
			rc = PH7_GenSyntaxError(pGen,pResEnd,0);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( pResStart->nType & PH7_TK_AMPER ){
			/* `1 => & $a`: a result is an expression, never a reference */
			rc = PH7_GenSyntaxError(pGen,pResStart,0);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( bInline ){
			sxu32 nNext = 0,nEnd = 0;
			if( !sArm.bDefault ){
				/* Every condition failed: on to the next arm */
				PH7_VmEmitInstr(pGen->pVm,PH7_OP_JMP,0,0,0,&nNext);
				GenStateMatchPatch(pGen,&aHits);
			}
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_POP,1,0,0,0); /* the subject */
			pGen->zClauseCloser = "\"}\""; /* an arm's result: php wants the body's `}` */
			rc = GenStateMatchInlineExpr(pGen,pResStart,pResEnd);
			pGen->zClauseCloser = zSaveCloser;
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_JMP,0,0,0,&nEnd);
			SySetPut(&aEnds,(const void *)&nEnd);
			if( sArm.bDefault ){
				GenStateMatchPatch(pGen,&aHits); /* the jump over the default */
			}else{
				SySetPut(&aHits,(const void *)&nNext);
				GenStateMatchPatch(pGen,&aHits);
			}
		}else{
			pGen->zClauseCloser = "\"}\"";
			rc = GenStateCompileMatchSubExpr(pGen,pResStart,pResEnd,&sArm.aResult);
			pGen->zClauseCloser = zSaveCloser;
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
		}
		pGen->pIn = pResEnd;
		if( pGen->pIn < pBodyEnd && (pGen->pIn->nType & PH7_TK_COMMA) ){
			pGen->pIn++; /* Skip trailing ',' */
		}
		SySetPut(&pMatch->aArms,(const void *)&sArm);
	}
	if( bRanOut ){
		/* Nothing follows an arm list the file ended in */
		SySetRelease(&aHits);
		SySetRelease(&aEnds);
		return SXERR_SYNTAX;
	}
	pGen->pIn = &pBodyEnd[1]; /* Jump '}' */
	if( bInline ){
		ph7_match_arm *aArm = (ph7_match_arm *)SySetBasePtr(&pMatch->aArms);
		sxu32 i;
		if( bHasDefault ){
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_JMP,0,nDefault,0,0);
		}
		/* No arm matched: an OP_MATCH with no arms raises UnhandledMatchError */
		for( i = 0 ; i < SySetUsed(&pMatch->aArms) ; i++ ){
			SySetRelease(&aArm[i].aConds);
			SySetRelease(&aArm[i].aResult);
		}
		SySetReset(&pMatch->aArms);
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_MATCH,0,0,pMatch,0);
		if( PH7_VmPeekInstr(pGen->pVm) ){
			PH7_VmPeekInstr(pGen->pVm)->nLine = GenStateMatchErrorLine(nSubjLine,nConds,bAllJumpable,nLastCondLine);
		}
		GenStateMatchPatch(pGen,&aEnds);
		SySetRelease(&aHits);
		SySetRelease(&aEnds);
		return SXRET_OK;
	}
	SySetRelease(&aHits);
	SySetRelease(&aEnds);
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_MATCH,0,0,pMatch,0);
	if( PH7_VmPeekInstr(pGen->pVm) ){
		PH7_VmPeekInstr(pGen->pVm)->nLine = GenStateMatchErrorLine(nSubjLine,nConds,bAllJumpable,nLastCondLine);
	}
	return SXRET_OK;
}
/*
 * A match whose subject `(` or arm list `{` the FILE ends in: php's parser reads
 * what is there down to the end, so its own parse error is the answer (`match($a 1`,
 * `match($a) { 1 => 2 3`), and only one that runs clean meets the scanner's
 * unclosed bracket. The body runs with nothing but the grammar allowed to speak.
 */
static int GenStateMatchRunsOut(ph7_gen_state *pGen)
{
	SyToken *pIn = &pGen->pIn[1],*pClose = 0;
	char cOpen;
	sxu32 nOpenLine;
	if( pIn < pGen->pEnd && (pIn->nType & PH7_TK_LPAREN) ){
		PH7_DelimitNestedTokens(&pIn[1],pGen->pEnd,PH7_TK_LPAREN,PH7_TK_RPAREN,&pClose);
		if( pClose >= pGen->pEnd ){
			return PH7_GenOpenBracketAtEof(pGen,&cOpen,&nOpenLine);
		}
		pIn = &pClose[1];
	}
	if( pIn < pGen->pEnd && (pIn->nType & PH7_TK_OCB) ){
		PH7_DelimitNestedTokens(&pIn[1],pGen->pEnd,PH7_TK_OCB,PH7_TK_CCB,&pClose);
		if( pClose >= pGen->pEnd ){
			return PH7_GenOpenBracketAtEof(pGen,&cOpen,&nOpenLine);
		}
	}
	return 0;
}
PH7_PRIVATE sxi32 PH7_CompileMatch(ph7_gen_state *pGen,sxi32 iCompileFlag)
{
	int bRanOut = GenStateMatchRunsOut(pGen);
	sxu32 nErrRanOut = pGen->nErr;
	sxi32 rc;
	if( bRanOut ){
		pGen->nParseOnly++;
	}
	rc = GenStateCompileMatchBody(pGen,iCompileFlag);
	if( bRanOut ){
		pGen->nParseOnly--;
		if( rc != SXERR_ABORT && pGen->nErr == nErrRanOut ){
			sxi32 rcRanOut = SXRET_OK;
			GenStateRanOutOpen(pGen,&rcRanOut);
			if( rcRanOut == SXERR_ABORT ){
				return SXERR_ABORT;
			}
		}
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	return rc;
}
/*
 * Compile a backtick quoted string.
 */
PH7_PRIVATE sxi32 PH7_CompileBacktic(ph7_gen_state *pGen,sxi32 iCompileFlag)
{
	SXUNUSED(iCompileFlag);
	/*
	 * The backtick (`) operator was DEPRECATED by php (shell_exec() is the replacement).
	 * PHL targets php's *non-deprecated* surface, so it is a hard parse error — never
	 * compiled to a shell_exec() call.
	 */
	PH7_GenCompileError(&(*pGen),E_PARSE,pGen->pIn->nLine,
		"syntax error, the backtick (`) operator was removed, use shell_exec() instead");
	return SXERR_ABORT;
}
/*
 * Compile a function [i.e: die(),exit(),include(),...] which is a langauge
 * construct.
 */
PH7_PRIVATE sxi32 PH7_CompileLangConstruct(ph7_gen_state *pGen,sxi32 iCompileFlag)
{
	SyString *pName;
	sxu32 nKeyID;
	sxi32 rc;
	/* Name of the language construct [i.e: echo,die...]*/
	pName = &pGen->pIn->sData;
	nKeyID = (sxu32)SX_PTR_TO_INT(pGen->pIn->pUserData);
	pGen->pIn++; /* Jump the language construct keyword */
	if( nKeyID == PH7_TKWRD_ECHO ){
		/* A STATEMENT `echo` never reaches here — it dispatches through the statement
		 * table, and so does the one a `<?=` short tag opens. Arriving in expression
		 * position means source like `fopen('f','r') or echo "IO error";`, which was a
		 * Symisc extension and is a php parse error (the scope policy: a PH7-ism that
		 * changes the meaning of valid source is a bug). */
		PH7_GenSyntaxError(&(*pGen),pGen->pIn - 1,0);
		return SXERR_ABORT;
	}else{
		sxi32 nArg = 0;
		sxu32 nIdx = 0;
		char zCanon[sizeof("include_once")-1];
		SyString sCanon;
		/* php's include/require node takes the line its OPERAND starts on (the
		 * operand's own first token, inside any parentheses): the line a failed
		 * include warns on and an included unit's frame names */
		SyToken *pOperand = pGen->pIn;
		while( pOperand < pGen->pEnd && (pOperand->nType & PH7_TK_LPAREN) ){
			pOperand++;
		}
		rc = PH7_CompileExpr(&(*pGen),EXPR_FLAG_RDONLY_LOAD,0);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}else if(rc != SXERR_EMPTY ){
			nArg = 1;
		}
		/* The construct is dispatched as a CALL to the host function of the same name,
		 * so the name emitted here must be the construct's canonical spelling, not the
		 * source's: php accepts `PRINT`/`Isset`/`EVAL` (keywords are case-insensitive)
		 * where the raw text produced `Call to undefined function PRINT()`. Every
		 * construct name is lower-case ASCII, so folding IS canonicalising. */
		if( pName->nByte <= sizeof(zCanon) ){
			sxu32 i;
			for( i = 0 ; i < pName->nByte ; ++i ){
				unsigned char c = (unsigned char)pName->zString[i];
				zCanon[i] = (char)((c >= 'A' && c <= 'Z') ? c + ('a' - 'A') : c);
			}
			SyStringInitFromBuf(&sCanon,zCanon,pName->nByte);
			pName = &sCanon;
		}
		if( SXRET_OK != GenStateFindLiteral(&(*pGen),pName,&nIdx) ){
			ph7_value *pObj;
			/* Emit the call instruction */
			pObj = PH7_ReserveConstObj(pGen->pVm,&nIdx);
			if( pObj == 0 ){
				PH7_GenCompileError(&(*pGen),E_ERROR,1,"Fatal, PH7 engine is running out of memory");
				SXUNUSED(iCompileFlag); /* cc warning */
				return SXERR_ABORT;
			}
			PH7_MemObjInitFromString(pGen->pVm,pObj,pName);
			/* Install in the literal table */
			GenStateInstallLiteral(&(*pGen),pObj,nIdx);
		}
		/* Emit the call instruction */
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,nIdx,0,0);
		/* PH7_CALL_CONSTRUCT: `print`, `include`, `include_once`, `require` and
		 * `require_once` are dispatched as a host function of the same name, and php has
		 * no such function -- the mark is what lets the hidden registration answer this
		 * site and nothing a script spells (PH7_VmGetHostFunction). */
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_CALL,nArg,PH7_CALL_CONSTRUCT,
			GenStateAttachStrictFlag(pGen,0),0);
		if( nArg > 0 && pOperand < pGen->pEnd && PH7_VmPeekInstr(pGen->pVm) ){
			PH7_VmPeekInstr(pGen->pVm)->nLine = pOperand->nLine
				+ ((pOperand->nType & (PH7_TK_HEREDOC|PH7_TK_NOWDOC)) ? 1 : 0);
		}
	}
	/* Node successfully compiled */
	return SXRET_OK;
}
/*
 * A bare `exit`/`die` operand: a call to php's exit() with no argument.
 */
PH7_PRIVATE sxi32 PH7_CompileBareExit(ph7_gen_state *pGen,sxi32 iCompileFlag)
{
	SyString sName;
	sxu32 nIdx = 0;
	SXUNUSED(iCompileFlag);
	SyStringInitFromBuf(&sName,"exit",sizeof("exit")-1);
	pGen->pIn++; /* Jump the exit/die keyword */
	if( SXRET_OK != GenStateFindLiteral(&(*pGen),&sName,&nIdx) ){
		ph7_value *pObj = PH7_ReserveConstObj(pGen->pVm,&nIdx);
		if( pObj == 0 ){
			PH7_GenCompileError(&(*pGen),E_ERROR,1,"Fatal, PH7 engine is running out of memory");
			return SXERR_ABORT;
		}
		PH7_MemObjInitFromString(pGen->pVm,pObj,&sName);
		GenStateInstallLiteral(&(*pGen),pObj,nIdx);
	}
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,nIdx,0,0);
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_CALL,0,0,GenStateAttachStrictFlag(pGen,0),0);
	return SXRET_OK;
}
/*
 * The class __CLASS__ names at compile time, as php's compiler resolves it: the
 * method's class (closures and arrow functions are transparent, a named
 * function is a boundary that answers none), the class body's own for a
 * constant or property default, and none at the top level. A parameter
 * default asks the function whose signature is compiling. *pbTrait is set when
 * that class is a trait, which php leaves to the run time.
 */
static ph7_class * GenStateLexicalClass(ph7_gen_state *pGen,int *pbTrait)
{
	GenBlock *pBlock = pGen->pCurrent;
	ph7_vm_func *pSig = pGen->pSigFunc;
	ph7_class *pClass = 0;
	*pbTrait = 0;
	if( pGen->iInMemberDefault > 0 ){
		pClass = pGen->pCurClass;
		goto Done;
	}
	if( pSig ){
		if( pSig->iFlags & VM_FUNC_CLASS_METHOD ){
			pClass = (ph7_class *)pSig->pUserData;
			goto Done;
		}
		if( (pSig->iFlags & (VM_FUNC_CLOSURE|VM_FUNC_ARROW|VM_FUNC_STATIC_CL)) == 0 ){
			goto Done; /* a named function's parameter */
		}
	}
	while( pBlock ){
		if( (pBlock->iFlags & GEN_BLOCK_FUNC) && pBlock->pUserData ){
			ph7_vm_func *pFunc = (ph7_vm_func *)pBlock->pUserData;
			if( pFunc->iFlags & VM_FUNC_CLASS_METHOD ){
				pClass = (ph7_class *)pFunc->pUserData;
				goto Done;
			}
			if( (pFunc->iFlags & (VM_FUNC_CLOSURE|VM_FUNC_ARROW|VM_FUNC_STATIC_CL)) == 0 ){
				goto Done; /* a named function: no class, even inside a method */
			}
		}
		pBlock = pBlock->pParent;
	}
	pClass = pGen->pCurClass;
Done:
	if( pClass && (pClass->iFlags & PH7_CLASS_TRAIT) ){
		*pbTrait = 1;
	}
	return pClass;
}
/*
 * Fold __CLASS__ into a literal when php's compiler would (not in a trait):
 * TRUE with the literal's index in *pnIdx (SXU32_HIGH when out of memory).
 */
static int GenStateFoldClassMagic(ph7_gen_state *pGen,sxu32 *pnIdx)
{
	int bTrait;
	ph7_class *pClass = GenStateLexicalClass(pGen,&bTrait);
	ph7_value *pObj;
	if( bTrait ){
		return 0;
	}
	pObj = PH7_ReserveConstObj(pGen->pVm,pnIdx);
	if( pObj == 0 ){
		*pnIdx = SXU32_HIGH;
		return 1;
	}
	PH7_MemObjInitFromString(pGen->pVm,pObj,pClass ? &pClass->sName : 0);
	*pnIdx = GenStateShareStrLiteral(&(*pGen),*pnIdx);   /* (one slot per value) */
	return 1;
}
/*
 * The VM-lifetime copy of a variable name, one per spelling (pGen->hVar): what a
 * compiled instruction names a variable with, and what a frame may key the
 * variable under without a copy of its own -- so it outlives the unit that
 * compiled it (a variable an eval() creates stays in its caller's frame).
 * NULL when out of memory.
 */
PH7_PRIVATE const char * PH7_GenInternVarName(ph7_gen_state *pGen,const SyString *pName)
{
	SyHashEntry *pEntry;
	char *zName;
	pEntry = SyHashGet(&pGen->hVar,(const void *)pName->zString,pName->nByte);
	if( pEntry ){
		return (const char *)pEntry->pUserData;
	}
	zName = SyMemBackendStrDup(&pGen->pVm->sAllocator,pName->zString,pName->nByte);
	if( zName == 0 ){
		return 0;
	}
	if( SyHashInsert(&pGen->hVar,zName,pName->nByte,zName) != SXRET_OK ){
		SyMemBackendFree(&pGen->pVm->sAllocator,zName);
		return 0;
	}
	return zName;
}
/*
 * Compile a node holding a variable declaration.
 * According to the PHP language reference
 *  Variables in PHP are represented by a dollar sign followed by the name of the variable.
 *  The variable name is case-sensitive.
 *  Variable names follow the same rules as other labels in PHP. A valid variable name starts
 *  with a letter or underscore, followed by any number of letters, numbers, or underscores.
 *  As a regular expression, it would be expressed thus: '[a-zA-Z_\x7f-\xff][a-zA-Z0-9_\x7f-\xff]*'
 *  Note: For our purposes here, a letter is a-z, A-Z, and the bytes from 127 through 255 (0x7f-0xff).
 *  Note: $this is a special variable that can't be assigned.
 *  By default, variables are always assigned by value. That is to say, when you assign an expression
 *  to a variable, the entire value of the original expression is copied into the destination variable.
 *  This means, for instance, that after assigning one variable's value to another, changing one of those
 *  variables will have no effect on the other. For more information on this kind of assignment, see
 *  the chapter on Expressions.
 *  PHP also offers another way to assign values to variables: assign by reference. This means that
 *  the new variable simply references (in other words, "becomes an alias for" or "points to") the original
 *  variable. Changes to the new variable affect the original, and vice versa.
 *  To assign by reference, simply prepend an ampersand (&) to the beginning of the variable which
 *  is being assigned (the source variable).
 */
PH7_PRIVATE sxi32 PH7_CompileVariable(ph7_gen_state *pGen,sxi32 iCompileFlag)
{
	sxu32 nLineLocal = pGen->pIn->nLine;
	sxi32 iVv;
	sxi32 iP1;
	sxi32 iP2 = 0; /* 1 = quiet read (isset/empty), 4 = quiet read (`??`): a missing
	                * variable must not warn in either */
	void *p3;
	sxi32 rc;
	iVv = -1; /* Variable variable counter */
	while( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_DOLLAR) ){
		pGen->pIn++;
		iVv++;
	}
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_OCB/*'{'*/)) == 0 ){
		/* Invalid variable name */
		rc = PH7_GenSyntaxError(pGen,pGen->pIn < pGen->pEnd ? pGen->pIn : 0,"variable or \"{\" or \"$\"");
		if( rc == SXERR_ABORT ){
			/* Error count limit reached,abort immediately */
			return SXERR_ABORT;
		}
		return SXRET_OK;
	}
	p3  = 0;
	if( pGen->pIn->nType & PH7_TK_OCB/*'{'*/ ){
		/* Dynamic variable creation */
		pGen->pIn++;  /* Jump the open curly */
		pGen->pEnd--; /* Ignore the trailing curly */
		if( pGen->pIn >= pGen->pEnd ){
			/* Empty expression */
			{
			/* php names the offending token and, for an empty "${}", stops there:
			 * the "expecting" tail only appears when something could still follow. */
			/* `${}`: pEnd was stepped back past the trailing '}', so the token php
			 * names sits AT pEnd. Reach for it before deciding the tail -- php stops
			 * at "unexpected token \"}\"" with no "expecting" clause, which the
			 * NULL-token path could not express because it never saw the '}'. */
			SyToken *pBad = pGen->pIn < pGen->pEnd ? pGen->pIn : 0;
			if( pBad == 0 && pGen->pTokenSet ){
				SyToken *pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
				SyToken *pStreamEnd = &pBase[SySetUsed(pGen->pTokenSet)];
				if( pGen->pEnd >= pBase && pGen->pEnd < pStreamEnd ){
					pBad = pGen->pEnd;
				}
			}
			PH7_GenSyntaxError(&(*pGen),pBad,
				(pBad && (pBad->nType & PH7_TK_CCB)) ? 0 : "variable or \"{\" or \"$\"");
			}
			return SXRET_OK;
		}
		/* Compile the expression holding the variable name. It is a pure READ, so
		 * compile it read-only: `${$u}` warns on an undefined $u (php) instead of
		 * silently creating it, matching the `$$u` name-read path below. A quiet
		 * outer (isset()/empty()) suppresses that name warning too, so carry the
		 * quiet flag into the name expression. */
		sxi32 iNameFlags = EXPR_FLAG_RDONLY_LOAD;
		if( iCompileFlag & (EXPR_FLAG_LOAD_IDX_ISSET|EXPR_FLAG_LOAD_IDX_EMPTY) ){
			/* isset()/empty() suppress the name warning; `??` (EXPR_FLAG_QUIET_VAR)
			 * does NOT — php warns `Undefined variable $u` for `${$u} ?? x` and only
			 * quiets the TARGET read, so QUIET_VAR is deliberately excluded here. */
			iNameFlags |= EXPR_FLAG_QUIET_VAR;
		}
		{
			/* php's `'$' '{' expr '}'`: after the name it wants an operator or the
			 * `}`, too many to list, so a stray token there names no tail. */
			const char *zSaveCloser = pGen->zClauseCloser;
			int nSaveComma = pGen->nCommaExprOk;
			sxu32 nNameFirst = PH7_VmInstrLength(pGen->pVm);
			sxu32 nNameLine = pGen->pIn->nLine;
			pGen->zClauseCloser = 0;
			pGen->nCommaExprOk = 0;
			rc = PH7_CompileExpr(&(*pGen),iNameFlags,0);
			pGen->zClauseCloser = zSaveCloser;
			pGen->nCommaExprOk = nSaveComma;
			if( rc == SXRET_OK && pGen->pIn >= pGen->pEnd ){
				rc = PH7_GenNameFoldArray(&(*pGen),nNameFirst,nNameLine);   /* (`${[]}`) */
			}
		}
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}else if( rc == SXERR_EMPTY ){
			PH7_GenSyntaxError(&(*pGen),pGen->pIn < pGen->pEnd ? pGen->pIn : 0,0);
			return SXRET_OK;
		}
		if( pGen->pIn < pGen->pEnd ){
			/* The expression stopped short of the `}`: a `;` or `,` there is no
			 * end of the name. */
			rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,0);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
		}
	}else{
		SyString *pName;
		char *zName = 0;
		/* Extract variable name */
		pName = &pGen->pIn->sData;
		/* Advance the stream cursor */
		pGen->pIn++;
		zName = (char *)PH7_GenInternVarName(&(*pGen),pName);
		if( zName == 0 ){
			PH7_GenCompileError(pGen,E_ERROR,nLineLocal,"Fatal, PH7 engine is running out of memory");
			return SXERR_ABORT;
		}
		p3 = (void *)zName;
		if( iVv == 0 && pName->nByte == sizeof("_SERVER")-1
			&& SyMemcmp((const void *)pName->zString,"_SERVER",sizeof("_SERVER")-1) == 0 ){
			pGen->pVm->iServerJit |= pGen->pVm->nMagic == PH7_VM_EXEC ? 2 : 1;
			PH7_VmSuperNamed(pGen->pVm,pName->zString,pName->nByte);
		}
		if( iVv == 0 && ((pName->nByte == sizeof("_ENV")-1
			&& SyMemcmp((const void *)pName->zString,"_ENV",sizeof("_ENV")-1) == 0)
		 || (pName->nByte == sizeof("_REQUEST")-1
			&& SyMemcmp((const void *)pName->zString,"_REQUEST",sizeof("_REQUEST")-1) == 0)) ){
			PH7_VmSuperNamed(pGen->pVm,pName->zString,pName->nByte);
		}
		if( iVv == 0 && pName->nByte == sizeof("this")-1
			&& SyMemcmp((const void *)pName->zString,"this",sizeof("this")-1) == 0 ){
			/* php marks the INNERMOST function that names `$this` (ZEND_ACC_USES_THIS);
			 * a closure wrapping that one is not marked by it. */
			GenBlock *pBlock = pGen->pCurrent;
			while( pBlock && ((pBlock->iFlags & GEN_BLOCK_FUNC) == 0 || pBlock->pUserData == 0) ){
				pBlock = pBlock->pParent;
			}
			if( pBlock ){
				((ph7_vm_func *)pBlock->pUserData)->iFlags |= VM_FUNC_USES_THIS;
			}
		}
	}
	iP1 = 0;
	if( iCompileFlag & EXPR_FLAG_RDONLY_LOAD ){
		if( (iCompileFlag & EXPR_FLAG_LOAD_IDX_STORE) == 0 ){
			/* Read-only load.In other words do not create the variable if inexistant */
			iP1 = 1;
		}
	}
	/* iP2 marks a QUIET read: `isset($x)` / `empty($x)` inspect a variable
	 * without reading it, so an undefined one must not warn (php stays silent
	 * for both). Every other read of a missing variable warns — see OP_LOAD.
	 * The two flags are cleared before recursing into a subscript's index
	 * expression, so `isset($a[$i])` still warns for an undefined $i, as php
	 * does. Contexts that VIVIFY (assignment targets, `??`, appends) already
	 * emit iP1 = 0 and never reach the warning. */
	if( iCompileFlag & (EXPR_FLAG_LOAD_IDX_ISSET|EXPR_FLAG_LOAD_IDX_EMPTY) ){
		iP2 = 1;
	}else if( iCompileFlag & EXPR_FLAG_QUIET_VAR ){
		/* `??`'s quiet read is quiet for the same WARNING and not for the same
		 * rule: php swallows `Undefined variable $x` under `$x ?? d` but still
		 * throws `Using $this when not in object context` for `$this ?? d`, where
		 * `isset($this)` answers false in silence. One value each, so OP_LOAD can
		 * tell the two silences apart. */
		iP2 = 4;
	}else if( iCompileFlag & EXPR_FLAG_RMW_LOAD ){
		/* Warn-then-create: the read half of `$x++` / `$x .= ...` still needs a
		 * writable slot, so it cannot use the read-only load above. */
		iP2 = 2;
	}else if( iCompileFlag & EXPR_FLAG_DEFER_ARG ){
		/* D1 deferred call argument. For a plain `$var` (iVv == 0, p3 holds the name)
		 * emit the deferred load (iP1 stays 1 = no create, iP2 = 3): an undefined
		 * variable is left uncreated and silent, carrying a lazy-lvalue marker that
		 * OP_CALL resolves against the callee's by-ref flags. A variable-variable
		 * ($$x) computes its name on the stack (p3 == 0): OP_LOAD keeps a copy of
		 * it for the marker (PH7_VmInternName), so a by-value parameter warns about
		 * the name it computed and a by-reference one creates it. */
		iP2 = 3;
	}
	if( (iCompileFlag & EXPR_FLAG_MEMBER_CONTAINER) && iVv == 0 ){
		/* The OBJECT a property write reaches through (`$u->a = v`, `$u->a[] = v`,
		 * `unset($u->a)`): php's write fetch of a compiled variable never creates
		 * it -- an undefined one is a null that the property op refuses, and it
		 * stays undefined afterwards. A read-modify-write still warns first (iP2
		 * 2), and so does the root of a deeper unset() chain (`unset($u->p->q)`,
		 * whose UNSET fetch reads it); any other such base is silent (iP2 6). A
		 * variable-variable is a symbol-table fetch, which does create its name. */
		iP1 = 1;
		if( iP2 == 0 && (iCompileFlag & EXPR_FLAG_LOAD_IDX_UNSET_BASE) == 0 ){
			iP2 = 6;
		}
	}
	/* Emit the load instruction(s). For a variable-variable ($$x, $$$x, ...) every
	 * load EXCEPT the final dereference resolves a NAME: a pure read that warns on an
	 * undefined name (php) and never creates it. Only the last load is the actual
	 * variable and carries the caller's write/create context (iP1). Emitting the
	 * outer create-mode for the name loads silently invented $n in `$$n = 5` and
	 * skipped php's `Undefined variable $n` warning; a quiet outer (isset/empty)
	 * still suppresses the name warning as php does. */
	if( iVv > 0 ){
		sxi32 iP2Name = (iCompileFlag & (EXPR_FLAG_LOAD_IDX_ISSET|EXPR_FLAG_LOAD_IDX_EMPTY))
			? 1 /* isset()/empty() suppress the name warning too; `??` (QUIET_VAR)
			     * does NOT — it warns the name and quiets only the target read. */ : 0;
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOAD,1/* read-only name */,iP2Name,p3,0);
		while( iVv > 1 ){
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOAD,1/* read-only name */,iP2Name,0,0);
			iVv--;
		}
		/* Final dereference: the actual variable, in the caller's context. */
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOAD,iP1,iP2,0,0);
	}else{
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOAD,iP1,iP2,p3,0);
	}
	/* Node successfully compiled */
	return SXRET_OK;
}
/*
 * Load a literal.
 */
static sxi32 GenStateLoadLiteral(ph7_gen_state *pGen)
{
	SyToken *pToken = pGen->pIn;
	ph7_value *pObj;
	SyString *pStr;
	SyString sCanon;
	sxu32 nIdx;
	/* Extract token value */
	pStr = &pToken->sData;
	/* php's MAGIC constants are case-insensitive like the rest of its reserved words —
	 * `__line__`, `__Dir__` and `__CLASS__` are one constant each — but every one of them
	 * is recognised by a BYTE-EXACT compare: the compile-time branches just below, and
	 * `__CLASS__` through constant.c's (deliberately case-sensitive) constant table. Fold
	 * the spelling to the canonical upper case here, once, so both mechanisms see it; any
	 * other spelling used to reach the plain-literal path and raise `Undefined constant
	 * "__line__"`. Two of the branches below also read a single byte to tell a pair apart
	 * (`zString[2]` for __DIR__ vs __FILE__ and __METHOD__ vs __FUNCTION__), which only
	 * works on the canonical form.
	 *
	 * User constants stay case-SENSITIVE (php) — this fold is limited to the eight names
	 * below, and skips a member NAME, where `C::__LINE__` is an ordinary class constant. */
	if( (pToken->nType & PH7_TK_MEMBER_NAME) == 0 && pStr->nByte > 4
		&& pStr->zString[0] == '_' && pStr->zString[1] == '_' ){
		static const char * const azMagic[] = {
			"__LINE__", "__FILE__", "__DIR__", "__FUNCTION__", "__CLASS__",
			"__METHOD__", "__NAMESPACE__", "__TRAIT__", "__PROPERTY__"
		};
		sxu32 i;
		for( i = 0 ; i < SX_ARRAYSIZE(azMagic) ; ++i ){
			sxu32 nMagic = SyStrlen(azMagic[i]);
			if( pStr->nByte == nMagic && SyStrnicmp(pStr->zString,azMagic[i],nMagic) == 0 ){
				SyStringInitFromBuf(&sCanon,azMagic[i],nMagic);
				pStr = &sCanon;
				break;
			}
		}
	}
	/* Deal with the reserved literals [i.e: null,false,true,...] first. A reserved
	 * word used as a member NAME (Enum::Null, C::Array, $o->list()) is a plain
	 * identifier — the parser flagged its token so the whole value-folding chain is
	 * skipped and it falls through to the ordinary string-literal emit below. */
	if( pToken->nType & PH7_TK_MEMBER_NAME ){
		/* fall through to the plain-string literal path */
	}else if( pStr->nByte == sizeof("NULL") - 1 ){
		if( SyStrnicmp(pStr->zString,"null",sizeof("NULL")-1) == 0 ){
			/* NULL constant are always indexed at 0 */
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,0,0,0);
			return SXRET_OK;
		}else if( SyStrnicmp(pStr->zString,"true",sizeof("TRUE")-1) == 0 ){
			/* TRUE constant are always indexed at 1 */
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,1,0,0);
			return SXRET_OK;
		}
	}else if (pStr->nByte == sizeof("FALSE") - 1 &&
		SyStrnicmp(pStr->zString,"false",sizeof("FALSE")-1) == 0 ){
			/* FALSE constant are always indexed at 2 */
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,2,0,0);
			return SXRET_OK;
	}else if( pStr->nByte == sizeof("__COMPILER_HALT_OFFSET__") - 1
		&& pGen->bHaltSeen
		&& SyStrnicmp(pStr->zString,"__COMPILER_HALT_OFFSET__",
			sizeof("__COMPILER_HALT_OFFSET__")-1) == 0 ){
			/*
			 * php's `__COMPILER_HALT_OFFSET__`: the byte just past the
			 * `__halt_compiler();` statement's semicolon, resolved at COMPILE time
			 * and only in a file that HAS one. That is why `defined()` answers
			 * false for it (php registers it under a mangled per-file name, and
			 * this emits a literal instead) and why a file with no halt reaches
			 * the ordinary constant path and raises php's `Undefined constant`.
			 */
			if( GenStateIntLiteralSlot(pGen,(sxi64)pGen->nHaltOffset,&nIdx) != SXRET_OK ){
				return SXERR_ABORT;
			}
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,nIdx,0,0);
			return SXRET_OK;
	}else if(pStr->nByte == sizeof("__LINE__") - 1 &&
		SyMemcmp(pStr->zString,"__LINE__",sizeof("__LINE__")-1) == 0 ){
			/* TICKET 1433-004: __LINE__ constant must be resolved at compile time,not run time */
			if( GenStateIntLiteralSlot(pGen,(sxi64)pToken->nLine,&nIdx) != SXRET_OK ){
				return SXERR_ABORT;
			}
			/* Emit the load constant instruction */
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,nIdx,0,0);
			return SXRET_OK;
	}else if( (pStr->nByte == sizeof("__FILE__") - 1 &&
		SyMemcmp(pStr->zString,"__FILE__",sizeof("__FILE__")-1) == 0) ||
		(pStr->nByte == sizeof("__DIR__") - 1 &&
		SyMemcmp(pStr->zString,"__DIR__",sizeof("__DIR__")-1) == 0) ){
			/* __FILE__ / __DIR__ are magic constants resolved at COMPILE time to the
			 * file being compiled (where the token is written), NOT the runtime
			 * execution file. A function defined in a.php reporting __FILE__ must say
			 * a.php even when called from b.php — php semantics, and what Composer's
			 * autoloader (loadClassLoader's `require __DIR__ . '/ClassLoader.php'`)
			 * relies on. The runtime-constant path returned the caller's file. */
			int bDir = (pStr->zString[2] == 'D'); /* __DIR__ vs __FILE__ */
			SyString *pFile = (SyString *)SySetPeek(&pGen->pVm->aFiles);
			pObj = PH7_ReserveConstObj(pGen->pVm,&nIdx);
			if( pObj == 0 ){
				PH7_GenCompileError(pGen,E_ERROR,pToken->nLine,"Fatal, PH7 engine is running out of memory");
				return SXERR_ABORT;
			}
			if( pFile && pFile->nByte > 0 ){
				if( bDir ){
					const char *zDir;
					int nLen;
					SyString sDir;
					zDir = PH7_ExtractDirName(pFile->zString,(int)pFile->nByte,&nLen);
					SyStringInitFromBuf(&sDir,zDir,nLen);
					PH7_MemObjInitFromString(pGen->pVm,pObj,&sDir);
					if( nLen == 1 && zDir[0] == '.' ){
						/* php's T_DIR: a unit with no directory of its own (-r
						 * code, stdin, a bare relative name) answers the working
						 * directory as it stands at compile time. */
						const ph7_vfs *pVfs = pGen->pVm->pEngine->pVfs;
						ph7_context sCtx;
						ph7_value sCwd;
						PH7_MemObjInit(pGen->pVm,&sCwd);
						VmInitCallContext(&sCtx,pGen->pVm,0,&sCwd,0);
						if( pVfs && pVfs->xGetcwd && pVfs->xGetcwd(&sCtx) == PH7_OK
							&& (sCwd.iFlags & MEMOBJ_STRING) && SyBlobLength(&sCwd.sBlob) > 0 ){
							SyString sWd;
							SyStringInitFromBuf(&sWd,SyBlobData(&sCwd.sBlob),SyBlobLength(&sCwd.sBlob));
							PH7_MemObjRelease(pObj);
							PH7_MemObjInitFromString(pGen->pVm,pObj,&sWd);
						}
						VmReleaseCallContext(&sCtx);
						PH7_MemObjRelease(&sCwd);
					}
				}else{
					PH7_MemObjInitFromString(pGen->pVm,pObj,pFile);
				}
			}else{
				SyString sMem;
				SyStringInitFromBuf(&sMem,":MEMORY:",sizeof(":MEMORY:")-1);
				PH7_MemObjInitFromString(pGen->pVm,pObj,&sMem);
			}
			nIdx = GenStateShareStrLiteral(pGen,nIdx);
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,nIdx,0,0);
			return SXRET_OK;
	}else if( pStr->nByte == sizeof("__NAMESPACE__") - 1 &&
		SyMemcmp(pStr->zString,"__NAMESPACE__",sizeof("__NAMESPACE__")-1) == 0 ){
			/* __NAMESPACE__ magic constant: resolved at compile time */
			pObj = PH7_ReserveConstObj(pGen->pVm,&nIdx);
			if( pObj == 0 ){
				PH7_GenCompileError(pGen,E_ERROR,pToken->nLine,"Fatal, PH7 engine is running out of memory");
				return SXERR_ABORT;
			}
			if( SyBlobLength(&pGen->sNamespace) > 0 ){
				SyString sNs;
				SyStringInitFromBuf(&sNs,(const char *)SyBlobData(&pGen->sNamespace),SyBlobLength(&pGen->sNamespace));
				PH7_MemObjInitFromString(pGen->pVm,pObj,&sNs);
			}else{
				PH7_MemObjInitFromString(pGen->pVm,pObj,0);
			}
			nIdx = GenStateShareStrLiteral(pGen,nIdx);
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,nIdx,0,0);
			return SXRET_OK;
	}else if( pStr->nByte == sizeof("__CLASS__") - 1
		&& SyMemcmp(pStr->zString,"__CLASS__",sizeof("__CLASS__")-1) == 0
		&& GenStateFoldClassMagic(&(*pGen),&nIdx) ){
			/* php folds __CLASS__ at compile time (zend_try_ct_eval_magic_const):
			 * the class that LEXICALLY encloses it, so a closure rebound to
			 * another scope still answers its own class -- and "" outside any.
			 * Only a trait's is left to the run time, as the using class. */
			if( nIdx == SXU32_HIGH ){
				PH7_GenCompileError(pGen,E_ERROR,pToken->nLine,"Fatal, PH7 engine is running out of memory");
				return SXERR_ABORT;
			}
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,nIdx,0,0);
			return SXRET_OK;
	}else if( pStr->nByte == sizeof("__CLASS__") - 1
		&& SyMemcmp(pStr->zString,"__CLASS__",sizeof("__CLASS__")-1) == 0 ){
			/* ...and a trait's, which is the USING class: answered as the load runs
			 * (PH7_LOADC_CLASSMAGIC), never by a constant of that name */
			SyString sMagic;
			pObj = PH7_ReserveConstObj(pGen->pVm,&nIdx);
			if( pObj == 0 ){
				PH7_GenCompileError(pGen,E_ERROR,pToken->nLine,"Fatal, PH7 engine is running out of memory");
				return SXERR_ABORT;
			}
			SyStringInitFromBuf(&sMagic,"__CLASS__",sizeof("__CLASS__")-1);
			PH7_MemObjInitFromString(pGen->pVm,pObj,&sMagic);
			nIdx = GenStateShareStrLiteral(&(*pGen),nIdx);
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,PH7_LOADC_EXPAND|PH7_LOADC_CLASSMAGIC,nIdx,0,0);
			return SXRET_OK;
	}else if( pStr->nByte == sizeof("__TRAIT__") - 1 &&
		SyMemcmp(pStr->zString,"__TRAIT__",sizeof("__TRAIT__")-1) == 0 ){
			/* __TRAIT__ magic constant: the name of the trait whose SOURCE lexically
			 * encloses this token. php resolves it at compile time, and it is shared
			 * across every using class because a trait method body compiles ONCE with
			 * the trait as its owner (PH7_ClassUseTrait adopts the same method pointer).
			 * Unlike __FUNCTION__/__METHOD__ (nearest function), __TRAIT__ is LEXICAL:
			 * closures and arrow-fns are TRANSPARENT (a closure inside a trait method still
			 * yields the trait), so we skip them and keep walking outward — but a class
			 * method or a plain function is an OPAQUE lexical boundary that fixes the answer.
			 * An anonymous class defined inside a trait method is a fresh scope, so
			 * __TRAIT__ is "" there, not the enclosing trait. "" outside any trait (global
			 * scope, plain functions, non-trait methods) — php renders it the empty string,
			 * not NULL. */
			ph7_class *pTrait = 0;
			if( pGen->iInMemberDefault > 0 ){
				/* A property/parameter DEFAULT is a const-expression that belongs to the
				 * class whose body is being compiled (pCurClass), never to a lexically-
				 * enclosing method. Read pCurClass directly — the block chain has no func
				 * block for the default and would leak into the enclosing function (an
				 * anonymous class's default inside a trait method is the anon's scope, "").*/
				if( pGen->pCurClass && (pGen->pCurClass->iFlags & PH7_CLASS_TRAIT) ){
					pTrait = pGen->pCurClass;
				}
			}else{
				GenBlock *pBlock = pGen->pCurrent;
				while( pBlock ){
					if( pBlock->iFlags & GEN_BLOCK_FUNC ){
						ph7_vm_func *pFunc = (ph7_vm_func *)pBlock->pUserData;
						if( pFunc == 0 ){
							/* A SYNTHETIC function block carries no ph7_vm_func — e.g. the
							 * per-arm throw-fixup block GenStateCompileMatchSubExpr enters to
							 * host a match() expression. It is not a real lexical scope
							 * boundary, so stay transparent and keep walking outward. */
							pBlock = pBlock->pParent;
							continue;
						}
						if( pFunc->iFlags & VM_FUNC_CLASS_METHOD ){
							/* A class method (of any class, including an anonymous one) is an
							 * OPAQUE scope boundary and fixes the answer: a trait method yields
							 * its trait, any other class's method yields "". Tested BEFORE the
							 * closure flags so a static method is never mistaken for transparent. */
							if( pFunc->pUserData
								&& (((ph7_class *)pFunc->pUserData)->iFlags & PH7_CLASS_TRAIT) ){
								pTrait = (ph7_class *)pFunc->pUserData;
							}
							break;
						}
						if( pFunc->iFlags & (VM_FUNC_CLOSURE|VM_FUNC_ARROW|VM_FUNC_STATIC_CL) ){
							/* Closure / arrow fn (VM_FUNC_CLOSURE is only set when the closure
							 * captures, so a capture-less static closure carries only
							 * VM_FUNC_STATIC_CL — include it). Transparent: keep walking outward. */
							pBlock = pBlock->pParent;
							continue;
						}
						/* A plain named function is an opaque boundary: __TRAIT__ is "". */
						break;
					}
					pBlock = pBlock->pParent;
				}
			}
			pObj = PH7_ReserveConstObj(pGen->pVm,&nIdx);
			if( pObj == 0 ){
				PH7_GenCompileError(pGen,E_ERROR,pToken->nLine,"Fatal, PH7 engine is running out of memory");
				return SXERR_ABORT;
			}
			if( pTrait ){
				PH7_MemObjInitFromString(pGen->pVm,pObj,&pTrait->sName);
			}else{
				PH7_MemObjInitFromString(pGen->pVm,pObj,0); /* empty string */
			}
			nIdx = GenStateShareStrLiteral(&(*pGen),nIdx);   /* (one slot per value) */
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,nIdx,0,0);
			return SXRET_OK;
	}else if( pStr->nByte == sizeof("__PROPERTY__") - 1 &&
		SyMemcmp(pStr->zString,"__PROPERTY__",sizeof("__PROPERTY__")-1) == 0 ){
			/* __PROPERTY__ (php 8.4) is resolved at compile time, from one slot of
			 * php's compile context: the property whose declaration or hook encloses
			 * the token. Every function context starts it empty and a hook's sets it,
			 * so the NEAREST function decides -- a hook answers its property, a
			 * closure, method or named function inside one answers "" -- unless a
			 * property declaration (its default, its hook list) opened since that
			 * function did. A parameter default belongs to the function whose list
			 * is compiling. php declares no such constant: defined() is false. */
			SyString sProp;
			const char *zKind;
			ph7_vm_func *pFunc = pGen->pSigFunc;
			int bFound = 0;
			SyStringInitFromBuf(&sProp,0,0);
			if( pFunc == 0 ){
				GenBlock *pBlock = pGen->pCurrent;
				while( pBlock ){
					if( pGen->pDeclProp && pBlock == pGen->pDeclPropBlock ){
						break;
					}
					if( (pBlock->iFlags & GEN_BLOCK_FUNC) && pBlock->pUserData ){
						pFunc = (ph7_vm_func *)pBlock->pUserData;
						break;
					}
					pBlock = pBlock->pParent;
				}
				if( pFunc == 0 && pGen->pDeclProp ){
					sProp = *pGen->pDeclProp;
					bFound = 1;
				}
			}
			if( !bFound && pFunc && !PH7_VmHookSplitName(&pFunc->sName,&sProp,&zKind) ){
				SyStringInitFromBuf(&sProp,0,0);
			}
			pObj = PH7_ReserveConstObj(pGen->pVm,&nIdx);
			if( pObj == 0 ){
				PH7_GenCompileError(pGen,E_ERROR,pToken->nLine,"Fatal, PH7 engine is running out of memory");
				return SXERR_ABORT;
			}
			PH7_MemObjInitFromString(pGen->pVm,pObj,sProp.nByte > 0 ? &sProp : 0);
			nIdx = GenStateShareStrLiteral(&(*pGen),nIdx);   /* (one slot per value) */
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,nIdx,0,0);
			return SXRET_OK;
	}else if( (pStr->nByte == sizeof("__FUNCTION__") - 1 &&
		SyMemcmp(pStr->zString,"__FUNCTION__",sizeof("__FUNCTION__")-1) == 0) ||
		(pStr->nByte == sizeof("__METHOD__") - 1 &&
		SyMemcmp(pStr->zString,"__METHOD__",sizeof("__METHOD__")-1) == 0) ){
			GenBlock *pBlock = pGen->pCurrent;
			/* TICKET 1433-004: __FUNCTION__/__METHOD__ constants must be resolved at compile time,not run time */
			/* Skip SYNTHETIC function blocks (GEN_BLOCK_FUNC with no ph7_vm_func in
			 * pUserData — e.g. the per-arm throw-fixup block a match() expression enters):
			 * they are not real function scopes. Without this a __FUNCTION__/__METHOD__
			 * inside a match arm reached a NULL pUserData and dereferenced it (compile-time
			 * crash); php resolves to the enclosing real function, which the walk now finds. */
			while( pBlock && ((pBlock->iFlags & GEN_BLOCK_FUNC) == 0 || pBlock->pUserData == 0) ){
				/* Point to the upper block */
				pBlock = pBlock->pParent;
			}
			if( pBlock == 0 && pGen->pSigFunc == 0 ){
				/* Outside every function -- the script's top level, a class constant or
				 * a property default -- both are php's empty STRING (PH7 loaded NULL). */
				SyString sEmpty;
				pObj = PH7_ReserveConstObj(pGen->pVm,&nIdx);
				if( pObj == 0 ){
					PH7_GenCompileError(pGen,E_ERROR,pToken->nLine,"Fatal, PH7 engine is running out of memory");
					return SXERR_ABORT;
				}
				SyStringInitFromBuf(&sEmpty,"",0);
				PH7_MemObjInitFromString(pGen->pVm,pObj,&sEmpty);
				nIdx = GenStateShareStrLiteral(&(*pGen),nIdx);
				PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,nIdx,0,0);
			}else{
				/* Extract the target function/method -- a parameter default's is the
				 * function whose signature is compiling. */
				ph7_vm_func *pFunc = pGen->pSigFunc ? pGen->pSigFunc : (ph7_vm_func *)pBlock->pUserData;
				int bMethod = (pStr->zString[2] == 'M'); /* __METHOD__ vs __FUNCTION__ */
				pObj = PH7_ReserveConstObj(pGen->pVm,&nIdx);
				if( pObj == 0 ){
					PH7_GenCompileError(pGen,E_ERROR,pToken->nLine,"Fatal, PH7 engine is running out of memory");
					return SXERR_ABORT;
				}
				/*
				 * __METHOD__ is the QUALIFIED name: "C::m" inside a method, and the plain
				 * function name inside a plain function (php does not answer "" there —
				 * PH7 loaded NULL, so __METHOD__ was empty in every free function and
				 * unqualified in every method).
				 */
				/* A property hook answers php's `$p::get`, never the method name
				 * PHL synthesizes for it — so __METHOD__ reads `C::$p::get`, the
				 * same rendering the runtime diagnostics use. */
				{
					SyString sProp,sSelf;
					const char *zKind;
					SyBlob sQual;
					SyString sOut;
					int bHook = PH7_VmHookSplitName(&pFunc->sName,&sProp,&zKind);
					SyBlobInit(&sQual,&pGen->pVm->sAllocator);
					if( bHook ){
						SyBlobFormat(&sQual,"$%z::%s",&sProp,zKind);
						SyStringInitFromBuf(&sSelf,SyBlobData(&sQual),SyBlobLength(&sQual));
					}else if( SyStringLength(&pFunc->sClosureName) > 0 ){
						/* A closure answers php's `{closure:...}` name, never the
						 * synthesized lookup key — and __METHOD__ answers the SAME text
						 * (the name already carries the declaring class), so the
						 * qualification below must not run for it. */
						sSelf = pFunc->sClosureName;
						bMethod = 0;
					}else{
						sSelf = pFunc->sName;
					}
					if( bMethod && (pFunc->iFlags & VM_FUNC_CLASS_METHOD) && pFunc->pUserData ){
						SyString *pCls = &((ph7_class *)pFunc->pUserData)->sName;
						SyBlob sFull;
						SyBlobInit(&sFull,&pGen->pVm->sAllocator);
						SyBlobFormat(&sFull,"%z::%z",pCls,&sSelf);
						SyStringInitFromBuf(&sOut,SyBlobData(&sFull),SyBlobLength(&sFull));
						PH7_MemObjInitFromString(pGen->pVm,pObj,&sOut);
						SyBlobRelease(&sFull);
					}else{
						PH7_MemObjInitFromString(pGen->pVm,pObj,&sSelf);
					}
					SyBlobRelease(&sQual);
				}
				/* one slot per value: a unit compiled again took one per use */
				nIdx = GenStateShareStrLiteral(&(*pGen),nIdx);
				/* Emit the load constant instruction */
				PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,nIdx,0,0);
			}
			return SXRET_OK;
	}
	/* php keywords are CASE-INSENSITIVE (`SELF::C`, `Parent::m()`, `new STATIC`,
	 * `ISSET($x)`), but a few of them reach the engine as THIS literal and are matched
	 * there BYTE-EXACTLY: the scope keywords against "self"/"parent"/"static" (OP_MEMBER,
	 * OP_NEW, the FCC scope resolver, the error formatter), and isset/empty/eval as the
	 * name of the host function their call dispatches to. Emit the canonical lower-case
	 * spelling for exactly those so the source's case never reaches the match — PH7
	 * emitted the raw text, so `SELF::C` looked for a class literally named "SELF" and
	 * `ISSET($x)` for a function named "ISSET".
	 *
	 * Every OTHER keyword literal keeps its source case on purpose: it is a CONSTANT
	 * read (`define('OBJECT',1); echo OBJECT;` — PHL's keyword table covers type names
	 * php's lexer does not reserve), and php constants are case-SENSITIVE. So is a
	 * keyword used as a member NAME, which the parser flags: `class C { const STATIC = 5; }
	 * echo C::STATIC;` names the constant "STATIC", and folding it looked for "static". */
	if( (pToken->nType & PH7_TK_KEYWORD) && (pToken->nType & PH7_TK_MEMBER_NAME) == 0 ){
		sxu32 nKeyID = (sxu32)SX_PTR_TO_INT(pToken->pUserData);
		const char *zCanon = 0;
		if( nKeyID == PH7_TKWRD_SELF ){
			zCanon = "self";
		}else if( nKeyID == PH7_TKWRD_PARENT ){
			zCanon = "parent";
		}else if( nKeyID == PH7_TKWRD_STATIC ){
			zCanon = "static";
		}else if( nKeyID == PH7_TKWRD_ISSET ){
			zCanon = "isset";
		}else if( nKeyID == PH7_TKWRD_EMPTY ){
			zCanon = "empty";
		}else if( nKeyID == PH7_TKWRD_EVAL ){
			zCanon = "eval";
		}
		if( zCanon ){
			SyStringInitFromBuf(&sCanon,zCanon,SyStrlen(zCanon));
			pStr = &sCanon;
		}
	}
	/* Query literal table */
	if( SXRET_OK != GenStateFindLiteral(&(*pGen),pStr,&nIdx) ){
		ph7_value *pLitObj;
		/* Unknown literal,install it in the literal table */
		pLitObj = PH7_ReserveConstObj(pGen->pVm,&nIdx);
		if( pLitObj == 0 ){
			PH7_GenCompileError(&(*pGen),E_ERROR,1,"PH7 engine is running out of memory");
			return SXERR_ABORT;
		}
		PH7_MemObjInitFromString(pGen->pVm,pLitObj,pStr);
		GenStateInstallLiteral(&(*pGen),pLitObj,nIdx);
	}
	/* Emit the load constant instruction.
	 *
	 * php resolves an UNQUALIFIED constant against the namespace its SOURCE sits in,
	 * decided at COMPILE time — so a function keeps its own namespace when called from
	 * another one — and in a fixed order: a `use const` import first (and an import has
	 * NO global fallback), else `current-namespace\NAME`, else the global `NAME`. The
	 * candidate that order picks is resolved here and travels in the instruction's p3;
	 * the VM's own lookup of the bare literal is then just the global step, and the
	 * "Undefined constant" message names the candidate, as php does.
	 *
	 * Only a name that could BE a constant needs one: a keyword literal never is (the
	 * scope keywords and isset/empty/eval reach the OO and call handlers by this same
	 * literal), and a call/new site clears PH7_LOADC_EXPAND before the constant path
	 * can ever run. */
	{
		sxi32 iLoadFlags = PH7_LOADC_EXPAND;
		char *zCand = 0;
		if( (pToken->nType & PH7_TK_KEYWORD) == 0 ){
			SyHashEntry *pImport = SyHashGet(&pGen->hUseConstImports,
				(const void *)pStr->zString,pStr->nByte);
			if( pImport ){
				const char *zFQN = (const char *)pImport->pUserData;
				zCand = SyMemBackendStrDup(&pGen->pVm->sAllocator,zFQN,SyStrlen(zFQN));
				iLoadFlags |= PH7_LOADC_NOGLOBAL;
			}else if( SyBlobLength(&pGen->sNamespace) > 0 ){
				SyBlob sCand;
				SyBlobInit(&sCand,&pGen->pVm->sAllocator);
				SyBlobAppend(&sCand,SyBlobData(&pGen->sNamespace),SyBlobLength(&pGen->sNamespace));
				SyBlobAppend(&sCand,"\\",1);
				SyBlobAppend(&sCand,pStr->zString,pStr->nByte);
				zCand = SyMemBackendStrDup(&pGen->pVm->sAllocator,
					(const char *)SyBlobData(&sCand),SyBlobLength(&sCand));
				SyBlobRelease(&sCand);
			}
		}
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,iLoadFlags,nIdx,zCand,0);
	}
	return SXRET_OK;
}
/*
 * Resolve a namespace path or simply load a literal.
 * If the token stream contains namespace separators (backslashes),
 * assemble them into a single literal string (e.g. "Foo\Bar\Baz").
 * Otherwise, load the simple literal directly.
 */
static sxi32 GenStateResolveNamespaceLiteral(ph7_gen_state *pGen)
{
	sxi32 rc;
	if( pGen->pIn >= pGen->pEnd ){
		return SXRET_OK;
	}
	/* Check if this is a multi-token namespace path */
	if( pGen->pIn < &pGen->pEnd[-1] ){
		/* Multiple tokens: assemble the full path into sWorker */
		SyBlob *pWorker = &pGen->sWorker;
		int isAbsolute = 0;
		SyBlobReset(pWorker);
		/* Check for leading backslash (absolute path) */
		if( pGen->pIn->nType & PH7_TK_NSSEP ){
			isAbsolute = 1;
			pGen->pIn++; /* Skip leading backslash */
		}
		/* Collect the raw path (no prefix yet) so its FIRST segment can be resolved
		 * against use-imports below — php resolves `A\B\C` by mapping the leading
		 * `A` through the imports (`use X\A;` makes it `X\A\B\C`), and only prepends
		 * the current namespace when `A` matches no import. Blindly prefixing the
		 * namespace here produced e.g. `Ns\Ev\Bus` for `use ...\Event as Ev; Ev\Bus`. */
		{
			SyBlob sRaw;
			SyBlobInit(&sRaw,&pGen->pVm->sAllocator);
			/* `namespace\X` spells the CURRENT namespace and is FULLY QUALIFIED from
			 * there: no import ever applies to it, and the namespace is already in. */
			if( !isAbsolute && GenStateNsRelPrefix(pGen,&pGen->pIn,pGen->pEnd,&sRaw) ){
				isAbsolute = 1;
			}
			while( pGen->pIn <= &pGen->pEnd[-1] ){
				if( pGen->pIn->nType & PH7_TK_NSSEP ){
					SyBlobAppend(&sRaw,"\\",1);
				}else{
					SyBlobAppend(&sRaw,pGen->pIn->sData.zString,pGen->pIn->sData.nByte);
				}
				if( pGen->pIn == &pGen->pEnd[-1] ){
					pGen->pIn++;
					break;
				}
				pGen->pIn++;
			}
			if( isAbsolute ){
				SyBlobAppend(pWorker,SyBlobData(&sRaw),SyBlobLength(&sRaw)); /* FQN as written */
			}else{
				const char *zRaw = (const char *)SyBlobData(&sRaw);
				sxu32 nRaw = SyBlobLength(&sRaw);
				sxu32 nFirst = 0;
				SyHashEntry *pNsImp;
				while( nFirst < nRaw && zRaw[nFirst] != '\\' ){ nFirst++; }
				pNsImp = SyHashGet(&pGen->hUseImports,(const void *)zRaw,nFirst);
				if( pNsImp ){
					/* Leading segment is an imported alias: substitute its FQN. */
					const char *zFQN = (const char *)pNsImp->pUserData;
					SyBlobAppend(pWorker,zFQN,SyStrlen(zFQN));
					SyBlobAppend(pWorker,zRaw + nFirst,nRaw - nFirst);
				}else if( SyBlobLength(&pGen->sNamespace) > 0 ){
					SyBlobAppend(pWorker,SyBlobData(&pGen->sNamespace),SyBlobLength(&pGen->sNamespace));
					SyBlobAppend(pWorker,"\\",1);
					SyBlobAppend(pWorker,zRaw,nRaw);
				}else{
					SyBlobAppend(pWorker,zRaw,nRaw); /* global scope, no import */
				}
			}
			SyBlobRelease(&sRaw);
		}
		if( SyBlobLength(pWorker) > 0 ){
			ph7_value *pObj;
			SyString sPath;
			sxu32 nIdx;
			SyStringInitFromBuf(&sPath,(const char *)SyBlobData(pWorker),SyBlobLength(pWorker));
			/*
			 * `\true`, `\false` and `\null` are php's three reserved literals
			 * written the way a code GENERATOR writes them -- fully qualified, so
			 * that no `use` or namespace can shadow them. php resolves each to the
			 * literal itself; this engine looked the name up in the constant table
			 * and answered `Undefined constant "true"`. nikic/php-parser emits
			 * every one of its booleans that way, which is what phpunit.phar dies
			 * on. Only the GLOBAL spelling counts: `\Ns\true` is an ordinary
			 * constant, and so is a bare `true` (handled by the literal path,
			 * which folds it already).
			 */
			if( isAbsolute && SyByteFind(sPath.zString,sPath.nByte,'\\',0) != SXRET_OK ){
				if( sPath.nByte == sizeof("null")-1
				 && SyStrnicmp(sPath.zString,"null",sizeof("null")-1) == 0 ){
					PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,0,0,0);
					return SXRET_OK;
				}
				if( sPath.nByte == sizeof("true")-1
				 && SyStrnicmp(sPath.zString,"true",sizeof("true")-1) == 0 ){
					PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,1,0,0);
					return SXRET_OK;
				}
				if( sPath.nByte == sizeof("false")-1
				 && SyStrnicmp(sPath.zString,"false",sizeof("false")-1) == 0 ){
					PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,2,0,0);
					return SXRET_OK;
				}
				if( pGen->bHaltSeen && sPath.nByte == sizeof("__COMPILER_HALT_OFFSET__")-1
				 && SyStrnicmp(sPath.zString,"__COMPILER_HALT_OFFSET__",sizeof("__COMPILER_HALT_OFFSET__")-1) == 0 ){
					/* `\__COMPILER_HALT_OFFSET__` is the same compile-time value the
					 * bare name folds to (PH7_CompileLiteral) */
					if( GenStateIntLiteralSlot(pGen,(sxi64)pGen->nHaltOffset,&nIdx) != SXRET_OK ){
						return SXERR_ABORT;
					}
					PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,nIdx,0,0);
					return SXRET_OK;
				}
			}
			/* Install in the literal table */
			if( SXRET_OK != GenStateFindLiteral(&(*pGen),&sPath,&nIdx) ){
				pObj = PH7_ReserveConstObj(pGen->pVm,&nIdx);
				if( pObj == 0 ){
					PH7_GenCompileError(&(*pGen),E_ERROR,1,"PH7 engine is running out of memory");
					return SXERR_ABORT;
				}
				PH7_MemObjInitFromString(pGen->pVm,pObj,&sPath);
				GenStateInstallLiteral(&(*pGen),pObj,nIdx);
			}
			/* Emit the load constant instruction.
			 * iP1 bit 0 (PH7_LOADC_EXPAND): candidate for constant/function/class expansion.
			 * iP1 bit 1 (PH7_LOADC_ABSOLUTE): fully-qualified; skip namespace prefixing. */
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,
				isAbsolute ? (PH7_LOADC_EXPAND|PH7_LOADC_ABSOLUTE) : PH7_LOADC_EXPAND,
				nIdx,0,0);
			return SXRET_OK;
		}
	}
	/* Single-token literal: load directly */
	rc = GenStateLoadLiteral(&(*pGen));
	return rc;
}
/*
 * Compile a literal which is an identifier(name) for a simple value.
 */
/*
 * Compile a first-class-callable marker node `...` (the lone-ellipsis argument list of
 * `f(...)`). The function-call code generator detects EXPR_NODE_FCC on its single argument
 * and emits OP_LOAD_FCC instead of compiling this node, so reaching here means the `...`
 * appeared outside a call argument list — a syntax error (PHP rejects it likewise).
 */
PH7_PRIVATE sxi32 PH7_CompileFccMarker(ph7_gen_state *pGen,sxi32 iCompileFlag)
{
	SXUNUSED(iCompileFlag);
	PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn ? pGen->pIn->nLine : 0,
		"Cannot use the first-class callable syntax '...' here");
	return SXERR_SYNTAX;
}
PH7_PRIVATE sxi32 PH7_CompileLiteral(ph7_gen_state *pGen,sxi32 iCompileFlag)
{
	sxi32 rc;
	rc = GenStateResolveNamespaceLiteral(&(*pGen));
	if( rc != SXRET_OK ){
		SXUNUSED(iCompileFlag); /* cc warning */
		return rc;
	}
	/* Node successfully compiled */
	return SXRET_OK;
}
