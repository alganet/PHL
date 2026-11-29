/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <stdlib.h> /* strtoll: the php://fd/N number */

#ifdef __UNIXES__
#include <unistd.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <sys/file.h> /* flock: a descriptor's lock, PH7_StreamFdLock */
#include <signal.h>
#include <sys/socket.h>
#endif
#ifdef __WINNT__
#include <io.h>     /* _lseeki64/_chsize_s: the positional ops of a std descriptor */
#endif
/*
 * Section:
 *    Built-in IO stream drivers: php://, data://, pipe (popen) and the
 *    standard stream exporters. The file:// driver lives in
 *    vfs_unix.c/vfs_win.c; vfs.c owns registration.
 * Status:
 *    Stable.
 */
#if !defined(PH7_DISABLE_BUILTIN_FUNC) || !defined(PH7_DISABLE_DISK_IO)
#ifndef PH7_DISABLE_DISK_IO
/*
 * The following defines are mostly used by the UNIX built and have
 * no particular meaning on windows.
 */
#ifndef STDIN_FILENO
#define STDIN_FILENO	0
#endif
#ifndef STDOUT_FILENO
#define STDOUT_FILENO	1
#endif
#ifndef STDERR_FILENO
#define STDERR_FILENO	2
#endif
/*
 * php:// Accessing various I/O streams
 * According to the PHP langage reference manual
 * PHP provides a number of miscellaneous I/O streams that allow access to PHP's own input
 * and output streams, the standard input, output and error file descriptors.
 * php://stdin, php://stdout and php://stderr:
 *  Allow direct access to the corresponding input or output stream of the PHP process.
 *  The stream references a duplicate file descriptor, so if you open php://stdin and later
 *  close it, you close only your copy of the descriptor-the actual stream referenced by STDIN is unaffected.
 *  php://stdin is read-only, whereas php://stdout and php://stderr are write-only.
 * php://output
 *  php://output is a write-only stream that allows you to write to the output buffer
 *  mechanism in the same way as print and echo.
 */
typedef struct ph7_stream_data ph7_stream_data;
 /* The following structure is the private data associated with the php:// stream */
struct ph7_stream_data
{
	ph7_vm *pVm; /* VM that own this instance */
	int iType;   /* Stream type */
	union{
		void *pHandle; /* Stream handle */
		ph7_output_consumer sConsumer; /* VM output consumer */
	}x;
	SyBlob sMem;     /* MEMORY type: backing buffer */
	sxu32 nCur;      /* MEMORY type: read/write cursor */
	/* MEMORY type: php's TEMP_STREAM_READONLY -- a php://memory or php://temp
	 * whose MODE STRING held none of `w`, `a` or `+`. Such a stream refuses
	 * both writes and truncation, silently, and stats as 0100444 where a
	 * writable one is 0100666. `x` and `c` land on the read-only side of that
	 * test even though they are write modes, which is php's own rule and not a
	 * transcription slip; in flag terms it is "no RDWR, no TRUNC, no APPEND".
	 * A data:// payload is NOT one of these -- php builds it writable and only
	 * its wrapper's missing writer refuses fwrite(). */
	int bReadOnly;
	int bAppend;     /* MEMORY type: php's TEMP_STREAM_APPEND -- an `a` in the mode
	                  * string, so every write lands at the END whatever the
	                  * position a seek left (php://temp "a+": "hello", seek 0,
	                  * "world" is "helloworld") */
	sxi64 nMaxMem;   /* MEMORY type, php://temp only: its maxmemory (2MB unless the
	                  * name says `/maxmemory:N`). php moves the content to a temp
	                  * FILE on the first write whose position plus length reaches
	                  * it, and that file is not in append mode -- PHL stays in
	                  * memory and only drops bAppend there, the part a script sees. */
	int bSpilled;    /* MEMORY type, php://temp: the write that reached maxmemory has
	                  * happened -- php's spill to a temp FILE, once, which takes a
	                  * resource number of its own (the content stays here) */
	int bTemp;       /* MEMORY type: opened as php://temp rather than php://memory.
	                  * php's temp stream is a WRAPPER whose read copies the inner
	                  * memory stream's eof flag, so it reports the end one read
	                  * EARLIER than a bare php://memory does -- the two devices
	                  * are one here, and this is the difference between them. */
	/* FILTER type: php://filter/…/resource=… is not a stream of its own — it is
	 * the stream named by `resource=` with a chain wrapped around it. The chain
	 * lives on this io_private, so every read and write below goes through
	 * PH7_StreamRead/PH7_StreamWrite and is filtered on the way. */
	io_private *pInner;
	/* STDIN/STDOUT/STDERR and OUTPUT: where php says the stream IS. php's
	 * stream layer keeps a position for every stream and only asks the device
	 * when it seeks, so this is a COUNTER rather than a query -- and it starts
	 * at whatever the descriptor answered when it was opened, which is -1 when
	 * the descriptor is a pipe or a terminal. That negative start is visible:
	 * php's ftell(php://stdout) is `false` on a pipe and `1` after a two-byte
	 * write, and both fall straight out of counting from -1. */
	ph7_int64 iPos;
	int iFd;      /* STD* types: the descriptor number behind the handle */
	int bNoSeek;  /* STD* types: that descriptor could not say where it was */
	int bOwnFd;   /* php://fd/N: iFd is this stream's OWN dup() of N, read and
	               * written like any descriptor and closed with the stream */
};
/*
 * Allocate a new instance of the ph7_stream_data structure.
 */
static ph7_stream_data * PHPStreamDataInit(ph7_vm *pVm,int iType)
{
	ph7_stream_data *pData;
	if( pVm == 0 ){
		return 0;
	}
	/* Allocate a new instance */
	pData = (ph7_stream_data *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(ph7_stream_data));
	if( pData == 0 ){
		return 0;
	}
	/* Zero the structure */
	SyZero(pData,sizeof(ph7_stream_data));
	/* Initialize fields */
	pData->iType = iType;
	SyBlobInit(&pData->sMem,&pVm->sAllocator);
	pData->nCur = 0;
	pData->bReadOnly = 0;
	pData->iPos = 0;
	pData->iFd = -1;
	pData->bNoSeek = 0;
	if( iType == PH7_IO_STREAM_MEMORY ){
		/* Nothing else to set up: the buffer is the stream */
	}else if( iType == PH7_IO_STREAM_OUTPUT ){
		/* Point to the default VM consumer routine. */
		pData->x.sConsumer = pVm->sVmConsumer;
	}else{
#ifdef __WINNT__
		DWORD nChannel;
		switch(iType){
		case PH7_IO_STREAM_STDOUT:	nChannel = STD_OUTPUT_HANDLE; break;
		case PH7_IO_STREAM_STDERR:  nChannel = STD_ERROR_HANDLE; break;
		default:
			nChannel = STD_INPUT_HANDLE;
			break;
		}
		pData->x.pHandle = GetStdHandle(nChannel);
		/* The CRT descriptor beside that handle, for the positional ops -- but
		 * only when there IS a standard handle. A host with none (a GUI process
		 * that never had a console) leaves the CRT descriptor unopened, and the
		 * CRT's answer to a call on one of those is its invalid-parameter
		 * handler rather than an error code. */
		if( pData->x.pHandle != NULL && pData->x.pHandle != INVALID_HANDLE_VALUE ){
			pData->iFd = iType == PH7_IO_STREAM_STDOUT ? 1 : (iType == PH7_IO_STREAM_STDERR ? 2 : 0);
			pData->iPos = (ph7_int64)_lseeki64(pData->iFd,0,SEEK_CUR);
		}else{
			pData->iPos = -1;
		}
		pData->bNoSeek = pData->iPos < 0;
#else
		/* Assume an UNIX system */
		int ifd = STDIN_FILENO;
		switch(iType){
		case PH7_IO_STREAM_STDOUT:  ifd = STDOUT_FILENO; break;
		case PH7_IO_STREAM_STDERR:  ifd = STDERR_FILENO; break;
		default:
			break;
		}
		pData->x.pHandle = SX_INT_TO_PTR(ifd);
		pData->iFd = ifd;
		/* php asks the descriptor where it is exactly once, at open, and keeps
		 * the answer -- including the -1 a pipe or a terminal gives back. */
		pData->iPos = (ph7_int64)lseek(ifd,0,SEEK_CUR);
		pData->bNoSeek = pData->iPos < 0;
#endif
	}
	pData->pVm = pVm;
	return pData;
}
/*
 * Implementation of the php:// IO streams routines
 * Status:
 *   Stable.
 */
/*
 * php://filter/<spec>/resource=<uri>. The resource is opened through the
 * ordinary device dispatch and the spec's filters are attached to it; what this
 * device hands back is a PROXY whose reads and writes go through that handle,
 * which is what makes the chain apply to file_get_contents(), include and every
 * other opener without one of them knowing about filters at all.
 */
static void PHPStreamData_Close(void *pHandle);
static int PHPStreamFilterOpen(const char *zSpec,int nSpec,int iMode,ph7_vm *pVm,
	ph7_stream_data **ppData)
{
	const ph7_io_stream *pInnerStream;
	const char *zRes = 0;
	ph7_stream_data *pData;
	io_private *pInner;
	SyBlob sRes;
	int nRes = 0,i,iChains = 0;
	/* php looks for `/resource=` and cuts the filter list there. When the path
	 * BEGINS with `resource=` it takes the resource and leaves the list alone —
	 * so the resource's own path segments are then tried as filter names, which
	 * is exactly what php warns about. */
	for( i = 0 ; i + 10 <= nSpec ; i++ ){
		if( zSpec[i] == '/' && SyMemcmp(&zSpec[i+1],"resource=",9) == 0 ){
			zRes = &zSpec[i+10];
			nRes = nSpec - (i + 10);
			nSpec = i;
			break;
		}
	}
	if( zRes == 0 ){
		if( nSpec >= 9 && SyMemcmp(zSpec,"resource=",9) == 0 ){
			zRes = &zSpec[9];
			nRes = nSpec - 9;
		}else{
			PH7_VmThrowError(pVm,pVm->pCalleeName,PH7_CTX_WARNING,"No URL resource specified");
			return -1;
		}
	}
	if( iMode & (PH7_IO_OPEN_RDONLY|PH7_IO_OPEN_RDWR) ){
		iChains |= PHL_STREAM_FILTER_READ;
	}
	if( iMode & (PH7_IO_OPEN_WRONLY|PH7_IO_OPEN_RDWR|PH7_IO_OPEN_APPEND) ){
		iChains |= PHL_STREAM_FILTER_WRITE;
	}
	pData = PHPStreamDataInit(pVm,PH7_IO_STREAM_FILTER);
	if( pData == 0 ){
		return -1;
	}
	pInner = (io_private *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(io_private));
	if( pInner ){
		SyZero(pInner,sizeof(io_private));
	}
	if( pInner == 0 ){
		PHPStreamData_Close((void *)pData);
		return -1;
	}
	/* The dispatch wants a NUL-terminated URI and mutates the pointer it is
	 * handed, so the resource is copied out of the path first. */
	SyBlobInit(&sRes,&pVm->sAllocator);
	SyBlobAppend(&sRes,zRes,(sxu32)nRes);
	SyBlobNullAppend(&sRes);
	{
		const char *zPath = (const char *)SyBlobData(&sRes);
		int bForInclude = pVm->bUwrapInclude;   /* (the inner open resets it) */
		pInnerStream = PH7_VmGetStreamDevice(pVm,&zPath,nRes);
		InitIOPrivate(pVm,pInnerStream,pInner);
		/* php opens the resource with the outer open's own options, so an
		 * include's resource is opened FOR an include -- allow_url_include
		 * applies to a data:// or http:// one -- and without REPORT_ERRORS. */
		pVm->bOpenForInclude = pVm->bUwrapInclude;
		pVm->bOpenInner = 1;
		pInner->pHandle = pInnerStream
			? PH7_StreamOpenHandle(pVm,pInnerStream,zPath,iMode,FALSE,0,FALSE,0,0)
			: 0;
		if( pInner->pHandle == 0 ){
			SyBlobRelease(&sRes);
			SyMemBackendFree(&pVm->sAllocator,pInner);
			PHPStreamData_Close((void *)pData);
			return -1;
		}
		SetIOPrivateOpenedAs(pInner,zRes,nRes,"r",1);
		if( bForInclude && !pVm->bUwrapOpened ){
			/* php's opened_path is the INNER stream's: an include registers the
			 * resource it read -- __FILE__, get_included_files(), the
			 * include_once identity -- rather than the php://filter url (a
			 * userland resource's own opened_path, set above, stands) */
			SyBlobReset(&pVm->sUwrapOpened);
			SyBlobAppend(&pVm->sUwrapOpened,zRes,(sxu32)nRes);
			pVm->bUwrapOpened = 1;
		}
		/* php's filter wrapper hands back the stream it opened, so the handle
		 * a userland filter sees as `$this->stream` is the script's resource
		 * under the same number: the inner open's, which the outer open passes
		 * on. The proxy holds one count of its own, so a value made for a
		 * filter call cannot close the handle when it goes. */
		PH7_VmResourceBorn(pVm,(void *)pInner);
		pVm->nOpenResId = PH7_VmResourceId(pVm,(void *)pInner);
		pInner->nValRef = 1;
	}
	SyBlobRelease(&sRes);
	pData->pInner = pInner;
	PH7_StreamFilterParseUrl(pVm,zSpec,nSpec,pInner,iChains);
	*ppData = pData;
	return PH7_OK;
}
/*
 * php's memory devices do not read a mode the way every other stream does.
 * `php_stream_url_wrap_php` asks one question of the whole string --
 * `strpbrk(mode, "wa+")` -- so a `w`, an `a` or a `+` ANYWHERE in it builds a
 * writable buffer and nothing else does. Position is not part of it and neither
 * is the ordinary first-character grammar: `"rw"`, `"+r"` and `"bw"` are all
 * writable, and `"r"`, `"rb"`, `"x"` and `"c"` are all read-only even though
 * two of those are write modes anywhere else. The test is case-SENSITIVE --
 * `"W"` and `"A"` are read-only -- and the mode the stream then REPORTS is
 * decided the same way: any lowercase `a` in the string makes it `a+b`, any
 * other writable spelling `w+b`, and a read-only one `rb`.
 *
 * Both answers come from here so the two cannot drift: reading the parsed FLAG
 * bits instead cost `"rw"` its writes -- composer's BufferIO opens exactly that
 * and every line it captured came back empty.
 */
PH7_PRIVATE void PH7_PhpMemoryMode(const char *zMode,int nMode,int *pbWrite,int *pbAppend)
{
	int i,bWrite = 0,bAppend = 0;
	for( i = 0 ; zMode && i < nMode && zMode[i] != 0 ; ++i ){
		if( zMode[i] == 'a' ){
			bAppend = 1;
			bWrite = 1;
		}else if( zMode[i] == 'w' || zMode[i] == '+' ){
			bWrite = 1;
		}
	}
	if( pbWrite ){
		*pbWrite = bWrite;
	}
	if( pbAppend ){
		*pbAppend = bAppend;
	}
}
/* Does this php:// name say EXACTLY zWant? php matches its sub-stream names
 * whole (case-insensitively) rather than by prefix, and only `temp` may carry
 * anything after it. */
static int PhpStreamNameIs(const SyString *pName,const char *zWant)
{
	sxu32 n = SyStrlen(zWant);
	return pName->nByte == n && SyStrnicmp(pName->zString,zWant,n) == 0;
}
/*
 * php://fd/N: a dup() of descriptor N, which php's command line opens as a
 * plain STDIO stream -- readable, writable, closed on its own without touching
 * N. The number is read the way strtol() reads it (leading blanks and a sign
 * pass) and must be ALL of what follows `fd/`; the three refusals are the
 * wrapper's reasons for the caller's "Failed to open stream".
 */
static int PHPStreamFdOpen(const char *zNum,ph7_value *pResource,void **ppHandle)
{
	ph7_vm *pVm = pResource ? pResource->pVm : 0;
	ph7_stream_data *pData;
	char zMsg[160];
	char *zEnd = 0;
	sxi64 iOrig,nTable;
	int fd;
	if( pVm == 0 ){
		return -1;
	}
	iOrig = (sxi64)strtoll(zNum,&zEnd,10);
	if( zEnd == zNum || *zEnd != 0 ){
		PH7_StreamSetOpenError(pVm,"php://fd/ stream must be specified in the form php://fd/<orig fd>");
		return -1;
	}
#ifdef __UNIXES__
	nTable = (sxi64)getdtablesize();
#else
	nTable = 0x7fffffff;
#endif
	if( iOrig < 0 || iOrig >= nTable ){
		SyBufferFormat(zMsg,sizeof(zMsg),
			"The file descriptors must be non-negative numbers smaller than %qd",nTable);
		PH7_StreamSetOpenErrorCopy(pVm,zMsg);
		return -1;
	}
#ifdef __WINNT__
	fd = _dup((int)iOrig);
#else
	fd = dup((int)iOrig);
#endif
	if( fd == -1 ){
		int iErr = errno;
		SyBufferFormat(zMsg,sizeof(zMsg),
			"Error duping file descriptor %qd; possibly it doesn't exist: [%d]: %s",
			iOrig,iErr,VfsStrerror(iErr));
		PH7_StreamSetOpenErrorCopy(pVm,zMsg);
		return -1;
	}
	pData = PHPStreamDataInit(pVm,PH7_IO_STREAM_STDOUT);
	if( pData == 0 ){
#ifdef __WINNT__
		_close(fd);
#else
		close(fd);
#endif
		return -1;
	}
	pData->iFd = fd;
	pData->bOwnFd = 1;
#ifdef __WINNT__
	pData->x.pHandle = (void *)_get_osfhandle(fd);
	pData->iPos = (ph7_int64)_lseeki64(fd,0,SEEK_CUR);
#else
	pData->x.pHandle = SX_INT_TO_PTR(fd);
	pData->iPos = (ph7_int64)lseek(fd,0,SEEK_CUR);
#endif
	pData->bNoSeek = pData->iPos < 0;
	*ppHandle = (void *)pData;
	return PH7_OK;
}
/*
 * php://stdin, php://input and php://fd/N read what the PROCESS was handed,
 * so php refuses to include one unless allow_url_include says so -- the same
 * switch a remote url answers to. The include's open reports no errors of its
 * own, so the refusal is the caller's plain "operation failed".
 */
static int PhpStreamIncludeRefused(ph7_value *pResource)
{
	ph7_vm *pVm = pResource ? pResource->pVm : 0;
	return pVm != 0 && pVm->bUwrapInclude && !PH7_VmIniGetBool(pVm,"allow_url_include",0);
}
/*
 * php's zend_argument_value_error(2, ...) for php://temp/maxmemory:<negative>:
 * the message names the function the SCRIPT called and that function's own
 * second parameter (fopen()'s $mode, file_get_contents()'s $use_include_path).
 */
