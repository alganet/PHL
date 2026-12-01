/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
#ifdef __WINNT__
/*
 * Windows VFS implementation for the PH7 engine.
 * Status:
 *    Stable.
 */
/* What follows here is code that is specific to windows systems. */
#include <Windows.h>
#include <stdio.h> /* For popen/pclose pipe stream support */
#include <io.h>    /* For _open_osfhandle, _close */
#include <fcntl.h> /* For _O_RDONLY, _O_WRONLY, _O_TEXT */
#include <sys/stat.h> /* For _wchmod and the _S_IREAD/_S_IWRITE mode bits */
#include <errno.h> /* For mapping GetLastError() to a POSIX errno */
#include <winioctl.h> /* FSCTL_GET_REPARSE_POINT, for lstat() of a symbolic link */
/* SPDX-SnippetBegin */
/* SPDX-SnippetCopyrightText: D. Richard Hipp and the SQLite authors <https://sqlite.org/> */
/* SPDX-License-Identifier: blessing */
/*
** Convert a UTF-8 string to microsoft unicode (UTF-16?).
**
** Space to hold the returned string is obtained from HeapAlloc().
** Taken from the sqlite3 source tree
** status: Public Domain
*/
static WCHAR *utf8ToUnicode(const char *zFilename){
  int nChar;
  WCHAR *zWideFilename;

  nChar = MultiByteToWideChar(CP_UTF8, 0, zFilename, -1, 0, 0);
  zWideFilename = (WCHAR *)HeapAlloc(GetProcessHeap(),0,nChar*sizeof(zWideFilename[0]));
  if( zWideFilename == 0 ){
 	return 0;
  }
  nChar = MultiByteToWideChar(CP_UTF8, 0, zFilename, -1, zWideFilename, nChar);
  if( nChar==0 ){
    HeapFree(GetProcessHeap(),0,zWideFilename);
    return 0;
  }
  return zWideFilename;
}
/*
** Convert a UTF-8 filename into whatever form the underlying
** operating system wants filenames in.Space to hold the result
** is obtained from HeapAlloc() and must be freed by the calling
** function.
** Taken from the sqlite3 source tree
** status: Public Domain
*/
static void *convertUtf8Filename(const char *zFilename){
  void *zConverted;
  zConverted = utf8ToUnicode(zFilename);
  return zConverted;
}
/*
** Convert microsoft unicode to UTF-8.  Space to hold the returned string is
** obtained from HeapAlloc().
** Taken from the sqlite3 source tree
** status: Public Domain
*/
static char *unicodeToUtf8(const WCHAR *zWideFilename){
  char *zFilename;
  int nByte;

  nByte = WideCharToMultiByte(CP_UTF8, 0, zWideFilename, -1, 0, 0, 0, 0);
  zFilename = (char *)HeapAlloc(GetProcessHeap(),0,nByte);
  if( zFilename == 0 ){
  	return 0;
  }
  nByte = WideCharToMultiByte(CP_UTF8, 0, zWideFilename, -1, zFilename, nByte,0, 0);
  if( nByte == 0 ){
    HeapFree(GetProcessHeap(),0,zFilename);
    return 0;
  }
  return zFilename;
}
/* SPDX-SnippetEnd */
/*
 * Map the most recent Win32 error to a POSIX errno, so the shared IO-failure
 * reporting (which formats strerror(errno), php-style) yields real text on
 * Windows -- the Win32 API sets GetLastError() rather than errno. Call this right
 * after the failing API, before any HeapFree/CloseHandle that could reset it.
 *
 * The table is php's own (win32/winutil.c, php_win32_code_to_errno), entry for
 * entry, and so is the answer for a code it does not list: EINVAL. The five-case
 * switch this replaces sent everything else to EIO, so rmdir() of a FILE said
 * "Input/output error" where php says "Not a directory" (ERROR_DIRECTORY).
 */
#ifndef ECURDIR
# define ECURDIR EACCES /* php's own (win32/winutil.h) */
#endif
static const struct { DWORD dwErr; int iErrno; } aWinErrno[] = {
	{ ERROR_INVALID_FUNCTION, EINVAL },
	{ ERROR_FILE_NOT_FOUND, ENOENT },
	{ ERROR_PATH_NOT_FOUND, ENOENT },
	{ ERROR_TOO_MANY_OPEN_FILES, EMFILE },
	{ ERROR_ACCESS_DENIED, EACCES },
	{ ERROR_INVALID_HANDLE, EBADF },
	{ ERROR_ARENA_TRASHED, ENOMEM },
	{ ERROR_NOT_ENOUGH_MEMORY, ENOMEM },
	{ ERROR_INVALID_BLOCK, ENOMEM },
	{ ERROR_BAD_ENVIRONMENT, E2BIG },
	{ ERROR_BAD_FORMAT, ENOEXEC },
	{ ERROR_INVALID_ACCESS, EINVAL },
	{ ERROR_INVALID_DATA, EINVAL },
	{ ERROR_OUTOFMEMORY, ENOMEM },
	{ ERROR_INVALID_DRIVE, ENOENT },
	{ ERROR_CURRENT_DIRECTORY, ECURDIR },
	{ ERROR_NOT_SAME_DEVICE, EXDEV },
	{ ERROR_NO_MORE_FILES, ENOENT },
	{ ERROR_WRITE_PROTECT, EROFS },
	{ ERROR_BAD_UNIT, ENXIO },
	{ ERROR_NOT_READY, EBUSY },
	{ ERROR_BAD_COMMAND, EIO },
	{ ERROR_CRC, EIO },
	{ ERROR_BAD_LENGTH, EIO },
	{ ERROR_SEEK, EIO },
	{ ERROR_NOT_DOS_DISK, EIO },
	{ ERROR_SECTOR_NOT_FOUND, ENXIO },
	{ ERROR_OUT_OF_PAPER, EBUSY },
	{ ERROR_WRITE_FAULT, EIO },
	{ ERROR_READ_FAULT, EIO },
	{ ERROR_GEN_FAILURE, EIO },
	{ ERROR_SHARING_VIOLATION, EAGAIN },
	{ ERROR_LOCK_VIOLATION, EACCES },
	{ ERROR_WRONG_DISK, ENXIO },
	{ ERROR_SHARING_BUFFER_EXCEEDED, ENFILE },
	{ ERROR_HANDLE_EOF, EINVAL },
	{ ERROR_HANDLE_DISK_FULL, ENOSPC },
	{ ERROR_NOT_SUPPORTED, ENOSYS },
	{ ERROR_BAD_NETPATH, ENOENT },
	{ ERROR_NETWORK_ACCESS_DENIED, EACCES },
	{ ERROR_BAD_NET_NAME, ENOENT },
	{ ERROR_FILE_EXISTS, EEXIST },
	{ ERROR_CANNOT_MAKE, EACCES },
	{ ERROR_FAIL_I24, EACCES },
	{ ERROR_INVALID_PARAMETER, EINVAL },
	{ ERROR_NO_PROC_SLOTS, EAGAIN },
	{ ERROR_DRIVE_LOCKED, EACCES },
	{ ERROR_BROKEN_PIPE, EPIPE },
	{ ERROR_BUFFER_OVERFLOW, ENAMETOOLONG },
	{ ERROR_DISK_FULL, ENOSPC },
	{ ERROR_INVALID_TARGET_HANDLE, EBADF },
	{ ERROR_INSUFFICIENT_BUFFER, ERANGE },
	{ ERROR_INVALID_NAME, ENOENT },
	{ ERROR_INVALID_HANDLE, EINVAL },
	{ ERROR_MOD_NOT_FOUND, ENOENT },
	{ ERROR_PROC_NOT_FOUND, ENOENT },
	{ ERROR_WAIT_NO_CHILDREN, ECHILD },
	{ ERROR_CHILD_NOT_COMPLETE, ECHILD },
	{ ERROR_DIRECT_ACCESS_HANDLE, EBADF },
	{ ERROR_NEGATIVE_SEEK, EINVAL },
	{ ERROR_SEEK_ON_DEVICE, EACCES },
	{ ERROR_DIR_NOT_EMPTY, ENOTEMPTY },
	{ ERROR_NOT_LOCKED, EACCES },
	{ ERROR_BAD_PATHNAME, ENOENT },
	{ ERROR_MAX_THRDS_REACHED, EAGAIN },
	{ ERROR_LOCK_FAILED, EACCES },
	{ ERROR_ALREADY_EXISTS, EEXIST },
	{ ERROR_FILENAME_EXCED_RANGE, ENAMETOOLONG },
	{ ERROR_NESTING_NOT_ALLOWED, EAGAIN },
	{ ERROR_DIRECTORY, ENOTDIR },
	{ ERROR_DIRECTORY_NOT_SUPPORTED, EISDIR },
	{ ERROR_IO_INCOMPLETE, EAGAIN },
	{ ERROR_IO_PENDING, EAGAIN },
	{ ERROR_INVALID_FLAGS, EINVAL },
	{ ERROR_NO_UNICODE_TRANSLATION, EINVAL },
	{ ERROR_NOT_FOUND, ENOENT },
	{ ERROR_USER_MAPPED_FILE, EACCES },
	{ ERROR_PRIVILEGE_NOT_HELD, EACCES },
	{ ERROR_NOT_ENOUGH_QUOTA, ENOMEM },
	{ ERROR_ABANDONED_WAIT_0, EIO },
	{ ERROR_SYMLINK_NOT_SUPPORTED, EINVAL },
	{ ERROR_NOT_A_REPARSE_POINT, EINVAL },
};
static int WinErrnoOf(DWORD dwErr)
{
	sxu32 n;
	for( n = 0 ; n < SX_ARRAYSIZE(aWinErrno) ; ++n ){
		if( aWinErrno[n].dwErr == dwErr ){
			return aWinErrno[n].iErrno;
		}
	}
	return EINVAL;
}
static void WinVfsMapErrno(void)
{
	errno = WinErrnoOf(GetLastError());
}
/* php's file:// is the default local-file wrapper: a stat-family builtin given
 * "file://[authority]/path" acts on the plain path. On Windows php also accepts
 * a drive path after the scheme, so strip "file://", an optional "localhost"
 * authority, and a slash sitting in front of a "X:" drive (file:///C:/x). The
 * native calls do not understand the scheme; anything unrecognised is returned
 * intact so the call fails exactly as php does. */
static const char * WinVfsLocalPath(const char *zPath)
{
	/* The engine's one file:// strip, drive rule included. */
	return PH7_VmFileUrlLocalPath(zPath);
}
/* int (*xchdir)(const char *) */
static int WinVfs_chdir(const char *zPath)
{
	void * pConverted;
	BOOL rc;
	pConverted = convertUtf8Filename(zPath);
	if( pConverted == 0 ){
		return -1;
	}
	rc = SetCurrentDirectoryW((LPCWSTR)pConverted);
	if( !rc ){ WinVfsMapErrno(); }
	HeapFree(GetProcessHeap(),0,pConverted);
	return rc ? PH7_OK : -1;
}
/* int (*xGetcwd)(ph7_context *) */
static int WinVfs_getcwd(ph7_context *pCtx)
{
	WCHAR zDir[2048];
	char *zConverted;
	DWORD rc;
	/* Get the current directory */
	rc = GetCurrentDirectoryW(sizeof(zDir),zDir);
	if( rc < 1 ){
		return -1;
	}
	zConverted = unicodeToUtf8(zDir);
	if( zConverted == 0 ){
		return -1;
	}
	ph7_result_string(pCtx,zConverted,-1/*Compute length automatically*/); /* Will make it's own copy */
	HeapFree(GetProcessHeap(),0,zConverted);
	return PH7_OK;
}
/* int (*xMkdir)(const char *,int,int)
 * ONE level. php builds a tree in the WRAPPER rather than in the syscall, and so
 * does PHL now (VfsMkdirRecursive in vfs.c), so `recursive` never arrives set. */
/*
 * php's win32 path screen (PHP_WIN32_IOUTIL_PATH_IS_OK_W): a path ending in a
 * space, or in a dot that does not follow a separator or another dot, is
 * refused with ERROR_ACCESS_DENIED -- "Permission denied" -- before Windows is
 * asked, because Windows would quietly drop the character and act on another
 * name. Every OPEN and every change php's ioutil makes runs it; the stat-based
 * questions (file_exists(), is_file(), filesize()...) do not, and still answer
 * for the trimmed name.
 */
