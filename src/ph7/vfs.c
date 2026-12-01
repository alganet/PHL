/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <time.h> /* touch() resolves php's "now" default here, not in the driver */

#include <sys/types.h>
#include <sys/stat.h>  /* the shared fstat() shape of a stream's stat answer */
#ifdef __UNIXES__
#include <unistd.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <signal.h>
#include <fnmatch.h>
#include <limits.h>
#endif
/*
 * This file implement a virtual file systems (VFS) for the PH7 engine.
 */
/*
 * Given a string containing the path of a file or directory, this function
 * return the parent directory's path.
 */
PH7_PRIVATE const char * PH7_ExtractDirName(const char *zPath,int nByte,int *pLen)
{
	/* php_dirname: strip any trailing separators, cut at the last remaining one,
	 * then strip trailing separators off the parent too. The previous version
	 * scanned back to the first separator and stopped, so it never coped with a
	 * trailing separator or a run of them: dirname("/a/") answered "/a" instead
	 * of "/", dirname("a//b") answered "a/", and dirname("///") answered "//".
	 * It also answered "." for the empty string, where php answers "". */
	int c,d,iEnd,i;
#ifdef __WINNT__
	const char *zRoot = "\\";
#else
	const char *zRoot = "/";
#endif
	c = d = '/';
#ifdef __WINNT__
	d = '\\';
#endif
#define DIR_IS_SEP(x) ( (int)(x) == c || (int)(x) == d )
	if( nByte < 1 ){
		/* php returns the empty string for the empty path */
		*pLen = 0;
		return "";
	}
#ifdef __WINNT__
	/* zend_dirname on Windows skips a drive spec and works on what follows, so the
	 * drive survives every level: dirname("C:") is "C:" itself, a drive root is
	 * "C:\" (php's DEFAULT_SLASH, whatever the path spelled), and a drive-relative
	 * name has "C:." -- the drive's own working directory -- for its parent. */
	if( nByte >= 2 && SyisAlpha((unsigned char)zPath[0]) && zPath[1] == ':' ){
		static const char zRootUp[] = "A:\\B:\\C:\\D:\\E:\\F:\\G:\\H:\\I:\\J:\\K:\\L:\\M:\\N:\\O:\\P:\\Q:\\R:\\S:\\T:\\U:\\V:\\W:\\X:\\Y:\\Z:\\";
		static const char zRootLo[] = "a:\\b:\\c:\\d:\\e:\\f:\\g:\\h:\\i:\\j:\\k:\\l:\\m:\\n:\\o:\\p:\\q:\\r:\\s:\\t:\\u:\\v:\\w:\\x:\\y:\\z:\\";
		static const char zDotUp[] = "A:.B:.C:.D:.E:.F:.G:.H:.I:.J:.K:.L:.M:.N:.O:.P:.Q:.R:.S:.T:.U:.V:.W:.X:.Y:.Z:.";
		static const char zDotLo[] = "a:.b:.c:.d:.e:.f:.g:.h:.i:.j:.k:.l:.m:.n:.o:.p:.q:.r:.s:.t:.u:.v:.w:.x:.y:.z:.";
		const char *zRest = &zPath[2];
		int nRest = nByte - 2;
		int bUp = zPath[0] >= 'A' && zPath[0] <= 'Z';
		int iDrive = (bUp ? zPath[0] - 'A' : zPath[0] - 'a') * 3;
		if( nRest == 0 ){
			*pLen = 2;
			return zPath;
		}
		iEnd = nRest;
		while( iEnd > 0 && DIR_IS_SEP(zRest[iEnd - 1]) ){
			iEnd--;
		}
		if( iEnd == 0 ){
			*pLen = 3;
			return &(bUp ? zRootUp : zRootLo)[iDrive];
		}
		i = iEnd;
		while( i > 0 && !DIR_IS_SEP(zRest[i - 1]) ){
			i--;
		}
		if( i == 0 ){
			*pLen = 3;
			return &(bUp ? zDotUp : zDotLo)[iDrive];
		}
		while( i > 0 && DIR_IS_SEP(zRest[i - 1]) ){
			i--;
		}
		if( i == 0 ){
			*pLen = 3;
			return &(bUp ? zRootUp : zRootLo)[iDrive];
		}
		*pLen = i + 2;
		return zPath;
	}
#endif
	iEnd = nByte;
	while( iEnd > 0 && DIR_IS_SEP(zPath[iEnd - 1]) ){
		iEnd--;
	}
	if( iEnd == 0 ){
		/* The path is nothing but separators: the root is its own parent */
		*pLen = (int)sizeof(char);
		return zRoot;
	}
	/* Walk back to the separator that ends the parent directory */
	i = iEnd;
	while( i > 0 && !DIR_IS_SEP(zPath[i - 1]) ){
		i--;
	}
	if( i == 0 ){
		/* No separator at all,return "." as the current directory */
		*pLen = (int)sizeof(char);
		return ".";
	}
	/* Drop the separator, plus any that repeat before it */
	while( i > 1 && DIR_IS_SEP(zPath[i - 1]) ){
		i--;
	}
	if( i == 1 && DIR_IS_SEP(zPath[0]) ){
		*pLen = (int)sizeof(char);
		return zRoot;
	}
	*pLen = i;
	return zPath;
#undef DIR_IS_SEP
}
/*
 * php_basename: drop any trailing separators, then answer what follows the last
 * remaining one. Shared by basename() and pathinfo() — they used to hand-roll the
 * same walk separately, and pathinfo()'s copy kept the trailing separator run
 * (`pathinfo("/var/www/")` answered basename "" where php answers "www").
 */
#ifdef __WINNT__
/* php's _is_basename_start(): is the ':' at zPos the end of a drive spec (`c:`), at
 * the start of the path or right after a separator -- or after another such spec? */
static int VfsWinBasenameStart(const char *zStart,const char *zPos)
{
	if( zPos - zStart >= 1 && zPos[-1] != '/' && zPos[-1] != '\\' ){
		if( zPos - zStart == 1 ){
			return 1;
		}else if( zPos[-2] == '/' || zPos[-2] == '\\' ){
			return 1;
		}else if( zPos[-2] == ':' && VfsWinBasenameStart(zStart,zPos - 2) ){
			return 1;
		}
	}
	return 0;
}
#endif
PH7_PRIVATE const char * PH7_ExtractBaseName(const char *zPath,int nByte,int *pLen)
{
	int c,d,iEnd,i;
#ifdef __WINNT__
	{
		/* php_basename on Windows: a drive spec's ':' is a separator too, both while
		 * the trailing run is stripped and while the name is walked back -- which is
		 * why basename("C:\\") is "C" and basename("c:file.txt") is "file.txt". */
		const char *zEnd = zPath + nByte - 1;
		const char *zBeg;
		while( zEnd >= zPath && (*zEnd == '/' || *zEnd == '\\'
				|| (*zEnd == ':' && VfsWinBasenameStart(zPath,zEnd))) ){
			zEnd--;
		}
		if( zEnd < zPath ){
			*pLen = 0;
			return "";
		}
		zBeg = zEnd;
		zEnd++;
		while( zBeg > zPath && zBeg[-1] != '/' && zBeg[-1] != '\\' ){
			if( zBeg[-1] == ':' && VfsWinBasenameStart(zPath,zBeg - 1) ){
				break;
			}
			zBeg--;
		}
		*pLen = (int)(zEnd - zBeg);
		return zBeg;
	}
#endif
	c = d = '/';
#ifdef __WINNT__
	d = '\\';
#endif
#define DIR_IS_SEP(x) ( (int)(x) == c || (int)(x) == d )
	iEnd = nByte;
	while( iEnd > 0 && DIR_IS_SEP(zPath[iEnd - 1]) ){
		iEnd--;
	}
	if( iEnd < 1 ){
		/* Empty, or nothing but separators: php answers the empty string */
		*pLen = 0;
		return "";
	}
	i = iEnd;
	while( i > 0 && !DIR_IS_SEP(zPath[i - 1]) ){
		i--;
	}
	*pLen = iEnd - i;
	return &zPath[i];
#undef DIR_IS_SEP
}
/*
 * php's `ValueError: Path must not be empty`, raised by its STREAM LAYER before
 * anything is looked up -- so every door that opens one gets it, unqualified by
 * a function name, and a program that hands `''` to file_get_contents() catches
 * an exception rather than reading a warning and a false.
 *
 * Three doors say it in their own words instead, naming the argument
 * (parse_ini_file, scandir, and the DirectoryIterator/DOM constructors that
 * already did), and the STAT family says nothing at all: an empty path there is
 * a silent false, where a missing one is php's `stat failed for` warning.
 *
 * Answers 1 once the exception is raised, which is the caller's cue to return.
 */
PH7_PRIVATE int PH7_VfsEmptyPathRefused(ph7_context *pCtx,int nPath)
{
	if( nPath > 0 ){
		return 0;
	}
	PH7_VmThrowException(pCtx,"ValueError","Path must not be empty");
	return 1;
}
/*
 * Is this path already anchored -- a leading slash, or a drive prefix on
 * Windows? Everything else resolves against the working directory.
 */
PH7_PRIVATE int PH7_VfsPathIsAbsolute(const char *zPath,int nPath)
{
	if( nPath < 1 ){
		return 0;
	}
	if( zPath[0] == '/' ){
		return 1;
	}
#ifdef __WINNT__
	if( zPath[0] == '\\' ){
		return 1;
	}
	if( nPath > 2 && zPath[1] == ':' && (zPath[2] == '/' || zPath[2] == '\\') ){
		return 1;
	}
#endif
	return 0;
}
/*
 * php's `expand_filepath()`: the absolute form of a name, built without asking
 * the filesystem anything. Two extensions run every filename they are given
 * through it -- ext/sqlite3 before it hands one to the library, and ext/zip for
 * the `filename` property a script reads back -- and both need the same two
 * properties: a relative name resolves against the working directory, and a
 * name that does not EXIST expands just as well as one that does.
 *
 * The `.` and `..` segments are collapsed HERE rather than by the filesystem,
 * which is php's own behaviour: `sub/../db` names `db` even when no `sub`
 * directory exists, where handing the OS the uncollapsed path is ENOENT.
 *
 * The result is NUL-terminated without counting the byte, so it is both a
 * length-carrying blob and a C string.
 */
PH7_PRIVATE void PH7_VfsExpandPath(ph7_context *pCtx,const char *zPath,int nPath,SyBlob *pOut)
{
	SyBlob sRaw;
	const char *z;
	sxu32 n,nRoot,nRaw;
	SyBlobInit(pOut,&pCtx->pVm->sAllocator);
	SyBlobInit(&sRaw,&pCtx->pVm->sAllocator);
	if( !PH7_VfsPathIsAbsolute(zPath,nPath) ){
		/* the VFS answers through the context's RESULT slot, which the caller
		 * overwrites with its own return value afterwards */
		const ph7_vfs *pVfs = pCtx->pVm->pEngine->pVfs;
		PH7_MemObjRelease(pCtx->pRet);
		if( pVfs && pVfs->xGetcwd && pVfs->xGetcwd(pCtx) == PH7_OK
		 && (pCtx->pRet->iFlags & MEMOBJ_STRING) != 0 ){
			SyBlobAppend(&sRaw,SyBlobData(&pCtx->pRet->sBlob),
				SyBlobLength(&pCtx->pRet->sBlob));
		}
		PH7_MemObjRelease(pCtx->pRet);
		SyBlobAppend(&sRaw,PH7_PATH_SEP_STR,sizeof(PH7_PATH_SEP_STR)-1);
	}
	if( nPath > 0 ){
		SyBlobAppend(&sRaw,zPath,(sxu32)nPath);
	}
	/* Keep the root -- a leading slash, or a drive prefix -- and rebuild the
	 * rest segment by segment. */
	z = (const char *)SyBlobData(&sRaw);
	nRaw = SyBlobLength(&sRaw);
	nRoot = 0;
#ifdef __WINNT__
	if( nRaw > 1 && z[1] == ':' ){
		nRoot = 2;
	}
#endif
	/* php's IS_SLASH: a backslash separates only on Windows. Elsewhere it is an
	 * ordinary byte of a name -- `folder\with\backslashes` is ONE directory. */
#ifdef __WINNT__
#define VFS_EXPAND_IS_SLASH(c) ((c) == '/' || (c) == '\\')
#else
#define VFS_EXPAND_IS_SLASH(c) ((c) == '/')
#endif
	if( nRoot < nRaw && VFS_EXPAND_IS_SLASH(z[nRoot]) ){
		++nRoot;
	}
	SyBlobAppend(pOut,z,nRoot);
	for( n = nRoot ; n < nRaw ; ){
		sxu32 nStart = n;
		sxu32 nSeg;
		while( n < nRaw && !VFS_EXPAND_IS_SLASH(z[n]) ){
			++n;
		}
		nSeg = n - nStart;
		if( n < nRaw ){
			++n;   /* step past the separator */
		}
		if( nSeg == 0 || (nSeg == 1 && z[nStart] == '.') ){
			continue;   /* `//` and `.` name the directory they stand in */
		}
		if( nSeg == 2 && z[nStart] == '.' && z[nStart+1] == '.' ){
			/* pop the previous segment; `..` above the root is the root */
			sxu32 nHave = SyBlobLength(pOut);
			while( nHave > nRoot && ((char *)SyBlobData(pOut))[nHave-1] != PH7_PATH_SEP ){
				--nHave;
			}
			if( nHave > nRoot ){
				--nHave;   /* and the separator that held it */
			}
			pOut->nByte = nHave;   /* the blob has no truncate of its own */
			continue;
		}
		if( SyBlobLength(pOut) > nRoot ){
			/* php's expansion writes the PLATFORM's separator, which is what a
			 * name it hands back reads as: ext/zip's `filename` property is the
			 * one surface that shows it, and a Windows one there is spelled
			 * with backslashes exactly as php spells it. */
			SyBlobAppend(pOut,PH7_PATH_SEP_STR,sizeof(PH7_PATH_SEP_STR)-1);
		}
		SyBlobAppend(pOut,&z[nStart],nSeg);
	}
	SyBlobRelease(&sRaw);
	SyBlobNullAppend(pOut);
}
/*
 * php's open_basedir (main/fopen_wrappers.c), ported: the directive is a list of
 * directories, and a path a plain-file door is handed must resolve inside one of
 * them. The list separator is the platform's PATH separator; on Windows the
 * comparison ignores case, as php's strncasecmp does.
 */
#ifdef __WINNT__
#define VFS_BASEDIR_LIST_SEP  ';'
#define VFS_BASEDIR_MAXPATH   2048
#define VFS_BASEDIR_NCMP(A,B,N) SyStrnicmp(A,B,N)
#define VFS_BASEDIR_IS_SEP(c) ((c) == '\\' || (c) == '/')
#else
#define VFS_BASEDIR_LIST_SEP  ':'
#define VFS_BASEDIR_MAXPATH   4096
#define VFS_BASEDIR_NCMP(A,B,N) SyMemcmp(A,B,N)
#define VFS_BASEDIR_IS_SEP(c) ((c) == '/')
#endif
/* A VFS op that answers through a context's result slot, asked from C. */
static int VfsBasedirAsk(ph7_vm *pVm,int (*xOp)(const char *,ph7_context *),const char *zPath,SyBlob *pOut)
{
	ph7_context sCtx;
	ph7_value sRes;
	int rc = -1;
	if( xOp == 0 ){
		return -1;
	}
	PH7_MemObjInit(pVm,&sRes);
	VmInitCallContext(&sCtx,pVm,0,&sRes,0);
	if( xOp(zPath,&sCtx) == PH7_OK && (sRes.iFlags & MEMOBJ_STRING) ){
		SyBlobReset(pOut);
		SyBlobAppend(pOut,SyBlobData(&sRes.sBlob),SyBlobLength(&sRes.sBlob));
		SyBlobNullAppend(pOut);
		rc = 0;
	}
	VmReleaseCallContext(&sCtx);
	PH7_MemObjRelease(&sRes);
	return rc;
}
static void VfsBasedirExpand(ph7_vm *pVm,const char *zPath,SyBlob *pOut)
{
	ph7_context sCtx;
	ph7_value sRes;
	PH7_MemObjInit(pVm,&sRes);
	VmInitCallContext(&sCtx,pVm,0,&sRes,0);
	PH7_VfsExpandPath(&sCtx,zPath,(int)SyStrlen(zPath),pOut);
	VmReleaseCallContext(&sCtx);
	PH7_MemObjRelease(&sRes);
}
/*
 * php_check_specific_open_basedir(): 0 when zPath lies inside zBase. The path is
 * expanded, then realpath'd -- and while that fails, its last segment is dropped
 * until an ancestor resolves, so a file that does not exist yet is judged by the
 * directory it would be made in (and a broken symbolic link by its target).
 */
static int VfsBasedirSpecific(ph7_vm *pVm,const char *zBase,const char *zPath)
{
	const ph7_vfs *pVfs = pVm->pEngine->pVfs;
	SyBlob sName,sTmp,sBase,sLocal;
	sxu32 nName,nBase,nPathLen;
	const char *zName;
	int nNest = 0,rc = -1;
	if( SyStrlen(zPath) > VFS_BASEDIR_MAXPATH - 1 ){
		return -1;
	}
	SyBlobInit(&sTmp,&pVm->sAllocator);
	SyBlobInit(&sLocal,&pVm->sAllocator);
	/* basedir "." is the working directory */
	if( zBase[0] == '.' && zBase[1] == 0 && pVfs && pVfs->xGetcwd ){
		ph7_context sCtx;
		ph7_value sRes;
		PH7_MemObjInit(pVm,&sRes);
		VmInitCallContext(&sCtx,pVm,0,&sRes,0);
		if( pVfs->xGetcwd(&sCtx) == PH7_OK && (sRes.iFlags & MEMOBJ_STRING) ){
			SyBlobAppend(&sLocal,SyBlobData(&sRes.sBlob),SyBlobLength(&sRes.sBlob));
		}
		VmReleaseCallContext(&sCtx);
		PH7_MemObjRelease(&sRes);
	}
	if( SyBlobLength(&sLocal) == 0 ){
		SyBlobAppend(&sLocal,zBase,SyStrlen(zBase));
	}
	SyBlobNullAppend(&sLocal);
	VfsBasedirExpand(pVm,zPath,&sName);
	nPathLen = SyBlobLength(&sName);
	SyBlobAppend(&sTmp,SyBlobData(&sName),nPathLen);
	SyBlobNullAppend(&sTmp);
	while( VfsBasedirAsk(pVm,pVfs ? pVfs->xRealpath : 0,(const char *)SyBlobData(&sTmp),&sName) != 0 ){
		char *zTmp;
		sxu32 n;
		if( nNest == 0 && pVfs ){
			SyBlob sLink;
			SyBlobInit(&sLink,&pVm->sAllocator);
			if( VfsBasedirAsk(pVm,pVfs->xReadlink,(const char *)SyBlobData(&sTmp),&sLink) == 0 ){
				/* a broken symbolic link: judge where it points */
				SyBlobReset(&sTmp);
				SyBlobAppend(&sTmp,SyBlobData(&sLink),SyBlobLength(&sLink));
				SyBlobNullAppend(&sTmp);
			}
			SyBlobRelease(&sLink);
		}
		zTmp = (char *)SyBlobData(&sTmp);
		n = SyBlobLength(&sTmp);
		while( n > 0 && !VFS_BASEDIR_IS_SEP(zTmp[n-1]) ){
			n--;
		}
		if( n == 0 ){
			/* none of the path's components exist */
			goto done;
		}
		nPathLen = n;
#ifdef __WINNT__
		if( nPathLen > 1 && zTmp[nPathLen-2] == ':' ){
			if( nPathLen != 3 ){
				goto done;
			}
			zTmp[nPathLen] = 0;   /* this is c:\ */
			sTmp.nByte = nPathLen;
		}else
#endif
		{
			zTmp[nPathLen-1] = 0;
			sTmp.nByte = nPathLen - 1;
		}
		if( zTmp[0] == 0 ){
			/* never hand realpath an empty string: that is the working directory */
			break;
		}
		nNest++;
	}
	/* the allowed directory, expanded (not realpath'd), always ending in a separator */
	VfsBasedirExpand(pVm,(const char *)SyBlobData(&sLocal),&sBase);
	nBase = SyBlobLength(&sBase);
	if( nBase == 0 || ((const char *)SyBlobData(&sBase))[nBase-1] != PH7_PATH_SEP ){
		SyBlobAppend(&sBase,PH7_PATH_SEP_STR,1);
		nBase++;
	}
	SyBlobNullAppend(&sBase);
	nName = SyBlobLength(&sName);
	if( nPathLen > 0 && VFS_BASEDIR_IS_SEP(((const char *)SyBlobData(&sTmp))[nPathLen-1])
	 && nName > 0 && ((const char *)SyBlobData(&sName))[nName-1] != PH7_PATH_SEP ){
		SyBlobAppend(&sName,PH7_PATH_SEP_STR,1);
		nName++;
	}
	SyBlobNullAppend(&sName);
	zName = (const char *)SyBlobData(&sName);
	if( nName >= nBase && VFS_BASEDIR_NCMP(zName,(const char *)SyBlobData(&sBase),nBase) == 0 ){
		/* (the base always ends in a separator, so a prefix match is a directory match) */
		rc = 0;
	}else if( nBase == nName + 1 && VFS_BASEDIR_NCMP(zName,(const char *)SyBlobData(&sBase),nName) == 0 ){
		rc = 0;   /* /openbasedir/ and /openbasedir are the same directory */
	}
	SyBlobRelease(&sBase);
done:
	SyBlobRelease(&sName);
	SyBlobRelease(&sTmp);
	SyBlobRelease(&sLocal);
	return rc;
}
/* See ph7int.h. */
PH7_PRIVATE int PH7_VmBasedirAllows(ph7_vm *pVm,const char *zPath)
{
	const char *zList = (const char *)SyBlobData(&pVm->sOpenBasedir);
	sxu32 nList = SyBlobLength(&pVm->sOpenBasedir);
	SyBlob sOne;
	sxu32 n = 0;
	int bIn = 0;
	if( nList == 0 || zList[0] == 0 ){
		return 1;   /* nothing to check */
	}
	if( SyStrlen(zPath) > VFS_BASEDIR_MAXPATH - 1 ){
		return 0;
	}
	SyBlobInit(&sOne,&pVm->sAllocator);
	while( n < nList && zList[n] && !bIn ){
		sxu32 nStart = n;
		while( n < nList && zList[n] && zList[n] != VFS_BASEDIR_LIST_SEP ){
			n++;
		}
		SyBlobReset(&sOne);
		SyBlobAppend(&sOne,&zList[nStart],n - nStart);
		SyBlobNullAppend(&sOne);
		if( n - nStart > 0 && VfsBasedirSpecific(pVm,(const char *)SyBlobData(&sOne),zPath) == 0 ){
			bIn = 1;
		}
		if( n < nList && zList[n] == VFS_BASEDIR_LIST_SEP ){
			n++;
		}
	}
	SyBlobRelease(&sOne);
	return bIn;
}
/* See ph7int.h. */
PH7_PRIVATE int PH7_VmBasedirRefused(ph7_vm *pVm,const char *zFunc,const char *zPath)
{
	if( PH7_VmBasedirAllows(pVm,zPath) ){
		return 0;
	}
	if( SyStrlen(zPath) > VFS_BASEDIR_MAXPATH - 1 ){
		PH7_VmThrowWarningFmt(pVm,
			"%s(): File name is longer than the maximum allowed path length on this platform (%d): %s",
			zFunc ? zFunc : "",VFS_BASEDIR_MAXPATH,zPath);
		errno = EINVAL;
		return 1;
	}
	PH7_VmThrowWarningFmt(pVm,
		"%s(): open_basedir restriction in effect. File(%s) is not within the allowed path(s): (%s)",
		zFunc ? zFunc : "",zPath,(const char *)SyBlobData(&pVm->sOpenBasedir));
	errno = EPERM;
	return 1;
}
/* See ph7int.h. */
PH7_PRIVATE int PH7_VfsBasedirRefused(ph7_context *pCtx,const char *zPath)
{
	char zFn[64];
	if( SyBlobLength(&pCtx->pVm->sOpenBasedir) == 0 ){
		return 0;
	}
	return PH7_VmBasedirRefused(pCtx->pVm,PH7_CtxDiagFuncName(pCtx,zFn,(int)sizeof(zFn)),zPath);
}
/*
 * php's OnUpdateBaseDir at RUNTIME: a script may only TIGHTEN the list -- every
 * entry of the new one must already be allowed -- and what is stored is each
 * entry expanded. An empty value is refused outright. Answers 0 (pOut filled)
 * or -1.
 */
PH7_PRIVATE int PH7_VmBasedirTighten(ph7_vm *pVm,const char *zVal,sxu32 nVal,SyBlob *pOut)
{
	SyBlob sOne,sExp;
	sxu32 n = 0;
	int rc = 0;
	SyBlobReset(pOut);
	if( nVal == 0 ){
		return -1;
	}
	SyBlobInit(&sOne,&pVm->sAllocator);
	while( n < nVal && zVal[n] ){
		sxu32 nStart = n;
		while( n < nVal && zVal[n] && zVal[n] != VFS_BASEDIR_LIST_SEP ){
			n++;
		}
		SyBlobReset(&sOne);
		SyBlobAppend(&sOne,&zVal[nStart],n - nStart);
		SyBlobNullAppend(&sOne);
		VfsBasedirExpand(pVm,(const char *)SyBlobData(&sOne),&sExp);
		if( n > nStart && VFS_BASEDIR_IS_SEP(zVal[n-1]) && SyBlobLength(&sExp) > 0
		 && ((const char *)SyBlobData(&sExp))[SyBlobLength(&sExp)-1] != PH7_PATH_SEP ){
			/* php's expansion keeps a trailing separator */
			SyBlobAppend(&sExp,PH7_PATH_SEP_STR,1);
			SyBlobNullAppend(&sExp);
		}
		if( !PH7_VmBasedirAllows(pVm,(const char *)SyBlobData(&sExp)) ){
			SyBlobRelease(&sExp);
			rc = -1;
			break;
		}
		if( SyBlobLength(pOut) > 0 ){
			char c = VFS_BASEDIR_LIST_SEP;
			SyBlobAppend(pOut,&c,1);
		}
		SyBlobAppend(pOut,SyBlobData(&sExp),SyBlobLength(&sExp));
		SyBlobRelease(&sExp);
		if( n < nVal && zVal[n] == VFS_BASEDIR_LIST_SEP ){
			n++;
		}
	}
	SyBlobRelease(&sOne);
	if( rc == 0 ){
		SyBlobNullAppend(pOut);
	}
	return rc;
}
/*
 * Compile the VFS implementations when builtins are enabled OR when disk I/O
 * is explicitly enabled (i.e. PH7_DISABLE_DISK_IO is NOT defined).
 */
#ifndef PH7_DISABLE_DISK_IO
/*
 * strerror() trips MSVC's C4996 "may be unsafe" deprecation under /WX. It is a
 * standard C function we use deliberately to mirror php's IO error text; wrap it
 * once with the deprecation suppressed. The pragma is _MSC_VER-guarded so the
 * GCC/-Werror Linux build never sees an unknown-pragma warning.
 */
PH7_PRIVATE const char * VfsStrerror(int iErr)
{
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable:4996)
#endif
	return strerror(iErr);
#if defined(_MSC_VER)
#pragma warning(pop)
#endif
}
/*
 * php's non-open IO failures: "unlink(/nope): No such file or directory".
 * PH7 returned FALSE in SILENCE for unlink/rmdir/mkdir/rename/chdir/opendir/scandir and
 * filesize, so a script could not tell a failed operation from a successful one without
 * checking the return value it never got told to check.
 */
static void VfsThrowSysWarning(ph7_context *pCtx,const char *zPath)
{
	PH7_VmThrowWarningFmt(pCtx->pVm,"%s(%s): %s",
		ph7_function_name(pCtx),zPath ? zPath : "",VfsStrerror(errno));
}
/*
 * php's "fopen(data://x): Failed to open stream: rfc2397: no comma in URL".
 *
 * Two things in that sentence were this engine's own. The NAME was whatever
 * PH7_VmGetStreamDevice() left after the scheme, so a wrapper's failure blamed
 * a path the script never wrote (`fopen(x)`, `fopen(nosuchthing)`); it is the
 * whole URI when the caller is reporting the open that lookup resolved, which
 * is what the pointer it handed back identifies. And the REASON was errno --
 * which only the plain-file wrapper sets, so every other one reported whatever
 * errno happened to be lying around, including `Success` for a failed open.
 * php's reason is the wrapper's: its own sentence when it logged one, and a
 * flat "operation failed" when it did not.
 */
/*
 * The errno a stream OPEN reports, which is not always the one the system left.
 *
 * php's plain-file opener expands the whole path before it opens anything, so a
 * name whose parent is a FILE rather than a directory fails there and reports
 * `No such file or directory` -- where the open itself would have said `Not a
 * directory`. The substitution belongs to the OPEN and to nothing else: an
 * opendir(), an unlink(), a rename(), a touch() and a mkdir() on the same name
 * all report ENOTDIR under php, and it is only what a script reads after
 * `Failed to open stream:` that changes.
 */
PH7_PRIVATE const char * PH7_VfsOpenStrerror(int iErr)
{
#ifdef ENOTDIR
	if( iErr == ENOTDIR ){
		iErr = ENOENT;
	}
#endif
	return VfsStrerror(iErr);
}
/*
 * What a failed open reports: the name the script WROTE (a wrapper was handed
 * the scheme-stripped remainder, and the url it came from is put back) and the
 * wrapper's own reason, else the system's. Shared with SplFileObject, which
 * promotes the very same warning to a RuntimeException.
 */
PH7_PRIVATE const char * PH7_VfsOpenFailure(ph7_vm *pVm,const char *zFile,
	const char **pzName,int *pnName)
{
	*pzName = zFile ? zFile : "";
	*pnName = (int)SyStrlen(*pzName);
	if( zFile != 0 && zFile == pVm->zBasedirTail && SyBlobLength(&pVm->sBasedirName) > 0 ){
		/* open_basedir refused what the include_path walk RESOLVED it to */
		*pzName = (const char *)SyBlobData(&pVm->sBasedirName);
		*pnName = (int)SyBlobLength(&pVm->sBasedirName);
		return pVm->zOpenErr ? pVm->zOpenErr : PH7_VfsOpenStrerror(errno);
	}
	if( zFile != 0 && zFile == pVm->zOpenUriTail && pVm->zOpenUri != 0 ){
		*pzName = pVm->zOpenUri;
		*pnName = pVm->nOpenUri;
	}
	return pVm->zOpenErr ? pVm->zOpenErr : PH7_VfsOpenStrerror(errno);
}
PH7_PRIVATE void VfsThrowOpenWarning(ph7_context *pCtx,const char *zFile)
{
	ph7_vm *pVm = pCtx->pVm;
	const char *zName,*zWhy;
	char zFn[64];
	int nName,nHead,nDots,iTail;
	if( PH7_CALLBACK_UNWOUND(pVm->nBoundaryRc) || pVm->pHeldExc ){
		/* The wrapper's own stream_open() threw -- or setting the wrapper up
		 * did (UwrapSetContext), or the wrapper left one pending for the call:
		 * php shows no wrapper error while an exception is pending
		 * (php_stream_display_wrapper_errors), so the script sees the
		 * exception alone -- under `@` or not. */
		return;
	}
	zWhy = PH7_VfsOpenFailure(pVm,zFile,&zName,&nName);
	PH7_VfsStripUrlPasswd(zName,nName,&nHead,&nDots,&iTail);
	PH7_VmThrowWarningFmt(pVm,"%s(%.*s%.*s%.*s): Failed to open stream: %s",
		PH7_CtxDiagFuncName(pCtx,zFn,(int)sizeof(zFn)),nHead,zName,nDots,"...",
		nName - iTail,&zName[iTail],zWhy);
}
/*
 * php's answer when NO wrapper will take a name is a reason of its own, raised
 * before the operation's own failure and naming the scheme the script wrote:
 *
 *   file_get_contents(): Unable to find the wrapper "zzz" - did you forget to
 *   enable it when you configured PHP?
 *
 * PHL raised one PH7-specific sentence -- "No such stream device,PH7 is
 * returning FALSE" -- which names neither the function's argument nor what was
 * wrong with it, and two more call sites had a third wording of their own.
 */
PH7_PRIVATE void VfsThrowNoDeviceWarning(ph7_context *pCtx,const char *zUri,int bDir)
{
	char zFn[64];
	/* php names the function the SCRIPT called: a prelude builtin's own name,
	 * not the host builtin it delegated the open to (PH7_CtxDiagFuncName). */
	const char *zFunc = PH7_CtxDiagFuncName(pCtx,zFn,(int)sizeof(zFn));
	const char *zWhat = bDir ? "directory" : "stream";
	int nScheme = 0;
	if( zUri == 0 ){
		zUri = "";
	}
	if( PH7_VmStreamDeviceIsRemoteHost(zUri,-1,&nScheme) ){
		/* A wrapper WAS found for the scheme and refused the name, which php
		 * words differently from a scheme nothing is registered under. */
		PH7_VmThrowWarningFmt(pCtx->pVm,"%s(): Remote host file access not supported, %s",
			zFunc,zUri);
		PH7_VmThrowWarningFmt(pCtx->pVm,
			"%s(%s): Failed to open %s: no suitable wrapper could be found",zFunc,zUri,zWhat);
		return;
	}
	if( nScheme > 0 ){
		PH7_VmThrowWarningFmt(pCtx->pVm,
			"%s(): Unable to find the wrapper \"%.*s\" - did you forget to enable it when you configured PHP?",
			zFunc,nScheme,zUri);
	}
	/* A name with no scheme is the plain-files wrapper's, and that is the ONE
	 * php reports as switched off rather than missing: its fallback branch runs
	 * after the hash lookup, so an explicit `file://` gets both sentences and a
	 * bare path only the second. Every other unregistered wrapper is
	 * indistinguishable from one that never existed, and php words it that way. */
	if( (nScheme == 0
	  || (nScheme == (int)sizeof("file")-1 && SyStrnicmp(zUri,"file",sizeof("file")-1) == 0))
	 && PH7_VmStreamSchemeDisabled(pCtx->pVm,"file",(int)sizeof("file")-1) ){
		PH7_VmThrowWarningFmt(pCtx->pVm,
			"%s(): file:// wrapper is disabled in the server configuration",zFunc);
		PH7_VmThrowWarningFmt(pCtx->pVm,
			"%s(%s): Failed to open %s: no suitable wrapper could be found",zFunc,zUri,zWhat);
		return;
	}
	PH7_VmThrowWarningFmt(pCtx->pVm,
		"%s(%s): Failed to open %s: No such file or directory",zFunc,zUri,zWhat);
}
/*
 * The FIRST half of the sentence above, on its own: php's
 * `Unable to find the wrapper "zzz" - did you forget to enable it when you
 * configured PHP?`. A caller that resolves a wrapper WITHOUT opening anything
 * (get_headers()) reports only this one -- the failed-open line under it comes
 * from the open, and there is none.
 */
