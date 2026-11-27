/**
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * PHP userland tokenizer surface: token_get_all(), token_name(), the T_*
 * constant family and the PhpToken class.
 *
 * This is a purpose-built, self-contained re-scan of the raw source bytes that
 * emits EVERY lexeme in source order — including T_WHITESPACE, T_COMMENT,
 * T_DOC_COMMENT, T_INLINE_HTML and the open/close tags — exactly as php's
 * tokenizer extension does. PHL's compile-time lexer (lex.c) drops whitespace
 * and routes comments to a trivia sidecar, so it cannot be reused for this.
 *
 * The T_* id VALUES are pinned to php 8.5's actual tokenizer constant ints so
 * that token_name() round-trips and consumers such as theseer/tokenizer (their
 * string->name MAP) work unchanged.
 */
#include "ph7int.h"

/*
 * php 8.5 tokenizer constant ids. Single source of truth for both the
 * registered T_* constants and token_name()'s reverse lookup.
 */
#define T_LNUMBER                                 260
#define T_DNUMBER                                 261
#define T_STRING                                  262
#define T_NAME_FULLY_QUALIFIED                    263
#define T_NAME_RELATIVE                           264
#define T_NAME_QUALIFIED                          265
#define T_VARIABLE                                266
#define T_INLINE_HTML                             267
#define T_ENCAPSED_AND_WHITESPACE                 268
#define T_CONSTANT_ENCAPSED_STRING                269
#define T_STRING_VARNAME                          270
#define T_NUM_STRING                              271
#define T_INCLUDE                                 272
#define T_INCLUDE_ONCE                            273
#define T_EVAL                                    274
#define T_REQUIRE                                 275
#define T_REQUIRE_ONCE                            276
#define T_LOGICAL_OR                              277
#define T_LOGICAL_XOR                             278
#define T_LOGICAL_AND                             279
#define T_PRINT                                   280
#define T_YIELD                                   281
#define T_YIELD_FROM                              282
#define T_INSTANCEOF                              283
#define T_NEW                                     284
#define T_CLONE                                   285
#define T_EXIT                                    286
#define T_IF                                      287
#define T_ELSEIF                                  288
#define T_ELSE                                    289
#define T_ENDIF                                   290
#define T_ECHO                                    291
#define T_DO                                      292
#define T_WHILE                                   293
#define T_ENDWHILE                                294
#define T_FOR                                     295
#define T_ENDFOR                                  296
#define T_FOREACH                                 297
#define T_ENDFOREACH                              298
#define T_DECLARE                                 299
#define T_ENDDECLARE                              300
#define T_AS                                      301
#define T_SWITCH                                  302
#define T_ENDSWITCH                               303
#define T_CASE                                    304
#define T_DEFAULT                                 305
#define T_MATCH                                   306
#define T_BREAK                                   307
#define T_CONTINUE                                308
#define T_GOTO                                    309
#define T_FUNCTION                                310
#define T_FN                                      311
#define T_CONST                                   312
#define T_RETURN                                  313
#define T_TRY                                     314
#define T_CATCH                                   315
#define T_FINALLY                                 316
#define T_THROW                                   317
#define T_USE                                     318
#define T_INSTEADOF                               319
#define T_GLOBAL                                  320
#define T_STATIC                                  321
#define T_ABSTRACT                                322
#define T_FINAL                                   323
#define T_PRIVATE                                 324
#define T_PROTECTED                               325
#define T_PUBLIC                                  326
#define T_PRIVATE_SET                             327
#define T_PROTECTED_SET                           328
#define T_PUBLIC_SET                              329
#define T_READONLY                                330
#define T_VAR                                     331
#define T_UNSET                                   332
#define T_ISSET                                   333
#define T_EMPTY                                   334
#define T_HALT_COMPILER                           335
#define T_CLASS                                   336
#define T_TRAIT                                   337
#define T_INTERFACE                               338
#define T_ENUM                                    339
#define T_EXTENDS                                 340
#define T_IMPLEMENTS                              341
#define T_NAMESPACE                               342
#define T_LIST                                    343
#define T_ARRAY                                   344
#define T_CALLABLE                                345
#define T_LINE                                    346
#define T_FILE                                    347
#define T_DIR                                     348
#define T_CLASS_C                                 349
#define T_TRAIT_C                                 350
#define T_METHOD_C                                351
#define T_FUNC_C                                  352
#define T_PROPERTY_C                              353
#define T_NS_C                                    354
#define T_ATTRIBUTE                               355
#define T_PLUS_EQUAL                              356
#define T_MINUS_EQUAL                             357
#define T_MUL_EQUAL                               358
#define T_DIV_EQUAL                               359
#define T_CONCAT_EQUAL                            360
#define T_MOD_EQUAL                               361
#define T_AND_EQUAL                               362
#define T_OR_EQUAL                                363
#define T_XOR_EQUAL                               364
#define T_SL_EQUAL                                365
#define T_SR_EQUAL                                366
#define T_COALESCE_EQUAL                          367
#define T_BOOLEAN_OR                              368
#define T_BOOLEAN_AND                             369
#define T_IS_EQUAL                                370
#define T_IS_NOT_EQUAL                            371
#define T_IS_IDENTICAL                            372
#define T_IS_NOT_IDENTICAL                        373
#define T_IS_SMALLER_OR_EQUAL                     374
#define T_IS_GREATER_OR_EQUAL                     375
#define T_SPACESHIP                               376
#define T_SL                                      377
#define T_SR                                      378
#define T_INC                                     379
#define T_DEC                                     380
#define T_INT_CAST                                381
#define T_DOUBLE_CAST                             382
#define T_STRING_CAST                             383
#define T_ARRAY_CAST                              384
#define T_OBJECT_CAST                             385
#define T_BOOL_CAST                               386
#define T_UNSET_CAST                              387
#define T_VOID_CAST                               388
#define T_OBJECT_OPERATOR                         389
#define T_NULLSAFE_OBJECT_OPERATOR                390
#define T_DOUBLE_ARROW                            391
#define T_COMMENT                                 392
#define T_DOC_COMMENT                             393
#define T_OPEN_TAG                                394
#define T_OPEN_TAG_WITH_ECHO                      395
#define T_CLOSE_TAG                               396
#define T_WHITESPACE                              397
#define T_START_HEREDOC                           398
#define T_END_HEREDOC                             399
#define T_DOLLAR_OPEN_CURLY_BRACES                400
#define T_CURLY_OPEN                              401
#define T_DOUBLE_COLON                            402
#define T_PAAMAYIM_NEKUDOTAYIM                    402
#define T_NS_SEPARATOR                            403
#define T_ELLIPSIS                                404
#define T_COALESCE                                405
#define T_POW                                     406
#define T_POW_EQUAL                               407
#define T_PIPE                                    408
#define T_AMPERSAND_FOLLOWED_BY_VAR_OR_VARARG     409
#define T_AMPERSAND_NOT_FOLLOWED_BY_VAR_OR_VARARG 410
#define T_BAD_CHARACTER                           411

/* Registered as a plain constant; here for token_name() completeness. */
#define TOK_TOKEN_PARSE                             1

typedef struct tok_const tok_const;
struct tok_const { const char *zName; int iId; };

/*
 * All tokenizer constants. token_name()'s reverse lookup uses this table too,
 * so the CANONICAL name for a shared id must come first (T_DOUBLE_COLON before
 * T_PAAMAYIM_NEKUDOTAYIM for id 402, matching php's token_name()).
 */
static const tok_const aTokConst[] = {
	{ "T_LNUMBER", T_LNUMBER }, { "T_DNUMBER", T_DNUMBER }, { "T_STRING", T_STRING },
	{ "T_NAME_FULLY_QUALIFIED", T_NAME_FULLY_QUALIFIED }, { "T_NAME_RELATIVE", T_NAME_RELATIVE },
	{ "T_NAME_QUALIFIED", T_NAME_QUALIFIED }, { "T_VARIABLE", T_VARIABLE }, { "T_INLINE_HTML", T_INLINE_HTML },
	{ "T_ENCAPSED_AND_WHITESPACE", T_ENCAPSED_AND_WHITESPACE },
	{ "T_CONSTANT_ENCAPSED_STRING", T_CONSTANT_ENCAPSED_STRING }, { "T_STRING_VARNAME", T_STRING_VARNAME },
	{ "T_NUM_STRING", T_NUM_STRING }, { "T_INCLUDE", T_INCLUDE }, { "T_INCLUDE_ONCE", T_INCLUDE_ONCE },
	{ "T_EVAL", T_EVAL }, { "T_REQUIRE", T_REQUIRE }, { "T_REQUIRE_ONCE", T_REQUIRE_ONCE },
	{ "T_LOGICAL_OR", T_LOGICAL_OR }, { "T_LOGICAL_XOR", T_LOGICAL_XOR }, { "T_LOGICAL_AND", T_LOGICAL_AND },
	{ "T_PRINT", T_PRINT }, { "T_YIELD", T_YIELD }, { "T_YIELD_FROM", T_YIELD_FROM },
	{ "T_INSTANCEOF", T_INSTANCEOF }, { "T_NEW", T_NEW }, { "T_CLONE", T_CLONE }, { "T_EXIT", T_EXIT },
	{ "T_IF", T_IF }, { "T_ELSEIF", T_ELSEIF }, { "T_ELSE", T_ELSE }, { "T_ENDIF", T_ENDIF },
	{ "T_ECHO", T_ECHO }, { "T_DO", T_DO }, { "T_WHILE", T_WHILE }, { "T_ENDWHILE", T_ENDWHILE },
	{ "T_FOR", T_FOR }, { "T_ENDFOR", T_ENDFOR }, { "T_FOREACH", T_FOREACH }, { "T_ENDFOREACH", T_ENDFOREACH },
	{ "T_DECLARE", T_DECLARE }, { "T_ENDDECLARE", T_ENDDECLARE }, { "T_AS", T_AS }, { "T_SWITCH", T_SWITCH },
	{ "T_ENDSWITCH", T_ENDSWITCH }, { "T_CASE", T_CASE }, { "T_DEFAULT", T_DEFAULT }, { "T_MATCH", T_MATCH },
	{ "T_BREAK", T_BREAK }, { "T_CONTINUE", T_CONTINUE }, { "T_GOTO", T_GOTO }, { "T_FUNCTION", T_FUNCTION },
	{ "T_FN", T_FN }, { "T_CONST", T_CONST }, { "T_RETURN", T_RETURN }, { "T_TRY", T_TRY },
	{ "T_CATCH", T_CATCH }, { "T_FINALLY", T_FINALLY }, { "T_THROW", T_THROW }, { "T_USE", T_USE },
	{ "T_INSTEADOF", T_INSTEADOF }, { "T_GLOBAL", T_GLOBAL }, { "T_STATIC", T_STATIC },
	{ "T_ABSTRACT", T_ABSTRACT }, { "T_FINAL", T_FINAL }, { "T_PRIVATE", T_PRIVATE },
	{ "T_PROTECTED", T_PROTECTED }, { "T_PUBLIC", T_PUBLIC }, { "T_PRIVATE_SET", T_PRIVATE_SET },
	{ "T_PROTECTED_SET", T_PROTECTED_SET }, { "T_PUBLIC_SET", T_PUBLIC_SET }, { "T_READONLY", T_READONLY },
	{ "T_VAR", T_VAR }, { "T_UNSET", T_UNSET }, { "T_ISSET", T_ISSET }, { "T_EMPTY", T_EMPTY },
	{ "T_HALT_COMPILER", T_HALT_COMPILER }, { "T_CLASS", T_CLASS }, { "T_TRAIT", T_TRAIT },
	{ "T_INTERFACE", T_INTERFACE }, { "T_ENUM", T_ENUM }, { "T_EXTENDS", T_EXTENDS },
	{ "T_IMPLEMENTS", T_IMPLEMENTS }, { "T_NAMESPACE", T_NAMESPACE }, { "T_LIST", T_LIST },
	{ "T_ARRAY", T_ARRAY }, { "T_CALLABLE", T_CALLABLE }, { "T_LINE", T_LINE }, { "T_FILE", T_FILE },
	{ "T_DIR", T_DIR }, { "T_CLASS_C", T_CLASS_C }, { "T_TRAIT_C", T_TRAIT_C }, { "T_METHOD_C", T_METHOD_C },
	{ "T_FUNC_C", T_FUNC_C }, { "T_PROPERTY_C", T_PROPERTY_C }, { "T_NS_C", T_NS_C },
	{ "T_ATTRIBUTE", T_ATTRIBUTE }, { "T_PLUS_EQUAL", T_PLUS_EQUAL }, { "T_MINUS_EQUAL", T_MINUS_EQUAL },
	{ "T_MUL_EQUAL", T_MUL_EQUAL }, { "T_DIV_EQUAL", T_DIV_EQUAL }, { "T_CONCAT_EQUAL", T_CONCAT_EQUAL },
	{ "T_MOD_EQUAL", T_MOD_EQUAL }, { "T_AND_EQUAL", T_AND_EQUAL }, { "T_OR_EQUAL", T_OR_EQUAL },
	{ "T_XOR_EQUAL", T_XOR_EQUAL }, { "T_SL_EQUAL", T_SL_EQUAL }, { "T_SR_EQUAL", T_SR_EQUAL },
	{ "T_COALESCE_EQUAL", T_COALESCE_EQUAL }, { "T_BOOLEAN_OR", T_BOOLEAN_OR },
	{ "T_BOOLEAN_AND", T_BOOLEAN_AND }, { "T_IS_EQUAL", T_IS_EQUAL }, { "T_IS_NOT_EQUAL", T_IS_NOT_EQUAL },
	{ "T_IS_IDENTICAL", T_IS_IDENTICAL }, { "T_IS_NOT_IDENTICAL", T_IS_NOT_IDENTICAL },
	{ "T_IS_SMALLER_OR_EQUAL", T_IS_SMALLER_OR_EQUAL }, { "T_IS_GREATER_OR_EQUAL", T_IS_GREATER_OR_EQUAL },
	{ "T_SPACESHIP", T_SPACESHIP }, { "T_SL", T_SL }, { "T_SR", T_SR }, { "T_INC", T_INC }, { "T_DEC", T_DEC },
	{ "T_INT_CAST", T_INT_CAST }, { "T_DOUBLE_CAST", T_DOUBLE_CAST }, { "T_STRING_CAST", T_STRING_CAST },
	{ "T_ARRAY_CAST", T_ARRAY_CAST }, { "T_OBJECT_CAST", T_OBJECT_CAST }, { "T_BOOL_CAST", T_BOOL_CAST },
	{ "T_UNSET_CAST", T_UNSET_CAST }, { "T_VOID_CAST", T_VOID_CAST }, { "T_OBJECT_OPERATOR", T_OBJECT_OPERATOR },
	{ "T_NULLSAFE_OBJECT_OPERATOR", T_NULLSAFE_OBJECT_OPERATOR }, { "T_DOUBLE_ARROW", T_DOUBLE_ARROW },
	{ "T_COMMENT", T_COMMENT }, { "T_DOC_COMMENT", T_DOC_COMMENT }, { "T_OPEN_TAG", T_OPEN_TAG },
	{ "T_OPEN_TAG_WITH_ECHO", T_OPEN_TAG_WITH_ECHO }, { "T_CLOSE_TAG", T_CLOSE_TAG },
	{ "T_WHITESPACE", T_WHITESPACE }, { "T_START_HEREDOC", T_START_HEREDOC }, { "T_END_HEREDOC", T_END_HEREDOC },
	{ "T_DOLLAR_OPEN_CURLY_BRACES", T_DOLLAR_OPEN_CURLY_BRACES }, { "T_CURLY_OPEN", T_CURLY_OPEN },
	{ "T_DOUBLE_COLON", T_DOUBLE_COLON }, { "T_PAAMAYIM_NEKUDOTAYIM", T_PAAMAYIM_NEKUDOTAYIM },
	{ "T_NS_SEPARATOR", T_NS_SEPARATOR }, { "T_ELLIPSIS", T_ELLIPSIS }, { "T_COALESCE", T_COALESCE },
	{ "T_POW", T_POW }, { "T_POW_EQUAL", T_POW_EQUAL }, { "T_PIPE", T_PIPE },
	{ "T_AMPERSAND_FOLLOWED_BY_VAR_OR_VARARG", T_AMPERSAND_FOLLOWED_BY_VAR_OR_VARARG },
	{ "T_AMPERSAND_NOT_FOLLOWED_BY_VAR_OR_VARARG", T_AMPERSAND_NOT_FOLLOWED_BY_VAR_OR_VARARG },
	{ "T_BAD_CHARACTER", T_BAD_CHARACTER },
	{ "TOKEN_PARSE", TOK_TOKEN_PARSE },
};

