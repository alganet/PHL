/**
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#ifdef PH7_ENABLE_PCRE
#define PCRE2_CODE_UNIT_WIDTH 8
#include <pcre2.h>
#include <stdlib.h>
#include <string.h>
#include "ph7int.h"

/*
 * The last-error code lives in ph7_vm::iPcreLastError (per-VM).
 *
 * The compiled-regex cache below is shared across VMs.  pcre2_code objects
 * are immutable after compilation and safe to read concurrently; only the
 * insert/evict path mutates the cache, which is fine in PHL's current
 * single-threaded-execution model.  If PHL ever runs VMs on parallel
 * threads, the cache needs a mutex around PcreCache_Insert.
 */

/* ===== PREG_* constant values (matching PHP) ===== */
#define PHP_PREG_PATTERN_ORDER       1
#define PHP_PREG_SET_ORDER           2
#define PHP_PREG_OFFSET_CAPTURE      256
#define PHP_PREG_UNMATCHED_AS_NULL   512

#define PHP_PREG_SPLIT_NO_EMPTY          1
#define PHP_PREG_GREP_INVERT             1  /* preg_grep()'s only flag */
#define PHP_PREG_SPLIT_DELIM_CAPTURE     2
#define PHP_PREG_SPLIT_OFFSET_CAPTURE    4

#define PHP_PREG_NO_ERROR                0
#define PHP_PREG_INTERNAL_ERROR          1
#define PHP_PREG_BACKTRACK_LIMIT_ERROR   2
#define PHP_PREG_RECURSION_LIMIT_ERROR   3
#define PHP_PREG_BAD_UTF8_ERROR          4
#define PHP_PREG_BAD_UTF8_OFFSET_ERROR   5
#define PHP_PREG_JIT_STACKLIMIT_ERROR    6

/* ===== Compiled-regex cache ===== */
#define PCRE_CACHE_SIZE 16

typedef struct PcreCacheEntry PcreCacheEntry;
struct PcreCacheEntry {
	char *zPattern;          /* Full PHP pattern string (heap copy) */
	sxu32 nLen;
	pcre2_code *pCode;
	sxu32 nCaptureCount;
	sxu32 iLastUsed;
};

static PcreCacheEntry aCache[PCRE_CACHE_SIZE];
static sxu32 nCacheUsed = 0;
static sxu32 iCacheClock = 0;

static pcre2_code *PcreCache_Find(const char *zPattern, sxu32 nLen, sxu32 *pCaptureCount)
{
	sxu32 i;
	for( i = 0; i < nCacheUsed; i++ ){
		if( aCache[i].nLen == nLen && SyMemcmp(aCache[i].zPattern, zPattern, nLen) == 0 ){
			aCache[i].iLastUsed = ++iCacheClock;
			if( pCaptureCount ){
				*pCaptureCount = aCache[i].nCaptureCount;
			}
			return aCache[i].pCode;
		}
	}
	return 0;
}

static void PcreCache_Insert(const char *zPattern, sxu32 nLen, pcre2_code *pCode, sxu32 nCaptureCount)
{
	PcreCacheEntry *pEntry;
	char *zCopy;
	/* Allocate the pattern copy first, before touching the cache */
	zCopy = (char *)malloc(nLen + 1);
	if( zCopy == 0 ){
		/* OOM — pCode is not cached; it leaks but remains usable by the caller */
		return;
	}
	SyMemcpy(zPattern, zCopy, nLen);
	zCopy[nLen] = 0;
	if( nCacheUsed < PCRE_CACHE_SIZE ){
		pEntry = &aCache[nCacheUsed++];
	}else{
		/* Evict LRU */
		sxu32 iMin = aCache[0].iLastUsed;
		sxu32 iMinIdx = 0;
		sxu32 i;
		for( i = 1; i < PCRE_CACHE_SIZE; i++ ){
			if( aCache[i].iLastUsed < iMin ){
				iMin = aCache[i].iLastUsed;
				iMinIdx = i;
			}
		}
		pEntry = &aCache[iMinIdx];
		pcre2_code_free(pEntry->pCode);
		free(pEntry->zPattern);
	}
	pEntry->zPattern = zCopy;
	pEntry->nLen = nLen;
	pEntry->pCode = pCode;
	pEntry->nCaptureCount = nCaptureCount;
	pEntry->iLastUsed = ++iCacheClock;
}

/* ===== Delimiter parser =====
 *
 * php reads the pattern STRING before it ever reaches PCRE2: leading
 * whitespace, one delimiter byte, the body up to its close, then the
 * modifier letters. Two rules in there are easy to get wrong and both
 * mis-match SILENTLY rather than refusing:
 *
 *  - the four bracket delimiters scan for their MATCHING close, counting
 *    nesting, so `{^a{2}$}` is the whole `^a{2}$` and not `^a{2` (which
 *    compiles fine as a literal and then never matches);
 *  - php's leading-whitespace skip is isspace(), not "every byte <= 0x20",
 *    so "\x01^a$\x01" is a pattern delimited by \x01 and a NUL delimiter is
 *    refused rather than skipped over.
 */
#define PCRE_PARSE_OK             0
#define PCRE_PARSE_EMPTY          1  /* Empty pattern string */
#define PCRE_PARSE_BAD_DELIMITER  2  /* Alphanumeric, backslash, or NUL delimiter */
#define PCRE_PARSE_NO_ENDING      3  /* No closing delimiter found */
#define PCRE_PARSE_BAD_MODIFIER   4  /* A letter after the close php does not know */

static sxi32 PcreParsePattern(
	const char *zInput, int nInputLen,
	const char **pPattern, int *pnPatternLen,
	const char **pFlags, int *pnFlagLen,
	char *pCloseDelim, int *pbPaired)
{
	const char *zEnd = &zInput[nInputLen];
	const char *z = zInput;
	char cOpen, cClose;
	const char *pStart;
	int nDepth;

	/* Delimiter details for a "no ending delimiter" diagnostic (php names it) */
	*pCloseDelim = 0;
	*pbPaired = 0;
	/* Skip leading whitespace -- php's isspace() set exactly */
	while( z < zEnd && SyisSpace((unsigned char)*z) ){
		z++;
	}
	if( z >= zEnd ){
		return PCRE_PARSE_EMPTY;
	}
	cOpen = *z;
	/* Must not be alphanumeric, backslash, or NUL. Any other control byte IS a
	 * delimiter here -- only the six isspace() bytes were consumed above. */
	if( cOpen == 0 || SyisAlphaNum((unsigned char)cOpen) || cOpen == '\\' ){
		return PCRE_PARSE_BAD_DELIMITER;
	}
	/* Paired delimiters. A CLOSING bracket opens a pattern of its own and
	 * closes on itself -- `)^a$)` is php's, and it scans without nesting. */
	switch( cOpen ){
		case '(': cClose = ')'; break;
		case '[': cClose = ']'; break;
		case '{': cClose = '}'; break;
		case '<': cClose = '>'; break;
		default:  cClose = cOpen; break;
	}
	*pCloseDelim = cClose;
	*pbPaired = (cOpen != cClose);
	z++; /* Skip opening delimiter */
	pStart = z;
	/* Scan for the MATCHING close, respecting backslash escapes: every unescaped
	 * open raises the nesting level and every unescaped close lowers it. This is
	 * a bracket count and nothing else -- a close inside a character class or a
	 * quantifier still counts, which is why `{[{}]}` is the pattern `[{}]`.
	 * An unpaired delimiter falls out of the same loop with no nesting to count:
	 * its close IS its open, so the first one ends the body. */
	nDepth = 1;
	while( z < zEnd ){
		if( *z == '\\' && z + 1 < zEnd ){
			z += 2; /* Skip escaped char */
			continue;
		}
		if( *z == cClose && --nDepth <= 0 ){
			break;
		}
		if( *z == cOpen ){
			nDepth++;
		}
		z++;
	}
	if( z >= zEnd ){
		return PCRE_PARSE_NO_ENDING; /* No closing delimiter */
	}
	*pPattern = pStart;
	*pnPatternLen = (int)(z - pStart);
	z++; /* Skip closing delimiter */
	*pFlags = z;
	*pnFlagLen = (int)(zEnd - z);
	return PH7_OK;
}

/* ===== Flag mapper =====
 *
 * php SCREENS the modifiers and refuses the pattern on the first byte it does
 * not know, before PCRE2 is asked to compile anything -- so `)(\d+))`, whose
 * body is `(\d+`, is "Unknown modifier ')'" and never a compile failure.
 * Space, LF and CR are ignored (a heredoc'd pattern keeps its newline); TAB,
 * VT and FF are not.
 */
static sxi32 PcreMapFlags(
	const char *zFlags, int nFlagLen,
	uint32_t *pCompileOpts, unsigned char *pBadFlag)
{
	int i;
	*pCompileOpts = 0;
	*pBadFlag = 0;
	for( i = 0; i < nFlagLen; i++ ){
		switch( zFlags[i] ){
			case 'i': *pCompileOpts |= PCRE2_CASELESS; break;
			case 'm': *pCompileOpts |= PCRE2_MULTILINE; break;
			case 's': *pCompileOpts |= PCRE2_DOTALL; break;
			case 'x': *pCompileOpts |= PCRE2_EXTENDED; break;
			case 'u':
				/* ...and php turns \C off under it: the one-code-unit escape
				 * can split a UTF-8 character */
				*pCompileOpts |= PCRE2_UTF | PCRE2_UCP | PCRE2_NEVER_BACKSLASH_C;
				break;
			case 'A': *pCompileOpts |= PCRE2_ANCHORED; break;
			case 'D': *pCompileOpts |= PCRE2_DOLLAR_ENDONLY; break;
			case 'U': *pCompileOpts |= PCRE2_UNGREEDY; break;
			case 'J': *pCompileOpts |= PCRE2_DUPNAMES; break;
			case 'n': *pCompileOpts |= PCRE2_NO_AUTO_CAPTURE; break;
			case 'S': /* Study hint — no-op in PCRE2 */ break;
			case 'X': /* PCRE1's "extra" strictness — no-op in PCRE2 */ break;
			case ' ': case '\n': case '\r': /* php ignores these three */ break;
			default:
				*pBadFlag = (unsigned char)zFlags[i];
				return PCRE_PARSE_BAD_MODIFIER;
		}
	}
	return PH7_OK;
}

/* ===== Compile helper =====
 *
 * PcreCompileQuiet is the whole of it; PcreCompile is that plus php's E_WARNING.
 * The split exists because a caller may have to WORD the failure itself: php's
 * SPL wraps the compile in zend_replace_error_handling(EH_THROW,
 * InvalidArgumentException), so `new RegexIterator($it, 'nodelim')` raises an
 * exception carrying this exact text instead of warning. Nothing else may
 * reproduce these six messages -- they are php's, verbatim, in one place.
 */
static pcre2_code *PcreCompileQuiet(
	ph7_vm *pVm,
	const char *zFullPattern, int nLen,
	sxu32 *pCaptureCount,
	char *zErr, sxu32 nErr)
{
	const char *zPat, *zFlags;
	int nPatLen, nFlagLen;
	uint32_t compileOpts;
	pcre2_code *pCode;
	PCRE2_SIZE erroffset;
	int errcode;
	sxu32 nCapture;
	sxi32 parseRc;
	char cDelim;
	int bPaired;
	unsigned char cBadFlag;

	if( nErr > 0 ){
		zErr[0] = 0;
	}
	/* Check cache first */
	pCode = PcreCache_Find(zFullPattern, (sxu32)nLen, pCaptureCount);
	if( pCode ){
		return pCode;
	}
	/* Parse delimiter */
	parseRc = PcreParsePattern(zFullPattern, nLen, &zPat, &nPatLen, &zFlags, &nFlagLen,
		&cDelim, &bPaired);
	if( parseRc != PCRE_PARSE_OK ){
		if( parseRc == PCRE_PARSE_EMPTY ){
			SyBufferFormat(zErr, nErr, "Empty regular expression");
		}else if( parseRc == PCRE_PARSE_BAD_DELIMITER ){
			SyBufferFormat(zErr, nErr,
				"Delimiter must not be alphanumeric, backslash, or NUL byte");
		}else{
			/* php names the delimiter, and distinguishes paired delimiters */
			SyBufferFormat(zErr, nErr,
				bPaired ? "No ending matching delimiter '%c' found"
				        : "No ending delimiter '%c' found", cDelim);
		}
		pVm->iPcreLastError = PHP_PREG_INTERNAL_ERROR;
		return 0;
	}
	/* Screen the modifiers. php refuses here, BEFORE the compile, so a pattern
	 * that is bad in both ways is reported as the modifier php read first. */
	if( PcreMapFlags(zFlags, nFlagLen, &compileOpts, &cBadFlag) != PCRE_PARSE_OK ){
		if( cBadFlag == 0 ){
			SyBufferFormat(zErr, nErr, "NUL byte is not a valid modifier");
		}else{
			SyBufferFormat(zErr, nErr, "Unknown modifier '%c'", (int)cBadFlag);
		}
		pVm->iPcreLastError = PHP_PREG_INTERNAL_ERROR;
		return 0;
	}
	/* Compile */
	pCode = pcre2_compile(
		(PCRE2_SPTR)zPat, (PCRE2_SIZE)nPatLen,
		compileOpts, &errcode, &erroffset, NULL);
	if( pCode == 0 ){
		PCRE2_UCHAR errbuf[256];
		pcre2_get_error_message(errcode, errbuf, sizeof(errbuf));
		SyBufferFormat(zErr, nErr,
			"Compilation failed: %s at offset %d",
			errcode == PCRE2_ERROR_BACKSLASH_C_CALLER_DISABLED
				? "using \\C is incompatible with the 'u' modifier" : (const char *)errbuf,
			(int)erroffset);
		pVm->iPcreLastError = PHP_PREG_INTERNAL_ERROR;
		return 0;
	}
	/* Get capture count */
	nCapture = 0;
	pcre2_pattern_info(pCode, PCRE2_INFO_CAPTURECOUNT, &nCapture);
	if( pCaptureCount ){
		*pCaptureCount = nCapture;
	}
	/* Cache it */
	PcreCache_Insert(zFullPattern, (sxu32)nLen, pCode, nCapture);
	pVm->iPcreLastError = PHP_PREG_NO_ERROR;
	return pCode;
}
static pcre2_code *PcreCompile(
	ph7_context *pCtx,
	const char *zFullPattern, int nLen,
	sxu32 *pCaptureCount)
{
	char zErr[288];
	pcre2_code *pCode = PcreCompileQuiet(pCtx->pVm, zFullPattern, nLen, pCaptureCount,
		zErr, sizeof(zErr));
	if( pCode == 0 && zErr[0] ){
		ph7_context_throw_error(pCtx, PH7_CTX_WARNING, zErr);
	}
	return pCode;
}
/*
 * Validate a pattern for a caller that raises its own diagnostic (php's SPL
 * promotes the warning to an InvalidArgumentException). Answers TRUE when the
 * pattern compiles; otherwise FALSE with php's text in zErr. The compiled code
 * stays in the pattern cache, so a later match pays nothing for this.
 */
PH7_PRIVATE int PH7_PcrePatternCheck(ph7_vm *pVm, const char *zPattern, int nLen,
	char *zErr, sxu32 nErr)
{
	return PcreCompileQuiet(&(*pVm), zPattern, nLen, 0, zErr, nErr) != 0;
}

/*
 * The match context every preg_* match runs under: php applies
 * pcre.backtrack_limit as PCRE2's match limit and pcre.recursion_limit as its
 * depth limit -- which php's JIT, on by default, does not consult, so the depth
 * limit only binds here when pcre.jit is off. Read per match: an ini_set()
 * between two calls is seen by the second.
 */
static pcre2_match_context *PcreMatchCtx(ph7_vm *pVm)
{
	pcre2_match_context *pCtx = (pcre2_match_context *)pVm->pPcreMatchCtx;
	sxi64 iDepth;
	if( pCtx == 0 ){
		pCtx = pcre2_match_context_create(NULL);
		if( pCtx == 0 ){
			return 0;
		}
		pVm->pPcreMatchCtx = pCtx;
	}
	pcre2_set_match_limit(pCtx,(uint32_t)pVm->iPcreBacktrackLimit);
	iDepth = pVm->bPcreJit ? 0xFFFFFFFF : pVm->iPcreRecursionLimit;
	pcre2_set_depth_limit(pCtx,(uint32_t)iDepth);
	return pCtx;
}
PH7_PRIVATE void PH7_PcreVmRelease(ph7_vm *pVm)
{
	if( pVm->pPcreMatchCtx ){
		pcre2_match_context_free((pcre2_match_context *)pVm->pPcreMatchCtx);
		pVm->pPcreMatchCtx = 0;
	}
}

/* ===== Map PCRE2 match error to PHP error code ===== */
static void PcreSetMatchError(ph7_vm *pVm, int rc)
{
	if( rc == PCRE2_ERROR_NOMATCH ){
		pVm->iPcreLastError = PHP_PREG_NO_ERROR;
	}else if( rc == PCRE2_ERROR_MATCHLIMIT ){
		pVm->iPcreLastError = PHP_PREG_BACKTRACK_LIMIT_ERROR;
	}else if( rc == PCRE2_ERROR_DEPTHLIMIT
#ifdef PCRE2_ERROR_RECURSIONLIMIT
		|| rc == PCRE2_ERROR_RECURSIONLIMIT
#endif
	){
		pVm->iPcreLastError = PHP_PREG_RECURSION_LIMIT_ERROR;
	}else if( rc == PCRE2_ERROR_BADUTFOFFSET ){
		pVm->iPcreLastError = PHP_PREG_BAD_UTF8_OFFSET_ERROR;
	}else if( rc <= PCRE2_ERROR_UTF8_ERR1 && rc >= PCRE2_ERROR_UTF8_ERR21 ){
		/* every one of PCRE2's twenty-one UTF-8 diagnostics is php's one code */
		pVm->iPcreLastError = PHP_PREG_BAD_UTF8_ERROR;
#ifdef PCRE2_ERROR_JIT_STACKLIMIT
	}else if( rc == PCRE2_ERROR_JIT_STACKLIMIT ){
		pVm->iPcreLastError = PHP_PREG_JIT_STACKLIMIT_ERROR;
#endif
	}else{
		pVm->iPcreLastError = PHP_PREG_INTERNAL_ERROR;
	}
}

/* ===== Helper: populate matches array from ovector ===== */
/*
 * Where the scan resumes after a ZERO-WIDTH match at nAt.
 *
 * php steps on by one CHARACTER, which under a UTF pattern is the whole
 * multi-byte sequence: stepping one BYTE lands INSIDE it, and pcre2_match then
 * refuses the offset (PCRE2_ERROR_BADUTFOFFSET) and the scan simply stops. So
 * `preg_split('/(?<!^)(?!$)/u', 'éÄßご')` — the unicode str_split every library
 * writes, twig's `split` filter and its `random()` among them — answered TWO
 * pieces (the first character, then all the rest) instead of four, and the same
 * one-byte step truncated preg_replace/preg_replace_callback/preg_match_all on
 * any non-ASCII subject. A continuation byte is 10xxxxxx, so skipping them is
 * the whole rule; without PCRE2_UTF the unit is the byte, as php's is.
 */
static PCRE2_SIZE PcreEmptyMatchNext(pcre2_code *pCode, const char *zSubject,
	int nSubLen, PCRE2_SIZE nAt)
{
	uint32_t nOpts = 0;
	PCRE2_SIZE n = nAt + 1;
	pcre2_pattern_info(pCode, PCRE2_INFO_ALLOPTIONS, &nOpts);
	if( nOpts & PCRE2_UTF ){
		while( n < (PCRE2_SIZE)nSubLen && (((unsigned char)zSubject[n]) & 0xC0) == 0x80 ){
			n++;
		}
	}
	return n;
}
/*
 * php's step to the next match, Perl's /g: after an EMPTY match at X it first
 * tries again AT X, anchored, with PCRE2_NOTEMPTY_ATSTART -- so a lazy
 * quantifier's non-empty match there, or one \K reports past X, is taken -- and
 * only when that fails steps one character on and searches as usual. *pbRetry
 * carries "the last match was empty" from one call to the next; *pnStart is the
 * search offset, moved by the step. *pbChecked carries "the subject has been
 * validated": PCRE2 checks a UTF subject's encoding at EVERY call, which made
 * each /u loop over a subject quadratic (a million matches in a 4 MB string
 * took minutes), so once one call has answered the rest skip the check -- as
 * php does -- every later offset being a match end or a character-stepped one.
 * Answers pcre2_match's code.
 */
static int PcreNextMatch(pcre2_code *pCode, const char *zSubject, int nSubLen,
	PCRE2_SIZE *pnStart, int *pbRetry, int *pbChecked, pcre2_match_data *pMatchData, pcre2_match_context *pMctx)
{
	uint32_t iCheck = *pbChecked ? PCRE2_NO_UTF_CHECK : 0;
	int rc;
	if( *pbRetry ){
		*pbRetry = 0;
		rc = pcre2_match(pCode, (PCRE2_SPTR)zSubject, (PCRE2_SIZE)nSubLen, *pnStart,
			PCRE2_NOTEMPTY_ATSTART | PCRE2_ANCHORED | iCheck, pMatchData, pMctx);
		if( rc != PCRE2_ERROR_NOMATCH ){
			if( rc >= 0 ){
				*pbChecked = 1;
			}
			return rc;
		}
		*pbChecked = 1;
		if( *pnStart >= (PCRE2_SIZE)nSubLen ){
			return PCRE2_ERROR_NOMATCH;
		}
		*pnStart = PcreEmptyMatchNext(pCode, zSubject, nSubLen, *pnStart);
		iCheck = PCRE2_NO_UTF_CHECK;
	}
	rc = pcre2_match(pCode, (PCRE2_SPTR)zSubject, (PCRE2_SIZE)nSubLen, *pnStart, iCheck,
		pMatchData, pMctx);
	if( rc >= 0 || rc == PCRE2_ERROR_NOMATCH ){
		*pbChecked = 1;
	}
	return rc;
}
/*
 * php reports the NAME of the (*MARK)/(*:NAME) verb the successful match path last
 * passed through, under the string key "MARK". The key exists only when the match
 * actually reached a mark -- a pattern that HAS marks but matched down an unmarked
 * branch has no MARK entry at all -- and it is a plain string even under
 * PREG_OFFSET_CAPTURE, where every other entry is a [value, offset] pair.
 *
 * phpstan/phpdoc-parser's lexer is built on it: one alternation of ~50 marked
 * branches, and `(int) $match['MARK']` is how it names the token it just read. With
 * no MARK key that read is an "Undefined array key" warning per token, which is why
 * every slevomat sniff that parses a docblock died and phpcs reported an internal
 * exception for each file.
 */
static void PcreAddMark(ph7_context *pCtx,ph7_value *pArray,pcre2_match_data *pMatchData)
{
	PCRE2_SPTR zMark = pMatchData ? pcre2_get_mark(pMatchData) : 0;
	ph7_value *pVal;
	if( zMark == 0 ){
		return;
	}
	pVal = ph7_context_new_scalar(pCtx);
	if( pVal == 0 ){
		return;
	}
	ph7_value_string(pVal,(const char *)zMark,-1);
	ph7_array_add_strkey_elem(pArray,"MARK",pVal);
	ph7_context_release_value(pCtx,pVal);
}
static void PcrePopulateMatches(
	ph7_context *pCtx,
	ph7_value *pArray,          /* Target array (apArg[2] or sub-array) */
	const char *zSubject,
	PCRE2_SIZE *ovector,
	int nGroups,
	pcre2_code *pCode,
	pcre2_match_data *pMatchData, /* for the MARK entry; may be 0 */
	int iFlags)                 /* PREG_OFFSET_CAPTURE etc. */
{
	ph7_value *pVal = ph7_context_new_scalar(pCtx);
	ph7_value *pSub = 0;
	uint32_t namecount = 0, nameentrysize = 0;
	PCRE2_SPTR nametable = 0;
	int nMatched = nGroups;
	int i;

	if( iFlags & PHP_PREG_OFFSET_CAPTURE ){
		pSub = ph7_context_new_array(pCtx);
	}
	if( iFlags & PHP_PREG_UNMATCHED_AS_NULL ){
		/* pcre2 answers only as many pairs as the LAST group that participated, so
		 * a pattern's trailing optional groups are simply absent -- which is php's
		 * default shape too. PREG_UNMATCHED_AS_NULL is the flag that says "report
		 * every group", so the tail is filled out to the pattern's own capture
		 * count and each missing one answers NULL. Reading the flag only INSIDE the
		 * loop meant `preg_match('/(a)(x)?/','a',$m,PREG_UNMATCHED_AS_NULL)` still
		 * answered two entries where php answers three. */
		uint32_t nCapture = 0;
		pcre2_pattern_info(pCode, PCRE2_INFO_CAPTURECOUNT, &nCapture);
		if( (int)nCapture + 1 > nGroups ){
			nGroups = (int)nCapture + 1;
		}
	}
	/* Read the name table up front so each group's named key can be emitted
	 * INTERLEAVED with its numbered key, in group order — php stores
	 * `0, name, 1, value, 2` (named entry immediately before its number), not
	 * every number followed by every name. Code that iterates $matches or
	 * var_dumps it (PHPUnit's annotation parser) depends on this order. */
	pcre2_pattern_info(pCode, PCRE2_INFO_NAMECOUNT, &namecount);
	if( namecount > 0 ){
		pcre2_pattern_info(pCode, PCRE2_INFO_NAMETABLE, &nametable);
		pcre2_pattern_info(pCode, PCRE2_INFO_NAMEENTRYSIZE, &nameentrysize);
	}
	for( i = 0; i < nGroups; i++ ){
		PCRE2_SIZE start = i < nMatched ? ovector[2 * i]     : PCRE2_UNSET;
		PCRE2_SIZE end   = i < nMatched ? ovector[2 * i + 1] : PCRE2_UNSET;
		const char *zName = 0;
		/* Does group i carry a (?<name>...) label? namecount is tiny in practice. */
		if( namecount > 0 ){
			uint32_t k;
			for( k = 0; k < namecount; k++ ){
				PCRE2_SPTR entry = nametable + k * nameentrysize;
				if( (((entry[0] << 8) | entry[1])) == i ){
					zName = (const char *)(entry + 2);
					break;
				}
			}
		}
		if( start == PCRE2_UNSET ){
			if( iFlags & PHP_PREG_UNMATCHED_AS_NULL ){
				ph7_value_null(pVal);
			}else{
				ph7_value_string(pVal, "", 0);
			}
			/* Duplicate group names -- `(?J)` -- give two numbered groups one key,
			 * and only one of them can have participated. php writes a name key
			 * from a group that did NOT participate only when nothing is there
			 * yet, so `/(?J)(?<d>a)|(?<d>b)/` on "a" keeps `d => "a"` instead of
			 * having the other alternative's NULL land on top of it. */
			if( zName && ph7_array_fetch(pArray, zName, -1) != 0 ){
				zName = 0;
			}
		}else{
			ph7_value_string(pVal, &zSubject[start], (int)(end - start));
		}
		if( iFlags & PHP_PREG_OFFSET_CAPTURE ){
			ph7_value *pOff = ph7_context_new_scalar(pCtx);
			ph7_array_add_intkey_elem(pSub, 0, pVal);
			ph7_value_int(pOff, start == PCRE2_UNSET ? -1 : (int)start);
			ph7_array_add_intkey_elem(pSub, 1, pOff);
			/* php: the named key comes first, then the numbered key (same value). */
			if( zName ){
				ph7_array_add_strkey_elem(pArray, zName, pSub);
			}
			ph7_array_add_intkey_elem(pArray, i, pSub);
			ph7_context_release_value(pCtx, pOff);
			ph7_context_release_value(pCtx, pSub);
			pSub = ph7_context_new_array(pCtx);
		}else{
			if( zName ){
				ph7_array_add_strkey_elem(pArray, zName, pVal);
			}
			ph7_array_add_intkey_elem(pArray, i, pVal);
		}
		ph7_value_reset_string_cursor(pVal);
	}
	ph7_context_release_value(pCtx, pVal);
	if( pSub ){
		ph7_context_release_value(pCtx, pSub);
	}
	/* php appends it AFTER every numbered and named group. */
	PcreAddMark(pCtx,pArray,pMatchData);
}

/*
 * Quiet whole-pattern match used by FILTER_VALIDATE_REGEXP: compile zPat (a full
 * "/.../flags" pattern) and test it against zSub. On a successful attempt returns
 * SXRET_OK with *pMatched set to 1 (match) or 0 (no match); returns SXERR_INVALID
 * on a compile/match error (the caller treats that as a validation failure). The
 * compiled code is owned by PcreCompile's cache, so it is not freed here.
 */
PH7_PRIVATE sxi32 PH7_PcreMatchQuiet(ph7_context *pCtx,const char *zPat,int nPat,
	const char *zSub,int nSub,int *pMatched)
{
	pcre2_code *pCode;
	pcre2_match_data *pMatchData;
	sxu32 nCapture;
	int rc;
	*pMatched = 0;
	pCode = PcreCompile(pCtx,zPat,nPat,&nCapture);
	if( pCode == 0 ){
		return SXERR_INVALID;
	}
	pMatchData = pcre2_match_data_create_from_pattern(pCode,NULL);
	if( pMatchData == 0 ){
		return SXERR_INVALID;
	}
	rc = pcre2_match(pCode,(PCRE2_SPTR)zSub,(PCRE2_SIZE)nSub,0,0,pMatchData,PcreMatchCtx(pCtx->pVm));
	pcre2_match_data_free(pMatchData);
	if( rc < 0 ){
		if( rc != PCRE2_ERROR_NOMATCH ){
			PcreSetMatchError(pCtx->pVm,rc);
			return SXERR_INVALID;
		}
		return SXRET_OK; /* clean no-match */
	}
	*pMatched = 1;
	return SXRET_OK;
}
/*
 * php's $offset for the match pair: a negative one counts back from the end of
 * the subject and stops at its start; one that lands past the end is
 * PCRE2_ERROR_BADOFFSET -- false and PREG_INTERNAL_ERROR, after $matches was
 * already reset to an empty array. Answers 0 for that case.
 */
static int PcreResolveOffset(ph7_value *pArg,int nSubLen,PCRE2_SIZE *pOut)
{
	sxi64 iOff = ph7_value_to_int64(pArg);
	if( iOff < 0 ){
		iOff = (-iOff <= (sxi64)nSubLen) ? (sxi64)nSubLen + iOff : 0;
	}
	if( iOff > (sxi64)nSubLen ){
		return 0;
	}
	*pOut = (PCRE2_SIZE)iOff;
	return 1;
}
/*
 * php refuses an $offset of PHP_INT_MIN -- the one value whose negation does not
 * exist -- with a ValueError, once the pattern has compiled and before $matches
 * is touched. Answers 1 when it threw.
 */
static int PcreOffsetIsMin(ph7_context *pCtx,const char *zFunc,int nArg,ph7_value **apArg)
{
	if( nArg < 5 || ph7_value_to_int64(apArg[4]) != SMALLEST_INT64 ){
		return 0;
	}
	PH7_VmThrowException(pCtx,"ValueError",
		"%s(): Argument #5 ($offset) must be greater than -9223372036854775808",zFunc);
	return 1;
}
static int PcreBadOffset(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	if( nArg >= 3 ){
		ph7_value *pEmpty = ph7_context_new_array(pCtx);
		PH7_VmStoreArgByRef(pCtx->pVm, apArg[2], pEmpty);
		ph7_context_release_value(pCtx, pEmpty);
	}
	pCtx->pVm->iPcreLastError = PHP_PREG_INTERNAL_ERROR;
	ph7_result_bool(pCtx, 0);
	return PH7_OK;
}
/* ======================================================================
 * preg_match(pattern, subject [, &matches [, flags [, offset]]])
 * ====================================================================== */
static int PH7_builtin_preg_match(ph7_context *pCtx, int nArg, ph7_value **apArg)
{
	const char *zPattern, *zSubject;
	int nPatLen, nSubLen;
	pcre2_code *pCode;
	pcre2_match_data *pMatchData;
	PCRE2_SIZE *ovector;
	sxu32 nCapture;
	PCRE2_SIZE startOffset = 0;
	int iFlags = 0;
	int rc;

	if( nArg < 2 ){
		ph7_context_throw_error(pCtx, PH7_CTX_WARNING,
			"preg_match() expects at least 2 parameters");
		ph7_result_bool(pCtx, 0);
		return PH7_OK;
	}
	zPattern = ph7_value_to_string(apArg[0], &nPatLen);
	zSubject = ph7_value_to_string(apArg[1], &nSubLen);
	if( nArg >= 4 ){
		iFlags = ph7_value_to_int(apArg[3]);
	}
	pCode = PcreCompile(pCtx, zPattern, nPatLen, &nCapture);
	if( pCode == 0 ){
		ph7_result_bool(pCtx, 0);
		return PH7_OK;
	}
	if( PcreOffsetIsMin(pCtx, "preg_match", nArg, apArg) ){
		return PH7_OK;
	}
	/* php empties $matches once the pattern compiles, before anything else */
	if( nArg >= 3 && !PH7_VmArrayInitArgByRef(pCtx, apArg[2]) ){
		return PH7_OK;
	}
	/* php validates $flags AFTER the pattern compiles (a bad pattern warns first).
	 * php 8.5 only rejects flag bits BELOW PREG_OFFSET_CAPTURE (the low byte); any
	 * higher bit is ignored. preg_match permits none of those low bits. */
	if( (iFlags & (PHP_PREG_OFFSET_CAPTURE - 1)) != 0 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"preg_match(): Argument #4 ($flags) must be a PREG_* constant");
	}
	if( nArg >= 5 && !PcreResolveOffset(apArg[4], nSubLen, &startOffset) ){
		return PcreBadOffset(pCtx, nArg, apArg);
	}
	/* php clears the last error on every match, a miss included */
	pCtx->pVm->iPcreLastError = PHP_PREG_NO_ERROR;
	pMatchData = pcre2_match_data_create_from_pattern(pCode, NULL);
	if( pMatchData == 0 ){
		ph7_result_bool(pCtx, 0);
		return PH7_OK;
	}
	rc = pcre2_match(pCode, (PCRE2_SPTR)zSubject, (PCRE2_SIZE)nSubLen,
		startOffset, 0, pMatchData, PcreMatchCtx(pCtx->pVm));
	if( rc < 0 ){
		if( rc != PCRE2_ERROR_NOMATCH ){
			PcreSetMatchError(pCtx->pVm, rc);
		}
		/* Populate empty matches if requested */
		if( nArg >= 3 ){
			ph7_value *pEmpty = ph7_context_new_array(pCtx);
			PH7_VmStoreArgByRef(pCtx->pVm, apArg[2], pEmpty);
			ph7_context_release_value(pCtx, pEmpty);
		}
		pcre2_match_data_free(pMatchData);
		if( rc != PCRE2_ERROR_NOMATCH ){
			/* php: a match that failed (a limit, bad UTF-8) answers false */
			ph7_result_bool(pCtx, 0);
		}else{
			ph7_result_int(pCtx, 0);
		}
		return PH7_OK;
	}
	pCtx->pVm->iPcreLastError = PHP_PREG_NO_ERROR;
	if( nArg >= 3 ){
		/* Populate $matches */
		ph7_value *pArray = ph7_context_new_array(pCtx);
		ovector = pcre2_get_ovector_pointer(pMatchData);
		PcrePopulateMatches(pCtx, pArray, zSubject, ovector, rc, pCode, pMatchData, iFlags);
		/* Write the array back to the caller's variable */
		PH7_VmStoreArgByRef(pCtx->pVm, apArg[2], pArray);
		ph7_context_release_value(pCtx, pArray);
	}
	pcre2_match_data_free(pMatchData);
	ph7_result_int(pCtx, 1);
	return PH7_OK;
}

/* ======================================================================
 * preg_match_all(pattern, subject [, &matches [, flags [, offset]]])
 * ====================================================================== */