PH7_PRIVATE void VfsThrowUnknownWrapperWarning(ph7_context *pCtx,const char *zUri)
{
	char zFn[64];
	int nScheme = 0;
	if( zUri == 0 ){
		zUri = "";
	}
	PH7_VmStreamDeviceIsRemoteHost(zUri,-1,&nScheme);
	if( nScheme > 0 ){
		PH7_VmThrowWarningFmt(pCtx->pVm,
			"%s(): Unable to find the wrapper \"%.*s\" - did you forget to enable it when you configured PHP?",
			PH7_CtxDiagFuncName(pCtx,zFn,(int)sizeof(zFn)),nScheme,zUri);
	}
}
/*
 * A scheme NOBODY is registered under is not a refusal in php: its lookup warns,
 * FORGETS the protocol, and hands the whole uri -- scheme and all -- to the
 * plain-files wrapper, which resolves it against the filesystem like any other
 * relative name. So `file_get_contents('zzz://hit.php')` warns once and then
 * READS ./zzz:/hit.php, and `scandir('zzz://')` lists that directory, where this
 * engine warned twice and answered FALSE. Every door that opens a url wants that
 * behaviour, and reading the lookup's NULL as "no wrapper will take this" left
 * the fallback stated in the include door alone.
 *
 * Two cases keep the refusal, because php reaches no fallback for them either:
 *
 *   file://host/path  -- a wrapper WAS found and declined the name, which php
 *                        words as its own sentence (see VfsThrowNoDeviceWarning).
 *   file:// disabled  -- php's fallback branch IS the plain-files wrapper, so a
 *                        configuration that switched it off has nothing to fall
 *                        back to.
 *
 * A scheme that is merely SUPPRESSED falls back with the rest: php cannot tell an
 * unregistered wrapper from one that never existed, and neither can a script.
 *
 * *pzUri is in/out exactly as PH7_VmGetStreamDevice leaves it -- advanced past a
 * scheme some wrapper answered for, and left at the WHOLE uri when the fallback
 * takes it, which is the string the plain-files wrapper is meant to see.
 */
PH7_PRIVATE const ph7_io_stream * PH7_VfsStreamDeviceOrFile(
	ph7_context *pCtx,     /* Call context, for the warning's function name */
	const char **pzUri,    /* IN: full uri. OUT: what the wrapper is handed */
	int nByte              /* *pzUri length */
	)
{
	const char *zUri = *pzUri;
	const ph7_io_stream *pStream;
	int nScheme = 0;
	pStream = PH7_VmGetStreamDevice(pCtx->pVm,pzUri,nByte);
	if( pStream != 0 ){
		return pStream;
	}
	if( PH7_VmStreamDeviceIsRemoteHost(zUri,nByte,&nScheme) || nScheme < 1 ){
		return 0;
	}
	if( PH7_VmStreamSchemeDisabled(pCtx->pVm,"file",(int)sizeof("file")-1) ){
		return 0;
	}
	VfsThrowUnknownWrapperWarning(pCtx,zUri);
	*pzUri = zUri;
	return PH7_VmFindStreamDevice(pCtx->pVm,"file",(int)sizeof("file")-1);
}
/*
 * php's stat-failure warning: `filemtime(): stat failed for /nope`, and
 * `filetype(): Lstat failed for /nope` for the two members that LSTAT. php raises
 * it from php_stat() for the whole family and answers FALSE; PHL answered the
 * VFS's raw -1 (or the string "unknown") for most of them, in silence -- and -1 is
 * TRUTHY, so `if (filemtime($f))` took the found branch for a file that is not
 * there and `filemtime($a) > filemtime($b)` compared a real time against it.
 */
static void VfsThrowStatWarning(ph7_context *pCtx,const char *zPath,int bLstat)
{
	if( zPath == 0 || zPath[0] == 0 ){
		/* php's stat family says NOTHING about an empty path -- it answers the
		 * same FALSE a missing one gets and skips the warning, which is the one
		 * place in the family where the empty path is not the opener's
		 * ValueError but a silence of its own. */
		return;
	}
	PH7_VmThrowWarningFmt(pCtx->pVm,"%s(): %s failed for %s",
		ph7_function_name(pCtx),bLstat ? "Lstat" : "stat",zPath);
}
/*
 * php's stat() answer is TWENTY-SIX entries, not thirteen: the same thirteen
 * fields once at numeric indices 0..12 and once under their names, in this
 * order. The numeric half is what php's own documentation indexes by ($s[7] is
 * the size) and it is what a `list()`/destructuring reader takes, so a script
 * written against php read `Undefined array key 7` here and answered NULL.
 *
 * The VFS fills the NAMED half (both the unix and Windows implementations use
 * exactly these keys), so the doubling is done once, here, rather than in every
 * xStat: pOut gets the numeric run first and then the names, which is php's own
 * insertion order — visible through foreach, print_r, var_dump and json_encode.
 */
PH7_PRIVATE int PH7_VfsStatDoubleUp(ph7_value *pIn,ph7_value *pOut)
{
	static const char * const azField[] = {
		"dev","ino","mode","nlink","uid","gid","rdev","size",
		"atime","mtime","ctime","blksize","blocks"
	};
	sxu32 i;
	if( pIn == 0 || pOut == 0 ){
		return -1;
	}
	for( i = 0 ; i < SX_ARRAYSIZE(azField) ; ++i ){
		ph7_value *pField = ph7_array_fetch(pIn,azField[i],-1);
		if( pField == 0 ){
			/* A VFS that does not report this field: php always has all thirteen,
			 * so the doubling would silently shift every later index. Hand the
			 * caller the named-only array it already had instead. */
			return -1;
		}
		ph7_array_add_elem(pOut,0,pField);
	}
	for( i = 0 ; i < SX_ARRAYSIZE(azField) ; ++i ){
		ph7_value *pField = ph7_array_fetch(pIn,azField[i],-1);
		ph7_array_add_strkey_elem(pOut,azField[i],pField);
	}
	return PH7_OK;
}
/*
 * The thirteen NAMED fields of a stat answer, filled from thirteen values in
 * php's own order. Two devices that never had a stat need one: php's memory
 * streams (php://memory, php://temp, data://) answer a SYNTHETIC record that
 * describes no file at all, and a pipe/socket/standard descriptor answers the
 * real fstat() of its handle. Both go through here so the field list -- and
 * therefore what PH7_VfsStatDoubleUp() can double -- exists in one place.
 */
PH7_PRIVATE int PH7_VfsStatFill(ph7_value *pArray,ph7_value *pWorker,const ph7_int64 *aVal)
{
	static const char * const azField[] = {
		"dev","ino","mode","nlink","uid","gid","rdev","size",
		"atime","mtime","ctime","blksize","blocks"
	};
	sxu32 i;
	if( pArray == 0 || pWorker == 0 || aVal == 0 ){
		return -1;
	}
	for( i = 0 ; i < SX_ARRAYSIZE(azField) ; ++i ){
		ph7_value_int64(pWorker,aVal[i]);
		ph7_array_add_strkey_elem(pArray,azField[i],pWorker); /* Takes its own copy */
	}
	return PH7_OK;
}
/*
 * The real fstat() of an open descriptor, in the shape above. php's pipe,
 * socket and php://stdin|stdout|stderr streams all answer exactly this -- the
 * same call, so the same platform answers, including the FAILURE that makes
 * fstat() report false.
 */
PH7_PRIVATE int PH7_VfsStatFromFd(int iFd,ph7_value *pArray,ph7_value *pWorker)
{
#ifdef __WINNT__
	struct _stat64 st;
	if( iFd < 0 || _fstat64(iFd,&st) != 0 ){
		return -1;
	}
#else
	struct stat st;
	if( iFd < 0 || fstat(iFd,&st) != 0 ){
		return -1;
	}
#endif
	{
		ph7_int64 aVal[13];
		aVal[0]  = (ph7_int64)st.st_dev;
		aVal[1]  = (ph7_int64)st.st_ino;
		aVal[2]  = (ph7_int64)st.st_mode;
		aVal[3]  = (ph7_int64)st.st_nlink;
		aVal[4]  = (ph7_int64)st.st_uid;
		aVal[5]  = (ph7_int64)st.st_gid;
		aVal[6]  = (ph7_int64)st.st_rdev;
		aVal[7]  = (ph7_int64)st.st_size;
		aVal[8]  = (ph7_int64)st.st_atime;
		aVal[9]  = (ph7_int64)st.st_mtime;
		aVal[10] = (ph7_int64)st.st_ctime;
#ifdef __WINNT__
		/* Windows has neither field, and php reports -1 for both there -- on
		 * EVERY stream, a plain file included (read back from php 8.5.8 on the
		 * gate guest). */
		aVal[11] = -1;
		aVal[12] = -1;
#else
		aVal[11] = (ph7_int64)st.st_blksize;
		aVal[12] = (ph7_int64)st.st_blocks;
#endif
		return PH7_VfsStatFill(pArray,pWorker,aVal);
	}
}
/* Defined with the path operations below, and used by every one of them. */
static int VfsBuiltinWrapperRefuses(ph7_context *pCtx,const char *zPath,const char *zDest,int eOp);
#define VFS_POP_UNLINK 0
#define VFS_POP_RENAME 1
#define VFS_POP_MKDIR  2   /* mkdir and rmdir: false, and nothing said -- but they
                            * are two different operations to a wrapper that
                            * IMPLEMENTS them, which ext/phar does */
#define VFS_POP_CHMOD  3
#define VFS_POP_RMDIR  4
/*
 * php's WRITE door for a path a userland wrapper owns: unlink(), rename(), mkdir(),
 * rmdir(), and the stream_metadata() that touch(), chmod(), chown() and chgrp() all
 * become. PHL sent every one of them to the OS instead -- so `unlink('vfs://root/f')`
 * reported `No such file or directory` about a path the OS had never heard of, and
 * the wrapper was never told -- which is the second half of what a test suite that
 * fakes a filesystem does with one. (The `?resource $context` these builtins already
 * screened is what php sets on the serving instance, so it is handed over too.)
 *
 * Answers 1 when a wrapper owned the path and the result is set; 0 when none did and
 * the caller carries on to the VFS.
 */
static int VfsUserWrite(ph7_context *pCtx,const char *zPath,const char *zMethod,
	void *pStreamCtx,ph7_value **apExtra,int nExtra)
{
	int bAnswer = 0;
	int rc = PH7_StreamUserPathOp(pCtx,zPath,zMethod,pStreamCtx,apExtra,nExtra,&bAnswer);
	if( rc == PHL_URLSTAT_NOWRAP ){
		return 0;
	}
	/* A wrapper that declined, one with no such method (php has already said so), and
	 * one that threw all answer the same false; the throw is its own report. */
	ph7_result_bool(pCtx,rc == PHL_URLSTAT_OK ? bAnswer : 0);
	return 1;
}
/*
 * ---------------------------------------------------------------------------
 * The stat family over a path a USERLAND stream wrapper owns.
 *
 * php routes every member of the family through one door -- `php_stat`, over
 * `php_stream_url_stat_path` -- so a registered wrapper answers `file_exists()`,
 * `is_dir()`, `filesize()`, `stat()` and the rest through its own `url_stat()`.
 * PHL asked the OS VFS straight from each builtin, so a wrapper was reachable
 * through fopen() and invisible to everything that asks ABOUT a name: vfsStream --
 * what every test suite that fakes a filesystem uses -- could not report the size
 * of a virtual file, and `file_exists('vfs://root/t.txt')` was false.
 *
 * Everything php's door decides is decided here, once, for all of them:
 *  - the FLAGS the wrapper is handed: LINK for the three lstat readers, QUIET for
 *    the seven existence/access questions, and NOCACHE always (php's own one-entry
 *    stat cache lives above this door, so it asks for a fresh answer every time);
 *  - what a FAILURE says: nothing at all for a quiet ask -- php answers a plain
 *    false there -- and `%s(): stat failed for %s` / `Lstat failed for` for the
 *    rest;
 *  - how the thirteen fields answer each question: the mode's type bits, and php's
 *    owner/group/other access masks.
 * ---------------------------------------------------------------------------
 */
/* The seven questions php asks QUIETLY, and reports as a bare false. */
static int VfsAskIsQuiet(int eAsk)
{
	return eAsk <= PH7_STAT_ASK_IS_X;
}
/* The three php asks with LSTAT, and words a failure as `Lstat failed for`. */
static int VfsAskIsLink(int eAsk)
{
	return eAsk == PH7_STAT_ASK_IS_LINK || eAsk == PH7_STAT_ASK_TYPE
	    || eAsk == PH7_STAT_ASK_LSTAT;
}
/*
 * php's rmask/wmask/xmask for a stat record that did not come from a plain file.
 * It starts at the OTHER bits and moves to the OWNER bits when the record's uid is
 * the process's, or to the GROUP bits when its gid is the process's or one of its
 * supplementary groups. On Windows php makes none of those comparisons: it seeds
 * the masks with `S_IREAD/S_IWRITE/S_IEXEC` -- the OWNER bits -- and reads those
 * whatever the record says (read back from php 8.5 on the gate guest, where a
 * record with uid 65534 and mode 0644 still answered readable AND writable).
 */
PH7_PRIVATE void PH7_VfsStatAccessMasks(ph7_context *pCtx,ph7_int64 nUid,ph7_int64 nGid,
	int *pR,int *pW,int *pX)
{
#ifdef __WINNT__
	SXUNUSED(pCtx); SXUNUSED(nUid); SXUNUSED(nGid);
	*pR = 0400; *pW = 0200; *pX = 0100;
#else
	const ph7_vfs *pVfs = pCtx->pVm->pEngine->pVfs;
	*pR = 0004; *pW = 0002; *pX = 0001;
	if( pVfs && pVfs->xUid && (ph7_int64)pVfs->xUid() == nUid ){
		*pR = 0400; *pW = 0200; *pX = 0100;
		return;
	}
	if( pVfs && pVfs->xGid && (ph7_int64)pVfs->xGid() == nGid ){
		*pR = 0040; *pW = 0020; *pX = 0010;
		return;
	}
#ifdef __UNIXES__
	{
		/* php's last arm: the record's group may be one the process merely
		 * belongs to. */
		int nGroup = getgroups(0,NULL);
		if( nGroup > 0 ){
			gid_t *aGid = (gid_t *)SyMemBackendAlloc(&pCtx->pVm->sAllocator,
				(sxu32)nGroup * (sxu32)sizeof(gid_t));
			if( aGid ){
				int n = getgroups(nGroup,aGid);
				int i;
				for( i = 0 ; i < n ; ++i ){
					if( (ph7_int64)aGid[i] == nGid ){
						*pR = 0040; *pW = 0020; *pX = 0010;
						break;
					}
				}
				SyMemBackendFree(&pCtx->pVm->sAllocator,aGid);
			}
		}
	}
#endif /* __UNIXES__ */
#endif /* __WINNT__ */
}
/*
 * Ask the wrapper that owns zPath, with the flags this member of the family uses.
 * PHL_URLSTAT_NOWRAP means nothing here owns the path and the caller carries on to
 * the VFS.
 */
PH7_PRIVATE int PH7_VfsUserStatFields(ph7_context *pCtx,const char *zPath,int eAsk,
	ph7_int64 *aVal)
{
	int iFlags = PH7_URL_STAT_NOCACHE;
#ifndef PH7_DISABLE_BUILTIN_FUNC
	/* An ARCHIVE answers for its own entries. php gives every wrapper a
	 * url_stat handler and routes the whole stat family through it, which is
	 * what makes `file_exists('phar://x.phar/f')` and `is_dir()` true for a name
	 * that exists nowhere on disk. This engine has the door for a USERLAND
	 * wrapper (below) and this one built-in wrapper that needs it. */
	if( zPath && SyStrnicmp(zPath,"phar://",sizeof("phar://")-1) == 0 ){
		return PH7_PharUrlStat(pCtx->pVm,&zPath[sizeof("phar://")-1],aVal) == 0
			? PHL_URLSTAT_OK : PHL_URLSTAT_FAIL;
	}
#endif
	if( VfsAskIsLink(eAsk) ){
		iFlags |= PH7_URL_STAT_LINK;
	}
	if( VfsAskIsQuiet(eAsk) ){
		iFlags |= PH7_URL_STAT_QUIET;
	}
	if( zPath == 0 ){
		return PH7_StreamUserUrlStat(pCtx,zPath,iFlags,aVal);
	}
	{
		/* php's stat cache (see PH7_VfsStatEpoch): the same NAME asked again, with
		 * nothing in the plain-files layer having moved since, is answered from the
		 * last url_stat() without asking the wrapper -- however the wrapper's own
		 * files changed meanwhile. A stat and an lstat each keep their own entry,
		 * and an lstat whose answer is not a link fills both. */
		ph7_vm *pVm = pCtx->pVm;
		int iSlot = (iFlags & PH7_URL_STAT_LINK) ? 1 : 0;
		sxu32 nPath = SyStrlen(zPath);
		SyBlob sKey;
		int rc;
		if( pVm->aStatCacheEpoch[iSlot] != 0 && pVm->aStatCacheEpoch[iSlot] == PH7_VfsStatEpoch()
		 && SyBlobLength(&pVm->aStatCacheKey[iSlot]) == nPath
		 && SyMemcmp(SyBlobData(&pVm->aStatCacheKey[iSlot]),zPath,nPath) == 0 ){
			SyMemcpy((const void *)pVm->aStatCache[iSlot],(void *)aVal,sizeof(pVm->aStatCache[iSlot]));
			return PHL_URLSTAT_OK;
		}
		/* (the name is copied first: the wrapper is php code, and running it can
		 * move the value zPath points into) */
		SyBlobInit(&sKey,&pVm->sAllocator);
		SyBlobAppend(&sKey,zPath,nPath);
		rc = PH7_StreamUserUrlStat(pCtx,zPath,iFlags,aVal);
		if( rc == PHL_URLSTAT_OK ){
			int i;
			for( i = 0 ; i < 2 ; i++ ){
				if( i == 0 && iSlot == 1 && (aVal[2] & PH7_S_IFMT) == PH7_S_IFLNK ){
					continue;   /* a link's lstat answers nothing about its target */
				}
				if( i == 1 && iSlot == 0 ){
					continue;
				}
				SyBlobReset(&pVm->aStatCacheKey[i]);
				SyBlobAppend(&pVm->aStatCacheKey[i],SyBlobData(&sKey),SyBlobLength(&sKey));
				SyMemcpy((const void *)aVal,(void *)pVm->aStatCache[i],sizeof(pVm->aStatCache[i]));
				pVm->aStatCacheEpoch[i] = PH7_VfsStatEpoch();
			}
		}
		SyBlobRelease(&sKey);
		return rc;
	}
}
/*
 * Answer one question from a filled record. Shared with SplFileInfo, whose
 * accessors ask exactly the same things of exactly the same thirteen fields.
 */
PH7_PRIVATE void PH7_VfsUserStatResult(ph7_context *pCtx,int eAsk,const ph7_int64 *aVal)
{
	ph7_int64 nMode = aVal[2];
	switch( eAsk ){
	case PH7_STAT_ASK_EXISTS:
		ph7_result_bool(pCtx,1);
		break;
	case PH7_STAT_ASK_IS_FILE:
		ph7_result_bool(pCtx,(nMode & PH7_S_IFMT) == PH7_S_IFREG);
		break;
	case PH7_STAT_ASK_IS_DIR:
		ph7_result_bool(pCtx,(nMode & PH7_S_IFMT) == PH7_S_IFDIR);
		break;
	case PH7_STAT_ASK_IS_LINK:
		ph7_result_bool(pCtx,(nMode & PH7_S_IFMT) == PH7_S_IFLNK);
		break;
	case PH7_STAT_ASK_IS_R:
	case PH7_STAT_ASK_IS_W:
	case PH7_STAT_ASK_IS_X: {
		int iR,iW,iX,iMask;
		PH7_VfsStatAccessMasks(pCtx,aVal[4],aVal[5],&iR,&iW,&iX);
		iMask = eAsk == PH7_STAT_ASK_IS_R ? iR : (eAsk == PH7_STAT_ASK_IS_W ? iW : iX);
		ph7_result_bool(pCtx,(nMode & iMask) != 0);
		break; }
	case PH7_STAT_ASK_SIZE:  ph7_result_int64(pCtx,aVal[7]);  break;
	case PH7_STAT_ASK_ATIME: ph7_result_int64(pCtx,aVal[8]);  break;
	case PH7_STAT_ASK_MTIME: ph7_result_int64(pCtx,aVal[9]);  break;
	case PH7_STAT_ASK_CTIME: ph7_result_int64(pCtx,aVal[10]); break;
	case PH7_STAT_ASK_OWNER: ph7_result_int64(pCtx,aVal[4]);  break;
	case PH7_STAT_ASK_GROUP: ph7_result_int64(pCtx,aVal[5]);  break;
	case PH7_STAT_ASK_INODE: ph7_result_int64(pCtx,aVal[1]);  break;
	case PH7_STAT_ASK_PERMS: ph7_result_int64(pCtx,nMode);    break;
	case PH7_STAT_ASK_TYPE: {
		/* php's FS_TYPE: a symlink first (this ask lstats), then the S_IFMT
		 * switch, then a NOTICE naming the type bits it did not recognise.
		 * S_IFSOCK is the one arm php's Windows build does not compile, so a
		 * socket record answers "unknown" there -- read back from the gate
		 * guest's php 8.5. */
		const char *zType = 0;
		switch( (int)(nMode & PH7_S_IFMT) ){
		case PH7_S_IFLNK:  zType = "link";   break;
		case PH7_S_IFIFO:  zType = "fifo";   break;
		case PH7_S_IFCHR:  zType = "char";   break;
		case PH7_S_IFDIR:  zType = "dir";    break;
		case PH7_S_IFBLK:  zType = "block";  break;
		case PH7_S_IFREG:  zType = "file";   break;
#ifndef __WINNT__
		case PH7_S_IFSOCK: zType = "socket"; break;
#endif
		default: break;
		}
		if( zType == 0 ){
			ph7_context_throw_error_format(pCtx,PH7_CTX_NOTICE,
				"Unknown file type (%d)",(int)(nMode & PH7_S_IFMT));
			zType = "unknown";
		}
		ph7_result_string(pCtx,zType,-1);
		break; }
	default: {
		/* stat()/lstat(): php's thirteen fields numbered 0..12 and then named. */
		ph7_value *pArray = ph7_context_new_array(pCtx);
		ph7_value *pWorker = ph7_context_new_scalar(pCtx);
		ph7_value *pFull = ph7_context_new_array(pCtx);
		if( pArray == 0 || pWorker == 0 ){
			ph7_result_bool(pCtx,0);
			break;
		}
		PH7_VfsStatFill(pArray,pWorker,aVal);
		if( pFull && PH7_VfsStatDoubleUp(pArray,pFull) == PH7_OK ){
			ph7_result_value(pCtx,pFull);
		}else{
			ph7_result_value(pCtx,pArray);
		}
		break; }
	}
}
/*
 * The one line every member of the family carries: if a userland wrapper owns this
 * path, answer from it and stop. Returns 0 when nothing does.
 */
static int VfsUserStat(ph7_context *pCtx,const char *zPath,int eAsk)
{
	ph7_int64 aVal[13];
	SyBlob sPath;
	int rc;
	if( zPath == 0 ){
		return 0;
	}
	/* The wrapper is PHP code, and running some can move the argument slot zPath
	 * points into -- so the copy the failure message needs is taken first. */
	SyBlobInit(&sPath,&pCtx->pVm->sAllocator);
	SyBlobAppend(&sPath,zPath,(sxu32)SyStrlen(zPath));
	SyBlobAppend(&sPath,"",1); /* NUL, for the %s below */
	rc = PH7_VfsUserStatFields(pCtx,zPath,eAsk,aVal);
	if( rc == PHL_URLSTAT_NOWRAP ){
		/* php resolves the wrapper for a stat the same way it resolves one for an
		 * open (php_stream_locate_url_wrapper), so a scheme nothing is registered
		 * under is NAMED here too -- and then forgotten, the whole uri going on to
		 * the plain-files path below. The family answered that path's verdict in
		 * silence, so `file_exists('zzz://hit.php')` was TRUE with nothing said.
		 *
		 * NOWRAP is "no wrapper of its OWN answered", which a plain `file://` name
		 * reaches too -- so the sentence is left to the same screen every open
		 * door uses, which says nothing for a scheme somebody IS registered under.
		 * The device it resolves is the plain-files one this path already takes. */
		{
			const char *zProbe = (const char *)SyBlobData(&sPath);
			PH7_VfsStreamDeviceOrFile(pCtx,&zProbe,(int)SyStrlen(zProbe));
		}
		SyBlobRelease(&sPath);
		return 0;
	}
	if( rc == PHL_URLSTAT_OK ){
		PH7_VfsUserStatResult(pCtx,eAsk,aVal);
	}else{
		if( !VfsAskIsQuiet(eAsk) ){
			VfsThrowStatWarning(pCtx,(const char *)SyBlobData(&sPath),VfsAskIsLink(eAsk));
		}
		ph7_result_bool(pCtx,0);
	}
	SyBlobRelease(&sPath);
	return 1;
}
/*
 * Can this path be stat'ed at all? The three TIME readers report a failure as -1,
 * which is also a legitimate timestamp (a file stamped in the last second before
 * the epoch), so the failure verdict is asked of the VFS separately rather than
 * read off the value -- one extra call, and only on the negative branch.
 */
static int VfsPathStatable(ph7_vfs *pVfs,const char *zPath)
{
	if( pVfs == 0 || pVfs->xFileExists == 0 ){
		return 0;
	}
	return pVfs->xFileExists(zPath) == PH7_OK;
}
/*
 * php declares every path parameter in this file `string`, and its ZPP converts an
 * OBJECT with __toString before the C body runs. PHL's guards asked
 * ph7_value_is_string, which is false for such an object, so each of these builtins
 * silently answered its miss value for one -- `is_dir($it->current())` answered FALSE
 * for a directory, which is how phpcs walked three top-level directories and found
 * 16 of a project's 711 files without reporting anything wrong. SplFileInfo is the
 * object every real program passes here (RecursiveDirectoryIterator yields it).
 *
 * The conversion itself is already in ph7_value_to_string(); only the screen in front
 * of it was wrong.
 */
static int VfsPathArgUsable(ph7_value *pVal)
{
	if( pVal == 0 ){
		return 0;
	}
	if( ph7_value_is_string(pVal) ){
		return 1;
	}
	/* A number or a bool is a path too: php's weak-mode ZPP casts it ("123"),
	 * and a strict-mode caller has already been refused by the argument screen.
	 * Here `filesize(123)` answered false for an existing file named 123. */
	if( pVal->iFlags & (MEMOBJ_INT|MEMOBJ_REAL|MEMOBJ_BOOL) ){
		return 1;
	}
	return ph7_value_is_object(pVal) && !PH7_MemObjIsNotStringable(pVal);
}
/*
 * php's php_stat() refuses a path with a NUL byte before it asks anything: the stat
 * family answers FALSE, with "Filename contains null byte" from every member but the
 * EXISTS checks (file_exists, is_dir, is_file, is_link, is_readable, is_writable,
 * is_executable), which say nothing. Here the C string ended at the NUL, so
 * `filesize("/tmp\0x")` answered for /tmp. Answers 1 when it refused.
 */
static int VfsStatNulRefused(ph7_context *pCtx,ph7_value *pArg,int bExists)
{
	int nPath;
	const char *zPath = ph7_value_to_string(pArg,&nPath);
	if( nPath < 1 || memchr(zPath,0,(size_t)nPath) == 0 ){
		return 0;
	}
	if( !bExists ){
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Filename contains null byte");
	}
	ph7_result_bool(pCtx,0);
	return 1;
}

/*
 * bool chdir(string $directory)
 *  Change the current directory.
 * Parameters
 *  $directory
 *   The new current directory
 * Return
 *  TRUE on success or FALSE on failure.
 */