/*
 * The expander shared by every registered T_* constant: pUserData carries the
 * integer value directly (SX_INT_TO_PTR at registration time).
 */
static void TokConstExpand(ph7_value *pVal,void *pUserData)
{
	ph7_value_int(pVal,SX_PTR_TO_INT(pUserData));
}

PH7_PRIVATE void PH7_RegisterTokenizerConstants(ph7_vm *pVm)
{
	sxu32 n;
	for( n = 0 ; n < SX_ARRAYSIZE(aTokConst) ; ++n ){
		ph7_create_constant(&(*pVm),aTokConst[n].zName,TokConstExpand,
			SX_INT_TO_PTR(aTokConst[n].iId));
	}
}

#ifndef PH7_DISABLE_BUILTIN_FUNC

/*
 * Reverse lookup for token_name(): the canonical php name for an id, or 0 for
 * unknown/out-of-range ids (token_name() then returns "UNKNOWN").
 */
static const char * TokConstName(int iId)
{
	sxu32 n;
	if( iId < 256 ){
		return 0; /* single-char and TOKEN_PARSE ids are "UNKNOWN" in token_name() */
	}
	for( n = 0 ; n < SX_ARRAYSIZE(aTokConst) ; ++n ){
		if( aTokConst[n].iId == iId ){
			return aTokConst[n].zName;
		}
	}
	return 0;
}

/*
 * Case-insensitive identifier -> keyword id. A lone identifier (no backslash)
 * matching one of these becomes the mapped T_* token; anything else is
 * T_STRING. 'enum' is deliberately absent — it is contextual (see the scanner).
 */
typedef struct tok_kw tok_kw;
struct tok_kw { const char *zName; int iId; };
static const tok_kw aKeyword[] = {
	{ "include", T_INCLUDE }, { "include_once", T_INCLUDE_ONCE }, { "eval", T_EVAL },
	{ "require", T_REQUIRE }, { "require_once", T_REQUIRE_ONCE }, { "or", T_LOGICAL_OR },
	{ "xor", T_LOGICAL_XOR }, { "and", T_LOGICAL_AND }, { "print", T_PRINT }, { "yield", T_YIELD },
	{ "instanceof", T_INSTANCEOF }, { "new", T_NEW }, { "clone", T_CLONE }, { "exit", T_EXIT },
	{ "die", T_EXIT }, { "if", T_IF }, { "elseif", T_ELSEIF }, { "else", T_ELSE }, { "endif", T_ENDIF },
	{ "echo", T_ECHO }, { "do", T_DO }, { "while", T_WHILE }, { "endwhile", T_ENDWHILE }, { "for", T_FOR },
	{ "endfor", T_ENDFOR }, { "foreach", T_FOREACH }, { "endforeach", T_ENDFOREACH }, { "declare", T_DECLARE },
	{ "enddeclare", T_ENDDECLARE }, { "as", T_AS }, { "switch", T_SWITCH }, { "endswitch", T_ENDSWITCH },
	{ "case", T_CASE }, { "default", T_DEFAULT }, { "match", T_MATCH }, { "break", T_BREAK },
	{ "continue", T_CONTINUE }, { "goto", T_GOTO }, { "function", T_FUNCTION }, { "fn", T_FN },
	{ "const", T_CONST }, { "return", T_RETURN }, { "try", T_TRY }, { "catch", T_CATCH },
	{ "finally", T_FINALLY }, { "throw", T_THROW }, { "use", T_USE }, { "insteadof", T_INSTEADOF },
	{ "global", T_GLOBAL }, { "static", T_STATIC }, { "abstract", T_ABSTRACT }, { "final", T_FINAL },
	{ "private", T_PRIVATE }, { "protected", T_PROTECTED }, { "public", T_PUBLIC }, { "readonly", T_READONLY },
	{ "var", T_VAR }, { "unset", T_UNSET }, { "isset", T_ISSET }, { "empty", T_EMPTY },
	{ "__halt_compiler", T_HALT_COMPILER }, { "class", T_CLASS }, { "trait", T_TRAIT },
	{ "interface", T_INTERFACE }, { "extends", T_EXTENDS }, { "implements", T_IMPLEMENTS },
	{ "namespace", T_NAMESPACE }, { "list", T_LIST }, { "array", T_ARRAY }, { "callable", T_CALLABLE },
	{ "__line__", T_LINE }, { "__file__", T_FILE }, { "__dir__", T_DIR }, { "__class__", T_CLASS_C },
	{ "__trait__", T_TRAIT_C }, { "__method__", T_METHOD_C }, { "__function__", T_FUNC_C },
	{ "__namespace__", T_NS_C }, { "__property__", T_PROPERTY_C },
};

/* Tokenizing state carried through the whole scan. */
typedef struct tok_state tok_state;
struct tok_state {
	ph7_context *pCtx;
	ph7_value   *pArray;   /* output array being built */
	ph7_class_instance *pExc;/* PhpToken::tokenize(): what building one instance threw (a
	                          * failing property default); the scan stops there, php's
	                          * add_token returning on the first failed object_init */
	ph7_class   *pTokClass;/* PhpToken::tokenize(): build INSTANCES of this class instead of
	                        * php's [id,text,line] tuples (php's own add_token branch) */
	int          iPos;     /* byte offset of the next token, php's `text - yy_start` */
	const unsigned char *zStart; /* the source's first byte: zStart + iPos is the cursor */
	int          nHaltNeed;/* after __halt_compiler: tokens still to emit (php's need_tokens) */
	const unsigned char *zCut;   /* ...and where the remainder starts once they are out */
	int          iCutLine; /* ...on the line of the last one (php's token_line) */
	ph7_value   *pS;       /* reusable scalar for plain single-char string tokens */
	ph7_value   *pId;      /* reusable scalar: tuple field [0] */
	ph7_value   *pText;    /* reusable scalar: tuple field [1] */
	ph7_value   *pLine;    /* reusable scalar: tuple field [2] */
	const unsigned char *z;      /* cursor */
	const unsigned char *zEnd;   /* one past end */
	int          iLine;    /* current 1-based line at the cursor */
	int          bProp;    /* one-shot: next identifier is a member name -> T_STRING */
	int          bArrow;   /* ...set by `->`/`?->` alone: php's LOOKING_FOR_PROPERTY, where `#[` is a comment */
	int          bCaseName;/* one-shot: next identifier may be an enum case name (after 'case') */
	int          iPrev1;   /* the last two significant (non-blank, non-comment) token ids: */
	int          iPrev2;   /* what a trait alias's TOKEN_PARSE re-tagging looks back at */
	int          bParse;   /* TOKEN_PARSE flag: apply php's semi-reserved re-tagging */
	int          bStop;    /* __halt_compiler seen: stop scanning entirely */
	int          bOOM;     /* memory failure flag */
	/* php_strip_whitespace(): write the stripped source HERE instead of building an
	 * array. The three flags are zend_strip's own state -- see tok_strip(). */
	SyBlob      *pStrip;
	int          bStripPrevSpace;
	int          bStripPendingNl;
	int          bStripAfterHd;	/* highlight_string()/highlight_file(): write php's zend_highlight HTML HERE.
	 * The colours are the five highlight.* ini values; iHlLast is the one the
	 * output stands in (0 = highlight.html, outside any span) -- tok_highlight(). */
	SyBlob      *pHl;
	const char  *azHl[5];
	int          iHlLast;
};

/* --- character classes (byte-level, UTF-8 lead bytes count as label chars) --- */
static int tok_is_label_start(int c){
	return c=='_' || (c>='a'&&c<='z') || (c>='A'&&c<='Z') || c>=0x80;
}
static int tok_is_label(int c){
	return tok_is_label_start(c) || (c>='0'&&c<='9');
}
static int tok_is_ws(int c){
	/* php's tokenizer whitespace is exactly [ \t\r\n]; \v and \f are T_BAD_CHARACTER. */
	return c==' '||c=='\t'||c=='\n'||c=='\r';
}
static int tok_lower(int c){
	return (c>='A'&&c<='Z') ? c+32 : c;
}
static int tok_ci_eq(const char *z,int n,const char *zKw){
	int i;
	for( i = 0 ; i < n ; ++i ){
		if( zKw[i]==0 || tok_lower((unsigned char)z[i]) != (unsigned char)zKw[i] ){
			return 0;
		}
	}
	return zKw[n]==0;
}

/* php counts a line ending as any of "\n", "\r", or "\r\n" (each = one line). */
static int tok_at_nl(const unsigned char *p,const unsigned char *zEnd){
	if( *p=='\n' ){ return 1; }
	if( *p=='\r' && (p+1 >= zEnd || p[1]!='\n') ){ return 1; }
	return 0;
}

/* Count line endings in [z,zEnd) and advance the running line counter. */
static void tok_bump_lines(tok_state *ts,const unsigned char *z,const unsigned char *zEnd){
	while( z < zEnd ){
		if( tok_at_nl(z,zEnd) ){ ts->iLine++; }
		z++;
	}
}

/* Emit a plain-string token (single-char / operator returned as a bare string). */
/*
 * One PhpToken (php's add_token with a token_class): the four slots are written
 * DIRECTLY, without running the constructor -- which php can do because the
 * constructor is final, and which is why a subclass keeps its own declared
 * defaults (the instance starts from the class's property table). The line is
 * the scanner's, and the position is the running byte offset, php's
 * `text - yy_start`.
 */
static void tok_object(tok_state *ts,int iId,const char *z,int n,int iLine)
{
	ph7_vm *pVm = ts->pCtx->pVm;
	ph7_class_instance *pObj,*pExc,*pExcIn = pVm->pFencedExc;
	sxu32 nFenceIn = pVm->nThrowFence;
	sxi32 nBrcIn = pVm->nBoundaryRc;
	ph7_value sVal;
	if( ts->pExc ){
		return;   /* already failed: the scan is only winding down */
	}
	/* Built under the throw fence: a subclass whose property default throws
	 * ends the whole call with that one exception, where letting it raise in
	 * place ran the caller's catch and then threw again for the next token. */
	pVm->pFencedExc = 0;
	pVm->nThrowFence = SySetUsed(&pVm->aException) + 1;
	pObj = PH7_NewClassInstance(pVm,ts->pTokClass);
	pVm->nThrowFence = nFenceIn;
	pExc = pVm->pFencedExc;
	pVm->pFencedExc = pExcIn;
	if( pExc ){
		pVm->nBoundaryRc = nBrcIn;
		if( pObj ){
			pObj->iRef++;
			PH7_ClassInstanceUnref(pObj);
		}
		ts->pExc = pExc;
		ts->bStop = 1;
		return;
	}
	if( pObj == 0 ){
		ts->bOOM = 1;
		return;
	}
	pObj->iRef++;
	PH7_NativeSetAttrInt(pVm,pObj,"id",iId);
	PH7_NativeSetAttrStr(pVm,pObj,"text",z,n);
	PH7_NativeSetAttrInt(pVm,pObj,"line",iLine);
	PH7_NativeSetAttrInt(pVm,pObj,"pos",ts->iPos);
	PH7_MemObjInit(pVm,&sVal);
	sVal.x.pOther = pObj;
	MemObjSetType(&sVal,MEMOBJ_OBJ);
	if( ph7_array_add_elem(ts->pArray,0,&sVal) != SXRET_OK ){   /* takes its OWN reference */
		ts->bOOM = 1;
	}
	PH7_MemObjRelease(&sVal);
	PH7_ClassInstanceUnref(pObj);   /* drop the creation reference (rule 16) */
}
/*
 * php_strip_whitespace()'s sink: php's `zend_strip`, over the same token stream
 * token_get_all() walks. It writes
 *   - a COMMENT (line, block or doc) as NOTHING at all;
 *   - a WHITESPACE run as ONE space, and only when the last thing written was not
 *     already one;
 *   - everything else verbatim;
 *   - and a NEWLINE just after a heredoc terminator: in place of the WHITESPACE
 *     that follows it, and otherwise after the token that does -- which is what
 *     makes `EOT;` come out as "EOT;\n", `EOT\n;` as "EOT\n; " and `EOT :` as
 *     "EOT\n: ".
 * Derived from php 8.5.9 over the 15,000 vendor files of the four gated
 * ecosystem projects: every one of them matches byte for byte.
 */
static void tok_strip(tok_state *ts,int iId,const char *z,int n)
{
	int bWs = iId == T_WHITESPACE;
	if( ts->bStripAfterHd ){
		ts->bStripAfterHd = 0;
		if( bWs ){
			/* WHITESPACE right after the terminator: the newline goes there, and
			 * the run itself is swallowed with it. */
			SyBlobAppend(ts->pStrip,"\n",1);
			ts->bStripPrevSpace = 1;
			return;
		}
		ts->bStripPendingNl = 1;
	}
	if( iId == T_COMMENT || iId == T_DOC_COMMENT ){
		return;
	}
	if( bWs ){
		if( !ts->bStripPrevSpace ){
			SyBlobAppend(ts->pStrip," ",1);
			ts->bStripPrevSpace = 1;
		}
		return;
	}
	SyBlobAppend(ts->pStrip,z,(sxu32)n);
	ts->bStripPrevSpace = 0;
	if( ts->bStripPendingNl ){
		SyBlobAppend(ts->pStrip,"\n",1);
		ts->bStripPrevSpace = 1;
		ts->bStripPendingNl = 0;
		return;
	}
	if( iId == T_END_HEREDOC ){
		ts->bStripAfterHd = 1;
	}
}
/*
 * highlight_string()'s sink: php's `zend_highlight`. Each token is written
 * HTML-escaped (`<` `>` `&`, a tab as four spaces) in the colour of its class --
 * inline HTML, a comment, a string piece, the default colour for a token that
 * carries a VALUE (a name, a variable, a number) and for the tags and magic
 * constants, the keyword colour for everything else (keywords, operators,
 * punctuation) -- and a span opens only when the colour CHANGES; whitespace keeps
 * whatever colour stands. The colours compare by value, as php's do: two ini
 * settings spelling one colour share a span.
 */