static void PhpStreamNegativeMaxMemory(ph7_value *pResource)
{
	ph7_vm *pVm = pResource ? pResource->pVm : 0;
	SyString *pFn;
	SyString sParam;
	const char *zSig = 0;
	SyBlob sMsg;
	if( pVm == 0 ){
		return;
	}
	pFn = pVm->pCalleeName;
	SyBlobInit(&sMsg,&pVm->sAllocator);
	if( pFn && pFn->nByte > 0 ){
		sxu32 i;
		for( i = 0 ; i + 1 < pFn->nByte ; ++i ){
			if( pFn->zString[i] == ':' && pFn->zString[i+1] == ':' ){
				break;
			}
		}
		if( i + 1 < pFn->nByte ){
			/* A native METHOD (SplFileObject::__construct): its signature is
			 * the class's, not the function table's. */
			ph7_class *pClass = PH7_VmExtractClass(pVm,pFn->zString,i,0,0);
			ph7_class_method *pMeth = pClass
				? PH7_ClassExtractMethod(pClass,&pFn->zString[i+2],pFn->nByte - i - 2) : 0;
			if( pMeth && pMeth->sFunc.pNative ){
				zSig = pMeth->sFunc.pNative->zSig;
			}
		}else{
			zSig = PH7_VmBuiltinSigLookup(pFn->zString,pFn->nByte,0);
		}
		SyBlobFormat(&sMsg,"%z(): ",pFn);
	}
	if( zSig && PH7_VmSigParamName(zSig,1,&sParam) ){
		SyBlobFormat(&sMsg,"Argument #2 ($%z) must be greater than or equal to 0",&sParam);
	}else{
		SyBlobFormat(&sMsg,"Argument #2 must be greater than or equal to 0");
	}
	/* An opener has no status channel of its own: the throw is parked for the
	 * executor to land, and the caller's open warning stays quiet for it. */
	VmBoundaryPark(pVm,VmThrowBuiltinError(pVm,"ValueError",sizeof("ValueError")-1,&sMsg));
}
/* int (*xOpen)(const char *,int,ph7_value *,void **) */
static int PHPStreamData_Open(const char *zName,int iMode,ph7_value *pResource,void ** ppHandle)
{
	ph7_stream_data *pData;
	SyString sStream;
	int iOpenFlags = iMode;   /* iMode is overwritten with the sub-stream below */
	int bTemp = 0;
	sxi64 nMaxMem = 0;
	if( SyStrnicmp(zName,"filter",sizeof("filter")-1) == 0
	 && (zName[6] == '/' || zName[6] == 0) ){
		int rc;
		if( zName[6] == 0 ){
			/* php://filter with nothing behind it is not a stream at all. */
			if( pResource && pResource->pVm ){
				PH7_VmThrowError(pResource->pVm,pResource->pVm->pCalleeName,
					PH7_CTX_WARNING,"Invalid php:// URL specified");
			}
			return -1;
		}
		if( pResource == 0 || pResource->pVm == 0 ){
			return -1;
		}
		rc = PHPStreamFilterOpen(&zName[7],(int)SyStrlen(&zName[7]),iMode,pResource->pVm,&pData);
		if( rc != PH7_OK ){
			return -1;
		}
		*ppHandle = (void *)pData;
		return PH7_OK;
	}
	if( SyStrnicmp(zName,"fd/",sizeof("fd/")-1) == 0 ){
		if( PhpStreamIncludeRefused(pResource) ){
			return -1;
		}
		return PHPStreamFdOpen(&zName[3],pResource,ppHandle);
	}
	/* The name is matched as written: php trims nothing, so `php:// memory`
	 * and `php://memory ` name no stream at all. */
	SyStringInitFromBuf(&sStream,zName,SyStrlen(zName));
	/* Stream to open. Every name but `temp` has to match EXACTLY: php refuses
	 * `php://memoryx`, `php://memory/` and `php://inputx` outright, and a
	 * prefix test accepted all three -- `php://memoryx` opened a memory stream
	 * where php has none. `temp` is php's one exception, because
	 * `php://temp/maxmemory:1024` names the same device (and php accepts
	 * `php://tempx` with it, prefix and all). */
	if( PhpStreamNameIs(&sStream,"stdin") ){
		iMode = PH7_IO_STREAM_STDIN;
	}else if( PhpStreamNameIs(&sStream,"output") ){
		iMode = PH7_IO_STREAM_OUTPUT;
	}else if( PhpStreamNameIs(&sStream,"stdout") ){
		iMode = PH7_IO_STREAM_STDOUT;
	}else if( PhpStreamNameIs(&sStream,"stderr") ){
		iMode = PH7_IO_STREAM_STDERR;
	}else if( PhpStreamNameIs(&sStream,"input") ){
		iMode = PH7_IO_STREAM_INPUT;
	}else if( PhpStreamNameIs(&sStream,"memory")
	       || SyStrnicmp(sStream.zString,"temp",sizeof("temp")-1) == 0 ){
		/* php://memory and php://temp (PHL keeps temp fully in memory —
		 * php's 2MB disk spill is a memory-pressure detail, recorded) */
		iMode = PH7_IO_STREAM_MEMORY;
		bTemp = SyStrnicmp(sStream.zString,"temp",sizeof("temp")-1) == 0;
		if( bTemp ){
			/* php: PHP_STREAM_MAX_MEM, or strtol() of what follows `/maxmemory:`. */
			nMaxMem = 2 * 1024 * 1024;
			if( sStream.nByte >= 4 + 11
			 && SyStrnicmp(&sStream.zString[4],"/maxmemory:",11) == 0 ){
				/* strtol() of the rest -- leading blanks and a sign pass, and
				 * whatever follows the digits is ignored -- and a NEGATIVE
				 * size is a ValueError on the calling function's second
				 * argument, whatever that argument is. */
				nMaxMem = (sxi64)strtoll(&sStream.zString[15],0,10);
				if( nMaxMem < 0 ){
					PhpStreamNegativeMaxMemory(pResource);
					return -1;
				}
			}
		}
	}else{
		/* An unknown php:// name is php's own diagnostic, raised BESIDE the
		 * caller's "Failed to open stream" rather than instead of it — the same
		 * sentence the empty `php://filter` above already raised. */
		if( pResource && pResource->pVm ){
			PH7_VmThrowError(pResource->pVm,pResource->pVm->pCalleeName,
				PH7_CTX_WARNING,"Invalid php:// URL specified");
		}
		return -1;
	}
	if( (iMode == PH7_IO_STREAM_STDIN || iMode == PH7_IO_STREAM_INPUT)
	 && PhpStreamIncludeRefused(pResource) ){
		return -1;
	}
	/* Create our handle */
	pData = PHPStreamDataInit(pResource?pResource->pVm:0,iMode);
	if( pData == 0 ){
		return -1;
	}
	pData->bTemp = bTemp;
	pData->nMaxMem = nMaxMem;
	pData->bReadOnly = iMode == PH7_IO_STREAM_INPUT;
	if( iMode == PH7_IO_STREAM_INPUT && pResource && pResource->pVm ){
		/* the first open takes the body from the client */
		pResource->pVm->bHttpBodyTaken = 1;
	}
	if( iMode == PH7_IO_STREAM_INPUT && pResource && pResource->pVm
	 && SyBlobLength(&pResource->pVm->sHttpBody) > 0 ){
		/* a server request's body: every open reads it from the start */
		SyBlobAppend(&pData->sMem,SyBlobData(&pResource->pVm->sHttpBody),
			SyBlobLength(&pResource->pVm->sHttpBody));
	}
	if( iMode == PH7_IO_STREAM_MEMORY ){
		/* The caller's own spelling, armed for the length of this open. Only an
		 * opener that HAS one arms it; every other is C with fixed flags, and
		 * for those the flag bits are the only thing there is to ask. */
		const char *zAsk = (pResource && pResource->pVm) ? pResource->pVm->zOpenMode : 0;
		if( zAsk && zAsk[0] ){
			int bWrite = 0,bAppend = 0;
			PH7_PhpMemoryMode(zAsk,(int)SyStrlen(zAsk),&bWrite,&bAppend);
			pData->bReadOnly = !bWrite;
			pData->bAppend = bAppend;
		}else{
			pData->bReadOnly =
				(iOpenFlags & (PH7_IO_OPEN_RDWR|PH7_IO_OPEN_TRUNC|PH7_IO_OPEN_APPEND)) == 0;
		}
	}
	/* Make the handle public */
	*ppHandle = (void *)pData;
	return PH7_OK;
}
/* ph7_int64 (*xRead)(void *,void *,ph7_int64) */
static ph7_int64 PHPStreamData_Read(void *pHandle,void *pBuffer,ph7_int64 nDatatoRead)
{
	ph7_stream_data *pData = (ph7_stream_data *)pHandle;
	if( pData == 0 ){
		return -1;
	}
	if( pData->iType >= PH7_IO_STREAM_STDIN && pData->iType <= PH7_IO_STREAM_STDERR ){
		PH7_VfsStatChanged(); /* php's stdio read: see PH7_VfsStatEpoch */
	}
	if( pData->iType == PH7_IO_STREAM_FILTER ){
		/* Through the shared reader, which is where the chain runs. */
		return PH7_StreamRead(pData->pInner,pBuffer,nDatatoRead);
	}
	if( pData->iType == PH7_IO_STREAM_MEMORY || pData->iType == PH7_IO_STREAM_INPUT ){
		sxu32 nAvail = SyBlobLength(&pData->sMem);
		sxu32 nRead;
		if( pData->nCur >= nAvail ){
			return 0; /* EOF */
		}
		nRead = nAvail - pData->nCur;
		if( (ph7_int64)nRead > nDatatoRead ){
			nRead = (sxu32)nDatatoRead;
		}
		SyMemcpy((const char *)SyBlobData(&pData->sMem) + pData->nCur,pBuffer,nRead);
		pData->nCur += nRead;
		return (ph7_int64)nRead;
	}
	if( pData->iType != PH7_IO_STREAM_STDIN && !pData->bOwnFd ){
		/* Forbidden */
		return -1;
	}
#ifdef __WINNT__
	{
		DWORD nRd;
		BOOL rc;
		rc = ReadFile(pData->x.pHandle,pBuffer,(DWORD)nDatatoRead,&nRd,0);
		if( !rc ){
			/* IO error */
			return -1;
		}
		pData->iPos += (ph7_int64)nRd;
		return (ph7_int64)nRd;
	}
#elif defined(__UNIXES__)
	{
		ssize_t nRd;
		int fd;
		fd = SX_PTR_TO_INT(pData->x.pHandle);
		nRd = read(fd,pBuffer,(size_t)nDatatoRead);
		if( nRd < 0 ){
			return -1;
		}
		pData->iPos += (ph7_int64)nRd;
		/* ZERO is end of file, not an error — the contract every other device
		 * here keeps. Collapsing the two meant nothing could ever latch EOF on
		 * php://stdin, so `while (!feof(STDIN))` never ended. */
		return (ph7_int64)nRd;
	}
#else
	return -1;
#endif
}
/* ph7_int64 (*xWrite)(void *,const void *,ph7_int64) */
static ph7_int64 PHPStreamData_Write(void *pHandle,const void *pBuf,ph7_int64 nWrite)
{
	ph7_stream_data *pData = (ph7_stream_data *)pHandle;
	if( pData == 0 ){
		return -1;
	}
	if( pData->iType >= PH7_IO_STREAM_STDIN && pData->iType <= PH7_IO_STREAM_STDERR ){
		PH7_VfsStatChanged(); /* php's stdio write: see PH7_VfsStatEpoch */
	}
	if( pData->iType == PH7_IO_STREAM_FILTER ){
		return PH7_StreamWrite(pData->pInner,pBuf,nWrite);
	}
	if( pData->iType == PH7_IO_STREAM_STDIN ){
		/* Forbidden */
		return -1;
	}else if( pData->iType == PH7_IO_STREAM_MEMORY || pData->iType == PH7_IO_STREAM_INPUT ){
		sxu32 nLen,nEnd;
		if( pData->bReadOnly ){
			return -1;
		}
		nLen = SyBlobLength(&pData->sMem);
		if( pData->bTemp && !pData->bSpilled && nWrite > 0
		 && (sxi64)pData->nCur + nWrite >= pData->nMaxMem ){
			/* Where php's temp stream moves to a (non-append) file: the first
			 * write whose POSITION plus length reaches maxmemory (php seeks the
			 * new file back to that position, so only the append mode is lost).
			 * The file is a stream of php's own, and it takes the next resource
			 * number; the content stays in memory here. */
			pData->bSpilled = 1;
			pData->bAppend = 0;
			PH7_VmResourceSkip(pData->pVm);
		}
		if( pData->bAppend ){
			pData->nCur = nLen;
		}
		if( pData->nCur > nLen ){
			/* seek past end: php zero-fills the gap */
			static const char zZero[64] = {0};
			while( SyBlobLength(&pData->sMem) < pData->nCur ){
				sxu32 nPad = pData->nCur - SyBlobLength(&pData->sMem);
				if( nPad > sizeof(zZero) ){ nPad = sizeof(zZero); }
				if( SyBlobAppend(&pData->sMem,zZero,nPad) != SXRET_OK ){
					return -1;
				}
			}
			nLen = SyBlobLength(&pData->sMem);
		}
		nEnd = pData->nCur + (sxu32)nWrite;
		if( pData->nCur < nLen ){
			/* overwrite in place up to the current end */
			sxu32 nOver = nLen - pData->nCur;
			if( nOver > (sxu32)nWrite ){ nOver = (sxu32)nWrite; }
			SyMemcpy(pBuf,(char *)SyBlobData(&pData->sMem) + pData->nCur,nOver);
			if( nEnd > nLen ){
				if( SyBlobAppend(&pData->sMem,(const char *)pBuf + nOver,nEnd - nLen) != SXRET_OK ){
					return -1;
				}
			}
		}else{
			if( SyBlobAppend(&pData->sMem,pBuf,(sxu32)nWrite) != SXRET_OK ){
				return -1;
			}
		}
		pData->nCur = nEnd;
		return nWrite;
	}else if( pData->iType == PH7_IO_STREAM_OUTPUT ){
		ph7_output_consumer *pCons = &pData->x.sConsumer;
		int rc;
		/* Call the vm output consumer */
		rc = pCons->xConsumer(pBuf,(unsigned int)nWrite,pCons->pUserData);
		if( rc == PH7_ABORT ){
			return -1;
		}
		pData->iPos += nWrite;
		return nWrite;
	}
#ifdef __WINNT__
	{
		DWORD nWr;
		BOOL rc;
		rc = WriteFile(pData->x.pHandle,pBuf,(DWORD)nWrite,&nWr,0);
		if( !rc ){
			/* IO error */
			return -1;
		}
		pData->iPos += (ph7_int64)nWr;
		return (ph7_int64)nWr;
	}
#elif defined(__UNIXES__)
	{
		ssize_t nWr;
		int fd;
		fd = SX_PTR_TO_INT(pData->x.pHandle);
		nWr = write(fd,pBuf,(size_t)nWrite);
		if( nWr < 1 ){
			return -1;
		}
		pData->iPos += (ph7_int64)nWr;
		return (ph7_int64)nWr;
	}
#else
	return -1;
#endif
}
/* void (*xClose)(void *) */
static void PHPStreamData_Close(void *pHandle)
{
	ph7_stream_data *pData = (ph7_stream_data *)pHandle;
	ph7_vm *pVm;
	if( pData == 0 ){
		return;
	}
	pVm = pData->pVm;
	if( pData->iType == PH7_IO_STREAM_FILTER && pData->pInner ){
		/* The write chain closes while the device below is still open. */
		PH7_StreamFilterReleaseChains(pData->pInner);
		io_private *pIn = pData->pInner;
		if( pIn->pStream ){
			PH7_StreamCloseHandle(pIn->pStream,pIn->pHandle);
		}
		pData->pInner = 0;
		if( pIn->nValRef > 1 ){
			/* A filter kept its `$this->stream` past the call: the copy reads
			 * closed, and its last value gives the struct back. */
			MarkIOPrivateClosed(pIn);
			pIn->nValRef--;
		}else{
			SyBlobRelease(&pIn->sBuffer);
			SyBlobRelease(&pIn->sFilt);
			SyBlobRelease(&pIn->sUri);
			PH7_VmResourceForget(pVm,(void *)pIn);
			SyMemBackendFree(&pVm->sAllocator,pIn);
		}
	}
	if( pData->bOwnFd && pData->iFd >= 0 ){
#ifdef __WINNT__
		_close(pData->iFd);
#else
		close(pData->iFd);
#endif
	}
	SyBlobRelease(&pData->sMem);
	/* Free the instance */
	SyMemBackendFree(&pVm->sAllocator,pData);
}
/* int (*xSeek)(void *,ph7_int64,int) */
static int PHPStreamData_Seek(void *pHandle,ph7_int64 iOfft,int whence)
{
	ph7_stream_data *pData = (ph7_stream_data *)pHandle;
	ph7_int64 iNew;
	if( pData == 0 ){
		return -1;
	}
	if( pData->iType == PH7_IO_STREAM_FILTER ){
		return PH7_StreamSeekWrapped(pData->pInner,iOfft,whence);
	}
	if( pData->iType == PH7_IO_STREAM_OUTPUT ){
		/* php's output stream has no seek at all -- `fseek(): Stream does not
		 * support seeking`, which is what the unsupported code asks for. */
		return SXERR_NOTIMPLEMENTED;
	}
	if( pData->iType != PH7_IO_STREAM_MEMORY && pData->iType != PH7_IO_STREAM_INPUT ){
		/* A standard descriptor seeks exactly as far as the descriptor does,
		 * and php refuses the seek OUTRIGHT when the descriptor could not say
		 * where it was at open -- so `php -r … > pipe` warns while the same
		 * script redirected to a file seeks. */
		if( pData->bNoSeek ){
			return SXERR_NOTIMPLEMENTED;
		}
		{
#ifdef __WINNT__
			ph7_int64 iNewPos = pData->iFd < 0 ? -1
				: (ph7_int64)_lseeki64(pData->iFd,iOfft,whence);
#else
			ph7_int64 iNewPos = (ph7_int64)lseek(pData->iFd,(off_t)iOfft,whence);
#endif
			if( iNewPos < 0 ){
				return -1;
			}
			pData->iPos = iNewPos;
			return PH7_OK;
		}
	}
	switch(whence){
	case 1/*SEEK_CUR*/: iNew = (ph7_int64)pData->nCur + iOfft; break;
	case 2/*SEEK_END*/: iNew = (ph7_int64)SyBlobLength(&pData->sMem) + iOfft; break;
	default:            iNew = iOfft; break;
	}
	if( iNew < 0 ){
		return -1;
	}
	pData->nCur = (sxu32)iNew;
	return PH7_OK;
}
/* ph7_int64 (*xTell)(void *) */
static ph7_int64 PHPStreamData_Tell(void *pHandle)
{
	ph7_stream_data *pData = (ph7_stream_data *)pHandle;
	if( pData && pData->iType == PH7_IO_STREAM_FILTER ){
		/* Where the SCRIPT is on the wrapped stream: the device sits past
		 * whatever the chain has already produced and nobody has taken. */
		return PH7_StreamLogicalTell(pData->pInner);
	}
	if( pData == 0 ){
		return -1;
	}
	if( pData->iType != PH7_IO_STREAM_MEMORY && pData->iType != PH7_IO_STREAM_INPUT ){
		/* The COUNTER, not the descriptor: php never re-asks, which is why a
		 * write to a non-seekable stdout moves the position it reports even
		 * though nothing can seek there. */
		return pData->iPos;
	}
	return (ph7_int64)pData->nCur;
}
/* int (*xSync)(void *)
 *
 * Nothing on this device buffers, so a flush has nothing to do and SUCCEEDS --
 * which is what php answers for php://memory, php://temp, php://output and the
 * three standard descriptors. php://input is the one stream in the family whose
 * flush op FAILS, and `fflush(fopen(php://input))` is php's `false`. */
static int PHPStreamData_Sync(void *pHandle)
{
	ph7_stream_data *pData = (ph7_stream_data *)pHandle;
	if( pData == 0 ){
		return -1;
	}
	if( pData->iType == PH7_IO_STREAM_FILTER ){
		io_private *pIn = pData->pInner;
		if( pIn == 0 || pIn->pStream == 0 || pIn->pStream->xSync == 0 ){
			return PH7_OK;
		}
		return pIn->pStream->xSync(pIn->pHandle);
	}
	return pData->iType == PH7_IO_STREAM_INPUT ? -1 : PH7_OK;
}
/*
 * fsync() of php://stdin, php://stdout or php://stderr: those three are plain
 * descriptor streams in php, synced like a file (a pipe or a terminal answers a
 * silent false), where every other php:// stream is "Can't fsync this stream!".
 * Answers 1 synced, 0 failed, -1 not one of the three.
 */
PH7_PRIVATE int PH7_PhpStreamStdSync(const ph7_io_stream *pStream,void *pHandle)
{
	ph7_stream_data *pData = (ph7_stream_data *)pHandle;
	if( pStream != &sPHP_Stream || pData == 0 || pData->iFd < 0 ){
		return -1;
	}
	if( pData->iType < PH7_IO_STREAM_STDIN || pData->iType > PH7_IO_STREAM_STDERR ){
		return -1;
	}
#ifdef __WINNT__
	return _commit(pData->iFd) == 0;
#else
	return fsync(pData->iFd) == 0;
#endif
}
/* int (*xStat)(void *,ph7_value *,ph7_value *) */
static int PHPStreamData_Stat(void *pHandle,ph7_value *pArray,ph7_value *pWorker)
{
	ph7_stream_data *pData = (ph7_stream_data *)pHandle;
	if( pData == 0 ){
		return -1;
	}
	if( pData->iType == PH7_IO_STREAM_FILTER ){
		io_private *pIn = pData->pInner;
		if( pIn == 0 || pIn->pStream == 0 || pIn->pStream->xStat == 0 ){
			return -1;
		}
		return pIn->pStream->xStat(pIn->pHandle,pArray,pWorker);
	}
	if( pData->iType == PH7_IO_STREAM_MEMORY ){
		/* php's memory streams -- php://memory, php://temp and the data://
		 * payloads that share them -- answer a SYNTHETIC record describing no
		 * file at all: a regular-file mode of 0666, php's own 0xC device, and
		 * -1 in the three fields a buffer cannot have. Only the size is real.
		 * Read back from php 8.5.9 and confirmed identical on Windows. */
		ph7_int64 aVal[13];
		aVal[0]  = 0xC;                                   /* dev */
		aVal[1]  = 0;                                     /* ino */
		aVal[2]  = 0100000 | (pData->bReadOnly ? 0444 : 0666); /* mode: S_IFREG|… */
		aVal[3]  = 1;                                     /* nlink */
		aVal[4]  = 0;                                     /* uid */
		aVal[5]  = 0;                                     /* gid */
		aVal[6]  = -1;                                    /* rdev */
		aVal[7]  = (ph7_int64)SyBlobLength(&pData->sMem); /* size */
		aVal[8]  = 0;                                     /* atime */
		aVal[9]  = 0;                                     /* mtime */
		aVal[10] = 0;                                     /* ctime */
		aVal[11] = -1;                                    /* blksize */
		aVal[12] = -1;                                    /* blocks */
		return PH7_VfsStatFill(pArray,pWorker,aVal);
	}
	if( pData->iType == PH7_IO_STREAM_OUTPUT || pData->iType == PH7_IO_STREAM_INPUT ){
		/* Neither has a descriptor to stat: php's fstat() is false for both. */
		return -1;
	}
	return PH7_VfsStatFromFd(pData->iFd,pArray,pWorker);
}
/* int (*xTrunc)(void *,ph7_int64) */
static int PHPStreamData_Trunc(void *pHandle,ph7_int64 nLen)
{
	ph7_stream_data *pData = (ph7_stream_data *)pHandle;
	if( pData && pData->iType == PH7_IO_STREAM_FILTER ){
		io_private *pIn = pData->pInner;
		if( pIn == 0 || pIn->pStream == 0 || pIn->pStream->xTrunc == 0 ){
			return -1;
		}
		return pIn->pStream->xTrunc(pIn->pHandle,nLen);
	}
	if( pData == 0 ){
		return -1;
	}
	if( pData->iType == PH7_IO_STREAM_OUTPUT || pData->iType == PH7_IO_STREAM_INPUT ){
		/* Nothing to truncate: php's `Can't truncate this stream!`. */
		return SXERR_NOTIMPLEMENTED;
	}
	if( pData->iType == PH7_IO_STREAM_MEMORY && pData->bReadOnly ){
		/* php's read-only memory stream answers a SILENT false. */
		return -1;
	}
	if( pData->iType != PH7_IO_STREAM_MEMORY ){
		/* A standard descriptor truncates whatever it points AT -- php does the
		 * same call, so `php … > out.txt` really does empty out.txt through
		 * ftruncate(STDOUT), and a pipe or a terminal answers a SILENT false. */
#ifdef __WINNT__
		return pData->iFd >= 0 && _chsize_s(pData->iFd,(__int64)nLen) == 0 ? PH7_OK : -1;
#else
		return ftruncate(pData->iFd,(off_t)nLen) == 0 ? PH7_OK : -1;
#endif
	}
	/* php truncates a READ-ONLY memory stream happily -- data:// answers true
	 * and its payload really does shrink, even though fwrite() to it is
	 * refused. The two are separate permissions there, and they are here. */
	if( nLen <= (ph7_int64)SyBlobLength(&pData->sMem) ){
		/* shrink in place: the blob keeps its allocation -- and, as php's memory
		 * stream does, a position past the new end comes back to it, so a write
		 * after ftruncate($m, 2) lands at 2 rather than leaving a hole */
		pData->sMem.nByte = (sxu32)nLen;
		if( (ph7_int64)pData->nCur > nLen ){
			pData->nCur = (sxu32)nLen;
		}
	}else{
		static const char zZero[64] = {0};
		while( (ph7_int64)SyBlobLength(&pData->sMem) < nLen ){
			sxu32 nPad = (sxu32)(nLen - SyBlobLength(&pData->sMem));
			if( nPad > sizeof(zZero) ){ nPad = sizeof(zZero); }
			if( SyBlobAppend(&pData->sMem,zZero,nPad) != SXRET_OK ){
				return -1;
			}
		}
	}
	return PH7_OK;
}
/*
 * data:// stream: read-only in-memory payloads parsed from RFC 2397 URIs
 * (data://[mediatype][;base64],payload — the payload percent-decodes unless
 * base64). Shares the MEMORY machinery above.
 */
/*
 * php's rfc2397 header grammar, port of php_stream_url_wrap_rfc2397(): zPath is
 * what follows `data:` (and an optional `//`), nLen its length. Each metadata
 * pair goes to xPair in php's order -- `mediatype` first, a parameter's own
 * name otherwise, a parameter NAMED mediatype dropped -- and *pnPayload is
 * where the payload starts. Answers 0, or php's reason for refusing the url.
 *
 * Its rules, all php's: a header needs a `/` or a `;`; parameters only follow
 * a media type (a bare `;base64` is the one exception); `base64` is the one
 * parameter without `=`, it must be last, and it is spelled in lowercase.
 */
