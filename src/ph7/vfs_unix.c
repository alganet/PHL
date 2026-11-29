/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
#ifdef __UNIXES__
/*
 * UNIX VFS implementation for the PH7 engine.
 * Status:
 *    Stable.
 */
#include <sys/types.h>
#include <string.h>
#include <stdint.h>
#include <limits.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/uio.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <sys/ipc.h>
#include <pwd.h>
#include <grp.h>
#include <dirent.h>
#include <utime.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
/*
 * php's file:// wrapper is the default local-file scheme: a filesystem builtin
 * given "file://[authority]/path" acts on the plain "/path". The authority is
 * empty (file:///abs) or "localhost"; the scheme match is case-insensitive.
 * The native syscalls below do not understand the scheme, so strip it here.
 * Anything else (a non-local authority, or no path component) is left intact so
 * the syscall fails exactly as php does. chdir()/chroot()/realpath() are NOT
 * routed through here -- php rejects file:// for those.
 */
static const char * UnixVfsLocalPath(const char *zPath)
{
	/* One rule for the whole engine: PH7_VmFileUrlLocalPath() is the same strip
	 * the stream lookup applies, so a `file://` URL means the same file whether
	 * it is opened or stat'ed. This used to be a second, shorter copy. */
	return PH7_VmFileUrlLocalPath(zPath);
}
static const char * UnixExpandDotDot(const char *zPath,char *zBuf,size_t nBuf);
/*
 * php_stat()'s four ACCESS checks (file_exists, is_readable, is_writable,
 * is_executable) take a name that still reads as `scheme://...` -- a wrapper
 * php did not find, so the plain files took the whole name -- through
 * expand_filepath() first, "to match open behavior": `zz://../f` is the file
 * `f` there, as fopen() finds it, where a plain stat() needs a `zz:` directory
 * to walk out of. Every other name, and every other stat, is asked as written.
 */
static const char * UnixAccessPath(const char *zPath,char *zBuf,size_t nBuf)
{
	const char *p;
	zPath = UnixVfsLocalPath(zPath);
	for( p = zPath ; (*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9')
	              || *p == '+' || *p == '-' || *p == '.' ; p++ ){}
	if( p != zPath && p[0] == ':' && p[1] == '/' && p[2] == '/'
	 && !(p - zPath == 4 && SyStrnicmp(zPath,"file",4) == 0) /* a wrapper php HAS */ ){
		const char *zOut = UnixExpandDotDot(zPath,zBuf,nBuf);
		return zOut ? zOut : zPath;
	}
	return zPath;
}
/* int (*xchdir)(const char *) */
static int UnixVfs_chdir(const char *zPath)
{
  int rc;
  rc = chdir(zPath);
  return rc == 0 ? PH7_OK : -1;
}
/* int (*xGetcwd)(ph7_context *) */
static int UnixVfs_getcwd(ph7_context *pCtx)
{
	char zBuf[4096];
	char *zDir;
	/* Get the current directory */
	zDir = getcwd(zBuf,sizeof(zBuf));
	if( zDir == 0 ){
	  return -1;
    }
	ph7_result_string(pCtx,zDir,-1/*Compute length automatically*/);
	return PH7_OK;
}
/* int (*xMkdir)(const char *,int,int)
 * ONE level. php builds a tree in the WRAPPER rather than in the syscall, and so
 * does PHL now (VfsMkdirRecursive in vfs.c), so `recursive` never arrives set. */
static int UnixVfs_mkdir(const char *zPath,int mode,int recursive)
{
	zPath = UnixVfsLocalPath(zPath);
	int rc;
        rc = mkdir(zPath,mode);
	SXUNUSED(recursive); /* cc warning */
	return rc == 0 ? PH7_OK : -1;
}
/* int (*xRmdir)(const char *) */
static int UnixVfs_rmdir(const char *zPath)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	zPath = UnixVfsLocalPath(zPath);
	int rc;
	rc = rmdir(zPath);
	return rc == 0 ? PH7_OK : -1;
}
/* int (*xIsdir)(const char *) */
static int UnixVfs_isdir(const char *zPath)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	zPath = UnixVfsLocalPath(zPath);
	struct stat st;
	int rc;
	rc = stat(zPath,&st);
	if( rc != 0 ){
	 return -1;
	}
	rc = S_ISDIR(st.st_mode);
	return rc ? PH7_OK : -1 ;
}
/* int (*xRename)(const char *,const char *) */
static int UnixVfs_Rename(const char *zOld,const char *zNew)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	zOld = UnixVfsLocalPath(zOld);
	zNew = UnixVfsLocalPath(zNew);
	int rc;
	rc = rename(zOld,zNew);
	return rc == 0 ? PH7_OK : -1;
}
/* int (*xRealpath)(const char *,ph7_context *) */
static int UnixVfs_Realpath(const char *zPath,ph7_context *pCtx)
{
#ifndef PH7_UNIX_OLD_LIBC
	char *zReal;
	zReal = realpath(zPath,0);
	if( zReal == 0 ){
	  return -1;
	}
	ph7_result_string(pCtx,zReal,-1/*Compute length automatically*/);
        /* Release the allocated buffer */
	free(zReal);
	return PH7_OK;
#else
    zPath = 0; /* cc warning */
    pCtx = 0;
    return -1;
#endif
}
/* int (*xSleep)(unsigned int) */
static int UnixVfs_Sleep(unsigned int uSec)
{
	usleep(uSec);
	return PH7_OK;
}
/* int (*xUnlink)(const char *) */
static int UnixVfs_unlink(const char *zPath)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	zPath = UnixVfsLocalPath(zPath);
	int rc;
	rc = unlink(zPath);
	return rc == 0 ? PH7_OK : -1 ;
}
/* int (*xFileExists)(const char *) */
static int UnixVfs_FileExists(const char *zPath)
{
	char zExpand[4096];
	int rc;
	zPath = UnixAccessPath(zPath,zExpand,sizeof(zExpand));
	rc = access(zPath,F_OK);
	return rc == 0 ? PH7_OK : -1;
}
/* ph7_int64 (*xFileSize)(const char *) */
/* ph7_int64 (*xFreeSpace)(const char *) */
static ph7_int64 UnixVfs_FreeSpace(const char *zPath)
{
	zPath = UnixVfsLocalPath(zPath);
	struct statvfs sInfo;
	if( statvfs(zPath,&sInfo) != 0 ){
		return -1;
	}
	/* php reports the space available to an UNPRIVILEGED user (f_bavail) */
	return (ph7_int64)sInfo.f_bavail * (ph7_int64)sInfo.f_frsize;
}
/* ph7_int64 (*xTotalSpace)(const char *) */
static ph7_int64 UnixVfs_TotalSpace(const char *zPath)
{
	zPath = UnixVfsLocalPath(zPath);
	struct statvfs sInfo;
	if( statvfs(zPath,&sInfo) != 0 ){
		return -1;
	}
	return (ph7_int64)sInfo.f_blocks * (ph7_int64)sInfo.f_frsize;
}
static ph7_int64 UnixVfs_FileSize(const char *zPath)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	zPath = UnixVfsLocalPath(zPath);
	struct stat st;
	int rc;
	rc = stat(zPath,&st);
	if( rc != 0 ){
	 return -1;
	}
	return (ph7_int64)st.st_size;
}
/* int (*xTouch)(const char *,ph7_int64,ph7_int64) */
static int UnixVfs_Touch(const char *zPath,ph7_int64 touch_time,ph7_int64 access_time)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	zPath = UnixVfsLocalPath(zPath);
	struct utimbuf ut;
	int rc;
	/* Both stamps are always real values here — the builtin resolves php's "now"
	 * default, because a NEGATIVE timestamp is legal and so cannot be a sentinel. */
	ut.actime  = (time_t)access_time;
	ut.modtime = (time_t)touch_time;
	rc = utime(zPath,&ut);
	if( rc != 0 ){
		/* php's touch() CREATES the file when it is missing — that is the idiom's
		 * main use, and utime() alone fails ENOENT there, so `touch($new)` answered
		 * false and created nothing. Try the create only after utime failed, like
		 * php: no extra stat on the common path, and no access(2) real-uid check. */
		int fd = open(zPath,O_WRONLY|O_CREAT,0666);
		if( fd < 0 ){
			return -1;
		}
		close(fd);
		rc = utime(zPath,&ut);
		if( rc != 0 ){
			return -1;
		}
	}
	return PH7_OK;
}
/* int (*xTouchEx)(const char *,ph7_int64,ph7_int64,int)
 *  php's touch() in its own order: access(F_OK), create a missing file, then
 *  utime() -- with a NULL time for "now", which a writable file someone else
 *  owns accepts and an explicit stamp does not. */