#define TOK_HL_HTML     0
#define TOK_HL_COMMENT  1
#define TOK_HL_DEFAULT  2
#define TOK_HL_STRING   3
#define TOK_HL_KEYWORD  4
static int tok_hl_differ(const char *zA,const char *zB)
{
	sxu32 nA = SyStrlen(zA);
	return nA != SyStrlen(zB) || SyMemcmp(zA,zB,nA) != 0;
}
static void tok_highlight(tok_state *ts,int iId,const char *z,int n)
{
	int iColor,i;
	if( iId == T_WHITESPACE ){
		iColor = -1;
	}else if( iId == T_INLINE_HTML ){
		iColor = TOK_HL_HTML;
	}else if( iId == T_COMMENT || iId == T_DOC_COMMENT ){
		iColor = TOK_HL_COMMENT;
	}else if( iId == T_ENCAPSED_AND_WHITESPACE || iId == T_CONSTANT_ENCAPSED_STRING
	 || (iId == 0 && n > 0 && z[n-1] == '"') ){
		iColor = TOK_HL_STRING;
	}else{
		switch( iId ){
		case T_OPEN_TAG: case T_OPEN_TAG_WITH_ECHO: case T_CLOSE_TAG:
		case T_LINE: case T_FILE: case T_DIR: case T_TRAIT_C: case T_METHOD_C:
		case T_FUNC_C: case T_NS_C: case T_CLASS_C: case T_PROPERTY_C:
		case T_STRING: case T_VARIABLE: case T_LNUMBER: case T_DNUMBER:
		case T_NAME_QUALIFIED: case T_NAME_FULLY_QUALIFIED: case T_NAME_RELATIVE:
		case T_STRING_VARNAME: case T_NUM_STRING:
			iColor = TOK_HL_DEFAULT;
			break;
		default:
			iColor = TOK_HL_KEYWORD;
			break;
		}
	}
	if( iColor >= 0 && tok_hl_differ(ts->azHl[iColor],ts->azHl[ts->iHlLast]) ){
		if( tok_hl_differ(ts->azHl[ts->iHlLast],ts->azHl[TOK_HL_HTML]) ){
			SyBlobAppend(ts->pHl,"</span>",sizeof("</span>")-1);
		}
		ts->iHlLast = iColor;
		if( tok_hl_differ(ts->azHl[iColor],ts->azHl[TOK_HL_HTML]) ){
			SyBlobFormat(ts->pHl,"<span style=\"color: %s\">",ts->azHl[iColor]);
		}
	}
	for( i = 0 ; i < n ; ++i ){
		switch( z[i] ){
		case '<':  SyBlobAppend(ts->pHl,"&lt;",4);  break;
		case '>':  SyBlobAppend(ts->pHl,"&gt;",4);  break;
		case '&':  SyBlobAppend(ts->pHl,"&amp;",5); break;
		case '\t': SyBlobAppend(ts->pHl,"    ",4);  break;
		default:   SyBlobAppend(ts->pHl,&z[i],1);  break;
		}
	}
}
/*
 * php's token_get_all() after T_HALT_COMPILER: the next THREE tokens that are not
 * whitespace, an open tag or a comment are scanned as code whatever they are
 * (`();`, `?>`, or `abc def ghi`), and the rest of the source after the third is
 * one T_INLINE_HTML on that token's line. Called with iPos already past the token.
 */
static void tok_halt_count(tok_state *ts,int iId,int iLine){
	if( ts->nHaltNeed > 0 && iId != T_WHITESPACE && iId != T_OPEN_TAG
	 && iId != T_COMMENT && iId != T_DOC_COMMENT && --ts->nHaltNeed == 0 ){
		ts->zCut = ts->zStart + ts->iPos;
		ts->iCutLine = iLine;
	}
}
/* Every emitted lexeme advances the byte offset; the stream covers the source
 * contiguously, which is what makes the running count equal php's pointer
 * arithmetic (asserted by the text-roundtrip probe). */
static void tok_plain(tok_state *ts,const char *z,int n){
	if( ts->bOOM || ts->zCut ){ return; }
	if( ts->pHl ){
		tok_highlight(ts,0,z,n);
		ts->iPos += n;
		return;
	}
	if( ts->pStrip ){
		/* A single-character token is never whitespace or a comment. */
		tok_strip(ts,0,z,n);
		ts->iPos += n;
		return;
	}
	if( ts->pTokClass ){
		/* php's PhpToken id for a single-character token is the character ITSELF,
		 * and for the two-byte binary-string opener `b"` that character is the
		 * QUOTE -- the last byte, not the prefix. (token_get_all's array form has
		 * no id here at all, so only this branch can tell.) */
		tok_object(ts,(unsigned char)z[n-1],z,n,ts->iLine);
		ts->iPos += n;
		tok_halt_count(ts,(unsigned char)z[n-1],ts->iLine);
		return;
	}
	ph7_value_string(ts->pS,z,n);
	if( ph7_array_add_elem(ts->pArray,0,ts->pS) != SXRET_OK ){ ts->bOOM = 1; }
	ph7_value_reset_string_cursor(ts->pS);
	ts->iPos += n;
	tok_halt_count(ts,(unsigned char)z[n-1],ts->iLine);
}

/* Emit a [id, text, line] token. */
static void tok_tok(tok_state *ts,int iId,const char *z,int n,int iLine){
	ph7_value *pInner;
	if( ts->bOOM || ts->zCut ){ return; }
	if( iId != T_WHITESPACE && iId != T_COMMENT && iId != T_DOC_COMMENT ){
		ts->iPrev2 = ts->iPrev1;
		ts->iPrev1 = iId;
	}
	if( ts->pHl ){
		tok_highlight(ts,iId,z,n);
		ts->iPos += n;
		return;
	}
	if( ts->pStrip ){
		tok_strip(ts,iId,z,n);
		ts->iPos += n;
		return;
	}
	if( ts->pTokClass ){
		tok_object(ts,iId,z,n,iLine);
		ts->iPos += n;
		tok_halt_count(ts,iId,iLine);
		return;
	}
	ts->iPos += n;
	tok_halt_count(ts,iId,iLine);
	pInner = ph7_context_new_array(ts->pCtx);
	if( pInner == 0 ){ ts->bOOM = 1; return; }
	ph7_value_int(ts->pId,iId);
	ph7_value_string(ts->pText,z,n);
	ph7_value_int(ts->pLine,iLine);
	ph7_array_add_elem(pInner,0,ts->pId);
	ph7_array_add_elem(pInner,0,ts->pText);
	ph7_array_add_elem(pInner,0,ts->pLine);
	if( ph7_array_add_elem(ts->pArray,0,pInner) != SXRET_OK ){ ts->bOOM = 1; }
	ph7_context_release_value(ts->pCtx,pInner);
	ph7_value_reset_string_cursor(ts->pText);
}

/* Emit an encapsed-and-whitespace run [zStart, z) if non-empty, at iLine. */
static void tok_encaps(tok_state *ts,const unsigned char *zStart,const unsigned char *z,int iLine){
	if( z > zStart ){
		tok_tok(ts,T_ENCAPSED_AND_WHITESPACE,(const char *)zStart,(int)(z-zStart),iLine);
	}
}

/* Does the integer literal (digits between z and zEnd, given radix) overflow
 * ZEND_LONG_MAX? Underscores are ignored. */
static int tok_int_overflows(const unsigned char *z,const unsigned char *zEnd,int radix){
	sxu64 val = 0;
	const sxu64 max = (sxu64)0x7FFFFFFFFFFFFFFF; /* PHP_INT_MAX */
	while( z < zEnd ){
		int c = *z++;
		int d;
		if( c=='_' ){ continue; }
		if( c>='0'&&c<='9' ){ d = c-'0'; }
		else if( c>='a'&&c<='f' ){ d = c-'a'+10; }
		else if( c>='A'&&c<='F' ){ d = c-'A'+10; }
		else { break; }
		if( d >= radix ){ break; }
		if( val > (max - (sxu64)d)/(sxu64)radix ){
			return 1;
		}
		val = val*(sxu64)radix + (sxu64)d;
	}
	return 0;
}

/* Forward decls for the mutually-recursive string / expression scanners. */
static int  tok_lex_one(tok_state *ts);
static void tok_scan_curly(tok_state *ts,int bVarname);

/*
 * php's {WHITESPACE_OR_COMMENTS}: the run of whitespace and complete comments a
 * contextual keyword is allowed to look across. Returns the cursor past it and
 * sets *pbAny when anything at all was skipped -- `enum Foo` needs a separator,
 * and a comment counts as one (a block comment between `enum` and the name
 * still leaves an enum declaration).
 */
static const unsigned char * tok_skip_ws_comments(tok_state *ts,const unsigned char *z,int *pbAny)
{
	int bAny = 0;
	for(;;){
		if( z < ts->zEnd && tok_is_ws(*z) ){
			while( z < ts->zEnd && tok_is_ws(*z) ){ z++; }
			bAny = 1;
			continue;
		}
		if( z+1 < ts->zEnd && z[0]=='/' && z[1]=='*' ){
			const unsigned char *p = z+2;
			while( p+1 < ts->zEnd && !(p[0]=='*' && p[1]=='/') ){ p++; }
			if( p+1 >= ts->zEnd ){ break; }   /* unterminated: not a separator */
			z = p+2;
			bAny = 1;
			continue;
		}
		if( z+1 < ts->zEnd && z[0]=='/' && z[1]=='/' ){
			while( z < ts->zEnd && *z!='\n' && *z!='\r' ){ z++; }
			bAny = 1;
			continue;
		}
		if( z < ts->zEnd && *z=='#' && !(z+1 < ts->zEnd && z[1]=='[') ){
			while( z < ts->zEnd && *z!='\n' && *z!='\r' ){ z++; }
			bAny = 1;
			continue;
		}
		break;
	}
	if( pbAny ){ *pbAny = bAny; }
	return z;
}

/*
 * After a T_HALT_COMPILER token: php emits the "();" that follows as normal
 * tokens and then the entire remainder of the source as a single T_INLINE_HTML.
 */
static void tok_halt_tail(tok_state *ts){
	for(;;){
		if( ts->z >= ts->zEnd ){ break; }
		if( tok_is_ws(*ts->z) ){
			const unsigned char *z0 = ts->z;
			int iLine = ts->iLine;
			while( ts->z < ts->zEnd && tok_is_ws(*ts->z) ){
				if( tok_at_nl(ts->z,ts->zEnd) ){ ts->iLine++; }
				ts->z++;
			}
			tok_tok(ts,T_WHITESPACE,(const char *)z0,(int)(ts->z-z0),iLine);
			continue;
		}
		if( *ts->z=='(' || *ts->z==')' ){
			char ch = (char)*ts->z;
			tok_plain(ts,&ch,1);
			ts->z++;
			continue;
		}
		if( *ts->z==';' ){
			tok_plain(ts,";",1);
			ts->z++;
			break;
		}
		if( *ts->z=='?' && ts->z+1 < ts->zEnd && ts->z[1]=='>' ){
			/* php's other statement terminator. The close tag is a TOKEN there, and
			 * the remainder starts after it (and after the one newline the tag
			 * swallows); this swallowed the `?>` into the T_INLINE_HTML, so a
			 * `__halt_compiler()` with no semicolon -- the shape every phar stub and
			 * every data-appended script uses -- lost its terminator. */
			const unsigned char *z0 = ts->z;
			int iLine = ts->iLine;
			ts->z += 2;
			if( ts->z < ts->zEnd && *ts->z=='\r' && ts->z+1 < ts->zEnd && ts->z[1]=='\n' ){ ts->z += 2; }
			else if( ts->z < ts->zEnd && (*ts->z=='\n' || *ts->z=='\r') ){ ts->z++; }
			/* The line does NOT advance for the newline this tag swallows, and that
			 * is php's own asymmetry rather than an oversight: the ordinary close tag
			 * hands the rest of the file to the INITIAL state, which counts it, while
			 * the halt-compiler remainder is emitted here and keeps the tag's line. */
			tok_tok(ts,T_CLOSE_TAG,(const char *)z0,(int)(ts->z-z0),iLine);
			break;
		}
		break;
	}
	if( ts->z < ts->zEnd ){
		int iLine = ts->iLine;
		tok_tok(ts,T_INLINE_HTML,(const char *)ts->z,(int)(ts->zEnd-ts->z),iLine);
		tok_bump_lines(ts,ts->z,ts->zEnd);
		ts->z = ts->zEnd;
	}
	ts->bStop = 1;
}

/* Which digits a run may hold. */
#define TOK_DIG_DEC 10
#define TOK_DIG_HEX 16
#define TOK_DIG_BIN 2
#define TOK_DIG_OCT 8
static int tok_is_digit_of(int c,int radix){
	if( c>='0' && c<='9' ){ return (c-'0') < radix; }
	if( radix == 16 ){ return (c>='a'&&c<='f') || (c>='A'&&c<='F'); }
	return 0;
}
/*
 * One digit run in php's number grammar, whose separator rule is
 * `{DIGIT}+(_{DIGIT}+)*` -- an underscore is legal only BETWEEN two digits of
 * the run's own class. Taking `_` as just another digit character (which is what
 * the loops here used to do) accepted `100_`, `1__1` and `1_.0`, all of which php
 * rejects: it stops the number at the first digit and lexes the rest as a LABEL,
 * so `1__1` is the integer 1 followed by T_STRING `__1`. Advances *pz past the
 * run and answers how many digits it held.
 */
static int tok_digit_run(tok_state *ts,const unsigned char **pz,int radix)
{
	const unsigned char *z = *pz;
	int n = 0;
	while( z < ts->zEnd && tok_is_digit_of(*z,radix) ){ z++; n++; }
	if( n == 0 ){ return 0; }
	for(;;){
		if( z+1 < ts->zEnd && *z=='_' && tok_is_digit_of(z[1],radix) ){
			z++;
			while( z < ts->zEnd && tok_is_digit_of(*z,radix) ){ z++; n++; }
			continue;
		}
		break;
	}
	*pz = z;
	return n;
}
/*
 * php's ST_VAR_OFFSET number: `{LNUM}|{HNUM}|{BNUM}|{ONUM}` -- the SAME four
 * spellings a literal has, `_` separators included, not the plain digit run this
 * used to take. `"$a[0x0]"` is one T_NUM_STRING covering `0x0` in php (the VALUE
 * is still the string key "0x0"; the offset grammar decides the TOKEN, not the
 * meaning), and splitting it left `x0]` as encapsed text and a parse error where
 * php has none. Advances *pz past the run and returns 1 on a match.
 */
static int tok_offset_num(tok_state *ts,const unsigned char **pz)
{
	const unsigned char *z = *pz;
	if( z >= ts->zEnd ){ return 0; }
	if( *z=='0' && z+1 < ts->zEnd ){
		int c1 = z[1];
		const unsigned char *d = z+2;
		if( (c1=='x'||c1=='X') && tok_digit_run(ts,&d,TOK_DIG_HEX) ){ *pz = d; return 1; }
		d = z+2;
		if( (c1=='b'||c1=='B') && tok_digit_run(ts,&d,TOK_DIG_BIN) ){ *pz = d; return 1; }
		d = z+2;
		if( (c1=='o'||c1=='O') && tok_digit_run(ts,&d,TOK_DIG_OCT) ){ *pz = d; return 1; }
	}
	if( *z>='0' && *z<='9' ){
		tok_digit_run(ts,&z,TOK_DIG_DEC);
		*pz = z;
		return 1;
	}
	return 0;
}
/*
 * Handle a possible interpolation construct at the cursor inside a double-quoted
 * string or heredoc body. Returns 1 if it consumed one (emitting tokens), else 0
 * (the caller keeps the char as literal). *pFlush is the start of the pending
 * literal run and its line; on a hit we flush it first.
 */
