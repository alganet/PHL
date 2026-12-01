/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
#include "compile_int.h"
/*
 * Section:
 *    Literal compilation: numeric literals (incl. PHP 7.4 numeric
 *    separators), simple/double-quoted strings, heredoc/nowdoc, array()
 *    and [] literals, list() destructuring and clone-call rewriting.
 * Status:
 *    Stable.
 */
/*
 * Return TRUE if c is a valid digit for the given numeric base.
 *   base 16 => SyisHex (0-9, a-f, A-F)
 *   base  8 => 0-7
 *   base  2 => 0 or 1
 *   base 10 => SyisDigit (0-9, also used for octal literals which share the
 *              decimal scan in the lexer)
 */
static int GenStateIsBaseDigit(int c, int base)
{
	/* ASCII arithmetic, not <ctype.h>: the byte can be any value in a string
	 * literal, and isdigit()/isxdigit() are both locale-dependent and undefined
	 * for a negative char. */
	if( base == 16 ){
		return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
	}
	if( base == 8 ){ return c >= '0' && c <= '7'; }
	if( base == 2 ){ return c == '0' || c == '1'; }
	return c >= '0' && c <= '9';
}
/*
 * Strip PHP 7.4 numeric literal separators (underscores between digits) from
 * a numeric token's text and yield a SyString suitable for the low-level
 * converters (SyStrToInt64 / SyStrToReal / etc.).
 *
 * Fast path: if the token contains no '_', *pOut aliases pToken with no copy
 * and *pzAlloc is set to NULL.
 * Stack path: if the cleaned bytes fit in zScratch, they are written there
 * and *pzAlloc is set to NULL.
 * Heap path: for literals larger than the scratch buffer, a fresh buffer is
 * allocated from pAlloc, returned via *pzAlloc, and must be released by the
 * caller with SyMemBackendFree once the converter is done.
 *
 * Returns SXRET_OK on success, SXERR_ABORT on allocator failure (in which
 * case *pOut is left untouched and the caller must not read it).
 */
PH7_PRIVATE sxi32 GenStateStripNumericSeparators(
	SyMemBackend *pAlloc,
	const SyString *pToken,
	char *zScratch, sxu32 nScratch,
	SyString *pOut, char **pzAlloc)
{
	sxu32 i, j;
	int hasUnderscore = 0;
	char *zBuf;
	*pzAlloc = 0;
	for( i = 0; i < pToken->nByte; ++i ){
		if( pToken->zString[i] == '_' ){ hasUnderscore = 1; break; }
	}
	if( !hasUnderscore ){
		SyStringDupPtr(pOut, pToken);
		return SXRET_OK;
	}
	if( pToken->nByte <= nScratch ){
		zBuf = zScratch;
	}else{
		zBuf = (char *)SyMemBackendAlloc(pAlloc, pToken->nByte);
		if( zBuf == 0 ){
			return SXERR_ABORT;
		}
		*pzAlloc = zBuf;
	}
	j = 0;
	for( i = 0; i < pToken->nByte; ++i ){
		if( pToken->zString[i] != '_' ){ zBuf[j++] = pToken->zString[i]; }
	}
	SyStringInitFromBuf(pOut, zBuf, j);
	return SXRET_OK;
}
/*
 * Compile a numeric [i.e: integer or real] literal.
 * Notes on the integer type.
 *  According to the PHP language reference manual
 *  Integers can be specified in decimal (base 10), hexadecimal (base 16), octal (base 8)
 *  or binary (base 2) notation, optionally preceded by a sign (- or +).
 *  To use octal notation, precede the number with a 0 (zero). To use hexadecimal
 *  notation precede the number with 0x. To use binary notation precede the number with 0b.
 * Symisc eXtension to the integer type.
 *  PH7 introduced platform-independant 64-bit integer unlike the standard PHP engine
 *  where the size of an integer is platform-dependent.That is,the size of an integer
 *  is 8 bytes and the maximum integer size is 0x7FFFFFFFFFFFFFFF for all platforms
 *  [i.e: either 32bit or 64bit].
 *  For more information on this powerfull extension please refer to the official
 *  documentation.
 */
/*
 * Determine whether an integer literal token exceeds the signed 64-bit range.
 * PHP promotes such a literal to a float (e.g. 9223372036854775808 ->
 * float(9.22...E+18), 0xFFFFFFFFFFFFFFFF -> float) rather than wrapping or
 * dropping digits. pNum is the separator-stripped token (unsigned; the sign of
 * a "-1" is a separate unary operator). Base detection mirrors
 * PH7_TokenValueToInt64. Returns TRUE on overflow: for a non-decimal base the
 * float value is accumulated into *pReal (dv = dv*base + digit); for decimal
 * *pbDecimal is set so the caller reuses strtod on the token for a
 * correctly-rounded value. Returns FALSE (value fits) for anything it cannot
 * confidently classify, so the int path stays in charge.
 *
 * The int/float CLASSIFICATION is php-exact for every base. VALUES are byte-exact
 * for decimal (strtod) and hex (php's zend_hex_strtod uses the same dv*16+digit
 * doubling). Octal/binary overflow values can differ from php by the low bit(s):
 * php's zend_{oct,bin}_strtod rounds differently than this doubling — e.g. php's
 * binary 2**63 is 2**63-1024 whereas this returns the exact 2**63. Recorded as a
 * residual; matching php exactly would need a port of those functions.
 */
static int GenStateIntLiteralOverflows(const SyString *pNum, ph7_real *pReal, int *pbDecimal)
{
	const char *z = pNum->zString;
	const char *zEnd = z + pNum->nByte;
	const char *p, *q;
	int n;
	*pbDecimal = FALSE;
	if( z >= zEnd ){
		return FALSE;
	}
	if( z[0] == '0' && (z + 1) < zEnd && (z[1] == 'x' || z[1] == 'X') ){
		/* Hexadecimal: INT64_MAX == 0x7FFF...F (16 digits, leading nibble 7). */
		p = z + 2;
		while( p < zEnd && p[0] == '0' ){ p++; }
		for( q = p, n = 0; q < zEnd && (unsigned char)q[0] < 0xc0 && SyisHex(q[0]); q++ ){ n++; }
		if( n < 16 || (n == 16 && SyHexToint(p[0]) < 8) ){
			return FALSE;
		}
		{ ph7_real dv = 0;
		  for( q = p; q < zEnd && (unsigned char)q[0] < 0xc0 && SyisHex(q[0]); q++ ){
			dv = dv * 16 + (ph7_real)SyHexToint(q[0]);
		  }
		  *pReal = dv;
		}
		return TRUE;
	}else if( z[0] == '0' && (z + 1) < zEnd && (z[1] == 'b' || z[1] == 'B') ){
		/* Binary: INT64_MAX needs 63 significant bits. */
		p = z + 2;
		while( p < zEnd && p[0] == '0' ){ p++; }
		for( q = p, n = 0; q < zEnd && (q[0] == '0' || q[0] == '1'); q++ ){ n++; }
		if( n <= 63 ){
			return FALSE;
		}
		{ ph7_real dv = 0;
		  for( q = p; q < zEnd && (q[0] == '0' || q[0] == '1'); q++ ){
			dv = dv * 2 + (ph7_real)(q[0] - '0');
		  }
		  *pReal = dv;
		}
		return TRUE;
	}else if( z[0] == '0' && (z + 1) < zEnd && (z[1] == 'o' || z[1] == 'O') ){
		/* PHP 8.1 explicit octal 0o/0O: 21 significant octal digits fit in int64. */
		p = z + 2;
		while( p < zEnd && p[0] == '0' ){ p++; }
		for( q = p, n = 0; q < zEnd && q[0] >= '0' && q[0] <= '7'; q++ ){ n++; }
		if( n <= 21 ){
			return FALSE;
		}
		{ ph7_real dv = 0;
		  for( q = p; q < zEnd && q[0] >= '0' && q[0] <= '7'; q++ ){
			dv = dv * 8 + (ph7_real)(q[0] - '0');
		  }
		  *pReal = dv;
		}
		return TRUE;
	}else if( z[0] == '0' ){
		/* Octal: INT64_MAX == 0o777...7 (21 significant octal digits). Skip the
		 * leading zeros (incl. the base '0'); a non-octal char such as the 8.1
		 * "0o" marker ends the run and leaves it to the int path (as today). */
		p = z;
		while( p < zEnd && p[0] == '0' ){ p++; }
		for( q = p, n = 0; q < zEnd && q[0] >= '0' && q[0] <= '7'; q++ ){ n++; }
		if( n <= 21 ){
			return FALSE;
		}
		{ ph7_real dv = 0;
		  for( q = p; q < zEnd && q[0] >= '0' && q[0] <= '7'; q++ ){
			dv = dv * 8 + (ph7_real)(q[0] - '0');
		  }
		  *pReal = dv;
		}
		return TRUE;
	}
	/* Decimal: overflow iff more than 19 significant digits, or exactly 19 that
	 * compare greater than INT64_MAX. Defer the value to strtod (via the caller)
	 * for php-exact rounding. */
	p = z;
	while( p < zEnd && p[0] == '0' ){ p++; }
	for( q = p, n = 0; q < zEnd && (unsigned char)q[0] < 0xc0 && SyisDigit(q[0]); q++ ){ n++; }
	if( n > 19 || (n == 19 && SyMemcmp(p, "9223372036854775807", 19) > 0) ){
		*pbDecimal = TRUE;
		return TRUE;
	}
	return FALSE;
}
PH7_PRIVATE sxi32 PH7_CompileNumLiteral(ph7_gen_state *pGen,sxi32 iCompileFlag)
{
	SyToken *pToken = pGen->pIn; /* Raw token */
	sxu32 nIdx = 0;
	char zScratch[GEN_NUM_SCRATCH];
	char *zAlloc = 0;
	SyString sNum;
	sxi32 rc;
	SXUNUSED(iCompileFlag); /* cc warning */
	rc = GenStateStripNumericSeparators(&pGen->pVm->sAllocator, &pToken->sData,
		zScratch, sizeof(zScratch), &sNum, &zAlloc);
	if( rc != SXRET_OK ){
		return SXERR_ABORT;
	}
	if( pToken->nType & PH7_TK_INTEGER ){
		ph7_value *pObj;
		sxi64 iValue;
		ph7_real rOverflow = 0;
		int bDecimalOverflow = 0;
		if( GenStateIntLiteralOverflows(&sNum,&rOverflow,&bDecimalOverflow) ){
			/* Literal exceeds the signed 64-bit range: PHP represents it as a
			 * float instead of wrapping/dropping digits. */
			pObj = PH7_ReserveConstObj(pGen->pVm,&nIdx);
			if( pObj == 0 ){
				PH7_GenCompileError(&(*pGen),E_ERROR,1,"PH7 engine is running out of memory");
				if( zAlloc ){ SyMemBackendFree(&pGen->pVm->sAllocator, zAlloc); }
				return SXERR_ABORT;
			}
			if( bDecimalOverflow ){
				/* strtod on the decimal token yields php-exact rounding. */
				PH7_MemObjInitFromString(pGen->pVm,pObj,&sNum);
				PH7_MemObjToReal(pObj);
			}else{
				PH7_MemObjInitFromReal(pGen->pVm,pObj,rOverflow);
			}
		}else{
			iValue = PH7_TokenValueToInt64(&sNum);
			if( GenStateIntLiteralSlot(&(*pGen),iValue,&nIdx) != SXRET_OK ){
				if( zAlloc ){ SyMemBackendFree(&pGen->pVm->sAllocator, zAlloc); }
				return SXERR_ABORT;
			}
		}
	}else{
		/* Real number */
		ph7_value *pObj;
		/* Reserve a new constant */
		pObj = PH7_ReserveConstObj(pGen->pVm,&nIdx);
		if( pObj == 0 ){
			PH7_GenCompileError(&(*pGen),E_ERROR,1,"PH7 engine is running out of memory");
			if( zAlloc ){ SyMemBackendFree(&pGen->pVm->sAllocator, zAlloc); }
			return SXERR_ABORT;
		}
		PH7_MemObjInitFromString(pGen->pVm,pObj,&sNum);
		PH7_MemObjToReal(pObj);
		nIdx = GenStateShareRealLiteral(&(*pGen),nIdx);
	}
	if( zAlloc ){ SyMemBackendFree(&pGen->pVm->sAllocator, zAlloc); }
	/* Emit the load constant instruction */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,nIdx,0,0);
	/* Node successfully compiled */
	return SXRET_OK;
}
/*
 * Compile a single quoted string.
 * According to the PHP language reference manual:
 *
 *   The simplest way to specify a string is to enclose it in single quotes (the character ' ).
 *   To specify a literal single quote, escape it with a backslash (\). To specify a literal
 *   backslash, double it (\\). All other instances of backslash will be treated as a literal
 *   backslash: this means that the other escape sequences you might be used to, such as \r
 *   or \n, will be output literally as specified rather than having any special meaning.
 *
 */
PH7_PRIVATE sxi32 PH7_CompileSimpleString(ph7_gen_state *pGen,sxi32 iCompileFlag)
{
	SyString *pStr = &pGen->pIn->sData; /* Constant string literal */
	const char *zIn,*zCur,*zEnd;
	ph7_value *pObj;
	sxu32 nIdx;
	sxi32 bHasEsc;
	nIdx = 0; /* Prevent compiler warning */
	/* Delimit the string */
	zIn  = pStr->zString;
	zEnd = &zIn[pStr->nByte];
	if( zIn >= zEnd ){
		/* Empty string constant: just use the pre‑allocated index from the VM
		 * rather than reserving a new object each time. */
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,pGen->pVm->nEmptyStringIdx,0,0);
		return SXRET_OK;
	}
	/* A single-quoted literal whose raw source holds a backslash unescapes to a
	 * value that differs from that source (\\ -> \, \' -> '). The literal cache
	 * keys FIND on the raw source text but INSTALL on the unescaped value, so
	 * caching such a literal lets an unrelated one collide with it — e.g. '\\'
	 * (raw \\, value \) would find the entry installed for '\\\\' (raw \\\\,
	 * value \\) and load two backslashes. Only cache literals whose value equals
	 * their source, i.e. those with no backslash to unescape. */
	bHasEsc = 0;
	{
		const char *zScan;
		for( zScan = zIn ; zScan < zEnd ; zScan++ ){
			if( zScan[0] == '\\' ){ bHasEsc = 1; break; }
		}
	}
	if( !bHasEsc && SXRET_OK == GenStateFindLiteral(&(*pGen),pStr,&nIdx) ){
		/* Already processed,emit the load constant instruction
		 * and return.
		 */
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,nIdx,0,0);
		return SXRET_OK;
	}
	/* Reserve a new constant */
	pObj = PH7_ReserveConstObj(pGen->pVm,&nIdx);
	if( pObj == 0 ){
		PH7_GenCompileError(&(*pGen),E_ERROR,1,"PH7 engine is running out of memory");
		SXUNUSED(iCompileFlag); /* cc warning */
		return SXERR_ABORT;
	}
	PH7_MemObjInitFromString(pGen->pVm,pObj,0);
	/* Compile the node */
	for(;;){
		if( zIn >= zEnd ){
			/* End of input */
			break;
		}
		zCur = zIn;
		while( zIn < zEnd && zIn[0] != '\\' ){
			zIn++;
		}
		if( zIn > zCur ){
			/* Append raw contents*/
			PH7_MemObjStringAppend(pObj,zCur,(sxu32)(zIn-zCur));
		}
		zIn++;
		if( zIn < zEnd ){
			if( zIn[0] == '\\' ){
				/* A literal backslash */
				PH7_MemObjStringAppend(pObj,"\\",sizeof(char));
			}else if( zIn[0] == '\'' ){
				/* A single quote */
				PH7_MemObjStringAppend(pObj,"'",sizeof(char));
			}else{
				/* verbatim copy */
				zIn--;
				PH7_MemObjStringAppend(pObj,zIn,sizeof(char)*2);
				zIn++;
			}
		}
		/* Advance the stream cursor */
		zIn++;
	}
	/* Emit the load constant instruction */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,nIdx,0,0);
	if( !bHasEsc && pStr->nByte < 1024 ){
		/* Install in the literal table (only when value == source; see above) */
		GenStateInstallLiteral(pGen,pObj,nIdx);
	}
	/* Node successfully compiled */
	return SXRET_OK;
}
/*
 * PHP 7.3 flexible heredoc/nowdoc closing-marker indent stripping.
 *
 * When the lexer matched the closing marker with leading whitespace on its
 * own line, it stored the indent count in pGen->pIn->pUserData. The marker's
 * indent prefix bytes sit immediately after the stripped body (at
 * pIn->sData.zString + pIn->sData.nByte + 1 for LF, +2 for CRLF) in the
 * original source buffer — the buffer is stable through compilation.
 *
 * For each body line, we remove exactly `nIndent` leading bytes that must
 * byte-for-byte match the marker's prefix; a line that ends before the
 * prefix does is whitespace only and comes out empty. Mismatches raise the
 * exact PHP 7.3+ parse errors:
 *   - "Invalid body indentation level (expecting an indentation level of
 *     at least N)" — the first differing byte is not whitespace.
 *   - "Invalid indentation - tabs and spaces cannot be mixed" — first
 *     differing byte is whitespace but differs from the marker prefix.
 */
static sxi32 GenStateStripHeredocIndent(ph7_gen_state *pGen, SyString *pOut)
{
	SyString *pIn = &pGen->pIn->sData;
	sxu32 nIndent = (sxu32)SX_PTR_TO_INT(pGen->pIn->pUserData);
	const char *zPrefix;
	const char *z, *zEnd;
	char *zBuf, *zDst;
	sxi32 iInterp = 0;   /* the depth of an interpolation still open at a line's end */
	int bHeredoc = (pGen->pIn->nType & PH7_TK_HEREDOC) != 0;
	if( nIndent == 0 ){
		/* Legacy column-0 marker: zero-copy fast path */
		*pOut = *pIn;
		return SXRET_OK;
	}
	/* Recover the marker indent prefix from the original source buffer.
	 * Skip the terminator the lexer stripped: one '\n' plus an optional
	 * preceding '\r'. An EMPTY body (`<<<END` then `  END;`) had none to strip:
	 * the marker's indentation starts right where the body does, and the
	 * one-kind-of-whitespace check below reads it -- skipping a byte there read
	 * the marker's first letter as a mixed indent. A body of one empty line also
	 * has nByte 0, but it does have its terminator there to skip. */
	zPrefix = pIn->zString + pIn->nByte;
	if( pIn->nByte > 0 || zPrefix[0] == '\n' || zPrefix[0] == '\r' ){
		if( zPrefix[0] == '\r' && zPrefix[1] == '\n' ){
			zPrefix += 2;
		}else{
			zPrefix += 1;
		}
	}
	{
		/* The closing marker's own indentation is one kind of whitespace: php's
		 * scanner refuses a mix there before any body line is judged against it,
		 * naming the line the body starts on. */
		sxu32 i;
		for( i = 1 ; i < nIndent ; i++ ){
			if( zPrefix[i] != zPrefix[0] ){
				PH7_GenCompileError(&(*pGen),E_PARSE,pGen->pIn->nLine + 1,
					"Invalid indentation - tabs and spaces cannot be mixed");
				return SXERR_ABORT;
			}
		}
	}
	/* Allocate scratch buffer sized to the original body (always enough). */
	zBuf = (char *)SyMemBackendAlloc(&pGen->pVm->sAllocator, pIn->nByte + 1);
	if( zBuf == 0 ){
		PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn->nLine,"PH7 engine is running out of memory");
		return SXERR_ABORT;
	}
	zDst = zBuf;
	z = pIn->zString;
	zEnd = z + pIn->nByte;
	while( z < zEnd ){
		const char *zLine = z;
		sxu32 nLine;
		int bEmpty;
		int bInCode = iInterp > 0;   /* the line starts inside an open `{$...}` */
		while( z < zEnd && z[0] != '\n' && z[0] != '\r' ){
			z++;
		}
		nLine = (sxu32)(z - zLine);
		bEmpty = nLine == 0;
		if( bHeredoc ){
			/* php dedents the LITERAL text only: a line that starts inside an
			 * interpolated expression is code, kept whole and never judged */
			const char *zs;
			for( zs = zLine ; zs < &zLine[nLine] ; zs++ ){
				if( iInterp == 0 ){
					if( zs[0] == '\\' ){
						zs++;
					}else if( (zs[0] == '{' && &zs[1] < &zLine[nLine] && zs[1] == '$')
					       || (zs[0] == '$' && &zs[1] < &zLine[nLine] && zs[1] == '{') ){
						iInterp = 1;
						zs++;
					}
				}else if( zs[0] == '{' ){
					iInterp++;
				}else if( zs[0] == '}' ){
					iInterp--;
				}
			}
		}
		if( bInCode && !bEmpty ){
			SyMemcpy((const void *)zLine, (void *)zDst, nLine);
			zDst += nLine;
		}else if( !bEmpty ){
			sxu32 i;
			/* php's scanner refuses the LINE that breaks the indentation, as a
			 * parse error: the body starts on the line after `<<<`. */
			sxu32 nBadLine = pGen->pIn->nLine + 1;
			const char *zScan;
			for( zScan = pIn->zString ; zScan < zLine ; zScan++ ){
				if( zScan[0] == '\n' || (zScan[0] == '\r' && zScan[1] != '\n') ){
					nBadLine++;
				}
			}
			/* A line that ends inside the indentation is whitespace only, and
			 * php takes it as an empty line however short it is */
			for( i = 0; i < nIndent && i < nLine; i++ ){
				if( zLine[i] != zPrefix[i] ){
					unsigned char c = (unsigned char)zLine[i];
					if( c == ' ' || c == '\t' ){
						PH7_GenCompileError(&(*pGen),E_PARSE,nBadLine,
							"Invalid indentation - tabs and spaces cannot be mixed");
					}else{
						PH7_GenCompileError(&(*pGen),E_PARSE,nBadLine,
							"Invalid body indentation level (expecting an indentation level of at least %u)",
							nIndent);
					}
					return SXERR_ABORT;
				}
			}
			if( nLine > nIndent ){
				SyMemcpy((const void *)(zLine + nIndent), (void *)zDst, nLine - nIndent);
				zDst += nLine - nIndent;
			}
		}
		/* the line end is kept as written: `\r\n`, `\n` or a lone `\r` */
		if( z < zEnd && z[0] == '\r' && &z[1] < zEnd && z[1] == '\n' ){
			*zDst++ = *z++;
		}
		if( z < zEnd ){
			*zDst++ = *z++;
		}
	}
	pOut->zString = zBuf;
	pOut->nByte = (sxu32)(zDst - zBuf);
	return SXRET_OK;
}
/*
 * php's SCANNER judges a heredoc's indentation, so a bad one is refused before
 * its parser meets anything after the heredoc -- a crossed bracket included.
 * Asked by the bracket-matching scan for every heredoc before the closer it
 * refuses: answers 1 with *pRc when pTok's indentation was refused.
 */
PH7_PRIVATE int PH7_GenHeredocIndentRefused(ph7_gen_state *pGen,SyToken *pTok,sxi32 *pRc)
{
	SyToken *pSaveIn = pGen->pIn;
	SyString sStripped;
	sxu32 nErr = pGen->nErr;
	if( (pTok->nType & (PH7_TK_HEREDOC|PH7_TK_NOWDOC)) == 0 || (pTok->nType & PH7_TK_UNTERM)
	 || SX_PTR_TO_INT(pTok->pUserData) == 0 ){
		return 0;
	}
	pGen->pIn = pTok;
	*pRc = GenStateStripHeredocIndent(pGen,&sStripped);
	pGen->pIn = pSaveIn;
	return pGen->nErr != nErr;
}
/*
 * Compile a nowdoc string.
 * According to the PHP language reference manual:
 *
 *  Nowdocs are to single-quoted strings what heredocs are to double-quoted strings.
 *  A nowdoc is specified similarly to a heredoc, but no parsing is done inside a nowdoc.
 *  The construct is ideal for embedding PHP code or other large blocks of text without the
 *  need for escaping. It shares some features in common with the SGML <![CDATA[ ]]>
 *  construct, in that it declares a block of text which is not for parsing.
 *  A nowdoc is identified with the same <<< sequence used for heredocs, but the identifier
 *  which follows is enclosed in single quotes, e.g. <<<'EOT'. All the rules for heredoc
 *  identifiers also apply to nowdoc identifiers, especially those regarding the appearance
 *  of the closing identifier.
 */
