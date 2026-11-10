/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
/*
 * This file implement an efficient hand-coded,thread-safe and full-reentrant
 * lexical analyzer/Tokenizer for the PH7 engine.
 */
/*
 * php's LABEL byte class, the one rule behind every identifier the engine reads —
 * a variable name, a function/class name, a keyword, a constant, and the name half
 * of "$name" inside a double-quoted string (compile_literal.c mirrors it):
 *
 *     label       [a-zA-Z_\x80-\xff][a-zA-Z0-9_\x80-\xff]*
 *
 * Every byte >= 0x80 is a label byte, which is what makes a UTF-8 name work without
 * decoding it. PH7's scanners required a UTF-8 LEAD byte (>= 0xc0) and then walked
 * the continuation bytes, so the 0x80-0xbf half of php's class was missing: `$\x80ab`
 * was a PHL parse error where php accepts it, and `"$\x80ab"` printed as literal text
 * where php read the variable. Malformed-source-only (0x80-0xbf never LEADS a valid
 * UTF-8 sequence), but it is the same class php applies everywhere.
 */
#define LEX_LABEL_START(c) \
	( (unsigned char)(c) >= 0x80 || SyisAlpha(c) || (c) == '_' )
#define LEX_LABEL_BYTE(c) \
	( (unsigned char)(c) >= 0x80 || SyisAlphaNum(c) || (c) == '_' )
/* php's line end is `\n`, `\r\n` or a lone `\r`: TRUE at the byte that ends a
 * line, which for a `\r\n` is its `\n` alone */
#define LEX_LINE_END(z,zEnd) \
	( (z)[0] == '\n' || ((z)[0] == '\r' && (&(z)[1] >= (zEnd) || (z)[1] != '\n')) )
/* Forward declaration */
static sxu32 KeywordCode(const char *z, int n);
static sxu32 KeywordCodeCI(const char *zRaw, int n);
static sxi32 LexExtractHeredoc(SyStream *pStream,SyToken *pToken);
/*
 * php's cast is a SCANNER pattern, not three tokens the parser puts back together:
 *
 *   "(" [ \t]* ("int"|"integer"|"bool"|"boolean"|"float"|"double"|"real"
 *              |"string"|"binary"|"array"|"object"|"unset"|"void") [ \t]* ")"
 *
 * Three facts follow from that, and PHL -- which used to MERGE `(`, a keyword and
 * `)` after the fact -- had none of them. The name is matched as TEXT, so `double`
 * and `binary` are casts (php's two aliases this engine had no keyword for, so
 * `(double)$x` was `syntax error, unexpected variable`), while neither word is
 * reserved anywhere else (`function double() {}` still compiles). Only TABS AND
 * SPACES may sit inside, so a newline or a comment between the parentheses is NOT
 * a cast in php -- `(\nint\n) $b` is a parenthesised constant followed by a stray
 * variable -- where the merge accepted any separation at all. And the match runs
 * wherever the three bytes meet, so `strlen(int)` is php's stray `(int)` token
 * rather than a call passing a constant.
 *
 * Answers the CANONICAL spelling php reports the token by -- both aliases of a
 * pair report the primary name -- or 0 when this is an ordinary parenthesis.
 * `*pbAlias` says whether the source spelled one of the four NON-CANONICAL names
 * php 8.5 deprecates, which the canonical text on its own can no longer tell.
 */
static const char * LexCastToken(const unsigned char *zIn,const unsigned char *zEnd,
	const unsigned char **pzNext,int *pbAlias)
{
	static const struct { const char *zName; int nName; const char *zCanon; int bAlias; } aCast[] = {
		{ "int",     3, "(int)",    0 }, { "integer", 7, "(int)",    1 },
		{ "bool",    4, "(bool)",   0 }, { "boolean", 7, "(bool)",   1 },
		{ "float",   5, "(float)",  0 }, { "double",  6, "(float)",  1 },
		{ "string",  6, "(string)", 0 }, { "binary",  6, "(string)", 1 },
		{ "array",   5, "(array)",  0 }, { "object",  6, "(object)", 0 },
		{ "unset",   5, "(unset)",  0 }, { "real",    4, "(real)",   0 },
		{ "void",    4, "(void)",   0 }
	};
	const unsigned char *z = zIn,*zName;
	sxu32 nName;
	sxu32 i;
	while( z < zEnd && (z[0] == ' ' || z[0] == '\t') ){
		z++;
	}
	zName = z;
	while( z < zEnd && z[0] < 0x80 && SyisAlpha(z[0]) ){
		z++;
	}
	nName = (sxu32)(z - zName);
	while( z < zEnd && (z[0] == ' ' || z[0] == '\t') ){
		z++;
	}
	if( nName < 1 || z >= zEnd || z[0] != ')' ){
		return 0;
	}
	for( i = 0 ; i < SX_ARRAYSIZE(aCast) ; ++i ){
		if( nName == (sxu32)aCast[i].nName
		 && SyStrnicmp((const char *)zName,aCast[i].zName,nName) == 0 ){
			*pzNext = &z[1];
			*pbAlias = aCast[i].bAlias;
			return aCast[i].zCanon;
		}
	}
	return 0;
}
/* Does an exponent follow the `e`/`E` at the cursor -- a digit, or a sign and a
 * digit? php's scanner reads `1e` as the integer 1 and the name `e`. */
static int LexExponentFollows(SyStream *pStream)
{
	const unsigned char *z = &pStream->zText[1];
	if( z < pStream->zEnd && (z[0] == '+' || z[0] == '-') ){
		z++;
	}
	return z < pStream->zEnd && z[0] < 0xc0 && SyisDigit(z[0]);
}
/*
 * Tokenize a raw PHP input.
 * Get a single low-level token from the input file. Update the stream pointer so that
 * it points to the first character beyond the extracted token.
 */
/*
 * Is the text at the cursor a NAME by its place alone: a variable's, right after
 * a `$` (`$b"x` is `$b` and a quote), or a property's after `->` or `?->`, where
 * php's scanner reads a label whatever follows it? Then a `b` before a quote is
 * no binary-string prefix.
 */
static int LexAfterNamePrefix(SyStream *pStream)
{
	SyToken *pPrev = pStream->pSet ? (SyToken *)SySetPeek(pStream->pSet) : 0;
	if( pPrev == 0 ){
		return 0;
	}
	if( (pPrev->nType & PH7_TK_DOLLAR)
	 && (const unsigned char *)&pPrev->sData.zString[pPrev->sData.nByte] == pStream->zText ){
		return 1;
	}
	return (pPrev->sData.nByte == 2 && SyMemcmp(pPrev->sData.zString,"->",2) == 0)
	    || (pPrev->sData.nByte == 3 && SyMemcmp(pPrev->sData.zString,"?->",3) == 0);
}
/* Whether the previous token is `->` or `?->`: php's scanner then looks for a
 * property name, and a `#` there opens a line comment, `#[` included. */
/* Is the `clone` just read followed by `( ... )` -- php 8.5's first-class callable
 * syntax for the clone() function -- blanks allowed between the tokens? */
static int LexCloneIsCallable(SyStream *pStream)
{
	const unsigned char *z = pStream->zText, *zEnd = pStream->zEnd;
	while( z < zEnd && (z[0] == ' ' || z[0] == '\t' || z[0] == '\n' || z[0] == '\r') ){ z++; }
	if( z >= zEnd || z[0] != '(' ){ return 0; }
	z++;
	while( z < zEnd && (z[0] == ' ' || z[0] == '\t' || z[0] == '\n' || z[0] == '\r') ){ z++; }
	if( zEnd - z < 3 || z[0] != '.' || z[1] != '.' || z[2] != '.' ){ return 0; }
	z += 3;
	while( z < zEnd && (z[0] == ' ' || z[0] == '\t' || z[0] == '\n' || z[0] == '\r') ){ z++; }
	return z < zEnd && z[0] == ')';
}
/*
 * An attribute group whose balanced scan ran out of input, walked again by php's
 * own grammar for it: `#[` (name [ "(" arguments ")" ] ) separated by commas, an
 * optional trailing comma, then `]`. php's parser stops at the first token that
 * grammar cannot take, so the group ends THERE and the rest of the file is code
 * again (the scan before ate it all and named the end of the file).
 *
 * Answers where the group stops: just past a `]` the walk found (*piCut 0), at the
 * token that broke it (*piCut PH7_ATTR_CUT_WANT_CLOSE when the group could have
 * closed there, PH7_ATTR_CUT_WANT_NAME when only a name could stand), or at the
 * end of the input with the group sound so far (PH7_ATTR_CUT_AT_END) or inside an
 * argument list (PH7_ATTR_CUT_IN_ARGS: the expression parser's to judge).
 */