static int tok_try_interp(tok_state *ts,const unsigned char **pLitStart,int *pLitLine){
	const unsigned char *z = ts->z;
	if( *z=='$' && z+1 < ts->zEnd && tok_is_label_start(z[1]) ){
		const unsigned char *zVar = z+1;
		int iLine = ts->iLine;
		while( zVar < ts->zEnd && tok_is_label(*zVar) ){ zVar++; }
		tok_encaps(ts,*pLitStart,z,*pLitLine);
		tok_tok(ts,T_VARIABLE,(const char *)z,(int)(zVar-z),iLine);
		ts->z = zVar;
		/* one optional simple offset [...] or ->prop */
		if( ts->z < ts->zEnd && *ts->z=='[' ){
			/* php's ST_VAR_OFFSET, which is a STATE and therefore a loop, not one
			 * token: it keeps producing tokens until a ']' pops it (or until one of
			 * six bytes gives the input back). This used to read at most a single
			 * offset token, so `"$a[0x]"` -- valid source whose key is the string
			 * "0x" -- left `x]` as encapsed text and a parse error where php has a
			 * T_NUM_STRING and a T_STRING. */
			tok_plain(ts,"[",1);
			ts->z++;
			for(;;){
				int co;
				if( ts->z >= ts->zEnd ){ break; }
				co = *ts->z;
				if( co==']' ){
					tok_plain(ts,"]",1);
					ts->z++;
					break;
				}
				if( co==' '||co=='\n'||co=='\r'||co=='\t'||co=='\\'||co=='\''||co=='#' ){
					/* php's one rule whose whole job is a better parse error: it gives
					 * the input BACK (yyless(0)) and pops the state, so the offset
					 * produces an EMPTY T_ENCAPSED_AND_WHITESPACE and the string
					 * scanner then reads the rest -- ` 0]` and all -- as one more
					 * encapsed run. The empty token is the position a parser reports
					 * the error at, so it is part of the contract. */
					tok_tok(ts,T_ENCAPSED_AND_WHITESPACE,(const char *)ts->z,0,ts->iLine);
					break;
				}
				if( co=='$' && ts->z+1 < ts->zEnd && tok_is_label_start(ts->z[1]) ){
					const unsigned char *v = ts->z+1;
					while( v < ts->zEnd && tok_is_label(*v) ){ v++; }
					tok_tok(ts,T_VARIABLE,(const char *)ts->z,(int)(v-ts->z),ts->iLine);
					ts->z = v;
					continue;
				}
				{
					const unsigned char *n0 = ts->z;
					if( tok_offset_num(ts,&ts->z) ){
						tok_tok(ts,T_NUM_STRING,(const char *)n0,(int)(ts->z-n0),ts->iLine);
						continue;
					}
				}
				if( tok_is_label_start(co) ){
					const unsigned char *l = ts->z;
					while( l < ts->zEnd && tok_is_label(*l) ){ l++; }
					tok_tok(ts,T_STRING,(const char *)ts->z,(int)(l-ts->z),ts->iLine);
					ts->z = l;
					continue;
				}
				if( co < 0x20 || co == 0x7f ){
					char chBad = (char)co;
					tok_tok(ts,T_BAD_CHARACTER,&chBad,1,ts->iLine);
					ts->z++;
					continue;
				}
				/* Everything else is php's generic one-character rule -- `-`, `+`,
				 * `,`, `@`, a brace, a quote: "only '[' or '-' can be valid, but
				 * returning other tokens allows a more explicit parse error". */
				{
					char chTok = (char)co;
					tok_plain(ts,&chTok,1);
					ts->z++;
				}
			}
		}else if( ts->z+2 < ts->zEnd && ts->z[0]=='-' && ts->z[1]=='>' && tok_is_label_start(ts->z[2]) ){
			const unsigned char *l;
			tok_tok(ts,T_OBJECT_OPERATOR,"->",2,ts->iLine);
			ts->z += 2;
			l = ts->z;
			while( l < ts->zEnd && tok_is_label(*l) ){ l++; }
			tok_tok(ts,T_STRING,(const char *)ts->z,(int)(l-ts->z),ts->iLine);
			ts->z = l;
		}else if( ts->z+3 < ts->zEnd && ts->z[0]=='?' && ts->z[1]=='-' && ts->z[2]=='>'
			&& tok_is_label_start(ts->z[3]) ){
			/* php 8.0 gave the simple syntax the NULLSAFE arrow too, on the same
			 * terms as '->': one property name and no further accessor. Without it
			 * `"$a?->b"` was the variable followed by four literal bytes. */
			const unsigned char *l;
			tok_tok(ts,T_NULLSAFE_OBJECT_OPERATOR,"?->",3,ts->iLine);
			ts->z += 3;
			l = ts->z;
			while( l < ts->zEnd && tok_is_label(*l) ){ l++; }
			tok_tok(ts,T_STRING,(const char *)ts->z,(int)(l-ts->z),ts->iLine);
			ts->z = l;
		}
		*pLitStart = ts->z;
		*pLitLine  = ts->iLine;
		return 1;
	}
	if( *z=='{' && z+1 < ts->zEnd && z[1]=='$' ){
		tok_encaps(ts,*pLitStart,z,*pLitLine);
		tok_tok(ts,T_CURLY_OPEN,"{",1,ts->iLine);
		ts->z = z+1;
		tok_scan_curly(ts,0);
		*pLitStart = ts->z;
		*pLitLine  = ts->iLine;
		return 1;
	}
	if( *z=='$' && z+1 < ts->zEnd && z[1]=='{' ){
		tok_encaps(ts,*pLitStart,z,*pLitLine);
		tok_tok(ts,T_DOLLAR_OPEN_CURLY_BRACES,"${",2,ts->iLine);
		ts->z = z+2;
		tok_scan_curly(ts,1);
		*pLitStart = ts->z;
		*pLitLine  = ts->iLine;
		return 1;
	}
	return 0;
}

/*
 * Scan a brace-delimited expression inside a string ("{$...}" or "${...}").
 * The opening brace token was already emitted and ts->z points just past it.
 * Emits PHP tokens until the matching close brace, which it emits as a plain
 * "}" string token. bVarname: the first label (if immediately followed by '}'
 * or '[') is a T_STRING_VARNAME (the "${name}" form).
 */
static void tok_scan_curly(tok_state *ts,int bVarname){
	int depth = 1;
	if( bVarname && ts->z < ts->zEnd && tok_is_label_start(*ts->z) ){
		const unsigned char *l = ts->z;
		while( l < ts->zEnd && tok_is_label(*l) ){ l++; }
		if( l < ts->zEnd && (*l=='}' || *l=='[') ){
			tok_tok(ts,T_STRING_VARNAME,(const char *)ts->z,(int)(l-ts->z),ts->iLine);
			ts->z = l;
		}
	}
	while( ts->z < ts->zEnd && depth > 0 && !ts->bOOM ){
		int eff;
		if( *ts->z=='}' ){
			depth--;
			if( depth == 0 ){
				tok_plain(ts,"}",1);
				ts->z++;
				return;
			}
		}
		eff = tok_lex_one(ts);
		if( eff == '{' ){ depth++; }
		else if( eff == '}' ){ depth--; if( depth==0 ){ return; } }
		else if( eff < 0 ){ return; } /* close tag / EOF safety */
	}
}

/*
 * Scan a double-quoted string or backtick string starting at the opening
 * delimiter (ts->z points at it). If double-quoted with no interpolation the
 * whole literal is one T_CONSTANT_ENCAPSED_STRING; otherwise it splits into the
 * delimiter, encapsed runs and interpolation tokens.
 */
static void tok_scan_dquote(tok_state *ts,int chDelim){
	const unsigned char *zOpen = ts->z;
	int iOpenLine = ts->iLine;
	/* A leading `b`/`B` is php's binary-string prefix (see tok_lex_one): it belongs
	 * to the token, so the token starts at zOpen while the DELIMITER scan starts
	 * one byte later. nPfx is 1 exactly when the prefix is there. */
	int nPfx = (*zOpen != (unsigned char)chDelim) ? 1 : 0;
	const unsigned char *zScan;
	int bInterp = 0;
	int bClosed = 0;
	ts->z += nPfx;
	zScan = ts->z+1;
	/* Peek for interpolation to decide constant-vs-split (only for '"'). */
	while( zScan < ts->zEnd ){
		int c = *zScan;
		if( c=='\\' ){ zScan += 2; continue; }
		if( c==chDelim ){ bClosed = 1; break; }
		if( c=='$' && zScan+1 < ts->zEnd && (tok_is_label_start(zScan[1])||zScan[1]=='{') ){ bInterp = 1; break; }
		if( c=='{' && zScan+1 < ts->zEnd && zScan[1]=='$' ){ bInterp = 1; break; }
		zScan++;
	}
	if( chDelim=='"' && !bInterp && bClosed ){
		/* Whole constant string. Find the real closing quote. */
		const unsigned char *z = ts->z+1;
		while( z < ts->zEnd ){
			if( *z=='\\' && z+1 < ts->zEnd ){ z += 2; continue; }
			if( *z=='"' ){ break; }
			z++;
		}
		if( z < ts->zEnd ){ z++; } /* include closing quote */
		tok_tok(ts,T_CONSTANT_ENCAPSED_STRING,(const char *)zOpen,(int)(z-zOpen),iOpenLine);
		tok_bump_lines(ts,ts->z,z);
		ts->z = z;
		return;
	}
	/* Split form: opening delimiter, then body, then closing delimiter. */
	{
		char aOpen[2];
		char d = (char)chDelim;
		const unsigned char *litStart;
		int litLine;
		/* The opening token carries the prefix: php emits `b"` as one two-byte
		 * single-character-token, not `b` and then `"`. */
		aOpen[0] = nPfx ? (char)zOpen[0] : d;
		aOpen[1] = d;
		tok_plain(ts,nPfx ? aOpen : &d,nPfx ? 2 : 1);
		ts->z++;
		litStart = ts->z;
		litLine  = ts->iLine;
		while( ts->z < ts->zEnd && !ts->bOOM ){
			int c = *ts->z;
			if( c=='\\' && ts->z+1 < ts->zEnd ){
				if( ts->z[1]=='\n' ){ ts->iLine++; } /* escaped newline still advances the line */
				ts->z += 2;
				continue;
			}
			if( c==chDelim ){
				tok_encaps(ts,litStart,ts->z,litLine);
				tok_plain(ts,&d,1);
				ts->z++;
				return;
			}
			if( c=='$' || c=='{' ){
				if( tok_try_interp(ts,&litStart,&litLine) ){ continue; }
			}
			if( tok_at_nl(ts->z,ts->zEnd) ){ ts->iLine++; }
			ts->z++;
		}
		/* Unterminated: flush what we have. */
		tok_encaps(ts,litStart,ts->z,litLine);
	}
}

/* Does the line at z (already at line start) begin the heredoc closing marker
 * for zLabel? Returns the end of the label (past it) if so, else 0. */
static const unsigned char * tok_heredoc_close(tok_state *ts,const unsigned char *z,
		const char *zLabel,int nLabel){
	const unsigned char *p = z;
	int i;
	while( p < ts->zEnd && (*p==' '||*p=='\t') ){ p++; }
	if( p + nLabel > ts->zEnd ){ return 0; } /* not enough bytes left for the label */
	for( i = 0 ; i < nLabel ; ++i ){
		if( p[i] != (unsigned char)zLabel[i] ){ return 0; }
	}
	p += nLabel;
	if( p < ts->zEnd && tok_is_label(*p) ){ return 0; } /* label is a prefix of a longer word */
	return p;
}

/*
 * Scan a heredoc/nowdoc starting at "<<<". ts->z points at the first '<'.
 * Returns 1 if a valid heredoc was consumed, 0 if this "<<<" is not a valid
 * heredoc start (the caller then falls through to operator lexing: T_SL + '<').
 * A valid start is: "<<<" [ws]* ["|']? LABEL ["|']? immediately followed by
 * an optional '\r' and a '\n'.
 */
static int tok_scan_heredoc(tok_state *ts){
	const unsigned char *zStart = ts->z;
	int iStartLine = ts->iLine;
	/* `b<<<LABEL`: the binary-string prefix is part of T_START_HEREDOC. */
	int nPfx = (*zStart != '<') ? 1 : 0;
	const unsigned char *z = ts->z+3+nPfx;
	int bNowdoc = 0;
	int chQuote = 0;
	const unsigned char *zLabel;
	int nLabel;
	const unsigned char *litStart;
	int litLine;
	/* optional spaces/tabs after <<< */
	while( z < ts->zEnd && (*z==' '||*z=='\t') ){ z++; }
	if( z < ts->zEnd && (*z=='"' || *z=='\'') ){
		chQuote = *z;
		bNowdoc = (*z=='\'');
		z++;
	}
	zLabel = z;
	while( z < ts->zEnd && tok_is_label(*z) ){ z++; }
	nLabel = (int)(z - zLabel);
	if( nLabel < 1 ){ return 0; } /* no label -> not a heredoc */
	/* Every failure below returns 0 with ts->z still on the first byte, so a
	 * `b<<<` that turns out not to open a heredoc can fall back to lexing the
	 * prefix as an ordinary label. */
	if( chQuote ){
		if( z < ts->zEnd && *z==chQuote ){ z++; }
		else { return 0; } /* unbalanced quote -> not a heredoc */
	}
	/* The label must be immediately followed by an optional '\r' then '\n'. */
	if( z < ts->zEnd && *z=='\r' && z+1 < ts->zEnd && z[1]=='\n' ){ z += 2; }
	else if( z < ts->zEnd && *z=='\n' ){ z += 1; }
	else { return 0; } /* junk or EOF after the marker -> not a heredoc */
	/* Emit T_START_HEREDOC (delimiters + trailing newline). */
	tok_tok(ts,T_START_HEREDOC,(const char *)zStart,(int)(z-zStart),iStartLine);
	tok_bump_lines(ts,zStart,z);
	ts->z = z;
	/* Scan body line by line until the closing marker. */
	litStart = ts->z;
	litLine  = ts->iLine;
	while( ts->z < ts->zEnd && !ts->bOOM ){
		/* At a line start, test for the closing marker. */
		const unsigned char *pClose = tok_heredoc_close(ts,ts->z,(const char *)zLabel,nLabel);
		if( pClose ){
			int iCloseLine;
			tok_encaps(ts,litStart,ts->z,litLine);
			iCloseLine = ts->iLine;
			tok_tok(ts,T_END_HEREDOC,(const char *)ts->z,(int)(pClose-ts->z),iCloseLine);
			ts->z = pClose;
			return 1;
		}
		/* Process one line's content. */
		while( ts->z < ts->zEnd ){
			int c = *ts->z;
			if( c=='\n' ){ ts->iLine++; ts->z++; break; }
			if( c=='\r' && (ts->z+1>=ts->zEnd || ts->z[1]!='\n') ){ ts->iLine++; ts->z++; continue; }
			if( !bNowdoc && (c=='\\') && ts->z+1 < ts->zEnd ){
				if( ts->z[1]=='\n' ){ ts->iLine++; } /* escaped newline still advances the line */
				ts->z += 2;
				continue;
			}
			if( !bNowdoc && (c=='$' || c=='{') ){
				if( tok_try_interp(ts,&litStart,&litLine) ){ continue; }
			}
			ts->z++;
		}
	}
	tok_encaps(ts,litStart,ts->z,litLine);
	return 1;
}