PH7_PRIVATE sxi32 PH7_CompileNowDoc(ph7_gen_state *pGen,sxi32 iCompileFlag)
{
	SyString sStripped;
	SyString *pStr;
	ph7_value *pObj;
	sxu32 nIdx;
	sxi32 rc;
	rc = GenStateStripHeredocIndent(&(*pGen), &sStripped);
	if( rc != SXRET_OK ){
		return rc;
	}
	pStr = &sStripped;
	nIdx = 0; /* Prevent compiler warning */
	if( pStr->nByte <= 0 ){
		/* An empty nowdoc is the empty STRING, like '' -- loading NULL here made
		 * strlen(<<<'EOD'EOD;) deprecation-warn about a null argument. */
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,pGen->pVm->nEmptyStringIdx,0,0);
		return SXRET_OK;
	}
	/* Reserve a new constant */
	pObj = PH7_ReserveConstObj(pGen->pVm,&nIdx);
	if( pObj == 0 ){
		PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn->nLine,"PH7 engine is running out of memory");
		SXUNUSED(iCompileFlag); /* cc warning */
		return SXERR_ABORT;
	}
	/* No processing is done here, simply a memcpy() operation */
	PH7_MemObjInitFromString(pGen->pVm,pObj,pStr);
	/* one slot per value, as for a quoted string: an eval() or include of the
	 * same code took a fresh one on every compile */
	nIdx = GenStateShareStrLiteral(&(*pGen),nIdx);
	/* Emit the load constant instruction */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,nIdx,0,0);
	/* Node successfully compiled */
	return SXRET_OK;
}
/*
 * Process variable expression [i.e: "$var","${var}"] embedded in a double quoted/heredoc string.
 * According to the PHP language reference manual
 *   When a string is specified in double quotes or with heredoc,variables are parsed within it.
 *  There are two types of syntax: a simple one and a complex one. The simple syntax is the most
 *  common and convenient. It provides a way to embed a variable, an array value, or an object
 *  property in a string with a minimum of effort.
 *  Simple syntax
 *   If a dollar sign ($) is encountered, the parser will greedily take as many tokens as possible
 *   to form a valid variable name. Enclose the variable name in curly braces to explicitly specify
 *   the end of the name.
 *   Similarly, an array index or an object property can be parsed. With array indices, the closing
 *   square bracket (]) marks the end of the index. The same rules apply to object properties
 *   as to simple variables.
 *  Complex (curly) syntax
 *   This isn't called complex because the syntax is complex, but because it allows for the use
 *   of complex expressions.
 *   Any scalar variable, array element or object property with a string representation can be
 *   included via this syntax. Simply write the expression the same way as it would appear outside
 *   the string, and then wrap it in { and }. Since { can not be escaped, this syntax will only
 *   be recognised when the $ immediately follows the {. Use {\$ to get a literal {$
 */
/*
 * php's scanner keeps one bracket stack across a `{$ … }` interpolation, the
 * `{` at its base: a closer that crosses it (`"{$b[1)]}"`), or the `}` that
 * ends the interpolation while a bracket is still open (`"{$b[1}"`), is its
 * "Unclosed 'X' does not match 'Y'". Answers SXRET_OK when the brackets pair.
 */
static sxi32 GenStateCurlyBracketCheck(ph7_gen_state *pGen,SySet *pToken,sxu32 nLine)
{
	struct { char c; sxu32 nLine; } aNest[32];
	SyToken *aTok = (SyToken *)SySetBasePtr(pToken);
	sxu32 nTok = SySetUsed(pToken);
	sxi32 nNest = 1;
	sxu32 n;
	aNest[0].c = '{';
	aNest[0].nLine = nLine;
	for( n = 0 ; n < nTok ; n++ ){
		SyToken *pTok = &aTok[n];
		char cClose = 0,cTop;
		if( pTok->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
			if( nNest >= (sxi32)SX_ARRAYSIZE(aNest) ){
				return SXRET_OK;   /* deeper than kept: let the parser judge */
			}
			aNest[nNest].c = (pTok->nType & PH7_TK_LPAREN) ? '(' : ((pTok->nType & PH7_TK_OSB) ? '[' : '{');
			aNest[nNest].nLine = pTok->nLine;
			nNest++;
			continue;
		}
		if( pTok->nType & PH7_TK_RPAREN ){
			cClose = ')';
		}else if( pTok->nType & PH7_TK_CSB ){
			cClose = ']';
		}else if( pTok->nType & PH7_TK_CCB ){
			cClose = '}';
		}else{
			continue;
		}
		cTop = aNest[nNest-1].c;
		if( nNest > 1 && ((cTop == '(' && cClose == ')') || (cTop == '[' && cClose == ']') || (cTop == '{' && cClose == '}')) ){
			nNest--;
			continue;
		}
		if( aNest[nNest-1].nLine != pTok->nLine ){
			return PH7_GenCompileError(pGen,E_PARSE,pTok->nLine,
				"Unclosed '%c' on line %u does not match '%c'",cTop,aNest[nNest-1].nLine,cClose);
		}
		return PH7_GenCompileError(pGen,E_PARSE,pTok->nLine,"Unclosed '%c' does not match '%c'",cTop,cClose);
	}
	if( nNest > 1 ){
		/* The interpolation's own `}` came while this was still open. */
		sxu32 nCloseLine = nTok > 0 ? aTok[nTok-1].nLine : nLine;
		if( aNest[nNest-1].nLine != nCloseLine ){
			return PH7_GenCompileError(pGen,E_PARSE,nCloseLine,
				"Unclosed '%c' on line %u does not match '}'",aNest[nNest-1].c,aNest[nNest-1].nLine);
		}
		return PH7_GenCompileError(pGen,E_PARSE,nCloseLine,"Unclosed '%c' does not match '}'",aNest[nNest-1].c);
	}
	return SXRET_OK;
}
/*
 * php's `{$ ... }` holds a `variable` and nothing else: a name with its
 * subscripts, property and method accesses, calls and static members -- never
 * an operator. The first token past the longest such variable is php's
 * "unexpected" one; `$a::K` (a constant, not a variable) stops at the `}`.
 * TRUE when the token run is one; otherwise *ppBad is the token php names
 * (NULL for that closing `}`).
 */
static int GenStateCurlyIsVariable(SyToken *aTok,sxu32 nTok,SyToken **ppBad)
{
	sxu32 i = 0;
	*ppBad = 0;
	/* A `[`/`(`/`{` group, skipped whole (GenStateCurlyBracketCheck has
	 * already proven the brackets balance). Answers the index past it. */
#define CURLY_SKIP_GROUP(I) do{ \
		sxi32 nDepth = 0; \
		do{ \
			if( aTok[I].nType & (PH7_TK_OSB|PH7_TK_LPAREN|PH7_TK_OCB) ){ nDepth++; } \
			else if( aTok[I].nType & (PH7_TK_CSB|PH7_TK_RPAREN|PH7_TK_CCB) ){ nDepth--; } \
			(I)++; \
		}while( (I) < nTok && nDepth > 0 ); \
	}while(0)
#define CURLY_IS_OP(T,Z) ( ((T)->nType & PH7_TK_OP) && (T)->sData.nByte == sizeof(Z)-1 \
		&& SyMemcmp((T)->sData.zString,Z,sizeof(Z)-1) == 0 )
	/* The simple variable: `$name`, `$$name`, `${expr}` */
	if( nTok < 1 || (aTok[0].nType & PH7_TK_DOLLAR) == 0 ){
		return TRUE; /* not a shape this screen knows: leave it to the compiler */
	}
	while( i < nTok && (aTok[i].nType & PH7_TK_DOLLAR) ){
		i++;
	}
	if( i < nTok && (aTok[i].nType & PH7_TK_OCB) ){
		CURLY_SKIP_GROUP(i);
	}else if( i < nTok && (aTok[i].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) ){
		i++;
	}else{
		return TRUE;
	}
	while( i < nTok ){
		SyToken *pTok = &aTok[i];
		if( pTok->nType & (PH7_TK_OSB|PH7_TK_LPAREN) ){
			CURLY_SKIP_GROUP(i);
		}else if( CURLY_IS_OP(pTok,"->") || CURLY_IS_OP(pTok,"?->") ){
			i++;
			if( i < nTok && (aTok[i].nType & PH7_TK_DOLLAR) ){
				while( i < nTok && (aTok[i].nType & PH7_TK_DOLLAR) ){
					i++;
				}
				if( i < nTok && (aTok[i].nType & PH7_TK_OCB) ){
					CURLY_SKIP_GROUP(i);
				}else{
					i++;
				}
			}else if( i < nTok && (aTok[i].nType & PH7_TK_OCB) ){
				CURLY_SKIP_GROUP(i);
			}else if( i < nTok && (aTok[i].nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_MEMBER_NAME)) ){
				i++;
			}else{
				return TRUE; /* php's own wording for a bad member name differs */
			}
		}else if( CURLY_IS_OP(pTok,"::") ){
			i++;
			if( i < nTok && (aTok[i].nType & PH7_TK_DOLLAR) ){
				/* a static property */
				while( i < nTok && (aTok[i].nType & PH7_TK_DOLLAR) ){
					i++;
				}
				if( i < nTok && (aTok[i].nType & PH7_TK_OCB) ){
					CURLY_SKIP_GROUP(i);
				}else{
					i++;
				}
			}else if( i < nTok && (aTok[i].nType & (PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_MEMBER_NAME)) ){
				/* a static METHOD is a variable only once called */
				i++;
				if( i >= nTok || (aTok[i].nType & PH7_TK_LPAREN) == 0 ){
					*ppBad = i < nTok ? &aTok[i] : 0;
					return FALSE;
				}
			}else{
				return TRUE;
			}
		}else{
			*ppBad = pTok;
			return FALSE;
		}
	}
#undef CURLY_SKIP_GROUP
#undef CURLY_IS_OP
	return TRUE;
}
static sxi32 GenStateProcessStringExpression(
	ph7_gen_state *pGen, /* Code generator state */
	sxu32 nLine,         /* Line number */
	const char *zIn,     /* Raw expression */
	const char *zEnd,    /* End of the expression */
	int bCurly           /* TRUE for the `{$ … }` form */
	)
{
	SyToken *pTmpIn,*pTmpEnd;
	SySet sToken;
	sxi32 rc;
	/* Initialize the token set */
	SySetInit(&sToken,&pGen->pVm->sAllocator,sizeof(SyToken));
	/* Preallocate some slots */
	SySetAlloc(&sToken,0x08);
	/* Tokenize the text */
	PH7_TokenizePHP(zIn,(sxu32)(zEnd-zIn),nLine,&sToken,0);
	if( bCurly ){
		SyToken *pBad;
		rc = GenStateCurlyBracketCheck(pGen,&sToken,nLine);
		if( rc != SXRET_OK ){
			SySetRelease(&sToken);
			return rc;
		}
		{
			/* `{$}`, `{$$}`: the `$` run reaches the closing `}` with no name, and
			 * php's parser names that `}` -- the run's own stream ends before it,
			 * which read as the end of the FILE. */
			SyToken *aTok = (SyToken *)SySetBasePtr(&sToken);
			sxu32 k,nTok = SySetUsed(&sToken);
			for( k = 0 ; k < nTok && (aTok[k].nType & PH7_TK_DOLLAR) ; ++k ){}
			if( nTok > 0 && k == nTok ){
				SyToken sClose;
				SyZero(&sClose,sizeof(SyToken));
				SyStringInitFromBuf(&sClose.sData,"}",sizeof(char));
				sClose.nType = PH7_TK_CCB;
				sClose.nLine = aTok[nTok-1].nLine;
				rc = PH7_GenSyntaxError(pGen,&sClose,"variable or \"{\" or \"$\"");
				SySetRelease(&sToken);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			if( k > 0 && k < nTok && (aTok[k].nType & PH7_TK_SEMI) ){
				/* `{$;name}`: the `;` would end the run's statement, and the end
				 * of that read as the end of the FILE -- php names the `;` */
				rc = PH7_GenSyntaxError(pGen,&aTok[k],"variable or \"{\" or \"$\"");
				SySetRelease(&sToken);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
		}
		if( !GenStateCurlyIsVariable((SyToken *)SySetBasePtr(&sToken),SySetUsed(&sToken),&pBad) ){
			SySet *pSavedSet = pGen->pTokenSet;
			SyToken sClose;
			if( pBad == 0 ){
				/* the closing `}` of the interpolation */
				SyToken *aTok = (SyToken *)SySetBasePtr(&sToken);
				SyZero(&sClose,sizeof(SyToken));
				SyStringInitFromBuf(&sClose.sData,"}",sizeof(char));
				sClose.nType = PH7_TK_CCB;
				sClose.nLine = SySetUsed(&sToken) > 0 ? aTok[SySetUsed(&sToken)-1].nLine : nLine;
				pBad = &sClose;
			}else if( (pBad->nType & PH7_TK_OP) && pBad->sData.nByte == 2
			 && pBad->sData.zString[0] == '=' && pBad->sData.zString[1] == '&' ){
				/* this lexer's one `=&` token is php's `=` then `&`: php names the `=` */
				sClose = *pBad;
				sClose.sData.nByte = 1;
				pBad = &sClose;
			}
			pGen->pTokenSet = &sToken; /* so a `$name` is named whole */
			rc = PH7_GenSyntaxError(pGen,pBad,"\"->\" or \"?->\" or \"[\"");
			pGen->pTokenSet = pSavedSet;
			SySetRelease(&sToken);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
		}
	}
	/* Swap delimiter */
	pTmpIn  = pGen->pIn;
	pTmpEnd = pGen->pEnd;
	pGen->pIn = (SyToken *)SySetBasePtr(&sToken);
	pGen->pEnd = &pGen->pIn[SySetUsed(&sToken)];
	/* Compile the expression. An interpolated `"...$x..."` READS $x — php warns
	 * "Undefined variable $x" and substitutes the empty string — so ask for a
	 * read-only load rather than letting the default vivify it silently. */
	rc = PH7_CompileExpr(&(*pGen),EXPR_FLAG_RDONLY_LOAD,0);
	/* Restore token stream */
	pGen->pIn  = pTmpIn;
	pGen->pEnd = pTmpEnd;
	/* Release the token set */
	SySetRelease(&sToken);
	/* Compilation result */
	return rc;
}
/*
 * Line number of a POSITION inside the string body being compiled: the
 * token's line plus every newline before it. php reports the offending
 * construct's own line, not the string's opening line, so every diagnostic
 * raised from inside a body -- an escape sequence, a malformed subscript --
 * goes through here. A heredoc body starts on the line after the '<<<'
 * marker, hence the +1.
 */
static sxu32 GenStateStringEscLine(ph7_gen_state *pGen,const char *zPos,int bHeredoc)
{
	const char *z = pGen->pIn->sData.zString;
	sxu32 nLine = pGen->pIn->nLine + (bHeredoc ? 1 : 0);
	for( ; z < zPos ; z++ ){
		if( z[0] == '\n' ){
			nLine++;
		}
	}
	return nLine;
}
/*
 * TRUE when c can OPEN a php label — the same byte class the engine's identifier
 * scanner uses (LEX_LABEL_START in lex.c): [a-zA-Z_\x80-\xff].
 */
#define GEN_STRING_LABEL_START(c) \
	( (unsigned char)(c) >= 0x80 || SyisAlpha(c) || (c) == '_' )
/* ...and any byte of one after its first */
#define GEN_STRING_LABEL_PART(c) ( GEN_STRING_LABEL_START(c) || SyisDigit(c) )
/*
 * Advance *pz over a php LABEL — the name half of "$name" and of the "->name"
 * accessor inside a double-quoted string or a heredoc body. php's label is
 * [a-zA-Z_\x80-\xff][a-zA-Z0-9_\x80-\xff]*, a flat byte set: a multibyte name
 * is consumed because every byte of it is >= 0x80, no UTF-8 decoding involved.
 * Stops at *pz when the cursor is not on a label byte.
 */
static void GenStateSkipStringLabel(const char **pz,const char *zEnd)
{
	const char *zIn = *pz;
	while( zIn < zEnd
		&& ((unsigned char)zIn[0] >= 0x80 || SyisAlphaNum(zIn[0]) || zIn[0] == '_') ){
		zIn++;
	}
	*pz = zIn;
}
/*
 * Scan one php INTEGER literal at z in the flavour php's simple-syntax subscript
 * accepts: LNUM, HNUM (0x...), BNUM (0b...) or ONUM (0o...), each allowing '_'
 * separators BETWEEN digits. There is no float and no exponent in this grammar --
 * "$a[1.5]" and "$a[1e2]" are php parse errors. Returns the byte after the
 * literal, or z itself when the cursor is not on one.
 */
static const char * GenStateScanOffsetNumber(const char *z,const char *zEnd)
{
	const char *zStart = z;
	int base = 10;
	if( z >= zEnd || !GenStateIsBaseDigit((unsigned char)z[0],10) ){
		return z;
	}
	if( z[0] == '0' && &z[1] < zEnd ){
		int b = 0;
		if( z[1] == 'x' || z[1] == 'X' ){
			b = 16;
		}else if( z[1] == 'b' || z[1] == 'B' ){
			b = 2;
		}else if( z[1] == 'o' || z[1] == 'O' ){
			b = 8;
		}
		/* A prefix with no digit behind it is not a literal: php then matches the
		 * lone "0" and lexes the rest as a label ("$a[0x]" is a parse error). */
		if( b && &z[2] < zEnd && GenStateIsBaseDigit((unsigned char)z[2],b) ){
			base = b;
			z += 2;
		}
	}
	while( z < zEnd ){
		if( GenStateIsBaseDigit((unsigned char)z[0],base) ){
			z++;
			continue;
		}
		if( z[0] == '_' && z > zStart && GenStateIsBaseDigit((unsigned char)z[-1],base)
			&& &z[1] < zEnd && GenStateIsBaseDigit((unsigned char)z[1],base) ){
			z += 2;
			continue;
		}
		break;
	}
	return z;
}
/*
 * TRUE when the digit run [z,zEnd) is php's CANONICAL spelling of an INTEGER
 * offset: "0", or [1-9][0-9]* that fits a signed 64-bit int. php carries every
 * other spelling -- leading zeros, a base prefix, '_' separators, a magnitude
 * past the int range -- as the raw TEXT, i.e. a STRING key. (zend also spells
 * out any 19-digit run, but its hashmap folds that straight back to an integer
 * key, so the two agree on everything an array can observe.)
 */
static int GenStateOffsetIsCanonicalInt(const char *z,const char *zEnd,int bNeg)
{
	sxu32 n = (sxu32)(zEnd - z);
	sxu32 i;
	if( n < 1 ){
		return FALSE;
	}
	if( z[0] == '0' ){
		/* "0" alone is the integer key 0; "-0", "00" and "007" are text */
		return n == 1 && !bNeg;
	}
	for( i = 0 ; i < n ; ++i ){
		if( !GenStateIsBaseDigit((unsigned char)z[i],10) ){
			return FALSE;
		}
	}
	/* INT64_MAX bounds BOTH signs here, not INT64_MIN: the rewrite re-emits a
	 * canonical offset as SOURCE, and no php expression can spell INT64_MIN as a
	 * literal (the '-' is unary minus over an out-of-range literal, which
	 * promotes to a float). "-9223372036854775808" therefore takes the string
	 * path, where the hashmap's numeric-string rule folds it back to the integer
	 * key -- and where an ArrayAccess offsetGet() receives php's own string. */
	if( n > 19 || (n == 19 && SyMemcmp(z,"9223372036854775807",19) > 0) ){
		return FALSE;
	}
	return TRUE;
}
/*
 * php's parse error for a malformed simple-syntax subscript. zBad points at the
 * first byte php would refuse; iExpect picks which of php's "expecting" tails
 * applies -- 1 after an otherwise good offset, 2 after a lone '-', 0 at the
 * offset's start. Always returns SXERR_ABORT so the caller can just pass it on.
 *
 * The UNEXPECTED half is the one token php's offset state (ST_VAR_OFFSET) scans
 * at zBad: a label is an identifier, `$name` a variable, a digit run a number,
 * and whitespace, a backslash, a quote or a '#' its deliberate EMPTY string
 * content (the rule that exists only to make this error); anything else is that
 * one character. An empty offset names the ']' zEnd points at -- unless bit 2 of
 * bHeredoc says the BODY ended inside the brackets, when zEnd is that end and php
 * names it: the closing double-quote mark, or a heredoc's newline (its empty
 * string content).
 */
static sxi32 GenStateOffsetSyntaxError(ph7_gen_state *pGen,const char *zBad,const char *zEnd,int iExpect,int bHeredoc)
{
	static const char *azTail[] = {
		"\"-\" or identifier or variable or number", "\"]\"", "number"
	};
	const char *zKind = "token";
	const char *zTokEnd;
	SyString sTok;
	if( zBad >= zEnd && (bHeredoc & 2) && (bHeredoc & 1) == 0 ){
		PH7_GenCompileError(&(*pGen),E_PARSE,GenStateStringEscLine(&(*pGen),zEnd,0),
			"syntax error, unexpected double-quote mark, expecting %s",
			azTail[iExpect == 1 ? 1 : iExpect == 2 ? 2 : 0]);
		return SXERR_ABORT;
	}else if( zBad >= zEnd && (bHeredoc & 2) ){
		zKind = "string content";
		zTokEnd = zBad;
	}else if( zBad >= zEnd ){
		zTokEnd = zBad + 1;
	}else if( zBad[0] == ' ' || zBad[0] == '\t' || zBad[0] == '\n' || zBad[0] == '\r'
	       || zBad[0] == '\\' || zBad[0] == '\'' || zBad[0] == '#' ){
		zKind = "string content";
		zTokEnd = zBad;
	}else if( GEN_STRING_LABEL_START(zBad[0]) ){
		zKind = "identifier";
		zTokEnd = zBad;
		GenStateSkipStringLabel(&zTokEnd,zEnd);
	}else if( zBad[0] == '$' && &zBad[1] < zEnd && GEN_STRING_LABEL_START(zBad[1]) ){
		zKind = "variable";
		zTokEnd = &zBad[1];
		GenStateSkipStringLabel(&zTokEnd,zEnd);
	}else if( GenStateIsBaseDigit((unsigned char)zBad[0],10) ){
		zKind = "number";
		zTokEnd = GenStateScanOffsetNumber(zBad,zEnd);
	}else{
		zTokEnd = zBad + 1;
	}
	SyStringInitFromBuf(&sTok,zBad,(sxu32)(zTokEnd - zBad));
	PH7_GenCompileError(&(*pGen),E_PARSE,GenStateStringEscLine(&(*pGen),zBad,bHeredoc & 1),
		"syntax error, unexpected %s \"%z\", expecting %s",zKind,&sTok,azTail[iExpect == 1 ? 1 : iExpect == 2 ? 2 : 0]);
	return SXERR_ABORT;
}
/*
 * Compile the SUBSCRIPT of a simple-syntax "$name[offset]" interpolation:
 * [zKey,zKeyEnd) is the raw text between the brackets, and the php-equivalent
 * "[...]" source is appended to pOut.
 *
 * php does NOT parse this as an expression. zend's `encaps_var_offset` grammar
 * admits exactly four things and nothing else -- a bare LABEL (always the STRING
 * key, never a constant), an integer literal, '-' plus an integer literal, or a
 * "$name" -- and only a canonical decimal is an INTEGER key. PH7 handed the text
 * to the expression compiler, which read every integer SPELLING as a number and
 * accepted shapes php rejects outright.
 */
static sxi32 GenStateCompileStringOffset(
	ph7_gen_state *pGen,
	const char *zKey,
	const char *zKeyEnd,
	SyBlob *pOut,
	int bHeredoc
	)
{
	const char *z = zKey;
	int bNeg = 0;
	if( z >= zKeyEnd ){
		return GenStateOffsetSyntaxError(&(*pGen),z,zKeyEnd,0,bHeredoc);
	}
	if( z[0] == '$' ){
		/* "$name" -- the one offset php actually EVALUATES; pass it through */
		const char *zName = &z[1];
		if( zName >= zKeyEnd || !GEN_STRING_LABEL_START(zName[0]) ){
			return GenStateOffsetSyntaxError(&(*pGen),z,zKeyEnd,0,bHeredoc);
		}
		z = zName;
		GenStateSkipStringLabel(&z,zKeyEnd);
		if( z != zKeyEnd ){
			return GenStateOffsetSyntaxError(&(*pGen),z,zKeyEnd,1,bHeredoc);
		}
		SyBlobAppend(pOut,"[",sizeof(char));
		SyBlobAppend(pOut,zKey,(sxu32)(zKeyEnd - zKey));
		SyBlobAppend(pOut,"]",sizeof(char));
		return SXRET_OK;
	}
	if( z[0] == '-' ){
		bNeg = 1;
		z++;
	}
	if( z < zKeyEnd && GenStateIsBaseDigit((unsigned char)z[0],10) ){
		const char *zNum = z;
		z = GenStateScanOffsetNumber(z,zKeyEnd);
		if( z != zKeyEnd ){
			return GenStateOffsetSyntaxError(&(*pGen),z,zKeyEnd,1,bHeredoc);
		}
		/* "-0" is php's string key "-0", not the integer 0: zend negates a LONG
		 * num-string but spells a ZERO one back out as text. */
		if( GenStateOffsetIsCanonicalInt(zNum,zKeyEnd,bNeg) ){
			SyBlobAppend(pOut,"[",sizeof(char));
			SyBlobAppend(pOut,zKey,(sxu32)(zKeyEnd - zKey));
			SyBlobAppend(pOut,"]",sizeof(char));
		}else{
			SyBlobAppend(pOut,"['",sizeof(char)*2);
			SyBlobAppend(pOut,zKey,(sxu32)(zKeyEnd - zKey));
			SyBlobAppend(pOut,"']",sizeof(char)*2);
		}
		return SXRET_OK;
	}
	if( bNeg ){
		/* php's '-' takes a NUMBER and nothing else */
		return GenStateOffsetSyntaxError(&(*pGen),z,zKeyEnd,2,bHeredoc);
	}
	if( GEN_STRING_LABEL_START(z[0]) ){
		GenStateSkipStringLabel(&z,zKeyEnd);
		if( z != zKeyEnd ){
			return GenStateOffsetSyntaxError(&(*pGen),z,zKeyEnd,1,bHeredoc);
		}
		/* A bare word is the STRING key, never a constant */
		SyBlobAppend(pOut,"['",sizeof(char)*2);
		SyBlobAppend(pOut,zKey,(sxu32)(zKeyEnd - zKey));
		SyBlobAppend(pOut,"']",sizeof(char)*2);
		return SXRET_OK;
	}
	return GenStateOffsetSyntaxError(&(*pGen),z,zKeyEnd,0,bHeredoc);
}
/*
 * The literal piece of a double quoted/heredoc string being filled: its slot and
 * the instruction loading it, so the finished piece can share the slot its value
 * already has (GenStateStrPieceDone).
 */
typedef struct GenStrPiece GenStrPiece;
struct GenStrPiece
{
	sxu32 nIdx;    /* Constant slot being filled */
	sxu32 nInstr;  /* Its OP_LOADC */
	int bOpen;     /* A piece is being filled */
};
/*
 * Reserve a new constant for a double quoted/heredoc string.
 */
static ph7_value * GenStateNewStrObj(ph7_gen_state *pGen,sxi32 *pCount,GenStrPiece *pPiece)
{
	ph7_value *pConstObj;
	sxu32 nIdx = 0,nInstr = 0;
	/* Reserve a new constant */
	pConstObj = PH7_ReserveConstObj(pGen->pVm,&nIdx);
	if( pConstObj == 0 ){
		PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn->nLine,"PH7 engine is running out of memory");
		return 0;
	}
	(*pCount)++;
	PH7_MemObjInitFromString(pGen->pVm,pConstObj,0);
	/* Emit the load constant instruction */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,nIdx,0,&nInstr);
	pPiece->nIdx = nIdx;
	pPiece->nInstr = nInstr;
	pPiece->bOpen = 1;
	return pConstObj;
}
/*
 * The piece is complete: one slot per value, as for a quoted string -- an eval()
 * or include of the same code took a fresh one per piece on every compile. Done
 * before anything else reserves a slot (an interpolated expression), so a fresh
 * slot that turns out to be a duplicate is still the newest and goes back.
 */