PH7_PRIVATE const char * PH7_DataUriHeader(const char *zPath,sxu32 nLen,sxu32 *pnPayload,int *pbBase64,
	void (*xPair)(const char *,sxu32,const char *,sxu32,void *),void *pUser)
{
	const char *zStart = zPath,*zComma,*zSemi,*zSep;
	sxu32 mlen,plen,vlen;
	*pbBase64 = 0;
	zComma = (const char *)memchr(zPath,',',nLen);
	if( zComma == 0 ){
		return "rfc2397: no comma in URL";
	}
	if( zComma != zPath ){
		mlen = (sxu32)(zComma - zPath);
		zSemi = (const char *)memchr(zPath,';',mlen);
		zSep = (const char *)memchr(zPath,'/',mlen);
		if( zSemi == 0 && zSep == 0 ){
			return "rfc2397: illegal media type";
		}
		if( zSemi == 0 ){
			/* there is only a media type */
			if( xPair ) xPair("mediatype",9,zPath,mlen,pUser);
			mlen = 0;
		}else if( zSep && zSep < zSemi ){
			plen = (sxu32)(zSemi - zPath);
			if( xPair ) xPair("mediatype",9,zPath,plen,pUser);
			mlen -= plen;
			zPath += plen;
		}else if( zSemi != zPath || mlen != sizeof(";base64")-1
		       || memcmp(zPath,";base64",sizeof(";base64")-1) != 0 ){
			return "rfc2397: illegal media type";
		}
		while( zSemi && zSemi == zPath ){
			zPath++;
			mlen--;
			zSep = (const char *)memchr(zPath,'=',mlen);
			zSemi = (const char *)memchr(zPath,';',mlen);
			if( zSep == 0 || (zSemi && zSemi < zSep) ){
				if( mlen != sizeof("base64")-1 || memcmp(zPath,"base64",sizeof("base64")-1) != 0 ){
					return "rfc2397: illegal parameter";
				}
				*pbBase64 = 1;
				mlen -= sizeof("base64")-1;
				zPath += sizeof("base64")-1;
				break;
			}
			plen = (sxu32)(zSep - zPath);
			vlen = (zSemi ? (sxu32)(zSemi - zSep) : (mlen - plen)) - 1;
			if( (plen != sizeof("mediatype")-1 || memcmp(zPath,"mediatype",sizeof("mediatype")-1) != 0)
			 && xPair ){
				xPair(zPath,plen,&zSep[1],vlen,pUser);
			}
			plen += vlen + 1;
			mlen -= plen;
			zPath += plen;
		}
		if( mlen ){
			return "rfc2397: illegal URL";
		}
	}
	*pnPayload = (sxu32)(zComma - zStart) + 1;
	return 0;
}
static int DataStreamData_Open(const char *zName,int iMode,ph7_value *pResource,void ** ppHandle)
{
	ph7_stream_data *pData;
	ph7_vm *pVm = pResource ? pResource->pVm : 0;
	const char *zWhy;
	const char *zIn,*zEnd;
	sxu32 nName = (sxu32)SyStrlen(zName),nPayload = 0;
	int bBase64 = 0;
	SXUNUSED(iMode);
	/* php skips the `data:` it was handed and one `//` after it */
	if( nName >= 5 && SyStrnicmp(zName,"data:",5) == 0 ){
		zName += 5;
		nName -= 5;
	}
	if( nName >= 2 && zName[0] == '/' && zName[1] == '/' ){
		zName += 2;
		nName -= 2;
	}
	zWhy = PH7_DataUriHeader(zName,nName,&nPayload,&bBase64,0,0);
	if( zWhy ){
		if( pVm ){
			PH7_StreamSetOpenError(pVm,zWhy);
		}
		return -1;
	}
	pData = PHPStreamDataInit(pVm,PH7_IO_STREAM_MEMORY);
	if( pData == 0 ){
		return -1;
	}
	zIn = &zName[nPayload];
	zEnd = &zName[nName];
	if( bBase64 ){
		/* php decodes the payload STRICTLY: a byte outside the alphabet or a
		 * malformed padding refuses the url */
		sxu32 nIn = (sxu32)(zEnd - zIn);
		int nOut = -1;
		unsigned char *zOut = (unsigned char *)SyMemBackendAlloc(&pData->pVm->sAllocator,nIn + 1);
		if( zOut ){
			nOut = PH7_Base64DecodePhp((const unsigned char *)zIn,nIn,1,zOut);
			if( nOut > 0 && SyBlobAppend(&pData->sMem,zOut,(sxu32)nOut) != SXRET_OK ){
				nOut = -1;
			}
			SyMemBackendFree(&pData->pVm->sAllocator,zOut);
		}
		if( nOut < 0 ){
			SyBlobRelease(&pData->sMem);
			SyMemBackendFree(&pData->pVm->sAllocator,pData);
			if( pVm ){
				PH7_StreamSetOpenError(pVm,"rfc2397: unable to decode");
			}
			return -1;
		}
	}else{
		/* php_url_decode(): %XX and `+` as a space */
		while( zIn < zEnd ){
			char c = zIn[0];
			if( c == '%' && zIn + 2 < zEnd && SyisHex(zIn[1]) && SyisHex(zIn[2]) ){
				int hi = SyHexToint(zIn[1]);
				int lo = SyHexToint(zIn[2]);
				c = (char)((hi << 4) | lo);
				zIn += 3;
			}else{
				if( c == '+' ){
					c = ' ';
				}
				zIn++;
			}
			if( SyBlobAppend(&pData->sMem,&c,1) != SXRET_OK ){
				SyBlobRelease(&pData->sMem);
				SyMemBackendFree(&pData->pVm->sAllocator,pData);
				return -1;
			}
		}
	}
	/* php's RFC 2397 stream IS a temp stream over the decoded bytes: its end
	 * flag rises the way php://temp's does (PH7_PhpStreamTempDrained) */
	pData->bTemp = 1;
	*ppHandle = (void *)pData;
	return PH7_OK;
}
PH7_PRIVATE const ph7_io_stream sDATA_Stream = {
	"data",
	PH7_IO_STREAM_VERSION,
	DataStreamData_Open,  /* xOpen */
	0,   /* xOpenDir */
	PHPStreamData_Close, /* xClose */
	0,  /* xCloseDir */
	PHPStreamData_Read,  /* xRead */
	0,  /* xReadDir */
	/* xWrite: NONE. php's RFC 2397 stream has no writer at all, and its
	 * fwrite() is `Stream is not writable` rather than a failed write --
	 * a refusal that only a MISSING slot can produce. */
	0,
	PHPStreamData_Seek,  /* xSeek */
	0,  /* xLock */
	0,  /* xRewindDir */
	PHPStreamData_Tell,  /* xTell */
	PHPStreamData_Trunc, /* xTrunc: a data:// payload really does shrink */
	0,  /* xSync */
	PHPStreamData_Stat   /* xStat: the synthetic memory-stream record */
};
/*
 * Pipe stream implementation for popen/pclose.
 * This stream wraps the system's popen/pclose APIs to provide
 * PHP-compatible process I/O functionality.
 */
typedef struct pipe_private pipe_private;
struct pipe_private
{
	FILE *pFile;    /* Pipe file handle from popen */
	ph7_vm *pVm;    /* VM that owns this instance */
	int iMode;      /* Open mode: 'r' for read, 'w' for write */
#ifdef __WINNT__
	HANDLE hProcess; /* Process handle on Windows for proper waiting */
	HANDLE hPipe;    /* Pipe handle (for cleanup) */
#endif
};

#ifdef __WINNT__
#include <Windows.h>
#include <stdio.h>
#include <io.h>
#include <fcntl.h>
/*
 * Custom Windows popen implementation using CreateProcess.
 * This allows us to properly wait for process completion.
 */
static FILE* WinPopen(const char *zCommand, const char *zMode, HANDLE *phProcess, HANDLE *phPipe)
{
	HANDLE hReadPipe = NULL, hWritePipe = NULL;
	HANDLE hChildStdoutRd = NULL, hChildStdoutWr = NULL;
	HANDLE hChildStdinRd = NULL, hChildStdinWr = NULL;
	SECURITY_ATTRIBUTES sa;
	STARTUPINFOW si;
	PROCESS_INFORMATION pi;
	WCHAR *zWideCmd = NULL;
	FILE *pFile = NULL;
	int fd;
	BOOL bRead = (zMode[0] == 'r');
	BOOL bBinary = (strchr(zMode,'b') != NULL);

	/* Set up security attributes for pipe inheritance */
	sa.nLength = sizeof(SECURITY_ATTRIBUTES);
	sa.bInheritHandle = TRUE;
	sa.lpSecurityDescriptor = NULL;

	/* Create pipes for child process I/O */
	if( bRead ){
		/* Reading from child's stdout */
		if( !CreatePipe(&hChildStdoutRd, &hChildStdoutWr, &sa, 0) ){
			return NULL;
		}
		/* Ensure read handle is not inherited */
		SetHandleInformation(hChildStdoutRd, HANDLE_FLAG_INHERIT, 0);
		hReadPipe = hChildStdoutRd;
		*phPipe = hChildStdoutRd;
	}else{
		/* Writing to child's stdin */
		if( !CreatePipe(&hChildStdinRd, &hChildStdinWr, &sa, 0) ){
			return NULL;
		}
		/* Ensure write handle is not inherited */
		SetHandleInformation(hChildStdinWr, HANDLE_FLAG_INHERIT, 0);
		hWritePipe = hChildStdinWr;
		*phPipe = hChildStdinWr;
	}

	/* Convert command to wide string */
	{
		int nLen = MultiByteToWideChar(CP_UTF8, 0, zCommand, -1, NULL, 0);
		if( nLen <= 0 ){
			goto cleanup_pipes;
		}
		zWideCmd = (WCHAR*)HeapAlloc(GetProcessHeap(), 0, nLen * sizeof(WCHAR));
		if( !zWideCmd ){
			goto cleanup_pipes;
		}
		MultiByteToWideChar(CP_UTF8, 0, zCommand, -1, zWideCmd, nLen);
	}

	/* Set up process startup info */
	ZeroMemory(&si, sizeof(si));
	si.cb = sizeof(si);
	si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
	si.wShowWindow = SW_HIDE; /* Hide console window */
	si.hStdInput = bRead ? GetStdHandle(STD_INPUT_HANDLE) : hChildStdinRd;
	si.hStdOutput = bRead ? hChildStdoutWr : GetStdHandle(STD_OUTPUT_HANDLE);
	si.hStdError = GetStdHandle(STD_ERROR_HANDLE);

	ZeroMemory(&pi, sizeof(pi));

	/* Create the child process */
	if( !CreateProcessW(
		NULL,           /* Application name */
		zWideCmd,       /* Command line */
		NULL,           /* Process security attributes */
		NULL,           /* Thread security attributes */
		TRUE,           /* Inherit handles */
		CREATE_NO_WINDOW, /* Creation flags - no console window */
		NULL,           /* Environment */
		NULL,           /* Current directory */
		&si,            /* Startup info */
		&pi             /* Process info */
	)){
		goto cleanup_all;
	}

	/* Close handles we don't need in parent */
	if( hChildStdoutWr ) CloseHandle(hChildStdoutWr);
	if( hChildStdinRd ) CloseHandle(hChildStdinRd);

	/* Close thread handle (we only need process handle) */
	CloseHandle(pi.hThread);

	/* Store process handle for later waiting */
	*phProcess = pi.hProcess;

	/* Convert OS handle to C file descriptor, then to FILE*. The TRANSLATION mode
	 * is the caller's, not a constant: cmd.exe writes CRLF, and a descriptor
	 * opened _O_TEXT eats every CR on the way in. php picks it per call —
	 * "rb" for exec/system/passthru, so their output is byte-exact, "rt" for
	 * shell_exec, and the script's own mode for popen() — and this used to
	 * hardcode _O_TEXT for all of them, so `passthru('type file.bin')` lost every
	 * 0x0D byte and system()'s output came back LF-only where php's is CRLF. */
	fd = _open_osfhandle((intptr_t)(bRead ? hReadPipe : hWritePipe),
	                     (bRead ? _O_RDONLY : _O_WRONLY)
	                     | (bBinary ? _O_BINARY : _O_TEXT));
	if( fd == -1 ){
		CloseHandle(pi.hProcess);
		*phProcess = NULL;
		goto cleanup_all;
	}

	/* The stream's own translation has to agree with the descriptor's */
	pFile = _fdopen(fd, bBinary ? (bRead ? "rb" : "wb") : (bRead ? "rt" : "wt"));
	if( !pFile ){
		_close(fd); /* This will also close the underlying handle */
		CloseHandle(pi.hProcess);
		*phProcess = NULL;
		if( zWideCmd ) HeapFree(GetProcessHeap(), 0, zWideCmd);
		return NULL;
	}

	HeapFree(GetProcessHeap(), 0, zWideCmd);
	return pFile;

cleanup_all:
	if( zWideCmd ) HeapFree(GetProcessHeap(), 0, zWideCmd);
cleanup_pipes:
	if( hChildStdoutRd ) CloseHandle(hChildStdoutRd);
	if( hChildStdoutWr ) CloseHandle(hChildStdoutWr);
	if( hChildStdinRd ) CloseHandle(hChildStdinRd);
	if( hChildStdinWr ) CloseHandle(hChildStdinWr);
	return NULL;
}

/*
 * Custom Windows pclose implementation that properly waits for process completion.
 */
static int WinPclose(FILE *pFile, HANDLE hProcess)
{
	DWORD dwExitCode = 0;
	int status;

	/* Close the FILE* (this closes the pipe) */
	fclose(pFile);

	if( hProcess ){
		/* Wait for the process to complete */
		WaitForSingleObject(hProcess, INFINITE);

		if( GetExitCodeProcess(hProcess, &dwExitCode) ){
			status = (int)dwExitCode;
		}else{
			status = -1;
		}

		/* Close process handle */
		CloseHandle(hProcess);
	}else{
		status = -1;
	}

	return status;
}
#endif /* __WINNT__ */
/*
 * Open a pipe to a process.
 * This is called internally by popen(), not through the stream device interface.
 */
static pipe_private * PipeOpen(ph7_vm *pVm, const char *zCommand, const char *zMode)
{
	pipe_private *pPipe;
	FILE *pFile;
	if( pVm == 0 || zCommand == 0 || zMode == 0 ){
		return 0;
	}
	/* Validate mode - only 'r' or 'w' allowed */
	if( zMode[0] != 'r' && zMode[0] != 'w' ){
		return 0;
	}
	/* Open the pipe using system popen */
#ifdef __WINNT__
	{
		/* Build cmd.exe command wrapper */
		const char *zShellPrefix = "cmd.exe /c \"";
		const char *zShellSuffix = "\"";
		size_t nPrefix = strlen(zShellPrefix);
		size_t nSuffix = strlen(zShellSuffix);
		size_t nCmd = strlen(zCommand);
		size_t nQuotes = 0;
		for (size_t i = 0; i < nCmd; ++i) {
			if (zCommand[i] == '"') nQuotes++;
		}
		size_t nCmdEsc = nCmd + nQuotes;
		char *zCmdEsc = (char *)SyMemBackendAlloc(&pVm->sAllocator, (sxu32)(nCmdEsc + 1));
		if (zCmdEsc == NULL) {
			return 0;
		}
		/* Escape quotes in command */
		size_t j = 0;
		for (size_t i = 0; i < nCmd; ++i) {
			char ch = zCommand[i];
			if (ch == '"') {
				zCmdEsc[j++] = '^';
				zCmdEsc[j++] = '"';
			} else {
				zCmdEsc[j++] = ch;
			}
		}
		zCmdEsc[j] = '\0';
		size_t nTotal = nPrefix + nCmdEsc + nSuffix + 1;
		char *zWinCmd = (char *)SyMemBackendAlloc(&pVm->sAllocator, (sxu32)nTotal);
		if (zWinCmd == NULL) {
			SyMemBackendFree(&pVm->sAllocator, zCmdEsc);
			return 0;
		}
		memcpy(zWinCmd, zShellPrefix, nPrefix);
		memcpy(zWinCmd + nPrefix, zCmdEsc, nCmdEsc);
		memcpy(zWinCmd + nPrefix + nCmdEsc, zShellSuffix, nSuffix);
		zWinCmd[nTotal - 1] = '\0';
		/* Allocate pipe structure early so we can store handles */
		pPipe = (pipe_private *)SyMemBackendAlloc(&pVm->sAllocator, sizeof(pipe_private));
		if( pPipe == 0 ){
			SyMemBackendFree(&pVm->sAllocator, zCmdEsc);
			SyMemBackendFree(&pVm->sAllocator, zWinCmd);
			return 0;
		}
		/* Use our custom WinPopen that properly tracks the process handle */
		pFile = WinPopen(zWinCmd, zMode, &pPipe->hProcess, &pPipe->hPipe);
		SyMemBackendFree(&pVm->sAllocator, zCmdEsc);
		SyMemBackendFree(&pVm->sAllocator, zWinCmd);
		if( pFile == 0 ){
			SyMemBackendFree(&pVm->sAllocator, pPipe);
			return 0;
		}
		/* Initialize remaining fields */
		pPipe->pFile = pFile;
		pPipe->pVm = pVm;
		pPipe->iMode = zMode[0];
	}
#elif defined(__UNIXES__) /* Unix */
	/* The mode goes to popen(3) VERBATIM, exactly as php hands it its own: a mode
	 * popen(3) refuses (anything but "r"/"w" — 'b' is a Windows translation flag
	 * with nothing to translate here) is an open FAILURE, which is php's answer
	 * for it too. */
	pFile = popen(zCommand, zMode);
	if( pFile == 0 ){
		return 0;
	}
	/* Allocate pipe private structure */
	pPipe = (pipe_private *)SyMemBackendAlloc(&pVm->sAllocator, sizeof(pipe_private));
	if( pPipe == 0 ){
		/* Out of memory, close the pipe */
		pclose(pFile);
		return 0;
	}
	/* Initialize the structure */
	pPipe->pFile = pFile;
	pPipe->pVm = pVm;
	pPipe->iMode = zMode[0];
#else /* OS_OTHER: no process pipes on this platform */
	(void)pFile;
	return 0;
#endif
	return pPipe;
}
/*
 * Close a pipe and return the exit status of the process.
 * Returns the exit status, or -1 on error.
 */
static int PipeClose(pipe_private *pPipe)
{
	int status;
	ph7_vm *pVm;
	if( pPipe == 0 || pPipe->pFile == 0 ){
		return -1;
	}
	pVm = pPipe->pVm;
	/* Close the pipe and get exit status */
#ifdef __WINNT__
	/* Use our custom WinPclose that properly waits for process completion */
	status = WinPclose(pPipe->pFile, pPipe->hProcess);
#elif defined(__UNIXES__)
	status = pclose(pPipe->pFile);
	/* pclose() answers waitpid()'s raw status. php (php_stream_pclose) translates
	 * exactly ONE case of it — a normal exit becomes its exit CODE — and hands the
	 * raw word back for every other, so a process killed by a signal reports the
	 * SIGNAL number: `kill -TERM $$` is 15, `kill -9 $$` is 9. PHL used to add the
	 * shell's own 128 to it (143, 137), a number the same status word can also
	 * mean as an ordinary `exit 143`, and answered -1 for a stopped child. This is
	 * pclose()'s answer and, through it, exec()/system()/passthru()'s
	 * $result_code. */
	if( status != -1 && WIFEXITED(status) ){
		status = WEXITSTATUS(status);
	}
#else /* OS_OTHER: no process pipes on this platform */
	status = -1;
#endif
	/* Free the structure */
	SyMemBackendFree(&pVm->sAllocator, pPipe);
	return status;
}
/*
 * Pipe stream xClose implementation.
 * Note: This is called by fclose(), not pclose().
 * It closes the pipe but does not return the exit status.
 */
static void PipeStream_Close(void *pHandle)
{
	pipe_private *pPipe = (pipe_private *)pHandle;
	if( pPipe ){
		PipeClose(pPipe);
	}
}
/*
 * Pipe stream xRead implementation.
 */
static ph7_int64 PipeStream_Read(void *pHandle, void *pBuffer, ph7_int64 nDatatoRead)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	pipe_private *pPipe = (pipe_private *)pHandle;
	size_t nRead;
	if( pPipe == 0 || pPipe->pFile == 0 ){
		return -1;
	}
	if( pPipe->iMode != 'r' ){
		/* Cannot read from a write-only pipe */
		return -1;
	}
	nRead = fread(pBuffer, 1, (size_t)nDatatoRead, pPipe->pFile);
	if( nRead == 0 ){
		if( feof(pPipe->pFile) ){
			return 0; /* EOF */
		}
		return -1; /* Error */
	}
	return (ph7_int64)nRead;
}
/*
 * Pipe stream xWrite implementation.
 */
static ph7_int64 PipeStream_Write(void *pHandle, const void *pBuf, ph7_int64 nWrite)
{
	PH7_VfsStatChanged(); /* php's stat cache: see PH7_VfsStatEpoch */
	pipe_private *pPipe = (pipe_private *)pHandle;
	size_t nWritten;
	if( pPipe == 0 || pPipe->pFile == 0 ){
		return -1;
	}
	if( pPipe->iMode != 'w' ){
		/* Cannot write to a read-only pipe */
		return -1;
	}
	nWritten = fwrite(pBuf, 1, (size_t)nWrite, pPipe->pFile);
	if( nWritten == 0 && nWrite > 0 ){
		return -1; /* Error */
	}
	return (ph7_int64)nWritten;
}
/*
 * A pipe's descriptor, for the two ops that go past the FILE*. php's popen
 * stream is an ordinary stdio stream, so its truncate and its stat are the
 * plain system calls -- which is exactly why ftruncate() on a pipe is a SILENT
 * false (the call is made and EINVAL comes back) where a socket, which has no
 * truncate at all, warns instead.
 */
static int PipeStream_Fd(void *pHandle)
{
	pipe_private *pPipe = (pipe_private *)pHandle;
	if( pPipe == 0 || pPipe->pFile == 0 ){
		return -1;
	}
#ifdef __WINNT__
	return _fileno(pPipe->pFile);
#else
	return fileno(pPipe->pFile);
#endif
}
/* int (*xTrunc)(void *,ph7_int64) */
static int PipeStream_Trunc(void *pHandle,ph7_int64 nLen)
{
	int fd = PipeStream_Fd(pHandle);
	if( fd < 0 ){
		return -1;
	}
#ifdef __WINNT__
	return _chsize_s(fd,(__int64)nLen) == 0 ? PH7_OK : -1;
#else
	return ftruncate(fd,(off_t)nLen) == 0 ? PH7_OK : -1;
#endif
}
/* int (*xStat)(void *,ph7_value *,ph7_value *) */
static int PipeStream_Stat(void *pHandle,ph7_value *pArray,ph7_value *pWorker)
{
	return PH7_VfsStatFromFd(PipeStream_Fd(pHandle),pArray,pWorker);
}
/* Export the pipe:// stream (used internally, not registered as a URI scheme) */
static const ph7_io_stream sPipe_Stream = {
	"pipe",
	PH7_IO_STREAM_VERSION,
	0,  /* xOpen - not used, pipes opened via PipeOpen() */
	0,  /* xOpenDir */
	PipeStream_Close,  /* xClose */
	0,  /* xCloseDir */
	PipeStream_Read,   /* xRead */
	0,  /* xReadDir */
	PipeStream_Write,  /* xWrite */
	0,  /* xSeek */
	0,  /* xLock */
	0,  /* xRewindDir */
	0,  /* xTell: php's pipe has none either -- the stream layer COUNTS */
	PipeStream_Trunc, /* xTrunc */
	0,  /* xSync */
	PipeStream_Stat   /* xStat */
};
/*
 * Return TRUE if we are dealing with the pipe:// stream.
 * FALSE otherwise.
 */