static int UnixVfs_TouchEx(const char *zPath,ph7_int64 touch_time,ph7_int64 access_time,int iFlags)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	zPath = UnixVfsLocalPath(zPath);
	struct utimbuf ut;
	if( access(zPath,F_OK) != 0 ){
		FILE *pFile = fopen(zPath,"w");
		if( pFile == 0 ){
			return -1;
		}
		fclose(pFile);
	}
	ut.actime  = (time_t)access_time;
	ut.modtime = (time_t)touch_time;
	if( utime(zPath,(iFlags & PH7_VFS_TOUCH_NOW) ? 0 : &ut) != 0 ){
		return -2;
	}
	return PH7_OK;
}
/* int (*xFtok)(const char *,int,ph7_int64 *)
 *  The C library's ftok(). The path is passed as given: php hands it to the
 *  call with no wrapper or `file://` handling. key_t is a signed 32-bit int,
 *  so a project byte of 128 or more makes a negative key. */
static int UnixVfs_Ftok(const char *zPath,int iProj,ph7_int64 *pKey)
{
	key_t k = ftok(zPath,iProj);
	if( k == (key_t)-1 ){
		return -1;
	}
	*pKey = (ph7_int64)k;
	return PH7_OK;
}
/* ph7_int64 (*xFileAtime)(const char *) */
static ph7_int64 UnixVfs_FileAtime(const char *zPath)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	zPath = UnixVfsLocalPath(zPath);
	struct stat st;
	int rc;
	rc = stat(zPath,&st);
	if( rc != 0 ){
	 return -1;
	}
	return (ph7_int64)st.st_atime;
}
/* ph7_int64 (*xFileMtime)(const char *) */
static ph7_int64 UnixVfs_FileMtime(const char *zPath)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	zPath = UnixVfsLocalPath(zPath);
	struct stat st;
	int rc;
	rc = stat(zPath,&st);
	if( rc != 0 ){
	 return -1;
	}
	return (ph7_int64)st.st_mtime;
}
/* ph7_int64 (*xFileCtime)(const char *) */
static ph7_int64 UnixVfs_FileCtime(const char *zPath)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	zPath = UnixVfsLocalPath(zPath);
	struct stat st;
	int rc;
	rc = stat(zPath,&st);
	if( rc != 0 ){
	 return -1;
	}
	return (ph7_int64)st.st_ctime;
}
/* int (*xStat)(const char *,ph7_value *,ph7_value *) */
static int UnixVfs_Stat(const char *zPath,ph7_value *pArray,ph7_value *pWorker)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	zPath = UnixVfsLocalPath(zPath);
	struct stat st;
	int rc;
	rc = stat(zPath,&st);
	if( rc != 0 ){
	 return -1;
	}
	/* dev */
	ph7_value_int64(pWorker,(ph7_int64)st.st_dev);
	ph7_array_add_strkey_elem(pArray,"dev",pWorker); /* Will make it's own copy */
	/* ino */
	ph7_value_int64(pWorker,(ph7_int64)st.st_ino);
	ph7_array_add_strkey_elem(pArray,"ino",pWorker); /* Will make it's own copy */
	/* mode */
	ph7_value_int(pWorker,(int)st.st_mode);
	ph7_array_add_strkey_elem(pArray,"mode",pWorker);
	/* nlink */
	ph7_value_int(pWorker,(int)st.st_nlink);
	ph7_array_add_strkey_elem(pArray,"nlink",pWorker); /* Will make it's own copy */
	/* uid,gid,rdev */
	ph7_value_int(pWorker,(int)st.st_uid);
	ph7_array_add_strkey_elem(pArray,"uid",pWorker);
	ph7_value_int(pWorker,(int)st.st_gid);
	ph7_array_add_strkey_elem(pArray,"gid",pWorker);
	ph7_value_int(pWorker,(int)st.st_rdev);
	ph7_array_add_strkey_elem(pArray,"rdev",pWorker);
	/* size */
	ph7_value_int64(pWorker,(ph7_int64)st.st_size);
	ph7_array_add_strkey_elem(pArray,"size",pWorker); /* Will make it's own copy */
	/* atime */
	ph7_value_int64(pWorker,(ph7_int64)st.st_atime);
	ph7_array_add_strkey_elem(pArray,"atime",pWorker); /* Will make it's own copy */
	/* mtime */
	ph7_value_int64(pWorker,(ph7_int64)st.st_mtime);
	ph7_array_add_strkey_elem(pArray,"mtime",pWorker); /* Will make it's own copy */
	/* ctime */
	ph7_value_int64(pWorker,(ph7_int64)st.st_ctime);
	ph7_array_add_strkey_elem(pArray,"ctime",pWorker); /* Will make it's own copy */
	/* blksize,blocks */
	ph7_value_int(pWorker,(int)st.st_blksize);
	ph7_array_add_strkey_elem(pArray,"blksize",pWorker);
	ph7_value_int(pWorker,(int)st.st_blocks);
	ph7_array_add_strkey_elem(pArray,"blocks",pWorker);
	return PH7_OK;
}
/* int (*xlStat)(const char *,ph7_value *,ph7_value *) */
static int UnixVfs_lStat(const char *zPath,ph7_value *pArray,ph7_value *pWorker)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	zPath = UnixVfsLocalPath(zPath);
	struct stat st;
	int rc;
	rc = lstat(zPath,&st);
	if( rc != 0 ){
	 return -1;
	}
	/* dev */
	ph7_value_int64(pWorker,(ph7_int64)st.st_dev);
	ph7_array_add_strkey_elem(pArray,"dev",pWorker); /* Will make it's own copy */
	/* ino */
	ph7_value_int64(pWorker,(ph7_int64)st.st_ino);
	ph7_array_add_strkey_elem(pArray,"ino",pWorker); /* Will make it's own copy */
	/* mode */
	ph7_value_int(pWorker,(int)st.st_mode);
	ph7_array_add_strkey_elem(pArray,"mode",pWorker);
	/* nlink */
	ph7_value_int(pWorker,(int)st.st_nlink);
	ph7_array_add_strkey_elem(pArray,"nlink",pWorker); /* Will make it's own copy */
	/* uid,gid,rdev */
	ph7_value_int(pWorker,(int)st.st_uid);
	ph7_array_add_strkey_elem(pArray,"uid",pWorker);
	ph7_value_int(pWorker,(int)st.st_gid);
	ph7_array_add_strkey_elem(pArray,"gid",pWorker);
	ph7_value_int(pWorker,(int)st.st_rdev);
	ph7_array_add_strkey_elem(pArray,"rdev",pWorker);
	/* size */
	ph7_value_int64(pWorker,(ph7_int64)st.st_size);
	ph7_array_add_strkey_elem(pArray,"size",pWorker); /* Will make it's own copy */
	/* atime */
	ph7_value_int64(pWorker,(ph7_int64)st.st_atime);
	ph7_array_add_strkey_elem(pArray,"atime",pWorker); /* Will make it's own copy */
	/* mtime */
	ph7_value_int64(pWorker,(ph7_int64)st.st_mtime);
	ph7_array_add_strkey_elem(pArray,"mtime",pWorker); /* Will make it's own copy */
	/* ctime */
	ph7_value_int64(pWorker,(ph7_int64)st.st_ctime);
	ph7_array_add_strkey_elem(pArray,"ctime",pWorker); /* Will make it's own copy */
	/* blksize,blocks */
	ph7_value_int(pWorker,(int)st.st_blksize);
	ph7_array_add_strkey_elem(pArray,"blksize",pWorker);
	ph7_value_int(pWorker,(int)st.st_blocks);
	ph7_array_add_strkey_elem(pArray,"blocks",pWorker);
	return PH7_OK;
}
/* int (*xChmod)(const char *,int) */
static int UnixVfs_Chmod(const char *zPath,int mode)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	zPath = UnixVfsLocalPath(zPath);
    int rc;
    rc = chmod(zPath,(mode_t)mode);
    return rc == 0 ? PH7_OK : - 1;
}
/* int (*xOwner)(const char *,const char *,ph7_int64,int)
 *  The owner, or with PH7_VFS_OWNER_GROUP the group, of a path. zName is a NAME
 *  and only that -- php's chown($f, "1000") looks up a user called "1000" -- and
 *  a NULL zName means iId, which C truncates as php's (uid_t) cast does: -1 and
 *  PHP_INT_MAX both leave it unchanged. PH7_VFS_OWNER_LINK is lchown(2), the one
 *  call that does not follow, so a dangling link answers true. */