static int PH7_builtin_preg_match_all(ph7_context *pCtx, int nArg, ph7_value **apArg)
{
	const char *zPattern, *zSubject;
	int nPatLen, nSubLen;
	pcre2_code *pCode;
	pcre2_match_data *pMatchData;
	sxu32 nCapture;
	PCRE2_SIZE startOffset = 0;
	int bRetry = 0;          /* the last match was empty (PcreNextMatch) */
	int bUtfChecked = 0;     /* the subject has been validated (PcreNextMatch) */
	int iFlags = PHP_PREG_PATTERN_ORDER;
	int totalMatches = 0;
	int bMatchErr = 0;
	int rc;

	if( nArg < 2 ){
		ph7_context_throw_error(pCtx, PH7_CTX_WARNING,
			"preg_match_all() expects at least 2 parameters");
		ph7_result_bool(pCtx, 0);
		return PH7_OK;
	}
	zPattern = ph7_value_to_string(apArg[0], &nPatLen);
	zSubject = ph7_value_to_string(apArg[1], &nSubLen);
	if( nArg >= 4 ){
		iFlags = ph7_value_to_int(apArg[3]);
	}
	pCode = PcreCompile(pCtx, zPattern, nPatLen, &nCapture);
	if( pCode == 0 ){
		/* php answers FALSE, not 0 -- the declared return type is int|false and a
		 * caller cannot tell a refused pattern from "no matches" otherwise. */
		ph7_result_bool(pCtx, 0);
		return PH7_OK;
	}
	if( PcreOffsetIsMin(pCtx, "preg_match_all", nArg, apArg) ){
		return PH7_OK;
	}
	/* php empties $matches once the pattern compiles, before anything else */
	if( nArg >= 3 && !PH7_VmArrayInitArgByRef(pCtx, apArg[2]) ){
		return PH7_OK;
	}
	/* php validates $flags AFTER the pattern compiles (a bad pattern warns first).
	 * php 8.5 rejects low-byte bits below PREG_OFFSET_CAPTURE EXCEPT the order flags,
	 * and rejects PATTERN_ORDER+SET_ORDER together (mutually exclusive); higher bits
	 * are ignored. Every case raises the same ValueError. */
	if( (iFlags & (PHP_PREG_OFFSET_CAPTURE - 1)
			& ~(PHP_PREG_PATTERN_ORDER|PHP_PREG_SET_ORDER)) != 0
		|| ((iFlags & PHP_PREG_PATTERN_ORDER) && (iFlags & PHP_PREG_SET_ORDER)) ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"preg_match_all(): Argument #4 ($flags) must be a PREG_* constant");
	}
	if( nArg >= 5 && !PcreResolveOffset(apArg[4], nSubLen, &startOffset) ){
		return PcreBadOffset(pCtx, nArg, apArg);
	}
	pMatchData = pcre2_match_data_create_from_pattern(pCode, NULL);
	if( pMatchData == 0 ){
		ph7_result_bool(pCtx, 0);
		return PH7_OK;
	}
	pCtx->pVm->iPcreLastError = PHP_PREG_NO_ERROR;
	{
		ph7_value *pOutArray = (nArg >= 3) ? ph7_context_new_array(pCtx) : 0;

		if( (iFlags & 0xFF) == PHP_PREG_SET_ORDER ){
			while( startOffset <= (PCRE2_SIZE)nSubLen ){
				PCRE2_SIZE *ovector;
				rc = PcreNextMatch(pCode, zSubject, nSubLen, &startOffset, &bRetry, &bUtfChecked,
					pMatchData, PcreMatchCtx(pCtx->pVm));
				if( rc < 0 ){
					if( rc != PCRE2_ERROR_NOMATCH ){ PcreSetMatchError(pCtx->pVm, rc); bMatchErr = 1; }
					break;
				}
				ovector = pcre2_get_ovector_pointer(pMatchData);
				if( pOutArray ){
					ph7_value *pSet = ph7_context_new_array(pCtx);
					PcrePopulateMatches(pCtx, pSet, zSubject, ovector, rc, pCode, pMatchData, iFlags & ~0xFF);
					ph7_array_add_intkey_elem(pOutArray, totalMatches, pSet);
					ph7_context_release_value(pCtx, pSet);
				}
				startOffset = ovector[1];
				bRetry = ovector[1] == ovector[0];
				totalMatches++;
			}
		}else{
			/* PREG_PATTERN_ORDER (default) */
			ph7_value **apGroupArrays = 0;
			/* The marks the successful paths passed through, in match order. php
			 * appends them as one "MARK" array after the numbered groups -- and it
			 * holds ONLY the matches that reached a mark, renumbered from 0, so it is
			 * not aligned with the group arrays beside it. A run where nothing was
			 * marked has no MARK key at all. */
			ph7_value *pMarkArray = 0;
			sxu32 nGroups = nCapture + 1;
			sxu32 g;
			if( pOutArray ){
				apGroupArrays = (ph7_value **)ph7_context_alloc_chunk(pCtx,
					sizeof(ph7_value *) * nGroups, TRUE, FALSE);
				if( apGroupArrays ){
					for( g = 0; g < nGroups; g++ ){
						apGroupArrays[g] = ph7_context_new_array(pCtx);
					}
				}
			}
			while( startOffset <= (PCRE2_SIZE)nSubLen ){
				PCRE2_SIZE *ovector;
				rc = PcreNextMatch(pCode, zSubject, nSubLen, &startOffset, &bRetry, &bUtfChecked,
					pMatchData, PcreMatchCtx(pCtx->pVm));
				if( rc < 0 ){
					if( rc != PCRE2_ERROR_NOMATCH ){ PcreSetMatchError(pCtx->pVm, rc); bMatchErr = 1; }
					break;
				}
				ovector = pcre2_get_ovector_pointer(pMatchData);
				if( apGroupArrays ){
					PCRE2_SPTR zMark = pcre2_get_mark(pMatchData);
					ph7_value *pVal = ph7_context_new_scalar(pCtx);
					int nActual = rc;
					if( zMark ){
						if( pMarkArray == 0 ){
							pMarkArray = ph7_context_new_array(pCtx);
						}
						if( pMarkArray ){
							/* keyed by the MATCH's number: a match that passed no
							 * mark leaves a gap (php) */
							ph7_value_string(pVal,(const char *)zMark,-1);
							ph7_array_add_intkey_elem(pMarkArray,totalMatches,pVal);
							ph7_value_reset_string_cursor(pVal);
						}
					}
					for( g = 0; g < nGroups; g++ ){
						if( (int)g < nActual && ovector[2*g] != PCRE2_UNSET ){
							PCRE2_SIZE s = ovector[2*g];
							PCRE2_SIZE e = ovector[2*g+1];
							if( iFlags & PHP_PREG_OFFSET_CAPTURE ){
								ph7_value *pSub = ph7_context_new_array(pCtx);
								ph7_value *pOff = ph7_context_new_scalar(pCtx);
								ph7_value_string(pVal, &zSubject[s], (int)(e - s));
								ph7_array_add_intkey_elem(pSub, 0, pVal);
								ph7_value_int(pOff, (int)s);
								ph7_array_add_intkey_elem(pSub, 1, pOff);
								ph7_array_add_elem(apGroupArrays[g], 0, pSub);
								ph7_context_release_value(pCtx, pSub);
								ph7_context_release_value(pCtx, pOff);
							}else{
								ph7_value_string(pVal, &zSubject[s], (int)(e - s));
								ph7_array_add_elem(apGroupArrays[g], 0, pVal);
							}
						}else if( iFlags & PHP_PREG_OFFSET_CAPTURE ){
							/* php reports an unmatched group as the pair ("", -1) --
							 * or (NULL, -1) under PREG_UNMATCHED_AS_NULL. Both flags
							 * were read only on the MATCHED arm, so an unmatched
							 * group answered a bare "" whatever was asked for. */
							ph7_value *pSub = ph7_context_new_array(pCtx);
							ph7_value *pOff = ph7_context_new_scalar(pCtx);
							if( iFlags & PHP_PREG_UNMATCHED_AS_NULL ){
								ph7_value_null(pVal);
							}else{
								ph7_value_string(pVal, "", 0);
							}
							ph7_array_add_intkey_elem(pSub, 0, pVal);
							ph7_value_int(pOff, -1);
							ph7_array_add_intkey_elem(pSub, 1, pOff);
							ph7_array_add_elem(apGroupArrays[g], 0, pSub);
							ph7_context_release_value(pCtx, pSub);
							ph7_context_release_value(pCtx, pOff);
						}else{
							if( iFlags & PHP_PREG_UNMATCHED_AS_NULL ){
								ph7_value_null(pVal);
							}else{
								ph7_value_string(pVal, "", 0);
							}
							ph7_array_add_elem(apGroupArrays[g], 0, pVal);
						}
						ph7_value_reset_string_cursor(pVal);
					}
					ph7_context_release_value(pCtx, pVal);
				}
				startOffset = ovector[1];
				bRetry = ovector[1] == ovector[0];
				totalMatches++;
			}
			if( apGroupArrays ){
				/* Attach the per-group match arrays. php's PREG_PATTERN_ORDER stores a
				 * named group under BOTH its name and its number, interleaved
				 * (`0, name, 1, value, 2`) — the same value under each key. Read the
				 * name table so each numbered group can emit its named alias first. */
				uint32_t namecount = 0, nameentrysize = 0;
				PCRE2_SPTR nametable = 0;
				pcre2_pattern_info(pCode, PCRE2_INFO_NAMECOUNT, &namecount);
				if( namecount > 0 ){
					pcre2_pattern_info(pCode, PCRE2_INFO_NAMETABLE, &nametable);
					pcre2_pattern_info(pCode, PCRE2_INFO_NAMEENTRYSIZE, &nameentrysize);
				}
				for( g = 0; g < nGroups; g++ ){
					const char *zName = 0;
					if( namecount > 0 ){
						uint32_t k;
						for( k = 0; k < namecount; k++ ){
							PCRE2_SPTR entry = nametable + k * nameentrysize;
							if( (uint32_t)(((entry[0] << 8) | entry[1])) == g ){
								zName = (const char *)(entry + 2);
								break;
							}
						}
					}
					if( zName ){
						ph7_array_add_strkey_elem(pOutArray, zName, apGroupArrays[g]);
					}
					ph7_array_add_intkey_elem(pOutArray, (int)g, apGroupArrays[g]);
					ph7_context_release_value(pCtx, apGroupArrays[g]);
				}
				ph7_context_free_chunk(pCtx, apGroupArrays);
				if( pMarkArray ){
					ph7_array_add_strkey_elem(pOutArray,"MARK",pMarkArray);
					ph7_context_release_value(pCtx, pMarkArray);
				}
			}
		}
		/* Write output array to caller's variable */
		if( pOutArray && nArg >= 3 ){
			PH7_VmStoreArgByRef(pCtx->pVm, apArg[2], pOutArray);
			ph7_context_release_value(pCtx, pOutArray);
		}
	}
	pcre2_match_data_free(pMatchData);
	if( bMatchErr ){
		/* php fills $matches with what it had, then answers false */
		ph7_result_bool(pCtx, 0);
		return PH7_OK;
	}
	ph7_result_int(pCtx, totalMatches);
	return PH7_OK;
}

/* ======================================================================
 * preg_split(pattern, subject [, limit [, flags]])
 * ====================================================================== */
static int PH7_builtin_preg_split(ph7_context *pCtx, int nArg, ph7_value **apArg)
{
	const char *zPattern, *zSubject;
	int nPatLen, nSubLen;
	pcre2_code *pCode;
	pcre2_match_data *pMatchData;
	sxu32 nCapture;
	ph7_value *pArray;
	ph7_value *pVal;
	PCRE2_SIZE startOffset = 0, lastOffset = 0;
	int bRetry = 0;          /* the last match was empty (PcreNextMatch) */
	int bUtfChecked = 0;     /* the subject has been validated (PcreNextMatch) */
	int limit = -1;
	int iFlags = 0;
	int nPieces = 0;
	int bMatchErr = 0;
	int rc;

	if( nArg < 2 ){
		ph7_context_throw_error(pCtx, PH7_CTX_WARNING,
			"preg_split() expects at least 2 parameters");
		ph7_result_bool(pCtx, 0);
		return PH7_OK;
	}
	zPattern = ph7_value_to_string(apArg[0], &nPatLen);
	zSubject = ph7_value_to_string(apArg[1], &nSubLen);
	if( nArg >= 3 ){
		limit = PH7_ValueToIntSat(apArg[2]);
		if( limit < -1 ){
			/* php splits only for -1, 0 (no limit) and a limit over 1: any other
			 * negative one is a single piece, the subject whole */
			limit = 1;
		}
	}
	if( nArg >= 4 ){
		iFlags = ph7_value_to_int(apArg[3]);
	}
	pCode = PcreCompile(pCtx, zPattern, nPatLen, &nCapture);
	if( pCode == 0 ){
		ph7_result_bool(pCtx, 0);
		return PH7_OK;
	}
	pMatchData = pcre2_match_data_create_from_pattern(pCode, NULL);
	if( pMatchData == 0 ){
		ph7_result_bool(pCtx, 0);
		return PH7_OK;
	}
	pArray = ph7_context_new_array(pCtx);
	pVal = ph7_context_new_scalar(pCtx);
	pCtx->pVm->iPcreLastError = PHP_PREG_NO_ERROR;

	while( startOffset <= (PCRE2_SIZE)nSubLen ){
		if( limit > 0 && nPieces >= limit - 1 ){
			break; /* Last piece gets the remainder */
		}
		rc = PcreNextMatch(pCode, zSubject, nSubLen, &startOffset, &bRetry, &bUtfChecked,
			pMatchData, PcreMatchCtx(pCtx->pVm));
		if( rc < 0 ){
			if( rc != PCRE2_ERROR_NOMATCH ){
				PcreSetMatchError(pCtx->pVm, rc);
				bMatchErr = 1;
			}
			break;
		}
		{
			PCRE2_SIZE *ovector = pcre2_get_ovector_pointer(pMatchData);
			PCRE2_SIZE matchStart = ovector[0];
			PCRE2_SIZE matchEnd = ovector[1];
			int pieceLen = (int)(matchStart - lastOffset);

			/* Add the piece before the match */
			if( !(iFlags & PHP_PREG_SPLIT_NO_EMPTY) || pieceLen > 0 ){
				if( iFlags & PHP_PREG_SPLIT_OFFSET_CAPTURE ){
					ph7_value *pSub = ph7_context_new_array(pCtx);
					ph7_value *pOff = ph7_context_new_scalar(pCtx);
					ph7_value_string(pVal, &zSubject[lastOffset], pieceLen);
					ph7_array_add_intkey_elem(pSub, 0, pVal);
					ph7_value_int(pOff, (int)lastOffset);
					ph7_array_add_intkey_elem(pSub, 1, pOff);
					ph7_array_add_elem(pArray, 0, pSub);
					ph7_context_release_value(pCtx, pSub);
					ph7_context_release_value(pCtx, pOff);
				}else{
					ph7_value_string(pVal, &zSubject[lastOffset], pieceLen);
					ph7_array_add_elem(pArray, 0, pVal);
				}
				ph7_value_reset_string_cursor(pVal);
				nPieces++;
			}
			/* Add captured delimiters if PREG_SPLIT_DELIM_CAPTURE */
			if( iFlags & PHP_PREG_SPLIT_DELIM_CAPTURE ){
				int g;
				for( g = 1; g < rc; g++ ){
					/* every group up to the highest one that matched, a group
					 * that did not take part included: php writes it as "" (at
					 * offset -1 under PREG_SPLIT_OFFSET_CAPTURE) unless
					 * PREG_SPLIT_NO_EMPTY drops it */
					PCRE2_SIZE gs = ovector[2*g];
					PCRE2_SIZE ge = ovector[2*g+1];
					int bUnset = gs == PCRE2_UNSET;
					int gLen = bUnset ? 0 : (int)(ge - gs);
					if( bUnset ){
						gs = 0;
					}
					if( !(iFlags & PHP_PREG_SPLIT_NO_EMPTY) || gLen > 0 ){
						if( iFlags & PHP_PREG_SPLIT_OFFSET_CAPTURE ){
							ph7_value *pSub = ph7_context_new_array(pCtx);
							ph7_value *pOff = ph7_context_new_scalar(pCtx);
							ph7_value_string(pVal, &zSubject[gs], gLen);
							ph7_array_add_intkey_elem(pSub, 0, pVal);
							ph7_value_int(pOff, bUnset ? -1 : (int)gs);
							ph7_array_add_intkey_elem(pSub, 1, pOff);
							ph7_array_add_elem(pArray, 0, pSub);
							ph7_context_release_value(pCtx, pSub);
							ph7_context_release_value(pCtx, pOff);
						}else{
							ph7_value_string(pVal, &zSubject[gs], gLen);
							ph7_array_add_elem(pArray, 0, pVal);
						}
						ph7_value_reset_string_cursor(pVal);
					}
				}
			}
			/* Advance */
			lastOffset = matchEnd;
			startOffset = matchEnd;
			bRetry = matchEnd == matchStart;
		}
	}
	/* Add trailing piece */
	{
		int trailLen = nSubLen - (int)lastOffset;
		if( !(iFlags & PHP_PREG_SPLIT_NO_EMPTY) || trailLen > 0 ){
			if( iFlags & PHP_PREG_SPLIT_OFFSET_CAPTURE ){
				ph7_value *pSub = ph7_context_new_array(pCtx);
				ph7_value *pOff = ph7_context_new_scalar(pCtx);
				ph7_value_string(pVal, &zSubject[lastOffset], trailLen);
				ph7_array_add_intkey_elem(pSub, 0, pVal);
				ph7_value_int(pOff, (int)lastOffset);
				ph7_array_add_intkey_elem(pSub, 1, pOff);
				ph7_array_add_elem(pArray, 0, pSub);
				ph7_context_release_value(pCtx, pSub);
				ph7_context_release_value(pCtx, pOff);
			}else{
				ph7_value_string(pVal, &zSubject[lastOffset], trailLen);
				ph7_array_add_elem(pArray, 0, pVal);
			}
		}
	}
	ph7_context_release_value(pCtx, pVal);
	pcre2_match_data_free(pMatchData);
	if( bMatchErr ){
		/* php: a failed match ends the split with false, not the pieces so far */
		ph7_context_release_value(pCtx, pArray);
		ph7_result_bool(pCtx, 0);
		return PH7_OK;
	}
	ph7_result_value(pCtx, pArray);
	ph7_context_release_value(pCtx, pArray);
	return PH7_OK;
}

/* ===== Helper: expand backreferences in replacement string ===== */
/* php's preg_get_backref(): `\N`, `$N` and `${N}` with N one or two digits --
 * the second digit is taken whether or not the pattern has that many groups. A
 * NUL (or the end) right after the introducer is never a reference. */
static int PcreReplBackref(const char **pz, const char *zEnd, int *pRef)
{
	const char *z = *pz;
	int bBrace = 0;
	if( z + 1 >= zEnd || z[1] == 0 ){
		return 0;
	}
	if( z[0] == '$' && z[1] == '{' ){
		bBrace = 1;
		z++;
	}
	z++;
	if( z < zEnd && *z >= '0' && *z <= '9' ){
		*pRef = *z - '0';
		z++;
	}else{
		return 0;
	}
	if( z < zEnd && *z >= '0' && *z <= '9' ){
		*pRef = *pRef * 10 + (*z - '0');
		z++;
	}
	if( bBrace ){
		if( z >= zEnd || *z != '}' ){
			return 0;
		}
		z++;
	}
	*pz = z;
	return 1;
}
/* php's copy walk: a `\` or `$` right after a copied backslash replaces that
 * backslash, so `\\` is `\`, `\$1` is `$1` and `$$1` is `$` and group one. A
 * reference past the groups the match counted expands to nothing. */
static void PcreExpandBackrefs(
	SyBlob *pOut,
	const char *zRepl, int nReplLen,
	const char *zSubject,
	PCRE2_SIZE *ovector, int nGroups)
{
	const char *zEnd = &zRepl[nReplLen];
	const char *z = zRepl;
	char cLast = 0;
	int iRef;

	while( z < zEnd ){
		if( *z == '\\' || *z == '$' ){
			if( cLast == '\\' ){
				((char *)SyBlobData(pOut))[SyBlobLength(pOut) - 1] = *z++;
				cLast = 0;
				continue;
			}
			if( PcreReplBackref(&z, zEnd, &iRef) ){
				if( iRef < nGroups && ovector[2*iRef] != PCRE2_UNSET ){
					SyBlobAppend(pOut, &zSubject[ovector[2*iRef]],
						(sxu32)(ovector[2*iRef+1] - ovector[2*iRef]));
				}
				continue;
			}
		}
		SyBlobAppend(pOut, z, 1);
		cLast = *z++;
	}
}

/* ===== Helper: do replacement for a single pattern+replacement on a single subject ===== */
static int PcreDoReplace(
	ph7_context *pCtx,
	pcre2_code *pCode,
	const char *zSubject, int nSubLen,
	const char *zRepl, int nReplLen,
	int limit,
	int *pCount,
	SyBlob *pOut)
{
	pcre2_match_data *pMatchData;
	PCRE2_SIZE startOffset = 0;
	PCRE2_SIZE nCopy = 0;    /* where the text not yet copied starts */
	int bRetry = 0;          /* the last match was empty (PcreNextMatch) */
	int bUtfChecked = 0;     /* the subject has been validated (PcreNextMatch) */
	int nReplacements = 0;
	int bMatchErr = 0;
	int rc;

	/* php_pcre_replace_impl starts each subject (and each pattern of an array)
	 * with a clean last error: a later subject that matches clears an earlier
	 * one's failure. */
	pCtx->pVm->iPcreLastError = PHP_PREG_NO_ERROR;
	pMatchData = pcre2_match_data_create_from_pattern(pCode, NULL);
	if( pMatchData == 0 ) return 0;

	while( startOffset <= (PCRE2_SIZE)nSubLen ){
		PCRE2_SIZE *ovector;
		if( limit >= 0 && nReplacements >= limit ) break;
		rc = PcreNextMatch(pCode, zSubject, nSubLen, &startOffset, &bRetry, &bUtfChecked,
			pMatchData, PcreMatchCtx(pCtx->pVm));
		if( rc < 0 ){
			if( rc != PCRE2_ERROR_NOMATCH ){
				PcreSetMatchError(pCtx->pVm, rc);
				bMatchErr = 1;
			}
			break;
		}
		ovector = pcre2_get_ovector_pointer(pMatchData);
		/* Copy the text before the match: from where the last one ENDED, which a
		 * step past an empty match leaves behind the search offset */
		if( ovector[0] > nCopy ){
			SyBlobAppend(pOut, &zSubject[nCopy], (sxu32)(ovector[0] - nCopy));
		}
		/* Expand replacement */
		PcreExpandBackrefs(pOut, zRepl, nReplLen, zSubject, ovector, rc);
		nReplacements++;
		/* Advance (PcreNextMatch takes the step an empty match needs) */
		startOffset = nCopy = ovector[1];
		bRetry = ovector[1] == ovector[0];
	}
	/* Copy remainder */
	if( nCopy < (PCRE2_SIZE)nSubLen ){
		SyBlobAppend(pOut, &zSubject[nCopy], (sxu32)(nSubLen - nCopy));
	}
	if( pCount ){
		*pCount += nReplacements;
	}
	pcre2_match_data_free(pMatchData);
	/* php's php_pcre_replace_impl: a match that FAILED (a limit, bad UTF-8)
	 * leaves no result for this subject -- the replacements before it still
	 * count -- so the caller answers NULL or drops the element. */
	return bMatchErr ? -1 : 0;
}

/*
 * php's USER-VISIBLE string cast of a pcre PATTERN, REPLACEMENT or SUBJECT --
 * any of which preg_replace()/preg_replace_callback() may be handed as an ARRAY
 * whose elements are themselves anything at all. An element that is an array
 * warns `Array to string conversion` and reads as "Array"; one that is an
 * object with no __toString() is php's catchable
 * `Object of class X could not be converted to string`, and the call then
 * answers nothing. PHL used the SILENT embedder cast here, so the first said
 * nothing and the second rendered as the literal "Object" -- a string php never
 * produces, matched against the subject as if the program had written it.
 *
 * Answers 0 when the coercion threw; the status is on the call context and
 * OP_CALL lands it, so the caller has only to stop.
 */
static int PcreStrUV(ph7_context *pCtx, ph7_value *pVal, const char **pzOut, int *pnOut)
{
	return PH7_ValueToStringUV(pCtx, pVal, pzOut, pnOut) == SXRET_OK;
}
/* ===== Helper: apply pattern(s)+replacement(s) to ONE subject string =====
 * pPattern is a string or an array of patterns; pRepl is a string (used for
 * every pattern) or, only when pPattern is an array, an array taken by ORDER
 * (missing element -> ""). Array patterns are applied sequentially, each to the
 * result of the previous (PHP semantics), ping-ponging two blobs. The final
 * text is appended to pOut. Returns SXRET_OK, or SXERR_SYNTAX on a bad pattern
 * (the caller then yields NULL, matching the scalar path). */
static sxi32 PcreReplaceSubject(
	ph7_context *pCtx,
	ph7_value *pPattern,
	ph7_value *pRepl,
	const char *zSubject, int nSubLen,
	int limit,
	int *pCount,
	SyBlob *pOut)
{
	sxu32 nCapture;
	if( !ph7_value_is_array(pPattern) ){
		/* Single pattern + single replacement */
		const char *zPattern, *zRepl;
		int nPatLen, nReplLen;
		pcre2_code *pCode;
		if( !PcreStrUV(pCtx, pPattern, &zPattern, &nPatLen)
		 || !PcreStrUV(pCtx, pRepl, &zRepl, &nReplLen) ){
			return SXERR_SYNTAX;
		}
		pCode = PcreCompile(pCtx, zPattern, nPatLen, &nCapture);
		if( pCode == 0 ){
			return SXERR_SYNTAX; /* NOT SXERR_ABORT: that is a real unwind status */
		}
		if( PcreDoReplace(pCtx, pCode, zSubject, nSubLen, zRepl, nReplLen, limit, pCount, pOut) != 0 ){
			return SXERR_SYNTAX;
		}
		return SXRET_OK;
	}else{
		/* Array of patterns: apply each in insertion order to the accumulating
		 * subject. Replacement is the parallel array element (by order) or the
		 * scalar replacement for every pattern. */
		ph7_hashmap *pPatMap = (ph7_hashmap *)pPattern->x.pOther;
		ph7_hashmap *pRepMap = ph7_value_is_array(pRepl) ? (ph7_hashmap *)pRepl->x.pOther : 0;
		const char *zScalarRepl = 0;
		int nScalarRepl = 0;
		ph7_hashmap_node *pPatNode, *pRepNode;
		ph7_value sPat, sRep;
		SyBlob sA, sB, *pSrc, *pDst;
		sxu32 n;
		sxi32 rc = SXRET_OK;
		if( pRepMap == 0 && !PcreStrUV(pCtx, pRepl, &zScalarRepl, &nScalarRepl) ){
			return SXERR_SYNTAX;
		}
		SyBlobInit(&sA, &pCtx->pVm->sAllocator);
		SyBlobInit(&sB, &pCtx->pVm->sAllocator);
		SyBlobAppend(&sA, zSubject, (sxu32)nSubLen); /* seed with the subject */
		pSrc = &sA; pDst = &sB;
		PH7_MemObjInit(pCtx->pVm, &sPat);
		PH7_MemObjInit(pCtx->pVm, &sRep);
		pPatNode = PH7_HashmapFirst(pPatMap);
		pRepNode = pRepMap ? PH7_HashmapFirst(pRepMap) : 0;
		n = pPatMap->nEntry;
		while( n > 0 ){
			const char *zPattern, *zRepl;
			int nPatLen, nReplLen;
			pcre2_code *pCode;
			SyBlob *pSwap;
			PH7_HashmapExtractNodeValue(pPatNode, &sPat, FALSE);
			if( !PcreStrUV(pCtx, &sPat, &zPattern, &nPatLen) ){
				rc = SXERR_SYNTAX;
				PH7_MemObjRelease(&sPat);
				break;
			}
			if( pRepMap ){
				if( pRepNode ){
					PH7_HashmapExtractNodeValue(pRepNode, &sRep, FALSE);
					if( !PcreStrUV(pCtx, &sRep, &zRepl, &nReplLen) ){
						rc = SXERR_SYNTAX;
						PH7_MemObjRelease(&sPat);
						PH7_MemObjRelease(&sRep);
						break;
					}
				}else{
					zRepl = ""; nReplLen = 0;
				}
			}else{
				zRepl = zScalarRepl; nReplLen = nScalarRepl;
			}
			pCode = PcreCompile(pCtx, zPattern, nPatLen, &nCapture);
			if( pCode == 0 ){
				rc = SXERR_SYNTAX; /* NOT SXERR_ABORT: that is a real unwind status */
				PH7_MemObjRelease(&sPat);
				if( pRepMap && pRepNode ){ PH7_MemObjRelease(&sRep); }
				break;
			}
			SyBlobReset(pDst);
			if( PcreDoReplace(pCtx, pCode,
				(const char *)SyBlobData(pSrc), (int)SyBlobLength(pSrc),
				zRepl, nReplLen, limit, pCount, pDst) != 0 ){
				/* php_pcre_replace_array: one pattern's failed match ends the
				 * subject with no result */
				rc = SXERR_SYNTAX;
				PH7_MemObjRelease(&sPat);
				if( pRepMap && pRepNode ){ PH7_MemObjRelease(&sRep); }
				break;
			}
			/* The freshly-produced text becomes the subject for the next pattern */
			pSwap = pSrc; pSrc = pDst; pDst = pSwap;
			PH7_MemObjRelease(&sPat);
			if( pRepMap && pRepNode ){ PH7_MemObjRelease(&sRep); }
			pPatNode = pPatNode->pPrev; /* insertion-order walk (reverse link) */
			if( pRepNode ){ pRepNode = pRepNode->pPrev; }
			n--;
		}
		if( rc == SXRET_OK ){
			SyBlobAppend(pOut, SyBlobData(pSrc), SyBlobLength(pSrc));
		}
		SyBlobRelease(&sA);
		SyBlobRelease(&sB);
		return rc;
	}
}

/* ======================================================================
 * preg_replace(pattern, replacement, subject [, limit [, &count]])
 * preg_filter(pattern, replacement, subject [, limit [, &count]])
 *
 * php gives the two ONE C body and a flag: preg_filter keeps only the subjects
 * that were actually changed (an array subject loses the untouched keys, a
 * scalar one answers NULL). Everything else -- the diagnostics, &$count, the
 * array shapes -- is the same code, so the two share it here too, and that is
 * also what makes preg_filter's refusals wear its OWN name: they are raised
 * through the calling context, which ph7_function_name() reads.
 * ====================================================================== */