static int is_pipe_stream(const ph7_io_stream *pStream)
{
	return pStream == &sPipe_Stream;
}
/*
 * resource popen(string $command, string $mode)
 *  Opens process file pointer.
 * Parameters
 *  $command
 *   The command to execute. Passed to the system shell.
 *  $mode
 *   The mode parameter specifies the type of access you require to the stream.
 *   'r' - Open for reading (read from the command's stdout).
 *   'w' - Open for writing (write to the command's stdin).
 * Return
 *  Returns a file pointer on success, or FALSE on error.
 */
/*
 * The longest command line the platform's shell accepts — php's `cmd_max_len`,
 * which both escapers refuse to exceed. php reads it once at startup from
 * sysconf(_SC_ARG_MAX) and hardcodes cmd.exe's constant on Windows.
 */
static sxu32 ShellMaxCmdLen(void)
{
#ifdef __WINNT__
	/* An escaped command runs through cmd.exe, whose limit is a constant. */
	return 8192;
#elif defined(__UNIXES__) && defined(_SC_ARG_MAX)
	long iMax = sysconf(_SC_ARG_MAX);
	if( iMax <= 0 ){
		return 4096;   /* php's _POSIX_ARG_MAX fallback */
	}
	return (sxu32)iMax;
#else
	return 4096;
#endif
}
/*
 * How the two escapers WALK their argument, and the one thing they share.
 *
 * php walks it with php_mblen(), the process LC_CTYPE's multibyte reader: a
 * well-formed sequence is copied through untouched (a metacharacter's byte value
 * inside one is NOT a metacharacter), and a byte the encoding cannot start a
 * character with is DROPPED. That reader's answer is platform-shaped, and this
 * follows it on both, because it is what php answers on each:
 *
 *   POSIX    php picks LC_CTYPE up from the environment at startup, so the
 *            everyday answer is a UTF-8 one — a well-formed sequence rides
 *            through and an ill-formed byte is dropped. PHL is UTF-8-only (the scope policy)
 *            and has no setlocale, so PH7_Utf8ReadStrict IS that reader.
 *            (php in the "C" locale glibc falls back to drops every byte >= 0x80
 *            instead, which is why the corpus guards this half on the oracle's
 *            own LC_CTYPE rather than pinning it unconditionally.)
 *   Windows  php reports LC_CTYPE "C", and MSVCRT's C locale is SINGLE-BYTE, not
 *            ASCII: mblen() answers 1 for every byte, so nothing is ever dropped
 *            and `\xFF` reaches the escape table below. Verified against php
 *            8.5.8 on the gate VM, which does have an oracle — walking UTF-8
 *            there instead deleted bytes php keeps.
 *
 * Neither escaper can see a NUL byte: php parses both parameters with
 * Z_PARAM_PATH and the central screen (VmBuiltinPathMask) refuses one first.
 */
static int ShellCharIsWellFormed(const unsigned char *zIn,sxu32 nLeft,sxu32 *pnSeq)
{
#ifdef __WINNT__
	SXUNUSED(zIn);
	SXUNUSED(nLeft);
	*pnSeq = 1;
	return 1;
#else
	return PH7_Utf8ReadStrict(zIn,nLeft,pnSeq) >= 0;
#endif
}
/*
 * php's escapeshellarg(): wrap the whole argument in quotes the shell does not
 * look inside, and neutralise the one byte that could end them.
 *
 * POSIX: single quotes, and a `'` becomes `'\''` — close, escape, reopen.
 * Windows: double quotes; there is no in-quote escape for `"` on cmd.exe, so php
 * REPLACES `"` (and `%`/`!`, which cmd.exe still expands inside quotes) with a
 * space, and doubles a trailing ODD run of backslashes so the last one escapes
 * itself rather than the closing quote.
 */
static void ShellEscapeArg(const unsigned char *zIn,sxu32 nLen,SyBlob *pOut)
{
	sxu32 i = 0;
#ifdef __WINNT__
	SyBlobAppend(pOut,"\"",sizeof(char));
#else
	SyBlobAppend(pOut,"'",sizeof(char));
#endif
	while( i < nLen ){
		sxu32 nSeq = 1;
		if( !ShellCharIsWellFormed(&zIn[i],nLen - i,&nSeq) ){
			/* Ill-formed: php skips the byte rather than escaping it */
			i += nSeq;
			continue;
		}
		if( nSeq > 1 ){
			SyBlobAppend(pOut,(const char *)&zIn[i],nSeq);
			i += nSeq;
			continue;
		}
#ifdef __WINNT__
		if( zIn[i] == '"' || zIn[i] == '%' || zIn[i] == '!' ){
			SyBlobAppend(pOut," ",sizeof(char));
		}else{
			SyBlobAppend(pOut,(const char *)&zIn[i],sizeof(char));
		}
#else
		if( zIn[i] == '\'' ){
			SyBlobAppend(pOut,"'\\'",sizeof("'\\'")-1);
		}
		SyBlobAppend(pOut,(const char *)&zIn[i],sizeof(char));
#endif
		i++;
	}
#ifdef __WINNT__
	{
		/* A trailing run of backslashes would escape the closing quote if it is
		 * odd; the opening quote at offset 0 stops the scan the way php's does. */
		const char *zCur = (const char *)SyBlobData(pOut);
		sxu32 nCur = SyBlobLength(pOut);
		sxu32 k = 0;
		while( k < nCur && zCur[nCur - 1 - k] == '\\' ){
			k++;
		}
		if( (k & 1) != 0 ){
			SyBlobAppend(pOut,"\\",sizeof(char));
		}
	}
	SyBlobAppend(pOut,"\"",sizeof(char));
#else
	SyBlobAppend(pOut,"'",sizeof(char));
#endif
}
/*
 * php's escapeshellcmd(): the argument is a COMMAND, so it is not quoted at all —
 * every byte that could break out of one is prefixed with the shell's escape
 * character instead (`\` on POSIX, `^` on cmd.exe).
 *
 * The one shape that is not a straight escape is a quote on POSIX: php leaves a
 * PAIR of them alone (the command may legitimately quote one of its own
 * arguments) and escapes an unpaired one. `pPair` is php's own one-slot state for
 * that — it remembers the partner it found for the quote currently open, so the
 * closing one is recognised and the pairing resets. cmd.exe has no such rule, so
 * both quote characters (and `%`/`!`) are ordinary escapes there.
 */
static void ShellEscapeCmd(const unsigned char *zIn,sxu32 nLen,SyBlob *pOut)
{
	sxu32 i = 0;
#ifndef __WINNT__
	const unsigned char *pPair = 0;
	static const char zEsc[] = "\\";
#else
	static const char zEsc[] = "^";
#endif
	while( i < nLen ){
		sxu32 nSeq = 1;
		if( !ShellCharIsWellFormed(&zIn[i],nLen - i,&nSeq) ){
			i += nSeq;
			continue;
		}
		if( nSeq > 1 ){
			SyBlobAppend(pOut,(const char *)&zIn[i],nSeq);
			i += nSeq;
			continue;
		}
		switch( zIn[i] ){
#ifndef __WINNT__
		case '"':
		case '\'':
			if( pPair == 0
			 && (pPair = (const unsigned char *)memchr(&zIn[i+1],zIn[i],nLen - i - 1)) != 0 ){
				/* This quote opens a pair: leave both of them alone */
			}else if( pPair != 0 && pPair[0] == zIn[i] ){
				pPair = 0;   /* the partner: pairing satisfied */
			}else{
				SyBlobAppend(pOut,zEsc,sizeof(char));
			}
			SyBlobAppend(pOut,(const char *)&zIn[i],sizeof(char));
			break;
#else
		/* cmd.exe expands %VAR% and !VAR! even inside quotes, and has no
		 * in-quote escape, so all four are plain `^` escapes there. */
		case '%':
		case '!':
		case '"':
		case '\'':
#endif
		case '#':
		case '&':
		case ';':
		case '`':
		case '|':
		case '*':
		case '?':
		case '~':
		case '<':
		case '>':
		case '^':
		case '(':
		case ')':
		case '[':
		case ']':
		case '{':
		case '}':
		case '$':
		case '\\':
		case 0x0A:
		/* php escapes 0xFF too, and this is the row that decides the walk above
		 * is worth getting right: it is unreachable under the UTF-8 walk (0xF5..
		 * 0xFF is never a lead byte, so the reader drops the byte first) and
		 * REACHED on Windows, where php's single-byte C locale hands it here —
		 * `escapeshellcmd("a\xffb")` is `a^\xffb` on the oracle. */
		case 0xFF:
			SyBlobAppend(pOut,zEsc,sizeof(char));
			/* fall through */
		default:
			SyBlobAppend(pOut,(const char *)&zIn[i],sizeof(char));
			break;
		}
		i++;
	}
}
/*
 * string escapeshellarg(string $arg)
 *  Escape an argument so a shell passes it to the command as ONE word, whatever
 *  it contains.
 */
PH7_PRIVATE int PH7_builtin_escapeshellarg(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	sxu32 nMax = ShellMaxCmdLen();
	const char *zArg;
	SyBlob sOut;
	int nLen;
	SXUNUSED(nArg);   /* Arity is enforced from aBuiltinSig[] before the call */
	zArg = ph7_value_to_string(apArg[0],&nLen);
	/* php's own bound: the command line has to hold the two quotes and a NUL */
	if( nLen > 0 && (sxu32)nLen > nMax - 3 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"Argument exceeds the allowed length of %d bytes",(int)nMax);
	}
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	ShellEscapeArg((const unsigned char *)zArg,(sxu32)nLen,&sOut);
	if( SyBlobLength(&sOut) > nMax + 1 ){
		SyBlobRelease(&sOut);
		return PH7_VmThrowException(pCtx,"ValueError",
			"Escaped argument exceeds the allowed length of %d bytes",(int)nMax);
	}
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
	return PH7_OK;
}
/*
 * string escapeshellcmd(string $command)
 *  Escape every character that could break out of a shell command.
 */
PH7_PRIVATE int PH7_builtin_escapeshellcmd(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	sxu32 nMax = ShellMaxCmdLen();
	const char *zCmd;
	SyBlob sOut;
	int nLen;
	SXUNUSED(nArg);   /* Arity is enforced from aBuiltinSig[] before the call */
	zCmd = ph7_value_to_string(apArg[0],&nLen);
	if( nLen < 1 ){
		/* php answers "" without running the escaper at all */
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	if( (sxu32)nLen > nMax - 3 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"Command exceeds the allowed length of %d bytes",(int)nMax);
	}
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	ShellEscapeCmd((const unsigned char *)zCmd,(sxu32)nLen,&sOut);
	if( SyBlobLength(&sOut) > nMax + 1 ){
		SyBlobRelease(&sOut);
		return PH7_VmThrowException(pCtx,"ValueError",
			"Escaped command exceeds the allowed length of %d bytes",(int)nMax);
	}
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
	return PH7_OK;
}
/*
 * php refuses an EMPTY command in all four runners (exec/system/passthru/
 * shell_exec) — the shell would answer success for one, so the refusal is the
 * only way a script hears about a command string that came out empty.
 */
static sxi32 ShellEmptyCommandError(ph7_context *pCtx)
{
	return PH7_VmThrowException(pCtx,"ValueError",
		"%s(): Argument #1 ($command) must not be empty",ph7_function_name(pCtx));
}
/*
 * string|false|null shell_exec(string $command)
 *  Execute a command via the shell and return the complete output as a string.
 * Returns NULL when the command produces no output, FALSE when the pipe cannot be
 * opened. This is what the backtick operator compiles to, exactly as in php.
 */
PH7_PRIVATE int PH7_builtin_shell_exec(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zCommand;
	pipe_private *pPipe;
	SyBlob sOut;
	char zBuf[4096];
	size_t nRead;
	int nCmdLen;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zCommand = ph7_value_to_string(apArg[0],&nCmdLen);
	if( nCmdLen < 1 ){
		/* php refuses an empty command rather than running the shell on it */
		return ShellEmptyCommandError(pCtx);
	}
	pPipe = PipeOpen(pCtx->pVm,zCommand,"r");
	if( pPipe == 0 || pPipe->pFile == 0 ){
		/* php's own wording for this one; the three runners below say "Unable to
		 * fork [%s]" instead. Both used to be silent. */
		PH7_VmThrowWarningFmt(pCtx->pVm,"%s(): Unable to execute '%s'",
			ph7_function_name(pCtx),zCommand);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	for(;;){
		nRead = fread(zBuf,1,sizeof(zBuf),pPipe->pFile);
		if( nRead < 1 ){
			break;
		}
		SyBlobAppend(&sOut,zBuf,(sxu32)nRead);
	}
	PipeClose(pPipe);
	if( SyBlobLength(&sOut) < 1 ){
		/* php answers NULL, not "", when the command printed nothing */
		ph7_result_null(pCtx);
	}else{
		ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	}
	SyBlobRelease(&sOut);
	return PH7_OK;
}
/*
 * php's three command RUNNERS are one routine (php_exec) with a mode, and the
 * mode decides two things: what happens to each LINE of the command's output,
 * and what the call answers.
 *
 *   exec($cmd)           keep nothing, answer the LAST line
 *   exec($cmd, $output)  append every line to the array, answer the last line
 *   system($cmd)         WRITE every line as it arrives, answer the last line
 *   passthru($cmd)       write the raw bytes, answer NULL
 *
 * "The last line" is php's: its trailing WHITESPACE is stripped — spaces and
 * tabs as much as the newline — and so is every element of $output's. A command
 * that printed nothing answers "" rather than false, which is php's documented
 * BC wart and not an error indication; the error indication is FALSE, and only
 * a pipe that could not be opened produces it.
 *
 * All three share the exit status, which is the pipe's close status (php's
 * $result_code out-param) and -1 when there was no process at all.
 */
#ifdef __WINNT__
# define SHELL_RUN_PIPE_MODE "rb"
#else
# define SHELL_RUN_PIPE_MODE "r"
#endif
#define SHELL_RUN_LAST     0   /* exec() with no $output array */
#define SHELL_RUN_ECHO     1   /* system() */
#define SHELL_RUN_COLLECT  2   /* exec() with one */
#define SHELL_RUN_RAW      3   /* passthru() */
/*
 * php's strip_trailing_whitespace(): answers the length that stays.
 */
static sxu32 ShellStripTrailing(const char *zLine,sxu32 nLine)
{
	while( nLine > 0 && SyisSpace((unsigned char)zLine[nLine - 1]) ){
		nLine--;
	}
	return nLine;
}
/*
 * One complete line of output, dealt with the mode's way. The line still carries
 * its own newline: system() writes it (php hands the whole line to the output
 * layer, so an output buffer catches it like any echo), and the collector strips
 * it along with the rest of the trailing whitespace.
 */
static sxi32 ShellHandleLine(ph7_context *pCtx,int iType,ph7_value *pArray,
	const char *zLine,sxu32 nLine)
{
	if( iType == SHELL_RUN_ECHO ){
		return ph7_context_output(pCtx,zLine,(int)nLine);
	}
	if( iType == SHELL_RUN_COLLECT && pArray ){
		ph7_value *pVal = ph7_context_new_scalar(pCtx);
		if( pVal == 0 ){
			return PH7_OK;
		}
		ph7_value_string(pVal,zLine,(int)ShellStripTrailing(zLine,nLine));
		ph7_array_add_elem(pArray,0,pVal);
		ph7_context_release_value(pCtx,pVal);
	}
	return PH7_OK;
}
/*
 * Run $command through the shell in the given mode, fill the by-reference
 * out-params and set the call's result. The three builtins below are this
 * routine plus their own mode.
 */
static sxi32 ShellRunCommand(ph7_context *pCtx,int iType,int nArg,ph7_value **apArg)
{
	/* exec() carries $output before $result_code; the other two do not */
	int iCodeArg = (iType == SHELL_RUN_LAST) ? 2 : 1;
	ph7_value *pArray = 0, *pOwned = 0;
	const char *zCommand;
	pipe_private *pPipe;
	SyBlob sLine, sLast;
	char zBuf[4096];
	size_t nRead;
	int nCmdLen, iStatus = -1;
	zCommand = ph7_value_to_string(apArg[0],&nCmdLen);
	if( nCmdLen < 1 ){
		return ShellEmptyCommandError(pCtx);
	}
	/* $output turns exec() into the collecting mode. php uses the array the
	 * caller already holds — the manual's "will append to the end of the array" —
	 * and replaces anything else with a fresh one, BEFORE running the command, so
	 * even a failed run leaves the variable an array. */
	if( iType == SHELL_RUN_LAST && nArg > 1 ){
		iType = SHELL_RUN_COLLECT;
		if( ph7_value_is_array(apArg[1]) ){
			PH7_HashmapCowSeparate(pCtx->pVm,apArg[1]);
			pArray = apArg[1];
		}else{
			/* emptied in the caller's variable first: a destructor the old value
			 * runs reads it as null (php's zend_try_array_init) */
			if( !PH7_VmArrayInitArgByRef(pCtx,apArg[1]) ){
				return PH7_OK;
			}
			pOwned = pArray = ph7_context_new_array(pCtx);
		}
	}
	/* php_exec's own mode, per platform: the three runners hand back what the
	 * command WROTE, so on Windows the CRs have to survive the pipe (where
	 * shell_exec() takes php's "rt" and does translate them). popen(3) refuses a
	 * 'b' it has nothing to translate, which is why this is not one string. */
	pPipe = PipeOpen(pCtx->pVm,zCommand,SHELL_RUN_PIPE_MODE);
	if( pPipe == 0 || pPipe->pFile == 0 ){
		PH7_VmThrowWarningFmt(pCtx->pVm,"%s(): Unable to fork [%s]",
			ph7_function_name(pCtx),zCommand);
		ph7_result_bool(pCtx,0);
	}else{
		int bAbort = 0;   /* the output consumer asked to stop (PH7_ABORT) */
		SyBlobInit(&sLine,&pCtx->pVm->sAllocator);
		SyBlobInit(&sLast,&pCtx->pVm->sAllocator);
		for(;;){
			nRead = fread(zBuf,1,sizeof(zBuf),pPipe->pFile);
			if( nRead < 1 ){
				break;
			}
			if( iType == SHELL_RUN_RAW ){
				/* passthru() never looks for a line: php writes what it read */
				if( ph7_context_output(pCtx,zBuf,(int)nRead) == PH7_ABORT ){
					break;
				}
				continue;
			}
			{
				size_t iOfft = 0;
				while( iOfft < nRead ){
					const char *zNl = (const char *)memchr(&zBuf[iOfft],'\n',nRead - iOfft);
					size_t nChunk = zNl ? (size_t)(zNl - &zBuf[iOfft]) + 1 : nRead - iOfft;
					SyBlobAppend(&sLine,&zBuf[iOfft],(sxu32)nChunk);
					iOfft += nChunk;
					if( zNl == 0 ){
						break;   /* the line continues in the next read */
					}
					if( ShellHandleLine(pCtx,iType,pArray,
						(const char *)SyBlobData(&sLine),SyBlobLength(&sLine)) == PH7_ABORT ){
						bAbort = 1;
					}
					/* Keep it: the call answers the last line it saw */
					SyBlobReset(&sLast);
					SyBlobAppend(&sLast,SyBlobData(&sLine),SyBlobLength(&sLine));
					SyBlobReset(&sLine);
					if( bAbort ){
						break;
					}
				}
			}
			if( bAbort ){
				break;
			}
		}
		/* Output that ended without a newline is still a line */
		if( !bAbort && SyBlobLength(&sLine) > 0 ){
			ShellHandleLine(pCtx,iType,pArray,
				(const char *)SyBlobData(&sLine),SyBlobLength(&sLine));
			SyBlobReset(&sLast);
			SyBlobAppend(&sLast,SyBlobData(&sLine),SyBlobLength(&sLine));
		}
		iStatus = PipeClose(pPipe);
		if( iType == SHELL_RUN_RAW ){
			ph7_result_null(pCtx);
		}else{
			ph7_result_string(pCtx,(const char *)SyBlobData(&sLast),
				(int)ShellStripTrailing((const char *)SyBlobData(&sLast),SyBlobLength(&sLast)));
		}
		SyBlobRelease(&sLine);
		SyBlobRelease(&sLast);
	}
	if( pOwned ){
		PH7_VmStoreArgByRef(pCtx->pVm,apArg[1],pOwned);
		ph7_context_release_value(pCtx,pOwned);
	}
	if( nArg > iCodeArg ){
		ph7_value sVal;
		PH7_MemObjInitFromInt(pCtx->pVm,&sVal,iStatus);
		PH7_VmStoreArgByRef(pCtx->pVm,apArg[iCodeArg],&sVal);
		PH7_MemObjRelease(&sVal);
	}
	return PH7_OK;
}
/*
 * string|false exec(string $command, array &$output = null, int &$result_code = null)
 *  Run a command and answer the last line of its output.
 */
PH7_PRIVATE int PH7_builtin_exec(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return ShellRunCommand(pCtx,SHELL_RUN_LAST,nArg,apArg);
}
/*
 * string|false system(string $command, int &$result_code = null)
 *  Run a command, write its output as it arrives, answer the last line.
 */
PH7_PRIVATE int PH7_builtin_system(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return ShellRunCommand(pCtx,SHELL_RUN_ECHO,nArg,apArg);
}
/*
 * ?false passthru(string $command, int &$result_code = null)
 *  Run a command and write its output through, byte for byte.
 */
PH7_PRIVATE int PH7_builtin_passthru(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return ShellRunCommand(pCtx,SHELL_RUN_RAW,nArg,apArg);
}
/*
 * bool proc_nice(int $priority)
 *  Change the priority of the running process — the last member of php's own
 *  process-execution surface, and the only one of the seven that runs no shell.
 */
PH7_PRIVATE int PH7_builtin_proc_nice(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_int64 iPri;
	SXUNUSED(nArg);   /* Arity is enforced from aBuiltinSig[] before the call */
	iPri = ph7_value_to_int64(apArg[0]);
#ifdef __WINNT__
	{
		/* php's own mapping (win32/nice.c): cmd.exe has no nice value, so the
		 * POSIX increment is bucketed into the five priority CLASSES Windows
		 * has. REALTIME is deliberately not reachable there, and neither is it
		 * here. */
		DWORD dwFlag = NORMAL_PRIORITY_CLASS;
		if( iPri < -9 ){
			dwFlag = HIGH_PRIORITY_CLASS;
		}else if( iPri < -4 ){
			dwFlag = ABOVE_NORMAL_PRIORITY_CLASS;
		}else if( iPri > 9 ){
			dwFlag = IDLE_PRIORITY_CLASS;
		}else if( iPri > 4 ){
			dwFlag = BELOW_NORMAL_PRIORITY_CLASS;
		}
		SetPriorityClass(GetCurrentProcess(),dwFlag);
		/* php answers TRUE whatever that returned: its nice() reports failure
		 * through its return value and leaves errno alone, and proc_nice() reads
		 * only errno. */
		ph7_result_bool(pCtx,1);
	}
#elif defined(__UNIXES__)
	{
		int iIgnored;
		/* nice() legitimately answers -1 (it returns the NEW nice value), so
		 * errno is the only failure evidence — php clears it first for the same
		 * reason. */
		errno = 0;
		iIgnored = nice((int)iPri);
		(void)iIgnored;
		if( errno != 0 ){
			PH7_VmThrowWarningFmt(pCtx->pVm,
				"%s(): Only a super user may attempt to increase the priority of a process",
				ph7_function_name(pCtx));
			ph7_result_bool(pCtx,0);
		}else{
			ph7_result_bool(pCtx,1);
		}
	}
#else
	ph7_result_bool(pCtx,0);
#endif
	return PH7_OK;
}
PH7_PRIVATE int PH7_builtin_popen(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zCommand, *zMode;
	char zPosix[8];
	pipe_private *pPipe;
	io_private *pDev;
	int nCmdLen, nModeLen, nPosix, i, bDropped = 0;
	SXUNUSED(nArg);   /* Arity is enforced from aBuiltinSig[] before the call */
	/* Extract the command and mode */
	zCommand = ph7_value_to_string(apArg[0], &nCmdLen);
	zMode = ph7_value_to_string(apArg[1], &nModeLen);
	/*
	 * php's mode rule, and the only one it has: ONE 'b' — C's binary flag, which
	 * popen(3) itself refuses — is dropped from the mode on POSIX, and what is
	 * left must be exactly "r", "w", "rb" or "wb". PHL used to read mode[0] and
	 * hand the REST to popen(3) unexamined, which was wrong in both directions:
	 * `popen($cmd, 'rb')`, the ordinary binary spelling, answered FALSE because
	 * glibc rejected the 'b', and `popen($cmd, 'rr')` opened a pipe php refuses.
	 */
	nPosix = 0;
#ifdef __WINNT__
	SXUNUSED(bDropped);   /* cmd.exe keeps the 'b': _popen understands it */
#endif
	for( i = 0 ; i < nModeLen && nPosix < (int)sizeof(zPosix) - 1 ; ++i ){
#ifndef __WINNT__
		if( zMode[i] == 'b' && !bDropped ){
			bDropped = 1;   /* php drops the FIRST one and only that one */
			continue;
		}
#endif
		zPosix[nPosix++] = zMode[i];
	}
	zPosix[nPosix] = 0;
	if( nPosix > 2
	 || (nPosix == 1 && zPosix[0] != 'r' && zPosix[0] != 'w')
	 || (nPosix == 2 && SyMemcmp(zPosix,"rb",sizeof("rb")-1) != 0
	                 && SyMemcmp(zPosix,"wb",sizeof("wb")-1) != 0) ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"popen(): Argument #2 ($mode) must be one of \"r\", \"rb\", \"w\", or \"wb\"");
	}
	/* Open the pipe. An EMPTY mode passes php's check above and fails HERE, in
	 * popen(3) — php reports it as an open failure and so does this, rather than
	 * letting the platform layer read mode[0] out of an empty string. */
	pPipe = nPosix > 0 ? PipeOpen(pCtx->pVm, zCommand, zPosix) : 0;
	if( pPipe == 0 ){
		/* php names both arguments in this one: `popen(cmd,mode): message`. PHL
		 * answered FALSE in silence, so a script had nothing to report. */
		if( nPosix < 1 ){
			errno = EINVAL;
		}
		PH7_VmThrowWarningFmt(pCtx->pVm,"%s(%s,%s): %s",
			ph7_function_name(pCtx),zCommand,zPosix,VfsStrerror(errno));
		ph7_result_bool(pCtx, 0);
		return PH7_OK;
	}
	/* Allocate an io_private instance to wrap the pipe */
	pDev = (io_private *)ph7_context_alloc_chunk(pCtx, sizeof(io_private), TRUE, FALSE);
	if( pDev == 0 ){
		ph7_context_throw_error(pCtx, PH7_CTX_ERR, "PH7 is running out of memory");
		PipeClose(pPipe);
		ph7_result_bool(pCtx, 0);
		return PH7_OK;
	}
	/* Initialize the io_private structure */
	InitIOPrivate(pCtx->pVm, &sPipe_Stream, pDev);
	/* A pipe has no wrapper and no path, so php's meta reports the MODE and
	 * neither `wrapper_type` nor `uri`: an empty URI is what leaves them out.
	 * The mode is the one the script GAVE ("rb", "br"): only popen(3) is handed
	 * the copy without its 'b'. */
	SetIOPrivateOpenedAs(pDev,0,0,zMode,nModeLen);
	pDev->pHandle = pPipe;
	/* Return the io_private instance as a resource */
	ph7_result_resource(pCtx, pDev);
	return PH7_OK;
}
/*
 * int pclose(resource $handle)
 *  Closes a process file pointer opened by popen() and returns the exit code.
 * Parameters
 *  $handle
 *   The file pointer must be valid, and must have been returned by popen().
 * Return
 *  Returns the termination status of the process that was run, or -1 on error.
 */