static int UnixVfs_Owner(const char *zPath,const char *zName,ph7_int64 iId,int iFlags)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	zPath = UnixVfsLocalPath(zPath);
#ifndef PH7_UNIX_STATIC_BUILD
  uid_t uid = (uid_t)-1;
  gid_t gid = (gid_t)-1;
  int rc;
  if( iFlags & PH7_VFS_OWNER_GROUP ){
    if( zName ){
      struct group *group = getgrnam(zName);
      if( group == 0 ){
        return -2;   /* name lookup failed: no syscall ran, so errno means nothing */
      }
      gid = group->gr_gid;
    }else{
      gid = (gid_t)iId;
    }
  }else if( zName ){
    struct passwd *pwd = getpwnam(zName);
    if( pwd == 0 ){
      /* php words this case differently: "chown(): Unable to find uid for bogus". */
      return -2;
    }
    uid = pwd->pw_uid;
  }else{
    uid = (uid_t)iId;
  }
  rc = (iFlags & PH7_VFS_OWNER_LINK) ? lchown(zPath,uid,gid) : chown(zPath,uid,gid);
  return rc == 0 ? PH7_OK : -1;
#else
	SXUNUSED(zPath);
	SXUNUSED(zName);
	SXUNUSED(iId);
	SXUNUSED(iFlags);
	return -1;