static void GenStateStrPieceDone(ph7_gen_state *pGen,GenStrPiece *pPiece)
{
	sxu32 nIdx;
	if( !pPiece->bOpen ){
		return;
	}
	pPiece->bOpen = 0;
	nIdx = GenStateShareStrLiteral(&(*pGen),pPiece->nIdx);
	if( nIdx != pPiece->nIdx ){
		VmInstr *pInstr = PH7_VmGetInstr(pGen->pVm,pPiece->nInstr);
		if( pInstr && pInstr->iOp == PH7_OP_LOADC ){
			pInstr->iP2 = nIdx;
		}
	}
}
/*
 * Compile a double quoted/heredoc string.
 * According to the PHP language reference manual
 * Heredoc
 *  A third way to delimit strings is the heredoc syntax: <<<. After this operator, an identifier
 *  is provided, then a newline. The string itself follows, and then the same identifier again
 *  to close the quotation.
 *  The closing identifier must begin in the first column of the line. Also, the identifier must
 *  follow the same naming rules as any other label in PHP: it must contain only alphanumeric
 *  characters and underscores, and must start with a non-digit character or underscore.
 *  Warning
 *  It is very important to note that the line with the closing identifier must contain
 *  no other characters, except possibly a semicolon (;). That means especially that the identifier
 *  may not be indented, and there may not be any spaces or tabs before or after the semicolon.
 *  It's also important to realize that the first character before the closing identifier must
 *  be a newline as defined by the local operating system. This is \n on UNIX systems, including Mac OS X.
 *  The closing delimiter (possibly followed by a semicolon) must also be followed by a newline.
 *  If this rule is broken and the closing identifier is not "clean", it will not be considered a closing
 *  identifier, and PHP will continue looking for one. If a proper closing identifier is not found before
 *  the end of the current file, a parse error will result at the last line.
 *  Heredocs can not be used for initializing class properties.
 * Double quoted
 *  If the string is enclosed in double-quotes ("), PHP will interpret more escape sequences for special characters:
 *  Escaped characters Sequence 	Meaning
 *  \n linefeed (LF or 0x0A (10) in ASCII)
 *  \r carriage return (CR or 0x0D (13) in ASCII)
 *  \t horizontal tab (HT or 0x09 (9) in ASCII)
 *  \v vertical tab (VT or 0x0B (11) in ASCII)
 *  \e escape (ESC or 0x1B (27) in ASCII)
 *  \f form feed (FF or 0x0C (12) in ASCII)
 *  \\ backslash
 *  \$ dollar sign
 *  \" double-quote
 *  \[0-7]{1,3} 	the sequence of characters matching the regular expression is a character in octal notation,
 *      which silently overflows to fit in a byte (e.g. "\400" === "\000")
 *  \x[0-9A-Fa-f]{1,2} 	the sequence of characters matching the regular expression is a character in hexadecimal notation
 *  \u{[0-9A-Fa-f]+} 	the sequence of characters matching the regular expression is a Unicode codepoint,
 *      which will be output to the string as that codepoint's UTF-8 representation
 * As in single quoted strings, escaping any other character will result in the backslash being printed too.
 * (The PH7-ism "\oNNN" octal form is gone: a literal "\o" now round-trips like php 8.)
 * The most important feature of double-quoted strings is the fact that variable names will be expanded.
 * See string parsing for details.
 */
/* bHeredoc: php strips the backslash from '\"' only when '"' is the active
 * quote character; a heredoc has none, so '\"' stays verbatim there. */
/*
 * What php's parser wants after the `{$...` of an interpolation that never
 * closed, when it is a plain variable chain (`{$name`, `{$o->p`): the chain's
 * continuation, or a subscript's `]` when one is still open (`{$a[1`). 0 for
 * anything else, which is the expression compile's to judge. [zExpr,zEnd) is
 * what followed the `{`.
 */
static const char * GenStateCurlyChainTail(const char *zExpr,const char *zEnd)
{
	const char *zE = zEnd,*zC;
	while( zE > zExpr && (zE[-1] == ' ' || zE[-1] == '\t' || zE[-1] == '\n' || zE[-1] == '\r') ){
		zE--;
	}
	if( zExpr >= zE || zExpr[0] != '$' || &zExpr[1] >= zE ){
		return 0;
	}
	zC = &zExpr[1];
	while( zC < zE && zC[0] == '$' ){
		zC++;   /* `{$$name` */
	}
	if( zC < zE && zC[0] == '{' && zC[-1] == '$' ){
		/* `{${name}`: a variable named by an expression, then the chain */
		int iDepth = 0;
		while( zC < zE ){
			if( zC[0] == '{' ){
				iDepth++;
			}else if( zC[0] == '}' && --iDepth == 0 ){
				break;
			}
			zC++;
		}
		if( zC >= zE ){
			return 0;
		}
		zC++;
	}else if( zC >= zE || !GEN_STRING_LABEL_START(zC[0]) ){
		return 0;
	}
	for( ; zC < zE ; ){
		if( GEN_STRING_LABEL_PART(zC[0]) ){
			zC++;
		}else if( zC[0] == '-' && &zC[1] < zE && zC[1] == '>' ){
			zC += 2;
		}else if( zC[0] == '[' ){
			while( zC < zE && zC[0] != ']' ){
				zC++;
			}
			if( zC >= zE ){
				return "\"]\"";
			}
			zC++;
		}else if( zC[0] == '(' ){
			/* a call on the chain (`{$f("x")`), an open one wanting its `)` */
			int iDepth = 0;
			while( zC < zE ){
				if( zC[0] == '(' ){
					iDepth++;
				}else if( zC[0] == ')' && --iDepth == 0 ){
					break;
				}
				zC++;
			}
			if( zC >= zE ){
				return "\")\"";
			}
			zC++;
		}else{
			return 0;
		}
	}
	return "\"->\" or \"?->\" or \"[\"";
}
/*
 * ...and its sentence: the heredoc's closing label, on the marker's line, the
 * identifier php's parser meets there. zEnd is the body's end in the source,
 * the marker line after its line terminator.
 */
static sxi32 GenStateHeredocCurlyUnclosed(ph7_gen_state *pGen,const char *zEnd,const char *zTail)
{
	const char *z,*zLabel,*zLimit;
	SyString sLabel;
	sxu32 nLine;
	if( pGen->sHereSrc.zString ){
		/* an indented body: what follows it is in the source, not the copy */
		zEnd = pGen->sHereSrc.zString + pGen->sHereSrc.nByte;
	}
	z = zEnd;
	zLimit = zEnd + 512;   /* the marker is on the next line */
	if( z < zLimit && z[0] == '\r' ){
		z++;
	}
	if( z < zLimit && z[0] == '\n' ){
		z++;
	}
	while( z < zLimit && (z[0] == ' ' || z[0] == '\t') ){
		z++;
	}
	zLabel = z;
	while( z < zLimit && GEN_STRING_LABEL_PART(z[0]) ){
		z++;
	}
	SyStringInitFromBuf(&sLabel,zLabel,(sxu32)(z - zLabel));
	if( pGen->sHereSrc.zString ){
		const char *zScan;
		nLine = pGen->pIn->nLine + 1;
		for( zScan = pGen->sHereSrc.zString ; zScan < zLabel ; zScan++ ){
			if( zScan[0] == '\n' ){
				nLine++;
			}
		}
	}else{
		nLine = GenStateStringEscLine(&(*pGen),zLabel,1);
	}
	if( zTail ){
		return PH7_GenCompileError(&(*pGen),E_PARSE,nLine,
			"syntax error, unexpected identifier \"%z\", expecting %s",&sLabel,zTail);
	}
	return PH7_GenCompileError(&(*pGen),E_PARSE,nLine,"syntax error, unexpected identifier \"%z\"",&sLabel);
}
static sxi32 GenStateCompileString(ph7_gen_state *pGen,int bHeredoc)
{
	SyString *pStr = &pGen->pIn->sData; /* Raw token value */
	const char *zIn,*zCur,*zEnd;
	ph7_value *pObj = 0;
	GenStrPiece sPiece = {0,0,0};
	sxi32 iCons;
	sxi32 nInterp;   /* how many of iCons came from an interpolated EXPRESSION */
	sxi32 rc;
	/* Delimit the string */
	zIn  = pStr->zString;
	zEnd = &zIn[pStr->nByte];
	if( zIn >= zEnd ){
		/* Empty string: use the shared constant reserved at VM initialization.
		 * This avoids creating a new literal for every occurrence and keeps the
		 * literal table from growing when many "" literals appear in the source.
		 */
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,pGen->pVm->nEmptyStringIdx,0,0);
		return SXRET_OK;
	}
	if( SyByteFind(zIn,(sxu32)(zEnd-zIn),'\\',0) != SXRET_OK && SyByteFind(zIn,(sxu32)(zEnd-zIn),'$',0) != SXRET_OK ){
		/* Nothing to unescape and nothing to interpolate: the value IS the source,
		 * so the string shares the literal table a single-quoted one uses -- one
		 * slot per value, rather than one per compile of the unit. */
		sxu32 nIdx;
		if( GenStateFindLiteral(&(*pGen),pStr,&nIdx) != SXRET_OK ){
			pObj = PH7_ReserveConstObj(pGen->pVm,&nIdx);
			if( pObj == 0 ){
				PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn->nLine,"PH7 engine is running out of memory");
				return SXERR_ABORT;
			}
			PH7_MemObjInitFromString(pGen->pVm,pObj,pStr);
			if( pStr->nByte < 1024 ){
				/* the same bound the single-quoted door keeps */
				GenStateInstallLiteral(pGen,pObj,nIdx);
			}
		}
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,nIdx,0,0);
		return SXRET_OK;
	}
	zCur = 0;
	/* Compile the node */
	iCons = 0;
	nInterp = 0;
	for(;;){
		zCur = zIn;
		while( zIn < zEnd && zIn[0] != '\\'  ){
			if( zIn[0] == '{' && &zIn[1] < zEnd && zIn[1] == '$' ){
				break;
			}else if(zIn[0] == '$' && &zIn[1] < zEnd &&
				(GEN_STRING_LABEL_START(zIn[1]) || zIn[1] == '{') ){
					break;
			}
			zIn++;
		}
		if( zIn > zCur ){
			if( pObj == 0 ){
				pObj = GenStateNewStrObj(&(*pGen),&iCons,&sPiece);
				if( pObj == 0 ){
					return SXERR_ABORT;
				}
			}
			PH7_MemObjStringAppend(pObj,zCur,(sxu32)(zIn-zCur));
		}
		if( zIn >= zEnd ){
			break;
		}
		if( zIn[0] == '\\' ){
			const char *zPtr = 0;
			sxu32 n;
			zIn++;
			if( pObj == 0 ){
				pObj = GenStateNewStrObj(&(*pGen),&iCons,&sPiece);
				if( pObj == 0 ){
					return SXERR_ABORT;
				}
			}
			if( zIn >= zEnd ){
				/* Lone backslash at the very end of the body: php keeps it */
				PH7_MemObjStringAppend(pObj,"\\",sizeof(char));
				break;
			}
			n = sizeof(char); /* size of conversion */
			switch( zIn[0] ){
			case '$':
				/* Dollar sign */
				PH7_MemObjStringAppend(pObj,"$",sizeof(char));
				break;
			case '\\':
				/* A literal backslash */
				PH7_MemObjStringAppend(pObj,"\\",sizeof(char));
				break;
			case 'e':
				/* Escape (ESC) ASCII code 27 */
				PH7_MemObjStringAppend(pObj,"\x1b",sizeof(char));
				break;
			case 'f':
				/* Form-feed (FF)[ctrl+l] ASCII code 12 */
				PH7_MemObjStringAppend(pObj,"\f",sizeof(char));
				break;
			case 'n':
				/* Line feed(new line) (LF)[ctrl+j] ASCII code 10 */
				PH7_MemObjStringAppend(pObj,"\n",sizeof(char));
				break;
			case 'r':
				/* Carriage return (CR)[ctrl+m] ASCII code 13 */
				PH7_MemObjStringAppend(pObj,"\r",sizeof(char));
				break;
			case 't':
				/* Horizontal tab (HT)[ctrl+i] ASCII code 9 */
				PH7_MemObjStringAppend(pObj,"\t",sizeof(char));
				break;
			case 'v':
				/* Vertical tab(VT)[ctrl+k] ASCII code 11 */
				PH7_MemObjStringAppend(pObj,"\v",sizeof(char));
				break;
			case '"':
				if( bHeredoc ){
					/* No active quote char in a heredoc: php keeps \" verbatim */
					PH7_MemObjStringAppend(pObj,"\\\"",sizeof(char)*2);
				}else{
					/* Double quote */
					PH7_MemObjStringAppend(pObj,"\"",sizeof(char));
				}
				break;
			case '0': case '1': case '2': case '3':
			case '4': case '5': case '6': case '7': {
				/* \[0-7]{1,3}: a character in octal notation. A value above \377
				 * warns and wraps to the low byte, matching php 8. */
				int c = 0;
				char cOut;
				for( zPtr = zIn ; zPtr < &zIn[3*sizeof(char)] ; zPtr++ ){
					if( zPtr >= zEnd || zPtr[0] < '0' || zPtr[0] > '7' ){
						break;
					}
					c = c * 8 + (zPtr[0] - '0');
				}
				if( c > 0xFF ){
					SyString sSeq;
					SyStringInitFromBuf(&sSeq,zIn,(sxu32)(zPtr-zIn));
					/* php's E_COMPILE_WARNING (probe-verified against 8.5: hidden by
					 * `E_ALL & ~E_COMPILE_WARNING`, never offered to a user handler). */
					pGen->bScanDiag = 1;   /* (php's scanner says it, as it meets the string) */
					PH7_GenCompileError(&(*pGen),128 /* E_COMPILE_WARNING */,GenStateStringEscLine(&(*pGen),zIn,bHeredoc),
						"Octal escape sequence overflow \\%z is greater than \\377",&sSeq);
					pGen->bScanDiag = 0;
					c &= 0xFF;
				}
				cOut = (char)c; /* value byte, independent of host endianness */
				PH7_MemObjStringAppend(pObj,&cOut,sizeof(char));
				n = (sxu32)(zPtr-zIn);
				break;
			}
			case 'x':
				if( &zIn[1] < zEnd && SyisHex((unsigned char)zIn[1]) ){
					/* \x[0-9A-Fa-f]{1,2}: a character in hexadecimal notation */
					int c = SyHexToint(zIn[1]);
					char cOut;
					n += sizeof(char);
					if( &zIn[2] < zEnd && SyisHex((unsigned char)zIn[2]) ){
						c = (c << 4) + SyHexToint(zIn[2]);
						n += sizeof(char);
					}
					cOut = (char)c; /* value byte, independent of host endianness */
					PH7_MemObjStringAppend(pObj,&cOut,sizeof(char));
				}else{
					/* Not an escape: keep the backslash, as php does */
					PH7_MemObjStringAppend(pObj,"\\x",sizeof(char)*2);
				}
				break;
			case 'u':
				if( &zIn[1] < zEnd && zIn[1] == '{'
				 && !(&zIn[2] < zEnd && zIn[2] == '$') ){
					/* \u{codepoint}: UTF-8 encoding of the given codepoint (php 7+).
					 * php encodes surrogates verbatim, so the only invalid value
					 * is > U+10FFFF; malformed/empty braces are a compile error.
					 * "\u{$..." is excluded above: php treats it as a literal \u
					 * followed by {$...} curly interpolation. */
					sxu32 nCp = 0;
					zPtr = &zIn[2];
					while( zPtr < zEnd && SyisHex((unsigned char)zPtr[0]) ){
						if( nCp <= 0x10FFFF ){
							/* stop accumulating once out of range: keeps a long
							 * digit run from wrapping sxu32 */
							nCp = nCp * 16 + (sxu32)SyHexToint(zPtr[0]);
						}
						zPtr++;
					}
					if( zPtr == &zIn[2] || zPtr >= zEnd || zPtr[0] != '}' ){
						/* php's SCANNER refuses it: a parse error (a ParseError under an
						 * include or eval), not a compile fatal. Consume the malformed
						 * sequence so later errors are still reported. */
						rc = PH7_GenCompileError(&(*pGen),E_PARSE,GenStateStringEscLine(&(*pGen),zIn,bHeredoc),
							"Invalid UTF-8 codepoint escape sequence");
						if( rc == SXERR_ABORT ){
							return SXERR_ABORT;
						}
						n = (sxu32)(zPtr-zIn);
						if( zPtr < zEnd && zPtr[0] == '}' ){
							n += sizeof(char);
						}
						break;
					}
					n = (sxu32)(&zPtr[1]-zIn); /* 'u{...}' incl. closing brace */
					if( nCp > 0x10FFFF ){
						rc = PH7_GenCompileError(&(*pGen),E_PARSE,GenStateStringEscLine(&(*pGen),zIn,bHeredoc),
							"Invalid UTF-8 codepoint escape sequence: Codepoint too large");
						if( rc == SXERR_ABORT ){
							return SXERR_ABORT;
						}
						break;
					}
					{
						char zUtf[4];
						sxu8 *zOut = (sxu8 *)zUtf;
						SX_WRITE_UTF8(zOut,nCp);
						PH7_MemObjStringAppend(pObj,zUtf,(sxu32)(zOut-(sxu8 *)zUtf));
					}
				}else{
					/* Not an escape: keep the backslash, as php does */
					PH7_MemObjStringAppend(pObj,"\\u",sizeof(char)*2);
				}
				break;
			default:
				/* Unrecognized escape: keep the backslash, as php does.
				 * zIn[-1] is the backslash itself, so both bytes are contiguous
				 * in the source buffer — one batched append. */
				PH7_MemObjStringAppend(pObj,&zIn[-1],sizeof(char)*2);
				break;
			}
			/* Advance the stream cursor */
			zIn += n;
			continue;
		}
		/* an interpolation follows: the literal piece before it is complete */
		GenStateStrPieceDone(&(*pGen),&sPiece);
		pObj = 0;
		if( zIn[0] == '{' ){
			/* Curly syntax */
			const char *zExpr;
			sxi32 iNest = 1;
			zIn++;
			zExpr = zIn;
			/* Synchronize with the next closing curly braces */
			while( zIn < zEnd ){
				if( zIn[0] == '{' ){
					/* Increment nesting level */
					iNest++;
				}else if(zIn[0] == '}' ){
					/* Decrement nesting level */
					iNest--;
					if( iNest <= 0 ){
						break;
					}
				}
				zIn++;
			}
			if( zIn >= zEnd && bHeredoc && (pGen->pIn->nType & PH7_TK_UNTERM) == 0 ){
				/* `{$name` with no `}` before the heredoc's end: php's scanner reads
				 * on as code, past the body, and its parser meets the closing label
				 * as an identifier where the expression could still go on -- unless
				 * the expression itself was refused first (`{$a + 1`). */
				const char *zTail = GenStateCurlyChainTail(zExpr,zEnd);
				if( zTail == 0 ){
					sxu32 nErr = pGen->nErr;
					rc = GenStateProcessStringExpression(&(*pGen),
						GenStateStringEscLine(&(*pGen),zExpr,bHeredoc),zExpr,zIn,1);
					if( rc == SXERR_ABORT ){
						return SXERR_ABORT;
					}
					if( pGen->nErr > nErr ){
						return SXERR_SYNTAX;
					}
				}
				rc = GenStateHeredocCurlyUnclosed(&(*pGen),zEnd,zTail);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
			}
			/* Process the expression */
			rc = GenStateProcessStringExpression(&(*pGen),GenStateStringEscLine(&(*pGen),zExpr,bHeredoc),zExpr,zIn,1);
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			if( rc != SXERR_EMPTY ){
				++iCons;
				++nInterp;
			}
			if( zIn < zEnd ){
				/* Jump the trailing curly */
				zIn++;
			}
		}else{
			/*
			 * Simple syntax. php's simple "$var…" form is a LEXER rule, not an
			 * expression: it takes the variable name plus EXACTLY ONE accessor —
			 * "$var", "$var[offset]" or "$var->prop" — and stops there. Everything
			 * past that one accessor is literal text: a second subscript
			 * ("$o->p[0]" is the property then a literal "[0]"), a second arrow
			 * ("$o->p->q" is "$o->p" then a literal "->q"), any "::" at all
			 * ("$c::C" is the VALUE of $c then a literal "::C", never a class
			 * constant), and any "{…}" ("$x{'a'}" is $x then literal). Only the
			 * complex "{$expr}" form reaches those, and it is handled above.
			 *
			 * PHL used to loop here, greedily chaining accessors, so those four
			 * shapes silently answered something else than php on VALID source.
			 */
			const char *zExpr = zIn;
			int bSubscript = 0;
			/*
			 * "${...}" string interpolation (every form: ${name}, ${expr}, ${$x}) was
			 * DEPRECATED by php 8.2 in favor of the canonical "{$...}". PHL targets php's
			 * *non-deprecated* surface, so it is a hard parse error here — never silently
			 * rewritten. The canonical "{$var}" reaches this compiler by a different path
			 * and is unaffected. Checked before the scan: '{' is not an accessor, so the
			 * cursor would otherwise stop on the '$' and read the brace as literal text.
			 */
			if( &zIn[1] < zEnd && zIn[0] == '$' && zIn[1] == '{' ){
				PH7_GenCompileError(&(*pGen),E_PARSE,pGen->pIn->nLine,
					"syntax error, \"${\" string interpolation was removed in php 8.2, use \"{$...}\" instead");
				return SXERR_ABORT;
			}
			/* Jump leading dollars */
			while( zIn < zEnd && zIn[0] == '$' ){
				zIn++;
			}
			/* Variable name */
			GenStateSkipStringLabel(&zIn,zEnd);
			/* …then at most ONE accessor */
			if( zIn < zEnd && zIn[0] == '[' ){
				sxi32 iSquare = 1;
				bSubscript = 1;
				zIn++;
				while( zIn < zEnd ){
					if( zIn[0] == '[' ){
						iSquare++;
					}else if (zIn[0] == ']' ){
						iSquare--;
						if( iSquare <= 0 ){
							break;
						}
					}
					zIn++;
				}
				if( zIn < zEnd ){
					zIn++;
				}
			}else if( &zIn[2] < zEnd && zIn[0] == '-' && zIn[1] == '>'
				&& GEN_STRING_LABEL_START(zIn[2]) ){
				/* Member access operator '->'. php takes it only when a LABEL
				 * follows; with anything else -- a digit, a space, a '{', the end
				 * of the body -- the arrow is literal TEXT and the interpolation is
				 * just the variable. PHL swallowed the bare '->' and handed the
				 * compiler a dangling "$o->", fatalling
				 * "'->': Missing/Invalid member name" on source php RUNS. */
				zIn += 2;
				GenStateSkipStringLabel(&zIn,zEnd);
			}else if( &zIn[3] < zEnd && zIn[0] == '?' && zIn[1] == '-' && zIn[2] == '>'
				&& GEN_STRING_LABEL_START(zIn[3]) ){
				/* php 8.0 gave the simple syntax the NULLSAFE arrow on the same terms
				 * as '->': exactly one property name, taken only when a LABEL follows.
				 * Without it `"$o?->b"` cast the OBJECT to a string and appended four
				 * literal bytes -- an uncatchable "could not be converted to string"
				 * on source php runs. */
				zIn += 3;
				GenStateSkipStringLabel(&zIn,zEnd);
			}
			/*
			 * "$a[offset]" -- php parses a simple-syntax subscript with its OWN tiny
			 * grammar (zend's `encaps_var_offset`), never as an expression, so rewrite
			 * it into the equivalent php source and hand THAT to the compiler. PH7 fed
			 * the raw text straight in, which read every integer SPELLING as a number
			 * ("$a[007]" / "$a[0x1A]" / "$a[1_000]" / "$a[-0]" answered the integer
			 * keys 7/26/1000/0 where php reads the STRING keys "007"/"0x1A"/"1_000"/
			 * "-0"), read a non-ASCII bare word as a CONSTANT ("$a[\xc3\xa9]" raised
			 * "Undefined constant"), and quietly accepted every shape php rejects
			 * ("$a[ 0]", "$a[0 ]", "$a['x']", "$a[+1]", "$a[-$k]", "$a[[]", "$a[]").
			 */
			if( bSubscript ){
				const char *zBr = zExpr;
				SyBlob sSub;
				while( zBr < zIn && zBr[0] != '[' ){
					zBr++;
				}
				if( zIn <= zBr || zIn[-1] != ']' ){
					/* Unterminated: the body ended inside the brackets. php's offset
					 * grammar still runs over what is there -- its first bad token is
					 * the answer -- and an offset that is fine so far meets the END
					 * of the body where it wanted the ']'. zIn is one past the body,
					 * so it is never read. */
					SyBlobInit(&sSub,&pGen->pVm->sAllocator);
					rc = GenStateCompileStringOffset(&(*pGen),zBr < zIn ? &zBr[1] : zIn,zIn,&sSub,
						(bHeredoc ? 1 : 0) | 2);
					SyBlobRelease(&sSub);
					if( rc == SXRET_OK ){
						GenStateOffsetSyntaxError(&(*pGen),zIn,zIn,1,(bHeredoc ? 1 : 0) | 2);
					}
					return SXERR_ABORT;
				}
				SyBlobInit(&sSub,&pGen->pVm->sAllocator);
				SyBlobAppend(&sSub,zExpr,(sxu32)(zBr - zExpr));
				rc = GenStateCompileStringOffset(&(*pGen),&zBr[1],&zIn[-1],&sSub,bHeredoc);
				if( rc != SXRET_OK ){
					SyBlobRelease(&sSub);
					return SXERR_ABORT;
				}
				rc = GenStateProcessStringExpression(&(*pGen),GenStateStringEscLine(&(*pGen),zExpr,bHeredoc),
					(const char *)SyBlobData(&sSub),
					(const char *)SyBlobData(&sSub) + SyBlobLength(&sSub),0);
				SyBlobRelease(&sSub);
				if( rc == SXERR_ABORT ){
					return SXERR_ABORT;
				}
				if( rc != SXERR_EMPTY ){
					++iCons;
					++nInterp;
				}
				pObj = 0;
				continue;
			}
			/* Process the expression */
			rc = GenStateProcessStringExpression(&(*pGen),GenStateStringEscLine(&(*pGen),zExpr,bHeredoc),zExpr,zIn,0);
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			if( rc != SXERR_EMPTY ){
				++iCons;
				++nInterp;
			}
		}
		/* Invalidate the previously used constant */
		pObj = 0;
	}/*for(;;)*/
	GenStateStrPieceDone(&(*pGen),&sPiece);
	if( iCons > 1 ){
		/* Concatenate all compiled constants */
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_CAT,iCons,0,0,0);
	}else if( iCons == 1 && nInterp == 1 ){
		/* A string that is nothing but one interpolation ("$x") still has to
		 * PRODUCE A STRING. With no CAT to force the conversion the operand was
		 * left on the stack untouched, so `$s = "$x"` handed back $x's own type:
		 * "$arr" stayed an array (and skipped php's "Array to string conversion"
		 * warning), "$int" stayed an int, "$res" stayed a resource. */
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_CVT_STR,0,0,0,0);
	}
	/* Node successfully compiled */
	return SXRET_OK;
}
/*
 * Compile a double quoted string.
 *  See the block-comment above for more information.
 */