static const unsigned char * LexAttrGroupWalk(const unsigned char *z,const unsigned char *zEnd,int *piCut)
{
	int iState = 0;   /* 0 a first name, 1 a name after a comma, 2 after a name, 3 after its arguments */
	for(;;){
		/* whitespace and comments */
		for(;;){
			if( z < zEnd && (z[0] == ' ' || z[0] == '\t' || z[0] == '\n' || z[0] == '\r'
			 || z[0] == '\v' || z[0] == '\f') ){
				z++;
			}else if( z < zEnd && ((z[0] == '#' && !(&z[1] < zEnd && z[1] == '['))
			 || (z[0] == '/' && &z[1] < zEnd && z[1] == '/')) ){
				while( z < zEnd && z[0] != '\n' && z[0] != '\r' ){
					z++;
				}
			}else if( z < zEnd && z[0] == '/' && &z[1] < zEnd && z[1] == '*' ){
				z += 2;
				while( z < zEnd && !(z[0] == '*' && &z[1] < zEnd && z[1] == '/') ){
					z++;
				}
				z = z < zEnd ? &z[2] : zEnd;
			}else{
				break;
			}
		}
		if( z >= zEnd ){
			*piCut = PH7_ATTR_CUT_AT_END;
			return zEnd;
		}
		if( iState < 2 ){
			const unsigned char *zName = z;
			if( z[0] == ']' ){
				*piCut = 0;   /* `#[]` and a trailing comma: the group's own refusals */
				return &z[1];
			}
			for(;;){
				if( z < zEnd && z[0] == '\\' ){
					if( !(&z[1] < zEnd && LEX_LABEL_START(z[1])) ){
						break;   /* `A\]`, `#[\ ...`: the separator is the token */
					}
					z++;
				}
				if( z < zEnd && LEX_LABEL_START(z[0]) ){
					while( z < zEnd && LEX_LABEL_BYTE(z[0]) ){
						z++;
					}
					if( z < zEnd && z[0] == '\\' && &z[1] < zEnd && LEX_LABEL_START(z[1]) ){
						continue;
					}
				}
				break;
			}
			if( z == zName ){
				*piCut = iState == 0 ? PH7_ATTR_CUT_WANT_NAME : PH7_ATTR_CUT_WANT_CLOSE;
				return z;
			}
			if( z < zEnd && z[0] == '\\' ){
				*piCut = PH7_ATTR_CUT_WANT_CLOSE;
				return z;
			}
			iState = 2;
			continue;
		}
		if( z[0] == '(' && iState == 2 ){
			sxu32 nDepth = 1;
			z++;
			while( nDepth > 0 ){
				if( z >= zEnd ){
					*piCut = PH7_ATTR_CUT_IN_ARGS;
					return zEnd;
				}
				if( z[0] == '(' ){
					nDepth++;
				}else if( z[0] == ')' ){
					nDepth--;
				}else if( z[0] == '\'' || z[0] == '"' ){
					unsigned char q = z[0];
					z++;
					while( z < zEnd && z[0] != q ){
						z += (z[0] == '\\' && &z[1] < zEnd) ? 2 : 1;
					}
				}else if( (z[0] == '#' && !(&z[1] < zEnd && z[1] == '['))
				 || (z[0] == '/' && &z[1] < zEnd && z[1] == '/') ){
					while( &z[1] < zEnd && z[1] != '\n' && z[1] != '\r' ){
						z++;
					}
				}else if( z[0] == '/' && &z[1] < zEnd && z[1] == '*' ){
					z += 2;
					while( z < zEnd && !(z[0] == '*' && &z[1] < zEnd && z[1] == '/') ){
						z++;
					}
				}
				if( z < zEnd ){
					z++;
				}
			}
			iState = 3;
			continue;
		}
		if( z[0] == ',' ){
			iState = 1;
			z++;
			continue;
		}
		if( z[0] == ']' ){
			*piCut = 0;
			return &z[1];
		}
		*piCut = PH7_ATTR_CUT_WANT_CLOSE;
		return z;
	}
}
static int LexAfterMemberArrow(SyStream *pStream)
{
	SyToken *pPrev = pStream->pSet ? (SyToken *)SySetPeek(pStream->pSet) : 0;
	return pPrev != 0
	    && ( (pPrev->sData.nByte == 2 && SyMemcmp(pPrev->sData.zString,"->",2) == 0)
	      || (pPrev->sData.nByte == 3 && SyMemcmp(pPrev->sData.zString,"?->",3) == 0) );
}
static sxi32 TokenizePHP(SyStream *pStream,SyToken *pToken,void *pUserData,void *pCtxData)
{
	SyString *pStr;
	sxi32 rc;
	/* Ignore leading white spaces -- php's four (its WHITESPACE rule): a vertical
	 * tab or a form feed is no space to php's scanner but a bad character, which
	 * the parser then names (C's isspace() took both). */
	while( pStream->zText < pStream->zEnd
	 && (pStream->zText[0] == ' ' || pStream->zText[0] == '\t'
	  || pStream->zText[0] == '\n' || pStream->zText[0] == '\r') ){
		/* Advance the stream cursor */
		if( LEX_LINE_END(pStream->zText,pStream->zEnd) ){
			/* Update line counter */
			pStream->nLine++;
		}
		pStream->zText++;
	}
	if( pStream->zText >= pStream->zEnd ){
		/* End of input reached */
		return SXERR_EOF;
	}
	/* Record token starting position and line */
	pToken->nLine = pStream->nLine;
	pToken->pUserData = 0;
	pStr = &pToken->sData;
	SyStringInitFromBuf(pStr,pStream->zText,0);
	/* php's BINARY-STRING PREFIX. A lone `b`/`B` welded to a quote or to `<<<` is
	 * not an identifier: php's scanner takes it as part of the string token, and
	 * since php has ONE string type it marks nothing at runtime -- which is exactly
	 * why it survives in real source (`b'foo'` is `'foo'`). PHL lexed the letter as
	 * a label, so every such literal was `syntax error, unexpected
	 * single-quoted string`. The prefix is ADJACENT only: `b <<<'S'` and `bb'foo'`
	 * are an identifier followed by a string, in php as here. */
	if( (pStream->zText[0] == 'b' || pStream->zText[0] == 'B')
	 && !LexAfterNamePrefix(pStream)
	 && &pStream->zText[1] < pStream->zEnd
	 && ( pStream->zText[1] == '\'' || pStream->zText[1] == '"'
	   || ( pStream->zText[1] == '<' && &pStream->zText[3] < pStream->zEnd
	     && pStream->zText[2] == '<' && pStream->zText[3] == '<' ) ) ){
		pStream->zText++;                       /* the prefix is not part of the VALUE */
		SyStringInitFromBuf(pStr,pStream->zText,0);
	}
	if( LEX_LABEL_START(pStream->zText[0]) ){
		const unsigned char *zIn;
		sxu32 nKeyword;
		/* Isolate the LABEL. php's class is a flat byte set — [a-zA-Z_\x80-\xff] then
		 * [a-zA-Z0-9_\x80-\xff]* — so no UTF-8 decoding is involved: a multibyte name
		 * is consumed because every one of its bytes is >= 0x80. (This replaces the
		 * xPP lead-byte-plus-continuations dance, which required a lead >= 0xc0 and so
		 * stopped one byte class short of php's own rule; see LEX_LABEL_START.) */
		zIn = &pStream->zText[1];
		while( zIn < pStream->zEnd && LEX_LABEL_BYTE(zIn[0]) ){
			zIn++;
		}
		pStream->zText = zIn;
		/* Record token length */
		pStr->nByte = (sxu32)((const char *)pStream->zText-pStr->zString);
		nKeyword = KeywordCodeCI(pStr->zString,(int)pStr->nByte);
		if( nKeyword == PH7_TKWRD_CLONE && LexCloneIsCallable(pStream) ){
			/* php 8.5's `clone(...)`: the first-class callable of the clone()
			 * function, a NAME here and not the operator */
			nKeyword = PH7_TK_ID;
		}
		if( nKeyword != PH7_TK_ID ){
			if( nKeyword &
				(PH7_TKWRD_NEW|PH7_TKWRD_CLONE|PH7_TKWRD_AND|PH7_TKWRD_XOR|PH7_TKWRD_OR|PH7_TKWRD_INSTANCEOF) ){
					/* Alpha stream operators [i.e: new,clone,and,instanceof,or,xor],save the operator instance for later processing */
					pToken->pUserData = (void *)PH7_ExprExtractOperator(pStr,0);
					/* Mark as an operator */
					pToken->nType = PH7_TK_ID|PH7_TK_OP;
			}else{
				/* We are dealing with a keyword [i.e: while,foreach,class...],save the keyword ID */
				pToken->nType = PH7_TK_KEYWORD;
				pToken->pUserData = SX_INT_TO_PTR(nKeyword);
			}
		}else{
			/* A simple identifier */
			pToken->nType = PH7_TK_ID;
		}
	}else{
		sxi32 c;
		/* Non-alpha stream */
		if( pStream->zText[0] == '#' && &pStream->zText[1] < pStream->zEnd && pStream->zText[1] == '['
		 && !LexAfterMemberArrow(pStream) ){
			sxu32 nDepth = 1;
			sxu32 nGroupLine = pStream->nLine;
			int iCut = 0;
			/* PHP 8 attribute group '#[ ... ]': skip the whole balanced group as
			 * trivia (attributes are not stored yet). Brackets inside string
			 * literals and comments must not affect the depth count. An
			 * unterminated group is silently consumed up to EOF, consistent
			 * with unterminated block comments below.
			 */
			const unsigned char *zGroupStart;
			pStream->zText += 2;
			zGroupStart = pStream->zText;
			while( pStream->zText < pStream->zEnd && nDepth > 0 ){
				sxi32 d = pStream->zText[0];
				if( d == '[' ){
					nDepth++;
				}else if( d == ']' ){
					nDepth--;
				}else if( d == '\'' || d == '"' ){
					/* String literal: scan for the matching unescaped quote */
					pStream->zText++;
					while( pStream->zText < pStream->zEnd ){
						if( pStream->zText[0] == '\\' && &pStream->zText[1] < pStream->zEnd ){
							if( LEX_LINE_END(&pStream->zText[1],pStream->zEnd) ){
								pStream->nLine++;
							}
							pStream->zText += 2;
							continue;
						}
						if( pStream->zText[0] == d ){
							break;
						}
						if( LEX_LINE_END(pStream->zText,pStream->zEnd) ){
							pStream->nLine++;
						}
						pStream->zText++;
					}
					if( pStream->zText >= pStream->zEnd ){
						break; /* Unterminated string literal */
					}
					/* Fall through: consume the closing quote below */
				}else if( d == '#' && &pStream->zText[1] < pStream->zEnd && pStream->zText[1] == '[' ){
					/* An attribute nested in an argument (`#[A(#[B] static function () {})]`)
					 * opens a group of its own, no comment */
					nDepth++;
					pStream->zText += 2;
					continue;
				}else if( d == '#' || (d == '/' && &pStream->zText[1] < pStream->zEnd && pStream->zText[1] == '/') ){
					/* Inline comment inside the group */
					while( pStream->zText < pStream->zEnd && pStream->zText[0] != '\n' && pStream->zText[0] != '\r' ){
						pStream->zText++;
					}
					continue; /* Let the outer loop count the newline */
				}else if( d == '/' && &pStream->zText[1] < pStream->zEnd && pStream->zText[1] == '*' ){
					/* Block comment inside the group */
					pStream->zText += 2;
					while( pStream->zText < pStream->zEnd ){
						if( pStream->zText[0] == '*' && &pStream->zText[1] < pStream->zEnd && pStream->zText[1] == '/' ){
							pStream->zText += 2;
							break;
						}
						if( LEX_LINE_END(pStream->zText,pStream->zEnd) ){
							pStream->nLine++;
						}
						pStream->zText++;
					}
					continue;
				}else if( LEX_LINE_END(pStream->zText,pStream->zEnd) ){
					pStream->nLine++;
				}
				pStream->zText++;
			}
			if( nDepth > 0 ){
				/* The input ran out first: the group ends where php's grammar for it
				 * does, and what follows is lexed again (LexAttrGroupWalk). */
				const unsigned char *zStop = LexAttrGroupWalk(zGroupStart,pStream->zEnd,&iCut);
				if( zStop ){
					const unsigned char *zL;
					pStream->nLine = nGroupLine;
					for( zL = zGroupStart ; zL < zStop ; zL++ ){
						if( LEX_LINE_END(zL,pStream->zEnd) ){
							pStream->nLine++;
						}
					}
					pStream->zText = zStop;
					if( iCut == 0 ){
						nDepth = 0;   /* closed by the `]` the walk found */
					}
				}else{
					iCut = 0;
				}
			}
			if( pUserData && pStream->pSet ){
				/* Record the group's inner span (between #[ and its balanced ])
				 * in the trivia sidecar, keyed like doc-comments. */
				ph7_trivia sTrivia;
				const unsigned char *zGroupEnd = pStream->zText;
				if( nDepth == 0 && zGroupEnd > zGroupStart ){
					zGroupEnd--; /* Exclude the closing ']' */
				}
				sTrivia.iCut = (sxu8)iCut;
				sTrivia.nTokIdx = SySetUsed(pStream->pSet);
				sTrivia.iKind = PH7_TRIVIA_ATTR;
				SyStringInitFromBuf(&sTrivia.sText,(const char *)zGroupStart,(sxu32)(zGroupEnd - zGroupStart));
				sTrivia.nLine = pToken->nLine;
				SySetPut((SySet *)pUserData,(const void *)&sTrivia);
			}
			/* Tell the upper-layer to ignore this token */
			return SXERR_CONTINUE;
		}else if( pStream->zText[0] == '#' ||
			( pStream->zText[0] == '/' &&  &pStream->zText[1] < pStream->zEnd && pStream->zText[1] == '/') ){
				pStream->zText++;
				/* Inline comments, to the line end */
				while( pStream->zText < pStream->zEnd && pStream->zText[0] != '\n' && pStream->zText[0] != '\r' ){
					pStream->zText++;
				}
				/* Tell the upper-layer to ignore this token */
				return SXERR_CONTINUE;
		}else if( pStream->zText[0] == '/' && &pStream->zText[1] < pStream->zEnd && pStream->zText[1] == '*' ){
			/* A doc-comment starts with slash-star-star followed by more
			 * content (slash-star-star-slash is the empty comment, not a
			 * docblock). Its full span, delimiters included, goes to the
			 * trivia sidecar when the caller supplied one — keyed by the
			 * index the NEXT real token receives — and never enters the
			 * token stream. */
			const unsigned char *zDocStart = pStream->zText;
			/* php's scanner: slash-star-star followed by {WHITESPACE} -- the second
			 * star must be followed by a space, tab or line break, or the comment is a
			 * plain one Reflection never reports (three stars, or a star then `x`). */
			int bDoc = ( &pStream->zText[3] < pStream->zEnd && pStream->zText[2] == '*'
			 && ( pStream->zText[3] == ' ' || pStream->zText[3] == '\t'
			   || pStream->zText[3] == '\n' || pStream->zText[3] == '\r' ) );
			pStream->zText += 2;
			/* Block comment */
			while( pStream->zText < pStream->zEnd ){
				if( pStream->zText[0] == '*' ){
					if( &pStream->zText[1] >= pStream->zEnd || pStream->zText[1] == '/'  ){
						break;
					}
				}
				if( LEX_LINE_END(pStream->zText,pStream->zEnd) ){
					pStream->nLine++;
				}
				pStream->zText++;
			}
			if( pStream->zText >= pStream->zEnd
			 || !(pStream->zText[0] == '*' && &pStream->zText[1] < pStream->zEnd
			   && pStream->zText[1] == '/') ){
				/* The comment never closed before the end of the input. php refuses
				 * the file (`Unterminated comment starting line N`) where this
				 * swallowed the rest of it in silence; hand the compile phase a
				 * token to report it with. */
				pToken->nType = PH7_TK_OTHER|PH7_TK_UNTERM;
				SyStringInitFromBuf(&pToken->sData,"/*",sizeof("/*")-1);
				pStream->zText = pStream->zEnd;
				return SXRET_OK;
			}
			pStream->zText += 2;
			if( bDoc && pUserData && pStream->pSet ){
				ph7_trivia sTrivia;
				const unsigned char *zDocEnd = pStream->zText;
				if( zDocEnd > pStream->zEnd ){
					zDocEnd = pStream->zEnd; /* Unterminated comment at EOF */
				}
				sTrivia.nTokIdx = SySetUsed(pStream->pSet);
				sTrivia.iKind = PH7_TRIVIA_DOC;
				sTrivia.iCut = 0;
				SyStringInitFromBuf(&sTrivia.sText,(const char *)zDocStart,(sxu32)(zDocEnd - zDocStart));
				sTrivia.nLine = pToken->nLine;
				SySetPut((SySet *)pUserData,(const void *)&sTrivia);
			}
			/* Tell the upper-layer to ignore this token */
			return SXERR_CONTINUE;
		}else if( SyisDigit(pStream->zText[0]) ){
			pStream->zText++;
			/* PHP 7.4: handle underscore separator immediately following the first digit.
			 * Check pStream->zText < pStream->zEnd BEFORE forming pStream->zText + 1 so
			 * we never compute a pointer past one-past-end. */
			if( pStream->zText < pStream->zEnd
				&& pStream->zText[0] == '_'
				&& pStream->zText + 1 < pStream->zEnd
				&& pStream->zText[1] < 0xc0
				&& SyisDigit(pStream->zText[1]) ){
				pStream->zText++; /* swallow underscore between two digits */
			}
			/* Decimal digit stream (PHP 7.4: underscore separator allowed between two digits) */
			while( pStream->zText < pStream->zEnd && pStream->zText[0] < 0xc0 && SyisDigit(pStream->zText[0]) ){
				pStream->zText++;
				if( pStream->zText < pStream->zEnd
					&& pStream->zText[0] == '_'
					&& pStream->zText + 1 < pStream->zEnd
					&& pStream->zText[1] < 0xc0
					&& SyisDigit(pStream->zText[1]) ){
					pStream->zText++; /* swallow underscore between two digits */
				}
			}
			/* Mark the token as integer until we encounter a real number */
			pToken->nType = PH7_TK_INTEGER;
			if( pStream->zText < pStream->zEnd ){
				c = pStream->zText[0];
				if( c == '.' ){
					/* Real number (PHP 7.4: underscore separator allowed between two digits) */
					pStream->zText++;
					while( pStream->zText < pStream->zEnd && pStream->zText[0] < 0xc0 && SyisDigit(pStream->zText[0]) ){
						pStream->zText++;
						if( pStream->zText < pStream->zEnd
							&& pStream->zText[0] == '_'
							&& pStream->zText + 1 < pStream->zEnd
							&& pStream->zText[1] < 0xc0
							&& SyisDigit(pStream->zText[1]) ){
							pStream->zText++;
						}
					}
					if( pStream->zText < pStream->zEnd ){
						c = pStream->zText[0];
						if( (c=='e' || c=='E') && LexExponentFollows(pStream) ){
							pStream->zText++;
							if( pStream->zText < pStream->zEnd ){
								c = pStream->zText[0];
								if( (c =='+' || c=='-') && &pStream->zText[1] < pStream->zEnd  &&
									pStream->zText[1] < 0xc0 && SyisDigit(pStream->zText[1]) ){
										pStream->zText++;
								}
								while( pStream->zText < pStream->zEnd && pStream->zText[0] < 0xc0 && SyisDigit(pStream->zText[0]) ){
									pStream->zText++;
									if( pStream->zText < pStream->zEnd
										&& pStream->zText[0] == '_'
										&& pStream->zText + 1 < pStream->zEnd
										&& pStream->zText[1] < 0xc0
										&& SyisDigit(pStream->zText[1]) ){
										pStream->zText++;
									}
								}
							}
						}
					}
					pToken->nType = PH7_TK_REAL;
				}else if( (c=='e' || c=='E') && LexExponentFollows(pStream) ){
					SXUNUSED(pUserData); /* Prevent compiler warning */
					SXUNUSED(pCtxData);
					pStream->zText++;
					if( pStream->zText < pStream->zEnd ){
						c = pStream->zText[0];
						if( (c =='+' || c=='-') && &pStream->zText[1] < pStream->zEnd  &&
							pStream->zText[1] < 0xc0 && SyisDigit(pStream->zText[1]) ){
								pStream->zText++;
						}
						while( pStream->zText < pStream->zEnd && pStream->zText[0] < 0xc0 && SyisDigit(pStream->zText[0]) ){
							pStream->zText++;
							if( pStream->zText < pStream->zEnd
								&& pStream->zText[0] == '_'
								&& pStream->zText + 1 < pStream->zEnd
								&& pStream->zText[1] < 0xc0
								&& SyisDigit(pStream->zText[1]) ){
								pStream->zText++;
							}
						}
					}
					pToken->nType = PH7_TK_REAL;
				/* php only reads a base prefix when the literal so far is exactly "0"
				 * AND at least one valid digit follows it. Otherwise the '0' stands
				 * alone as an integer and the letter begins an IDENTIFIER, which is
				 * why php reports `0xG` as `unexpected identifier "xG"` while PHL,
				 * consuming the prefix unconditionally, reported just "G". The same
				 * gap silently ACCEPTED `0x`/`0b`/`0o` as int(0), and read `1x5` as
				 * a hex literal, both of which php rejects outright. */
				}else if( (c == 'x' || c == 'X')
					&& pStream->zText == &((const unsigned char *)pStr->zString)[1] && pStr->zString[0] == 0x30
					&& &pStream->zText[1] < pStream->zEnd
					&& pStream->zText[1] < 0xc0 && SyisHex(pStream->zText[1]) ){
					/* Hex digit stream (PHP 7.4: underscore separator allowed between two digits) */
					pStream->zText++;
					while( pStream->zText < pStream->zEnd && pStream->zText[0] < 0xc0 && SyisHex(pStream->zText[0]) ){
						pStream->zText++;
						if( pStream->zText < pStream->zEnd
							&& pStream->zText[0] == '_'
							&& pStream->zText + 1 < pStream->zEnd
							&& pStream->zText[1] < 0xc0
							&& SyisHex(pStream->zText[1]) ){
							pStream->zText++;
						}
					}
				}else if( (c == 'b' || c == 'B')
					&& pStream->zText == &((const unsigned char *)pStr->zString)[1] && pStr->zString[0] == 0x30
					&& &pStream->zText[1] < pStream->zEnd
					&& (pStream->zText[1] == '0' || pStream->zText[1] == '1') ){
					/* Binary digit stream (PHP 7.4: underscore separator allowed between two digits) */
					pStream->zText++;
					while( pStream->zText < pStream->zEnd && (pStream->zText[0] == '0' || pStream->zText[0] == '1') ){
						pStream->zText++;
						if( pStream->zText < pStream->zEnd
							&& pStream->zText[0] == '_'
							&& pStream->zText + 1 < pStream->zEnd
							&& (pStream->zText[1] == '0' || pStream->zText[1] == '1') ){
							pStream->zText++;
						}
					}
				}else if( (c == 'o' || c == 'O')
					&& pStream->zText == &((const unsigned char *)pStr->zString)[1] && pStr->zString[0] == 0x30
					&& &pStream->zText[1] < pStream->zEnd
					&& pStream->zText[1] >= '0' && pStream->zText[1] <= '7' ){
					/* PHP 8.1 explicit octal 0o/0O (underscore separator allowed between two digits) */
					pStream->zText++;
					while( pStream->zText < pStream->zEnd && pStream->zText[0] >= '0' && pStream->zText[0] <= '7' ){
						pStream->zText++;
						if( pStream->zText < pStream->zEnd
							&& pStream->zText[0] == '_'
							&& pStream->zText + 1 < pStream->zEnd
							&& pStream->zText[1] >= '0' && pStream->zText[1] <= '7' ){
							pStream->zText++;
						}
					}
				}
			}
			/* A MISPLACED PHP 7.4 separator needs nothing here: it is where php's
			 * scanner stops the number and starts a LABEL, so `1_` is the integer
			 * 1 followed by the identifier `_` and `0x_1f` the integer 0 followed
			 * by `x_1f` -- which is the identifier php's parse error names. This
			 * used to ABSORB the run into the numeric token and re-report it from
			 * the compile phase; that named the same thing until a leading-dot
			 * float could follow it, at which point `1_.5` complained about the
			 * `.5` two tokens later where php complains about the `_`. */
			/* Record token length */
			pStr->nByte = (sxu32)((const char *)pStream->zText-pStr->zString);
			if( pToken->nType == PH7_TK_INTEGER && pStr->nByte > 1 && pStr->zString[0] == '0'
			 && (SyisDigit(pStr->zString[1]) || pStr->zString[1] == '_') ){
				/* `08`, `0778`: a leading 0 makes the literal octal, and php's scanner
				 * refuses an 8 or a 9 in one ("Invalid numeric literal") -- marked
				 * here, refused where the parse reaches it */
				sxu32 n;
				for( n = 1 ; n < pStr->nByte ; n++ ){
					if( pStr->zString[n] == '8' || pStr->zString[n] == '9' ){
						pToken->nType |= PH7_TK_UNTERM;
						break;
					}
				}
			}
			return SXRET_OK;
		}else if( pStream->zText[0] == '.' && &pStream->zText[1] < pStream->zEnd
			&& pStream->zText[1] < 0xc0 && SyisDigit(pStream->zText[1]) ){
			/* php's DNUM has a leading-dot form -- `({LNUM}?"."{LNUM})` -- so `.5`
			 * is a float literal and not the concatenation operator followed by a 5.
			 * The scanner takes it UNCONDITIONALLY, wherever the dot stands: php
			 * reads `"x".5` as a string followed by the float `.5` and reports a
			 * parse error for it, which is why a program that means concatenation
			 * has to write the space (`"x". 5`). PHL had no such token at all, so
			 * every `.5` in real source -- an ordinary way to write a fraction --
			 * was `syntax error, unexpected token ";"`. */
			pStream->zText++; /* Jump the dot */
			while( pStream->zText < pStream->zEnd && pStream->zText[0] < 0xc0
				&& SyisDigit(pStream->zText[0]) ){
				pStream->zText++;
				if( pStream->zText < pStream->zEnd
					&& pStream->zText[0] == '_'
					&& pStream->zText + 1 < pStream->zEnd
					&& pStream->zText[1] < 0xc0
					&& SyisDigit(pStream->zText[1]) ){
					pStream->zText++; /* swallow underscore between two digits */
				}
			}
			if( pStream->zText < pStream->zEnd
			 && (pStream->zText[0] == 'e' || pStream->zText[0] == 'E') ){
				/* An EXPONENT_DNUM built on this DNUM. The sign is taken only when a
				 * digit follows it, exactly as the two runs above do, so `.5e+` is
				 * the float `.5` followed by an identifier rather than a bad float. */
				const unsigned char *zRewind = pStream->zText;
				pStream->zText++;
				if( pStream->zText < pStream->zEnd
				 && (pStream->zText[0] == '+' || pStream->zText[0] == '-')
				 && &pStream->zText[1] < pStream->zEnd
				 && pStream->zText[1] < 0xc0 && SyisDigit(pStream->zText[1]) ){
					pStream->zText++;
				}
				if( pStream->zText < pStream->zEnd && pStream->zText[0] < 0xc0
				 && SyisDigit(pStream->zText[0]) ){
					while( pStream->zText < pStream->zEnd && pStream->zText[0] < 0xc0
						&& SyisDigit(pStream->zText[0]) ){
						pStream->zText++;
						if( pStream->zText < pStream->zEnd
							&& pStream->zText[0] == '_'
							&& pStream->zText + 1 < pStream->zEnd
							&& pStream->zText[1] < 0xc0
							&& SyisDigit(pStream->zText[1]) ){
							pStream->zText++; /* swallow underscore between two digits */
						}
					}
				}else{
					pStream->zText = zRewind;
				}
			}
			pToken->nType = PH7_TK_REAL;
			pStr->nByte = (sxu32)((const char *)pStream->zText-pStr->zString);
			return SXRET_OK;
		}
		c = pStream->zText[0];
		pStream->zText++; /* Advance the stream cursor */
		/* Assume we are dealing with an operator*/
		pToken->nType = PH7_TK_OP;
		switch(c){
		case '$': pToken->nType = PH7_TK_DOLLAR; break;
		case '{': pToken->nType = PH7_TK_OCB;    break;
		case '}': pToken->nType = PH7_TK_CCB;    break;
		case '(': {
			/* A type cast is recognised HERE, off the raw bytes, exactly as php's
			 * scanner does it (LexCastToken above). */
			const unsigned char *zNext = 0;
			int bAlias = 0;
			const char *zCanon = LexCastToken(pStream->zText,pStream->zEnd,&zNext,&bAlias);
			if( zCanon ){
				pStream->zText = zNext;
				SyStringInitFromBuf(&pToken->sData,zCanon,SyStrlen(zCanon));
				if( SyStrncmp(zCanon,"(void)",sizeof("(void)")-1) == 0 ){
					/* php 8.5's `(void)`, which converts nothing and is taken by the
					 * grammar only at the head of an expression STATEMENT. */
					pToken->nType = PH7_TK_VOID_CAST;
					pToken->pUserData = 0;
				}else{
					pToken->nType = PH7_TK_OP;
					if( bAlias ){
						/* php 8.5 deprecates the spelling, not the cast. Carry the fact to
						 * the chunk's pre-scan, which announces it the way php's scanner
						 * does -- ahead of the program, and ahead of a parse error further
						 * down the file. */
						pToken->nType |= PH7_TK_ALIAS_CAST;
					}
					pToken->pUserData = (void *)PH7_ExprExtractOperator(&pToken->sData,0);
				}
				return SXRET_OK;
			}
			pToken->nType = PH7_TK_LPAREN;
			break;
				  }
		case '[': pToken->nType |= PH7_TK_OSB;   break; /* Bitwise operation here,since the square bracket token '['
														 * is a potential operator [i.e: subscripting] */
		case ']': pToken->nType = PH7_TK_CSB;    break;
		case ')':
			pToken->nType = PH7_TK_RPAREN;
			break;
		case '\'':{
			/* Single quoted string */
			pStr->zString++;
			while( pStream->zText < pStream->zEnd ){
				if( pStream->zText[0] == '\''  ){
					if( pStream->zText[-1] != '\\' ){
						break;
					}else{
						const unsigned char *zPtr = &pStream->zText[-2];
						sxi32 i = 1;
						while( zPtr > pStream->zInput && zPtr[0] == '\\' ){
							zPtr--;
							i++;
						}
						if((i&1)==0){
							break;
						}
					}
				}
				if( LEX_LINE_END(pStream->zText,pStream->zEnd) ){
					pStream->nLine++;
				}
				pStream->zText++;
			}
			/* Record token length and type. Running into the END OF THE INPUT
			 * instead of the closing quote is marked: php refuses the file, where
			 * this consumed the rest of it and ran the program. */
			pStr->nByte = (sxu32)((const char *)pStream->zText-pStr->zString);
			pToken->nType = PH7_TK_SSTR;
			if( pStream->zText >= pStream->zEnd ){
				pToken->nType |= PH7_TK_UNTERM;
			}
			/* Jump the trailing single quote */
			pStream->zText++;
			return SXRET_OK;
				  }
		case '"':{
			sxi32 iNest;
			/* Double quoted string */
			pStr->zString++;
			while( pStream->zText < pStream->zEnd ){
				/* An escape is one unit: the `{` of `\{` never opens `{$`, and the
				 * `"` of `\"` never closes the string. */
				if( pStream->zText[0] == '\\' && &pStream->zText[1] < pStream->zEnd ){
					if( LEX_LINE_END(&pStream->zText[1],pStream->zEnd) ){
						pStream->nLine++;
					}
					pStream->zText += 2;
					continue;
				}
				if( pStream->zText[0] == '{' && &pStream->zText[1] < pStream->zEnd && pStream->zText[1] == '$'){
					iNest = 1;
					pStream->zText++;
					/* TICKET 1433-40: Hnadle braces'{}' in double quoted string where everything is allowed */
					while(pStream->zText < pStream->zEnd ){
						if( pStream->zText[0] == '{' ){
							iNest++;
						}else if (pStream->zText[0] == '}' ){
							iNest--;
							if( iNest <= 0 ){
								pStream->zText++;
								break;
							}
						}else if( LEX_LINE_END(pStream->zText,pStream->zEnd) ){
							pStream->nLine++;
						}
						pStream->zText++;
					}
					if( pStream->zText >= pStream->zEnd ){
						break;
					}
					continue;
				}
				if( pStream->zText[0] == '"' ){
					break;
				}
				if( LEX_LINE_END(pStream->zText,pStream->zEnd) ){
					pStream->nLine++;
				}
				pStream->zText++;
			}
			/* Record token length and type (see the single-quoted branch above for
			 * the unterminated mark). */
			pStr->nByte = (sxu32)((const char *)pStream->zText-pStr->zString);
			pToken->nType = PH7_TK_DSTR;
			if( pStream->zText >= pStream->zEnd ){
				pToken->nType |= PH7_TK_UNTERM;
			}
			/* Jump the trailing quote */
			pStream->zText++;
			return SXRET_OK;
				  }
		case '`':{
			/* Backtick quoted string */
			pStr->zString++;
			while( pStream->zText < pStream->zEnd ){
				if( pStream->zText[0] == '`' && pStream->zText[-1] != '\\' ){
					break;
				}
				if( LEX_LINE_END(pStream->zText,pStream->zEnd) ){
					pStream->nLine++;
				}
				pStream->zText++;
			}
			/* Record token length and type */
			pStr->nByte = (sxu32)((const char *)pStream->zText-pStr->zString);
			pToken->nType = PH7_TK_BSTR;
			/* Jump the trailing backtick */
			pStream->zText++;
			return SXRET_OK;
				  }
		case '\\':{
			/* php's scanner never hands its parser a `\` from INSIDE a name: `A\B`
			 * and `\A\B` are one token each (T_NAME_QUALIFIED, T_NAME_FULLY_QUALIFIED,
			 * matched as `{LABEL}("\\"{LABEL})+` so the backslash binds only to a
			 * label glued to it), and a `\` reaches the grammar on its own
			 * (T_NS_SEPARATOR) only when no label follows -- which the grammar
			 * takes in exactly one place, before the `{` of a group `use`. The name
			 * walkers here read a separator TOKEN between segments and none of them
			 * looked at the bytes around it, so `A\ B`, `A \ B`, `A \B` and a
			 * trailing `A\;` all compiled as the name `A\B`. The byte is classified
			 * once, here:
			 *  - glued to a label on its right: a name lexeme, PH7_TK_NSSEP, which
			 *    the walkers read as before;
			 *  - nothing glued on its right: php's bare separator, an ordinary
			 *    token no walker takes and the group-use door recognizes by text;
			 *  - a name HEAD (glued right, not left) straight after a plain
			 *    identifier or a variable's name: a fully-qualified name where php's
			 *    grammar has no room for a second name, which its parse error names
			 *    whole -- so the whole name becomes this one token, marked for the
			 *    noun. After a keyword (`echo \A`, `new \A`, `extends \A`) a name
			 *    may START, and `readonly`, an identifier to this lexer, is a
			 *    keyword there too (`public readonly \A $p`). */
			const unsigned char *zNext = pStream->zText;
			if( zNext >= pStream->zEnd || !LEX_LABEL_START(zNext[0]) ){
				pToken->nType = PH7_TK_OTHER;
				break;
			}
			pToken->nType = PH7_TK_NSSEP;
			if( (const unsigned char *)pStr->zString > pStream->zInput
			 && LEX_LABEL_BYTE(((const unsigned char *)pStr->zString)[-1]) ){
				/* a segment separator -- and the segment before it is a NAME
				 * whatever word it spells: php's `{LABEL}("\"{LABEL})+` takes a
				 * reserved one too, so `implements\A` and `echo\strlen` are names
				 * (`namespace\A` is the namespace-relative form, its own token) */
				SyToken *pPrev = (SyToken *)SySetPeek(pStream->pSet);
				if( pPrev && (pPrev->nType & (PH7_TK_KEYWORD|PH7_TK_OP))
				 && (const char *)&pPrev->sData.zString[pPrev->sData.nByte] == pStr->zString
				 && pPrev->sData.nByte > 0 && LEX_LABEL_START(((const unsigned char *)pPrev->sData.zString)[0])
				 && !( pPrev->sData.nByte == sizeof("namespace")-1
				    && SyStrnicmp(pPrev->sData.zString,"namespace",sizeof("namespace")-1) == 0 ) ){
					pPrev->nType = PH7_TK_ID;
					pPrev->pUserData = 0;
				}
				break;
			}
			{
				SyToken *pPrev = (SyToken *)SySetPeek(pStream->pSet);
				if( pPrev && (pPrev->nType & PH7_TK_ID) && (pPrev->nType & PH7_TK_OP) == 0
				 && !( pPrev->sData.nByte == sizeof("readonly")-1
					&& SyStrnicmp(pPrev->sData.zString,"readonly",sizeof("readonly")-1) == 0 ) ){
					/* Take php's whole token: "\\"{LABEL}("\\"{LABEL})* */
					for(;;){
						zNext++;
						while( zNext < pStream->zEnd && LEX_LABEL_BYTE(zNext[0]) ){
							zNext++;
						}
						if( &zNext[1] < pStream->zEnd && zNext[0] == '\\' && LEX_LABEL_START(zNext[1]) ){
							zNext++;
							continue;
						}
						break;
					}
					pStream->zText = zNext;
					pToken->nType = PH7_TK_OTHER|PH7_TK_FQNAME;
				}
			}
			break;
		}
		case ':':
			if( pStream->zText < pStream->zEnd && pStream->zText[0] == ':' ){
				/* Current operator: '::' */
				pStream->zText++;
			}else{
				pToken->nType = PH7_TK_COLON; /* Single colon */
			}
			break;
		case ',': pToken->nType |= PH7_TK_COMMA;  break; /* Comma is also an operator */
		case ';': pToken->nType = PH7_TK_SEMI;    break;
			/* Handle combined operators [i.e: +=,===,!=== ...] */
		case '=':
			pToken->nType |= PH7_TK_EQUAL;
			if( pStream->zText < pStream->zEnd ){
				if( pStream->zText[0] == '=' ){
					pToken->nType &= ~PH7_TK_EQUAL;
					/* Current operator: == */
					pStream->zText++;
					if( pStream->zText < pStream->zEnd && pStream->zText[0] == '=' ){
						/* Current operator: === */
						pStream->zText++;
					}
				}else if( pStream->zText[0] == '>' ){
					/* Array operator: => */
					pToken->nType = PH7_TK_ARRAY_OP;
					pStream->zText++;
				}else{
					/* TICKET 1433-0010: Reference operator '=&' */
					const unsigned char *zCur = pStream->zText;
					sxu32 nLine = 0;
					while( zCur < pStream->zEnd && zCur[0] < 0xc0 && SyisSpace(zCur[0]) ){
						if( LEX_LINE_END(zCur,pStream->zEnd) ){
							nLine++;
						}
						zCur++;
					}
					if( zCur < pStream->zEnd && zCur[0] == '&'
					 && !(&zCur[1] < pStream->zEnd && zCur[1] == '&') ){
						/* Current operator: =& (php's scanner takes `&&` whole first:
						 * `= &&` is `=` then the `&&` it names) */
						pToken->nType &= ~PH7_TK_EQUAL;
						SyStringInitFromBuf(pStr,"=&",sizeof("=&")-1);
						/* Update token stream */
						pStream->zText = &zCur[1];
						pStream->nLine += nLine;
					}
				}
			}
			break;
		case '!':
			if( pStream->zText < pStream->zEnd && pStream->zText[0] == '=' ){
				/* Current operator: != */
				pStream->zText++;
				if( pStream->zText < pStream->zEnd && pStream->zText[0] == '=' ){
					/* Current operator: !== */
					pStream->zText++;
				}
			}
			break;
		case '&':
			pToken->nType |= PH7_TK_AMPER;
			if( pStream->zText < pStream->zEnd ){
				if( pStream->zText[0] == '&' ){
					pToken->nType &= ~PH7_TK_AMPER;
					/* Current operator: && */
					pStream->zText++;
				}else if( pStream->zText[0] == '=' ){
					pToken->nType &= ~PH7_TK_AMPER;
					/* Current operator: &= */
					pStream->zText++;
				}
			}
			break;
		case '|':
			if( pStream->zText < pStream->zEnd ){
				if( pStream->zText[0] == '|' ){
					/* Current operator: || */
					pStream->zText++;
				}else if( pStream->zText[0] == '=' ){
					/* Current operator: |= */
					pStream->zText++;
				}else if( pStream->zText[0] == '>' ){
					/* Current operator: |> (PHP 8.5 pipe) */
					pStream->zText++;
				}
			}
			break;
		case '+':
			if( pStream->zText < pStream->zEnd ){
				if( pStream->zText[0] == '+' ){
					/* Current operator: ++ */
					pStream->zText++;
				}else if( pStream->zText[0] == '=' ){
					/* Current operator: += */
					pStream->zText++;
				}
			}
			break;
		case '-':
			if( pStream->zText < pStream->zEnd ){
				if( pStream->zText[0] == '-' ){
					/* Current operator: -- */
					pStream->zText++;
				}else if( pStream->zText[0] == '=' ){
					/* Current operator: -= */
					pStream->zText++;
				}else if( pStream->zText[0] == '>' ){
					/* Current operator: -> */
					pStream->zText++;
				}
			}
			break;
		case '*':
			if( pStream->zText < pStream->zEnd ){
				if( pStream->zText[0] == '*' ){
					/* Current operator: ** or **= */
					pStream->zText++;
					if( pStream->zText < pStream->zEnd && pStream->zText[0] == '=' ){
						/* Current operator: **= */
						pStream->zText++;
					}
				}else if( pStream->zText[0] == '=' ){
					/* Current operator: *= */
					pStream->zText++;
				}
			}
			break;
		case '/':
			if( pStream->zText < pStream->zEnd && pStream->zText[0] == '=' ){
				/* Current operator: /= */
				pStream->zText++;
			}
			break;
		case '%':
			if( pStream->zText < pStream->zEnd && pStream->zText[0] == '=' ){
				/* Current operator: %= */
				pStream->zText++;
			}
			break;
		case '^':
			if( pStream->zText < pStream->zEnd && pStream->zText[0] == '=' ){
				/* Current operator: ^= */
				pStream->zText++;
			}
			break;
		case '.':
			if( pStream->zText + 1 < pStream->zEnd && pStream->zText[0] == '.' && pStream->zText[1] == '.' ){
				/* Ellipsis: ... */
				pStream->zText += 2;
				pToken->nType = PH7_TK_ELLIPSIS;
			}else if( pStream->zText < pStream->zEnd && pStream->zText[0] == '=' ){
				/* Current operator: .= */
				pStream->zText++;
			}
			break;
		case '<':
			if( pStream->zText < pStream->zEnd ){
				if( pStream->zText[0] == '<' ){
					/* Current operator: << */
					pStream->zText++;
					if( pStream->zText < pStream->zEnd ){
						if( pStream->zText[0] == '=' ){
							/* Current operator: <<= */
							pStream->zText++;
						}else if( pStream->zText[0] == '<' ){
							/* Current Token: <<<  */
							pStream->zText++;
							/* This may be the beginning of a Heredoc/Nowdoc string,try to delimit it */
							rc = LexExtractHeredoc(&(*pStream),&(*pToken));
							if( rc == SXRET_OK ){
								/* Here/Now doc successfuly extracted */
								return SXRET_OK;
							}
							/* No heredoc starts here: php's scanner reads `<<` and then a
							 * `<` of its own */
							pStream->zText--;
						}
					}
				}else if( pStream->zText[0] == '>' ){
					/* Current operator: <> */
					pStream->zText++;
				}else if( pStream->zText[0] == '=' ){
					/* Current operator: <= or <=> */
					pStream->zText++;
					if( pStream->zText < pStream->zEnd && pStream->zText[0] == '>' ){
						/* Current operator: <=> */
						pStream->zText++;
					}
				}
			}
			break;
		case '>':
			if( pStream->zText < pStream->zEnd ){
				if( pStream->zText[0] == '>' ){
					/* Current operator: >> */
					pStream->zText++;
					if( pStream->zText < pStream->zEnd && pStream->zText[0] == '=' ){
						/* Current operator: >>= */
						pStream->zText++;
					}
				}else if( pStream->zText[0] == '=' ){
					/* Current operator: >= */
					pStream->zText++;
				}
			}
			break;
		case '?':
			if( pStream->zText < pStream->zEnd && pStream->zText[0] == '?' ){
				/* Null coalescing operator: ?? */
				pStream->zText++;
				if( pStream->zText < pStream->zEnd && pStream->zText[0] == '=' ){
					/* Null coalescing assignment operator (PHP 7.4) */
					pStream->zText++;
				}
			}else if( (pStream->zEnd - pStream->zText) >= 2
				&& pStream->zText[0] == '-' && pStream->zText[1] == '>' ){
				/* Nullsafe object operator (PHP 8.0): ?-> */
				pStream->zText += 2;
			}
			break;
		default:
			break;
		}
		if( pStr->nByte <= 0 ){
			/* Record token length */
			pStr->nByte = (sxu32)((const char *)pStream->zText-pStr->zString);
		}
		if( pToken->nType & PH7_TK_OP ){
			const ph7_expr_op *pOp;
			/* Check if the extracted token is an operator */
			pOp = PH7_ExprExtractOperator(pStr,(SyToken *)SySetPeek(pStream->pSet));
			if( pOp == 0 ){
				/* Not an operator */
				pToken->nType &= ~PH7_TK_OP;
				if( pToken->nType <= 0 ){
					pToken->nType = PH7_TK_OTHER;
				}
			}else{
				/* Save the instance associated with this operator for later processing */
				pToken->pUserData = (void *)pOp;
			}
		}
	}
	/* Tell the upper-layer to save the extracted token for later processing */
	return SXRET_OK;
}
/* SPDX-SnippetBegin */
/* SPDX-SnippetCopyrightText: SQLite mkkeywordhash.c (D. Richard Hipp and the SQLite authors <https://sqlite.org/>); adapted for the PH7 engine by Chems mrad */
/* SPDX-License-Identifier: blessing */
/***** This file contains automatically generated code ******
**
** The code in this file has been automatically generated by
**
**     $Header: /sqlite/sqlite/tool/mkkeywordhash.c
**
** Sligthly modified by Chems mrad <chm@symisc.net> for the PH7 engine.
**
** The code in this file implements a function that determines whether
** or not a given identifier is really a PHP keyword.  The same thing
** might be implemented more directly using a hand-written hash table.
** But by using this automatically generated code, the size of the code
** is substantially reduced.  This is important for embedded applications
** on platforms with limited memory.
*/
/* Hash score: 103 */
static sxu32 KeywordCode(const char *z, int n){
  /* zText[] encodes 532 bytes of keywords in 333 bytes */
  /*   extendswitchprintegerequire_oncenddeclareturnamespacechobject      */
  /*   hrowbooleandefaultrycaselfinalistaticlonewconstringlobaluse        */
  /*   lseifloatvarrayANDIEchoUSECHOabstractclasscontinuendifunction      */
  /*   diendwhilevaldoexitgotoimplementsinclude_oncemptyinstanceof        */
  /*   interfacendforeachissetparentprivateprotectedpublicatchunset       */
  /*   xorARRAYASArrayEXITUNSETXORbreak                                   */
  static const char zText[332] = {
    'e','x','t','e','n','d','s','w','i','t','c','h','p','r','i','n','t','e',
    'g','e','r','e','q','u','i','r','e','_','o','n','c','e','n','d','d','e',
    'c','l','a','r','e','t','u','r','n','a','m','e','s','p','a','c','e','c',
    'h','o','b','j','e','c','t','h','r','o','w','b','o','o','l','e','a','n',
    'd','e','f','a','u','l','t','r','y','c','a','s','e','l','f','i','n','a',
    'l','i','s','t','a','t','i','c','l','o','n','e','w','c','o','n','s','t',
    'r','i','n','g','l','o','b','a','l','u','s','e','l','s','e','i','f','l',
    'o','a','t','v','a','r','r','a','y','A','N','D','I','E','c','h','o','U',
    'S','E','C','H','O','a','b','s','t','r','a','c','t','c','l','a','s','s',
    'c','o','n','t','i','n','u','e','n','d','i','f','u','n','c','t','i','o',
    'n','d','i','e','n','d','w','h','i','l','e','v','a','l','d','o','e','x',
    'i','t','g','o','t','o','i','m','p','l','e','m','e','n','t','s','i','n',
    'c','l','u','d','e','_','o','n','c','e','m','p','t','y','i','n','s','t',
    'a','n','c','e','o','f','i','n','t','e','r','f','a','c','e','n','d','f',
    'o','r','e','a','c','h','i','s','s','e','t','p','a','r','e','n','t','p',
    'r','i','v','a','t','e','p','r','o','t','e','c','t','e','d','p','u','b',
    'l','i','c','a','t','c','h','u','n','s','e','t','x','o','r','A','R','R',
    'A','Y','A','S','A','r','r','a','y','E','X','I','T','U','N','S','E','T',
    'X','O','R','b','r','e','a','k'
  };
  static const unsigned char aHash[151] = {
       0,   0,   4,  83,   0,  61,  39,  12,   0,  33,  77,   0,  48,
       0,   2,  65,  67,   0,   0,   0,  47,   0,   0,  40,   0,  15,
      74,   0,  51,   0,  76,   0,   0,  20,   0,   0,   0,  50,   0,
      80,  34,   0,  36,   0,   0,  64,  16,   0,   0,  17,   0,   1,
      19,  84,  66,   0,  43,  45,  78,   0,   0,  53,  56,   0,   0,
       0,  23,  49,   0,   0,  13,  31,  54,   7,   0,   0,  25,   0,
      72,  14,   0,  71,   0,  38,   6,   0,   0,   0,  73,   0,   0,
       3,   0,  41,   5,  52,  57,  32,   0,  60,  63,   0,  69,  82,
      30,   0,  79,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
       0,   0,   0,   0,   0,   0,   0,   0,   0,   0,  81,   0,   0,
      62,   0,  11,   0,   0,  58,   0,   0,   0,   0,  59,  75,   0,
       0,   0,   0,   0,   0,  35,  27,   0
  };
  static const unsigned char aNext[84] = {
       0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
       0,   0,   8,   0,   0,   0,  10,   0,   0,   0,   0,   0,   0,
       0,   0,   0,   0,  28,   0,   0,   0,   0,   0,   0,   0,   0,
       0,   0,   0,   0,   0,  44,   0,  18,   0,   0,   0,   0,   0,
       0,  46,   0,  29,   0,   0,   0,  22,   0,   0,   0,   0,  26,
       0,  21,  24,   0,   0,  68,   0,   0,   9,  37,   0,   0,   0,
      42,   0,   0,   0,  70,  55
  };
  static const unsigned char aLen[84] = {
       7,   9,   6,   5,   7,  12,   7,   2,  10,   7,   6,   9,   4,
       6,   5,   7,   4,   3,   7,   3,   4,   4,   5,   4,   6,   5,
       2,   3,   5,   6,   6,   3,   6,   4,   2,   5,   3,   5,   3,
       3,   4,   3,   4,   8,   5,   2,   8,   5,   8,   3,   8,   5,
       4,   2,   4,   4,  10,  12,   7,   5,  10,   9,   3,   6,  10,
       3,   7,   2,   5,   6,   7,   9,   6,   5,   5,   3,   5,   2,
       5,   4,   5,   3,   2,   5
  };
  static const sxu16 aOffset[84] = {
       0,   3,   6,  12,  14,  20,  20,  21,  31,  34,  39,  44,  52,
      55,  60,  65,  65,  70,  72,  78,  81,  83,  86,  90,  92,  97,
     100, 100, 103, 106, 111, 117, 119, 119, 123, 124, 129, 130, 135,
     137, 139, 143, 145, 149, 157, 159, 162, 169, 173, 181, 183, 186,
     190, 194, 196, 200, 204, 214, 214, 225, 230, 240, 240, 248, 248,
     251, 251, 252, 258, 263, 269, 276, 285, 290, 295, 300, 303, 308,
     310, 315, 319, 324, 325, 327
  };
  static const sxu32 aCode[84] = {
    PH7_TKWRD_EXTENDS,   PH7_TKWRD_ENDSWITCH,   PH7_TKWRD_SWITCH,    PH7_TKWRD_PRINT,   PH7_TKWRD_INT,
    PH7_TKWRD_REQONCE,   PH7_TKWRD_REQUIRE,     PH7_TK_ID /* 'eq' PH7-ism removed */, PH7_TKWRD_ENDDEC, PH7_TKWRD_DECLARE,
    PH7_TKWRD_RETURN,    PH7_TKWRD_NAMESPACE,   PH7_TKWRD_ECHO,      PH7_TKWRD_OBJECT,    PH7_TKWRD_THROW,
    PH7_TKWRD_BOOL,      PH7_TKWRD_BOOL,        PH7_TKWRD_AND,       PH7_TKWRD_DEFAULT,   PH7_TKWRD_TRY,
    PH7_TKWRD_CASE,      PH7_TKWRD_SELF,        PH7_TKWRD_FINAL,     PH7_TKWRD_LIST,      PH7_TKWRD_STATIC,
    PH7_TKWRD_CLONE,     PH7_TK_ID /* 'ne' PH7-ism removed */, PH7_TKWRD_NEW,  PH7_TKWRD_CONST,     PH7_TKWRD_STRING,
    PH7_TKWRD_GLOBAL,    PH7_TKWRD_USE,         PH7_TKWRD_ELIF,      PH7_TKWRD_ELSE,      PH7_TKWRD_IF,
    PH7_TKWRD_FLOAT,     PH7_TKWRD_VAR,         PH7_TKWRD_ARRAY,     PH7_TKWRD_AND,       PH7_TKWRD_DIE,
    PH7_TKWRD_ECHO,      PH7_TKWRD_USE,         PH7_TKWRD_ECHO,      PH7_TKWRD_ABSTRACT,  PH7_TKWRD_CLASS,
    PH7_TKWRD_AS,        PH7_TKWRD_CONTINUE,    PH7_TKWRD_ENDIF,     PH7_TKWRD_FUNCTION,  PH7_TKWRD_DIE,
    PH7_TKWRD_ENDWHILE,  PH7_TKWRD_WHILE,       PH7_TKWRD_EVAL,      PH7_TKWRD_DO,        PH7_TKWRD_EXIT,
    PH7_TKWRD_GOTO,      PH7_TKWRD_IMPLEMENTS,  PH7_TKWRD_INCONCE,   PH7_TKWRD_INCLUDE,   PH7_TKWRD_EMPTY,
    PH7_TKWRD_INSTANCEOF,PH7_TKWRD_INTERFACE,   PH7_TKWRD_INT,       PH7_TKWRD_ENDFOR,    PH7_TKWRD_END4EACH,
    PH7_TKWRD_FOR,       PH7_TKWRD_FOREACH,     PH7_TKWRD_OR,        PH7_TKWRD_ISSET,     PH7_TKWRD_PARENT,
    PH7_TKWRD_PRIVATE,   PH7_TKWRD_PROTECTED,   PH7_TKWRD_PUBLIC,    PH7_TKWRD_CATCH,     PH7_TKWRD_UNSET,
    PH7_TKWRD_XOR,       PH7_TKWRD_ARRAY,       PH7_TKWRD_AS,        PH7_TKWRD_ARRAY,     PH7_TKWRD_EXIT,
    PH7_TKWRD_UNSET,     PH7_TKWRD_XOR,         PH7_TKWRD_OR,        PH7_TKWRD_BREAK
  };
  int h, i;
  if( n<2 ) return PH7_TK_ID;
  /* Hash through UNSIGNED bytes: `char` is signed on most targets, so an
   * identifier carrying a high byte (php allows 0x80-0xFF in identifiers, and
   * every UTF-8 name has them) made the xor negative, and C's `%` keeps that
   * sign — aHash[-46] read off the front of the table. ASCII is unaffected, so
   * the generated keyword buckets still resolve exactly as before. */
  h = (int)(((sxu32)(sxu8)z[0]*4) ^ ((sxu32)(sxu8)z[n-1]*3) ^ (sxu32)n) % 151;
  for(i=((int)aHash[h])-1; i>=0; i=((int)aNext[i])-1){
    if( (int)aLen[i]==n && SyMemcmp(&zText[aOffset[i]],z,n)==0 ){
       /* PH7_TKWRD_EXTENDS */
       /* PH7_TKWRD_ENDSWITCH */
       /* PH7_TKWRD_SWITCH */
       /* PH7_TKWRD_PRINT */
       /* PH7_TKWRD_INT */
       /* PH7_TKWRD_REQONCE */
       /* PH7_TKWRD_REQUIRE */
       /* PH7_TK_ID */
       /* PH7_TKWRD_ENDDEC */
       /* PH7_TKWRD_DECLARE */
       /* PH7_TKWRD_RETURN */
       /* PH7_TKWRD_NAMESPACE */
       /* PH7_TKWRD_ECHO */
       /* PH7_TKWRD_OBJECT */
       /* PH7_TKWRD_THROW */
       /* PH7_TKWRD_BOOL */
       /* PH7_TKWRD_BOOL */
       /* PH7_TKWRD_AND */
       /* PH7_TKWRD_DEFAULT */
       /* PH7_TKWRD_TRY */
       /* PH7_TKWRD_CASE */
       /* PH7_TKWRD_SELF */
       /* PH7_TKWRD_FINAL */
       /* PH7_TKWRD_LIST */
       /* PH7_TKWRD_STATIC */
       /* PH7_TKWRD_CLONE */
       /* PH7_TK_ID */
       /* PH7_TKWRD_NEW */
       /* PH7_TKWRD_CONST */
       /* PH7_TKWRD_STRING */
       /* PH7_TKWRD_GLOBAL */
       /* PH7_TKWRD_USE */
       /* PH7_TKWRD_ELIF */
       /* PH7_TKWRD_ELSE */
       /* PH7_TKWRD_IF */
       /* PH7_TKWRD_FLOAT */
       /* PH7_TKWRD_VAR */
       /* PH7_TKWRD_ARRAY */
       /* PH7_TKWRD_AND */
       /* PH7_TKWRD_DIE */
       /* PH7_TKWRD_ECHO */
       /* PH7_TKWRD_USE */
       /* PH7_TKWRD_ECHO */
       /* PH7_TKWRD_ABSTRACT */
       /* PH7_TKWRD_CLASS */
       /* PH7_TKWRD_AS */
       /* PH7_TKWRD_CONTINUE */
       /* PH7_TKWRD_ENDIF */
       /* PH7_TKWRD_FUNCTION */
       /* PH7_TKWRD_DIE */
       /* PH7_TKWRD_ENDWHILE */
       /* PH7_TKWRD_WHILE */
       /* PH7_TKWRD_EVAL */
       /* PH7_TKWRD_DO */
       /* PH7_TKWRD_EXIT */
       /* PH7_TKWRD_GOTO */
       /* PH7_TKWRD_IMPLEMENTS */
       /* PH7_TKWRD_INCONCE */
       /* PH7_TKWRD_INCLUDE */
       /* PH7_TKWRD_EMPTY */
       /* PH7_TKWRD_INSTANCEOF */
       /* PH7_TKWRD_INTERFACE */
       /* PH7_TKWRD_INT */
       /* PH7_TKWRD_ENDFOR */
       /* PH7_TKWRD_END4EACH */
       /* PH7_TKWRD_FOR */
       /* PH7_TKWRD_FOREACH */
       /* PH7_TKWRD_OR */
       /* PH7_TKWRD_ISSET */
       /* PH7_TKWRD_PARENT */
       /* PH7_TKWRD_PRIVATE */
       /* PH7_TKWRD_PROTECTED */
       /* PH7_TKWRD_PUBLIC */
       /* PH7_TKWRD_CATCH */
       /* PH7_TKWRD_UNSET */
       /* PH7_TKWRD_XOR */
       /* PH7_TKWRD_ARRAY */
       /* PH7_TKWRD_AS */
       /* PH7_TKWRD_ARRAY */
       /* PH7_TKWRD_EXIT */
       /* PH7_TKWRD_UNSET */
       /* PH7_TKWRD_XOR */
       /* PH7_TKWRD_OR */
       /* PH7_TKWRD_BREAK */
      return aCode[i];
    }
  }
  /* Linear fallback for keywords not in the auto-generated hash table */
  if( n==5 && SyMemcmp(z,"trait",5)==0 ) return PH7_TKWRD_TRAIT;
  if( n==9 && SyMemcmp(z,"insteadof",9)==0 ) return PH7_TKWRD_INSTEADOF;
  if( n==7 && SyMemcmp(z,"finally",7)==0 ) return PH7_TKWRD_FINALLY;
  if( n==5 && SyMemcmp(z,"yield",5)==0 ) return PH7_TKWRD_YIELD;
  if( n==5 && SyMemcmp(z,"match",5)==0 ) return PH7_TKWRD_MATCH;
  if( n==2 && SyMemcmp(z,"fn",2)==0 ) return PH7_TKWRD_FN;   /* PHP 7.4 arrow functions */
  return PH7_TK_ID;
}
/* --- End of Automatically generated code --- */
/* SPDX-SnippetEnd */
/*
 * Keyword lookup as php does it: CASE-INSENSITIVELY. 'IF', 'Function' and 'NEW'
 * are the very same tokens as 'if', 'function' and 'new', so the generated table
 * above — whose hash buckets and SyMemcmp() rows are byte-exact lower case — is
 * probed through an ASCII-folded COPY of the identifier. KeywordCode() itself
 * stays byte-exact so the generated code needs no regeneration.
 *
 * The fold is ASCII-only on purpose: libc tolower() follows LC_CTYPE (a tr_TR
 * embedder would stop recognising 'IF') where php's lexer is locale-independent,
 * and identifier bytes >= 0x80 — php allows them, and every UTF-8 name has
 * them — must pass through untouched.
 *
 * A handful of UPPER-case rows in the table ('ARRAY', 'AS', 'EXIT', 'UNSET',
 * 'XOR', 'AND', 'OR', 'ECHO', 'Echo', 'Array', 'USE') are PH7's old partial hack
 * for this same problem. Each has a lower-case twin, so folding makes them
 * unreachable-but-harmless rather than wrong.
 */