PH7_PRIVATE int PH7_builtin_pclose(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const ph7_io_stream *pStream;
	pipe_private *pPipe;
	io_private *pDev;
	int status,rc;
	if( nArg < 1 ){
		/* Missing/Invalid arguments, return -1 */
		ph7_context_throw_error(pCtx, PH7_CTX_WARNING, "Expecting an IO handle");
		ph7_result_int(pCtx, -1);
		return PH7_OK;
	}
	/* php's screen, and it names this one's argument `$handle` rather than
	 * `$stream`: a non-resource and an already-CLOSED pipe are both TypeErrors. */
	pDev = PH7_StreamHandleArg(pCtx,apArg[0],1,"handle",&rc);
	if( pDev == 0 ){
		return rc;
	}
	/* Point to the target IO stream device */
	pStream = pDev->pStream;
	if( pStream == 0 || !is_pipe_stream(pStream) ){
		ph7_context_throw_error(pCtx, PH7_CTX_WARNING, "Expecting a pipe handle from popen()");
		ph7_result_int(pCtx, -1);
		return PH7_OK;
	}
	/* Get the pipe handle */
	pPipe = (pipe_private *)pDev->pHandle;
	/* A write chain gets its closing call while the pipe is still open. */
	PH7_StreamFilterReleaseChains(pDev);
	/* Close the pipe and get exit status */
	status = PipeClose(pPipe);
	/* Keep the handle alive but flag it closed so shared copies see it */
	MarkIOPrivateClosed(pDev);
	/* Return the exit status */
	ph7_result_int(pCtx, status);
	return PH7_OK;
}
/*
 * bool mail(string $to, string $subject, string $message,
 *           array|string $additional_headers = [], string $additional_params = "")
 *
 * php's mail(), on the sendmail path: the message is written to the
 * `sendmail_path` command (with `$additional_params`, or the
 * mail.force_extra_parameters that override them, shell-escaped after it) as
 * `To:`, `Subject:`, the extra headers, a blank line and the body, each line
 * ended the way mail.cr_lf_mode says. $to and $subject lose trailing space and
 * have their control characters turned into spaces, a folded line (CRLF then a
 * space or tab) excepted. An array of headers is screened and built the way php
 * builds it; a string is right-trimmed and must not have stray or doubled
 * newlines. The answer is the command's: true when it exits 0 (or 75, sendmail's
 * "try later"), false with php's warning otherwise. Windows without a
 * sendmail_path is php's SMTP client, which this engine does not have: it
 * answers the failed connection php reports when no server is listening.
 */
static int MailHeaderNameOk(const char *z,sxu32 n)
{
	sxu32 i;
	for( i = 0 ; i < n ; i++ ){
		unsigned char c = (unsigned char)z[i];
		if( c < 33 || c > 126 || c == ':' ){
			return 0;
		}
	}
	return 1;
}
/* php_mail_build_headers_check_field_value(): 0 for a good value, or the error */
static const char * MailHeaderValueError(const char *z,sxu32 n)
{
	sxu32 i = 0;
	while( i < n ){
		if( z[i] == '\r' ){
			if( i + 1 >= n || z[i+1] != '\n' ){
				return "contains CR character that is not allowed in the header";
			}
			if( n - i >= 3 && (z[i+2] == ' ' || z[i+2] == '\t') ){
				i += 3;
				continue;
			}
			return "contains CRLF characters that are used as a line separator and are not allowed in the header";
		}
		if( z[i] == '\n' ){
			if( n - i >= 2 && (z[i+1] == ' ' || z[i+1] == '\t') ){
				i += 2;
				continue;
			}
			return "contains LF character that is not allowed in the header";
		}
		if( z[i] == 0 ){
			return "contains NULL character that is not allowed in the header";
		}
		i++;
	}
	return 0;
}
/* One `Name: value` line of the array form, after php's two screens. */
static int MailHeaderAppend(ph7_context *pCtx,SyBlob *pOut,ph7_value *pKey,ph7_value *pVal)
{
	const char *zKey,*zVal,*zWhy;
	int nKey,nVal;
	zKey = ph7_value_to_string(pKey,&nKey);
	if( !MailHeaderNameOk(zKey,(sxu32)nKey) ){
		return PH7_VmThrowException(pCtx,"ValueError","Header name \"%.*s\" contains invalid characters",nKey,zKey);
	}
	zVal = ph7_value_to_string(pVal,&nVal);
	zWhy = MailHeaderValueError(zVal,(sxu32)nVal);
	if( zWhy ){
		return PH7_VmThrowException(pCtx,"ValueError","Header \"%.*s\" %s",nKey,zKey,zWhy);
	}
	SyBlobAppend(pOut,zKey,(sxu32)nKey);
	SyBlobAppend(pOut,": ",2);
	SyBlobAppend(pOut,zVal,(sxu32)nVal);
	SyBlobAppend(pOut,"\r\n",2);
	return PH7_OK;
}
typedef struct MailHdrWalk MailHdrWalk;
struct MailHdrWalk {
	ph7_context *pCtx;
	SyBlob *pOut;
	ph7_value *pKey;   /* the header the list belongs to */
	sxi32 rc;
};
/* The list form of one header: numeric keys and string values only. */
static int MailHeaderListStep(ph7_value *pKey,ph7_value *pVal,void *pUserData)
{
	MailHdrWalk *p = (MailHdrWalk *)pUserData;
	const char *zName;
	char zGiven[256];
	int nName;
	zName = ph7_value_to_string(p->pKey,&nName);
	if( ph7_value_is_string(pKey) ){
		const char *zK;
		int nK;
		zK = ph7_value_to_string(pKey,&nK);
		p->rc = PH7_VmThrowException(p->pCtx,"TypeError",
			"Header \"%.*s\" must only contain numeric keys, \"%.*s\" found",nName,zName,nK,zK);
		return PH7_ABORT;
	}
	if( !ph7_value_is_string(pVal) ){
		p->rc = PH7_VmThrowException(p->pCtx,"TypeError",
			"Header \"%.*s\" must only contain values of type string, %s found",nName,zName,
			VmValueGivenName(pVal,zGiven,sizeof(zGiven)));
		return PH7_ABORT;
	}
	p->rc = MailHeaderAppend(p->pCtx,p->pOut,p->pKey,pVal);
	return p->rc == PH7_OK ? PH7_OK : PH7_ABORT;
}
/* php_mail_build_headers(): the array form, in its order, ending without the last CRLF. */
static int MailHeaderStep(ph7_value *pKey,ph7_value *pVal,void *pUserData)
{
	/* the headers php allows once only: an array of them is refused */
	static const char *const azSingle[] = { "orig-date", "from", "sender", "reply-to", "cc", "bcc",
		"message-id", "references", "in-reply-to" };
	MailHdrWalk *p = (MailHdrWalk *)pUserData;
	const char *zKey;
	char zGiven[256];
	int nKey;
	sxu32 i;
	if( !ph7_value_is_string(pKey) ){
		const char *zIdx;
		int nIdx;
		zIdx = ph7_value_to_string(pKey,&nIdx);
		p->rc = PH7_VmThrowException(p->pCtx,"TypeError","Header name cannot be numeric, %.*s given",nIdx,zIdx);
		return PH7_ABORT;
	}
	zKey = ph7_value_to_string(pKey,&nKey);
	if( (nKey == 2 && SyStrnicmp(zKey,"to",2) == 0) || (nKey == 7 && SyStrnicmp(zKey,"subject",7) == 0) ){
		p->rc = PH7_VmThrowException(p->pCtx,"ValueError","The additional headers cannot contain the \"%s\" header",
			nKey == 2 ? "To" : "Subject");
		return PH7_ABORT;
	}
	if( ph7_value_is_string(pVal) ){
		p->rc = MailHeaderAppend(p->pCtx,p->pOut,pKey,pVal);
		return p->rc == PH7_OK ? PH7_OK : PH7_ABORT;
	}
	if( ph7_value_is_array(pVal) ){
		MailHdrWalk sList;
		for( i = 0 ; i < SX_ARRAYSIZE(azSingle) ; i++ ){
			if( (sxu32)nKey == SyStrlen(azSingle[i]) && SyStrnicmp(zKey,azSingle[i],(sxu32)nKey) == 0 ){
				p->rc = PH7_VmThrowException(p->pCtx,"TypeError","Header \"%s\" must be of type string, array given",azSingle[i]);
				return PH7_ABORT;
			}
		}
		sList.pCtx = p->pCtx;
		sList.pOut = p->pOut;
		sList.pKey = pKey;
		sList.rc = PH7_OK;
		ph7_array_walk(pVal,MailHeaderListStep,&sList);
		p->rc = sList.rc;
		return p->rc == PH7_OK ? PH7_OK : PH7_ABORT;
	}
	p->rc = PH7_VmThrowException(p->pCtx,"TypeError","Header \"%.*s\" must be of type array|string, %s given",
		nKey,zKey,VmValueGivenName(pVal,zGiven,sizeof(zGiven)));
	return PH7_ABORT;
}
/* php_mail_detect_multiple_crlf() */
static int MailHeadersMalformed(const char *z,sxu32 n)
{
	sxu32 i = 0;
	if( n == 0 ){
		return 0;
	}
	if( (unsigned char)z[0] < 33 || (unsigned char)z[0] > 126 || z[0] == ':' ){
		return 1;
	}
	while( i < n ){
		if( z[i] == '\r' ){
			if( i + 1 >= n || z[i+1] == '\r' || (z[i+1] == '\n' && (i + 2 >= n || z[i+2] == '\n' || z[i+2] == '\r')) ){
				return 1;
			}
			i += 2;
		}else if( z[i] == '\n' ){
			if( i + 1 >= n || z[i+1] == '\r' || z[i+1] == '\n' ){
				return 1;
			}
			i += 2;
		}else{
			i++;
		}
	}
	return 0;
}
/* $to and $subject: trailing whitespace gone, control characters spaces, a folded line kept */
static void MailCleanField(const char *z,sxu32 n,SyBlob *pOut)
{
	sxu32 i;
	while( n > 0 && (z[n-1] == ' ' || (z[n-1] >= '\t' && z[n-1] <= '\r')) ){
		n--;
	}
	/* php's copy is a C string: it ends at the first NUL (the screen refused those) */
	for( i = 0 ; i < n ; i++ ){
		unsigned char c = (unsigned char)z[i];
		if( c < 0x20 || c == 0x7F ){
			if( c == '\r' && i + 2 < n + 1 && i + 1 < n && z[i+1] == '\n' && i + 2 < n && (z[i+2] == ' ' || z[i+2] == '\t') ){
				/* RFC 822 long-header separator: CRLF and the white space after it stay */
				SyBlobAppend(pOut,&z[i],3);
				i += 2;
				while( i + 1 < n && (z[i+1] == ' ' || z[i+1] == '\t') ){
					i++;
					SyBlobAppend(pOut,&z[i],1);
				}
				continue;
			}
			SyBlobAppend(pOut," ",1);
			continue;
		}
		SyBlobAppend(pOut,&z[i],1);
	}
}
/* One line of mail.log: to syslog, or appended to the file with php's date. */
static void MailLog(ph7_context *pCtx,const char *zLog,int nLog,const char *zTo,const char *zHdr,sxu32 nHdr,const char *zSubject)
{
	ph7_vm *pVm = pCtx->pVm;
	SyString *pFile = PH7_VmExecutingUnitFile(pVm);
	SyBlob sLine;
	char *z;
	sxu32 i;
	SyBlobInit(&sLine,&pVm->sAllocator);
	SyBlobFormat(&sLine,"mail() on [%.*s:%u]: To: %s -- Headers: %.*s -- Subject: %s",
		pFile ? (int)pFile->nByte : 7,pFile ? pFile->zString : "Unknown",(unsigned int)pVm->nCurLine,
		zTo,(int)nHdr,zHdr ? zHdr : "",zSubject);
	z = (char *)SyBlobData(&sLine);
	if( zHdr ){
		for( i = 0 ; i < SyBlobLength(&sLine) ; i++ ){
			if( z[i] == '\r' || z[i] == '\n' ){
				z[i] = ' ';   /* one log line is one line */
			}
		}
	}
	if( nLog == 6 && SyMemcmp(zLog,"syslog",6) == 0 ){
		ph7_value sPrio,sMsg,sFunc;
		ph7_value *apArg[2];
		PH7_MemObjInitFromInt(pVm,&sPrio,5 /* LOG_NOTICE */);
		PH7_MemObjInitFromString(pVm,&sMsg,0);
		PH7_MemObjStringAppend(&sMsg,(const char *)SyBlobData(&sLine),SyBlobLength(&sLine));
		PH7_MemObjInitFromString(pVm,&sFunc,0);
		PH7_MemObjStringAppend(&sFunc,"syslog",6);
		apArg[0] = &sPrio; apArg[1] = &sMsg;
		PH7_VmCallUserFunction(pVm,&sFunc,2,apArg,0);
		PH7_MemObjRelease(&sPrio); PH7_MemObjRelease(&sMsg); PH7_MemObjRelease(&sFunc);
	}else{
		ph7_value sFmt,sDate,sFunc,sPath,sData,sFlag;
		ph7_value *apArg[3];
		SyBlob sEntry;
		/* "[d-M-Y H:i:s e] line" + PHP_EOL, appended: php's date and file stream */
		PH7_MemObjInitFromString(pVm,&sFmt,0);
		PH7_MemObjStringAppend(&sFmt,"d-M-Y H:i:s e",13);
		PH7_MemObjInit(pVm,&sDate);
		PH7_MemObjInitFromString(pVm,&sFunc,0);
		PH7_MemObjStringAppend(&sFunc,"date",4);
		apArg[0] = &sFmt;
		PH7_VmCallUserFunction(pVm,&sFunc,1,apArg,&sDate);
		SyBlobInit(&sEntry,&pVm->sAllocator);
		SyBlobAppend(&sEntry,"[",1);
		if( sDate.iFlags & MEMOBJ_STRING ){
			SyBlobAppend(&sEntry,SyBlobData(&sDate.sBlob),SyBlobLength(&sDate.sBlob));
		}
		SyBlobAppend(&sEntry,"] ",2);
		SyBlobAppend(&sEntry,SyBlobData(&sLine),SyBlobLength(&sLine));
#ifdef __WINNT__
		SyBlobAppend(&sEntry,"\r\n",2);
#else
		SyBlobAppend(&sEntry,"\n",1);
#endif
		PH7_MemObjInitFromString(pVm,&sPath,0);
		PH7_MemObjStringAppend(&sPath,zLog,(sxu32)nLog);
		PH7_MemObjInitFromString(pVm,&sData,0);
		PH7_MemObjStringAppend(&sData,(const char *)SyBlobData(&sEntry),SyBlobLength(&sEntry));
		PH7_MemObjInitFromInt(pVm,&sFlag,8 /* FILE_APPEND */);
		SyBlobReset(&sFunc.sBlob);
		PH7_MemObjStringAppend(&sFunc,"file_put_contents",17);
		apArg[0] = &sPath; apArg[1] = &sData; apArg[2] = &sFlag;
		PH7_VmCallUserFunction(pVm,&sFunc,3,apArg,0);
		SyBlobRelease(&sEntry);
		PH7_MemObjRelease(&sFmt); PH7_MemObjRelease(&sDate); PH7_MemObjRelease(&sFunc);
		PH7_MemObjRelease(&sPath); PH7_MemObjRelease(&sData); PH7_MemObjRelease(&sFlag);
	}
	SyBlobRelease(&sLine);
}
/* php_mail_build_headers(): the array form into pOut, its last CRLF dropped.
 * Answers PH7_OK, or the status of the TypeError/ValueError it threw. */
PH7_PRIVATE sxi32 PH7_MailBuildHeaders(ph7_context *pCtx,ph7_value *pArr,SyBlob *pOut)
{
	MailHdrWalk sWalk;
	sWalk.pCtx = pCtx;
	sWalk.pOut = pOut;
	sWalk.pKey = 0;
	sWalk.rc = PH7_OK;
	ph7_array_walk(pArr,MailHeaderStep,&sWalk);
	if( sWalk.rc != PH7_OK ){
		return sWalk.rc;
	}
	if( SyBlobLength(pOut) >= 2 ){
		pOut->nByte -= 2;   /* the last CRLF */
	}
	return PH7_OK;
}
/* $to, as both mail functions clean it: NUL-terminated in pOut */
PH7_PRIVATE void PH7_MailCleanField(const char *z,sxu32 n,SyBlob *pOut)
{
	MailCleanField(z,n,pOut);
	SyBlobNullAppend(pOut);
}
/* $additional_params, or mail.force_extra_parameters, shell-escaped into pOut */
PH7_PRIVATE void PH7_MailExtraParams(ph7_vm *pVm,const char *z,int n,SyBlob *pOut)
{
	SyBlob sForced;
	SyBlobInit(&sForced,&pVm->sAllocator);
	PH7_VmIniGetStr(pVm,"mail.force_extra_parameters",&sForced);
	if( SyBlobLength(&sForced) > 0 ){
		ShellEscapeCmd((const unsigned char *)SyBlobData(&sForced),SyBlobLength(&sForced),pOut);
	}else if( n > 0 ){
		ShellEscapeCmd((const unsigned char *)z,(sxu32)n,pOut);
	}
	SyBlobRelease(&sForced);
}
/*
 * php_mail(): log the call, settle the line ending and the X header, screen the
 * headers, and hand the message to sendmail_path. zTo and zSubject are already
 * what goes on their lines (NUL-terminated); zExtra is the escaped parameter
 * string or empty. Answers 1 when delivery succeeded, after php's warnings.
 */