PH7_PRIVATE sxi32 PH7_CompileString(ph7_gen_state *pGen,sxi32 iCompileFlag)
{
	sxi32 rc;
	rc = GenStateCompileString(&(*pGen),0/*bHeredoc*/);
	SXUNUSED(iCompileFlag); /* cc warning */
	/* Compilation result */
	return rc;
}
/*
 * Compile a Heredoc string.
 *  See the block-comment above for more information.
 */
PH7_PRIVATE sxi32 PH7_CompileHereDoc(ph7_gen_state *pGen,sxi32 iCompileFlag)
{
	SyString sOrig, sStripped, sSaveSrc;
	sxi32 rc;
	rc = GenStateStripHeredocIndent(&(*pGen), &sStripped);
	if( rc != SXRET_OK ){
		return rc;
	}
	/* Temporarily swap in the dedented body so GenStateCompileString
	 * (which reads pGen->pIn->sData directly) sees the stripped content.
	 * Restore before returning so downstream code that references pIn is
	 * unaffected, including on the error path. */
	sOrig = pGen->pIn->sData;
	sSaveSrc = pGen->sHereSrc;   /* a heredoc nested in this one's interpolation */
	pGen->pIn->sData = sStripped;
	pGen->sHereSrc = sOrig;
	rc = GenStateCompileString(&(*pGen),1/*bHeredoc*/);
	pGen->sHereSrc = sSaveSrc;
	pGen->pIn->sData = sOrig;
	SXUNUSED(iCompileFlag); /* cc warning */
	return rc;
}
/*
 * Compile an array entry whether it is a key or a value.
 *  Notes on array entries.
 *  According to the PHP language reference manual
 *  An array can be created by the array() language construct.
 *  It takes as parameters any number of comma-separated key => value pairs.
 *  array(  key =>  value
 *    , ...
 *    )
 *  A key may be either an integer or a string. If a key is the standard representation
 *  of an integer, it will be interpreted as such (i.e. "8" will be interpreted as 8, while
 *  "08" will be interpreted as "08"). Floats in key are truncated to integer.
 *  The indexed and associative array types are the same type in PHP, which can both
 *  contain integer and string indices.
 *  A value can be any PHP type.
 *  If a key is not specified for a value, the maximum of the integer indices is taken
 *  and the new key will be that value plus 1. If a key that already has an assigned value
 *  is specified, that value will be overwritten.
 */
PH7_PRIVATE sxi32 GenStateCompileArrayEntry(
	ph7_gen_state *pGen, /* Code generator state */
	SyToken *pIn,        /* Token stream */
	SyToken *pEnd,       /* End of the token stream */
	sxi32 iFlags,        /* Compilation flags */
	sxi32 (*xValidator)(ph7_gen_state *,ph7_expr_node *) /* Expression tree validator callback */
	)
{
	SyToken *pTmpIn,*pTmpEnd;
	sxi32 rc;
	/* Swap token stream */
	SWAP_DELIMITER(pGen,pIn,pEnd);
	/* Compile the expression*/
	rc = PH7_CompileExpr(&(*pGen),iFlags,xValidator);
	/* Restore token stream */
	RE_SWAP_DELIMITER(pGen);
	return rc;
}
/*
 * Expression tree validator callback for the 'array' language construct.
 * Return SXRET_OK if the tree is valid. Any other return value indicates
 * an invalid expression tree and this function will generate the appropriate
 * error message.
 * See the routine responible of compiling the array language construct
 * for more inforation.
 */
static sxi32 GenStateArrayNodeValidator(ph7_gen_state *pGen,ph7_expr_node *pRoot)
{
	/* `array(&$x)` is a full write target in php, call included: `[&f()]` is its
	 * "Can't use function return value in write context", not the
	 * reference-returning-function exemption `$r =& f()` gets. A nullsafe chain
	 * here takes the WRITE wording too, not the reference one — php never asks
	 * `zend_assert_not_short_circuited` on an array entry. */
	sxi32 rc;
	if( pRoot && pRoot->pOp && pRoot->pOp->iOp == EXPR_OP_SUBSCRIPT
	 && SySetUsed(&pRoot->aNodeArgs) < 1 ){
		/* `[&$a[]]`: an APPEND has nothing to take a reference OF, and php asks
		 * that before anything else about the base — so `[&f()[]]` is this and not
		 * the call refusal. PHL ran the whole thing. */
		rc = PH7_GenCompileError(&(*pGen),E_ERROR,
			pRoot->pStart ? pRoot->pStart->nLine : 0,"Cannot use [] for reading");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
	}
	rc = GenStateWriteTargetCheck(&(*pGen),pRoot,PH7_WTC_THISSRC);
	if( rc != SXRET_OK ){
		return rc;
	}
	if( PH7_ExprNodeIsThis(pRoot) ){
		/* php has no slot to point at here, so `[&$this]` COPIES: `$a[0] = 5`
		 * through the entry leaves `$this` an object. Tell the caller not to
		 * emit the reference load. */
		pGen->bRefElemIsThis = 1;
	}
	if( pRoot->pOp ){
		if( pRoot->pOp->iOp != EXPR_OP_SUBSCRIPT /* $a[] */ &&
			pRoot->pOp->iOp != EXPR_OP_FUNC_CALL /* function() [Symisc extension: i.e: array(&foo())] */
			&& pRoot->pOp->iOp != EXPR_OP_ARROW /* -> */ && pRoot->pOp->iOp != EXPR_OP_DC /* :: */){
			/* Unexpected expression */
			rc = PH7_GenSyntaxError(&(*pGen),pRoot->pStart,"\"->\" or \"?->\" or \"[\"");
			if( rc != SXERR_ABORT ){
				rc = SXERR_INVALID;
			}
		}else if( pRoot->pOp->iOp == EXPR_OP_DC && pRoot->pRight && pRoot->pRight->pOp == 0
		 && pRoot->pRight->xCode != PH7_CompileVariable ){
			/* `[ & A::B ]`: a class constant is no variable either, and php's
			 * parser wants the token after it to go on */
			rc = PH7_GenSyntaxError(&(*pGen),pRoot->pRight->pEnd < pGen->pEnd ? pRoot->pRight->pEnd : 0,
				"\"->\" or \"?->\" or \"[\"");
			if( rc != SXERR_ABORT ){
				rc = SXERR_INVALID;
			}
		}
	}else if( pRoot->xCode != PH7_CompileVariable ){
		if( pRoot->xCode == PH7_CompileLiteral || pRoot->xCode == PH7_CompileSimpleString || pRoot->xCode == PH7_CompileString
		 || pRoot->xCode == PH7_CompileNowDoc || pRoot->xCode == PH7_CompileHereDoc
		 || pRoot->xCode == PH7_CompileShortArray || pRoot->xCode == PH7_CompileArray ){
			/* `[ & A ]`, `[ & "s" ]`: a name or a literal opens a variable php's
			 * parser is still reading, and the token after it wants it to go on */
			rc = PH7_GenSyntaxError(&(*pGen),pRoot->pEnd < pGen->pEnd ? pRoot->pEnd : 0,"\"->\" or \"?->\" or \"[\"");
		}else{
			/* Unexpected expression */
			rc = PH7_GenSyntaxError(&(*pGen),pRoot->pStart,0);
		}
		if( rc != SXERR_ABORT ){
			rc = SXERR_INVALID;
		}
	}
	return rc;
}
/*
 * A `=>` after a by-ref entry's variable (`[ & $x => 2 ]`, `[ 1 => & $y => 3 ]`):
 * php's grammar ends the element at `& variable`, so it reads the variable
 * from pStart and names the token that stops it -- the `=>` at pArrow, wanting
 * the variable to go on, unless a token before it was refused first.
 */
static sxi32 GenStateByRefBeforeArrow(ph7_gen_state *pGen,SyToken *pStart,SyToken *pArrow)
{
	sxu32 nErr = pGen->nErr;
	sxi32 rc;
	if( PH7_ExprByRefOperandRefused(pStart,pArrow) ){
		return PH7_GenSyntaxError(&(*pGen),pStart,0);
	}
	pGen->nParseOnly++;
	rc = GenStateCompileArrayEntry(&(*pGen),pStart,pArrow,EXPR_FLAG_RDONLY_LOAD,GenStateArrayNodeValidator);
	pGen->nParseOnly--;
	if( rc != SXERR_ABORT && pGen->nErr == nErr ){
		rc = PH7_GenSyntaxError(&(*pGen),pArrow,"\"->\" or \"?->\" or \"[\"");
	}
	return rc;
}
/*
 * Find the top-level '=>' (PH7_TK_ARRAY_OP) that separates an array/list entry's
 * key from its value within [pStart,pEnd). The scan skips any '=>' nested inside
 * brackets/parens/braces, inside an arrow-function signature (fn(...) =>), or
 * inside a match() {...} arm — none of which are key/value separators. Returns a
 * pointer to the '=>' token, or pEnd if the entry has no top-level separator.
 */
PH7_PRIVATE SyToken * GenStateFindTopLevelArrow(SyToken *pStart,SyToken *pEnd)
{
	SyToken *pCur = pStart;
	sxi32 iNest = 0;
	/* An entry that STARTS with a bare `yield` owns the FIRST '=>' after it:
	 * php's grammar gives `yield expr => expr` to the yield, so `[yield 1 => 2]`
	 * is ONE element (the yield's own result) keyed by nothing, and the generator
	 * yields key 1 value 2. Reading that '=>' as the entry separator instead built
	 * `[(yield 1) => 2]` — a different array AND a different yielded pair, in
	 * silence. A SECOND top-level '=>' is the entry separator again, which is what
	 * makes `[yield 1 => 2 => 3]` parse. `yield from` takes an iterable and never a
	 * pair, so its entry keeps the ordinary rule. */
	/* Every such yield owns one: in `yield 1 => yield 2 => 3` the second yield,
	 * sitting in the first one's value, takes the second '=>' -- so a yield's own
	 * operand that is itself `yield k => v` has no key to split off at all, and
	 * `yield yield 1 => 2` yields 1 => 2 inside a bare yield. */
	sxu32 nYieldOwed = 0;
	while( pCur < pEnd ){
		if( (pCur->nType & PH7_TK_ARRAY_OP) && iNest <= 0 ){
			if( nYieldOwed > 0 ){
				nYieldOwed--;
				pCur++;
				continue;
			}
			return pCur;
		}
		if( iNest == 0 && (pCur->nType & PH7_TK_KEYWORD)
		 && (sxu32)SX_PTR_TO_INT(pCur->pUserData) == PH7_TKWRD_YIELD
		 && !(&pCur[1] < pEnd && (pCur[1].nType & PH7_TK_ID)
			&& pCur[1].sData.nByte == 4
			&& SyStrnicmp(pCur[1].sData.zString, "from", 4) == 0)
		 /* ...and only with a key: `[yield => 1]` is a bare yield keyed to 1 */
		 && !(&pCur[1] < pEnd && (pCur[1].nType & PH7_TK_ARRAY_OP)) ){
			nYieldOwed++;
		}
		/* Arrow function (PHP 7.4): 'fn(...) =>' or 'static fn(...) =>'.
		 * The '=>' inside an arrow function introduces the expression body,
		 * not an entry separator. Skip past the signature.
		 */
		if( iNest == 0 && (pCur->nType & PH7_TK_KEYWORD) ){
			sxu32 nKw = (sxu32)SX_PTR_TO_INT(pCur->pUserData);
			SyToken *pFn = pCur;
			/* Only a real `[static] fn[&](` opens an arrow function; `$fn`,
			 * `C::fn` and friends are plain names whose '=>' IS the separator. */
			if( PH7_TokenOpensArrowFunc(pStart,pCur,pEnd) ){
				if( nKw == PH7_TKWRD_STATIC ){
					pFn = &pCur[1];
				}
				pCur = pFn + 1; /* past 'fn' */
				if( pCur < pEnd && (pCur->nType & PH7_TK_AMPER) ){
					pCur++;
				}
				if( pCur < pEnd && (pCur->nType & PH7_TK_LPAREN) ){
					pCur++;
					PH7_DelimitNestedTokens(pCur,pEnd,
						PH7_TK_LPAREN,PH7_TK_RPAREN,&pCur);
					if( pCur < pEnd ){
						pCur++;
					}
				}
				if( pCur < pEnd && (pCur->nType & PH7_TK_COLON) ){
					pCur++;
					if( pCur < pEnd && (pCur->nType & PH7_TK_OP)
						&& pCur->sData.nByte == 1
						&& pCur->sData.zString[0] == '?' ){
						pCur++;
					}
					if( pCur < pEnd
						&& (pCur->nType & (PH7_TK_KEYWORD|PH7_TK_ID)) ){
						pCur++;
					}
				}
				/* The rest of the entry is the arrow-function body — no outer
				 * key to extract. */
				return pEnd;
			}
			/* Match expression (PHP 8.0): the '=>' inside match arms is not an
			 * entry separator. Skip past the full match span. */
			if( nKw == PH7_TKWRD_MATCH ){
				pCur++; /* past 'match' */
				if( pCur < pEnd && (pCur->nType & PH7_TK_LPAREN) ){
					pCur++;
					PH7_DelimitNestedTokens(pCur,pEnd,
						PH7_TK_LPAREN,PH7_TK_RPAREN,&pCur);
					if( pCur < pEnd ){
						pCur++;
					}
				}
				if( pCur < pEnd && (pCur->nType & PH7_TK_OCB) ){
					pCur++;
					PH7_DelimitNestedTokens(pCur,pEnd,
						PH7_TK_OCB,PH7_TK_CCB,&pCur);
					if( pCur < pEnd ){
						pCur++;
					}
				}
				continue;
			}
		}
		if( pCur->nType & (PH7_TK_LPAREN/*'('*/|PH7_TK_OSB/*'['*/|PH7_TK_OCB/*'{'*/) ){
			iNest++;
		}else if( pCur->nType & (PH7_TK_RPAREN/*')'*/|PH7_TK_CSB/*']'*/|PH7_TK_CCB/*'}'*/) ){
			/* Don't worry about mismatched brackets here, the expression
			 * parser will shortly detect any syntax error. */
			iNest--;
		}
		pCur++;
	}
	return pEnd;
}
/*
 * Can this run of tokens RUN anything?
 *
 * The array literal is compiled entry by entry off the raw token stream -- there is no
 * expression tree to ask -- so the question GenStateArgRunsCode answers for a call's
 * arguments is answered here from the tokens. Only two shapes read without running: a
 * plain `$name`, and one literal or constant token. A bare identifier is a constant
 * lookup, which is a table read in php too. Everything else -- an operator, a call, a
 * subscript, an interpolated string -- either writes or hands control to something that
 * can, and is answered YES so the entries already pushed are copied first.
 */
static int GenStateArrayEntryRunsCode(SyToken *pStart,SyToken *pEnd)
{
	sxu32 nTok = (sxu32)(pEnd - pStart);
	if( nTok == 2 ){
		return !((pStart[0].nType & PH7_TK_DOLLAR)
		      && (pStart[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)));
	}
	if( nTok == 1 ){
		return (pStart[0].nType
			& (PH7_TK_NUM|PH7_TK_ID|PH7_TK_KEYWORD|PH7_TK_SSTR|PH7_TK_NOWDOC)) == 0;
	}
	return 1;
}
/*
 * Can this run of tokens leave a VIEW of storage user code can still write to?
 *
 * Every spelling that reads writable storage -- a variable, an element, a property, a
 * static property -- carries a `$`. A constant, a class constant, an enum case and a
 * literal are immutable, and a call hands back a value of its own; none of those can be
 * written under an entry that is already pushed, so a literal-only list pays nothing.
 */
static int GenStateArrayEntryMayAlias(SyToken *pStart,SyToken *pEnd)
{
	while( pStart < pEnd ){
		if( pStart->nType & PH7_TK_DOLLAR ){
			return 1;
		}
		pStart++;
	}
	return 0;
}
/*
 * Is this key a plain `$name` -- a php CV, which the element insert reads itself
 * after the value? `$this` and the superglobals are fetched by an instruction of
 * their own, before the value, as any other expression.
 */
static int GenStateArrayKeyIsPlainVar(SyToken *pStart,SyToken *pEnd)
{
	static const char *azFetched[] = { "this","GLOBALS","_GET","_POST","_COOKIE","_SERVER",
		"_ENV","_REQUEST","_FILES","_SESSION" };
	sxu32 i;
	if( pEnd - pStart != 2 || (pStart[0].nType & PH7_TK_DOLLAR) == 0
	 || (pStart[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD)) == 0 ){
		return 0;
	}
	for( i = 0 ; i < sizeof(azFetched)/sizeof(azFetched[0]) ; i++ ){
		sxu32 nLen = (sxu32)SyStrlen(azFetched[i]);
		if( pStart[1].sData.nByte == nLen && SyMemcmp(pStart[1].sData.zString,azFetched[i],nLen) == 0 ){
			return 0;
		}
	}
	return 1;
}
/*
 * Compile the body of an array literal (shared by array() and short syntax []).
 * Assumes pGen->pIn points to the first content token and pGen->pEnd points
 * one past the last content token (i.e. the delimiters have been excluded).
 */