/* One cast keyword between the parens, e.g. "int". Returns the cast T_* id or 0. */
static int tok_cast_id(const char *z,int n){
	if( tok_ci_eq(z,n,"int") || tok_ci_eq(z,n,"integer") ) return T_INT_CAST;
	if( tok_ci_eq(z,n,"float") || tok_ci_eq(z,n,"double") || tok_ci_eq(z,n,"real") ) return T_DOUBLE_CAST;
	if( tok_ci_eq(z,n,"string") || tok_ci_eq(z,n,"binary") ) return T_STRING_CAST;
	if( tok_ci_eq(z,n,"array") ) return T_ARRAY_CAST;
	if( tok_ci_eq(z,n,"object") ) return T_OBJECT_CAST;
	if( tok_ci_eq(z,n,"bool") || tok_ci_eq(z,n,"boolean") ) return T_BOOL_CAST;
	if( tok_ci_eq(z,n,"unset") ) return T_UNSET_CAST;
	/* php 8.5's `(void)`. It converts nothing and the grammar takes it only at the
	 * head of an expression statement, but the SCANNER produces it wherever the
	 * spelling appears -- so `$x = (void);` is T_VOID_CAST followed by ';'. */
	if( tok_ci_eq(z,n,"void") ) return T_VOID_CAST;
	return 0;
}

/*
 * Try to lex "( <ws>? castword <ws>? )" at ts->z (pointing at '('). On success
 * emits the cast token and returns 1; otherwise returns 0 and consumes nothing.
 */
static int tok_try_cast(tok_state *ts){
	const unsigned char *p = ts->z+1;
	const unsigned char *w0,*w1;
	int id;
	while( p < ts->zEnd && (*p==' '||*p=='\t') ){ p++; }
	w0 = p;
	while( p < ts->zEnd && tok_is_label(*p) ){ p++; }
	w1 = p;
	if( w1 == w0 ){ return 0; }
	id = tok_cast_id((const char *)w0,(int)(w1-w0));
	if( id == 0 ){ return 0; }
	while( p < ts->zEnd && (*p==' '||*p=='\t') ){ p++; }
	if( p >= ts->zEnd || *p != ')' ){ return 0; }
	p++;
	tok_tok(ts,id,(const char *)ts->z,(int)(p-ts->z),ts->iLine);
	ts->z = p;
	return 1;
}

/*
 * Lex exactly one PHP-mode token and emit it. Returns:
 *   0   normal token
 *  '{' / '}'  when it emitted a bare '{' / '}' (for curly-expr brace tracking)
 *  -1  when it emitted a close tag or hit EOF (leave PHP mode)
 * Whitespace and comments preserve ts->bProp; every other token consumes it.
 */
static int tok_lex_one(tok_state *ts){
	const unsigned char *z = ts->z;
	int c;
	int bWasProp;
	int bWasCase;
	if( z >= ts->zEnd ){ return -1; }
	c = *z;
	/* Whitespace run (preserves property state). */
	if( tok_is_ws(c) ){
		const unsigned char *z0 = z;
		int iLine = ts->iLine;
		while( ts->z < ts->zEnd && tok_is_ws(*ts->z) ){
			if( tok_at_nl(ts->z,ts->zEnd) ){ ts->iLine++; }
			ts->z++;
		}
		tok_tok(ts,T_WHITESPACE,(const char *)z0,(int)(ts->z-z0),iLine);
		return 0;
	}
	/* Comments: hash/slash-slash to EOL-or-close-tag, and block comments. Preserve property state.
	 * A LINE ending is any of "\n", "\r" and "\r\n" -- a bare CR ends a line comment in php too,
	 * so a CR-only file (old Mac endings) is a stream of comments and code there and was ONE
	 * comment running to the end of the file here. */
	if( c=='#' && (!(z+1 < ts->zEnd && z[1]=='[') || ts->bArrow) ){
		const unsigned char *z0 = z;
		int iLine = ts->iLine;
		ts->z++;
		while( ts->z < ts->zEnd && *ts->z!='\n' && *ts->z!='\r' ){
			if( *ts->z=='?' && ts->z+1 < ts->zEnd && ts->z[1]=='>' ){ break; }
			ts->z++;
		}
		tok_tok(ts,T_COMMENT,(const char *)z0,(int)(ts->z-z0),iLine);
		return 0;
	}
	if( c=='/' && z+1 < ts->zEnd && z[1]=='/' ){
		const unsigned char *z0 = z;
		int iLine = ts->iLine;
		ts->z += 2;
		while( ts->z < ts->zEnd && *ts->z!='\n' && *ts->z!='\r' ){
			if( *ts->z=='?' && ts->z+1 < ts->zEnd && ts->z[1]=='>' ){ break; }
			ts->z++;
		}
		tok_tok(ts,T_COMMENT,(const char *)z0,(int)(ts->z-z0),iLine);
		return 0;
	}
	if( c=='/' && z+1 < ts->zEnd && z[1]=='*' ){
		const unsigned char *z0 = z;
		int iLine = ts->iLine;
		/* A doc comment is slash-star-star followed by a whitespace char (php's
		 * rule): the third char must be '*' and the fourth must be whitespace. */
		int bDoc = ( z+2 < ts->zEnd && z[2]=='*' && z+3 < ts->zEnd && tok_is_ws(z[3]) );
		ts->z += 2;
		while( ts->z < ts->zEnd ){
			if( *ts->z=='*' && ts->z+1 < ts->zEnd && ts->z[1]=='/' ){ ts->z += 2; break; }
			if( tok_at_nl(ts->z,ts->zEnd) ){ ts->iLine++; }
			ts->z++;
		}
		tok_tok(ts,bDoc ? T_DOC_COMMENT : T_COMMENT,(const char *)z0,(int)(ts->z-z0),iLine);
		return 0;
	}
	/* From here the token consumes property/case state. */
	bWasProp = ts->bProp;
	bWasCase = ts->bCaseName;
	ts->bProp = 0;
	ts->bArrow = 0;
	ts->bCaseName = 0;
	/* Close tag. */
	if( c=='?' && z+1 < ts->zEnd && z[1]=='>' ){
		const unsigned char *z0 = z;
		int iLine = ts->iLine;
		ts->z += 2;
		/* php swallows one trailing NEWLINE into the close tag, and its newline is
		 * ("\r\n"|"\n"|"\r") -- a lone CR counts. `?>\r\r\n` therefore ends the tag
		 * after the FIRST CR (the pair "\r\r" is not "\r\n"), and the inline HTML that
		 * follows starts a line later. */
		if( ts->z < ts->zEnd && *ts->z=='\r' && ts->z+1 < ts->zEnd && ts->z[1]=='\n' ){ ts->z += 2; ts->iLine++; }
		else if( ts->z < ts->zEnd && (*ts->z=='\n' || *ts->z=='\r') ){ ts->z++; ts->iLine++; }
		tok_tok(ts,T_CLOSE_TAG,(const char *)z0,(int)(ts->z-z0),iLine);
		return -1;
	}
	/* #[ attribute open. */
	if( c=='#' && z+1 < ts->zEnd && z[1]=='[' ){
		tok_tok(ts,T_ATTRIBUTE,"#[",2,ts->iLine);
		ts->z += 2;
		return 0;
	}
	/* Variable. */
	if( c=='$' && z+1 < ts->zEnd && tok_is_label_start(z[1]) ){
		const unsigned char *v = z+1;
		while( v < ts->zEnd && tok_is_label(*v) ){ v++; }
		tok_tok(ts,T_VARIABLE,(const char *)z,(int)(v-z),ts->iLine);
		ts->z = v;
		return 0;
	}
	/* php's BINARY-STRING PREFIX. A single `b`/`B` welded to a quote or to `<<<`
	 * is not an identifier: it is part of the string TOKEN, and php's scanner says
	 * so -- `b'foo'` is one T_CONSTANT_ENCAPSED_STRING six bytes long, an
	 * interpolating `b"foo$x"` opens with a two-byte `b"` and `b<<<'S'` is a
	 * T_START_HEREDOC carrying the `b`. It marks nothing at runtime (php has one
	 * string type), which is exactly why it survives in real source. The prefix is
	 * ADJACENT only: `b <<<'S'` and `bb'foo'` are an identifier and a string, and a
	 * `b` in php's LOOKING_FOR_PROPERTY state (right after `->`/`?->`) is a member
	 * NAME, never a prefix. */
	if( (c=='b' || c=='B') && !bWasProp && z+1 < ts->zEnd
	 && ( z[1]=='\'' || z[1]=='"'
	   || (z[1]=='<' && z+3 < ts->zEnd && z[2]=='<' && z[3]=='<') ) ){
		if( z[1]=='\'' ){
			const unsigned char *p = z+2;
			int bClosed = 0;
			while( p < ts->zEnd ){
				if( *p=='\\' && p+1 < ts->zEnd ){ p += 2; continue; }
				if( *p=='\'' ){ p++; bClosed = 1; break; }
				p++;
			}
			tok_tok(ts,bClosed ? T_CONSTANT_ENCAPSED_STRING : T_ENCAPSED_AND_WHITESPACE,
				(const char *)z,(int)(p-z),ts->iLine);
			tok_bump_lines(ts,z,p);
			ts->z = p;
			return 0;
		}
		if( z[1]=='"' ){
			tok_scan_dquote(ts,'"');
			return 0;
		}
		if( tok_scan_heredoc(ts) ){ return 0; }
		/* Not a heredoc after all: fall through and lex the `b` as an identifier. */
	}
	/* Namespaced name / identifier / keyword. */
	if( tok_is_label_start(c) || (c=='\\' && z+1 < ts->zEnd && tok_is_label_start(z[1])) ){
		const unsigned char *p = z;
		int bLeadBackslash = (c=='\\');
		int bInner = 0;                 /* saw an internal backslash */
		const unsigned char *firstLabelStart, *firstLabelEnd;
		if( bLeadBackslash ){ p++; }
		firstLabelStart = p;
		while( p < ts->zEnd && tok_is_label(*p) ){ p++; }
		firstLabelEnd = p;
		/* Consume further \label segments. */
		while( p+1 < ts->zEnd && *p=='\\' && tok_is_label_start(p[1]) ){
			bInner = 1;
			p++;
			while( p < ts->zEnd && tok_is_label(*p) ){ p++; }
		}
		if( bLeadBackslash ){
			tok_tok(ts,T_NAME_FULLY_QUALIFIED,(const char *)z,(int)(p-z),ts->iLine);
			ts->z = p;
			return 0;
		}
		if( bInner ){
			int nFirst = (int)(firstLabelEnd - firstLabelStart);
			int id = T_NAME_QUALIFIED;
			if( tok_ci_eq((const char *)firstLabelStart,nFirst,"namespace") ){ id = T_NAME_RELATIVE; }
			tok_tok(ts,id,(const char *)z,(int)(p-z),ts->iLine);
			ts->z = p;
			return 0;
		}
		/* Lone identifier: keyword, contextual, or T_STRING. */
		{
			int n = (int)(firstLabelEnd - z);
			int id = T_STRING;
			sxu32 k;
			if( bWasProp ){
				id = T_STRING;              /* property access after -> / ?-> */
			}else if( tok_ci_eq((const char *)z,n,"enum") ){
				/* Contextual, and php has TWO rules for it, tried in this order:
				 *
				 *   "enum" WS_OR_COMMENTS ("extends"|"implements") WS_OR_COMMENTS
				 *        -> T_STRING: this is a CLASS NAMED "enum", as in
				 *           `class Enum extends X {}` -- which is ordinary source
				 *           (nikic/php-parser's own emulation tests carry it);
				 *   "enum" WS_OR_COMMENTS LABEL-START
				 *        -> T_ENUM.
				 *
				 * The separator is php's WHITESPACE_OR_COMMENTS, not plain
				 * whitespace: a block comment between the two is a separator too. */
				int sawWs = 0;
				const unsigned char *q = tok_skip_ws_comments(ts,firstLabelEnd,&sawWs);
				if( sawWs && q < ts->zEnd && tok_is_label_start(*q) ){
					const unsigned char *w = q;
					int nw;
					while( w < ts->zEnd && tok_is_label(*w) ){ w++; }
					nw = (int)(w - q);
					if( tok_ci_eq((const char *)q,nw,"extends")
					 || tok_ci_eq((const char *)q,nw,"implements") ){
						id = T_STRING;
					}else{
						id = T_ENUM;
					}
				}
			}else if( tok_ci_eq((const char *)z,n,"yield") ){
				/* Contextual: "yield from" collapses to one T_YIELD_FROM. */
				const unsigned char *q = firstLabelEnd;
				const unsigned char *ws = q;
				while( q < ts->zEnd && (*q==' '||*q=='\t'||*q=='\n'||*q=='\r'||*q=='\v'||*q=='\f') ){ q++; }
				if( q > ws && q+4 <= ts->zEnd && tok_ci_eq((const char *)q,4,"from")
					&& (q+4 >= ts->zEnd || !tok_is_label(q[4])) ){
					const unsigned char *e = q+4;
					tok_tok(ts,T_YIELD_FROM,(const char *)z,(int)(e-z),ts->iLine);
					tok_bump_lines(ts,firstLabelEnd,e);
					ts->z = e;
					return 0;
				}
				id = T_YIELD;
			}else{
				for( k = 0 ; k < SX_ARRAYSIZE(aKeyword) ; ++k ){
					if( tok_ci_eq((const char *)z,n,aKeyword[k].zName) ){
						id = aKeyword[k].iId;
						break;
					}
				}
			}
			/* php 8.4's asymmetric-visibility modifiers are ONE token whose text is
			 * the whole `private(set)` -- no whitespace and no comment anywhere
			 * inside it, and both halves case-insensitive. Emitted here rather than
			 * from the keyword table because the spelling straddles a paren pair
			 * that would otherwise lex as three tokens. */
			if( (id == T_PRIVATE || id == T_PROTECTED || id == T_PUBLIC)
			 && firstLabelEnd + 5 <= ts->zEnd
			 && firstLabelEnd[0]=='('
			 && tok_lower(firstLabelEnd[1])=='s'
			 && tok_lower(firstLabelEnd[2])=='e'
			 && tok_lower(firstLabelEnd[3])=='t'
			 && firstLabelEnd[4]==')' ){
				int idSet = id == T_PRIVATE ? T_PRIVATE_SET
				          : (id == T_PROTECTED ? T_PROTECTED_SET : T_PUBLIC_SET);
				tok_tok(ts,idSet,(const char *)z,n+5,ts->iLine);
				ts->z = firstLabelEnd + 5;
				return 0;
			}
			/* Under TOKEN_PARSE, a reserved word right after 'case' that names an
			 * enum case (followed by ';' or '=') is T_STRING; a switch 'case
			 * array(...)'/'case expr:' keeps the keyword. */
			if( bWasCase && id != T_STRING ){
				const unsigned char *q = firstLabelEnd;
				while( q < ts->zEnd && tok_is_ws(*q) ){ q++; }
				/* ';' ends a pure case, a lone '=' (not '=='/'=>') starts a backed
				 * case value; both mark an enum case name. */
				if( q < ts->zEnd && (*q==';' ||
					(*q=='=' && (q+1>=ts->zEnd || (q[1]!='=' && q[1]!='>')))) ){
					id = T_STRING;
				}
			}
			if( ts->bParse && id != T_STRING ){
				/* A trait adaptation names methods with ANY identifier, reserved
				 * words included: php's parser re-tags `namespace as bar;` and
				 * `foo as default;` / `foo as public echo;` to T_STRING -- the word
				 * before `as`, and the alias that ends the rule (a visibility
				 * modifier straight after `as` stays one). */
				int sawWs = 0;
				const unsigned char *q = tok_skip_ws_comments(ts,firstLabelEnd,&sawWs);
				int bMod = (id == T_PUBLIC || id == T_PROTECTED || id == T_PRIVATE
					|| id == T_STATIC || id == T_ABSTRACT || id == T_FINAL || id == T_READONLY);
				int bPrevMod = (ts->iPrev1 == T_PUBLIC || ts->iPrev1 == T_PROTECTED
					|| ts->iPrev1 == T_PRIVATE || ts->iPrev1 == T_STATIC || ts->iPrev1 == T_ABSTRACT
					|| ts->iPrev1 == T_FINAL || ts->iPrev1 == T_READONLY);
				if( sawWs && q + 2 <= ts->zEnd && tok_ci_eq((const char *)q,2,"as")
				 && (q + 2 == ts->zEnd || !tok_is_label(q[2])) ){
					id = T_STRING;
				}else if( q < ts->zEnd && *q == ';'
				       && ((ts->iPrev1 == T_AS && !bMod) || (bPrevMod && ts->iPrev2 == T_AS)) ){
					id = T_STRING;
				}
			}
			if( id == T_STRING ){
				tok_tok(ts,T_STRING,(const char *)z,n,ts->iLine);
			}else{
				tok_tok(ts,id,(const char *)z,n,ts->iLine);
			}
			ts->z = firstLabelEnd;
			if( id == T_HALT_COMPILER && ts->pHl == 0 ){
				/* (php's highlighter scans the remainder as code all the same) */
				if( ts->pStrip ){
					tok_halt_tail(ts);
					return -1;
				}
				ts->nHaltNeed = 3;   /* tok_halt_count / tok_halt_cut */
			}
			/* Under TOKEN_PARSE, a reserved word naming a function/method or a
			 * class constant becomes T_STRING (semi-reserved words); force the
			 * next identifier to T_STRING like a member name. 'case' arms a
			 * conditional retag (enum case names only — see the identifier path). */
			if( ts->bParse && (id == T_FUNCTION || id == T_CONST) ){
				ts->bProp = 1;
			}
			if( ts->bParse && id == T_CASE ){
				ts->bCaseName = 1;
			}
			return 0;
		}
	}
	/* Lone backslash -> namespace separator. */
	if( c=='\\' ){
		tok_tok(ts,T_NS_SEPARATOR,"\\",1,ts->iLine);
		ts->z++;
		return 0;
	}
	/* Number. */
	if( (c>='0'&&c<='9') || (c=='.' && z+1 < ts->zEnd && z[1]>='0' && z[1]<='9') ){
		const unsigned char *p = z;
		int isFloat = 0;
		int id;
		if( c=='0' && p+2 < ts->zEnd && (p[1]=='x'||p[1]=='X')
				&& ((p[2]>='0'&&p[2]<='9')||(p[2]>='a'&&p[2]<='f')||(p[2]>='A'&&p[2]<='F')) ){
			const unsigned char *d0;
			p += 2; d0 = p;
			tok_digit_run(ts,&p,TOK_DIG_HEX);
			id = tok_int_overflows(d0,p,16) ? T_DNUMBER : T_LNUMBER;
		}else if( c=='0' && p+2 < ts->zEnd && (p[1]=='b'||p[1]=='B') && (p[2]=='0'||p[2]=='1') ){
			const unsigned char *d0;
			p += 2; d0 = p;
			tok_digit_run(ts,&p,TOK_DIG_BIN);
			id = tok_int_overflows(d0,p,2) ? T_DNUMBER : T_LNUMBER;
		}else if( c=='0' && p+2 < ts->zEnd && (p[1]=='o'||p[1]=='O') && (p[2]>='0'&&p[2]<='7') ){
			const unsigned char *d0;
			p += 2; d0 = p;
			tok_digit_run(ts,&p,TOK_DIG_OCT);
			id = tok_int_overflows(d0,p,8) ? T_DNUMBER : T_LNUMBER;
		}else{
			const unsigned char *intStart = p;
			int allOctalDigits = 1;
			const unsigned char *q;
			tok_digit_run(ts,&p,TOK_DIG_DEC);
			for( q = intStart ; q < p ; ++q ){
				if( *q>'7' && *q<='9' ){ allOctalDigits = 0; }
			}
			if( p < ts->zEnd && *p=='.' && !(c=='.') ){
				/* fractional part (unless the token itself started with '.') */
				isFloat = 1;
				p++;
				tok_digit_run(ts,&p,TOK_DIG_DEC);
			}else if( c=='.' ){
				isFloat = 1; /* .5 style: leading dot already consumed below */
			}
			if( c=='.' ){
				/* token began with '.': consume the dot + digits here */
				p = z+1;
				tok_digit_run(ts,&p,TOK_DIG_DEC);
				isFloat = 1;
			}
			if( p < ts->zEnd && (*p=='e'||*p=='E') ){
				const unsigned char *e = p+1;
				if( e < ts->zEnd && (*e=='+'||*e=='-') ){ e++; }
				if( e < ts->zEnd && *e>='0' && *e<='9' ){
					isFloat = 1;
					p = e;
					tok_digit_run(ts,&p,TOK_DIG_DEC);
				}
			}
			if( isFloat ){
				id = T_DNUMBER;
			}else if( intStart < ts->zEnd && *intStart=='0' && (p-intStart) > 1 && allOctalDigits ){
				/* legacy octal 0NNN */
				id = tok_int_overflows(intStart+1,p,8) ? T_DNUMBER : T_LNUMBER;
			}else{
				id = tok_int_overflows(intStart,p,10) ? T_DNUMBER : T_LNUMBER;
			}
		}
		tok_tok(ts,id,(const char *)z,(int)(p-z),ts->iLine);
		ts->z = p;
		return 0;
	}
	/* Strings. */
	if( c=='\'' ){
		const unsigned char *p = z+1;
		int bClosed = 0;
		while( p < ts->zEnd ){
			if( *p=='\\' && p+1 < ts->zEnd ){ p += 2; continue; }
			if( *p=='\'' ){ p++; bClosed = 1; break; }
			p++;
		}
		/* An unterminated single-quoted string is one T_ENCAPSED_AND_WHITESPACE in php. */
		tok_tok(ts,bClosed ? T_CONSTANT_ENCAPSED_STRING : T_ENCAPSED_AND_WHITESPACE,
			(const char *)z,(int)(p-z),ts->iLine);
		tok_bump_lines(ts,z,p);
		ts->z = p;
		return 0;
	}
	if( c=='"' ){ tok_scan_dquote(ts,'"'); return 0; }
	if( c=='`' ){ tok_scan_dquote(ts,'`'); return 0; }
	/* Heredoc / nowdoc (falls through to operators if not a valid start). */
	if( c=='<' && z+2 < ts->zEnd && z[1]=='<' && z[2]=='<' ){
		if( tok_scan_heredoc(ts) ){ return 0; }
	}
	/* Cast operators. */
	if( c=='(' ){
		if( tok_try_cast(ts) ){ return 0; }
	}
	/* Object operators set the one-shot property state (next identifier -> T_STRING). */
	if( c=='?' && z+2 < ts->zEnd && z[1]=='-' && z[2]=='>' ){
		tok_tok(ts,T_NULLSAFE_OBJECT_OPERATOR,"?->",3,ts->iLine);
		ts->z += 3;
		ts->bProp = 1;
		ts->bArrow = 1;
		return 0;
	}
	if( c=='-' && z+1 < ts->zEnd && z[1]=='>' ){
		tok_tok(ts,T_OBJECT_OPERATOR,"->",2,ts->iLine);
		ts->z += 2;
		ts->bProp = 1;
		ts->bArrow = 1;
		return 0;
	}
	/* Under TOKEN_PARSE, php re-tags a reserved word used as a member name after
	 * "::" as T_STRING (e.g. Foo::class, Foo::empty). Mirror that with bProp. */
	if( c==':' && z+1 < ts->zEnd && z[1]==':' ){
		tok_tok(ts,T_DOUBLE_COLON,"::",2,ts->iLine);
		ts->z += 2;
		if( ts->bParse ){ ts->bProp = 1; }
		return 0;
	}
	/* Multi-char and single-char operators (longest match first). */
	{
		const unsigned char *e = ts->zEnd;
		int r0 = c;
		int r1 = (z+1<e)?z[1]:-1;
		int r2 = (z+2<e)?z[2]:-1;
		#define TK3(a,b,cc,id) if(r0==(a)&&r1==(b)&&r2==(cc)){ tok_tok(ts,id,(const char*)z,3,ts->iLine); ts->z+=3; return 0; }
		#define TK2(a,b,id)    if(r0==(a)&&r1==(b)){ tok_tok(ts,id,(const char*)z,2,ts->iLine); ts->z+=2; return 0; }
		TK3('=','=','=',T_IS_IDENTICAL)
		TK3('!','=','=',T_IS_NOT_IDENTICAL)
		TK3('<','=','>',T_SPACESHIP)
		TK3('*','*','=',T_POW_EQUAL)
		TK3('.','.','.',T_ELLIPSIS)
		TK3('<','<','=',T_SL_EQUAL)
		TK3('>','>','=',T_SR_EQUAL)
		TK3('?','?','=',T_COALESCE_EQUAL)
		TK2('=','=',T_IS_EQUAL)
		TK2('!','=',T_IS_NOT_EQUAL)
		TK2('<','>',T_IS_NOT_EQUAL)
		TK2('<','=',T_IS_SMALLER_OR_EQUAL)
		TK2('>','=',T_IS_GREATER_OR_EQUAL)
		TK2('&','&',T_BOOLEAN_AND)
		TK2('|','|',T_BOOLEAN_OR)
		TK2('|','>',T_PIPE)
		TK2('+','+',T_INC)
		TK2('-','-',T_DEC)
		TK2('=','>',T_DOUBLE_ARROW)
		TK2('<','<',T_SL)
		TK2('>','>',T_SR)
		TK2('*','*',T_POW)
		TK2('?','?',T_COALESCE)
		TK2('+','=',T_PLUS_EQUAL)
		TK2('-','=',T_MINUS_EQUAL)
		TK2('*','=',T_MUL_EQUAL)
		TK2('/','=',T_DIV_EQUAL)
		TK2('.','=',T_CONCAT_EQUAL)
		TK2('%','=',T_MOD_EQUAL)
		TK2('&','=',T_AND_EQUAL)
		TK2('|','=',T_OR_EQUAL)
		TK2('^','=',T_XOR_EQUAL)
		#undef TK3
		#undef TK2
	}
	/* Ampersand: FOLLOWED (by var / vararg) vs NOT, looking past whitespace. */
	if( c=='&' ){
		const unsigned char *p = z+1;
		int id;
		while( p < ts->zEnd && tok_is_ws(*p) ){ p++; }
		if( (p < ts->zEnd && *p=='$') ||
			(p+2 < ts->zEnd && p[0]=='.' && p[1]=='.' && p[2]=='.') ){
			id = T_AMPERSAND_FOLLOWED_BY_VAR_OR_VARARG;
		}else{
			id = T_AMPERSAND_NOT_FOLLOWED_BY_VAR_OR_VARARG;
		}
		tok_tok(ts,id,"&",1,ts->iLine);
		ts->z++;
		return 0;
	}
	/* Control bytes that begin no token are T_BAD_CHARACTER in php. */
	if( c < 0x20 || c == 0x7f ){
		char ch = (char)c;
		tok_tok(ts,T_BAD_CHARACTER,&ch,1,ts->iLine);
		ts->z++;
		return 0;
	}
	/* Single-char token, returned as a bare string. */
	{
		char ch = (char)c;
		tok_plain(ts,&ch,1);
		ts->z++;
		if( c=='{' ) return '{';
		if( c=='}' ) return '}';
		return 0;
	}
}