PH7_PRIVATE int PH7_MailDeliver(ph7_context *pCtx,const char *zTo,const char *zSubject,
	const char *zMessage,int nMessage,SyBlob *pHdr,const char *zExtra,sxu32 nExtra)
{
	ph7_vm *pVm = pCtx->pVm;
	const char *zLineSep;
	SyBlob sHdr,sCmd,sMode,sPath,sLog;
	int bLf = 0,bOk = 0,i;
	SyBlobInit(&sHdr,&pVm->sAllocator);
	SyBlobAppend(&sHdr,SyBlobData(pHdr),SyBlobLength(pHdr));
	/* mail.log, before anything is sent */
	SyBlobInit(&sLog,&pVm->sAllocator);
	PH7_VmIniGetStr(pVm,"mail.log",&sLog);
	if( SyBlobLength(&sLog) > 0 ){
		MailLog(pCtx,(const char *)SyBlobData(&sLog),(int)SyBlobLength(&sLog),zTo,
			SyBlobLength(&sHdr) ? (const char *)SyBlobData(&sHdr) : 0,SyBlobLength(&sHdr),zSubject);
	}
	SyBlobRelease(&sLog);
	/* the line ending: mail.cr_lf_mode, and the older mixed_lf_and_crlf under crlf */
	SyBlobInit(&sMode,&pVm->sAllocator);
	PH7_VmIniGetStr(pVm,"mail.cr_lf_mode",&sMode);
	if( SyBlobLength(&sMode) == 2 && SyMemcmp(SyBlobData(&sMode),"lf",2) == 0 ){
		zLineSep = "\n";
		bLf = 1;
	}else if( SyBlobLength(&sMode) == 5 && SyMemcmp(SyBlobData(&sMode),"mixed",5) == 0 ){
		zLineSep = "\n";
	}else if( SyBlobLength(&sMode) == 2 && SyMemcmp(SyBlobData(&sMode),"os",2) == 0 ){
#ifdef __WINNT__
		zLineSep = "\r\n";
#else
		zLineSep = "\n";
#endif
	}else{
		zLineSep = PH7_VmIniGetBool(pVm,"mail.mixed_lf_and_crlf",0) ? "\n" : "\r\n";
	}
	SyBlobRelease(&sMode);
	if( PH7_VmIniGetBool(pVm,"mail.add_x_header",0) ){
		/* php_getuid(): the MAIN script's owner, the process's for code with no file */
		SyString *pFile = PH7_VmExecutingUnitFile(pVm);
		const char *zBase = pFile ? pFile->zString : "Unknown";
		sxu32 nBase = pFile ? pFile->nByte : 7,k;
		long long iUid = 0;
		SyBlob sX;
#ifndef __WINNT__
		struct stat sSt;
		iUid = (long long)getuid();
		if( !pVm->bMainPhpOnly && SySetUsed(&pVm->aFiles) > 0 ){
			SyString *pMain = (SyString *)SySetBasePtr(&pVm->aFiles);
			char zPath[4096];
			if( pMain->nByte < sizeof(zPath) ){
				SyMemcpy(pMain->zString,zPath,pMain->nByte);
				zPath[pMain->nByte] = 0;
				if( stat(zPath,&sSt) == 0 ){
					iUid = (long long)sSt.st_uid;
				}
			}
		}
#endif
		for( k = nBase ; k > 0 ; k-- ){
			if( zBase[k-1] == '/'
#ifdef __WINNT__
			 || zBase[k-1] == '\\'
#endif
			 ){
				break;
			}
		}
		SyBlobInit(&sX,&pVm->sAllocator);
		SyBlobFormat(&sX,"X-PHP-Originating-Script: %qd:%.*s",(sxi64)iUid,(int)(nBase - k),&zBase[k]);
		if( SyBlobLength(&sHdr) > 0 ){
			SyBlobAppend(&sX,zLineSep,(sxu32)SyStrlen(zLineSep));
			SyBlobAppend(&sX,SyBlobData(&sHdr),SyBlobLength(&sHdr));
		}
		SyBlobReset(&sHdr);
		SyBlobAppend(&sHdr,SyBlobData(&sX),SyBlobLength(&sX));
		SyBlobRelease(&sX);
	}
	if( MailHeadersMalformed((const char *)SyBlobData(&sHdr),SyBlobLength(&sHdr)) ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Multiple or malformed newlines found in additional_header");
		goto done;
	}
	SyBlobInit(&sPath,&pVm->sAllocator);
	PH7_VmIniGetStr(pVm,"sendmail_path",&sPath);
#ifdef __WINNT__
	if( PH7_VmIniIsUnset(pVm,"sendmail_path") ){
		/* php's TSendMail, which needs an SMTP server; without one php reports
		 * the connection that failed, and so does this */
		SyBlob sHost,sPort;
		SyBlobInit(&sHost,&pVm->sAllocator);
		SyBlobInit(&sPort,&pVm->sAllocator);
		PH7_VmIniGetStr(pVm,"SMTP",&sHost);
		PH7_VmIniGetStr(pVm,"smtp_port",&sPort);
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"Failed to connect to mailserver at \"%.*s\" port %.*s, verify your \"SMTP\" and \"smtp_port\" setting in php.ini or use ini_set()",
			(int)SyBlobLength(&sHost),(const char *)SyBlobData(&sHost),
			(int)SyBlobLength(&sPort),(const char *)SyBlobData(&sPort));
		SyBlobRelease(&sHost);
		SyBlobRelease(&sPort);
		SyBlobRelease(&sPath);
		goto done;
	}
#endif
	SyBlobInit(&sCmd,&pVm->sAllocator);
	SyBlobAppend(&sCmd,SyBlobData(&sPath),SyBlobLength(&sPath));
	if( nExtra > 0 ){
		SyBlobAppend(&sCmd," ",1);
		SyBlobAppend(&sCmd,zExtra,nExtra);
	}
	SyBlobNullAppend(&sCmd);
	{
		FILE *pOut;
#ifdef __WINNT__
		pipe_private *pPipe = PipeOpen(pVm,(const char *)SyBlobData(&sCmd),"wb");
		pOut = pPipe ? pPipe->pFile : 0;
#else
		errno = 0;
		pOut = popen((const char *)SyBlobData(&sCmd),"w");
#endif
		if( pOut == 0 ){
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Could not execute mail delivery program '%.*s'",
				(int)SyBlobLength(&sPath),(const char *)SyBlobData(&sPath));
		}else{
			int iStatus;
			fprintf(pOut,"To: %s%s",zTo,zLineSep);
			fprintf(pOut,"Subject: %s%s",zSubject,zLineSep);
			if( SyBlobLength(&sHdr) > 0 ){
				fwrite(SyBlobData(&sHdr),1,SyBlobLength(&sHdr),pOut);
				fputs(zLineSep,pOut);
			}
			fputs(zLineSep,pOut);
			if( bLf ){
				/* lf mode: the body's CRLFs are LFs too */
				for( i = 0 ; i < nMessage ; i++ ){
					if( zMessage[i] == '\r' && i + 1 < nMessage && zMessage[i+1] == '\n' ){
						continue;
					}
					fputc(zMessage[i],pOut);
				}
			}else{
				/* a C string to php: the body ends at a NUL */
				fputs(zMessage,pOut);
			}
			fputs(zLineSep,pOut);
#ifdef __WINNT__
			iStatus = PipeClose(pPipe);
			if( iStatus != 0 && iStatus != 75 ){
				ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Sendmail exited with non-zero exit code %d",iStatus);
			}else{
				bOk = 1;
			}
#else
			iStatus = pclose(pOut);
			if( iStatus == -1 ){
				ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Sendmail pclose failed %d (%s)",errno,strerror(errno));
			}else if( WIFSIGNALED(iStatus) ){
				ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Sendmail killed by signal %d (%s)",
					WTERMSIG(iStatus),strsignal(WTERMSIG(iStatus)));
			}else if( !WIFEXITED(iStatus) ){
				ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Sendmail did not exit");
			}else if( WEXITSTATUS(iStatus) != 0 && WEXITSTATUS(iStatus) != 75 /* EX_TEMPFAIL */ ){
				ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Sendmail exited with non-zero exit code %d",
					WEXITSTATUS(iStatus));
			}else{
				bOk = 1;
			}
#endif
		}
	}
	SyBlobRelease(&sCmd);
	SyBlobRelease(&sPath);
done:
	SyBlobRelease(&sHdr);
	return bOk;
}
PH7_PRIVATE int PH7_builtin_mail(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	const char *zMessage;
	int nMessage,i;
	SyBlob sTo,sSubject,sHdr,sExtra;
	sxi32 rc;
	if( nArg < 3 ){
		return PH7_OK; /* the declared signature's count screen already spoke */
	}
	/* php's path parameters: no NUL byte in any of them */
	for( i = 0 ; i < 3 ; i++ ){
		static const char *const azName[] = { "to", "subject", "message" };
		const char *z;
		int n;
		z = ph7_value_to_string(apArg[i],&n);
		if( n > 0 && SyByteFind(z,(sxu32)n,0,0) == SXRET_OK ){
			return PH7_VmThrowException(pCtx,"ValueError","mail(): Argument #%d ($%s) must not contain any null bytes",
				i + 1,azName[i]);
		}
	}
	if( nArg > 4 ){
		const char *z;
		int n;
		z = ph7_value_to_string(apArg[4],&n);
		if( n > 0 && SyByteFind(z,(sxu32)n,0,0) == SXRET_OK ){
			return PH7_VmThrowException(pCtx,"ValueError","mail(): Argument #5 ($additional_params) must not contain any null bytes");
		}
	}
	SyBlobInit(&sHdr,&pVm->sAllocator);
	if( nArg > 3 ){
		if( ph7_value_is_array(apArg[3]) ){
			rc = PH7_MailBuildHeaders(pCtx,apArg[3],&sHdr);
			if( rc != PH7_OK ){
				SyBlobRelease(&sHdr);
				return rc;
			}
		}else{
			const char *z;
			int n;
			z = ph7_value_to_string(apArg[3],&n);
			if( n > 0 && SyByteFind(z,(sxu32)n,0,0) == SXRET_OK ){
				SyBlobRelease(&sHdr);
				return PH7_VmThrowException(pCtx,"ValueError",
					"mail(): Argument #4 ($additional_headers) must not contain any null bytes");
			}
			/* php_trim(..., mode 2): the RIGHT end only */
			while( n > 0 && (z[n-1] == ' ' || z[n-1] == '\t' || z[n-1] == '\n' || z[n-1] == '\r'
			       || z[n-1] == '\v' || z[n-1] == 0) ){
				n--;
			}
			SyBlobAppend(&sHdr,z,(sxu32)n);
		}
	}
	SyBlobInit(&sTo,&pVm->sAllocator);
	SyBlobInit(&sSubject,&pVm->sAllocator);
	{
		const char *z;
		int n;
		z = ph7_value_to_string(apArg[0],&n);
		PH7_MailCleanField(z,(sxu32)n,&sTo);
		z = ph7_value_to_string(apArg[1],&n);
		PH7_MailCleanField(z,(sxu32)n,&sSubject);
	}
	SyBlobInit(&sExtra,&pVm->sAllocator);
	{
		const char *z = "";
		int n = 0;
		if( nArg > 4 ){
			z = ph7_value_to_string(apArg[4],&n);
		}
		PH7_MailExtraParams(pVm,z,n,&sExtra);
	}
	zMessage = ph7_value_to_string(apArg[2],&nMessage);
	i = PH7_MailDeliver(pCtx,(const char *)SyBlobData(&sTo),(const char *)SyBlobData(&sSubject),
		zMessage,nMessage,&sHdr,(const char *)SyBlobData(&sExtra),SyBlobLength(&sExtra));
	SyBlobRelease(&sTo);
	SyBlobRelease(&sSubject);
	SyBlobRelease(&sHdr);
	SyBlobRelease(&sExtra);
	ph7_result_bool(pCtx,i);
	return PH7_OK;
}
/*
 * proc_open() / proc_close() / proc_get_status() / proc_terminate()
 *   Run a command via fork()/exec() with fine-grained control over its
 *   standard descriptors (php's process-control family). The returned
 *   "process" resource wraps a small proc_private whose leading bytes mirror
 *   io_private (a distinct magic) so is_resource()/gettype() probes stay in
 *   bounds and report it as a live, non-stream resource.
 */
#ifdef __UNIXES__
typedef struct proc_private proc_private;
struct proc_private
{
	io_private base;   /* io_private-compatible header (base.iMagic == PROC_PRIVATE_MAGIC) */
	int pid;           /* child process id */
	/* php's waitpid_cached(): only an EXITED status is kept, since a stopped
	 * or signalled one is not final -- so after a signal the next wait is the
	 * system's ECHILD, which proc_get_status() reads as not running and
	 * proc_close() as -1 */
	int bCached;
	int iCachedStatus;
	SyBlob sCommand;   /* proc_get_status()'s `command`: the string, or argv[0] */
	/* The parent ends this handle created and handed to $pipes. php's proc resource
	 * OWNS them: its destructor closes every one before it waits, with the comment
	 * "Close all pipes first, so that the child may exit" -- and proc_close() IS that
	 * destructor, so after it the script's own $pipes entries are closed resources.
	 * Without the ownership a child reading its stdin never sees EOF and the wait
	 * never returns: monolog's ProcessHandler suite hung the engine forever there.
	 * The device structs are never freed on close (MarkIOPrivateClosed only flags
	 * them), so these stay valid even when the script closed them first. */
	io_private **apPipe;
	int nPipe;
};
/* Close a parent pipe end this handle still owns, exactly as fclose() would. */
static void ProcClosePipe(io_private *pEnd)
{
	if( pEnd == 0 || pEnd->iMagic != IO_PRIVATE_MAGIC || pEnd->pStream == 0 ){
		return; /* the script closed it already, or it never opened */
	}
	PH7_StreamFilterReleaseChains(pEnd);
	PH7_StreamCloseHandle(pEnd->pStream,pEnd->pHandle);
	MarkIOPrivateClosed(pEnd);
}
/* Wrap a raw fd as an fopen-style stream resource (a php pipe end). */
static io_private * ProcWrapFd(ph7_vm *pVm,int fd,const char *zMode)
{
	io_private *pDev = (io_private *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(io_private));
	if( pDev == 0 ){
		return 0;
	}
	InitIOPrivate(pVm,&sUnixFileStream,pDev);
	/* Same shape as popen()'s end: a proc_open() pipe carries no path, and its
	 * mode is the direction the PARENT holds — the opposite of the child's. */
	SetIOPrivateOpenedAs(pDev,0,0,zMode,(int)strlen(zMode));
	pDev->pHandle = SX_INT_TO_PTR(fd);
	return pDev;
}
/* A spec entry php refused with a warning: proc_open() answers false. Positive,
 * so no rc a throw answers (PH7_ABORT included) can be mistaken for it. */
#define PROC_SPEC_REFUSED 1
/* An error handler threw on a warning a cast raised: the call ends there, with
 * the exception the engine's to land. */
#define PROC_SPEC_THREW 2
/* php's zval_try_get_string(): the cast a user sees, which FAILS when the
 * handler of its "Array to string conversion" throws -- php goes no further,
 * where carrying on raised the next diagnostic on top of a pending exception. */
static sxi32 ProcCastUV(ph7_vm *pVm,ph7_value *pVal)
{
	sxi32 nBrc = pVm->nBoundaryRc;
	const void *pResume = (const void *)pVm->pResumeFrame;
	sxi32 rc = PH7_MemObjToStringUV(pVal);
	if( rc == SXRET_OK && PH7_VmClassLookupRaised(pVm,nBrc,pResume) ){
		rc = PROC_SPEC_THREW;
	}
	return rc;
}
/* One parsed descriptor-spec entry: php's descriptorspec_item. Every kind ends
 * as a descriptor the child gets at child_fd; a pipe, a socket and a pty also
 * keep a parent end, which is what $pipes hands out. */
struct proc_desc
{
	int child_fd;      /* the array key: which fd the child sees */
	int child_end;     /* the fd the child gets there */
	int parent_end;    /* the end the parent keeps, -1 for none */
	const char *zMode; /* the mode $pipes reports for parent_end */
};
static void ProcDescClose(struct proc_desc *aDesc,int nDesc)
{
	int i;
	for( i = 0 ; i < nDesc ; ++i ){
		if( aDesc[i].child_end >= 0 ){ close(aDesc[i].child_end); }
		if( aDesc[i].parent_end >= 0 ){ close(aDesc[i].parent_end); }
	}
}
/* What proc_open() allocated to set the child up: argv, envp and the two
 * descriptor lists (apEnd may be 0 once the handle owns it). */
static void ProcFreeSetup(ph7_vm *pVm,char **azArgv,int nArgv,char **azEnv,int nEnv,
	struct proc_desc *aDesc,io_private **apEnd)
{
	int i;
	if( azArgv ){
		for( i = 0 ; i < nArgv ; ++i ){ SyMemBackendFree(&pVm->sAllocator,azArgv[i]); }
		SyMemBackendFree(&pVm->sAllocator,azArgv);
	}
	if( azEnv ){
		for( i = 0 ; i < nEnv ; ++i ){ SyMemBackendFree(&pVm->sAllocator,azEnv[i]); }
		SyMemBackendFree(&pVm->sAllocator,azEnv);
	}
	if( aDesc ){ SyMemBackendFree(&pVm->sAllocator,aDesc); }
	if( apEnd ){ SyMemBackendFree(&pVm->sAllocator,apEnd); }
}
/* Member iIdx of a spec entry, or 0 when it has none. */
static ph7_value * ProcSpecMember(ph7_value *pEntry,int iIdx)
{
	static const char *azIdx[] = { "0", "1", "2" };
	return ph7_array_fetch(pEntry,azIdx[iIdx],1);
}
/* php's get_string_parameter(): member iIdx cast the way the user sees a cast,
 * into pOut (which the caller releases) -- through a copy, since the entry is
 * the script's own array. A missing member is a ValueError naming zWhat. */
static sxi32 ProcSpecString(ph7_context *pCtx,ph7_value *pEntry,int iIdx,const char *zWhat,
	ph7_value *pOut)
{
	ph7_value *pMember = ProcSpecMember(pEntry,iIdx);
	if( pMember == 0 ){
		return PH7_VmThrowException(pCtx,"ValueError","Missing %s",zWhat);
	}
	PH7_MemObjStore(pMember,pOut);
	return ProcCastUV(pCtx->pVm,pOut);
}
/* A stream's descriptor, dup()'d for the child: php's php_stream_cast() to an
 * fd and dup_proc_descriptor(). Answers the new fd, or -1 after the warning. */
static int ProcStreamDup(ph7_context *pCtx,io_private *pDev,int nIndex)
{
	int fd,fdNew;
	ph7_int64 nLost;
	/* php's cast first synchronizes the stream (PH7_StreamCastSync), then
	 * refuses a filtered one outright: the filters would be bypassed. */
	nLost = PH7_StreamCastSync(pDev);
	if( pDev->pReadFilters || pDev->pWriteFilters ){
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Cannot cast a filtered stream on this system");
		return -1;
	}
	fd = PH7_StreamPosixFd(pDev);
#ifdef PH7_ENABLE_NET
	if( fd < 0 ){
		ph7_socket sSock;
		if( PH7_StreamSocketHandle(pDev,&sSock) ){
			fd = (int)sSock;
		}
	}
#endif
	if( fd < 0 ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"Cannot represent a stream of type %s as a File Descriptor",PH7_StreamTypeLabel(pDev));
		return -1;
	}
	if( nLost > 0 ){
		/* what the read buffer still holds never reaches the child, which
		 * reads the descriptor itself: php's cast says so */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"%qd bytes of buffered data lost during stream conversion!",nLost);
	}
	fdNew = dup(fd);
	if( fdNew < 0 ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"Failed to dup() for descriptor %d: %s",nIndex,strerror(errno));
	}
	return fdNew;
}
/*
 * One array entry of the descriptor spec: php's set_proc_descriptor_from_array().
 * The qualifier is cast first, then each kind reads its own members -- a missing
 * one is a ValueError, a kind that cannot be set up a warning. Answers
 * SXRET_OK, PROC_SPEC_REFUSED after a warning (proc_open() answers false), or
 * the rc of what was raised.
 */