/* Is the key [pKey,pEnd) one literal that is an int or a string with nothing to
 * interpolate -- a key no insert can refuse, warn or deprecate for? */
static int GenStateArrayKeyIsPlainLiteral(SyToken *pKey,SyToken *pEnd)
{
	if( &pKey[1] != pEnd ){
		return 0;
	}
	if( pKey->nType & (PH7_TK_INTEGER|PH7_TK_SSTR) ){
		return 1;
	}
	if( pKey->nType & PH7_TK_DSTR ){
		sxu32 nPos;
		return SyByteListFind(pKey->sData.zString,pKey->sData.nByte,"$\\",&nPos) != SXRET_OK;
	}
	return 0;
}
static sxi32 GenStateCompileArrayBody(ph7_gen_state *pGen)
{
	sxi32 (*xValidator)(ph7_gen_state *,ph7_expr_node *); /* Expression tree validator callback */
	SyToken *pKey,*pCur;
	sxi32 iEmitRef = 0;
	sxi32 iSpread = 0;
	sxi32 nPair = 0;
	sxi32 rc;
	/* An entry already pushed BORROWS its source's string bytes, so a later entry that
	 * runs code -- an assignment, a call, `++` -- writes through it: `[$x, $x = 'second']`
	 * gave element 0 the assignment's bytes read through the old length ("secon"), and
	 * `[$x => 1, ($x = 'new') => 2]` gave both entries the same KEY and lost one of them.
	 * php builds each element where it is written and never sees the later write. So make
	 * everything pushed so far private before compiling an entry that can run something --
	 * only when something pushed can actually be a view, which a literal-only list never
	 * is. */
	sxi32 nPushed = 0;   /* stack slots this literal has pushed */
	sxu32 nValFirst = 0; /* where the entry's value starts in the bytecode */
	SyToken *pLateKey = 0; /* a plain-variable key, compiled behind its value */
	int bAliasable = 0;  /* ...and whether any of them can be a view of live storage */
	sxu32 nLitFirst = PH7_VmInstrLength(pGen->pVm);   /* where the literal starts */
	sxu32 nErrBefore = pGen->nErr;
	sxu32 nBadLine = 0;  /* the first spread that folded to a non-array, if any */
	char zBadGiven[64];
	SyToken *pLastElem = 0; /* the first token of the element compiled last */
	SyToken *pKeyTok = 0;   /* this pair's explicit key, when it is no plain literal */
	SyToken *pValTok = 0;   /* ...and the first token of its value */
	zBadGiven[0] = 0;
	xValidator = 0;
	for(;;){
		/* Jump leading commas. Exactly ONE separates two entries; a second one (or a comma
		 * at the very start) means an EMPTY element, which php rejects outright — PH7 just
		 * skipped them, so `array(,)` and `array(1,,2)` compiled silently. A TRAILING comma
		 * is legal and is handled by the loop exiting on the next pass. */
		{
			int nSkip = 0;
			while( pGen->pIn < pGen->pEnd && (pGen->pIn->nType & PH7_TK_COMMA) ){
				if( (nSkip > 0 || nPair < 1) && PH7_GenOperandGroupRefused(pGen,pGen->pIn,&rc) ){
					/* `[1, #[A], 2]`: an empty element holding only a group */
					return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
				}
				nSkip++;
				pGen->pIn++;
			}
			if( pGen->pIn >= pGen->pEnd && (nSkip > 0 || nPair < 1) && PH7_GenOperandGroupRefused(pGen,0,&rc) ){
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;   /* `[1, #[A]]`, `[#[A]]` */
			}
			if( nSkip > 1 || (nSkip > 0 && nPair < 1) ){
				/* php raises it compiling the elements, on the line the element
				 * before the hole left current (its first token); a hole that
				 * leads the literal has its own */
				rc = PH7_GenCompileError(&(*pGen),E_ERROR,
					pLastElem ? pLastElem->nLine : pGen->pIn[-1].nLine,
					"Cannot use empty array elements in arrays");
				if( rc == SXERR_ABORT ){
					return SXERR_ABORT;
				}
				if( pGen->nParseOnly == 0 ){
					if( pGen->bFatalHeld && pGen->pIn < pGen->pEnd ){
						/* php refuses it compiling, once the file parsed: the rest of
						 * the literal is read for its syntax, and an error there is
						 * php's answer instead (`[ , 1 2 ]` is the 2) */
						pGen->bFatalArmed = 1;
						const SyToken *pCloser = PH7_ExprTokenInStream(pGen,pGen->pEnd);
						const char *zClose = (pCloser && (pCloser->nType & PH7_TK_RPAREN)) ? "\")\"" : "\"]\"";
						SyToken *pArrow, *pUpTo = pGen->pEnd;
						sxi32 nDepth = 0;
						for( pArrow = pGen->pIn ; pArrow < pGen->pEnd ; pArrow++ ){
							/* (an element opening on `=>`, `[ , => 2 ]`, is php's error
							 * at it, once the elements before it have read) */
							if( pArrow->nType & (PH7_TK_LPAREN|PH7_TK_OSB|PH7_TK_OCB) ){
								nDepth++;
							}else if( pArrow->nType & (PH7_TK_RPAREN|PH7_TK_CSB|PH7_TK_CCB) ){
								nDepth--;
							}else if( nDepth == 0 && (pArrow->nType & PH7_TK_ARRAY_OP)
							       && (pArrow == pGen->pIn || (pArrow[-1].nType & PH7_TK_COMMA)) ){
								pUpTo = pArrow;
								break;
							}
						}
						rc = pGen->pIn < pUpTo ? PH7_GenProbeListElements(&(*pGen),pGen->pIn,pUpTo,
							PH7_PROBE_SPLIT_COMMA|PH7_PROBE_SPLIT_ARROW,zClose) : SXRET_OK;
						if( rc == SXRET_OK && pUpTo < pGen->pEnd ){
							rc = PH7_GenSyntaxError(&(*pGen),pUpTo,zClose);
						}
						if( rc == SXERR_ABORT ){
							return SXERR_ABORT;
						}
					}
					return SXRET_OK;
				}
				/* Read for its syntax alone: php's parser takes the empty element
				 * (a list() may hold one) and reads on -- `[ , { ]` is its `{` */
			}
		}
		pCur = pGen->pIn;
		if( SXRET_OK != PH7_GetNextExpr(pGen->pIn,pGen->pEnd,&pGen->pIn) ){
			/* No more entry to process */
			break;
		}
		if( pCur >= pGen->pIn ){
			continue;
		}
		pLastElem = pCur;
		/* Compile the key if available */
		pKey = pCur;
		pCur = GenStateFindTopLevelArrow(pCur,pGen->pIn);
		rc = SXERR_EMPTY;
		if( pCur < pGen->pIn ){
			if( pKey == pCur ){
				/* `array( => 2)`: the entry STARTS with '=>', so it has no key. php rejects
				 * it; PH7 warned about a "Missing entry key" and compiled on, accepting
				 * source php refuses. (The `else if` below could never see this: the arrow
				 * IS found here, so control never reached it.)
				 * php names the literal's own closer, so short syntax expects ']'. */
				const char *zClose = (pGen->pEnd && (pGen->pEnd->nType & PH7_TK_CSB))
					? "\"]\"" : "\")\"";
				rc = PH7_GenSyntaxError(&(*pGen),pCur,zClose);
				if( rc == SXERR_ABORT ){
					return SXERR_ABORT;
				}
				return SXRET_OK;
			}
			if( (pKey->nType & PH7_TK_AMPER) && &pKey[1] < pCur ){
				/* `[ & $x => 2 ]`: a by-ref entry is a whole element too, no key */
				rc = GenStateByRefBeforeArrow(&(*pGen),&pKey[1],pCur);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
			}
			if( pKey->nType & PH7_TK_ELLIPSIS ){
				/* `[ ... $b => 2 ]`: a spread is a whole element, no key -- php names
				 * the `=>` wanting the literal's closer, once the operand has read */
				const char *zClose = (pGen->pEnd && (pGen->pEnd->nType & PH7_TK_CSB))
					? "\"]\"" : "\")\"";
				rc = &pKey[1] < pCur ? PH7_GenProbeExprSyntax(&(*pGen),&pKey[1],pCur,zClose) : SXRET_OK;
				if( rc == SXRET_OK ){
					rc = PH7_GenSyntaxError(&(*pGen),pCur,&pKey[1] < pCur ? zClose : 0);
				}
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
			}
			if( &pCur[1] >= pGen->pIn ){
				/* `array(1 => )`: php names the token that SHOULD have started the value —
				 * the next entry's ',' (`[1 => , 2]`), or the ')' or ']' closing the
				 * literal — not the '=>' it just read. Passing 0 makes the helper reach
				 * for the token past this entry's slice. The key is read before it
				 * (`[ "k" 2 => , 3 ]` is the `2`). */
				const char *zClose = (pGen->pEnd && (pGen->pEnd->nType & PH7_TK_CSB))
					? "\"]\"" : "\")\"";
				rc = PH7_GenProbeExprSyntax(&(*pGen),pKey,pCur,zClose);
				if( rc != SXRET_OK ){
					return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
				}
				rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn < pGen->pEnd ? pGen->pIn : 0,0);
				if( rc == SXERR_ABORT ){
					return SXERR_ABORT;
				}
				return SXRET_OK;
			}
			/* Compile the expression holding the key. A plain variable is php's CV
			 * operand: ADD_ARRAY_ELEMENT reads it itself, AFTER the value ran, so it
			 * is compiled behind the value (below). */
			pLateKey = GenStateArrayKeyIsPlainVar(pKey,pCur) ? pKey : 0;
			pKeyTok = GenStateArrayKeyIsPlainLiteral(pKey,pCur) ? 0 : pKey;
			if( pLateKey ){
				pCur++; /* Jump the '=>' operator */
				goto KeyDone;
			}
			if( nPushed > 0 && bAliasable && GenStateArrayEntryRunsCode(pKey,pCur) ){
				PH7_VmEmitInstr(pGen->pVm,PH7_OP_SNAPSHOT,nPushed,0,0,0);
			}
			bAliasable = bAliasable || GenStateArrayEntryMayAlias(pKey,pCur);
			rc = GenStateCompileArrayEntry(&(*pGen),pKey,pCur,
				EXPR_FLAG_RDONLY_LOAD/*Do not create the variable if inexistant*/,0);
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			nPushed++;
			pCur++; /* Jump the '=>' operator */
		}else{
			/* Reset back the cursor and point to the entry value */
			pCur = pKey;
		}
KeyDone:
		if( rc == SXERR_EMPTY && pLateKey == 0 ){
			/* No key given: load the nil, TAGGED so LOAD_MAP knows this is an absent key
			 * (auto-index) rather than an explicit `null =>` one, which php deprecates. */
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,PH7_LOADC_NOKEY,0 /* nil index */,0,0);
			nPushed++;
		}
		if( pCur->nType & PH7_TK_AMPER /*'&'*/){
			/* Insertion by reference, [i.e: $a = array(&$x);] */
			xValidator = GenStateArrayNodeValidator; /* Only variable are allowed */
			iEmitRef = 1;
			pCur++; /* Jump the '&' token */
			if( pCur >= pGen->pIn ){
				/* Missing value */
				/* php reports the token that actually stopped it (`array(&)` -> the
				 * ')'), not a hand-written "missing referenced variable" fatal. */
				rc = PH7_GenSyntaxError(&(*pGen),pCur < pGen->pIn ? pCur : 0,0);
				if( rc == SXERR_ABORT ){
					return SXERR_ABORT;
				}
				return SXRET_OK;
			}
			if( PH7_ExprByRefOperandRefused(pCur,pGen->pIn) ){
				/* `[ & -1 ]`, `[ & clone $x ]`: no variable opens there, and php
				 * names the token */
				rc = PH7_GenSyntaxError(&(*pGen),pCur,0);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
			}
			if( GenStateFindTopLevelArrow(pCur,pGen->pIn) < pGen->pIn ){
				/* `[ 1 => & $y => 3 ]`: the by-ref value is the element's end */
				rc = GenStateByRefBeforeArrow(&(*pGen),pCur,GenStateFindTopLevelArrow(pCur,pGen->pIn));
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
			}
		}
		if( pCur < pGen->pIn && (pCur->nType & PH7_TK_KEYWORD) && SX_PTR_TO_INT(pCur->pUserData) == PH7_TKWRD_LIST
		 && &pCur[1] < pGen->pIn && (pCur[1].nType & PH7_TK_LPAREN) ){
			/* `[ list ( $b ) { ]`: a list() entry is a whole pair to php's grammar,
			 * and a token after its `)` wants the literal's closer */
			SyToken *pClose = 0;
			PH7_DelimitNestedTokens(&pCur[2],pGen->pIn,PH7_TK_LPAREN,PH7_TK_RPAREN,&pClose);
			if( pClose < pGen->pIn && &pClose[1] < pGen->pIn
			 && !((pClose[1].nType & PH7_TK_OP) && pClose[1].pUserData
			   && ((const ph7_expr_op *)pClose[1].pUserData)->iOp == EXPR_OP_ASSIGN) ){
				/* (`[ list($b) = $v ]` is an assignment entry) */
				rc = PH7_GenSyntaxError(&(*pGen),&pClose[1],(pGen->pEnd && (pGen->pEnd->nType & PH7_TK_CSB))
					? "\"]\"" : "\")\"");
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
			}
		}
		/* Detect array unpack: '...$expr' as the entry value (PHP 7.4+, with
		 * string-key support since PHP 8.1). The parser strips the '...' inside
		 * ExprExtractNode; we only need to know it's there so we can emit
		 * PH7_OP_FLAG_SPREAD after the value, instructing LOAD_MAP to merge the
		 * resulting hashmap rather than insert it as a scalar entry. */
		iSpread = (pCur < pGen->pIn && (pCur->nType & PH7_TK_ELLIPSIS)) ? 1 : 0;
		if( iSpread && rc == SXERR_EMPTY && !iEmitRef && &pCur[1] >= pGen->pIn ){
			/* `[...]`, `[1, ...]`: the spread wants its operand, and php names the
			 * token in its place -- the next entry's comma or the closer */
			rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn < pGen->pEnd ? pGen->pIn : 0,0);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
		}
		if( iSpread && (rc != SXERR_EMPTY || iEmitRef) ){
			/* '[k => ...$a]' and '[&...$a]' are syntax errors in PHP — the
			 * '...' token cannot follow either '=>' or '&' inside an array
			 * literal. Emit the same Parse-error wording PHP uses so the
			 * output is engine-portable. */
			rc = PH7_GenCompileError(&(*pGen),E_PARSE,pCur->nLine,
				"syntax error, unexpected token \"...\"");
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			return SXRET_OK;
		}
		/* Compile indice value. A BY-REF element (`'k' => &$a[$i]`) is an
		 * lvalue: php VIVIFIES a missing subscript when a reference is taken,
		 * so compile it in write context (LOAD_IDX iP2=1, create-if-missing)
		 * instead of a read-only load — which also keeps the undefined-key
		 * warning (a read-only diagnostic) from false-firing here. A missing
		 * PROPERTY (`[&$o->p]`) is created the same way (EXPR_FLAG_MEMBER_REFSRC). */
		pGen->bRefElemIsThis = 0;
		if( nPushed > 0 && bAliasable && GenStateArrayEntryRunsCode(pCur,pGen->pIn) ){
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_SNAPSHOT,nPushed,0,0,0);
		}
		bAliasable = bAliasable || GenStateArrayEntryMayAlias(pCur,pGen->pIn);
		nValFirst = PH7_VmInstrLength(pGen->pVm);
		pValTok = pCur;
		{
			/* a by-reference entry is a `variable` to the end: a token that cannot
			 * go on with it wants its dereference, not the literal's closer
			 * (`[ & $a : 1 ]`) */
			const char *zSaveCloser = pGen->zClauseCloser;
			if( iEmitRef ){
				pGen->zClauseCloser = "\"->\" or \"?->\" or \"[\"";
			}
			rc = GenStateCompileArrayEntry(&(*pGen),pCur,pGen->pIn,
				iEmitRef ? (EXPR_FLAG_LOAD_IDX_STORE|EXPR_FLAG_MEMBER_REFSRC)
				         : EXPR_FLAG_RDONLY_LOAD/*Do not create the variable if inexistant*/,
				xValidator);
			pGen->zClauseCloser = zSaveCloser;
		}
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		if( iSpread && nBadLine == 0 ){
			/* `[... 1]`, `[... "a" . "b"]`: php folds the literal while compiling
			 * and refuses an operand that folds to anything but an array there --
			 * its compile fatal, ahead of every statement of the script. Only a
			 * literal whose EVERY element is constant folds, so the refusal waits
			 * for the literal's end (`[...1, $b]` is the run-time Error). */
			ph7_value sFold;
			if( PH7_GenFoldOperand(&(*pGen),nValFirst,1,&sFold) ){
				if( (sFold.iFlags & MEMOBJ_HASHMAP) == 0 ){
					const char *zGiven = VmValueGivenName(&sFold,zBadGiven,sizeof(zBadGiven));
					nBadLine = pCur->nLine;
					if( zGiven != zBadGiven ){
						sxu32 nGiven = (sxu32)SyStrlen(zGiven);
						if( nGiven >= sizeof(zBadGiven) ){
							nGiven = sizeof(zBadGiven) - 1;
						}
						SyMemcpy(zGiven,zBadGiven,nGiven);
						zBadGiven[nGiven] = 0;
					}
				}
				PH7_MemObjRelease(&sFold);
			}
		}
		nPushed++;
		if( iSpread ){
			/* Mark the value on TOS as a spread source; LOAD_MAP merges it. It
			 * runs as php's ADD_ARRAY_UNPACK, at the `...` token's line. */
			sxu32 nSpreadIdx;
			if( PH7_VmEmitInstr(pGen->pVm,PH7_OP_FLAG_SPREAD,0,0,0,&nSpreadIdx) == SXRET_OK ){
				VmInstr *pSpreadInstr = PH7_VmGetInstr(pGen->pVm,nSpreadIdx);
				if( pSpreadInstr ){
					pSpreadInstr->nLine = pCur->nLine;
				}
			}
		}else if( iEmitRef && !pGen->bRefElemIsThis ){
			/* Emit the load reference instruction */
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOAD_REF,0,0,0,0);
		}
		if( pLateKey ){
			/* The key variable, read now -- after its value, as php's element insert
			 * reads it -- and swapped under the value. An undefined one is the ""
			 * key php warns for and does not deprecate (LOAD mode 7). */
			VmInstr *pKeyLoad;
			rc = GenStateCompileArrayEntry(&(*pGen),pLateKey,&pLateKey[2],EXPR_FLAG_RDONLY_LOAD,0);
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			pKeyLoad = PH7_VmPeekInstr(pGen->pVm);
			if( pKeyLoad && pKeyLoad->iOp == PH7_OP_LOAD && pKeyLoad->iP1 == 1 && pKeyLoad->iP2 == 0 ){
				pKeyLoad->iP2 = 7;
			}
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_SWAP,0,0,0,0);
			nPushed++;
			bAliasable = 1;
			pLateKey = 0;
		}
		if( pKeyTok && !iSpread ){
			/* php inserts the pair right here (ADD_ARRAY_ELEMENT), so a key it
			 * refuses -- or warns or deprecates for -- says so before the pairs
			 * after it run, at the element's line: its VALUE's, the first child
			 * of php's element node. A plain literal key never says anything. */
			sxu32 nKeyIdx;
			if( PH7_VmEmitInstr(pGen->pVm,PH7_OP_NOOP,PH7_NOOP_ARRAYKEY,0,0,&nKeyIdx) == SXRET_OK ){
				VmInstr *pKeyInstr = PH7_VmGetInstr(pGen->pVm,nKeyIdx);
				if( pKeyInstr ){
					pKeyInstr->nLine = (pValTok && pValTok < pGen->pIn ? pValTok : pKeyTok)->nLine;
				}
			}
		}
		pKeyTok = 0;
		pGen->bRefElemIsThis = 0;
		xValidator = 0;
		iEmitRef = 0;
		iSpread = 0;
		nPair++;
	}
	if( nBadLine && pGen->nErr == nErrBefore && PH7_GenRangeIsConstant(pGen,nLitFirst) ){
		rc = PH7_GenCompileError(&(*pGen),E_ERROR,nBadLine,
			"Only arrays and Traversables can be unpacked, %s given",zBadGiven);
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
	}
	/* Emit the load map instruction */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOAD_MAP,nPair * 2,0,0,0);
	/* Node successfully compiled */
	return SXRET_OK;
}
/*
 * Compile the 'array' language construct.
 *	 According to the PHP language reference manual
 *   An array in PHP is actually an ordered map. A map is a type that associates
 *   values to keys. This type is optimized for several different uses; it can
 *   be treated as an array, list (vector), hash table (an implementation of a map)
 *   dictionary, collection, stack, queue, and probably more. As array values can be
 *   other arrays, trees and multidimensional arrays are also possible.
 */
PH7_PRIVATE sxi32 PH7_CompileArray(ph7_gen_state *pGen,sxi32 iCompileFlag)
{
	/* Jump the 'array' keyword and the leading '(', exclude trailing ')'. */
	pGen->pIn += 2;
	pGen->pEnd--;
	SXUNUSED(iCompileFlag);
	/* php: a stray token in an `array( ... )` element is `... expecting ")"`. */
	{
		const char *zSave = pGen->zClauseCloser;
		sxi32 rc;
		pGen->zClauseCloser = "\")\"";
		rc = GenStateCompileArrayBody(pGen);
		pGen->zClauseCloser = zSave;
		return rc;
	}
}
/*
 * Compile a short array literal using the PHP 5.4 bracket syntax.
 * [1, 2, 3] is equivalent to array(1, 2, 3).
 * ['key' => 'value'] is equivalent to array('key' => 'value').
 */
PH7_PRIVATE sxi32 PH7_CompileShortArray(ph7_gen_state *pGen,sxi32 iCompileFlag)
{
	/* Jump the leading '[', exclude trailing ']'. */
	pGen->pIn++;
	pGen->pEnd--;
	SXUNUSED(iCompileFlag);
	/* php: a stray token in a `[ ... ]` element is `... expecting "]"`. */
	{
		const char *zSave = pGen->zClauseCloser;
		sxi32 rc;
		pGen->zClauseCloser = "\"]\"";
		rc = GenStateCompileArrayBody(pGen);
		pGen->zClauseCloser = zSave;
		return rc;
	}
}
/*
 * Expression tree validator callback for the 'list' language construct.
 * Return SXRET_OK if the tree is valid. Any other return value indicates
 * an invalid expression tree and this function will generate the appropriate
 * error message.
 * See the routine responible of compiling the list language construct
 * for more inforation.
 */
static sxi32 GenStateListNodeValidator(ph7_gen_state *pGen,ph7_expr_node *pRoot)
{
	sxi32 rc = GenStateWriteTargetCheck(&(*pGen),pRoot,PH7_WTC_LIST);
	if( rc != SXRET_OK ){
		return rc;
	}
	if( pRoot->pOp ){
		if( pRoot->pOp->iOp != EXPR_OP_SUBSCRIPT /* $a[] */ && pRoot->pOp->iOp != EXPR_OP_ARROW /* -> */
			&& (pRoot->pOp->iOp != EXPR_OP_DC /* C::$s, but not C::K or $a::class */
			 || PH7_ExprNodeIsClassConst(pRoot)) ){
				/* Unexpected expression */
				rc = PH7_GenCompileError(&(*pGen),E_ERROR,pRoot->pStart? pRoot->pStart->nLine : 0,
					"Assignments can only happen to writable values");
				if( rc != SXERR_ABORT ){
					rc = SXERR_INVALID;
				}
		}
	}else if( pRoot->xCode != PH7_CompileVariable ){
		/* Unexpected expression */
		rc = PH7_GenCompileError(&(*pGen),E_ERROR,pRoot->pStart? pRoot->pStart->nLine : 0,
			"Assignments can only happen to writable values");
		if( rc != SXERR_ABORT ){
			rc = SXERR_INVALID;
		}
	}
	return rc;
}
/*
 * Compile the 'list' language construct.
 *  According to the PHP language reference
 *  list(): Assign variables as if they were an array.
 *  list() is used to assign a list of variables in one operation.
 *  Description
 *   array list (mixed $varname [, mixed $... ] )
 *   Like array(), this is not really a function, but a language construct.
 *   list() is used to assign a list of variables in one operation.
 *  Parameters
 *   $varname: A variable.
 *  Return Values
 *   The assigned array.
 */