/* Is short_open_tag on for this scan (php's CG(short_tags))? */
static int tok_short_tags(tok_state *ts){
	return ts->pCtx == 0 || !ts->pCtx->pVm->bShortTagOff;
}
/* Emit T_OPEN_TAG/T_OPEN_TAG_WITH_ECHO at ts->z; returns 1 if a tag was found. */
static int tok_open_tag(tok_state *ts){
	const unsigned char *z = ts->z;
	if( z+2 < ts->zEnd && z[0]=='<' && z[1]=='?' && z[2]=='=' ){
		tok_tok(ts,T_OPEN_TAG_WITH_ECHO,"<?=",3,ts->iLine);
		ts->z = z+3;
		return 1;
	}
	if( z+4 <= ts->zEnd && z[0]=='<' && z[1]=='?'
		&& tok_lower(z[2])=='p' && tok_lower(z[3])=='h' && z+5 <= ts->zEnd && tok_lower(z[4])=='p'
		&& (z+5 >= ts->zEnd || tok_is_ws(z[5])) ){
		/* Require <?php to be followed by whitespace or EOF. */
		const unsigned char *p = z+5;
		if( p >= ts->zEnd || tok_is_ws(*p) ){
			const unsigned char *e = z+5;
			int iLine = ts->iLine;
			if( e < ts->zEnd && tok_is_ws(*e) ){
				/* ONE trailing whitespace character joins the tag -- and a CRLF is
				 * one newline, not two characters: php's scanner eats `\r\n`
				 * whole, so `<?php\r\n` is a single T_OPEN_TAG there and was an
				 * open tag plus a stray T_WHITESPACE("\n") here (every CRLF file's
				 * token stream, and php_strip_whitespace's answer with it). */
				int bCrLf = *e == '\r' && e+1 < ts->zEnd && e[1] == '\n';
				if( bCrLf || tok_at_nl(e,ts->zEnd) ){ ts->iLine++; }
				if( bCrLf ){
					e++;
				}
				e++;
			}
			tok_tok(ts,T_OPEN_TAG,(const char *)z,(int)(e-z),iLine);
			ts->z = e;
			return 1;
		}
	}
	if( z+1 < ts->zEnd && z[0]=='<' && z[1]=='?' && tok_short_tags(ts) ){
		/* short_open_tag (php's default): a bare `<?` -- and `<?phpX`, php's
		 * degenerate case -- is T_OPEN_TAG by itself, no whitespace joining it */
		tok_tok(ts,T_OPEN_TAG,"<?",2,ts->iLine);
		ts->z = z+2;
		return 1;
	}
	return 0;
}

