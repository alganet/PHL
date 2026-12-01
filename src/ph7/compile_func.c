/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
#include "compile_int.h"
/*
 * Section:
 *    Function compilation: argument collection and default values, the
 *    union/return type-declaration parsers, function bodies and the
 *    'function' statement itself.
 * Status:
 *    Stable.
 */
/*
 * Process default argument values. That is,a function may define C++-style default value
 * as follows:
 * function makecoffee($type = "cappuccino")
 * {
 *   return "Making a cup of $type.\n";
 * }
 * Symisc eXtension.
 *  1 -) Default arguments value can be any complex expression [i.e: function call,annynoymous
 *      functions,array member,..] unlike the zend which would allow only single scalar value.
 *      Example: Work only with PH7,generate error under zend
 *      function test($a = 'Hello'.'World: '.rand_str(3))
 *      {
 *       var_dump($a);
 *      }
 *     //call test without args
 *      test();
 * 2 -) Full type hinting: (Arguments are automatically casted to the desired type)
 *      Example:
 *           function a(string $a){} function b(int $a,string $c,float $d){}
 * 3 -) Function overloading!!
 *      Example:
 *      function foo($a) {
 *   	  return $a.PHP_EOL;
 *	    }
 *	    function foo($a, $b) {
 *   	  return $a + $b;
 *	    }
 *	    echo foo(5); // Prints "5"
 *	    echo foo(5, 2); // Prints "7"
 *      // Same arg
 *	   function foo(string $a)
 *	   {
 *	     echo "a is a string\n";
 *	     var_dump($a);
 *	   }
 *	  function foo(int $a)
 *	  {
 *	    echo "a is integer\n";
 *	    var_dump($a);
 *	  }
 *	  function foo(array $a)
 *	  {
 * 	    echo "a is an array\n";
 * 	    var_dump($a);
 *	  }
 *	  foo('This is a great feature'); // a is a string [first foo]
 *	  foo(52); // a is integer [second foo]
 *    foo(array(14,__TIME__,__DATE__)); // a is an array [third foo]
 * Please refer to the official documentation for more information on the powerful extension
 * introduced by the PH7 engine.
 */