/*
 * TRUE when a destructuring target list binds at least one element BY REFERENCE
 * (`[&$a]`, `list('k' => &$a)`, at any nesting depth). A `&` that OPENS an entry
 * is the marker -- it can only follow the list's own delimiter, a comma or a
 * `=>`, everywhere else the token is the bitwise operator.
 *
 * Three places ask. The list body settles its entries one at a time and in source
 * ORDER when the answer is yes; the assignment reads its SOURCE in write context
 * (php's BP_VAR_W), which is what keeps `[&$t] = $undef;` silent about what it is
 * creating; and foreach fetches the ROW rather than a copy of it, so
 * `foreach ($e as [&$x]) { $x *= 10; }` changes $e.
 */
PH7_PRIVATE int PH7_GenStateListSpanHasRef(SyToken *pStart,SyToken *pEnd)
{
	SyToken *pTok;
	for( pTok = pStart ; pTok < pEnd ; pTok++ ){
		if( (pTok->nType & PH7_TK_AMPER) == 0 || pTok == pStart ){
			continue;
		}
		if( pTok[-1].nType & (PH7_TK_OSB|PH7_TK_LPAREN|PH7_TK_COMMA|PH7_TK_ARRAY_OP) ){
			return 1;   /* (the lexer's `=>` is PH7_TK_ARRAY_OP) */
		}
		if( (pTok[-1].nType & PH7_TK_OP) && pTok[-1].sData.nByte == 2
		 && SyMemcmp((const void *)pTok[-1].sData.zString,(const void *)"=>",2) == 0 ){
			return 1;
		}
	}
	return 0;
}
/*
 * TRUE when one destructuring ENTRY binds by reference -- itself (`&$t`) or
 * anywhere below it (`[[&$t]]`). php fetches such a position for WRITE, which is
 * what makes a non-array source its `Cannot use a scalar value as an array` Error
 * rather than the read's warning-and-NULL.
 */
static int GenStateEntryBindsRef(SyToken *pStart,SyToken *pEnd)
{
	if( pStart >= pEnd ){
		return 0;
	}
	if( pStart->nType & PH7_TK_AMPER/*'&'*/ ){
		return 1;
	}
	return PH7_GenStateListSpanHasRef(pStart,pEnd);
}
/*
 * Give a destructuring SOURCE a name of its own, bound to it BY REFERENCE, and
 * answer that name. Every element is then fetched through the name.
 *
 * Reading the elements off the stack value instead cannot work once an entry
 * binds by reference: each fetch would be one more stack copy of the same array,
 * and a write-context fetch through a copy COW-separates -- so the second bind of
 * `[&$x, &$z] = $e` would land in a duplicate and never reach $e. Through a name
 * each fetch is the `$t =& $e[k]` php compiles it as. A source with no slot
 * behind it (a call result) gets the fresh variable php's `=&` gives one.
 *
 * The source stays on the stack, where the caller's teardown expects it.
 */
static sxi32 GenStateNameListSource(ph7_gen_state *pGen,SyString *pOut,int bByRef)
{
	static int iListSrcCnt = 0;
	char zTmp[64];
	sxu32 nLen;
	char *zDup;
	if( SySetUsed(&pGen->pVm->aListSrcFree) > 0 ){
		/* a name no live code uses any more (its unit was released) */
		zDup = *(char **)SySetPeek(&pGen->pVm->aListSrcFree);
		(void)SySetPop(&pGen->pVm->aListSrcFree);
		nLen = SyStrlen(zDup);
	}else{
		SyString sName;
		nLen = (sxu32)SyBufferFormat(zTmp,sizeof(zTmp),"[__list_src_%d__]",iListSrcCnt++);
		SyStringInitFromBuf(&sName,zTmp,nLen);
		/* interned: the frame keys the variable under these bytes */
		zDup = (char *)PH7_GenInternVarName(&(*pGen),&sName);
	}
	if( zDup == 0 ){
		PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn ? pGen->pIn->nLine : 0,
			"Fatal, PH7 engine is running out of memory");
		return SXERR_ABORT;
	}
	SyStringInitFromBuf(pOut,zDup,nLen);
	if( !bByRef ){
		/* No entry binds by reference: the name holds a COPY, as php's list
		 * reads one -- a target that overwrites the source variable (`[$$n, $b]
		 * = $a` naming $a) must not change what the later entries read. */
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_STORE,0,0,zDup,0);
		return SXRET_OK;
	}
	/* STORE_REF binds the name and leaves the source where it was. */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_STORE_REF,pGen->bListSrcCall ? PH7_STOREREF_LISTSRC : 0,0,zDup,0);
	return SXRET_OK;
}
/* Drop that borrowed name; the targets keep whatever they bound through it. */
static sxi32 GenStateDropListSourceName(ph7_gen_state *pGen,SyString *pName)
{
	SyString *pDup = (SyString *)SyMemBackendAlloc(&pGen->pVm->sAllocator,sizeof(SyString));
	if( pDup == 0 ){
		PH7_GenCompileError(&(*pGen),E_ERROR,0,"Fatal, PH7 engine is running out of memory");
		return SXERR_ABORT;
	}
	*pDup = *pName;
	/* iP2 2: the record is the instruction's own, and the name goes back to the
	 * free list with its unit (VmReleaseChunkRecords) */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_UNSET_VAR,0,2,(void *)pDup,0);
	return SXRET_OK;
}
/*
 * Store the SOURCE element already on the stack top into one destructuring
 * target: compiling the target appends its lvalue load, which folds into a
 * STORE exactly as an ordinary assignment's does, and the assigned value is
 * dropped so the source array is back on top for the next entry.
 */
static sxi32 GenStateEmitListValueStore(ph7_gen_state *pGen,SyToken *pTarget,SyToken *pEnd)
{
	VmInstr *pInstr;
	sxi32 iVmOp = PH7_OP_STORE;
	sxi32 iP1 = 0,iP2 = 0;
	void *p3 = 0;
	sxi32 rc;
	/* A write target like an assignment's (MEMBER_WRITE): the object a property
	 * target reaches through is fetched for writing too. */
	rc = GenStateCompileArrayEntry(&(*pGen),pTarget,pEnd,
		EXPR_FLAG_LOAD_IDX_STORE|EXPR_FLAG_MEMBER_WRITE,GenStateListNodeValidator);
	if( rc != SXRET_OK ){
		return rc;
	}
	if( (pInstr = PH7_VmPeekInstr(pGen->pVm)) != 0 ){
		if( pInstr->iOp == PH7_OP_MEMBER ){
			iP2 = 1; /* member store: keep MEMBER, store the value below it */
		}else if( pInstr->iOp == PH7_OP_LOAD_IDX ){
			iVmOp = PH7_OP_STORE_IDX;
			iP1 = pInstr->iP1;
			(void)PH7_VmPopInstr(pGen->pVm);
		}else{
			p3 = pInstr->p3; /* named store: $v = value */
			(void)PH7_VmPopInstr(pGen->pVm);
		}
	}
	PH7_VmEmitInstr(pGen->pVm,iVmOp,iP1,iP2,p3,0);
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_POP,1,0,0,0);
	return SXRET_OK;
}
/*
 * Bind one destructuring target to its SOURCE element BY REFERENCE, which is
 * exactly what php compiles `[&$t] = $src` into: `$t =& $src[k]`. The source
 * element is already on the stack top -- the caller pushed the source, the key and
 * a WRITE-context OP_LOAD_IDX, so a missing key vivifies silently the way a `=&`
 * into one does -- and this compiles the target and folds its own load into the
 * STORE_REF, the same three shapes the `=&` operator folds.
 */
static sxi32 GenStateEmitListRefBind(ph7_gen_state *pGen,SyToken *pTarget,SyToken *pEnd)
{
	VmInstr *pInstr;
	sxi32 iVmOp = PH7_OP_STORE_REF,iP1 = 0,iP2 = 0;
	void *p3 = 0;
	sxi32 rc;
	if( pGen->bListSrcNotRef ){
		/* php asks this at COMPILE time, where it still knows how the right-hand
		 * side was written: a value with no slot behind it cannot be referenced,
		 * and the whole statement is refused rather than binding to a temporary. */
		rc = PH7_GenCompileError(&(*pGen),E_ERROR,pTarget->nLine,
			pGen->bListSrcNotRef == 2 ? "Cannot take reference of a nullsafe chain"
			: pGen->bListSrcNotRef == 3 ? "Cannot use temporary expression in write context"
			: "Cannot assign reference to non referenceable value");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_INVALID;
	}
	rc = GenStateCompileArrayEntry(&(*pGen),pTarget,pEnd,EXPR_FLAG_LOAD_IDX_STORE,
		GenStateListNodeValidator);
	if( rc != SXRET_OK ){
		return rc;
	}
	pInstr = PH7_VmPeekInstr(pGen->pVm);
	if( pInstr && pInstr->iOp == PH7_OP_MEMBER ){
		/* A property target keeps its OP_MEMBER: the VM resolves and stashes the
		 * slot there, exactly as `$o->p =& $x` does. */
		pInstr->iP2 = PH7_MEMBER_REF_TARGET;
		iP2 = 1;
	}else if( (pInstr = PH7_VmPopInstr(pGen->pVm)) != 0 ){
		if( pInstr->iOp == PH7_OP_LOAD_IDX ){
			iVmOp = PH7_OP_STORE_IDX_REF;
			iP1 = pInstr->iP1;
			iP2 = pInstr->iP2;
			p3  = pInstr->p3;
		}else{
			p3 = pInstr->p3;
		}
	}
	PH7_VmEmitInstr(pGen->pVm,iVmOp,iP1,iP2,p3,0);
	/* The bind leaves the source element behind; drop it so the source array is
	 * back on the stack top for the next entry. */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_POP,1,0,0,0);
	return SXRET_OK;
}
/*
 * Whether a nested level (`[`/`list(` at pTarget, its element ending at pNext)
 * is the whole element. Tokens after its closer make a short one a plain
 * expression element (`[[$b] + 1]`, refused as one), and a `list()` one php's
 * syntax error at the first of them, wanting the enclosing level's closer
 * (`list(list($b) ?)`) -- unless they assign to it, which is an expression too.
 * Answers SXRET_OK with *pbWhole set, or the refusal's code.
 */
static sxi32 GenStateNestedListWhole(ph7_gen_state *pGen,SyToken *pTarget,SyToken *pNext,int *pbWhole)
{
	SyToken *pClose,*pTail;
	ph7_expr_op *pOp;
	sxi32 rc;
	*pbWhole = 1;
	if( pTarget->nType & PH7_TK_OSB ){
		PH7_DelimitNestedTokens(&pTarget[1],pNext,PH7_TK_OSB,PH7_TK_CSB,&pClose);
	}else if( &pTarget[1] < pNext && (pTarget[1].nType & PH7_TK_LPAREN) ){
		PH7_DelimitNestedTokens(&pTarget[2],pNext,PH7_TK_LPAREN,PH7_TK_RPAREN,&pClose);
	}else{
		return SXRET_OK;
	}
	pTail = &pClose[1];
	if( pTail >= pNext ){
		return SXRET_OK;
	}
	*pbWhole = 0;
	pOp = (pTail->nType & PH7_TK_OP) ? (ph7_expr_op *)pTail->pUserData : 0;
	if( (pTarget->nType & PH7_TK_OSB) || (pOp && pOp->iVmOp == PH7_OP_STORE) ){
		return SXRET_OK;
	}
	rc = PH7_GenSyntaxError(&(*pGen),pTail,pGen->zClauseCloser);
	return rc == SXERR_ABORT ? SXERR_ABORT : SXERR_SYNTAX;
}
/*
 * Compile the body of a *keyed* list/short-list destructuring (PHP 7.1), where
 * every entry has the form `keyExpr => target`. The source array is on the stack
 * top on entry and remains there on exit, mirroring the positional LOAD_LIST
 * path so the caller's teardown is unchanged. For each entry: DUP the source,
 * push the key, LOAD_IDX to fetch source[key] (NULL on a missing key, silently,
 * like a normal subscript read), then assign the fetched value to the target — a
 * nested [...]/list() recurses, a simple lvalue uses the same STORE fold as a
 * normal assignment (the value sits below the lvalue-load, exactly as in
 * GenStateEmitExprCode where the assignment RHS precedes the LHS load).
 */
static int GenStateListTargetStyle(SyToken *pStart,SyToken *pEnd);
static sxi32 GenStateCompileKeyedListBody(ph7_gen_state *pGen)
{
	SyString sTmp = { 0, 0 };
	SyToken *pNext,*pScanIn;
	int bAnyRef = 0;
	int bNested;
	sxi32 rc;
	/* Does any entry bind BY REFERENCE? If so the source is fetched through a NAME
	 * (GenStateNameListSource) rather than off the stack, for the reason recorded
	 * there. */
	pScanIn = pGen->pIn;
	while( SXRET_OK == PH7_GetNextExpr(pGen->pIn,pGen->pEnd,&pNext) ){
		SyToken *pArrow = GenStateFindTopLevelArrow(pGen->pIn,pNext);
		if( pArrow < pNext && &pArrow[1] < pNext && ((pArrow[1].nType & PH7_TK_AMPER/*'&'*/)
		 || (GenStateListTargetStyle(&pArrow[1],pNext) && PH7_GenStateListSpanHasRef(&pArrow[1],pNext))) ){
			/* A nested level that binds by reference counts too. */
			bAnyRef = 1;
		}
		pGen->pIn = &pNext[1];
	}
	pGen->pIn = pScanIn;
	if( bAnyRef && GenStateNameListSource(pGen,&sTmp,1) != SXRET_OK ){
		return SXERR_ABORT;
	}
	while( SXRET_OK == PH7_GetNextExpr(pGen->pIn,pGen->pEnd,&pNext) ){
		SyToken *pArrow,*pTarget;
		/* Split `keyExpr => target` at the top-level '=>' */
		pArrow = GenStateFindTopLevelArrow(pGen->pIn,pNext);
		pTarget = &pArrow[1];
		if( pArrow <= pGen->pIn || pTarget >= pNext ){
			/* Empty key (`[ => $v]`) or empty value (`["k" =>]`): PHP rejects
			 * both. Reject rather than silently emitting unbalanced bytecode. */
			rc = PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn->nLine,
				"Cannot use empty array entries in keyed array assignment");
			return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
		}
		/* Put the source array back on the stack: a DUP of the value sitting there,
		 * or -- when an entry of this list binds by reference -- a load of the name
		 * it was given, which is what makes a write-context fetch reach the source
		 * rather than a copy of it. */
		if( bAnyRef ){
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOAD,0,0,(void *)SyStringData(&sTmp),0);
		}else{
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_DUP,0,0,0,0);
		}
		if( (pGen->pIn->nType & PH7_TK_AMPER) && &pGen->pIn[1] < pArrow ){
			/* `[ & $k => $v ] = $src`: a by-ref entry takes no key */
			rc = GenStateByRefBeforeArrow(&(*pGen),&pGen->pIn[1],pArrow);
			return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
		}
		/* Compile the key expression; it is pushed above the DUP'd source */
		rc = GenStateCompileArrayEntry(&(*pGen),pGen->pIn,pArrow,EXPR_FLAG_RDONLY_LOAD,0);
		if( rc == SXERR_ABORT ){
			return SXERR_ABORT;
		}
		if( pTarget < pNext && (pTarget->nType & PH7_TK_AMPER/*'&'*/) ){
			/* `['k' => &$t] = $src`: bind the target to the SOURCE element rather
			 * than storing a copy into it. The fetch is a WRITE-context one, so a
			 * missing key vivifies silently -- php's `$t =& $src['k']`. */
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOAD_IDX,1,
				pGen->bListSrcCall ? VM_IDX_CTX_LIST_W_CALL : 1,0,0);
			rc = GenStateEmitListRefBind(&(*pGen),&pTarget[1],pNext);
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			pGen->pIn = &pNext[1];
			continue;
		}
		/* LOAD_IDX: pop the key, replace the DUP'd source with source[key].
		 * iP2=7 is the keyed-destructuring read context: an array source reads like
		 * iP2=0 (a missing key loads NULL and warns `Undefined array key "k"`, php's
		 * answer for the keyed spelling as much as for the positional one),
		 * but a NON-array source yields NULL + a per-key "Cannot use <type> as array"
		 * warning instead of char-indexing a string (matching PHP's OP_LOAD_LIST path). */
		/* A nested level that binds by reference is a WRITE position, as in
		 * GenStateCompileSeqListBody: the bind has to reach this element. */
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOAD_IDX,1,
			(GenStateListTargetStyle(pTarget,pNext) && PH7_GenStateListSpanHasRef(pTarget,pNext))
			? (pGen->bListSrcCall ? VM_IDX_CTX_LIST_W_CALL : 1) : 7,0,0);
		bNested = pTarget < pNext && ( (pTarget->nType & PH7_TK_OSB)
			|| ( (pTarget->nType & PH7_TK_KEYWORD)
				&& SX_PTR_TO_INT(pTarget->pUserData) == PH7_TKWRD_LIST ) );
		if( bNested ){
			rc = GenStateNestedListWhole(&(*pGen),pTarget,pNext,&bNested);
			if( rc != SXRET_OK ){
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
			}
		}
		if( bNested ){
			/* Nested destructuring:  ["k" => [ ... ]]  or  ["k" => list( ... )].
			 * Treat source[key] as the inner body's source, then drop the
			 * leftover it leaves behind (mirrors the positional nested path). */
			sxi32 isShort = (pTarget->nType & PH7_TK_OSB) != 0;
			SyToken *pSavedIn = pGen->pIn;
			SyToken *pSavedEnd = pGen->pEnd;
			pGen->pIn = pTarget;
			pGen->pEnd = pNext;
			rc = isShort ? PH7_CompileShortList(&(*pGen),0)
			             : PH7_CompileList(&(*pGen),0);
			pGen->pIn = pSavedIn;
			pGen->pEnd = pSavedEnd;
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_POP,1,0,0,0);
		}else{
			rc = GenStateEmitListValueStore(&(*pGen),pTarget,pNext);
			if( rc != SXRET_OK ){
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
			}
		}
		pGen->pIn = &pNext[1];
	}
	if( bAnyRef ){
		return GenStateDropListSourceName(pGen,&sTmp);
	}
	return SXRET_OK;
}
/*
 * Compile a POSITIONAL destructuring body one entry at a time, in SOURCE ORDER,
 * instead of pushing every target and letting OP_LOAD_LIST assign them together.
 *
 * This is the shape php always has, and it only matters once an entry binds BY
 * REFERENCE: the bind has to happen where it was written, because a later entry
 * may write THROUGH it. `[&$y, $y] = [1, 2]` binds $y to element 0 and then
 * assigns element 1's value to $y -- which lands in element 0, so php answers
 * `[2, 2]`. Assigning first and binding afterwards answers `[1, 2]`.
 *
 * The source array is on the stack top on entry and stays there, exactly as the
 * keyed body leaves it.
 */
static sxi32 GenStateCompileSeqListBody(ph7_gen_state *pGen)
{
	SyString sTmp;
	SyToken *pNext;
	sxi32 nIndex = 0;
	sxi32 rc;
	if( GenStateNameListSource(pGen,&sTmp,GenStateEntryBindsRef(pGen->pIn,pGen->pEnd)) != SXRET_OK ){
		return SXERR_ABORT;
	}
	while( SXRET_OK == PH7_GetNextExpr(pGen->pIn,pGen->pEnd,&pNext) ){
		SyToken *pTarget = pGen->pIn;
		int bRef,bNested,bShort;
		if( pTarget >= pNext ){
			/* An empty slot ([, $b]) skips its index and touches nothing. */
			pGen->pIn = &pNext[1];
			nIndex++;
			continue;
		}
		bRef = (pTarget->nType & PH7_TK_AMPER/*'&'*/) != 0;
		if( bRef ){
			pTarget++;
			if( pTarget >= pNext ){
				/* `[&] = $src`: php names the token that stopped it. */
				rc = PH7_GenSyntaxError(&(*pGen),pNext < pGen->pEnd ? pNext : 0,0);
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
			}
		}
		bShort = (pTarget->nType & PH7_TK_OSB) != 0;
		bNested = bShort || ( (pTarget->nType & PH7_TK_KEYWORD)
			&& SX_PTR_TO_INT(pTarget->pUserData) == PH7_TKWRD_LIST );
		if( bNested ){
			rc = GenStateNestedListWhole(&(*pGen),pTarget,pNext,&bNested);
			if( rc != SXRET_OK ){
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
			}
		}
		if( bNested && PH7_GenStateListSpanHasRef(pTarget,pNext) ){
			/* A nested level that binds by reference is a WRITE position for php as
			 * much as a `&` target is: the bind below has to reach this element. */
			bRef = 1;
		}
		/* Fetch source[index]. A by-REF position reads it in WRITE context -- which
		 * vivifies a missing key silently and makes a non-array source php's
		 * `Cannot use a scalar value as an array` Error -- while every other one
		 * takes the destructuring READ (iP2=7): a missing key warns, and a source
		 * that is not an array at all warns `Cannot use <type> as array` once for
		 * this position, which is what php's list assign says per position. */
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOAD,0,0,(void *)SyStringData(&sTmp),0);
		{
			/* the shared slot for that integer: a unit compiled again took a
			 * fresh one per position on every compile */
			sxu32 nConstIdx;
			if( GenStateIntLiteralSlot(&(*pGen),(sxi64)nIndex,&nConstIdx) != SXRET_OK ){
				return SXERR_ABORT;
			}
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,(sxi32)nConstIdx,0,0);
		}
		PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOAD_IDX,1,
			bRef ? (pGen->bListSrcCall ? VM_IDX_CTX_LIST_W_CALL : 1) : 7,0,0);
		if( bNested ){
			SyToken *pSavedIn = pGen->pIn,*pSavedEnd = pGen->pEnd;
			pGen->pIn = pTarget;
			pGen->pEnd = pNext;
			rc = bShort ? PH7_CompileShortList(&(*pGen),0) : PH7_CompileList(&(*pGen),0);
			pGen->pIn = pSavedIn;
			pGen->pEnd = pSavedEnd;
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
			/* Drop the element the inner body left behind. */
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_POP,1,0,0,0);
		}else if( bRef ){
			rc = GenStateEmitListRefBind(&(*pGen),pTarget,pNext);
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
		}else{
			rc = GenStateEmitListValueStore(&(*pGen),pTarget,pNext);
			if( rc == SXERR_ABORT ){
				return SXERR_ABORT;
			}
		}
		pGen->pIn = &pNext[1];
		nIndex++;
	}
	return GenStateDropListSourceName(pGen,&sTmp);
}
/*
 * Shared body for list() and short list [...] compilation.
 * Assumes pGen->pIn and pGen->pEnd are already positioned past
 * the opening delimiter and before the closing delimiter.
 */
/*
 * The style of destructuring entry target [pStart,pEnd): 1 for `list(...)`, 2 for
 * `[...]`, 3 for `array(...)`, 0 for anything else -- the three shapes php's
 * zend_verify_list_assign_target judges against the enclosing list's own.
 */