static int PcreReplaceCommon(ph7_context *pCtx, int nArg, ph7_value **apArg, int bFilter)
{
	int limit = -1;
	int count = 0;

	if( nArg < 3 ){
		/* Unreachable while aBuiltinSig[] enforces the arity php reports as an
		 * ArgumentCountError; kept for a direct C caller. */
		ph7_context_throw_error_format(pCtx, PH7_CTX_WARNING,
			"%s() expects at least 3 parameters", ph7_function_name(pCtx));
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	if( nArg >= 4 ){
		limit = PH7_ValueToIntSat(apArg[3]);
	}
	if( !ph7_value_is_array(apArg[0]) && ph7_value_is_array(apArg[1]) ){
		/* php 8 refuses the PAIR, as a catchable TypeError naming both positions --
		 * a string pattern cannot consume an array of replacements. PHL warned and
		 * answered NULL, php 5's shape, so a program written against php carried on
		 * past a call php stops it for. */
		return PH7_VmThrowException(pCtx,"TypeError",
			"%s(): Argument #1 ($pattern) must be of type array when argument #2 "
			"($replacement) is an array, string given",ph7_function_name(pCtx));
	}
	/* Only now: preg_last_error() reports the last pattern that RAN, and an
	 * argument php refuses before that never clears it. A cached pattern skips
	 * the compile, which is why the clear cannot live there. */
	pCtx->pVm->iPcreLastError = PHP_PREG_NO_ERROR;
	if( ph7_value_is_array(apArg[2]) ){
		/* Array subject: return an array, each element replaced, keys preserved. */
		ph7_hashmap *pSubMap = (ph7_hashmap *)apArg[2]->x.pOther;
		ph7_value *pResult = ph7_context_new_array(pCtx);
		ph7_value *pElem = ph7_context_new_scalar(pCtx);
		ph7_value sKey, sVal;
		ph7_hashmap_node *pNode;
		sxu32 n;
		if( pResult == 0 || pElem == 0 ){
			ph7_result_null(pCtx);
			return PH7_OK;
		}
		PH7_MemObjInit(pCtx->pVm, &sKey);
		PH7_MemObjInit(pCtx->pVm, &sVal);
		pNode = pSubMap ? PH7_HashmapFirst(pSubMap) : 0;
		n = pSubMap ? pSubMap->nEntry : 0;
		while( n > 0 ){
			const char *zSubject;
			int nSubLen;
			int nBefore = count;
			SyBlob sOut;
			PH7_HashmapExtractNodeKey(pNode, &sKey);
			PH7_HashmapExtractNodeValue(pNode, &sVal, FALSE);
			if( !PcreStrUV(pCtx, &sVal, &zSubject, &nSubLen) ){
				PH7_MemObjRelease(&sKey);
				PH7_MemObjRelease(&sVal);
				ph7_result_value(pCtx, pResult);
				goto set_count;
			}
			SyBlobInit(&sOut, &pCtx->pVm->sAllocator);
			if( PcreReplaceSubject(pCtx, apArg[0], apArg[1], zSubject, nSubLen, limit, &count, &sOut) != SXRET_OK ){
				/* A refused pattern drops THIS subject and php moves to the next
				 * one, so a two-element array reports the refusal twice and
				 * answers the empty array. A coercion that THREW is the other
				 * kind of failure: it stops the call where php stops it. */
				SyBlobRelease(&sOut);
				PH7_MemObjRelease(&sKey);
				PH7_MemObjRelease(&sVal);
				if( pCtx->nThrowRc ){
					ph7_result_value(pCtx, pResult);
					goto set_count;
				}
				pNode = pNode->pPrev;
				n--;
				continue;
			}
			/* preg_filter keeps a subject only when this one changed */
			if( !bFilter || count > nBefore ){
				ph7_value_string(pElem, (const char *)SyBlobData(&sOut), (int)SyBlobLength(&sOut));
				ph7_array_add_elem(pResult, &sKey, pElem); /* copies key+value */
				ph7_value_reset_string_cursor(pElem);
			}
			SyBlobRelease(&sOut);
			PH7_MemObjRelease(&sKey);
			PH7_MemObjRelease(&sVal);
			pNode = pNode->pPrev; /* insertion-order walk (reverse link) */
			n--;
		}
		ph7_result_value(pCtx, pResult);
	}else{
		/* Scalar subject: one replaced string. */
		const char *zSubject;
		int nSubLen;
		SyBlob sOut;
		if( !PcreStrUV(pCtx, apArg[2], &zSubject, &nSubLen) ){
			ph7_result_null(pCtx);
			goto set_count;
		}
		SyBlobInit(&sOut, &pCtx->pVm->sAllocator);
		if( PcreReplaceSubject(pCtx, apArg[0], apArg[1], zSubject, nSubLen, limit, &count, &sOut) != SXRET_OK ){
			/* Scalar subject: a bad pattern returns NULL (PHP). */
			SyBlobRelease(&sOut);
			ph7_result_null(pCtx);
			goto set_count;
		}
		if( bFilter && count == 0 ){
			ph7_result_null(pCtx);
		}else{
			ph7_result_string(pCtx, (const char *)SyBlobData(&sOut), (int)SyBlobLength(&sOut));
		}
		SyBlobRelease(&sOut);
	}
set_count:
	/* Set &$count if provided — written on success AND on a bad-pattern failure
	 * (PHP always writes it: 0, or the count accumulated by earlier good patterns).
	 * A coercion that THREW is not one of those: php raises out of the call, so
	 * the caller's variable keeps whatever it held. */
	if( nArg >= 5 && pCtx->nThrowRc == 0 ){
		ph7_value sCount;
		PH7_MemObjInitFromInt(pCtx->pVm, &sCount, count);
		PH7_VmStoreArgByRef(pCtx->pVm, apArg[4], &sCount);
		PH7_MemObjRelease(&sCount);
	}
	return PH7_OK;
}
static int PH7_builtin_preg_replace(ph7_context *pCtx, int nArg, ph7_value **apArg)
{
	return PcreReplaceCommon(pCtx, nArg, apArg, 0);
}
static int PH7_builtin_preg_filter(ph7_context *pCtx, int nArg, ph7_value **apArg)
{
	return PcreReplaceCommon(pCtx, nArg, apArg, 1);
}

/* ===== Helper: run the callback over ONE compiled pattern on ONE subject =====
 * The mirror of PcreDoReplace() for preg_replace_callback: the replacement text
 * comes from a user callback fed the match array (shaped by $flags) instead of
 * from a template. Appends the whole replaced subject to pOut and adds its own
 * replacement count to *pCount. Returns SXRET_OK, or the dispatch status when
 * the callback did not return (PH7_CALLBACK_UNWOUND) — the caller then unwinds
 * without producing a result. */
static sxi32 PcreDoCallbackReplace(
	ph7_context *pCtx,
	pcre2_code *pCode,
	const char *zSubject, int nSubLen,
	ph7_value *pCallback,
	int limit,
	int iFlags,
	int *pCount,
	SyBlob *pOut)
{
	pcre2_match_data *pMatchData;
	PCRE2_SIZE startOffset = 0;
	PCRE2_SIZE nCopy = 0;    /* where the text not yet copied starts */
	int bRetry = 0;          /* the last match was empty (PcreNextMatch) */
	int bUtfChecked = 0;     /* the subject has been validated (PcreNextMatch) */
	int nReplacements = 0;
	int bMatchErr = 0;
	int rc;

	pCtx->pVm->iPcreLastError = PHP_PREG_NO_ERROR;   /* php_pcre_replace_func_impl */
	pMatchData = pcre2_match_data_create_from_pattern(pCode, NULL);
	if( pMatchData == 0 ){
		return SXRET_OK;
	}
	while( startOffset <= (PCRE2_SIZE)nSubLen ){
		PCRE2_SIZE *ovector;
		ph7_value *pMatchArr;
		ph7_value *apCbArg[1];
		ph7_value sResult;
		const char *zReplacement;
		int nReplLen;
		sxi32 rcCb;

		if( limit >= 0 && nReplacements >= limit ) break;
		rc = PcreNextMatch(pCode, zSubject, nSubLen, &startOffset, &bRetry, &bUtfChecked,
			pMatchData, PcreMatchCtx(pCtx->pVm));
		if( rc < 0 ){
			if( rc != PCRE2_ERROR_NOMATCH ){
				PcreSetMatchError(pCtx->pVm, rc);
				bMatchErr = 1;
			}
			break;
		}
		ovector = pcre2_get_ovector_pointer(pMatchData);
		/* Copy the text before the match, from where the last one ended */
		if( ovector[0] > nCopy ){
			SyBlobAppend(pOut, &zSubject[nCopy], (sxu32)(ovector[0] - nCopy));
		}
		/* Build matches array for callback */
		pMatchArr = ph7_context_new_array(pCtx);
		PcrePopulateMatches(pCtx, pMatchArr, zSubject, ovector, rc, pCode, pMatchData, iFlags);
		/* Call the callback */
		PH7_MemObjInit(pCtx->pVm, &sResult);
		apCbArg[0] = pMatchArr;
		rcCb = PH7_VmCallCallbackByValue(pCtx->pVm, pCallback, 1, apCbArg, &sResult, 0);
		if( PH7_CALLBACK_UNWOUND(rcCb) ){
			/* The callback did not return: propagate so the dispatcher unwinds.
			 * An UNCAUGHT throw comes back as PH7_ABORT, and testing only
			 * PH7_EXCEPTION kept the scan going -- re-running the callback, and
			 * re-reporting the fatal, once per remaining match. */
			PH7_MemObjRelease(&sResult);
			ph7_context_release_value(pCtx, pMatchArr);
			pcre2_match_data_free(pMatchData);
			*pCount += nReplacements;
			return rcCb;
		}
		/* Get replacement string from callback result */
		zReplacement = ph7_value_to_string(&sResult, &nReplLen);
		SyBlobAppend(pOut, zReplacement, (sxu32)nReplLen);
		PH7_MemObjRelease(&sResult);
		ph7_context_release_value(pCtx, pMatchArr);
		nReplacements++;
		/* Advance (PcreNextMatch takes the step an empty match needs) */
		startOffset = nCopy = ovector[1];
		bRetry = ovector[1] == ovector[0];
	}
	/* Copy remainder */
	if( nCopy < (PCRE2_SIZE)nSubLen ){
		SyBlobAppend(pOut, &zSubject[nCopy], (sxu32)(nSubLen - nCopy));
	}
	*pCount += nReplacements;
	pcre2_match_data_free(pMatchData);
	/* the template path's rule: a failed match leaves this subject no result */
	return bMatchErr ? SXERR_SYNTAX : SXRET_OK;
}

/* ===== Helper: apply pattern(s)+callback to ONE subject string =====
 * The callback twin of PcreReplaceSubject(): pPattern is a string or an ARRAY of
 * patterns applied sequentially, each to the result of the previous (php
 * semantics), ping-ponging two blobs. Returns SXRET_OK, SXERR_SYNTAX on a bad
 * pattern (the caller then yields NULL / an empty array like the template path),
 * or the dispatch status when the callback did not return. The bad-pattern
 * sentinel must NOT be SXERR_ABORT: that IS the status an exiting or uncaught
 * callback comes back with, and one code for both made a bad pattern kill the
 * script. */
static sxi32 PcreCallbackReplaceSubject(
	ph7_context *pCtx,
	ph7_value *pPattern,
	ph7_value *pCallback,
	const char *zSubject, int nSubLen,
	int limit,
	int iFlags,
	int *pCount,
	SyBlob *pOut)
{
	sxu32 nCapture;
	if( !ph7_value_is_array(pPattern) ){
		const char *zPattern;
		int nPatLen;
		pcre2_code *pCode;
		if( !PcreStrUV(pCtx, pPattern, &zPattern, &nPatLen) ){
			return SXERR_SYNTAX;
		}
		pCode = PcreCompile(pCtx, zPattern, nPatLen, &nCapture);
		if( pCode == 0 ){
			return SXERR_SYNTAX; /* bad pattern, NOT a callback unwind */
		}
		return PcreDoCallbackReplace(pCtx, pCode, zSubject, nSubLen, pCallback,
			limit, iFlags, pCount, pOut);
	}else{
		ph7_hashmap *pPatMap = (ph7_hashmap *)pPattern->x.pOther;
		ph7_hashmap_node *pPatNode;
		ph7_value sPat;
		SyBlob sA, sB, *pSrc, *pDst;
		sxu32 n;
		sxi32 rc = SXRET_OK;
		SyBlobInit(&sA, &pCtx->pVm->sAllocator);
		SyBlobInit(&sB, &pCtx->pVm->sAllocator);
		SyBlobAppend(&sA, zSubject, (sxu32)nSubLen); /* seed with the subject */
		pSrc = &sA; pDst = &sB;
		PH7_MemObjInit(pCtx->pVm, &sPat);
		pPatNode = pPatMap ? PH7_HashmapFirst(pPatMap) : 0;
		n = pPatMap ? pPatMap->nEntry : 0;
		while( n > 0 ){
			const char *zPattern;
			int nPatLen;
			pcre2_code *pCode;
			SyBlob *pSwap;
			PH7_HashmapExtractNodeValue(pPatNode, &sPat, FALSE);
			if( !PcreStrUV(pCtx, &sPat, &zPattern, &nPatLen) ){
				rc = SXERR_SYNTAX;
				PH7_MemObjRelease(&sPat);
				break;
			}
			pCode = PcreCompile(pCtx, zPattern, nPatLen, &nCapture);
			if( pCode == 0 ){
				rc = SXERR_SYNTAX; /* bad pattern, NOT a callback unwind */
				PH7_MemObjRelease(&sPat);
				break;
			}
			SyBlobReset(pDst);
			rc = PcreDoCallbackReplace(pCtx, pCode,
				(const char *)SyBlobData(pSrc), (int)SyBlobLength(pSrc),
				pCallback, limit, iFlags, pCount, pDst);
			/* The freshly-produced text becomes the subject for the next pattern */
			pSwap = pSrc; pSrc = pDst; pDst = pSwap;
			PH7_MemObjRelease(&sPat);
			if( PH7_CALLBACK_UNWOUND(rc) || rc == SXERR_SYNTAX ){
				break;
			}
			pPatNode = pPatNode->pPrev; /* insertion-order walk (reverse link) */
			n--;
		}
		if( rc == SXRET_OK ){
			SyBlobAppend(pOut, SyBlobData(pSrc), SyBlobLength(pSrc));
		}
		SyBlobRelease(&sA);
		SyBlobRelease(&sB);
		return rc;
	}
}

/* ======================================================================
 * preg_replace_callback(pattern, callback, subject [, limit [, &count [, flags]]])
 * ====================================================================== */
static int PH7_builtin_preg_replace_callback(ph7_context *pCtx, int nArg, ph7_value **apArg)
{
	int limit = -1;
	int iFlags = 0;
	int count = 0;
	sxi32 rc;

	if( nArg < 3 ){
		ph7_context_throw_error(pCtx, PH7_CTX_WARNING,
			"preg_replace_callback() expects at least 3 parameters");
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* php screens $callback as an ARGUMENT and says exactly what is wrong with it
	 * ("function \"f\" not found or invalid function name", "no array or string
	 * given", "class \"x\" not found", "array callback must have exactly two
	 * members"). PHL answered one warning for all four and carried on with NULL,
	 * where php raises a catchable TypeError and never runs the call. */
	{
		sxi32 rcCb = PH7_CheckCallbackArg(pCtx, apArg[1], 2, "callback", 0);
		if( rcCb != PH7_OK ){
			return rcCb;
		}
	}
	if( nArg >= 4 ){
		limit = PH7_ValueToIntSat(apArg[3]);
	}
	if( nArg >= 6 ){
		/* $flags shapes the match array handed to the callback exactly as it
		 * shapes preg_match()'s &$matches (PREG_OFFSET_CAPTURE /
		 * PREG_UNMATCHED_AS_NULL). php validates nothing here, so neither do we. */
		iFlags = ph7_value_to_int(apArg[5]);
	}
	pCtx->pVm->iPcreLastError = PHP_PREG_NO_ERROR;

	if( ph7_value_is_array(apArg[2]) ){
		/* Array subject: return an array, each element replaced, keys preserved
		 * (php; PHL used to stringify the whole array to "Array" and replace in
		 * THAT — a silent wrong answer). */
		ph7_hashmap *pSubMap = (ph7_hashmap *)apArg[2]->x.pOther;
		ph7_value *pResult = ph7_context_new_array(pCtx);
		ph7_value *pElem = ph7_context_new_scalar(pCtx);
		ph7_value sKey, sVal;
		ph7_hashmap_node *pNode;
		sxu32 n;
		if( pResult == 0 || pElem == 0 ){
			ph7_result_null(pCtx);
			return PH7_OK;
		}
		PH7_MemObjInit(pCtx->pVm, &sKey);
		PH7_MemObjInit(pCtx->pVm, &sVal);
		pNode = pSubMap ? PH7_HashmapFirst(pSubMap) : 0;
		n = pSubMap ? pSubMap->nEntry : 0;
		while( n > 0 ){
			const char *zSubject;
			int nSubLen;
			SyBlob sOut;
			PH7_HashmapExtractNodeKey(pNode, &sKey);
			PH7_HashmapExtractNodeValue(pNode, &sVal, FALSE);
			if( !PcreStrUV(pCtx, &sVal, &zSubject, &nSubLen) ){
				PH7_MemObjRelease(&sKey);
				PH7_MemObjRelease(&sVal);
				ph7_result_value(pCtx, pResult);
				goto set_count;
			}
			SyBlobInit(&sOut, &pCtx->pVm->sAllocator);
			rc = PcreCallbackReplaceSubject(pCtx, apArg[0], apArg[1], zSubject, nSubLen,
				limit, iFlags, &count, &sOut);
			if( rc != SXRET_OK ){
				/* A refused pattern drops THIS subject and php moves to the next,
				 * so the refusal is reported once per subject and the answer is
				 * the empty array. A throwing callback, and a coercion that
				 * threw, stop the call instead. */
				SyBlobRelease(&sOut);
				PH7_MemObjRelease(&sKey);
				PH7_MemObjRelease(&sVal);
				if( PH7_CALLBACK_UNWOUND(rc) ){
					pCtx->pVm->iPcreLastError = PHP_PREG_INTERNAL_ERROR;
					return rc;
				}
				if( pCtx->nThrowRc ){
					ph7_result_value(pCtx, pResult);
					goto set_count;
				}
				pNode = pNode->pPrev;
				n--;
				continue;
			}
			ph7_value_string(pElem, (const char *)SyBlobData(&sOut), (int)SyBlobLength(&sOut));
			ph7_array_add_elem(pResult, &sKey, pElem); /* copies key+value */
			ph7_value_reset_string_cursor(pElem);
			SyBlobRelease(&sOut);
			PH7_MemObjRelease(&sKey);
			PH7_MemObjRelease(&sVal);
			pNode = pNode->pPrev; /* insertion-order walk (reverse link) */
			n--;
		}
		ph7_result_value(pCtx, pResult);
	}else{
		/* Scalar subject: one replaced string. */
		const char *zSubject;
		int nSubLen;
		SyBlob sOut;
		if( !PcreStrUV(pCtx, apArg[2], &zSubject, &nSubLen) ){
			ph7_result_null(pCtx);
			goto set_count;
		}
		SyBlobInit(&sOut, &pCtx->pVm->sAllocator);
		rc = PcreCallbackReplaceSubject(pCtx, apArg[0], apArg[1], zSubject, nSubLen,
			limit, iFlags, &count, &sOut);
		if( rc != SXRET_OK ){
			SyBlobRelease(&sOut);
			if( PH7_CALLBACK_UNWOUND(rc) ){
				/* php records the aborted run: preg_last_error() reads
				 * PREG_INTERNAL_ERROR after a callback that threw. */
				pCtx->pVm->iPcreLastError = PHP_PREG_INTERNAL_ERROR;
				return rc;
			}
			/* Scalar subject: a bad pattern returns NULL (php). */
			ph7_result_null(pCtx);
			goto set_count;
		}
		ph7_result_string(pCtx, (const char *)SyBlobData(&sOut), (int)SyBlobLength(&sOut));
		SyBlobRelease(&sOut);
	}
set_count:
	/* Set &$count if provided — written on success AND on a bad-pattern failure
	 * (php always writes it: 0, or the count accumulated by earlier good patterns).
	 * A coercion that THREW is not one of those: php raises out of the call. */
	if( nArg >= 5 && pCtx->nThrowRc == 0 ){
		ph7_value sCount;
		PH7_MemObjInitFromInt(pCtx->pVm, &sCount, count);
		PH7_VmStoreArgByRef(pCtx->pVm, apArg[4], &sCount);
		PH7_MemObjRelease(&sCount);
	}
	return PH7_OK;
}

/* ======================================================================
 * preg_grep(pattern, array [, flags])
 *
 * php compiles the pattern ONCE, before it looks at the array at all: a refused
 * pattern is one diagnostic under preg_grep's own name and the answer FALSE,
 * even for an empty array. Written as embedded PHP over preg_match() this said
 * `preg_match():` once PER ELEMENT, answered an ARRAY (every element of it, with
 * PREG_GREP_INVERT), and never spoke at all when the array was empty -- so a
 * caller testing `=== false` saw a successful filter that had matched nothing.
 * ====================================================================== */
static int PH7_builtin_preg_grep(ph7_context *pCtx, int nArg, ph7_value **apArg)
{
	const char *zPattern;
	int nPatLen;
	pcre2_code *pCode;
	pcre2_match_data *pMatchData;
	sxu32 nCapture;
	int bInvert = 0;
	ph7_value *pResult;
	ph7_hashmap *pMap;
	ph7_hashmap_node *pNode;
	ph7_value sKey, sVal, sStr;
	sxu32 n;

	/* aBuiltinSig[] enforces php's arity before the call; this is the backstop
	 * that keeps a missing row from turning into an out-of-bounds apArg read. */
	if( nArg < 2 || !ph7_value_is_array(apArg[1]) ){
		ph7_result_bool(pCtx, 0);
		return PH7_OK;
	}
	zPattern = ph7_value_to_string(apArg[0], &nPatLen);
	if( nArg >= 3 ){
		bInvert = (ph7_value_to_int(apArg[2]) & PHP_PREG_GREP_INVERT) != 0;
	}
	pCode = PcreCompile(pCtx, zPattern, nPatLen, &nCapture);
	if( pCode == 0 ){
		ph7_result_bool(pCtx, 0);
		return PH7_OK;
	}
	pMatchData = pcre2_match_data_create_from_pattern(pCode, NULL);
	if( pMatchData == 0 ){
		ph7_result_bool(pCtx, 0);
		return PH7_OK;
	}
	pResult = ph7_context_new_array(pCtx);
	if( pResult == 0 ){
		pcre2_match_data_free(pMatchData);
		ph7_result_bool(pCtx, 0);
		return PH7_OK;
	}
	pCtx->pVm->iPcreLastError = PHP_PREG_NO_ERROR;
	pMap = (ph7_hashmap *)apArg[1]->x.pOther;
	PH7_MemObjInit(pCtx->pVm, &sKey);
	PH7_MemObjInit(pCtx->pVm, &sVal);
	PH7_MemObjInit(pCtx->pVm, &sStr);
	pNode = pMap ? PH7_HashmapFirst(pMap) : 0;
	n = pMap ? pMap->nEntry : 0;
	while( n > 0 ){
		const char *zSubject;
		int nSubLen, bKeep, rc;
		PH7_HashmapExtractNodeKey(pNode, &sKey);
		PH7_HashmapExtractNodeValue(pNode, &sVal, FALSE);
		/* The MATCH is made against the element's string form; what is KEPT is
		 * the element itself, so an int or a float comes back out as it went in.
		 * PcreStrUV coerces in place, hence the second slot. */
		PH7_MemObjRelease(&sStr);
		PH7_MemObjStore(&sVal, &sStr);
		sStr.nIdx = SXU32_HIGH;
		if( !PcreStrUV(pCtx, &sStr, &zSubject, &nSubLen) ){
			/* A coercion that threw stops the call where php stops it. */
			PH7_MemObjRelease(&sKey);
			PH7_MemObjRelease(&sVal);
			break;
		}
		rc = pcre2_match(pCode, (PCRE2_SPTR)zSubject, (PCRE2_SIZE)nSubLen,
			0, 0, pMatchData, PcreMatchCtx(pCtx->pVm));
		if( rc < 0 && rc != PCRE2_ERROR_NOMATCH ){
			/* php stops the walk at a failed match and answers what it kept */
			PcreSetMatchError(pCtx->pVm, rc);
			PH7_MemObjRelease(&sKey);
			PH7_MemObjRelease(&sVal);
			break;
		}
		bKeep = (rc >= 0);
		if( bInvert ){
			bKeep = !bKeep;
		}
		if( bKeep ){
			if( PH7_HashmapNodeIsRef(pNode) ){
				/* php copies the element's zval, a reference wrapper included:
				 * the kept element IS the input's reference */
				HashmapInsertNode((ph7_hashmap *)pResult->x.pOther, pNode, TRUE);
			}else{
				ph7_array_add_elem(pResult, &sKey, &sVal); /* copies key+value */
			}
		}
		PH7_MemObjRelease(&sKey);
		PH7_MemObjRelease(&sVal);
		pNode = pNode->pPrev; /* insertion-order walk (reverse link) */
		n--;
	}
	PH7_MemObjRelease(&sStr);
	pcre2_match_data_free(pMatchData);
	ph7_result_value(pCtx, pResult);
	return PH7_OK;
}

/* ======================================================================
 * preg_replace_callback_array(pattern, subject [, limit [, &count [, flags]]])
 *
 * One pass of preg_replace_callback() per entry, each fed the PREVIOUS entry's
 * output, and php validates each entry only when it reaches it -- so with
 * ['/a/' => good, '/b/' => 'nosuchfn'] the first replacement has already
 * happened when the TypeError for the second is raised. A refused pattern
 * answers NULL and leaves &$count untouched; an ARRAY subject is not that kind
 * of failure and degrades to the empty array with count 0.
 * ====================================================================== */
static int PH7_builtin_preg_replace_callback_array(ph7_context *pCtx, int nArg, ph7_value **apArg)
{
	ph7_value sSubject, sPat, sCb, sLimit, sCount, sFlags;
	ph7_value *apDeleg[6];
	ph7_hashmap *pMap;
	ph7_hashmap_node *pNode;
	sxu32 n;
	int total = 0;
	int bFailed = 0;
	sxi32 rc = PH7_OK;

	/* Same backstop as preg_grep's: the arity php reports is aBuiltinSig[]'s. */
	if( nArg < 2 || !ph7_value_is_array(apArg[0]) ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	PH7_MemObjInit(pCtx->pVm, &sSubject);
	PH7_MemObjInit(pCtx->pVm, &sPat);
	PH7_MemObjInit(pCtx->pVm, &sCb);
	PH7_MemObjInitFromInt(pCtx->pVm, &sLimit, nArg >= 3 ? PH7_ValueToIntSat(apArg[2]) : -1);
	PH7_MemObjInitFromInt(pCtx->pVm, &sCount, 0);
	PH7_MemObjInitFromInt(pCtx->pVm, &sFlags, nArg >= 5 ? ph7_value_to_int(apArg[4]) : 0);
	/* &$count out-slot with no caller variable behind it: PH7_VmStoreArgByRef
	 * writes through nIdx when it is not SXU32_HIGH, and a zeroed ph7_value's
	 * nIdx is 0 -- a REAL slot index, which would corrupt aMemObj[0]. */
	sCount.nIdx = SXU32_HIGH;
	PH7_MemObjStore(apArg[1], &sSubject);
	sSubject.nIdx = SXU32_HIGH;
	apDeleg[0] = &sPat;
	apDeleg[1] = &sCb;
	apDeleg[2] = &sSubject;
	apDeleg[3] = &sLimit;
	apDeleg[4] = &sCount;
	apDeleg[5] = &sFlags;
	pMap = (ph7_hashmap *)apArg[0]->x.pOther;
	pNode = pMap ? PH7_HashmapFirst(pMap) : 0;
	n = pMap ? pMap->nEntry : 0;
	while( n > 0 ){
		PH7_HashmapExtractNodeKey(pNode, &sPat);
		PH7_HashmapExtractNodeValue(pNode, &sCb, FALSE);
		if( (sPat.iFlags & MEMOBJ_STRING) == 0 ){
			/* An INT key is not a pattern; php names the whole argument. */
			rc = PH7_VmThrowException(pCtx, "TypeError",
				"preg_replace_callback_array(): Argument #1 ($pattern) must contain "
				"only string patterns as keys");
			goto done;
		}
		if( !ph7_value_is_callable(&sCb) ){
			rc = PH7_VmThrowException(pCtx, "TypeError",
				"preg_replace_callback_array(): Argument #1 ($pattern) must contain "
				"only valid callbacks");
			goto done;
		}
		/* pCtx->pRet ACCUMULATES -- ph7_result_string() appends to the return
		 * slot's blob -- so each delegated pass has to start from an empty one
		 * or the second entry's answer is glued onto the first's. */
		ph7_result_null(pCtx);
		rc = PH7_builtin_preg_replace_callback(pCtx, 6, apDeleg);
		if( rc != PH7_OK ){
			goto done;   /* the callback threw; it is already unwinding */
		}
		if( pCtx->nThrowRc != 0 ){
			/* ...or the pass raised one of its own (a subject element that
			 * cannot be a string) and answered anyway: php stops there, and
			 * the next entry's screen would throw a second time */
			bFailed = 1;
			goto done;
		}
		if( ph7_value_is_null(pCtx->pRet) ){
			/* A refused pattern: NULL, and &$count keeps whatever it held. */
			bFailed = 1;
			goto done;
		}
		total += ph7_value_to_int(&sCount);
		/* This entry's output is the next entry's subject */
		PH7_MemObjStore(pCtx->pRet, &sSubject);
		sSubject.nIdx = SXU32_HIGH;
		PH7_MemObjRelease(&sPat);
		PH7_MemObjRelease(&sCb);
		pNode = pNode->pPrev; /* insertion-order walk (reverse link) */
		n--;
	}
done:
	ph7_result_null(pCtx);
	if( !bFailed && rc == PH7_OK ){
		ph7_result_value(pCtx, &sSubject);
		if( nArg >= 4 ){
			ph7_value sTotal;
			PH7_MemObjInitFromInt(pCtx->pVm, &sTotal, total);
			PH7_VmStoreArgByRef(pCtx->pVm, apArg[3], &sTotal);
			PH7_MemObjRelease(&sTotal);
		}
	}
	PH7_MemObjRelease(&sSubject);
	PH7_MemObjRelease(&sPat);
	PH7_MemObjRelease(&sCb);
	PH7_MemObjRelease(&sLimit);
	PH7_MemObjRelease(&sCount);
	PH7_MemObjRelease(&sFlags);
	return rc;
}

/* ======================================================================
 * preg_quote(str [, delimiter])
 * ====================================================================== */
static int PH7_builtin_preg_quote(ph7_context *pCtx, int nArg, ph7_value **apArg)
{
	const char *zStr, *zDelim = 0;
	int nLen, nDelimLen = 0;
	const char *z, *zEnd;

	if( nArg < 1 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	zStr = ph7_value_to_string(apArg[0], &nLen);
	if( nArg >= 2 ){
		zDelim = ph7_value_to_string(apArg[1], &nDelimLen);
	}
	/* Type the result as a STRING up front: an empty subject quotes to the empty
	 * string, and the loop below would otherwise never touch the result at all,
	 * leaving php's `string` return as NULL. */
	ph7_result_string(pCtx, "", 0);
	z = zStr;
	zEnd = &zStr[nLen];
	while( z < zEnd ){
		char c = *z;
		if( c == '\0' ){
			/* php spells NUL as the three-digit escape "\000" (a backslash and a raw NUL
			 * byte, which is what this emitted, is not an escape at all: pcre reads the
			 * backslash as quoting the byte that FOLLOWS the NUL). */
			ph7_result_string(pCtx, "\\000", 4);
			z++;
			continue;
		}
		switch( c ){
			case '.': case '\\': case '+': case '*': case '?':
			case '[': case '^': case ']': case '$': case '(':
			case ')': case '{': case '}': case '=': case '!':
			case '<': case '>': case '|': case ':': case '-':
			case '#':
				ph7_result_string(pCtx, "\\", 1);
				break;
			default:
				if( nDelimLen > 0 && c == zDelim[0] ){
					ph7_result_string(pCtx, "\\", 1);
				}
				break;
		}
		ph7_result_string(pCtx, z, 1);
		z++;
	}
	return PH7_OK;
}

/* ======================================================================
 * preg_last_error()
 * ====================================================================== */
static int PH7_builtin_preg_last_error(ph7_context *pCtx, int nArg, ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	ph7_result_int(pCtx, pCtx->pVm->iPcreLastError);
	return PH7_OK;
}

/* ======================================================================
 * preg_last_error_msg()
 * ====================================================================== */
static int PH7_builtin_preg_last_error_msg(ph7_context *pCtx, int nArg, ph7_value **apArg)
{
	const char *zMsg;
	SXUNUSED(nArg); SXUNUSED(apArg);
	switch( pCtx->pVm->iPcreLastError ){
		case PHP_PREG_NO_ERROR:               zMsg = "No error"; break;
		case PHP_PREG_INTERNAL_ERROR:         zMsg = "Internal error"; break;
		case PHP_PREG_BACKTRACK_LIMIT_ERROR:  zMsg = "Backtrack limit exhausted"; break;
		case PHP_PREG_RECURSION_LIMIT_ERROR:  zMsg = "Recursion limit exhausted"; break;
		case PHP_PREG_BAD_UTF8_ERROR:         zMsg = "Malformed UTF-8 characters, possibly incorrectly encoded"; break;
		case PHP_PREG_BAD_UTF8_OFFSET_ERROR:  zMsg = "The offset did not correspond to the beginning of a valid UTF-8 code point"; break;
		case PHP_PREG_JIT_STACKLIMIT_ERROR:   zMsg = "JIT stack limit exhausted"; break;
		default: zMsg = "Unknown error"; break;
	}
	ph7_result_string(pCtx, zMsg, -1);
	return PH7_OK;
}

/*
 * The regex operation behind RegexIterator::accept(), in php's five REGIT modes.
 *
 * php reaches php_pcre_match_impl / php_pcre_split_impl / php_pcre_replace_impl
 * from spl_iterators.c rather than re-deriving any of it, and this is that door:
 * every mode is one of the builtins above, called with the arguments the PHP
 * spelling would have passed. The builtins answer through pCtx->pRet, which is
 * also accept()'s own return slot -- harmless because the caller writes its
 * boolean after this returns, and the reason pOut is a separate parameter.
 *
 * *pbOk is php's per-mode "matched" test: a positive match count, more than one
 * SPLIT piece, at least one REPLACE substitution. pOut receives the transformed
 * value for every mode but MATCH, which leaves the cached current() alone.
 */
PH7_PRIVATE sxi32 PH7_PcreRegitApply(
	ph7_context *pCtx,
	int iMode,               /* PH7_REGIT_* */
	ph7_value *pPattern,
	ph7_value *pSubject,
	int iPregFlags,
	ph7_value *pRepl,        /* REPLACE only */
	ph7_value *pOut,         /* transformed value (modes other than MATCH) */
	int *pbOk
	)
{
	ph7_value *apArg[5];
	ph7_value sFlags, sLimit, sCount;
	sxi32 rc = PH7_OK;
	*pbOk = 0;
	PH7_MemObjInitFromInt(pCtx->pVm,&sFlags,iPregFlags);
	PH7_MemObjInitFromInt(pCtx->pVm,&sLimit,-1);
	PH7_MemObjInitFromInt(pCtx->pVm,&sCount,0);
	/* A by-ref out-parameter with no caller slot behind it: PH7_VmStoreArgByRef
	 * writes through nIdx when it is not SXU32_HIGH, and a zeroed ph7_value's
	 * nIdx is 0 -- a REAL slot index, which would corrupt aMemObj[0]. */
	sCount.nIdx = SXU32_HIGH;
	if( pOut ){
		pOut->nIdx = SXU32_HIGH;
	}
	apArg[0] = pPattern;
	switch( iMode ){
		case PH7_REGIT_MATCH:
			apArg[1] = pSubject;
			rc = PH7_builtin_preg_match(pCtx,2,apArg);
			*pbOk = ph7_value_to_int(pCtx->pRet) > 0;
			break;
		case PH7_REGIT_GET_MATCH:
		case PH7_REGIT_ALL_MATCHES:
			apArg[1] = pSubject;
			apArg[2] = pOut;
			apArg[3] = &sFlags;
			rc = iMode == PH7_REGIT_GET_MATCH
				? PH7_builtin_preg_match(pCtx,4,apArg)
				: PH7_builtin_preg_match_all(pCtx,4,apArg);
			*pbOk = ph7_value_to_int(pCtx->pRet) > 0;
			break;
		case PH7_REGIT_SPLIT:
			apArg[1] = pSubject;
			apArg[2] = &sLimit;
			apArg[3] = &sFlags;
			rc = PH7_builtin_preg_split(pCtx,4,apArg);
			PH7_MemObjStore(pCtx->pRet,pOut);
			if( pOut->iFlags & MEMOBJ_HASHMAP ){
				*pbOk = ((ph7_hashmap *)pOut->x.pOther)->nEntry > 1;
			}
			break;
		case PH7_REGIT_REPLACE:
			apArg[1] = pRepl;
			apArg[2] = pSubject;
			apArg[3] = &sLimit;
			apArg[4] = &sCount;
			rc = PH7_builtin_preg_replace(pCtx,5,apArg);
			PH7_MemObjStore(pCtx->pRet,pOut);
			*pbOk = ph7_value_to_int(&sCount) > 0;
			break;
		default:
			break;
	}
	PH7_MemObjRelease(&sFlags);
	PH7_MemObjRelease(&sLimit);
	PH7_MemObjRelease(&sCount);
	return rc;
}
/* ===== Function registration table ===== */
/* ======================================================================
 * mbstring's regular expressions: mb_ereg*, mb_split, mb_regex_encoding
 * and mb_regex_set_options.
 *
 * php runs this family on Oniguruma, not on PCRE2, and the two disagree in
 * two places that matter and one that does not:
 *
 *  - Oniguruma's ONIG_OPTION_MULTILINE is PCRE2's DOTALL (dot matches a
 *    newline), and its ONIG_OPTION_SINGLELINE is the ABSENCE of PCRE2's
 *    MULTILINE (`^` is `\A` and `$` is `\Z`). mbstring's default option
 *    string is "pr" -- both of those bits, ruby syntax -- so the family
 *    starts out with a dot that crosses lines and anchors that do not,
 *    which is the exact opposite of what the letters look like they say.
 *  - `l` (find-longest) and `n` (find-not-empty) have no PCRE2 spelling.
 *    They are ACCEPTED and reported back by mb_regex_set_options(), and
 *    they do not change the match. So are the eight syntax letters: the
 *    grammar is PCRE2's whichever one is named.
 *  - a pattern that does not compile warns with PCRE2's message text where
 *    php prints Oniguruma's. The diagnostic's shape -- a warning naming the
 *    function, "mbregex compile err: ", and a false return -- is php's.
 *
 * PCRE2 reads only bytes and UTF-8, so text of every other regex encoding
 * is shown to it as UTF-8 and its offsets mapped back (mbre_row, mbre_text);
 * UTF-8 goes as it is, with UCP so `\w` covers the letters Oniguruma's does.
 * Every offset this family reports or takes is a byte offset of the
 * subject, which is php's.
 * ====================================================================== */
#ifndef PH7_DISABLE_BUILTIN_FUNC

#define MBRE_OPT_SET         0x0100  /* "a script has set these", so 0 reads as the default */
#define MBRE_OPT_IGNORECASE  0x0001
#define MBRE_OPT_EXTEND      0x0002
#define MBRE_OPT_MULTILINE   0x0004  /* onig: dot matches newline */
#define MBRE_OPT_SINGLELINE  0x0008  /* onig: ^ is \A and $ is \Z */
#define MBRE_OPT_LONGEST     0x0010  /* accepted, no PCRE2 spelling */
#define MBRE_OPT_NOTEMPTY    0x0020  /* accepted, no PCRE2 spelling */

#define MBRE_OPT_DEFAULT (MBRE_OPT_MULTILINE|MBRE_OPT_SINGLELINE)
#define MBRE_SYNTAX_DEFAULT 'r'

static sxu32 MbReOptOf(ph7_vm *pVm)
{
	return pVm->iMbReOpt ? (pVm->iMbReOpt & ~(sxu32)MBRE_OPT_SET) : (sxu32)MBRE_OPT_DEFAULT;
}
static int MbReSyntaxOf(ph7_vm *pVm)
{
	return pVm->iMbReSyntax ? (int)pVm->iMbReSyntax : MBRE_SYNTAX_DEFAULT;
}
/* Read an option string. The option bits AND the syntax are replaced
 * wholesale: php starts every string at ruby syntax (_php_mb_regex_init_options),
 * so mb_regex_set_options('x') after 'd' answers "xr", and an empty string
 * clears the bits. A refused letter changes neither. */
static int MbReParseOpt(const char *z,int n,sxu32 *pOpt,int *pSyntax,unsigned char *pBad)
{
	sxu32 opt = 0;
	int i,iSyntax = MBRE_SYNTAX_DEFAULT;
	for( i = 0 ; i < n ; ++i ){
		switch( z[i] ){
		case 'i': opt |= MBRE_OPT_IGNORECASE; break;
		case 'x': opt |= MBRE_OPT_EXTEND; break;
		case 'm': opt |= MBRE_OPT_MULTILINE; break;
		case 's': opt |= MBRE_OPT_SINGLELINE; break;
		case 'p': opt |= MBRE_OPT_MULTILINE|MBRE_OPT_SINGLELINE; break;
		case 'l': opt |= MBRE_OPT_LONGEST; break;
		case 'n': opt |= MBRE_OPT_NOTEMPTY; break;
		/* The syntax letters: java, gnu, grep, emacs, ruby, perl and the two
		 * POSIX grammars. PCRE2 answers all eight. */
		case 'j': case 'u': case 'g': case 'c':
		case 'r': case 'z': case 'b': case 'd':
			iSyntax = (unsigned char)z[i];
			break;
		default:
			*pBad = (unsigned char)z[i];
			return -1;
		}
	}
	*pOpt = opt;
	*pSyntax = iSyntax;
	return 0;
}
/* ...and write one back. php's order is i, x, the line pair, l, n, syntax --
 * and MULTILINE|SINGLELINE together collapse to the single letter 'p'. */
static int MbReOptString(sxu32 opt,int iSyntax,char *zBuf)
{
	int n = 0;
	if( opt & MBRE_OPT_IGNORECASE ){ zBuf[n++] = 'i'; }
	if( opt & MBRE_OPT_EXTEND ){ zBuf[n++] = 'x'; }
	if( (opt & (MBRE_OPT_MULTILINE|MBRE_OPT_SINGLELINE))
		== (MBRE_OPT_MULTILINE|MBRE_OPT_SINGLELINE) ){
		zBuf[n++] = 'p';
	}else{
		if( opt & MBRE_OPT_MULTILINE ){ zBuf[n++] = 'm'; }
		if( opt & MBRE_OPT_SINGLELINE ){ zBuf[n++] = 's'; }
	}
	if( opt & MBRE_OPT_LONGEST ){ zBuf[n++] = 'l'; }
	if( opt & MBRE_OPT_NOTEMPTY ){ zBuf[n++] = 'n'; }
	zBuf[n++] = (char)iSyntax;
	zBuf[n] = 0;
	return n;
}
/* The optional $options argument every matcher carries. It does NOT touch the
 * VM's own options -- mb_ereg_replace($p,$r,$s,'i') leaves
 * mb_regex_set_options() reading what it read before. */
static int MbReOptArg(ph7_context *pCtx,ph7_value *pArg,sxu32 *pOpt,int *pSyntax)
{
	const char *zOpt;
	int nOpt;
	unsigned char cBad = 0;
	*pOpt = MbReOptOf(pCtx->pVm);
	*pSyntax = MbReSyntaxOf(pCtx->pVm);
	if( pArg == 0 || ph7_value_is_null(pArg) ){
		return 0;
	}
	zOpt = ph7_value_to_string(pArg,&nOpt);
	if( MbReParseOpt(zOpt,nOpt,pOpt,pSyntax,&cBad) != 0 ){
		PH7_VmThrowException(pCtx,"ValueError","Option \"%c\" is not supported",(int)cBad);
		return -1;
	}
	return 0;
}
/* One compiled pattern is kept, because mb_ereg_search() walks a subject one
 * call at a time and would otherwise recompile per step. It is keyed on the
 * pattern bytes AND the options they were read under, so the same pattern
 * asked case-insensitively is a different entry. */
static struct {
	char *zKey;
	sxu32 nKey;
	pcre2_code *pCode;
	sxu32 nCapture;
} sMbReCache = { 0, 0, 0, 0 };
/*
 * php's mbregex is Oniguruma, and its compile refusal names the problem in
 * Oniguruma's words (onig_error_code_to_str); this engine compiles with PCRE2.
 * Where one PCRE2 error is one Oniguruma error -- derived by sweeping malformed
 * patterns against php -- the sentence is php's. A pattern only one engine
 * refuses, and the errors with no single counterpart, keep PCRE2's text.
 */
static const char * MbregexOnigWords(int errcode,const char *zPat,int nPat)
{
	int i;
	switch( errcode ){
	case PCRE2_ERROR_MISSING_SQUARE_BRACKET:
		/* Oniguruma reads `[]` and `[^]` as an EMPTY class, not an open one */
		for( i = 0 ; i + 1 < nPat ; i++ ){
			if( zPat[i] == '\\' ){
				i++;
				continue;
			}
			if( zPat[i] == '[' && (zPat[i+1] == ']'
			 || (zPat[i+1] == '^' && i + 2 < nPat && zPat[i+2] == ']')) ){
				return "empty char-class";
			}
		}
		return "premature end of char-class";
	case PCRE2_ERROR_MISSING_CLOSING_PARENTHESIS:   return "end pattern with unmatched parenthesis";
	case PCRE2_ERROR_UNMATCHED_CLOSING_PARENTHESIS: return "unmatched close parenthesis";
	case PCRE2_ERROR_QUANTIFIER_INVALID:            return "target of repeat operator is not specified";
	case PCRE2_ERROR_QUANTIFIER_TOO_BIG:            return "too big number for repeat range";
	case PCRE2_ERROR_END_BACKSLASH:                 return "end pattern at escape";
	case PCRE2_ERROR_CLASS_RANGE_ORDER:             return "empty range in char class";
	case PCRE2_ERROR_INVALID_AFTER_PARENS_QUERY:    return "undefined group option";
	case PCRE2_ERROR_UNKNOWN_POSIX_CLASS:           return "invalid POSIX bracket type";
	case PCRE2_ERROR_MISSING_COMMENT_CLOSING:       return "end pattern in group";
	case PCRE2_ERROR_CLASS_INVALID_RANGE:
		/* a class escape OPENING a range ([\w-a]) is unmatched; one ending
		 * it ([a-\d]) is a value at the end of the range */
		for( i = 0 ; i + 3 < nPat ; i++ ){
			if( zPat[i] == '\\' ){
				if( strchr("wWdDsShHpP",zPat[i+1]) && zPat[i+2] == '-' && zPat[i+3] != ']' ){
					return "unmatched range specifier in char-class";
				}
				i++;
			}
		}
		return "char-class value at end of range";
	case PCRE2_ERROR_BAD_SUBPATTERN_REFERENCE:      return "invalid backref number/name";
	default:
		return 0;
	}
}

/* Does the pattern hold a numbered backreference or call -- \1..\9, or
 * \k / \g with a (signed) number in <> or '' (or \g{n}, which is how the
 * rewrite spells \k<n>) -- outside a bracket class? */
static int MbReHasNumberedRef(const char *z,int n)
{
	int i,iClass = 0;
	for( i = 0 ; i < n ; ++i ){
		if( z[i] == '\\' && i + 1 < n ){
			char c = z[i+1];
			if( iClass == 0 ){
				if( c >= '1' && c <= '9' ){
					return 1;
				}
				if( (c == 'k' || c == 'g') && i + 2 < n && (z[i+2] == '<' || z[i+2] == '\'' || z[i+2] == '{') ){
					int j = i + 3;
					if( j < n && (z[j] == '-' || z[j] == '+') ){
						j++;
					}
					if( j < n && z[j] >= '0' && z[j] <= '9' ){
						return 1;
					}
				}
			}
			i++;
			continue;
		}
		if( z[i] == '[' ){
			iClass++;
		}else if( z[i] == ']' && iClass > 0 ){
			iClass--;
		}
	}
	return 0;
}
/* Does the pattern define a named group -- (?<name>, (?'name' or (?P<name> ? */
static int MbReDefinesName(const char *z,int n)
{
	int i;
	for( i = 0 ; i + 3 < n ; ++i ){
		if( z[i] == '\\' ){
			i++;
			continue;
		}
		if( z[i] == '(' && z[i+1] == '?' ){
			int j = i + 2;
			if( z[j] == 'P' && j + 1 < n && z[j+1] == '<' ){
				j++;
			}
			if( (z[j] == '<' || z[j] == '\'') && j + 1 < n
				&& z[j+1] != '=' && z[j+1] != '!' && (z[j+1] < '0' || z[j+1] > '9') ){
				return 1;
			}
		}
	}
	return 0;
}
/* The refusals Oniguruma words with the group NAME in them, from PCRE2's
 * error and the offset it points at (the name's first byte, or the end of the
 * pattern for one never closed). Answers 1 once it has warned. */
static int MbReOnigNameError(ph7_context *pCtx,int errcode,const char *z,int n,PCRE2_SIZE off)
{
	int i = (int)off,j;
	unsigned char c;
	switch( errcode ){
	case PCRE2_ERROR_SUBPATTERN_NAME_EXPECTED:
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"mbregex compile err: group name is empty");
		return 1;
	case PCRE2_ERROR_INVALID_SUBPATTERN_NAME:
		/* a name starting with a digit: as a definition it is an invalid name,
		 * as \k<1> / \g<1> a numbered reference, which a pattern with named
		 * groups refuses (and one without takes -- PCRE2 does not). PCRE2
		 * 10.42 points at the name's first byte, later ones past the digit:
		 * walk back to the byte after the opening < or ' either way. */
		if( i > n ){
			i = n;
		}
		while( i > 0 && z[i-1] != '<' && z[i-1] != '\'' ){
			i--;
		}
		if( i >= 3 && i <= n && (z[i-1] == '<' || z[i-1] == '\'')
			&& (z[i-2] == 'k' || z[i-2] == 'g') && z[i-3] == '\\' ){
			if( !MbReDefinesName(z,n) ){
				return 0;
			}
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
				"mbregex compile err: numbered backref/call is not allowed. (use name)");
			return 1;
		}
		for( j = i ; j < n && z[j] != '>' && z[j] != '\'' ; ++j ){}
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"mbregex compile err: invalid group name <%.*s>",j - i,&z[i]);
		return 1;
	case PCRE2_ERROR_MISSING_NAME_TERMINATOR:
		/* only a name the pattern ends inside; a name with a byte PCRE2 does
		 * not take is one Oniguruma accepts */
		if( i != n ){
			return 0;
		}
		for( j = i ; j > 0 && z[j-1] != '<' && z[j-1] != '\'' ; --j ){}
		if( j == 0 ){
			return 0;
		}
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"mbregex compile err: invalid group name <%.*s>",n - j,&z[j]);
		return 1;
	case PCRE2_ERROR_BAD_SUBPATTERN_REFERENCE:
		if( i >= n ){
			return 0;
		}
		c = (unsigned char)z[i];
		if( !(c == '_' || c >= 0x80 || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) ){
			return 0;   /* a number: Oniguruma words that one otherwise */
		}
		for( j = i ; j < n && z[j] != '>' && z[j] != '\'' && z[j] != ')' ; ++j ){}
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"mbregex compile err: undefined name <%.*s> reference",j - i,&z[i]);
		return 1;
	default:
		return 0;
	}
}
/*
 * The names mbstring's REGEX side accepts. It is not the encoding list: php
 * asks Oniguruma's own name table (php_mbregex.c's enc_name_map), whose rows
 * are fewer and spelled differently -- `latin1`, `cp1252`, `8bit` and the UCS-2
 * family are refused there, while `CP932` is taken. A row's first name is what
 * mb_regex_encoding() answers and what the "not valid" warning names. The name
 * given must ALSO be one mbstring itself knows (php_mb_regex_set_mbctype asks
 * mbfl_name2encoding too), which drops `UJIS`, `GB-2312`, `KOI-8R`, `US_ASCII`,
 * `ISO646` and the ISO-8859-11 row -- php refuses those -- and it is THAT
 * encoding, not the row's, a pattern and a subject must be valid text of.
 * (php's KOI8 row is left out: mbstring knows neither of its names.)
 *
 * Each row also says how this engine matches text of it, as PCRE2 reads only
 * bytes and UTF-8. UTF8 hands the subject over as it is, BYTE matches ASCII's
 * bytes. UNI rows -- UTF-16/32, KOI8-R and the ISO-8859 parts -- are decoded
 * to Unicode and matched under Unicode's classes, which is what Oniguruma's
 * tables for them are. MB2 rows are the CJK multibyte encodings, which
 * Oniguruma matches by CODE VALUE (a character's bytes read as one number) so
 * that a range runs in the encoding's own order, under ASCII classes in which
 * every multibyte character is also a word, graph and print character
 * (onigenc_mb2_is_code_ctype) and no non-ASCII letter has a case. Each of
 * their characters becomes a private code point that keeps that order and
 * sits above every cased letter: a double byte 0x20000 plus its code, EUC-JP's
 * 0x8F triple 0x30000 plus its last two bytes, EUC-TW's 0x8E quadruple 0x40000
 * plus its place in the sixteen 94x94 planes.
 */