/* The scanning driver: alternate inline-HTML and PHP modes over the source. */
/* The remainder after php's three post-halt tokens, as one T_INLINE_HTML. */
static void tok_halt_cut(tok_state *ts){
	const unsigned char *z = ts->zCut;
	ts->zCut = 0;
	ts->nHaltNeed = 0;
	if( z < ts->zEnd ){
		tok_tok(ts,T_INLINE_HTML,(const char *)z,(int)(ts->zEnd - z),ts->iCutLine);
	}
	ts->z = ts->zEnd;
	ts->bStop = 1;
}
static void tok_run(tok_state *ts){
	ts->zStart = ts->z;
	while( ts->z < ts->zEnd && !ts->bOOM && !ts->bStop ){
		/* Inline HTML until the next open tag. */
		const unsigned char *zHtml = ts->z;
		int iHtmlLine = ts->iLine;
		while( ts->z < ts->zEnd ){
			if( ts->z[0]=='<' && ts->z+1 < ts->zEnd && ts->z[1]=='?' ){
				/* <?php and <?= always; a bare <? when short_open_tag is on */
				const unsigned char *s = ts->z;
				int bTag = tok_short_tags(ts);
				if( s+2 < ts->zEnd && s[2]=='=' ){ bTag = 1; }
				else if( s+4 <= ts->zEnd && tok_lower(s[2])=='p' && tok_lower(s[3])=='h'
					&& s+5 <= ts->zEnd && tok_lower(s[4])=='p'
					&& (s+5 >= ts->zEnd || tok_is_ws(s[5])) ){ bTag = 1; }
				if( bTag ){ break; }
			}
			if( tok_at_nl(ts->z,ts->zEnd) ){ ts->iLine++; }
			ts->z++;
		}
		if( ts->z > zHtml ){
			tok_tok(ts,T_INLINE_HTML,(const char *)zHtml,(int)(ts->z-zHtml),iHtmlLine);
		}
		if( ts->zCut ){ tok_halt_cut(ts); break; }
		if( ts->z >= ts->zEnd ){ break; }
		if( !tok_open_tag(ts) ){
			/* Not actually a tag (shouldn't happen given the check above). */
			if( tok_at_nl(ts->z,ts->zEnd) ){ ts->iLine++; }
			ts->z++;
			continue;
		}
		/* PHP mode until a close tag or EOF. */
		ts->bProp = 0;
		ts->bArrow = 0;
		while( ts->z < ts->zEnd && !ts->bOOM ){
			int eff = tok_lex_one(ts);
			if( ts->zCut ){ tok_halt_cut(ts); break; }
			if( eff < 0 ){ break; }
		}
	}
}

/*
 * array token_get_all(string $source [, int $flags = 0 ])
 */
