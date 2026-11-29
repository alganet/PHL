/**
 * SPDX-FileCopyrightText: 1989, 1993 The Regents of the University of California
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
/*
 * glob() -- php 8.5's own matcher, ported.
 *
 * php stopped asking the C library for glob(3) in 8.5: main/php_glob.c is the
 * OpenBSD glob (derived from software contributed to Berkeley by Guido van
 * Rossum), used on every platform, and its rules are what a script sees. A
 * bracket negates with `!` only (`[^a]` is the set of `^` and `a`), the POSIX
 * classes `[[:alpha:]]` are known, a backslash protects the character after it
 * except on Windows (where it is a separator and php forces GLOB_NOESCAPE), a
 * leading dot must be matched literally, braces expand left to right with each
 * alternative sorted on its own, and a pattern with no magic in a segment is
 * looked up rather than listed. The character-class table is Todd C. Miller's
 * public-domain one.
 *
 * What php's glob() never asks for is left out: tilde expansion, the stat cache
 * (GLOB_KEEPSTAT), the readdir limits (GLOB_LIMIT), alternate directory
 * functions, GLOB_APPEND/GLOB_DOOFFS. php's glob() passes no error callback, so
 * a directory that cannot be opened is skipped and GLOB_ERR changes nothing.
 *
 * Directories are listed through the default stream device's own opendir, which
 * opens no stream and so takes no resource number, as php's does not. Paths are
 * stat'ed RAW -- glob() is the one directory reader php does not route through a
 * wrapper, so `file://x` names a directory called `file:`.
 */
#include "ph7int.h"
#if !defined(PH7_DISABLE_BUILTIN_FUNC) && !defined(PH7_DISABLE_DISK_IO)
#include <ctype.h>
#include <stdlib.h>   /* qsort */
#ifndef __WINNT__
#include <sys/types.h>
#include <sys/stat.h>
#endif

/* php's own flag values (main/php_glob.h), which are also its GLOB_* constants */
#define PHL_GLOB_ERR       0x0004
#define PHL_GLOB_MARK      0x0008
#define PHL_GLOB_NOCHECK   0x0010
#define PHL_GLOB_NOSORT    0x0020
#define PHL_GLOB_BRACE     0x0080
#define PHL_GLOB_MAGCHAR   0x0100
#define PHL_GLOB_NOESCAPE  0x1000
#define PHL_GLOB_ONLYDIR   (1<<30)
#define PHL_GLOB_AVAILABLE (PHL_GLOB_BRACE|PHL_GLOB_MARK|PHL_GLOB_NOSORT|PHL_GLOB_NOCHECK \
	|PHL_GLOB_NOESCAPE|PHL_GLOB_ERR|PHL_GLOB_ONLYDIR)
/* ...and its answers */
#define PHL_GLOB_NOSPACE   (-1)
#define PHL_GLOB_NOMATCH   (-3)

/* php's MAXPATHLEN, which is also the pattern buffer glob(3) works in */
#ifdef __WINNT__
#define PHL_GLOB_PATH_MAX 2048
#else
#define PHL_GLOB_PATH_MAX 4096
#endif

#define G_DOT       '.'
#define G_EOS       '\0'
#define G_LBRACKET  '['
#define G_NOT       '!'
#define G_QUESTION  '?'
#define G_QUOTE     '\\'
#define G_RANGE     '-'
#define G_RBRACKET  ']'
#define G_STAR      '*'
#define G_LBRACE    '{'
#define G_RBRACE    '}'
#define G_COMMA     ','
#ifdef __WINNT__
#define G_SEP       '\\'
#define G_IS_SLASH(c) ((c) == '/' || (c) == '\\')
#else
#define G_SEP       '/'
#define G_IS_SLASH(c) ((c) == '/')
#endif

/* A pattern character: the byte in the low half, and two marks above it -- a
 * META character the matcher acts on, and a byte a backslash PROTECTED. */
