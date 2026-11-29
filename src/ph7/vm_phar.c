/**
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
#ifndef PH7_DISABLE_BUILTIN_FUNC
#include <stdio.h>
#include <stdlib.h> /* realpath, _fullpath, free */
#include <time.h>   /* an entry's modification time, stamped as php stamps it */
#include <errno.h>  /* the ENOENT a url naming no archive leaves for scandir() */
#ifdef PH7_ENABLE_ZLIB
#include <zlib.h>
#endif
#ifdef PH7_ENABLE_OPENSSL
/* php's three OpenSSL signature flavours are a BUILD question: an archive
 * signed with one is refused outright by a php with no ext/openssl, and by
 * this engine without one too. */
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/err.h>
#endif
/*
 * Section:
 *    php's phar extension: an archive that is also a php program.
 * Status:
 *    Stable.
 *
 * A .phar is one file with three parts: a php STUB that runs when the file is
 * executed, a MANIFEST describing what is inside, and the entries' bytes. The
 * stub ends in `__halt_compiler();`, which is what stops php reading the binary
 * behind it as code -- so the whole format rests on that one language feature,
 * and it is why the compiler learned it in the same commit.
 *
 * That shape is the reason this extension matters out of proportion to its
 * size: `composer.phar` and `phpunit.phar` are how nearly everyone actually
 * INSTALLS those two tools, and neither could be run at all without it.
 *
 * WHAT AN ARCHIVE IS HERE. One `phl_phar` per open archive, holding the whole
 * FILE in memory and an entry table over it. php keeps the file open and seeks;
 * this reads it once, which costs the archive's size in memory (6MB for
 * phpunit.phar) and buys a reader that works over any stream the engine can
 * open -- an archive inside another archive included.
 *
 * THREE FORMATS, ONE MODEL. php's Phar reads its own format, ustar TAR and ZIP,
 * and a PharData is the same reader with execution turned off. The three
 * readers below fill the same entry table, so everything above them --- the
 * wrapper, the classes, the iteration -- is written once.
 *
 * WHAT IS REPRODUCED, and where it is worth saying why:
 *
 *   - The MANIFEST, exactly: php's api version, the global and per-entry flag
 *     words, the alias, the serialized metadata (both levels), and the
 *     signature block whose trailing `GBMB` is what says an archive is signed.
 *   - The SIGNATURE is verified on open, as php does with `phar.require_hash`
 *     on: a corrupt archive is refused rather than half-read.
 *   - `phar.readonly`, php's own default, which is why every write door here
 *     answers a refusal until the ini is turned off -- and the refusals are
 *     php's own five different sentences, one per door.
 *   - The dual nature of a Phar OBJECT: it is an archive AND a directory
 *     iterator over its own entries (php's `spl_filesystem_object`), so
 *     `getPath()` answers the archive while `getFilename()` answers whichever
 *     entry the cursor is on.
 *
 * WHAT IS NOT HERE, and why each is honest rather than missing:
 *
 *   - OpenSSL signatures. php refuses them too when its own build has no
 *     openssl (`getSupportedSignatures()` lists what a build can do, and this
 *     one lists the four hashes it has).
 *   - BZ2 compression, for the same reason: `Phar::canCompress(Phar::BZ2)` is
 *     false here exactly as it is in a php built without ext/bz2.
 */
#define PHAR_FORMAT_PHAR 1
#define PHAR_FORMAT_TAR  2
#define PHAR_FORMAT_ZIP  3
/* php's Phar:: class constants, which are also its wire values. */
#define PHAR_C_NONE   0x0000
#define PHAR_C_GZ     0x1000
#define PHAR_C_BZ2    0x2000
#define PHAR_C_MASK   0xF000
/* The manifest's global flags. */
#define PHAR_GF_SIGNED 0x00010000
/* Signature kinds. These are php's Phar::MD5/SHA1/SHA256/SHA512 class constants
 * AND the value written in the trailing block -- one number, two faces. */
#define PHAR_SIG_MD5    1
#define PHAR_SIG_SHA1   2
#define PHAR_SIG_SHA256 3
#define PHAR_SIG_SHA512 4
#define PHAR_SIG_OPENSSL 16
#define PHAR_SIG_OPENSSL_SHA256 17
#define PHAR_SIG_OPENSSL_SHA512 18
/* php's own api version for the archives it writes: 1.1.1 in the class's
 * `apiVersion()`, and 1.1.0 in the manifest word (php stores the api version it
 * WRITES, which is one revision behind the reader's). */
#define PHAR_API_WORD   0x1100
#define PHAR_API_STRING "1.1.1"

typedef struct phl_phar phl_phar;
typedef struct phl_phar_ent phl_phar_ent;
/* One member of an archive. A DIRECTORY entry has no bytes; php writes them for
 * an explicitly-added empty directory and infers every other directory from the
 * names, which is why `is_dir('phar://x.phar/src')` is true in an archive that
 * has no `src` entry at all. */
struct phl_phar_ent {
	SyBlob sName;        /* the name inside the archive, `/`-separated, no leading slash */
	SyBlob sData;        /* the UNCOMPRESSED bytes, filled on first read */
	SyBlob sMeta;        /* php-serialized per-entry metadata, or empty */
	SyBlob sLink;        /* a tar hard or symbolic link's target, as its header
	                      * names it, or empty: reading the entry reads the
	                      * entry it resolves to (PharLinkSource) */
	SyBlob sLinkDir;     /* php's phar_get_link_location() overwrites the link's
	                      * own name with its directory each time it resolves a
	                      * relative target: what that name has become */
	sxu8 bLinkDir;       /* sLinkDir has been seeded from sName */
	char cTarType;       /* the type a tar writer gives it: a link's own ('1',
	                      * '2'), or 0 for a file's or directory's */
	sxu32 nSize;         /* uncompressed length */
	sxu32 nCompSize;     /* stored length */
	sxu32 nCrc;          /* crc32 of the uncompressed bytes */
	sxu32 nFlags;        /* permission bits + the compression nibble */
	sxi64 iTime;         /* modification time */
	sxi64 iOffset;       /* where the stored bytes start in the archive file */
	sxu8 bLoaded;        /* sData holds the bytes */
	sxu8 bDir;           /* an explicit directory entry */
	phl_phar_ent *pNext; /* manifest order */
};
struct phl_phar {
	ph7_vm *pVm;
	SyBlob sPath;        /* the archive file, as the engine resolved it */
	SyBlob sAlias;       /* the alias its manifest carries, or one mapPhar set */
	SyBlob sUrlAlias;    /* the name its urls go by when a later open under another
	                      * alias moved a temporary one: php re-files the archive
	                      * in its alias map, yet getAlias() keeps the first */
	SyBlob sStub;        /* everything before the manifest */
	SyBlob sMeta;        /* php-serialized archive metadata */
	SyBlob sFile;        /* the whole archive, as read */
	SyBlob sSig;         /* the signature bytes, as stored */
	SyBlob sPrivKey;     /* the PEM setSignatureAlgorithm() was handed, for an OpenSSL
	                      * signature -- the only kind that needs a key to WRITE one */
	const char *zSigReason;  /* why a signature check failed, in php's own words */
	int iFormat;
	int iSigType;
	sxu32 nSigCover;     /* a tar's signature covers the file up to its own header */
	sxu32 nSigCdOff;     /* ...and a zip's adds the central directory up to its own */
	sxu32 nSigCdEnd;     /*    record, then the archive comment */
	sxu32 nSigCmtOff,nSigCmtLen;
	int bData;           /* a PharData: never executable */
	int bAliasFromManifest;
	int bTmpAlias;       /* sAlias was handed to an open of an archive that carries
	                      * none: it names the archive for this run, and no writer
	                      * stores it */
	int bNoAlias;        /* a PharData created here: php never gives one an alias,
	                      * not even its path, so getAlias() answers NULL */
	int bSigVerified;
	int bWholeGz;        /* the FILE is gzip-compressed as a whole (`.tar.gz`):
	                      * sFile holds it inflated, and a write deflates it again */    /* the phar reader checked the signature already */
	int bWriteable;      /* php's is_writeable: a constructor (or a write-mode url)
	                      * opened it while it could be written. Its stat masks
	                      * every mode to 0555 until then -- an archive only ever
	                      * READ through a url reports itself read-only */
	int bAliasSealed;    /* ...and one created WITH an alias: php keeps none, yet
	                      * the archive's alias is no longer temporary, so a later
	                      * open in the run that names any alias -- that same one
	                      * included -- is refused */
	int nRef;            /* what is using it: Phar/PharData objects and their
	                      * clones, PharFileInfo objects, and open entry streams
	                      * (php's per-archive refcount). An archive nothing uses
	                      * gives its alias up to the next one that asks */
	sxu32 nApi;
	phl_phar_ent *pFirst,*pLast;
	sxu32 nEnt;
	phl_phar *pNext;     /* the VM's registry chain */
};
/* ------------------------------------------------------------------ */
/* The registry                                                        */
/* ------------------------------------------------------------------ */
static void PharEntFree(ph7_vm *pVm,phl_phar_ent *pEnt)
{
	SyBlobRelease(&pEnt->sName);
	SyBlobRelease(&pEnt->sData);
	SyBlobRelease(&pEnt->sMeta);
	SyBlobRelease(&pEnt->sLink);
	SyBlobRelease(&pEnt->sLinkDir);
	SyMemBackendFree(&pVm->sAllocator,pEnt);
}
static void PharFree(phl_phar *pPhar)
{
	ph7_vm *pVm = pPhar->pVm;
	phl_phar_ent *pEnt = pPhar->pFirst;
	while( pEnt ){
		phl_phar_ent *pNext = pEnt->pNext;
		PharEntFree(pVm,pEnt);
		pEnt = pNext;
	}
	SyBlobRelease(&pPhar->sPath);
	SyBlobRelease(&pPhar->sAlias);
	SyBlobRelease(&pPhar->sUrlAlias);
	SyBlobRelease(&pPhar->sStub);
	SyBlobRelease(&pPhar->sMeta);
	SyBlobRelease(&pPhar->sFile);
	SyBlobRelease(&pPhar->sSig);
	SyBlobRelease(&pPhar->sPrivKey);
	SyMemBackendFree(&pVm->sAllocator,pPhar);
}
/*
 * Every archive this run opened, freed together. php's own cache is per-request
 * and behaves the same way: an archive opened by one request is not the next
 * one's, which for the -S server is the difference between a stale manifest and
 * a fresh read.
 */
static void PharVmSweep(ph7_vm *pVm)
{
	phl_phar *p = (phl_phar *)pVm->pPhars;
	while( p ){
		phl_phar *pNext = p->pNext;
		PharFree(p);
		p = pNext;
	}
	pVm->pPhars = 0;
	SyBlobRelease(&pVm->sPharRunning);
	SyBlobRelease(&pVm->sPharErr);
}
PH7_PRIVATE void PH7_PharVmReset(ph7_vm *pVm)
{
	PharVmSweep(&(*pVm));
	pVm->iPharMung = 0;
	pVm->iServerJit &= 1;
}
PH7_PRIVATE void PH7_PharVmRelease(ph7_vm *pVm)
{
	PharVmSweep(&(*pVm));
}
/* The archive already open under this exact path, or 0. On Windows php
 * unixifies both names before it compares them, so a `\` and a `/` are the same
 * byte here: an archive opened as C:\d/z.tar is the one phar://C:/d/z.tar
 * names, and the url walk that looks for it as written found nothing. */
static int PharPathEqual(const char *zA,const char *zB,int n)
{
#if defined(__WINNT__) || defined(_WIN32)
	int i;
	for( i = 0 ; i < n ; ++i ){
		char a = zA[i] == '\\' ? '/' : zA[i];
		char b = zB[i] == '\\' ? '/' : zB[i];
		if( a != b ){
			return 0;
		}
	}
	return 1;
#else
	return SyMemcmp(zA,zB,(sxu32)n) == 0;
#endif
}
static phl_phar * PharFindByPath(ph7_vm *pVm,const char *zPath,int nPath)
{
	phl_phar *p;
	for( p = (phl_phar *)pVm->pPhars ; p ; p = p->pNext ){
		if( (int)SyBlobLength(&p->sPath) == nPath
		 && PharPathEqual((const char *)SyBlobData(&p->sPath),zPath,nPath) ){
			return p;
		}
	}
	return 0;
}
/* ...or under this alias, which is what `phar://composer.phar/bin/composer`
 * names once the stub has run `Phar::mapPhar('composer.phar')`. */
static phl_phar * PharFindByAlias(ph7_vm *pVm,const char *zAlias,int nAlias)
{
	phl_phar *p;
	if( nAlias < 1 ){
		return 0;
	}
	for( p = (phl_phar *)pVm->pPhars ; p ; p = p->pNext ){
		const SyBlob *pName = SyBlobLength(&p->sUrlAlias) > 0 ? &p->sUrlAlias : &p->sAlias;
		if( (int)SyBlobLength(pName) == nAlias
		 && SyMemcmp(SyBlobData(pName),zAlias,(sxu32)nAlias) == 0 ){
			return p;
		}
	}
	return 0;
}
/*
 * The name an entry is looked up under. php normalizes a phar path before it
 * looks: `bin/../src/bootstrap.php` IS `src/bootstrap.php` inside the archive,
 * and every real stub relies on it -- composer's `require __DIR__.'/../src/…'`
 * is exactly that shape, since __DIR__ inside an archive is a phar:// url.
 */
/* php unixifies a Windows url's separators before it walks it, the entry
 * part included (phar_split_fname), so `\` separates there as `/` does. */
#ifdef __WINNT__
#define PHAR_SPLIT_SEP(c) ((c) == '/' || (c) == '\\')
#else
#define PHAR_SPLIT_SEP(c) ((c) == '/')
#endif
static void PharNormalize(const char *zIn,int nIn,SyBlob *pOut)
{
	int i = 0;
	SyBlobReset(pOut);
	while( i < nIn ){
		int nSeg;
		while( i < nIn && PHAR_SPLIT_SEP(zIn[i]) ){
			i++;
		}
		nSeg = 0;
		while( i + nSeg < nIn && !PHAR_SPLIT_SEP(zIn[i+nSeg]) ){
			nSeg++;
		}
		if( nSeg == 0 ){
			break;
		}
		if( nSeg == 1 && zIn[i] == '.' ){
			i += nSeg;
			continue;
		}
		if( nSeg == 2 && zIn[i] == '.' && zIn[i+1] == '.' ){
			/* Step back over the last segment kept, if any. */
			sxu32 n = SyBlobLength(pOut);
			while( n > 0 && ((const char *)SyBlobData(pOut))[n-1] != '/' ){
				n--;
			}
			pOut->nByte = n > 0 ? n - 1 : 0;
			i += nSeg;
			continue;
		}
		if( SyBlobLength(pOut) > 0 ){
			SyBlobAppend(pOut,"/",1);
		}
		SyBlobAppend(pOut,&zIn[i],(sxu32)nSeg);
		i += nSeg;
	}
}
/* The manifest row spelled exactly so -- php's own hash lookup, which the
 * ArrayAccess doors ask with the caller's name as given. */
static phl_phar_ent * PharFindName(phl_phar *pPhar,const char *zName,int nName)
{
	phl_phar_ent *p;
	for( p = pPhar->pFirst ; p ; p = p->pNext ){
		if( (int)SyBlobLength(&p->sName) == nName
		 && SyMemcmp(SyBlobData(&p->sName),zName,(sxu32)nName) == 0 ){
			return p;
		}
	}
	return 0;
}
static phl_phar_ent * PharFindEnt(phl_phar *pPhar,const char *zName,int nName)
{
	phl_phar_ent *pEnt;
	SyBlob sNorm;
	SyBlobInit(&sNorm,&pPhar->pVm->sAllocator);
	PharNormalize(zName,nName,&sNorm);
	pEnt = PharFindName(pPhar,(const char *)SyBlobData(&sNorm),(int)SyBlobLength(&sNorm));
	SyBlobRelease(&sNorm);
	return pEnt;
}
/* Is this exact name a directory only the entry names IMPLY -- php's
 * `virtual_dirs` table, which holds every proper prefix of every entry name? */
static int PharIsImpliedDir(phl_phar *pPhar,const char *zName,int nName)
{
	phl_phar_ent *p;
	if( nName < 1 ){
		return 0;
	}
	for( p = pPhar->pFirst ; p ; p = p->pNext ){
		const char *z = (const char *)SyBlobData(&p->sName);
		if( (int)SyBlobLength(&p->sName) > nName && z[nName] == '/'
		 && SyMemcmp(z,zName,(sxu32)nName) == 0 ){
			return 1;
		}
	}
	return 0;
}
/* php's `.phar` test: the archive's own magic directory, or anything in it. */
static int PharIsMagicName(const char *zName,int nName)
{
	if( nName > 0 && zName[0] == '/' ){
		zName++;
		nName--;
	}
	if( nName < 5 || SyMemcmp(zName,".phar",5) != 0 ){
		return 0;
	}
	return nName == 5 || zName[5] == '/' || zName[5] == '\\';
}
/* How many bytes the well-formed UTF-8 character at z is, or 0 when it is not
 * one php's path scanner accepts: control bytes below 0x1A never are. */
static int PharPathCharLen(const unsigned char *z,int n)
{
	unsigned char c = z[0];
	int nSeq,i;
	unsigned char lo = 0x80,hi = 0xBF;
	if( c >= 0x1A && c <= 0x7F ){
		return 1;
	}
	if( c >= 0xC2 && c <= 0xDF ){
		nSeq = 2;
	}else if( c >= 0xE0 && c <= 0xEF ){
		nSeq = 3;
		if( c == 0xE0 ) lo = 0xA0;
		if( c == 0xED ) hi = 0x9F;
	}else if( c >= 0xF0 && c <= 0xF4 ){
		nSeq = 4;
		if( c == 0xF0 ) lo = 0x90;
		if( c == 0xF4 ) hi = 0x8F;
	}else{
		return 0;
	}
	if( n < nSeq || z[1] < lo || z[1] > hi ){
		return 0;
	}
	for( i = 2 ; i < nSeq ; ++i ){
		if( z[i] < 0x80 || z[i] > 0xBF ){
			return 0;
		}
	}
	return nSeq;
}
/*
 * php's check of a name before it looks one up (phar_path_check): the reason the
 * name can never be an entry, or 0. An accepted name loses one leading `/`, and
 * a `?` ends it.
 */
static const char * PharPathCheck(const char **pzName,int *pnName)
{
	const unsigned char *z = (const unsigned char *)*pzName;
	int n = *pnName,i = 0,nSeq;
	if( n == 1 && z[0] == '.' ){
		return "current directory reference";
	}
	if( n == 2 && z[0] == '.' && z[1] == '.' ){
		return "upper directory reference";
	}
	while( i < n ){
		switch( z[i] ){
		case '/':
			if( i + 1 < n && z[i+1] == '/' ){
				return "double slash";
			}
			if( i + 2 < n && z[i+1] == '.' && z[i+2] == '.' && (i + 3 == n || z[i+3] == '/') ){
				return "upper directory reference";
			}
			if( i + 1 < n && z[i+1] == '.' && (i + 2 == n || z[i+2] == '/') ){
				return "current directory reference";
			}
			break;
		case '\\':
			return "back-slash";
		case '*':
			return "star";
		case '?':
			n = i;
			continue;
		default:
			break;
		}
		if( i >= n ){
			break;
		}
		nSeq = PharPathCharLen(&z[i],n - i);
		if( nSeq == 0 ){
			return "illegal character";
		}
		i += nSeq;
	}
	if( n > 0 && z[0] == '/' ){
		(*pzName)++;
		n--;
	}
	*pnName = n;
	return 0;
}
/* Is this name a DIRECTORY in the archive -- an entry of its own, or the prefix
 * of one? php infers the second kind, which is why every archive has directories
 * its manifest never mentions. */
static int PharIsDir(phl_phar *pPhar,const char *zName,int nName)
{
	phl_phar_ent *pEnt;
	SyBlob sNorm;
	int bAnswer = 0;
	SyBlobInit(&sNorm,&pPhar->pVm->sAllocator);
	PharNormalize(zName,nName,&sNorm);
	zName = (const char *)SyBlobData(&sNorm);
	nName = (int)SyBlobLength(&sNorm);
	if( nName < 1 ){
		SyBlobRelease(&sNorm);
		return 1;   /* the archive root */
	}
	for( pEnt = pPhar->pFirst ; pEnt ; pEnt = pEnt->pNext ){
		const char *z = (const char *)SyBlobData(&pEnt->sName);
		sxu32 n = SyBlobLength(&pEnt->sName);
		if( pEnt->bDir && (int)n == nName && SyMemcmp(z,zName,(sxu32)nName) == 0 ){
			bAnswer = 1;
			break;
		}
		if( (int)n > nName && z[nName] == '/' && SyMemcmp(z,zName,(sxu32)nName) == 0 ){
			bAnswer = 1;
			break;
		}
	}
	SyBlobRelease(&sNorm);
	return bAnswer;
}
/* ------------------------------------------------------------------ */
/* Reading the file                                                    */
/* ------------------------------------------------------------------ */
/* Drop the last byte of a blob: the trailing `/` that marks a directory entry
 * in every one of the three formats. */
static void PharChopSlash(SyBlob *pBlob)
{
	if( SyBlobLength(pBlob) > 0 ){
		pBlob->nByte--;
	}
}
static sxu32 PharGet32(const unsigned char *z)
{
	return (sxu32)z[0] | ((sxu32)z[1] << 8) | ((sxu32)z[2] << 16) | ((sxu32)z[3] << 24);
}
static sxu32 PharGet16(const unsigned char *z)
{
	return (sxu32)z[0] | ((sxu32)z[1] << 8);
}
/* php stores the manifest's api version MSB first, alone among its fields. */
static sxu32 PharGet16BE(const unsigned char *z)
{
	return ((sxu32)z[0] << 8) | (sxu32)z[1];
}
/*
 * Where the manifest starts: php looks for the halt token and then steps over
 * an optional ` ?>` and ONE line ending, which is what its own writer emits.
 * A file with no token at all is not a phar-format archive.
 */
static int PharFindManifest(const unsigned char *zFile,sxu32 nFile,sxu32 *pnOff)
{
	static const char zTok[] = "__HALT_COMPILER();";
	sxu32 nTok = (sxu32)sizeof(zTok)-1;
	sxu32 i;
	for( i = 0 ; i + nTok <= nFile ; ++i ){
		if( zFile[i] != '_' ){
			continue;
		}
		if( SyStrnicmp((const char *)&zFile[i],zTok,nTok) != 0 ){
			continue;
		}
		/* The token's END: what follows it is PharParsePhar's to read. */
		*pnOff = i + nTok;
		return 1;
	}
	return 0;
}
static phl_phar_ent * PharNewEnt(phl_phar *pPhar,const char *zName,int nName)
{
	ph7_vm *pVm = pPhar->pVm;
	phl_phar_ent *pEnt = (phl_phar_ent *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(phl_phar_ent));
	if( pEnt == 0 ){
		return 0;
	}
	SyZero(pEnt,sizeof(*pEnt));
	SyBlobInit(&pEnt->sName,&pVm->sAllocator);
	SyBlobInit(&pEnt->sData,&pVm->sAllocator);
	SyBlobInit(&pEnt->sMeta,&pVm->sAllocator);
	SyBlobInit(&pEnt->sLink,&pVm->sAllocator);
	SyBlobInit(&pEnt->sLinkDir,&pVm->sAllocator);
	while( nName > 0 && zName[0] == '/' ){
		zName++; nName--;
	}
	SyBlobAppend(&pEnt->sName,zName,(sxu32)nName);
	if( pPhar->pLast ){
		pPhar->pLast->pNext = pEnt;
	}else{
		pPhar->pFirst = pEnt;
	}
	pPhar->pLast = pEnt;
	pPhar->nEnt++;
	return pEnt;
}
/*
 * php's own format. Everything is little-endian but the api version, lengths
 * are unsigned 32-bit, and the per-entry records come first as a block with the
 * stored bytes behind them in the same order.
 */
/*
 * A phar-format refusal, php's way (phar_parse_pharfile): a whole sentence,
 * most of them `internal corruption of phar "<path>" (<reason>)`.
 */
static const char * PharPharRefuse(phl_phar *pPhar,const char *zFmt)
{
	ph7_vm *pVm = pPhar->pVm;
	SyBlobReset(&pVm->sPharErr);
	SyBlobFormat(&pVm->sPharErr,zFmt,(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath));
	SyBlobNullAppend(&pVm->sPharErr);
	return (const char *)SyBlobData(&pVm->sPharErr);
}
#define PHAR_CORRUPT(WHY) PharPharRefuse(pPhar,"internal corruption of phar \"%.*s\" (" WHY ")")
static int PharVerifySignature(phl_phar *pPhar,SyBlob *pHashOut);
static const char * PharSigFailure(phl_phar *pPhar);
#ifdef PH7_ENABLE_ZLIB
static int PharGunzip(const unsigned char *zIn,sxu32 nIn,SyBlob *pOut);
#endif
static int PharParsePhar(phl_phar *pPhar,const unsigned char *zFile,sxu32 nFile,
	sxu32 nHalt,const char **pzErr)
{
	sxu32 nManifest,nFiles,nFlags,nAliasLen,nMetaLen,i,q,nEnd,nOff;
	sxi64 iDataAt;
	sxu32 nApi;
	/* After the token php takes ` ?>` or `\n?>`, then `\r\n` or `\n`; a
	 * `\r` with no `\n` behind it is refused. */
	nOff = nHalt;
	if( nFile - nOff < 3 ){
		*pzErr = PHAR_CORRUPT("truncated manifest at stub end");
		return -1;
	}
	if( (zFile[nOff] == ' ' || zFile[nOff] == '\n') && zFile[nOff+1] == '?' && zFile[nOff+2] == '>' ){
		nOff += 3;
		if( nOff >= nFile ){
			*pzErr = PHAR_CORRUPT("truncated manifest at stub end");
			return -1;
		}
		if( zFile[nOff] == '\r' ){
			if( nOff + 1 >= nFile || zFile[nOff+1] != '\n' ){
				*pzErr = PHAR_CORRUPT("truncated manifest at stub end");
				return -1;
			}
			nOff += 2;
		}else if( zFile[nOff] == '\n' ){
			nOff++;
		}
	}
	if( nFile - nOff < 4 ){
		*pzErr = PHAR_CORRUPT("truncated manifest at manifest length");
		return -1;
	}
	nManifest = PharGet32(&zFile[nOff]);
	if( nManifest > 1048576u * 100 ){
		*pzErr = PharPharRefuse(pPhar,"manifest cannot be larger than 100 MB in phar \"%.*s\"");
		return -1;
	}
	if( nManifest < 18 || nFile - nOff - 4 < nManifest ){
		*pzErr = PHAR_CORRUPT("truncated manifest header");
		return -1;
	}
	q = nOff + 4;
	nEnd = q + nManifest;
	nFiles = PharGet32(&zFile[q]);
	if( nFiles == 0 ){
		*pzErr = PharPharRefuse(pPhar,"in phar \"%.*s\", manifest claims to have zero entries.  Phars must have at least 1 entry");
		return -1;
	}
	nApi = PharGet16BE(&zFile[q+4]);
	if( (nApi & 0xFFF0) < 0x1000 ){
		ph7_vm *pVm = pPhar->pVm;
		SyBlobReset(&pVm->sPharErr);
		SyBlobFormat(&pVm->sPharErr,"phar \"%.*s\" is API version %u.%u.%u, and cannot be processed",
			(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath),
			nApi >> 12,(nApi >> 8) & 0xF,(nApi >> 4) & 0xF);
		SyBlobNullAppend(&pVm->sPharErr);
		*pzErr = (const char *)SyBlobData(&pVm->sPharErr);
		return -1;
	}
	pPhar->nApi = nApi;
	nFlags = PharGet32(&zFile[q+6]);
	q += 10;
	/* The signature's frame is checked before anything else is read. */
	if( nFlags & PHAR_GF_SIGNED ){
		sxu32 nType,nDigest = 0;
		if( nFile < 28 || SyMemcmp(&zFile[nFile-4],"GBMB",4) != 0 ){
			*pzErr = PharPharRefuse(pPhar,"phar \"%.*s\" has a broken signature");
			return -1;
		}
		nType = PharGet32(&zFile[nFile-8]);
		switch( nType ){
		case PHAR_SIG_MD5:    nDigest = 16; break;
		case PHAR_SIG_SHA1:   nDigest = 20; break;
		case PHAR_SIG_SHA256: nDigest = 32; break;
		case PHAR_SIG_SHA512: nDigest = 64; break;
		case PHAR_SIG_OPENSSL:
		case PHAR_SIG_OPENSSL_SHA256:
		case PHAR_SIG_OPENSSL_SHA512: {
			sxu32 nLen = PharGet32(&zFile[nFile-12]);
			if( nLen > nFile - 12 || nFile - 12 - nLen == 0 ){
				*pzErr = PharPharRefuse(pPhar,"phar \"%.*s\" openssl signature could not be read");
				return -1;
			}
			break; }
		default:
			*pzErr = PharPharRefuse(pPhar,"phar \"%.*s\" has a broken or unsupported signature");
			return -1;
		}
		if( nDigest > 0 && nFile < nDigest + 8 ){
			*pzErr = PharPharRefuse(pPhar,"phar \"%.*s\" has a broken signature");
			return -1;
		}
	if( nFlags & PHAR_GF_SIGNED ){
			/* The signature block sits at the very end: the digest, its kind and
			 * `GBMB`. */
			if( nFile >= 8 && SyMemcmp(&zFile[nFile-4],"GBMB",4) == 0 ){
				sxu32 nSigType = PharGet32(&zFile[nFile-8]);
				sxu32 nSigLen = 0;
				pPhar->iSigType = (int)nSigType;
				switch( nSigType ){
				case PHAR_SIG_MD5:    nSigLen = 16; break;
				case PHAR_SIG_SHA1:   nSigLen = 20; break;
				case PHAR_SIG_SHA256: nSigLen = 32; break;
				case PHAR_SIG_SHA512: nSigLen = 64; break;
				case PHAR_SIG_OPENSSL:
				case PHAR_SIG_OPENSSL_SHA256:
				case PHAR_SIG_OPENSSL_SHA512:
					/* An RSA signature is as wide as the key, so its block carries
					 * its own LENGTH: `<signature><uint32 len><uint32 flags>GBMB`.
					 * That is four bytes more than every hash block, and reading it
					 * as one is how an OpenSSL-signed archive used to be accepted
					 * with no verification at all. */
					if( nFile >= 12 ){
						sxu32 nDeclared = PharGet32(&zFile[nFile-12]);
						if( nDeclared > 0 && nDeclared <= 65536 && nFile >= nDeclared + 12 ){
							SyBlobAppend(&pPhar->sSig,&zFile[nFile-12-nDeclared],nDeclared);
						}
					}
					nSigLen = 0;
					break;
				default: break;
				}
				if( nSigLen > 0 && nFile >= nSigLen + 8 ){
					SyBlobAppend(&pPhar->sSig,&zFile[nFile-8-nSigLen],nSigLen);
				}
			}
		}
		/* ...and verified before anything is read from the manifest: an
		 * archive tampered with is a signature failure, whatever else broke. */
		pPhar->iFormat = PHAR_FORMAT_PHAR;
		if( PharVerifySignature(pPhar,0) != 0 ){
			*pzErr = PharSigFailure(pPhar);
			return -1;
		}
		pPhar->bSigVerified = 1;
	}else if( PH7_VmIniGetBool(pPhar->pVm,"phar.require_hash",1) ){
		*pzErr = PharPharRefuse(pPhar,"phar \"%.*s\" does not have a signature");
		return -1;
	}
	if( nEnd - q < 4 ){
		*pzErr = PHAR_CORRUPT("truncated manifest header");
		return -1;
	}
	nAliasLen = PharGet32(&zFile[q]);
	q += 4;
	if( nAliasLen > nEnd - q ){
		*pzErr = PHAR_CORRUPT("buffer overrun");
		return -1;
	}
	if( nManifest - 18 < nAliasLen ){
		*pzErr = PHAR_CORRUPT("truncated manifest header");
		return -1;
	}
	if( nAliasLen > 0 ){
		SyBlobAppend(&pPhar->sAlias,&zFile[q],nAliasLen);
		pPhar->bAliasFromManifest = 1;
	}
	q += nAliasLen;
	if( nFiles > (nManifest - 18 - nAliasLen) / 21 ){
		*pzErr = PHAR_CORRUPT("too many manifest entries for size of manifest");
		return -1;
	}
	if( nEnd - q < 4 ){
		*pzErr = PHAR_CORRUPT("truncated manifest header");
		return -1;
	}
	nMetaLen = PharGet32(&zFile[q]);
	q += 4;
	if( nMetaLen > nEnd - q ){
		*pzErr = PHAR_CORRUPT("trying to read past buffer end");
		return -1;
	}
	if( nMetaLen > 0 ){
		SyBlobAppend(&pPhar->sMeta,&zFile[q],nMetaLen);
	}
	q += nMetaLen;
	/* The entry records, then their bytes in the same order. Every bound is a
	 * REMAINDER against the manifest's end: the lengths come out of the file.
	 * php does not hold an entry's BYTES against the file here -- a short one
	 * is refused when it is read. */
	iDataAt = (sxi64)nOff + 4 + nManifest;
	for( i = 0 ; i < nFiles ; ++i ){
		phl_phar_ent *pEnt;
		sxu32 nNameLen,nEntMeta;
		if( nEnd - q < 28 ){
			*pzErr = PHAR_CORRUPT("truncated manifest entry");
			return -1;
		}
		nNameLen = PharGet32(&zFile[q]);
		q += 4;
		if( nNameLen == 0 ){
			*pzErr = PharPharRefuse(pPhar,"zero-length filename encountered in phar \"%.*s\"");
			return -1;
		}
		if( nNameLen > nEnd - q - 24 ){
			*pzErr = PHAR_CORRUPT("truncated manifest entry");
			return -1;
		}
		pEnt = PharNewEnt(pPhar,(const char *)&zFile[q],(int)nNameLen);
		if( pEnt == 0 ){
			*pzErr = PHAR_CORRUPT("out of memory");
			return -1;
		}
		q += nNameLen;
		pEnt->nSize = PharGet32(&zFile[q]);
		pEnt->iTime = (sxi64)PharGet32(&zFile[q+4]);
		pEnt->nCompSize = PharGet32(&zFile[q+8]);
		pEnt->nCrc = PharGet32(&zFile[q+12]);
		pEnt->nFlags = PharGet32(&zFile[q+16]);
		nEntMeta = PharGet32(&zFile[q+20]);
		q += 24;
		if( nEntMeta > nEnd - q ){
			*pzErr = PHAR_CORRUPT("truncated manifest entry");
			return -1;
		}
		if( nEntMeta > 0 ){
			SyBlobAppend(&pEnt->sMeta,&zFile[q],nEntMeta);
		}
		q += nEntMeta;
		pEnt->iOffset = iDataAt;
		iDataAt += pEnt->nCompSize;
		if( (pEnt->nFlags & PHAR_C_MASK) == 0 && pEnt->nSize != pEnt->nCompSize ){
			*pzErr = PHAR_CORRUPT("compressed and uncompressed size does not match for uncompressed entry");
			return -1;
		}
		/* php marks a directory entry by a trailing slash in its NAME. */
		if( SyBlobLength(&pEnt->sName) > 0 ){
			char *zN = (char *)SyBlobData(&pEnt->sName);
			sxu32 nN = SyBlobLength(&pEnt->sName);
			if( zN[nN-1] == '/' ){
				pEnt->bDir = 1;
				PharChopSlash(&pEnt->sName);
			}
		}
	}
	SyBlobAppend(&pPhar->sStub,zFile,nOff);
	pPhar->iFormat = PHAR_FORMAT_PHAR;
	return 0;
}
#ifdef PH7_ENABLE_OPENSSL
/*
 * An RSA signature over the archive, verified against the key in
 * `<archive>.pubkey`. php's three flavours differ only in the digest: 16 is
 * SHA-1, 17 SHA-256, 18 SHA-512.
 *
 * The failure REASONS are php's own two sentences and the caller prints them
 * verbatim: a key file that is missing or will not parse is `openssl public
 * key could not be read`, and a signature that does not check out is `broken
 * openssl signature` -- not the plain `broken signature` the hash algorithms
 * give.
 */
static const char * PharOpenSslReason(phl_phar *pPhar,sxu32 nCovered)
{
	SyBlob sKey;
	BIO *pBio = 0;
	EVP_PKEY *pKey = 0;
	EVP_MD_CTX *pMdCtx = 0;
	const EVP_MD *pMd;
	const char *zReason = "openssl public key could not be read";
	int nPath = (int)SyBlobLength(&pPhar->sPath);
	char *zPub;
	SyBlobInit(&sKey,&pPhar->pVm->sAllocator);
	zPub = (char *)SyMemBackendAlloc(&pPhar->pVm->sAllocator,(sxu32)(nPath + 8));
	if( zPub == 0 ){
		SyBlobRelease(&sKey);
		return zReason;
	}
	SyMemcpy(SyBlobData(&pPhar->sPath),zPub,(sxu32)nPath);
	SyMemcpy(".pubkey",&zPub[nPath],sizeof(".pubkey"));
	{
		/* Read the key file the way the ARCHIVE was read -- through the engine's
		 * stream layer, so a phar inside a userland wrapper finds its key. */
		const char *zTarget = zPub;
		const ph7_io_stream *pStream = PH7_VmGetStreamDevice(pPhar->pVm,&zTarget,nPath + 7);
		void *pHandle = pStream ? PH7_StreamOpenHandle(pPhar->pVm,pStream,zTarget,
			PH7_IO_OPEN_RDONLY,FALSE,0,FALSE,0,0) : 0;
		if( pHandle ){
			PH7_StreamReadWholeFile(pHandle,pStream,&sKey);
			PH7_StreamCloseHandle(pStream,pHandle);
		}
	}
	SyMemBackendFree(&pPhar->pVm->sAllocator,zPub);
	if( SyBlobLength(&sKey) > 0 ){
		pBio = BIO_new_mem_buf(SyBlobData(&sKey),(int)SyBlobLength(&sKey));
		if( pBio ){
			pKey = PEM_read_bio_PUBKEY(pBio,0,0,0);
			BIO_free(pBio);
		}
	}
	ERR_clear_error();
	if( pKey == 0 ){
		SyBlobRelease(&sKey);
		return zReason;
	}
	switch( pPhar->iSigType ){
		case PHAR_SIG_OPENSSL_SHA256: pMd = EVP_sha256(); break;
		case PHAR_SIG_OPENSSL_SHA512: pMd = EVP_sha512(); break;
		default:                      pMd = EVP_sha1();   break;
	}
	pMdCtx = EVP_MD_CTX_new();
	zReason = "broken openssl signature";
	if( pMdCtx && EVP_DigestVerifyInit(pMdCtx,0,pMd,0,pKey) == 1
	 && EVP_DigestVerify(pMdCtx,(const unsigned char *)SyBlobData(&pPhar->sSig),
			(size_t)SyBlobLength(&pPhar->sSig),
			(const unsigned char *)SyBlobData(&pPhar->sFile),(size_t)nCovered) == 1 ){
		zReason = 0;
	}
	ERR_clear_error();
	if( pMdCtx ){ EVP_MD_CTX_free(pMdCtx); }
	EVP_PKEY_free(pKey);
	SyBlobRelease(&sKey);
	return zReason;
}
static int PharVerifyOpenSsl(phl_phar *pPhar,sxu32 nCovered,SyBlob *pHashOut)
{
	const char *zReason;
	if( SyBlobLength(&pPhar->sSig) < 1 ){
		pPhar->zSigReason = "broken openssl signature";
		return -1;
	}
	zReason = PharOpenSslReason(pPhar,nCovered);
	if( zReason ){
		pPhar->zSigReason = zReason;
		return -1;
	}
	if( pHashOut ){
		/* getSignature()'s `hash` for an OpenSSL archive is the SIGNATURE
		 * itself, hex-uppercased -- not a digest of anything. */
		SyBlobAppend(pHashOut,SyBlobData(&pPhar->sSig),SyBlobLength(&pPhar->sSig));
	}
	return 0;
}
#endif /* PH7_ENABLE_OPENSSL */
/*
 * php's name for a signature ALGORITHM inside a diagnostic, which is not the
 * one `getSignature()` reports: the message says `SHA512` where the array says
 * `SHA-512`.
 */
static const char * PharSigAlgoName(int iSig)
{
	switch( iSig ){
		case PHAR_SIG_MD5:            return "MD5";
		case PHAR_SIG_SHA1:           return "SHA1";
		case PHAR_SIG_SHA256:         return "SHA256";
		case PHAR_SIG_SHA512:         return "SHA512";
		case PHAR_SIG_OPENSSL:
		case PHAR_SIG_OPENSSL_SHA256:
		case PHAR_SIG_OPENSSL_SHA512: return "openssl";
		default:                      return "Unknown";
	}
}
/*
 * Everything after the archive's name in php's refusal. It is assembled into
 * the VM's own `sPharErr` rather than the record's storage, because the caller
 * FREES the record and then prints this -- the same lifetime trap the wrapper's
 * open-failure sentence records.
 */
static const char * PharSigFailure(phl_phar *pPhar)
{
	ph7_vm *pVm = pPhar->pVm;
	SyBlobReset(&pVm->sPharErr);
	if( pPhar->iFormat == PHAR_FORMAT_TAR ){
		/* A tar's refusal is a whole sentence of its own, archive included. */
		SyBlobFormat(&pVm->sPharErr,
			"phar error: tar-based phar \"%.*s\" signature cannot be verified: %s",
			(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath),
			pPhar->zSigReason ? pPhar->zSigReason : "broken signature");
		SyBlobNullAppend(&pVm->sPharErr);
		return (const char *)SyBlobData(&pVm->sPharErr);
	}
	if( pPhar->iFormat == PHAR_FORMAT_ZIP ){
		/* ...and so is a zip's, with the archive LAST. */
		SyBlobFormat(&pVm->sPharErr,
			"phar error: signature cannot be verified: %s in zip-based phar \"%.*s\"",
			pPhar->zSigReason ? pPhar->zSigReason : "broken signature",
			(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath));
		SyBlobNullAppend(&pVm->sPharErr);
		return (const char *)SyBlobData(&pVm->sPharErr);
	}
	SyBlobFormat(&pVm->sPharErr,"%s signature could not be verified: %s",
		PharSigAlgoName(pPhar->iSigType),
		pPhar->zSigReason ? pPhar->zSigReason : "broken signature");
	SyBlobNullAppend(&pVm->sPharErr);
	if( SyBlobLength(&pVm->sPharErr) < 2 ){
		return "signature could not be verified: broken signature";
	}
	return (const char *)SyBlobData(&pVm->sPharErr);
}
/*
 * The signature php checks on every open with `phar.require_hash` on (its own
 * default): the digest covers the whole file EXCEPT the trailing block, so a
 * changed byte anywhere -- stub, manifest or an entry -- is caught.
 */
static int PharVerifySignatureAt(phl_phar *pPhar,SyBlob *pHashOut);
static int PharVerifySignature(phl_phar *pPhar,SyBlob *pHashOut)
{
	const unsigned char *zFile = (const unsigned char *)SyBlobData(&pPhar->sFile);
	sxu32 nFile = SyBlobLength(&pPhar->sFile);
	SyBlob sCover,sSave;
	int rc;
	if( pPhar->iFormat != PHAR_FORMAT_ZIP || pPhar->iSigType == 0 ){
		return PharVerifySignatureAt(pPhar,pHashOut);
	}
	/* A zip's digest covers three runs that are not contiguous in the file --
	 * every local record before its own, the central directory before its own
	 * record, and the archive comment -- so the check runs over them joined,
	 * standing in for the file while it does. */
	if( pPhar->nSigCover > nFile || pPhar->nSigCdOff > pPhar->nSigCdEnd
	 || pPhar->nSigCdEnd > nFile || pPhar->nSigCmtOff > nFile
	 || pPhar->nSigCmtLen > nFile - pPhar->nSigCmtOff ){
		return -1;
	}
	SyBlobInit(&sCover,&pPhar->pVm->sAllocator);
	SyBlobAppend(&sCover,zFile,pPhar->nSigCover);
	SyBlobAppend(&sCover,&zFile[pPhar->nSigCdOff],pPhar->nSigCdEnd - pPhar->nSigCdOff);
	SyBlobAppend(&sCover,&zFile[pPhar->nSigCmtOff],pPhar->nSigCmtLen);
	sSave = pPhar->sFile;
	pPhar->sFile = sCover;
	rc = PharVerifySignatureAt(pPhar,pHashOut);
	sCover = pPhar->sFile;
	pPhar->sFile = sSave;
	SyBlobRelease(&sCover);
	return rc;
}
static int PharVerifySignatureAt(phl_phar *pPhar,SyBlob *pHashOut)
{
	const unsigned char *zFile = (const unsigned char *)SyBlobData(&pPhar->sFile);
	sxu32 nFile = SyBlobLength(&pPhar->sFile);
	sxu32 nSig = SyBlobLength(&pPhar->sSig);
	unsigned char zDigest[64];
	sxu32 nDigest = 0;
	sxu32 nCovered;
	if( pPhar->iSigType == 0 || nSig == 0 ){
		return 0;
	}
	if( pPhar->iFormat == PHAR_FORMAT_ZIP ){
		nCovered = nFile;   /* PharVerifySignature joined the covered runs */
	}else if( nFile < nSig + 8 ){
		return -1;
	}else{
		nCovered = pPhar->iFormat == PHAR_FORMAT_TAR ? pPhar->nSigCover : nFile - nSig - 8;
	}
	switch( pPhar->iSigType ){
	case PHAR_SIG_MD5: {
		MD5Context sMd5;
		MD5Init(&sMd5);
		MD5Update(&sMd5,zFile,nCovered);
		MD5Final(zDigest,&sMd5);
		nDigest = 16;
		break; }
	case PHAR_SIG_SHA1: {
		SHA1Context sSha;
		SHA1Init(&sSha);
		SHA1Update(&sSha,zFile,nCovered);
		SHA1Final(&sSha,zDigest);
		nDigest = 20;
		break; }
	case PHAR_SIG_SHA256: {
		SHA256Context sSha;
		SHA256Init(&sSha);
		SHA256Update(&sSha,zFile,nCovered);
		SHA256Final(&sSha,zDigest);
		nDigest = 32;
		break; }
	case PHAR_SIG_SHA512: {
		SHA512Context sSha;
		SHA512Init(&sSha);
		SHA512Update(&sSha,zFile,nCovered);
		SHA512Final(&sSha,zDigest);
		nDigest = 64;
		break; }
#ifdef PH7_ENABLE_OPENSSL
	case PHAR_SIG_OPENSSL:
	case PHAR_SIG_OPENSSL_SHA256:
	case PHAR_SIG_OPENSSL_SHA512:
		/* The public half is NOT in the archive: php reads it from a
		 * `<archive>.pubkey` file beside it, and an archive whose key file is
		 * missing is refused rather than trusted. The covered range is twelve
		 * bytes shorter than a hash block's, because the length rides with it. */
		return PharVerifyOpenSsl(pPhar,
			pPhar->iFormat == PHAR_FORMAT_TAR ? pPhar->nSigCover
			: (pPhar->iFormat == PHAR_FORMAT_ZIP ? nFile : nFile - nSig - 12),pHashOut);
#endif
	default:
		/* An OpenSSL signature in a build with no crypto: php's own build
		 * refuses it without the extension, and so does this one. */
		return -1;
	}
	if( pHashOut ){
		SyBlobAppend(pHashOut,zDigest,nDigest);
	}
	if( nDigest != nSig || SyMemcmp(zDigest,SyBlobData(&pPhar->sSig),nDigest) != 0 ){
		return -1;
	}
	return 0;
}
/*
 * ustar. php reads a tar with `PharData`, and the format is simple enough that
 * the whole of it is here: the 512-byte header, its octal fields, the GNU long
 * name extension and the two zero blocks that end the archive.
 */
/* php's phar_tar_number(): leading spaces, then the octal digits up to the
 * first thing that is not one. */
static sxu32 PharTarNumber(const char *z,int n)
{
	sxu32 v = 0;
	int i = 0;
	while( i < n && z[i] == ' ' ){
		i++;
	}
	while( i < n && z[i] >= '0' && z[i] <= '7' ){
		v = v * 8 + (sxu32)(z[i] - '0');
		i++;
	}
	return v;
}
/* php's tar test, which it puts BEFORE the halt-token hunt: a first header
 * whose checksum adds up and that is not the start of a script -- or, failing
 * that, a name with a `.tar` component, which it treats as a damaged tar. */
static int PharLooksLikeTar(const unsigned char *zFile,sxu32 nFile,const char *zPath,int nPath)
{
	sxu32 nSum = 0,i;
	int j;
	if( nFile < 512 ){
		/* php asks only of a first read that brought 512 bytes. */
		return 0;
	}
	if( SyMemcmp(zFile,"<?php",5) != 0 ){
		for( i = 0 ; i < 512 ; ++i ){
			nSum += (i >= 148 && i < 156) ? ' ' : zFile[i];
		}
		if( nSum == PharTarNumber((const char *)&zFile[148],8) ){
			return 1;
		}
	}
	for( j = nPath ; j > 0 && zPath[j-1] != '/' && zPath[j-1] != '\\' ; --j ){}
	for( ; j + 4 <= nPath ; ++j ){
		if( SyMemcmp(&zPath[j],".tar",4) == 0 && (j + 4 == nPath || zPath[j+4] == '.') ){
			return 1;
		}
	}
	return 0;
}
/* A little-endian word out of a tar member's bytes. */
static sxu32 PharTarLe32(const unsigned char *z)
{
	return (sxu32)z[0] | ((sxu32)z[1] << 8) | ((sxu32)z[2] << 16) | ((sxu32)z[3] << 24);
}
/* An entry by its exact name, or null. */
static phl_phar_ent * PharEntByName(phl_phar *pPhar,const char *zName,sxu32 nName)
{
	phl_phar_ent *pEnt;
	for( pEnt = pPhar->pFirst ; pEnt ; pEnt = pEnt->pNext ){
		if( SyBlobLength(&pEnt->sName) == nName
		 && SyMemcmp(SyBlobData(&pEnt->sName),zName,nName) == 0 ){
			return pEnt;
		}
	}
	return 0;
}
/*
 * php's phar_follow_one_link(): a link's target as its header names it,
 * else its "location" -- the target with a leading `/` dropped, or put
 * behind the link's directory. Working the location out cuts the last
 * component off the link's own name, every time, as php does (its name
 * becomes the directory): a relative target in a subdirectory resolves
 * once, and from the second asking is sought at the root.
 */
static phl_phar_ent * PharFollowOneLink(phl_phar *pPhar,phl_phar_ent *pEnt)
{
	const char *zLink = (const char *)SyBlobData(&pEnt->sLink);
	sxu32 nLink = SyBlobLength(&pEnt->sLink);
	phl_phar_ent *pTo;
	SyBlob sLoc;
	SyBlobInit(&sLoc,&pPhar->pVm->sAllocator);
	if( nLink > 0 && zLink[0] == '/' ){
		SyBlobAppend(&sLoc,zLink + 1,nLink - 1);
	}else{
		const char *zDir;
		sxu32 nDir;
		if( !pEnt->bLinkDir ){
			SyBlobAppend(&pEnt->sLinkDir,SyBlobData(&pEnt->sName),SyBlobLength(&pEnt->sName));
			pEnt->bLinkDir = 1;
		}
		zDir = (const char *)SyBlobData(&pEnt->sLinkDir);
		nDir = SyBlobLength(&pEnt->sLinkDir);
		while( nDir > 0 && zDir[nDir-1] != '/' ){
			nDir--;
		}
		if( nDir > 0 ){
			SyBlobAppend(&sLoc,zDir,nDir);
			SyBlobAppend(&sLoc,zLink,nLink);
			pEnt->sLinkDir.nByte = nDir - 1;
		}else{
			SyBlobAppend(&sLoc,zLink,nLink);
		}
	}
	pTo = PharEntByName(pPhar,zLink,nLink);
	if( pTo == 0 ){
		pTo = PharEntByName(pPhar,(const char *)SyBlobData(&sLoc),SyBlobLength(&sLoc));
	}
	SyBlobRelease(&sLoc);
	return pTo;
}
/* php's phar_get_link_source(): the entry a chain of links ends on -- the
 * entry itself when it is no link -- or null for a dangling or circular one. */
static phl_phar_ent * PharLinkSource(phl_phar *pPhar,phl_phar_ent *pEnt)
{
	phl_phar_ent *pSlow = pEnt,*pFast = pEnt;
	if( SyBlobLength(&pEnt->sLink) == 0 ){
		return pEnt;
	}
	for(;;){
		pFast = PharFollowOneLink(pPhar,pFast);
		if( pFast == 0 || SyBlobLength(&pFast->sLink) == 0 ){
			return pFast;
		}
		pFast = PharFollowOneLink(pPhar,pFast);
		if( pFast == 0 || SyBlobLength(&pFast->sLink) == 0 ){
			return pFast;
		}
		pSlow = PharFollowOneLink(pPhar,pSlow);
		if( pSlow == pFast ){
			return 0;
		}
	}
}
/*
 * A tar-based phar keeps what php's own format puts in its manifest as MEMBERS
 * of the magic `.phar` directory: the stub, the alias, the archive's metadata
 * and one metadata file per entry. They stay entries -- php counts them -- and
 * their bytes become the archive's properties.
 */
static void PharTarReadMagic(phl_phar *pPhar,const unsigned char *zFile,sxu32 nFile)
{
	static const char zMetaDir[] = ".phar/.metadata/";
	static const char zMetaBin[] = "/.metadata.bin";
	phl_phar_ent *pEnt;
	for( pEnt = pPhar->pFirst ; pEnt ; pEnt = pEnt->pNext ){
		const char *zName = (const char *)SyBlobData(&pEnt->sName);
		sxu32 nName = SyBlobLength(&pEnt->sName);
		const unsigned char *zBody = &zFile[pEnt->iOffset];
		if( pEnt->bDir || nName < 6 || SyMemcmp(zName,".phar/",6) != 0
		 || pEnt->iOffset > (sxi64)nFile || pEnt->nSize > nFile - (sxu32)pEnt->iOffset ){
			continue;
		}
		if( nName == sizeof(".phar/stub.php")-1 && SyMemcmp(zName,".phar/stub.php",nName) == 0 ){
			SyBlobReset(&pPhar->sStub);
			SyBlobAppend(&pPhar->sStub,zBody,pEnt->nSize);
		}else if( nName == sizeof(".phar/alias.txt")-1
		       && SyMemcmp(zName,".phar/alias.txt",nName) == 0 ){
			SyBlobReset(&pPhar->sAlias);
			SyBlobAppend(&pPhar->sAlias,zBody,pEnt->nSize);
			pPhar->bAliasFromManifest = 1;
		}else if( nName == sizeof(".phar/.metadata.bin")-1
		       && SyMemcmp(zName,".phar/.metadata.bin",nName) == 0 ){
			SyBlobReset(&pPhar->sMeta);
			SyBlobAppend(&pPhar->sMeta,zBody,pEnt->nSize);
		}else if( nName > sizeof(zMetaDir)-1 + sizeof(zMetaBin)-1
		       && SyMemcmp(zName,zMetaDir,sizeof(zMetaDir)-1) == 0
		       && SyMemcmp(&zName[nName-(sizeof(zMetaBin)-1)],zMetaBin,sizeof(zMetaBin)-1) == 0 ){
			/* php hands the bytes over as the walk reads this file, so only to
			 * an owner read BEFORE it */
			const char *zOwner = &zName[sizeof(zMetaDir)-1];
			sxu32 nOwner = nName - (sxu32)(sizeof(zMetaDir)-1) - (sxu32)(sizeof(zMetaBin)-1);
			phl_phar_ent *pOwner;
			for( pOwner = pPhar->pFirst ; pOwner != pEnt ; pOwner = pOwner->pNext ){
				if( SyBlobLength(&pOwner->sName) == nOwner
				 && SyMemcmp(SyBlobData(&pOwner->sName),zOwner,nOwner) == 0 ){
					break;
				}
			}
			if( pOwner != pEnt ){
				SyBlobReset(&pOwner->sMeta);
				SyBlobAppend(&pOwner->sMeta,zBody,pEnt->nSize);
			}
		}
	}
}
/*
 * php's tar reader (phar_parse_tarfile) walks the file once and refuses at the
 * first thing it cannot accept, in its own words and always naming the file:
 * `phar error: "<path>" is a corrupted tar file (truncated)`, `(checksum
 * mismatch of file "<name>")`, a hard link to a name not
 * seen yet, a signature or alias block it cannot take, entries after the
 * signature. This is that walk -- the same order, the same bounds (a block
 * that starts past the end is "truncated" because php's seek reports where it
 * landed) -- and nothing else: the entries themselves are PharParseTar's.
 */
static sxu32 PharStrnlen(const char *z,sxu32 n)
{
	sxu32 i = 0;
	while( i < n && z[i] ){
		i++;
	}
	return i;
}
/*
 * php 8.5.11's reading of a header's SIZE field, which it now refuses outright
 * rather than reading what octal it can: leading spaces, octal digits, and then
 * nothing but spaces and NULs to the end of all twelve bytes. A value whose
 * rounding to the next 512-byte block would wrap 32 bits is refused too. FALSE is
 * the archive's `invalid entry size`.
 */
static int PharTarSizeOk(const char *z,int n,sxu32 *pnSize)
{
	sxu64 v = 0;
	int i = 0;
	while( i < n && z[i] == ' ' ){
		i++;
	}
	while( i < n && z[i] >= '0' && z[i] <= '7' ){
		v = v * 8 + (sxu64)(z[i] - '0');
		i++;
	}
	while( i < n && (z[i] == ' ' || z[i] == '\0') ){
		i++;
	}
	if( i < n || v > 0xFFFFFE00u ){
		return FALSE;
	}
	*pnSize = (sxu32)v;
	return TRUE;
}
static sxu32 PharTarSum(const unsigned char *z)
{
	sxu32 v = 0;
	int i;
	for( i = 0 ; i < 512 ; ++i ){
		v += z[i];
	}
	return v;
}
/*
 * php hands a magic metadata file's bytes to its owner the moment the tar walk
 * reads it: `.phar/.metadata.bin` to the archive, `.phar/.metadata/<name>/
 * .metadata.bin` to the entry <name> when that one has been read already. A
 * body cut short, or a second hand-over to an owner that already holds
 * metadata, is refused. A file of no bytes hands nothing over.
 */
static int PharTarMetaRefused(const SyBlob *pName,sxu32 nSize,sxu64 nCur,sxu32 nFile,
	SySet *pSeen,SyBlob *pDone)
{
	static const char zMetaDir[] = ".phar/.metadata/";
	static const char zMetaBin[] = "/.metadata.bin";
	const char *zName = (const char *)SyBlobData(pName);
	sxu32 nName = SyBlobLength(pName);
	const char *zDone = (const char *)SyBlobData(pDone);
	sxu32 nDone = SyBlobLength(pDone),i = 0;
	int bOwner;
	if( nName < sizeof(".phar/.metadata")-1 || SyMemcmp(zName,".phar/.metadata",sizeof(".phar/.metadata")-1) != 0 ){
		return 0;
	}
	if( nCur + nSize > nFile ){
		return 1;
	}
	if( nName == sizeof(".phar/.metadata.bin")-1 && SyMemcmp(zName,".phar/.metadata.bin",nName) == 0 ){
		bOwner = 1;
	}else if( nName >= sizeof(zMetaDir) + sizeof(zMetaBin) - 1 ){
		/* the owner's name, looked up among the entries read so far (php's
		 * manifest: this file itself included) */
		const char *zOwner = &zName[sizeof(zMetaDir)-1];
		sxu32 nOwner = nName - (sxu32)(sizeof(zMetaDir)-1) - (sxu32)(sizeof(zMetaBin)-1);
		SyBlob *aSeen = (SyBlob *)SySetBasePtr(pSeen);
		sxu32 k;
		bOwner = 0;
		for( k = 0 ; k < SySetUsed(pSeen) ; ++k ){
			if( SyBlobLength(&aSeen[k]) == nOwner && SyMemcmp(SyBlobData(&aSeen[k]),zOwner,nOwner) == 0 ){
				bOwner = 1;
				break;
			}
		}
	}else{
		return 0;
	}
	if( !bOwner ){
		return 0;
	}
	while( i < nDone ){
		sxu32 n = (sxu32)SyStrlen(&zDone[i]);
		if( n == nName && SyMemcmp(&zDone[i],zName,nName) == 0 ){
			return 1;   /* the owner holds metadata already */
		}
		i += n + 1;
	}
	if( nSize > 0 ){
		SyBlobAppend(pDone,zName,nName);
		SyBlobAppend(pDone,"",1);
	}
	return 0;
}
static const char * PharTarCheck(phl_phar *pPhar,const unsigned char *zFile,sxu32 nFile)
{
	ph7_vm *pVm = pPhar->pVm;
	const char *zWhy = 0;
	unsigned char aHdr[512];
	SySet aName;
	SyBlob sLong;
	SyBlob sMetaDone;   /* NUL-separated: the magic metadata files whose bytes
	                     * were handed to their owner */
	sxu64 nCur;
	int bOld,bLong = 0;
	SySetInit(&aName,&pVm->sAllocator,sizeof(SyBlob));
	SyBlobInit(&sLong,&pVm->sAllocator);
	SyBlobInit(&sMetaDone,&pVm->sAllocator);
	SyBlobReset(&pVm->sPharErr);
	if( nFile < 512 ){
		SyBlobFormat(&pVm->sPharErr,"phar error: \"%.*s\" is not a tar file or is truncated",
			(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath));
		goto refuse;
	}
	SyMemcpy(zFile,aHdr,512);
	nCur = 512;
	bOld = SyMemcmp(&aHdr[257],"ustar",5) != 0;
	for(;;){
		sxu32 nSum1,nSum2,nSize;
		char cType;
		SyBlob sName;
		nSum1 = PharTarNumber((const char *)&aHdr[148],8);
		if( nSum1 == 0 && PharTarSum(aHdr) == 0 ){
			break;
		}
		/* php reads the size before anything else it asks of the header -- the
		 * checksum included -- and then refuses a GNU long LINK record, which it
		 * never supported, whatever else the header holds. */
		if( !PharTarSizeOk((const char *)&aHdr[124],12,&nSize) ){
			zWhy = "is a corrupted tar file (invalid entry size)";
			goto refuse_why;
		}
		cType = (char)aHdr[156];
		if( cType == 'K' ){
			zWhy = "is a tar file with an unsupported GNU long link entry";
			goto refuse_why;
		}
		SyMemcpy("        ",&aHdr[148],8);
		nSum2 = PharTarSum(aHdr);
		if( !bOld && (cType == 'g' || cType == 'x') ){
			nCur += ((sxu64)nSize + 511) & ~(sxu64)511;
			if( nCur > nFile ){
				zWhy = "is a corrupted tar file (truncated)";
				goto refuse_why;
			}
			goto next_header;
		}
		if( (bOld || aHdr[345] == 0) && PharStrnlen((const char *)aHdr,100) == sizeof(".phar/signature.bin")-1
		 && SyMemcmp(aHdr,".phar/signature.bin",sizeof(".phar/signature.bin")-1) == 0 ){
			if( nSize > 511 ){
				SyBlobFormat(&pVm->sPharErr,"phar error: tar-based phar \"%.*s\" has signature that is "
					"larger than 511 bytes, cannot process",
					(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath));
				goto refuse;
			}
			if( nCur + nSize > nFile || nSize <= 8 ){
				SyBlobFormat(&pVm->sPharErr,"phar error: tar-based phar \"%.*s\" signature cannot be read",
					(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath));
				goto refuse;
			}
			nCur += 512;
			if( (cType == '\0' || cType == '0') && nSize > 0 ){
				nCur += 512;
				if( nCur > nFile ){
					zWhy = "is a corrupted tar file (truncated)";
					goto refuse_why;
				}
			}
			if( nCur + 512 > nFile ){
				zWhy = "is a corrupted tar file (truncated)";
				goto refuse_why;
			}
			SyMemcpy(&zFile[nCur],aHdr,512);
			if( PharTarNumber((const char *)&aHdr[148],8) == 0 && PharTarSum(aHdr) == 0 ){
				break;
			}
			zWhy = "has entries after signature, invalid phar";
			goto refuse_why;
		}
		if( !bLong && cType == 'L' ){
			bLong = 1;
			if( nSize == 0 || nSize == 0xFFFFFFFFu ){
				zWhy = "is a corrupted tar file (invalid entry size)";
				goto refuse_why;
			}
			if( nCur + nSize > nFile ){
				zWhy = "is a corrupted tar file (truncated)";
				goto refuse_why;
			}
			SyBlobReset(&sLong);
			SyBlobAppend(&sLong,&zFile[nCur],nSize);
			nCur += ((sxu64)nSize + 511) & ~(sxu64)511;
			if( nCur > nFile || nCur + 512 > nFile ){
				zWhy = "is a corrupted tar file (truncated)";
				goto refuse_why;
			}
			SyMemcpy(&zFile[nCur],aHdr,512);
			nCur += 512;
			continue;
		}
		SyBlobInit(&sName,&pVm->sAllocator);
		if( bLong ){
			SyBlobAppend(&sName,SyBlobData(&sLong),(sxu32)PharStrnlen((const char *)SyBlobData(&sLong),SyBlobLength(&sLong)));
		}else if( !bOld && aHdr[345] != 0 ){
			SyBlobAppend(&sName,&aHdr[345],(sxu32)PharStrnlen((const char *)&aHdr[345],155));
			SyBlobAppend(&sName,"/",1);
			SyBlobAppend(&sName,aHdr,(sxu32)PharStrnlen((const char *)aHdr,100));
		}else{
			SyBlobAppend(&sName,aHdr,(sxu32)PharStrnlen((const char *)aHdr,100));
		}
		if( SyBlobLength(&sName) > 0 && ((const char *)SyBlobData(&sName))[SyBlobLength(&sName)-1] == '/' ){
			sName.nByte--;
		}
		bLong = 0;
		if( nSum1 != nSum2 ){
			SyBlobFormat(&pVm->sPharErr,"phar error: \"%.*s\" is a corrupted tar file (checksum mismatch of file \"%.*s\")",
				(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath),
				(int)SyBlobLength(&sName),(const char *)SyBlobData(&sName));
			SyBlobRelease(&sName);
			goto refuse;
		}
		if( cType == '1' ){
			/* A hard link names an entry already read. */
			SyBlob *aSeen = (SyBlob *)SySetBasePtr(&aName);
			sxu32 k,nLink = (sxu32)PharStrnlen((const char *)&aHdr[157],100);
			for( k = 0 ; k < SySetUsed(&aName) ; ++k ){
				if( SyBlobLength(&aSeen[k]) == nLink && SyMemcmp(SyBlobData(&aSeen[k]),&aHdr[157],nLink) == 0 ){
					break;
				}
			}
			if( k >= SySetUsed(&aName) ){
				SyBlobFormat(&pVm->sPharErr,"phar error: \"%.*s\" is a corrupted tar file - hard link to "
					"non-existent file \"%.*s\"",
					(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath),
					(int)nLink,(const char *)&aHdr[157]);
				SyBlobRelease(&sName);
				goto refuse;
			}
		}
		SySetPut(&aName,(const void *)&sName);
		if( PharTarMetaRefused(&sName,nSize,nCur,nFile,&aName,&sMetaDone) ){
			/* php's phar_tar_process_metadata(), run as the entry is read */
			SyBlobFormat(&pVm->sPharErr,"phar error: tar-based phar \"%.*s\" has invalid metadata in magic file \"%.*s\"",
				(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath),
				(int)SyBlobLength(&sName),(const char *)SyBlobData(&sName));
			goto refuse;
		}
		if( SyBlobLength(&sName) == sizeof(".phar/alias.txt")-1
		 && SyMemcmp(SyBlobData(&sName),".phar/alias.txt",sizeof(".phar/alias.txt")-1) == 0 && nSize > 511 ){
			SyBlobFormat(&pVm->sPharErr,"phar error: tar-based phar \"%.*s\" has alias that is larger "
				"than 511 bytes, cannot process",
				(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath));
			goto refuse;
		}
		if( (cType == '\0' || cType == '0') && nSize > 0 ){
			/* Only a regular file's payload is skipped: any other record's
			 * is read as the next header. */
			nCur += ((sxu64)nSize + 511) & ~(sxu64)511;
			if( nCur > nFile ){
				zWhy = "is a corrupted tar file (truncated)";
				goto refuse_why;
			}
		}
next_header:
		if( nCur == nFile ){
			break;
		}
		if( nCur + 512 > nFile ){
			zWhy = "is a corrupted tar file (truncated)";
			goto refuse_why;
		}
		SyMemcpy(&zFile[nCur],aHdr,512);
		nCur += 512;
	}
	{
		SyBlob *aSeen = (SyBlob *)SySetBasePtr(&aName);
		sxu32 k;
		for( k = 0 ; k < SySetUsed(&aName) ; ++k ){
			SyBlobRelease(&aSeen[k]);
		}
	}
	SySetRelease(&aName);
	SyBlobRelease(&sLong);
	SyBlobRelease(&sMetaDone);
	return 0;
refuse_why:
	SyBlobFormat(&pVm->sPharErr,"phar error: \"%.*s\" %s",
		(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath),zWhy);
refuse:
	{
		SyBlob *aSeen = (SyBlob *)SySetBasePtr(&aName);
		sxu32 k;
		for( k = 0 ; k < SySetUsed(&aName) ; ++k ){
			SyBlobRelease(&aSeen[k]);
		}
	}
	SySetRelease(&aName);
	SyBlobRelease(&sLong);
	SyBlobRelease(&sMetaDone);
	SyBlobNullAppend(&pVm->sPharErr);
	return (const char *)SyBlobData(&pVm->sPharErr);
}
static int PharParseTar(phl_phar *pPhar,const unsigned char *zFile,sxu32 nFile,const char **pzErr)
{
	sxu32 nPos = 0;
	SyBlob sLongName;
	int bOld,bLong = 0;
	const char *zWhy = PharTarCheck(pPhar,zFile,nFile);
	if( zWhy ){
		*pzErr = zWhy;
		return -1;
	}
	/* PharTarCheck walked the file php's way and found every bound it needs;
	 * this is the same walk, building the entries. */
	SyBlobInit(&sLongName,&pPhar->pVm->sAllocator);
	bOld = SyMemcmp(&zFile[257],"ustar",5) != 0;
	while( nPos <= nFile && nFile - nPos >= 512 ){
		const char *zHdr = (const char *)&zFile[nPos];
		sxu32 nSize;
		char cType;
		int nName;
		if( PharTarNumber(&zHdr[148],8) == 0 && PharTarSum((const unsigned char *)zHdr) == 0 ){
			break;   /* the end-of-archive blocks */
		}
		nSize = PharTarNumber(&zHdr[124],12);
		cType = zHdr[156];
		nPos += 512;
		if( !bOld && (cType == 'g' || cType == 'x') ){
			/* pax headers are skipped whole */
			nPos += (nSize + 511) & ~511u;
			continue;
		}
		nName = (int)PharStrnlen(zHdr,100);
		if( (bOld || zHdr[345] == 0) && nName == (int)sizeof(".phar/signature.bin")-1
		 && SyMemcmp(zHdr,".phar/signature.bin",(sxu32)nName) == 0 ){
			/* Not an entry: the digest of every byte BEFORE its own header,
			 * behind two words naming its kind and its length. It is the
			 * archive's last record. */
			if( nSize > 8 && nSize <= 511 && nSize <= nFile - nPos ){
				sxu32 nLen = PharTarLe32(&zFile[nPos+4]);
				if( nLen <= nSize - 8 ){
					pPhar->iSigType = (int)PharTarLe32(&zFile[nPos]);
					pPhar->nSigCover = nPos - 512;
					SyBlobReset(&pPhar->sSig);
					SyBlobAppend(&pPhar->sSig,&zFile[nPos+8],nLen);
				}
			}
			break;
		}
		if( !bLong && cType == 'L' ){
			/* GNU long name: the NAME is the next entry's payload. */
			sxu32 n = nSize;
			bLong = 1;
			SyBlobReset(&sLongName);
			while( n > 0 && zFile[nPos+n-1] == 0 ){
				n--;
			}
			SyBlobAppend(&sLongName,&zFile[nPos],n);
			nPos += (nSize + 511) & ~511u;
			continue;
		}
		{
			phl_phar_ent *pEnt;
			SyBlob sName;
			SyBlobInit(&sName,&pPhar->pVm->sAllocator);
			if( bLong ){
				SyBlobAppend(&sName,SyBlobData(&sLongName),SyBlobLength(&sLongName));
			}else if( !bOld && zHdr[345] != 0 ){
				SyBlobAppend(&sName,&zHdr[345],PharStrnlen(&zHdr[345],155));
				SyBlobAppend(&sName,"/",1);
				SyBlobAppend(&sName,zHdr,(sxu32)nName);
			}else{
				SyBlobAppend(&sName,zHdr,(sxu32)nName);
			}
			bLong = 0;
			if( SyBlobLength(&sName) > 0 && ((const char *)SyBlobData(&sName))[SyBlobLength(&sName)-1] == '/' ){
				sName.nByte--;
			}
			pEnt = PharNewEnt(pPhar,(const char *)SyBlobData(&sName),(int)SyBlobLength(&sName));
			SyBlobRelease(&sName);
			if( pEnt == 0 ){
				SyBlobRelease(&sLongName);
				*pzErr = "internal corruption of tar (out of memory)";
				return -1;
			}
			if( cType == '5' || (bOld && (cType == '0' || cType == 0)
			 && (PharTarNumber(&zHdr[100],8) & 0170000) == 0040000) ){
				pEnt->bDir = 1;
				nSize = 0;
			}
			/* Every record php does not skip is an entry: a link, a device,
			 * a fifo too, with the size its header states. */
			pEnt->nSize = nSize;
			pEnt->nCompSize = nSize;
			pEnt->iTime = PharTarNumber(&zHdr[136],12);
			pEnt->nFlags = PharTarNumber(&zHdr[100],8) & 0x1FF;
			pEnt->iOffset = (sxi64)nPos;
			if( cType == '1' || cType == '2' ){
				SyBlobAppend(&pEnt->sLink,&zHdr[157],PharStrnlen(&zHdr[157],100));
				pEnt->cTarType = cType;
			}
		}
		if( (cType == '0' || cType == 0) && nSize > 0 ){
			/* Only a regular file's payload is skipped. */
			nPos += (nSize + 511) & ~511u;
		}
	}
	SyBlobRelease(&sLongName);
	SyBlobAppend(&pPhar->sStub,"",0);
	PharTarReadMagic(pPhar,zFile,nFile);
	pPhar->iFormat = PHAR_FORMAT_TAR;
	return 0;
}
/* An MS-DOS time and date word pair as php reads it: the local clock's
 * wall time, through mktime(). */
static sxi64 PharDosToUnix(sxu32 nTime,sxu32 nDate)
{
	struct tm sTm;
	SyZero(&sTm,sizeof(sTm));
	sTm.tm_year = (int)((nDate >> 9) & 0x7F) + 80;
	sTm.tm_mon  = (int)((nDate >> 5) & 0x0F) - 1;
	sTm.tm_mday = (int)(nDate & 0x1F);
	sTm.tm_hour = (int)((nTime >> 11) & 0x1F);
	sTm.tm_min  = (int)((nTime >> 5) & 0x3F);
	sTm.tm_sec  = (int)((nTime << 1) & 0x3E);
	sTm.tm_isdst = -1;
	return (sxi64)mktime(&sTm);
}
/* ...and back. A time before 1980 is the format's earliest, 1980-01-01. */
static void PharUnixToDos(sxi64 iTime,sxu32 *pnTime,sxu32 *pnDate)
{
	time_t t = (time_t)iTime;
	struct tm *pTm = localtime(&t);
	if( pTm == 0 || pTm->tm_year < 80 ){
		*pnTime = 0;
		*pnDate = (1 << 5) + 1;
		return;
	}
	*pnDate = (sxu32)(((pTm->tm_year + 1900 - 1980) << 9) + ((pTm->tm_mon + 1) << 5)
		+ pTm->tm_mday) & 0xFFFF;
	*pnTime = (sxu32)((pTm->tm_hour << 11) + (pTm->tm_min << 5) + (pTm->tm_sec >> 1)) & 0xFFFF;
}
/*
 * A central record's extra fields, of which php reads two: `UT`, whose first
 * time is the modification time, and `nu` -- the Info-ZIP Unix field php
 * WRITES -- whose permission word replaces the default ones. A zip's external
 * attributes, where every other tool keeps a mode, are never asked.
 */
static void PharZipExtra(phl_phar_ent *pEnt,const unsigned char *z,sxu32 n)
{
	while( n >= 4 ){
		sxu32 nField = PharGet16(&z[2]);
		if( nField > n - 4 ){
			return;
		}
		if( z[0] == 'U' && z[1] == 'T' && nField >= 5 ){
			if( z[4] & 1 ){
				pEnt->iTime = (sxi64)PharGet32(&z[5]);
			}
		}else if( z[0] == 'n' && z[1] == 'u' && (nField >= 14 || nField == 10) ){
			/* Some archives leave the CRC out of the field's size. */
			pEnt->nFlags = (pEnt->nFlags & PHAR_C_MASK) | (PharGet16(&z[8]) & 0x1FF);
		}
		z += 4 + nField;
		n -= 4 + nField;
	}
}
/*
 * ZIP, read from its CENTRAL DIRECTORY -- the only part of the format that is
 * authoritative, which is why an appended or partly-rewritten zip still reads.
 * Entries are either stored or deflated, and the deflate is ext/zlib's. The
 * metadata rides in COMMENTS: the archive's in the zip comment and each
 * entry's in its central record's; the stub and the alias are members of the
 * magic `.phar` directory, as in a tar (PharZipReadMagic), and the signature
 * is the member `.phar/signature.bin`, which is no entry at all.
 */
/*
 * php's zip reader (phar_parse_zipfile) refuses in its own words, every one a
 * whole sentence naming the archive: `phar error: <reason> in zip-based phar
 * "<path>"`. This is its walk -- the end-of-central-directory hunt (the last
 * `PK\5\6` whose comment runs exactly to the end of the file, within the
 * last 64 KiB), then each central record in order -- and nothing else; the
 * entries are PharParseZip's.
 */
static const char * PharZipRefuse(phl_phar *pPhar,const char *zWhy)
{
	ph7_vm *pVm = pPhar->pVm;
	SyBlobReset(&pVm->sPharErr);
	SyBlobFormat(&pVm->sPharErr,"phar error: %s in zip-based phar \"%.*s\"",zWhy,
		(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath));
	SyBlobNullAppend(&pVm->sPharErr);
	return (const char *)SyBlobData(&pVm->sPharErr);
}
static const char * PharZipCheck(phl_phar *pPhar,const unsigned char *zFile,sxu32 nFile)
{
	sxu32 nWin = nFile > 22 + 65536 ? 22 + 65536 : nFile;
	sxu32 nBase = nFile - nWin,p,nCount,nCur,i;
	int bFound = 0,bAlias = 0;
	/* The hunt runs backwards over the window; a candidate counts only when
	 * its comment ends the file. */
	for( p = nWin >= 22 ? nWin - 22 + 1 : 0 ; p-- > 0 ; ){
		const unsigned char *z = &zFile[nBase + p];
		if( z[0] == 'P' && z[1] == 'K' && z[2] == 5 && z[3] == 6
		 && p + 22 + PharGet16(&z[20]) == nWin ){
			bFound = 1;
			break;
		}
	}
	if( !bFound ){
		return PharZipRefuse(pPhar,"end of central directory not found");
	}
	p += nBase;
	if( PharGet16(&zFile[p+4]) != 0 || PharGet16(&zFile[p+6]) != 0 ){
		return PharZipRefuse(pPhar,"split archives spanning multiple zips cannot be processed");
	}
	if( PharGet16(&zFile[p+8]) != PharGet16(&zFile[p+10]) ){
		return PharZipRefuse(pPhar,"corrupt zip archive, conflicting file count in end of central directory record");
	}
	nCount = PharGet16(&zFile[p+10]);
	nCur = PharGet32(&zFile[p+16]);
	for( i = 0 ; i < nCount ; ++i ){
		const unsigned char *z;
		sxu32 nName,nExtra,nCmt,nLocal,nMethod;
		int bDir;
		if( nCur > nFile || nFile - nCur < 46 ){
			return PharZipRefuse(pPhar,"unable to read central directory entry, truncated");
		}
		z = &zFile[nCur];
		if( SyMemcmp(z,"PK\001\002",4) != 0 ){
			return PharZipRefuse(pPhar,"corrupted central directory entry, no magic signature");
		}
		if( PharGet16(&z[8]) & 1 ){
			return PharZipRefuse(pPhar,"Cannot process encrypted zip files");
		}
		nName = PharGet16(&z[28]);
		nExtra = PharGet16(&z[30]);
		nCmt = PharGet16(&z[32]);
		nLocal = PharGet32(&z[42]);
		nMethod = PharGet16(&z[10]);
		if( nName == 0 ){
			return PharZipRefuse(pPhar,"Cannot process zips created from stdin (zero-length filename)");
		}
		if( nFile - nCur - 46 < nName ){
			return PharZipRefuse(pPhar,"unable to read in filename from central directory, truncated");
		}
		bDir = z[46 + nName - 1] == '/';
		if( !bDir ){
			if( nLocal > nFile || nFile - nLocal < 30 ){
				return PharZipRefuse(pPhar,"phar error: internal corruption (cannot read local file header)");
			}
			if( PharGet16(&zFile[nLocal+26]) != nName ){
				return PharZipRefuse(pPhar,"phar error: internal corruption (local file header does not match central directory)");
			}
		}
		nCur += 46 + nName;
		if( nName == sizeof(".phar/signature.bin")-1 && SyMemcmp(&z[46],".phar/signature.bin",nName) == 0 ){
			sxu32 nUsz = PharGet32(&z[24]);
			sxu32 nData = nLocal + 30 + nName + (bDir ? nExtra : PharGet16(&zFile[nLocal+28]));
			if( nUsz > 0x10000 ){
				return PharZipRefuse(pPhar,"signatures larger than 64 KiB are not supported");
			}
			if( nData > nFile || nFile - nData < nUsz || nUsz <= 8 ){
				return PharZipRefuse(pPhar,"signature cannot be read");
			}
			if( i != nCount - 1 ){
				return PharZipRefuse(pPhar,"entries exist after signature, invalid phar");
			}
			continue;
		}
		nCur += nExtra;
		switch( nMethod ){
		case 0: case 8: case 12: break;
		case 1: return PharZipRefuse(pPhar,"unsupported compression method (Shrunk) used in this zip");
		case 2: case 3: case 4: case 5:
			return PharZipRefuse(pPhar,"unsupported compression method (Reduce) used in this zip");
		case 6: return PharZipRefuse(pPhar,"unsupported compression method (Implode) used in this zip");
		case 7: return PharZipRefuse(pPhar,"unsupported compression method (Tokenize) used in this zip");
		case 9: return PharZipRefuse(pPhar,"unsupported compression method (Deflate64) used in this zip");
		case 10: return PharZipRefuse(pPhar,"unsupported compression method (PKWare Implode/old IBM TERSE) used in this zip");
		case 14: return PharZipRefuse(pPhar,"unsupported compression method (LZMA) used in this zip");
		case 18: return PharZipRefuse(pPhar,"unsupported compression method (IBM TERSE) used in this zip");
		case 19: return PharZipRefuse(pPhar,"unsupported compression method (IBM LZ77) used in this zip");
		case 97: return PharZipRefuse(pPhar,"unsupported compression method (WavPack) used in this zip");
		case 98: return PharZipRefuse(pPhar,"unsupported compression method (PPMd) used in this zip");
		default: return PharZipRefuse(pPhar,"unsupported compression method (unknown) used in this zip");
		}
		if( nCmt > 0 ){
			if( nCur > nFile || nFile - nCur < nCmt ){
				return PharZipRefuse(pPhar,"unable to read in file comment, truncated");
			}
			nCur += nCmt;
		}
		if( !bAlias && nName == sizeof(".phar/alias.txt")-1 && SyMemcmp(&z[46],".phar/alias.txt",nName) == 0 ){
			bAlias = 1;
			if( PharGet32(&z[16]) != PharGet32(&zFile[nLocal+14]) || PharGet32(&z[24]) != PharGet32(&zFile[nLocal+22])
			 || PharGet32(&z[20]) != PharGet32(&zFile[nLocal+18]) ){
				return PharZipRefuse(pPhar,"phar error: internal corruption of zip-based phar (local header of alias does not match central directory)");
			}
		}
	}
	return 0;
}
static int PharParseZip(phl_phar *pPhar,const unsigned char *zFile,sxu32 nFile,const char **pzErr)
{
	sxu32 nEocd,nEntries,nCdOff,i,q;
	sxu32 nCmtOff = 0,nCmtLen = 0;
	int bFound = 0;
	const char *zWhy = PharZipCheck(pPhar,zFile,nFile);
	if( zWhy ){
		*pzErr = zWhy;
		return -1;
	}
	if( nFile < 22 ){
		*pzErr = "internal corruption of zip (truncated)";
		return -1;
	}
	for( nEocd = nFile - 22 ; ; --nEocd ){
		if( zFile[nEocd] == 'P' && zFile[nEocd+1] == 'K'
		 && zFile[nEocd+2] == 5 && zFile[nEocd+3] == 6 ){
			bFound = 1;
			break;
		}
		if( nEocd == 0 || nFile - nEocd > 66000 ){
			break;
		}
	}
	if( !bFound ){
		*pzErr = "internal corruption of zip (end of central directory not found)";
		return -1;
	}
	nEntries = PharGet16(&zFile[nEocd+10]);
	nCdOff = PharGet32(&zFile[nEocd+16]);
	{
		sxu32 nCommentLen = PharGet16(&zFile[nEocd+20]);
		if( nCommentLen > 0 && nCommentLen <= nFile - nEocd - 22 ){
			/* php keeps a zip's comment as the archive's METADATA. */
			nCmtOff = nEocd + 22;
			nCmtLen = nCommentLen;
			SyBlobAppend(&pPhar->sMeta,&zFile[nCmtOff],nCmtLen);
		}
	}
	q = nCdOff;
	for( i = 0 ; i < nEntries ; ++i ){
		sxu32 nNameLen,nExtraLen,nCommentLen,nLocal,nMethod,nCsz,nUsz,nCrc;
		phl_phar_ent *pEnt;
		int bDir;
		/* Remainders again: nCdOff and every length below come out of the file. */
		if( q > nFile || nFile - q < 46 || SyMemcmp(&zFile[q],"PK\001\002",4) != 0 ){
			*pzErr = "internal corruption of zip (truncated central directory)";
			return -1;
		}
		nMethod = PharGet16(&zFile[q+10]);
		nCrc = PharGet32(&zFile[q+16]);
		nCsz = PharGet32(&zFile[q+20]);
		nUsz = PharGet32(&zFile[q+24]);
		nNameLen = PharGet16(&zFile[q+28]);
		nExtraLen = PharGet16(&zFile[q+30]);
		nCommentLen = PharGet16(&zFile[q+32]);
		nLocal = PharGet32(&zFile[q+42]);
		if( nNameLen > nFile - q - 46 || nExtraLen > nFile - q - 46 - nNameLen
		 || nCommentLen > nFile - q - 46 - nNameLen - nExtraLen ){
			*pzErr = "internal corruption of zip (truncated central directory)";
			return -1;
		}
		/* A file's local header repeats the name and carries its own extra
		 * field, so the payload's offset is only knowable from it -- PharZipCheck
		 * saw that php could read it (php never asks for its signature). A
		 * directory's is never read: its offset comes from the central record. */
		bDir = nNameLen > 0 && zFile[q+46+nNameLen-1] == '/';
		if( !bDir && (nLocal > nFile || nFile - nLocal < 30) ){
			*pzErr = "phar error: internal corruption (cannot read local file header)";
			return -1;
		}
		if( nNameLen == sizeof(".phar/signature.bin")-1
		 && SyMemcmp(&zFile[q+46],".phar/signature.bin",nNameLen) == 0 ){
			/* The digest of the local records before its own, the central
			 * directory before its own record and the zip comment, behind
			 * two words: its kind, and a length php does not read. */
			sxu32 nData = nLocal + 30 + PharGet16(&zFile[nLocal+26]) + PharGet16(&zFile[nLocal+28]);
			if( nUsz > 8 && nData <= nFile && nUsz <= nFile - nData ){
				pPhar->iSigType = (int)PharGet32(&zFile[nData]);
				SyBlobReset(&pPhar->sSig);
				SyBlobAppend(&pPhar->sSig,&zFile[nData+8],nUsz - 8);
				pPhar->nSigCover = nLocal;
				pPhar->nSigCdOff = nCdOff;
				pPhar->nSigCdEnd = q;
				pPhar->nSigCmtOff = nCmtOff;
				pPhar->nSigCmtLen = nCmtLen;
			}
			q += 46 + nNameLen + nExtraLen + nCommentLen;
			continue;
		}
		pEnt = PharNewEnt(pPhar,(const char *)&zFile[q+46],(int)nNameLen);
		if( pEnt == 0 ){
			*pzErr = "internal corruption of zip (out of memory)";
			return -1;
		}
		pEnt->nSize = nUsz;
		pEnt->nCompSize = nCsz;
		pEnt->nCrc = nCrc;
		pEnt->nFlags = 0666;
		pEnt->iTime = PharDosToUnix(PharGet16(&zFile[q+12]),PharGet16(&zFile[q+14]));
		if( SyBlobLength(&pEnt->sName) > 0 ){
			char *zN = (char *)SyBlobData(&pEnt->sName);
			if( zN[SyBlobLength(&pEnt->sName)-1] == '/' ){
				pEnt->bDir = 1;
				pEnt->nFlags = 0777;
				PharChopSlash(&pEnt->sName);
			}
		}
		PharZipExtra(pEnt,&zFile[q+46+nNameLen],nExtraLen);
		if( nMethod == 8 ){
			pEnt->nFlags |= PHAR_C_GZ;
		}
		if( nCommentLen > 0 ){
			SyBlobAppend(&pEnt->sMeta,&zFile[q+46+nNameLen+nExtraLen],nCommentLen);
		}
		pEnt->iOffset = bDir ? (sxi64)nLocal + 30 + (sxi64)SyBlobLength(&pEnt->sName) + nExtraLen
			: (sxi64)(nLocal + 30 + PharGet16(&zFile[nLocal+26]) + PharGet16(&zFile[nLocal+28]));
		q += 46 + nNameLen + nExtraLen + nCommentLen;
	}
	pPhar->iFormat = PHAR_FORMAT_ZIP;
	return 0;
}
/*
 * The bytes of one entry, decompressed if they are stored compressed. Kept on
 * the entry once read: an archive is normally read many times over.
 */
static int PharEntLoad(phl_phar *pPhar,phl_phar_ent *pEnt)
{
	const unsigned char *zFile;
	sxu32 nFile;
	if( pEnt->bLoaded || pEnt->bDir ){
		return 0;
	}
	zFile = (const unsigned char *)SyBlobData(&pPhar->sFile);
	nFile = SyBlobLength(&pPhar->sFile);
	if( pEnt->iOffset < 0 || pEnt->iOffset > (sxi64)nFile
	 || pEnt->nCompSize > nFile - (sxu32)pEnt->iOffset ){
		return -1;
	}
	if( (pEnt->nFlags & PHAR_C_MASK) == 0 ){
		SyBlobAppend(&pEnt->sData,&zFile[pEnt->iOffset],pEnt->nCompSize);
		pEnt->bLoaded = 1;
		return 0;
	}
#ifdef PH7_ENABLE_ZLIB
	if( (pEnt->nFlags & PHAR_C_MASK) == PHAR_C_GZ ){
		z_stream z;
		unsigned char *zOut;
		int rc;
		if( pEnt->nSize == 0 ){
			pEnt->bLoaded = 1;
			return 0;
		}
		zOut = (unsigned char *)SyMemBackendAlloc(&pPhar->pVm->sAllocator,pEnt->nSize);
		if( zOut == 0 ){
			return -1;
		}
		SyZero(&z,sizeof(z));
		/* A phar's and a zip's compressed member is a RAW deflate stream. */
		if( inflateInit2(&z,-MAX_WBITS) != Z_OK ){
			SyMemBackendFree(&pPhar->pVm->sAllocator,zOut);
			return -1;
		}
		z.next_in = (Bytef *)&zFile[pEnt->iOffset];
		z.avail_in = (uInt)pEnt->nCompSize;
		z.next_out = (Bytef *)zOut;
		z.avail_out = (uInt)pEnt->nSize;
		rc = inflate(&z,Z_FINISH);
		inflateEnd(&z);
		if( rc != Z_STREAM_END ){
			SyMemBackendFree(&pPhar->pVm->sAllocator,zOut);
			return -1;
		}
		SyBlobAppend(&pEnt->sData,zOut,pEnt->nSize - z.avail_out);
		SyMemBackendFree(&pPhar->pVm->sAllocator,zOut);
		pEnt->bLoaded = 1;
		return 0;
	}
#endif
	/* BZ2, or a compression this build has no library for: php's own answer
	 * when its build lacks the extension. */
	return -1;
}
/*
 * A zip-based phar's stub and alias are members of the magic `.phar`
 * directory, as a tar's are; its metadata is not (see PharParseZip). A member
 * may be stored compressed, so its bytes are read the way any entry's are.
 */
static void PharZipReadMagic(phl_phar *pPhar)
{
	phl_phar_ent *pEnt;
	for( pEnt = pPhar->pFirst ; pEnt ; pEnt = pEnt->pNext ){
		const char *zName = (const char *)SyBlobData(&pEnt->sName);
		sxu32 nName = SyBlobLength(&pEnt->sName);
		SyBlob *pInto;
		if( pEnt->bDir ){
			continue;
		}
		if( nName == sizeof(".phar/stub.php")-1 && SyMemcmp(zName,".phar/stub.php",nName) == 0 ){
			pInto = &pPhar->sStub;
		}else if( nName == sizeof(".phar/alias.txt")-1
		       && SyMemcmp(zName,".phar/alias.txt",nName) == 0 ){
			pInto = &pPhar->sAlias;
			pPhar->bAliasFromManifest = 1;
		}else{
			continue;
		}
		SyBlobReset(pInto);
		if( PharEntLoad(pPhar,pEnt) == 0 ){
			SyBlobAppend(pInto,SyBlobData(&pEnt->sData),SyBlobLength(&pEnt->sData));
		}
	}
}
/*
 * Open an archive from a PATH, through the engine's own stream layer -- so an
 * archive inside another archive, or one over http://, reads like any other.
 * The whole file is taken at once; see the section comment.
 */
/*
 * The name an archive is KNOWN by. php expands the name it is given before it
 * opens anything (expand_filepath(), CWD_FILEPATH): an existing file is its
 * realpath, and a new one is its directory's realpath joined to the name, so
 * `a.tar`, `./a.tar`, `d/../a.tar` and a symlink to it are all one archive
 * named by its absolute path. That name is what every url the archive answers
 * is built on -- `key()`, `getPathname()`, `getPath()`, `__FILE__` inside it.
 * On Windows php writes it with `/`.
 *
 * Answers 1 with the name in *pOut, 0 when the name is a stream url (left as
 * spelled), and -1 when the directory it would live in does not exist -- which
 * php refuses before it creates anything.
 */
static int PharCanonicalPath(ph7_vm *pVm,const char *zPath,int nPath,SyBlob *pOut)
{
	SyBlob sIn;
	char *zFull;
	int i,rc = -1;
	for( i = 0 ; i + 2 < nPath ; ++i ){
		if( zPath[i] == ':' && zPath[i+1] == '/' && zPath[i+2] == '/' ){
			return 0;
		}
		if( zPath[i] == '/' || zPath[i] == '\\' ){
			break;
		}
	}
	SyBlobInit(&sIn,&pVm->sAllocator);
	SyBlobAppend(&sIn,zPath,(sxu32)nPath);
	SyBlobNullAppend(&sIn);
	SyBlobReset(pOut);
#ifdef __WINNT__
	/* _fullpath() is lexical, which is all a missing name has; the directory
	 * must still exist for php to create anything in it. */
	zFull = _fullpath(0,(const char *)SyBlobData(&sIn),0);
	if( zFull ){
		const ph7_vfs *pVfs = pVm->pEngine ? pVm->pEngine->pVfs : 0;
		sxu32 n = (sxu32)SyStrlen(zFull),j;
		for( j = n ; j > 0 && zFull[j-1] != '\\' && zFull[j-1] != '/' ; --j ){}
		if( j > 0 ){
			char c = zFull[j > 3 ? j-1 : j];
			zFull[j > 3 ? j-1 : j] = 0;
			rc = (pVfs && pVfs->xIsdir && pVfs->xIsdir(zFull) == PH7_OK) ? 1 : -1;
			zFull[j > 3 ? j-1 : j] = c;
		}
		if( rc == 1 ){
			for( j = 0 ; j < n ; ++j ){
				if( zFull[j] == '\\' ){
					zFull[j] = '/';
				}
			}
			SyBlobAppend(pOut,zFull,n);
		}
		free(zFull);
	}
#else
	zFull = realpath((const char *)SyBlobData(&sIn),0);
	if( zFull ){
		SyBlobAppend(pOut,zFull,(sxu32)SyStrlen(zFull));
		free(zFull);
		rc = 1;
	}else{
		/* Not there yet: the directory's real path, then the name as written. */
		const char *zIn = (const char *)SyBlobData(&sIn);
		int nDir = nPath;
		while( nDir > 0 && zIn[nDir-1] != '/' ){
			nDir--;
		}
		if( nDir < nPath ){
			char *zDir;
			((char *)zIn)[nDir > 1 ? nDir-1 : nDir] = 0;
			zDir = realpath(nDir > 0 ? zIn : ".",0);
			if( zDir ){
				sxu32 nReal = (sxu32)SyStrlen(zDir);
				SyBlobAppend(pOut,zDir,nReal);
				if( nReal == 0 || zDir[nReal-1] != '/' ){
					SyBlobAppend(pOut,"/",1);
				}
				SyBlobAppend(pOut,&zPath[nDir],(sxu32)(nPath - nDir));
				free(zDir);
				rc = 1;
			}
		}
	}
#endif
	SyBlobRelease(&sIn);
	return rc;
}
/* php's reader-agnostic refusal, a whole sentence naming the file. */
static const char * PharCorruptSentence(phl_phar *pPhar,const char *zWhy)
{
	ph7_vm *pVm = pPhar->pVm;
	SyBlobReset(&pVm->sPharErr);
	SyBlobFormat(&pVm->sPharErr,"internal corruption of phar \"%.*s\" (%s)",
		(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath),zWhy);
	SyBlobNullAppend(&pVm->sPharErr);
	return (const char *)SyBlobData(&pVm->sPharErr);
}
/* Is this reason a sentence of its own, which every door repeats as it is? */
static int PharWholeSentence(const char *zErr)
{
	static const char * const azWhole[] = {
		"phar error: ","phar \"","internal corruption of phar \"",
		"manifest cannot be larger ","in phar \"","unable to decompress ","zero-length filename "
	};
	sxu32 i;
	for( i = 0 ; zErr && i < SX_ARRAYSIZE(azWhole) ; ++i ){
		if( SyStrncmp(zErr,azWhole[i],(sxu32)SyStrlen(azWhole[i])) == 0 ){
			return 1;
		}
	}
	return 0;
}
static phl_phar * PharAliasHolder(ph7_vm *pVm,const char *zAlias,int nAlias,phl_phar *pSelf);
static int PharFreeAlias(phl_phar *pHolder);
static phl_phar * PharOpenPath(ph7_vm *pVm,const char *zPath,int nPath,const char **pzErr)
{
	const ph7_io_stream *pStream;
	const char *zTail;
	phl_phar *pPhar;
	void *pHandle;
	SyBlob sPath;
	int rc;
	*pzErr = 0;
	SyBlobInit(&sPath,&pVm->sAllocator);
	if( PharCanonicalPath(pVm,zPath,nPath,&sPath) > 0 ){
		nPath = (int)SyBlobLength(&sPath);
	}else{
		SyBlobReset(&sPath);
		SyBlobAppend(&sPath,zPath,(sxu32)nPath);
	}
	SyBlobNullAppend(&sPath);
	zPath = (const char *)SyBlobData(&sPath);
	pPhar = PharFindByPath(pVm,zPath,nPath);
	if( pPhar ){
		SyBlobRelease(&sPath);
		return pPhar;
	}
	zTail = (const char *)SyBlobData(&sPath);
	pStream = PH7_VmGetStreamDevice(pVm,&zTail,nPath);
	if( pStream == 0 ){
		SyBlobRelease(&sPath);
		*pzErr = "unable to open phar for reading";
		return 0;
	}
	pHandle = PH7_StreamOpenHandle(pVm,pStream,zTail,PH7_IO_OPEN_RDONLY,FALSE,0,FALSE,0,0);
	if( pHandle == 0 ){
		SyBlobRelease(&sPath);
		*pzErr = "unable to open phar for reading";
		return 0;
	}
	pPhar = (phl_phar *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(phl_phar));
	if( pPhar == 0 ){
		PH7_StreamCloseHandle(pStream,pHandle);
		SyBlobRelease(&sPath);
		*pzErr = "unable to open phar for reading";
		return 0;
	}
	SyZero(pPhar,sizeof(*pPhar));
	pPhar->pVm = pVm;
	SyBlobInit(&pPhar->sPath,&pVm->sAllocator);
	SyBlobInit(&pPhar->sAlias,&pVm->sAllocator);
	SyBlobInit(&pPhar->sUrlAlias,&pVm->sAllocator);
	SyBlobInit(&pPhar->sStub,&pVm->sAllocator);
	SyBlobInit(&pPhar->sMeta,&pVm->sAllocator);
	SyBlobInit(&pPhar->sFile,&pVm->sAllocator);
	SyBlobInit(&pPhar->sSig,&pVm->sAllocator);
	SyBlobInit(&pPhar->sPrivKey,&pVm->sAllocator);
	SyBlobAppend(&pPhar->sPath,zPath,(sxu32)nPath);
	PH7_StreamReadWholeFile(pHandle,pStream,&pPhar->sFile);
	PH7_StreamCloseHandle(pStream,pHandle);
	SyBlobRelease(&sPath);
	{
		const unsigned char *zFile = (const unsigned char *)SyBlobData(&pPhar->sFile);
		sxu32 nFile = SyBlobLength(&pPhar->sFile);
		sxu32 nOff = 0;
		const char *zErr = "internal corruption of phar (truncated manifest header)";
		/* A whole-archive compression comes off first, and the hunt starts
		 * over on what it held (php allows three rounds). */
		{
			int nRound = 3;
			while( nFile >= 3 && ((zFile[0] == 0x1f && zFile[1] == 0x8b && zFile[2] == 0x08)
			 || (zFile[0] == 'B' && zFile[1] == 'Z' && zFile[2] == 'h')) ){
				const char *zWhy = 0;
				if( zFile[0] == 'B' ){
					/* There is no bzip2 here: php's answer when its own bz2
					 * extension is not loaded. */
					zWhy = "unable to decompress bzipped phar archive \"%.*s\" to temporary file, enable bz2 extension in php.ini";
				}else{
#ifdef PH7_ENABLE_ZLIB
					SyBlob sOut;
					SyBlobInit(&sOut,&pVm->sAllocator);
					int rcGz = PharGunzip(zFile,nFile,&sOut);
					if( rcGz != 0 ){
						if( rcGz == -2 ){
							/* php's zlib.inflate filter says so first. */
							PH7_VmThrowError(pVm,pVm->pCalleeName,8 /* E_NOTICE */,"zlib: data error");
						}
						zWhy = "unable to decompress gzipped phar archive \"%.*s\" to temporary file";
					}else{
						SyBlobReset(&pPhar->sFile);
						SyBlobAppend(&pPhar->sFile,SyBlobData(&sOut),SyBlobLength(&sOut));
						zFile = (const unsigned char *)SyBlobData(&pPhar->sFile);
						nFile = SyBlobLength(&pPhar->sFile);
						pPhar->bWholeGz = 1;
						if( --nRound == 0 ){
							zWhy = "unable to decompress gzipped phar archive \"%.*s\"";
						}
					}
					SyBlobRelease(&sOut);
#else
					zWhy = "unable to decompress gzipped phar archive \"%.*s\" to temporary file, enable zlib extension in php.ini";
#endif
				}
				if( zWhy ){
					*pzErr = PharPharRefuse(pPhar,zWhy);
					PharFree(pPhar);
					return 0;
				}
			}
		}
		/* php looks at the archive's FIRST bytes before it hunts for the
		 * halt token: a tar-based or zip-based phar carries its stub as an
		 * entry, so `__HALT_COMPILER();` is inside it too. */
		if( nFile < 18 ){
			/* php's halt-token hunt reads 1024-byte windows, and any read
			 * shorter than the token is this refusal -- the first included. */
			zErr = PharCorruptSentence(pPhar,"truncated entry");
			rc = -1;
		}else if( SyMemcmp(zFile,"PK\x03\x04",4) == 0 ){
			rc = PharParseZip(pPhar,zFile,nFile,&zErr);
			if( rc == 0 ){
				PharZipReadMagic(pPhar);
			}
		}else if( PharLooksLikeTar(zFile,nFile,(const char *)SyBlobData(&pPhar->sPath),
				(int)SyBlobLength(&pPhar->sPath)) ){
			rc = PharParseTar(pPhar,zFile,nFile,&zErr);
		}else if( PharFindManifest(zFile,nFile,&nOff) ){
			rc = PharParsePhar(pPhar,zFile,nFile,nOff,&zErr);
		}else{
			/* No token anywhere. The hunt ends on a short read -- a window
			 * that came back with fewer bytes than the token, which the last
			 * one does when the size is 1-17 past a multiple of 1024 and when
			 * it is an exact multiple (the read that finds the end returns
			 * nothing) -- or on the end itself. */
			sxu32 nTail = nFile % 1024;
			zErr = PharCorruptSentence(pPhar,(nTail == 0 || nTail < 18)
				? "truncated entry" : "__HALT_COMPILER(); not found");
			rc = -1;
		}
		if( rc != 0 ){
			*pzErr = zErr;
			PharFree(pPhar);
			return 0;
		}
		/* What the archive IS comes from its contents, not its name: php's
		 * own format is always executable, and a tar or a zip is one only
		 * when it carries a `.phar/stub.php`. */
		pPhar->bData = (pPhar->iFormat == PHAR_FORMAT_TAR || pPhar->iFormat == PHAR_FORMAT_ZIP)
			&& PharFindName(pPhar,".phar/stub.php",sizeof(".phar/stub.php")-1) == 0;
	}
	if( pPhar->iSigType != 0 && !pPhar->bSigVerified ){
		if( PharVerifySignature(pPhar,0) != 0 ){
			/* php names the ALGORITHM and its own reason:
			 * `phar "…" SHA512 signature could not be verified: broken
			 * signature`. The caller assembles the sentence; what travels here
			 * is everything after the archive's name. */
			*pzErr = PharSigFailure(pPhar);
			PharFree(pPhar);
			return 0;
		}
	}
	if( SyBlobLength(&pPhar->sAlias) > 0 ){
		/* The alias the archive STORES, against the archives already open:
		 * one that still uses it keeps it, and this archive is not opened.
		 * Each reader words the refusal its own way. */
		phl_phar *pHolder = PharAliasHolder(pVm,(const char *)SyBlobData(&pPhar->sAlias),
			(int)SyBlobLength(&pPhar->sAlias),0);
		if( pHolder && PharFreeAlias(pHolder) != 0 ){
			int n = (int)SyBlobLength(&pPhar->sPath);
			const char *z = (const char *)SyBlobData(&pPhar->sPath);
			SyBlobReset(&pVm->sPharErr);
			if( pPhar->iFormat == PHAR_FORMAT_TAR ){
				SyBlobFormat(&pVm->sPharErr,
					"phar error: Unable to add tar-based phar \"%.*s\", alias is already in use",n,z);
			}else if( pPhar->iFormat == PHAR_FORMAT_ZIP ){
				SyBlobFormat(&pVm->sPharErr,
					"phar error: Unable to add zip-based phar \"%.*s\" with implicit alias, alias is already in use",n,z);
			}else{
				SyBlobFormat(&pVm->sPharErr,
					"Cannot open archive \"%.*s\", alias is already in use by existing archive",n,z);
			}
			SyBlobNullAppend(&pVm->sPharErr);
			*pzErr = (const char *)SyBlobData(&pVm->sPharErr);
			PharFree(pPhar);
			return 0;
		}
	}
	pPhar->pNext = (phl_phar *)pVm->pPhars;
	pVm->pPhars = pPhar;
	return pPhar;
}
/* Takes an archive this run read back out of the registry and frees it. */
static void PharForget(phl_phar *pPhar)
{
	ph7_vm *pVm = pPhar->pVm;
	phl_phar **pp = (phl_phar **)&pVm->pPhars;
	while( *pp && *pp != pPhar ){
		pp = &(*pp)->pNext;
	}
	if( *pp ){
		*pp = pPhar->pNext;
	}
	PharFree(pPhar);
}
/*
 * One user of an archive lets it go. php forgets an archive with nothing in
 * its manifest the moment the last user does (phar_archive_delref): a new one
 * never written, or one whose entries were all deleted -- and one compressed as
 * a whole that has no alias, such as a conversion wrote. A later door finds no
 * archive by that name, and reads the file again if there is one -- which a
 * phar with no entries is refused as.
 */
static void PharUnref(phl_phar *pPhar)
{
	if( --pPhar->nRef <= 0 && (pPhar->nEnt == 0
	 || (pPhar->bWholeGz && pPhar->bNoAlias && SyBlobLength(&pPhar->sAlias) == 0)) ){
		PharForget(pPhar);
	}
}
/* An open PharOpenPath refused because the alias the archive stores is in use:
 * a whole sentence of its own, which every door repeats as it is. */
static int PharAliasRefusal(const char *zErr)
{
	return zErr && (SyStrncmp(zErr,"Cannot open archive \"",sizeof("Cannot open archive \"")-1) == 0
		|| SyStrncmp(zErr,"phar error: Unable to add ",sizeof("phar error: Unable to add ")-1) == 0);
}
/* The archive OTHER than pSelf whose urls go by this alias, or 0. */
static phl_phar * PharAliasHolder(ph7_vm *pVm,const char *zAlias,int nAlias,phl_phar *pSelf)
{
	phl_phar *p;
	if( nAlias < 1 ){
		return 0;
	}
	for( p = (phl_phar *)pVm->pPhars ; p ; p = p->pNext ){
		const SyBlob *pName = SyBlobLength(&p->sUrlAlias) > 0 ? &p->sUrlAlias : &p->sAlias;
		if( p != pSelf && (int)SyBlobLength(pName) == nAlias
		 && SyMemcmp(SyBlobData(pName),zAlias,(sxu32)nAlias) == 0 ){
			return p;
		}
	}
	return 0;
}
/*
 * php's phar_free_alias: an archive another one asks for the alias of keeps it
 * while anything still uses it, and is otherwise dropped from the run without a
 * word -- its alias goes to the asker, and its own path reads it afresh next
 * time. Answers 0 when the alias is free now.
 */
static int PharFreeAlias(phl_phar *pHolder)
{
	if( pHolder->nRef > 0 ){
		return -1;
	}
	PharForget(pHolder);
	return 0;
}
/*
 * The alias an open NAMES, against the archives already open. php asks its
 * alias map before it looks for the file, so an alias another archive holds
 * refuses the open of one not open yet -- a new one included -- before
 * anything is read. An archive already open is not asked: php finds it by its
 * name first, and the alias it is handed then names it nowhere.
 */
static int PharAliasPreCheck(ph7_vm *pVm,const char *zPath,int nPath,
	const char *zAlias,int nAlias,SyBlob *pErr)
{
	phl_phar *pHolder;
	SyBlob sPath;
	int rc = 0;
	SyBlobInit(&sPath,&pVm->sAllocator);
	if( PharCanonicalPath(pVm,zPath,nPath,&sPath) <= 0 ){
		SyBlobReset(&sPath);
		SyBlobAppend(&sPath,zPath,(sxu32)nPath);
	}
	if( PharFindByPath(pVm,(const char *)SyBlobData(&sPath),(int)SyBlobLength(&sPath)) == 0 ){
		pHolder = PharAliasHolder(pVm,zAlias,nAlias,0);
		if( pHolder && PharFreeAlias(pHolder) != 0 ){
			SyBlobFormat(pErr,"alias \"%.*s\" is already used for archive \"%.*s\" cannot be overloaded with \"%.*s\"",
				nAlias,zAlias,(int)SyBlobLength(&pHolder->sPath),(const char *)SyBlobData(&pHolder->sPath),
				(int)SyBlobLength(&sPath),(const char *)SyBlobData(&sPath));
			rc = -1;
		}
	}
	SyBlobRelease(&sPath);
	return rc;
}
/*
 * The alias an open names, against the one the archive already has (php's
 * phar_get_archive, and its three readers). An archive open since earlier in
 * the run whose alias is its OWN -- stored in it, or named when it was created
 * or by setAlias() -- refuses any other; one whose alias is only temporary (the
 * file stores none) is filed under the new name, which its urls then go by,
 * while getAlias() keeps answering the first. An archive read just now that
 * stores an alias refuses another if it is a plain phar, and keeps its own
 * without a word if it is a tar or a zip. Answers the refusal, or 0.
 */
static int PharTakeAlias(phl_phar *pPhar,int bFresh,const char *zAlias,int nAlias,SyBlob *pErr)
{
	int bSame;
	if( nAlias < 1 ){
		return 0;
	}
	bSame = (int)SyBlobLength(&pPhar->sAlias) == nAlias
		&& SyMemcmp(SyBlobData(&pPhar->sAlias),zAlias,(sxu32)nAlias) == 0;
	if( bFresh ){
		if( !pPhar->bAliasFromManifest ){
			SyBlobReset(&pPhar->sAlias);
			SyBlobAppend(&pPhar->sAlias,zAlias,(sxu32)nAlias);
			pPhar->bTmpAlias = 1;
			return 0;
		}
		if( pPhar->iFormat != PHAR_FORMAT_PHAR || bSame ){
			return 0;
		}
		SyBlobFormat(pErr,"cannot load phar \"%.*s\" with implicit alias \"%.*s\" under different alias \"%.*s\"",
			(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath),
			(int)SyBlobLength(&pPhar->sAlias),(const char *)SyBlobData(&pPhar->sAlias),nAlias,zAlias);
		return -1;
	}
	if( (SyBlobLength(&pPhar->sAlias) > 0 && !pPhar->bTmpAlias) || pPhar->bAliasSealed ){
		if( bSame && !pPhar->bAliasSealed ){
			return 0;
		}
		SyBlobFormat(pErr,"alias \"%.*s\" is already used for archive \"%.*s\" cannot be overloaded with \"%.*s\"",
			nAlias,zAlias,(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath),
			(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath));
		return -1;
	}
	if( PharAliasHolder(pPhar->pVm,zAlias,nAlias,pPhar) ){
		/* php's map already files that name under another archive, and an add
		 * never replaces: the alias keeps naming that one. */
		return 0;
	}
	SyBlobReset(&pPhar->sUrlAlias);
	SyBlobAppend(&pPhar->sUrlAlias,zAlias,(sxu32)nAlias);
	return 0;
}
/* ------------------------------------------------------------------ */
/* Writing an archive back out                                         */
/* ------------------------------------------------------------------ */
static void PharPut32(SyBlob *pOut,sxu32 v)
{
	unsigned char z[4];
	z[0] = (unsigned char)(v & 0xFF);
	z[1] = (unsigned char)((v >> 8) & 0xFF);
	z[2] = (unsigned char)((v >> 16) & 0xFF);
	z[3] = (unsigned char)((v >> 24) & 0xFF);
	SyBlobAppend(pOut,z,4);
}
#ifdef PH7_ENABLE_OPENSSL
/*
 * Sign what has been written so far with the private key
 * `setSignatureAlgorithm()` was handed. Answers -1 without touching the output
 * when there is no key or the key will not parse, which is what makes php's
 * two refusals ("unable to write to phar … with requested openssl signature"
 * for no key, "unable to process private key" for a bad one) two different
 * sentences.
 */
static int PharSignOpenSsl(phl_phar *pPhar,SyBlob *pOut,int iSig,sxu32 *pnSigLen)
{
	BIO *pBio;
	EVP_PKEY *pKey = 0;
	EVP_MD_CTX *pMdCtx;
	const EVP_MD *pMd;
	unsigned char *zSig = 0;
	size_t nSig = 0;
	int rc = -1;
	if( SyBlobLength(&pPhar->sPrivKey) < 1 ){
		return -1;
	}
	pBio = BIO_new_mem_buf(SyBlobData(&pPhar->sPrivKey),(int)SyBlobLength(&pPhar->sPrivKey));
	if( pBio ){
		pKey = PEM_read_bio_PrivateKey(pBio,0,0,0);
		BIO_free(pBio);
	}
	ERR_clear_error();
	if( pKey == 0 ){
		return -1;
	}
	switch( iSig ){
		case PHAR_SIG_OPENSSL_SHA256: pMd = EVP_sha256(); break;
		case PHAR_SIG_OPENSSL_SHA512: pMd = EVP_sha512(); break;
		default:                      pMd = EVP_sha1();   break;
	}
	pMdCtx = EVP_MD_CTX_new();
	if( pMdCtx && EVP_DigestSignInit(pMdCtx,0,pMd,0,pKey) == 1
	 && EVP_DigestSign(pMdCtx,0,&nSig,(const unsigned char *)SyBlobData(pOut),
			(size_t)SyBlobLength(pOut)) == 1 ){
		zSig = (unsigned char *)SyMemBackendAlloc(&pPhar->pVm->sAllocator,(sxu32)nSig);
		if( zSig && EVP_DigestSign(pMdCtx,zSig,&nSig,(const unsigned char *)SyBlobData(pOut),
				(size_t)SyBlobLength(pOut)) == 1 ){
			SyBlobAppend(pOut,zSig,(sxu32)nSig);
			*pnSigLen = (sxu32)nSig;
			rc = 0;
		}
	}
	if( zSig ){ SyMemBackendFree(&pPhar->pVm->sAllocator,zSig); }
	if( pMdCtx ){ EVP_MD_CTX_free(pMdCtx); }
	EVP_PKEY_free(pKey);
	ERR_clear_error();
	return rc;
}
#endif /* PH7_ENABLE_OPENSSL */
static void PharPut16(SyBlob *pOut,sxu32 v)
{
	unsigned char z[2];
	z[0] = (unsigned char)(v & 0xFF);
	z[1] = (unsigned char)((v >> 8) & 0xFF);
	SyBlobAppend(pOut,z,2);
}
static void PharPut16BE(SyBlob *pOut,sxu32 v)
{
	unsigned char z[2];
	z[0] = (unsigned char)((v >> 8) & 0xFF);
	z[1] = (unsigned char)(v & 0xFF);
	SyBlobAppend(pOut,z,2);
}
static sxu32 PharCrc32(const unsigned char *z,sxu32 n)
{
	SumContext sCtx;
	unsigned char zOut[4];
	SumInit(&sCtx,SUM_CRC32B);
	SumUpdate(&sCtx,z,n);
	SumFinal(&sCtx,zOut);
	/* SumFinal writes the digest MSB first; the wire wants the NUMBER. */
	return ((sxu32)zOut[0] << 24) | ((sxu32)zOut[1] << 16)
	     | ((sxu32)zOut[2] << 8) | (sxu32)zOut[3];
}
/* The bytes an entry is STORED as, compressing them when its flags say so. */
static int PharEntStored(phl_phar *pPhar,phl_phar_ent *pEnt,SyBlob *pOut)
{
	if( PharEntLoad(pPhar,pEnt) != 0 ){
		return -1;
	}
	if( (pEnt->nFlags & PHAR_C_MASK) == 0 || pEnt->bDir ){
		SyBlobAppend(pOut,SyBlobData(&pEnt->sData),SyBlobLength(&pEnt->sData));
		return 0;
	}
#ifdef PH7_ENABLE_ZLIB
	if( (pEnt->nFlags & PHAR_C_MASK) == PHAR_C_GZ ){
		z_stream z;
		unsigned char *zBuf;
		uLong nBound;
		int rc;
		SyZero(&z,sizeof(z));
		if( deflateInit2(&z,Z_DEFAULT_COMPRESSION,Z_DEFLATED,-MAX_WBITS,8,
				Z_DEFAULT_STRATEGY) != Z_OK ){
			return -1;
		}
		nBound = deflateBound(&z,(uLong)SyBlobLength(&pEnt->sData)) + 32;
		zBuf = (unsigned char *)SyMemBackendAlloc(&pPhar->pVm->sAllocator,(sxu32)nBound);
		if( zBuf == 0 ){
			deflateEnd(&z);
			return -1;
		}
		z.next_in = (Bytef *)SyBlobData(&pEnt->sData);
		z.avail_in = (uInt)SyBlobLength(&pEnt->sData);
		z.next_out = (Bytef *)zBuf;
		z.avail_out = (uInt)nBound;
		rc = deflate(&z,Z_FINISH);
		deflateEnd(&z);
		if( rc != Z_STREAM_END ){
			SyMemBackendFree(&pPhar->pVm->sAllocator,zBuf);
			return -1;
		}
		SyBlobAppend(pOut,zBuf,(sxu32)(nBound - z.avail_out));
		SyMemBackendFree(&pPhar->pVm->sAllocator,zBuf);
		return 0;
	}
#endif
	return -1;
}
/* php's default stub, which is what an archive gets when nobody set one. */
static void PharDefaultStub(SyBlob *pOut)
{
	static const char zStub[] =
		"<?php __HALT_COMPILER(); ?>\r\n";
	SyBlobAppend(pOut,zStub,(sxu32)sizeof(zStub)-1);
}
/*
 * Append the digest of everything in pOut so far, in the archive's signature
 * kind (php 8 signs with SHA-256 unless told otherwise). Both the phar and the
 * tar writer sign this way; only where the bytes then go differs.
 */
static int PharAppendDigest(phl_phar *pPhar,SyBlob *pOut,int *piSig,sxu32 *pnSigLen)
{
	int rc = 0;
	SHA1Context sSha;
	unsigned char zDigest[20];
	sxu32 nSigLen;
	int iSig = pPhar->iSigType ? pPhar->iSigType : PHAR_SIG_SHA256;
	nSigLen = 20;
	if( iSig == PHAR_SIG_SHA512 ){
		SHA512Context sS;
		unsigned char zD[64];
		SHA512Init(&sS);
		SHA512Update(&sS,(const unsigned char *)SyBlobData(pOut),SyBlobLength(pOut));
		SHA512Final(&sS,zD);
		SyBlobAppend(pOut,zD,64);
		nSigLen = 64;
	}else if( iSig == PHAR_SIG_SHA256 ){
		SHA256Context sS;
		unsigned char zD[32];
		SHA256Init(&sS);
		SHA256Update(&sS,(const unsigned char *)SyBlobData(pOut),SyBlobLength(pOut));
		SHA256Final(&sS,zD);
		SyBlobAppend(pOut,zD,32);
		nSigLen = 32;
	}else if( iSig == PHAR_SIG_MD5 ){
		MD5Context sM;
		unsigned char zD[16];
		MD5Init(&sM);
		MD5Update(&sM,(const unsigned char *)SyBlobData(pOut),SyBlobLength(pOut));
		MD5Final(zD,&sM);
		SyBlobAppend(pOut,zD,16);
		nSigLen = 16;
#ifdef PH7_ENABLE_OPENSSL
	}else if( iSig == PHAR_SIG_OPENSSL || iSig == PHAR_SIG_OPENSSL_SHA256
	       || iSig == PHAR_SIG_OPENSSL_SHA512 ){
		/* An RSA signature over everything written so far, and the only
		 * signature that needs a KEY. Its block carries its own length
		 * ahead of the flags, which is four bytes more than a hash's. */
		if( PharSignOpenSsl(pPhar,pOut,iSig,&nSigLen) != 0 ){
			rc = -1;
		}
#endif
	}else{
		iSig = PHAR_SIG_SHA1;
		SHA1Init(&sSha);
		SHA1Update(&sSha,(const unsigned char *)SyBlobData(pOut),SyBlobLength(pOut));
		SHA1Final(&sSha,zDigest);
		SyBlobAppend(pOut,zDigest,20);
	}
	*piSig = iSig;
	*pnSigLen = nSigLen;
	return rc;
}
/*
 * php's own format, written the way php writes it: the stub, then the manifest
 * (whose first word is the length of everything after it), then every entry's
 * stored bytes in manifest order, then the signature block.
 */
static int PharBuildPhar(phl_phar *pPhar,SyBlob *pOut)
{
	SyBlob sManifest,sData;
	phl_phar_ent *pEnt;
	ph7_vm *pVm = pPhar->pVm;
	sxu32 nFlags = PHAR_GF_SIGNED;
	int rc = 0;
	SyBlobInit(&sManifest,&pVm->sAllocator);
	SyBlobInit(&sData,&pVm->sAllocator);
	if( SyBlobLength(&pPhar->sStub) > 0 ){
		SyBlobAppend(pOut,SyBlobData(&pPhar->sStub),SyBlobLength(&pPhar->sStub));
	}else{
		PharDefaultStub(pOut);
	}
	PharPut32(&sManifest,pPhar->nEnt);
	PharPut16BE(&sManifest,PHAR_API_WORD);
	PharPut32(&sManifest,nFlags);
	if( pPhar->bTmpAlias ){
		PharPut32(&sManifest,0);
	}else{
		PharPut32(&sManifest,SyBlobLength(&pPhar->sAlias));
		if( SyBlobLength(&pPhar->sAlias) > 0 ){
			SyBlobAppend(&sManifest,SyBlobData(&pPhar->sAlias),SyBlobLength(&pPhar->sAlias));
		}
	}
	PharPut32(&sManifest,SyBlobLength(&pPhar->sMeta));
	if( SyBlobLength(&pPhar->sMeta) > 0 ){
		SyBlobAppend(&sManifest,SyBlobData(&pPhar->sMeta),SyBlobLength(&pPhar->sMeta));
	}
	for( pEnt = pPhar->pFirst ; pEnt ; pEnt = pEnt->pNext ){
		SyBlob sStored;
		sxu32 nStored;
		SyBlobInit(&sStored,&pVm->sAllocator);
		if( PharEntStored(pPhar,pEnt,&sStored) != 0 ){
			SyBlobRelease(&sStored);
			rc = -1;
			break;
		}
		nStored = SyBlobLength(&sStored);
		pEnt->nSize = SyBlobLength(&pEnt->sData);
		pEnt->nCompSize = pEnt->bDir ? 0 : nStored;
		pEnt->nCrc = PharCrc32((const unsigned char *)SyBlobData(&pEnt->sData),
			SyBlobLength(&pEnt->sData));
		PharPut32(&sManifest,SyBlobLength(&pEnt->sName) + (pEnt->bDir ? 1 : 0));
		SyBlobAppend(&sManifest,SyBlobData(&pEnt->sName),SyBlobLength(&pEnt->sName));
		if( pEnt->bDir ){
			SyBlobAppend(&sManifest,"/",1);
		}
		PharPut32(&sManifest,pEnt->nSize);
		PharPut32(&sManifest,(sxu32)pEnt->iTime);
		PharPut32(&sManifest,pEnt->nCompSize);
		PharPut32(&sManifest,pEnt->nCrc);
		PharPut32(&sManifest,pEnt->nFlags);
		PharPut32(&sManifest,SyBlobLength(&pEnt->sMeta));
		if( SyBlobLength(&pEnt->sMeta) > 0 ){
			SyBlobAppend(&sManifest,SyBlobData(&pEnt->sMeta),SyBlobLength(&pEnt->sMeta));
		}
		if( !pEnt->bDir ){
			SyBlobAppend(&sData,SyBlobData(&sStored),nStored);
		}
		SyBlobRelease(&sStored);
	}
	if( rc == 0 ){
		PharPut32(pOut,SyBlobLength(&sManifest));
		SyBlobAppend(pOut,SyBlobData(&sManifest),SyBlobLength(&sManifest));
		SyBlobAppend(pOut,SyBlobData(&sData),SyBlobLength(&sData));
		/* The signature covers everything written so far. */
		{
			int iSig;
			sxu32 nSigLen;
			rc = PharAppendDigest(pPhar,pOut,&iSig,&nSigLen);
			if( rc == 0 ){
				int bWide = 0;
#ifdef PH7_ENABLE_OPENSSL
				bWide = iSig == PHAR_SIG_OPENSSL || iSig == PHAR_SIG_OPENSSL_SHA256
				     || iSig == PHAR_SIG_OPENSSL_SHA512;
				if( bWide ){
					PharPut32(pOut,nSigLen);
				}
#endif
				PharPut32(pOut,(sxu32)iSig);
				SyBlobAppend(pOut,"GBMB",4);
				pPhar->iSigType = iSig;
				/* Keep the signature: `getSignature()` answers it without
				 * re-reading the file. */
				SyBlobReset(&pPhar->sSig);
				SyBlobAppend(&pPhar->sSig,
					(const char *)SyBlobData(pOut) + SyBlobLength(pOut) - 8
						- (bWide ? 4 : 0) - nSigLen,nSigLen);
			}
		}
	}
	SyBlobRelease(&sManifest);
	SyBlobRelease(&sData);
	return rc;
}
/* ustar, with a GNU long-name record for anything past 100 bytes. */
static void PharTarField(SyBlob *pOut,const char *zVal,int nVal,int nWidth)
{
	static const char zZero[512] = { 0 };
	if( nVal > nWidth ){
		nVal = nWidth;
	}
	SyBlobAppend(pOut,zVal,(sxu32)nVal);
	SyBlobAppend(pOut,zZero,(sxu32)(nWidth - nVal));
}
static void PharTarOct(SyBlob *pOut,sxi64 iVal,int nWidth)
{
	char zBuf[24];
	int i;
	for( i = nWidth - 2 ; i >= 0 ; --i ){
		zBuf[i] = (char)('0' + (int)(iVal & 7));
		iVal >>= 3;
	}
	zBuf[nWidth-1] = 0;
	SyBlobAppend(pOut,zBuf,(sxu32)nWidth);
}
static void PharTarHeader(SyBlob *pOut,const char *zName,int nName,sxi64 nSize,
	sxi64 iTime,sxu32 nMode,char cType,const SyBlob *pLink)
{
	static const char zZero[512] = { 0 };
	sxu32 nStart = SyBlobLength(pOut);
	unsigned char *z;
	sxu32 nSum = 0,i;
	PharTarField(pOut,zName,nName,100);
	PharTarOct(pOut,(sxi64)(nMode & 0777),8);
	SyBlobAppend(pOut,zZero,16);        /* uid and gid: php leaves both unset */
	PharTarOct(pOut,nSize,12);
	PharTarOct(pOut,iTime,12);
	SyBlobAppend(pOut,"        ",8);   /* checksum field, blank while computed */
	SyBlobAppend(pOut,&cType,1);
	if( pLink && SyBlobLength(pLink) > 0 ){
		PharTarField(pOut,(const char *)SyBlobData(pLink),(int)SyBlobLength(pLink),100);
	}else{
		SyBlobAppend(pOut,zZero,100);  /* link name */
	}
	SyBlobAppend(pOut,"ustar",5);
	SyBlobAppend(pOut,zZero,1);
	SyBlobAppend(pOut,"00",2);
	SyBlobAppend(pOut,zZero,32+32+8+8+155+12);
	z = (unsigned char *)SyBlobData(pOut) + nStart;
	for( i = 0 ; i < 512 ; ++i ){
		nSum += z[i];
	}
	{
		char zSum[8];
		sxi64 v = (sxi64)nSum;
		int k;
		for( k = 5 ; k >= 0 ; --k ){
			zSum[k] = (char)('0' + (int)(v & 7));
			v >>= 3;
		}
		zSum[6] = 0;
		zSum[7] = ' ';
		SyMemcpy(zSum,&z[148],8);
	}
}
static void PharTarPad(SyBlob *pOut)
{
	static const char zZero[512] = { 0 };
	sxu32 n = SyBlobLength(pOut) % 512;
	if( n ){
		SyBlobAppend(pOut,zZero,512 - n);
	}
}
/* Give an entry these bytes, making it at the END of the archive when it is
 * not there yet -- where php's manifest puts a name it has not seen. */
static void PharTarPut(phl_phar *pPhar,const char *zName,const void *pData,sxu32 nData,
	sxu32 nMode,sxi64 iTime)
{
	phl_phar_ent *pEnt = PharEntByName(pPhar,zName,(sxu32)SyStrlen(zName));
	if( pEnt == 0 ){
		pEnt = PharNewEnt(pPhar,zName,(int)SyStrlen(zName));
		if( pEnt == 0 ){
			return;
		}
	}
	SyBlobReset(&pEnt->sData);
	SyBlobAppend(&pEnt->sData,pData,nData);
	pEnt->bLoaded = 1;
	pEnt->nSize = pEnt->nCompSize = nData;
	pEnt->nFlags = nMode;
	pEnt->iTime = iTime;
}
static void PharTarDrop(phl_phar *pPhar,const char *zName,sxu32 nName)
{
	phl_phar_ent *pEnt,*pPrev = 0;
	for( pEnt = pPhar->pFirst ; pEnt ; pPrev = pEnt, pEnt = pEnt->pNext ){
		if( SyBlobLength(&pEnt->sName) == nName
		 && SyMemcmp(SyBlobData(&pEnt->sName),zName,nName) == 0 ){
			if( pPrev ){
				pPrev->pNext = pEnt->pNext;
			}else{
				pPhar->pFirst = pEnt->pNext;
			}
			if( pPhar->pLast == pEnt ){
				pPhar->pLast = pPrev;
			}
			pPhar->nEnt--;
			PharEntFree(pPhar->pVm,pEnt);
			return;
		}
	}
}
/*
 * Before a tar or a zip is written, the archive's properties become the members
 * of the magic `.phar` directory php keeps them in (PharTarReadMagic and
 * PharZipReadMagic are the other half). An executable archive always has a stub -- php's own one-liner when
 * the script set none -- and an alias only when one was asked for. Metadata
 * is written for a data archive too.
 */
static void PharTarWriteMagic(phl_phar *pPhar)
{
	static const char zTarStub[] = "<?php // tar-based phar archive stub file\n__HALT_COMPILER();";
	static const char zZipStub[] = "<?php // zip-based phar archive stub file\n__HALT_COMPILER();";
	static const char zMetaDir[] = ".phar/.metadata/";
	static const char zMetaBin[] = "/.metadata.bin";
	phl_phar_ent *pEnt,*pNext;
	sxi64 iNow = (sxi64)time(0);
	SyBlob sName;
	if( !pPhar->bData ){
		if( SyBlobLength(&pPhar->sAlias) > 0 && !pPhar->bTmpAlias ){
			PharTarPut(pPhar,".phar/alias.txt",SyBlobData(&pPhar->sAlias),
				SyBlobLength(&pPhar->sAlias),0666,iNow);
		}else{
			PharTarDrop(pPhar,".phar/alias.txt",sizeof(".phar/alias.txt")-1);
		}
		if( SyBlobLength(&pPhar->sStub) < 1 ){
			if( pPhar->iFormat == PHAR_FORMAT_ZIP ){
				SyBlobAppend(&pPhar->sStub,zZipStub,sizeof(zZipStub)-1);
			}else{
				SyBlobAppend(&pPhar->sStub,zTarStub,sizeof(zTarStub)-1);
			}
		}
		PharTarPut(pPhar,".phar/stub.php",SyBlobData(&pPhar->sStub),
			SyBlobLength(&pPhar->sStub),0666,iNow);
	}
	if( pPhar->iFormat == PHAR_FORMAT_ZIP ){
		/* A zip keeps its metadata in comments, not members. */
		return;
	}
	if( SyBlobLength(&pPhar->sMeta) > 0
	 || PharEntByName(pPhar,".phar/.metadata.bin",sizeof(".phar/.metadata.bin")-1) ){
		PharTarPut(pPhar,".phar/.metadata.bin",SyBlobData(&pPhar->sMeta),
			SyBlobLength(&pPhar->sMeta),0,0);
	}
	SyBlobInit(&sName,&pPhar->pVm->sAllocator);
	for( pEnt = pPhar->pFirst ; pEnt ; pEnt = pNext ){
		const char *zName = (const char *)SyBlobData(&pEnt->sName);
		sxu32 nName = SyBlobLength(&pEnt->sName);
		pNext = pEnt->pNext;
		if( nName >= 6 && SyMemcmp(zName,".phar/",6) == 0 ){
			/* A member whose entry is gone stays: php drops the entry at the
			 * same flush, after it has already kept the member. */
			continue;
		}
		SyBlobReset(&sName);
		SyBlobAppend(&sName,zMetaDir,sizeof(zMetaDir)-1);
		SyBlobAppend(&sName,zName,nName);
		SyBlobAppend(&sName,zMetaBin,sizeof(zMetaBin)-1);
		if( SyBlobLength(&pEnt->sMeta) > 0 ){
			SyBlobNullAppend(&sName);
			PharTarPut(pPhar,(const char *)SyBlobData(&sName),SyBlobData(&pEnt->sMeta),
				SyBlobLength(&pEnt->sMeta),0,0);
		}else{
			phl_phar_ent *pMeta = PharEntByName(pPhar,(const char *)SyBlobData(&sName),
				SyBlobLength(&sName));
			if( pMeta ){
				if( pMeta == pNext ){
					pNext = pMeta->pNext;   /* the walk must not step onto a freed node */
				}
				PharTarDrop(pPhar,(const char *)SyBlobData(&sName),SyBlobLength(&sName));
			}
		}
	}
	SyBlobRelease(&sName);
}
static int PharBuildTar(phl_phar *pPhar,SyBlob *pOut)
{
	static const char zZero[512] = { 0 };
	phl_phar_ent *pEnt;
	PharTarWriteMagic(pPhar);
	for( pEnt = pPhar->pFirst ; pEnt ; pEnt = pEnt->pNext ){
		/* php writes a link under the name its resolver left it (PharFollowOneLink) */
		const SyBlob *pName = pEnt->bLinkDir ? &pEnt->sLinkDir : &pEnt->sName;
		const char *zName = (const char *)SyBlobData(pName);
		int nName = (int)SyBlobLength(pName);
		if( SyBlobLength(&pEnt->sLink) >= 100 ){
			SyBlobReset(&pPhar->pVm->sPharErr);
			SyBlobFormat(&pPhar->pVm->sPharErr,"tar-based phar \"%.*s\" cannot be created, link \"%.*s\" is too long for format",
				(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath),
				(int)SyBlobLength(&pEnt->sLink),(const char *)SyBlobData(&pEnt->sLink));
			SyBlobNullAppend(&pPhar->pVm->sPharErr);
			return -2;
		}
		if( PharEntLoad(pPhar,pEnt) != 0 ){
			return -1;
		}
		if( nName > 100 ){
			/* GNU's long-name record: the name travels as a payload of its own. */
			PharTarHeader(pOut,"././@LongLink",13,(sxi64)nName + 1,0,0644,'L',0);
			SyBlobAppend(pOut,zName,(sxu32)nName);
			SyBlobAppend(pOut,zZero,1);
			PharTarPad(pOut);
		}
		if( pEnt->bDir ){
			PharTarHeader(pOut,zName,nName,0,pEnt->iTime,pEnt->nFlags & 0777,'5',&pEnt->sLink);
			continue;
		}
		PharTarHeader(pOut,zName,nName,(sxi64)SyBlobLength(&pEnt->sData),pEnt->iTime,
			pEnt->nFlags & 0777,pEnt->cTarType ? pEnt->cTarType : '0',&pEnt->sLink);
		SyBlobAppend(pOut,SyBlobData(&pEnt->sData),SyBlobLength(&pEnt->sData));
		PharTarPad(pOut);
	}
	if( !pPhar->bData || pPhar->iSigType != 0 ){
		/* The digest of every byte so far rides as one more member, behind
		 * two little-endian words: its kind and its length. */
		sxu32 nCover = SyBlobLength(pOut),nSigLen;
		SyBlob sSig;
		int iSig;
		if( PharAppendDigest(pPhar,pOut,&iSig,&nSigLen) != 0 ){
			return -1;
		}
		SyBlobInit(&sSig,&pPhar->pVm->sAllocator);
		PharPut32(&sSig,(sxu32)iSig);
		PharPut32(&sSig,nSigLen);
		SyBlobAppend(&sSig,(const char *)SyBlobData(pOut) + nCover,nSigLen);
		pOut->nByte = nCover;
		pPhar->iSigType = iSig;
		pPhar->nSigCover = nCover;
		SyBlobReset(&pPhar->sSig);
		SyBlobAppend(&pPhar->sSig,(const char *)SyBlobData(&sSig) + 8,nSigLen);
		PharTarHeader(pOut,".phar/signature.bin",sizeof(".phar/signature.bin")-1,
			(sxi64)SyBlobLength(&sSig),(sxi64)time(0),0666,'0',0);
		SyBlobAppend(pOut,SyBlobData(&sSig),SyBlobLength(&sSig));
		PharTarPad(pOut);
		SyBlobRelease(&sSig);
	}
	SyBlobAppend(pOut,zZero,512);
	SyBlobAppend(pOut,zZero,512);
	return 0;
}
/*
 * One member of a zip, php's way: its local record and payload onto pOut, its
 * central record onto pCd. Every version field is zero, the UTF-8 name flag is
 * always set, a mode rides only in the Info-ZIP `nu` extra field (both
 * records), and the central record's comment is the entry's metadata.
 */
static void PharZipMember(SyBlob *pOut,SyBlob *pCd,const char *zName,sxu32 nName,int bDir,
	int bDeflate,sxu32 nCrc,const void *pStored,sxu32 nStored,sxu32 nSize,sxi64 iTime,
	sxu32 nMode,const SyBlob *pMeta)
{
	unsigned char zExtra[18];
	unsigned char zPerm[2];
	sxu32 nLocal = SyBlobLength(pOut),nTime,nDate,nPermCrc;
	sxu32 nMeta = pMeta ? SyBlobLength(pMeta) : 0;
	int k;
	PharUnixToDos(iTime,&nTime,&nDate);
	zPerm[0] = (unsigned char)(nMode & 0xFF);
	zPerm[1] = (unsigned char)((nMode >> 8) & 0x01);
	nPermCrc = PharCrc32(zPerm,2);
	SyZero(zExtra,sizeof(zExtra));
	zExtra[0] = 'n';
	zExtra[1] = 'u';
	zExtra[2] = 14;
	for( k = 0 ; k < 4 ; ++k ){
		zExtra[4+k] = (unsigned char)((nPermCrc >> (8*k)) & 0xFF);
	}
	zExtra[8] = zPerm[0];
	zExtra[9] = zPerm[1];
	SyBlobAppend(pOut,"PK\003\004",4);
	PharPut16(pOut,0);
	PharPut16(pOut,1 << 11);
	PharPut16(pOut,bDeflate ? 8 : 0);
	PharPut16(pOut,nTime);
	PharPut16(pOut,nDate);
	PharPut32(pOut,nCrc);
	PharPut32(pOut,nStored);
	PharPut32(pOut,nSize);
	PharPut16(pOut,nName + (bDir ? 1 : 0));
	PharPut16(pOut,sizeof(zExtra));
	SyBlobAppend(pOut,zName,nName);
	if( bDir ){
		SyBlobAppend(pOut,"/",1);
	}
	SyBlobAppend(pOut,zExtra,sizeof(zExtra));
	if( nStored > 0 ){
		SyBlobAppend(pOut,pStored,nStored);
	}
	SyBlobAppend(pCd,"PK\001\002",4);
	PharPut16(pCd,0);
	PharPut16(pCd,0);
	PharPut16(pCd,1 << 11);
	PharPut16(pCd,bDeflate ? 8 : 0);
	PharPut16(pCd,nTime);
	PharPut16(pCd,nDate);
	PharPut32(pCd,nCrc);
	PharPut32(pCd,nStored);
	PharPut32(pCd,nSize);
	PharPut16(pCd,nName + (bDir ? 1 : 0));
	PharPut16(pCd,sizeof(zExtra));
	PharPut16(pCd,nMeta);
	PharPut16(pCd,0);
	PharPut16(pCd,0);
	PharPut32(pCd,0);
	PharPut32(pCd,nLocal);
	SyBlobAppend(pCd,zName,nName);
	if( bDir ){
		SyBlobAppend(pCd,"/",1);
	}
	SyBlobAppend(pCd,zExtra,sizeof(zExtra));
	if( nMeta > 0 ){
		SyBlobAppend(pCd,SyBlobData(pMeta),nMeta);
	}
}
/*
 * ZIP: a local record and payload per entry, then the central directory, then
 * the end record whose comment is the archive's metadata. An executable
 * archive (or a data one given a signature kind) is signed by one more member,
 * `.phar/signature.bin`, over the local records, the central directory and
 * the metadata -- each in the state it has before that member joins them.
 */
static int PharBuildZip(phl_phar *pPhar,SyBlob *pOut)
{
	phl_phar_ent *pEnt;
	SyBlob sCd;
	ph7_vm *pVm = pPhar->pVm;
	sxu32 nCdOff,nEntries = 0,nSigCd = 0;
	int rc = 0;
	PharTarWriteMagic(pPhar);
	SyBlobInit(&sCd,&pVm->sAllocator);
	for( pEnt = pPhar->pFirst ; pEnt ; pEnt = pEnt->pNext ){
		SyBlob sStored;
		int bDeflate = !pEnt->bDir && (pEnt->nFlags & PHAR_C_MASK) == PHAR_C_GZ;
		SyBlobInit(&sStored,&pVm->sAllocator);
		if( !pEnt->bDir && PharEntStored(pPhar,pEnt,&sStored) != 0 ){
			SyBlobRelease(&sStored);
			rc = -1;
			break;
		}
		PharZipMember(pOut,&sCd,(const char *)SyBlobData(&pEnt->sName),
			SyBlobLength(&pEnt->sName),pEnt->bDir,bDeflate,
			pEnt->bDir ? 0 : PharCrc32((const unsigned char *)SyBlobData(&pEnt->sData),
				SyBlobLength(&pEnt->sData)),
			SyBlobData(&sStored),SyBlobLength(&sStored),
			pEnt->bDir ? 0 : SyBlobLength(&pEnt->sData),pEnt->iTime,pEnt->nFlags & 0777,
			&pEnt->sMeta);
		SyBlobRelease(&sStored);
		nEntries++;
	}
	if( rc == 0 && (!pPhar->bData || pPhar->iSigType != 0) ){
		SyBlob sCover,sSig;
		sxu32 nSigLen,nLocal = SyBlobLength(pOut),nCdLen = SyBlobLength(&sCd);
		int iSig;
		SyBlobInit(&sCover,&pVm->sAllocator);
		SyBlobAppend(&sCover,SyBlobData(pOut),nLocal);
		SyBlobAppend(&sCover,SyBlobData(&sCd),nCdLen);
		SyBlobAppend(&sCover,SyBlobData(&pPhar->sMeta),SyBlobLength(&pPhar->sMeta));
		if( PharAppendDigest(pPhar,&sCover,&iSig,&nSigLen) != 0 ){
			SyBlobRelease(&sCover);
			rc = -1;
		}else{
			const char *zDigest = (const char *)SyBlobData(&sCover) + SyBlobLength(&sCover) - nSigLen;
			SyBlobInit(&sSig,&pVm->sAllocator);
			PharPut32(&sSig,(sxu32)iSig);
			PharPut32(&sSig,nSigLen);
			SyBlobAppend(&sSig,zDigest,nSigLen);
			pPhar->iSigType = iSig;
			SyBlobReset(&pPhar->sSig);
			SyBlobAppend(&pPhar->sSig,zDigest,nSigLen);
			SyBlobRelease(&sCover);
			PharZipMember(pOut,&sCd,".phar/signature.bin",sizeof(".phar/signature.bin")-1,0,0,
				PharCrc32((const unsigned char *)SyBlobData(&sSig),SyBlobLength(&sSig)),
				SyBlobData(&sSig),SyBlobLength(&sSig),SyBlobLength(&sSig),0,0,0);
			SyBlobRelease(&sSig);
			pPhar->nSigCover = nLocal;
			nSigCd = nCdLen;
			nEntries++;
		}
	}
	if( rc == 0 ){
		nCdOff = SyBlobLength(pOut);
		SyBlobAppend(pOut,SyBlobData(&sCd),SyBlobLength(&sCd));
		SyBlobAppend(pOut,"PK\005\006",4);
		PharPut16(pOut,0);
		PharPut16(pOut,0);
		PharPut16(pOut,nEntries);
		PharPut16(pOut,nEntries);
		PharPut32(pOut,SyBlobLength(&sCd));
		PharPut32(pOut,nCdOff);
		PharPut16(pOut,SyBlobLength(&pPhar->sMeta));
		/* What a re-read of these bytes computes the digest over. */
		pPhar->nSigCdOff = nCdOff;
		pPhar->nSigCdEnd = nCdOff + nSigCd;
		pPhar->nSigCmtOff = SyBlobLength(pOut);
		pPhar->nSigCmtLen = SyBlobLength(&pPhar->sMeta);
		if( SyBlobLength(&pPhar->sMeta) > 0 ){
			SyBlobAppend(pOut,SyBlobData(&pPhar->sMeta),SyBlobLength(&pPhar->sMeta));
		}
	}
	SyBlobRelease(&sCd);
	return rc;
}
/*
 * Write the archive back to the file it was opened from. Every write door ends
 * here -- php's `stopBuffering` does the same thing, and its buffering pair is
 * only a way to do it ONCE for a run of changes.
 */
/* Write bytes over the archive's own file. */
static int PharWriteFile(phl_phar *pPhar,const char *zData,sxu32 nData)
{
	ph7_vm *pVm = pPhar->pVm;
	const ph7_io_stream *pStream;
	const char *zPath;
	void *pHandle;
	SyBlobNullAppend(&pPhar->sPath);
	zPath = (const char *)SyBlobData(&pPhar->sPath);
	pStream = PH7_VmGetStreamDevice(pVm,&zPath,(int)SyBlobLength(&pPhar->sPath));
	if( pStream == 0 ){
		return -1;
	}
	pHandle = PH7_StreamOpenHandle(pVm,pStream,zPath,
		PH7_IO_OPEN_WRONLY|PH7_IO_OPEN_CREATE|PH7_IO_OPEN_TRUNC,FALSE,0,FALSE,0,0);
	if( pHandle == 0 ){
		return -1;
	}
	if( pStream->xWrite ){
		pStream->xWrite(pHandle,zData,(ph7_int64)nData);
	}
	PH7_StreamCloseHandle(pStream,pHandle);
	return 0;
}
#ifdef PH7_ENABLE_ZLIB
/* A gzip stream's whole content, as php's zlib.inflate filter (window
 * MAX_WBITS + 32: gzip or zlib framing) reads it. */
static int PharGunzip(const unsigned char *zIn,sxu32 nIn,SyBlob *pOut)
{
	z_stream z;
	unsigned char zBuf[16384];
	int rc;
	SyZero(&z,sizeof(z));
	if( inflateInit2(&z,MAX_WBITS + 32) != Z_OK ){
		return -1;
	}
	z.next_in = (Bytef *)zIn;
	z.avail_in = (uInt)nIn;
	do{
		z.next_out = zBuf;
		z.avail_out = (uInt)sizeof(zBuf);
		rc = inflate(&z,Z_NO_FLUSH);
		if( rc != Z_OK && rc != Z_STREAM_END ){
			inflateEnd(&z);
			return rc == Z_DATA_ERROR ? -2 : -1;
		}
		SyBlobAppend(pOut,zBuf,(sxu32)(sizeof(zBuf) - z.avail_out));
	}while( rc != Z_STREAM_END && (z.avail_in > 0 || z.avail_out == 0) );
	inflateEnd(&z);
	return rc == Z_STREAM_END ? 0 : -1;
}
/* ...and the other way, gzip-framed. */
static int PharGzip(const unsigned char *zIn,sxu32 nIn,SyBlob *pOut)
{
	z_stream z;
	unsigned char zBuf[16384];
	int rc;
	SyZero(&z,sizeof(z));
	if( deflateInit2(&z,Z_DEFAULT_COMPRESSION,Z_DEFLATED,MAX_WBITS + 16,8,Z_DEFAULT_STRATEGY) != Z_OK ){
		return -1;
	}
	z.next_in = (Bytef *)zIn;
	z.avail_in = (uInt)nIn;
	do{
		z.next_out = zBuf;
		z.avail_out = (uInt)sizeof(zBuf);
		rc = deflate(&z,Z_FINISH);
		if( rc == Z_STREAM_ERROR ){
			deflateEnd(&z);
			return -1;
		}
		SyBlobAppend(pOut,zBuf,(sxu32)(sizeof(zBuf) - z.avail_out));
	}while( rc != Z_STREAM_END );
	deflateEnd(&z);
	return 0;
}
#endif
static int PharCommit(phl_phar *pPhar)
{
	ph7_vm *pVm = pPhar->pVm;
	const ph7_io_stream *pStream;
	SyBlob sOut;
	const char *zPath;
	void *pHandle;
	int rc;
	SyBlobInit(&sOut,&pVm->sAllocator);
	rc = pPhar->iFormat == PHAR_FORMAT_TAR ? PharBuildTar(pPhar,&sOut)
	   : (pPhar->iFormat == PHAR_FORMAT_ZIP ? PharBuildZip(pPhar,&sOut)
	                                        : PharBuildPhar(pPhar,&sOut));
	if( rc != 0 ){
		SyBlobRelease(&sOut);
		return rc == -2 ? -2 : -1;   /* -2: sPharErr says why, in php's words */
	}
#ifdef PH7_ENABLE_ZLIB
	if( pPhar->bWholeGz ){
		/* The file stays what it was: gzip-compressed as a whole. */
		SyBlob sGz;
		SyBlobInit(&sGz,&pVm->sAllocator);
		if( PharGzip((const unsigned char *)SyBlobData(&sOut),SyBlobLength(&sOut),&sGz) != 0 ){
			SyBlobRelease(&sGz);
			SyBlobRelease(&sOut);
			return -1;
		}
		rc = PharWriteFile(pPhar,(const char *)SyBlobData(&sGz),SyBlobLength(&sGz));
		SyBlobRelease(&sGz);
		if( rc != 0 ){
			SyBlobRelease(&sOut);
			return -1;
		}
		SyBlobReset(&pPhar->sFile);
		SyBlobAppend(&pPhar->sFile,SyBlobData(&sOut),SyBlobLength(&sOut));
		SyBlobRelease(&sOut);
		return 0;
	}
#endif
	/* NUL-terminate for the device lookup WITHOUT counting the byte:
	 * SyBlobNullAppend already keeps nByte where it was. */
	SyBlobNullAppend(&pPhar->sPath);
	zPath = (const char *)SyBlobData(&pPhar->sPath);
	pStream = PH7_VmGetStreamDevice(pVm,&zPath,(int)SyBlobLength(&pPhar->sPath));
	if( pStream == 0 ){
		SyBlobRelease(&sOut);
		return -1;
	}
	pHandle = PH7_StreamOpenHandle(pVm,pStream,zPath,
		PH7_IO_OPEN_WRONLY|PH7_IO_OPEN_CREATE|PH7_IO_OPEN_TRUNC,FALSE,0,FALSE,0,0);
	if( pHandle == 0 ){
		SyBlobRelease(&sOut);
		return -1;
	}
	if( pStream->xWrite ){
		pStream->xWrite(pHandle,SyBlobData(&sOut),(ph7_int64)SyBlobLength(&sOut));
	}
	PH7_StreamCloseHandle(pStream,pHandle);
	/* The in-memory copy is the file again. */
	SyBlobReset(&pPhar->sFile);
	SyBlobAppend(&pPhar->sFile,SyBlobData(&sOut),SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
	return 0;
}
/* ------------------------------------------------------------------ */
/* Splitting a phar:// url                                             */
/* ------------------------------------------------------------------ */
/* Does this name a regular FILE on the platform's own filesystem? The url
 * splitter asks it of every prefix, and only the OS vfs can answer. */
static int PharPathIsFile(ph7_vm *pVm,const char *zPath)
{
	const ph7_vfs *pVfs = pVm->pEngine ? pVm->pEngine->pVfs : 0;
	if( pVfs == 0 || pVfs->xIsfile == 0 ){
		return 0;
	}
	if( !PH7_VmBasedirAllows(pVm,zPath) ){
		return 0;   /* open_basedir: php's stat of it fails */
	}
	return pVfs->xIsfile(zPath) == PH7_OK;
}
/* ...or is there nothing at all under it? */
static int PharPathMissing(ph7_vm *pVm,const char *zPath)
{
	const ph7_vfs *pVfs = pVm->pEngine ? pVm->pEngine->pVfs : 0;
	if( pVfs == 0 || pVfs->xFileExists == 0 ){
		return 0;
	}
	if( !PH7_VmBasedirAllows(pVm,zPath) ){
		return 1;   /* open_basedir: php's stat of it fails */
	}
	return pVfs->xFileExists(zPath) != PH7_OK;
}
/*
 * `phar://<archive>/<entry>`. Which part is which is not spelled in the url, so
 * php works it out: the first component may be an ALIAS a running archive
 * registered (`phar://composer.phar/bin/composer` inside composer.phar itself),
 * and otherwise the archive is the longest leading run of components that names
 * a FILE. Walking left to right and stopping at the first file is the same
 * answer for every well-formed url and needs no table of extensions.
 */
static const char zPharNoArchive[] = "unable to open phar for reading";
static int PharSigSentence(const char *zErr);
/*
 * Under open_basedir, the warnings php's own url splitter raises on the way
 * (phar_detect_phar_fname_ext, executable 2, not for create): it tries every dot
 * of the path as an archive extension running to the next `/` and STATS the name
 * up to it -- each stat open_basedir refuses is a warning naming the running
 * function, once per candidate, until one names a file. The answer itself is the
 * walk below's; only the diagnostics are replayed.
 */
static void PharBasedirWalkWarn(ph7_vm *pVm,const char *zUrl,int nUrl)
{
	const ph7_vfs *pVfs = pVm->pEngine ? pVm->pEngine->pVfs : 0;
	char zFn[128];
	const char *zFnName = 0;
	int iPos,iEnd,i;
	if( SyBlobLength(&pVm->sOpenBasedir) == 0 || pVm->nBasedirOff > 0 || nUrl < 2 ){
		return;
	}
	/* an alias, or an archive already open under a leading run: no walk */
	for( i = 0 ; i < nUrl && !PHAR_SPLIT_SEP(zUrl[i]) ; ++i ){}
	if( i > 0 && i < nUrl && PharFindByAlias(pVm,zUrl,i) ){
		return;
	}
	for( i = 1 ; i <= nUrl ; ++i ){
		if( (i == nUrl || PHAR_SPLIT_SEP(zUrl[i])) && PharFindByPath(pVm,zUrl,i) ){
			return;
		}
	}
	if( pVm->pNativeCall && pVm->pNativeCall->pName ){
		const SyString *pName = pVm->pNativeCall->pName;
		const ph7_class *pClass = pVm->pNativeCall->pClass;
		if( pClass ){
			SyBufferFormat(zFn,sizeof(zFn),"%z::%z",&pClass->sName,pName);
		}else{
			SyBufferFormat(zFn,sizeof(zFn),"%z",pName);
		}
		zFnName = zFn;
	}else if( pVm->zOpenCaller ){
		zFnName = pVm->zOpenCaller;
	}
	for( iPos = 1 ; iPos < nUrl && zUrl[iPos] != '.' ; ++iPos ){}
	while( iPos < nUrl ){
		SyBlob sTry;
		int bStop = 0;
		while( iPos < nUrl && PHAR_SPLIT_SEP(zUrl[iPos - 1]) ){
			for( ++iPos ; iPos < nUrl && zUrl[iPos] != '.' ; ++iPos ){}
		}
		if( iPos >= nUrl ){
			return;
		}
		for( iEnd = iPos ; iEnd < nUrl && !PHAR_SPLIT_SEP(zUrl[iEnd]) ; ++iEnd ){}
		if( iEnd - iPos < 50 && iPos + 1 < nUrl && zUrl[iPos + 1] != '.'
		 && !PHAR_SPLIT_SEP(zUrl[iPos + 1]) ){
			SyBlobInit(&sTry,&pVm->sAllocator);
			SyBlobAppend(&sTry,zUrl,(sxu32)iEnd);
			SyBlobNullAppend(&sTry);
			if( PH7_VmBasedirRefused(pVm,zFnName,(const char *)SyBlobData(&sTry)) ){
				/* the stat failed, and said so: the next candidate */
			}else if( pVfs && pVfs->xIsfile && pVfs->xIsfile((const char *)SyBlobData(&sTry)) == PH7_OK ){
				bStop = 1;   /* a file: this candidate is the archive */
			}
			SyBlobRelease(&sTry);
		}
		if( bStop || iEnd >= nUrl ){
			return;   /* (a candidate with no `/` after it is php's last) */
		}
		for( iPos = iPos + 1 ; iPos < nUrl && zUrl[iPos] != '.' ; ++iPos ){}
	}
}
static phl_phar * PharResolveUrl(ph7_vm *pVm,const char *zUrl,int nUrl,
	const char **pzEnt,int *pnEnt,const char **pzErr)
{
	phl_phar *pPhar;
	int i,nFirst;
	*pzErr = 0;
	*pzEnt = "";
	*pnEnt = 0;
	while( nUrl > 1 && PHAR_SPLIT_SEP(zUrl[0]) && PHAR_SPLIT_SEP(zUrl[1]) ){
		zUrl++; nUrl--;
	}
	PharBasedirWalkWarn(&(*pVm),zUrl,nUrl);
	/* The alias form: one component, then `/` -- without the slash php's
	 * splitter takes the alias for an archive given without its root. */
	for( nFirst = 0 ; nFirst < nUrl && !PHAR_SPLIT_SEP(zUrl[nFirst]) ; ++nFirst ){}
	pPhar = nFirst < nUrl ? PharFindByAlias(pVm,zUrl,nFirst) : 0;
	if( pPhar ){
		*pzEnt = &zUrl[nFirst];
		*pnEnt = nUrl - nFirst;
		return pPhar;
	}
	/* ...otherwise a path. Try every prefix, shortest first. */
	for( i = 1 ; i <= nUrl ; ++i ){
		if( i < nUrl && !PHAR_SPLIT_SEP(zUrl[i]) ){
			continue;
		}
		pPhar = PharFindByPath(pVm,zUrl,i);
		if( pPhar == 0 ){
			SyBlob sTry;
			int rc;
			SyBlobInit(&sTry,&pVm->sAllocator);
			SyBlobAppend(&sTry,zUrl,(sxu32)i);
			SyBlobNullAppend(&sTry);
			rc = PharPathIsFile(pVm,(const char *)SyBlobData(&sTry));
			if( !rc && PharPathMissing(pVm,(const char *)SyBlobData(&sTry)) ){
				/* A new archive nothing has been written into yet is on no
				 * disk; it is open under the name it was expanded to. */
				SyBlob sCanon;
				SyBlobInit(&sCanon,&pVm->sAllocator);
				if( PharCanonicalPath(pVm,zUrl,i,&sCanon) > 0 ){
					pPhar = PharFindByPath(pVm,(const char *)SyBlobData(&sCanon),
						(int)SyBlobLength(&sCanon));
				}
				SyBlobRelease(&sCanon);
			}else if( rc ){
				const char *zErr = 0;
				pPhar = PharOpenPath(pVm,(const char *)SyBlobData(&sTry),i,&zErr);
				if( pPhar == 0 ){
					if( zErr && PharSigSentence(zErr) ){
						/* php's one refusal that names the archive FIRST. The
						 * fragment lives in the very buffer the sentence is
						 * assembled into, so it is copied out before. */
						SyBlob sWhy;
						SyBlobInit(&sWhy,&pVm->sAllocator);
						SyBlobAppend(&sWhy,zErr,(sxu32)SyStrlen(zErr));
						SyBlobReset(&pVm->sPharErr);
						SyBlobFormat(&pVm->sPharErr,"phar \"%.*s\" %.*s",i,
							(const char *)SyBlobData(&sTry),(int)SyBlobLength(&sWhy),
							(const char *)SyBlobData(&sWhy));
						SyBlobNullAppend(&pVm->sPharErr);
						SyBlobRelease(&sWhy);
						zErr = (const char *)SyBlobData(&pVm->sPharErr);
					}
					*pzErr = zErr;
					SyBlobRelease(&sTry);
					return 0;
				}
			}
			SyBlobRelease(&sTry);
		}
		if( pPhar ){
			*pzEnt = &zUrl[i];
			*pnEnt = nUrl - i;
			return pPhar;
		}
	}
	*pzErr = zPharNoArchive;
	return 0;
}
/*
 * The url's archive part -- its HOST, which php's sentences name as the url
 * wrote it: an alias as such, a relative name unexpanded (`e.tar`, `./e.tar`).
 * An absolute name answers 0 and the caller names the archive's own path,
 * which is the same bytes but for the separators php unixifies. *pbAlias says
 * whether the host was an ALIAS: a write door hands it on as a FILE name to
 * open or create, which an alias with no phar extension never is.
 */
static int PharUrlHostSpan(const char *z,int n)
{
	return !(n > 0 && (z[0] == '/' || z[0] == '\\' || (n > 1 && z[1] == ':')));
}
static int PharUrlHost(ph7_vm *pVm,phl_phar *pPhar,const char *zUrl,const char *zEnt,
	const char **pzHost,int *pbAlias)
{
	int n;
	*pbAlias = 0;
	while( zUrl[0] == '/' && zUrl[1] == '/' ){
		zUrl++;
	}
	if( pPhar == 0 || zEnt <= zUrl ){
		return 0;
	}
	n = (int)(zEnt - zUrl);
	*pbAlias = PharFindByAlias(pVm,zUrl,n) == pPhar
		&& !((int)SyBlobLength(&pPhar->sPath) == n && SyMemcmp(SyBlobData(&pPhar->sPath),zUrl,(sxu32)n) == 0);
	if( !*pbAlias && !PharUrlHostSpan(zUrl,n) ){
		return 0;
	}
	*pzHost = zUrl;
	return n;
}
/*
 * The name a phar entry is RECORDED under -- `__FILE__`, `__DIR__`,
 * `get_included_files()` and the once-registry's key. php canonicalizes it, and
 * that is not decoration: two spellings of one entry are two entries in the
 * registry, so `require_once __DIR__.'/../inc.php'` and
 * `require_once __DIR__.'/../vendor/../inc.php'` included the same file TWICE
 * and the second one died on `Cannot redeclare`. It is exactly how phpstan.phar
 * reaches its own `src/Analyser/InternalScopeFactory.php` from `preload.php`, so
 * no phpstan run started. The same two spellings on the FILESYSTEM dedupe (the
 * push realpath()s them); a phar:// url has no realpath() to ask, and the
 * archive's own reader normalizes only what it looks an ENTRY up by.
 *
 * The ARCHIVE half is the archive's own name, whatever the url spelled: php
 * records `phar://<the archive's absolute path>/<entry>` for a relative
 * spelling and for an ALIAS alike, so `phar://app.phar/x.php` and
 * `phar:///abs/app.phar/x.php` are one file to the once-registry too.
 */
PH7_PRIVATE int PH7_PharCanonicalUrl(ph7_vm *pVm,const char *zPath,int nPath,SyBlob *pOut)
{
	const char *zEnt,*zErr;
	phl_phar *pPhar;
	SyBlob sNorm;
	int nEnt,nHead;
	if( nPath <= (int)(sizeof("phar://")-1)
	 || SyStrnicmp(zPath,"phar://",sizeof("phar://")-1) != 0 ){
		return 0;
	}
	nHead = (int)(sizeof("phar://")-1);
	pPhar = PharResolveUrl(pVm,&zPath[nHead],nPath - nHead,&zEnt,&nEnt,&zErr);
	if( pPhar == 0 ){
		return 0;
	}
	SyBlobInit(&sNorm,&pVm->sAllocator);
	PharNormalize(zEnt,nEnt,&sNorm);
	SyBlobReset(pOut);
	SyBlobAppend(pOut,"phar://",sizeof("phar://")-1);
	SyBlobAppend(pOut,SyBlobData(&pPhar->sPath),SyBlobLength(&pPhar->sPath));
	if( SyBlobLength(&sNorm) > 0 ){
		SyBlobAppend(pOut,"/",1);
		SyBlobAppend(pOut,SyBlobData(&sNorm),SyBlobLength(&sNorm));
	}
	SyBlobRelease(&sNorm);
	return 1;
}
/* ------------------------------------------------------------------ */
/* The phar:// device                                                  */
/* ------------------------------------------------------------------ */
typedef struct phl_phar_io phl_phar_io;
struct phl_phar_io {
	phl_phar *pPhar;
	phl_phar_ent *pEnt;
	phl_phar_ent *pSrc;   /* where a read door's bytes come from: pEnt, or the
	                       * entry a link resolves to */
	sxu32 nPos;
	int bWrite;
	SyBlob sWrite;
};
typedef struct phl_phar_dir phl_phar_dir;
struct phl_phar_dir {
	ph7_vm *pVm;
	SySet aName;      /* SyBlob per name, in manifest order */
	sxu32 nCur;
};
/* Arm an open failure whose text is BUILT rather than a literal: the engine
 * keeps the pointer and the caller prints it once the open has returned, so the
 * bytes live on the VM. */
static void PharSetOpenError(ph7_vm *pVm,const char *zFmt,...)
{
	va_list ap;
	SyBlobReset(&pVm->sPharErr);
	va_start(ap,zFmt);
	SyBlobFormatAp(&pVm->sPharErr,zFmt,ap);
	va_end(ap);
	SyBlobNullAppend(&pVm->sPharErr);
	PH7_StreamSetOpenError(pVm,(const char *)SyBlobData(&pVm->sPharErr));
}
/*
 * Which leading part of a url php's splitter (phar_split_fname) would take for
 * the archive when no open archive answers it. php does not look for a FILE the
 * way PharResolveUrl does: it walks the url's dots, and a dot is an extension
 * candidate unless it opens a component. A candidate counts when the name up to
 * its end is a file -- or, for a door that may CREATE the archive, when nothing
 * is there yet but the directory it would go in exists. Answers the archive's
 * length, or 0 when php takes no archive at all; *pbExt then says whether the
 * walk ended ON a candidate, which is what picks between php's two sentences.
 */
static int PharSplitUrl(ph7_vm *pVm,const char *z,int n,int bCreate,int *pbExt)
{
	const ph7_vfs *pVfs = pVm->pEngine ? pVm->pEngine->pVfs : 0;
	int i,iDot,iEnd;
	*pbExt = 0;
	if( n <= 1 ){
		return 0;
	}
	for( i = 0 ; i < n && !PHAR_SPLIT_SEP(z[i]) ; ++i ){}
	if( i > 0 && i < n - 1 && z[i-1] == ':' && PHAR_SPLIT_SEP(z[i+1]) ){
		/* `phar://http://...` -- php refuses a nested url outright. */
		return 0;
	}
	for( iDot = 1 ; iDot < n ; ++iDot ){
		SyBlob sTry;
		int rc = 0;
		if( z[iDot] != '.' ){
			continue;
		}
		if( PHAR_SPLIT_SEP(z[iDot-1]) ){
			*pbExt = 0;
			continue;
		}
		*pbExt = 1;
		for( iEnd = iDot ; iEnd < n && !PHAR_SPLIT_SEP(z[iEnd]) ; ++iEnd ){}
		if( iEnd - iDot >= 50 || iEnd - iDot < 2 || z[iDot+1] == '.' ){
			if( iEnd == n ){
				return 0;
			}
			continue;
		}
		SyBlobInit(&sTry,&pVm->sAllocator);
		SyBlobAppend(&sTry,z,(sxu32)iEnd);
		SyBlobNullAppend(&sTry);
		if( !PharPathMissing(pVm,(const char *)SyBlobData(&sTry)) ){
			rc = !(pVfs && pVfs->xIsdir && pVfs->xIsdir((const char *)SyBlobData(&sTry)) == PH7_OK);
		}else if( bCreate ){
			/* A new archive needs the directory it would be written into. */
			char *zDir = (char *)SyBlobData(&sTry);
			int j;
			for( j = iEnd - 1 ; j >= 0 && !PHAR_SPLIT_SEP(zDir[j]) ; --j ){}
			if( j < 0 ){
				rc = 1;
			}else{
				zDir[j] = 0;
				rc = !PharPathMissing(pVm,zDir) && pVfs && pVfs->xIsdir && pVfs->xIsdir(zDir) == PH7_OK;
			}
		}
		SyBlobRelease(&sTry);
		if( rc ){
			return iEnd;
		}
		if( iEnd == n ){
			return 0;
		}
	}
	return 0;
}
/* Is this archive name one php would CREATE an executable phar under? Its
 * extension has to hold a `.phar` that opens it or follows a dot, and ends it,
 * a component, or another extension (`.phar`, `.phar.tar`). */
static int PharNameCreatable(const char *z,int n)
{
	int i,iDot = -1;
	for( i = 1 ; i < n ; ++i ){
		if( z[i] == '.' && !PHAR_SPLIT_SEP(z[i-1]) ){
			iDot = i;
			break;
		}
	}
	for( i = iDot ; iDot >= 0 && i + (int)sizeof(".phar")-1 <= n ; ++i ){
		if( SyMemcmp(&z[i],".phar",sizeof(".phar")-1) != 0 || PHAR_SPLIT_SEP(z[i-1]) ){
			continue;
		}
		i += (int)sizeof(".phar")-1;
		return i == n || PHAR_SPLIT_SEP(z[i]) || z[i] == '.';
	}
	return 0;
}
/* php's url parser refuses a url naming no archive before any opener runs, and
 * names the url AS WRITTEN -- scheme spelling included. Which sentence depends
 * on where its splitter stopped: on an extension it found nothing behind, or on
 * no extension at all, which php reads as an archive given without its root
 * directory. A directory opener then adds its own line under it, and php joins
 * a wrapper's messages with '\n'. */
static const char * PharNoArchiveSentence(ph7_vm *pVm,const char *zHead,int nHead,
	const char *zName,int bDir)
{
	int bExt;
	SyBlobReset(&pVm->sPharErr);
	PharSplitUrl(pVm,zName,(int)SyStrlen(zName),0,&bExt);
	if( bExt ){
		SyBlobFormat(&pVm->sPharErr,"phar error: invalid url or non-existent phar \"%.*s%s\"",
			nHead,zHead,zName);
	}else{
		SyBlobFormat(&pVm->sPharErr,"phar error: no directory in \"%.*s%s\", must have at "
			"least phar://%s/ for root directory (always use full path to a new phar)",
			nHead,zHead,zName,zName);
	}
	if( bDir ){
		SyBlobFormat(&pVm->sPharErr,"\nphar url \"%.*s%s\" is unknown",nHead,zHead,zName);
	}
	SyBlobNullAppend(&pVm->sPharErr);
	return (const char *)SyBlobData(&pVm->sPharErr);
}
/* ...for an opener, which is handed the url without its scheme. */
static const char * PharNoArchiveError(ph7_vm *pVm,const char *zName,int bDir)
{
	const char *zHead = "phar://";
	int nHead = (int)(sizeof("phar://")-1);
	if( pVm->zOpenUri && pVm->zOpenUriTail == zName ){
		zHead = pVm->zOpenUri;
		nHead = (int)(zName - pVm->zOpenUri);
	}
	return PharNoArchiveSentence(pVm,zHead,nHead,zName,bDir);
}
static int PharReadonly(ph7_vm *pVm)
{
	return PH7_VmIniGetBool(pVm,"phar.readonly",1);
}
/* php's refusal for every write door the ini closes. */
static const char * const zPharReadonlyStream =
	"phar error: write operations disabled by the php.ini setting phar.readonly";
/*
 * php's read door (phar_open_from_filename) asks its table of open archives
 * for a kind the NAME decides: a host with `.phar` anywhere in it wants an
 * executable archive. While phar.readonly is on, an open tar or zip that
 * carries no `.phar/stub.php` and has been written -- not one still being
 * built -- is then refused as none, whatever class opened it. An archive the
 * same lookup has just read off disk was not on that table yet and passes;
 * the NEXT door is the one refused. zSpan is the host the url wrote, zHost
 * what the sentence names. Answers the sentence, or 0.
 */
static const char * PharReadDoorRefusal(ph7_vm *pVm,phl_phar *pPhar,
	const char *zSpan,int nSpan,const char *zHost,int nHost)
{
	int i;
	if( (pPhar->iFormat != PHAR_FORMAT_TAR && pPhar->iFormat != PHAR_FORMAT_ZIP)
	 || SyBlobLength(&pPhar->sFile) == 0 || !PharReadonly(pVm)
	 || PharFindName(pPhar,".phar/stub.php",sizeof(".phar/stub.php")-1) ){
		return 0;
	}
	for( i = 0 ; i + 5 <= nSpan && SyMemcmp(&zSpan[i],".phar",5) != 0 ; ++i ){}
	if( i + 5 > nSpan ){
		return 0;
	}
	SyBlobReset(&pVm->sPharErr);
	SyBlobFormat(&pVm->sPharErr,"'%.*s' is not a phar archive. Use PharData::__construct() "
		"for a standard zip or tar archive",nHost,zHost);
	SyBlobNullAppend(&pVm->sPharErr);
	return (const char *)SyBlobData(&pVm->sPharErr);
}
/* ...as a door that resolved a url asks it: of an archive it found open. */
static const char * PharUrlDoorRefusal(ph7_vm *pVm,phl_phar *pPhar,int bFresh,
	const char *zUrl,const char *zEnt)
{
	const char *zHost = (const char *)SyBlobData(&pPhar->sPath);
	int nHost = (int)SyBlobLength(&pPhar->sPath),bAlias,n;
	if( bFresh ){
		return 0;
	}
	n = PharUrlHost(pVm,pPhar,zUrl,zEnt,&zHost,&bAlias);
	if( n > 0 ){
		nHost = n;
	}
	while( zUrl[0] == '/' && zUrl[1] == '/' ){
		zUrl++;
	}
	return PharReadDoorRefusal(pVm,pPhar,zUrl,zEnt > zUrl ? (int)(zEnt - zUrl) : 0,zHost,nHost);
}
/* ...and as a constructor's directory walk asks it, over the url it builds on
 * the archive's own name. Throws php's refusal; answers 1 when it did. */
static int PharWalkRefused(ph7_context *pCtx,phl_phar *pPhar,const char *zDir,int nDir)
{
	const char *zPath = (const char *)SyBlobData(&pPhar->sPath);
	int nPath = (int)SyBlobLength(&pPhar->sPath);
	const char *zWhy = PharReadDoorRefusal(pCtx->pVm,pPhar,zPath,nPath,zPath,nPath);
	SyBlob sWhy;
	if( zWhy == 0 ){
		return 0;
	}
	SyBlobInit(&sWhy,&pCtx->pVm->sAllocator);
	SyBlobAppend(&sWhy,zWhy,(sxu32)SyStrlen(zWhy));
	PH7_VmThrowException(pCtx,"UnexpectedValueException",
		"RecursiveDirectoryIterator::__construct(phar://%.*s/%.*s): Failed to open directory: %.*s\n"
		"phar url \"phar://%.*s/%.*s\" is unknown",nPath,zPath,nDir,zDir,
		(int)SyBlobLength(&sWhy),(const char *)SyBlobData(&sWhy),nPath,zPath,nDir,zDir);
	SyBlobRelease(&sWhy);
	return 1;
}

static int PharFormatFromName(const char *zPath,int nPath,int bData);
static phl_phar * PharNewEmpty(ph7_vm *pVm,const char *zPath,int nPath,int iFmt,int bData);
static int PharStreamOpen(const char *zName,int iMode,ph7_value *pResource,void **ppHandle)
{
	ph7_vm *pVm = pResource ? pResource->pVm : 0;
	phl_phar *pPhar;
	phl_phar_ent *pEnt,*pSrc;
	phl_phar_io *pIo;
	const char *zEnt,*zErr;
	void *pHead;
	const char *zHost;
	char zMode[16];
	int nEnt = 0,bWrite,bFresh,nHost,nAliasHost,bAlias;
	if( pVm == 0 ){
		return -1;
	}
	/*
	 * php's table is the mode STRING's, not the flags': `a` is refused before
	 * anything else is asked, a WRITE is `w…` or `r+` exactly, and everything
	 * else -- `x`, `c`, `rb+` -- is a read open, whose writes fail. Only `w…`
	 * may name an archive that is not there yet.
	 */
	PH7_StreamOpenModeSpelling(pVm,iMode,zMode,(int)sizeof(zMode));
	if( zMode[0] == 'a' ){
		PH7_StreamSetOpenError(pVm,"phar error: open mode append not supported");
		return -1;
	}
	bWrite = zMode[0] == 'w' || (zMode[0] == 'r' && zMode[1] == '+');
	pHead = pVm->pPhars;
	pPhar = PharResolveUrl(pVm,zName,(int)SyStrlen(zName),&zEnt,&nEnt,&zErr);
	/* Read off disk by this very lookup, rather than found open: it went on
	 * the registry's head. php's write check asks its table of open archives,
	 * which such an archive was not on. */
	bFresh = pPhar != 0 && pPhar == (phl_phar *)pVm->pPhars && pPhar != (phl_phar *)pHead;
	if( pPhar == 0 ){
		int nArch = 0,bExt;
		if( zMode[0] == 'w' && zErr == zPharNoArchive ){
			nArch = PharSplitUrl(pVm,zName,(int)SyStrlen(zName),1,&bExt);
		}
		if( nArch > 0 ){
			/* php's splitter took a name for a NEW archive. The directive is
			 * asked first, then whether the name is one an executable phar
			 * is made under; then the archive is created, empty, and nothing
			 * is written until the entry closes. */
			SyBlob sArch;
			int iFmt;
			if( PharReadonly(pVm) ){
				PH7_StreamSetOpenError(pVm,zPharReadonlyStream);
				return -1;
			}
			SyBlobInit(&sArch,&pVm->sAllocator);
			if( PharCanonicalPath(pVm,zName,nArch,&sArch) < 1 ){
				SyBlobReset(&sArch);
				SyBlobAppend(&sArch,zName,(sxu32)nArch);
			}
			iFmt = PharNameCreatable(zName,nArch)
				? PharFormatFromName((const char *)SyBlobData(&sArch),(int)SyBlobLength(&sArch),0) : 0;
			if( iFmt == 0 ){
				int bRel = PharUrlHostSpan(zName,nArch);
				PharSetOpenError(pVm,"Cannot create phar '%.*s', file extension (or combination) "
					"not recognised or the directory does not exist",
					bRel ? nArch : (int)SyBlobLength(&sArch),
					bRel ? zName : (const char *)SyBlobData(&sArch));
				SyBlobRelease(&sArch);
				return -1;
			}
			pPhar = PharNewEmpty(pVm,(const char *)SyBlobData(&sArch),(int)SyBlobLength(&sArch),iFmt,0);
			SyBlobRelease(&sArch);
			if( pPhar == 0 ){
				return -1;
			}
			pPhar->bWriteable = 1;
			zEnt = &zName[nArch];
			nEnt = (int)SyStrlen(zEnt);
			bFresh = 0;
		}else if( zErr == zPharNoArchive ){
			PH7_StreamSetOpenError(pVm,PharNoArchiveError(pVm,zName,0));
			return -1;
		}
	}
	if( pPhar == 0 ){
		if( bWrite && PharReadonly(pVm) ){
			/* The url named an archive that did not open: php asks the
			 * DIRECTIVE before it reads it. */
			PH7_StreamSetOpenError(pVm,zPharReadonlyStream);
			return -1;
		}
		if( zErr == 0 ){
			zErr = "unable to open phar";
		}
		{
			/* The reason may already sit in the buffer the open error is
			 * assembled into; it is copied out first. A reason that is a
			 * whole sentence of its own goes out as it is. */
			SyBlob sWhy;
			SyBlobInit(&sWhy,&pVm->sAllocator);
			SyBlobAppend(&sWhy,zErr,(sxu32)SyStrlen(zErr));
			PharSetOpenError(pVm,PharWholeSentence(zErr) ? "%.*s" : "phar error: %.*s",
				(int)SyBlobLength(&sWhy),(const char *)SyBlobData(&sWhy));
			SyBlobRelease(&sWhy);
		}
		return -1;
	}
	/* The archive as the url's host names it: the alias when the url went by
	 * one, the archive's own path otherwise. */
	zHost = (const char *)SyBlobData(&pPhar->sPath);
	nHost = (int)SyBlobLength(&pPhar->sPath);
	nAliasHost = PharUrlHost(pVm,pPhar,zName,zEnt,&zHost,&bAlias);
	if( nAliasHost > 0 ){
		nHost = nAliasHost;
	}
	if( !bWrite ){
		const char *zWhy = PharUrlDoorRefusal(pVm,pPhar,bFresh,zName,zEnt);
		if( zWhy ){
			PH7_StreamSetOpenError(pVm,zWhy);
			return -1;
		}
	}
	if( bWrite && bAlias ){
		/* php looks the HOST up among the open archives' paths, where an alias
		 * is not, so the directive refuses whatever the archive is; past it
		 * the alias is a file name to open or create. */
		if( PharReadonly(pVm) ){
			PH7_StreamSetOpenError(pVm,zPharReadonlyStream);
			return -1;
		}
		if( PharFormatFromName(zHost,nHost,0) == 0 ){
			PharSetOpenError(pVm,"Cannot create phar '%.*s', file extension (or combination) "
				"not recognised or the directory does not exist",nHost,zHost);
			return -1;
		}
	}
	if( bWrite ){
		/* The directive spares only a DATA archive that was already open;
		 * past it, a write opens the archive as an executable phar, which a
		 * name without `.phar` in it never is -- whether or not it is on
		 * disk, and whether or not a PharData has it open. */
		if( PharReadonly(pVm) && (bFresh || !pPhar->bData) ){
			PH7_StreamSetOpenError(pVm,zPharReadonlyStream);
			return -1;
		}
		if( pPhar->bData ){
			PharSetOpenError(pVm,"Cannot create phar '%.*s', file extension (or combination) "
				"not recognised or the directory does not exist",nHost,zHost);
			return -1;
		}
		/* php's write-mode parser opened it for writing. */
		pPhar->bWriteable = 1;
		{
			/* ...and the entry has to have a name. */
			SyBlob sNorm;
			int nNorm;
			SyBlobInit(&sNorm,&pVm->sAllocator);
			PharNormalize(zEnt,nEnt,&sNorm);
			nNorm = (int)SyBlobLength(&sNorm);
			SyBlobRelease(&sNorm);
			if( nNorm < 1 ){
				PharSetOpenError(pVm,"phar error: file \"\" in phar \"%.*s\" must not be empty",
					nHost,zHost);
				return -1;
			}
		}
	}
	pEnt = PharFindEnt(pPhar,zEnt,nEnt);
	if( pEnt == 0 || pEnt->bDir ){
		if( bWrite && zMode[0] == 'r' ){
			/* `r+` opens an entry; it never makes one. php names the entry as
			 * the url spelled it. */
			const char *zE = zEnt;
			int nE = nEnt;
			while( nE > 0 && zE[0] == '/' ){ zE++; nE--; }
			PharSetOpenError(pVm,"phar error: file \"%.*s\" could not be created in phar \"%.*s\"",
				nE,zE,nHost,zHost);
			return -1;
		}
		if( !bWrite ){
			/* php's own sentence, which names the entry as its url parser left
			 * it -- normalized, so `sub//` and `sub/.` are `sub` -- and the
			 * archive. A name that normalizes to nothing (the root, `/.`, `/..`)
			 * is its entry lookup's refusal instead. */
			SyBlob sNorm;
			SyBlobInit(&sNorm,&pVm->sAllocator);
			PharNormalize(zEnt,nEnt,&sNorm);
			if( SyBlobLength(&sNorm) < 1 ){
				PharSetOpenError(pVm,"phar error: file \"\" in phar \"%.*s\" must not be empty",
					nHost,zHost);
			}else{
				PharSetOpenError(pVm,"phar error: \"%.*s\" is not a file in phar \"%.*s\"",
					(int)SyBlobLength(&sNorm),(const char *)SyBlobData(&sNorm),
					nHost,zHost);
			}
			SyBlobRelease(&sNorm);
			return -1;
		}
		pEnt = 0;
	}
	pSrc = pEnt;
	if( pEnt && SyBlobLength(&pEnt->sLink) > 0 ){
		if( bWrite ){
			/* php drops the link of an entry opened for writing: it is a
			 * file of its own from then on */
			SyBlobReset(&pEnt->sLink);
			pEnt->cTarType = 0;
		}else{
			/* reading a link reads the entry it resolves to; one that
			 * resolves to nothing is php's quiet refusal. php's open asks
			 * three times (to open the entry, for its file pointer, for its
			 * offset) and the last answer decides -- which matters because
			 * each asking moves a relative target (PharFollowOneLink). */
			PharLinkSource(pPhar,pEnt);
			PharLinkSource(pPhar,pEnt);
			pSrc = PharLinkSource(pPhar,pEnt);
			if( pSrc == 0 ){
				SyBlob sNorm;
				SyBlobInit(&sNorm,&pVm->sAllocator);
				PharNormalize(zEnt,nEnt,&sNorm);
				PharSetOpenError(pVm,"phar error: \"%.*s\" is not a file in phar \"%.*s\"",
					(int)SyBlobLength(&sNorm),(const char *)SyBlobData(&sNorm),nHost,zHost);
				SyBlobRelease(&sNorm);
				return -1;
			}
		}
	}
	if( pSrc && PharEntLoad(pPhar,pSrc) != 0 ){
		PH7_StreamSetOpenError(pVm,"phar error: internal corruption of phar (unable to read entry)");
		return -1;
	}
	pIo = (phl_phar_io *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(phl_phar_io));
	if( pIo == 0 ){
		return -1;
	}
	SyZero(pIo,sizeof(*pIo));
	pIo->pPhar = pPhar;
	pIo->pEnt = pEnt;
	pIo->pSrc = pSrc;
	pIo->bWrite = bWrite;
	SyBlobInit(&pIo->sWrite,&pVm->sAllocator);
	if( bWrite ){
		/* A write door open on a name: the bytes land on the entry at close,
		 * which is where an archive is rewritten. */
		SyBlobAppend(&pIo->sWrite,"",0);
		if( pEnt && zMode[0] == 'r' ){
			/* `r+` keeps the entry's bytes and writes over them in place. */
			SyBlobAppend(&pIo->sWrite,SyBlobData(&pEnt->sData),SyBlobLength(&pEnt->sData));
		}
		if( pEnt == 0 ){
			SyBlob sName;
			SyBlobInit(&sName,&pVm->sAllocator);
			SyBlobAppend(&sName,zEnt,(sxu32)nEnt);
			pIo->pEnt = PharNewEnt(pPhar,(const char *)SyBlobData(&sName),(int)SyBlobLength(&sName));
			SyBlobRelease(&sName);
			if( pIo->pEnt == 0 ){
				SyBlobRelease(&pIo->sWrite);
				SyMemBackendFree(&pVm->sAllocator,pIo);
				return -1;
			}
			pIo->pEnt->nFlags = 0666;
			pIo->pEnt->bLoaded = 1;
		}
	}
	/* An open entry is a user of its archive until it is closed. */
	pPhar->nRef++;
	*ppHandle = (void *)pIo;
	return PH7_OK;
}
static ph7_int64 PharStreamRead(void *pHandle,void *pBuffer,ph7_int64 nWant)
{
	phl_phar_io *pIo = (phl_phar_io *)pHandle;
	sxu32 nHave;
	const SyBlob *pData;
	if( pIo == 0 || pIo->pEnt == 0 ){
		return -1;
	}
	/* A write door reads what it holds so far (`w+`, `r+`). */
	pData = pIo->bWrite ? &pIo->sWrite : &pIo->pSrc->sData;
	nHave = SyBlobLength(pData);
	if( pIo->nPos >= nHave ){
		return 0;
	}
	if( (ph7_int64)(nHave - pIo->nPos) < nWant ){
		nWant = (ph7_int64)(nHave - pIo->nPos);
	}
	SyMemcpy((const char *)SyBlobData(pData) + pIo->nPos,pBuffer,(sxu32)nWant);
	pIo->nPos += (sxu32)nWant;
	return nWant;
}
static ph7_int64 PharStreamWrite(void *pHandle,const void *pData,ph7_int64 nLen)
{
	phl_phar_io *pIo = (phl_phar_io *)pHandle;
	sxu32 nHave,nOver;
	if( pIo == 0 || !pIo->bWrite ){
		/* php writes a read-mode entry through the archive's read-only file
		 * handle, and reports that handle's errno. */
		errno = EBADF;
		return -1;
	}
	/* At the position, which a seek keeps inside the entry: over what is
	 * there, then past its end. */
	nHave = SyBlobLength(&pIo->sWrite);
	nOver = nHave - pIo->nPos;
	if( (ph7_int64)nOver > nLen ){
		nOver = (sxu32)nLen;
	}
	if( nOver > 0 ){
		SyMemcpy(pData,(char *)SyBlobData(&pIo->sWrite) + pIo->nPos,nOver);
	}
	if( (ph7_int64)nOver < nLen ){
		SyBlobAppend(&pIo->sWrite,(const char *)pData + nOver,(sxu32)(nLen - nOver));
	}
	pIo->nPos += (sxu32)nLen;
	return nLen;
}
static int PharStreamSeek(void *pHandle,ph7_int64 iOfft,int whence)
{
	phl_phar_io *pIo = (phl_phar_io *)pHandle;
	ph7_int64 iTarget;
	sxu32 nLen;
	if( pIo == 0 || pIo->pEnt == 0 ){
		return -1;
	}
	nLen = pIo->bWrite ? SyBlobLength(&pIo->sWrite) : SyBlobLength(&pIo->pSrc->sData);
	iTarget = whence == 1 ? (ph7_int64)pIo->nPos + iOfft
	       : (whence == 2 ? (ph7_int64)nLen + iOfft : iOfft);
	if( iTarget < 0 || iTarget > (ph7_int64)nLen ){
		/* php's entry stream refuses a position past the entry's end. */
		return -1;
	}
	pIo->nPos = (sxu32)iTarget;
	return PH7_OK;
}
static ph7_int64 PharStreamTell(void *pHandle)
{
	phl_phar_io *pIo = (phl_phar_io *)pHandle;
	return pIo ? (ph7_int64)pIo->nPos : -1;
}
/* Fill php's thirteen stat fields for one entry (or for a directory). */
static void PharFillStat(phl_phar *pPhar,phl_phar_ent *pEnt,int bDir,ph7_int64 *aVal)
{
	int i;
	for( i = 0 ; i < 13 ; ++i ){
		aVal[i] = 0;
	}
	/* php's phar_dostat: an entry's own permission bits, a directory nothing
	 * declares 0777, and all of it read-only on an archive not open for
	 * writing. */
	if( pEnt && !bDir ){
		aVal[2] = (ph7_int64)(PH7_S_IFREG | (pEnt->nFlags & 0777));
	}else if( pEnt && pEnt->bDir ){
		aVal[2] = (ph7_int64)(PH7_S_IFDIR | (pEnt->nFlags & 0777));
	}else{
		aVal[2] = (ph7_int64)(PH7_S_IFDIR | 0777);
	}
	if( !pPhar->bWriteable ){
		aVal[2] = (aVal[2] & 0555) | (aVal[2] & ~(ph7_int64)0777);
	}
	aVal[3] = 1;
	aVal[7] = (pEnt && !bDir) ? (ph7_int64)pEnt->nSize : 0;
	aVal[8] = aVal[9] = aVal[10] = pEnt ? pEnt->iTime : 0;
	aVal[11] = 512;
	aVal[12] = (aVal[7] + 511) / 512;
}
static int PharStreamStat(void *pHandle,ph7_value *pArray,ph7_value *pWorker)
{
	phl_phar_io *pIo = (phl_phar_io *)pHandle;
	ph7_int64 aVal[13];
	if( pIo == 0 || pIo->pEnt == 0 ){
		return -1;
	}
	PharFillStat(pIo->pPhar,pIo->pEnt,0,aVal);
	return PH7_VfsStatFill(pArray,pWorker,aVal);
}
/*
 * A DIRECTORY inside an archive: php lists the names that sit directly under it,
 * with no `.` or `..` -- an archive has no such entries to report.
 */
static int PharDirOpen(const char *zName,ph7_value *pResource,void **ppHandle)
{
	ph7_vm *pVm = pResource ? pResource->pVm : 0;
	phl_phar *pPhar;
	phl_phar_dir *pDir;
	phl_phar_ent *pEnt;
	const char *zEnt,*zErr;
	SyBlob sDir;
	void *pHead;
	int nEnt = 0;
	if( pVm == 0 ){
		return -1;
	}
	pHead = pVm->pPhars;
	pPhar = PharResolveUrl(pVm,zName,(int)SyStrlen(zName),&zEnt,&nEnt,&zErr);
	if( pPhar == 0 ){
		if( zErr == zPharNoArchive ){
			/* php's lookup failed on the archive's missing file, and scandir()
			 * reports the errno that left -- on every platform. */
			pVm->zDirOpenErr = PharNoArchiveError(pVm,zName,1);
			errno = ENOENT;
		}
		return -1;
	}
	{
		int bFresh = pPhar == (phl_phar *)pVm->pPhars && pPhar != (phl_phar *)pHead;
		const char *zWhy = PharUrlDoorRefusal(pVm,pPhar,bFresh,zName,zEnt);
		if( zWhy ){
			/* ...and the directory opener adds its own line under it. */
			const char *zHead = "phar://";
			int nHead = (int)(sizeof("phar://")-1);
			SyBlob sWhy;
			if( pVm->zOpenUri && pVm->zOpenUriTail == zName ){
				zHead = pVm->zOpenUri;
				nHead = (int)(zName - pVm->zOpenUri);
			}
			SyBlobInit(&sWhy,&pVm->sAllocator);
			SyBlobAppend(&sWhy,zWhy,(sxu32)SyStrlen(zWhy));
			SyBlobReset(&pVm->sPharErr);
			SyBlobFormat(&pVm->sPharErr,"%.*s\nphar url \"%.*s%s\" is unknown",
				(int)SyBlobLength(&sWhy),(const char *)SyBlobData(&sWhy),nHead,zHead,zName);
			SyBlobNullAppend(&pVm->sPharErr);
			SyBlobRelease(&sWhy);
			pVm->zDirOpenErr = (const char *)SyBlobData(&pVm->sPharErr);
			errno = ENOENT;
			return -1;
		}
	}
	/* The directory as the archive names it: normalized, so a Windows
	 * walk's `a.phar\\beta` is `beta` here as php's unixify makes it. */
	SyBlobInit(&sDir,&pVm->sAllocator);
	PharNormalize(zEnt,nEnt,&sDir);
	zEnt = (const char *)SyBlobData(&sDir);
	nEnt = (int)SyBlobLength(&sDir);
	if( nEnt > 0 && !PharIsDir(pPhar,zEnt,nEnt) ){
		/* A name that is no directory in an archive that IS there: php's
		 * opener logs nothing of its own, so the reason is the stream
		 * layer's default. errno is whatever php's last call left; this
		 * leaves a defined one rather than ours. */
		pVm->zDirOpenErr = "operation failed";
		errno = ENOENT;
		SyBlobRelease(&sDir);
		return -1;
	}
	pDir = (phl_phar_dir *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(phl_phar_dir));
	if( pDir == 0 ){
		SyBlobRelease(&sDir);
		return -1;
	}
	SyZero(pDir,sizeof(*pDir));
	pDir->pVm = pVm;
	SySetInit(&pDir->aName,&pVm->sAllocator,sizeof(SyBlob));
	for( pEnt = pPhar->pFirst ; pEnt ; pEnt = pEnt->pNext ){
		const char *z = (const char *)SyBlobData(&pEnt->sName);
		int n = (int)SyBlobLength(&pEnt->sName);
		const char *zRest;
		int nRest,i;
		if( PharIsMagicName(z,n) ){
			continue;   /* ...and neither does its directory stream */
		}
		if( nEnt > 0 ){
			if( n <= nEnt || z[nEnt] != '/' || SyMemcmp(z,zEnt,(sxu32)nEnt) != 0 ){
				continue;
			}
			zRest = &z[nEnt+1];
			nRest = n - nEnt - 1;
		}else{
			zRest = z;
			nRest = n;
		}
		for( i = 0 ; i < nRest && zRest[i] != '/' ; ++i ){}
		{
			/* One name per child, however many entries sit under it. */
			SyBlob *aSeen = (SyBlob *)SySetBasePtr(&pDir->aName);
			sxu32 k,nSeen = SySetUsed(&pDir->aName);
			int bDup = 0;
			for( k = 0 ; k < nSeen ; ++k ){
				if( (int)SyBlobLength(&aSeen[k]) == i
				 && SyMemcmp(SyBlobData(&aSeen[k]),zRest,(sxu32)i) == 0 ){
					bDup = 1;
					break;
				}
			}
			if( !bDup && i > 0 ){
				SyBlob sName;
				SyBlobInit(&sName,&pVm->sAllocator);
				SyBlobAppend(&sName,zRest,(sxu32)i);
				SySetPut(&pDir->aName,(const void *)&sName);
			}
		}
	}
	{
		/* php sorts the listing (phar_make_dirstream: zend_hash_sort with a
		 * binary string compare), so a walk sees byte order -- `10.txt`
		 * before `9.txt`, `B.txt` before `alpha.txt` -- not manifest order. */
		SyBlob *aName = (SyBlob *)SySetBasePtr(&pDir->aName);
		sxu32 k,nName = SySetUsed(&pDir->aName);
		for( k = 1 ; k < nName ; ++k ){
			SyBlob sKey = aName[k];
			sxu32 j = k;
			while( j > 0 ){
				const SyBlob *pPrev = &aName[j-1];
				sxu32 nMin = SyBlobLength(pPrev) < SyBlobLength(&sKey) ? SyBlobLength(pPrev) : SyBlobLength(&sKey);
				int c = SyMemcmp(SyBlobData(pPrev),SyBlobData(&sKey),nMin);
				if( c < 0 || (c == 0 && SyBlobLength(pPrev) <= SyBlobLength(&sKey)) ){
					break;
				}
				aName[j] = aName[j-1];
				j--;
			}
			aName[j] = sKey;
		}
	}
	SyBlobRelease(&sDir);
	*ppHandle = (void *)pDir;
	return PH7_OK;
}
static int PharDirRead(void *pHandle,ph7_context *pCtx)
{
	phl_phar_dir *pDir = (phl_phar_dir *)pHandle;
	SyBlob *aName;
	if( pDir == 0 || pDir->nCur >= SySetUsed(&pDir->aName) ){
		return -1;
	}
	aName = (SyBlob *)SySetBasePtr(&pDir->aName);
	ph7_result_string(pCtx,(const char *)SyBlobData(&aName[pDir->nCur]),
		(int)SyBlobLength(&aName[pDir->nCur]));
	pDir->nCur++;
	return PH7_OK;
}
static void PharDirRewind(void *pHandle)
{
	phl_phar_dir *pDir = (phl_phar_dir *)pHandle;
	if( pDir ){
		pDir->nCur = 0;
	}
}
static void PharDirClose(void *pHandle)
{
	phl_phar_dir *pDir = (phl_phar_dir *)pHandle;
	SyBlob *aName;
	sxu32 n,i;
	if( pDir == 0 ){
		return;
	}
	aName = (SyBlob *)SySetBasePtr(&pDir->aName);
	n = SySetUsed(&pDir->aName);
	for( i = 0 ; i < n ; ++i ){
		SyBlobRelease(&aName[i]);
	}
	SySetRelease(&pDir->aName);
	SyMemBackendFree(&pDir->pVm->sAllocator,pDir);
}
/*
 * Closing a handle opened for WRITING is what commits the bytes to the entry --
 * and, for a phar-format archive, rewrites the file. php buffers the same way
 * (its `startBuffering`/`stopBuffering` pair is the explicit form of it).
 */
static void PharStreamClose(void *pHandle)
{
	phl_phar_io *pIo = (phl_phar_io *)pHandle;
	ph7_vm *pVm;
	if( pIo == 0 ){
		return;
	}
	pVm = pIo->pPhar->pVm;
	if( pIo->bWrite && pIo->pEnt ){
		SyBlobReset(&pIo->pEnt->sData);
		SyBlobAppend(&pIo->pEnt->sData,SyBlobData(&pIo->sWrite),SyBlobLength(&pIo->sWrite));
		pIo->pEnt->nSize = SyBlobLength(&pIo->pEnt->sData);
		pIo->pEnt->nCompSize = pIo->pEnt->nSize;
		pIo->pEnt->nFlags &= ~(sxu32)PHAR_C_MASK;
		pIo->pEnt->bLoaded = 1;
		pIo->pEnt->iTime = (sxi64)time(0);
		PharCommit(pIo->pPhar);
	}
	PharUnref(pIo->pPhar);
	SyBlobRelease(&pIo->sWrite);
	SyMemBackendFree(&pVm->sAllocator,pIo);
}
PH7_PRIVATE const ph7_io_stream sPHAR_Stream = {
	"phar",
	PH7_IO_STREAM_VERSION,
	PharStreamOpen,   /* xOpen */
	PharDirOpen,      /* xOpenDir */
	PharStreamClose,  /* xClose */
	PharDirClose,     /* xCloseDir */
	PharStreamRead,   /* xRead */
	PharDirRead,      /* xReadDir */
	PharStreamWrite,  /* xWrite */
	PharStreamSeek,   /* xSeek */
	0,                /* xLock */
	PharDirRewind,    /* xRewindDir */
	PharStreamTell,   /* xTell */
	0,                /* xTrunc */
	0,                /* xSync */
	PharStreamStat    /* xStat */
};
PH7_PRIVATE int PH7_PharStreamIs(const ph7_io_stream *pStream)
{
	return pStream == &sPHAR_Stream;
}
/*
 * The stat family over a `phar://` path. php routes every one of its members
 * through the wrapper's url_stat, which is what makes `file_exists()`,
 * `is_dir()` and `filesize()` answer about the ARCHIVE's contents rather than
 * about a file of that name on disk -- there is none.
 */
PH7_PRIVATE int PH7_PharUrlStat(ph7_vm *pVm,const char *zPath,ph7_int64 *aVal)
{
	phl_phar *pPhar;
	phl_phar_ent *pEnt;
	const char *zEnt,*zErr;
	void *pHead = pVm->pPhars;
	int nEnt = 0;
	pPhar = PharResolveUrl(pVm,zPath,(int)SyStrlen(zPath),&zEnt,&nEnt,&zErr);
	if( pPhar == 0 || PharUrlDoorRefusal(pVm,pPhar,
			pPhar == (phl_phar *)pVm->pPhars && pPhar != (phl_phar *)pHead,zPath,zEnt) ){
		return -1;
	}
	while( nEnt > 0 && PHAR_SPLIT_SEP(zEnt[0]) ){ zEnt++; nEnt--; }
	while( nEnt > 0 && PHAR_SPLIT_SEP(zEnt[nEnt-1]) ){ nEnt--; }
	pEnt = PharFindEnt(pPhar,zEnt,nEnt);
	if( pEnt && !pEnt->bDir ){
		PharFillStat(pPhar,pEnt,0,aVal);
		return 0;
	}
	if( PharIsDir(pPhar,zEnt,nEnt) ){
		PharFillStat(pPhar,pEnt,1,aVal);
		return 0;
	}
	return -1;
}
/* ------------------------------------------------------------------ */
/* The classes                                                         */
/* ------------------------------------------------------------------ */
/*
 * A Phar OBJECT is two things at once, and php's own `spl_filesystem_object`
 * is why: an ARCHIVE (what every verb below asks about) and a DIRECTORY
 * ITERATOR positioned on one of its entries. That is what makes `getPath()`
 * answer the archive while `getFilename()` answers the entry the cursor is on,
 * and it is the whole reason Phar extends RecursiveDirectoryIterator rather
 * than holding one.
 */
#define PHAR_SLOT_RES  "__res"    /* the phl_phar */
#define PHAR_SLOT_CUR  "__cur"    /* the iteration cursor */
#define PHAR_SLOT_DIR  "__dir"    /* the directory this iterator walks ("" = the root) */
#define PHAR_SLOT_SUB  "__sub"    /* php's sub path: null until getChildren() sets one */
#define PHAR_SLOT_LIST "__ls"     /* the walk's listing, taken at construction */
#define PHAR_SLOT_ENT  "__ent"    /* PharFileInfo: the entry name */
#define PHAR_SLOT_PHAR "__phar"   /* PharFileInfo: the archive's path */

/*
 * The two slots php's SplFileInfo keeps its pathname in. A Phar and a
 * PharFileInfo are both SplFileInfos, and every inherited accessor reads them,
 * so filling them is what makes `getBasename()`, `getExtension()` and
 * `__toString()` answer without a line of code here.
 */
static void PharSetSplPath(ph7_vm *pVm,ph7_class_instance *pThis,const char *zPath,int nPath)
{
	int nFile = nPath,nDir;
	while( nFile > 1 && (zPath[nFile-1] == '/' || zPath[nFile-1] == '\\') ){
		nFile--;
	}
	nDir = nFile;
	while( nDir > 1 && zPath[nDir-1] != '/' && zPath[nDir-1] != '\\' ){
		nDir--;
	}
	if( nDir > 0 ){
		nDir--;
	}
	PH7_NativeSetAttrStr(pVm,pThis,"__n",zPath,nFile);
	PH7_NativeSetAttrStr(pVm,pThis,"__p",zPath,nDir);
	PH7_NativeSetAttrInt(pVm,pThis,"__ni",1);   /* a name IS set (SplFileInfo's SfiNamed) */
}
static phl_phar * PharOfInstance(ph7_class_instance *pThis)
{
	ph7_value *pRes;
	if( pThis == 0 ){
		return 0;
	}
	pRes = PH7_NativeAttr(pThis,PHAR_SLOT_RES);
	if( pRes == 0 || (pRes->iFlags & MEMOBJ_RES) == 0 ){
		return 0;
	}
	if( pRes->rVal == 0 && pRes->x.pOther ){
		/* A name that holds nothing may outlive its archive: one emptied and
		 * let go is forgotten under it. */
		phl_phar *p;
		for( p = (phl_phar *)pThis->pVm->pPhars ; p && p != (phl_phar *)pRes->x.pOther ; p = p->pNext ){}
		return p;
	}
	return (phl_phar *)pRes->x.pOther;
}
/* The archive an instance holds, if the registry still has it: an object can
 * outlive the per-VM registry at teardown, and must then touch nothing. A
 * PharFileInfo of a directory only the entry names imply names its archive
 * without holding it -- php's temporary directory entry takes no reference --
 * and says so in its slot's otherwise unused real half. */
static phl_phar * PharHeldBy(ph7_class_instance *pThis)
{
	phl_phar *pPhar = PharOfInstance(pThis);
	phl_phar *p;
	if( pPhar == 0 || PH7_NativeAttr(pThis,PHAR_SLOT_RES)->rVal == 0 ){
		return 0;
	}
	for( p = (phl_phar *)pThis->pVm->pPhars ; p ; p = p->pNext ){
		if( p == pPhar ){
			return pPhar;
		}
	}
	return 0;
}
static void PharAttachAs(ph7_class_instance *pThis,phl_phar *pPhar,int bHold)
{
	ph7_value *pRes = PH7_NativeAttr(pThis,PHAR_SLOT_RES);
	if( pRes ){
		phl_phar *pOld = PharHeldBy(pThis);
		if( pOld == pPhar ){
			pOld->nRef--;   /* taken again just below: never a last release */
		}else if( pOld ){
			PharUnref(pOld);
		}
		PH7_MemObjRelease(pRes);
		pRes->x.pOther = pPhar;
		MemObjSetType(pRes,MEMOBJ_RES);
		pRes->rVal = bHold ? 1 : 0;
		if( bHold ){
			pPhar->nRef++;
		}
	}
}
/* php's open-or-create marks the archive writeable when the directive lets it
 * be written: always for a data archive. */
static void PharMarkWriteable(ph7_vm *pVm,phl_phar *pPhar)
{
	if( pPhar && (!PharReadonly(pVm) || pPhar->bData) ){
		pPhar->bWriteable = 1;
	}
}
/* The process umask, which php takes off the bits of an entry made from a
 * string. Windows has none to take. */
static sxu32 PharUmask(ph7_vm *pVm)
{
#ifndef __WINNT__
	const ph7_vfs *pVfs = pVm->pEngine ? pVm->pEngine->pVfs : 0;
	if( pVfs && pVfs->xUmask ){
		int iOld = pVfs->xUmask(0);
		pVfs->xUmask(iOld);
		return (sxu32)iOld & 0777;
	}
#else
	SXUNUSED(pVm);
#endif
	return 0;
}
static void PharAttach(ph7_class_instance *pThis,phl_phar *pPhar)
{
	PharAttachAs(pThis,pPhar,1);
}
static void PharSetInt(ph7_class_instance *pThis,const char *zSlot,sxi64 iVal)
{
	ph7_value *pVal = PH7_NativeAttr(pThis,zSlot);
	if( pVal ){
		PH7_MemObjRelease(pVal);
		PH7_MemObjInitFromInt(pThis->pVm,pVal,iVal);
	}
}
static void PharSetStr(ph7_class_instance *pThis,const char *zSlot,const char *zVal,int nVal)
{
	ph7_value *pVal = PH7_NativeAttr(pThis,zSlot);
	if( pVal ){
		PH7_MemObjRelease(pVal);
		MemObjSetType(pVal,MEMOBJ_STRING);
		SyBlobReset(&pVal->sBlob);
		if( nVal > 0 ){
			SyBlobAppend(&pVal->sBlob,zVal,(sxu32)nVal);
		}
	}
}
/* The archive a method was called on, with php's refusal for an object whose
 * constructor never ran. */
static phl_phar * PharThis(ph7_context *pCtx)
{
	phl_phar *pPhar = PharOfInstance(PH7_ContextThis(pCtx));
	if( pPhar == 0 ){
		PH7_VmThrowException(pCtx,"BadMethodCallException",
			"Cannot call method on an uninitialized Phar object");
		return 0;
	}
	return pPhar;
}
/* php's five write refusals, one per door. Each names its own door's verb,
 * which is why they cannot share a sentence. */
#define PHAR_RO_WRITE   0   /* "Cannot write out phar archive, phar is read-only" */
#define PHAR_RO_SETTING 1   /* "Write operations disabled by the php.ini setting phar.readonly" */
#define PHAR_RO_STUB    2   /* "Cannot change stub, phar is read-only" */
#define PHAR_RO_COMPRESS 3  /* "Phar is readonly, cannot change compression" */
#define PHAR_RO_ARCHIVE 4   /* "Cannot write to archive - write operations restricted by INI setting" */
static int PharRefuseWrite(ph7_context *pCtx,int eKind)
{
	phl_phar *pPhar = PharOfInstance(PH7_ContextThis(pCtx));
	if( !PharReadonly(pCtx->pVm) || (pPhar && pPhar->bData) ){
		/* `phar.readonly` guards the archives that can be EXECUTED. A PharData
		 * is a plain tar or zip and php lets a script write one whatever the
		 * directive says -- which is what makes it the class an installer uses
		 * to build a distribution archive on a stock php. */
		return 0;
	}
	switch( eKind ){
	case PHAR_RO_SETTING:
		PH7_VmThrowException(pCtx,"BadMethodCallException",
			"Write operations disabled by the php.ini setting phar.readonly");
		break;
	case PHAR_RO_STUB:
		PH7_VmThrowException(pCtx,"UnexpectedValueException",
			"Cannot change stub, phar is read-only");
		break;
	case PHAR_RO_COMPRESS:
		PH7_VmThrowException(pCtx,"BadMethodCallException",
			"Phar is readonly, cannot change compression");
		break;
	case PHAR_RO_ARCHIVE:
		PH7_VmThrowException(pCtx,"UnexpectedValueException",
			"Cannot write to archive - write operations restricted by INI setting");
		break;
	default:
		PH7_VmThrowException(pCtx,"UnexpectedValueException",
			"Cannot write out phar archive, phar is read-only");
		break;
	}
	return 1;
}
/*
 * A Phar object iterates a DIRECTORY of the archive, not its manifest: php's
 * `foreach ($phar as $f)` yields the five names at the archive's root, and a
 * RecursiveIteratorIterator over it descends into them to reach all 831. The
 * children of a directory are the distinct first segments of the entry names
 * under it, which is the same rule the wrapper's opendir() follows -- a
 * directory nothing declares still has children.
 *
 * php's walk is the directory STREAM its constructor opened, and that stream
 * copied the names when it was opened: an entry added afterwards is never
 * walked, and one removed afterwards still is (its info object is then the
 * refusal). So the listing is taken once, when the instance is constructed,
 * and kept in its own slot -- every record a native-order sxu32 length and the
 * name's bytes.
 */
static void PharListChildren(phl_phar *pPhar,const char *zDir,int nDir,SyBlob *pOut)
{
	phl_phar_ent *pEnt;
	SyBlob sSeen;
	const char *zBest = 0;
	sxu32 nBest = 0;
	SyBlobInit(&sSeen,&pPhar->pVm->sAllocator);
	for( pEnt = pPhar->pFirst ; pEnt ; pEnt = pEnt->pNext ){
		const char *z = (const char *)SyBlobData(&pEnt->sName);
		int n = (int)SyBlobLength(&pEnt->sName);
		const char *zRest;
		int nRest,nSeg,bDup = 0;
		sxu32 k,nThis;
		if( PharIsMagicName(z,n) ){
			continue;   /* php's walk never shows the magic directory */
		}
		if( nDir > 0 ){
			if( n <= nDir || z[nDir] != '/' || SyMemcmp(z,zDir,(sxu32)nDir) != 0 ){
				continue;
			}
			zRest = &z[nDir+1];
			nRest = n - nDir - 1;
		}else{
			zRest = z;
			nRest = n;
		}
		for( nSeg = 0 ; nSeg < nRest && zRest[nSeg] != '/' ; ++nSeg ){}
		if( nSeg < 1 ){
			continue;
		}
		/* One row per NAME, whatever sits under it. */
		for( k = 0 ; k < SyBlobLength(&sSeen) ; k += (sxu32)sizeof(sxu32) + nThis ){
			SyMemcpy((const char *)SyBlobData(&sSeen) + k,&nThis,sizeof(sxu32));
			if( nThis == (sxu32)nSeg
			 && SyMemcmp((const char *)SyBlobData(&sSeen) + k + sizeof(sxu32),zRest,nThis) == 0 ){
				bDup = 1;
				break;
			}
		}
		if( !bDup ){
			nThis = (sxu32)nSeg;
			SyBlobAppend(&sSeen,&nThis,sizeof(sxu32));
			SyBlobAppend(&sSeen,zRest,nThis);
		}
	}
	/*
	 * php lists a phar directory SORTED by name (its own `phar_compare_dir_name`
	 * over the whole listing), not in manifest order -- composer.phar's manifest
	 * starts at `src/...` and php's first child is `LICENSE`. The names are
	 * therefore written out smallest first, in byte order.
	 */
	for(;;){
		const char *z = (const char *)SyBlobData(&sSeen);
		const char *zMin = 0;
		sxu32 nMin = 0,k,nThis;
		for( k = 0 ; k < SyBlobLength(&sSeen) ; k += (sxu32)sizeof(sxu32) + nThis ){
			const char *zThis = &z[k + sizeof(sxu32)];
			int iBest,iMin;
			SyMemcpy(&z[k],&nThis,sizeof(sxu32));
			iBest = zBest ? SyMemcmp(zThis,zBest,nThis < nBest ? nThis : nBest) : 1;
			if( iBest < 0 || (iBest == 0 && nThis <= nBest) ){
				continue;
			}
			iMin = zMin ? SyMemcmp(zThis,zMin,nThis < nMin ? nThis : nMin) : -1;
			if( iMin < 0 || (iMin == 0 && nThis < nMin) ){
				zMin = zThis;
				nMin = nThis;
			}
		}
		if( zMin == 0 ){
			break;
		}
		SyBlobAppend(pOut,&nMin,sizeof(sxu32));
		SyBlobAppend(pOut,zMin,nMin);
		zBest = zMin;
		nBest = nMin;
	}
	SyBlobRelease(&sSeen);
}
/* The directory an instance walks, and the child its cursor is on. */
static void PharCursorDir(ph7_class_instance *pThis,SyBlob *pDir)
{
	ph7_value *pVal = PH7_NativeAttr(pThis,PHAR_SLOT_DIR);
	SyBlobReset(pDir);
	if( pVal && (pVal->iFlags & MEMOBJ_STRING) && SyBlobLength(&pVal->sBlob) > 0 ){
		SyBlobAppend(pDir,SyBlobData(&pVal->sBlob),SyBlobLength(&pVal->sBlob));
	}
}
/* Take the walk's listing: what its constructor's directory stream would copy. */
static void PharTakeListing(ph7_class_instance *pThis,phl_phar *pPhar)
{
	ph7_value *pVal = PH7_NativeAttr(pThis,PHAR_SLOT_LIST);
	SyBlob sDir;
	if( pVal == 0 ){
		return;
	}
	PH7_MemObjRelease(pVal);
	MemObjSetType(pVal,MEMOBJ_STRING);
	SyBlobReset(&pVal->sBlob);
	SyBlobInit(&sDir,&pPhar->pVm->sAllocator);
	PharCursorDir(pThis,&sDir);
	PharListChildren(pPhar,(const char *)SyBlobData(&sDir),(int)SyBlobLength(&sDir),&pVal->sBlob);
	SyBlobRelease(&sDir);
}
/*
 * The listed child the cursor is on, joined to the walk's directory. Whether it
 * is a directory is asked of the archive as it is NOW; a name removed since the
 * listing was taken is neither.
 */
static int PharCursorChild(ph7_class_instance *pThis,phl_phar *pPhar,SyBlob *pName,int *pbDir)
{
	ph7_value *pList = PH7_NativeAttr(pThis,PHAR_SLOT_LIST);
	sxi64 iIdx = PH7_NativeAttrInt(pThis,PHAR_SLOT_CUR);
	const char *z;
	sxu32 k,nAll,nThis;
	if( pList == 0 || (pList->iFlags & MEMOBJ_STRING) == 0 || iIdx < 0 ){
		return 0;
	}
	z = (const char *)SyBlobData(&pList->sBlob);
	nAll = SyBlobLength(&pList->sBlob);
	for( k = 0 ; k < nAll ; k += (sxu32)sizeof(sxu32) + nThis ){
		SyMemcpy(&z[k],&nThis,sizeof(sxu32));
		if( iIdx-- > 0 ){
			continue;
		}
		PharCursorDir(pThis,pName);
		if( SyBlobLength(pName) > 0 ){
			SyBlobAppend(pName,"/",1);
		}
		SyBlobAppend(pName,&z[k + sizeof(sxu32)],nThis);
		if( pbDir ){
			*pbDir = PharIsDir(pPhar,(const char *)SyBlobData(pName),(int)SyBlobLength(pName));
		}
		return 1;
	}
	return 0;
}
/* Build `phar://<archive>/<entry>`, the name every phar path is written as. */
static void PharUrl(phl_phar *pPhar,const char *zEnt,int nEnt,SyBlob *pOut)
{
	SyBlobAppend(pOut,"phar://",sizeof("phar://")-1);
	SyBlobAppend(pOut,SyBlobData(&pPhar->sPath),SyBlobLength(&pPhar->sPath));
	SyBlobAppend(pOut,"/",1);
	if( nEnt > 0 ){
		SyBlobAppend(pOut,zEnt,(sxu32)nEnt);
	}
}
/*
 * The SplFileInfo half of an ARCHIVE is php's directory iterator over the
 * walk's own url: its path is `phar://<archive>[/<dir>]` and its entry the
 * child the cursor is on, so every inherited accessor -- getBasename(),
 * getType(), isFile(), getSize(), getRealPath() -- describes that entry. Kept
 * in step at every move; the joined name is rebuilt lazily from the two.
 */
static void PharSyncWalk(ph7_vm *pVm,ph7_class_instance *pThis,phl_phar *pPhar)
{
	SyBlob sDir,sName;
	int n,i;
	SyBlobInit(&sDir,&pVm->sAllocator);
	SyBlobInit(&sName,&pVm->sAllocator);
	PharCursorDir(pThis,&sDir);
	PharUrl(pPhar,(const char *)SyBlobData(&sDir),(int)SyBlobLength(&sDir),&sName);
	n = (int)SyBlobLength(&sName);
	if( SyBlobLength(&sDir) < 1 ){
		n--; /* the root's url ends on the slash PharUrl wrote */
	}
	PH7_NativeSetAttrStr(pVm,pThis,"__p",(const char *)SyBlobData(&sName),n);
	PH7_NativeSetAttrStr(pVm,pThis,"__n","",0);
	SyBlobReset(&sName);
	if( PharCursorChild(pThis,pPhar,&sName,0) ){
		const char *z = (const char *)SyBlobData(&sName);
		n = (int)SyBlobLength(&sName);
		for( i = n ; i > 0 && z[i-1] != '/' ; --i ){
		}
		PH7_NativeSetAttrStr(pVm,pThis,"__e",&z[i],n - i);
	}else{
		PH7_NativeSetAttrStr(pVm,pThis,"__e","",0);
	}
	SyBlobRelease(&sName);
	SyBlobRelease(&sDir);
}
/* A PharFileInfo for one entry: php hands one back from offsetGet() and from
 * every step of the iteration. */
static ph7_class_instance * PharNewFileInfo(ph7_context *pCtx,phl_phar *pPhar,
	phl_phar_ent *pEnt)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class *pClass = PH7_VmExtractClass(pVm,"PharFileInfo",sizeof("PharFileInfo")-1,FALSE,0);
	ph7_class_instance *pThis;
	SyBlob sUrl;
	if( pClass == 0 ){
		return 0;
	}
	pThis = PH7_NewClassInstance(pVm,pClass);
	if( pThis == 0 ){
		return 0;
	}
	SyBlobInit(&sUrl,&pVm->sAllocator);
	PharUrl(pPhar,(const char *)SyBlobData(&pEnt->sName),(int)SyBlobLength(&pEnt->sName),&sUrl);
	/* The inherited SplFileInfo half answers about the ENTRY's url, which is
	 * what php shows for `getPathname()`. */
	PharSetSplPath(pVm,pThis,(const char *)SyBlobData(&sUrl),(int)SyBlobLength(&sUrl));
	PharSetStr(pThis,PHAR_SLOT_ENT,(const char *)SyBlobData(&pEnt->sName),
		(int)SyBlobLength(&pEnt->sName));
	PharSetStr(pThis,PHAR_SLOT_PHAR,(const char *)SyBlobData(&pPhar->sPath),
		(int)SyBlobLength(&pPhar->sPath));
	PharAttach(pThis,pPhar);
	SyBlobRelease(&sUrl);
	return pThis;
}
/* The entry a PharFileInfo names. */
static phl_phar_ent * PharFileInfoEnt(ph7_context *pCtx,phl_phar **ppPhar)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	phl_phar *pPhar = PharOfInstance(pThis);
	ph7_value *pName;
	if( pPhar == 0 ){
		PH7_VmThrowException(pCtx,"BadMethodCallException",
			"Cannot call method on an uninitialized PharFileInfo object");
		return 0;
	}
	pName = PH7_NativeAttr(pThis,PHAR_SLOT_ENT);
	if( ppPhar ){
		*ppPhar = pPhar;
	}
	if( pName == 0 ){
		return 0;
	}
	return PharFindEnt(pPhar,(const char *)SyBlobData(&pName->sBlob),
		(int)SyBlobLength(&pName->sBlob));
}
/*
 * Which format a NAME asks for. php reads the extension: `.phar` is its own
 * format and only an executable archive may carry it, `.tar`/`.tar.gz`/`.tgz`
 * are tar and `.zip` is zip. Anything else is not an archive name at all.
 */
static int PharFormatFromName(const char *zPath,int nPath,int bData)
{
	static const struct { const char *zExt; int iFmt; int bDataOnly; } aExt[] = {
		{ ".phar", PHAR_FORMAT_PHAR, 0 },
		{ ".tar",  PHAR_FORMAT_TAR,  1 },
		{ ".tgz",  PHAR_FORMAT_TAR,  1 },
		{ ".zip",  PHAR_FORMAT_ZIP,  1 }
	};
	sxu32 k;
	for( k = 0 ; k < SX_ARRAYSIZE(aExt) ; ++k ){
		int nExt = (int)SyStrlen(aExt[k].zExt);
		int i;
		for( i = 0 ; i + nExt <= nPath ; ++i ){
			if( SyStrnicmp(&zPath[i],aExt[k].zExt,(sxu32)nExt) != 0 ){
				continue;
			}
			if( aExt[k].bDataOnly && !bData ){
				/* php lets a Phar carry a `.phar.tar` name; a bare `.tar` is a
				 * data archive's. */
				continue;
			}
			if( !aExt[k].bDataOnly && bData ){
				/* ...and a PharData may not be a `.phar`. */
				return 0;
			}
			if( aExt[k].iFmt == PHAR_FORMAT_PHAR && nPath - i - nExt >= 4
			 && SyStrnicmp(&zPath[i+nExt],".tar",4) == 0 ){
				/* `.phar.tar` is an executable archive in tar's clothes. */
				return PHAR_FORMAT_TAR;
			}
			if( aExt[k].iFmt == PHAR_FORMAT_PHAR && nPath - i - nExt >= 4
			 && SyStrnicmp(&zPath[i+nExt],".zip",4) == 0 ){
				/* ...and `.phar.zip` in zip's. */
				return PHAR_FORMAT_ZIP;
			}
			return aExt[k].iFmt;
		}
	}
	return 0;
}
/*
 * PharPathMissing for the name walk: php's walk STATS each name, and under
 * open_basedir a refused stat is a warning named after the function that asked
 * (zFn) -- once per name, in the walk's order. A zero zFn asks in silence.
 */
/* The name a constructor's walk warnings carry: `Phar::__construct` or
 * `PharData::__construct`, as the context names the running method. */
static const char * PharDiagFn(ph7_context *pCtx,char *zBuf,int nBuf)
{
	if( SyBlobLength(&pCtx->pVm->sOpenBasedir) == 0 ){
		return 0;   /* (no restriction: nothing to say, and nothing to format) */
	}
	return PH7_CtxDiagFuncName(pCtx,zBuf,nBuf);
}
static int PharWalkMissing(ph7_vm *pVm,const char *zPath,const char *zFn)
{
	if( zFn && PH7_VmBasedirRefused(pVm,zFn,zPath) ){
		return 1;   /* php's stat of it failed, and said so */
	}
	return PharPathMissing(pVm,zPath);
}
/*
 * php's test of an archive NAME (phar_detect_phar_fname_ext, as its
 * constructors and its open-or-create run it on a complete name), which is
 * not a test of the last component's extension: it walks every dot of the
 * whole path, each one opening a candidate extension that runs to the next
 * `/`, and the first candidate that passes decides. bExec is php's
 * `executable`: 1 for a Phar, which needs a `.phar` that ends the candidate
 * or is followed by `.` or `/`; 0 for a PharData, which may have anything
 * BUT such a `.phar`. A passing candidate must then name a file (bCreate 0)
 * or a place a new one can go (bCreate 1) -- never a directory.
 */
static int PharNameAnalyze(ph7_vm *pVm,const char *zName,int nUpTo,int bCreate,const char *zFn)
{
	const ph7_vfs *pVfs = pVm->pEngine ? pVm->pEngine->pVfs : 0;
	SyBlob sTry;
	int rc = 0;
	if( pVfs == 0 || pVfs->xIsdir == 0 ){
		return 0;
	}
	SyBlobInit(&sTry,&pVm->sAllocator);
	SyBlobAppend(&sTry,zName,(sxu32)nUpTo);
	SyBlobNullAppend(&sTry);
	if( PharFindByPath(pVm,zName,nUpTo) ){
		rc = 1;
	}else if( !PharWalkMissing(pVm,(const char *)SyBlobData(&sTry),zFn) ){
		/* bCreate 2 is php's "either": a file there, or room for one. */
		rc = pVfs->xIsdir((const char *)SyBlobData(&sTry)) != PH7_OK && bCreate != 1;
	}else if( bCreate ){
		/* A new archive needs the directory it would be written into. */
		char *z = (char *)SyBlobData(&sTry);
		int j;
		for( j = nUpTo - 1 ; j >= 0 && !PHAR_SPLIT_SEP(z[j]) ; --j ){}
		if( j < 0 ){
			rc = 1;
		}else{
			z[j > 0 ? j : 1] = 0;
			rc = !PharWalkMissing(pVm,z,zFn) && pVfs->xIsdir(z) == PH7_OK;
		}
	}
	SyBlobRelease(&sTry);
	return rc;
}
static int PharNameCheckExt(ph7_vm *pVm,const char *zName,int nName,int iExt,int nExt,
	int bExec,int bCreate,const char *zFn)
{
	const char *zExt = &zName[iExt];
	int nRest = nName - iExt,iPos = -1,i,bPhar;
	if( nExt >= 50 ){
		return 0;
	}
	/* php's strstr() runs from the candidate to the END of the name. */
	for( i = 0 ; i + 5 <= nRest ; ++i ){
		if( SyMemcmp(&zExt[i],".phar",5) == 0 ){
			iPos = i;
			break;
		}
	}
	bPhar = iPos >= 0 && (iPos + 5 == nRest || zExt[iPos+5] == '/' || zExt[iPos+5] == '.');
	if( bExec ){
		if( iPos < 0 || (iPos > 0 && zExt[iPos-1] == '/') || !bPhar ){
			return 0;
		}
		/* `ext_len - (pos - ext_str) < 5` in size_t: a `.phar` past the
		 * candidate wraps the difference and passes. */
		if( iPos <= nExt && nExt - iPos < 5 ){
			return 0;
		}
		return PharNameAnalyze(pVm,zName,iExt + nExt,bCreate,zFn);
	}
	if( !(bPhar && zName[iExt + iPos - 1] != '/')
	 && nRest > 1 && zExt[1] != '.' && zExt[1] != '/' ){
		return PharNameAnalyze(pVm,zName,iExt + nExt,bCreate,zFn);
	}
	return 0;
}
static int PharNameDetect(ph7_vm *pVm,const char *zName,int nName,int bExec,int bCreate,
	int *piExt,int *pnExt,const char *zFn)
{
	int iDot,iSlash;
	if( nName <= 1 ){
		return 0;
	}
	for( iDot = 1 ; iDot < nName ; ++iDot ){
		if( zName[iDot] != '.' || PHAR_SPLIT_SEP(zName[iDot-1]) ){
			continue;
		}
		for( iSlash = iDot ; iSlash < nName && !PHAR_SPLIT_SEP(zName[iSlash]) ; ++iSlash ){}
		if( PharNameCheckExt(pVm,zName,nName,iDot,iSlash - iDot,bExec,bCreate,zFn) ){
			*piExt = iDot;
			*pnExt = iSlash - iDot;
			return 1;
		}
		if( iSlash == nName ){
			/* The last candidate: php stops at a name with no `/` after it. */
			return 0;
		}
	}
	return 0;
}
/* An archive with nothing in it, of the format the name asked for. */
static phl_phar * PharNewEmpty(ph7_vm *pVm,const char *zPath,int nPath,int iFmt,int bData)
{
	phl_phar *pPhar = (phl_phar *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(phl_phar));
	if( pPhar == 0 ){
		return 0;
	}
	SyZero(pPhar,sizeof(*pPhar));
	pPhar->pVm = pVm;
	pPhar->bData = bData;
	pPhar->iFormat = iFmt;
	/* php's in-memory version of an archive IT made is its own api, 1.1.1,
	 * in every format -- only the manifest it writes says 1.1.0, so the
	 * same archive read back by a later run answers that. */
	pPhar->nApi = 0x1110;
	SyBlobInit(&pPhar->sPath,&pVm->sAllocator);
	SyBlobInit(&pPhar->sAlias,&pVm->sAllocator);
	SyBlobInit(&pPhar->sUrlAlias,&pVm->sAllocator);
	SyBlobInit(&pPhar->sStub,&pVm->sAllocator);
	SyBlobInit(&pPhar->sMeta,&pVm->sAllocator);
	SyBlobInit(&pPhar->sFile,&pVm->sAllocator);
	SyBlobInit(&pPhar->sSig,&pVm->sAllocator);
	SyBlobInit(&pPhar->sPrivKey,&pVm->sAllocator);
	SyBlobAppend(&pPhar->sPath,zPath,(sxu32)nPath);
	pPhar->pNext = (phl_phar *)pVm->pPhars;
	pVm->pPhars = pPhar;
	return pPhar;
}
/*
 * Is this reason the signature one? Every algorithm's sentence carries the
 * same middle, and matching on it is what keeps the three shapes of php's
 * refusal apart without a second out-parameter.
 */
static int PharSigSentence(const char *zErr)
{
	const char *z = zErr;
	while( *z ){
		if( *z == 's' && SyStrncmp(z,"signature could not be verified",
				sizeof("signature could not be verified") - 1) == 0 ){
			return 1;
		}
		++z;
	}
	return 0;
}
/*
 * Does the extension php's name screen settled on say zip or tar, and which?
 * php only looks at the FIRST `z` and the first `t` in it, zip before tar,
 * case and all, and an extension of three bytes or fewer says neither. Such a
 * name opens an existing archive as the class asked; any other leaves it what
 * its contents are. It is also what a NEW archive's format is.
 */
static int PharExtNamesFormat(const char *zName,int nName,int iExt,int nExt)
{
	static const char azWord[2][4] = { "zip","tar" };
	static const int aFmt[2] = { PHAR_FORMAT_ZIP,PHAR_FORMAT_TAR };
	int k,i;
	if( nExt <= 3 ){
		return 0;
	}
	for( k = 0 ; k < 2 ; ++k ){
		for( i = iExt ; i < iExt + nExt && zName[i] != azWord[k][0] ; ++i ){}
		if( i < iExt + nExt && i + 2 < nName
		 && zName[i+1] == azWord[k][1] && zName[i+2] == azWord[k][2] ){
			return aFmt[k];
		}
	}
	return 0;
}
/* ---- Phar::__construct ---- */
/*
 * `new Phar('phar://<archive>/<dir>')`. php splits the url with its name screen
 * (phar_split_fname, in the mode that takes an existing file or a name a new one
 * can go under): a first component an archive is ALIASED by, or the path of an
 * archive already open, settles the archive part -- the open one only if it is
 * the class's kind -- and otherwise the walk over the dots does. The
 * constructor then runs on that part exactly as on a plain name, so a new
 * archive is created and an alias, which is no file, is refused as a name; the
 * rest is the directory it walks. Only a url the screen cannot split at all is
 * refused as a url. Answers the archive part's length, or 0.
 */
static int PharCtorSplit(ph7_vm *pVm,const char *z,int n,int bExec,const char *zFn)
{
	phl_phar *p;
	int i,iExt = 0,nExt = 0;
	for( i = 0 ; i < n && !PHAR_SPLIT_SEP(z[i]) ; ++i ){}
	if( i < n && i > 0 ){
		if( z[i-1] == ':' && i + 1 < n && PHAR_SPLIT_SEP(z[i+1]) ){
			return 0;
		}
		if( PharFindByAlias(pVm,z,i) ){
			return i;
		}
	}
	for( p = (phl_phar *)pVm->pPhars ; p ; p = p->pNext ){
		int nP = (int)SyBlobLength(&p->sPath);
		if( nP <= n && SyMemcmp(SyBlobData(&p->sPath),z,(sxu32)nP) == 0
		 && (nP == n || PHAR_SPLIT_SEP(z[nP])) ){
			return p->bData != bExec ? nP : 0;
		}
	}
	return PharNameDetect(pVm,z,n,bExec,2,&iExt,&nExt,zFn) ? iExt + nExt : 0;
}
/*
 * The constructor proper, on an archive NAME and the directory of it to walk
 * ("" for the root). The walk opens its url through the read door, which may
 * refuse the archive; then a name in it that is no directory is the
 * iterator's refusal, which the phar wrapper words as "operation failed".
 */
static int PharWalkDirRefused(ph7_context *pCtx,phl_phar *pPhar,const char *zDir,int nDir)
{
	SyBlob sOut;
	if( PharWalkRefused(pCtx,pPhar,zDir,nDir) ){
		return 1;
	}
	if( nDir < 1 || PharIsDir(pPhar,zDir,nDir) ){
		return 0;
	}
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	PharUrl(pPhar,zDir,nDir,&sOut);
	PH7_VmThrowException(pCtx,"UnexpectedValueException",
		"RecursiveDirectoryIterator::__construct(%.*s): Failed to open directory: operation failed",
		(int)SyBlobLength(&sOut),(const char *)SyBlobData(&sOut));
	SyBlobRelease(&sOut);
	return 1;
}
static int PharConstructName(ph7_context *pCtx,ph7_class_instance *pThis,int nArg,
	ph7_value **apArg,int bData,const char *zPath,int nPath,const char *zDir,int nDir);
static int vm_builtin_Phar_construct(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	const char *zPath;
	int nPath = 0,bData;
	if( nArg < 1 || pThis == 0 ){
		return PH7_OK;
	}
	{
		ph7_class *pData = PH7_VmExtractClass(pCtx->pVm,"PharData",sizeof("PharData")-1,FALSE,0);
		bData = pData != 0 && pThis->pClass != 0 && PH7_VmInstanceOf(pThis->pClass,pData);
	}
	zPath = ph7_value_to_string(apArg[0],&nPath);
	/* The directory iterator's flags, php's default SKIP_DOTS|UNIX_PATHS: the
	 * second is what joins the walk's url and its entry with `/` on Windows. */
	PH7_NativeSetAttrInt(pCtx->pVm,pThis,"__f",
		nArg > 1 ? ph7_value_to_int64(apArg[1]) : (sxi64)(0x1000|0x2000));
	if( nPath >= (int)(sizeof("phar://")-1)
	 && SyStrnicmp(zPath,"phar://",sizeof("phar://")-1) == 0 ){
		const int nHead = (int)(sizeof("phar://")-1);
		char zFn[96];
		int nArc = PharCtorSplit(pCtx->pVm,&zPath[nHead],nPath - nHead,!bData,PharDiagFn(pCtx,zFn,sizeof(zFn))),rc;
		SyBlob sDir;
		if( nArc < 1 ){
			return PH7_VmThrowException(pCtx,"UnexpectedValueException",
				"Cannot create a phar archive from a URL like \"%.*s\". Phar objects can only be created from local files",
				nPath,zPath);
		}
		SyBlobInit(&sDir,&pCtx->pVm->sAllocator);
		PharNormalize(&zPath[nHead + nArc],nPath - nHead - nArc,&sDir);
		rc = PharConstructName(pCtx,pThis,nArg,apArg,bData,&zPath[nHead],nArc,
			(const char *)SyBlobData(&sDir),(int)SyBlobLength(&sDir));
		SyBlobRelease(&sDir);
		return rc;
	}
	{
		/* A plain name is split the same way (php's phar_split_fname runs on
		 * every name): an archive with more path after it is that archive, and
		 * the rest is the directory to walk -- `new Phar('/d/a.phar/sub')` is
		 * a.phar walked from sub/. With no archive in it, the whole name is. */
		char zFn[96];
		int nArc = PharCtorSplit(pCtx->pVm,zPath,nPath,!bData,PharDiagFn(pCtx,zFn,(int)sizeof(zFn)));
		if( nArc > 0 && nArc < nPath ){
			SyBlob sDir;
			int rc;
			SyBlobInit(&sDir,&pCtx->pVm->sAllocator);
			PharNormalize(&zPath[nArc],nPath - nArc,&sDir);
			rc = PharConstructName(pCtx,pThis,nArg,apArg,bData,zPath,nArc,
				(const char *)SyBlobData(&sDir),(int)SyBlobLength(&sDir));
			SyBlobRelease(&sDir);
			return rc;
		}
	}
	return PharConstructName(pCtx,pThis,nArg,apArg,bData,zPath,nPath,"",0);
}
static int PharConstructName(ph7_context *pCtx,ph7_class_instance *pThis,int nArg,
	ph7_value **apArg,int bData,const char *zPath,int nPath,const char *zDir,int nDir)
{
	phl_phar *pPhar,*pHead;
	const char *zName,*zErr;
	int nName,nArch,rcName,bFresh;
	int iExt = 0,nExt = 0,bForced = 0;
	phl_phar *pOpen;
	SyBlob sName;
	char zFn[96];
	const char *zDiag = PharDiagFn(pCtx,zFn,(int)sizeof(zFn));   /* the walk's warnings name the running method */
	/* A trailing `/` names the same archive (`a.tar/` is `a.tar`); every
	 * refusal still quotes the name as it was given. */
	nName = nPath;
	while( nName > 1 && zPath[nName-1] == '/' ){
		nName--;
	}
	nArch = nName;
	SyBlobInit(&sName,&pCtx->pVm->sAllocator);
	SyBlobAppend(&sName,zPath,(sxu32)nName);
#ifdef __WINNT__
	{
		/* php unixifies the name before it asks, as the registry spells it. */
		char *z = (char *)SyBlobData(&sName);
		int j;
		for( j = 0 ; j < nName ; ++j ){
			if( z[j] == '\\' ){
				z[j] = '/';
			}
		}
	}
#endif
	pOpen = PharFindByPath(pCtx->pVm,(const char *)SyBlobData(&sName),nName);
	SyBlobRelease(&sName);
	if( pOpen ){
		/* An archive already open under exactly this name answers the screen
		 * itself, by what its contents made it. */
		if( pOpen->bData != bData ){
			return PH7_VmThrowException(pCtx,"UnexpectedValueException",
				"Cannot create phar '%.*s', file extension (or combination) not recognised or the directory does not exist",
				nPath,zPath);
		}
	}else if( !PharNameDetect(pCtx->pVm,zPath,nName,!bData,0,&iExt,&nExt,zDiag)
	 && !PharNameDetect(pCtx->pVm,zPath,nName,!bData,1,&iExt,&nExt,zDiag) ){
		/* php screens the NAME before it looks at the file, for both
		 * classes: as an existing archive, then as a new one. A Phar needs a
		 * `.phar` in it; a PharData may have anything but. */
		return PH7_VmThrowException(pCtx,"UnexpectedValueException",
			"Cannot create phar '%.*s', file extension (or combination) not recognised or the directory does not exist",
			nPath,zPath);
	}else{
		bForced = PharExtNamesFormat(zPath,nPath,iExt,nExt);
	}
	/* The name the archive is known by from here on: what its urls are built
	 * on, what an already-open archive is found under, and what a refusal of
	 * the file's CONTENTS names. */
	SyBlobInit(&sName,&pCtx->pVm->sAllocator);
	rcName = PharCanonicalPath(pCtx->pVm,zPath,nName,&sName);
	if( rcName <= 0 ){
		SyBlobReset(&sName);
		SyBlobAppend(&sName,zPath,(sxu32)nName);
	}
	SyBlobNullAppend(&sName);
	zName = (const char *)SyBlobData(&sName);
	nName = (int)SyBlobLength(&sName);
	if( nArg > 2 && !ph7_value_is_null(apArg[2]) ){
		SyBlob sErr;
		int nAlias = 0;
		const char *zAlias = ph7_value_to_string(apArg[2],&nAlias);
		SyBlobInit(&sErr,&pCtx->pVm->sAllocator);
		if( PharAliasPreCheck(pCtx->pVm,zName,nName,zAlias,nAlias,&sErr) != 0 ){
			int rc = PH7_VmThrowException(pCtx,"UnexpectedValueException","%.*s",
				(int)SyBlobLength(&sErr),(const char *)SyBlobData(&sErr));
			SyBlobRelease(&sErr);
			SyBlobRelease(&sName);
			return rc;
		}
		SyBlobRelease(&sErr);
	}
	if( !PharPathIsFile(pCtx->pVm,zName) && PharFindByPath(pCtx->pVm,zName,nName) == 0 ){
		/*
		 * A name with no file behind it is a NEW archive, and php decides four
		 * things about it before creating one: whether the extension names a
		 * format at all, whether the directory it would be written into exists,
		 * whether an EXECUTABLE archive may be created (that is what
		 * `phar.readonly` guards -- a PharData is exempt, which is why an
		 * installer can build a .tar on a stock php), and which of the three
		 * formats the name asks for. Nothing is written until something is
		 * added: php's file does not appear at construction either.
		 */
		int iFmt = PharExtNamesFormat(zPath,nPath,iExt,nExt);
		if( iFmt == 0 ){
			/* Any other extension is php's own format, which a PharData is
			 * never: it is a tar, and Phar::ZIP asked of it makes a zip. */
			iFmt = bData ? PHAR_FORMAT_TAR : PHAR_FORMAT_PHAR;
		}
		if( bData && iFmt == PHAR_FORMAT_TAR && nArg > 3
		 && ph7_value_to_int64(apArg[3]) == PHAR_FORMAT_ZIP ){
			iFmt = PHAR_FORMAT_ZIP;
		}
		if( nExt == 0 || rcName < 0 ){
			SyBlobRelease(&sName);
			return PH7_VmThrowException(pCtx,"UnexpectedValueException",
				"Cannot create phar '%.*s', file extension (or combination) not recognised or the directory does not exist",
				nPath,zPath);
		}
		if( !bData && PharReadonly(pCtx->pVm) ){
			SyBlobRelease(&sName);
			return PH7_VmThrowException(pCtx,"UnexpectedValueException",
				"creating archive \"%.*s\" disabled by the php.ini setting phar.readonly",
				nPath,zPath);
		}
		pPhar = PharNewEmpty(pCtx->pVm,zName,nName,iFmt,bData);
		SyBlobRelease(&sName);
		if( pPhar == 0 ){
			return PH7_VmThrowException(pCtx,"UnexpectedValueException",
				"Cannot create phar '%.*s', file extension (or combination) not recognised or the directory does not exist",
				nPath,zPath);
		}
		if( PharWalkDirRefused(pCtx,pPhar,zDir,nDir) ){
			return PH7_OK;
		}
		PharAttach(pThis,pPhar);
		PharMarkWriteable(pThis->pVm,pPhar);
		PharSetInt(pThis,PHAR_SLOT_CUR,0);
		PharSetStr(pThis,PHAR_SLOT_DIR,zDir,nDir);
		PharTakeListing(pThis,pPhar);
		PharSyncWalk(pCtx->pVm,pThis,pPhar);
		pPhar->bNoAlias = bData;
		if( bData && nArg > 2 && !ph7_value_is_null(apArg[2]) ){
			int nAlias = 0;
			ph7_value_to_string(apArg[2],&nAlias);
			pPhar->bAliasSealed = nAlias > 0;
		}
		if( !bData && nArg > 2 && !ph7_value_is_null(apArg[2]) ){
			/* A new archive takes the alias it was created under, too. */
			int nAlias = 0;
			const char *zAlias = ph7_value_to_string(apArg[2],&nAlias);
			SyBlobAppend(&pPhar->sAlias,zAlias,(sxu32)nAlias);
		}
		return PH7_OK;
	}
	pHead = (phl_phar *)pCtx->pVm->pPhars;
	pPhar = PharOpenPath(pCtx->pVm,zName,nName,&zErr);
	/* Read just now, rather than found open: it went on the registry's head. */
	bFresh = pPhar != 0 && pPhar != pHead && pPhar == (phl_phar *)pCtx->pVm->pPhars;
	if( pPhar == 0 ){
		/* php's own two sentences: one for a file it cannot read at all, one for
		 * a file whose contents are not an archive. */
		int rc;
		if( zErr && SyStrncmp(zErr,"unable to open",sizeof("unable to open")-1) == 0 ){
			rc = PH7_VmThrowException(pCtx,"UnexpectedValueException",
				"Cannot open phar file \"%.*s\": %s",nPath,zPath,zErr);
		}else if( zErr && ((PharWholeSentence(zErr) && !PharSigSentence(zErr)) || PharAliasRefusal(zErr)) ){
			rc = PH7_VmThrowException(pCtx,"UnexpectedValueException","%s",zErr);
		}else if( zErr && PharSigSentence(zErr) ){
			/* php's third sentence, and the only one that names the archive
			 * FIRST: `phar "…" SHA512 signature could not be verified: …`. */
			rc = PH7_VmThrowException(pCtx,"UnexpectedValueException",
				"phar \"%.*s\" %s",nName,zName,zErr);
		}else{
			rc = PH7_VmThrowException(pCtx,"UnexpectedValueException",
				"internal corruption of phar \"%.*s\" (%s)",nName,zName,
				zErr ? zErr : "truncated entry");
		}
		SyBlobRelease(&sName);
		return rc;
	}
	SyBlobRelease(&sName);
	if( nArg > 2 && !ph7_value_is_null(apArg[2]) ){
		/* A plain phar this refuses was never opened: the next open reads it
		 * afresh, and is answered the same. */
		SyBlob sErr;
		int nAlias = 0;
		const char *zAlias = ph7_value_to_string(apArg[2],&nAlias);
		SyBlobInit(&sErr,&pCtx->pVm->sAllocator);
		if( PharTakeAlias(pPhar,bFresh,zAlias,nAlias,&sErr) != 0 ){
			int rc = PH7_VmThrowException(pCtx,"UnexpectedValueException","%.*s",
				(int)SyBlobLength(&sErr),(const char *)SyBlobData(&sErr));
			SyBlobRelease(&sErr);
			if( bFresh ){
				PharForget(pPhar);
			}
			return rc;
		}
		SyBlobRelease(&sErr);
	}
	if( bFresh && bForced ){
		/* A name whose extension says tar or zip opens the archive as the
		 * class asked, whatever it carries -- and only as that format: any
		 * other is refused by the route the name took, and stays open as the
		 * class's kind. */
		pPhar->bData = bData;
		if( pPhar->iFormat != bForced ){
			return PH7_VmThrowException(pCtx,"UnexpectedValueException",bForced == PHAR_FORMAT_TAR
				? "phar tar error: \"%.*s\" already exists as a regular phar and must be deleted from disk prior to creating as a tar-based phar"
				: "phar zip error: phar \"%.*s\" already exists as a regular phar and must be deleted from disk prior to creating as a zip-based phar",
				nArch,zPath);
		}
	}else{
		if( bData && !bFresh && pPhar->iFormat == PHAR_FORMAT_PHAR ){
			/* ...which a PharData then finds open, by its name. */
			return PH7_VmThrowException(pCtx,"UnexpectedValueException",
				"Cannot open '%.*s' as a PharData object. Use Phar::__construct() for executable archives",
				nArch,zPath);
		}
		if( !bData && !bFresh && PharReadonly(pCtx->pVm)
		 && (pPhar->iFormat == PHAR_FORMAT_TAR || pPhar->iFormat == PHAR_FORMAT_ZIP)
		 && PharFindName(pPhar,".phar/stub.php",sizeof(".phar/stub.php")-1) == 0 ){
			/* A tar or a zip opened before with no stub: php will not take
			 * it as a Phar again while the directive is on. */
			return PH7_VmThrowException(pCtx,"UnexpectedValueException",
				"'%.*s' is not a phar archive. Use PharData::__construct() for a standard zip or tar archive",
				nArch,zPath);
		}
		if( pPhar->bData != bData ){
			/* The archive stays open as what it is; only this object is
			 * refused. */
			return PH7_VmThrowException(pCtx,"UnexpectedValueException",bData
				? "PharData class can only be used for non-executable tar and zip archives"
				: "Phar class can only be used for executable tar and zip archives");
		}
	}
	if( PharWalkDirRefused(pCtx,pPhar,zDir,nDir) ){
		/* php's constructor hands the walk a url, and the walk opens it
		 * through the read door, which finds the archive open by now. */
		return PH7_OK;
	}
	PharAttach(pThis,pPhar);
	PharMarkWriteable(pThis->pVm,pPhar);
	PharSetInt(pThis,PHAR_SLOT_CUR,0);
	PharSetStr(pThis,PHAR_SLOT_DIR,zDir,nDir);
	PharTakeListing(pThis,pPhar);
	/* The SplFileInfo half is the walk, positioned on its first entry. */
	PharSyncWalk(pCtx->pVm,pThis,pPhar);
	return PH7_OK;
}
/* ---- the read verbs ---- */
static int vm_builtin_Phar_count(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar = PharThis(pCtx);
	SXUNUSED(nArg); SXUNUSED(apArg);
	ph7_result_int64(pCtx,pPhar ? (sxi64)pPhar->nEnt : 0);
	return PH7_OK;
}
/*
 * An archive nobody named answers its own path: php falls back to the file
 * name as the alias of every archive it opens or creates without one, and only
 * a PharData created in this run has no alias at all.
 */
static int vm_builtin_Phar_getAlias(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar = PharThis(pCtx);
	const SyBlob *pAlias;
	SXUNUSED(nArg); SXUNUSED(apArg);
	if( pPhar == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	pAlias = SyBlobLength(&pPhar->sAlias) > 0 ? &pPhar->sAlias : &pPhar->sPath;
	if( SyBlobLength(&pPhar->sAlias) < 1 && pPhar->bNoAlias ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	ph7_result_string(pCtx,(const char *)SyBlobData(pAlias),(int)SyBlobLength(pAlias));
	return PH7_OK;
}
static int vm_builtin_Phar_getPath(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar = PharThis(pCtx);
	SXUNUSED(nArg); SXUNUSED(apArg);
	if( pPhar == 0 ){
		return PH7_OK;
	}
	ph7_result_string(pCtx,(const char *)SyBlobData(&pPhar->sPath),
		(int)SyBlobLength(&pPhar->sPath));
	return PH7_OK;
}
static int vm_builtin_Phar_getVersion(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar = PharThis(pCtx);
	char zBuf[16];
	SXUNUSED(nArg); SXUNUSED(apArg);
	if( pPhar == 0 ){
		return PH7_OK;
	}
	if( pPhar->nApi == 0 ){
		/* A tar or zip read off disk carries no manifest version. */
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	SyBufferFormat(zBuf,sizeof(zBuf),"%d.%d.%d",
		(int)((pPhar->nApi >> 12) & 0xF),(int)((pPhar->nApi >> 8) & 0xF),
		(int)((pPhar->nApi >> 4) & 0xF));
	ph7_result_string(pCtx,zBuf,-1);
	return PH7_OK;
}
static int vm_builtin_Phar_getSignature(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar = PharThis(pCtx);
	ph7_value *pArray,*pVal;
	const char *zType;
	SyBlob sHex;
	sxu32 i;
	SXUNUSED(nArg); SXUNUSED(apArg);
	if( pPhar == 0 ){
		return PH7_OK;
	}
	if( pPhar->iSigType == 0 || SyBlobLength(&pPhar->sSig) < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	switch( pPhar->iSigType ){
	case PHAR_SIG_MD5:    zType = "MD5";     break;
	case PHAR_SIG_SHA1:   zType = "SHA-1";   break;
	case PHAR_SIG_SHA256: zType = "SHA-256"; break;
	case PHAR_SIG_SHA512: zType = "SHA-512"; break;
	case PHAR_SIG_OPENSSL:        zType = "OpenSSL";        break;
	case PHAR_SIG_OPENSSL_SHA256: zType = "OpenSSL_SHA256"; break;
	case PHAR_SIG_OPENSSL_SHA512: zType = "OpenSSL_SHA512"; break;
	default:              zType = "OpenSSL"; break;
	}
	pArray = ph7_context_new_array(pCtx);
	pVal = ph7_context_new_scalar(pCtx);
	if( pArray == 0 || pVal == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php prints the digest in UPPER-case hex. */
	SyBlobInit(&sHex,&pCtx->pVm->sAllocator);
	for( i = 0 ; i < SyBlobLength(&pPhar->sSig) ; ++i ){
		static const char zHex[] = "0123456789ABCDEF";
		unsigned char c = ((const unsigned char *)SyBlobData(&pPhar->sSig))[i];
		char zPair[2];
		zPair[0] = zHex[(c >> 4) & 0xF];
		zPair[1] = zHex[c & 0xF];
		SyBlobAppend(&sHex,zPair,2);
	}
	ph7_value_string(pVal,(const char *)SyBlobData(&sHex),(int)SyBlobLength(&sHex));
	ph7_array_add_strkey_elem(pArray,"hash",pVal);
	ph7_value_reset_string_cursor(pVal);
	ph7_value_string(pVal,zType,-1);
	ph7_array_add_strkey_elem(pArray,"hash_type",pVal);
	ph7_result_value(pCtx,pArray);
	ph7_context_release_value(pCtx,pVal);
	SyBlobRelease(&sHex);
	return PH7_OK;
}
static int vm_builtin_Phar_getStub(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar = PharThis(pCtx);
	SXUNUSED(nArg); SXUNUSED(apArg);
	if( pPhar == 0 ){
		return PH7_OK;
	}
	ph7_result_string(pCtx,(const char *)SyBlobData(&pPhar->sStub),
		(int)SyBlobLength(&pPhar->sStub));
	return PH7_OK;
}
/* php-serialized metadata, handed back as the VALUE it was. */
static void PharMetaResult(ph7_context *pCtx,SyBlob *pMeta)
{
	ph7_value sVal;
	int nRead = 0;
	if( SyBlobLength(pMeta) < 1 ){
		ph7_result_null(pCtx);
		return;
	}
	PH7_MemObjInit(pCtx->pVm,&sVal);
	if( PH7_VmUnserializeOne(pCtx,(const char *)SyBlobData(pMeta),
			(int)SyBlobLength(pMeta),&nRead,&sVal) != SXRET_OK ){
		PH7_MemObjRelease(&sVal);
		ph7_result_null(pCtx);
		return;
	}
	ph7_result_value(pCtx,&sVal);
	PH7_MemObjRelease(&sVal);
}
static int vm_builtin_Phar_getMetadata(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar = PharThis(pCtx);
	SXUNUSED(nArg); SXUNUSED(apArg);
	if( pPhar ){
		PharMetaResult(pCtx,&pPhar->sMeta);
	}
	return PH7_OK;
}
static int vm_builtin_Phar_hasMetadata(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar = PharThis(pCtx);
	SXUNUSED(nArg); SXUNUSED(apArg);
	ph7_result_bool(pCtx,pPhar && SyBlobLength(&pPhar->sMeta) > 0);
	return PH7_OK;
}
static int vm_builtin_Phar_isFileFormat(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar = PharThis(pCtx);
	sxi64 iFmt = nArg > 0 ? ph7_value_to_int64(apArg[0]) : -1;
	if( pPhar == 0 ){
		return PH7_OK;
	}
	if( iFmt != 1 && iFmt != 2 && iFmt != 3 ){
		ph7_result_bool(pCtx,0);
		return PH7_VmThrowException(pCtx,"UnexpectedValueException","Unknown file format specified");
	}
	ph7_result_bool(pCtx,(int)iFmt == pPhar->iFormat);
	return PH7_OK;
}
static int vm_builtin_Phar_isCompressed(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar = PharThis(pCtx);
	SXUNUSED(nArg); SXUNUSED(apArg);
	/* A whole-archive compression: the file is gzip as a whole (Phar::GZ). */
	if( pPhar && pPhar->bWholeGz ){
		ph7_result_int(pCtx,0x00001000);
		return PH7_OK;
	}
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}
static int vm_builtin_Phar_isWritable(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar = PharThis(pCtx);
	SXUNUSED(nArg); SXUNUSED(apArg);
	ph7_result_bool(pCtx,pPhar != 0 && (pPhar->bData || !PharReadonly(pCtx->pVm)));
	return PH7_OK;
}
static int vm_builtin_Phar_false(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}
static int vm_builtin_Phar_void(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	ph7_result_null(pCtx);
	return PH7_OK;
}
static int vm_builtin_Phar_true(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/* ---- ArrayAccess ---- */
static int vm_builtin_Phar_offsetExists(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar = PharThis(pCtx);
	const char *zName;
	int nName = 0;
	if( pPhar == 0 || nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zName = ph7_value_to_string(apArg[0],&nName);
	/* php asks its manifest and its implied-directory table with the name
	 * exactly as given; the magic `.phar` rows are never there to a caller. */
	if( PharFindName(pPhar,zName,nName) ){
		ph7_result_bool(pCtx,!PharIsMagicName(zName,nName));
	}else{
		ph7_result_bool(pCtx,PharIsImpliedDir(pPhar,zName,nName));
	}
	return PH7_OK;
}
static int PharFileInfoInit(ph7_context *pCtx,ph7_class_instance *pThis,const char *zUrl,int nUrl);
static int vm_builtin_Phar_offsetGet(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	phl_phar *pPhar = PharThis(pCtx);
	ph7_class *pClass;
	ph7_class_instance *pInfo;
	const char *zName,*zPath,*zErr,*zArc;
	int nName = 0,nPath,nArc,bSlash,bFound,rc;
	SyBlob sUrl;
	if( pPhar == 0 || nArg < 1 ){
		return PH7_OK;
	}
	zName = ph7_value_to_string(apArg[0],&nName);
	/* php's lookup: the name as given, checked but not normalized, a trailing
	 * `/` asking for a directory, and a directory the names imply counting. */
	zPath = zName;
	nPath = nName;
	bSlash = nPath > 0 && zPath[nPath-1] == '/';
	zErr = PharPathCheck(&zPath,&nPath);
	if( zErr ){
		return PH7_VmThrowException(pCtx,"BadMethodCallException",
			"Entry %.*s does not exist, phar error: invalid path \"%.*s\" contains %s",
			nName,zName,nName,zName,zErr);
	}
	bFound = 0;
	if( !bSlash || nPath > 1 ){
		if( bSlash ){
			nPath--;
		}
		bFound = PharFindName(pPhar,zPath,nPath) != 0 || PharIsImpliedDir(pPhar,zPath,nPath);
	}
	if( !bFound ){
		return PH7_VmThrowException(pCtx,"BadMethodCallException",
			"Entry %.*s does not exist",nName,zName);
	}
	zArc = (const char *)SyBlobData(&pPhar->sPath);
	nArc = (int)SyBlobLength(&pPhar->sPath);
	if( nName == (int)sizeof(".phar/stub.php")-1 && SyMemcmp(zName,".phar/stub.php",(sxu32)nName) == 0 ){
		return PH7_VmThrowException(pCtx,"BadMethodCallException",
			"Cannot get stub \".phar/stub.php\" directly in phar \"%.*s\", use getStub",nArc,zArc);
	}
	if( nName == (int)sizeof(".phar/alias.txt")-1 && SyMemcmp(zName,".phar/alias.txt",(sxu32)nName) == 0 ){
		return PH7_VmThrowException(pCtx,"BadMethodCallException",
			"Cannot get alias \".phar/alias.txt\" directly in phar \"%.*s\", use getAlias",nArc,zArc);
	}
	if( PharIsMagicName(zName,nName) ){
		return PH7_VmThrowException(pCtx,"BadMethodCallException",
			"Cannot directly get any files or directories in magic \".phar\" directory");
	}
	pClass = PH7_VmExtractClass(pVm,"PharFileInfo",sizeof("PharFileInfo")-1,FALSE,0);
	pInfo = pClass ? PH7_NewClassInstance(pVm,pClass) : 0;
	if( pInfo == 0 ){
		return PH7_OK;
	}
	SyBlobInit(&sUrl,&pVm->sAllocator);
	SyBlobAppend(&sUrl,"phar://",sizeof("phar://")-1);
	SyBlobAppend(&sUrl,zArc,(sxu32)nArc);
	SyBlobAppend(&sUrl,"/",1);
	SyBlobAppend(&sUrl,zName,(sxu32)nName);
	rc = PharFileInfoInit(pCtx,pInfo,(const char *)SyBlobData(&sUrl),(int)SyBlobLength(&sUrl));
	SyBlobRelease(&sUrl);
	if( rc != PH7_OK || PharOfInstance(pInfo) == 0 ){
		PH7_ClassInstanceUnref(pInfo);
		return rc;
	}
	PH7_NativeResultObject(pCtx,pInfo);
	return PH7_OK;
}
static int vm_builtin_Phar_offsetSet(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar;
	phl_phar_ent *pEnt;
	const char *zName,*zData;
	int nName = 0,nData = 0;
	if( PharRefuseWrite(pCtx,PHAR_RO_SETTING) ){
		return PH7_OK;
	}
	pPhar = PharThis(pCtx);
	if( pPhar == 0 || nArg < 2 ){
		return PH7_OK;
	}
	zName = ph7_value_to_string(apArg[0],&nName);
	/* The magic directory is the archive's own: php points at the method that
	 * writes each of its two named members, and refuses the rest outright. */
	if( nName == (int)sizeof(".phar/stub.php")-1 && SyMemcmp(zName,".phar/stub.php",(sxu32)nName) == 0 ){
		return PH7_VmThrowException(pCtx,"BadMethodCallException",
			"Cannot set stub \".phar/stub.php\" directly in phar \"%.*s\", use setStub",
			(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath));
	}
	if( nName == (int)sizeof(".phar/alias.txt")-1 && SyMemcmp(zName,".phar/alias.txt",(sxu32)nName) == 0 ){
		return PH7_VmThrowException(pCtx,"BadMethodCallException",
			"Cannot set alias \".phar/alias.txt\" directly in phar \"%.*s\", use setAlias",
			(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath));
	}
	if( PharIsMagicName(zName,nName) ){
		return PH7_VmThrowException(pCtx,"BadMethodCallException",
			"Cannot set any files or directories in magic \".phar\" directory");
	}
	zData = ph7_value_to_string(apArg[1],&nData);
	pEnt = PharFindEnt(pPhar,zName,nName);
	if( pEnt == 0 ){
		pEnt = PharNewEnt(pPhar,zName,nName);
		if( pEnt == 0 ){
			return PH7_OK;
		}
		pEnt->nFlags = 0666;
	}
	/* php opens the entry truncated, which gives it the default file bits
	 * (and drops any compression), and content given as a string has no
	 * file to take bits from: the umask comes off those. */
	pEnt->nFlags = 0666 & ~PharUmask(pCtx->pVm);
	SyBlobReset(&pEnt->sLink);   /* written to: a file of its own now */
	pEnt->cTarType = 0;
	SyBlobReset(&pEnt->sData);
	SyBlobAppend(&pEnt->sData,zData,(sxu32)nData);
	pEnt->bLoaded = 1;
	pEnt->bDir = 0;
	pEnt->nSize = (sxu32)nData;
	pEnt->iTime = (sxi64)time(0);
	PharCommit(pPhar);
	return PH7_OK;
}
static int vm_builtin_Phar_offsetUnset(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar;
	phl_phar_ent *pEnt,*pPrev = 0;
	const char *zName;
	int nName = 0;
	if( PharRefuseWrite(pCtx,PHAR_RO_SETTING) ){
		return PH7_OK;
	}
	pPhar = PharThis(pCtx);
	if( pPhar == 0 || nArg < 1 ){
		return PH7_OK;
	}
	zName = ph7_value_to_string(apArg[0],&nName);
	for( pEnt = pPhar->pFirst ; pEnt ; pPrev = pEnt, pEnt = pEnt->pNext ){
		if( (int)SyBlobLength(&pEnt->sName) == nName
		 && SyMemcmp(SyBlobData(&pEnt->sName),zName,(sxu32)nName) == 0 ){
			if( pPrev ){
				pPrev->pNext = pEnt->pNext;
			}else{
				pPhar->pFirst = pEnt->pNext;
			}
			if( pPhar->pLast == pEnt ){
				pPhar->pLast = pPrev;
			}
			pPhar->nEnt--;
			PharEntFree(pPhar->pVm,pEnt);
			PharCommit(pPhar);
			break;
		}
	}
	return PH7_OK;
}
/* ---- the iterator half ---- */
static int vm_builtin_Phar_rewind(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	SXUNUSED(nArg); SXUNUSED(apArg);
	if( pThis ){
		PharSetInt(pThis,PHAR_SLOT_CUR,0);
		if( PharOfInstance(pThis) ){
			PharSyncWalk(pCtx->pVm,pThis,PharOfInstance(pThis));
		}
	}
	ph7_result_null(pCtx);
	return PH7_OK;
}
static int vm_builtin_Phar_valid(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	phl_phar *pPhar = PharOfInstance(pThis);
	SyBlob sName;
	int bOk = 0;
	SXUNUSED(nArg); SXUNUSED(apArg);
	if( pPhar ){
		SyBlobInit(&sName,&pCtx->pVm->sAllocator);
		bOk = PharCursorChild(pThis,pPhar,&sName,0);
		SyBlobRelease(&sName);
	}
	ph7_result_bool(pCtx,bOk);
	return PH7_OK;
}
static int vm_builtin_Phar_next(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	SXUNUSED(nArg); SXUNUSED(apArg);
	if( pThis ){
		PharSetInt(pThis,PHAR_SLOT_CUR,PH7_NativeAttrInt(pThis,PHAR_SLOT_CUR) + 1);
		if( PharOfInstance(pThis) ){
			PharSyncWalk(pCtx->pVm,pThis,PharOfInstance(pThis));
		}
	}
	ph7_result_null(pCtx);
	return PH7_OK;
}
/*
 * The directory iterator's key and current modes, which the archive inherits
 * with its flags. php compares each against its MASK, so any CURRENT mode that
 * is neither of the two named ones answers the iterator itself.
 */
#define PHAR_CURRENT_MODE_MASK   0x00F0
#define PHAR_CURRENT_AS_FILEINFO 0x0000
#define PHAR_CURRENT_AS_PATHNAME 0x0020
#define PHAR_KEY_MODE_MASK       0x0F00
#define PHAR_KEY_AS_FILENAME     0x0100
/*
 * The entry the cursor is on and its whole `phar://` url, which is php's
 * file_name. Past the end php joins the directory's url and an EMPTY entry
 * name, so the url still names the directory, slash-terminated, and the
 * entry is "". Answers whether the cursor is on an entry.
 */
static int PharCursorUrl(ph7_class_instance *pThis,phl_phar *pPhar,SyBlob *pName,
	int *pbDir,SyBlob *pUrl)
{
	int bOn = PharCursorChild(pThis,pPhar,pName,pbDir);
	if( !bOn ){
		PharCursorDir(pThis,pName);
		if( SyBlobLength(pName) > 0 ){
			SyBlobAppend(pName,"/",1);
		}
	}
	PharUrl(pPhar,(const char *)SyBlobData(pName),(int)SyBlobLength(pName),pUrl);
	if( !bOn ){
		SyBlobReset(pName);
	}
	return bOn;
}
static int vm_builtin_Phar_key(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	phl_phar *pPhar = PharOfInstance(pThis);
	SyBlob sUrl,sName;
	SXUNUSED(nArg); SXUNUSED(apArg);
	if( pPhar == 0 ){
		return PH7_OK;
	}
	SyBlobInit(&sName,&pCtx->pVm->sAllocator);
	SyBlobInit(&sUrl,&pCtx->pVm->sAllocator);
	PharCursorUrl(pThis,pPhar,&sName,0,&sUrl);
	if( (PH7_NativeAttrInt(pThis,"__f") & PHAR_KEY_MODE_MASK) == PHAR_KEY_AS_FILENAME ){
		/* The entry's own name, the last component of it. */
		const char *z = (const char *)SyBlobData(&sName);
		int n = (int)SyBlobLength(&sName),i;
		for( i = n ; i > 0 && z[i-1] != '/' ; --i ){
		}
		ph7_result_string(pCtx,&z[i],n - i);
	}else{
		ph7_result_string(pCtx,(const char *)SyBlobData(&sUrl),(int)SyBlobLength(&sUrl));
	}
	SyBlobRelease(&sUrl);
	SyBlobRelease(&sName);
	return PH7_OK;
}
/*
 * A PharFileInfo for the child the cursor is on. A DIRECTORY child gets one
 * too -- php answers `isDir()` from it -- even when the manifest has no entry
 * of that name, which is the ordinary case for `src` in an archive that only
 * lists files under it.
 */
static ph7_class_instance * PharChildInfo(ph7_context *pCtx,phl_phar *pPhar,
	const char *zName,int nName,int bDir)
{
	phl_phar_ent *pEnt = PharFindEnt(pPhar,zName,nName);
	if( pEnt ){
		return PharNewFileInfo(pCtx,pPhar,pEnt);
	}
	if( bDir ){
		/* A directory the names IMPLY. Its info object carries the name and the
		 * archive, and every question about it is answered from those. */
		ph7_vm *pVm = pCtx->pVm;
		ph7_class *pClass = PH7_VmExtractClass(pVm,"PharFileInfo",sizeof("PharFileInfo")-1,FALSE,0);
		ph7_class_instance *pThis = pClass ? PH7_NewClassInstance(pVm,pClass) : 0;
		SyBlob sUrl;
		if( pThis == 0 ){
			return 0;
		}
		SyBlobInit(&sUrl,&pVm->sAllocator);
		PharUrl(pPhar,zName,nName,&sUrl);
		PharSetSplPath(pVm,pThis,(const char *)SyBlobData(&sUrl),(int)SyBlobLength(&sUrl));
		PharSetStr(pThis,PHAR_SLOT_ENT,zName,nName);
		PharSetStr(pThis,PHAR_SLOT_PHAR,(const char *)SyBlobData(&pPhar->sPath),
			(int)SyBlobLength(&pPhar->sPath));
		PharAttachAs(pThis,pPhar,0);
		SyBlobRelease(&sUrl);
		return pThis;
	}
	return 0;
}
static int vm_builtin_Phar_current(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	phl_phar *pPhar = PharOfInstance(pThis);
	ph7_class_instance *pInfo;
	SyBlob sName,sUrl;
	int bDir = 0,bOn;
	sxi64 iMode;
	SXUNUSED(nArg); SXUNUSED(apArg);
	if( pPhar == 0 ){
		return PH7_OK;
	}
	iMode = PH7_NativeAttrInt(pThis,"__f") & PHAR_CURRENT_MODE_MASK;
	if( iMode != PHAR_CURRENT_AS_FILEINFO && iMode != PHAR_CURRENT_AS_PATHNAME ){
		/* CURRENT_AS_SELF, and every mode php has no name for. The result
		 * takes its own reference; the iterator's stays with its holder. */
		ph7_value sSelf;
		PH7_MemObjInit(pCtx->pVm,&sSelf);
		sSelf.x.pOther = pThis;
		MemObjSetType(&sSelf,MEMOBJ_OBJ);
		ph7_result_value(pCtx,&sSelf);
		return PH7_OK;
	}
	SyBlobInit(&sName,&pCtx->pVm->sAllocator);
	SyBlobInit(&sUrl,&pCtx->pVm->sAllocator);
	bOn = PharCursorUrl(pThis,pPhar,&sName,&bDir,&sUrl);
	if( iMode == PHAR_CURRENT_AS_PATHNAME ){
		ph7_result_string(pCtx,(const char *)SyBlobData(&sUrl),(int)SyBlobLength(&sUrl));
		SyBlobRelease(&sUrl);
		SyBlobRelease(&sName);
		return PH7_OK;
	}
	SyBlobRelease(&sUrl);
	if( !bOn ){
		/* php opens the info object on the directory's url joined with an
		 * empty name, and there is no entry there to describe. */
		SyBlobRelease(&sName);
		return PH7_VmThrowException(pCtx,"RuntimeException","Could not open file");
	}
	pInfo = PharChildInfo(pCtx,pPhar,(const char *)SyBlobData(&sName),
		(int)SyBlobLength(&sName),bDir);
	if( pInfo == 0 ){
		/* A listed name the archive has lost since: php's info object is
		 * constructed on it and refuses, naming the entry from the root. */
		int rc = PH7_VmThrowException(pCtx,"RuntimeException",
			"Cannot access phar file entry '/%.*s' in archive '%.*s'",
			(int)SyBlobLength(&sName),(const char *)SyBlobData(&sName),
			(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath));
		SyBlobRelease(&sName);
		return rc;
	}
	SyBlobRelease(&sName);
	PH7_NativeResultObject(pCtx,pInfo);
	return PH7_OK;
}
/* The RECURSIVE half: a directory child has children. */
static int vm_builtin_Phar_hasChildren(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	phl_phar *pPhar = PharOfInstance(pThis);
	SyBlob sName;
	int bDir = 0;
	SXUNUSED(nArg); SXUNUSED(apArg);
	if( pPhar ){
		SyBlobInit(&sName,&pCtx->pVm->sAllocator);
		if( !PharCursorChild(pThis,pPhar,&sName,&bDir) ){
			bDir = 0;
		}
		SyBlobRelease(&sName);
	}
	ph7_result_bool(pCtx,bDir);
	return PH7_OK;
}
/*
 * php's getChildren() is `new static(<the entry's url>, <these flags>)` -- the
 * constructor RUN, a subclass's own included -- and only then is the child's
 * sub path set. It never asks whether the entry is a directory: a file's url
 * is the constructor's refusal, and past the end the walk's own directory
 * joined with an empty name opens that directory over again.
 */
static int vm_builtin_Phar_getChildren(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	phl_phar *pPhar = PharOfInstance(pThis);
	ph7_vm *pVm = pCtx->pVm;
	ph7_class_instance *pKid;
	ph7_class_method *pCons;
	ph7_value sUrl,sFlags,sKid,*apCtor[2],*pSub;
	SyBlob sName,sPath;
	const char *z;
	int n,i;
	sxi32 rc;
	SXUNUSED(nArg); SXUNUSED(apArg);
	if( pPhar == 0 || pThis->pClass == 0 ){
		return PH7_OK;
	}
	SyBlobInit(&sName,&pVm->sAllocator);
	SyBlobInit(&sPath,&pVm->sAllocator);
	if( !PharCursorChild(pThis,pPhar,&sName,0) ){
		PharCursorDir(pThis,&sName);
		if( SyBlobLength(&sName) > 0 ){
			SyBlobAppend(&sName,"/",1);
		}
	}
	PharUrl(pPhar,(const char *)SyBlobData(&sName),(int)SyBlobLength(&sName),&sPath);
	/* The entry's own name, "" past the end. */
	z = (const char *)SyBlobData(&sName);
	n = (int)SyBlobLength(&sName);
	for( i = n ; i > 0 && z[i-1] != '/' ; --i ){
	}
	pKid = PH7_NewClassInstance(pVm,pThis->pClass);
	if( pKid == 0 ){
		SyBlobRelease(&sPath);
		SyBlobRelease(&sName);
		return PH7_OK;
	}
	/* The value takes the instance's one reference. */
	PH7_MemObjInit(pVm,&sKid);
	sKid.x.pOther = pKid;
	MemObjSetType(&sKid,MEMOBJ_OBJ);
	PH7_MemObjInit(pVm,&sUrl);
	ph7_value_string(&sUrl,(const char *)SyBlobData(&sPath),(int)SyBlobLength(&sPath));
	PH7_MemObjInitFromInt(pVm,&sFlags,PH7_NativeAttrInt(pThis,"__f"));
	apCtor[0] = &sUrl;
	apCtor[1] = &sFlags;
	rc = SXRET_OK;
	pCons = PH7_ClassExtractMethod(pThis->pClass,"__construct",sizeof("__construct")-1);
	if( pCons ){
		rc = PH7_VmCallClassMethod(pVm,pKid,pCons,0,2,apCtor);
	}
	PH7_MemObjRelease(&sUrl);
	PH7_MemObjRelease(&sFlags);
	if( rc == SXRET_OK ){
		/* The parent's sub path, a `/` and the entry; the entry alone at the top. */
		SyBlobReset(&sPath);
		pSub = PH7_NativeAttr(pThis,PHAR_SLOT_SUB);
		if( pSub && (pSub->iFlags & MEMOBJ_STRING) && SyBlobLength(&pSub->sBlob) > 0 ){
			SyBlobAppend(&sPath,SyBlobData(&pSub->sBlob),SyBlobLength(&pSub->sBlob));
			SyBlobAppend(&sPath,"/",1);
		}
		SyBlobAppend(&sPath,&z[i],(sxu32)(n - i));
		PharSetStr(pKid,PHAR_SLOT_SUB,(const char *)SyBlobData(&sPath),(int)SyBlobLength(&sPath));
		ph7_result_value(pCtx,&sKid);
	}
	PH7_MemObjRelease(&sKid);
	SyBlobRelease(&sPath);
	SyBlobRelease(&sName);
	return rc == PH7_EXCEPTION || rc == PH7_ABORT ? rc : PH7_OK;
}
/*
 * `getFilename()` on a Phar is the ITERATOR's name, not the archive's, and
 * `getPathname()` is the current entry's whole `phar://` url at every depth --
 * the directory php opened the walk on, joined with the entry -- and nothing
 * once the walk has run out. Both are what a program printing `$phar` sees.
 */
static int vm_builtin_Phar_getFilename(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	phl_phar *pPhar = PharOfInstance(pThis);
	SyBlob sName;
	const char *z;
	int n,i;
	SXUNUSED(nArg); SXUNUSED(apArg);
	if( pPhar == 0 ){
		return PH7_OK;
	}
	SyBlobInit(&sName,&pCtx->pVm->sAllocator);
	if( !PharCursorChild(pThis,pPhar,&sName,0) ){
		SyBlobRelease(&sName);
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	z = (const char *)SyBlobData(&sName);
	n = (int)SyBlobLength(&sName);
	for( i = n ; i > 0 ; --i ){
		if( z[i-1] == '/' ){
			break;
		}
	}
	ph7_result_string(pCtx,&z[i],n - i);
	SyBlobRelease(&sName);
	return PH7_OK;
}
static int vm_builtin_Phar_getPathname(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	phl_phar *pPhar = PharOfInstance(pThis);
	SyBlob sName,sOut;
	SXUNUSED(nArg); SXUNUSED(apArg);
	if( pPhar == 0 ){
		return PH7_OK;
	}
	SyBlobInit(&sName,&pCtx->pVm->sAllocator);
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	if( PharCursorChild(pThis,pPhar,&sName,0) ){
		PharUrl(pPhar,(const char *)SyBlobData(&sName),(int)SyBlobLength(&sName),&sOut);
	}
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sName);
	SyBlobRelease(&sOut);
	return PH7_OK;
}
/*
 * php's sub path is what getChildren() set on a child walk -- the parent's sub
 * path, a `/` and the entry it descended into -- and the sub pathname joins it
 * with the current entry's name. A walk the constructor opened has none, so
 * its sub pathname is the bare entry name even when the walk started in a
 * subdirectory; past the end the entry is empty (`e/`, and nothing at the top).
 */
static void PharSubPath(ph7_class_instance *pThis,SyBlob *pOut,int *pbSet)
{
	ph7_value *pSub = PH7_NativeAttr(pThis,PHAR_SLOT_SUB);
	*pbSet = pSub != 0 && (pSub->iFlags & MEMOBJ_STRING) != 0;
	if( *pbSet ){
		SyBlobAppend(pOut,SyBlobData(&pSub->sBlob),SyBlobLength(&pSub->sBlob));
	}
}
static int vm_builtin_Phar_getSubPath(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	phl_phar *pPhar = PharOfInstance(pThis);
	SyBlob sSub;
	int bSet;
	SXUNUSED(nArg); SXUNUSED(apArg);
	if( pPhar == 0 ){
		return PH7_OK;
	}
	SyBlobInit(&sSub,&pCtx->pVm->sAllocator);
	PharSubPath(pThis,&sSub,&bSet);
	ph7_result_string(pCtx,(const char *)SyBlobData(&sSub),(int)SyBlobLength(&sSub));
	SyBlobRelease(&sSub);
	return PH7_OK;
}
static int vm_builtin_Phar_getSubPathname(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	phl_phar *pPhar = PharOfInstance(pThis);
	SyBlob sName,sOut;
	const char *z;
	int n,i,bSet;
	SXUNUSED(nArg); SXUNUSED(apArg);
	if( pPhar == 0 ){
		return PH7_OK;
	}
	SyBlobInit(&sName,&pCtx->pVm->sAllocator);
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	PharCursorChild(pThis,pPhar,&sName,0);
	z = (const char *)SyBlobData(&sName);
	n = (int)SyBlobLength(&sName);
	for( i = n ; i > 0 && z[i-1] != '/' ; --i ){
	}
	PharSubPath(pThis,&sOut,&bSet);
	if( bSet ){
		SyBlobAppend(&sOut,"/",1);
	}
	SyBlobAppend(&sOut,&z[i],(sxu32)(n - i));
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
	SyBlobRelease(&sName);
	return PH7_OK;
}
/* ---- extraction ---- */
/* php_stream_mkdir(..., PHP_STREAM_MKDIR_RECURSIVE): every missing directory on
 * the way, answering whether the last one is a directory now. */
static int PharMkdirAll(ph7_context *pCtx,const ph7_vfs *pVfs,char *zPath,sxu32 nPath,int iMode)
{
	sxu32 i;
	if( pVfs == 0 || pVfs->xMkdir == 0 ){
		return 0;
	}
	if( SyBlobLength(&pCtx->pVm->sOpenBasedir) > 0 ){
		/* the plain wrapper judges a recursive mkdir by the EXPANDED path */
		SyBlob sExp;
		int bNo;
		PH7_VfsExpandPath(pCtx,zPath,(int)nPath,&sExp);
		bNo = PH7_VfsBasedirRefused(pCtx,(const char *)SyBlobData(&sExp));
		SyBlobRelease(&sExp);
		if( bNo ){
			return 0;
		}
	}
	for( i = 1 ; i < nPath ; ++i ){
		if( zPath[i] == '/' ){
			zPath[i] = 0;
			pVfs->xMkdir(zPath,iMode,FALSE);
			zPath[i] = '/';
		}
	}
	return pVfs->xMkdir(zPath,iMode,FALSE) == PH7_OK
		|| (pVfs->xIsdir && pVfs->xIsdir(zPath) == PH7_OK);
}
/* php_stream_stat_path() on a plain path: open_basedir speaks first. */
static int PharPathExists(ph7_context *pCtx,const ph7_vfs *pVfs,const char *zPath)
{
	if( PH7_VfsBasedirRefused(pCtx,zPath) ){
		return 0;
	}
	return pVfs && pVfs->xFileExists && pVfs->xFileExists(zPath) == PH7_OK;
}
/*
 * php's phar_extract_file(): write one entry under zDir, or say in pErr why
 * not. Answers 0 or -1. The entry's name is first resolved as a path under
 * the destination (`.` and `..` folded, never above it); then php refuses an
 * existing target unless asked to overwrite, makes the directories BELOW the
 * last slash -- an explicit directory entry makes no more than those, so its own
 * last component is never created -- and writes the bytes with the entry's
 * permission bits.
 */
static int PharExtractOne(ph7_context *pCtx,phl_phar *pPhar,phl_phar_ent *pEnt,
	const char *zDir,int nDir,int bOverwrite,SyBlob *pErr)
{
	ph7_vm *pVm = pCtx->pVm;
	const ph7_vfs *pVfs = pVm->pEngine ? pVm->pEngine->pVfs : 0;
	const char *zName = (const char *)SyBlobData(&pEnt->sName);
	int nName = (int)SyBlobLength(&pEnt->sName);
	const ph7_io_stream *pStream;
	SyBlob sPath;
	char *zPath;
	sxu32 nPath,nCut,nSlash = 0;
	void *pHandle;
	char zFn[64];
	int i,rc = 0;
	SyBlobInit(&sPath,&pVm->sAllocator);
	zPath = (char *)SyMemBackendAlloc(&pVm->sAllocator,(sxu32)(nDir + nName + 2));
	if( zPath == 0 ){
		SyBlobFormat(pErr,"Cannot extract \"%.*s\", internal error",nName,zName);
		return -1;
	}
	SyMemcpy(zDir,zPath,(sxu32)nDir);
	nPath = (sxu32)nDir;
	/* virtual_file_ex(CWD_EXPAND) over "/" + the name */
	i = 0;
	while( i < nName ){
		int j = i;
		while( j < nName && zName[j] != '/' ){
			j++;
		}
		if( j - i == 2 && zName[i] == '.' && zName[i+1] == '.' ){
			while( nPath > (sxu32)nDir && zPath[nPath-1] != '/' ){
				nPath--;
			}
			if( nPath > (sxu32)nDir ){
				nPath--;
			}
		}else if( j > i && !(j - i == 1 && zName[i] == '.') ){
			zPath[nPath++] = '/';
			SyMemcpy(&zName[i],&zPath[nPath],(sxu32)(j - i));
			nPath += (sxu32)(j - i);
		}
		i = j + 1;
	}
	SyBlobAppend(&sPath,zPath,nPath);
	SyMemBackendFree(&pVm->sAllocator,zPath);
	if( nPath <= (sxu32)nDir ){
		SyBlobFormat(pErr,"Cannot extract \"%.*s\", internal error",nName,zName);
		SyBlobRelease(&sPath);
		return -1;
	}
	SyBlobNullAppend(&sPath);
	zPath = (char *)SyBlobData(&sPath);
	if( nPath >= PHL_DIR_RECORD - 1 ){
		if( nName > 50 ){
			SyBlobFormat(pErr,"Cannot extract \"%.50s...\" to \"%.50s...\", extracted filename is too long for filesystem",zName,zPath);
		}else{
			SyBlobFormat(pErr,"Cannot extract \"%.*s\" to \"%.50s...\", extracted filename is too long for filesystem",nName,zName,zPath);
		}
		SyBlobRelease(&sPath);
		return -1;
	}
	if( PH7_VfsBasedirRefused(pCtx,zPath) ){
		SyBlobFormat(pErr,"Cannot extract \"%.*s\" to \"%s\", openbasedir/safe mode restrictions in effect",nName,zName,zPath);
		SyBlobRelease(&sPath);
		return -1;
	}
	if( !bOverwrite && PharPathExists(pCtx,pVfs,zPath) ){
		SyBlobFormat(pErr,"Cannot extract \"%.*s\" to \"%s\", path already exists",nName,zName,zPath);
		SyBlobRelease(&sPath);
		return -1;
	}
	/* the dirname */
	for( nCut = nPath ; nCut > (sxu32)nDir ; nCut-- ){
		if( zPath[nCut-1] == '/' ){
			nSlash = nCut - 1;
			break;
		}
	}
	nCut = nSlash > (sxu32)nDir ? nSlash : (sxu32)nDir;
	zPath[nCut] = 0;
	if( !PharPathExists(pCtx,pVfs,zPath)
	 && !PharMkdirAll(pCtx,pVfs,zPath,nCut,pEnt->bDir ? (int)(pEnt->nFlags & 0777) : 0777) ){
		SyBlobFormat(pErr,"Cannot extract \"%.*s\", could not create directory \"%s\"",nName,zName,zPath);
		SyBlobRelease(&sPath);
		return -1;
	}
	zPath[nCut] = '/';
	if( pEnt->bDir ){
		SyBlobRelease(&sPath);
		return 0;
	}
	pStream = PH7_VmGetStreamDevice(pVm,(const char **)&zPath,(int)nPath);
	pHandle = pStream ? PH7_StreamOpenHandle(pVm,pStream,zPath,
		PH7_IO_OPEN_WRONLY|PH7_IO_OPEN_CREATE|PH7_IO_OPEN_TRUNC,FALSE,0,FALSE,0,
		PH7_CtxDiagFuncName(pCtx,zFn,(int)sizeof(zFn))) : 0;
	if( pHandle == 0 ){
		/* php_stream_open_wrapper(REPORT_ERRORS) speaks first */
		PH7_VmThrowWarningFmt(pVm,"%z(%s): Failed to open stream: %s",
			&pCtx->pFunc->sName,zPath,PH7_VfsOpenStrerror(errno));
		SyBlobFormat(pErr,"Cannot extract \"%.*s\", could not open for writing \"%s\"",nName,zName,zPath);
		SyBlobRelease(&sPath);
		return -1;
	}
	if( PharEntLoad(pPhar,pEnt) != 0 ){
		SyBlobFormat(pErr,"Cannot extract \"%.*s\" to \"%s\", unable to open internal file pointer",nName,zName,zPath);
		rc = -1;
	}else if( pStream->xWrite && SyBlobLength(&pEnt->sData) > 0
	 && pStream->xWrite(pHandle,SyBlobData(&pEnt->sData),(ph7_int64)SyBlobLength(&pEnt->sData))
	    != (ph7_int64)SyBlobLength(&pEnt->sData) ){
		SyBlobFormat(pErr,"Cannot extract \"%.*s\" to \"%s\", copying contents failed",nName,zName,zPath);
		rc = -1;
	}
	PH7_StreamCloseHandle(pStream,pHandle);
	if( rc == 0 && pVfs && pVfs->xChmod && pVfs->xChmod(zPath,(int)(pEnt->nFlags & 0777)) != PH7_OK ){
		SyBlobFormat(pErr,"Cannot extract \"%.*s\" to \"%s\", setting file permissions failed",nName,zName,zPath);
		rc = -1;
	}
	SyBlobRelease(&sPath);
	return rc;
}
/* php's extract_helper(): no name extracts everything, a name ending in `/`
 * every entry under it, any other name the one entry it names. Answers how
 * many were extracted, or -1. */
static int PharExtractHelper(ph7_context *pCtx,phl_phar *pPhar,const char *zWant,int nWant,
	const char *zDir,int nDir,int bOverwrite,SyBlob *pErr)
{
	phl_phar_ent *pEnt;
	int n = 0;
	for( pEnt = pPhar->pFirst ; pEnt ; pEnt = pEnt->pNext ){
		const char *zName = (const char *)SyBlobData(&pEnt->sName);
		int nName = (int)SyBlobLength(&pEnt->sName);
		if( zWant ){
			if( nWant > 0 && zWant[nWant-1] == '/' ){
				if( nName < nWant || SyMemcmp(zName,zWant,(sxu32)nWant) != 0 ){
					continue;
				}
			}else if( nName != nWant || SyMemcmp(zName,zWant,(sxu32)nWant) != 0 ){
				continue;
			}
		}
		if( PharIsMagicName(zName,nName) ){
			continue;   /* php extracts nothing of the magic directory */
		}
		if( PharExtractOne(pCtx,pPhar,pEnt,zDir,nDir,bOverwrite,pErr) != 0 ){
			return -1;
		}
		n++;
	}
	return n;
}
/* php's Phar::extractTo(): the destination is made (or must be a directory),
 * then each name -- or the whole archive -- goes through extract_helper(), a
 * name that matched nothing being its own refusal. */
static int vm_builtin_Phar_extractTo(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar = PharThis(pCtx);
	const ph7_vfs *pVfs = pCtx->pVm->pEngine ? pCtx->pVm->pEngine->pVfs : 0;
	const char *zDir;
	int nDir = 0,bOverwrite = 0,rc = 0,iRet = PH7_OK;
	SyBlob sErr,sDir;
	if( pPhar == 0 || nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zDir = ph7_value_to_string(apArg[0],&nDir);
	if( nArg > 2 ){
		bOverwrite = ph7_value_to_bool(apArg[2]);
	}
	if( nDir < 1 ){
		return PH7_VmThrowException(pCtx,"InvalidArgumentException",
			"Invalid argument, extraction path must be non-zero length");
	}
	if( nDir >= PHL_DIR_RECORD - 1 ){
		return PH7_VmThrowException(pCtx,"InvalidArgumentException",
			"Cannot extract to \"%.50s...\", destination directory is too long for filesystem",zDir);
	}
	SyBlobInit(&sDir,&pCtx->pVm->sAllocator);
	SyBlobAppend(&sDir,zDir,(sxu32)nDir);
	SyBlobNullAppend(&sDir);
	if( !PharPathExists(pCtx,pVfs,(const char *)SyBlobData(&sDir)) ){
		if( !PharMkdirAll(pCtx,pVfs,(char *)SyBlobData(&sDir),(sxu32)nDir,0777) ){
			SyBlobRelease(&sDir);
			return PH7_VmThrowException(pCtx,"RuntimeException",
				"Unable to create path \"%.*s\" for extraction",nDir,zDir);
		}
	}else if( pVfs && pVfs->xIsdir && pVfs->xIsdir((const char *)SyBlobData(&sDir)) != PH7_OK ){
		SyBlobRelease(&sDir);
		return PH7_VmThrowException(pCtx,"RuntimeException",
			"Unable to use path \"%.*s\" for extraction, it is a file, must be a directory",nDir,zDir);
	}
	SyBlobRelease(&sDir);
	SyBlobInit(&sErr,&pCtx->pVm->sAllocator);
	if( nArg > 1 && ph7_value_is_array(apArg[1]) ){
		ph7_hashmap *pMap = (ph7_hashmap *)apArg[1]->x.pOther;
		ph7_hashmap_node *pNode;
		if( pMap->nEntry == 0 ){
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		pMap->pCurNode = PH7_HashmapFirst(pMap);
		while( rc == 0 && (pNode = PH7_HashmapGetNextEntry(pMap)) != 0 ){
			ph7_value sVal;
			const char *zWant;
			int nWant = 0,n;
			PH7_MemObjInit(pCtx->pVm,&sVal);
			PH7_HashmapExtractNodeValue(pNode,&sVal,FALSE);
			if( !ph7_value_is_string(&sVal) ){
				PH7_MemObjRelease(&sVal);
				rc = 1; iRet = PH7_VmThrowException(pCtx,"InvalidArgumentException",
					"Invalid argument, array of filenames to extract contains non-string value");
				break;
			}
			zWant = ph7_value_to_string(&sVal,&nWant);
			n = PharExtractHelper(pCtx,pPhar,zWant,nWant,zDir,nDir,bOverwrite,&sErr);
			if( n < 0 ){
				rc = 1; iRet = PH7_VmThrowException(pCtx,"PharException","Extraction from phar \"%.*s\" failed: %.*s",
					(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath),
					(int)SyBlobLength(&sErr),(const char *)SyBlobData(&sErr));
			}else if( n == 0 ){
				rc = 1; iRet = PH7_VmThrowException(pCtx,"PharException",
					"phar error: attempted to extract non-existent file or directory \"%.*s\" from phar \"%.*s\"",
					nWant,zWant,(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath));
			}
			PH7_MemObjRelease(&sVal);
			if( rc != 0 ){
				break;
			}
		}
	}else{
		const char *zWant = 0;
		int nWant = 0,n;
		if( nArg > 1 && !ph7_value_is_null(apArg[1]) ){
			zWant = ph7_value_to_string(apArg[1],&nWant);
		}
		n = PharExtractHelper(pCtx,pPhar,zWant,nWant,zDir,nDir,bOverwrite,&sErr);
		if( n < 0 ){
			rc = 1; iRet = PH7_VmThrowException(pCtx,"PharException","Extraction from phar \"%.*s\" failed: %.*s",
				(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath),
				(int)SyBlobLength(&sErr),(const char *)SyBlobData(&sErr));
		}else if( n == 0 && zWant ){
			rc = 1; iRet = PH7_VmThrowException(pCtx,"PharException",
				"phar error: attempted to extract non-existent file or directory \"%.*s\" from phar \"%.*s\"",
				nWant,zWant,(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath));
		}
	}
	SyBlobRelease(&sErr);
	if( rc != 0 ){
		return iRet;
	}
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/* ---- the write verbs ---- */
static int PharAddBytes(ph7_context *pCtx,phl_phar *pPhar,const char *zName,int nName,
	const char *zData,int nData,int bDir)
{
	phl_phar_ent *pEnt = PharFindEnt(pPhar,zName,nName);
	if( pEnt == 0 ){
		pEnt = PharNewEnt(pPhar,zName,nName);
		if( pEnt == 0 ){
			return -1;
		}
		pEnt->nFlags = bDir ? 0777 : 0666;
	}
	SyBlobReset(&pEnt->sData);
	SyBlobReset(&pEnt->sLink);   /* written to: a file of its own now */
	pEnt->cTarType = 0;
	if( nData > 0 ){
		SyBlobAppend(&pEnt->sData,zData,(sxu32)nData);
	}
	pEnt->bLoaded = 1;
	pEnt->bDir = (sxu8)bDir;
	pEnt->nSize = (sxu32)(nData > 0 ? nData : 0);
	pEnt->iTime = (sxi64)time(0);
	SXUNUSED(pCtx);
	return 0;
}
static int vm_builtin_Phar_addFromString(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar;
	const char *zName,*zData;
	int nName = 0,nData = 0;
	pPhar = PharThis(pCtx);
	if( pPhar == 0 || nArg < 2 ){
		return PH7_OK;
	}
	zName = ph7_value_to_string(apArg[0],&nName);
	if( PharReadonly(pCtx->pVm) && !pPhar->bData ){
		/* php's addFromString names the ENTRY and the archive. */
		return PH7_VmThrowException(pCtx,"BadMethodCallException",
			"Entry %.*s does not exist and cannot be created: phar error: file \"%.*s\" in phar \"%.*s\" cannot be opened for writing, disabled by ini setting",
			nName,zName,nName,zName,
			(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath));
	}
	zData = ph7_value_to_string(apArg[1],&nData);
	if( PharAddBytes(pCtx,pPhar,zName,nName,zData,nData,0) == 0 ){
		phl_phar_ent *pEnt = PharFindEnt(pPhar,zName,nName);
		if( pEnt ){
			/* As offsetSet(): a string's entry loses the umask's bits. */
			pEnt->nFlags &= ~PharUmask(pCtx->pVm);
		}
		PharCommit(pPhar);
	}
	ph7_result_null(pCtx);
	return PH7_OK;
}
static int PharStreamMode(ph7_context *pCtx,const ph7_io_stream *pStream,void *pHandle,sxu32 *pMode);
static int vm_builtin_Phar_addFile(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar;
	const ph7_io_stream *pStream;
	const char *zFile,*zLocal,*zPath;
	SyBlob sData;
	void *pHandle;
	sxu32 iMode = 0666;
	int nFile = 0,nLocal = 0;
	pPhar = PharThis(pCtx);
	if( pPhar == 0 || nArg < 1 ){
		return PH7_OK;
	}
	zFile = ph7_value_to_string(apArg[0],&nFile);
	if( PharReadonly(pCtx->pVm) && !pPhar->bData ){
		return PH7_VmThrowException(pCtx,"BadMethodCallException",
			"Write operations disabled by the php.ini setting phar.readonly");
	}
	zLocal = zFile;
	nLocal = nFile;
	if( nArg > 1 && !ph7_value_is_null(apArg[1]) ){
		zLocal = ph7_value_to_string(apArg[1],&nLocal);
	}
	zPath = zFile;
	pStream = PH7_VmGetStreamDevice(pCtx->pVm,&zPath,nFile);
	pHandle = pStream ? PH7_StreamOpenHandle(pCtx->pVm,pStream,zPath,PH7_IO_OPEN_RDONLY,
		FALSE,0,FALSE,0,0) : 0;
	if( pHandle == 0 ){
		return PH7_VmThrowException(pCtx,"UnexpectedValueException",
			"phar error: unable to open file \"%.*s\" to add to phar archive",nFile,zFile);
	}
	SyBlobInit(&sData,&pCtx->pVm->sAllocator);
	PH7_StreamReadWholeFile(pHandle,pStream,&sData);
	/* php's phar_add_file: the entry takes the source's permission bits, or
	 * loses the umask's when the source cannot be stat()ed. */
	if( PharStreamMode(pCtx,pStream,pHandle,&iMode) == 0 ){
		iMode &= 0777;
	}else{
		iMode = 0666 & ~PharUmask(pCtx->pVm);
	}
	PH7_StreamCloseHandle(pStream,pHandle);
	if( PharAddBytes(pCtx,pPhar,zLocal,nLocal,(const char *)SyBlobData(&sData),
			(int)SyBlobLength(&sData),0) == 0 ){
		phl_phar_ent *pEnt = PharFindEnt(pPhar,zLocal,nLocal);
		if( pEnt ){
			pEnt->nFlags = (pEnt->nFlags & ~(sxu32)0777) | iMode;
		}
		PharCommit(pPhar);
	}
	SyBlobRelease(&sData);
	ph7_result_null(pCtx);
	return PH7_OK;
}
static int vm_builtin_Phar_addEmptyDir(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar;
	const char *zName;
	int nName = 0;
	if( PharRefuseWrite(pCtx,PHAR_RO_SETTING) ){
		return PH7_OK;
	}
	pPhar = PharThis(pCtx);
	if( pPhar == 0 || nArg < 1 ){
		return PH7_OK;
	}
	zName = ph7_value_to_string(apArg[0],&nName);
	if( PharAddBytes(pCtx,pPhar,zName,nName,"",0,1) == 0 ){
		PharCommit(pPhar);
	}
	ph7_result_null(pCtx);
	return PH7_OK;
}
/*
 * buildFromIterator() and buildFromDirectory(): php's phar_build(), run once per
 * element of a walk. An element is a FILE to copy in, and it names its entry one
 * of two ways:
 *
 *  - with a base directory, the entry is the file's path past that directory, and
 *    the iterator's KEY is never read. The base is expanded (absolute, `.`/`..`
 *    collapsed) but a string VALUE is compared as given, so a relative value
 *    under a relative base is "not in the base directory";
 *  - without one, the entry is the key, which must be a string.
 *
 * The value is a path string, an open stream (copied from where it stands; its
 * key is always the name), or an SplFileInfo -- which needs a base, since its
 * key is whatever the iterator says. A directory iterator's own entries that
 * are DIRECTORIES are skipped; any other directory a value names is copied as
 * an empty file, the bytes a read of it gives. Each entry takes the source's
 * permission bits. The answer maps every entry to the path opened, and the
 * archive is written once, after the whole walk -- a refusal part-way leaves
 * the entries already copied in the object but not on disk.
 */
#ifdef __WINNT__
#define PHAR_IS_SLASH(c) ((c) == '/' || (c) == '\\')
#else
#define PHAR_IS_SLASH(c) ((c) == '/')
#endif
typedef struct PharBuild PharBuild;
struct PharBuild {
	ph7_context *pCtx;
	phl_phar *pPhar;
	const SyString *pIter;   /* the iterator's class, as every refusal names it */
	const char *zBase;       /* the base directory as given, or 0 */
	int nBase;
	ph7_value *pRet;         /* entry => path opened */
	ph7_class *pInfo;        /* SplFileInfo */
	ph7_class *pDirIt;       /* DirectoryIterator: php's SPL_FS_DIR objects */
};
/* The `mode` a stream's own stat answers, or -1. */
static int PharStreamMode(ph7_context *pCtx,const ph7_io_stream *pStream,void *pHandle,sxu32 *pMode)
{
	ph7_value *pArr,*pWorker,*pMode0;
	int rc = -1;
	if( pStream == 0 || pStream->xStat == 0 ){
		return -1;
	}
	pArr = ph7_context_new_array(pCtx);
	pWorker = ph7_context_new_scalar(pCtx);
	if( pArr && pWorker && pStream->xStat(pHandle,pArr,pWorker) == PH7_OK ){
		pMode0 = ph7_array_fetch(pArr,"mode",-1);
		if( pMode0 ){
			*pMode = (sxu32)ph7_value_to_int64(pMode0);
			rc = 0;
		}
	}
	if( pArr ){
		ph7_context_release_value(pCtx,pArr);
	}
	if( pWorker ){
		ph7_context_release_value(pCtx,pWorker);
	}
	return rc;
}
/* An SplFileInfo's path, through the native getter of the class php reads the
 * object as -- a subclass overriding getPathname() does not change it. */
static int PharInfoPath(PharBuild *pB,ph7_class_instance *pObj,ph7_class *pAs,SyBlob *pOut)
{
	ph7_vm *pVm = pB->pCtx->pVm;
	ph7_class_method *pMethod = PH7_ClassExtractMethod(pAs,"getPathname",sizeof("getPathname")-1);
	ph7_value sRes;
	const char *z;
	int n = 0;
	sxi32 rc;
	if( pMethod == 0 ){
		return SXERR_NOTFOUND;
	}
	PH7_MemObjInit(pVm,&sRes);
	rc = PH7_VmCallClassMethod(pVm,pObj,pMethod,&sRes,0,0);
	if( rc == SXRET_OK ){
		z = ph7_value_to_string(&sRes,&n);
		SyBlobAppend(pOut,z,(sxu32)n);
	}
	PH7_MemObjRelease(&sRes);
	return rc;
}
static sxi32 PharBuildStep(ph7_vm *pVm,ph7_value *pKey,ph7_value *pValue,void *pUserData)
{
	PharBuild *pB = (PharBuild *)pUserData;
	ph7_context *pCtx = pB->pCtx;
	const ph7_vfs *pVfs = pVm->pEngine ? pVm->pEngine->pVfs : 0;
	const ph7_io_stream *pStream = 0;
	io_private *pDev = 0;
	void *pHandle = 0;
	SyBlob sFile,sBase,sData,sOpened;
	const char *zFile = 0,*zKey = 0,*zPath;
	int nFile = 0,nKey = 0,bSplObj = 0;
	sxu32 iMode = 0666;
	sxi32 rc = SXRET_OK;
	SyBlobInit(&sFile,&pVm->sAllocator);
	SyBlobInit(&sBase,&pVm->sAllocator);
	SyBlobInit(&sData,&pVm->sAllocator);
	SyBlobInit(&sOpened,&pVm->sAllocator);
	if( ph7_value_is_string(pValue) ){
		zFile = ph7_value_to_string(pValue,&nFile);
	}else if( ph7_value_is_resource(pValue) ){
		pDev = (io_private *)ph7_value_to_resource(pValue);
		if( IO_PRIVATE_INVALID(pDev) ){
			rc = PH7_VmThrowException(pCtx,"BadMethodCallException",
				"Iterator %z returned an invalid stream handle",pB->pIter);
			goto done;
		}
		if( !ph7_value_is_string(pKey) ){
			rc = PH7_VmThrowException(pCtx,"UnexpectedValueException",
				"Iterator %z returned an invalid key (must return a string)",pB->pIter);
			goto done;
		}
		zKey = ph7_value_to_string(pKey,&nKey);
		SyBlobAppend(&sOpened,"[stream]",sizeof("[stream]")-1);
	}else if( ph7_value_is_object(pValue) && pB->pInfo
	       && PH7_VmInstanceOf(((ph7_class_instance *)pValue->x.pOther)->pClass,pB->pInfo) ){
		ph7_class_instance *pObj = (ph7_class_instance *)pValue->x.pOther;
		int bDirIt = pB->pDirIt && PH7_VmInstanceOf(pObj->pClass,pB->pDirIt);
		if( pB->nBase < 1 ){
			rc = PH7_VmThrowException(pCtx,"BadMethodCallException",
				"Iterator %z returns an SplFileInfo object, so base directory must be specified",
				pB->pIter);
			goto done;
		}
		rc = PharInfoPath(pB,pObj,bDirIt ? pB->pDirIt : pB->pInfo,&sBase);
		if( rc != SXRET_OK ){
			goto done;
		}
		SyBlobNullAppend(&sBase);
		if( bDirIt && pVfs && pVfs->xIsdir
		 && pVfs->xIsdir((const char *)SyBlobData(&sBase)) == PH7_OK ){
			goto done; /* a directory iterator's directories are not copied */
		}
		PH7_VfsExpandPath(pCtx,(const char *)SyBlobData(&sBase),(int)SyBlobLength(&sBase),&sFile);
		zFile = (const char *)SyBlobData(&sFile);
		nFile = (int)SyBlobLength(&sFile);
		bSplObj = 1;
	}else{
		rc = PH7_VmThrowException(pCtx,"UnexpectedValueException",
			"Iterator %z returned an invalid value (must return a string, a stream, or an SplFileInfo object)",
			pB->pIter);
		goto done;
	}
	if( pDev == 0 ){
		if( pB->nBase > 0 ){
			const char *zDir;
			int nDir,iAt;
			SyBlobReset(&sBase);
			PH7_VfsExpandPath(pCtx,pB->zBase,pB->nBase,&sBase);
			zDir = (const char *)SyBlobData(&sBase);
			nDir = (int)SyBlobLength(&sBase);
			iAt = nDir - (nDir > 0 && PHAR_IS_SLASH(zDir[nDir-1]) ? 1 : 0);
			if( nDir < 1 || nFile < nDir || SyMemcmp(zFile,zDir,(sxu32)nDir) != 0
			 || (iAt < nFile && !PHAR_IS_SLASH(zFile[iAt])) ){
				rc = PH7_VmThrowException(pCtx,"UnexpectedValueException",
					"Iterator %z returned a path \"%.*s\" that is not in the base directory \"%.*s\"",
					pB->pIter,nFile,zFile,nDir,zDir);
				goto done;
			}
			if( nFile == nDir ){
				goto done; /* the base itself names no entry */
			}
			zKey = &zFile[nDir];
			nKey = nFile - nDir;
			if( zKey[0] == '/' || zKey[0] == '\\' ){
				zKey++;
				nKey--;
			}
		}else{
			if( !ph7_value_is_string(pKey) ){
				rc = PH7_VmThrowException(pCtx,"UnexpectedValueException",
					"Iterator %z returned an invalid key (must return a string)",pB->pIter);
				goto done;
			}
			zKey = ph7_value_to_string(pKey,&nKey);
		}
		/* A C string for the device lookup; zFile may alias sFile itself. */
		if( !bSplObj ){
			SyBlobAppend(&sFile,zFile,(sxu32)nFile);
		}
		SyBlobNullAppend(&sFile);
		zFile = (const char *)SyBlobData(&sFile);
		zPath = zFile;
		pStream = PH7_VmGetStreamDevice(pVm,&zPath,nFile);
		pHandle = pStream ? PH7_StreamOpenHandle(pVm,pStream,zPath,PH7_IO_OPEN_RDONLY,
			FALSE,0,FALSE,0,0) : 0;
		if( pHandle == 0 ){
			rc = PH7_VmThrowException(pCtx,"UnexpectedValueException",
				"Iterator %z returned a file that could not be opened \"%.*s\"",
				pB->pIter,nFile,zFile);
			goto done;
		}
		/* php answers the name the plain-file wrapper opened: the expanded one. */
		if( zPath == zFile ){
			PH7_VfsExpandPath(pCtx,zFile,nFile,&sOpened);
		}else{
			SyBlobAppend(&sOpened,zFile,(sxu32)nFile);
		}
	}
	/* php's magic `.phar` directory is never written from outside. */
	{
		const char *z = zKey;
		int n = nKey;
		if( n > 0 && z[0] == '/' ){
			z++;
			n--;
		}
		if( n >= 5 && SyMemcmp(z,".phar",5) == 0 && (n == 5 || z[5] == '/' || z[5] == '\\') ){
			goto done;
		}
	}
	if( pDev ){
		char zBuf[4096];
		ph7_int64 nRead;
		while( (nRead = PH7_StreamRead(pDev,zBuf,(ph7_int64)sizeof(zBuf))) > 0 ){
			SyBlobAppend(&sData,zBuf,(sxu32)nRead);
		}
		if( PharStreamMode(pCtx,pDev->pStream,pDev->pHandle,&iMode) == 0 ){
			iMode &= 0777;
		}
	}else{
		PH7_StreamReadWholeFile(pHandle,pStream,&sData);
		if( PharStreamMode(pCtx,pStream,pHandle,&iMode) == 0 ){
			iMode &= 0777;
		}
	}
	if( PharAddBytes(pCtx,pB->pPhar,zKey,nKey,(const char *)SyBlobData(&sData),
			(int)SyBlobLength(&sData),0) == 0 ){
		phl_phar_ent *pEnt = PharFindEnt(pB->pPhar,zKey,nKey);
		ph7_value *pOpened = ph7_context_new_scalar(pCtx);
		if( pEnt ){
			pEnt->nFlags = (pEnt->nFlags & ~(sxu32)0777) | iMode;
		}
		if( pOpened ){
			ph7_value *pName = ph7_context_new_scalar(pCtx);
			ph7_value_string(pOpened,(const char *)SyBlobData(&sOpened),(int)SyBlobLength(&sOpened));
			if( pName ){
				ph7_value_string(pName,zKey,nKey);
				ph7_array_add_elem(pB->pRet,pName,pOpened);
				ph7_context_release_value(pCtx,pName);
			}
			ph7_context_release_value(pCtx,pOpened);
		}
	}
done:
	if( pHandle ){
		PH7_StreamCloseHandle(pStream,pHandle);
	}
	SyBlobRelease(&sFile);
	SyBlobRelease(&sBase);
	SyBlobRelease(&sData);
	SyBlobRelease(&sOpened);
	return rc;
}
/* The walk both doors share; pIt is the iterator, already built. */
static int PharBuildFrom(ph7_context *pCtx,phl_phar *pPhar,ph7_value *pIt,const char *zBase,int nBase)
{
	ph7_vm *pVm = pCtx->pVm;
	PharBuild sB;
	sxi32 rc;
	SyZero(&sB,sizeof(sB));
	sB.pCtx = pCtx;
	sB.pPhar = pPhar;
	sB.pIter = &((ph7_class_instance *)pIt->x.pOther)->pClass->sDisp;
	sB.zBase = zBase;
	sB.nBase = nBase;
	sB.pInfo = PH7_VmExtractClass(pVm,"SplFileInfo",sizeof("SplFileInfo")-1,FALSE,0);
	sB.pDirIt = PH7_VmExtractClass(pVm,"DirectoryIterator",sizeof("DirectoryIterator")-1,FALSE,0);
	sB.pRet = ph7_context_new_array(pCtx);
	if( sB.pRet == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	rc = PH7_VmIteratorWalk(pVm,pIt,PharBuildStep,&sB);
	if( rc == PH7_EXCEPTION || rc == PH7_ABORT ){
		return rc;
	}
	/* php's flush writes nothing for an archive with no entries, so a walk
	 * that added none leaves no file behind. */
	if( pPhar->nEnt > 0 ){
		PharCommit(pPhar);
	}
	ph7_result_value(pCtx,sB.pRet);
	return PH7_OK;
}
static int vm_builtin_Phar_buildFromIterator(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar;
	const char *zBase = 0;
	int nBase = 0;
	if( PharRefuseWrite(pCtx,PHAR_RO_WRITE) ){
		return PH7_OK;
	}
	pPhar = PharThis(pCtx);
	if( pPhar == 0 || nArg < 1 || !ph7_value_is_object(apArg[0]) ){
		return PH7_OK;
	}
	if( nArg > 1 && !ph7_value_is_null(apArg[1]) ){
		zBase = ph7_value_to_string(apArg[1],&nBase);
	}
	return PharBuildFrom(pCtx,pPhar,apArg[0],zBase,nBase);
}
/* `new $cls(...$apArg)` from C, into *pOut; PH7_OK or the constructor's throw. */
static sxi32 PharNewIterator(ph7_context *pCtx,const char *zClass,int nArg,ph7_value **apArg,
	ph7_value *pOut)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class *pClass = PH7_VmExtractClass(pVm,zClass,(sxu32)SyStrlen(zClass),FALSE,0);
	ph7_class_method *pCons;
	ph7_class_instance *pObj;
	sxi32 rc;
	if( pClass == 0 ){
		return SXERR_NOTFOUND;
	}
	pObj = PH7_NewClassInstance(pVm,pClass);
	if( pObj == 0 ){
		return SXERR_MEM;
	}
	/* The value takes the instance's one reference. */
	pOut->x.pOther = pObj;
	MemObjSetType(pOut,MEMOBJ_OBJ);
	pCons = PH7_ClassExtractMethod(pClass,"__construct",sizeof("__construct")-1);
	if( pCons == 0 ){
		return PH7_OK;
	}
	rc = PH7_VmCallClassMethod(pVm,pObj,pCons,0,nArg,apArg);
	return rc == SXRET_OK ? PH7_OK : rc;
}
/* ---- converting an archive to another format or compression ---- */
/*
 * php's conversion (phar_convert_to_other + phar_rename_archive): a NEW archive
 * of the format asked for, holding a copy of every entry and the archive's
 * metadata, written next to the source under the source's name with its
 * archive extension replaced -- the longest of php's own extensions it ends
 * with, else its last one -- and then opened by that name as a Phar or a
 * PharData. The source is left as it was. Its stub is not carried over: the
 * new archive gets the format's own. zExt is the extension asked for, or 0.
 */
/*
 * A conversion with nothing to copy, whose new name is an archive already
 * open: php hands that archive the format asked for and goes on with the
 * SOURCE's name as the new path. So the source must not be on disk and its
 * name must pass the screen for the kind asked for -- each refusal naming
 * what php's does -- and a phar-format archive, whose stub php then copies
 * out of the conversion's empty file, cannot be written at all. Otherwise
 * the open archive is written in its new format and returned.
 */
static int PharConvertReuse(ph7_context *pCtx,phl_phar *pSrc,phl_phar *pOpen,int iFmt,int bData,
	int bGz,SyBlob *pNew,const char *zExt,int nExt)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_value sArg,sObj,*apCtor[1];
	int iExt = 0,nExtFound = 0,rc;
	SyBlob sSrc;
	SyBlobInit(&sSrc,&pVm->sAllocator);
	SyBlobAppend(&sSrc,SyBlobData(&pSrc->sPath),SyBlobLength(&pSrc->sPath));
	SyBlobNullAppend(&sSrc);
	if( !PharPathMissing(pVm,(const char *)SyBlobData(&sSrc)) ){
		rc = PH7_VmThrowException(pCtx,"BadMethodCallException",
			"phar \"%.*s\" exists and must be unlinked prior to conversion",
			(int)SyBlobLength(&sSrc),(const char *)SyBlobData(&sSrc));
		SyBlobRelease(&sSrc);
		return rc;
	}
	rc = PharNameDetect(pVm,(const char *)SyBlobData(&sSrc),(int)SyBlobLength(&sSrc),!bData,1,
		&iExt,&nExtFound,0);
	SyBlobRelease(&sSrc);
	if( !rc ){
		return PH7_VmThrowException(pCtx,"BadMethodCallException",bData
			? "data phar \"%.*s\" has invalid extension %.*s" : "phar \"%.*s\" has invalid extension %.*s",
			(int)SyBlobLength(pNew),(const char *)SyBlobData(pNew),nExt,zExt);
	}
	if( iFmt == PHAR_FORMAT_PHAR ){
		return PH7_VmThrowException(pCtx,"BadMethodCallException",
			"unable to copy stub of old phar to new phar \"%.*s\"",
			(int)SyBlobLength(pNew),(const char *)SyBlobData(pNew));
	}
	pOpen->iFormat = iFmt;
	pOpen->bData = bData;
	pOpen->bWholeGz = bGz;
	if( PharCommit(pOpen) != 0 ){
		return PH7_VmThrowException(pCtx,"BadMethodCallException",
			"unable to create temporary file");
	}
	PH7_MemObjInit(pVm,&sArg);
	PH7_MemObjInit(pVm,&sObj);
	ph7_value_string(&sArg,(const char *)SyBlobData(pNew),(int)SyBlobLength(pNew));
	apCtor[0] = &sArg;
	rc = PharNewIterator(pCtx,bData ? "PharData" : "Phar",1,apCtor,&sObj);
	if( rc == PH7_OK ){
		ph7_result_value(pCtx,&sObj);
	}
	PH7_MemObjRelease(&sObj);
	PH7_MemObjRelease(&sArg);
	return rc == PH7_EXCEPTION || rc == PH7_ABORT ? rc : PH7_OK;
}
static int PharConvert(ph7_context *pCtx,phl_phar *pSrc,int iFmt,int bData,int bGz,
	const char *zExt,int nExt)
{
	static const char * const azStrip[] = {
		".phar.tar.bz2", ".phar.tar.gz", ".phar.php", ".phar.bz2", ".phar.zip",
		".phar.tar", ".phar.gz", ".tar.bz2", ".tar.gz", ".phar", ".tar", ".zip"
	};
	ph7_vm *pVm = pCtx->pVm;
	const char *zSrc = (const char *)SyBlobData(&pSrc->sPath);
	int nSrc = (int)SyBlobLength(&pSrc->sPath);
	int iBase,nBase,i,iExt = 0,nExtFound = 0,rc;
	phl_phar *pNew;
	phl_phar_ent *pEnt;
	SyBlob sNew;
	ph7_value sArg,sObj,*apCtor[1];
	if( iFmt == PHAR_FORMAT_PHAR ){
		bData = 0;
	}
	if( iFmt == PHAR_FORMAT_ZIP ){
		bGz = 0;
	}
	if( zExt == 0 ){
		zExt = iFmt == PHAR_FORMAT_ZIP ? (bData ? "zip" : "phar.zip")
		     : iFmt == PHAR_FORMAT_TAR ? (bGz ? (bData ? "tar.gz" : "phar.tar.gz") : (bData ? "tar" : "phar.tar"))
		     : (bGz ? "phar.gz" : "phar");
		nExt = (int)SyStrlen(zExt);
	}else if( PharPathCheck(&zExt,&nExt) != 0 ){
		return PH7_VmThrowException(pCtx,"BadMethodCallException",bData
			? "data phar converted from \"%.*s\" has invalid extension %.*s"
			: "phar converted from \"%.*s\" has invalid extension %.*s",nSrc,zSrc,nExt,zExt);
	}
	/* The source's name, less its archive extension. */
	for( iBase = nSrc ; iBase > 0 && zSrc[iBase-1] != '/' ; --iBase ){}
	nBase = nSrc - iBase;
	for( i = 0 ; i < (int)SX_ARRAYSIZE(azStrip) ; ++i ){
		int n = (int)SyStrlen(azStrip[i]);
		if( nBase > n && SyMemcmp(&zSrc[nSrc - n],azStrip[i],(sxu32)n) == 0 ){
			nBase -= n;
			break;
		}
	}
	if( i == (int)SX_ARRAYSIZE(azStrip) ){
		int j;
		for( j = nBase - 1 ; j >= 0 && zSrc[iBase + j] != '.' ; --j ){}
		if( j >= 0 ){
			nBase = j;
		}
	}
	if( nExt > 0 && zExt[0] == '.' ){
		zExt++;
		nExt--;
	}
	SyBlobInit(&sNew,&pVm->sAllocator);
	SyBlobAppend(&sNew,zSrc,(sxu32)(iBase + nBase));
	SyBlobAppend(&sNew,".",1);
	SyBlobAppend(&sNew,zExt,(sxu32)nExt);
	SyBlobNullAppend(&sNew);
	if( (pNew = PharFindByPath(pVm,(const char *)SyBlobData(&sNew),(int)SyBlobLength(&sNew))) != 0 ){
		for( pEnt = pSrc->pFirst ; pEnt ; pEnt = pEnt->pNext ){
			if( !PharIsMagicName((const char *)SyBlobData(&pEnt->sName),(int)SyBlobLength(&pEnt->sName)) ){
				break;
			}
		}
		if( pEnt == 0 ){
			/* An EMPTY conversion takes over the archive open by that name. */
			rc = PharConvertReuse(pCtx,pSrc,pNew,iFmt,bData,bGz,&sNew,zExt,nExt);
			SyBlobRelease(&sNew);
			return rc;
		}
		rc = PH7_VmThrowException(pCtx,"BadMethodCallException",
			"Unable to add newly converted phar \"%.*s\" to the list of phars, a phar with that name already exists",
			(int)SyBlobLength(&sNew),(const char *)SyBlobData(&sNew));
		SyBlobRelease(&sNew);
		return rc;
	}
	if( !PharPathMissing(pVm,(const char *)SyBlobData(&sNew)) ){
		rc = PH7_VmThrowException(pCtx,"BadMethodCallException",
			"phar \"%.*s\" exists and must be unlinked prior to conversion",
			(int)SyBlobLength(&sNew),(const char *)SyBlobData(&sNew));
		SyBlobRelease(&sNew);
		return rc;
	}
	if( !PharNameDetect(pVm,(const char *)SyBlobData(&sNew),(int)SyBlobLength(&sNew),!bData,1,
			&iExt,&nExtFound,0) ){
		rc = PH7_VmThrowException(pCtx,"BadMethodCallException",bData
			? "data phar \"%.*s\" has invalid extension %.*s" : "phar \"%.*s\" has invalid extension %.*s",
			(int)SyBlobLength(&sNew),(const char *)SyBlobData(&sNew),nExt,zExt);
		SyBlobRelease(&sNew);
		return rc;
	}
	pNew = PharNewEmpty(pVm,(const char *)SyBlobData(&sNew),(int)SyBlobLength(&sNew),iFmt,bData);
	if( pNew == 0 ){
		SyBlobRelease(&sNew);
		return PH7_OK;
	}
	pNew->bWriteable = 1;
	pNew->bWholeGz = bGz;
	SyBlobAppend(&pNew->sMeta,SyBlobData(&pSrc->sMeta),SyBlobLength(&pSrc->sMeta));
	if( bData || SyBlobLength(&pSrc->sAlias) < 1 || pSrc->bTmpAlias ){
		/* A data archive has no alias, and an executable one keeps none
		 * the source only went by for the run. */
		pNew->bNoAlias = 1;
	}else{
		/* ...while a stored one becomes the new name, for this run only. */
		SyBlobAppend(&pNew->sAlias,SyBlobData(&sNew),SyBlobLength(&sNew));
		pNew->bTmpAlias = 1;
	}
	for( pEnt = pSrc->pFirst ; pEnt ; pEnt = pEnt->pNext ){
		phl_phar_ent *pCopy;
		if( PharIsMagicName((const char *)SyBlobData(&pEnt->sName),(int)SyBlobLength(&pEnt->sName))
		 || PharEntLoad(pSrc,pEnt) != 0 ){
			continue;
		}
		{
			/* php copies the entry whole: under the name a link's resolver
			 * left it, the link kept, its tar type back to a file's */
			const SyBlob *pName = pEnt->bLinkDir ? &pEnt->sLinkDir : &pEnt->sName;
			pCopy = PharNewEnt(pNew,(const char *)SyBlobData(pName),(int)SyBlobLength(pName));
		}
		if( pCopy == 0 ){
			break;
		}
		SyBlobAppend(&pCopy->sLink,SyBlobData(&pEnt->sLink),SyBlobLength(&pEnt->sLink));
		SyBlobAppend(&pCopy->sData,SyBlobData(&pEnt->sData),SyBlobLength(&pEnt->sData));
		SyBlobAppend(&pCopy->sMeta,SyBlobData(&pEnt->sMeta),SyBlobLength(&pEnt->sMeta));
		pCopy->nSize = pEnt->nSize;
		pCopy->nCompSize = pEnt->nSize;
		pCopy->nCrc = pEnt->nCrc;
		pCopy->nFlags = pEnt->nFlags;
		pCopy->iTime = pEnt->iTime;
		pCopy->bDir = pEnt->bDir;
		pCopy->bLoaded = 1;
	}
	/* php's flush writes nothing for an archive with no entries and no stub of
	 * the caller's (phar_flush_ex), so an empty conversion leaves no file: the
	 * archive opened below is the empty one held in memory. */
	if( pNew->pFirst != 0 && (rc = PharCommit(pNew)) != 0 ){
		PharForget(pNew);
		rc = rc == -2
			? PH7_VmThrowException(pCtx,"BadMethodCallException","%s",(const char *)SyBlobData(&pVm->sPharErr))
			: PH7_VmThrowException(pCtx,"BadMethodCallException","unable to create temporary file");
		SyBlobRelease(&sNew);
		return rc;
	}
	/* ...and opened by its name, as php's own constructor call does. */
	PH7_MemObjInit(pVm,&sArg);
	PH7_MemObjInit(pVm,&sObj);
	ph7_value_string(&sArg,(const char *)SyBlobData(&sNew),(int)SyBlobLength(&sNew));
	SyBlobRelease(&sNew);
	apCtor[0] = &sArg;
	rc = PharNewIterator(pCtx,bData ? "PharData" : "Phar",1,apCtor,&sObj);
	if( rc == PH7_OK ){
		ph7_result_value(pCtx,&sObj);
	}
	PH7_MemObjRelease(&sObj);
	PH7_MemObjRelease(&sArg);
	return rc == PH7_EXCEPTION || rc == PH7_ABORT ? rc : PH7_OK;
}
/* The whole-archive compression a conversion is asked for: *pbGz, or -1 when
 * php refuses it. A null (or php's retained 9021976) keeps the source's. */
static int PharConvertMethod(ph7_context *pCtx,phl_phar *pSrc,ph7_value *pArg,int iFmt,int *pbGz)
{
	sxi64 iMethod;
	if( pArg == 0 || ph7_value_is_null(pArg) || (iMethod = ph7_value_to_int64(pArg)) == 9021976 ){
		*pbGz = pSrc->bWholeGz;
		return 0;
	}
	if( iMethod == 0 ){
		*pbGz = 0;
		return 0;
	}
	if( iMethod == PHAR_C_GZ || iMethod == PHAR_C_BZ2 ){
		const char *zName = iMethod == PHAR_C_GZ ? "gzip" : "bz2";
		if( iFmt == PHAR_FORMAT_ZIP ){
			PH7_VmThrowException(pCtx,"BadMethodCallException",
				"Cannot compress entire archive with %s, zip archives do not support whole-archive compression",zName);
			return -1;
		}
#ifdef PH7_ENABLE_ZLIB
		if( iMethod == PHAR_C_GZ ){
			*pbGz = 1;
			return 0;
		}
#endif
		PH7_VmThrowException(pCtx,"BadMethodCallException",
			"Cannot compress entire archive with %s, enable ext/%s in php.ini",zName,
			iMethod == PHAR_C_GZ ? "zlib" : "bz2");
		return -1;
	}
	PH7_VmThrowException(pCtx,"BadMethodCallException",
		"Unknown compression specified, please pass one of Phar::GZ or Phar::BZ2");
	return -1;
}
/* The extension argument, or 0 for none. */
static const char * PharConvertExt(int nArg,ph7_value **apArg,int iArg,int *pnExt)
{
	*pnExt = 0;
	if( nArg <= iArg || ph7_value_is_null(apArg[iArg]) ){
		return 0;
	}
	return ph7_value_to_string(apArg[iArg],pnExt);
}
static int vm_builtin_Phar_convertToExecutable(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar = PharThis(pCtx);
	const char *zExt;
	int iFmt,bGz,nExt;
	if( pPhar == 0 ){
		return PH7_OK;
	}
	ph7_result_null(pCtx);
	if( PharReadonly(pCtx->pVm) ){
		return PH7_VmThrowException(pCtx,"UnexpectedValueException",
			"Cannot write out executable phar archive, phar is read-only");
	}
	iFmt = nArg > 0 && !ph7_value_is_null(apArg[0]) ? (int)ph7_value_to_int64(apArg[0]) : 9021976;
	if( iFmt == 9021976 ){
		iFmt = pPhar->iFormat;
	}else if( iFmt != PHAR_FORMAT_PHAR && iFmt != PHAR_FORMAT_TAR && iFmt != PHAR_FORMAT_ZIP ){
		return PH7_VmThrowException(pCtx,"BadMethodCallException",
			"Unknown file format specified, please pass one of Phar::PHAR, Phar::TAR or Phar::ZIP");
	}
	if( PharConvertMethod(pCtx,pPhar,nArg > 1 ? apArg[1] : 0,iFmt,&bGz) != 0 ){
		return PH7_OK;
	}
	zExt = PharConvertExt(nArg,apArg,2,&nExt);
	return PharConvert(pCtx,pPhar,iFmt,0,bGz,zExt,nExt);
}
static int vm_builtin_Phar_convertToData(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar = PharThis(pCtx);
	const char *zExt;
	int iFmt,bGz,nExt;
	if( pPhar == 0 ){
		return PH7_OK;
	}
	ph7_result_null(pCtx);
	iFmt = nArg > 0 && !ph7_value_is_null(apArg[0]) ? (int)ph7_value_to_int64(apArg[0]) : 9021976;
	if( iFmt == 9021976 ){
		iFmt = pPhar->iFormat;
	}else if( iFmt != PHAR_FORMAT_PHAR && iFmt != PHAR_FORMAT_TAR && iFmt != PHAR_FORMAT_ZIP ){
		return PH7_VmThrowException(pCtx,"BadMethodCallException",
			"Unknown file format specified, please pass one of Phar::TAR or Phar::ZIP");
	}
	if( iFmt == PHAR_FORMAT_PHAR ){
		return PH7_VmThrowException(pCtx,"UnexpectedValueException",
			"Cannot write out data phar archive, use Phar::TAR or Phar::ZIP");
	}
	if( PharConvertMethod(pCtx,pPhar,nArg > 1 ? apArg[1] : 0,iFmt,&bGz) != 0 ){
		return PH7_OK;
	}
	zExt = PharConvertExt(nArg,apArg,2,&nExt);
	return PharConvert(pCtx,pPhar,iFmt,1,bGz,zExt,nExt);
}
/* compress() and decompress(): the same format, another whole-archive
 * compression. A zip has none to change. */
static int PharRecompress(ph7_context *pCtx,int nArg,ph7_value **apArg,int bDecompress)
{
	phl_phar *pPhar = PharThis(pCtx);
	const char *zExt;
	int bGz = 0,nExt;
	if( pPhar == 0 ){
		return PH7_OK;
	}
	ph7_result_null(pCtx);
	if( PharReadonly(pCtx->pVm) && !pPhar->bData ){
		return PH7_VmThrowException(pCtx,"UnexpectedValueException",bDecompress
			? "Cannot decompress phar archive, phar is read-only"
			: "Cannot compress phar archive, phar is read-only");
	}
	if( pPhar->iFormat == PHAR_FORMAT_ZIP ){
		return PH7_VmThrowException(pCtx,"UnexpectedValueException",bDecompress
			? "Cannot decompress zip-based archives with whole-archive compression"
			: "Cannot compress zip-based archives with whole-archive compression");
	}
	if( !bDecompress ){
		sxi64 iMethod = nArg > 0 ? ph7_value_to_int64(apArg[0]) : 0;
		if( iMethod == 9021976 || (iMethod != 0 && PharConvertMethod(pCtx,pPhar,apArg[0],
				pPhar->iFormat,&bGz) != 0) ){
			if( iMethod == 9021976 ){
				PH7_VmThrowException(pCtx,"BadMethodCallException",
					"Unknown compression specified, please pass one of Phar::GZ or Phar::BZ2");
			}
			return PH7_OK;
		}
	}
	zExt = PharConvertExt(nArg,apArg,bDecompress ? 0 : 1,&nExt);
	return PharConvert(pCtx,pPhar,pPhar->iFormat == PHAR_FORMAT_TAR ? PHAR_FORMAT_TAR : PHAR_FORMAT_PHAR,
		pPhar->bData,bGz,zExt,nExt);
}
static int vm_builtin_Phar_compress(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return PharRecompress(pCtx,nArg,apArg,0);
}
static int vm_builtin_Phar_decompress(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return PharRecompress(pCtx,nArg,apArg,1);
}
static int vm_builtin_Phar_buildFromDirectory(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	phl_phar *pPhar;
	ph7_value sDir,sFlags,sRegex,sRii,sOuter,*apCtor[2];
	const char *zDir,*zRegex = "";
	int nDir = 0,nRegex = 0;
	sxi32 rc;
	if( nArg < 1 ){
		return PH7_OK;
	}
	zDir = ph7_value_to_string(apArg[0],&nDir);
	if( SyByteFind(zDir,(sxu32)nDir,0,0) == SXRET_OK ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"%z(): Argument #1 ($directory) must not contain any null bytes",&pCtx->pFunc->sName);
	}
	if( PharRefuseWrite(pCtx,PHAR_RO_ARCHIVE) ){
		return PH7_OK;
	}
	pPhar = PharThis(pCtx);
	if( pPhar == 0 ){
		return PH7_OK;
	}
	if( nArg > 1 ){
		zRegex = ph7_value_to_string(apArg[1],&nRegex);
	}
	/* php's own pipeline: every entry of the tree, leaves only, filtered by the
	 * pattern when there is one, with paths spelled with `/`. */
	PH7_MemObjInit(pVm,&sDir);
	PH7_MemObjInit(pVm,&sRii);
	PH7_MemObjInit(pVm,&sOuter);
	PH7_MemObjInitFromInt(pVm,&sFlags,4096 /* SKIP_DOTS */ | 8192 /* UNIX_PATHS */);
	apCtor[0] = apArg[0];
	apCtor[1] = &sFlags;
	rc = PharNewIterator(pCtx,"RecursiveDirectoryIterator",2,apCtor,&sDir);
	if( rc == PH7_OK ){
		apCtor[0] = &sDir;
		rc = PharNewIterator(pCtx,"RecursiveIteratorIterator",1,apCtor,&sRii);
	}
	if( rc == PH7_OK && nRegex > 0 ){
		PH7_MemObjInit(pVm,&sRegex);
		ph7_value_string(&sRegex,zRegex,nRegex);
		apCtor[0] = &sRii;
		apCtor[1] = &sRegex;
		rc = PharNewIterator(pCtx,"RegexIterator",2,apCtor,&sOuter);
		PH7_MemObjRelease(&sRegex);
	}
	if( rc == PH7_OK ){
		rc = PharBuildFrom(pCtx,pPhar,nRegex > 0 ? &sOuter : &sRii,zDir,nDir);
	}
	PH7_MemObjRelease(&sOuter);
	PH7_MemObjRelease(&sRii);
	PH7_MemObjRelease(&sDir);
	PH7_MemObjRelease(&sFlags);
	return rc == PH7_EXCEPTION || rc == PH7_ABORT ? rc : PH7_OK;
}
static int vm_builtin_Phar_delete(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar;
	phl_phar_ent *pEnt,*pPrev = 0;
	const char *zName;
	int nName = 0;
	if( PharRefuseWrite(pCtx,PHAR_RO_WRITE) ){
		return PH7_OK;
	}
	pPhar = PharThis(pCtx);
	if( pPhar == 0 || nArg < 1 ){
		return PH7_OK;
	}
	zName = ph7_value_to_string(apArg[0],&nName);
	for( pEnt = pPhar->pFirst ; pEnt ; pPrev = pEnt, pEnt = pEnt->pNext ){
		if( (int)SyBlobLength(&pEnt->sName) == nName
		 && SyMemcmp(SyBlobData(&pEnt->sName),zName,(sxu32)nName) == 0 ){
			if( pPrev ){
				pPrev->pNext = pEnt->pNext;
			}else{
				pPhar->pFirst = pEnt->pNext;
			}
			if( pPhar->pLast == pEnt ){
				pPhar->pLast = pPrev;
			}
			pPhar->nEnt--;
			PharEntFree(pPhar->pVm,pEnt);
			PharCommit(pPhar);
			ph7_result_bool(pCtx,1);
			return PH7_OK;
		}
	}
	return PH7_VmThrowException(pCtx,"BadMethodCallException",
		"Entry %.*s does not exist and cannot be deleted",nName,zName);
}
/* Would php's quiet `l` take this value as the stream form's length? Under
 * strict_types only an int. */
static int PharStubLengthArg(ph7_value *pArg,int bStrict)
{
	if( ph7_value_is_int(pArg) && !ph7_value_is_float(pArg) ){
		return 1;
	}
	if( bStrict ){
		return 0;
	}
	if( ph7_value_is_bool(pArg) || ph7_value_is_null(pArg) ){
		return 1;
	}
	if( ph7_value_is_float(pArg) ){
		/* A lossy float php only deprecates; this engine refuses the
		 * conversion everywhere, so it is no length here. */
		return !VmValueIsLossyToInt(pArg);
	}
	if( ph7_value_is_string(pArg) ){
		return ph7_value_is_numeric(pArg);
	}
	return 0;
}
/*
 * The stub as php writes it into a phar: everything up to the end of the first
 * `__HALT_COMPILER();` (in any case), then ` ?>\r\n`. A stub without one has
 * nowhere for the manifest to start and is refused when the archive is flushed.
 */
static int PharCutStub(phl_phar *pPhar,const char *zStub,int nStub)
{
	static const char zHalt[] = "__HALT_COMPILER();";
	int i,nHalt = (int)sizeof(zHalt)-1;
	for( i = 0 ; i + nHalt <= nStub ; ++i ){
		if( SyStrnicmp(&zStub[i],zHalt,(sxu32)nHalt) == 0 ){
			break;
		}
	}
	if( i + nHalt > nStub ){
		return -1;
	}
	SyBlobReset(&pPhar->sStub);
	SyBlobAppend(&pPhar->sStub,zStub,(sxu32)(i + nHalt));
	SyBlobAppend(&pPhar->sStub," ?>\r\n",sizeof(" ?>\r\n")-1);
	return 0;
}
static int PharSetStubBytes(ph7_context *pCtx,phl_phar *pPhar,const char *zStub,int nStub)
{
	if( PharCutStub(pPhar,zStub,nStub) != 0 ){
		if( pPhar->iFormat == PHAR_FORMAT_PHAR ){
			return PH7_VmThrowException(pCtx,"PharException",
				"illegal stub for phar \"%.*s\" (__HALT_COMPILER(); is missing)",
				(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath));
		}
		return PH7_VmThrowException(pCtx,"PharException",
			"illegal stub for %s-based phar \"%.*s\"",
			pPhar->iFormat == PHAR_FORMAT_ZIP ? "zip" : "tar",
			(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath));
	}
	PharCommit(pPhar);
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/*
 * Phar::setStub(). php refuses on the archive before it looks at an argument
 * (read-only, then a data archive), and then parses twice: quietly as the
 * deprecated `(resource $stub, int $length)`, and failing that as exactly ONE
 * string -- so a string with a length is an ArgumentCountError, not a length.
 * The engine's own argument screen stands aside (see PharSelfCheckedMethods).
 */
static int vm_builtin_Phar_setStub(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar;
	const char *zStub;
	char zGiven[64];
	int nStub = 0,bStrict;
	if( PharRefuseWrite(pCtx,PHAR_RO_STUB) ){
		return PH7_OK;
	}
	pPhar = PharThis(pCtx);
	if( pPhar == 0 ){
		return PH7_OK;
	}
	if( pPhar->bData ){
		/* php refuses a stub on a plain archive: there is nowhere to put it. */
		return PH7_VmThrowException(pCtx,"UnexpectedValueException",
			"A Phar stub cannot be set in a plain %s archive",
			pPhar->iFormat == PHAR_FORMAT_ZIP ? "zip" : "tar");
	}
	bStrict = (pCtx->pArgMap && pCtx->pArgMap->bStrict) ? 1 : 0;
	if( (nArg == 1 || nArg == 2) && ph7_value_is_resource(apArg[0])
	 && (nArg == 1 || PharStubLengthArg(apArg[1],bStrict)) ){
		ph7_int64 nLen;
		io_private *pDev;
		SyBlob sStub;
		char zBuf[8192];
		int rc;
		if( nArg == 2 && ph7_value_is_null(apArg[1]) ){
			ph7_context_throw_error_format(pCtx,8192 /* E_DEPRECATED */,
				"Passing null to parameter #2 ($length) of type int is deprecated");
		}
		/* Read after the screen: the conversion rewrites the value in place. */
		nLen = nArg == 2 ? ph7_value_to_int64(apArg[1]) : -1;
		PH7_VmThrowError(pCtx->pVm,0,8192 /* E_DEPRECATED */,
			"Calling Phar::setStub(resource $stub, int $length) is deprecated");
		pDev = (io_private *)ph7_value_to_resource(apArg[0]);
		if( IO_PRIVATE_INVALID(pDev) ){
			return PH7_VmThrowException(pCtx,"UnexpectedValueException",
				"Cannot change stub, unable to read from input stream");
		}
		SyBlobInit(&sStub,&pCtx->pVm->sAllocator);
		for(;;){
			ph7_int64 nWant = (ph7_int64)sizeof(zBuf),nGot;
			if( nLen > 0 ){
				ph7_int64 nLeft = nLen - (ph7_int64)SyBlobLength(&sStub);
				if( nLeft <= 0 ){
					break;
				}
				if( nLeft < nWant ){
					nWant = nLeft;
				}
			}
			nGot = PH7_StreamRead(pDev,zBuf,nWant);
			if( nGot <= 0 ){
				break;
			}
			SyBlobAppend(&sStub,zBuf,(sxu32)nGot);
		}
		rc = PharSetStubBytes(pCtx,pPhar,(const char *)SyBlobData(&sStub),(int)SyBlobLength(&sStub));
		SyBlobRelease(&sStub);
		return rc;
	}
	if( nArg != 1 ){
		return PH7_VmThrowException(pCtx,"ArgumentCountError",
			"%s() expects exactly 1 argument, %d given",ph7_function_name(pCtx),nArg);
	}
	/* php's `S`: a string, or one that converts -- never an array, an object
	 * that cannot, or (under strict_types) anything but a string. */
	if( ph7_value_is_null(apArg[0]) ){
		if( bStrict ){
			return PH7_VmThrowException(pCtx,"TypeError",
				"%s(): Argument #1 ($stub) must be of type string, null given",ph7_function_name(pCtx));
		}
		ph7_context_throw_error_format(pCtx,8192 /* E_DEPRECATED */,
			"Passing null to parameter #1 ($stub) of type string is deprecated");
	}else if( ph7_value_is_array(apArg[0]) || PH7_ArgIsUnstringableObject(apArg[0])
	 || ph7_value_is_resource(apArg[0])
	 || (bStrict && !ph7_value_is_string(apArg[0])) ){
		return PH7_VmThrowException(pCtx,"TypeError",
			"%s(): Argument #1 ($stub) must be of type string, %s given",ph7_function_name(pCtx),
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven)));
	}
	{
		sxi32 rc = PH7_ValueToStringUV(pCtx,apArg[0],&zStub,&nStub);
		if( rc != PH7_OK ){
			return rc;
		}
	}
	if( ph7_value_is_null(apArg[0]) ){
		zStub = "";
		nStub = 0;
	}
	return PharSetStubBytes(pCtx,pPhar,zStub,nStub);
}
static int vm_builtin_Phar_setAlias(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar;
	const char *zAlias;
	int nAlias = 0;
	if( PharRefuseWrite(pCtx,PHAR_RO_WRITE) ){
		return PH7_OK;
	}
	pPhar = PharThis(pCtx);
	if( pPhar == 0 || nArg < 1 ){
		return PH7_OK;
	}
	if( pPhar->bData ){
		/* Before any alias is weighed: a data archive has nowhere to keep one. */
		return PH7_VmThrowException(pCtx,"UnexpectedValueException",
			"A Phar alias cannot be set in a plain %s archive",
			pPhar->iFormat == PHAR_FORMAT_TAR ? "tar" : "zip");
	}
	zAlias = ph7_value_to_string(apArg[0],&nAlias);
	if( (int)SyBlobLength(&pPhar->sAlias) != nAlias
	 || SyMemcmp(SyBlobData(&pPhar->sAlias),zAlias,(sxu32)nAlias) != 0 ){
		phl_phar *pHolder = PharAliasHolder(pCtx->pVm,zAlias,nAlias,pPhar);
		if( pHolder && PharFreeAlias(pHolder) != 0 ){
			return PH7_VmThrowException(pCtx,"PharException",
				"alias \"%.*s\" is already used for archive \"%.*s\" and cannot be used for other archives",
				nAlias,zAlias,(int)SyBlobLength(&pHolder->sPath),(const char *)SyBlobData(&pHolder->sPath));
		}
	}
	SyBlobReset(&pPhar->sAlias);
	SyBlobAppend(&pPhar->sAlias,zAlias,(sxu32)nAlias);
	pPhar->bTmpAlias = 0;
	PharCommit(pPhar);
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
static int vm_builtin_Phar_setMetadata(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar;
	if( PharRefuseWrite(pCtx,PHAR_RO_SETTING) ){
		return PH7_OK;
	}
	pPhar = PharThis(pCtx);
	if( pPhar == 0 || nArg < 1 ){
		return PH7_OK;
	}
	SyBlobReset(&pPhar->sMeta);
	PH7_VmSerializeValue(pCtx,apArg[0],&pPhar->sMeta);
	PharCommit(pPhar);
	ph7_result_null(pCtx);
	return PH7_OK;
}
static int vm_builtin_Phar_delMetadata(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar;
	SXUNUSED(nArg); SXUNUSED(apArg);
	if( PharRefuseWrite(pCtx,PHAR_RO_SETTING) ){
		return PH7_OK;
	}
	pPhar = PharThis(pCtx);
	if( pPhar ){
		SyBlobReset(&pPhar->sMeta);
		PharCommit(pPhar);
	}
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
static int vm_builtin_Phar_compressFiles(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar;
	phl_phar_ent *pEnt;
	sxi64 iComp;
	if( PharRefuseWrite(pCtx,PHAR_RO_COMPRESS) ){
		return PH7_OK;
	}
	pPhar = PharThis(pCtx);
	if( pPhar == 0 || nArg < 1 ){
		return PH7_OK;
	}
	iComp = ph7_value_to_int64(apArg[0]);
	if( iComp != PHAR_C_GZ && iComp != PHAR_C_NONE ){
		return PH7_VmThrowException(pCtx,"BadMethodCallException",
			"Cannot compress with Bzip2 compression, bz2 extension is not enabled");
	}
	for( pEnt = pPhar->pFirst ; pEnt ; pEnt = pEnt->pNext ){
		if( PharEntLoad(pPhar,pEnt) != 0 ){
			continue;
		}
		pEnt->nFlags = (pEnt->nFlags & ~(sxu32)PHAR_C_MASK) | (sxu32)iComp;
	}
	PharCommit(pPhar);
	ph7_result_null(pCtx);
	return PH7_OK;
}
static int vm_builtin_Phar_decompressFiles(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar;
	phl_phar_ent *pEnt;
	SXUNUSED(nArg); SXUNUSED(apArg);
	if( PharRefuseWrite(pCtx,PHAR_RO_COMPRESS) ){
		return PH7_OK;
	}
	pPhar = PharThis(pCtx);
	if( pPhar == 0 ){
		return PH7_OK;
	}
	for( pEnt = pPhar->pFirst ; pEnt ; pEnt = pEnt->pNext ){
		if( PharEntLoad(pPhar,pEnt) != 0 ){
			continue;
		}
		pEnt->nFlags &= ~(sxu32)PHAR_C_MASK;
	}
	PharCommit(pPhar);
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
static int vm_builtin_Phar_copy(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar;
	phl_phar_ent *pFrom;
	const char *zFrom,*zTo;
	int nFrom = 0,nTo = 0;
	if( PharRefuseWrite(pCtx,PHAR_RO_WRITE) ){
		return PH7_OK;
	}
	pPhar = PharThis(pCtx);
	if( pPhar == 0 || nArg < 2 ){
		return PH7_OK;
	}
	zFrom = ph7_value_to_string(apArg[0],&nFrom);
	zTo = ph7_value_to_string(apArg[1],&nTo);
	pFrom = PharFindEnt(pPhar,zFrom,nFrom);
	if( pFrom == 0 || PharEntLoad(pPhar,pFrom) != 0 ){
		return PH7_VmThrowException(pCtx,"UnexpectedValueException",
			"file \"%.*s\" does not exist in phar \"%.*s\"",nFrom,zFrom,
			(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath));
	}
	if( PharAddBytes(pCtx,pPhar,zTo,nTo,(const char *)SyBlobData(&pFrom->sData),
			(int)SyBlobLength(&pFrom->sData),0) == 0 ){
		PharCommit(pPhar);
	}
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/* php's buffering pair only decides WHEN the file is rewritten; every door here
 * rewrites at once, so these two are the no-ops php's own are for an archive
 * that is not being written. */
static int vm_builtin_Phar_startBuffering(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	ph7_result_null(pCtx);
	return PH7_OK;
}
static int vm_builtin_Phar_setSignatureAlgorithm(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar;
	sxi64 iAlgo;
	int iPrev;
	if( PharRefuseWrite(pCtx,PHAR_RO_WRITE) ){
		return PH7_OK;
	}
	pPhar = PharThis(pCtx);
	if( pPhar == 0 || nArg < 1 ){
		return PH7_OK;
	}
	iAlgo = ph7_value_to_int64(apArg[0]);
	if( iAlgo != PHAR_SIG_MD5 && iAlgo != PHAR_SIG_SHA1
	 && iAlgo != PHAR_SIG_SHA256 && iAlgo != PHAR_SIG_SHA512
#ifdef PH7_ENABLE_OPENSSL
	 && iAlgo != PHAR_SIG_OPENSSL && iAlgo != PHAR_SIG_OPENSSL_SHA256
	 && iAlgo != PHAR_SIG_OPENSSL_SHA512
#endif
	  ){
		/* A build with no crypto refuses the three OpenSSL numbers here, which
		 * is what php's own no-ext/openssl build does with them. */
		return PH7_VmThrowException(pCtx,"UnexpectedValueException",
			"Unknown signature algorithm specified");
	}
	iPrev = pPhar->iSigType;
	pPhar->iSigType = (int)iAlgo;
#ifdef PH7_ENABLE_OPENSSL
	SyBlobReset(&pPhar->sPrivKey);
	if( nArg > 1 && !ph7_value_is_null(apArg[1]) ){
		int nKey = 0;
		const char *zKey = ph7_value_to_string(apArg[1],&nKey);
		if( zKey && nKey > 0 ){
			SyBlobAppend(&pPhar->sPrivKey,zKey,(sxu32)nKey);
		}
	}
	if( (iAlgo == PHAR_SIG_OPENSSL || iAlgo == PHAR_SIG_OPENSSL_SHA256
	  || iAlgo == PHAR_SIG_OPENSSL_SHA512) && SyBlobLength(&pPhar->sPrivKey) < 1 ){
		/* php's own sentence for "you asked for an openssl signature and gave
		 * me nothing to sign with". */
		pPhar->iSigType = iPrev;
		return PH7_VmThrowException(pCtx,"PharException",
			"phar error: unable to write signature: unable to write to phar \"%.*s\" with requested openssl signature",
			(int)SyBlobLength(&pPhar->sPath),(const char *)SyBlobData(&pPhar->sPath));
	}
#endif
	if( PharCommit(pPhar) != 0 ){
#ifdef PH7_ENABLE_OPENSSL
		if( iAlgo == PHAR_SIG_OPENSSL || iAlgo == PHAR_SIG_OPENSSL_SHA256
		 || iAlgo == PHAR_SIG_OPENSSL_SHA512 ){
			/* The only way the writer refuses an archive it was going to write
			 * anyway: the key parsed as nothing. php says so in its own words. */
			pPhar->iSigType = iPrev;
			SyBlobReset(&pPhar->sPrivKey);
			return PH7_VmThrowException(pCtx,"PharException",
				"phar error: unable to write signature: unable to process private key");
		}
#endif
	}
	ph7_result_null(pCtx);
	return PH7_OK;
}
/* ---- the statics ---- */
static int vm_builtin_Phar_apiVersion(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	ph7_result_string(pCtx,PHAR_API_STRING,-1);
	return PH7_OK;
}
static int vm_builtin_Phar_canCompress(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	sxi64 iComp = nArg > 0 ? ph7_value_to_int64(apArg[0]) : 0;
#ifdef PH7_ENABLE_ZLIB
	int bGz = 1;
#else
	int bGz = 0;
#endif
	/* php answers for the build it is: BZ2 is false here, exactly as it is in a
	 * php compiled without ext/bz2. */
	if( iComp == PHAR_C_BZ2 ){
		ph7_result_bool(pCtx,0);
	}else if( iComp == PHAR_C_GZ || iComp == 0 ){
		ph7_result_bool(pCtx,bGz);
	}else{
		ph7_result_bool(pCtx,0);
	}
	return PH7_OK;
}
static int vm_builtin_Phar_canWrite(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	ph7_result_bool(pCtx,!PharReadonly(pCtx->pVm));
	return PH7_OK;
}
static int vm_builtin_Phar_getSupportedCompression(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_value *pArray = ph7_context_new_array(pCtx);
	ph7_value *pVal = ph7_context_new_scalar(pCtx);
	SXUNUSED(nArg); SXUNUSED(apArg);
	if( pArray == 0 || pVal == 0 ){
		return PH7_OK;
	}
#ifdef PH7_ENABLE_ZLIB
	ph7_value_string(pVal,"GZ",-1);
	ph7_array_add_elem(pArray,0,pVal);
#endif
	ph7_result_value(pCtx,pArray);
	ph7_context_release_value(pCtx,pVal);
	return PH7_OK;
}
static int vm_builtin_Phar_getSupportedSignatures(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	/* What the BUILD can do, which is php's own answer here: a php with no
	 * ext/openssl lists four and this engine did too until it linked one. */
	static const char * const azSig[] = { "MD5", "SHA-1", "SHA-256", "SHA-512"
#ifdef PH7_ENABLE_OPENSSL
		, "OpenSSL", "OpenSSL_SHA256", "OpenSSL_SHA512"
#endif
	};
	ph7_value *pArray = ph7_context_new_array(pCtx);
	ph7_value *pVal = ph7_context_new_scalar(pCtx);
	sxu32 i;
	SXUNUSED(nArg); SXUNUSED(apArg);
	if( pArray == 0 || pVal == 0 ){
		return PH7_OK;
	}
	for( i = 0 ; i < SX_ARRAYSIZE(azSig) ; ++i ){
		ph7_value_reset_string_cursor(pVal);
		ph7_value_string(pVal,azSig[i],-1);
		ph7_array_add_elem(pArray,0,pVal);
	}
	ph7_result_value(pCtx,pArray);
	ph7_context_release_value(pCtx,pVal);
	return PH7_OK;
}
static int vm_builtin_Phar_createDefaultStub(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SyBlob sStub;
	SXUNUSED(nArg); SXUNUSED(apArg);
	SyBlobInit(&sStub,&pCtx->pVm->sAllocator);
	PharDefaultStub(&sStub);
	ph7_result_string(pCtx,(const char *)SyBlobData(&sStub),(int)SyBlobLength(&sStub));
	SyBlobRelease(&sStub);
	return PH7_OK;
}
/*
 * `Phar::isValidPharFilename()`: whether php would treat this NAME as an
 * archive. Two rules, and they are not each other's mirror:
 *
 *   - an EXECUTABLE archive's name must carry `.phar` -- spelled in lower case,
 *     which is why `a.PHAR` is not one -- and its directory part, if it has
 *     one, must be absolute or dot-relative (`dir/b.phar` is refused where
 *     `./b.phar` and `/tmp/b.phar` are taken);
 *   - a DATA archive's name is anything with an extension that is NOT `.phar`.
 *     php does not screen WHICH extension: `a.txt` is a valid PharData name and
 *     the format is decided by what the file turns out to hold -- but a name
 *     with no extension at all (`phar`) is refused.
 */
static int vm_builtin_Phar_isValidPharFilename(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *z;
	int n = 0,i,iSlash = -1,bExec = 1,bPhar = 0,bDot = 0;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	z = ph7_value_to_string(apArg[0],&n);
	if( nArg > 1 ){
		bExec = ph7_value_to_bool(apArg[1]);
	}
	while( n > 0 && (z[n-1] == '/' || z[n-1] == '\\') ){
		n--;   /* php tolerates a trailing separator */
	}
	for( i = 0 ; i < n ; ++i ){
		if( z[i] == '/' || z[i] == '\\' ){
			iSlash = i;
		}
	}
	/* `.phar` has to sit BEHIND something: a name that is only the extension
	 * names no archive. */
	for( i = iSlash + 2 ; i + 5 <= n ; ++i ){
		if( SyMemcmp(&z[i],".phar",5) == 0 ){
			bPhar = 1;
			break;
		}
	}
	for( i = iSlash + 2 ; i < n ; ++i ){
		if( z[i] == '.' ){
			bDot = 1;
			break;
		}
	}
	if( bExec ){
		/* A directory part php will not resolve: only an absolute path or one
		 * that starts at `.` names a file it can create. */
		if( iSlash > 0 && !(z[0] == '/' || z[0] == '\\' || z[0] == '.'
#ifdef __WINNT__
			|| (n > 2 && z[1] == ':')
#endif
			) ){
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		ph7_result_bool(pCtx,bPhar);
		return PH7_OK;
	}
	/* A data archive's name is a bare one or a dot-relative one -- php answers
	 * false for an absolute path here, where it answers true for an executable
	 * archive's. */
	if( iSlash >= 0 && z[0] != '.' ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	ph7_result_bool(pCtx,bDot && !bPhar);
	return PH7_OK;
}
/*
 * `Phar::mapPhar()` -- what every executable archive's stub calls. It opens the
 * archive the RUNNING script is, registers its alias, and from then on
 * `phar://<alias>/entry` names an entry inside it.
 */
static int PharFileHalted(ph7_vm *pVm,const SyString *pFile);
static int vm_builtin_Phar_mapPhar(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	phl_phar *pPhar;
	SyString *pFile;
	const char *zErr;
	pFile = (SyString *)SySetPeek(&pVm->aFiles);
	if( pFile == 0 || pFile->nByte < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_VmThrowException(pCtx,"PharException",
			"Cannot call mapPhar() from outside a phar archive");
	}
	if( PharFindByPath(pVm,pFile->zString,(int)pFile->nByte) == 0 && !PharFileHalted(pVm,pFile) ){
		/* php asks for the running file's __COMPILER_HALT_OFFSET__ before
		 * it reads a byte of it. */
		ph7_result_bool(pCtx,0);
		return PH7_VmThrowException(pCtx,"PharException",
			"__HALT_COMPILER(); must be declared in a phar");
	}
	pPhar = PharOpenPath(pVm,pFile->zString,(int)pFile->nByte,&zErr);
	if( pPhar == 0 ){
		ph7_result_bool(pCtx,0);
		if( PharWholeSentence(zErr) ){
			return PH7_VmThrowException(pCtx,"PharException","%s",zErr);
		}
		return PH7_VmThrowException(pCtx,"PharException",
			"internal corruption of phar \"%z\" (%s)",pFile,zErr ? zErr : "not a phar archive");
	}
	if( nArg > 0 && !ph7_value_is_null(apArg[0]) ){
		int nAlias = 0;
		const char *zAlias = ph7_value_to_string(apArg[0],&nAlias);
		SyBlobReset(&pPhar->sAlias);
		SyBlobAppend(&pPhar->sAlias,zAlias,(sxu32)nAlias);
		pPhar->bTmpAlias = !pPhar->bAliasFromManifest;
	}
	/* `Phar::running()` answers this from here on. */
	SyBlobReset(&pVm->sPharRunning);
	SyBlobAppend(&pVm->sPharRunning,SyBlobData(&pPhar->sPath),SyBlobLength(&pPhar->sPath));
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/* Did this file's compile find `__halt_compiler();`? php asks its per-file
 * __COMPILER_HALT_OFFSET__ constant. */
static int PharFileHalted(ph7_vm *pVm,const SyString *pFile)
{
	const char *z = (const char *)SyBlobData(&pVm->sHaltFiles);
	sxu32 n = SyBlobLength(&pVm->sHaltFiles),i = 0;
	while( i < n ){
		sxu32 nPath = (sxu32)SyStrlen(&z[i]);
		if( nPath == pFile->nByte && SyMemcmp(&z[i],pFile->zString,nPath) == 0 ){
			return 1;
		}
		i += nPath + 1;
	}
	return 0;
}
/* ---- Phar::webPhar()'s web half ---- */
/* Phar::mungServer()'s names, as bits of ph7_vm.iPharMung (its own order). */
#define PHAR_MUNG_PHP_SELF        1
#define PHAR_MUNG_REQUEST_URI     2
#define PHAR_MUNG_SCRIPT_NAME     4
#define PHAR_MUNG_SCRIPT_FILENAME 8
/* What php's front controller does with an entry: run it, highlight it, send it. */
#define PHAR_WEB_PHP   0
#define PHAR_WEB_PHPS  1
#define PHAR_WEB_OTHER 2
static ph7_value * PharServerArr(ph7_vm *pVm)
{
	ph7_value *pArr = PH7_VmExtractSuper(pVm,"_SERVER",sizeof("_SERVER")-1);
	return pArr && ph7_value_is_array(pArr) ? pArr : 0;
}
/* $_SERVER[zKey] when it is a string, copied into pOut (NUL-terminated); 0 if not. */
static int PharServerGet(ph7_vm *pVm,const char *zKey,SyBlob *pOut)
{
	ph7_value *pArr = PharServerArr(pVm),*pVal;
	const char *z;
	int n = 0;
	SyBlobReset(pOut);
	if( pArr == 0 || (pVal = ph7_array_fetch(pArr,zKey,-1)) == 0 || !ph7_value_is_string(pVal) ){
		return 0;
	}
	z = ph7_value_to_string(pVal,&n);
	SyBlobAppend(pOut,z,(sxu32)n);
	SyBlobNullAppend(pOut);
	return 1;
}
static void PharServerSet(ph7_vm *pVm,const char *zKey,const char *z,int n)
{
	ph7_value *pArr = PharServerArr(pVm);
	ph7_value sVal;
	if( pArr == 0 ){
		return;
	}
	PH7_MemObjInit(pVm,&sVal);
	ph7_value_string(&sVal,z,n);
	ph7_array_add_strkey_elem(pArr,zKey,&sVal);
	PH7_MemObjRelease(&sVal);
}
/* $_SERVER[zKey] becomes z, and its old value goes to $_SERVER[zSaved]. */
static void PharServerSwap(ph7_vm *pVm,const char *zKey,const char *zSaved,SyBlob *pOld,
	const char *z,int n)
{
	PharServerSet(pVm,zKey,z,n);
	PharServerSet(pVm,zSaved,(const char *)SyBlobData(pOld),(int)SyBlobLength(pOld));
}
/*
 * php's phar_mung_server_vars: the $_SERVER entries that would name the archive
 * name its entry instead, each old value kept under a PHAR_ name. PATH_INFO and
 * PATH_TRANSLATED always (PATH_INFO keeps php's byte count, the length of what
 * followed the entry in the request); the other four only as mungServer() asked.
 * zBase is the request's spelling of the archive (up to its name's end).
 */
static void PharWebMung(ph7_vm *pVm,const char *zFname,int nFname,const char *zEntry,int nEntry,
	const char *zBase,int nBase,int nRu)
{
	SyBlob sOld,sNew;
	const char *z;
	int n;
	SyBlobInit(&sOld,&pVm->sAllocator);
	SyBlobInit(&sNew,&pVm->sAllocator);
	SyBlobAppend(&sNew,"phar://",sizeof("phar://")-1);
	SyBlobAppend(&sNew,zFname,(sxu32)nFname);
	SyBlobAppend(&sNew,zEntry,(sxu32)nEntry);
	if( PharServerGet(pVm,"PATH_INFO",&sOld) ){
		z = (const char *)SyBlobData(&sOld);
		n = (int)SyBlobLength(&sOld);
		if( n > nEntry && SyMemcmp(z,zEntry,(sxu32)nEntry) == 0 ){
			int nKeep = nRu < n - nEntry ? nRu : n - nEntry;
			PharServerSwap(pVm,"PATH_INFO","PHAR_PATH_INFO",&sOld,&z[nEntry],nKeep);
		}
	}
	if( PharServerGet(pVm,"PATH_TRANSLATED",&sOld) ){
		PharServerSwap(pVm,"PATH_TRANSLATED","PHAR_PATH_TRANSLATED",&sOld,
			(const char *)SyBlobData(&sNew),(int)SyBlobLength(&sNew));
	}
	if( (pVm->iPharMung & PHAR_MUNG_REQUEST_URI) && PharServerGet(pVm,"REQUEST_URI",&sOld) ){
		z = (const char *)SyBlobData(&sOld);
		n = (int)SyBlobLength(&sOld);
		if( n > nBase && SyMemcmp(z,zBase,(sxu32)nBase) == 0 ){
			PharServerSwap(pVm,"REQUEST_URI","PHAR_REQUEST_URI",&sOld,&z[nBase],n - nBase);
		}
	}
	if( (pVm->iPharMung & PHAR_MUNG_PHP_SELF) && PharServerGet(pVm,"PHP_SELF",&sOld) ){
		z = (const char *)SyBlobData(&sOld);
		n = (int)SyBlobLength(&sOld);
		if( n > nBase && SyMemcmp(z,zBase,(sxu32)nBase) == 0 ){
			PharServerSwap(pVm,"PHP_SELF","PHAR_PHP_SELF",&sOld,&z[nBase],n - nBase);
		}
	}
	if( (pVm->iPharMung & PHAR_MUNG_SCRIPT_NAME) && PharServerGet(pVm,"SCRIPT_NAME",&sOld) ){
		PharServerSwap(pVm,"SCRIPT_NAME","PHAR_SCRIPT_NAME",&sOld,zEntry,nEntry);
	}
	if( (pVm->iPharMung & PHAR_MUNG_SCRIPT_FILENAME) && PharServerGet(pVm,"SCRIPT_FILENAME",&sOld) ){
		PharServerSwap(pVm,"SCRIPT_FILENAME","PHAR_SCRIPT_FILENAME",&sOld,
			(const char *)SyBlobData(&sNew),(int)SyBlobLength(&sNew));
	}
	SyBlobRelease(&sNew);
	SyBlobRelease(&sOld);
}
/* The entry a request names (phar_get_entry_info): php's path screen, which
 * drops a leading `/` and ends the name at a `?`, then the manifest row. With
 * bSecurity the archive's magic `.phar` directory is off limits. */
static phl_phar_ent * PharWebEnt(phl_phar *pPhar,const char *z,int n,int bSecurity)
{
	int bDir = n > 0 && z[n-1] == '/';
	if( (bSecurity && PharIsMagicName(z,n)) || n < 1 || PharPathCheck(&z,&n) != 0 ){
		return 0;
	}
	if( bDir ){
		if( n <= 1 ){
			return 0;
		}
		n--;
	}
	return PharEntByName(pPhar,z,(sxu32)n);
}
static int PharStrEq(const char *zA,const char *zB)
{
	sxu32 n = (sxu32)SyStrlen(zB);
	return SyStrlen(zA) == n && SyMemcmp(zA,zB,n) == 0;
}
/* A C string's last `c`, or 0. */
static char * PharStrRChr(char *z,char c)
{
	char *zLast = 0;
	for( ; *z ; ++z ){
		if( *z == c ){
			zLast = z;
		}
	}
	return zLast;
}
/*
 * php's phar_postprocess_ru_web: `/blah.phar/path/to/file.php/extra/stuff` runs
 * path/to/file.php. Trailing segments come off the entry until what is left is
 * a manifest row; *pnEntry shrinks to it and *pnRu is the length of what came
 * off. zEntry is NUL-terminated and is written to, as php's own walk does.
 */
static void PharWebSplitRu(phl_phar *pPhar,char *zEntry,int *pnEntry,int *pnRu)
{
	char *e = zEntry + 1,*u = 0,*u1,*saveu = 0;
	int e_len = *pnEntry - 1,u_len = 0;
	for(;;){
		if( PharEntByName(pPhar,e,(sxu32)e_len) ){
			if( u ){
				++u_len;
				u[0] = 0;
			}
			*pnRu = u_len;
			*pnEntry = e_len + 1;
			return;
		}
		if( u ){
			u1 = PharStrRChr(e,'/');
			u[0] = '/';
			saveu = u;
			e_len += u_len + 1;
			u = u1;
			if( u == 0 ){
				return;
			}
		}else{
			u = PharStrRChr(e,'/');
			if( u == 0 ){
				if( saveu ){
					saveu[0] = '/';
				}
				return;
			}
		}
		u[0] = 0;
		u_len = (int)SyStrlen(u + 1);
		e_len -= u_len + 1;
	}
}
/* php's front-controller mime table (PHAR_SET_MIME in phar.c). */
static int PharWebMime(const char *zEntry,const char **pzMime)
{
	static const struct { const char *zExt,*zMime; int iCode; } aMime[] = {
		{ "phps","text/html",PHAR_WEB_PHPS }, { "c","text/plain",PHAR_WEB_OTHER },
		{ "cc","text/plain",PHAR_WEB_OTHER }, { "cpp","text/plain",PHAR_WEB_OTHER },
		{ "c++","text/plain",PHAR_WEB_OTHER }, { "dtd","text/plain",PHAR_WEB_OTHER },
		{ "h","text/plain",PHAR_WEB_OTHER }, { "log","text/plain",PHAR_WEB_OTHER },
		{ "rng","text/plain",PHAR_WEB_OTHER }, { "txt","text/plain",PHAR_WEB_OTHER },
		{ "xsd","text/plain",PHAR_WEB_OTHER }, { "php","",PHAR_WEB_PHP },
		{ "inc","",PHAR_WEB_PHP }, { "avi","video/avi",PHAR_WEB_OTHER },
		{ "bmp","image/bmp",PHAR_WEB_OTHER }, { "css","text/css",PHAR_WEB_OTHER },
		{ "gif","image/gif",PHAR_WEB_OTHER }, { "htm","text/html",PHAR_WEB_OTHER },
		{ "html","text/html",PHAR_WEB_OTHER }, { "htmls","text/html",PHAR_WEB_OTHER },
		{ "ico","image/x-ico",PHAR_WEB_OTHER }, { "jpe","image/jpeg",PHAR_WEB_OTHER },
		{ "jpg","image/jpeg",PHAR_WEB_OTHER }, { "jpeg","image/jpeg",PHAR_WEB_OTHER },
		{ "js","application/x-javascript",PHAR_WEB_OTHER }, { "midi","audio/midi",PHAR_WEB_OTHER },
		{ "mid","audio/midi",PHAR_WEB_OTHER }, { "mod","audio/mod",PHAR_WEB_OTHER },
		{ "mov","movie/quicktime",PHAR_WEB_OTHER }, { "mp3","audio/mp3",PHAR_WEB_OTHER },
		{ "mpg","video/mpeg",PHAR_WEB_OTHER }, { "mpeg","video/mpeg",PHAR_WEB_OTHER },
		{ "pdf","application/pdf",PHAR_WEB_OTHER }, { "png","image/png",PHAR_WEB_OTHER },
		{ "swf","application/shockwave-flash",PHAR_WEB_OTHER }, { "tif","image/tiff",PHAR_WEB_OTHER },
		{ "tiff","image/tiff",PHAR_WEB_OTHER }, { "wav","audio/wav",PHAR_WEB_OTHER },
		{ "xbm","image/xbm",PHAR_WEB_OTHER }, { "xml","text/xml",PHAR_WEB_OTHER },
	};
	const char *zExt = PharStrRChr((char *)zEntry,'.');
	sxu32 i;
	if( zExt == 0 ){
		*pzMime = "text/plain";
		return PHAR_WEB_OTHER;
	}
	++zExt;
	for( i = 0 ; i < SX_ARRAYSIZE(aMime) ; ++i ){
		if( PharStrEq(zExt,aMime[i].zExt) ){
			*pzMime = aMime[i].zMime;
			return aMime[i].iCode;
		}
	}
	*pzMime = "application/octet-stream";
	return PHAR_WEB_OTHER;
}
/* Every answer the front controller gives ends the request, as php's bailout does. */
static int PharWebHalt(ph7_context *pCtx)
{
	pCtx->pVm->bHaltRequested = 1;
	return PH7_ABORT;
}
/* Run an entry as the request's script: php's require of its phar:// url. */
static int PharWebRun(ph7_context *pCtx,const char *zFname,int nFname,const char *zEntry,int nEntry)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_value sArg,*apArg[1];
	SyBlob sUrl;
	int rc;
	SyBlobInit(&sUrl,&pVm->sAllocator);
	SyBlobAppend(&sUrl,"phar://",sizeof("phar://")-1);
	SyBlobAppend(&sUrl,zFname,(sxu32)nFname);
	if( nEntry < 1 || zEntry[0] != '/' ){
		SyBlobAppend(&sUrl,"/",1);
	}
	SyBlobAppend(&sUrl,zEntry,(sxu32)nEntry);
	PH7_MemObjInit(pVm,&sArg);
	ph7_value_string(&sArg,(const char *)SyBlobData(&sUrl),(int)SyBlobLength(&sUrl));
	SyBlobRelease(&sUrl);
	apArg[0] = &sArg;
	rc = vm_builtin_require_once(pCtx,1,apArg);
	PH7_MemObjRelease(&sArg);
	if( rc == PH7_EXCEPTION ){
		return rc;
	}
	return PharWebHalt(pCtx);
}
/* php's phar_do_404: the archive's own not-found script when it names one
 * that exists, else php's page. */
static int PharWeb404(ph7_context *pCtx,phl_phar *pPhar,const char *zFname,int nFname,
	int nArg,ph7_value **apArg)
{
	static const char zPage[] = "<html>\n <head>\n  <title>File Not Found</title>\n </head>\n"
		" <body>\n  <h1>404 - File Not Found</h1>\n </body>\n</html>";
	if( nArg > 2 && ph7_value_is_string(apArg[2]) ){
		int n404 = 0;
		const char *z404 = ph7_value_to_string(apArg[2],&n404);
		if( n404 > 0 && PharWebEnt(pPhar,z404,n404,1) ){
			return PharWebRun(pCtx,zFname,nFname,z404,n404);
		}
	}
	PH7_VmSetStatusLine(pCtx->pVm,"HTTP/1.0 404 Not Found",sizeof("HTTP/1.0 404 Not Found")-1);
	ph7_context_output(pCtx,zPage,(int)sizeof(zPage)-1);
	return PharWebHalt(pCtx);
}
/*
 * The request half of webPhar() (php's not-CGI route, the built-in server's):
 * the entry is whatever of the request's URI follows the running archive's
 * name. A rewrite callback may replace it (or refuse it: false or true is
 * php's 403); an empty one is a 301 to the index; trailing segments past a
 * real entry are its PATH_INFO; a missing entry is the 404. The entry is then
 * run as PHP, or sent with its mime type -- the caller's table first, then
 * php's own.
 */
static int PharWebServe(ph7_context *pCtx,phl_phar *pPhar,SyString *pFile,int nArg,ph7_value **apArg)
{
	static const char * const azMethod[] = { "GET","POST","DELETE","HEAD","OPTIONS","PATCH","PUT" };
	ph7_vm *pVm = pCtx->pVm;
	SyBlob sUri,sFname,sEntry,sTmp;
	const char *zUri,*zFname,*zBase,*zMime = 0;
	char *zEntry;
	int nUri,nFname,nBase,iPt,nEntry,nRu = 0,iCode = PHAR_WEB_OTHER,rc = PH7_OK,i;
	phl_phar_ent *pEnt;
	SyBlobInit(&sUri,&pVm->sAllocator);
	SyBlobInit(&sFname,&pVm->sAllocator);
	SyBlobInit(&sEntry,&pVm->sAllocator);
	SyBlobInit(&sTmp,&pVm->sAllocator);
	if( !PharServerGet(pVm,"REQUEST_METHOD",&sTmp) ){
		goto done;
	}
	for( i = 0 ; i < (int)SX_ARRAYSIZE(azMethod) ; ++i ){
		if( PharStrEq((const char *)SyBlobData(&sTmp),azMethod[i]) ){
			break;
		}
	}
	if( i == (int)SX_ARRAYSIZE(azMethod) || !PharServerGet(pVm,"REQUEST_URI",&sUri) ){
		goto done;
	}
	zUri = (const char *)SyBlobData(&sUri);
	nUri = (int)SyBlobLength(&sUri);
	SyBlobAppend(&sFname,pFile->zString,pFile->nByte);
	SyBlobNullAppend(&sFname);
	zFname = (const char *)SyBlobData(&sFname);
	nFname = (int)pFile->nByte;
#ifdef __WINNT__
	for( i = 0 ; i < nFname ; ++i ){
		if( zFname[i] == '\\' ){
			((char *)zFname)[i] = '/';
		}
	}
#endif
	for( i = nFname ; i > 0 && zFname[i-1] != '/' ; --i ){}
	zBase = &zFname[i];
	nBase = nFname - i;
	/* The archive's name as the request spells it. */
	for( iPt = 0 ; iPt + nBase <= nUri ; ++iPt ){
		if( SyMemcmp(&zUri[iPt],zBase,(sxu32)nBase) == 0 ){
			break;
		}
	}
	if( nBase < 1 || iPt + nBase > nUri ){
		goto done;
	}
	SyBlobAppend(&sEntry,&zUri[iPt + nBase],(sxu32)(nUri - iPt - nBase));
	if( nArg > 4 && !ph7_value_is_null(apArg[4]) ){
		ph7_value sE,sRet,*apE[1];
		PH7_MemObjInit(pVm,&sE);
		PH7_MemObjInit(pVm,&sRet);
		ph7_value_string(&sE,(const char *)SyBlobData(&sEntry),(int)SyBlobLength(&sEntry));
		apE[0] = &sE;
		rc = PH7_VmCallUserFunction(pVm,apArg[4],1,apE,&sRet);
		PH7_MemObjRelease(&sE);
		if( PH7_CALLBACK_UNWOUND(rc) ){
			PH7_MemObjRelease(&sRet);
			goto done;
		}
		if( ph7_value_is_string(&sRet) ){
			int nNew = 0;
			const char *zNew = ph7_value_to_string(&sRet,&nNew);
			SyBlobReset(&sEntry);
			SyBlobAppend(&sEntry,zNew,(sxu32)nNew);
		}else if( ph7_value_is_bool(&sRet) ){
			static const char zPage[] = "<html>\n <head>\n  <title>Access Denied</title>\n </head>\n"
				" <body>\n  <h1>403 - File Access Denied</h1>\n </body>\n</html>";
			PH7_MemObjRelease(&sRet);
			PH7_VmSetStatusLine(pVm,"HTTP/1.0 403 Access Denied",sizeof("HTTP/1.0 403 Access Denied")-1);
			ph7_context_output(pCtx,zPage,(int)sizeof(zPage)-1);
			rc = PharWebHalt(pCtx);
			goto done;
		}else{
			PH7_MemObjRelease(&sRet);
			rc = PH7_VmThrowException(pCtx,"PharException",
				"phar error: rewrite callback must return a string or false");
			goto done;
		}
		PH7_MemObjRelease(&sRet);
	}
	SyBlobNullAppend(&sEntry);
	zEntry = (char *)SyBlobData(&sEntry);
	nEntry = (int)SyBlobLength(&sEntry);
	if( nEntry > 0 ){
		PharWebSplitRu(pPhar,zEntry,&nEntry,&nRu);
	}
	if( nEntry == 0 || (nEntry == 1 && zEntry[0] == '/') ){
		/* The archive itself: a 301 to its index. */
		SyBlob sIndex,sLoc;
		const char *zIndex = "/index.php";
		int nIndex = (int)sizeof("/index.php")-1,nLoc;
		SyBlobInit(&sIndex,&pVm->sAllocator);
		if( nArg > 1 && ph7_value_is_string(apArg[1]) ){
			int n = 0;
			const char *z = ph7_value_to_string(apArg[1],&n);
			if( n > 0 ){
				if( z[0] != '/' ){
					SyBlobAppend(&sIndex,"/",1);
				}
				SyBlobAppend(&sIndex,z,(sxu32)n);
				zIndex = (const char *)SyBlobData(&sIndex);
				nIndex = (int)SyBlobLength(&sIndex);
			}
		}
		if( PharWebEnt(pPhar,zIndex,nIndex,0) == 0 ){
			rc = PharWeb404(pCtx,pPhar,zFname,nFname,nArg,apArg);
			SyBlobRelease(&sIndex);
			goto done;
		}
		/* php cuts the request at the archive name's position plus the length
		 * of the archive's FULL path, which is past the end unless the request
		 * is the longer of the two. */
		nLoc = nUri;
		if( iPt + nFname < nUri ){
			nLoc = iPt + nFname;
		}
		SyBlobInit(&sLoc,&pVm->sAllocator);
		SyBlobAppend(&sLoc,zUri,(sxu32)nLoc);
		if( nLoc > 0 && zUri[nLoc-1] == '/' ){
			SyBlobAppend(&sLoc,zIndex + 1,(sxu32)(nIndex - 1));
		}else{
			SyBlobAppend(&sLoc,zIndex,(sxu32)nIndex);
		}
		PH7_VmSetStatusLine(pVm,"HTTP/1.1 301 Moved Permanently",sizeof("HTTP/1.1 301 Moved Permanently")-1);
		PH7_VmSetResponseHeader(pVm,"Location",(const char *)SyBlobData(&sLoc),SyBlobLength(&sLoc));
		SyBlobRelease(&sLoc);
		SyBlobRelease(&sIndex);
		rc = PharWebHalt(pCtx);
		goto done;
	}
	pEnt = PharWebEnt(pPhar,zEntry,nEntry,0);
	if( pEnt == 0 ){
		rc = PharWeb404(pCtx,pPhar,zFname,nFname,nArg,apArg);
		goto done;
	}
	if( nArg > 3 && ph7_value_is_array(apArg[3]) && ph7_array_count(apArg[3]) > 0 ){
		const char *zExt = PharStrRChr(zEntry,'.');
		ph7_value *pVal;
		if( zExt && (pVal = ph7_array_fetch(apArg[3],zExt + 1,-1)) != 0 ){
			if( ph7_value_is_int(pVal) ){
				sxi64 iVal = ph7_value_to_int64(pVal);
				if( iVal != PHAR_WEB_PHP && iVal != PHAR_WEB_PHPS ){
					rc = PH7_VmThrowException(pCtx,"PharException",
						"Unknown mime type specifier used, only Phar::PHP, Phar::PHPS and a mime type string are allowed");
					goto done;
				}
				zMime = "";
				iCode = (int)iVal;
			}else if( ph7_value_is_string(pVal) ){
				int n = 0;
				SyBlobReset(&sTmp);
				zMime = ph7_value_to_string(pVal,&n);
				SyBlobAppend(&sTmp,zMime,(sxu32)n);
				SyBlobNullAppend(&sTmp);
				zMime = (const char *)SyBlobData(&sTmp);
				iCode = PHAR_WEB_OTHER;
			}else{
				rc = PH7_VmThrowException(pCtx,"PharException",
					"Unknown mime type specifier used (not a string or int), only Phar::PHP, Phar::PHPS and a mime type string are allowed");
				goto done;
			}
		}
	}
	if( zMime == 0 ){
		iCode = PharWebMime(zEntry,&zMime);
	}
	if( iCode == PHAR_WEB_PHP ){
		if( pVm->iServerJit ){
			/* php rewrites $_SERVER only if compiled code has named it by now. */
			PharWebMung(pVm,zFname,nFname,zEntry,nEntry,zUri,iPt + nBase,nRu);
		}
		rc = PharWebRun(pCtx,zFname,nFname,zEntry,nEntry);
		goto done;
	}
	if( iCode == PHAR_WEB_PHPS ){
		/* php's highlight_file() of the entry's phar:// url, under the response's
		 * default type and with no length of its own, and the request ends. */
		if( PharEntLoad(pPhar,pEnt) == 0
		 && !PH7_HighlightFileOut(pCtx,(const unsigned char *)SyBlobData(&pEnt->sData),
				SyBlobLength(&pEnt->sData),FALSE) ){
			rc = PH7_ContextMemoryError(pCtx);
			goto done;
		}
		rc = PharWebHalt(pCtx);
		goto done;
	}
	/* Sent as it is. */
	if( PharEntLoad(pPhar,pEnt) == 0 ){
		char zLen[32];
		SyBlob sType;
		SyBlobInit(&sType,&pVm->sAllocator);
		SyBlobAppend(&sType,zMime,(sxu32)SyStrlen(zMime));
		PH7_VmSetResponseHeader(pVm,"Content-type",(const char *)SyBlobData(&sType),SyBlobLength(&sType));
		SyBlobRelease(&sType);
		SyBufferFormat(zLen,sizeof(zLen),"%u",(unsigned int)SyBlobLength(&pEnt->sData));
		PH7_VmSetResponseHeader(pVm,"Content-length",zLen,(sxu32)SyStrlen(zLen));
		ph7_context_output(pCtx,(const char *)SyBlobData(&pEnt->sData),(int)SyBlobLength(&pEnt->sData));
	}
	rc = PharWebHalt(pCtx);
done:
	SyBlobRelease(&sTmp);
	SyBlobRelease(&sEntry);
	SyBlobRelease(&sFname);
	SyBlobRelease(&sUri);
	return rc;
}
/*
 * `Phar::webPhar()` -- the web front controller an archive's stub calls. php
 * first opens the archive the running script is (phar_open_executed_filename,
 * as mapPhar() does) and is refused in the opener's words; with no web request
 * to answer, as under the CLI, it then returns. Under a web request it answers
 * it (PharWebServe).
 */
static int vm_builtin_Phar_webPhar(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	SyString *pFile = (SyString *)SySetPeek(&pVm->aFiles);
	phl_phar *pPhar;
	const char *zErr = 0;
	ph7_result_null(pCtx);
	if( nArg > 4 && !ph7_value_is_null(apArg[4]) ){
		/* php's argument parser refuses a rewrite callback before anything. */
		sxi32 rc = PH7_CheckCallbackArg(pCtx,apArg[4],5,"rewrite",1);
		if( rc != PH7_OK ){
			return rc;
		}
	}
	if( pFile == 0 || pFile->nByte < 1 ){
		return PH7_VmThrowException(pCtx,"PharException",
			"cannot initialize a phar outside of PHP execution");
	}
	pPhar = PharFindByPath(pVm,pFile->zString,(int)pFile->nByte);
	if( pPhar == 0 ){
		if( !PharFileHalted(pVm,pFile) ){
			return PH7_VmThrowException(pCtx,"PharException",
				"__HALT_COMPILER(); must be declared in a phar");
		}
		pPhar = PharOpenPath(pVm,pFile->zString,(int)pFile->nByte,&zErr);
		if( pPhar == 0 ){
			if( PharWholeSentence(zErr) ){
				return PH7_VmThrowException(pCtx,"PharException","%s",zErr);
			}
			return PH7_VmThrowException(pCtx,"PharException",
				"internal corruption of phar \"%z\" (%s)",pFile,zErr ? zErr : "not a phar archive");
		}
	}
	if( nArg > 0 && !ph7_value_is_null(apArg[0]) ){
		int nAlias = 0;
		const char *zAlias = ph7_value_to_string(apArg[0],&nAlias);
		SyBlobReset(&pPhar->sAlias);
		SyBlobAppend(&pPhar->sAlias,zAlias,(sxu32)nAlias);
		pPhar->bTmpAlias = !pPhar->bAliasFromManifest;
	}
	if( !pVm->bHttpContext ){
		return PH7_OK;
	}
	return PharWebServe(pCtx,pPhar,pFile,nArg,apArg);
}
/*
 * `Phar::mungServer()`: which $_SERVER entries webPhar() rewrites to name the
 * archive's entry. php checks the list and keeps the four names it knows.
 */
static int vm_builtin_Phar_mungServer(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	static const char zTail[] = "expecting an array of any of these strings: "
		"PHP_SELF, REQUEST_URI, SCRIPT_FILENAME, SCRIPT_NAME";
	ph7_value *pVal;
	sxu32 n;
	ph7_result_null(pCtx);
	if( nArg < 1 || !ph7_value_is_array(apArg[0]) ){
		return PH7_OK;
	}
	n = (sxu32)ph7_array_count(apArg[0]);
	if( n == 0 ){
		return PH7_VmThrowException(pCtx,"PharException",
			"No values passed to Phar::mungServer(), %s",zTail);
	}
	if( n > 4 ){
		return PH7_VmThrowException(pCtx,"PharException",
			"Too many values passed to Phar::mungServer(), %s",zTail);
	}
	{
		ph7_hashmap *pMap = (ph7_hashmap *)apArg[0]->x.pOther;
		ph7_hashmap_node *pNode;
		pMap->pCurNode = PH7_HashmapFirst(pMap);
		while( (pNode = PH7_HashmapGetNextEntry(pMap)) != 0 ){
			ph7_value sVal;
			int bStr;
			PH7_MemObjInit(pCtx->pVm,&sVal);
			PH7_HashmapExtractNodeValue(pNode,&sVal,FALSE);
			pVal = &sVal;
			bStr = ph7_value_is_string(pVal);
			if( bStr ){
				static const char * const azMung[] = {
					"PHP_SELF","REQUEST_URI","SCRIPT_NAME","SCRIPT_FILENAME"
				};
				int nStr = 0,k;
				const char *zStr = ph7_value_to_string(pVal,&nStr);
				for( k = 0 ; k < 4 ; ++k ){
					if( nStr == (int)SyStrlen(azMung[k]) && SyMemcmp(zStr,azMung[k],(sxu32)nStr) == 0 ){
						pCtx->pVm->iPharMung |= 1 << k;
					}
				}
			}
			PH7_MemObjRelease(&sVal);
			if( !bStr ){
				return PH7_VmThrowException(pCtx,"PharException",
					"Non-string value passed to Phar::mungServer(), %s",zTail);
			}
		}
	}
	return PH7_OK;
}
static int vm_builtin_Phar_loadPhar(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar,*pHead;
	const char *zPath,*zErr;
	int nPath = 0,bFresh;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zPath = ph7_value_to_string(apArg[0],&nPath);
	if( nArg > 1 && !ph7_value_is_null(apArg[1]) ){
		SyBlob sErr;
		int nAlias = 0;
		const char *zAlias = ph7_value_to_string(apArg[1],&nAlias);
		SyBlobInit(&sErr,&pCtx->pVm->sAllocator);
		if( PharAliasPreCheck(pCtx->pVm,zPath,nPath,zAlias,nAlias,&sErr) != 0 ){
			int rc;
			ph7_result_bool(pCtx,0);
			rc = PH7_VmThrowException(pCtx,"PharException","%.*s",
				(int)SyBlobLength(&sErr),(const char *)SyBlobData(&sErr));
			SyBlobRelease(&sErr);
			return rc;
		}
		SyBlobRelease(&sErr);
	}
	if( PH7_VfsBasedirRefused(pCtx,zPath) ){
		/* phar_open_from_filename() asks open_basedir before it reads, and a
		 * refusal is a plain false */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pHead = (phl_phar *)pCtx->pVm->pPhars;
	pPhar = PharOpenPath(pCtx->pVm,zPath,nPath,&zErr);
	bFresh = pPhar != 0 && pPhar != pHead && pPhar == (phl_phar *)pCtx->pVm->pPhars;
	if( pPhar == 0 ){
		ph7_result_bool(pCtx,0);
		if( PharAliasRefusal(zErr) ){
			return PH7_VmThrowException(pCtx,"PharException","%s",zErr);
		}
		/* php throws phar_open_from_filename()'s error as it is -- naming the
		 * file only where that error does, "unable to open phar for reading" */
		if( zErr == 0 || SyStrncmp(zErr,"unable to open phar for reading",
			sizeof("unable to open phar for reading")) == 0 ){
			return PH7_VmThrowException(pCtx,"PharException",
				"unable to open phar for reading \"%.*s\"",nPath,zPath);
		}
		return PH7_VmThrowException(pCtx,"PharException","%s",zErr);
	}
	if( nArg > 1 && !ph7_value_is_null(apArg[1]) ){
		SyBlob sErr;
		int nAlias = 0;
		const char *zAlias = ph7_value_to_string(apArg[1],&nAlias);
		SyBlobInit(&sErr,&pCtx->pVm->sAllocator);
		if( PharTakeAlias(pPhar,bFresh,zAlias,nAlias,&sErr) != 0 ){
			int rc;
			ph7_result_bool(pCtx,0);
			rc = PH7_VmThrowException(pCtx,"PharException","%.*s",
				(int)SyBlobLength(&sErr),(const char *)SyBlobData(&sErr));
			SyBlobRelease(&sErr);
			if( bFresh ){
				PharForget(pPhar);
			}
			return rc;
		}
		SyBlobRelease(&sErr);
	}
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/*
 * `Phar::running()`: the archive the CURRENT script is running from, as a
 * `phar://` url with `$returnPhar` (the default) and as the file's own path
 * without it. Outside an archive both are the empty string -- never false,
 * which is what a `if (Phar::running())` guard reads.
 */
static int vm_builtin_Phar_running(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	int bUrl = nArg > 0 ? ph7_value_to_bool(apArg[0]) : 1;
	SyString *pFile = (SyString *)SySetPeek(&pVm->aFiles);
	SyBlob sPath;
	int bFound = 0;
	SyBlobInit(&sPath,&pVm->sAllocator);
	/*
	 * php answers from the file that is EXECUTING: any code included through a
	 * `phar://` url is "running from" that archive, whether or not a stub ever
	 * called mapPhar(). The mapped archive is the answer for the STUB itself,
	 * whose own path carries no scheme.
	 */
	if( pFile && pFile->nByte > sizeof("phar://")-1
	 && SyStrnicmp(pFile->zString,"phar://",sizeof("phar://")-1) == 0 ){
		const char *zEnt,*zErr;
		int nEnt = 0;
		phl_phar *pPhar = PharResolveUrl(pVm,
			&pFile->zString[sizeof("phar://")-1],
			(int)pFile->nByte - (int)sizeof("phar://") + 1,&zEnt,&nEnt,&zErr);
		if( pPhar ){
			SyBlobAppend(&sPath,SyBlobData(&pPhar->sPath),SyBlobLength(&pPhar->sPath));
			bFound = 1;
		}
	}
	if( !bFound && SyBlobLength(&pVm->sPharRunning) > 0 ){
		SyBlobAppend(&sPath,SyBlobData(&pVm->sPharRunning),SyBlobLength(&pVm->sPharRunning));
		bFound = 1;
	}
	if( !bFound ){
		SyBlobRelease(&sPath);
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	if( bUrl ){
		SyBlob sUrl;
		SyBlobInit(&sUrl,&pVm->sAllocator);
		SyBlobAppend(&sUrl,"phar://",sizeof("phar://")-1);
		SyBlobAppend(&sUrl,SyBlobData(&sPath),SyBlobLength(&sPath));
		ph7_result_string(pCtx,(const char *)SyBlobData(&sUrl),(int)SyBlobLength(&sUrl));
		SyBlobRelease(&sUrl);
	}else{
		ph7_result_string(pCtx,(const char *)SyBlobData(&sPath),(int)SyBlobLength(&sPath));
	}
	SyBlobRelease(&sPath);
	return PH7_OK;
}
static int vm_builtin_Phar_unlinkArchive(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	phl_phar *pPhar;
	const ph7_vfs *pVfs = pVm->pEngine ? pVm->pEngine->pVfs : 0;
	const char *zPath,*zErr;
	SyString *pFile;
	SyBlob sPath;
	int nPath = 0;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zPath = ph7_value_to_string(apArg[0],&nPath);
	if( nPath < 1 ){
		return PH7_VmThrowException(pCtx,"PharException","Unknown phar archive \"\"");
	}
	pPhar = PharOpenPath(pVm,zPath,nPath,&zErr);
	if( pPhar == 0 ){
		return PH7_VmThrowException(pCtx,"PharException",
			"Unknown phar archive \"%.*s\": %s \"%.*s\"",nPath,zPath,
			zErr ? zErr : "unable to open phar for reading",nPath,zPath);
	}
	/* php asks the file EXECUTING: code included through a phar:// url may not
	 * unlink the archive it runs from, when the name it is handed is that
	 * archive's own path spelled the way php records it. A stub runs from the
	 * plain file and is not asked. */
	pFile = (SyString *)SySetPeek(&pVm->aFiles);
	if( pFile && pFile->nByte > sizeof("phar://")-1
	 && SyStrnicmp(pFile->zString,"phar://",sizeof("phar://")-1) == 0 ){
		const char *zEnt,*zRunErr;
		int nEnt = 0;
		phl_phar *pRun = PharResolveUrl(pVm,
			&pFile->zString[sizeof("phar://")-1],
			(int)pFile->nByte - (int)sizeof("phar://") + 1,&zEnt,&nEnt,&zRunErr);
		if( pRun && (int)SyBlobLength(&pRun->sPath) == nPath
		 && SyMemcmp(SyBlobData(&pRun->sPath),zPath,(sxu32)nPath) == 0 ){
			return PH7_VmThrowException(pCtx,"PharException",
				"phar archive \"%.*s\" cannot be unlinked from within itself",nPath,zPath);
		}
	}
	/* Every Phar/PharData object, clone, PharFileInfo and open entry stream
	 * holds the archive; a directory handle does not. */
	if( pPhar->nRef > 0 ){
		return PH7_VmThrowException(pCtx,"PharException",
			"phar archive \"%.*s\" has open file handles or objects.  fclose() all file handles, "
			"and unset() all objects prior to calling unlinkArchive()",nPath,zPath);
	}
	/* The archive leaves the run with its file: its alias is free again, and
	 * its path names nothing until something creates it anew. */
	SyBlobInit(&sPath,&pVm->sAllocator);
	SyBlobAppend(&sPath,SyBlobData(&pPhar->sPath),SyBlobLength(&pPhar->sPath));
	SyBlobNullAppend(&sPath);
	PharForget(pPhar);
	if( pVfs && pVfs->xUnlink ){
		pVfs->xUnlink((const char *)SyBlobData(&sPath));
	}
	SyBlobRelease(&sPath);
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
static int vm_builtin_Phar_mount(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zIn = "",*zOut = "";
	int nIn = 0,nOut = 0;
	if( nArg > 1 ){
		zIn = ph7_value_to_string(apArg[0],&nIn);
		zOut = ph7_value_to_string(apArg[1],&nOut);
	}
	/* php's own refusal when the mount cannot be made -- and a phar mounted
	 * over a real directory is a face this build does not carry, so it is
	 * always this one. */
	return PH7_VmThrowException(pCtx,"PharException",
		"Mounting of %.*s to %.*s failed",nIn,zIn,nOut,zOut);
}
/* ---- PharFileInfo ---- */
/*
 * php's PharFileInfo constructor, which offsetGet() runs too: it builds its
 * object by constructing one from the entry's url. A directory only the entry
 * names imply opens like any other -- php mints a temporary entry for it -- and
 * every refusal is a RuntimeException.
 */
static int PharFileInfoInit(ph7_context *pCtx,ph7_class_instance *pThis,const char *zUrl,int nUrl)
{
	ph7_vm *pVm = pCtx->pVm;
	phl_phar *pPhar;
	phl_phar_ent *pEnt;
	const char *zEnt,*zErr,*zArc,*zCheck;
	int nEnt = 0,nArc,nCheck,j,k,rc;
	SyBlob sNorm,sFix;
	if( PharOfInstance(pThis) ){
		return PH7_VmThrowException(pCtx,"BadMethodCallException","Cannot call constructor twice");
	}
	if( nUrl <= 7 || SyStrnicmp(zUrl,"phar://",7) != 0 ){
		return PH7_VmThrowException(pCtx,"RuntimeException",
			"'%.*s' is not a valid phar archive URL (must have at least phar://filename.phar)",nUrl,zUrl);
	}
	{
		void *pHead = pVm->pPhars;
		pPhar = PharResolveUrl(pVm,&zUrl[7],nUrl - 7,&zEnt,&nEnt,&zErr);
		if( pPhar && (zErr = PharUrlDoorRefusal(pVm,pPhar,
				pPhar == (phl_phar *)pVm->pPhars && pPhar != (phl_phar *)pHead,&zUrl[7],zEnt)) != 0 ){
			pPhar = 0;
		}
	}
	if( pPhar == 0 ){
		if( zErr == zPharNoArchive ){
			return PH7_VmThrowException(pCtx,"RuntimeException",
				"'%.*s' is not a valid phar archive URL (must have at least phar://filename.phar)",nUrl,zUrl);
		}
		return PH7_VmThrowException(pCtx,"RuntimeException",
			"Cannot open phar file '%.*s': %s",nUrl,zUrl,zErr ? zErr : zPharNoArchive);
	}
	zArc = (const char *)SyBlobData(&pPhar->sPath);
	nArc = (int)SyBlobLength(&pPhar->sPath);
	/* The entry as php's split spells it (phar_fix_filepath): one component
	 * keeps the spelling it was given, so `//x` reaches the path check as it
	 * is; anything longer is canonicalized under one leading `/`. */
	SyBlobInit(&sFix,&pVm->sAllocator);
	SyBlobInit(&sNorm,&pVm->sAllocator);
	for( k = 0 ; k < nEnt && zEnt[k] == '/' ; ++k ){}
	for( j = k ; j < nEnt && zEnt[j] != '/' ; ++j ){}
	if( j == nEnt && j > k && !(j - k == 1 && zEnt[k] == '.')
	 && !(j - k == 2 && zEnt[k] == '.' && zEnt[k+1] == '.') ){
		SyBlobAppend(&sFix,zEnt,(sxu32)nEnt);
	}else{
		PharNormalize(zEnt,nEnt,&sNorm);
		SyBlobAppend(&sFix,"/",1);
		SyBlobAppend(&sFix,SyBlobData(&sNorm),SyBlobLength(&sNorm));
	}
	zEnt = (const char *)SyBlobData(&sFix);
	nEnt = (int)SyBlobLength(&sFix);
	zCheck = zEnt;
	nCheck = nEnt;
	if( PharIsMagicName(zEnt,nEnt) ){
		zErr = "cannot directly access magic \".phar\" directory or files within it";
	}else if( (zErr = PharPathCheck(&zCheck,&nCheck)) != 0 ){
		rc = PH7_VmThrowException(pCtx,"RuntimeException",
			"Cannot access phar file entry '%.*s' in archive '%.*s', phar error: invalid path \"%.*s\" contains %s",
			nEnt,zEnt,nArc,zArc,nEnt,zEnt,zErr);
		SyBlobRelease(&sFix);
		SyBlobRelease(&sNorm);
		return rc;
	}
	if( zErr ){
		rc = PH7_VmThrowException(pCtx,"RuntimeException",
			"Cannot access phar file entry '%.*s' in archive '%.*s', phar error: %s",
			nEnt,zEnt,nArc,zArc,zErr);
		SyBlobRelease(&sFix);
		SyBlobRelease(&sNorm);
		return rc;
	}
	/* ...and the lookup asks for what the check kept: a `?` ends the name. */
	pEnt = PharFindEnt(pPhar,zCheck,nCheck);
	SyBlobReset(&sNorm);
	if( pEnt ){
		SyBlobDup(&pEnt->sName,&sNorm);
	}else{
		PharNormalize(zCheck,nCheck,&sNorm);
		if( !PharIsImpliedDir(pPhar,(const char *)SyBlobData(&sNorm),(int)SyBlobLength(&sNorm)) ){
			rc = PH7_VmThrowException(pCtx,"RuntimeException",
				"Cannot access phar file entry '%.*s' in archive '%.*s'",nEnt,zEnt,nArc,zArc);
			SyBlobRelease(&sFix);
			SyBlobRelease(&sNorm);
			return rc;
		}
	}
	SyBlobRelease(&sFix);
	PharSetSplPath(pVm,pThis,zUrl,nUrl);
	PharSetStr(pThis,PHAR_SLOT_ENT,(const char *)SyBlobData(&sNorm),(int)SyBlobLength(&sNorm));
	PharSetStr(pThis,PHAR_SLOT_PHAR,zArc,nArc);
	PharAttachAs(pThis,pPhar,pEnt != 0);
	SyBlobRelease(&sNorm);
	return PH7_OK;
}
static int vm_builtin_PharFileInfo_construct(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	const char *zUrl;
	int nUrl = 0;
	if( pThis == 0 || nArg < 1 ){
		return PH7_OK;
	}
	zUrl = ph7_value_to_string(apArg[0],&nUrl);
	return PharFileInfoInit(pCtx,pThis,zUrl,nUrl);
}
static int vm_builtin_PharFileInfo_getCompressedSize(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar = 0;
	phl_phar_ent *pEnt = PharFileInfoEnt(pCtx,&pPhar);
	SXUNUSED(nArg); SXUNUSED(apArg);
	ph7_result_int64(pCtx,pEnt ? (sxi64)pEnt->nCompSize : 0);
	return PH7_OK;
}
static int vm_builtin_PharFileInfo_getCRC32(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar = 0;
	phl_phar_ent *pEnt = PharFileInfoEnt(pCtx,&pPhar);
	SXUNUSED(nArg); SXUNUSED(apArg);
	ph7_result_int64(pCtx,pEnt ? (sxi64)pEnt->nCrc : 0);
	return PH7_OK;
}
static int vm_builtin_PharFileInfo_getPharFlags(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	/* php's per-entry phar flags: zero for every archive this reader opens. */
	ph7_result_int64(pCtx,0);
	return PH7_OK;
}
static int vm_builtin_PharFileInfo_isCompressed(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar = 0;
	phl_phar_ent *pEnt = PharFileInfoEnt(pCtx,&pPhar);
	sxi64 iWant = nArg > 0 && !ph7_value_is_null(apArg[0]) ? ph7_value_to_int64(apArg[0]) : -1;
	if( pEnt == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( iWant < 0 ){
		ph7_result_bool(pCtx,(pEnt->nFlags & PHAR_C_MASK) != 0);
	}else{
		ph7_result_bool(pCtx,(sxi64)(pEnt->nFlags & PHAR_C_MASK) == iWant);
	}
	return PH7_OK;
}
static int vm_builtin_PharFileInfo_getContent(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar = 0;
	phl_phar_ent *pEnt = PharFileInfoEnt(pCtx,&pPhar);
	SXUNUSED(nArg); SXUNUSED(apArg);
	if( pEnt && pPhar ){
		/* php reads the link's source -- or, when it resolves to nothing,
		 * the link's own bytes */
		phl_phar_ent *pSrc = PharLinkSource(pPhar,pEnt);
		if( pSrc ){
			pEnt = pSrc;
		}
	}
	if( pEnt == 0 || pPhar == 0 || PharEntLoad(pPhar,pEnt) != 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	ph7_result_string(pCtx,(const char *)SyBlobData(&pEnt->sData),
		(int)SyBlobLength(&pEnt->sData));
	return PH7_OK;
}
static int vm_builtin_PharFileInfo_getMetadata(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar = 0;
	phl_phar_ent *pEnt = PharFileInfoEnt(pCtx,&pPhar);
	SXUNUSED(nArg); SXUNUSED(apArg);
	if( pEnt ){
		PharMetaResult(pCtx,&pEnt->sMeta);
	}
	return PH7_OK;
}
static int vm_builtin_PharFileInfo_hasMetadata(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar = 0;
	phl_phar_ent *pEnt = PharFileInfoEnt(pCtx,&pPhar);
	SXUNUSED(nArg); SXUNUSED(apArg);
	ph7_result_bool(pCtx,pEnt != 0 && SyBlobLength(&pEnt->sMeta) > 0);
	return PH7_OK;
}
/* A directory the names imply was never read, so it was never checked. */
static int vm_builtin_PharFileInfo_isCRCChecked(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	ph7_result_bool(pCtx,PharFileInfoEnt(pCtx,0) != 0);
	return PH7_OK;
}
/*
 * PharFileInfo::compress() and ::decompress(), each refusing in php's order. A
 * tar member cannot be compressed on its own at all (php names Gzip whatever
 * was asked); a directory has no compression to set; and phar.readonly guards
 * an executable archive only.
 */
static int vm_builtin_PharFileInfo_compress(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar = 0;
	phl_phar_ent *pEnt;
	sxi64 iComp = nArg > 0 ? ph7_value_to_int64(apArg[0]) : PHAR_C_NONE;
	pEnt = PharFileInfoEnt(pCtx,&pPhar);
	if( pEnt == 0 || pPhar == 0 ){
		return PH7_OK;
	}
	if( pPhar->iFormat == PHAR_FORMAT_TAR ){
		return PH7_VmThrowException(pCtx,"BadMethodCallException",
			"Cannot compress with Gzip compression, not possible with tar-based phar archives");
	}
	if( pEnt->bDir ){
		return PH7_VmThrowException(pCtx,"BadMethodCallException",
			"Phar entry is a directory, cannot set compression");
	}
	if( PharReadonly(pCtx->pVm) && !pPhar->bData ){
		return PH7_VmThrowException(pCtx,"BadMethodCallException",
			"Phar is readonly, cannot change compression");
	}
	if( iComp == PHAR_C_GZ ){
		if( (pEnt->nFlags & PHAR_C_MASK) == PHAR_C_GZ ){
			ph7_result_bool(pCtx,1);
			return PH7_OK;
		}
#ifndef PH7_ENABLE_ZLIB
		return PH7_VmThrowException(pCtx,"BadMethodCallException",
			"Cannot compress with gzip compression, zlib extension is not enabled");
#endif
	}else if( iComp == PHAR_C_BZ2 ){
		if( (pEnt->nFlags & PHAR_C_MASK) == PHAR_C_BZ2 ){
			ph7_result_bool(pCtx,1);
			return PH7_OK;
		}
		/* there is no bzip2 here */
		return PH7_VmThrowException(pCtx,"BadMethodCallException",
			"Cannot compress with bzip2 compression, bz2 extension is not enabled");
	}else{
		return PH7_VmThrowException(pCtx,"BadMethodCallException","Unknown compression type specified");
	}
	if( PharEntLoad(pPhar,pEnt) == 0 ){
		pEnt->nFlags = (pEnt->nFlags & ~(sxu32)PHAR_C_MASK) | (sxu32)iComp;
		PharCommit(pPhar);
	}
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
static int vm_builtin_PharFileInfo_decompress(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar = 0;
	phl_phar_ent *pEnt;
	SXUNUSED(nArg); SXUNUSED(apArg);
	pEnt = PharFileInfoEnt(pCtx,&pPhar);
	if( pEnt == 0 || pPhar == 0 ){
		return PH7_OK;
	}
	if( pEnt->bDir ){
		return PH7_VmThrowException(pCtx,"BadMethodCallException",
			"Phar entry is a directory, cannot set compression");
	}
	if( (pEnt->nFlags & PHAR_C_MASK) == 0 ){
		ph7_result_bool(pCtx,1);
		return PH7_OK;
	}
	if( PharReadonly(pCtx->pVm) && !pPhar->bData ){
		return PH7_VmThrowException(pCtx,"BadMethodCallException",
			"Phar is readonly, cannot decompress");
	}
	if( (pEnt->nFlags & PHAR_C_MASK) == PHAR_C_BZ2 ){
		return PH7_VmThrowException(pCtx,"BadMethodCallException",
			"Cannot decompress Bzip2-compressed file, bz2 extension is not enabled");
	}
	if( PharEntLoad(pPhar,pEnt) == 0 ){
		pEnt->nFlags &= ~(sxu32)PHAR_C_MASK;
		PharCommit(pPhar);
	}
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
static int vm_builtin_PharFileInfo_setMetadata(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar = 0;
	phl_phar_ent *pEnt;
	if( PharRefuseWrite(pCtx,PHAR_RO_SETTING) ){
		return PH7_OK;
	}
	pEnt = PharFileInfoEnt(pCtx,&pPhar);
	if( pEnt == 0 || nArg < 1 ){
		return PH7_OK;
	}
	SyBlobReset(&pEnt->sMeta);
	PH7_VmSerializeValue(pCtx,apArg[0],&pEnt->sMeta);
	PharCommit(pPhar);
	ph7_result_null(pCtx);
	return PH7_OK;
}
static int vm_builtin_PharFileInfo_delMetadata(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar = 0;
	phl_phar_ent *pEnt;
	SXUNUSED(nArg); SXUNUSED(apArg);
	if( PharRefuseWrite(pCtx,PHAR_RO_SETTING) ){
		return PH7_OK;
	}
	pEnt = PharFileInfoEnt(pCtx,&pPhar);
	if( pEnt ){
		SyBlobReset(&pEnt->sMeta);
		PharCommit(pPhar);
	}
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
static int vm_builtin_PharFileInfo_chmod(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_phar *pPhar = 0;
	phl_phar_ent *pEnt;
	if( PharRefuseWrite(pCtx,PHAR_RO_SETTING) ){
		return PH7_OK;
	}
	pEnt = PharFileInfoEnt(pCtx,&pPhar);
	if( pEnt == 0 || nArg < 1 ){
		return PH7_OK;
	}
	pEnt->nFlags = (pEnt->nFlags & ~(sxu32)0777)
		| ((sxu32)ph7_value_to_int64(apArg[0]) & 0777);
	PharCommit(pPhar);
	ph7_result_null(pCtx);
	return PH7_OK;
}
/* ------------------------------------------------------------------ */
/* Registration                                                        */
/* ------------------------------------------------------------------ */
/*
 * php's Phar and PharData both EXTEND RecursiveDirectoryIterator: the archive
 * object is a directory iterator over its own entries, and everything
 * SplFileInfo answers about a path it answers about the archive FILE. That is
 * why the two classes are declared with a parent rather than standing alone --
 * `$phar->getBasename()` and `(string) $phar` come from it for free.
 *
 * php declares NONE of the iteration methods on the two classes: they are the
 * parent's, walking a directory stream over the archive's own `phar://` url.
 * So they are not restated here either -- a restatement shows up as
 * `overwrites` in an export, names `Phar::current(): mixed` in a variance
 * fatal, and drops `hasChildren()`'s `$allowLinks`. The parent's bodies ask
 * PH7_PharIterBody() first instead, and an archive answers from its manifest.
 */
static void PharInstanceRelease(ph7_vm *pVm,ph7_class_instance *pThis)
{
	/* The archive itself belongs to the per-VM registry, which frees it: two
	 * objects may name one archive (php caches them the same way), so an
	 * instance going away must not take it with it. It only stops using it. */
	phl_phar *pPhar = PharHeldBy(pThis);
	SXUNUSED(pVm);
	if( pPhar ){
		PH7_NativeAttr(pThis,PHAR_SLOT_RES)->x.pOther = 0;
		PharUnref(pPhar);
	}
}
/* A copy of an archive object (or of a PharFileInfo) is one more user of the
 * archive, as php's clone handler counts it. */
static void PharInstanceClone(ph7_vm *pVm,ph7_class_instance *pClone,ph7_class_instance *pSrc)
{
	phl_phar *pPhar = PharHeldBy(pClone);
	SXUNUSED(pVm);
	SXUNUSED(pSrc);
	if( pPhar ){
		pPhar->nRef++;
	}
}
/* The same, under its own address: it is how PH7_PharIterBody() tells an
 * ARCHIVE (Phar, PharData, a userland subclass of either) from a PharFileInfo
 * and from every other directory iterator. Only the nearest release hook
 * runs, so the parent's is chained by hand: an inherited body may have opened
 * a directory handle keyed by this instance (`var_dump($phar)` does). */
static void PharArchiveRelease(ph7_vm *pVm,ph7_class_instance *pThis)
{
	PharInstanceRelease(pVm,pThis);
	PH7_SplDirClose(pVm,pThis);
}
PH7_PRIVATE ProchHostFunction PH7_PharIterBody(ph7_class_instance *pThis,sxi32 iOp)
{
	static const ProchHostFunction aBody[] = {
		vm_builtin_Phar_rewind,      /* PH7_PHAR_IT_REWIND */
		vm_builtin_Phar_valid,       /* PH7_PHAR_IT_VALID */
		vm_builtin_Phar_key,         /* PH7_PHAR_IT_KEY */
		vm_builtin_Phar_current,     /* PH7_PHAR_IT_CURRENT */
		vm_builtin_Phar_next,        /* PH7_PHAR_IT_NEXT */
		vm_builtin_Phar_getFilename, /* PH7_PHAR_IT_FILENAME */
		vm_builtin_Phar_getPathname, /* PH7_PHAR_IT_PATHNAME */
		vm_builtin_Phar_hasChildren, /* PH7_PHAR_IT_HASCHILDREN */
		vm_builtin_Phar_getChildren, /* PH7_PHAR_IT_GETCHILDREN */
		vm_builtin_Phar_getSubPath,  /* PH7_PHAR_IT_SUBPATH */
		vm_builtin_Phar_getSubPathname /* PH7_PHAR_IT_SUBPATHNAME */
	};
	ph7_class *pOwner = pThis ? pThis->pClass : 0;
	/* Resolved through the ancestors, the way the release hook itself is. */
	while( pOwner && pOwner->xRelease == 0 ){
		pOwner = pOwner->pBase;
	}
	if( pOwner == 0 || pOwner->xRelease != PharArchiveRelease
	 || iOp < 0 || iOp >= (sxi32)SX_ARRAYSIZE(aBody) ){
		return 0;
	}
	return aBody[iOp];
}
/*
 * php's refusal for a Phar, PharData or PharFileInfo object with no archive
 * behind it (newInstanceWithoutConstructor(), or a subclass that never called
 * parent::__construct()): a method the phar classes DECLARE answers
 * BadMethodCallException "Cannot call method on an uninitialized Phar object"
 * (PharFileInfo's names itself); the directory-iterator walk they inherit says
 * "Object not initialized" (a PharFileInfo's SplFileInfo half does not walk);
 * everything else inherited answers as SPL's own body
 * does on any uninitialized object.
 */
static int PharGateNameIs(const SyString *pName,const char *zWant)
{
	return SyStringLength(pName) == SyStrlen(zWant)
		&& SyStrnicmp(SyStringData(pName),zWant,SyStringLength(pName)) == 0;
}
static sxi32 PharUninitializedGate(ph7_context *pCtx,ph7_class_instance *pThis,const SyString *pMethod,
	int nArg,ph7_value **apArg)
{
	(void)nArg;
	(void)apArg;   /* the arguments are DOM's question alone */
	static const char *azWalk[] = { "key", "current", "next", "valid", "getFilename", "__toString" };
	ph7_class_method *pMeth;
	ph7_class *pDecl;
	sxu32 n;
	if( PharOfInstance(pThis) || PharGateNameIs(pMethod,"__construct")
	 || PharGateNameIs(pMethod,"__destruct") || PharGateNameIs(pMethod,"_bad_state_ex") ){
		return PH7_OK;
	}
	pMeth = PH7_ClassExtractMethod(pThis->pClass,SyStringData(pMethod),SyStringLength(pMethod));
	pDecl = pMeth ? (ph7_class *)pMeth->sFunc.pUserData : 0;
	if( pDecl && (PharGateNameIs(&pDecl->sName,"Phar") || PharGateNameIs(&pDecl->sName,"PharData")
	           || PharGateNameIs(&pDecl->sName,"PharFileInfo")) ){
		return PH7_VmThrowException(pCtx,"BadMethodCallException",
			"Cannot call method on an uninitialized %s object",
			PharGateNameIs(&pDecl->sName,"PharFileInfo") ? "PharFileInfo" : "Phar");
	}
	for( n = 0 ; pDecl && !PharGateNameIs(&pDecl->sName,"SplFileInfo") && n < SX_ARRAYSIZE(azWalk) ; ++n ){
		if( PharGateNameIs(pMethod,azWalk[n]) ){
			return PH7_VmThrowException(pCtx,"Error","Object not initialized");
		}
	}
	return PH7_OK;
}
PH7_PRIVATE sxi32 PH7_VmInstallPhar(ph7_vm *pVm)
{
	static const PH7_NativePropDef aProp[] = {
		{ PHAR_SLOT_RES, PH7_MOD_PRIVATE|PH7_MOD_HIDDEN,
		  { 0, 0, PH7_NATIVE_VAL_NULL, 0, 0, 0.0 }, 0 },
		{ PHAR_SLOT_CUR, PH7_MOD_PRIVATE|PH7_MOD_HIDDEN,
		  { 0, 0, PH7_NATIVE_VAL_INT, 0, 0, 0.0 }, 0 },
		{ PHAR_SLOT_DIR, PH7_MOD_PRIVATE|PH7_MOD_HIDDEN,
		  { 0, 0, PH7_NATIVE_VAL_STRING, 0, "", 0.0 }, 0 },
		{ PHAR_SLOT_SUB, PH7_MOD_PRIVATE|PH7_MOD_HIDDEN,
		  { 0, 0, PH7_NATIVE_VAL_NULL, 0, 0, 0.0 }, 0 },
		{ PHAR_SLOT_LIST, PH7_MOD_PRIVATE|PH7_MOD_HIDDEN,
		  { 0, 0, PH7_NATIVE_VAL_STRING, 0, "", 0.0 }, 0 }
	};
	static const PH7_NativePropDef aInfoProp[] = {
		{ PHAR_SLOT_RES,  PH7_MOD_PRIVATE|PH7_MOD_HIDDEN,
		  { 0, 0, PH7_NATIVE_VAL_NULL, 0, 0, 0.0 }, 0 },
		{ PHAR_SLOT_ENT,  PH7_MOD_PRIVATE|PH7_MOD_HIDDEN,
		  { 0, 0, PH7_NATIVE_VAL_STRING, 0, "", 0.0 }, 0 },
		{ PHAR_SLOT_PHAR, PH7_MOD_PRIVATE|PH7_MOD_HIDDEN,
		  { 0, 0, PH7_NATIVE_VAL_STRING, 0, "", 0.0 }, 0 }
	};
	/* php's own order for the class, which is what Reflection lists. */
	static const PH7_NativeMethodDef aMethod[] = {
		{ "__construct", PH7_MOD_PUBLIC,
		  "string $filename, int $flags = FilesystemIterator::SKIP_DOTS | FilesystemIterator::UNIX_PATHS, "
		  "?string $alias = null", 0, vm_builtin_Phar_construct },
		{ "__destruct", PH7_MOD_PUBLIC, "", 0, vm_builtin_Phar_void },
		{ "addEmptyDir", PH7_MOD_PUBLIC, "string $directory", "@void",
		  vm_builtin_Phar_addEmptyDir },
		{ "addFile", PH7_MOD_PUBLIC, "string $filename, ?string $localName = null", "@void",
		  vm_builtin_Phar_addFile },
		{ "addFromString", PH7_MOD_PUBLIC, "string $localName, string $contents", "@void",
		  vm_builtin_Phar_addFromString },
		{ "buildFromDirectory", PH7_MOD_PUBLIC, "string $directory, string $pattern = \"\"",
		  "@array", vm_builtin_Phar_buildFromDirectory },
		{ "buildFromIterator", PH7_MOD_PUBLIC, "Traversable $iterator, ?string $baseDirectory = null",
		  "@array", vm_builtin_Phar_buildFromIterator },
		{ "compressFiles", PH7_MOD_PUBLIC, "int $compression", "@void",
		  vm_builtin_Phar_compressFiles },
		{ "decompressFiles", PH7_MOD_PUBLIC, "", "@true", vm_builtin_Phar_decompressFiles },
		{ "compress", PH7_MOD_PUBLIC, "int $compression, ?string $extension = null", "@?Phar",
		  vm_builtin_Phar_compress },
		{ "decompress", PH7_MOD_PUBLIC, "?string $extension = null", "@?Phar",
		  vm_builtin_Phar_decompress },
		{ "convertToExecutable", PH7_MOD_PUBLIC,
		  "?int $format = null, ?int $compression = null, ?string $extension = null", "@?Phar",
		  vm_builtin_Phar_convertToExecutable },
		{ "convertToData", PH7_MOD_PUBLIC,
		  "?int $format = null, ?int $compression = null, ?string $extension = null", "@?PharData",
		  vm_builtin_Phar_convertToData },
		{ "copy", PH7_MOD_PUBLIC, "string $from, string $to", "@true", vm_builtin_Phar_copy },
		{ "count", PH7_MOD_PUBLIC, "int $mode = COUNT_NORMAL", "@int", vm_builtin_Phar_count },
		{ "delete", PH7_MOD_PUBLIC, "string $localName", "@true", vm_builtin_Phar_delete },
		{ "delMetadata", PH7_MOD_PUBLIC, "", "@true", vm_builtin_Phar_delMetadata },
		{ "extractTo", PH7_MOD_PUBLIC,
		  "string $directory, array|string|null $files = null, bool $overwrite = false",
		  "@bool", vm_builtin_Phar_extractTo },
		{ "getAlias", PH7_MOD_PUBLIC, "", "@?string", vm_builtin_Phar_getAlias },
		{ "getPath", PH7_MOD_PUBLIC, "", "@string", vm_builtin_Phar_getPath },
		{ "getMetadata", PH7_MOD_PUBLIC, "array $unserializeOptions = []", "@mixed",
		  vm_builtin_Phar_getMetadata },
		{ "getModified", PH7_MOD_PUBLIC, "", "@bool", vm_builtin_Phar_false },
		{ "getSignature", PH7_MOD_PUBLIC, "", "@array|false", vm_builtin_Phar_getSignature },
		{ "getStub", PH7_MOD_PUBLIC, "", "@string", vm_builtin_Phar_getStub },
		{ "getVersion", PH7_MOD_PUBLIC, "", "@string", vm_builtin_Phar_getVersion },
		{ "hasMetadata", PH7_MOD_PUBLIC, "", "@bool", vm_builtin_Phar_hasMetadata },
		{ "isBuffering", PH7_MOD_PUBLIC, "", "@bool", vm_builtin_Phar_false },
		{ "isCompressed", PH7_MOD_PUBLIC, "", "@int|false", vm_builtin_Phar_isCompressed },
		{ "isFileFormat", PH7_MOD_PUBLIC, "int $format", "@bool", vm_builtin_Phar_isFileFormat },
		{ "isWritable", PH7_MOD_PUBLIC, "", "@bool", vm_builtin_Phar_isWritable },
		{ "offsetExists", PH7_MOD_PUBLIC, "$localName", "@bool", vm_builtin_Phar_offsetExists },
		{ "offsetGet", PH7_MOD_PUBLIC, "$localName", "@SplFileInfo", vm_builtin_Phar_offsetGet },
		{ "offsetSet", PH7_MOD_PUBLIC, "$localName, $value", "@void", vm_builtin_Phar_offsetSet },
		{ "offsetUnset", PH7_MOD_PUBLIC, "$localName", "@void", vm_builtin_Phar_offsetUnset },
		{ "setAlias", PH7_MOD_PUBLIC, "string $alias", "@true", vm_builtin_Phar_setAlias },
		{ "setDefaultStub", PH7_MOD_PUBLIC, "?string $index = null, ?string $webIndex = null",
		  "@true", vm_builtin_Phar_true },
		{ "setMetadata", PH7_MOD_PUBLIC, "mixed $metadata", "@void", vm_builtin_Phar_setMetadata },
		{ "setSignatureAlgorithm", PH7_MOD_PUBLIC, "int $algo, ?string $privateKey = null",
		  "@void", vm_builtin_Phar_setSignatureAlgorithm },
		{ "setStub", PH7_MOD_PUBLIC, "$stub, int $length = ?", "@true", vm_builtin_Phar_setStub },
		{ "startBuffering", PH7_MOD_PUBLIC, "", "@void", vm_builtin_Phar_startBuffering },
		{ "stopBuffering", PH7_MOD_PUBLIC, "", "@void", vm_builtin_Phar_startBuffering },
		/* The statics. */
		{ "apiVersion", PH7_MOD_PUBLIC|PH7_MOD_STATIC|PH7_MOD_FINAL, "", "string",
		  vm_builtin_Phar_apiVersion },
		{ "canCompress", PH7_MOD_PUBLIC|PH7_MOD_STATIC|PH7_MOD_FINAL, "int $compression = 0",
		  "bool", vm_builtin_Phar_canCompress },
		{ "canWrite", PH7_MOD_PUBLIC|PH7_MOD_STATIC|PH7_MOD_FINAL, "", "bool",
		  vm_builtin_Phar_canWrite },
		{ "createDefaultStub", PH7_MOD_PUBLIC|PH7_MOD_STATIC|PH7_MOD_FINAL,
		  "?string $index = null, ?string $webIndex = null", "string",
		  vm_builtin_Phar_createDefaultStub },
		{ "getSupportedCompression", PH7_MOD_PUBLIC|PH7_MOD_STATIC|PH7_MOD_FINAL, "", "array",
		  vm_builtin_Phar_getSupportedCompression },
		{ "getSupportedSignatures", PH7_MOD_PUBLIC|PH7_MOD_STATIC|PH7_MOD_FINAL, "", "array",
		  vm_builtin_Phar_getSupportedSignatures },
		{ "interceptFileFuncs", PH7_MOD_PUBLIC|PH7_MOD_STATIC|PH7_MOD_FINAL, "", "void",
		  vm_builtin_Phar_void },
		{ "isValidPharFilename", PH7_MOD_PUBLIC|PH7_MOD_STATIC|PH7_MOD_FINAL,
		  "string $filename, bool $executable = true", "bool",
		  vm_builtin_Phar_isValidPharFilename },
		{ "loadPhar", PH7_MOD_PUBLIC|PH7_MOD_STATIC|PH7_MOD_FINAL,
		  "string $filename, ?string $alias = null", "bool", vm_builtin_Phar_loadPhar },
		{ "mapPhar", PH7_MOD_PUBLIC|PH7_MOD_STATIC|PH7_MOD_FINAL,
		  "?string $alias = null, int $offset = 0", "bool", vm_builtin_Phar_mapPhar },
		{ "running", PH7_MOD_PUBLIC|PH7_MOD_STATIC|PH7_MOD_FINAL, "bool $returnPhar = true",
		  "string", vm_builtin_Phar_running },
		{ "mount", PH7_MOD_PUBLIC|PH7_MOD_STATIC|PH7_MOD_FINAL,
		  "string $pharPath, string $externalPath", "void", vm_builtin_Phar_mount },
		{ "mungServer", PH7_MOD_PUBLIC|PH7_MOD_STATIC|PH7_MOD_FINAL, "array $variables", "void",
		  vm_builtin_Phar_mungServer },
		{ "unlinkArchive", PH7_MOD_PUBLIC|PH7_MOD_STATIC|PH7_MOD_FINAL, "string $filename",
		  "true", vm_builtin_Phar_unlinkArchive },
		{ "webPhar", PH7_MOD_PUBLIC|PH7_MOD_STATIC|PH7_MOD_FINAL,
		  "?string $alias = null, ?string $index = null, ?string $fileNotFoundScript = null, "
		  "array $mimeTypes = [], ?callable $rewrite = null", "void", vm_builtin_Phar_webPhar }
	};
	static const PH7_NativeMethodDef aInfoMethod[] = {
		{ "__construct", PH7_MOD_PUBLIC, "string $filename", 0,
		  vm_builtin_PharFileInfo_construct },
		{ "__destruct", PH7_MOD_PUBLIC, "", 0, vm_builtin_Phar_void },
		{ "chmod", PH7_MOD_PUBLIC, "int $perms", "@void", vm_builtin_PharFileInfo_chmod },
		{ "compress", PH7_MOD_PUBLIC, "int $compression", "@true",
		  vm_builtin_PharFileInfo_compress },
		{ "decompress", PH7_MOD_PUBLIC, "", "@true", vm_builtin_PharFileInfo_decompress },
		{ "delMetadata", PH7_MOD_PUBLIC, "", "@true", vm_builtin_PharFileInfo_delMetadata },
		{ "getCompressedSize", PH7_MOD_PUBLIC, "", "@int",
		  vm_builtin_PharFileInfo_getCompressedSize },
		{ "getCRC32", PH7_MOD_PUBLIC, "", "@int", vm_builtin_PharFileInfo_getCRC32 },
		{ "getContent", PH7_MOD_PUBLIC, "", "@string", vm_builtin_PharFileInfo_getContent },
		{ "getMetadata", PH7_MOD_PUBLIC, "array $unserializeOptions = []", "@mixed",
		  vm_builtin_PharFileInfo_getMetadata },
		{ "getPharFlags", PH7_MOD_PUBLIC, "", "@int", vm_builtin_PharFileInfo_getPharFlags },
		{ "hasMetadata", PH7_MOD_PUBLIC, "", "@bool", vm_builtin_PharFileInfo_hasMetadata },
		{ "isCompressed", PH7_MOD_PUBLIC, "?int $compression = null", "@bool",
		  vm_builtin_PharFileInfo_isCompressed },
		{ "isCRCChecked", PH7_MOD_PUBLIC, "", "@bool", vm_builtin_PharFileInfo_isCRCChecked },
		{ "setMetadata", PH7_MOD_PUBLIC, "mixed $metadata", "@void",
		  vm_builtin_PharFileInfo_setMetadata },
	};
	/* php's Phar:: constants: the three formats, the three compressions, the
	 * two stub kinds and the seven signature algorithms. */
	static const PH7_NativeConstDef aConst[] = {
		{ "BZ2",            PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT, PHAR_C_BZ2, 0, 0.0 },
		{ "GZ",             PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT, PHAR_C_GZ, 0, 0.0 },
		{ "NONE",           PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT, PHAR_C_NONE, 0, 0.0 },
		{ "PHAR",           PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT, PHAR_FORMAT_PHAR, 0, 0.0 },
		{ "TAR",            PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT, PHAR_FORMAT_TAR, 0, 0.0 },
		{ "ZIP",            PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT, PHAR_FORMAT_ZIP, 0, 0.0 },
		{ "COMPRESSED",     PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT, PHAR_C_MASK, 0, 0.0 },
		{ "PHP",            PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT, 0, 0, 0.0 },
		{ "PHPS",           PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT, 1, 0, 0.0 },
		{ "MD5",            PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT, PHAR_SIG_MD5, 0, 0.0 },
		{ "OPENSSL",        PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT, PHAR_SIG_OPENSSL, 0, 0.0 },
		{ "OPENSSL_SHA256", PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT, 17, 0, 0.0 },
		{ "OPENSSL_SHA512", PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT, 18, 0, 0.0 },
		{ "SHA1",           PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT, PHAR_SIG_SHA1, 0, 0.0 },
		{ "SHA256",         PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT, PHAR_SIG_SHA256, 0, 0.0 },
		{ "SHA512",         PH7_MOD_PUBLIC, PH7_NATIVE_VAL_INT, PHAR_SIG_SHA512, 0, 0.0 }
	};
	/* PharData's stub is its OWN declaration, not Phar's: the rows below
	 * replace Phar's of the same name, in Phar's order. A tar or zip has no
	 * alias or stub to set, so php types those answers `bool` where Phar's are
	 * `true`, and the constructor takes the format a new archive is written in. */
	static const PH7_NativeMethodDef aDataRow[] = {
		{ "__construct", PH7_MOD_PUBLIC,
		  "string $filename, int $flags = FilesystemIterator::SKIP_DOTS | FilesystemIterator::UNIX_PATHS, "
		  "?string $alias = null, int $format = 0", 0, vm_builtin_Phar_construct },
		{ "compress", PH7_MOD_PUBLIC, "int $compression, ?string $extension = null", "@?PharData",
		  vm_builtin_Phar_compress },
		{ "decompress", PH7_MOD_PUBLIC, "?string $extension = null", "@?PharData",
		  vm_builtin_Phar_decompress },
		{ "setAlias", PH7_MOD_PUBLIC, "string $alias", "@bool", vm_builtin_Phar_setAlias },
		{ "setDefaultStub", PH7_MOD_PUBLIC, "?string $index = null, ?string $webIndex = null",
		  "@bool", vm_builtin_Phar_true },
		{ "setStub", PH7_MOD_PUBLIC, "$stub, int $length = ?", "true", vm_builtin_Phar_setStub }
	};
	PH7_NativeMethodDef aDataMethod[SX_ARRAYSIZE(aMethod)];
	PH7_NativeClassSpec aSpec[] = {
		{ "PharException", "Exception", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ "Phar", "RecursiveDirectoryIterator", "Countable,ArrayAccess", 0,
		  aMethod, SX_ARRAYSIZE(aMethod), aConst, SX_ARRAYSIZE(aConst),
		  aProp, SX_ARRAYSIZE(aProp), PharArchiveRelease, 0, 0 },
		/* Phar's compression and signature constants are Phar's alone: php's
		 * PharData declares none (PharData::GZ is undefined; code writes Phar::GZ). */
		{ "PharData", "RecursiveDirectoryIterator", "Countable,ArrayAccess", 0,
		  aDataMethod, SX_ARRAYSIZE(aDataMethod), 0, 0,
		  aProp, SX_ARRAYSIZE(aProp), PharArchiveRelease, 0, 0 },
		{ "PharFileInfo", "SplFileInfo", 0, 0,
		  aInfoMethod, SX_ARRAYSIZE(aInfoMethod), 0, 0,
		  aInfoProp, SX_ARRAYSIZE(aInfoProp), PharInstanceRelease, 0, 0 }
	};
	sxu32 i,j;
	sxi32 rc;
	for( i = 0 ; i < SX_ARRAYSIZE(aMethod) ; i++ ){
		aDataMethod[i] = aMethod[i];
		for( j = 0 ; j < SX_ARRAYSIZE(aDataRow) ; j++ ){
			if( SyStrncmp(aMethod[i].zName,aDataRow[j].zName,
				SyStrlen(aMethod[i].zName) + 1) == 0 ){
				aDataMethod[i] = aDataRow[j];
			}
		}
	}
	pVm->pPhars = 0;
	SyBlobInit(&pVm->sPharRunning,&pVm->sAllocator);
	SyBlobInit(&pVm->sPharErr,&pVm->sAllocator);
	rc = PH7_InstallNativeClasses(&(*pVm),aSpec,SX_ARRAYSIZE(aSpec));
	if( rc == SXRET_OK ){
		/* A clone is one more user of the archive. Stated on the MOUNTED
		 * classes, like every other handler hook. */
		static const char * const azClone[] = { "Phar", "PharData", "PharFileInfo" };
		for( i = 0 ; i < SX_ARRAYSIZE(azClone) ; i++ ){
			ph7_class *pClass = PH7_VmExtractClass(&(*pVm),azClone[i],(sxu32)SyStrlen(azClone[i]),FALSE,0);
			if( pClass ){
				pClass->xClone = PharInstanceClone;
			}
			if( pClass && i < 2 ){
				/* setStub() parses its own arguments, twice, the way php's
				 * body does: no arity or type screen may speak first. */
				ph7_class_method *pMeth = PH7_ClassExtractMethod(pClass,"setStub",sizeof("setStub")-1);
				ph7_user_func *pNative = pMeth ? pMeth->sFunc.pNative : 0;
				if( pNative ){
					pNative->nMinArg = 0;
					pNative->bAtLeast = 0;
					pNative->bHasMaxArg = 0;
					pNative->bSelfChecked = 1;
				}
			}
		}
	}
	if( rc == SXRET_OK ){
		/* ...and the three check that a method has an archive to work on */
		PH7_NativeClassInstallGateHook(&(*pVm),"Phar",PharUninitializedGate);
		PH7_NativeClassInstallGateHook(&(*pVm),"PharData",PharUninitializedGate);
		PH7_NativeClassInstallGateHook(&(*pVm),"PharFileInfo",PharUninitializedGate);
	}
	return rc;
}
/* ------------------------------------------------------------------ */
/* The path operations over an archive                                 */
/* ------------------------------------------------------------------ */
/*
 * `unlink('phar://x.phar/f')`, `mkdir`, `rmdir`, `rename` and the chmod family
 * over a phar url. php implements the first four for a WRITABLE archive and
 * refuses all of them with one sentence when `phar.readonly` is on -- which is
 * php's default, and so the sentence a program normally sees.
 *
 * Answers 1 when it handled the call (the result is set), 0 to let the caller
 * carry on -- which never happens for a phar url.
 */
/* php's sentence for a write-mode url whose archive is not a writable phar
 * name: a `.tar` or a `.zip` can have an entry unlinked, but a directory is
 * created through a door that first insists on being able to CREATE the phar. */
static void PharNotAPharName(ph7_context *pCtx,const char *zHost)
{
	PH7_VmThrowWarningFmt(pCtx->pVm,
		"%s(): Cannot create phar '%s', file extension (or combination) not "
		"recognised or the directory does not exist",
		ph7_function_name(pCtx),zHost);
}
/* Does anything live UNDER this directory name? An archive's directories are
 * mostly implied by the entry names, so "empty" means no entry has it as a
 * prefix -- an explicit entry of its own does not count. */
static int PharDirHasChild(phl_phar *pPhar,const char *zDir,int nDir)
{
	phl_phar_ent *pEnt;
	for( pEnt = pPhar->pFirst ; pEnt ; pEnt = pEnt->pNext ){
		const char *z = (const char *)SyBlobData(&pEnt->sName);
		int n = (int)SyBlobLength(&pEnt->sName);
		if( n > nDir + 1 && z[nDir] == '/' && SyMemcmp(z,zDir,(sxu32)nDir) == 0 ){
			return 1;
		}
	}
	return 0;
}
/* Unhook one entry from the manifest chain and free it. */
static void PharEntUnlink(phl_phar *pPhar,phl_phar_ent *pEnt)
{
	phl_phar_ent *p,*pPrev = 0;
	for( p = pPhar->pFirst ; p ; pPrev = p, p = p->pNext ){
		if( p != pEnt ){
			continue;
		}
		if( pPrev ){
			pPrev->pNext = p->pNext;
		}else{
			pPhar->pFirst = p->pNext;
		}
		if( pPhar->pLast == p ){
			pPhar->pLast = pPrev;
		}
		pPhar->nEnt--;
		PharEntFree(pPhar->pVm,p);
		return;
	}
}
/* Would php's write-mode url parser CREATE the archive this url names, none
 * being open? Its splitter has to take an archive name, the name has to be one
 * an executable phar is made under, and nothing may be on disk there yet --
 * a file that is there and did not open is refused the way a missing one is. */
static int PharUrlCreatable(ph7_vm *pVm,const char *zName)
{
	SyBlob sArch;
	int nArch,bExt,rc;
	nArch = PharSplitUrl(pVm,zName,(int)SyStrlen(zName),1,&bExt);
	if( nArch < 1 || !PharNameCreatable(zName,nArch) ){
		return 0;
	}
	SyBlobInit(&sArch,&pVm->sAllocator);
	SyBlobAppend(&sArch,zName,(sxu32)nArch);
	SyBlobNullAppend(&sArch);
	rc = PharPathMissing(pVm,(const char *)SyBlobData(&sArch));
	SyBlobRelease(&sArch);
	return rc;
}
/*
 * unlink(), rename(), mkdir() or rmdir() over a url no open archive answers.
 * php's doors split that url themselves before anything else, each in its own
 * mode. unlink() READS the archive, so it says why the url named none and then
 * that it failed. The other three are write-mode urls, refused unless php could
 * create the archive there -- its splitter must take a name, then the directive
 * is asked, then the name. A name php WOULD create an archive under is not
 * answered here: there php creates it.
 */
static void PharPathOpNoArchive(ph7_context *pCtx,const char *zPath,const char *zDest,
	int eOp,const char *zErr)
{
	ph7_vm *pVm = pCtx->pVm;
	const char *zName = &zPath[sizeof("phar://")-1];
	const char *zFn = ph7_function_name(pCtx);
	int nArch,bExt;
	if( eOp == PHAR_PATHOP_UNLINK ){
		if( zErr == zPharNoArchive ){
			PH7_VmThrowWarningFmt(pVm,"%s(): %s",zFn,
				PharNoArchiveSentence(pVm,zPath,(int)(sizeof("phar://")-1),zName,0));
		}else if( zErr ){
			int bWhole = PharWholeSentence(zErr);
			PH7_VmThrowWarningFmt(pVm,bWhole ? "%s(): %s" : "%s(): phar error: %s",zFn,zErr);
		}
		PH7_VmThrowWarningFmt(pVm,"%s(): phar error: unlink failed",zFn);
		return;
	}
	if( eOp == PHAR_PATHOP_RENAME ){
		if( PharReadonly(pVm) || !PharUrlCreatable(pVm,zName) ){
			PH7_VmThrowWarningFmt(pVm,
				"%s(): phar error: cannot rename \"%s\" to \"%s\": invalid or non-writable url \"%s\"",
				zFn,zPath,zDest ? zDest : "",zPath);
		}
		return;
	}
	nArch = PharSplitUrl(pVm,zName,(int)SyStrlen(zName),1,&bExt);
	if( nArch < 1 ){
		PH7_VmThrowWarningFmt(pVm,eOp == PHAR_PATHOP_MKDIR
			? "%s(): phar error: cannot create directory \"%s\", no phar archive specified"
			: "%s(): phar error: cannot remove directory \"%s\", no phar archive specified, "
			  "or phar archive does not exist",zFn,zPath);
	}else if( PharReadonly(pVm) ){
		PH7_VmThrowWarningFmt(pVm,eOp == PHAR_PATHOP_MKDIR
			? "%s(): phar error: cannot create directory \"%s\", write operations disabled"
			: "%s(): phar error: cannot rmdir directory \"%s\", write operations disabled",
			zFn,zPath);
	}else if( !PharNameCreatable(zName,nArch) ){
		SyBlob sArch;
		SyBlobInit(&sArch,&pVm->sAllocator);
		if( PharUrlHostSpan(zName,nArch) || PharCanonicalPath(pVm,zName,nArch,&sArch) < 1 ){
			/* php names a relative archive as the url wrote it. */
			SyBlobReset(&sArch);
			SyBlobAppend(&sArch,zName,(sxu32)nArch);
		}
		PH7_VmThrowWarningFmt(pVm,
			"%s(): Cannot create phar '%.*s', file extension (or combination) not "
			"recognised or the directory does not exist",
			zFn,(int)SyBlobLength(&sArch),(const char *)SyBlobData(&sArch));
		SyBlobRelease(&sArch);
	}
}
/*
 * rename() over a phar url. It is the one path operation php tells the DESTINATION
 * about, and the only one that can move a whole directory: every entry under the
 * old name is re-prefixed, since a directory is mostly just the names beneath it.
 * Both ends have to be inside the SAME archive -- php refuses the pair rather
 * than copying between two of them.
 */
static int PharRenameOp(ph7_context *pCtx,phl_phar *pPhar,const char *zPath,
	const char *zDest,const char *zName,int nName,phl_phar_ent *pEnt,int bDir)
{
	ph7_vm *pVm = pCtx->pVm;
	phl_phar *pTo;
	phl_phar_ent *p;
	const char *zToEnt,*zErr,*zTo;
	SyBlob sTo;
	int nToEnt = 0,nTo;
	if( zDest == 0 || SyStrnicmp(zDest,"phar://",sizeof("phar://")-1) != 0 ){
		/* php's own sentence, and its rule: a rename never crosses wrappers. */
		PH7_VmThrowWarningFmt(pVm,"%s(): Cannot rename a file across wrapper types",
			ph7_function_name(pCtx));
		ph7_result_bool(pCtx,0);
		return 1;
	}
	if( pPhar->bData ){
		/* A rename is a WRITE-mode url, and php only ever opens one on a name it
		 * could have created the phar under -- which a `.tar` or a `.zip` is not,
		 * whatever `phar.readonly` says. */
		PH7_VmThrowWarningFmt(pVm,
			"%s(): phar error: cannot rename \"%s\" to \"%s\": invalid or non-writable url \"%s\"",
			ph7_function_name(pCtx),zPath,zDest,zPath);
		ph7_result_bool(pCtx,0);
		return 1;
	}
	pTo = PharResolveUrl(pVm,&zDest[sizeof("phar://")-1],
		(int)SyStrlen(zDest) - (int)sizeof("phar://") + 1,&zToEnt,&nToEnt,&zErr);
	if( pTo && pTo->bData ){
		/* php asks the same question of the DESTINATION, and names that end. */
		PH7_VmThrowWarningFmt(pVm,
			"%s(): phar error: cannot rename \"%s\" to \"%s\": invalid or non-writable url \"%s\"",
			ph7_function_name(pCtx),zPath,zDest,zDest);
		ph7_result_bool(pCtx,0);
		return 1;
	}
	if( pTo == 0 && !PharUrlCreatable(pVm,&zDest[sizeof("phar://")-1]) ){
		/* A destination naming no archive is a write-mode url php could not
		 * create one under, and it says so before it compares the two. */
		PH7_VmThrowWarningFmt(pVm,
			"%s(): phar error: cannot rename \"%s\" to \"%s\": invalid or non-writable url \"%s\"",
			ph7_function_name(pCtx),zPath,zDest,zDest);
		ph7_result_bool(pCtx,0);
		return 1;
	}
	if( pTo != pPhar ){
		PH7_VmThrowWarningFmt(pVm,
			"%s(): phar error: cannot rename \"%s\" to \"%s\", not within the same phar archive",
			ph7_function_name(pCtx),zPath,zDest);
		ph7_result_bool(pCtx,0);
		return 1;
	}
	if( pEnt == 0 && !bDir ){
		PH7_VmThrowWarningFmt(pVm,
			"%s(): phar error: cannot rename \"%s\" to \"%s\" from extracted phar archive, "
			"source does not exist",ph7_function_name(pCtx),zPath,zDest);
		ph7_result_bool(pCtx,0);
		return 1;
	}
	SyBlobInit(&sTo,&pVm->sAllocator);
	PharNormalize(zToEnt,nToEnt,&sTo);
	zTo = (const char *)SyBlobData(&sTo);
	nTo = (int)SyBlobLength(&sTo);
	if( nTo < 1 ){
		SyBlobRelease(&sTo);
		ph7_result_bool(pCtx,0);
		return 1;
	}
	/* A name the destination already holds is replaced, as it is on a filesystem. */
	p = PharFindEnt(pPhar,zTo,nTo);
	if( p && p != pEnt ){
		PharEntUnlink(pPhar,p);
	}
	for( p = pPhar->pFirst ; p ; p = p->pNext ){
		const char *z = (const char *)SyBlobData(&p->sName);
		int n = (int)SyBlobLength(&p->sName);
		SyBlob sNew;
		if( n < nName || SyMemcmp(z,zName,(sxu32)nName) != 0
		 || (n > nName && z[nName] != '/') ){
			continue;
		}
		SyBlobInit(&sNew,&pVm->sAllocator);
		SyBlobAppend(&sNew,zTo,(sxu32)nTo);
		if( n > nName ){
			SyBlobAppend(&sNew,&z[nName],(sxu32)(n - nName));
		}
		/* The bytes have to be in memory before the manifest is rewritten: what
		 * is on disk is about to stop being where this entry's offset points. */
		PharEntLoad(pPhar,p);
		SyBlobReset(&p->sName);
		SyBlobAppend(&p->sName,SyBlobData(&sNew),SyBlobLength(&sNew));
		SyBlobRelease(&sNew);
	}
	SyBlobRelease(&sTo);
	PharCommit(pPhar);
	ph7_result_bool(pCtx,1);
	return 1;
}
/*
 * unlink(), rename(), mkdir() and rmdir() over a `phar://` url. php gives its
 * wrapper all four, and each has its own refusal -- which is what the table
 * below is: the doors do not share one sentence, they do not share the
 * `phar.readonly` rule (a data archive's unlink is allowed and its mkdir is
 * not), and only rename is told about a second path.
 *
 * chmod(), chown() and chgrp() are NOT here: php's phar wrapper implements no
 * stream_metadata, so they take the engine's own "Cannot call chmod() for a
 * non-standard stream" -- the sentence vfs.c already writes for every wrapper
 * that has none.
 */
PH7_PRIVATE int PH7_PharPathOp(ph7_context *pCtx,const char *zPath,const char *zDest,int eOp)
{
	ph7_vm *pVm = pCtx->pVm;
	phl_phar *pPhar;
	phl_phar_ent *pEnt;
	const char *zEnt,*zErr,*zName;
	SyBlob sEnt,sHost;
	int nEnt = 0,nName,bDir,bFile,rc = 1;
	pPhar = PharResolveUrl(pVm,&zPath[sizeof("phar://")-1],
		(int)SyStrlen(zPath) - (int)sizeof("phar://") + 1,&zEnt,&nEnt,&zErr);
	if( pPhar == 0 && eOp != PHAR_PATHOP_UNLINK && zErr == zPharNoArchive
	 && !PharReadonly(pVm) && PharUrlCreatable(pVm,&zPath[sizeof("phar://")-1]) ){
		/* mkdir(), rmdir() and rename() parse their url in WRITE mode, and
		 * php's write-mode parser creates the archive a creatable name asks
		 * for. The operation then runs against it, empty: only what commits
		 * (a directory made) puts it on disk. */
		const char *zUrl = &zPath[sizeof("phar://")-1];
		SyBlob sArch;
		int nArch,bExt;
		nArch = PharSplitUrl(pVm,zUrl,(int)SyStrlen(zUrl),1,&bExt);
		SyBlobInit(&sArch,&pVm->sAllocator);
		if( PharCanonicalPath(pVm,zUrl,nArch,&sArch) < 1 ){
			SyBlobReset(&sArch);
			SyBlobAppend(&sArch,zUrl,(sxu32)nArch);
		}
		pPhar = PharNewEmpty(pVm,(const char *)SyBlobData(&sArch),(int)SyBlobLength(&sArch),
			PharFormatFromName((const char *)SyBlobData(&sArch),(int)SyBlobLength(&sArch),0),0);
		SyBlobRelease(&sArch);
		zEnt = &zUrl[nArch];
		nEnt = (int)SyStrlen(zEnt);
	}
	if( pPhar == 0 ){
		PharPathOpNoArchive(pCtx,zPath,zDest,eOp,zErr);
		ph7_result_bool(pCtx,0);
		return 1;
	}
	/* The directive closes an executable archive's write doors; a PharData's
	 * are open, and it is the NAME rather than the directive that stops the two
	 * directory ones below. */
	if( PharReadonly(pVm) && !pPhar->bData ){
		switch( eOp ){
		case PHAR_PATHOP_MKDIR:
			PH7_VmThrowWarningFmt(pVm,
				"%s(): phar error: cannot create directory \"%s\", write operations disabled",
				ph7_function_name(pCtx),zPath);
			break;
		case PHAR_PATHOP_RMDIR:
			PH7_VmThrowWarningFmt(pVm,
				"%s(): phar error: cannot rmdir directory \"%s\", write operations disabled",
				ph7_function_name(pCtx),zPath);
			break;
		case PHAR_PATHOP_RENAME:
			PH7_VmThrowWarningFmt(pVm,
				"%s(): phar error: cannot rename \"%s\" to \"%s\": invalid or non-writable url \"%s\"",
				ph7_function_name(pCtx),zPath,zDest ? zDest : "",zPath);
			break;
		default:
			PH7_VmThrowWarningFmt(pVm,"%s(): %s",ph7_function_name(pCtx),zPharReadonlyStream);
			break;
		}
		ph7_result_bool(pCtx,0);
		return 1;
	}
	{
		/* The host php names: the url's own spelling for an alias or a
		 * relative name. Through an alias the three write-mode doors hand
		 * the alias on as a FILE name to open or create, which one with no
		 * phar extension never is. */
		const char *zHost = 0;
		int bAlias,nHost;
		nHost = PharUrlHost(pVm,pPhar,&zPath[sizeof("phar://")-1],zEnt,&zHost,&bAlias);
		SyBlobInit(&sHost,&pVm->sAllocator);
		if( nHost > 0 ){
			SyBlobAppend(&sHost,zHost,(sxu32)nHost);
		}else{
			SyBlobAppend(&sHost,SyBlobData(&pPhar->sPath),SyBlobLength(&pPhar->sPath));
		}
		SyBlobNullAppend(&sHost);
		if( bAlias && eOp != PHAR_PATHOP_UNLINK && PharFormatFromName(zHost,nHost,0) == 0 ){
			if( eOp == PHAR_PATHOP_RENAME ){
				PH7_VmThrowWarningFmt(pVm,
					"%s(): phar error: cannot rename \"%s\" to \"%s\": invalid or non-writable url \"%s\"",
					ph7_function_name(pCtx),zPath,zDest ? zDest : "",zPath);
			}else{
				PH7_VmThrowWarningFmt(pVm,
					"%s(): Cannot create phar '%.*s', file extension (or combination) not "
					"recognised or the directory does not exist",ph7_function_name(pCtx),nHost,zHost);
			}
			SyBlobRelease(&sHost);
			ph7_result_bool(pCtx,0);
			return 1;
		}
	}
	if( eOp != PHAR_PATHOP_UNLINK ){
		/* The three write-mode doors open the archive for writing. */
		pPhar->bWriteable = 1;
	}
	SyBlobInit(&sEnt,&pVm->sAllocator);
	PharNormalize(zEnt,nEnt,&sEnt);
	SyBlobNullAppend(&sEnt);
	zName = (const char *)SyBlobData(&sEnt);
	nName = (int)SyBlobLength(&sEnt);
	pEnt = nName > 0 ? PharFindEnt(pPhar,zName,nName) : 0;
	bFile = pEnt != 0 && !pEnt->bDir;
	bDir = (pEnt != 0 && pEnt->bDir) || PharDirHasChild(pPhar,zName,nName);
	switch( eOp ){
	case PHAR_PATHOP_UNLINK:
		/* A directory is not a file, and php words its absence the same way. */
		if( bFile ){
			PharEntUnlink(pPhar,pEnt);
			PharCommit(pPhar);
			ph7_result_bool(pCtx,1);
		}else{
			PH7_VmThrowWarningFmt(pVm,"%s(): unlink of \"%s\" failed, file does not exist",
				ph7_function_name(pCtx),zPath);
			ph7_result_bool(pCtx,0);
		}
		break;
	case PHAR_PATHOP_MKDIR:
		if( pPhar->bData ){
			PharNotAPharName(pCtx,(const char *)SyBlobData(&sHost));
			ph7_result_bool(pCtx,0);
		}else if( bFile ){
			PH7_VmThrowWarningFmt(pVm,
				"%s(): phar error: cannot create directory \"%s\" in phar \"%s\", "
				"phar error: path \"%s\" exists and is a not a directory",
				ph7_function_name(pCtx),zName,(const char *)SyBlobData(&sHost),zName);
			ph7_result_bool(pCtx,0);
		}else if( nName < 1 ){
			/* The root is no name at all to php's entry lookup. */
			PH7_VmThrowWarningFmt(pVm,
				"%s(): phar error: cannot create directory \"\" in phar \"%s\", "
				"phar error: invalid path \"\" must not be empty",
				ph7_function_name(pCtx),(const char *)SyBlobData(&sHost));
			ph7_result_bool(pCtx,0);
		}else if( bDir ){
			PH7_VmThrowWarningFmt(pVm,
				"%s(): phar error: cannot create directory \"%s\" in phar \"%s\", "
				"directory already exists",
				ph7_function_name(pCtx),zName,(const char *)SyBlobData(&sHost));
			ph7_result_bool(pCtx,0);
		}else if( PharAddBytes(pCtx,pPhar,zName,nName,"",0,1) == 0 ){
			PharCommit(pPhar);
			ph7_result_bool(pCtx,1);
		}else{
			ph7_result_bool(pCtx,0);
		}
		break;
	case PHAR_PATHOP_RMDIR:
		if( pPhar->bData ){
			PharNotAPharName(pCtx,(const char *)SyBlobData(&sHost));
			ph7_result_bool(pCtx,0);
		}else if( bFile ){
			PH7_VmThrowWarningFmt(pVm,
				"%s(): phar error: cannot remove directory \"%s\" in phar \"%s\", "
				"phar error: path \"%s\" exists and is a not a directory",
				ph7_function_name(pCtx),zName,(const char *)SyBlobData(&sHost),zName);
			ph7_result_bool(pCtx,0);
		}else if( !bDir ){
			PH7_VmThrowWarningFmt(pVm,
				"%s(): phar error: cannot remove directory \"%s\" in phar \"%s\", "
				"directory does not exist",
				ph7_function_name(pCtx),zName,(const char *)SyBlobData(&sHost));
			ph7_result_bool(pCtx,0);
		}else if( PharDirHasChild(pPhar,zName,nName) ){
			PH7_VmThrowWarningFmt(pVm,"%s(): phar error: Directory not empty",
				ph7_function_name(pCtx));
			ph7_result_bool(pCtx,0);
		}else{
			PharEntUnlink(pPhar,pEnt);
			PharCommit(pPhar);
			ph7_result_bool(pCtx,1);
		}
		break;
	default:
		rc = PharRenameOp(pCtx,pPhar,zPath,zDest,zName,nName,pEnt,bDir);
		break;
	}
	SyBlobRelease(&sEnt);
	SyBlobRelease(&sHost);
	return rc;
}
#endif /* PH7_DISABLE_BUILTIN_FUNC */

#ifdef PH7_DISABLE_BUILTIN_FUNC
/* Tiny build: no phar. The two VM lifecycle hooks are called unconditionally,
 * and with no archive ever opened they have nothing to sweep. */
PH7_PRIVATE void PH7_PharVmReset(ph7_vm *pVm){ (void)pVm; }
PH7_PRIVATE void PH7_PharVmRelease(ph7_vm *pVm){ (void)pVm; }
#endif /* PH7_DISABLE_BUILTIN_FUNC */