static int WinVfsPathOk(const char *zPath)
{
	sxu32 n = SyStrlen(zPath);
	if( n >= 1 && zPath[n-1] == ' ' ){
		return 0;
	}
	if( n > 1 && zPath[n-1] == '.' && zPath[n-2] != '\\' && zPath[n-2] != '/' && zPath[n-2] != '.' ){
		return 0;
	}
	return 1;
}
static int WinVfs_mkdir(const char *zPath,int mode,int recursive)
{
	void * pConverted;
	BOOL rc;
	if( !WinVfsPathOk(zPath) ){
		errno = EACCES;
		return -1;
	}
	pConverted = convertUtf8Filename(zPath);
	if( pConverted == 0 ){
		errno = ENOMEM;
		return -1;
	}
	mode= 0; /* MSVC warning */
	recursive = 0;
	rc = CreateDirectoryW((LPCWSTR)pConverted,0);
	if( !rc ){ WinVfsMapErrno(); }
	HeapFree(GetProcessHeap(),0,pConverted);
	return rc ? PH7_OK : -1;
}
/* int (*xRmdir)(const char *) */
static int WinVfs_rmdir(const char *zPath)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	void * pConverted;
	BOOL rc;
	sxu32 nPath = SyStrlen(zPath);
	if( nPath > 0 && (zPath[0] == ' ' || zPath[nPath-1] == ' ') ){
		/* php's plain-file rmdir screens a leading or trailing space first
		 * (php_win32_check_trailing_space) and calls it ENOENT */
		errno = ENOENT;
		return -1;
	}
	if( !WinVfsPathOk(zPath) ){
		errno = EACCES;
		return -1;
	}
	pConverted = convertUtf8Filename(zPath);
	if( pConverted == 0 ){
		return -1;
	}
	rc = RemoveDirectoryW((LPCWSTR)pConverted);
	if( !rc ){ WinVfsMapErrno(); }
	HeapFree(GetProcessHeap(),0,pConverted);
	return rc ? PH7_OK : -1;
}
/* int (*xIsdir)(const char *) */
static int WinVfs_isdir(const char *zPath)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	zPath = WinVfsLocalPath(zPath);
	void * pConverted;
	DWORD dwAttr;
	pConverted = convertUtf8Filename(zPath);
	if( pConverted == 0 ){
		return -1;
	}
	dwAttr = GetFileAttributesW((LPCWSTR)pConverted);
	HeapFree(GetProcessHeap(),0,pConverted);
	if( dwAttr == INVALID_FILE_ATTRIBUTES ){
		return -1;
	}
	return (dwAttr & FILE_ATTRIBUTE_DIRECTORY) ? PH7_OK : -1;
}
/* The Win32 code the last failed rename() stopped on, for php's two-path warning. */
static DWORD dwRenameErr = 0;
/*
 * php_win32_docref2_from_error()'s text for the last failed rename(): the system
 * message with its trailing line breaks and period stripped (no further cut, unlike
 * the one-path opendir() text above). 0 when there is nothing to say.
 */
PH7_PRIVATE unsigned long PH7_WinRenameReason(char *zBuf,int nBuf)
{
	WCHAR *zMsg = 0;
	DWORD n;
	int nOut;
	if( dwRenameErr == 0 || nBuf < 1 ){
		return 0;
	}
	n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER|FORMAT_MESSAGE_FROM_SYSTEM|FORMAT_MESSAGE_IGNORE_INSERTS,
		0,dwRenameErr,MAKELANGID(LANG_NEUTRAL,SUBLANG_NEUTRAL),(LPWSTR)&zMsg,0,0);
	zBuf[0] = 0;
	if( n > 0 && zMsg ){
		while( n > 0 && (zMsg[n-1] == L'\r' || zMsg[n-1] == L'\n' || zMsg[n-1] == L'.') ){
			n--;
		}
		nOut = WideCharToMultiByte(CP_UTF8,0,zMsg,(int)n,zBuf,nBuf-1,0,0);
		if( nOut < 0 ){
			nOut = 0;
		}
		zBuf[nOut] = 0;
	}
	if( zMsg ){
		LocalFree(zMsg);
	}
	return (unsigned long)dwRenameErr;
}
/* int (*xRename)(const char *,const char *)
 * php's win32 rename is MoveFileEx with REPLACE_EXISTING and COPY_ALLOWED: a file
 * replaces an existing FILE (the atomic write-then-rename every cache and package
 * manager relies on), a directory may take an existing file's name, and a move
 * across volumes copies. A plain MoveFile refused the first two outright. */
static int WinVfs_Rename(const char *zOld,const char *zNew)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	void *pOld,*pNew;
	BOOL rc = 0;
	dwRenameErr = 0;
	{
		/* php's plain-file rename screens a leading or trailing SPACE first
		 * (php_win32_check_trailing_space: ERROR_INVALID_NAME), then ioutil's
		 * trailing dot (ERROR_ACCESS_DENIED) */
		sxu32 nOld = SyStrlen(zOld),nNew = SyStrlen(zNew);
		if( (nOld > 0 && (zOld[0] == ' ' || zOld[nOld-1] == ' '))
		 || (nNew > 0 && (zNew[0] == ' ' || zNew[nNew-1] == ' ')) ){
			dwRenameErr = ERROR_INVALID_NAME;
			errno = ENOENT;
			return -1;
		}
	}
	if( !WinVfsPathOk(zOld) || !WinVfsPathOk(zNew) ){
		dwRenameErr = ERROR_ACCESS_DENIED;
		errno = EACCES;
		return -1;
	}
	pOld = convertUtf8Filename(zOld);
	if( pOld == 0 ){
		return -1;
	}
	pNew = convertUtf8Filename(zNew);
	if( pNew  ){
		rc = MoveFileExW((LPCWSTR)pOld,(LPCWSTR)pNew,MOVEFILE_REPLACE_EXISTING|MOVEFILE_COPY_ALLOWED);
	}
	if( !rc ){ dwRenameErr = GetLastError(); WinVfsMapErrno(); }
	HeapFree(GetProcessHeap(),0,pOld);
	if( pNew ){
		HeapFree(GetProcessHeap(),0,pNew);
	}
	return rc ? PH7_OK : - 1;
}
/* int (*xRealpath)(const char *,ph7_context *) */
/*
 * tsrm_realpath on Windows rebuilds the path one component at a time from what
 * FindFirstFileEx answers for it: the name AS STORED (its case, and the long form of
 * an 8.3 alias), so realpath('F.TXT') is the file's own `f.txt`. A component it
 * cannot find makes the whole answer false. zFull holds GetFullPathNameW's answer
 * and is rewritten in place into zOut (nOut WCHARs).
 */
static int WinRealpathCase(const WCHAR *zFull,WCHAR *zOut,DWORD nOut)
{
	DWORD i = 0,o = 0,nRoot;
	if( zFull[0] == L'\\' && zFull[1] == L'\\' ){
		/* \\server\share\ is the root of a UNC path */
		int nSep = 0;
		nRoot = 2;
		while( zFull[nRoot] && nSep < 2 ){
			if( zFull[nRoot] == L'\\' ){ nSep++; }
			nRoot++;
		}
	}else if( zFull[0] && zFull[1] == L':' && zFull[2] == L'\\' ){
		nRoot = 3;
	}else{
		return 0;
	}
	if( nRoot >= nOut ){
		return 0;
	}
	for( ; i < nRoot ; ++i ){
		zOut[o++] = zFull[i];
	}
	while( zFull[i] ){
		WIN32_FIND_DATAW sData;
		HANDLE hFind;
		DWORD nStart = o,j;
		while( zFull[i] && zFull[i] != L'\\' ){
			if( o + 1 >= nOut ){ return 0; }
			zOut[o++] = zFull[i++];
		}
		zOut[o] = 0;
		if( o > nStart ){
			hFind = FindFirstFileW(zOut,&sData);
			if( hFind == INVALID_HANDLE_VALUE ){
				return 0;
			}
			FindClose(hFind);
			if( (sData.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)
			 && sData.dwReserved0 == IO_REPARSE_TAG_SYMLINK ){
				/* tsrm_realpath follows a symbolic link to its target: the caller
				 * resolves the whole path instead. */
				return 2;
			}
			o = nStart;
			for( j = 0 ; sData.cFileName[j] ; ++j ){
				if( o + 1 >= nOut ){ return 0; }
				zOut[o++] = sData.cFileName[j];
			}
		}
		if( zFull[i] == L'\\' ){
			if( o + 1 >= nOut ){ return 0; }
			zOut[o++] = zFull[i++];
		}
	}
	zOut[o] = 0;
	return 1;
}
static int WinVfs_Realpath(const char *zPath,ph7_context *pCtx)
{
	WCHAR zTemp[2048];
	WCHAR zCased[2048];
	void *pPath;
	char *zReal;
	DWORD n;
	{
		/* php's win32 path check refuses a name ending in a space, or in a dot
		 * that is not part of `.`/`..` -- realpath('f.txt.') is false there. */
		sxu32 nLen = SyStrlen(zPath);
		if( nLen >= 1 && (zPath[nLen-1] == ' '
		 || (nLen > 1 && zPath[nLen-1] == '.' && zPath[nLen-2] != '.'
		     && zPath[nLen-2] != '/' && zPath[nLen-2] != '\\')) ){
			return -1;
		}
	}
	pPath = convertUtf8Filename(zPath);
	if( pPath == 0 ){
		return -1;
	}
	n = GetFullPathNameW((LPCWSTR)pPath,0,0,0);
	if( n > 0 ){
		if( n >= sizeof(zTemp) ){
			n = sizeof(zTemp) - 1;
		}
		GetFullPathNameW((LPCWSTR)pPath,n,zTemp,0);
	}
	/* GetFullPathNameW only NORMALIZES -- it answers happily for a path that does
	 * not exist, and php's realpath() is false for one on every platform. */
	if( n > 0 && GetFileAttributesW((LPCWSTR)pPath) == INVALID_FILE_ATTRIBUTES ){
		n = 0;
	}
	HeapFree(GetProcessHeap(),0,pPath);
	if( !n ){
		return -1;
	}
	switch( WinRealpathCase(zTemp,zCased,(DWORD)(sizeof(zCased)/sizeof(zCased[0]))) ){
	case 1:
		break;
	case 2: {
		/* A link on the way: the system resolves it, every component in its
		 * stored case, behind a \\?\ prefix that php does not show. */
		HANDLE hPath = CreateFileW(zTemp,FILE_READ_ATTRIBUTES,
			FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,0,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,0);
		DWORD nFinal;
		if( hPath == INVALID_HANDLE_VALUE ){
			return -1;
		}
		nFinal = GetFinalPathNameByHandleW(hPath,zCased,(DWORD)(sizeof(zCased)/sizeof(zCased[0])),
			FILE_NAME_NORMALIZED|VOLUME_NAME_DOS);
		CloseHandle(hPath);
		if( nFinal == 0 || nFinal >= (DWORD)(sizeof(zCased)/sizeof(zCased[0])) ){
			return -1;
		}
		if( wcsncmp(zCased,L"\\\\?\\UNC\\",8) == 0 ){
			memmove(&zCased[1],&zCased[7],(wcslen(&zCased[7]) + 1) * sizeof(WCHAR));
			zCased[0] = L'\\';
		}else if( wcsncmp(zCased,L"\\\\?\\",4) == 0 ){
			memmove(zCased,&zCased[4],(wcslen(&zCased[4]) + 1) * sizeof(WCHAR));
		}
		break;
	}
	default:
		return -1;
	}
	zReal = unicodeToUtf8(zCased);
	if( zReal == 0 ){
		return -1;
	}
	{
		/* GetFullPathNameW KEEPS a trailing separator where php's realpath()
		 * drops it everywhere but a drive root -- and so must this, because
		 * realpath($d . '/') has to name the same string as realpath($d). */
		sxu32 nReal = SyStrlen(zReal);
		while( nReal > 3 && (zReal[nReal-1] == '\\' || zReal[nReal-1] == '/') ){
			nReal--;
		}
		ph7_result_string(pCtx,zReal,(int)nReal); /* Will make it's own copy */
	}
	HeapFree(GetProcessHeap(),0,zReal);
	return PH7_OK;
}
/* int (*xSleep)(unsigned int) */
static int WinVfs_Sleep(unsigned int uSec)
{
	Sleep(uSec/1000/*uSec per Millisec */);
	return PH7_OK;
}
/* int (*xUnlink)(const char *) */
static int WinVfs_unlink(const char *zPath)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	void * pConverted;
	BOOL rc;
	if( !WinVfsPathOk(zPath) ){
		errno = EACCES;
		return -1;
	}
	pConverted = convertUtf8Filename(zPath);
	if( pConverted == 0 ){
		return -1;
	}
	rc = DeleteFileW((LPCWSTR)pConverted);
	if( !rc ){
		DWORD dwAttr;
		WinVfsMapErrno();
		/* php's unlink asks what the path IS before deleting it, and a directory
		 * is ERROR_DIRECTORY_NOT_SUPPORTED, EISDIR -- DeleteFile itself only says
		 * the access was denied. */
		dwAttr = GetFileAttributesW((LPCWSTR)pConverted);
		if( dwAttr != INVALID_FILE_ATTRIBUTES && (dwAttr & FILE_ATTRIBUTE_DIRECTORY) ){
			errno = EISDIR;
		}
	}
	HeapFree(GetProcessHeap(),0,pConverted);
	return rc ? PH7_OK : - 1;
}
/* int (*xChmod)(const char *,int) */
static int WinVfs_chmod(const char *zPath,int mode)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	void * pConverted;
	int rc;
	if( !WinVfsPathOk(zPath) ){
		errno = EACCES;
		return -1;
	}
	pConverted = convertUtf8Filename(zPath);
	if( pConverted == 0 ){
		return -1;
	}
	/* Windows honors only the read-only attribute: a set owner-write bit (0200)
	 * clears it, otherwise the file is made read-only. This mirrors php, whose
	 * chmod() on Windows likewise maps through _wchmod and returns success. */
	rc = _wchmod((const wchar_t *)pConverted,(mode & 0200) ? (_S_IREAD|_S_IWRITE) : _S_IREAD);
	HeapFree(GetProcessHeap(),0,pConverted);
	return rc == 0 ? PH7_OK : - 1;
}
/* ph7_int64 (*xFreeSpace)(const char *) */
static ph7_int64 WinVfs_DiskFreeSpace(const char *zPath)
{
#ifdef _WIN32_WCE
	/* GetDiskFreeSpaceEx is not supported under WINCE */
	SXUNUSED(zPath);
	return -1;
#else
	/* php's own call (win32/ioutil + php_disk_free_space): GetDiskFreeSpaceExW on
	 * the DIRECTORY it was given, failing when that directory does not exist.
	 * PH7 called the older GetDiskFreeSpaceW, which only accepts a volume ROOT, so
	 * it first truncated the path at its first separator: every subpath answered
	 * for the drive rather than for the volume actually mounted there, and a path
	 * that does not exist at all answered the drive's numbers instead of failing.
	 * The failure value is -1, the convention the unix VFS already uses and the
	 * one disk_free_space() reads as php's FALSE. */
	ULARGE_INTEGER uFreeToCaller,uTotal,uTotalFree;
	void * pConverted;
	BOOL rc;
	pConverted = convertUtf8Filename(WinVfsLocalPath(zPath));
	if( pConverted == 0 ){
		return -1;
	}
	rc = GetDiskFreeSpaceExW((LPCWSTR)pConverted,&uFreeToCaller,&uTotal,&uTotalFree);
	if( !rc ){ WinVfsMapErrno(); }
	HeapFree(GetProcessHeap(),0,pConverted);
	if( !rc ){
		return -1;
	}
	return (ph7_int64)uFreeToCaller.QuadPart;
#endif
}
/* ph7_int64 (*xTotalSpace)(const char *) */
static ph7_int64 WinVfs_DiskTotalSpace(const char *zPath)
{
#ifdef _WIN32_WCE
	/* GetDiskFreeSpaceEx is not supported under WINCE */
	SXUNUSED(zPath);
	return -1;
#else
	/* php's own call (win32/ioutil + php_disk_free_space): GetDiskFreeSpaceExW on
	 * the DIRECTORY it was given, failing when that directory does not exist.
	 * PH7 called the older GetDiskFreeSpaceW, which only accepts a volume ROOT, so
	 * it first truncated the path at its first separator: every subpath answered
	 * for the drive rather than for the volume actually mounted there, and a path
	 * that does not exist at all answered the drive's numbers instead of failing.
	 * The failure value is -1, the convention the unix VFS already uses and the
	 * one disk_free_space() reads as php's FALSE. */
	ULARGE_INTEGER uFreeToCaller,uTotal,uTotalFree;
	void * pConverted;
	BOOL rc;
	pConverted = convertUtf8Filename(WinVfsLocalPath(zPath));
	if( pConverted == 0 ){
		return -1;
	}
	rc = GetDiskFreeSpaceExW((LPCWSTR)pConverted,&uFreeToCaller,&uTotal,&uTotalFree);
	if( !rc ){ WinVfsMapErrno(); }
	HeapFree(GetProcessHeap(),0,pConverted);
	if( !rc ){
		return -1;
	}
	return (ph7_int64)uTotal.QuadPart;
#endif
}
/* int (*xFileExists)(const char *) */
static int WinVfs_FileExists(const char *zPath)
{
	zPath = WinVfsLocalPath(zPath);
	void * pConverted;
	DWORD dwAttr;
	pConverted = convertUtf8Filename(zPath);
	if( pConverted == 0 ){
		return -1;
	}
	dwAttr = GetFileAttributesW((LPCWSTR)pConverted);
	HeapFree(GetProcessHeap(),0,pConverted);
	if( dwAttr == INVALID_FILE_ATTRIBUTES ){
		return -1;
	}
	return PH7_OK;
}
/* Open a path for a STAT-family read. Same as OpenReadOnly but with
 * FILE_FLAG_BACKUP_SEMANTICS, which is the only way CreateFileW will open a
 * DIRECTORY — without it filemtime()/fileatime()/filectime() answered -1 for every
 * directory on Windows (a plain read-only open fails with ERROR_ACCESS_DENIED),
 * where php reports the timestamp. FILE_READ_ATTRIBUTES is all
 * GetFileInformationByHandle needs, so this also works on a file another process
 * holds open for writing. */