#define MBRE_UTF8 0
#define MBRE_BYTE 1
#define MBRE_UNI  2
#define MBRE_MB2  3
/* the MB2 byte structures: Oniguruma's lead-byte length tables */
#define MBRE_LEAD_EUCJP 1   /* 0x8E -> 2, 0x8F -> 3, 0xA1-0xFE -> 2 */
#define MBRE_LEAD_SJIS  2   /* 0x81-0x9F and 0xE0-0xFC -> 2 */
#define MBRE_LEAD_EUC   3   /* 0xA1-0xFE -> 2: EUC-CN, EUC-KR */
#define MBRE_LEAD_EUCTW 4   /* 0x8E -> 4, 0xA1-0xFE -> 2 */
#define MBRE_LEAD_BIG5  5   /* as EUC, with other trail bytes */
#define MBRE_SB         1   /* (a UNI row's iLead) one byte, one character */
typedef struct mbre_row mbre_row;
struct mbre_row {
	const char *zNames;   /* NUL-separated; the first is the row's answer */
	const char *zDecode;  /* UNI: the mbstring encoding that decodes it */
	sxu8 iKind;
	sxu8 iLead;           /* MB2: its byte structure; UNI: MBRE_SB or 0 */
};
static const mbre_row aMbReRow[] = {
	{ "UTF-8\0UTF8\0", 0, MBRE_UTF8, 0 },   /* row 0: what a zeroed VM holds */
	{ "EUC-JP\0EUCJP\0X-EUC-JP\0UJIS\0EUCJP-WIN\0", 0, MBRE_MB2, MBRE_LEAD_EUCJP },
	{ "UTF-16\0UTF-16BE\0", "UTF-16BE", MBRE_UNI, 0 },
	{ "UTF-16LE\0", "UTF-16LE", MBRE_UNI, 0 },
	{ "UCS-4\0UTF-32\0UTF-32BE\0", "UCS-4", MBRE_UNI, 0 },
	{ "UCS-4LE\0UTF-32LE\0", "UCS-4LE", MBRE_UNI, 0 },
	{ "SJIS\0CP932\0MS932\0SHIFT_JIS\0SJIS-WIN\0WINDOWS-31J\0", 0, MBRE_MB2, MBRE_LEAD_SJIS },
	{ "BIG5\0BIG-5\0BIGFIVE\0CN-BIG5\0BIG-FIVE\0", 0, MBRE_MB2, MBRE_LEAD_BIG5 },
	{ "EUC-CN\0EUCCN\0EUC_CN\0GB-2312\0GB2312\0", 0, MBRE_MB2, MBRE_LEAD_EUC },
	{ "EUC-TW\0EUCTW\0EUC_TW\0", 0, MBRE_MB2, MBRE_LEAD_EUCTW },
	{ "EUC-KR\0EUCKR\0EUC_KR\0", 0, MBRE_MB2, MBRE_LEAD_EUC },
	{ "KOI8R\0KOI8-R\0KOI-8R\0", "KOI8-R", MBRE_UNI, MBRE_SB },
	{ "ISO-8859-1\0ISO8859-1\0", "ISO-8859-1", MBRE_UNI, MBRE_SB },
	{ "ISO-8859-2\0ISO8859-2\0", "ISO-8859-2", MBRE_UNI, MBRE_SB },
	{ "ISO-8859-3\0ISO8859-3\0", "ISO-8859-3", MBRE_UNI, MBRE_SB },
	{ "ISO-8859-4\0ISO8859-4\0", "ISO-8859-4", MBRE_UNI, MBRE_SB },
	{ "ISO-8859-5\0ISO8859-5\0", "ISO-8859-5", MBRE_UNI, MBRE_SB },
	{ "ISO-8859-6\0ISO8859-6\0", "ISO-8859-6", MBRE_UNI, MBRE_SB },
	{ "ISO-8859-7\0ISO8859-7\0", "ISO-8859-7", MBRE_UNI, MBRE_SB },
	{ "ISO-8859-8\0ISO8859-8\0", "ISO-8859-8", MBRE_UNI, MBRE_SB },
	{ "ISO-8859-9\0ISO8859-9\0", "ISO-8859-9", MBRE_UNI, MBRE_SB },
	{ "ISO-8859-10\0ISO8859-10\0", "ISO-8859-10", MBRE_UNI, MBRE_SB },
	{ "ISO-8859-11\0ISO8859-11\0", "ISO-8859-11", MBRE_UNI, MBRE_SB },
	{ "ISO-8859-13\0ISO8859-13\0", "ISO-8859-13", MBRE_UNI, MBRE_SB },
	{ "ISO-8859-14\0ISO8859-14\0", "ISO-8859-14", MBRE_UNI, MBRE_SB },
	{ "ISO-8859-15\0ISO8859-15\0", "ISO-8859-15", MBRE_UNI, MBRE_SB },
	{ "ISO-8859-16\0ISO8859-16\0", "ISO-8859-16", MBRE_UNI, MBRE_SB },
	{ "ASCII\0US-ASCII\0US_ASCII\0ISO646\0", 0, MBRE_BYTE, 0 },
};
static const mbre_row * MbReRowOf(ph7_vm *pVm)
{
	return &aMbReRow[pVm->iMbReRow < SX_ARRAYSIZE(aMbReRow) ? pVm->iMbReRow : 0];
}
/* The encoding-table index for a regex encoding name, or -1; *pRow gets its
 * row. php compares C strings, so the name ends at its first NUL. */
PH7_PRIVATE int PH7_MbReEncodingLookup(const char *zName,int nName,int *pRow)
{
	sxu32 i;
	int n = 0;
	while( n < nName && zName[n] ){
		n++;
	}
	for( i = 0 ; n > 0 && i < SX_ARRAYSIZE(aMbReRow) ; i++ ){
		const char *z;
		for( z = aMbReRow[i].zNames ; z[0] ; z += SyStrlen(z) + 1 ){
			if( (int)SyStrlen(z) == n && SyStrnicmp(z,zName,(sxu32)n) == 0 ){
				int iName = PH7_MbEncodingLookup(zName,n);
				const char *zDec = aMbReRow[i].zDecode;
				if( iName < 0 || (zDec && PH7_MbEncodingLookup(zDec,(int)SyStrlen(zDec)) < 0) ){
					return -1;
				}
				*pRow = (int)i;
				return iName;
			}
		}
	}
	return -1;
}
/* An MB2 character's byte length, by its lead byte (Oniguruma's tables) */
static sxu32 MbReMb2Len(int iLead,unsigned char c)
{
	switch( iLead ){
	case MBRE_LEAD_EUCJP: return c == 0x8F ? 3 : (c == 0x8E || (c >= 0xA1 && c <= 0xFE)) ? 2 : 1;
	case MBRE_LEAD_SJIS:  return ((c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC)) ? 2 : 1;
	case MBRE_LEAD_EUCTW: return c == 0x8E ? 4 : (c >= 0xA1 && c <= 0xFE) ? 2 : 1;
	default:              return (c >= 0xA1 && c <= 0xFE) ? 2 : 1;
	}
}
/* One character of an MB2 row: its byte length by the lead byte's table, and
 * its private code point. A character cut short by the end of the text is its
 * lead byte alone, as Oniguruma reads a byte it cannot pair. */
static sxu32 MbReMb2Code(int iLead,const unsigned char *z,sxu32 n,sxu32 *pLen)
{
	unsigned int c = z[0];
	sxu32 k = MbReMb2Len(iLead,z[0]);
	if( k > n ){
		k = 1;
	}
	*pLen = k;
	switch( k ){
	case 2:
		return 0x20000 + (c << 8 | z[1]);
	case 3:
		return 0x30000 + ((sxu32)z[1] << 8 | z[2]);
	case 4: {
		/* the plane byte and the two in it, each counted from 0xA1 */
		sxu32 p = (sxu32)(z[1] - 0xA1) & 0x0F;
		sxu32 r = z[2] >= 0xA1 ? (sxu32)(z[2] - 0xA1) : 0;
		sxu32 q = z[3] >= 0xA1 ? (sxu32)(z[3] - 0xA1) : 0;
		return 0x40000 + p * 0x2400 + (r > 0x5F ? 0x5F : r) * 0x60 + (q > 0x5F ? 0x5F : q);
	}
	default:
		return c;
	}
}
/* One character of a UTF-8 subject read where Oniguruma would: a well-formed
 * sequence is its code point, any other byte stands alone as its own value. */
static sxu32 MbReUtf8Code(const unsigned char *z,sxu32 n,sxu32 *pLen)
{
	unsigned int c = z[0];
	sxu32 k,i,cp;
	if( c < 0xC2 || c > 0xF4 ){
		*pLen = 1;
		return c;
	}
	k = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2;
	cp = c & (0x3F >> (k - 1));
	for( i = 1 ; i < k ; ++i ){
		if( i >= n || (z[i] & 0xC0) != 0x80 ){
			*pLen = 1;
			return c;
		}
		cp = cp << 6 | (z[i] & 0x3F);
	}
	if( (k == 3 && (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF))) || (k == 4 && (cp < 0x10000 || cp > 0x10FFFF)) ){
		*pLen = 1;
		return c;
	}
	*pLen = k;
	return cp;
}
/* One character of z[0..n-1] under a row, as the code point PCRE2 is shown */
static sxu32 MbReRowCode(const mbre_row *pRow,int iDecode,const char *z,sxu32 n,sxu32 *pLen)
{
	sxu32 cp;
	if( pRow->iKind == MBRE_MB2 ){
		return MbReMb2Code(pRow->iLead,(const unsigned char *)z,n,pLen);
	}
	if( pRow->iKind != MBRE_UNI ){
		return MbReUtf8Code((const unsigned char *)z,n,pLen);
	}
	cp = PH7_MbDecodeAt(z,n,iDecode,pLen);
	if( *pLen < 1 || *pLen > n ){
		*pLen = 1;
	}
	if( cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF) ){
		if( pRow->iLead != MBRE_SB ){
			/* a UTF-16/32 unit that is no character, or a unit cut short by
			 * the end: Oniguruma reads it as a unit that is no letter, no
			 * digit, nothing a literal names */
			return 0xFFFF;
		}
		/* not a character: its byte stands alone */
		*pLen = 1;
		cp = (unsigned char)z[0];
	}
	return cp;
}
/* cp as UTF-8 at z, answering its length (at most 4) */
static sxu32 MbReUtf8Put(unsigned char *z,sxu32 cp)
{
	if( cp < 0x80 ){ z[0] = (unsigned char)cp; return 1; }
	if( cp < 0x800 ){ z[0] = (unsigned char)(0xC0 | cp >> 6); z[1] = (unsigned char)(0x80 | (cp & 0x3F)); return 2; }
	if( cp < 0x10000 ){
		z[0] = (unsigned char)(0xE0 | cp >> 12); z[1] = (unsigned char)(0x80 | ((cp >> 6) & 0x3F));
		z[2] = (unsigned char)(0x80 | (cp & 0x3F));
		return 3;
	}
	z[0] = (unsigned char)(0xF0 | cp >> 18); z[1] = (unsigned char)(0x80 | ((cp >> 12) & 0x3F));
	z[2] = (unsigned char)(0x80 | ((cp >> 6) & 0x3F)); z[3] = (unsigned char)(0x80 | (cp & 0x3F));
	return 4;
}
static int MbReRowDecodeId(const mbre_row *pRow)
{
	return pRow->zDecode ? PH7_MbEncodingLookup(pRow->zDecode,(int)SyStrlen(pRow->zDecode)) : -1;
}
/*
 * Text of a row as PCRE2 is shown it, and the way back: aBack[u] is the text
 * offset of the character UTF-8 byte u belongs to (aBack[nUtf] = n), aFwd[o]
 * the UTF-8 offset a search from text offset o starts at -- the next
 * character's, for an offset inside one.
 *
 * php steps a zero-width match ONE BYTE (mb_ereg_replace, mb_split), and
 * Oniguruma then searches from inside a character, reading the bytes from
 * there as characters of their own while what lies BEHIND the start is still
 * the whole character it falls in (\b looks back at that). PCRE2 cannot start
 * inside a character, so the text is cut there: the character the cut falls
 * in stays whole before the cut, and the decoding starts over at the cut.
 *
 * Every character is at most twice its bytes in UTF-8 (a lone byte is below
 * 0x100, an MB2 pair at most four, a UTF-16 unit three), and the buffers are
 * malloc()ed because the one cached text outlives the VM that made it.
 */
typedef struct mbre_text mbre_text;
struct mbre_text {
	char *zSrc;      /* the text this is for, under which row */
	sxu32 nSrc;
	int iRow;
	char *zUtf;
	sxu32 nUtf;
	sxu32 *aBack;
	sxu32 *aFwd;
};
static mbre_text sMbReText = { 0, 0, -1, 0, 0, 0, 0 };
/* A loop matching one subject again and again (mb_ereg_replace, mb_split)
 * PINS it: while the pin holds, the cached text is known to be that subject's
 * without comparing it byte by byte at every step. Any rebuild drops the pin
 * (a callback may have matched another subject meanwhile); the next step that
 * finds the pinned subject cached again takes it back up. */
static struct {
	const char *zSub;   /* the pinned subject, 0 = none */
	sxu32 nSub;
	int bOk;            /* the cache holds it */
} sMbRePin = { 0, 0, 0 };
static void MbReTextFree(mbre_text *p)
{
	free(p->zSrc); free(p->zUtf); free(p->aBack); free(p->aFwd);
	p->zSrc = p->zUtf = 0;
	p->aBack = p->aFwd = 0;
	p->nSrc = p->nUtf = 0;
	p->iRow = -1;
}
/* Fill p for zSrc[0..nSrc-1] under the VM's regex row; with bMaps the two
 * offset maps too. Answers 0, or -1 when out of memory. */
static int MbReTextBuild(ph7_vm *pVm,mbre_text *p,const char *zSrc,sxu32 nSrc,int bMaps)
{
	const mbre_row *pRow = MbReRowOf(pVm);
	int iDecode = MbReRowDecodeId(pRow);
	sxu32 o = 0,u = 0,k,j;
	if( bMaps ){
		sMbRePin.bOk = 0;
	}
	MbReTextFree(p);
	p->zUtf = (char *)malloc(2 * (size_t)nSrc + 1);
	if( bMaps ){
		p->zSrc = (char *)malloc((size_t)nSrc + 1);
		p->aBack = (sxu32 *)malloc((2 * (size_t)nSrc + 1) * sizeof(sxu32));
		p->aFwd = (sxu32 *)malloc(((size_t)nSrc + 1) * sizeof(sxu32));
	}
	if( p->zUtf == 0 || (bMaps && (p->zSrc == 0 || p->aBack == 0 || p->aFwd == 0)) ){
		MbReTextFree(p);
		return -1;
	}
	while( o < nSrc ){
		sxu32 cp,w;
		cp = MbReRowCode(pRow,iDecode,&zSrc[o],nSrc - o,&k);
		w = MbReUtf8Put((unsigned char *)&p->zUtf[u],cp);
		if( bMaps ){
			p->aFwd[o] = u;
			for( j = 1 ; j < k ; ++j ){
				p->aFwd[o + j] = u + w;
			}
			for( j = 0 ; j < w ; ++j ){
				p->aBack[u + j] = o;
			}
		}
		u += w;
		o += k;
	}
	p->nUtf = u;
	if( bMaps ){
		p->aFwd[nSrc] = u;
		p->aBack[u] = nSrc;
		if( nSrc > 0 ){
			SyMemcpy(zSrc,p->zSrc,nSrc);
		}
		p->nSrc = nSrc;
		p->iRow = (int)pVm->iMbReRow;
	}
	return 0;
}
/* The cached subject text; 0 when out of memory */
static mbre_text * MbReSubjectText(ph7_vm *pVm,const char *zSub,sxu32 nSub)
{
	mbre_text *p = &sMbReText;
	int bPinned = sMbRePin.zSub == zSub && sMbRePin.nSub == nSub && zSub != 0;
	if( p->zSrc && p->iRow == (int)pVm->iMbReRow && p->nSrc == nSub
		&& ((bPinned && sMbRePin.bOk) || nSub == 0 || SyMemcmp(p->zSrc,zSub,nSub) == 0) ){
		sMbRePin.bOk = bPinned;
		return p;
	}
	if( MbReTextBuild(pVm,p,zSub,nSub,1) != 0 ){
		return 0;
	}
	sMbRePin.bOk = bPinned;
	return p;
}
/* The text cut at iCut (above), spliced out of the uncut one: its middle runs
 * from the start of the character the cut falls in to the first offset past
 * the cut at which the two decodings meet again, and only the middle has a
 * map of its own. It is a WINDOW of the text: nBehind characters before the
 * middle (what a look-behind can reach) and some nAhead bytes after it, so
 * that a replace stepping through every byte of a long text does not copy the
 * whole text at each step; a match that runs into the window's end is tried
 * again over the whole text. */
typedef struct mbre_cut mbre_cut;
struct mbre_cut {
	char *zUtf;
	sxu32 nUtf;
	sxu32 uPre;           /* the uncut text's offset the window starts at */
	sxu32 uMid,uMidEnd;   /* the middle, in the cut text */
	sxu32 uSuffix;        /* the uncut text's offset uMidEnd stands for */
	sxu32 *aMid;          /* text offsets of the middle's bytes */
	sxu32 uStart;         /* the cut, in the cut text */
	int bToEnd;           /* the window runs to the end of the text */
};
static int MbReCutBuild(ph7_vm *pVm,const mbre_text *pT,const char *zSub,sxu32 nSub,sxu32 iCut,
	sxu32 nBehind,sxu32 nAhead,mbre_cut *c)
{
	const mbre_row *pRow = MbReRowOf(pVm);
	int iDecode = MbReRowDecodeId(pRow);
	sxu32 s0 = pT->aBack[pT->aFwd[iCut] - 1];
	sxu32 o,r,u,k,j,w,uMid,uEnd,i;
	/* where the decoding from the cut meets the uncut one again -- which it
	 * may never do (EUC text of double bytes read from an odd offset), so
	 * the look ends with the window */
	for( r = iCut ; r < nSub && r - iCut <= nAhead ; r += k ){
		if( r > iCut && pT->aBack[pT->aFwd[r]] == r ){
			break;
		}
		MbReRowCode(pRow,iDecode,&zSub[r],nSub - r,&k);
	}
	if( r > nSub ){
		r = nSub;
	}
	uMid = pT->aFwd[s0];
	c->uSuffix = pT->aFwd[r];
	/* the window: nBehind characters back, nAhead bytes on (to a character
	 * start) */
	c->uPre = uMid;
	for( i = 0 ; i < nBehind && c->uPre > 0 ; ++i ){
		do{ c->uPre--; }while( c->uPre > 0 && ((unsigned char)pT->zUtf[c->uPre] & 0xC0) == 0x80 );
	}
	if( r < nSub && pT->aBack[pT->aFwd[r]] != r ){
		uEnd = c->uSuffix = pT->aFwd[r];   /* never met: the window ends with the middle */
	}else{
		uEnd = pT->nUtf - c->uSuffix > nAhead ? c->uSuffix + nAhead : pT->nUtf;
	}
	while( uEnd < pT->nUtf && ((unsigned char)pT->zUtf[uEnd] & 0xC0) == 0x80 ){
		uEnd++;
	}
	c->bToEnd = uEnd == pT->nUtf && r == nSub;
	c->uMid = uMid - c->uPre;
	/* the whole straddler, then at most two UTF-8 bytes per byte from the cut */
	c->zUtf = (char *)malloc((size_t)(pT->aFwd[iCut] - c->uPre) + 2 * (size_t)(r - iCut) + (uEnd - c->uSuffix) + 1);
	c->aMid = (sxu32 *)malloc(((size_t)(pT->aFwd[iCut] - uMid) + 2 * (size_t)(r - iCut) + 1) * sizeof(sxu32));
	if( c->zUtf == 0 || c->aMid == 0 ){
		free(c->zUtf);
		free(c->aMid);
		return -1;
	}
	SyMemcpy(&pT->zUtf[c->uPre],c->zUtf,c->uMid);
	u = c->uMid;
	/* the character the cut falls in, whole, as the uncut text has it */
	w = pT->aFwd[iCut] - uMid;
	SyMemcpy(&pT->zUtf[uMid],&c->zUtf[u],w);
	for( j = 0 ; j < w ; ++j ){
		c->aMid[j] = s0;
	}
	u += w;
	c->uStart = u;
	for( o = iCut ; o < r ; o += k ){
		sxu32 cp = MbReRowCode(pRow,iDecode,&zSub[o],nSub - o,&k);
		w = MbReUtf8Put((unsigned char *)&c->zUtf[u],cp);
		for( j = 0 ; j < w ; ++j ){
			c->aMid[u - c->uMid + j] = o;
		}
		u += w;
	}
	c->uMidEnd = u;
	SyMemcpy(&pT->zUtf[c->uSuffix],&c->zUtf[u],uEnd - c->uSuffix);
	c->nUtf = u + (uEnd - c->uSuffix);
	return 0;
}
/* A cut or uncut text's UTF-8 offset back as a subject offset */
static sxu32 MbReBack(const mbre_text *pT,const mbre_cut *c,sxu32 u)
{
	if( c == 0 ){
		return pT->aBack[u];
	}
	if( u < c->uMid ){
		return pT->aBack[u + c->uPre];
	}
	if( u < c->uMidEnd ){
		return c->aMid[u - c->uMid];
	}
	return pT->aBack[u - c->uMidEnd + c->uSuffix];
}
/*
 * An MB2 pattern, once it is code points, rewritten so PCRE2's ASCII classes
 * read as Oniguruma's: every multibyte character (a private code point from
 * 0x20000 on) is also a word character, so \w, \W, \b and \B, and the word,
 * graph and print classes inside brackets, take that range in. A negated
 * class item inside brackets ([\W], [[:^graph:]]) is left as it is.
 */
#define MBRE_MB_WIDE "\\x{20000}-\\x{10FFFF}"
#define MBRE_MB_W    "[\\w" MBRE_MB_WIDE "]"
#define MBRE_GR(c) ((c) >= 0xA1 && (c) <= 0xFE)
/* Whether one character's bytes (n of them, n its full length) are a
 * character Oniguruma takes in a hex escape -- measured against php: EUC
 * pairs are two GR bytes, EUC-JP's 0x8E takes a kana byte and its 0x8F two GR
 * bytes, SJIS takes the half-width kana alone and its pairs' second byte from
 * 0x40-0x7E and 0x80-0xFC, BIG5 trails are 0x40-0x7E and GR, EUC-TW's 0x8E
 * takes a plane byte 0xA1-0xB0 and two GR bytes; any other byte above ASCII
 * alone is no character. */
static int MbReMb2Valid(int iLead,const unsigned char *b,sxu32 n)
{
	if( n == 1 ){
		return b[0] < 0x80 || (iLead == MBRE_LEAD_SJIS && b[0] >= 0xA1 && b[0] <= 0xDF);
	}
	switch( iLead ){
	case MBRE_LEAD_EUCJP:
		if( n == 3 ){ return b[0] == 0x8F && MBRE_GR(b[1]) && MBRE_GR(b[2]); }
		return b[0] == 0x8E ? (b[1] >= 0xA1 && b[1] <= 0xDF) : (MBRE_GR(b[0]) && MBRE_GR(b[1]));
	case MBRE_LEAD_SJIS:
		return (b[1] >= 0x40 && b[1] <= 0x7E) || (b[1] >= 0x80 && b[1] <= 0xFC);
	case MBRE_LEAD_BIG5:
		return MBRE_GR(b[0]) && ((b[1] >= 0x40 && b[1] <= 0x7E) || MBRE_GR(b[1]));
	case MBRE_LEAD_EUCTW:
		if( n == 4 ){ return b[0] == 0x8E && b[1] >= 0xA1 && b[1] <= 0xB0 && MBRE_GR(b[2]) && MBRE_GR(b[3]); }
		return MBRE_GR(b[0]) && MBRE_GR(b[1]);
	default:
		return MBRE_GR(b[0]) && MBRE_GR(b[1]);
	}
}
/* Unicode blocks as Oniguruma names them for \p{In_...}: the name folded to
 * lowercase with spaces, `_` and `-` dropped, and the block's code points.
 * Generated from the Unicode Character Database's Blocks.txt (15.0, plus
 * 15.1's CJK Extension I, which php's Oniguruma knows); every block checked
 * against php's mb_ereg at both ends and one past each. Sorted by name. */