static int GenStateListTargetStyle(SyToken *pStart,SyToken *pEnd)
{
	SyToken *pClose = 0;
	if( pStart < pEnd && (pStart->nType & PH7_TK_AMPER) ){
		pStart++;
	}
	if( pStart >= pEnd ){
		return 0;
	}
	if( pStart->nType & PH7_TK_KEYWORD ){
		sxi32 nKw = SX_PTR_TO_INT(pStart->pUserData);
		if( (nKw == PH7_TKWRD_LIST || nKw == PH7_TKWRD_ARRAY)
		 && &pStart[1] < pEnd && (pStart[1].nType & PH7_TK_LPAREN) ){
			PH7_DelimitNestedTokens(pStart+2,pEnd,PH7_TK_LPAREN,PH7_TK_RPAREN,&pClose);
			if( pClose && &pClose[1] == pEnd ){
				return nKw == PH7_TKWRD_LIST ? 1 : 3;
			}
		}
		return 0;
	}
	if( pStart->nType & PH7_TK_OSB ){
		PH7_DelimitNestedTokens(pStart+1,pEnd,PH7_TK_OSB,PH7_TK_CSB,&pClose);
		if( pClose && &pClose[1] == pEnd ){
			return 2;
		}
	}
	return 0;
}
/*
 * TRUE when every positional entry is a bare `$name` (or an empty slot): the one
 * shape whose targets OP_LOAD_LIST may assign together, because nothing in it can
 * tell that order from php's. php fetches and assigns each entry in turn, so a
 * subscript or property target reads what an earlier entry just assigned
 * (`[$a, $b[$a]] = [1, 2]` writes $b[1]), a nested list is filled where it is
 * written, and a missing property's __set is called with its element.
 */
static int GenStateListAllBareVars(SyToken *pIn,SyToken *pEnd)
{
	SyToken *pNext;
	while( SXRET_OK == PH7_GetNextExpr(pIn,pEnd,&pNext) ){
		sxi32 n = (sxi32)(pNext - pIn);
		if( n > 0 && !(n == 2 && (pIn[0].nType & PH7_TK_DOLLAR)
		 && (pIn[1].nType & (PH7_TK_ID|PH7_TK_KEYWORD))) ){
			return 0;
		}
		pIn = &pNext[1];
	}
	return 1;
}
static sxi32 GenStateCompileListBody(ph7_gen_state *pGen)
{
	SyToken *pNext;
	SyToken *pClassifyIn;
	sxi32 nKeyed = 0, nPositional = 0, nEmpty = 0, nRefBind = 0;
	/* php judges each entry in order, and its keyed/unkeyed and empty-entry
	 * refusals come first for the entry they are raised at: iFirst is the
	 * first entry's shape (0 none yet, 1 keyed, 2 positional or empty). */
	int iFirst = 0, bConflict = 0;
	int iStyle;
	sxi32 nExpr;
	sxi32 rc;
	/* First pass: classify entries as keyed (`k => v`), positional, or empty
	 * skip slots ([,]). A list level must be entirely keyed or entirely
	 * positional — PHP fatals on a mix, and on an empty slot inside a keyed
	 * list. */
	pClassifyIn = pGen->pIn;
	while( SXRET_OK == PH7_GetNextExpr(pGen->pIn,pGen->pEnd,&pNext) ){
		if( pGen->pIn < pNext && (pGen->pIn->nType & PH7_TK_ARRAY_OP) ){
			/* `list(=> $b)`: an entry that opens with its arrow has no key, which
			 * php's grammar refuses before anything is judged -- the arrow is the
			 * token it names, wanting the list's own closer. */
			int bShort = pGen->pTokenSet && pGen->pEnd < (SyToken *)SySetBasePtr(pGen->pTokenSet)
				+ SySetUsed(pGen->pTokenSet) && (pGen->pEnd->nType & PH7_TK_CSB);
			rc = PH7_GenSyntaxError(&(*pGen),pGen->pIn,bShort ? "\"]\"" : "\")\"");
			pGen->pIn = pGen->pEnd;
			return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
		}
		if( pGen->pIn >= pNext && PH7_GenOperandGroupRefused(pGen,pNext < pGen->pEnd ? pNext : 0,&rc) ){
			/* `list($a, #[A])`: an empty slot holding only a group */
			pGen->pIn = pGen->pEnd;
			return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
		}
		if( pGen->pIn >= pNext ){
			nEmpty++;
			bConflict |= (iFirst == 1);
			iFirst = iFirst ? iFirst : 2;
		}else{
			SyToken *pArrow = GenStateFindTopLevelArrow(pGen->pIn,pNext);
			SyToken *pTarget = pArrow < pNext ? &pArrow[1] : pGen->pIn;
			if( pArrow < pNext && &pArrow[1] >= pNext ){
				/* `list("k" => , $b)`: an arrow with no target after it -- php's
				 * parser names the token in the target's place */
				rc = PH7_GenSyntaxError(&(*pGen),pNext < pGen->pEnd ? pNext : 0,0);
				pGen->pIn = pGen->pEnd;
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
			}
			if( pArrow >= pNext && (pGen->pIn->nType & PH7_TK_ELLIPSIS) ){
				/* `[ $a, ...$b ] = $src`: php's compile fatal for the entry, ahead
				 * of the keyed/positional rules */
				rc = PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn->nLine,
					"Spread operator is not supported in assignments");
				pGen->pIn = pGen->pEnd;
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
			}
			if( pArrow < pNext ){
				nKeyed++;
				bConflict |= (iFirst == 2);
				iFirst = iFirst ? iFirst : 1;
			}else{
				if( GenStateEntryBindsRef(pGen->pIn,pNext) ){
					nRefBind++;
				}
				nPositional++;
				bConflict |= (iFirst == 1);
				iFirst = iFirst ? iFirst : 2;
			}
			if( &pTarget[1] == pNext && (pTarget->nType & (PH7_TK_NUM|PH7_TK_SSTR|PH7_TK_DSTR|PH7_TK_ID|PH7_TK_KEYWORD)) ){
				/* `list(1, [$y])`, `["a" => "k", ...]`: php judges each element in
				 * turn, and a literal or a bare name is no variable -- refused ahead
				 * of a style mix in a later element */
				rc = PH7_GenCompileError(&(*pGen),E_ERROR,pTarget->nLine,
					"Assignments can only happen to writable values");
				pGen->pIn = pGen->pEnd;
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
			}
			iStyle = bConflict ? 0 : GenStateListTargetStyle(pTarget,pNext);
			if( iStyle == 3 || (iStyle && iStyle != (pGen->pEnd->nType & PH7_TK_CSB ? 2 : 1)) ){
				rc = PH7_GenCompileError(&(*pGen),E_ERROR,pTarget->nLine,iStyle == 3
					? "Cannot assign to array(), use [] instead" : "Cannot mix [] and list()");
				pGen->pIn = pGen->pEnd;
				return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
			}
		}
		pGen->pIn = &pNext[1];
	}
	pGen->pIn = pClassifyIn;
	if( (pClassifyIn >= pGen->pEnd || (pGen->pEnd[-1].nType & PH7_TK_COMMA))
	 && PH7_GenOperandGroupRefused(pGen,0,&rc) ){
		/* `list(#[A])`, `[$a, #[A]]`: the last slot holds only a group */
		pGen->pIn = pGen->pEnd;
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
	}
	if( nKeyed < 1 && nPositional < 1 ){
		/* `[, ,] = $src` fills nothing: php refuses the whole construct rather than
		 * running a destructure with no targets, which is what this used to do. */
		/* An EMPTY list has no token inside: php names the line the list ENDS on,
		 * its closing bracket's (this said line 0). */
		rc = PH7_GenCompileError(&(*pGen),E_ERROR,
			pGen->pIn < pGen->pEnd ? pGen->pIn->nLine : pGen->pEnd->nLine,
			"Cannot use empty list");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
	}
	if( nKeyed > 0 && nEmpty > 0 ){
		rc = PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn->nLine,
			"Cannot use empty array entries in keyed array assignment");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
	}
	if( nKeyed > 0 && nPositional > 0 ){
		rc = PH7_GenCompileError(&(*pGen),E_ERROR,pGen->pIn->nLine,
			"Cannot mix keyed and unkeyed array entries in assignments");
		return rc == SXERR_ABORT ? SXERR_ABORT : SXRET_OK;
	}
	if( nKeyed > 0 ){
		return GenStateCompileKeyedListBody(pGen);
	}
	if( nRefBind > 0 || !GenStateListAllBareVars(pGen->pIn,pGen->pEnd) ){
		/* The entries are settled one at a time and in SOURCE ORDER rather than
		 * pushed together for OP_LOAD_LIST to assign: a later entry may write
		 * THROUGH a bind an earlier one made, or read what it assigned. */
		return GenStateCompileSeqListBody(pGen);
	}
	nExpr = 0;
	while( SXRET_OK == PH7_GetNextExpr(pGen->pIn,pGen->pEnd,&pNext) ){
		if( pGen->pIn < pNext ){
			/* A bare variable (GenStateListAllBareVars) */
			rc = GenStateCompileArrayEntry(&(*pGen),pGen->pIn,pNext,
				EXPR_FLAG_LOAD_IDX_STORE,GenStateListNodeValidator);
			if( rc != SXRET_OK ){
				return SXRET_OK;
			}
		}else{
			/* Empty entry,load NULL */
			PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOADC,0,0/* NULL index */,0,0);
		}
		nExpr++;
		/* Advance the stream cursor */
		pGen->pIn = &pNext[1];
	}
	/* Emit the LOAD_LIST instruction. P2 is how many entries FILL a position -- the
	 * empty slots left out -- which is how many times php complains when the source
	 * is not an array at all: it asks the source once per position it means to fill. */
	PH7_VmEmitInstr(pGen->pVm,PH7_OP_LOAD_LIST,nExpr,nExpr - nEmpty,0,0);
	/* Node successfully compiled */
	return SXRET_OK;
}
PH7_PRIVATE sxi32 PH7_CompileList(ph7_gen_state *pGen,sxi32 iCompileFlag)
{
	/* Jump the 'list' keyword, the leading '(' and exclude trailing ')' */
	const char *zSave = pGen->zClauseCloser;
	sxi32 rc;
	pGen->pIn += 2;
	pGen->pEnd--;
	SXUNUSED(iCompileFlag);
	/* php: a stray token in a `list( ... )` element is `... expecting ")"`. */
	pGen->zClauseCloser = "\")\"";
	rc = GenStateCompileListBody(pGen);
	pGen->zClauseCloser = zSave;
	return rc;
}
PH7_PRIVATE sxi32 PH7_CompileShortList(ph7_gen_state *pGen,sxi32 iCompileFlag)
{
	/* Jump the leading '[', exclude trailing ']'. */
	const char *zSave = pGen->zClauseCloser;
	sxi32 rc;
	pGen->pIn++;
	pGen->pEnd--;
	SXUNUSED(iCompileFlag);
	/* ...and in a `[ ... ]` one, `... expecting "]"`. */
	pGen->zClauseCloser = "\"]\"";
	rc = GenStateCompileListBody(pGen);
	pGen->zClauseCloser = zSave;
	return rc;
}
/*
 * assert() source-text rendering.
 *
 * php compiles a DIRECT assert() call with a copy of the argument's AST, and a
 * failing assertion reports zend_ast_export() of that AST — `assert(1 == 2)`,
 * `assert($x)`, `assert('')` — which is exactly the information the message
 * exists to carry. PHL has no AST copy at runtime, so the compiler renders the
 * argument's TOKEN SPAN here, at compile time, normalizing to php's export
 * shape (each rule probed against php 8.5):
 *   - literal values fold the way php's AST holds them: numbers render from
 *     their parsed VALUE (0x10 -> 16, 1e3 -> 1000.0, 1_000 -> 1000, an
 *     int64-overflowing literal -> float), strings render single-quoted with
 *     their PROCESSED contents (\ and ' re-escaped), array(...) -> [...].
 *   - one space around binary operators, ", " between arguments/elements, no
 *     space inside ()/[] or around ->/?->/::/casts, `and`/`or` -> `&&`/`||`,
 *     a trailing comma is dropped, redundant OUTERMOST parens are dropped.
 *   - a closure's or class's BODY is laid out a statement per line (see the
 *     statement-layout block below), and class members carry php's canonical
 *     modifiers.
 * Accepted divergences from zend_ast_export on exotic input (message text
 * only, never behavior): redundant INNER parens are kept (php re-derives
 * grouping from precedence), interpolated "$x" strings and heredocs render as
 * written (php exports its interpolation AST), `new C` does not grow php's
 * trailing `()`, and constant folding beyond single literals is not applied
 * (php renders `'' . ''` as `''`, `$o->{'p'}` as `$o->p`).
 */
/* Spacing classes: a space is inserted between two tokens when either side
 * FORCEs one (binary operators, the slot after a comma) or both sides are
 * operand-like (WANT). Grouping punctuation and glue operators contribute
 * NONE on their tight side. */
#define ASRT_SP_NONE  0
#define ASRT_SP_WANT  1
#define ASRT_SP_FORCE 2
enum AssertTokClass {
	ASRT_START = 0, /* virtual class before the first token */
	ASRT_OPERAND,   /* literals, identifiers, keywords */
	ASRT_BINOP,     /* == + . && ? : => instanceof ... */
	ASRT_UNARY,     /* ! ~ @ - + & casts, '$', '...' — glue after */
	ASRT_OPEN,      /* ( [ */
	ASRT_CLOSE,     /* ) ] */
	ASRT_GLUE,      /* -> ?-> :: ++ -- \ — glue both sides */
	ASRT_COMMA      /* , — glue before, force after */
};
static const sxu8 aAsrtBefore[] = { ASRT_SP_NONE, ASRT_SP_WANT, ASRT_SP_FORCE, ASRT_SP_WANT,
	ASRT_SP_NONE, ASRT_SP_NONE, ASRT_SP_NONE, ASRT_SP_NONE };
static const sxu8 aAsrtAfter[]  = { ASRT_SP_NONE, ASRT_SP_WANT, ASRT_SP_FORCE, ASRT_SP_NONE,
	ASRT_SP_NONE, ASRT_SP_WANT, ASRT_SP_NONE, ASRT_SP_FORCE };
/* Statement layout. A closure or anonymous class inside an assertion carries
 * a statement BODY, and php's export lays a body out one statement per line,
 * four spaces per brace level (`function () {\n    return 1;\n}`), with a
 * blank line after a NAMED function or class declaration, `case X:` bodies one
 * level deeper than their label, and every match arm on its own line ending in
 * a comma. A brace's kind is what the token before it, or the head keyword
 * that opened its construct, says it is; an EXPR brace (`$o->{...}`, `${...}`)
 * stays inline. */
#define ASRT_BR_EXPR   0
#define ASRT_BR_BLOCK  1
#define ASRT_BR_FUNC   2
#define ASRT_BR_CLASS  3
#define ASRT_BR_MATCH  4
#define ASRT_BR_SWITCH 5
#define ASRT_BR_DO     6
#define ASRT_BR_NAMED  0x10 /* flag: a named function/class declaration */
#define ASRT_BR_INCASE 0x20 /* flag: a switch whose case body is open */
/* Case-insensitive "is this token's text exactly zWord". */
static int AssertTokIs(const SyToken *pTok,const char *zWord)
{
	sxu32 n = (sxu32)SyStrlen(zWord);
	return pTok->sData.nByte == n && SyStrnicmp(pTok->sData.zString,zWord,n) == 0;
}
/* A member-access token: the name or brace after it is not a construct head. */
static int AssertTokIsAccess(const SyToken *pTok)
{
	return AssertTokIs(pTok,"->") || AssertTokIs(pTok,"?->") || AssertTokIs(pTok,"::");
}
/*
 * A class-body statement's leading modifiers, in php's export order. The AST
 * holds them as flags, so the export rewrites them canonically: a method and
 * a constant always carry a visibility (`public` when none was written, the
 * parser's default), a method then lists static/abstract/final, a constant
 * drops `final`, and a property lists static and readonly after its
 * visibility (`var` is `public`). Returns the first token past the written
 * modifiers -- pIn when there were none, even if a default `public` was
 * emitted -- and leaves asymmetric `private(set)` as written.
 */
#define ASRT_MOD_PUBLIC    0x01
#define ASRT_MOD_PROTECTED 0x02
#define ASRT_MOD_PRIVATE   0x04
#define ASRT_MOD_STATIC    0x08
#define ASRT_MOD_ABSTRACT  0x10
#define ASRT_MOD_FINAL     0x20
#define ASRT_MOD_READONLY  0x40
#define ASRT_MOD_VAR       0x80
static SyToken * AssertRenderMemberModifiers(SyToken *pIn,SyToken *pEnd,SyBlob *pOut)
{
	static const struct { const char *zName; int iFlag; } aMod[] = {
		{ "public", ASRT_MOD_PUBLIC }, { "protected", ASRT_MOD_PROTECTED },
		{ "private", ASRT_MOD_PRIVATE }, { "static", ASRT_MOD_STATIC },
		{ "abstract", ASRT_MOD_ABSTRACT }, { "final", ASRT_MOD_FINAL },
		{ "readonly", ASRT_MOD_READONLY }, { "var", ASRT_MOD_VAR },
	};
	SyToken *pAfter = pIn;
	int iFlags = 0, bMethod, bConst;
	sxu32 i;
	for( ; pAfter < pEnd ; pAfter++ ){
		int iFlag = 0;
		for( i = 0 ; i < SX_ARRAYSIZE(aMod) ; i++ ){
			if( AssertTokIs(pAfter,aMod[i].zName) ){
				iFlag = aMod[i].iFlag;
				break;
			}
		}
		if( !iFlag ){
			break;
		}
		iFlags |= iFlag;
	}
	if( pAfter >= pEnd || (pAfter->nType & PH7_TK_LPAREN) ){
		return pIn;
	}
	bMethod = AssertTokIs(pAfter,"function");
	bConst = AssertTokIs(pAfter,"const");
	if( !bMethod && !bConst && iFlags == 0 ){
		return pIn;
	}
	if( (bMethod || bConst || (iFlags & ASRT_MOD_VAR)) && !(iFlags & (ASRT_MOD_PROTECTED|ASRT_MOD_PRIVATE)) ){
		iFlags |= ASRT_MOD_PUBLIC;
	}
	if( iFlags & ASRT_MOD_PUBLIC ) SyBlobAppend(pOut,"public ",sizeof("public ")-1);
	if( iFlags & ASRT_MOD_PROTECTED ) SyBlobAppend(pOut,"protected ",sizeof("protected ")-1);
	if( iFlags & ASRT_MOD_PRIVATE ) SyBlobAppend(pOut,"private ",sizeof("private ")-1);
	if( !bConst ){
		if( iFlags & ASRT_MOD_STATIC ) SyBlobAppend(pOut,"static ",sizeof("static ")-1);
		if( iFlags & ASRT_MOD_ABSTRACT ) SyBlobAppend(pOut,"abstract ",sizeof("abstract ")-1);
		if( iFlags & ASRT_MOD_FINAL ) SyBlobAppend(pOut,"final ",sizeof("final ")-1);
		if( iFlags & ASRT_MOD_READONLY ) SyBlobAppend(pOut,"readonly ",sizeof("readonly ")-1);
	}else if( iFlags & ASRT_MOD_FINAL ){
		/* a constant keeps one modifier past its visibility: php 8.5.13's export
		 * writes `public final const` */
		SyBlobAppend(pOut,"final ",sizeof("final ")-1);
	}
	/* The last modifier's trailing space is the one before the member. */
	pOut->nByte--;
	return pAfter;
}
/* Start a new line at nIndent levels (a blank line first when bBlank). */
static void AssertRenderNewline(SyBlob *pOut,int nIndent,int bBlank)
{
	SyBlobAppend(pOut,bBlank ? "\n\n" : "\n",bBlank ? 2 : 1);
	while( nIndent-- > 0 ){
		SyBlobAppend(pOut,"    ",4);
	}
}
/*
 * Append one PROCESSED string-value byte, re-escaped for a single-quoted
 * rendering: php's export escapes only backslash and the quote itself; every
 * other byte (including control characters) is emitted raw.
 */
static void AssertRenderQuotedByte(SyBlob *pOut,int c)
{
	char ch = (char)c;
	if( c == '\\' || c == '\'' ){
		SyBlobAppend(pOut,"\\",1);
	}
	SyBlobAppend(pOut,&ch,1);
}
/* Append the UTF-8 encoding of a \u{...} code point (value bytes, re-escaped). */
static void AssertRenderUtf8(SyBlob *pOut,sxu32 c)
{
	if( c < 0x80 ){
		AssertRenderQuotedByte(pOut,(int)c);
	}else if( c < 0x800 ){
		AssertRenderQuotedByte(pOut,(int)(0xc0 | (c >> 6)));
		AssertRenderQuotedByte(pOut,(int)(0x80 | (c & 0x3f)));
	}else if( c < 0x10000 ){
		AssertRenderQuotedByte(pOut,(int)(0xe0 | (c >> 12)));
		AssertRenderQuotedByte(pOut,(int)(0x80 | ((c >> 6) & 0x3f)));
		AssertRenderQuotedByte(pOut,(int)(0x80 | (c & 0x3f)));
	}else{
		AssertRenderQuotedByte(pOut,(int)(0xf0 | (c >> 18)));
		AssertRenderQuotedByte(pOut,(int)(0x80 | ((c >> 12) & 0x3f)));
		AssertRenderQuotedByte(pOut,(int)(0x80 | ((c >> 6) & 0x3f)));
		AssertRenderQuotedByte(pOut,(int)(0x80 | (c & 0x3f)));
	}
}
/*
 * Render a single-quoted-source string (or nowdoc body): only \\ and \' are
 * escape sequences there; any other backslash is a literal byte.
 */
static void AssertRenderSglString(SyBlob *pOut,const char *z,sxu32 n)
{
	sxu32 i = 0;
	SyBlobAppend(pOut,"'",1);
	while( i < n ){
		if( z[i] == '\\' && i + 1 < n && (z[i+1] == '\\' || z[i+1] == '\'') ){
			AssertRenderQuotedByte(pOut,z[i+1]);
			i += 2;
		}else{
			AssertRenderQuotedByte(pOut,z[i]);
			i++;
		}
	}
	SyBlobAppend(pOut,"'",1);
}
/*
 * Render a double-quoted-source string (or heredoc body) with php's escape
 * processing — the value bytes are what php's AST holds, and the export prints
 * them single-quoted. An UNKNOWN escape keeps the backslash and the character,
 * matching php's string semantics.
 */
static void AssertRenderDblString(SyBlob *pOut,const char *z,sxu32 n)
{
	sxu32 i = 0;
	SyBlobAppend(pOut,"'",1);
	while( i < n ){
		int c = z[i];
		int d;
		if( c != '\\' || i + 1 >= n ){
			AssertRenderQuotedByte(pOut,c);
			i++;
			continue;
		}
		d = z[i+1];
		i += 2;
		switch(d){
		case 'n': AssertRenderQuotedByte(pOut,'\n'); break;
		case 't': AssertRenderQuotedByte(pOut,'\t'); break;
		case 'r': AssertRenderQuotedByte(pOut,'\r'); break;
		case 'v': AssertRenderQuotedByte(pOut,'\v'); break;
		case 'f': AssertRenderQuotedByte(pOut,'\f'); break;
		case 'e': AssertRenderQuotedByte(pOut,0x1b); break;
		case '\\': AssertRenderQuotedByte(pOut,'\\'); break;
		case '"': AssertRenderQuotedByte(pOut,'"'); break;
		case '$': AssertRenderQuotedByte(pOut,'$'); break;
		case 'x': case 'X': {
			/* Up to two hex digits; a bare \x is literal. */
			int nHex = 0, v = 0;
			while( nHex < 2 && i < n && (unsigned char)z[i] < 0x80 && SyisHex((unsigned char)z[i]) ){
				v = (v << 4) | SyHexToint((unsigned char)z[i]);
				i++; nHex++;
			}
			if( nHex > 0 ){
				AssertRenderQuotedByte(pOut,v);
			}else{
				AssertRenderQuotedByte(pOut,'\\');
				AssertRenderQuotedByte(pOut,d);
			}
			break;
		}
		case 'u': {
			/* \u{HEX+} — anything else keeps the backslash (php). */
			if( i < n && z[i] == '{' ){
				sxu32 v = 0; sxu32 j = i + 1; int nHex = 0;
				while( j < n && (unsigned char)z[j] < 0x80 && SyisHex((unsigned char)z[j]) && nHex < 8 ){
					v = (v << 4) | (sxu32)SyHexToint((unsigned char)z[j]);
					j++; nHex++;
				}
				if( nHex > 0 && j < n && z[j] == '}' ){
					AssertRenderUtf8(pOut,v);
					i = j + 1;
					break;
				}
			}
			AssertRenderQuotedByte(pOut,'\\');
			AssertRenderQuotedByte(pOut,d);
			break;
		}
		default:
			if( d >= '0' && d <= '7' ){
				/* Up to three octal digits (the first was d). */
				int nOct = 1, v = d - '0';
				while( nOct < 3 && i < n && z[i] >= '0' && z[i] <= '7' ){
					v = (v << 3) | (z[i] - '0');
					i++; nOct++;
				}
				AssertRenderQuotedByte(pOut,v & 0xff);
			}else{
				AssertRenderQuotedByte(pOut,'\\');
				AssertRenderQuotedByte(pOut,d);
			}
			break;
		}
	}
	SyBlobAppend(pOut,"'",1);
}
/*
 * Append a double in php's AST-export shape: the shortest round-tripping
 * decimal, with a forced ".0" fraction when the digits alone look integral
 * (1e3 -> "1000.0", 1e20 -> "1.0E+20") — the var_export float shape.
 */