static HANDLE OpenForStat(LPCWSTR pPath)
{
	HANDLE pHandle;
	pHandle = CreateFileW(pPath,FILE_READ_ATTRIBUTES,
		FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,0,OPEN_EXISTING,
		FILE_ATTRIBUTE_NORMAL|FILE_FLAG_BACKUP_SEMANTICS,0);
	if( pHandle == INVALID_HANDLE_VALUE ){
		return 0;
	}
	return pHandle;
}
/* Open a file in a read-only mode */
static HANDLE OpenReadOnly(LPCWSTR pPath)
{
	DWORD dwType = FILE_ATTRIBUTE_NORMAL | FILE_FLAG_RANDOM_ACCESS;
	DWORD dwShare = FILE_SHARE_READ | FILE_SHARE_WRITE;
	DWORD dwAccess = GENERIC_READ;
	DWORD dwCreate = OPEN_EXISTING;
	HANDLE pHandle;
	pHandle = CreateFileW(pPath,dwAccess,dwShare,0,dwCreate,dwType,0);
	if( pHandle == INVALID_HANDLE_VALUE){
		return 0;
	}
	return pHandle;
}
/*
 * Does this path NAME an executable? Windows has no execute permission, so php
 * reads one off the extension, matched case-insensitively against the END of
 * the name -- `dot.exe.txt` is not one, and a file called exactly `.exe` is.
 *
 * php uses TWO different lists for it, and they disagree: the stat MODE takes
 * `.exe`, `.com`, `.bat` and `.cmd`, while is_executable() takes `.exe` and
 * `.com` alone -- so `a.bat` stats as 33279, execute bits and all, and
 * `is_executable('a.bat')` is false. Both read off php 8.5.8 on the gate guest;
 * bScripts is which of the two lists is being asked.
 */
static int WinPathIsExec(const char *zPath,int bScripts)
{
	static const char * const azExt[] = { ".exe", ".com", ".bat", ".cmd" };
	sxu32 n,i,nExt;
	if( zPath == 0 ){
		return 0;
	}
	n = SyStrlen(zPath);
	if( n < 4 ){
		return 0;
	}
	nExt = bScripts ? (sxu32)SX_ARRAYSIZE(azExt) : 2;
	for( i = 0 ; i < nExt ; ++i ){
		if( SyStrnicmp(&zPath[n-4],azExt[i],4) == 0 ){
			return 1;
		}
	}
	return 0;
}
/*
 * The `mode` of a Windows stat answer. Windows keeps no such field, so php
 * SYNTHESISES one from the file ATTRIBUTES: a directory is S_IFDIR with the
 * three execute bits, anything else is S_IFREG, the read-only attribute is the
 * difference between 0444 and 0666, and an executable NAME adds the execute
 * bits back. php 8.5.8 on the gate guest, over the whole table: 33206 for an
 * ordinary file, 33060 read-only, 33279 executable, 33133 read-only and
 * executable, 16895 for a directory and 16749 for a read-only one.
 *
 * PHL reported 0 for every one of them, so `($st['mode'] & 0170000) == 0100000`
 * -- how a portable is-this-a-file is written -- was false for everything, and
 * fileperms() answered 0 on a whole platform.
 *
 * zPath is NULL where there is no name to read: fstat() has only a handle, and
 * php's answer there carries no execute bit even for an .exe.
 */
static int WinStatMode(DWORD dwAttr,const char *zPath)
{
	int iMode;
	if( dwAttr & FILE_ATTRIBUTE_DIRECTORY ){
		iMode = 0040000 | 0111;   /* S_IFDIR, and a directory is always enterable */
	}else{
		iMode = 0100000;          /* S_IFREG */
	}
	iMode |= (dwAttr & FILE_ATTRIBUTE_READONLY) ? 0444 : 0666;
	if( (dwAttr & FILE_ATTRIBUTE_DIRECTORY) == 0 && WinPathIsExec(zPath,TRUE) ){
		iMode |= 0111;
	}
	return iMode;
}
/* ph7_int64 (*xFileSize)(const char *) */
static ph7_int64 WinVfs_FileSize(const char *zPath)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	zPath = WinVfsLocalPath(zPath);
	DWORD dwLow,dwHigh;
	void * pConverted;
	ph7_int64 nSize;
	HANDLE pHandle;

	pConverted = convertUtf8Filename(zPath);
	if( pConverted == 0 ){
		return -1;
	}
	/* Through the STAT opener: a DIRECTORY has a size on Windows (php reports
	 * its allocation -- 16384 for C:\Windows) and a plain read-only open cannot
	 * get a handle to one at all, so filesize() answered false for every
	 * directory here. */
	pHandle = OpenForStat((LPCWSTR)pConverted);
	HeapFree(GetProcessHeap(),0,pConverted);
	if( pHandle ){
		dwLow = GetFileSize(pHandle,&dwHigh);
		nSize = dwHigh;
		nSize <<= 32;
		nSize += dwLow;
		CloseHandle(pHandle);
	}else{
		nSize = -1;
	}
	return nSize;
}
#define TICKS_PER_SECOND 10000000
#define EPOCH_DIFFERENCE 11644473600LL
/* Convert Windows timestamp to UNIX timestamp */
static ph7_int64 convertWindowsTimeToUnixTime(LPFILETIME pTime)
{
    ph7_int64 input,temp;
	input = pTime->dwHighDateTime;
	input <<= 32;
	input += pTime->dwLowDateTime;
    temp = input / TICKS_PER_SECOND; /*convert from 100ns intervals to seconds*/
    temp = temp - EPOCH_DIFFERENCE;  /*subtract number of seconds between epochs*/
    return temp;
}
/* Convert UNIX timestamp to Windows timestamp */
static void convertUnixTimeToWindowsTime(ph7_int64 nUnixtime,LPFILETIME pOut)
{
  /* The converted value has to be the one that is STORED: this computed `result` and
   * then wrote the raw unix seconds into the FILETIME, so a requested 1000000000
   * landed as 100 seconds past the 1601 epoch and read back as -11644473500. */
  ph7_int64 result = EPOCH_DIFFERENCE;
  result += nUnixtime;
  result *= TICKS_PER_SECOND;
  pOut->dwHighDateTime = (DWORD)((sxu64)result >> 32);
  pOut->dwLowDateTime = (DWORD)((sxu64)result & 0xFFFFFFFFu);
}
/* int (*xTouch)(const char *,ph7_int64,ph7_int64) */
static int WinVfs_Touch(const char *zPath,ph7_int64 touch_time,ph7_int64 access_time)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	FILETIME sTouch,sAccess;
	void *pConverted;
	void *pHandle;
	BOOL rc = 0;
	/* Accept file:// like every other path-taking entry in this VFS (the POSIX
	 * driver already does) — this was the only one that skipped the mapping. */
	zPath = WinVfsLocalPath(zPath);
	pConverted = convertUtf8Filename(zPath);
	if( pConverted == 0 ){
		return -1;
	}
	/* php's touch() CREATES a missing file (OPEN_ALWAYS), and SetFileTime needs write
	 * access — the read-only handle this used could not stamp an existing file either.
	 * FILE_FLAG_BACKUP_SEMANTICS is what lets a DIRECTORY be opened at all (php's
	 * win32 utime passes it for the same reason, and the POSIX driver's utime() works
	 * on directories); it does not change what OPEN_ALWAYS creates for a missing path.
	 * Mirrors the POSIX driver's utime + open(O_CREAT) fallback. */
	pHandle = CreateFileW((LPCWSTR)pConverted,FILE_WRITE_ATTRIBUTES,
		FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,0,OPEN_ALWAYS,
		FILE_ATTRIBUTE_NORMAL|FILE_FLAG_BACKUP_SEMANTICS,0);
	if( pHandle == INVALID_HANDLE_VALUE ){
		/* The caller reports strerror(errno), and this API sets GetLastError()
		 * instead -- so a failed touch() read whatever errno already held
		 * ("No error" for a path that does not exist). */
		WinVfsMapErrno();
		pHandle = 0;
	}
	if( pHandle ){
		/* Both stamps are real values: the builtin resolves php's "now" default, so a
		 * NEGATIVE timestamp (legal to php) is no longer read as "not given". */
		convertUnixTimeToWindowsTime(touch_time,&sTouch);
		convertUnixTimeToWindowsTime(access_time,&sAccess);
		/* SetFileTime(hFile, creation, lastAccess, lastWrite): the modification stamp
		 * belongs in the LAST slot. It used to be passed as the CREATION time with
		 * lastWrite left NULL, so touch($f, $mtime) changed a stamp nothing reads and
		 * left filemtime() reporting whatever the file already had. Creation stays
		 * untouched, like php. */
		rc = SetFileTime(pHandle,0,&sAccess,&sTouch);
		if( !rc ){
			WinVfsMapErrno();
		}
		/* Close the handle */
		CloseHandle(pHandle);
	}
	HeapFree(GetProcessHeap(),0,pConverted);
	return rc ? PH7_OK : -1;
}
/* int (*xTouchEx)(const char *,ph7_int64,ph7_int64,int)
 *  php's touch() order: a missing file is created first (a failure answers -1),
 *  then stamped (-2). NOW is the current system time. */