static const struct { const char *zName; unsigned int iFirst,iLast; } aMbReBlock[] = {
	{ "adlam", 0x1E900, 0x1E95F },
	{ "aegeannumbers", 0x10100, 0x1013F },
	{ "ahom", 0x11700, 0x1174F },
	{ "alchemicalsymbols", 0x1F700, 0x1F77F },
	{ "alphabeticpresentationforms", 0xFB00, 0xFB4F },
	{ "anatolianhieroglyphs", 0x14400, 0x1467F },
	{ "ancientgreekmusicalnotation", 0x1D200, 0x1D24F },
	{ "ancientgreeknumbers", 0x10140, 0x1018F },
	{ "ancientsymbols", 0x10190, 0x101CF },
	{ "arabic", 0x600, 0x6FF },
	{ "arabicextendeda", 0x8A0, 0x8FF },
	{ "arabicextendedb", 0x870, 0x89F },
	{ "arabicextendedc", 0x10EC0, 0x10EFF },
	{ "arabicmathematicalalphabeticsymbols", 0x1EE00, 0x1EEFF },
	{ "arabicpresentationformsa", 0xFB50, 0xFDFF },
	{ "arabicpresentationformsb", 0xFE70, 0xFEFF },
	{ "arabicsupplement", 0x750, 0x77F },
	{ "armenian", 0x530, 0x58F },
	{ "arrows", 0x2190, 0x21FF },
	{ "avestan", 0x10B00, 0x10B3F },
	{ "balinese", 0x1B00, 0x1B7F },
	{ "bamum", 0xA6A0, 0xA6FF },
	{ "bamumsupplement", 0x16800, 0x16A3F },
	{ "basiclatin", 0x0, 0x7F },
	{ "bassavah", 0x16AD0, 0x16AFF },
	{ "batak", 0x1BC0, 0x1BFF },
	{ "bengali", 0x980, 0x9FF },
	{ "bhaiksuki", 0x11C00, 0x11C6F },
	{ "blockelements", 0x2580, 0x259F },
	{ "bopomofo", 0x3100, 0x312F },
	{ "bopomofoextended", 0x31A0, 0x31BF },
	{ "boxdrawing", 0x2500, 0x257F },
	{ "brahmi", 0x11000, 0x1107F },
	{ "braillepatterns", 0x2800, 0x28FF },
	{ "buginese", 0x1A00, 0x1A1F },
	{ "buhid", 0x1740, 0x175F },
	{ "byzantinemusicalsymbols", 0x1D000, 0x1D0FF },
	{ "carian", 0x102A0, 0x102DF },
	{ "caucasianalbanian", 0x10530, 0x1056F },
	{ "chakma", 0x11100, 0x1114F },
	{ "cham", 0xAA00, 0xAA5F },
	{ "cherokee", 0x13A0, 0x13FF },
	{ "cherokeesupplement", 0xAB70, 0xABBF },
	{ "chesssymbols", 0x1FA00, 0x1FA6F },
	{ "chorasmian", 0x10FB0, 0x10FDF },
	{ "cjkcompatibility", 0x3300, 0x33FF },
	{ "cjkcompatibilityforms", 0xFE30, 0xFE4F },
	{ "cjkcompatibilityideographs", 0xF900, 0xFAFF },
	{ "cjkcompatibilityideographssupplement", 0x2F800, 0x2FA1F },
	{ "cjkradicalssupplement", 0x2E80, 0x2EFF },
	{ "cjkstrokes", 0x31C0, 0x31EF },
	{ "cjksymbolsandpunctuation", 0x3000, 0x303F },
	{ "cjkunifiedideographs", 0x4E00, 0x9FFF },
	{ "cjkunifiedideographsextensiona", 0x3400, 0x4DBF },
	{ "cjkunifiedideographsextensionb", 0x20000, 0x2A6DF },
	{ "cjkunifiedideographsextensionc", 0x2A700, 0x2B73F },
	{ "cjkunifiedideographsextensiond", 0x2B740, 0x2B81F },
	{ "cjkunifiedideographsextensione", 0x2B820, 0x2CEAF },
	{ "cjkunifiedideographsextensionf", 0x2CEB0, 0x2EBEF },
	{ "cjkunifiedideographsextensiong", 0x30000, 0x3134F },
	{ "cjkunifiedideographsextensionh", 0x31350, 0x323AF },
	{ "cjkunifiedideographsextensioni", 0x2EBF0, 0x2EE5F },
	{ "combiningdiacriticalmarks", 0x300, 0x36F },
	{ "combiningdiacriticalmarksextended", 0x1AB0, 0x1AFF },
	{ "combiningdiacriticalmarksforsymbols", 0x20D0, 0x20FF },
	{ "combiningdiacriticalmarkssupplement", 0x1DC0, 0x1DFF },
	{ "combininghalfmarks", 0xFE20, 0xFE2F },
	{ "commonindicnumberforms", 0xA830, 0xA83F },
	{ "controlpictures", 0x2400, 0x243F },
	{ "coptic", 0x2C80, 0x2CFF },
	{ "copticepactnumbers", 0x102E0, 0x102FF },
	{ "countingrodnumerals", 0x1D360, 0x1D37F },
	{ "cuneiform", 0x12000, 0x123FF },
	{ "cuneiformnumbersandpunctuation", 0x12400, 0x1247F },
	{ "currencysymbols", 0x20A0, 0x20CF },
	{ "cypriotsyllabary", 0x10800, 0x1083F },
	{ "cyprominoan", 0x12F90, 0x12FFF },
	{ "cyrillic", 0x400, 0x4FF },
	{ "cyrillicextendeda", 0x2DE0, 0x2DFF },
	{ "cyrillicextendedb", 0xA640, 0xA69F },
	{ "cyrillicextendedc", 0x1C80, 0x1C8F },
	{ "cyrillicextendedd", 0x1E030, 0x1E08F },
	{ "cyrillicsupplement", 0x500, 0x52F },
	{ "deseret", 0x10400, 0x1044F },
	{ "devanagari", 0x900, 0x97F },
	{ "devanagariextended", 0xA8E0, 0xA8FF },
	{ "devanagariextendeda", 0x11B00, 0x11B5F },
	{ "dingbats", 0x2700, 0x27BF },
	{ "divesakuru", 0x11900, 0x1195F },
	{ "dogra", 0x11800, 0x1184F },
	{ "dominotiles", 0x1F030, 0x1F09F },
	{ "duployan", 0x1BC00, 0x1BC9F },
	{ "earlydynasticcuneiform", 0x12480, 0x1254F },
	{ "egyptianhieroglyphformatcontrols", 0x13430, 0x1345F },
	{ "egyptianhieroglyphs", 0x13000, 0x1342F },
	{ "elbasan", 0x10500, 0x1052F },
	{ "elymaic", 0x10FE0, 0x10FFF },
	{ "emoticons", 0x1F600, 0x1F64F },
	{ "enclosedalphanumerics", 0x2460, 0x24FF },
	{ "enclosedalphanumericsupplement", 0x1F100, 0x1F1FF },
	{ "enclosedcjklettersandmonths", 0x3200, 0x32FF },
	{ "enclosedideographicsupplement", 0x1F200, 0x1F2FF },
	{ "ethiopic", 0x1200, 0x137F },
	{ "ethiopicextended", 0x2D80, 0x2DDF },
	{ "ethiopicextendeda", 0xAB00, 0xAB2F },
	{ "ethiopicextendedb", 0x1E7E0, 0x1E7FF },
	{ "ethiopicsupplement", 0x1380, 0x139F },
	{ "generalpunctuation", 0x2000, 0x206F },
	{ "geometricshapes", 0x25A0, 0x25FF },
	{ "geometricshapesextended", 0x1F780, 0x1F7FF },
	{ "georgian", 0x10A0, 0x10FF },
	{ "georgianextended", 0x1C90, 0x1CBF },
	{ "georgiansupplement", 0x2D00, 0x2D2F },
	{ "glagolitic", 0x2C00, 0x2C5F },
	{ "glagoliticsupplement", 0x1E000, 0x1E02F },
	{ "gothic", 0x10330, 0x1034F },
	{ "grantha", 0x11300, 0x1137F },
	{ "greekandcoptic", 0x370, 0x3FF },
	{ "greekextended", 0x1F00, 0x1FFF },
	{ "gujarati", 0xA80, 0xAFF },
	{ "gunjalagondi", 0x11D60, 0x11DAF },
	{ "gurmukhi", 0xA00, 0xA7F },
	{ "halfwidthandfullwidthforms", 0xFF00, 0xFFEF },
	{ "hangulcompatibilityjamo", 0x3130, 0x318F },
	{ "hanguljamo", 0x1100, 0x11FF },
	{ "hanguljamoextendeda", 0xA960, 0xA97F },
	{ "hanguljamoextendedb", 0xD7B0, 0xD7FF },
	{ "hangulsyllables", 0xAC00, 0xD7AF },
	{ "hanifirohingya", 0x10D00, 0x10D3F },
	{ "hanunoo", 0x1720, 0x173F },
	{ "hatran", 0x108E0, 0x108FF },
	{ "hebrew", 0x590, 0x5FF },
	{ "highprivateusesurrogates", 0xDB80, 0xDBFF },
	{ "highsurrogates", 0xD800, 0xDB7F },
	{ "hiragana", 0x3040, 0x309F },
	{ "ideographicdescriptioncharacters", 0x2FF0, 0x2FFF },
	{ "ideographicsymbolsandpunctuation", 0x16FE0, 0x16FFF },
	{ "imperialaramaic", 0x10840, 0x1085F },
	{ "indicsiyaqnumbers", 0x1EC70, 0x1ECBF },
	{ "inscriptionalpahlavi", 0x10B60, 0x10B7F },
	{ "inscriptionalparthian", 0x10B40, 0x10B5F },
	{ "ipaextensions", 0x250, 0x2AF },
	{ "javanese", 0xA980, 0xA9DF },
	{ "kaithi", 0x11080, 0x110CF },
	{ "kaktoviknumerals", 0x1D2C0, 0x1D2DF },
	{ "kanaextendeda", 0x1B100, 0x1B12F },
	{ "kanaextendedb", 0x1AFF0, 0x1AFFF },
	{ "kanasupplement", 0x1B000, 0x1B0FF },
	{ "kanbun", 0x3190, 0x319F },
	{ "kangxiradicals", 0x2F00, 0x2FDF },
	{ "kannada", 0xC80, 0xCFF },
	{ "katakana", 0x30A0, 0x30FF },
	{ "katakanaphoneticextensions", 0x31F0, 0x31FF },
	{ "kawi", 0x11F00, 0x11F5F },
	{ "kayahli", 0xA900, 0xA92F },
	{ "kharoshthi", 0x10A00, 0x10A5F },
	{ "khitansmallscript", 0x18B00, 0x18CFF },
	{ "khmer", 0x1780, 0x17FF },
	{ "khmersymbols", 0x19E0, 0x19FF },
	{ "khojki", 0x11200, 0x1124F },
	{ "khudawadi", 0x112B0, 0x112FF },
	{ "lao", 0xE80, 0xEFF },
	{ "latin1supplement", 0x80, 0xFF },
	{ "latinextendeda", 0x100, 0x17F },
	{ "latinextendedadditional", 0x1E00, 0x1EFF },
	{ "latinextendedb", 0x180, 0x24F },
	{ "latinextendedc", 0x2C60, 0x2C7F },
	{ "latinextendedd", 0xA720, 0xA7FF },
	{ "latinextendede", 0xAB30, 0xAB6F },
	{ "latinextendedf", 0x10780, 0x107BF },
	{ "latinextendedg", 0x1DF00, 0x1DFFF },
	{ "lepcha", 0x1C00, 0x1C4F },
	{ "letterlikesymbols", 0x2100, 0x214F },
	{ "limbu", 0x1900, 0x194F },
	{ "lineara", 0x10600, 0x1077F },
	{ "linearbideograms", 0x10080, 0x100FF },
	{ "linearbsyllabary", 0x10000, 0x1007F },
	{ "lisu", 0xA4D0, 0xA4FF },
	{ "lisusupplement", 0x11FB0, 0x11FBF },
	{ "lowsurrogates", 0xDC00, 0xDFFF },
	{ "lycian", 0x10280, 0x1029F },
	{ "lydian", 0x10920, 0x1093F },
	{ "mahajani", 0x11150, 0x1117F },
	{ "mahjongtiles", 0x1F000, 0x1F02F },
	{ "makasar", 0x11EE0, 0x11EFF },
	{ "malayalam", 0xD00, 0xD7F },
	{ "mandaic", 0x840, 0x85F },
	{ "manichaean", 0x10AC0, 0x10AFF },
	{ "marchen", 0x11C70, 0x11CBF },
	{ "masaramgondi", 0x11D00, 0x11D5F },
	{ "mathematicalalphanumericsymbols", 0x1D400, 0x1D7FF },
	{ "mathematicaloperators", 0x2200, 0x22FF },
	{ "mayannumerals", 0x1D2E0, 0x1D2FF },
	{ "medefaidrin", 0x16E40, 0x16E9F },
	{ "meeteimayek", 0xABC0, 0xABFF },
	{ "meeteimayekextensions", 0xAAE0, 0xAAFF },
	{ "mendekikakui", 0x1E800, 0x1E8DF },
	{ "meroiticcursive", 0x109A0, 0x109FF },
	{ "meroitichieroglyphs", 0x10980, 0x1099F },
	{ "miao", 0x16F00, 0x16F9F },
	{ "miscellaneousmathematicalsymbolsa", 0x27C0, 0x27EF },
	{ "miscellaneousmathematicalsymbolsb", 0x2980, 0x29FF },
	{ "miscellaneoussymbols", 0x2600, 0x26FF },
	{ "miscellaneoussymbolsandarrows", 0x2B00, 0x2BFF },
	{ "miscellaneoussymbolsandpictographs", 0x1F300, 0x1F5FF },
	{ "miscellaneoustechnical", 0x2300, 0x23FF },
	{ "modi", 0x11600, 0x1165F },
	{ "modifiertoneletters", 0xA700, 0xA71F },
	{ "mongolian", 0x1800, 0x18AF },
	{ "mongoliansupplement", 0x11660, 0x1167F },
	{ "mro", 0x16A40, 0x16A6F },
	{ "multani", 0x11280, 0x112AF },
	{ "musicalsymbols", 0x1D100, 0x1D1FF },
	{ "myanmar", 0x1000, 0x109F },
	{ "myanmarextendeda", 0xAA60, 0xAA7F },
	{ "myanmarextendedb", 0xA9E0, 0xA9FF },
	{ "nabataean", 0x10880, 0x108AF },
	{ "nagmundari", 0x1E4D0, 0x1E4FF },
	{ "nandinagari", 0x119A0, 0x119FF },
	{ "newa", 0x11400, 0x1147F },
	{ "newtailue", 0x1980, 0x19DF },
	{ "nko", 0x7C0, 0x7FF },
	{ "numberforms", 0x2150, 0x218F },
	{ "nushu", 0x1B170, 0x1B2FF },
	{ "nyiakengpuachuehmong", 0x1E100, 0x1E14F },
	{ "ogham", 0x1680, 0x169F },
	{ "olchiki", 0x1C50, 0x1C7F },
	{ "oldhungarian", 0x10C80, 0x10CFF },
	{ "olditalic", 0x10300, 0x1032F },
	{ "oldnortharabian", 0x10A80, 0x10A9F },
	{ "oldpermic", 0x10350, 0x1037F },
	{ "oldpersian", 0x103A0, 0x103DF },
	{ "oldsogdian", 0x10F00, 0x10F2F },
	{ "oldsoutharabian", 0x10A60, 0x10A7F },
	{ "oldturkic", 0x10C00, 0x10C4F },
	{ "olduyghur", 0x10F70, 0x10FAF },
	{ "opticalcharacterrecognition", 0x2440, 0x245F },
	{ "oriya", 0xB00, 0xB7F },
	{ "ornamentaldingbats", 0x1F650, 0x1F67F },
	{ "osage", 0x104B0, 0x104FF },
	{ "osmanya", 0x10480, 0x104AF },
	{ "ottomansiyaqnumbers", 0x1ED00, 0x1ED4F },
	{ "pahawhhmong", 0x16B00, 0x16B8F },
	{ "palmyrene", 0x10860, 0x1087F },
	{ "paucinhau", 0x11AC0, 0x11AFF },
	{ "phagspa", 0xA840, 0xA87F },
	{ "phaistosdisc", 0x101D0, 0x101FF },
	{ "phoenician", 0x10900, 0x1091F },
	{ "phoneticextensions", 0x1D00, 0x1D7F },
	{ "phoneticextensionssupplement", 0x1D80, 0x1DBF },
	{ "playingcards", 0x1F0A0, 0x1F0FF },
	{ "privateusearea", 0xE000, 0xF8FF },
	{ "psalterpahlavi", 0x10B80, 0x10BAF },
	{ "rejang", 0xA930, 0xA95F },
	{ "ruminumeralsymbols", 0x10E60, 0x10E7F },
	{ "runic", 0x16A0, 0x16FF },
	{ "samaritan", 0x800, 0x83F },
	{ "saurashtra", 0xA880, 0xA8DF },
	{ "sharada", 0x11180, 0x111DF },
	{ "shavian", 0x10450, 0x1047F },
	{ "shorthandformatcontrols", 0x1BCA0, 0x1BCAF },
	{ "siddham", 0x11580, 0x115FF },
	{ "sinhala", 0xD80, 0xDFF },
	{ "sinhalaarchaicnumbers", 0x111E0, 0x111FF },
	{ "smallformvariants", 0xFE50, 0xFE6F },
	{ "smallkanaextension", 0x1B130, 0x1B16F },
	{ "sogdian", 0x10F30, 0x10F6F },
	{ "sorasompeng", 0x110D0, 0x110FF },
	{ "soyombo", 0x11A50, 0x11AAF },
	{ "spacingmodifierletters", 0x2B0, 0x2FF },
	{ "specials", 0xFFF0, 0xFFFF },
	{ "sundanese", 0x1B80, 0x1BBF },
	{ "sundanesesupplement", 0x1CC0, 0x1CCF },
	{ "superscriptsandsubscripts", 0x2070, 0x209F },
	{ "supplementalarrowsa", 0x27F0, 0x27FF },
	{ "supplementalarrowsb", 0x2900, 0x297F },
	{ "supplementalarrowsc", 0x1F800, 0x1F8FF },
	{ "supplementalmathematicaloperators", 0x2A00, 0x2AFF },
	{ "supplementalpunctuation", 0x2E00, 0x2E7F },
	{ "supplementalsymbolsandpictographs", 0x1F900, 0x1F9FF },
	{ "supplementaryprivateuseareaa", 0xF0000, 0xFFFFF },
	{ "supplementaryprivateuseareab", 0x100000, 0x10FFFF },
	{ "suttonsignwriting", 0x1D800, 0x1DAAF },
	{ "sylotinagri", 0xA800, 0xA82F },
	{ "symbolsandpictographsextendeda", 0x1FA70, 0x1FAFF },
	{ "symbolsforlegacycomputing", 0x1FB00, 0x1FBFF },
	{ "syriac", 0x700, 0x74F },
	{ "syriacsupplement", 0x860, 0x86F },
	{ "tagalog", 0x1700, 0x171F },
	{ "tagbanwa", 0x1760, 0x177F },
	{ "tags", 0xE0000, 0xE007F },
	{ "taile", 0x1950, 0x197F },
	{ "taitham", 0x1A20, 0x1AAF },
	{ "taiviet", 0xAA80, 0xAADF },
	{ "taixuanjingsymbols", 0x1D300, 0x1D35F },
	{ "takri", 0x11680, 0x116CF },
	{ "tamil", 0xB80, 0xBFF },
	{ "tamilsupplement", 0x11FC0, 0x11FFF },
	{ "tangsa", 0x16A70, 0x16ACF },
	{ "tangut", 0x17000, 0x187FF },
	{ "tangutcomponents", 0x18800, 0x18AFF },
	{ "tangutsupplement", 0x18D00, 0x18D7F },
	{ "telugu", 0xC00, 0xC7F },
	{ "thaana", 0x780, 0x7BF },
	{ "thai", 0xE00, 0xE7F },
	{ "tibetan", 0xF00, 0xFFF },
	{ "tifinagh", 0x2D30, 0x2D7F },
	{ "tirhuta", 0x11480, 0x114DF },
	{ "toto", 0x1E290, 0x1E2BF },
	{ "transportandmapsymbols", 0x1F680, 0x1F6FF },
	{ "ugaritic", 0x10380, 0x1039F },
	{ "unifiedcanadianaboriginalsyllabics", 0x1400, 0x167F },
	{ "unifiedcanadianaboriginalsyllabicsextended", 0x18B0, 0x18FF },
	{ "unifiedcanadianaboriginalsyllabicsextendeda", 0x11AB0, 0x11ABF },
	{ "vai", 0xA500, 0xA63F },
	{ "variationselectors", 0xFE00, 0xFE0F },
	{ "variationselectorssupplement", 0xE0100, 0xE01EF },
	{ "vedicextensions", 0x1CD0, 0x1CFF },
	{ "verticalforms", 0xFE10, 0xFE1F },
	{ "vithkuqi", 0x10570, 0x105BF },
	{ "wancho", 0x1E2C0, 0x1E2FF },
	{ "warangciti", 0x118A0, 0x118FF },
	{ "yezidi", 0x10E80, 0x10EBF },
	{ "yijinghexagramsymbols", 0x4DC0, 0x4DFF },
	{ "yiradicals", 0xA490, 0xA4CF },
	{ "yisyllables", 0xA000, 0xA48F },
	{ "zanabazarsquare", 0x11A00, 0x11A4F },
	{ "znamennymusicalnotation", 0x1CF00, 0x1CFCF },
};

/* Append one range of a block set as class items, without the surrogates,
 * which no UTF-8 subject can hold and PCRE2's UTF mode refuses to name. */
static void MbReBlockRange(SyBlob *pOut,unsigned int iA,unsigned int iB)
{
	char zBuf[48];
	int nBuf;
	if( iA <= 0xDFFF && iB >= 0xD800 ){
		if( iA < 0xD800 ){
			MbReBlockRange(pOut,iA,0xD7FF);
		}
		if( iB > 0xDFFF ){
			MbReBlockRange(pOut,0xE000,iB);
		}
		return;
	}
	nBuf = SyBufferFormat(zBuf,sizeof(zBuf),"\\x{%X}-\\x{%X}",iA,iB);
	SyBlobAppend(pOut,zBuf,(sxu32)nBuf);
}
/* The code point ranges of one block (or, for `noblock`, of every code point
 * no block holds), complemented when bNeg, as class items. Answers 0 for a
 * name that is no block. */
static int MbReBlockItems(const char *zKey,int bNeg,SyBlob *pOut)
{
	unsigned int aFirst[SX_ARRAYSIZE(aMbReBlock) + 1],aLast[SX_ARRAYSIZE(aMbReBlock) + 1];
	sxu32 i,n = 0;
	unsigned int iNext = 0;
	if( strcmp(zKey,"noblock") == 0 ){
		/* every block, in code point order: no_block is what lies between */
		for( i = 0 ; i < SX_ARRAYSIZE(aMbReBlock) ; ++i ){
			sxu32 j = n;
			while( j > 0 && aFirst[j - 1] > aMbReBlock[i].iFirst ){
				aFirst[j] = aFirst[j - 1];
				aLast[j] = aLast[j - 1];
				j--;
			}
			aFirst[j] = aMbReBlock[i].iFirst;
			aLast[j] = aMbReBlock[i].iLast;
			n++;
		}
		bNeg = !bNeg;
	}else{
		sxu32 lo = 0,hi = SX_ARRAYSIZE(aMbReBlock);
		while( lo < hi ){
			sxu32 mid = (lo + hi) / 2;
			int c = strcmp(aMbReBlock[mid].zName,zKey);
			if( c == 0 ){
				aFirst[0] = aMbReBlock[mid].iFirst;
				aLast[0] = aMbReBlock[mid].iLast;
				n = 1;
				break;
			}
			if( c < 0 ){
				lo = mid + 1;
			}else{
				hi = mid;
			}
		}
		if( n == 0 ){
			return 0;
		}
	}
	for( i = 0 ; i < n ; ++i ){
		if( !bNeg ){
			MbReBlockRange(pOut,aFirst[i],aLast[i]);
		}else{
			if( aFirst[i] > iNext ){
				MbReBlockRange(pOut,iNext,aFirst[i] - 1);
			}
			iNext = aLast[i] + 1;
		}
	}
	if( bNeg && iNext <= 0x10FFFF ){
		MbReBlockRange(pOut,iNext,0x10FFFF);
	}
	return 1;
}

static int MbReHexDigit(char c)
{
	return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}
/* One character's bytes out as the private code point it is shown as */
static void MbReMb2PutCode(int iLead,const unsigned char *b,sxu32 n,SyBlob *pOut)
{
	char zBuf[32];
	sxu32 k;
	sxu32 cp = MbReMb2Code(iLead,b,n,&k);
	int nBuf;
	if( cp < 0x80 ){
		nBuf = SyBufferFormat(zBuf,sizeof(zBuf),"\\x%02x",(int)cp);
	}else{
		nBuf = SyBufferFormat(zBuf,sizeof(zBuf),"\\x{%x}",(unsigned int)cp);
	}
	SyBlobAppend(pOut,zBuf,(sxu32)nBuf);
}
#define MBRE_HEX_INVALID  1   /* "invalid code point value" */
#define MBRE_HEX_SHORT    2   /* "too short multibyte code string" */
/*
 * A hex escape in an MB2 pattern names a CODE VALUE, not a code point: \x{a4a2}
 * is the EUC-JP character whose bytes are A4 A2, and a run of byte escapes
 * \xa4\xa2 spells the same character byte by byte. Each becomes the private
 * code point; a value that is no character is php's "invalid code point
 * value", a byte run ending inside a character its "too short multibyte code
 * string". Answers how many pattern bytes were read, 0 for no hex escape at
 * z[0], and parks a refusal in *piErr.
 */
static sxu32 MbReMb2Hex(int iLead,const char *z,sxu32 n,SyBlob *pOut,int *piErr)
{
	unsigned char aRun[64];
	sxu32 i = 0,nRun = 0,k,j;
	if( n < 3 || z[0] != '\\' || z[1] != 'x' ){
		return 0;
	}
	if( z[2] == '{' ){
		sxu32 v = 0;
		int nDig = 0,d;
		unsigned char b[4];
		for( i = 3 ; i < n && (d = MbReHexDigit(z[i])) >= 0 ; ++i ){
			if( v > 0x0FFFFFFF ){
				v = 0xFFFFFFFF;
			}else{
				v = v << 4 | (sxu32)d;
			}
			nDig++;
		}
		if( nDig == 0 || i >= n || z[i] != '}' ){
			return 0;   /* not this shape: PCRE2 says what it is */
		}
		i++;
		if( v < 0x80 ){
			SyBlobAppend(pOut,z,i);
			return i;
		}
		k = v < 0x100 ? 1 : v < 0x10000 ? 2 : v < 0x1000000 ? 3 : 4;
		for( j = 0 ; j < k ; ++j ){
			b[j] = (unsigned char)(v >> (8 * (k - 1 - j)));
		}
		if( v == 0xFFFFFFFF || MbReMb2Len(iLead,b[0]) != k || !MbReMb2Valid(iLead,b,k) ){
			*piErr = MBRE_HEX_INVALID;
			return i;
		}
		MbReMb2PutCode(iLead,b,k,pOut);
		return i;
	}
	/* a run of \xHH: its bytes, then its characters */
	while( i + 2 < n && z[i] == '\\' && z[i + 1] == 'x' && MbReHexDigit(z[i + 2]) >= 0 && nRun < sizeof(aRun) ){
		int d = MbReHexDigit(z[i + 2]),d2 = i + 3 < n ? MbReHexDigit(z[i + 3]) : -1;
		if( d2 >= 0 ){
			aRun[nRun++] = (unsigned char)(d << 4 | d2);
			i += 4;
		}else{
			aRun[nRun++] = (unsigned char)d;
			i += 3;
		}
	}
	if( nRun == 0 ){
		return 0;
	}
	for( j = 0 ; j < nRun ; j += k ){
		k = MbReMb2Len(iLead,aRun[j]);
		if( j + k > nRun ){
			*piErr = MBRE_HEX_SHORT;
			return i;
		}
		if( !MbReMb2Valid(iLead,&aRun[j],k) ){
			*piErr = MBRE_HEX_INVALID;
			return i;
		}
		MbReMb2PutCode(iLead,&aRun[j],k,pOut);
	}
	return i;
}
/* A hex escape under a row that is not MB2. A single-byte row's (and
 * ASCII's) code values are its bytes: \x{v} above 0xFF is "invalid code
 * point value", a byte is shown as the character it decodes to. Under UTF-8 a
 * run of byte escapes spells UTF-8, one character "too short" when cut off,
 * "invalid" when it is none. The UTF-16/32 rows' escapes are left to PCRE2. */
static sxu32 MbReHexOther(const mbre_row *pRow,int iDecode,const char *z,sxu32 n,SyBlob *pOut,int *piErr)
{
	char zBuf[32];
	unsigned char aRun[64];
	sxu32 i,nRun = 0,j,k,cp;
	int d,d2,nBuf;
	if( n < 3 || z[0] != '\\' || z[1] != 'x' || (pRow->iKind == MBRE_UNI && pRow->iLead != MBRE_SB) ){
		return 0;
	}
	if( z[2] == '{' ){
		sxu32 v = 0;
		int nDig = 0;
		if( pRow->iKind == MBRE_UTF8 ){
			return 0;
		}
		for( i = 3 ; i < n && (d = MbReHexDigit(z[i])) >= 0 ; ++i ){
			v = v > 0x0FFFFFFF ? 0xFFFFFFFF : (v << 4 | (sxu32)d);
			nDig++;
		}
		if( nDig == 0 || i >= n || z[i] != '}' ){
			return 0;
		}
		i++;
		if( v > 0xFF ){
			*piErr = MBRE_HEX_INVALID;
			return i;
		}
		aRun[nRun++] = (unsigned char)v;
	}else{
		for( i = 0 ; i + 2 < n && z[i] == '\\' && z[i + 1] == 'x' && (d = MbReHexDigit(z[i + 2])) >= 0 && nRun < sizeof(aRun) ; ){
			d2 = i + 3 < n ? MbReHexDigit(z[i + 3]) : -1;
			aRun[nRun++] = (unsigned char)(d2 >= 0 ? (d << 4 | d2) : d);
			i += d2 >= 0 ? 4 : 3;
		}
	}
	for( j = 0 ; j < nRun ; j += k ){
		k = 1;
		cp = aRun[j];
		if( cp >= 0x80 ){
			if( pRow->iKind == MBRE_UTF8 ){
				sxu32 m = cp >= 0xC2 && cp <= 0xDF ? 2 : cp >= 0xE0 && cp <= 0xEF ? 3 : cp >= 0xF0 && cp <= 0xF4 ? 4 : 0;
				if( m == 0 ){
					*piErr = MBRE_HEX_INVALID;
					return i;
				}
				if( j + m > nRun ){
					*piErr = MBRE_HEX_SHORT;
					return i;
				}
				cp = MbReUtf8Code(&aRun[j],m,&k);
				if( k != m ){
					*piErr = MBRE_HEX_INVALID;
					return i;
				}
			}else if( pRow->iKind == MBRE_UNI ){
				cp = MbReRowCode(pRow,iDecode,(const char *)&aRun[j],1,&k);
			}
		}
		if( cp < 0x80 || pRow->iKind == MBRE_BYTE ){
			nBuf = SyBufferFormat(zBuf,sizeof(zBuf),"\\x%02x",(int)cp);
		}else{
			nBuf = SyBufferFormat(zBuf,sizeof(zBuf),"\\x{%x}",(unsigned int)cp);
		}
		SyBlobAppend(pOut,zBuf,(sxu32)nBuf);
	}
	return i;
}
#define MBRE_ERR_REPEAT   3   /* "target of repeat operator is invalid" */
#define MBRE_ERR_TOOBIG   4   /* "too big number for repeat range" (past 100000) */
/* Bytes of one escape sequence at z[0] == '\\' (Oniguruma's ruby syntax) */
static sxu32 MbReEscapeLen(const char *z,sxu32 n)
{
	sxu32 i = 2;
	char d;
	if( n < 2 ){
		return n;
	}
	d = z[1];
	if( (unsigned char)d >= 0x80 ){
		while( i < n && ((unsigned char)z[i] & 0xC0) == 0x80 ){ i++; }
		return i;
	}
	switch( d ){
	case 'x':
		if( i < n && z[i] == '{' ){
			while( i < n && z[i] != '}' ){ i++; }
			return i < n ? i + 1 : n;
		}
		while( i < n && i < 4 && MbReHexDigit(z[i]) >= 0 ){ i++; }
		return i;
	case 'u':
		while( i < n && i < 6 && MbReHexDigit(z[i]) >= 0 ){ i++; }
		return i;
	case 'p': case 'P': case 'o':
		if( i < n && z[i] == '{' ){
			while( i < n && z[i] != '}' ){ i++; }
			return i < n ? i + 1 : n;
		}
		return i < n ? i + 1 : n;
	case 'k': case 'g':
		if( i < n && (z[i] == '<' || z[i] == '\'') ){
			char e = z[i] == '<' ? '>' : '\'';
			while( ++i < n && z[i] != e ){}
			return i < n ? i + 1 : n;
		}
		return i;
	case 'c':
		return i < n ? i + 1 : n;
	case 'C': case 'M':
		return i + 2 <= n && z[i] == '-' ? i + 2 : i;
	default:
		if( d >= '0' && d <= '9' ){
			while( i < n && z[i] >= '0' && z[i] <= '9' ){ i++; }
		}
		return i;
	}
}
#define MBRE_ERR_CONTROL  5   /* "end pattern at control" */
#define MBRE_ERR_META     6   /* "end pattern at meta" */
#define MBRE_ERR_GROUPOPT 7   /* "undefined group option" */
#define MBRE_ERR_NOTARGET 8   /* "target of repeat operator is not specified" */
#define MBRE_ERR_ENDGROUP 9   /* "end pattern in group" */
#define MBRE_ERR_ENDPAREN 10  /* "end pattern with unmatched parenthesis" */
#define MBRE_ERR_PREMATURE 11 /* "premature end of char-class" */
#define MBRE_ERR_EMPTYCLASS 12 /* "empty char-class" */
#define MBRE_ERR_RANGEEND 13  /* "char-class value at end of range" */
#define MBRE_ERR_EMPTYRANGE 14 /* "empty range in char class" */
#define MBRE_ERR_UNMATCHEDRANGE 15 /* "unmatched range specifier in char-class" */
/* Oniguruma's POSIX property names, as \p{...} takes them (case, spaces,
 * underscores and hyphens ignored): what each is under a Unicode row (the
 * set's body, and its negation inside a class when that is not just the
 * body negated), and its POSIX bracket for the rows without UCP. */
static const struct {
	const char *zName;
	const char *zUni;      /* class body under a UCP row */
	const char *zUniNeg;   /* negated, inside a class (0: no such spelling) */
	const char *zPosix;    /* the bracket name for the other rows */
} aMbReProp[] = {
	{ "alnum",   "\\p{Alphabetic}\\p{Nd}", "[:^alnum:]", "alnum" },
	{ "alpha",   "\\p{Alphabetic}",        "\\P{Alphabetic}", "alpha" },
	{ "blank",   "\\p{Zs}\\t",             "[:^blank:]", "blank" },
	{ "cntrl",   "\\p{Cc}",                "\\P{Cc}", "cntrl" },
	{ "digit",   "\\p{Nd}",                "\\P{Nd}", "digit" },
	{ "graph",   "[:graph:]",              "[:^graph:]", "graph" },
	{ "lower",   "\\p{Lowercase}",         "\\P{Lowercase}", "lower" },
	{ "print",   "[:print:]",              "[:^print:]", "print" },
	{ "punct",   "\\p{P}",                 "\\P{P}", "punct" },
	{ "space",   "\\p{White_Space}",       "\\P{White_Space}", "space" },
	{ "upper",   "\\p{Uppercase}",         "\\P{Uppercase}", "upper" },
	{ "xdigit",  "0-9A-Fa-f",              "[:^xdigit:]", "xdigit" },
	{ "word",    "\\p{Alphabetic}\\p{M}\\p{Nd}\\p{Pc}", "\\W", "word" },
	{ "ascii",   "\\x00-\\x7F",            "[:^ascii:]", "ascii" },
	{ "assigned","\\P{Cn}",                "\\p{Cn}", 0 },
};
/*
 * Oniguruma's classes over Unicode (the UTF-8 and UTF-16/32 rows; a single-byte
 * row's are tables of their own), derived against php over every
 * code point: \w and \p{Word} are Alphabetic, Mark, Nd and Pc plus the Latin-1
 * superscripts and fractions ²³¹¼½¾ -- outside brackets only: inside them,
 * as in [[:word:]], they lack those six, \W and \P{Word} too --, alpha upper
 * lower and space are the Alphabetic Uppercase Lowercase and White_Space
 * properties, alnum is Alphabetic and Nd, punct P and S (\p{Punct} P alone),
 * cntrl Cc, graph everything but White_Space Cc Cn and Cs, print graph and Zs.
 * PCRE2's own \w, \s and POSIX classes are other sets (its \s takes U+180E,
 * its \w every number), so they are spelled out. Each class has its body for
 * inside brackets, or none when it is no union of properties (a negated
 * union, a positive "all but"), and its expression for outside them.
 */
#define MBRE_UCP_WB "\\p{Alphabetic}\\p{M}\\p{Nd}\\p{Pc}"
#define MBRE_UCP_W  MBRE_UCP_WB "\\x{b2}\\x{b3}\\x{b9}\\x{bc}-\\x{be}"
#define MBRE_UCP_G  "\\p{White_Space}\\p{Cc}\\p{Cn}\\p{Cs}"
#define MBRE_UCP_PR "\\p{Zl}\\p{Zp}\\x{9}-\\x{d}\\x{85}\\p{Cc}\\p{Cn}\\p{Cs}"
#define MBRE_ALT '\x01'   /* (an item's text that is an alternative, not a body) */
typedef struct mbre_ucp mbre_ucp;
struct mbre_ucp {
	const char *zName;
	const char *zPos,*zPosX;   /* inside brackets (0: none), outside */
	const char *zNeg,*zNegX;
};
static const mbre_ucp aMbReUcp[] = {
	{ "alpha",  "\\p{Alphabetic}", "\\p{Alphabetic}", "\\P{Alphabetic}", "\\P{Alphabetic}" },
	{ "upper",  "\\p{Uppercase}", "\\p{Uppercase}", "\\P{Uppercase}", "\\P{Uppercase}" },
	{ "lower",  "\\p{Lowercase}", "\\p{Lowercase}", "\\P{Lowercase}", "\\P{Lowercase}" },
	{ "digit",  "\\p{Nd}", "\\p{Nd}", "\\P{Nd}", "\\P{Nd}" },
	{ "space",  "\\p{White_Space}", "\\p{White_Space}", "\\P{White_Space}", "\\P{White_Space}" },
	{ "cntrl",  "\\p{Cc}", "\\p{Cc}", "\\P{Cc}", "\\P{Cc}" },
	{ "xdigit", "0-9A-Fa-f", "[0-9A-Fa-f]", "[:^xdigit:]", "[^0-9A-Fa-f]" },
	{ "ascii",  "\\x00-\\x7F", "[\\x00-\\x7F]", "\\x{80}-\\x{10FFFF}", "[\\x{80}-\\x{10FFFF}]" },
	{ "alnum",  "\\p{Alphabetic}\\p{Nd}", "[\\p{Alphabetic}\\p{Nd}]", 0, "[^\\p{Alphabetic}\\p{Nd}]" },
	{ "blank",  "\\p{Zs}\\t", "[\\p{Zs}\\t]", 0, "[^\\p{Zs}\\t]" },
	{ "punct",  "\\p{P}\\p{S}", "[\\p{P}\\p{S}]", 0, "[^\\p{P}\\p{S}]" },
	{ "word",   MBRE_UCP_WB, "[" MBRE_UCP_WB "]", 0, "[^" MBRE_UCP_WB "]" },
	{ "graph",  0, "[^" MBRE_UCP_G "]", MBRE_UCP_G, "[" MBRE_UCP_G "]" },
	{ "print",  0, "[^" MBRE_UCP_PR "]", MBRE_UCP_PR, "[" MBRE_UCP_PR "]" },
	{ "w",      MBRE_UCP_W, "[" MBRE_UCP_W "]", 0, "[^" MBRE_UCP_W "]" },
	{ "ppunct", "\\p{P}", "\\p{P}", "\\P{P}", "\\P{P}" },
	{ "assigned","\\P{Cn}", "\\P{Cn}", "\\p{Cn}", "\\p{Cn}" },
};
static const mbre_ucp * MbReUcpFind(const char *zName,sxu32 nName)
{
	sxu32 i;
	for( i = 0 ; i < SX_ARRAYSIZE(aMbReUcp) ; ++i ){
		if( SyStrlen(aMbReUcp[i].zName) == nName && SyMemcmp(aMbReUcp[i].zName,zName,nName) == 0 ){
			return &aMbReUcp[i];
		}
	}
	return 0;
}
/* A class written out: its body inside brackets when it has one, else its
 * expression marked as an alternative; its expression outside brackets */
static void MbReUcpEmit(const mbre_ucp *pU,int bNeg,int bClass,SyBlob *pOut)
{
	const char *zBody = bNeg ? pU->zNeg : pU->zPos;
	const char *zExpr = bNeg ? pU->zNegX : pU->zPosX;
	if( bClass && zBody ){
		SyBlobAppend(pOut,zBody,(sxu32)SyStrlen(zBody));
		return;
	}
	if( bClass ){
		char c = MBRE_ALT;
		SyBlobAppend(pOut,&c,1);
	}
	SyBlobAppend(pOut,zExpr,(sxu32)SyStrlen(zExpr));
}
/* \C-x and \M-x: a control (x & 0x9F, `?` is DEL) or meta (x | 0x80)
 * character, nestable (\M-\C-a); \C alone or with nothing after the dash is
 * "end pattern at control", \M likewise "at meta". Answers the bytes read. */