typedef sxu16 GChar;
#define M_QUOTE    0x8000
#define M_PROTECT  0x4000
#define M_MASK     0xffff
#define M_ASCII    0x00ff
#define G_CHAR(c)  ((GChar)((c)&M_ASCII))
#define G_META(c)  ((GChar)((c)|M_QUOTE))
#define M_ALL      G_META('*')
#define M_END      G_META(']')
#define M_NOT      G_META('!')
#define M_ONE      G_META('?')
#define M_RNG      G_META('-')
#define M_SET      G_META('[')
#define M_CLASS    G_META(':')
#define G_ISMETA(c) (((c)&M_QUOTE) != 0)

/* POSIX character classes (Todd C. Miller, public domain) */
static int GlobIsBlank(int c){ return c == ' ' || c == '\t'; }
static const struct {
	const char *zName;
	int (*xIs)(int);
} aGlobClass[] = {
	{ "alnum", isalnum }, { "alpha", isalpha }, { "blank", GlobIsBlank },
	{ "cntrl", iscntrl }, { "digit", isdigit }, { "graph", isgraph },
	{ "lower", islower }, { "print", isprint }, { "punct", ispunct },
	{ "space", isspace }, { "upper", isupper }, { "xdigit", isxdigit },
};

/* One glob() call's state: the matches found so far, and what reads the disk. */
typedef struct phl_glob phl_glob;
struct phl_glob {
	ph7_context *pCtx;
	const ph7_io_stream *pDev;  /* the default device: its opendir/readdir */
	int iFlags;
	SySet aPath;                /* char* of every match, in the VM allocator */
};

static int GlobStage0(const GChar *zPattern,phl_glob *pGlob);

static const GChar * GlobStrchr(const GChar *z,int c)
{
	do{
		if( *z == c ){
			return z;
		}
	}while( *z++ );
	return 0;
}
/* The pattern characters back to bytes; answers 1 when they do not fit. */
static int GlobToBytes(const GChar *z,char *zBuf,sxu32 nBuf)
{
	while( nBuf-- ){
		if( (*zBuf++ = (char)*z++) == G_EOS ){
			return 0;
		}
	}
	return 1;
}
/* Is there a file (or a dangling link) at zPath: php's lstat(). */
static int GlobLstat(phl_glob *pGlob,const char *zPath,int *pbDir)
{
#ifndef __WINNT__
	struct stat sSt;
	SXUNUSED(pGlob);
	if( lstat(zPath,&sSt) != 0 ){
		return -1;
	}
	*pbDir = S_ISDIR(sSt.st_mode) ? 1 : 0;
	if( !*pbDir && S_ISLNK(sSt.st_mode) && stat(zPath,&sSt) == 0 && S_ISDIR(sSt.st_mode) ){
		*pbDir = 1;   /* a link to a directory is MARKed as one */
	}
	return 0;
#else
	const ph7_vfs *pVfs = pGlob->pCtx->pVm->pEngine->pVfs;
	if( pVfs == 0 || pVfs->xFileExists == 0 || pVfs->xFileExists(zPath) != PH7_OK ){
		return -1;
	}
	*pbDir = pVfs->xIsdir && pVfs->xIsdir(zPath) == PH7_OK;
	return 0;
#endif
}
/* php's stat() test for GLOB_ONLYDIR: a directory, links followed. */
static int GlobIsDir(phl_glob *pGlob,const char *zPath)
{
#ifndef __WINNT__
	struct stat sSt;
	SXUNUSED(pGlob);
	return stat(zPath,&sSt) == 0 && S_ISDIR(sSt.st_mode);
#else
	const ph7_vfs *pVfs = pGlob->pCtx->pVm->pEngine->pVfs;
	return pVfs && pVfs->xIsdir && pVfs->xIsdir(zPath) == PH7_OK;
#endif
}
/* Keep one match. */
static int GlobExtend(phl_glob *pGlob,const GChar *zPath)
{
	ph7_vm *pVm = pGlob->pCtx->pVm;
	const GChar *p;
	char *zCopy;
	sxu32 nLen;
	for( p = zPath ; *p++ ; ){}
	nLen = (sxu32)(p - zPath);
	zCopy = (char *)SyMemBackendAlloc(&pVm->sAllocator,nLen);
	if( zCopy == 0 || GlobToBytes(zPath,zCopy,nLen) ){
		if( zCopy ){
			SyMemBackendFree(&pVm->sAllocator,zCopy);
		}
		return PHL_GLOB_NOSPACE;
	}
	if( SySetPut(&pGlob->aPath,(const void *)&zCopy) != SXRET_OK ){
		SyMemBackendFree(&pVm->sAllocator,zCopy);
		return PHL_GLOB_NOSPACE;
	}
	return 0;
}
/*
 * Does zName match zPat..zPatEnd? Each `*` is an iteration rather than a
 * recursion (Russ Cox's linear algorithm, which php adopted), so a pattern of
 * many stars cannot go quadratic.
 */