static sxu32 KeywordCodeCI(const char *zRaw, int n)
{
	/* Longest row in the table above: 'require_once'/'include_once' (12 bytes) */
	char zFold[12];
	int i;
	if( n < 2 || n > (int)sizeof(zFold) ){
		/* Too short or too long to be any keyword: skip the fold and the probe */
		return PH7_TK_ID;
	}
	for( i = 0 ; i < n ; ++i ){
		unsigned char c = (unsigned char)zRaw[i];
		zFold[i] = (char)((c >= 'A' && c <= 'Z') ? c + ('a' - 'A') : c);
	}
	return KeywordCode(zFold,n);
}
/*
 * Extract a heredoc/nowdoc text from a raw PHP input.
 * According to the PHP language reference manual:
 *  A third way to delimit strings is the heredoc syntax: <<<. After this operator, an identifier
 *  is provided, then a newline. The string itself follows, and then the same identifier again
 *  to close the quotation.
 *  The closing identifier must begin in the first column of the line. Also, the identifier must
 *  follow the same naming rules as any other label in PHP: it must contain only alphanumeric
 *  characters and underscores, and must start with a non-digit character or underscore.
 *  Heredoc text behaves just like a double-quoted string, without the double quotes.
 *  This means that quotes in a heredoc do not need to be escaped, but the escape codes listed
 *  above can still be used. Variables are expanded, but the same care must be taken when expressing
 *  complex variables inside a heredoc as with strings.
 *  Nowdocs are to single-quoted strings what heredocs are to double-quoted strings.
 *  A nowdoc is specified similarly to a heredoc, but no parsing is done inside a nowdoc.
 *  The construct is ideal for embedding PHP code or other large blocks of text without the need
 *  for escaping. It shares some features in common with the SGML <![CDATA[ ]]> construct, in that
 *  it declares a block of text which is not for parsing.
 *  A nowdoc is identified with the same <<< sequence used for heredocs, but the identifier which follows
 *  is enclosed in single quotes, e.g. <<<'EOT'. All the rules for heredoc identifiers also apply to nowdoc
 *  identifiers, especially those regarding the appearance of the closing identifier.
 * Symisc Extension:
 * The closing delimiter can now start with a digit or undersocre or it can be an UTF-8 stream.
 * Example:
 *  <<<123
 *    HEREDOC Here
 * 123
 *  or
 *  <<<___
 *   HEREDOC Here
 *  ___
 */