static sxu32 MbReCtrlMeta(const char *z,sxu32 n,sxu32 *pCode,int *piErr)
{
	int bMeta = z[1] == 'M';
	sxu32 v;
	if( n < 4 || z[2] != '-' ){
		*piErr = bMeta ? MBRE_ERR_META : MBRE_ERR_CONTROL;
		return n < 3 ? n : 3;
	}
	if( z[3] == '\\' && n >= 5 && (z[4] == 'C' || z[4] == 'M') ){
		sxu32 k = MbReCtrlMeta(&z[3],n - 3,&v,piErr);
		if( *piErr ){
			return 3 + k;
		}
		*pCode = bMeta ? (v | 0x80) : (v & 0x9F);
		return 3 + k;
	}
	v = (unsigned char)z[3];
	if( bMeta ){
		*pCode = v | 0x80;
	}else{
		*pCode = v == '?' ? 0x7F : (v & 0x9F);
	}
	return 4;
}
/*
 * One escape at z[0] == '\\', as Oniguruma's ruby syntax reads it, written in
 * PCRE2's terms (bClass: inside a bracket class). Ruby syntax knows fewer
 * letters than PCRE2: any other letter escaped is the letter (`\N` is `N`,
 * `\pL` is `pL`, `\o{` is `o{`). Of the ones both know, `\h` is a hex digit
 * there, `\v` the one VT character, `\p{...}` also takes the POSIX names, and
 * `\C-x`/`\M-x` are characters. Answers the bytes read; a refusal lands in
 * *piErr.
 */
static void MbRePosixItem(const mbre_row *pRow,const char *zItem,sxu32 nItem,SyBlob *pOut);
static sxu32 MbReEscape(const mbre_row *pRow,int iDecode,const char *z,sxu32 n,SyBlob *pOut,int bClass,int *piErr)
{
	static const char zKnown[] = "wWsSdDhHbBAzZGKRXyYpPkgxuCMceafvtnr";
	int bMb2 = pRow->iKind == MBRE_MB2;
	/* Oniguruma's Unicode classes are the Unicode encodings' (a single-byte
	 * one has tables of its own, which PCRE2's UCP classes stand in for) */
	int bUni = pRow->iKind == MBRE_UTF8 || (pRow->iKind == MBRE_UNI && pRow->iLead != MBRE_SB);
	const char *zRep = 0;
	char zBuf[64];
	char d = z[1];
	sxu32 k;
	if( d == 'u' && n > 2 && !(n >= 6 && MbReHexDigit(z[2]) >= 0 && MbReHexDigit(z[3]) >= 0
			&& MbReHexDigit(z[4]) >= 0 && MbReHexDigit(z[5]) >= 0) ){
		/* \u takes exactly four hex digits (a \u ending the pattern is a u) */
		*piErr = MBRE_HEX_INVALID;
		return 2;
	}
	if( d == 'x' || (d == 'u' && n >= 6) ){
		const char *zHex = z;
		sxu32 nHex = n,nRead;
		if( d == 'u' ){
			/* \uHHHH is \x{HHHH} */
			SyBufferFormat(zBuf,sizeof(zBuf),"\\x{%.4s}",&z[2]);
			zHex = zBuf;
			nHex = 9;
		}
		nRead = bMb2 ? MbReMb2Hex(pRow->iLead,zHex,nHex,pOut,piErr)
			: MbReHexOther(pRow,iDecode,zHex,nHex,pOut,piErr);
		if( *piErr || nRead > 0 ){
			return d == 'u' ? 6 : nRead;
		}
		if( nHex > 3 && zHex[2] == '{' && !bMb2 ){
			/* a code point past Unicode: UTF-8 takes up to 0x13FFFF and
			 * matches nothing with it, the rest is no code point */
			sxu32 v = 0,i;
			for( i = 3 ; i < nHex && MbReHexDigit(zHex[i]) >= 0 ; ++i ){
				v = v > 0x0FFFFFFF ? 0xFFFFFFFF : (v << 4 | (sxu32)MbReHexDigit(zHex[i]));
			}
			if( i > 3 && i < nHex && zHex[i] == '}' && v > 0x10FFFF ){
				if( pRow->iKind == MBRE_UTF8 && v <= 0x13FFFF ){
					if( !bClass ){
						SyBlobAppend(pOut,"(?!)",4);
					}
				}else{
					*piErr = MBRE_HEX_INVALID;
				}
				return d == 'u' ? 6 : i + 1;
			}
		}
		k = MbReEscapeLen(zHex,nHex);
		SyBlobAppend(pOut,zHex,k);
		return d == 'u' ? 6 : k;
	}
	if( d == 'C' || d == 'M' ){
		sxu32 v = 0,nRead = MbReCtrlMeta(z,n,&v,piErr);
		if( !*piErr ){
			int nBuf = SyBufferFormat(zBuf,sizeof(zBuf),"\\x{%x}",(unsigned int)v);
			if( (bMb2 ? MbReMb2Hex(pRow->iLead,zBuf,(sxu32)nBuf,pOut,piErr)
					: MbReHexOther(pRow,iDecode,zBuf,(sxu32)nBuf,pOut,piErr)) == 0 && !*piErr ){
				SyBlobAppend(pOut,zBuf,(sxu32)nBuf);
			}
		}
		return nRead;
	}
	if( (d == 'p' || d == 'P') && n > 2 && z[2] == '{' ){
		char zName[64];   /* (a block's name runs past 32: In_Combining_Diacritical_Marks_for_Symbols) */
		sxu32 i,nName = 0,e;
		int bNeg = d == 'P';
		for( e = 3 ; e < n && z[e] != '}' ; ++e ){}
		if( e < n ){
			for( i = 3 ; i < e ; ++i ){
				char c = z[i];
				if( i == 3 && c == '^' ){ bNeg = !bNeg; continue; }
				if( c == ' ' || c == '_' || c == '-' ){ continue; }
				if( nName + 1 < sizeof(zName) ){ zName[nName++] = (char)(c >= 'A' && c <= 'Z' ? c + 32 : c); }
			}
			zName[nName] = 0;
			for( i = 0 ; i < SX_ARRAYSIZE(aMbReProp) ; ++i ){
				if( SyStrlen(aMbReProp[i].zName) == nName && SyMemcmp(aMbReProp[i].zName,zName,nName) == 0 ){
					break;
				}
			}
			if( i < SX_ARRAYSIZE(aMbReProp) && (bUni || (pRow->iKind == MBRE_UNI && aMbReProp[i].zPosix == 0)) ){
				const char *zU = strcmp(zName,"word") == 0 ? (bClass ? "word" : "w") : strcmp(zName,"punct") == 0 ? "ppunct" : zName;
				MbReUcpEmit(MbReUcpFind(zU,(sxu32)SyStrlen(zU)),bNeg,bClass,pOut);
				return e + 1;
			}
			if( i == SX_ARRAYSIZE(aMbReProp) && bUni && nName > 2 && zName[0] == 'i' && zName[1] == 'n' ){
				/* \p{In_Block}: a Unicode block by name, which PCRE2 has none of */
				SyBlob sItems;
				SyBlobInit(&sItems,pOut->pAllocator);
				if( MbReBlockItems(&zName[2],bClass ? bNeg : 0,&sItems) ){
					if( !bClass ){
						SyBlobAppend(pOut,bNeg ? "[^" : "[",bNeg ? 2 : 1);
					}
					SyBlobAppend(pOut,SyBlobData(&sItems),SyBlobLength(&sItems));
					if( !bClass ){
						SyBlobAppend(pOut,"]",1);
					}
					SyBlobRelease(&sItems);
					return e + 1;
				}
				SyBlobRelease(&sItems);
			}
			if( i < SX_ARRAYSIZE(aMbReProp) && aMbReProp[i].zPosix ){
				int nBuf;
				{
					const char *zWide = bMb2 && (i == 5 || i == 7 || i == 12) ? MBRE_MB_WIDE : "";
					if( bClass ){
						char zItem[24];
						int nItem = SyBufferFormat(zItem,sizeof(zItem),"[:%s%s:]",bNeg ? "^" : "",aMbReProp[i].zPosix);
						SXUNUSED(zWide);
						MbRePosixItem(pRow,zItem,(sxu32)nItem,pOut);
						return e + 1;
					}else{
						nBuf = SyBufferFormat(zBuf,sizeof(zBuf),"[%s[:%s:]%s]",bNeg ? "^" : "",aMbReProp[i].zPosix,zWide);
					}
				}
				SyBlobAppend(pOut,zBuf,(sxu32)nBuf);
				return e + 1;
			}
		}
		k = MbReEscapeLen(z,n);
		SyBlobAppend(pOut,z,k);
		return k;
	}
	if( bMb2 ){
		if( !bClass ){
			switch( d ){
			case 'w': zRep = MBRE_MB_W; break;
			case 'W': zRep = "[^\\w" MBRE_MB_WIDE "]"; break;
			case 'b': zRep = "(?:(?<=" MBRE_MB_W ")(?!" MBRE_MB_W ")|(?<!" MBRE_MB_W ")(?=" MBRE_MB_W "))"; break;
			case 'B': zRep = "(?:(?<=" MBRE_MB_W ")(?=" MBRE_MB_W ")|(?<!" MBRE_MB_W ")(?!" MBRE_MB_W "))"; break;
			default: break;
			}
		}else if( d == 'w' ){
			zRep = "\\w" MBRE_MB_WIDE;
		}else if( d == 'W' ){
			/* what is neither an ASCII word character nor multibyte */
			zRep = "\\x00-/:-@\\[-^`{-\\x{1FFFF}";
		}
	}
	if( bUni && (d == 'w' || d == 'W' || d == 's' || d == 'S') ){
		/* (inside brackets \w is [[:word:]], without the superscripts) */
		const char *zU = d == 's' || d == 'S' ? "space" : bClass ? "word" : "w";
		MbReUcpEmit(MbReUcpFind(zU,(sxu32)SyStrlen(zU)),d == 'W' || d == 'S',bClass,pOut);
		return 2;
	}
	if( bUni && !bClass && (d == 'b' || d == 'B') ){
		zRep = d == 'b' ? "(?:(?<=[" MBRE_UCP_W "])(?![" MBRE_UCP_W "])|(?<![" MBRE_UCP_W "])(?=[" MBRE_UCP_W "]))"
			: "(?:(?<=[" MBRE_UCP_W "])(?=[" MBRE_UCP_W "])|(?<![" MBRE_UCP_W "])(?![" MBRE_UCP_W "]))";
	}else if( d == 'h' ){
		zRep = bClass ? "0-9A-Fa-f" : "[0-9A-Fa-f]";
	}else if( d == 'H' ){
		zRep = pRow->iKind == MBRE_BYTE ? (bClass ? "\\x00-/:-@G-`g-\\xff" : "[^0-9A-Fa-f]")
			: (bClass ? "\\x00-/:-@G-`g-\\x{10FFFF}" : "[^0-9A-Fa-f]");
	}else if( d == 'v' ){
		zRep = "\\x0b";
	}
	if( zRep ){
		SyBlobAppend(pOut,zRep,(sxu32)SyStrlen(zRep));
		return 2;
	}
	if( d == 'k' && n > 3 && (z[2] == '<' || z[2] == '\'') && ((z[3] >= '0' && z[3] <= '9') || z[3] == '-') ){
		/* \k<n>, \k<-n>: a numbered back-reference, PCRE2's \g{n} */
		sxu32 e;
		char cEnd = z[2] == '<' ? '>' : '\'';
		for( e = 3 ; e < n && z[e] != cEnd ; ++e ){}
		if( e < n ){
			SyBlobAppend(pOut,"\\g{",3);
			SyBlobAppend(pOut,&z[3],e - 3);
			SyBlobAppend(pOut,"}",1);
			return e + 1;
		}
	}
	if( d == 'o' && n > 3 && z[2] == '{' ){
		/* \o{...} is octal; a bare \o is an o */
		sxu32 e;
		for( e = 3 ; e < n && z[e] >= '0' && z[e] <= '7' ; ++e ){}
		if( e > 3 && e < n && z[e] == '}' ){
			SyBlobAppend(pOut,z,e + 1);
			return e + 1;
		}
	}
	if( ((d >= 'a' && d <= 'z') || (d >= 'A' && d <= 'Z'))
		&& (strchr(zKnown,d) == 0 || (d == 'u' && n == 2) || ((d == 'k' || d == 'g') && !(n > 2 && (z[2] == '<' || z[2] == '\'')))
			|| ((d == 'p' || d == 'P') && !(n > 2 && z[2] == '{'))) ){
		/* a letter ruby syntax does not know: the letter itself */
		SyBlobAppend(pOut,&z[1],1);
		return 2;
	}
	k = MbReEscapeLen(z,n);
	SyBlobAppend(pOut,z,k);
	return k;
}
/*
 * A bracket class at z[i] == '[', as Oniguruma reads one: a union of items
 * that may hold NESTED classes (`[a-c[x-z]]`) and is cut by `&&` into sets
 * that intersect (`[a-z&&[^aeiou]]`, an empty side being the empty set),
 * the whole negated by a leading `^`. PCRE2 has neither, so such a class is
 * spelled as one character matched by alternatives and look-aheads; a plain
 * class is written as it is. Answers 1 with *pEnd past the class, or 0 when
 * the class never closes (the caller leaves that to PCRE2's refusal).
 */
#define MBRE_CLASS_SETS 16
/* One item's text into its set: a body joins the set's bracket, an expression
 * marked MBRE_ALT is one more alternative of the set */
static void MbReClassItem(SyBlob *pItem,SyBlob *pSimple,SyBlob *pAlt,int *pnAlt,int *pbComplex)
{
	const char *z = (const char *)SyBlobData(pItem);
	sxu32 n = SyBlobLength(pItem);
	if( n > 0 && z[0] == MBRE_ALT ){
		if( *pnAlt > 0 ){
			SyBlobAppend(pAlt,"|",1);
		}
		SyBlobAppend(pAlt,&z[1],n - 1);
		(*pnAlt)++;
		*pbComplex = 1;
	}else if( n > 0 ){
		SyBlobAppend(pSimple,z,n);
	}
}
/* A POSIX bracket item inside a class. Under an MB2 row PCRE2's classes are
 * ASCII ones, and in UTF mode without UCP a NEGATED one takes nothing past
 * 0xFF: Oniguruma's word, graph and print take every multibyte character, and
 * a negated item every character above ASCII its positive one lacks. */
static void MbRePosixItem(const mbre_row *pRow,const char *zItem,sxu32 nItem,SyBlob *pOut)
{
	int bMb2 = pRow->iKind == MBRE_MB2;
	if( pRow->iKind == MBRE_UTF8 || (pRow->iKind == MBRE_UNI && pRow->iLead != MBRE_SB) ){
		int bNeg = nItem > 3 && zItem[2] == '^';
		const mbre_ucp *pU = nItem > 4 ? MbReUcpFind(&zItem[2 + bNeg],nItem - 4 - bNeg) : 0;
		if( pU ){
			MbReUcpEmit(pU,bNeg,1,pOut);
			return;
		}
	}
	SyBlobAppend(pOut,zItem,nItem);
	if( !bMb2 ){
		return;
	}
	if( nItem > 3 && zItem[2] == '^' ){
		int bWide = (nItem == 10 && (SyMemcmp(zItem,"[:^graph:]",10) == 0 || SyMemcmp(zItem,"[:^print:]",10) == 0))
			|| (nItem == 9 && SyMemcmp(zItem,"[:^word:]",9) == 0);
		const char *zAdd = bWide ? "\\x{80}-\\x{1FFFF}" : "\\x{80}-\\x{10FFFF}";
		SyBlobAppend(pOut,zAdd,(sxu32)SyStrlen(zAdd));
	}else if( (nItem == 9 && (SyMemcmp(zItem,"[:graph:]",9) == 0 || SyMemcmp(zItem,"[:print:]",9) == 0))
		|| (nItem == 8 && SyMemcmp(zItem,"[:word:]",8) == 0) ){
		SyBlobAppend(pOut,MBRE_MB_WIDE,(sxu32)SyStrlen(MBRE_MB_WIDE));
	}
}
static int MbReClass(const mbre_row *pRow,int iDecode,const char *z,sxu32 n,sxu32 i,
	SyBlob *pOut,int *piErr,sxu32 *pEnd)
{
	SyBlob aSimple[MBRE_CLASS_SETS],aAlt[MBRE_CLASS_SETS];
	int aNalt[MBRE_CLASS_SETS];
	int nSet = 1,bNeg = 0,bFirst = 1,bComplex = 0,rc = 0,s1;
	/* the item before: 0 none, 1 one character (cPrev, or SXU32_HIGH when it
	 * is an escape), 2 a range, 3 a class escape or POSIX item, 4 a nested
	 * class; bDash: a `-` after one character, a range waiting for its end */
	int iPrev = 0,bDash = 0;
	sxu32 cPrev = 0;
	sxu32 k = i + 1,j;
	for( s1 = 0 ; s1 < MBRE_CLASS_SETS ; ++s1 ){
		SyBlobInit(&aSimple[s1],pOut->pAllocator);
		SyBlobInit(&aAlt[s1],pOut->pAllocator);
		aNalt[s1] = 0;
	}
	if( k < n && z[k] == '^' ){
		bNeg = 1;
		k++;
	}
	for(;;){
		SyBlob *pSimple = &aSimple[nSet - 1];
		char c;
		if( k >= n ){
			if( bComplex ){
				/* never closed, with a nested class or && in it: Oniguruma's
				 * refusal (a plain one is left to PCRE2's, mapped alike) */
				*piErr = MBRE_ERR_PREMATURE;
				rc = 1;
			}
			goto done;
		}
		c = z[k];
		if( c == ']' && !bFirst ){
			k++;
			break;
		}
		if( c == '&' && k + 1 < n && z[k + 1] == '&' ){
			if( nSet >= MBRE_CLASS_SETS ){
				goto done;
			}
			nSet++;
			bComplex = 1;
			bFirst = 0;
			iPrev = 0;
			bDash = 0;
			k += 2;
			continue;
		}
		if( c == '-' && !bFirst && k + 1 < n && z[k + 1] != ']' && !(z[k + 1] == '&' && k + 2 < n && z[k + 2] == '&') ){
			if( iPrev == 3 ){
				/* a class cannot open a range */
				*piErr = MBRE_ERR_UNMATCHEDRANGE;
				rc = 1;
				goto done;
			}
			if( iPrev == 1 && !bDash ){
				SyBlobAppend(pSimple,"-",1);
				bDash = 1;
				k++;
				continue;
			}
			/* after a range, or first: a hyphen */
		}
		bFirst = 0;
		if( c == '\\' && k + 1 < n ){
			int bClassEsc = strchr("hHwWdDsSpP",z[k + 1]) != 0
				&& !((z[k + 1] == 'p' || z[k + 1] == 'P') && !(k + 2 < n && z[k + 2] == '{'));
			if( bDash && bClassEsc ){
				/* a range up to a class escape */
				*piErr = MBRE_ERR_RANGEEND;
				rc = 1;
				goto done;
			}
			{
				SyBlob sItem;
				SyBlobInit(&sItem,pOut->pAllocator);
				k += MbReEscape(pRow,iDecode,&z[k],n - k,&sItem,1,piErr);
				MbReClassItem(&sItem,pSimple,&aAlt[nSet - 1],&aNalt[nSet - 1],&bComplex);
				SyBlobRelease(&sItem);
			}
			if( *piErr ){
				rc = 1;
				goto done;
			}
			if( bDash ){
				iPrev = 2;   /* (an escaped end: its order is PCRE2's to check) */
				bDash = 0;
			}else{
				iPrev = bClassEsc ? 3 : 1;
				cPrev = SXU32_HIGH;
			}
			continue;
		}
		if( c == '[' && k + 1 < n && z[k + 1] == ':' ){
			for( j = k + 2 ; j + 1 < n && !(z[j] == ':' && z[j + 1] == ']') ; ++j ){}
			if( j + 1 < n ){
				if( bDash ){
					*piErr = MBRE_ERR_RANGEEND;
					rc = 1;
					goto done;
				}
				{
					SyBlob sItem;
					SyBlobInit(&sItem,pOut->pAllocator);
					MbRePosixItem(pRow,&z[k],j + 2 - k,&sItem);
					MbReClassItem(&sItem,pSimple,&aAlt[nSet - 1],&aNalt[nSet - 1],&bComplex);
					SyBlobRelease(&sItem);
				}
				k = j + 2;
				iPrev = 3;
				continue;
			}
		}
		if( c == '[' ){
			iPrev = 4;   /* (a hyphen after it is a hyphen) */
			bDash = 0;
			/* a nested class: one more alternative of this set */
			SyBlob *pAlt = &aAlt[nSet - 1];
			if( aNalt[nSet - 1] > 0 ){
				SyBlobAppend(pAlt,"|",1);
			}
			if( !MbReClass(pRow,iDecode,z,n,k,pAlt,piErr,&k) ){
				/* a nested class that never closes: Oniguruma's refusal, an
				 * empty one when it is a bare `[]` ending the pattern */
				*piErr = (k + 2 == n && z[k + 1] == ']') ? MBRE_ERR_EMPTYCLASS : MBRE_ERR_PREMATURE;
				rc = 1;
				goto done;
			}
			if( *piErr ){
				rc = 1;
				goto done;
			}
			aNalt[nSet - 1]++;
			bComplex = 1;
			continue;
		}
		{
			/* one character; after `x-` it ends the range, which must not
			 * run backwards */
			sxu32 cLen,cp = MbReUtf8Code((const unsigned char *)&z[k],n - k,&cLen);
			if( bDash ){
				if( cPrev != SXU32_HIGH && cPrev > cp ){
					*piErr = MBRE_ERR_EMPTYRANGE;
					rc = 1;
					goto done;
				}
				iPrev = 2;
				bDash = 0;
			}else{
				iPrev = 1;
				cPrev = cp;
			}
			if( SyBlobLength(pSimple) == 0 && (c == '.' || c == '=' || c == ':') ){
				/* `[.`, `[=` and `[:` open POSIX items to PCRE2 */
				SyBlobAppend(pSimple,"\\",1);
			}
			SyBlobAppend(pSimple,&z[k],cLen);
			k += cLen;
		}
	}
	rc = 1;
	*pEnd = k;
	if( !bComplex ){
		SyBlobAppend(pOut,bNeg ? "[^" : "[",bNeg ? 2 : 1);
		SyBlobAppend(pOut,SyBlobData(&aSimple[0]),SyBlobLength(&aSimple[0]));
		SyBlobAppend(pOut,"]",1);
		goto done;
	}
	SyBlobAppend(pOut,bNeg ? "(?:(?!" : "(?:",bNeg ? 6 : 3);
	for( s1 = 0 ; s1 < nSet ; ++s1 ){
		int nPart = (SyBlobLength(&aSimple[s1]) > 0) + aNalt[s1];
		if( s1 + 1 < nSet ){
			SyBlobAppend(pOut,"(?=",3);
		}
		if( nPart == 0 ){
			SyBlobAppend(pOut,"(?!)",4);   /* an empty side: nothing */
		}else{
			SyBlobAppend(pOut,"(?:",3);
			if( SyBlobLength(&aSimple[s1]) > 0 ){
				SyBlobAppend(pOut,"[",1);
				SyBlobAppend(pOut,SyBlobData(&aSimple[s1]),SyBlobLength(&aSimple[s1]));
				SyBlobAppend(pOut,aNalt[s1] ? "]|" : "]",aNalt[s1] ? 2 : 1);
			}
			SyBlobAppend(pOut,SyBlobData(&aAlt[s1]),SyBlobLength(&aAlt[s1]));
			SyBlobAppend(pOut,")",1);
		}
		if( s1 + 1 < nSet ){
			SyBlobAppend(pOut,")",1);
		}
	}
	SyBlobAppend(pOut,bNeg ? ")[\\s\\S])" : ")",bNeg ? 8 : 1);
done:
	for( s1 = 0 ; s1 < MBRE_CLASS_SETS ; ++s1 ){
		SyBlobRelease(&aSimple[s1]);
		SyBlobRelease(&aAlt[s1]);
	}
	return rc;
}
/* Insert "(?:" at iAt of the output and close it at its end: an atom that is
 * repeated again is repeated as a whole */
static void MbReWrapAtom(SyBlob *pOut,sxu32 iAt)
{
	sxu32 n = SyBlobLength(pOut);
	char *z;
	SyBlobAppend(pOut,"(?:",3);
	z = (char *)SyBlobData(pOut);
	memmove(&z[iAt + 3],&z[iAt],n - iAt);
	SyMemcpy("(?:",&z[iAt],3);
	SyBlobAppend(pOut,")",1);
}
/*
 * A pattern, once it is code points, rewritten where Oniguruma reads it
 * otherwise than PCRE2 would: its hex escapes, for an MB2 row the classes
 * (above), and its REPEATS, which follow ruby syntax:
 *  - a repeat of something already repeated repeats the whole: `a**`,
 *    `a+{2}`, `a{2}{3}`, `.*??` (a lazy star, made optional);
 *  - a `?` after a repeat makes it lazy, a `+` possessive -- but a fixed
 *    `{n}` takes neither (`a{2}?` is an optional pair, `a{2}+` one or more
 *    pairs), and an interval takes no `+` (`a{2,3}+` repeats the interval);
 *  - `{,m}` is `{0,m}`, and `{n,m}` with n > m is the possessive `{m,n}`;
 *  - an anchor, a look-around or `\K` cannot be repeated.
 * Each atom's start in the output is tracked, so a repeat that nests wraps
 * it in a group. (Ruby syntax has no `\Q...\E` quote: `\Q` is a `Q`.)
 * Answers 0, or the MBRE_HEX_* / MBRE_ERR_* refusal.
 */
static int MbReRewrite(const mbre_row *pRow,int iDecode,const char *z,sxu32 n,SyBlob *pOut,int bExtend)
{
	/* iKind: 0 a group, 1 a look-around, 2 the absent group (?~x),
	 * 3 the absent expression (?~|x|y) whose x is dropped from iDrop on */
	struct { sxu32 iAt; int bLook; int bExt; int iKind; sxu32 iDrop; int bSecond; } aGroup[64];
	int bMb2 = pRow->iKind == MBRE_MB2;
	int nGroup = 0,bClass = 0,iErr = 0;
	int bAtomBad = 0,iQ = 0,bBraceLit = 0;   /* iQ: 0 bare, 1 `*+?` (takes ? or +), 2 interval (takes ?), 3 closed */
	sxi64 iAtom = -1;
	sxu32 i = 0,j;
	while( i < n ){
		char c = z[i];
		if( bClass ){
			if( c == '\\' && i + 1 < n ){
				i += MbReEscape(pRow,iDecode,&z[i],n - i,pOut,1,&iErr);
				if( iErr ){
					return iErr;
				}
				continue;
			}
			if( c == '[' && i + 1 < n && z[i + 1] == ':' ){
				for( j = i + 2 ; j + 1 < n && !(z[j] == ':' && z[j + 1] == ']') ; ++j ){}
				if( j + 1 < n ){
					sxu32 nItem = j + 2 - i;
					SyBlobAppend(pOut,&z[i],nItem);
					if( bMb2 && ((nItem == 9 && (SyMemcmp(&z[i],"[:graph:]",9) == 0 || SyMemcmp(&z[i],"[:print:]",9) == 0))
						|| (nItem == 8 && SyMemcmp(&z[i],"[:word:]",8) == 0)) ){
						SyBlobAppend(pOut,MBRE_MB_WIDE,(sxu32)SyStrlen(MBRE_MB_WIDE));
					}
					i = j + 2;
					continue;
				}
			}
			if( c == ']' ){
				bClass = 0;
			}
			SyBlobAppend(pOut,&z[i++],1);
			continue;
		}
		if( bExtend && (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v') ){
			SyBlobAppend(pOut,&z[i++],1);
			continue;
		}
		if( bExtend && c == '#' ){
			while( i < n && z[i] != '\n' ){
				SyBlobAppend(pOut,&z[i++],1);
			}
			continue;
		}
		if( c == '*' || c == '+' || c == '?' || c == '{' ){
			/* a repeat, or (a `{` that is no interval) a literal */
			char zQ[48];
			int nQ = 1,iKind = 1;
			sxu32 a = 0,b = 0;
			int bA = 0,bB = 0,bComma = 0;
			if( c == '{' ){
				sxu32 k = i + 1;
				while( k < n && z[k] >= '0' && z[k] <= '9' ){ a = a < 1000000 ? a * 10 + (sxu32)(z[k] - '0') : a; bA = 1; k++; }
				if( k < n && z[k] == ',' ){
					bComma = 1;
					k++;
					while( k < n && z[k] >= '0' && z[k] <= '9' ){ b = b < 1000000 ? b * 10 + (sxu32)(z[k] - '0') : b; bB = 1; k++; }
				}
				if( k >= n || z[k] != '}' || !(bA || bB) ){
					bBraceLit = 1;
					goto literal;
				}
				if( iAtom < 0 ){
					goto literal;
				}
				if( a > 100000 || b > 100000 ){
					return MBRE_ERR_TOOBIG;
				}
				if( !bComma ){
					nQ = SyBufferFormat(zQ,sizeof(zQ),"{%u}",a);
					iKind = 3;
				}else if( !bB ){
					nQ = SyBufferFormat(zQ,sizeof(zQ),"{%u,}",a);
					iKind = 2;
				}else if( a <= b ){
					nQ = SyBufferFormat(zQ,sizeof(zQ),"{%u,%u}",a,b);
					iKind = 2;
				}else{
					nQ = SyBufferFormat(zQ,sizeof(zQ),"{%u,%u}+",b,a);
					iKind = 3;
				}
				i = k + 1;
			}else{
				zQ[0] = c;
				i++;
			}
			if( iAtom < 0 ){
				/* nothing to repeat: PCRE2's own refusal says so */
				SyBlobAppend(pOut,zQ,(sxu32)nQ);
				continue;
			}
			if( bAtomBad ){
				return MBRE_ERR_REPEAT;
			}
			if( c != '{' && ((iQ == 1 && (c == '?' || c == '+')) || (iQ == 2 && c == '?')) ){
				/* the lazy or possessive mark of the repeat before */
				SyBlobAppend(pOut,zQ,1);
				iQ = 3;
				continue;
			}
			if( iQ != 0 ){
				MbReWrapAtom(pOut,(sxu32)iAtom);
			}
			if( c == '{' && (a > 65535 || (bB && b > 65535)) ){
				/* Oniguruma counts to 100000, PCRE2 to 65535: the repeat is
				 * spelled as the atom twice, up to 65535 and then the rest */
				int bPoss = bComma && bB && a > b;
				sxu32 lo = bPoss ? b : a,hi = bPoss ? a : b;
				sxu32 nAtom = SyBlobLength(pOut) - (sxu32)iAtom;
				char *zAtom = (char *)SyMemBackendAlloc(pOut->pAllocator,nAtom + 1);
				int nPart;
				if( zAtom == 0 ){
					return MBRE_ERR_REPEAT;
				}
				SyMemcpy(SyBlobDataAt(pOut,(sxu32)iAtom),zAtom,nAtom);
				pOut->nByte = (sxu32)iAtom;
				if( bPoss ){
					SyBlobAppend(pOut,"(?>",3);
				}
				SyBlobAppend(pOut,zAtom,nAtom);
				nPart = lo > 65535 ? SyBufferFormat(zQ,sizeof(zQ),"{65535}")
					: SyBufferFormat(zQ,sizeof(zQ),"{%u,65535}",lo);
				SyBlobAppend(pOut,zQ,(sxu32)nPart);
				SyBlobAppend(pOut,zAtom,nAtom);
				if( !bComma ){
					nPart = SyBufferFormat(zQ,sizeof(zQ),"{%u}",lo - 65535);
				}else if( !bB ){
					nPart = SyBufferFormat(zQ,sizeof(zQ),"{%u,}",lo > 65535 ? lo - 65535 : 0);
				}else{
					nPart = SyBufferFormat(zQ,sizeof(zQ),"{%u,%u}",lo > 65535 ? lo - 65535 : 0,hi - 65535);
				}
				SyBlobAppend(pOut,zQ,(sxu32)nPart);
				if( bPoss ){
					SyBlobAppend(pOut,")",1);
				}
				SyMemBackendFree(pOut->pAllocator,zAtom);
				iQ = 3;
				continue;
			}
			SyBlobAppend(pOut,zQ,(sxu32)nQ);
			iQ = iKind;
			continue;
		}
		if( c == '\\' && i + 1 < n ){
			char d = z[i + 1];
			sxu32 iAt = SyBlobLength(pOut);
			i += MbReEscape(pRow,iDecode,&z[i],n - i,pOut,0,&iErr);
			if( iErr ){
				return iErr;
			}
			iAtom = iAt;
			bAtomBad = d == 'A' || d == 'z' || d == 'Z' || d == 'G' || d == 'b' || d == 'B' || d == 'K';
			iQ = 0;
			continue;
		}
		if( c == '(' ){
			int bLook = 0,iKind = 0,nOpen = 1;
			const char *zOpen = 0;
			if( i + 1 < n && z[i + 1] == '*' ){
				/* no (*VERB) in ruby syntax: a star with nothing to repeat */
				return MBRE_ERR_NOTARGET;
			}
			if( i + 1 < n && z[i + 1] == '?' ){
				char e = i + 2 < n ? z[i + 2] : 0;
				if( i + 2 >= n ){
					return MBRE_ERR_ENDGROUP;
				}
				if( e == '#' ){
					/* a comment: no atom, nothing to track */
					for( j = i ; j < n && z[j] != ')' ; ++j ){}
					if( j >= n ){
						return MBRE_ERR_ENDGROUP;
					}
					SyBlobAppend(pOut,&z[i],j + 1 - i);
					i = j + 1;
					continue;
				}
				if( e == 'i' || e == 'm' || e == 'x' || e == '-' ){
					/* an option setting -- i, m and x are all ruby syntax has:
					 * `(?imx-imx)` sets the rest of the group, `(?imx-imx:` only
					 * its own body */
					int bOn = 1,bExt = bExtend,nOn = 0,nOff = 0;
					char zOn[8],zOff[8];
					for( j = i + 2 ; j < n && (z[j] == 'i' || z[j] == 'm' || z[j] == 'x' || z[j] == '-') ; ++j ){
						if( z[j] == '-' ){ bOn = 0; continue; }
						if( z[j] == 'x' ){ bExt = bOn; }
						if( bOn && nOn < 6 ){ zOn[nOn++] = z[j]; }
						else if( !bOn && nOff < 6 ){ zOff[nOff++] = z[j]; }
					}
					if( j >= n ){
						return MBRE_ERR_ENDGROUP;
					}
					/* written once each way (PCRE2 takes one hyphen) */
					zOn[nOn] = 0;
					zOff[nOff] = 0;
					if( z[j] == ')' ){
						char zSet[24];
						int nSet = SyBufferFormat(zSet,sizeof(zSet),"(?%s%s%s)",zOn,nOff ? "-" : "",zOff);
						SyBlobAppend(pOut,zSet,(sxu32)nSet);
						i = j + 1;
						bExtend = bExt;
						iAtom = -1;
						iQ = 0;
						continue;
					}
					if( z[j] != ':' ){
						return MBRE_ERR_GROUPOPT;
					}
					if( nGroup < (int)SX_ARRAYSIZE(aGroup) ){
						aGroup[nGroup].iAt = SyBlobLength(pOut);
						aGroup[nGroup].bLook = 0;
						aGroup[nGroup].bExt = bExtend;
						aGroup[nGroup].iKind = 0;
						nGroup++;
					}
					{
						char zSet[24];
						int nSet = SyBufferFormat(zSet,sizeof(zSet),"(?%s%s%s:",zOn,nOff ? "-" : "",zOff);
						SyBlobAppend(pOut,zSet,(sxu32)nSet);
					}
					i = j + 1;
					bExtend = bExt;
					iAtom = -1;
					iQ = 0;
					continue;
				}
				if( e == '~' ){
					/* the absent group: as many characters as can be taken
					 * with no x starting among them; the absent expression
					 * (?~|x|y) is taken as y alone, and (?~|x) as nothing */
					if( i + 3 >= n ){
						return MBRE_ERR_ENDGROUP;
					}
					if( z[i + 3] == '|' ){
						if( i + 4 >= n ){
							return MBRE_ERR_ENDGROUP;
						}
						iKind = 3;
						zOpen = "(?:";
						nOpen = 4;
					}else{
						iKind = 2;
						zOpen = "(?:(?:(?!";
						nOpen = 3;
					}
				}else if( e == '(' ){
					if( i + 3 < n && z[i + 3] == '?' ){
						/* a condition that is no group number or name */
						return MBRE_ERR_NOTARGET;
					}
				}else if( e == '<' ){
					if( i + 3 >= n ){
						return MBRE_ERR_ENDPAREN;
					}
					bLook = z[i + 3] == '=' || z[i + 3] == '!';
				}else if( e == '=' || e == '!' ){
					bLook = 1;
				}else if( e != ':' && e != '>' && e != '\'' ){
					/* (?), (?P..), (?|, (?C, (?R, (?1, (?&, (?^, (?s, ... */
					return MBRE_ERR_GROUPOPT;
				}
			}
			if( nGroup < (int)SX_ARRAYSIZE(aGroup) ){
				aGroup[nGroup].iAt = SyBlobLength(pOut);
				aGroup[nGroup].bLook = bLook;
				aGroup[nGroup].bExt = bExtend;
				aGroup[nGroup].iKind = iKind;
				aGroup[nGroup].bSecond = 0;
				aGroup[nGroup].iDrop = 0;
			}
			if( zOpen ){
				SyBlobAppend(pOut,zOpen,(sxu32)SyStrlen(zOpen));
				i += nOpen;
			}else{
				SyBlobAppend(pOut,&z[i++],1);
			}
			if( nGroup < (int)SX_ARRAYSIZE(aGroup) ){
				aGroup[nGroup].iDrop = SyBlobLength(pOut);
				nGroup++;
			}
			iAtom = -1;
			iQ = 0;
			continue;
		}
		if( c == ')' ){
			if( nGroup > 0 && aGroup[nGroup - 1].iKind == 2 ){
				SyBlobAppend(pOut,")[\\s\\S])*)",10);
			}else{
				if( nGroup > 0 && aGroup[nGroup - 1].iKind == 3 && !aGroup[nGroup - 1].bSecond ){
					pOut->nByte = aGroup[nGroup - 1].iDrop;
				}
				SyBlobAppend(pOut,")",1);
			}
			i++;
			if( nGroup > 0 ){
				nGroup--;
				iAtom = aGroup[nGroup].iAt;
				bAtomBad = aGroup[nGroup].bLook;
				bExtend = aGroup[nGroup].bExt;
			}else{
				iAtom = -1;
			}
			iQ = 0;
			continue;
		}
		if( c == '|' ){
			if( nGroup > 0 && aGroup[nGroup - 1].iKind == 3 && !aGroup[nGroup - 1].bSecond ){
				/* the absent expression's x ends: drop it, y follows */
				pOut->nByte = aGroup[nGroup - 1].iDrop;
				aGroup[nGroup - 1].bSecond = 1;
				i++;
			}else{
				SyBlobAppend(pOut,&z[i++],1);
			}
			iAtom = -1;
			iQ = 0;
			continue;
		}
		if( c == '[' ){
			sxu32 iEnd = i;
			iAtom = SyBlobLength(pOut);
			bAtomBad = 0;
			iQ = 0;
			if( MbReClass(pRow,iDecode,z,n,i,pOut,&iErr,&iEnd) ){
				if( iErr ){
					return iErr;
				}
				i = iEnd;
				continue;
			}
			/* a class that never closes: as it is, for PCRE2 to refuse */
			pOut->nByte = (sxu32)iAtom;
			SyBlobAppend(pOut,&z[i++],1);
			bClass = 1;
			if( i < n && z[i] == '^' ){ SyBlobAppend(pOut,&z[i++],1); }
			if( i < n && z[i] == ']' ){ SyBlobAppend(pOut,&z[i++],1); }
			continue;
		}
literal:
		/* one character (or an anchor): the atom a repeat takes */
		iAtom = SyBlobLength(pOut);
		bAtomBad = c == '^' || c == '$';
		iQ = 0;
		if( bBraceLit ){
			/* a `{` Oniguruma takes as no interval is a literal; PCRE2 10.43+
			 * reads `{ 1}` and `{,}` as quantifiers, so spell it escaped */
			SyBlobAppend(pOut,"\\",1);
			bBraceLit = 0;
		}
		SyBlobAppend(pOut,&z[i++],1);
		while( i < n && ((unsigned char)z[i] & 0xC0) == 0x80 ){
			SyBlobAppend(pOut,&z[i++],1);
		}
	}
	return 0;
}
static void MbReSearchDropRegs(ph7_vm *pVm);
/* iSyntax is the syntax letter the caller compiles under, or -1 for the
 * stateful search re-reading its own parked pattern. */
static pcre2_code * MbReCompile(
	ph7_context *pCtx,
	const char *zPat,int nPat,
	sxu32 iOpt,int iSyntax,
	const char *zFunc,
	sxu32 *pCapture)
{
	ph7_vm *pVm = pCtx->pVm;
	uint32_t compileOpts = 0;
	pcre2_code *pCode;
	PCRE2_SIZE erroffset;
	int errcode;
	SXUNUSED(zFunc);   /* (the warning context names the function) */
	sxu32 nCapture, nKey;
	char *zKey;
	const mbre_row *pRow = MbReRowOf(pVm);
	const char *zSrc = zPat;
	int nSrc = nPat;
	mbre_text sPatText = { 0, 0, -1, 0, 0, 0, 0 };
	SyBlob sRewrite;

	if( iSyntax >= 0 && !PH7_MbBufferValid(zPat,(sxu32)nPat,pVm->iMbReEnc) ){
		/* php asks before it looks in its cache, so this refusal leaves the
		 * stateful search alone (php_mbregex_compile_pattern) */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"Pattern is not valid under %s encoding",pRow->zNames);
		return 0;
	}
	if( iSyntax >= 0 && pVm->zMbRePat && pVm->nMbRePat == (sxu32)nPat
		&& SyMemcmp(pVm->zMbRePat,zPat,(sxu32)nPat) == 0
		&& (pVm->iMbReOptCur != iOpt || (int)pVm->iMbReSynCur != iSyntax
			|| pVm->iMbReEncCur != (int)pVm->iMbReRow) ){
		/* php caches ONE compiled regex per pattern TEXT, and the stateful
		 * search holds a pointer to its entry. The same text compiled under
		 * other options, syntax or encoding replaces that entry, and php then
		 * forgets the search's pattern and its last match
		 * (php_mbregex_compile_pattern): the next mb_ereg_search() has "No
		 * pattern was provided", mb_ereg_search_getregs() answers false. */
		SyMemBackendFree(&pVm->sAllocator,pVm->zMbRePat);
		pVm->zMbRePat = 0;
		pVm->nMbRePat = 0;
		MbReSearchDropRegs(pVm);
	}

	/* key = the pattern, then the options and the framing */
	nKey = (sxu32)nPat + 3;
	if( sMbReCache.zKey && sMbReCache.nKey == nKey
		&& SyMemcmp(sMbReCache.zKey,zPat,(sxu32)nPat) == 0
		&& sMbReCache.zKey[nPat] == (char)(iOpt & 0xFF)
		&& sMbReCache.zKey[nPat+1] == (char)((iOpt >> 8) & 0xFF)
		&& sMbReCache.zKey[nPat+2] == (char)pVm->iMbReRow ){
		*pCapture = sMbReCache.nCapture;
		return sMbReCache.pCode;
	}
	if( pRow->iKind != MBRE_BYTE ){
		/* UCP so that \w, \d and the POSIX classes cover what Oniguruma's do
		 * over Unicode: mb_ereg('(\w+)','héllo') answers the whole word. An
		 * MB2 row's classes are ASCII ones, widened by the rewrite. */
		compileOpts |= PCRE2_UTF;
		if( pRow->iKind != MBRE_MB2 ){
			compileOpts |= PCRE2_UCP;
		}
	}
	SyBlobInit(&sRewrite,&pVm->sAllocator);
	if( pRow->iKind == MBRE_UNI || pRow->iKind == MBRE_MB2 ){
		/* the pattern as the code points the subject will be shown as */
		if( MbReTextBuild(pVm,&sPatText,zPat,(sxu32)nPat,0) != 0 ){
			return 0;
		}
		zSrc = sPatText.zUtf;
		nSrc = (int)sPatText.nUtf;
	}
	{
		/* Oniguruma's reading of the pattern, where PCRE2's differs */
		int iErr = MbReRewrite(pRow,MbReRowDecodeId(pRow),zSrc,(sxu32)nSrc,&sRewrite,
			(iOpt & MBRE_OPT_EXTEND) != 0);
		if( iErr ){
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"mbregex compile err: %s",
				iErr == MBRE_HEX_SHORT ? "too short multibyte code string"
				: iErr == MBRE_ERR_REPEAT ? "target of repeat operator is invalid"
				: iErr == MBRE_ERR_TOOBIG ? "too big number for repeat range"
				: iErr == MBRE_ERR_CONTROL ? "end pattern at control"
				: iErr == MBRE_ERR_META ? "end pattern at meta"
				: iErr == MBRE_ERR_GROUPOPT ? "undefined group option"
				: iErr == MBRE_ERR_NOTARGET ? "target of repeat operator is not specified"
				: iErr == MBRE_ERR_ENDGROUP ? "end pattern in group"
				: iErr == MBRE_ERR_ENDPAREN ? "end pattern with unmatched parenthesis"
				: iErr == MBRE_ERR_PREMATURE ? "premature end of char-class"
				: iErr == MBRE_ERR_EMPTYCLASS ? "empty char-class"
				: iErr == MBRE_ERR_RANGEEND ? "char-class value at end of range"
				: iErr == MBRE_ERR_EMPTYRANGE ? "empty range in char class"
				: iErr == MBRE_ERR_UNMATCHEDRANGE ? "unmatched range specifier in char-class" : "invalid code point value");
			MbReTextFree(&sPatText);
			SyBlobRelease(&sRewrite);
			return 0;
		}
		zSrc = (const char *)SyBlobData(&sRewrite);
		nSrc = (int)SyBlobLength(&sRewrite);
		if( zSrc == 0 ){
			zSrc = "";
		}
	}
	if( iOpt & MBRE_OPT_IGNORECASE ){ compileOpts |= PCRE2_CASELESS; }
	if( iOpt & MBRE_OPT_EXTEND ){ compileOpts |= PCRE2_EXTENDED; }
	if( iOpt & MBRE_OPT_MULTILINE ){ compileOpts |= PCRE2_DOTALL; }
	if( (iOpt & MBRE_OPT_SINGLELINE) == 0 ){ compileOpts |= PCRE2_MULTILINE; }
	/* Oniguruma lets several groups wear one name */
	compileOpts |= PCRE2_DUPNAMES;
	pCode = pcre2_compile((PCRE2_SPTR)zSrc,(PCRE2_SIZE)nSrc,compileOpts,
		&errcode,&erroffset,NULL);
	if( pCode ){
		uint32_t nNames = 0;
		pcre2_pattern_info(pCode,PCRE2_INFO_NAMECOUNT,&nNames);
		if( nNames > 0 ){
			/* ...and once a pattern names a group, only NAMED groups capture
			 * (ruby syntax's ONIG_SYN_CAPTURE_ONLY_NAMED_GROUP), so a
			 * numbered reference has nothing to name and is refused */
			pcre2_code_free(pCode);
			if( MbReHasNumberedRef(zSrc,nSrc) ){
				ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
					"mbregex compile err: numbered backref/call is not allowed. (use name)");
				MbReTextFree(&sPatText);
				SyBlobRelease(&sRewrite);
				return 0;
			}
			pCode = pcre2_compile((PCRE2_SPTR)zSrc,(PCRE2_SIZE)nSrc,
				compileOpts | PCRE2_NO_AUTO_CAPTURE,&errcode,&erroffset,NULL);
		}
	}
	if( pCode == 0 ){
		PCRE2_UCHAR errbuf[256];
		const char *zOnig;
		if( errcode == PCRE2_ERROR_UNKNOWN_UNICODE_PROPERTY && erroffset <= (PCRE2_SIZE)nSrc ){
			/* Oniguruma names the property, as given (less a leading ^) */
			PCRE2_SIZE b = erroffset,e;
			while( b > 0 && zSrc[b - 1] != '{' ){ b--; }
			if( b < (PCRE2_SIZE)nSrc && zSrc[b] == '^' ){ b++; }
			for( e = b ; e < (PCRE2_SIZE)nSrc && zSrc[e] != '}' ; ++e ){}
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
				"mbregex compile err: invalid character property name {%.*s}",(int)(e - b),&zSrc[b]);
		}else if( !MbReOnigNameError(pCtx,errcode,zSrc,nSrc,erroffset) ){
			zOnig = MbregexOnigWords(errcode,zSrc,nSrc);
			pcre2_get_error_message(errcode,errbuf,sizeof(errbuf));
			/* (the context prefixes the function's name itself) */
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
				"mbregex compile err: %s",zOnig ? zOnig : (const char *)errbuf);
		}
		MbReTextFree(&sPatText);
		SyBlobRelease(&sRewrite);
		return 0;
	}
	MbReTextFree(&sPatText);
	SyBlobRelease(&sRewrite);
	nCapture = 0;
	pcre2_pattern_info(pCode,PCRE2_INFO_CAPTURECOUNT,&nCapture);
	zKey = (char *)malloc(nKey);
	if( zKey == 0 ){
		/* No room to remember it; the caller still gets a usable pattern and the
		 * next call compiles again. */
		pcre2_code_free(pCode);
		return 0;
	}
	SyMemcpy(zPat,zKey,(sxu32)nPat);
	zKey[nPat]     = (char)(iOpt & 0xFF);
	zKey[nPat + 1] = (char)((iOpt >> 8) & 0xFF);
	zKey[nPat + 2] = (char)pVm->iMbReRow;
	if( sMbReCache.pCode ){
		pcre2_code_free(sMbReCache.pCode);
		free(sMbReCache.zKey);
	}
	sMbReCache.zKey = zKey;
	sMbReCache.nKey = nKey;
	sMbReCache.pCode = pCode;
	sMbReCache.nCapture = nCapture;
	*pCapture = nCapture;
	return pCode;
}
/* php walks a pattern's names with onig_foreach_name(), which is Oniguruma's
 * name table in ITS hash order: an old-style st table of 11 bins (then 19, 37,
 * 67, ... once a bin averages more than five), each bin a chain with the
 * newest name first, the hash `val = val*997 + byte` over the name's bytes and
 * then `val + (val >> 5)`, all in unsigned 32 bits. Swept against php up to 140
 * names (rehashing twice). A name worn by several groups is ONE entry, made
 * when the name first appears. */