static int GlobMatch(const GChar *zName,const GChar *zPat,const GChar *zPatEnd)
{
	int bOk,bNegate;
	GChar c,k;
	const GChar *zNextPat = 0;
	const GChar *zNextName = 0;
loop:
	while( zPat < zPatEnd ){
		c = *zPat++;
		switch( c & M_MASK ){
		case M_ALL:
			while( zPat < zPatEnd && (*zPat & M_MASK) == M_ALL ){
				zPat++;   /* consecutive stars are one */
			}
			if( zPat == zPatEnd ){
				return 1;
			}
			if( *zName == G_EOS ){
				return 0;
			}
			zNextName = zName + 1;
			zNextPat = zPat - 1;
			break;
		case M_ONE:
			if( *zName++ == G_EOS ){
				goto fail;
			}
			break;
		case M_SET:
			bOk = 0;
			if( (k = *zName++) == G_EOS ){
				goto fail;
			}
			if( (bNegate = ((*zPat & M_MASK) == M_NOT)) != 0 ){
				++zPat;
			}
			while( ((c = *zPat++) & M_MASK) != M_END ){
				if( (c & M_MASK) == M_CLASS ){
					GChar iClass = *zPat & M_MASK;
					if( iClass < SX_ARRAYSIZE(aGlobClass) && aGlobClass[iClass].xIs(k) ){
						bOk = 1;
					}
					++zPat;
				}
				if( (*zPat & M_MASK) == M_RNG ){
					if( c <= k && k <= zPat[1] ){
						bOk = 1;
					}
					zPat += 2;
				}else if( c == k ){
					bOk = 1;
				}
			}
			if( bOk == bNegate ){
				goto fail;
			}
			break;
		default:
			if( *zName++ != c ){
				goto fail;
			}
			break;
		}
	}
	if( *zName == G_EOS ){
		return 1;
	}
fail:
	if( zNextName ){
		zPat = zNextPat;
		zName = zNextName;
		goto loop;
	}
	return 0;
}
static int GlobSegments(phl_glob *pGlob,GChar *zPathBuf,GChar *zPathBufLast,GChar *zPathEnd,
	GChar *zPathEndLast,GChar *zPattern,GChar *zPatternLast);
/*
 * List the directory zPathBuf names and, for every entry the segment
 * zPattern..zRest matches, go on with the rest of the pattern below it.
 */