static sxi32 LexExtractHeredoc(SyStream *pStream,SyToken *pToken)
{
	const unsigned char *zIn  = pStream->zText;
	const unsigned char *zEnd = pStream->zEnd;
	const unsigned char *zPtr;
	sxu8 bNowDoc = FALSE;
	sxu8 bUnterm = FALSE;
	unsigned char cQuote = 0; /* the quote the label opened with, if any */
	SyString sDelim;
	SyString sStr;
	/* Jump leading white spaces */
	while( zIn < zEnd && zIn[0] < 0xc0 && SyisSpace(zIn[0]) && zIn[0] != '\n' ){
		zIn++;
	}
	if( zIn >= zEnd ){
		/* A simple symbol,return immediately */
		return SXERR_CONTINUE;
	}
	if( zIn[0] == '\'' || zIn[0] == '"' ){
		/* Make sure we are dealing with a nowdoc */
		bNowDoc =  zIn[0] == '\'' ? TRUE : FALSE;
		cQuote = zIn[0];
		zIn++;
	}
	if( !LEX_LABEL_BYTE(zIn[0]) ){
		/* Invalid delimiter,return immediately */
		return SXERR_CONTINUE;
	}
	/* Isolate the identifier (php's label bytes; see LEX_LABEL_START) */
	sDelim.zString = (const char *)zIn;
	zPtr = zIn;
	while( zPtr < zEnd && LEX_LABEL_BYTE(zPtr[0]) ){
		zPtr++;
	}
	zIn = zPtr;
	/* Get the identifier length */
	sDelim.nByte = (sxu32)((const char *)zIn-sDelim.zString);
	/* php's heredoc start is `<<<` LABEL, `'LABEL'` or `"LABEL"` and then the end
	 * of the line, nothing between: quotes that do not pair (`<<<"EOT`, `<<<EOT"`)
	 * or anything after the label (`<<<EOT  `) leave `<<` and `<` to its parser */
	if( cQuote ){
		if( zIn >= zEnd || zIn[0] != cQuote ){
			return SXERR_CONTINUE;
		}
		zIn++;   /* Jump the closing quote */
	}else if( zIn < zEnd && (zIn[0] == '"' || zIn[0] == '\'') ){
		return SXERR_CONTINUE;
	}
	/* php's line end is `\r\n`, `\n` or a lone `\r` */
	if( zIn < zEnd && zIn[0] == '\r' && &zIn[1] < zEnd && zIn[1] == '\n' ){
		zIn++;   /* a CRLF line end */
	}
	if( zIn < zEnd && zIn[0] != '\n' && zIn[0] != '\r' ){
		/* (the end of the input right after the label is the unterminated
		 * heredoc below: the chunk's stream stops before a final line end) */
		return SXERR_CONTINUE;
	}
	if( sDelim.nByte > 0 && zIn >= zEnd ){
		/* `<<<EOT` and then the end of the input: php has a heredoc with nothing in
		 * it and no closing marker, and refuses the file for that. Form the token so
		 * the compile phase can say so; without this the `<<<` fell through to the
		 * operator table and named itself instead. */
		SyStringInitFromBuf(&sStr,(const char *)zIn,0);
		pStream->zText = zEnd;
		pToken->nType = (bNowDoc ? PH7_TK_NOWDOC : PH7_TK_HEREDOC)|PH7_TK_UNTERM;
		SyStringDupPtr(&pToken->sData,&sStr);
		pToken->pUserData = SX_INT_TO_PTR(0);
		return SXRET_OK;
	}
	if( sDelim.nByte <= 0 || zIn >= zEnd || (zIn[0] != '\n' && zIn[0] != '\r') ){
		/* Invalid syntax */
		return SXERR_CONTINUE;
	}
	pStream->nLine++; /* Increment line counter */
	zIn++;
	/* Isolate the delimited string */
	sStr.zString = (const char *)zIn;
	/* PHP 7.3 flexible heredoc/nowdoc: the closing marker may be preceded
	 * by whitespace (spaces/tabs), and may be followed by any non-identifier
	 * character. The indent count is recorded in pToken->pUserData and the
	 * compile phase strips it from each body line. */
	{
		const unsigned char *zMarkerLine = zIn; /* Start of marker's line (set on match) */
		sxu32 nIndent = 0;
		for(;;){
			const unsigned char *zLineStart = zIn;
			/* Skip leading space/tab on this line */
			while( zIn < zEnd && (zIn[0] == ' ' || zIn[0] == '\t') ){
				zIn++;
			}
			if( (sxu32)(zEnd - zIn) >= sDelim.nByte
				&& SyMemcmp((const void *)sDelim.zString,(const void *)zIn,sDelim.nByte) == 0 ){
				int bIdentCont;
				zPtr = &zIn[sDelim.nByte];
				/* Disambiguate: the next byte must not continue an identifier
				 * (php's label bytes; see LEX_LABEL_START). */
				bIdentCont = zPtr < zEnd && LEX_LABEL_BYTE(zPtr[0]);
				if( !bIdentCont ){
					/* Closing marker found */
					nIndent = (sxu32)(zIn - zLineStart);
					zMarkerLine = zLineStart;
					pStream->zText = zPtr; /* Cursor right after identifier */
					break;
				}
			}
			/* Not the closing marker on this line; walk to next newline */
			while( zIn < zEnd && zIn[0] != '\n' && zIn[0] != '\r' ){
				zIn++;
			}
			if( zIn < zEnd && zIn[0] == '\r' && &zIn[1] < zEnd && zIn[1] == '\n' ){
				zIn++;
			}
			if( zIn >= zEnd ){
				/* End of input without finding the closing marker: php refuses the
				 * file, where this took the rest of it as the body. */
				pStream->zText = pStream->zEnd;
				zMarkerLine = zIn;
				bUnterm = TRUE;
				break;
			}
			pStream->nLine++;
			zIn++;
		}
		/* Body runs from sStr.zString up to just before the marker line */
		sStr.nByte = (sxu32)((const char *)zMarkerLine - sStr.zString);
		pToken->nType = bNowDoc ? PH7_TK_NOWDOC : PH7_TK_HEREDOC;
		if( bUnterm ){
			pToken->nType |= PH7_TK_UNTERM;
		}
		SyStringDupPtr(&pToken->sData,&sStr);
		/* Strip exactly one line terminator that precedes the marker's line. */
		if( pToken->sData.nByte > 0
			&& pToken->sData.zString[pToken->sData.nByte - 1] == '\n' ){
			pToken->sData.nByte--;
			if( pToken->sData.nByte > 0
				&& pToken->sData.zString[pToken->sData.nByte - 1] == '\r' ){
				pToken->sData.nByte--;
			}
		}else if( pToken->sData.nByte > 0
			&& pToken->sData.zString[pToken->sData.nByte - 1] == '\r' ){
			pToken->sData.nByte--;   /* a lone CR line end */
		}
		pToken->pUserData = SX_INT_TO_PTR(nIndent);
	}
	/* All done */
	return SXRET_OK;
}
/*
 * Tokenize a raw PHP input.
 * This is the public tokenizer called by most code generator routines.
 */