#endif /* PH7_UNIX_STATIC_BUILD */
}
/* The version-3 doors take one string: an all-digit one is the id. */
static int UnixVfsOwnerByString(const char *zPath,const char *zName,int iFlags)
{
	if( zName[0] >= '0' && zName[0] <= '9' ){
		return UnixVfs_Owner(zPath,0,(ph7_int64)atoi(zName),iFlags);
	}
	return UnixVfs_Owner(zPath,zName,0,iFlags);
}
/* int (*xChown)(const char *,const char *) */
static int UnixVfs_Chown(const char *zPath,const char *zUser)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	return UnixVfsOwnerByString(zPath,zUser,0);
}
/* int (*xChgrp)(const char *,const char *) */
static int UnixVfs_Chgrp(const char *zPath,const char *zGroup)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	return UnixVfsOwnerByString(zPath,zGroup,PH7_VFS_OWNER_GROUP);
}
/* int (*xIsfile)(const char *) */
static int UnixVfs_isfile(const char *zPath)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	zPath = UnixVfsLocalPath(zPath);
	struct stat st;
	int rc;
	rc = stat(zPath,&st);
	if( rc != 0 ){
	 return -1;
	}
	rc = S_ISREG(st.st_mode);
	return rc ? PH7_OK : -1 ;
}
/* int (*xIslink)(const char *) */
static int UnixVfs_islink(const char *zPath)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	zPath = UnixVfsLocalPath(zPath);
	struct stat st;
	int rc;
	/* LSTAT, not stat: stat() FOLLOWS the link and answers about its target, so
	 * S_ISLNK could never be true here and is_link() was false for every symlink
	 * in existence. php's is_link() is php_stat(FS_IS_LINK), which lstats. */
	rc = lstat(zPath,&st);
	if( rc != 0 ){
	 return -1;
	}
	rc = S_ISLNK(st.st_mode);
	return rc ? PH7_OK : -1 ;
}
/* int (*xReadable)(const char *) */
static int UnixVfs_isreadable(const char *zPath)
{
	char zExpand[4096];
	int rc;
	zPath = UnixAccessPath(zPath,zExpand,sizeof(zExpand));
	rc = access(zPath,R_OK);
	return rc == 0 ? PH7_OK : -1;
}
/* int (*xWritable)(const char *) */
static int UnixVfs_iswritable(const char *zPath)
{
	char zExpand[4096];
	int rc;
	zPath = UnixAccessPath(zPath,zExpand,sizeof(zExpand));
	rc = access(zPath,W_OK);
	return rc == 0 ? PH7_OK : -1;
}
/* int (*xExecutable)(const char *) */
static int UnixVfs_isexecutable(const char *zPath)
{
	char zExpand[4096];
	int rc;
	zPath = UnixAccessPath(zPath,zExpand,sizeof(zExpand));
	rc = access(zPath,X_OK);
	return rc == 0 ? PH7_OK : -1;
}
/* int (*xFiletype)(const char *,ph7_context *) */
static int UnixVfs_Filetype(const char *zPath,ph7_context *pCtx)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	zPath = UnixVfsLocalPath(zPath);
	struct stat st;
	int rc;
	/* php's FS_TYPE lstats, which is why filetype() answers "link" for a symlink
	 * and "file" for what it points at. stat() here made the "link" arm below
	 * unreachable. */
    rc = lstat(zPath,&st);
	if( rc != 0 ){
	  /* Expand 'unknown' */
	  ph7_result_string(pCtx,"unknown",sizeof("unknown")-1);
	  return -1;
	}
	if(S_ISREG(st.st_mode) ){
		ph7_result_string(pCtx,"file",sizeof("file")-1);
	}else if(S_ISDIR(st.st_mode)){
		ph7_result_string(pCtx,"dir",sizeof("dir")-1);
	}else if(S_ISLNK(st.st_mode)){
		ph7_result_string(pCtx,"link",sizeof("link")-1);
	}else if(S_ISCHR(st.st_mode)){
		ph7_result_string(pCtx,"char",sizeof("char")-1);
	}else if(S_ISBLK(st.st_mode)){
		ph7_result_string(pCtx,"block",sizeof("block")-1);
    }else if(S_ISSOCK(st.st_mode)){
		ph7_result_string(pCtx,"socket",sizeof("socket")-1);
	}else if(S_ISFIFO(st.st_mode)){
       ph7_result_string(pCtx,"fifo",sizeof("fifo")-1);
	}else{
		ph7_result_string(pCtx,"unknown",sizeof("unknown")-1);
	}
	return PH7_OK;
}
/* int (*xReadlink)(const char *,ph7_context *) */
static int UnixVfs_Readlink(const char *zPath,ph7_context *pCtx)
{
	char zBuf[4096];
	ssize_t n;
	zPath = UnixVfsLocalPath(zPath);
	n = readlink(zPath,zBuf,sizeof(zBuf));
	if( n < 0 ){
		return -1;
	}
	/* readlink() does NOT null-terminate, and truncates silently when the target
	 * does not fit -- the length is the only thing that says what was read. */
	if( (size_t)n >= sizeof(zBuf) ){
		n = (ssize_t)sizeof(zBuf) - 1;
	}
	ph7_result_string(pCtx,zBuf,(int)n);
	return PH7_OK;
}
/* int (*xGetenv)(const char *,ph7_context *) */
static int UnixVfs_Getenv(const char *zVar,ph7_context *pCtx)
{
	char *zEnv;
	zEnv = getenv(zVar);
	if( zEnv == 0 ){
	  return -1;
	}
	ph7_result_string(pCtx,zEnv,-1/*Compute length automatically*/);
	return PH7_OK;
}
/* int (*xSetenv)(const char *,const char *) */
static int UnixVfs_Setenv(const char *zName,const char *zValue)
{
   int rc;
   if( zValue == 0 ){
     /* php's putenv("NAME") with no '=' REMOVES the variable. */
     rc = unsetenv(zName);
     return rc == 0 ? PH7_OK : -1;
   }
   rc = setenv(zName,zValue,1);
   return rc == 0 ? PH7_OK : -1;
}
/* int (*xEnviron)(ph7_context *) */
static int UnixVfs_Environ(ph7_context *pCtx)
{
	extern char **environ;
	ph7_value *pArray,*pKey,*pVal;
	char **pp;
	pArray = ph7_context_new_array(pCtx);
	pKey = ph7_context_new_scalar(pCtx);
	pVal = ph7_context_new_scalar(pCtx);
	if( pArray == 0 || pKey == 0 || pVal == 0 ){
		return -1;
	}
	for( pp = environ ; pp && *pp ; ++pp ){
		const char *zEq = *pp;
		while( *zEq && *zEq != '=' ){
			zEq++;
		}
		if( *zEq != '=' ){
			/* No '=' at all: not an assignment, skip it like php's own loop. */
			continue;
		}
		ph7_value_string(pKey,*pp,(int)(zEq - *pp));
		ph7_value_string(pVal,zEq+1,-1);
		ph7_array_add_elem(pArray,pKey,pVal);
		ph7_value_reset_string_cursor(pKey);
		ph7_value_reset_string_cursor(pVal);
	}
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/* int (*xMmap)(const char *,void **,ph7_int64 *) */
static int UnixVfs_Mmap(const char *zPath,void **ppMap,ph7_int64 *pSize)
{
	zPath = UnixVfsLocalPath(zPath);
	struct stat st;
	void *pMap;
	int fd;
	int rc;
	/* Open the file in a read-only mode */
	fd = open(zPath,O_RDONLY);
	if( fd < 0 ){
		return -1;
	}
	/* stat the handle */
	fstat(fd,&st);
	if( S_ISREG(st.st_mode) && st.st_size == 0 ){
		/* A 0-byte file is a legal PHP program: php runs it and prints nothing.
		 * mmap() refuses a zero length with EINVAL, so this used to come back as
		 * an IO error and `phl empty.php` answered "Could not open input file"
		 * where `php -l` says no syntax errors. Hand back an EMPTY view instead;
		 * the caller does not unmap one (api.c), so its pointer is never freed.
		 * REGULAR files only: a pipe or a character device also stats as 0 and is
		 * not empty -- neither was ever mappable, and both stay an IO error. */
		*ppMap = (void *)"";
		*pSize = 0;
		close(fd);
		return PH7_OK;
	}
	/* Obtain a memory view of the whole file */
	pMap = mmap(0,st.st_size,PROT_READ,MAP_PRIVATE|MAP_FILE,fd,0);
	rc = PH7_OK;
	if( pMap == MAP_FAILED ){
		rc = -1;
	}else{
		/* Point to the memory view */
		*ppMap = pMap;
		*pSize = (ph7_int64)st.st_size;
	}
	close(fd);
	return rc;
}
/* void (*xUnmap)(void *,ph7_int64)  */
static void UnixVfs_Unmap(void *pView,ph7_int64 nSize)
{
	munmap(pView,(size_t)nSize);
}
/* void (*xTempDir)(ph7_context *) */
static void UnixVfs_TempDir(ph7_context *pCtx)
{
  const char *zDir;
  /* php's php_get_temporary_directory: honour TMPDIR, else fall back to P_tmpdir
   * ("/tmp" on Unix). PH7 also scanned /var/tmp, /usr/tmp, /usr/local/tmp first,
   * which returned /var/tmp on a typical box where php returns /tmp — a divergence
   * observable through sys_get_temp_dir()/tempnam()/session paths. */
  zDir = getenv("TMPDIR");
  if( zDir && zDir[0] != 0 && !access(zDir,07) ){
	  /* php reports the temp dir WITHOUT a trailing separator; macOS's TMPDIR ends with
	   * one, so returning it verbatim produced paths like "/var/.../T//file". */
	  int nDir = (int)strlen(zDir);
	  while( nDir > 1 && zDir[nDir-1] == '/' ){
		  nDir--;
	  }
	  ph7_result_string(pCtx,zDir,nDir);
	  return;
  }
  ph7_result_string(pCtx,"/tmp",(int)sizeof("/tmp")-1);
}
/* unsigned int (*xProcessId)(void) */
static unsigned int UnixVfs_ProcessId(void)
{
	return (unsigned int)getpid();
}
/* int (*xUid)(void) */
static int UnixVfs_uid(void)
{
	return (int)getuid();
}
/* int (*xGid)(void) */
static int UnixVfs_gid(void)
{
	return (int)getgid();
}
/* int (*xUmask)(int) */
static int UnixVfs_Umask(int new_mask)
{
	int old_mask;
	old_mask = umask(new_mask);
	return old_mask;
}
/* void (*xUsername)(ph7_context *) */
static void UnixVfs_Username(ph7_context *pCtx)
{
#ifndef PH7_UNIX_STATIC_BUILD
  struct passwd *pwd;
  uid_t uid;
  uid = getuid();
  pwd = getpwuid(uid);   /* Try getting UID for username */
  if (pwd == 0) {
    return;
  }
  /* Return the username */
  ph7_result_string(pCtx,pwd->pw_name,-1);
#else
  ph7_result_string(pCtx,"Unknown",-1);
#endif /* PH7_UNIX_STATIC_BUILD */
  return;
}
/* int (*xLink)(const char *,const char *,int) */
static int UnixVfs_link(const char *zSrc,const char *zTarget,int is_sym)
{
	zSrc = UnixVfsLocalPath(zSrc);
	zTarget = UnixVfsLocalPath(zTarget);
	int rc;
	if( is_sym ){
		/* Symbolic link */
		rc = symlink(zSrc,zTarget);
	}else{
		/* Hard link */
		rc = link(zSrc,zTarget);
	}
	return rc == 0 ? PH7_OK : -1;
}
/* int (*xChroot)(const char *) */
static int UnixVfs_chroot(const char *zRootDir)
{
	int rc;
	rc = chroot(zRootDir);
	return rc == 0 ? PH7_OK : -1;
}
/* Export the UNIX vfs */
PH7_PRIVATE const ph7_vfs sUnixVfs = {
	"Unix_vfs",
	PH7_VFS_VERSION,
	UnixVfs_chdir,    /* int (*xChdir)(const char *) */
	UnixVfs_chroot,   /* int (*xChroot)(const char *); */
	UnixVfs_getcwd,   /* int (*xGetcwd)(ph7_context *) */
	UnixVfs_mkdir,    /* int (*xMkdir)(const char *,int,int) */
	UnixVfs_rmdir,    /* int (*xRmdir)(const char *) */
	UnixVfs_isdir,    /* int (*xIsdir)(const char *) */
	UnixVfs_Rename,   /* int (*xRename)(const char *,const char *) */
	UnixVfs_Realpath, /*int (*xRealpath)(const char *,ph7_context *)*/
	UnixVfs_Sleep,    /* int (*xSleep)(unsigned int) */
	UnixVfs_unlink,   /* int (*xUnlink)(const char *) */
	UnixVfs_FileExists, /* int (*xFileExists)(const char *) */
	UnixVfs_Chmod, /*int (*xChmod)(const char *,int)*/
	UnixVfs_Chown, /*int (*xChown)(const char *,const char *)*/
	UnixVfs_Chgrp, /*int (*xChgrp)(const char *,const char *)*/
	UnixVfs_FreeSpace,  /* ph7_int64 (*xFreeSpace)(const char *) */
	UnixVfs_TotalSpace, /* ph7_int64 (*xTotalSpace)(const char *) */
	UnixVfs_FileSize, /* ph7_int64 (*xFileSize)(const char *) */
	UnixVfs_FileAtime,/* ph7_int64 (*xFileAtime)(const char *) */
	UnixVfs_FileMtime,/* ph7_int64 (*xFileMtime)(const char *) */
	UnixVfs_FileCtime,/* ph7_int64 (*xFileCtime)(const char *) */
	UnixVfs_Stat,  /* int (*xStat)(const char *,ph7_value *,ph7_value *) */
	UnixVfs_lStat, /* int (*xlStat)(const char *,ph7_value *,ph7_value *) */
	UnixVfs_isfile,     /* int (*xIsfile)(const char *) */
	UnixVfs_islink,     /* int (*xIslink)(const char *) */
	UnixVfs_isreadable, /* int (*xReadable)(const char *) */
	UnixVfs_iswritable, /* int (*xWritable)(const char *) */
	UnixVfs_isexecutable,/* int (*xExecutable)(const char *) */
	UnixVfs_Filetype,   /* int (*xFiletype)(const char *,ph7_context *) */
	UnixVfs_Getenv,     /* int (*xGetenv)(const char *,ph7_context *) */
	UnixVfs_Setenv,     /* int (*xSetenv)(const char *,const char *) */
	UnixVfs_Touch,      /* int (*xTouch)(const char *,ph7_int64,ph7_int64) */
	UnixVfs_Mmap,       /* int (*xMmap)(const char *,void **,ph7_int64 *) */
	UnixVfs_Unmap,      /* void (*xUnmap)(void *,ph7_int64);  */
	UnixVfs_link,       /* int (*xLink)(const char *,const char *,int) */
	UnixVfs_Umask,      /* int (*xUmask)(int) */
	UnixVfs_TempDir,    /* void (*xTempDir)(ph7_context *) */
	UnixVfs_ProcessId,  /* unsigned int (*xProcessId)(void) */
	UnixVfs_uid, /* int (*xUid)(void) */
	UnixVfs_gid, /* int (*xGid)(void) */
	UnixVfs_Username,    /* void (*xUsername)(ph7_context *) */
	0, /* int (*xExec)(const char *,ph7_context *) */
	UnixVfs_Readlink, /* int (*xReadlink)(const char *,ph7_context *) */
	UnixVfs_Environ, /* int (*xEnviron)(ph7_context *) */
	UnixVfs_Owner,   /* int (*xOwner)(const char *,const char *,ph7_int64,int) */
	UnixVfs_TouchEx, /* int (*xTouchEx)(const char *,ph7_int64,ph7_int64,int) */
	UnixVfs_Ftok     /* int (*xFtok)(const char *,int,ph7_int64 *) */
};
/* UNIX File IO */
/* A file is created 0666 & ~umask, php's plain-files wrapper's mode -- this was
 * 0640, so file_put_contents() of a new file under umask 002 made it 0640 where
 * php makes it 0664. php's error logger is the one door that asks for less: it
 * open()s its destination itself, 0644. */
#define PH7_UNIX_OPEN_MODE	0666 /* Default open mode */
#define PH7_UNIX_LOG_MODE	0644 /* PH7_IO_OPEN_LOG */
/* int (*xOpen)(const char *,int,ph7_value *,void **) */
/*
 * php's plain-file OPEN expands the path before it opens anything
 * (expand_filepath(), tsrm_realpath_r() in CWD_FILEPATH mode), and that walk
 * takes a `..` LEXICALLY when the component before it does not exist: php
 * opens `nope/../real/f.txt` where the kernel would fail on `nope`. A
 * component that does exist is resolved first (a symlink to its target) and
 * must be a directory, which is the kernel's own answer. Only the open does
 * this -- stat(), opendir(), mkdir(), unlink(), rename() and touch() all see
 * the path as written -- so it lives here and nowhere else.
 *
 * Answers zPath itself when it has no `..` component, the expanded path in
 * zBuf otherwise, or 0 with errno set when php's walk refuses it.
 */
static const char * UnixExpandDotDot(const char *zPath,char *zBuf,size_t nBuf)
{
	const char *z = zPath;
	size_t n = 0;
	int bDots = 0;
	while( *z ){
		const char *zSeg = z;
		while( *z && *z != '/' ){
			z++;
		}
		if( z - zSeg == 2 && zSeg[0] == '.' && zSeg[1] == '.' ){
			bDots = 1;
			break;
		}
		while( *z == '/' ){
			z++;
		}
	}
	if( !bDots ){
		return zPath;
	}
	if( zPath[0] != '/' ){
		if( getcwd(zBuf,nBuf) == 0 ){
			return zPath;
		}
		n = strlen(zBuf);
	}else{
		zBuf[0] = 0;
	}
	z = zPath;
	while( *z ){
		const char *zSeg;
		size_t nSeg;
		while( *z == '/' ){
			z++;
		}
		zSeg = z;
		while( *z && *z != '/' ){
			z++;
		}
		nSeg = (size_t)(z - zSeg);
		if( nSeg == 0 || (nSeg == 1 && zSeg[0] == '.') ){
			continue;
		}
		if( nSeg == 2 && zSeg[0] == '.' && zSeg[1] == '.' ){
			struct stat st;
			if( n == 0 ){
				continue; /* `..` of the root is the root */
			}
			zBuf[n] = 0;
			if( lstat(zBuf,&st) == 0 ){
				if( S_ISLNK(st.st_mode) ){
					char zReal[PATH_MAX];
					if( realpath(zBuf,zReal) != 0 && strlen(zReal) < nBuf ){
						n = strlen(zReal);
						memcpy(zBuf,zReal,n + 1);
					}
					if( stat(zBuf,&st) != 0 ){
						return 0;
					}
				}
				if( !S_ISDIR(st.st_mode) ){
					errno = ENOTDIR;
					return 0;
				}
			}else if( errno == ENOTDIR ){
				/* something before it exists and is not a directory */
				return 0;
			}
			while( n > 0 && zBuf[n-1] != '/' ){
				n--;
			}
			if( n > 0 ){
				n--; /* the slash */
			}
			continue;
		}
		if( n + 1 + nSeg + 1 > nBuf ){
			return zPath; /* too long to expand: the kernel answers */
		}
		zBuf[n++] = '/';
		memcpy(&zBuf[n],zSeg,nSeg);
		n += nSeg;
	}
	if( n == 0 ){
		zBuf[n++] = '/';
	}
	zBuf[n] = 0;
	return zBuf;
}
static int UnixFile_Open(const char *zPath,int iOpenMode,ph7_value *pResource,void **ppHandle)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	char zExpand[PATH_MAX];
	int iOpen = O_RDONLY;
	int fd;
	/* Set the desired flags according to the open mode */
	if( iOpenMode & PH7_IO_OPEN_CREATE ){
		/* Open existing file, or create if it doesn't exist */
		iOpen = O_CREAT;
		if( iOpenMode & PH7_IO_OPEN_TRUNC ){
			/* If the specified file exists and is writable, the function overwrites the file */
			iOpen |= O_TRUNC;
			SXUNUSED(pResource); /* cc warning */
		}
	}else if( iOpenMode & PH7_IO_OPEN_EXCL ){
		/* Creates a new file, only if it does not already exist.
		* If the file exists, it fails.
		*/
		iOpen = O_CREAT|O_EXCL;
	}else if( iOpenMode & PH7_IO_OPEN_TRUNC ){
		/* Opens a file and truncates it so that its size is zero bytes
		 * The file must exist.
		 */
		iOpen = O_RDWR|O_TRUNC;
	}
	if( iOpenMode & PH7_IO_OPEN_RDWR ){
		/* Read+Write access */
		iOpen &= ~O_RDONLY;
		iOpen |= O_RDWR;
	}else if( iOpenMode & PH7_IO_OPEN_WRONLY ){
		/* Write only access */
		iOpen &= ~O_RDONLY;
		iOpen |= O_WRONLY;
	}
	if( iOpenMode & PH7_IO_OPEN_APPEND ){
		/* Append mode */
		iOpen |= O_APPEND;
	}
#ifdef O_TEMP
	if( iOpenMode & PH7_IO_OPEN_TEMP ){
		/* File is temporary */
		iOpen |= O_TEMP;
	}
#endif
	/* Open the file now, at the path php's expansion names */
	zPath = UnixExpandDotDot(zPath,zExpand,sizeof(zExpand));
	if( zPath == 0 ){
		return -1;
	}
	fd = open(zPath,iOpen,(iOpenMode & PH7_IO_OPEN_LOG) ? PH7_UNIX_LOG_MODE : PH7_UNIX_OPEN_MODE);
	if( fd < 0 ){
		/* IO error */
		return -1;
	}
	/* Save the handle */
	*ppHandle = SX_INT_TO_PTR(fd);
	return PH7_OK;
}
/* int (*xOpenDir)(const char *,ph7_value *,void **) */
static int UnixDir_Open(const char *zPath,ph7_value *pResource,void **ppHandle)
{
	DIR *pDir;
	/* Open the target directory */
	pDir = opendir(zPath);
	if( pDir == 0 ){
		SXUNUSED(pResource); /* Compiler warning */
		return -1;
	}
	/* Save our structure */
	*ppHandle = pDir;
	return PH7_OK;
}
/* void (*xCloseDir)(void *) */
static void UnixDir_Close(void *pUserData)
{
	closedir((DIR *)pUserData);
}
/* void (*xClose)(void *); */
static void UnixFile_Close(void *pUserData)
{
	close(SX_PTR_TO_INT(pUserData));
}
/* int (*xReadDir)(void *,ph7_context *) */
static int UnixDir_Read(void *pUserData,ph7_context *pCtx)
{
	DIR *pDir = (DIR *)pUserData;
	struct dirent *pEntry;
	char *zName;
	sxu32 n;
	/* php's readdir() yields every entry including '.' and '..' */
	pEntry = readdir(pDir);
	if( pEntry == 0 ){
		/* No more entries to process */
		return -1;
	}
	zName = pEntry->d_name;
	n = SyStrlen(zName);
	/* Return the current file name */
	ph7_result_string(pCtx,zName,(int)n);
	return PH7_OK;
}
/* void (*xRewindDir)(void *) */
static void UnixDir_Rewind(void *pUserData)
{
	rewinddir((DIR *)pUserData);
}
/* ph7_int64 (*xRead)(void *,void *,ph7_int64); */
static ph7_int64 UnixFile_Read(void *pUserData,void *pBuffer,ph7_int64 nDatatoRead)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	ssize_t nRd;
	nRd = read(SX_PTR_TO_INT(pUserData),pBuffer,(size_t)nDatatoRead);
	if( nRd < 0 ){
		/* An IO error. EOF is read()'s ZERO and rides through as one: it is not a
		 * failure, and the readers above need to tell the two apart — fread() at
		 * EOF is php's "" and only a real error is its false. Every consumer of
		 * this driver stops on `< 1`, so both still end a read loop. The Windows
		 * driver already answers this way (ReadFile succeeds with 0 bytes). */
		return -1;
	}
	return (ph7_int64)nRd;
}
/* ph7_int64 (*xWrite)(void *,const void *,ph7_int64); */
static ph7_int64 UnixFile_Write(void *pUserData,const void *pBuffer,ph7_int64 nWrite)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	const char *zData = (const char *)pBuffer;
	int fd = SX_PTR_TO_INT(pUserData);
	ph7_int64 nCount;
	ssize_t nWr;
	nCount = 0;
	for(;;){
		if( nWrite < 1 ){
			break;
		}
		nWr = write(fd,zData,(size_t)nWrite);
		if( nWr < 1 ){
			/* IO error */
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
static int UnixFile_Seek(void *pUserData,ph7_int64 iOfft,int whence)
{
	off_t iNew;
	switch(whence){
	case 1:/*SEEK_CUR*/
		whence = SEEK_CUR;
		break;
	case 2: /* SEEK_END */
		whence = SEEK_END;
		break;
	case 0: /* SEEK_SET */
	default:
		whence = SEEK_SET;
		break;
	}
	iNew = lseek(SX_PTR_TO_INT(pUserData),(off_t)iOfft,whence);
	if( iNew < 0 ){
		return -1;
	}
	return PH7_OK;
}
/* int (*xLock)(void *,int) — see the lock_type value space in ph7.h */
static int UnixFile_Lock(void *pUserData,int lock_type)
{
	int fd = SX_PTR_TO_INT(pUserData);
	int op;
	int rc;
	if( lock_type < 0 ){
		/* Unlock the file */
		op = LOCK_UN;
	}else{
		op = (lock_type == PH7_IO_LOCK_EX || lock_type == PH7_IO_LOCK_EX_NB) ? LOCK_EX : LOCK_SH;
		if( lock_type == PH7_IO_LOCK_SH_NB || lock_type == PH7_IO_LOCK_EX_NB ){
			op |= LOCK_NB;
		}
	}
	rc = flock(fd,op);
	if( rc == 0 ){
		return PH7_OK;
	}
	/* A non-blocking request that another holder refused is php's $would_block,
	 * not an IO failure. (EWOULDBLOCK and EAGAIN are the same value on every
	 * platform this driver builds for.) */
	if( errno == EWOULDBLOCK ){
		return SXERR_BUSY;
	}
	return -1;
}
/* ph7_int64 (*xTell)(void *) */
static ph7_int64 UnixFile_Tell(void *pUserData)
{
	off_t iNew;
	iNew = lseek(SX_PTR_TO_INT(pUserData),0,SEEK_CUR);
	return (ph7_int64)iNew;
}
/* int (*xTrunc)(void *,ph7_int64) */
static int UnixFile_Trunc(void *pUserData,ph7_int64 nOfft)
{
	int rc;
	rc = ftruncate(SX_PTR_TO_INT(pUserData),(off_t)nOfft);
	if( rc != 0 ){
		return -1;
	}
	return PH7_OK;
}
/* int (*xSync)(void *); */
static int UnixFile_Sync(void *pUserData)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	int rc;
	rc = fsync(SX_PTR_TO_INT(pUserData));
	return rc == 0 ? PH7_OK : - 1;
}
/* int (*xStat)(void *,ph7_value *,ph7_value *) */
static int UnixFile_Stat(void *pUserData,ph7_value *pArray,ph7_value *pWorker)
{
	struct stat st;
	int rc;
	rc = fstat(SX_PTR_TO_INT(pUserData),&st);
	if( rc != 0 ){
	 return -1;
	}
	/* dev */
	ph7_value_int64(pWorker,(ph7_int64)st.st_dev);
	ph7_array_add_strkey_elem(pArray,"dev",pWorker); /* Will make it's own copy */
	/* ino */
	ph7_value_int64(pWorker,(ph7_int64)st.st_ino);
	ph7_array_add_strkey_elem(pArray,"ino",pWorker); /* Will make it's own copy */
	/* mode */
	ph7_value_int(pWorker,(int)st.st_mode);
	ph7_array_add_strkey_elem(pArray,"mode",pWorker);
	/* nlink */
	ph7_value_int(pWorker,(int)st.st_nlink);
	ph7_array_add_strkey_elem(pArray,"nlink",pWorker); /* Will make it's own copy */
	/* uid,gid,rdev */
	ph7_value_int(pWorker,(int)st.st_uid);
	ph7_array_add_strkey_elem(pArray,"uid",pWorker);
	ph7_value_int(pWorker,(int)st.st_gid);
	ph7_array_add_strkey_elem(pArray,"gid",pWorker);
	ph7_value_int(pWorker,(int)st.st_rdev);
	ph7_array_add_strkey_elem(pArray,"rdev",pWorker);
	/* size */
	ph7_value_int64(pWorker,(ph7_int64)st.st_size);
	ph7_array_add_strkey_elem(pArray,"size",pWorker); /* Will make it's own copy */
	/* atime */
	ph7_value_int64(pWorker,(ph7_int64)st.st_atime);
	ph7_array_add_strkey_elem(pArray,"atime",pWorker); /* Will make it's own copy */
	/* mtime */
	ph7_value_int64(pWorker,(ph7_int64)st.st_mtime);
	ph7_array_add_strkey_elem(pArray,"mtime",pWorker); /* Will make it's own copy */
	/* ctime */
	ph7_value_int64(pWorker,(ph7_int64)st.st_ctime);
	ph7_array_add_strkey_elem(pArray,"ctime",pWorker); /* Will make it's own copy */
	/* blksize,blocks */
	ph7_value_int(pWorker,(int)st.st_blksize);
	ph7_array_add_strkey_elem(pArray,"blksize",pWorker);
	ph7_value_int(pWorker,(int)st.st_blocks);
	ph7_array_add_strkey_elem(pArray,"blocks",pWorker);
	return PH7_OK;
}
/* Export the file:// stream */
PH7_PRIVATE const ph7_io_stream sUnixFileStream = {
	"file", /* Stream name */
	PH7_IO_STREAM_VERSION,
	UnixFile_Open,  /* xOpen */
	UnixDir_Open,   /* xOpenDir */
	UnixFile_Close, /* xClose */
	UnixDir_Close,  /* xCloseDir */
	UnixFile_Read,  /* xRead */
	UnixDir_Read,   /* xReadDir */
	UnixFile_Write, /* xWrite */
	UnixFile_Seek,  /* xSeek */
	UnixFile_Lock,  /* xLock */
	UnixDir_Rewind, /* xRewindDir */
	UnixFile_Tell,  /* xTell */
	UnixFile_Trunc, /* xTrunc */
	UnixFile_Sync,  /* xSeek */
	UnixFile_Stat   /* xStat */
};
/*
 * The native stack the calling thread compiles on, as far as the process can
 * know it: from the address of a local here down by the stack's resource limit
 * (the main thread's; a thread or a coroutine stack lies elsewhere, and the
 * caller checks it is inside before trusting it). Answers 0 when unknown.
 */
PH7_PRIVATE int PH7_OsStackBounds(const char **pzLow,const char **pzHigh)
{
	struct rlimit sLimit;
	const char *zHere = (const char *)__builtin_frame_address(0);
	rlim_t nSize = 8u << 20;
	if( getrlimit(RLIMIT_STACK,&sLimit) == 0 && sLimit.rlim_cur != RLIM_INFINITY && sLimit.rlim_cur > 0 ){
		nSize = sLimit.rlim_cur;
	}
	if( (rlim_t)(uintptr_t)zHere <= nSize ){   /* (clang refuses `p - (char *)0`) */
		return 0;
	}
	*pzHigh = zHere;
	*pzLow = zHere - nSize;
	return 1;
}
#endif /* __UNIXES__ */