static int WinVfs_TouchEx(const char *zPath,ph7_int64 touch_time,ph7_int64 access_time,int iFlags)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	FILETIME sTouch,sAccess;
	void *pConverted;
	HANDLE pHandle;
	BOOL rc;
	zPath = WinVfsLocalPath(zPath);
	pConverted = convertUtf8Filename(zPath);
	if( pConverted == 0 ){
		return -1;
	}
	if( GetFileAttributesW((LPCWSTR)pConverted) == INVALID_FILE_ATTRIBUTES ){
		if( !WinVfsPathOk(zPath) ){
			/* php's fopen() screens the name it would CREATE; an existing file
			 * Windows finds under the trimmed name is stamped as asked */
			HeapFree(GetProcessHeap(),0,pConverted);
			errno = EACCES;
			return -1;
		}
		pHandle = CreateFileW((LPCWSTR)pConverted,GENERIC_WRITE,
			FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,0,OPEN_ALWAYS,
			FILE_ATTRIBUTE_NORMAL,0);
		if( pHandle == INVALID_HANDLE_VALUE ){
			WinVfsMapErrno();
			HeapFree(GetProcessHeap(),0,pConverted);
			return -1;
		}
		CloseHandle(pHandle);
	}
	/* FILE_FLAG_BACKUP_SEMANTICS lets a DIRECTORY be stamped, as php's win32
	 * utime does. */
	pHandle = CreateFileW((LPCWSTR)pConverted,FILE_WRITE_ATTRIBUTES,
		FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,0,OPEN_EXISTING,
		FILE_ATTRIBUTE_NORMAL|FILE_FLAG_BACKUP_SEMANTICS,0);
	HeapFree(GetProcessHeap(),0,pConverted);
	if( pHandle == INVALID_HANDLE_VALUE ){
		WinVfsMapErrno();
		return -2;
	}
	if( iFlags & PH7_VFS_TOUCH_NOW ){
		GetSystemTimeAsFileTime(&sTouch);
		sAccess = sTouch;
	}else{
		convertUnixTimeToWindowsTime(touch_time,&sTouch);
		convertUnixTimeToWindowsTime(access_time,&sAccess);
	}
	/* SetFileTime(hFile, creation, lastAccess, lastWrite) */
	rc = SetFileTime(pHandle,0,&sAccess,&sTouch);
	if( !rc ){
		WinVfsMapErrno();
	}
	CloseHandle(pHandle);
	return rc ? PH7_OK : -2;
}
/* int (*xFtok)(const char *,int,ph7_int64 *)
 *  Windows has no System V IPC; php's win32/ftok.c makes the key from the
 *  project byte, the drive number and the low 16 bits of the file index, and
 *  this is that formula. key_t there is an int too. */
static int WinVfs_Ftok(const char *zPath,int iProj,ph7_int64 *pKey)
{
	BY_HANDLE_FILE_INFORMATION sInfo;
	struct _stat st;
	void *pConverted;
	HANDLE pHandle;
	int iKey;
	pConverted = convertUtf8Filename(zPath);
	if( pConverted == 0 ){
		return -1;
	}
	if( _wstat((const wchar_t *)pConverted,&st) < 0 ){
		HeapFree(GetProcessHeap(),0,pConverted);
		return -1;
	}
	pHandle = CreateFileW((LPCWSTR)pConverted,FILE_GENERIC_READ,
		FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,0,OPEN_EXISTING,0,0);
	HeapFree(GetProcessHeap(),0,pConverted);
	if( pHandle == INVALID_HANDLE_VALUE ){
		WinVfsMapErrno();
		return -1;
	}
	if( !GetFileInformationByHandle(pHandle,&sInfo) ){
		WinVfsMapErrno();
		CloseHandle(pHandle);
		return -1;
	}
	CloseHandle(pHandle);
	iKey = (int)(((unsigned)iProj & 0xff) << 24 | ((unsigned)st.st_dev & 0xff) << 16
		| (sInfo.nFileIndexLow & 0xffff));
	*pKey = (ph7_int64)iKey;
	return PH7_OK;
}
/* ph7_int64 (*xFileAtime)(const char *) */
static ph7_int64 WinVfs_FileAtime(const char *zPath)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	zPath = WinVfsLocalPath(zPath);
	BY_HANDLE_FILE_INFORMATION sInfo;
	void * pConverted;
	ph7_int64 atime;
	HANDLE pHandle;
	pConverted = convertUtf8Filename(zPath);
	if( pConverted == 0 ){
		return -1;
	}
	/* Open for a stat read (directories included) */
	pHandle = OpenForStat((LPCWSTR)pConverted);
	if( pHandle ){
		BOOL rc;
		rc = GetFileInformationByHandle(pHandle,&sInfo);
		if( rc ){
			atime = convertWindowsTimeToUnixTime(&sInfo.ftLastAccessTime);
		}else{
			atime = -1;
		}
		CloseHandle(pHandle);
	}else{
		atime = -1;
	}
	HeapFree(GetProcessHeap(),0,pConverted);
	return atime;
}
/* ph7_int64 (*xFileMtime)(const char *) */
static ph7_int64 WinVfs_FileMtime(const char *zPath)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	zPath = WinVfsLocalPath(zPath);
	BY_HANDLE_FILE_INFORMATION sInfo;
	void * pConverted;
	ph7_int64 mtime;
	HANDLE pHandle;
	pConverted = convertUtf8Filename(zPath);
	if( pConverted == 0 ){
		return -1;
	}
	/* Open for a stat read (directories included) */
	pHandle = OpenForStat((LPCWSTR)pConverted);
	if( pHandle ){
		BOOL rc;
		rc = GetFileInformationByHandle(pHandle,&sInfo);
		if( rc ){
			mtime = convertWindowsTimeToUnixTime(&sInfo.ftLastWriteTime);
		}else{
			mtime = -1;
		}
		CloseHandle(pHandle);
	}else{
		mtime = -1;
	}
	HeapFree(GetProcessHeap(),0,pConverted);
	return mtime;
}
/* ph7_int64 (*xFileCtime)(const char *) */
static ph7_int64 WinVfs_FileCtime(const char *zPath)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	zPath = WinVfsLocalPath(zPath);
	BY_HANDLE_FILE_INFORMATION sInfo;
	void * pConverted;
	ph7_int64 ctime;
	HANDLE pHandle;
	pConverted = convertUtf8Filename(zPath);
	if( pConverted == 0 ){
		return -1;
	}
	/* Open for a stat read (directories included) */
	pHandle = OpenForStat((LPCWSTR)pConverted);
	if( pHandle ){
		BOOL rc;
		rc = GetFileInformationByHandle(pHandle,&sInfo);
		if( rc ){
			ctime = convertWindowsTimeToUnixTime(&sInfo.ftCreationTime);
		}else{
			ctime = -1;
		}
		CloseHandle(pHandle);
	}else{
		ctime = -1;
	}
	HeapFree(GetProcessHeap(),0,pConverted);
	return ctime;
}
/* int (*xStat)(const char *,ph7_value *,ph7_value *) */
/* int (*xlStat)(const char *,ph7_value *,ph7_value *) */
/*
 * Whether the reparse point an OPEN_REPARSE_POINT handle names is a symbolic link:
 * 1 for one, 0 for any other tag, -1 when the tag cannot be read. Only the tag is
 * wanted, and it is the reparse buffer's first DWORD.
 */
static int WinReparseIsSymlink(HANDLE pHandle)
{
	DWORD nGot = 0;
	int rc = -1;
	void *pBuf = HeapAlloc(GetProcessHeap(),0,MAXIMUM_REPARSE_DATA_BUFFER_SIZE);
	if( pBuf == 0 ){
		return -1;
	}
	if( DeviceIoControl(pHandle,FSCTL_GET_REPARSE_POINT,0,0,pBuf,MAXIMUM_REPARSE_DATA_BUFFER_SIZE,&nGot,0) ){
		rc = (nGot >= sizeof(DWORD) && *(DWORD *)pBuf == IO_REPARSE_TAG_SYMLINK) ? 1 : 0;
	}
	HeapFree(GetProcessHeap(),0,pBuf);
	return rc;
}
static HANDLE OpenReparsePoint(LPCWSTR pPath)
{
	HANDLE pHandle = CreateFileW(pPath,FILE_READ_ATTRIBUTES,
		FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,0,OPEN_EXISTING,
		FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,0);
	return pHandle == INVALID_HANDLE_VALUE ? 0 : pHandle;
}
/*
 * stat() and lstat() share one body. php's lstat (php_win32_ioutil_stat_ex_w) opens
 * the path with FILE_FLAG_OPEN_REPARSE_POINT, so a symbolic link answers its OWN
 * size and times rather than its target's, and a reparse point tagged as a symlink
 * takes S_IFLNK with the read/write bits for its mode -- which is what filetype()
 * reads "link" from and is_link()'s friends agree with.
 */