static int PH7_builtin_token_get_all(ph7_context *pCtx,int nArg,ph7_value **apArg){
	tok_state ts;
	const char *zSrc;
	int nSrc = 0;
	if( nArg < 1 ){
		return PH7_VmThrowException(pCtx,"ArgumentCountError",
			"token_get_all() expects at least 1 argument, %d given",nArg);
	}
	zSrc = ph7_value_to_string(apArg[0],&nSrc);
	SyZero(&ts,sizeof(ts));
	ts.pCtx  = pCtx;
	ts.pArray = ph7_context_new_array(pCtx);
	ts.pS    = ph7_context_new_scalar(pCtx);
	ts.pId   = ph7_context_new_scalar(pCtx);
	ts.pText = ph7_context_new_scalar(pCtx);
	ts.pLine = ph7_context_new_scalar(pCtx);
	if( ts.pArray==0 || ts.pS==0 || ts.pId==0 || ts.pText==0 || ts.pLine==0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	ts.z    = (const unsigned char *)zSrc;
	ts.zEnd = ts.z + (nSrc > 0 ? (sxu32)nSrc : 0);
	ts.iLine = 1;
	if( nArg > 1 && (ph7_value_to_int(apArg[1]) & TOK_TOKEN_PARSE) ){
		/* php parses first and hands back nothing for code that does not parse */
		sxi32 rcParse = PH7_VmParseCheck(pCtx,zSrc,nSrc > 0 ? (sxu32)nSrc : 0);
		if( rcParse != PH7_OK ){
			return rcParse;
		}
		ts.bParse = 1;
	}
	tok_run(&ts);
	if( ts.bOOM ){
		return PH7_ContextMemoryError(pCtx);
	}
	ph7_result_value(pCtx,ts.pArray);
	return PH7_OK;
}

/*
 * string php_strip_whitespace(string $filename)
 *   The source of $filename with its comments and whitespace stripped.
 *
 * Composer's classmap generator is built on it -- `PhpFileParser` refuses to run
 * without it and reports the absence as `disabled by the disable_functions
 * directive` -- so `composer dump-autoload` stopped here. php implements it as
 * `zend_strip` over its own scanner; PHL runs the tokenizer token_get_all() already
 * uses, with tok_strip() as the sink.
 *
 * The file is opened through the stream layer, so a userland wrapper serves it and
 * a failure is php's own `php_strip_whitespace(<path>): Failed to open stream: …`
 * naming this function. A leading `#!` line is dropped before scanning, as php's
 * open_file_for_scanning does.
 */
static int PH7_builtin_php_strip_whitespace(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const ph7_io_stream *pStream;
	const char *zFile;
	void *pHandle;
	SyBlob sSrc,sOut;
	tok_state ts;
	int iCapture;
	int nLen = 0;
	if( nArg < 1 ){
		return PH7_VmThrowException(pCtx,"ArgumentCountError",
			"php_strip_whitespace() expects exactly 1 argument, %d given",nArg);
	}
	zFile = ph7_value_to_string(apArg[0],&nLen);
	if( PH7_VfsEmptyPathRefused(pCtx,nLen) ){
		return PH7_OK;
	}
	pStream = PH7_VfsStreamDeviceOrFile(pCtx,&zFile,nLen);
	if( pStream == 0 ){
		VfsThrowNoDeviceWarning(pCtx,zFile,FALSE);
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	{
		/* php opens this one the way `include` does, and that opener refuses a
		 * DIRECTORY -- with the same sentence a missing path gets. The plain
		 * files wrapper is the only one that has directories to refuse. */
		const ph7_vfs *pVfs = pCtx->pVm->pEngine->pVfs;
		if( pStream == pCtx->pVm->pDefStream && pVfs && pVfs->xIsdir
		 && pVfs->xIsdir(zFile) == PH7_OK ){
			int nAsked = 0;
			const char *zAsked = ph7_value_to_string(apArg[0],&nAsked);
			PH7_VmThrowWarningFmt(pCtx->pVm,
				"%s(%.*s): Failed to open stream: No such file or directory",
				ph7_function_name(pCtx),nAsked,zAsked);
			ph7_result_string(pCtx,"",0);
			return PH7_OK;
		}
	}
	/* The include opener: the include_path, and allow_url_include. php's own
	 * output buffer is already started (iCapture): what the open and the read
	 * print -- a userland wrapper's echo, its warnings -- leads the answer. */
	if( PH7_VmObRefuseCapture(pCtx) ){
		return PH7_ABORT;
	}
	iCapture = PH7_VmObCaptureBegin(pCtx->pVm);
	pCtx->pVm->bOpenForInclude = 1;
	pHandle = PH7_StreamOpenHandle(pCtx->pVm,pStream,zFile,PH7_IO_OPEN_RDONLY,TRUE,0,FALSE,0,
		ph7_function_name(pCtx));
	if( pHandle == 0 ){
		VfsThrowOpenWarning(pCtx,zFile);
		PH7_VmObCaptureEnd(pCtx->pVm,iCapture,0);
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	SyBlobInit(&sSrc,&pCtx->pVm->sAllocator);
	PH7_StreamReadForInclude(pHandle,pStream,&sSrc);
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	PH7_VmObCaptureEnd(pCtx->pVm,iCapture,&sOut);
	/* ...and the file is closed after the answer is taken */
	PH7_StreamCloseHandle(pStream,pHandle);
	{
		const unsigned char *zIn = (const unsigned char *)SyBlobData(&sSrc);
		sxu32 nIn = SyBlobLength(&sSrc);
		if( nIn >= 2 && zIn[0] == '#' && zIn[1] == '!' ){
			/* php's scanner eats the shebang line before the first token. */
			sxu32 i = 2;
			while( i < nIn && zIn[i] != '\n' ){
				i++;
			}
			if( i < nIn ){
				i++;
			}
			zIn += i;
			nIn -= i;
		}
		SyZero(&ts,sizeof(ts));
		ts.pCtx = pCtx;
		ts.pStrip = &sOut;
		ts.z = zIn;
		ts.zEnd = zIn + nIn;
		ts.iLine = 1;
		tok_run(&ts);
	}
	if( ts.bOOM ){
		SyBlobRelease(&sSrc);
		SyBlobRelease(&sOut);
		return PH7_ContextMemoryError(pCtx);
	}
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sSrc);
	SyBlobRelease(&sOut);
	return PH7_OK;
}
/*
 * php's zend_highlight over zIn, into pOut: the `<pre><code>` frame, the token
 * spans (tok_highlight) and the closing tags. FALSE on a memory failure.
 */
static int TokHighlight(ph7_context *pCtx,const unsigned char *zIn,sxu32 nIn,SyBlob *pOut)
{
	static const char * const azIni[5] = {
		"highlight.html","highlight.comment","highlight.default","highlight.string","highlight.keyword"
	};
	SyBlob aColor[5];
	tok_state ts;
	int i;
	SyZero(&ts,sizeof(ts));
	for( i = 0 ; i < 5 ; ++i ){
		SyBlobInit(&aColor[i],&pCtx->pVm->sAllocator);
		PH7_VmIniGetStr(pCtx->pVm,azIni[i],&aColor[i]);
		SyBlobNullAppend(&aColor[i]);
		ts.azHl[i] = (const char *)SyBlobData(&aColor[i]);
	}
	SyBlobFormat(pOut,"<pre><code style=\"color: %s\">",ts.azHl[TOK_HL_HTML]);
	ts.pCtx = pCtx;
	ts.pHl = pOut;
	ts.iHlLast = TOK_HL_HTML;
	ts.z = zIn;
	ts.zEnd = zIn + nIn;
	ts.iLine = 1;
	tok_run(&ts);
	if( tok_hl_differ(ts.azHl[ts.iHlLast],ts.azHl[TOK_HL_HTML]) ){
		SyBlobAppend(pOut,"</span>",sizeof("</span>")-1);
	}
	SyBlobAppend(pOut,"</code></pre>",sizeof("</code></pre>")-1);
	for( i = 0 ; i < 5 ; ++i ){
		SyBlobRelease(&aColor[i]);
	}
	return !ts.bOOM;
}
/*
 * Echo the highlighted source, or answer it when $return asks.
 */
static int TokHighlightResult(ph7_context *pCtx,const unsigned char *zIn,sxu32 nIn,int bReturn)
{
	SyBlob sOut;
	if( bReturn && PH7_VmObRefuseCapture(pCtx) ){
		/* (php starts its default buffer to collect the answer) */
		return PH7_ABORT;
	}
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	if( !TokHighlight(pCtx,zIn,nIn,&sOut) ){
		SyBlobRelease(&sOut);
		return PH7_ContextMemoryError(pCtx);
	}
	if( bReturn ){
		ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	}else{
		ph7_context_output(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
		ph7_result_bool(pCtx,1);
	}
	SyBlobRelease(&sOut);
	return PH7_OK;
}
/*
 * string|bool highlight_string(string $string, bool $return = false)
 */
static int PH7_builtin_highlight_string(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zIn;
	int nIn = 0;
	if( nArg < 1 ){
		return PH7_VmThrowException(pCtx,"ArgumentCountError",
			"highlight_string() expects at least 1 argument, %d given",nArg);
	}
	zIn = ph7_value_to_string(apArg[0],&nIn);
	return TokHighlightResult(pCtx,(const unsigned char *)zIn,(sxu32)nIn,
		nArg > 1 && ph7_value_to_bool(apArg[1]));
}
/*
 * A source highlighted into pOut. A plain FILE's shebang line is skipped first
 * (bShebang), as the compiler skips it; a string handed to highlight_string()
 * keeps its own, and so does a phar entry webPhar() highlights -- the phar://
 * stream hands php the bytes as they are. FALSE on a memory failure.
 */
PH7_PRIVATE int PH7_HighlightFileText(ph7_context *pCtx,const unsigned char *zIn,sxu32 nIn,int bShebang,SyBlob *pOut)
{
	if( bShebang && nIn >= 2 && zIn[0] == '#' && zIn[1] == '!' ){
		sxu32 i = 2;
		while( i < nIn && zIn[i] != '\n' ){
			i++;
		}
		if( i < nIn ){
			i++;
		}
		zIn += i;
		nIn -= i;
	}
	return TokHighlight(pCtx,zIn,nIn,pOut);
}
/* ...and written to the output. */
PH7_PRIVATE int PH7_HighlightFileOut(ph7_context *pCtx,const unsigned char *zIn,sxu32 nIn,int bShebang)
{
	SyBlob sOut;
	int bOk;
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	bOk = PH7_HighlightFileText(pCtx,zIn,nIn,bShebang,&sOut);
	if( bOk ){
		ph7_context_output(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	}
	SyBlobRelease(&sOut);
	return bOk;
}
/*
 * string|bool highlight_file(string $filename, bool $return = false), and
 * show_source(), its alias. The file is opened the way php_strip_whitespace()
 * opens one; a failure is php's two warnings -- the stream's own sentence and
 * `Failed opening '<path>' for highlighting` -- and false.
 */
static int PH7_builtin_highlight_file(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const ph7_io_stream *pStream;
	const char *zFile,*zAsked;
	int nLen = 0,nAsked = 0;
	void *pHandle = 0;
	SyBlob sSrc;
	int bReturn,iCapture;
	int rc;
	if( nArg < 1 ){
		return PH7_VmThrowException(pCtx,"ArgumentCountError",
			"%s() expects at least 1 argument, %d given",ph7_function_name(pCtx),nArg);
	}
	zAsked = ph7_value_to_string(apArg[0],&nAsked);
	zFile = zAsked;
	nLen = nAsked;
	if( PH7_VfsEmptyPathRefused(pCtx,nLen) ){
		return PH7_OK;
	}
	if( PH7_VfsBasedirRefused(pCtx,zAsked) ){
		/* php asks open_basedir about the name as written, whatever wrapper owns it */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pStream = PH7_VfsStreamDeviceOrFile(pCtx,&zFile,nLen);
	/* Asked to RETURN it, php starts its own output buffer before the file is
	 * opened: a userland wrapper's echo, the warnings of the open and the read and
	 * of the close all land in the answer -- or reach the output in order, when
	 * the open fails and the buffer is flushed. */
	bReturn = nArg > 1 && ph7_value_to_bool(apArg[1]);
	if( bReturn && PH7_VmObRefuseCapture(pCtx) ){
		return PH7_ABORT;
	}
	iCapture = bReturn ? PH7_VmObCaptureBegin(pCtx->pVm) : -1;
	if( pStream != 0 ){
		const ph7_vfs *pVfs = pCtx->pVm->pEngine->pVfs;
		if( pStream == pCtx->pVm->pDefStream && pVfs && pVfs->xIsdir
		 && pVfs->xIsdir(zFile) == PH7_OK ){
			/* the include opener's refusal of a directory: a missing path's words */
			PH7_VmThrowWarningFmt(pCtx->pVm,
				"%s(%.*s): Failed to open stream: No such file or directory",
				ph7_function_name(pCtx),nAsked,zAsked);
		}else{
			pCtx->pVm->bOpenForInclude = 1;
			pHandle = PH7_StreamOpenHandle(pCtx->pVm,pStream,zFile,PH7_IO_OPEN_RDONLY,TRUE,0,FALSE,0,
				ph7_function_name(pCtx));
			if( pHandle == 0 ){
				VfsThrowOpenWarning(pCtx,zFile);
			}
		}
	}else{
		VfsThrowNoDeviceWarning(pCtx,zFile,FALSE);
	}
	if( pHandle == 0 ){
		PH7_VmThrowWarningFmt(pCtx->pVm,"%s(): Failed opening '%.*s' for highlighting",
			ph7_function_name(pCtx),nAsked,zAsked);
		PH7_VmObCaptureEnd(pCtx->pVm,iCapture,0);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	SyBlobInit(&sSrc,&pCtx->pVm->sAllocator);
	PH7_StreamReadForInclude(pHandle,pStream,&sSrc);
	/* php closes the file only once the highlighted text is out, so what the
	 * close prints follows it -- inside the answer, when one is returned. */
	if( bReturn ){
		SyBlob sOut;
		SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
		PH7_VmObCaptureEnd(pCtx->pVm,iCapture,&sOut);
		rc = PH7_HighlightFileText(pCtx,(const unsigned char *)SyBlobData(&sSrc),SyBlobLength(&sSrc),TRUE,&sOut);
		iCapture = PH7_VmObCaptureBegin(pCtx->pVm);
		PH7_StreamCloseHandle(pStream,pHandle);
		PH7_VmObCaptureEnd(pCtx->pVm,iCapture,&sOut);
		if( rc ){
			ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
		}
		SyBlobRelease(&sOut);
	}else{
		rc = PH7_HighlightFileOut(pCtx,(const unsigned char *)SyBlobData(&sSrc),SyBlobLength(&sSrc),TRUE);
		PH7_StreamCloseHandle(pStream,pHandle);
		if( rc ){
			ph7_result_bool(pCtx,1);
		}
	}
	SyBlobRelease(&sSrc);
	return rc ? PH7_OK : PH7_ContextMemoryError(pCtx);
}
/*
 * string token_name(int $id)
 */
static int PH7_builtin_token_name(ph7_context *pCtx,int nArg,ph7_value **apArg){
	int iId;
	const char *zName;
	if( nArg < 1 ){
		return PH7_VmThrowException(pCtx,"ArgumentCountError",
			"token_name() expects exactly 1 argument, %d given",nArg);
	}
	iId = ph7_value_to_int(apArg[0]);
	zName = TokConstName(iId);
	if( zName == 0 ){
		ph7_result_string(pCtx,"UNKNOWN",(int)sizeof("UNKNOWN")-1);
	}else{
		ph7_result_string(pCtx,zName,-1/*SyStrlen*/);
	}
	return PH7_OK;
}

/*
 * ---------------------------------------------------------------------------
 * The PhpToken class, declared and bodied in C.
 *
 * php's is NOT final and `tokenize()` returns `static[]` -- subclassing is the
 * documented way to attach behaviour to a token stream, and the embedded PHP
 * declared it `final`, which made `class MyToken extends PhpToken` a fatal here
 * and works in php. Its CONSTRUCTOR is what php marks final instead, which is
 * why php can (and does) skip it: `tokenize()` builds each instance and writes
 * the four slots directly, so a subclass's own declared properties keep their
 * defaults.
 *
 * The four properties are php's typed-and-UNINITIALIZED shape
 * (`public int $id;` -- no default at all), so a read before construction is
 * php's "must not be accessed before initialization" Error, and the four
 * methods that need a slot say so with php's own text rather than reading a
 * zero.
 * ---------------------------------------------------------------------------
 */
/* php's php_token_get_id / php_token_get_text: the slot, or the Error php
 * raises for an object that was never constructed. */
static ph7_value * TokSlot(ph7_context *pCtx,const char *zName,sxi32 *pRc)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	ph7_value *pVal = pThis ? PH7_NativeAttr(pThis,zName) : 0;
	*pRc = PH7_OK;
	if( pVal == 0 || PH7_NativeAttrIsUninit(pThis,zName) ){
		*pRc = PH7_VmThrowException(pCtx,"Error",
			"Typed property PhpToken::$%s must not be accessed before initialization",zName);
		return 0;
	}
	return pVal;
}
/* PhpToken::__construct(int $id, string $text, int $line = -1, int $pos = -1) */
static int vm_builtin_PhpToken_construct(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	const char *zText;
	int nText = 0;
	if( pThis == 0 || nArg < 2 ){
		return PH7_OK;
	}
	zText = ph7_value_to_string(apArg[1],&nText);
	PH7_NativeSetAttrInt(pVm,pThis,"id",ph7_value_to_int64(apArg[0]));
	PH7_NativeSetAttrStr(pVm,pThis,"text",zText,nText);
	PH7_NativeSetAttrInt(pVm,pThis,"line",nArg > 2 ? ph7_value_to_int64(apArg[2]) : -1);
	PH7_NativeSetAttrInt(pVm,pThis,"pos",nArg > 3 ? ph7_value_to_int64(apArg[3]) : -1);
	return PH7_OK;
}
/*
 * PhpToken::tokenize(string $code, int $flags = 0): static[]
 *
 * The scanner token_get_all() drives, told to emit INSTANCES of the CALLED
 * class -- php's own `token_class` branch, and the reason the position and the
 * line are the scanner's own rather than a running total recomputed in PHP.
 */
static int vm_builtin_PhpToken_tokenize(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class *pClass = PH7_ContextCalledClass(pCtx);
	tok_state ts;
	const char *zSrc;
	int nSrc = 0;
	if( pClass == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	if( pClass->iFlags & PH7_CLASS_ABSTRACT ){
		/* php checks the construction precondition ONCE, before scanning. */
		return PH7_VmThrowException(pCtx,"Error","Cannot instantiate abstract class %z",
			&pClass->sDisp);
	}
	zSrc = nArg > 0 ? ph7_value_to_string(apArg[0],&nSrc) : "";
	SyZero(&ts,sizeof(ts));
	ts.pCtx = pCtx;
	ts.pArray = ph7_context_new_array(pCtx);
	ts.pS    = ph7_context_new_scalar(pCtx);
	ts.pId   = ph7_context_new_scalar(pCtx);
	ts.pText = ph7_context_new_scalar(pCtx);
	ts.pLine = ph7_context_new_scalar(pCtx);
	if( ts.pArray == 0 || ts.pS == 0 || ts.pId == 0 || ts.pText == 0 || ts.pLine == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	ts.pTokClass = pClass;
	ts.z    = (const unsigned char *)zSrc;
	ts.zEnd = ts.z + (nSrc > 0 ? (sxu32)nSrc : 0);
	ts.iLine = 1;
	if( nArg > 1 && (ph7_value_to_int(apArg[1]) & TOK_TOKEN_PARSE) ){
		/* php parses first and hands back nothing for code that does not parse */
		sxi32 rcParse = PH7_VmParseCheck(pCtx,zSrc,nSrc > 0 ? (sxu32)nSrc : 0);
		if( rcParse != PH7_OK ){
			return rcParse;
		}
		ts.bParse = 1;
	}
	tok_run(&ts);
	if( ts.pExc ){
		return PH7_VmThrowInstance(pCtx,ts.pExc);
	}
	if( ts.bOOM ){
		return PH7_ContextMemoryError(pCtx);
	}
	ph7_result_value(pCtx,ts.pArray);
	return PH7_OK;
}
/* One arm of is(): an int matches the id, a string matches the text. */
static int TokMatch(ph7_context *pCtx,ph7_value *pKind,int *pbYes,sxi32 *pRc)
{
	ph7_value *pSlot;
	*pbYes = 0;
	*pRc = PH7_OK;
	if( pKind->iFlags & MEMOBJ_INT ){
		pSlot = TokSlot(pCtx,"id",pRc);
		if( pSlot == 0 ){
			return 0;
		}
		*pbYes = ph7_value_to_int64(pSlot) == pKind->x.iVal;
		return 1;
	}
	if( pKind->iFlags & MEMOBJ_STRING ){
		int nText = 0,nKind = 0;
		const char *zKind = ph7_value_to_string(pKind,&nKind);
		const char *zText;
		pSlot = TokSlot(pCtx,"text",pRc);
		if( pSlot == 0 ){
			return 0;
		}
		zText = ph7_value_to_string(pSlot,&nText);
		*pbYes = nText == nKind && (nText < 1 || SyMemcmp(zText,zKind,(sxu32)nText) == 0);
		return 1;
	}
	return -1;   /* neither: the caller words php's TypeError */
}
/*
 * PhpToken::is(int|string|array $kind): bool
 *
 * php screens the argument ITSELF (the parameter is untyped, so the shared ZPP
 * cannot), and words two different refusals: one for the argument, one for an
 * ELEMENT of an array argument. The embedded PHP screened neither and answered
 * false for a float, a null and a bad element alike.
 */
static int vm_builtin_PhpToken_is(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_value *pKind = nArg > 0 ? apArg[0] : 0;
	int bYes = 0;
	sxi32 rc;
	if( pKind == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( pKind->iFlags & MEMOBJ_HASHMAP ){
		ph7_hashmap *pMap = (ph7_hashmap *)pKind->x.pOther;
		ph7_hashmap_node *pNode;
		sxu32 n;
		/* Insertion order is pFirst then the pPrev chain (rule 12), walked
		 * directly rather than through the shared loop cursor -- this is the
		 * CALLER's array and php's iteration does not move its pointer. */
		for( n = 0, pNode = PH7_HashmapFirst(pMap) ; pNode && n < pMap->nEntry ;
			 ++n, pNode = pNode->pPrev ){
			ph7_value sVal;
			int iRc;
			PH7_MemObjInit(pCtx->pVm,&sVal);
			PH7_HashmapExtractNodeValue(pNode,&sVal,FALSE);
			iRc = TokMatch(pCtx,&sVal,&bYes,&rc);
			if( iRc < 0 ){
				char zGiven[64];
				sxi32 rcT = PH7_VmThrowException(pCtx,"TypeError",
					"PhpToken::is(): Argument #1 ($kind) must only have elements of type "
					"string|int, %s given",VmValueGivenName(&sVal,zGiven,sizeof(zGiven)));
				PH7_MemObjRelease(&sVal);
				return rcT;
			}
			PH7_MemObjRelease(&sVal);
			if( iRc == 0 ){
				return rc;
			}
			if( bYes ){
				ph7_result_bool(pCtx,1);
				return PH7_OK;
			}
		}
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	{
		char zGiven[64];
		int iRc = TokMatch(pCtx,pKind,&bYes,&rc);
		if( iRc < 0 ){
			return PH7_VmThrowException(pCtx,"TypeError",
				"PhpToken::is(): Argument #1 ($kind) must be of type string|int|array, %s given",
				VmValueGivenName(pKind,zGiven,sizeof(zGiven)));
		}
		if( iRc == 0 ){
			return rc;
		}
	}
	ph7_result_bool(pCtx,bYes);
	return PH7_OK;
}
/* PhpToken::isIgnorable(): bool — php's four "not part of the program" ids. */
static int vm_builtin_PhpToken_isIgnorable(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	sxi32 rc;
	ph7_value *pSlot = TokSlot(pCtx,"id",&rc);
	sxi64 iId;
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	if( pSlot == 0 ){
		return rc;
	}
	iId = ph7_value_to_int64(pSlot);
	ph7_result_bool(pCtx,iId == T_WHITESPACE || iId == T_COMMENT
		|| iId == T_DOC_COMMENT || iId == T_OPEN_TAG);
	return PH7_OK;
}
/* PhpToken::getTokenName(): ?string — the CHARACTER for a single-byte token,
 * the T_* name for a known id, and null for anything else. */
static int vm_builtin_PhpToken_getTokenName(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	sxi32 rc;
	ph7_value *pSlot = TokSlot(pCtx,"id",&rc);
	const char *zName;
	sxi64 iId;
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	if( pSlot == 0 ){
		return rc;
	}
	iId = ph7_value_to_int64(pSlot);
	if( iId < 256 ){
		char c = (char)iId;
		ph7_result_string(pCtx,&c,1);
		return PH7_OK;
	}
	zName = TokConstName((int)iId);
	if( zName == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	ph7_result_string(pCtx,zName,-1/*SyStrlen*/);
	return PH7_OK;
}
static int vm_builtin_PhpToken_toString(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	sxi32 rc;
	ph7_value *pSlot = TokSlot(pCtx,"text",&rc);
	const char *zText;
	int nText = 0;
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	if( pSlot == 0 ){
		return rc;
	}
	zText = ph7_value_to_string(pSlot,&nText);
	ph7_result_string(pCtx,zText,nText);
	return PH7_OK;
}
/*
 * The declaration. Method ORDER is tokenizer.stub.php's — tokenize() first,
 * then the final constructor — and the four properties are declared with NO
 * default, which is what makes them php's uninitialized typed slots.
 */
static sxi32 VmInstallPhpToken(ph7_vm *pVm)
{
	static const PH7_NativePropDef aTokProp[] = {
		{ "id",   PH7_MOD_PUBLIC, { 0, 0, PH7_NATIVE_VAL_NONE, 0, 0, 0.0 }, "int" },
		{ "text", PH7_MOD_PUBLIC, { 0, 0, PH7_NATIVE_VAL_NONE, 0, 0, 0.0 }, "string" },
		{ "line", PH7_MOD_PUBLIC, { 0, 0, PH7_NATIVE_VAL_NONE, 0, 0, 0.0 }, "int" },
		{ "pos",  PH7_MOD_PUBLIC, { 0, 0, PH7_NATIVE_VAL_NONE, 0, 0, 0.0 }, "int" },
	};
	static const PH7_NativeMethodDef aTokMethod[] = {
		{ "tokenize",     PH7_MOD_PUBLIC|PH7_MOD_STATIC, "string $code, int $flags = 0", "array",
		  vm_builtin_PhpToken_tokenize },
		{ "__construct",  PH7_MOD_PUBLIC|PH7_MOD_FINAL,
		  "int $id, string $text, int $line = -1, int $pos = -1", 0,
		  vm_builtin_PhpToken_construct },
		{ "is",           PH7_MOD_PUBLIC, "$kind", "bool", vm_builtin_PhpToken_is },
		{ "isIgnorable",  PH7_MOD_PUBLIC, "", "bool", vm_builtin_PhpToken_isIgnorable },
		{ "getTokenName", PH7_MOD_PUBLIC, "", "?string", vm_builtin_PhpToken_getTokenName },
		{ "__toString",   PH7_MOD_PUBLIC, "", "string", vm_builtin_PhpToken_toString },
	};
	static const PH7_NativeClassSpec aSpec[] = {
		{ "PhpToken", 0, "Stringable", 0,
		  aTokMethod, SX_ARRAYSIZE(aTokMethod), 0, 0,
		  aTokProp, SX_ARRAYSIZE(aTokProp), 0, 0, 0 },
	};
	return PH7_InstallNativeClasses(&(*pVm),aSpec,SX_ARRAYSIZE(aSpec));
}

PH7_PRIVATE sxi32 PH7_VmInstallTokenizer(ph7_vm *pVm){
	ph7_create_function(&(*pVm),"token_get_all",PH7_builtin_token_get_all,0);
	ph7_create_function(&(*pVm),"php_strip_whitespace",PH7_builtin_php_strip_whitespace,0);
	ph7_create_function(&(*pVm),"highlight_string",PH7_builtin_highlight_string,0);
	ph7_create_function(&(*pVm),"highlight_file",PH7_builtin_highlight_file,0);
	ph7_create_function(&(*pVm),"show_source",PH7_builtin_highlight_file,0);
	ph7_create_function(&(*pVm),"token_name",PH7_builtin_token_name,0);
	return VmInstallPhpToken(&(*pVm));
}

#else /* PH7_DISABLE_BUILTIN_FUNC */

/* Tiny build: no tokenizer builtins/class (the whole builtin layer is off). */
PH7_PRIVATE sxi32 PH7_VmInstallTokenizer(ph7_vm *pVm){ (void)pVm; return SXRET_OK; }

#endif /* PH7_DISABLE_BUILTIN_FUNC */