typedef struct mbre_name mbre_name;
struct mbre_name {
	PCRE2_SPTR zName;   /* the name, NUL-terminated inside PCRE2's table */
	uint32_t iEntry;    /* its first entry in the (alphabetical) name table */
	uint32_t nDup;      /* how many groups wear it */
	int iFirst;         /* the lowest of their numbers: where it first appears */
	sxu32 iHash;
};
static sxu32 MbReOnigPrime(sxu32 nSize)
{
	static const sxu32 aPrime[] = { 11, 19, 37, 67, 131, 283, 521, 1033, 2053, 4099,
		8219, 16427, 32771, 65581, 131101, 262147, 524309, 1048583 };
	sxu32 nNew = 8, i;
	for( i = 0 ; i < SX_ARRAYSIZE(aPrime) ; ++i, nNew <<= 1 ){
		if( nNew > nSize ){
			return aPrime[i];
		}
	}
	return aPrime[SX_ARRAYSIZE(aPrime) - 1];
}
/* Fill aName[] with one record per distinct name and aOrder[] with their
 * indices in php's walk order; answer how many names there are. */
static int MbReNameOrder(PCRE2_SPTR nametable,uint32_t namecount,uint32_t entrysize,
	mbre_name *aName,int *aOrder)
{
	int nName = 0,nIns,i,j,o;
	sxu32 nBin,b,*aHead,*aNext;
	uint32_t k;
	for( k = 0 ; k < namecount ; ++k ){
		PCRE2_SPTR e = nametable + k * entrysize;
		int iNum = (e[0] << 8) | e[1];
		const unsigned char *z;
		sxu32 val = 0;
		if( nName > 0 && strcmp((const char *)aName[nName-1].zName,(const char *)(e + 2)) == 0 ){
			aName[nName-1].nDup++;
			if( iNum < aName[nName-1].iFirst ){
				aName[nName-1].iFirst = iNum;
			}
			continue;
		}
		for( z = (const unsigned char *)(e + 2) ; *z ; ++z ){
			val = val * 997 + *z;
		}
		aName[nName].zName = e + 2;
		aName[nName].iEntry = k;
		aName[nName].nDup = 1;
		aName[nName].iFirst = iNum;
		aName[nName].iHash = val + (val >> 5);
		nName++;
	}
	/* aOrder[] first holds the DEFINITION order: by the first group wearing each */
	for( i = 0 ; i < nName ; ++i ){
		int x = i;
		for( j = i ; j > 0 && aName[aOrder[j-1]].iFirst > aName[x].iFirst ; --j ){
			aOrder[j] = aOrder[j-1];
		}
		aOrder[j] = x;
	}
	/* ...then the names go into the bins in that order (a bin's chain is
	 * newest first) and are read back bin by bin */
	nBin = 11;
	aHead = (sxu32 *)malloc(sizeof(sxu32) * ((sxu32)nName + MbReOnigPrime((sxu32)nName + 1)));
	if( aHead == 0 ){
		return nName;   /* (definition order, then) */
	}
	aNext = &aHead[MbReOnigPrime((sxu32)nName + 1)];
	for( b = 0 ; b < nBin ; ++b ){
		aHead[b] = SXU32_HIGH;
	}
	for( nIns = 0 ; nIns < nName ; ++nIns ){
		sxu32 x = (sxu32)aOrder[nIns];
		if( (sxu32)nIns / nBin > 5 ){
			/* rehash: walk the old bins in order, pushing each entry onto the
			 * head of its new bin (which reverses a chain's survivors) */
			sxu32 nNew = MbReOnigPrime(nBin + 1);
			sxu32 iChain = SXU32_HIGH,iTail = SXU32_HIGH,y;
			for( b = 0 ; b < nBin ; ++b ){   /* string the old bins into one list */
				for( y = aHead[b] ; y != SXU32_HIGH ; ){
					sxu32 yn = aNext[y];
					aNext[y] = SXU32_HIGH;
					if( iTail == SXU32_HIGH ){ iChain = y; }else{ aNext[iTail] = y; }
					iTail = y;
					y = yn;
				}
			}
			nBin = nNew;
			for( b = 0 ; b < nBin ; ++b ){
				aHead[b] = SXU32_HIGH;
			}
			for( y = iChain ; y != SXU32_HIGH ; ){
				sxu32 yn = aNext[y];
				b = aName[y].iHash % nBin;
				aNext[y] = aHead[b];
				aHead[b] = y;
				y = yn;
			}
		}
		b = aName[x].iHash % nBin;
		aNext[x] = aHead[b];
		aHead[b] = x;
	}
	o = 0;
	for( b = 0 ; b < nBin ; ++b ){
		sxu32 y;
		for( y = aHead[b] ; y != SXU32_HIGH ; y = aNext[y] ){
			aOrder[o++] = (int)y;
		}
	}
	free(aHead);
	return nName;
}
/* How a numbered group reads, which php decides per function:
 *  - mb_ereg()/mb_eregi(): a string only for a NON-EMPTY match, false for an
 *    empty one and for a group that did not take part;
 *  - mb_ereg_search_regs()/_getregs(): an empty match is "", only a group
 *    that did not take part is false;
 *  - mb_ereg_replace_callback(): always a string, "" for both.
 * A named group reads by the mb_ereg() rule everywhere (mb_regex_groups_iter).
 * Every group the pattern declares is present whether it participated or not,
 * and named groups are appended AFTER the numbered ones -- preg_match
 * interleaves them, mbstring does not. */
#define MBRE_GRP_EREG     0
#define MBRE_GRP_SEARCH   1
#define MBRE_GRP_CALLBACK 2
static void MbReNameKey(ph7_vm *pVm,const char *zName,SyBlob *pOut);
static void MbRePopulate(
	ph7_context *pCtx,
	ph7_value *pArray,
	const char *zSub,
	const sxu32 *aOv,int nGroup,
	pcre2_code *pCode,
	int iMode)
{
	ph7_value *pVal = ph7_context_new_scalar(pCtx);
	uint32_t namecount = 0, nameentrysize = 0;
	PCRE2_SPTR nametable = 0;
	int i;
	for( i = 0 ; i < nGroup ; ++i ){
		sxu32 iBeg = aOv[2*i], iEnd = aOv[2*i+1];
		if( iBeg != SXU32_HIGH && (iBeg < iEnd || (iBeg == iEnd && iMode != MBRE_GRP_EREG)) ){
			ph7_value_string(pVal,&zSub[iBeg],(int)(iEnd - iBeg));
		}else if( iMode == MBRE_GRP_CALLBACK ){
			ph7_value_string(pVal,"",0);
		}else{
			ph7_value_bool(pVal,0);
		}
		ph7_array_add_intkey_elem(pArray,i,pVal);
		ph7_value_reset_string_cursor(pVal);
	}
	pcre2_pattern_info(pCode,PCRE2_INFO_NAMECOUNT,&namecount);
	if( namecount > 0 ){
		mbre_name *aName;
		int *aOrder,nName,k;
		pcre2_pattern_info(pCode,PCRE2_INFO_NAMETABLE,&nametable);
		pcre2_pattern_info(pCode,PCRE2_INFO_NAMEENTRYSIZE,&nameentrysize);
		aName = (mbre_name *)malloc(namecount * (sizeof(mbre_name) + sizeof(int)));
		if( aName == 0 ){
			ph7_context_release_value(pCtx,pVal);
			return;
		}
		aOrder = (int *)&aName[namecount];
		nName = MbReNameOrder(nametable,namecount,nameentrysize,aName,aOrder);
		for( k = 0 ; k < nName ; ++k ){
			const mbre_name *pName = &aName[aOrder[k]];
			int iNum,iSet = -1,iLast = -1;
			uint32_t d;
			/* a name worn by several groups reads the LAST of them that took
			 * part, else the last of them (onig_name_to_backref_number) */
			for( d = 0 ; d < pName->nDup ; ++d ){
				PCRE2_SPTR e = nametable + (pName->iEntry + d) * nameentrysize;
				int iCand = (e[0] << 8) | e[1];
				if( iCand >= nGroup ){
					continue;
				}
				if( iCand > iLast ){
					iLast = iCand;
				}
				if( aOv[2*iCand] != SXU32_HIGH && iCand > iSet ){
					iSet = iCand;
				}
			}
			iNum = iSet >= 0 ? iSet : iLast;
			if( iNum < 0 ){
				continue;
			}
			if( aOv[2*iNum] == SXU32_HIGH || aOv[2*iNum] >= aOv[2*iNum+1] ){
				ph7_value_bool(pVal,0);
			}else{
				ph7_value_string(pVal,&zSub[aOv[2*iNum]],
					(int)(aOv[2*iNum+1] - aOv[2*iNum]));
			}
			{
				ph7_value sKey;
				SyBlob sName;
				SyBlobInit(&sName,&pCtx->pVm->sAllocator);
				MbReNameKey(pCtx->pVm,(const char *)(pName->zName),&sName);
				PH7_MemObjInitFromString(pCtx->pVm,&sKey,0);
				PH7_MemObjStringAppend(&sKey,(const char *)SyBlobData(&sName),SyBlobLength(&sName));
				PH7_HashmapInsert((ph7_hashmap *)pArray->x.pOther,&sKey,pVal);
				PH7_MemObjRelease(&sKey);
				SyBlobRelease(&sName);
			}
			ph7_value_reset_string_cursor(pVal);
		}
		free(aName);
	}
	ph7_context_release_value(pCtx,pVal);
}
/* Run one match and copy the offsets out as byte positions. Answers 1 on a
 * match, 0 on no match, -1 on a PCRE2 error. *pnGroup is the pattern's own
 * capture count plus one, so a trailing optional group that did not
 * participate still gets a slot -- php reports it as false. */
/* One PCRE2 match over text shown as UTF-8 (or the subject itself, pT = 0),
 * its offsets mapped back to subject offsets. As MbReMatch answers. */
static int MbReMatchText(pcre2_code *pCode,sxu32 nCapture,
	const char *zText,sxu32 nText,sxu32 iFrom,uint32_t iMatchOpt,
	const mbre_text *pT,const mbre_cut *pCut,sxu32 *aOv,int *pnGroup)
{
	pcre2_match_data *pData;
	PCRE2_SIZE *ov;
	int rc,i,nGroup;
	pData = pcre2_match_data_create_from_pattern(pCode,NULL);
	if( pData == 0 ){
		return -1;
	}
	rc = pcre2_match(pCode,(PCRE2_SPTR)zText,(PCRE2_SIZE)nText,
		(PCRE2_SIZE)iFrom,iMatchOpt,pData,NULL);
	if( rc < 0 ){
		pcre2_match_data_free(pData);
		/* 2: a windowed try ran into the window's end */
		return rc == PCRE2_ERROR_NOMATCH ? 0 : rc == PCRE2_ERROR_PARTIAL ? 2 : -1;
	}
	ov = pcre2_get_ovector_pointer(pData);
	nGroup = (int)nCapture + 1;
	for( i = 0 ; i < nGroup ; ++i ){
		if( i < rc && ov[2*i] != PCRE2_UNSET ){
			aOv[2*i]     = (sxu32)ov[2*i];
			aOv[2*i + 1] = (sxu32)ov[2*i + 1];
			if( pT ){
				aOv[2*i]     = MbReBack(pT,pCut,aOv[2*i]);
				aOv[2*i + 1] = MbReBack(pT,pCut,aOv[2*i + 1]);
			}
		}else{
			aOv[2*i] = aOv[2*i + 1] = SXU32_HIGH;
		}
	}
	*pnGroup = nGroup;
	pcre2_match_data_free(pData);
	return 1;
}
/*
 * Run one search from subject offset iStart and copy the offsets out as byte
 * positions. Answers 1 on a match, 0 on no match, -1 on a PCRE2 error.
 * *pnGroup is the pattern's own capture count plus one, so a trailing optional
 * group that did not participate still gets a slot -- php reports it as false.
 *
 * A search starting inside a character (see mbre_text) is Oniguruma's: it
 * tries each start its forward reading reaches -- the bytes from iStart read
 * as characters of their own -- and at each one looks BACK at the real
 * characters. So each such start is one anchored try over the text cut there,
 * until the forward reading lands where the real one has a character start;
 * from there on it is an ordinary search.
 */
static int MbReMatch(
	ph7_vm *pVm,pcre2_code *pCode,sxu32 nCapture,
	const char *zSub,int nSub,sxu32 iStart,
	sxu32 *aOv,int *pnGroup,int bValid)
{
	const mbre_row *pRow = MbReRowOf(pVm);
	const mbre_text *pT;
	sxu32 p = iStart;
	int rc;

	if( !(pRow->iKind == MBRE_UNI || pRow->iKind == MBRE_MB2
		|| (pRow->iKind == MBRE_UTF8 && iStart < (sxu32)nSub
			&& ((unsigned char)zSub[iStart] & 0xC0) == 0x80)) ){
		/* a subject the caller has validated is not checked again at every
		 * step of a loop over it */
		return MbReMatchText(pCode,nCapture,zSub,(sxu32)nSub,iStart,
			bValid && pRow->iKind == MBRE_UTF8 ? PCRE2_NO_UTF_CHECK : 0,0,0,aOv,pnGroup);
	}
	/* PCRE2 is shown the text as UTF-8 */
	pT = MbReSubjectText(pVm,zSub,(sxu32)nSub);
	if( pT == 0 ){
		return -1;
	}
	while( p < (sxu32)nSub && pT->aBack[pT->aFwd[p]] != p ){
		const mbre_row *pR = pRow;
		mbre_cut sCut;
		sxu32 k;
		uint32_t nBehind = 0;
		int bWhole;
		pcre2_pattern_info(pCode,PCRE2_INFO_MAXLOOKBEHIND,&nBehind);
		for( bWhole = 0 ; bWhole < 2 ; ++bWhole ){
			uint32_t iOpt = PCRE2_NO_UTF_CHECK | PCRE2_ANCHORED;
			if( MbReCutBuild(pVm,pT,zSub,(sxu32)nSub,p,bWhole ? SXU32_HIGH : (sxu32)nBehind + 2,
					bWhole ? SXU32_HIGH : 256,&sCut) != 0 ){
				return -1;
			}
			if( sCut.uPre > 0 ){
				iOpt |= PCRE2_NOTBOL;   /* the window's start is no line start */
			}
			if( !sCut.bToEnd ){
				iOpt |= PCRE2_PARTIAL_HARD;   /* ...nor its end the text's */
			}
			rc = MbReMatchText(pCode,nCapture,sCut.zUtf,sCut.nUtf,sCut.uStart,
				iOpt,pT,&sCut,aOv,pnGroup);
			free(sCut.zUtf);
			free(sCut.aMid);
			if( rc != 2 ){
				break;
			}
		}
		if( rc != 0 ){
			return rc == 2 ? -1 : rc;
		}
		MbReRowCode(pR,MbReRowDecodeId(pR),&zSub[p],(sxu32)nSub - p,&k);
		if( pR->iKind == MBRE_UNI && pR->iLead != MBRE_SB && p + k == (sxu32)nSub ){
			/* a UTF-16/32 unit cut short by the end is still a whole unit
			 * long: the forward reading steps past the end, and nothing is
			 * tried there */
			sxu32 nUnit = strstr(pR->zDecode,"16") ? 2 : 4;
			if( k < nUnit ){
				return 0;
			}
		}
		p += k;
	}
	return MbReMatchText(pCode,nCapture,pT->zUtf,pT->nUtf,
		p >= (sxu32)nSub ? pT->nUtf + (p - (sxu32)nSub) : pT->aFwd[p],
		PCRE2_NO_UTF_CHECK,pT,0,aOv,pnGroup);
}
/* A group name as php reports it: in the regex encoding's own bytes. The
 * name was compiled from the pattern shown as UTF-8, so it goes back: the
 * UTF-16/32 rows encode it, an MB2 row's private code points are its bytes
 * again. (A single-byte row's non-ASCII name stays UTF-8.) */