static int WinVfsStatImpl(const char *zPath,ph7_value *pArray,ph7_value *pWorker,int bLstat)
{
	zPath = WinVfsLocalPath(zPath);
	BY_HANDLE_FILE_INFORMATION sInfo;
	void *pConverted;
	HANDLE pHandle;
	BOOL rc;
	int iMode;
	pConverted = convertUtf8Filename(zPath);
	if( pConverted == 0 ){
		return -1;
	}
	/* Through the STAT opener: a plain read-only open cannot get a handle to a
	 * DIRECTORY, so stat() answered FALSE for every one of them here -- and
	 * with it fileperms(), fileowner(), filegroup() and fileinode(). */
	if( bLstat ){
		pHandle = OpenReparsePoint((LPCWSTR)pConverted);
	}else{
		pHandle = OpenForStat((LPCWSTR)pConverted);
	}
	HeapFree(GetProcessHeap(),0,pConverted);
	if( pHandle == 0 ){
		return -1;
	}
	rc = GetFileInformationByHandle(pHandle,&sInfo);
	if( !rc ){
		CloseHandle(pHandle);
		return -1;
	}
	iMode = WinStatMode(sInfo.dwFileAttributes,zPath);
	if( bLstat && (sInfo.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ){
		int iSym = WinReparseIsSymlink(pHandle);
		if( iSym < 0 ){
			CloseHandle(pHandle);
			return -1;
		}
		if( iSym ){
			iMode = 0120000 | ((sInfo.dwFileAttributes & FILE_ATTRIBUTE_READONLY) ? 0444 : 0666);
		}
	}
	CloseHandle(pHandle);
	/* dev */
	ph7_value_int64(pWorker,(ph7_int64)sInfo.dwVolumeSerialNumber);
	ph7_array_add_strkey_elem(pArray,"dev",pWorker); /* Will make it's own copy */
	/* ino */
	ph7_value_int64(pWorker,(ph7_int64)(((ph7_int64)sInfo.nFileIndexHigh << 32) | sInfo.nFileIndexLow));
	ph7_array_add_strkey_elem(pArray,"ino",pWorker); /* Will make it's own copy */
	/* mode */
	ph7_value_int(pWorker,iMode);
	ph7_array_add_strkey_elem(pArray,"mode",pWorker);
	/* nlink */
	ph7_value_int(pWorker,(int)sInfo.nNumberOfLinks);
	ph7_array_add_strkey_elem(pArray,"nlink",pWorker); /* Will make it's own copy */
	/* uid,gid,rdev */
	ph7_value_int(pWorker,0);
	ph7_array_add_strkey_elem(pArray,"uid",pWorker);
	ph7_array_add_strkey_elem(pArray,"gid",pWorker);
	ph7_array_add_strkey_elem(pArray,"rdev",pWorker);
	/* size */
	ph7_value_int64(pWorker,(ph7_int64)(((ph7_int64)sInfo.nFileSizeHigh << 32) | sInfo.nFileSizeLow));
	ph7_array_add_strkey_elem(pArray,"size",pWorker); /* Will make it's own copy */
	/* atime */
	ph7_value_int64(pWorker,convertWindowsTimeToUnixTime(&sInfo.ftLastAccessTime));
	ph7_array_add_strkey_elem(pArray,"atime",pWorker); /* Will make it's own copy */
	/* mtime */
	ph7_value_int64(pWorker,convertWindowsTimeToUnixTime(&sInfo.ftLastWriteTime));
	ph7_array_add_strkey_elem(pArray,"mtime",pWorker); /* Will make it's own copy */
	/* ctime */
	ph7_value_int64(pWorker,convertWindowsTimeToUnixTime(&sInfo.ftCreationTime));
	ph7_array_add_strkey_elem(pArray,"ctime",pWorker); /* Will make it's own copy */
	/* blksize,blocks: php reports -1 for both on Windows -- on every file and
	 * every stream -- having neither field to fill them from. */
	ph7_value_int(pWorker,-1);
	ph7_array_add_strkey_elem(pArray,"blksize",pWorker);
	ph7_array_add_strkey_elem(pArray,"blocks",pWorker);
	return PH7_OK;
}
static int WinVfs_Stat(const char *zPath,ph7_value *pArray,ph7_value *pWorker)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	return WinVfsStatImpl(zPath,pArray,pWorker,0);
}
static int WinVfs_lStat(const char *zPath,ph7_value *pArray,ph7_value *pWorker)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	return WinVfsStatImpl(zPath,pArray,pWorker,1);
}
/* int (*xIsfile)(const char *) */
static int WinVfs_isfile(const char *zPath)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	zPath = WinVfsLocalPath(zPath);
	void * pConverted;
	DWORD dwAttr;
	pConverted = convertUtf8Filename(zPath);
	if( pConverted == 0 ){
		return -1;
	}
	dwAttr = GetFileAttributesW((LPCWSTR)pConverted);
	HeapFree(GetProcessHeap(),0,pConverted);
	if( dwAttr == INVALID_FILE_ATTRIBUTES ){
		return -1;
	}
	return (dwAttr & (FILE_ATTRIBUTE_NORMAL|FILE_ATTRIBUTE_ARCHIVE)) ? PH7_OK : -1;
}
/* int (*xIslink)(const char *) */
static int WinVfs_islink(const char *zPath)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	zPath = WinVfsLocalPath(zPath);
	void * pConverted;
	DWORD dwAttr;
	pConverted = convertUtf8Filename(zPath);
	if( pConverted == 0 ){
		return -1;
	}
	dwAttr = GetFileAttributesW((LPCWSTR)pConverted);
	HeapFree(GetProcessHeap(),0,pConverted);
	if( dwAttr == INVALID_FILE_ATTRIBUTES ){
		return -1;
	}
	return (dwAttr & FILE_ATTRIBUTE_REPARSE_POINT) ? PH7_OK : -1;
}
/* int (*xWritable)(const char *) */
static int WinVfs_iswritable(const char *zPath)
{
	zPath = WinVfsLocalPath(zPath);
	void * pConverted;
	DWORD dwAttr;
	pConverted = convertUtf8Filename(zPath);
	if( pConverted == 0 ){
		return -1;
	}
	dwAttr = GetFileAttributesW((LPCWSTR)pConverted);
	HeapFree(GetProcessHeap(),0,pConverted);
	if( dwAttr == INVALID_FILE_ATTRIBUTES ){
		return -1;
	}
	if( (dwAttr & (FILE_ATTRIBUTE_ARCHIVE|FILE_ATTRIBUTE_NORMAL|FILE_ATTRIBUTE_DIRECTORY)) == 0 ){
		/* Not a regular file and not a directory. A DIRECTORY is the one this
		 * used to refuse and php answers TRUE for: php asks _waccess(W_OK),
		 * which on Windows is the read-only attribute and nothing else, so
		 * `is_writable(sys_get_temp_dir())` was false here and true there. */
		return -1;
	}
	if( dwAttr & FILE_ATTRIBUTE_READONLY ){
		/* Read-only file. Windows keeps the bit on directories too and ignores
		 * it there, which is why php's answer for one is effectively "yes";
		 * this follows _waccess rather than second-guessing it. */
		return (dwAttr & FILE_ATTRIBUTE_DIRECTORY) ? PH7_OK : -1;
	}
	/* File is writable */
	return PH7_OK;
}
/* int (*xExecutable)(const char *) */
static int WinVfs_isexecutable(const char *zPath)
{
	zPath = WinVfsLocalPath(zPath);
	void * pConverted;
	DWORD dwAttr;
	pConverted = convertUtf8Filename(zPath);
	if( pConverted == 0 ){
		return -1;
	}
	dwAttr = GetFileAttributesW((LPCWSTR)pConverted);
	HeapFree(GetProcessHeap(),0,pConverted);
	if( dwAttr == INVALID_FILE_ATTRIBUTES ){
		return -1;
	}
	if( dwAttr & FILE_ATTRIBUTE_DIRECTORY ){
		/* php answers FALSE for a directory on Windows whatever its mode bits
		 * say -- and its mode bits DO carry the execute triplet. */
		return -1;
	}
	/* Windows has no execute permission: php reads one off the NAME, and this
	 * used to test FILE_ATTRIBUTE_NORMAL -- a flag no real file carries -- so
	 * is_executable() was false for everything on the platform. The list here
	 * is php's SHORTER one: a `.bat` carries the mode's execute bits and is
	 * still not executable to this question. */
	return WinPathIsExec(zPath,FALSE) ? PH7_OK : -1;
}
/* int (*xFiletype)(const char *,ph7_context *) */
static int WinVfs_Filetype(const char *zPath,ph7_context *pCtx)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	zPath = WinVfsLocalPath(zPath);
	void * pConverted;
	DWORD dwAttr;
	pConverted = convertUtf8Filename(zPath);
	if( pConverted == 0 ){
		/* Expand 'unknown' */
		ph7_result_string(pCtx,"unknown",sizeof("unknown")-1);
		return -1;
	}
	dwAttr = GetFileAttributesW((LPCWSTR)pConverted);
	if( dwAttr != INVALID_FILE_ATTRIBUTES && (dwAttr & FILE_ATTRIBUTE_REPARSE_POINT) ){
		/* php answers from lstat(): a SYMLINK reparse point is a link whatever
		 * else its attributes say (one to a file carries ARCHIVE too). */
		HANDLE pLink = OpenReparsePoint((LPCWSTR)pConverted);
		int iSym = pLink ? WinReparseIsSymlink(pLink) : -1;
		if( pLink ){
			CloseHandle(pLink);
		}
		if( iSym > 0 ){
			HeapFree(GetProcessHeap(),0,pConverted);
			ph7_result_string(pCtx,"link",sizeof("link")-1);
			return PH7_OK;
		}
	}
	HeapFree(GetProcessHeap(),0,pConverted);
	if( dwAttr == INVALID_FILE_ATTRIBUTES ){
		/* Expand 'unknown' */
		ph7_result_string(pCtx,"unknown",sizeof("unknown")-1);
		return -1;
	}
	if(dwAttr & (FILE_ATTRIBUTE_HIDDEN|FILE_ATTRIBUTE_NORMAL|FILE_ATTRIBUTE_ARCHIVE) ){
		ph7_result_string(pCtx,"file",sizeof("file")-1);
	}else if(dwAttr & FILE_ATTRIBUTE_DIRECTORY){
		ph7_result_string(pCtx,"dir",sizeof("dir")-1);
	}else if(dwAttr & FILE_ATTRIBUTE_REPARSE_POINT){
		ph7_result_string(pCtx,"link",sizeof("link")-1);
	}else if(dwAttr & (FILE_ATTRIBUTE_DEVICE)){
		ph7_result_string(pCtx,"block",sizeof("block")-1);
	}else{
		ph7_result_string(pCtx,"unknown",sizeof("unknown")-1);
	}
	return PH7_OK;
}
/*
 * int (*xReadlink)(const char *,ph7_context *)
 *
 * Windows has no readlink(2). php resolves the handle instead
 * (GetFinalPathNameByHandleW) and strips the \\?\ prefix it comes back with, so
 * the answer here is the target's CANONICAL path where a unix readlink() would
 * hand back the link's raw text -- a relative symlink therefore reads back
 * absolute on this platform.
 */