static int GlobDirectory(phl_glob *pGlob,GChar *zPathBuf,GChar *zPathBufLast,GChar *zPathEnd,
	GChar *zPathEndLast,GChar *zPattern,GChar *zRest,GChar *zRestLast)
{
	ph7_context *pCtx = pGlob->pCtx;
	char zBuf[PHL_GLOB_PATH_MAX];
	ph7_value sDummy;
	void *pHandle = 0;
	int rc,iErr = 0;
	if( zPathEnd > zPathEndLast ){
		return 1;
	}
	*zPathEnd = G_EOS;
	if( *zPathBuf == G_EOS ){
		zBuf[0] = '.';
		zBuf[1] = 0;
	}else if( GlobToBytes(zPathBuf,zBuf,sizeof(zBuf)) ){
		return 0;
	}
	if( pGlob->pDev == 0 || pGlob->pDev->xOpenDir == 0 ){
		return 0;
	}
	PH7_MemObjInit(pCtx->pVm,&sDummy);
	rc = pGlob->pDev->xOpenDir(zBuf,&sDummy,&pHandle);
	PH7_MemObjRelease(&sDummy);
	if( rc != PH7_OK ){
		/* php's glob() passes no error callback: a directory that cannot be read
		 * is simply not listed, GLOB_ERR or not. */
		return 0;
	}
	for(;;){
		const unsigned char *zName;
		GChar *zDst;
		int nName = 0,i;
		ph7_result_null(pCtx);
		if( pGlob->pDev->xReadDir(pHandle,pCtx) != PH7_OK ){
			break;
		}
		zName = (const unsigned char *)ph7_value_to_string(pCtx->pRet,&nName);
		/* An initial dot must be matched literally. */
		if( nName > 0 && zName[0] == G_DOT && *zPattern != G_DOT ){
			continue;
		}
		zDst = zPathEnd;
		for( i = 0 ; i < nName && zDst < zPathEndLast ; i++ ){
			*zDst++ = zName[i];
		}
		if( zDst >= zPathEndLast ){
			*zDst = G_EOS;
			iErr = 1;
			break;
		}
		*zDst = G_EOS;
		if( !GlobMatch(zPathEnd,zPattern,zRest) ){
			*zPathEnd = G_EOS;
			continue;
		}
		iErr = GlobSegments(pGlob,zPathBuf,zPathBufLast,zDst,zPathEndLast,zRest,zRestLast);
		if( iErr ){
			break;
		}
	}
	ph7_result_null(pCtx);
	if( pGlob->pDev->xCloseDir ){
		pGlob->pDev->xCloseDir(pHandle);
	}
	return iErr;
}
/*
 * Walk the pattern a segment at a time: a segment with no magic is copied onto
 * the path and looked up, one with magic lists its directory. At the end of the
 * pattern the path is kept if it exists, with GLOB_MARK's separator for a
 * directory.
 */
static int GlobSegments(phl_glob *pGlob,GChar *zPathBuf,GChar *zPathBufLast,GChar *zPathEnd,
	GChar *zPathEndLast,GChar *zPattern,GChar *zPatternLast)
{
	GChar *p,*q;
	int bAnyMeta;
	for( bAnyMeta = 0 ;; ){
		if( *zPattern == G_EOS ){
			char zBuf[PHL_GLOB_PATH_MAX];
			int bDir = 0;
			*zPathEnd = G_EOS;
			if( GlobToBytes(zPathBuf,zBuf,sizeof(zBuf)) || GlobLstat(pGlob,zBuf,&bDir) ){
				return 0;
			}
			if( (pGlob->iFlags & PHL_GLOB_MARK) && zPathEnd[-1] != G_SEP && bDir ){
				if( zPathEnd + 1 > zPathEndLast ){
					return 1;
				}
				*zPathEnd++ = G_SEP;
				*zPathEnd = G_EOS;
			}
			return GlobExtend(pGlob,zPathBuf);
		}
		/* Find the end of the next segment, copied tentatively onto the path. */
		q = zPathEnd;
		p = zPattern;
		while( *p != G_EOS && !G_IS_SLASH(*p) ){
			if( G_ISMETA(*p) ){
				bAnyMeta = 1;
			}
			if( q + 1 > zPathEndLast ){
				return 1;
			}
			*q++ = *p++;
		}
		if( !bAnyMeta ){
			/* no expansion: take the next segment as it is */
			zPathEnd = q;
			zPattern = p;
			while( G_IS_SLASH(*zPattern) ){
				if( zPathEnd + 1 > zPathEndLast ){
					return 1;
				}
				*zPathEnd++ = *zPattern++;
			}
		}else{
			return GlobDirectory(pGlob,zPathBuf,zPathBufLast,zPathEnd,zPathEndLast,
				zPattern,p,zPatternLast);
		}
	}
}
static int GlobCompare(const void *pA,const void *pB)
{
	const unsigned char *a = *(const unsigned char * const *)pA;
	const unsigned char *b = *(const unsigned char * const *)pB;
	while( *a && *a == *b ){
		a++;
		b++;
	}
	return (int)*a - (int)*b;   /* strcmp(): bytes, unsigned */
}
/* A [[:name:]] class at *pzPattern; answers 1 when it is not one, -1 when the
 * name is unknown. */