PH7_PRIVATE sxi32 PH7_TokenizePHP(const char *zInput,sxu32 nLen,sxu32 nLineStart,SySet *pOut,SySet *pTrivia)
{
	SyLex sLexer;
	sxi32 rc;
	/* Defense-in-depth cap for internal tokenizer calls that bypass ph7_compile() */
	if( nLen > PH7_MAX_INPUT_SIZE ){
		return SXERR_LIMIT;
	}
	/* Initialize the lexer. pTrivia (may be NULL = discard) rides as the
	 * tokenizer callback's user data: doc-comments (and later attribute
	 * groups) are recorded there instead of entering the token stream. */
	rc = SyLexInit(&sLexer,&(*pOut),TokenizePHP,pTrivia);
	if( rc != SXRET_OK ){
		return rc;
	}
	sLexer.sStream.nLine = nLineStart;
	/* Tokenize input */
	rc = SyLexTokenizeInput(&sLexer,zInput,nLen,0,0,0);
	/* Release the lexer */
	SyLexRelease(&sLexer);
	/* Tokenization result */
	return rc;
}
/*
 * High level public tokenizer.
 *  Tokenize the input into PHP tokens and raw tokens [i.e: HTML,XML,Raw text...].
 * According to the PHP language reference manual
 *   When PHP parses a file, it looks for opening and closing tags, which tell PHP
 *   to start and stop interpreting the code between them. Parsing in this manner allows
 *   PHP to be embedded in all sorts of different documents, as everything outside of a pair
 *   of opening and closing tags is ignored by the PHP parser. Most of the time you will see
 *   PHP embedded in HTML documents, as in this example.
 *   <?php echo 'While this is going to be parsed.'; ?>
 *   <p>This will also be ignored.</p>
 *   You can also use more advanced structures:
 *   Example #1 Advanced escaping
 * <?php
 * if ($expression) {
 *   ?>
 *   <strong>This is true.</strong>
 *   <?php
 * } else {
 *   ?>
 *   <strong>This is false.</strong>
 *   <?php
 * }
 * ?>
 * This works as expected, because when PHP hits the ?> closing tags, it simply starts outputting
 * whatever it finds (except for an immediately following newline - see instruction separation ) until it hits
 * another opening tag. The example given here is contrived, of course, but for outputting large blocks of text
 * dropping out of PHP parsing mode is generally more efficient than sending all of the text through echo() or print().
 * There are four different pairs of opening and closing tags which can be used in PHP. Three of those, <?php ?>
 * <script language="php"> </script>  and <? ?> are always available. The other two are short tags and ASP style
 * tags, and can be turned on and off from the php.ini configuration file. As such, while some people find short tags
 * and ASP style tags convenient, they are less portable, and generally not recommended.
 * Note:
 * Also note that if you are embedding PHP within XML or XHTML you will need to use the <?php ?> tags to remain
 * compliant with standards.
 * Example #2 PHP Opening and Closing Tags
 * 1.  <?php echo 'if you want to serve XHTML or XML documents, do it like this'; ?>
 * 2.  <script language="php">
 *       echo 'some editors (like FrontPage) don\'t
 *             like processing instructions';
 *   </script>
 *
 * 3.  <? echo 'this is the simplest, an SGML processing instruction'; ?>
 *   <?= expression ?> This is a shortcut for "<? echo expression ?>"
 */