static int WinVfs_Readlink(const char *zPath,ph7_context *pCtx)
{
	void *pConverted;
	HANDLE pHandle;
	WCHAR zTarget[1024];
	char zUtf8[1024*4];
	DWORD nLen;
	int nOut;
	zPath = WinVfsLocalPath(zPath);
	pConverted = convertUtf8Filename(zPath);
	if( pConverted == 0 ){
		return -1;
	}
	/* No reparse-point screen: php_win32_ioutil_readlink_w falls back to the
	 * handle's final path when the name is not a link, so a plain file reads
	 * back as itself on this platform rather than failing. */
	pHandle = CreateFileW((LPCWSTR)pConverted,0,
		FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,0,OPEN_EXISTING,
		FILE_FLAG_BACKUP_SEMANTICS,0);
	HeapFree(GetProcessHeap(),0,pConverted);
	if( pHandle == INVALID_HANDLE_VALUE ){
		return -1;
	}
	nLen = GetFinalPathNameByHandleW(pHandle,zTarget,
		(DWORD)(sizeof(zTarget)/sizeof(zTarget[0])) - 1,0);
	CloseHandle(pHandle);
	if( nLen < 1 || nLen >= (DWORD)(sizeof(zTarget)/sizeof(zTarget[0])) ){
		return -1;
	}
	zTarget[nLen] = 0;
	nOut = WideCharToMultiByte(CP_UTF8,0,zTarget,(int)nLen,zUtf8,(int)sizeof(zUtf8),0,0);
	if( nOut < 1 ){
		return -1;
	}
	/* Drop the \\?\ prefix the API always prepends, as php does. */
	if( nOut > 4 && zUtf8[0] == '\\' && zUtf8[1] == '\\' && zUtf8[2] == '?' && zUtf8[3] == '\\' ){
		ph7_result_string(pCtx,&zUtf8[4],nOut - 4);
	}else{
		ph7_result_string(pCtx,zUtf8,nOut);
	}
	return PH7_OK;
}
/* int (*xGetenv)(const char *,ph7_context *) */
static int WinVfs_Getenv(const char *zVar,ph7_context *pCtx)
{
	char zValue[1024];
	char *zBuf = zValue;
	DWORD n;
	/*
	 * According to MSDN, when lpBuffer is not large enough to hold the data the
	 * return value is the size REQUIRED (terminator included) and the buffer's
	 * contents are UNDEFINED. Handing that length back was a stack over-read of
	 * everything past the buffer for any value longer than it -- and on Windows
	 * PATH alone routinely is.
	 */
	SetLastError(0);
	n = GetEnvironmentVariableA(zVar,zValue,sizeof(zValue));
	if( !n ){
		/* 0 is both "absent" and "empty": only the error code tells them apart,
		 * and php reports an empty variable as "" the way POSIX does. */
		if( GetLastError() == ERROR_ENVVAR_NOT_FOUND ){
			return -1;
		}
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	if( n >= sizeof(zValue) ){
		DWORD nWant = n;
		zBuf = (char *)ph7_context_alloc_chunk(pCtx,(unsigned int)nWant,0,TRUE);
		if( zBuf == 0 ){
			return -1;
		}
		n = GetEnvironmentVariableA(zVar,zBuf,nWant);
		if( !n || n >= nWant ){
			/* It changed underneath us; report it as absent rather than guess. */
			return -1;
		}
	}
	ph7_result_string(pCtx,zBuf,(int)n);
	return PH7_OK;
}
/* int (*xSetenv)(const char *,const char *) */
static int WinVfs_Setenv(const char *zName,const char *zValue)
{
	BOOL rc;
	/* A NULL value REMOVES the variable, which is php's putenv("NAME") with no
	 * '='. An EMPTY value is a variable of its own, on Windows as elsewhere. */
	rc = SetEnvironmentVariableA(zName,zValue);
	return rc ? PH7_OK : -1;
}
/* int (*xEnviron)(ph7_context *) */
static int WinVfs_Environ(ph7_context *pCtx)
{
	ph7_value *pArray,*pKey,*pVal;
	LPCH zBlock,zEntry;
	pArray = ph7_context_new_array(pCtx);
	pKey = ph7_context_new_scalar(pCtx);
	pVal = ph7_context_new_scalar(pCtx);
	if( pArray == 0 || pKey == 0 || pVal == 0 ){
		return -1;
	}
	zBlock = GetEnvironmentStringsA();
	if( zBlock == 0 ){
		return -1;
	}
	for( zEntry = zBlock ; *zEntry ; zEntry += lstrlenA(zEntry) + 1 ){
		const char *zEq = zEntry;
		/* The block leads with the "=C:=C:\dir" drive-cursor entries, whose name
		 * is empty: php does not report them and neither does this. */
		if( *zEq == '=' ){
			continue;
		}
		while( *zEq && *zEq != '=' ){
			zEq++;
		}
		if( *zEq != '=' ){
			continue;
		}
		ph7_value_string(pKey,zEntry,(int)(zEq - zEntry));
		ph7_value_string(pVal,zEq+1,-1);
		ph7_array_add_elem(pArray,pKey,pVal);
		ph7_value_reset_string_cursor(pKey);
		ph7_value_reset_string_cursor(pVal);
	}
	FreeEnvironmentStringsA(zBlock);
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/* int (*xMmap)(const char *,void **,ph7_int64 *) */
static int WinVfs_Mmap(const char *zPath,void **ppMap,ph7_int64 *pSize)
{
	DWORD dwSizeLow,dwSizeHigh;
	HANDLE pHandle,pMapHandle;
	void *pConverted,*pView;

	if( !WinVfsPathOk(zPath) ){
		errno = EACCES;
		return -1;
	}
	pConverted = convertUtf8Filename(zPath);
	if( pConverted == 0 ){
		return -1;
	}
	pHandle = OpenReadOnly((LPCWSTR)pConverted);
	HeapFree(GetProcessHeap(),0,pConverted);
	if( pHandle == 0 ){
		return -1;
	}
	/* Get the file size */
	dwSizeLow = GetFileSize(pHandle,&dwSizeHigh);
	if( dwSizeLow == 0 && dwSizeHigh == 0 ){
		/* A 0-byte file is a legal PHP program that prints nothing.
		 * CreateFileMapping refuses a zero-length file (ERROR_FILE_INVALID), so
		 * this came back as an IO error and `phl empty.php` said "Could not open
		 * input file" where php runs it. Answer an EMPTY view; the caller does
		 * not unmap one (api.c). */
		CloseHandle(pHandle);
		*ppMap = (void *)"";
		*pSize = 0;
		return PH7_OK;
	}
	/* Create the mapping */
	pMapHandle = CreateFileMappingW(pHandle,0,PAGE_READONLY,dwSizeHigh,dwSizeLow,0);
	if( pMapHandle == 0 ){
		CloseHandle(pHandle);
		return -1;
	}
	*pSize = ((ph7_int64)dwSizeHigh << 32) | dwSizeLow;
	/* Obtain the view */
	pView = MapViewOfFile(pMapHandle,FILE_MAP_READ,0,0,(SIZE_T)(*pSize));
	if( pView ){
		/* Let the upper layer point to the view */
		*ppMap = pView;
	}
	/* Close the handle
	 * According to MSDN it's OK the close the HANDLES.
	 */
	CloseHandle(pMapHandle);
	CloseHandle(pHandle);
	return pView ? PH7_OK : -1;
}
/* void (*xUnmap)(void *,ph7_int64)  */
static void WinVfs_Unmap(void *pView,ph7_int64 nSize)
{
	nSize = 0; /* Compiler warning */
	UnmapViewOfFile(pView);
}
/* void (*xTempDir)(ph7_context *) */
static void WinVfs_TempDir(ph7_context *pCtx)
{
	CHAR zTemp[1024];
	DWORD n;
	n = GetTempPathA(sizeof(zTemp),zTemp);
	if( n < 1 ){
		/* Assume the default windows temp directory */
		ph7_result_string(pCtx,"C:\\Windows\\Temp",-1/*Compute length automatically*/);
	}else{
		/* GetTempPath() always ends its answer with a separator and php's
		 * sys_get_temp_dir() never does -- the unix side already trims one (see
		 * UnixVfs_TempDir), and a caller joining "/name" to this one was getting
		 * "...\Temp\/name". */
		while( n > 1 && (zTemp[n-1] == '\\' || zTemp[n-1] == '/') ){
			n--;
		}
		ph7_result_string(pCtx,zTemp,(int)n);
	}
}
/* unsigned int (*xProcessId)(void) */
static unsigned int WinVfs_ProcessId(void)
{
	DWORD nID = 0;
#ifndef __MINGW32__
	nID = GetProcessId(GetCurrentProcess());
#endif /* __MINGW32__ */
	return (unsigned int)nID;
}
/* void (*xUsername)(ph7_context *) */
static void WinVfs_Username(ph7_context *pCtx)
{
	WCHAR zUser[1024];
	DWORD nByte;
	BOOL rc;
	nByte = sizeof(zUser);
	rc = GetUserNameW(zUser,&nByte);
	if( !rc ){
		/* Set a dummy name */
		ph7_result_string(pCtx,"Unknown",sizeof("Unknown")-1);
	}else{
		char *zName;
		zName = unicodeToUtf8(zUser);
		if( zName == 0 ){
			ph7_result_string(pCtx,"Unknown",sizeof("Unknown")-1);
		}else{
			ph7_result_string(pCtx,zName,-1/*Compute length automatically*/); /* Will make it's own copy */
			HeapFree(GetProcessHeap(),0,zName);
		}
	}

}
/* int (*xChroot)(const char *) — Windows has no chroot; fail cleanly so chroot()
 * returns false. (php has no chroot symbol at all; PHL exposes it as an extension
 * and this reports the failure without a "not implemented in the VFS" warning.) */
static int WinVfs_chroot(const char *zPath)
{
	(void)zPath;
	return -1;
}
#ifndef SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE
#define SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE 0x2
#endif
#ifndef SYMBOLIC_LINK_FLAG_DIRECTORY
#define SYMBOLIC_LINK_FLAG_DIRECTORY 0x1
#endif
/* int (*xLink)(const char *,const char *,int) — hard link (iSym==0) via
 * CreateHardLink or symbolic link (iSym!=0) via CreateSymbolicLink, mirroring
 * php on Windows. Developer-mode symlink creation is allowed. */
static int WinVfs_Link(const char *zOld,const char *zNew,int iSym)
{
	void *pOld, *pNew;
	BOOL rc;
	pOld = convertUtf8Filename(zOld);
	if( pOld == 0 ){
		return -1;
	}
	pNew = convertUtf8Filename(zNew);
	if( pNew == 0 ){
		HeapFree(GetProcessHeap(),0,pOld);
		return -1;
	}
	if( iSym ){
		DWORD dwFlags = SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE;
		DWORD attr = GetFileAttributesW((LPCWSTR)pOld);
		if( attr == INVALID_FILE_ATTRIBUTES ){
			/* php's win32 symlink() reads the TARGET's attributes to choose a file
			 * or a directory link, and refuses one that does not exist with
			 * ENOENT -- no dangling link is ever made on Windows. */
			HeapFree(GetProcessHeap(),0,pNew);
			HeapFree(GetProcessHeap(),0,pOld);
			errno = ENOENT;
			return -1;
		}
		if( attr & FILE_ATTRIBUTE_DIRECTORY ){
			dwFlags |= SYMBOLIC_LINK_FLAG_DIRECTORY;
		}
		rc = CreateSymbolicLinkW((LPCWSTR)pNew,(LPCWSTR)pOld,dwFlags) ? TRUE : FALSE;
	}else{
		rc = CreateHardLinkW((LPCWSTR)pNew,(LPCWSTR)pOld,0);
	}
	HeapFree(GetProcessHeap(),0,pNew);
	HeapFree(GetProcessHeap(),0,pOld);
	return rc ? PH7_OK : -1;
}
/* int (*xUmask)(int) — Windows has no umask; php's umask() returns 0 there. */
static int WinVfs_Umask(int iMask)
{
	(void)iMask;
	return 0;
}
/* int (*xUid)(void) / int (*xGid)(void) — no uid/gid on Windows; php's
 * getmyuid()/getmygid() both return 0. */
static int WinVfs_Uid(void)
{
	return 0;
}
static int WinVfs_Gid(void)
{
	return 0;
}
/* Export the windows vfs */
PH7_PRIVATE const ph7_vfs sWinVfs = {
	"Windows_vfs",
	PH7_VFS_VERSION,
	WinVfs_chdir,    /* int (*xChdir)(const char *) */
	WinVfs_chroot,   /* int (*xChroot)(const char *); */
	WinVfs_getcwd,   /* int (*xGetcwd)(ph7_context *) */
	WinVfs_mkdir,    /* int (*xMkdir)(const char *,int,int) */
	WinVfs_rmdir,    /* int (*xRmdir)(const char *) */
	WinVfs_isdir,    /* int (*xIsdir)(const char *) */
	WinVfs_Rename,   /* int (*xRename)(const char *,const char *) */
	WinVfs_Realpath, /*int (*xRealpath)(const char *,ph7_context *)*/
	WinVfs_Sleep,               /* int (*xSleep)(unsigned int) */
	WinVfs_unlink,   /* int (*xUnlink)(const char *) */
	WinVfs_FileExists, /* int (*xFileExists)(const char *) */
	WinVfs_chmod, /*int (*xChmod)(const char *,int)*/
	0, /*int (*xChown)(const char *,const char *)*/
	0, /*int (*xChgrp)(const char *,const char *)*/
	WinVfs_DiskFreeSpace,/* ph7_int64 (*xFreeSpace)(const char *) */
	WinVfs_DiskTotalSpace,/* ph7_int64 (*xTotalSpace)(const char *) */
	WinVfs_FileSize, /* ph7_int64 (*xFileSize)(const char *) */
	WinVfs_FileAtime,/* ph7_int64 (*xFileAtime)(const char *) */
	WinVfs_FileMtime,/* ph7_int64 (*xFileMtime)(const char *) */
	WinVfs_FileCtime,/* ph7_int64 (*xFileCtime)(const char *) */
	WinVfs_Stat, /* int (*xStat)(const char *,ph7_value *,ph7_value *) */
	WinVfs_lStat, /* int (*xlStat)(const char *,ph7_value *,ph7_value *) */
	WinVfs_isfile,     /* int (*xIsfile)(const char *) */
	WinVfs_islink,     /* int (*xIslink)(const char *) */
	WinVfs_isfile,     /* int (*xReadable)(const char *) */
	WinVfs_iswritable, /* int (*xWritable)(const char *) */
	WinVfs_isexecutable, /* int (*xExecutable)(const char *) */
	WinVfs_Filetype,   /* int (*xFiletype)(const char *,ph7_context *) */
	WinVfs_Getenv,     /* int (*xGetenv)(const char *,ph7_context *) */
	WinVfs_Setenv,     /* int (*xSetenv)(const char *,const char *) */
	WinVfs_Touch,      /* int (*xTouch)(const char *,ph7_int64,ph7_int64) */
	WinVfs_Mmap,       /* int (*xMmap)(const char *,void **,ph7_int64 *) */
	WinVfs_Unmap,      /* void (*xUnmap)(void *,ph7_int64);  */
	WinVfs_Link,       /* int (*xLink)(const char *,const char *,int) */
	WinVfs_Umask,      /* int (*xUmask)(int) */
	WinVfs_TempDir,    /* void (*xTempDir)(ph7_context *) */
	WinVfs_ProcessId,  /* unsigned int (*xProcessId)(void) */
	WinVfs_Uid, /* int (*xUid)(void) */
	WinVfs_Gid, /* int (*xGid)(void) */
	WinVfs_Username,    /* void (*xUsername)(ph7_context *) */
	0, /* int (*xExec)(const char *,ph7_context *) */
	WinVfs_Readlink, /* int (*xReadlink)(const char *,ph7_context *) */
	WinVfs_Environ, /* int (*xEnviron)(ph7_context *) */
	0, /* int (*xOwner)(const char *,const char *,ph7_int64,int) */
	WinVfs_TouchEx,  /* int (*xTouchEx)(const char *,ph7_int64,ph7_int64,int) */
	WinVfs_Ftok      /* int (*xFtok)(const char *,int,ph7_int64 *) */
};
/* Windows file IO */
#ifndef INVALID_SET_FILE_POINTER
# define INVALID_SET_FILE_POINTER ((DWORD)-1)
#endif
/*
 * php's `t` mode on Windows is the C runtime's text mode, which a HANDLE has no
 * notion of: each `\n` written goes out as `\r\n`, a `\r\n` read comes back
 * as `\n` (a lone `\r` stays), and a Ctrl-Z ends the read. The handles opened
 * that way are few, so they are kept in a small table beside the open file --
 * with the Ctrl-Z flag, which holds every later read at its end until a seek --
 * rather than changing what a file handle is for every other door.
 */
typedef struct WinTextHandle WinTextHandle;
struct WinTextHandle
{
	HANDLE pHandle;
	int bAtCtrlZ;
};
static WinTextHandle *aWinText = 0;
static int nWinText = 0,nWinTextAlloc = 0;
static SRWLOCK sWinTextLock = SRWLOCK_INIT;
static void WinTextAdd(HANDLE pHandle)
{
	AcquireSRWLockExclusive(&sWinTextLock);
	if( nWinText >= nWinTextAlloc ){
		int nNew = nWinTextAlloc ? nWinTextAlloc * 2 : 8;
		WinTextHandle *aNew = aWinText == 0
			? (WinTextHandle *)HeapAlloc(GetProcessHeap(),0,(SIZE_T)nNew * sizeof(WinTextHandle))
			: (WinTextHandle *)HeapReAlloc(GetProcessHeap(),0,aWinText,(SIZE_T)nNew * sizeof(WinTextHandle));
		if( aNew == 0 ){
			ReleaseSRWLockExclusive(&sWinTextLock);
			return;
		}
		aWinText = aNew;
		nWinTextAlloc = nNew;
	}
	aWinText[nWinText].pHandle = pHandle;
	aWinText[nWinText].bAtCtrlZ = 0;
	nWinText++;
	ReleaseSRWLockExclusive(&sWinTextLock);
}
static void WinTextRemove(HANDLE pHandle)
{
	int i;
	AcquireSRWLockExclusive(&sWinTextLock);
	for( i = 0 ; i < nWinText ; ++i ){
		if( aWinText[i].pHandle == pHandle ){
			aWinText[i] = aWinText[--nWinText];
			break;
		}
	}
	ReleaseSRWLockExclusive(&sWinTextLock);
}
/* Is the handle a text-mode one: 0 no, 1 yes, 2 yes and held at a Ctrl-Z.
 * bSet/bClear move the Ctrl-Z flag. */
static int WinTextState(HANDLE pHandle,int bSet,int bClear)
{
	int i,rc = 0;
	if( nWinText == 0 ){
		return 0;
	}
	AcquireSRWLockExclusive(&sWinTextLock);
	for( i = 0 ; i < nWinText ; ++i ){
		if( aWinText[i].pHandle == pHandle ){
			if( bSet ){
				aWinText[i].bAtCtrlZ = 1;
			}
			if( bClear ){
				aWinText[i].bAtCtrlZ = 0;
			}
			rc = aWinText[i].bAtCtrlZ ? 2 : 1;
			break;
		}
	}
	ReleaseSRWLockExclusive(&sWinTextLock);
	return rc;
}
/* int (*xOpen)(const char *,int,ph7_value *,void **) */
static int WinFile_Open(const char *zPath,int iOpenMode,ph7_value *pResource,void **ppHandle)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	DWORD dwType = FILE_ATTRIBUTE_NORMAL | FILE_FLAG_RANDOM_ACCESS;
	DWORD dwAccess = GENERIC_READ;
	DWORD dwShare,dwCreate;
	void *pConverted;
	HANDLE pHandle;

	if( !WinVfsPathOk(zPath) ){
		errno = EACCES;
		return -1;
	}
	pConverted = convertUtf8Filename(zPath);
	if( pConverted == 0 ){
		errno = ENOMEM;
		return -1;
	}
	/* Set the desired flags according to the open mode */
	if( iOpenMode & PH7_IO_OPEN_CREATE ){
		/* Open existing file, or create if it doesn't exist */
		dwCreate = OPEN_ALWAYS;
		if( iOpenMode & PH7_IO_OPEN_TRUNC ){
			/* If the specified file exists and is writable, the function overwrites the file */
			dwCreate = CREATE_ALWAYS;
		}
	}else if( iOpenMode & PH7_IO_OPEN_EXCL ){
		/* Creates a new file, only if it does not already exist.
		* If the file exists, it fails.
		*/
		dwCreate = CREATE_NEW;
	}else if( iOpenMode & PH7_IO_OPEN_TRUNC ){
		/* Opens a file and truncates it so that its size is zero bytes
		 * The file must exist.
		 */
		dwCreate = TRUNCATE_EXISTING;
	}else{
		/* Opens a file, only if it exists. */
		dwCreate = OPEN_EXISTING;
	}
	if( iOpenMode & PH7_IO_OPEN_RDWR ){
		/* Read+Write access */
		dwAccess |= GENERIC_WRITE;
	}else if( iOpenMode & PH7_IO_OPEN_WRONLY ){
		/* Write only access */
		dwAccess = GENERIC_WRITE;
	}
	if( iOpenMode & PH7_IO_OPEN_APPEND ){
		/* Append mode. On Windows the "every write lands at the END" rule is
		 * FILE_APPEND_DATA *without* FILE_WRITE_DATA, so the mask has to be
		 * BUILT rather than replaced: `a+` is read-write, and overwriting the
		 * whole mask left such a handle with no READ access at all -- every
		 * read on one answered false where php reads the file. (Invisible until
		 * the mode grammar started seeing the `+` of `ab+`.) */
		/* FILE_READ_DATA on the write-only `a` too: LockFileEx refuses a
		 * handle with neither read nor write DATA access, so flock() and
		 * file_put_contents(LOCK_EX|FILE_APPEND) failed on one where php
		 * (whose CRT handle has GENERIC_WRITE) locks it. The stream layer
		 * keeps such a handle unreadable itself (IoPrivateRawRead). */
		dwAccess = (iOpenMode & PH7_IO_OPEN_RDWR)
			? (GENERIC_READ|FILE_APPEND_DATA) : (FILE_READ_DATA|FILE_APPEND_DATA);
	}
	if( iOpenMode & PH7_IO_OPEN_TEMP ){
		/* File is temporary */
		dwType = FILE_ATTRIBUTE_TEMPORARY;
	}
	dwShare = FILE_SHARE_READ | FILE_SHARE_WRITE;
	pHandle = CreateFileW((LPCWSTR)pConverted,dwAccess,dwShare,0,dwCreate,dwType,0);
	if( pHandle == INVALID_HANDLE_VALUE){
		/* Mapped BEFORE the HeapFree: the caller's warning is worded
		 * "Failed to open stream: %s" from strerror(errno), and CreateFileW
		 * reports through GetLastError() only -- so every failed open on
		 * Windows read "No error" (or, worse, whatever errno an unrelated
		 * earlier call had left behind) where php names the real reason. */
		WinVfsMapErrno();
		HeapFree(GetProcessHeap(),0,pConverted);
		SXUNUSED(pResource); /* MSVC warning */
		return -1;
	}
	HeapFree(GetProcessHeap(),0,pConverted);
	/* Make the handle accessible to the upper layer */
	if( iOpenMode & PH7_IO_OPEN_CRLF ){
		WinTextAdd(pHandle);
	}
	*ppHandle = (void *)pHandle;
	return PH7_OK;
}
/* An instance of the following structure is used to record state information
 * while iterating throw directory entries.
 */
typedef struct WinDir_Info WinDir_Info;
struct WinDir_Info
{
	HANDLE pDirHandle;
	void *pPath;
	WIN32_FIND_DATAW sInfo;
	int rc;
};
/* The Win32 code the last failed opendir() stopped on, for the warning php
 * raises from it ahead of its own "Failed to open directory". */
static DWORD dwOpenDirErr = 0;
/*
 * php_win32_docref1_from_error()'s text for the last failed opendir(): the
 * system message with its trailing line breaks and periods stripped, and then
 * two MORE characters cut -- php's own bug, which is why a missing directory is
 * "The system cannot find the file specifi". 0 when there is nothing to say.
 */
PH7_PRIVATE unsigned long PH7_WinOpenDirReason(char *zBuf,int nBuf)
{
	WCHAR *zMsg = 0;
	DWORD n;
	int nOut;
	if( dwOpenDirErr == 0 || nBuf < 1 ){
		return 0;
	}
	n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER|FORMAT_MESSAGE_FROM_SYSTEM|FORMAT_MESSAGE_IGNORE_INSERTS,
		0,dwOpenDirErr,MAKELANGID(LANG_NEUTRAL,SUBLANG_NEUTRAL),(LPWSTR)&zMsg,0,0);
	zBuf[0] = 0;
	if( n > 0 && zMsg ){
		while( n > 0 && (zMsg[n-1] == L'\r' || zMsg[n-1] == L'\n' || zMsg[n-1] == L'.') ){
			n--;
		}
		nOut = WideCharToMultiByte(CP_UTF8,0,zMsg,(int)n,zBuf,nBuf-1,0,0);
		if( nOut < 0 ){
			nOut = 0;
		}
		zBuf[nOut] = 0;
		if( nOut >= 2 ){
			zBuf[nOut-2] = 0;
		}
	}
	if( zMsg ){
		LocalFree(zMsg);
	}
	return (unsigned long)dwOpenDirErr;
}
/* int (*xOpenDir)(const char *,ph7_value *,void **) */
static int WinDir_Open(const char *zPath,ph7_value *pResource,void **ppHandle)
{
	WinDir_Info *pDirInfo;
	void *pConverted;
	char *zPrep;
	sxu32 n;
	dwOpenDirErr = 0;
	/* Prepare the path */
	n = SyStrlen(zPath);
	{
		/* php resolves the path BEFORE it lists it, and a name that does not
		 * resolve fails there, with that lookup's code: 2 for a missing leaf, 3
		 * for a missing parent, 267 for a file in the way. Look the path itself
		 * up the same way (a drive root cannot be, and needs no asking). */
		sxu32 nProbe = n;
		while( nProbe > 0 && (zPath[nProbe-1] == '/' || zPath[nProbe-1] == '\\') ){
			nProbe--;
		}
		if( nProbe > 0 && zPath[nProbe-1] != ':' ){
			WIN32_FIND_DATAW sProbe;
			HANDLE hProbe;
			zPrep = (char *)HeapAlloc(GetProcessHeap(),0,nProbe+1);
			if( zPrep == 0 ){
				errno = ENOMEM;
				return -1;
			}
			SyMemcpy((const void *)zPath,zPrep,nProbe);
			zPrep[nProbe] = 0;
			pConverted = convertUtf8Filename(zPrep);
			HeapFree(GetProcessHeap(),0,zPrep);
			if( pConverted == 0 ){
				errno = ENOMEM;
				return -1;
			}
			hProbe = FindFirstFileW((LPCWSTR)pConverted,&sProbe);
			if( hProbe == INVALID_HANDLE_VALUE ){
				dwOpenDirErr = GetLastError();
			}else{
				FindClose(hProbe);
			}
			HeapFree(GetProcessHeap(),0,pConverted);
			if( dwOpenDirErr != 0 ){
				errno = ENOENT;
				return -1;
			}
		}
	}
	zPrep = (char *)HeapAlloc(GetProcessHeap(),0,n+sizeof("\\*")+4);
	if( zPrep == 0 ){
		errno = ENOMEM;
		return -1;
	}
	SyMemcpy((const void *)zPath,zPrep,n);
	zPrep[n]   = '\\';
	zPrep[n+1] =  '*';
	zPrep[n+2] = 0;
	pConverted = convertUtf8Filename(zPrep);
	HeapFree(GetProcessHeap(),0,zPrep);
	if( pConverted == 0 ){
		errno = ENOMEM;
		return -1;
	}
	/* Allocate a new instance */
	pDirInfo = (WinDir_Info *)HeapAlloc(GetProcessHeap(),0,sizeof(WinDir_Info));
	if( pDirInfo == 0 ){
		errno = ENOMEM;
		HeapFree(GetProcessHeap(),0,pConverted);
		pResource = 0; /* Compiler warning */
		return -1;
	}
	pDirInfo->rc = SXRET_OK;
	pDirInfo->pDirHandle = FindFirstFileW((LPCWSTR)pConverted,&pDirInfo->sInfo);
	if( pDirInfo->pDirHandle == INVALID_HANDLE_VALUE ){
		/* Cannot open directory -- same reason as WinFile_Open above. A path that
		 * resolved but is not a directory is 267, which php reports as ENOENT. */
		dwOpenDirErr = GetLastError();
		WinVfsMapErrno();
		if( dwOpenDirErr == ERROR_DIRECTORY ){
			errno = ENOENT;
		}
		HeapFree(GetProcessHeap(),0,pConverted);
		HeapFree(GetProcessHeap(),0,pDirInfo);
		return -1;
	}
	/* Save the path */
	pDirInfo->pPath = pConverted;
	/* Save our structure */
	*ppHandle = pDirInfo;
	return PH7_OK;
}
/* void (*xCloseDir)(void *) */
static void WinDir_Close(void *pUserData)
{
	WinDir_Info *pDirInfo = (WinDir_Info *)pUserData;
	if( pDirInfo->pDirHandle != INVALID_HANDLE_VALUE ){
		FindClose(pDirInfo->pDirHandle);
	}
	HeapFree(GetProcessHeap(),0,pDirInfo->pPath);
	HeapFree(GetProcessHeap(),0,pDirInfo);
}
/* void (*xClose)(void *); */
static void WinFile_Close(void *pUserData)
{
	HANDLE pHandle = (HANDLE)pUserData;
	if( nWinText > 0 ){
		WinTextRemove(pHandle);
	}
	CloseHandle(pHandle);
}
/* int (*xReadDir)(void *,ph7_context *) */
static int WinDir_Read(void *pUserData,ph7_context *pCtx)
{
	WinDir_Info *pDirInfo = (WinDir_Info *)pUserData;
	LPWIN32_FIND_DATAW pData;
	char *zName;
	BOOL rc;
	if( pDirInfo->rc != SXRET_OK ){
		/* No more entry to process */
		return -1;
	}
	pData = &pDirInfo->sInfo;
	/* php parity: readdir()/scandir() include the '.' and '..' entries, so unlike
	 * the historical PH7 behaviour we return them instead of skipping. */
	zName = unicodeToUtf8(pData->cFileName);
	if( zName == 0 ){
		/* Out of memory */
		return -1;
	}
	/* Return the current file name */
	ph7_result_string(pCtx,zName,-1);
	HeapFree(GetProcessHeap(),0,zName);
	/* Point to the next entry */
	rc = FindNextFileW(pDirInfo->pDirHandle,&pDirInfo->sInfo);
	if( !rc ){
		pDirInfo->rc = SXERR_EOF;
	}
	return PH7_OK;
}
/* void (*xRewindDir)(void *) */
static void WinDir_RewindDir(void *pUserData)
{
	WinDir_Info *pDirInfo = (WinDir_Info *)pUserData;
	FindClose(pDirInfo->pDirHandle);
	pDirInfo->pDirHandle = FindFirstFileW((LPCWSTR)pDirInfo->pPath,&pDirInfo->sInfo);
	if( pDirInfo->pDirHandle == INVALID_HANDLE_VALUE ){
		pDirInfo->rc = SXERR_EOF;
	}else{
		pDirInfo->rc = SXRET_OK;
	}
}
/* ph7_int64 (*xRead)(void *,void *,ph7_int64); */
static ph7_int64 WinFile_Read(void *pOS,void *pBuffer,ph7_int64 nDatatoRead)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	HANDLE pHandle = (HANDLE)pOS;
	DWORD nRd;
	BOOL rc;
	int iText = WinTextState(pHandle,0,0);
	if( iText == 2 ){
		return 0;   /* held at a Ctrl-Z until the next seek */
	}
	if( iText ){
		/* text mode: `\r\n` to `\n` in place, a Ctrl-Z ends it; a `\r` that
		 * ends a chunk looks one byte further, as the runtime does. The request
		 * is filled as far as the file goes -- a short answer reads as the end
		 * of the file one level up -- so each chunk read is what is still
		 * missing after the previous one shrank. */
		unsigned char *zBase = (unsigned char *)pBuffer;
		DWORD nTotal = 0;
		while( nTotal < (DWORD)nDatatoRead ){
			unsigned char *z = zBase + nTotal;
			DWORD nAsk = (DWORD)nDatatoRead - nTotal,i,nOut = 0;
			int bStop = 0;
			rc = ReadFile(pHandle,z,nAsk,&nRd,0);
			if( !rc ){
				return nTotal > 0 ? (ph7_int64)nTotal : -1;
			}
			if( nRd == 0 ){
				break;
			}
			for( i = 0 ; i < nRd ; ++i ){
				unsigned char c = z[i];
				if( c == 0x1A ){
					LONG nBack = (LONG)i - (LONG)nRd;
					SetFilePointer(pHandle,nBack,0,FILE_CURRENT);
					WinTextState(pHandle,1,0);
					bStop = 1;
					break;
				}
				if( c == '\r' ){
					if( i + 1 < nRd ){
						if( z[i + 1] == '\n' ){
							continue;   /* the `\n` that follows is the one kept */
						}
					}else{
						unsigned char cNext;
						DWORD nNext = 0;
						if( ReadFile(pHandle,&cNext,1,&nNext,0) && nNext == 1 ){
							if( cNext == '\n' ){
								c = '\n';
							}else{
								SetFilePointer(pHandle,-1,0,FILE_CURRENT);
							}
						}
					}
				}
				z[nOut++] = c;
			}
			nTotal += nOut;
			if( bStop || nRd < nAsk ){
				break;
			}
		}
		return (ph7_int64)nTotal;
	}
	rc = ReadFile(pHandle,pBuffer,(DWORD)nDatatoRead,&nRd,0);
	if( !rc ){
		/* EOF or IO error */
		return -1;
	}
	return (ph7_int64)nRd;
}
/* ph7_int64 (*xWrite)(void *,const void *,ph7_int64); */
static ph7_int64 WinFile_Write(void *pOS,const void *pBuffer,ph7_int64 nWrite)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	const char *zData = (const char *)pBuffer;
	HANDLE pHandle = (HANDLE)pOS;
	ph7_int64 nCount;
	DWORD nWr;
	BOOL rc;
	nWr = 0;
	nCount = 0;
	if( nWrite > 0 && WinTextState(pHandle,0,0) ){
		/* text mode: every `\n` goes out as `\r\n`; the count answered is the
		 * caller's, as the runtime's write answers it */
		ph7_int64 i,nOut = 0,nIn = nWrite;
		char *zConv = (char *)HeapAlloc(GetProcessHeap(),0,(SIZE_T)(nWrite * 2));
		if( zConv == 0 ){
			return -1;
		}
		for( i = 0 ; i < nWrite ; ++i ){
			if( zData[i] == '\n' ){
				zConv[nOut++] = '\r';
			}
			zConv[nOut++] = zData[i];
		}
		zData = zConv;
		nWrite = nOut;
		for(;;){
			if( nWrite < 1 ){
				break;
			}
			rc = WriteFile(pHandle,zData,(DWORD)nWrite,&nWr,0);
			if( !rc ){
				WinVfsMapErrno();
				break;
			}
			nWrite -= nWr;
			zData += nWr;
		}
		HeapFree(GetProcessHeap(),0,zConv);
		return nWrite > 0 ? -1 : nIn;
	}
	for(;;){
		if( nWrite < 1 ){
			break;
		}
		rc = WriteFile(pHandle,zData,(DWORD)nWrite,&nWr,0);
		if( !rc ){
			/* IO error — surface a POSIX errno for the caller's diagnostic
			 * (e.g. a byte-range lock violation reports EACCES like php). */
			WinVfsMapErrno();
			break;
		}
		nWrite -= nWr;
		nCount += nWr;
		zData += nWr;
	}
	if( nWrite > 0 ){
		return -1;
	}
	return nCount;
}
/* int (*xSeek)(void *,ph7_int64,int) */
static int WinFile_Seek(void *pUserData,ph7_int64 iOfft,int whence)
{
	HANDLE pHandle = (HANDLE)pUserData;
	DWORD dwMove,dwNew;
	LONG nHighOfft;
	switch(whence){
	case 1:/*SEEK_CUR*/
		dwMove = FILE_CURRENT;
		break;
	case 2: /* SEEK_END */
		dwMove = FILE_END;
		break;
	case 0: /* SEEK_SET */
	default:
		dwMove = FILE_BEGIN;
		break;
	}
	nHighOfft = (LONG)(iOfft >> 32);
	dwNew = SetFilePointer(pHandle,(LONG)iOfft,&nHighOfft,dwMove);
	if( dwNew == INVALID_SET_FILE_POINTER ){
		return -1;
	}
	if( nWinText > 0 ){
		WinTextState(pHandle,0,1);   /* a seek lets a text read past its Ctrl-Z */
	}
	return PH7_OK;
}
/* int (*xLock)(void *,int) — see the lock_type value space in ph7.h */
static int WinFile_Lock(void *pUserData,int lock_type)
{
	HANDLE pHandle = (HANDLE)pUserData;
	OVERLAPPED sDummy;
	BOOL rc;
	SyZero(&sDummy,sizeof(sDummy));
	/* Lock/unlock the whole file. php locks the maximal byte range, so the lock
	 * is effective even for an empty or freshly-truncated file — the previous
	 * code locked only GetFileSize() bytes (i.e. nothing for a 0-byte file). */
	if( lock_type < 0 ){
		/* Unlock the file */
		rc = UnlockFileEx(pHandle,0,0xFFFFFFFF,0xFFFFFFFF,&sDummy);
	}else{
		/* LOCKFILE_FAIL_IMMEDIATELY belongs to the NON-BLOCKING requests only: it
		 * used to be passed unconditionally, so a plain flock($f,LOCK_EX) answered
		 * false under contention on Windows where php (and POSIX) waits. */
		DWORD dwFlags = 0;
		if( lock_type == PH7_IO_LOCK_EX || lock_type == PH7_IO_LOCK_EX_NB ){
			dwFlags |= LOCKFILE_EXCLUSIVE_LOCK;
		}
		if( lock_type == PH7_IO_LOCK_SH_NB || lock_type == PH7_IO_LOCK_EX_NB ){
			dwFlags |= LOCKFILE_FAIL_IMMEDIATELY;
		}
		rc = LockFileEx(pHandle,dwFlags,0,0xFFFFFFFF,0xFFFFFFFF,&sDummy);
		if( !rc && GetLastError() == ERROR_LOCK_VIOLATION ){
			/* Refused because another holder has the range: php's $would_block. */
			return SXERR_BUSY;
		}
	}
	return rc ? PH7_OK : -1 /* Lock error */;
}
/* ph7_int64 (*xTell)(void *) */
static ph7_int64 WinFile_Tell(void *pUserData)
{
	HANDLE pHandle = (HANDLE)pUserData;
	DWORD dwNew;
	dwNew = SetFilePointer(pHandle,0,0,FILE_CURRENT/* SEEK_CUR */);
	if( dwNew == INVALID_SET_FILE_POINTER ){
		return -1;
	}
	return (ph7_int64)dwNew;
}
/* int (*xTrunc)(void *,ph7_int64)
 *
 * SetEndOfFile() truncates at the CURRENT file pointer, so the size has to be
 * seeked to first — and the pointer is then left there. POSIX ftruncate() does
 * not move it, and neither does php on either platform, so the caller's
 * position is saved across the pair: without this, `ftruncate($h,6)` after an
 * fgets() moved the handle to 6 on Windows and left it where it was everywhere
 * else, and every position-shaped answer after it (ftell, the next read, a
 * write's landing point) diverged by platform.
 */