static sxi32 ProcSpecFromArray(ph7_context *pCtx,ph7_value *pEntry,struct proc_desc *aDesc,
	int nDesc,int nIndex,int *pPtyMaster,int *pPtySlave)
{
	ph7_vm *pVm = pCtx->pVm;
	struct proc_desc *pD = &aDesc[nDesc];
	ph7_value sType, sMode, sFile;
	const char *zType;
	int nType;
	sxi32 rc;
	PH7_MemObjInit(pVm,&sType);
	PH7_MemObjInit(pVm,&sMode);
	PH7_MemObjInit(pVm,&sFile);
	rc = ProcSpecString(pCtx,pEntry,0,"handle qualifier",&sType);
	if( rc != SXRET_OK ){
		PH7_MemObjRelease(&sType);
		return rc;
	}
	zType = ph7_value_to_string(&sType,&nType);
	if( nType == 4 && SyMemcmp(zType,"pipe",4) == 0 ){
		int fds[2];
		rc = ProcSpecString(pCtx,pEntry,1,"mode parameter for 'pipe'",&sMode);
		if( rc == SXRET_OK ){
			int nMode;
			const char *zMode = ph7_value_to_string(&sMode,&nMode);
			if( pipe(fds) != 0 ){
				ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Unable to create pipe %s",strerror(errno));
				rc = PROC_SPEC_REFUSED;
			}else if( nMode > 0 && zMode[0] == 'w' ){
				/* the child writes: the parent keeps the read end */
				pD->child_end = fds[1]; pD->parent_end = fds[0]; pD->zMode = "r";
			}else{
				/* anything else is the child reading -- php tests for "w" alone */
				pD->child_end = fds[0]; pD->parent_end = fds[1]; pD->zMode = "w";
			}
			if( rc == SXRET_OK ){
				/* php's make_descriptor_cloexec(): without it the NEXT
				 * proc_open()'s child inherits a copy of this pipe, and the first
				 * child never sees EOF on its stdin however carefully the script
				 * closes its own end -- monolog's ProcessHandler suite hung forever
				 * in proc_close() with two handlers alive. The child's end is
				 * dup2()'d into place, which clears the flag there. */
				fcntl(pD->parent_end,F_SETFD,FD_CLOEXEC);
			}
		}
	}else if( nType == 6 && SyMemcmp(zType,"socket",6) == 0 ){
		int aSock[2];
		if( socketpair(AF_UNIX,SOCK_STREAM,0,aSock) != 0 ){
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Unable to create socket pair: %s",strerror(errno));
			rc = PROC_SPEC_REFUSED;
		}else{
			pD->parent_end = aSock[0]; pD->child_end = aSock[1]; pD->zMode = "r+";
			fcntl(pD->parent_end,F_SETFD,FD_CLOEXEC);
		}
	}else if( nType == 4 && SyMemcmp(zType,"file",4) == 0 ){
		rc = ProcSpecString(pCtx,pEntry,1,"file name parameter for 'file'",&sFile);
		if( rc == SXRET_OK ){
			rc = ProcSpecString(pCtx,pEntry,2,"mode parameter for 'file'",&sMode);
		}
		if( rc == SXRET_OK ){
			/* Through the stream layer, as fopen() would open it -- its warnings
			 * are fopen()'s, naming proc_open() -- then down to a descriptor. */
			int nMode, iErr = PH7_STREAM_OPEN_OK;
			const char *zMode = ph7_value_to_string(&sMode,&nMode);
			const char *zErrUri = 0;
			io_private *pDev = PH7_StreamOpenPath(pCtx,&sFile,zMode,nMode,FALSE,0,0,&iErr,&zErrUri);
			rc = PROC_SPEC_REFUSED;
			if( pDev == 0 ){
				if( iErr == PH7_STREAM_OPEN_NODEVICE ){
					VfsThrowNoDeviceWarning(pCtx,zErrUri,FALSE);
				}else if( iErr == PH7_STREAM_OPEN_BADMODE ){
					PH7_VmThrowWarningFmt(pVm,
						"%s(%s): Failed to open stream: `%.*s' is not a valid mode for fopen",
						ph7_function_name(pCtx),zErrUri,nMode,zMode);
				}else if( iErr == PH7_STREAM_OPEN_FAILED ){
					VfsThrowOpenWarning(pCtx,zErrUri);
				}
			}else{
				/* php RELEASES the descriptor from the stream; a dup and the
				 * stream's own close come to the same thing */
				ph7_value sRes;
				pD->child_end = ProcStreamDup(pCtx,pDev,nDesc);
				if( pD->child_end >= 0 ){
					rc = SXRET_OK;
				}
				PH7_MemObjInit(pVm,&sRes);
				ph7_value_resource(&sRes,pDev);
				PH7_MemObjRelease(&sRes);
			}
		}
	}else if( nType == 8 && SyMemcmp(zType,"redirect",8) == 0 ){
		ph7_value *pTarget = ProcSpecMember(pEntry,1);
		char zGiven[64];
		if( pTarget == 0 ){
			rc = PH7_VmThrowException(pCtx,"ValueError","Missing redirection target");
		}else if( !ph7_value_is_int(pTarget) ){
			rc = PH7_VmThrowException(pCtx,"ValueError","Redirection target must be of type int, %s given",
				VmValueGivenName(pTarget,zGiven,sizeof(zGiven)));
		}else{
			/* An index set up EARLIER in the spec, or one of the three standard
			 * descriptors this process passes on unchanged. */
			ph7_int64 iTarget = ph7_value_to_int64(pTarget);
			int fdFrom = -1, k;
			for( k = 0 ; k < nDesc ; ++k ){
				if( aDesc[k].child_fd == iTarget ){
					fdFrom = aDesc[k].child_end;
					break;
				}
			}
			if( fdFrom < 0 && (iTarget < 0 || iTarget > 2) ){
				ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Redirection target %d not found",(int)iTarget);
				rc = PROC_SPEC_REFUSED;
			}else{
				if( fdFrom < 0 ){
					fdFrom = (int)iTarget;
				}
				pD->child_end = dup(fdFrom);
				if( pD->child_end < 0 ){
					ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
						"Failed to dup() for descriptor %d: %s",nIndex,strerror(errno));
					rc = PROC_SPEC_REFUSED;
				}
			}
		}
	}else if( nType == 4 && SyMemcmp(zType,"null",4) == 0 ){
		pD->child_end = open("/dev/null",O_RDWR);
		if( pD->child_end < 0 ){
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Failed to open /dev/null: %s",strerror(errno));
			rc = PROC_SPEC_REFUSED;
		}
	}else if( nType == 3 && SyMemcmp(zType,"pty",3) == 0 ){
		/* Every 'pty' entry shares ONE pseudoterminal: the child gets the slave
		 * side, $pipes the master, both read-write. */
		if( *pPtyMaster < 0 && PH7_ProcOpenPty(pPtyMaster,pPtySlave) != 0 ){
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
				"Could not open PTY (pseudoterminal): %s",strerror(errno));
			rc = PROC_SPEC_REFUSED;
		}else{
			pD->child_end = dup(*pPtySlave);
			pD->parent_end = dup(*pPtyMaster);
			pD->zMode = "r+";
		}
	}else{
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"%s is not a valid descriptor spec/mode",zType);
		rc = PROC_SPEC_REFUSED;
	}
	PH7_MemObjRelease(&sType);
	PH7_MemObjRelease(&sMode);
	PH7_MemObjRelease(&sFile);
	return rc;
}
PH7_PRIVATE int PH7_builtin_proc_open(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	struct proc_desc *aDesc = 0;
	io_private **apEnd = 0; /* the parent ends, handed to the handle below */
	int nEnd = 0;
	int nDesc = 0;
	int iPtyMaster = -1, iPtySlave = -1;
	sxi32 rcSpec = SXRET_OK;
	ph7_value *pSpec, *pPipes, *pEntry;
	ph7_hashmap *pSpecMap;
	ph7_hashmap_node *pNode;
	ph7_vm *pVm = pCtx->pVm;
	char **azArgv = 0;      /* exec argv when the command is an array */
	int nArgv = 0;
	const char *zCmd = 0;   /* exec command when it is a string (via /bin/sh -c) */
	SyBlob sKeepCmd;        /* what proc_get_status() names as `command` */
	const char *zCwd = 0;
	char **azEnv = 0;       /* constructed envp when an env array is supplied */
	int nEnv = 0;
	proc_private *pProc;
	pid_t pid;
	int aExecErr[2];
	int i, rc;
	if( nArg < 3 || !ph7_value_is_array(apArg[1]) ){
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"proc_open() expects a command and a descriptor spec");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* --- Command: array (execvp) or string (/bin/sh -c) --- */
	if( ph7_value_is_array(apArg[0]) ){
		ph7_hashmap *pCmdMap = (ph7_hashmap *)apArg[0]->x.pOther;
		int nCount = (int)ph7_array_count(apArg[0]);
		/* php's screen of an argv array, element by element and in this order: the
		 * user-visible cast (an object with no __toString() throws, an array warns),
		 * then a NUL byte, and -- right after the FIRST element, before the next is
		 * even cast -- an empty program name. An empty array is refused first. */
		if( nCount < 1 ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"proc_open(): Argument #1 ($command) must not be empty");
		}
		azArgv = (char **)SyMemBackendAlloc(&pVm->sAllocator,sizeof(char *)*(nCount+1));
		if( azArgv == 0 ){ ph7_result_bool(pCtx,0); return PH7_OK; }
		pNode = PH7_HashmapFirst(pCmdMap);
		for( i = 0 ; i < nCount && pNode ; ++i ){
			ph7_value sArg;
			int nLen; const char *zs;
			sxi32 rcRefuse = SXRET_OK;
			PH7_MemObjInit(pVm,&sArg);
			PH7_HashmapExtractNodeValue(pNode,&sArg,TRUE);
			rcRefuse = ProcCastUV(pVm,&sArg);
			zs = ph7_value_to_string(&sArg,&nLen);
			if( rcRefuse == SXRET_OK && nLen > 0 && memchr(zs,0,(size_t)nLen) != 0 ){
				rcRefuse = PH7_VmThrowException(pCtx,"ValueError",
					"Command array element %d contains a null byte",i + 1);
			}else if( rcRefuse == SXRET_OK && i == 0 && nLen < 1 ){
				rcRefuse = PH7_VmThrowException(pCtx,"ValueError",
					"First element must contain a non-empty program name");
			}
			if( rcRefuse != SXRET_OK ){
				PH7_MemObjRelease(&sArg);
				while( nArgv > 0 ){
					SyMemBackendFree(&pVm->sAllocator,azArgv[--nArgv]);
				}
				SyMemBackendFree(&pVm->sAllocator,azArgv);
				return rcRefuse == PROC_SPEC_THREW ? PH7_OK : rcRefuse;
			}
			azArgv[nArgv] = (char *)SyMemBackendDup(&pVm->sAllocator,zs,(sxu32)nLen+1);
			if( azArgv[nArgv] ){ azArgv[nArgv][nLen] = 0; nArgv++; }
			PH7_MemObjRelease(&sArg);
			pNode = pNode->pPrev; /* hashmap insertion-order walk */
		}
		azArgv[nArgv] = 0;
	}else{
		int nLen;
		zCmd = ph7_value_to_string(apArg[0],&nLen);
	}
	/* --- Optional cwd (arg 4) and env (arg 5) --- */
	if( nArg > 3 && ph7_value_is_string(apArg[3]) ){
		int nLen; zCwd = ph7_value_to_string(apArg[3],&nLen);
		if( nLen < 1 ){ zCwd = 0; }
	}
	if( nArg > 4 && ph7_value_is_array(apArg[4]) ){
		ph7_hashmap *pEnvMap = (ph7_hashmap *)apArg[4]->x.pOther;
		int nCount = (int)ph7_array_count(apArg[4]);
		azEnv = (char **)SyMemBackendAlloc(&pVm->sAllocator,sizeof(char *)*(nCount+1));
		if( azEnv ){
			pNode = PH7_HashmapFirst(pEnvMap);
			for( i = 0 ; i < nCount && pNode ; ++i ){
				ph7_value sKey, sVal; int nk, nv; const char *zk, *zv; char *zPair;
				int bNamed;
				PH7_MemObjInit(pVm,&sKey); PH7_MemObjInit(pVm,&sVal);
				PH7_HashmapExtractNodeKey(pNode,&sKey);
				PH7_HashmapExtractNodeValue(pNode,&sVal,FALSE);
				zk = ph7_value_to_string(&sKey,&nk);
				/* php's zval_get_string(): an array warns and exports "Array", an
				 * object with no __toString() is a pending Error and exports
				 * nothing -- the process still starts */
				PH7_MemObjToStringHeld(pVm,&sVal);
				zv = ph7_value_to_string(&sVal,&nv);
				/* php drops an entry whose stringified VALUE is empty rather than
				 * exporting `NAME=`: the child's getenv() answers false for it and
				 * $_ENV has no such key. Passing '' is how a caller UNSETS a name
				 * the parent holds, so exporting it empty is a different child. */
				if( nv < 1 ){
					PH7_MemObjRelease(&sKey); PH7_MemObjRelease(&sVal);
					pNode = pNode->pPrev;
					continue;
				}
				/* Only a non-empty STRING key names the variable. php reads an
				 * integer-keyed (or ''-keyed) entry as a ready-made `NAME=VALUE`
				 * string and exports the value verbatim, so a list array like
				 * ['PATH=/bin'] is a valid environment there -- where prefixing
				 * the synthesised key made it `0=PATH=/bin`. */
				bNamed = (pNode->iType == HASHMAP_BLOB_NODE && nk > 0);
				zPair = (char *)SyMemBackendAlloc(&pVm->sAllocator,
					(sxu32)(bNamed ? nk+nv+2 : nv+1));
				if( zPair ){
					if( bNamed ){
						SyMemcpy(zk,zPair,(sxu32)nk); zPair[nk] = '=';
						SyMemcpy(zv,&zPair[nk+1],(sxu32)nv); zPair[nk+1+nv] = 0;
					}else{
						SyMemcpy(zv,zPair,(sxu32)nv); zPair[nv] = 0;
					}
					azEnv[nEnv++] = zPair;
				}
				PH7_MemObjRelease(&sKey); PH7_MemObjRelease(&sVal);
				pNode = pNode->pPrev;
			}
			azEnv[nEnv] = 0;
		}
	}
	/* --- Parse the descriptor spec, creating pipes as we go --- */
	/* php's walk, in order and with no limit on the count: an integer key, then
	 * a stream (its descriptor is dup()'d) or an array spec. The first entry it
	 * cannot set up ends the call, closing everything opened before it, with
	 * $pipes untouched. */
	pSpec = apArg[1];
	pSpecMap = (ph7_hashmap *)pSpec->x.pOther;
	if( pSpecMap->nEntry > 0 ){
		aDesc = (struct proc_desc *)SyMemBackendAlloc(&pVm->sAllocator,
			(sxu32)(sizeof(struct proc_desc) * pSpecMap->nEntry));
		apEnd = (io_private **)SyMemBackendAlloc(&pVm->sAllocator,
			(sxu32)(sizeof(io_private *) * pSpecMap->nEntry));
		if( aDesc == 0 || apEnd == 0 ){
			rcSpec = PROC_SPEC_REFUSED;
		}
	}
	pNode = PH7_HashmapFirst(pSpecMap);
	for( i = 0 ; rcSpec == SXRET_OK && i < (int)pSpecMap->nEntry && pNode ; ++i ){
		struct proc_desc *pD = &aDesc[nDesc];
		if( pNode->iType != HASHMAP_INT_NODE ){
			rcSpec = PH7_VmThrowException(pCtx,"ValueError",
				"proc_open(): Argument #2 ($descriptor_spec) must be an integer indexed array");
			break;
		}
		pD->child_fd = (int)pNode->xKey.iKey;
		pD->child_end = -1; pD->parent_end = -1; pD->zMode = 0;
		pEntry = (ph7_value *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(ph7_value));
		if( pEntry == 0 ){
			rcSpec = PROC_SPEC_REFUSED;
			break;
		}
		PH7_MemObjInit(pVm,pEntry);
		PH7_HashmapExtractNodeValue(pNode,pEntry,FALSE);
		if( ph7_value_is_resource(pEntry) ){
			io_private *pDev = (io_private *)ph7_value_to_resource(pEntry);
			/* iHead first: a resource that is not a stream may be smaller than
			 * the offset iMagic sits at */
			if( pDev == 0 || pDev->iHead != IO_PRIVATE_HEAD_MAGIC || pDev->iMagic != IO_PRIVATE_MAGIC ){
				rcSpec = PH7_VmThrowException(pCtx,"TypeError",
					"proc_open(): supplied resource is not a valid stream resource");
			}else{
				pD->child_end = ProcStreamDup(pCtx,pDev,nDesc);
				if( pD->child_end < 0 ){
					rcSpec = PROC_SPEC_REFUSED;
				}
			}
		}else if( ph7_value_is_array(pEntry) ){
			rcSpec = ProcSpecFromArray(pCtx,pEntry,aDesc,nDesc,pD->child_fd,&iPtyMaster,&iPtySlave);
		}else{
			rcSpec = PH7_VmThrowException(pCtx,"ValueError",
				"proc_open(): Argument #2 ($descriptor_spec) must only contain arrays and streams");
		}
		PH7_MemObjRelease(pEntry);
		SyMemBackendFree(&pVm->sAllocator,pEntry);
		if( rcSpec != SXRET_OK ){
			/* what this entry opened before it failed goes with the rest */
			if( pD->child_end >= 0 ){ close(pD->child_end); }
			if( pD->parent_end >= 0 ){ close(pD->parent_end); }
			break;
		}
		nDesc++;
		pNode = pNode->pPrev;
	}
	if( iPtyMaster >= 0 ){
		/* each pty entry holds its own dup of the two sides */
		close(iPtyMaster);
		close(iPtySlave);
	}
	if( rcSpec != SXRET_OK ){
		ProcDescClose(aDesc,nDesc);
		ProcFreeSetup(pVm,azArgv,nArgv,azEnv,nEnv,aDesc,apEnd);
		if( rcSpec == PROC_SPEC_REFUSED ){
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		return rcSpec == PROC_SPEC_THREW ? PH7_OK : rcSpec;
	}
	/* --- Fork the child --- */
	/* An argv array is exec'd directly, and php (posix_spawn) learns when that
	 * fails: the child writes its errno down a close-on-exec pipe, which a
	 * successful exec closes unread. */
	aExecErr[0] = aExecErr[1] = -1;
	if( azArgv && pipe(aExecErr) == 0 ){
		fcntl(aExecErr[0],F_SETFD,FD_CLOEXEC);
		fcntl(aExecErr[1],F_SETFD,FD_CLOEXEC);
	}
	pid = fork();
	if( pid < 0 ){
		if( aExecErr[0] >= 0 ){ close(aExecErr[0]); close(aExecErr[1]); }
		ProcDescClose(aDesc,nDesc);
		ProcFreeSetup(pVm,azArgv,nArgv,azEnv,nEnv,aDesc,apEnd);
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"fork() failed");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( pid == 0 ){
		/* Child: wire up descriptors then exec */
		if( aExecErr[0] >= 0 ){ close(aExecErr[0]); }
		/* php's close_parentends_of_pipes(), in its order: each entry drops the
		 * parent's end, then moves its own into place. A redirect already holds
		 * its own dup of the target, taken while the spec was parsed. */
		for( i = 0 ; i < nDesc ; ++i ){
			struct proc_desc *pD = &aDesc[i];
			if( pD->parent_end >= 0 ){
				close(pD->parent_end);
			}
			if( pD->child_end != pD->child_fd ){
				if( dup2(pD->child_end,pD->child_fd) < 0 ){
					_exit(127);
				}
				close(pD->child_end);
			}
		}
		if( zCwd && chdir(zCwd) != 0 ){
			int iErr = errno;
			if( aExecErr[1] >= 0 && write(aExecErr[1],&iErr,sizeof(iErr)) < 0 ){ /* nothing to do */ }
			_exit(127);
		}
		if( azEnv ){
			if( azArgv ){ execve(azArgv[0],azArgv,azEnv); }
			else{ char *av[4]; av[0]=(char*)"sh"; av[1]=(char*)"-c"; av[2]=(char*)zCmd; av[3]=0; execve("/bin/sh",av,azEnv); }
		}else{
			if( azArgv ){ execvp(azArgv[0],azArgv); }
			else{ execl("/bin/sh","sh","-c",zCmd,(char *)0); }
		}
		{
			/* exec failed: tell the parent why */
			int iErr = errno;
			if( aExecErr[1] >= 0 && write(aExecErr[1],&iErr,sizeof(iErr)) < 0 ){ /* nothing to do */ }
		}
		_exit(127);
	}
	if( aExecErr[1] >= 0 ){
		int iErr = 0;
		ssize_t nGot;
		close(aExecErr[1]);
		do{
			nGot = read(aExecErr[0],&iErr,sizeof(iErr));
		}while( nGot < 0 && errno == EINTR );
		close(aExecErr[0]);
		if( nGot == (ssize_t)sizeof(iErr) ){
			/* The program never ran: php's warning and false, with $pipes left
			 * as it was. Reap the child and give back everything opened for it. */
			int iStatus;
			while( waitpid(pid,&iStatus,0) < 0 && errno == EINTR ){}
			ProcDescClose(aDesc,nDesc);
			ProcFreeSetup(pVm,azArgv,nArgv,azEnv,nEnv,aDesc,apEnd);
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"posix_spawn() failed: %s",strerror(iErr));
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
	}
	/* Parent: close the child ends, wrap the parent ends into $pipes -- which
	 * php empties first, so a destructor its old value runs reads null */
	PH7_VmArrayInitArgByRef(pCtx,apArg[2]);
	pPipes = ph7_context_new_array(pCtx);
	for( i = 0 ; i < nDesc ; ++i ){
		struct proc_desc *pD = &aDesc[i];
		close(pD->child_end);
		if( pD->parent_end >= 0 ){
			io_private *pEnd;
			ph7_value *pRes;
			pEnd = ProcWrapFd(pVm,pD->parent_end,pD->zMode);
			pRes = ph7_context_new_scalar(pCtx);
			if( pEnd && pRes && pPipes ){
				ph7_value_resource(pRes,pEnd);
				ph7_array_add_intkey_elem(pPipes,pD->child_fd,pRes);
				apEnd[nEnd++] = pEnd;   /* the handle keeps its own list; see proc_private */
			}
			if( pRes ){ ph7_context_release_value(pCtx,pRes); }
		}
	}
	if( pPipes ){
		PH7_VmStoreArgByRef(pVm,apArg[2],pPipes);
	}
	/* Free the exec argv/env copies now that the child owns its own image; the
	 * list of parent ends becomes the handle's */
	{
		/* php keeps the command string, or an array's first element */
		const char *zKeep = azArgv ? azArgv[0] : zCmd;
		SyBlobInit(&sKeepCmd,&pVm->sAllocator);
		if( zKeep ){
			SyBlobAppend(&sKeepCmd,zKeep,(sxu32)SyStrlen(zKeep));
		}
	}
	ProcFreeSetup(pVm,azArgv,nArgv,azEnv,nEnv,aDesc,0);
	/* Build the process resource */
	pProc = (proc_private *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(proc_private));
	if( pProc == 0 ){
		SyBlobRelease(&sKeepCmd);
		if( apEnd ){ SyMemBackendFree(&pVm->sAllocator,apEnd); }
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	SyZero(pProc,sizeof(proc_private));
	/* a counted resource: its last value is php's destructor (PH7_ProcValueGone) */
	pProc->base.iHead = IO_PRIVATE_HEAD_MAGIC;
	pProc->base.pOwnerVm = pVm;
	pProc->base.iMagic = PROC_PRIVATE_MAGIC;
	pProc->pid = (int)pid;
	pProc->sCommand = sKeepCmd;
	for( i = 0 ; i < nEnd ; ++i ){
		apEnd[i]->bHeld = 1;   /* proc_close() reaches it through this pointer */
	}
	pProc->apPipe = apEnd;
	pProc->nPipe = nEnd;
	ph7_result_resource(pCtx,pProc);
	(void)rc;
	return PH7_OK;
}
/* The pipes go first -- closed as fclose() would, and let go of, so each one
 * no value names any more is freed. */
static void ProcReleasePipes(proc_private *pProc)
{
	int i;
	for( i = 0 ; i < pProc->nPipe ; ++i ){
		if( pProc->apPipe[i] ){
			ProcClosePipe(pProc->apPipe[i]);
			PH7_StreamUnhold(pProc->apPipe[i]);
			pProc->apPipe[i] = 0;
		}
	}
	pProc->nPipe = 0;
	if( pProc->apPipe ){
		SyMemBackendFree(&pProc->base.pOwnerVm->sAllocator,pProc->apPipe);
		pProc->apPipe = 0;
	}
}
/* php's waitpid_cached() */
static pid_t ProcWaitCached(proc_private *pProc,int *pStatus,int iOptions)
{
	pid_t r;
	if( pProc->bCached ){
		*pStatus = pProc->iCachedStatus;
		return (pid_t)pProc->pid;
	}
	r = waitpid((pid_t)pProc->pid,pStatus,iOptions);
	if( r > 0 && WIFEXITED(*pStatus) ){
		pProc->bCached = 1;
		pProc->iCachedStatus = *pStatus;
	}
	return r;
}
/* php's proc_open_rsrc_dtor wait: blocking for proc_close(), a poll for the
 * destructor; the answer is the exit code, the raw status of a child that did
 * not exit (a signal), or -1 when there is nothing to wait for. */
static int ProcReap(proc_private *pProc,int block)
{
	int status = 0;
	pid_t r;
	do{
		r = ProcWaitCached(pProc,&status,block ? 0 : WNOHANG);
	}while( r == -1 && errno == EINTR );
	if( r <= 0 ){
		return -1;
	}
	return WIFEXITED(status) ? WEXITSTATUS(status) : status;
}
/*
 * The three verbs all take a LIVE process resource, and php answers anything else --
 * a file handle, an already-closed process, a process resource closed by an earlier
 * proc_close() -- with one catchable sentence naming the function.
 */
static proc_private * ProcOfArg(ph7_context *pCtx,int nArg,ph7_value **apArg,sxi32 *pRc)
{
	proc_private *pProc;
	char zGiven[128];
	*pRc = PH7_OK;
	if( nArg < 1 || !ph7_value_is_resource(apArg[0]) ){
		/* Not a resource at all: php's ordinary argument sentence, naming the type. */
		*pRc = PH7_VmThrowException(pCtx,"TypeError",
			"%z(): Argument #1 ($process) must be of type resource, %s given",
			&pCtx->pFunc->sName,
			nArg < 1 ? "none" : VmValueGivenName(apArg[0],zGiven,sizeof(zGiven)));
		return 0;
	}
	pProc = (proc_private *)ph7_value_to_resource(apArg[0]);
	if( pProc && pProc->base.iMagic == PROC_PRIVATE_MAGIC ){
		return pProc;
	}
	/* A resource, but not a live process one -- a file handle, or a process
	 * handle an earlier proc_close() already closed. */
	*pRc = PH7_VmThrowException(pCtx,"TypeError",
		"%z(): supplied resource is not a valid process resource",
		&pCtx->pFunc->sName);
	return 0;
}
PH7_PRIVATE int PH7_builtin_proc_close(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	proc_private *pProc;
	sxi32 rcArg;
	pProc = ProcOfArg(pCtx,nArg,apArg,&rcArg);
	if( pProc == 0 ){
		return rcArg;
	}
	/* php's own order, and the reason it has one: the pipes go FIRST so a child
	 * blocked reading its stdin sees EOF and can exit, and only then do we wait
	 * for it. Waiting first is a deadlock with any such child. */
	ProcReleasePipes(pProc);
	ph7_result_int(pCtx,ProcReap(pProc,1/*block until it exits*/));
	SyBlobRelease(&pProc->sCommand);
	/* proc_close() IS the resource's destructor in php, so the handle is closed
	 * afterwards: is_resource() answers false and every verb refuses it. */
	pProc->base.iMagic = IO_PRIVATE_CLOSED_MAGIC;
	return PH7_OK;
}
PH7_PRIVATE int PH7_builtin_proc_terminate(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	proc_private *pProc;
	sxi32 rcArg;
	int sig = 15; /* SIGTERM */
	pProc = ProcOfArg(pCtx,nArg,apArg,&rcArg);
	if( pProc == 0 ){
		return rcArg;
	}
	if( nArg > 1 ){ sig = ph7_value_to_int(apArg[1]); }
	/* php sends it whatever it knows of the child, and answers kill()'s verdict */
	ph7_result_bool(pCtx,kill((pid_t)pProc->pid,sig) == 0);
	return PH7_OK;
}
PH7_PRIVATE int PH7_builtin_proc_get_status(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	proc_private *pProc;
	ph7_value *pArray, *pVal;
	sxi32 rcArg;
	pProc = ProcOfArg(pCtx,nArg,apArg,&rcArg);
	if( pProc == 0 ){
		return rcArg;
	}
	{
		int status = 0,running = 1,signaled = 0,stopped = 0;
		int exitcode = -1,termsig = 0,stopsig = 0;
		pid_t r = ProcWaitCached(pProc,&status,WNOHANG|WUNTRACED);
		if( r == (pid_t)pProc->pid ){
			if( WIFEXITED(status) ){
				running = 0;
				exitcode = WEXITSTATUS(status);
			}
			if( WIFSIGNALED(status) ){
				running = 0;
				signaled = 1;
				termsig = WTERMSIG(status);
			}
			if( WIFSTOPPED(status) ){
				stopped = 1;
				stopsig = WSTOPSIG(status);
			}
		}else if( r == -1 ){
			/* ECHILD: reaped already, by a wait whose status was not kept */
			running = 0;
		}
		pArray = ph7_context_new_array(pCtx);
		pVal = ph7_context_new_scalar(pCtx);
		if( pArray == 0 || pVal == 0 ){ ph7_result_bool(pCtx,0); return PH7_OK; }
		ph7_value_string(pVal,(const char *)SyBlobData(&pProc->sCommand),(int)SyBlobLength(&pProc->sCommand));
		ph7_array_add_strkey_elem(pArray,"command",pVal);
		ph7_value_int(pVal,pProc->pid);
		ph7_array_add_strkey_elem(pArray,"pid",pVal);
		ph7_value_bool(pVal,pProc->bCached);
		ph7_array_add_strkey_elem(pArray,"cached",pVal);
		ph7_value_bool(pVal,running);
		ph7_array_add_strkey_elem(pArray,"running",pVal);
		ph7_value_bool(pVal,signaled);
		ph7_array_add_strkey_elem(pArray,"signaled",pVal);
		ph7_value_bool(pVal,stopped);
		ph7_array_add_strkey_elem(pArray,"stopped",pVal);
		ph7_value_int(pVal,exitcode);
		ph7_array_add_strkey_elem(pArray,"exitcode",pVal);
		ph7_value_int(pVal,termsig);
		ph7_array_add_strkey_elem(pArray,"termsig",pVal);
		ph7_value_int(pVal,stopsig);
		ph7_array_add_strkey_elem(pArray,"stopsig",pVal);
	}
	ph7_context_release_value(pCtx,pVal);
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/* See ph7int.h. php's proc_open_rsrc_dtor: the pipes first, so a child blocked
 * on its stdin can exit, then a reap that does NOT wait (only proc_close()
 * waits); a child still running is left to exit on its own. */
PH7_PRIVATE void PH7_ProcValueGone(void *pHandle)
{
	proc_private *pProc = (proc_private *)pHandle;
	ProcReleasePipes(pProc);
	(void)ProcReap(pProc,0);
	SyBlobRelease(&pProc->sCommand);
	pProc->base.iMagic = IO_PRIVATE_CLOSED_MAGIC;
	PH7_StreamUnhold(&pProc->base);
}
#else /* !__UNIXES__ */
PH7_PRIVATE void PH7_ProcValueGone(void *pHandle)
{
	SXUNUSED(pHandle);   /* no process handle is ever made here */
}
PH7_PRIVATE int PH7_builtin_proc_open(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"proc_open() is not available on this platform");
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}
PH7_PRIVATE int PH7_builtin_proc_close(ph7_context *pCtx,int nArg,ph7_value **apArg)
{ SXUNUSED(nArg); SXUNUSED(apArg); ph7_result_int(pCtx,-1); return PH7_OK; }
PH7_PRIVATE int PH7_builtin_proc_terminate(ph7_context *pCtx,int nArg,ph7_value **apArg)
{ SXUNUSED(nArg); SXUNUSED(apArg); ph7_result_bool(pCtx,0); return PH7_OK; }
PH7_PRIVATE int PH7_builtin_proc_get_status(ph7_context *pCtx,int nArg,ph7_value **apArg)
{ SXUNUSED(nArg); SXUNUSED(apArg); ph7_result_bool(pCtx,0); return PH7_OK; }
#endif /* __UNIXES__ */
/* Export the php:// stream */
PH7_PRIVATE const ph7_io_stream sPHP_Stream = {
	"php",
	PH7_IO_STREAM_VERSION,
	PHPStreamData_Open,  /* xOpen */
	0,   /* xOpenDir */
	PHPStreamData_Close, /* xClose */
	0,  /* xCloseDir */
	PHPStreamData_Read,  /* xRead */
	0,  /* xReadDir */
	PHPStreamData_Write, /* xWrite */
	PHPStreamData_Seek,  /* xSeek (php://memory & php://temp) */
	0,  /* xLock */
	0,  /* xRewindDir */
	PHPStreamData_Tell,  /* xTell */
	PHPStreamData_Trunc, /* xTrunc */
	PHPStreamData_Sync,  /* xSync */
	PHPStreamData_Stat   /* xStat */
};
#endif /* PH7_DISABLE_DISK_IO */
/*
 * Return TRUE if we are dealing with the php:// stream.
 * FALSE otherwise.
 */
/*
 * The handle a php://filter proxy WRAPS, or 0 for any other php:// stream. The
 * proxy is not a stream of its own — the position, the descriptor, the stat and
 * the lock all belong to the stream underneath — so everything that asks the
 * device such a question has to go through here first.
 */
PH7_PRIVATE io_private * PH7_PhpStreamInner(void *pHandle)
{
#ifndef PH7_DISABLE_DISK_IO
	ph7_stream_data *pData = (ph7_stream_data *)pHandle;
	if( pData && pData->iType == PH7_IO_STREAM_FILTER ){
		return pData->pInner;
	}
#else
	SXUNUSED(pHandle);
#endif
	return 0;
}
PH7_PRIVATE int is_php_stream(const ph7_io_stream *pStream)
{
#ifndef PH7_DISABLE_DISK_IO
	return pStream == &sPHP_Stream;
#else
	SXUNUSED(pStream); /* cc warning */
	return 0;
#endif /* PH7_DISABLE_DISK_IO */
}
/*
 * Is this a handle php's plain-files device would own -- a file, a pipe, a
 * standard stream? php sets the blocking mode on those with O_NONBLOCK, which
 * Windows does not have, so there stream_set_blocking() answers FALSE for them.
 */
PH7_PRIVATE int PH7_StreamIsPlainDevice(io_private *pDev)
{
#ifndef PH7_DISABLE_DISK_IO
	if( pDev == 0 || pDev->pHandle == 0 || pDev->pStream == 0 || pDev->bDir ){
		return 0;
	}
#ifdef __WINNT__
	if( pDev->pStream == &sWinFileStream ){
		return 1;
	}
#elif defined(__UNIXES__)
	if( pDev->pStream == &sUnixFileStream ){
		return 1;
	}
#endif
	if( pDev->pStream == &sPipe_Stream ){
		return 1;
	}
	if( is_php_stream(pDev->pStream) ){
		ph7_stream_data *pData = (ph7_stream_data *)pDev->pHandle;
		return pData->iType == PH7_IO_STREAM_STDIN || pData->iType == PH7_IO_STREAM_STDOUT
		 || pData->iType == PH7_IO_STREAM_STDERR;
	}
	return 0;
#else
	SXUNUSED(pDev); /* cc warning */
	return 0;
#endif
}
/*
 * The POSIX descriptor behind an open handle, or -1 when there is none.
 * php applies blocking mode and timeouts AT the descriptor, so a stream that
 * has no fd — a memory buffer, a data:// payload, a userland wrapper, and
 * every file on Windows, where the device carries a HANDLE — is exactly the
 * set php answers "unsupported" for.
 */
PH7_PRIVATE int PH7_StreamPosixFd(io_private *pDev)
{
#if !defined(__WINNT__) && !defined(PH7_DISABLE_DISK_IO)
	/* A php://filter handle has no descriptor of its own; the stream it wraps
	 * does, and that is the one blocking mode and locking apply to. */
	pDev = PH7_StreamUnwrap(pDev);
	if( pDev == 0 || pDev->bDir ){
		/* A DIRECTORY handle rides the same ops table as a file and stores a
		 * DIR* where a file stores its descriptor, so reading one as the other
		 * hands fcntl()/lseek() a truncated heap pointer — an arbitrary fd
		 * number belonging to something else in this process. */
		return -1;
	}
	return PH7_StreamPosixFdOf(pDev->pStream,pDev->pHandle);
#else
	SXUNUSED(pDev); /* cc warning */
	return -1;
#endif
}
/* The same, from a device and the raw handle it opened (a FILE handle: a
 * directory's is never passed here). */
PH7_PRIVATE int PH7_StreamPosixFdOf(const ph7_io_stream *pStream,void *pHandle)
{
#if !defined(__WINNT__) && !defined(PH7_DISABLE_DISK_IO)
	if( pHandle == 0 || pStream == 0 ){
		return -1;
	}
	if( pStream == &sUnixFileStream ){
		return SX_PTR_TO_INT(pHandle);
	}
	if( pStream == &sPipe_Stream ){
		pipe_private *pPipe = (pipe_private *)pHandle;
		return pPipe->pFile ? fileno(pPipe->pFile) : -1;
	}
	if( is_php_stream(pStream) ){
		ph7_stream_data *pData = (ph7_stream_data *)pHandle;
		if( pData->iType == PH7_IO_STREAM_STDIN || pData->iType == PH7_IO_STREAM_STDOUT
		 || pData->iType == PH7_IO_STREAM_STDERR ){
			return SX_PTR_TO_INT(pData->x.pHandle);
		}
	}
	return -1;
#else
	SXUNUSED(pStream); SXUNUSED(pHandle); /* cc warning */
	return -1;
#endif
}
/*
 * Lock at the DESCRIPTOR, as php does for a stream whose device has no lock
 * operation of its own (php://stdout, a pipe): flock() on the fd, in the
 * xLock() value space (ph7.h). PH7_OK, SXERR_BUSY for a non-blocking request
 * another holder refused, -1 otherwise -- and always -1 where there are no
 * POSIX descriptors.
 */
PH7_PRIVATE int PH7_StreamFdLock(int fd,int lock_type)
{
#if !defined(__WINNT__) && !defined(PH7_DISABLE_DISK_IO)
	int op;
	if( fd < 0 ){
		return -1;
	}
	if( lock_type < 0 ){
		op = LOCK_UN;
	}else{
		op = (lock_type == PH7_IO_LOCK_EX || lock_type == PH7_IO_LOCK_EX_NB) ? LOCK_EX : LOCK_SH;
		if( lock_type == PH7_IO_LOCK_SH_NB || lock_type == PH7_IO_LOCK_EX_NB ){
			op |= LOCK_NB;
		}
	}
	if( flock(fd,op) == 0 ){
		return PH7_OK;
	}
	return errno == EWOULDBLOCK ? SXERR_BUSY : -1;
#else
	SXUNUSED(fd); SXUNUSED(lock_type); /* cc warning */
	return -1;
#endif
}
/*
 * Can this handle report a POSITION? php's `seekable` is a fact about what the
 * handle sits on, not about what the device could do — php://stdout is seekable
 * into a file and not down a pipe — and the descriptor is the only thing that
 * knows. Answers 1 (yes), 0 (no) or -1 (nothing here can tell; the caller falls
 * back on the device's own xTell).
 */
PH7_PRIVATE int PH7_StreamHandleCanSeek(io_private *pDev)
{
#ifndef PH7_DISABLE_DISK_IO
#ifdef __WINNT__
	/* The file devices carry a HANDLE rather than a descriptor here, and only
	 * the php:// standard streams hold one this can ask. */
	if( pDev && pDev->pHandle && is_php_stream(pDev->pStream) ){
		ph7_stream_data *pData = (ph7_stream_data *)pDev->pHandle;
		if( pData->iType == PH7_IO_STREAM_STDIN || pData->iType == PH7_IO_STREAM_STDOUT
		 || pData->iType == PH7_IO_STREAM_STDERR ){
			LARGE_INTEGER zero,pos;
			zero.QuadPart = 0;
			return SetFilePointerEx((HANDLE)pData->x.pHandle,zero,&pos,FILE_CURRENT) ? 1 : 0;
		}
	}
	return -1;
#else
	int fd = PH7_StreamPosixFd(pDev);
	if( fd < 0 ){
		return -1;
	}
	return lseek(fd,0,SEEK_CUR) == (off_t)-1 ? 0 : 1;
#endif
#else
	SXUNUSED(pDev); /* cc warning */
	return -1;
#endif /* PH7_DISABLE_DISK_IO */
}
/*
 * Which php:// sub-stream a handle opened. stream_get_meta_data() has to tell
 * MEMORY, TEMP and STDIO apart and only the device's own private state knows;
 * everything else answers 0.
 */
PH7_PRIVATE int PH7_PhpStreamKind(void *pHandle)
{
#ifndef PH7_DISABLE_DISK_IO
	ph7_stream_data *pData = (ph7_stream_data *)pHandle;
	return pData ? pData->iType : 0;
#else
	SXUNUSED(pHandle); /* cc warning */
	return 0;
#endif /* PH7_DISABLE_DISK_IO */
}
/*
 * Has a php://temp (or data:) handle handed out its LAST byte? php's temp stream
 * sits over a memory one and copies that one's eof after every read -- and it
 * reads the inner stream GREEDILY, so a read that asked for more than was left
 * goes back for the rest and meets the end there. A temp handle so answers
 * feof() true one read before a bare php://memory does, and `foreach` over an
 * SplTempFileObject stops one row earlier; a read that took EXACTLY what was
 * left raises nothing, so the caller asks only after a SHORT read. Answers 0
 * for every other device, php://memory included.
 */
PH7_PRIVATE int PH7_PhpStreamTempDrained(void *pHandle)
{
#ifndef PH7_DISABLE_DISK_IO
	ph7_stream_data *pData = (ph7_stream_data *)pHandle;
	return pData && pData->bTemp && pData->iType == PH7_IO_STREAM_MEMORY
		&& pData->nCur >= SyBlobLength(&pData->sMem);
#else
	SXUNUSED(pHandle); /* cc warning */
	return 0;
#endif /* PH7_DISABLE_DISK_IO */
}
/*
 * Return TRUE if we are dealing with the data:// stream.
 */
PH7_PRIVATE int is_data_stream(const ph7_io_stream *pStream)
{
#ifndef PH7_DISABLE_DISK_IO
	return pStream == &sDATA_Stream;
#else
	SXUNUSED(pStream); /* cc warning */
	return 0;
#endif /* PH7_DISABLE_DISK_IO */
}
/*
 * bool stream_isatty(resource $stream)
 *  TRUE when the stream is an interactive terminal. PHL answers this for the
 *  php:// standard streams (STDIN/STDOUT/STDERR carry their fd) via the
 *  platform isatty()/GetFileType(); file and memory streams are never a
 *  terminal, so they answer FALSE (php-exact for those).
 */
PH7_PRIVATE int PH7_builtin_stream_isatty(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int bTty = 0,rc;
	io_private *pDev;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's screen runs FIRST here too: a closed handle is a TypeError, not the
	 * `false` a stream that simply is not a terminal answers. */
	pDev = PH7_StreamHandleArg(pCtx,apArg[0],1,"stream",&rc);
	if( pDev == 0 ){
		return rc;
	}
	SXUNUSED(pDev); /* a build with no disk IO compiles the block below away */
#ifndef PH7_DISABLE_DISK_IO
	{
		if( is_php_stream(pDev->pStream) ){
			ph7_stream_data *pData = (ph7_stream_data *)pDev->pHandle;
			if( pData && (pData->iType == PH7_IO_STREAM_STDIN
				|| pData->iType == PH7_IO_STREAM_STDOUT
				|| pData->iType == PH7_IO_STREAM_STDERR) ){
#ifdef __WINNT__
				bTty = (GetFileType((HANDLE)pData->x.pHandle) == FILE_TYPE_CHAR) ? 1 : 0;
#else
				bTty = isatty(SX_PTR_TO_INT(pData->x.pHandle)) ? 1 : 0;
#endif
			}
		}
	}
#endif /* PH7_DISABLE_DISK_IO */
	ph7_result_bool(pCtx,bTty);
	return PH7_OK;
}

#endif /* PH7_DISABLE_BUILTIN_FUNC */
/*
 * Export the STDIN handle.
 */
PH7_PRIVATE void * PH7_ExportStdin(ph7_vm *pVm)
{
#ifndef PH7_DISABLE_DISK_IO
	if( pVm->pStdin == 0  ){
		io_private *pIn;
		/* Allocate an IO private instance */
		pIn = (io_private *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(io_private));
		if( pIn == 0 ){
			return 0;
		}
		InitIOPrivate(pVm,&sPHP_Stream,pIn);
		SetIOPrivateOpenedAs(pIn,"php://stdin",(int)sizeof("php://stdin")-1,"rb",2);
		/* Initialize the handle */
		pIn->pHandle = PHPStreamDataInit(pVm,PH7_IO_STREAM_STDIN);
		/* Install the STDIN stream */
		pVm->pStdin = pIn;
		/* The VM itself holds one: a script that does `$x = STDOUT; $x = null;`
		 * must not close the process's own output -- php's standard handles
		 * outlive every value that names them. */
		PH7_StreamValueRef(pIn);
		PH7_VmResourceIdStdio(pVm,pIn,1);
		return pIn;
	}else{
		/* NULL or STDIN */
		return pVm->pStdin;
	}
#else
	SXUNUSED(pVm); /* cc warning */
	return 0;
#endif
}
/*
 * Export the STDOUT handle.
 */
PH7_PRIVATE void * PH7_ExportStdout(ph7_vm *pVm)
{
#ifndef PH7_DISABLE_DISK_IO
	if( pVm->pStdout == 0  ){
		io_private *pOut;
		/* Allocate an IO private instance */
		pOut = (io_private *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(io_private));
		if( pOut == 0 ){
			return 0;
		}
		InitIOPrivate(pVm,&sPHP_Stream,pOut);
		SetIOPrivateOpenedAs(pOut,"php://stdout",(int)sizeof("php://stdout")-1,"wb",2);
		/* Initialize the handle */
		pOut->pHandle = PHPStreamDataInit(pVm,PH7_IO_STREAM_STDOUT);
		/* Install the STDOUT stream */
		pVm->pStdout = pOut;
		/* The VM itself holds one: a script that does `$x = STDOUT; $x = null;`
		 * must not close the process's own output -- php's standard handles
		 * outlive every value that names them. */
		PH7_StreamValueRef(pOut);
		PH7_VmResourceIdStdio(pVm,pOut,2);
		return pOut;
	}else{
		/* NULL or STDOUT */
		return pVm->pStdout;
	}
#else
	SXUNUSED(pVm); /* cc warning */
	return 0;
#endif
}
/*
 * Export the STDERR handle.
 */
PH7_PRIVATE void * PH7_ExportStderr(ph7_vm *pVm)
{
#ifndef PH7_DISABLE_DISK_IO
	if( pVm->pStderr == 0  ){
		io_private *pErr;
		/* Allocate an IO private instance */
		pErr = (io_private *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(io_private));
		if( pErr == 0 ){
			return 0;
		}
		InitIOPrivate(pVm,&sPHP_Stream,pErr);
		SetIOPrivateOpenedAs(pErr,"php://stderr",(int)sizeof("php://stderr")-1,"wb",2);
		/* Initialize the handle */
		pErr->pHandle = PHPStreamDataInit(pVm,PH7_IO_STREAM_STDERR);
		/* Install the STDERR stream */
		pVm->pStderr = pErr;
		/* The VM itself holds one: a script that does `$x = STDOUT; $x = null;`
		 * must not close the process's own output -- php's standard handles
		 * outlive every value that names them. */
		PH7_StreamValueRef(pErr);
		PH7_VmResourceIdStdio(pVm,pErr,3);
		return pErr;
	}else{
		/* NULL or STDERR */
		return pVm->pStderr;
	}
#else
	SXUNUSED(pVm); /* cc warning */
	return 0;
#endif
}
/*
 * How many resource numbers php's open of this device takes. A php://temp
 * stream and a data: stream are php's temp-stream wrapper, which opens its own
 * memory stream right after itself: two, the inner one never handed out. A
 * php://filter takes NONE of its own -- php's filter wrapper opens the named
 * resource and hands that very stream back with the filters appended, so the
 * number is the inner open's. Every other device takes one.
 */
PH7_PRIVATE int PH7_StreamOpenIds(const ph7_io_stream *pStream,void *pHandle)
{
#ifndef PH7_DISABLE_DISK_IO
	if( pStream == &sDATA_Stream ){
		return 2;
	}
	if( pStream == &sPHP_Stream && pHandle ){
		const ph7_stream_data *pData = (const ph7_stream_data *)pHandle;
		if( pData->iType == PH7_IO_STREAM_FILTER ){
			return 0;
		}
		if( pData->iType == PH7_IO_STREAM_MEMORY && pData->bTemp ){
			return 2;
		}
	}
#else
	SXUNUSED(pStream); /* cc warning */
	SXUNUSED(pHandle);
#endif
	return 1;
}