static int GlobCharClass(const GChar **pzPattern,GChar **pzOut)
{
	const GChar *zPattern = *pzPattern + 1;
	const GChar *zColon;
	sxu32 n,nLen;
	if( (zColon = GlobStrchr(zPattern,':')) == 0 || zColon[1] != ']' ){
		return 1;
	}
	nLen = (sxu32)(zColon - zPattern);
	for( n = 0 ; n < SX_ARRAYSIZE(aGlobClass) ; n++ ){
		const char *zName = aGlobClass[n].zName;
		sxu32 i;
		for( i = 0 ; i < nLen && zName[i] && (GChar)(unsigned char)zName[i] == zPattern[i] ; i++ ){}
		if( i == nLen && zName[i] == 0 ){
			break;
		}
	}
	if( n >= SX_ARRAYSIZE(aGlobClass) ){
		return -1;
	}
	*(*pzOut)++ = M_CLASS;
	*(*pzOut)++ = (GChar)n;
	*pzPattern += nLen + 3;
	return 0;
}
/*
 * Compile one brace-free pattern into match characters, glob it, and sort what
 * it found. With nothing found, GLOB_NOCHECK keeps the pattern itself.
 */
static int GlobStage0(const GChar *zPattern,phl_glob *pGlob)
{
	GChar aBuf[PHL_GLOB_PATH_MAX],aPath[PHL_GLOB_PATH_MAX];
	const GChar *zNext = zPattern;
	GChar *zOut = aBuf;
	sxu32 nBefore = SySetUsed(&pGlob->aPath);
	int c,rc;
	while( (c = *zNext++) != G_EOS ){
		switch( c ){
		case G_LBRACKET:
			c = *zNext;
			/* php 8.5.13 (#24422), not OpenBSD's: like fnmatch(), a leading
			 * '^' negates the bracket expression as '!' does */
			if( c == '^' ){
				c = G_NOT;
			}
			if( c == G_NOT ){
				++zNext;
			}
			if( *zNext == G_EOS || GlobStrchr(zNext + 1,G_RBRACKET) == 0 ){
				*zOut++ = G_LBRACKET;
				if( c == G_NOT ){
					--zNext;
				}
				break;
			}
			*zOut++ = M_SET;
			if( c == G_NOT ){
				*zOut++ = M_NOT;
			}
			c = *zNext++;
			do{
				if( c == G_LBRACKET && *zNext == ':' ){
					int iErr;
					do{
						iErr = GlobCharClass(&zNext,&zOut);
						if( iErr ){
							break;
						}
						c = *zNext++;
					}while( c == G_LBRACKET && *zNext == ':' );
					if( iErr == -1 && !(pGlob->iFlags & PHL_GLOB_NOCHECK) ){
						return PHL_GLOB_NOMATCH;
					}
					if( c == G_RBRACKET ){
						break;
					}
				}
				*zOut++ = G_CHAR(c);
				if( *zNext == G_RANGE && (c = zNext[1]) != G_RBRACKET ){
					*zOut++ = M_RNG;
					*zOut++ = G_CHAR(c);
					zNext += 2;
				}
			}while( (c = *zNext++) != G_RBRACKET );
			pGlob->iFlags |= PHL_GLOB_MAGCHAR;
			*zOut++ = M_END;
			break;
		case G_QUESTION:
			pGlob->iFlags |= PHL_GLOB_MAGCHAR;
			*zOut++ = M_ONE;
			break;
		case G_STAR:
			pGlob->iFlags |= PHL_GLOB_MAGCHAR;
			/* adjacent stars collapse, so they cannot go exponential */
			if( zOut == aBuf || zOut[-1] != M_ALL ){
				*zOut++ = M_ALL;
			}
			break;
		default:
			*zOut++ = G_CHAR(c);
			break;
		}
	}
	*zOut = G_EOS;
	if( aBuf[0] != G_EOS ){
		/* a null pathname is invalid -- POSIX 1003.1 sect. 2.4 */
		rc = GlobSegments(pGlob,aPath,aPath + PHL_GLOB_PATH_MAX - 1,aPath,aPath + PHL_GLOB_PATH_MAX - 1,
			aBuf,aBuf + PHL_GLOB_PATH_MAX - 1);
		if( rc != 0 ){
			return rc;
		}
	}
	if( SySetUsed(&pGlob->aPath) == nBefore ){
		if( pGlob->iFlags & PHL_GLOB_NOCHECK ){
			return GlobExtend(pGlob,zPattern);
		}
		return PHL_GLOB_NOMATCH;
	}
	if( !(pGlob->iFlags & PHL_GLOB_NOSORT) ){
		char **azPath = (char **)SySetBasePtr(&pGlob->aPath);
		qsort(&azPath[nBefore],SySetUsed(&pGlob->aPath) - nBefore,sizeof(char *),GlobCompare);
	}
	return 0;
}
static int GlobBraces(const GChar *zPattern,phl_glob *pGlob);
/*
 * Expand the brace at zBrace: glob the pattern once per alternative, left to
 * right, each with the rest of the pattern after the closing brace. Unbalanced
 * braces are not braces at all.
 */