static int WinFile_Trunc(void *pUserData,ph7_int64 nOfft)
{
	HANDLE pHandle = (HANDLE)pUserData;
	LONG HighOfft,HighCur;
	DWORD dwNew,dwCur;
	BOOL rc;
	HighCur = 0;
	dwCur = SetFilePointer(pHandle,0,&HighCur,FILE_CURRENT);
	if( dwCur == INVALID_SET_FILE_POINTER && GetLastError() != NO_ERROR ){
		return -1;
	}
	HighOfft = (LONG)(nOfft >> 32);
	dwNew = SetFilePointer(pHandle,(LONG)nOfft,&HighOfft,FILE_BEGIN);
	if( dwNew == INVALID_SET_FILE_POINTER && GetLastError() != NO_ERROR ){
		return -1;
	}
	rc = SetEndOfFile(pHandle);
	/* Put the caller back where it was, whether the truncation worked or not. */
	SetFilePointer(pHandle,(LONG)dwCur,&HighCur,FILE_BEGIN);
	return rc ? PH7_OK : -1;
}
/* int (*xSync)(void *); */
static int WinFile_Sync(void *pUserData)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	HANDLE pHandle = (HANDLE)pUserData;
	BOOL rc;
	rc = FlushFileBuffers(pHandle);
	if( !rc && GetLastError() == ERROR_ACCESS_DENIED ){
		/* A handle with no WRITE access: FlushFileBuffers refuses it, and php's
		 * fflush() -- a C-library fflush over a read-only stream -- succeeds.
		 * `fflush($h)` on a file opened 'r' answered false here and true
		 * everywhere else, which is a platform difference and not an answer. */
		return PH7_OK;
	}
	return rc ? PH7_OK : - 1;
}
/* int (*xStat)(void *,ph7_value *,ph7_value *) */
static int WinFile_Stat(void *pUserData,ph7_value *pArray,ph7_value *pWorker)
{
	BY_HANDLE_FILE_INFORMATION sInfo;
	HANDLE pHandle = (HANDLE)pUserData;
	BOOL rc;
	rc = GetFileInformationByHandle(pHandle,&sInfo);
	if( !rc ){
		return -1;
	}
	/* dev */
	ph7_value_int64(pWorker,(ph7_int64)sInfo.dwVolumeSerialNumber);
	ph7_array_add_strkey_elem(pArray,"dev",pWorker); /* Will make it's own copy */
	/* ino */
	ph7_value_int64(pWorker,(ph7_int64)(((ph7_int64)sInfo.nFileIndexHigh << 32) | sInfo.nFileIndexLow));
	ph7_array_add_strkey_elem(pArray,"ino",pWorker); /* Will make it's own copy */
	/* mode. A handle carries no NAME, so php's fstat() answers 33206 even for an
	 * open .exe -- the extension arm belongs to the path-based stat alone. */
	ph7_value_int(pWorker,WinStatMode(sInfo.dwFileAttributes,0));
	ph7_array_add_strkey_elem(pArray,"mode",pWorker);
	/* nlink */
	ph7_value_int(pWorker,(int)sInfo.nNumberOfLinks);
	ph7_array_add_strkey_elem(pArray,"nlink",pWorker); /* Will make it's own copy */
	/* uid,gid,rdev */
	ph7_value_int(pWorker,0);
	ph7_array_add_strkey_elem(pArray,"uid",pWorker);
	ph7_array_add_strkey_elem(pArray,"gid",pWorker);
	ph7_array_add_strkey_elem(pArray,"rdev",pWorker);
	/* size */
	ph7_value_int64(pWorker,(ph7_int64)(((ph7_int64)sInfo.nFileSizeHigh << 32) | sInfo.nFileSizeLow));
	ph7_array_add_strkey_elem(pArray,"size",pWorker); /* Will make it's own copy */
	/* atime */
	ph7_value_int64(pWorker,convertWindowsTimeToUnixTime(&sInfo.ftLastAccessTime));
	ph7_array_add_strkey_elem(pArray,"atime",pWorker); /* Will make it's own copy */
	/* mtime */
	ph7_value_int64(pWorker,convertWindowsTimeToUnixTime(&sInfo.ftLastWriteTime));
	ph7_array_add_strkey_elem(pArray,"mtime",pWorker); /* Will make it's own copy */
	/* ctime */
	ph7_value_int64(pWorker,convertWindowsTimeToUnixTime(&sInfo.ftCreationTime));
	ph7_array_add_strkey_elem(pArray,"ctime",pWorker); /* Will make it's own copy */
	/* blksize,blocks: php reports -1 for both on Windows -- on every file and
	 * every stream -- having neither field to fill them from. */
	ph7_value_int(pWorker,-1);
	ph7_array_add_strkey_elem(pArray,"blksize",pWorker);
	ph7_array_add_strkey_elem(pArray,"blocks",pWorker);
	return PH7_OK;
}
/* Export the file:// stream */
/*
 * php copies a plain file with MapViewOfFile(), and a view has to START on an
 * allocation granule, so it maps from the granule the position sits in. At the
 * end of the file that is a view of zero requested bytes -- which php's copy
 * loop reads as a failure -- unless the end sits ON a granule (an empty file
 * included), where php refuses the zero-length view and its read loop answers
 * 0. Linux's mmap() refuses every zero-length map, so there it is always 0.
 * nAhead is what the handle has read ahead of the script's position.
 */