static int PH7_vfs_chdir(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPath;
	ph7_vfs *pVfs;
	int rc;
	/* Only the ARITY is checked here: php coerces a scalar $directory to string,
	 * so chdir(123) attempts "123" and warns that it does not exist. Requiring a
	 * string outright made that call return FALSE silently, with no diagnostic. */
	if( nArg < 1 ){
		/* Missing argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the underlying vfs */
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xChdir == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the desired directory */
	zPath = ph7_value_to_string(apArg[0],0);
	if( PH7_VfsBasedirRefused(pCtx,zPath) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	errno = 0;
	rc = pVfs->xChdir(zPath);
	if( rc != PH7_OK ){
		/* chdir has its own php shape: no path, and the errno spelled out. */
		PH7_VmThrowWarningFmt(pCtx->pVm,"%s(): %s (errno %d)",
			ph7_function_name(pCtx),VfsStrerror(errno),errno);
	}
	/* IO return value */
	ph7_result_bool(pCtx,rc == PH7_OK);
	return PH7_OK;
}
/*
 * bool chroot(string $directory)
 *  Change the root directory.
 * Parameters
 *  $directory
 *   The path to change the root directory to
 * Return
 *  TRUE on success or FALSE on failure.
 *
 * POSIX only, like php's: the registration below is guarded the same way, and an
 * unreferenced static is an error under the Windows build's /W4 /WX.
 */
#ifndef __WINNT__
static int PH7_vfs_chroot(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPath;
	ph7_vfs *pVfs;
	int rc;
	if( nArg < 1 || !VfsPathArgUsable(apArg[0]) ){
		/* Missing/Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the underlying vfs */
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xChroot == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the desired directory */
	zPath = ph7_value_to_string(apArg[0],0);
	/* Perform the requested operation */
	errno = 0;
	rc = pVfs->xChroot(zPath);
	if( rc != PH7_OK ){
		/* php's own wording, and the failure a script actually meets: chroot(2)
		 * needs privilege, so an ordinary process gets EPERM. PHL answered the
		 * bare false in SILENCE — a refused chroot() and a chroot() that did
		 * nothing looked the same to the caller. */
		PH7_VmThrowWarningFmt(pCtx->pVm,"%s(): %s (errno %d)",
			ph7_function_name(pCtx),VfsStrerror(errno),errno);
	}
	/* IO return value */
	ph7_result_bool(pCtx,rc == PH7_OK);
	return PH7_OK;
}
#endif /* __WINNT__ */
/*
 * string getcwd(void)
 *  Gets the current working directory.
 * Parameters
 *  None
 * Return
 *  Returns the current working directory on success, or FALSE on failure.
 */
static int PH7_vfs_getcwd(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vfs *pVfs;
	int rc;
	/* Point to the underlying vfs */
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xGetcwd == 0 ){
		SXUNUSED(nArg); /* cc warning */
		SXUNUSED(apArg);
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	ph7_result_string(pCtx,"",0);
	/* Perform the requested operation */
	rc = pVfs->xGetcwd(pCtx);
	if( rc != PH7_OK ){
		/* Error,return FALSE */
		ph7_result_bool(pCtx,0);
	}
	return PH7_OK;
}
/*
 * bool rmdir(string $directory)
 *  Removes directory.
 * Parameters
 *  $directory
 *   The path to the directory
 * Return
 *  TRUE on success or FALSE on failure.
 */
static int PH7_vfs_rmdir(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPath;
	ph7_vfs *pVfs;
	phl_stream_ctx *pStreamCtx;
	int rc,bThrew = 0;
	if( nArg < 1 || !VfsPathArgUsable(apArg[0]) ){
		/* Missing/Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's `?resource $context`, refused when it is a resource of another kind,
	 * and SET on the wrapper instance the write door below dispatches to. */
	pStreamCtx = PH7_StreamCtxFromArg(pCtx,nArg,apArg,1,"$context",0,&bThrew);
	if( bThrew ){
		return PH7_OK;
	}
	/* php's rmdir() hands the wrapper the url and its own $options -- always
	 * STREAM_REPORT_ERRORS, the bit that says a diagnostic is wanted. */
	{
		ph7_value sOpt;
		ph7_value *apExtra[1];
		int bDone;
		PH7_MemObjInit(pCtx->pVm,&sOpt);
		ph7_value_int(&sOpt,PH7_STREAM_REPORT_ERRORS);
		apExtra[0] = &sOpt;
		bDone = VfsUserWrite(pCtx,ph7_value_to_string(apArg[0],0),"rmdir",
			(void *)pStreamCtx,apExtra,1);
		PH7_MemObjRelease(&sOpt);
		if( bDone ){
			return PH7_OK;
		}
	}
	if( VfsBuiltinWrapperRefuses(pCtx,ph7_value_to_string(apArg[0],0),0,VFS_POP_RMDIR) ){
		return PH7_OK;
	}
	/* Point to the underlying vfs */
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xRmdir == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the desired directory */
	zPath = ph7_value_to_string(apArg[0],0);
	if( PH7_VfsBasedirRefused(pCtx,zPath) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	errno = 0;
	rc = pVfs->xRmdir(zPath);
	if( rc != PH7_OK ){
		VfsThrowSysWarning(pCtx,zPath);
	}
	/* IO return value */
	ph7_result_bool(pCtx,rc == PH7_OK);
	return PH7_OK;
}
/*
 * bool is_dir(string $filename)
 *  Tells whether the given filename is a directory.
 * Parameters
 *  $filename
 *   Path to the file.
 * Return
 *  TRUE on success or FALSE on failure.
 */
static int PH7_vfs_is_dir(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPath;
	ph7_vfs *pVfs;
	int rc;
	if( nArg < 1 || !VfsPathArgUsable(apArg[0]) ){
		/* Missing/Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( VfsStatNulRefused(pCtx,apArg[0],1) ){
		return PH7_OK;
	}
	/* php asks the wrapper that owns the path before anything else
	 * (php_stream_url_stat_path); the VFS answers only what none owns. */
	if( VfsUserStat(pCtx,ph7_value_to_string(apArg[0],0),PH7_STAT_ASK_IS_DIR) ){
		return PH7_OK;
	}
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xIsdir == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the desired directory */
	zPath = ph7_value_to_string(apArg[0],0);
	if( PH7_VfsBasedirRefused(pCtx,zPath) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	rc = pVfs->xIsdir(zPath);
	/* IO return value */
	ph7_result_bool(pCtx,rc == PH7_OK);
	return PH7_OK;
}
/*
 * bool mkdir(string $pathname[,int $mode = 0777 [,bool $recursive = false])
 *  Make a directory.
 * Parameters
 *  $pathname
 *   The directory path.
 * $mode
 *  The mode is 0777 by default, which means the widest possible access.
 *  Note:
 *   mode is ignored on Windows.
 *   Note that you probably want to specify the mode as an octal number, which means
 *   it should have a leading zero. The mode is also modified by the current umask
 *   which you can change using umask().
 * $recursive
 *  Allows the creation of nested directories specified in the pathname.
 *  Defaults to FALSE. (Not used)
 * Return
 *  TRUE on success or FALSE on failure.
 */
/*
 * A prefix the recursive mkdir must not try to CREATE: it names a volume rather
 * than a directory. POSIX has none of these (the leading "/" is never a prefix
 * here, since the walk starts one byte in).
 */
static int VfsMkdirVolumePrefix(const char *z,int n)
{
#ifdef __WINNT__
	int i,nSep = 0;
	if( n < 1 ){
		return 1;
	}
	if( n == 2 && z[1] == ':' ){
		return 1; /* a bare drive, "C:" */
	}
	if( n > 1 && (z[0] == '/' || z[0] == '\\') && (z[1] == '/' || z[1] == '\\') ){
		for( i = 2 ; i < n ; i++ ){
			if( z[i] == '/' || z[i] == '\\' ){
				nSep++;
			}
		}
		return nSep < 2; /* still inside \\server\share */
	}
	return 0;
#else
	SXUNUSED(z);
	return n < 1;
#endif
}
#ifdef __WINNT__
#define VFS_MKDIR_SLASH(c) ((c) == '/' || (c) == '\\')
#else
#define VFS_MKDIR_SLASH(c) ((c) == '/')
#endif
/*
 * php's $recursive: create every missing ancestor, then the directory itself.
 * The flag reached the VFS and both back ends dropped it (`SXUNUSED(recursive)`),
 * so `mkdir("$d/a/b", 0777, true)` -- the everyday way a script prepares an
 * output tree -- warned "No such file or directory" and answered false whenever
 * more than one level was missing.
 *
 * php does the walk in the WRAPPER too, not in the syscall, and the rules the
 * oracle shows are: the mode is applied to every level it creates; an ancestor
 * that already exists is skipped in silence; the LEAF is always attempted, so an
 * existing one is "File exists" exactly as without the flag; a trailing
 * separator names the same directory; and the empty path is refused up front
 * with a message of its own.
 */
static int VfsMkdirRecursive(ph7_context *pCtx,ph7_vfs *pVfs,const char *zPath,int iMode)
{
	SyBlob sWorker;
	const char *zLocal;
	int i,nPath,nScheme,rc = PH7_OK;
	/* The strip first: the component walk must not cut a "file://" scheme up. */
	zLocal = PH7_VmFileUrlLocalPath(zPath);
	nScheme = PH7_VmUrlSchemeLen(zPath,-1);
	if( zLocal == zPath && nScheme == (int)sizeof("file")-1
	 && SyStrnicmp(zPath,"file",sizeof("file")-1) == 0 ){
		/* A file:// AUTHORITY this build will not reach: the strip handed the
		 * URL straight back. php answers false and creates NOTHING, where the
		 * walk below would cut the URL into components and make a directory
		 * literally called "file:". (A name under any OTHER scheme really does
		 * become a directory of that name on php too -- measured: `zzz://a/b`
		 * leaves a `zzz:` behind there as well -- so only this one is refused.) */
		return -1;
	}
	zPath = zLocal;
	nPath = (int)SyStrlen(zPath);
	/* A trailing separator names the same directory; php's own expand_filepath
	 * drops it before it starts. */
	while( nPath > 1 && VFS_MKDIR_SLASH(zPath[nPath-1]) ){
		nPath--;
	}
	if( nPath < 1 ){
		/* php: expand_filepath() refuses it, with this wording and no path. */
		PH7_VmThrowWarningFmt(pCtx->pVm,"%s(): Invalid path",ph7_function_name(pCtx));
		return -1;
	}
	SyBlobInit(&sWorker,&pCtx->pVm->sAllocator);
	for( i = 1 ; i <= nPath ; i++ ){
		int bLeaf = (i == nPath);
		if( !bLeaf ){
			/* Only at a separator that ENDS a component: a run of them names
			 * the same ancestor once. */
			if( !VFS_MKDIR_SLASH(zPath[i]) || VFS_MKDIR_SLASH(zPath[i-1]) ){
				continue;
			}
			if( VfsMkdirVolumePrefix(zPath,i) ){
				continue;
			}
		}
		SyBlobReset(&sWorker);
		if( SyBlobAppend(&sWorker,zPath,(sxu32)i) != SXRET_OK
		 || SyBlobNullAppend(&sWorker) != SXRET_OK ){
			rc = -1;
			break;
		}
		if( !bLeaf && VfsPathStatable(pVfs,(const char *)SyBlobData(&sWorker)) ){
			continue; /* an ancestor that is already there */
		}
		errno = 0;
		rc = pVfs->xMkdir((const char *)SyBlobData(&sWorker),iMode,0);
		if( rc != PH7_OK ){
			PH7_VmThrowWarningFmt(pCtx->pVm,"%s(): %s",
				ph7_function_name(pCtx),VfsStrerror(errno));
			break;
		}
	}
	SyBlobRelease(&sWorker);
	return rc;
}
static int PH7_vfs_mkdir(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int iRecursive = 0;
	const char *zPath;
	ph7_vfs *pVfs;
	phl_stream_ctx *pStreamCtx;
	int iMode,rc,bThrew = 0;
	if( nArg < 1 || !VfsPathArgUsable(apArg[0]) ){
		/* Missing/Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's `?resource $context`, refused when it is a resource of another kind,
	 * and SET on the wrapper instance the write door below dispatches to. */
	pStreamCtx = PH7_StreamCtxFromArg(pCtx,nArg,apArg,3,"$context",0,&bThrew);
	if( bThrew ){
		return PH7_OK;
	}
	/* php's mkdir() hands the wrapper ($url, $mode, $options) -- the mode the caller
	 * asked for (0777 by default on every platform: it is the WRAPPER's to
	 * interpret), and STREAM_REPORT_ERRORS plus STREAM_MKDIR_RECURSIVE. */
	{
		ph7_value sMode,sOpt;
		ph7_value *apExtra[2];
		int bDone;
		PH7_MemObjInit(pCtx->pVm,&sMode);
		PH7_MemObjInit(pCtx->pVm,&sOpt);
		ph7_value_int(&sMode,nArg > 1 ? ph7_value_to_int(apArg[1]) : 0777);
		ph7_value_int(&sOpt,PH7_STREAM_REPORT_ERRORS
			| ((nArg > 2 && ph7_value_to_bool(apArg[2])) ? PH7_STREAM_MKDIR_RECURSIVE : 0));
		apExtra[0] = &sMode;
		apExtra[1] = &sOpt;
		bDone = VfsUserWrite(pCtx,ph7_value_to_string(apArg[0],0),"mkdir",
			(void *)pStreamCtx,apExtra,2);
		PH7_MemObjRelease(&sMode);
		PH7_MemObjRelease(&sOpt);
		if( bDone ){
			return PH7_OK;
		}
	}
	if( VfsBuiltinWrapperRefuses(pCtx,ph7_value_to_string(apArg[0],0),0,VFS_POP_MKDIR) ){
		return PH7_OK;
	}
	/* Point to the underlying vfs */
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xMkdir == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the desired directory */
	zPath = ph7_value_to_string(apArg[0],0);
#ifdef __WINNT__
	iMode = 0;
#else
	/* Assume UNIX */
	iMode = 0777;
#endif
	if( nArg > 1 ){
		iMode = ph7_value_to_int(apArg[1]);
		if( nArg > 2 ){
			iRecursive = ph7_value_to_bool(apArg[2]);
		}
	}
	/* open_basedir: php judges a recursive mkdir by the path EXPANDED, and
	 * names it so; a plain one by the path as written. */
	if( SyBlobLength(&pCtx->pVm->sOpenBasedir) > 0 ){
		int bNo;
		if( iRecursive ){
			SyBlob sExp;
			PH7_VfsExpandPath(pCtx,zPath,(int)SyStrlen(zPath),&sExp);
			bNo = PH7_VfsBasedirRefused(pCtx,(const char *)SyBlobData(&sExp));
			SyBlobRelease(&sExp);
		}else{
			bNo = PH7_VfsBasedirRefused(pCtx,zPath);
		}
		if( bNo ){
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
	}
	/* Perform the requested operation */
	if( iRecursive ){
		rc = VfsMkdirRecursive(pCtx,pVfs,zPath,iMode);
	}else{
		errno = 0;
		rc = pVfs->xMkdir(zPath,iMode,0);
		if( rc != PH7_OK ){
			/* php does NOT name the path for mkdir: "mkdir(): File exists" */
			PH7_VmThrowWarningFmt(pCtx->pVm,"%s(): %s",
				ph7_function_name(pCtx),VfsStrerror(errno));
		}
	}
	/* IO return value */
	ph7_result_bool(pCtx,rc == PH7_OK);
	return PH7_OK;
}
/*
 * bool rename(string $oldname,string $newname)
 *  Attempts to rename oldname to newname.
 * Parameters
 *  $oldname
 *   Old name.
 *  $newname
 *   New name.
 * Return
 *  TRUE on success or FALSE on failure.
 */
static int PH7_vfs_rename(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zOld,*zNew;
	ph7_vfs *pVfs;
	phl_stream_ctx *pStreamCtx;
	int rc,bThrew = 0;
	if( nArg < 2 || !VfsPathArgUsable(apArg[0]) || !VfsPathArgUsable(apArg[1]) ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's `?resource $context`, refused when it is a resource of another kind,
	 * and SET on the wrapper instance the write door below dispatches to. */
	pStreamCtx = PH7_StreamCtxFromArg(pCtx,nArg,apArg,2,"$context",0,&bThrew);
	if( bThrew ){
		return PH7_OK;
	}
	zOld = ph7_value_to_string(apArg[0],0);
	zNew = ph7_value_to_string(apArg[1],0);
	{
		/* php resolves BOTH ends before renaming anything. A scheme nothing is
		 * registered under is its own reason, reported and then left to the
		 * ordinary rename to fail on; two ends belonging to DIFFERENT wrappers are
		 * refused outright rather than read through one and written to the other. */
		const char *zProbe = zOld;
		const ph7_io_stream *pA = PH7_VmGetStreamDevice(pCtx->pVm,&zProbe,(int)SyStrlen(zOld));
		const ph7_io_stream *pB;
		zProbe = zNew;
		pB = PH7_VmGetStreamDevice(pCtx->pVm,&zProbe,(int)SyStrlen(zNew));
		if( pA == 0 || pB == 0 ){
			/* php reports the scheme it could not place and then goes on with the
			 * comparison, the unplaced end counting as the plain-files wrapper --
			 * so a plain path beside it renames (and fails on the path), while a
			 * WRAPPER beside it is the across-types refusal below. */
			{
				/* `file://host` is not "nobody is registered": a wrapper answered
				 * and declined the name, and php words that ONCE, from the
				 * path-op door (VfsBuiltinWrapperRefuses) -- so this screen stays
				 * quiet for it and speaks only for a scheme with no wrapper. */
				const char *zBad = pA == 0 ? zOld : zNew;
				int nScheme = 0;
				if( !PH7_VmStreamDeviceIsRemoteHost(zBad,-1,&nScheme) ){
					VfsThrowUnknownWrapperWarning(pCtx,zBad);
				}
			}
			if( pA == 0 ){
				pA = pCtx->pVm->pDefStream;
			}
			if( pB == 0 ){
				pB = pCtx->pVm->pDefStream;
			}
		}
		if( pA != pB ){
			/* php asks the SOURCE wrapper for a rename operation before it
			 * compares the two ends, so a built-in wrapper with none says so
			 * even when the destination is a plain path. */
			if( PH7_StreamWrapperLabel(pCtx->pVm,pA) != 0
#ifndef PH7_DISABLE_BUILTIN_FUNC
				&& !PH7_PharStreamIs(pA)
#endif
				&& VfsBuiltinWrapperRefuses(pCtx,zOld,zNew,VFS_POP_RENAME) ){
				return PH7_OK;
			}
			PH7_VmThrowWarningFmt(pCtx->pVm,"%s(): Cannot rename a file across wrapper types",
				ph7_function_name(pCtx));
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}else{
			/* One wrapper owns both ends, so the destination is its second
			 * argument -- the full url, as php hands it over. */
			ph7_value sDest;
			ph7_value *apExtra[1];
			int bDone;
			PH7_MemObjInit(pCtx->pVm,&sDest);
			ph7_value_string(&sDest,zNew,-1);
			apExtra[0] = &sDest;
			bDone = VfsUserWrite(pCtx,zOld,"rename",(void *)pStreamCtx,apExtra,1);
			PH7_MemObjRelease(&sDest);
			if( bDone ){
				return PH7_OK;
			}
			if( VfsBuiltinWrapperRefuses(pCtx,zOld,zNew,VFS_POP_RENAME) ){
				return PH7_OK;
			}
		}
	}
	/* Point to the underlying vfs */
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xRename == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( PH7_VfsBasedirRefused(pCtx,zOld) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( PH7_VfsBasedirRefused(pCtx,zNew) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	errno = 0;
	rc = pVfs->xRename(zOld,zNew);
	if( rc != PH7_OK ){
		/* php names BOTH paths here. On Windows the reason is the system's own
		 * message and its code (php_win32_docref2_from_error), not strerror(). */
#ifdef __WINNT__
		char zSys[512];
		unsigned long nCode = pVfs == &sWinVfs ? PH7_WinRenameReason(zSys,(int)sizeof(zSys)) : 0;
		if( nCode != 0 ){
			PH7_VmThrowWarningFmt(pCtx->pVm,"%s(%s,%s): %s (code: %lu)",
				ph7_function_name(pCtx),zOld,zNew,zSys,nCode);
		}else
#endif
		PH7_VmThrowWarningFmt(pCtx->pVm,"%s(%s,%s): %s",
			ph7_function_name(pCtx),zOld,zNew,VfsStrerror(errno));
	}
	/* IO result */
	ph7_result_bool(pCtx,rc == PH7_OK );
	return PH7_OK;
}
/*
 * string realpath(string $path)
 *  Returns canonicalized absolute pathname.
 * Parameters
 *  $path
 *   Target path.
 * Return
 *  Canonicalized absolute pathname on success. or FALSE on failure.
 */
static int PH7_vfs_realpath(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPath;
	ph7_vfs *pVfs;
        int rc;
	if( nArg < 1 || !VfsPathArgUsable(apArg[0]) ){
		/* Missing/Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the underlying vfs */
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xRealpath == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Set an empty string untnil the underlying OS interface change that */
	ph7_result_string(pCtx,"",0);
	/* Perform the requested operation. php resolves an EMPTY path as `.` and so
	 * answers the working directory, where this answered false. */
	zPath = ph7_value_to_string(apArg[0],0);
	if( zPath == 0 || zPath[0] == 0 ){
		zPath = ".";
	}
	rc = pVfs->xRealpath(zPath,pCtx);
	if( rc != PH7_OK ){
	 ph7_result_bool(pCtx,0);
	}else if( SyBlobLength(&pCtx->pVm->sOpenBasedir) > 0 && (pCtx->pRet->iFlags & MEMOBJ_STRING) ){
		/* php asks open_basedir about what the name RESOLVED to */
		SyBlob sReal;
		int bNo;
		SyBlobInit(&sReal,&pCtx->pVm->sAllocator);
		SyBlobAppend(&sReal,SyBlobData(&pCtx->pRet->sBlob),SyBlobLength(&pCtx->pRet->sBlob));
		SyBlobNullAppend(&sReal);
		bNo = PH7_VfsBasedirRefused(pCtx,(const char *)SyBlobData(&sReal));
		SyBlobRelease(&sReal);
		if( bNo ){
			ph7_result_bool(pCtx,0);
		}
	}
	return PH7_OK;
}
/*
 * Does this candidate name something, and if so what is its canonical path?
 * The existence question is asked separately because xRealpath() writes STRAIGHT
 * into the call's result, so it may only be run on the winner.
 */
static int VfsResolveTry(ph7_vfs *pVfs,ph7_context *pCtx,const char *zCand)
{
	if( pVfs->xFileExists(zCand) != PH7_OK ){
		return 0;
	}
	/* The VFS APPENDS into the call's result, so make it an empty string first
	 * -- the realpath() builtin beside this one seeds the same way. */
	ph7_result_string(pCtx,"",0);
	if( pVfs->xRealpath(zCand,pCtx) == PH7_OK ){
		return 1;
	}
	ph7_result_bool(pCtx,0);
	return 0;
}
/*
 * Is this an ABSOLUTE path, by php's rule for this platform? A lone leading
 * slash is NOT absolute on Windows -- php walks the include_path for it.
 */
static int VfsPathIsAbsolute(const char *z,int n)
{
#ifdef __WINNT__
	if( n >= 2 && ((z[0] >= 'A' && z[0] <= 'Z') || (z[0] >= 'a' && z[0] <= 'z')) && z[1] == ':' ){
		return 1;
	}
	return n >= 2 && (z[0] == '/' || z[0] == '\\') && (z[1] == '/' || z[1] == '\\');
#else
	return n >= 1 && z[0] == '/';
#endif
}
/* "./x" and "../x": php reads these against the CWD and never walks the path. */
static int VfsPathIsDotRelative(const char *z,int n)
{
#ifdef __WINNT__
#define VFS_RESOLVE_SLASH(c) ((c) == '/' || (c) == '\\')
#else
#define VFS_RESOLVE_SLASH(c) ((c) == '/')
#endif
	if( n < 2 || z[0] != '.' ){
		return 0;
	}
	if( VFS_RESOLVE_SLASH(z[1]) ){
		return 1;
	}
	return n > 2 && z[1] == '.' && VFS_RESOLVE_SLASH(z[2]);
}
/*
 * string|false stream_resolve_include_path(string $filename)
 *  Where would include/require find this name? php's own php_resolve_path,
 *  which is the ONLY way a script can ask that question without opening
 *  anything -- and the way an autoloader decides whether a class file exists
 *  before requiring it.
 * Return
 *  The canonical path on success, FALSE when nothing answers.
 */
static int PH7_vfs_stream_resolve_include_path(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_vfs *pVfs;
	const char *zPath;
	SyString *aEntry;
	SyString sDir;
	SyBlob sWorker;
	int nPath = 0, nScheme, c;
	sxu32 n;
	/* FALSE until something resolves: xRealpath() overwrites it on the winner. */
	ph7_result_bool(pCtx,0);
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( nArg < 1 || pVfs == 0 || pVfs->xRealpath == 0 || pVfs->xFileExists == 0 ){
		return PH7_OK;
	}
	zPath = ph7_value_to_string(apArg[0],&nPath);
	if( nPath < 0 ){
		nPath = 0;
	}
	nScheme = PH7_VmUrlSchemeLen(zPath,nPath);
	if( nScheme > 0 ){
		/* A name that carries a scheme is never walked. php resolves exactly one
		 * of them -- file://, which it realpaths where it stands -- and answers
		 * false for every other wrapper. An unreachable authority (and any other
		 * scheme) comes back unchanged from the strip, and is false. */
		const char *zLocal = PH7_VmFileUrlLocalPath(zPath);
		if( zLocal != zPath ){
			VfsResolveTry(pVfs,pCtx,zLocal);
		}
		return PH7_OK;
	}
	if( VfsPathIsDotRelative(zPath,nPath) || VfsPathIsAbsolute(zPath,nPath)
	 || SySetUsed(&pVm->aPaths) < 1 ){
		VfsResolveTry(pVfs,pCtx,zPath);
		return PH7_OK;
	}
	{
		/* a stream wrapper's include_path entry answers through its url_stat() */
		SyBlob sUrl;
		sxi32 rcRes;
		SyBlobInit(&sUrl,&pVm->sAllocator);
		rcRes = PH7_VmIncludeWrapperResolve(pCtx,zPath,nPath,&sUrl,0);
		if( rcRes == 1 ){
			ph7_result_string(pCtx,(const char *)SyBlobData(&sUrl),(int)SyBlobLength(&sUrl));
		}
		SyBlobRelease(&sUrl);
		if( rcRes == 1 || rcRes == PH7_EXCEPTION || rcRes == PH7_ABORT ){
			return rcRes == 1 ? PH7_OK : rcRes;
		}
	}
	c = '/';
#ifdef __WINNT__
	c = '\\';
#endif
	SyBlobInit(&sWorker,&pVm->sAllocator);
	aEntry = (SyString *)SySetBasePtr(&pVm->aPaths);
	for( n = 0 ; n < SySetUsed(&pVm->aPaths) ; n++ ){
		SyString sFile;
		SyStringInitFromBuf(&sFile,zPath,(sxu32)nPath);
		SyBlobReset(&sWorker);
		SyBlobFormat(&sWorker,"%z%c%z",&aEntry[n],c,&sFile);
		if( SXRET_OK != SyBlobNullAppend(&sWorker) ){
			continue;
		}
		if( VfsResolveTry(pVfs,pCtx,(const char *)SyBlobData(&sWorker)) ){
			SyBlobRelease(&sWorker);
			return PH7_OK;
		}
	}
	/* The same last resort the opener uses: the executing file's directory. */
	if( PH7_VmExecutingDir(pVm,&sDir) ){
		SyString sFile;
		SyStringInitFromBuf(&sFile,zPath,(sxu32)nPath);
		SyBlobReset(&sWorker);
		SyBlobFormat(&sWorker,"%z%c%z",&sDir,c,&sFile);
		if( SXRET_OK == SyBlobNullAppend(&sWorker) ){
			VfsResolveTry(pVfs,pCtx,(const char *)SyBlobData(&sWorker));
		}
	}
	SyBlobRelease(&sWorker);
	return PH7_OK;
}
/*
 * int sleep(int $seconds)
 *  Delays the program execution for the given number of seconds.
 * Parameters
 *  $seconds
 *   Halt time in seconds.
 * Return
 *  Zero, or the seconds still left when a signal cut the wait short: php hands
 *  back what sleep(3) answers, so off Windows this is sleep(3) itself.
 *  FALSE on failure.
 */
static int PH7_vfs_sleep(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vfs *pVfs;
	int rc,nSleep;
	if( nArg < 1 || !ph7_value_is_int(apArg[0]) ){
		/* Missing/Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the underlying vfs */
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xSleep == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Amount to sleep */
	nSleep = ph7_value_to_int(apArg[0]);
	if( nSleep < 0 ){
		/* php raises rather than sleeping for an unsigned-wrapped eternity */
		return PH7_VmThrowException(pCtx,"ValueError",
			"sleep(): Argument #1 ($seconds) must be greater than or equal to 0");
	}
#ifdef __UNIXES__
	ph7_result_int(pCtx,(int)sleep((unsigned int)nSleep));
	return PH7_OK;
#endif
	/* Perform the requested operation (Microseconds) */
	rc = pVfs->xSleep((unsigned int)(nSleep * SX_USEC_PER_SEC));
	if( rc != PH7_OK ){
		/* Return FALSE */
		ph7_result_bool(pCtx,0);
	}else{
		/* Return zero */
		ph7_result_int(pCtx,0);
	}
	return PH7_OK;
}
/*
 * void usleep(int $micro_seconds)
 *  Delays program execution for the given number of micro seconds.
 * Parameters
 *  $micro_seconds
 *   Halt time in micro seconds. A micro second is one millionth of a second.
 * Return
 *  None.
 */
static int PH7_vfs_usleep(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vfs *pVfs;
	int nSleep;
	if( nArg < 1 || !ph7_value_is_int(apArg[0]) ){
		/* Missing/Invalid argument,return immediately */
		return PH7_OK;
	}
	/* Point to the underlying vfs */
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xSleep == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS",
			ph7_function_name(pCtx)
			);
		return PH7_OK;
	}
	/* Amount to sleep */
	nSleep = ph7_value_to_int(apArg[0]);
	if( nSleep < 0 ){
		/* php raises rather than sleeping for an unsigned-wrapped eternity */
		return PH7_VmThrowException(pCtx,"ValueError",
			"usleep(): Argument #1 ($microseconds) must be greater than or equal to 0");
	}
	/* Perform the requested operation (Microseconds) */
	pVfs->xSleep((unsigned int)nSleep);
	return PH7_OK;
}
/*
 * Sleep for a number of microseconds that need not fit the VFS's own unsigned
 * argument: a second at a time, then the rest.
 */
PH7_PRIVATE void PH7_VfsSleepMicro(const ph7_vfs *pVfs,sxu64 nMicro)
{
	if( pVfs == 0 || pVfs->xSleep == 0 ){
		return;
	}
	while( nMicro > 1000000 ){
		pVfs->xSleep(1000000);
		nMicro -= 1000000;
	}
	if( nMicro > 0 ){
		pVfs->xSleep((unsigned int)nMicro);
	}
}
/*
 * array|bool time_nanosleep(int $seconds, int $nanoseconds)
 *  php's refusals, in php's order: a negative seconds and a negative nanoseconds
 *  are argument ValueErrors, and a nanoseconds past 999 999 999 is the EINVAL
 *  nanosleep() answers, which php words as a plain ValueError of its own.
 *  Off Windows the wait is nanosleep(2) itself, as php's is, and a signal that
 *  cuts it short answers php's array of the time left, `seconds` and
 *  `nanoseconds`, instead of true. On Windows it is rounded UP to the
 *  microsecond the platform sleeps in and runs to the end.
 */
static int PH7_vfs_time_nanosleep(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	sxi64 iSec,iNsec;
	if( nArg < 2 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	iSec = ph7_value_to_int64(apArg[0]);
	iNsec = ph7_value_to_int64(apArg[1]);
	if( iSec < 0 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"time_nanosleep(): Argument #1 ($seconds) must be greater than or equal to 0");
	}
	if( iNsec < 0 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"time_nanosleep(): Argument #2 ($nanoseconds) must be greater than or equal to 0");
	}
	if( iNsec > 999999999 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"Nanoseconds was not in the range 0 to 999 999 999 or seconds was negative");
	}
#ifdef __UNIXES__
	{
		struct timespec sReq, sRem;
		sReq.tv_sec = (time_t)iSec;
		sReq.tv_nsec = (long)iNsec;
		if( nanosleep(&sReq,&sRem) == 0 ){
			ph7_result_bool(pCtx,1);
		}else if( errno == EINTR ){
			ph7_value *pArray = ph7_context_new_array(pCtx);
			ph7_value *pVal = ph7_context_new_scalar(pCtx);
			if( pArray == 0 || pVal == 0 ){
				ph7_result_bool(pCtx,0);
				return PH7_OK;
			}
			ph7_value_int64(pVal,(ph7_int64)sRem.tv_sec);
			ph7_array_add_strkey_elem(pArray,"seconds",pVal); /* takes its own copy */
			ph7_value_int64(pVal,(ph7_int64)sRem.tv_nsec);
			ph7_array_add_strkey_elem(pArray,"nanoseconds",pVal);
			ph7_result_value(pCtx,pArray);
		}else{
			ph7_result_bool(pCtx,0);
		}
		return PH7_OK;
	}
#endif
	PH7_VfsSleepMicro((const ph7_vfs *)ph7_context_user_data(pCtx),
		(sxu64)iSec * 1000000 + (sxu64)((iNsec + 999) / 1000));
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/*
 * ---------------------------------------------------------------------------
 * A path operation over a BUILT-IN wrapper other than the plain-file one.
 *
 * php's unlink/rename/mkdir/rmdir/chmod belong to a WRAPPER, and every built-in
 * wrapper but the plain-file one implements none of them: php answers false and
 * words the refusal from the wrapper's LABEL. PHL sent every one of them
 * straight to the OS, which then failed on a path with a scheme in it -- so
 * `unlink('php://memory')` reported `No such file or directory` where php says
 * `PHP does not allow unlinking`, and the same for data://, glob://, http:// and
 * compress.zlib://.
 *
 * The two silent ones are php's too: mkdir() and rmdir() over such a wrapper are
 * a bare false with no diagnostic at all, while unlink() and rename() have a
 * sentence each and the chmod family shares a third.
 *
 * A USERLAND wrapper never reaches here -- its own door (VfsUserWrite) runs
 * first and answers for it, including php's "no such method" refusal.
 * ---------------------------------------------------------------------------
 */
/*
 * The verb php's "Cannot call %s()" names: the caller, except that lchown() and
 * lchgrp() share chown()'s and chgrp()'s C body and so its literal.
 */
static const char *VfsMetadataVerb(ph7_context *pCtx)
{
	const char *zName = ph7_function_name(pCtx);
	if( zName[0] == 'l' && zName[1] == 'c' && zName[2] == 'h' ){
		return &zName[1];
	}
	return zName;
}
static int VfsBuiltinWrapperRefuses(ph7_context *pCtx,const char *zPath,const char *zDest,int eOp)
{
	const ph7_io_stream *pStream;
	const char *zTail = zPath;
	const char *zLabel;
	if( zPath == 0 ){
		return 0;
	}
	pStream = PH7_VmGetStreamDevice(pCtx->pVm,&zTail,(int)SyStrlen(zPath));
	if( pStream == 0 ){
		int nScheme = 0;
		if( PH7_VmStreamDeviceIsRemoteHost(zPath,(int)SyStrlen(zPath),&nScheme) ){
			/* `file://host/path` is the OTHER shape: a wrapper was found and
			 * declined the name, so php refuses outright rather than falling
			 * back. Its table is the one below with two sentences swapped --
			 * unlink() and rename() name the LOOKUP rather than a wrapper label,
			 * chmod() keeps its own, and mkdir()/rmdir() stay silent. */
			if( eOp == VFS_POP_UNLINK || eOp == VFS_POP_RENAME ){
				PH7_VmThrowWarningFmt(pCtx->pVm,"%s(): Unable to locate stream wrapper",
					ph7_function_name(pCtx));
			}else if( eOp == VFS_POP_CHMOD ){
				PH7_VmThrowWarningFmt(pCtx->pVm,
					"%s(): Cannot call %s() for a non-standard stream",
					ph7_function_name(pCtx),VfsMetadataVerb(pCtx));
			}
			ph7_result_bool(pCtx,0);
			return 1;
		}
		/* A scheme nothing is registered under: php names it and then takes the
		 * whole uri to the plain-files path below, which is what these ops run
		 * on. Once per lookup the C body makes: rename() resolves BOTH of its
		 * names and so says it twice, but its second is the wrapper-mismatch
		 * screen's own (see the pA/pB compare below) and not this one's. */
		VfsThrowUnknownWrapperWarning(pCtx,zPath);
		return 0;
	}
	zLabel = PH7_StreamWrapperLabel(pCtx->pVm,pStream);
	if( zLabel == 0 ){
		return 0;
	}
#ifndef PH7_DISABLE_BUILTIN_FUNC
	if( PH7_PharStreamIs(pStream) && eOp != VFS_POP_CHMOD ){
		/* ext/phar is the one built-in wrapper here that DOES implement the
		 * path operations -- an archive can have an entry deleted, created or
		 * renamed -- so it answers for those itself, with its own `phar.readonly`
		 * refusal. It implements no stream_metadata, so chmod(), chown() and
		 * chgrp() still take the sentence below. */
		return PH7_PharPathOp(pCtx,zPath,zDest,eOp);
	}
#endif
	switch( eOp ){
	case VFS_POP_UNLINK:
		PH7_VmThrowWarningFmt(pCtx->pVm,"%s(): %s does not allow unlinking",
			ph7_function_name(pCtx),zLabel);
		break;
	case VFS_POP_RENAME:
		PH7_VmThrowWarningFmt(pCtx->pVm,"%s(): %s wrapper does not support renaming",
			ph7_function_name(pCtx),zLabel);
		break;
	case VFS_POP_CHMOD:
		/* php's sentence names the function TWICE and the wrapper not at all. */
		PH7_VmThrowWarningFmt(pCtx->pVm,"%s(): Cannot call %s() for a non-standard stream",
			ph7_function_name(pCtx),VfsMetadataVerb(pCtx));
		break;
	default:
		/* mkdir() and rmdir(): php answers a bare false and says nothing. */
		break;
	}
	ph7_result_bool(pCtx,0);
	return 1;
}
/*
 * bool unlink (string $filename)
 *  Delete a file.
 * Parameters
 *  $filename
 *   Path to the file.
 * Return
 *  TRUE on success or FALSE on failure.
 */
static int PH7_vfs_unlink(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPath;
	ph7_vfs *pVfs;
	phl_stream_ctx *pStreamCtx;
	int rc,bThrew = 0;
	if( nArg < 1 || !VfsPathArgUsable(apArg[0]) ){
		/* Missing/Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's `?resource $context`, refused when it is a resource of another kind,
	 * and SET on the wrapper instance the write door below dispatches to. */
	pStreamCtx = PH7_StreamCtxFromArg(pCtx,nArg,apArg,1,"$context",0,&bThrew);
	if( bThrew ){
		return PH7_OK;
	}
	/* php's unlink() hands the wrapper the url and nothing else. */
	if( VfsUserWrite(pCtx,ph7_value_to_string(apArg[0],0),"unlink",
		(void *)pStreamCtx,0,0) ){
		return PH7_OK;
	}
	if( VfsBuiltinWrapperRefuses(pCtx,ph7_value_to_string(apArg[0],0),0,VFS_POP_UNLINK) ){
		return PH7_OK;
	}
	/* Point to the underlying vfs */
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xUnlink == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the desired directory */
	zPath = ph7_value_to_string(apArg[0],0);
	if( PH7_VfsBasedirRefused(pCtx,zPath) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	errno = 0;
	rc = pVfs->xUnlink(zPath);
	if( rc != PH7_OK ){
		VfsThrowSysWarning(pCtx,zPath);
	}
	/* IO return value */
	ph7_result_bool(pCtx,rc == PH7_OK);
	return PH7_OK;
}
/*
 * touch()'s "now": php hands utime() a NULL time only when the caller named no
 * time at all, and that call needs only write permission where a stamp needs
 * ownership.
 */
static int VfsTouchFlags(int nArg,ph7_value **apArg)
{
	if( (nArg < 2 || ph7_value_is_null(apArg[1])) && (nArg < 3 || ph7_value_is_null(apArg[2])) ){
		return PH7_VFS_TOUCH_NOW;
	}
	return 0;
}
/*
 * Whether chown()'s second argument is an ID rather than a NAME: php's
 * `string|int` takes an int (a bool or an integral float in range coerce to
 * one), and a string is a name however it reads -- chown($f, "1000") looks up
 * a user called "1000".
 */
static int VfsOwnerArgIsId(ph7_value *pArg)
{
	if( ph7_value_is_int(pArg) || ph7_value_is_bool(pArg) ){
		return 1;
	}
	if( ph7_value_is_float(pArg) ){
		double r = ph7_value_to_double(pArg);
		return r == r && r >= -9223372036854775808.0 && r < 9223372036854775808.0
			&& (double)(ph7_int64)r == r;
	}
	return 0;
}
/*
 * Change the owner (or with PH7_VFS_OWNER_GROUP the group) of zPath to what
 * pArg names. Answers the hook's code: PH7_OK, -2 for a name the system does
 * not know, -1 for a failed call; 1 when the VFS has no such hook at all.
 * A version-3 VFS has only the string doors and no link one.
 */
static int VfsCallOwner(ph7_context *pCtx,const char *zPath,ph7_value *pArg,int iFlags)
{
	ph7_vfs *pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	int bId = VfsOwnerArgIsId(pArg);
	int (*xOwn)(const char *,const char *);
	if( pVfs == 0 ){
		return 1;
	}
	if( pVfs->iVersion >= 4 && pVfs->xOwner ){
		return pVfs->xOwner(zPath,bId ? 0 : ph7_value_to_string(pArg,0),
			bId ? ph7_value_to_int64(pArg) : 0,iFlags);
	}
	if( iFlags & PH7_VFS_OWNER_LINK ){
		return 1;
	}
	xOwn = (iFlags & PH7_VFS_OWNER_GROUP) ? pVfs->xChgrp : pVfs->xChown;
	if( xOwn == 0 ){
		return 1;
	}
	return xOwn(zPath,ph7_value_to_string(pArg,0));
}
/*
 * ---------------------------------------------------------------------------
 * The plain-file wrapper's stream_metadata: what chmod(), chown(), chgrp(),
 * lchown(), lchgrp() and touch() become for a path that SAYS `file://`.
 *
 * php sends a bare path straight to the syscall, but a `file://` one to the
 * wrapper's metadata door (php_plain_files_metadata), which is a different
 * function with its own rules:
 *  - it strips exactly the seven bytes `file://`, case-insensitively, and
 *    nothing else -- so `file://localhost/tmp` is the RELATIVE path
 *    `localhost/tmp` there, though opening that url reads /tmp;
 *  - it always follows a link: the l- pair reaches it as plain chown();
 *  - every warning names the stripped path in the prefix, and a failed
 *    syscall reads "Operation failed: <reason>";
 *  - touch() creates a missing file first, and a failed create names the
 *    path once more: "Unable to create file <path> because <reason>";
 *  - on Windows the owner and group options do not exist at all, so they
 *    are its ValueError, and a url with a leading or trailing space is
 *    refused before the strip.
 * Answers 0 when zUrl is not a file:// path; otherwise sets the result.
 * ---------------------------------------------------------------------------
 */
static int VfsFileUrlMetadata(ph7_context *pCtx,const char *zUrl,int iOption,
	ph7_value *pArg,ph7_int64 nMtime,ph7_int64 nAtime,int iTouchFlags)
{
	const char *zFunc = ph7_function_name(pCtx);
	const char *zPath;
	ph7_vfs *pVfs;
	int bExists = 0;
	int rc = -1;
	if( zUrl == 0 || SyStrnicmp(zUrl,"file://",sizeof("file://")-1) != 0 ){
		return 0;
	}
#ifdef __WINNT__
	{
		sxu32 nUrl = SyStrlen(zUrl);
		if( nUrl > 0 && (zUrl[0] == ' ' || zUrl[nUrl-1] == ' ') ){
			PH7_VmThrowWarningFmt(pCtx->pVm,"%s(%s): %s",zFunc,zUrl,VfsStrerror(ENOENT));
			ph7_result_bool(pCtx,0);
			return 1;
		}
	}
#endif
	zPath = &zUrl[sizeof("file://")-1];
	if( PH7_VfsBasedirRefused(pCtx,zPath) ){
		ph7_result_bool(pCtx,0);
		return 1;
	}
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	errno = 0;
	switch( iOption ){
	case PH7_STREAM_META_TOUCH:
		if( pVfs && pVfs->iVersion >= 4 && pVfs->xTouchEx ){
			rc = pVfs->xTouchEx(zPath,nMtime,nAtime,iTouchFlags);
			bExists = rc != -1;
		}else if( pVfs && pVfs->xTouch ){
			bExists = pVfs->xFileExists ? pVfs->xFileExists(zPath) == PH7_OK : 1;
			rc = pVfs->xTouch(zPath,nMtime,nAtime);
		}else{
			break;
		}
		if( rc != PH7_OK && !bExists ){
			PH7_VmThrowWarningFmt(pCtx->pVm,"%s(%s): Unable to create file %s because %s",
				zFunc,zPath,zPath,VfsStrerror(errno));
			ph7_result_bool(pCtx,0);
			return 1;
		}
		break;
	case PH7_STREAM_META_OWNER_NAME:
	case PH7_STREAM_META_OWNER:
	case PH7_STREAM_META_GROUP_NAME:
	case PH7_STREAM_META_GROUP:
#ifdef __WINNT__
		SXUNUSED(pArg);
		return PH7_VmThrowException(pCtx,"ValueError",
			"Unknown option %d for stream_metadata",iOption);
#else
		{
			int bGroup = iOption == PH7_STREAM_META_GROUP_NAME || iOption == PH7_STREAM_META_GROUP;
			/* The metadata door always follows a link: lchown() reaches it as chown(). */
			rc = VfsCallOwner(pCtx,zPath,pArg,bGroup ? PH7_VFS_OWNER_GROUP : 0);
			if( rc == 1 ){
				rc = -1;
				break;
			}
			if( rc == -2 ){
				PH7_VmThrowWarningFmt(pCtx->pVm,"%s(%s): Unable to find %s for %s",
					zFunc,zPath,bGroup ? "gid" : "uid",ph7_value_to_string(pArg,0));
				ph7_result_bool(pCtx,0);
				return 1;
			}
		}
		break;
#endif
	case PH7_STREAM_META_ACCESS:
		if( pVfs && pVfs->xChmod ){
			rc = pVfs->xChmod(zPath,ph7_value_to_int(pArg));
		}
		break;
	default:
		break;
	}
	if( rc != PH7_OK ){
		PH7_VmThrowWarningFmt(pCtx->pVm,"%s(%s): Operation failed: %s",
			zFunc,zPath,VfsStrerror(errno));
	}
	ph7_result_bool(pCtx,rc == PH7_OK);
	return 1;
}
/*
 * bool chmod(string $filename,int $mode)
 *  Attempts to change the mode of the specified file to that given in mode.
 * Parameters
 *  $filename
 *   Path to the file.
 * $mode
 *   Mode (Must be an integer)
 * Return
 *  TRUE on success or FALSE on failure.
 */
static int PH7_vfs_chmod(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPath;
	ph7_vfs *pVfs;
	int iMode;
	int rc;
	if( nArg < 2 || !VfsPathArgUsable(apArg[0]) ){
		/* Missing/Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's chmod() is a stream_metadata(STREAM_META_ACCESS) on a wrapper path. */
	{
		ph7_value sOp,sVal;
		ph7_value *apExtra[2];
		int bDone;
		PH7_MemObjInit(pCtx->pVm,&sOp);
		PH7_MemObjInit(pCtx->pVm,&sVal);
		ph7_value_int(&sOp,PH7_STREAM_META_ACCESS);
		ph7_value_int(&sVal,ph7_value_to_int(apArg[1]));
		apExtra[0] = &sOp;
		apExtra[1] = &sVal;
		bDone = VfsUserWrite(pCtx,ph7_value_to_string(apArg[0],0),"stream_metadata",
			0,apExtra,2);
		PH7_MemObjRelease(&sOp);
		PH7_MemObjRelease(&sVal);
		if( bDone ){
			return PH7_OK;
		}
	}
	if( VfsBuiltinWrapperRefuses(pCtx,ph7_value_to_string(apArg[0],0),0,VFS_POP_CHMOD) ){
		return PH7_OK;
	}
	if( VfsFileUrlMetadata(pCtx,ph7_value_to_string(apArg[0],0),PH7_STREAM_META_ACCESS,
		apArg[1],0,0,0) ){
		return PH7_OK;
	}
	/* Point to the underlying vfs */
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xChmod == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the desired directory */
	zPath = ph7_value_to_string(apArg[0],0);
	/* Extract the mode */
	iMode = ph7_value_to_int(apArg[1]);
	if( PH7_VfsBasedirRefused(pCtx,zPath) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	errno = 0;
	rc = pVfs->xChmod(zPath,iMode);
	if( rc != PH7_OK ){
		/* php warns with the C library's own reason and names NO path -- one of
		 * the family's two shapes, the one mkdir() and the link pair share.
		 * PHL answered FALSE in silence. */
		PH7_VmThrowWarningFmt(pCtx->pVm,"%s(): %s",
			ph7_function_name(pCtx),VfsStrerror(errno));
	}
	/* IO return value */
	ph7_result_bool(pCtx,rc == PH7_OK);
	return PH7_OK;
}
/*
 * bool chown(string $filename,string|int $user)
 * bool chgrp(string $filename,string|int $group)
 * bool lchown(string $filename,string|int $user)
 * bool lchgrp(string $filename,string|int $group)
 *  Change the owner or the group of a file, by name or by number; the l- pair
 *  changes a symbolic link itself and not its target (not on Windows, where
 *  php declares neither).
 * Return
 *  TRUE on success or FALSE on failure.
 */
static int VfsOwnership(ph7_context *pCtx,int nArg,ph7_value **apArg,int bGroup,int bLink)
{
	const char *zPath;
	int rc;
	if( nArg < 2 || !VfsPathArgUsable(apArg[0]) ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's chown() is a stream_metadata() on a wrapper path, and WHICH verb it is
	 * depends on the argument's TYPE: an integer names the id, anything else the
	 * name. lchown() and lchgrp() ask a wrapper the very same question. */
	{
		ph7_value sOp,sVal;
		ph7_value *apExtra[2];
		int bDone;
		int bId = VfsOwnerArgIsId(apArg[1]);
		PH7_MemObjInit(pCtx->pVm,&sOp);
		PH7_MemObjInit(pCtx->pVm,&sVal);
		if( bGroup ){
			ph7_value_int(&sOp,bId ? PH7_STREAM_META_GROUP : PH7_STREAM_META_GROUP_NAME);
		}else{
			ph7_value_int(&sOp,bId ? PH7_STREAM_META_OWNER : PH7_STREAM_META_OWNER_NAME);
		}
		if( bId ){
			ph7_value_int64(&sVal,ph7_value_to_int64(apArg[1]));
		}else{
			int nName = 0;
			const char *zVal = ph7_value_to_string(apArg[1],&nName);
			ph7_value_string(&sVal,zVal,nName);
		}
		apExtra[0] = &sOp;
		apExtra[1] = &sVal;
		bDone = VfsUserWrite(pCtx,ph7_value_to_string(apArg[0],0),"stream_metadata",
			0,apExtra,2);
		PH7_MemObjRelease(&sOp);
		PH7_MemObjRelease(&sVal);
		if( bDone ){
			return PH7_OK;
		}
	}
	if( VfsBuiltinWrapperRefuses(pCtx,ph7_value_to_string(apArg[0],0),0,VFS_POP_CHMOD) ){
		return PH7_OK;
	}
	{
		int bId = VfsOwnerArgIsId(apArg[1]);
		int iOption = bGroup
			? (bId ? PH7_STREAM_META_GROUP : PH7_STREAM_META_GROUP_NAME)
			: (bId ? PH7_STREAM_META_OWNER : PH7_STREAM_META_OWNER_NAME);
		if( VfsFileUrlMetadata(pCtx,ph7_value_to_string(apArg[0],0),iOption,apArg[1],0,0,0) ){
			return PH7_OK;
		}
	}
	/* Point to the desired file and perform the requested operation */
	zPath = ph7_value_to_string(apArg[0],0);
	if( PH7_VfsBasedirRefused(pCtx,zPath) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	errno = 0;
	rc = VfsCallOwner(pCtx,zPath,apArg[1],
		(bGroup ? PH7_VFS_OWNER_GROUP : 0)|(bLink ? PH7_VFS_OWNER_LINK : 0));
	if( rc == 1 ){
		/* No ownership to change: Windows has neither a uid nor anything to look
		 * one up in, and php's own build there keeps the function and answers a
		 * SILENT false for it -- asked of php 8.5.8 on the gate guest. */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( rc != PH7_OK ){
		/* php words a failed NAME lookup differently from a failed syscall, and names no
		 * path in either: "chown(): Unable to find uid for bogus" vs
		 * "chown(): Operation not permitted". */
		if( rc == -2 ){
			PH7_VmThrowWarningFmt(pCtx->pVm,"%s(): Unable to find %s for %s",
				ph7_function_name(pCtx),bGroup ? "gid" : "uid",ph7_value_to_string(apArg[1],0));
		}else{
			PH7_VmThrowWarningFmt(pCtx->pVm,"%s(): %s",
				ph7_function_name(pCtx),VfsStrerror(errno));
		}
	}
	/* IO return value */
	ph7_result_bool(pCtx,rc == PH7_OK);
	return PH7_OK;
}
static int PH7_vfs_chown(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return VfsOwnership(pCtx,nArg,apArg,0,0);
}
static int PH7_vfs_chgrp(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return VfsOwnership(pCtx,nArg,apArg,1,0);
}
#ifndef __WINNT__
static int PH7_vfs_lchown(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return VfsOwnership(pCtx,nArg,apArg,0,1);
}
static int PH7_vfs_lchgrp(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return VfsOwnership(pCtx,nArg,apArg,1,1);
}
#endif
/*
 * int64 disk_free_space(string $directory)
 *  Returns available space on filesystem or disk partition.
 * Parameters
 *  $directory
 *   A directory of the filesystem or disk partition.
 * Return
 *  Returns the number of available bytes as a 64-bit integer or FALSE on failure.
 */
static int PH7_vfs_disk_free_space(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPath;
	ph7_int64 iSize;
	ph7_vfs *pVfs;
	if( nArg < 1 || !VfsPathArgUsable(apArg[0]) ){
		/* Missing/Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the underlying vfs */
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xFreeSpace == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the desired directory */
	zPath = ph7_value_to_string(apArg[0],0);
	if( zPath == 0 || zPath[0] == 0 ){
		/* php answers FALSE for an empty one and says nothing, as the stat
		 * family does. */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( PH7_VfsBasedirRefused(pCtx,zPath) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	errno = 0;
	iSize = pVfs->xFreeSpace(zPath);
	if( iSize < 0 ){
		/* php answers FALSE and warns with the C library's own reason
		 * (`disk_free_space(): No such file or directory`). PHL answered int(-1) --
		 * truthy, and a plausible-looking byte count for a caller that only tests
		 * `if ($free)` or compares it against a threshold. */
		PH7_VmThrowWarningFmt(pCtx->pVm,"%s(): %s",
			ph7_function_name(pCtx),VfsStrerror(errno));
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's return type is FLOAT, not int: the value can exceed what an int holds
	 * on a large volume, and a `===`/gettype()/json_encode() reader sees the
	 * difference on every volume. */
	ph7_result_double(pCtx,(double)iSize);
	return PH7_OK;
}
/*
 * int64 disk_total_space(string $directory)
 *  Returns the total size of a filesystem or disk partition.
 * Parameters
 *  $directory
 *   A directory of the filesystem or disk partition.
 * Return
 *  Returns the number of available bytes as a 64-bit integer or FALSE on failure.
 */
static int PH7_vfs_disk_total_space(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPath;
	ph7_int64 iSize;
	ph7_vfs *pVfs;
	if( nArg < 1 || !VfsPathArgUsable(apArg[0]) ){
		/* Missing/Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the underlying vfs */
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xTotalSpace == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the desired directory */
	zPath = ph7_value_to_string(apArg[0],0);
	if( PH7_VfsBasedirRefused(pCtx,zPath) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	errno = 0;
	iSize = pVfs->xTotalSpace(zPath);
	if( iSize < 0 ){
		/* php answers FALSE and warns with the C library's own reason
		 * (`disk_free_space(): No such file or directory`). PHL answered int(-1) --
		 * truthy, and a plausible-looking byte count for a caller that only tests
		 * `if ($free)` or compares it against a threshold. */
		PH7_VmThrowWarningFmt(pCtx->pVm,"%s(): %s",
			ph7_function_name(pCtx),VfsStrerror(errno));
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's return type is FLOAT, not int: the value can exceed what an int holds
	 * on a large volume, and a `===`/gettype()/json_encode() reader sees the
	 * difference on every volume. */
	ph7_result_double(pCtx,(double)iSize);
	return PH7_OK;
}
/*
 * bool file_exists(string $filename)
 *  Checks whether a file or directory exists.
 * Parameters
 *  $filename
 *   Path to the file.
 * Return
 *  TRUE on success or FALSE on failure.
 */
static int PH7_vfs_file_exists(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPath;
	ph7_vfs *pVfs;
	int rc;
	if( nArg < 1 || !VfsPathArgUsable(apArg[0]) ){
		/* Missing/Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( VfsStatNulRefused(pCtx,apArg[0],1) ){
		return PH7_OK;
	}
	/* php asks the wrapper that owns the path before anything else
	 * (php_stream_url_stat_path); the VFS answers only what none owns. */
	if( VfsUserStat(pCtx,ph7_value_to_string(apArg[0],0),PH7_STAT_ASK_EXISTS) ){
		return PH7_OK;
	}
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xFileExists == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the desired directory */
	zPath = ph7_value_to_string(apArg[0],0);
	if( PH7_VfsBasedirRefused(pCtx,zPath) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	rc = pVfs->xFileExists(zPath);
	/* IO return value */
	ph7_result_bool(pCtx,rc == PH7_OK);
	return PH7_OK;
}
/*
 * int64 file_size(string $filename)
 *  Gets the size for the given file.
 * Parameters
 *  $filename
 *   Path to the file.
 * Return
 *  File size on success or FALSE on failure.
 */
static int PH7_vfs_file_size(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPath;
	ph7_int64 iSize;
	ph7_vfs *pVfs;
	if( nArg < 1 || !VfsPathArgUsable(apArg[0]) ){
		/* Missing/Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( VfsStatNulRefused(pCtx,apArg[0],0) ){
		return PH7_OK;
	}
	/* php asks the wrapper that owns the path before anything else
	 * (php_stream_url_stat_path); the VFS answers only what none owns. */
	if( VfsUserStat(pCtx,ph7_value_to_string(apArg[0],0),PH7_STAT_ASK_SIZE) ){
		return PH7_OK;
	}
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xFileSize == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the desired directory */
	zPath = ph7_value_to_string(apArg[0],0);
	if( PH7_VfsBasedirRefused(pCtx,zPath) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	iSize = pVfs->xFileSize(zPath);
	if( iSize < 0 ){
		/* php: a stat failure warns and returns FALSE -- PH7 returned int(-1), which is
		 * truthy and compares equal to nothing a caller would test for. An EMPTY
		 * path is the family's silence (VfsThrowStatWarning). */
		VfsThrowStatWarning(pCtx,zPath,0);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* IO return value */
	ph7_result_int64(pCtx,iSize);
	return PH7_OK;
}
/*
 * int64 fileatime(string $filename)
 *  Gets the last access time of the given file.
 * Parameters
 *  $filename
 *   Path to the file.
 * Return
 *  File atime on success or FALSE on failure.
 */
static int PH7_vfs_file_atime(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPath;
	ph7_int64 iTime;
	ph7_vfs *pVfs;
	if( nArg < 1 || !VfsPathArgUsable(apArg[0]) ){
		/* Missing/Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( VfsStatNulRefused(pCtx,apArg[0],0) ){
		return PH7_OK;
	}
	/* php asks the wrapper that owns the path before anything else
	 * (php_stream_url_stat_path); the VFS answers only what none owns. */
	if( VfsUserStat(pCtx,ph7_value_to_string(apArg[0],0),PH7_STAT_ASK_ATIME) ){
		return PH7_OK;
	}
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xFileAtime == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the desired directory */
	zPath = ph7_value_to_string(apArg[0],0);
	if( PH7_VfsBasedirRefused(pCtx,zPath) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	iTime = pVfs->xFileAtime(zPath);
	if( iTime < 0 && !VfsPathStatable(pVfs,zPath) ){
		/* php: a stat failure warns and answers FALSE. PH7 answered int(-1) --
		 * truthy, and one second before the epoch is also a real timestamp, which
		 * is why the verdict comes from the VFS rather than from the value. */
		VfsThrowStatWarning(pCtx,zPath,0);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* IO return value */
	ph7_result_int64(pCtx,iTime);
	return PH7_OK;
}
/*
 * int64 filemtime(string $filename)
 *  Gets file modification time.
 * Parameters
 *  $filename
 *   Path to the file.
 * Return
 *  File mtime on success or FALSE on failure.
 */
static int PH7_vfs_file_mtime(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPath;
	ph7_int64 iTime;
	ph7_vfs *pVfs;
	if( nArg < 1 || !VfsPathArgUsable(apArg[0]) ){
		/* Missing/Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( VfsStatNulRefused(pCtx,apArg[0],0) ){
		return PH7_OK;
	}
	/* php asks the wrapper that owns the path before anything else
	 * (php_stream_url_stat_path); the VFS answers only what none owns. */
	if( VfsUserStat(pCtx,ph7_value_to_string(apArg[0],0),PH7_STAT_ASK_MTIME) ){
		return PH7_OK;
	}
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xFileMtime == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the desired directory */
	zPath = ph7_value_to_string(apArg[0],0);
	if( PH7_VfsBasedirRefused(pCtx,zPath) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	iTime = pVfs->xFileMtime(zPath);
	if( iTime < 0 && !VfsPathStatable(pVfs,zPath) ){
		/* php: a stat failure warns and answers FALSE. PH7 answered int(-1) --
		 * truthy, and one second before the epoch is also a real timestamp, which
		 * is why the verdict comes from the VFS rather than from the value. */
		VfsThrowStatWarning(pCtx,zPath,0);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* IO return value */
	ph7_result_int64(pCtx,iTime);
	return PH7_OK;
}
/*
 * int64 filectime(string $filename)
 *  Gets inode change time of file.
 * Parameters
 *  $filename
 *   Path to the file.
 * Return
 *  File ctime on success or FALSE on failure.
 */
static int PH7_vfs_file_ctime(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPath;
	ph7_int64 iTime;
	ph7_vfs *pVfs;
	if( nArg < 1 || !VfsPathArgUsable(apArg[0]) ){
		/* Missing/Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( VfsStatNulRefused(pCtx,apArg[0],0) ){
		return PH7_OK;
	}
	/* php asks the wrapper that owns the path before anything else
	 * (php_stream_url_stat_path); the VFS answers only what none owns. */
	if( VfsUserStat(pCtx,ph7_value_to_string(apArg[0],0),PH7_STAT_ASK_CTIME) ){
		return PH7_OK;
	}
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xFileCtime == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the desired directory */
	zPath = ph7_value_to_string(apArg[0],0);
	if( PH7_VfsBasedirRefused(pCtx,zPath) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	iTime = pVfs->xFileCtime(zPath);
	if( iTime < 0 && !VfsPathStatable(pVfs,zPath) ){
		/* php: a stat failure warns and answers FALSE. PH7 answered int(-1) --
		 * truthy, and one second before the epoch is also a real timestamp, which
		 * is why the verdict comes from the VFS rather than from the value. */
		VfsThrowStatWarning(pCtx,zPath,0);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* IO return value */
	ph7_result_int64(pCtx,iTime);
	return PH7_OK;
}
/*
 * bool is_file(string $filename)
 *  Tells whether the filename is a regular file.
 * Parameters
 *  $filename
 *   Path to the file.
 * Return
 *  TRUE on success or FALSE on failure.
 */
static int PH7_vfs_is_file(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPath;
	ph7_vfs *pVfs;
	int rc;
	if( nArg < 1 || !VfsPathArgUsable(apArg[0]) ){
		/* Missing/Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( VfsStatNulRefused(pCtx,apArg[0],1) ){
		return PH7_OK;
	}
	/* php asks the wrapper that owns the path before anything else
	 * (php_stream_url_stat_path); the VFS answers only what none owns. */
	if( VfsUserStat(pCtx,ph7_value_to_string(apArg[0],0),PH7_STAT_ASK_IS_FILE) ){
		return PH7_OK;
	}
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xIsfile == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the desired directory */
	zPath = ph7_value_to_string(apArg[0],0);
	if( PH7_VfsBasedirRefused(pCtx,zPath) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	rc = pVfs->xIsfile(zPath);
	/* IO return value */
	ph7_result_bool(pCtx,rc == PH7_OK);
	return PH7_OK;
}
/*
 * bool is_link(string $filename)
 *  Tells whether the filename is a symbolic link.
 * Parameters
 *  $filename
 *   Path to the file.
 * Return
 *  TRUE on success or FALSE on failure.
 */
static int PH7_vfs_is_link(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPath;
	ph7_vfs *pVfs;
	int rc;
	if( nArg < 1 || !VfsPathArgUsable(apArg[0]) ){
		/* Missing/Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( VfsStatNulRefused(pCtx,apArg[0],1) ){
		return PH7_OK;
	}
	/* php asks the wrapper that owns the path before anything else
	 * (php_stream_url_stat_path); the VFS answers only what none owns. */
	if( VfsUserStat(pCtx,ph7_value_to_string(apArg[0],0),PH7_STAT_ASK_IS_LINK) ){
		return PH7_OK;
	}
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xIslink == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the desired directory */
	zPath = ph7_value_to_string(apArg[0],0);
	if( PH7_VfsBasedirRefused(pCtx,zPath) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	rc = pVfs->xIslink(zPath);
	/* IO return value */
	ph7_result_bool(pCtx,rc == PH7_OK);
	return PH7_OK;
}
/*
 * bool is_readable(string $filename)
 *  Tells whether a file exists and is readable.
 * Parameters
 *  $filename
 *   Path to the file.
 * Return
 *  TRUE on success or FALSE on failure.
 */
static int PH7_vfs_is_readable(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPath;
	ph7_vfs *pVfs;
	int rc;
	if( nArg < 1 || !VfsPathArgUsable(apArg[0]) ){
		/* Missing/Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( VfsStatNulRefused(pCtx,apArg[0],1) ){
		return PH7_OK;
	}
	/* php asks the wrapper that owns the path before anything else
	 * (php_stream_url_stat_path); the VFS answers only what none owns. */
	if( VfsUserStat(pCtx,ph7_value_to_string(apArg[0],0),PH7_STAT_ASK_IS_R) ){
		return PH7_OK;
	}
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xReadable == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the desired directory */
	zPath = ph7_value_to_string(apArg[0],0);
	if( PH7_VfsBasedirRefused(pCtx,zPath) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	rc = pVfs->xReadable(zPath);
	/* IO return value */
	ph7_result_bool(pCtx,rc == PH7_OK);
	return PH7_OK;
}
/*
 * bool is_writable(string $filename)
 *  Tells whether the filename is writable.
 * Parameters
 *  $filename
 *   Path to the file.
 * Return
 *  TRUE on success or FALSE on failure.
 */
static int PH7_vfs_is_writable(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPath;
	ph7_vfs *pVfs;
	int rc;
	if( nArg < 1 || !VfsPathArgUsable(apArg[0]) ){
		/* Missing/Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( VfsStatNulRefused(pCtx,apArg[0],1) ){
		return PH7_OK;
	}
	/* php asks the wrapper that owns the path before anything else
	 * (php_stream_url_stat_path); the VFS answers only what none owns. */
	if( VfsUserStat(pCtx,ph7_value_to_string(apArg[0],0),PH7_STAT_ASK_IS_W) ){
		return PH7_OK;
	}
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xWritable == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the desired directory */
	zPath = ph7_value_to_string(apArg[0],0);
	if( PH7_VfsBasedirRefused(pCtx,zPath) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	rc = pVfs->xWritable(zPath);
	/* IO return value */
	ph7_result_bool(pCtx,rc == PH7_OK);
	return PH7_OK;
}
/*
 * bool is_executable(string $filename)
 *  Tells whether the filename is executable.
 * Parameters
 *  $filename
 *   Path to the file.
 * Return
 *  TRUE on success or FALSE on failure.
 */
static int PH7_vfs_is_executable(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPath;
	ph7_vfs *pVfs;
	int rc;
	if( nArg < 1 || !VfsPathArgUsable(apArg[0]) ){
		/* Missing/Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( VfsStatNulRefused(pCtx,apArg[0],1) ){
		return PH7_OK;
	}
	/* php asks the wrapper that owns the path before anything else
	 * (php_stream_url_stat_path); the VFS answers only what none owns. */
	if( VfsUserStat(pCtx,ph7_value_to_string(apArg[0],0),PH7_STAT_ASK_IS_X) ){
		return PH7_OK;
	}
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xExecutable == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the desired directory */
	zPath = ph7_value_to_string(apArg[0],0);
	if( PH7_VfsBasedirRefused(pCtx,zPath) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	rc = pVfs->xExecutable(zPath);
	/* IO return value */
	ph7_result_bool(pCtx,rc == PH7_OK);
	return PH7_OK;
}
/*
 * string filetype(string $filename)
 *  Gets file type.
 * Parameters
 *  $filename
 *   Path to the file.
 * Return
 *  The type of the file. Possible values are fifo, char, dir, block, link
 *  file, socket and unknown.
 */
static int PH7_vfs_filetype(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPath;
	ph7_vfs *pVfs;
	if( nArg < 1 || !VfsPathArgUsable(apArg[0]) ){
		/* Missing/Invalid argument,return 'unknown' */
		ph7_result_string(pCtx,"unknown",sizeof("unknown")-1);
		return PH7_OK;
	}
	if( VfsStatNulRefused(pCtx,apArg[0],0) ){
		return PH7_OK;
	}
	/* php asks the wrapper that owns the path before anything else
	 * (php_stream_url_stat_path); the VFS answers only what none owns. */
	if( VfsUserStat(pCtx,ph7_value_to_string(apArg[0],0),PH7_STAT_ASK_TYPE) ){
		return PH7_OK;
	}
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xFiletype == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the desired directory */
	zPath = ph7_value_to_string(apArg[0],0);
	/* Set the empty string as the default return value */
	ph7_result_string(pCtx,"",0);
	if( PH7_VfsBasedirRefused(pCtx,zPath) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	if( pVfs->xFiletype(zPath,pCtx) != PH7_OK ){
		/* php LSTATs here (which is why a symlink answers "link") and a failure is
		 * the `Lstat failed for` warning plus FALSE. PHL answered the string
		 * "unknown" -- a real return value of this function, so a caller could not
		 * tell a missing path from a socket or a fifo. */
		VfsThrowStatWarning(pCtx,zPath,1);
		ph7_result_bool(pCtx,0);
	}
	return PH7_OK;
}
/*
 * array stat(string $filename)
 *  Gives information about a file.
 * Parameters
 *  $filename
 *   Path to the file.
 * Return
 *  An associative array on success holding the following entries on success
 *  0   dev     device number
 * 1    ino     inode number (zero on windows)
 * 2    mode    inode protection mode
 * 3    nlink   number of links
 * 4    uid     userid of owner (zero on windows)
 * 5    gid     groupid of owner (zero on windows)
 * 6    rdev    device type, if inode device
 * 7    size    size in bytes
 * 8    atime   time of last access (Unix timestamp)
 * 9    mtime   time of last modification (Unix timestamp)
 * 10   ctime   time of last inode change (Unix timestamp)
 * 11   blksize blocksize of filesystem IO (zero on windows)
 * 12   blocks  number of 512-byte blocks allocated.
 * Note:
 *  FALSE is returned on failure.
 */
static int PH7_vfs_stat(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_value *pArray,*pValue;
	const char *zPath;
	ph7_vfs *pVfs;
	int rc;
	if( nArg < 1 || !VfsPathArgUsable(apArg[0]) ){
		/* Missing/Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( VfsStatNulRefused(pCtx,apArg[0],0) ){
		return PH7_OK;
	}
	/* php asks the wrapper that owns the path before anything else
	 * (php_stream_url_stat_path); the VFS answers only what none owns. */
	if( VfsUserStat(pCtx,ph7_value_to_string(apArg[0],0),PH7_STAT_ASK_STAT) ){
		return PH7_OK;
	}
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xStat == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Create the array and the working value */
	pArray = ph7_context_new_array(pCtx);
	pValue = ph7_context_new_scalar(pCtx);
	if( pArray == 0 || pValue == 0 ){
		ph7_context_throw_error(pCtx,PH7_CTX_ERR,"PH7 is running out of memory");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the file path */
	zPath = ph7_value_to_string(apArg[0],0);
	if( PH7_VfsBasedirRefused(pCtx,zPath) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	rc = pVfs->xStat(zPath,pArray,pValue);
	if( rc != PH7_OK ){
		/* php warns before answering FALSE -- the same `stat failed for` /
		 * `Lstat failed for` line the rest of the family raises. PHL returned the
		 * FALSE in silence, so a missing path and an empty result looked alike. */
		VfsThrowStatWarning(pCtx,zPath,0);
		ph7_result_bool(pCtx,0);
	}else{
		/* php's answer is the thirteen fields TWICE: numeric 0..12 then named. */
		ph7_value *pFull = ph7_context_new_array(pCtx);
		if( pFull && PH7_VfsStatDoubleUp(pArray,pFull) == PH7_OK ){
			ph7_result_value(pCtx,pFull);
		}else{
			ph7_result_value(pCtx,pArray);
		}
	}
	/* Don't worry about freeing memory here,everything will be released
	 * automatically as soon we return from this function. */
	return PH7_OK;
}
/*
 * array lstat(string $filename)
 *  Gives information about a file or symbolic link.
 * Parameters
 *  $filename
 *   Path to the file.
 * Return
 *  An associative array on success holding the following entries on success
 *  0   dev     device number
 * 1    ino     inode number (zero on windows)
 * 2    mode    inode protection mode
 * 3    nlink   number of links
 * 4    uid     userid of owner (zero on windows)
 * 5    gid     groupid of owner (zero on windows)
 * 6    rdev    device type, if inode device
 * 7    size    size in bytes
 * 8    atime   time of last access (Unix timestamp)
 * 9    mtime   time of last modification (Unix timestamp)
 * 10   ctime   time of last inode change (Unix timestamp)
 * 11   blksize blocksize of filesystem IO (zero on windows)
 * 12   blocks  number of 512-byte blocks allocated.
 * Note:
 *  FALSE is returned on failure.
 */
static int PH7_vfs_lstat(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_value *pArray,*pValue;
	const char *zPath;
	ph7_vfs *pVfs;
	int rc;
	if( nArg < 1 || !VfsPathArgUsable(apArg[0]) ){
		/* Missing/Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( VfsStatNulRefused(pCtx,apArg[0],0) ){
		return PH7_OK;
	}
	/* php asks the wrapper that owns the path before anything else
	 * (php_stream_url_stat_path); the VFS answers only what none owns. */
	if( VfsUserStat(pCtx,ph7_value_to_string(apArg[0],0),PH7_STAT_ASK_LSTAT) ){
		return PH7_OK;
	}
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xlStat == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Create the array and the working value */
	pArray = ph7_context_new_array(pCtx);
	pValue = ph7_context_new_scalar(pCtx);
	if( pArray == 0 || pValue == 0 ){
		ph7_context_throw_error(pCtx,PH7_CTX_ERR,"PH7 is running out of memory");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the file path */
	zPath = ph7_value_to_string(apArg[0],0);
	if( PH7_VfsBasedirRefused(pCtx,zPath) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	rc = pVfs->xlStat(zPath,pArray,pValue);
	if( rc != PH7_OK ){
		/* php warns before answering FALSE -- the same `stat failed for` /
		 * `Lstat failed for` line the rest of the family raises. PHL returned the
		 * FALSE in silence, so a missing path and an empty result looked alike. */
		VfsThrowStatWarning(pCtx,zPath,1);
		ph7_result_bool(pCtx,0);
	}else{
		/* php's answer is the thirteen fields TWICE: numeric 0..12 then named. */
		ph7_value *pFull = ph7_context_new_array(pCtx);
		if( pFull && PH7_VfsStatDoubleUp(pArray,pFull) == PH7_OK ){
			ph7_result_value(pCtx,pFull);
		}else{
			ph7_result_value(pCtx,pArray);
		}
	}
	/* Don't worry about freeing memory here,everything will be released
	 * automatically as soon we return from this function. */
	return PH7_OK;
}
/*
 * int|false fileowner / filegroup / fileinode / fileperms (string $filename)
 *  One stat() with one of its fields taken out of it, which is exactly how php
 *  implements them (php_stat's FS_OWNER / FS_GROUP / FS_INODE / FS_PERMS arms).
 *
 * They were prelude PHP wrapping stat(), which cost them php's diagnostic twice
 * over: three of the four said NOTHING on a failed stat (the fourth raised its own
 * `trigger_error`, so its errno was E_USER_WARNING's 512 rather than E_WARNING's 2
 * and its line was the prelude's, not the caller's). In C the family shares one
 * warning site with the rest of stat(), and the four get real signature rows.
 */
static int VfsStatField(ph7_context *pCtx,int nArg,ph7_value **apArg,const char *zField,int eAsk)
{
	ph7_value *pArray,*pValue,*pField;
	const char *zPath;
	ph7_vfs *pVfs;
	int rc;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( VfsStatNulRefused(pCtx,apArg[0],0) ){
		return PH7_OK;
	}
	/* php asks the wrapper that owns the path before anything else
	 * (php_stream_url_stat_path); the VFS answers only what none owns. */
	if( VfsUserStat(pCtx,ph7_value_to_string(apArg[0],0),eAsk) ){
		return PH7_OK;
	}
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xStat == 0 ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pArray = ph7_context_new_array(pCtx);
	pValue = ph7_context_new_scalar(pCtx);
	if( pArray == 0 || pValue == 0 ){
		ph7_context_throw_error(pCtx,PH7_CTX_ERR,"PH7 is running out of memory");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zPath = ph7_value_to_string(apArg[0],0);
	if( PH7_VfsBasedirRefused(pCtx,zPath) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	rc = pVfs->xStat(zPath,pArray,pValue);
	if( rc != PH7_OK ){
		VfsThrowStatWarning(pCtx,zPath,0);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pField = ph7_array_fetch(pArray,zField,-1);
	if( pField == 0 ){
		/* The VFS answered a stat array without this field: nothing to report but
		 * the failure itself, which is what php answers when its own stat has no
		 * such member either. */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	ph7_result_int64(pCtx,ph7_value_to_int64(pField));
	return PH7_OK;
}
/*
 * int|false getlastmod() / getmyinode()
 *  One field of the MAIN script's stat (php_statpage): its mtime or its inode,
 *  wherever the call is made from. Code with no file behind it -- `-r`, an
 *  embedder's snippet -- has no page to stat, and php answers false, as it does
 *  for a stat that fails: silently.
 */
static int VfsMainScriptField(ph7_context *pCtx,const char *zField)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_vfs *pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	SyString *pMain,*pFirst;
	ph7_value *pArray,*pValue,*pField;
	if( pVm->bMainPhpOnly || SySetUsed(&pVm->aFiles) < 1 || SySetUsed(&pVm->aIncluded) < 1
	 || pVfs == 0 || pVfs->xStat == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* The main script is the bottom of the file stack AND the first registered
	 * include; a run whose program came from no file registers none there. */
	pMain = (SyString *)SySetBasePtr(&pVm->aFiles);
	pFirst = (SyString *)SySetBasePtr(&pVm->aIncluded);
	if( pMain->zString != pFirst->zString ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pArray = ph7_context_new_array(pCtx);
	pValue = ph7_context_new_scalar(pCtx);
	if( pArray == 0 || pValue == 0 || pVfs->xStat(pMain->zString,pArray,pValue) != PH7_OK
	 || (pField = ph7_array_fetch(pArray,zField,-1)) == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	ph7_result_int64(pCtx,ph7_value_to_int64(pField));
	return PH7_OK;
}
static int PH7_vfs_getlastmod(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	return VfsMainScriptField(pCtx,"mtime");
}
/*
 * int realpath_cache_size() / array realpath_cache_get()
 *  php's realpath cache: what it holds and how many bytes that takes. This
 *  engine resolves every path afresh and keeps no such cache, so it answers
 *  what php answers with the cache turned off (realpath_cache_size=0): an
 *  empty one.
 */
static int PH7_vfs_realpath_cache_size(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	ph7_result_int(pCtx,0);
	return PH7_OK;
}
static int PH7_vfs_realpath_cache_get(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_value *pArray;
	SXUNUSED(nArg); SXUNUSED(apArg);
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * bool dl(string $extension_filename)
 *  php's dl(), which loads an extension module into the running script. This
 *  engine cannot run php's modules, but it refuses the way php does on the way
 *  there: with enable_dl off, a name too long or with a directory in it, and
 *  with extension_dir empty (silently). Otherwise it asks the dynamic loader
 *  for extension_dir/NAME and then extension_dir/NAME.so (php_NAME.dll on
 *  Windows), exactly as php does, and reports the loader's own errors when
 *  neither opens. A library that does open is php's "Invalid library" when it
 *  is not a php module -- and when it is one, the module this engine cannot
 *  initialize.
 */
#ifdef __WINNT__
#include <windows.h>
typedef HMODULE DlHandle;
static DlHandle DlOpen(const char *zPath,SyBlob *pErr)
{
	DlHandle h = LoadLibraryA(zPath);
	if( h == 0 ){
		char zMsg[512];
		DWORD n = FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM|FORMAT_MESSAGE_IGNORE_INSERTS,0,GetLastError(),0,zMsg,sizeof(zMsg),0);
		while( n > 0 && (zMsg[n-1] == ' ' || zMsg[n-1] == '\r' || zMsg[n-1] == '\n' || zMsg[n-1] == '\t') ){
			n--;
		}
		if( n > 0 ){
			SyBlobAppend(pErr,zMsg,(sxu32)n);
		}else{
			SyBlobAppend(pErr,"<No message>",12);
		}
	}
	return h;
}
#define DlSym(H,Z) ((void *)GetProcAddress((H),(Z)))
#define DlClose(H) FreeLibrary(H)
#define DL_SLASH '\\'
#define DL_PREFIX "php_"
#define DL_SUFFIX "dll"
#else
#include <dlfcn.h>
typedef void *DlHandle;
static DlHandle DlOpen(const char *zPath,SyBlob *pErr)
{
	DlHandle h = dlopen(zPath,RTLD_LAZY|RTLD_LOCAL);
	if( h == 0 ){
		const char *z = dlerror();
		if( z ){
			SyBlobAppend(pErr,z,(sxu32)SyStrlen(z));
		}
	}
	return h;
}
#define DlSym(H,Z) dlsym((H),(Z))
#define DlClose(H) dlclose(H)
#define DL_SLASH '/'
#define DL_PREFIX ""
#define DL_SUFFIX "so"
#endif
static int PH7_vfs_dl(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	const char *zName;
	int nName;
	SyBlob sDir,sPath1,sPath2,sErr1,sErr2;
	DlHandle h;
	SXUNUSED(nArg);
	zName = ph7_value_to_string(apArg[0],&nName);
	if( !PH7_VmIniGetBool(pVm,"enable_dl",1) ){
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Dynamically loaded extensions aren't enabled");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nName >= 4096 ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Filename exceeds the maximum allowed length of %d characters",4096);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( SyByteFind(zName,(sxu32)nName,'/',0) == SXRET_OK
#ifdef __WINNT__
	 || SyByteFind(zName,(sxu32)nName,'\\',0) == SXRET_OK
#endif
	 ){
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Temporary module name should contain only filename");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	SyBlobInit(&sDir,&pVm->sAllocator);
	PH7_VmIniGetStr(pVm,"extension_dir",&sDir);
	if( SyBlobLength(&sDir) == 0 ){
		/* no extension_dir: php's loader fails without a word */
		SyBlobRelease(&sDir);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	SyBlobInit(&sPath1,&pVm->sAllocator);
	SyBlobInit(&sPath2,&pVm->sAllocator);
	SyBlobInit(&sErr1,&pVm->sAllocator);
	SyBlobInit(&sErr2,&pVm->sAllocator);
	{
		const char *zDir = (const char *)SyBlobData(&sDir);
		sxu32 nDir = SyBlobLength(&sDir);
		int bSlash = zDir[nDir-1] == '/' || zDir[nDir-1] == '\\';
		char cSlash = DL_SLASH;
		SyBlobAppend(&sPath1,zDir,nDir);
		if( !bSlash ){
			SyBlobAppend(&sPath1,&cSlash,1);
		}
		SyBlobAppend(&sPath2,SyBlobData(&sPath1),SyBlobLength(&sPath1));
		SyBlobAppend(&sPath1,zName,(sxu32)nName);
		SyBlobNullAppend(&sPath1);
		SyBlobAppend(&sPath2,DL_PREFIX,(sxu32)SyStrlen(DL_PREFIX));
		SyBlobAppend(&sPath2,zName,(sxu32)nName);
		SyBlobAppend(&sPath2,"." DL_SUFFIX,(sxu32)sizeof("." DL_SUFFIX) - 1);
		SyBlobNullAppend(&sPath2);
	}
	h = DlOpen((const char *)SyBlobData(&sPath1),&sErr1);
	if( h == 0 ){
		h = DlOpen((const char *)SyBlobData(&sPath2),&sErr2);
		if( h == 0 ){
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
				"Unable to load dynamic library '%.*s' (tried: %.*s (%.*s), %.*s (%.*s))",nName,zName,
				(int)SyBlobLength(&sPath1),(const char *)SyBlobData(&sPath1),(int)SyBlobLength(&sErr1),(const char *)SyBlobData(&sErr1),
				(int)SyBlobLength(&sPath2),(const char *)SyBlobData(&sPath2),(int)SyBlobLength(&sErr2),(const char *)SyBlobData(&sErr2));
		}
	}
	if( h != 0 ){
		if( DlSym(h,"get_module") == 0 && DlSym(h,"_get_module") == 0 ){
			if( DlSym(h,"zend_extension_entry") || DlSym(h,"_zend_extension_entry") ){
				ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
					"Invalid library (appears to be a Zend Extension, try loading using zend_extension=%.*s from php.ini)",nName,zName);
			}else{
				ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Invalid library (maybe not a PHP library) '%.*s'",nName,zName);
			}
		}else{
			/* a php module: this engine has no Zend API to start it with */
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Unable to initialize module '%.*s'",nName,zName);
		}
		DlClose(h);
	}
	SyBlobRelease(&sDir);
	SyBlobRelease(&sPath1);
	SyBlobRelease(&sPath2);
	SyBlobRelease(&sErr1);
	SyBlobRelease(&sErr2);
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}
static int PH7_vfs_getmyinode(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	return VfsMainScriptField(pCtx,"ino");
}
static int PH7_vfs_file_owner(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return VfsStatField(pCtx,nArg,apArg,"uid",PH7_STAT_ASK_OWNER);
}
static int PH7_vfs_file_group(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return VfsStatField(pCtx,nArg,apArg,"gid",PH7_STAT_ASK_GROUP);
}
static int PH7_vfs_file_inode(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return VfsStatField(pCtx,nArg,apArg,"ino",PH7_STAT_ASK_INODE);
}
static int PH7_vfs_file_perms(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return VfsStatField(pCtx,nArg,apArg,"mode",PH7_STAT_ASK_PERMS);
}
/*
 * array|string|false getenv(?string $name = null, bool $local_only = false)
 *  Gets the value of an environment variable.
 * Parameters
 *  $name
 *   The variable name -- or NOTHING, which is the documented way to ask for the
 *   WHOLE environment as a name => value array. That form answered FALSE here,
 *   so `foreach (getenv() as $k => $v)` iterated over a bool.
 *  $local_only
 *   Ask only the process's own environment rather than the SAPI's. On the CLI
 *   they are the same environment, so the argument selects the same answer --
 *   but it must still be ACCEPTED, and asking for the whole map with it set
 *   answered false too.
 * Return
 *  The value of the environment variable, or FALSE when it does not exist, or
 *  the whole environment when no name is given.
 */
static int PH7_vfs_getenv(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zEnv;
	ph7_vfs *pVfs;
	int iLen;
	/* Point to the underlying vfs */
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( nArg < 1 || ph7_value_is_null(apArg[0]) ){
		/* The whole environment. xEnviron was APPENDED to ph7_vfs, so an
		 * embedder VFS built against version 2 does not have the field at all --
		 * reading it would run off the end of their struct. */
		if( pVfs == 0 || pVfs->iVersion < 3 || pVfs->xEnviron == 0
		 || pVfs->xEnviron(pCtx) != PH7_OK ){
			ph7_result_bool(pCtx,0);
		}
		return PH7_OK;
	}
	if( pVfs == 0 || pVfs->xGetenv == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the environment variable */
	zEnv = ph7_value_to_string(apArg[0],&iLen);
	/* Set a boolean FALSE as the default return value */
	ph7_result_bool(pCtx,0);
	if( iLen < 1 ){
		/* Empty string */
		return PH7_OK;
	}
	/* Perform the requested operation */
	pVfs->xGetenv(zEnv,pCtx);
	return PH7_OK;
}
/*
 * bool putenv(string $settings)
 *  Set the value of an environment variable.
 * Parameters
 *  $setting
 *   The setting, like "FOO=BAR"
 * Return
 *  TRUE on success or FALSE on failure.
 */
static int PH7_vfs_putenv(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zName,*zValue;
	char *zSettings,*zEnd;
	ph7_vfs *pVfs;
	int iLen,rc;
	if( nArg < 1 ){
		/* Missing argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the setting variable. It is NOT required to already BE a string:
	 * the declared parameter is `string $assignment`, so php coerces an int or a
	 * __toString() object first, where PH7 answered false and did nothing. */
	zSettings = (char *)ph7_value_to_string(apArg[0],&iLen);
	if( iLen < 1 || zSettings[0] == '=' ){
		/* php's whole validity rule: an empty assignment, or one with no name in
		 * front of the '='. Everything else is accepted. */
		return PH7_VmThrowException(pCtx,"ValueError",
			"putenv(): Argument #1 ($assignment) must have a valid syntax");
	}
	/* Parse the setting. php looks for the '=' with strchr(), so an embedded NUL
	 * ENDS the search: putenv("FO\0O=BAR") finds no '=' at all and removes the
	 * variable named "FO" instead of setting one. */
	zEnd = &zSettings[iLen];
	zValue = 0;
	zName = zSettings;
	while( zSettings < zEnd && zSettings[0] != 0 ){
		if( zSettings[0] == '=' ){
			/* Null terminate the name */
			zSettings[0] = 0;
			zValue = &zSettings[1];
			break;
		}
		zSettings++;
	}
	/* A missing '=' is not invalid syntax: `putenv("NAME")` REMOVES the variable,
	 * which is the documented way to unset one, and PH7 read it as a failure and
	 * left the old value in place. An empty VALUE is a value too
	 * (`putenv("NAME=")`), which the old `zValue >= zEnd` test rejected.
	 * php does NOT touch $_ENV here: that array is the SAPI's startup snapshot,
	 * and a putenv() after it changes the process environment alone. PH7 wrote
	 * the pair into $_ENV as well, so a script could read back through $_ENV a
	 * variable php only exposes through getenv(). */
	/* Point to the underlying vfs */
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xSetenv == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		if( zValue ){
			zSettings[0] = '=';
		}
		return PH7_OK;
	}
	/* Perform the requested operation. A NULL value means REMOVE, and php reports
	 * TRUE for that whether or not the variable was there (or nameable) at all --
	 * only a failed SET is false. */
	rc = pVfs->xSetenv(zName,zValue);
	ph7_result_bool(pCtx,zValue == 0 || rc == PH7_OK );
	if( zValue ){
		/* Put back the '=' the name was terminated on. Without one, zSettings
		 * stopped on the terminator or on an embedded NUL, neither of which this
		 * routine wrote. */
		zSettings[0] = '=';
	}
	return PH7_OK;
}
/*
 * bool touch(string $filename[,int64 $time = time()[,int64 $atime]])
 *  Sets access and modification time of file.
 * Note: On windows
 *   If the file does not exists,it will not be created.
 * Parameters
 *  $filename
 *   The name of the file being touched.
 *  $time
 *   The touch time. If time is not supplied, the current system time is used.
 * $atime
 *   If present, the access time of the given filename is set to the value of atime.
 *   Otherwise, it is set to the value passed to the time parameter. If neither are
 *   present, the current system time is used.
 * Return
 *  TRUE on success or FALSE on failure.
*/
/*
 * void clearstatcache(bool $clear_realpath_cache = false, string $filename = '')
 *  Drop php's stat cache -- the half PHL keeps, a userland wrapper's last stat and
 *  lstat (see PH7_VfsStatEpoch). php drops both entries whatever $filename names,
 *  and PHL keeps no realpath cache to clear.
 */
static int PH7_vfs_clearstatcache(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	PH7_VfsStatChanged();
	ph7_result_null(pCtx);
	return PH7_OK;
}
static int PH7_vfs_touch(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_int64 nTime,nAccess;
	const char *zFile;
	ph7_vfs *pVfs;
	int rc;
	if( nArg < 1 || !VfsPathArgUsable(apArg[0]) ){
		/* Missing/Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	{
		int nFile = 0;
		ph7_value_to_string(apArg[0],&nFile);
		if( nFile < 1 ){
			/* php answers an empty name with a bare false, before it looks at the
			 * times or a wrapper: no create to fail, nothing to say. */
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
	}
	/* php's touch() is a stream_metadata(STREAM_META_TOUCH) on a wrapper path, and
	 * its value is an ARRAY: empty when the caller named no time at all, else
	 * [mtime, atime] -- resolved BEFORE php's own now/echo defaults, which belong
	 * to the plain-file path below. */
	{
		ph7_value *pTimes = ph7_context_new_array(pCtx);
		ph7_value sOp,sOne;
		ph7_value *apExtra[2];
		int bDone;
		if( pTimes == 0 ){
			ph7_context_throw_error(pCtx,PH7_CTX_ERR,"PH7 is running out of memory");
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		PH7_MemObjInit(pCtx->pVm,&sOp);
		PH7_MemObjInit(pCtx->pVm,&sOne);
		ph7_value_int(&sOp,PH7_STREAM_META_TOUCH);
		if( nArg > 1 && !ph7_value_is_null(apArg[1]) ){
			ph7_int64 nM = ph7_value_to_int64(apArg[1]);
			ph7_int64 nA = (nArg > 2 && !ph7_value_is_null(apArg[2]))
				? ph7_value_to_int64(apArg[2]) : nM;
			ph7_value_int64(&sOne,nM);
			ph7_array_add_elem(pTimes,0,&sOne);
			ph7_value_int64(&sOne,nA);
			ph7_array_add_elem(pTimes,0,&sOne);
		}
		apExtra[0] = &sOp;
		apExtra[1] = pTimes;
		bDone = VfsUserWrite(pCtx,ph7_value_to_string(apArg[0],0),"stream_metadata",
			0,apExtra,2);
		PH7_MemObjRelease(&sOp);
		PH7_MemObjRelease(&sOne);
		if( bDone ){
			return PH7_OK;
		}
	}
	/*
	 * A BUILT-IN wrapper has no stream_metadata to call, and php's touch() falls
	 * back to opening the url: it answers true for a name the wrapper has -- a
	 * phar entry, a `data:` payload, `php://memory` -- and the open's own
	 * sentence for one it does not. A userland wrapper without the method is NOT
	 * this case: php drops it to the plain-file path below, which reports it as
	 * a file it could not create.
	 */
	{
		const char *zPath = ph7_value_to_string(apArg[0],0);
		const char *zTail = zPath;
		const ph7_io_stream *pStream = zPath
			? PH7_VmGetStreamDevice(pCtx->pVm,&zTail,(int)SyStrlen(zPath)) : 0;
		if( zPath && PH7_StreamWrapperLabel(pCtx->pVm,pStream) != 0 ){
			/* php's fallback opens the url the way `c` does -- so a wrapper that
			 * has the name answers true, one that cannot take a write-mode url
			 * says so, and a `compress.zlib://` name is CREATED before its own
			 * refusal. ext/phar is the one wrapper here with a touch handler of
			 * its own, and php's asks the entry the READING question. */
			int iMode = PH7_PharStreamIs(pStream)
				? PH7_IO_OPEN_RDONLY : PH7_IO_OPEN_WRONLY|PH7_IO_OPEN_CREATE;
			void *pHandle = PH7_StreamOpenHandle(pCtx->pVm,pStream,zTail,
				iMode,FALSE,0,FALSE,0,0);
			if( pHandle ){
				PH7_StreamCloseHandle(pStream,pHandle);
				ph7_result_bool(pCtx,1);
			}else{
				VfsThrowOpenWarning(pCtx,zTail);
				ph7_result_bool(pCtx,0);
			}
			return PH7_OK;
		}
		if( zPath && pStream == 0 ){
			int nScheme = 0;
			if( PH7_VmStreamDeviceIsRemoteHost(zPath,-1,&nScheme) ){
				/* `file://host/x`: the lookup found the plain-file wrapper and it
				 * declined the name, so there is no metadata door to ask. php
				 * refuses a stamp outright and otherwise takes the open fallback
				 * above, whose lookup warns twice. */
				if( nArg > 1 && (!ph7_value_is_null(apArg[1])
				 || (nArg > 2 && !ph7_value_is_null(apArg[2]))) ){
					PH7_VmThrowWarningFmt(pCtx->pVm,
						"%s(): Cannot call %s() for a non-standard stream",
						ph7_function_name(pCtx),ph7_function_name(pCtx));
				}else{
					VfsThrowNoDeviceWarning(pCtx,zPath,0);
				}
				ph7_result_bool(pCtx,0);
				return PH7_OK;
			}
			/* A scheme nothing is registered under: php names it and then goes
			 * on to the plain-files path, which fails on the whole url. */
			VfsThrowUnknownWrapperWarning(pCtx,zPath);
		}
	}
	/* Point to the underlying vfs */
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xTouch == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Resolve php's defaults HERE, so the driver only ever sees real timestamps: a
	 * NEGATIVE stamp is perfectly legal to php (`touch($f, -100)` is 1969), so it
	 * cannot double as the "not given" sentinel the drivers used to read it as. An
	 * omitted/null $mtime is NOW; an omitted/null $atime follows $mtime. $atime also
	 * used to be read from apArg[1] — the mtime — so touch($f, $m, $a) silently
	 * stamped the modification time onto both. */
	zFile = ph7_value_to_string(apArg[0],0);
	if( nArg > 2 && !ph7_value_is_null(apArg[2]) && nArg > 1 && ph7_value_is_null(apArg[1]) ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"touch(): Argument #2 ($mtime) cannot be null when argument #3 ($atime) "
			"is an integer");
	}
	if( nArg > 1 && !ph7_value_is_null(apArg[1]) ){
		nTime = ph7_value_to_int64(apArg[1]);
	}else{
		time_t tNow;
		time(&tNow);
		nTime = (ph7_int64)tNow;
	}
	nAccess = nTime;
	if( nArg > 2 && !ph7_value_is_null(apArg[2]) ){
		nAccess = ph7_value_to_int64(apArg[2]);
	}
	if( VfsFileUrlMetadata(pCtx,zFile,PH7_STREAM_META_TOUCH,0,nTime,nAccess,
		VfsTouchFlags(nArg,apArg)) ){
		return PH7_OK;
	}
	if( PH7_VfsBasedirRefused(pCtx,zFile) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	errno = 0;
	if( pVfs->iVersion >= 4 && pVfs->xTouchEx ){
		/* php's order, and its two sentences: a file it could not CREATE, and
		 * one that exists but would not take the stamp. */
		rc = pVfs->xTouchEx(zFile,nTime,nAccess,VfsTouchFlags(nArg,apArg));
		if( rc == -1 ){
			PH7_VmThrowWarningFmt(pCtx->pVm,"%s(): Unable to create file %s because %s",
				ph7_function_name(pCtx),zFile ? zFile : "",VfsStrerror(errno));
		}else if( rc != PH7_OK ){
			PH7_VmThrowWarningFmt(pCtx->pVm,"%s(): Utime failed: %s",
				ph7_function_name(pCtx),VfsStrerror(errno));
		}
		ph7_result_bool(pCtx,rc == PH7_OK);
		return PH7_OK;
	}
	rc = pVfs->xTouch(zFile,nTime,nAccess);
	if( rc != PH7_OK ){
		/* php's own sentence for this one, which names both the path and the
		 * reason and reads like neither of the family's other two. */
		PH7_VmThrowWarningFmt(pCtx->pVm,"%s(): Unable to create file %s because %s",
			ph7_function_name(pCtx),zFile ? zFile : "",VfsStrerror(errno));
	}
	/* IO result */
	ph7_result_bool(pCtx,rc == PH7_OK);
	return PH7_OK;
}
/*
 * Path processing functions that do not need access to the VFS layer
 * Status:
 *    Stable.
 */
#ifndef PH7_DISABLE_BUILTIN_FUNC
/*
 * string dirname(string $path)

 *  Returns parent directory's path.
 * Parameters
 * $path
 *  Target path.
 *  On Windows, both slash (/) and backslash (\) are used as directory separator character.
 *  In other environments, it is the forward slash (/).
 * Return
 *  The path of the parent directory. If there are no slashes in path, a dot ('.')
 *  is returned, indicating the current directory.
 */
static int PH7_builtin_dirname(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPath,*zDir;
	int iLen,iDirlen;
	if( nArg < 1 || !VfsPathArgUsable(apArg[0]) ){
		/* Missing/Invalid arguments,return the empty string */
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	/* Point to the target path */
	zPath = ph7_value_to_string(apArg[0],&iLen);
	if( iLen < 1 ){
		/* php answers "" for the empty path, not "." */
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	/* $levels (php 7.0) was ACCEPTED AND IGNORED, so dirname($p, 3) silently answered
	 * the one-level parent — the caller's own answer, one or more levels too deep. Each
	 * level re-runs php_dirname on the previous result and stops as soon as the answer
	 * stops moving (the filesystem root, or "." for a relative path), which is what php
	 * does; php also rejects a level below 1 outright. */
	zDir = zPath;
	iDirlen = iLen;
	if( nArg > 1 ){
		ph7_int64 nLevels = ph7_value_to_int64(apArg[1]);
		ph7_int64 i;
		if( nLevels < 1 ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"dirname(): Argument #2 ($levels) must be greater than or equal to 1");
		}
		for( i = 0 ; i < nLevels ; ++i ){
			int iPrevLen = iDirlen;
			const char *zPrev = zDir;
			zDir = PH7_ExtractDirName(zPrev,iPrevLen,&iDirlen);
			if( iDirlen == iPrevLen && SyMemcmp(zDir,zPrev,(sxu32)iDirlen) == 0 ){
				break; /* fixed point: "/" and "." are their own parents */
			}
		}
	}else{
		zDir = PH7_ExtractDirName(zPath,iLen,&iDirlen);
	}
	/* Return directory name */
	ph7_result_string(pCtx,zDir,iDirlen);
	return PH7_OK;
}
/*
 * string basename(string $path[, string $suffix ])
 *  Returns trailing name component of path.
 * Parameters
 * $path
 *  Target path.
 *  On Windows, both slash (/) and backslash (\) are used as directory separator character.
 *  In other environments, it is the forward slash (/).
 * $suffix
 *  If the name component ends in suffix this will also be cut off.
 * Return
 *  The base name of the given path.
 */
static int PH7_builtin_basename(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPath,*zBase;
	int iLen,nBase;
	if( nArg < 1 || !VfsPathArgUsable(apArg[0]) ){
		/* Missing/Invalid argument,return the empty string */
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	/* Point to the target path */
	zPath = ph7_value_to_string(apArg[0],&iLen);
	/* php_basename, shared with pathinfo(): the hand-rolled walk this used to carry
	 * kept a leading separator on a single-component path (basename("/a") answered
	 * "/a", basename("/.") answered "/.") because it stopped one byte short. */
	zBase = PH7_ExtractBaseName(zPath,iLen,&nBase);
	if( nArg > 1 && VfsPathArgUsable(apArg[1]) ){
		const char *zSuffix;
		int nSuffix;
		/* Strip suffix — php leaves the basename alone when it IS the suffix */
		zSuffix = ph7_value_to_string(apArg[1],&nSuffix);
		if( nSuffix > 0 && nSuffix < nBase
		 && SyMemcmp(&zBase[nBase - nSuffix],zSuffix,nSuffix) == 0 ){
			nBase -= nSuffix;
		}
	}
	/* Store the basename */
	ph7_result_string(pCtx,zBase,nBase);
	return PH7_OK;
}
/*
 * value pathinfo(string $path [,int $options = PATHINFO_DIRNAME | PATHINFO_BASENAME | PATHINFO_EXTENSION | PATHINFO_FILENAME ])
 *  Returns information about a file path.
 * Parameter
 *  $path
 *   The path to be parsed.
 *  $options
 *    If present, specifies a specific element to be returned; one of
 *      PATHINFO_DIRNAME, PATHINFO_BASENAME, PATHINFO_EXTENSION or PATHINFO_FILENAME.
 * Return
 *  If the options parameter is not passed, an associative array containing the following
 *  elements is returned: dirname, basename, extension (if any), and filename.
 *  If options is present, returns a string containing the requested element.
 */
typedef struct path_info path_info;
struct path_info
{
	SyString sDir; /* Directory [i.e: /var/www] */
	SyString sBasename; /* Basename [i.e httpd.conf] */
	SyString sExtension; /* File extension [i.e xml,pdf..] */
	SyString sFilename;  /* Filename */
	int iPresent;        /* Which components php would EMIT (PH7_PATHINFO_* bits) */
};
/*
 * Extract path fields exactly as php's pathinfo() assembles them.
 *
 * Two things this has to get right beyond the values themselves:
 *
 *  - php looks for the LAST dot ANYWHERE in the basename, a leading one included,
 *    so `.bashrc` has extension "bashrc" and filename "" (PH7 stopped the scan
 *    before the first byte, so it reported no extension and filename ".bashrc").
 *  - EMPTY is not the same as ABSENT. php always emits basename and filename when
 *    they are asked for, emits extension whenever a dot exists (even for `x.`,
 *    whose extension is ""), and emits dirname only when it is non-empty. The
 *    scalar form answers with the first EMITTED component, so conflating the two
 *    makes `pathinfo("x.", PATHINFO_EXTENSION|PATHINFO_FILENAME)` fall through to
 *    the filename ("x") where php answers "" — iPresent keeps them apart.
 *
 * dirname and basename come from the shared php_dirname/php_basename helpers
 * rather than a third hand-rolled walk, so the trailing-separator and
 * relative-path rules ("file.txt" -> ".", "/var/www/" -> "/var" + "www") cannot
 * drift between the two builtins and this one.
 */
static sxi32 ExtractPathInfo(const char *zPath,int nByte,path_info *pOut)
{
	const char *zBase,*zDir,*zDot;
	int nBase,nDir,i;
	/* Zero the structure */
	SyZero(pOut,sizeof(path_info));
	zDir = PH7_ExtractDirName(zPath,nByte,&nDir);
	if( nDir > 0 ){
		SyStringInitFromBuf(&pOut->sDir,zDir,nDir);
		pOut->iPresent |= PH7_PATHINFO_DIRNAME;
	}
	zBase = PH7_ExtractBaseName(zPath,nByte,&nBase);
	SyStringInitFromBuf(&pOut->sBasename,zBase,nBase);
	pOut->iPresent |= PH7_PATHINFO_BASENAME|PH7_PATHINFO_FILENAME;
	/* Last dot anywhere in the basename splits filename from extension */
	zDot = 0;
	for( i = nBase ; i > 0 ; --i ){
		if( zBase[i - 1] == '.' ){
			zDot = &zBase[i - 1];
			break;
		}
	}
	if( zDot ){
		SyStringInitFromBuf(&pOut->sExtension,zDot + 1,(int)(&zBase[nBase] - (zDot + 1)));
		pOut->iPresent |= PH7_PATHINFO_EXTENSION;
		SyStringInitFromBuf(&pOut->sFilename,zBase,(int)(zDot - zBase));
	}else{
		SyStringInitFromBuf(&pOut->sFilename,zBase,nBase);
	}
	return SXRET_OK;
}
/*
 * value pathinfo(string $path [,int $options = PATHINFO_DIRNAME | PATHINFO_BASENAME | PATHINFO_EXTENSION | PATHINFO_FILENAME ])
 *  See block comment above.
 */
static int PH7_builtin_pathinfo(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPath;
	path_info sInfo;
	int iLen;
	if( nArg < 1 || !VfsPathArgUsable(apArg[0]) ){
		/* Missing/Invalid argument,return the empty string */
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	/* Point to the target path. The EMPTY path is not a special case: php still
	 * answers with the array `["basename" => "", "filename" => ""]` (and "" for a
	 * scalar request), where PH7 short-circuited to "" and returned the wrong TYPE. */
	zPath = ph7_value_to_string(apArg[0],&iLen);
	/* Extract path info */
	ExtractPathInfo(zPath,iLen,&sInfo);
	/* Read the mask at 64-bit width: ph7_value_to_int() truncates to `int`, so a
	 * flags value congruent to PATHINFO_ALL mod 2^32 (4294967311, -4294967281 …)
	 * would take the ARRAY branch and answer with the wrong TYPE. */
	if( nArg > 1 && ph7_value_is_int(apArg[1])
	 && ph7_value_to_int64(apArg[1]) != (ph7_int64)PH7_PATHINFO_ALL ){
		/* $flags is a BITMASK, not an enum: php assembles the requested components in
		 * the fixed order below and, for anything other than PATHINFO_ALL, hands back
		 * the FIRST one it EMITTED (zend_hash_get_current_data on the fresh array).
		 * So `PATHINFO_DIRNAME|PATHINFO_BASENAME` answers the dirname, and an unknown
		 * bit that happens to carry a known one along (99 = 1|2|32|64) answers as if
		 * only the known ones were passed. PH7 numbered the components 1/2/3/4 and
		 * switched on the whole value, so it read a two-flag mask as a different single
		 * component and answered "" for everything else. Emission is iPresent, NOT
		 * "non-empty": an emitted-but-empty component ends the search with "". */
		ph7_int64 nComp = ph7_value_to_int64(apArg[1]);
		static const int aBit[4] = {
			PH7_PATHINFO_DIRNAME,PH7_PATHINFO_BASENAME,
			PH7_PATHINFO_EXTENSION,PH7_PATHINFO_FILENAME
		};
		SyString *apComp[4];
		int i;
		apComp[0] = &sInfo.sDir;
		apComp[1] = &sInfo.sBasename;
		apComp[2] = &sInfo.sExtension;
		apComp[3] = &sInfo.sFilename;
		/* Expand the empty string unless a requested component is emitted */
		ph7_result_string(pCtx,"",0);
		for( i = 0 ; i < 4 ; ++i ){
			if( (nComp & aBit[i]) == aBit[i] && (sInfo.iPresent & aBit[i]) ){
				ph7_result_string(pCtx,apComp[i]->zString,(int)apComp[i]->nByte);
				break;
			}
		}
	}else{
		/* Return an associative array */
		ph7_value *pArray,*pValue;
		pArray = ph7_context_new_array(pCtx);
		pValue = ph7_context_new_scalar(pCtx);
		if( pArray == 0 || pValue == 0 ){
			/* Out of mem,return NULL */
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		/* Emitted-but-EMPTY components are in the array too (php keys `basename` and
		 * `filename` for "/" with ""), so this walks iPresent, not the lengths. */
		{
		static const char *azKey[4] = {"dirname","basename","extension","filename"};
		static const int aBit[4] = {
			PH7_PATHINFO_DIRNAME,PH7_PATHINFO_BASENAME,
			PH7_PATHINFO_EXTENSION,PH7_PATHINFO_FILENAME
		};
		SyString *apComp[4];
		int i;
		apComp[0] = &sInfo.sDir;
		apComp[1] = &sInfo.sBasename;
		apComp[2] = &sInfo.sExtension;
		apComp[3] = &sInfo.sFilename;
		for( i = 0 ; i < 4 ; ++i ){
			if( (sInfo.iPresent & aBit[i]) == 0 ){
				continue;
			}
			ph7_value_reset_string_cursor(pValue);
			ph7_value_string(pValue,apComp[i]->zString,(int)apComp[i]->nByte);
			ph7_array_add_strkey_elem(pArray,azKey[i],pValue); /* Will make it's own copy */
		}
		}
		/* Return the created array */
		ph7_result_value(pCtx,pArray);
		/* Don't worry about freeing memory, everything will be released
		 * automatically as soon we return from this foreign function.
		 */
	}
	return PH7_OK;
}
/* SPDX-SnippetBegin */
/* SPDX-SnippetCopyrightText: D. Richard Hipp and the SQLite authors <https://sqlite.org/> */
/* SPDX-License-Identifier: blessing */
/*
 * Globbing implementation extracted from the sqlite3 source tree.

 * Original author: D. Richard Hipp (http://www.sqlite.org)
 * Status: Public Domain
 */
typedef unsigned char u8;
/* An array to map all upper-case characters into their corresponding
** lower-case character.
**
** SQLite only considers US-ASCII (or EBCDIC) characters.  We do not
** handle case conversions for the UTF character set since the tables
** involved are nearly as big or bigger than SQLite itself.
*/
static const unsigned char sqlite3UpperToLower[] = {
      0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15, 16, 17,
     18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35,
     36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53,
     54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 97, 98, 99,100,101,102,103,
    104,105,106,107,108,109,110,111,112,113,114,115,116,117,118,119,120,121,
    122, 91, 92, 93, 94, 95, 96, 97, 98, 99,100,101,102,103,104,105,106,107,
    108,109,110,111,112,113,114,115,116,117,118,119,120,121,122,123,124,125,
    126,127,128,129,130,131,132,133,134,135,136,137,138,139,140,141,142,143,
    144,145,146,147,148,149,150,151,152,153,154,155,156,157,158,159,160,161,
    162,163,164,165,166,167,168,169,170,171,172,173,174,175,176,177,178,179,
    180,181,182,183,184,185,186,187,188,189,190,191,192,193,194,195,196,197,
    198,199,200,201,202,203,204,205,206,207,208,209,210,211,212,213,214,215,
    216,217,218,219,220,221,222,223,224,225,226,227,228,229,230,231,232,233,
    234,235,236,237,238,239,240,241,242,243,244,245,246,247,248,249,250,251,
    252,253,254,255
};
#define GlogUpperToLower(A)     if( A<0x80 ){ A = sqlite3UpperToLower[A]; }
/*
** Assuming zIn points to the first byte of a UTF-8 character,
** advance zIn to point to the first byte of the next UTF-8 character.
*/
#define SQLITE_SKIP_UTF8(zIn) {                        \
  if( (*(zIn++))>=0xc0 ){                              \
    while( (*zIn & 0xc0)==0x80 ){ zIn++; }             \
  }                                                    \
}
/*
** Compare two UTF-8 strings for equality where the first string can
** potentially be a "glob" expression.  Return true (1) if they
** are the same and false (0) if they are different.
**
** Globbing rules:
**
**      '*'       Matches any sequence of zero or more characters.
**
**      '?'       Matches exactly one character.
**
**     [...]      Matches one character from the enclosed list of
**                characters.
**
**     [^...]     Matches one character not in the enclosed list.
**
** With the [...] and [^...] matching, a ']' character can be included
** in the list by making it the first character after '[' or '^'.  A
** range of characters can be specified using '-'.  Example:
** "[a-z]" matches any single lower-case letter.  To match a '-', make
** it the last character in the list.
**
** This routine is usually quick, but can be N**2 in the worst case.
**
** Hints: to match '*' or '?', put them in "[]".  Like this:
**
**         abc[*]xyz        Matches "abc*xyz" only
*/
/*
 * One POSIX character class of a `[...]` set, as glibc's matcher answers it.
 * The classes are ASCII-only in the C locale php runs its fnmatch()/glob() in,
 * so a code point past 127 belongs to none of them.
 */
static int PatternPosixClass(const unsigned char *zName,int nName,int c)
{
	static const struct { const char *zName; int nName; } aClass[] = {
		{ "alnum", 5 }, { "alpha", 5 }, { "blank", 5 }, { "cntrl", 5 },
		{ "digit", 5 }, { "graph", 5 }, { "lower", 5 }, { "print", 5 },
		{ "punct", 5 }, { "space", 5 }, { "upper", 5 }, { "xdigit", 6 },
	};
	int i,iWhich = -1;
	for( i = 0 ; i < (int)(sizeof(aClass)/sizeof(aClass[0])) ; ++i ){
		if( aClass[i].nName == nName
		 && SyMemcmp(aClass[i].zName,(const char *)zName,(sxu32)nName) == 0 ){
			iWhich = i;
			break;
		}
	}
	if( iWhich < 0 || c < 0 || c > 127 ){
		/* An unknown class name matches nothing, which is what a matcher that
		 * cannot name the set can honestly say. */
		return 0;
	}
	switch( iWhich ){
		case 0: return SyisAlphaNum(c);
		case 1: return SyisAlpha(c);
		case 2: return c == ' ' || c == '\t';
		case 3: return c < 0x20 || c == 0x7F;
		case 4: return SyisDigit(c);
		case 5: return c > 0x20 && c < 0x7F;
		case 6: return SyisLower(c);
		case 7: return c >= 0x20 && c < 0x7F;
		case 8: return c > 0x20 && c < 0x7F && !SyisAlphaNum(c);
		case 9: return SyisSpace(c);
		case 10: return SyisUpper(c);
		default: return SyisHex(c);
	}
}
static int patternCompare(
  const u8 *zPattern,              /* The glob pattern */
  const u8 *zString,               /* The string to compare against the glob */
  const int esc,                    /* The escape character */
  int noCase,
  int bCaret                        /* `[^...]` inverts (fnmatch) or is a literal `^` (glob) */
){
  int c, c2, cLow;
  int invert;
  int seen;
  u8 matchOne = '?';
  u8 matchAll = '*';
  u8 matchSet = '[';
  int prevEscape = 0;     /* True if the previous character was 'escape' */

  if( !zPattern || !zString ) return 0;
  while( (c = PH7_Utf8Read(zPattern,0,&zPattern))!=0 ){
    if( !prevEscape && c==matchAll ){
      while( (c=PH7_Utf8Read(zPattern,0,&zPattern)) == matchAll
               || c == matchOne ){
        if( c==matchOne && PH7_Utf8Read(zString, 0, &zString)==0 ){
          return 0;
        }
      }
      if( c==0 ){
        return 1;
      }else if( c==esc ){
        c = PH7_Utf8Read(zPattern, 0, &zPattern);
        if( c==0 ){
          return 0;
        }
      }else if( c==matchSet ){
        /* A `[...]` set right after a `*`: try it at every remaining position.
         * The two asserts SQLite has here became guards, and one of them --
         * "'[' is a single-byte character" -- is ALWAYS true, so this branch
         * returned 0 for every pattern of the shape `*[...]`. `*[ab]`,
         * `a*[0-9]` and `*[[:digit:]]` matched NOTHING, in fnmatch(), in
         * glob() and in strglob() alike. */
        while( *zString && patternCompare(&zPattern[-1],zString,esc,noCase,bCaret)==0 ){
          SQLITE_SKIP_UTF8(zString);
        }
        return *zString!=0;
      }
      while( (c2 = PH7_Utf8Read(zString,0,&zString))!=0 ){
        if( noCase ){
          GlogUpperToLower(c2);
          GlogUpperToLower(c);
          while( c2 != 0 && c2 != c ){
            c2 = PH7_Utf8Read(zString, 0, &zString);
            GlogUpperToLower(c2);
          }
        }else{
          while( c2 != 0 && c2 != c ){
            c2 = PH7_Utf8Read(zString, 0, &zString);
          }
        }
        if( c2==0 ) return 0;
		if( patternCompare(zPattern,zString,esc,noCase,bCaret) ) return 1;
      }
      return 0;
    }else if( !prevEscape && c==matchOne ){
      if( PH7_Utf8Read(zString, 0, &zString)==0 ){
        return 0;
      }
    }else if( c==matchSet ){
      int prior_c = 0;
      /* SQLite asserts here that its GLOB has no escape character; the guard
       * that replaced the assert reads the condition BACKWARDS, so a set
       * matched nothing whenever escaping was turned off -- every `[...]` in
       * an `fnmatch($p,$s,FNM_NOESCAPE)` call answered false. */
      seen = 0;
      invert = 0;
      c = PH7_Utf8Read(zString, 0, &zString);
      if( c==0 ) return 0;
      /* A case-INSENSITIVE match folds inside the set too: this branch ignored
       * noCase entirely, so `fnmatch('[a-c]','B',FNM_CASEFOLD)` was false and
       * its negation `[!a-c]` was true -- both the opposite of php's. The
       * folded subject is what MEMBERS and RANGES are compared against; a
       * character CLASS is not folded at all (glibc tests `[[:upper:]]`
       * against the character as written, FNM_CASEFOLD or not). */
      cLow = c;
      if( noCase ){
        GlogUpperToLower(cLow);
      }
      c2 = PH7_Utf8Read(zPattern, 0, &zPattern);
      /* POSIX spells the negation `!` and glibc accepts `^` as well; php's
       * fnmatch()/glob() are glibc's, so BOTH invert. Only `^` did here, which
       * made `[!a]` a set holding `!` and `a` -- the exact INVERSE answer for
       * the spelling a shell uses. */
      if( c2=='!' || (bCaret && c2=='^') ){
        invert = 1;
        c2 = PH7_Utf8Read(zPattern, 0, &zPattern);
      }
      if( c2==']' ){
        if( c==']' ) seen = 1;
        c2 = PH7_Utf8Read(zPattern, 0, &zPattern);
      }
      while( c2 && c2!=']' ){
        int cFold = c2;
        if( noCase ){
          GlogUpperToLower(cFold);
        }
        if( c2=='[' && zPattern[0]==':' ){
          /* A POSIX character CLASS, `[:alpha:]`, which glibc's matcher knows
           * and this one did not -- the whole `[[:digit:]]` bracket read as the
           * literal set `[:digt` and matched the wrong characters in silence. */
          const unsigned char *zName = &zPattern[1];
          const unsigned char *zEnd = zName;
          while( zEnd[0] != 0 && !(zEnd[0]==':' && zEnd[1]==']') ){
            zEnd++;
          }
          if( zEnd[0] != 0 ){
            if( PatternPosixClass(zName,(int)(zEnd - zName),c) ){
              seen = 1;
            }
            zPattern = zEnd + 2;
            prior_c = 0;
            c2 = PH7_Utf8Read(zPattern, 0, &zPattern);
            continue;
          }
        }
        if( c2=='-' && zPattern[0]!=']' && zPattern[0]!=0 && prior_c>0 ){
          c2 = PH7_Utf8Read(zPattern, 0, &zPattern);
          cFold = c2;
          if( noCase ){
            GlogUpperToLower(cFold);
          }
          if( cLow>=prior_c && cLow<=cFold ) seen = 1;
          prior_c = 0;
        }else{
          if( cLow==cFold ){
            seen = 1;
          }
          prior_c = cFold;
        }
        c2 = PH7_Utf8Read(zPattern, 0, &zPattern);
      }
      if( c2==0 || (seen ^ invert)==0 ){
        return 0;
      }
    }else if( esc==c && !prevEscape ){
      prevEscape = 1;
    }else{
      c2 = PH7_Utf8Read(zString, 0, &zString);
      if( noCase ){
        GlogUpperToLower(c);
        GlogUpperToLower(c2);
      }
      if( c!=c2 ){
        return 0;
      }
      prevEscape = 0;
    }
  }
  return *zString==0;
}
/* SPDX-SnippetEnd */
/*
 * Wrapper around patternCompare() defined above.
 * See block comment above for more information.
 */
static int Glob(const unsigned char *zPattern,const unsigned char *zString,int iEsc,
	int CaseCompare,int bCaret)
{
	int rc;
	if( iEsc < 0 ){
		iEsc = '\\';
	}
	rc = patternCompare(zPattern,zString,iEsc,CaseCompare,bCaret);
	return rc;
}
/*
 * fnmatch()'s two flags that are about WHERE a wildcard may match, which glibc
 * spells as: under FNM_PATHNAME a `/` in the string is matched only by a `/` in
 * the pattern (no `*`, `?` or bracket crosses one), and under FNM_PERIOD a
 * LEADING `.` -- the first character, or with FNM_PATHNAME the first after any
 * `/` -- is matched only by a literal one: a pattern that meets it with `*`, `?`
 * or `[` fails right there. A slash-bound match is the same thing as matching
 * segment against segment, so that is how it is done here, over the one matcher.
 */
/* The flag values the own matcher reads. They are php's on the platform it
 * serves: Windows php has its own BSD fnmatch (win32/fnmatch.h), where
 * NOESCAPE is 1 and PATHNAME 2 -- the other way round from glibc's -- and the
 * FNM_* constants (constant.c) answer the same pair. */
#ifdef __WINNT__
#define PHL_FNM_NOESCAPE 1
#define PHL_FNM_PATHNAME 2
#else
#define PHL_FNM_PATHNAME 1
#define PHL_FNM_NOESCAPE 2
#endif
#define PHL_FNM_PERIOD   4
#define PHL_FNM_CASEFOLD 16
static int FnmLeadingWild(const char *zPat,int iEsc)
{
	(void)iEsc;
	return zPat[0] == '*' || zPat[0] == '?' || zPat[0] == '[';
}
static int FnmatchFlags(SyMemBackend *pAlloc,const char *zPattern,const char *zString,int iEsc,int noCase,int iFlags)
{
	const int bPath = (iFlags & PHL_FNM_PATHNAME) != 0;
	const int bPeriod = (iFlags & PHL_FNM_PERIOD) != 0;
	SyBlob sPat,sStr;
	const char *zP,*zS;
	int rc = 1;
	if( !bPath ){
		if( bPeriod && zString[0] == '.' && FnmLeadingWild(zPattern,iEsc) ){
			return 0;
		}
		return Glob((const unsigned char *)zPattern,(const unsigned char *)zString,iEsc,noCase,TRUE);
	}
	SyBlobInit(&sPat,pAlloc);
	SyBlobInit(&sStr,pAlloc);
	zP = zPattern;
	zS = zString;
	for(;;){
		/* One segment of each: the pattern's ends at a slash the escape does not
		 * take, the string's at any slash. */
		SyBlobReset(&sPat);
		SyBlobReset(&sStr);
		while( *zP && *zP != '/' ){
			if( iEsc && *zP == iEsc && zP[1] ){
				SyBlobAppend(&sPat,zP,2);
				zP += 2;
				continue;
			}
			SyBlobAppend(&sPat,zP,1);
			zP++;
		}
		while( *zS && *zS != '/' ){
			SyBlobAppend(&sStr,zS,1);
			zS++;
		}
		SyBlobNullAppend(&sPat);
		SyBlobNullAppend(&sStr);
		if( bPeriod && ((const char *)SyBlobData(&sStr))[0] == '.'
		 && FnmLeadingWild((const char *)SyBlobData(&sPat),iEsc) ){
			rc = 0;
			break;
		}
		if( !Glob((const unsigned char *)SyBlobData(&sPat),(const unsigned char *)SyBlobData(&sStr),
				iEsc,noCase,TRUE) ){
			rc = 0;
			break;
		}
		if( (*zP == '/') != (*zS == '/') ){
			/* One has another segment and the other does not. */
			rc = 0;
			break;
		}
		if( *zP == 0 ){
			break;
		}
		zP++;
		zS++;
	}
	SyBlobRelease(&sPat);
	SyBlobRelease(&sStr);
	return rc;
}
#ifdef __WINNT__
/*
 * php's Windows build matches with its own BSD fnmatch, whose rules -- derived
 * here from php.exe's answers, not copied -- are not glibc's:
 *  - no `[:class:]` names, and a `]` straight after `[` (or `[!`, `[^`) closes
 *    an EMPTY set rather than standing for itself; an unterminated `[` never
 *    matches;
 *  - a `\` at the end of the pattern is a literal backslash;
 *  - FNM_PERIOD guards a leading `.` against `*` and `?` but not against `[`;
 *  - FNM_PATHNAME keeps `*`, `?` and `[` off a `/`, and a `*` that ends the
 *    pattern then refuses a string with one left in it;
 *  - FNM_CASEFOLD folds ASCII letters only.
 */
static int PhlWinFnmFold(int c,int iFlags)
{
	return (iFlags & PHL_FNM_CASEFOLD) && c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c;
}
static int PhlWinFnmLeadingDot(const char *z,const char *zStart,int iFlags)
{
	return z[0] == '.' && (iFlags & PHL_FNM_PERIOD)
		&& (z == zStart || ((iFlags & PHL_FNM_PATHNAME) && z[-1] == '/'));
}
/* One bracket set against c: the pattern past its `]`, or 0 when it does not
 * match (or never closes). */
static const char * PhlWinFnmSet(const char *zP,int c,int iFlags)
{
	int bNeg = 0,bOk = 0,cLo,cHi;
	if( zP[0] == '!' || zP[0] == '^' ){
		bNeg = 1;
		zP++;
	}
	c = PhlWinFnmFold(c,iFlags);
	while( (cLo = (unsigned char)*zP++) != ']' ){
		if( cLo == '\\' && !(iFlags & PHL_FNM_NOESCAPE) ){
			cLo = (unsigned char)*zP++;
		}
		if( cLo == 0 ){
			return 0;
		}
		cLo = PhlWinFnmFold(cLo,iFlags);
		if( zP[0] == '-' && (cHi = (unsigned char)zP[1]) != 0 && cHi != ']' ){
			zP += 2;
			if( cHi == '\\' && !(iFlags & PHL_FNM_NOESCAPE) ){
				cHi = (unsigned char)*zP++;
			}
			if( cHi == 0 ){
				return 0;
			}
			cHi = PhlWinFnmFold(cHi,iFlags);
			if( cLo <= c && c <= cHi ){
				bOk = 1;
			}
		}else if( cLo == c ){
			bOk = 1;
		}
	}
	return bOk == bNeg ? 0 : zP;
}
static int PhlWinFnmatch(const char *zP,const char *z,const char *zStart,int iFlags,int iDepth)
{
	int c;
	if( iDepth > 10000 ){
		return 0;
	}
	for(;;){
		c = (unsigned char)*zP++;
		switch( c ){
		case 0:
			return z[0] == 0;
		case '?':
			if( z[0] == 0 || (z[0] == '/' && (iFlags & PHL_FNM_PATHNAME))
			 || PhlWinFnmLeadingDot(z,zStart,iFlags) ){
				return 0;
			}
			z++;
			break;
		case '*':
			while( zP[0] == '*' ){
				zP++;
			}
			if( PhlWinFnmLeadingDot(z,zStart,iFlags) ){
				return 0;
			}
			if( zP[0] == 0 ){
				return (iFlags & PHL_FNM_PATHNAME) ? strchr(z,'/') == 0 : 1;
			}
			if( zP[0] == '/' && (iFlags & PHL_FNM_PATHNAME) ){
				z = strchr(z,'/');
				if( z == 0 ){
					return 0;
				}
				break;
			}
			for( ; z[0] ; z++ ){
				if( PhlWinFnmatch(zP,z,zStart,iFlags & ~PHL_FNM_PERIOD,iDepth + 1) ){
					return 1;
				}
				if( z[0] == '/' && (iFlags & PHL_FNM_PATHNAME) ){
					break;
				}
			}
			return 0;
		case '[':
			if( z[0] == 0 || (z[0] == '/' && (iFlags & PHL_FNM_PATHNAME)) ){
				return 0;
			}
			zP = PhlWinFnmSet(zP,(unsigned char)z[0],iFlags);
			if( zP == 0 ){
				return 0;
			}
			z++;
			break;
		case '\\':
			if( !(iFlags & PHL_FNM_NOESCAPE) ){
				c = (unsigned char)*zP++;
				if( c == 0 ){
					c = '\\';   /* a trailing escape is the backslash itself */
					zP--;
				}
			}
			/* FALLTHRU */
		default:
			if( PhlWinFnmFold(c,iFlags) != PhlWinFnmFold((unsigned char)z[0],iFlags) ){
				return 0;
			}
			z++;
			break;
		}
	}
}
#endif
/*
 * bool fnmatch(string $pattern,string $string[,int $flags = 0 ])
 *  Match filename against a pattern.
 * Parameters
 *  $pattern
 *   The shell wildcard pattern.
 * $string
 *  The tested string.
 * $flags
 *   A list of possible flags:
 *    FNM_NOESCAPE 	Disable backslash escaping.
 *    FNM_PATHNAME 	Slash in string only matches slash in the given pattern.
 *    FNM_PERIOD 	Leading period in string must be exactly matched by period in the given pattern.
 *    FNM_CASEFOLD 	Caseless match.
 * Return
 *  TRUE if there is a match, FALSE otherwise.
 */
static int PH7_builtin_fnmatch(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zString,*zPattern;
	int nPattern = 0, nString = 0;
	int iEsc = '\\';
	int noCase = 0;
	int iFlags = 0;
	int rc;
	if( nArg < 2 || !VfsPathArgUsable(apArg[0]) || !VfsPathArgUsable(apArg[1]) ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the pattern and the string */
	zPattern  = ph7_value_to_string(apArg[0],&nPattern);
	zString = ph7_value_to_string(apArg[1],&nString);
#if defined(__UNIXES__) && defined(PATH_MAX)
	/* php's body off Windows: refuse what does not fit a path, the filename
	 * first, then ask the C library's fnmatch() with the flags exactly as given.
	 * Its answers are glibc's in the process's LC_CTYPE -- a `?` that takes a
	 * whole UTF-8 character, a trailing escape that matches nothing, an
	 * unterminated `[` read as a literal, FNM_LEADING_DIR and FNM_EXTMATCH --
	 * which the engine's own matcher below only approximates. */
	SXUNUSED(iEsc);
	SXUNUSED(noCase);
	if( nString >= (int)PATH_MAX ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"Filename exceeds the maximum allowed length of %d characters",(int)PATH_MAX);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nPattern >= (int)PATH_MAX ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"Pattern exceeds the maximum allowed length of %d characters",(int)PATH_MAX);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nArg > 2 ){
		iFlags = ph7_value_to_int(apArg[2]);
	}
	ph7_result_bool(pCtx,fnmatch(zPattern,zString,iFlags) == 0);
	return PH7_OK;
#endif
#ifdef __WINNT__
	/* php's body on Windows: the same two refusals at its MAXPATHLEN (2048
	 * there), then its own BSD matcher with the flags as given */
	SXUNUSED(iEsc);
	SXUNUSED(noCase);
	if( nString >= 2048 ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"Filename exceeds the maximum allowed length of %d characters",2048);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nPattern >= 2048 ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"Pattern exceeds the maximum allowed length of %d characters",2048);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nArg > 2 ){
		iFlags = ph7_value_to_int(apArg[2]);
	}
	ph7_result_bool(pCtx,PhlWinFnmatch(zPattern,zString,zString,iFlags,0));
	return PH7_OK;
#endif
	/* Extract the flags if avaialble */
	if( nArg > 2 && ph7_value_is_int(apArg[2]) ){
		iFlags = ph7_value_to_int(apArg[2]);
		if( iFlags & PHL_FNM_NOESCAPE ){
			iEsc = 0;
		}
		if( iFlags & PHL_FNM_CASEFOLD ){
			noCase = 1;
		}
	}
	/* Go globbing. fnmatch() is glibc's, whose matcher takes `^` as a second
	 * spelling of the negation -- glob(3)'s does NOT, and strglob() below
	 * carries glob()'s rule because that is what the prelude glob() drives. */
	rc = FnmatchFlags(&pCtx->pVm->sAllocator,zPattern,zString,iEsc,noCase,iFlags);
	/* Globbing result */
	ph7_result_bool(pCtx,rc);
	return PH7_OK;
}
#ifndef PH7_DISABLE_DISK_IO
/* Every buffer below is one path, and php's own limit for one is PATH_MAX; the
 * SPL directory opener already refuses a longer one, and a pattern past it can
 * name nothing that exists. It also bounds the recursion: each level of the
 * walk consumes at least one slash of the pattern. */
#define PH7_GLOB_PATH_MAX 4096
/*
 * ---------------------------------------------------------------------------
 * The glob:// stream device.
 *
 * php's glob wrapper is a DIRECTORY whose entries are a pattern's matches:
 * `opendir('glob://src/' . '*.php')` hands out one BASENAME per match, and
 * GlobIterator is that stream behind the whole DirectoryIterator machinery. It
 * is a dir_opener and NOTHING else -- php gives it no stream opener (so
 * `fopen('glob://…')` is "wrapper does not support stream open") and no
 * url_stat (so `file_exists()` and `is_dir()` answer false for one).
 *
 * The expansion is glob(3) with NO flags, which is what php's opener asks for,
 * so it has to agree name for name AND order for order with the prelude
 * glob(). Two rules are the whole of it -- a pattern is matched one SEGMENT at
 * a time, and the answer is sorted by BYTES rather than by value -- and both
 * are spelled here the way that function spells them, because the two
 * implementations must not drift: 001-smoke/glob_stream_device.phpt walks a
 * table of patterns through both and compares, which is what pins them.
 *
 * php's `pglob->path` is the directory of the match a read just handed OUT,
 * never the pattern's: `glob://a/` + `*` + `/` + `*.txt` reports `a/sub1`, then
 * `a/sub2`; a match with no slash in it reports the EMPTY string; and running
 * out clears it, which is why GlobIterator::getPathname() answers "" past the
 * end.
 * ---------------------------------------------------------------------------
 */
/* One matched path. The blob it points into grows as the walk does, so an
 * OFFSET is what may be kept -- a pointer would not survive the next append. */
typedef PH7_GlobHit glob_hit;
typedef struct glob_stream glob_stream;
struct glob_stream
{
	ph7_vm *pVm;
	SyBlob sHit;   /* every matched path, back to back */
	SySet aHit;    /* one glob_hit per match, in php's order */
	sxu32 nCur;    /* php's pglob->index -- it counts PAST the end too */
	SyBlob sDir;   /* php's pglob->path: the directory of the CURRENT match */
};
/* php's glob_pattern_p: is there anything here for glob(3) to expand? */
static int GlobHasMeta(const char *zPat,int nPat)
{
	int i;
	for( i = 0 ; i < nPat ; ++i ){
		if( zPat[i] == '*' || zPat[i] == '?' || zPat[i] == '[' ){
			return 1;
		}
	}
	return 0;
}
/* strcoll() in the C locale php runs in: unsigned bytes, then the shorter one
 * first. The same comparison the prelude glob() gets out of SORT_STRING. */
static int GlobCmp(const char *zA,sxu32 nA,const char *zB,sxu32 nB)
{
	sxu32 nMin = nA < nB ? nA : nB;
	sxu32 i;
	for( i = 0 ; i < nMin ; ++i ){
		int ca = (unsigned char)zA[i];
		int cb = (unsigned char)zB[i];
		if( ca != cb ){
			return ca < cb ? -1 : 1;
		}
	}
	if( nA == nB ){
		return 0;
	}
	return nA < nB ? -1 : 1;
}
/*
 * Order one call's own answers. glob(3) sorts the whole list it is about to
 * return rather than each directory it walked, and so does the prelude glob(),
 * so every branch below sorts the range IT produced.
 *
 * A shell sort: filenames within one answer are unique, so nothing here needs
 * to be stable, and a directory of ten thousand entries must not cost the
 * hundred million comparisons an insertion sort would.
 */
static void GlobSort(SyBlob *pHit,SySet *pSet,sxu32 nStart)
{
	glob_hit *aHit = (glob_hit *)SySetBasePtr(pSet);
	const char *zBase = (const char *)SyBlobData(pHit);
	sxu32 nEnd = SySetUsed(pSet);
	sxu32 nSpan,nGap;
	if( nEnd - nStart < 2 ){
		return;
	}
	nSpan = nEnd - nStart;
	for( nGap = nSpan / 2 ; nGap > 0 ; nGap /= 2 ){
		sxu32 i;
		for( i = nStart + nGap ; i < nEnd ; ++i ){
			glob_hit sTmp = aHit[i];
			sxu32 j = i;
			while( j >= nStart + nGap
			 && GlobCmp(&zBase[aHit[j-nGap].nOfs],aHit[j-nGap].nLen,
			            &zBase[sTmp.nOfs],sTmp.nLen) > 0 ){
				aHit[j] = aHit[j-nGap];
				j -= nGap;
			}
			aHit[j] = sTmp;
		}
	}
}
/* Record one match, spelled as a head and a tail so that the trailing-slash
 * branch can put its slash back without a second buffer. */
static sxi32 GlobAdd(SyBlob *pHit,SySet *pSet,const char *zHead,sxu32 nHead,
	const char *zTail,sxu32 nTail)
{
	glob_hit sHit;
	sHit.nOfs = SyBlobLength(pHit);
	sHit.nLen = nHead + nTail;
	if( nHead > 0 && SyBlobAppend(pHit,zHead,nHead) != SXRET_OK ){
		return SXERR_MEM;
	}
	if( nTail > 0 && SyBlobAppend(pHit,zTail,nTail) != SXRET_OK ){
		return SXERR_MEM;
	}
	return SySetPut(pSet,(const void *)&sHit);
}
/* Forward: the two halves of the walk call each other. */
static sxi32 GlobExpand(ph7_vm *pVm,const char *zPat,int nPat,int bOnlyDir,
	SyBlob *pHit,SySet *pSet);
/*
 * php's leaf: read the directory the pattern's last slash names and keep every
 * entry the segment after it matches, with that literal prefix back in front.
 * A directory that cannot be opened is zero matches in SILENCE, which is what
 * glob(3) answers for a path that is not there.
 */
static sxi32 GlobLeaf(ph7_vm *pVm,const char *zPat,int nPat,int bOnlyDir,
	SyBlob *pHit,SySet *pSet)
{
	const ph7_vfs *pVfs = pVm->pEngine->pVfs;
	const ph7_io_stream *pStream;
	const char *zDev,*zSeg;
	void *pHandle = 0;
	ph7_context sCtx;
	ph7_value sEntry;
	char zDir[PH7_GLOB_PATH_MAX],zSegBuf[PH7_GLOB_PATH_MAX],zEnt[PH7_GLOB_PATH_MAX];
	int nDir,nPrefix,nSeg,i,iSlash = -1;
	sxi32 rc = SXRET_OK;
	for( i = nPat - 1 ; i >= 0 ; --i ){
		if( zPat[i] == '/' ){
			iSlash = i;
			break;
		}
	}
	if( iSlash < 0 ){
		/* no directory part at all: php's own `.` */
		zDir[0] = '.';
		nDir = 1;
		nPrefix = 0;
	}else if( iSlash == 0 ){
		/* the pattern is rooted: the directory is `/` itself */
		zDir[0] = '/';
		nDir = 1;
		nPrefix = 1;
	}else{
		nDir = iSlash;
		SyMemcpy(zPat,zDir,(sxu32)nDir);
		nPrefix = iSlash + 1;
	}
	zDir[nDir] = 0;
	zSeg = &zPat[iSlash + 1];
	nSeg = nPat - (iSlash + 1);
	if( nSeg >= (int)sizeof(zSegBuf) ){
		return SXRET_OK;
	}
	SyMemcpy(zSeg,zSegBuf,(sxu32)nSeg);
	zSegBuf[nSeg] = 0;
	/* The directory is opened through the SAME lookup opendir() uses, so the
	 * two implementations see one filesystem: the prelude glob() reaches it by
	 * calling opendir() itself. */
	zDev = zDir;
	pStream = PH7_VmGetStreamDevice(pVm,&zDev,nDir);
	if( pStream == 0 || pStream->xOpenDir == 0 || pStream->xReadDir == 0 ){
		return SXRET_OK;
	}
	/* The VFS reports a name by writing a RESULT, so the read needs a call
	 * context of its own, and the cursor is reset between entries because a
	 * result APPENDS (rule 54). The same value carries the VM into the open:
	 * a device reaches it through that argument and nothing else. */
	PH7_MemObjInit(pVm,&sEntry);
	if( pStream->xOpenDir(zDev,&sEntry,&pHandle) != PH7_OK ){
		PH7_MemObjRelease(&sEntry);
		return SXRET_OK;
	}
	VmInitCallContext(&sCtx,pVm,0,&sEntry,0);
	for(;;){
		const char *zName;
		int nName = 0;
		ph7_value_reset_string_cursor(&sEntry);
		if( pStream->xReadDir(pHandle,&sCtx) != PH7_OK ){
			break;
		}
		zName = ph7_value_to_string(&sEntry,&nName);
		if( nName < 1 || nName >= (int)sizeof(zEnt)
		 || nPrefix + nName >= (int)sizeof(zEnt) ){
			continue;
		}
		SyMemcpy(zName,zEnt,(sxu32)nName);
		zEnt[nName] = 0;
		/* php's FNM_PERIOD: a leading dot is matched only by a pattern that
		 * spells one, which is what keeps `.`, `..` and every hidden name out
		 * of an ordinary `*`. */
		if( zEnt[0] == '.' && (nSeg < 1 || zSegBuf[0] != '.') ){
			continue;
		}
		if( !Glob((const unsigned char *)zSegBuf,(const unsigned char *)zEnt,'\\',0,FALSE) ){
			continue;
		}
		if( bOnlyDir ){
			/* GLOB_ONLYDIR, which only the trailing-slash branch below asks
			 * for -- the device itself always globs with no flags at all. */
			char zProbe[PH7_GLOB_PATH_MAX * 2];
			SyMemcpy(zDir,zProbe,(sxu32)nDir);
			zProbe[nDir] = '/';
			SyMemcpy(zEnt,&zProbe[nDir+1],(sxu32)nName);
			zProbe[nDir + 1 + nName] = 0;
			if( pVfs == 0 || pVfs->xIsdir == 0 || pVfs->xIsdir(zProbe) != PH7_OK ){
				continue;
			}
		}
		rc = GlobAdd(pHit,pSet,zPat,(sxu32)nPrefix,zEnt,(sxu32)nName);
		if( rc != SXRET_OK ){
			break;
		}
	}
	VmReleaseCallContext(&sCtx);
	PH7_MemObjRelease(&sEntry);
	if( pStream->xCloseDir ){
		pStream->xCloseDir(pHandle);
	}
	return rc;
}
/*
 * One pattern, every segment of it. php's three branches, in php's order: a
 * pattern that ENDS in a slash names directories and KEEPS the slash; a
 * wildcard in the directory part is walked level by level; anything else is
 * one directory read. Each branch sorts the range it produced.
 */
static sxi32 GlobExpand(ph7_vm *pVm,const char *zPat,int nPat,int bOnlyDir,
	SyBlob *pHit,SySet *pSet)
{
	sxu32 nStart = SySetUsed(pSet);
	SyBlob sSub;
	SySet aSub;
	glob_hit *aRec;
	sxu32 n,nRec;
	int i,iSlash = -1;
	sxi32 rc;
	if( nPat < 1 || nPat >= PH7_GLOB_PATH_MAX ){
		return SXRET_OK;
	}
	if( zPat[nPat-1] == '/' ){
		/* `d/` is ['d/'] and `d/` + `*` + `/` is ['d/a/','d/b/']: answer the base as
		 * DIRECTORIES and put ONE slash back, so a pattern ending in two keeps
		 * both. php sorts the names it ANSWERS, slash included. */
		const ph7_vfs *pVfs = pVm->pEngine->pVfs;
		if( nPat == 1 ){
			if( pVfs && pVfs->xIsdir && pVfs->xIsdir("/") == PH7_OK ){
				return GlobAdd(pHit,pSet,"/",1,0,0);
			}
			return SXRET_OK;
		}
		SyBlobInit(&sSub,&pVm->sAllocator);
		SySetInit(&aSub,&pVm->sAllocator,sizeof(glob_hit));
		rc = GlobExpand(pVm,zPat,nPat-1,TRUE,&sSub,&aSub);
		if( rc == SXRET_OK ){
			aRec = (glob_hit *)SySetBasePtr(&aSub);
			nRec = SySetUsed(&aSub);
			for( n = 0 ; n < nRec ; ++n ){
				rc = GlobAdd(pHit,pSet,
					&((const char *)SyBlobData(&sSub))[aRec[n].nOfs],aRec[n].nLen,"/",1);
				if( rc != SXRET_OK ){
					break;
				}
			}
		}
		SyBlobRelease(&sSub);
		SySetRelease(&aSub);
		if( rc == SXRET_OK ){
			GlobSort(pHit,pSet,nStart);
		}
		return rc;
	}
	for( i = nPat - 1 ; i >= 0 ; --i ){
		if( zPat[i] == '/' ){
			iSlash = i;
			break;
		}
	}
	if( iSlash > 0 && GlobHasMeta(zPat,iSlash) ){
		/* A wildcard in the DIRECTORY part is matched level by level, which is
		 * what glob(3) does: list the directories that part names, then glob
		 * the last component inside each. Reading only the last component
		 * answers [] for `src/` + `*` + `/` + `*.php`, the everyday two-level
		 * spelling, and for every deeper one. */
		SyBlobInit(&sSub,&pVm->sAllocator);
		SySetInit(&aSub,&pVm->sAllocator,sizeof(glob_hit));
		rc = GlobExpand(pVm,zPat,iSlash+1,FALSE,&sSub,&aSub);
		if( rc == SXRET_OK ){
			SyBlob sJoin;
			SyBlobInit(&sJoin,&pVm->sAllocator);
			aRec = (glob_hit *)SySetBasePtr(&aSub);
			nRec = SySetUsed(&aSub);
			for( n = 0 ; n < nRec ; ++n ){
				SyBlobReset(&sJoin);
				if( SyBlobAppend(&sJoin,
					&((const char *)SyBlobData(&sSub))[aRec[n].nOfs],aRec[n].nLen) != SXRET_OK
				 || SyBlobAppend(&sJoin,&zPat[iSlash+1],(sxu32)(nPat - iSlash - 1)) != SXRET_OK ){
					rc = SXERR_MEM;
					break;
				}
				rc = GlobExpand(pVm,(const char *)SyBlobData(&sJoin),
					(int)SyBlobLength(&sJoin),bOnlyDir,pHit,pSet);
				if( rc != SXRET_OK ){
					break;
				}
			}
			SyBlobRelease(&sJoin);
		}
		SyBlobRelease(&sSub);
		SySetRelease(&aSub);
		if( rc == SXRET_OK ){
			GlobSort(pHit,pSet,nStart);
		}
		return rc;
	}
	rc = GlobLeaf(pVm,zPat,nPat,bOnlyDir,pHit,pSet);
	if( rc == SXRET_OK ){
		GlobSort(pHit,pSet,nStart);
	}
	return rc;
}
/*
 * Every entry of one directory, in the shape above. This is php's
 * `php_stream_scandir` with its alphasort comparator, which ZipArchive::
 * addPattern() walks: unlike a glob it keeps the DOTTED names -- `.` and `..`
 * among them -- because php's caller is the one that decides what to do with
 * them, and it decides by STATTING each rather than by looking at the name.
 */
PH7_PRIVATE sxi32 PH7_VfsListDir(ph7_vm *pVm,const char *zDir,int nDir,SyBlob *pHit,SySet *pSet)
{
	const ph7_io_stream *pStream;
	const char *zDev;
	void *pHandle;
	ph7_value sEntry;
	ph7_context sCtx;
	char zPath[PH7_GLOB_PATH_MAX];
	sxu32 nStart = SySetUsed(pSet);
	sxi32 rc = SXRET_OK;
	if( nDir < 1 || nDir >= (int)sizeof(zPath) ){
		return SXERR_INVALID;
	}
	SyMemcpy(zDir,zPath,(sxu32)nDir);
	zPath[nDir] = 0;
	zDev = zPath;
	pStream = PH7_VmGetStreamDevice(&(*pVm),&zDev,nDir);
	if( pStream == 0 || pStream->xOpenDir == 0 || pStream->xReadDir == 0 ){
		return SXERR_IO;
	}
	PH7_MemObjInit(pVm,&sEntry);
	if( pStream->xOpenDir(zDev,&sEntry,&pHandle) != PH7_OK ){
		PH7_MemObjRelease(&sEntry);
		return SXERR_IO;
	}
	VmInitCallContext(&sCtx,pVm,0,&sEntry,0);
	for(;;){
		const char *zName;
		int nName = 0;
		PH7_GlobHit sHit;
		ph7_value_reset_string_cursor(&sEntry);
		if( pStream->xReadDir(pHandle,&sCtx) != PH7_OK ){
			break;
		}
		zName = ph7_value_to_string(&sEntry,&nName);
		if( nName < 1 ){
			continue;
		}
		sHit.nOfs = SyBlobLength(pHit);
		sHit.nLen = (sxu32)nName;
		SyBlobAppend(pHit,zName,(sxu32)nName);
		rc = SySetPut(pSet,(const void *)&sHit);
		if( rc != SXRET_OK ){
			break;
		}
	}
	VmReleaseCallContext(&sCtx);
	PH7_MemObjRelease(&sEntry);
	if( pStream->xCloseDir ){
		pStream->xCloseDir(pHandle);
	}
	if( rc == SXRET_OK ){
		GlobSort(pHit,pSet,nStart);
	}
	return rc;
}
/* void (*xCloseDir)(void *) */
static void GlobStream_CloseDir(void *pHandle)
{
	glob_stream *pGlob = (glob_stream *)pHandle;
	ph7_vm *pVm;
	if( pGlob == 0 ){
		return;
	}
	pVm = pGlob->pVm;
	SyBlobRelease(&pGlob->sHit);
	SyBlobRelease(&pGlob->sDir);
	SySetRelease(&pGlob->aHit);
	SyMemBackendFree(&pVm->sAllocator,pGlob);
}
/*
 * int (*xOpenDir)(const char *,ph7_value *,void **)
 *
 * php's opener fails only on a glob(3) ERROR: no matches at all is an OPEN
 * stream with nothing in it, which is why `new GlobIterator('nope/' . '*')` is a
 * working object whose count() is 0 rather than a constructor that throws.
 *
 * The VM comes in through the context argument, the way data:// takes it: the
 * walk allocates, and reads a directory through a call context of its own.
 */
static int GlobStream_OpenDir(const char *zPattern,ph7_value *pResource,void **ppHandle)
{
	ph7_vm *pVm = pResource ? pResource->pVm : 0;
	glob_stream *pGlob;
	if( pVm == 0 ){
		return -1;
	}
	pGlob = (glob_stream *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(glob_stream));
	if( pGlob == 0 ){
		return -1;
	}
	pGlob->pVm = pVm;
	pGlob->nCur = 0;
	SyBlobInit(&pGlob->sHit,&pVm->sAllocator);
	SyBlobInit(&pGlob->sDir,&pVm->sAllocator);
	SySetInit(&pGlob->aHit,&pVm->sAllocator,sizeof(glob_hit));
	/* A pattern longer than one path is zero matches rather than a refusal (it
	 * can name nothing that exists), which is glob(3)'s GLOB_NOMATCH and an
	 * open stream either way. */
	if( GlobExpand(pVm,zPattern,(int)SyStrlen(zPattern),FALSE,
		&pGlob->sHit,&pGlob->aHit) != SXRET_OK ){
		GlobStream_CloseDir(pGlob);
		return -1;
	}
	if( SyBlobLength(&pVm->sOpenBasedir) > 0 ){
		/* php's glob opener keeps only the matches open_basedir allows, in
		 * silence (its index map) -- and counts only those */
		glob_hit *aHit = (glob_hit *)SySetBasePtr(&pGlob->aHit);
		sxu32 n,nKeep = 0;
		SyBlob sOne;
		SyBlobInit(&sOne,&pVm->sAllocator);
		for( n = 0 ; n < SySetUsed(&pGlob->aHit) ; ++n ){
			SyBlobReset(&sOne);
			SyBlobAppend(&sOne,&((const char *)SyBlobData(&pGlob->sHit))[aHit[n].nOfs],aHit[n].nLen);
			SyBlobNullAppend(&sOne);
			if( PH7_VmBasedirAllows(pVm,(const char *)SyBlobData(&sOne)) ){
				aHit[nKeep++] = aHit[n];
			}
		}
		SyBlobRelease(&sOne);
		SySetTruncate(&pGlob->aHit,nKeep);
	}
	*ppHandle = (void *)pGlob;
	return PH7_OK;
}
/*
 * int (*xReadDir)(void *,ph7_context *)
 *
 * php's php_glob_stream_path_split, which runs on every read: the directory is
 * everything before the LAST slash and the ENTRY is what follows it. So a
 * match with no slash in it reports an empty directory and itself, `a/`
 * reports `a` and an EMPTY entry -- and an empty entry is what the SPL walk
 * reads as the end, which is why GlobIterator over a trailing-slash pattern
 * counts its matches and yields none of them.
 */
static int GlobStream_ReadDir(void *pHandle,ph7_context *pCtx)
{
	glob_stream *pGlob = (glob_stream *)pHandle;
	glob_hit *aHit;
	const char *zPath;
	sxu32 nPath;
	int i,iSlash = -1;
	if( pGlob == 0 ){
		return -1;
	}
	if( pGlob->nCur >= SySetUsed(&pGlob->aHit) ){
		/* php drops the path when the walk runs out, and counts on past it. */
		pGlob->nCur++;
		SyBlobReset(&pGlob->sDir);
		return -1;
	}
	aHit = (glob_hit *)SySetBasePtr(&pGlob->aHit);
	zPath = &((const char *)SyBlobData(&pGlob->sHit))[aHit[pGlob->nCur].nOfs];
	nPath = aHit[pGlob->nCur].nLen;
	pGlob->nCur++;
	for( i = (int)nPath - 1 ; i >= 0 ; --i ){
		if( zPath[i] == '/' ){
			iSlash = i;
			break;
		}
	}
	SyBlobReset(&pGlob->sDir);
	if( iSlash >= 0 ){
		if( iSlash > 0 && SyBlobAppend(&pGlob->sDir,zPath,(sxu32)iSlash) != SXRET_OK ){
			return -1;
		}
		ph7_result_string(pCtx,&zPath[iSlash+1],(int)nPath - iSlash - 1);
	}else{
		ph7_result_string(pCtx,zPath,(int)nPath);
	}
	return PH7_OK;
}
/* void (*xRewindDir)(void *): php's rewind moves the INDEX and leaves the path
 * where the last read put it -- every caller reads straight afterwards. */
static void GlobStream_RewindDir(void *pHandle)
{
	glob_stream *pGlob = (glob_stream *)pHandle;
	if( pGlob ){
		pGlob->nCur = 0;
	}
}
PH7_PRIVATE const ph7_io_stream sGLOB_Stream = {
	"glob",
	PH7_IO_STREAM_VERSION,
	0,                    /* xOpen: php's wrapper has no stream opener at all */
	GlobStream_OpenDir,   /* xOpenDir */
	0,                    /* xClose */
	GlobStream_CloseDir,  /* xCloseDir */
	0,                    /* xRead */
	GlobStream_ReadDir,   /* xReadDir */
	0,                    /* xWrite */
	0,                    /* xSeek */
	0,                    /* xLock */
	GlobStream_RewindDir, /* xRewindDir */
	0,                    /* xTell */
	0,                    /* xTrunc */
	0,                    /* xSync */
	0                     /* xStat */
};
/* Is this the glob device? php's php_stream_is(), which is how SPL tells a
 * GlobIterator's directory handle from an ordinary one. */
PH7_PRIVATE int PH7_GlobStreamIs(const ph7_io_stream *pStream)
{
	return pStream == &sGLOB_Stream;
}
/* php's php_glob_stream_get_path: the directory of the CURRENT match, empty
 * both before the first read and after the last. */
PH7_PRIVATE const char * PH7_GlobStreamPath(void *pHandle,int *pnLen)
{
	glob_stream *pGlob = (glob_stream *)pHandle;
	if( pGlob == 0 ){
		*pnLen = 0;
		return "";
	}
	*pnLen = (int)SyBlobLength(&pGlob->sDir);
	return *pnLen > 0 ? (const char *)SyBlobData(&pGlob->sDir) : "";
}
/* php's php_glob_stream_get_count: what GlobIterator::count() answers, and it
 * does not move with the walk. */
PH7_PRIVATE sxi64 PH7_GlobStreamCount(void *pHandle)
{
	glob_stream *pGlob = (glob_stream *)pHandle;
	return pGlob ? (sxi64)SySetUsed(&pGlob->aHit) : 0;
}
#endif /* PH7_DISABLE_DISK_IO */
#endif /* PH7_DISABLE_BUILTIN_FUNC */
/*
 * bool link(string $target,string $link)

 *  Create a hard link.
 * Parameters
 *  $target
 *   Target of the link.
 *  $link
 *   The link name.
 * Return
 *  TRUE on success or FALSE on failure.
 */
/*
 * open_basedir for link() and symlink(): php expands both names and asks about the
 * TARGET first, then the link -- a symbolic link's relative target expanded
 * against the directory the link is made in, which is where it will point.
 */
static int VfsLinkBasedirRefused(ph7_context *pCtx,const char *zTarget,const char *zLink,int bSym)
{
	SyBlob sLink,sTarget;
	int bNo;
	if( SyBlobLength(&pCtx->pVm->sOpenBasedir) == 0 ){
		return 0;
	}
	PH7_VfsExpandPath(pCtx,zLink,(int)SyStrlen(zLink),&sLink);
	if( bSym && !PH7_VfsPathIsAbsolute(zTarget,(int)SyStrlen(zTarget)) ){
		SyBlob sRel;
		sxu32 n = SyBlobLength(&sLink);
		const char *z = (const char *)SyBlobData(&sLink);
		while( n > 0 && z[n-1] != PH7_PATH_SEP ){
			n--;
		}
		SyBlobInit(&sRel,&pCtx->pVm->sAllocator);
		SyBlobAppend(&sRel,z,n);
		SyBlobAppend(&sRel,zTarget,SyStrlen(zTarget));
		SyBlobNullAppend(&sRel);
		PH7_VfsExpandPath(pCtx,(const char *)SyBlobData(&sRel),(int)SyBlobLength(&sRel),&sTarget);
		SyBlobRelease(&sRel);
	}else{
		PH7_VfsExpandPath(pCtx,zTarget,(int)SyStrlen(zTarget),&sTarget);
	}
	bNo = PH7_VfsBasedirRefused(pCtx,(const char *)SyBlobData(&sTarget))
	   || PH7_VfsBasedirRefused(pCtx,(const char *)SyBlobData(&sLink));
	SyBlobRelease(&sTarget);
	SyBlobRelease(&sLink);
	return bNo;
}
static int PH7_vfs_link(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zTarget,*zLink;
	ph7_vfs *pVfs;
	int rc;
	if( nArg < 2 || !VfsPathArgUsable(apArg[0]) || !VfsPathArgUsable(apArg[1]) ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the underlying vfs */
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xLink == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the given arguments */
	zTarget  = ph7_value_to_string(apArg[0],0);
	zLink = ph7_value_to_string(apArg[1],0);
	if( VfsLinkBasedirRefused(pCtx,zTarget,zLink,0) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	errno = 0;
	rc = pVfs->xLink(zTarget,zLink,0/*Not a symbolic link */);
	if( rc != PH7_OK ){
		/* php's no-path shape again, the same chmod() takes. PHL answered FALSE
		 * in silence, so a failed link was indistinguishable from a made one
		 * without testing the return value. */
		PH7_VmThrowWarningFmt(pCtx->pVm,"%s(): %s",
			ph7_function_name(pCtx),VfsStrerror(errno));
	}
	/* IO result */
	ph7_result_bool(pCtx,rc == PH7_OK );
	return PH7_OK;
}
/*
 * string|false readlink(string $path)
 *  Returns the target of a symbolic link.
 * Parameters
 *  $path
 *   The symbolic link path.
 * Return
 *  The contents of the link, or FALSE (with a warning) when $path is not a link
 *  or cannot be read -- php's own answer, error text included.
 */
/*
 * int|false linkinfo(string $path)
 *  lstat()'s st_dev for the path -- a link, or anything else. A path that cannot
 *  be lstat()ed is strerror()'s warning and -1, the empty one included.
 */
static int PH7_vfs_linkinfo(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_value *pArray,*pValue,*pField;
	ph7_vfs *pVfs;
	const char *zPath;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xlStat == 0 ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx));
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pArray = ph7_context_new_array(pCtx);
	pValue = ph7_context_new_scalar(pCtx);
	if( pArray == 0 || pValue == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	zPath = ph7_value_to_string(apArg[0],0);
	if( SyBlobLength(&pCtx->pVm->sOpenBasedir) > 0 ){
		/* php asks open_basedir about the link's DIRECTORY (zend_dirname) */
		SyBlob sDir;
		sxu32 n = (sxu32)SyStrlen(zPath);
		int bNo;
		while( n > 1 && VFS_BASEDIR_IS_SEP(zPath[n-1]) ){
			n--;
		}
		while( n > 0 && !VFS_BASEDIR_IS_SEP(zPath[n-1]) ){
			n--;
		}
		while( n > 1 && VFS_BASEDIR_IS_SEP(zPath[n-1]) ){
			n--;
		}
		SyBlobInit(&sDir,&pCtx->pVm->sAllocator);
		if( n == 0 ){
			SyBlobAppend(&sDir,".",1);
		}else{
			SyBlobAppend(&sDir,zPath,n);
		}
		SyBlobNullAppend(&sDir);
		bNo = PH7_VfsBasedirRefused(pCtx,(const char *)SyBlobData(&sDir));
		SyBlobRelease(&sDir);
		if( bNo ){
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
	}
	errno = 0;
	if( pVfs->xlStat(zPath,pArray,pValue) != PH7_OK
	 || (pField = ph7_array_fetch(pArray,"dev",-1)) == 0 ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"%s",
			VfsStrerror(errno ? errno : ENOENT));
		ph7_result_int(pCtx,-1);
		return PH7_OK;
	}
	ph7_result_int64(pCtx,ph7_value_to_int64(pField));
	return PH7_OK;
}
static int PH7_vfs_readlink(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPath;
	ph7_vfs *pVfs;
	int rc;
	if( nArg < 1 || !VfsPathArgUsable(apArg[0]) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xReadlink == 0 ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zPath = ph7_value_to_string(apArg[0],0);
	if( PH7_VfsBasedirRefused(pCtx,zPath) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	rc = pVfs->xReadlink(zPath,pCtx);
	if( rc != PH7_OK ){
		/* php's wording is the errno text alone -- the engine prefixes the
		 * function name already. */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"%s",VfsStrerror(errno));
		ph7_result_bool(pCtx,0);
	}
	return PH7_OK;
}
/*
 * bool symlink(string $target,string $link)
 *  Creates a symbolic link.
 * Parameters
 *  $target
 *   Target of the link.
 *  $link
 *   The link name.
 * Return
 *  TRUE on success or FALSE on failure.
 */
static int PH7_vfs_symlink(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zTarget,*zLink;
	ph7_vfs *pVfs;
	int rc;
	if( nArg < 2 || !VfsPathArgUsable(apArg[0]) || !VfsPathArgUsable(apArg[1]) ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the underlying vfs */
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xLink == 0 ){
		/* IO routine not implemented,return NULL */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS,PH7 is returning FALSE",
			ph7_function_name(pCtx)
			);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the given arguments */
	zTarget  = ph7_value_to_string(apArg[0],0);
	zLink = ph7_value_to_string(apArg[1],0);
	if( VfsLinkBasedirRefused(pCtx,zTarget,zLink,1) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	errno = 0;
	rc = pVfs->xLink(zTarget,zLink,1/*A symbolic link */);
	if( rc != PH7_OK ){
		/* php's no-path shape again, the same chmod() takes. PHL answered FALSE
		 * in silence, so a failed link was indistinguishable from a made one
		 * without testing the return value. */
		PH7_VmThrowWarningFmt(pCtx->pVm,"%s(): %s",
			ph7_function_name(pCtx),VfsStrerror(errno));
	}
	/* IO result */
	ph7_result_bool(pCtx,rc == PH7_OK );
	return PH7_OK;
}
/*
 * int ftok(string $filename,string $project_id)
 *  A System V IPC key from a path and a one-byte project id: the C library's
 *  on POSIX, php's own formula on Windows. -1 with a warning when the path
 *  cannot be stat'ed.
 */
static int PH7_vfs_ftok(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPath,*zProj;
	int nPath = 0,nProj = 0;
	ph7_int64 iKey = -1;
	ph7_vfs *pVfs;
	if( nArg < 2 || !VfsPathArgUsable(apArg[0]) ){
		ph7_result_int(pCtx,-1);
		return PH7_OK;
	}
	zPath = ph7_value_to_string(apArg[0],&nPath);
	zProj = ph7_value_to_string(apArg[1],&nProj);
	if( nPath < 1 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"ftok(): Argument #1 ($filename) must not be empty");
	}
	if( nProj != 1 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"ftok(): Argument #2 ($project_id) must be a single character");
	}
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->iVersion < 4 || pVfs->xFtok == 0 ){
		ph7_result_int(pCtx,-1);
		return PH7_OK;
	}
	if( PH7_VfsBasedirRefused(pCtx,zPath) ){
		ph7_result_int(pCtx,-1);
		return PH7_OK;
	}
	errno = 0;
	if( pVfs->xFtok(zPath,(unsigned char)zProj[0],&iKey) != PH7_OK ){
		PH7_VmThrowWarningFmt(pCtx->pVm,"%s(): ftok() failed - %s",
			ph7_function_name(pCtx),VfsStrerror(errno));
		iKey = -1;
	}
	ph7_result_int64(pCtx,iKey);
	return PH7_OK;
}
/*
 * int umask([ int $mask ])
 *  Changes the current umask.
 * Parameters
 *  $mask
 *   The new umask.
 * Return
 *  umask() without arguments simply returns the current umask.
 *  Otherwise the old umask is returned.
 */
static int PH7_vfs_umask(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int iOld,iNew;
	ph7_vfs *pVfs;
	/* Point to the underlying vfs */
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xUmask == 0 ){
		/* IO routine not implemented,return -1 */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS",
			ph7_function_name(pCtx)
			);
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	if( nArg < 1 || ph7_value_is_null(apArg[0]) ){
		/* `umask()` / `umask(null)` only ASKS: php sets a mask to read the old
		 * one and puts it straight back. Setting 0 here left every later file
		 * created world-writable. */
		iOld = pVfs->xUmask(0);
		(void)pVfs->xUmask(iOld);
		ph7_result_int(pCtx,iOld);
		return PH7_OK;
	}
	iNew = ph7_value_to_int(apArg[0]);
	/* Perform the requested operation */
	iOld = pVfs->xUmask(iNew);
	/* Old mask */
	ph7_result_int(pCtx,iOld);
	return PH7_OK;
}
/*
 * string sys_get_temp_dir()
 *  Returns directory path used for temporary files.
 * Parameters
 *  None
 * Return
 *  Returns the path of the temporary directory.
 */
static int PH7_vfs_sys_get_temp_dir(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vfs *pVfs;
	{
		/* sys_temp_dir first, php's php_get_temporary_directory(): one trailing
		 * separator is dropped, and a value that is nothing BUT one (a bare "/")
		 * is ignored, so the environment decides. */
#ifdef __WINNT__
		const char cSlash = '\\';
#else
		const char cSlash = '/';
#endif
		SyBlob sDir;
		sxu32 nDir;
		const char *zDir;
		SyBlobInit(&sDir,&pCtx->pVm->sAllocator);
		PH7_VmIniGetStr(pCtx->pVm,"sys_temp_dir",&sDir);
		zDir = (const char *)SyBlobData(&sDir);
		nDir = SyBlobLength(&sDir);
		if( nDir >= 2 && zDir[nDir-1] == cSlash ){
			ph7_result_string(pCtx,zDir,(int)nDir - 1);
			SyBlobRelease(&sDir);
			return PH7_OK;
		}
		if( nDir >= 1 && zDir[nDir-1] != cSlash ){
			ph7_result_string(pCtx,zDir,(int)nDir);
			SyBlobRelease(&sDir);
			return PH7_OK;
		}
		SyBlobRelease(&sDir);
	}
	/* Set the empty string as the default return value */
	ph7_result_string(pCtx,"",0);
	/* Point to the underlying vfs */
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xTempDir == 0 ){
		SXUNUSED(nArg); /* cc warning */
		SXUNUSED(apArg);
		/* IO routine not implemented,return "" */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS",
			ph7_function_name(pCtx)
			);
		return PH7_OK;
	}
	/* Perform the requested operation */
	pVfs->xTempDir(pCtx);
	return PH7_OK;
}
/*
 * bool is_uploaded_file(string $filename)
 * bool move_uploaded_file(string $from, string $to)
 *  php answers both from the request's own list of uploaded files, and a path
 *  that is not on it is false, with nothing moved. This engine parses no
 *  multipart body, so no request carries an upload and the list is always
 *  empty: every path is false. The argument rules (strings, no NUL byte) are
 *  the engine's ZPP screen's.
 */
static int PH7_vfs_is_uploaded_file(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); /* cc warning */
	SXUNUSED(apArg);
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}
/*
 * One candidate name for a temporary file in pDir, the way php's
 * php_do_open_temporary_file() spells one: the prefix, then 13 characters of a
 * lowercase base-32 alphabet drawn from one 64-bit random number, then
 * mkstemp's six [A-Za-z0-9] on POSIX. On Windows GetTempFileName keeps the
 * first THREE characters of prefix-plus-random and adds hex digits and ".tmp".
 */
static void VfsTempCandidate(SyBlob *pPath,const SyBlob *pDir,const char *zPfx,sxu32 nPfx)
{
	static const char zB32[] = "0123456789abcdefghijklmnopqrstuv";
	sxu64 iRand = 0;
	char zRand[13];
	int j;
	SyBlobReset(pPath);
	SyBlobDup((SyBlob *)pDir,pPath);
	SyOSCSPRNG(&iRand,sizeof(iRand));
	for( j = 0 ; j < 13 ; ++j ){
		zRand[j] = zB32[iRand % 32];
		iRand /= 32;
	}
#ifdef __WINNT__
	{
		/* the first three CHARACTERS of prefix-plus-random, as UTF-8 counts them */
		SyBlob sHead;
		const unsigned char *z;
		sxu32 n,k,nChar = 0;
		unsigned int uUnique = 0;
		SyBlobInit(&sHead,pPath->pAllocator);
		SyBlobAppend(&sHead,zPfx,nPfx);
		SyBlobAppend(&sHead,zRand,sizeof(zRand));
		z = (const unsigned char *)SyBlobData(&sHead);
		n = SyBlobLength(&sHead);
		for( k = 0 ; k < n ; ){
			if( nChar == 3 ){
				break;
			}
			k++;
			while( k < n && (z[k] & 0xC0) == 0x80 ){
				k++;
			}
			nChar++;
		}
		SyBlobAppend(pPath,"\\",1);
		SyBlobAppend(pPath,z,k);
		SyOSCSPRNG(&uUnique,sizeof(uUnique));
		SyBlobFormat(pPath,"%X.tmp",0x1000 + (uUnique % 0xF000));
		SyBlobRelease(&sHead);
	}
#else
	{
		static const char zStemp[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
		unsigned char aSix[6];
		SyBlobAppend(pPath,"/",1);
		SyBlobAppend(pPath,zPfx,nPfx);
		SyBlobAppend(pPath,zRand,sizeof(zRand));
		SyOSCSPRNG(aSix,sizeof(aSix));
		for( j = 0 ; j < 6 ; ++j ){
			SyBlobAppend(pPath,&zStemp[aSix[j] % (sizeof(zStemp)-1)],1);
		}
	}
#endif
}
/* The real path of a directory, as php's temporary-file opener resolves it
 * before naming anything in it. Answers 0 when it does not resolve. */
static int VfsTempRealDir(ph7_context *pCtx,const char *zDir,sxu32 nDir,SyBlob *pOut)
{
	ph7_vfs *pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	SyBlob sIn;
	const char *zReal;
	int nReal = 0,rc;
	SyBlobReset(pOut);
	if( pVfs == 0 || pVfs->xRealpath == 0 || nDir == 0 ){
		return 0;
	}
	SyBlobInit(&sIn,&pCtx->pVm->sAllocator);
	SyBlobAppend(&sIn,zDir,nDir);
	SyBlobNullAppend(&sIn);
	ph7_result_null(pCtx);
	rc = pVfs->xRealpath((const char *)SyBlobData(&sIn),pCtx);
	SyBlobRelease(&sIn);
	if( rc != PH7_OK ){
		ph7_result_null(pCtx);
		return 0;
	}
	zReal = ph7_value_to_string(pCtx->pRet,&nReal);
	SyBlobAppend(pOut,zReal,(sxu32)nReal);
	ph7_result_null(pCtx);
	/* the separator php puts between them is its own; a root keeps none */
	while( SyBlobLength(pOut) > 1
	    && (((const char *)SyBlobData(pOut))[SyBlobLength(pOut)-1] == '/'
	     || ((const char *)SyBlobData(pOut))[SyBlobLength(pOut)-1] == '\\') ){
		pOut->nByte--;   /* the blob has no truncate of its own */
	}
	return nReal > 0;
}
/* Create a fresh, private temporary file in pDir: tempnam()'s file, which php
 * makes through a bare descriptor and closes at once -- no stream, so no
 * resource number. Answers 1 with the path in pPath. */
static int VfsTempCreate(ph7_context *pCtx,const SyBlob *pDir,const char *zPfx,sxu32 nPfx,SyBlob *pPath)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_vfs *pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	const ph7_io_stream *pStream = pVm->pDefStream;
	int i;
	if( pStream == 0 ){
		return 0;
	}
	for( i = 0 ; i < 64 ; ++i ){
		void *pHandle;
		VfsTempCandidate(pPath,pDir,zPfx,nPfx);
		SyBlobNullAppend(pPath);
		pVm->nBasedirOff++;   /* php makes it with open(2): no open_basedir */
		pHandle = PH7_StreamOpenHandle(pVm,pStream,(const char *)SyBlobData(pPath),
			PH7_IO_OPEN_CREATE|PH7_IO_OPEN_EXCL|PH7_IO_OPEN_WRONLY,FALSE,0,FALSE,0,0);
		pVm->nBasedirOff--;
		if( pHandle ){
			PH7_VmResourceUnopened(pVm,pHandle);
			PH7_StreamCloseHandle(pStream,pHandle);
#ifndef __WINNT__
			if( pVfs && pVfs->xChmod ){
				pVfs->xChmod((const char *)SyBlobData(pPath),0600);
			}
#endif
			return 1;
		}
		/* Only a name that is already taken is worth another draw. */
		if( pVfs == 0 || pVfs->xFileExists == 0
		 || pVfs->xFileExists((const char *)SyBlobData(pPath)) != PH7_OK ){
			return 0;
		}
	}
	return 0;
}
/*
 * string|false tempnam(string $directory, string $prefix)
 *  php's php_open_temporary_fd_ex(): a new file, mode 0600, named in the REAL
 *  path of $directory (so "." comes back absolute) after the BASENAME of
 *  $prefix cut at 63 bytes. A directory that cannot hold it -- missing, not a
 *  directory, not writable -- falls back to the system temporary directory
 *  with php's notice; the empty one means that directory, silently. The NUL
 *  refusals are the engine's path screen's.
 */
static int PH7_vfs_tempnam(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zDir = "",*zPfx = "",*zBase;
	int nDir = 0,nPfx = 0,nBase;
	SyBlob sDir,sPath;
	int bOk = 0;
	if( nArg > 0 ){
		zDir = ph7_value_to_string(apArg[0],&nDir);
	}
	if( nArg > 1 ){
		zPfx = ph7_value_to_string(apArg[1],&nPfx);
	}
	/* php_basename(): trailing separators off, then what follows the last one */
	nBase = nPfx;
	while( nBase > 0 && (zPfx[nBase-1] == '/'
#ifdef __WINNT__
	 || zPfx[nBase-1] == '\\'
#endif
	 ) ){
		nBase--;
	}
	zBase = zPfx;
	{
		int k;
		for( k = 0 ; k < nBase ; k++ ){
			if( zPfx[k] == '/'
#ifdef __WINNT__
			 || zPfx[k] == '\\'
#endif
			 ){
				zBase = &zPfx[k+1];
			}
		}
		nBase = (int)(&zPfx[nBase] - zBase);
	}
	if( nBase >= 64 ){
		nBase = 63;
	}
	SyBlobInit(&sDir,&pCtx->pVm->sAllocator);
	SyBlobInit(&sPath,&pCtx->pVm->sAllocator);
	if( nDir > 0 ){
		/* php_open_temporary_fd_ex(): an explicit directory is asked about as
		 * written, before anything is tried in it */
		if( PH7_VfsBasedirRefused(pCtx,zDir) ){
			ph7_result_bool(pCtx,0);
			SyBlobRelease(&sDir);
			SyBlobRelease(&sPath);
			return PH7_OK;
		}
		if( VfsTempRealDir(pCtx,zDir,(sxu32)nDir,&sDir) ){
			bOk = VfsTempCreate(pCtx,&sDir,zBase,(sxu32)nBase,&sPath);
		}
		if( !bOk ){
			ph7_context_throw_error(pCtx,PH7_CTX_NOTICE,"file created in the system's temporary directory");
		}
	}
	if( !bOk ){
		const char *zTmp;
		int nTmp = 0;
		SyBlob sTmp;
		SyBlobInit(&sTmp,&pCtx->pVm->sAllocator);
		ph7_result_null(pCtx);
		PH7_vfs_sys_get_temp_dir(pCtx,0,0);
		zTmp = ph7_value_to_string(pCtx->pRet,&nTmp);
		SyBlobAppend(&sTmp,zTmp,(sxu32)nTmp);
		SyBlobNullAppend(&sTmp);
		if( SyBlobLength(&sTmp) > 0 && PH7_VfsBasedirRefused(pCtx,(const char *)SyBlobData(&sTmp)) ){
			/* ...and so is the fallback, the system's temporary directory */
			SyBlobReset(&sTmp);
		}
		if( SyBlobLength(&sTmp) > 0
		 && VfsTempRealDir(pCtx,(const char *)SyBlobData(&sTmp),SyBlobLength(&sTmp),&sDir) ){
			bOk = VfsTempCreate(pCtx,&sDir,zBase,(sxu32)nBase,&sPath);
		}
		SyBlobRelease(&sTmp);
	}
	if( bOk ){
		ph7_result_string(pCtx,(const char *)SyBlobData(&sPath),(int)SyBlobLength(&sPath));
	}else{
		ph7_result_bool(pCtx,0);
	}
	SyBlobRelease(&sDir);
	SyBlobRelease(&sPath);
	return PH7_OK;
}
/*
 * resource|false tmpfile()
 *  php's php_stream_fopen_tmpfile(): a file created in the temporary directory
 *  and opened "r+b", which the stream deletes when it closes -- an fclose(), the
 *  last holder letting go, or the end of the script. The name is php's: "php",
 *  then 13 characters of a lowercase base-32 alphabet drawn from one 64-bit
 *  random number, then mkstemp's six [A-Za-z0-9] on POSIX, where the file is
 *  made 0600; on Windows GetTempFileName keeps the first three characters and
 *  adds hex digits and ".tmp". A failure answers false and says nothing.
 */
static int PH7_vfs_tmpfile(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vfs *pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	io_private *pDev = 0;
	ph7_value *pPath;
	const char *zDir,*zErrUri;
	SyBlob sDir,sPath;
	int nDir,i,iErr;
	SXUNUSED(nArg); /* cc warning */
	SXUNUSED(apArg);
	SyBlobInit(&sDir,&pCtx->pVm->sAllocator);
	SyBlobInit(&sPath,&pCtx->pVm->sAllocator);
	PH7_vfs_sys_get_temp_dir(pCtx,0,0);
	zDir = ph7_value_to_string(pCtx->pRet,&nDir);
	if( nDir > 0 ){
		SyBlobAppend(&sDir,zDir,(sxu32)nDir);
	}
	ph7_result_bool(pCtx,0);
	pPath = ph7_context_new_scalar(pCtx);
	if( SyBlobLength(&sDir) == 0 || pPath == 0 ){
		SyBlobRelease(&sDir);
		return PH7_OK;
	}
	for( i = 0 ; i < 64 && pDev == 0 ; ++i ){
		VfsTempCandidate(&sPath,&sDir,"php",3);
		ph7_value_string(pPath,(const char *)SyBlobData(&sPath),(int)SyBlobLength(&sPath));
		pCtx->pVm->nBasedirOff++;   /* php makes it with open(2): no open_basedir */
		pDev = PH7_StreamOpenPath(pCtx,pPath,"x+b",3,FALSE,0,0,&iErr,&zErrUri);
		pCtx->pVm->nBasedirOff--;
		if( pDev == 0 ){
			/* Only a name that is already taken is worth another draw. */
			SyBlobNullAppend(&sPath);
			if( pVfs == 0 || pVfs->xFileExists == 0
			 || pVfs->xFileExists((const char *)SyBlobData(&sPath)) != PH7_OK ){
				break;
			}
		}
	}
	if( pDev ){
		ph7_value_to_string(pPath,&nDir);
#ifndef __WINNT__
		SyBlobNullAppend(&sPath);
		if( pVfs && pVfs->xChmod ){
			pVfs->xChmod((const char *)SyBlobData(&sPath),0600);
		}
#endif
		SetIOPrivateOpenedAs(pDev,ph7_value_to_string(pPath,0),nDir,"r+b",3);
		/* the end-of-run list names it only while it is OPEN (its close takes
		 * it off), and a closed struct is all a free ever reaches */
		pDev->bUnlinkOnClose = 1;
		PH7_StreamShutdownWatch(pCtx->pVm,pDev);
		ph7_result_resource(pCtx,pDev);
	}
	SyBlobRelease(&sDir);
	SyBlobRelease(&sPath);
	return PH7_OK;
}
/*
 * string get_current_user()
 *  Returns the name of the current working user.
 * Parameters
 *  None
 * Return
 *  Returns the name of the current working user.
 */
static int PH7_vfs_get_current_user(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vfs *pVfs;
	/* Point to the underlying vfs */
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xUsername == 0 ){
		SXUNUSED(nArg); /* cc warning */
		SXUNUSED(apArg);
		/* IO routine not implemented */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS",
			ph7_function_name(pCtx)
			);
		/* Set a dummy username */
		ph7_result_string(pCtx,"unknown",sizeof("unknown")-1);
		return PH7_OK;
	}
	/* Perform the requested operation */
	pVfs->xUsername(pCtx);
	return PH7_OK;
}
/*
 * int64 getmypid()
 *  Gets process ID.
 * Parameters
 *  None
 * Return
 *  Returns the process ID.
 */
static int PH7_vfs_getmypid(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_int64 nProcessId;
	ph7_vfs *pVfs;
	/* Point to the underlying vfs */
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xProcessId == 0 ){
		SXUNUSED(nArg); /* cc warning */
		SXUNUSED(apArg);
		/* IO routine not implemented,return -1 */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS",
			ph7_function_name(pCtx)
			);
		ph7_result_int(pCtx,-1);
		return PH7_OK;
	}
	/* Perform the requested operation */
	nProcessId = (ph7_int64)pVfs->xProcessId();
	/* Set the result */
	ph7_result_int64(pCtx,nProcessId);
	return PH7_OK;
}
/*
 * int getmyuid()
 *  Get user ID.
 * Parameters
 *  None
 * Return
 *  Returns the user ID.
 */
static int PH7_vfs_getmyuid(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vfs *pVfs;
	int nUid;
	/* Point to the underlying vfs */
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xUid == 0 ){
		SXUNUSED(nArg); /* cc warning */
		SXUNUSED(apArg);
		/* IO routine not implemented,return -1 */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS",
			ph7_function_name(pCtx)
			);
		ph7_result_int(pCtx,-1);
		return PH7_OK;
	}
	/* Perform the requested operation */
	nUid = pVfs->xUid();
	/* Set the result */
	ph7_result_int(pCtx,nUid);
	return PH7_OK;
}
/*
 * int getmygid()
 *  Get group ID.
 * Parameters
 *  None
 * Return
 *  Returns the group ID.
 */
static int PH7_vfs_getmygid(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vfs *pVfs;
	int nGid;
	/* Point to the underlying vfs */
	pVfs = (ph7_vfs *)ph7_context_user_data(pCtx);
	if( pVfs == 0 || pVfs->xGid == 0 ){
		SXUNUSED(nArg); /* cc warning */
		SXUNUSED(apArg);
		/* IO routine not implemented,return -1 */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"IO routine(%s) not implemented in the underlying VFS",
			ph7_function_name(pCtx)
			);
		ph7_result_int(pCtx,-1);
		return PH7_OK;
	}
	/* Perform the requested operation */
	nGid = pVfs->xGid();
	/* Set the result */
	ph7_result_int(pCtx,nGid);
	return PH7_OK;
}
#ifdef __WINNT__
#include <Windows.h>
#elif defined(__UNIXES__)
#include <sys/utsname.h>
#endif
/*
 * php's five uname FIELDS, filled once per call. php answers one of them for a
 * single-letter mode and all five, space-separated, for `a` -- and the ORDER of
 * that composite is `s n r v m`, the OS, the HOST, the release, the version and
 * the machine. This engine used to answer `s r v n m`, so the host name stood
 * in the version's place in every string a program logged.
 */
typedef struct vfs_uname_fields vfs_uname_fields;
struct vfs_uname_fields {
	const char *zSys;     /* 's' */
	const char *zNode;    /* 'n' */
	const char *zRel;     /* 'r' */
	const char *zVer;     /* 'v' */
	const char *zMachine; /* 'm' */
};
#if defined(__WINNT__)
/*
 * The product NAME php prints inside the version field. php reads the real
 * version through ntdll's RtlGetVersion (GetVersionEx() lies to any binary
 * without a compatibility manifest -- it answers 6.2 on Windows 10 and 11) and
 * names it from a table of its own. The rows below are the versions this port
 * targets and the only ones an oracle can be asked about; anything older
 * answers the bare "Windows" rather than a name nobody can verify.
 */
static const char * VfsWinProductName(unsigned long nMajor,unsigned long nMinor,
	unsigned long nBuild,int bWorkstation)
{
	if( nMajor == 10 && nMinor == 0 ){
		if( bWorkstation ){
			return nBuild >= 22000 ? "Windows 11" : "Windows 10";
		}
		if( nBuild >= 26100 ){
			return "Windows Server 2025";
		}
		if( nBuild >= 20348 ){
			return "Windows Server 2022";
		}
		if( nBuild >= 17763 ){
			return "Windows Server 2019";
		}
		return "Windows Server 2016";
	}
	return "Windows";
}
/*
 * The true OS version. RtlGetVersion is the only call that answers it for an
 * unmanifested binary, and it lives in ntdll rather than in an import library.
 */
static void VfsWinVersion(unsigned long *pnMajor,unsigned long *pnMinor,
	unsigned long *pnBuild,int *pbWorkstation)
{
	/* RTL_OSVERSIONINFOEXW's documented layout, declared here rather than
	 * taken from a header: the name only appears in some SDK versions, and
	 * nothing else in this file needs ntdll. */
	typedef struct vfs_rtl_osversion {
		ULONG dwOSVersionInfoSize;
		ULONG dwMajorVersion;
		ULONG dwMinorVersion;
		ULONG dwBuildNumber;
		ULONG dwPlatformId;
		WCHAR szCSDVersion[128];
		USHORT wServicePackMajor;
		USHORT wServicePackMinor;
		USHORT wSuiteMask;
		UCHAR wProductType;
		UCHAR wReserved;
	} vfs_rtl_osversion;
	typedef LONG (WINAPI *rtl_get_version)(vfs_rtl_osversion *);
	vfs_rtl_osversion sInfo;
	rtl_get_version xGet;
	HMODULE hNtdll;
	*pnMajor = 0;
	*pnMinor = 0;
	*pnBuild = 0;
	*pbWorkstation = 1;
	SyZero(&sInfo,(sxu32)sizeof(sInfo));
	sInfo.dwOSVersionInfoSize = (ULONG)sizeof(sInfo);
	hNtdll = GetModuleHandleA("ntdll.dll");
	if( hNtdll == 0 ){
		return;
	}
	xGet = (rtl_get_version)GetProcAddress(hNtdll,"RtlGetVersion");
	if( xGet == 0 || xGet(&sInfo) != 0 ){
		return;
	}
	*pnMajor = (unsigned long)sInfo.dwMajorVersion;
	*pnMinor = (unsigned long)sInfo.dwMinorVersion;
	*pnBuild = (unsigned long)sInfo.dwBuildNumber;
	/* VER_NT_WORKSTATION is 1; spelled out so the struct above needs no
	 * header of its own. */
	*pbWorkstation = (sInfo.wProductType == 1);
}
/* php's machine field: the NATIVE architecture, named the way php names it. */
static const char * VfsWinMachine(char *zBuf,int nBuf)
{
	SYSTEM_INFO sInfo;
	SyZero(&sInfo,(sxu32)sizeof(sInfo));
	GetNativeSystemInfo(&sInfo);
	switch( sInfo.wProcessorArchitecture ){
		case PROCESSOR_ARCHITECTURE_AMD64: return "AMD64";
		case PROCESSOR_ARCHITECTURE_ARM:   return "ARM";
#ifdef PROCESSOR_ARCHITECTURE_ARM64
		case PROCESSOR_ARCHITECTURE_ARM64: return "ARM64";
#endif
		case PROCESSOR_ARCHITECTURE_IA64:  return "IA64";
		case PROCESSOR_ARCHITECTURE_INTEL:
			SyBufferFormat(zBuf,(sxu32)nBuf,"i%u",(unsigned int)sInfo.dwProcessorType);
			return zBuf;
		default: break;
	}
	return "Unknown";
}
#endif /* __WINNT__ */
/*
 * string php_uname([ string $mode = "a" ])
 *  Returns information about the host operating system.
 * Parameters
 *  $mode
 *   ONE character out of `a m n r s v`; php refuses every other spelling with
 *   a ValueError, and refuses a longer or empty string with a different one.
 *    'a': the default -- all five fields in the sequence "s n r v m".
 *    's': operating system name.
 *    'n': host name.
 *    'r': release name.
 *    'v': version information.
 *    'm': machine type.
 * Return
 *  The requested field, or all five.
 */
static int PH7_vfs_ph7_uname(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	vfs_uname_fields sF;
	const char *zMode;
	int nMode = 1,c;
#if defined(__WINNT__)
	char zHost[256],zRel[32],zVer[128],zMach[32];
	unsigned long nMajor,nMinor,nBuild;
	int bWorkstation;
#elif defined(__UNIXES__)
	struct utsname sName;
#endif
	zMode = "a";
	if( nArg > 0 ){
		zMode = ph7_value_to_string(apArg[0],&nMode);
		if( nMode != 1 ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"php_uname(): Argument #1 ($mode) must be a single character");
		}
	}
	c = zMode[0];
	if( c != 'a' && c != 'm' && c != 'n' && c != 'r' && c != 's' && c != 'v' ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"php_uname(): Argument #1 ($mode) must be one of \"a\", \"m\", \"n\", \"r\", \"s\", or \"v\"");
	}
#if defined(__WINNT__)
	VfsWinVersion(&nMajor,&nMinor,&nBuild,&bWorkstation);
	zHost[0] = 0;
	{
		DWORD nName = (DWORD)sizeof(zHost);
		if( !GetComputerNameA(zHost,&nName) ){
			zHost[0] = 0;
		}
	}
	SyBufferFormat(zRel,(sxu32)sizeof(zRel),"%u.%u",
		(unsigned int)nMajor,(unsigned int)nMinor);
	SyBufferFormat(zVer,(sxu32)sizeof(zVer),"build %u (%s)",
		(unsigned int)nBuild,VfsWinProductName(nMajor,nMinor,nBuild,bWorkstation));
	/* php's own answer on Windows is the KERNEL's name and never the product's,
	 * which is what makes `php_uname('s')` the same three words on every
	 * Windows there is. */
	sF.zSys = "Windows NT";
	sF.zNode = zHost;
	sF.zRel = zRel;
	sF.zVer = zVer;
	sF.zMachine = VfsWinMachine(zMach,(int)sizeof(zMach));
#elif defined(__UNIXES__)
	if( uname(&sName) != 0 ){
		ph7_result_string(pCtx,"Unix",(int)sizeof("Unix")-1);
		return PH7_OK;
	}
	sF.zSys = sName.sysname;
	sF.zNode = sName.nodename;
	sF.zRel = sName.release;
	sF.zVer = sName.version;
	sF.zMachine = sName.machine;
#else
	sF.zSys = "Unknown";
	sF.zNode = "";
	sF.zRel = "";
	sF.zVer = "";
	sF.zMachine = "";
#endif
	switch( c ){
		case 's': ph7_result_string(pCtx,sF.zSys,-1); break;
		case 'n': ph7_result_string(pCtx,sF.zNode,-1); break;
		case 'r': ph7_result_string(pCtx,sF.zRel,-1); break;
		case 'v': ph7_result_string(pCtx,sF.zVer,-1); break;
		case 'm': ph7_result_string(pCtx,sF.zMachine,-1); break;
		default:
			ph7_result_string_format(pCtx,"%s %s %s %s %s",
				sF.zSys,sF.zNode,sF.zRel,sF.zVer,sF.zMachine);
			break;
	}
	return PH7_OK;
}
#endif /* PH7_DISABLE_BUILTIN_FUNC || PH7_DISABLE_DISK_IO */
/* NULL VFS [i.e: a no-op VFS]*/
#if defined(_MSC_VER)
static const ph7_vfs null_vfs = {
#else
static const ph7_vfs null_vfs __attribute__((unused)) = {
#endif
	"null_vfs",
	PH7_VFS_VERSION,
	0, /* int (*xChdir)(const char *) */
	0, /* int (*xChroot)(const char *); */
	0, /* int (*xGetcwd)(ph7_context *) */
	0, /* int (*xMkdir)(const char *,int,int) */
	0, /* int (*xRmdir)(const char *) */
	0, /* int (*xIsdir)(const char *) */
	0, /* int (*xRename)(const char *,const char *) */
	0, /*int (*xRealpath)(const char *,ph7_context *)*/
	0, /* int (*xSleep)(unsigned int) */
	0, /* int (*xUnlink)(const char *) */
	0, /* int (*xFileExists)(const char *) */
	0, /*int (*xChmod)(const char *,int)*/
	0, /*int (*xChown)(const char *,const char *)*/
	0, /*int (*xChgrp)(const char *,const char *)*/
	0, /* ph7_int64 (*xFreeSpace)(const char *) */
	0, /* ph7_int64 (*xTotalSpace)(const char *) */
	0, /* ph7_int64 (*xFileSize)(const char *) */
	0, /* ph7_int64 (*xFileAtime)(const char *) */
	0, /* ph7_int64 (*xFileMtime)(const char *) */
	0, /* ph7_int64 (*xFileCtime)(const char *) */
	0, /* int (*xStat)(const char *,ph7_value *,ph7_value *) */
	0, /* int (*xlStat)(const char *,ph7_value *,ph7_value *) */
	0, /* int (*xIsfile)(const char *) */
	0, /* int (*xIslink)(const char *) */
	0, /* int (*xReadable)(const char *) */
	0, /* int (*xWritable)(const char *) */
	0, /* int (*xExecutable)(const char *) */
	0, /* int (*xFiletype)(const char *,ph7_context *) */
	0, /* int (*xGetenv)(const char *,ph7_context *) */
	0, /* int (*xSetenv)(const char *,const char *) */
	0, /* int (*xTouch)(const char *,ph7_int64,ph7_int64) */
	0, /* int (*xMmap)(const char *,void **,ph7_int64 *) */
	0, /* void (*xUnmap)(void *,ph7_int64);  */
	0, /* int (*xLink)(const char *,const char *,int) */
	0, /* int (*xUmask)(int) */
	0, /* void (*xTempDir)(ph7_context *) */
	0, /* unsigned int (*xProcessId)(void) */
	0, /* int (*xUid)(void) */
	0, /* int (*xGid)(void) */
	0, /* void (*xUsername)(ph7_context *) */
	0, /* int (*xExec)(const char *,ph7_context *) */
	0, /* int (*xReadlink)(const char *,ph7_context *) */
	0, /* int (*xEnviron)(ph7_context *) */
	0, /* int (*xOwner)(const char *,const char *,ph7_int64,int) */
	0, /* int (*xTouchEx)(const char *,ph7_int64,ph7_int64,int) */
	0  /* int (*xFtok)(const char *,int,ph7_int64 *) */
};
/* Windows VFS implementation moved to vfs_win.c */
/* Unix VFS implementation moved to vfs_unix.c */
/*
 * Export the builtin vfs.
 * Return a pointer to the builtin vfs if available.
 * Otherwise return the null_vfs [i.e: a no-op vfs] instead.
 * Note:
 *  The built-in vfs is always available for Windows/UNIX systems.
 * Note:
 *  If the engine is compiled with the PH7_DISABLE_DISK_IO/PH7_DISABLE_BUILTIN_FUNC
 *  directives defined then this function return the null_vfs instead.
 */
PH7_PRIVATE const ph7_vfs * PH7_ExportBuiltinVfs(void)
{
#if !defined(PH7_DISABLE_BUILTIN_FUNC) || !defined(PH7_DISABLE_DISK_IO)
#ifdef PH7_DISABLE_DISK_IO
	return &null_vfs;
#else
#ifdef __WINNT__
	return &sWinVfs;
#elif defined(__UNIXES__)
	return &sUnixVfs;
#else
	return &null_vfs;
#endif /* __WINNT__/__UNIXES__ */
#endif /*PH7_DISABLE_DISK_IO*/
#else
	return &null_vfs;
#endif /* PH7_DISABLE_BUILTIN_FUNC || PH7_DISABLE_DISK_IO */
}
/*
 * Export the IO routines defined above and the built-in IO streams
 * [i.e: file://,php://].
 * Note:
 *  If the engine is compiled with the PH7_DISABLE_BUILTIN_FUNC directive
 *  defined then this function is a no-op.
 */
PH7_PRIVATE sxi32 PH7_RegisterIORoutine(ph7_vm *pVm)
{
	/*
	 * Disk I/O routines are independent of PH7_DISABLE_BUILTIN_FUNC.
	 * Register them unless PH7_DISABLE_DISK_IO is explicitly defined.
	 */
#ifndef PH7_DISABLE_DISK_IO
	/* VFS: disk I/O related functions */
	static const ph7_builtin_func aVfsDiskFunc[] = {
		{"chdir",   PH7_vfs_chdir   },
#ifndef __WINNT__
		/* php declares chroot() on POSIX only — there is no such call on Windows,
		 * so `function_exists('chroot')` is FALSE there and the name is free for a
		 * script to define. PHL used to declare it on both and answer a
		 * "not implemented in the underlying VFS" warning + false on Windows,
		 * which is a different thing from php's undefined function. (chown/chgrp/
		 * link/symlink/readlink stay: php declares all five on Windows.) */
		{"chroot",  PH7_vfs_chroot  },
#endif
		{"getcwd",  PH7_vfs_getcwd  },
		{"rmdir",   PH7_vfs_rmdir   },
		{"is_dir",  PH7_vfs_is_dir  },
		{"mkdir",   PH7_vfs_mkdir   },
		{"rename",  PH7_vfs_rename  },
		{"realpath",PH7_vfs_realpath},
		/* php's own resolver, and the question include/require answer silently:
		 * it walks the same include_path in the same order, so it belongs beside
		 * realpath() rather than with the stream builtins. */
		{"stream_resolve_include_path",PH7_vfs_stream_resolve_include_path},
		{"sleep",   PH7_vfs_sleep   },
		{"usleep",  PH7_vfs_usleep  },
		{"time_nanosleep", PH7_vfs_time_nanosleep },
		{"unlink",  PH7_vfs_unlink  },
		{"chmod",   PH7_vfs_chmod   },
		{"chown",   PH7_vfs_chown   },
		{"chgrp",   PH7_vfs_chgrp   },
#ifndef __WINNT__
		/* HAVE_LCHOWN: php declares the link pair on POSIX only. */
		{"lchown",  PH7_vfs_lchown  },
		{"lchgrp",  PH7_vfs_lchgrp  },
#endif
		{"disk_free_space",PH7_vfs_disk_free_space  },
		{"diskfreespace",  PH7_vfs_disk_free_space  },
		{"disk_total_space",PH7_vfs_disk_total_space},
		{"file_exists", PH7_vfs_file_exists },
		{"filesize",    PH7_vfs_file_size   },
		{"fileatime",   PH7_vfs_file_atime  },
		{"filemtime",   PH7_vfs_file_mtime  },
		{"filectime",   PH7_vfs_file_ctime  },
		{"is_file",     PH7_vfs_is_file  },
		{"is_link",     PH7_vfs_is_link  },
		{"is_readable", PH7_vfs_is_readable   },
		{"is_writable", PH7_vfs_is_writable   },
		/* php's own alias, spelled the other way; the diagnostics every
		 * builtin raises name the INVOKED name, so the one routine serves
		 * both. */
		{"is_writeable",PH7_vfs_is_writable   },
		{"is_executable",PH7_vfs_is_executable},
		{"filetype",    PH7_vfs_filetype },
		{"stat",        PH7_vfs_stat     },
		{"lstat",       PH7_vfs_lstat    },
		{"fileowner",   PH7_vfs_file_owner},
		{"filegroup",   PH7_vfs_file_group},
		{"fileinode",   PH7_vfs_file_inode},
		{"fileperms",   PH7_vfs_file_perms},
		{"getenv",      PH7_vfs_getenv   },
		{"putenv",      PH7_vfs_putenv   },
		{"touch",       PH7_vfs_touch    },
		{"clearstatcache", PH7_vfs_clearstatcache },
		{"link",        PH7_vfs_link     },
		{"symlink",     PH7_vfs_symlink  },
		{"readlink",    PH7_vfs_readlink },
		{"linkinfo",    PH7_vfs_linkinfo },
		{"umask",       PH7_vfs_umask    },
		{"ftok",        PH7_vfs_ftok     },
		{"sys_get_temp_dir", PH7_vfs_sys_get_temp_dir },
		{"tmpfile",          PH7_vfs_tmpfile },
		{"tempnam",          PH7_vfs_tempnam },
		{"glob",             PH7_builtin_glob },
		{"is_uploaded_file", PH7_vfs_is_uploaded_file },
		{"move_uploaded_file", PH7_vfs_is_uploaded_file },
		{"get_current_user", PH7_vfs_get_current_user },
		{"getmypid",    PH7_vfs_getmypid },
		{"getmyinode",  PH7_vfs_getmyinode },
		{"realpath_cache_size", PH7_vfs_realpath_cache_size },
		{"dl",          PH7_vfs_dl },
		{"realpath_cache_get",  PH7_vfs_realpath_cache_get },
		{"getlastmod",  PH7_vfs_getlastmod },
		{"getmyuid",    PH7_vfs_getmyuid },
		{"getmygid",    PH7_vfs_getmygid },
		{"php_uname",   PH7_vfs_ph7_uname}
	};
	/* IO stream / file operation functions (disk-related)
	 * md5_file/sha1_file are controlled only by PH7_DISABLE_HASH_FUNC.
	 */
	static const ph7_builtin_func aIOFunc[] = {
		{"ftruncate", PH7_builtin_ftruncate },
		{"fseek",     PH7_builtin_fseek  },
		{"ftell",     PH7_builtin_ftell  },
		{"rewind",    PH7_builtin_rewind },
		{"fflush",    PH7_builtin_fflush },
		{"fsync",     PH7_builtin_fsync },
		{"fdatasync", PH7_builtin_fsync },
		{"feof",      PH7_builtin_feof   },
		{"fgetc",     PH7_builtin_fgetc  },
		{"fgets",     PH7_builtin_fgets  },
		{"fscanf",    PH7_builtin_fscanf },
		{"stream_get_line", PH7_builtin_stream_get_line },
		{"fread",     PH7_builtin_fread  },
		{"fgetcsv",   PH7_builtin_fgetcsv},
		{"readdir",   PH7_builtin_readdir},
		{"rewinddir", PH7_builtin_rewinddir },
		{"closedir",  PH7_builtin_closedir},
		{"opendir",   PH7_builtin_opendir },
		/* php's dir() lives with opendir(), which is what it calls and what its
		 * failure warning is worded by. Registering it here also means the TINY
		 * build drops BOTH: the prelude copy was defined there and fataled on
		 * "Call to undefined function opendir()" the moment it was called. */
		{"dir",       PH7_builtin_dir },
		{"readfile",  PH7_builtin_readfile},
		{"file_get_contents", PH7_builtin_file_get_contents},
		{"get_meta_tags", PH7_builtin_get_meta_tags},
		{"file_put_contents", PH7_builtin_file_put_contents},
		{"file",      PH7_builtin_file   },
		{"copy",      PH7_builtin_copy   },
		{"fstat",     PH7_builtin_fstat  },
		{"stream_isatty", PH7_builtin_stream_isatty },
		{"fwrite",    PH7_builtin_fwrite },
		{"fputs",     PH7_builtin_fwrite },
		{"flock",     PH7_builtin_flock  },
		{"fclose",    PH7_builtin_fclose },
		{"fopen",     PH7_builtin_fopen  },
		{"stream_get_contents",  PH7_builtin_stream_get_contents },
		{"stream_get_wrappers",  PH7_builtin_stream_get_wrappers },
		{"stream_get_meta_data", PH7_builtin_stream_get_meta_data },
		/* php's own alias, kept from the days sockets had a separate API. */
		{"socket_get_status",    PH7_builtin_stream_get_meta_data },
		{"stream_set_blocking",  PH7_builtin_stream_set_blocking },
		{"socket_set_blocking",  PH7_builtin_stream_set_blocking },
		{"stream_set_timeout",   PH7_builtin_stream_set_timeout },
		{"socket_set_timeout",   PH7_builtin_stream_set_timeout },
		{"stream_set_chunk_size",PH7_builtin_stream_set_chunk_size },
		{"stream_set_read_buffer",  PH7_builtin_stream_set_read_buffer },
		{"stream_set_write_buffer", PH7_builtin_stream_set_write_buffer },
		{"set_file_buffer",         PH7_builtin_stream_set_write_buffer },
		{"stream_supports_lock", PH7_builtin_stream_supports_lock },
		{"stream_is_local",      PH7_builtin_stream_is_local },
		{"stream_copy_to_stream",PH7_builtin_stream_copy_to_stream },
		{"stream_get_transports",PH7_builtin_stream_get_transports },
		/* Not under PH7_ENABLE_NET: a script selects over FILES and pipes in a
		 * build with no networking at all. */
		{"stream_select",        PH7_builtin_stream_select },
		{"stream_context_create",PH7_builtin_stream_context_create },
		{"stream_context_get_options",PH7_builtin_stream_context_get_options },
		{"stream_context_set_option", PH7_builtin_stream_context_set_option },
		{"stream_context_set_options",PH7_builtin_stream_context_set_options },
		{"stream_context_get_params", PH7_builtin_stream_context_get_params },
		{"stream_context_set_params", PH7_builtin_stream_context_set_params },
		{"stream_context_get_default",PH7_builtin_stream_context_get_default },
		{"stream_context_set_default",PH7_builtin_stream_context_set_default },
		{"stream_wrapper_register",   PH7_builtin_stream_wrapper_register },
		{"stream_register_wrapper",   PH7_builtin_stream_wrapper_register },
		{"stream_wrapper_unregister", PH7_builtin_stream_wrapper_unregister },
		{"stream_wrapper_restore",    PH7_builtin_stream_wrapper_restore },
		{"stream_filter_append",  PH7_builtin_stream_filter_append },
		{"stream_filter_prepend", PH7_builtin_stream_filter_prepend },
		{"stream_filter_remove",  PH7_builtin_stream_filter_remove },
		{"stream_get_filters",    PH7_builtin_stream_get_filters },
		{"stream_filter_register",PH7_builtin_stream_filter_register },
		{"stream_bucket_make_writeable", PH7_builtin_stream_bucket_make_writeable },
		{"stream_bucket_append",  PH7_builtin_stream_bucket_append },
		{"stream_bucket_prepend", PH7_builtin_stream_bucket_prepend },
		{"stream_bucket_new",     PH7_builtin_stream_bucket_new },
#ifdef PH7_ENABLE_NET
		{"fsockopen",  PH7_builtin_fsockopen },
		{"pfsockopen", PH7_builtin_fsockopen },
		{"stream_socket_client", PH7_builtin_fsockopen },
		{"stream_socket_enable_crypto", PH7_builtin_stream_socket_enable_crypto },
		{"stream_socket_server", PH7_builtin_stream_socket_server },
		{"stream_socket_accept", PH7_builtin_stream_socket_accept },
		{"stream_socket_get_name", PH7_builtin_stream_socket_get_name },
		{"stream_socket_pair",   PH7_builtin_stream_socket_pair },
		{"stream_socket_shutdown", PH7_builtin_stream_socket_shutdown },
		{"stream_socket_recvfrom", PH7_builtin_stream_socket_recvfrom },
		{"stream_socket_sendto",   PH7_builtin_stream_socket_sendto },
		/* The address converters and the host name: php's ext/standard
		 * network trio, which sits with the socket family here because the
		 * last of the three is an OS call the others share a build flag with. */
		{"inet_pton",  PH7_builtin_inet_pton },
		{"inet_ntop",  PH7_builtin_inet_ntop },
		{"gethostname",PH7_builtin_gethostname },
		{"gethostbyaddr",  PH7_builtin_gethostbyaddr },
		{"gethostbyname",  PH7_builtin_gethostbyname },
		{"gethostbynamel", PH7_builtin_gethostbynamel },
		/* the DNS record pair, with php's two aliases */
		{"checkdnsrr",       PH7_builtin_checkdnsrr },
		{"dns_check_record", PH7_builtin_checkdnsrr },
		{"getmxrr",          PH7_builtin_getmxrr },
		{"dns_get_mx",       PH7_builtin_getmxrr },
		{"dns_get_record",   PH7_builtin_dns_get_record },
		{"net_get_interfaces", PH7_builtin_net_get_interfaces },
		{"getservbyname",    PH7_builtin_getservbyname },
		{"getservbyport",    PH7_builtin_getservbyport },
		{"getprotobyname",   PH7_builtin_getprotobyname },
		{"getprotobynumber", PH7_builtin_getprotobynumber },
#endif
		{"popen",     PH7_builtin_popen  },
		{"mail",      PH7_builtin_mail   },
		{"proc_open",      PH7_builtin_proc_open      },
		{"proc_close",     PH7_builtin_proc_close     },
		{"proc_terminate", PH7_builtin_proc_terminate },
		{"proc_get_status",PH7_builtin_proc_get_status},
		{"proc_nice",      PH7_builtin_proc_nice      },
		{"shell_exec", PH7_builtin_shell_exec },
		{"exec",       PH7_builtin_exec     },
		{"system",     PH7_builtin_system   },
		{"passthru",   PH7_builtin_passthru },
		/* The shell-escaping pair lives with the command runners it exists to
		 * feed: a build without process execution has nothing to escape for. */
		{"escapeshellarg", PH7_builtin_escapeshellarg },
		{"escapeshellcmd", PH7_builtin_escapeshellcmd },
		{"pclose",    PH7_builtin_pclose },
		{"fpassthru", PH7_builtin_fpassthru },
		{"fputcsv",   PH7_builtin_fputcsv },
		{"fprintf",   PH7_builtin_fprintf },
#if !defined(PH7_DISABLE_HASH_FUNC)
		{"md5_file",  PH7_builtin_md5_file},
		{"sha1_file", PH7_builtin_sha1_file},
		/* The hash extension's file readers live with the disk table for the
		 * same reason md5_file does: without disk IO there is nothing to read. */
		{"hash_file",          PH7_builtin_hash_file },
		{"hash_hmac_file",     PH7_builtin_hash_hmac_file },
		{"hash_update_file",   PH7_builtin_hash_update_file },
		{"hash_update_stream", PH7_builtin_hash_update_stream },
#endif /* PH7_DISABLE_HASH_FUNC */
		{"parse_ini_file", PH7_builtin_parse_ini_file},
		{"vfprintf",  PH7_builtin_vfprintf},
#ifdef PH7_ENABLE_ZLIB
		/* ext/zlib's handle verbs, beside the stream functions they ARE: php
		 * registers each as an alias of the one above it, which is why
		 * gzread() works on a plain fopen() handle and fread() works on a
		 * gzopen() one. Their own signature rows word their diagnostics.
		 * The rest of the extension registers itself (PH7_ZlibFuncTable). */
		{"gzread",     PH7_builtin_fread  },
		{"gzwrite",    PH7_builtin_fwrite },
		{"gzputs",     PH7_builtin_fwrite },
		{"gzgets",     PH7_builtin_fgets  },
		{"gzgetc",     PH7_builtin_fgetc  },
		{"gzeof",      PH7_builtin_feof   },
		{"gzclose",    PH7_builtin_fclose },
		{"gzseek",     PH7_builtin_fseek  },
		{"gztell",     PH7_builtin_ftell  },
		{"gzrewind",   PH7_builtin_rewind },
		{"gzpassthru", PH7_builtin_fpassthru }
#endif /* PH7_ENABLE_ZLIB */
	};
	const ph7_io_stream *pFileStream = 0;
	sxu32 n = 0;
	/* Register disk-related functions */
	for( n = 0 ; n < SX_ARRAYSIZE(aVfsDiskFunc) ; ++n ){
		ph7_create_function(&(*pVm),aVfsDiskFunc[n].zName,aVfsDiskFunc[n].xFunc,(void *)pVm->pEngine->pVfs);
	}
	for( n = 0 ; n < SX_ARRAYSIZE(aIOFunc) ; ++n ){
		ph7_create_function(&(*pVm),aIOFunc[n].zName,aIOFunc[n].xFunc,pVm);
	}
#else
	SXUNUSED(pVm);
#endif /* PH7_DISABLE_DISK_IO */

	/*
	 * Register non-disk helper builtins only when PH7_DISABLE_BUILTIN_FUNC
	 * is not set (preserve previous behavior for those helpers).
	 */
#ifndef PH7_DISABLE_BUILTIN_FUNC
	static const ph7_builtin_func aVfsHelperFunc[] = {
		/* Path processing */
		{"dirname",     PH7_builtin_dirname  },
		{"basename",    PH7_builtin_basename },
		{"pathinfo",    PH7_builtin_pathinfo },
		{"fnmatch",     PH7_builtin_fnmatch  }
	};
	for( n = 0 ; n < SX_ARRAYSIZE(aVfsHelperFunc) ; ++n ){
		ph7_create_function(&(*pVm),aVfsHelperFunc[n].zName,aVfsHelperFunc[n].xFunc,pVm);
	}
	/* The three names a script asks an http:// exchange about. */
	PH7_HttpInstallFuncs(&(*pVm));
#endif /* PH7_DISABLE_BUILTIN_FUNC */

	/* Install streams if disk I/O is enabled */
#ifndef PH7_DISABLE_DISK_IO
#ifdef __WINNT__
	pFileStream = &sWinFileStream;
#elif defined(__UNIXES__)
	pFileStream = &sUnixFileStream;
#endif
	/* Install the php:// stream */
	ph7_vm_config(pVm,PH7_VM_CONFIG_IO_STREAM,&sPHP_Stream);
#ifdef PH7_ENABLE_ZLIB
	/* compress.zlib:// -- the same device gzopen() opens directly. */
	ph7_vm_config(pVm,PH7_VM_CONFIG_IO_STREAM,&sZLIB_Stream);
#endif
#ifndef PH7_DISABLE_BUILTIN_FUNC
	/* phar:// -- what an archive's own entries are read through. */
	ph7_vm_config(pVm,PH7_VM_CONFIG_IO_STREAM,&sPHAR_Stream);
#endif
	ph7_vm_config(pVm,PH7_VM_CONFIG_IO_STREAM,&sDATA_Stream);
#ifndef PH7_DISABLE_BUILTIN_FUNC
	/* glob:// lives beside the pattern matcher it drives, so it is only in the
	 * build when that is. */
	ph7_vm_config(pVm,PH7_VM_CONFIG_IO_STREAM,&sGLOB_Stream);
#endif
#ifdef PH7_ENABLE_NET
	ph7_vm_config(pVm,PH7_VM_CONFIG_IO_STREAM,&sTCP_Stream);
	/* php's one built-in protocol wrapper. It speaks over the same sockets
	 * tcp:// hands out, so it is in the build exactly when they are. */
	ph7_vm_config(pVm,PH7_VM_CONFIG_IO_STREAM,&sHTTP_Stream);
#ifdef PH7_ENABLE_OPENSSL
	/* ... and the same wrapper over TLS, which php registers exactly when its
	 * ssl:// transport is in the build. */
	ph7_vm_config(pVm,PH7_VM_CONFIG_IO_STREAM,&sHTTPS_Stream);
#endif
#endif
	if( pFileStream ){
		/* Install the file:// stream */
		ph7_vm_config(pVm,PH7_VM_CONFIG_IO_STREAM,pFileStream);
	}
#if defined(PH7_ENABLE_ZLIB) && !defined(PH7_DISABLE_BUILTIN_FUNC)
	/* zip:// -- an OPENER and nothing else, exactly as php's is: no url_stat,
	 * so `file_exists('zip://…')` is false, and no directory door, so an
	 * archive can only be listed through ZipArchive. It goes on LAST because
	 * php registers it last and `stream_get_wrappers()` answers in that
	 * order. */
	ph7_vm_config(pVm,PH7_VM_CONFIG_IO_STREAM,&sZIP_Stream);
#endif
#endif /* PH7_DISABLE_DISK_IO */

	return SXRET_OK;
}