static int GlobBraceAt(const GChar *zBrace,const GChar *zPattern,phl_glob *pGlob)
{
	GChar aBuf[PHL_GLOB_PATH_MAX];
	const GChar *pe,*pm,*pl;
	GChar *lm,*ls;
	int i,rv;
	/* copy the part up to the brace */
	for( lm = aBuf, pm = zPattern ; pm != zBrace ; *lm++ = *pm++ ){}
	*lm = G_EOS;
	ls = lm;
	/* find the balanced brace, ignoring everything between [] */
	for( i = 0, pe = ++zBrace ; *pe ; pe++ ){
		if( *pe == G_LBRACKET ){
			for( pm = pe++ ; *pe != G_RBRACKET && *pe != G_EOS ; pe++ ){}
			if( *pe == G_EOS ){
				pe = pm;   /* no closing bracket: just look for the brace */
			}
		}else if( *pe == G_LBRACE ){
			i++;
		}else if( *pe == G_RBRACE ){
			if( i == 0 ){
				break;
			}
			i--;
		}
	}
	if( i != 0 || *pe == G_EOS ){
		return GlobStage0(aBuf,pGlob);
	}
	for( i = 0, pl = pm = zBrace ; pm <= pe ; pm++ ){
		const GChar *pb;
		switch( *pm ){
		case G_LBRACKET:
			for( pb = pm++ ; *pm != G_RBRACKET && *pm != G_EOS ; pm++ ){}
			if( *pm == G_EOS ){
				pm = pb;
			}
			break;
		case G_LBRACE:
			i++;
			break;
		case G_RBRACE:
			if( i ){
				i--;
				break;
			}
			/* FALLTHROUGH */
		case G_COMMA:
			if( i && *pm == G_COMMA ){
				break;
			}
			/* this alternative, then the rest of the pattern after the brace */
			for( lm = ls ; pl < pm ; *lm++ = *pl++ ){}
			for( pl = pe + 1 ; (*lm++ = *pl++) != G_EOS ; ){}
			rv = GlobBraces(aBuf,pGlob);
			if( rv && rv != PHL_GLOB_NOMATCH ){
				return rv;
			}
			pl = pm + 1;
			break;
		default:
			break;
		}
	}
	return 0;
}
static int GlobBraces(const GChar *zPattern,phl_glob *pGlob)
{
	const GChar *zBrace;
	/* a lone {} is find(1)'s, and stays */
	if( zPattern[0] == G_LBRACE && zPattern[1] == G_RBRACE && zPattern[2] == G_EOS ){
		return GlobStage0(zPattern,pGlob);
	}
	if( (zBrace = GlobStrchr(zPattern,G_LBRACE)) != 0 ){
		return GlobBraceAt(zBrace,zPattern,pGlob);
	}
	return GlobStage0(zPattern,pGlob);
}
/*
 * array|false glob(string $pattern, int $flags = 0)
 *  php's ext/standard glob() over its own php_glob(): the matches, sorted unless
 *  GLOB_NOSORT; [] when there are none; false (with a warning) for a flag php
 *  does not know or a pattern too long for its path buffer. GLOB_ONLYDIR keeps
 *  the matches that stat as directories, links followed. The NUL refusal is the
 *  engine's path screen's.
 */