static sxi32 GenStateProcessArgValue(ph7_gen_state *pGen,ph7_vm_func_arg *pArg,SyToken *pIn,SyToken *pEnd)
{
	SyToken *pTmpIn,*pTmpEnd;
	SySet *pInstrContainer;
	sxi32 rc;
	/* Swap token stream */
	SWAP_DELIMITER(pGen,pIn,pEnd);
	/* `self::class`, `parent::class` and `static::class` are resolved while the default
	 * compiles (zend_compile_const_expr_class_name), and a named function has no class
	 * scope to resolve them in -- not even one declared inside a method -- so php
	 * refuses them there before any other rule (zend_ensure_valid_class_fetch_type).
	 * A closure is bound later and a method has its class; `self::X` waits for run
	 * time in every one of them. */
	if( pGen->iSigScope == PH7_SIGSCOPE_FUNC && pGen->nParseOnly == 0 ){
		SyToken *p;
		for( p = pGen->pIn ; &p[2] < pGen->pEnd ; ++p ){
			sxi32 nKw = (p->nType & PH7_TK_KEYWORD) ? SX_PTR_TO_INT(p->pUserData) : 0;
			const char *zKw = nKw == PH7_TKWRD_SELF ? "self"
				: nKw == PH7_TKWRD_PARENT ? "parent" : nKw == PH7_TKWRD_STATIC ? "static" : 0;
			if( zKw && (p[1].nType & PH7_TK_OP) && p[1].pUserData
			 && ((const ph7_expr_op *)p[1].pUserData)->iOp == EXPR_OP_DC
			 && (p[2].nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(p[2].pUserData) == PH7_TKWRD_CLASS ){
				sxi32 rcErr = PH7_GenCompileError(pGen,E_ERROR,p->nLine,
					"Cannot use \"%s\" when no class scope is active",zKw);
				RE_SWAP_DELIMITER(pGen);
				if( pGen->bFatalHeld ){
					pGen->bFatalArmed = 1;
				}
				return rcErr == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
			}
		}
	}
	/* A parameter default is a constant expression: php applies the same rules here
	 * as to a class constant, minus `new` (PHP 8.1 allows `new` in an initializer).
	 * The swap above has left pGen->pIn/pEnd spanning exactly this default. */
	{
		const char *zCErr = PH7_GenStateConstExprError(pGen,1,"\")\"");
		if( zCErr ){
			sxi32 rcErr = PH7_GenCompileError(pGen,E_ERROR,pGen->pIn->nLine,"%s",zCErr);
			RE_SWAP_DELIMITER(pGen);
			if( pGen->bFatalHeld ){
				/* php compiles the default once the file parsed: the parameters
				 * after it are read on, and a parse error there is its answer
				 * (`f( $a = $b , 1 )` is the `1`) */
				pGen->bFatalArmed = 1;
			}
			return rcErr == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
		}
	}
	pInstrContainer = PH7_VmGetByteCodeContainer(pGen->pVm);
	PH7_VmSetByteCodeContainer(pGen->pVm,&pArg->aByteCode);
	/* Compile the expression holding the argument value. A parameter default is a
	 * const-expression belonging to the current class (see iInMemberDefault) — so
	 * __TRAIT__ in it reads pCurClass rather than walking into the enclosing method. */
	pGen->iInMemberDefault++;
	pGen->nNoConstSubst++;
	{
		const char *zSaveCloser = pGen->zClauseCloser;
		pGen->zClauseCloser = "\")\""; /* a stray token: php wants the parameter list's `)` */
		pGen->nConstExpr++;
		rc = PH7_CompileExpr(&(*pGen),0,0);
		pGen->nConstExpr--;
		pGen->zClauseCloser = zSaveCloser;
	}
	pGen->nNoConstSubst--;
	pGen->iInMemberDefault--;
	PH7_GenMarkConstExpr(&(*pGen),0);
	/* Emit the done instruction */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_DONE,(rc != SXERR_EMPTY ? 1 : 0),0,0,0);
	PH7_VmSetByteCodeContainer(pGen->pVm,pInstrContainer);
	/* Finished, like a function body: give back the doubling slack. A default is a
	 * handful of instructions in a container that opened at eight. */
	SySetShrinkToFit(&pArg->aByteCode);
	RE_SWAP_DELIMITER(pGen);
	if( rc == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	return SXRET_OK;
}
/*
 * Collect function arguments one after one.
 * According to the PHP language reference manual.
 * Information may be passed to functions via the argument list, which is a comma-delimited
 * list of expressions.
 * PHP supports passing arguments by value (the default), passing by reference
 * and default argument values. Variable-length argument lists are also supported,
 * see also the function references for func_num_args(), func_get_arg(), and func_get_args()
 * for more information.
 * Example #1 Passing arrays to functions
 * <?php
 * function takes_array($input)
 * {
 *    echo "$input[0] + $input[1] = ", $input[0]+$input[1];
 * }
 * ?>
 * Making arguments be passed by reference
 * By default, function arguments are passed by value (so that if the value of the argument
 * within the function is changed, it does not get changed outside of the function).
 * To allow a function to modify its arguments, they must be passed by reference.
 * To have an argument to a function always passed by reference, prepend an ampersand (&)
 * to the argument name in the function definition:
 * Example #2 Passing function parameters by reference
 * <?php
 * function add_some_extra(&$string)
 * {
 *   $string .= 'and something extra.';
 * }
 * $str = 'This is a string, ';
 * add_some_extra($str);
 * echo $str;    // outputs 'This is a string, and something extra.'
 * ?>
 *
 * PH7 have introduced powerful extension including full type hinting,function overloading
 * complex agrument values.Please refer to the official documentation for more information
 * on these extension.
 */
static sxi32 GenStateCollectFuncArgsBody(ph7_vm_func *pFunc,ph7_gen_state *pGen,SyToken *pEnd,int bCtorCtx,int bAbstractCtx);
/*
 * A promoted property outside a constructor: php's compile fatal, raised only
 * once the file has parsed, so the list is read on (`function f( public $x, $y
 * $z )` is the `$z`) and a parse error after it displaces the refusal. Answers
 * SXRET_OK while the refusal is held, else the refusal's code.
 */
static sxi32 GenStatePromotionRefused(ph7_gen_state *pGen,sxu32 nLine,int bAbstractCtx)
{
	sxi32 rc = PH7_GenCompileError(pGen,E_ERROR,nLine,bAbstractCtx
		? "Cannot declare promoted property in an abstract constructor"
		: "Cannot declare promoted property outside a constructor");
	if( rc == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	if( pGen->bFatalHeld ){
		pGen->bFatalArmed = 1;
		return SXRET_OK;
	}
	return SXERR_SYNTAX;
}
/*
 * Whether pTok, the first token of a parameter's hook list, opens none: php
 * reads a hook's name (any identifier), its `&`, a member modifier (refused
 * later, by the hook compiler) or an attribute there, or the list's `}`.
 */
static int GenStateHookListOpenRefused(ph7_gen_state *pGen,SyToken *pTok)
{
	static const char *azMod[] = { "final", "abstract", "public", "protected", "private", "static", "readonly" };
	sxu32 n;
	if( pTok->nType & (PH7_TK_AMPER|PH7_TK_CCB) ){
		return 0;
	}
	if( (pTok->nType & PH7_TK_OP) && pTok->sData.nByte == 1 && pTok->sData.zString[0] == '&' ){
		return 0;
	}
	if( PH7_GenAttrKeyedTo(pGen,pTok) ){
		return 0;   /* `{ #[A] get` */
	}
	if( (pTok->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0 ){
		return 1;
	}
	if( PH7_ReservedWordKind(pTok) == PH7_RSV_NONE ){
		return 0;
	}
	for( n = 0 ; n < SX_ARRAYSIZE(azMod) ; n++ ){
		sxu32 nLen = (sxu32)SyStrlen(azMod[n]);
		if( pTok->sData.nByte == nLen && SyStrnicmp(pTok->sData.zString,azMod[n],nLen) == 0 ){
			return 0;
		}
	}
	return 1;
}
/*
 * The parameter list of pFunc. Its defaults compile before the function's own
 * block is entered, so the function they belong to is lent to the magic
 * constants (pSigFunc): `function f($x = __FUNCTION__)` is "f" in php.
 */
PH7_PRIVATE sxi32 GenStateCollectFuncArgs(ph7_vm_func *pFunc,ph7_gen_state *pGen,SyToken *pEnd,int bCtorCtx,int bAbstractCtx)
{
	ph7_vm_func *pSaved = pGen->pSigFunc;
	sxi32 rc;
	pGen->pSigFunc = pFunc;
	rc = GenStateCollectFuncArgsBody(pFunc,pGen,pEnd,bCtorCtx,bAbstractCtx);
	pGen->pSigFunc = pSaved;
	return rc;
}
/*
 * An attribute group inside a parameter read (`int #[A] $a`, `$a #[A] )`): php
 * names its `#[`, wanting the variable before the name and the list's `)` after
 * it. A default value's groups are its expression's to judge. pLast is the token
 * the parameter ended at (its comma, or the list's end).
 */
static int GenStateParamAttrStray(ph7_gen_state *pGen,SyToken *pParamStart,SyToken *pLast,SyToken *pEnd,sxi32 *pRc)
{
	SyToken *pScan;
	int bAfterVar = 0;
	for( pScan = pParamStart ; pScan <= pLast && pScan <= pEnd ; pScan++ ){
		/* (after a `?` or a `&` php's parser wants more than it lists) */
		const char *zWant = bAfterVar ? "\")\""
			: ( pScan > pParamStart && ( (pScan[-1].nType & PH7_TK_AMPER)
			  || ((pScan[-1].nType & PH7_TK_OP) && pScan[-1].sData.nByte == 1
			      && (pScan[-1].sData.zString[0] == '?' || pScan[-1].sData.zString[0] == '&')) ) ) ? 0
			: "variable";
		if( pScan > pParamStart && &pScan[-1] == pParamStart   /* (after a type it is an intersection's) */
		 && (pScan[-1].nType & PH7_TK_AMPER) && SySetUsed(&pGen->aTrivia) > 0
		 && PH7_GenAttrKeyedTo(pGen,pScan) ){
			/* `& #[A] $b`: php's scanner makes an `&` before no variable its other
			 * token, which no parameter takes -- named wanting the variable */
			*pRc = PH7_GenSyntaxError(pGen,&pScan[-1],"variable");
			return 1;
		}
		if( pScan > pParamStart && PH7_GenAttrStrayAt(pGen,pScan,zWant,pRc) ){
			return 1;
		}
		if( pScan->nType & PH7_TK_EQUAL ){
			break;
		}
		if( pScan->nType & PH7_TK_DOLLAR ){
			bAfterVar = 1;
			pScan++;   /* (the name after the `$`) */
		}
	}
	return 0;
}
static sxi32 GenStateCollectFuncArgsBody(ph7_vm_func *pFunc,ph7_gen_state *pGen,SyToken *pEnd,int bCtorCtx,int bAbstractCtx)
{
	ph7_vm_func_arg sArg; /* Current processed argument */
	SyToken *pIn;  /* Token stream */
	SyToken *pAmp; /* the by-reference `&` of the parameter being read */
	int bTyped;    /* ...and whether a type came before it */
	int bPromoRefused;   /* ...and whether its promotion was refused already */
	SyBlob sSig;         /* Function signature */
	char *zDup;          /* Copy of argument name */
	int bSeenVariadic = 0; /* a `...$x` was declared already: php refuses what follows */
	sxu32 nArgLine;      /* the line the current parameter starts on */
	SyToken *pParamStart;  /* ...and its first token */
	SyBlob sImplicit;    /* one byte per parameter: 1 for php's implicit-nullable form */
	sxi32 rc;

	pIn = pGen->pIn;
	SyBlobInit(&sSig,&pGen->pVm->sAllocator);
	SyBlobInit(&sImplicit,&pGen->pVm->sAllocator);
	pParamStart = 0;
	/* Process arguments one after one */
	for(;;){
		if( pIn >= pEnd ){
			/* No more arguments to process (the last one is screened here) */
			if( pIn == pEnd && SySetUsed(&pGen->aTrivia) > 0 && PH7_GenAttrKeyedTo(pGen,pEnd)
			 && (pParamStart == 0 || (pIn[-1].nType & PH7_TK_COMMA)) ){
				/* `f( #[A] )`, `f( $a, #[A] )`: a group opens a parameter, and php
				 * names the list's `)` standing where its variable belongs */
				rc = PH7_GenSyntaxError(pGen,pEnd,"variable");
				SyBlobRelease(&sSig);
				SyBlobRelease(&sImplicit);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			if( pParamStart && GenStateParamAttrStray(pGen,pParamStart,pIn,pEnd,&rc) ){
				SyBlobRelease(&sSig);
				SyBlobRelease(&sImplicit);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			break;
		}
		nArgLine = pIn->nLine;
		pParamStart = pIn;
		bTyped = 0;
		bPromoRefused = 0;
		SyZero(&sArg,sizeof(ph7_vm_func_arg));
		sArg.pFirstTok = pIn;
		SySetInit(&sArg.aByteCode,&pGen->pVm->sAllocator,sizeof(VmInstr));
		SySetInit(&sArg.aUnionAlts,&pGen->pVm->sAllocator,sizeof(ph7_type_alt));
		SySetInit(&sArg.aAttrs,&pGen->pVm->sAllocator,sizeof(ph7_attribute));
		SyStringInitFromBuf(&sArg.sTypeName,0,0);
		/* Parameter #[...] attributes: the group precedes the parameter's
		 * first token inside the main token stream */
		if( GenStateCollectAttrsFor(&(*pGen),pFunc,pIn,&sArg.aAttrs) == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		/* Parse the promotion-modifier RUN (constructor property promotion, PHP
		 * 8.0+; `readonly` 8.1, asymmetric `(set)` 8.4, `final` 8.4). php takes
		 * them as a SET in any order, and ANY of them promotes the parameter --
		 * `final int $x` alone is a public final property, exactly as `readonly
		 * int $x` alone is a public readonly one. The old fixed ladder read
		 * readonly, then a visibility, then readonly again, so a `final` anywhere
		 * fell through to the type parser as "syntax error, unexpected token
		 * final, expecting variable". */
		{
			int bReadonly = 0, bVisSeen = 0, bFinal = 0;
			sxi32 iVis = PH7_CLASS_PROT_PUBLIC;
			sxi32 iSetVisFlag = 0;
			int nSetTok = 0;   /* left unset when bNameHead skips the peek below */
			sxi32 nSetVis;
			SyToken *pModStart = pIn;
			/* php lexes `private\Q` as one T_NAME_QUALIFIED, so a modifier word a
			 * `\` follows is the head of a TYPE name and no modifier at all:
			 * `function f(private\Q $x)` is an ordinary parameter, not a promoted
			 * property outside a constructor. */
			int bNameHead = ( pIn + 1 < pEnd && (pIn[1].nType & PH7_TK_NSSEP)
				&& GenStateTokensGlued(pIn,&pIn[1]) );
			while( !bNameHead && pIn < pEnd ){
				if( GenStateIsReadonly(pIn) ){
					bReadonly = 1;
					pIn++;
					continue;
				}
				if( (pIn->nType & PH7_TK_KEYWORD) == 0 ){
					break;
				}
				nSetVis = GenStatePeekSetVisibility(pIn,pEnd,&nSetTok);
				if( nSetVis ){
					iSetVisFlag = GenStateSetVisFlag(nSetVis);
					bVisSeen = 1;
					pIn += nSetTok;
					continue;
				}
				{
					sxu32 nKw = (sxu32)SX_PTR_TO_INT(pIn->pUserData);
					if( nKw == PH7_TKWRD_PUBLIC || nKw == PH7_TKWRD_PROTECTED
					 || nKw == PH7_TKWRD_PRIVATE ){
						bVisSeen = 1;
						iVis = (nKw == PH7_TKWRD_PRIVATE) ? PH7_CLASS_PROT_PRIVATE
							: (nKw == PH7_TKWRD_PROTECTED) ? PH7_CLASS_PROT_PROTECTED
							: PH7_CLASS_PROT_PUBLIC;
					}else if( nKw == PH7_TKWRD_FINAL ){
						bFinal = 1;
					}else if( nKw != PH7_TKWRD_STATIC && nKw != PH7_TKWRD_ABSTRACT ){
						break; /* the type or the `$name` starts here */
					}
					pIn++;
				}
			}
			/* php's parser rules on the run, the class body's own: a PARAMETER is
			 * the target that takes neither static nor abstract. */
			if( pIn > pModStart ){
				rc = GenStateJudgeModifierRun(&(*pGen),pModStart,pIn,pEnd,GEN_MODTARGET_CPP);
				if( rc != SXRET_OK ){
					return rc;
				}
			}
			if( iSetVisFlag == PH7_CLASS_ATTR_PRIVATE_SET ){
				sArg.iFlags |= VM_FUNC_ARG_PRIV_SET;
			}else if( iSetVisFlag == PH7_CLASS_ATTR_PROTECTED_SET ){
				sArg.iFlags |= VM_FUNC_ARG_PROT_SET;
			}else if( iSetVisFlag == PH7_CLASS_ATTR_PUBLIC_SET ){
				sArg.iFlags |= VM_FUNC_ARG_PUB_SET;
			}
			if( bFinal ){
				sArg.iFlags |= VM_FUNC_ARG_FINAL;
			}
			if( bVisSeen || bReadonly || bFinal ){
				if( !bCtorCtx && pGen->nParseOnly == 0 ){
					/* (a read for the syntax alone goes on: php refuses this only
					 * once the list has parsed) */
					rc = GenStatePromotionRefused(pGen,pIn->nLine,bAbstractCtx);
					if( rc != SXRET_OK ){
						return rc;
					}
					bPromoRefused = 1;
				}else{
					sArg.iFlags |= VM_FUNC_ARG_PROMOTED;
					sArg.iPromoteVis = iVis;
					if( bReadonly ){
						sArg.iFlags |= VM_FUNC_ARG_READONLY;
					}
				}
			}
		}
		/* Parse optional type hint (single, nullable shorthand, or union) */
		if( pIn < pEnd && (pIn->nType & PH7_TK_DOLLAR) == 0
			&& (pIn->nType & PH7_TK_AMPER) == 0
			&& (pIn->nType & PH7_TK_ELLIPSIS) == 0 ){
			sxu32 nLineLocal = pIn->nLine;
			SyToken *pTypeStart = pIn;
			sxi32 iTFlags = 0;
			bTyped = 1;
			/* php's `?T` is T's own node with a flag set, so the line is T's */
			sArg.nLine = ( (pIn->nType & PH7_TK_OP) && pIn->sData.nByte == 1
				&& pIn->sData.zString[0] == '?' && pIn + 1 < pEnd ) ? pIn[1].nLine : nLineLocal;
			sxu32 nErrBefore = pGen->nErr;
			sxu32 nDropBefore = pGen->nParseOnlyFatal;
			pGen->pIn = pIn;
			rc = GenStateParseUnionTypeDecl(
				pGen, &sArg.nType, &sArg.sClass, &sArg.aUnionAlts,
				&iTFlags, &sArg.sTypeName,
				VM_FUNC_ARG_NULLABLE, VM_FUNC_ARG_UNION,
				/* bAllowVoid */ 0, /* bParamCtx */ 1, "variable",
						nLineLocal);
			pIn = pGen->pIn;
			if( rc == SXERR_SYNTAX && pGen->nParseOnly > 0 && pGen->nErr == nErrBefore
			 && pGen->nParseOnlyFatal > nDropBefore ){
				/* a grammar-only read (a hook list's `set(int|int $v)`): the type
				 * was read whole, the refusal is the compile's to make -- and the
				 * parameter is still a typed one */
				rc = SXRET_OK;
				if( SyStringLength(&sArg.sTypeName) == 0 ){
					sArg.sTypeName = pTypeStart->sData;
				}
			}
			if( rc == SXERR_SYNTAX && pGen->bFatalHeld && pGen->nErr > nErrBefore ){
				/* a type php refuses COMPILING (`never $p`, `void|int $p`): the
				 * parameter is read on, and a syntax error in the rest of the file
				 * is php's answer instead */
				pGen->bFatalArmed = 1;
				rc = SXRET_OK;
			}
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}else if( rc == SXERR_CORRUPT ){
				/* Error already reported by GenStateParseUnionTypeDecl */
				return SXERR_SYNTAX;
			}else if( rc == SXERR_SYNTAX ){
				if( pIn < pEnd ){
					/* a word the type cannot take: wanting the variable only where the
					 * type could have ended, before anything of it (`A|fn` and `?fn`
					 * want another type) */
					PH7_GenSyntaxError(pGen,pIn,pIn == pTypeStart ? "variable" : 0);
				}else{
					/* the list's `)` cut it short (`f( ? )`, `f( int| )`), or the
					 * end of the input did */
					PH7_GenSyntaxError(pGen,pEnd < pGen->pEnd ? pEnd : 0,0);
				}
				return SXERR_SYNTAX;
			}
			sArg.iFlags |= iTFlags;
		}
		if( pIn >= pEnd ){
			/* `f(?int)`: the list closes where php wanted the variable */
			rc = PH7_GenSyntaxError(pGen,pEnd,"variable");
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		pAmp = 0;
		if( pIn->nType & PH7_TK_AMPER ){
			/* Pass by reference,record that */
			sArg.iFlags |= VM_FUNC_ARG_BY_REF;
			pAmp = pIn;
			pIn++;
		}
		if( pIn < pEnd && (pIn->nType & PH7_TK_ELLIPSIS) ){
			/* Variadic parameter: ...$args */
			sArg.iFlags |= VM_FUNC_ARG_VARIADIC;
			pIn++;
		}
		if( pIn >= pEnd || (pIn->nType & PH7_TK_DOLLAR) == 0 || &pIn[1] >= pEnd || (pIn[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0
		 || !PH7_TokenFollowsDollar(&pIn[1]) ){
			/* No parameter name: php's parse error, at the token where its grammar
			 * wanted the variable -- the '$' that names nothing (`$$a`, a lone `$`),
			 * whatever stands there instead, or an `&` no variable follows, which is
			 * a token of its own to php's lexer. */
			SyToken *pBad = pIn < pEnd ? pIn : pEnd;   /* pEnd: the list's ')' */
			const char *zWant = "variable";
			if( pAmp && &pAmp[1] == pIn && (pIn >= pEnd || (pIn->nType & PH7_TK_DOLLAR) == 0) ){
				/* ...though after a TYPE php's grammar has no single thing to ask
				 * for, and names what followed the `&` with no expectation */
				if( bTyped ){
					zWant = 0;
				}else{
					pBad = pAmp;
				}
			}
			rc = PH7_GenSyntaxError(pGen,pBad,zWant);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( sArg.nLine == 0 ){
			sArg.nLine = pIn->nLine; /* untyped: php's parameter sits on its `$name` */
		}
		pIn++; /* Jump the dollar sign */
		/* Copy argument name */
		zDup = SyMemBackendStrDup(&pGen->pVm->sAllocator,SyStringData(&pIn->sData),SyStringLength(&pIn->sData));
		if( zDup == 0 ){
			PH7_GenCompileError(&(*pGen),E_ERROR,pIn->nLine,"PH7 engine is running out of memory");
			return SXERR_ABORT;
		}
		SyStringInitFromBuf(&sArg.sName,zDup,SyStringLength(&pIn->sData));
		pIn++;
		/* php's four refusals of a parameter LIST, made in php's order once the
		 * name is known, and each reported on the line the parameter STARTS on
		 * (its type or modifier, not its `$`): a name written twice, `$this`, a
		 * parameter after a variadic one, and a variadic one with a default.
		 * None of the four was checked at all: `function q(...$a, $b) {}`
		 * compiled and ran here where php stops at compile time, which is a
		 * program `php -l` refuses and `phl -l` passed. */
		{
			ph7_vm_func_arg *aPrev = (ph7_vm_func_arg *)SySetBasePtr(&pFunc->aArgs);
			sxu32 nPrev = SySetUsed(&pFunc->aArgs);
			int bRefused = 1;   /* MSVC cannot see that this implies rc was set: seed rc */
			sxu32 n;
			rc = SXRET_OK;
			for( n = 0; n < nPrev; n++ ){
				if( SyStringCmp(&aPrev[n].sName,&sArg.sName,SyMemcmp) == 0 ){
					break;
				}
			}
			if( PH7_VmIsAutoGlobal(SyStringData(&sArg.sName),SyStringLength(&sArg.sName)) ){
				/* php asks this first, before the redefinition: a parameter is a
				 * local that would shadow the superglobal, in every kind of
				 * signature -- abstract, interface and promoted ones included. */
				rc = PH7_GenCompileError(&(*pGen),E_ERROR,nArgLine,
					"Cannot re-assign auto-global variable %z",&sArg.sName);
			}else if( n < nPrev ){
				rc = PH7_GenCompileError(&(*pGen),E_ERROR,nArgLine,
					"Redefinition of parameter $%z",&sArg.sName);
			}else if( SyStringLength(&sArg.sName) == sizeof("this")-1
				&& SyMemcmp(SyStringData(&sArg.sName),"this",sizeof("this")-1) == 0 ){
				rc = PH7_GenCompileError(&(*pGen),E_ERROR,nArgLine,
					"Cannot use $this as parameter");
			}else if( bSeenVariadic ){
				rc = PH7_GenCompileError(&(*pGen),E_ERROR,nArgLine,
					"Only the last parameter can be variadic");
			}else if( (sArg.iFlags & VM_FUNC_ARG_VARIADIC) && pIn < pEnd && (pIn->nType & PH7_TK_EQUAL) ){
				rc = PH7_GenCompileError(&(*pGen),E_ERROR,nArgLine,
					"Variadic parameter cannot have a default value");
			}else{
				bRefused = 0;
				if( sArg.iFlags & VM_FUNC_ARG_VARIADIC ){
					bSeenVariadic = 1;
				}
			}
			if( bRefused ){
				if( rc == SXERR_ABORT ){
					return SXERR_ABORT;
				}
				if( (pGen->bFatalHeld || pGen->nParseOnly > 0) && pIn < pEnd
				 && (pIn->nType & (PH7_TK_EQUAL|PH7_TK_COMMA|PH7_TK_OCB)) == 0 ){
					/* php refuses the parameter compiling it, once the whole file
					 * parsed: a stray token after its name (`string $a $b`) is the
					 * file's error, named wanting the list's `)` -- a grammar-only
					 * read (`set ( $this $v )`) included */
					if( pGen->bFatalHeld ){
						pGen->bFatalArmed = 1;
					}
					rc = PH7_GenSyntaxError(&(*pGen),pIn,"\")\"");
					if( rc == SXERR_ABORT ){
						return SXERR_ABORT;
					}
					return SXERR_SYNTAX;
				}
				if( !pGen->bFatalHeld && pGen->nParseOnly == 0 ){
					return SXERR_SYNTAX;
				}
				/* ...and a held refusal lets the list be read on: a syntax error
				 * in a later parameter is php's answer instead */
				if( pGen->bFatalHeld ){
					pGen->bFatalArmed = 1;
				}
			}
		}
		if( pIn < pEnd ){
			if( pIn->nType & PH7_TK_EQUAL ){
				SyToken *pDefend;
				sxi32 iNest = 0;
				int bFuncSeen = 0; /* a closure's body brace is due at depth 0 */
				pIn++; /* Jump the equal sign */
				pDefend = pIn;
				/* Process the default value associated with this argument. It ends
				 * at a depth-0 ',' or at a depth-0 '{' that is no closure's body:
				 * that one opens the parameter's property hook list. */
				while( pDefend < pEnd ){
					if( (pDefend->nType & PH7_TK_COMMA) && iNest <= 0 ){
						break;
					}
					if( iNest <= 0 && (pDefend->nType & PH7_TK_KEYWORD)
						&& ( SX_PTR_TO_INT(pDefend->pUserData) == PH7_TKWRD_FUNCTION
						  || SX_PTR_TO_INT(pDefend->pUserData) == PH7_TKWRD_CLASS )
						&& !( pDefend > pIn && (pDefend[-1].nType & PH7_TK_OP) && pDefend[-1].pUserData
						   && ( ((const ph7_expr_op *)pDefend[-1].pUserData)->iOp == EXPR_OP_DC
						     || ((const ph7_expr_op *)pDefend[-1].pUserData)->iOp == EXPR_OP_ARROW
						     || ((const ph7_expr_op *)pDefend[-1].pUserData)->iOp == EXPR_OP_NULLSAFE_ARROW ) ) ){
						/* (after `::` a keyword names a member: `= self::function { get; }`) */
						/* (an anonymous class's body is a body too: `= new class {}`) */
						bFuncSeen = 1;
					}else if( iNest <= 0 && (pDefend->nType & PH7_TK_OCB)
					       && !( pDefend > pIn && (pDefend[-1].nType & PH7_TK_OP) && pDefend[-1].pUserData
					          && ( ((const ph7_expr_op *)pDefend[-1].pUserData)->iOp == EXPR_OP_DC
					            || ((const ph7_expr_op *)pDefend[-1].pUserData)->iOp == EXPR_OP_ARROW
					            || ((const ph7_expr_op *)pDefend[-1].pUserData)->iOp == EXPR_OP_NULLSAFE_ARROW ) ) ){
						/* (`= C::{"A"}`: a brace after a member operator names the
						 * member, and is the value's own) */
						if( !bFuncSeen ){
							break;
						}
						bFuncSeen = 0;
					}
					if( pDefend->nType & (PH7_TK_LPAREN/*'('*/|PH7_TK_OCB/*'{'*/|PH7_TK_OSB/*[*/) ){
						/* Increment nesting level */
						iNest++;
					}else if( pDefend->nType & (PH7_TK_RPAREN/*')'*/|PH7_TK_CCB/*'}'*/|PH7_TK_CSB/*]*/) ){
						/* Decrement nesting level */
						iNest--;
					}
					pDefend++;
				}
				if( pIn >= pDefend ){
					/* `f($a = )`: php's parse error at whatever stands where the value
					 * belongs (the list's `,` or `)`) */
					rc = PH7_GenEmptyValueError(pGen,pIn < pEnd ? pIn : pEnd);
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
				{
					/* A `;` in the value outside a closure's braces (`$a = 1 ; 2`,
					 * `$a = ;`): php's parser stops on it -- what stands before it is
					 * read first, a whole value wanting the list's `)` */
					SyToken *pSemi;
					sxi32 nBr = 0;
					for( pSemi = pIn ; pSemi < pDefend ; pSemi++ ){
						if( pSemi->nType & PH7_TK_OCB ){
							nBr++;
						}else if( (pSemi->nType & PH7_TK_CCB) && nBr > 0 ){
							nBr--;
						}else if( nBr == 0 && (pSemi->nType & PH7_TK_SEMI) ){
							break;
						}
					}
					if( pSemi < pDefend ){
						rc = pSemi > pIn ? PH7_GenProbeExprSyntax(&(*pGen),pIn,pSemi,"\")\"") : SXRET_OK;
						if( rc == SXRET_OK ){
							rc = PH7_GenSyntaxError(pGen,pSemi,pSemi > pIn ? "\")\"" : 0);
						}
						return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					}
				}
				/* Process default value */
				rc = GenStateProcessArgValue(&(*pGen),&sArg,pIn,pDefend);
				if( rc != SXRET_OK ){
					return rc;
				}
				/* php folds a typed parameter's default at compile time and refuses
				 * one its type does not hold (zend_compile_params). A plain
				 * parameter's null is the implicit-nullable form below; a PROMOTED
				 * one's is refused here like any other value. */
				if( (sArg.nType > 0 || (sArg.iFlags & VM_FUNC_ARG_UNION)) ){
					ph7_value sVal;
					PH7_MemObjInit(pGen->pVm,&sVal);
					if( PH7_ClassFoldDefault(pGen->pVm,&sArg.aByteCode,&sVal)
						&& ((sVal.iFlags & MEMOBJ_NULL) == 0 || (sArg.iFlags & VM_FUNC_ARG_PROMOTED)) ){
						SyBlob sMsg;
						if( (sVal.iFlags & MEMOBJ_REAL) && PH7_GenStateIsRealLiteral(pIn,pDefend) ){
							sVal.iFlags &= ~MEMOBJ_INT; /* `= 1.0` is a float to php */
						}
						/* php names a METHOD's self/parent by class; a closure's scope can
						 * be rebound, so it keeps the keyword. The base is linked only
						 * after the body compiles: lend it for the sentence. */
						ph7_class *pScope = pGen->iSigScope == PH7_SIGSCOPE_MEMBER ? pGen->pCurClass : 0;
						int bRefused;
						SyBlobInit(&sMsg,&pGen->pVm->sAllocator);
						if( pScope && pScope->pBase == 0 && pGen->pCurBase ){
							pScope->pBase = pGen->pCurBase;
							bRefused = VmArgDefaultRefusal(pGen->pVm,pScope,&sArg,&sVal,&sMsg);
							pScope->pBase = 0;
						}else{
							bRefused = VmArgDefaultRefusal(pGen->pVm,pScope,&sArg,&sVal,&sMsg);
						}
						if( bRefused ){
							SyBlobNullAppend(&sMsg);
							rc = PH7_GenCompileError(&(*pGen),E_ERROR,sArg.nLine,"%s",(const char *)SyBlobData(&sMsg));
							SyBlobRelease(&sMsg);
							if( rc == SXERR_ABORT || (!pGen->bFatalHeld && pGen->nParseOnly == 0) ){
								PH7_MemObjRelease(&sVal);
								return SXERR_ABORT;
							}
							/* php compiles the file once it has parsed: the refusal is held
							 * and the parse reads on, a syntax error after it speaking instead
							 * (a parse-only probe never raised it: it reads on as well, where
							 * an abort ended its caller in silence) */
							if( pGen->bFatalHeld ){
								pGen->bFatalArmed = 1;
							}
						}else{
							SyBlobRelease(&sMsg);
						}
						if( !bRefused && VmArgDefaultWidens(&sArg,&sVal) ){
							/* php stores the int it let into a float AS a float, so the
							 * default itself (reflection, the export) reads float(1):
							 * cast it ahead of the trailing DONE. */
							VmInstr *pDone = (VmInstr *)SySetPeek(&sArg.aByteCode);
							if( pDone && pDone->iOp == PH7_OP_DONE ){
								VmInstr sDone = *pDone;
								pDone->iOp = PH7_OP_CVT_REAL;
								pDone->iP1 = 0;
								pDone->iP2 = 0;
								pDone->p3 = 0;
								pDone->nAux = 0;
								pDone->nSite = 0;
								SySetPut(&sArg.aByteCode,(const void *)&sDone);
							}
						}
					}
					PH7_MemObjRelease(&sVal);
				}
				/* PHP rule: a typed parameter whose default is the literal `null`
				 * (`C $c = null`, `int $x = null`, `A|B $x = null`) is implicitly
				 * nullable — an explicit null is accepted even though the type isn't
				 * written `?T`. Detect the single-token `null` default here so the VM
				 * arg-type check lets null through. */
				if( (sArg.nType > 0 || (sArg.iFlags & VM_FUNC_ARG_UNION))
					&& (sArg.iFlags & VM_FUNC_ARG_NULLABLE) == 0
					&& &pIn[1] == pDefend
					&& pIn->nType & (PH7_TK_ID|PH7_TK_KEYWORD)
					&& pIn->sData.nByte == sizeof("null")-1
					&& SyStrnicmp(SyStringData(&pIn->sData),"null",sizeof("null")-1) == 0 ){
					/* php 8.4 DEPRECATED the implicit-nullable form (`int $x = null`
					 * without the `?`). PHL targets php's *non-deprecated* surface and
					 * rejects it outright — the explicit `?int` must be written.
					 * `mixed $x = null` is fine: mixed already includes null (explicit
					 * ?T / T|null are already excluded via VM_FUNC_ARG_NULLABLE above). */
					int bMixed = sArg.sClass.nByte == sizeof("mixed")-1
						&& SyStrnicmp(SyStringData(&sArg.sClass),"mixed",sizeof("mixed")-1) == 0;
					if( bMixed || pGen->bDeclCheck ){
						/* A deferred declaration's check compile leaves this refusal to
						 * the real compile: php only deprecates the form, so it must not
						 * stop a file whose polyfill branch never runs. */
						sArg.iFlags |= VM_FUNC_ARG_NULLABLE;
						if( !bMixed ){
							sxu32 iAt = SySetUsed(&pFunc->aArgs);
							while( SyBlobLength(&sImplicit) <= iAt ){
								SyBlobAppend(&sImplicit,"",1);
							}
							((char *)SyBlobData(&sImplicit))[iAt] = 1;
						}
					}else{
						const char *zSep = "";
						SyString sCls = { "", 0 };
						if( (pFunc->iFlags & VM_FUNC_CLASS_METHOD) && pFunc->pUserData ){
							sCls = ((ph7_class *)pFunc->pUserData)->sDisp;
							zSep = "::";
						}
						if( PH7_GenCompileError(&(*pGen),E_ERROR,pIn->nLine,
							"%z%s%z(): Cannot use null as the default for non-nullable parameter $%z; write the explicit ?T type instead",
							&sCls,zSep,
							/* a closure is php's `{closure:...}`, not its internal name */
							SyStringLength(&pFunc->sClosureName) > 0 ? &pFunc->sClosureName : &pFunc->sName,
							&sArg.sName) == SXERR_ABORT ){
							return SXERR_ABORT;
						}
						/* A compile refusal, raised once the file has parsed: the
						 * declaration is read on (as nullable), and a syntax error
						 * further on is the answer -- aborting here also ended a
						 * parse-only probe's caller in silence, with nothing said */
						if( pGen->bFatalHeld ){
							pGen->bFatalArmed = 1;
						}
						sArg.iFlags |= VM_FUNC_ARG_NULLABLE;
					}
				}
				/* Point beyond the default value */
				pIn = pDefend;
			}
			if( pIn < pEnd && (pIn->nType & PH7_TK_OCB) ){
				/* php 8.4: a hook list makes the parameter a promoted property
				 * whether or not a modifier says so (a public one when none
				 * does). The list is the property's, so the class compiler
				 * compiles it once it has minted the property; here it is only
				 * delimited. */
				SyToken *pClose;
				if( &pIn[1] < pEnd && GenStateHookListOpenRefused(pGen,&pIn[1]) ){
					/* `$a { , $b`: a hook list opens with a hook's name, its `&`, a
					 * modifier or an attribute -- php's parser names anything else,
					 * before any refusal of the promotion itself */
					rc = PH7_GenSyntaxError(pGen,&pIn[1],"identifier");
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
				if( (sArg.iFlags & VM_FUNC_ARG_PROMOTED) == 0 && !bCtorCtx ){
					if( !bPromoRefused ){
						rc = GenStatePromotionRefused(pGen,pIn->nLine,bAbstractCtx);
						if( rc != SXRET_OK ){
							return rc;
						}
					}
				}else if( (sArg.iFlags & VM_FUNC_ARG_PROMOTED) == 0 ){
					sArg.iFlags |= VM_FUNC_ARG_PROMOTED;
					sArg.iPromoteVis = PH7_CLASS_PROT_PUBLIC;
				}
				sArg.pHooks = pIn;
				PH7_DelimitNestedTokens(&pIn[1],pEnd,PH7_TK_OCB,PH7_TK_CCB,&pClose);
				if( pClose >= pEnd ){
					/* Nothing closes the list in the parameter's reach: php reads its
					 * hooks until one refuses a token (`{ get , $b )`), and at the
					 * input's end the scanner names the `{` */
					SyToken *pBase = (SyToken *)SySetBasePtr(pGen->pTokenSet);
					rc = PH7_GenScanHookList(pGen,&pIn[1],pEnd);
					if( rc == SXRET_OK || pEnd < &pBase[SySetUsed(pGen->pTokenSet)] ){
						if( rc == SXRET_OK ){
							rc = PH7_GenSyntaxError(pGen,pEnd < &pBase[SySetUsed(pGen->pTokenSet)] ? pEnd : 0,0);
						}
						return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					}
					rc = (pGen->bChunkAtEof && pGen->nChunkEofLine > pIn->nLine)
						? PH7_GenCompileError(pGen,E_PARSE,pGen->nChunkEofLine,"Unclosed '{' on line %u",pIn->nLine)
						: PH7_GenCompileError(pGen,E_PARSE,pIn->nLine,"Unclosed '{'");
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
				pIn = &pClose[1];
			}
			if( GenStateParamAttrStray(pGen,pParamStart,pIn,pEnd,&rc) ){
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			if( pIn < pEnd && (pIn->nType & PH7_TK_COMMA) == 0 ){
				/* `f($a $b)`: php's parse error at the token after the parameter */
				rc = PH7_GenSyntaxError(pGen,pIn,"\")\"");
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			pIn++; /* Jump the trailing comma */
		}
		/* Append argument signature */
		if( sArg.nType > 0 ){
			if( SyStringLength(&sArg.sClass) > 0 ){
				/* Class name — prefix with 'o' so generic object hint is a prefix match */
				int marker = 'o';
				SyBlobAppend(&sSig,(const void *)&marker,sizeof(char));
				SyBlobAppend(&sSig,SyStringData(&sArg.sClass),SyStringLength(&sArg.sClass));
			}else{
				int c;
				c = 'n'; /* cc warning */
				/* Type leading character */
				switch(sArg.nType){
				case MEMOBJ_HASHMAP:
					/* Hashmap aka 'array' */
					c = 'h';
					break;
				case MEMOBJ_INT:
					/* Integer */
					c = 'i';
					break;
				case MEMOBJ_BOOL:
					/* Bool */
					c = 'b';
					break;
				case MEMOBJ_REAL:
					/* Float */
					c = 'f';
					break;
				case MEMOBJ_STRING:
					/* String */
					c = 's';
					break;
				case MEMOBJ_OBJ:
					/* Object */
					c = 'o';
					break;
				default:
					break;
				}
				SyBlobAppend(&sSig,(const void *)&c,sizeof(char));
			}
		}else{
			/* No type is associated with this parameter which mean
			 * that this function is not condidate for overloading.
			 */
			SyBlobRelease(&sSig);
		}
		/* php's attribute placement rules, once the promotion modifiers are read:
		 * a PROMOTED parameter is a property as well, so `#[\Override] public $p`
		 * in a constructor signature is accepted here and judged as the property
		 * claim it is -- while php still NAMES the target "parameter". */
		if( GenStateCheckAttrPlacement(&(*pGen),&sArg.aAttrs,sArg.nLine,32,
				(sArg.iFlags & VM_FUNC_ARG_PROMOTED) ? (32|8) : 32,0,0) == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		/* Save in the argument set */
		SySetPut(&pFunc->aArgs,(const void *)&sArg);
	}
	{
		/*
		 * php drops the default of every parameter ahead of the last REQUIRED
		 * one: it is compiled as required, so it cannot be omitted even by name,
		 * and Reflection reports no default for it. Each such default is
		 * deprecated -- all but php's implicit-nullable `T $x = null`, which is
		 * that form's own deprecation.
		 */
		ph7_vm_func_arg *aArgs = (ph7_vm_func_arg *)SySetBasePtr(&pFunc->aArgs);
		sxu32 nArg = SySetUsed(&pFunc->aArgs),i,iLast = 0;
		int bAny = 0;
		for( i = 0 ; i < nArg ; ++i ){
			if( SySetUsed(&aArgs[i].aByteCode) == 0 && !(aArgs[i].iFlags & VM_FUNC_ARG_VARIADIC) ){
				iLast = i;
				bAny = 1;
			}
		}
		for( i = 0 ; bAny && i < iLast ; ++i ){
			if( SySetUsed(&aArgs[i].aByteCode) == 0 ){
				continue;
			}
			if( !(i < SyBlobLength(&sImplicit) && ((const char *)SyBlobData(&sImplicit))[i]) ){
				SyString sCls = { "", 0 };
				const char *zSep = "";
				SyString *pName = &pFunc->sName;
				if( SyStringLength(&pFunc->sClosureName) > 0 ){
					pName = &pFunc->sClosureName;
				}else if( (pFunc->iFlags & VM_FUNC_CLASS_METHOD) && pFunc->pUserData ){
					sCls = ((ph7_class *)pFunc->pUserData)->sDisp;
					zSep = "::";
				}
				if( PH7_GenCompileError(&(*pGen),8192 /* E_DEPRECATED */,aArgs[i].nLine,
						"%z%s%z(): Optional parameter $%z declared before required parameter $%z "
						"is implicitly treated as a required parameter",
						&sCls,zSep,pName,&aArgs[i].sName,&aArgs[iLast].sName) == SXERR_ABORT ){
					return SXERR_ABORT;
				}
			}
			SySetReset(&aArgs[i].aByteCode);
		}
	}
	if( SyBlobLength(&sSig) > 0 ){
		/* Save function signature */
		SyStringInitFromBuf(&pFunc->sSignature,SyBlobData(&sSig),SyBlobLength(&sSig));
	}
	return SXRET_OK;
}
/*
 * ROOT C helper: from a `function`/`fn` keyword token, skip past the whole nested
 * function/closure/arrow body so a `yield` inside it is NOT counted as belonging to
 * the enclosing function. Returns the token just past the nested construct.
 */
static SyToken * GenStateSkipNestedFunc(SyToken *pIn, SyToken *pEnd)
{
	sxi32 iParen = 0;
	pIn++; /* past 'function'/'fn' */
	/* Advance to the body's opening '{', ignoring any '{' that could appear inside a
	 * parenthesised signature (e.g. a `new class {}` parameter default). Stop early on a
	 * ';' at paren-depth 0 (an abstract/interface method has no body). */
	while( pIn < pEnd ){
		sxu32 t = pIn->nType;
		if( t & PH7_TK_LPAREN ){ iParen++; }
		else if( t & PH7_TK_RPAREN ){ iParen--; }
		else if( (t & PH7_TK_OCB) && iParen <= 0 ){ break; }
		else if( (t & PH7_TK_SEMI) && iParen <= 0 ){ return pIn; }
		pIn++;
	}
	if( pIn >= pEnd ){ return pIn; }
	/* pIn at the body '{' — skip the balanced brace block. */
	{
		sxi32 d = 0;
		while( pIn < pEnd ){
			sxu32 t = pIn->nType;
			if( t & PH7_TK_OCB ){ d++; }
			else if( t & PH7_TK_CCB ){ d--; if( d <= 0 ){ pIn++; break; } }
			pIn++;
		}
	}
	return pIn;
}
/*
 * ROOT C helper: from an `fn` keyword token, skip the whole arrow function -- its
 * signature, its optional return type and the single expression that is its body.
 * The body ends where the expression parser would end it: a `,` or `;` at nesting
 * depth zero, or a closer that would unbalance the group the arrow sits in.
 */
static SyToken * GenStateSkipArrowBody(SyToken *pIn, SyToken *pEnd)
{
	sxi32 iNest = 0;
	pIn++; /* past 'fn' */
	/* The signature: skip the balanced `( … )`. Only an optional `&` can stand
	 * between `fn` and the `(`, so anything that ends a statement or a block first
	 * means this was never an arrow function -- stop rather than run off into the
	 * enclosing body, where a real `yield` would then go unseen. */
	while( pIn < pEnd && (pIn->nType & PH7_TK_LPAREN) == 0 ){
		if( pIn->nType & (PH7_TK_SEMI|PH7_TK_OCB|PH7_TK_CCB) ){ return pIn; }
		pIn++;
	}
	while( pIn < pEnd ){
		sxu32 t = pIn->nType;
		if( t & PH7_TK_LPAREN ){ iNest++; }
		else if( t & PH7_TK_RPAREN ){ iNest--; if( iNest <= 0 ){ pIn++; break; } }
		pIn++;
	}
	/* The `=>` that opens the body (a return type may sit before it). */
	while( pIn < pEnd && (pIn->nType & PH7_TK_ARRAY_OP) == 0 ){
		if( pIn->nType & (PH7_TK_SEMI|PH7_TK_CCB) ){ return pIn; }
		pIn++;
	}
	if( pIn < pEnd ){ pIn++; } /* past '=>' */
	/* The body expression. */
	iNest = 0;
	while( pIn < pEnd ){
		sxu32 t = pIn->nType;
		if( t & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){ iNest++; }
		else if( t & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
			if( iNest <= 0 ){ break; }
			iNest--;
		}else if( (t & (PH7_TK_COMMA|PH7_TK_SEMI)) && iNest <= 0 ){
			break;
		}
		pIn++;
	}
	return pIn;
}
/*
 * ROOT C helper: does the function body about to be compiled (pGen->pIn at its opening
 * '{') contain a `yield`/`yield from` at THIS function's own level (i.e. is it a
 * generator)? Nested function/closure bodies are skipped so their yields don't count.
 * Used to gate inline try/catch/finally compilation: only generators need it (so a
 * `yield` inside a catch/finally can suspend); every other function keeps the legacy
 * detached-mini-program path untouched.
 */
/*
 * Case-insensitive match of a (possibly '\'-prefixed) name against the
 * Generator-supertype whitelist: Generator, Iterator, Traversable, iterable,
 * mixed, object.
 */
static int GenStateGenRetNameOk(const char *zName,sxu32 nName)
{
	static const struct { const char *zName; sxu32 nLen; } aOk[] = {
		{"Generator",9},{"Iterator",8},{"Traversable",11},
		{"iterable",8},{"mixed",5},{"object",6}
	};
	sxu32 i;
	if( nName > 0 && zName[0] == '\\' ){
		zName++;
		nName--;
	}
	for( i = 0; i < SX_ARRAYSIZE(aOk); i++ ){
		if( nName == aOk[i].nLen && SyStrnicmp(zName,aOk[i].zName,nName) == 0 ){
			return 1;
		}
	}
	return 0;
}
/*
 * One atom of a generator's declared return type: is it a supertype of
 * Generator? php 8 accepts Generator, Iterator, Traversable, iterable,
 * mixed and object (nullability is irrelevant — it only widens). A class
 * atom is accepted when its raw name matches OR its use-import/namespace
 * resolution (GenStateResolveName) matches — so `use Generator as Gen;
 * function g(): Gen` compiles like php. Raw-first is deliberately LENIENT:
 * the parser strips a leading `\`, so inside `namespace Foo;` a
 * fully-qualified `\Generator` (php: accept) and a bare `Generator`
 * (php: reject as Foo\Generator) are indistinguishable here — we accept
 * both rather than fatal on valid code (a recorded divergence).
 */
static int GenStateGenRetAtomOk(ph7_gen_state *pGen,sxu32 nType,const SyString *pName)
{
	if( nType == MEMOBJ_OBJ ){
		return 1; /* bare `object` */
	}
	if( nType != SXU32_HIGH ){
		return 0; /* scalar/array/void/never/null/... */
	}
	if( GenStateGenRetNameOk(pName->zString,pName->nByte) ){
		return 1;
	}
	/* Not a whitelist name as written — try the compile-time resolution
	 * (use-import aliases; namespace prefix). `use Iterator as It;` must
	 * compile; a userland `MyIter` resolves to [Ns\]MyIter and still fails,
	 * matching php (a subinterface is not a SUPERtype of Generator). */
	{
		SyBlob sFQN;
		int bOk;
		SyBlobInit(&sFQN,&pGen->pVm->sAllocator);
		GenStateResolveName(pGen,pName,&sFQN);
		bOk = GenStateGenRetNameOk((const char *)SyBlobData(&sFQN),(sxu32)SyBlobLength(&sFQN));
		SyBlobRelease(&sFQN);
		return bOk;
	}
}
/*
 * php 8: a generator function may only declare a return type that is a
 * supertype of Generator, alone or as a union alternative; an intersection
 * group qualifies only if every member does. Anything else is php's exact
 * compile-time fatal "Generator return type must be a supertype of
 * Generator, %s given" (byte-matched vs php 8.5.7; the type text is the
 * canonical-order sReturnTypeName). Without this check the declared type
 * used to leak into the BODY's completion OP_DONE via the ctx resume paths
 * and threw a spurious runtime TypeError instead (see VmStartCtx/VmResumeCtx).
 */
PH7_PRIVATE sxi32 GenStateValidateGeneratorReturnType(ph7_gen_state *pGen,ph7_vm_func *pFunc)
{
	int bOk = 0;
	sxu32 nLine;
	sxi32 rc;
	if( pFunc->nReturnType < 1 && SySetUsed(&pFunc->aReturnUnion) < 1 ){
		return SXRET_OK; /* untyped: nothing to validate */
	}
	if( SySetUsed(&pFunc->aReturnUnion) > 0 ){
		ph7_type_alt *aAlt = (ph7_type_alt *)SySetBasePtr(&pFunc->aReturnUnion);
		sxu32 n = SySetUsed(&pFunc->aReturnUnion);
		sxu32 i,j;
		for( i = 0; i < n && !bOk; i++ ){
			int bGroupOk;
			if( i > 0 && aAlt[i].nGroup == aAlt[i-1].nGroup ){
				continue; /* group already judged at its first member (ids are contiguous) */
			}
			bGroupOk = 1;
			for( j = i; j < n && aAlt[j].nGroup == aAlt[i].nGroup; j++ ){
				if( !GenStateGenRetAtomOk(&(*pGen),aAlt[j].nType,&aAlt[j].sClass) ){
					bGroupOk = 0;
					break;
				}
			}
			bOk = bGroupOk;
		}
	}else{
		bOk = GenStateGenRetAtomOk(&(*pGen),pFunc->nReturnType,&pFunc->sReturnClass);
	}
	if( bOk ){
		return SXRET_OK;
	}
	/* This validator runs at the end of GenStateCompileFuncBody, after the
	 * body's tokens (>= the '{...}') were consumed, so pIn[-1] is always a
	 * token of this stream — its line is the function's closing brace. php
	 * reports the SIGNATURE line instead; the drift is the error-
	 * fidelity class (recorded), pending a decl-line field on ph7_vm_func. */
	nLine = pGen->pIn[-1].nLine;
	{
		SyString sGiven = pFunc->sReturnTypeName;
		if( sGiven.nByte < 1 ){
			sGiven = pFunc->sReturnClass;
		}
		rc = PH7_GenCompileError(&(*pGen),E_ERROR,nLine,
			"Generator return type must be a supertype of Generator, %z given",&sGiven);
	}
	return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
}
/* Whether the `yield` at pTok is a member's NAME (`$this->yield(...)`, `C::yield()`),
 * which opens no yield. */
static int GenStateYieldIsMemberName(const SyToken *pTok,const SyToken *pFloor)
{
	const SyToken *pPrev = &pTok[-1];
	if( pTok <= pFloor || (pPrev->nType & PH7_TK_OP) == 0 ){
		return 0;
	}
	return (pPrev->sData.nByte == 2 && (SyMemcmp(pPrev->sData.zString,"->",2) == 0 || SyMemcmp(pPrev->sData.zString,"::",2) == 0))
		|| (pPrev->sData.nByte == 3 && SyMemcmp(pPrev->sData.zString,"?->",3) == 0);
}
static int GenStateFuncBodyHasYield(ph7_gen_state *pGen)
{
	SyToken *pIn = pGen->pIn;   /* expected at the body's opening '{' */
	SyToken *pEnd = pGen->pEnd;
	sxi32 iDepth = 0;
	int bStarted = 0;
	while( pIn < pEnd ){
		sxu32 t = pIn->nType;
		if( t & PH7_TK_OCB ){ iDepth++; bStarted = 1; pIn++; continue; }
		if( t & PH7_TK_CCB ){ iDepth--; pIn++; if( bStarted && iDepth <= 0 ){ break; } continue; }
		if( t & PH7_TK_KEYWORD ){
			int kw = SX_PTR_TO_INT(pIn->pUserData);
			if( kw == PH7_TKWRD_YIELD && !GenStateYieldIsMemberName(pIn,pGen->pIn) ){ return TRUE; }
			if( kw == PH7_TKWRD_FUNCTION ){ pIn = GenStateSkipNestedFunc(pIn,pEnd); continue; }
			/* An arrow body is a single EXPRESSION, but php takes a `yield` in one --
			 * `fn() => yield 7` is a generator, whose yield belongs to the ARROW. Skip
			 * it, or the enclosing function would be classified a generator by a yield
			 * that is not its own. */
			if( kw == PH7_TKWRD_FN ){ pIn = GenStateSkipArrowBody(pIn,pEnd); continue; }
		}
		pIn++;
	}
	return FALSE;
}
/*
 * TRUE when a `yield` in [pIn, pEnd) belongs to the function being compiled: one
 * inside a nested `function`/`fn` is that function's own and is skipped.
 */
PH7_PRIVATE int GenStateRangeHasOwnYield(SyToken *pIn, SyToken *pEnd)
{
	SyToken *pFloor = pIn;
	while( pIn < pEnd ){
		if( pIn->nType & PH7_TK_KEYWORD ){
			int kw = SX_PTR_TO_INT(pIn->pUserData);
			if( kw == PH7_TKWRD_YIELD && !GenStateYieldIsMemberName(pIn,pFloor) ){ return TRUE; }
			if( kw == PH7_TKWRD_FUNCTION ){ pIn = GenStateSkipNestedFunc(pIn,pEnd); continue; }
			if( kw == PH7_TKWRD_FN ){ pIn = GenStateSkipArrowBody(pIn,pEnd); continue; }
		}
		pIn++;
	}
	return FALSE;
}
/*
 * Compile function [i.e: standard function, annonymous function or closure ] body.
 * Return SXRET_OK on success. Any other return value indicates failure
 * and this routine takes care of generating the appropriate error message.
 */
PH7_PRIVATE sxi32 GenStateCompileFuncBody(
	ph7_gen_state *pGen,  /* Code generator state */
	ph7_vm_func *pFunc    /* Function state */
	)
{
	SySet *pInstrContainer; /* Instruction container */
	GenBlock *pBlock;
	sxu32 nGotoOfft;
	sxi32 rc;
	int bGenTypeChecked = 0;   /* the generator's return type was judged before the body */
	/* Attach the new function */
	rc = GenStateEnterBlock(&(*pGen),GEN_BLOCK_PROTECTED|GEN_BLOCK_FUNC,PH7_VmInstrLength(pGen->pVm),pFunc,&pBlock);
	if( rc != SXRET_OK ){
		PH7_GenCompileError(&(*pGen),E_ERROR,1,"PH7 engine is running out-of-memory");
		/* Don't worry about freeing memory, everything will be released shortly */
		return SXERR_ABORT;
	}
	nGotoOfft = SySetUsed(&pGen->aGoto);
	/* Swap bytecode containers */
	pInstrContainer = PH7_VmGetByteCodeContainer(pGen->pVm);
	PH7_VmSetByteCodeContainer(pGen->pVm,&pFunc->aByteCode);
	/* Emit constructor property promotion prologue:
	 *   $this->NAME = $NAME;
	 * for each promoted parameter. Runtime typed-property store enforcement
	 * happens through the normal PH7_OP_MEMBER/PH7_OP_STORE path. */
	{
		sxu32 nArg = SySetUsed(&pFunc->aArgs);
		sxu32 i;
		for( i = 0; i < nArg; i++ ){
			ph7_vm_func_arg *pArg = (ph7_vm_func_arg *)SySetAt(&pFunc->aArgs,i);
			char *zSrc;
			sxu32 nSrc,nName;
			SySet sToken;
			SyToken *pTmpIn,*pTmpEnd;
			sxi32 rcPromote;
			if( (pArg->iFlags & VM_FUNC_ARG_PROMOTED) == 0 ){
				continue;
			}
			/* Build "$this->NAME = $NAME" in a buffer owned by the VM allocator.
			 * Tokens keep pointers into this buffer (identifier names are not
			 * copied), so it must outlive the function — never free it. The
			 * buffer is null-terminated because PH7_OP_LOAD reads the variable
			 * name via SyStrlen() on the token's sData pointer. */
			/* A by-REFERENCE parameter promotes into a property bound to the
			 * argument (`public array &$a`): `$this->NAME = &$NAME` */
			int bRefPromote = (pArg->iFlags & VM_FUNC_ARG_BY_REF) != 0;
			nName = SyStringLength(&pArg->sName);
			nSrc = (sizeof("$this->") - 1) + nName + (sizeof(" = $") - 1) + nName + (bRefPromote ? 1 : 0);
			zSrc = (char *)SyMemBackendAlloc(&pGen->pVm->sAllocator,nSrc + 1);
			if( zSrc == 0 ){
				PH7_VmSetByteCodeContainer(pGen->pVm,pInstrContainer);
				GenStateLeaveBlock(&(*pGen),0);
				PH7_GenCompileError(pGen,E_ERROR,1,"PH7 engine is running out of memory");
				return SXERR_ABORT;
			}
			{
				char *z = zSrc;
				SyMemcpy("$this->",z,sizeof("$this->")-1);
				z += sizeof("$this->")-1;
				SyMemcpy(SyStringData(&pArg->sName),z,nName);
				z += nName;
				if( bRefPromote ){
					SyMemcpy(" = &$",z,sizeof(" = &$")-1);
					z += sizeof(" = &$")-1;
				}else{
					SyMemcpy(" = $",z,sizeof(" = $")-1);
					z += sizeof(" = $")-1;
				}
				SyMemcpy(SyStringData(&pArg->sName),z,nName);
				z += nName;
				*z = 0;
			}
			SySetInit(&sToken,&pGen->pVm->sAllocator,sizeof(SyToken));
			/* On the parameter's line: a set hook can refuse this write, and
			 * php reports it there. */
			PH7_TokenizePHP(zSrc,nSrc,pArg->nLine ? pArg->nLine : 1,&sToken,0);
			pTmpIn = pGen->pIn;
			pTmpEnd = pGen->pEnd;
			pGen->pIn = (SyToken *)SySetBasePtr(&sToken);
			pGen->pEnd = &pGen->pIn[SySetUsed(&sToken)];
			rcPromote = PH7_CompileExpr(&(*pGen),0,0);
			pGen->pIn = pTmpIn;
			pGen->pEnd = pTmpEnd;
			SySetRelease(&sToken);
			if( rcPromote == SXERR_ABORT ){
				PH7_VmSetByteCodeContainer(pGen->pVm,pInstrContainer);
				GenStateLeaveBlock(&(*pGen),0);
				return SXERR_ABORT;
			}
			/* Discard the assignment result — this is a statement expression. */
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_POP,1,0,0,0);
		}
	}
	/* ROOT C: detect a generator (yield at this function's own level) BEFORE compiling
	 * the body, so try/catch/finally inside it compile inline (yield-in-catch/finally
	 * suspends correctly). Saved/restored so a nested non-generator closure inside a
	 * generator — and vice versa — is classified independently. */
	{
		sxi8 bSavedGen = pGen->bInGenerator;
		/* ...and so is the frameless-arguments mark: a closure written in the
		 * arguments of a frameless call is a body of its own. */
		int bSavedFl = pGen->bInFramelessNsArgs;
		pGen->bInGenerator = (sxi8)GenStateFuncBodyHasYield(&(*pGen));
		pGen->bInFramelessNsArgs = 0;
		if( pGen->bInGenerator ){
			/* php judges a generator's return type before its body compiles: a
			 * refusal there comes first (held, so a parse error in the body still
			 * takes its place) */
			bGenTypeChecked = 1;
			if( SXERR_ABORT == GenStateValidateGeneratorReturnType(&(*pGen),pFunc) ){
				return SXERR_ABORT;
			}
			if( pGen->bFatalHeld ){
				pGen->bFatalArmed = 1;
			}
		}
		/* Compile the body */
		PH7_CompileBlock(&(*pGen),0);
		pGen->bInGenerator = bSavedGen;
		pGen->bInFramelessNsArgs = bSavedFl;
	}
	/* Fix exception jumps now the destination is resolved */
	GenStateFixJumps(pGen->pCurrent,PH7_OP_THROW,PH7_VmInstrLength(pGen->pVm));
	/* Emit the final return if not yet done */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_DONE,0,0,0,0);
	/* Fix gotos jumps now the destination is resolved */
	if( SXERR_ABORT == GenStateFixGoto(&(*pGen),nGotoOfft) ){
		rc = SXERR_ABORT;
	}
	SySetTruncate(&pGen->aGoto,nGotoOfft);
	/* Restore the default container */
	PH7_VmSetByteCodeContainer(pGen->pVm,pInstrContainer);
	/* Leave function block */
	GenStateLeaveBlock(&(*pGen),0);
	if( rc == SXERR_ABORT ){
		/* Don't worry about freeing memory, everything will be released shortly */
		return SXERR_ABORT;
	}
	/* Scan for yield opcodes to detect generator functions */
	{
		VmInstr *aInstr = (VmInstr *)SySetBasePtr(&pFunc->aByteCode);
		sxu32 i;
		for( i = 0; i < SySetUsed(&pFunc->aByteCode); i++ ){
			if( aInstr[i].iOp == PH7_OP_YIELD || aInstr[i].iOp == PH7_OP_YIELD_FROM ){
				pFunc->iFlags |= VM_FUNC_GENERATOR;
				break;
			}
		}
	}
	if( (pFunc->iFlags & VM_FUNC_GENERATOR) && !bGenTypeChecked ){
		/* php-exact definition-time check; see the helper's block comment. */
		if( SXERR_ABORT == GenStateValidateGeneratorReturnType(&(*pGen),pFunc) ){
			return SXERR_ABORT;
		}
	}
	/* This body is finished: the emit container has been restored above, so nothing
	 * appends to it again, and the doubling slack it is holding -- up to as much as
	 * it uses -- is dead for the rest of the process. The execution paths re-read
	 * SySetBasePtr on every invocation, and the first invocation cannot precede this
	 * point, so moving the buffer here is invisible to them. */
	SySetShrinkToFit(&pFunc->aByteCode);
	/* All done, function body compiled */
	return SXRET_OK;
}
/*
 * Compile a PHP function whether is a Standard or Annonymous function.
 * According to the PHP language reference manual.
 *  Function names follow the same rules as other labels in PHP. A valid function name
 *  starts with a letter or underscore, followed by any number of letters, numbers, or
 *  underscores. As a regular expression, it would be expressed thus:
 *     [a-zA-Z_\x7f-\xff][a-zA-Z0-9_\x7f-\xff]*.
 *  Functions need not be defined before they are referenced.
 *  All functions and classes in PHP have the global scope - they can be called outside
 *  a function even if they were defined inside and vice versa.
 *  It is possible to call recursive functions in PHP. However avoid recursive function/method
 *  calls with over 32-64 recursion levels.
 *
 * PH7 have introduced powerful extension including full type hinting, function overloading,
 * complex agrument values and more. Please refer to the official documentation for more information
 * on these extension.
 */
/*
 * Case-insensitive comparison for type names (PHP type names are case-insensitive).
 */
PH7_PRIVATE int SyMemcmpNoCase(const char *zA, const char *zB, sxu32 n)
{
	sxu32 i;
	for( i = 0; i < n; i++ ){
		int a = zA[i], b = zB[i];
		if( a >= 'A' && a <= 'Z' ) a += 0x20;
		if( b >= 'A' && b <= 'Z' ) b += 0x20;
		if( a != b ) return a - b;
	}
	return 0;
}
/*
 * Internal type-atom kinds used during union type parsing.
 * Negative values are sentinels that never collide with MEMOBJ_* bitmasks
 * (which are positive bit values stored in sxu32).
 */
#define UTA_NULL_FLAG  ((sxu32)0xFFFFFFF0)  /* the literal `null` keyword */
#define UTA_VOID_FLAG  ((sxu32)0xFFFFFFF1)  /* the `void` keyword */
#define UTA_NEVER_FLAG ((sxu32)0xFFFFFFF2)  /* the `never` keyword */

/* PHL_UNION_MAX_ALTS (max alternatives in one type declaration) is defined in
 * ph7int.h so the runtime enforcer (vm.c) shares the same bound. The atom array
 * below lives on the parser stack, so the cost is bounded: ~1 KiB. */

typedef struct PhlTypeAtom PhlTypeAtom;
struct PhlTypeAtom {
	sxu32 nType;       /* MEMOBJ_*, SXU32_HIGH (class), or UTA_* sentinel */
	SyString sClass;   /* class name when nType == SXU32_HIGH */
	const char *zCanon;/* canonical lowercase name for scalar/builtin atoms */
	sxu32 nCanon;
	sxu32 nGroup;      /* intersection-group id: atoms sharing it are ANDed (A&B),
	                    * distinct groups are ORed; pure unions use one atom per group */
};

/*
 * Parse a single type atom (one alternative of a union, or a complete
 * single type). Recognises scalar keywords, `array`, `object`, `null`,
 * `void`, `never`, `self`, `parent`, and class names (possibly namespaced).
 * pGen->pIn must point at the first token of the atom; on success it
 * is advanced past the atom. The previous nullable `?` prefix must
 * already be consumed by the caller.
 */
/*
 * TRUE if pName is a reserved PHP type keyword (never a class name), so a type
 * hint that spells it must not be namespace-qualified. Only the words that can
 * reach GenStateParseOneTypeAtom's identifier branch as a bare name matter here
 * (bool/int/float/string/array/object/self/static/parent arrive as keywords, and
 * null/void/never are matched before the class path), but the full set is listed
 * so the guard is robust to lexer changes.
 */
static int GenStateIsReservedTypeWord(const SyString *pName)
{
	static const char *azWords[] = {
		"false","true","mixed","iterable","callable","null","void","never",
		"bool","int","float","string","array",
		"object","self","static","parent"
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
 * php's builtin type words as looked up BY NAME (zend_lookup_builtin_type_by_name):
 * every type a declaration can spell with a plain label. `array` and `callable`
 * are deliberately absent — php's parser hands those two their own tokens — which
 * is why a qualified `\array` takes the "reserved" wording below while `\int`
 * takes "must be unqualified".
 */
static int GenStateIsBuiltinTypeWord(const SyString *pName)
{
	static const char *azWords[] = {
		"int","float","string","bool","void","iterable","object","mixed",
		"never","null","false","true"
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
/* The three class keywords that name a class RELATIVE to the current one. php
 * refuses to see them behind a qualifier at all, with its own wording. */
static int GenStateIsRelativeClassWord(const SyString *pName)
{
	return (pName->nByte == 4 && SyStrnicmp(pName->zString,"self",4) == 0)
	    || (pName->nByte == 6 && SyStrnicmp(pName->zString,"parent",6) == 0)
	    || (pName->nByte == 6 && SyStrnicmp(pName->zString,"static",6) == 0);
}
/*
 * php's reserved-name screens on a class-like type atom, in php's own order.
 * A name is screened only once a qualifier is present — a BARE reserved word is
 * a type, and the keyword / null-void-never branches above have already claimed
 * every one of them.
 *
 *   \int, namespace\false   -> "Type declaration 'int' must be unqualified"
 *   \self, \parent, \static -> "'\self' is an invalid class name"
 *   \array, \callable, A\int, A\self
 *                           -> "Cannot use \"NAME\" as a type name as it is
 *                              reserved", NAME being the name after resolution
 *
 * pLastSeg is the atom's trailing segment AS WRITTEN (php's screen looks only at
 * that), pResolved the whole atom after namespace resolution.
 */
static sxi32 GenStateScreenTypeName(
	ph7_gen_state *pGen,
	const SyString *pLastSeg,  /* trailing segment, as written */
	const SyString *pResolved, /* whole atom, after resolution */
	int bMulti,                /* the written name had more than one segment */
	int bFQ,                   /* written absolute (`\X`) or `namespace\X` */
	sxu32 nLine
){
	sxi32 rc;
	if( !bMulti && !bFQ ){
		return SXRET_OK;
	}
	if( !bMulti ){
		if( GenStateIsBuiltinTypeWord(pLastSeg) ){
			char zLower[16];
			sxu32 i;
			for( i = 0 ; i < pLastSeg->nByte && i < sizeof(zLower) ; i++ ){
				unsigned char c = (unsigned char)pLastSeg->zString[i];
				zLower[i] = (char)((c >= 'A' && c <= 'Z') ? c + ('a' - 'A') : c);
			}
			rc = PH7_GenCompileError(pGen,E_ERROR,nLine,
				"Type declaration '%.*s' must be unqualified",(int)i,zLower);
			return ( rc == SXERR_ABORT ) ? SXERR_ABORT : SXERR_CORRUPT; /* (reported) */
		}
		if( GenStateIsRelativeClassWord(pLastSeg) ){
			rc = PH7_GenCompileError(pGen,E_ERROR,nLine,
				"'\\%z' is an invalid class name",pLastSeg);
			return ( rc == SXERR_ABORT ) ? SXERR_ABORT : SXERR_CORRUPT; /* (reported) */
		}
	}
	if( GenStateIsBuiltinTypeWord(pLastSeg) || GenStateIsRelativeClassWord(pLastSeg)
	 || (pLastSeg->nByte == 5 && SyStrnicmp(pLastSeg->zString,"array",5) == 0)
	 || (pLastSeg->nByte == 8 && SyStrnicmp(pLastSeg->zString,"callable",8) == 0) ){
		rc = PH7_GenCompileError(pGen,E_ERROR,nLine,
			"Cannot use \"%z\" as a type name as it is reserved",pResolved);
		return ( rc == SXERR_ABORT ) ? SXERR_ABORT : SXERR_CORRUPT; /* (reported) */
	}
	return SXRET_OK;
}
static int GenStateIsPhpReservedWord(const SyString *pWord);
static sxi32 GenStateParseOneTypeAtom(ph7_gen_state *pGen, PhlTypeAtom *pOut)
{
	SyToken *pIn = pGen->pIn;
	SyString sLastSeg;      /* trailing segment of the atom, as written */
	sxu32 nLine;
	int bAbsolute = 0;
	int bQualified;
	int bMulti = 0;         /* the written name had more than one segment */
	int bFQ = 0;            /* written absolute or `namespace\`-relative */
	int bConfusable;        /* `integer`/`boolean`: lexed as a keyword, a class name to php */
	sxi32 rcScreen;
	SyStringInitFromBuf(&sLastSeg, 0, 0);
	SyZero(pOut, sizeof(*pOut));
	SyStringInitFromBuf(&pOut->sClass, 0, 0);
	if( pIn >= pGen->pEnd ){
		return SXERR_SYNTAX;
	}
	nLine = pIn->nLine;
	/* Optional leading namespace separator '\' on FQN class types */
	if( pIn->nType & PH7_TK_NSSEP ){
		bAbsolute = bFQ = 1; /* fully-qualified: never prefix the current namespace */
		pIn++;
		if( pIn >= pGen->pEnd ){
			return SXERR_SYNTAX;
		}
	}
	/* `namespace\X` type hint: the CURRENT namespace spelled out, fully qualified
	 * from there. Collected here rather than below because the leading `namespace`
	 * is a KEYWORD token, which the atom parser would otherwise reject outright. */
	if( !bAbsolute ){
		SyBlob sRel;
		SyBlobInit(&sRel,&pGen->pVm->sAllocator);
		if( GenStateNsRelPrefix(pGen,&pIn,pGen->pEnd,&sRel) ){
			char *zDup;
			bFQ = 1;
			SyBlobAppend(&sRel,pIn->sData.zString,pIn->sData.nByte);
			sLastSeg = pIn->sData;
			pIn++;
			while( pIn + 1 < pGen->pEnd && (pIn->nType & PH7_TK_NSSEP)
				&& (pIn[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
				SyBlobAppend(&sRel,"\\",1);
				SyBlobAppend(&sRel,pIn[1].sData.zString,pIn[1].sData.nByte);
				sLastSeg = pIn[1].sData;
				bMulti = 1;
				pIn += 2;
			}
			zDup = SyMemBackendStrDup(&pGen->pVm->sAllocator,
				(const char *)SyBlobData(&sRel),SyBlobLength(&sRel));
			if( zDup == 0 ){
				SyBlobRelease(&sRel);
				return SXERR_ABORT;
			}
			pOut->nType = SXU32_HIGH;
			SyStringInitFromBuf(&pOut->sClass,zDup,SyBlobLength(&sRel));
			SyBlobRelease(&sRel);
			rcScreen = GenStateScreenTypeName(pGen,&sLastSeg,&pOut->sClass,bMulti,bFQ,nLine);
			if( rcScreen != SXRET_OK ){
				return rcScreen;
			}
			pGen->pIn = pIn;
			return SXRET_OK;
		}
		SyBlobRelease(&sRel);
	}
	if( (pIn->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0
	 || PH7_TokIsEnumKeyword(pIn,pGen->pEnd) /* (`enum int $p`: php's T_ENUM names no type) */ ){
		return SXERR_SYNTAX;
	}
	/* php's lexer matches `{LABEL}("\\"{LABEL})+` as ONE T_NAME_QUALIFIED token
	 * BEFORE it ever looks a label up in the keyword table, so every reserved word
	 * is a legal SEGMENT of a qualified name: `Default\Q`, `A\Default`, even
	 * `static\Q` and `array\Q` are names, and only a BARE reserved word is a
	 * keyword. A `\` on either side is therefore what decides, so a keyword the
	 * separator follows takes the class-name path below rather than the scalar
	 * keyword branch (`Default\Q $x` used to be a syntax error). The `\` has to be
	 * GLUED, exactly as php's lexer requires: `private \Q $x` is still a modifier
	 * and a type, and reading it as a name broke every promoted property. The
	 * TRAILING segments below stay loose about spacing, as every other name
	 * collector in the compiler is — there a stray space only widens what invalid
	 * source is accepted, it never re-reads valid source as something else. */
	bQualified = ( pIn + 1 < pGen->pEnd && (pIn[1].nType & PH7_TK_NSSEP)
		&& GenStateTokensGlued(pIn,&pIn[1]) );
	sLastSeg = pIn->sData;
	/* PHL's lexer reads `integer` and `boolean` as the int/bool keywords (they are
	 * cast spellings), but php has no such TYPES: as a type they are class names */
	bConfusable = (pIn->nType & PH7_TK_KEYWORD) && pIn->sData.nByte == 7
		&& (SyStrnicmp(pIn->sData.zString,"integer",7) == 0
		 || SyStrnicmp(pIn->sData.zString,"boolean",7) == 0);
	if( (pIn->nType & PH7_TK_KEYWORD) && !bQualified && !bConfusable ){
		sxu32 nKey = (sxu32)(SX_PTR_TO_INT(pIn->pUserData));
		if( nKey & PH7_TKWRD_ARRAY ){
			pOut->nType = MEMOBJ_HASHMAP; pOut->zCanon = "array"; pOut->nCanon = 5;
		}else if( nKey & PH7_TKWRD_BOOL ){
			pOut->nType = MEMOBJ_BOOL; pOut->zCanon = "bool"; pOut->nCanon = 4;
		}else if( nKey & PH7_TKWRD_INT ){
			pOut->nType = MEMOBJ_INT; pOut->zCanon = "int"; pOut->nCanon = 3;
		}else if( nKey & PH7_TKWRD_STRING ){
			pOut->nType = MEMOBJ_STRING; pOut->zCanon = "string"; pOut->nCanon = 6;
		}else if( nKey & PH7_TKWRD_FLOAT ){
			pOut->nType = MEMOBJ_REAL; pOut->zCanon = "float"; pOut->nCanon = 5;
		}else if( nKey & PH7_TKWRD_OBJECT ){
			pOut->nType = MEMOBJ_OBJ; pOut->zCanon = "object"; pOut->nCanon = 6;
		}else if( nKey == PH7_TKWRD_SELF || nKey == PH7_TKWRD_PARENT
				|| nKey == PH7_TKWRD_STATIC ){
			pOut->nType = SXU32_HIGH;
			pOut->sClass = pIn->sData;
		}else{
			return SXERR_SYNTAX;
		}
		pIn++;
	}else{
		/* Identifier — `null`, `void`, `never`, or class name (possibly
		 * namespaced as a\b\c). Match the well-known names case-insensitively. */
		SyString *pT = &pIn->sData;
		if( !bQualified && ( GenStateIsReadonly(pIn) || (GenStateIsPhpReservedWord(pT)
		 && !(pT->nByte == sizeof("callable")-1
		      && SyStrnicmp(pT->zString,"callable",sizeof("callable")-1) == 0)) ) ){
			/* A word php's scanner reserves and PHL's lexes as a name is none:
			 * `int|readonly $x`, `int|new $x`, `int|__LINE__ $x` */
			return SXERR_SYNTAX;
		}
		if( !bQualified && pT->nByte == 4 && SyMemcmpNoCase(pT->zString, "null", 4) == 0 ){
			pOut->nType = UTA_NULL_FLAG; pOut->zCanon = "null"; pOut->nCanon = 4;
			pIn++;
		}else if( !bQualified && pT->nByte == 4 && SyMemcmpNoCase(pT->zString, "void", 4) == 0 ){
			pOut->nType = UTA_VOID_FLAG; pOut->zCanon = "void"; pOut->nCanon = 4;
			pIn++;
		}else if( !bQualified && pT->nByte == 5 && SyMemcmpNoCase(pT->zString, "never", 5) == 0 ){
			pOut->nType = UTA_NEVER_FLAG; pOut->zCanon = "never"; pOut->nCanon = 5;
			pIn++;
		}else{
			/* Class / interface name; consume namespace path a\b\c */
			SyToken *pFirst = pIn;
			SyToken *pLast = pIn;
			pOut->nType = SXU32_HIGH;
			pOut->sClass = pIn->sData;
			pIn++;
			while( pIn + 1 < pGen->pEnd && (pIn->nType & PH7_TK_NSSEP)
				&& (pIn[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
				pLast = &pIn[1];
				pIn += 2;
			}
			if( pLast != pFirst ){
				const char *zFirst = pFirst->sData.zString;
				const char *zEnd = pLast->sData.zString + pLast->sData.nByte;
				pOut->sClass.zString = zFirst;
				pOut->sClass.nByte = (sxu32)(zEnd - zFirst);
				sLastSeg = pLast->sData;
				bMulti = 1;
			}
			/* Namespace-qualify a non-absolute class type so a `: Base` / `Base $x`
			 * hint in namespace N resolves to N\Base (or a `use` alias) at
			 * type-check time instead of the global \Base — mirrors the
			 * NEW/CALL/instanceof qualification. A QUALIFIED `A\B` hint resolves
			 * exactly the way `new A\B` does: GenStateResolveName maps the LEADING
			 * segment through the imports and keeps the tail, else prepends the
			 * current namespace. Only absolute (\Base) names stay as written.
			 * Qualified hints used to be stored AS WRITTEN, so `: Sub\Thing` inside
			 * `namespace App;` compared against the literal `Sub\Thing` while the
			 * value's class was `App\Sub\Thing` — every qualified type face in a
			 * namespaced tree raised a TypeError. */
			/* Reserved type words that reach this identifier branch (false, true,
			 * mixed, iterable, callable) are NOT classes and must not be qualified
			 * (else `false|string` becomes `Ns\false|string`); they are always
			 * single-segment, so a qualified name never consults the list. */
			if( !bAbsolute
			 && !(pLast == pFirst && GenStateIsReservedTypeWord(&pOut->sClass)) ){
				SyBlob sFqn;
				SyString sWritten = pOut->sClass;
				SyBlobInit(&sFqn,&pGen->pVm->sAllocator);
				GenStateResolveName(pGen,&pOut->sClass,&sFqn);
				if( pLast == pFirst ){
					/* php's zend_is_confusable_type: an unqualified, unimported name that
					 * reads like a scalar type warns that it is a CLASS name */
					static const struct { const char *zName; const char *zMeant; } aConf[] = {
						{ "boolean", "bool" }, { "integer", "int" }, { "double", "float" },
						{ "resource", 0 }
					};
					sxu32 c;
					for( c = 0 ; c < SX_ARRAYSIZE(aConf) ; c++ ){
						sxu32 nConf = (sxu32)SyStrlen(aConf[c].zName);
						/* (case-SENSITIVE, as php's: `Integer` is likely meant as a class) */
						if( sWritten.nByte == nConf && SyMemcmp(sWritten.zString,aConf[c].zName,nConf) == 0
						 && SyHashGet(&pGen->hUseImports,(const void *)sWritten.zString,sWritten.nByte) == 0 ){
							const char *zExtra = SyBlobLength(&pGen->sNamespace) > 0
								? " or import the class with \"use\"" : "";
							sxi32 rcW;
							if( aConf[c].zMeant ){
								rcW = PH7_GenCompileError(&(*pGen),128 /* E_COMPILE_WARNING */,nLine,
									"\"%z\" will be interpreted as a class name. Did you mean \"%s\"? "
									"Write \"\\%.*s\"%s to suppress this warning",&sWritten,aConf[c].zMeant,
									(int)SyBlobLength(&sFqn),(const char *)SyBlobData(&sFqn),zExtra);
							}else{
								rcW = PH7_GenCompileError(&(*pGen),128 /* E_COMPILE_WARNING */,nLine,
									"\"%z\" is not a supported builtin type and will be interpreted as a "
									"class name. Write \"\\%.*s\"%s to suppress this warning",&sWritten,
									(int)SyBlobLength(&sFqn),(const char *)SyBlobData(&sFqn),zExtra);
							}
							if( rcW == SXERR_ABORT ){
								SyBlobRelease(&sFqn);
								return SXERR_ABORT;
							}
							break;
						}
					}
				}
				if( SyBlobLength(&sFqn) != pOut->sClass.nByte
				 || SyMemcmp(SyBlobData(&sFqn),(const void *)pOut->sClass.zString,pOut->sClass.nByte) != 0 ){
					char *zDup = SyMemBackendStrDup(&pGen->pVm->sAllocator,
						(const char *)SyBlobData(&sFqn),SyBlobLength(&sFqn));
					if( zDup ){
						SyStringInitFromBuf(&pOut->sClass,zDup,SyBlobLength(&sFqn));
					}
				}
				SyBlobRelease(&sFqn);
			}
		}
	}
	/* php screens the name only once a qualifier is in play; a scalar atom that
	 * got here bare (`int`, `array`) carries no sClass, so the written word is
	 * both the segment and the resolved name. */
	rcScreen = GenStateScreenTypeName(pGen,&sLastSeg,
		pOut->nType == SXU32_HIGH ? &pOut->sClass : &sLastSeg,bMulti,bFQ,nLine);
	if( rcScreen != SXRET_OK ){
		return rcScreen;
	}
	pGen->pIn = pIn;
	return SXRET_OK;
}

/* Class-name ATOMS that php files with the BUILT-IN types rather than the
 * classes. `callable`, `false` and `true` are type-mask bits in zend, so they
 * print AFTER every class name however they were written (`false|A1` reads
 * `A1|false`). `iterable` is two types at once: the class `Traversable`, which
 * keeps the atom's declaration position among the classes, plus `array`, which
 * prints with the builtins (`iterable|A1` reads `Traversable|A1|array`). PH7
 * parses all four as class-name atoms, which is why they used to sort with the
 * classes. */
#define GEN_ATOM_PLAIN    0
#define GEN_ATOM_CALLABLE 1
#define GEN_ATOM_FALSE    2
#define GEN_ATOM_TRUE     3
#define GEN_ATOM_ITERABLE 4
static int GenAtomMaskKind(const PhlTypeAtom *pAtom)
{
	const SyString *p = &pAtom->sClass;
	if( pAtom->nType != SXU32_HIGH || p->zString == 0 ){
		return GEN_ATOM_PLAIN;
	}
	if( p->nByte == 8 && SyStrnicmp(p->zString,"callable",8) == 0 ) return GEN_ATOM_CALLABLE;
	if( p->nByte == 5 && SyStrnicmp(p->zString,"false",5) == 0 )    return GEN_ATOM_FALSE;
	if( p->nByte == 4 && SyStrnicmp(p->zString,"true",4) == 0 )     return GEN_ATOM_TRUE;
	if( p->nByte == 8 && SyStrnicmp(p->zString,"iterable",8) == 0 ) return GEN_ATOM_ITERABLE;
	return GEN_ATOM_PLAIN;
}
/*
 * A class atom's name as php compares it in a union: `self` and `parent` resolved in
 * a class's own scope (a trait's and a closure's signature keep the word), `static`
 * spelled lower case, any other name as the type reader already resolved it.
 */
static void GenAtomResolvedName(ph7_gen_state *pGen,const PhlTypeAtom *pA,SyBlob *pOut)
{
	const SyString *pName = &pA->sClass;
	int bClosure = pGen->iSigScope == PH7_SIGSCOPE_CLOSURE;
	ph7_class *pCur = pGen->pCurClass;
	if( pName->nByte == 4 && SyStrnicmp(pName->zString,"self",4) == 0 ){
		if( pCur && !bClosure && (pCur->iFlags & PH7_CLASS_TRAIT) == 0 ){
			SyBlobAppend(pOut,pCur->sName.zString,pCur->sName.nByte);
		}else{
			SyBlobAppend(pOut,pName->zString,pName->nByte);
		}
		return;
	}
	if( pName->nByte == 6 && SyStrnicmp(pName->zString,"parent",6) == 0 ){
		if( pGen->pCurBase && !bClosure && pCur && (pCur->iFlags & PH7_CLASS_TRAIT) == 0 ){
			SyBlobAppend(pOut,pGen->pCurBase->sName.zString,pGen->pCurBase->sName.nByte);
		}else{
			SyBlobAppend(pOut,pName->zString,pName->nByte);
		}
		return;
	}
	if( pName->nByte == 6 && SyStrnicmp(pName->zString,"static",6) == 0 ){
		SyBlobAppend(pOut,"static",6);
		return;
	}
	/* any other name was resolved when the type was read */
	SyBlobAppend(pOut,pName->zString,pName->nByte);
}
/* Emit one class-like atom: when *bExpandIterable*, `iterable` contributes only
 * its Traversable half here (the `array` half rides the built-in pass). php
 * expands it only in a COMPOUND type — a standalone `iterable`/`?iterable` keeps
 * its name in the canonical text (which is what Reflection prints; the TypeError
 * for a standalone hint is rendered separately, by VmClassHintTypeName). */
static void GenAppendClassAtom(SyBlob *pBlob, const PhlTypeAtom *pAtom, int bExpandIterable)
{
	if( bExpandIterable && GenAtomMaskKind(pAtom) == GEN_ATOM_ITERABLE ){
		SyBlobAppend(pBlob, "Traversable", sizeof("Traversable")-1);
		return;
	}
	SyBlobAppend(pBlob, pAtom->sClass.zString, pAtom->sClass.nByte);
}
/* Does a class-name atom name \Traversable? The parser stored the name as php
 * resolved it -- through the imports and the namespace -- so it is compared as
 * it stands. */
static int GenAtomIsTraversable(const PhlTypeAtom *pAtom)
{
	const SyString *pC = &pAtom->sClass;
	const char *z = pC->zString;
	sxu32 n = pC->nByte;
	if( pAtom->nType != SXU32_HIGH || GenAtomMaskKind(pAtom) != GEN_ATOM_PLAIN ){
		return 0;
	}
	if( n > 0 && z[0] == '\\' ){
		z++; n--;
	}
	return n == 11 && SyMemcmpNoCase(z,"Traversable",11) == 0;
}
/*
 * The CLASS an atom puts in php's type list, as php compares it: a plain class
 * name, or the Traversable half of `iterable`. A built-in type puts none.
 */
static int GenAtomListName(const PhlTypeAtom *pAtom,const char **pzName,sxu32 *pnName)
{
	int iKind;
	if( pAtom->nType != SXU32_HIGH ){
		return 0;
	}
	iKind = GenAtomMaskKind(pAtom);
	if( iKind == GEN_ATOM_ITERABLE ){
		*pzName = "Traversable";
		*pnName = sizeof("Traversable")-1;
		return 1;
	}
	if( iKind != GEN_ATOM_PLAIN ){
		return 0;
	}
	*pzName = pAtom->sClass.zString;
	*pnName = pAtom->sClass.nByte;
	if( *pnName > 0 && (*pzName)[0] == '\\' ){
		(*pzName)++;
		(*pnName)--;
	}
	return 1;
}
/* Does the run [iFirst, iEnd) of atoms name the class zName? */
static int GenAtomRunHas(const PhlTypeAtom *aAtoms,int iFirst,int iEnd,const char *zName,sxu32 nName)
{
	int k;
	for( k = iFirst ; k < iEnd ; k++ ){
		const char *z; sxu32 n;
		if( GenAtomListName(&aAtoms[k],&z,&n) && n == nName && SyMemcmpNoCase(z,zName,n) == 0 ){
			return 1;
		}
	}
	return 0;
}
/* An intersection group's text as php prints it on its own: `A&B`. */
static void GenAppendAtomRun(SyBlob *pBlob,const PhlTypeAtom *aAtoms,int iFirst,int iEnd)
{
	int k;
	for( k = iFirst ; k < iEnd ; k++ ){
		const char *z; sxu32 n;
		if( GenAtomListName(&aAtoms[k],&z,&n) ){
			if( k > iFirst ){
				SyBlobAppend(pBlob,"&",1);
			}
			SyBlobAppend(pBlob,z,n);
		}
	}
}
/*
 * php's trivial DNF subsumption, asked the moment a member of a union is read
 * (zend_compile_typename_ex): an intersection is compared with every member
 * written before it, and a class with every intersection written before it.
 * An intersection that names every class of a smaller one, or a class it is
 * written beside, is more restrictive than it -- `(A&B)|A`, `(A&B)|(A&B&C)`,
 * `(A&Traversable)|iterable` -- and two that name the same classes are the same
 * type, `(A&B)|(B&A)`. Purely by NAME, as php does it: `(A&Iterator)|Traversable`
 * stands. The run [iFirst, iEnd) is the member just read. Answers 1 when it
 * refused.
 */
static int GenScreenDnfRedundant(ph7_gen_state *pGen,const PhlTypeAtom *aAtoms,
	int iFirst,int iEnd,sxu32 nLine)
{
	int nNew = iEnd - iFirst;
	int hFirst = 0;
	const char *zSingle = 0;
	sxu32 nSingle = 0;
	if( nNew < 2 && !GenAtomListName(&aAtoms[iFirst],&zSingle,&nSingle) ){
		return 0; /* a built-in type joins no class list */
	}
	while( hFirst < iFirst ){
		int hEnd = hFirst + 1;
		int nOld;
		const PhlTypeAtom *pSmall,*pLarge;
		int sFirst,sEnd,lFirst,lEnd,k,nSum;
		SyBlob sA,sB;
		while( hEnd < iFirst && aAtoms[hEnd].nGroup == aAtoms[hFirst].nGroup ){
			hEnd++;
		}
		nOld = hEnd - hFirst;
		SyBlobInit(&sA,&pGen->pVm->sAllocator);
		SyBlobInit(&sB,&pGen->pVm->sAllocator);
		if( nNew >= 2 && nOld >= 2 ){
			/* php's zend_are_intersection_types_redundant(new, old) */
			int bFlipped = nOld < nNew;
			sFirst = bFlipped ? hFirst : iFirst; sEnd = bFlipped ? hEnd : iEnd;
			lFirst = bFlipped ? iFirst : hFirst; lEnd = bFlipped ? iEnd : hEnd;
			pSmall = aAtoms; pLarge = aAtoms;
			nSum = 0;
			for( k = sFirst ; k < sEnd ; k++ ){
				const char *z; sxu32 n;
				if( GenAtomListName(&pSmall[k],&z,&n) && GenAtomRunHas(pLarge,lFirst,lEnd,z,n) ){
					nSum++;
				}
			}
			if( nSum == sEnd - sFirst ){
				GenAppendAtomRun(&sA,aAtoms,sFirst,sEnd);
				GenAppendAtomRun(&sB,aAtoms,lFirst,lEnd);
				if( sEnd - sFirst == lEnd - lFirst ){
					PH7_GenCompileError(pGen,E_ERROR,nLine,"Type %.*s is redundant with type %.*s",
						(int)SyBlobLength(&sA),(const char *)SyBlobData(&sA),
						(int)SyBlobLength(&sB),(const char *)SyBlobData(&sB));
				}else{
					PH7_GenCompileError(pGen,E_ERROR,nLine,
						"Type %.*s is redundant as it is more restrictive than type %.*s",
						(int)SyBlobLength(&sB),(const char *)SyBlobData(&sB),
						(int)SyBlobLength(&sA),(const char *)SyBlobData(&sA));
				}
				SyBlobRelease(&sA); SyBlobRelease(&sB);
				return 1;
			}
		}else if( nNew >= 2 || nOld >= 2 ){
			/* An intersection beside a class: it is redundant when it names it. */
			int iFirstI = nNew >= 2 ? iFirst : hFirst, iEndI = nNew >= 2 ? iEnd : hEnd;
			const PhlTypeAtom *pClass = nNew >= 2 ? &aAtoms[hFirst] : &aAtoms[iFirst];
			const char *z; sxu32 n;
			if( GenAtomListName(pClass,&z,&n) && GenAtomRunHas(aAtoms,iFirstI,iEndI,z,n) ){
				GenAppendAtomRun(&sA,aAtoms,iFirstI,iEndI);
				PH7_GenCompileError(pGen,E_ERROR,nLine,
					"Type %.*s is redundant as it is more restrictive than type %.*s",
					(int)SyBlobLength(&sA),(const char *)SyBlobData(&sA),(int)n,z);
				SyBlobRelease(&sA); SyBlobRelease(&sB);
				return 1;
			}
		}
		SyBlobRelease(&sA); SyBlobRelease(&sB);
		hFirst = hEnd;
	}
	return 0;
}
/*
 * The BUILT-IN members of a type, in php's canonical order, after whatever the
 * caller has already appended (*pbFirst says whether that was nothing). A slot is
 * filled either by a plain atom of that MEMOBJ_* type or by a class-name atom of the
 * matching kind; the `array` slot also takes `iterable`'s second half. Members of an
 * intersection group (aGroupCount >= 2) are the caller's, never a slot's.
 */
static int GenAtomIsStatic(const PhlTypeAtom *pAtom)
{
	return pAtom->nType == SXU32_HIGH && pAtom->sClass.nByte == 6
		&& SyStrnicmp(pAtom->sClass.zString,"static",6) == 0;
}
static void GenAppendBuiltinsInOrder(SyBlob *pBlob, PhlTypeAtom *aAtoms, int nAtoms,
	int nNonNull, const sxu32 *aGroupCount, int *pbFirst)
{
	int i;
	/* `static` is a bit of php's type mask, not a name in its class list: it
	 * prints after every class and before the first built-in */
	for( i = 0; i < nAtoms; i++ ){
		if( GenAtomIsStatic(&aAtoms[i]) ){
			if( !*pbFirst ) SyBlobAppend(pBlob, "|", 1);
			SyBlobAppend(pBlob, "static", sizeof("static")-1);
			*pbFirst = 0;
			break;
		}
	}
	static const struct {
		sxu32 nType;        /* plain atom type, 0 when kind-only */
		int nKind;          /* GEN_ATOM_* atom, GEN_ATOM_PLAIN when type-only */
		const char *zText;
		sxu32 nText;
	} aOrder[] = {
		{ 0,               GEN_ATOM_CALLABLE, "callable", sizeof("callable")-1 },
		{ MEMOBJ_OBJ,      GEN_ATOM_PLAIN,    "object",   sizeof("object")-1 },
		{ MEMOBJ_HASHMAP,  GEN_ATOM_ITERABLE, "array",    sizeof("array")-1 },
		{ MEMOBJ_STRING,   GEN_ATOM_PLAIN,    "string",   sizeof("string")-1 },
		{ MEMOBJ_INT,      GEN_ATOM_PLAIN,    "int",      sizeof("int")-1 },
		{ MEMOBJ_REAL,     GEN_ATOM_PLAIN,    "float",    sizeof("float")-1 },
		{ MEMOBJ_BOOL,     GEN_ATOM_PLAIN,    "bool",     sizeof("bool")-1 },
		{ 0,               GEN_ATOM_FALSE,    "false",    sizeof("false")-1 },
		{ 0,               GEN_ATOM_TRUE,     "true",     sizeof("true")-1 },
		/* `void` and `never` are RETURN-only and may not share a type with
		 * anything, so their place in the order is never observable -- what
		 * matters is that they have one. Missing here, the canonical text of
		 * `: void` came out EMPTY, and every reader of it had to name the two
		 * back from nReturnType (Reflection's getReturnType did, the generator
		 * fatal did, and the declaration renderer would have had to). */
		{ UTA_VOID_FLAG,   GEN_ATOM_PLAIN,    "void",     sizeof("void")-1 },
		{ UTA_NEVER_FLAG,  GEN_ATOM_PLAIN,    "never",    sizeof("never")-1 }
	};
	int k;
	for( k = 0; k < (int)(sizeof(aOrder)/sizeof(aOrder[0])); k++ ){
		for( i = 0; i < nAtoms; i++ ){
			int bHit = (aOrder[k].nType != 0 && aAtoms[i].nType == aOrder[k].nType)
				|| (aOrder[k].nKind != GEN_ATOM_PLAIN
				    && GenAtomMaskKind(&aAtoms[i]) == aOrder[k].nKind
				    && (aOrder[k].nKind != GEN_ATOM_ITERABLE || nNonNull > 1));
			if( !bHit ) continue;
			if( aAtoms[i].nGroup < PHL_UNION_MAX_ALTS && aGroupCount[aAtoms[i].nGroup] >= 2 ) continue;
			if( !*pbFirst ) SyBlobAppend(pBlob, "|", 1);
			SyBlobAppend(pBlob, aOrder[k].zText, aOrder[k].nText);
			*pbFirst = 0;
			break;
		}
	}
}
/*
 * Build the canonical PHP-formatted type text into pBlob from a list of
 * atoms. Order matches PHP's `zend_type` rendering:
 *   classes (in declaration order)
 *   | callable | object | array | string | int | float | bool | false | true
 *   [| null]
 * If exactly one non-null atom is present and bNullable is true, the
 * shorthand `?T` form is emitted instead of `T|null`.
 */
static void GenBuildUnionTypeText(SyBlob *pBlob, PhlTypeAtom *aAtoms, int nAtoms, int bNullable)
{
	int i;
	int nNonNull = 0;
	int bAnyIntersection = 0;
	sxu32 aGroupCount[PHL_UNION_MAX_ALTS];
	sxu32 nMaxGroup = 0;
	for( i = 0; i < PHL_UNION_MAX_ALTS; i++ ) aGroupCount[i] = 0;
	for( i = 0; i < nAtoms; i++ ){
		if( aAtoms[i].nType != UTA_NULL_FLAG ){
			nNonNull++;
			if( aAtoms[i].nGroup < PHL_UNION_MAX_ALTS ){
				aGroupCount[aAtoms[i].nGroup]++;
				if( aAtoms[i].nGroup > nMaxGroup ) nMaxGroup = aAtoms[i].nGroup;
			}
		}
	}
	for( i = 0; i < nAtoms; i++ ){
		if( aAtoms[i].nType != UTA_NULL_FLAG && aGroupCount[aAtoms[i].nGroup] >= 2 ){
			bAnyIntersection = 1;
			break;
		}
	}
	if( bAnyIntersection ){
		/* Intersection / DNF rendering, in declaration (group) order: each group's
		 * members joined by `&`; a ≥2-member group is wrapped in `()` only when the
		 * whole type has more than one group (so a standalone `A&B` stays bare). */
		sxu32 g, nGroups = 0;
		int bFirstGroup = 1;
		for( g = 0; g <= nMaxGroup; g++ ){ if( aGroupCount[g] > 0 ) nGroups++; }
		for( g = 0; g <= nMaxGroup; g++ ){
			int bFirstMember = 1;
			int bWrap;
			if( aGroupCount[g] == 0 ) continue;
			/* Wrap a ≥2-member group in `()` whenever it shares the type with any
			 * other alternative — another group OR a trailing `null` (which is not
			 * counted in nGroups). So `A&B` stays bare but `(A&B)|null` keeps its
			 * parens, matching PHP's canonical text. */
			bWrap = (aGroupCount[g] >= 2 && (nGroups > 1 || bNullable));
			if( aGroupCount[g] < 2 ){
				/* A lone member: a CLASS keeps its declared place among the groups,
				 * a built-in takes its canonical slot after all of them (php renders
				 * `int|(A&B)` as `(A&B)|int`). */
				int bBuiltin = 1;
				for( i = 0; i < nAtoms; i++ ){
					int nKind;
					if( aAtoms[i].nType == UTA_NULL_FLAG || aAtoms[i].nGroup != g ) continue;
					nKind = GenAtomMaskKind(&aAtoms[i]);
					bBuiltin = !(aAtoms[i].nType == SXU32_HIGH && nKind != GEN_ATOM_CALLABLE
						&& nKind != GEN_ATOM_FALSE && nKind != GEN_ATOM_TRUE
						&& !GenAtomIsStatic(&aAtoms[i]));
				}
				if( bBuiltin ) continue;
			}
			if( !bFirstGroup ) SyBlobAppend(pBlob, "|", 1);
			if( bWrap ) SyBlobAppend(pBlob, "(", 1);
			for( i = 0; i < nAtoms; i++ ){
				if( aAtoms[i].nType == UTA_NULL_FLAG || aAtoms[i].nGroup != g ) continue;
				if( !bFirstMember ) SyBlobAppend(pBlob, "&", 1);
				if( aAtoms[i].nType == SXU32_HIGH ){
					GenAppendClassAtom(pBlob, &aAtoms[i], 1);
				}else{
					SyBlobAppend(pBlob, aAtoms[i].zCanon, aAtoms[i].nCanon);
				}
				bFirstMember = 0;
			}
			if( bWrap ) SyBlobAppend(pBlob, ")", 1);
			bFirstGroup = 0;
		}
		/* ...then the built-ins in php's canonical order -- `iterable` printed its
		 * Traversable half in place and its `array` half takes the array slot
		 * (`(I1&I2)|iterable` reads `(I1&I2)|Traversable|array`). */
		GenAppendBuiltinsInOrder(pBlob, aAtoms, nAtoms, nNonNull, aGroupCount, &bFirstGroup);
		if( bNullable ){
			SyBlobAppend(pBlob, "|", 1);
			SyBlobAppend(pBlob, "null", 4);
		}
		return;
	}
	if( nNonNull == 1 && bNullable ){
		/* Shorthand: ?T */
		for( i = 0; i < nAtoms; i++ ){
			if( aAtoms[i].nType == UTA_NULL_FLAG ) continue;
			SyBlobAppend(pBlob, "?", 1);
			if( GenAtomIsStatic(&aAtoms[i]) ){
				SyBlobAppend(pBlob, "static", sizeof("static")-1);
			}else if( aAtoms[i].nType == SXU32_HIGH ){
				SyBlobAppend(pBlob, aAtoms[i].sClass.zString, aAtoms[i].sClass.nByte);
			}else{
				SyBlobAppend(pBlob, aAtoms[i].zCanon, aAtoms[i].nCanon);
			}
			return;
		}
	}
	{
		int bFirst = 1;
		/* 1) Classes in declaration order — minus the class-name atoms php counts
		 * as built-in types (see GenAtomMaskKind); `iterable` leaves Traversable. */
		for( i = 0; i < nAtoms; i++ ){
			int nKind;
			if( aAtoms[i].nType != SXU32_HIGH ) continue;
			nKind = GenAtomMaskKind(&aAtoms[i]);
			if( nKind == GEN_ATOM_CALLABLE || nKind == GEN_ATOM_FALSE || nKind == GEN_ATOM_TRUE
			 || GenAtomIsStatic(&aAtoms[i]) ){
				continue;
			}
			if( !bFirst ) SyBlobAppend(pBlob, "|", 1);
			GenAppendClassAtom(pBlob, &aAtoms[i], nNonNull > 1);
			bFirst = 0;
		}
		/* 2) Built-ins in php's canonical order. */
		GenAppendBuiltinsInOrder(pBlob, aAtoms, nAtoms, nNonNull, aGroupCount, &bFirst);
		/* 3) null suffix */
		if( bNullable ){
			if( !bFirst ) SyBlobAppend(pBlob, "|", 1);
			SyBlobAppend(pBlob, "null", 4);
		}
	}
}

/*
 * Parse one `|`-separated part of a type declaration into aAtoms[*pnAtoms..],
 * tagging each appended atom with group id iGroup. A part is one of:
 *   - a parenthesized intersection  `(` atom (`&` atom)+ `)`   (DNF group), or
 *   - a bare atom, optionally followed by a top-level intersection atom (`&` atom)+.
 * On return *pnMembers is the number of atoms in this part and *pbParen records
 * whether it was parenthesized.
 *
 * The `&`-vs-by-reference ambiguity (`A&B $x` intersection vs `A &$x` by-ref) is
 * resolved by a one-token lookahead: `&` continues the intersection only when it
 * is followed by a type atom (namespace separator / identifier / keyword);
 * otherwise it belongs to a by-ref parameter marker and the part ends, leaving
 * the `&` for the caller (compile.c param loop) to consume.
 */
static sxi32 GenStateParsePart(
	ph7_gen_state *pGen, PhlTypeAtom *aAtoms, int *pnAtoms, sxu32 iGroup,
	int *pnMembers, int *pbParen, sxu32 nLine, int bInUnion, const char *zAfter,
	int bNoStatic /* `static` is no type here (a parameter's, a property's) */)
{
	sxi32 rc;
	int nMembers = 0;
	int bParen = 0;
	*pnMembers = 0;
	*pbParen = 0;
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_LPAREN) ){
		bParen = 1;
		pGen->pIn++; /* skip '(' */
	}
	for(;;){
		if( bParen && (pGen->pIn >= pGen->pEnd
		 || (pGen->pIn->nType & (PH7_TK_NSSEP|PH7_TK_ID|PH7_TK_KEYWORD)) == 0) ){
			/* A DNF group's member must be a type name (`( )`, `(&A)`, `(A&)`,
			 * `((A&B))`): php's parser names what stands there, wanting nothing it
			 * could list. */
			if( (pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_OP) == 0
			   || pGen->pIn->sData.nByte != 1 || pGen->pIn->sData.zString[0] != '?') ){
				rc = PH7_GenSyntaxError(pGen,pGen->pIn < pGen->pEnd ? pGen->pIn : 0,0);
				return (rc == SXERR_ABORT) ? SXERR_ABORT : SXERR_CORRUPT;
			}
		}
		if( bParen && bNoStatic && pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_KEYWORD)
		 && SX_PTR_TO_INT(pGen->pIn->pUserData) == PH7_TKWRD_STATIC
		 && !(&pGen->pIn[1] < pGen->pEnd && (pGen->pIn[1].nType & PH7_TK_NSSEP)) ){
			/* php's grammar refuses it as it reads the group (`(A&static) $x`),
			 * before the group's own ending is judged */
			rc = PH7_GenSyntaxError(pGen,pGen->pIn,0);
			return (rc == SXERR_ABORT) ? SXERR_ABORT : SXERR_CORRUPT;
		}
		if( *pnAtoms >= PHL_UNION_MAX_ALTS ){
			rc = PH7_GenCompileError(pGen, E_ERROR, nLine,
				"Too many alternatives in type (limit %d)", PHL_UNION_MAX_ALTS);
			return (rc == SXERR_ABORT) ? SXERR_ABORT : SXERR_SYNTAX;
		}
		if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_OP)
		 && pGen->pIn->sData.nByte == 1 && pGen->pIn->sData.zString[0] == '?' ){
			/* `?` only ever opens a whole type: inside a group or after a `|` it is
			 * php's parse error, and the grammar names nothing it wanted there. */
			rc = PH7_GenSyntaxError(pGen,pGen->pIn,0);
			return (rc == SXERR_ABORT) ? SXERR_ABORT : SXERR_CORRUPT;
		}
		rc = GenStateParseOneTypeAtom(pGen, &aAtoms[*pnAtoms]);
		if( rc == SXERR_SYNTAX && bParen ){
			/* No type name where a group member belongs (`(public $x`) */
			rc = PH7_GenSyntaxError(pGen,pGen->pIn < pGen->pEnd ? pGen->pIn : 0,0);
			return (rc == SXERR_ABORT) ? SXERR_ABORT : SXERR_CORRUPT;
		}
		if( rc != SXRET_OK ){
			return rc;
		}
		aAtoms[*pnAtoms].nGroup = iGroup;
		(*pnAtoms)++;
		nMembers++;
		/* Continue the intersection while `&` is followed by another type atom. */
		if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_AMPER) ){
			SyToken *pNext = &pGen->pIn[1];
			if( pNext < pGen->pEnd
			 && ( (pNext->nType & (PH7_TK_NSSEP|PH7_TK_ID|PH7_TK_KEYWORD))
			   || ((pNext->nType & PH7_TK_OP) && pNext->sData.nByte == 1 && pNext->sData.zString[0] == '?') ) ){
				/* (an `&` before a `?` is still php's intersection token: the
				 * loop top refuses the `?`) */
				if( !bParen && bInUnion ){
					/* A bare intersection inside a union (`A|B&C`): php's grammar
					 * refuses the `&` there, wanting what follows a whole type */
					rc = PH7_GenSyntaxError(pGen,pGen->pIn,zAfter);
					return (rc == SXERR_ABORT) ? SXERR_ABORT : SXERR_CORRUPT;
				}
				pGen->pIn++; /* skip '&' */
				continue;
			}
			if( bParen && pNext < pGen->pEnd && (pNext->nType & (PH7_TK_DOLLAR|PH7_TK_ELLIPSIS)) ){
				/* `(A & $a)`: php's scanner makes an `&` before a variable or a
				 * `...` the by-reference token, which no group takes -- named
				 * wanting the intersection's own */
				rc = PH7_GenSyntaxError(pGen,pGen->pIn,nMembers < 2 ? "token \"&\"" : "token \"&\" or \")\"");
				return (rc == SXERR_ABORT) ? SXERR_ABORT : SXERR_CORRUPT;
			}
			if( bParen ){
				/* Inside a group an `&` is otherwise the intersection's: the member
				 * after it is missing (`(A&)`) */
				pGen->pIn++;
				continue;
			}
			if( pNext < pGen->pEnd && (pNext->nType & (PH7_TK_DOLLAR|PH7_TK_ELLIPSIS)) == 0 ){
				/* Nor is one before anything but a variable or a `...` the
				 * by-reference marker (`: int & {`): the member is missing, and
				 * php names what stands in its place */
				rc = PH7_GenSyntaxError(pGen,pNext,0);
				return (rc == SXERR_ABORT) ? SXERR_ABORT : SXERR_CORRUPT;
			}
		}
		break;
	}
	if( bParen ){
		/* php's grammar closes a group only after two members: one alone wants
		 * its `&`, two or more the `&` or the `)` */
		if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_RPAREN) == 0 || nMembers < 2 ){
			rc = PH7_GenSyntaxError(pGen,pGen->pIn < pGen->pEnd ? pGen->pIn : 0,
				nMembers < 2 ? "token \"&\"" : "token \"&\" or \")\"");
			return (rc == SXERR_ABORT) ? SXERR_ABORT : SXERR_CORRUPT;
		}
		pGen->pIn++; /* skip ')' */
	}
	*pnMembers = nMembers;
	*pbParen = bParen;
	return SXRET_OK;
}

/*
 * Parse an entire (possibly union) type declaration starting at pGen->pIn.
 *
 * Outputs:
 *   *pnType, *pClass — single-type fast path: filled when there is exactly
 *     one non-null atom AND no union flag is set. nType is MEMOBJ_*, or
 *     SXU32_HIGH for a class.  pClass receives the duplicated class name.
 *   *pAlts            — populated only when this is a true union (≥2
 *     non-null alternatives, OR ≥1 class+null union, etc). The set must
 *     already be initialized by the caller (allocator set, etc).
 *   *piTypeFlags      — receives PH7_CLASS_ATTR_NULLABLE / VM_FUNC_ARG_NULLABLE
 *     (caller maps), and PH7_CLASS_ATTR_UNION / VM_FUNC_ARG_UNION when union.
 *     The two flag values are passed in via iNullableFlag/iUnionFlag.
 *   *pTypeText        — duplicated canonical type text for error messages.
 *
 * Returns SXRET_OK on success, SXERR_SYNTAX on bad type syntax, or
 * SXERR_ABORT on fatal compile errors.
 */
/*
 * php's sentence for `void`/`never` as a property's or a class constant's type,
 * which names the member: the type was just read, so the name is what follows
 * (`$name` for a property). FALSE when the type declares neither.
 */
static int GenStateMemberTypeRefused(ph7_gen_state *pGen,sxu32 nLine,const char *zType)
{
	SyToken *p = pGen->pIn;
	if( pGen->iTypeOwner == 0 || pGen->pCurClass == 0 || p >= pGen->pEnd ){
		return 0;
	}
	if( pGen->iTypeOwner == 1 ){
		if( (p->nType & PH7_TK_DOLLAR) == 0 || &p[1] >= pGen->pEnd ){
			return 0;
		}
		PH7_GenCompileError(pGen,E_ERROR,nLine,"Property %z::$%z cannot have type %s",
			&pGen->pCurClass->sDisp,&p[1].sData,zType);
		return 1;
	}
	PH7_GenCompileError(pGen,E_ERROR,nLine,"Class constant %z::%z cannot have type %s",
		&pGen->pCurClass->sDisp,&p->sData,zType);
	return 1;
}
PH7_PRIVATE sxi32 GenStateParseUnionTypeDecl(
	ph7_gen_state *pGen,
	sxu32 *pnType,
	SyString *pClass,
	SySet *pAlts,
	sxi32 *piTypeFlags,
	SyString *pTypeText,
	int iNullableFlag,
	int iUnionFlag,
	int bAllowVoid,
	int bParamCtx,   /* this type is a PARAMETER's: `static` is not one in php's grammar */
	const char *zAfter, /* what php's grammar wants after a whole type here, for its
	                     * parse errors (`variable`, `"{"`...), or 0 when it names none */
	sxu32 nLine
){
	PhlTypeAtom aAtoms[PHL_UNION_MAX_ALTS];
	int nAtoms = 0;
	int bShortNullable = 0;
	int bExplicitNull = 0;
	int bInterRefused = 0; /* an intersection member was refused (held) */
	sxi32 rc;
	*pnType = 0;
	if( pClass ) SyStringInitFromBuf(pClass, 0, 0);
	*piTypeFlags = 0;
	if( pTypeText ) SyStringInitFromBuf(pTypeText, 0, 0);

	if( pGen->pIn >= pGen->pEnd ){
		return SXRET_OK;
	}
	/* Optional `?` shorthand prefix */
	if( (pGen->pIn->nType & PH7_TK_OP) && pGen->pIn->sData.nByte == 1
	 && pGen->pIn->sData.zString[0] == '?' ){
		bShortNullable = 1;
		pGen->pIn++;
		if( pGen->pIn >= pGen->pEnd ){
			return SXERR_SYNTAX;
		}
		/* php's `?` takes exactly one type NAME: a group after it is the parse error
		 * at its `(`, and an intersection `&` after the name is the token php did not
		 * want after a whole type (its lexer keeps the `&` that precedes a parameter
		 * variable or `...` apart -- that one is the by-reference marker). */
		if( pGen->pIn->nType & PH7_TK_LPAREN ){
			rc = PH7_GenSyntaxError(pGen,pGen->pIn,0);
			return (rc == SXERR_ABORT) ? SXERR_ABORT : SXERR_CORRUPT;
		}
		{
			SyToken *p = pGen->pIn;
			if( p < pGen->pEnd && (p->nType & PH7_TK_NSSEP) ){ p++; }
			if( p < pGen->pEnd && (p->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
				p++;
				while( p + 1 < pGen->pEnd && (p->nType & PH7_TK_NSSEP) && (p[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
					p += 2;
				}
				if( p < pGen->pEnd && (p->nType & PH7_TK_AMPER)
				 && !( bParamCtx && p + 1 < pGen->pEnd && (p[1].nType & (PH7_TK_DOLLAR|PH7_TK_ELLIPSIS)) ) ){
					rc = PH7_GenSyntaxError(pGen,p,zAfter);
					return (rc == SXERR_ABORT) ? SXERR_ABORT : SXERR_CORRUPT;
				}
			}
		}
	}
	/* Parse the first part (a single atom, a bare top-level intersection, or a
	 * parenthesized DNF intersection), then any further `|`-separated parts. Each
	 * part is one OR-group; atoms within an intersection share the group id. */
	{
		int nMembers, bParen;
		sxu32 iGroup = 0;
		rc = GenStateParsePart(pGen, aAtoms, &nAtoms, iGroup, &nMembers, &bParen, nLine, 0, zAfter,
			bParamCtx || pGen->iTypeOwner == 1);
		if( rc != SXRET_OK ){
			return rc;
		}
		if( bParen && !(pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_OP)
			&& pGen->pIn->sData.nByte == 1 && pGen->pIn->sData.zString[0] == '|') ){
			/* A parenthesized intersection is only ever part of a union
			 * (`(A&B)|C`): standing alone, what follows it wants the `|` */
			rc = PH7_GenSyntaxError(pGen,pGen->pIn < pGen->pEnd ? pGen->pIn : 0,"\"|\"");
			return (rc == SXERR_ABORT) ? SXERR_ABORT : SXERR_CORRUPT;
		}
		/* Subsequent parts separated by `|`. A bare (unparenthesized) intersection
		 * is legal only as the sole part; once a `|` makes this a union every part
		 * must be a single type or a parenthesized intersection (`A&B|C` is invalid,
		 * write `(A&B)|C`). The loop-top check rejects a bare intersection followed
		 * by `|`; the after-loop check rejects one as the trailing part of a union. */
		while( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_OP)
			&& pGen->pIn->sData.nByte == 1 && pGen->pIn->sData.zString[0] == '|' ){
			if( bShortNullable ){
				/* Match PHP's wording — `?T|X` is rejected as a parse error.
				 * Return SXERR_CORRUPT as a sentinel meaning "syntax error
				 * already reported" so callers skip their own error emission. */
				rc = PH7_GenSyntaxError(pGen,pGen->pIn,zAfter);
				return (rc == SXERR_ABORT) ? SXERR_ABORT : SXERR_CORRUPT;
			}
			if( nMembers >= 2 && !bParen ){
				/* `A&B|C`: a bare intersection is a whole type to php's grammar,
				 * and the `|` after it is its parse error */
				rc = PH7_GenSyntaxError(pGen,pGen->pIn,zAfter);
				return (rc == SXERR_ABORT) ? SXERR_ABORT : SXERR_CORRUPT;
			}
			pGen->pIn++; /* skip `|` */
			rc = GenStateParsePart(pGen, aAtoms, &nAtoms, ++iGroup, &nMembers, &bParen, nLine, 1, zAfter,
				bParamCtx || pGen->iTypeOwner == 1);
			if( rc != SXRET_OK ){
				return rc;
			}
		}
		if( iGroup > 0 && nMembers >= 2 && !bParen ){
			rc = PH7_GenCompileError(pGen, E_ERROR, nLine,
				"Unparenthesized intersection type cannot be part of a union; wrap it in parentheses");
			return (rc == SXERR_ABORT) ? SXERR_ABORT : SXERR_SYNTAX;
		}
	}
	/* Validation pass.
	 *
	 * Order matters: the union-membership checks for void/never run *before*
	 * the duplicate scan, and `void` standalone-ness is checked *before* the
	 * `?void` check below — reordering them would let `?void` slip through.
	 */
	{
		int i, j;
		int bHasNonNull = 0;
		int iMixed;
		sxu32 aGroupCount[PHL_UNION_MAX_ALTS];
		/* Tally how many atoms each OR-group holds; a group of ≥2 is an
		 * intersection. (Group ids are 0..parts-1, bounded by nAtoms.) */
		for( i = 0; i < PHL_UNION_MAX_ALTS; i++ ) aGroupCount[i] = 0;
		for( i = 0; i < nAtoms; i++ ){
			if( aAtoms[i].nGroup < PHL_UNION_MAX_ALTS ) aGroupCount[aAtoms[i].nGroup]++;
		}
		/* `mixed` already includes every type, null among them: php refuses it
		 * nullable, and refuses it in a union the moment it reaches it, left to
		 * right -- so a member AFTER it is never looked at. */
		for( i = 0; i < nAtoms; i++ ){
			if( aAtoms[i].nType == SXU32_HIGH && aAtoms[i].sClass.nByte == 5
			 && SyMemcmpNoCase(aAtoms[i].sClass.zString,"mixed",5) == 0 ){
				break;
			}
		}
		iMixed = i < nAtoms ? i : -1;
		if( iMixed >= 0 && bShortNullable ){
			PH7_GenCompileError(pGen, E_ERROR, nLine,
				"Type mixed cannot be marked as nullable since mixed already includes null");
			return SXERR_SYNTAX;
		}
		if( nAtoms < 2 ){
			iMixed = -1;
		}
		/*
		 * php's declaration-time screen for the three SCOPE keywords, which runs
		 * BEFORE the intersection-member kinds below (that is php's order: a
		 * `parent&Countable` in a base-less class is refused for the parent, not
		 * for the intersection).
		 *
		 * Each keyword names something relative to WHERE the declaration is
		 * written, and one written where that thing does not exist is refused
		 * before the program runs. A CLOSURE is exempt — its scope is decided when
		 * it is bound — and so is a TRAIT, which defers the question to whatever
		 * composes it. An interface has no `parent` however many it extends.
		 *
		 * `static` is not a PARAMETER type in php's grammar at all: the modifier
		 * run ahead of this parser catches the bare and `&` spellings, and `?static`
		 * reaches here, where php answers with the parse error its grammar produces.
		 */
		for( i = 0; i < nAtoms && (iMixed < 0 || i <= iMixed); i++ ){
			const SyString *pKw;
			ph7_class *pScope;
			const char *zKw;
			if( aAtoms[i].nType != SXU32_HIGH ){
				continue;
			}
			pKw = &aAtoms[i].sClass;
			zKw = (pKw->nByte == 4 && SyStrnicmp(pKw->zString,"self",4) == 0)   ? "self"   :
			      (pKw->nByte == 6 && SyStrnicmp(pKw->zString,"parent",6) == 0) ? "parent" :
			      (pKw->nByte == 6 && SyStrnicmp(pKw->zString,"static",6) == 0) ? "static" : 0;
			if( zKw == 0 ){
				continue;
			}
			if( (bParamCtx || pGen->iTypeOwner == 1) && zKw[0] == 's' && zKw[1] == 't' ){
				/* GRAMMAR, not scope: `static` is no parameter type at all, nor a
				 * property's, so a CLOSURE is not exempt from this one. The modifier
				 * run ahead of this parser already catches the bare and `&`
				 * spellings; `?static` and `int|static` reach here. */
				PH7_GenCompileError(pGen, E_PARSE, nLine,
					"syntax error, unexpected token \"static\"");
				return SXERR_SYNTAX;
			}
			if( pGen->iSigScope == PH7_SIGSCOPE_CLOSURE || pGen->nParseOnly > 0 ){
				/* (a scope rule is the compiler's: a grammar-only read of the list,
				 * a hook's `set(parent $v)`, has nothing to say about it) */
				continue;
			}
			pScope = ( pGen->iSigScope == PH7_SIGSCOPE_FUNC ) ? 0 : pGen->pCurClass;
			if( pScope == 0 ){
				if( PH7_GenCompileError(pGen, E_ERROR, nLine,
					"Cannot use \"%s\" when no class scope is active", zKw) == SXERR_ABORT ){
					return SXERR_ABORT;
				}
				if( !pGen->bFatalHeld ){
					return SXERR_SYNTAX;
				}
				/* held: the signature reads on, a syntax error after it speaking
				 * instead (`function g() : static iterable {`) */
				pGen->bFatalArmed = 1;
				continue;
			}
			if( zKw[0] == 'p' && pGen->pCurBase == 0
			 && (pScope->iFlags & (PH7_CLASS_TRAIT|PH7_CLASS_LINT_UNBOUND)) == 0 ){
				if( PH7_GenCompileError(pGen, E_ERROR, nLine,
					"Cannot use \"parent\" when current class scope has no parent") == SXERR_ABORT ){
					return SXERR_ABORT;
				}
				if( !pGen->bFatalHeld ){
					return SXERR_SYNTAX;
				}
				pGen->bFatalArmed = 1;   /* held, as above (`: parent void`) */
				continue;
			}
		}
		for( i = 0; i < nAtoms; i++ ){
			if( i == iMixed && aGroupCount[aAtoms[i].nGroup] < 2 ){
				if( PH7_GenCompileError(pGen, E_ERROR, nLine,
					"Type mixed can only be used as a standalone type") == SXERR_ABORT ){
					return SXERR_ABORT;
				}
				if( !pGen->bFatalHeld ){
					return SXERR_SYNTAX;
				}
				pGen->bFatalArmed = 1;   /* held, as above */
				continue;
			}
			/* Intersection members must be class/interface types (PHP rejects
			 * scalars, `object`, and the pseudo-types `iterable`/`callable`/
			 * `true`/`false`/`mixed` in an intersection). */
			if( aGroupCount[aAtoms[i].nGroup] >= 2 ){
				int bClassLike = (aAtoms[i].nType == SXU32_HIGH);
				int bLowerKw = 0;
				if( bClassLike ){
					SyString *pC = &aAtoms[i].sClass;
					if( (pC->nByte == 8 && SyMemcmpNoCase(pC->zString,"iterable",8) == 0)
					 || (pC->nByte == 8 && SyMemcmpNoCase(pC->zString,"callable",8) == 0)
					 || (pC->nByte == 4 && SyMemcmpNoCase(pC->zString,"true",4) == 0)
					 || (pC->nByte == 5 && SyMemcmpNoCase(pC->zString,"false",5) == 0) ){
						bClassLike = 0;
					}else if( pC->nByte == 5 && SyMemcmpNoCase(pC->zString,"mixed",5) == 0 ){
						bClassLike = 0;
						bLowerKw = 2; /* php prints the keyword as it spells it */
					}
					/* A SCOPE keyword is class-like only where php can substitute a
					 * class NAME for it while the body compiles: `static` never (the
					 * called class is not known until the call), and `self`/`parent`
					 * not in a closure, a trait or an ANONYMOUS class, none of which
					 * has a name to put there. In a named class, interface or enum
					 * php resolves them and the intersection stands. */
					else if( pC->nByte == 6 && SyMemcmpNoCase(pC->zString,"static",6) == 0 ){
						bClassLike = 0;
						bLowerKw = 1; /* php prints the keyword, not what was written */
					}else if( (pC->nByte == 4 && SyMemcmpNoCase(pC->zString,"self",4) == 0)
					       || (pC->nByte == 6 && SyMemcmpNoCase(pC->zString,"parent",6) == 0) ){
						ph7_class *pScope = ( pGen->iSigScope == PH7_SIGSCOPE_FUNC )
							? 0 : pGen->pCurClass;
						if( pGen->iSigScope == PH7_SIGSCOPE_CLOSURE || pScope == 0
						 || (pScope->iFlags & (PH7_CLASS_TRAIT|PH7_CLASS_ANON)) != 0 ){
							bClassLike = 0;
						}
					}
				}
				if( !bClassLike ){
					const char *zName; sxu32 nName;
					if( bLowerKw == 2 ){
						zName = "mixed"; nName = sizeof("mixed")-1;
					}else if( aAtoms[i].nType == SXU32_HIGH && aAtoms[i].sClass.nByte == 8
					 && SyMemcmpNoCase(aAtoms[i].sClass.zString,"iterable",8) == 0 ){
						/* php has already expanded the alias by then */
						zName = "Traversable|array"; nName = sizeof("Traversable|array")-1;
					}else if( bLowerKw ){
						zName = "static"; nName = sizeof("static")-1;
					}else if( aAtoms[i].nType == SXU32_HIGH ){
						zName = aAtoms[i].sClass.zString; nName = aAtoms[i].sClass.nByte;
					}else{
						zName = aAtoms[i].zCanon; nName = aAtoms[i].nCanon;
					}
					if( PH7_GenCompileError(pGen, E_ERROR, nLine,
						"Type %.*s cannot be part of an intersection type",
						(int)nName, zName) == SXERR_ABORT ){
						return SXERR_ABORT;
					}
					if( !pGen->bFatalHeld ){
						return SXERR_SYNTAX;
					}
					/* held: the declaration reads on, a syntax error after the
					 * type speaking instead (`const int & X = 1;` is the `=`) */
					pGen->bFatalArmed = 1;
					bInterRefused = 1;
					continue;
				}
			}
			if( aAtoms[i].nType == UTA_NULL_FLAG ){
				bExplicitNull = 1;
			}else{
				bHasNonNull = 1;
			}
			/* Duplicate detection. Flag a repeat only within the same group
			 * (intersection dup `A&A`) or between two singleton groups (union dup
			 * `int|int` / `A|A`); a class appearing in two distinct intersection
			 * groups (`(A&B)|(A&C)`) is legal, so skip those pairs. (Exhaustive DNF
			 * subsumption — e.g. `(A&B)|A` — is deferred.) */
			for( j = 0; j < i; j++ ){
				int bDup = 0;
				int bSameGroup = (aAtoms[i].nGroup == aAtoms[j].nGroup);
				int bBothSingleton = (aGroupCount[aAtoms[i].nGroup] == 1
				                   && aGroupCount[aAtoms[j].nGroup] == 1);
				if( !bSameGroup && !bBothSingleton ) continue;
				const char *zHalf = 0; /* the half of `iterable` repeated */
				const PhlTypeAtom *pTrav = 0;
				if( bBothSingleton ){
					/* `bool|false`, `true|bool`: the literal type is in `bool` already,
					 * and php names it; `true|false` is `bool` spelt twice */
					int kI = GenAtomMaskKind(&aAtoms[i]), kJ = GenAtomMaskKind(&aAtoms[j]);
					int bLitI = aAtoms[i].nType == SXU32_HIGH && (kI == GEN_ATOM_TRUE || kI == GEN_ATOM_FALSE);
					int bLitJ = aAtoms[j].nType == SXU32_HIGH && (kJ == GEN_ATOM_TRUE || kJ == GEN_ATOM_FALSE);
					if( (bLitI && aAtoms[j].nType == MEMOBJ_BOOL) || (bLitJ && aAtoms[i].nType == MEMOBJ_BOOL) ){
						PH7_GenCompileError(pGen, E_ERROR, nLine,"Duplicate type %s is redundant",
							((bLitI ? kI : kJ) == GEN_ATOM_TRUE) ? "true" : "false");
						return SXERR_SYNTAX;
					}
					if( bLitI && bLitJ && kI != kJ ){
						PH7_GenCompileError(pGen, E_ERROR, nLine,
							"Type contains both true and false, bool must be used instead");
						return SXERR_SYNTAX;
					}
				}
				if( aAtoms[i].nType == aAtoms[j].nType ){
					if( aAtoms[i].nType == SXU32_HIGH
					 && GenAtomMaskKind(&aAtoms[i]) == GEN_ATOM_PLAIN && GenAtomMaskKind(&aAtoms[j]) == GEN_ATOM_PLAIN ){
						/* two class names: php compares them RESOLVED -- `self|B` in B,
						 * `parent|PARENT`, `B|\N\B` -- and names the type that way */
						SyBlob sI,sJ;
						SyBlobInit(&sI,&pGen->pVm->sAllocator);
						SyBlobInit(&sJ,&pGen->pVm->sAllocator);
						GenAtomResolvedName(pGen,&aAtoms[i],&sI);
						GenAtomResolvedName(pGen,&aAtoms[j],&sJ);
						if( SyBlobLength(&sI) == SyBlobLength(&sJ)
						 && SyMemcmpNoCase((const char *)SyBlobData(&sI),(const char *)SyBlobData(&sJ),SyBlobLength(&sI)) == 0 ){
							PH7_GenCompileError(pGen, E_ERROR, nLine,"Duplicate type %.*s is redundant",
								(int)SyBlobLength(&sI),(const char *)SyBlobData(&sI));
							SyBlobRelease(&sI);
							SyBlobRelease(&sJ);
							return SXERR_SYNTAX;
						}
						SyBlobRelease(&sI);
						SyBlobRelease(&sJ);
					}else if( aAtoms[i].nType == SXU32_HIGH ){
						if( aAtoms[i].sClass.nByte == aAtoms[j].sClass.nByte
						 && SyMemcmpNoCase(aAtoms[i].sClass.zString,
								aAtoms[j].sClass.zString,
								aAtoms[i].sClass.nByte) == 0 ){
							bDup = 1;
						}
					}else{
						bDup = 1;
					}
				}
				/* `iterable` is php's Traversable|array: either half beside it is
				 * a repeat, and php names the half -- `array` first, as it checks
				 * the built-in mask before the class list. */
				if( bBothSingleton ){
					int bIterI = GenAtomMaskKind(&aAtoms[i]) == GEN_ATOM_ITERABLE;
					int bIterJ = GenAtomMaskKind(&aAtoms[j]) == GEN_ATOM_ITERABLE;
					if( (bIterI && (bIterJ || aAtoms[j].nType == MEMOBJ_HASHMAP))
					 || (bIterJ && aAtoms[i].nType == MEMOBJ_HASHMAP) ){
						zHalf = "array";
					}else if( bIterI && GenAtomIsTraversable(&aAtoms[j]) ){
						pTrav = &aAtoms[j];
					}else if( bIterJ && GenAtomIsTraversable(&aAtoms[i]) ){
						pTrav = &aAtoms[i];
					}
					if( pTrav ){
						/* ...the class half as the declaration spelled it. */
						zHalf = pTrav->sClass.zString;
						if( pTrav->sClass.nByte > 0 && zHalf[0] == '\\' ){
							zHalf++;
						}
					}
					if( zHalf ){
						bDup = 1;
					}
				}
				if( bDup ){
					const char *zName;
					sxu32 nName;
					if( zHalf ){
						zName = zHalf;
						nName = pTrav ? (sxu32)(pTrav->sClass.nByte - (sxu32)(zHalf - pTrav->sClass.zString))
						              : (sxu32)SyStrlen(zHalf);
					}else if( aAtoms[i].nType == SXU32_HIGH ){
						zName = aAtoms[i].sClass.zString;
						nName = aAtoms[i].sClass.nByte;
					}else{
						zName = aAtoms[i].zCanon;
						nName = aAtoms[i].nCanon;
					}
					PH7_GenCompileError(pGen, E_ERROR, nLine,
						"Duplicate type %.*s is redundant", (int)nName, zName);
					return SXERR_SYNTAX;
				}
			}
			/* The member is read once its last atom is: compare it with the ones
			 * before it, as php does at that point. */
			if( i + 1 == nAtoms || aAtoms[i + 1].nGroup != aAtoms[i].nGroup ){
				int iFirst = i;
				while( iFirst > 0 && aAtoms[iFirst - 1].nGroup == aAtoms[i].nGroup ){
					iFirst--;
				}
				if( GenScreenDnfRedundant(pGen,aAtoms,iFirst,i + 1,nLine) ){
					return SXERR_SYNTAX;
				}
			}
		}
		{
			/* `object` already admits every class, so php refuses a class type
			 * beside it -- `static`, `self` and an intersection group included --
			 * naming the type as it prints it. */
			int bObject = 0, bClass = 0, k;
			for( k = 0; k < nAtoms && !bInterRefused; k++ ){
				/* (an intersection member already refused -- held -- is that
				 * declaration's answer: no later screen may turn it into a
				 * syntax error, which would discard it) */
				if( aAtoms[k].nType == MEMOBJ_OBJ ){
					bObject = 1;
				}else if( aAtoms[k].nType == SXU32_HIGH
				 && GenAtomMaskKind(&aAtoms[k]) == GEN_ATOM_PLAIN ){
					bClass = 1;
				}
			}
			if( bObject && bClass ){
				/* ...with `self` and `parent` printed as the classes they name. */
				PhlTypeAtom aNamed[PHL_UNION_MAX_ALTS];
				ph7_class *pScope = ( pGen->iSigScope == PH7_SIGSCOPE_FUNC
					|| pGen->iSigScope == PH7_SIGSCOPE_CLOSURE ) ? 0 : pGen->pCurClass;
				SyBlob sText;
				if( pScope && (pScope->iFlags & (PH7_CLASS_TRAIT|PH7_CLASS_ANON)) != 0 ){
					pScope = 0;
				}
				for( k = 0; k < nAtoms; k++ ){
					SyString *pC = &aAtoms[k].sClass;
					aNamed[k] = aAtoms[k];
					if( aAtoms[k].nType != SXU32_HIGH || pScope == 0 ){
						continue;
					}
					if( pC->nByte == 4 && SyMemcmpNoCase(pC->zString,"self",4) == 0 ){
						aNamed[k].sClass = pScope->sDisp;
					}else if( pC->nByte == 6 && SyMemcmpNoCase(pC->zString,"parent",6) == 0
					 && pGen->pCurBase ){
						aNamed[k].sClass = pGen->pCurBase->sDisp;
					}
				}
				SyBlobInit(&sText, &pGen->pVm->sAllocator);
				GenBuildUnionTypeText(&sText, aNamed, nAtoms,
					(bShortNullable || bExplicitNull) ? 1 : 0);
				PH7_GenCompileError(pGen, E_ERROR, nLine,
					"Type %.*s contains both object and a class type, which is redundant",
					(int)SyBlobLength(&sText), (const char *)SyBlobData(&sText));
				SyBlobRelease(&sText);
				return SXERR_SYNTAX;
			}
		}
		/* `void` and `never` are refused once the whole list is read: php's
		 * duplicate and object-and-class screens speak first. */
		for( i = 0; i < nAtoms; i++ ){
			if( aAtoms[i].nType == UTA_VOID_FLAG ){
				if( nAtoms > 1 ){
					PH7_GenCompileError(pGen, E_ERROR, nLine,
						"Void can only be used as a standalone type");
					return SXERR_CORRUPT;   /* (reported: no "no type here" on top) */
				}
				if( bShortNullable ){
					/* `?void` is `void|null`, a union, refused as any other -- and
					 * before the position is asked, as php does. */
					PH7_GenCompileError(pGen, E_ERROR, nLine,
						"Void can only be used as a standalone type");
					return SXERR_CORRUPT;
				}
				if( !bAllowVoid ){
					/* php names the position when it is a parameter's type, and the
					 * member when it is a property's or a class constant's. */
					if( GenStateMemberTypeRefused(pGen,nLine,"void") ){
						return SXERR_SYNTAX;
					}
					PH7_GenCompileError(pGen, E_ERROR, nLine,
						bParamCtx ? "void cannot be used as a parameter type"
						          : "void cannot be used here");
					return SXERR_SYNTAX;
				}
			}
			if( aAtoms[i].nType == UTA_NEVER_FLAG && !bInterRefused ){
				/* `never` is a bottom type usable only as a standalone RETURN
				 * type (never = the function does not return). Mirrors the void
				 * validation above; accepted here and enforced at compile time
				 * (explicit `return` banned) and run time (fall-off TypeError). */
				if( nAtoms > 1 || bShortNullable ){
					/* `?never` is `never|null`, a union — PHP reports it the
					 * same as any other non-standalone use. */
					PH7_GenCompileError(pGen, E_ERROR, nLine,
						"never can only be used as a standalone type");
					return SXERR_SYNTAX;
				}
				if( !bAllowVoid ){
					/* Return-only: params call with bAllowVoid=0. */
					if( GenStateMemberTypeRefused(pGen,nLine,"never") ){
						return SXERR_SYNTAX;
					}
					PH7_GenCompileError(pGen, E_ERROR, nLine,
						"never cannot be used as a parameter type");
					return SXERR_SYNTAX;
				}
			}
		}
		if( !bHasNonNull && bExplicitNull ){
			if( bShortNullable ){
				/* `?null` is not a valid type -- php's own sentence */
				PH7_GenCompileError(pGen, E_ERROR, nLine,
					"null cannot be marked as nullable");
				return SXERR_SYNTAX;
			}
			/* Bare `null` standalone type (PHP 8.2): represent it as the null
			 * type flag so enforcement accepts only null. The single-type fast
			 * path below leaves *pnType untouched when there is no non-null
			 * atom, so set it here. */
			*pnType = MEMOBJ_NULL;
		}
	}
	/* Compute nullability flag */
	if( bShortNullable || bExplicitNull ){
		*piTypeFlags |= iNullableFlag;
	}
	/* Build canonical type text */
	if( pTypeText ){
		SyBlob sBlob;
		SyBlobInit(&sBlob, &pGen->pVm->sAllocator);
		GenBuildUnionTypeText(&sBlob, aAtoms, nAtoms,
			(bShortNullable || bExplicitNull) ? 1 : 0);
		if( SyBlobLength(&sBlob) > 0 ){
			char *zDup = SyMemBackendStrDup(&pGen->pVm->sAllocator,
				(const char *)SyBlobData(&sBlob), SyBlobLength(&sBlob));
			if( zDup ){
				SyStringInitFromBuf(pTypeText, zDup, SyBlobLength(&sBlob));
			}
		}
		SyBlobRelease(&sBlob);
	}
	/* Decide single-type vs union storage. A "union" is anything with more
	 * than one non-null atom, OR a single class atom + null. Single scalar
	 * + null collapses to the existing nullable single-type fast path. */
	{
		int nNonNull = 0;
		int iNonNullIdx = -1;
		int i;
		for( i = 0; i < nAtoms; i++ ){
			if( aAtoms[i].nType != UTA_NULL_FLAG ){
				nNonNull++;
				iNonNullIdx = i;
			}
		}
		if( nNonNull <= 1 ){
			/* Fast path: store as single type. */
			if( iNonNullIdx >= 0 ){
				PhlTypeAtom *pA = &aAtoms[iNonNullIdx];
				if( pA->nType == SXU32_HIGH ){
					char *zDup = SyMemBackendStrDup(&pGen->pVm->sAllocator,
						pA->sClass.zString, pA->sClass.nByte);
					if( zDup == 0 ) return SXERR_ABORT;
					*pnType = SXU32_HIGH;
					if( pClass ) SyStringInitFromBuf(pClass, zDup, pA->sClass.nByte);
				}else if( pA->nType == UTA_VOID_FLAG ){
					*pnType = MEMOBJ_VOID;
				}else if( pA->nType == UTA_NEVER_FLAG ){
					*pnType = MEMOBJ_NEVER;
				}else{
					*pnType = pA->nType;
				}
			}
		}else{
			/* True union — populate the alts set, leave *pnType = 0. */
			*piTypeFlags |= iUnionFlag;
			for( i = 0; i < nAtoms; i++ ){
				ph7_type_alt sAlt;
				if( aAtoms[i].nType == UTA_NULL_FLAG ) continue;
				SyZero(&sAlt, sizeof(sAlt));
				sAlt.nGroup = aAtoms[i].nGroup; /* preserve intersection grouping */
				if( aAtoms[i].nType == SXU32_HIGH ){
					char *zDup = SyMemBackendStrDup(&pGen->pVm->sAllocator,
						aAtoms[i].sClass.zString, aAtoms[i].sClass.nByte);
					if( zDup == 0 ) return SXERR_ABORT;
					sAlt.nType = SXU32_HIGH;
					SyStringInitFromBuf(&sAlt.sClass, zDup, aAtoms[i].sClass.nByte);
				}else{
					sAlt.nType = aAtoms[i].nType;
					SyStringInitFromBuf(&sAlt.sClass, 0, 0);
				}
				SySetPut(pAlts, (const void *)&sAlt);
			}
		}
	}
	return SXRET_OK;
}

/* Is zName one of the magic methods whose return value php never uses -- the ones
 * its declaration screen types `void` (__destruct, __clone, __set, __unset,
 * __unserialize, __wakeup)? */
static int GenStateMagicReturnsVoid(const SyString *pName)
{
	static const char *azVoid[] = { "__destruct","__clone","__set","__unset","__unserialize","__wakeup" };
	sxu32 k;
	for( k = 0 ; k < SX_ARRAYSIZE(azVoid) ; k++ ){
		if( pName->nByte == SyStrlen(azVoid[k]) && SyStrnicmp(pName->zString,azVoid[k],pName->nByte) == 0 ){
			return 1;
		}
	}
	return 0;
}
/*
 * php 8.5's `#[\NoDiscard]`, decided where the declaration is WRITTEN.
 *
 * The attribute says a caller must do something with the answer, so php refuses
 * it on a declaration that HAS no answer -- a `void` or `never` return type --
 * and on a constructor, which is called for its object rather than its return.
 * The nouns are php's: a "function" everywhere but a class body, where the same
 * sentence says "method". Run once the return type is parsed, since that is
 * what it judges; a declaration that already failed says nothing more.
 */
PH7_PRIVATE sxi32 GenStateApplyNoDiscard(ph7_gen_state *pGen,ph7_vm_func *pFunc,
	ph7_class *pClass,int bCtor)
{
	ph7_attribute *aAttr = (ph7_attribute *)SySetBasePtr(&pFunc->aAttrs);
	const char *zKind = pClass ? "method" : "function";
	sxu32 n;
	if( (pFunc->iFlags & VM_FUNC_REF_RETURN) && pFunc->nReturnType == MEMOBJ_VOID
	 && SySetUsed(&pFunc->aReturnUnion) < 1 ){
		/* `function &f(): void`: there is nothing to reference, and php deprecates
		 * every such declaration ("Returning by reference from a void function is
		 * deprecated") -- deprecated surface, which the scope policy refuses, as
		 * it refuses a by-reference set hook */
		if( pClass ){
			return PH7_GenCompileError(&(*pGen),E_ERROR,pFunc->nLine,
				"%z::%z(): Returning by reference from a void function is not supported",
				&pClass->sDisp,&pFunc->sName);
		}
		return PH7_GenCompileError(&(*pGen),E_ERROR,pFunc->nLine,
			"%z(): Returning by reference from a void function is not supported",
			SyStringLength(&pFunc->sClosureName) > 0 ? &pFunc->sClosureName : &pFunc->sName);
	}
	for( n = 0 ; n < SySetUsed(&pFunc->aAttrs) ; ++n ){
		if( SyStringLength(&aAttr[n].sName) != sizeof("NoDiscard")-1
		 || SyStrnicmp(SyStringData(&aAttr[n].sName),"NoDiscard",sizeof("NoDiscard")-1) != 0 ){
			continue;
		}
		if( bCtor || (pClass && GenStateMagicReturnsVoid(&pFunc->sName)) ){
			/* (a magic method whose return php discards by its nature) */
			return PH7_GenCompileError(&(*pGen),E_ERROR,pFunc->nLine,
				"Method %z::%z cannot be #[\\NoDiscard]",&pClass->sDisp,&pFunc->sName);
		}
		if( pFunc->nReturnType == MEMOBJ_VOID ){
			return PH7_GenCompileError(&(*pGen),E_ERROR,pFunc->nLine,
				"A void %s does not return a value, but #[\\NoDiscard] requires a return value",
				zKind);
		}
		if( pFunc->nReturnType == MEMOBJ_NEVER ){
			return PH7_GenCompileError(&(*pGen),E_ERROR,pFunc->nLine,
				"A never returning %s does not return a value, but #[\\NoDiscard] requires a return value",
				zKind);
		}
		pFunc->iFlags |= VM_FUNC_NODISCARD;
		return SXRET_OK;
	}
	return SXRET_OK;
}
/*
 * Parse a return type declaration (`: type`) after a function/method signature.
 * pGen->pIn should point to the token after `)`.
 * Sets pFunc->nReturnType and pFunc->sReturnClass.
 * Handles: `: int`, `: string`, `: bool`, `: float`, `: array`, `: void`,
 *          `: self`, `: parent`, `: static`, `: ClassName`, nullable `: ?type`,
 *          and union types `: T|U`.
 */
PH7_PRIVATE sxi32 GenStateParseReturnType(ph7_gen_state *pGen, ph7_vm_func *pFunc, const char *zAfter)
{
	sxi32 iFlags = 0;
	sxi32 rc;
	sxu32 nLine;
	pFunc->nReturnType = 0;
	SyStringInitFromBuf(&pFunc->sReturnClass, 0, 0);
	SyStringInitFromBuf(&pFunc->sReturnTypeName, 0, 0);
	/* Reset ALL declared-return-type state, not just the scalar fields: this
	 * parser can legitimately run twice for one closure (legacy pre-use colon
	 * position + the php post-use position). Leaving stale union alternatives
	 * or the nullable flag behind merges two declarations — enforcement then
	 * honored a wiped `: int|string` over the real `: bool`. */
	SySetReset(&pFunc->aReturnUnion);
	pFunc->iFlags &= ~VM_FUNC_RETURN_NULLABLE;
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_COLON) == 0 ){
		return SXRET_OK;
	}
	pGen->pIn++; /* Skip ':' */
	if( pGen->pIn >= pGen->pEnd ){
		/* The slice ends where the type belongs (`fn () : : int`, the second
		 * colon cutting it): php names what stands there, wanting nothing */
		if( PH7_GenSyntaxError(pGen,0,0) == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		return SXERR_SYNTAX;
	}
	if( (pGen->pIn->nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_NSSEP|PH7_TK_LPAREN)) == 0
	 && !((pGen->pIn->nType & PH7_TK_OP) && pGen->pIn->sData.nByte == 1 && pGen->pIn->sData.zString[0] == '?') ){
		/* No type opens there (`: :`, `: ;`): php's parser names the token,
		 * wanting nothing it could list -- whatever follows a whole type */
		if( PH7_GenSyntaxError(pGen,pGen->pIn,0) == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		return SXERR_SYNTAX;
	}
	nLine = pGen->pIn->nLine;
	rc = GenStateParseUnionTypeDecl(
		pGen,
		&pFunc->nReturnType,
		&pFunc->sReturnClass,
		&pFunc->aReturnUnion,
		&iFlags,
		&pFunc->sReturnTypeName,
		VM_FUNC_RETURN_NULLABLE, /* nullability flag — a null alternative isn't stored
		                          * in aReturnUnion, so the func carries it explicitly */
		/* iUnionFlag */ 0,
		/* bAllowVoid */ 1, /* bParamCtx */ 0, zAfter,
		nLine);
	if( rc == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	if( rc == SXERR_CORRUPT && pGen->bFatalHeld && pGen->nErr == (sxu32)pGen->nFatal ){
		/* A compile fatal held back (`: ?void`): php had parsed the declaration,
		 * so read on past the type -- a syntax error after it is php's answer */
		while( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & (PH7_TK_OCB|PH7_TK_SEMI|PH7_TK_ARRAY_OP)) == 0 ){
			pGen->pIn++;
		}
		pGen->bFatalArmed = 1;
		return SXRET_OK;
	}
	if( rc == SXERR_CORRUPT ){
		/* Error already reported */
		return SXERR_SYNTAX;
	}
	if( rc == SXERR_SYNTAX ){
		/* No type where one must stand (`): ;`, `): {`, `): ?{`): php's parser
		 * names the token, and wants nothing it could name in particular */
		if( PH7_GenSyntaxError(pGen,pGen->pIn < pGen->pEnd ? pGen->pIn : 0,0) == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		return SXERR_SYNTAX;
	}
	pFunc->iFlags |= (iFlags & VM_FUNC_RETURN_NULLABLE);
	return SXRET_OK;
}

/*
 * A parameter list the FILE ended in (`function f($a $b`), pIn at its first token:
 * php's parser reads the parameters down to the end, so their own parse error is the
 * answer, and only a list that runs clean meets the scanner's `Unclosed '('` (a
 * parameter the end cuts short reports that itself, through PH7_GenSyntaxError).
 * Read them into a scratch function with nothing but the grammar allowed to speak.
 * Answers 1 when that reported the error; the cursor is left where it was.
 */
PH7_PRIVATE int GenStateParamsRanOutFail(ph7_gen_state *pGen)
{
	/* The list runs to the end of the FILE, past whatever slice the caller had
	 * (an arrow function's or a closure's node stops at the statement's `;`). */
	return GenStateParamsReadFail(pGen,
		&((SyToken *)SySetBasePtr(pGen->pTokenSet))[SySetUsed(pGen->pTokenSet)]);
}
/*
 * The same read of a parameter list at pIn that ends at pListEnd -- its `)`, or
 * the end of the file for one the input ran out in. Answers 1 when it refused.
 */
PH7_PRIVATE int GenStateParamsReadFail(ph7_gen_state *pGen,SyToken *pListEnd)
{
	return GenStateParamsShape(pGen,pListEnd,0);
}
/*
 * ...and what that read found, into *pShape when it is not 0: the count of
 * parameters and the first one's flags and type -- what php's tree says of a
 * list before any type of it compiles (a set hook's rules ask it first).
 */
PH7_PRIVATE int GenStateParamsShape(ph7_gen_state *pGen,SyToken *pListEnd,ph7_params_shape *pShape)
{
	SyToken *pSaveIn = pGen->pIn,*pSaveEnd = pGen->pEnd;
	sxu32 nErr = pGen->nErr;
	ph7_vm_func sScratch;
	SySet aScratch;
	SySet *pInstrContainer;
	PH7_VmInitFuncState(pGen->pVm,&sScratch,"",0,0,0);
	SySetInit(&aScratch,&pGen->pVm->sAllocator,sizeof(VmInstr));
	pInstrContainer = PH7_VmGetByteCodeContainer(pGen->pVm);
	PH7_VmSetByteCodeContainer(pGen->pVm,&aScratch);
	pGen->pEnd = pListEnd;
	pGen->nParseOnly++;
	GenStateCollectFuncArgs(&sScratch,&(*pGen),pGen->pEnd,0,0);
	pGen->nParseOnly--;
	if( pShape ){
		SyZero(pShape,sizeof(*pShape));
		pShape->nArg = SySetUsed(&sScratch.aArgs);
		if( pShape->nArg > 0 ){
			ph7_vm_func_arg *pA = (ph7_vm_func_arg *)SySetBasePtr(&sScratch.aArgs);
			pShape->iFlags = pA->iFlags;
			pShape->bTyped = pA->sTypeName.nByte > 0;
			pShape->bDefault = (pA->iFlags & VM_FUNC_ARG_HAS_DEF) || SySetUsed(&pA->aByteCode) > 0;
			pShape->sName = pA->sName;
		}
	}
	PH7_VmSetByteCodeContainer(pGen->pVm,pInstrContainer);
	SySetRelease(&aScratch);
	SySetRelease(&sScratch.aArgs);
	SySetRelease(&sScratch.aStatic);
	SySetRelease(&sScratch.aByteCode);
	SySetRelease(&sScratch.aClosureEnv);
	if( sScratch.pCvSrc ){
		SySetRelease(sScratch.pCvSrc);
		SyMemBackendFree(&pGen->pVm->sAllocator,sScratch.pCvSrc);
	}
	SySetRelease(&sScratch.aReturnUnion);
	SySetRelease(&sScratch.aAttrs);
	pGen->pIn = pSaveIn;
	pGen->pEnd = pSaveEnd;
	return pGen->nErr != nErr;
}
/*
 * An attribute group in a signature's tail, between the parameter list's `)`
 * and the body (`function f() #[A] {}`, `): int #[A] {`): php names its `#[`,
 * wanting the body's opener -- or nothing it can list right after a type's
 * `:`, `?`, `|` or `&`. The scan stops at the body and at any token no
 * signature takes (that one is the signature reader's to name). Answers 1 with
 * *pRc when it refused.
 */
PH7_PRIVATE int GenStateSigTailAttrStray(ph7_gen_state *pGen,SyToken *pFrom,const char *zBodyWant,sxi32 *pRc)
{
	SyToken *p;
	sxi32 iDepth = 0;
	int bColon = 0;   /* the return type's `:` was met: no second one goes on */
	for( p = pFrom ; p < pGen->pEnd ; p++ ){
		int bEnd = iDepth == 0 && ( (p->nType & (PH7_TK_OCB|PH7_TK_SEMI|PH7_TK_ARRAY_OP))
		                         || (bColon && (p->nType & PH7_TK_COLON)) );
		if( iDepth == 0 && (p->nType & PH7_TK_COLON) ){
			bColon = 1;
		}
		if( !bEnd && (p->nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_NSSEP|PH7_TK_FQNAME|PH7_TK_COLON|PH7_TK_DOLLAR
		                          |PH7_TK_AMPER|PH7_TK_COMMA|PH7_TK_LPAREN|PH7_TK_RPAREN)) == 0
		 && !((p->nType & PH7_TK_OP) && p->sData.nByte == 1
		      && (p->sData.zString[0] == '?' || p->sData.zString[0] == '|' || p->sData.zString[0] == '&')) ){
			return 0;
		}
		if( iDepth == 0 ){
			const char *zWant = zBodyWant;
			if( p > pFrom && ( (p[-1].nType & (PH7_TK_COLON|PH7_TK_AMPER|PH7_TK_LPAREN))
			  || ((p[-1].nType & PH7_TK_OP) && p[-1].sData.nByte == 1
			      && (p[-1].sData.zString[0] == '?' || p[-1].sData.zString[0] == '|' || p[-1].sData.zString[0] == '&')) ) ){
				zWant = 0;
			}else if( p > pFrom && (p[-1].nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(p[-1].pUserData) == PH7_TKWRD_USE ){
				zWant = "\"(\"";   /* `use #[A] (`: the import list's `(` was wanted */
			}
			if( PH7_GenAttrStrayAt(pGen,p,zWant,pRc) ){
				return 1;
			}
		}
		if( bEnd ){
			return 0;
		}
		if( p->nType & PH7_TK_LPAREN ){
			iDepth++;
		}else if( (p->nType & PH7_TK_RPAREN) && iDepth > 0 ){
			iDepth--;
		}
	}
	return 0;
}
PH7_PRIVATE sxi32 GenStateCompileFunc(
	ph7_gen_state *pGen, /* Code generator state */
	SyString *pName,     /* Function name. NULL otherwise */
	sxi32 iFlags,        /* Control flags */
	int bHandleClosure,  /* TRUE if we are dealing with a closure */
	sxu32 nKwLine,       /* Line of the 'function' keyword: php's line for the declaration */
	ph7_vm_func **ppFunc /* OUT: function state */
	)
{
	ph7_vm_func *pFunc;
	SyToken *pEnd;
	sxu32 nLine;
	char *zName;
	sxi32 rc;
	/* Extract line number */
	nLine = pGen->pIn->nLine;
	if( PH7_GenAttrStrayAt(pGen,pGen->pIn,"\"(\"",&rc) ){
		/* `function f #[A] ()`: no attribute group goes between the name and
		 * the parameter list */
		pGen->pIn = pGen->pEnd;
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
	}
	/* Jump the left parenthesis '(' */
	pGen->pIn++;
	/* Delimit the function signature */
	PH7_DelimitNestedTokens(pGen->pIn,pGen->pEnd,PH7_TK_LPAREN /* '(' */,PH7_TK_RPAREN /* ')' */,&pEnd);
	if( pEnd < pGen->pEnd && PH7_ExprSpanCrossesBrackets(&pGen->pIn[-1],pEnd) && GenStateParamsRanOutFail(pGen) ){
		/* `function f(public } $v)`: php's parser reads the parameters down to
		 * the `}` its scanner refuses, ahead of anything the list would compile */
		pGen->pIn = pGen->pEnd;
		return SXRET_OK;
	}
	if( pEnd >= pGen->pEnd ){
		char cOpen;
		sxu32 nOpenLine;
		/* Syntax error. When the FILE ran out inside the list, the parameters'
		 * own parse error comes first, else php's scanner answers, naming the
		 * bracket still open. */
		if( PH7_GenOpenBracketAtEof(pGen,&cOpen,&nOpenLine) ){
			rc = GenStateParamsRanOutFail(pGen) ? SXRET_OK : PH7_GenSyntaxError(pGen,0,0);
		}else if( GenStateParamsRanOutFail(pGen) ){
			/* ...and when it did not (`function f ( $a = 1 ; }`), they are still
			 * what php's parser reads first */
			rc = SXRET_OK;
		}else{
			rc = PH7_GenSyntaxError(pGen,pGen->pIn < pGen->pEnd ? pGen->pIn : 0,"variable");
		}
		(void)pName;
		if( rc == SXERR_ABORT ){
			/* Error count limit reached,abort immediately */
			return SXERR_ABORT;
		}
		pGen->pIn = pGen->pEnd;
		return SXRET_OK;
	}
	/* Create the function state */
	pFunc = (ph7_vm_func *)SyMemBackendPoolAlloc(&pGen->pVm->sAllocator,sizeof(ph7_vm_func));
	if( pFunc == 0 ){
		goto OutOfMem;
	}
	/* Build the function name, prepending namespace if active.
	 * A NAMED function (never a closure) also answers to php's import rules: its
	 * short name must not already be a local `use function` import, and the name it
	 * takes is remembered so a later `use function` in this unit sees it. */
	if( SyBlobLength(&pGen->sNamespace) > 0 && !bHandleClosure ){
		SyBlob sFQN;
		sxu32 nLen;
		SyBlobInit(&sFQN,&pGen->pVm->sAllocator);
		SyBlobAppend(&sFQN,SyBlobData(&pGen->sNamespace),SyBlobLength(&pGen->sNamespace));
		SyBlobAppend(&sFQN,"\\",1);
		SyBlobAppend(&sFQN,pName->zString,pName->nByte);
		nLen = (sxu32)SyBlobLength(&sFQN);
		zName = SyMemBackendStrDup(&pGen->pVm->sAllocator,(const char *)SyBlobData(&sFQN),nLen);
		SyBlobRelease(&sFQN);
		if( zName == 0 ){
			goto OutOfMem;
		}
		PH7_VmInitFuncState(pGen->pVm,pFunc,zName,nLen,iFlags,0);
	}else{
		zName = SyMemBackendStrDup(&pGen->pVm->sAllocator,pName->zString,pName->nByte);
		if( zName == 0 ){
			goto OutOfMem;
		}
		PH7_VmInitFuncState(pGen->pVm,pFunc,zName,pName->nByte,iFlags,0);
	}
	if( !bHandleClosure ){
		if( GenStateGuardImportRedeclare(pGen,1,pName,&pFunc->sName,nLine) == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		GenStateRecordDeclaredName(pGen,1,&pFunc->sName);
	}
	/* Take php's `{closure:SCOPE:LINE}` name the caller built for this closure. It has to
	 * land here, ahead of the body, because a __FUNCTION__ inside the body reads it at
	 * compile time — and it must be cleared, since a NESTED declaration reaches this same
	 * point and would otherwise inherit its parent's. */
	if( SyStringLength(&pGen->sPendingClosureName) > 0 ){
		if( bHandleClosure ){
			pFunc->sClosureName = pGen->sPendingClosureName;
			pFunc->sClosureScope = pGen->sPendingClosureScope;
		}
		SyStringInitFromBuf(&pGen->sPendingClosureName,0,0);
	}
	/* Fallback start line (the '(' token); callers that know the line of the
	 * 'function'/'fn' keyword overwrite this with the exact PHP getStartLine. */
	pFunc->nLine = nLine;
	GenStateConsumeDoc(&(*pGen),&pFunc->sDoc);
	pGen->nAttrLineHint = nKwLine;   /* (the `function` keyword's line) */
	if( GenStateConsumeAttrsFor(&(*pGen),pFunc,&pFunc->aAttrs) == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	if( GenStateCheckAttrPlacement(&(*pGen),&pFunc->aAttrs,nKwLine,2,2,0,0) == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	/* Whose signature this is, for php's scope-keyword screen (see iSigScope): a
	 * closure's is EXEMPT, and a NAMED function has no class scope even when it is
	 * written inside a method body. */
	{
		int iSavedSig = pGen->iSigScope;
		sxu32 nErrSig = pGen->nErr;   /* errors before the parameters are read */
		pGen->iSigScope = bHandleClosure ? PH7_SIGSCOPE_CLOSURE : PH7_SIGSCOPE_FUNC;
		if( pGen->pIn < pEnd || (pGen->pIn == pEnd && PH7_GenAttrKeyedTo(pGen,pEnd)) ){
			/* Collect function arguments (a group alone, `( #[A] )`, is read too) */
			rc = GenStateCollectFuncArgs(pFunc,&(*pGen),pEnd,0,0);
			if( rc == SXERR_ABORT ){
				/* Don't worry about freeing memory, everything will be released shortly */
				pGen->iSigScope = iSavedSig;
				return SXERR_ABORT;
			}
		}
		/* Point past ')' and parse optional return type ': type' */
		pGen->pIn = &pEnd[1];
		if( pGen->nErr == nErrSig && GenStateSigTailAttrStray(pGen,&pEnd[1],"\"{\"",&rc) ){
			pGen->iSigScope = iSavedSig;
			pGen->pIn = pGen->pEnd;
			return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
		}
		{
			sxi32 rcRt = GenStateParseReturnType(pGen, pFunc, "\"{\"");
			pGen->iSigScope = iSavedSig;
			if( rcRt == SXERR_ABORT ){
				return SXERR_ABORT;
			}else if( rcRt == SXERR_SYNTAX && pGen->bFatalHeld ){
				/* The type was refused, not misspelt (`: static` with no class): the
				 * rest of it is stepped over, and what follows it read as php's
				 * parser would -- a body, or the token standing in its place */
				while( pGen->pIn < pGen->pEnd
				 && ( (pGen->pIn->nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_NSSEP|PH7_TK_LPAREN|PH7_TK_RPAREN|PH7_TK_AMPER))
				   || ((pGen->pIn->nType & PH7_TK_OP) && pGen->pIn->sData.nByte == 1
				       && (pGen->pIn->sData.zString[0] == '|' || pGen->pIn->sData.zString[0] == '?')) ) ){
					pGen->pIn++;
				}
				if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_OCB) == 0 ){
					pGen->bFatalArmed = 1;
					rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn < pGen->pEnd ? pGen->pIn : 0,"\"{\"");
					return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
				}
			}else if( rcRt == SXERR_SYNTAX ){
				return SXERR_SYNTAX;
			}
		}
		if( pGen->bFatalHeld ){
			/* A signature refused (`function f(public $x)`) is php's refusal once
			 * the file parsed: the body is read on in step with its grammar, and a
			 * syntax error there is php's answer instead */
			pGen->bFatalArmed = 1;
		}
	}
	/* php's #[\NoDiscard] declaration rules, which want the return type. A
	 * closure's second (post-`use`) return-type parse re-runs below; the flag is
	 * idempotent and the refusals are the same either way. */
	if( GenStateApplyNoDiscard(&(*pGen),pFunc,0,0) == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	if( bHandleClosure ){
		ph7_vm_func_closure_env sEnv;
		int got_this = 0; /* TRUE if $this have been seen */
		if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_KEYWORD)
			&& SX_PTR_TO_INT(pGen->pIn->pUserData) == PH7_TKWRD_USE ){
				sxu32 nLineLocal = pGen->pIn->nLine;
				int iUseAt;
				/* Closure,record environment variable */
				pGen->pIn++;
				if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_LPAREN) == 0 ){
					rc = PH7_GenCompileError(pGen,E_PARSE,nLineLocal,"Closure: Unexpected token. Expecting a left parenthesis '('");
					if( rc == SXERR_ABORT ){
						return SXERR_ABORT;
					}
				}
				pGen->pIn++; /* Jump the left parenthesis or any other unexpected token */
				/* Compile until we hit the first closing parenthesis. php's
				 * lexical_var_list: entries separated by single commas, one trailing
				 * comma allowed, never empty -- and its parse error names what it
				 * wanted where the list went wrong (iUseAt: 0 before the first entry,
				 * 1 after a comma, 2 after an entry). */
				iUseAt = 0;
				while( pGen->pIn < pGen->pEnd ){
					int iFlagsLocal = 0;
					if( PH7_GenAttrStrayAt(pGen,pGen->pIn,iUseAt == 0 ? "variable or \"&\" or token \"&\"" : "\")\"",&rc)
					 || ( (pGen->pIn->nType & PH7_TK_AMPER) && &pGen->pIn[1] < pGen->pEnd
					   && PH7_GenAttrStrayAt(pGen,&pGen->pIn[1],"variable",&rc) ) ){
						/* `use ( #[A] $c`: a captured variable takes no attribute group */
						return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					}
					if( pGen->pIn->nType & PH7_TK_RPAREN ){
						if( iUseAt == 0 ){
							rc = PH7_GenSyntaxError(pGen,pGen->pIn,"variable or \"&\" or token \"&\"");
							return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
						}
						pGen->pIn++; /* Jump the closing parenthesis */
						break;
					}
					if( iUseAt == 2 ){
						if( (pGen->pIn->nType & PH7_TK_COMMA) == 0 ){
							rc = PH7_GenSyntaxError(pGen,pGen->pIn,"\")\"");
							return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
						}
						pGen->pIn++;
						iUseAt = 1;
						continue;
					}
					nLineLocal = pGen->pIn->nLine;
					if( pGen->pIn->nType & PH7_TK_AMPER ){
						/* Capture by reference: OP_LOAD_CLOSURE binds the env entry
						 * to the variable's memory slot instead of copying its value. */
						iFlagsLocal = VM_FUNC_ARG_BY_REF;
						pGen->pIn++;
					}
					if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_DOLLAR) == 0 || &pGen->pIn[1] >= pGen->pEnd
						|| (pGen->pIn[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0 || !PH7_TokenFollowsDollar(&pGen->pIn[1]) ){
							rc = PH7_GenSyntaxError(pGen,pGen->pIn < pGen->pEnd ? pGen->pIn : 0,
								iFlagsLocal ? "variable"
								: (iUseAt == 0 ? "variable or \"&\" or token \"&\"" : "\")\""));
							return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
					}else{
						SyString *pNameLocal;
						char *zDup;
						/* Duplicate variable name */
						pNameLocal = &pGen->pIn[1].sData;
						if( pNameLocal->nByte == sizeof("this")-1
						 && SyMemcmp(pNameLocal->zString,"this",sizeof("this")-1) == 0 ){
							/* php's compile fatal: a closure gets $this by binding, never
							 * by import. */
							rc = PH7_GenCompileError(pGen,E_ERROR,nLineLocal,
								"Cannot use $this as lexical variable");
							return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
						}
						if( PH7_VmIsAutoGlobal(pNameLocal->zString,pNameLocal->nByte) ){
							/* php's compile fatal. It is a real protection, not a
							 * style rule: the import resolves through hSuper, so
							 * installing the captured value would overwrite the
							 * superglobal's own slot — `use ($GLOBALS)` replaced the
							 * live symbol-table view with a snapshot and every later
							 * global went missing program-wide. */
							rc = PH7_GenCompileError(pGen,E_ERROR,nLineLocal,
								"Cannot use auto-global as lexical variable");
							if( rc == SXERR_ABORT ){
								return SXERR_ABORT;
							}
							return SXERR_SYNTAX;
						}
						{
							/* php's other refusal of an import made as each is read: a name
							 * imported twice (a parameter's name is asked after the list). */
							ph7_vm_func_closure_env *aEnv = (ph7_vm_func_closure_env *)SySetBasePtr(&pFunc->aClosureEnv);
							sxu32 k;
							for( k = 0 ; k < SySetUsed(&pFunc->aClosureEnv) ; ++k ){
								if( aEnv[k].sName.nByte == pNameLocal->nByte
								 && SyMemcmp(aEnv[k].sName.zString,pNameLocal->zString,pNameLocal->nByte) == 0 ){
									rc = PH7_GenCompileError(pGen,E_ERROR,nLineLocal,
										"Cannot use variable $%z twice",pNameLocal);
									return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
								}
							}
						}
						/* the interned spelling: a by-reference capture of a variable
						 * not yet there creates it in the declaring frame keyed by
						 * these bytes, and it outlives the declaration */
						zDup = (char *)PH7_GenInternVarName(&(*pGen),pNameLocal);
						if( zDup ){
							/* Zero the structure */
							SyZero(&sEnv,sizeof(ph7_vm_func_closure_env));
							sEnv.iFlags = iFlagsLocal;
							sEnv.nLine = nLineLocal; /* the capture's own source line (php warns here) */
							sEnv.nIdx = SXU32_HIGH;
							PH7_MemObjInit(pGen->pVm,&sEnv.sValue);
							SyStringInitFromBuf(&sEnv.sName,zDup,pNameLocal->nByte);
							if( !got_this && pNameLocal->nByte == sizeof("this")-1 &&
								SyMemcmp((const void *)zDup,(const void *)"this",sizeof("this")-1) == 0 ){
									got_this = 1;
							}
							/* Save imported variable */
							SySetPut(&pFunc->aClosureEnv,(const void *)&sEnv);
						}else{
							 PH7_GenCompileError(pGen,E_ERROR,nLine,"Fatal, PH7 is running out of memory");
							 return SXERR_ABORT;
						}
					}
					pGen->pIn += 2; /* $ + variable name */
					iUseAt = 2;
				}
				{
					/* ...and once the list is read, an import a parameter already
					 * names (php's zend_compile_closure_uses order). */
					ph7_vm_func_closure_env *aEnv = (ph7_vm_func_closure_env *)SySetBasePtr(&pFunc->aClosureEnv);
					ph7_vm_func_arg *aArgs = (ph7_vm_func_arg *)SySetBasePtr(&pFunc->aArgs);
					sxu32 k,j;
					for( k = 0 ; k < SySetUsed(&pFunc->aClosureEnv) ; ++k ){
						for( j = 0 ; j < SySetUsed(&pFunc->aArgs) ; ++j ){
							if( aArgs[j].sName.nByte == aEnv[k].sName.nByte
							 && SyMemcmp(aArgs[j].sName.zString,aEnv[k].sName.zString,aEnv[k].sName.nByte) == 0 ){
								/* php names the LIST's line: where its first import is */
								rc = PH7_GenCompileError(pGen,E_ERROR,aEnv[0].nLine,
									"Cannot use lexical variable $%z as a parameter name",&aEnv[k].sName);
								if( rc == SXERR_ABORT || !pGen->bFatalHeld ){
									return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
								}
								/* held: what follows the use list still parses first */
								pGen->bFatalArmed = 1;
								k = SySetUsed(&pFunc->aClosureEnv);
								break;
							}
						}
					}
				}
				/* php 7.1+: the return type follows the use clause —
				 * `function (...) use (...) : int {`. Gated on the colon:
				 * GenStateParseReturnType resets the type fields at entry,
				 * so an unconditional call would wipe a type parsed at the
				 * legacy pre-use position. */
				if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_COLON) ){
					/* still the closure's signature: its scope words are exempt
					 * (`function () use ($b): self {}` is php's, anywhere) */
					int iSavedSig2 = pGen->iSigScope;
					sxi32 rcRt2;
					pGen->iSigScope = PH7_SIGSCOPE_CLOSURE;
					rcRt2 = GenStateParseReturnType(&(*pGen),pFunc,"\"{\"");
					pGen->iSigScope = iSavedSig2;
					if( rcRt2 == SXERR_ABORT ){
						return SXERR_ABORT;
					}else if( rcRt2 == SXERR_SYNTAX ){
						return SXERR_SYNTAX;
					}
					/* The type this closure really declared is only known now. */
					if( GenStateApplyNoDiscard(&(*pGen),pFunc,0,0) == SXERR_ABORT ){
						return SXERR_ABORT;
					}
				}
		}
		if( !got_this && (iFlags & VM_FUNC_STATIC_CL) == 0 ){
			/* Make the $this variable [Current processed Object (class instance)]
			 * available to the closure environment — for EVERY non-static
			 * anonymous function, use list or not (php binds $this to any
			 * closure declared in a method; pre-fix only `use (...)` closures
			 * captured it). Flagged VM_FUNC_ARG_IGNORE so the null capture of
			 * a global-scope closure is silently dropped at install. A static
			 * closure never binds $this (php). */
			/* (the interned spelling, like every capture's name) */
			SyString sThisName;
			char *zThis;
			SyStringInitFromBuf(&sThisName,"this",sizeof("this")-1);
			zThis = (char *)PH7_GenInternVarName(&(*pGen),&sThisName);
			if( zThis == 0 ){
				PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn->nLine,"PH7 engine is running out of memory");
				return SXERR_ABORT;
			}
			SyZero(&sEnv,sizeof(ph7_vm_func_closure_env));
			sEnv.iFlags = VM_FUNC_ARG_IGNORE; /* Do not install if NULL */
			sEnv.nIdx = SXU32_HIGH;
			PH7_MemObjInit(pGen->pVm,&sEnv.sValue);
			SyStringInitFromBuf(&sEnv.sName,zThis,sizeof("this")-1);
			SySetPut(&pFunc->aClosureEnv,(const void *)&sEnv);
		}
		if( SySetUsed(&pFunc->aClosureEnv) > 0 ){
			/* Mark as closure */
			pFunc->iFlags |= VM_FUNC_CLOSURE;
		}
	}
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_OCB) == 0 ){
		/* After the signature and its return type php's grammar takes only the
		 * body (`function f(): array;`, `function f(): array x {}`): it names
		 * what stands there. Compiled on, that token began a body of one
		 * statement. */
		rc = PH7_GenSyntaxError(&(*pGen),
			pGen->pIn < pGen->pEnd ? pGen->pIn : PH7_ExprTokenInStream(pGen,pGen->pEnd),"\"{\"");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	if( (pFunc->iFlags & VM_FUNC_CLOSURE) == 0 && !bHandleClosure && !pGen->pVm->bCompilingBuiltin ){
		/* php's assert() is a construct the compiler knows by name: a function of
		 * that name, in any namespace, is its compile fatal (the body is read on) */
		const char *zShort = pFunc->sName.zString;
		sxu32 nShort = pFunc->sName.nByte,k;
		for( k = 0 ; k < pFunc->sName.nByte ; k++ ){
			if( pFunc->sName.zString[k] == '\\' ){
				zShort = &pFunc->sName.zString[k + 1];
				nShort = pFunc->sName.nByte - k - 1;
			}
		}
		if( nShort == sizeof("assert")-1 && SyStrnicmp(zShort,"assert",nShort) == 0 ){
			rc = PH7_GenCompileError(&(*pGen),E_ERROR,pFunc->nLine,
				"Defining a custom assert() function is not allowed, as the function has special semantics");
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			if( pGen->bFatalHeld ){
				pGen->bFatalArmed = 1;
			}
		}
	}
	/* Compile the body */
	{
		/* a closure's body in a constant expression is ordinary code */
		int nSaveConstExpr = pGen->nConstExpr;
		sxu32 nSaveAttrLine = pGen->nAttrTargetLine;   /* (its statements have their own lines) */
		pGen->nConstExpr = 0;
		pGen->nAttrTargetLine = 0;
		rc = GenStateCompileFuncBody(&(*pGen),pFunc);
		pGen->nConstExpr = nSaveConstExpr;
		pGen->nAttrTargetLine = nSaveAttrLine;
	}
	if( rc == SXERR_ABORT ){
		return SXERR_ABORT;
	}
	/* The cursor sits just past the body's closing brace */
	pFunc->nEndLine = pGen->pIn[-1].nLine;
	if( ppFunc ){
		*ppFunc = pFunc;
	}
	rc = SXRET_OK;
	if( (pFunc->iFlags & VM_FUNC_CLOSURE) == 0 ){
		if( GenStateDeclIsConditional(&(*pGen)) ){
			/* php binds this one when execution REACHES it, not now: a declaration
			 * inside an `if`, a loop, a `try` or another function's body is not
			 * early-bound. Binding it here made every
			 * `if (!function_exists('x')) { function x(){} }` -- the shape every
			 * symfony/polyfill-* package is written in -- REPLACE the engine's own
			 * builtin, and declared the body of an `if (false)` besides. The
			 * redeclaration screen moves to the opcode with it: two branches may
			 * each declare the name, and only the one that RUNS binds. */
			/* iP1 marks an ANONYMOUS function: `static function () {}` with no `use`
			 * captures nothing, so it is not flagged a closure and lands here under a
			 * synthesized `[lambda_N]` name -- a name no program wrote and that php has
			 * no DECLARE_FUNCTION for at all. Running such a declaration twice is
			 * ordinary (guzzle's `Middleware::redirect()` returns one), so the opcode
			 * installs it and asks no redeclaration question. */
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_FUNC_DECL,bHandleClosure ? 1 : 0,0,(void *)pFunc,0);
			return SXRET_OK;
		}
		/* Reject a php-fatal redeclaration before hoisting the function */
		if( GenStateGuardFuncRedeclaration(pGen,pFunc) == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		/* Finally register the function */
		rc = PH7_VmInstallUserFunction(pGen->pVm,pFunc,0);
	}
	if( rc == SXRET_OK ){
		return SXRET_OK;
	}
	/* Fall through if something goes wrong */
OutOfMem:
	/* If the supplied memory subsystem is so sick that we are unable to allocate
	 * a tiny chunk of memory, there is no much we can do here.
	 */
	PH7_GenCompileError(&(*pGen),E_ERROR,1,"Fatal, PH7 engine is running out-of-memory");
	return SXERR_ABORT;
}
/*
 * Compile a standard PHP function.
 *  Refer to the block-comment above for more information.
 */
/*
 * The words php's scanner lexes as KEYWORDS (zend_language_scanner's reserved set,
 * magic constants and __halt_compiler included) -- none can name a function, where
 * `readonly`, `enum`, `self` or `int` can. Compared case-insensitively.
 */
static int GenStateIsPhpReservedWord(const SyString *pWord)
{
	static const char *const azReserved[] = {
		"abstract","and","array","as","break","callable","case","catch","class","clone",
		"const","continue","declare","default","die","do","echo","else","elseif","empty",
		"enddeclare","endfor","endforeach","endif","endswitch","endwhile","eval","exit",
		"extends","final","finally","fn","for","foreach","function","global","goto","if",
		"implements","include","include_once","instanceof","insteadof","interface","isset",
		"list","match","namespace","new","or","print","private","protected","public",
		"require","require_once","return","static","switch","throw","trait","try","unset",
		"use","var","while","xor","yield","__class__","__dir__","__file__","__function__",
		"__line__","__method__","__namespace__","__trait__","__property__","__halt_compiler"
	};
	sxu32 i;
	for( i = 0 ; i < SX_ARRAYSIZE(azReserved) ; ++i ){
		sxu32 n = (sxu32)SyStrlen(azReserved[i]);
		if( pWord->nByte == n && SyStrnicmp(pWord->zString,azReserved[i],n) == 0 ){
			return 1;
		}
	}
	return 0;
}
PH7_PRIVATE sxi32 PH7_CompileFunction(ph7_gen_state *pGen)
{
	SyString *pName;
	sxi32 iFlags;
	sxu32 nKwLine;
	sxu32 nLine;
	sxi32 rc;

	nLine = pGen->pIn->nLine;
	nKwLine = nLine; /* Line of the 'function' keyword (Reflection getStartLine) */
	pGen->pIn++; /* Jump the 'function' keyword */
	iFlags = 0;
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_AMPER) && SySetUsed(&pGen->aTrivia) > 0
	 && PH7_GenAttrStrayAt(pGen,pGen->pIn,"\"(\"",&rc) ){
		/* `function #[A] & f()`: a group before the `&` too */
		pGen->pIn = pGen->pEnd;
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
	}
	if( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_AMPER) ){
		/* Return by reference,remember that */
		iFlags |= VM_FUNC_REF_RETURN;
		/* Jump the '&' token */
		pGen->pIn++;
	}
	if( pGen->pIn < pGen->pEnd && PH7_GenAttrStrayAt(pGen,pGen->pIn,"\"(\"",&rc) ){
		/* `function #[A] f()`: php wants an anonymous function's `(` there */
		pGen->pIn = pGen->pEnd;
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
	}
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0
	 || PH7_TokIsEnumKeyword(pGen->pIn,pGen->pEnd) /* (`function enum E`: php's T_ENUM) */ ){
		/* Invalid function name */
		rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn < pGen->pEnd ? pGen->pIn : 0,"\"(\"");
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		/* Sychronize with the next semi-colon or braces*/
		while( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & (PH7_TK_SEMI|PH7_TK_OCB)) == 0 ){
			pGen->pIn++;
		}
		return SXRET_OK;
	}
	if( GenStateIsPhpReservedWord(&pGen->pIn->sData) ){
		/* A word php's scanner lexes as a KEYWORD cannot name a function: its
		 * grammar wants the `(` of an anonymous one there. Several are plain
		 * identifiers (or builtins) here, so `function echo() {}` compiled. */
		const SyString *pW = &pGen->pIn->sData;
		if( pW->nByte > 4 && pW->zString[0] == '_' && pW->zString[1] == '_' ){
			/* A magic constant is an identifier to this lexer and a TOKEN to php's,
			 * which names it in its canonical upper case. */
			char zUp[32];
			sxu32 k;
			for( k = 0 ; k < pW->nByte && k < sizeof(zUp)-1 ; ++k ){
				zUp[k] = (char)SyToUpper((unsigned char)pW->zString[k]);
			}
			zUp[k] = 0;
			if( SyStrnicmp(zUp,"__HALT_COMPILER",sizeof("__HALT_COMPILER")-1) == 0 ){
				/* php spells this one lowercase */
				for( k = 0 ; zUp[k] ; ++k ){
					zUp[k] = (char)SyToLower((unsigned char)zUp[k]);
				}
			}
			rc = PH7_GenCompileError(&(*pGen),E_PARSE,pGen->pIn->nLine,
				"syntax error, unexpected token \"%s\", expecting \"(\"",zUp);
		}else{
			rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,"\"(\"");
		}
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		while( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & (PH7_TK_SEMI|PH7_TK_OCB)) == 0 ){
			pGen->pIn++;
		}
		return SXRET_OK;
	}
	pName = &pGen->pIn->sData;
	nLine = pGen->pIn->nLine;
	/* Jump the function name */
	pGen->pIn++;
	if( pGen->pIn >= pGen->pEnd || (pGen->pIn->nType & PH7_TK_LPAREN) == 0 ){
		/* Syntax error */
		rc = PH7_GenSyntaxError(pGen,pGen->pIn < pGen->pEnd ? pGen->pIn : 0,"\"(\"");
		if( rc == SXERR_ABORT ){
			/* Error count limit reached,abort immediately */
			return SXERR_ABORT;
		}
		/* Sychronize with the next semi-colon or '{' */
		while( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & (PH7_TK_SEMI|PH7_TK_OCB)) == 0 ){
			pGen->pIn++;
		}
		return SXRET_OK;
	}
	/* Compile function body */
	{
		ph7_vm_func *pFuncState = 0;
		rc = GenStateCompileFunc(&(*pGen),pName,iFlags,FALSE,nKwLine,&pFuncState);
		if( pFuncState ){
			/* Reflection getStartLine(): line of the 'function' keyword */
			pFuncState->nLine = nKwLine;
		}
	}
	return rc;
}
