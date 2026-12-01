/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
#include <stdio.h>
#include <errno.h>
#include <string.h>

#ifdef __UNIXES__
#include <unistd.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <signal.h>
#endif
#if defined(PH7_ENABLE_NET) && defined(PH7_ENABLE_OPENSSL)
/* The ssl:// and tls:// transports are libssl DIRECTLY rather than a wrapper
 * over ext/openssl's surface: SSL_set_fd() adopts a socket this file already
 * connected, and php's own `ssl` context options are OpenSSL's vocabulary
 * spelled in php's words, so most of them are one library call each. This is
 * the same libssl ext/openssl links -- and, on Windows, still NOT the TLS
 * ext/curl uses, which is Schannel through vcpkg. */
#include <openssl/ssl.h>
#include <openssl/err.h>
#include <openssl/x509v3.h>
/* ext/openssl's private header, for the ONE thing this file borrows from it:
 * php's `capture_peer_cert` hands a script an OpenSSLCertificate, and that is
 * the extension's handle class rather than anything the transport owns. */
#include "openssl_int.h"
#endif
#ifndef PH7_DISABLE_DISK_IO
/*
 * Section:
 *    IO stream implementation.
 * Status:
 *    Stable.
 */
/* Forward declaration */
static void ResetIOPrivate(io_private *pDev);
/*
 * How many bytes sit AHEAD of where the script is: the line readers' read-ahead
 * plus whatever the read filter chain has already produced and nobody has taken
 * yet. Both are past the position a script observes, so ftell(), a SEEK_CUR
 * seek and stream_get_meta_data()'s `unread_bytes` all have to discount them.
 */
static void ResetIOPrivate(io_private *pDev);
static sxu32 StreamAheadBytes(io_private *pDev);
static void StreamSeedPosition(io_private *pDev);
static void StreamSeekLanded(io_private *pDev,ph7_int64 iOfft,int whence);
static void StreamSeekRefused(io_private *pDev);
static int IoPrivateIsUwrap(const ph7_io_stream *pStream);
static int UwrapIsSlotDevice(const ph7_io_stream *pStream);
static int IoPrivateReadBuffered(io_private *pDev);
static void IoPrivateUwrapLowerEof(io_private *pDev);
static int IoPrivateUwrapNoSeek(io_private *pDev);
static int UwrapStreamStat(const ph7_io_stream *pStream,void *pHandle,ph7_int64 *aVal);
static void UwrapLatchEof(io_private *pDev);
static int UwrapLockOp(void *pHandle,int iOp);
static sxi32 UwrapConstruct(ph7_vm *pVm,ph7_class_instance *pObj);
static sxi32 UwrapSetContext(ph7_vm *pVm,ph7_class_instance *pObj,void *pStreamCtx);
/*
 * Ask the device where this handle STARTS, once. php does it with a single
 * lseek() as the stream is created and never asks again: from then on its own
 * counter is the position, moved by what was read, written or seeked. A
 * descriptor that cannot answer seeds the counter at -1, which is why php's
 * ftell() on a fresh proc_open() pipe is false and becomes a (short) number
 * once bytes have gone past it.
 */
static void StreamSeedPosition(io_private *pDev)
{
	if( pDev->bPosSeeded ){
		return;
	}
	pDev->bPosSeeded = 1;
	if( pDev->pStream && pDev->pStream->xTell && !pDev->bDir ){
		pDev->iPos = pDev->pStream->xTell(pDev->pHandle);
	}
}
/*
 * Where a successful seek LANDED. php's device op hands the resulting absolute
 * offset back to the stream layer, which stores it as the new position; the op
 * here answers a status code instead, so an absolute seek is its own answer and
 * anything else is read back off the device. A device with nothing to read back
 * keeps the counter it had rather than inventing one.
 */
static void StreamSeekLanded(io_private *pDev,ph7_int64 iOfft,int whence)
{
	pDev->bPosSeeded = 1;
	if( whence == 0 /* SEEK_SET */ && !IoPrivateIsUwrap(pDev->pStream) ){
		/* (a userland wrapper says where it landed: UwrapSeek) */
		pDev->iPos = iOfft;
	}else if( pDev->pStream && pDev->pStream->xTell ){
		pDev->iPos = pDev->pStream->xTell(pDev->pHandle);
	}
}
/*
 * A seek the device REFUSED. php hands the device the same slot it writes a
 * successful position into, so a device is free to declare, on failure, that it
 * no longer knows where it is: PDO's blob handle does exactly that when asked
 * for an offset past its own end, and ftell() then answers false until a seek
 * succeeds again. A device that keeps its position -- a plain descriptor, whose
 * lseek() leaves it alone when it fails -- leaves the counter alone too.
 */
static void StreamSeekRefused(io_private *pDev)
{
	pDev->bPosSeeded = 1;
	if( pDev->pStream && pDev->pStream->xTell
	 && pDev->pStream->xTell(pDev->pHandle) < 0 ){
		pDev->iPos = -1;
	}
}
/*
 * A write lands where the SCRIPT is, not where the device is. Everything the
 * readers pulled ahead — the line buffer and the filter chain's output alike —
 * sits between the two, so it is stepped over and dropped before the write.
 * php does the same by seeking to the logical position it tracks.
 */
static void StreamSeekBackForWrite(io_private *pDev)
{
	sxu32 nAhead = StreamAheadBytes(pDev);
	if( nAhead > 0 && IoPrivateReadBuffered(pDev) ){
		/* A userland wrapper is told the logical position itself, as an
		 * ABSOLUTE seek: a relative one would be the wrapper's to interpret,
		 * and a step back over bytes it never knew were held back. One that
		 * cannot seek keeps its buffer, and the write lands where it is. */
		ph7_int64 iHere = PH7_StreamLogicalTell(pDev);
		if( IoPrivateUwrapNoSeek(pDev) ){
			return;
		}
		ResetIOPrivate(pDev);
		if( pDev->pStream->xSeek(pDev->pHandle,iHere,0/*SEEK_SET*/) == PH7_OK ){
			StreamSeekLanded(pDev,iHere,0/*SEEK_SET*/);
		}else{
			pDev->bPosSeeded = 1;
			pDev->iPos = iHere;
		}
		return;
	}
	if( nAhead > 0 && pDev->pStream && pDev->pStream->xSeek ){
		pDev->pStream->xSeek(pDev->pHandle,-(ph7_int64)nAhead,1/*SEEK_CUR*/);
		ResetIOPrivate(pDev);
		/* The counter counted those bytes as consumed; stepping back over them
		 * un-counts them, and the position the script sees does not move. */
		StreamSeedPosition(pDev);
		pDev->iPos -= (ph7_int64)nAhead;
	}
}
/*
 * php's _php_stream_cast() prologue, for a cast that hands the DESCRIPTOR to
 * someone else (proc_open()): a stream that can seek is moved to the position
 * the script sees and its read buffer is forgotten, so whoever reads the
 * descriptor starts where the script would; one that cannot keeps its buffer,
 * and what that holds is answered -- bytes the other reader will never see.
 */
PH7_PRIVATE ph7_int64 PH7_StreamCastSync(io_private *pDev)
{
	sxu32 nAhead;
	if( pDev == 0 ){
		return 0;
	}
	nAhead = StreamAheadBytes(pDev);
	if( nAhead == 0 ){
		return 0;
	}
	if( pDev->pStream && pDev->pStream->xSeek && !IoPrivateIsUwrap(pDev->pStream) ){
		ph7_int64 iHere = PH7_StreamLogicalTell(pDev);
		if( iHere >= 0 && pDev->pStream->xSeek(pDev->pHandle,iHere,0/*SEEK_SET*/) == PH7_OK ){
			ResetIOPrivate(pDev);
			StreamSeekLanded(pDev,iHere,0/*SEEK_SET*/);
			return 0;
		}
	}
	return (ph7_int64)nAhead;
}
PH7_PRIVATE ph7_int64 PH7_StreamLogicalTell(io_private *pDev)
{
	ph7_int64 iOfft;
	if( pDev == 0 ){
		return -1;
	}
	if( pDev->pReadFilters ){
		/* A read filter breaks the tie between the device's offset and the
		 * script's: four base64 characters come out of three bytes, so the two
		 * numbers are not even the same magnitude. php counts what it
		 * DELIVERED, and so does this — less whatever a line reader is still
		 * holding on the script's behalf. */
		iOfft = pDev->iFiltPos;
		if( SyBlobLength(&pDev->sBuffer) > pDev->nOfft ){
			iOfft -= (ph7_int64)(SyBlobLength(&pDev->sBuffer) - pDev->nOfft);
		}
		return iOfft;
	}
	if( pDev->bDir ){
		/* A directory handle's position is php's own record counter and
		 * nothing the device knows about. */
		return pDev->iPos;
	}
	/* php's stream layer tracks a position for EVERY stream and asks the device
	 * only when it seeks, so this counter -- not the descriptor -- is the
	 * answer. On an APPEND handle the descriptor is at the end of the file
	 * after every write and the counter is at the bytes written, which is the
	 * number php reports; on a pipe or a socket the descriptor cannot be asked
	 * at all and the counter still says how far the stream has got. */
	StreamSeedPosition(pDev);
	iOfft = pDev->iPos;
	if( iOfft < 0 ){
		return iOfft;
	}
	return iOfft - (ph7_int64)StreamAheadBytes(pDev);
}
/*
 * Seek the stream a php://filter proxy wraps. Same model as fseek() on a
 * filtered handle: a relative move is resolved against the position the SCRIPT
 * sees, because the device's own offset is not comparable to it.
 */
PH7_PRIVATE int PH7_StreamSeekWrapped(io_private *pDev,ph7_int64 iOfft,int whence)
{
	int rc;
	if( pDev == 0 || pDev->pStream == 0 || pDev->pStream->xSeek == 0 ){
		return -1;
	}
	if( pDev->pReadFilters && whence != 2 /* SEEK_END */ ){
		if( whence == 1 /* SEEK_CUR */ ){
			iOfft += PH7_StreamLogicalTell(pDev);
		}
		whence = 0; /* SEEK_SET */
	}
	rc = pDev->pStream->xSeek(pDev->pHandle,iOfft,whence);
	if( rc == PH7_OK ){
		StreamSeekLanded(pDev,iOfft,whence);
		SyBlobReset(&pDev->sBuffer);
		pDev->nOfft = 0;
		pDev->nRdWritePos = 0;
		SyBlobReset(&pDev->sFilt);
		pDev->nFiltOfft = 0;
		pDev->bFiltDone = 0;
		pDev->bEof = 0;
		PH7_StreamFilterRewound(pDev);
		pDev->iFiltPos = whence == 0 ? iOfft
			: (pDev->pStream->xTell ? pDev->pStream->xTell(pDev->pHandle) : 0);
	}
	return rc;
}
PH7_PRIVATE io_private * PH7_StreamUnwrap(io_private *pDev)
{
	if( pDev && pDev->pStream && is_php_stream(pDev->pStream) ){
		io_private *pInner = PH7_PhpStreamInner(pDev->pHandle);
		if( pInner ){
			return pInner;
		}
	}
	return pDev;
}
/*
 * Can this handle take bytes at all? php answers `Stream is not writable` -- an
 * E_NOTICE naming the caller -- for a stream whose ops carry no writer: a
 * directory handle, data://, glob://. That is a different event from a write
 * that WAS attempted and failed (`Write of N bytes failed with errno=9`), which
 * a read-only descriptor produces and which the device path already reports.
 */
static int StreamRefuseUnwritable(ph7_context *pCtx,io_private *pDev)
{
	if( pDev && !pDev->bDir && pDev->pStream && pDev->pStream->xWrite ){
		return 0;
	}
	ph7_context_throw_error(pCtx,PH7_CTX_NOTICE,"Stream is not writable");
	return 1;
}
/*
 * php's stdio device announces a failed WRITE itself -- an E_NOTICE naming the
 * caller, the count and the errno -- and only that device does: a write
 * php://input or php://output refuses is silent, which is why the two
 * whole-file writers cannot simply report every failure they see. They hold a
 * bare handle rather than an io_private, so they ask by DEVICE.
 */
static void StreamReportRawWriteFailure(ph7_context *pCtx,const ph7_io_stream *pStream,int nLen,int iErr)
{
	if( pStream == 0 || pStream != pCtx->pVm->pDefStream ){
		return;
	}
	ph7_context_throw_error_format(pCtx,PH7_CTX_NOTICE,
		"Write of %d bytes failed with errno=%d %s",nLen,iErr,VfsStrerror(iErr));
}
/*
 * ...and can it give any? php's readers answer a silent FALSE on a handle whose
 * ops carry no reader, with no diagnostic of any kind. A DIRECTORY handle is
 * one of those: its pHandle is a DIR*, so a byte op that reached the file
 * device would hand an opendir() pointer to read()/lseek()/ftruncate() as if it
 * were a descriptor number.
 */
static int StreamHasReader(io_private *pDev)
{
	return pDev && !pDev->bDir && pDev->pStream && pDev->pStream->xRead;
}
static sxu32 StreamAheadBytes(io_private *pDev)
{
	sxu32 n = 0;
	if( SyBlobLength(&pDev->sBuffer) > pDev->nOfft ){
		n += SyBlobLength(&pDev->sBuffer) - pDev->nOfft;
	}
	if( SyBlobLength(&pDev->sFilt) > pDev->nFiltOfft ){
		n += SyBlobLength(&pDev->sFilt) - pDev->nFiltOfft;
	}
	return n;
}
#ifdef PH7_ENABLE_NET
/* The socket handle, declared here because stream_get_meta_data()'s labels ask
 * whether a socket has a transport under it. */
typedef struct sock_private sock_private;
struct sock_private
{
	ph7_vm *pVm;
	ph7_socket sock;
	int bEof;
	int iLastErr; /* the OS code a failed send left, for php's own notice */
	int bGeneric; /* a socketpair: no transport, and php labels it apart */
	int bDgram;   /* udp://: a DATAGRAM socket, which php names apart again */
	const char *zLabel; /* an explicit `stream_type`, or 0 to derive it from the two
	                     * flags above. socket_export_stream() states one: php picks
	                     * the ops from the DOMAIN as well as the type there, so an
	                     * AF_UNIX datagram socket reports `udg_socket`, a label no
	                     * URI this device stack opens can produce. Static storage. */
#if defined(PH7_ENABLE_OPENSSL)
	/* TLS, once a handshake has settled. A socket carries these from the moment
	 * crypto is enabled -- by an ssl:// address, which negotiates during the
	 * connect, or by stream_socket_enable_crypto() on a plain one -- and every
	 * byte op below goes through libssl instead of the OS socket while they are
	 * set. Held as void* so the struct compiles in a build without OpenSSL. */
	void *pSsl;    /* SSL * */
	void *pSslCtx; /* SSL_CTX *, one per stream: php builds a fresh context per
	                * handle because every option below is per-connection. */
	int bSslSeen;  /* A session was set up on this handle at some point. php frees
	                * nothing until the handle closes, so the SSL object outlives
	                * the shutdown -- which is what makes every LATER
	                * stream_socket_enable_crypto() on the same handle a refusal,
	                * whether or not a session is live right now. */
	int iCryptoAccept; /* A LISTENING socket opened through a crypto transport
	                    * carries the method its address named, because the
	                    * handshake belongs to each connection it accepts and
	                    * not to the listener -- which is why php's tls://
	                    * server binds even with a `local_cert` that does not
	                    * exist, and refuses the first accept instead. Zero on
	                    * a plain listener and on every connected socket. */
#endif
};
#endif
/*
 * The dir trio's argument, which php declares `?resource $dir_handle = null`
 * and which therefore has a THIRD case the byte-stream doors do not: given
 * nothing (or null), php raises `Passing null is deprecated, instead the last
 * opened directory stream should be provided` and falls back to whatever
 * opendir() handed out last -- and, when there is none or it was closed,
 * refuses with a TypeError that names neither the function nor the argument.
 */
static io_private * StreamDirArg(ph7_context *pCtx,int nArg,ph7_value **apArg,int *pRc)
{
	io_private *pDev;
	*pRc = PH7_OK;
	if( nArg < 1 || ph7_value_is_null(apArg[0]) ){
		VmErrorFormat(pCtx->pVm,8192 /* E_DEPRECATED */,
			"%s(): Passing null is deprecated, instead the last opened "
			"directory stream should be provided",ph7_function_name(pCtx));
		pDev = (io_private *)pCtx->pVm->pLastDir;
		if( pDev == 0 || IO_PRIVATE_INVALID(pDev) ){
			*pRc = PH7_VmThrowException(pCtx,"TypeError","No resource supplied");
			return 0;
		}
		return pDev;
	}
	if( !ph7_value_is_resource(apArg[0]) ){
		char zGiven[64];
		*pRc = PH7_VmThrowException(pCtx,"TypeError",
			"%s(): Argument #1 ($dir_handle) must be of type resource or null, %s given",
			ph7_function_name(pCtx),VmValueGivenName(apArg[0],zGiven,sizeof(zGiven)));
		return 0;
	}
	pDev = (io_private *)ph7_value_to_resource(apArg[0]);
	if( IO_PRIVATE_INVALID(pDev) ){
		*pRc = PH7_VmThrowException(pCtx,"TypeError",
			"%s(): Argument #1 ($dir_handle) must be an open stream resource",
			ph7_function_name(pCtx));
		return 0;
	}
	if( !pDev->bDir ){
		/* A file (or any other) stream: php refuses it before touching it. Here
		 * the directory reader ran on the file's own handle and crashed. */
		*pRc = PH7_VmThrowException(pCtx,"TypeError",
			"%s(): Argument #1 ($dir_handle) must be a valid Directory resource",
			ph7_function_name(pCtx));
		return 0;
	}
	return pDev;
}
/*
 * php's screen for a stream-handle ARGUMENT, forward-declared here because every
 * f* door below runs it and it is defined with the settings family further down.
 * It answers php's TWO TypeErrors -- `Argument #N ($stream) must be of type
 * resource, X given` for something that was never a handle, and `...must be an
 * open stream resource` for a resource whose device is gone, which is what an
 * already-CLOSED handle is -- and 0, with *pRc carrying the throw.
 *
 * Both used to be one legacy warning ("Expecting an IO handle") and a `false`,
 * at ~24 doors. The name and position are the DOOR's: php calls the same
 * argument `$stream` for the byte-stream verbs, `$dir_handle` for the directory
 * trio and `$handle` for pclose(), and the function in the message is the one
 * that was CALLED -- which is how gzread()'s refusal says gzread() and not
 * fread(), the same body under another name.
 */
PH7_PRIVATE io_private * PH7_StreamHandleArg(ph7_context *pCtx,ph7_value *pArg,int iPos,
	const char *zName,int *pRc);
/*
 * Return the PHP resource-type name for a raw resource handle.
 * Every IO handle this VFS hands out (fopen/tmpfile/popen/opendir and the
 * STDIN/STDOUT/STDERR constants) is an io_private, which PHP reports as
 * "stream"; anything else is "Unknown". The magic probe mirrors the
 * IO_PRIVATE_INVALID check the rest of this file uses to validate handles.
 */
PH7_PRIVATE const char * PH7_VfsResourceType(void *pResource)
{
	io_private *pDev = (io_private *)pResource;
	if( !IO_PRIVATE_INVALID(pDev) ){
		/* php names a persistent stream apart, and that name is the only way a
		 * script can see that its handle is one. */
		return pDev->bPersist ? "persistent stream" : "stream";
	}
	if( pDev && pDev->iMagic == PROC_PRIVATE_MAGIC ){
		/* proc_open()'s handle is not a stream and php does not call it one: it
		 * answered "Unknown" here, so `get_resource_type($proc) === 'process'`
		 * — the documented way to tell a process handle from a pipe — was
		 * false. Its header IS an io_private, magic field included, which is
		 * what one probe can tell them apart by. */
		return "process";
	}
	if( pDev && pDev->iMagic == STREAM_CTX_MAGIC ){
		/* stream_context_create()'s handle, and the name php gives it. */
		return "stream-context";
	}
	if( pDev && pDev->iMagic == STREAM_FACTORY_MAGIC ){
		/* a registered userland wrapper (stream_wrapper_register()) */
		return "stream factory";
	}
	if( pDev && pDev->iMagic == STREAM_BUCKET_MAGIC ){
		/* The handle a StreamBucket carries; php shows one there. */
		return "userfilter.bucket";
	}
	if( pDev && pDev->iMagic == STREAM_BRIGADE_MAGIC ){
		/* The `$in` and `$out` a userland filter() is handed. */
		return "userfilter.bucket brigade";
	}
	if( pDev && pDev->iMagic == STREAM_FILTER_MAGIC ){
		/* stream_filter_append()'s handle. Note the SPACE: php names the context
		 * `stream-context` and the filter `stream filter`. */
		return "stream filter";
	}
#if defined(PH7_ENABLE_ZLIB) && !defined(PH7_DISABLE_BUILTIN_FUNC)
	{
		/* ext/zip's two procedural handles, which are not streams at all:
		 * `zip_open()` hands out a `Zip Directory` and `zip_read()` a
		 * `Zip Entry`, and get_resource_type() is the only way a script tells
		 * one from the other. */
		const char *zZip = PH7_ZipResourceType(pResource);
		if( zZip ){
			return zZip;
		}
	}
#endif
	return "Unknown";
}
/*
 * Return TRUE if the given resource handle is an io_private that has been closed
 * (fclose/closedir/pclose) yet kept alive so shared copies still observe it. php
 * reports such a value as gettype()=='resource (closed)' and is_resource()==false.
 * The magic probe mirrors IO_PRIVATE_INVALID and is safe on any resource handle:
 * every resource this engine hands out is a struct larger than an io_private, so
 * the iMagic slot is always in bounds and never equals the closed magic by chance.
 */
PH7_PRIVATE int PH7_VfsResourceIsClosed(void *pResource)
{
	io_private *pDev = (io_private *)pResource;
	return pDev != 0 && (pDev->iMagic == IO_PRIVATE_CLOSED_MAGIC
		|| pDev->iMagic == STREAM_FILTER_CLOSED_MAGIC);
}
/*
 * bool ftruncate(resource $handle,int64 $size)
 *  Truncates a file to a given length.
 * Parameters
 *  $handle
 *   The file pointer.
 *   Note:
 *    The handle must be open for writing.
 * $size
 *   The size to truncate to.
 * Return
 *  TRUE on success or FALSE on failure.
 */
PH7_PRIVATE int PH7_builtin_ftruncate(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const ph7_io_stream *pStream;
	io_private *pDev;
	ph7_int64 nSize;
	int rc;
	if( nArg < 2 ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Expecting an IO handle");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's two TypeErrors, in place of the legacy warn-and-false. */
	pDev = PH7_StreamHandleArg(pCtx,apArg[0],1,"stream",&rc);
	if( pDev == 0 ){
		return rc;
	}
	nSize = ph7_value_to_int64(apArg[1]);
	if( nSize < 0 ){
		/* php 8: catchable ValueError, raised BEFORE the unsupported-stream
		 * check (php-src orders the size check first). PHL used to truncate. */
		return PH7_VmThrowException(pCtx,"ValueError",
			"ftruncate(): Argument #2 ($size) must be greater than or equal to 0");
	}
	/* Point to the target IO stream device */
	pStream = pDev->pStream;
	if( pDev->bDir || pStream == 0 || pStream->xTrunc == 0 ){
		/* php asks the stream whether it supports truncation AT ALL and says so
		 * when it does not -- a socket, php://output, an http:// body, a
		 * directory handle. What it says is this sentence, and it is a
		 * different event from a truncation that was tried and refused. */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Can\'t truncate this stream!");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	rc = pStream->xTrunc(pDev->pHandle,nSize);
	if( rc == SXERR_NOTIMPLEMENTED ){
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Can\'t truncate this stream!");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php does NOT touch the read buffer here: truncating is not a seek, the
	 * position does not move, and what the readers already pulled ahead is
	 * still what the next read answers. Dropping it made ftell() jump to the
	 * device's own offset and the next read start there — past the new end
	 * (`""` where php answers the buffered line) or, after a truncation that
	 * GREW the file, over the NUL padding no php ever hands back. */
	/* IO result */
	ph7_result_bool(pCtx,rc == PH7_OK);
	return PH7_OK;
}
/*
 * int fseek(resource $handle,int $offset[,int $whence = SEEK_SET ])
 *  Seeks on a file pointer.
 * Parameters
 *  $handle
 *   A file system pointer resource that is typically created using fopen().
 * $offset
 *   The offset.
 *   To move to a position before the end-of-file, you need to pass a negative
 *   value in offset and set whence to SEEK_END.
 *   whence
 *   whence values are:
 *    SEEK_SET - Set position equal to offset bytes.
 *    SEEK_CUR - Set position to current location plus offset.
 *    SEEK_END - Set position to end-of-file plus offset.
 * Return
 *  0 on success,-1 on failure
 */
PH7_PRIVATE int PH7_builtin_fseek(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const ph7_io_stream *pStream;
	io_private *pDev;
	ph7_int64 iOfft;
	int whence;
	int rc;
	if( nArg < 2 ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Expecting an IO handle");
		ph7_result_int(pCtx,-1);
		return PH7_OK;
	}
	/* php's two TypeErrors, in place of the legacy warn-and-false. */
	pDev = PH7_StreamHandleArg(pCtx,apArg[0],1,"stream",&rc);
	if( pDev == 0 ){
		return rc;
	}
	/* Point to the target IO stream device */
	pStream = pDev->pStream;
	if( !pDev->bDir && (pStream == 0 || pStream->xSeek == 0) ){
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Stream does not support seeking");
		ph7_result_int(pCtx,-1);
		return PH7_OK;
	}
	/* Extract the offset */
	iOfft = ph7_value_to_int64(apArg[1]);
	whence = 0;/* SEEK_SET */
	if( nArg > 2 ){
		/* Read whatever was passed, coercing like php's ZPP: gating this on
		 * ph7_value_is_int() left `fseek($f, 4, "99")` and `fseek($f, 4, 99.9)`
		 * falling back to whence 0, i.e. the very silent-SEEK_SET the check below
		 * exists to stop (and it disagreed with `99.0`, which is_int accepts). */
		whence = (int)ph7_value_to_int64(apArg[2]);
	}
	if( whence != 0 /* SEEK_SET */ && whence != 1 /* SEEK_CUR */ && whence != 2 /* SEEK_END */ ){
		/* php's php_stream_seek rejects an unknown whence and answers -1 WITHOUT
		 * moving the cursor. PHL passed the raw value through to the driver, where
		 * every non-CUR/END value fell into the SEEK_SET arm — so fseek($f, 0, 99)
		 * reported success (0) AND silently seeked to the start of the stream, two
		 * wrong answers from one unchecked argument. php raises no error here. */
		ph7_result_int(pCtx,-1);
		return PH7_OK;
	}
	if( pDev->bDir ){
		/* php's directory stream seeks by REWINDING, whatever the offset and
		 * whatever the whence: it answers 0, the next readdir() is the first
		 * entry again, and the position it REPORTS does not go back with it. */
		if( pStream && pStream->xRewindDir ){
			pStream->xRewindDir(pDev->pHandle);
		}
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	if( pDev->pWriteFilters && !IoPrivateUwrapNoSeek(pDev) ){
		/* php's _php_stream_seek flushes the WRITE chain before the device moves
		 * -- a non-closing flush, so a filter holding bytes back emits them where
		 * they were written, and a userland filter sees one filter() call more. */
		PH7_StreamFlushWriteChain(pDev);
	}
	if( pDev->pReadFilters && whence != 2 /* SEEK_END */ ){
		/* On a FILTERED stream the two positions are unrelated, so a relative
		 * seek is resolved against the one the script sees and the device is
		 * then placed at the result — php's own model, and the only one under
		 * which `fseek($f,0,SEEK_CUR)` is the no-op it looks like. */
		if( whence == 1 /* SEEK_CUR */ ){
			iOfft += PH7_StreamLogicalTell(pDev);
		}
		rc = pStream->xSeek(pDev->pHandle,iOfft,0/*SEEK_SET*/);
		if( rc == PH7_OK ){
			ResetIOPrivate(pDev);
			StreamSeekLanded(pDev,iOfft,0/*SEEK_SET*/);
			pDev->iFiltPos = iOfft;
		}else{
			StreamSeekRefused(pDev);
			if( rc == SXERR_NOTIMPLEMENTED ){
				ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Stream does not support seeking");
			}
		}
		ph7_result_int(pCtx,rc == PH7_OK ? 0 : - 1);
		return PH7_OK;
	}
	if( IoPrivateReadBuffered(pDev) && (whence == 0 || whence == 1) ){
		/* php serves a FORWARD seek that lands inside what its read buffer holds
		 * by moving along the buffer: the wrapper's stream_seek() is never
		 * called, and the end flag comes down as for any seek. */
		ph7_int64 iHere = PH7_StreamLogicalTell(pDev);
		ph7_int64 nAhead = (ph7_int64)SyBlobLength(&pDev->sBuffer) - (ph7_int64)pDev->nOfft;
		ph7_int64 nMove = whence == 1 ? iOfft : iOfft - iHere;
		if( iHere >= 0 && nMove > 0 && nMove <= nAhead ){
			pDev->nOfft += (sxu32)nMove;
			if( pDev->nOfft >= SyBlobLength(&pDev->sBuffer) ){
				SyBlobReset(&pDev->sBuffer);
				pDev->nOfft = 0;
			}
			pDev->bEof = 0;
			IoPrivateUwrapLowerEof(pDev);
			ph7_result_int(pCtx,0);
			return PH7_OK;
		}
	}
	if( IoPrivateUwrapNoSeek(pDev) ){
		/* An unseekable wrapper: php emulates a FORWARD relative seek by
		 * reading the bytes and dropping them, and refuses anything else. */
		if( whence == 1 /* SEEK_CUR */ && iOfft >= 0 ){
			char zSkip[1024];
			while( iOfft > 0 ){
				ph7_int64 nGot = PH7_StreamRead(pDev,zSkip,
					iOfft < (ph7_int64)sizeof(zSkip) ? iOfft : (ph7_int64)sizeof(zSkip));
				if( nGot <= 0 ){
					ph7_result_int(pCtx,-1);
					return PH7_OK;
				}
				iOfft -= nGot;
			}
			pDev->bEof = 0;
			IoPrivateUwrapLowerEof(pDev);
			ph7_result_int(pCtx,0);
			return PH7_OK;
		}
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Stream does not support seeking");
		ph7_result_int(pCtx,-1);
		return PH7_OK;
	}
	if( whence == 1 /* SEEK_CUR */ ){
		/* A relative seek is resolved against the position the STREAM LAYER
		 * holds and handed to the device as an absolute one -- php's own
		 * conversion. Passing SEEK_CUR through to the descriptor instead moved
		 * from wherever the descriptor happened to be: past the read-ahead the
		 * line readers buffer, and on an APPEND handle at the end of the file
		 * rather than at the bytes written. */
		iOfft += PH7_StreamLogicalTell(pDev);
		whence = 0; /* SEEK_SET */
	}
	/* Perform the requested operation */
	rc = pStream->xSeek(pDev->pHandle,iOfft,whence);
	if( rc == PH7_OK ){
		/* Ignore buffered data */
		ResetIOPrivate(pDev);
		StreamSeekLanded(pDev,iOfft,whence);
		if( pDev->pReadFilters ){
			pDev->iFiltPos = pStream->xTell ? pStream->xTell(pDev->pHandle) : 0;
		}
	}else{
		StreamSeekRefused(pDev);
		if( rc == SXERR_NOTIMPLEMENTED ){
			/* The device HAS a seek and this handle cannot use it -- php's
			 * php://stdout on a pipe or a terminal. Same sentence as no seek. */
			ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Stream does not support seeking");
		}
	}
	/* IO result */
	ph7_result_int(pCtx,rc == PH7_OK ? 0 : - 1);
	return PH7_OK;
}
/*
 * int64 ftell(resource $handle)
 *  Returns the current position of the file read/write pointer.
 * Parameters
 *  $handle
 *   The file pointer.
 * Return
 *  Returns the position of the file pointer referenced by handle
 *  as an integer; i.e., its offset into the file stream.
 *  FALSE is returned on failure.
 */
PH7_PRIVATE int PH7_builtin_ftell(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	io_private *pDev;
	ph7_int64 iOfft;
	int rc;
	if( nArg < 1 ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Expecting an IO handle");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's two TypeErrors, in place of the legacy warn-and-false. */
	pDev = PH7_StreamHandleArg(pCtx,apArg[0],1,"stream",&rc);
	if( pDev == 0 ){
		return rc;
	}
	/* Point to the target IO stream device */
	/* No "unimplemented" arm: php's ftell() never refuses a stream. A device
	 * that cannot be asked where it is has the engine's own counter answer
	 * for it (PH7_StreamLogicalTell). */
	/* Perform the requested operation. The device sits past whatever the line
	 * readers buffered ahead, so the SCRIPT's position is the device position
	 * less the unconsumed remainder — ftell() after fgets("abcdefghij\nrest")
	 * is php's 11, not the 15 the device already read. */
	iOfft = PH7_StreamLogicalTell(pDev);
	if( iOfft == -1 || (iOfft < 0 && !IoPrivateIsUwrap(pDev->pStream)) ){
		/* (php's ftell() is false for -1 alone: a userland wrapper's stream_tell()
		 * may have answered any other negative, and that is the position.)
		 * The device does not know where it is -- php's answer for a stream
		 * whose last seek FAILED (PDO's blob handle refuses one past its own
		 * end and leaves the position unknown until a seek succeeds). */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* IO result */
	ph7_result_int64(pCtx,iOfft);
	return PH7_OK;
}
/*
 * bool rewind(resource $handle)
 *  Rewind the position of a file pointer.
 * Parameters
 *  $handle
 *   The file pointer.
 * Return
 *  TRUE on success or FALSE on failure.
 */
PH7_PRIVATE int PH7_builtin_rewind(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const ph7_io_stream *pStream;
	io_private *pDev;
	int rc;
	if( nArg < 1 ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Expecting an IO handle");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's two TypeErrors, in place of the legacy warn-and-false. */
	pDev = PH7_StreamHandleArg(pCtx,apArg[0],1,"stream",&rc);
	if( pDev == 0 ){
		return rc;
	}
	/* Point to the target IO stream device */
	pStream = pDev->pStream;
	if( pDev->bDir ){
		/* Same rewind fseek() gets, and php's rewind() answers TRUE for it. */
		if( pStream && pStream->xRewindDir ){
			pStream->xRewindDir(pDev->pHandle);
		}
		ph7_result_bool(pCtx,1);
		return PH7_OK;
	}
	if( pStream == 0 || pStream->xSeek == 0 ){
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Stream does not support seeking");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* The write chain goes out first, as for any seek (see fseek()) */
	PH7_StreamFlushWriteChain(pDev);
	/* Perform the requested operation */
	rc = pStream->xSeek(pDev->pHandle,0,0/*SEEK_SET*/);
	if( rc == PH7_OK ){
		/* Ignore buffered data */
		ResetIOPrivate(pDev);
		StreamSeekLanded(pDev,0,0/*SEEK_SET*/);
	}else{
		StreamSeekRefused(pDev);
		if( rc == SXERR_NOTIMPLEMENTED ){
			ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Stream does not support seeking");
		}
	}
	/* IO result */
	ph7_result_bool(pCtx,rc == PH7_OK);
	return PH7_OK;
}
/*
 * bool fflush(resource $handle)
 *  Flushes the output to a file.
 * Parameters
 *  $handle
 *   The file pointer.
 * Return
 *  TRUE on success or FALSE on failure.
 */
PH7_PRIVATE int PH7_builtin_fflush(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const ph7_io_stream *pStream;
	io_private *pDev;
	int rc;
	if( nArg < 1 ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Expecting an IO handle");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's two TypeErrors, in place of the legacy warn-and-false. */
	pDev = PH7_StreamHandleArg(pCtx,apArg[0],1,"stream",&rc);
	if( pDev == 0 ){
		return rc;
	}
	/* Point to the target IO stream device */
	pDev = PH7_StreamUnwrap(pDev);
	pStream = pDev->pStream;
	/* The chain first, and whatever the device can do about it second. */
	PH7_StreamFlushWriteChain(pDev);
	if( pDev->bDir || pStream == 0 || pStream->xSync == 0 ){
		/* php's php_stream_flush SUCCEEDS when the device has nothing to flush,
		 * silently -- which is why fflush() on php://memory, php://output, a
		 * pipe, a socket or a directory handle is simply TRUE. Every
		 * symfony/console write ends in one of these. */
		ph7_result_bool(pCtx,1);
		return PH7_OK;
	}
	/* Perform the requested operation */
	rc = pStream->xSync(pDev->pHandle);
	/* IO result */
	ph7_result_bool(pCtx,rc == PH7_OK);
	return PH7_OK;
}
/*
 * bool fsync(resource $stream) / bool fdatasync(resource $stream)   -- php 8.1
 *  Push a stream's writes to the disk. php asks the stream whether it CAN first,
 *  and only a plain file can: anything else -- php://memory or temp, an output, a
 *  socket, a directory handle -- is "Can't fsync this stream!" and false. The write
 *  chain is flushed before the sync, as php's own flush is. fdatasync() takes the
 *  same path: what it leaves out (the metadata) is nothing a script can observe.
 */
PH7_PRIVATE int PH7_builtin_fsync(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const ph7_io_stream *pStream;
	io_private *pDev;
	int rc;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pDev = PH7_StreamHandleArg(pCtx,apArg[0],1,"stream",&rc);
	if( pDev == 0 ){
		return rc;
	}
	pDev = PH7_StreamUnwrap(pDev);
	pStream = pDev->pStream;
	if( !pDev->bDir && pStream != 0 ){
		/* php://stdin, stdout and stderr are descriptor streams in php: synced
		 * like a file, and a descriptor that cannot be is a silent false. */
		int iSync = PH7_PhpStreamStdSync(pStream,pDev->pHandle);
		if( iSync >= 0 ){
			ph7_result_bool(pCtx,iSync);
			return PH7_OK;
		}
	}
	if( pDev->bDir || pStream == 0 || pStream->xSync == 0 || pStream != pCtx->pVm->pDefStream ){
		/* The file:// device only: php://memory and friends answer a FLUSH, but
		 * php says they cannot sync. */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Can't fsync this stream!");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	PH7_StreamFlushWriteChain(pDev);
	rc = pStream->xSync(pDev->pHandle);
	ph7_result_bool(pCtx,rc == PH7_OK);
	return PH7_OK;
}
/*
 * php's end-of-file flag is set AFTER THE FACT: a stream is at EOF once one of
 * its OWN reads has come back empty, and asking the question never reads. PHL
 * used to probe the device instead — a read-ahead of up to 4 KB from inside
 * feof() — which answered TRUE on a handle nothing had read yet (an empty file,
 * a fresh php://memory), answered TRUE on a WRITE-only handle because the
 * refused read looked like an end, and BLOCKED on `feof(STDIN)` with no input
 * waiting: a question about a stream is not a read of it. bEof is that flag,
 * set wherever a read here comes back with nothing and cleared by every seek.
 */
static int IoPrivateUwrapEof(io_private *pDev,int *pAnswer);
static int IoPrivateUwrapAtLatchedEof(io_private *pDev);
static int UwrapStreamAtEof(const ph7_io_stream *pStream,void *pHandle);
static int StreamEofCommon(io_private *pDev,int bLive)
{
	int bEof;
	if( SyBlobLength(&pDev->sBuffer) > pDev->nOfft ){
		/* Buffered bytes are not an end. */
		return 0;
	}
	if( SyBlobLength(&pDev->sFilt) > pDev->nFiltOfft ){
		/* ...and neither are bytes a read filter produced that nobody has taken
		 * yet: in php they sit in that same read buffer. */
		return 0;
	}
	if( IoPrivateUwrapEof(pDev,&bEof) ){
		/* A userland wrapper answers the question itself — php calls its
		 * streamWrapper::stream_eof() rather than inferring anything. */
		return bEof;
	}
#ifdef PH7_ENABLE_ZLIB
	if( pDev->pStream == &sZLIB_Stream && pDev->pHandle && PH7_ZlibStreamDrained(pDev->pHandle) ){
		/* a gz stream is at its end once the last member is drained */
		return 1;
	}
#endif
#ifdef PH7_ENABLE_NET
	if( PH7_HttpStreamIs(pDev->pStream) && pDev->pHandle ){
		/* The http handle owns the end: the socket may have closed while its
		 * dechunker still holds bytes nobody has taken. */
		return PH7_HttpStreamAtEof(pDev->pHandle);
	}
	if( bLive && !pDev->bEof && pDev->pStream == &sTCP_Stream && pDev->pHandle ){
		/* php asks the SOCKET whether it is still alive rather than remembering
		 * a read that came back empty, and LATCHES a "no" — which is why the
		 * `eof` key of stream_get_meta_data() reads true only after a feof()
		 * has run, and false before one. */
		sock_private *pSock = (sock_private *)pDev->pHandle;
		if( !PH7_NetIsAlive(pSock->sock) ){
			pSock->bEof = 1;
			pDev->bEof = 1;
		}
	}
#else
	SXUNUSED(bLive);
#endif
	return pDev->bEof != 0;
}
/*
 * php's php_stream_eof(): the question feof() asks, which for a socket PROBES
 * the descriptor (see PH7_NetIsAlive) and latches what it finds.
 */
PH7_PRIVATE int PH7_StreamAtEof(io_private *pDev)
{
	return StreamEofCommon(pDev,1);
}
/*
 * bool feof(resource $handle)
 *  Tests for end-of-file on a file pointer.
 * Parameters
 *  $handle
 *   The file pointer.
 * Return
 *  Returns TRUE if the file pointer is at EOF.FALSE otherwise
 */
PH7_PRIVATE int PH7_builtin_feof(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	io_private *pDev;
	int rc;
	if( nArg < 1 ){
		/* Missing/Invalid arguments */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Expecting an IO handle");
		ph7_result_bool(pCtx,1);
		return PH7_OK;
	}
	/* php's two TypeErrors, in place of the legacy warn-and-false. */
	pDev = PH7_StreamHandleArg(pCtx,apArg[0],1,"stream",&rc);
	if( pDev == 0 ){
		return rc;
	}
	if( !StreamHasReader(pDev) ){
		/* php's end-of-file flag is raised by a READ that came back empty, and
		 * a handle nothing can read never had one: feof() is FALSE, silently. */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	rc = PH7_StreamAtEof(pDev);
	/* EOF or not */
	ph7_result_bool(pCtx,rc != 0);
	return PH7_OK;
}
/*
 * Read n bytes from the underlying IO stream device.
 * Return total numbers of bytes readen on success. A number < 1 on failure
 * [i.e: IO error ] or EOF.
 *
 * This is the read every SCRIPT-level reader goes through, because it drains
 * the line readers' read-ahead buffer first: a stream that fgets() has already
 * pulled a block out of is positioned where the SCRIPT thinks it is, not where
 * the device is. Anything reading from a caller's handle has to use this and
 * not the device's own xRead.
 */
/*
 * Whether a SHORT read from this device is the end of the data. It is on one that
 * can say where it is (a regular file, as opposed to a fifo or a socket that has
 * simply not received more yet), and on php's zip member stream, whose read op
 * raises the end flag itself on any read that answers less than it was asked:
 * after `fread($s, 8192)` takes the whole member, feof() is already true and
 * fgets() never reads again.
 */
static int IoPrivateDeviceEndsShort(io_private *pDev)
{
#ifdef PH7_ENABLE_ZLIB
	return pDev->pStream == &sZIP_Stream;
#else
	SXUNUSED(pDev);
	return 0;
#endif
}
static int IoPrivateShortReadEnds(io_private *pDev)
{
	const ph7_io_stream *pStream = pDev->pStream;
	return IoPrivateDeviceEndsShort(pDev)
		|| (pStream->xSeek != 0 && pStream->xTell != 0 && pStream->xTell(pDev->pHandle) >= 0);
}
/*
 * One read from the device, with the timeout bookkeeping php does for EVERY
 * reader: `timed_out` describes the last read, so it is cleared on the way in
 * and set only by a wait that expired. Without the clear, one quiet period marks
 * a handle timed out for the rest of its life — and now that every socket
 * carries default_socket_timeout, that is every socket that ever waited. And
 * without the set being here, only fread() would ever report one: fgets(),
 * fgetc(), stream_get_line(), stream_get_contents() and fpassthru() all read
 * through their own loops.
 */
static ph7_int64 IoPrivateRawRead(io_private *pDev,void *pBuf,ph7_int64 nLen)
{
	ph7_int64 n;
	pDev->bTimedOut = 0;
	errno = 0;
#ifdef __WINNT__
	if( pDev->pStream == &sWinFileStream && pDev->zMode[0] == 'a'
	 && strchr(pDev->zMode,'+') == 0 ){
		/* the write-only append handle, which the OS would read now that it
		 * carries FILE_READ_DATA for locking: php's EBADF, as before */
		errno = EBADF;
		return -1;
	}
#endif
	n = pDev->pStream->xRead(pDev->pHandle,pBuf,nLen);
	if( n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)
	 && pDev->bHasTimeout && !pDev->bNonBlock ){
		pDev->bTimedOut = 1;
	}
	return n;
}
/*
 * Serve a read from the FILTERED side of a handle. A filter changes the byte
 * count — base64 makes four out of three, dechunk throws whole runs away — so
 * what the chain produced cannot go straight into the caller's buffer: it waits
 * in sFilt and is handed out from there.
 *
 * The fill loop runs until sFilt holds what was asked for or the device is
 * spent, which is what keeps the caller's invariant intact: a SHORT answer here
 * still means end of file, exactly as it does for an unfiltered read.
 */
/*
 * LATCH a device read failure (errno) for the reader to report. php's notice
 * comes from the stream op, which knows the errno but not which builtin is
 * asking; here the builtin knows how to report and the device knows why, so the
 * two meet at the latch -- the same shape the socket write already uses.
 * Cleared by whoever reports it, so one failure is announced once. The op
 * raises it with or without read filters on the stream.
 *
 * EAGAIN is not a failure: on a NON-BLOCKING stream it means "nothing to read
 * right now", which php answers with an empty read and no diagnostic at all
 * (its read op only reports when the operation itself failed). An EINTR read is
 * the same "try again". Latching either made `stream_get_contents()` on a
 * non-blocking proc_open() pipe -- the everyday shape, and what monolog's
 * ProcessHandler does on every write -- raise a notice php never raises.
 */
static void IoPrivateLatchReadErr(io_private *pDev)
{
	int iRdErr = errno ? errno : EIO;
	if( iRdErr != EAGAIN && iRdErr != EINTR
#if defined(EWOULDBLOCK) && EWOULDBLOCK != EAGAIN
	 && iRdErr != EWOULDBLOCK
#endif
	){
		pDev->iLastReadErr = iRdErr;
	}
}
/*
 * ONE fill of php's read buffer on a filtered stream
 * (_php_stream_fill_read_buffer): the device is read a chunk at a time and each
 * chunk goes through the read chain until sFilt holds nThresh bytes, the device
 * is spent, or something fails. Answers PH7_OK, PHL_FILL_REFUSED when a filter
 * refused (php's fatal_error: the fill FAILS), or PHL_FILL_IOERR when the
 * device failed with nothing produced (its answer in *pnErr).
 */
#define PHL_FILL_REFUSED 1
#define PHL_FILL_IOERR   2
static int IoPrivateFilteredFill(io_private *pDev,ph7_int64 nThresh,ph7_int64 *pnErr)
{
	phl_stream_filter *pChain = (phl_stream_filter *)pDev->pReadFilters;
	while( pChain != 0 && !pDev->bFiltDone
	    && (ph7_int64)(SyBlobLength(&pDev->sFilt) - pDev->nFiltOfft) < nThresh ){
		char zRaw[8192];
		ph7_int64 nAsk = (ph7_int64)sizeof(zRaw);
		ph7_int64 nRaw;
		int iStatus, bEndNow;
		if( pDev->nChunk > 0 && (ph7_int64)pDev->nChunk < nAsk ){
			nAsk = (ph7_int64)pDev->nChunk;
		}
		errno = 0;
		nRaw = IoPrivateRawRead(pDev,zRaw,nAsk);
		if( nRaw < 0 ){
			IoPrivateLatchReadErr(pDev);
			if( SyBlobLength(&pDev->sFilt) <= pDev->nFiltOfft ){
				/* Nothing was ever produced: the IO error is the answer. */
				*pnErr = nRaw;
				return PHL_FILL_IOERR;
			}
			break;
		}
		/* A read that left the end flag up is php's last pass: the chunk goes
		 * through as the CLOSING one, and the device is not asked again for the
		 * nothing it would answer. A userland stream's flag is its stream_eof()
		 * answer; php://temp raises its own as soon as a read drains it -- and
		 * the filter sees it, through feof() on its own $this->stream. */
		bEndNow = nRaw == 0 || IoPrivateUwrapAtLatchedEof(pDev);
		if( nRaw == 0 ){
			pDev->bEof = 1;   /* the empty read IS the end, before the chain runs */
		}
		if( nRaw > 0 && nRaw < nAsk && (is_php_stream(pDev->pStream) || is_data_stream(pDev->pStream))
		 && PH7_PhpStreamTempDrained(pDev->pHandle) ){
			pDev->bEof = 1;
			bEndNow = 1;
		}
		{
			int iF = bEndNow ? PHL_PSFS_FLAG_FLUSH_CLOSE : PHL_PSFS_FLAG_NORMAL;
			/* The device's end closes EVERY filter on the stream, not just the
			 * head: each one's tail has to travel through the rest. */
			iStatus = PH7_FilterChainProcess(pChain,zRaw,(sxu32)nRaw,iF,iF,&pDev->sFilt,0);
		}
		if( iStatus == PHL_PSFS_ERR_FATAL ){
			/* A refusal ends the reading -- on the closing pass too -- and
			 * raises the end flag with it ("the stream is borked"). What
			 * earlier chunks of this fill produced stays buffered. bFiltErr is
			 * php's fatal_error. */
			pDev->bFiltDone = 1;
			pDev->bFiltErr = 1;
			pDev->bEof = 1;
			pChain->pVm->nReadFilterRefusals++;
			return PHL_FILL_REFUSED;
		}
		if( bEndNow ){
			/* The device is spent, and the call above was the chain's CLOSING
			 * one: running it again would make a buffering filter emit its tail
			 * twice, so the chain is finished for good. */
			pDev->bFiltDone = 1;
			break;
		}
	}
	return PH7_OK;
}
/* Hand out what sFilt holds, up to nWant bytes. */
static ph7_int64 IoPrivateFilteredTake(io_private *pDev,char *zBuf,ph7_int64 nWant)
{
	ph7_int64 n = (ph7_int64)(SyBlobLength(&pDev->sFilt) - pDev->nFiltOfft);
	if( n <= 0 ){
		return 0;
	}
	if( n > nWant ){
		n = nWant;
	}
	SyMemcpy(SyBlobDataAt(&pDev->sFilt,pDev->nFiltOfft),zBuf,(sxu32)n);
	pDev->nFiltOfft += (sxu32)n;
	pDev->iFiltPos += n;
	if( pDev->nFiltOfft >= SyBlobLength(&pDev->sFilt) ){
		SyBlobReset(&pDev->sFilt);
		pDev->nFiltOfft = 0;
	}
	return n;
}
/*
 * php's read of a filtered stream (_php_stream_read): what the buffer holds is
 * handed out first, then fills run, each one up to min(what is still wanted, a
 * chunk), and each one's bytes are handed out before the next. That order is
 * visible twice: the closing pass a fill runs meets an empty buffer (the
 * filter's feof($this->stream) says so), and a refusal fails only the fill that
 * met it -- the read answers false when it had handed nothing over, and what
 * earlier chunks of that fill produced stays buffered for the reads after it.
 * bOneFill is php's line readers' shape: exactly one fill, then what the buffer
 * holds -- and a refused fill is the call's failure whatever is buffered.
 */
static ph7_int64 IoPrivateFilteredRead(io_private *pDev,void *pBuf,ph7_int64 nLen,int bOneFill)
{
	sxu32 nChunkSz = pDev->nChunk > 0 ? pDev->nChunk : 8192;
	ph7_int64 nDid = 0, nErr = -1;
	int rc;
	if( bOneFill ){
		ph7_int64 nThresh = nLen < (ph7_int64)nChunkSz ? nLen : (ph7_int64)nChunkSz;
		rc = IoPrivateFilteredFill(pDev,nThresh,&nErr);
		if( rc == PHL_FILL_REFUSED ){
			return -1;
		}
		if( rc == PHL_FILL_IOERR ){
			return nErr;
		}
		nDid = IoPrivateFilteredTake(pDev,(char *)pBuf,nLen);
	}else{
		for(;;){
			ph7_int64 nThresh;
			nDid += IoPrivateFilteredTake(pDev,(char *)pBuf + nDid,nLen - nDid);
			if( nDid >= nLen || pDev->pReadFilters == 0 || pDev->bFiltDone ){
				break;
			}
			nThresh = nLen - nDid;
			if( nThresh > (ph7_int64)nChunkSz ){
				nThresh = (ph7_int64)nChunkSz;
			}
			rc = IoPrivateFilteredFill(pDev,nThresh,&nErr);
			if( rc == PHL_FILL_REFUSED ){
				return nDid > 0 ? nDid : -1;
			}
			if( rc == PHL_FILL_IOERR ){
				return nDid > 0 ? nDid : nErr;
			}
			if( SyBlobLength(&pDev->sFilt) <= pDev->nFiltOfft ){
				break;   /* the fill brought nothing: an end */
			}
			if( SyBlobLength(&pDev->sFilt) - pDev->nFiltOfft < (sxu32)nThresh && !pDev->bFiltDone ){
				/* An IO error stopped the fill short: hand out what it made. */
				nDid += IoPrivateFilteredTake(pDev,(char *)pBuf + nDid,nLen - nDid);
				break;
			}
		}
	}
	if( nDid == 0 && pDev->pReadFilters == 0 ){
		/* The last read filter was removed and what it left is drained. */
		return IoPrivateRawRead(pDev,pBuf,nLen);
	}
	return nDid;
}
static ph7_int64 IoPrivateDeviceRead(io_private *pDev,void *pBuf,ph7_int64 nLen)
{
	ph7_int64 n;
	if( !StreamHasReader(pDev) ){
		/* No reader at all: php's silent false, and never the device's byte op
		 * on a handle it does not own. */
		return -1;
	}
	if( pDev->pReadFilters != 0 || SyBlobLength(&pDev->sFilt) > pDev->nFiltOfft ){
		/* Bytes can still be waiting after the last read filter was REMOVED:
		 * php flushes a filter on its way out and what it emitted belongs to
		 * the reader that comes next. */
		return IoPrivateFilteredRead(pDev,pBuf,nLen,0);
	}
	/* Ask the device where it started BEFORE moving it: afterwards it answers
	 * where the read left it, and the bytes just read would be counted twice. */
	StreamSeedPosition(pDev);
	errno = 0;
	n = IoPrivateRawRead(pDev,pBuf,nLen);
	if( n > 0 && n < nLen && (is_php_stream(pDev->pStream) || is_data_stream(pDev->pStream))
	 && PH7_PhpStreamTempDrained(pDev->pHandle) ){
		/* php's php://temp raises its end flag as soon as a read asked for more
		 * than the buffer had left, one read before php://memory does. feof() still answers
		 * false while the line readers hold bytes -- PH7_StreamAtEof() asks the
		 * buffer first, which is php's own rule. */
		pDev->bEof = 1;
	}
	if( n > 0 ){
		/* Where the SCRIPT will be once it has taken these bytes: the counter
		 * ftell() reads, on every device. */
		pDev->iPos += n;
	}
	if( n < 0 ){
		IoPrivateLatchReadErr(pDev);
	}
	return n;
}
/*
 * What php's LINE readers do with the device: one fill of the read buffer, not
 * a read -- on a filtered stream that is a single fill up to a chunk, and a
 * refusal fails it outright (IoPrivateFilteredRead's bOneFill).
 */
static ph7_int64 IoPrivateDeviceFill(io_private *pDev,void *pBuf,ph7_int64 nLen)
{
	if( StreamHasReader(pDev) && pDev->pReadFilters != 0 ){
		return IoPrivateFilteredRead(pDev,pBuf,nLen,1);
	}
	return IoPrivateDeviceRead(pDev,pBuf,nLen);
}
/*
 * php's `fread(): Read of 8192 bytes failed with errno=9 Bad file descriptor`:
 * the NOTICE its plain-file read op raises when the device refuses -- a read
 * from a handle opened write-only being the everyday case. The COUNT is not
 * what the caller asked for: php fills its read buffer, so it reports the
 * CHUNK size (8192 by default, whatever stream_set_chunk_size() left
 * otherwise) at every reader. Silent for every other device, as php's is.
 */
PH7_PRIVATE void StreamReportReadFailure(ph7_context *pCtx,io_private *pDev)
{
	int iErr;
	if( pDev == 0 || pDev->iLastReadErr == 0 ){
		return;
	}
	iErr = pDev->iLastReadErr;
	pDev->iLastReadErr = 0;
	if( pDev->pStream != pCtx->pVm->pDefStream ){
		return;
	}
	if( iErr != EBADF ){
		/* php's plain read op ends the stream on a failure -- feof() is true
		 * after a directory's read -- except for EBADF, a write-only handle */
		pDev->bEof = 1;
	}
	ph7_context_throw_error_format(pCtx,PH7_CTX_NOTICE,
		"Read of %u bytes failed with errno=%d %s",
		pDev->nChunk > 0 ? pDev->nChunk : 8192u,iErr,VfsStrerror(iErr));
}
/*
 * The same notice at a reader that bypasses the handle's buffer and calls the
 * device's xRead itself (file_get_contents(), readfile(), md5_file(), ...):
 * the caller cleared errno, read, and hands in what errno said after a read
 * that answered < 0. php's plain read op is silent for "try again" (EAGAIN,
 * EINTR) and names the size IT asked for, which the caller knows. Answers 1
 * for a real failure.
 */
PH7_PRIVATE int PH7_VfsRawReadFailed(ph7_context *pCtx,const ph7_io_stream *pStream,
	ph7_int64 nAsk,int iErr)
{
	if( iErr == EAGAIN || iErr == EINTR
#if defined(EWOULDBLOCK) && EWOULDBLOCK != EAGAIN
	 || iErr == EWOULDBLOCK
#endif
	 ){
		return 0;
	}
	if( iErr == 0 ){
		iErr = EIO;
	}
	if( pStream == pCtx->pVm->pDefStream ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_NOTICE,
			"Read of %qd bytes failed with errno=%d %s",nAsk,iErr,VfsStrerror(iErr));
	}
	return 1;
}
/*
 * php reads a userland stream through its READ BUFFER, and the wrapper sees it:
 * stream_read() is asked for what one fill of that buffer wants, never for what
 * the script asked -- `fread($f, 10)`, fgetc() and fgets($f, 5) all cost the
 * wrapper one read of 8192 and leave the rest buffered. (The zip member stream
 * is buffered too, with rules of its own: IoPrivateDeviceEndsShort.)
 */
static int IoPrivateReadBuffered(io_private *pDev)
{
	return pDev->pHandle != 0 && IoPrivateIsUwrap(pDev->pStream);
}
/*
 * One fill of php's read buffer (_php_stream_fill_read_buffer), appended to
 * sBuffer. What it asks for is the buffer's free space, which php keeps as a
 * length and a write position: a fill compacts the buffer -- down to the nHeld
 * bytes php still holds unread -- when less than a chunk is free, and grows it
 * by a chunk when that is still not enough. fread() and the line reader fill
 * only once php's buffer is empty, so the ask is one chunk on a fresh buffer
 * (and the whole length again once stream_set_chunk_size() has shrunk the chunk
 * below it); stream_get_line() fills while it holds a window, and grows it.
 */
static ph7_int64 IoPrivateBufferFill(io_private *pDev,sxu32 nHeld)
{
	char zStack[8192];
	char *zFill = zStack;
	sxu32 nChunk = pDev->nChunk > 0 ? pDev->nChunk : 8192;
	ph7_int64 nAsk,n;
	if( pDev->nRdBufLen < pDev->nRdWritePos || pDev->nRdBufLen - pDev->nRdWritePos < nChunk ){
		pDev->nRdWritePos = nHeld;
	}
	if( pDev->nRdBufLen - pDev->nRdWritePos < nChunk ){
		pDev->nRdBufLen += nChunk;
	}
	nAsk = (ph7_int64)(pDev->nRdBufLen - pDev->nRdWritePos);
	if( nAsk > (ph7_int64)sizeof(zStack) ){
		zFill = (char *)SyMemBackendAlloc(pDev->sBuffer.pAllocator,(sxu32)nAsk);
		if( zFill == 0 ){
			return -1;
		}
	}
	n = IoPrivateDeviceRead(pDev,zFill,nAsk);
	if( n > 0 ){
		pDev->nRdWritePos += (sxu32)n;
		if( SyBlobAppend(&pDev->sBuffer,zFill,(sxu32)n) != SXRET_OK ){
			n = -1;
		}
	}
	if( zFill != zStack ){
		SyMemBackendFree(pDev->sBuffer.pAllocator,zFill);
	}
	return n;
}
PH7_PRIVATE ph7_int64 PH7_StreamRead(io_private *pDev,void *pBuf,ph7_int64 nLen)
{
	char *zBuf = (char *)pBuf;
	ph7_int64 n,nRead;
	n = SyBlobLength(&pDev->sBuffer) - pDev->nOfft;
	if( n > 0 ){
		if( n > nLen ){
			n = nLen;
		}
		/* Copy the buffered data */
		SyMemcpy(SyBlobDataAt(&pDev->sBuffer,pDev->nOfft),pBuf,(sxu32)n);
		/* Update the read offset */
		pDev->nOfft += (sxu32)n;
		if( pDev->nOfft >= SyBlobLength(&pDev->sBuffer) ){
			/* Reset the working buffer so that we avoid excessive memory allocation */
			SyBlobReset(&pDev->sBuffer);
			pDev->nOfft = 0;
		}
		nLen -= n;
		if( nLen < 1 ){
			/* All done */
			return n;
		}
		/* Advance the cursor */
		zBuf += n;
	}
	if( IoPrivateDeviceEndsShort(pDev) ){
		/* php's zip member stream is BUFFERED, and both of its visible rules come
		 * from that: a read fills one CHUNK and the op raises the end flag when the
		 * library answers less than the chunk, so `fread($s, 600)` of a 600-byte
		 * member already leaves feof() true; and an fread() returns after that one
		 * fill, so `fread($s, 20000)` of a 10000-byte member answers 8192 bytes.
		 * What the fill brought beyond the request waits in the read-ahead buffer,
		 * which ftell() already discounts. */
		char zFill[8192];
		ph7_int64 nAsk = (ph7_int64)sizeof(zFill);
		if( n < 0 ){
			n = 0;
		}
		if( pDev->nChunk > 0 && (ph7_int64)pDev->nChunk < nAsk ){
			nAsk = (ph7_int64)pDev->nChunk;
		}
		nRead = IoPrivateDeviceRead(pDev,zFill,nAsk);
		if( nRead >= 0 && nRead < nAsk ){
			pDev->bEof = 1;
		}
		if( nRead < 1 ){
			return n > 0 ? n : nRead;
		}
		if( nRead > nLen ){
			SyBlobAppend(&pDev->sBuffer,&zFill[nLen],(sxu32)(nRead - nLen));
			nRead = nLen;
		}
		SyMemcpy(zFill,zBuf,(sxu32)nRead);
		return n + nRead;
	}
	if( IoPrivateReadBuffered(pDev) ){
		/* What the buffer held is taken above; php then fills it ONCE and
		 * answers with what that brought, however much more was asked. */
		ph7_int64 nGot;
		if( n < 0 ){
			n = 0;
		}
		if( pDev->nChunk == 1 && pDev->pReadFilters == 0 ){
			/* ...except at a chunk size of ONE, where php's _php_stream_read()
			 * skips the buffer and hands the device the whole length in one
			 * read. The buffer is never grown, which is what a later, larger
			 * chunk size then sees: its first fill asks for exactly a chunk. */
			nGot = IoPrivateDeviceRead(pDev,zBuf,nLen);
			if( nGot == 0 ){
				pDev->bEof = 1;
			}
			if( nGot < 1 ){
				return n > 0 ? n : nGot;
			}
			return n + nGot;
		}
		nGot = IoPrivateBufferFill(pDev,0);
		if( nGot < 1 ){
			if( nGot == 0 ){
				pDev->bEof = 1;
			}
			return n > 0 ? n : nGot;
		}
		if( nGot > nLen ){
			nGot = nLen;
		}
		SyMemcpy(SyBlobDataAt(&pDev->sBuffer,pDev->nOfft),zBuf,(sxu32)nGot);
		pDev->nOfft += (sxu32)nGot;
		if( pDev->nOfft >= SyBlobLength(&pDev->sBuffer) ){
			SyBlobReset(&pDev->sBuffer);
			pDev->nOfft = 0;
		}
		return n + nGot;
	}
	/* Read without buffering */
	nRead = IoPrivateDeviceRead(pDev,zBuf,nLen);
	if( nRead == 0
	 || (nRead > 0 && nRead < nLen && IoPrivateShortReadEnds(pDev)) ){
		/* A read that came back with nothing IS php's end-of-file event, and
		 * so is a SHORT one on a device that can say where it IS: php fills
		 * its buffer in a loop, so `fread($f, 100)` on a 12-byte file performs
		 * the second read that finds the end. The position query is what tells
		 * a regular file from a FIFO — both arrive here through the same file
		 * device, and a short read from a fifo, a pipe or a socket means only
		 * that less had arrived, so latching there would end
		 * `while (!feof($p)) $s .= fread($p, 8192);` with data still coming. A
		 * NEGATIVE answer is an IO error and never latches. */
		pDev->bEof = 1;
	}
	if( nRead > 0 ){
		n += nRead;
	}else if( n < 1 ){
		/* EOF or IO error */
		return nRead;
	}
	return n;
}
/*
 * Every SCRIPT-level write goes through here, because a handle can carry a
 * WRITE chain: php runs what the script wrote through the filters before the
 * device sees any of it, and a filter changes the byte count — so what reaches
 * the device is not what was handed in, and what fwrite() ANSWERS is what the
 * chain's HEAD consumed (php's bytes_consumed): all of it for a built-in
 * filter, and whatever a user filter put in its $consumed -- 0 when it never
 * touched it, more than was written when it said so.
 */
PH7_PRIVATE ph7_int64 PH7_StreamWrite(io_private *pDev,const void *pData,ph7_int64 nLen)
{
	phl_stream_filter *pChain = (phl_stream_filter *)pDev->pWriteFilters;
	SyBlob sOut;
	ph7_int64 nWr,nConsumed = nLen;
	void *pForIn;
	ph7_int64 *pConsumedIn;
	int iStatus;
	if( pDev->pStream == 0 || pDev->pStream->xWrite == 0 || pDev->bDir ){
		return -1;
	}
	StreamSeedPosition(pDev);
	if( pChain == 0 ){
		ph7_int64 nRaw = pDev->pStream->xWrite(pDev->pHandle,pData,nLen);
		if( nRaw > 0 ){
			pDev->iPos += nRaw;
		}
		return nRaw;
	}
	SyBlobInit(&sOut,pDev->sBuffer.pAllocator);
	pForIn = pDev->pConsumedFor;
	pConsumedIn = pDev->pConsumed;
	pDev->pConsumedFor = (void *)pChain;
	pDev->pConsumed = &nConsumed;
	iStatus = PH7_FilterChainProcess(pChain,pData,(sxu32)nLen,
		PHL_PSFS_FLAG_NORMAL,PHL_PSFS_FLAG_NORMAL,&sOut,0);
	pDev->pConsumedFor = pForIn;
	pDev->pConsumed = pConsumedIn;
	if( iStatus == PHL_PSFS_ERR_FATAL ){
		SyBlobRelease(&sOut);
		return -1;
	}
	nWr = 0;
	if( SyBlobLength(&sOut) > 0 ){
		nWr = pDev->pStream->xWrite(pDev->pHandle,SyBlobData(&sOut),
			(ph7_int64)SyBlobLength(&sOut));
	}
	SyBlobRelease(&sOut);
	if( nWr < 0 ){
		return -1;
	}
	/* A filter that held its input back (FEED_ME) still consumed it. The
	 * POSITION is another matter:
	 * php moves it in _php_stream_write_buffer, by what reached the device -- so
	 * ftell() after 20 bytes through base64 says 24 (two bytes still held), and
	 * through zlib.deflate 0 until a flush emits the compressed block. */
	pDev->iPos += nWr;
	return nConsumed;
}
/*
 * php's fflush() flushes the WRITE CHAIN before the device: its
 * php_stream_flush runs every filter with a NON-closing flush, so a filter that
 * has been holding bytes back emits what it has and stays open. PHL flushed the
 * device alone, which is invisible for a filter that buffers nothing and very
 * visible for one that does -- a `zlib.deflate` chain wrote NOTHING until the
 * handle closed, where php's had already emitted the deflate stream up to a
 * sync point.
 */
/*
 * A write filter's last words (stream_filter_remove(), the close) reaching the
 * device: like every write that gets there, they move php's position.
 */
PH7_PRIVATE void PH7_StreamWriteFilterTail(io_private *pDev,const void *pData,sxu32 nData)
{
	ph7_int64 nWr;
	if( pDev == 0 || pDev->pStream == 0 || pDev->pStream->xWrite == 0 || nData < 1 ){
		return;
	}
	StreamSeedPosition(pDev);
	nWr = pDev->pStream->xWrite(pDev->pHandle,pData,(ph7_int64)nData);
	if( nWr > 0 ){
		pDev->iPos += nWr;
	}
}
PH7_PRIVATE void PH7_StreamFlushWriteChain(io_private *pDev)
{
	phl_stream_filter *pChain = (phl_stream_filter *)pDev->pWriteFilters;
	SyBlob sOut;
	int iStatus;
	if( pChain == 0 || pDev->pStream == 0 || pDev->pStream->xWrite == 0 ){
		return;
	}
	SyBlobInit(&sOut,pDev->sBuffer.pAllocator);
	{
		/* php's flush is a filtered write of nothing: the head is handed a
		 * $consumed of 0 here too. */
		ph7_int64 nIgnored = 0;
		void *pForIn = pDev->pConsumedFor;
		ph7_int64 *pConsumedIn = pDev->pConsumed;
		pDev->pConsumedFor = (void *)pChain;
		pDev->pConsumed = &nIgnored;
		iStatus = PH7_FilterChainProcess(pChain,0,0,PHL_PSFS_FLAG_FLUSH_INC,
			PHL_PSFS_FLAG_FLUSH_INC,&sOut,0);
		pDev->pConsumedFor = pForIn;
		pDev->pConsumed = pConsumedIn;
	}
	if( iStatus != PHL_PSFS_ERR_FATAL && SyBlobLength(&sOut) > 0 ){
		ph7_int64 nWr;
		StreamSeedPosition(pDev);
		nWr = pDev->pStream->xWrite(pDev->pHandle,SyBlobData(&sOut),
			(ph7_int64)SyBlobLength(&sOut));
		if( nWr > 0 ){
			pDev->iPos += nWr;   /* what reached the device moves the position */
		}
	}
	SyBlobRelease(&sOut);
}
/*
 * Extract a single line from the buffered input.
 */
static sxi32 GetLine(io_private *pDev,ph7_int64 *pLen,const char **pzLine)
{
	const char *zIn,*zEnd,*zPtr;
	zIn = (const char *)SyBlobDataAt(&pDev->sBuffer,pDev->nOfft);
	zEnd = &zIn[SyBlobLength(&pDev->sBuffer)-pDev->nOfft];
	zPtr = zIn;
	while( zIn < zEnd ){
		if( zIn[0] == '\n' ){
			/* Line found */
			zIn++; /* Include the line ending as requested by the PHP specification */
			*pLen = (ph7_int64)(zIn-zPtr);
			*pzLine = zPtr;
			return SXRET_OK;
		}
		zIn++;
	}
	/* No line were found */
	return SXERR_NOTFOUND;
}
/*
 * Read a single line from the underlying IO stream device.
 */
PH7_PRIVATE ph7_int64 StreamReadLine(io_private *pDev,const char **pzData,ph7_int64 nMaxLen)
{
	char zBuf[8192];
	ph7_int64 n;
	sxi32 rc;
	n = 0;
	if( pDev->nOfft >= SyBlobLength(&pDev->sBuffer) ){
		/* Reset the working buffer so that we avoid excessive memory allocation */
		SyBlobReset(&pDev->sBuffer);
		pDev->nOfft = 0;
	}
	if( SyBlobLength(&pDev->sBuffer) > pDev->nOfft ){
		/* Check if there is a line */
		rc = GetLine(pDev,&n,pzData);
		if( rc == SXRET_OK ){
			/* Got line. php caps it at nMaxLen bytes even when the newline
			 * falls later; the remainder (incl. the newline) stays buffered. */
			if( nMaxLen > 0 && n > nMaxLen ){
				n = nMaxLen;
			}
			pDev->nOfft += (sxu32)n;
			return n;
		}
	}
	/* Perform the read operation until a new line is extracted or length
	 * limit is reached.
	 */
	for(;;){
		sxu8 bRefusedBefore = pDev->bFiltErr;
		if( (pDev->bEof && IoPrivateDeviceEndsShort(pDev)) || IoPrivateUwrapAtLatchedEof(pDev) ){
			/* The zip member already said it was spent: php's line reader does not
			 * fill a buffer at end of file, and a read past the last byte of a
			 * member with a bad CRC is a warning. */
			n = 0;
			break;
		}
		if( IoPrivateReadBuffered(pDev) ){
			/* The fill asks what php's buffer has room for, whatever the line's
			 * length limit; it lands in sBuffer itself. */
			n = IoPrivateBufferFill(pDev,0);
			if( n == 0 ){
				pDev->bEof = 1;
			}
			if( n < 1 ){
				break;
			}
		}else{
			/* php fills its read buffer one CHUNK at a time, and
			 * stream_set_chunk_size() is how a script asks for a smaller one. */
			ph7_int64 nAsk = (ph7_int64)sizeof(zBuf);
			if( pDev->nChunk > 0 && (ph7_int64)pDev->nChunk < nAsk ){
				nAsk = (ph7_int64)pDev->nChunk;
			}
			if( nMaxLen > 0 && nMaxLen < nAsk ){
				nAsk = nMaxLen;
			}
			n = IoPrivateDeviceFill(pDev,zBuf,nAsk);
			if( n > 0 && n < nAsk && IoPrivateDeviceEndsShort(pDev) ){
				pDev->bEof = 1;
			}
		}
		if( pDev->bFiltErr && !bRefusedBefore ){
			/* php's line reader fails the call whose fill met a read filter's
			 * refusal. The partial line it had gathered is gone with it: php
			 * copies buffered bytes out as it looks for the line's end. */
			SyBlobReset(&pDev->sBuffer);
			pDev->nOfft = 0;
			return -1;
		}
		if( n == 0 ){
			pDev->bEof = 1;
		}
		if( n < 1 ){
			/* EOF or IO error */
			break;
		}
		if( !IoPrivateReadBuffered(pDev) ){
			/* Append the data just read */
			SyBlobAppend(&pDev->sBuffer,zBuf,(sxu32)n);
		}
		/* Try to extract a line */
		rc = GetLine(pDev,&n,pzData);
		if( rc == SXRET_OK ){
			/* Got one. Cap at nMaxLen (php's length limit); anything past the
			 * cap, newline included, is left buffered for the next read. */
			if( nMaxLen > 0 && n > nMaxLen ){
				n = nMaxLen;
			}
			pDev->nOfft += (sxu32)n;
			return n;
		}
		if( nMaxLen > 0 && (SyBlobLength(&pDev->sBuffer) - pDev->nOfft >= nMaxLen) ){
			/* Cap reached before a newline: return EXACTLY nMaxLen bytes (a prior
			 * sub-cap leftover plus this read can hold more) and keep the
			 * remainder buffered via nOfft for the next read, so we never hand
			 * back more than nMaxLen. The top-of-function check reclaims the
			 * buffer once it is fully consumed. */
			*pzData = (const char *)SyBlobDataAt(&pDev->sBuffer,pDev->nOfft);
			n = nMaxLen;
			pDev->nOfft += (sxu32)nMaxLen;
			return n;
		}
	}
	if( SyBlobLength(&pDev->sBuffer) > pDev->nOfft ){
		/* Read limit reached,return the available data */
		*pzData = (const char *)SyBlobDataAt(&pDev->sBuffer,pDev->nOfft);
		n = SyBlobLength(&pDev->sBuffer) - pDev->nOfft;
		/* Reset the working buffer */
		SyBlobReset(&pDev->sBuffer);
		pDev->nOfft = 0;
	}
	return n;
}
/*
 * Open an IO stream handle.
 * Notes on stream:
 * According to the PHP reference manual.
 * In its simplest definition, a stream is a resource object which exhibits streamable behavior.
 * That is, it can be read from or written to in a linear fashion, and may be able to fseek()
 * to an arbitrary locations within the stream.
 * A wrapper is additional code which tells the stream how to handle specific protocols/encodings.
 * For example, the http wrapper knows how to translate a URL into an HTTP/1.0 request for a file
 * on a remote server.
 * A stream is referenced as: scheme://target
 *   scheme(string) - The name of the wrapper to be used. Examples include: file, http...
 *   If no wrapper is specified, the function default is used (typically file://).
 *   target - Depends on the wrapper used. For filesystem related streams this is typically a path
 *  and filename of the desired file. For network related streams this is typically a hostname, often
 *  with a path appended.
 *
 * Note that PH7 IO streams looks like PHP streams but their implementation differ greately.
 * Please refer to the official documentation for a full discussion.
 * This function return a handle on success. Otherwise null.
 */
/*
 * php's plain-file opener asks open_basedir before it opens anything: a name
 * outside the list is php's warning (naming the call the SCRIPT made, which an
 * inner open of a compress.zlib:// or php://filter learns from the outer one)
 * and a failed open whose reason is EPERM's. Answers 1 when refused.
 */
static int StreamBasedirRefused(ph7_vm *pVm,const ph7_io_stream *pStream,const char *zPath,const char *zCaller)
{
	if( pStream != pVm->pDefStream || SyBlobLength(&pVm->sOpenBasedir) == 0 || pVm->nBasedirOff > 0 ){
		return 0;
	}
#ifdef __WINNT__
	if( zPath[0] == '/' && zPath[1] != 0 && zPath[2] == ':' ){
		/* file://C:/x reaches the device as /C:/x; php names the drive */
		zPath++;
	}
#endif
	if( !PH7_VmBasedirRefused(pVm,zCaller,zPath) ){
		return 0;
	}
	if( pVm->nOpenDepth == 1 ){
		pVm->zOpenErr = "Operation not permitted";
	}
	return 1;
}
PH7_PRIVATE void * PH7_StreamOpenHandle(ph7_vm *pVm,const ph7_io_stream *pStream,const char *zFile,
	int iFlags,int use_include,ph7_value *pResource,int bPushInclude,int *pNew,const char *zCaller)
{
	void *pHandle = 0; /* cc warning */
	SyString sFile;
	ph7_value sDummy;
	int bForInclude = bPushInclude || pVm->bOpenForInclude;
	int bQuiet = pVm->bOpenInner;
	/* an inner open (gzopen()'s file) names no caller of its own: open_basedir's
	 * warning names the outer one, armed before this open re-arms it */
	const char *zBasedirCaller = zCaller ? zCaller
		: (pVm->nOpenDepth > 0 || pVm->bZlibDirect) ? pVm->zOpenCaller : 0;
	int rc;
	pVm->bOpenForInclude = 0;
	pVm->bOpenInner = 0;
	pVm->bUwrapInclude = (sxu8)(bForInclude != 0);
	pVm->bUwrapUsePath = (sxu8)(use_include != 0);
	pVm->bUwrapOpened = 0;
	if( pStream == 0 ){
		/* No such stream device. The armed context describes THIS open and
		 * nothing else, so it is dropped on every exit — a caller that armed one
		 * and returned early must not leave it for the next open to pick up. */
		pVm->pOpenCtx = 0;
		pVm->zOpenMode[0] = 0;
		if( pVm->nOpenDepth < 1 ){
			pVm->zOpenErr = 0;
		}
		return 0;
	}
	/* Arm the reason THIS open would report. php's default for a wrapper that
	 * logs nothing of its own is a flat "operation failed"; only the plain-file
	 * wrapper reports an errno, which is why every other one used to print
	 * whatever errno was left over — `Success` for a failure, among others. An
	 * xOpen body may replace it through PH7_StreamSetOpenError(). */
	if( pVm->nOpenDepth < 1 ){
		pVm->zOpenErr = pStream == pVm->pDefStream ? 0 : "operation failed";
		pVm->zOpenCaller = zCaller;
		pVm->zBasedirTail = 0;
	}
	if( pStream->xOpen == 0 ){
		/* A wrapper with a dir_opener and NOTHING else — glob:// is php's one,
		 * and this is php's sentence for it. Reached before the call, because
		 * the call would be through a null pointer. */
		pVm->pOpenCtx = 0;
		pVm->zOpenMode[0] = 0;
		if( pVm->nOpenDepth < 1 ){
			pVm->zOpenErr = "wrapper does not support stream open";
		}
		return 0;
	}
	/* A wrapper registered with STREAM_IS_URL speaks to the network, and php lets
	 * the configuration turn that off: allow_url_fopen for an ordinary open,
	 * allow_url_include for the one that EXECUTES what comes back — which is off
	 * by default, because including a remote file is the classic RFI. */
	if( PH7_StreamIsUrlWrapper(pStream) ){
		/* php tests BOTH, in this order, and words them differently. Without
		 * allow_url_fopen the wrapper is not FOUND at all -- php's lookup
		 * declines to hand it over, so the caller reports the missing-wrapper
		 * sentence and names the URI -- while allow_url_include, off by default,
		 * refuses only the open that would EXECUTE what came back, and that one
		 * names the wrapper and the directive. */
		/* The sentence names the builtin running, which for gzopen()'s own
		 * open of its file is gzopen() -- the caller the open inherits. */
		SyString sCaller;
		SyStringInitFromBuf(&sCaller,zBasedirCaller ? zBasedirCaller : "",
			zBasedirCaller ? SyStrlen(zBasedirCaller) : 0);
		if( !PH7_VmIniGetBool(pVm,"allow_url_fopen",1) ){
			/* TWO sentences, as php raises them: its own about the directive,
			 * and then the caller's about an open that found no wrapper -- which
			 * is what this open's REASON has to be, since php's lookup is where
			 * the switch lives and a lookup that declines has nothing else to
			 * say. This engine used to raise only the first, leaving the
			 * caller to print whatever reason was armed ("operation failed"). */
			char zMsg[160];
			pVm->pOpenCtx = 0;
			pVm->zOpenMode[0] = 0;
			if( pVm->nOpenDepth < 1 ){
				pVm->zOpenErr = "no suitable wrapper could be found";
			}
			SyBufferFormat(zMsg,sizeof(zMsg),
				"%s:// wrapper is disabled in the server configuration by allow_url_fopen=0",
				pStream->zName);
			if( !bQuiet ){
				PH7_VmThrowError(pVm,zBasedirCaller ? &sCaller : 0,PH7_CTX_WARNING,zMsg);
			}
			return 0;
		}
		if( (bForInclude || pVm->bInUserInclude) && !PH7_VmIniGetBool(pVm,"allow_url_include",0) ){
			char zMsg[160];
			pVm->pOpenCtx = 0;
			pVm->zOpenMode[0] = 0;
			/* Same shape as the allow_url_fopen arm above: php's directive check
			 * lives in the WRAPPER LOOKUP, so the caller's own sentence has to
			 * report an open that found no wrapper. Without this the include
			 * printed the armed default, `operation failed`. */
			if( pVm->nOpenDepth < 1 ){
				pVm->zOpenErr = "no suitable wrapper could be found";
			}
			SyBufferFormat(zMsg,sizeof(zMsg),
				"%s:// wrapper is disabled in the server configuration by allow_url_include=0",
				pStream->zName);
			if( !bQuiet ){
				PH7_VmThrowError(pVm,zBasedirCaller ? &sCaller : 0,PH7_CTX_WARNING,zMsg);
			}
			return 0;
		}
	}
	if( pResource == 0 ){
		/* VM-dependent devices (php://, data://, tcp://, userland wrappers)
		 * reach the VM only through pResource->pVm — their xOpen has no vm
		 * parameter. Callers like file_get_contents pass no resource, so hand
		 * every device a synthesized stack value carrying the VM; xOpen only
		 * reads it during the call, and file:// ignores it. */
		PH7_MemObjInit(pVm,&sDummy);
		pResource = &sDummy;
	}
	SyStringInitFromBuf(&sFile,zFile,SyStrlen(zFile));
	/* Everything from here to the matching decrement is INSIDE an open, so a
	 * wrapper that opens something of its own does not get to rename the
	 * failure its caller will report. */
	pVm->nOpenDepth++;
	if( use_include ){
		if(	/* include_path names DIRECTORIES, so it has nothing to say about a
			 * URL: walking it for a `php://filter/…` one built `<dir>/filter/…`
			 * and reported the whole open as an IO error. The direct arm is the
			 * one that also marks the file as included, which is what
			 * include_once needs. */
			pStream != pVm->pDefStream ||
			sFile.zString[0] == '/' ||
#ifdef __WINNT__
			(sFile.nByte > 2 && sFile.zString[1] == ':' && (sFile.zString[2] == '\\' || sFile.zString[2] == '/') ) ||
#endif
			(sFile.nByte > 1 && sFile.zString[0] == '.' && sFile.zString[1] == '/') ||
			(sFile.nByte > 2 && sFile.zString[0] == '.' && sFile.zString[1] == '.' && sFile.zString[2] == '/') ){
				/*  Open the file directly */
				rc = StreamBasedirRefused(pVm,pStream,zFile,zBasedirCaller) ? SXERR_PERM
					: pStream->xOpen(zFile,iFlags,pResource,&pHandle);
				if( rc == PH7_OK && bPushInclude ){
					/* Mark as included -- under the name the SCRIPT wrote, scheme
					 * included. The lookup handed the wrapper a stripped path, and
					 * pushing THAT made `__FILE__` inside an included phar entry
					 * `x.phar/src/f.php` rather than `phar://x.phar/src/f.php` --
					 * so the `__DIR__ . '/../vendor/autoload.php'` every real stub
					 * writes resolved to a path outside the archive. */
					const char *zPush = sFile.zString;
					sxu32 nPush = sFile.nByte;
					if( zPush == pVm->zOpenUriTail && pVm->zOpenUri != 0 ){
						zPush = pVm->zOpenUri;
						nPush = (sxu32)pVm->nOpenUri;
					}
					if( pVm->bUwrapOpened ){
						/* ...or the name a userland wrapper said it opened */
						zPush = (const char *)SyBlobData(&pVm->sUwrapOpened);
						nPush = SyBlobLength(&pVm->sUwrapOpened);
						pVm->bUwrapOpened = 0;
					}
					PH7_VmPushFilePath(pVm,zPush,nPush,FALSE,pNew);
				}
		}else{
			SyString *pPath;
			SyBlob sWorker;
			int bRefused = 0;
			/* php RESOLVES the name to a file that already EXISTS -- along the
			 * include_path, then beside the executing script -- and opens what it
			 * found; with nothing found it opens the name as written, relative to
			 * the working directory. For a read the walk below comes to the same
			 * thing, but a creating mode opened each candidate for writing and so
			 * created the file in the first directory that would take it --
			 * usually the script's own, php 5.2's answer. */
			const ph7_vfs *pWalkVfs = pVm->pEngine->pVfs;
			int bCreate = (iFlags & (PH7_IO_OPEN_CREATE|PH7_IO_OPEN_EXCL)) != 0 && pWalkVfs && pWalkVfs->xFileExists;
			int bResolved = 0;   /* a creating open found its file: that open is final */
#ifdef __WINNT__
			static const int c = '\\';
#else
			static const int c = '/';
#endif
			/* Init the path builder working buffer */
			SyBlobInit(&sWorker,&pVm->sAllocator);
			/* Build a path from the set of include path */
			SySetResetCursor(&pVm->aPaths);
			rc = SXERR_IO;
			while( SXRET_OK == SySetGetNextEntry(&pVm->aPaths,(void **)&pPath) ){
				/* Build full path */
				SyBlobFormat(&sWorker,"%z%c%z",pPath,c,&sFile);
				/* Append null terminator */
				if( SXRET_OK != SyBlobNullAppend(&sWorker) ){
					continue;
				}
				/* Try to open the file. php RESOLVES the name along the path
				 * first (an include, and fopen()'s USE_PATH alike) and only the
				 * open of what it found asks open_basedir, so a candidate that
				 * is not there is passed over and one that is ends the walk,
				 * refused -- under the resolved name. */
				if( SyBlobLength(&pVm->sOpenBasedir) > 0 && pVm->nBasedirOff == 0
				 && !PH7_VmBasedirAllows(pVm,(const char *)SyBlobData(&sWorker)) ){
					const ph7_vfs *pVfs = pVm->pEngine->pVfs;
					if( pStream == pVm->pDefStream && pVfs && pVfs->xFileExists
					 && pVfs->xFileExists((const char *)SyBlobData(&sWorker)) == PH7_OK ){
						StreamBasedirRefused(pVm,pStream,(const char *)SyBlobData(&sWorker),zBasedirCaller);
						SyBlobReset(&pVm->sBasedirName);
						SyBlobAppend(&pVm->sBasedirName,SyBlobData(&sWorker),SyBlobLength(&sWorker));
						SyBlobNullAppend(&pVm->sBasedirName);
						pVm->zBasedirTail = zFile;
						rc = SXERR_PERM;
						bRefused = 1;
						break;
					}
					SyBlobReset(&sWorker);
					continue;
				}
				if( bCreate ){
					if( pWalkVfs->xFileExists((const char *)SyBlobData(&sWorker)) != PH7_OK ){
						SyBlobReset(&sWorker);
						continue;
					}
					bResolved = 1;
				}
				rc = pStream->xOpen((const char *)SyBlobData(&sWorker),iFlags,pResource,&pHandle);
				if( rc == PH7_OK ){
					if( bPushInclude ){
						/* Mark as included */
						PH7_VmPushFilePath(pVm,(const char *)SyBlobData(&sWorker),SyBlobLength(&sWorker),FALSE,pNew);
					}
					break;
				}
				if( bResolved ){
					break;   /* php opens what it resolved, and only that */
				}
				/* Reset the working buffer */
				SyBlobReset(&sWorker);
				/* Check the next path */
			}
			if( rc != PH7_OK && !bRefused && !bResolved ){
				/* php's LAST RESORT, and the one PHL never had: the directory of
				 * the file that is EXECUTING. `include 'lib.php'` next to the
				 * script has to work whatever directory the script was started
				 * from -- see PH7_VmExecutingDir(). Tried after the include_path
				 * entries, as php tries it. */
				SyString sDir;
				if( bCreate ){
					/* nothing exists to resolve to: the name as written */
					SyBlobReset(&sWorker);
					if( PH7_VmExecutingDir(pVm,&sDir) ){
						SyBlobFormat(&sWorker,"%z%c%z",&sDir,c,&sFile);
						SyBlobNullAppend(&sWorker);
					}
					if( SyBlobLength(&sWorker) > 0
					 && pWalkVfs->xFileExists((const char *)SyBlobData(&sWorker)) == PH7_OK ){
						rc = StreamBasedirRefused(pVm,pStream,(const char *)SyBlobData(&sWorker),zBasedirCaller)
							? SXERR_PERM : pStream->xOpen((const char *)SyBlobData(&sWorker),iFlags,pResource,&pHandle);
					}else{
						rc = StreamBasedirRefused(pVm,pStream,zFile,zBasedirCaller)
							? SXERR_PERM : pStream->xOpen(zFile,iFlags,pResource,&pHandle);
					}
				}else if( PH7_VmExecutingDir(pVm,&sDir) ){
					SyBlobReset(&sWorker);
					SyBlobFormat(&sWorker,"%z%c%z",&sDir,c,&sFile);
					if( SXRET_OK == SyBlobNullAppend(&sWorker) ){
						const ph7_vfs *pVfs = pVm->pEngine->pVfs;
						if( SyBlobLength(&pVm->sOpenBasedir) > 0 && pVm->nBasedirOff == 0
						 && pStream == pVm->pDefStream && pVfs && pVfs->xFileExists
						 && pVfs->xFileExists((const char *)SyBlobData(&sWorker)) != PH7_OK ){
							/* nothing resolved anywhere: php's last attempt opens the
							 * name as WRITTEN, and that is what open_basedir judges */
							rc = StreamBasedirRefused(pVm,pStream,zFile,zBasedirCaller)
								? SXERR_PERM : pStream->xOpen((const char *)SyBlobData(&sWorker),iFlags,pResource,&pHandle);
						}else
						rc = StreamBasedirRefused(pVm,pStream,(const char *)SyBlobData(&sWorker),zBasedirCaller)
							? SXERR_PERM : pStream->xOpen((const char *)SyBlobData(&sWorker),iFlags,pResource,&pHandle);
						if( rc == PH7_OK && bPushInclude ){
							PH7_VmPushFilePath(pVm,(const char *)SyBlobData(&sWorker),
								SyBlobLength(&sWorker),FALSE,pNew);
						}
					}
				}
				if( rc != PH7_OK && rc != SXERR_PERM && !bCreate ){
					/* ...and with nothing resolved anywhere php opens the name as
					 * WRITTEN, relative to the working directory: the "and the
					 * current working directory before failing" of include's
					 * documentation, and fopen()'s USE_PATH alike */
					rc = StreamBasedirRefused(pVm,pStream,zFile,zBasedirCaller) ? SXERR_PERM
						: pStream->xOpen(zFile,iFlags,pResource,&pHandle);
					if( rc == PH7_OK && bPushInclude ){
						PH7_VmPushFilePath(pVm,sFile.zString,sFile.nByte,FALSE,pNew);
					}
				}
			}
			SyBlobRelease(&sWorker);
		}
	}else{
		/* Open the URI direcly */
		rc = StreamBasedirRefused(pVm,pStream,zFile,zBasedirCaller) ? SXERR_PERM
			: pStream->xOpen(zFile,iFlags,pResource,&pHandle);
	}
	pVm->nOpenDepth--;
	/* The armed context describes exactly ONE open — every attempt of the
	 * include-path walk above included — so it is dropped here whether the open
	 * worked or not. A device that wanted it (a userland wrapper) read it while
	 * its xOpen was running. */
	pVm->pOpenCtx = 0;
	pVm->zOpenMode[0] = 0;
	/* An http:// exchange publishes `$http_response_header` into the frame that
	 * called the opener, and it does so whether the open SUCCEEDED or not: a 404
	 * is a failed open with a complete set of headers behind it. Only the
	 * OUTERMOST open publishes -- a php://filter that opened its own resource is
	 * not what the script asked about. */
	if( pVm->nOpenDepth < 1 ){
		PH7_HttpFlushResponseHeaders(pVm);
	}
	if( rc != PH7_OK ){
		/* IO error */
		return 0;
	}
	/* Nothing failed, so nothing is owed a reason: a later warning must not
	 * find this one still armed. An INNER open succeeding says nothing about
	 * the outer one, which may still be on its way to failing. */
	if( pVm->nOpenDepth < 1 ){
		pVm->zOpenErr = 0;
	}
	PH7_VmResourceOpened(pVm,pStream,pHandle);
	/* Return the file handle */
	return pHandle;
}
/* See ph7int.h: the wrapper's own reason for the open in flight. */
PH7_PRIVATE void PH7_StreamSetOpenError(ph7_vm *pVm,const char *zReason)
{
	/* Only the OUTERMOST wrapper's own body may name the failure: an inner
	 * open's wrapper is describing something the caller never asked for. */
	if( pVm->nOpenDepth == 1 ){
		pVm->zOpenErr = zReason;
	}
}
/* See ph7int.h. */
/*
 * Remember the mode STRING an open was asked with. php hands a userland wrapper's
 * stream_open() the caller's own spelling, and only fopen() and SplFileObject have
 * one -- every other opener is C code with a fixed mode, which UwrapOpenSlot spells
 * back from the flag bits. Cleared after each open, exactly like pOpenCtx.
 */
PH7_PRIVATE void PH7_StreamArmOpenMode(ph7_vm *pVm,const char *zMode,int nMode)
{
	int n = nMode;
	if( zMode == 0 || n < 1 ){
		pVm->zOpenMode[0] = 0;
		return;
	}
	if( n > (int)sizeof(pVm->zOpenMode) - 1 ){
		n = (int)sizeof(pVm->zOpenMode) - 1;
	}
	SyMemcpy(zMode,pVm->zOpenMode,(sxu32)n);
	pVm->zOpenMode[n] = 0;
}
/*
 * The mode string the open in flight was asked with, as php's wrappers see it:
 * fopen()/SplFileObject hand over the caller's own spelling. Every other opener
 * is C with a fixed mode, and php's own are the three BINARY spellings --
 * file_get_contents()/file()/readfile()/copy's source and include are "rb",
 * file_put_contents() "wb", and its FILE_APPEND "ab" -- so the flags are spelled
 * back rather than guessed: PHL used to answer "r" for every one of them, so a
 * wrapper was told a WRITE open was a read. Answers the length written.
 */
PH7_PRIVATE int PH7_StreamOpenModeSpelling(ph7_vm *pVm,int iMode,char *zOut,int nOut)
{
	int n = 0;
	if( pVm->zOpenMode[0] ){
		n = (int)SyStrlen(pVm->zOpenMode);
		if( n > nOut - 1 ){
			n = nOut - 1;
		}
		SyMemcpy(pVm->zOpenMode,zOut,(sxu32)n);
		zOut[n] = 0;
		return n;
	}
	if( iMode & PH7_IO_OPEN_APPEND ){
		zOut[n++] = 'a';
	}else if( iMode & PH7_IO_OPEN_EXCL ){
		zOut[n++] = 'x';
	}else if( iMode & PH7_IO_OPEN_TRUNC ){
		zOut[n++] = 'w';
	}else if( iMode & PH7_IO_OPEN_CREATE ){
		zOut[n++] = 'c';
	}else{
		zOut[n++] = 'r';
	}
	if( iMode & PH7_IO_OPEN_RDWR ){
		zOut[n++] = '+';
	}
	if( (iMode & PH7_IO_OPEN_TEXT) == 0 ){
		zOut[n++] = 'b';
	}
	zOut[n] = 0;
	return n;
}
/*
 * The same for a reason the wrapper BUILT in a buffer of its own: the slot keeps
 * a pointer, and a stack buffer is gone by the time the warning reads it, so
 * the text is copied into the VM's own reason buffer first.
 */
PH7_PRIVATE void PH7_StreamSetOpenErrorCopy(ph7_vm *pVm,const char *zReason)
{
	sxu32 n;
	if( pVm->nOpenDepth != 1 ){
		return;
	}
	n = SyStrlen(zReason);
	if( n >= sizeof(pVm->zOpenErrBuf) ){
		n = sizeof(pVm->zOpenErrBuf) - 1;
	}
	SyMemcpy(zReason,pVm->zOpenErrBuf,n);
	pVm->zOpenErrBuf[n] = 0;
	pVm->zOpenErr = pVm->zOpenErrBuf;
}
PH7_PRIVATE void PH7_StreamSetOpenErrorCall(ph7_vm *pVm,const char *zClass,const char *zMethod)
{
	if( pVm->nOpenDepth != 1 ){
		return;
	}
	SyBufferFormat(pVm->zOpenErrBuf,sizeof(pVm->zOpenErrBuf),"\"%s::%s\" call failed",
		zClass ? zClass : "",zMethod);
	pVm->zOpenErr = pVm->zOpenErrBuf;
}
/*
 * Read the whole contents of an open IO stream handle [i.e local file/URL..]
 * Store the read data in the given BLOB (last argument).
 * The read operation is stopped when he hit the EOF or an IO error occurs.
 */
PH7_PRIVATE sxi32 PH7_StreamReadWholeFile(void *pHandle,const ph7_io_stream *pStream,SyBlob *pOut)
{
	ph7_int64 nRead;
	char zBuf[8192]; /* 8K */
	int rc;
	/* Perform the requested operation */
	for(;;){
		nRead = pStream->xRead(pHandle,zBuf,sizeof(zBuf));
		if( nRead < 1 ){
			/* EOF or IO error */
			break;
		}
		/* Append contents */
		rc = SyBlobAppend(pOut,zBuf,(sxu32)nRead);
		if( rc != SXRET_OK ){
			break;
		}
	}
	/* An EMPTY file is read, not failed: php's include of a 0-byte file is a
	 * silent no-op where this answered -1 and the include warned "IO error while
	 * importing". The device's own failure still is one -- it answers a NEGATIVE
	 * count, where end-of-file is 0. */
	return (SyBlobLength(pOut) > 0 || nRead == 0) ? SXRET_OK : -1;
}
/*
 * Close an open IO stream handle [i.e local file/URI..].
 */
PH7_PRIVATE void PH7_StreamCloseHandle(const ph7_io_stream *pStream,void *pHandle)
{
	if( pStream->xClose ){
		pStream->xClose(pHandle);
	}
}
/*
 * string fgetc(resource $handle)
 *  Gets a character from the given file pointer.
 * Parameters
 *  $handle
 *   The file pointer.
 * Return
 *  Returns a string containing a single character read from the file
 *  pointed to by handle. Returns FALSE on EOF.
 * WARNING
 *  This operation is extremely slow.Avoid using it.
 */
PH7_PRIVATE int PH7_builtin_fgetc(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	io_private *pDev;
	int c,n;
	int rc;
	if( nArg < 1 ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Expecting an IO handle");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's two TypeErrors, in place of the legacy warn-and-false. */
	pDev = PH7_StreamHandleArg(pCtx,apArg[0],1,"stream",&rc);
	if( pDev == 0 ){
		return rc;
	}
	if( !StreamHasReader(pDev) ){
		/* No reader: php answers FALSE and says nothing. */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	n = (int)PH7_StreamRead(pDev,(void *)&c,sizeof(char));
	/* IO result */
	if( n < 1 ){
		/* EOF or error,return FALSE */
		StreamReportReadFailure(pCtx,pDev);
		ph7_result_bool(pCtx,0);
	}else{
		/* Return the string holding the character */
		ph7_result_string(pCtx,(const char *)&c,sizeof(char));
	}
	return PH7_OK;
}
/*
 * array|int|false|null fscanf(resource $stream, string $format, mixed &...$vars)
 *  Parse the NEXT LINE of $stream according to $format.
 *
 *  php reads one whole line -- the newline included, which is what makes a
 *  trailing `%s` stop where it does -- and hands it to the same scanner
 *  sscanf() runs, so every rule of that family (the two-pass format read, the
 *  -1 / NULL "nothing converted" answer) is this function's too. The one
 *  answer of its own is FALSE, and it means the STREAM was at its end: a line
 *  that scans to nothing is still NULL or -1, exactly as sscanf's would be.
 */
PH7_PRIVATE int PH7_builtin_fscanf(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zLine,*zFmt;
	io_private *pDev;
	ph7_int64 n;
	int nFmt = 0;
	if( nArg < 2 ){
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Expecting an IO handle");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( !ph7_value_is_resource(apArg[0]) ){
		char zGiven[64];
		return PH7_VmThrowException(pCtx,"TypeError",
			"%s(): Argument #1 ($stream) must be of type resource, %s given",
			ph7_function_name(pCtx),VmValueGivenName(apArg[0],zGiven,sizeof(zGiven)));
	}
	/* ...but a resource whose DEVICE is gone is the one refusal in this family
	 * php words its own way: it names neither the argument nor its position,
	 * and calls the thing a File-Handle. */
	pDev = (io_private *)ph7_value_to_resource(apArg[0]);
	if( IO_PRIVATE_INVALID(pDev) ){
		return PH7_VmThrowException(pCtx,"TypeError",
			"%s(): supplied resource is not a valid File-Handle resource",
			ph7_function_name(pCtx));
	}
	if( !StreamHasReader(pDev) ){
		/* No reader: php answers FALSE and says nothing. */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	n = StreamReadLine(pDev,&zLine,-1);
	if( n < 1 ){
		/* Nothing left in the stream at all -- or a read that FAILED, which
		 * php reports as fgets() does (a write-only handle's EBADF notice). */
		StreamReportReadFailure(pCtx,pDev);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zFmt = ph7_value_to_string(apArg[1],&nFmt);
	return (int)PH7_ScanfRun(pCtx,zLine,(int)n,zFmt,nFmt,&apArg[2],nArg - 2);
}
/*
 * string fgets(resource $handle[,int64 $length ])
 *  Gets line from file pointer.
 * Parameters
 *  $handle
 *   The file pointer.
 * $length
 *  Reading ends when length - 1 bytes have been read, on a newline
 *  (which is included in the return value), or on EOF (whichever comes first).
 *  If no length is specified, it will keep reading from the stream until it reaches
 *  the end of the line.
 * Return
 *  Returns a string of up to length - 1 bytes read from the file pointed to by handle.
 *  If there is no more data to read in the file pointer, then FALSE is returned.
 *  If an error occurs, FALSE is returned.
 */
PH7_PRIVATE int PH7_builtin_fgets(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zLine;
	io_private *pDev;
	ph7_int64 n,nLen;
	int rc;
	if( nArg < 1 ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Expecting an IO handle");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's two TypeErrors, in place of the legacy warn-and-false. */
	pDev = PH7_StreamHandleArg(pCtx,apArg[0],1,"stream",&rc);
	if( pDev == 0 ){
		return rc;
	}
	if( !StreamHasReader(pDev) ){
		/* No reader: php answers FALSE and says nothing. */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	nLen = -1;
	if( nArg > 1 && !ph7_value_is_null(apArg[1]) ){
		/* Maximum data to read. PHP 8 raises a catchable ValueError for a
		 * non-positive length; a NULL (the ?int default) reads the whole line. */
		nLen = ph7_value_to_int64(apArg[1]);
		if( nLen < 1 ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"%s(): Argument #2 ($length) must be greater than 0",
				ph7_function_name(pCtx));
		}
		/* php reads at most length-1 bytes -- one byte is reserved for the
		 * string terminator -- so a length of 1 reads nothing and returns
		 * false at any position, exactly like EOF. */
		nLen -= 1;
		if( nLen == 0 ){
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
	}
	/* Perform the requested operation */
	n = StreamReadLine(pDev,&zLine,nLen);
	if( n < 1 ){
		/* EOF or IO error,return FALSE */
		StreamReportReadFailure(pCtx,pDev);
		ph7_result_bool(pCtx,0);
	}else{
		/* Return the freshly extracted line */
		ph7_result_string(pCtx,zLine,(int)n);
	}
	return PH7_OK;
}
/*
 * string|false stream_get_line(resource $stream, int $length, string $ending = "")
 *  Read a line from a stream, up to $length bytes or the FIRST occurrence of
 *  $ending, whichever comes first. Unlike fgets(), the ending is CONSUMED but
 *  never returned, and it may be any string.
 *  php's window rule (php_stream_get_record), pinned by probe: the ending
 *  counts only when it fits ENTIRELY inside the first $length bytes —
 *  stream_get_line($h,4,"--") over "abc--def" answers "abc-", the raw window,
 *  because the ending straddles its edge — and a capped read consumes no
 *  ending that starts at the boundary. $length 0 means php's 8192 default; at
 *  EOF the remainder is returned as-is, and false only when nothing is left.
 */
PH7_PRIVATE int PH7_builtin_stream_get_line(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	const char *zEnding = "";
	io_private *pDev;
	ph7_int64 nMaxLen;
	int nEndLen = 0;
	sxu32 iScanFrom = 0;
	int bEof = 0;
	sxu8 bRefusedBefore;
	if( nArg < 2 ){
		/* The central arity screen reports this; keep a refusal for a direct call. */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( !ph7_value_is_resource(apArg[0]) ){
		return PH7_VmThrowException(pCtx,"TypeError",
			"stream_get_line(): Argument #1 ($stream) must be of type resource, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven)));
	}
	pDev = (io_private *)ph7_value_to_resource(apArg[0]);
	if( IO_PRIVATE_INVALID(pDev) ){
		/* A closed or foreign resource is php's own TypeError, not a warning. */
		return PH7_VmThrowException(pCtx,"TypeError",
			"stream_get_line(): Argument #1 ($stream) must be an open stream resource");
	}
	if( !StreamHasReader(pDev) ){
		/* No reader: php answers FALSE and says nothing. */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	nMaxLen = ph7_value_to_int64(apArg[1]);
	if( nMaxLen < 0 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"stream_get_line(): Argument #2 ($length) must be greater than or equal to 0");
	}
	if( nMaxLen == 0 ){
		/* php's documented default window */
		nMaxLen = 8192;
	}
	if( nArg > 2 ){
		zEnding = ph7_value_to_string(apArg[2],&nEndLen);
	}
	if( pDev->nOfft >= SyBlobLength(&pDev->sBuffer) ){
		/* Reset the working buffer so that we avoid excessive memory allocation */
		SyBlobReset(&pDev->sBuffer);
		pDev->nOfft = 0;
	}
	/* Fill-and-scan: buffer chunks until the ending fits inside the window,
	 * the window itself fills, or the stream dries up. */
	for(;;){
		const char *zData = (const char *)SyBlobDataAt(&pDev->sBuffer,pDev->nOfft);
		sxu32 nAvail = SyBlobLength(&pDev->sBuffer) - pDev->nOfft;
		sxu32 nWindow = (nMaxLen < (ph7_int64)nAvail) ? (sxu32)nMaxLen : nAvail;
		ph7_int64 n;
		char zBuf[8192];
		if( nEndLen > 0 && (sxu32)nEndLen <= nWindow ){
			/* The ending must END inside the window to count. Resume the scan
			 * where the previous fill left off — a candidate can straddle two
			 * fills, so back up by the ending's length less one. */
			sxu32 i;
			for( i = iScanFrom ; i + (sxu32)nEndLen <= nWindow ; i++ ){
				if( zData[i] == zEnding[0] && SyMemcmp(&zData[i],zEnding,(sxu32)nEndLen) == 0 ){
					pDev->nOfft += i + (sxu32)nEndLen;
					ph7_result_string(pCtx,zData,(int)i);
					return PH7_OK;
				}
			}
			iScanFrom = i;
		}
		if( (ph7_int64)nAvail >= nMaxLen ){
			/* Window full with no ending inside it: hand the window back raw,
			 * anything past it (an ending included) stays buffered. */
			pDev->nOfft += (sxu32)nMaxLen;
			ph7_result_string(pCtx,zData,(int)nMaxLen);
			return PH7_OK;
		}
		if( bEof ){
			/* The fill brought nothing. Only the stream's real END answers the
			 * remainder as-is (false when nothing is left): on a non-blocking
			 * stream "nothing YET" is php's false with the bytes kept buffered,
			 * since a line is never handed out incomplete otherwise. */
			if( !pDev->bEof ){
				ph7_result_bool(pCtx,0);
				return PH7_OK;
			}
			if( nAvail > 0 ){
				pDev->nOfft += nAvail;
				ph7_result_string(pCtx,zData,(int)nAvail);
			}else{
				ph7_result_bool(pCtx,0);
			}
			return PH7_OK;
		}
		bRefusedBefore = pDev->bFiltErr;
		if( IoPrivateReadBuffered(pDev) ){
			/* php fills with the window still held, so its buffer grows */
			n = IoPrivateBufferFill(pDev,(sxu32)nAvail);
		}else{
			n = IoPrivateDeviceFill(pDev,zBuf,(ph7_int64)sizeof(zBuf));
			if( n > 0 && SXRET_OK != SyBlobAppend(&pDev->sBuffer,zBuf,(sxu32)n) ){
				return PH7_ContextMemoryError(pCtx);
			}
		}
		if( pDev->bFiltErr && !bRefusedBefore ){
			/* A fill that met a read filter's refusal fails the call, as
			 * fgets() does; what is buffered waits for the next one. */
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		if( n < 1 ){
			bEof = 1;
			if( n == 0 ){
				pDev->bEof = 1;
			}
			continue;
		}
	}
}
/*
 * string fread(resource $handle,int64 $length)
 *  Binary-safe file read.
 * Parameters
 *  $handle
 *   The file pointer.
 * $length
 *  Up to length number of bytes read.
 * Return
 *  The data readen on success or FALSE on failure.
 */
PH7_PRIVATE int PH7_builtin_fread(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	io_private *pDev;
	ph7_int64 nRead;
	void *pBuf;
	int nLen;
	int rc;
	if( nArg < 1 ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Expecting an IO handle");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's two TypeErrors, in place of the legacy warn-and-false. */
	pDev = PH7_StreamHandleArg(pCtx,apArg[0],1,"stream",&rc);
	if( pDev == 0 ){
		return rc;
	}
	if( !StreamHasReader(pDev) ){
		/* No reader: php answers FALSE and says nothing. */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
        nLen = 4096;
	if( nArg > 1 ){
	  /* PHP 8 raises a catchable ValueError for a non-positive length; the
	   * $length parameter is non-nullable, so a NULL is rejected upstream by
	   * the central type screen (the recorded null-policy divergence). */
	  ph7_int64 nWant = ph7_value_to_int64(apArg[1]);
	  if( nWant < 1 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"%s(): Argument #2 ($length) must be greater than 0",
			ph7_function_name(pCtx));
	  }
	  nLen = (int)nWant;
	  if( nLen < 1 ){
		/* A > INT_MAX length overflowed the int cast; read a single chunk
		 * (StreamRead returns only what the stream holds) instead of
		 * over-allocating -- matching the pre-existing behavior for lengths
		 * that do not fit an int. */
		nLen = 4096;
	  }
        }
	/* Allocate enough buffer */
	pBuf = ph7_context_alloc_chunk(pCtx,(unsigned int)nLen,FALSE,FALSE);
	if( pBuf == 0 ){
		ph7_context_throw_error(pCtx,PH7_CTX_ERR,"PH7 is running out of memory");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	errno = 0;
	nRead = PH7_StreamRead(pDev,pBuf,(ph7_int64)nLen);
	if( nRead < 0 && (errno == EAGAIN || errno == EWOULDBLOCK) ){
		/* Nothing had ARRIVED yet, which is not a failure: php answers "" for a
		 * read that could not proceed and reserves `false` for one that broke.
		 * The question is answered by errno rather than by a per-handle flag —
		 * two handles can share one descriptor (every php://stdin is fd 0), so
		 * a flag on the handle that set the mode answers wrongly for its
		 * siblings, and a genuine EBADF on a non-blocking write-only handle
		 * would come back as "" rather than false. When a TIMEOUT is what
		 * expired, php reports false and sets the metadata's `timed_out`. */
		if( pDev->bHasTimeout && !pDev->bNonBlock ){
			/* A handle in NON-BLOCKING mode is the other case: it answers "" for
			 * a read that found nothing whether or not a timeout is armed, and
			 * every socket now carries `default_socket_timeout`. */
			pDev->bTimedOut = 1;
			ph7_result_bool(pCtx,0);
		}else{
			ph7_result_string(pCtx,"",0);
		}
	}else if( nRead < 0 ){
		/* A real IO error, which is php's other false here. */
		StreamReportReadFailure(pCtx,pDev);
		ph7_result_bool(pCtx,0);
	}else{
		/* Make a copy of the data just read. Zero bytes is EOF, not a failure:
		 * php answers "" for it (php_stream_read returns 0 and the empty string
		 * rides through), where PHL answered FALSE — so the ordinary
		 * `while (!feof($f)) $buf .= fread($f, 8192);` loop ended on a value
		 * that means "the read failed" and a `=== false` guard fired at EOF. */
		ph7_result_string(pCtx,(const char *)pBuf,nRead > 0 ? (int)nRead : 0);
	}
	/* Release the buffer */
	ph7_context_free_chunk(pCtx,pBuf);
	return PH7_OK;
}
/*
 * array fgetcsv(resource $handle [, int $length = 0
 *         [,string $delimiter = ','[,string $enclosure = '"'[,string $escape='\\']]]])
 * Gets line from file pointer and parse for CSV fields.
 * Parameters
 * $handle
 *   The file pointer.
 * $length
 *  Reading ends when length - 1 bytes have been read, on a newline
 *  (which is included in the return value), or on EOF (whichever comes first).
 *  If no length is specified, it will keep reading from the stream until it reaches
 *  the end of the line.
 * $delimiter
 *   Set the field delimiter (one character only).
 * $enclosure
 *   Set the field enclosure character (one character only).
 * $escape
 *   Set the escape character (one character only). Defaults as a backslash (\)
 * Return
 *  Returns a string of up to length - 1 bytes read from the file pointed to by handle.
 *  If there is no more data to read in the file pointer, then FALSE is returned.
 *  If an error occurs, FALSE is returned.
 */
PH7_PRIVATE int PH7_builtin_fgetcsv(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zLine;
	io_private *pDev;
	ph7_int64 n,nLen;
	int delim  = ',';   /* Delimiter */
	int encl   = '"' ;  /* Enclosure */
	int escape = '\\';  /* Escape character */
	int rcArg;   /* the handle screen's; the CSV screens below shadow `rc` */
	if( nArg < 1 ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Expecting an IO handle");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's two TypeErrors, in place of the legacy warn-and-false. */
	pDev = PH7_StreamHandleArg(pCtx,apArg[0],1,"stream",&rcArg);
	if( pDev == 0 ){
		return rcArg;
	}
	if( !StreamHasReader(pDev) ){
		/* No reader: php answers FALSE and says nothing. */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nArg > 2 ){
		/* php validates $separator/$enclosure/$escape BEFORE $length (probed
		 * ordering) and even when the stream is already at EOF. */
		sxi32 rc = PH7_CsvCharArg(pCtx,apArg[2],3,"separator",0,&delim);
		if( rc != PH7_OK ){
			return rc;
		}
		if( nArg > 3 ){
			rc = PH7_CsvCharArg(pCtx,apArg[3],4,"enclosure",0,&encl);
			if( rc != PH7_OK ){
				return rc;
			}
			if( nArg > 4 ){
				rc = PH7_CsvCharArg(pCtx,apArg[4],5,"escape",1,&escape);
				if( rc != PH7_OK ){
					return rc;
				}
			}
		}
	}
	nLen = -1;
	if( nArg > 1 && !ph7_value_is_null(apArg[1]) ){
		/* Maximum data to read. PHP 8 raises a catchable ValueError when the
		 * length is negative or hits PHP_INT_MAX (the valid range is
		 * 0..PHP_INT_MAX-1, where 0/NULL both mean "no limit"). */
		nLen = ph7_value_to_int64(apArg[1]);
		if( nLen < 0 || nLen >= SXI64_HIGH ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"fgetcsv(): Argument #2 ($length) must be between 0 and 9223372036854775806");
		}
		/* 0 means "no limit", which StreamReadLine already treats as unlimited. */
	}
	/* Perform the requested operation */
	n = StreamReadLine(pDev,&zLine,nLen);
	if( n < 1 ){
		/* EOF or IO error,return FALSE */
		StreamReportReadFailure(pCtx,pDev);
		ph7_result_bool(pCtx,0);
	}else{
		ph7_value *pArray;
		SyBlob sRec;
		PH7_CsvScan sScan;
		/* Create our array */
		pArray = ph7_context_new_array(pCtx);
		if( pArray == 0 ){
			ph7_context_throw_error(pCtx,PH7_CTX_ERR,"PH7 is running out of memory");
			ph7_result_null(pCtx);
			return PH7_OK;
		}
		/* A RECORD is not a line: an enclosure that is still open when the line
		 * ends means the value contains the newline and the record continues on
		 * the next one. Parsing a single line and stopping split such a value
		 * across two rows, with the halves quoted wrong. The whole record is
		 * gathered FIRST and parsed once -- the scan below carries its position
		 * across the appends, so a stray quote costs one pass over the file
		 * rather than one per line. */
		SyBlobInit(&sRec,&pCtx->pVm->sAllocator);
		SyBlobAppend(&sRec,(const void *)zLine,(sxu32)n);
		PH7_CsvScanInit(&sScan);
		while( PH7_CsvScanOpen(&sScan,(const char *)SyBlobData(&sRec),
				SyBlobLength(&sRec),delim,encl,escape) ){
			if( SyBlobLength(&sRec) >= (sxu32)SXI32_HIGH ){
				/* The parser measures in int; stop rather than wrap negative. */
				break;
			}
			/* Continuation reads are NOT capped by $length: php's limit applies
			 * to the first read of the record, and reusing it here ended the
			 * record on a chunk boundary in the middle of a quoted value. */
			n = StreamReadLine(pDev,&zLine,0);
			if( n < 1 ){
				/* EOF inside the enclosure: php answers what it has. */
				break;
			}
			SyBlobAppend(&sRec,(const void *)zLine,(sxu32)n);
		}
		PH7_ProcessCsv(pArray,(const char *)SyBlobData(&sRec),
			(int)SyBlobLength(&sRec),delim,encl,escape,0);
		SyBlobRelease(&sRec);
		/* Return the freshly created array  */
		ph7_result_value(pCtx,pArray);
	}
	return PH7_OK;
}
/*
 * string readdir(resource $dir_handle)
 *   Read entry from directory handle.
 * Parameter
 *  $dir_handle
 *   The directory handle resource previously opened with opendir().
 * Return
 *  Returns the filename on success or FALSE on failure.
 */
PH7_PRIVATE int PH7_builtin_readdir(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const ph7_io_stream *pStream;
	io_private *pDev;
	int rc;
	pDev = StreamDirArg(pCtx,nArg,apArg,&rc);
	if( pDev == 0 ){
		return rc;
	}
	/* Point to the target IO stream device */
	pStream = pDev->pStream;
	if( pStream == 0 || pStream->xReadDir == 0 ){
		/* No entries to give: php's readdir() answers FALSE in silence. */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	ph7_result_bool(pCtx,0);
	/* Perform the requested operation */
	rc = pStream->xReadDir(pDev->pHandle,pCtx);
	if( rc != PH7_OK ){
		/* Return FALSE */
		ph7_result_bool(pCtx,0);
	}else{
		/* php's directory stream moves by one record per entry it PRODUCED --
		 * the read that finds the end moves nothing -- and that product is the
		 * only thing ftell() on a directory handle reports. */
		pDev->iPos += PHL_DIR_RECORD;
	}
	return PH7_OK;
}
/*
 * void rewinddir(resource $dir_handle)
 *   Rewind directory handle.
 * Parameter
 *  $dir_handle
 *   The directory handle resource previously opened with opendir().
 * Return
 *  FALSE on failure.
 */
PH7_PRIVATE int PH7_builtin_rewinddir(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const ph7_io_stream *pStream;
	io_private *pDev;
	int rc;
	pDev = StreamDirArg(pCtx,nArg,apArg,&rc);
	if( pDev == 0 ){
		return rc;
	}
	/* Point to the target IO stream device */
	pStream = pDev->pStream;
	if( pStream == 0 || pStream->xRewindDir == 0 ){
		/* Nothing to rewind, and php says nothing about it. */
		return PH7_OK;
	}
	/* Perform the requested operation */
	pStream->xRewindDir(pDev->pHandle);
	return PH7_OK;
 }
/* Forward declaration */
static void ReleaseIOPrivate(ph7_context *pCtx,io_private *pDev);
/*
 * void closedir(resource $dir_handle)
 *   Close directory handle.
 * Parameter
 *  $dir_handle
 *   The directory handle resource previously opened with opendir().
 * Return
 *  FALSE on failure.
 */
PH7_PRIVATE int PH7_builtin_closedir(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const ph7_io_stream *pStream;
	io_private *pDev;
	int rc;
	pDev = StreamDirArg(pCtx,nArg,apArg,&rc);
	if( pDev == 0 ){
		return rc;
	}
	/* Point to the target IO stream device */
	pStream = pDev->pStream;
	if( pStream == 0 || pStream->xCloseDir == 0 ){
		/* Nothing to close, and php says nothing about it. */
		return PH7_OK;
	}
	/* Perform the requested operation */
	PH7_StreamFilterReleaseChains(pDev);
	pStream->xCloseDir(pDev->pHandle);
	/* Keep the handle alive but flag it closed (php: gettype()=='resource (closed)') */
	MarkIOPrivateClosed(pDev);
	if( pCtx->pVm->pLastDir == (void *)pDev ){
		/* php's fallback is the last opened stream, not the last LIVE one: once
		 * it is closed, readdir() with no argument is "No resource supplied".
		 * Its hold goes with it; the caller's own value still names it. */
		pCtx->pVm->pLastDir = 0;
		PH7_StreamValueUnref((void *)pDev);
	}
	return PH7_OK;
 }
/*
 * php's scandir() body reports a failed open TWICE: the opener's own warning, and
 * then `scandir(): (errno 2): No such file or directory` from the errno it left
 * behind -- whatever that errno is, so a wrapper's refusal reads a stale one. The
 * prelude scandir() drives opendir() for its open, so the line is raised here,
 * for the scandir frame only; opendir() and dir() say it once.
 */
static void OpenDirScandirErrno(ph7_context *pCtx,int iErr)
{
	char zFn[64];
	const char *zName = PH7_CtxDiagFuncName(pCtx,zFn,(int)sizeof(zFn));
	if( zName == 0 || SyStrncmp(zName,"scandir",sizeof("scandir")-1) != 0
	 || zName[sizeof("scandir")-1] != 0 ){
		return;
	}
	PH7_VmThrowWarningFmt(pCtx->pVm,"scandir(): (errno %d): %s",iErr,VfsStrerror(iErr));
}
/*
 * resource opendir(string $path[,resource $context])
 *  Open directory handle.
 * Parameters
 * $path
 *   The directory path that is to be opened.
 * $context
 *   A context stream resource.
 * Return
 *  A directory handle resource on success,or FALSE on failure.
 */
PH7_PRIVATE int PH7_builtin_opendir(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_stream_ctx *pDirCtx;
	const ph7_io_stream *pStream;
	const char *zPath,*zAsked;
	io_private *pDev;
	int iLen,rc,iErr = 0,bThrew = 0,bBasedir = 0;
	if( nArg < 1 || !ph7_value_is_string(apArg[0]) ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Expecting a directory path");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php refuses a resource that is not a stream-context, and hands the one it
	 * resolved to a userland wrapper's dir_opendir() as `$context`: the default
	 * context when none was given -- except to scandir(), which passes its own
	 * argument along and so hands over NULL. */
	{
		char zFn[64];
		const char *zName = PH7_CtxDiagFuncName(pCtx,zFn,(int)sizeof(zFn));
		int bScandir = zName != 0 && SyStrncmp(zName,"scandir",sizeof("scandir")-1) == 0
			&& zName[sizeof("scandir")-1] == 0;
		pDirCtx = PH7_StreamCtxFromArg(pCtx,nArg,apArg,1,"$context",bScandir,&bThrew);
	}
	if( bThrew ){
		return PH7_OK;
	}
	/* Extract the target path */
	zPath  = ph7_value_to_string(apArg[0],&iLen);
	if( iLen < 1 ){
		/* php answers FALSE for an empty directory name and says nothing about
		 * it -- the ValueError its file openers raise is not this door's. */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php names the path AS WRITTEN in every diagnostic below, scheme included,
	 * and the device lookup advances zPath past that scheme. */
	zAsked = zPath;
	/* Try to extract a stream */
	pStream = PH7_VfsStreamDeviceOrFile(pCtx,&zPath,iLen);
	if( pStream == 0 ){
		VfsThrowNoDeviceWarning(pCtx,zPath,TRUE);
		OpenDirScandirErrno(pCtx,errno);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( pStream->xOpenDir == 0 ){
		/* php words a wrapper with no directory opener as an ordinary failed
		 * open whose reason is `not implemented` -- the same sentence a missing
		 * directory gets, so a caller's error handling does not have to know
		 * that this one is about the WRAPPER. */
		char zFn[64];
		PH7_VmThrowWarningFmt(pCtx->pVm,"%s(%s): Failed to open directory: not implemented",
			PH7_CtxDiagFuncName(pCtx,zFn,(int)sizeof(zFn)),zAsked);
		OpenDirScandirErrno(pCtx,errno);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Allocate a new IO private instance */
	pDev = (io_private *)ph7_context_alloc_chunk(pCtx,sizeof(io_private),TRUE,FALSE);
	if( pDev == 0 ){
		ph7_context_throw_error(pCtx,PH7_CTX_ERR,"PH7 is running out of memory");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Initialize the structure */
	InitIOPrivate(pCtx->pVm,pStream,pDev);
	/* Open the target directory. A device reaches the VM only through this
	 * argument -- its xOpenDir has no vm parameter -- and glob:// needs one to
	 * walk the filesystem and hold what it finds, so a caller that passed no
	 * context hands over a synthesized stack value carrying the VM, exactly as
	 * PH7_StreamOpenHandle() does for the byte-stream openers. */
	{
		ph7_value sDummy;
		ph7_value *pRes = nArg > 1 ? apArg[1] : 0;
		if( pRes == 0 ){
			PH7_MemObjInit(pCtx->pVm,&sDummy);
			pRes = &sDummy;
		}
		pCtx->pVm->zDirOpenErr = 0;
		if( pStream == pCtx->pVm->pDefStream && PH7_VfsBasedirRefused(pCtx,zPath) ){
			/* open_basedir: php's plain-files opener refuses before it looks */
			rc = -1;
			iErr = EPERM;
			pCtx->pVm->zDirOpenErr = "Operation not permitted";
			bBasedir = 1;
		}else{
			PH7_StreamCtxArm(pCtx->pVm,pDirCtx);
			rc = pStream->xOpenDir(zPath,pRes,&pDev->pHandle);
			iErr = errno;
			pCtx->pVm->pOpenCtx = 0;
		}
		if( pRes == &sDummy ){
			PH7_MemObjRelease(&sDummy);
		}
	}
	if( rc != PH7_OK ){
		/* IO error: php WARNS here — `opendir(/nope): Failed to open directory: No
		 * such file or directory` — and PHL returned FALSE in silence. The message
		 * names the ACTIVE function, which is how dir() gets php's `dir(...)`
		 * wording out of the same call.
		 *
		 * A userland wrapper's refusal is not an errno: php names the METHOD it
		 * called and whether the wrapper has one at all, the same way a failed
		 * stream_open() is reported. */
		char zWhy[160];
		char zFn[64];
		/* ...unless dir_opendir() THREW: php shows no wrapper error while an
		 * exception is pending, though scandir()'s own errno warning after it
		 * is not a wrapper error and still comes out. */
		int bQuiet = PH7_CALLBACK_UNWOUND(pCtx->pVm->nBoundaryRc);
		const char *zReason = pCtx->pVm->zDirOpenErr ? pCtx->pVm->zDirOpenErr
			: PH7_StreamUserDirReason(pCtx->pVm,pStream,zWhy,(int)sizeof(zWhy))
			? zWhy : VfsStrerror(iErr);
#ifdef __WINNT__
		if( pStream == &sWinFileStream && !bBasedir && !bQuiet ){
			/* php's plain-files opener on Windows warns with the system's own
			 * reason first, and only then fails the way every platform does. */
			char zSys[256];
			unsigned long nCode = PH7_WinOpenDirReason(zSys,(int)sizeof(zSys));
			if( nCode ){
				PH7_VmThrowWarningFmt(pCtx->pVm,"%s(%s): %s (code: %lu)",
					PH7_CtxDiagFuncName(pCtx,zFn,(int)sizeof(zFn)),zAsked,zSys,nCode);
			}
		}
#else
		(void)bBasedir;   /* only Windows has a system reason to skip */
#endif
		/* php names scandir() here, not the opendir() this engine writes its body
		 * in terms of -- see PH7_CtxDiagFuncName. dir() reaches this door as a host
		 * builtin of its own and keeps its own name either way. */
		if( !bQuiet ){
			PH7_VmThrowWarningFmt(pCtx->pVm,"%s(%s): Failed to open directory: %s",
				PH7_CtxDiagFuncName(pCtx,zFn,(int)sizeof(zFn)),zAsked,zReason);
		}
		OpenDirScandirErrno(pCtx,iErr);
		ReleaseIOPrivate(pCtx,pDev);
		ph7_result_bool(pCtx,0);
	}else{
		/* php's directory handles carry a mode and NO uri, and name their own
		 * ops `dir` rather than the byte-stream STDIO. */
		SetIOPrivateOpenedAs(pDev,0,0,"r",1);
		pDev->bDir = 1;
		/* php remembers this one as the "last opened directory stream", which is
		 * what readdir()/rewinddir()/closedir() reach for when they are given
		 * null. Only opendir() sets it; dir() goes through here too. */
		/* ...and HOLDS it, as php's default_dir does (GC_ADDREF): the
		 * previous one is let go, which may be what closes it. */
		{
			void *pOld = pCtx->pVm->pLastDir;
			PH7_StreamValueRef(pDev);
			pCtx->pVm->pLastDir = (void *)pDev;
			if( pOld ){
				PH7_StreamValueUnref(pOld);
			}
		}
		PH7_StreamShutdownWatch(pCtx->pVm,pDev);
		/* Return the handle as a resource */
		ph7_result_resource(pCtx,pDev);
	}
	return PH7_OK;
}
/*
 * `dir(string $directory, $context = null): Directory|false`
 *
 * php's own dir() opens the stream and fills the object itself, which is why its
 * class needs no constructor. The open goes through the engine's opendir builtin
 * with THIS context, so the failure warning names `dir(...)` exactly as php's
 * does; a failed open is FALSE, where the chunk's version handed back a Directory
 * whose handle was `false`.
 */
PH7_PRIVATE int PH7_builtin_dir(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pObj;
	ph7_class *pClass;
	ph7_value *pRet;
	int rc;
	rc = PH7_builtin_opendir(pCtx,nArg,apArg);
	if( rc != PH7_OK ){
		return rc;
	}
	pRet = pCtx->pRet;
	if( pRet == 0 || (pRet->iFlags & MEMOBJ_RES) == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pClass = PH7_VmExtractClass(pCtx->pVm,"Directory",sizeof("Directory")-1,FALSE,0);
	pObj = pClass ? PH7_NewClassInstance(pCtx->pVm,pClass) : 0;
	if( pObj == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's order: the path first, then the handle (var_dump shows both). */
	{
		int nPath = 0;
		const char *zPath = nArg > 0 ? ph7_value_to_string(apArg[0],&nPath) : "";
		PH7_NativeSetAttrStr(pCtx->pVm,pObj,"path",zPath,nPath);
	}
	PH7_NativeSetProp(pCtx->pVm,pObj,"handle",sizeof("handle")-1,pRet);
	PH7_NativeResultObject(pCtx,pObj);
	return PH7_OK;
}
/*
 * USE_PATH for a name the include_path may hold behind a stream WRAPPER entry
 * (`set_include_path('.:test://GLOBALS')`): php's php_resolve_path() asks each
 * wrapper entry's url_stat() quietly on `<entry>/<name>`, and the open is then
 * of the URL that answered, through its own wrapper -- where walking the path
 * with the file device built `test://GLOBALS/name` and failed on it. Answers 1
 * with *ppStream and *pzFile swapped (the URL lives in a context scalar, freed
 * with the call), 0 to open as before, or the status of a url_stat() that threw.
 */
static sxi32 StreamUsePathWrapper(ph7_context *pCtx,const ph7_io_stream **ppStream,const char **pzFile)
{
	ph7_vm *pVm = pCtx->pVm;
	const char *zFile = *pzFile;
	int nFile = (int)SyStrlen(zFile);
	const ph7_io_stream *pNew;
	ph7_value *pUrl;
	const char *zUrl;
	SyBlob sUrl;
	sxi32 rc;
	if( *ppStream != pVm->pDefStream || nFile < 1 || PH7_VfsPathIsAbsolute(zFile,nFile)
	 || PH7_VmUrlSchemeLen(zFile,nFile) > 0
	 || (zFile[0] == '.' && (zFile[1] == '/' || (zFile[1] == '.' && zFile[2] == '/'))) ){
		return 0;
	}
	SyBlobInit(&sUrl,&pVm->sAllocator);
	rc = PH7_VmIncludeWrapperResolve(pCtx,zFile,nFile,&sUrl,0);
	if( rc != 1 ){
		SyBlobRelease(&sUrl);
		return rc == 2 ? 0 : rc;
	}
	pUrl = ph7_context_new_scalar(pCtx);
	if( pUrl == 0 ){
		SyBlobRelease(&sUrl);
		return 0;
	}
	ph7_value_string(pUrl,(const char *)SyBlobData(&sUrl),(int)SyBlobLength(&sUrl));
	SyBlobRelease(&sUrl);
	zUrl = ph7_value_to_string(pUrl,0);
	pNew = PH7_VfsStreamDeviceOrFile(pCtx,&zUrl,(int)SyStrlen(zUrl));
	if( pNew == 0 ){
		return 0;
	}
	*ppStream = pNew;
	*pzFile = zUrl;
	return 1;
}
/*
 * int readfile(string $filename[,bool $use_include_path = false [,resource $context ]])
 *  Reads a file and writes it to the output buffer.
 * Parameters
 *  $filename
 *   The filename being read.
 *  $use_include_path
 *   You can use the optional second parameter and set it to
 *   TRUE, if you want to search for the file in the include_path, too.
 *  $context
 *   A context stream resource.
 * Return
 *  The number of bytes read from the file on success or FALSE on failure.
 */
/*
 * A path parameter php declares `string`: in its weak mode a bool, int or float
 * is converted (false is "", which the empty-path ValueError then answers), and
 * only what cannot be converted is refused. TRUE when pArg holds a string now.
 */
static int VmPathArgString(ph7_value *pArg)
{
	if( ph7_value_is_string(pArg) ){
		return 1;
	}
	if( pArg->iFlags & (MEMOBJ_INT|MEMOBJ_REAL|MEMOBJ_BOOL) ){
		PH7_MemObjToString(pArg);
		return ph7_value_is_string(pArg);
	}
	return 0;
}
/*
 * php's IO failures are E_WARNINGs naming the function, the path and the system reason:
 *   file_get_contents(/nope): Failed to open stream: No such file or directory
 * PH7 raised an E_ERROR reading "func(): IO error while opening '/nope'" for every one of
 * them -- wrong severity, wrong text, and no reason. errno still holds the failing
 * syscall's code at this point (a successful call never clears it), which is where the
 * trailing reason comes from.
 */
PH7_PRIVATE int PH7_builtin_readfile(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int use_include  = FALSE;
	const ph7_io_stream *pStream;
	ph7_int64 n,nRead;
	const char *zFile;
	char zBuf[8192];
	void *pHandle;
	phl_stream_ctx *pCtxRes;
	int rc,nLen,bThrew = 0;
	if( nArg < 1 || !VmPathArgString(apArg[0]) ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Expecting a file path");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the file path */
	zFile = ph7_value_to_string(apArg[0],&nLen);
	if( PH7_VfsEmptyPathRefused(pCtx,nLen) ){
		return PH7_OK;
	}
	/* Point to the target IO stream device */
	pStream = PH7_VfsStreamDeviceOrFile(pCtx,&zFile,nLen);
	if( pStream == 0 ){
		VfsThrowNoDeviceWarning(pCtx,zFile,FALSE);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nArg > 1 ){
		use_include = ph7_value_to_bool(apArg[1]);
	}
	/* php's `?resource $context`: a resource that is not a stream-context is
	 * refused, and NULL means the DEFAULT context — never "no context at all".
	 * The armed one describes exactly this open. */
	pCtxRes = PH7_StreamCtxFromArg(pCtx,nArg,apArg,2,"$context",0,&bThrew);
	if( bThrew ){
		return PH7_OK;
	}
	if( use_include ){
		sxi32 rcUse = StreamUsePathWrapper(pCtx,&pStream,&zFile);
		if( rcUse == 1 ){
			use_include = FALSE;
		}else if( rcUse != 0 ){
			return rcUse;
		}
	}
	PH7_StreamCtxArm(pCtx->pVm,pCtxRes);
	/* Try to open the file in read-only mode */
	pHandle = PH7_StreamOpenHandle(pCtx->pVm,pStream,zFile,PH7_IO_OPEN_RDONLY,
		use_include,nArg > 2 ? apArg[2] : 0,FALSE,0,ph7_function_name(pCtx));
	if( pHandle == 0 ){
		VfsThrowOpenWarning(pCtx,zFile);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	nRead = 0;
	for(;;){
		errno = 0;
		n = pStream->xRead(pHandle,zBuf,sizeof(zBuf));
		if( n < 0 && PH7_VfsRawReadFailed(pCtx,pStream,(ph7_int64)sizeof(zBuf),errno) && nRead == 0 ){
			/* php's passthru answers the failed read's -1 when nothing came first */
			nRead = -1;
		}
		if( n < 1 ){
			/* EOF or IO error,break immediately */
			break;
		}
		/* Output data */
		rc = ph7_context_output(pCtx,zBuf,(int)n);
		if( rc == PH7_ABORT ){
			break;
		}
		/* Increment counter */
		nRead += n;
	}
	/* Close the stream */
	PH7_StreamCloseHandle(pStream,pHandle);
	/* Total number of bytes readen */
	ph7_result_int64(pCtx,nRead);
	return PH7_OK;
}
/*
 * string file_get_contents(string $filename[,bool $use_include_path = false
 *         [, resource $context [, int $offset = -1 [, int $maxlen ]]]])
 *  Reads entire file into a string.
 * Parameters
 *  $filename
 *   The filename being read.
 *  $use_include_path
 *   You can use the optional second parameter and set it to
 *   TRUE, if you want to search for the file in the include_path, too.
 *  $context
 *   A context stream resource.
 *  $offset
 *   The offset where the reading starts on the original stream.
 *  $maxlen
 *    Maximum length of data read. The default is to read until end of file
 *    is reached. Note that this parameter is applied to the stream processed by the filters.
 * Return
 *   The function returns the read data or FALSE on failure.
 */
PH7_PRIVATE int PH7_builtin_file_get_contents(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const ph7_io_stream *pStream;
	ph7_int64 n,nRead,nMaxlen;
	int use_include  = FALSE;
	const char *zFile;
	char zBuf[8192];
	void *pHandle;
	phl_stream_ctx *pCtxRes;
	int nLen,bThrew = 0;

	if( nArg < 1 || !VmPathArgString(apArg[0]) ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Expecting a file path");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the file path */
	zFile = ph7_value_to_string(apArg[0],&nLen);
	if( PH7_VfsEmptyPathRefused(pCtx,nLen) ){
		return PH7_OK;
	}
	/* PHP 8 validates $length (arg #5) up front, before the wrapper is resolved
	 * or the file opened, so a negative length raises its catchable ValueError
	 * even for a bad wrapper or a missing file; a NULL (the ?int default) reads
	 * the whole file. */
	if( nArg > 4 && !ph7_value_is_null(apArg[4]) ){
		if( ph7_value_to_int64(apArg[4]) < 0 ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"file_get_contents(): Argument #5 ($length) must be greater than or equal to 0");
		}
	}
	/* Point to the target IO stream device */
	pStream = PH7_VfsStreamDeviceOrFile(pCtx,&zFile,nLen);
	if( pStream == 0 ){
		VfsThrowNoDeviceWarning(pCtx,zFile,FALSE);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	nMaxlen = -1;
	if( nArg > 1 ){
		use_include = ph7_value_to_bool(apArg[1]);
	}
	/* php's `?resource $context`: a resource that is not a stream-context is
	 * refused, and NULL means the DEFAULT context — never "no context at all".
	 * The armed one describes exactly this open. */
	pCtxRes = PH7_StreamCtxFromArg(pCtx,nArg,apArg,2,"$context",0,&bThrew);
	if( bThrew ){
		return PH7_OK;
	}
	if( use_include ){
		sxi32 rcUse = StreamUsePathWrapper(pCtx,&pStream,&zFile);
		if( rcUse == 1 ){
			use_include = FALSE;
		}else if( rcUse != 0 ){
			return rcUse;
		}
	}
	PH7_StreamCtxArm(pCtx->pVm,pCtxRes);
	/* Try to open the file in read-only mode */
	pHandle = PH7_StreamOpenHandle(pCtx->pVm,pStream,zFile,PH7_IO_OPEN_RDONLY,use_include,nArg > 2 ? apArg[2] : 0,FALSE,0,ph7_function_name(pCtx));
	if( pHandle == 0 ){
		VfsThrowOpenWarning(pCtx,zFile);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nArg > 3 ){
		/* Extract the offset */
		n = ph7_value_to_int64(apArg[3]);
		if( n != 0 && pStream->xSeek ){
			/* php seeks from the START for a positive offset and from the END for
			 * a negative one (the last -n bytes), and a seek that fails is its
			 * warning and false. A negative offset read the whole file here. */
			if( pStream->xSeek(pHandle,n,n > 0 ? 0 /*SEEK_SET*/ : 2 /*SEEK_END*/) != PH7_OK ){
				ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
					"Failed to seek to position %qd in the stream",n);
				PH7_StreamCloseHandle(pStream,pHandle);
				ph7_result_bool(pCtx,0);
				return PH7_OK;
			}
		}
		if( nArg > 4 && !ph7_value_is_null(apArg[4]) ){
			/* Maximum data to read. An explicit 0 reads nothing (php returns
			 * ""); only an omitted or NULL length keeps the -1 "whole file"
			 * sentinel, so NULL must not collapse to 0 here. */
			nMaxlen = ph7_value_to_int64(apArg[4]);
		}
	}
	/* Perform the requested operation. nMaxlen: -1 = whole file, 0 = read
	 * nothing, >0 = at most that many bytes. The nMaxlen==0 case falls straight
	 * through to the empty-string result below. */
	nRead = 0;
	if( (nMaxlen < 0 || nMaxlen >= 4*8192) && IoPrivateIsUwrap(pStream) ){
		/* php sizes a whole-stream read by the stream's stat first, and a
		 * userland wrapper sees the stream_stat() call. */
		ph7_int64 aVal[13];
		(void)UwrapStreamStat(pStream,pHandle,aVal);
	}
	while( nMaxlen != 0 ){
		/* Cap the chunk to the bytes STILL wanted (nMaxlen - nRead), not to the
		 * whole nMaxlen: with a limit above the buffer size the final chunk would
		 * otherwise overshoot and append past $length. A userland wrapper is the
		 * exception: php reads it through its buffer, so it is always asked for
		 * a whole chunk and what the length leaves over is never handed out --
		 * and below four chunks php asks whether it is at the end before every
		 * read (_php_stream_copy_to_mem). */
		ph7_int64 nAsk = (ph7_int64)sizeof(zBuf);
		int bUser = IoPrivateIsUwrap(pStream);
		if( bUser && nMaxlen > 0 && nMaxlen < 4*8192 && UwrapStreamAtEof(pStream,pHandle) > 0 ){
			break;
		}
		if( !bUser && nMaxlen > 0 && (nMaxlen - nRead) < nAsk ){
			nAsk = nMaxlen - nRead;
		}
		errno = 0;
		n = pStream->xRead(pHandle,zBuf,nAsk);
		if( bUser && nMaxlen > 0 && n > nMaxlen - nRead ){
			n = nMaxlen - nRead;
		}
		if( n < 0 ){
			/* php reads the whole file in ONE request and names its size: the
			 * $length asked for, else what the file holds past the offset plus
			 * its 8K step (_php_stream_copy_to_mem), else the step alone */
			ph7_int64 nWhole = nMaxlen > 0 ? nMaxlen - nRead : 8192;
			if( nMaxlen < 0 && nRead == 0 ){
				const ph7_vfs *pVfs = pCtx->pVm->pEngine->pVfs;
				ph7_int64 nSize = (pVfs && pVfs->xFileSize) ? pVfs->xFileSize(zFile) : -1;
				ph7_int64 nPos = (nArg > 3 && ph7_value_to_int64(apArg[3]) > 0) ? ph7_value_to_int64(apArg[3]) : 0;
				if( nSize > 0 ){
					nWhole = (nSize > nPos ? nSize - nPos : 0) + 8192;
				}
			}
			(void)PH7_VfsRawReadFailed(pCtx,pStream,nWhole,errno);
		}
		if( n < 1 ){
			/* EOF or IO error,break immediately */
			break;
		}
		/* Append data */
		ph7_result_string(pCtx,zBuf,(int)n);
		/* Increment read counter */
		nRead += n;
		if( nMaxlen > 0 && nRead >= nMaxlen ){
			/* Read limit reached */
			break;
		}
	}
	/* Close the stream */
	PH7_StreamCloseHandle(pStream,pHandle);
	/* A successfully opened but empty file yields "" in php (FALSE is only for an
	 * open failure, handled above); the read loop never set a string result, so
	 * force an empty string rather than leaving a null/FALSE result. */
	if( ph7_context_result_buf_length(pCtx) < 1 ){
		ph7_result_string(pCtx,"",0);
	}
	return PH7_OK;
}
/*
 * array|false get_meta_tags(string $filename,bool $use_include_path = false)
 *
 * php's own tokenizer (ext/standard/file.c, php_next_meta_token) and its state
 * machine, over the whole content read up front. It is not an HTML parser and
 * its answers are its quirks, so they are kept:
 *  - a NUL byte between tokens ends the walk, while one that ends a NAME is
 *    pushed back and read as an "other" token, after which the walk goes on;
 *  - a quoted value stops at its quote OR at `<`/`>` (pushed back), so `"x>y"`
 *    is `x`; reading past the end hands back EOF (-1), which a string token
 *    stores as a 0xFF byte;
 *  - a token is cut at 8192 bytes; `isalnum()` is the C locale's, so a byte
 *    above 127 ends a bare name;
 *  - `</head>` stops it; a name is lower-cased with `.\+*?[^]$() ` turned
 *    into `_`, and a numeric one becomes an integer key, as add_assoc_string()
 *    makes it.
 */
#define META_BUFSIZE 8192
enum { META_EOF = 0, META_OPENTAG, META_CLOSETAG, META_SLASH, META_EQUAL, META_SPACE,
	META_ID, META_STRING, META_OTHER };
typedef struct meta_state meta_state;
struct meta_state {
	const unsigned char *z;
	sxu32 n,i;
	int bEof;       /* a read went past the end: php_stream_eof() */
	int ulc,lc;     /* the pushed-back character */
	int bInMeta;
	char zTok[META_BUFSIZE + 1];
	int nTok;
	int bTok;       /* zTok holds token data (php's md.token_data != NULL) */
};
static int MetaGetc(meta_state *p)
{
	if( p->i < p->n ){
		return p->z[p->i++];
	}
	p->bEof = 1;
	return -1;
}
#define META_ALPHA(c) (((c) >= 'a' && (c) <= 'z') || ((c) >= 'A' && (c) <= 'Z'))
#define META_ALNUM(c) (META_ALPHA(c) || ((c) >= '0' && (c) <= '9'))
static int MetaNextToken(meta_state *p)
{
	int ch = 0,compliment;
	p->bTok = 0;
	while( p->ulc || (!p->bEof && (ch = MetaGetc(p)) != 0) ){
		if( p->bEof ){
			break;
		}
		if( p->ulc ){
			ch = p->lc;
			p->ulc = 0;
		}
		switch( ch ){
		case '<': return META_OPENTAG;
		case '>': return META_CLOSETAG;
		case '=': return META_EQUAL;
		case '/': return META_SLASH;
		case '\'':
		case '"':
			compliment = ch;
			p->nTok = 0;
			while( !p->bEof && (ch = MetaGetc(p)) != 0 && ch != compliment && ch != '<' && ch != '>' ){
				p->zTok[p->nTok++] = (char)ch;
				if( p->nTok == META_BUFSIZE ){
					break;
				}
			}
			if( ch == '<' || ch == '>' ){
				/* was just an apostrophe */
				p->ulc = 1;
				p->lc = ch;
			}
			p->zTok[p->nTok] = 0;
			p->bTok = p->bInMeta;
			return META_STRING;
		case '\n':
		case '\r':
		case '\t':
			break;
		case ' ':
			return META_SPACE;
		default:
			if( META_ALNUM(ch) ){
				p->nTok = 0;
				p->zTok[p->nTok++] = (char)ch;
				while( !p->bEof && (ch = MetaGetc(p)) != 0
				 && (META_ALNUM(ch) || ch == '-' || ch == '_' || ch == '.' || ch == ':') ){
					p->zTok[p->nTok++] = (char)ch;
					if( p->nTok == META_BUFSIZE ){
						break;
					}
				}
				if( !META_ALPHA(ch) && ch != '-' ){
					p->ulc = 1;
					p->lc = ch;
				}
				p->zTok[p->nTok] = 0;
				p->bTok = 1;
				return META_ID;
			}
			return META_OTHER;
		}
	}
	return META_EOF;
}
/* A name the way php stores it: unsafe characters to `_`, then lower case. */
static void MetaNameFix(SyBlob *pName,const char *zTok,int nTok)
{
	static const char zUnsafe[] = ".\\+*?[^]$() ";
	int i;
	SyBlobReset(pName);
	for( i = 0 ; i < nTok ; i++ ){
		char c = zTok[i];
		if( SyByteFind(zUnsafe,sizeof(zUnsafe)-1,c,0) == SXRET_OK ){
			c = '_';
		}
		SyBlobAppend(pName,&c,1);
	}
}
PH7_PRIVATE int PH7_builtin_get_meta_tags(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const ph7_io_stream *pStream;
	int in_tag = 0,done = 0,looking_for_val = 0,have_name = 0,have_content = 0;
	int saw_name = 0,saw_content = 0,tok,tok_last;
	SyBlob sData,sName,sValue;
	meta_state *pState;
	ph7_value *pArr,*pKey,*pVal;
	const char *zFile;
	void *pHandle;
	char zBuf[8192];
	ph7_int64 n;
	int nLen,use_include = FALSE;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zFile = ph7_value_to_string(apArg[0],&nLen);
	if( PH7_VfsEmptyPathRefused(pCtx,nLen) ){
		return PH7_OK;
	}
	if( nArg > 1 ){
		use_include = ph7_value_to_bool(apArg[1]);
	}
	pStream = PH7_VfsStreamDeviceOrFile(pCtx,&zFile,nLen);
	if( pStream == 0 ){
		VfsThrowNoDeviceWarning(pCtx,zFile,FALSE);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( use_include ){
		sxi32 rcUse = StreamUsePathWrapper(pCtx,&pStream,&zFile);
		if( rcUse == 1 ){
			use_include = FALSE;
		}else if( rcUse != 0 ){
			return rcUse;
		}
	}
	pHandle = PH7_StreamOpenHandle(pCtx->pVm,pStream,zFile,PH7_IO_OPEN_RDONLY,use_include,0,FALSE,0,
		ph7_function_name(pCtx));
	if( pHandle == 0 ){
		VfsThrowOpenWarning(pCtx,zFile);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	SyBlobInit(&sData,&pCtx->pVm->sAllocator);
	for(;;){
		errno = 0;
		n = pStream->xRead(pHandle,zBuf,(ph7_int64)sizeof(zBuf));
		if( n < 0 ){
			/* a directory, say, is read as nothing, with php's notice */
			(void)PH7_VfsRawReadFailed(pCtx,pStream,(ph7_int64)sizeof(zBuf),errno);
		}
		if( n < 1 ){
			break;
		}
		SyBlobAppend(&sData,zBuf,(sxu32)n);
	}
	PH7_StreamCloseHandle(pStream,pHandle);
	pArr = ph7_context_new_array(pCtx);
	pKey = ph7_context_new_scalar(pCtx);
	pVal = ph7_context_new_scalar(pCtx);
	pState = (meta_state *)ph7_context_alloc_chunk(pCtx,sizeof(meta_state),TRUE,TRUE);
	if( pArr == 0 || pKey == 0 || pVal == 0 || pState == 0 ){
		SyBlobRelease(&sData);
		return PH7_ContextMemoryError(pCtx);
	}
	pState->z = (const unsigned char *)SyBlobData(&sData);
	pState->n = SyBlobLength(&sData);
	SyBlobInit(&sName,&pCtx->pVm->sAllocator);
	SyBlobInit(&sValue,&pCtx->pVm->sAllocator);
	tok_last = META_EOF;
	while( !done && (tok = MetaNextToken(pState)) != META_EOF ){
		if( tok == META_ID ){
			if( tok_last == META_OPENTAG ){
				pState->bInMeta = pState->nTok == 4 && SyStrnicmp(pState->zTok,"meta",4) == 0;
			}else if( tok_last == META_SLASH && in_tag ){
				if( pState->nTok == 4 && SyStrnicmp(pState->zTok,"head",4) == 0 ){
					done = 1;   /* we are done here */
				}
			}else if( tok_last == META_EQUAL && looking_for_val ){
				if( saw_name ){
					MetaNameFix(&sName,pState->zTok,pState->nTok);
					have_name = 1;
				}else if( saw_content ){
					SyBlobReset(&sValue);
					SyBlobAppend(&sValue,pState->zTok,(sxu32)pState->nTok);
					have_content = 1;
				}
				looking_for_val = 0;
			}else if( pState->bInMeta ){
				if( pState->nTok == 4 && SyStrnicmp(pState->zTok,"name",4) == 0 ){
					saw_name = 1;
					saw_content = 0;
					looking_for_val = 1;
				}else if( pState->nTok == 7 && SyStrnicmp(pState->zTok,"content",7) == 0 ){
					saw_name = 0;
					saw_content = 1;
					looking_for_val = 1;
				}
			}
		}else if( tok == META_STRING && tok_last == META_EQUAL && looking_for_val ){
			if( saw_name ){
				MetaNameFix(&sName,pState->zTok,pState->nTok);
				have_name = 1;
			}else if( saw_content ){
				SyBlobReset(&sValue);
				SyBlobAppend(&sValue,pState->zTok,(sxu32)pState->nTok);
				have_content = 1;
			}
			looking_for_val = 0;
		}else if( tok == META_OPENTAG ){
			if( looking_for_val ){
				looking_for_val = 0;
				have_name = saw_name = 0;
				have_content = saw_content = 0;
			}
			in_tag = 1;
		}else if( tok == META_CLOSETAG ){
			if( have_name ){
				/* For BC: lower case */
				sxu32 i;
				char *zName = (char *)SyBlobData(&sName);
				for( i = 0 ; i < SyBlobLength(&sName) ; i++ ){
					if( zName[i] >= 'A' && zName[i] <= 'Z' ){
						zName[i] += 'a' - 'A';
					}
				}
				ph7_value_string(pKey,(const char *)SyBlobData(&sName),(int)SyBlobLength(&sName));
				if( have_content ){
					ph7_value_string(pVal,(const char *)SyBlobData(&sValue),(int)SyBlobLength(&sValue));
				}else{
					ph7_value_string(pVal,"",0);
				}
				/* add_assoc_string(): a numeric name is an integer key */
				ph7_array_add_elem(pArr,pKey,pVal);
				ph7_value_reset_string_cursor(pKey);
				ph7_value_reset_string_cursor(pVal);
			}
			/* Reset all of our flags */
			in_tag = looking_for_val = 0;
			have_name = saw_name = 0;
			have_content = saw_content = 0;
			pState->bInMeta = 0;
		}
		tok_last = tok;
	}
	SyBlobRelease(&sName);
	SyBlobRelease(&sValue);
	SyBlobRelease(&sData);
	ph7_result_value(pCtx,pArr);
	return PH7_OK;
}
#undef META_ALPHA
#undef META_ALNUM
/*
 * int file_put_contents(string $filename,mixed $data[,int $flags = 0[,resource $context]])
 *  Write a string to a file.
 * Parameters
 *  $filename
 *  Path to the file where to write the data.
 * $data
 *  The data to write(Must be a string).
 * $flags
 *  The value of flags can be any combination of the following
 * flags, joined with the binary OR (|) operator.
 *   FILE_USE_INCLUDE_PATH 	Search for filename in the include directory. See include_path for more information.
 *   FILE_APPEND 	        If file filename already exists, append the data to the file instead of overwriting it.
 *   LOCK_EX 	            Acquire an exclusive lock on the file while proceeding to the writing.
 * context
 *  A context stream resource.
 * Return
 *  The function returns the number of bytes that were written to the file, or FALSE on failure.
 */
/*
 * Append a buffer to a file, creating it when absent, and raise php's open
 * warning (`f(/nope): Failed to open stream: …`) under the CALLING builtin's
 * name when it cannot be opened. Returns PH7_OK or -1.
 *
 * This is error_log()'s message_type 3, factored here because that is where the
 * stream device, the open flags and the warning shape already live.
 */
PH7_PRIVATE int PH7_VfsAppendFile(ph7_context *pCtx,const char *zFile,const void *pData,int nLen)
{
	const ph7_io_stream *pStream;
	void *pHandle;
	int nPath;
	if( zFile == 0 || zFile[0] == 0 ){
		VfsThrowOpenWarning(pCtx,zFile);
		return -1;
	}
	nPath = (int)SyStrlen(zFile);
	pStream = PH7_VmGetStreamDevice(pCtx->pVm,&zFile,nPath);
	if( pStream == 0 || pStream->xWrite == 0 ){
		VfsThrowOpenWarning(pCtx,zFile);
		return -1;
	}
	/* php opens for WRITING only here, with its plain "a" -- not "ab": the text
	 * flag only spells the mode, which is what a userland wrapper is handed (php
	 * opens every plain file binary anyway). Nothing reads back through it. */
	pHandle = PH7_StreamOpenHandle(pCtx->pVm,pStream,zFile,
		PH7_IO_OPEN_CREATE|PH7_IO_OPEN_WRONLY|PH7_IO_OPEN_APPEND|PH7_IO_OPEN_TEXT,FALSE,0,FALSE,0,ph7_function_name(pCtx));
	if( pHandle == 0 ){
		VfsThrowOpenWarning(pCtx,zFile);
		return -1;
	}
	if( nLen > 0 && pStream->xWrite(pHandle,pData,nLen) < 0 ){
		PH7_StreamCloseHandle(pStream,pHandle);
		return -1;
	}
	PH7_StreamCloseHandle(pStream,pHandle);
	return PH7_OK;
}
/*
 * file_put_contents()'s array $data: php walks the array and writes the
 * elements one after another with nothing between them, casting each one
 * user-visibly -- so a nested array warns `Array to string conversion` and
 * contributes "Array", and an element that is an object with no __toString()
 * is php's catchable Error and the file is left as the open truncated it.
 */
typedef struct VfsPutContentsJoin VfsPutContentsJoin;
struct VfsPutContentsJoin
{
	ph7_context *pCtx;
	SyBlob *pOut;
	sxi32 rcThrow;      /* Allocation failure only */
	ph7_class *pOwed;   /* First class that could not be coerced; raised after the write */
	SySet *pLens;       /* sxu32 length of each non-empty element: php WRITES them one
	                     * by one, and a short one is reported by its own size */
};
static int VfsPutContentsWalker(ph7_value *pKey,ph7_value *pData,void *pUserData)
{
	VfsPutContentsJoin *pJn = (VfsPutContentsJoin *)pUserData;
	const char *zElem;
	int nElem;
	ph7_class *pBad;
	SXUNUSED(pKey);
	/* php does not stop for the coercion's throw: the failing element contributes
	 * nothing and the ELEMENTS AFTER IT are still written, so
	 * `file_put_contents($f,['A',$obj,'B'])` leaves "AB" in the file and reports
	 * the Error afterwards -- which is why the raise is deferred to the caller. */
	pBad = PH7_ValueToStringUVDefer(pJn->pCtx,pData,&zElem,&nElem);
	if( pBad && pJn->pOwed == 0 ){
		pJn->pOwed = pBad;
	}
	if( nElem > 0 && (SyBlobAppend(pJn->pOut,(const void *)zElem,(sxu32)nElem) != SXRET_OK
	 || SySetPut(pJn->pLens,(const void *)&nElem) != SXRET_OK) ){
		pJn->rcThrow = PH7_ContextMemoryError(pJn->pCtx);
		return PH7_ABORT;
	}
	return PH7_OK;
}
PH7_PRIVATE int PH7_builtin_file_put_contents(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int use_include  = FALSE;
	const ph7_io_stream *pStream;
	const char *zFile;
	const char *zData;
	int iOpenFlags;
	void *pHandle;
	phl_stream_ctx *pCtxRes;
	int iFlags;
	int nLen,bThrew = 0;
	SyBlob sJoin;        /* array/stream $data, joined (see below) */
	SySet sLens;         /* ...and, for an array, each element's length */
	int bArray = 0;
	ph7_class *pOwed = 0;/* A $data element php stringifies to nothing and throws for */
	int bScalarBad = 0;  /* Scalar $data php cannot stringify: FALSE, and no throw */

	if( nArg < 2 || !VmPathArgString(apArg[0]) ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Expecting a file path");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the file path */
	zFile = ph7_value_to_string(apArg[0],&nLen);
	if( PH7_VfsEmptyPathRefused(pCtx,nLen) ){
		return PH7_OK;
	}
	/* The bytes to write, which php reads from `mixed $data` in THREE shapes and
	 * PHL string-cast wholesale -- so an ARRAY wrote the five bytes "Array" and a
	 * STREAM wrote "Resource id #N", both instead of the content the program
	 * meant. php JOINS an array's elements with nothing between them (its own
	 * comment calls it "an array-to-string with no glue"), casting each element
	 * user-visibly, and COPIES a stream handle's remaining contents. Anything
	 * else is the ordinary user-visible cast: an object hands over its
	 * __toString(), one without it is php's catchable Error.
	 *
	 * The joined bytes have to outlive this block, so they live in sJoin until
	 * the write below; the scalar path keeps pointing straight at the value.
	 *
	 * php's ORDER is part of it: a stream $data is screened first, then the
	 * context, then the target is opened -- and only then is $data read, joined
	 * or cast. So a refused context or a target that will not open leaves a
	 * stream source unread, and an element's "Array to string" warning comes
	 * after the open's. */
	SyBlobInit(&sJoin,&pCtx->pVm->sAllocator);
	SySetInit(&sLens,&pCtx->pVm->sAllocator,sizeof(int));
	if( ph7_value_is_resource(apArg[1]) ){
		io_private *pSrc = (io_private *)ph7_value_to_resource(apArg[1]);
		/* iHead (offset 0) first: a context's record is smaller than an
		 * io_private, so its tail magic would be read out of bounds. */
		if( pSrc == 0 || pSrc->iHead != IO_PRIVATE_HEAD_MAGIC || IO_PRIVATE_INVALID(pSrc) ){
			/* A context, any other non-stream resource, or a closed stream: php
			 * refuses it before the target is even opened. Here it wrote 0 bytes
			 * (and created or truncated the file). */
			SyBlobRelease(&sJoin);
	SySetRelease(&sLens);
			return PH7_VmThrowException(pCtx,"TypeError",
				"%s(): supplied resource is not a valid stream resource",ph7_function_name(pCtx));
		}
	}
	/* php opens for WRITING only -- "wb", or "ab" once FILE_APPEND turns up below --
	 * and that is the mode string a userland wrapper is handed. */
	iOpenFlags = PH7_IO_OPEN_CREATE|PH7_IO_OPEN_WRONLY|PH7_IO_OPEN_TRUNC;
	/* Extract the flags */
	iFlags = 0;
	if( nArg > 2 ){
		iFlags = ph7_value_to_int(apArg[2]);
		if( iFlags & 0x01 /*FILE_USE_INCLUDE_PATH*/){
			use_include = TRUE;
		}
		if( iFlags & 0x08 /* FILE_APPEND */){
			/* If the file already exists, append the data to the file
			 * instead of overwriting it.
			 */
			iOpenFlags &= ~PH7_IO_OPEN_TRUNC;
			/* Append mode */
			iOpenFlags |= PH7_IO_OPEN_APPEND;
		}
	}
	/* FILE_NO_DEFAULT_CONTEXT is the flag that means exactly "and do NOT fall
	 * back to the default context" — which is why it needed one to exist. */
	pCtxRes = PH7_StreamCtxFromArg(pCtx,nArg,apArg,3,"$context",
		(iFlags & 0x10) != 0,&bThrew);
	if( bThrew ){
		SyBlobRelease(&sJoin);
	SySetRelease(&sLens);
		return PH7_OK;
	}
	if( (iFlags & 2/* LOCK_EX */) && (iFlags & 0x08/* FILE_APPEND */) == 0 ){
		/* php locks only a REGULAR file this way: any name with a scheme but
		 * file:// is refused before anything is opened. */
		int nAsked,i;
		const char *zAsked = ph7_value_to_string(apArg[0],&nAsked);
		for( i = 0 ; i + 3 <= nAsked ; i++ ){
			if( zAsked[i] == ':' && zAsked[i+1] == '/' && zAsked[i+2] == '/' ){
				break;
			}
		}
		if( i + 3 <= nAsked
		 && (nAsked < (int)sizeof("file://")-1 || SyStrnicmp(zAsked,"file://",sizeof("file://")-1) != 0) ){
			ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Exclusive locks may only be set for regular files");
			ph7_result_bool(pCtx,0);
			SyBlobRelease(&sJoin);
	SySetRelease(&sLens);
			return PH7_OK;
		}
	}
	/* Point to the target IO stream device */
	pStream = PH7_VfsStreamDeviceOrFile(pCtx,&zFile,nLen);
	if( pStream == 0 ){
		VfsThrowNoDeviceWarning(pCtx,zFile,FALSE);
		ph7_result_bool(pCtx,0);
		SyBlobRelease(&sJoin);
	SySetRelease(&sLens);
		return PH7_OK;
	}
	if( use_include ){
		sxi32 rcUse = StreamUsePathWrapper(pCtx,&pStream,&zFile);
		if( rcUse == 1 ){
			use_include = FALSE;
		}else if( rcUse != 0 ){
			SyBlobRelease(&sJoin);
			SySetRelease(&sLens);
			return rcUse;
		}
	}
	PH7_StreamCtxArm(pCtx->pVm,pCtxRes);
	pHandle = PH7_StreamOpenHandle(pCtx->pVm,pStream,zFile,iOpenFlags,use_include,
		nArg > 3 ? apArg[3] : 0,FALSE,FALSE,ph7_function_name(pCtx));
	if( pHandle == 0 ){
		VfsThrowOpenWarning(pCtx,zFile);
		ph7_result_bool(pCtx,0);
		SyBlobRelease(&sJoin);
	SySetRelease(&sLens);
		return PH7_OK;
	}
	if( iFlags & 2/* LOCK_EX */ ){
		/* php asks whether the stream can lock at all, then takes the lock,
		 * and refuses the write when either says no. */
		int bLocked;
		if( IoPrivateIsUwrap(pStream) ){
			bLocked = UwrapLockOp(pHandle,0) == 0 && UwrapLockOp(pHandle,2) == 0;
		}else{
			/* ...or, with no lock operation of its own, at its descriptor
			 * (php://stdout, a pipe), as php's plain-files layer locks */
			bLocked = pStream->xLock != 0 ? pStream->xLock(pHandle,PH7_IO_LOCK_EX) == PH7_OK
				: PH7_StreamFdLock(PH7_StreamPosixFdOf(pStream,pHandle),PH7_IO_LOCK_EX) == PH7_OK;
		}
		if( !bLocked ){
			PH7_StreamCloseHandle(pStream,pHandle);
			ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Exclusive locks are not supported for this stream");
			ph7_result_bool(pCtx,0);
			SyBlobRelease(&sJoin);
	SySetRelease(&sLens);
			return PH7_OK;
		}
	}
	/* The target is open: now $data. */
	if( ph7_value_is_array(apArg[1]) ){
		VfsPutContentsJoin sJn;
		bArray = 1;
		sJn.pCtx = pCtx;
		sJn.pOut = &sJoin;
		sJn.pLens = &sLens;
		sJn.rcThrow = SXRET_OK;
		sJn.pOwed = 0;
		ph7_array_walk(apArg[1],VfsPutContentsWalker,&sJn);
		if( sJn.rcThrow != SXRET_OK ){
			/* Allocation failure only -- a coercion carries on above. */
			PH7_StreamCloseHandle(pStream,pHandle);
			SyBlobRelease(&sJoin);
	SySetRelease(&sLens);
			return sJn.rcThrow;
		}
		pOwed = sJn.pOwed;
		zData = (const char *)SyBlobData(&sJoin);
		nLen = (int)SyBlobLength(&sJoin);
	}else if( ph7_value_is_resource(apArg[1]) ){
		/* screened above, before the context */
		io_private *pSrc = (io_private *)ph7_value_to_resource(apArg[1]);
		if( pSrc->pStream && pSrc->pStream->xRead ){
			PH7_StreamReadWholeFile(pSrc->pHandle,pSrc->pStream,&sJoin);
		}
		zData = (const char *)SyBlobData(&sJoin);
		nLen = (int)SyBlobLength(&sJoin);
	}else{
		if( PH7_ValueToStringUVDefer(pCtx,apArg[1],&zData,&nLen) != 0 ){
			/* php's SCALAR $data path is not its array one: an object it cannot
			 * stringify raises NOTHING here -- the file is still opened and
			 * TRUNCATED, nothing is written, and the call answers FALSE. The
			 * asymmetry with the array branch above (which does throw) is php's. */
			bScalarBad = 1;
		}
	}
	if( bScalarBad ){
		/* Opened and truncated, then refused — php's answer, and its order. */
		ph7_result_bool(pCtx,0);
		PH7_StreamCloseHandle(pStream,pHandle);
		SyBlobRelease(&sJoin);
	SySetRelease(&sLens);
		return PH7_OK;
	}
	if( nLen < 1 ){
		/* Empty data, file is created/truncated */
		ph7_result_int64(pCtx,0);
		PH7_StreamCloseHandle(pStream,pHandle);
		SyBlobRelease(&sJoin);
	SySetRelease(&sLens);
		if( pOwed ){
			return PH7_VmThrowException(pCtx,"Error",
				"Object of class %.*s could not be converted to string",
				(int)pOwed->sDisp.nByte,pOwed->sDisp.zString);
		}
		return PH7_OK;
	}
	if( pStream->xWrite ){
		ph7_int64 n;
		/* Perform the write operation */
		errno = 0;
		if( bArray ){
			/* One write per element, as php makes them: a short one is its
			 * "Failed to write N bytes to <filename>" and the call is false. */
			int *aLen = (int *)SySetBasePtr(&sLens);
			sxu32 iEl, nEl = SySetUsed(&sLens);
			ph7_int64 nTotal = 0, nPos = 0;
			for( iEl = 0 ; iEl < nEl ; ++iEl ){
				ph7_int64 nOne = pStream->xWrite(pHandle,(const void *)&zData[nPos],aLen[iEl]);
				if( nOne != aLen[iEl] ){
					ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
						"Failed to write %d bytes to %s",aLen[iEl],
						ph7_value_to_string(apArg[0],0)); /* the name as given */
					nTotal = -1;
					break;
				}
				nPos += aLen[iEl];
				nTotal += nOne;
			}
			if( nTotal < 0 ){
				ph7_result_bool(pCtx,0);
			}else{
				ph7_result_int64(pCtx,nTotal);
			}
		}else if( (n = pStream->xWrite(pHandle,(const void *)zData,nLen)) < 0 ){
			/* IO error,return FALSE — with php's write-failure diagnostic,
			 * which is a NOTICE and comes from the device rather than from
			 * here: `file_put_contents('php://input','q')` is a silent false. */
			StreamReportRawWriteFailure(pCtx,pStream,(int)nLen,errno);
			ph7_result_bool(pCtx,0);
		}else if( n != (ph7_int64)nLen ){
			/* A short write -- a full disk, or a wrapper's stream_write()
			 * answering less -- is php's warning, and the call answers false. */
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
				"Only %qd of %d bytes written, possibly out of free disk space",n,nLen);
			ph7_result_bool(pCtx,0);
		}else{
			/* Total number of bytes written */
			ph7_result_int64(pCtx,n);
		}
	}else{
		/* A wrapper with no writer at all: php's `Stream is not writable`,
		 * the same notice fwrite() gives, and not a fatal of our own. */
		ph7_context_throw_error(pCtx,PH7_CTX_NOTICE,"Stream is not writable");
		ph7_result_bool(pCtx,0);
	}
	/* Close the handle */
	PH7_StreamCloseHandle(pStream,pHandle);
	SyBlobRelease(&sJoin);
	SySetRelease(&sLens);
	if( pOwed ){
		return PH7_VmThrowException(pCtx,"Error",
			"Object of class %.*s could not be converted to string",
			(int)pOwed->sDisp.nByte,pOwed->sDisp.zString);
	}
	return PH7_OK;
}
/*
 * array file(string $filename[,int $flags = 0[,resource $context]])
 *  Reads entire file into an array.
 * Parameters
 *  $filename
 *   The filename being read.
 *  $flags
 *   The optional parameter flags can be one, or more, of the following constants:
 *   FILE_USE_INCLUDE_PATH
 *       Search for the file in the include_path.
 *   FILE_IGNORE_NEW_LINES
 *       Do not add newline at the end of each array element
 *   FILE_SKIP_EMPTY_LINES
 *       Skip empty lines
 *  $context
 *   A context stream resource.
 * Return
 *   The function returns the read data or FALSE on failure.
 */
PH7_PRIVATE int PH7_builtin_file(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zFile,*zPtr,*zEnd,*zBuf;
	ph7_value *pArray,*pLine;
	const ph7_io_stream *pStream;
	int use_include = 0;
	io_private *pDev;
	phl_stream_ctx *pCtxRes;
	ph7_int64 n;
	int iFlags;
	int nLen,bThrew = 0;

	if( nArg < 1 || !VmPathArgString(apArg[0]) ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Expecting a file path");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	iFlags = 0;
	if( nArg > 1 ){
		/* php validates the mask FIRST — before the wrapper is resolved and before
		 * anything is allocated, so file("bogus://x", 8) is the ValueError and not a
		 * stream warning, and the throw cannot strand the io_private below (its chunk
		 * is not auto-released). file() accepts only USE_INCLUDE_PATH|IGNORE_NEW_LINES|
		 * SKIP_EMPTY_LINES|NO_DEFAULT_CONTEXT (1|2|4|16) — FILE_APPEND belongs to
		 * file_put_contents and is rejected here like any other stray bit. PHL masked
		 * the bits it knew and silently ignored the rest, so file($p, 8) and
		 * file($p, -1) read the file with a flag combination the caller never asked
		 * for. Read at 64-bit width so a high bit cannot be truncated into a valid
		 * mask. */
		ph7_int64 nFlags = ph7_value_to_int64(apArg[1]);
		if( nFlags & ~(ph7_int64)(0x01|0x02|0x04|0x10) ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"file(): Argument #2 ($flags) must be a valid flag value");
		}
		iFlags = (int)nFlags;
	}
	/* Resolved here for the same reason the flag mask is: a refused $context
	 * must not strand the io_private chunk allocated below.
	 * FILE_NO_DEFAULT_CONTEXT is the flag that means exactly "and do NOT fall
	 * back to the default context" — which is why it needed one to exist. */
	pCtxRes = PH7_StreamCtxFromArg(pCtx,nArg,apArg,2,"$context",
		(iFlags & 0x10) != 0,&bThrew);
	if( bThrew ){
		return PH7_OK;
	}
	/* Extract the file path */
	zFile = ph7_value_to_string(apArg[0],&nLen);
	if( PH7_VfsEmptyPathRefused(pCtx,nLen) ){
		return PH7_OK;
	}
	/* Point to the target IO stream device */
	pStream = PH7_VfsStreamDeviceOrFile(pCtx,&zFile,nLen);
	if( pStream == 0 ){
		VfsThrowNoDeviceWarning(pCtx,zFile,FALSE);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Allocate a new IO private instance */
	pDev = (io_private *)ph7_context_alloc_chunk(pCtx,sizeof(io_private),TRUE,FALSE);
	if( pDev == 0 ){
		ph7_context_throw_error(pCtx,PH7_CTX_ERR,"PH7 is running out of memory");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( iFlags & 0x01 /*FILE_USE_INCLUDE_PATH*/ ){
		use_include = TRUE;
	}
	if( use_include ){
		/* before the structure takes the device: a wrapper entry swaps it */
		sxi32 rcUse = StreamUsePathWrapper(pCtx,&pStream,&zFile);
		if( rcUse == 1 ){
			use_include = FALSE;
		}else if( rcUse != 0 ){
			return rcUse;
		}
	}
	/* Initialize the structure */
	InitIOPrivate(pCtx->pVm,pStream,pDev);
	/* Create the array and the working value */
	pArray = ph7_context_new_array(pCtx);
	pLine = ph7_context_new_scalar(pCtx);
	if( pArray == 0 || pLine == 0 ){
		ph7_context_throw_error(pCtx,PH7_CTX_ERR,"PH7 is running out of memory");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	PH7_StreamCtxArm(pCtx->pVm,pCtxRes);
	/* Try to open the file in read-only mode */
	pDev->pHandle = PH7_StreamOpenHandle(pCtx->pVm,pStream,zFile,PH7_IO_OPEN_RDONLY,use_include,nArg > 2 ? apArg[2] : 0,FALSE,0,ph7_function_name(pCtx));
	if( pDev->pHandle == 0 ){
		VfsThrowOpenWarning(pCtx,zFile);
		ph7_result_bool(pCtx,0);
		/* Don't worry about freeing memory, everything will be released automatically
		 * as soon we return from this function.
		 */
		return PH7_OK;
	}
	if( IoPrivateReadBuffered(pDev) ){
		/* php's file() reads the WHOLE stream first (_php_stream_copy_to_mem):
		 * a stat to size it, then reads until one answers nothing, whatever
		 * stream_eof() said -- and only then cuts lines from what it holds. */
		ph7_int64 aVal[13];
		(void)UwrapStreamStat(pStream,pDev->pHandle,aVal);
		while( IoPrivateBufferFill(pDev,0) > 0 ){
		}
		UwrapLatchEof(pDev);
	}
	/* Perform the requested operation */
	for(;;){
		/* Try to extract a line */
		n = StreamReadLine(pDev,&zBuf,-1);
		if( n < 1 ){
			/* EOF or IO error; a failed read says so, as php's read op does */
			StreamReportReadFailure(pCtx,pDev);
			break;
		}
		/* Reset the cursor */
		ph7_value_reset_string_cursor(pLine);
		/* Remove line ending if requested by the caller */
		zPtr = zBuf;
		zEnd = &zBuf[n];
		if( iFlags & 0x02 /* FILE_IGNORE_NEW_LINES */ ){
			/* php strips ONE line ending: the LF, plus the CR that immediately
			 * precedes it. Not a run — "a\r\r\n" keeps its first CR and a
			 * CR-TERMINATED last line ("a\r", no LF) keeps it entirely. The
			 * platform-gated version this replaces left the CR on every CRLF line
			 * read on POSIX; a strip-all loop would instead eat data php keeps. */
			if( zEnd > zPtr && zEnd[-1] == '\n' ){
				n--;
				zEnd--;
				if( zEnd > zPtr && zEnd[-1] == '\r' ){
					n--;
					zEnd--;
				}
			}
		}
		if( iFlags & 0x04 /* FILE_SKIP_EMPTY_LINES */ ){
			/* php's "empty" is ZERO LENGTH after the optional newline strip — not
			 * "blank". PHL skipped any all-whitespace line, so a line of spaces was
			 * dropped where php keeps it, and without IGNORE_NEW_LINES a bare "\n"
			 * line (never zero-length, since the newline is still attached) was
			 * dropped too. Both are silent data loss from a read. */
			if( zEnd <= zPtr ){
				continue;
			}
		}
		ph7_value_string(pLine,zBuf,(int)(zEnd-zBuf));
		/* Insert line */
		ph7_array_add_elem(pArray,0/* Automatic index assign*/,pLine);
	}
	/* Close the stream */
	PH7_StreamCloseHandle(pStream,pDev->pHandle);
	/* Release the io_private instance */
	ReleaseIOPrivate(pCtx,pDev);
	/* Return the created array */
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * php's copy() stats BOTH ends before it opens either one, and the three
 * refusals that screen comes to are the reason `copy($f,$f)` does not destroy
 * $f: the destination is opened "wb", so reaching the open at all truncates the
 * source to nothing and copies the empty result over itself.
 *
 * The screen is php_copy_file_ctx()'s own, in its order: a source that stats as
 * a DIRECTORY, then a destination that does, then the two naming ONE file --
 * which php decides on st_dev/st_ino, not on the spelling, so a hard link, a
 * symlink to the source and `./f` against `f` are all refused. The identity
 * refusal is SILENT; only the two directory arms say anything.
 *
 * A stat that fails is php's `safe_to_copy` -- a destination that does not exist
 * yet is the ordinary case -- and so is a wrapper with no url_stat behind it
 * (php://, data://, http://), which is what restricting the screen to the
 * platform file device answers here.
 */
static int CopyIsPlainFileDevice(const ph7_io_stream *pStream)
{
#ifdef __WINNT__
	return pStream == &sWinFileStream;
#elif defined(__UNIXES__)
	return pStream == &sUnixFileStream;
#else
	SXUNUSED(pStream);
	return 0;
#endif
}
/*
 * The three fields the screen above asks for, as php's php_stream_stat_path_ex()
 * answers them to copy(): the wrapper that owns the name answers (a userland
 * url_stat -- which warns `not implemented` even for the QUIET destination ask --
 * or the phar archive), the plain-files device stats the path, and anything else is
 * php's "non-statable stream". A stat that FAILS is that too: php does not refuse
 * a missing source here, it goes on to the open, whose warning is what the script
 * reads. So 0 means "no record", never "no file"; 1 fills aOut; -1 is a wrapper
 * that THREW, with the exception pending.
 */
static int CopyStatPath(ph7_context *pCtx,const ph7_io_stream *pStream,
	const char *zAsked,const char *zPath,int bQuiet,ph7_int64 *aOut)
{
	static const char * const azField[] = { "dev","ino","mode" };
	const ph7_vfs *pVfs = pCtx->pVm->pEngine->pVfs;
	ph7_value *pArray,*pWorker;
	ph7_int64 aVal[13];
	sxu32 i;
	int rc;
	if( zAsked == 0 || zAsked[0] == 0 ){
		return 0;
	}
	rc = PH7_VfsUserStatFields(pCtx,zAsked,bQuiet ? PH7_STAT_ASK_EXISTS : PH7_STAT_ASK_STAT,aVal);
	if( rc != PHL_URLSTAT_NOWRAP ){
		if( rc == PHL_URLSTAT_FAIL ){
			return 0;
		}
		if( rc != PHL_URLSTAT_OK ){
			return -1;
		}
		for( i = 0 ; i < SX_ARRAYSIZE(azField) ; ++i ){
			aOut[i] = aVal[i];
		}
		return 1;
	}
	if( zPath == 0 || zPath[0] == 0 || !CopyIsPlainFileDevice(pStream)
	 || pVfs == 0 || pVfs->xStat == 0 ){
		return 0;
	}
	pArray = ph7_context_new_array(pCtx);
	pWorker = ph7_context_new_scalar(pCtx);
	if( pArray == 0 || pWorker == 0 ){
		return 0;
	}
	if( pVfs->xStat(zPath,pArray,pWorker) != PH7_OK ){
		return 0;
	}
	for( i = 0 ; i < SX_ARRAYSIZE(azField) ; ++i ){
		ph7_value *pField = ph7_array_fetch(pArray,azField[i],-1);
		if( pField == 0 ){
			return 0;
		}
		aOut[i] = ph7_value_to_int64(pField);
	}
	return 1;
}
/*
 * bool copy(string $source,string $dest[,resource $context ] )
 *  Makes a copy of the file source to dest.
 * Parameters
 *  $source
 *   Path to the source file.
 *  $dest
 *   The destination path. If dest is a URL, the copy operation
 *   may fail if the wrapper does not support overwriting of existing files.
 *  $context
 *   A context stream resource.
 * Return
 *  TRUE on success or FALSE on failure.
 */
PH7_PRIVATE int PH7_builtin_copy(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const ph7_io_stream *pSin,*pSout,*pDest = 0;
	const char *zFile,*zSrc,*zDest = 0;
	char zBuf[8192];
	void *pIn,*pOut;
	phl_stream_ctx *pCtxRes;
	ph7_int64 n;
	int nLen,nDest = 0,bThrew = 0;
	if( nArg < 2 || !VmPathArgString(apArg[0]) || !VmPathArgString(apArg[1])){
		/* Missing/Invalid arguments,return FALSE */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Expecting a source and a destination path");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the source name */
	zFile = ph7_value_to_string(apArg[0],&nLen);
	if( PH7_VfsEmptyPathRefused(pCtx,nLen) ){
		return PH7_OK;
	}
	/* php resolves a name's wrapper EVERY time it touches the name -- the source
	 * for its open_basedir screen, again to stat it, again to open it; the
	 * destination to stat it and again to open it -- and a scheme nobody is
	 * registered under warns on each resolution, so a script counts five
	 * `Unable to find the wrapper` lines for two unknown schemes, three for an
	 * unknown source alone, two for an unknown destination alone. Resolving once
	 * per name counted one. The steps below are php's, in php's order; the
	 * source's LAST resolution sits right before its open because resolving a
	 * name records the URI a failed open names. */
	zSrc = zFile;
	zDest = ph7_value_to_string(apArg[1],&nDest);
	pSin = PH7_VfsStreamDeviceOrFile(pCtx,&zFile,nLen);
	if( pSin == 0 ){
		VfsThrowNoDeviceWarning(pCtx,zFile,FALSE);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( pSin == pCtx->pVm->pDefStream && PH7_VfsBasedirRefused(pCtx,zSrc) ){
		/* php asks open_basedir about a plain source AS WRITTEN, before the copy */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's `?resource $context`: a resource that is not a stream-context is
	 * refused, and NULL means the DEFAULT context — never "no context at all".
	 * The armed one describes exactly this open. */
	pCtxRes = PH7_StreamCtxFromArg(pCtx,nArg,apArg,2,"$context",0,&bThrew);
	if( bThrew ){
		return PH7_OK;
	}
	/* php's screen over the two paths, before either is opened. A source whose
	 * stat FAILS is not refused here: php goes straight to the open, so a missing
	 * source is the open's `Failed to open stream` and a directory DESTINATION
	 * behind it is never looked at -- this engine refused the destination first. */
	{
	ph7_int64 aSrc[3],aDst[3];
	int bSrc,bDst = 0;
	zFile = zSrc;
	pSin = PH7_VfsStreamDeviceOrFile(pCtx,&zFile,nLen);
	bSrc = pSin ? CopyStatPath(pCtx,pSin,zSrc,zFile,0,aSrc) : 0;
	if( bSrc < 0 ){
		return PH7_OK;
	}
	if( bSrc && (aSrc[2] & PH7_S_IFMT) == PH7_S_IFDIR ){
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,
			"The first argument to copy() function cannot be a directory");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( bSrc && nDest > 0 ){
		/* php's QUIET stat of the destination: a wrapper that declines the name
		 * (file://host/) is a non-statable stream here, and only its OPEN says why. */
		const char *zDestPath = zDest;
		pDest = PH7_VfsStreamDeviceOrFile(pCtx,&zDestPath,nDest);
		bDst = pDest ? CopyStatPath(pCtx,pDest,zDest,zDestPath,1,aDst) : 0;
		if( bDst < 0 ){
			return PH7_OK;
		}
	}
	if( bDst && (aDst[2] & PH7_S_IFMT) == PH7_S_IFDIR ){
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,
			"The second argument to copy() function cannot be a directory");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( bSrc && bDst && aSrc[1] != 0 && aDst[1] != 0
	 && aSrc[0] == aDst[0] && aSrc[1] == aDst[1] ){
		/* One file under two names. php says nothing and answers FALSE. */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	}
	/* php's third resolution of the source: the open's own. */
	zFile = zSrc;
	pSin = PH7_VfsStreamDeviceOrFile(pCtx,&zFile,nLen);
	if( pSin == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	PH7_StreamCtxArm(pCtx->pVm,pCtxRes);
	/* Try to open the source file in a read-only mode */
	pIn = PH7_StreamOpenHandle(pCtx->pVm,pSin,zFile,PH7_IO_OPEN_RDONLY,FALSE,nArg > 2 ? apArg[2] : 0,FALSE,0,ph7_function_name(pCtx));
	if( pIn == 0 ){
		VfsThrowOpenWarning(pCtx,zFile);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the destination name */
	zFile = ph7_value_to_string(apArg[1],&nLen);
	if( nLen < 1 ){
		/* php's stream layer refuses this end of the copy the same way it
		 * refused the other -- with the source already open, which is what the
		 * close here is for. */
		PH7_StreamCloseHandle(pSin,pIn);
		PH7_VfsEmptyPathRefused(pCtx,nLen);
		return PH7_OK;
	}
	/* Point to the target IO stream device */
	pSout = PH7_VfsStreamDeviceOrFile(pCtx,&zFile,nLen);
	if( pSout == 0 ){
		VfsThrowNoDeviceWarning(pCtx,zFile,FALSE);
		ph7_result_bool(pCtx,0);
		PH7_StreamCloseHandle(pSin,pIn);
		return PH7_OK;
	}
	if( pSout->xOpen != 0 && pSout->xWrite == 0 ){
		/* php's copy() reaches the same `Stream is not writable` notice the
		 * write doors do -- a destination wrapper with a stream opener and no
		 * writer behind it. A wrapper with no OPENER either (glob://) is
		 * refused one step earlier, by the open below, and says so. */
		ph7_context_throw_error(pCtx,PH7_CTX_NOTICE,"Stream is not writable");
		ph7_result_bool(pCtx,0);
		PH7_StreamCloseHandle(pSin,pIn);
		return PH7_OK;
	}
	/* php hands the ONE context to both halves of the copy. */
	PH7_StreamCtxArm(pCtx->pVm,pCtxRes);
	/* php opens the destination for WRITING only ("wb"). */
	pOut = PH7_StreamOpenHandle(pCtx->pVm,pSout,zFile,
		PH7_IO_OPEN_CREATE|PH7_IO_OPEN_TRUNC|PH7_IO_OPEN_WRONLY,FALSE,nArg > 2 ? apArg[2] : 0,FALSE,0,ph7_function_name(pCtx));
	if( pOut == 0 ){
		VfsThrowOpenWarning(pCtx,zFile);
		ph7_result_bool(pCtx,0);
		PH7_StreamCloseHandle(pSin,pIn);
		return PH7_OK;
	}
	/* Perform the requested operation */
	{
	int bFailed = 0,bReadFailed = 0,iErr = 0,nAsked = 0;
	for(;;){
		/* Read from source */
		n = pSin->xRead(pIn,zBuf,sizeof(zBuf));
		if( n < 1 ){
			/* EOF, or an IO error -- which php's copy loop answers FAILURE for, so
			 * the copy is false with whatever was written left in place (a zip
			 * member whose CRC does not match, for one). The device has already
			 * said why. */
			bReadFailed = n < 0;
			break;
		}
		/* Write to dest */
		nAsked = (int)n;
		errno = 0;
		n = pSout->xWrite(pOut,zBuf,n);
		if( n < 1 ){
			/* php's copy() is FALSE when the destination would not take the
			 * bytes -- it answered TRUE here whatever the write did, so a copy
			 * onto a full filesystem reported success. The device's own notice
			 * goes with it, for the device that raises one. */
			bFailed = 1;
			iErr = errno;
			break;
		}
	}
	/* Close the streams */
	PH7_StreamCloseHandle(pSin,pIn);
	PH7_StreamCloseHandle(pSout,pOut);
	if( bFailed ){
		StreamReportRawWriteFailure(pCtx,pSout,nAsked,iErr);
	}
	ph7_result_bool(pCtx,!bFailed && !bReadFailed);
	}
	return PH7_OK;
}
/*
 * array fstat(resource $handle)
 *  Gets information about a file using an open file pointer.
 * Parameters
 *  $handle
 *   The file pointer.
 * Return
 *  Returns an array with the statistics of the file or FALSE on failure.
 */
PH7_PRIVATE int PH7_builtin_fstat(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_value *pArray,*pValue;
	const ph7_io_stream *pStream;
	io_private *pDev;
	int rc;
	if( nArg < 1 ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Expecting an IO handle");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's two TypeErrors, in place of the legacy warn-and-false. */
	pDev = PH7_StreamHandleArg(pCtx,apArg[0],1,"stream",&rc);
	if( pDev == 0 ){
		return rc;
	}
	/* A php://filter handle is the stream underneath it, and that is the one
	 * with a stat to answer. */
	pDev = PH7_StreamUnwrap(pDev);
	/* Point to the target IO stream device */
	pStream = pDev->pStream;
	if( !pDev->bDir && IoPrivateIsUwrap(pStream) ){
		/* A userland wrapper answers through stream_stat(), before any value
		 * of the answer exists: running its code moves the VM's values. */
		ph7_int64 aVal[13];
		if( UwrapStreamStat(pStream,pDev->pHandle,aVal) != 0 ){
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		PH7_VfsUserStatResult(pCtx,PH7_STAT_ASK_STAT,aVal);
		return PH7_OK;
	}
	if( pDev->bDir || pStream == 0 || pStream->xStat == 0 ){
		/* php's fstat() on a stream with no stat -- a directory handle, an
		 * http:// body, php://output -- is FALSE and no diagnostic. */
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
	/* Perform the requested operation */
	if( pStream->xStat(pDev->pHandle,pArray,pValue) != PH7_OK ){
		/* php's fstat() is FALSE when the device could not answer, and says
		 * nothing about it -- php://output has no descriptor to stat. */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php answers the same thirteen fields twice -- numeric 0..12, then named
	 * (PH7_VfsStatDoubleUp); fstat() is stat()'s answer for an open handle and
	 * had the same missing half. */
	{
		ph7_value *pFull = ph7_context_new_array(pCtx);
		if( pFull && PH7_VfsStatDoubleUp(pArray,pFull) == PH7_OK ){
			ph7_result_value(pCtx,pFull);
			return PH7_OK;
		}
	}
	/* Return the freshly created array */
	ph7_result_value(pCtx,pArray);
	/* Don't worry about freeing memory here,everything will be
	 * released automatically as soon we return from this function.
	 */
	return PH7_OK;
}
/*
 * php's socket ops report a failed send THEMSELVES, as an E_NOTICE naming the
 * count, the errno and its text, before the caller ever sees the false — so a
 * write to a peer that has gone is diagnosed rather than silent. Defined with
 * the socket device further down; the write paths that can reach a socket call
 * it where php's own do.
 */
static void SockReportWriteFailure(ph7_context *pCtx,io_private *pDev,int nLen);
/*
 * int fwrite(resource $handle,string $string[,int $length])
 *  Writes the contents of string to the file stream pointed to by handle.
 * Parameters
 *  $handle
 *   The file pointer.
 *  $string
 *   The string that is to be written.
 *  $length
 *   If the length argument is given, writing will stop after length bytes have been written
 *   or the end of string is reached, whichever comes first.
 * Return
 *  Returns the number of bytes written, or FALSE on error.
 */
PH7_PRIVATE int PH7_builtin_fwrite(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zString;
	io_private *pDev;
	int nLen,n;
	int rc;
	if( nArg < 2 ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Expecting an IO handle");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's two TypeErrors, in place of the legacy warn-and-false. */
	pDev = PH7_StreamHandleArg(pCtx,apArg[0],1,"stream",&rc);
	if( pDev == 0 ){
		return rc;
	}
	/* Point to the target IO stream device */
	if( StreamRefuseUnwritable(pCtx,pDev) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the data to write */
	zString = ph7_value_to_string(apArg[1],&nLen);
	if( nArg > 2 && !ph7_value_is_null(apArg[2]) ){
		/* Maximum data length to write, read at 64-bit width so a large limit
		 * (PHP_INT_MAX as "no limit" is a common idiom) does not truncate to a
		 * negative int. php 8: NULL means "no limit" and a NEGATIVE $length
		 * writes NOTHING and returns 0 (probed; PHL used to ignore a negative
		 * and write the whole string). */
		sxi64 nMax = ph7_value_to_int64(apArg[2]);
		if( nMax < 0 ){
			nLen = 0;
		}else if( nMax < (sxi64)nLen ){
			nLen = (int)nMax;
		}
	}
	if( nLen < 1 ){
		/* Nothing to write */
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	/* The device sits PAST what the readers pulled ahead: php writes at the
	 * LOGICAL position (fgets() then fwrite() overwrites what fgets left
	 * unread) — the ftell()/SEEK_CUR rule, applied to the write. */
	StreamSeekBackForWrite(pDev);
	/* Perform the requested operation */
	n = (int)PH7_StreamWrite(pDev,(const void *)zString,nLen);
	if( n <  0 ){
		/* IO error,return FALSE */
		SockReportWriteFailure(pCtx,pDev,nLen);
		ph7_result_bool(pCtx,0);
	}else{
		/* #Bytes written */
		ph7_result_int(pCtx,n);
	}
	return PH7_OK;
}
/*
 * Write flock()'s optional by-reference &$would_block out-param. php writes it on
 * every call that does not throw — including the ones that answer FALSE — so a
 * script can tell contention (1) from a plain failure (0).
 */
static void FlockStoreWouldBlock(ph7_context *pCtx,int nArg,ph7_value **apArg,int bWouldBlock)
{
	ph7_value sVal;
	if( nArg < 3 ){
		return;
	}
	PH7_MemObjInitFromInt(pCtx->pVm,&sVal,bWouldBlock ? 1 : 0);
	PH7_VmStoreArgByRef(pCtx->pVm,apArg[2],&sVal);
	PH7_MemObjRelease(&sVal);
}
/*
 * bool flock(resource $handle,int $operation[,int &$would_block])
 *  Portable advisory file locking.
 * Parameters
 *  $handle
 *   The file pointer.
 *  $operation
 *   operation is one of the following:
 *      LOCK_SH to acquire a shared lock (reader).
 *      LOCK_EX to acquire an exclusive lock (writer).
 *      LOCK_UN to release a lock (shared or exclusive).
 *   optionally OR'd with LOCK_NB to fail immediately instead of waiting.
 *  &$would_block
 *   Set to 1 when a LOCK_NB request was refused because another holder has the
 *   file, 0 otherwise. php writes it on every call that does not throw.
 * Return
 *  Returns TRUE on success or FALSE on failure.
 */
PH7_PRIVATE int PH7_builtin_flock(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const ph7_io_stream *pStream;
	io_private *pDev;
	int nLock;
	int rc;
	if( nArg < 2 ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Expecting an IO handle");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's two TypeErrors, in place of the legacy warn-and-false. */
	pDev = PH7_StreamHandleArg(pCtx,apArg[0],1,"stream",&rc);
	if( pDev == 0 ){
		return rc;
	}
	/* Requested lock operation. php 8 validates it BEFORE the stream's lock
	 * support is considered: the low two bits select the action (its bison
	 * table is act = operation & 3), 0 is invalid, and every higher bit except
	 * LOCK_NB is ignored (flock($f,99) is LOCK_UN in php). */
	nLock = ph7_value_to_int(apArg[1]);
	if( (nLock & 3) == 0 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"flock(): Argument #2 ($operation) must be one of LOCK_SH, LOCK_EX, or LOCK_UN");
	}
	pDev = PH7_StreamUnwrap(pDev);
	/* Point to the target IO stream device */
	pStream = pDev->pStream;
	if( pStream != 0 && pDev->pHandle != 0 && IoPrivateIsUwrap(pStream) ){
		/* A userland wrapper is handed php's own operation value, the action
		 * and LOCK_NB alone -- `flock($f, -1)` asks for 7, LOCK_UN|LOCK_NB. */
		rc = UwrapLockOp(pDev->pHandle,(nLock & 3) | (nLock & 4));
		FlockStoreWouldBlock(pCtx,nArg,apArg,0);
		ph7_result_bool(pCtx,rc == 0);
		return PH7_OK;
	}
	if( pStream == 0 || (pStream->xLock == 0 && PH7_StreamPosixFd(pDev) < 0) ){
		/* php returns FALSE silently when the stream does not support locking
		 * (php://memory & co) — no warning. It still writes $would_block. A
		 * device with no lock operation of its own but a descriptor
		 * (php://stdout, a pipe) is locked AT the descriptor, as php does. */
		FlockStoreWouldBlock(pCtx,nArg,apArg,0);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/*
	 * Translate php's operation (LOCK_SH=1, LOCK_EX=2, LOCK_UN=3, optionally
	 * |LOCK_NB=4) into the xLock() vtable value space documented in ph7.h.
	 */
	{
		int iOp = nLock & 3;
		int bNoBlock = (nLock & 4 /* LOCK_NB */) != 0;
		if( iOp == 3 /* LOCK_UN */ ){
			nLock = -1;
		}else if( iOp == 2 /* LOCK_EX */ ){
			nLock = bNoBlock ? PH7_IO_LOCK_EX_NB : PH7_IO_LOCK_EX;
		}else{
			nLock = bNoBlock ? PH7_IO_LOCK_SH_NB : PH7_IO_LOCK_SH;
		}
	}
	/* Lock operation */
	rc = pStream->xLock ? pStream->xLock(pDev->pHandle,nLock)
		: PH7_StreamFdLock(PH7_StreamPosixFd(pDev),nLock);
	/* A refused non-blocking request is php's $would_block: FALSE, and the
	 * out-param tells the script it was contention rather than an IO error. */
	FlockStoreWouldBlock(pCtx,nArg,apArg,rc == SXERR_BUSY);
	/* IO result */
	ph7_result_bool(pCtx,rc == PH7_OK);
	return PH7_OK;
}
/*
 * int fpassthru(resource $handle)
 *  Output all remaining data on a file pointer.
 * Parameters
 *  $handle
 *   The file pointer.
 * Return
 *  Total number of characters read from handle and passed through
 *  to the output on success or FALSE on failure.
 */
PH7_PRIVATE int PH7_builtin_fpassthru(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	io_private *pDev;
	ph7_int64 n,nRead;
	char zBuf[8192];
	int rc;
	if( nArg < 1 ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Expecting an IO handle");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's two TypeErrors, in place of the legacy warn-and-false. */
	pDev = PH7_StreamHandleArg(pCtx,apArg[0],1,"stream",&rc);
	if( pDev == 0 ){
		return rc;
	}
	if( !StreamHasReader(pDev) ){
		/* php's fpassthru() reports the FAILING READ's own -1 when nothing was
		 * passed through, which is what a handle with no reader gives. */
		ph7_result_int(pCtx,-1);
		return PH7_OK;
	}
	/* Perform the requested operation */
	nRead = 0;
	for(;;){
		n = PH7_StreamRead(pDev,zBuf,sizeof(zBuf));
		if( n < 1 ){
			/* Error or EOF */
			StreamReportReadFailure(pCtx,pDev);
			if( n < 0 && nRead == 0 ){
				/* php answers the failing read's own -1 when NOTHING was passed
				 * through; a failure after some bytes reports those bytes. */
				ph7_result_int64(pCtx,-1);
				return PH7_OK;
			}
			break;
		}
		/* Increment the read counter */
		nRead += n;
		/* Output the bytes THIS read produced. Handing the running total to
		 * ph7_context_output() instead read past the end of zBuf from the second
		 * chunk on (an out-of-bounds read) and wrote the overrun to the output:
		 * a 12000-byte file passed through as 20189 bytes of file-plus-garbage. */
		rc = ph7_context_output(pCtx,zBuf,(int)n);
		if( rc == PH7_ABORT ){
			/* Consumer callback request an operation abort */
			break;
		}
	}
	/* Total number of bytes readen */
	ph7_result_int64(pCtx,nRead);
	return PH7_OK;
}
/* CSV writer private data */
struct csv_data
{
	int delimiter;     /* Delimiter. Default ',' */
	int enclosure;     /* Enclosure. Default '"' */
	int escape;        /* Escape, or PH7_CSV_NO_ESCAPE when "" disabled it */
	SyBlob *pLine;     /* The line being built */
	sxu32 nCount;      /* Fields still to write after this one */
	ph7_context *pCtx; /* Call context (the field cast's diagnostics) */
	ph7_class *pOwed;  /* First field class that could not be coerced */
};
/*
 * The following callback is used by fputcsv() to walk the $fields array and
 * append each entry to the line under construction. It is a port of php's own
 * php_fputcsv (ext/standard/file.c), and the parts a re-derivation gets wrong
 * are all here:
 *  - WHICH fields are enclosed. php quotes a field containing the delimiter,
 *    the enclosure, the escape (when one is enabled) or any of \n, \r, \t and
 *    SPACE. PH7 tested the first two only, so a field with an embedded newline
 *    was written raw and became two CSV ROWS on the way back in.
 *  - HOW an embedded enclosure is written: doubled, unless the escape character
 *    came immediately before it (then the pair is passed through as-is and the
 *    escape does NOT arm again for the byte after).
 *  - that an EMPTY field is still a field. PH7 returned early for a zero-length
 *    value and skipped its delimiter with it, so `['', 'a']` wrote "a" -- one
 *    column where the caller wrote two, silently shifting every later column.
 * The delimiter goes BETWEEN fields, so it is written from the remaining count
 * rather than from a "not the first" flag: php appends it after every field but
 * the last, and an empty first field must still be followed by one.
 */
static int csv_write_callback(ph7_value *pKey,ph7_value *pValue,void *pUserData)
{
	struct csv_data *pData = (struct csv_data *)pUserData;
	const char *zData;
	int nLen,i;
	int bEnclose = 0;
	SXUNUSED(pKey); /* cc warning */
	/* php casts each field USER-VISIBLY: a field that is itself an array warns
	 * `Array to string conversion` and is written as "Array", and one that is an
	 * object with no __toString() is php's catchable Error -- where PHL wrote the
	 * placeholder "Object" into the file, in silence. */
	{
		ph7_class *pBad = PH7_ValueToStringUVDefer(pData->pCtx,pValue,&zData,&nLen);
		if( pBad && pData->pOwed == 0 ){
			pData->pOwed = pBad;
		}
	}
	for( i = 0 ; i < nLen ; ++i ){
		int c = (unsigned char)zData[i];
		if( c == pData->delimiter || c == pData->enclosure
		 || (pData->escape != PH7_CSV_NO_ESCAPE && c == pData->escape)
		 || c == '\n' || c == '\r' || c == '\t' || c == ' ' ){
			bEnclose = 1;
			break;
		}
	}
	if( bEnclose ){
		char cEnc = (char)pData->enclosure;
		int bEscaped = 0;
		SyBlobAppend(pData->pLine,(const void *)&cEnc,sizeof(char));
		for( i = 0 ; i < nLen ; ++i ){
			char c = zData[i];
			if( pData->escape != PH7_CSV_NO_ESCAPE && (unsigned char)c == pData->escape ){
				bEscaped = 1;
			}else if( !bEscaped && (unsigned char)c == pData->enclosure ){
				SyBlobAppend(pData->pLine,(const void *)&cEnc,sizeof(char));
			}else{
				bEscaped = 0;
			}
			SyBlobAppend(pData->pLine,(const void *)&c,sizeof(char));
		}
		SyBlobAppend(pData->pLine,(const void *)&cEnc,sizeof(char));
	}else if( nLen > 0 ){
		SyBlobAppend(pData->pLine,(const void *)zData,(sxu32)nLen);
	}
	if( pData->nCount > 0 ){
		pData->nCount--;
	}
	if( pData->nCount > 0 ){
		char cDel = (char)pData->delimiter;
		SyBlobAppend(pData->pLine,(const void *)&cDel,sizeof(char));
	}
	return PH7_OK;
}
/*
 * int|false fputcsv(resource $stream, array $fields, string $separator = ',',
 *                   string $enclosure = '"', string $escape = '\\',
 *                   string $eol = "\n")
 *  Format line as CSV and write to file pointer.
 * Parameters
 *  $stream
 *   Open file handle.
 *  $fields
 *   An array of values.
 *  $separator
 *   The optional separator parameter sets the field delimiter (one character only).
 *  $enclosure
 *   The optional enclosure parameter sets the field enclosure (one character only).
 *  $escape
 *   The escape character (one character), or "" to disable escaping entirely.
 *  $eol
 *   php 8.1's line ending. It is "\n" on EVERY platform -- php does not follow
 *   the host's convention here, and PHL used to write CRLF on Windows, so the
 *   same program produced a different FILE depending on where it ran.
 * Return
 *  The number of bytes written, or FALSE when the write fails. The count was
 *  missing entirely (the call answered NULL), so the documented
 *  `if (fputcsv(...) === false)` check never fired and a caller totalling the
 *  bytes it wrote added nothing.
 */
PH7_PRIVATE int PH7_builtin_fputcsv(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	struct csv_data sCsv;
	io_private *pDev;
	SyBlob sLine;
	const char *zEol = "\n";
	int nEol = 1;
	ph7_int64 nWr;
	int rcArg;   /* the handle screen's; the CSV screens below shadow `rc` */
	if( nArg < 2 ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Missing/Invalid arguments");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's two TypeErrors, in place of the legacy warn-and-false. */
	pDev = PH7_StreamHandleArg(pCtx,apArg[0],1,"stream",&rcArg);
	if( pDev == 0 ){
		return rcArg;
	}
	if( !ph7_value_is_array(apArg[1]) ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Missing/Invalid arguments");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the target IO stream device */
	if( StreamRefuseUnwritable(pCtx,pDev) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Set default csv separator */
	sCsv.delimiter = ',';
	sCsv.enclosure = '"';
	sCsv.escape = '\\';
	if( nArg > 2 ){
		sxi32 rc = PH7_CsvCharArg(pCtx,apArg[2],3,"separator",0,&sCsv.delimiter);
		if( rc != PH7_OK ){
			return rc;
		}
		if( nArg > 3 ){
			rc = PH7_CsvCharArg(pCtx,apArg[3],4,"enclosure",0,&sCsv.enclosure);
			if( rc != PH7_OK ){
				return rc;
			}
			if( nArg > 4 ){
				rc = PH7_CsvCharArg(pCtx,apArg[4],5,"escape",1,&sCsv.escape);
				if( rc != PH7_OK ){
					return rc;
				}
				if( nArg > 5 ){
					/* $eol takes ANY string, the empty one included -- it is not
					 * a single-character argument like the three above. */
					zEol = ph7_value_to_string(apArg[5],&nEol);
				}
			}
		}
	}
	/* php builds the whole line first and writes it ONCE, which is what makes the
	 * byte count meaningful and keeps a partly-written row off the stream. */
	SyBlobInit(&sLine,&pCtx->pVm->sAllocator);
	sCsv.pLine = &sLine;
	sCsv.nCount = (sxu32)ph7_array_count(apArg[1]);
	sCsv.pCtx = pCtx;
	sCsv.pOwed = 0;
	ph7_array_walk(apArg[1],csv_write_callback,&sCsv);
	if( nEol > 0 ){
		SyBlobAppend(&sLine,(const void *)zEol,(sxu32)nEol);
	}
	/* Write at the LOGICAL position, not the device one -- the same rule
	 * PH7_builtin_fwrite applies after a buffered read (fgets() then
	 * fputcsv() overwrites what fgets left unread). */
	StreamSeekBackForWrite(pDev);
	nWr = PH7_StreamWrite(pDev,(const void *)SyBlobData(&sLine),
		(ph7_int64)SyBlobLength(&sLine));
	if( nWr < 0 ){
		SockReportWriteFailure(pCtx,pDev,(int)SyBlobLength(&sLine));
	}
	SyBlobRelease(&sLine);
	if( nWr < 0 ){
		ph7_result_bool(pCtx,0);
	}else{
		ph7_result_int64(pCtx,nWr);
	}
	if( sCsv.pOwed ){
		/* php writes the line first and reports the field it could not stringify
		 * afterwards; raising it during the build would put the catch's own
		 * output in front of the row. */
		return PH7_VmThrowException(pCtx,"Error",
			"Object of class %.*s could not be converted to string",
			(int)sCsv.pOwed->sDisp.nByte,sCsv.pOwed->sDisp.zString);
	}
	return PH7_OK;
}
/*
 * fprintf,vfprintf private data.
 * An instance of the following structure is passed to the formatted
 * input consumer callback defined below.
 */
typedef struct fprintf_data fprintf_data;
struct fprintf_data
{
	io_private *pIO;        /* IO stream */
	SyBlob sOut;            /* the formatted string, written ONCE when it is whole */
	ph7_int64 nCount;       /* Total bytes FORMATTED (php's answer, not the bytes
	                         * the device took: php builds the whole string, writes
	                         * it once and returns its length whatever the write
	                         * did) */
	int bNoWriter;          /* the stream has no writer AT ALL (-1: not asked
	                         * yet). php asks at its one write, after the format
	                         * and every warning it raised, and only when there
	                         * is something to write; then it is announced once
	                         * and the text dropped */
	int bRefused;           /* the format was refused: php writes nothing and
	                         * asks nothing */
	int bIoErr;             /* the device refused, so stop feeding it -- but this
	                         * is an IO failure and not a mid-format THROW, and the
	                         * caller must not confuse the two */
};
/*
 * Callback [i.e: Formatted input consumer] for the fprintf function.
 */
static void fprintfFlush(ph7_context *pCtx,fprintf_data *pFdata);
static int fprintfConsumer(ph7_context *pCtx,const char *zInput,int nLen,void *pUserData)
{
	fprintf_data *pFdata = (fprintf_data *)pUserData;
	if( zInput == 0 ){
		if( nLen < 0 ){
			/* refused: none of it is written */
			SyBlobReset(&pFdata->sOut);
			pFdata->bRefused = 1;
			return PH7_OK;
		}
		/* the format is whole: write it now, ahead of the throw that follows */
		fprintfFlush(pCtx,pFdata);
		return PH7_OK;
	}
	/* php's fprintf() formats the whole string first and writes it once, so
	 * a warning a conversion raises comes out before any of the bytes, and the
	 * LENGTH it answers is the same whether the stream took them or refused
	 * them all -- `fprintf($dir, "a%sb", "q")` is 3 */
	pFdata->nCount += nLen;
	SyBlobAppend(&pFdata->sOut,(const void *)zInput,(sxu32)nLen);
	return PH7_OK;
}
/* Write what the format produced, once; a refused write is reported and the
 * length is still the formatted one. */
static void fprintfFlush(ph7_context *pCtx,fprintf_data *pFdata)
{
	sxu32 nLen = SyBlobLength(&pFdata->sOut);
	if( pFdata->bRefused || nLen == 0 ){
		return;
	}
	if( pFdata->bNoWriter < 0 ){
		pFdata->bNoWriter = StreamRefuseUnwritable(pCtx,pFdata->pIO);
	}
	if( pFdata->bNoWriter ){
		SyBlobReset(&pFdata->sOut);
		return;
	}
	if( PH7_StreamWrite(pFdata->pIO,SyBlobData(&pFdata->sOut),(ph7_int64)nLen) < 0 ){
		SockReportWriteFailure(pCtx,pFdata->pIO,(ph7_int64)nLen);
		pFdata->bIoErr = 1;
	}
	SyBlobReset(&pFdata->sOut);
}
/*
 * int fprintf(resource $handle,string $format[,mixed $args [, mixed $... ]])
 *  Write a formatted string to a stream.
 * Parameters
 *  $handle
 *   The file pointer.
 *  $format
 *   String format (see sprintf()).
 * Return
 *  The length of the written string.
 */
PH7_PRIVATE int PH7_builtin_fprintf(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	fprintf_data sFdata;
	const char *zFormat;
	io_private *pDev;
	int nLen;
	if( nArg < 2 ){
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Invalid arguments");
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	{
		/* php: the $stream argument is refused BEFORE $format and $values -- a
		 * non-resource names the type it got, and one whose device is gone is
		 * "must be an open stream resource". Both are TypeErrors, not the
		 * warn-and-return-0 this door used to give. */
		int rcs;
		pDev = PH7_StreamHandleArg(pCtx,apArg[0],1,"stream",&rcs);
		if( pDev == 0 ){
			return rcs;
		}
	}
	/* PHP 8: a non-string-coercible $format (array/object/resource) is a TypeError (#2). */
	{
		sxi32 rcf = PH7_FormatCheckFormatArg(pCtx,apArg[1],2);
		if( rcf != PH7_OK ){
			return rcf;
		}
	}
	/* Extract the string format (scalars/null coerce). */
	zFormat = ph7_value_to_string(apArg[1],&nLen);
	if( nLen < 1 ){
		/* Empty string,return zero */
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	/* Prepare our private data */
	sFdata.nCount = 0;
	sFdata.pIO = pDev;
	sFdata.bIoErr = 0;
	/* A handle with no writer at all is announced at the write (fprintfFlush) */
	sFdata.bNoWriter = -1;
	sFdata.bRefused = 0;
	/* Format the string */
	{
	sxi32 rcv;
	SyBlobInit(&sFdata.sOut,&pCtx->pVm->sAllocator);
	rcv = PH7_InputFormat(fprintfConsumer,pCtx,zFormat,nLen,nArg - 1,&apArg[1],(void *)&sFdata,FALSE,2);
	fprintfFlush(pCtx,&sFdata);
	SyBlobRelease(&sFdata.sOut);
	/* Return total number of bytes written */
	ph7_result_int64(pCtx,sFdata.nCount);
	/* A %s argument that could not be coerced raised php's Error mid-format; the
	 * bytes still went to the stream, as php's do, so report the throw last. A
	 * refused DEVICE is not that: php answers the length either way. */
	if( rcv != SXRET_OK && !sFdata.bIoErr ){
		pCtx->nThrowRc = rcv;
		return rcv;
	}
	}
	return PH7_OK;
}
/*
 * int vfprintf(resource $handle,string $format,array $args)
 *  Write a formatted string to a stream.
 * Parameters
 *  $handle
 *   The file pointer.
 *  $format
 *   String format (see sprintf()).
 * $args
 *   User arguments.
 * Return
 *  The length of the written string.
 */
PH7_PRIVATE int PH7_builtin_vfprintf(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	fprintf_data sFdata;
	const char *zFormat;
	ph7_hashmap *pMap;
	io_private *pDev;
	SySet sArg;
	int n,nLen;
	if( nArg < 3 ){
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Invalid arguments");
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	{
		/* php: the $stream argument is refused BEFORE $format and $values -- a
		 * non-resource names the type it got, and one whose device is gone is
		 * "must be an open stream resource". Both are TypeErrors, not the
		 * warn-and-return-0 this door used to give. */
		int rcs;
		pDev = PH7_StreamHandleArg(pCtx,apArg[0],1,"stream",&rcs);
		if( pDev == 0 ){
			return rcs;
		}
	}
	/* PHP 8 checks argument types left-to-right: $format (#2) then $values (#3). */
	{
		sxi32 rcf = PH7_FormatCheckFormatArg(pCtx,apArg[1],2);
		if( rcf != PH7_OK ){
			return rcf;
		}
	}
	if( !ph7_value_is_array(apArg[2]) ){
		/* PHP 8: a non-array $values is a catchable TypeError. */
		char zBuf[64];
		return PH7_VmThrowException(pCtx,"TypeError",
			"vfprintf(): Argument #3 ($values) must be of type array, %s given",
			VmValueGivenName(apArg[2],zBuf,sizeof(zBuf)));
	}
	/* Extract the string format */
	zFormat = ph7_value_to_string(apArg[1],&nLen);
	if( nLen < 1 ){
		/* Empty string,return zero */
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	/* Point to hashmap */
	pMap = (ph7_hashmap *)apArg[2]->x.pOther;
	/* Extract arguments from the hashmap */
	n = PH7_HashmapValuesToSet(pMap,&sArg);
	/* Prepare our private data */
	sFdata.nCount = 0;
	sFdata.pIO = pDev;
	sFdata.bIoErr = 0;
	/* A handle with no writer at all is announced at the write (fprintfFlush) */
	sFdata.bNoWriter = -1;
	sFdata.bRefused = 0;
	/* Format the string */
	{
	sxi32 rcv;
	SyBlobInit(&sFdata.sOut,&pCtx->pVm->sAllocator);
	rcv = PH7_InputFormat(fprintfConsumer,pCtx,zFormat,nLen,n,(ph7_value **)SySetBasePtr(&sArg),(void *)&sFdata,TRUE,1);
	fprintfFlush(pCtx,&sFdata);
	SyBlobRelease(&sFdata.sOut);
	/* Return total number of bytes written*/
	ph7_result_int64(pCtx,sFdata.nCount);
	SySetRelease(&sArg);
	/* A %s argument that could not be coerced raised php's Error mid-format; the
	 * bytes still went to the stream, as php's do, so report the throw last. A
	 * refused DEVICE is not that: php answers the length either way. */
	if( rcv != SXRET_OK && !sFdata.bIoErr ){
		pCtx->nThrowRc = rcv;
		return rcv;
	}
	}
	return PH7_OK;
}
/*
 * Convert open modes (string passed to the fopen() function) [i.e: 'r','w+','a',...] into PH7 flags.
 * According to the PHP reference manual:
 *  The mode parameter specifies the type of access you require to the stream. It may be any of the following
 *   'r' 	Open for reading only; place the file pointer at the beginning of the file.
 *   'r+' 	Open for reading and writing; place the file pointer at the beginning of the file.
 *   'w' 	Open for writing only; place the file pointer at the beginning of the file and truncate the file
 *          to zero length. If the file does not exist, attempt to create it.
 *   'w+' 	Open for reading and writing; place the file pointer at the beginning of the file and truncate
 *              the file to zero length. If the file does not exist, attempt to create it.
 *   'a' 	Open for writing only; place the file pointer at the end of the file. If the file does not
 *         exist, attempt to create it.
 *   'a+' 	Open for reading and writing; place the file pointer at the end of the file. If the file does
 *          not exist, attempt to create it.
 *   'x' 	Create and open for writing only; place the file pointer at the beginning of the file. If the file
 *         already exists,
 *         the fopen() call will fail by returning FALSE and generating an error of level E_WARNING. If the file
 *         does not exist attempt to create it. This is equivalent to specifying O_EXCL|O_CREAT flags for
 *         the underlying open(2) system call.
 *   'x+' 	Create and open for reading and writing; otherwise it has the same behavior as 'x'.
 *   'c' 	Open the file for writing only. If the file does not exist, it is created. If it exists, it is neither truncated
 *          (as opposed to 'w'), nor the call to this function fails (as is the case with 'x'). The file pointer
 *          is positioned on the beginning of the file.
 *          This may be useful if it's desired to get an advisory lock (see flock()) before attempting to modify the file
 *          as using 'w' could truncate the file before the lock was obtained (if truncation is desired, ftruncate() can
 *          be used after the lock is requested).
 *   'c+' 	Open the file for reading and writing; otherwise it has the same behavior as 'c'.
 */
/*
 * php's php_stream_parse_fopen_modes, which is narrower than the list above
 * reads: only the FIRST character decides, it must be one of `r w a x c` in
 * LOWER case, and everything after it is SCANNED -- `+` anywhere makes the
 * open read-write, `b`/`t` anywhere pick the translation mode, and any other
 * byte is ignored. Anything else is refused OUTRIGHT, which is what the -1
 * answer is for; the empty mode is one of them.
 *
 * The chunk read only the first TWO characters and had its own idea of both
 * halves, so six ordinary spellings opened the wrong way in silence: `rb+`,
 * `ab+` and `cb+` -- the `+` is not in position two -- were opened read-only
 * or write-only, `rw` was READ-WRITE where php gives read-only, `wr`
 * likewise, and an unknown or upper-case mode was accepted with a PH7-ism
 * notice and a read-only open where php refuses the call.
 */
static int StrModeToFlags(const char *zMode,int nLen,int *piFlags)
{
	int iFlag,i;
	int bPlus = 0,bBin = 0,bText = 0;
	if( nLen < 1 ){
		return -1;
	}
	switch( zMode[0] ){
		case 'r':
			/* Read-only access */
			iFlag = PH7_IO_OPEN_RDONLY;
			break;
		case 'w':
			/* Overwrite mode; create the file if it is not there */
			iFlag = PH7_IO_OPEN_WRONLY|PH7_IO_OPEN_TRUNC|PH7_IO_OPEN_CREATE;
			break;
		case 'a':
			/* Append mode; create the file if it is not there */
			iFlag = PH7_IO_OPEN_WRONLY|PH7_IO_OPEN_APPEND|PH7_IO_OPEN_CREATE;
			break;
		case 'x':
			/* Exclusive create: fails when the file already exists. EXCL is left
			 * to imply the creation on its own -- the device decoders test
			 * CREATE first, so setting both would drop the O_EXCL. */
			iFlag = PH7_IO_OPEN_WRONLY|PH7_IO_OPEN_EXCL;
			break;
		case 'c':
			/* Create if absent, and neither truncate nor fail if present */
			iFlag = PH7_IO_OPEN_WRONLY|PH7_IO_OPEN_CREATE;
			break;
		default:
			return -1;
	}
	for( i = 1 ; i < nLen ; ++i ){
		if( zMode[i] == '+' ){
			bPlus = 1;
		}else if( zMode[i] == 'b' ){
			bBin = 1;
		}else if( zMode[i] == 't' ){
			bText = 1;
		}
	}
	if( bPlus ){
		iFlag &= ~(PH7_IO_OPEN_RDONLY|PH7_IO_OPEN_WRONLY);
		iFlag |= PH7_IO_OPEN_RDWR;
	}
	/* php's `b` wins over `t` when both are named, and binary is its default. */
	if( bText && !bBin ){
		iFlag |= PH7_IO_OPEN_TEXT|PH7_IO_OPEN_CRLF;
	}else{
		iFlag |= PH7_IO_OPEN_BINARY;
	}
	*piFlags = iFlag;
	return 0;
}
/*
 * The same grammar, for a door that has to know whether a mode is php's before
 * deciding whose refusal to raise: gzopen() reports the sentence above for a
 * letter php does not know, and libz's own flat failure for one php takes and
 * libz has no direction for. Answers 1 when php would accept the mode.
 */
PH7_PRIVATE int PH7_StreamModeIsValid(const char *zMode,int nLen,int *piFlags)
{
	return StrModeToFlags(zMode,nLen,piFlags) == 0;
}
/*
 * Initialize the IO private structure.
 */
PH7_PRIVATE void InitIOPrivate(ph7_vm *pVm,const ph7_io_stream *pStream,io_private *pOut)
{
	pOut->iHead = IO_PRIVATE_HEAD_MAGIC;
	pOut->pStream = pStream;
	SyBlobInit(&pOut->sBuffer,&pVm->sAllocator);
	pOut->nOfft = 0;
	SyBlobInit(&pOut->sUri,&pVm->sAllocator);
	pOut->zMode[0] = 0;
	pOut->bEof = 0;
	pOut->iLastReadErr = 0;
	pOut->bDir = 0;
	pOut->nNoClose = 0;
	pOut->bPersist = 0;
	pOut->pShutVm = 0;
	pOut->bUnlinkOnClose = 0;
	pOut->nChunk = 8192; /* php's own default, and what stream_set_chunk_size() reports first */
	pOut->nRdBufLen = 0;
	pOut->nRdWritePos = 0;
	pOut->bNonBlock = 0;
	pOut->bHasTimeout = 0;
	pOut->bTimedOut = 0;
	pOut->pReadFilters = 0;
	pOut->pWriteFilters = 0;
	pOut->bFiltDone = 0;
	pOut->bFiltErr = 0;
	pOut->iFiltPos = 0;
	pOut->iPos = 0;
	pOut->bPosSeeded = 0;
	pOut->pCtxRes = 0;
	SyBlobInit(&pOut->sFilt,&pVm->sAllocator);
	pOut->nFiltOfft = 0;
	/* No ph7_value names it yet: the opener's own result value takes the first
	 * count, and a handle a NON-value holder keeps takes one of its own. */
	pOut->nValRef = 0;
	pOut->pOwnerVm = pVm;
	pOut->bHeld = 0;
	/* Set the magic number */
	pOut->iMagic = IO_PRIVATE_MAGIC;
}
/*
 * The counted-resource header behind a raw resource pointer, or 0 when there is
 * none. Every resource this engine hands out opens with an io_private header,
 * so iHead is in bounds for all of them and iMagic then says WHICH kind; only
 * the kinds whose LAST holder has something to release answer here: a live
 * stream, a stream context, a stream filter -- before or after it left its
 * chain -- the two brigade handles that live inside a filter, a closed stream
 * and a process handle. A bucket token falls through and stays uncounted.
 */
static void StreamCtxDestroy(phl_stream_ctx *pRes);
static io_private * ResCountedHead(void *pResource)
{
	io_private *pDev = (io_private *)pResource;
	if( pDev == 0 || pDev->iHead != IO_PRIVATE_HEAD_MAGIC ){
		return 0;
	}
	if( pDev->iMagic == IO_PRIVATE_MAGIC || pDev->iMagic == STREAM_CTX_MAGIC
	 || pDev->iMagic == STREAM_FILTER_MAGIC || pDev->iMagic == STREAM_FILTER_CLOSED_MAGIC
	 || pDev->iMagic == STREAM_BRIGADE_MAGIC ){
		return pDev;
	}
	if( (pDev->iMagic == IO_PRIVATE_CLOSED_MAGIC || pDev->iMagic == PROC_PRIVATE_MAGIC) && pDev->pOwnerVm ){
		/* A closed stream -- or process -- stays counted, so its last value can
		 * free it; a live process's last value is php's destructor. */
		return pDev;
	}
	return 0;
}
/*
 * The last value naming a closed stream is gone: give the struct back. php's
 * stream is freed with its last reference; this one used to be kept stamped
 * closed for good, so every fopen()/opendir()/tmpfile() of a run held ~350
 * bytes to the end of it. A persistent stream, one a non-value holder keeps
 * (bHeld) and one with no owning VM are left as they were.
 */
static void StreamFreeClosed(io_private *pDev)
{
	ph7_vm *pVm = pDev->pOwnerVm;
	if( pVm == 0 || pDev->bHeld || pDev->bPersist || pDev->iMagic != IO_PRIVATE_CLOSED_MAGIC ){
		return;
	}
	if( pDev->pCtxRes ){
		/* the context this handle held a count on */
		void *pCtxRes = pDev->pCtxRes;
		pDev->pCtxRes = 0;
		PH7_StreamValueUnref(pCtxRes);
	}
	PH7_VmResourceForget(pVm,(void *)pDev);
	pDev->iHead = 0;
	pDev->iMagic = 0x2126;
	SyMemBackendFree(&pVm->sAllocator,pDev);
}
/* See ph7int.h. */
PH7_PRIVATE void PH7_StreamUnhold(io_private *pDev)
{
	pDev->bHeld = 0;
	if( pDev->iMagic == IO_PRIVATE_CLOSED_MAGIC && pDev->nValRef < 1 ){
		StreamFreeClosed(pDev);
	}
}
/*
 * Take one reference on a counted resource for a ph7_value that now names it.
 * Accepts any resource pointer; anything that is not counted falls through and
 * answers 0, which is how the value learns not to carry the mark.
 */
PH7_PRIVATE int PH7_StreamValueRef(void *pResource)
{
	io_private *pDev = ResCountedHead(pResource);
	if( pDev == 0 ){
		return 0;
	}
	pDev->nValRef++;
	return 1;
}
/*
 * Drop the reference a ph7_value held, and CLOSE the handle when it was the
 * last: php's stream layer closes a stream whose refcount reaches zero, so
 * `$h = fopen(...); $h = null;` releases the descriptor and a dropped
 * stream_socket_server() frees its port. The struct itself stays alive and
 * stamped closed, so a copy that outlives the close still reads
 * "resource (closed)" rather than freed memory -- the same contract fclose()
 * has always had here.
 *
 * A PERSISTENT stream is exempt: php keeps one open past its last holder, which
 * is the whole point of pfsockopen(). So are the three standard handles and any
 * device with no close entry point.
 */
PH7_PRIVATE void PH7_StreamValueUnref(void *pResource)
{
	io_private *pDev = ResCountedHead(pResource);
	if( pDev == 0 ){
		return;
	}
	if( pDev->nValRef < 1 ){
		/* Nobody counted this handle IN, so no count can say it is the last one
		 * out: a holder that writes a resource slot straight rather than through
		 * ph7_value_resource() owns its handle and closes it itself. Leaving it
		 * open is the answer this engine has always given. */
		return;
	}
	pDev->nValRef--;
	if( pDev->nValRef > 0 ){
		return;
	}
	if( pDev->iMagic == STREAM_CTX_MAGIC ){
		/* A CONTEXT has no descriptor to close: what its last holder releases
		 * is the context itself, which php frees the moment its refcount hits
		 * zero. Nothing can still see it -- every holder there is takes a
		 * count -- so the struct goes back rather than being stamped closed
		 * the way a stream's is. */
		StreamCtxDestroy((phl_stream_ctx *)pDev);
		return;
	}
	if( pDev->iMagic == STREAM_FILTER_MAGIC || pDev->iMagic == STREAM_FILTER_CLOSED_MAGIC
	 || pDev->iMagic == STREAM_BRIGADE_MAGIC ){
		/* A filter has two owners -- the chain it sits on and the values naming
		 * it -- so losing the last value is only half the question; the filter
		 * half answers the other. */
		PH7_StreamFilterValueGone(pDev);
		return;
	}
	if( pDev->iMagic == PROC_PRIVATE_MAGIC ){
		/* a process nobody proc_close()'d: php's resource destructor */
		PH7_ProcValueGone((void *)pDev);
		return;
	}
	if( pDev->iMagic == IO_PRIVATE_CLOSED_MAGIC ){
		/* closed already (fclose(), closedir()): nothing left but the struct */
		StreamFreeClosed(pDev);
		return;
	}
	if( pDev->bPersist || pDev->pStream == 0 ){
		return;
	}
	/* The write chain gets its closing call while the device is still open, the
	 * way fclose() does it. */
	PH7_StreamFilterReleaseChains(pDev);
	if( pDev->bDir ){
		if( pDev->pStream->xCloseDir ){
			pDev->pStream->xCloseDir(pDev->pHandle);
		}
	}else{
		PH7_StreamCloseHandle(pDev->pStream,pDev->pHandle);
	}
	MarkIOPrivateClosed(pDev);
	StreamFreeClosed(pDev);
}
/*
 * Record what the opener was asked for, for stream_get_meta_data()'s `uri` and
 * `mode` keys. php keeps the URI exactly as written (a relative path stays
 * relative) and the mode in a 16-byte field; passing a NULL/empty zUri leaves
 * the key out, which is how a popen() pipe reports no wrapper and no uri.
 */
PH7_PRIVATE void SetIOPrivateOpenedAs(io_private *pDev,const char *zUri,int nUriLen,const char *zMode,int nModeLen)
{
	if( pDev == 0 ){
		return;
	}
	SyBlobReset(&pDev->sUri);
	if( zUri && nUriLen > 0 ){
		SyBlobAppend(&pDev->sUri,zUri,(sxu32)nUriLen);
	}
	if( zMode && nModeLen > 0 ){
		if( nModeLen > (int)sizeof(pDev->zMode) - 1 ){
			nModeLen = (int)sizeof(pDev->zMode) - 1;
		}
		SyMemcpy(zMode,pDev->zMode,(sxu32)nModeLen);
		pDev->zMode[nModeLen] = 0;
	}else{
		pDev->zMode[0] = 0;
	}
}
/*
 * Release the IO private structure.
 */
static void ReleaseIOPrivate(ph7_context *pCtx,io_private *pDev)
{
	PH7_StreamFilterReleaseChains(pDev);
	SyBlobRelease(&pDev->sBuffer);
	SyBlobRelease(&pDev->sFilt);
	SyBlobRelease(&pDev->sUri);
	pDev->iHead = 0;  /* the chunk goes back to the pool: no probe may trust it */
	pDev->iMagic = 0x2126; /* Invalid magic number so we can detetct misuse */
	/* Release the whole structure */
	ph7_context_free_chunk(pCtx,pDev);
}
/*
 * Release a handle shell whose open FAILED: it never reached PHP, so nothing can
 * hold a copy and the chunk goes back. For a caller outside this unit (the
 * XMLWriter URI writer builds its own handle the way fopen does).
 */
PH7_PRIVATE void PH7_StreamReleaseUnopened(ph7_context *pCtx,io_private *pDev)
{
	ReleaseIOPrivate(pCtx,pDev);
}
/*
 * Mark a user-facing IO handle as closed while keeping the io_private alive.
 * The caller has already closed the underlying OS handle; we drop the work
 * buffer and stamp the closed magic so every ph7_value that still references
 * this handle sees a "resource (closed)" (php semantics). The struct is
 * reclaimed in bulk when the VM allocator is torn down. Freeing it here — as
 * fclose/closedir/pclose used to — would dangle the caller's copy (a latent,
 * pool-masked UAF) and keep reporting the handle open.
 */
PH7_PRIVATE void MarkIOPrivateClosed(io_private *pDev)
{
	/* A filter outliving its handle would keep answering is_resource() and hold
	 * a pointer to a closed device; every close path releases the chains before
	 * the device goes, and this is the backstop for one that forgets. */
	PH7_StreamFilterReleaseChains(pDev);
	if( pDev->pShutVm ){
		/* Closed before the end of the run: off the end-of-run list, so its
		 * struct can go with its last value. The list is in open order, which
		 * is the order the end of the run closes in, so the rest keep theirs. */
		ph7_vm *pUVm = pDev->pShutVm;
		io_private **apDev = (io_private **)SySetBasePtr(&pUVm->aShutClose);
		sxu32 n,nUsed = SySetUsed(&pUVm->aShutClose);
		if( pDev->bUnlinkOnClose && SyBlobLength(&pDev->sUri) > 0 ){
			/* A tmpfile() stream: closing it is what deletes the file */
			const ph7_vfs *pVfs = pUVm->pEngine->pVfs;
			SyBlobNullAppend(&pDev->sUri);
			if( pVfs && pVfs->xUnlink ){
				pVfs->xUnlink((const char *)SyBlobData(&pDev->sUri));
			}
		}
		for( n = 0 ; n < nUsed ; ++n ){
			if( apDev[n] == pDev ){
				for( ; n + 1 < nUsed ; ++n ){
					apDev[n] = apDev[n+1];
				}
				SySetTruncate(&pUVm->aShutClose,nUsed-1);
				break;
			}
		}
		pDev->pShutVm = 0;
	}
	SyBlobRelease(&pDev->sBuffer);
	SyBlobRelease(&pDev->sFilt);
	SyBlobRelease(&pDev->sUri);
	pDev->pHandle = 0;
	pDev->iMagic = IO_PRIVATE_CLOSED_MAGIC;
}
/*
 * The end of the run: close each stream on the end-of-run list the script left
 * open -- php closes every resource it still holds once the request's shutdown
 * functions, destructors and buffers are done, NEWEST first
 * (zend_close_rsrc_list walks the list in reverse). For a tmpfile() that
 * deletes its file; for a userland wrapper it is the stream_close() (or
 * dir_closedir()) call, made on an instance whose destructor has already run.
 */
/* Put a stream just opened on the end-of-run list when its close is something
 * the script can see: a tmpfile() (bUnlinkOnClose), a userland wrapper's, or one
 * carrying a filter (asked again as each filter is attached) -- or when nothing
 * else would ever close it: a directory handle holds the C library's DIR, which
 * the VM's wholesale release never reaches, so one still open at the end of the
 * run (as the handle opendir() remembers always is) leaked it, and a reused VM
 * leaked its descriptor too. */
PH7_PRIVATE void PH7_StreamShutdownWatch(ph7_vm *pVm,io_private *pDev)
{
	io_private *pInner = PH7_StreamUnwrap(pDev);
	if( pDev->pShutVm == 0 && !pDev->bPersist && pDev->pHandle
	 && (pDev->bUnlinkOnClose || pDev->bDir || IoPrivateIsUwrap(pDev->pStream)
	  || pDev->pReadFilters != 0 || pDev->pWriteFilters != 0
	  || (pInner && pInner != pDev && (pInner->pReadFilters != 0 || pInner->pWriteFilters != 0))) ){
		pDev->pShutVm = pVm;
		SySetPut(&pVm->aShutClose,(const void *)&pDev);
	}
}
PH7_PRIVATE void PH7_StreamShutdownClose(ph7_vm *pVm)
{
	/* Each close takes its stream off the list (MarkIOPrivateClosed), so the
	 * walk always takes the LAST entry -- which is also how a stream a close
	 * opened is the next to go, as php's walk restarts from the newest. */
	pVm->bInShutClose = 1;
	while( SySetUsed(&pVm->aShutClose) > 0 ){
		io_private **apDev = (io_private **)SySetBasePtr(&pVm->aShutClose);
		sxu32 nUsed = SySetUsed(&pVm->aShutClose);
		io_private *pDev = apDev[nUsed-1];
		if( pDev->iMagic != IO_PRIVATE_MAGIC || pDev->pShutVm == 0 || pDev->pStream == 0 ){
			SySetTruncate(&pVm->aShutClose,nUsed-1);
			continue;
		}
		PH7_StreamFilterReleaseChains(pDev);
		if( pDev->bDir ){
			if( pDev->pStream->xCloseDir ){
				pDev->pStream->xCloseDir(pDev->pHandle);
			}
		}else{
			PH7_StreamCloseHandle(pDev->pStream,pDev->pHandle);
		}
		MarkIOPrivateClosed(pDev);
	}
	pVm->bInShutClose = 0;
	SySetReset(&pVm->aShutClose);
	if( pVm->pLastDir ){
		/* opendir()'s remembered handle holds a count of its own, which nothing
		 * else lets go of: closed by the walk above, its struct goes with it */
		void *pLast = pVm->pLastDir;
		pVm->pLastDir = 0;
		PH7_StreamValueUnref(pLast);
	}
}
/*
 * Reset the IO private structure.
 */
static void ResetIOPrivate(io_private *pDev)
{
	SyBlobReset(&pDev->sBuffer);
	pDev->nOfft = 0;
	pDev->nRdWritePos = 0;
	/* A seek moves the DEVICE, so whatever the read chain had already produced
	 * from the old position is not what the new one answers. */
	SyBlobReset(&pDev->sFilt);
	pDev->nFiltOfft = 0;
	pDev->bFiltDone = 0;
	pDev->bFiltErr = 0;
	PH7_StreamFilterRewound(pDev);
	/* Every caller of this has just MOVED the device (a seek, a rewind, a
	 * truncate), and php clears the end-of-file flag on exactly those. */
	pDev->bEof = 0;
}
/* Forward declaration */

/*
 * resource fopen(string $filename,string $mode [,bool $use_include_path = false[,resource $context ]])
 *  Open a file,a URL or any other IO stream.
 * Parameters
 *  $filename
 *   If filename is of the form "scheme://...", it is assumed to be a URL and PHP will search
 *   for a protocol handler (also known as a wrapper) for that scheme. If no scheme is given
 *   then a regular file is assumed.
 *  $mode
 *   The mode parameter specifies the type of access you require to the stream
 *   See the block comment associated with the StrModeToFlags() for the supported
 *   modes.
 *  $use_include_path
 *   You can use the optional second parameter and set it to
 *   TRUE, if you want to search for the file in the include_path, too.
 *  $context
 *   A context stream resource.
 * Return
 *  File handle on success or FALSE on failure.
 */
/*
 * string|false stream_get_contents(resource $stream, int $maxLength = -1,
 *                                  int $offset = -1)
 *  Read the remaining contents of a stream into a string.
 */
PH7_PRIVATE int PH7_builtin_stream_get_contents(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const ph7_io_stream *pStream;
	io_private *pDev;
	ph7_int64 nMax = -1;
	ph7_int64 nLimit;
	char zBuf[4096];
	char *pDst;
	ph7_int64 nRead;
	int rc;
	if( nArg < 1 ){
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Expecting an IO handle");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's two TypeErrors, in place of the legacy warn-and-false. */
	pDev = PH7_StreamHandleArg(pCtx,apArg[0],1,"stream",&rc);
	if( pDev == 0 ){
		return rc;
	}
	pStream = pDev->pStream;
	if( pStream == 0 || pStream->xRead == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nArg > 1 && !ph7_value_is_null(apArg[1]) ){
		/* PHP 8 raises a catchable ValueError below -1; -1 (or the NULL
		 * default) means "read until EOF". */
		nMax = ph7_value_to_int64(apArg[1]);
		if( nMax < -1 ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"stream_get_contents(): Argument #2 ($length) must be greater than or equal to -1");
		}
	}
	if( nArg > 2 ){
		ph7_int64 iOfft = ph7_value_to_int64(apArg[2]);
		if( iOfft >= 0 && pStream->xSeek ){
			if( pStream->xSeek(pDev->pHandle,iOfft,0/*SEEK_SET*/) == PH7_OK ){
				/* A seek DISCARDS what was buffered ahead — the bytes belong to
				 * the position we just left. Without this the read below served
				 * the old position's leftovers and then continued from the new
				 * one. */
				ResetIOPrivate(pDev);
				StreamSeekLanded(pDev,iOfft,0/*SEEK_SET*/);
			}
		}
	}
	ph7_result_string(pCtx,"",0); /* seed an empty string result */
	nLimit = nMax;
	pDst = zBuf;
	if( (nLimit < 0 || nLimit >= 4*8192) && IoPrivateReadBuffered(pDev) ){
		/* php sizes a whole-stream read by the stream's stat first */
		ph7_int64 aVal[13];
		ph7_int64 nBufLen = 8192, nHave = 0;
		char *zWhole;
		if( UwrapStreamStat(pStream,pDev->pHandle,aVal) == 0 && aVal[7] > 0 ){
			ph7_int64 nRest = aVal[7] - PH7_StreamLogicalTell(pDev);
			nBufLen = (nRest > 0 ? nRest : 0) + 8192;
			if( nLimit > 0 && nBufLen > nLimit ){
				nBufLen = nLimit;
			}
		}
		if( pDev->nChunk == 1 && pDev->pReadFilters == 0 ){
			/* At a chunk size of one every read reaches the wrapper as asked
			 * (see PH7_StreamRead), so the asks are visible, and they are
			 * _php_stream_copy_to_mem()'s: what is left of a buffer sized from
			 * that stat, grown a chunk at a time once less than a quarter chunk
			 * is free -- until a read answers nothing. */
			zWhole = (char *)SyMemBackendAlloc(&pCtx->pVm->sAllocator,(sxu32)nBufLen);
			if( zWhole == 0 ){
				return PH7_ContextMemoryError(pCtx);
			}
			for(;;){
				nRead = PH7_StreamRead(pDev,&zWhole[nHave],nBufLen - nHave);
				if( nRead < 1 ){
					if( nRead == 0 ){
						pDev->bEof = 1;
					}
					StreamReportReadFailure(pCtx,pDev);
					break;
				}
				nHave += nRead;
				if( nHave + 8192/4 >= nBufLen ){
					char *zGrown;
					if( nLimit == nHave ){
						break;
					}
					nBufLen = (nLimit > 0 && nBufLen + 8192 > nLimit) ? nLimit : nBufLen + 8192;
					zGrown = (char *)SyMemBackendRealloc(&pCtx->pVm->sAllocator,zWhole,(sxu32)nBufLen);
					if( zGrown == 0 ){
						SyMemBackendFree(&pCtx->pVm->sAllocator,zWhole);
						return PH7_ContextMemoryError(pCtx);
					}
					zWhole = zGrown;
				}
			}
			ph7_result_string(pCtx,zWhole,(int)nHave);
			SyMemBackendFree(&pCtx->pVm->sAllocator,zWhole);
			return PH7_OK;
		}
	}
	if( nLimit > (ph7_int64)sizeof(zBuf) && nLimit < 4*8192 && IoPrivateReadBuffered(pDev) ){
		/* Below four chunks php reads a userland stream asking for everything
		 * still wanted each time, and asks whether it is at its end before
		 * every read (_php_stream_copy_to_mem): where those questions fall
		 * against the buffer is what the wrapper sees. */
		pDst = (char *)SyMemBackendAlloc(&pCtx->pVm->sAllocator,(sxu32)nLimit);
		if( pDst == 0 ){
			return PH7_ContextMemoryError(pCtx);
		}
	}
	while( nMax != 0 ){
		ph7_int64 nAsk = (ph7_int64)sizeof(zBuf);
		if( nLimit > 0 && nLimit < 4*8192 && IoPrivateReadBuffered(pDev) ){
			if( PH7_StreamAtEof(pDev) ){
				break;
			}
			nAsk = nMax;
		}
		if( nMax > 0 && nMax < nAsk ){
			nAsk = nMax;
		}
		/* Through PH7_StreamRead, not the device: this is a SCRIPT-level read,
		 * and the line readers buffer AHEAD. Reading the device directly meant
		 * `stream_get_contents()` after any fgets()/fgetc()/stream_get_line()
		 * skipped everything still sitting in that buffer — on a file the
		 * line reader had already drained to its end, that is the WHOLE
		 * remainder, so the everyday "read the first line, then take the rest"
		 * idiom answered "" and the position it left behind was wrong too. */
		nRead = PH7_StreamRead(pDev,pDst,nAsk);
		if( nRead < 1 ){
			if( nRead == 0 ){
				pDev->bEof = 1;
			}
			StreamReportReadFailure(pCtx,pDev);
			break;
		}
		ph7_result_string(pCtx,pDst,(int)nRead); /* appends */
		if( nMax > 0 ){
			nMax -= nRead;
		}
	}
	if( pDst != zBuf ){
		SyMemBackendFree(&pCtx->pVm->sAllocator,pDst);
	}
	return PH7_OK;
}
/*
 * array stream_get_wrappers(void) — names of the registered stream devices.
 */
PH7_PRIVATE int PH7_builtin_stream_get_wrappers(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_value *pArr,*pV;
	ph7_io_stream **apDev;
	sxu32 n;
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	pArr = ph7_context_new_array(pCtx);
	pV = ph7_context_new_scalar(pCtx);
	if( pArr == 0 || pV == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	apDev = (ph7_io_stream **)SySetBasePtr(&pCtx->pVm->aIOstream);
	for( n = 0 ; n < SySetUsed(&pCtx->pVm->aIOstream) ; n++ ){
		/* A device a script has unregistered is GONE from php's list -- both a
		 * built-in it switched off and a userland wrapper it withdrew, which
		 * PHL used to keep naming here after neutering the slot behind it. */
		if( PH7_VmStreamDeviceSuppressed(pCtx->pVm,apDev[n]) ){
			continue;
		}
		ph7_value_string(pV,apDev[n]->zName,-1);
		ph7_array_add_elem(pArr,0,pV);
		ph7_value_reset_string_cursor(pV);
	}
	ph7_result_value(pCtx,pArr);
	return PH7_OK;
}
/* The userland-wrapper pool is declared further down this file. */
static ph7_class_instance * IoPrivateUwrapObject(io_private *pDev);
/*
 * php names TWO things in a stream's metadata: the WRAPPER that opened it
 * (`wrapper_type`) and the ops that drive it (`stream_type`). They differ for
 * nearly every device — an ordinary file is opened by `plainfile` and driven by
 * `STDIO` — and PHL answered its own single device name for both, so neither
 * key ever matched php. A stream php opens with NO wrapper (a popen()/proc_open()
 * pipe, a socket) reports no `wrapper_type` at all; *pzWrapper stays 0 for those.
 */
static void IoPrivateStreamLabels(io_private *pDev,const char **pzWrapper,const char **pzStream)
{
	const ph7_io_stream *pS = pDev->pStream;
	*pzWrapper = 0;
	*pzStream  = "STDIO";
	if( pS == 0 ){
		return;
	}
	if( pDev->bDir ){
		*pzWrapper = "plainfile";
		*pzStream  = "dir";
		return;
	}
	if( is_php_stream(pS) ){
		*pzWrapper = "PHP";
		if( PH7_PhpStreamKind(pDev->pHandle) == PH7_IO_STREAM_OUTPUT ){
			/* php://output is the VM's output consumer, not a descriptor. */
			*pzStream = "Output";
			return;
		}
		if( PH7_PhpStreamKind(pDev->pHandle) == PH7_IO_STREAM_INPUT ){
			/* php's request body, which a command line never has. */
			*pzStream = "Input";
			return;
		}
		if( PH7_PhpStreamKind(pDev->pHandle) == PH7_IO_STREAM_MEMORY ){
			/* php://memory and php://temp are ONE device here and two in php,
			 * which labels them apart; the URI is what separates them. */
			const char *zUri = (const char *)SyBlobData(&pDev->sUri);
			sxu32 nUri = SyBlobLength(&pDev->sUri);
			*pzStream = ( nUri >= sizeof("php://temp")-1
			           && SyStrnicmp(zUri,"php://temp",sizeof("php://temp")-1) == 0 )
				? "TEMP" : "MEMORY";
		}
		return;
	}
	if( is_data_stream(pS) ){
		*pzWrapper = *pzStream = "RFC2397";
		return;
	}
#if defined(PH7_ENABLE_ZLIB) && !defined(PH7_DISABLE_BUILTIN_FUNC)
	if( PH7_ZipStreamIs(pS) ){
		/* One device, two doors, the same shape ZLIB has below: `zip://` opens
		 * it through a WRAPPER and ZipArchive::getStream() hands one out
		 * directly. php reports the ops as `zip` either way and names the
		 * wrapper only for the first -- and here the URI cannot tell them
		 * apart, because getStream()'s stream carries the ENTRY name as its
		 * uri, so the handle is asked instead. */
		*pzStream = "zip";
		if( PH7_ZipStreamViaWrapper(pDev->pHandle) ){
			*pzWrapper = "zip wrapper";
		}
		return;
	}
#endif
#ifdef PH7_ENABLE_ZLIB
	if( PH7_ZlibStreamIs(pS) ){
		/* One device, two doors: compress.zlib:// goes through a WRAPPER and
		 * gzopen() opens the device directly -- which php reports by leaving
		 * both `wrapper_type` and `uri` off the second one. The ops are the
		 * same either way, and php names them ZLIB. */
		*pzStream = "ZLIB";
		if( SyBlobLength(&pDev->sUri) > 0 ){
			*pzWrapper = "ZLIB";
		}
		return;
	}
#endif
	if( IoPrivateIsUwrap(pS) ){
		*pzWrapper = *pzStream = "user-space";
		return;
	}
#ifdef PH7_ENABLE_NET
	if( PH7_HttpStreamIs(pS) ){
		/* php names the WRAPPER `http` and the ops under it the transport's,
		 * which is the same socket label a tcp:// handle reports. */
		*pzWrapper = "http";
		*pzStream  = "tcp_socket/ssl";
		return;
	}
#endif
	if( pS->zName && SyStrncmp(pS->zName,"tcp",sizeof("tcp")) == 0 ){
		/* php names the socket ops and reports no wrapper for them — and it has
		 * a set of ops PER TRANSPORT, so the label is how a script tells which
		 * one its handle got: a socket with no transport under it (a pair) is
		 * `generic_socket` and a DATAGRAM one `udp_socket`. */
#ifdef PH7_ENABLE_NET
		if( pDev->pHandle && ((sock_private *)pDev->pHandle)->zLabel ){
			/* ext/sockets stated it outright (socket_export_stream). */
			*pzStream = ((sock_private *)pDev->pHandle)->zLabel;
		}else if( pDev->pHandle && ((sock_private *)pDev->pHandle)->bGeneric ){
			*pzStream = "generic_socket";
		}else if( pDev->pHandle && ((sock_private *)pDev->pHandle)->bDgram ){
			*pzStream = "udp_socket";
		}else{
			*pzStream = "tcp_socket/ssl";
		}
#else
		*pzStream = "tcp_socket/ssl";
#endif
		return;
	}
	if( SyBlobLength(&pDev->sUri) < 1 ){
		/* Opened from a DESCRIPTOR rather than through a wrapper — a popen()
		 * or proc_open() pipe end, or a device an extension built by hand like
		 * PDO's blob handle — which is precisely when php reports neither a
		 * `wrapper_type` nor a `uri`. Such a device names its OWN ops: php's
		 * blob stream reports `PDOSQLite`, not the `STDIO` a descriptor gets. */
		if( pS->zName && pS->xOpen == 0 && pS->xOpenDir == 0 && pS->xSeek != 0 ){
			/* No opener, no descriptor under it, and it can SEEK: an extension
			 * built this handle itself (PDO's blob and LOB streams), and php
			 * names such a device's own ops. A pipe or a socket end has no seek
			 * and stays php's descriptor label. */
			*pzStream = pS->zName;
		}
		return;
	}
	*pzWrapper = "plainfile";
}
/*
 * The WRAPPER label on its own, for a device rather than an open handle: php's
 * path operations name it in their refusals (`unlink(): ZLIB does not allow
 * unlinking`), and they have no handle to ask. Answers 0 for the plain-file
 * wrapper -- which implements the operations rather than refusing them -- and
 * for a userland one, whose own door runs before this.
 */
PH7_PRIVATE const char * PH7_StreamWrapperLabel(ph7_vm *pVm,const ph7_io_stream *pStream)
{
	if( pStream == 0 || pStream == pVm->pDefStream || IoPrivateIsUwrap(pStream) ){
		return 0;
	}
	if( is_php_stream(pStream) ){
		return "PHP";
	}
	if( is_data_stream(pStream) ){
		return "RFC2397";
	}
#ifdef PH7_ENABLE_ZLIB
	if( PH7_ZlibStreamIs(pStream) ){
		return "ZLIB";
	}
#endif
	/* php's remaining built-in wrappers label themselves with their scheme. */
	return pStream->zName;
}
/*
 * The `stream_type` label above, on its own. ext/posix prints it in php's
 * `Could not use stream of type '%s'` -- the diagnostic a descriptor door
 * raises for a stream that has no descriptor behind it -- and php reads it from
 * the same place its metadata does.
 */
PH7_PRIVATE const char * PH7_StreamTypeLabel(io_private *pDev)
{
	const char *zWrapper = 0,*zStream = "STDIO";
	if( pDev == 0 ){
		return "STDIO";
	}
	IoPrivateStreamLabels(pDev,&zWrapper,&zStream);
	return zStream;
}

/*
 * data:// carries its own metadata in php, and all of it comes back out of the
 * URI the wrapper parsed: `data://<mediatype>[;name=value]*[;base64],<payload>`
 * answers the media type, ONE KEY PER PARAMETER, and the base64 flag last. A
 * URI naming no media type has no `mediatype` key at all — php does not
 * substitute the RFC's default — and a repeated parameter keeps its last value.
 */
typedef struct DataMetaSink DataMetaSink;
struct DataMetaSink {
	ph7_context *pCtx;
	ph7_value *pArr;
	ph7_value *pV;
};
static void DataMetaPair(const char *zKey,sxu32 nKey,const char *zVal,sxu32 nVal,void *pUser)
{
	DataMetaSink *pSink = (DataMetaSink *)pUser;
	/* The name is keyed WHOLE -- it has no length limit in the URI -- and php
	 * keys the array by it, so a repeated one keeps its first place and its
	 * last value. */
	ph7_value *pKey = ph7_context_new_scalar(pSink->pCtx);
	if( pKey == 0 ){
		return;
	}
	ph7_value_string(pKey,zKey,(int)nKey);
	ph7_value_string(pSink->pV,zVal,(int)nVal);
	ph7_array_add_elem(pSink->pArr,pKey,pSink->pV);
	ph7_value_reset_string_cursor(pSink->pV);
	ph7_context_release_value(pSink->pCtx,pKey);
}
static void IoPrivateDataMeta(ph7_context *pCtx,io_private *pDev,ph7_value *pArr,ph7_value *pV)
{
	const char *zUri = (const char *)SyBlobData(&pDev->sUri);
	sxu32 nUri = SyBlobLength(&pDev->sUri),nPayload = 0;
	int bBase64 = 0;
	DataMetaSink sSink;
	/* The header the opener already accepted, read again by the same grammar:
	 * php keeps the pairs it parsed as the stream's metadata. */
	if( nUri >= 5 && SyStrnicmp(zUri,"data:",5) == 0 ){
		zUri += 5;
		nUri -= 5;
	}
	if( nUri >= 2 && zUri[0] == '/' && zUri[1] == '/' ){
		zUri += 2;
		nUri -= 2;
	}
	sSink.pCtx = pCtx;
	sSink.pArr = pArr;
	sSink.pV = pV;
	if( PH7_DataUriHeader(zUri,nUri,&nPayload,&bBase64,DataMetaPair,&sSink) != 0 ){
		bBase64 = 0;
	}
	ph7_value_bool(pV,bBase64);
	ph7_array_add_strkey_elem(pArr,"base64",pV);
}
#if defined(PH7_ENABLE_NET) && defined(PH7_ENABLE_OPENSSL)
/*
 * php's `crypto` sub-array: what the handle's LIVE session settled on, and the
 * only door a script has to it. It is present exactly while a session is
 * active -- never on a plain socket, never on a listener, and gone again after
 * stream_socket_enable_crypto($h, false) -- and php builds it FIRST, so it
 * leads the key order that every other device starts with `timed_out`.
 *
 * `protocol` is php's spelling of the negotiated version rather than OpenSSL's,
 * and anything php's build has no name for reads `UNKNOWN`; the other three are
 * the cipher's own answers. php never checks that a cipher was settled at all,
 * and neither does this -- SSL_CIPHER_get_name(0) is `(NONE)` and the two
 * numbers are zero, which is what a script sees on a session that has none.
 */
static void SockSslMetaData(ph7_context *pCtx,io_private *pDev,ph7_value *pArr,ph7_value *pV)
{
	sock_private *pSock;
	const SSL_CIPHER *pCipher;
	ph7_value *pCrypto;
	const char *zProto;
	if( pDev->pStream != &sTCP_Stream || pDev->pHandle == 0 ){
		return;
	}
	pSock = (sock_private *)pDev->pHandle;
	if( pSock->pSsl == 0 ){
		return;
	}
	pCrypto = ph7_context_new_array(pCtx);
	if( pCrypto == 0 ){
		return;
	}
	switch( SSL_version((SSL *)pSock->pSsl) ){
		case TLS1_3_VERSION: zProto = "TLSv1.3"; break;
		case TLS1_2_VERSION: zProto = "TLSv1.2"; break;
		case TLS1_1_VERSION: zProto = "TLSv1.1"; break;
		case TLS1_VERSION:   zProto = "TLSv1";   break;
		default:             zProto = "UNKNOWN"; break;
	}
	pCipher = SSL_get_current_cipher((SSL *)pSock->pSsl);
	ph7_value_string(pV,zProto,-1);
	ph7_array_add_strkey_elem(pCrypto,"protocol",pV);
	ph7_value_reset_string_cursor(pV);
	ph7_value_string(pV,SSL_CIPHER_get_name(pCipher),-1);
	ph7_array_add_strkey_elem(pCrypto,"cipher_name",pV);
	ph7_value_reset_string_cursor(pV);
	ph7_value_int64(pV,(ph7_int64)SSL_CIPHER_get_bits(pCipher,0));
	ph7_array_add_strkey_elem(pCrypto,"cipher_bits",pV);
	ph7_value_string(pV,SSL_CIPHER_get_version(pCipher),-1);
	ph7_array_add_strkey_elem(pCrypto,"cipher_version",pV);
	ph7_value_reset_string_cursor(pV);
	ph7_array_add_strkey_elem(pArr,"crypto",pCrypto);
}
#endif /* PH7_ENABLE_NET && PH7_ENABLE_OPENSSL */
/*
 * array stream_get_meta_data(resource $stream)
 *
 * php's own key set, in php's own order. What used to be here answered a
 * best-effort shape: `mode` and `uri` did not exist at all (so the documented
 * way to ask a handle what FILE it is on was an `Undefined array key` and
 * NULL), `eof` was hardcoded FALSE (a `while (!$m['eof'])` loop never ended),
 * `unread_bytes` was hardcoded 0, and `wrapper_type`/`stream_type` were both
 * PHL's internal device name rather than php's two different labels.
 */
PH7_PRIVATE int PH7_builtin_stream_get_meta_data(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zWrapper,*zStream;
	io_private *pDev;
	ph7_value *pArr,*pV;
	sxu32 nUnread;
	int rc;
	if( nArg < 1 ){
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Expecting an IO handle");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's two TypeErrors, in place of the legacy warn-and-false. */
	pDev = PH7_StreamHandleArg(pCtx,apArg[0],1,"stream",&rc);
	if( pDev == 0 ){
		return rc;
	}
	pArr = ph7_context_new_array(pCtx);
	pV = ph7_context_new_scalar(pCtx);
	if( pArr == 0 || pV == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	IoPrivateStreamLabels(pDev,&zWrapper,&zStream);
	/* Sample this BEFORE the eof probe below: php answers eof from state it
	 * already has and never reads ahead for it, so its `unread_bytes` counts
	 * only what the SCRIPT's own reads left buffered. */
	nUnread = StreamAheadBytes(pDev);
#ifdef PH7_ENABLE_NET
	if( PH7_HttpStreamIs(pDev->pStream) && pDev->pHandle ){
		/* The http wrapper does its own buffering, and what it holds is exactly
		 * what php counts here. */
		nUnread += PH7_HttpStreamUnread(pDev->pHandle);
	}
#endif
#if defined(PH7_ENABLE_NET) && defined(PH7_ENABLE_OPENSSL)
	/* Before the three defaults below, because php's crypto layer adds its own
	 * key first and then replaces them. */
	SockSslMetaData(pCtx,pDev,pArr,pV);
	ph7_value_reset_string_cursor(pV);
#endif
	if( is_data_stream(pDev->pStream) ){
		/* A device that answers metadata of its OWN replaces php's three
		 * defaults rather than adding to them: data:// (and php://temp, which
		 * simply has none) report no timed_out/blocked/eof at all. */
		IoPrivateDataMeta(pCtx,pDev,pArr,pV);
		ph7_value_reset_string_cursor(pV);
	}else if( is_php_stream(pDev->pStream)
	       && PH7_PhpStreamKind(pDev->pHandle) == PH7_IO_STREAM_MEMORY
	       && SyStrncmp(zStream,"TEMP",sizeof("TEMP")) == 0 ){
		/* php://temp: same rule, no keys of its own. */
	}else{
		ph7_value_bool(pV,pDev->bTimedOut != 0);
		ph7_array_add_strkey_elem(pArr,"timed_out",pV);
		/* A stream php cannot put in non-blocking mode always reports blocked;
		 * bNonBlock is only ever set for one that CAN. */
		ph7_value_bool(pV,pDev->bNonBlock == 0);
		ph7_array_add_strkey_elem(pArr,"blocked",pV);
		/* php COPIES the stored flag here and runs no probe of its own, so a
		 * socket feof() has not been called on yet reports false even when its
		 * peer is already gone. */
		ph7_value_bool(pV,StreamEofCommon(pDev,0) != 0);
		ph7_array_add_strkey_elem(pArr,"eof",pV);
	}
#ifdef PH7_ENABLE_NET
	if( PH7_HttpStreamIs(pDev->pStream) ){
		/* php's `wrapper_data` for an http handle is the response headers of the
		 * exchange THIS handle made -- the redirect chain's included, in the
		 * order they arrived. */
		ph7_value *pHdr = PH7_HttpStreamHeaderArray(pCtx->pVm,pDev->pHandle);
		if( pHdr ){
			ph7_array_add_strkey_elem(pArr,"wrapper_data",pHdr);
			ph7_release_value(pCtx->pVm,pHdr);
		}
	}
#endif
	{
		ph7_class_instance *pObj = IoPrivateUwrapObject(pDev);
		if( pObj ){
			/* php hands the wrapper INSTANCE back, which is the only way a
			 * script can reach the object serving an open userland stream. */
			ph7_value sObj;
			PH7_MemObjInit(pCtx->pVm,&sObj);
			sObj.x.pOther = pObj;
			sObj.iFlags = MEMOBJ_OBJ;
			ph7_array_add_strkey_elem(pArr,"wrapper_data",&sObj);
		}
	}
	if( zWrapper ){
		ph7_value_string(pV,zWrapper,-1);
		ph7_array_add_strkey_elem(pArr,"wrapper_type",pV);
		ph7_value_reset_string_cursor(pV);
	}
	ph7_value_string(pV,zStream,-1);
	ph7_array_add_strkey_elem(pArr,"stream_type",pV);
	ph7_value_reset_string_cursor(pV);
	ph7_value_string(pV,pDev->zMode,-1);
	ph7_array_add_strkey_elem(pArr,"mode",pV);
	ph7_value_reset_string_cursor(pV);
	/* Bytes already pulled off the device and not yet handed to the script —
	 * php's own writepos-minus-readpos, which was hardcoded 0. */
	ph7_value_int64(pV,(ph7_int64)nUnread);
	ph7_array_add_strkey_elem(pArr,"unread_bytes",pV);
	{
		/* php answers this from what the handle actually SITS ON, not from what
		 * the device could do: php://stdout is seekable into a file and not
		 * down a pipe, php://output never is, and a pipe is not. Ask the
		 * descriptor first and the device second; a USERLAND wrapper is php's
		 * one exception — its ops always carry a seek, so php always says yes. */
		int bSeekable = pDev->pStream != 0 && pDev->pStream->xSeek != 0;
		if( pDev->bDir ){
			/* php's directory ops carry a rewind, so a dir handle is seekable —
			 * and asking the FILE device where it is would hand lseek() the
			 * DIR* this handle stores where a file stores its descriptor. */
			bSeekable = 1;
		}else if( bSeekable && !IoPrivateIsUwrap(pDev->pStream) ){
			int rcSeek = PH7_StreamHandleCanSeek(pDev);
			if( rcSeek >= 0 ){
				bSeekable = rcSeek;
			}else if( is_php_stream(pDev->pStream)
			       && PH7_PhpStreamInner(pDev->pHandle) == 0 ){
				/* php://output has no seek AT ALL, and its neighbours on this
				 * one device do. Ask with the seek that moves nothing: an
				 * unsupported one answers SXERR_NOTIMPLEMENTED, which is the
				 * same "no seek here" php's NO_SEEK flag records. The question
				 * is not put to any other device -- a handle an extension built
				 * can have a POSITION riding on its last seek (PDO's blob marks
				 * its own unknown), and asking would move it -- nor to a
				 * php://filter PROXY, whose seek is a real seek of the stream
				 * underneath and would drop what the chain had produced. */
				bSeekable = pDev->pStream->xSeek(pDev->pHandle,0,1/*SEEK_CUR*/)
					!= SXERR_NOTIMPLEMENTED;
			}else if( pDev->pStream->xOpen != 0 && pDev->pStream->xTell != 0 ){
				/* Ask the HANDLE where it is, which is how a descriptor-backed
				 * device says it cannot seek. A device an extension built by
				 * hand (PDO's blob handle) has no opener and answers for itself
				 * -- its xSeek IS the answer, and a position it reports as
				 * unknown after a failed seek must not read as "not seekable". */
				bSeekable = pDev->pStream->xTell(pDev->pHandle) >= 0;
			}
		}
		ph7_value_bool(pV,bSeekable);
	}
	ph7_array_add_strkey_elem(pArr,"seekable",pV);
	if( SyBlobLength(&pDev->sUri) > 0 ){
		/* php keeps the path exactly as the opener received it — a relative
		 * one stays relative — and omits the key for a stream that has none. */
		ph7_value_string(pV,(const char *)SyBlobData(&pDev->sUri),(int)SyBlobLength(&pDev->sUri));
		ph7_array_add_strkey_elem(pArr,"uri",pV);
		ph7_value_reset_string_cursor(pV);
	}
	ph7_result_value(pCtx,pArr);
	return PH7_OK;
}
/*
 * ---------------------------------------------------------------------------
 * Stream contexts (stream_context_create and the accessor family).
 *
 * php's context is a `stream-context` RESOURCE holding two things: a
 * wrapper => option => value map, and the `notification` parameter. Both
 * levels keep INSERTION order, which is the order stream_context_get_options()
 * answers in, so the store is a real nested array rather than a flat table.
 *
 * A PHL resource is a bare void*, so the struct opens with an io_private
 * header carrying its own magic (the shape proc_open()'s handle already uses)
 * and the VM owns every one it hands out.
 * ---------------------------------------------------------------------------
 */
/* Allocate one context, chained on the VM registry. */
static phl_stream_ctx * StreamCtxNew(ph7_vm *pVm)
{
	phl_stream_ctx *pRes;
	if( pVm == 0 ){
		return 0;
	}
	pRes = (phl_stream_ctx *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(phl_stream_ctx));
	if( pRes == 0 ){
		return 0;
	}
	SyZero(pRes,sizeof(phl_stream_ctx));
	/* The header word every resource probe reads, and what tells the value
	 * doors this pointer carries a count they may take. */
	pRes->base.iHead = IO_PRIVATE_HEAD_MAGIC;
	pRes->base.iMagic = STREAM_CTX_MAGIC;
	pRes->base.nValRef = 0;
	pRes->pVm = pVm;
	pRes->pOptions = ph7_new_array(pVm);
	if( pRes->pOptions == 0 ){
		SyMemBackendFree(&pVm->sAllocator,pRes);
		return 0;
	}
	pRes->pNext = (phl_stream_ctx *)pVm->pStreamCtx;
	if( pRes->pNext ){
		pRes->pNext->pPrev = pRes;
	}
	pRes->pPrev = 0;
	pVm->pStreamCtx = (void *)pRes;
	/* A context is a resource from the moment it exists, even the default one
	 * an opener brings into being without handing it out: that is why a
	 * script's first fopen() is resource 5 in php, its context taking 4. */
	PH7_VmResourceId(pVm,(void *)pRes);
	return pRes;
}
/*
 * Take one count for a holder that is NOT a ph7_value: the VM's default
 * context and a stream that carries one in io_private.pCtxRes both outlive
 * every value the script has, and an uncounted holder cannot be told from the
 * last one out.
 */
static void StreamCtxHold(phl_stream_ctx *pRes)
{
	if( pRes ){
		pRes->base.nValRef++;
	}
}
/*
 * Free one context: unlink it from the VM registry, drop the two values it
 * owns, and clear the magic so a pointer that somehow outlived it cannot read
 * a live context out of freed memory. Called when the last holder goes.
 */
static void StreamCtxDestroy(phl_stream_ctx *pRes)
{
	ph7_vm *pVm;
	if( pRes == 0 || pRes->pVm == 0 ){
		return;
	}
	pVm = pRes->pVm;
	if( pRes->pPrev ){
		pRes->pPrev->pNext = pRes->pNext;
	}else if( pVm->pStreamCtx == (void *)pRes ){
		pVm->pStreamCtx = (void *)pRes->pNext;
	}
	if( pRes->pNext ){
		pRes->pNext->pPrev = pRes->pPrev;
	}
	if( pVm->pOpenCtx == (void *)pRes ){
		pVm->pOpenCtx = 0;
	}
	if( pRes->pOptions ){
		ph7_release_value(pVm,pRes->pOptions);
	}
	if( pRes->pNotify ){
		ph7_release_value(pVm,pRes->pNotify);
	}
	pRes->base.iMagic = 0;
	pRes->base.iHead = 0;
	/* Its number goes with it, so a context made at this address later is
	 * numbered as the new resource it is. */
	PH7_VmResourceForget(pVm,(void *)pRes);
	SyMemBackendFree(&pVm->sAllocator,pRes);
}
/*
 * The context behind a ph7_value, or 0 when the value is not one. The magic
 * probe is the same in-bounds one every resource here answers to.
 */
PH7_PRIVATE phl_stream_ctx * PH7_StreamCtxFromValue(ph7_value *pVal)
{
	phl_stream_ctx *pRes;
	if( pVal == 0 || !ph7_value_is_resource(pVal) ){
		return 0;
	}
	pRes = (phl_stream_ctx *)pVal->x.pOther;
	if( pRes == 0 || pRes->base.iMagic != STREAM_CTX_MAGIC ){
		return 0;
	}
	return pRes;
}
/*
 * The per-VM DEFAULT context. php creates it on demand — the first
 * stream_context_get_default()/set_default() call — and every opener that was
 * handed no context of its own falls back to it.
 */
PH7_PRIVATE phl_stream_ctx * PH7_StreamCtxDefault(ph7_vm *pVm)
{
	if( pVm == 0 ){
		return 0;
	}
	if( pVm->pDefaultCtx == 0 ){
		pVm->pDefaultCtx = (void *)StreamCtxNew(pVm);
		/* The VM itself is a holder: the default context outlives every value
		 * an opener was handed, and lives until the VM is reset. */
		StreamCtxHold((phl_stream_ctx *)pVm->pDefaultCtx);
	}
	return (phl_stream_ctx *)pVm->pDefaultCtx;
}
/*
 * Drop every context this VM created. Called from PH7_VmReset, so a reused VM
 * (the -S server's) does not carry one request's default context into the next.
 */
PH7_PRIVATE void PH7_StreamCtxVmReset(ph7_vm *pVm)
{
	phl_stream_ctx *pRes;
	if( pVm == 0 ){
		return;
	}
	pRes = (phl_stream_ctx *)pVm->pStreamCtx;
	while( pRes ){
		phl_stream_ctx *pNext = pRes->pNext;
		if( pRes->pOptions ){
			ph7_release_value(pVm,pRes->pOptions);
		}
		if( pRes->pNotify ){
			ph7_release_value(pVm,pRes->pNotify);
		}
		/* Any ph7_value still naming this pointer must stop reporting a live
		 * context, so clear the magic before the memory goes back. */
		pRes->base.iMagic = 0;
		SyMemBackendFree(&pVm->sAllocator,pRes);
		pRes = pNext;
	}
	pVm->pStreamCtx = 0;
	pVm->pDefaultCtx = 0;
	/* Whatever an interrupted open left armed named one of those. */
	pVm->pOpenCtx = 0;
}
/* The live element of pArray under pKey, or 0 when there is none. */
static ph7_value * StreamCtxFetch(ph7_value *pArray,ph7_value *pKey)
{
	ph7_hashmap_node *pNode;
	if( pArray == 0 || (pArray->iFlags & MEMOBJ_HASHMAP) == 0 ){
		return 0;
	}
	if( PH7_HashmapLookup((ph7_hashmap *)pArray->x.pOther,pKey,&pNode) != SXRET_OK ){
		return 0;
	}
	return (ph7_value *)PH7_MemObjAt(&pArray->pVm->aMemObj,pNode->nValIdx);
}
/*
 * Store one option. The wrapper's sub-array is created on first use; an
 * existing one may be SHARED with the script array it was stored from, so it
 * is separated first — otherwise setting an option would write through into
 * the caller's own array.
 */
static int StreamCtxSetOption(phl_stream_ctx *pRes,ph7_value *pWrapper,ph7_value *pName,ph7_value *pValue)
{
	ph7_value sKey,sName,sVal;
	ph7_value *pSub;
	ph7_hashmap *pMap;
	if( pRes == 0 || pRes->pOptions == 0 || pWrapper == 0 || pName == 0 || pValue == 0 ){
		return -1;
	}
	/* Every insertion below can reserve a memory object, which used to GROW (and
	 * therefore move) pVm->aMemObj — and all three arguments may point into it,
	 * so the structs are snapshotted first. Redundant since P1 (fixed segments);
	 * left for the harvest sweep. */
	sKey = *pWrapper; pWrapper = &sKey;
	sName = *pName;   pName = &sName;
	sVal = *pValue;   pValue = &sVal;
	pSub = StreamCtxFetch(pRes->pOptions,pWrapper);
	if( pSub == 0 || (pSub->iFlags & MEMOBJ_HASHMAP) == 0 ){
		ph7_value *pFresh = ph7_new_array(pRes->pVm);
		if( pFresh == 0 ){
			return -1;
		}
		if( PH7_HashmapInsert((ph7_hashmap *)pRes->pOptions->x.pOther,pWrapper,pFresh) != SXRET_OK ){
			ph7_release_value(pRes->pVm,pFresh);
			return -1;
		}
		ph7_release_value(pRes->pVm,pFresh);
		pSub = StreamCtxFetch(pRes->pOptions,pWrapper);
		if( pSub == 0 || (pSub->iFlags & MEMOBJ_HASHMAP) == 0 ){
			return -1;
		}
	}
	pMap = PH7_HashmapCowSeparate(pRes->pVm,pSub);
	if( pMap == 0 ){
		return -1;
	}
	return PH7_HashmapInsert(pMap,pName,pValue) == SXRET_OK ? 0 : -1;
}
/*
 * One wrapper option by name, or 0 when the context does not carry it. This is
 * the read side every consumer (the socket transports) asks through.
 */
PH7_PRIVATE ph7_value * PH7_StreamCtxOption(phl_stream_ctx *pRes,const char *zWrapper,const char *zOption)
{
	ph7_value *pSub;
	if( pRes == 0 || pRes->pOptions == 0 ){
		return 0;
	}
	pSub = ph7_array_fetch(pRes->pOptions,zWrapper,-1);
	if( pSub == 0 || (pSub->iFlags & MEMOBJ_HASHMAP) == 0 ){
		return 0;
	}
	return ph7_array_fetch(pSub,zOption,-1);
}
/*
 * php's parse_context_options: every entry must be wrappername => array, and a
 * non-array value — or an INTEGER key, which has no wrapper name at all — is
 * the ValueError below. An integer key one level DOWN has no option name, and
 * php drops that entry in silence rather than refusing the call.
 * Returns 0, or -1 once the exception has been raised.
 */
static int StreamCtxParseOptions(ph7_context *pCtx,phl_stream_ctx *pRes,ph7_value *pOptions)
{
	ph7_hashmap *pMap;
	ph7_hashmap_node *pEntry;
	if( pOptions == 0 || (pOptions->iFlags & MEMOBJ_HASHMAP) == 0 ){
		return 0;
	}
	pMap = (ph7_hashmap *)pOptions->x.pOther;
	pMap->pCurNode = PH7_HashmapFirst(pMap);
	while( (pEntry = PH7_HashmapGetNextEntry(pMap)) != 0 ){
		ph7_value sKey;
		ph7_value *pVal;
		int bBad;
		PH7_MemObjInit(pRes->pVm,&sKey);
		PH7_HashmapExtractNodeKey(pEntry,&sKey);
		pVal = HashmapExtractNodeValue(pEntry);
		bBad = ( (sKey.iFlags & MEMOBJ_STRING) == 0 || pVal == 0
		      || (pVal->iFlags & MEMOBJ_HASHMAP) == 0 );
		if( bBad ){
			PH7_MemObjRelease(&sKey);
			PH7_VmThrowException(pCtx,"ValueError",
				"Options should have the form [\"wrappername\"][\"optionname\"] = $value");
			return -1;
		}
		{
			ph7_hashmap *pSub = (ph7_hashmap *)pVal->x.pOther;
			ph7_hashmap_node *pOpt;
			pSub->pCurNode = PH7_HashmapFirst(pSub);
			while( (pOpt = PH7_HashmapGetNextEntry(pSub)) != 0 ){
				ph7_value sName;
				ph7_value *pOptVal;
				PH7_MemObjInit(pRes->pVm,&sName);
				PH7_HashmapExtractNodeKey(pOpt,&sName);
				pOptVal = HashmapExtractNodeValue(pOpt);
				if( (sName.iFlags & MEMOBJ_STRING) && pOptVal ){
					StreamCtxSetOption(pRes,&sKey,&sName,pOptVal);
				}
				PH7_MemObjRelease(&sName);
			}
		}
		PH7_MemObjRelease(&sKey);
	}
	return 0;
}
/*
 * php's parse_context_params: only `notification` and `options` are read, and
 * anything else in the array is ignored rather than refused. The notification
 * must be callable — php reports the same "must be an array with valid
 * callbacks as values" TypeError the callback taxonomy produces, naming
 * argument #1 whichever function was called.
 * Returns 0, or -1 once a diagnostic has been raised.
 */
static int StreamCtxParseParams(ph7_context *pCtx,phl_stream_ctx *pRes,ph7_value *pParams,const char *zArgName)
{
	ph7_value *pVal;
	if( pParams == 0 || (pParams->iFlags & MEMOBJ_HASHMAP) == 0 ){
		return 0;
	}
	pVal = ph7_array_fetch(pParams,"notification",-1);
	if( pVal ){
		char zBuf[128];
		const char *zReason = PH7_VmCallableReason(pCtx->pVm,pVal,zBuf,(int)sizeof(zBuf));
		if( zReason ){
			return PH7_VmThrowException(pCtx,"TypeError",
				"%s(): Argument #1 (%s) must be an array with valid callbacks as values, %s",
				ph7_function_name(pCtx),zArgName,zReason) == PH7_OK ? -1 : -1;
		}
		if( pRes->pNotify == 0 ){
			pRes->pNotify = ph7_new_scalar(pRes->pVm);
		}
		if( pRes->pNotify ){
			PH7_MemObjStore(pVal,pRes->pNotify);
		}
	}
	pVal = ph7_array_fetch(pParams,"options",-1);
	if( pVal ){
		if( (pVal->iFlags & MEMOBJ_HASHMAP) == 0 ){
			/* php's own wording for a params entry it cannot use. */
			return PH7_VmThrowException(pCtx,"TypeError",
				"Invalid stream/context parameter") == PH7_OK ? -1 : -1;
		}
		if( StreamCtxParseOptions(pCtx,pRes,pVal) != 0 ){
			return -1;
		}
	}
	return 0;
}
/*
 * Resolve the `$stream_or_context` first argument every accessor takes: a
 * context resource answers itself, and a STREAM answers the context it
 * carries — created on demand for the setters, the way php's does, since a
 * stream opened without one still accepts stream_context_set_option().
 * Raises php's TypeError and returns 0 for anything else.
 */
static phl_stream_ctx * StreamCtxArg(ph7_context *pCtx,ph7_value *pVal,int bCreate,
	const char *zArgName,int *pbThrew)
{
	char zGiven[64];
	phl_stream_ctx *pRes;
	io_private *pDev;
	*pbThrew = 1;
	if( !ph7_value_is_resource(pVal) ){
		PH7_VmThrowException(pCtx,"TypeError",
			"%s(): Argument #1 (%s) must be of type resource, %s given",
			ph7_function_name(pCtx),zArgName,VmValueGivenName(pVal,zGiven,sizeof(zGiven)));
		return 0;
	}
	pRes = PH7_StreamCtxFromValue(pVal);
	if( pRes ){
		*pbThrew = 0;
		return pRes;
	}
	pDev = (io_private *)ph7_value_to_resource(pVal);
	if( IO_PRIVATE_INVALID(pDev) ){
		/* A closed handle, a process handle, anything that is neither: php
		 * refuses the call rather than answering an empty option set. */
		PH7_VmThrowException(pCtx,"TypeError",
			"%s(): Argument #1 (%s) must be a valid stream/context",
			ph7_function_name(pCtx),zArgName);
		return 0;
	}
	*pbThrew = 0;
	if( pDev->pCtxRes == 0 && bCreate ){
		pDev->pCtxRes = (void *)StreamCtxNew(pCtx->pVm);
		/* The HANDLE holds it, not any value the script has. */
		StreamCtxHold((phl_stream_ctx *)pDev->pCtxRes);
	}
	return (phl_stream_ctx *)pDev->pCtxRes;
}
/*
 * The `$context` argument sixteen rows of aBuiltinSig[] declare and no C body
 * used to read. php's parameter is `?resource $context = null` and its rules
 * are: a resource that is NOT a stream-context is refused outright, anything
 * else non-null is the ordinary type refusal, and NULL means the DEFAULT
 * context — which php creates on demand, so an opener never runs without one.
 *
 * bNoDefault is FILE_NO_DEFAULT_CONTEXT, the flag file()/file_get_contents()/
 * file_put_contents() carry to mean exactly "and do not fall back to it".
 * Returns 0 with *pbThrew set once a diagnostic has been raised.
 */
PH7_PRIVATE phl_stream_ctx * PH7_StreamCtxFromArg(ph7_context *pCtx,int nArg,ph7_value **apArg,
	int iArg,const char *zArgName,int bNoDefault,int *pbThrew)
{
	char zGiven[64];
	phl_stream_ctx *pRes;
	*pbThrew = 0;
	if( iArg < nArg && apArg[iArg] && !ph7_value_is_null(apArg[iArg]) ){
		if( !ph7_value_is_resource(apArg[iArg]) ){
			*pbThrew = 1;
			PH7_VmThrowException(pCtx,"TypeError",
				"%s(): Argument #%d (%s) must be of type resource or null, %s given",
				ph7_function_name(pCtx),iArg + 1,zArgName,VmValueGivenName(apArg[iArg],zGiven,sizeof(zGiven)));
			return 0;
		}
		pRes = PH7_StreamCtxFromValue(apArg[iArg]);
		if( pRes == 0 ){
			/* php names the RESOURCE it wanted rather than the argument here. */
			*pbThrew = 1;
			PH7_VmThrowException(pCtx,"TypeError",
				"%s(): supplied resource is not a valid Stream-Context resource",
				ph7_function_name(pCtx));
			return 0;
		}
		return pRes;
	}
	return bNoDefault ? 0 : PH7_StreamCtxDefault(pCtx->pVm);
}
/*
 * Arm the context the NEXT open is to run under. PH7_StreamOpenHandle consumes
 * and clears it, so the slot describes exactly one open and a caller that never
 * set it finds nothing armed.
 */
PH7_PRIVATE void PH7_StreamCtxArm(ph7_vm *pVm,phl_stream_ctx *pRes)
{
	if( pVm ){
		pVm->pOpenCtx = (void *)pRes;
	}
}
/*
 * php's notification callback, called with the six arguments its documentation
 * names: `(int $code, int $severity, ?string $message, int $message_code,
 * int $bytes_transferred, int $bytes_max)`. The message is NULL for every
 * event that carries no text, which is most of them.
 *
 * The six arguments are STACK values, so the call allocates nothing of its own
 * -- the shape ext/curl's callbacks already use, and the one that matters here
 * because the callers are mid-exchange holding pointers into the handle. A
 * refusal raised by the callback unwinds on its own, the way a throwing
 * userland WRAPPER method's does; what this has to do is stop ASKING.
 */
PH7_PRIVATE void PH7_StreamCtxNotify(phl_stream_ctx *pCtxRes,int iCode,int iSeverity,
	const char *zMsg,int nMsg,int iMsgCode,sxi64 iBytes,sxi64 iBytesMax)
{
	ph7_value sArgs[6],sRes,*apArg[6];
	ph7_vm *pVm;
	sxi32 rc;
	int i;
	if( pCtxRes == 0 || pCtxRes->pNotify == 0 || pCtxRes->pVm == 0
	 || pCtxRes->bNotifyDead ){
		return;
	}
	pVm = pCtxRes->pVm;
	for( i = 0 ; i < 6 ; ++i ){
		PH7_MemObjInit(pVm,&sArgs[i]);
		apArg[i] = &sArgs[i];
	}
	ph7_value_int(&sArgs[0],iCode);
	ph7_value_int(&sArgs[1],iSeverity);
	if( zMsg ){
		ph7_value_string(&sArgs[2],zMsg,nMsg);
	}else{
		ph7_value_null(&sArgs[2]);
	}
	ph7_value_int(&sArgs[3],iMsgCode);
	ph7_value_int64(&sArgs[4],iBytes);
	ph7_value_int64(&sArgs[5],iBytesMax);
	PH7_MemObjInit(pVm,&sRes);
	/* The status in a VARIABLE: PH7_CALLBACK_UNWOUND is a macro that reads its
	 * argument twice, so a call written inside it is MADE twice. */
	rc = PH7_VmCallUserFunction(pVm,pCtxRes->pNotify,6,apArg,&sRes);
	if( PH7_CALLBACK_UNWOUND(rc) ){
		/* php stops asking once the callback has refused: every notification
		 * after the throw is a userland call that would bail on the pending
		 * exception before it ran, so none of them is ever seen. The refusal
		 * itself unwinds on its own, the way a throwing userland WRAPPER
		 * method's already does. */
		pCtxRes->bNotifyDead = 1;
	}
	PH7_MemObjRelease(&sRes);
	for( i = 0 ; i < 6 ; ++i ){
		PH7_MemObjRelease(&sArgs[i]);
	}
}
/*
 * php's php_stream_notify_progress_init: the counter starts again at zero with
 * a new maximum, the notifier is ARMED (it never disarms), and the zero itself
 * is reported. A wrapper calls this once it knows how big the body claims to
 * be -- which is why every PROGRESS before it belongs to the exchange BEFORE it.
 */
PH7_PRIVATE void PH7_StreamCtxProgressInit(phl_stream_ctx *pCtxRes,sxi64 iMax)
{
	if( pCtxRes == 0 || pCtxRes->pNotify == 0 || pCtxRes->bNotifyDead ){
		return;
	}
	pCtxRes->iProgress = 0;
	pCtxRes->iProgressMax = iMax;
	pCtxRes->bProgress = 1;
	PH7_StreamCtxNotify(pCtxRes,PHL_STREAM_NOTIFY_PROGRESS,PHL_STREAM_NOTIFY_SEVERITY_INFO,
		0,0,0,0,iMax);
}
/*
 * One transfer step: php counts every byte the underlying stream moves, in
 * EITHER direction, and reports the running total each time. Nothing is
 * reported (and nothing counted) before an init has armed the notifier.
 */
PH7_PRIVATE void PH7_StreamCtxProgressAdd(phl_stream_ctx *pCtxRes,sxi64 nDelta)
{
	if( pCtxRes == 0 || pCtxRes->pNotify == 0 || pCtxRes->bNotifyDead
	 || !pCtxRes->bProgress || nDelta <= 0 ){
		return;
	}
	pCtxRes->iProgress += nDelta;
	PH7_StreamCtxNotify(pCtxRes,PHL_STREAM_NOTIFY_PROGRESS,PHL_STREAM_NOTIFY_SEVERITY_INFO,
		0,0,0,pCtxRes->iProgress,pCtxRes->iProgressMax);
}
/*
 * php's php_stream_notify_completed, which is NOT gated on the progress mask:
 * a read that comes back with nothing is the end of the transfer whether or
 * not anything armed the counter, so a context reused for an exchange that
 * ends where a status line was due reports it before the failure.
 */
PH7_PRIVATE void PH7_StreamCtxCompleted(phl_stream_ctx *pCtxRes)
{
	if( pCtxRes == 0 || pCtxRes->pNotify == 0 ){
		return;
	}
	PH7_StreamCtxNotify(pCtxRes,PHL_STREAM_NOTIFY_COMPLETED,PHL_STREAM_NOTIFY_SEVERITY_INFO,
		0,0,0,pCtxRes->iProgress,pCtxRes->iProgressMax);
}
/*
 * resource stream_context_create(?array $options = null, ?array $params = null)
 */
PH7_PRIVATE int PH7_builtin_stream_context_create(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_stream_ctx *pRes = StreamCtxNew(pCtx->pVm);
	if( pRes == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nArg > 0 && ph7_value_is_array(apArg[0]) ){
		if( StreamCtxParseOptions(pCtx,pRes,apArg[0]) != 0 ){
			return PH7_OK;
		}
	}
	if( nArg > 1 && ph7_value_is_array(apArg[1]) ){
		/* php names argument #1 ($options) even for a bad `notification` that
		 * arrived through $params — the error is raised against a hardcoded
		 * position, and a test that asserts the message would see it. */
		if( StreamCtxParseParams(pCtx,pRes,apArg[1],"$options") != 0 ){
			return PH7_OK;
		}
	}
	ph7_result_resource(pCtx,pRes);
	return PH7_OK;
}
/*
 * array stream_context_get_options(resource $stream_or_context)
 */
PH7_PRIVATE int PH7_builtin_stream_context_get_options(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_stream_ctx *pRes;
	int bThrew;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* A live stream that was never given a context answers the EMPTY option set
	 * rather than refusing the call, so nothing is created here. */
	pRes = StreamCtxArg(pCtx,apArg[0],FALSE,"$stream_or_context",&bThrew);
	if( bThrew ){
		return PH7_OK;
	}
	if( pRes == 0 ){
		ph7_value *pArr = ph7_context_new_array(pCtx);
		if( pArr == 0 ){
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		ph7_result_value(pCtx,pArr);
		return PH7_OK;
	}
	ph7_result_value(pCtx,pRes->pOptions);
	return PH7_OK;
}
/*
 * true stream_context_set_option(resource $context, string $wrapper, string $option_name, mixed $value)
 *
 * php also accepts the two-argument (context, options-array) spelling and
 * DEPRECATES it in 8.3 — the scope policy refuses what php deprecates, so an array in
 * argument #2 is the ordinary string TypeError here and the whole-array form
 * is spelled stream_context_set_options().
 */
PH7_PRIVATE int PH7_builtin_stream_context_set_option(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_stream_ctx *pRes;
	int bThrew;
	if( nArg < 4 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pRes = StreamCtxArg(pCtx,apArg[0],TRUE,"$context",&bThrew);
	if( pRes == 0 ){
		return PH7_OK;
	}
	ph7_result_bool(pCtx,StreamCtxSetOption(pRes,apArg[1],apArg[2],apArg[3]) == 0);
	return PH7_OK;
}
/*
 * true stream_context_set_options(resource $context, array $options)
 */
PH7_PRIVATE int PH7_builtin_stream_context_set_options(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_stream_ctx *pRes;
	int bThrew;
	if( nArg < 2 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pRes = StreamCtxArg(pCtx,apArg[0],TRUE,"$context",&bThrew);
	if( pRes == 0 ){
		return PH7_OK;
	}
	if( StreamCtxParseOptions(pCtx,pRes,apArg[1]) != 0 ){
		return PH7_OK;
	}
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/*
 * array stream_context_get_params(resource $stream_or_context)
 *  php answers `notification` (only when one is set) and `options`, in that
 *  order.
 */
PH7_PRIVATE int PH7_builtin_stream_context_get_params(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_stream_ctx *pRes;
	ph7_value *pArr;
	int bThrew;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pRes = StreamCtxArg(pCtx,apArg[0],TRUE,"$context",&bThrew);
	if( pRes == 0 ){
		return PH7_OK;
	}
	pArr = ph7_context_new_array(pCtx);
	if( pArr == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( pRes->pNotify ){
		ph7_array_add_strkey_elem(pArr,"notification",pRes->pNotify);
	}
	ph7_array_add_strkey_elem(pArr,"options",pRes->pOptions);
	ph7_result_value(pCtx,pArr);
	return PH7_OK;
}
/*
 * true stream_context_set_params(resource $context, array $params)
 */
PH7_PRIVATE int PH7_builtin_stream_context_set_params(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_stream_ctx *pRes;
	int bThrew;
	if( nArg < 2 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pRes = StreamCtxArg(pCtx,apArg[0],TRUE,"$context",&bThrew);
	if( pRes == 0 ){
		return PH7_OK;
	}
	if( StreamCtxParseParams(pCtx,pRes,apArg[1],"$context") != 0 ){
		return PH7_OK;
	}
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/*
 * resource stream_context_get_default(?array $options = null)
 * resource stream_context_set_default(array $options)
 *  Both answer the ONE default context and both MERGE their options into it —
 *  set_default is not a replacement, which is why a second call adds to what
 *  the first left.
 */
static int StreamCtxDefaultCommon(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	phl_stream_ctx *pRes = PH7_StreamCtxDefault(pCtx->pVm);
	if( pRes == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nArg > 0 && ph7_value_is_array(apArg[0]) ){
		if( StreamCtxParseOptions(pCtx,pRes,apArg[0]) != 0 ){
			return PH7_OK;
		}
	}
	ph7_result_resource(pCtx,pRes);
	return PH7_OK;
}
PH7_PRIVATE int PH7_builtin_stream_context_get_default(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return StreamCtxDefaultCommon(pCtx,nArg,apArg);
}
PH7_PRIVATE int PH7_builtin_stream_context_set_default(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return StreamCtxDefaultCommon(pCtx,nArg,apArg);
}
/*
 * tcp:// socket stream (fsockopen / stream_socket_client). The handle is a
 * small struct carrying the OS socket plus an EOF latch, so feof() works.
 */
#ifdef PH7_ENABLE_NET
#if defined(PH7_ENABLE_OPENSSL)
/*
 * ------------------------------------------------------------------------
 * The ssl:// and tls:// transports
 * ------------------------------------------------------------------------
 *
 * php's crypto METHOD is a bitmask of its own (see the STREAM_CRYPTO_METHOD_*
 * constants): bit 0 says client, and one bit per protocol above it. OpenSSL
 * has no such mask -- it takes a MINIMUM and a MAXIMUM version on the context
 * -- so the set is turned into that pair here. A method naming no protocol
 * OpenSSL 3 will negotiate (the SSLv2 and SSLv3 bits alone) leaves the pair
 * unset, and the handshake refuses on its own terms rather than silently
 * speaking TLS the caller did not ask for.
 */
#define SOCK_CRYPTO_CLIENT   0x01
#define SOCK_CRYPTO_SSLv2    0x02
#define SOCK_CRYPTO_SSLv3    0x04
#define SOCK_CRYPTO_TLSv1_0  0x08
#define SOCK_CRYPTO_TLSv1_1  0x10
#define SOCK_CRYPTO_TLSv1_2  0x20
#define SOCK_CRYPTO_TLSv1_3  0x40
/* php's STREAM_CRYPTO_METHOD_TLS_CLIENT: every TLS version, client side. */
#define SOCK_CRYPTO_TLS_CLIENT \
	(SOCK_CRYPTO_CLIENT|SOCK_CRYPTO_TLSv1_0|SOCK_CRYPTO_TLSv1_1 \
	 |SOCK_CRYPTO_TLSv1_2|SOCK_CRYPTO_TLSv1_3)
/*
 * The method an ADDRESS names. php registers one transport per protocol
 * pin, so `tlsv1.2://` is not `tls://` with an option -- it is a different
 * transport whose method is that one version. `ssl://` and `tls://` are the
 * same any-TLS method in php 8: the `ssl` name kept its spelling and lost its
 * protocol long ago. Answers 0 for a name that is not a crypto transport at
 * all, so the caller can tell "plain tcp" from "TLS pinned to 1.0".
 */
static int SockCryptoTransport(const char *zName,int nName)
{
	struct { const char *zName; int nName; int iMethod; } aXport[] = {
		{ "ssl",     3, SOCK_CRYPTO_TLS_CLIENT },
		{ "tls",     3, SOCK_CRYPTO_TLS_CLIENT },
		{ "tlsv1.0", 7, SOCK_CRYPTO_CLIENT|SOCK_CRYPTO_TLSv1_0 },
		{ "tlsv1.1", 7, SOCK_CRYPTO_CLIENT|SOCK_CRYPTO_TLSv1_1 },
		{ "tlsv1.2", 7, SOCK_CRYPTO_CLIENT|SOCK_CRYPTO_TLSv1_2 },
		{ "tlsv1.3", 7, SOCK_CRYPTO_CLIENT|SOCK_CRYPTO_TLSv1_3 }
	};
	int i;
	for( i = 0 ; i < (int)(sizeof(aXport)/sizeof(aXport[0])) ; i++ ){
		if( nName == aXport[i].nName
		 && SyStrncmp(zName,aXport[i].zName,(sxu32)nName) == 0 ){
			return aXport[i].iMethod;
		}
	}
	return 0;
}
/* The context's `ssl` options, each answered as php's own default when the
 * script named none. php's defaults are not OpenSSL's: verify_peer and
 * verify_peer_name are ON, which is the whole reason a self-signed peer needs
 * a context at all. */
static int SockSslOptBool(phl_stream_ctx *pCtxRes,const char *zName,int bDefault)
{
	ph7_value *pVal = pCtxRes ? PH7_StreamCtxOption(pCtxRes,"ssl",zName) : 0;
	if( pVal == 0 ){
		return bDefault;
	}
	return ph7_value_to_bool(pVal) ? 1 : 0;
}
static const char * SockSslOptStr(phl_stream_ctx *pCtxRes,const char *zName,SyBlob *pOut)
{
	ph7_value *pVal = pCtxRes ? PH7_StreamCtxOption(pCtxRes,"ssl",zName) : 0;
	const char *z;
	int n = 0;
	if( pVal == 0 || ph7_value_is_null(pVal) ){
		return 0;
	}
	z = ph7_value_to_string(pVal,&n);
	if( n < 1 ){
		return 0;
	}
	/* Every libssl door below takes a C string, and a VM blob is not one --
	 * the same NUL rule the plain-file opener records. */
	SyBlobReset(pOut);
	if( SyBlobAppend(pOut,z,(sxu32)n) != SXRET_OK
	 || SyBlobNullAppend(pOut) != SXRET_OK ){
		return 0;
	}
	return (const char *)SyBlobData(pOut);
}
/*
 * php verifies the peer's chain INSIDE the handshake, through a callback of its
 * own: `allow_self_signed` forgives exactly a self-signed LEAF (depth 0 -- not
 * a self-signed certificate higher up the chain, and no other fault of a
 * self-signed one, so an expired one is still refused), and `verify_depth` (9
 * when unset) refuses a chain deeper than that. A chain it refuses fails the
 * handshake itself, which is OpenSSL's `certificate verify failed`. The two
 * settings reach the callback through the SSL handle, for the handshake only.
 */
typedef struct sock_ssl_verify sock_ssl_verify;
struct sock_ssl_verify {
	int bAllowSelf;
	sxu64 iDepth;    /* php compares unsigned: a negative depth never refuses */
};
static int iSockSslVerifyIdx = -1;
static int SockSslVerifyCallback(int bOk,X509_STORE_CTX *pStore)
{
	SSL *pSsl = (SSL *)X509_STORE_CTX_get_ex_data(pStore,SSL_get_ex_data_X509_STORE_CTX_idx());
	const sock_ssl_verify *pV = (pSsl && iSockSslVerifyIdx >= 0)
		? (const sock_ssl_verify *)SSL_get_ex_data(pSsl,iSockSslVerifyIdx) : 0;
	if( pV == 0 ){
		return bOk;
	}
	if( X509_STORE_CTX_get_error(pStore) == X509_V_ERR_DEPTH_ZERO_SELF_SIGNED_CERT
	 && pV->bAllowSelf ){
		bOk = 1;
	}
	if( (sxu64)X509_STORE_CTX_get_error_depth(pStore) > pV->iDepth ){
		bOk = 0;
		X509_STORE_CTX_set_error(pStore,X509_V_ERR_CERT_CHAIN_TOO_LONG);
	}
	return bOk;
}
/* php_openssl_matches_wildcard_name(): equal ignoring case, or a `*` in the
 * left-most label that stands for a run of characters with no dot in it. */
static int SockSslWildcardMatch(const char *zSubject,const char *zCert)
{
	const char *zStar;
	sxu32 nPrefix,nSuffix,nSubject,nCert = SyStrlen(zCert);
	nSubject = SyStrlen(zSubject);
	if( nSubject == nCert && SyStrnicmp(zSubject,zCert,nSubject) == 0 ){
		return 1;
	}
	if( SyByteFind(zCert,nCert,'*',&nPrefix) != SXRET_OK
	 || SyByteFind(zCert,nPrefix,'.',0) == SXRET_OK ){
		return 0;
	}
	zStar = &zCert[nPrefix];
	if( nPrefix && (nSubject < nPrefix || SyStrnicmp(zSubject,zCert,nPrefix) != 0) ){
		return 0;
	}
	nSuffix = SyStrlen(&zStar[1]);
	if( nSuffix + nPrefix > nSubject ){
		return 0;
	}
	return SyStrnicmp(&zStar[1],&zSubject[nSubject - nSuffix],nSuffix) == 0
		&& SyByteFind(&zSubject[nPrefix],nSubject - nSuffix - nPrefix,'.',0) != SXRET_OK;
}
/* php_openssl_matches_san_list(): a DNS entry by the wildcard rule, an IP
 * entry by its text (an IPv6 one expanded on both sides). A DNS, URI or SRV
 * entry is a SERVICE identity, and its presence is what tells the caller the
 * CN must not be consulted. */
static int SockSslMatchesSan(X509 *pPeer,const char *zName,int *pHasId)
{
	GENERAL_NAMES *pAlt = (GENERAL_NAMES *)X509_get_ext_d2i(pPeer,NID_subject_alt_name,0,0);
	ASN1_OCTET_STRING *pAsIp = a2i_IPADDRESS(zName);
	char zWant6[48],zIp[48];
	int i,n = pAlt ? sk_GENERAL_NAME_num(pAlt) : 0,bMatch = 0;
	*pHasId = 0;
	zWant6[0] = 0;
	if( pAsIp && ASN1_STRING_length(pAsIp) == 16 ){
		const unsigned char *b = ASN1_STRING_get0_data(pAsIp);
		SyBufferFormat(zWant6,sizeof(zWant6),"%X:%X:%X:%X:%X:%X:%X:%X",
			b[0]<<8|b[1],b[2]<<8|b[3],b[4]<<8|b[5],b[6]<<8|b[7],
			b[8]<<8|b[9],b[10]<<8|b[11],b[12]<<8|b[13],b[14]<<8|b[15]);
	}
	for( i = 0 ; i < n && !bMatch ; i++ ){
		GENERAL_NAME *pSan = sk_GENERAL_NAME_value(pAlt,i);
		if( pSan->type == GEN_DNS ){
			unsigned char *zCert = 0;
			int nCert;
			*pHasId = 1;
			if( ASN1_STRING_to_UTF8(&zCert,pSan->d.dNSName) < 0 ){
				continue;
			}
			nCert = (int)SyStrlen((const char *)zCert);
			/* a NUL inside the entry is a poisoned name, never a match */
			if( ASN1_STRING_length(pSan->d.dNSName) == nCert ){
				if( nCert > 0 && zCert[nCert - 1] == '.' ){
					zCert[nCert - 1] = 0;
				}
				bMatch = SockSslWildcardMatch(zName,(const char *)zCert);
			}
			OPENSSL_free(zCert);
		}else if( pSan->type == GEN_IPADD ){
			const unsigned char *b = ASN1_STRING_get0_data(pSan->d.iPAddress);
			int nIp = ASN1_STRING_length(pSan->d.iPAddress);
			if( nIp == 4 ){
				SyBufferFormat(zIp,sizeof(zIp),"%d.%d.%d.%d",b[0],b[1],b[2],b[3]);
				bMatch = SyStrlen(zIp) == SyStrlen(zName)
					&& SyStrnicmp(zIp,zName,SyStrlen(zIp)) == 0;
			}else if( nIp == 16 && zWant6[0] ){
				SyBufferFormat(zIp,sizeof(zIp),"%X:%X:%X:%X:%X:%X:%X:%X",
					b[0]<<8|b[1],b[2]<<8|b[3],b[4]<<8|b[5],b[6]<<8|b[7],
					b[8]<<8|b[9],b[10]<<8|b[11],b[12]<<8|b[13],b[14]<<8|b[15]);
				bMatch = SyStrlen(zIp) == SyStrlen(zWant6)
					&& SyStrnicmp(zIp,zWant6,SyStrlen(zIp)) == 0;
			}
		}else if( pSan->type == GEN_URI ){
			*pHasId = 1;
		}else if( pSan->type == GEN_OTHERNAME ){
			char zOid[32];
			if( OBJ_obj2txt(zOid,sizeof(zOid),pSan->d.otherName->type_id,1) > 0
			 && SyStrlen(zOid) == sizeof("1.3.6.1.5.5.7.8.7") - 1
			 && SyStrncmp(zOid,"1.3.6.1.5.5.7.8.7",sizeof("1.3.6.1.5.5.7.8.7") - 1) == 0 ){
				*pHasId = 1;
			}
		}
	}
	if( pAsIp ){
		ASN1_OCTET_STRING_free(pAsIp);
	}
	if( pAlt ){
		sk_GENERAL_NAME_pop_free(pAlt,GENERAL_NAME_free);
	}
	return bMatch;
}
/*
 * php_openssl_apply_peer_verification_policy(): what a COMPLETED handshake is
 * still refused for, in php's order -- the chain verdict, the pinned
 * fingerprint, then the peer's NAME, which php matches itself (subjectAltName,
 * else the CN) and checks whether or not the chain was verified. A client
 * checks the chain and the name unless told not to, a server only when told.
 * Answers 0, or -1 with the sentence in zErr (empty when php says nothing).
 */
static int SockSslCheckFingerprint(ph7_context *pCtx,SSL *pSsl,phl_stream_ctx *pCtxRes,
	char *zErr,int nErr);
static int SockSslPeerPolicy(ph7_vm *pVm,ph7_context *pCtx,SSL *pSsl,phl_stream_ctx *pCtxRes,
	int bServer,const char *zPeerName,char *zErr,int nErr)
{
	int bPeer = SockSslOptBool(pCtxRes,"verify_peer",!bServer);
	int bName = SockSslOptBool(pCtxRes,"verify_peer_name",!bServer);
	int bPrint = pCtxRes && PH7_StreamCtxOption(pCtxRes,"ssl","peer_fingerprint") != 0;
	X509 *pPeer;
	SyBlob sName;
	const char *zName;
	int rc = 0,bHasId;
	if( !bPeer && !bName && !bPrint ){
		return 0;
	}
	pPeer = SSL_get1_peer_certificate(pSsl);
	if( pPeer == 0 ){
		SyBufferFormat(zErr,(sxu32)nErr,"Could not get peer certificate");
		return -1;
	}
	if( bPeer ){
		long iVerdict = SSL_get_verify_result(pSsl);
		if( iVerdict != X509_V_OK
		 && !(iVerdict == X509_V_ERR_DEPTH_ZERO_SELF_SIGNED_CERT
		      && SockSslOptBool(pCtxRes,"allow_self_signed",0)) ){
			SyBufferFormat(zErr,(sxu32)nErr,"Could not verify peer: code:%d %s",
				(int)iVerdict,X509_verify_cert_error_string(iVerdict));
			X509_free(pPeer);
			return -1;
		}
	}
	if( bPrint && SockSslCheckFingerprint(pCtx,pSsl,pCtxRes,zErr,nErr) != 0 ){
		X509_free(pPeer);
		return -1;
	}
	if( bName ){
		SyBlobInit(&sName,&pVm->sAllocator);
		zName = SockSslOptStr(pCtxRes,"peer_name",&sName);
		if( zName == 0 && !bServer && zPeerName && zPeerName[0] ){
			zName = zPeerName;
		}
		if( zName == 0 ){
			/* php refuses with nothing to say: there is no name to check */
			zErr[0] = 0;
			rc = -1;
		}else if( SockSslMatchesSan(pPeer,zName,&bHasId) ){
			rc = 0;
		}else if( bHasId ){
			/* a certificate that names its service in subjectAltName is
			 * never matched by its CN */
			SyBufferFormat(zErr,(sxu32)nErr,
				"Peer certificate subjectAltName did not match expected name `%s'",zName);
			rc = -1;
		}else{
			char zCn[1024];
			int nCn = X509_NAME_get_text_by_NID(X509_get_subject_name(pPeer),
				NID_commonName,zCn,(int)sizeof(zCn));
			rc = -1;
			if( nCn == -1 ){
				SyBufferFormat(zErr,(sxu32)nErr,"Unable to locate peer certificate CN");
			}else if( (sxu32)nCn != SyStrlen(zCn) ){
				SyBufferFormat(zErr,(sxu32)nErr,"Peer certificate CN=`%.*s' is malformed",nCn,zCn);
			}else if( SockSslWildcardMatch(zName,zCn) ){
				rc = 0;
			}else{
				SyBufferFormat(zErr,(sxu32)nErr,
					"Peer certificate CN=`%.*s' did not match expected CN=`%s'",nCn,zCn,zName);
			}
		}
		SyBlobRelease(&sName);
	}
	X509_free(pPeer);
	return rc;
}
/*
 * php's error text for a failed TLS HANDSHAKE: the sentence, then -- only when
 * OpenSSL queued anything at all -- a single `OpenSSL Error messages:` heading
 * with the queued lines under it, newline-separated. php drains the whole queue
 * under ONE heading and puts nothing between the sentence and it; a handshake
 * that failed for a reason OpenSSL did not queue (the peer simply closed)
 * carries the sentence alone.
 *
 * A context-SETUP failure is not this shape at all. php names the file it could
 * not read in a sentence of its own and drops the queue unread, so the callers
 * below format their own text and clear the queue rather than coming here --
 * otherwise the next handshake's message inherits a stale error.
 */
static void SockSslErrorText(const char *zWhat,char *zBuf,int nBuf)
{
	char zErr[256];
	unsigned long uErr;
	int n,bHead = 0;
	n = (int)SyBufferFormat(zBuf,(sxu32)nBuf,"%s",zWhat);
	while( (uErr = ERR_get_error()) != 0 ){
		ERR_error_string_n(uErr,zErr,sizeof(zErr));
		if( n + (int)SyStrlen(zErr) + 32 >= nBuf ){
			break;
		}
		n += (int)SyBufferFormat(&zBuf[n],(sxu32)(nBuf - n),"%s%s",
			bHead ? "\n" : "OpenSSL Error messages:\n",zErr);
		bHead = 1;
	}
}
/*
 * php's `capture_peer_cert` and `capture_peer_cert_chain`: the peer's
 * certificate -- and the chain it arrived in -- written BACK into the `ssl`
 * options of the CONTEXT the handshake read, as the OpenSSLCertificate objects
 * openssl_x509_parse() and openssl_x509_fingerprint() already take.
 *
 * That the store is the context and not the handle is observable twice over: a
 * context dialled a second time answers the SECOND peer's certificate, and the
 * keys are there even after the fingerprint check below refused the very peer
 * they describe. Nothing is written when the option is absent or false, and
 * nothing is written when the peer sent no certificate at all -- a tls://
 * listener that asked its client for none carries `capture_peer_cert` on its
 * context with no `peer_certificate` beside it.
 */
static void SockSslStoreOption(phl_stream_ctx *pCtxRes,const char *zName,ph7_value *pVal)
{
	ph7_value sWrap,sName;
	if( pCtxRes == 0 || pCtxRes->pOptions == 0 || pVal == 0 ){
		return;
	}
	PH7_MemObjInit(pCtxRes->pVm,&sWrap);
	PH7_MemObjInit(pCtxRes->pVm,&sName);
	ph7_value_string(&sWrap,"ssl",sizeof("ssl")-1);
	ph7_value_string(&sName,zName,-1);
	StreamCtxSetOption(pCtxRes,&sWrap,&sName,pVal);
	PH7_MemObjRelease(&sName);
	PH7_MemObjRelease(&sWrap);
}
/*
 * One X509 parked in pOut as php's OpenSSLCertificate. The certificate is
 * CONSUMED -- freed here when the object cannot be built -- which is the same
 * ownership rule ext/openssl's own result door states. Answers 0 on success.
 */
static int SockSslCertValue(ph7_vm *pVm,X509 *pCert,ph7_value *pOut)
{
	ph7_class_instance *pInst = 0;
	if( pCert == 0 ){
		return -1;
	}
	if( PH7_SslNewObject(pVm,PHL_SSL_KIND_CERT,(void *)pCert,&pInst) == 0 || pInst == 0 ){
		X509_free(pCert);
		return -1;
	}
	PH7_MemObjRelease(pOut);
	pOut->x.pOther = (void *)pInst;
	MemObjSetType(pOut,MEMOBJ_OBJ);
	return 0;
}
/*
 * Drop the value above once the array or the option table it was handed to has
 * taken its own reference. The temporary BORROWS the instance -- it never took
 * a reference of its own -- so it is blanked rather than released, and the
 * CREATION reference is the one dropped here.
 */
static void SockSslCertValueDrop(ph7_value *pVal)
{
	if( pVal->iFlags & MEMOBJ_OBJ ){
		PH7_ClassInstanceUnref((ph7_class_instance *)pVal->x.pOther);
		pVal->x.pOther = 0;
		pVal->iFlags = MEMOBJ_NULL;
	}
}
static void SockSslCapture(ph7_vm *pVm,SSL *pSsl,phl_stream_ctx *pCtxRes)
{
	ph7_value sVal;
	if( pCtxRes == 0 ){
		return;
	}
	PH7_MemObjInit(pVm,&sVal);
	if( SockSslOptBool(pCtxRes,"capture_peer_cert",0) ){
		X509 *pPeer = SSL_get1_peer_certificate(pSsl);
		if( pPeer && SockSslCertValue(pVm,pPeer,&sVal) == 0 ){
			SockSslStoreOption(pCtxRes,"peer_certificate",&sVal);
			SockSslCertValueDrop(&sVal);
		}
	}
	if( SockSslOptBool(pCtxRes,"capture_peer_cert_chain",0) ){
		STACK_OF(X509) *pChain = SSL_get_peer_cert_chain(pSsl);
		int i,nCert = pChain ? sk_X509_num(pChain) : 0;
		if( nCert > 0 ){
			ph7_value *pArr = ph7_new_array(pVm);
			if( pArr ){
				for( i = 0 ; i < nCert ; ++i ){
					X509 *pOne = sk_X509_value(pChain,i);
					/* The stack belongs to the SESSION, and the script's
					 * certificates outlive it, so each entry is duplicated
					 * rather than parked. */
					if( pOne == 0 || SockSslCertValue(pVm,X509_dup(pOne),&sVal) != 0 ){
						continue;
					}
					ph7_array_add_elem(pArr,0,&sVal);
					SockSslCertValueDrop(&sVal);
				}
				SockSslStoreOption(pCtxRes,"peer_certificate_chain",pArr);
				ph7_release_value(pVm,pArr);
			}
		}
	}
	PH7_MemObjRelease(&sVal);
}
/* Compare a raw digest with the hex a script pinned. php's comparison is
 * case-INSENSITIVE: an uppercase fingerprint matches. */
static int SockSslHexEq(const unsigned char *aMd,unsigned int nMd,const char *zWant,int nWant)
{
	static const char zDigit[] = "0123456789abcdef";
	unsigned int i;
	if( zWant == 0 || (int)(nMd * 2) != nWant ){
		return 0;
	}
	for( i = 0 ; i < nMd ; ++i ){
		char c0 = zWant[i * 2],c1 = zWant[i * 2 + 1];
		if( c0 >= 'A' && c0 <= 'F' ){ c0 = (char)(c0 - 'A' + 'a'); }
		if( c1 >= 'A' && c1 <= 'F' ){ c1 = (char)(c1 - 'A' + 'a'); }
		if( c0 != zDigit[(aMd[i] >> 4) & 0x0F] || c1 != zDigit[aMd[i] & 0x0F] ){
			return 0;
		}
	}
	return 1;
}
/* Digest pCert under the named algorithm and compare. 1 on a match, 0 on a
 * mismatch, and -1 when the name is not a digest at all -- php's own
 * `Unknown digest algorithm`, which the caller raises. The lookup is OpenSSL's
 * legacy name table, the one php asks, so `SHA1` and `sha1` are one name. */
static int SockSslFpOne(X509 *pCert,const char *zAlgo,const char *zWant,int nWant)
{
	const EVP_MD *pMd;
	unsigned char aMd[EVP_MAX_MD_SIZE];
	unsigned int nMd = 0;
	if( zAlgo == 0 || (pMd = EVP_get_digestbyname(zAlgo)) == 0 ){
		return -1;
	}
	if( X509_digest(pCert,pMd,aMd,&nMd) != 1 ){
		return 0;
	}
	return SockSslHexEq(aMd,nMd,zWant,nWant);
}
/* The bytes of a value that already IS a string, without converting it. */
static const char * SockSslStrOf(ph7_value *pVal,int *pnByte)
{
	*pnByte = 0;
	if( pVal == 0 || (pVal->iFlags & MEMOBJ_STRING) == 0 ){
		return 0;
	}
	return ph7_value_to_string(pVal,pnByte);
}
/*
 * php's `peer_fingerprint`. It is a verification step of php's own rather than
 * an OpenSSL setting: the peer's certificate is digested here and compared
 * with what the script pinned, and a mismatch is php's refusal.
 *
 * The option's SHAPE picks the algorithm:
 *
 *   a STRING is the digest alone, and its LENGTH names the algorithm -- 32 hex
 *     characters is md5, 40 is sha1, and no other length names anything. A
 *     sha256 hex string is 64 characters, so it is a plain MISMATCH and never
 *     an `Unknown digest algorithm`; php's string form cannot express sha256.
 *   an ARRAY is [algo => hex] and EVERY entry must match -- one wrong digest
 *     beside a right one refuses, whichever order the two are written in. A
 *     non-string key or value, and an array with no entries at all, are the
 *     shape complaint instead.
 *   anything ELSE is refused before the session is asked for anything, and
 *     that refusal is the only sentence: no match failure follows it.
 *
 * Answers 0 when the peer passed (`nothing was pinned` included), or -1 with
 * php's sentence in zErr. The two SHAPE complaints are warnings of their own,
 * raised here ahead of the sentence exactly as php raises them.
 */
static int SockSslCheckFingerprint(ph7_context *pCtx,SSL *pSsl,phl_stream_ctx *pCtxRes,
	char *zErr,int nErr)
{
	ph7_value *pWant = pCtxRes ? PH7_StreamCtxOption(pCtxRes,"ssl","peer_fingerprint") : 0;
	X509 *pCert;
	int bOk = 0;
	if( pWant == 0 ){
		return 0;
	}
	if( (pWant->iFlags & (MEMOBJ_STRING|MEMOBJ_HASHMAP)) == 0 ){
		SyBufferFormat(zErr,(sxu32)nErr,
			"Expected peer fingerprint must be a string or an array");
		return -1;
	}
	/* Every shape below needs the peer's certificate, and a session that
	 * carries none -- a listener whose client was never asked for one -- is
	 * php's `Could not get peer certificate` rather than a mismatch. */
	pCert = SSL_get1_peer_certificate(pSsl);
	if( pCert == 0 ){
		SyBufferFormat(zErr,(sxu32)nErr,"Could not get peer certificate");
		return -1;
	}
	if( pWant->iFlags & MEMOBJ_HASHMAP ){
		ph7_hashmap *pMap = (ph7_hashmap *)pWant->x.pOther;
		ph7_hashmap_node *pEntry;
		const char *zBad = "Invalid peer_fingerprint array; [algo => fingerprint] form required";
		const char *zWarn = 0;
		int bAny = 0;
		bOk = 1;
		pMap->pCurNode = PH7_HashmapFirst(pMap);
		while( (pEntry = PH7_HashmapGetNextEntry(pMap)) != 0 ){
			ph7_value sKey;
			ph7_value *pVal;
			const char *zAlgo,*zHex;
			char zName[64];
			int nAlgo,nHex,iOne;
			bAny = 1;
			PH7_MemObjInit(pCtxRes->pVm,&sKey);
			PH7_HashmapExtractNodeKey(pEntry,&sKey);
			pVal = HashmapExtractNodeValue(pEntry);
			zAlgo = SockSslStrOf(&sKey,&nAlgo);
			zHex = SockSslStrOf(pVal,&nHex);
			if( zAlgo == 0 || zHex == 0 ){
				/* An INTEGER key has no algorithm name and a non-string value
				 * is not a digest; php complains about the array's shape and
				 * stops there. */
				PH7_MemObjRelease(&sKey);
				zWarn = zBad;
				bOk = 0;
				break;
			}
			if( nAlgo >= (int)sizeof(zName) ){
				iOne = -1;
			}else{
				SyMemcpy((const void *)zAlgo,(void *)zName,(sxu32)nAlgo);
				zName[nAlgo] = 0;
				iOne = SockSslFpOne(pCert,zName,zHex,nHex);
			}
			PH7_MemObjRelease(&sKey);
			if( iOne != 1 ){
				if( iOne < 0 ){
					zWarn = "Unknown digest algorithm";
				}
				bOk = 0;
				break;
			}
		}
		if( !bAny ){
			/* php refuses an EMPTY array on its shape rather than treating
			 * `nothing to check` as a pass. */
			zWarn = zBad;
			bOk = 0;
		}
		if( zWarn ){
			/* No calling context when the negotiation belongs to the http
			 * wrapper's own socket: the sentence still belongs to whatever
			 * function is doing the opening, which is the name the VM has
			 * armed for it. */
			if( pCtx ){
				ph7_context_throw_error(pCtx,PH7_CTX_WARNING,zWarn);
			}else if( pCtxRes && pCtxRes->pVm ){
				ph7_vm *pVm = pCtxRes->pVm;
				SyString sCaller;
				SyStringInitFromBuf(&sCaller,pVm->zOpenCaller ? pVm->zOpenCaller : "",
					pVm->zOpenCaller ? SyStrlen(pVm->zOpenCaller) : 0);
				PH7_VmThrowError(pVm,pVm->zOpenCaller ? &sCaller : 0,PH7_CTX_WARNING,zWarn);
			}
		}
	}else{
		int nHex;
		const char *zHex = SockSslStrOf(pWant,&nHex);
		const char *zAlgo = nHex == 32 ? "md5" : (nHex == 40 ? "sha1" : 0);
		bOk = SockSslFpOne(pCert,zAlgo,zHex,nHex) == 1;
	}
	X509_free(pCert);
	if( bOk ){
		return 0;
	}
	SyBufferFormat(zErr,(sxu32)nErr,"peer_fingerprint match failure");
	return -1;
}
/*
 * Turn php's method mask into the context OpenSSL wants, apply the `ssl`
 * context options, adopt the socket and run the handshake. Answers PH7_OK, or
 * -1 with *zErr carrying php's sentence for the failure.
 *
 * The socket is left BLOCKING for the duration whatever the handle's own mode
 * is: php's handshake drives its own retry loop over a non-blocking socket and
 * the observable end of both is the same completed (or refused) handshake, so
 * the loop is not reproduced -- the read/write ops below are what the handle's
 * blocking mode is really about.
 */
static int SockSslHandshakeOn(ph7_vm *pVm,ph7_context *pCtx,ph7_socket sock,int iMethod,
	phl_stream_ctx *pCtxRes,const char *zPeerName,void **ppSsl,void **ppSslCtx,
	char *zErr,int nErr)
{
	SSL_CTX *pSslCtx;
	SSL *pSsl;
	SyBlob sTmp;
	sock_ssl_verify sVerify;
	const char *z;
	int bServer = (iMethod & SOCK_CRYPTO_CLIENT) == 0;
	int iMin = 0,iMax = 0,rc;
	if( sock == PH7_NET_INVALID_SOCKET ){
		SyBufferFormat(zErr,(sxu32)nErr,"This stream does not support SSL/crypto");
		return -1;
	}
	if( iMethod & SOCK_CRYPTO_TLSv1_0 ){ iMin = iMin ? iMin : TLS1_VERSION; iMax = TLS1_VERSION; }
	if( iMethod & SOCK_CRYPTO_TLSv1_1 ){ iMin = iMin ? iMin : TLS1_1_VERSION; iMax = TLS1_1_VERSION; }
	if( iMethod & SOCK_CRYPTO_TLSv1_2 ){ iMin = iMin ? iMin : TLS1_2_VERSION; iMax = TLS1_2_VERSION; }
	if( iMethod & SOCK_CRYPTO_TLSv1_3 ){ iMin = iMin ? iMin : TLS1_3_VERSION; iMax = TLS1_3_VERSION; }
	if( iMin == 0 ){
		/* SSLv2 or SSLv3 alone: php hands the mask to a method OpenSSL 3 has
		 * removed, and the refusal is the handshake's. Said here instead,
		 * because there is no context to build. */
		SyBufferFormat(zErr,(sxu32)nErr,
			"No SSL protocols are enabled and the client cannot continue");
		return -1;
	}
	pSslCtx = SSL_CTX_new(bServer ? TLS_server_method() : TLS_client_method());
	if( pSslCtx == 0 ){
		SockSslErrorText("Failed to create an SSL context",zErr,nErr);
		return -1;
	}
	SSL_CTX_set_min_proto_version(pSslCtx,iMin);
	SSL_CTX_set_max_proto_version(pSslCtx,iMax);
#ifdef SSL_OP_IGNORE_UNEXPECTED_EOF
	/* php's context option: a peer that closes without close_notify is an end
	 * of stream, not an OpenSSL error -- a handshake it cuts short fails with
	 * nothing of the crypto layer's to say. */
	SSL_CTX_set_options(pSslCtx,SSL_OP_IGNORE_UNEXPECTED_EOF);
#endif
	SyBlobInit(&sTmp,&pVm->sAllocator);
	if( (z = SockSslOptStr(pCtxRes,"ciphers",&sTmp)) != 0 ){
		SSL_CTX_set_cipher_list(pSslCtx,z);
	}
	if( (z = SockSslOptStr(pCtxRes,"local_cert",&sTmp)) != 0 ){
		/* php reads a PEM holding the certificate AND, unless `local_pk` names
		 * one separately, the private key beside it -- which is why a single
		 * combined PEM is the documented shape. */
		if( SSL_CTX_use_certificate_chain_file(pSslCtx,z) != 1 ){
			/* php's own sentence, naming the file and pointing at the two
			 * options that would have supplied its issuer -- and NOT OpenSSL's
			 * queue, which php reads only for a handshake. */
			SyBufferFormat(zErr,(sxu32)nErr,
				"Unable to set local cert chain file `%s'; Check that your "
				"cafile/capath settings include details of your certificate "
				"and its issuer",z);
			ERR_clear_error();
			goto fail_ctx;
		}
		if( SockSslOptStr(pCtxRes,"local_pk",&sTmp) == 0
		 && SSL_CTX_use_PrivateKey_file(pSslCtx,z,SSL_FILETYPE_PEM) != 1 ){
			SyBufferFormat(zErr,(sxu32)nErr,"Unable to set private key file `%s'",z);
			ERR_clear_error();
			goto fail_ctx;
		}
	}
	if( (z = SockSslOptStr(pCtxRes,"local_pk",&sTmp)) != 0 ){
		if( SSL_CTX_use_PrivateKey_file(pSslCtx,z,SSL_FILETYPE_PEM) != 1 ){
			SyBufferFormat(zErr,(sxu32)nErr,"Unable to set private key file `%s'",z);
			ERR_clear_error();
			goto fail_ctx;
		}
	}
	if( SockSslOptBool(pCtxRes,"verify_peer",1) ){
		SyBlob sCa;
		const char *zCaFile,*zCaPath;
		SyBlobInit(&sCa,&pVm->sAllocator);
		zCaFile = SockSslOptStr(pCtxRes,"cafile",&sTmp);
		zCaPath = SockSslOptStr(pCtxRes,"capath",&sCa);
		if( zCaFile || zCaPath ){
			if( SSL_CTX_load_verify_locations(pSslCtx,zCaFile,zCaPath) != 1 ){
				SockSslErrorText("Unable to load the CA bundle",zErr,nErr);
				SyBlobRelease(&sCa);
				goto fail_ctx;
			}
		}else{
			SSL_CTX_set_default_verify_paths(pSslCtx);
		}
		SyBlobRelease(&sCa);
		SSL_CTX_set_verify(pSslCtx,SSL_VERIFY_PEER,SockSslVerifyCallback);
	}else{
		SSL_CTX_set_verify(pSslCtx,SSL_VERIFY_NONE,0);
	}
	pSsl = SSL_new(pSslCtx);
	if( pSsl == 0 ){
		SockSslErrorText("Failed to create an SSL handle",zErr,nErr);
		goto fail_ctx;
	}
	if( !bServer ){
		const char *zHost = SockSslOptStr(pCtxRes,"peer_name",&sTmp);
		if( zHost == 0 ){
			zHost = zPeerName;
		}
		if( zHost && zHost[0] ){
			if( SockSslOptBool(pCtxRes,"SNI_enabled",1) ){
				/* An IP literal is not a server NAME, and OpenSSL refuses to
				 * put one in the extension -- php sends SNI for a hostname
				 * only, so the return value is deliberately not checked. */
				SSL_set_tlsext_host_name(pSsl,zHost);
			}
		}
	}
	if( SSL_set_fd(pSsl,(int)sock) != 1 ){
		SockSslErrorText("Failed to attach the socket to the SSL handle",zErr,nErr);
		SSL_free(pSsl);
		goto fail_ctx;
	}
	{
		/* the verify callback's settings, live for the handshake only */
		ph7_value *pDepth = pCtxRes ? PH7_StreamCtxOption(pCtxRes,"ssl","verify_depth") : 0;
		sVerify.bAllowSelf = SockSslOptBool(pCtxRes,"allow_self_signed",0);
		sVerify.iDepth = pDepth ? (sxu64)ph7_value_to_int64(pDepth) : 9;
		if( iSockSslVerifyIdx < 0 ){
			iSockSslVerifyIdx = SSL_get_ex_new_index(0,0,0,0,0);
		}
		if( iSockSslVerifyIdx >= 0 ){
			SSL_set_ex_data(pSsl,iSockSslVerifyIdx,&sVerify);
		}
	}
	ERR_clear_error();
	rc = bServer ? SSL_accept(pSsl) : SSL_connect(pSsl);
	if( iSockSslVerifyIdx >= 0 ){
		SSL_set_ex_data(pSsl,iSockSslVerifyIdx,0);
	}
	if( rc != 1 ){
		/* php_openssl_handle_ssl_error()'s arms. A failed system call with
		 * nothing on OpenSSL's queue is the socket's own error -- a peer that
		 * RESETS says `SSL: Connection reset by peer` -- or, when no byte came
		 * back at all, an end of stream with no warning of its own; so is a
		 * peer that closed the session. Only the rest is OpenSSL's text. An
		 * empty zErr is that silence: the caller's own sentences still follow. */
		int iSslErr = SSL_get_error(pSsl,rc);
		int iSockErr = PH7_NetLastError();
		if( iSslErr == SSL_ERROR_ZERO_RETURN
		 || (iSslErr == SSL_ERROR_SYSCALL && ERR_peek_error() == 0 && rc == 0) ){
			zErr[0] = 0;
		}else if( iSslErr == SSL_ERROR_SYSCALL && ERR_peek_error() == 0 ){
			SyBufferFormat(zErr,(sxu32)nErr,"SSL: %s",PH7_NetStrError(iSockErr));
		}else if( ERR_GET_REASON(ERR_peek_error()) == SSL_R_NO_SHARED_CIPHER ){
			ERR_clear_error();
			SyBufferFormat(zErr,(sxu32)nErr,
				"SSL_R_NO_SHARED_CIPHER: no suitable shared cipher could be used.  "
				"This could be because the server is missing an SSL certificate "
				"(local_cert context option)");
		}else{
			char zHead[64];
			SyBufferFormat(zHead,sizeof(zHead),"SSL operation failed with code %d. ",iSslErr);
			SockSslErrorText(zHead,zErr,nErr);
		}
		SSL_free(pSsl);
		goto fail_ctx;
	}
	/* php CAPTURES before its policy runs, which is why a session the policy
	 * refuses -- a pinned fingerprint, a name -- still leaves the certificate
	 * it refused on the context, and why nothing is captured from a handshake
	 * the chain callback already ended. */
	SockSslCapture(pVm,pSsl,pCtxRes);
	if( SockSslPeerPolicy(pVm,pCtx,pSsl,pCtxRes,bServer,zPeerName,zErr,nErr) != 0 ){
		SSL_shutdown(pSsl);
		SSL_free(pSsl);
		goto fail_ctx;
	}
	SyBlobRelease(&sTmp);
	*ppSsl = (void *)pSsl;
	*ppSslCtx = (void *)pSslCtx;
	return PH7_OK;
fail_ctx:
	SyBlobRelease(&sTmp);
	SSL_CTX_free(pSslCtx);
	return -1;
}
/*
 * The socket handle's door onto the negotiation above: the session and the
 * context it was built from are stored ON the handle, and `bSslSeen` is what
 * makes a second stream_socket_enable_crypto() answer for a session that has
 * already been negotiated.
 */
static int SockSslHandshake(ph7_context *pCtx,sock_private *pSock,int iMethod,
	phl_stream_ctx *pCtxRes,const char *zPeerName,char *zErr,int nErr)
{
	int rc;
	if( pSock == 0 ){
		SyBufferFormat(zErr,(sxu32)nErr,"This stream does not support SSL/crypto");
		return -1;
	}
	rc = SockSslHandshakeOn(pSock->pVm,pCtx,pSock->sock,iMethod,pCtxRes,zPeerName,
		&pSock->pSsl,&pSock->pSslCtx,zErr,nErr);
	if( rc == PH7_OK ){
		pSock->bSslSeen = 1;
	}
	return rc;
}
/*
 * The same negotiation for a socket that is NOT a stream handle: the http
 * wrapper dials one of its own and speaks TLS over it, exactly as php's does
 * by opening `ssl://host:port` rather than `tcp://` for an https:// URL. The
 * method is that transport's -- any TLS version, client side.
 */
PH7_PRIVATE int PH7_SslClientHandshake(ph7_vm *pVm,ph7_socket sock,
	phl_stream_ctx *pCtxRes,const char *zPeerName,void **ppSsl,void **ppSslCtx,
	char *zErr,int nErr)
{
	return SockSslHandshakeOn(pVm,0,sock,SOCK_CRYPTO_TLS_CLIENT,pCtxRes,zPeerName,
		ppSsl,ppSslCtx,zErr,nErr);
}
/* Drop a session negotiated by either door, leaving the socket alone. */
PH7_PRIVATE void PH7_SslDropSession(void **ppSsl,void **ppSslCtx)
{
	if( ppSsl == 0 || *ppSsl == 0 ){
		return;
	}
	/* One shutdown, not the two-step wait for the peer's own close_notify: the
	 * peer may be gone and php does not block a close on it either. */
	SSL_shutdown((SSL *)*ppSsl);
	SSL_free((SSL *)*ppSsl);
	*ppSsl = 0;
	if( ppSslCtx && *ppSslCtx ){
		SSL_CTX_free((SSL_CTX *)*ppSslCtx);
		*ppSslCtx = 0;
	}
}
/* Tear the TLS session down without touching the socket: php's
 * stream_socket_enable_crypto($h, false) leaves a usable plain handle behind,
 * and the close path below runs the same teardown before closing the socket. */
static void SockSslDrop(sock_private *pSock)
{
	if( pSock == 0 ){
		return;
	}
	PH7_SslDropSession(&pSock->pSsl,&pSock->pSslCtx);
}
#endif /* PH7_ENABLE_OPENSSL */
static ph7_int64 SockStreamData_Read(void *pHandle,void *pBuffer,ph7_int64 nRead)
{
	sock_private *pSock = (sock_private *)pHandle;
	int n;
	if( pSock == 0 || pSock->sock == PH7_NET_INVALID_SOCKET ){
		/* A server asked for neither BIND nor LISTEN has no socket at all, and
		 * php answers false for a read on it — the shape an ERROR takes. */
		return -1;
	}
	if( pSock->bEof ){
		return 0;
	}
#if defined(PH7_ENABLE_OPENSSL)
	if( pSock->pSsl ){
		/* Under TLS the RECORD layer is the stream: libssl owns the socket, and
		 * a read that answers nothing is told from a closed session by
		 * SSL_get_error() rather than by errno -- WANT_READ/WANT_WRITE is the
		 * EAGAIN a non-blocking handle sees, and a clean ZERO_RETURN is the
		 * peer's close_notify, which IS this stream's end of file. */
		n = SSL_read((SSL *)pSock->pSsl,pBuffer,(int)nRead);
		if( n > 0 ){
			return (ph7_int64)n;
		}
		switch( SSL_get_error((SSL *)pSock->pSsl,n) ){
			case SSL_ERROR_ZERO_RETURN:
				pSock->bEof = 1;
				return 0;
			case SSL_ERROR_WANT_READ:
			case SSL_ERROR_WANT_WRITE:
				errno = EAGAIN;
				return -1;
			case SSL_ERROR_SYSCALL:
				/* The peer vanished without a close_notify. php reports the end
				 * of the stream for it rather than an error, because the bytes
				 * already handed over are the whole of what there was. */
				if( n == 0 ){
					pSock->bEof = 1;
					return 0;
				}
				errno = errno != 0 ? errno : EIO;
				return -1;
			default:
				errno = EIO;
				return -1;
		}
	}
#endif
	n = PH7_NetRecv(pSock->sock,pBuffer,(int)nRead,0);
	if( n == 0 ){
		/* The peer closed: THIS is the end of the stream. */
		pSock->bEof = 1;
		return 0;
	}
	if( n < 0 ){
		/* An error, and since stream_set_blocking()/stream_set_timeout() exist
		 * the ordinary one is EAGAIN — nothing had arrived YET. Latching EOF
		 * here (as this did for every n <= 0, safe only while every socket was
		 * blocking and untimed) made the first empty read close the connection
		 * for good and threw away everything the peer sent afterwards.
		 *
		 * The reader above tells "nothing yet" from "broken" by ERRNO, which a
		 * Winsock call never touches: without this the `""` a non-blocking read
		 * answers and the `timed_out` an expired one reports were both lost on
		 * Windows, and every such read came back as a plain failure. */
		errno = PH7_NetWouldBlock() ? EAGAIN : (errno != 0 ? errno : EIO);
		return -1;
	}
	return (ph7_int64)n;
}
static ph7_int64 SockStreamData_Write(void *pHandle,const void *pBuf,ph7_int64 nWrite)
{
	sock_private *pSock = (sock_private *)pHandle;
	const char *zBuf = (const char *)pBuf;
	ph7_int64 nSent = 0;
	if( pSock == 0 ){
		return -1;
	}
	if( pSock->sock == PH7_NET_INVALID_SOCKET ){
		/* Nothing to send on, and php answers 0 rather than false for it. */
		return 0;
	}
	/* php answers the number of bytes it MOVED. This used to hand back
	 * PH7_NetSendAll()'s STATUS — which is 0 on success — so every successful
	 * `fwrite($sock,$s)` answered 0 bytes written: the `=== strlen($s)` check
	 * failed on a write that worked, a partial-write retry loop never advanced,
	 * and stream_copy_to_stream() stopped after its first chunk. */
#if defined(PH7_ENABLE_OPENSSL)
	if( pSock->pSsl ){
		while( nSent < nWrite ){
			int n = SSL_write((SSL *)pSock->pSsl,&zBuf[nSent],(int)(nWrite - nSent));
			if( n > 0 ){
				nSent += n;
				continue;
			}
			{
				int iErr = SSL_get_error((SSL *)pSock->pSsl,n);
				if( iErr == SSL_ERROR_WANT_READ || iErr == SSL_ERROR_WANT_WRITE ){
					return nSent;
				}
				/* Same shape the plain socket answers: the COUNT moved, and
				 * false only for a write that moved nothing at all. The errno
				 * is what the socket notice reads, and a TLS failure has none
				 * of its own -- libssl's queue is not php's `errno=`. */
				pSock->iLastErr = errno != 0 ? errno : EIO;
			}
			return nSent > 0 ? nSent : -1;
		}
		return nSent;
	}
#endif
	while( nSent < nWrite ){
		int n = PH7_NetSend(pSock->sock,&zBuf[nSent],(int)(nWrite - nSent),0);
		if( n > 0 ){
			nSent += n;
			continue;
		}
		/* Nothing more can go right now. On a non-blocking or timed-out handle
		 * that is php's 0 (or the partial count), and only a write that moved
		 * NO bytes at all for a real error is php's false — which is why the
		 * count is answered here rather than the status. */
		if( PH7_NetWouldBlock() ){
			return nSent;
		}
		pSock->iLastErr = PH7_NetLastError();
		return nSent > 0 ? nSent : -1;
	}
	return nSent;
}
static void SockStreamData_Close(void *pHandle)
{
	sock_private *pSock = (sock_private *)pHandle;
	if( pSock == 0 ){
		return;
	}
#if defined(PH7_ENABLE_OPENSSL)
	/* The session goes down BEFORE the socket does: a close_notify has to reach
	 * the peer over a descriptor that is still open, and libssl would otherwise
	 * write it to a closed (or, worse, recycled) one. */
	SockSslDrop(pSock);
#endif
	PH7_NetClose(pSock->sock);
	SyMemBackendFree(&pSock->pVm->sAllocator,pSock);
}
/* xOpen for "host:port" (the scheme is already stripped by the device lookup) */
static int SockStreamData_Open(const char *zName,int iMode,ph7_value *pResource,void ** ppHandle)
{
	sock_private *pSock;
	ph7_socket sock;
	char zHost[256];
	const char *zColon;
	int iPort = 0,iErrno = 0;
	const char *zErr = "";
	ph7_vm *pVm = pResource ? pResource->pVm : 0;
	SXUNUSED(iMode);
	if( pVm == 0 ){
		return -1;
	}
	zColon = SyStrlen(zName) ? &zName[SyStrlen(zName)-1] : zName;
	while( zColon > zName && zColon[0] != ':' ){
		zColon--;
	}
	if( zColon <= zName || zColon[0] != ':' ){
		return -1;
	}
	{
		sxu32 n = (sxu32)(zColon - zName);
		if( n >= sizeof(zHost) ){
			n = sizeof(zHost) - 1;
		}
		SyMemcpy(zName,zHost,n);
		zHost[n] = 0;
	}
	{
		sxi32 iTmp = 0;
		SyStrToInt32(&zColon[1],(sxu32)SyStrlen(&zColon[1]),(void *)&iTmp,0);
		iPort = (int)iTmp;
	}
	sock = PH7_NetConnect(zHost,iPort,0,0,0,0,&iErrno,&zErr);
	if( sock == PH7_NET_INVALID_SOCKET ){
		return -1;
	}
	pSock = (sock_private *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(sock_private));
	if( pSock == 0 ){
		PH7_NetClose(sock);
		return -1;
	}
	pSock->pVm = pVm;
	pSock->sock = sock;
	pSock->bEof = 0;
	pSock->iLastErr = 0;
	pSock->bGeneric = 0;
	pSock->bDgram = 0;
	/* Left unset until now, so a `tcp://host:port` opened through fopen() --
	 * the one door that reaches this opener -- read an uninitialised pointer
	 * the moment stream_get_meta_data() asked for its `stream_type`. */
	pSock->zLabel = 0;
#if defined(PH7_ENABLE_OPENSSL)
	pSock->pSsl = 0;
	pSock->pSslCtx = 0;
	pSock->bSslSeen = 0;
	pSock->iCryptoAccept = 0;
#endif
	*ppHandle = (void *)pSock;
	return PH7_OK;
}
/* php's own listen backlog for a stream server. */
#define SOCK_LISTEN_BACKLOG 128
/*
 * php's `fwrite(): Send of 4 bytes failed with errno=32 Broken pipe` — the
 * NOTICE its socket ops raise for a send that failed, which is the only
 * diagnostic a write to a departed peer produces (the return value is the same
 * false a closed handle answers). The PLAIN-FILE device has the same notice
 * worded `Write of`, which is what a write to a handle opened read-only
 * produces: php answers false AND says why, where this engine only answered
 * false. Silent for every other device — nothing else here has an OS error of
 * its own to report, and php's notice lives in those two stream ops alone.
 */
static void SockReportWriteFailure(ph7_context *pCtx,io_private *pDev,int nLen)
{
	if( pDev == 0 ){
		return;
	}
	if( pDev->bDir || pDev->pStream == 0 || pDev->pStream->xWrite == 0 ){
		/* Not a write that failed -- a stream that has no writer, already
		 * announced as `Stream is not writable`. php has no second sentence
		 * for it, and this one would name an errno nothing set. */
		return;
	}
#ifdef PH7_ENABLE_NET
	if( pDev->pStream == &sTCP_Stream && pDev->pHandle ){
		sock_private *pSock = (sock_private *)pDev->pHandle;
		if( pSock->iLastErr != 0 ){
			ph7_context_throw_error_format(pCtx,PH7_CTX_NOTICE,
				"Send of %d bytes failed with errno=%d %s",
				nLen,pSock->iLastErr,PH7_NetStrError(pSock->iLastErr));
			pSock->iLastErr = 0;
		}
		return;
	}
#endif
	if( pDev->pStream == pCtx->pVm->pDefStream
#ifndef PH7_DISABLE_BUILTIN_FUNC
	 /* An archive entry opened for READING writes through the archive's own
	  * read-only file in php, so its refusal is that file's notice. */
	 || PH7_PharStreamIs(pDev->pStream)
#endif
	 ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_NOTICE,
			"Write of %d bytes failed with errno=%d %s",nLen,errno,VfsStrerror(errno));
	}
}
/* The settings family below owns both of these; the socket openers here are
 * declared ahead of it so one handle-wrapping routine can serve both halves. */
static io_private * StreamSettingArgNamed(ph7_context *pCtx,ph7_value *pArg,int iPos,
	const char *zName,int *pRc);
static ph7_socket * IoPrivateSocket(io_private *pDev);
/*
 * Wrap an open socket in the io_private every f* builtin drives, so a socket a
 * server accepted reads and writes exactly like one a client connected. A NULL
 * zUri is php's "opened by no name at all" — an accepted connection, which
 * reports no `uri` at all from stream_get_meta_data(). `bDgram` is carried
 * because php's stream ops are chosen per TRANSPORT and a script can see which
 * pair a handle got: a datagram socket reports `udp_socket`.
 * Answers 0 (and closes the socket) when there is no memory for the handle.
 */
static io_private * SockWrapSocket(ph7_context *pCtx,ph7_socket sock,int bDgram,
	const char *zUri,int nUri)
{
	io_private *pDev;
	sock_private *pSock;
	pDev = (io_private *)ph7_context_alloc_chunk(pCtx,sizeof(io_private),TRUE,FALSE);
	pSock = (sock_private *)SyMemBackendAlloc(&pCtx->pVm->sAllocator,sizeof(sock_private));
	if( pDev == 0 || pSock == 0 ){
		if( pSock ){
			SyMemBackendFree(&pCtx->pVm->sAllocator,pSock);
		}
		if( pDev ){
			/* Allocated with AutoRelease = FALSE, so nothing else will reclaim
			 * this chunk — it is not an io_private yet and has no buffers. */
			ph7_context_free_chunk(pCtx,pDev);
		}
		PH7_NetClose(sock);
		return 0;
	}
	pSock->pVm = pCtx->pVm;
	pSock->sock = sock;
	pSock->bEof = 0;
	pSock->iLastErr = 0;
	pSock->bGeneric = 0;
	pSock->bDgram = bDgram;
	/* Derived from the two flags above unless ext/sockets states one. */
	pSock->zLabel = 0;
#if defined(PH7_ENABLE_OPENSSL)
	pSock->pSsl = 0;
	pSock->pSslCtx = 0;
	pSock->bSslSeen = 0;
	pSock->iCryptoAccept = 0;
#endif
	InitIOPrivate(pCtx->pVm,&sTCP_Stream,pDev);
	/* php's feof() answers TRUE for a stream whose socket was never created. */
	pDev->bEof = (sxu8)(sock == PH7_NET_INVALID_SOCKET ? 1 : 0);
	SetIOPrivateOpenedAs(pDev,zUri,nUri,"r+",2);
	pDev->pHandle = (void *)pSock;
	return pDev;
}
/*
 * Undo a SockWrapSocket() whose partner could not be wrapped: the device's own
 * close hook frees the socket handle, and the io_private chunk goes with it.
 * Nothing has handed this out as a resource yet, so there is no ph7_value that
 * could observe it afterwards.
 */
static void SockCloseWrapped(ph7_context *pCtx,io_private *pDev)
{
	if( pDev == 0 ){
		return;
	}
	if( pDev->pStream && pDev->pStream->xClose && pDev->pHandle ){
		pDev->pStream->xClose(pDev->pHandle);
		pDev->pHandle = 0;
	}
	ReleaseIOPrivate(pCtx,pDev);
}
/* Forward: php's port rule, defined with the address parser further down. */
static int SockParsePort(const char *z,int n);
/*
 * php's `socket` context options, read into the shape net.c applies. Only the
 * ones this transport can honour are read: `bindto`, which is the LOCAL
 * address a client connects out from, `backlog`, `so_reuseport`, `tcp_nodelay`
 * `so_broadcast` -- which had no consumer until udp:// existed, because it is
 * the permission a DATAGRAM socket needs before the OS will let it address a
 * broadcast address at all -- and `ipv6_v6only`, which had none either while the
 * socket layer could only open AF_INET.
 *
 * `bindto` is "host:port", split at the FIRST colon with an atoi() port — the
 * same address rule the server half already uses — and a spelling with no colon
 * at all is not an address, so php performs no bind and says nothing. A value
 * that is not a STRING is php's one hard failure here; everything else is a
 * warning and a connection made from wherever routing would have sent it.
 * Returns 0, or -1 with *pzErr set to php's refusal.
 */
static int SockCtxOptions(phl_stream_ctx *pCtxRes,ph7_sockopts *pOut,char *zHostBuf,int nHostBuf,
	const char **pzErr)
{
	ph7_value *pVal;
	SyZero(pOut,sizeof(*pOut));
	if( pCtxRes == 0 ){
		return 0;
	}
	pVal = PH7_StreamCtxOption(pCtxRes,"socket","backlog");
	if( pVal ){
		pOut->iBacklog = (int)ph7_value_to_int64(pVal);
	}
	pVal = PH7_StreamCtxOption(pCtxRes,"socket","so_reuseport");
	pOut->bReusePort = pVal != 0 && ph7_value_to_bool(pVal);
	pVal = PH7_StreamCtxOption(pCtxRes,"socket","tcp_nodelay");
	pOut->bNoDelay = pVal != 0 && ph7_value_to_bool(pVal);
	pVal = PH7_StreamCtxOption(pCtxRes,"socket","so_broadcast");
	pOut->bBroadcast = pVal != 0 && ph7_value_to_bool(pVal);
	pVal = PH7_StreamCtxOption(pCtxRes,"socket","ipv6_v6only");
	pOut->bV6Only = pVal != 0 && ph7_value_to_bool(pVal);
	pVal = PH7_StreamCtxOption(pCtxRes,"socket","bindto");
	if( pVal ){
		const char *zSpec;
		int nSpec = 0,i,nHost = -1;
		if( (pVal->iFlags & MEMOBJ_STRING) == 0 ){
			*pzErr = "local_addr context option is not a string.";
			return -1;
		}
		zSpec = (const char *)SyBlobData(&pVal->sBlob);
		nSpec = (int)SyBlobLength(&pVal->sBlob);
		/* NOT the bracketed grammar the openers read, deliberately: php's
		 * `bindto` is applied per RESOLVER CANDIDATE and what it does with one
		 * it cannot use in that candidate's family is three different things
		 * (skip in silence, warn and connect anyway, abandon the candidate),
		 * split by rules that are not the ones the wordings suggest -- so
		 * parsing `[::1]:0` here without them would make PHL warn where php
		 * says nothing. Measured and recorded. */
		for( i = 0 ; i + 1 < nSpec ; i++ ){
			if( zSpec[i] == ':' ){
				nHost = i;
				pOut->iBindPort = SockParsePort(&zSpec[i+1],nSpec - i - 1);
				break;
			}
		}
		if( nHost >= 0 ){
			if( nHost >= nHostBuf ){
				nHost = nHostBuf - 1;
			}
			if( nHost > 0 ){
				SyMemcpy(zSpec,zHostBuf,(sxu32)nHost);
			}
			zHostBuf[nHost] = 0;
			pOut->zBindHost = zHostBuf;
		}
	}
	return 0;
}
/*
 * php's PERSISTENT sockets, which pfsockopen() and STREAM_CLIENT_PERSISTENT ask
 * for: a second open of the SAME address hands back the very same resource
 * rather than a second connection — `$a === $b` — and fclose() is what ends it,
 * after which the next open dials again. The key is the address as the opener
 * spelled it, so "localhost:80" and "127.0.0.1:80" are two of them.
 */
static void SockPersistKey(char *zBuf,int nBuf,int bClientForm,const char *zAddr,int nAddr)
{
	/* php prefixes the key with the FUNCTION that asked, so a pfsockopen() and a
	 * persistent stream_socket_client() of one address are two connections. */
	SyBufferFormat(zBuf,(sxu32)nBuf,"%s__%.*s",
		bClientForm ? "stream_socket_client" : "pfsockopen",nAddr,zAddr);
}
static io_private * SockPersistFind(ph7_vm *pVm,const char *zKey)
{
	VmPersistSock *aSlot = (VmPersistSock *)SySetBasePtr(&pVm->aPersistSock);
	sxu32 i;
	for( i = 0 ; i < SySetUsed(&pVm->aPersistSock) ; i++ ){
		if( aSlot[i].zKey[0] && SyStrncmp(aSlot[i].zKey,zKey,(sxu32)SyStrlen(zKey) + 1) == 0 ){
			if( !IO_PRIVATE_INVALID(aSlot[i].pDev) ){
				return aSlot[i].pDev;
			}
			/* fclose()'d since: the slot is free for the next connection. */
			aSlot[i].zKey[0] = 0;
			aSlot[i].pDev = 0;
		}
	}
	return 0;
}
/*
 * Forget a kept connection whose socket is gone. The io_private itself stays
 * alive and stamped closed (a script may still hold the resource), so this only
 * frees the SLOT for the fresh connection about to take its place.
 */
static void SockPersistDrop(ph7_vm *pVm,const char *zKey)
{
	VmPersistSock *aSlot = (VmPersistSock *)SySetBasePtr(&pVm->aPersistSock);
	sxu32 i;
	for( i = 0 ; i < SySetUsed(&pVm->aPersistSock) ; i++ ){
		if( aSlot[i].zKey[0] && SyStrncmp(aSlot[i].zKey,zKey,(sxu32)SyStrlen(zKey) + 1) == 0 ){
			aSlot[i].zKey[0] = 0;
			aSlot[i].pDev = 0;
			return;
		}
	}
}
static void SockPersistKeep(ph7_vm *pVm,const char *zKey,io_private *pDev)
{
	VmPersistSock *aSlot = (VmPersistSock *)SySetBasePtr(&pVm->aPersistSock);
	VmPersistSock sSlot;
	sxu32 i;
	for( i = 0 ; i < SySetUsed(&pVm->aPersistSock) ; i++ ){
		if( aSlot[i].zKey[0] == 0 || IO_PRIVATE_INVALID(aSlot[i].pDev) ){
			SyZero(&aSlot[i],sizeof(VmPersistSock));
			Systrcpy(aSlot[i].zKey,(sxu32)sizeof(aSlot[i].zKey),zKey,0);
			aSlot[i].pDev = pDev;
			return;
		}
	}
	SyZero(&sSlot,sizeof(sSlot));
	Systrcpy(sSlot.zKey,(sxu32)sizeof(sSlot.zKey),zKey,0);
	sSlot.pDev = pDev;
	SySetPut(&pVm->aPersistSock,(const void *)&sSlot);
}
/*
 * php bounds every CONNECTED socket's reads by `default_socket_timeout` from the
 * moment it is opened — a read from a peer that has gone quiet answers FALSE
 * after it, with `timed_out` set — where this engine armed nothing and waited
 * forever. That is the difference between a program that reports a dead peer and
 * one that hangs.
 *
 * A LISTENING socket is deliberately left alone: php's accept timeout is its own
 * argument and its own select(), so arming the OS receive timeout here would
 * bound `stream_socket_accept($srv, -1)` — the wait a server asks to be
 * unbounded — at sixty seconds.
 */
static void SockArmDefaultTimeout(ph7_context *pCtx,io_private *pDev)
{
	ph7_int64 iSec;
	ph7_socket *pSock = pDev ? IoPrivateSocket(pDev) : 0;
	if( pSock == 0 || *pSock == PH7_NET_INVALID_SOCKET ){
		return;
	}
	iSec = PH7_VmIniGetInt(pCtx->pVm,"default_socket_timeout",60);
	if( iSec > 0 ){
		PH7_NetSetRwTimeout(*pSock,iSec,0);
		pDev->bHasTimeout = 1;
	}
}
/*
 * The out-params every address-taking opener carries, on the path that WORKED:
 * php writes 0 and "" into them rather than leaving whatever the caller's
 * variables already held.
 */
static void SockAddressSuccess(ph7_context *pCtx,ph7_value **apArg,int nArg,int iArgErrno,int iArgErrstr)
{
	ph7_value *pTmp = ph7_context_new_scalar(pCtx);
	if( pTmp == 0 ){
		return;
	}
	if( iArgErrno >= 0 && nArg > iArgErrno ){
		ph7_value_int(pTmp,0);
		PH7_VmStoreArgByRef(pCtx->pVm,apArg[iArgErrno],pTmp);
	}
	if( iArgErrstr >= 0 && nArg > iArgErrstr ){
		ph7_value_string(pTmp,"",0);
		PH7_VmStoreArgByRef(pCtx->pVm,apArg[iArgErrstr],pTmp);
	}
}
/*
 * The failure shape the whole address-taking family shares: php words the
 * reason into BOTH the by-ref out-params and a warning naming the address as
 * the script wrote it. The `$errno` out-param stays 0 for everything the
 * ADDRESS itself is refused for — php only ever reports an OS code for a
 * connect() that reached the network.
 */
static void SockAddressFailure(ph7_context *pCtx,ph7_value **apArg,int nArg,int iArgErrno,int iArgErrstr,
	const char *zAddr,int nAddr,const char *zErr,int iErrno)
{
	ph7_value *pTmp;
	/* php's two halves do not agree about a failure that logged NO text: the
	 * out-param keeps the empty string php pre-assigned it, and the warning
	 * says `Unknown error` in its place. A datagram address given the default
	 * $flags is the one arm that reaches here (php's udp ops refuse LISTEN
	 * silently), so the distinction is user-visible rather than theoretical. */
	const char *zWarn = zErr ? zErr : "Unknown error";
	if( zErr == 0 ){
		zErr = "";
	}
	/* NOTE: ph7_context_throw_error_format already prepends "fname(): " */
	ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Unable to connect to %.*s (%s)",
		nAddr,zAddr,zWarn);
	/* php fills the out-params AFTER it warned: a handler looking at them
	 * from the warning still finds what they held before */
	pTmp = ph7_context_new_scalar(pCtx);
	if( pTmp ){
		if( iArgErrno >= 0 && nArg > iArgErrno ){
			ph7_value_int(pTmp,iErrno);
			PH7_VmStoreArgByRef(pCtx->pVm,apArg[iArgErrno],pTmp);
		}
		if( iArgErrstr >= 0 && nArg > iArgErrstr ){
			ph7_value_string(pTmp,zErr,-1);
			PH7_VmStoreArgByRef(pCtx->pVm,apArg[iArgErrstr],pTmp);
		}
	}
}
/*
 * The one failure whose message names the HOST, and the one php reports TWICE:
 * its transport raises the text on its own before the opener that asked repeats
 * it inside "Unable to connect to". Composed here because net.c hands back a
 * static string and only the caller has the name to word in.
 */
static const char * SockResolveFailure(ph7_context *pCtx,const char *zHost,char *zBuf,int nBuf)
{
	SyBufferFormat(zBuf,(sxu32)nBuf,
		"php_network_getaddresses: getaddrinfo for %s failed: Name or service not known",zHost);
	ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"%s",zBuf);
	return zBuf;
}
/* int (*xStat)(void *,ph7_value *,ph7_value *)
 *
 * php's socket ops stat the DESCRIPTOR, so fstat() on a socket answers whatever
 * the platform's fstat() says about one -- a full record on both boxes here,
 * with the S_IFSOCK mode. The same call, so the same platform answer, failure
 * included. */
static int SockStreamData_Stat(void *pHandle,ph7_value *pArray,ph7_value *pWorker)
{
	sock_private *pSock = (sock_private *)pHandle;
	if( pSock == 0 ){
		return -1;
	}
#ifdef __WINNT__
	/* php's socket ops do not stat at all on Windows: they SUCCEED with a
	 * zeroed record, so fstat() there is an array of zeros with the -1
	 * blksize/blocks every Windows stat carries. A SOCKET is not a CRT
	 * descriptor either, so asking one would be a call on a descriptor number
	 * nothing opened. (Read back from php 8.5.8 on the gate guest.) */
	{
		ph7_int64 aVal[13];
		int i;
		for( i = 0 ; i < 11 ; ++i ){ aVal[i] = 0; }
		aVal[11] = -1;
		aVal[12] = -1;
		SXUNUSED(pSock);
		return PH7_VfsStatFill(pArray,pWorker,aVal);
	}
#else
	return PH7_VfsStatFromFd((int)pSock->sock,pArray,pWorker);
#endif
}
PH7_PRIVATE const ph7_io_stream sTCP_Stream = {
	"tcp",
	PH7_IO_STREAM_VERSION,
	SockStreamData_Open, /* xOpen */
	0,   /* xOpenDir */
	SockStreamData_Close,/* xClose */
	0,  /* xCloseDir */
	SockStreamData_Read, /* xRead */
	0,  /* xReadDir */
	SockStreamData_Write,/* xWrite */
	0,  /* xSeek (sockets are not seekable) */
	0,  /* xLock */
	0,  /* xRewindDir */
	0,  /* xTell: none, so the stream layer's own counter answers ftell() */
	0,  /* xTrunc: none at all, which is php's `Can't truncate this stream!` */
	0,  /* xSync */
	SockStreamData_Stat  /* xStat */
};
#endif /* PH7_ENABLE_NET */
/*
 * Userland stream wrappers (stream_wrapper_register). The engine's device
 * callbacks receive no device pointer, so each registered wrapper needs its
 * OWN xOpen thunk: PHL keeps a bounded pool of PHL_UWRAP_MAX slots, each with
 * a static thunk that knows its index (recorded limit; php has no cap). The
 * thunks are listed by PHL_UWRAP_EACH, so raising the limit is one more row.
 * The handle carries the userland object, and every stream op dispatches the
 * php streamWrapper protocol method on it.
 */
#define PHL_UWRAP_MAX 64
/* X(n) for every slot index */
#define PHL_UWRAP_EACH(X) \
	X(0) X(1) X(2) X(3) X(4) X(5) X(6) X(7) \
	X(8) X(9) X(10) X(11) X(12) X(13) X(14) X(15) \
	X(16) X(17) X(18) X(19) X(20) X(21) X(22) X(23) \
	X(24) X(25) X(26) X(27) X(28) X(29) X(30) X(31) \
	X(32) X(33) X(34) X(35) X(36) X(37) X(38) X(39) \
	X(40) X(41) X(42) X(43) X(44) X(45) X(46) X(47) \
	X(48) X(49) X(50) X(51) X(52) X(53) X(54) X(55) \
	X(56) X(57) X(58) X(59) X(60) X(61) X(62) X(63)
typedef struct uwrap_slot uwrap_slot;
struct uwrap_slot
{
	ph7_vm *pVm;              /* owning VM (0 = free slot) */
	char zScheme[32];         /* protocol name */
	char zClass[512];         /* userland wrapper class, NUL-terminated for the `%s`
	                           * diagnostics -- but an ANONYMOUS class's name has a
	                           * NUL of its own inside it and a file path behind that,
	                           * which is why the length is kept beside the buffer and
	                           * why the buffer is not 128 bytes any more. Terminator
	                           * and length together are php's two faces of the name:
	                           * `%s` shows `class@anonymous`, the lookup wants all
	                           * of it. */
	int nClass;               /* zClass length, NUL bytes included */
	int bIsUrl;               /* registered with STREAM_IS_URL: opening it is gated
	                           * by allow_url_fopen, INCLUDING it by
	                           * allow_url_include */
	ph7_io_stream sStream;    /* the device handed to the VM */
	struct uwrap_factory *pFactory; /* its "stream factory" resource (get_resources()) */
};
/*
 * The "stream factory" php registers for a userland wrapper: one count for the
 * registration and one for every stream or directory opened through it until
 * that is closed. The last count gone, it leaves the resource list and is
 * freed -- unless get_resources() ever handed it to the script, which is the
 * only way a value can name one: then the record stays for the VM, so that
 * value never names freed memory. Its header is io_private-shaped, built by
 * hand, kind in iMagic.
 */
typedef struct uwrap_factory uwrap_factory;
struct uwrap_factory
{
	io_private base;
	ph7_vm *pVm;
	sxu32 nRef;
	int bHanded;   /* a value was made for it (get_resources()) */
};
static void UwrapFactoryUnref(uwrap_factory *pF)
{
	if( pF && pF->nRef > 0 && --pF->nRef == 0 ){
		ph7_vm *pVm = pF->pVm;
		PH7_VmResourceForget(pVm,(void *)pF);
		if( !pF->bHanded ){
			pF->base.iMagic = 0;
			SyMemBackendFree(&pVm->sAllocator,pF);
		}
	}
}
/* get_resources() is about to make a value for pRes: a factory remembers it. */
PH7_PRIVATE void PH7_StreamFactoryHanded(void *pRes)
{
	io_private *pDev = (io_private *)pRes;
	if( pDev && pDev->iHead != IO_PRIVATE_HEAD_MAGIC && pDev->iMagic == STREAM_FACTORY_MAGIC ){
		((uwrap_factory *)pRes)->bHanded = 1;
	}
}
typedef struct uwrap_handle uwrap_handle;
struct uwrap_handle
{
	ph7_vm *pVm;
	ph7_class_instance *pObj; /* the wrapper instance (one per open stream) */
	int iSlot;
	int bEof;
	int bInclude;             /* opened by include/require: its methods run at that line */
	int bWritten;             /* a write took bytes since the last flush (php's WAS_WRITTEN) */
	int bNoSeek;              /* the class has no stream_seek(): php's NO_SEEK, for good */
	sxu32 nWriteChunk;        /* the stream's chunk size: php writes a userland stream in pieces of it */
	ph7_int64 iTold;          /* what stream_tell() answered after the last seek */
	int nBusy;                /* php's PHP_STREAM_FLAG_NO_FCLOSE: a read, write, seek or
	                           * cast op is calling into the wrapper, and fclose() of this
	                           * stream from there is refused (it freed the handle under
	                           * the op) */
	uwrap_factory *pFactory;  /* the factory this open holds a count on, to its close */
};
static uwrap_slot g_aUwrap[PHL_UWRAP_MAX];
/*
 * Was this device registered with STREAM_IS_URL? Only a userland wrapper can
 * carry the flag, so the answer is a scan of the registration slots.
 */
PH7_PRIVATE int PH7_StreamIsUrlWrapper(const ph7_io_stream *pStream)
{
	int i;
	/* php marks its own data:// wrapper a URL, and that is the one that matters
	 * here: `include 'data://text/plain;base64,…'` executes bytes from the URI
	 * itself, which is why php refuses it unless allow_url_include says
	 * otherwise. php:// is NOT a URL wrapper in php and stays open. */
	if( pStream && pStream->zName
	 && SyStrlen(pStream->zName) == 4 && SyStrnicmp(pStream->zName,"data",4) == 0 ){
		return 1;
	}
#ifdef PH7_ENABLE_NET
	/* http:// is php's STREAM_IS_URL wrapper proper: allow_url_fopen switches it
	 * off wholesale, and allow_url_include -- off by default -- is what stops an
	 * `include 'http://…'` from executing whatever answered. */
	if( PH7_HttpStreamIs(pStream) ){
		return 1;
	}
#endif
	for( i = 0 ; i < PHL_UWRAP_MAX ; i++ ){
		if( g_aUwrap[i].pVm && &g_aUwrap[i].sStream == pStream ){
			return g_aUwrap[i].bIsUrl;
		}
	}
	return 0;
}
/*
 * Is this device one of the userland wrapper slots? php labels every such
 * stream `user-space` rather than by its protocol. A WITHDRAWN slot counts too:
 * a stream opened before stream_wrapper_unregister() keeps its wrapper instance
 * and goes on working through it in php, so its handle is still the wrapper's.
 */
static int IoPrivateIsUwrap(const ph7_io_stream *pStream)
{
	return UwrapIsSlotDevice(pStream);
}
/*
 * The wrapper instances serving the streams still on the end-of-run list. They
 * sit in no PHP value -- the stream holds them -- yet php's store reaches them, so
 * the shutdown destructor pass calls their __destruct before the streams close.
 */
PH7_PRIVATE void PH7_StreamShutdownInstances(ph7_vm *pVm,SySet *pOut)
{
	io_private **apDev = (io_private **)SySetBasePtr(&pVm->aShutClose);
	sxu32 n,nUsed = SySetUsed(&pVm->aShutClose);
	for( n = 0 ; n < nUsed ; ++n ){
		io_private *pDev = apDev[n];
		if( pDev->iMagic == IO_PRIVATE_MAGIC && pDev->pHandle && IoPrivateIsUwrap(pDev->pStream) ){
			uwrap_handle *pH = (uwrap_handle *)pDev->pHandle;
			if( pH->pObj && (pH->pObj->iFlags & CLASS_INSTANCE_DTOR_CALLED) == 0 ){
				SySetPut(pOut,(const void *)&pH->pObj);
			}
		}
	}
}
/*
 * Is this device one of the registration slots at all, live or withdrawn? A
 * withdrawn slot has had its pVm cleared, and restore() has to tell a withdrawn
 * userland wrapper from a built-in.
 */
static int UwrapIsSlotDevice(const ph7_io_stream *pStream)
{
	int i;
	for( i = 0 ; i < PHL_UWRAP_MAX ; i++ ){
		if( &g_aUwrap[i].sStream == pStream ){
			return 1;
		}
	}
	return 0;
}
/* Forward: the protocol dispatcher is defined just below. */
static int UwrapCall(uwrap_handle *pH,const char *zMethod,int nArg,ph7_value **apArg,
	ph7_value *pResult);
static ph7_class_method * UwrapMethod(ph7_class *pClass,const char *zMethod);
/*
 * A warning from inside a userland stream op, under the builtin that drove it --
 * fread(), feof(), file_get_contents() -- the way php's php_error_docref names it.
 */
static void UwrapWarn(uwrap_handle *pH,const char *zFmt,...)
{
	va_list ap;
	va_start(ap,zFmt);
	PH7_VmThrowErrorAp(pH->pVm,pH->pVm->pCalleeName,PH7_CTX_WARNING,zFmt,ap);
	va_end(ap);
}
/*
 * php's end-of-file flag for a userland stream (bEof): the wrapper cannot raise it
 * itself, so php asks streamWrapper::stream_eof() after EVERY read (UwrapRead),
 * and feof() asks once more only while the flag is down -- its liveness check --
 * and latches a yes. A seek lowers it. Returns 0 when the handle is not a
 * userland stream (nothing written to *pAnswer).
 *
 * stream_get_meta_data() asks the same question: a userland stream has no meta
 * data of its own for php to copy the flag from. The liveness check is stricter
 * than the read op's: the answer must be a BOOL, and anything else is a warning
 * and an end.
 */
static int UwrapHandleAtEof(uwrap_handle *pH);
static int IoPrivateUwrapEof(io_private *pDev,int *pAnswer)
{
	if( pDev == 0 || pDev->pHandle == 0 || !IoPrivateIsUwrap(pDev->pStream) ){
		return 0;
	}
	*pAnswer = UwrapHandleAtEof((uwrap_handle *)pDev->pHandle);
	return 1;
}
/*
 * The same question for a userland handle read without a stream around it
 * (file_get_contents()): -1 when pStream is not a userland wrapper.
 */
static int UwrapStreamAtEof(const ph7_io_stream *pStream,void *pHandle)
{
	if( pHandle == 0 || !IoPrivateIsUwrap(pStream) ){
		return -1;
	}
	return UwrapHandleAtEof((uwrap_handle *)pHandle);
}
static int UwrapHandleAtEof(uwrap_handle *pH)
{
	ph7_class_method *pMeth;
	ph7_value sRet;
	if( pH->bEof || pH->pObj == 0 ){
		return pH->bEof;
	}
	pMeth = UwrapMethod(pH->pObj->pClass,"stream_eof");
	if( pMeth == 0 ){
		UwrapWarn(pH,
			"%z::stream_eof is not implemented! Assuming EOF",&pH->pObj->pClass->sDisp);
		pH->bEof = 1;
		return 1;
	}
	PH7_MemObjInit(pH->pVm,&sRet);
	if( UwrapCall(pH,"stream_eof",0,0,&sRet) != 0 ){
		pH->bEof = 1;   /* it threw: php's "no" from a liveness check */
	}else if( sRet.iFlags & MEMOBJ_BOOL ){
		pH->bEof = ph7_value_to_bool(&sRet) ? 1 : 0;
	}else{
		char zGiven[64];
		UwrapWarn(pH,
			"%z::stream_eof value must be of type bool, %s given",&pH->pObj->pClass->sDisp,
			VmValueGivenName(&sRet,zGiven,sizeof(zGiven)));
		pH->bEof = 1;
	}
	PH7_MemObjRelease(&sRet);
	return pH->bEof;
}
/*
 * Raise a userland stream's end-of-file flag once a whole-stream read has had
 * its empty answer, so the line reader that cuts what was read stops there.
 */
static void UwrapLatchEof(io_private *pDev)
{
	if( pDev->pHandle != 0 && IoPrivateIsUwrap(pDev->pStream) ){
		((uwrap_handle *)pDev->pHandle)->bEof = 1;
	}
}
/*
 * Lower a userland stream's end-of-file flag, as every php seek does.
 */
static void IoPrivateUwrapLowerEof(io_private *pDev)
{
	if( pDev->pHandle != 0 && IoPrivateIsUwrap(pDev->pStream) ){
		((uwrap_handle *)pDev->pHandle)->bEof = 0;
	}
}
/*
 * Whether a userland stream's end-of-file flag is up: php's line reader stops
 * there, with nothing buffered, rather than reading again.
 */
static int IoPrivateUwrapAtLatchedEof(io_private *pDev)
{
	return pDev->pHandle != 0 && IoPrivateIsUwrap(pDev->pStream)
		&& ((uwrap_handle *)pDev->pHandle)->bEof;
}
/*
 * The wrapper INSTANCE serving an open userland stream (php's `wrapper_data`),
 * or 0 for any other device.
 */
static ph7_class_instance * IoPrivateUwrapObject(io_private *pDev)
{
	if( pDev == 0 || pDev->pHandle == 0 || !IoPrivateIsUwrap(pDev->pStream) ){
		return 0;
	}
	return ((uwrap_handle *)pDev->pHandle)->pObj;
}
/*
 * php reaches every wrapper method through zend_call_method_if_exists, which a class's
 * __call answers for one it does not declare -- stream_open, url_stat and the rest
 * alike. UwrapInvoke, told the name, makes the call __call's.
 */
static ph7_class_method * UwrapMethod(ph7_class *pClass,const char *zMethod)
{
	ph7_class_method *pMeth = PH7_ClassExtractMethod(pClass,zMethod,(sxu32)SyStrlen(zMethod));
	if( pMeth == 0 ){
		pMeth = PH7_ClassExtractMethod(pClass,"__call",sizeof("__call")-1);
	}
	return pMeth;
}
/* Call $obj->$zMethod(...) and copy the result into pResult (may be 0) */
/*
 * Call a userland wrapper's method. The INTERNAL function doing the IO is what
 * calls it, so php gives it no call site -- `[internal function]:
 * W->stream_open()`, then the fopen() as a frame of its own. An include is not a
 * function: what it opens runs its methods at the include line.
 */
static sxi32 UwrapInvoke(ph7_vm *pVm,ph7_class_instance *pObj,ph7_class_method *pMeth,
	const char *zMethod,ph7_value *pResult,int nArg,ph7_value **apArg,int bInclude)
{
	ph7_value sName,sArgs,*apMagic[2];
	int bMagic = zMethod != 0 && pMeth->sFunc.sName.nByte == sizeof("__call")-1
		&& SyStrnicmp(pMeth->sFunc.sName.zString,"__call",sizeof("__call")-1) == 0
		&& SyStrnicmp(zMethod,"__call",sizeof("__call")) != 0;
	sxi32 rc;
	int i;
	if( !bInclude ){
		pVm->bCallbackWeak = 1;
	}
	if( !bMagic ){
		rc = PH7_VmCallClassMethod(pVm,pObj,pMeth,pResult,nArg,apArg);
		pVm->bCallbackWeak = 0; /* clear if the dispatch never reached an OP_CALL */
		return rc;
	}
	/* a method the class does not declare, answered by its __call($name, $args) */
	PH7_MemObjInit(pVm,&sName);
	PH7_MemObjInit(pVm,&sArgs);
	ph7_value_string(&sName,zMethod,-1);
	PH7_MemObjToHashmap(&sArgs);
	for( i = 0 ; i < nArg ; ++i ){
		ph7_array_add_elem(&sArgs,0,apArg[i]);
	}
	apMagic[0] = &sName;
	apMagic[1] = &sArgs;
	rc = PH7_VmCallClassMethod(pVm,pObj,pMeth,pResult,2,apMagic);
	pVm->bCallbackWeak = 0;
	PH7_MemObjRelease(&sName);
	PH7_MemObjRelease(&sArgs);
	return rc;
}
static int UwrapCall(uwrap_handle *pH,const char *zMethod,int nArg,ph7_value **apArg,
	ph7_value *pResult)
{
	ph7_class_method *pMeth;
	if( pH == 0 || pH->pObj == 0 ){
		return -1;
	}
	if( pH->pVm->pHeldExc ){
		/* php calls no userland method while an exception is pending: the op
		 * fails as a throw would have failed it */
		return -1;
	}
	pMeth = UwrapMethod(pH->pObj->pClass,zMethod);
	if( pMeth == 0 ){
		return -1;
	}
	{
		sxi32 rc = UwrapInvoke(pH->pVm,pH->pObj,pMeth,zMethod,pResult,nArg,apArg,pH->bInclude);
		if( rc != SXRET_OK ){
			if( PH7_CALLBACK_UNWOUND(rc) ){
				pH->pVm->rcUwrapUnwound = rc;
			}
			return -1;
		}
	}
	return 0;
}
static ph7_int64 UwrapReadOp(uwrap_handle *pH,void *pBuffer,ph7_int64 nRead)
{
	ph7_value sArg,sRet;
	const char *zData;
	int nData = 0;
	ph7_int64 n = 0;
	int rc;
	/* php's read op calls stream_read() whatever the end flag says; the flag
	 * only stops the LINE reader. A class without the method fails the read
	 * silently -- php's "is not implemented" check sits behind the one for a
	 * call that produced nothing, and never fires -- and so does a false
	 * answer or a throw. */
	if( pH == 0 || pH->pObj == 0 ){
		return -1;
	}
	PH7_MemObjInit(pH->pVm,&sArg);
	PH7_MemObjInit(pH->pVm,&sRet);
	ph7_value_int64(&sArg,nRead);
	{
		ph7_value *apArg[1];
		apArg[0] = &sArg;
		rc = UwrapCall(pH,"stream_read",1,apArg,&sRet);
	}
	if( rc != 0 || ((sRet.iFlags & MEMOBJ_BOOL) && !ph7_value_to_bool(&sRet)) ){
		PH7_MemObjRelease(&sArg);
		PH7_MemObjRelease(&sRet);
		return -1;
	}
	/* php casts the answer the user-visible way. An array warns and reads
	 * "Array". An object with no __toString() is php's Error, failing the read
	 * before stream_eof() is asked -- and pending while the driving builtin
	 * finishes (PH7_VmHoldException), so it surfaces when that returns. Where no
	 * internal call drives the read (an include) the read only fails. */
	if( PH7_MemObjIsNotStringable(&sRet) ){
		ph7_vm *pVm = pH->pVm;
		VmNativeCall *pNat = PH7_VmHoldingCall(pVm);
		if( pNat ){
			sxi32 nBrcIn = pVm->nBoundaryRc;
			sxu32 nFenceIn = pVm->nThrowFence;
			ph7_class_instance *pExcIn = pVm->pFencedExc,*pExc;
			pVm->pFencedExc = 0;
			pVm->nThrowFence = SySetUsed(&pVm->aException) + 1;
			PH7_MemObjToStringUV(&sRet);
			pVm->nThrowFence = nFenceIn;
			pExc = pVm->pFencedExc;
			pVm->pFencedExc = pExcIn;
			if( pExc ){
				pVm->nBoundaryRc = nBrcIn; /* nothing was caught in place */
				PH7_VmHoldException(pVm,pNat,pExc);
			}
		}
		PH7_MemObjRelease(&sArg);
		PH7_MemObjRelease(&sRet);
		return -1;
	}
	PH7_MemObjToStringUV(&sRet);
	zData = ph7_value_to_string(&sRet,&nData);
	if( nData > 0 ){
		if( (ph7_int64)nData > nRead ){
			UwrapWarn(pH,
				"%z::stream_read - read %qd bytes more data than requested (%d read, %qd max) - excess data will be lost",
				&pH->pObj->pClass->sDisp,(ph7_int64)nData - nRead,nData,nRead);
			nData = (int)nRead;
		}
		SyMemcpy(zData,pBuffer,(sxu32)nData);
		n = nData;
	}
	PH7_MemObjRelease(&sArg);
	PH7_MemObjRelease(&sRet);
	/* The wrapper has no way to raise the end flag itself, so php asks after
	 * every read: any truthy answer raises it, a missing method is a warning
	 * and an end, and either failure fails the READ, bytes and all. */
	if( UwrapMethod(pH->pObj->pClass,"stream_eof") == 0 ){
		UwrapWarn(pH,
			"%z::stream_eof is not implemented! Assuming EOF",&pH->pObj->pClass->sDisp);
		pH->bEof = 1;
		return -1;
	}
	PH7_MemObjInit(pH->pVm,&sRet);
	rc = UwrapCall(pH,"stream_eof",0,0,&sRet);
	if( rc != 0 ){
		PH7_MemObjRelease(&sRet);
		pH->bEof = 1;
		return -1;
	}
	if( ph7_value_to_bool(&sRet) ){
		pH->bEof = 1;
	}
	PH7_MemObjRelease(&sRet);
	return n;
}
static ph7_int64 UwrapRead(void *pHandle,void *pBuffer,ph7_int64 nRead)
{
	uwrap_handle *pH = (uwrap_handle *)pHandle;
	ph7_int64 n;
	if( pH == 0 ){
		return -1;
	}
	pH->nBusy++;
	n = UwrapReadOp(pH,pBuffer,nRead);
	pH->nBusy--;
	return n;
}
/*
 * php's write op for a userland stream: one stream_write($data). A false answer, a
 * throw or a class without the method (php's `is not implemented!` warning) fails
 * the write; anything else is taken as an int (true is 1, "2" is 2, "abc" is 0), and
 * an answer past what was handed over is php's `wrote N bytes more data than
 * requested` warning and the length itself.
 */
static ph7_int64 UwrapWriteOnce(uwrap_handle *pH,const char *zBuf,ph7_int64 nWrite)
{
	ph7_value sArg,sRet;
	ph7_value *apArg[1];
	ph7_int64 n;
	int rc;
	if( UwrapMethod(pH->pObj->pClass,"stream_write") == 0 ){
		UwrapWarn(pH,"%z::stream_write is not implemented!",&pH->pObj->pClass->sDisp);
		return -1;
	}
	PH7_MemObjInit(pH->pVm,&sArg);
	PH7_MemObjInit(pH->pVm,&sRet);
	ph7_value_string(&sArg,zBuf,(int)nWrite);
	apArg[0] = &sArg;
	pH->nBusy++;
	rc = UwrapCall(pH,"stream_write",1,apArg,&sRet);
	pH->nBusy--;
	if( rc != 0 || ((sRet.iFlags & MEMOBJ_BOOL) && !ph7_value_to_bool(&sRet)) ){
		n = -1;
	}else{
		n = ph7_value_to_int64(&sRet);
		if( n > nWrite ){
			UwrapWarn(pH,"%z::stream_write wrote %qd bytes more data than requested (%qd written, %qd max)",
				&pH->pObj->pClass->sDisp,n - nWrite,n,nWrite);
			n = nWrite;
		}
	}
	PH7_MemObjRelease(&sArg);
	PH7_MemObjRelease(&sRet);
	return n;
}
/*
 * php writes a userland stream in pieces of the stream's chunk size, and goes on
 * while each piece is taken at least in part: a wrapper that answers 1 is asked
 * again for the rest. The first answer of 0 or less ends it -- the bytes written
 * so far, or that answer when there were none.
 */
static ph7_int64 UwrapWrite(void *pHandle,const void *pBuf,ph7_int64 nWrite)
{
	uwrap_handle *pH = (uwrap_handle *)pHandle;
	const char *zBuf = (const char *)pBuf;
	ph7_int64 nDone = 0;
	if( pH == 0 || pH->pObj == 0 ){
		return -1;
	}
	while( nWrite > 0 ){
		ph7_int64 nPiece = nWrite;
		ph7_int64 n;
		if( pH->nWriteChunk > 0 && nPiece > (ph7_int64)pH->nWriteChunk ){
			nPiece = (ph7_int64)pH->nWriteChunk;
		}
		n = UwrapWriteOnce(pH,zBuf,nPiece);
		if( n <= 0 ){
			return nDone > 0 ? nDone : (n < 0 ? -1 : 0);
		}
		pH->bWritten = 1;
		zBuf += n;
		nWrite -= n;
		nDone += n;
	}
	return nDone;
}
/*
 * fflush(): the wrapper's stream_flush(), whose truth is the answer -- a wrapper
 * with no such method answers FALSE, silently. Any flush settles the writes so far,
 * so a close after it has nothing left to flush.
 */
static int UwrapSync(void *pHandle)
{
	uwrap_handle *pH = (uwrap_handle *)pHandle;
	ph7_value sRet;
	int rc;
	if( pH == 0 ){
		return -1;
	}
	pH->bWritten = 0;
	PH7_MemObjInit(pH->pVm,&sRet);
	rc = UwrapCall(pH,"stream_flush",0,0,&sRet);
	if( rc == 0 ){
		rc = ph7_value_to_bool(&sRet) ? PH7_OK : -1;
	}
	PH7_MemObjRelease(&sRet);
	return rc;
}
/*
 * php's seek op for a userland stream. The position is not the stream layer's to
 * compute: after a stream_seek() that answers truthy, php asks stream_tell() and
 * takes an INT answer as the new position -- anything else fails the seek, and a
 * class without the method is a warning. A class with no stream_seek() at all is
 * marked unseekable for the rest of the stream's life, silently; the caller
 * reports "Stream does not support seeking". UwrapTell answers what the last
 * seek learned, and the wrapper is never asked otherwise: php's ftell() reads its
 * own counter, which starts at 0.
 */
static int UwrapSeekOp(uwrap_handle *pH,ph7_int64 iOfft,int whence)
{
	ph7_value sOfft,sWhence,sRet;
	ph7_value *apArg[2];
	int rc;
	if( pH == 0 || pH->pObj == 0 ){
		return -1;
	}
	if( pH->bNoSeek ){
		return SXERR_NOTIMPLEMENTED;
	}
	if( UwrapMethod(pH->pObj->pClass,"stream_seek") == 0 ){
		pH->bNoSeek = 1;
		return SXERR_NOTIMPLEMENTED;
	}
	PH7_MemObjInit(pH->pVm,&sOfft);
	PH7_MemObjInit(pH->pVm,&sWhence);
	PH7_MemObjInit(pH->pVm,&sRet);
	ph7_value_int64(&sOfft,iOfft);
	ph7_value_int(&sWhence,whence);
	apArg[0] = &sOfft;
	apArg[1] = &sWhence;
	rc = UwrapCall(pH,"stream_seek",2,apArg,&sRet);
	if( rc == 0 ){
		pH->bEof = 0;
		rc = ph7_value_to_bool(&sRet) ? PH7_OK : -1;
	}
	PH7_MemObjRelease(&sOfft);
	PH7_MemObjRelease(&sWhence);
	PH7_MemObjRelease(&sRet);
	if( rc != PH7_OK ){
		return rc;
	}
	/* now determine where we are */
	if( UwrapMethod(pH->pObj->pClass,"stream_tell") == 0 ){
		UwrapWarn(pH,"%z::stream_tell is not implemented!",&pH->pObj->pClass->sDisp);
		return -1;
	}
	PH7_MemObjInit(pH->pVm,&sRet);
	rc = UwrapCall(pH,"stream_tell",0,0,&sRet);
	if( rc == 0 && (sRet.iFlags & MEMOBJ_INT) ){
		pH->iTold = ph7_value_to_int64(&sRet);
		rc = PH7_OK;
	}else{
		rc = -1;
	}
	PH7_MemObjRelease(&sRet);
	return rc;
}
static int UwrapSeek(void *pHandle,ph7_int64 iOfft,int whence)
{
	uwrap_handle *pH = (uwrap_handle *)pHandle;
	int rc;
	if( pH == 0 ){
		return -1;
	}
	pH->nBusy++;
	rc = UwrapSeekOp(pH,iOfft,whence);
	pH->nBusy--;
	return rc;
}
static ph7_int64 UwrapTell(void *pHandle)
{
	uwrap_handle *pH = (uwrap_handle *)pHandle;
	return pH ? pH->iTold : -1;
}
/*
 * php's locking option for a userland stream: streamWrapper::stream_lock() handed
 * php's OWN operation value -- LOCK_SH 1, LOCK_EX 2, LOCK_UN 3, each | LOCK_NB 4 --
 * or 0, which is php_stream_supports_lock() asking whether the stream can lock at
 * all. Answers php's option result: 0 for a true answer, 1 for false, -2 for any
 * other value, -1 for a throw or a missing method (php's `is not implemented!`
 * warning), except that a class without the method passes the support question.
 */
static int UwrapLockOp(void *pHandle,int iOp)
{
	uwrap_handle *pH = (uwrap_handle *)pHandle;
	ph7_value sOp,sRet;
	ph7_value *apArg[1];
	int rc;
	if( pH == 0 || pH->pObj == 0 ){
		return -1;
	}
	if( UwrapMethod(pH->pObj->pClass,"stream_lock") == 0 ){
		if( iOp == 0 ){
			return 0;
		}
		UwrapWarn(pH,"%z::stream_lock is not implemented!",&pH->pObj->pClass->sDisp);
		return -1;
	}
	PH7_MemObjInit(pH->pVm,&sOp);
	PH7_MemObjInit(pH->pVm,&sRet);
	ph7_value_int(&sOp,iOp);
	apArg[0] = &sOp;
	if( UwrapCall(pH,"stream_lock",1,apArg,&sRet) != 0 ){
		rc = -1;
	}else if( sRet.iFlags & MEMOBJ_BOOL ){
		rc = ph7_value_to_bool(&sRet) ? 0 : 1;
	}else{
		rc = -2;
	}
	PH7_MemObjRelease(&sOp);
	PH7_MemObjRelease(&sRet);
	return rc;
}
/*
 * php's truncation option for a userland stream: streamWrapper::stream_truncate(),
 * whose ABSENCE is the stream not supporting truncation at all (the caller's
 * "Can't truncate this stream!", and no warning of the wrapper's own). A true
 * answer succeeds; false and a throw fail silently; any other answer is php's
 * `value must be of type bool` warning and a failure.
 */
static int UwrapTrunc(void *pHandle,ph7_int64 nSize)
{
	uwrap_handle *pH = (uwrap_handle *)pHandle;
	ph7_value sSize,sRet;
	ph7_value *apArg[1];
	int rc;
	if( pH == 0 || pH->pObj == 0 ){
		return -1;
	}
	if( UwrapMethod(pH->pObj->pClass,"stream_truncate") == 0 ){
		return SXERR_NOTIMPLEMENTED;
	}
	if( nSize < 0
#ifdef __WINNT__
	 || nSize > 2147483647 /* php's LONG_MAX, 32 bits wide on Windows */
#endif
	 ){
		return -1;
	}
	PH7_MemObjInit(pH->pVm,&sSize);
	PH7_MemObjInit(pH->pVm,&sRet);
	ph7_value_int64(&sSize,nSize);
	apArg[0] = &sSize;
	if( UwrapCall(pH,"stream_truncate",1,apArg,&sRet) != 0 ){
		rc = -1;
	}else if( sRet.iFlags & MEMOBJ_BOOL ){
		rc = ph7_value_to_bool(&sRet) ? PH7_OK : -1;
	}else{
		char zGiven[64];
		UwrapWarn(pH,"%z::stream_truncate value must be of type bool, %s given",
			&pH->pObj->pClass->sDisp,VmValueGivenName(&sRet,zGiven,sizeof(zGiven)));
		rc = -1;
	}
	PH7_MemObjRelease(&sSize);
	PH7_MemObjRelease(&sRet);
	return rc;
}
/* The xLock door, from the engine's lock value space to php's operation. */
static int UwrapLock(void *pHandle,int nLock)
{
	int iOp;
	switch( nLock ){
	case PH7_IO_LOCK_SH:    iOp = 1; break;
	case PH7_IO_LOCK_EX:    iOp = 2; break;
	case PH7_IO_LOCK_SH_NB: iOp = 1|4; break;
	case PH7_IO_LOCK_EX_NB: iOp = 2|4; break;
	default:                iOp = 3; break;
	}
	return UwrapLockOp(pHandle,iOp) == 0 ? PH7_OK : -1;
}
/*
 * Whether a userland stream is unseekable for good (its class has no
 * stream_seek()): php then emulates a forward relative seek by reading.
 */
static int IoPrivateUwrapNoSeek(io_private *pDev)
{
	return pDev->pHandle != 0 && IoPrivateIsUwrap(pDev->pStream)
		&& ((uwrap_handle *)pDev->pHandle)->bNoSeek;
}
static void UwrapClose(void *pHandle)
{
	uwrap_handle *pH = (uwrap_handle *)pHandle;
	if( pH == 0 ){
		return;
	}
	if( pH->bWritten ){
		/* php's close saves what was written first (_php_stream_free) */
		(void)UwrapSync(pH);
	}
	if( pH->pVm->nBoundaryRc != PH7_EXCEPTION ){
		/* (php calls no user code while an exception is in flight: a stream an
		 * include closes because its stream_read() threw is closed in silence.
		 * An exit() is no exception: the streams after it still close) */
		UwrapCall(pH,"stream_close",0,0,0);
	}
	if( pH->pObj ){
		PH7_ClassInstanceUnref(pH->pObj);
	}
	UwrapFactoryUnref(pH->pFactory);
	SyMemBackendFree(&pH->pVm->sAllocator,pH);
}
/* Shared open: instantiate the wrapper class and call stream_open() */
static int UwrapOpenSlot(int iSlot,const char *zName,int iMode,ph7_value *pResource,void **ppHandle)
{
	uwrap_slot *pSlot = &g_aUwrap[iSlot];
	int iOpenOptions;
	ph7_vm *pVm = pResource ? pResource->pVm : 0;
	ph7_class *pClass;
	uwrap_handle *pH;
	ph7_value sPath,sMode,sOpts,sOpened,sRet;
	ph7_value *apArg[4];
	int rc;
	if( pVm == 0 || pSlot->pVm == 0 ){
		return -1;
	}
	pClass = PH7_VmExtractClass(pVm,pSlot->zClass,(sxu32)pSlot->nClass,TRUE,0);
	if( pClass == 0 ){
		return -1;
	}
	pH = (uwrap_handle *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(uwrap_handle));
	if( pH == 0 ){
		return -1;
	}
	pH->pVm = pVm;
	pH->iSlot = iSlot;
	pH->nBusy = 0;
	pH->pFactory = 0;
	pH->bEof = 0;
	pH->bWritten = 0;
	pH->bNoSeek = 0;
	pH->iTold = 0;
	pH->nWriteChunk = 8192;
	pH->bInclude = pVm->bUwrapInclude;
	pVm->bUwrapInclude = 0;
	{
		/* php hands stream_open() the opener's own options, less REPORT_ERRORS:
		 * USE_PATH (1) for an fopen()/file_get_contents()/file() asked to search
		 * the include_path, and every include, require, parse_ini_file() and
		 * highlight_file() opens with USE_PATH|STREAM_OPEN_FOR_INCLUDE (128)|
		 * STREAM_OPEN_FOR_ZEND_STREAM (65536). getimagesize() and the zlib
		 * stream add theirs through iUwrapOpenExtra. */
		iOpenOptions = pH->bInclude ? ((pVm->bUwrapResolved ? 0x4000 : 0x1)|0x80|0x10000)
			: (pVm->bUwrapUsePath ? 0x1 : 0);
		iOpenOptions |= (int)pVm->iUwrapOpenExtra;
		pVm->bUwrapUsePath = 0;
		pVm->iUwrapOpenExtra = 0;
	}
	pH->pObj = PH7_NewClassInstance(pVm,pClass);
	if( pH->pObj == 0 ){
		SyMemBackendFree(&pVm->sAllocator,pH);
		return -1;
	}
	{
		/* php's streamWrapper::$context, set on the serving instance BEFORE
		 * stream_open() runs — which is the whole reason a userland wrapper can
		 * be configured per open. It is exactly what the OPENER resolved: the
		 * default context substitutes for a NULL `$context` argument, so an
		 * ordinary fopen() hands a resource over; but an opener with no such
		 * argument at all (md5_file(), include) and one that carried
		 * FILE_NO_DEFAULT_CONTEXT hand over php's NULL. Substituting the default
		 * here would make that flag mean nothing.
		 * The class need not declare the slot; php adds it either way. */
		sxi32 rcCtx = UwrapSetContext(pVm,pH->pObj,pVm->pOpenCtx);
		if( rcCtx != SXRET_OK ){
			pVm->rcUwrapUnwound = rcCtx;
			PH7_ClassInstanceUnref(pH->pObj);
			SyMemBackendFree(&pVm->sAllocator,pH);
			return -1;
		}
	}
	{
		/* the constructor, before anything is asked of the instance */
		sxi32 rcCtor = UwrapConstruct(pVm,pH->pObj);
		if( rcCtor != 0 ){
			pVm->rcUwrapUnwound = rcCtor;
			PH7_ClassInstanceUnref(pH->pObj);
			SyMemBackendFree(&pVm->sAllocator,pH);
			return -1;
		}
	}
	/* php hands stream_open the FULL url, scheme included */
	PH7_MemObjInit(pVm,&sPath);
	PH7_MemObjInit(pVm,&sMode);
	PH7_MemObjInit(pVm,&sOpts);
	PH7_MemObjInit(pVm,&sRet);
	/* $opened_path is BY REFERENCE: the callee's binding needs a real memobj
	 * slot (a stack ph7_value has nIdx == SXU32_HIGH and the engine rejects
	 * it as "could not be passed by reference"). */
	{
		ph7_value *pRefSlot = PH7_ReserveMemObj(pVm);
		if( pRefSlot == 0 ){
			PH7_ClassInstanceUnref(pH->pObj);
			SyMemBackendFree(&pVm->sAllocator,pH);
			return -1;
		}
		PH7_MemObjInit(pVm,&sOpened);
		sOpened.nIdx = pRefSlot->nIdx;
	}
	if( SyStrlen(pSlot->zScheme) == sizeof("file")-1
	 && SyStrnicmp(pSlot->zScheme,"file",sizeof("file")-1) == 0 ){
		/* The one scheme php does NOT hand back whole. Its locate_url_wrapper
		 * strips "file://" for whoever owns the name, built-in or not, so a
		 * wrapper that replaced file:// sees the plain path -- the same bytes a
		 * bare path would have given it. */
		ph7_value_string(&sPath,zName,-1);
	}else{
		/* The url the SCRIPT wrote, its scheme spelled as written (php's lookup
		 * lowercases a scheme only to find the wrapper): the lookup recorded it,
		 * and zName is the tail it handed this open. Rebuilt from the registered
		 * name for an open nested inside another, whose url was not recorded. */
		if( zName == pVm->zOpenUriTail && pVm->zOpenUri != 0 ){
			ph7_value_string(&sPath,pVm->zOpenUri,pVm->nOpenUri);
		}else{
			SyBlob sUrl;
			SyBlobInit(&sUrl,&pVm->sAllocator);
			SyBlobFormat(&sUrl,"%s://%s",pSlot->zScheme,zName);
			ph7_value_string(&sPath,(const char *)SyBlobData(&sUrl),(int)SyBlobLength(&sUrl));
			SyBlobRelease(&sUrl);
		}
	}
	{
		char zSpell[sizeof(pVm->zOpenMode)];
		ph7_value_string(&sMode,zSpell,PH7_StreamOpenModeSpelling(pVm,iMode,zSpell,(int)sizeof(zSpell)));
	}
	ph7_value_int(&sOpts,iOpenOptions);
	apArg[0] = &sPath;
	apArg[1] = &sMode;
	apArg[2] = &sOpts;
	apArg[3] = &sOpened;
	{
		/* php's user_wrapper_opener: a wrapper NOT registered as a url, opened
		 * for an include while allow_url_include is off, puts every url
		 * wrapper its stream_open() reaches under the include's restriction */
		sxu8 bSaveInUserInclude = pVm->bInUserInclude;
		/* ...and stream_open() is PHP code: an open it makes is the script's
		 * own, reporting its own url and reason, not an inner part of this one */
		const char *zSaveUri = pVm->zOpenUri,*zSaveTail = pVm->zOpenUriTail;
		const char *zSaveErr = pVm->zOpenErr,*zSaveCaller = pVm->zOpenCaller;
		int nSaveUri = pVm->nOpenUri,nSaveDepth = pVm->nOpenDepth;
		if( !pSlot->bIsUrl && pH->bInclude && !PH7_VmIniGetBool(pVm,"allow_url_include",0) ){
			pVm->bInUserInclude = 1;
		}
		pVm->nOpenDepth = 0;
		rc = UwrapCall(pH,"stream_open",4,apArg,&sRet);
		pVm->nOpenDepth = nSaveDepth;
		pVm->zOpenUri = zSaveUri;
		pVm->zOpenUriTail = zSaveTail;
		pVm->nOpenUri = nSaveUri;
		pVm->zOpenErr = zSaveErr;
		pVm->zOpenCaller = zSaveCaller;
		pVm->bInUserInclude = bSaveInUserInclude;
	}
	if( rc == 0 && !ph7_value_to_bool(&sRet) ){
		rc = -1;
	}
	if( rc == 0 ){
		/* php takes a STRING the wrapper put in &$opened_path as the name of what
		 * it opened: an include registers the file under it -- __FILE__, the
		 * include_once identity, get_included_files() -- rather than the url. */
		ph7_value *pOut = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,sOpened.nIdx);
		if( pOut && (pOut->iFlags & MEMOBJ_STRING) ){
			SyBlobReset(&pVm->sUwrapOpened);
			SyBlobAppend(&pVm->sUwrapOpened,SyBlobData(&pOut->sBlob),SyBlobLength(&pOut->sBlob));
			pVm->bUwrapOpened = 1;
		}
	}
	PH7_MemObjRelease(&sPath);
	PH7_MemObjRelease(&sMode);
	PH7_MemObjRelease(&sOpts);
	{
		/* ...and give the $opened_path slot back: every open of a userland stream
		 * kept one for the rest of the run. A stream_open() that took it by
		 * reference registered it, and the holder rule decides (a wrapper that
		 * bound something to it keeps it); one that declared no such parameter
		 * never touched it, and the slot goes straight back to the pool. */
		sxu32 nOpenedIdx = sOpened.nIdx;
		PH7_MemObjRelease(&sOpened);
		if( PH7_VmSlotRegistered(pVm,nOpenedIdx) ){
			PH7_VmReleaseUnheldSlot(pVm,nOpenedIdx);
		}else{
			ph7_value *pOpenedSlot = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nOpenedIdx);
			if( pOpenedSlot ){
				PH7_MemObjRelease(pOpenedSlot);
			}
			VmMemPoolFreeSlot(&pVm->aMemObj,nOpenedIdx);
		}
	}
	PH7_MemObjRelease(&sRet);
	if( rc != 0 ){
		/* php's own wording for a wrapper that declined: the call it made, not
		 * an errno the wrapper never set. */
		PH7_StreamSetOpenErrorCall(pVm,pSlot->zClass,"stream_open");
		PH7_ClassInstanceUnref(pH->pObj);
		SyMemBackendFree(&pVm->sAllocator,pH);
		return -1;
	}
	if( iMode & PH7_IO_OPEN_APPEND ){
		/* php revises its idea of where an APPEND stream starts by asking the
		 * wrapper: stream_seek(0, SEEK_CUR), then stream_tell(). */
		(void)UwrapSeek(pH,0,1/*SEEK_CUR*/);
	}
	pH->pFactory = g_aUwrap[iSlot].pFactory;   /* (held until the stream closes) */
	if( pH->pFactory ){
		pH->pFactory->nRef++;
	}
	*ppHandle = (void *)pH;
	return PH7_OK;
}
/*
 * php's user_stream_create_object() runs the class's constructor, with no
 * arguments, on every instance it makes -- once `$context` is set, so the
 * constructor sees it, and whatever its visibility. A constructor that throws (a
 * required parameter is the ArgumentCountError) leaves no instance: the operation
 * it was made for does not happen, and the exception is the only answer. Answers
 * 0, or the unwound status.
 */
static sxi32 UwrapConstruct(ph7_vm *pVm,ph7_class_instance *pObj)
{
	ph7_class_method *pCtor = PH7_ClassExtractMethod(pObj->pClass,"__construct",sizeof("__construct")-1);
	ph7_value sRet;
	sxi32 rc;
	if( pCtor == 0 ){
		return 0;
	}
	PH7_MemObjInit(pVm,&sRet);
	/* php calls it as a KNOWN method of the instance, past any visibility: a
	 * private constructor runs too (bClosureScreened is the engine's consume-once
	 * "this dispatch is already screened"). */
	pVm->bClosureScreened = 1;
	rc = UwrapInvoke(pVm,pObj,pCtor,0,&sRet,0,0,0);
	pVm->bClosureScreened = 0;
	PH7_MemObjRelease(&sRet);
	return PH7_CALLBACK_UNWOUND(rc) ? rc : 0;
}
/*
 * php's `$context` on a fresh wrapper instance: the stream context resource the
 * opener resolved, or null. php writes it as an ordinary property assignment
 * from the calling scope (add_property_resource), so a class that DECLARES the
 * property gets that property's rules -- a type that cannot hold a resource
 * (or null, for an opener with no context) is the TypeError, a readonly one
 * refuses the write from outside -- and the operation is abandoned with it.
 * The class need not declare the slot at all; php adds it either way.
 */
static sxi32 UwrapSetContext(ph7_vm *pVm,ph7_class_instance *pObj,void *pStreamCtx)
{
	SyHashEntry *pEntry = SyHashGet(&pObj->hAttr,(const void *)"context",sizeof("context")-1);
	ph7_value *pCtxSlot;
	if( pEntry != 0 ){
		VmClassAttr *pVmAttr = (VmClassAttr *)pEntry->pUserData;
		ph7_value sVal;
		sxi32 rc;
		PH7_MemObjInit(pVm,&sVal);
		if( pStreamCtx ){
			ph7_value_resource(&sVal,pStreamCtx);
		}
		rc = PH7_VmEnforcePropStore(pVm,pVmAttr->nIdx,&sVal);
		if( rc != SXRET_OK ){
			/* Parked exactly as a throw from one of the wrapper's own methods
			 * is at its boundary: the opener fails without a word of its own. */
			VmBoundaryPark(pVm,rc);
			PH7_MemObjRelease(&sVal);
			return rc;
		}
		pCtxSlot = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pVmAttr->nIdx);
		if( pCtxSlot ){
			PH7_MemObjStore(&sVal,pCtxSlot);
			pVmAttr->iState &= ~VM_CLASS_ATTR_UNINIT;
		}
		PH7_MemObjRelease(&sVal);
		return SXRET_OK;
	}
	pCtxSlot = PH7_VmCreateDynamicAttr(pVm,pObj,"context",sizeof("context")-1,0);
	if( pCtxSlot ){
		if( pStreamCtx ){
			ph7_value_resource(pCtxSlot,pStreamCtx);
		}else{
			ph7_value_null(pCtxSlot);
		}
	}
	return SXRET_OK;
}
/*
 * Instantiate the wrapper class of a userland slot and set php's `$context` on it,
 * the way every dispatch of the protocol does, and run its constructor. Answers 0
 * when the class is gone or its constructor threw (pVm->rcUwrapUnwound then
 * says so).
 */
static ph7_class_instance * UwrapNewInstance(ph7_vm *pVm,uwrap_slot *pSlot,void *pStreamCtx)
{
	ph7_class *pClass = PH7_VmExtractClass(pVm,pSlot->zClass,(sxu32)pSlot->nClass,TRUE,0);
	ph7_class_instance *pObj;
	if( pClass == 0 ){
		return 0;
	}
	pObj = PH7_NewClassInstance(pVm,pClass);
	if( pObj == 0 ){
		return 0;
	}
	{
		sxi32 rcCtx = UwrapSetContext(pVm,pObj,pStreamCtx);
		if( rcCtx != SXRET_OK ){
			pVm->rcUwrapUnwound = rcCtx;
			PH7_ClassInstanceUnref(pObj);
			return 0;
		}
	}
	{
		sxi32 rc = UwrapConstruct(pVm,pObj);
		if( rc != 0 ){
			pVm->rcUwrapUnwound = rc;
			PH7_ClassInstanceUnref(pObj);
			return 0;
		}
	}
	return pObj;
}
/* The slot a path belongs to, or 0 when no userland wrapper owns it. */
static uwrap_slot * UwrapSlotForPath(ph7_vm *pVm,const char *zPath)
{
	const char *zTail = zPath;
	const ph7_io_stream *pDev;
	int i;
	if( zPath == 0 ){
		return 0;
	}
	pDev = PH7_VmGetStreamDevice(pVm,&zTail,(int)SyStrlen(zPath));
	if( pDev == 0 ){
		return 0;
	}
	for( i = 0 ; i < PHL_UWRAP_MAX ; i++ ){
		if( g_aUwrap[i].pVm == pVm && &g_aUwrap[i].sStream == pDev ){
			return &g_aUwrap[i];
		}
	}
	return 0;
}
/*
 * php's php_stream_cast() over a USERLAND stream, which is what a caller that
 * wants a real descriptor for an open stream does -- ext/fileinfo asks for one
 * after it has read the bytes, and the answer is visible either way: a wrapper
 * that declares stream_cast() is CALLED (with STREAM_CAST_AS_STREAM, and
 * whatever it answers is discarded here), and one that does not gets php's
 * `%s::stream_cast is not implemented!` warning. Silent for every other kind of
 * stream, which all have a descriptor of their own.
 */
PH7_PRIVATE void PH7_StreamUserCast(ph7_context *pCtx,const ph7_io_stream *pStream,void *pHandle)
{
	uwrap_handle *pH;
	ph7_class_method *pMeth;
	if( pCtx == 0 || pHandle == 0 || !IoPrivateIsUwrap(pStream) ){
		return;
	}
	pH = (uwrap_handle *)pHandle;
	if( pH->pObj == 0 ){
		return;
	}
	pMeth = UwrapMethod(pH->pObj->pClass,"stream_cast");
	if( pMeth == 0 ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"%z::stream_cast is not implemented!",&pH->pObj->pClass->sDisp);
		return;
	}
	{
		ph7_value sAs,sRet;
		ph7_value *apArg[1];
		PH7_MemObjInit(pH->pVm,&sAs);
		PH7_MemObjInit(pH->pVm,&sRet);
		ph7_value_int(&sAs,PH7_STREAM_CAST_AS_STREAM);
		apArg[0] = &sAs;
		UwrapInvoke(pH->pVm,pH->pObj,pMeth,"stream_cast",&sRet,1,apArg,pH->bInclude);
		PH7_MemObjRelease(&sAs);
		PH7_MemObjRelease(&sRet);
	}
}
/*
 * php's WRITE door for a userland wrapper: unlink(), rename(), mkdir(), rmdir() and
 * stream_metadata() -- what touch(), chmod(), chown() and chgrp() all become.
 *
 * PHL sent every one of them to the OS instead, so `unlink('vfs://root/t.txt')`
 * reported `No such file or directory` about a path the OS had never heard of and
 * the wrapper was never told. php dispatches the method with the FULL url first and
 * the operation's own extra arguments after it, and answers the bool the wrapper
 * gives back.
 *
 * Same three answers as the stat door -- NOWRAP when nothing owns the path, OK with
 * *pbAnswer set, FAIL after php's `%s::%s is not implemented!` -- plus the raw
 * unwound status when the wrapper threw.
 */
PH7_PRIVATE int PH7_StreamUserPathOp(ph7_context *pCtx,const char *zPath,const char *zMethod,
	void *pStreamCtx,ph7_value **apExtra,int nExtra,int *pbAnswer)
{
	ph7_vm *pVm;
	uwrap_slot *pSlot;
	ph7_class_instance *pObj;
	ph7_class_method *pMeth;
	ph7_value sUrl,sRet;
	ph7_value *apArg[4];
	int i,rc,iRet;
	if( pCtx == 0 || zPath == 0 || nExtra > 3 ){
		return PHL_URLSTAT_NOWRAP;
	}
	pVm = pCtx->pVm;
	pSlot = UwrapSlotForPath(pVm,zPath);
	if( pSlot == 0 ){
		return PHL_URLSTAT_NOWRAP;
	}
	pObj = UwrapNewInstance(pVm,pSlot,pStreamCtx);
	if( pObj == 0 ){
		return PHL_URLSTAT_FAIL;
	}
	pMeth = UwrapMethod(pObj->pClass,zMethod);
	if( pMeth == 0 ){
		PH7_ClassInstanceUnref(pObj);
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"%s::%s is not implemented!",pSlot->zClass,zMethod);
		return PHL_URLSTAT_FAIL;
	}
	PH7_MemObjInit(pVm,&sUrl);
	PH7_MemObjInit(pVm,&sRet);
	ph7_value_string(&sUrl,zPath,-1);
	apArg[0] = &sUrl;
	for( i = 0 ; i < nExtra ; ++i ){
		apArg[i+1] = apExtra[i];
	}
	rc = UwrapInvoke(pVm,pObj,pMeth,zMethod,&sRet,nExtra+1,apArg,0);
	if( PH7_CALLBACK_UNWOUND(rc) ){
		iRet = rc;
	}else if( rc == SXRET_OK ){
		/* php takes a BOOL answer and nothing else: 1, "yes" or an object is a
		 * failure, silently (its own TODO asks whether that should warn). */
		*pbAnswer = (sRet.iFlags & MEMOBJ_BOOL) != 0 && sRet.x.iVal != 0;
		iRet = PHL_URLSTAT_OK;
	}else{
		iRet = PHL_URLSTAT_FAIL;
	}
	PH7_MemObjRelease(&sUrl);
	PH7_MemObjRelease(&sRet);
	PH7_ClassInstanceUnref(pObj);
	return iRet;
}
/*
 * php's statbuf_from_array(): the thirteen NAMED fields of the array a wrapper's
 * url_stat() or stream_stat() answered (the numeric half a wrapper usually merges
 * in is IGNORED, and a field it omits reads 0).
 */
static void UwrapStatRecord(ph7_value *pArr,ph7_int64 *aVal)
{
	static const char * const azField[] = {
		"dev","ino","mode","nlink","uid","gid","rdev","size",
		"atime","mtime","ctime","blksize","blocks"
	};
	int i;
	for( i = 0 ; i < (int)SX_ARRAYSIZE(azField) ; ++i ){
		ph7_value *pField = ph7_array_fetch(pArr,azField[i],-1);
		aVal[i] = pField ? ph7_value_to_int64(pField) : 0;
	}
#ifdef __WINNT__
	/* php's Windows stat record has neither field, so it never reads the
	 * wrapper's two and reports -1 for both, as on every other stream. */
	aVal[11] = -1;
	aVal[12] = -1;
#endif
}
/*
 * php's stat op for an open userland stream: streamWrapper::stream_stat(), read
 * the way url_stat() is. Answers 0 with aVal filled, -1 when the wrapper threw or
 * answered anything but an array (silently), or has no such method (php's
 * `is not implemented!` warning), and -2 when the handle is not a userland one.
 * Only plain integers come back, for the same reason as url_stat().
 */
static int UwrapStreamStat(const ph7_io_stream *pStream,void *pHandle,ph7_int64 *aVal)
{
	uwrap_handle *pH = (uwrap_handle *)pHandle;
	ph7_value sRet;
	int rc;
	if( pH == 0 || !IoPrivateIsUwrap(pStream) ){
		return -2;
	}
	if( pH->pObj == 0 ){
		return -1;
	}
	if( UwrapMethod(pH->pObj->pClass,"stream_stat") == 0 ){
		UwrapWarn(pH,"%z::stream_stat is not implemented!",&pH->pObj->pClass->sDisp);
		return -1;
	}
	PH7_MemObjInit(pH->pVm,&sRet);
	rc = UwrapCall(pH,"stream_stat",0,0,&sRet);
	if( rc == 0 && ph7_value_is_array(&sRet) ){
		UwrapStatRecord(&sRet,aVal);
	}else{
		rc = -1;
	}
	PH7_MemObjRelease(&sRet);
	return rc;
}
/*
 * php's streamWrapper::url_stat(): the STAT door of a userland wrapper.
 *
 * PHL's stat family went straight to the OS VFS for every path, so a path a script's
 * own wrapper owns -- `vfs://root/t.txt`, the shape every test suite that fakes a
 * filesystem writes -- answered "does not exist" even though fopen() on the same name
 * worked. php asks the wrapper instead: `url_stat($url, $flags)`, with the FULL url
 * and php's own flag bits, and reads php's thirteen NAMED fields off the array it
 * gets back (the numeric half a wrapper usually merges in is IGNORED, and a field it
 * omits reads 0).
 *
 * Nothing but plain integers crosses the call: the wrapper is PHP code, and every
 * ph7_value the caller holds is invalidated by running some (see the
 * `pointers-die-across-a-user-callback` rule), so the answer leaves here as aVal[13]
 * and the caller builds its array afterwards.
 *
 * Answers PHL_URLSTAT_NOWRAP when no userland wrapper owns the path -- the caller
 * asks the VFS exactly as before -- PHL_URLSTAT_OK when the wrapper filled aVal, and
 * PHL_URLSTAT_FAIL when it declined. A wrapper with no url_stat at all is php's own
 * `%s::url_stat is not implemented!` warning, raised whatever the QUIET flag says,
 * and then a failure; one that THREW hands the raw unwound status back.
 */
static int StreamUserUrlStatEx(ph7_context *pCtx,const char *zPath,int iFlags,
	ph7_int64 *aVal,int bInclude);
PH7_PRIVATE int PH7_StreamUserUrlStat(ph7_context *pCtx,const char *zPath,int iFlags,
	ph7_int64 *aVal)
{
	return StreamUserUrlStatEx(pCtx,zPath,iFlags,aVal,0);
}
/* The same, asked by an include resolving its name along the include_path: an
 * include is no function, so the wrapper's url_stat() runs at the include line. */
PH7_PRIVATE int PH7_StreamUserUrlStatForInclude(ph7_context *pCtx,const char *zPath,int iFlags,
	ph7_int64 *aVal)
{
	return StreamUserUrlStatEx(pCtx,zPath,iFlags,aVal,1);
}
static int StreamUserUrlStatEx(ph7_context *pCtx,const char *zPath,int iFlags,
	ph7_int64 *aVal,int bInclude)
{
	ph7_vm *pVm;
	uwrap_slot *pSlot;
	ph7_class_instance *pObj;
	ph7_class_method *pMeth;
	ph7_value sUrl,sFlags,sRet;
	ph7_value *apArg[2];
	int rc,iRet;
	if( pCtx == 0 || zPath == 0 ){
		return PHL_URLSTAT_NOWRAP;
	}
	pVm = pCtx->pVm;
	pSlot = UwrapSlotForPath(pVm,zPath);
	if( pSlot == 0 ){
		return PHL_URLSTAT_NOWRAP;
	}
	/* A stat has no opener behind it, so `$context` is php's NULL. */
	pObj = UwrapNewInstance(pVm,pSlot,0);
	if( pObj == 0 ){
		return PHL_URLSTAT_FAIL;
	}
	pMeth = UwrapMethod(pObj->pClass,"url_stat");
	if( pMeth == 0 ){
		/* php's own sentence, and it is raised even for a QUIET ask -- it reports the
		 * wrapper's own incompleteness, not the path's absence. */
		PH7_ClassInstanceUnref(pObj);
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"%s::url_stat is not implemented!",pSlot->zClass);
		return PHL_URLSTAT_FAIL;
	}
	PH7_MemObjInit(pVm,&sUrl);
	PH7_MemObjInit(pVm,&sFlags);
	PH7_MemObjInit(pVm,&sRet);
	ph7_value_string(&sUrl,zPath,-1);
	ph7_value_int(&sFlags,iFlags);
	apArg[0] = &sUrl;
	apArg[1] = &sFlags;
	rc = UwrapInvoke(pVm,pObj,pMeth,"url_stat",&sRet,2,apArg,bInclude);
	iRet = PHL_URLSTAT_FAIL;
	if( PH7_CALLBACK_UNWOUND(rc) ){
		/* The wrapper THREW. That is not a "the path is missing" answer: php lets
		 * the exception out of the stat, so the raw status travels back and a
		 * caller that would otherwise raise one of its OWN (SplFileInfo's
		 * RuntimeException) propagates this one instead. PH7_EXCEPTION and
		 * PH7_ABORT are both distinct from the three answers above, so they need
		 * no channel of their own. */
		iRet = rc;
	}else if( rc == SXRET_OK && ph7_value_is_array(&sRet) ){
		UwrapStatRecord(&sRet,aVal);
		iRet = PHL_URLSTAT_OK;
	}
	PH7_MemObjRelease(&sUrl);
	PH7_MemObjRelease(&sFlags);
	PH7_MemObjRelease(&sRet);
	PH7_ClassInstanceUnref(pObj);
	return iRet;
}
/* One xOpen thunk per slot (the device callbacks get no device pointer) */
#define PHL_UWRAP_THUNK(N) \
	static int UwrapOpen##N(const char *zName,int iMode,ph7_value *pResource,void **ppHandle) \
	{ return UwrapOpenSlot(N,zName,iMode,pResource,ppHandle); }
PHL_UWRAP_EACH(PHL_UWRAP_THUNK)
/* Slot index -> its own opener */
#define PHL_UWRAP_OPEN_NAME(N) UwrapOpen##N,
static int (* const g_aUwrapOpen[PHL_UWRAP_MAX])(const char *,int,ph7_value *,void **) = {
	PHL_UWRAP_EACH(PHL_UWRAP_OPEN_NAME)
};
/*
 * php's DIRECTORY door for a userland wrapper: dir_opendir(), dir_readdir(),
 * dir_rewinddir() and dir_closedir().
 *
 * The slots carried no directory ops at all, so `opendir('vfs://root')` failed with
 * `Failed to open directory: not implemented` and every reader built on it --
 * scandir(), dir(), DirectoryIterator, FilesystemIterator -- failed with it. php
 * hands the opener the FULL url and its `$options` (0 for every caller that reaches
 * here), then reads NAMES one at a time until the wrapper answers false. The list is
 * used exactly as given: php synthesizes no `.` or `..` for a userland wrapper.
 */
static int UwrapOpenDirSlot(int iSlot,const char *zName,ph7_value *pResource,void **ppHandle)
{
	uwrap_slot *pSlot = &g_aUwrap[iSlot];
	ph7_vm *pVm = pResource ? pResource->pVm : 0;
	uwrap_handle *pH;
	ph7_class_method *pMeth;
	ph7_value sPath,sOpts,sRet;
	ph7_value *apArg[2];
	int rc;
	if( pVm == 0 || pSlot->pVm == 0 ){
		return -1;
	}
	pH = (uwrap_handle *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(uwrap_handle));
	if( pH == 0 ){
		return -1;
	}
	pH->pVm = pVm;
	pH->iSlot = iSlot;
	pH->nBusy = 0;
	pH->pFactory = 0;
	pH->bEof = 0;
	pH->bWritten = 0;
	pH->bNoSeek = 0;
	pH->iTold = 0;
	pH->nWriteChunk = 8192;
	pH->bInclude = 0;
	pH->pObj = UwrapNewInstance(pVm,pSlot,pVm->pOpenCtx);
	if( pH->pObj == 0 ){
		SyMemBackendFree(&pVm->sAllocator,pH);
		return -1;
	}
	pMeth = UwrapMethod(pH->pObj->pClass,"dir_opendir");
	if( pMeth == 0 ){
		PH7_ClassInstanceUnref(pH->pObj);
		SyMemBackendFree(&pVm->sAllocator,pH);
		return -1;
	}
	/* php hands the opener the FULL url, scheme included -- with the one exception
	 * every other dispatch makes for a wrapper that replaced file://. */
	PH7_MemObjInit(pVm,&sPath);
	PH7_MemObjInit(pVm,&sOpts);
	PH7_MemObjInit(pVm,&sRet);
	if( SyStrlen(pSlot->zScheme) == sizeof("file")-1
	 && SyStrnicmp(pSlot->zScheme,"file",sizeof("file")-1) == 0 ){
		ph7_value_string(&sPath,zName,-1);
	}else{
		/* The url the SCRIPT wrote, its scheme spelled as written (php's lookup
		 * lowercases a scheme only to find the wrapper): the lookup recorded it,
		 * and zName is the tail it handed this open. Rebuilt from the registered
		 * name for an open nested inside another, whose url was not recorded. */
		if( zName == pVm->zOpenUriTail && pVm->zOpenUri != 0 ){
			ph7_value_string(&sPath,pVm->zOpenUri,pVm->nOpenUri);
		}else{
			SyBlob sUrl;
			SyBlobInit(&sUrl,&pVm->sAllocator);
			SyBlobFormat(&sUrl,"%s://%s",pSlot->zScheme,zName);
			ph7_value_string(&sPath,(const char *)SyBlobData(&sUrl),(int)SyBlobLength(&sUrl));
			SyBlobRelease(&sUrl);
		}
	}
	ph7_value_int(&sOpts,0);
	apArg[0] = &sPath;
	apArg[1] = &sOpts;
	rc = UwrapCall(pH,"dir_opendir",2,apArg,&sRet);
	if( rc == 0 && !ph7_value_to_bool(&sRet) ){
		rc = -1;
	}
	PH7_MemObjRelease(&sPath);
	PH7_MemObjRelease(&sOpts);
	PH7_MemObjRelease(&sRet);
	if( rc != 0 ){
		PH7_ClassInstanceUnref(pH->pObj);
		SyMemBackendFree(&pVm->sAllocator,pH);
		return -1;
	}
	pH->pFactory = g_aUwrap[iSlot].pFactory;   /* (held until the stream closes) */
	if( pH->pFactory ){
		pH->pFactory->nRef++;
	}
	*ppHandle = (void *)pH;
	return PH7_OK;
}
/* One xOpenDir thunk per slot, for the same reason xOpen needs one. */
#define PHL_UWRAP_DIR_THUNK(N) \
	static int UwrapOpenDir##N(const char *zName,ph7_value *pResource,void **ppHandle) \
	{ return UwrapOpenDirSlot(N,zName,pResource,ppHandle); }
PHL_UWRAP_EACH(PHL_UWRAP_DIR_THUNK)
#define PHL_UWRAP_OPENDIR_NAME(N) UwrapOpenDir##N,
static int (* const g_aUwrapOpenDir[PHL_UWRAP_MAX])(const char *,ph7_value *,void **) = {
	PHL_UWRAP_EACH(PHL_UWRAP_OPENDIR_NAME)
};
/*
 * One entry. The VFS contract reports a name by WRITING the call context's result,
 * and answers anything but PH7_OK to end the walk -- which is what the wrapper's own
 * `false` means.
 */
static int UwrapReadDir(void *pHandle,ph7_context *pCtx)
{
	uwrap_handle *pH = (uwrap_handle *)pHandle;
	ph7_value sRet;
	const char *zName;
	int nName = 0;
	if( pH == 0 ){
		return -1;
	}
	if( pH->pObj && UwrapMethod(pH->pObj->pClass,"dir_readdir") == 0 ){
		UwrapWarn(pH,"%z::dir_readdir is not implemented!",&pH->pObj->pClass->sDisp);
		return -1;
	}
	PH7_MemObjInit(pH->pVm,&sRet);
	if( UwrapCall(pH,"dir_readdir",0,0,&sRet) != 0 ){
		PH7_MemObjRelease(&sRet);
		return -1;
	}
	if( sRet.iFlags & MEMOBJ_BOOL ){
		/* php's end of the walk is ANY bool -- true as well as false */
		PH7_MemObjRelease(&sRet);
		return -1;
	}
	/* Anything else is a name, cast as php casts it: an empty string is an
	 * entry, an array is "Array" with its warning, and an object that cannot
	 * be a string is the Error that ends the walk. */
	if( PH7_ValueToStringUV(pCtx,&sRet,&zName,&nName) != PH7_OK ){
		PH7_MemObjRelease(&sRet);
		return -1;
	}
	ph7_result_string(pCtx,zName,nName);
	PH7_MemObjRelease(&sRet);
	return PH7_OK;
}
static void UwrapRewindDir(void *pHandle)
{
	uwrap_handle *pH = (uwrap_handle *)pHandle;
	if( pH ){
		UwrapCall(pH,"dir_rewinddir",0,0,0);
	}
}
static void UwrapCloseDir(void *pHandle)
{
	uwrap_handle *pH = (uwrap_handle *)pHandle;
	if( pH == 0 ){
		return;
	}
	UwrapCall(pH,"dir_closedir",0,0,0);
	if( pH->pObj ){
		PH7_ClassInstanceUnref(pH->pObj);
	}
	UwrapFactoryUnref(pH->pFactory);
	SyMemBackendFree(&pH->pVm->sAllocator,pH);
}
/*
 * Why did a userland wrapper's directory open fail? php names the METHOD, and says
 * whether the wrapper has one at all -- `"C::dir_opendir" call failed` against
 * `"C::dir_opendir" is not implemented`. Answers 0 when pStream is not one of ours,
 * and the caller then keeps the C library's own errno text.
 */
PH7_PRIVATE int PH7_StreamUserDirReason(ph7_vm *pVm,const ph7_io_stream *pStream,
	char *zBuf,int nBuf)
{
	int i;
	for( i = 0 ; i < PHL_UWRAP_MAX ; i++ ){
		ph7_class *pClass;
		int bHas;
		if( g_aUwrap[i].pVm != pVm || &g_aUwrap[i].sStream != pStream ){
			continue;
		}
		pClass = PH7_VmExtractClass(pVm,g_aUwrap[i].zClass,
			(sxu32)g_aUwrap[i].nClass,TRUE,0);
		bHas = pClass != 0
			&& UwrapMethod(pClass,"dir_opendir") != 0;
		SyBufferFormat(zBuf,(sxu32)nBuf,"\"%s::dir_opendir\" %s",g_aUwrap[i].zClass,
			bHas ? "call failed" : "is not implemented");
		return 1;
	}
	return 0;
}
static int UwrapDeviceInstalled(ph7_vm *pVm,const ph7_io_stream *pStream)
{
	ph7_io_stream **apDev = (ph7_io_stream **)SySetBasePtr(&pVm->aIOstream);
	sxu32 n;
	for( n = 0 ; n < SySetUsed(&pVm->aIOstream) ; n++ ){
		if( apDev[n] == pStream ){
			return 1;
		}
	}
	return 0;
}
/* Put a device back in service. */
static void UwrapUnsuppressDevice(ph7_vm *pVm,const ph7_io_stream *pStream)
{
	const ph7_io_stream **apOff = (const ph7_io_stream **)SySetBasePtr(&pVm->aSuppressedIo);
	sxu32 n,nKeep = 0;
	for( n = 0 ; n < SySetUsed(&pVm->aSuppressedIo) ; n++ ){
		if( apOff[n] == pStream ){
			continue;
		}
		apOff[nKeep++] = apOff[n];
	}
	SySetTruncate(&pVm->aSuppressedIo,nKeep);
}
/*
 * bool stream_wrapper_register(string $protocol, string $class, int $flags = 0)
 * bool stream_wrapper_unregister(string $protocol)
 */
PH7_PRIVATE int PH7_builtin_stream_wrapper_register(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zScheme,*zClass;
	int nScheme,nClass,i,iFree = -1;
	sxu32 nFactoryId;
	ph7_class *pClass;
	if( nArg < 2 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zScheme = ph7_value_to_string(apArg[0],&nScheme);
	/* php's `C` parameter: a name that does not resolve (autoload included) to a
	 * class, interface, trait or enum is its TypeError, before anything else. */
	pClass = PH7_VmExtractClassFromValue(pCtx->pVm,apArg[1]);
	if( pClass == 0 ){
		zClass = ph7_value_to_string(apArg[1],&nClass);
		return PH7_VmThrowException(pCtx,"TypeError",
			"%s(): Argument #2 ($class) must be a valid class name, %.*s given",
			ph7_function_name(pCtx),nClass,zClass);
	}
	zClass  = ph7_value_to_string(apArg[1],&nClass);
	/* php registers the wrapper as a resource ("stream factory") before it
	 * checks the protocol, so every call takes a resource number -- one that
	 * fails as a duplicate or a bad scheme included -- and the streams opened
	 * after it are numbered one further on. */
	nFactoryId = pCtx->pVm->nResourceIdNext;
	PH7_VmResourceSkip(pCtx->pVm);
	for( i = 0 ; i < nScheme ; i++ ){
		/* php_stream_wrapper_scheme_validate(): letters, digits, `+`, `-`, `.` --
		 * and nothing else, though an EMPTY name passes and registers. */
		int c = (unsigned char)zScheme[i];
		if( !((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
		 || c == '+' || c == '-' || c == '.') ){
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
				"Invalid protocol scheme specified. Unable to register wrapper class %z to %.*s://",
				&pClass->sDisp,nScheme,zScheme);
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
	}
	if( nScheme < 0 || nScheme >= (int)sizeof(g_aUwrap[0].zScheme)
	 || nClass < 1 || nClass >= (int)sizeof(g_aUwrap[0].zClass) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php: registering an already-taken protocol warns and returns false.
	 * (Scan the device list directly — PH7_VmGetStreamDevice falls back to
	 * the DEFAULT device for a scheme-less name, so it can't answer this.) */
	{
		ph7_io_stream **apDev = (ph7_io_stream **)SySetBasePtr(&pCtx->pVm->aIOstream);
		sxu32 n;
		for( n = 0 ; n < SySetUsed(&pCtx->pVm->aIOstream) ; n++ ){
			if( PH7_VmStreamDeviceSuppressed(pCtx->pVm,apDev[n]) ){
				continue; /* unregistered: the name is free again, which is the
				           * whole point of "replace file:// with my own" */
			}
			/* php's registry is keyed by the name AS WRITTEN: `WW` is a protocol of
			 * its own beside `ww`, reached only by a url that spells it so. */
			if( (int)SyStrlen(apDev[n]->zName) == nScheme
			 && SyMemcmp(apDev[n]->zName,zScheme,(sxu32)nScheme) == 0 ){
				ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
					"Protocol %.*s:// is already defined.",nScheme,zScheme);
				ph7_result_bool(pCtx,0);
				return PH7_OK;
			}
		}
	}
	for( i = 0 ; i < PHL_UWRAP_MAX ; i++ ){
		if( g_aUwrap[i].pVm == 0 ){
			iFree = i;
			break;
		}
	}
	if( iFree < 0 ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"Too many registered stream wrappers (PHL limit: %d)",PHL_UWRAP_MAX);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	{
		uwrap_slot *pSlot = &g_aUwrap[iFree];
		SyMemcpy(zScheme,pSlot->zScheme,(sxu32)nScheme);
		pSlot->zScheme[nScheme] = 0;
		SyMemcpy(zClass,pSlot->zClass,(sxu32)nClass);
		pSlot->zClass[nClass] = 0;
		pSlot->nClass = nClass;
		pSlot->pVm = pCtx->pVm;
		/* $flags: php defines exactly one bit for it, STREAM_IS_URL, and it is the
		 * whole reason the argument exists — a wrapper that says it speaks to the
		 * NETWORK is the one allow_url_fopen and allow_url_include turn off. It was
		 * declared in the signature and read by nothing, so a wrapper registered as
		 * a URL was opened and INCLUDED like a local file whatever the
		 * configuration said. */
		pSlot->bIsUrl = (nArg > 2 && (ph7_value_to_int64(apArg[2]) & PH7_STREAM_IS_URL) != 0);
		SyZero(&pSlot->sStream,sizeof(ph7_io_stream));
		pSlot->sStream.zName = pSlot->zScheme;
		pSlot->sStream.iVersion = PH7_IO_STREAM_VERSION;
		pSlot->sStream.xOpen = g_aUwrapOpen[iFree];
		pSlot->sStream.xOpenDir = g_aUwrapOpenDir[iFree];
		pSlot->sStream.xCloseDir = UwrapCloseDir;
		pSlot->sStream.xReadDir = UwrapReadDir;
		pSlot->sStream.xRewindDir = UwrapRewindDir;
		pSlot->sStream.xClose = UwrapClose;
		pSlot->sStream.xRead = UwrapRead;
		pSlot->sStream.xWrite = UwrapWrite;
		pSlot->sStream.xSync = UwrapSync;
		pSlot->sStream.xSeek = UwrapSeek;
		pSlot->sStream.xTell = UwrapTell;
		pSlot->sStream.xLock = UwrapLock;
		pSlot->sStream.xTrunc = UwrapTrunc;
		/* A slot is REUSED once its wrapper has been unregistered, and both the
		 * suppression set and the VM's device list still name it -- so lift the
		 * suppression and install the device only if it is not already there,
		 * or the freshly registered protocol would be born switched off (and
		 * listed twice). */
		UwrapUnsuppressDevice(pCtx->pVm,&pSlot->sStream);
		if( !UwrapDeviceInstalled(pCtx->pVm,&pSlot->sStream) ){
			if( nScheme == 0 ){
				/* php registers an EMPTY protocol (and lists and unregisters it),
				 * though no url can reach it: a scheme needs two characters to be
				 * recognised. The public install refuses a nameless device, so this
				 * one goes into the list directly. */
				const ph7_io_stream *pDev = &pSlot->sStream;
				SySetPut(&pCtx->pVm->aIOstream,(const void *)&pDev);
			}else{
				ph7_vm_config(pCtx->pVm,PH7_VM_CONFIG_IO_STREAM,&pSlot->sStream);
			}
		}
	}
	{
		/* the registered wrapper IS that resource, and php keeps it to the end
		 * of the request (an unregister does not free it): get_resources()
		 * lists it as a "stream factory" */
		uwrap_factory *pFactory = (uwrap_factory *)SyMemBackendAlloc(&pCtx->pVm->sAllocator,sizeof(uwrap_factory));
		if( pFactory ){
			SyZero(pFactory,sizeof(uwrap_factory));
			pFactory->base.iMagic = STREAM_FACTORY_MAGIC;
			pFactory->pVm = pCtx->pVm;
			pFactory->nRef = 1;
			PH7_VmResourceBindId(pCtx->pVm,pFactory,nFactoryId);
		}
		g_aUwrap[iFree].pFactory = pFactory;
	}
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/*
 * Suppress a live device and, when it is a userland slot, retire the slot with
 * it. Answers 0 when nothing by that name was in service.
 *
 * The match is EXACT and case-SENSITIVE, which php's is too: opening a stream
 * folds the scheme ("FILE://x" reads a file), but unregister() and restore()
 * delete from the wrapper hash by the bytes the script wrote, so
 * stream_wrapper_unregister('FILE') fails where 'file' succeeds.
 */
static int UwrapSuppressDevice(ph7_vm *pVm,const char *zScheme,int nScheme)
{
	ph7_io_stream **apDev = (ph7_io_stream **)SySetBasePtr(&pVm->aIOstream);
	ph7_io_stream *pHit = 0;
	sxu32 n;
	int i;
	for( n = 0 ; n < SySetUsed(&pVm->aIOstream) ; n++ ){
		if( (int)SyStrlen(apDev[n]->zName) == nScheme
		 && SyMemcmp(apDev[n]->zName,zScheme,(sxu32)nScheme) == 0
		 && !PH7_VmStreamDeviceSuppressed(pVm,apDev[n]) ){
			pHit = apDev[n]; /* the LIVE one is the last match */
		}
	}
	if( pHit == 0 ){
		return 0;
	}
	if( SySetPut(&pVm->aSuppressedIo,(const void *)&pHit) != SXRET_OK ){
		return 0;
	}
	for( i = 0 ; i < PHL_UWRAP_MAX ; i++ ){
		if( g_aUwrap[i].pVm == pVm && &g_aUwrap[i].sStream == pHit ){
			UwrapFactoryUnref(g_aUwrap[i].pFactory);   /* the registration's count */
			g_aUwrap[i].pFactory = 0;
			g_aUwrap[i].pVm = 0;
			break;
		}
	}
	return 1;
}
/*
 * bool stream_wrapper_unregister(string $protocol)
 *  Take a protocol out of service. It used to handle USERLAND slots only and
 *  answer FALSE for file/php/data/tcp, so the documented "replace file:// with
 *  my own wrapper" idiom failed loudly at the first step. A built-in is now
 *  suppressed per VM: PH7_VmGetStreamDevice() steps over it (including on the
 *  no-scheme default path, which is the same slot), stream_get_wrappers() stops
 *  naming it, and the name becomes free to register again.
 */
PH7_PRIVATE int PH7_builtin_stream_wrapper_unregister(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zScheme;
	int nScheme;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zScheme = ph7_value_to_string(apArg[0],&nScheme);
	/* (an empty protocol is one php registers, so it can be unregistered too) */
	if( nScheme >= 0 && UwrapSuppressDevice(pCtx->pVm,zScheme,nScheme) ){
		ph7_result_bool(pCtx,1);
		return PH7_OK;
	}
	ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
		"Unable to unregister protocol %.*s://",nScheme,zScheme);
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}
/*
 * bool stream_wrapper_restore(string $protocol)
 *  Put a BUILT-IN protocol back, whether it was unregistered or replaced. The
 *  other half of the override pair, and useless without it -- which is why the
 *  two ship together.
 *
 *  php's three answers: a protocol that was never built in is a warning and
 *  FALSE; one that is built in and was never touched is an E_NOTICE and TRUE
 *  (it is already what it should be); anything else is restored and TRUE.
 */
PH7_PRIVATE int PH7_builtin_stream_wrapper_restore(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	const ph7_io_stream **apOff;
	ph7_io_stream **apDev;
	const char *zScheme;
	int nScheme,bBuiltin = 0,bChanged = 0,i;
	sxu32 n,nKeep;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zScheme = ph7_value_to_string(apArg[0],&nScheme);
	apDev = (ph7_io_stream **)SySetBasePtr(&pVm->aIOstream);
	for( n = 0 ; n < SySetUsed(&pVm->aIOstream) ; n++ ){
		ph7_io_stream *pDev = apDev[n];
		if( (int)SyStrlen(pDev->zName) != nScheme
		 || SyMemcmp(pDev->zName,zScheme,(sxu32)nScheme) != 0 ){
			continue;
		}
		if( UwrapIsSlotDevice(pDev) ){
			/* A userland wrapper standing in its place -- or one already
			 * withdrawn, which is still not a built-in. */
			if( !PH7_VmStreamDeviceSuppressed(pVm,pDev) ){
				bChanged = 1;
			}
			continue;
		}
		bBuiltin = 1;
		if( PH7_VmStreamDeviceSuppressed(pVm,pDev) ){
			bChanged = 1;
		}
	}
	if( !bBuiltin ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"%.*s:// never existed, nothing to restore",nScheme,zScheme);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( !bChanged ){
		/* php answers TRUE here and says so at NOTICE level: the protocol is
		 * already the one it would restore. */
		ph7_context_throw_error_format(pCtx,PH7_CTX_NOTICE,
			"%.*s:// was never changed, nothing to restore",nScheme,zScheme);
		ph7_result_bool(pCtx,1);
		return PH7_OK;
	}
	/* Lift the suppression off the BUILT-IN first, by compacting the set... */
	apOff = (const ph7_io_stream **)SySetBasePtr(&pVm->aSuppressedIo);
	nKeep = 0;
	for( n = 0 ; n < SySetUsed(&pVm->aSuppressedIo) ; n++ ){
		const ph7_io_stream *pDev = apOff[n];
		if( (int)SyStrlen(pDev->zName) == nScheme
		 && SyMemcmp(pDev->zName,zScheme,(sxu32)nScheme) == 0
		 && !UwrapIsSlotDevice(pDev) ){
			continue; /* the built-in comes back */
		}
		apOff[nKeep++] = pDev;
	}
	SySetTruncate(&pVm->aSuppressedIo,nKeep);
	/* ...then retire every userland wrapper standing in for the name. */
	for( i = 0 ; i < PHL_UWRAP_MAX ; i++ ){
		if( g_aUwrap[i].pVm == pVm
		 && (int)SyStrlen(g_aUwrap[i].zScheme) == nScheme
		 && SyMemcmp(g_aUwrap[i].zScheme,zScheme,(sxu32)nScheme) == 0 ){
			const ph7_io_stream *pDead = &g_aUwrap[i].sStream;
			g_aUwrap[i].pVm = 0;
			if( !PH7_VmStreamDeviceSuppressed(pVm,pDead) ){
				SySetPut(&pVm->aSuppressedIo,(const void *)&pDead);
			}
		}
	}
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
#ifdef PH7_ENABLE_NET
/*
 * php's socket address: `[transport://]host:port`. What a re-derivation gets
 * wrong here is that BOTH halves have a diagnostic of their own, and neither is
 * the other: a transport this build does not carry is not a malformed address,
 * and an address with no port is not an unknown transport.
 */
#define SOCK_ADDR_OK        0
#define SOCK_ADDR_TRANSPORT 1 /* named a transport this build has not got */
#define SOCK_ADDR_PARSE     2 /* no port separator at all */
#define SOCK_ADDR_IPV6      3 /* opened `[` and did not close it with `]:` */
#define SOCK_ADDR_PORT      4 /* a port outside 0..65535 (php 8.5.13) */
/*
 * php's port half is `atoi()` of whatever follows the FIRST colon, and the
 * colon is looked for in every position but the LAST — which is the whole
 * difference between `127.0.0.1:` (php's "Failed to parse address") and
 * `127.0.0.1:abc` (a port of 0, i.e. one the OS picks). A re-derivation that
 * reads digits strictly refuses three addresses php accepts, and one that takes
 * the last colon reads `a:b:c` differently than php does.
 */
static int SockParsePort(const char *z,int n)
{
	int i = 0,iSign = 1,iVal = 0;
	while( i < n && (z[i] == ' ' || z[i] == '\t' || z[i] == '\n' || z[i] == '\r'
	              || z[i] == '\v' || z[i] == '\f') ){
		i++;
	}
	if( i < n && (z[i] == '+' || z[i] == '-') ){
		iSign = z[i] == '-' ? -1 : 1;
		i++;
	}
	for( ; i < n && z[i] >= '0' && z[i] <= '9' ; i++ ){
		if( iVal < 1000000000 ){
			iVal = iVal * 10 + (z[i] - '0');
		}
	}
	return iSign * iVal;
}
/*
 * php 8.5.13's parse_port() (GH-24616): the same number read with strtol()
 * instead of atoi(), and refused unless it fits in 16 bits -- so 65536 and -1
 * are now errors, where they used to wrap. No digits is still a port of 0.
 * Answers the port, or -1 when it is out of range.
 */
static int SockParsePortChecked(const char *z,int n)
{
	int i = 0,bNeg = 0;
	ph7_int64 iVal = 0;
	while( i < n && (z[i] == ' ' || z[i] == '\t' || z[i] == '\n' || z[i] == '\r'
	              || z[i] == '\v' || z[i] == '\f') ){
		i++;
	}
	if( i < n && (z[i] == '+' || z[i] == '-') ){
		bNeg = z[i] == '-';
		i++;
	}
	for( ; i < n && z[i] >= '0' && z[i] <= '9' ; i++ ){
		if( iVal <= 65535 ){
			iVal = iVal * 10 + (z[i] - '0');
		}
	}
	if( (bNeg && iVal > 0) || iVal > 65535 ){
		return -1;
	}
	return (int)iVal;
}
static int SockParseAddress(const char *zAddr,int nAddr,char *zHost,int nHostBuf,int *pPort,
	const char **pzTransport,int *pnTransport,const char **pzRest,int *pnRest,int *pbDgram,
	int *piCrypto)
{
	const char *zRest = zAddr;
	int nRest = nAddr,i,nHost = -1;
	*pPort = 0;
	*pzTransport = "tcp";
	*pnTransport = 3;
	*pbDgram = 0;
	*piCrypto = 0;
	for( i = 0 ; i + 2 < nAddr ; i++ ){
		if( zAddr[i] == ':' && zAddr[i+1] == '/' && zAddr[i+2] == '/' ){
			*pzTransport = zAddr;
			*pnTransport = i;
			zRest = &zAddr[i+3];
			nRest = nAddr - i - 3;
			break;
		}
	}
	*pzRest = zRest;
	*pnRest = nRest;
	/* php looks the transport up in a hash keyed by the name as WRITTEN, so the
	 * lookup is case-SENSITIVE -- `TCP://127.0.0.1:80` is a transport php has
	 * not got, where a wrapper SCHEME (file://, PHP://) is folded first. This
	 * used to fold here too, so PHL connected through four spellings php
	 * refuses. */
	if( *pnTransport == 3 && SyStrncmp(*pzTransport,"udp",3) == 0 ){
		*pbDgram = 1;
	}else if( *pnTransport != 3 || SyStrncmp(*pzTransport,"tcp",3) != 0 ){
#if defined(PH7_ENABLE_OPENSSL)
		/* A crypto transport is a STREAM one that negotiates as part of the
		 * connect, so everything below -- the host:port split, the bind
		 * options, the persistence key -- is the tcp:// path unchanged, and
		 * only the handshake is added on top of the connected socket. */
		*piCrypto = SockCryptoTransport(*pzTransport,*pnTransport);
		if( *piCrypto == 0 ){
			return SOCK_ADDR_TRANSPORT;
		}
#else
		return SOCK_ADDR_TRANSPORT;
#endif
	}
	if( nRest > 1 && zRest[0] == '[' ){
		/* php reads the BRACKETED form before it looks for a port at all: a `]`
		 * anywhere but the last byte, with a `:` immediately after it, and the
		 * host is what the brackets hold. Anything else is a refusal of its own
		 * wording -- not the "Failed to parse address" a missing port gets --
		 * and `[]:9` is an EMPTY host, which the resolver is what refuses.
		 * (What this build does with the address it parses is the scope policy's IPv4-only
		 * cut: `::1` reaches the resolver and is refused there.) */
		for( i = 1 ; i + 1 < nRest ; i++ ){
			if( zRest[i] == ']' ){
				break;
			}
		}
		if( i + 1 >= nRest || zRest[i] != ']' || zRest[i+1] != ':' ){
			return SOCK_ADDR_IPV6;
		}
		*pPort = SockParsePortChecked(&zRest[i+2],nRest - i - 2);
		if( *pPort < 0 ){
			*pPort = 0;
			return SOCK_ADDR_PORT;
		}
		nHost = i - 1;
		if( nHost >= nHostBuf ){
			nHost = nHostBuf - 1;
		}
		if( nHost > 0 ){
			SyMemcpy(&zRest[1],zHost,(sxu32)nHost);
		}
		zHost[nHost] = 0;
		return SOCK_ADDR_OK;
	}
	for( i = 0 ; i + 1 < nRest ; i++ ){
		if( zRest[i] == ':' ){
			*pPort = SockParsePortChecked(&zRest[i+1],nRest - i - 1);
			nHost = i;
			break;
		}
	}
	if( nHost < 0 ){
		return SOCK_ADDR_PARSE;
	}
	if( *pPort < 0 ){
		*pPort = 0;
		return SOCK_ADDR_PORT;
	}
	if( nHost >= nHostBuf ){
		nHost = nHostBuf - 1;
	}
	if( nHost > 0 ){
		SyMemcpy(zRest,zHost,(sxu32)nHost);
	}
	zHost[nHost] = 0;
	return SOCK_ADDR_OK;
}
/*
 * resource|false fsockopen(string $hostname, int $port = -1, int &$error_code,
 *                          string &$error_message, ?float $timeout = null)
 * resource|false stream_socket_client(string $address, int &$error_code,
 *                          string &$error_message, ?float $timeout = null, ...)
 * TCP only (the recorded scope: no ssl://, udp:// or unix:// yet).
 */
PH7_PRIVATE int PH7_builtin_fsockopen(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zFunc = ph7_function_name(pCtx);
	int bClientForm = (zFunc[0] == 's'); /* stream_socket_client */
	const char *zRaw,*zAddr,*zTransport,*zRest,*zErr = "";
	char zHost[256],zAddrBuf[352],zShowBuf[384],zMsg[512];
	const char *zShow;
	int nRaw,nAddr,nShow,nTransport,nRest,iPortArg = -1,iPort = 0,iErrno = 0,iTimeoutMs = 0,rc;
	int iFlags = PH7_STREAM_CLIENT_CONNECT,bPersist,bConnect,bDgram = 0,iCrypto = 0;
	ph7_socket sock;
	io_private *pDev;
	int iArgErrno = bClientForm ? 1 : 2;
	int iArgErrstr = bClientForm ? 2 : 3;
	int iArgTimeout = bClientForm ? 3 : 4;
	phl_stream_ctx *pCtxRes = 0;
	ph7_sockopts sOpt;
	char zBindHost[256];
	int bThrew = 0;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( bClientForm ){
		/* php's `?resource $context` — fsockopen()/pfsockopen() have no such
		 * argument, so only the stream_socket_client() spelling takes one. */
		pCtxRes = PH7_StreamCtxFromArg(pCtx,nArg,apArg,5,"$context",0,&bThrew);
		if( bThrew ){
			return PH7_OK;
		}
	}
	zRaw = ph7_value_to_string(apArg[0],&nRaw);
	if( !bClientForm && nArg > 1 && !ph7_value_is_null(apArg[1]) ){
		iPortArg = PH7_ValueToIntSat(apArg[1]);
	}
	if( nArg > iArgTimeout && !ph7_value_is_null(apArg[iArgTimeout]) ){
		/* php screens the timeout before it looks at the address. Its bound for
		 * fsockopen() is PHP_TIMEOUT_ULL_MAX in seconds, and the message prints
		 * that double through an integer format -- the digits below are what
		 * comes out. An infinite or NaN one used to wait forever here. */
		double rT = ph7_value_to_double(apArg[iArgTimeout]);
		if( bClientForm ){
			if( rT - rT != 0.0 ){
				return PH7_VmThrowException(pCtx,"ValueError",
					"%s(): Argument #4 ($timeout) must be a finite value",ph7_function_name(pCtx));
			}
		}else if( rT != -1.0 && !(rT >= 0.0 && rT <= 18446744073709.551615) ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"%s(): Argument #5 ($timeout) must be -1 or between 0 and 18446744073709",
				ph7_function_name(pCtx));
		}
	}
	if( bClientForm && nArg > 4 ){
		/* Declared in the signature and read by nothing until now, so the
		 * documented spellings did nothing and their constants were undefined
		 * fatals. */
		iFlags = (int)ph7_value_to_int64(apArg[4]);
	}
	/* pfsockopen() IS fsockopen() with this flag; php has no other difference
	 * between them. */
	bPersist = bClientForm ? (iFlags & PH7_STREAM_CLIENT_PERSISTENT) != 0
		: (zFunc[0] == 'p');
	/* php passes STREAM_XPORT_CONNECT and STREAM_XPORT_CONNECT_ASYNC as two
	 * separate bits and its transport connects for EITHER, so
	 * `stream_socket_client($a, $e, $es, null, STREAM_CLIENT_ASYNC_CONNECT)` --
	 * the documented spelling for an asynchronous dial -- is a connected socket
	 * in php and was a socket-less handle here, writing 0 bytes and naming no
	 * peer. */
	bConnect = bClientForm
		? (iFlags & (PH7_STREAM_CLIENT_CONNECT|PH7_STREAM_CLIENT_ASYNC_CONNECT)) != 0 : 1;
	/* stream_socket_client() writes 0 and "" into the out-params BEFORE it
	 * dials, so what the dial raises -- a warning an error handler or a trace
	 * looks at -- finds them already reset; fsockopen() writes them only once
	 * it is done */
	if( bClientForm ){
		SockAddressSuccess(pCtx,apArg,nArg,iArgErrno,iArgErrstr);
	}
	/* php builds ONE address out of fsockopen()'s two arguments — and only when
	 * the port is a usable one, which is why `fsockopen($h)` reports the address
	 * it could not parse rather than connecting to port 0. The address it SHOWS
	 * keeps the port either way. */
	if( bClientForm || iPortArg <= 0 ){
		zAddr = zRaw;
		nAddr = nRaw;
	}else{
		nAddr = (int)SyBufferFormat(zAddrBuf,sizeof(zAddrBuf),"%.*s:%d",nRaw,zRaw,iPortArg);
		zAddr = zAddrBuf;
	}
	if( bClientForm ){
		zShow = zRaw;
		nShow = nRaw;
	}else{
		nShow = (int)SyBufferFormat(zShowBuf,sizeof(zShowBuf),"%.*s:%d",nRaw,zRaw,iPortArg);
		zShow = zShowBuf;
	}
	rc = SockParseAddress(zAddr,nAddr,zHost,(int)sizeof(zHost),&iPort,&zTransport,&nTransport,
		&zRest,&nRest,&bDgram,&iCrypto);
	if( (rc == SOCK_ADDR_PARSE || rc == SOCK_ADDR_IPV6) && !bConnect ){
		/* php splits the address in TWO places: the transport is looked up when
		 * the stream is created and the host:port half is parsed by the
		 * connect() -- so a $flags without STREAM_CLIENT_CONNECT never looks at
		 * the address at all, and `stream_socket_client('0.0.0.0', $e, $es,
		 * null, 0)` is a resource in php where PHL reported an address it could
		 * not parse. A transport nothing is registered under still fails. */
		rc = SOCK_ADDR_OK;
	}
	if( rc != SOCK_ADDR_OK ){
		if( rc == SOCK_ADDR_TRANSPORT ){
			/* php's own wording for a transport its build does not carry —
			 * which is what this engine's missing ones ARE (recorded), and what a
			 * script reading $errstr is written against. This used to spell a
			 * message of PHL's own that no php ever answers. */
			SyBufferFormat(zMsg,sizeof(zMsg),
				"Unable to find the socket transport \"%.*s\" - did you forget to enable it when you configured PHP?",
				nTransport,zTransport);
		}else if( rc == SOCK_ADDR_IPV6 ){
			SyBufferFormat(zMsg,sizeof(zMsg),"Failed to parse IPv6 address \"%.*s\"",nRest,zRest);
		}else if( rc == SOCK_ADDR_PORT ){
			SyBufferFormat(zMsg,sizeof(zMsg),"Failed to parse port of address \"%.*s\"",nRest,zRest);
		}else{
			SyBufferFormat(zMsg,sizeof(zMsg),"Failed to parse address \"%.*s\"",nRest,zRest);
		}
		SockAddressFailure(pCtx,apArg,nArg,iArgErrno,iArgErrstr,zShow,nShow,zMsg,0);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( bConnect && memchr(zAddr,0,(size_t)nAddr) ){
		/* A NUL byte anywhere in the address (php's advisory fix): refused before
		 * any lookup, which would otherwise have resolved the part before it.
		 * stream_socket_client() shows the address with the NUL spelled `\0`;
		 * fsockopen() its host cut at the NUL, then the port. */
		char zEsc[600];
		int nEsc = 0, j;
		if( bClientForm ){
			for( j = 0 ; j < nRaw && nEsc < (int)sizeof(zEsc) - 2 ; j++ ){
				if( zRaw[j] == 0 ){
					zEsc[nEsc++] = '\\';
					zEsc[nEsc++] = '0';
				}else{
					zEsc[nEsc++] = zRaw[j];
				}
			}
		}else{
			nEsc = (int)SyBufferFormat(zEsc,sizeof(zEsc),"%s:%d",zRaw,iPortArg);
		}
		SockAddressFailure(pCtx,apArg,nArg,iArgErrno,iArgErrstr,zEsc,nEsc,
			"The hostname must not contain null bytes",0);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nArg > iArgTimeout && !ph7_value_is_null(apArg[iArgTimeout]) ){
		double rTimeout = ph7_value_to_double(apArg[iArgTimeout]);
		if( rTimeout > 0 ){
			iTimeoutMs = (int)(rTimeout * 1000);
		}
	}
	if( bPersist ){
		/* A live one for this address IS the answer: php hands the same resource
		 * back rather than opening a second connection to the same peer. */
		char zKey[320];
		io_private *pKept;
		SockPersistKey(zKey,sizeof(zKey),bClientForm,zAddr,nAddr);
		pKept = SockPersistFind(pCtx->pVm,zKey);
		if( pKept ){
			/* php does not hand a kept connection back unseen: it runs the same
			 * liveness probe feof() uses, with a zero timeout, and a socket the
			 * far end has finished with is CLOSED and dialled again. Without
			 * this a persistent handle stays broken for the rest of the
			 * request -- every later call gets the same dead socket, and the
			 * script's writes fail on a connection php would have replaced. */
			ph7_socket *pKeptSock = IoPrivateSocket(pKept);
			if( pKeptSock == 0 || PH7_NetIsAlive(*pKeptSock) ){
				SockAddressSuccess(pCtx,apArg,nArg,iArgErrno,iArgErrstr);
				ph7_result_resource(pCtx,pKept);
				return PH7_OK;
			}
			PH7_StreamCloseHandle(pKept->pStream,pKept->pHandle);
			MarkIOPrivateClosed(pKept);
			SockPersistDrop(pCtx->pVm,zKey);
		}
	}
	if( !bConnect ){
		/* php creates the socket while CONNECTING it, so a $flags without
		 * STREAM_CLIENT_CONNECT answers a stream with no socket behind it: no
		 * name at either end, reads false, writes 0, already at end of file. */
		SockAddressSuccess(pCtx,apArg,nArg,iArgErrno,iArgErrstr);
		pDev = SockWrapSocket(pCtx,PH7_NET_INVALID_SOCKET,bDgram,zAddr,nAddr);
		if( pDev == 0 ){
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		pDev->pCtxRes = (void *)pCtxRes;
		StreamCtxHold(pCtxRes);
		ph7_result_resource(pCtx,pDev);
		return PH7_OK;
	}
	{
		/* php reads the `socket` options at the moment it creates the socket:
		 * so_reuseport and tcp_nodelay are a setsockopt on the fresh one, and
		 * bindto is the LOCAL address it takes before connecting. */
		const char *zOptErr = 0;
		if( SockCtxOptions(pCtxRes,&sOpt,zBindHost,(int)sizeof(zBindHost),&zOptErr) != 0 ){
			/* The one option failure php treats as a failed CONNECT rather than
			 * as a warning it can carry on past. */
			SockAddressFailure(pCtx,apArg,nArg,iArgErrno,iArgErrstr,zShow,nShow,zOptErr,0);
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
	}
	/* ASYNC_CONNECT is the one flag that changes the CALL rather than the
	 * socket: php issues a non-blocking connect and answers a resource for a
	 * dial that has not finished (or has already been refused). */
	sock = PH7_NetConnect(zHost,iPort,iTimeoutMs,bDgram,
		bClientForm && (iFlags & PH7_STREAM_CLIENT_ASYNC_CONNECT) != 0,
		&sOpt,&iErrno,&zErr);
	if( sOpt.iBindErr ){
		/* php's own wording, and NEITHER shape stops the connection: the socket
		 * goes out from wherever the routing table would have sent it. It tells
		 * the two apart — a local address that is not a numeric literal at all
		 * names the host, one the OS refused to BIND names the address it tried
		 * and the reason. */
		if( sOpt.iBindErr == PH7_SOCKOPT_BIND_RESOLVE ){
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Invalid IP Address: %s",
				sOpt.zBindHost ? sOpt.zBindHost : "");
		}else{
			/* php RE-COMPOSES the address it tried from the parts it parsed, so
			 * the quoted spelling is canonical: a `bindto` of "192.0.2.1:007"
			 * is reported as '192.0.2.1:7'. */
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
				"Failed to bind to '%s:%d', system said: %s",
				sOpt.zBindHost ? sOpt.zBindHost : "",sOpt.iBindPort,
				PH7_NetStrError(sOpt.iBindErrno));
		}
	}
	if( sock == PH7_NET_INVALID_SOCKET ){
		if( iErrno == PH7_NET_ERR_RESOLVE ){
			zErr = SockResolveFailure(pCtx,zHost,zMsg,(int)sizeof(zMsg));
			iErrno = 0;
		}
		SockAddressFailure(pCtx,apArg,nArg,iArgErrno,iArgErrstr,zShow,nShow,zErr,iErrno);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	SockAddressSuccess(pCtx,apArg,nArg,iArgErrno,iArgErrstr);
	/* Wrap the socket in an io_private so the whole f* family works on it. php
	 * reports the ADDRESS it opened as the handle's `uri`, which is the same
	 * one-address-out-of-two-arguments composition it connected through — so an
	 * argument naming only a host still records the port beside it. */
	pDev = SockWrapSocket(pCtx,sock,bDgram,zAddr,nAddr);
	if( pDev == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php attaches the opener's context to a TRANSPORT stream and to nothing
	 * else — which is why stream_context_get_options() answers for a socket and
	 * answers the empty set for a file opened through the very same call. */
#if defined(PH7_ENABLE_OPENSSL)
	if( iCrypto != 0 ){
		/* php negotiates inside the connect for a crypto transport, so a
		 * handshake that fails is a failed CONNECT: no handle at all rather
		 * than a plaintext one. It reports the failure THREE times and
		 * asymmetrically -- the crypto layer raises what went wrong, the connect
		 * that asked for crypto says it could not get it, and the opener then
		 * says `Unable to connect to ... (Unknown error)` and leaves $errstr
		 * EMPTY, because the text belonged to the layer below and php never
		 * carried it up. The resolve failure above has the same shape
		 * with the text carried. Run before the context is attached, so the
		 * abandoned handle owes it no reference. */
		char zSslErr[512];
		if( SockSslHandshake(pCtx,(sock_private *)pDev->pHandle,iCrypto,pCtxRes,zHost,
				zSslErr,(int)sizeof(zSslErr)) != PH7_OK ){
			if( zSslErr[0] ){
				ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"%s",zSslErr);
			}
			ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Failed to enable crypto");
			SockAddressFailure(pCtx,apArg,nArg,iArgErrno,iArgErrstr,zShow,nShow,0,0);
			SockCloseWrapped(pCtx,pDev);
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
	}
#endif
	pDev->pCtxRes = (void *)pCtxRes;
	StreamCtxHold(pCtxRes);
	SockArmDefaultTimeout(pCtx,pDev);
	if( bPersist ){
		char zKey[320];
		SockPersistKey(zKey,sizeof(zKey),bClientForm,zAddr,nAddr);
		SockPersistKeep(pCtx->pVm,zKey,pDev);
		/* get_resource_type() names it apart, which is how a script can tell it
		 * asked for one at all. */
		pDev->bPersist = 1;
	}
	ph7_result_resource(pCtx,pDev);
	return PH7_OK;
}
/*
 * resource|false stream_socket_server(string $address, int &$error_code,
 *                    string &$error_message, int $flags = STREAM_SERVER_BIND|STREAM_SERVER_LISTEN,
 *                    ?resource $context = null)
 *
 * The name a php program becomes a SERVER through, and a loud
 * `Call to undefined function` until now — so a script that listens on a port
 * (a test double, a job runner, a line protocol) could not be spelled at all,
 * even though net.c had bind() and listen() all along.
 *
 * php's two flags are separate for a reason: BIND alone is what a datagram
 * socket wants (there is nothing to listen for), so LISTEN is what makes the
 * socket a stream server. Dropping LISTEN from a tcp:// address is therefore
 * a bound socket nothing can connect to, which is exactly what php answers.
 */
PH7_PRIVATE int PH7_builtin_stream_socket_server(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zAddr,*zTransport,*zRest,*zErr = "";
	char zHost[256];
	int nAddr,nTransport,nRest,iPort = -1,iErrno = 0,iFlags,rc,bDgram = 0,iCrypto = 0;
	ph7_socket sock;
	io_private *pDev;
	phl_stream_ctx *pCtxRes;
	ph7_sockopts sOpt;
	char zBindHost[256];
	int bThrew = 0;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pCtxRes = PH7_StreamCtxFromArg(pCtx,nArg,apArg,4,"$context",0,&bThrew);
	if( bThrew ){
		return PH7_OK;
	}
	/* The signature row declares `string $address`, so whatever arrives has
	 * already been screened; php's own ZPP then CASTS it, and refusing an int
	 * here would answer false in silence for `stream_socket_server(8080)`
	 * where php reports the address it could not parse. */
	zAddr = ph7_value_to_string(apArg[0],&nAddr);
	/* reset before the bind, as stream_socket_client() resets before it dials */
	SockAddressSuccess(pCtx,apArg,nArg,1,2);
	iFlags = nArg > 3 ? (int)ph7_value_to_int64(apArg[3])
		: (PH7_STREAM_SERVER_BIND|PH7_STREAM_SERVER_LISTEN);
	rc = SockParseAddress(zAddr,nAddr,zHost,(int)sizeof(zHost),&iPort,&zTransport,&nTransport,
		&zRest,&nRest,&bDgram,&iCrypto);
#if defined(PH7_ENABLE_OPENSSL)
	if( iCrypto != 0 ){
		/* The listener itself is an ordinary bound TCP socket — php negotiates
		 * per ACCEPTED connection, not here — so the transport only decides
		 * which method each accept will hand the handshake. Dropping the client
		 * bit is what turns the address's mask into the server one: php numbers
		 * the two sides of a protocol as the same bits with and without it. */
		iCrypto &= ~SOCK_CRYPTO_CLIENT;
	}
#else
	if( iCrypto != 0 ){
		/* No libssl under this build, so the address names a transport that is
		 * genuinely not here. */
		rc = SOCK_ADDR_TRANSPORT;
	}
#endif
	if( (rc == SOCK_ADDR_PARSE || rc == SOCK_ADDR_IPV6)
	 && (iFlags & PH7_STREAM_SERVER_BIND) == 0 ){
		/* The server half of the same split: the bind() is what parses
		 * host:port, so a $flags without STREAM_SERVER_BIND answers a socket
		 * for an address php never reads -- `stream_socket_server('0.0.0.0',
		 * $e, $es, STREAM_SERVER_LISTEN)` included, LISTEN being unreachable
		 * without BIND. The transport is still resolved. */
		rc = SOCK_ADDR_OK;
	}
	if( rc != SOCK_ADDR_OK ){
		char zMsg[512];
		if( rc == SOCK_ADDR_TRANSPORT ){
			/* php's own wording for a transport its build has not got, which is
			 * what unix:// and udg:// are here (recorded). */
			SyBufferFormat(zMsg,sizeof(zMsg),
				"Unable to find the socket transport \"%.*s\" - did you forget to enable it when you configured PHP?",
				nTransport,zTransport);
		}else if( rc == SOCK_ADDR_IPV6 ){
			SyBufferFormat(zMsg,sizeof(zMsg),"Failed to parse IPv6 address \"%.*s\"",nRest,zRest);
		}else if( rc == SOCK_ADDR_PORT ){
			SyBufferFormat(zMsg,sizeof(zMsg),"Failed to parse port of address \"%.*s\"",nRest,zRest);
		}else{
			SyBufferFormat(zMsg,sizeof(zMsg),"Failed to parse address \"%.*s\"",nRest,zRest);
		}
		SockAddressFailure(pCtx,apArg,nArg,1,2,zAddr,nAddr,zMsg,0);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( (iFlags & PH7_STREAM_SERVER_BIND) && memchr(zAddr,0,(size_t)nAddr) ){
		/* The bind half of the same refusal; php shows the address cut at the NUL. */
		SockAddressFailure(pCtx,apArg,nArg,1,2,zAddr,(int)SyStrlen(zAddr),
			"The hostname must not contain null bytes",0);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( (iFlags & PH7_STREAM_SERVER_BIND) == 0 ){
		/* php creates the socket while BINDING it, so a $flags without
		 * STREAM_SERVER_BIND answers a socket stream with no socket behind it:
		 * it has no name, reads false, writes 0 and is already at end of file.
		 * It does not even resolve the host — `stream_socket_server(':1', $e,
		 * $es, 0)` is a resource in php. */
		pDev = SockWrapSocket(pCtx,PH7_NET_INVALID_SOCKET,bDgram,zAddr,nAddr);
		if( pDev == 0 ){
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		pDev->pCtxRes = (void *)pCtxRes;
		StreamCtxHold(pCtxRes);
		SockAddressSuccess(pCtx,apArg,nArg,1,2);
		ph7_result_resource(pCtx,pDev);
		return PH7_OK;
	}
	if( zHost[0] == 0 ){
		/* An address with no host at all (`:8080`) is a name php asks the
		 * resolver about and is refused for — NOT a wildcard bind. Answering
		 * 0.0.0.0 for it would put a listener on every interface of the
		 * machine, which is the unsafe direction. */
		char zMsg[512];
		SockAddressFailure(pCtx,apArg,nArg,1,2,zAddr,nAddr,
			SockResolveFailure(pCtx,zHost,zMsg,(int)sizeof(zMsg)),0);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	{
		/* The server half reads `backlog`, `so_reuseport` and `tcp_nodelay`;
		 * `bindto` is not one of its options, because the address argument IS
		 * where a server binds (php ignores it here too). */
		const char *zOptErr = 0;
		if( SockCtxOptions(pCtxRes,&sOpt,zBindHost,(int)sizeof(zBindHost),&zOptErr) != 0 ){
			SockAddressFailure(pCtx,apArg,nArg,1,2,zAddr,nAddr,zOptErr,0);
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		sOpt.zBindHost = 0;
	}
	if( bDgram && (iFlags & PH7_STREAM_SERVER_LISTEN) != 0 ){
		/* php's udp ops answer STREAM_XPORT_OP_LISTEN with a flat -1 -- they do
		 * not call listen() and they log NOTHING -- so the DEFAULT $flags,
		 * BIND|LISTEN, fails on a datagram address with no reason of its own to
		 * report. That is what makes STREAM_SERVER_BIND the spelling a udp
		 * server is written with, and the failure keeps php's shape: the socket
		 * is created and bound first, then thrown away, so an address that
		 * cannot be bound at all reports THAT instead. */
		sock = PH7_NetBind(zHost,iPort,1,0,SOCK_LISTEN_BACKLOG,&sOpt,&iErrno,&zErr);
		if( sock != PH7_NET_INVALID_SOCKET ){
			PH7_NetClose(sock);
			sock = PH7_NET_INVALID_SOCKET;
			iErrno = 0;
			/* No text at all: php's `errstr` stays the empty string it was
			 * pre-assigned and only the warning fills the gap, with the words
			 * `Unknown error`. */
			zErr = 0;
		}
	}else{
		sock = PH7_NetBind(zHost,iPort,bDgram,(iFlags & PH7_STREAM_SERVER_LISTEN) != 0,
			SOCK_LISTEN_BACKLOG,&sOpt,&iErrno,&zErr);
	}
	if( sock == PH7_NET_INVALID_SOCKET ){
		char zMsg[512];
		if( iErrno == PH7_NET_ERR_RESOLVE ){
			zErr = SockResolveFailure(pCtx,zHost,zMsg,(int)sizeof(zMsg));
		}
		/* php reports no OS code for a refused ADDRESS — only a connect() that
		 * reached the network carries one — so this stays 0 for every arm. */
		SockAddressFailure(pCtx,apArg,nArg,1,2,zAddr,nAddr,zErr,0);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	SockAddressSuccess(pCtx,apArg,nArg,1,2);
	pDev = SockWrapSocket(pCtx,sock,bDgram,zAddr,nAddr);
	if( pDev == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
#if defined(PH7_ENABLE_OPENSSL)
	((sock_private *)pDev->pHandle)->iCryptoAccept = iCrypto;
#endif
	pDev->pCtxRes = (void *)pCtxRes;
	StreamCtxHold(pCtxRes);
	ph7_result_resource(pCtx,pDev);
	return PH7_OK;
}
/*
 * resource|false stream_socket_accept(resource $socket, ?float $timeout = null,
 *                                    string &$peer_name = null)
 *
 * The other half of a server, and the one with the timing in it. php waits at
 * most `default_socket_timeout` seconds by default — NOT forever — and reports
 * an expired wait as a warning plus false, which is what lets a single-threaded
 * server do something else between connections. A negative timeout blocks.
 */
PH7_PRIVATE int PH7_builtin_stream_socket_accept(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	io_private *pDev,*pOut;
	ph7_socket *pSock,sock;
	char zPeer[128];
	int rc,bTimedOut = 0,iTimeoutMs;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pDev = StreamSettingArgNamed(pCtx,apArg[0],1,"socket",&rc);
	if( pDev == 0 ){
		return rc;
	}
	if( nArg > 1 && !ph7_value_is_null(apArg[1]) ){
		double rT = ph7_value_to_double(apArg[1]);
		if( rT - rT != 0.0 ){
			/* An infinite or NaN timeout: php's refusal, ahead of the accept
			 * (which here waited forever). */
			return PH7_VmThrowException(pCtx,"ValueError",
				"stream_socket_accept(): Argument #2 ($timeout) must be a finite value");
		}
	}
	pSock = IoPrivateSocket(pDev);
	if( pSock == 0 ){
		/* Not a socket at all. php's own answer for it reads oddly and is what
		 * a script sees: the accept never reaches the network, so there is no
		 * OS error to report and php asks its error table for code 0. */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Accept failed: Unknown error");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nArg > 1 && !ph7_value_is_null(apArg[1]) ){
		double rTimeout = ph7_value_to_double(apArg[1]);
		iTimeoutMs = rTimeout < 0 ? -1 : (int)(rTimeout * 1000);
	}else{
		iTimeoutMs = (int)(PH7_VmIniGetInt(pCtx->pVm,"default_socket_timeout",60) * 1000);
		if( iTimeoutMs < 0 ){
			iTimeoutMs = -1;
		}
	}
	sock = PH7_NetAcceptTimed(*pSock,iTimeoutMs,&bTimedOut,zPeer,(int)sizeof(zPeer));
	if( *pSock == PH7_NET_INVALID_SOCKET ){
		/* php waits and then reports the expiry; there is nothing to wait on. */
		bTimedOut = 1;
	}
	if( sock == PH7_NET_INVALID_SOCKET ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Accept failed: %s",
			bTimedOut ? "Connection timed out" : PH7_NetStrError(PH7_NetLastError()));
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php reports no `uri` for an ACCEPTED connection: nothing opened it by
	 * name, so stream_get_meta_data() has no address to answer with. */
	pOut = SockWrapSocket(pCtx,sock,0,0,0);
	if( pOut == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
#if defined(PH7_ENABLE_OPENSSL)
	if( ((sock_private *)pDev->pHandle)->iCryptoAccept != 0 ){
		/* A crypto listener negotiates HERE, once per connection, with the
		 * method its address named — which is why php's tls:// server binds
		 * happily on a `local_cert` that does not exist and refuses the first
		 * accept instead. A handshake that fails is a failed ACCEPT: php answers
		 * false and leaves `$peer_name` alone, so the connection is dropped
		 * rather than handed back speaking plaintext. Run before the context is
		 * attached below, so the abandoned handle owes it no reference. */
		char zSslErr[512];
		if( SockSslHandshake(pCtx,(sock_private *)pOut->pHandle,
				((sock_private *)pDev->pHandle)->iCryptoAccept,
				(phl_stream_ctx *)pDev->pCtxRes,0,zSslErr,(int)sizeof(zSslErr)) != PH7_OK ){
			/* Three warnings, like php: the crypto layer says what went wrong,
			 * the crypto step reports that it could not be switched on, and the
			 * accept that asked then reports what it could not do. */
			if( zSslErr[0] ){
				ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"%s",zSslErr);
			}
			ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Failed to enable crypto");
			ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Accept failed: Cannot enable crypto");
			SockCloseWrapped(pCtx,pOut);
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
	}
#endif
	/* The listener's context is the accepted connection's context, for a plain
	 * tcp:// server as much as for a crypto one: php clones the ops AND the
	 * context onto the new handle, which is why stream_context_get_options()
	 * answers the same set on both ends of an accept, and why the `ssl` options
	 * a tls:// listener was created with are the ones the handshake above
	 * read. */
	if( pDev->pCtxRes ){
		pOut->pCtxRes = pDev->pCtxRes;
		StreamCtxHold((phl_stream_ctx *)pOut->pCtxRes);
	}
	if( nArg > 2 ){
		ph7_value *pTmp = ph7_context_new_scalar(pCtx);
		if( pTmp ){
			ph7_value_string(pTmp,zPeer,-1);
			PH7_VmStoreArgByRef(pCtx->pVm,apArg[2],pTmp);
		}
	}
	SockArmDefaultTimeout(pCtx,pOut);
	ph7_result_resource(pCtx,pOut);
	return PH7_OK;
}
/*
 * recvfrom()'s `&$address`: the sender for a datagram, empty for a connected
 * stream that has none, and NULL for a read that did not happen — php writes it
 * on every call rather than leaving the caller's previous value in place.
 */
static void SockStoreAddress(ph7_context *pCtx,ph7_value **apArg,int nArg,int iArg,const char *zAddr)
{
	ph7_value *pTmp;
	if( iArg >= nArg ){
		return;
	}
	pTmp = ph7_context_new_scalar(pCtx);
	if( pTmp == 0 ){
		return;
	}
	if( zAddr ){
		ph7_value_string(pTmp,zAddr,-1);
	}else{
		ph7_value_null(pTmp);
	}
	PH7_VmStoreArgByRef(pCtx->pVm,apArg[iArg],pTmp);
}
/*
 * bool stream_socket_shutdown(resource $stream, int $mode)
 *
 * The half-close: "I am done SENDING" without closing a handle the program
 * still wants to read from, which is how every request/response protocol tells
 * its peer the request is over. Nothing else can say it — fclose() takes the
 * read side with it.
 */
PH7_PRIVATE int PH7_builtin_stream_socket_shutdown(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	io_private *pDev;
	ph7_socket *pSock;
	ph7_int64 iHow;
	int rc;
	if( nArg < 2 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pDev = StreamSettingArgNamed(pCtx,apArg[0],1,"stream",&rc);
	if( pDev == 0 ){
		return rc;
	}
	iHow = ph7_value_to_int64(apArg[1]);
	if( iHow != PH7_STREAM_SHUT_RD && iHow != PH7_STREAM_SHUT_WR && iHow != PH7_STREAM_SHUT_RDWR ){
		/* php names the three constants rather than the numbers behind them. */
		return PH7_VmThrowException(pCtx,"ValueError",
			"%s(): Argument #2 ($mode) must be one of STREAM_SHUT_RD, STREAM_SHUT_WR, or STREAM_SHUT_RDWR",
			ph7_function_name(pCtx));
	}
	pSock = IoPrivateSocket(pDev);
	if( pSock == 0 || *pSock == PH7_NET_INVALID_SOCKET ){
		/* Not a socket: php answers false in silence, since there is no
		 * direction to shut down. */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	rc = PH7_NetShutdown(*pSock,(int)iHow) == PH7_OK;
	if( rc && iHow != PH7_STREAM_SHUT_WR && PH7_NetAtEnd(*pSock) ){
		/* The read side is gone AND nothing is queued behind it, so this handle
		 * is at its end: php answers feof() for a socket by probing it, and a
		 * `while (!feof($s))` drain loop after a half-close would otherwise spin
		 * on a stream that can never answer again. Bytes that HAD arrived are
		 * still handed over — which is why the answer is probed rather than
		 * assumed, and why the device's own latch stays clear. */
		pDev->bEof = 1;
	}
	ph7_result_bool(pCtx,rc);
	return PH7_OK;
}
/*
 * string|false stream_socket_recvfrom(resource $socket, int $length, int $flags = 0,
 *                                    string &$address = null)
 * int|false stream_socket_sendto(resource $socket, string $data, int $flags = 0,
 *                               string $address = "")
 *
 * The pair that reaches the socket UNDERNEATH the stream: php's own asks the
 * socket rather than the handle's read buffer, which is why `STREAM_PEEK` can
 * look at bytes without consuming them (nothing else in the family can) and why
 * a recvfrom() on a handle a line read has already buffered WAITS for more.
 * The `$address` is what a datagram carries and a connected stream does not.
 */
PH7_PRIVATE int PH7_builtin_stream_socket_recvfrom(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	io_private *pDev;
	ph7_socket *pSock;
	ph7_int64 nLen;
	char zAddr[128],*zBuf;
	int rc,iFlags = 0,n;
	if( nArg < 2 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pDev = StreamSettingArgNamed(pCtx,apArg[0],1,"socket",&rc);
	if( pDev == 0 ){
		return rc;
	}
	nLen = ph7_value_to_int64(apArg[1]);
	if( nLen < 1 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"%s(): Argument #2 ($length) must be greater than 0",ph7_function_name(pCtx));
	}
	if( nArg > 2 ){
		iFlags = (int)ph7_value_to_int64(apArg[2]);
	}
	pSock = IoPrivateSocket(pDev);
	if( pSock == 0 || *pSock == PH7_NET_INVALID_SOCKET ){
		SockStoreAddress(pCtx,apArg,nArg,3,0);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nLen > 0x7FFFFFF0 ){
		nLen = 0x7FFFFFF0;
	}
	zBuf = (char *)ph7_context_alloc_chunk(pCtx,(unsigned int)nLen,FALSE,TRUE);
	if( zBuf == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	zAddr[0] = 0;
	n = PH7_NetRecvFrom(*pSock,zBuf,(int)nLen,iFlags,zAddr,(int)sizeof(zAddr));
	/* php writes the out-param on every call: the sender's address for a read
	 * that happened (empty for a connected stream, which has none to report) and
	 * NULL for one that did not — never the caller's previous value. */
	SockStoreAddress(pCtx,apArg,nArg,3,n < 0 ? 0 : zAddr);
	if( n < 0 ){
		ph7_result_bool(pCtx,0);
	}else{
		ph7_result_string(pCtx,zBuf,n);
	}
	ph7_context_free_chunk(pCtx,zBuf);
	return PH7_OK;
}
/*
 * The address stream_socket_sendto() takes, which is NOT the one an opener
 * reads. php parses this one with network_parse_network_address_with_port(),
 * and the two differ in three places: this one looks for the colon across the
 * WHOLE string (so `1.2.3.4:` is a port of 0 and the send fails with EINVAL,
 * where an opener answers "Failed to parse address"), it knows no transport at
 * all (so `udp://1.2.3.4:53` names the host `udp`), and an EMPTY host half is a
 * name like any other, which the resolver is what refuses. The bracketed IPv6
 * form is read here too, and a malformed one has no wording of its own -- php's
 * helper simply fails and the caller prints its own refusal.
 *
 * Answers 1 with zHost and the port filled, or 0 for an address that is none.
 */
static int SockSendToAddress(const char *zAddr,int nAddr,char *zHost,int nHostBuf,int *pPort)
{
	int i,nHost = -1,iStart = 0;
	zHost[0] = 0;
	if( nAddr > 1 && zAddr[0] == '[' ){
		for( i = 1 ; i + 1 < nAddr ; i++ ){
			if( zAddr[i] == ']' ){
				break;
			}
		}
		if( i + 1 >= nAddr || zAddr[i] != ']' || zAddr[i+1] != ':' ){
			return 0;
		}
		*pPort = SockParsePortChecked(&zAddr[i+2],nAddr - i - 2);
		if( *pPort < 0 ){
			return 0;   /* php 8.5.13: out of 16 bits is no address */
		}
		nHost = i - 1;
		iStart = 1;
	}else{
		for( i = 0 ; i < nAddr ; i++ ){
			if( zAddr[i] == ':' ){
				*pPort = SockParsePortChecked(&zAddr[i+1],nAddr - i - 1);
				nHost = i;
				break;
			}
		}
		if( nHost < 0 || *pPort < 0 ){
			return 0;
		}
	}
	if( nHost >= nHostBuf ){
		nHost = nHostBuf - 1;
	}
	if( nHost > 0 ){
		SyMemcpy(&zAddr[iStart],zHost,(sxu32)nHost);
	}
	zHost[nHost] = 0;
	return 1;
}
PH7_PRIVATE int PH7_builtin_stream_socket_sendto(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	io_private *pDev;
	ph7_socket *pSock;
	const char *zData,*zSentTo = "";
	char zHost[256];
	int rc,iFlags = 0,nData,n,iPort = 0,nSentTo = 0,iErr = 0,bHaveAddr = 0;
	if( nArg < 2 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pDev = StreamSettingArgNamed(pCtx,apArg[0],1,"socket",&rc);
	if( pDev == 0 ){
		return rc;
	}
	zData = ph7_value_to_string(apArg[1],&nData);
	if( nArg > 2 ){
		iFlags = (int)ph7_value_to_int64(apArg[2]);
	}
	zHost[0] = 0;
	if( nArg > 3 && ph7_value_is_string(apArg[3]) ){
		int nAddr;
		const char *zAddr = ph7_value_to_string(apArg[3],&nAddr);
		if( nAddr > 0 ){
			if( !SockSendToAddress(zAddr,nAddr,zHost,(int)sizeof(zHost),&iPort) ){
				ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
					"Failed to parse `%.*s' into a valid network address",nAddr,zAddr);
				ph7_result_bool(pCtx,0);
				return PH7_OK;
			}
			zSentTo = zAddr;
			nSentTo = nAddr;
			bHaveAddr = 1;
		}
	}
	pSock = IoPrivateSocket(pDev);
	if( pSock == 0 || *pSock == PH7_NET_INVALID_SOCKET ){
		/* php answers -1 here rather than false: this one reports the send()
		 * result, and it never made a call. */
		ph7_result_int(pCtx,-1);
		return PH7_OK;
	}
	/* A zHost of 0 is "no $address at all", which is php's plain send() to the
	 * connected peer; an address whose host half is EMPTY is a name, and the
	 * resolver is what refuses it. */
	n = PH7_NetSendTo(*pSock,(const void *)zData,nData,iFlags,bHaveAddr ? zHost : 0,iPort,&iErr);
	if( iErr == PH7_NET_ERR_RESOLVE ){
		/* php says it three times for one failure — the resolver's own text, the
		 * name it could not resolve, and the address it therefore could not
		 * parse — and answers FALSE rather than the -1 a failed send gives. */
		char zMsg[512];
		SockResolveFailure(pCtx,zHost,zMsg,(int)sizeof(zMsg));
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Failed to resolve `%s': %s",zHost,zMsg);
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"Failed to parse `%.*s' into a valid network address",nSentTo,zSentTo);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( n < 0 ){
		/* php reports the OS text and hands back the -1 send() answered — this
		 * one never answers false, which is why a caller compares it against 0
		 * rather than testing it for truth. The trailing newline is php's own. */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"%s\n",
			PH7_NetStrError(PH7_NetLastError()));
	}
	ph7_result_int(pCtx,n);
	return PH7_OK;
}
/*
 * array|false stream_socket_pair(int $domain, int $type, int $protocol)
 *
 * Two connected sockets with no address between them — the two-way pipe a
 * program hands a child, or a test double hands the code under test. Which
 * $domain works is the OS's answer and not php's: POSIX has AF_UNIX and refuses
 * AF_INET, and Windows is the other way round (php emulates the pair over the
 * loopback there, and so does this).
 */
PH7_PRIVATE int PH7_builtin_stream_socket_pair(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_socket aSock[2];
	io_private *apDev[2];
	ph7_value *pArr,*pVal;
	int iErrno = 0,i;
	if( nArg < 3 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( PH7_NetSocketPair((int)ph7_value_to_int64(apArg[0]),(int)ph7_value_to_int64(apArg[1]),
		(int)ph7_value_to_int64(apArg[2]),aSock,&iErrno) != PH7_OK ){
		/* php reports the OS code and its text, in that order and in brackets. */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Failed to create sockets: [%d]: %s",
			iErrno,PH7_NetStrError(iErrno));
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pArr = ph7_context_new_array(pCtx);
	pVal = ph7_context_new_scalar(pCtx);
	apDev[0] = apDev[1] = 0;
	if( pArr == 0 || pVal == 0 ){
		PH7_NetClose(aSock[0]);
		PH7_NetClose(aSock[1]);
		return PH7_ContextMemoryError(pCtx);
	}
	for( i = 0 ; i < 2 ; i++ ){
		/* No uri: nothing opened these by name, which is what php reports. */
		apDev[i] = SockWrapSocket(pCtx,aSock[i],0,0,0);
		if( apDev[i] == 0 ){
			/* SockWrapSocket closed the one it could not wrap; the OTHER end is
			 * still ours to close, wrapped or not. */
			if( i == 0 ){
				PH7_NetClose(aSock[1]);
			}else{
				SockCloseWrapped(pCtx,apDev[0]);
			}
			return PH7_ContextMemoryError(pCtx);
		}
		/* A pair has no transport of its own, and php labels it apart from a
		 * tcp:// stream for exactly that reason. */
		((sock_private *)apDev[i]->pHandle)->bGeneric = 1;
		SockArmDefaultTimeout(pCtx,apDev[i]);
	}
	for( i = 0 ; i < 2 ; i++ ){
		ph7_value_resource(pVal,apDev[i]);
		ph7_array_add_elem(pArr,0,pVal);
	}
	ph7_result_value(pCtx,pArr);
	return PH7_OK;
}
/*
 * string|false stream_socket_get_name(resource $socket, bool $remote)
 *
 * Which address this socket sits on (`$remote` false) or is talking to (true).
 * It is the only way to learn the port a server bound with `:0` actually got,
 * so a test that needs a free port had to guess one without it.
 */
PH7_PRIVATE int PH7_builtin_stream_socket_get_name(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	io_private *pDev;
	ph7_socket *pSock;
	char zName[128];
	int rc;
	if( nArg < 2 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pDev = StreamSettingArgNamed(pCtx,apArg[0],1,"socket",&rc);
	if( pDev == 0 ){
		return rc;
	}
	pSock = IoPrivateSocket(pDev);
	if( pSock == 0 || PH7_NetSockName(*pSock,ph7_value_to_bool(apArg[1]),zName,(int)sizeof(zName)) != PH7_OK ){
		/* php answers false for a stream that is not a socket, and for the peer
		 * of a socket that is not connected — an unaccepted server. */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	ph7_result_string(pCtx,zName,-1);
	return PH7_OK;
}
/*
 * The two ADDRESS converters, `inet_pton()` and `inet_ntop()`, and the host
 * name beside them -- three names that were a loud `Call to undefined function`
 * until now, which is what a program handling an IPv6 literal ran into on its
 * first line. php hands each address string straight to the C library, so what
 * is accepted is the SYSTEM resolver's grammar rather than php's; this engine
 * writes that grammar itself so a Windows build answers what a POSIX one does
 * (the same reason the iconv converter is PHL's own).
 *
 * An IPv4 literal is four decimal octets of 0-255, each written with no
 * LEADING ZERO (`01.2.3.4` is refused, which is what keeps a dotted quad from
 * ever being read as octal), and nothing before or behind them.
 */
static int NetPton4(const char *zIn,int nLen,unsigned char *aOut)
{
	int iOctet = 0,iVal = 0,bDigit = 0,i;
	for( i = 0 ; i < nLen ; ++i ){
		int c = (unsigned char)zIn[i];
		if( c >= '0' && c <= '9' ){
			if( bDigit && iVal == 0 ){
				return 0; /* a leading zero */
			}
			iVal = iVal * 10 + (c - '0');
			if( iVal > 255 ){
				return 0;
			}
			if( !bDigit ){
				if( ++iOctet > 4 ){
					return 0;
				}
				bDigit = 1;
			}
			aOut[iOctet-1] = (unsigned char)iVal;
		}else if( c == '.' && bDigit ){
			if( iOctet == 4 ){
				return 0; /* a fifth octet, or a trailing dot */
			}
			bDigit = 0;
			iVal = 0;
		}else{
			return 0;
		}
	}
	return (iOctet == 4 && bDigit) ? 1 : 0;
}
static int NetIsHexDigit(int c)
{
	c &= 0xFF;
	return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}
static int NetHexDigitVal(int c)
{
	c &= 0xFF;
	if( c >= '0' && c <= '9' ){
		return c - '0';
	}
	return (c | 0x20) - 'a' + 10;
}
/*
 * An IPv6 literal: up to eight groups of at most four hex digits, at most ONE
 * `::` standing for the run of zero groups that makes the count up to eight,
 * and an optional dotted quad in place of the last two groups. The `::` is
 * remembered as the POSITION it stood at and whatever was written after it is
 * slid to the end once the string has been read -- which is what lets one
 * spelling mean a different number of groups depending on what follows it.
 */
static int NetPton6(const char *zIn,int nLen,unsigned char *aOut)
{
	unsigned char aTmp[16];
	const char *zEnd = &zIn[nLen];
	const char *zTok;
	int iOut = 0,iGap = -1,nDigit = 0,iVal = 0;
	SyZero(aTmp,(sxu32)sizeof(aTmp));
	if( zIn < zEnd && zIn[0] == ':' ){
		/* A single leading colon belongs to a `::` and to nothing else. */
		if( &zIn[1] >= zEnd || zIn[1] != ':' ){
			return 0;
		}
		zIn++;
	}
	zTok = zIn;
	while( zIn < zEnd ){
		int c = (unsigned char)zIn[0];
		zIn++;
		if( NetIsHexDigit(c) ){
			iVal = (iVal<<4) | NetHexDigitVal(c);
			if( ++nDigit > 4 ){
				return 0;
			}
			continue;
		}
		if( c == ':' ){
			zTok = zIn;
			if( nDigit < 1 ){
				if( iGap >= 0 ){
					return 0; /* a second `::` */
				}
				iGap = iOut;
				continue;
			}
			if( zIn >= zEnd ){
				return 0; /* a group with a colon and nothing behind it */
			}
			if( iOut + 2 > (int)sizeof(aTmp) ){
				return 0;
			}
			aTmp[iOut++] = (unsigned char)(iVal>>8);
			aTmp[iOut++] = (unsigned char)(iVal & 0xFF);
			nDigit = 0;
			iVal = 0;
			continue;
		}
		if( c == '.' && iOut + 4 <= (int)sizeof(aTmp)
		 && NetPton4(zTok,(int)(zEnd - zTok),&aTmp[iOut]) ){
			/* A dotted quad runs to the END of the string by definition, so
			 * reading it is also the end of the walk. */
			iOut += 4;
			nDigit = 0;
			break;
		}
		return 0;
	}
	if( nDigit > 0 ){
		if( iOut + 2 > (int)sizeof(aTmp) ){
			return 0;
		}
		aTmp[iOut++] = (unsigned char)(iVal>>8);
		aTmp[iOut++] = (unsigned char)(iVal & 0xFF);
	}
	if( iGap >= 0 ){
		/* Slide everything written after the `::` to the end; what it steps
		 * over is already zero. An address that is already full has no room
		 * for a gap at all. */
		unsigned char aFull[16];
		int iShift = (int)sizeof(aFull) - iOut,i;
		if( iShift <= 0 || iGap > iOut ){
			return 0;
		}
		/* Built position by position into a second buffer: every store is
		 * one of the sixteen, whatever a compiler concludes about the
		 * gap's range (gcc's vectorizer once read the in-place slide as a
		 * 16-byte store past the gap and refused it under -Werror). */
		for( i = 0 ; i < (int)sizeof(aFull) ; ++i ){
			aFull[i] = i < iGap ? aTmp[i]
				: i >= iGap + iShift ? aTmp[i - iShift] : 0;
		}
		SyMemcpy(aFull,aTmp,(sxu32)sizeof(aTmp));
		iOut = (int)sizeof(aTmp);
	}
	if( iOut != (int)sizeof(aTmp) ){
		return 0;
	}
	SyMemcpy(aTmp,aOut,(sxu32)sizeof(aTmp));
	return 1;
}
/* The dotted quad an IPv4 address prints as; zOut holds at least 16 bytes. */
static void NetNtop4(const unsigned char *aIn,char *zOut,int nOut)
{
	SyBufferFormat(zOut,(sxu32)nOut,"%d.%d.%d.%d",aIn[0],aIn[1],aIn[2],aIn[3]);
}
/*
 * The text an IPv6 address prints as: lower-case hex groups with no leading
 * zeros, the LONGEST run of zero groups written as `::` (two groups at least,
 * and the FIRST of them when two runs are the same length), and the last four
 * bytes written as a dotted quad for the two IPv4-carrying shapes -- an
 * address that is all zeros but for them, and an `::ffff:` one. zOut holds at
 * least 46 bytes.
 */
static void NetNtop6(const unsigned char *aIn,char *zOut,int nOut)
{
	unsigned int aWord[8];
	int iBest = -1,nBest = 0,iCur = -1,nCur = 0,i,n = 0;
	for( i = 0 ; i < 8 ; ++i ){
		aWord[i] = ((unsigned int)aIn[i*2] << 8) | aIn[i*2+1];
	}
	for( i = 0 ; i < 8 ; ++i ){
		if( aWord[i] == 0 ){
			if( iCur < 0 ){
				iCur = i;
				nCur = 1;
			}else{
				nCur++;
			}
			if( nCur > nBest ){
				iBest = iCur;
				nBest = nCur;
			}
		}else{
			iCur = -1;
			nCur = 0;
		}
	}
	if( nBest < 2 ){
		iBest = -1;
	}
	for( i = 0 ; i < 8 ; ++i ){
		if( iBest >= 0 && i >= iBest && i < iBest + nBest ){
			if( i == iBest ){
				zOut[n++] = ':';
			}
			continue;
		}
		if( i != 0 ){
			zOut[n++] = ':';
		}
		if( i == 6 && iBest == 0
		 && (nBest == 6 || (nBest == 5 && aWord[5] == 0xFFFF)) ){
			NetNtop4(&aIn[12],&zOut[n],nOut - n);
			n += (int)SyStrlen(&zOut[n]);
			break;
		}
		n += (int)SyBufferFormat(&zOut[n],(sxu32)(nOut - n),"%x",aWord[i]);
	}
	if( iBest >= 0 && iBest + nBest == 8 ){
		zOut[n++] = ':';
	}
	zOut[n] = 0;
}
/*
 * string|false inet_pton(string $ip)
 *
 * The packed bytes an address string stands for -- four for IPv4, sixteen for
 * IPv6. php picks the family by LOOKING at the string: a colon anywhere makes
 * it IPv6, and a string with no dot in it is not an address at all. Every
 * refusal is a silent FALSE.
 */
PH7_PRIVATE int PH7_builtin_inet_pton(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	unsigned char aAddr[16];
	const char *zIn;
	int nLen,i,bColon = 0,bDot = 0;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zIn = ph7_value_to_string(apArg[0],&nLen);
	for( i = 0 ; i < nLen ; ++i ){
		if( zIn[i] == ':' ){
			bColon = 1;
		}else if( zIn[i] == '.' ){
			bDot = 1;
		}
	}
	if( bColon ){
		if( !NetPton6(zIn,nLen,aAddr) ){
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		ph7_result_string(pCtx,(const char *)aAddr,16);
		return PH7_OK;
	}
	if( !bDot || !NetPton4(zIn,nLen,aAddr) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	ph7_result_string(pCtx,(const char *)aAddr,4);
	return PH7_OK;
}
/*
 * string|false inet_ntop(string $ip)
 *
 * The address string a packed address prints as. Its LENGTH is what names the
 * family -- four bytes or sixteen -- and any other length is a silent FALSE
 * rather than a diagnostic.
 */
PH7_PRIVATE int PH7_builtin_inet_ntop(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zOut[64];
	const char *zIn;
	int nLen;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zIn = ph7_value_to_string(apArg[0],&nLen);
	zOut[0] = 0;
	if( nLen == 4 ){
		NetNtop4((const unsigned char *)zIn,zOut,(int)sizeof(zOut));
	}else if( nLen == 16 ){
		NetNtop6((const unsigned char *)zIn,zOut,(int)sizeof(zOut));
	}else{
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	ph7_result_string(pCtx,zOut,-1);
	return PH7_OK;
}
/*
 * string|false gethostname()
 *
 * The host's own name, as the OS reports it. php warns and answers false when
 * the call fails, naming the OS code and its text.
 */
PH7_PRIVATE int PH7_builtin_gethostname(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zName[256];
	int iErrno = 0;
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	zName[0] = 0;
	if( PH7_NetHostName(zName,(int)sizeof(zName),&iErrno) != PH7_OK ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"unable to fetch host [%d]: %s",iErrno,PH7_NetStrError(iErrno));
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	ph7_result_string(pCtx,zName,-1);
	return PH7_OK;
}
#endif /*
 * The stream SETTINGS family. Every one of these was a loud
 * `Call to undefined function` — so a program that puts a socket in
 * non-blocking mode, bounds a read with a timeout, or asks whether a stream
 * can be locked before calling flock() did not run at all.
 *
 * The shared preamble: php refuses a non-resource with a TypeError naming the
 * parameter, and an already-closed handle the same way.
 */
static io_private * StreamSettingArgNamed(ph7_context *pCtx,ph7_value *pArg,int iPos,
	const char *zName,int *pRc)
{
	char zGiven[64];
	io_private *pDev;
	*pRc = PH7_OK;
	if( !ph7_value_is_resource(pArg) ){
		*pRc = PH7_VmThrowException(pCtx,"TypeError",
			"%s(): Argument #%d ($%s) must be of type resource, %s given",
			ph7_function_name(pCtx),iPos,zName,VmValueGivenName(pArg,zGiven,sizeof(zGiven)));
		return 0;
	}
	pDev = (io_private *)ph7_value_to_resource(pArg);
	if( IO_PRIVATE_INVALID(pDev) ){
		*pRc = PH7_VmThrowException(pCtx,"TypeError",
			"%s(): Argument #%d ($%s) must be an open stream resource",
			ph7_function_name(pCtx),iPos,zName);
		return 0;
	}
	return pDev;
}
/* The whole settings family names its one handle `$stream`; the copy names two. */
static io_private * StreamSettingArg(ph7_context *pCtx,ph7_value *pArg,int *pRc)
{
	return StreamSettingArgNamed(pCtx,pArg,1,"stream",pRc);
}
/* The same screen, for the filter family in vfs_filter.c. */
PH7_PRIVATE io_private * PH7_StreamHandleArg(ph7_context *pCtx,ph7_value *pArg,int iPos,
	const char *zName,int *pRc)
{
	return StreamSettingArgNamed(pCtx,pArg,iPos,zName,pRc);
}
/* The tcp:// socket behind a handle, or 0 for any other device. */
static ph7_socket * IoPrivateSocket(io_private *pDev)
{
#ifdef PH7_ENABLE_NET
	if( pDev->pStream == &sTCP_Stream && pDev->pHandle ){
		return &((sock_private *)pDev->pHandle)->sock;
	}
	if( PH7_HttpStreamIs(pDev->pStream) && pDev->pHandle ){
		/* An http body is still a socket, and php's stream_select() waits on
		 * that descriptor exactly as it does for a transport stream. */
		return PH7_HttpStreamSocket(pDev->pHandle);
	}
#endif
	SXUNUSED(pDev); /* cc warning when NET is off */
	return 0;
}
#ifdef PH7_ENABLE_NET
/*
 * ext/sockets' two doors onto this device stack, and the close that goes with
 * them. php ties a Socket and an exported stream together in BOTH directions --
 * `socket_export_stream()` twice answers the same handle, and `socket_close()`
 * on an exported socket leaves the stream closed too -- so the extension needs
 * the descriptor behind a stream, a stream around a descriptor, and a close
 * that runs the device's own teardown rather than the raw closesocket().
 */
PH7_PRIVATE int PH7_StreamSocketHandle(io_private *pDev,ph7_socket *pOut)
{
	ph7_socket *pSock;
	if( pDev == 0 || IO_PRIVATE_INVALID(pDev) ){
		return 0;
	}
	pSock = IoPrivateSocket(PH7_StreamUnwrap(pDev));
	if( pSock == 0 || *pSock == PH7_NET_INVALID_SOCKET ){
		return 0;
	}
	*pOut = *pSock;
	return 1;
}
PH7_PRIVATE io_private * PH7_StreamWrapSocket(ph7_context *pCtx,ph7_socket sock,int bDgram,
	const char *zLabel,const char *zUri)
{
	io_private *pDev = SockWrapSocket(pCtx,sock,bDgram,zUri,
		zUri ? (int)SyStrlen(zUri) : 0);
	if( pDev ){
		((sock_private *)pDev->pHandle)->zLabel = zLabel;
	}
	return pDev;
}
/*
 * The close socket_close() runs on a socket it had exported: the device's own
 * teardown (which closes the descriptor) followed by the same closed-marking
 * fclose() does, so every ph7_value still naming the handle reports it shut
 * rather than reading a freed device.
 */
PH7_PRIVATE void PH7_StreamCloseExported(io_private *pDev)
{
	if( pDev == 0 || IO_PRIVATE_INVALID(pDev) || pDev->pStream == 0 ){
		return;
	}
	PH7_StreamFilterReleaseChains(pDev);
	PH7_StreamCloseHandle(pDev->pStream,pDev->pHandle);
	MarkIOPrivateClosed(pDev);
}
#endif /* PH7_ENABLE_NET */
/*
 * bool stream_set_blocking(resource $stream, bool $enable)
 *
 * php sets the mode AT the descriptor and answers TRUE either way; a stream
 * with no descriptor — a memory buffer, a data:// payload — keeps reporting
 * itself blocked, which is why the flag is only recorded when it took. On
 * Windows php's plain-files device has no O_NONBLOCK to set, so every such
 * stream (a file, a pipe, php://stdin) answers FALSE there.
 */
/*
 * php's set_option for a userland stream: streamWrapper::stream_set_option($option,
 * $arg1, $arg2) with php's option number (1 blocking, 2 read buffer, 3 write
 * buffer, 4 read timeout) and its two values -- $arg2 NULL for the blocking mode.
 * A truthy answer is success, and anything else (a throw included) is failure; a
 * class without the method is php's `is not implemented!` warning. Answers 0 or
 * -1, or -2 when the handle is not a userland stream -- php never falls back to
 * its own handling for one, so the read buffer stays whatever the wrapper says.
 */
static int UwrapSetOptionOn(const ph7_io_stream *pStream,void *pHandle,int iOption,
	ph7_int64 iArg1,ph7_int64 iArg2,int bArg2Null)
{
	uwrap_handle *pH;
	ph7_value aArg[3];
	ph7_value *apArg[3];
	ph7_value sRet;
	int i,rc;
	if( pHandle == 0 || !IoPrivateIsUwrap(pStream) ){
		return -2;
	}
	pH = (uwrap_handle *)pHandle;
	if( pH->pObj == 0 ){
		return -1;
	}
	if( UwrapMethod(pH->pObj->pClass,"stream_set_option") == 0 ){
		UwrapWarn(pH,"%z::stream_set_option is not implemented!",&pH->pObj->pClass->sDisp);
		return -1;
	}
	for( i = 0 ; i < 3 ; i++ ){
		PH7_MemObjInit(pH->pVm,&aArg[i]);
		apArg[i] = &aArg[i];
	}
	ph7_value_int(&aArg[0],iOption);
	ph7_value_int64(&aArg[1],iArg1);
	if( !bArg2Null ){
		ph7_value_int64(&aArg[2],iArg2);
	}
	PH7_MemObjInit(pH->pVm,&sRet);
	rc = UwrapCall(pH,"stream_set_option",3,apArg,&sRet);
	if( rc == 0 && !ph7_value_to_bool(&sRet) ){
		rc = -1;
	}
	for( i = 0 ; i < 3 ; i++ ){
		PH7_MemObjRelease(&aArg[i]);
	}
	PH7_MemObjRelease(&sRet);
	return rc == 0 ? 0 : -1;
}
static int UwrapSetOption(io_private *pDev,int iOption,ph7_int64 iArg1,ph7_int64 iArg2,int bArg2Null)
{
	return UwrapSetOptionOn(pDev->pStream,pDev->pHandle,iOption,iArg1,iArg2,bArg2Null);
}
#ifdef __WINNT__
#define PHL_C_BUFSIZ 512   /* the C library's BUFSIZ, which php hands along */
#else
#define PHL_C_BUFSIZ 8192
#endif
/*
 * php's read/write buffer setters: a size of 0 asks for no buffering with the C
 * library's BUFSIZ beside it, anything else for a full buffer of that size.
 */
static int UwrapSetBufferOption(io_private *pDev,int iOption,ph7_int64 nSize)
{
	return nSize == 0 ? UwrapSetOption(pDev,iOption,0/*NONE*/,PHL_C_BUFSIZ,0)
		: UwrapSetOption(pDev,iOption,2/*FULL*/,nSize,0);
}
/*
 * Read what an include -- or parse_ini_file(), highlight_file(),
 * php_strip_whitespace(), which open the same way -- is about to compile.
 *
 * php hands the opened stream to the engine (php_stream_open_for_zend_ex), and a
 * userland wrapper sees all of it: the read buffer is switched off first
 * (stream_set_option(2, 0, BUFSIZ)), the engine asks the stream's size
 * (stream_stat()), and with a size it reads exactly that much -- a stat that says 5
 * compiles the first five bytes, whatever follows -- and without one it reads until
 * a read answers nothing. Either method missing is php's `is not implemented!`
 * warning, under the construct's name. Every other stream is read whole.
 */
PH7_PRIVATE void PH7_StreamForZend(void *pHandle,const ph7_io_stream *pStream)
{
	if( pHandle != 0 && IoPrivateIsUwrap(pStream) ){
		/* php_stream_open_for_zend_ex(): "Disable buffering to avoid double
		 * buffering between PHP and Zend streams" -- done to every stream it
		 * opens, the one a repeated include_once closes unread included. */
		(void)UwrapSetOptionOn(pStream,pHandle,2/*READ_BUFFER*/,0/*NONE*/,PHL_C_BUFSIZ,0);
	}
}
PH7_PRIVATE sxi32 PH7_StreamReadForInclude(void *pHandle,const ph7_io_stream *pStream,SyBlob *pOut)
{
	ph7_int64 aVal[13];
	ph7_int64 nSize = 0;
	ph7_int64 nRead = 0;
	char zBuf[8192];
	if( !IoPrivateIsUwrap(pStream) || pHandle == 0 ){
		return PH7_StreamReadWholeFile(pHandle,pStream,pOut);
	}
	PH7_StreamForZend(pHandle,pStream);
	if( UwrapStreamStat(pStream,pHandle,aVal) == 0 && aVal[7] > 0 ){
		nSize = aVal[7];
	}
	if( PH7_CALLBACK_UNWOUND(((uwrap_handle *)pHandle)->pVm->nBoundaryRc) ){
		/* stream_stat() threw: php's exception is pending, so no stream_read() is
		 * called and the include fails with it */
		return -1;
	}
	for(;;){
		if( nSize > 0 && (ph7_int64)SyBlobLength(pOut) >= nSize ){
			break;
		}
		nRead = pStream->xRead(pHandle,zBuf,sizeof(zBuf));
		if( nRead < 1 ){
			break;
		}
		if( nSize > 0 && nRead > nSize - (ph7_int64)SyBlobLength(pOut) ){
			nRead = nSize - (ph7_int64)SyBlobLength(pOut);
		}
		if( SyBlobAppend(pOut,zBuf,(sxu32)nRead) != SXRET_OK ){
			break;
		}
	}
	return (SyBlobLength(pOut) > 0 || nRead == 0) ? SXRET_OK : -1;
}
PH7_PRIVATE int PH7_builtin_stream_set_blocking(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	io_private *pDev;
	int rc,bEnable,fd;
	ph7_socket *pSock;
	if( nArg < 2 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pDev = StreamSettingArg(pCtx,apArg[0],&rc);
	if( pDev == 0 ){
		return rc;
	}
	bEnable = ph7_value_to_bool(apArg[1]);
	rc = UwrapSetOption(pDev,1/*BLOCKING*/,bEnable ? 1 : 0,0,1);
	if( rc != -2 ){
		ph7_result_bool(pCtx,rc == 0);
		return PH7_OK;
	}
	pSock = IoPrivateSocket(pDev);
	if( pSock ){
#ifdef PH7_ENABLE_NET
		if( *pSock == PH7_NET_INVALID_SOCKET ){
			/* No socket to set the mode on: php's own answer is FALSE, which is
			 * the one place this family reports a setting that did not take. */
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		PH7_NetSetBlocking(*pSock,bEnable);
#endif
		pDev->bNonBlock = (sxu8)(bEnable ? 0 : 1);
	}else{
#ifdef __WINNT__
		if( PH7_StreamIsPlainDevice(pDev) ){
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
#endif
		fd = PH7_StreamPosixFd(pDev);
		if( fd >= 0 ){
#ifndef __WINNT__
			int iFlags = fcntl(fd,F_GETFL,0);
			if( iFlags >= 0 ){
				if( bEnable ){
					iFlags &= ~O_NONBLOCK;
				}else{
					iFlags |= O_NONBLOCK;
				}
				if( fcntl(fd,F_SETFL,iFlags) == 0 ){
					pDev->bNonBlock = (sxu8)(bEnable ? 0 : 1);
				}
			}
#endif
		}
	}
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/*
 * bool stream_set_timeout(resource $stream, int $seconds, int $microseconds = 0)
 *
 * php answers TRUE only for a stream whose transport HAS a timeout — a socket —
 * and FALSE for every file, pipe and memory buffer, because there is nothing
 * to wait on. Silently accepting it for a file would tell a caller its read is
 * bounded when it is not.
 */
PH7_PRIVATE int PH7_builtin_stream_set_timeout(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	io_private *pDev;
	ph7_socket *pSock;
	int rc;
	if( nArg < 2 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pDev = StreamSettingArg(pCtx,apArg[0],&rc);
	if( pDev == 0 ){
		return rc;
	}
	{
		/* php folds whole seconds out of the microseconds (C division, so the
		 * signs carry) and hands a userland wrapper both halves. */
		ph7_int64 iSec = ph7_value_to_int64(apArg[1]);
		ph7_int64 iUsec = 0;
		if( nArg > 2 ){
			ph7_int64 iMicro = ph7_value_to_int64(apArg[2]);
			iUsec = iMicro % 1000000;
			iSec += iMicro / 1000000;
		}
		rc = UwrapSetOption(pDev,4/*READ_TIMEOUT*/,iSec,iUsec,0);
		if( rc != -2 ){
			ph7_result_bool(pCtx,rc == 0);
			return PH7_OK;
		}
	}
	pSock = IoPrivateSocket(pDev);
	if( pSock == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
#ifdef PH7_ENABLE_NET
	{
		ph7_int64 iSec = ph7_value_to_int64(apArg[1]);
		ph7_int64 iUsec = nArg > 2 ? ph7_value_to_int64(apArg[2]) : 0;
		if( iSec < 0 ){
			iSec = 0;
		}
		if( iUsec < 0 ){
			iUsec = 0;
		}
		PH7_NetSetRwTimeout(*pSock,iSec,iUsec);
		/* An expired read answers FALSE and says so through the metadata;
		 * without the armed flag it is indistinguishable from a non-blocking
		 * one, which answers "". */
		pDev->bHasTimeout = 1;
		pDev->bTimedOut = 0;
	}
#endif
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/*
 * int stream_set_chunk_size(resource $stream, int $size)
 *
 * Answers the PREVIOUS size, which is what makes the setting restorable, and
 * refuses a non-positive one the way php does.
 */
PH7_PRIVATE int PH7_builtin_stream_set_chunk_size(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	io_private *pDev;
	ph7_int64 nSize;
	int rc;
	if( nArg < 2 ){
		ph7_result_int(pCtx,-1);
		return PH7_OK;
	}
	pDev = StreamSettingArg(pCtx,apArg[0],&rc);
	if( pDev == 0 ){
		return rc;
	}
	nSize = ph7_value_to_int64(apArg[1]);
	if( nSize < 1 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"stream_set_chunk_size(): Argument #2 ($size) must be greater than 0");
	}
	if( nSize > (ph7_int64)SXI32_HIGH ){
		/* php's own ceiling: the size is an int on its side, and storing a
		 * larger one made the NEXT call report a size no caller ever set. */
		return PH7_VmThrowException(pCtx,"ValueError",
			"stream_set_chunk_size(): Argument #2 ($size) is too large");
	}
	ph7_result_int64(pCtx,(ph7_int64)pDev->nChunk);
	pDev->nChunk = (sxu32)nSize;
	if( pDev->pHandle != 0 && IoPrivateIsUwrap(pDev->pStream) ){
		((uwrap_handle *)pDev->pHandle)->nWriteChunk = (sxu32)nSize;
	}
	return PH7_OK;
}
/*
 * int stream_set_read_buffer(resource $stream, int $size)
 * int stream_set_write_buffer(resource $stream, int $size)  [set_file_buffer]
 *
 * php's stream layer has no stdio buffer left to hand these to: the read side
 * answers 0 (accepted) and the write side -1 (unsupported), for every stream
 * and every size. Both are still validated arguments, so a bad handle is the
 * same TypeError the rest of the family raises.
 */
PH7_PRIVATE int PH7_builtin_stream_set_read_buffer(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	io_private *pDev;
	int rc = PH7_OK;
	if( nArg < 2 ){
		ph7_result_int(pCtx,-1);
		return PH7_OK;
	}
	if( (pDev = StreamSettingArg(pCtx,apArg[0],&rc)) == 0 ){
		return rc;
	}
	rc = UwrapSetBufferOption(pDev,2/*READ_BUFFER*/,ph7_value_to_int64(apArg[1]));
	if( rc != -2 ){
		ph7_result_int(pCtx,rc);
		return PH7_OK;
	}
	ph7_result_int(pCtx,0);
	return PH7_OK;
}
PH7_PRIVATE int PH7_builtin_stream_set_write_buffer(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	io_private *pDev;
	int rc = PH7_OK;
	if( nArg < 2 ){
		ph7_result_int(pCtx,-1);
		return PH7_OK;
	}
	if( (pDev = StreamSettingArg(pCtx,apArg[0],&rc)) == 0 ){
		return rc;
	}
	rc = UwrapSetBufferOption(pDev,3/*WRITE_BUFFER*/,ph7_value_to_int64(apArg[1]));
	if( rc != -2 ){
		ph7_result_int(pCtx,rc);
		return PH7_OK;
	}
	ph7_result_int(pCtx,-1);
	return PH7_OK;
}
/*
 * int|false stream_copy_to_stream(resource $from, resource $to,
 *                                 ?int $length = null, int $offset = 0)
 *
 * The everyday way to move bytes between two open streams, and a loud
 * `Call to undefined function` here until now — so the workaround was
 * `fwrite($to, stream_get_contents($from))`, which reads the WHOLE source into
 * memory first. A NULL or negative $length is "the rest"; a POSITIVE $offset
 * seeks the source first and is php's only failure shape short of a broken
 * write.
 */
PH7_PRIVATE int PH7_builtin_stream_copy_to_stream(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	io_private *pFrom,*pTo;
	ph7_int64 nWant = -1,nOfft = 0,nTotal = 0;
	char zBuf[8192];
	int rc;
	if( nArg < 2 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pFrom = StreamSettingArgNamed(pCtx,apArg[0],1,"from",&rc);
	if( pFrom == 0 ){
		return rc;
	}
	pTo = StreamSettingArgNamed(pCtx,apArg[1],2,"to",&rc);
	if( pTo == 0 ){
		return rc;
	}
	if( pFrom->pStream == 0 || pFrom->pStream->xRead == 0
	 || pTo->pStream == 0 || pTo->pStream->xWrite == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nArg > 2 && !ph7_value_is_null(apArg[2]) ){
		nWant = ph7_value_to_int64(apArg[2]);
	}
	if( nArg > 3 ){
		nOfft = ph7_value_to_int64(apArg[3]);
	}
	if( nOfft > 0 ){
		/* php seeks the SOURCE and gives up loudly when it cannot: a pipe has
		 * no position to move to, and silently copying from wherever it
		 * happens to be would answer for a different slice of the stream. */
		if( pFrom->pStream->xSeek == 0
		 || pFrom->pStream->xSeek(pFrom->pHandle,nOfft,0/*SEEK_SET*/) != PH7_OK ){
			if( pFrom->pStream->xSeek == 0 ){
				ph7_context_throw_error(pCtx,PH7_CTX_WARNING,
					"stream_copy_to_stream(): Stream does not support seeking");
			}
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
				"stream_copy_to_stream(): Failed to seek to position %qd in the stream",nOfft);
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		ResetIOPrivate(pFrom);
		StreamSeekLanded(pFrom,nOfft,0/*SEEK_SET*/);
	}
	if( nWant == 0 ){
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
#ifdef __WINNT__
	/* An unfiltered plain-file source goes through php's memory-mapped copy,
	 * whose Windows view at the end of the file is a failure: see
	 * PH7_WinFileMapsEmptyView(). */
	if( pFrom->pStream == &sWinFileStream && pFrom->pReadFilters == 0 && pFrom->pWriteFilters == 0
	 && PH7_WinFileMapsEmptyView(pFrom->pHandle,SyBlobLength(&pFrom->sBuffer) > pFrom->nOfft
			? (ph7_int64)(SyBlobLength(&pFrom->sBuffer) - pFrom->nOfft) : 0) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
#endif
	/* The destination may be sitting past its own read-ahead; the write has to
	 * land where the SCRIPT is, the rule fwrite() follows. */
	StreamSeekBackForWrite(pTo);
	for(;;){
		ph7_int64 nAsk = (ph7_int64)sizeof(zBuf);
		ph7_int64 nRead,nWr;
		if( nWant > 0 && nWant - nTotal < nAsk ){
			nAsk = nWant - nTotal;
		}
		if( nAsk < 1 ){
			break;
		}
		nRead = PH7_StreamRead(pFrom,zBuf,nAsk);
		if( nRead < 0 ){
			/* a read that FAILED -- the device, a read filter's refusal, a userland
			 * stream_read() -- is php's FAILURE, whatever was copied first */
			if( pFrom->iLastReadErr != 0 ){
				StreamReportReadFailure(pCtx,pFrom);
			}
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		if( nRead < 1 ){
			break;
		}
		nWr = PH7_StreamWrite(pTo,(const void *)zBuf,nRead);
		if( nWr < 0 ){
			SockReportWriteFailure(pCtx,pTo,(int)nRead);
			break;
		}
		nTotal += nWr;
		if( nWr < nRead ){
			break;
		}
	}
	ph7_result_int64(pCtx,nTotal);
	return PH7_OK;
}
/*
 * int|false stream_select(?array &$read, ?array &$write, ?array &$except,
 *                         ?int $seconds, ?int $microseconds = null)
 *
 * The name that makes a program WAIT on several streams at once, and the reason
 * the settings family that shipped beside it had nothing to wait with: a
 * non-blocking read tells you a stream is not ready, and only this tells you
 * WHEN it becomes ready. It is what a proc_open() pipe pump, a socket server
 * loop and every event loop written in php is built on, and it was a loud
 * `Call to undefined function`.
 *
 * php's own shape, and the parts of it a re-derivation misses: the arrays are
 * REWRITTEN in place to hold only the ready entries, under their original keys;
 * a stream that cannot be represented as a descriptor is a warning naming its
 * TYPE, not a failure; nothing selectable at all is an Error rather than 0; and
 * a stream whose own read buffer still holds bytes is answered READY without
 * asking the OS at all — which is the difference between a loop that drains a
 * buffered handle and one that waits forever for data it has already read.
 */
#if !defined(__WINNT__) || defined(PH7_ENABLE_NET)
#define STREAM_SELECT_OK 1
#ifdef __UNIXES__
#include <sys/select.h>
#include <sys/time.h>
#endif
#endif
#define SEL_READ   0
#define SEL_WRITE  1
#define SEL_EXCEPT 2
/* What one walk over an argument is for. The order matters: php COUNTS the
 * already-buffered readable handles before it waits, and only rewrites the
 * arrays once it knows which answer it is giving. */
#define SELM_COLLECT  0 /* put every representable handle in its fd_set */
#define SELM_BUFFERED 1 /* keep the handles whose own buffer still holds bytes */
#define SELM_READY    2 /* keep the handles select() reported */
#define SELM_CLEAR    3 /* keep nothing: php empties the sets it is not answering */
typedef struct stream_select_ctx stream_select_ctx;
struct stream_select_ctx
{
	ph7_context *pCtx;
#ifdef STREAM_SELECT_OK
	fd_set aSet[3];    /* read / write / except, as select() takes them */
#endif
	int iMaxFd;
	int nSelectable;   /* entries that could be represented at all */
	int iWhich;        /* the set being walked (SEL_*) */
	int iMode;         /* SELM_*: what this walk is FOR */
	int nReady;
	int bBadEntry;     /* an entry that is not a stream at all */
	int bBadClosed;    /* ... and whether it was a CLOSED one (php words the two apart) */
	ph7_value *pOut;   /* the rebuilt array, while harvesting */
	SySet aEnt;        /* the descriptor each entry of the array being walked resolved to
	                    * (stream_select_ent), worked out BEFORE the walk that uses them */
	sxu32 iEnt;        /* that walk's position in aEnt */
	sxi32 rcThrow;     /* a stream_cast() that threw ends the call with this status */
	int bThrew;
};
typedef struct stream_select_ent stream_select_ent;
struct stream_select_ent
{
	io_private *pDev;  /* the entry's stream, 0 for one that is not an open stream */
	ph7_int64 h;       /* its descriptor, or -1 */
};
/*
 * What a select can WAIT on for this handle: the POSIX descriptor, or the
 * SOCKET, which is the only waitable thing a stream carries on Windows (the
 * file devices hold a HANDLE there, and select() cannot take one — a recorded
 * platform difference). Answers -1 for a device with neither: a memory
 * buffer, a data:// payload, a userland wrapper.
 */
static ph7_int64 IoPrivateSelectHandle(io_private *pDev)
{
	int fd;
#ifdef PH7_ENABLE_NET
	ph7_socket *pSock = IoPrivateSocket(pDev);
	if( pSock ){
		return *pSock == PH7_NET_INVALID_SOCKET ? -1 : (ph7_int64)*pSock;
	}
#endif
	fd = PH7_StreamPosixFd(pDev);
	return fd < 0 ? -1 : (ph7_int64)fd;
}
/*
 * The descriptor select() waits on for one stream, the way php_stream_cast()
 * finds it -- and with its warning when there is none, which php raises on BOTH
 * of its walks: building the sets, and reading them back after the wait.
 *
 * A userland wrapper has no descriptor of its own: php asks its
 * stream_cast(STREAM_CAST_FOR_SELECT) for a stream that has one, and that answer
 * is cast in turn (its own warning first, then the wrapper's). A falsy answer is
 * no descriptor; one that is not a stream resource is php's TypeError; the stream
 * itself is php's `must not return itself`; a class without the method is php's
 * `is not implemented!`. Answers -2 when the call must stop (a throw, the
 * TypeError) with pSel->rcThrow set.
 */
static ph7_int64 StreamSelectResolve(stream_select_ctx *pSel,io_private *pDev,int nDepth);
static ph7_int64 UwrapSelectCast(stream_select_ctx *pSel,io_private *pDev,int nDepth)
{
	uwrap_handle *pH = (uwrap_handle *)pDev->pHandle;
	ph7_class_method *pMeth;
	ph7_value sAs,sRet;
	ph7_value *apArg[1];
	ph7_int64 h = -1;
	sxi32 rc;
	if( pH->pObj == 0 ){
		return -1;
	}
	if( pH->pVm->pHeldExc ){
		/* php's zend_call_function() runs nothing while an exception is pending
		 * (the TypeError an earlier cast left, below): the call "succeeds" with no
		 * answer, which is no stream and no warning of its own -- the second walk
		 * after such a cast never reaches the wrapper. */
		return -1;
	}
	pMeth = UwrapMethod(pH->pObj->pClass,"stream_cast");
	if( pMeth == 0 ){
		ph7_context_throw_error_format(pSel->pCtx,PH7_CTX_WARNING,
			"%z::stream_cast is not implemented!",&pH->pObj->pClass->sDisp);
		return -1;
	}
	PH7_MemObjInit(pH->pVm,&sAs);
	PH7_MemObjInit(pH->pVm,&sRet);
	ph7_value_int(&sAs,3/*STREAM_CAST_FOR_SELECT*/);
	apArg[0] = &sAs;
	pH->nBusy++;
	rc = UwrapInvoke(pH->pVm,pH->pObj,pMeth,"stream_cast",&sRet,1,apArg,pH->bInclude);
	pH->nBusy--;
	if( PH7_CALLBACK_UNWOUND(rc) ){
		pSel->rcThrow = rc;
		pSel->bThrew = 1;
		h = -2;
	}else if( !ph7_value_is_resource(&sRet) && !ph7_value_to_bool(&sRet) ){
		/* (the resource test comes first: ph7_value_to_bool() converts in place) */
		h = -1;
	}else{
		io_private *pInner = ph7_value_is_resource(&sRet) ? (io_private *)ph7_value_to_resource(&sRet) : 0;
		VmNativeCall *pNat = (pInner == 0 || IO_PRIVATE_INVALID(pInner)) ? PH7_VmHoldingCall(pH->pVm) : 0;
		if( pNat ){
			/* php_stream_from_zval_no_verify raises its TypeError and the cast goes
			 * on: the answer is no stream, with the wrapper's own warning, and the
			 * Error stays PENDING while stream_select() finishes -- its refusal of
			 * the then-empty arrays takes it as $previous. */
			ph7_vm *pVm = pH->pVm;
			ph7_class_instance *pExc,*pExcIn = pVm->pFencedExc;
			sxu32 nFenceIn = pVm->nThrowFence;
			sxi32 nBrcIn = pVm->nBoundaryRc;
			pVm->pFencedExc = 0;
			pVm->nThrowFence = SySetUsed(&pVm->aException) + 1;
			PH7_VmThrowException(pSel->pCtx,"TypeError",
				"%s(): supplied %s is not a valid stream resource",ph7_function_name(pSel->pCtx),
				pInner == 0 ? "argument" : "resource");
			pVm->nThrowFence = nFenceIn;
			pExc = pVm->pFencedExc;
			pVm->pFencedExc = pExcIn;
			pVm->nBoundaryRc = nBrcIn;
			pSel->pCtx->nThrowRc = 0;
			if( pExc ){
				PH7_VmHoldException(pVm,pNat,pExc);
			}
			ph7_context_throw_error_format(pSel->pCtx,PH7_CTX_WARNING,
				"%z::stream_cast must return a stream resource",&pH->pObj->pClass->sDisp);
		}else if( pInner == 0 || IO_PRIVATE_INVALID(pInner) ){
			pSel->rcThrow = PH7_VmThrowException(pSel->pCtx,"TypeError",
				"%s(): supplied %s is not a valid stream resource",ph7_function_name(pSel->pCtx),
				pInner == 0 ? "argument" : "resource");
			pSel->bThrew = 1;
			h = -2;
		}else if( pInner == pDev ){
			ph7_context_throw_error_format(pSel->pCtx,PH7_CTX_WARNING,
				"%z::stream_cast must not return itself",&pH->pObj->pClass->sDisp);
		}else if( nDepth < 8 ){
			h = StreamSelectResolve(pSel,pInner,nDepth + 1);
		}
	}
	PH7_MemObjRelease(&sAs);
	PH7_MemObjRelease(&sRet);
	return h;
}
static ph7_int64 StreamSelectResolve(stream_select_ctx *pSel,io_private *pDev,int nDepth)
{
	ph7_int64 h;
	if( pDev->pHandle != 0 && IoPrivateIsUwrap(pDev->pStream) ){
		h = UwrapSelectCast(pSel,pDev,nDepth);
		if( h == -2 ){
			return -2;
		}
	}else{
		h = IoPrivateSelectHandle(pDev);
	}
	if( h < 0 ){
		const char *zWrapper,*zLabel;
		IoPrivateStreamLabels(pDev,&zWrapper,&zLabel);
		ph7_context_throw_error_format(pSel->pCtx,PH7_CTX_WARNING,
			"Cannot represent a stream of type %s as a select()able descriptor",zLabel);
	}
	return h;
}
/* Collect the entries of one argument, in order, running nothing. */
static int StreamSelectGather(ph7_value *pKey,ph7_value *pValue,void *pUserData)
{
	stream_select_ctx *pSel = (stream_select_ctx *)pUserData;
	stream_select_ent sEnt;
	SXUNUSED(pKey);
	sEnt.pDev = 0;
	sEnt.h = -1;
	if( ph7_value_is_resource(pValue) ){
		io_private *pDev = (io_private *)ph7_value_to_resource(pValue);
		if( !IO_PRIVATE_INVALID(pDev) ){
			sEnt.pDev = pDev;
		}
	}
	SySetPut(&pSel->aEnt,(const void *)&sEnt);
	return PH7_OK;
}
/* Bytes this handle has already pulled off the device and not yet handed over. */
static sxu32 IoPrivateUnread(io_private *pDev)
{
	return StreamAheadBytes(pDev);
}
static void StreamSelectAdd(stream_select_ctx *pSel,ph7_int64 h)
{
#ifdef STREAM_SELECT_OK
#ifdef __WINNT__
	/* A Windows fd_set is an ARRAY of sockets, so what bounds it is how many
	 * are in it already rather than the value of this one. */
	if( pSel->aSet[pSel->iWhich].fd_count >= FD_SETSIZE ){
		return;
	}
	FD_SET((SOCKET)h,&pSel->aSet[pSel->iWhich]);
#else
	if( h < 0 || h >= (ph7_int64)FD_SETSIZE ){
		/* php ignores a descriptor an fd_set cannot hold (its own
		 * PHP_SAFE_FD_SET); writing past one corrupts the stack. */
		return;
	}
	FD_SET((int)h,&pSel->aSet[pSel->iWhich]);
#endif
	if( h > (ph7_int64)pSel->iMaxFd ){
		pSel->iMaxFd = (int)h;
	}
#else
	SXUNUSED(pSel);
	SXUNUSED(h);
#endif
}
static int StreamSelectIsSet(stream_select_ctx *pSel,ph7_int64 h)
{
#ifdef STREAM_SELECT_OK
#ifdef __WINNT__
	return FD_ISSET((SOCKET)h,&pSel->aSet[pSel->iWhich]) ? 1 : 0;
#else
	if( h < 0 || h >= (ph7_int64)FD_SETSIZE ){
		return 0;
	}
	return FD_ISSET((int)h,&pSel->aSet[pSel->iWhich]) ? 1 : 0;
#endif
#else
	SXUNUSED(pSel);
	SXUNUSED(h);
	return 0;
#endif
}
/*
 * One entry of one array: collected on the way in, harvested on the way out.
 * php never stops for an entry it cannot use — the diagnostics are remembered
 * and raised once the whole set is known, because whether the array held
 * ANYTHING selectable decides which of them php raises.
 */
static int StreamSelectWalk(ph7_value *pKey,ph7_value *pValue,void *pUserData)
{
	stream_select_ctx *pSel = (stream_select_ctx *)pUserData;
	io_private *pDev;
	ph7_int64 h;
	pSel->iEnt++;
	if( !ph7_value_is_resource(pValue) ){
		pSel->bBadEntry = 1;
		/* php words a value that is not a resource apart from a resource that is
		 * no longer open, and raises one per bad entry — so the LAST one seen is
		 * the message that reaches the caller. */
		pSel->bBadClosed = 0;
		return PH7_OK;
	}
	pDev = (io_private *)ph7_value_to_resource(pValue);
	if( IO_PRIVATE_INVALID(pDev) ){
		pSel->bBadEntry = pSel->bBadClosed = 1;
		return PH7_OK;
	}
	if( pSel->iMode == SELM_BUFFERED ){
		/* Deliberately BEFORE the descriptor lookup: php's shortcut lets a
		 * readable stream with no descriptor at all take part (a userland
		 * wrapper a line read has filled the buffer of), and answering 0 for one
		 * would sleep out the whole timeout over bytes the script already has. */
		if( IoPrivateUnread(pDev) > 0 ){
			if( pSel->pOut ){
				ph7_array_add_elem(pSel->pOut,pKey,pValue);
			}
			pSel->nReady++;
		}
		return PH7_OK;
	}
	h = -1;
	if( pSel->iMode == SELM_COLLECT || pSel->iMode == SELM_READY ){
		/* worked out (and warned about) before this walk -- see StreamSelectEach */
		stream_select_ent *pEnt = (stream_select_ent *)SySetAt(&pSel->aEnt,pSel->iEnt - 1);
		if( pEnt && pEnt->pDev == pDev ){
			h = pEnt->h;
		}
	}
	if( h < 0 ){
		return PH7_OK;
	}
	if( pSel->iMode == SELM_COLLECT ){
		pSel->nSelectable++;
		StreamSelectAdd(pSel,h);
		return PH7_OK;
	}
	if( pSel->iMode == SELM_READY && StreamSelectIsSet(pSel,h) ){
		if( pSel->pOut ){
			ph7_array_add_elem(pSel->pOut,pKey,pValue);
		}
		pSel->nReady++;
	}
	return PH7_OK;
}
/* The wait itself, over the pair the caller's numbers were normalised into. */
static int StreamSelectWait(stream_select_ctx *pSel,ph7_int64 iSec,ph7_int64 iUsec,int bBlock,
	int *pErrno)
{
#ifdef STREAM_SELECT_OK
	struct timeval tv,*pTv = 0;
	int rc;
	if( !bBlock ){
		tv.tv_sec = (long)iSec;
		tv.tv_usec = (long)iUsec;
		pTv = &tv;
	}
	rc = select(pSel->iMaxFd + 1,&pSel->aSet[SEL_READ],&pSel->aSet[SEL_WRITE],
		&pSel->aSet[SEL_EXCEPT],pTv);
	if( rc < 0 && pErrno ){
#ifdef __WINNT__
		*pErrno = WSAGetLastError();
#else
		*pErrno = errno;
#endif
	}
	return rc;
#else
	/* No select() to call: a Windows build with no socket layer. */
	SXUNUSED(pSel);
	SXUNUSED(iSec);
	SXUNUSED(iUsec);
	SXUNUSED(bBlock);
	if( pErrno ){ *pErrno = 0; }
	return -1;
#endif
}
/* Walk one of the three arguments, if it IS one. */
static void StreamSelectEach(stream_select_ctx *pSel,ph7_value **apArg,int nArg,int iArg,int iWhich,
	int iMode)
{
	if( iArg >= nArg || apArg[iArg] == 0 || !ph7_value_is_array(apArg[iArg]) ){
		return;
	}
	if( pSel->bThrew ){
		return;
	}
	pSel->iWhich = iWhich;
	pSel->iMode = iMode;
	SySetReset(&pSel->aEnt);
	pSel->iEnt = 0;
	if( iMode == SELM_COLLECT || iMode == SELM_READY ){
		/* The descriptors are worked out first, outside the walk: a userland
		 * wrapper's stream_cast() is php code, and php code must not run while
		 * this engine walks an array or builds the one it answers. */
		sxu32 i;
		ph7_array_walk(apArg[iArg],StreamSelectGather,pSel);
		for( i = 0 ; i < SySetUsed(&pSel->aEnt) ; i++ ){
			stream_select_ent *pEnt = (stream_select_ent *)SySetAt(&pSel->aEnt,i);
			if( pEnt->pDev == 0 ){
				continue;
			}
			if( IO_PRIVATE_INVALID(pEnt->pDev) ){
				pEnt->pDev = 0;   /* closed meanwhile, by a cast before it */
				continue;
			}
			pEnt->h = StreamSelectResolve(pSel,pEnt->pDev,0);
			if( pEnt->h == -2 ){
				return;
			}
		}
	}
	ph7_array_walk(apArg[iArg],StreamSelectWalk,pSel);
}
/* Rebuild one argument from the entries that came back ready. php REPLACES the
 * array either way, so a set with nothing ready comes back empty. */
static int StreamSelectStore(stream_select_ctx *pSel,ph7_value **apArg,int nArg,int iArg,int iWhich,
	int iMode)
{
	if( iArg >= nArg || apArg[iArg] == 0 || !ph7_value_is_array(apArg[iArg]) ){
		return PH7_OK;
	}
	pSel->pOut = ph7_context_new_array(pSel->pCtx);
	if( pSel->pOut == 0 ){
		/* Leaving the caller's array alone would answer that every entry is
		 * ready, which is the one wrong answer this function must not give. */
		return PH7_ContextMemoryError(pSel->pCtx);
	}
	StreamSelectEach(pSel,apArg,nArg,iArg,iWhich,iMode);
	PH7_VmStoreArgByRef(pSel->pCtx->pVm,apArg[iArg],pSel->pOut);
	pSel->pOut = 0;
	return PH7_OK;
}
/* stream_select()'s body, over a context the entry point owns (and releases). */
static int StreamSelectRun(stream_select_ctx *pSel,ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_int64 iSec = 0,iUsec = 0;
	int bBlock = 1,iErrno = 0,rc,i;
#ifdef STREAM_SELECT_OK
	for( i = 0 ; i < 3 ; i++ ){
		FD_ZERO(&pSel->aSet[i]);
	}
#endif
	StreamSelectEach(pSel,apArg,nArg,0,SEL_READ,SELM_COLLECT);
	StreamSelectEach(pSel,apArg,nArg,1,SEL_WRITE,SELM_COLLECT);
	StreamSelectEach(pSel,apArg,nArg,2,SEL_EXCEPT,SELM_COLLECT);
	if( pSel->bThrew ){
		/* a stream_cast() threw, or answered what is not a stream */
		return pSel->rcThrow;
	}
	if( pSel->nSelectable < 1 ){
		/* php's own wording, and it carries no function name. It is the answer
		 * for three NULLs, for empty arrays, and for arrays holding nothing
		 * this engine can wait on — the caller asked to wait for nothing. */
		return PH7_VmThrowException(pCtx,"ValueError","No stream arrays were passed");
	}
	if( pSel->bBadEntry ){
		/* Raised only once the arrays are known to hold something to wait on —
		 * the empty-arrays Error wins over it — and BEFORE the timeout is
		 * looked at, which is the order php's own pending-exception check
		 * produces. */
		return PH7_VmThrowException(pCtx,"TypeError",
			"%s(): supplied %s is not a valid stream resource",
			ph7_function_name(pCtx),pSel->bBadClosed ? "resource" : "argument");
	}
	if( nArg > 3 && !ph7_value_is_null(apArg[3]) ){
		iSec = ph7_value_to_int64(apArg[3]);
		bBlock = 0;
		if( iSec < 0 ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"%s(): Argument #4 ($seconds) must be greater than or equal to 0",
				ph7_function_name(pCtx));
		}
	}
	if( nArg > 4 && !ph7_value_is_null(apArg[4]) ){
		iUsec = ph7_value_to_int64(apArg[4]);
		if( bBlock ){
			/* php refuses the pair rather than guessing which one meant it: a
			 * NULL $seconds is "wait forever", and there is no such thing as
			 * waiting forever for five microseconds. */
			if( iUsec != 0 ){
				return PH7_VmThrowException(pCtx,"ValueError",
					"%s(): Argument #5 ($microseconds) must be null when argument #4 ($seconds) is null",
					ph7_function_name(pCtx));
			}
		}else if( iUsec < 0 ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"%s(): Argument #5 ($microseconds) must be greater than or equal to 0",
				ph7_function_name(pCtx));
		}
	}
	if( iUsec > 999999 ){
		/* php carries the overflow into the seconds, because a tv_usec of a
		 * million or more is what Solaris and the BSDs refuse outright — so
		 * `stream_select($r, $w, $x, 0, 1500000)` waits a second and a half
		 * rather than failing. */
		iSec += iUsec / 1000000;
		iUsec %= 1000000;
	}
	/* php's own shortcut, and it comes BEFORE the wait: a handle whose buffer
	 * still holds bytes the script has not taken is ready NOW, whatever the OS
	 * would say about its descriptor — the device has nothing left to report.
	 * COUNTED first and stored second, because the count is what decides
	 * whether the arrays are rewritten from the buffers or from the wait. */
	StreamSelectEach(pSel,apArg,nArg,0,SEL_READ,SELM_BUFFERED);
	if( pSel->nReady > 0 ){
		pSel->nReady = 0;
		if( StreamSelectStore(pSel,apArg,nArg,0,SEL_READ,SELM_BUFFERED) != PH7_OK
		/* php answers only the readable ones then, and empties the other two. */
		 || StreamSelectStore(pSel,apArg,nArg,1,SEL_WRITE,SELM_CLEAR) != PH7_OK
		 || StreamSelectStore(pSel,apArg,nArg,2,SEL_EXCEPT,SELM_CLEAR) != PH7_OK ){
			return PH7_ContextMemoryError(pCtx);
		}
		ph7_result_int(pCtx,pSel->nReady);
		return PH7_OK;
	}
	rc = StreamSelectWait(pSel,iSec,iUsec,bBlock,&iErrno);
	if( rc < 0 ){
#if defined(__WINNT__) && defined(PH7_ENABLE_NET)
		const char *zErr = PH7_NetStrError(iErrno);
#else
		const char *zErr = VfsStrerror(iErrno);
#endif
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Unable to select [%d]: %s (max_fd=%d)",
			iErrno,zErr,pSel->iMaxFd);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( StreamSelectStore(pSel,apArg,nArg,0,SEL_READ,SELM_READY) != PH7_OK
	 || StreamSelectStore(pSel,apArg,nArg,1,SEL_WRITE,SELM_READY) != PH7_OK
	 || StreamSelectStore(pSel,apArg,nArg,2,SEL_EXCEPT,SELM_READY) != PH7_OK ){
		return PH7_ContextMemoryError(pCtx);
	}
	if( pSel->bThrew ){
		return pSel->rcThrow;
	}
	/* The COUNT is select()'s own, not the entries kept: two array members can
	 * name one descriptor, and php answers what the OS said. */
	ph7_result_int(pCtx,rc);
	return PH7_OK;
}
PH7_PRIVATE int PH7_builtin_stream_select(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	stream_select_ctx sSel;
	int rc;
	SyZero(&sSel,sizeof(sSel));
	sSel.pCtx = pCtx;
	sSel.iMaxFd = -1;
	SySetInit(&sSel.aEnt,&pCtx->pVm->sAllocator,sizeof(stream_select_ent));
	rc = StreamSelectRun(&sSel,pCtx,nArg,apArg);
	SySetRelease(&sSel.aEnt);
	return rc;
}
/*
 * bool|int stream_socket_enable_crypto(resource $stream, bool $enable,
 *                                     ?int $crypto_method = null)
 *
 * Crypto on a socket that is already connected -- the second door to the same
 * handshake ssl:// runs inside its connect, and the one a protocol that
 * upgrades in place (SMTP's STARTTLS, IMAP's, a proxied CONNECT) needs. php
 * answers TRUE for a settled handshake, FALSE for one that failed, and 0 for
 * one that is not finished yet on a non-blocking handle; the blocking
 * handshake here settles or fails, so 0 is unreachable.
 *
 * Two refusals are the whole of its screening, and both are php's: a stream
 * with no socket under it "does not support SSL/crypto" -- a warning, false --
 * and enabling with no method named anywhere is a ValueError, because php has
 * no default to fall back on once the context carries none.
 */
PH7_PRIVATE int PH7_builtin_stream_socket_enable_crypto(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	io_private *pDev;
	int rc = PH7_OK,bEnable;
#if defined(PH7_ENABLE_OPENSSL)
	sock_private *pSock;
	phl_stream_ctx *pCtxRes;
	int iMethod = 0;
	char zErr[512],zHost[256];
#endif
	if( nArg < 2 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pDev = StreamSettingArgNamed(pCtx,apArg[0],1,"stream",&rc);
	if( pDev == 0 ){
		return rc;
	}
	bEnable = ph7_value_to_bool(apArg[1]) ? 1 : 0;
#if defined(PH7_ENABLE_OPENSSL)
	pSock = (pDev->pStream == &sTCP_Stream && pDev->pHandle
	      && ((sock_private *)pDev->pHandle)->sock != PH7_NET_INVALID_SOCKET)
		? (sock_private *)pDev->pHandle : 0;
	if( !bEnable ){
		/* The two halves are asymmetric, and measurably so. DISABLING on a
		 * device that is not a transport at all -- a file, php://memory, a
		 * userland wrapper -- warns like the enabling half does and then
		 * answers TRUE anyway: the request reaches a stream with no crypto
		 * option to answer it, and php reads the untouched success its own
		 * call left behind. Disabling on a real
		 * SOCKET is answered by the socket's own ops, and one carrying no
		 * session says false. So the return value reports what CHANGED, not
		 * whether the handle is now plain, and the two devices disagree about
		 * a handle that has no crypto either way. */
		if( pSock == 0 ){
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
				"This stream does not support SSL/crypto");
			ph7_result_bool(pCtx,1);
			return PH7_OK;
		}
		if( pSock->pSsl == 0 ){
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		SockSslDrop(pSock);
		/* FALSE even though the session really was torn down: php's crypto op
		 * answers the shutdown by falling off the end of a function whose only
		 * other exit is the handshake's, so the value that reaches the script
		 * is the one that means "no handshake completed". Disabling therefore
		 * never reports success on a socket -- the handle is plain afterwards
		 * either way, and the return value says nothing about it. */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( pSock == 0 ){
		/* ENABLING is the half that screens the device: php asks the stream to
		 * set crypto up before it asks it to switch on, and a device with no
		 * transport ops is refused there by name. */
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"This stream does not support SSL/crypto");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( pSock->pSsl || pSock->bSslSeen ){
		/* A handle that has already carried a session is refused, and stays
		 * refused after a disable: php frees nothing until the handle closes,
		 * so its SSL object is still there for the setup step to trip over. The
		 * WARNING is the blocking handle's alone -- on a non-blocking one php
		 * treats the same state as "the handshake this loop is driving is
		 * already up" and says nothing -- but the answer is FALSE either way,
		 * because no handshake completed inside this call. */
		if( pDev->bNonBlock == 0 ){
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
				"SSL/TLS already set-up for this stream");
		}
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pCtxRes = (phl_stream_ctx *)pDev->pCtxRes;
	if( nArg > 2 && !ph7_value_is_null(apArg[2]) ){
		iMethod = (int)ph7_value_to_int64(apArg[2]);
	}else{
		ph7_value *pOpt = pCtxRes ? PH7_StreamCtxOption(pCtxRes,"ssl","crypto_method") : 0;
		if( pOpt ){
			iMethod = (int)ph7_value_to_int64(pOpt);
		}
	}
	if( iMethod == 0 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"%s(): Argument #3 ($crypto_method) must be specified when enabling encryption",
			ph7_function_name(pCtx));
	}
	/* The name to verify the peer against, when the script named none: php uses
	 * the host half of the address the handle was OPENED with, which is why a
	 * connection made through fsockopen() verifies against the host it dialled
	 * and an ACCEPTED one (opened by no name at all) has nothing to check. */
	zHost[0] = 0;
	if( SyBlobLength(&pDev->sUri) > 0 ){
		const char *zUri = (const char *)SyBlobData(&pDev->sUri);
		int nUri = (int)SyBlobLength(&pDev->sUri),iPort,nXport,nRest,bDgram,iXCrypto;
		const char *zXport,*zRest;
		if( SockParseAddress(zUri,nUri,zHost,(int)sizeof(zHost),&iPort,&zXport,&nXport,
				&zRest,&nRest,&bDgram,&iXCrypto) != SOCK_ADDR_OK ){
			zHost[0] = 0;
		}
	}
	if( SockSslHandshake(pCtx,pSock,iMethod,pCtxRes,zHost,zErr,(int)sizeof(zErr)) != PH7_OK ){
		/* One warning only. Unlike the ssl:// opener and the tls:// accept,
		 * which each add their own sentence for the door that could not be
		 * opened, this door reports nothing of its own: the crypto layer's text
		 * IS the answer, and false is the rest of it (a peer that just went away
		 * leaves even that empty). */
		if( zErr[0] ){
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"%s",zErr);
		}
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	ph7_result_bool(pCtx,1);
	return PH7_OK;
#else
	SXUNUSED(bEnable);
	ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
		"This stream does not support SSL/crypto");
	ph7_result_bool(pCtx,0);
	return PH7_OK;
#endif
}
/*
 * array stream_get_transports(void)
 *
 * The transports a stream_socket_client()/fsockopen() address may name. php's
 * own list is what its build registered, so this is what THIS engine can open,
 * in php's own registration order: the ssl/tls/unix set is a recorded scope gap
 * (recorded), and answering for transports that are not there would tell a script a
 * connection will work when it cannot.
 */
PH7_PRIVATE int PH7_builtin_stream_get_transports(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_value *pArr,*pV;
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	pArr = ph7_context_new_array(pCtx);
	pV = ph7_context_new_scalar(pCtx);
	if( pArr == 0 || pV == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
#ifdef PH7_ENABLE_NET
	{
		/* php's REGISTRATION order, not an alphabetical one: tcp and udp first,
		 * then the socket transports its build added, then ssl/tls. The
		 * unix:// and udg:// pair php lists between them is a recorded scope
		 * gap, and answering for transports that are not there would tell a
		 * script a connection will work when it cannot. */
		static const char * const azXport[] = {
			"tcp", "udp"
#if defined(PH7_ENABLE_OPENSSL)
			, "ssl", "tls", "tlsv1.0", "tlsv1.1", "tlsv1.2", "tlsv1.3"
#endif
		};
		int i;
		for( i = 0 ; i < (int)(sizeof(azXport)/sizeof(azXport[0])) ; i++ ){
			ph7_value_reset_string_cursor(pV);
			ph7_value_string(pV,azXport[i],-1);
			ph7_array_add_elem(pArr,0,pV);
		}
	}
#endif
	ph7_result_value(pCtx,pArr);
	return PH7_OK;
}
/*
 * bool stream_supports_lock(resource $stream)
 *
 * The question flock() answers with a warning if you get it wrong: only a
 * device with a real lock operation can be locked, so a memory buffer and a
 * data:// payload are false.
 */
PH7_PRIVATE int PH7_builtin_stream_supports_lock(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	io_private *pDev;
	int rc;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pDev = StreamSettingArg(pCtx,apArg[0],&rc);
	if( pDev == 0 ){
		return rc;
	}
	/* php locks at the DESCRIPTOR, so anything with one can be locked even
	 * when the device exposes no lock operation of its own (php://stdout, a
	 * pipe); a memory buffer and a data:// payload have neither and are the
	 * false answers. */
	pDev = PH7_StreamUnwrap(pDev);
	ph7_result_bool(pCtx,pDev->bDir == 0
		&& ((pDev->pStream != 0 && pDev->pStream->xLock != 0)
		    || PH7_StreamPosixFd(pDev) >= 0));
	return PH7_OK;
}
/*
 * bool stream_is_local(resource|string $stream)
 *
 * php answers from the WRAPPER, not from the path: a stream opened by a URL
 * wrapper is not local, one opened by no wrapper at all (a pipe) is not local
 * either, and everything else — including php:// and a path naming a scheme
 * nobody registered — is.
 */
PH7_PRIVATE int PH7_builtin_stream_is_local(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const ph7_io_stream *pStream;
	ph7_value sPath;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	PH7_MemObjInit(pCtx->pVm,&sPath);
	if( !ph7_value_is_resource(apArg[0]) ){
		/* Anything but a stream is read as a PATH, cast as php casts it (an array
		 * warns, an object needs __toString()) -- through a copy, since the
		 * caller's value stays what it was. */
		static const char * const azUrlScheme[] = { "http://", "https://", "ftp://", "ftps://" };
		int nLen,i;
		const char *zPath;
		sxi32 rcSv;
		PH7_MemObjStore(apArg[0],&sPath);
		rcSv = PH7_ValueToStringUV(pCtx,&sPath,&zPath,&nLen);
		if( rcSv != SXRET_OK ){
			PH7_MemObjRelease(&sPath);
			return rcSv;
		}
		if( nLen > (int)sizeof("file://")-1
		 && SyStrnicmp(zPath,"file://",sizeof("file://")-1) == 0
		 && zPath[sizeof("file://")-1] != '/'
		 && SyStrnicmp(zPath,"file://localhost/",sizeof("file://localhost/")-1) != 0 ){
			/* `file://host/path` names a REMOTE host, which php refuses rather
			 * than reading as a local path — so the answer is not local. */
			ph7_result_bool(pCtx,0);
			PH7_MemObjRelease(&sPath);
			return PH7_OK;
		}
		for( i = 0 ; i < (int)(sizeof(azUrlScheme)/sizeof(azUrlScheme[0])) ; i++ ){
			int nScheme = (int)SyStrlen(azUrlScheme[i]);
			if( nLen >= nScheme && SyStrnicmp(zPath,azUrlScheme[i],(sxu32)nScheme) == 0 ){
				/* php registers these as URL wrappers whether or not this
				 * engine can OPEN them (http:// is a recorded gap), and
				 * "is this path local?" has to answer for the scheme rather
				 * than for what happens to be implemented — the unsafe
				 * direction is answering TRUE about a remote URL. */
				ph7_result_bool(pCtx,0);
				PH7_MemObjRelease(&sPath);
				return PH7_OK;
			}
		}
		pStream = PH7_VmGetStreamDevice(pCtx->pVm,&zPath,nLen);
		/* An unregistered scheme has no wrapper to ask, and php answers TRUE
		 * for it — the path is taken at face value. */
		ph7_result_bool(pCtx,pStream == 0 || !PH7_StreamIsUrlWrapper(pStream));
		PH7_MemObjRelease(&sPath);
		return PH7_OK;
	}
	{
		int rc;
		io_private *pDev = StreamSettingArg(pCtx,apArg[0],&rc);
		const char *zWrapper,*zLabel;
		if( pDev == 0 ){
			return rc;
		}
		IoPrivateStreamLabels(pDev,&zWrapper,&zLabel);
		/* No wrapper (a popen() pipe, a socket) is php's other "not local". */
		ph7_result_bool(pCtx,zWrapper != 0 && !PH7_StreamIsUrlWrapper(pDev->pStream));
	}
	return PH7_OK;
}
/* PH7_ENABLE_NET */
/*
 * The open that fopen() is: the device lookup, the io_private, the mode
 * translation, the handle and the meta-data record `stream_get_meta_data()`
 * reports back. php's fopen() and its SplFileObject constructor both call
 * php_stream_open_wrapper_ex(), so both doors here share this body rather than
 * spelling the sequence twice.
 *
 * NOTHING is reported from in here. The two failures are handed back through
 * *piErr, because the two callers word them differently: fopen() warns, while
 * SplFileObject's constructor promotes the same warning to a RuntimeException
 * (php's zend_replace_error_handling). *pzErrUri is the name to report -- the
 * scheme-stripped remainder, which is what the warning has always printed.
 */
PH7_PRIVATE io_private * PH7_StreamOpenPath(ph7_context *pCtx,ph7_value *pPath,
	const char *zMode,int nMode,int bUseInclude,phl_stream_ctx *pCtxRes,
	ph7_value *pCtxArg,int *piErr,const char **pzErrUri)
{
	const ph7_io_stream *pStream;
	const char *zUri;
	ph7_value *pResource;
	io_private *pDev;
	int iLen,iOpenFlags;
	zUri = ph7_value_to_string(pPath,&iLen);
	*piErr = PH7_STREAM_OPEN_OK;
	*pzErrUri = zUri;
	/* Try to extract a stream */
	pStream = PH7_VfsStreamDeviceOrFile(pCtx,&zUri,iLen);
	*pzErrUri = zUri;
	if( pStream == 0 ){
		*piErr = PH7_STREAM_OPEN_NODEVICE;
		return 0;
	}
	/* (a url_stat() that threw while resolving is in flight already: the open
	 * then goes on as written) */
	if( bUseInclude && StreamUsePathWrapper(pCtx,&pStream,&zUri) == 1 ){
		bUseInclude = FALSE;
	}
	/* php's mode grammar belongs to the PLAIN-FILE wrapper and to nothing else:
	 * php://, data:// and a userland wrapper are handed whatever the caller
	 * wrote and decide for themselves (`fopen('php://memory','zz')` opens
	 * read-only rather than failing), so only the default device refuses. */
	if( StrModeToFlags(zMode,nMode,&iOpenFlags) != 0 ){
		if( pStream == pCtx->pVm->pDefStream ){
			*piErr = PH7_STREAM_OPEN_BADMODE;
			return 0;
		}
		iOpenFlags = PH7_IO_OPEN_RDONLY;
	}
	/* Allocate a new IO private instance */
	pDev = (io_private *)ph7_context_alloc_chunk(pCtx,sizeof(io_private),TRUE,FALSE);
	if( pDev == 0 ){
		*piErr = PH7_STREAM_OPEN_NOMEM;
		return 0;
	}
	pResource = 0;
	if( pCtxArg ){
		pResource = pCtxArg;
	}else if( is_php_stream(pStream) || is_data_stream(pStream) ){
		/* TICKET 1433-80: The php:// and data:// streams need a ph7_value to
		 * access the underlying virtual machine.
		 */
		pResource = pPath;
	}
	/* Initialize the structure */
	InitIOPrivate(pCtx->pVm,pStream,pDev);
	PH7_StreamCtxArm(pCtx->pVm,pCtxRes);
	/* The caller wrote this mode; a userland wrapper is handed it verbatim. */
	PH7_StreamArmOpenMode(pCtx->pVm,zMode,nMode);
	/* Try to get a handle */
	pDev->pHandle = PH7_StreamOpenHandle(pCtx->pVm,pStream,zUri,iOpenFlags,
		bUseInclude,pResource,FALSE,0,ph7_function_name(pCtx));
	if( pDev->pHandle == 0 ){
		ReleaseIOPrivate(pCtx,pDev);
		*piErr = PH7_STREAM_OPEN_FAILED;
		return 0;
	}
	/* Remember what we were asked for: stream_get_meta_data() reports both.
	 * The URI is the ORIGINAL argument, not the scheme-stripped remainder
	 * PH7_VmGetStreamDevice() advanced zUri past. */
	{
		int nUri;
		const char *zOrig = ph7_value_to_string(pPath,&nUri);
		const char *zMeta = zMode;
		int nMeta = nMode;
		if( is_php_stream(pStream)
		 && PH7_PhpStreamKind(pDev->pHandle) == PH7_IO_STREAM_OUTPUT ){
			/* php://output has one mode whatever it was asked for. */
			zMeta = "wb";
			nMeta = 2;
		}else if( is_php_stream(pStream)
		 && PH7_PhpStreamKind(pDev->pHandle) == PH7_IO_STREAM_INPUT ){
			/* php's input stream is built read-only whatever was asked for. */
			zMeta = "rb";
			nMeta = 2;
		}else if( is_php_stream(pStream)
		 && PH7_PhpStreamKind(pDev->pHandle) == PH7_IO_STREAM_MEMORY ){
			/* php's memory streams do not keep the mode they were opened with:
			 * a buffer is readable and writable either way, so php reports the
			 * one it actually built -- by the same whole-string, case-sensitive
			 * question the device answered when it decided whether this buffer
			 * accepts a write at all. Deciding it twice is how `"ra"` came back
			 * `w+b` where php says `a+b`, and `"W"` writable where php says no. */
			int bWrite = 0,bAppend = 0;
			PH7_PhpMemoryMode(zMode,nMode,&bWrite,&bAppend);
			zMeta = bWrite ? (bAppend ? "a+b" : "w+b") : "rb";
			nMeta = (int)SyStrlen(zMeta);
		}
		SetIOPrivateOpenedAs(pDev,zOrig,nUri,zMeta,nMeta);
	}
	PH7_StreamShutdownWatch(pCtx->pVm,pDev);
	return pDev;
}
PH7_PRIVATE int PH7_builtin_fopen(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zMode,*zErrUri;
	io_private *pDev;
	phl_stream_ctx *pCtxRes;
	int imLen,bThrew = 0,iErr;
	if( nArg < 1 || !VmPathArgString(apArg[0]) ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Expecting a file path or URL");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	{
		int nPath = 0;
		ph7_value_to_string(apArg[0],&nPath);
		if( PH7_VfsEmptyPathRefused(pCtx,nPath) ){
			return PH7_OK;
		}
	}
	/* Extract the desired access mode */
	if( nArg > 1 ){
		zMode = ph7_value_to_string(apArg[1],&imLen);
	}else{
		/* Set a default read-only mode */
		zMode = "r";
		imLen = (int)sizeof(char);
	}
	/* php's `?resource $context`: a resource that is not a stream-context is
	 * refused, and NULL means the DEFAULT context — never "no context at all".
	 * Resolved before the io_private chunk below, which a throw could not
	 * release. */
	pCtxRes = PH7_StreamCtxFromArg(pCtx,nArg,apArg,3,"$context",0,&bThrew);
	if( bThrew ){
		return PH7_OK;
	}
	pDev = PH7_StreamOpenPath(pCtx,apArg[0],zMode,imLen,
		nArg > 2 ? ph7_value_to_bool(apArg[2]) : FALSE,pCtxRes,
		nArg > 3 ? apArg[3] : 0,&iErr,&zErrUri);
	if( pDev == 0 ){
		if( iErr == PH7_STREAM_OPEN_NODEVICE ){
			VfsThrowNoDeviceWarning(pCtx,zErrUri,FALSE);
		}else if( iErr == PH7_STREAM_OPEN_BADMODE ){
			PH7_VmThrowWarningFmt(pCtx->pVm,
				"%s(%s): Failed to open stream: `%.*s' is not a valid mode for fopen",
				ph7_function_name(pCtx),zErrUri,imLen,zMode);
		}else if( iErr == PH7_STREAM_OPEN_FAILED ){
			VfsThrowOpenWarning(pCtx,zErrUri);
		}else{
			ph7_context_throw_error(pCtx,PH7_CTX_ERR,"PH7 is running out of memory");
		}
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* All done,return the io_private instance as a resource */
	ph7_result_resource(pCtx,pDev);
	return PH7_OK;
}
/*
 * bool fclose(resource $handle)
 *  Closes an open file pointer
 * Parameters
 *  $handle
 *   The file pointer.
 * Return
 *  TRUE on success or FALSE on failure.
 */
PH7_PRIVATE int PH7_builtin_fclose(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const ph7_io_stream *pStream;
	io_private *pDev;
	ph7_vm *pVm;
	if( nArg < 1 ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Expecting an IO handle");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( !ph7_value_is_resource(apArg[0]) ){
		char zGiven[64];
		return PH7_VmThrowException(pCtx,"TypeError",
			"%s(): Argument #1 ($stream) must be of type resource, %s given",
			ph7_function_name(pCtx),VmValueGivenName(apArg[0],zGiven,sizeof(zGiven)));
	}
	/* Extract our private data */
	pDev = (io_private *)ph7_value_to_resource(apArg[0]);
	/* php: fclose() on an already-closed stream raises a catchable TypeError,
	 * and the name in it is the one that was CALLED -- gzclose() is this same
	 * body under another name and says gzclose(). */
	if( PH7_VfsResourceIsClosed(pDev) ){
		return PH7_VmThrowException(pCtx,"TypeError",
			"%s(): Argument #1 ($stream) must be an open stream resource",
			ph7_function_name(pCtx));
	}
	/* A resource that is no stream at all (a context, a filter, a process, a
	 * stream factory) is the same TypeError as a closed one, as every other
	 * stream function already answers it */
	if( IO_PRIVATE_INVALID(pDev) ){
		return PH7_VmThrowException(pCtx,"TypeError",
			"%s(): Argument #1 ($stream) must be an open stream resource",
			ph7_function_name(pCtx));
	}
	/* Point to the target IO stream device */
	pStream = pDev->pStream;
	if( pStream == 0 ){
		/* Nothing to close. php's fclose() has no diagnostic for it. */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( pDev->nNoClose
	 || (IoPrivateIsUwrap(pStream) && pDev->pHandle && ((uwrap_handle *)pDev->pHandle)->nBusy) ){
		/* A user filter closing the stream it is filtering, or a userland
		 * wrapper's read/write/seek/cast closing its own stream: php refuses, and
		 * the op goes on with the stream intact (here it was freed under it). */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,
			"cannot close the provided stream, as it must not be manually closed");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Point to the VM that own this context */
	pVm = pCtx->pVm;
	/* TICKET 1433-62: Keep the STDIN/STDOUT/STDERR handles open. And while the
	 * end of the run is closing streams, php ignores every free that does not
	 * come from its resource list (_php_stream_free): fclose() answers TRUE and
	 * the stream closes in its own turn. */
	if( pDev != pVm->pStdin && pDev != pVm->pStdout && pDev != pVm->pStderr && !pVm->bInShutClose ){
		/* The WRITE chain gets its closing call while the device is still open:
		 * a filter that buffers has nowhere else to put its tail, and php's own
		 * close flushes before it closes. */
		PH7_StreamFilterReleaseChains(pDev);
		/* Perform the requested operation */
		PH7_StreamCloseHandle(pStream,pDev->pHandle);
		/* Keep the handle alive but flag it closed so shared copies see it */
		MarkIOPrivateClosed(pDev);
	}
	/* Return TRUE */
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
#if !defined(PH7_DISABLE_HASH_FUNC)
/*
 * MD5/SHA1 digest consumer.
 */
static int vfsHashConsumer(const void *pData,unsigned int nLen,void *pUserData)
{
	/* Append hex chunk verbatim */
	ph7_result_string((ph7_context *)pUserData,(const char *)pData,(int)nLen);
	return SXRET_OK;
}
/*
 * string md5_file(string $uri[,bool $raw_output = false ])
 *  Calculates the md5 hash of a given file.
 * Parameters
 *  $uri
 *   Target URI (file(/path/to/something) or URL(http://www.symisc.net/))
 *  $raw_output
 *   When TRUE, returns the digest in raw binary format with a length of 16.
 * Return
 *  Return the MD5 digest on success or FALSE on failure.
 */
PH7_PRIVATE int PH7_builtin_md5_file(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const ph7_io_stream *pStream;
	unsigned char zDigest[16];
	int raw_output  = FALSE;
	const char *zFile;
	MD5Context sCtx;
	char zBuf[8192];
	void *pHandle;
	ph7_int64 n;
	int nLen;
	if( nArg < 1 || !VmPathArgString(apArg[0]) ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Expecting a file path");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the file path */
	zFile = ph7_value_to_string(apArg[0],&nLen);
	if( PH7_VfsEmptyPathRefused(pCtx,nLen) ){
		return PH7_OK;
	}
	/* Point to the target IO stream device */
	pStream = PH7_VfsStreamDeviceOrFile(pCtx,&zFile,nLen);
	if( pStream == 0 ){
		VfsThrowNoDeviceWarning(pCtx,zFile,FALSE);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nArg > 1 ){
		raw_output = ph7_value_to_bool(apArg[1]);
	}
	/* Try to open the file in read-only mode */
	pHandle = PH7_StreamOpenHandle(pCtx->pVm,pStream,zFile,PH7_IO_OPEN_RDONLY,FALSE,0,FALSE,0,ph7_function_name(pCtx));
	if( pHandle == 0 ){
		VfsThrowOpenWarning(pCtx,zFile);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Init the MD5 context */
	MD5Init(&sCtx);
	/* Perform the requested operation */
	for(;;){
		errno = 0;
		n = pStream->xRead(pHandle,zBuf,sizeof(zBuf));
		if( n < 0 ){
			(void)PH7_VfsRawReadFailed(pCtx,pStream,(ph7_int64)sizeof(zBuf),errno);
		}
		if( n < 1 ){
			/* EOF or IO error,break immediately */
			break;
		}
		MD5Update(&sCtx,(const unsigned char *)zBuf,(unsigned int)n);
	}
	/* Close the stream */
	PH7_StreamCloseHandle(pStream,pHandle);
	/* Extract the digest */
	MD5Final(zDigest,&sCtx);
	if( raw_output ){
		/* Output raw digest */
		ph7_result_string(pCtx,(const char *)zDigest,sizeof(zDigest));
	}else{
		/* Perform a binary to hex conversion */
		SyBinToHexConsumer((const void *)zDigest,sizeof(zDigest),vfsHashConsumer,pCtx);
	}
	return PH7_OK;
}
/*
 * string sha1_file(string $uri[,bool $raw_output = false ])
 *  Calculates the SHA1 hash of a given file.
 * Parameters
 *  $uri
 *   Target URI (file(/path/to/something) or URL(http://www.symisc.net/))
 *  $raw_output
 *   When TRUE, returns the digest in raw binary format with a length of 20.
 * Return
 *  Return the SHA1 digest on success or FALSE on failure.
 */
PH7_PRIVATE int PH7_builtin_sha1_file(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const ph7_io_stream *pStream;
	unsigned char zDigest[20];
	int raw_output  = FALSE;
	const char *zFile;
	SHA1Context sCtx;
	char zBuf[8192];
	void *pHandle;
	ph7_int64 n;
	int nLen;
	int bFailed = 0;
	if( nArg < 1 || !VmPathArgString(apArg[0]) ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Expecting a file path");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the file path */
	zFile = ph7_value_to_string(apArg[0],&nLen);
	if( PH7_VfsEmptyPathRefused(pCtx,nLen) ){
		return PH7_OK;
	}
	/* Point to the target IO stream device */
	pStream = PH7_VfsStreamDeviceOrFile(pCtx,&zFile,nLen);
	if( pStream == 0 ){
		VfsThrowNoDeviceWarning(pCtx,zFile,FALSE);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nArg > 1 ){
		raw_output = ph7_value_to_bool(apArg[1]);
	}
	/* Try to open the file in read-only mode */
	pHandle = PH7_StreamOpenHandle(pCtx->pVm,pStream,zFile,PH7_IO_OPEN_RDONLY,FALSE,0,FALSE,0,ph7_function_name(pCtx));
	if( pHandle == 0 ){
		VfsThrowOpenWarning(pCtx,zFile);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Init the SHA1 context */
	SHA1Init(&sCtx);
	/* Perform the requested operation */
	for(;;){
		errno = 0;
		n = pStream->xRead(pHandle,zBuf,sizeof(zBuf));
		if( n < 0 ){
			(void)PH7_VfsRawReadFailed(pCtx,pStream,(ph7_int64)sizeof(zBuf),errno);
			bFailed = 1;
		}
		if( n < 1 ){
			/* EOF or IO error,break immediately */
			break;
		}
		SHA1Update(&sCtx,(const unsigned char *)zBuf,(unsigned int)n);
	}
	/* Close the stream */
	PH7_StreamCloseHandle(pStream,pHandle);
	if( bFailed ){
		/* php 8.5.13 rejects an incomplete read: false, not the digest of
		 * what was read (md5_file() still answers the digest) */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the digest */
	SHA1Final(&sCtx,zDigest);
	if( raw_output ){
		/* Output raw digest */
		ph7_result_string(pCtx,(const char *)zDigest,sizeof(zDigest));
	}else{
		/* Perform a binary to hex conversion */
		SyBinToHexConsumer((const void *)zDigest,sizeof(zDigest),vfsHashConsumer,pCtx);
	}
	return PH7_OK;
}
#endif /* PH7_DISABLE_HASH_FUNC */
/*
 * array parse_ini_file(string $filename[, bool $process_sections = false [, int $scanner_mode = INI_SCANNER_NORMAL ]] )
 *  Parse a configuration file.
 * Parameters
 * $filename
 *  The filename of the ini file being parsed.
 * $process_sections
 *  By setting the process_sections parameter to TRUE, you get a multidimensional array
 *  with the section names and settings included.
 *  The default for process_sections is FALSE.
 * $scanner_mode
 *  Can either be INI_SCANNER_NORMAL (default) or INI_SCANNER_RAW.
 *  If INI_SCANNER_RAW is supplied, then option values will not be parsed.
 * Return
 *  The settings are returned as an associative array on success.
 *  Otherwise is returned.
 */
PH7_PRIVATE int PH7_builtin_parse_ini_file(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const ph7_io_stream *pStream;
	const char *zFile;
	SyBlob sContents;
	void *pHandle;
	int nLen;
	int iMode = PH7_INI_SCANNER_NORMAL;
	sxi32 rc = PH7_OK;
	if( nArg < 1 || !VmPathArgString(apArg[0]) ){
		/* Missing/Invalid arguments,return FALSE */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Expecting a file path");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nArg > 2 && ph7_value_is_int(apArg[2]) ){
		iMode = ph7_value_to_int(apArg[2]);
	}
	/* Extract the file path */
	zFile = ph7_value_to_string(apArg[0],&nLen);
	if( nLen < 1 ){
		/* One of php's three doors that names its own argument instead of
		 * raising the stream layer's `Path must not be empty`. */
		return PH7_VmThrowException(pCtx,"ValueError",
			"parse_ini_file(): Argument #1 ($filename) must not be empty");
	}
	/* Point to the target IO stream device */
	pStream = PH7_VfsStreamDeviceOrFile(pCtx,&zFile,nLen);
	if( pStream == 0 ){
		VfsThrowNoDeviceWarning(pCtx,zFile,FALSE);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's ini parser opens the file the way include does: through the
	 * include_path, and only if allow_url_include admits a URL wrapper. */
	pCtx->pVm->bOpenForInclude = 1;
	pHandle = PH7_StreamOpenHandle(pCtx->pVm,pStream,zFile,PH7_IO_OPEN_RDONLY,TRUE,0,FALSE,0,ph7_function_name(pCtx));
	if( pHandle == 0 ){
		VfsThrowOpenWarning(pCtx,zFile);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	SyBlobInit(&sContents,&pCtx->pVm->sAllocator);
	/* Read the whole file */
	PH7_StreamReadForInclude(pHandle,pStream,&sContents);
	if( iMode != PH7_INI_SCANNER_NORMAL && iMode != PH7_INI_SCANNER_RAW
	 && iMode != PH7_INI_SCANNER_TYPED ){
		/* php opens and reads the file FIRST (zend_ini_open_file_for_scanning)
		 * and only then asks about the mode: a missing file is the open warning,
		 * an existing one -- empty included -- this bare one (no `func(): `). */
		PH7_VmThrowError(pCtx->pVm,0,PH7_CTX_WARNING,"Invalid scanner mode");
		ph7_result_bool(pCtx,0);
	}else{
		/* Process the raw INI buffer (an empty file is an empty array); capture
		 * an OOM abort to propagate below */
		rc = PH7_ParseIniString(pCtx,(const char *)SyBlobData(&sContents),SyBlobLength(&sContents),
			nArg > 1 ? ph7_value_to_bool(apArg[1]) : 0,iMode,zFile);
	}
	/* Close the stream */
	PH7_StreamCloseHandle(pStream,pHandle);
	/* Release the working buffer */
	SyBlobRelease(&sContents);
	/* Propagate an OOM abort so the fatal actually halts the VM */
	return rc;
}
/* ZIP archive processing moved to vfs_zip.c */
#else /* PH7_DISABLE_DISK_IO */
/*
 * Disk I/O is compiled out: this VFS hands out no resource handles, so
 * get_resource_type() has nothing that could be a "stream" and every
 * resource reports as "Unknown" (the same fallback the full build gives
 * to any non-VFS resource).
 */
PH7_PRIVATE const char * PH7_VfsResourceType(void *pResource)
{
	SXUNUSED(pResource);
	return "Unknown";
}
/* No disk I/O means no closeable handles: nothing is ever a closed resource. */
PH7_PRIVATE int PH7_VfsResourceIsClosed(void *pResource)
{
	SXUNUSED(pResource);
	return 0;
}
/* ...and no userland wrappers, so no stream factory to remember a value of. */
PH7_PRIVATE void PH7_StreamFactoryHanded(void *pRes)
{
	SXUNUSED(pRes);
}
/* No streams means no stream contexts either, but PH7_VmReset still calls this. */
PH7_PRIVATE void PH7_StreamCtxVmReset(ph7_vm *pVm)
{
	SXUNUSED(pVm);
}
/* Same for the filter registry. */
PH7_PRIVATE void PH7_StreamFilterVmReset(ph7_vm *pVm)
{
	SXUNUSED(pVm);
}
/* No stream handle exists to be counted, but the three value doors call these
 * unconditionally -- they are on the hot path and cannot afford a build test. */
PH7_PRIVATE int PH7_StreamValueRef(void *pResource)
{
	SXUNUSED(pResource);
	return 0;
}
PH7_PRIVATE void PH7_StreamValueUnref(void *pResource)
{
	SXUNUSED(pResource);
}
/* No tmpfile() either, but the end of every run calls these. */
PH7_PRIVATE void PH7_StreamShutdownClose(ph7_vm *pVm)
{
	SXUNUSED(pVm);
}
PH7_PRIVATE void PH7_StreamShutdownInstances(ph7_vm *pVm,SySet *pOut)
{
	SXUNUSED(pVm);
	SXUNUSED(pOut);
}
#endif /* PH7_DISABLE_DISK_IO */