PH7_PRIVATE int PH7_builtin_glob(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	const unsigned char *zPattern;
	GChar aBuf[PHL_GLOB_PATH_MAX];
	ph7_value *pArray,*pItem;
	phl_glob sGlob;
	ph7_int64 iFlags = 0;
	int nPattern = 0,rc,i,bLimit = 0;
	sxu32 n;
	zPattern = (const unsigned char *)ph7_value_to_string(apArg[0],&nPattern);
	if( nArg > 1 ){
		iFlags = ph7_value_to_int64(apArg[1]);
	}
	if( nPattern >= PHL_GLOB_PATH_MAX ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"Pattern exceeds the maximum allowed length of %d characters",PHL_GLOB_PATH_MAX);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( (iFlags & PHL_GLOB_AVAILABLE) != iFlags ){
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,
			"At least one of the passed flags is invalid or not supported on this platform");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	SyZero(&sGlob,sizeof(sGlob));
	sGlob.pCtx = pCtx;
	sGlob.pDev = pVm->pDefStream;
	sGlob.iFlags = (int)(iFlags & ~PHL_GLOB_ONLYDIR);
#ifdef __WINNT__
	/* the backslash is a separator there, never an escape */
	sGlob.iFlags |= PHL_GLOB_NOESCAPE;
#endif
	SySetInit(&sGlob.aPath,&pVm->sAllocator,sizeof(char *));
	/* The pattern's bytes, a backslash PROTECTING the one after it. */
	{
		GChar *zOut = aBuf;
		GChar *zEnd = aBuf + PHL_GLOB_PATH_MAX - 1;
		for( i = 0 ; i < nPattern && zOut < zEnd ; i++ ){
			int c = zPattern[i];
			if( c == G_EOS ){
				break;
			}
			if( c == G_QUOTE && !(sGlob.iFlags & PHL_GLOB_NOESCAPE) ){
				if( i + 1 >= nPattern || zPattern[i+1] == G_EOS ){
					c = G_QUOTE;
				}else{
					c = zPattern[++i];
				}
				*zOut++ = (GChar)(c | M_PROTECT);
			}else{
				*zOut++ = (GChar)c;
			}
		}
		*zOut = G_EOS;
	}
	rc = (sGlob.iFlags & PHL_GLOB_BRACE) ? GlobBraces(aBuf,&sGlob) : GlobStage0(aBuf,&sGlob);
	pArray = 0;
	if( rc == 0 || rc == PHL_GLOB_NOMATCH ){
		char **azPath = (char **)SySetBasePtr(&sGlob.aPath);
		sxu32 nKept = 0;
		pArray = ph7_context_new_array(pCtx);
		pItem = ph7_context_new_scalar(pCtx);
		for( n = 0 ; pArray && pItem && n < SySetUsed(&sGlob.aPath) ; n++ ){
			if( pVm->nBasedirOff == 0 && !PH7_VmBasedirAllows(pVm,azPath[n]) ){
				/* open_basedir drops a match in silence (php_check_open_basedir_ex
				 * without the warning) */
				bLimit = 1;
				continue;
			}
			if( (iFlags & PHL_GLOB_ONLYDIR) && !GlobIsDir(&sGlob,azPath[n]) ){
				continue;
			}
			ph7_value_string(pItem,azPath[n],-1);
			ph7_array_add_elem(pArray,0,pItem);
			ph7_value_reset_string_cursor(pItem);
			nKept++;
		}
		if( bLimit && nKept == 0 ){
			/* ...and when that leaves nothing, the answer is false */
			rc = -1;
		}
	}
	{
		char **azPath = (char **)SySetBasePtr(&sGlob.aPath);
		for( n = 0 ; n < SySetUsed(&sGlob.aPath) ; n++ ){
			SyMemBackendFree(&pVm->sAllocator,azPath[n]);
		}
	}
	SySetRelease(&sGlob.aPath);
	if( rc != 0 && rc != PHL_GLOB_NOMATCH ){
		/* out of room in php's path buffer, or its allocator: false */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( pArray == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
#endif /* !PH7_DISABLE_BUILTIN_FUNC && !PH7_DISABLE_DISK_IO */