PH7_PRIVATE sxi32 PH7_TokenizeRawText(const char *zInput,sxu32 nLen,SySet *pOut,sxu32 nBaseLine,int bShortTags)
{
	const char *zEnd = &zInput[nLen];
	const char *zIn  = zInput;
	const char *zCur,*zCurEnd;
	SyString sCtag = { 0, 0 };     /* Closing tag */
	SyToken sToken;
	SyString sDoc;
	sxu32 nLine;
	sxi32 iNest;
	int bShortEcho = 0;     /* the chunk being delimited was opened by `<?=` */
	sxi32 rc;
	/* Tokenize the input into PHP tokens and raw tokens. nBaseLine is normally 1,
	 * but 2 when a "#!" shebang line was stripped so error lines still match php. */
	nLine = nBaseLine;
	zCur = zCurEnd   = 0; /* Prevent compiler warning */
	sToken.pUserData = 0;
	iNest = 0;
	sDoc.nByte = 0;
	sDoc.zString = ""; /* cc warning */
	for(;;){
		if( zIn >= zEnd ){
			/* End of input reached */
			break;
		}
		sToken.nLine = nLine;
		zCur = zIn;
		zCurEnd = 0;
		while( zIn < zEnd ){
			 if( zIn[0] == '<' ){
				const char *zTmp = zIn; /* End of raw input marker */
				zIn++;
				if( zIn < zEnd ){
					if( zIn[0] == '?' ){
						zIn++;
						bShortEcho = 0;
						if( (sxu32)(zEnd - zIn) >= sizeof("php")-1 &&  SyStrnicmp(zIn,"php",sizeof("php")-1) == 0
						 && ( &zIn[3] >= zEnd || zIn[3] == ' ' || zIn[3] == '\t' || zIn[3] == '\n' || zIn[3] == '\r' ) ){
							/* opening tag: <?php -- only when whitespace or the end of the
							 * input follows it. `<?phpX` is php's short tag `<?` and a name
							 * `phpX` (zend_language_scanner's "degenerate case"). */
							zIn += sizeof("php")-1;
						}else if( zIn < zEnd && zIn[0] == '=' ){
							/* `<?=`: the one tag whose `=` is the echo shortcut */
							bShortEcho = 1;
						}else if( !bShortTags ){
							/* short_open_tag off: a bare `<?` (and `<?phpX`) is
							 * text, and the scan goes on past it */
							continue;
						}
						/* Look for the closing tag '?>' */
						SyStringInitFromBuf(&sCtag,"?>",sizeof("?>")-1);
						zCurEnd = zTmp;
						break;
					}
				}
			}else{
				if( LEX_LINE_END(zIn,zEnd) ){
					nLine++;
				}
				zIn++;
			 }
		} /* While(zIn < zEnd) */
		if( zCurEnd == 0 ){
			zCurEnd = zIn;
		}
		/* Save the raw token */
		SyStringInitFromBuf(&sToken.sData,zCur,zCurEnd - zCur);
		sToken.nType = PH7_TOKEN_RAW;
		rc = SySetPut(&(*pOut),(const void *)&sToken);
		if( rc != SXRET_OK ){
			return rc;
		}
		if( zIn >= zEnd ){
			break;
		}
		/* Ignore leading white space (php's four: a vertical tab or a form feed is
		 * a bad character the parser must still see) */
		while( zIn < zEnd && (zIn[0] == ' ' || zIn[0] == '\t' || zIn[0] == '\n' || zIn[0] == '\r') ){
			if( LEX_LINE_END(zIn,zEnd) ){
				nLine++;
			}
			zIn++;
		}
		/* Delimit the PHP chunk */
		sToken.nLine = nLine;
		zCur = zIn;
		while( (sxu32)(zEnd - zIn) >= sCtag.nByte ){
			const char *zPtr;
			if( SyMemcmp(zIn,sCtag.zString,sCtag.nByte) == 0 && iNest < 1 ){
				break;
			}
			/* Line comment ('#' or '//', but not the '#[' attribute opener): php
			 * ends it at a newline OR at the closing tag, so a '?>' inside a line
			 * comment DOES close the PHP block. Skipping the comment here also
			 * stops the string skip below from treating a quote inside the
			 * comment as a string. Only outside a heredoc body (iNest < 1). */
			if( iNest < 1 &&
				( (zIn[0] == '#' && !(zIn+1 < zEnd && zIn[1] == '[')) ||
				  (zIn[0] == '/' && zIn+1 < zEnd && zIn[1] == '/') ) ){
				zIn += (zIn[0] == '#') ? 1 : 2;
				while( zIn < zEnd && zIn[0] != '\n' && zIn[0] != '\r' ){
					if( (sxu32)(zEnd - zIn) >= sCtag.nByte
						&& SyMemcmp(zIn,sCtag.zString,sCtag.nByte) == 0 ){
						break; /* the closing tag terminates the line comment */
					}
					zIn++;
				}
				continue;
			}
			/* Block comment: spans everything, including '?>', up to its close. */
			if( iNest < 1 && zIn[0] == '/' && zIn+1 < zEnd && zIn[1] == '*' ){
				zIn += 2;
				while( (sxu32)(zEnd-zIn) >= sizeof("*/") - 1 ){
					if( zIn[0] == '*' && zIn[1] == '/' ){
						zIn += 2;
						break;
					}
					if( LEX_LINE_END(zIn,zEnd) ){
						nLine++;
					}
					zIn++;
				}
				continue;
			}
			/* Skip over a single/double-quoted or backtick string literal so a
			 * '?>' sequence inside it is not mistaken for the closing tag. Only
			 * outside a heredoc body (iNest < 1); heredocs are delimited by the
			 * label-matching logic above. Escapes (\" \' \\ and a line-continuing
			 * backslash-newline) are honoured. Same-quote nesting inside "{$...}"
			 * interpolation is not tracked, but that can only end the skip early
			 * on a string that has no '?>' anyway, which stays a PHP chunk either
			 * way — it never mis-splits code that works today. */
			if( iNest < 1 && (zIn[0] == '\'' || zIn[0] == '"' || zIn[0] == '`') ){
				int qch = zIn[0];
				zIn++;
				while( zIn < zEnd ){
					if( zIn[0] == '\\' && zIn + 1 < zEnd ){
						if( LEX_LINE_END(&zIn[1],zEnd) ){ nLine++; }
						zIn += 2;
						continue;
					}
					if( zIn[0] == qch ){ zIn++; break; }
					if( LEX_LINE_END(zIn,zEnd) ){ nLine++; }
					zIn++;
				}
				continue;
			}
			if( LEX_LINE_END(zIn,zEnd) ){
				nLine++;
				if( iNest > 0 ){
					zIn++;
					while( zIn < zEnd && (unsigned char)zIn[0] < 0xc0 && SyisSpace(zIn[0]) && zIn[0] != '\n' && zIn[0] != '\r' ){
						zIn++;
					}
					zPtr = zIn;
					while( zIn < zEnd && LEX_LABEL_BYTE(zIn[0]) ){
						zIn++;
					}
					if( (sxu32)(zIn - zPtr) == sDoc.nByte && SyMemcmp(sDoc.zString,zPtr,sDoc.nByte) == 0 ){
						iNest = 0;
					}
					continue;
				}
			}else if ( (sxu32)(zEnd - zIn) >= sizeof("<<<") && zIn[0] == '<' && zIn[1] == '<' && zIn[2] == '<' && iNest < 1){
				zIn += sizeof("<<<")-1;
				while( zIn < zEnd && (unsigned char)zIn[0] < 0xc0 && SyisSpace(zIn[0]) && zIn[0] != '\n' ){
					zIn++;
				}
				if( zIn[0] == '"' || zIn[0] == '\'' ){
					zIn++;
				}
				zPtr = zIn;
				while( zIn < zEnd && LEX_LABEL_BYTE(zIn[0]) ){
					zIn++;
				}
				SyStringInitFromBuf(&sDoc,zPtr,zIn-zPtr);
				SyStringFullTrim(&sDoc);
				if( sDoc.nByte > 0 ){
					iNest++;
				}
				continue;
			}
			zIn++;

			if ( zIn >= zEnd )
				break;
		}
		if( (sxu32)(zEnd - zIn) < sCtag.nByte ){
			zIn = zEnd;
		}
		if( zCur < zIn || zIn < zEnd ){
			/* (a block with nothing between its tags too, when a `?>` closed it:
			 * that tag is php's `;`, an empty statement of its own) */
			/* Save the PHP chunk for later processing. pUserData records whether the
			 * chunk was CLOSED by a `?>` (bit 1): php reads that tag as the terminator
			 * of whatever statement was open (`<?php echo 1 ?>` is legal), and only a
			 * chunk that ran into the end of the FILE leaves one unfinished. Bit 2: the
			 * chunk was opened by `<?=`, whose leading `=` is an echo. */
			sToken.nType = PH7_TOKEN_PHP;
			sToken.pUserData = SX_INT_TO_PTR((zIn < zEnd ? 1 : 0) | (bShortEcho ? 2 : 0));
			SyStringInitFromBuf(&sToken.sData,zCur,zIn-zCur);
			/* Trim trailing white spaces -- php's four only: a trailing vertical tab
			 * or form feed is a bad character the parser must still see */
			while( sToken.sData.nByte > 0
			 && ( sToken.sData.zString[sToken.sData.nByte-1] == ' '
			   || sToken.sData.zString[sToken.sData.nByte-1] == '\t'
			   || sToken.sData.zString[sToken.sData.nByte-1] == '\n'
			   || sToken.sData.zString[sToken.sData.nByte-1] == '\r' ) ){
				sToken.sData.nByte--;
			}
			rc = SySetPut(&(*pOut),(const void *)&sToken);
			if( rc != SXRET_OK ){
				return rc;
			}
		}
		if( zIn < zEnd ){
			/* Jump the trailing closing tag */
			zIn += sCtag.nByte;
			/* php's lexer swallows exactly ONE newline immediately after the
			 * closing tag ("?>\n" emits nothing) */
			if( zIn < zEnd && zIn[0] == '\r' && zIn + 1 < zEnd && zIn[1] == '\n' ){
				zIn += 2;
				nLine++;
			}else if( zIn < zEnd && (zIn[0] == '\n' || zIn[0] == '\r') ){
				zIn++;
				nLine++;
			}
		}
	} /* For(;;) */

 	return SXRET_OK;
}