PH7_PRIVATE int PH7_WinFileMapsEmptyView(void *pHandle,ph7_int64 nAhead)
{
	LARGE_INTEGER iSize,iZero,iPos;
	SYSTEM_INFO sInfo;
	iZero.QuadPart = 0;
	if( !GetFileSizeEx((HANDLE)pHandle,&iSize)
	 || !SetFilePointerEx((HANDLE)pHandle,iZero,&iPos,FILE_CURRENT)
	 || iPos.QuadPart - nAhead < iSize.QuadPart ){
		return 0;
	}
	GetSystemInfo(&sInfo);
	return sInfo.dwAllocationGranularity != 0
		&& (iSize.QuadPart % (ph7_int64)sInfo.dwAllocationGranularity) != 0;
}
PH7_PRIVATE const ph7_io_stream sWinFileStream = {
	"file", /* Stream name */
	PH7_IO_STREAM_VERSION,
	WinFile_Open,  /* xOpen */
	WinDir_Open,   /* xOpenDir */
	WinFile_Close, /* xClose */
	WinDir_Close,  /* xCloseDir */
	WinFile_Read,  /* xRead */
	WinDir_Read,   /* xReadDir */
	WinFile_Write, /* xWrite */
	WinFile_Seek,  /* xSeek */
	WinFile_Lock,  /* xLock */
	WinDir_RewindDir, /* xRewindDir */
	WinFile_Tell,  /* xTell */
	WinFile_Trunc, /* xTrunc */
	WinFile_Sync,  /* xSeek */
	WinFile_Stat   /* xStat */
};
/*
 * The native stack the calling thread (or fiber) compiles on: the region its
 * stack was reserved as, from its allocation base up to the address of a local
 * here. Answers 0 when unknown.
 */
PH7_PRIVATE int PH7_OsStackBounds(const char **pzLow,const char **pzHigh)
{
	MEMORY_BASIC_INFORMATION sInfo;
	if( VirtualQuery((LPCVOID)&sInfo,&sInfo,sizeof(sInfo)) == 0 || sInfo.AllocationBase == 0 ){
		return 0;
	}
	*pzLow = (const char *)sInfo.AllocationBase;
	*pzHigh = (const char *)&sInfo;
	return 1;
}
#endif /* __WINNT__ */