static void AssertRenderReal(SyBlob *pOut,ph7_real rVal)
{
#ifdef PH7_OMIT_FLOATING_POINT
	/* No floating point: ph7_real IS sxi64, there is no shortest-round-trip
	 * decimal to search for and no ".0" to force, so the value renders as the
	 * integer it is -- the same shape the INTEGER arm below emits. Taking
	 * ph7_real rather than double is what keeps the two call sites from
	 * narrowing (MSVC /W4 makes that C4244, and /WX makes it an error). */
	SyBlobFormat(pOut,"%qd",(sxi64)rVal);
#else
	sxu32 nBefore = SyBlobLength(pOut);
	const char *zOut;
	sxu32 i, nAfter;
	int bPlain = 1;
	PH7_AppendShortestReal(pOut,rVal);
	zOut = (const char *)SyBlobData(pOut);
	nAfter = SyBlobLength(pOut);
	for( i = nBefore; i < nAfter; i++ ){
		if( !((zOut[i] >= '0' && zOut[i] <= '9') || zOut[i] == '-') ){
			bPlain = 0;
			break;
		}
	}
	if( bPlain ){
		SyBlobAppend(pOut,".0",2);
	}
#endif /* PH7_OMIT_FLOATING_POINT */
}
/*
 * Render the token span [pIn, pEnd) — a direct assert() call's first argument —
 * into pOut in php's zend_ast_export shape (see the block comment above).
 * Total: every span renders to SOMETHING (unknown constructs fall back to
 * their raw token text), so the capture never aborts a compile.
 */
PH7_PRIVATE void PH7_GenRenderAssertSpan(ph7_gen_state *pGen,SyToken *pIn,SyToken *pEnd,SyBlob *pOut)
{
	sxu8 aParen[64]; /* 1 = this '(' depth is an array(...) literal rendered as [...] */
	sxu32 nParen = 0;
	int iPrev = ASRT_START;
	int bArrayOpen = 0; /* the next '(' belongs to a suppressed `array` keyword */
	sxu8 aBrace[64];       /* ASRT_BR_* kind (+flags) of each open '{' */
	sxu32 aBraceNest[64];  /* the ( [ nesting each '{' opened at */
	sxu32 nBrace = 0;
	sxu32 nSqb = 0;        /* open '[' count (aParen tracks the '(' ones) */
	int nIndent = 0;
	int bPendingNl = 0;    /* the next token starts a new statement line */
	int bBlankLine = 0;    /* ... after a blank line (a named declaration ended) */
	int iHead = 0;         /* the brace kind the next '{' opens (0 = BLOCK) */
	sxu32 nHeadNest = 0;   /* ... at this ( [ nesting: a property hook's '{'
	                        * inside a constructor's parameters is not the body */
	int bFuncHeader = 0;   /* between `function`/`fn` and its body */
	int bCaseHead = 0;     /* a `case`/`default` label awaits its ':' */
	int bLastComma = 0;    /* the last emitted token was a ',' */
	SyToken *pStart;
	/* php drops every redundant paren when re-deriving source from the AST;
	 * dropping the OUTERMOST pair(s) is the token-level equivalent for the
	 * common `assert((...))` spelling. */
	while( pIn < pEnd - 1 && (pIn->nType & PH7_TK_LPAREN) && (pEnd[-1].nType & PH7_TK_RPAREN) ){
		SyToken *p;
		sxi32 iDepth = 0;
		SyToken *pMatch = 0;
		for( p = pIn; p < pEnd; p++ ){
			if( p->nType & PH7_TK_LPAREN ){
				iDepth++;
			}else if( p->nType & PH7_TK_RPAREN ){
				iDepth--;
				if( iDepth == 0 ){ pMatch = p; break; }
			}
		}
		if( pMatch != &pEnd[-1] ){
			break;
		}
		pIn++;
		pEnd--;
	}
	pStart = pIn;
	for( ; pIn < pEnd ; pIn++ ){
		SyToken *pTok = pIn;
		SyToken *pPrevTok = pIn > pStart ? &pIn[-1] : 0;
		const char *zTxt = pTok->sData.zString;
		sxu32 nTxt = pTok->sData.nByte;
		sxu32 nNest = nParen + nSqb;
		int iTop = nBrace > 0 && nBrace <= sizeof(aBrace) ? aBrace[nBrace-1] : -1;
		int bAtLevel = iTop >= 0 && nNest == aBraceNest[nBrace-1];
		int bKwParen = 0;
		int iCls;
		sxu32 nMark;
		/* --- statement layout ------------------------------------------- */
		if( pTok->nType & PH7_TK_OCB ){
			int bHeadBody = iHead && nNest == nHeadNest;
			int iKind = bHeadBody ? iHead : ASRT_BR_BLOCK;
			if( pPrevTok && ((pPrevTok->nType & PH7_TK_DOLLAR) || AssertTokIsAccess(pPrevTok)) ){
				iKind = ASRT_BR_EXPR;
			}
			if( nBrace < sizeof(aBrace) ){
				aBrace[nBrace] = (sxu8)iKind;
				aBraceNest[nBrace] = nNest;
			}
			nBrace++;
			bLastComma = 0;
			if( iKind == ASRT_BR_EXPR ){
				SyBlobAppend(pOut,"{",1);
				iPrev = ASRT_OPEN;
				continue;
			}
			if( bHeadBody || !iHead ){
				iHead = 0;
				bFuncHeader = 0;
			}
			if( bPendingNl ){
				AssertRenderNewline(pOut,nIndent,bBlankLine);
				bPendingNl = bBlankLine = 0;
			}else if( iPrev != ASRT_START ){
				SyBlobAppend(pOut," ",1);
			}
			SyBlobAppend(pOut,"{",1);
			nIndent++;
			bPendingNl = 1;
			iPrev = ASRT_OPEN;
			continue;
		}
		if( (pTok->nType & PH7_TK_CCB) && nBrace > 0 ){
			int iKind = iTop < 0 ? ASRT_BR_BLOCK : iTop;
			SyToken *pNext = &pIn[1] < pEnd ? &pIn[1] : 0;
			nBrace--;
			if( iKind == ASRT_BR_EXPR ){
				SyBlobAppend(pOut,"}",1);
				iPrev = ASRT_CLOSE;
				continue;
			}
			/* php ends every match arm, the last one included, with a comma. */
			if( (iKind & 0x0f) == ASRT_BR_MATCH && !bLastComma ){
				SyBlobAppend(pOut,",",1);
			}
			if( iKind & ASRT_BR_INCASE ){
				nIndent--;
			}
			nIndent--;
			AssertRenderNewline(pOut,nIndent,bBlankLine);
			bPendingNl = bBlankLine = 0;
			SyBlobAppend(pOut,"}",1);
			bLastComma = 0;
			iPrev = ASRT_OPERAND;
			/* A closed statement body ends its line unless the construct goes
			 * on (`} else`, `} catch`, do's `} while`) or the body was an
			 * expression's (a closure followed by `;`, `)`, `,` ...). */
			if( pNext && nBrace > 0 && nBrace <= sizeof(aBrace) && aBrace[nBrace-1] != ASRT_BR_EXPR
			 && !(pNext->nType & (PH7_TK_SEMI|PH7_TK_RPAREN|PH7_TK_COMMA|PH7_TK_CSB|PH7_TK_CCB))
			 && !AssertTokIsAccess(pNext)
			 && !AssertTokIs(pNext,"else") && !AssertTokIs(pNext,"elseif")
			 && !AssertTokIs(pNext,"catch") && !AssertTokIs(pNext,"finally")
			 && !((iKind & 0x0f) == ASRT_BR_DO && AssertTokIs(pNext,"while")) ){
				bPendingNl = 1;
				bBlankLine = (iKind & ASRT_BR_NAMED) != 0;
			}else if( pNext && (pNext->nType & PH7_TK_CCB) && (iKind & ASRT_BR_NAMED) ){
				bBlankLine = 1; /* the enclosing '}' starts the line after it */
			}
			continue;
		}
		if( (pTok->nType & PH7_TK_SEMI) ){
			SyBlobAppend(pOut,";",1);
			bLastComma = 0;
			if( bAtLevel && iTop != ASRT_BR_EXPR ){
				bPendingNl = 1;
				if( nNest == nHeadNest ){
					/* A bodiless method is a declaration too: a blank line follows. */
					bBlankLine = (iHead & ASRT_BR_NAMED) && (iHead & 0x0f) == ASRT_BR_FUNC;
					iHead = 0;
					bFuncHeader = 0;
				}
				iPrev = ASRT_START;
			}else{
				iPrev = ASRT_COMMA; /* a for-clause separator */
			}
			continue;
		}
		if( bPendingNl ){
			/* A new statement line; a case label closes the previous body. */
			if( bAtLevel && (iTop & 0x0f) == ASRT_BR_SWITCH && (iTop & ASRT_BR_INCASE)
			 && (AssertTokIs(pTok,"case") || AssertTokIs(pTok,"default")) ){
				nIndent--;
				aBrace[nBrace-1] = (sxu8)(aBrace[nBrace-1] & ~ASRT_BR_INCASE);
			}
			AssertRenderNewline(pOut,nIndent,bBlankLine);
			bPendingNl = bBlankLine = 0;
			iPrev = ASRT_START;
			if( bAtLevel && (iTop & 0x0f) == ASRT_BR_CLASS ){
				sxu32 nBefore = SyBlobLength(pOut);
				SyToken *pAfter = AssertRenderMemberModifiers(pIn,pEnd,pOut);
				if( SyBlobLength(pOut) != nBefore ){
					iPrev = ASRT_OPERAND;
				}
				if( pAfter != pIn ){
					pIn = pAfter - 1;
					continue;
				}
			}
		}
		if( (pTok->nType & PH7_TK_COLON) && bAtLevel && bCaseHead && (iTop & 0x0f) == ASRT_BR_SWITCH ){
			SyBlobAppend(pOut,":",1);
			bCaseHead = 0;
			nIndent++;
			aBrace[nBrace-1] = (sxu8)(aBrace[nBrace-1] | ASRT_BR_INCASE);
			bPendingNl = 1;
			iPrev = ASRT_START;
			continue;
		}
		if( (pTok->nType & PH7_TK_COLON) && pPrevTok && (pPrevTok->nType & (PH7_TK_ID|PH7_TK_KEYWORD))
		 && pIn - 1 > pStart && (pIn[-2].nType & (PH7_TK_LPAREN|PH7_TK_COMMA)) ){
			/* A named argument: `f(a: 1)`. */
			SyBlobAppend(pOut,":",1);
			iPrev = ASRT_COMMA;
			continue;
		}
		if( (pTok->nType & PH7_TK_COLON) && (iHead & 0x0f) == ASRT_BR_CLASS && nNest == nHeadNest ){
			/* An enum's backing type: `enum E: int`. */
			SyBlobAppend(pOut,":",1);
			iPrev = ASRT_COMMA;
			continue;
		}
		if( (pTok->nType & PH7_TK_COLON) && bFuncHeader && pPrevTok && (pPrevTok->nType & PH7_TK_RPAREN) ){
			/* A return type: `function (): int`. */
			SyBlobAppend(pOut,":",1);
			iPrev = ASRT_COMMA;
			continue;
		}
		if( (pTok->nType & PH7_TK_COMMA) && bAtLevel && (iTop & 0x0f) == ASRT_BR_MATCH ){
			SyBlobAppend(pOut,",",1);
			bLastComma = 1;
			bPendingNl = 1;
			iPrev = ASRT_START;
			continue;
		}
		if( pTok->nType & PH7_TK_VOID_CAST ){
			if( iPrev != ASRT_START && aAsrtAfter[iPrev] != ASRT_SP_NONE ){
				SyBlobAppend(pOut," ",1);
			}
			SyBlobAppend(pOut,"(void)",sizeof("(void)")-1);
			bLastComma = 0;
			iPrev = ASRT_UNARY;
			continue;
		}
		bLastComma = 0;
		if( (pTok->nType & (PH7_TK_ID|PH7_TK_KEYWORD)) && !(pPrevTok && AssertTokIsAccess(pPrevTok)) ){
			/* Construct heads: the kind of the brace their body opens. */
			int bNamed = !(pPrevTok && AssertTokIs(pPrevTok,"new"));
			int iWas = iHead;
			if( AssertTokIs(pTok,"function") && !(pPrevTok && AssertTokIs(pPrevTok,"use")) ){
				SyToken *pName = &pIn[1] < pEnd ? &pIn[1] : 0;
				if( pName && (pName->nType & PH7_TK_AMPER) && &pIn[2] < pEnd ){
					pName = &pIn[2];
				}
				iHead = ASRT_BR_FUNC | ((pName && !(pName->nType & PH7_TK_LPAREN)) ? ASRT_BR_NAMED : 0);
				bFuncHeader = 1;
			}else if( AssertTokIs(pTok,"fn") ){
				bFuncHeader = 1;
			}else if( AssertTokIs(pTok,"class") || AssertTokIs(pTok,"interface")
				|| AssertTokIs(pTok,"trait") || AssertTokIs(pTok,"enum") ){
				iHead = ASRT_BR_CLASS | (bNamed ? ASRT_BR_NAMED : 0);
			}else if( AssertTokIs(pTok,"match") ){
				iHead = ASRT_BR_MATCH;
			}else if( AssertTokIs(pTok,"switch") ){
				iHead = ASRT_BR_SWITCH;
			}else if( AssertTokIs(pTok,"do") ){
				iHead = ASRT_BR_DO;
			}else if( bAtLevel && (iTop & 0x0f) == ASRT_BR_SWITCH
				&& (AssertTokIs(pTok,"case") || AssertTokIs(pTok,"default")) ){
				bCaseHead = 1;
			}
			if( iHead != iWas ){
				nHeadNest = nNest;
			}
		}
		if( (pTok->nType & PH7_TK_ARRAY_OP) && bFuncHeader && iHead == 0 ){
			bFuncHeader = 0; /* an arrow function's body begins */
		}
		if( (pTok->nType & PH7_TK_LPAREN) && pPrevTok ){
			/* php's export spaces a control keyword, and a closure's
			 * `function`, from its parenthesis: `if (`, `function (`. */
			bKwParen = AssertTokIs(pPrevTok,"if") || AssertTokIs(pPrevTok,"elseif")
				|| AssertTokIs(pPrevTok,"while") || AssertTokIs(pPrevTok,"for")
				|| AssertTokIs(pPrevTok,"foreach") || AssertTokIs(pPrevTok,"switch")
				|| AssertTokIs(pPrevTok,"catch") || AssertTokIs(pPrevTok,"match")
				|| AssertTokIs(pPrevTok,"function") || AssertTokIs(pPrevTok,"declare");
			if( pIn - 1 > pStart && AssertTokIsAccess(&pIn[-2]) ){
				bKwParen = 0; /* $o->match(...) is a method call */
			}
		}
		/* --- classify + pre-token handling ------------------------------ */
		if( pTok->nType & PH7_TK_LPAREN ){
			iCls = ASRT_OPEN;
		}else if( pTok->nType & PH7_TK_RPAREN ){
			iCls = ASRT_CLOSE;
		}else if( pTok->nType & (PH7_TK_OSB|PH7_TK_CSB) ){
			iCls = (pTok->nType & PH7_TK_OSB) ? ASRT_OPEN : ASRT_CLOSE;
		}else if( pTok->nType & PH7_TK_COMMA ){
			/* php's export never prints a trailing comma. */
			if( &pIn[1] < pEnd && (pIn[1].nType & (PH7_TK_RPAREN|PH7_TK_CSB)) ){
				continue;
			}
			iCls = ASRT_COMMA;
		}else if( pTok->nType & PH7_TK_DOLLAR ){
			iCls = ASRT_UNARY; /* operand-like before, glued to its name after */
		}else if( pTok->nType & PH7_TK_NSSEP ){
			iCls = ASRT_GLUE;
		}else if( pTok->nType & PH7_TK_ELLIPSIS ){
			iCls = ASRT_UNARY;
		}else if( pTok->nType & PH7_TK_OP ){
			iCls = ASRT_BINOP;
			if( nTxt > 0 ){
				int c0 = zTxt[0];
				if( c0 == '(' ){
					iCls = ASRT_UNARY; /* lexer-merged cast token `(int)` */
				}else if( nTxt == 2 && (SyMemcmp(zTxt,"->",2) == 0 || SyMemcmp(zTxt,"::",2) == 0
						|| SyMemcmp(zTxt,"++",2) == 0 || SyMemcmp(zTxt,"--",2) == 0) ){
					iCls = ASRT_GLUE;
				}else if( nTxt == 3 && SyMemcmp(zTxt,"?->",3) == 0 ){
					iCls = ASRT_GLUE;
				}else if( nTxt == 1 && (c0 == '!' || c0 == '~' || c0 == '@') ){
					iCls = ASRT_UNARY;
				}else if( nTxt == 1 && (c0 == '-' || c0 == '+' || c0 == '&') ){
					/* Unary when nothing operand-like precedes. */
					if( iPrev == ASRT_START || iPrev == ASRT_BINOP || iPrev == ASRT_UNARY
					 || iPrev == ASRT_OPEN || iPrev == ASRT_COMMA ){
						iCls = ASRT_UNARY;
					}
				}else if( pTok->nType & PH7_TK_ID ){
					/* Alpha operators: and/or normalize to php's export spelling;
					 * new/clone read as prefix keywords (operand spacing). */
					if( nTxt == 3 && SyStrnicmp(zTxt,"and",3) == 0 ){
						zTxt = "&&"; nTxt = 2;
					}else if( nTxt == 2 && SyStrnicmp(zTxt,"or",2) == 0 ){
						zTxt = "||"; nTxt = 2;
					}else if( (nTxt == 3 && SyStrnicmp(zTxt,"new",3) == 0)
						|| (nTxt == 5 && SyStrnicmp(zTxt,"clone",5) == 0) ){
						iCls = ASRT_OPERAND;
					}
				}
			}
		}else if( pTok->nType & (PH7_TK_EQUAL|PH7_TK_ARRAY_OP|PH7_TK_COLON|PH7_TK_AMPER) ){
			iCls = ASRT_BINOP;
		}else if( pTok->nType & (PH7_TK_ID|PH7_TK_KEYWORD) ){
			iCls = ASRT_OPERAND;
			/* `array` `(` — php's AST holds one list node for both spellings and
			 * always exports `[...]`. Suppress the keyword (it lexes as a KEYWORD
			 * token, not an ID); the '(' renders '['. */
			if( nTxt == 5 && SyStrnicmp(zTxt,"array",5) == 0
			 && &pIn[1] < pEnd && (pIn[1].nType & PH7_TK_LPAREN) ){
				bArrayOpen = 1;
				continue;
			}
		}else{
			/* keywords (true/false/null/fn/match/...), numbers, strings,
			 * member names, '{'/'}' and anything unforeseen */
			iCls = ASRT_OPERAND;
		}
		/* A nullable type in a function header: `(?int $a)`, `(): ?int`. */
		if( iCls == ASRT_BINOP && nTxt == 1 && zTxt[0] == '?' && bFuncHeader && pPrevTok
		 && (pPrevTok->nType & (PH7_TK_LPAREN|PH7_TK_COMMA|PH7_TK_COLON)) ){
			iCls = ASRT_UNARY;
		}
		/* Elvis `? :` — php exports the two-token form as `?:`. */
		if( iCls == ASRT_BINOP && nTxt == 1 && zTxt[0] == '?'
		 && &pIn[1] < pEnd && (pIn[1].nType & PH7_TK_COLON) ){
			nMark = SyBlobLength(pOut);
			if( iPrev != ASRT_START && nMark > 0 ){
				SyBlobAppend(pOut," ",1);
			}
			SyBlobAppend(pOut,"?:",2);
			pIn++; /* consume the ':' */
			iPrev = ASRT_BINOP;
			continue;
		}
		/* --- spacing ---------------------------------------------------- */
		if( iPrev != ASRT_START ){
			int iAfter = aAsrtAfter[iPrev];
			int iBefore = aAsrtBefore[iCls];
			if( iAfter == ASRT_SP_FORCE || iBefore == ASRT_SP_FORCE || bKwParen
			 || (iAfter == ASRT_SP_WANT && iBefore == ASRT_SP_WANT) ){
				SyBlobAppend(pOut," ",1);
			}
		}
		/* --- emit ------------------------------------------------------- */
		if( pTok->nType & PH7_TK_LPAREN ){
			if( nParen < sizeof(aParen) ){
				aParen[nParen] = (sxu8)bArrayOpen;
			}
			nParen++;
			SyBlobAppend(pOut,bArrayOpen ? "[" : "(",1);
			bArrayOpen = 0;
		}else if( pTok->nType & PH7_TK_RPAREN ){
			int bArr = 0;
			if( nParen > 0 ){
				nParen--;
				if( nParen < sizeof(aParen) ){
					bArr = aParen[nParen];
				}
			}
			SyBlobAppend(pOut,bArr ? "]" : ")",1);
		}else if( pTok->nType & (PH7_TK_INTEGER|PH7_TK_REAL) ){
			char zScratch[GEN_NUM_SCRATCH];
			char *zAlloc = 0;
			SyString sNum;
			if( GenStateStripNumericSeparators(&pGen->pVm->sAllocator,&pTok->sData,
					zScratch,sizeof(zScratch),&sNum,&zAlloc) != SXRET_OK ){
				SyBlobAppend(pOut,zTxt,nTxt); /* alloc failure: raw text */
			}else if( pTok->nType & PH7_TK_INTEGER ){
				ph7_real rOverflow = 0;
				int bDecimalOverflow = 0;
				if( GenStateIntLiteralOverflows(&sNum,&rOverflow,&bDecimalOverflow) ){
					if( bDecimalOverflow ){
						SyStrToReal(sNum.zString,sNum.nByte,(void *)&rOverflow,0);
					}
					AssertRenderReal(pOut,rOverflow);
				}else{
					SyBlobFormat(pOut,"%qd",PH7_TokenValueToInt64(&sNum));
				}
			}else{
				ph7_real rVal = 0;
				SyStrToReal(sNum.zString,sNum.nByte,(void *)&rVal,0);
				AssertRenderReal(pOut,rVal);
			}
			if( zAlloc ){
				SyMemBackendFree(&pGen->pVm->sAllocator,zAlloc);
			}
		}else if( pTok->nType & (PH7_TK_SSTR|PH7_TK_NOWDOC) ){
			AssertRenderSglString(pOut,zTxt,nTxt);
		}else if( pTok->nType & (PH7_TK_DSTR|PH7_TK_HEREDOC) ){
			if( SyByteFind(zTxt,nTxt,'$',0) == SXRET_OK ){
				/* Interpolated: php exports its interpolation AST in a
				 * double-quoted form; the raw source is the token-level
				 * equivalent. */
				SyBlobAppend(pOut,"\"",1);
				SyBlobAppend(pOut,zTxt,nTxt);
				SyBlobAppend(pOut,"\"",1);
			}else{
				AssertRenderDblString(pOut,zTxt,nTxt);
			}
		}else{
			SyBlobAppend(pOut,zTxt,nTxt);
		}
		iPrev = iCls;
	}
}