static void MbReNameKey(ph7_vm *pVm,const char *zName,SyBlob *pOut)
{
	const mbre_row *pRow = MbReRowOf(pVm);
	sxu32 n = (sxu32)SyStrlen(zName),i = 0,k,cp;
	unsigned char z[4];
	if( !(pRow->iKind == MBRE_MB2 || (pRow->iKind == MBRE_UNI && pRow->iLead != MBRE_SB)) ){
		SyBlobAppend(pOut,zName,n);
		return;
	}
	while( i < n ){
		cp = MbReUtf8Code((const unsigned char *)&zName[i],n - i,&k);
		i += k;
		if( pRow->iKind == MBRE_MB2 ){
			if( cp >= 0x40000 ){
				sxu32 x = cp - 0x40000;
				z[0] = 0x8E; z[1] = (unsigned char)(0xA1 + x / 0x2400);
				z[2] = (unsigned char)(0xA1 + (x % 0x2400) / 0x60); z[3] = (unsigned char)(0xA1 + x % 0x60);
				SyBlobAppend(pOut,z,4);
			}else if( cp >= 0x30000 ){
				z[0] = 0x8F; z[1] = (unsigned char)(cp >> 8); z[2] = (unsigned char)cp;
				SyBlobAppend(pOut,z,3);
			}else if( cp >= 0x20000 ){
				z[0] = (unsigned char)(cp >> 8); z[1] = (unsigned char)cp;
				SyBlobAppend(pOut,z,2);
			}else{
				z[0] = (unsigned char)cp;
				SyBlobAppend(pOut,z,1);
			}
		}else{
			int bLe = strstr(pRow->zDecode,"LE") != 0;
			if( strstr(pRow->zDecode,"16") ){
				sxu32 u[2],m = 1,j;
				if( cp >= 0x10000 ){
					u[0] = 0xD800 + ((cp - 0x10000) >> 10); u[1] = 0xDC00 + ((cp - 0x10000) & 0x3FF); m = 2;
				}else{
					u[0] = cp;
				}
				for( j = 0 ; j < m ; ++j ){
					z[bLe ? 0 : 1] = (unsigned char)u[j]; z[bLe ? 1 : 0] = (unsigned char)(u[j] >> 8);
					SyBlobAppend(pOut,z,2);
				}
			}else{
				z[bLe ? 0 : 3] = (unsigned char)cp; z[bLe ? 1 : 2] = (unsigned char)(cp >> 8);
				z[bLe ? 2 : 1] = (unsigned char)(cp >> 16); z[bLe ? 3 : 0] = (unsigned char)(cp >> 24);
				SyBlobAppend(pOut,z,4);
			}
		}
	}
}
/* mb_ereg / mb_eregi */
static int MbEregCommon(ph7_context *pCtx,int nArg,ph7_value **apArg,int bCase)
{
	const char *zPat,*zSub;
	int nPat,nSub,nGroup = 0,rc;
	sxu32 iOpt,nCapture = 0,*aOv;
	int iSyntax;
	pcre2_code *pCode;

	zPat = ph7_value_to_string(apArg[0],&nPat);
	if( nPat < 1 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"%s(): Argument #1 ($pattern) must not be empty",
			bCase ? "mb_eregi" : "mb_ereg");
	}
	if( nArg > 2 && !PH7_VmArrayInitArgByRef(pCtx,apArg[2]) ){
		return PH7_OK; /* php empties $regs before the pattern compiles */
	}
	zSub = ph7_value_to_string(apArg[1],&nSub);
	if( !PH7_MbBufferValid(zSub,(sxu32)nSub,pCtx->pVm->iMbReEnc) ){
		/* a subject that is not text of the regex encoding is no match */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( MbReOptArg(pCtx,0,&iOpt,&iSyntax) != 0 ){
		return PH7_OK;
	}
	if( bCase ){
		iOpt |= MBRE_OPT_IGNORECASE;
	}
	pCode = MbReCompile(pCtx,zPat,nPat,iOpt,iSyntax,bCase ? "mb_eregi" : "mb_ereg",&nCapture);
	if( pCode == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	aOv = (sxu32 *)SyMemBackendAlloc(&pCtx->pVm->sAllocator,
		(nCapture + 1) * 2 * sizeof(sxu32));
	if( aOv == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	rc = MbReMatch(pCtx->pVm,pCode,nCapture,zSub,nSub,0,aOv,&nGroup,1);
	if( nArg > 2 ){
		ph7_value *pArray = ph7_context_new_array(pCtx);
		if( rc > 0 ){
			MbRePopulate(pCtx,pArray,zSub,aOv,nGroup,pCode,MBRE_GRP_EREG);
		}
		PH7_VmStoreArgByRef(pCtx->pVm,apArg[2],pArray);
		ph7_context_release_value(pCtx,pArray);
	}
	SyMemBackendFree(&pCtx->pVm->sAllocator,aOv);
	ph7_result_bool(pCtx,rc > 0);
	return PH7_OK;
}
static int PH7_builtin_mb_ereg(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return MbEregCommon(pCtx,nArg,apArg,0);
}
static int PH7_builtin_mb_eregi(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return MbEregCommon(pCtx,nArg,apArg,1);
}
/* mb_ereg_match: the pattern is anchored at the START of the subject, and only
 * there -- it does NOT have to reach the end. */
static int PH7_builtin_mb_ereg_match(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPat,*zSub;
	int nPat,nSub,iSyntax,nGroup = 0,rc;
	sxu32 iOpt,nCapture = 0,*aOv;
	pcre2_code *pCode;

	zPat = ph7_value_to_string(apArg[0],&nPat);
	zSub = ph7_value_to_string(apArg[1],&nSub);
	if( MbReOptArg(pCtx,nArg > 2 ? apArg[2] : 0,&iOpt,&iSyntax) != 0 ){
		return PH7_OK;
	}
	if( !PH7_MbBufferValid(zSub,(sxu32)nSub,pCtx->pVm->iMbReEnc) ){
		ph7_result_bool(pCtx,0);   /* (php asks before the pattern compiles) */
		return PH7_OK;
	}
	pCode = MbReCompile(pCtx,zPat,nPat,iOpt,iSyntax,"mb_ereg_match",&nCapture);
	if( pCode == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	aOv = (sxu32 *)SyMemBackendAlloc(&pCtx->pVm->sAllocator,
		(nCapture + 1) * 2 * sizeof(sxu32));
	if( aOv == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	rc = MbReMatch(pCtx->pVm,pCode,nCapture,zSub,nSub,0,aOv,&nGroup,1);
	/* Anchored: a match that did not begin at offset 0 is not one. */
	ph7_result_bool(pCtx,rc > 0 && aOv[0] == 0);
	SyMemBackendFree(&pCtx->pVm->sAllocator,aOv);
	return PH7_OK;
}
/* Walk a subject one byte-character at a time -- used to step past a zero-width
 * match without splitting a UTF-8 sequence down the middle. */
/* A port of php's mb_split() loop. The limit is read as php's unsigned count:
 * a positive limit allows limit-1 cuts, 0 and 1 allow none, a negative one is
 * no limit. A match ending past the cursor cuts the piece before it -- an
 * EMPTY match too (mb_split('(?=b)','abab') is a,ba,b) -- and moves both the
 * cursor and the piece start to its end; a match ending AT the cursor steps
 * the cursor one BYTE. A match that starts at the very end of the subject is
 * php's "search failure" (a warning, and false). The last piece is whatever
 * is left, "" when nothing is. */
static int MbSplitBody(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPat,*zSub;
	int nPat,nSub,iSyntax,nGroup = 0,rc,bFail = 0;
	sxu32 iOpt,nCapture = 0,*aOv,iPos = 0,iChunk = 0;
	sxu64 nCount = (sxu64)-1;
	pcre2_code *pCode;
	ph7_value *pArray,*pVal;

	zPat = ph7_value_to_string(apArg[0],&nPat);
	zSub = ph7_value_to_string(apArg[1],&nSub);
	if( nArg > 2 ){
		nCount = (sxu64)ph7_value_to_int64(apArg[2]);
	}
	if( nCount > 0 ){
		nCount--;
	}
	if( !PH7_MbBufferValid(zSub,(sxu32)nSub,pCtx->pVm->iMbReEnc) ){
		ph7_result_bool(pCtx,0);   /* (php asks before the pattern compiles) */
		return PH7_OK;
	}
	if( MbReOptArg(pCtx,0,&iOpt,&iSyntax) != 0 ){
		return PH7_OK;
	}
	pCode = MbReCompile(pCtx,zPat,nPat,iOpt,iSyntax,"mb_split",&nCapture);
	if( pCode == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	aOv = (sxu32 *)SyMemBackendAlloc(&pCtx->pVm->sAllocator,
		(nCapture + 1) * 2 * sizeof(sxu32));
	if( aOv == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pArray = ph7_context_new_array(pCtx);
	pVal = ph7_context_new_scalar(pCtx);
	sMbRePin.zSub = zSub;
	sMbRePin.nSub = (sxu32)nSub;
	sMbRePin.bOk = 0;
	while( nCount != 0 && iPos < (sxu32)nSub ){
		rc = MbReMatch(pCtx->pVm,pCode,nCapture,zSub,nSub,iPos,aOv,&nGroup,1);
		if( rc <= 0 ){
			break;
		}
		if( iPos < aOv[1] ){
			if( aOv[0] < (sxu32)nSub && aOv[0] >= iChunk ){
				ph7_value_string(pVal,&zSub[iChunk],(int)(aOv[0] - iChunk));
				ph7_array_add_elem(pArray,0,pVal);
				ph7_value_reset_string_cursor(pVal);
				nCount--;
			}else{
				bFail = 1;
				break;
			}
			iChunk = iPos = aOv[1];
		}else{
			iPos++;
		}
	}
	SyMemBackendFree(&pCtx->pVm->sAllocator,aOv);
	if( bFail ){
		/* (Oniguruma's text for the -2 php reports) */
		ph7_context_release_value(pCtx,pVal);
		ph7_context_release_value(pCtx,pArray);
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"mbregex search failure in mbsplit(): no support in this configuration");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( (sxu32)nSub > iChunk ){
		ph7_value_string(pVal,&zSub[iChunk],nSub - (int)iChunk);
	}else{
		ph7_value_string(pVal,"",0);
	}
	ph7_array_add_elem(pArray,0,pVal);
	ph7_context_release_value(pCtx,pVal);
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
static int PH7_builtin_mb_split(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPin = sMbRePin.zSub;
	sxu32 nPin = sMbRePin.nSub;
	int rc = MbSplitBody(pCtx,nArg,apArg);
	sMbRePin.zSub = zPin;
	sMbRePin.nSub = nPin;
	sMbRePin.bOk = 0;
	return rc;
}
/* php_mb_mbchar_bytes() under the regex encoding: how many bytes the character
 * a lead byte opens takes, by the lead-byte table of the mbstring encoding the
 * regex encoding was NAMED as (SJIS-win and CP932 take 0xF0-0xFF as leads
 * where SJIS does not) -- php steps the replacement by these so a backslash
 * that is the second byte of a SJIS or BIG5 character is no escape. An
 * encoding with no table steps 1, UCS-4 and UTF-32 step 4. */
#define MBRE_CHAR_SINGLE  0
#define MBRE_CHAR_UTF8    1
#define MBRE_CHAR_EUCJP   2
#define MBRE_CHAR_SJIS    3
#define MBRE_CHAR_SJISWIN 4
#define MBRE_CHAR_EUC     5
#define MBRE_CHAR_81FE    6
#define MBRE_CHAR_WCS4    7
static int MbReCharKind(ph7_vm *pVm)
{
	static const struct { const char *zName; int iKind; } aKind[] = {
		{ "EUC-JP", MBRE_CHAR_EUCJP }, { "eucJP-win", MBRE_CHAR_EUCJP },
		{ "EUC-JP-2004", MBRE_CHAR_EUCJP }, { "CP51932", MBRE_CHAR_EUCJP },
		{ "SJIS", MBRE_CHAR_SJIS },
		{ "SJIS-win", MBRE_CHAR_SJISWIN }, { "CP932", MBRE_CHAR_SJISWIN },
		{ "EUC-CN", MBRE_CHAR_EUC }, { "EUC-TW", MBRE_CHAR_EUC }, { "EUC-KR", MBRE_CHAR_EUC },
		{ "BIG-5", MBRE_CHAR_81FE }, { "CP950", MBRE_CHAR_81FE },
		{ "UCS-4", MBRE_CHAR_WCS4 }, { "UCS-4BE", MBRE_CHAR_WCS4 }, { "UCS-4LE", MBRE_CHAR_WCS4 },
		{ "UTF-32", MBRE_CHAR_WCS4 }, { "UTF-32BE", MBRE_CHAR_WCS4 }, { "UTF-32LE", MBRE_CHAR_WCS4 },
	};
	const char *zName;
	sxu32 i;
	if( PH7_MbEncodingIsUtf8(pVm->iMbReEnc) ){
		return MBRE_CHAR_UTF8;
	}
	zName = PH7_MbEncodingCanonical(pVm->iMbReEnc);
	for( i = 0 ; zName && i < SX_ARRAYSIZE(aKind) ; ++i ){
		if( strcmp(zName,aKind[i].zName) == 0 ){
			return aKind[i].iKind;
		}
	}
	return MBRE_CHAR_SINGLE;
}
static int MbReCharBytes(int iKind,unsigned char c)
{
	switch( iKind ){
	case MBRE_CHAR_UTF8:
		return c >= 0xC2 && c <= 0xDF ? 2 : c >= 0xE0 && c <= 0xEF ? 3 : c >= 0xF0 && c <= 0xF4 ? 4 : 1;
	case MBRE_CHAR_EUCJP:
		return c == 0x8E ? 2 : c == 0x8F ? 3 : c >= 0xA1 && c <= 0xFE ? 2 : 1;
	case MBRE_CHAR_SJIS:
		return (c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xEF) ? 2 : 1;
	case MBRE_CHAR_SJISWIN:
		return (c >= 0x81 && c <= 0x9F) || c >= 0xE0 ? 2 : 1;
	case MBRE_CHAR_EUC:
		return c >= 0xA1 && c <= 0xFE ? 2 : 1;
	case MBRE_CHAR_81FE:
		return c >= 0x81 && c <= 0xFE ? 2 : 1;
	case MBRE_CHAR_WCS4:
		return 4;
	default:
		return 1;
	}
}
/* onig_name_to_backref_number(): the group a name reads -- the last of the
 * groups wearing it that took part, else the last of them; -1 for no such name */
static int MbReNameToNumber(pcre2_code *pCode,const char *zName,int nName,
	const sxu32 *aOv,int nGroup)
{
	char zBuf[256];
	PCRE2_SPTR pFirst,pLast,e;
	uint32_t nEntry = 0;
	int iSet = -1,iLast = -1,rc;
	if( nName < 1 || nName >= (int)sizeof(zBuf) ){
		return -1;
	}
	SyMemcpy(zName,zBuf,(sxu32)nName);
	zBuf[nName] = 0;
	if( (int)strlen(zBuf) != nName ){
		return -1;   /* a NUL inside is no name a pattern can declare */
	}
	rc = pcre2_substring_nametable_scan(pCode,(PCRE2_SPTR)zBuf,&pFirst,&pLast);
	if( rc < 0 ){
		return -1;
	}
	pcre2_pattern_info(pCode,PCRE2_INFO_NAMEENTRYSIZE,&nEntry);
	if( pFirst == 0 ){
		return rc < nGroup ? rc : -1;
	}
	for( e = pFirst ; e <= pLast ; e += nEntry ){
		int iNum = (e[0] << 8) | e[1];
		if( iNum >= nGroup ){
			continue;
		}
		if( iNum > iLast ){
			iLast = iNum;
		}
		if( aOv[2*iNum] != SXU32_HIGH && iNum > iSet ){
			iSet = iNum;
		}
	}
	return iSet >= 0 ? iSet : iLast;
}
/* A port of php's mb_regex_substitute(): \0..\9, \k<name>, \k'name' and
 * \k<n>/\k'n'. A numbered reference is left as written once the pattern names
 * a group (Oniguruma captures only named groups then); \k<01> is no number;
 * an unknown group, an empty name or an unclosed one is copied through; a
 * backslash is never an escape for another backslash, so \\1 is a backslash
 * and then group 1. A group that matched nothing adds nothing. */
static void MbReSubstitute(
	SyBlob *pOut,
	const char *zRepl,int nRepl,
	const char *zSub,int nSub,
	const sxu32 *aOv,int nGroup,
	pcre2_code *pCode,int iKind)
{
	const char *p = zRepl,*eos = zRepl + nRepl,*sp;
	uint32_t nNames = 0;
	int bNumbered,no,clen;
	pcre2_pattern_info(pCode,PCRE2_INFO_NAMECOUNT,&nNames);
	bNumbered = nNames == 0;   /* onig_noname_group_capture_is_active() */
	while( p < eos ){
		clen = MbReCharBytes(iKind,(unsigned char)p[0]);
		if( clen != 1 || p[0] != '\\' ){
			if( clen > (int)(eos - p) ){
				clen = (int)(eos - p);
			}
			SyBlobAppend(pOut,p,(sxu32)clen);
			p += clen;
			continue;
		}
		sp = p++;
		if( p == eos || MbReCharBytes(iKind,(unsigned char)p[0]) != 1 ){
			/* a backslash at the end, or before a multibyte character */
			SyBlobAppend(pOut,sp,(sxu32)(p - sp));
			continue;
		}
		no = -1;
		switch( p[0] ){
		case '0':
			no = 0;
			p++;
			break;
		case '1': case '2': case '3': case '4':
		case '5': case '6': case '7': case '8': case '9':
			if( !bNumbered ){
				p++;
				SyBlobAppend(pOut,sp,(sxu32)(p - sp));
				continue;
			}
			no = p[0] - '0';
			p++;
			break;
		case 'k': {
			const char *zName,*zEnd;
			char cDelim;
			int bNum = 1;
			p++;
			clen = p < eos ? MbReCharBytes(iKind,(unsigned char)p[0]) : 1;
			if( p == eos || clen != 1 || (p[0] != '<' && p[0] != '\'') ){
				/* not a backreference delimiter */
				p = (p + clen < eos) ? p + clen : eos;
				SyBlobAppend(pOut,sp,(sxu32)(p - sp));
				continue;
			}
			cDelim = p[0] == '<' ? '>' : '\'';
			zName = zEnd = p + 1;
			while( zEnd < eos ){
				clen = MbReCharBytes(iKind,(unsigned char)zEnd[0]);
				if( clen != 1 ){
					zEnd += clen;
					bNum = 0;
					continue;
				}
				if( zEnd[0] == cDelim ){
					break;
				}
				if( bNum && (zEnd[0] < '0' || zEnd[0] > '9') ){
					bNum = 0;
				}
				zEnd++;
			}
			if( zEnd - zName < 1 || zEnd >= eos ){
				/* empty, or the closing delimiter never came */
				p = (zEnd + 1 < eos) ? zEnd + 1 : eos;
				SyBlobAppend(pOut,sp,(sxu32)(p - sp));
				continue;
			}
			p = zEnd + 1;
			if( bNum ){
				unsigned long long v = 0;
				const char *z;
				if( !bNumbered ){
					SyBlobAppend(pOut,sp,(sxu32)(p - sp));
					continue;
				}
				if( zEnd - zName == 1 ){
					no = zName[0] - '0';
					break;
				}
				if( zName[0] == '0' ){
					break;   /* "01" is not a number: kept as written */
				}
				for( z = zName ; z < zEnd ; ++z ){   /* (int)strtoul() */
					v = v * 10 + (unsigned long long)(z[0] - '0');
					if( v > 0xFFFFFFFFFFFFFFFFull / 10 ){
						v = 0xFFFFFFFFFFFFFFFFull;
						break;
					}
				}
				no = (int)(unsigned int)(v & 0xFFFFFFFFu);
				break;
			}
			no = MbReNameToNumber(pCode,zName,(int)(zEnd - zName),aOv,nGroup);
			break;
		}
		default:
			SyBlobAppend(pOut,sp,(sxu32)(p - sp));
			continue;
		}
		if( no < 0 || no >= nGroup ){
			/* no such group: the escape stays in the output */
			SyBlobAppend(pOut,sp,(sxu32)(p - sp));
			continue;
		}
		if( aOv[2*no] != SXU32_HIGH && aOv[2*no] < aOv[2*no+1] && aOv[2*no+1] <= (sxu32)nSub ){
			SyBlobAppend(pOut,&zSub[aOv[2*no]],aOv[2*no+1] - aOv[2*no]);
		}
	}
}
/* mb_ereg_replace / mb_eregi_replace / mb_ereg_replace_callback */
static int MbEregReplaceBody(ph7_context *pCtx,int nArg,ph7_value **apArg,
	int bCase,int bCallback)
{
	const char *zPat,*zSub,*zRepl = 0;
	const char *zFunc = bCallback ? "mb_ereg_replace_callback"
		: (bCase ? "mb_eregi_replace" : "mb_ereg_replace");
	int nPat,nSub,nRepl = 0,iSyntax,nGroup = 0;
	sxu32 iOpt,nCapture = 0,*aOv,iStart = 0;
	pcre2_code *pCode;
	SyBlob sOut;
	sxi32 rcCb = SXRET_OK;

	zPat = ph7_value_to_string(apArg[0],&nPat);
	if( !bCallback ){
		zRepl = ph7_value_to_string(apArg[1],&nRepl);
	}
	zSub = ph7_value_to_string(apArg[2],&nSub);
	if( !PH7_MbBufferValid(zSub,(sxu32)nSub,pCtx->pVm->iMbReEnc) ){
		/* null, and before the options are read */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	if( MbReOptArg(pCtx,nArg > 3 ? apArg[3] : 0,&iOpt,&iSyntax) != 0 ){
		return PH7_OK;
	}
	if( bCase ){
		iOpt |= MBRE_OPT_IGNORECASE;
	}
	pCode = MbReCompile(pCtx,zPat,nPat,iOpt,iSyntax,zFunc,&nCapture);
	if( pCode == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	aOv = (sxu32 *)SyMemBackendAlloc(&pCtx->pVm->sAllocator,
		(nCapture + 1) * 2 * sizeof(sxu32));
	if( aOv == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	sMbRePin.zSub = zSub;
	sMbRePin.nSub = (sxu32)nSub;
	sMbRePin.bOk = 0;
	while( iStart <= (sxu32)nSub ){
		if( MbReMatch(pCtx->pVm,pCode,nCapture,zSub,nSub,iStart,aOv,&nGroup,1) <= 0 ){
			break;
		}
		if( aOv[0] > iStart ){
			SyBlobAppend(&sOut,&zSub[iStart],aOv[0] - iStart);
		}
		if( bCallback ){
			ph7_value *pMatchArr = ph7_context_new_array(pCtx);
			ph7_value *apCbArg[1];
			ph7_value sResult;
			const char *zCb;
			int nCb;
			MbRePopulate(pCtx,pMatchArr,zSub,aOv,nGroup,pCode,MBRE_GRP_CALLBACK);
			PH7_MemObjInit(pCtx->pVm,&sResult);
			apCbArg[0] = pMatchArr;
			rcCb = PH7_VmCallCallbackByValue(pCtx->pVm,apArg[1],1,apCbArg,&sResult,0);
			if( PH7_CALLBACK_UNWOUND(rcCb) ){
				PH7_MemObjRelease(&sResult);
				ph7_context_release_value(pCtx,pMatchArr);
				SyBlobRelease(&sOut);
				SyMemBackendFree(&pCtx->pVm->sAllocator,aOv);
				return rcCb;
			}
			zCb = ph7_value_to_string(&sResult,&nCb);
			SyBlobAppend(&sOut,zCb,(sxu32)nCb);
			PH7_MemObjRelease(&sResult);
			ph7_context_release_value(pCtx,pMatchArr);
		}else{
			MbReSubstitute(&sOut,zRepl,nRepl,zSub,nSub,aOv,nGroup,pCode,MbReCharKind(pCtx->pVm));
		}
		/* php's cursor rule: a match ending past the cursor moves it there;
		 * one ending AT it -- an empty match there -- carries one BYTE across
		 * (inside a character too) and steps past it. An empty match found
		 * AHEAD of the cursor therefore moves it onto itself, is found again
		 * from there, and is replaced twice: mb_ereg_replace('$','-','a') is
		 * "a--". */
		if( aOv[1] > iStart ){
			iStart = aOv[1];
		}else{
			if( iStart < (sxu32)nSub ){
				SyBlobAppend(&sOut,&zSub[iStart],1);
			}
			iStart++;
		}
	}
	if( iStart < (sxu32)nSub ){
		SyBlobAppend(&sOut,&zSub[iStart],(sxu32)nSub - iStart);
	}
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
	SyMemBackendFree(&pCtx->pVm->sAllocator,aOv);
	return PH7_OK;
}
/* The pin a loop sets lives as long as its call: restore the caller's (a
 * callback's nested replace sets its own) and drop the cache's claim. */
static int MbEregReplaceCommon(ph7_context *pCtx,int nArg,ph7_value **apArg,int bCase,int bCallback)
{
	const char *zPin = sMbRePin.zSub;
	sxu32 nPin = sMbRePin.nSub;
	int rc = MbEregReplaceBody(pCtx,nArg,apArg,bCase,bCallback);
	sMbRePin.zSub = zPin;
	sMbRePin.nSub = nPin;
	sMbRePin.bOk = 0;
	return rc;
}
static int PH7_builtin_mb_ereg_replace(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return MbEregReplaceCommon(pCtx,nArg,apArg,0,0);
}
static int PH7_builtin_mb_eregi_replace(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return MbEregReplaceCommon(pCtx,nArg,apArg,1,0);
}
static int PH7_builtin_mb_ereg_replace_callback(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return MbEregReplaceCommon(pCtx,nArg,apArg,0,1);
}
/* ----- the stateful search ----------------------------------------------
 * mb_ereg_search_init() parks a subject and (optionally) a pattern; each of
 * mb_ereg_search(), _pos() and _regs() runs ONE match from the cursor and
 * leaves it just past what matched, while _getregs(), _getpos() and _setpos()
 * only read and write the state. A call with no subject parked is an Error,
 * and so is one with no pattern -- php checks the pattern first.
 * -------------------------------------------------------------------- */
static void MbReSearchDropRegs(ph7_vm *pVm)
{
	if( pVm->aMbReOv ){
		SyMemBackendFree(&pVm->sAllocator,pVm->aMbReOv);
		pVm->aMbReOv = 0;
	}
	pVm->nMbReOv = 0;
}
/* php compiles a search pattern the moment it is given; one that does not
 * compile leaves the search with NO pattern (search_re = NULL), whatever was
 * parked before. */
static int MbReSearchSetPattern(ph7_context *pCtx,const char *zPat,int nPat,
	sxu32 iOpt,int iSyntax,const char *zFunc)
{
	ph7_vm *pVm = pCtx->pVm;
	sxu32 nCapture = 0;
	char *zCopy;
	if( MbReCompile(pCtx,zPat,nPat,iOpt,iSyntax,zFunc,&nCapture) == 0 ){
		if( pVm->zMbRePat ){
			SyMemBackendFree(&pVm->sAllocator,pVm->zMbRePat);
			pVm->zMbRePat = 0;
			pVm->nMbRePat = 0;
		}
		return -1;
	}
	zCopy = (char *)SyMemBackendAlloc(&pVm->sAllocator,(sxu32)nPat + 1);
	if( zCopy == 0 ){
		return -1;
	}
	SyMemcpy(zPat,zCopy,(sxu32)nPat);
	zCopy[nPat] = 0;
	if( pVm->zMbRePat ){
		SyMemBackendFree(&pVm->sAllocator,pVm->zMbRePat);
	}
	pVm->zMbRePat = zCopy;
	pVm->nMbRePat = (sxu32)nPat;
	pVm->iMbReOptCur = iOpt;
	pVm->iMbReSynCur = (sxu8)iSyntax;
	pVm->iMbReEncCur = (int)pVm->iMbReRow;
	return 0;
}
static int PH7_builtin_mb_ereg_search_init(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	const char *zStr;
	int nStr,iSyntax;
	sxu32 iOpt;
	char *zCopy;

	zStr = ph7_value_to_string(apArg[0],&nStr);
	if( nArg > 1 && !ph7_value_is_null(apArg[1]) ){
		int nPat = 0;
		ph7_value_to_string(apArg[1],&nPat);
		if( nPat == 0 ){
			/* (before the options are read) */
			return PH7_VmThrowException(pCtx,"ValueError",
				"mb_ereg_search_init(): Argument #2 ($pattern) must not be empty");
		}
	}
	if( MbReOptArg(pCtx,nArg > 2 ? apArg[2] : 0,&iOpt,&iSyntax) != 0 ){
		return PH7_OK;
	}
	if( nArg > 1 && !ph7_value_is_null(apArg[1]) ){
		const char *zPat;
		int nPat;
		zPat = ph7_value_to_string(apArg[1],&nPat);
		if( MbReSearchSetPattern(pCtx,zPat,nPat,iOpt,iSyntax,"mb_ereg_search_init") != 0 ){
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
	}
	zCopy = (char *)SyMemBackendAlloc(&pVm->sAllocator,(sxu32)nStr + 1);
	if( zCopy == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	SyMemcpy(zStr,zCopy,(sxu32)nStr);
	zCopy[nStr] = 0;
	if( pVm->zMbReStr ){
		SyMemBackendFree(&pVm->sAllocator,pVm->zMbReStr);
	}
	pVm->zMbReStr = zCopy;
	pVm->nMbReStr = (sxu32)nStr;
	MbReSearchDropRegs(pVm);
	if( PH7_MbBufferValid(zStr,(sxu32)nStr,pVm->iMbReEnc) ){
		pVm->iMbRePos = 0;
		ph7_result_bool(pCtx,1);
	}else{
		/* parked all the same, with the cursor already at its end */
		pVm->iMbRePos = (sxu32)nStr;
		ph7_result_bool(pCtx,0);
	}
	return PH7_OK;
}
/* The one step behind mb_ereg_search(), _pos() and _regs(). Answers 1 on a
 * match (the state now holds its offsets), 0 on no match, and -1 when it
 * already threw. */
static int MbReSearchStep(ph7_context *pCtx,int nArg,ph7_value **apArg,
	const char *zFunc,pcre2_code **ppCode)
{
	ph7_vm *pVm = pCtx->pVm;
	int iSyntax,nGroup = 0,rc;
	sxu32 iOpt,nCapture = 0,*aOv;
	pcre2_code *pCode;

	if( MbReOptArg(pCtx,nArg > 1 ? apArg[1] : 0,&iOpt,&iSyntax) != 0 ){
		return -1;
	}
	/* php lets go of the last match before it reads the pattern */
	MbReSearchDropRegs(pVm);
	if( nArg > 0 && !ph7_value_is_null(apArg[0]) ){
		const char *zPat;
		int nPat;
		zPat = ph7_value_to_string(apArg[0],&nPat);
		if( MbReSearchSetPattern(pCtx,zPat,nPat,iOpt,iSyntax,zFunc) != 0 ){
			return 0;   /* warned; the answer is false */
		}
	}
	if( pVm->zMbRePat == 0 ){
		PH7_VmThrowException(pCtx,"Error","No pattern was provided");
		return -1;
	}
	if( pVm->zMbReStr == 0 ){
		PH7_VmThrowException(pCtx,"Error","No string was provided");
		return -1;
	}
	pCode = MbReCompile(pCtx,pVm->zMbRePat,(int)pVm->nMbRePat,pVm->iMbReOptCur,-1,
		zFunc,&nCapture);
	if( pCode == 0 ){
		return 0;
	}
	MbReSearchDropRegs(pVm);
	if( pVm->iMbRePos > pVm->nMbReStr ){
		return 0;
	}
	aOv = (sxu32 *)SyMemBackendAlloc(&pVm->sAllocator,
		(nCapture + 1) * 2 * sizeof(sxu32));
	if( aOv == 0 ){
		return 0;
	}
	rc = MbReMatch(pVm,pCode,nCapture,pVm->zMbReStr,(int)pVm->nMbReStr,pVm->iMbRePos,
		aOv,&nGroup,0);
	if( rc <= 0 ){
		SyMemBackendFree(&pVm->sAllocator,aOv);
		return 0;
	}
	pVm->aMbReOv = aOv;
	pVm->nMbReOv = nGroup;
	pVm->iMbRePos = aOv[1];
	*ppCode = pCode;
	return 1;
}
static int PH7_builtin_mb_ereg_search(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	pcre2_code *pCode = 0;
	int rc = MbReSearchStep(pCtx,nArg,apArg,"mb_ereg_search",&pCode);
	if( rc < 0 ){
		return PH7_OK;
	}
	ph7_result_bool(pCtx,rc > 0);
	return PH7_OK;
}
static int PH7_builtin_mb_ereg_search_pos(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	pcre2_code *pCode = 0;
	ph7_value *pArray,*pVal;
	int rc = MbReSearchStep(pCtx,nArg,apArg,"mb_ereg_search_pos",&pCode);
	if( rc < 0 ){
		return PH7_OK;
	}
	if( rc == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pArray = ph7_context_new_array(pCtx);
	pVal = ph7_context_new_scalar(pCtx);
	ph7_value_int(pVal,(int)pCtx->pVm->aMbReOv[0]);
	ph7_array_add_intkey_elem(pArray,0,pVal);
	ph7_value_int(pVal,(int)(pCtx->pVm->aMbReOv[1] - pCtx->pVm->aMbReOv[0]));
	ph7_array_add_intkey_elem(pArray,1,pVal);
	ph7_context_release_value(pCtx,pVal);
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
static int PH7_builtin_mb_ereg_search_regs(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	pcre2_code *pCode = 0;
	ph7_value *pArray;
	int rc = MbReSearchStep(pCtx,nArg,apArg,"mb_ereg_search_regs",&pCode);
	if( rc < 0 ){
		return PH7_OK;
	}
	if( rc == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pArray = ph7_context_new_array(pCtx);
	MbRePopulate(pCtx,pArray,pCtx->pVm->zMbReStr,pCtx->pVm->aMbReOv,
		pCtx->pVm->nMbReOv,pCode,MBRE_GRP_SEARCH);
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
static int PH7_builtin_mb_ereg_search_getregs(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_value *pArray;
	pcre2_code *pCode;
	sxu32 nCapture = 0;
	SXUNUSED(nArg); SXUNUSED(apArg);

	if( pVm->nMbReOv < 1 || pVm->zMbReStr == 0 || pVm->zMbRePat == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pCode = MbReCompile(pCtx,pVm->zMbRePat,(int)pVm->nMbRePat,pVm->iMbReOptCur,-1,
		"mb_ereg_search_getregs",&nCapture);
	if( pCode == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pArray = ph7_context_new_array(pCtx);
	MbRePopulate(pCtx,pArray,pVm->zMbReStr,pVm->aMbReOv,pVm->nMbReOv,pCode,MBRE_GRP_SEARCH);
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
static int PH7_builtin_mb_ereg_search_getpos(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	ph7_result_int(pCtx,(int)pCtx->pVm->iMbRePos);
	return PH7_OK;
}
static int PH7_builtin_mb_ereg_search_setpos(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	sxi64 iOff;
	SXUNUSED(nArg);

	iOff = ph7_value_to_int64(apArg[0]);
	/* php measures the offset against the subject that is parked: a negative
	 * one counts back from its end -- and with NONE parked there is nothing to
	 * measure against, so only a non-negative offset is taken, and the next
	 * mb_ereg_search_init() resets it anyway. */
	if( iOff < 0 && pVm->zMbReStr != 0 ){
		iOff += (sxi64)pVm->nMbReStr;
	}
	if( iOff < 0 || (pVm->zMbReStr != 0 && iOff > (sxi64)pVm->nMbReStr) ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"mb_ereg_search_setpos(): Argument #1 ($offset) is out of range");
	}
	pVm->iMbRePos = (sxu32)iOff;
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
static int PH7_builtin_mb_regex_encoding(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	const char *zEnc;
	int nEnc,iName,iRow = 0;

	if( nArg < 1 || ph7_value_is_null(apArg[0]) ){
		ph7_result_string(pCtx,MbReRowOf(pVm)->zNames,-1);
		return PH7_OK;
	}
	zEnc = ph7_value_to_string(apArg[0],&nEnc);
	iName = PH7_MbReEncodingLookup(zEnc,nEnc,&iRow);
	if( iName < 0 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"mb_regex_encoding(): Argument #1 ($encoding) must be a valid encoding, "
			"\"%.*s\" given",nEnc,zEnc);
	}
	pVm->iMbReEnc = iName;
	pVm->iMbReRow = (sxu8)iRow;
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
static int PH7_builtin_mb_regex_set_options(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	char zBuf[16];
	int nBuf;
	const char *zOpt;
	int nOpt,iSyntax;
	sxu32 iOpt = 0;
	unsigned char cBad = 0;

	/* The answer is always the option string as it stood BEFORE this call. */
	nBuf = MbReOptString(MbReOptOf(pVm),MbReSyntaxOf(pVm),zBuf);
	if( nArg < 1 || ph7_value_is_null(apArg[0]) ){
		ph7_result_string(pCtx,zBuf,nBuf);
		return PH7_OK;
	}
	iSyntax = MbReSyntaxOf(pVm);
	zOpt = ph7_value_to_string(apArg[0],&nOpt);
	if( MbReParseOpt(zOpt,nOpt,&iOpt,&iSyntax,&cBad) != 0 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"Option \"%c\" is not supported",(int)cBad);
	}
	pVm->iMbReOpt = iOpt | MBRE_OPT_SET;
	pVm->iMbReSyntax = (sxu8)iSyntax;
	ph7_result_string(pCtx,zBuf,nBuf);
	return PH7_OK;
}
#endif /* PH7_DISABLE_BUILTIN_FUNC */

static const ph7_builtin_func aPcreFunc[] = {
	{ "preg_match",              PH7_builtin_preg_match },
	{ "preg_match_all",          PH7_builtin_preg_match_all },
	{ "preg_replace",            PH7_builtin_preg_replace },
	{ "preg_filter",             PH7_builtin_preg_filter },
	{ "preg_replace_callback",   PH7_builtin_preg_replace_callback },
	{ "preg_replace_callback_array", PH7_builtin_preg_replace_callback_array },
	{ "preg_grep",               PH7_builtin_preg_grep },
	{ "preg_split",              PH7_builtin_preg_split },
	{ "preg_quote",              PH7_builtin_preg_quote },
	{ "preg_last_error",         PH7_builtin_preg_last_error },
	{ "preg_last_error_msg",     PH7_builtin_preg_last_error_msg },
#ifndef PH7_DISABLE_BUILTIN_FUNC
	{ "mb_ereg",                 PH7_builtin_mb_ereg },
	{ "mb_eregi",                PH7_builtin_mb_eregi },
	{ "mb_ereg_match",           PH7_builtin_mb_ereg_match },
	{ "mb_ereg_replace",         PH7_builtin_mb_ereg_replace },
	{ "mb_eregi_replace",        PH7_builtin_mb_eregi_replace },
	{ "mb_ereg_replace_callback",PH7_builtin_mb_ereg_replace_callback },
	{ "mb_split",                PH7_builtin_mb_split },
	{ "mb_ereg_search_init",     PH7_builtin_mb_ereg_search_init },
	{ "mb_ereg_search",          PH7_builtin_mb_ereg_search },
	{ "mb_ereg_search_pos",      PH7_builtin_mb_ereg_search_pos },
	{ "mb_ereg_search_regs",     PH7_builtin_mb_ereg_search_regs },
	{ "mb_ereg_search_getregs",  PH7_builtin_mb_ereg_search_getregs },
	{ "mb_ereg_search_getpos",   PH7_builtin_mb_ereg_search_getpos },
	{ "mb_ereg_search_setpos",   PH7_builtin_mb_ereg_search_setpos },
	{ "mb_regex_encoding",       PH7_builtin_mb_regex_encoding },
	{ "mb_regex_set_options",    PH7_builtin_mb_regex_set_options },
#endif
};

PH7_PRIVATE void PH7_RegisterPcreFunctions(ph7_vm *pVm)
{
	sxu32 n;
	for( n = 0; n < SX_ARRAYSIZE(aPcreFunc); n++ ){
		ph7_create_function(&(*pVm), aPcreFunc[n].zName, aPcreFunc[n].xFunc, 0);
	}
}

/* ===== Constant registration ===== */
#define PCRE_CONST_INT(name, val) \
	static void PcreConst_##name(ph7_value *pVal, void *pUnused){ \
		SXUNUSED(pUnused); ph7_value_int(pVal, val); \
	}

PCRE_CONST_INT(PREG_PATTERN_ORDER,       PHP_PREG_PATTERN_ORDER)
PCRE_CONST_INT(PREG_SET_ORDER,           PHP_PREG_SET_ORDER)
PCRE_CONST_INT(PREG_OFFSET_CAPTURE,      PHP_PREG_OFFSET_CAPTURE)
PCRE_CONST_INT(PREG_UNMATCHED_AS_NULL,   PHP_PREG_UNMATCHED_AS_NULL)
PCRE_CONST_INT(PREG_SPLIT_NO_EMPTY,      PHP_PREG_SPLIT_NO_EMPTY)
PCRE_CONST_INT(PREG_SPLIT_DELIM_CAPTURE, PHP_PREG_SPLIT_DELIM_CAPTURE)
PCRE_CONST_INT(PREG_SPLIT_OFFSET_CAPTURE,PHP_PREG_SPLIT_OFFSET_CAPTURE)
PCRE_CONST_INT(PREG_NO_ERROR,            PHP_PREG_NO_ERROR)
PCRE_CONST_INT(PREG_INTERNAL_ERROR,      PHP_PREG_INTERNAL_ERROR)
PCRE_CONST_INT(PREG_BACKTRACK_LIMIT_ERROR,PHP_PREG_BACKTRACK_LIMIT_ERROR)
PCRE_CONST_INT(PREG_RECURSION_LIMIT_ERROR,PHP_PREG_RECURSION_LIMIT_ERROR)
PCRE_CONST_INT(PREG_GREP_INVERT,         PHP_PREG_GREP_INVERT)
PCRE_CONST_INT(PREG_BAD_UTF8_ERROR,      PHP_PREG_BAD_UTF8_ERROR)
PCRE_CONST_INT(PREG_BAD_UTF8_OFFSET_ERROR,PHP_PREG_BAD_UTF8_OFFSET_ERROR)
PCRE_CONST_INT(PREG_JIT_STACKLIMIT_ERROR,PHP_PREG_JIT_STACKLIMIT_ERROR)

PH7_PRIVATE void PH7_RegisterPcreConstants(ph7_vm *pVm)
{
	ph7_create_constant(&(*pVm), "PREG_PATTERN_ORDER",        PcreConst_PREG_PATTERN_ORDER, 0);
	ph7_create_constant(&(*pVm), "PREG_SET_ORDER",            PcreConst_PREG_SET_ORDER, 0);
	ph7_create_constant(&(*pVm), "PREG_OFFSET_CAPTURE",       PcreConst_PREG_OFFSET_CAPTURE, 0);
	ph7_create_constant(&(*pVm), "PREG_UNMATCHED_AS_NULL",    PcreConst_PREG_UNMATCHED_AS_NULL, 0);
	ph7_create_constant(&(*pVm), "PREG_SPLIT_NO_EMPTY",       PcreConst_PREG_SPLIT_NO_EMPTY, 0);
	ph7_create_constant(&(*pVm), "PREG_GREP_INVERT",          PcreConst_PREG_GREP_INVERT, 0);
	ph7_create_constant(&(*pVm), "PREG_SPLIT_DELIM_CAPTURE",  PcreConst_PREG_SPLIT_DELIM_CAPTURE, 0);
	ph7_create_constant(&(*pVm), "PREG_SPLIT_OFFSET_CAPTURE", PcreConst_PREG_SPLIT_OFFSET_CAPTURE, 0);
	ph7_create_constant(&(*pVm), "PREG_NO_ERROR",             PcreConst_PREG_NO_ERROR, 0);
	ph7_create_constant(&(*pVm), "PREG_INTERNAL_ERROR",       PcreConst_PREG_INTERNAL_ERROR, 0);
	ph7_create_constant(&(*pVm), "PREG_BACKTRACK_LIMIT_ERROR", PcreConst_PREG_BACKTRACK_LIMIT_ERROR, 0);
	ph7_create_constant(&(*pVm), "PREG_RECURSION_LIMIT_ERROR", PcreConst_PREG_RECURSION_LIMIT_ERROR, 0);
	ph7_create_constant(&(*pVm), "PREG_BAD_UTF8_ERROR",       PcreConst_PREG_BAD_UTF8_ERROR, 0);
	ph7_create_constant(&(*pVm), "PREG_BAD_UTF8_OFFSET_ERROR",PcreConst_PREG_BAD_UTF8_OFFSET_ERROR, 0);
	ph7_create_constant(&(*pVm), "PREG_JIT_STACKLIMIT_ERROR", PcreConst_PREG_JIT_STACKLIMIT_ERROR, 0);
}

/*
 * What the PCRE2 this build is LINKED AGAINST says about itself. php publishes the
 * same four as constants and Composer reads PCRE_VERSION on startup (it records
 * the platform's pcre in the lock file's platform requirements), so a missing one
 * stops it before it can load a repository.
 *
 * Asked of the library rather than of its headers: the numbers differ per platform
 * and per build, and pinning a header's idea of them would report a version this
 * binary is not running.
 */
PH7_PRIVATE void PH7_PcreVersionInfo(char *zBuf,int nBuf,int *pMajor,int *pMinor,int *pJit)
{
	int n;
	if( zBuf && nBuf > 0 ){
		zBuf[0] = 0;
		n = pcre2_config(PCRE2_CONFIG_VERSION,zBuf);
		if( n < 0 || n > nBuf ){
			zBuf[0] = 0;
		}
	}
	if( pMajor || pMinor ){
		/* The version string opens `MAJOR.MINOR ` -- php reads its own two numbers
		 * the same way (its macros come from the same string). */
		int iMaj = 0,iMin = 0;
		const char *z = zBuf;
		while( z && *z >= '0' && *z <= '9' ){ iMaj = iMaj*10 + (*z - '0'); z++; }
		if( z && *z == '.' ){
			z++;
			while( *z >= '0' && *z <= '9' ){ iMin = iMin*10 + (*z - '0'); z++; }
		}
		if( pMajor ){ *pMajor = iMaj; }
		if( pMinor ){ *pMinor = iMin; }
	}
	if( pJit ){
		sxu32 nJit = 0;
		*pJit = (pcre2_config(PCRE2_CONFIG_JIT,&nJit) == 0 && nJit != 0) ? 1 : 0;
	}
}

#else
/* Ensure non-empty translation unit when PCRE is disabled (MSVC C4206) */
typedef int vm_pcre_unused;
#endif /* PH7_ENABLE_PCRE */
