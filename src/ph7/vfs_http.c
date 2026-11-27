/**
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
#ifdef PH7_ENABLE_OPENSSL
#include <openssl/ssl.h>
#endif
/*
 * The http:// stream wrapper -- php's one built-in PROTOCOL wrapper, and the
 * device behind `file_get_contents('http://...')`, `fopen('http://...')`,
 * `get_headers()` and every reader that takes a URL.
 *
 * It is a WRAPPER rather than a transport: tcp:// hands a script the bytes of a
 * socket, and this speaks a request over one and hands back the RESPONSE BODY,
 * with everything else about the exchange -- the status line, the response
 * headers, the redirect chain it walked -- published beside the handle as
 * `$http_response_header` / `stream_get_meta_data()['wrapper_data']`.
 *
 * Four contracts are derived from php 8.5 rather than from the RFCs, because
 * php's wrapper does not implement the RFCs:
 *
 *   1. THE REQUEST'S HEADER ORDER is fixed, and the `http` context options and
 *      two ini directives feed named slots inside it. A user header wins over
 *      the slot it names -- a `Host:` of one's own suppresses php's, a
 *      `Connection:` suppresses `Connection: close`, an `Authorization:`
 *      suppresses the one the URL's userinfo would have produced.
 *   2. THE STATUS LINE IS `atoi(line + 9)`. php checks no prefix at all, so
 *      `HTTP/2.0 200 OK` is a 200 and `HTTP/2 200 OK` is a 0 (its digits sit at
 *      the wrong offset), and any line under ten bytes has no code. Anything
 *      outside 200..399 is `HTTP request failed! <the raw line>` unless
 *      `ignore_errors` says otherwise; a 1xx is DISCARDED, headers and all, and
 *      the next response read in its place.
 *   3. THE BODY ENDS WHERE THE SOCKET DOES. `Content-Length` is announced and
 *      never enforced -- php hands back the short body a lying header promised
 *      100 bytes of, and the long one it promised 2 -- and the single framing
 *      php DOES apply is `Transfer-Encoding: chunked`, whose header line is then
 *      not part of the response headers at all.
 *   4. A RELATIVE `Location:` IS RESOLVED AGAINST THE PATH, not against the
 *      directory: php keeps everything up to and including the last `/` and then
 *      joins with ANOTHER `/`, so a redirect from `/a/b` to `rel` is `/a//rel`.
 *      The exceptions are a path that is just `/` (or empty), where the join
 *      is direct, and a Location of at most ONE byte, which is not joined at
 *      all but put under the root.
 *
 * https:// is this same wrapper with the ssl:// transport under it, which is
 * exactly what php's is: one device per SCHEME, because the name a URL was
 * found under is the only thing that says whether TLS is spoken, what port it
 * defaults to, and which scheme a relative `Location:` is resolved against.
 */
/*
 * The response headers of the LAST http exchange, kept on the VM because two
 * consumers outlive the handle: php writes `$http_response_header` into the
 * scope that called the opener (whether the open SUCCEEDED or not -- a 404 is a
 * failed open with a full set of headers), and php 8.4's
 * http_get_last_response_headers() answers them until something clears it.
 */
PH7_PRIVATE void PH7_HttpPublishHeaders(ph7_vm *pVm,SyBlob *pLines)
{
	SyBlobReset(&pVm->sHttpRespHdrs);
	if( pLines && SyBlobLength(pLines) > 0 ){
		SyBlobAppend(&pVm->sHttpRespHdrs,SyBlobData(pLines),SyBlobLength(pLines));
	}
	pVm->bHttpRespHdrs = 1;
	pVm->bHttpRespFresh = 1;
}
/*
 * The stored lines as php's array of strings, or 0 when nothing has been
 * recorded at all. One entry per line: an exchange that read nothing answers the
 * EMPTY array, and one that read a single blank line answers one empty entry --
 * two states php tells apart and a '\n'-separated store only can because every
 * line carries its own terminator.
 */
PH7_PRIVATE ph7_value * PH7_HttpHeaderArray(ph7_vm *pVm,SyBlob *pLines)
{
	ph7_value *pArr,*pLine;
	const char *zIn,*zEnd,*zCur;
	if( pLines == 0 || !pVm->bHttpRespHdrs ){
		return 0;
	}
	pArr = ph7_new_array(pVm);
	pLine = ph7_new_scalar(pVm);
	if( pArr == 0 || pLine == 0 ){
		if( pArr ){ ph7_release_value(pVm,pArr); }
		if( pLine ){ ph7_release_value(pVm,pLine); }
		return 0;
	}
	/* Every recorded line carries a trailing '\n', which is what tells ONE
	 * empty line (php's answer for a connection that ended where a status line
	 * was due) from NO lines at all. */
	zIn = (const char *)SyBlobData(pLines);
	zEnd = &zIn[SyBlobLength(pLines)];
	while( zIn < zEnd ){
		zCur = zIn;
		while( zCur < zEnd && zCur[0] != '\n' ){
			zCur++;
		}
		ph7_value_string(pLine,zIn,(int)(zCur - zIn));
		ph7_array_add_elem(pArr,0,pLine);
		ph7_value_reset_string_cursor(pLine);
		zIn = zCur < zEnd ? &zCur[1] : zEnd;
	}
	ph7_release_value(pVm,pLine);
	return pArr;
}
/*
 * `$http_response_header`, written into the frame that called the opener. php
 * writes it from the stream layer, so every door -- file_get_contents(), fopen(),
 * file(), readfile(), copy(), get_headers() -- has it, and an open that never
 * reached a response leaves the caller's previous value alone.
 */
PH7_PRIVATE void PH7_HttpFlushResponseHeaders(ph7_vm *pVm)
{
	static const char zVar[] = "http_response_header";
	ph7_value *pArr,*pSlot;
	SyString sName;
	if( !pVm->bHttpRespFresh ){
		return;
	}
	pVm->bHttpRespFresh = 0;
	pArr = PH7_HttpHeaderArray(pVm,&pVm->sHttpRespHdrs);
	if( pArr == 0 ){
		return;
	}
	SyStringInitFromBuf(&sName,zVar,sizeof(zVar)-1);
	pSlot = VmExtractMemObj(pVm,&sName,TRUE,TRUE);
	if( pSlot ){
		PH7_MemObjStore(pArr,pSlot);
	}
	ph7_release_value(pVm,pArr);
}
/* http_clear_last_response_headers(): php drops the store, and the getter then
 * answers NULL rather than an empty array. */
PH7_PRIVATE void PH7_HttpClearResponseHeaders(ph7_vm *pVm)
{
	SyBlobReset(&pVm->sHttpRespHdrs);
	pVm->bHttpRespHdrs = 0;
	pVm->bHttpRespFresh = 0;
}
#if !defined(PH7_DISABLE_DISK_IO) && defined(PH7_ENABLE_NET)
/*
 * An open http:// handle.
 *
 * The socket stays open for the whole life of the handle -- php's body IS the
 * rest of the connection -- and sRaw holds whatever came off it with the header
 * block, since a single recv() reads past the blank line more often than not.
 */
typedef struct http_private http_private;
struct http_private
{
	ph7_vm *pVm;
	phl_stream_ctx *pCtx; /* the context this exchange runs under, for its
	                       * `notification` callback; owned by the VM, so it
	                       * outlives the handle */
	sxu8 bTls;            /* this hop is speaking TLS (an https:// URL) */
#ifdef PH7_ENABLE_OPENSSL
	void *pSsl;           /* the negotiated session, when it is */
	void *pSslCtx;        /* and the context it was built from */
#endif
	sxu8 bBody;           /* the headers are done: reads now carry the BODY */
	sxu8 bNoFill;         /* the DRAIN below: decode what is in hand, read nothing */
	sxi64 iFileSize;      /* the `Content-Length` this response announced, or 0 */
	ph7_socket sock;      /* the connection the response is still arriving on */
	SyBlob sRaw;          /* bytes read off the socket and not yet consumed */
	sxu32 nRawOfft;       /* read cursor inside sRaw */
	SyBlob sOut;          /* DECHUNKED bytes waiting for the reader (chunked only) */
	sxu32 nOutOfft;       /* read cursor inside sOut */
	ph7_int64 iPos;       /* bytes handed to the script: php's ftell() for this stream */
	sxu8 bEof;            /* the peer closed and sRaw is drained */
	sxu8 bChunked;        /* the body is chunk-framed */
	sxu8 bChunkDone;      /* the zero-length chunk has been read */
	sxi64 iChunkLeft;     /* bytes still owed by the chunk being read (-1: read a size line) */
	SyBlob sHdrs;         /* the response header LINES, '\n'-separated */
};
/* php reads a socket in blocks; 8K is the size every other reader here uses. */
#define HTTP_CHUNK_READ 8192
/*
 * The two byte ops of the exchange. Under https:// the RECORD layer is the
 * connection -- libssl owns the descriptor and the socket calls would read the
 * ciphertext -- so every read and write below goes through the session when
 * there is one. There are exactly two such sites, which is why the exchange
 * itself is unchanged by TLS.
 */
static int HttpRecv(http_private *pH,char *zBuf,int nBuf)
{
#ifdef PH7_ENABLE_OPENSSL
	if( pH->pSsl ){
		int n = SSL_read((SSL *)pH->pSsl,zBuf,nBuf);
		/* Anything that is not bytes ends this exchange: the wrapper reads a
		 * response to its own end, and a session that cannot answer has no
		 * more of one -- the same conclusion the socket reader draws from a
		 * peer that closed. */
		return n > 0 ? n : 0;
	}
#endif
	return PH7_NetRecv(pH->sock,zBuf,nBuf,0);
}
static int HttpSendAll(http_private *pH,const void *pBuf,int nLen)
{
#ifdef PH7_ENABLE_OPENSSL
	if( pH->pSsl ){
		int nSent = 0;
		while( nSent < nLen ){
			int n = SSL_write((SSL *)pH->pSsl,&((const char *)pBuf)[nSent],nLen - nSent);
			if( n < 1 ){
				return -1;
			}
			nSent += n;
		}
		return PH7_OK;
	}
#endif
	return PH7_NetSendAll(pH->sock,pBuf,nLen);
}
/* Close the connection, session first: the socket the session is reading
 * through must outlive it. */
static void HttpDisconnect(http_private *pH)
{
#ifdef PH7_ENABLE_OPENSSL
	PH7_SslDropSession(&pH->pSsl,&pH->pSslCtx);
#endif
	if( pH->sock != PH7_NET_INVALID_SOCKET ){
		PH7_NetClose(pH->sock);
		pH->sock = PH7_NET_INVALID_SOCKET;
	}
}
/* php's own redirect default, which the `max_redirects` option overrides. */
/* php's whole vocabulary for a tunnel that did not come up: the CONNECT that
 * could not be written and the handshake behind it share one sentence, and
 * neither the proxy's own status line nor the TLS error reaches it. */
#define HTTP_PROXY_TUNNEL_ERR "Cannot connect to HTTPS server through proxy"
#define HTTP_MAX_REDIRECTS 20
/* php reads the status line into `char tmp_line[128]`, which its line reader
 * fills to at most 126 bytes; everything past that is discarded with the rest
 * of the line. Header lines are read into an allocated buffer and uncapped. */
#define HTTP_STATUS_LINE_MAX 126
/* ------------------------------------------------------------------------- */
/* Reading the connection                                                      */
/* ------------------------------------------------------------------------- */
/*
 * Drop what has already been consumed from a buffer, so a long body does not
 * grow one allocation per read.
 */
static void HttpCompact(SyBlob *pBuf,sxu32 *pOfft)
{
	if( *pOfft == 0 ){
		return;
	}
	if( *pOfft >= SyBlobLength(pBuf) ){
		SyBlobReset(pBuf);
	}else{
		sxu32 nLeft = SyBlobLength(pBuf) - *pOfft;
		SyMemcpy(&((char *)SyBlobData(pBuf))[*pOfft],SyBlobData(pBuf),nLeft);
		pBuf->nByte = nLeft;
	}
	*pOfft = 0;
}
/*
 * One recv() worth of bytes into sRaw. Answers 1 when something arrived, 0 at
 * the end of the connection, -1 for a read error.
 */
static int HttpFill(http_private *pH)
{
	char zBuf[HTTP_CHUNK_READ];
	int n;
	if( pH->bEof || pH->sock == PH7_NET_INVALID_SOCKET ){
		return 0;
	}
	n = HttpRecv(pH,zBuf,(int)sizeof(zBuf));
	if( n == 0 ){
		pH->bEof = 1;
		/* php's notify_completed is not gated on the progress counter: a read
		 * that comes back with nothing ENDS the transfer whether or not a
		 * wrapper ever announced a size, which is why a connection that closes
		 * where a status line was due reports it before the failure. */
		PH7_StreamCtxCompleted(pH->pCtx);
		return 0;
	}
	if( n < 0 ){
		/* A timed-out or interrupted read ends the body here: php's wrapper has
		 * no retry either, and the bytes already in hand are the answer. */
		pH->bEof = 1;
		return -1;
	}
	HttpCompact(&pH->sRaw,&pH->nRawOfft);
	if( SyBlobAppend(&pH->sRaw,zBuf,(sxu32)n) != SXRET_OK ){
		return -1;
	}
	if( !(pH->bBody && pH->bChunked) ){
		/* php counts what the STREAM moved, and for a chunked body that is
		 * what came out of the dechunk filter rather than what went in -- so
		 * the framing bytes are counted here while the headers are being read
		 * and by the decoder itself once the body starts. */
		PH7_StreamCtxProgressAdd(pH->pCtx,(sxi64)n);
	}
	return 1;
}
/* How many unconsumed bytes sRaw is holding. */
static sxu32 HttpRawLeft(http_private *pH)
{
	return SyBlobLength(&pH->sRaw) > pH->nRawOfft
		? SyBlobLength(&pH->sRaw) - pH->nRawOfft : 0;
}
/*
 * One line of the header block, with its terminator removed. php accepts both
 * CRLF and a bare LF, and a header block that simply ENDS (the peer closed
 * before the blank line) is not an error -- it is a response with no body.
 *
 * Answers 1 for a line, 0 at the end of the connection.
 */
static int HttpReadLine(http_private *pH,SyBlob *pLine,int *pnTerm)
{
	SyBlobReset(pLine);
	if( pnTerm ){
		*pnTerm = 0;
	}
	for(;;){
		const char *zBase = (const char *)SyBlobData(&pH->sRaw);
		sxu32 n = HttpRawLeft(pH),i;
		for( i = 0 ; i < n ; ++i ){
			if( zBase[pH->nRawOfft + i] == '\n' ){
				sxu32 nCopy = i;
				if( nCopy > 0 && zBase[pH->nRawOfft + nCopy - 1] == '\r' ){
					nCopy--;
				}
				if( nCopy > 0 ){
					SyBlobAppend(pLine,&zBase[pH->nRawOfft],nCopy);
				}
				if( pnTerm ){
					/* The LF plus the CR before it, if there was one. */
					*pnTerm = (int)(i - nCopy) + 1;
				}
				pH->nRawOfft += i + 1;
				return 1;
			}
		}
		if( pH->bNoFill ){
			/* Mid-DRAIN: only what is already in hand may be read, and a line
			 * with no terminator yet is not a line -- it stays where it is for
			 * the read that will have the rest of it. */
			return 0;
		}
		if( HttpFill(pH) < 1 ){
			/* No terminator will ever arrive. Whatever is buffered is the last
			 * line, which is what makes php report a bodiless reply's first
			 * bytes as its `status line` -- and report them with NO trailing
			 * newline, since the line it read carried none. */
			if( n > 0 ){
				SyBlobAppend(pLine,&((const char *)SyBlobData(&pH->sRaw))[pH->nRawOfft],n);
				pH->nRawOfft += n;
				return 1;
			}
			return 0;
		}
	}
}
/*
 * Decode as much of the chunked body as the bytes ALREADY READ allow, never
 * touching the socket, and answer how many bytes came out. This is php's
 * `dechunk` FILTER: it runs over whatever the buffer holds, all of it, and
 * what it produced is one batch -- which is why the progress counter moves
 * once per socket read rather than once per chunk. A chunk EXTENSION
 * (`3;ext=1`) and the trailer headers after the final chunk are consumed here
 * and never seen.
 */
static sxu32 HttpDecodeBuffered(http_private *pH)
{
	SyBlob sLine;
	sxu32 nDone = 0;
	SyBlobInit(&sLine,&pH->pVm->sAllocator);
	pH->bNoFill = 1;
	while( !pH->bChunkDone ){
		if( pH->iChunkLeft < 0 ){
			/* UNSIGNED on purpose: a size line is whatever bytes arrived, and a
			 * hundred hex digits of it must wrap rather than overflow a signed
			 * accumulator. Anything past INT32_MAX is capped -- the connection
			 * ends long before, and "read to the end" is what both engines then
			 * do. */
			sxu64 iSize = 0;
			const char *zLine;
			sxu32 nLine,i;
			if( HttpReadLine(pH,&sLine,0) == 0 ){
				/* Only a partial size line, and nothing may be read to finish
				 * it: this batch is over, but the BODY is not. */
				break;
			}
			zLine = (const char *)SyBlobData(&sLine);
			nLine = SyBlobLength(&sLine);
			if( nLine == 0 ){
				/* The CRLF that closes the previous chunk's data. */
				continue;
			}
			for( i = 0 ; i < nLine && SyisHex(zLine[i]) ; ++i ){
				if( iSize > 0x7FFFFFFF ){
					continue; /* already capped; keep consuming the digits */
				}
				iSize = iSize * 16 + (sxu64)SyHexToint(zLine[i]);
			}
			if( iSize > 0x7FFFFFFF ){
				iSize = 0x7FFFFFFF;
			}
			if( i == 0 ){
				/* Not a size line at all: the framing is broken and php's
				 * filter stops there rather than guessing. */
				pH->bChunkDone = 1;
				break;
			}
			if( iSize == 0 ){
				/* The final chunk. Its trailer headers run to the blank line
				 * and belong to nobody. */
				while( HttpReadLine(pH,&sLine,0) == 1 && SyBlobLength(&sLine) > 0 ){
					;
				}
				pH->bChunkDone = 1;
				break;
			}
			pH->iChunkLeft = (sxi64)iSize;
		}
		if( HttpRawLeft(pH) == 0 ){
			break; /* the chunk is owed bytes that have not arrived yet */
		}
		{
			sxu32 nHave = HttpRawLeft(pH);
			sxu32 nTake = (sxu32)(pH->iChunkLeft < (sxi64)nHave ? pH->iChunkLeft : nHave);
			HttpCompact(&pH->sOut,&pH->nOutOfft);
			SyBlobAppend(&pH->sOut,
				&((const char *)SyBlobData(&pH->sRaw))[pH->nRawOfft],nTake);
			pH->nRawOfft += nTake;
			pH->iChunkLeft -= nTake;
			nDone += nTake;
			if( pH->iChunkLeft == 0 ){
				pH->iChunkLeft = -1;
			}
		}
	}
	pH->bNoFill = 0;
	SyBlobRelease(&sLine);
	return nDone;
}
/*
 * Pump the decoder until sOut can serve nWant bytes or the body ends, reading
 * the socket when it must -- and reporting each read's decoded output as php's
 * stream layer does, once per read.
 */
static void HttpPumpChunks(http_private *pH,sxu32 nWant)
{
	for(;;){
		sxu32 nDec = HttpDecodeBuffered(pH);
		if( nDec > 0 ){
			PH7_StreamCtxProgressAdd(pH->pCtx,(sxi64)nDec);
		}
		if( pH->bChunkDone || SyBlobLength(&pH->sOut) - pH->nOutOfft >= nWant ){
			break;
		}
		if( HttpFill(pH) < 1 ){
			pH->bChunkDone = 1;
			break;
		}
	}
}
/*
 * What a reader could take right now -- php's `writepos - readpos`, the bytes
 * its stream buffer is holding. A wrapper frame CREDITS this to the progress
 * counter the moment it arms one, which is why a body that arrived in the same
 * recv() as its headers is reported before anything has read a byte.
 */
static sxi64 HttpBuffered(http_private *pH)
{
	if( pH->bChunked ){
		return (sxi64)(SyBlobLength(&pH->sOut) > pH->nOutOfft
			? SyBlobLength(&pH->sOut) - pH->nOutOfft : 0);
	}
	return (sxi64)HttpRawLeft(pH);
}
/* ------------------------------------------------------------------------- */
/* The request                                                                 */
/* ------------------------------------------------------------------------- */
/* php's own trim set, which is what the header block's two ends are cut with. */
static int HttpIsTrimByte(char c)
{
	return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0 || c == 0x0B;
}
/*
 * Does the script's own header block already carry this header? php compares
 * case-insensitively at the START of a line, which is what lets a caller take
 * over php's Host, Connection, User-Agent, Content-Length, Content-Type and
 * Authorization slots.
 */
static int HttpUserHas(SyBlob *pHdrs,const char *zName)
{
	const char *zIn = (const char *)SyBlobData(pHdrs);
	sxu32 nIn = SyBlobLength(pHdrs),nName = (sxu32)SyStrlen(zName);
	sxu32 i = 0;
	while( i < nIn ){
		sxu32 nStart = i;
		while( i < nIn && zIn[i] != '\n' ){
			i++;
		}
		if( i - nStart >= nName && SyStrnicmp(&zIn[nStart],zName,nName) == 0 ){
			return 1;
		}
		i++;
	}
	return 0;
}
/*
 * The `header` context option, in the two shapes php reads: one string (whose
 * own line breaks separate the headers) or an ARRAY of them, whose STRING
 * entries are joined with CRLF and whose other entries are dropped. Anything
 * that is neither -- an int, a float, an object -- is ignored in silence.
 *
 * php then trims the WHOLE block at both ends and emits what is left verbatim.
 * It does not touch the inside, which is worth being exact about: a blank line
 * in the middle ENDS the request's header block, and everything the script put
 * after it becomes the request BODY.
 */
static void HttpCollectUserHeaders(ph7_vm *pVm,ph7_value *pOpt,SyBlob *pHdrs)
{
	SyBlob sJoin;
	const char *zIn;
	sxu32 nIn,nStart;
	if( pOpt == 0 ){
		return;
	}
	SyBlobInit(&sJoin,&pVm->sAllocator);
	if( pOpt->iFlags & MEMOBJ_HASHMAP ){
		ph7_hashmap *pMap = (ph7_hashmap *)pOpt->x.pOther;
		ph7_hashmap_node *pEntry;
		pMap->pCurNode = PH7_HashmapFirst(pMap);
		while( (pEntry = PH7_HashmapGetNextEntry(pMap)) != 0 ){
			ph7_value *pVal = HashmapExtractNodeValue(pEntry);
			if( pVal && (pVal->iFlags & MEMOBJ_STRING) ){
				SyBlobAppend(&sJoin,SyBlobData(&pVal->sBlob),SyBlobLength(&pVal->sBlob));
				SyBlobAppend(&sJoin,"\r\n",sizeof("\r\n")-1);
			}
		}
	}else if( pOpt->iFlags & MEMOBJ_STRING ){
		SyBlobAppend(&sJoin,SyBlobData(&pOpt->sBlob),SyBlobLength(&pOpt->sBlob));
	}
	zIn = (const char *)SyBlobData(&sJoin);
	nIn = SyBlobLength(&sJoin);
	nStart = 0;
	while( nStart < nIn && HttpIsTrimByte(zIn[nStart]) ){
		nStart++;
	}
	while( nIn > nStart && HttpIsTrimByte(zIn[nIn-1]) ){
		nIn--;
	}
	if( nIn > nStart ){
		SyBlobAppend(pHdrs,&zIn[nStart],nIn - nStart);
		SyBlobAppend(pHdrs,"\r\n",sizeof("\r\n")-1);
	}
	SyBlobRelease(&sJoin);
}
/* An `http` context option by name, or 0. */
static ph7_value * HttpOpt(phl_stream_ctx *pCtx,const char *zName)
{
	return pCtx ? PH7_StreamCtxOption(pCtx,"http",zName) : 0;
}
/*
 * The three readers below all work on a COPY. Every ph7_value_to_*() converts
 * its argument in place, and these arguments are the script's own context
 * entries -- reading `protocol_version` as a number must not leave a FLOAT
 * where the script put a string, which stream_context_get_options() would then
 * answer.
 */
static sxi64 HttpOptInt(ph7_vm *pVm,ph7_value *pVal,sxi64 iDefault)
{
	ph7_value sCopy;
	sxi64 iOut;
	if( pVal == 0 ){
		return iDefault;
	}
	PH7_MemObjInit(pVm,&sCopy);
	PH7_MemObjLoad(pVal,&sCopy);
	iOut = ph7_value_to_int64(&sCopy);
	PH7_MemObjRelease(&sCopy);
	return iOut;
}
static int HttpOptBool(ph7_vm *pVm,ph7_value *pVal,int bDefault)
{
	ph7_value sCopy;
	int bOut;
	if( pVal == 0 ){
		return bDefault;
	}
	PH7_MemObjInit(pVm,&sCopy);
	PH7_MemObjLoad(pVal,&sCopy);
	bOut = ph7_value_to_bool(&sCopy) != 0;
	PH7_MemObjRelease(&sCopy);
	return bOut;
}
static double HttpOptReal(ph7_vm *pVm,ph7_value *pVal,double rDefault)
{
	ph7_value sCopy;
	double rOut;
	if( pVal == 0 ){
		return rDefault;
	}
	PH7_MemObjInit(pVm,&sCopy);
	PH7_MemObjLoad(pVal,&sCopy);
	rOut = ph7_value_to_double(&sCopy);
	PH7_MemObjRelease(&sCopy);
	return rOut;
}
/* An ini directive's text, appended to pOut; answers 1 when the directive
 * carries a VALUE at all (php's unset directive is a third state, and `from`
 * is emitted for an EMPTY value but not for an absent one). */
static int HttpIniStr(ph7_vm *pVm,const char *zName,SyBlob *pOut)
{
	if( PH7_VmIniIsUnset(pVm,zName) ){
		return 0;
	}
	SyBlobReset(pOut);
	PH7_VmIniGetStr(pVm,zName,pOut);
	return 1;
}
/* base64 of "user:pass" for the Authorization header php builds out of a URL's
 * userinfo. */
static sxi32 HttpB64Consumer(const void *pData,unsigned int nLen,void *pUserData)
{
	return SyBlobAppend((SyBlob *)pUserData,pData,nLen);
}
/*
 * Compose the request php would put on the wire.
 *
 * The slot order is derived, not invented: request line, the URL's
 * Authorization, the `from` ini, Host, Connection, User-Agent, the automatic
 * Content-Length, the script's own headers, and last the automatic
 * Content-Type. A body follows the blank line.
 */
/* The port an unspelled URL of this scheme is asking for. */
static int HttpDefaultPort(int bTls)
{
	return bTls ? 443 : 80;
}
/*
 * php's port rule: whatever the URL spells, else the scheme's own default.
 */
static int HttpUriPort(SyhttpUri *pUri,int bTls)
{
	sxi32 iPort = 0;
	if( SyStringLength(&pUri->sPort) < 1 ){
		return HttpDefaultPort(bTls);
	}
	SyStrToInt32(pUri->sPort.zString,pUri->sPort.nByte,(void *)&iPort,0);
	return iPort > 0 ? (int)iPort : HttpDefaultPort(bTls);
}
/*
 * The one `Proxy-Authorization:` line among the script's own headers, as php
 * copies it onto a CONNECT request.
 *
 * php scans the `header` option itself here rather than reusing the block it
 * builds for the origin request: an ARRAY is walked entry by entry and the
 * FIRST entry carrying one wins, a string is walked line by line, and the line
 * is taken verbatim from its name to its terminator -- leading blanks skipped,
 * nothing else touched. A name that merely STARTS with it does not count: the
 * length up to the colon has to be the whole of `Proxy-Authorization:`.
 */
static int HttpProxyAuthLine(const char *zIn,sxu32 nIn,SyBlob *pOut)
{
	sxu32 i = 0;
	static const sxu32 nName = sizeof("Proxy-Authorization:")-1;
	while( i < nIn ){
		sxu32 nStart,nColon,nEnd;
		while( i < nIn && (zIn[i] == ' ' || zIn[i] == '\t') ){
			i++;
		}
		nStart = i;
		while( i < nIn && zIn[i] != ':' && zIn[i] != '\r' && zIn[i] != '\n' ){
			i++;
		}
		nColon = i;
		if( i < nIn && zIn[i] == ':' ){
			i++;
			while( i < nIn && zIn[i] != '\r' && zIn[i] != '\n' ){
				i++;
			}
			nEnd = i;
			if( nColon + 1 - nStart == nName
			 && SyStrnicmp(&zIn[nStart],"Proxy-Authorization:",nName) == 0 ){
				SyBlobAppend(pOut,&zIn[nStart],nEnd - nStart);
				SyBlobAppend(pOut,"\r\n",sizeof("\r\n")-1);
				return 1;
			}
		}
		while( i < nIn && zIn[i] != '\r' && zIn[i] != '\n' ){
			i++;
		}
		while( i < nIn && (zIn[i] == '\r' || zIn[i] == '\n') ){
			i++;
		}
	}
	return 0;
}
/* That line, wherever the `header` option keeps it. */
static int HttpProxyAuth(ph7_value *pOpt,SyBlob *pOut)
{
	if( pOpt == 0 ){
		return 0;
	}
	if( pOpt->iFlags & MEMOBJ_HASHMAP ){
		ph7_hashmap *pMap = (ph7_hashmap *)pOpt->x.pOther;
		ph7_hashmap_node *pEntry;
		pMap->pCurNode = PH7_HashmapFirst(pMap);
		while( (pEntry = PH7_HashmapGetNextEntry(pMap)) != 0 ){
			ph7_value *pVal = HashmapExtractNodeValue(pEntry);
			if( pVal && (pVal->iFlags & MEMOBJ_STRING)
			 && HttpProxyAuthLine((const char *)SyBlobData(&pVal->sBlob),
					SyBlobLength(&pVal->sBlob),pOut) ){
				return 1;
			}
		}
		return 0;
	}
	if( (pOpt->iFlags & MEMOBJ_STRING) == 0 ){
		return 0;
	}
	return HttpProxyAuthLine((const char *)SyBlobData(&pOpt->sBlob),
		SyBlobLength(&pOpt->sBlob),pOut);
}
/*
 * Drop the first `Proxy-Authorization:` line from a header block. It addressed
 * the PROXY, and a tunnelled request is addressed to the origin -- php sends it
 * on the CONNECT and takes it back out of everything behind the tunnel.
 */
static void HttpDropProxyAuth(ph7_vm *pVm,SyBlob *pHdrs)
{
	SyBlob sKeep;
	const char *zIn = (const char *)SyBlobData(pHdrs);
	sxu32 nIn = SyBlobLength(pHdrs),i = 0;
	int bDropped = 0;
	SyBlobInit(&sKeep,&pVm->sAllocator);
	while( i < nIn ){
		sxu32 nStart = i;
		while( i < nIn && zIn[i] != '\n' ){
			i++;
		}
		if( i < nIn ){
			i++; /* the LF belongs to the line it ends */
		}
		if( !bDropped && i - nStart >= sizeof("proxy-authorization:")-1
		 && SyStrnicmp(&zIn[nStart],"Proxy-Authorization:",
				sizeof("Proxy-Authorization:")-1) == 0 ){
			bDropped = 1;
			continue;
		}
		SyBlobAppend(&sKeep,&zIn[nStart],i - nStart);
	}
	if( bDropped ){
		SyBlobReset(pHdrs);
		SyBlobAppend(pHdrs,SyBlobData(&sKeep),SyBlobLength(&sKeep));
	}
	SyBlobRelease(&sKeep);
}
static void HttpBuildRequest(ph7_vm *pVm,phl_stream_ctx *pCtx,SyhttpUri *pUri,int bTls,
	const char *zTarget,int nTarget,SyBlob *pOut,const char *zMethod,int nMethod,
	const char *zBody,int nBody,int bTunnel)
{
	SyBlob sUser,sTmp;
	ph7_value *pOptV;
	SyBlobInit(&sUser,&pVm->sAllocator);
	SyBlobInit(&sTmp,&pVm->sAllocator);
	HttpCollectUserHeaders(pVm,HttpOpt(pCtx,"header"),&sUser);
	if( bTunnel ){
		HttpDropProxyAuth(pVm,&sUser);
	}
	/* Request line. */
	SyBlobAppend(pOut,zMethod,(sxu32)nMethod);
	SyBlobAppend(pOut," ",1);
	SyBlobAppend(pOut,zTarget,(sxu32)nTarget);
	SyBlobAppend(pOut," HTTP/",sizeof(" HTTP/")-1);
	/* php reads the version as a DOUBLE and prints it with ONE decimal, so a
	 * string is converted rather than passed through: `'2.0'` is 2.0, an ARRAY
	 * is 1.0, and `null` is 0.0 -- each of which reaches the wire. */
	SyBlobFormat(pOut,"%.1f",HttpOptReal(pVm,HttpOpt(pCtx,"protocol_version"),1.1));
	SyBlobAppend(pOut,"\r\n",sizeof("\r\n")-1);
	/* The URL's own credentials, which a script-supplied Authorization wins
	 * over. php base64s `user:pass` verbatim -- it decodes neither half. */
	if( SyStringLength(&pUri->sUser) > 0 && !HttpUserHas(&sUser,"authorization:") ){
		SyBlobReset(&sTmp);
		SyBlobAppend(&sTmp,pUri->sUser.zString,pUri->sUser.nByte);
		SyBlobAppend(&sTmp,":",1);
		if( SyStringLength(&pUri->sPass) > 0 ){
			SyBlobAppend(&sTmp,pUri->sPass.zString,pUri->sPass.nByte);
		}
		SyBlobAppend(pOut,"Authorization: Basic ",sizeof("Authorization: Basic ")-1);
		SyBase64Encode((const char *)SyBlobData(&sTmp),SyBlobLength(&sTmp),
			HttpB64Consumer,pOut);
		SyBlobAppend(pOut,"\r\n",sizeof("\r\n")-1);
	}
	/* php's `from` ini is a From: header whenever the directive has a value at
	 * all -- an EMPTY one still writes the header, which is not how the
	 * user_agent directive below behaves. */
	if( HttpIniStr(pVm,"from",&sTmp) ){
		SyBlobAppend(pOut,"From: ",sizeof("From: ")-1);
		SyBlobAppend(pOut,SyBlobData(&sTmp),SyBlobLength(&sTmp));
		SyBlobAppend(pOut,"\r\n",sizeof("\r\n")-1);
	}
	if( !HttpUserHas(&sUser,"host:") ){
		/* The port is named only when it is not the SCHEME's own -- so an
		 * https:// URL on 443 is as bare as an http:// one on 80. php reads
		 * the port as a NUMBER and prints that, which is why a URL spelling
		 * `:0080` still names no port here. */
		int iPort = HttpUriPort(pUri,bTls);
		SyBlobAppend(pOut,"Host: ",sizeof("Host: ")-1);
		SyBlobAppend(pOut,pUri->sHost.zString,pUri->sHost.nByte);
		if( iPort != HttpDefaultPort(bTls) ){
			SyBlobFormat(pOut,":%d",iPort);
		}
		SyBlobAppend(pOut,"\r\n",sizeof("\r\n")-1);
	}
	if( !HttpUserHas(&sUser,"connection:") ){
		SyBlobAppend(pOut,"Connection: close\r\n",sizeof("Connection: close\r\n")-1);
	}
	if( !HttpUserHas(&sUser,"user-agent:") ){
		pOptV = HttpOpt(pCtx,"user_agent");
		SyBlobReset(&sTmp);
		if( pOptV && (pOptV->iFlags & MEMOBJ_STRING) ){
			SyBlobAppend(&sTmp,SyBlobData(&pOptV->sBlob),SyBlobLength(&pOptV->sBlob));
		}else{
			HttpIniStr(pVm,"user_agent",&sTmp);
		}
		if( SyBlobLength(&sTmp) > 0 ){
			SyBlobAppend(pOut,"User-Agent: ",sizeof("User-Agent: ")-1);
			SyBlobAppend(pOut,SyBlobData(&sTmp),SyBlobLength(&sTmp));
			SyBlobAppend(pOut,"\r\n",sizeof("\r\n")-1);
		}
	}
	if( nBody > 0 && !HttpUserHas(&sUser,"content-length:") ){
		SyBlobFormat(pOut,"Content-Length: %d\r\n",nBody);
	}
	SyBlobAppend(pOut,SyBlobData(&sUser),SyBlobLength(&sUser));
	if( nBody > 0 && !HttpUserHas(&sUser,"content-type:") ){
		SyString sCaller;
		SyBlobAppend(pOut,"Content-Type: application/x-www-form-urlencoded\r\n",
			sizeof("Content-Type: application/x-www-form-urlencoded\r\n")-1);
		/* php SAYS so, once per request it composes: an E_NOTICE under the name
		 * of whatever function is doing the opening. */
		SyStringInitFromBuf(&sCaller,pVm->zOpenCaller ? pVm->zOpenCaller : "",
			pVm->zOpenCaller ? SyStrlen(pVm->zOpenCaller) : 0);
		PH7_VmThrowError(pVm,pVm->zOpenCaller ? &sCaller : 0,PH7_CTX_NOTICE,
			"Content-type not specified assuming application/x-www-form-urlencoded");
	}
	SyBlobAppend(pOut,"\r\n",sizeof("\r\n")-1);
	if( nBody > 0 ){
		SyBlobAppend(pOut,zBody,(sxu32)nBody);
	}
	SyBlobRelease(&sUser);
	SyBlobRelease(&sTmp);
}
/* ------------------------------------------------------------------------- */
/* The exchange                                                                */
/* ------------------------------------------------------------------------- */
/*
 * php's failure text for an open in flight. The reason has to outlive this
 * call, so it is composed into the VM's own buffer.
 */
static void HttpFail(ph7_vm *pVm,const char *zText,int nText)
{
	sxu32 nCopy = (sxu32)(nText < 0 ? (int)SyStrlen(zText) : nText);
	if( nCopy >= sizeof(pVm->zOpenErrBuf) ){
		nCopy = sizeof(pVm->zOpenErrBuf) - 1;
	}
	SyMemcpy(zText,pVm->zOpenErrBuf,nCopy);
	pVm->zOpenErrBuf[nCopy] = 0;
	PH7_StreamSetOpenError(pVm,pVm->zOpenErrBuf);
}
/*
 * The request TARGET: the URL's path and query, `/` when it has neither, and
 * the whole URL when `request_fulluri` says so (which is what a proxy that
 * insists on absolute-form gets).
 */
static void HttpRequestTarget(SyhttpUri *pUri,const char *zUrl,int nUrl,
	int bFullUri,SyBlob *pOut)
{
	SyBlobReset(pOut);
	if( bFullUri ){
		SyBlobAppend(pOut,zUrl,(sxu32)nUrl);
		return;
	}
	if( SyStringLength(&pUri->sPath) < 1 ){
		SyBlobAppend(pOut,"/",1);
	}else{
		SyBlobAppend(pOut,pUri->sPath.zString,pUri->sPath.nByte);
	}
	if( SyStringLength(&pUri->sQuery) > 0 ){
		SyBlobAppend(pOut,"?",1);
		SyBlobAppend(pOut,pUri->sQuery.zString,pUri->sQuery.nByte);
	}
}
/*
 * Where a `Location:` points, as an absolute `http://…` URL.
 *
 * php recognizes exactly two shapes: one with a scheme (taken whole, host and
 * all) and one starting with `/` (the path, on the same host). Everything else
 * is joined to the CURRENT path, up to and including its last `/`, with another
 * `/` between -- so `/a/b` + `rel` is `/a//rel`, which php does not normalize.
 * A path that is just `/` joins directly, and so does an empty one. A Location
 * of at most one byte is never joined: php puts it straight under the root, so
 * `x` is `/x` and an empty one is `/` (php 8.5.11 settled that last case, which
 * earlier builds answered from a read past the end of the header).
 */
static void HttpResolveLocation(SyhttpUri *pUri,int bTls,const char *zLoc,sxu32 nLoc,SyBlob *pOut)
{
	sxu32 i;
	SyBlobReset(pOut);
	for( i = 0 ; i + 2 < nLoc ; ++i ){
		if( zLoc[i] == ':' && zLoc[i+1] == '/' && zLoc[i+2] == '/' ){
			/* An absolute URL. php takes it as written, whatever the scheme --
			 * an unsupported one then fails at the device lookup. */
			SyBlobAppend(pOut,zLoc,nLoc);
			return;
		}
		if( zLoc[i] == '/' || zLoc[i] == '?' || zLoc[i] == '#' ){
			break;
		}
	}
	/* The URL this hop was reached by keeps its scheme: php rebuilds a
	 * relative Location against the CURRENT one, so a redirect inside an
	 * https:// exchange stays on TLS. */
	SyBlobAppend(pOut,bTls ? "https://" : "http://",bTls ? sizeof("https://")-1 : sizeof("http://")-1);
	if( SyStringLength(&pUri->sUser) > 0 ){
		SyBlobAppend(pOut,pUri->sUser.zString,pUri->sUser.nByte);
		if( SyStringLength(&pUri->sPass) > 0 ){
			SyBlobAppend(pOut,":",1);
			SyBlobAppend(pOut,pUri->sPass.zString,pUri->sPass.nByte);
		}
		SyBlobAppend(pOut,"@",1);
	}
	SyBlobAppend(pOut,pUri->sHost.zString,pUri->sHost.nByte);
	if( HttpUriPort(pUri,bTls) != HttpDefaultPort(bTls) ){
		SyBlobFormat(pOut,":%d",HttpUriPort(pUri,bTls));
	}
	if( nLoc > 0 && zLoc[0] == '/' ){
		SyBlobAppend(pOut,zLoc,nLoc);
		return;
	}
	if( nLoc < 2 ){
		SyBlobAppend(pOut,"/",1);
		SyBlobAppend(pOut,zLoc,nLoc);
		return;
	}
	{
		const char *zPath = pUri->sPath.zString;
		sxu32 nPath = pUri->sPath.nByte,nKeep = 0;
		for( i = 0 ; i < nPath ; ++i ){
			if( zPath[i] == '/' ){
				nKeep = i + 1;
			}
		}
		if( nKeep < 2 ){
			/* The path is `/` or has no directory part at all: php joins with
			 * a single separator. */
			SyBlobAppend(pOut,"/",1);
		}else{
			SyBlobAppend(pOut,zPath,nKeep);
			SyBlobAppend(pOut,"/",1);
		}
		SyBlobAppend(pOut,zLoc,nLoc);
	}
}
/* Is this header line the named one? The name carries its own colon. */
static int HttpHeaderIs(const char *zLine,sxu32 nLine,const char *zName,sxu32 nName)
{
	return nLine >= nName && SyStrnicmp(zLine,zName,nName) == 0;
}
/*
 * The two headers php reports to a context's `notification` callback, told
 * apart by what each one SENDS: `Content-Type` sends its VALUE with the blanks
 * after the colon skipped, and `Content-Length` sends the whole LINE with the
 * size beside it. The size is announced only when the value is a plain run of
 * DIGITS -- `+5`, `2x` and an empty one are no announcement at all, where `007`
 * is seven -- and a run too wide for the clock saturates rather than wrapping.
 */
static void HttpNotifyHeader(http_private *pH,const char *zLine,sxu32 nLine)
{
	sxu32 i;
	if( HttpHeaderIs(zLine,nLine,"Content-Type:",sizeof("Content-Type:")-1) ){
		i = sizeof("Content-Type:")-1;
		while( i < nLine && (zLine[i] == ' ' || zLine[i] == '\t') ){
			i++;
		}
		PH7_StreamCtxNotify(pH->pCtx,PHL_STREAM_NOTIFY_MIME_TYPE_IS,
			PHL_STREAM_NOTIFY_SEVERITY_INFO,&zLine[i],(int)(nLine - i),0,0,0);
		return;
	}
	if( HttpHeaderIs(zLine,nLine,"Content-Length:",sizeof("Content-Length:")-1) ){
		sxu64 iSize = 0;
		sxu32 nDigit = 0;
		int bOver = 0;
		i = sizeof("Content-Length:")-1;
		while( i < nLine && (zLine[i] == ' ' || zLine[i] == '\t') ){
			i++;
		}
		for( ; i < nLine ; ++i ){
			if( zLine[i] < '0' || zLine[i] > '9' ){
				return; /* not a size php would announce */
			}
			if( !bOver && iSize <= ((sxu64)SXI64_HIGH - (sxu64)(zLine[i] - '0')) / 10 ){
				iSize = iSize * 10 + (sxu64)(zLine[i] - '0');
			}else{
				/* php reads this one with strtol, which SATURATES: a run too
				 * wide for the clock is the ceiling itself, not a wrap and not
				 * a refusal. */
				bOver = 1;
			}
			nDigit++;
		}
		if( nDigit < 1 ){
			return;
		}
		if( bOver ){
			iSize = (sxu64)SXI64_HIGH;
		}
		pH->iFileSize = (sxi64)iSize;
		PH7_StreamCtxNotify(pH->pCtx,PHL_STREAM_NOTIFY_FILE_SIZE_IS,
			PHL_STREAM_NOTIFY_SEVERITY_INFO,zLine,(int)nLine,0,0,(sxi64)iSize);
	}
}
/*
 * Read one whole response: its status line, its header block, and whatever of
 * the body arrived with them.
 *
 * Answers the status code php would compute -- `atoi(line + 9)`, which is 0 for
 * anything shorter than ten bytes and for a line whose digits sit elsewhere --
 * and fills *pzStatus with the raw status line, which is what php's failure
 * names. A 1xx is swallowed here and the next response read in its place, along
 * with the headers it had already recorded.
 */
static int HttpReadResponse(http_private *pH,SyBlob *pHdrs,SyBlob *pStatus,
	SyBlob *pLocation,int *pbHasLocation,int *pbAnyLine)
{
	SyBlob sLine,sNext;
	int iCode = 0,nTerm = 0,nNextTerm = 0,bStale,bDiscard = 0;
	SyBlobInit(&sLine,&pH->pVm->sAllocator);
	SyBlobInit(&sNext,&pH->pVm->sAllocator);
	*pbHasLocation = 0;
	for(;;){
		sxu32 nHdrStart = SyBlobLength(pHdrs);
		bStale = 0;
		pH->iFileSize = 0;
		/* php reads every line into ONE buffer and does not clear it when the
		 * read fails, so a connection that ends where a status line was due
		 * reports the LAST line it did read -- which after an informational
		 * response is that response's own blank line. */
		if( HttpReadLine(pH,&sNext,&nNextTerm) ){
			SyBlobReset(&sLine);
			SyBlobAppend(&sLine,SyBlobData(&sNext),SyBlobLength(&sNext));
			nTerm = nNextTerm;
			if( SyBlobLength(&sLine) > HTTP_STATUS_LINE_MAX ){
				/* php reads the STATUS line into a 128-byte stack buffer and
				 * throws the rest of that line away -- a header line, read into
				 * a buffer it allocates, has no such cap. A line that hit the
				 * cap carried no terminator either. */
				sLine.nByte = HTTP_STATUS_LINE_MAX;
				nTerm = 0;
			}
			*pbAnyLine = 1;
		}else{
			bStale = 1;
			if( !*pbAnyLine ){
				/* Nothing was ever read: there is no line to report and php's
				 * header array stays EMPTY rather than gaining a blank entry. */
				break;
			}
		}
		/* php's refusal prints the status line AS READ, terminator and all --
		 * so a reply that simply ran out of bytes is named with no newline
		 * after it, and an ordinary one keeps the CRLF it arrived with. */
		SyBlobReset(pStatus);
		SyBlobAppend(pStatus,SyBlobData(&sLine),SyBlobLength(&sLine));
		if( nTerm == 2 ){
			SyBlobAppend(pStatus,"\r\n",sizeof("\r\n")-1);
		}else if( nTerm == 1 ){
			SyBlobAppend(pStatus,"\n",1);
		}
		iCode = 0;
		if( SyBlobLength(&sLine) > 9 ){
			sxi32 iTmp = 0;
			SyStrToInt32(&((const char *)SyBlobData(&sLine))[9],
				SyBlobLength(&sLine) - 9,(void *)&iTmp,0);
			iCode = (int)iTmp;
		}
		SyBlobAppend(pHdrs,SyBlobData(&sLine),SyBlobLength(&sLine));
		SyBlobAppend(pHdrs,"\n",1);
		bDiscard = iCode >= 100 && iCode < 200 && iCode != 101;
		if( !bDiscard && (iCode < 200 || iCode >= 400) ){
			/* php tells the notifier about a status it will not open for as
			 * soon as it has READ it -- before the header block, and whatever
			 * `ignore_errors` says, so the callback hears about a 404 the
			 * caller went on to read anyway. The text is the status line as it
			 * arrived, terminator and all, and the code is beside it: 0 for a
			 * line whose digits are not where php looks. An informational
			 * response php DISCARDS is not one of these; the line it fails on
			 * after one is the blank line it kept. */
			PH7_StreamCtxNotify(pH->pCtx,PHL_STREAM_NOTIFY_FAILURE,
				PHL_STREAM_NOTIFY_SEVERITY_ERR,(const char *)SyBlobData(pStatus),
				(int)SyBlobLength(pStatus),iCode,0,0);
		}
		if( bStale ){
			break;
		}
		/* The header block. A continuation line (one opening with a space or a
		 * tab) belongs to the header before it, joined by a single space. */
		for(;;){
			const char *zLine;
			sxu32 nLine,nColon;
			if( HttpReadLine(pH,&sNext,&nNextTerm) == 0 ){
				break;
			}
			SyBlobReset(&sLine);
			SyBlobAppend(&sLine,SyBlobData(&sNext),SyBlobLength(&sNext));
			nTerm = nNextTerm;
			zLine = (const char *)SyBlobData(&sLine);
			nLine = SyBlobLength(&sLine);
			/* php right-trims a HEADER line -- and only a header line: the
			 * status line above keeps whatever trailing blanks it arrived
			 * with. Done after the length is taken, so a line of nothing but
			 * blanks is still the CONTINUATION its first byte makes it. */
			while( nLine > 0 && (zLine[nLine-1] == ' ' || zLine[nLine-1] == '\t')
			    && !(zLine[0] == ' ' || zLine[0] == '\t') ){
				nLine--;
			}
			if( nLine < 1 ){
				break; /* the blank line: the body starts here */
			}
			if( zLine[0] == ' ' || zLine[0] == '\t' ){
				sxu32 i = 0;
				while( i < nLine && (zLine[i] == ' ' || zLine[i] == '\t') ){
					i++;
				}
				while( nLine > i && (zLine[nLine-1] == ' ' || zLine[nLine-1] == '\t') ){
					nLine--;
				}
				/* Back over the separator the previous line closed with: the
				 * two are ONE header, joined by a single space whatever the
				 * continuation was indented with. */
				if( pHdrs->nByte > 0 ){
					pHdrs->nByte--;
				}
				SyBlobAppend(pHdrs," ",1);
				SyBlobAppend(pHdrs,&zLine[i],nLine - i);
				SyBlobAppend(pHdrs,"\n",1);
				continue;
			}
			for( nColon = 0 ; nColon < nLine && zLine[nColon] != ':' ; ++nColon ){
				;
			}
			if( nColon >= nLine ){
				/* php refuses the whole response for a header line with no
				 * colon in it, and says so in exactly these words. */
				HttpFail(pH->pVm,
					"HTTP invalid response format (no colon in header line)!",-1);
				SyBlobRelease(&sLine);
				SyBlobRelease(&sNext);
				return -1;
			}
			if( nColon == sizeof("Transfer-Encoding")-1
			 && !pH->pVm->bHttpGetHeaders
			 && SyStrnicmp(zLine,"Transfer-Encoding",sizeof("Transfer-Encoding")-1) == 0 ){
				sxu32 nOfft;
				if( SyBlobSearch(&zLine[nColon],nLine - nColon,"chunked",
						sizeof("chunked")-1,&nOfft) == SXRET_OK ){
					/* php frames the body with its dechunk filter and drops
					 * the header that asked for it: a script reading the
					 * response headers never sees this line. */
					pH->bChunked = 1;
					pH->iChunkLeft = -1;
					continue;
				}
			}
			if( nColon == sizeof("Location")-1
			 && SyStrnicmp(zLine,"Location",sizeof("Location")-1) == 0 ){
				/* php trims the value at BOTH ends before resolving it. */
				sxu32 i = nColon + 1,nStop = nLine;
				while( i < nStop && HttpIsTrimByte(zLine[i]) ){
					i++;
				}
				while( nStop > i && HttpIsTrimByte(zLine[nStop-1]) ){
					nStop--;
				}
				SyBlobReset(pLocation);
				SyBlobAppend(pLocation,&zLine[i],nStop - i);
				*pbHasLocation = 1;
			}
			if( !bDiscard ){
				/* php drops an informational response WHOLE -- the headers it
				 * carried are never looked at, so a `Content-Type` on a 100 is
				 * not a mime type anybody is told about. */
				HttpNotifyHeader(pH,zLine,nLine);
			}
			SyBlobAppend(pHdrs,zLine,nLine);
			SyBlobAppend(pHdrs,"\n",1);
		}
		if( bDiscard ){
			/* An informational response is not the answer: php drops it, drops
			 * the headers it collected for it, and reads the next one. 101 is
			 * php's one exception -- a protocol SWITCH is the last thing that
			 * will ever be spoken as HTTP on this connection, so there is no
			 * next response to read and php reports the 101 itself. */
			pHdrs->nByte = nHdrStart;
			pH->bChunked = 0;
			*pbHasLocation = 0;
			continue;
		}
		break;
	}
	SyBlobRelease(&sLine);
	SyBlobRelease(&sNext);
	return iCode;
}
/* Release everything the handle owns; the handle itself goes with it. */
static void HttpFree(http_private *pH)
{
	if( pH == 0 ){
		return;
	}
	HttpDisconnect(pH);
	SyBlobRelease(&pH->sRaw);
	SyBlobRelease(&pH->sOut);
	SyBlobRelease(&pH->sHdrs);
	SyMemBackendFree(&pH->pVm->sAllocator,pH);
}
/*
 * Ask an already-dialled proxy to open a tunnel to the origin, and read its
 * answer off.
 *
 * php's CONNECT is the shortest request it ever writes: the request LINE, an
 * optional `Proxy-Authorization:` lifted out of the script's own headers, and
 * the blank line. No Host, no User-Agent, no `http` context option of any kind,
 * and the version is a fixed `HTTP/1.0` rather than the one the exchange behind
 * the tunnel will use.
 *
 * The reply is read and DROPPED -- php looks at neither the status line nor the
 * headers, so a proxy that refuses with 407 is told apart from one that agreed
 * only by the handshake that follows failing. Answers PH7_OK once the reply's
 * blank line has gone by, the caller naming the failure.
 */
static int HttpTunnel(http_private *pH,SyhttpUri *pOrigin,phl_stream_ctx *pCtx)
{
	SyBlob sReq,sLine;
	int rc = PH7_OK;
	SyBlobInit(&sReq,&pH->pVm->sAllocator);
	SyBlobInit(&sLine,&pH->pVm->sAllocator);
	SyBlobAppend(&sReq,"CONNECT ",sizeof("CONNECT ")-1);
	SyBlobAppend(&sReq,pOrigin->sHost.zString,pOrigin->sHost.nByte);
	SyBlobFormat(&sReq,":%d",HttpUriPort(pOrigin,1));
	SyBlobAppend(&sReq," HTTP/1.0\r\n",sizeof(" HTTP/1.0\r\n")-1);
	HttpProxyAuth(HttpOpt(pCtx,"header"),&sReq);
	SyBlobAppend(&sReq,"\r\n",sizeof("\r\n")-1);
	if( HttpSendAll(pH,SyBlobData(&sReq),(int)SyBlobLength(&sReq)) != PH7_OK ){
		rc = -1;
	}else{
		while( HttpReadLine(pH,&sLine,0) == 1 ){
			if( SyBlobLength(&sLine) < 1 ){
				break; /* the blank line: everything after it is the tunnel */
			}
		}
		/* Whatever the proxy wrote past that line is not this exchange's: the
		 * bytes from here on are TLS records, and the reader must start on
		 * them rather than on a leftover. */
		SyBlobReset(&pH->sRaw);
		pH->nRawOfft = 0;
		pH->bEof = 0;
	}
	SyBlobRelease(&sLine);
	SyBlobRelease(&sReq);
	return rc;
}
/* The connection this exchange runs over, or php's own failure text. The URI
 * dialed is not always the one being ASKED for -- a proxy moves the connection
 * -- so the host TLS is negotiated against is passed separately. */
static int HttpConnect(http_private *pH,SyhttpUri *pUri,phl_stream_ctx *pCtx,
	SyString *pPeer,SyhttpUri *pTunnel)
{
	SyBlob sHost;
	const char *zHost;
	const char *zErr = "";
	int iErrno = 0,iTimeoutMs,rc = -1;
	ph7_value *pOptV;
	ph7_socket sock;
	/* The resolver wants a NUL-terminated name, and a host is whatever the URL
	 * spelled -- no fixed buffer, because the failure below NAMES it. */
	SyBlobInit(&sHost,&pH->pVm->sAllocator);
	SyBlobAppend(&sHost,pUri->sHost.zString,pUri->sHost.nByte);
	SyBlobNullAppend(&sHost);
	zHost = (const char *)SyBlobData(&sHost);
	/* php bounds the exchange by the `timeout` option, and by
	 * default_socket_timeout when the script named none. */
	iTimeoutMs = (int)(PH7_VmIniGetInt(pH->pVm,"default_socket_timeout",60) * 1000);
	pOptV = HttpOpt(pCtx,"timeout");
	if( pOptV ){
		double rSec = HttpOptReal(pH->pVm,pOptV,0);
		iTimeoutMs = rSec > 0 ? (int)(rSec * 1000) : 0;
	}
	/* A proxy is dialled in the clear whatever the origin's scheme is -- the
	 * TLS goes INSIDE the tunnel -- so its address defaults to the plain
	 * port rather than to the origin scheme's. */
	sock = PH7_NetConnect(zHost,HttpUriPort(pUri,pTunnel ? 0 : pH->bTls),
		iTimeoutMs,0,0,0,&iErrno,&zErr);
	if( sock == PH7_NET_INVALID_SOCKET ){
		if( iErrno == PH7_NET_ERR_RESOLVE ){
			SyBlob sMsg;
			SyString sCaller;
			SyBlobInit(&sMsg,&pH->pVm->sAllocator);
			SyBlobFormat(&sMsg,
				"php_network_getaddresses: getaddrinfo for %z failed: Name or service not known",
				&pUri->sHost);
			SyBlobNullAppend(&sMsg);
			HttpFail(pH->pVm,(const char *)SyBlobData(&sMsg),(int)SyBlobLength(&sMsg));
			/* php says this one TWICE: the resolver's own failure under the
			 * calling function's name, and then the caller's failed-open
			 * sentence carrying it as the reason. A refused CONNECT is only the
			 * second -- the resolver is where php has the extra warning. */
			SyStringInitFromBuf(&sCaller,pH->pVm->zOpenCaller ? pH->pVm->zOpenCaller : "",
				pH->pVm->zOpenCaller ? SyStrlen(pH->pVm->zOpenCaller) : 0);
			PH7_VmThrowError(pH->pVm,pH->pVm->zOpenCaller ? &sCaller : 0,PH7_CTX_WARNING,
				(const char *)SyBlobData(&sMsg));
			SyBlobRelease(&sMsg);
		}else{
			HttpFail(pH->pVm,zErr && zErr[0] ? zErr : "Connection refused",-1);
		}
	}else{
		pH->sock = sock;
		pH->bEof = 0;
		rc = PH7_OK;
		if( pTunnel && HttpTunnel(pH,pTunnel,pCtx) != PH7_OK ){
			HttpFail(pH->pVm,HTTP_PROXY_TUNNEL_ERR,-1);
			HttpDisconnect(pH);
			rc = -1;
		}
#ifdef PH7_ENABLE_OPENSSL
		if( rc == PH7_OK && pH->bTls ){
			/* php opens `ssl://host:port` where this opens `tcp://`, so the
			 * handshake -- the `ssl` context options, the name checked against
			 * the certificate, the capture written back onto the context --
			 * is the TRANSPORT's, and its refusal is the reason the failed
			 * open reports. */
			SyBlob sPeer;
			char zSslErr[512];
			zSslErr[0] = 0;
			SyBlobInit(&sPeer,&pH->pVm->sAllocator);
			SyBlobAppend(&sPeer,pPeer->zString,pPeer->nByte);
			SyBlobNullAppend(&sPeer);
			if( PH7_SslClientHandshake(pH->pVm,pH->sock,pCtx,
					(const char *)SyBlobData(&sPeer),&pH->pSsl,&pH->pSslCtx,
					zSslErr,(int)sizeof(zSslErr)) != PH7_OK ){
				/* Inside a tunnel php names the PROXY rather than the
				 * handshake: from the wrapper's side the whole hop through it
				 * is the thing that did not come up. Otherwise it is the
				 * ssl:// transport's failure, told as that transport tells it:
				 * the crypto layer's sentence and `Failed to enable crypto`
				 * under the calling function's name, and only then the failed
				 * open, whose reason is just `operation failed`. */
				if( pTunnel ){
					HttpFail(pH->pVm,HTTP_PROXY_TUNNEL_ERR,-1);
				}else{
					SyString sCaller;
					SyStringInitFromBuf(&sCaller,pH->pVm->zOpenCaller ? pH->pVm->zOpenCaller : "",
						pH->pVm->zOpenCaller ? SyStrlen(pH->pVm->zOpenCaller) : 0);
					if( zSslErr[0] ){
						PH7_VmThrowError(pH->pVm,pH->pVm->zOpenCaller ? &sCaller : 0,
							PH7_CTX_WARNING,zSslErr);
					}
					PH7_VmThrowError(pH->pVm,pH->pVm->zOpenCaller ? &sCaller : 0,
						PH7_CTX_WARNING,"Failed to enable crypto");
					HttpFail(pH->pVm,"operation failed",-1);
				}
				HttpDisconnect(pH);
				rc = -1;
			}
			SyBlobRelease(&sPeer);
		}
#else
		SXUNUSED(pPeer);
#endif
		if( rc == PH7_OK ){
			/* php reports the connection itself, per HOP -- and only for one
			 * that was MADE: a refused dial, a name that does not resolve, a
			 * tunnel the proxy would not open and a handshake that failed
			 * notify nothing at all. */
			PH7_StreamCtxNotify(pH->pCtx,PHL_STREAM_NOTIFY_CONNECT,
				PHL_STREAM_NOTIFY_SEVERITY_INFO,0,0,0,0,0);
		}
	}
	SyBlobRelease(&sHost);
	return rc;
}
/*
 * Walk the exchange: connect, ask, read, and follow whatever redirects php
 * would follow. Answers PH7_OK with the handle sitting on the body, or -1 with
 * the failure already named.
 */
static int HttpRun(http_private *pH,const char *zUrl,int nUrl,phl_stream_ctx *pCtx)
{
	SyBlob sUrl,sReq,sStatus,sLoc,sTarget,sMethod,sBody;
	/* php's wrapper follows a redirect by CALLING ITSELF, and each frame arms
	 * the progress counter with its OWN announced size once the inner one has
	 * come back -- so a script watching a two-hop exchange is told the size
	 * twice, innermost first. This is that stack of frames. */
	SySet sHopSize;
	ph7_value *pOptV;
	int iRedirLeft = HTTP_MAX_REDIRECTS,bFollow = 1,bIgnoreErr = 0,rc = -1;
	int bAnyLine = 0,bAnswered = 0,bRedirected = 0;
	int iParser = PHL_URI_PARSER_PARSE_URL;
	const char *zBody = 0;
	int nBody = 0;
	ph7_vm *pVm = pH->pVm;
	SyBlobInit(&sUrl,&pVm->sAllocator);
	SyBlobInit(&sReq,&pVm->sAllocator);
	SyBlobInit(&sStatus,&pVm->sAllocator);
	SyBlobInit(&sLoc,&pVm->sAllocator);
	SyBlobInit(&sTarget,&pVm->sAllocator);
	SyBlobInit(&sMethod,&pVm->sAllocator);
	SyBlobInit(&sBody,&pVm->sAllocator);
	SySetInit(&sHopSize,&pVm->sAllocator,sizeof(sxi64));
	SyBlobAppend(&sUrl,zUrl,(sxu32)nUrl);
	/* php drops the previous exchange's headers before this one starts, so an
	 * open that never reaches a response leaves http_get_last_response_headers()
	 * answering NULL rather than the set before it -- while the CALLER's own
	 * $http_response_header, which is only written when there is something to
	 * write, keeps whatever it held. */
	PH7_HttpClearResponseHeaders(pVm);
	/* php 8.5's `uri_parser_class`: which of its registered parsers reads the
	 * url -- php's own parse_url() when it is absent or null, otherwise one of
	 * the two ext/uri classes named EXACTLY. Anything else, a non-string
	 * included, is a ValueError, and the open fails without a reason of its
	 * own. */
	pOptV = HttpOpt(pCtx,"uri_parser_class");
	if( pOptV && !(pOptV->iFlags & MEMOBJ_NULL) ){
		static const char zRfc[] = "Uri\\Rfc3986\\Uri", zWhat[] = "Uri\\WhatWg\\Url",
			zParse[] = "parse_url";
		const char *zName = (const char *)SyBlobData(&pOptV->sBlob);
		sxu32 nName = SyBlobLength(&pOptV->sBlob);
		iParser = -1;
		if( pOptV->iFlags & MEMOBJ_STRING ){
			if( nName == sizeof(zParse)-1 && SyMemcmp(zName,zParse,nName) == 0 ){
				iParser = PHL_URI_PARSER_PARSE_URL;
			}else if( nName == sizeof(zRfc)-1 && SyMemcmp(zName,zRfc,nName) == 0 ){
				iParser = PHL_URI_PARSER_RFC3986;
			}else if( nName == sizeof(zWhat)-1 && SyMemcmp(zName,zWhat,nName) == 0 ){
				iParser = PHL_URI_PARSER_WHATWG;
			}
		}
		if( iParser < 0 ){
			SyBlob sMsg;
			SyBlobInit(&sMsg,&pVm->sAllocator);
			SyBlobFormat(&sMsg,"%s(): Provided stream context has invalid value for the \"uri_parser_class\" option",
				pVm->zOpenCaller ? pVm->zOpenCaller : "fopen");
			{
				/* php's PENDING exception: the opener fails quietly and the
				 * ValueError leaves when the calling function returns. */
				VmNativeCall *pNat = PH7_VmHoldingCall(pVm);
				if( pNat ){
					sxi32 nBrcIn = pVm->nBoundaryRc;
					sxu32 nFenceIn = pVm->nThrowFence;
					ph7_class_instance *pExcIn = pVm->pFencedExc, *pExc;
					pVm->pFencedExc = 0;
					pVm->nThrowFence = SySetUsed(&pVm->aException) + 1;
					VmThrowBuiltinError(pVm,"ValueError",sizeof("ValueError")-1,&sMsg);
					pVm->nThrowFence = nFenceIn;
					pExc = pVm->pFencedExc;
					pVm->pFencedExc = pExcIn;
					if( pExc ){
						pVm->nBoundaryRc = nBrcIn; /* nothing was caught in place */
						PH7_VmHoldException(pVm,pNat,pExc);
					}
				}else{
					VmThrowBuiltinError(pVm,"ValueError",sizeof("ValueError")-1,&sMsg);
				}
			}
			goto done;
		}
	}
	pOptV = HttpOpt(pCtx,"max_redirects");
	if( pOptV ){
		iRedirLeft = (int)HttpOptInt(pVm,pOptV,HTTP_MAX_REDIRECTS);
	}
	pOptV = HttpOpt(pCtx,"follow_location");
	if( pOptV ){
		bFollow = HttpOptInt(pVm,pOptV,1) != 0;
	}
	pOptV = HttpOpt(pCtx,"ignore_errors");
	if( pOptV ){
		bIgnoreErr = HttpOptBool(pVm,pOptV,0);
	}
	if( pVm->bHttpGetHeaders ){
		/* get_headers() asks for the HEADERS of whatever answered, so php opens
		 * with this on whatever the caller's context said. */
		bIgnoreErr = 1;
	}
	pOptV = HttpOpt(pCtx,"method");
	if( pOptV && (pOptV->iFlags & MEMOBJ_STRING) ){
		SyBlobAppend(&sMethod,SyBlobData(&pOptV->sBlob),SyBlobLength(&pOptV->sBlob));
	}
	if( SyBlobLength(&sMethod) < 1 ){
		SyBlobAppend(&sMethod,"GET",sizeof("GET")-1);
	}
	pOptV = HttpOpt(pCtx,"content");
	if( pOptV && (pOptV->iFlags & MEMOBJ_STRING) && SyBlobLength(&pOptV->sBlob) > 0 ){
		/* COPIED, not pointed at: the exchange now runs userland code between
		 * here and the request it builds, and a `notification` callback that
		 * sets this very option would free the bytes under us. */
		SyBlobAppend(&sBody,SyBlobData(&pOptV->sBlob),SyBlobLength(&pOptV->sBlob));
		zBody = (const char *)SyBlobData(&sBody);
		nBody = (int)SyBlobLength(&sBody);
	}
	for(;;){
		SyhttpUri sUri;
		int iCode,bHasLoc = 0,bFullUri = 0,bTunnel = 0;
		if( !bRedirected && iParser != PHL_URI_PARSER_PARSE_URL
		 && !PH7_UriParserAccepts(pVm,iParser,(const char *)SyBlobData(&sUrl),
				(int)SyBlobLength(&sUrl)) ){
			goto done;   /* refused by the parser the context named: no reason */
		}
		if( PH7_VmHttpSplitURI(&sUri,(const char *)SyBlobData(&sUrl),
				SyBlobLength(&sUrl)) != SXRET_OK
		 || SyStringLength(&sUri.sHost) < 1 ){
			/* php's wrapper gives no reason of its own for a url it cannot
			 * parse ("operation failed"); a redirect's is named */
			if( bRedirected ){
				SyBlob sWhy;
				SyBlobInit(&sWhy,&pVm->sAllocator);
				SyBlobFormat(&sWhy,"Invalid redirect URL! %.*s",(int)SyBlobLength(&sUrl),
					(const char *)SyBlobData(&sUrl));
				HttpFail(pVm,(const char *)SyBlobData(&sWhy),(int)SyBlobLength(&sWhy));
				SyBlobRelease(&sWhy);
			}
			goto done;
		}
		/* Every hop reads its own scheme: a redirect that crosses from
		 * https:// to http:// (or back) changes the port default, the Host
		 * header's rule and whether TLS is spoken at all -- php rebuilds the
		 * whole request from the URL it is about to open, and so does this. */
		pH->bTls = (SyStringLength(&sUri.sScheme) > 4
			&& SyStrnicmp(sUri.sScheme.zString,"https",sizeof("https")-1) == 0) ? 1 : 0;
		pOptV = HttpOpt(pCtx,"request_fulluri");
		bFullUri = HttpOptBool(pVm,pOptV,0);
		HttpRequestTarget(&sUri,(const char *)SyBlobData(&sUrl),
			(int)SyBlobLength(&sUrl),bFullUri,&sTarget);
		/* php's `proxy` option moves the CONNECTION and leaves everything else
		 * alone: the request line and the Host header still describe the
		 * origin server. The address is a transport URL of its own. */
		pOptV = HttpOpt(pCtx,"proxy");
		bTunnel = 0;
		if( pOptV && (pOptV->iFlags & MEMOBJ_STRING) && SyBlobLength(&pOptV->sBlob) > 0 ){
			SyhttpUri sProxy;
			if( PH7_VmHttpSplitURI(&sProxy,(const char *)SyBlobData(&pOptV->sBlob),
					SyBlobLength(&pOptV->sBlob)) == SXRET_OK
			 && SyStringLength(&sProxy.sHost) > 0 ){
				/* An https:// origin is reached by TUNNELLING: a CONNECT
				 * exchange with the proxy first, and the handshake -- against
				 * the ORIGIN's name, not the proxy's -- inside it. A plain
				 * origin needs none of that; the proxy is simply where the
				 * request goes. */
				bTunnel = pH->bTls;
				if( HttpConnect(pH,&sProxy,pCtx,&sUri.sHost,
						bTunnel ? &sUri : 0) != PH7_OK ){
					goto done;
				}
			}else{
				HttpFail(pVm,"Unable to parse the proxy address",-1);
				goto done;
			}
		}else if( HttpConnect(pH,&sUri,pCtx,&sUri.sHost,0) != PH7_OK ){
			goto done;
		}
		SyBlobReset(&sReq);
		HttpBuildRequest(pVm,pCtx,&sUri,pH->bTls,(const char *)SyBlobData(&sTarget),
			(int)SyBlobLength(&sTarget),&sReq,
			(const char *)SyBlobData(&sMethod),(int)SyBlobLength(&sMethod),zBody,nBody,
			bTunnel);
		if( HttpSendAll(pH,SyBlobData(&sReq),(int)SyBlobLength(&sReq)) != PH7_OK ){
			HttpFail(pVm,"Connection refused",-1);
			goto done;
		}
		/* php counts what the STREAM moved, and a write moves as much as a
		 * read: the request is on the counter too. It shows only for a context
		 * whose counter a previous exchange already armed, since this one's
		 * has not been armed yet. */
		PH7_StreamCtxProgressAdd(pH->pCtx,(sxi64)SyBlobLength(&sReq));
		bAnswered = 1;
		iCode = HttpReadResponse(pH,&pH->sHdrs,&sStatus,&sLoc,&bHasLoc,&bAnyLine);
		if( iCode < 0 ){
			goto done; /* the malformed-header refusal named itself */
		}
		if( iCode >= 300 && iCode < 400 && bHasLoc && bFollow ){
			/* Announced BEFORE the count is spent, so the last hop a limit
			 * allows still reports where it was being sent -- and the address
			 * reported is the one the server WROTE, not the one it resolves
			 * to. */
			PH7_StreamCtxNotify(pH->pCtx,PHL_STREAM_NOTIFY_REDIRECTED,
				PHL_STREAM_NOTIFY_SEVERITY_INFO,(const char *)SyBlobData(&sLoc),
				(int)SyBlobLength(&sLoc),0,0,0);
		}
		if( iCode >= 300 && iCode < 400 && bHasLoc && bFollow && --iRedirLeft >= 1 ){
			SyBlob sNext;
			sxi64 iHop = pH->iFileSize;
			SySetPut(&sHopSize,(const void *)&iHop);
			SyBlobInit(&sNext,&pVm->sAllocator);
			HttpResolveLocation(&sUri,pH->bTls,(const char *)SyBlobData(&sLoc),
				SyBlobLength(&sLoc),&sNext);
			SyBlobReset(&sUrl);
			SyBlobAppend(&sUrl,SyBlobData(&sNext),SyBlobLength(&sNext));
			SyBlobRelease(&sNext);
			/* php keeps the method and the body only for the two codes that
			 * promise them; every older redirect becomes a bodiless GET. */
			if( iCode != 307 && iCode != 308 ){
				SyBlobReset(&sMethod);
				SyBlobAppend(&sMethod,"GET",sizeof("GET")-1);
				zBody = 0;
				nBody = 0;
			}
			HttpDisconnect(pH);
			SyBlobReset(&pH->sRaw);
			pH->nRawOfft = 0;
			SyBlobReset(&pH->sOut);
			pH->nOutOfft = 0;
			pH->bEof = 0;
			pH->bChunked = 0;
			pH->bChunkDone = 0;
			pH->iChunkLeft = -1;
			bRedirected = 1;
			continue;
		}
		if( iCode >= 300 && iCode < 400 && bHasLoc && bFollow && !pVm->bHttpGetHeaders ){
			/* The follow above declined because the count ran out. php calls that
			 * a failed open -- except for a headers-only one (get_headers()),
			 * which stops where it is and answers the headers it collected,
			 * silently. */
			HttpFail(pVm,"Redirection limit reached, aborting",-1);
			goto done;
		}
		if( (iCode < 200 || iCode >= 400) && !bIgnoreErr ){
			/* php's own sentence, and the status LINE it carries keeps the
			 * terminator it was read with. */
			char zMsg[320];
			if( bAnyLine ){
				SyBufferFormat(zMsg,sizeof(zMsg),"HTTP request failed! %.*s",
					(int)SyBlobLength(&sStatus),(const char *)SyBlobData(&sStatus));
			}else{
				/* Nothing came back at all: php names no line, and not even the
				 * space that would separate one. */
				SyBufferFormat(zMsg,sizeof(zMsg),"HTTP request failed!");
			}
			HttpFail(pVm,zMsg,-1);
			goto done;
		}
		rc = PH7_OK;
		break;
	}
	if( rc == PH7_OK ){
		/* The innermost frame arms the counter and CREDITS what came in with
		 * the headers; then every frame the redirects opened does the same on
		 * its way out, with the size IT announced. A chunked body is credited
		 * by the decoder, which is what makes the number the bytes a script
		 * will read rather than the framing they arrived in. */
		sxi64 *aHop = (sxi64 *)SySetBasePtr(&sHopSize);
		sxu32 i = SySetUsed(&sHopSize);
		pH->bBody = 1;
		PH7_StreamCtxProgressInit(pH->pCtx,pH->iFileSize);
		if( pH->bChunked ){
			PH7_StreamCtxProgressAdd(pH->pCtx,(sxi64)HttpDecodeBuffered(pH));
		}else{
			PH7_StreamCtxProgressAdd(pH->pCtx,HttpBuffered(pH));
		}
		while( i > 0 ){
			i--;
			PH7_StreamCtxProgressInit(pH->pCtx,aHop[i]);
			PH7_StreamCtxProgressAdd(pH->pCtx,HttpBuffered(pH));
		}
	}
done:
	/* The headers belong to the SCRIPT whether the open worked or not: php
	 * fills $http_response_header for a 404 exactly as it does for a 200, and
	 * leaves it untouched for an exchange that never reached a response. */
	if( bAnswered ){
		PH7_HttpPublishHeaders(pVm,&pH->sHdrs);
	}
	SyBlobRelease(&sUrl);
	SyBlobRelease(&sReq);
	SyBlobRelease(&sStatus);
	SyBlobRelease(&sLoc);
	SyBlobRelease(&sTarget);
	SyBlobRelease(&sMethod);
	SyBlobRelease(&sBody);
	SySetRelease(&sHopSize);
	return rc;
}
/* ------------------------------------------------------------------------- */
/* The device                                                                  */
/* ------------------------------------------------------------------------- */
static int HttpOpenScheme(const char *zName,int iMode,ph7_value *pResource,
	void **ppHandle,int bTls)
{
	ph7_vm *pVm = pResource ? pResource->pVm : 0;
	http_private *pH;
	SyBlob sUrl;
	int rc;
	if( pVm == 0 ){
		return -1;
	}
	if( (iMode & (PH7_IO_OPEN_RDWR|PH7_IO_OPEN_APPEND|PH7_IO_OPEN_TRUNC
			|PH7_IO_OPEN_EXCL)) != 0 ){
		/* php's screen here is TEXTUAL -- `strpbrk(mode, "awx+")` -- and these
		 * four flags are what those four characters parse to, which is why
		 * `c` (create-if-absent, and nothing else) is the one write-ish mode
		 * php lets through: it connects and hands back a readable stream like
		 * any other. Said before a socket is made. */
		PH7_StreamSetOpenError(pVm,"HTTP wrapper does not support writeable connections");
		return -1;
	}
	pH = (http_private *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(http_private));
	if( pH == 0 ){
		return -1;
	}
	SyZero(pH,sizeof(http_private));
	pH->pVm = pVm;
	pH->sock = PH7_NET_INVALID_SOCKET;
	pH->iChunkLeft = -1;
	SyBlobInit(&pH->sRaw,&pVm->sAllocator);
	SyBlobInit(&pH->sOut,&pVm->sAllocator);
	SyBlobInit(&pH->sHdrs,&pVm->sAllocator);
	/* The context this open was armed with, kept for the whole life of the
	 * handle: the progress notifications belong to the READS, which happen
	 * long after PH7_StreamOpenHandle has disarmed pVm->pOpenCtx. The VM owns
	 * every context it hands out, so the pointer outlives us. */
	pH->pCtx = (phl_stream_ctx *)pVm->pOpenCtx;
	/* PH7_VmGetStreamDevice() hands the wrapper what is left after the scheme;
	 * every redirect below is resolved against a WHOLE url, so it goes back on. */
	SyBlobInit(&sUrl,&pVm->sAllocator);
	SyBlobAppend(&sUrl,bTls ? "https://" : "http://",
		bTls ? sizeof("https://")-1 : sizeof("http://")-1);
	SyBlobAppend(&sUrl,zName,(sxu32)SyStrlen(zName));
	rc = HttpRun(pH,(const char *)SyBlobData(&sUrl),(int)SyBlobLength(&sUrl),
		(phl_stream_ctx *)pVm->pOpenCtx);
	SyBlobRelease(&sUrl);
	if( rc != PH7_OK ){
		HttpFree(pH);
		return -1;
	}
	*ppHandle = (void *)pH;
	return PH7_OK;
}
static int HttpStream_Open(const char *zName,int iMode,ph7_value *pResource,void **ppHandle)
{
	return HttpOpenScheme(zName,iMode,pResource,ppHandle,0);
}
#ifdef PH7_ENABLE_OPENSSL
static int HttpsStream_Open(const char *zName,int iMode,ph7_value *pResource,void **ppHandle)
{
	return HttpOpenScheme(zName,iMode,pResource,ppHandle,1);
}
#endif
static void HttpStream_Close(void *pHandle)
{
	HttpFree((http_private *)pHandle);
}
static ph7_int64 HttpStream_Read(void *pHandle,void *pBuffer,ph7_int64 nRead)
{
	http_private *pH = (http_private *)pHandle;
	SyBlob *pSrc;
	sxu32 *pOfft,nHave,nTake;
	if( pH == 0 || nRead < 1 ){
		return -1;
	}
	if( pH->bChunked ){
		HttpPumpChunks(pH,(sxu32)nRead);
		pSrc = &pH->sOut;
		pOfft = &pH->nOutOfft;
	}else{
		while( HttpRawLeft(pH) < (sxu32)nRead && !pH->bEof ){
			if( HttpFill(pH) < 1 ){
				break;
			}
		}
		pSrc = &pH->sRaw;
		pOfft = &pH->nRawOfft;
	}
	nHave = SyBlobLength(pSrc) > *pOfft ? SyBlobLength(pSrc) - *pOfft : 0;
	if( nHave < 1 ){
		return 0;
	}
	nTake = nHave < (sxu32)nRead ? nHave : (sxu32)nRead;
	SyMemcpy(&((const char *)SyBlobData(pSrc))[*pOfft],pBuffer,nTake);
	*pOfft += nTake;
	pH->iPos += nTake;
	return (ph7_int64)nTake;
}
/* php's http stream is not writable; a write on one is the same false every
 * read-only device answers. */
static ph7_int64 HttpStream_Write(void *pHandle,const void *pBuf,ph7_int64 nWrite)
{
	SXUNUSED(pHandle);
	SXUNUSED(pBuf);
	SXUNUSED(nWrite);
	return -1;
}
/* Bytes the script has taken. php's http stream is not seekable, so this is the
 * only position it has. */
static ph7_int64 HttpStream_Tell(void *pHandle)
{
	http_private *pH = (http_private *)pHandle;
	return pH ? pH->iPos : -1;
}
PH7_PRIVATE const ph7_io_stream sHTTP_Stream = {
	"http",
	PH7_IO_STREAM_VERSION,
	HttpStream_Open,  /* xOpen */
	0,                /* xOpenDir */
	HttpStream_Close, /* xClose */
	0,                /* xCloseDir */
	HttpStream_Read,  /* xRead */
	0,                /* xReadDir */
	HttpStream_Write, /* xWrite */
	0,                /* xSeek */
	0,                /* xLock */
	0,                /* xRewindDir */
	HttpStream_Tell,  /* xTell */
	0,                /* xTrunc */
	0,                /* xSync */
	0                 /* xStat */
};
#ifdef PH7_ENABLE_OPENSSL
/* php registers https:// as a device of its own over the SAME wrapper -- one
 * scheme name per entry, and the ops behind them are these. */
PH7_PRIVATE const ph7_io_stream sHTTPS_Stream = {
	"https",
	PH7_IO_STREAM_VERSION,
	HttpsStream_Open, /* xOpen */
	0,                /* xOpenDir */
	HttpStream_Close, /* xClose */
	0,                /* xCloseDir */
	HttpStream_Read,  /* xRead */
	0,                /* xReadDir */
	HttpStream_Write, /* xWrite */
	0,                /* xSeek */
	0,                /* xLock */
	0,                /* xRewindDir */
	HttpStream_Tell,  /* xTell */
	0,                /* xTrunc */
	0,                /* xSync */
	0                 /* xStat */
};
#endif
/* Is this one of the http wrapper's devices? Asked by the metadata reader,
 * which labels them apart, by feof(), which reads the handle's own end, and by
 * the allow_url_fopen screen, which gates both schemes alike. */
PH7_PRIVATE int PH7_HttpStreamIs(const ph7_io_stream *pStream)
{
#ifdef PH7_ENABLE_OPENSSL
	if( pStream == &sHTTPS_Stream ){
		return 1;
	}
#endif
	return pStream == &sHTTP_Stream;
}
/*
 * php's `wrapper_data` for an http handle: the response headers of the exchange
 * THIS handle made, which is not the same thing as the VM's last set (a second
 * request has since overwritten that one).
 */
PH7_PRIVATE ph7_value * PH7_HttpStreamHeaderArray(ph7_vm *pVm,void *pHandle)
{
	http_private *pH = (http_private *)pHandle;
	ph7_value *pArr,*pLine;
	const char *zIn,*zEnd,*zCur;
	if( pH == 0 ){
		return 0;
	}
	pArr = ph7_new_array(pVm);
	pLine = ph7_new_scalar(pVm);
	if( pArr == 0 || pLine == 0 ){
		if( pArr ){ ph7_release_value(pVm,pArr); }
		if( pLine ){ ph7_release_value(pVm,pLine); }
		return 0;
	}
	zIn = (const char *)SyBlobData(&pH->sHdrs);
	zEnd = &zIn[SyBlobLength(&pH->sHdrs)];
	while( zIn < zEnd ){
		zCur = zIn;
		while( zCur < zEnd && zCur[0] != '\n' ){
			zCur++;
		}
		ph7_value_string(pLine,zIn,(int)(zCur - zIn));
		ph7_array_add_elem(pArr,0,pLine);
		ph7_value_reset_string_cursor(pLine);
		zIn = zCur < zEnd ? &zCur[1] : zEnd;
	}
	ph7_release_value(pVm,pLine);
	return pArr;
}
/* The connection an http handle is reading, so stream_select() can wait on the
 * same descriptor php's does. */
PH7_PRIVATE ph7_socket * PH7_HttpStreamSocket(void *pHandle)
{
	http_private *pH = (http_private *)pHandle;
	return pH ? &pH->sock : 0;
}
/*
 * php's `unread_bytes`: what the wrapper has already pulled off the socket and
 * the script has not taken. php reads a block at a time too, so a small
 * response is fully buffered by the time the header block has been parsed --
 * and, exactly as in php, a big one is not.
 */
PH7_PRIVATE sxu32 PH7_HttpStreamUnread(void *pHandle)
{
	http_private *pH = (http_private *)pHandle;
	if( pH == 0 ){
		return 0;
	}
	if( pH->bChunked ){
		return SyBlobLength(&pH->sOut) > pH->nOutOfft
			? SyBlobLength(&pH->sOut) - pH->nOutOfft : 0;
	}
	return HttpRawLeft(pH);
}
/* php's feof() for an http handle: the peer has closed AND nothing is left in
 * hand. */
PH7_PRIVATE int PH7_HttpStreamAtEof(void *pHandle)
{
	http_private *pH = (http_private *)pHandle;
	if( pH == 0 ){
		return 1;
	}
	if( pH->bChunked ){
		return pH->bChunkDone && SyBlobLength(&pH->sOut) <= pH->nOutOfft;
	}
	return pH->bEof && HttpRawLeft(pH) == 0;
}
/* ------------------------------------------------------------------------- */
/* get_headers()                                                               */
/* ------------------------------------------------------------------------- */
/*
 * array|false get_headers(string $url, bool $associative = false,
 *                         ?resource $context = null)
 *
 * php's one function for "ask that URL what it answers, and nothing else". It
 * is the http:// wrapper with `ignore_errors` forced on -- a 404 is a set of
 * headers, not a failure -- opened and closed without a byte of the body read.
 *
 * Two refusals of its own: an EMPTY url is php's `Path must not be empty`
 * ValueError, before anything is looked up; and a url that does not resolve to
 * the HTTP wrapper specifically -- a path, an unknown scheme, even data://,
 * which IS a url wrapper -- is a warning and false.
 *
 * `$associative` reshapes the SAME lines: a line with no colon in it is a status
 * line and takes the next INTEGER key (which is how `abcdefghi 200 OK` gets one
 * and `HTTP/1.1 200 OK: weird` does not), everything else is keyed by the text
 * before its first colon with the value left-trimmed after it, and a name that
 * arrives twice -- across a redirect chain included -- collects into an ARRAY.
 */
static int PH7_builtin_get_headers(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const ph7_io_stream *pStream;
	phl_stream_ctx *pCtxRes;
	ph7_value *pArr,*pKey,*pVal,*pLine;
	http_private *pH;
	void *pHandle;
	const char *zUrl,*zIn,*zEnd,*zCur;
	int nUrl = 0,bAssoc = 0,bThrew = 0,iStatus = 0;
	/* The declared signature is the screen: a non-string $url is its TypeError
	 * and a fourth argument its ArgumentCountError, both before this runs. */
	zUrl = ph7_value_to_string(apArg[0],&nUrl);
	if( nUrl < 1 ){
		return PH7_VmThrowException(pCtx,"ValueError","Path must not be empty");
	}
	if( nArg > 1 ){
		bAssoc = ph7_value_to_bool(apArg[1]);
	}
	pCtxRes = PH7_StreamCtxFromArg(pCtx,nArg,apArg,2,"$context",0,&bThrew);
	if( bThrew ){
		return PH7_OK;
	}
	{
		/* php's screen is the wrapper's URL bit, not its identity: php:// and a
		 * plain path are the refusal, and data:// -- which php DOES count as a
		 * url wrapper -- goes through and answers false further down, silently,
		 * because a stream with no response headers has nothing to give. */
		const char *zProbe = zUrl;
		pStream = PH7_VmGetStreamDevice(pCtx->pVm,&zProbe,nUrl);
		if( pStream == 0 ){
			/* php names the missing wrapper first -- and only that: the
			 * failed-open line beside it belongs to an open, and get_headers()
			 * never reaches one. */
			VfsThrowUnknownWrapperWarning(pCtx,zUrl);
		}
		if( pStream == 0 || !PH7_StreamIsUrlWrapper(pStream) ){
			ph7_context_throw_error(pCtx,PH7_CTX_WARNING,
				"This function may only be used against URLs");
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		zUrl = zProbe;
	}
	/* php builds its own context over the caller's, with `ignore_errors` on: a
	 * status php would refuse to open is a set of headers here. The flag rides
	 * the VM rather than a synthesized context so the caller's own options --
	 * its method, its headers -- reach the request unchanged. */
	PH7_StreamCtxArm(pCtx->pVm,pCtxRes);
	pCtx->pVm->bHttpGetHeaders = 1;
	pHandle = PH7_StreamOpenHandle(pCtx->pVm,pStream,zUrl,PH7_IO_OPEN_RDONLY,
		FALSE,0,FALSE,0,ph7_function_name(pCtx));
	pCtx->pVm->bHttpGetHeaders = 0;
	if( pHandle == 0 ){
		VfsThrowOpenWarning(pCtx,zUrl);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( !PH7_HttpStreamIs(pStream) ){
		/* A url wrapper of some other kind opened fine and has no response
		 * headers to answer with. */
		PH7_StreamCloseHandle(pStream,pHandle);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pH = (http_private *)pHandle;
	pArr = ph7_context_new_array(pCtx);
	pKey = ph7_context_new_scalar(pCtx);
	pVal = ph7_context_new_scalar(pCtx);
	pLine = ph7_context_new_scalar(pCtx);
	if( pArr == 0 || pKey == 0 || pVal == 0 || pLine == 0 ){
		HttpStream_Close(pHandle);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zIn = (const char *)SyBlobData(&pH->sHdrs);
	zEnd = &zIn[SyBlobLength(&pH->sHdrs)];
	while( zIn < zEnd ){
		sxu32 nColon,nLine;
		zCur = zIn;
		while( zCur < zEnd && zCur[0] != '\n' ){
			zCur++;
		}
		nLine = (sxu32)(zCur - zIn);
		for( nColon = 0 ; nColon < nLine && zIn[nColon] != ':' ; ++nColon ){
			;
		}
		if( !bAssoc ){
			ph7_value_string(pLine,zIn,(int)nLine);
			ph7_array_add_elem(pArr,0,pLine);
			ph7_value_reset_string_cursor(pLine);
		}else if( nColon >= nLine ){
			/* No colon: a status line, and php numbers those from 0 whatever
			 * they say. */
			ph7_value_string(pLine,zIn,(int)nLine);
			ph7_value_int(pKey,iStatus++);
			ph7_array_add_elem(pArr,pKey,pLine);
			ph7_value_reset_string_cursor(pLine);
		}else{
			sxu32 i = nColon + 1;
			ph7_value *pOld;
			while( i < nLine && (zIn[i] == ' ' || zIn[i] == '\t') ){
				i++;
			}
			ph7_value_string(pKey,zIn,(int)nColon);
			ph7_value_string(pVal,&zIn[i],(int)(nLine - i));
			pOld = ph7_array_fetch(pArr,zIn,(int)nColon);
			if( pOld == 0 ){
				ph7_array_add_elem(pArr,pKey,pVal);
			}else if( pOld->iFlags & MEMOBJ_HASHMAP ){
				/* Already a list of its own: this is the third and later. */
				ph7_array_add_elem(pOld,0,pVal);
			}else{
				/* php turns the pair into a LIST the moment a name repeats. */
				ph7_value *pList = ph7_context_new_array(pCtx);
				if( pList ){
					ph7_array_add_elem(pList,0,pOld);
					ph7_array_add_elem(pList,0,pVal);
					ph7_array_add_elem(pArr,pKey,pList);
				}
			}
			ph7_value_reset_string_cursor(pKey);
			ph7_value_reset_string_cursor(pVal);
		}
		zIn = zCur < zEnd ? &zCur[1] : zEnd;
	}
	HttpStream_Close(pHandle);
	ph7_result_value(pCtx,pArr);
	return PH7_OK;
}
#endif /* !PH7_DISABLE_DISK_IO && PH7_ENABLE_NET */
#ifndef PH7_DISABLE_BUILTIN_FUNC
/*
 * ?array http_get_last_response_headers()
 *
 * php 8.4's modern spelling of `$http_response_header`, and the same store: the
 * response headers of the last http:// exchange, or NULL when nothing has been
 * recorded since the last clear.
 */
static int PH7_builtin_http_get_last_response_headers(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_value *pArr;
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	pArr = PH7_HttpHeaderArray(pCtx->pVm,&pCtx->pVm->sHttpRespHdrs);
	if( pArr == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	ph7_result_value(pCtx,pArr);
	ph7_release_value(pCtx->pVm,pArr);
	return PH7_OK;
}
/*
 * void http_clear_last_response_headers()
 *
 * Drops the store, so the getter above answers NULL rather than the array it
 * was answering a moment ago.
 */
static int PH7_builtin_http_clear_last_response_headers(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	PH7_HttpClearResponseHeaders(pCtx->pVm);
	ph7_result_null(pCtx);
	return PH7_OK;
}
/*
 * The three names a script asks an exchange about. The two getters are in every
 * build -- the store they read is -- and get_headers() goes with the wrapper it
 * is the one door of.
 */
PH7_PRIVATE void PH7_HttpInstallFuncs(ph7_vm *pVm)
{
	ph7_create_function(&(*pVm),"http_get_last_response_headers",
		PH7_builtin_http_get_last_response_headers,0);
	ph7_create_function(&(*pVm),"http_clear_last_response_headers",
		PH7_builtin_http_clear_last_response_headers,0);
#if !defined(PH7_DISABLE_DISK_IO) && defined(PH7_ENABLE_NET)
	ph7_create_function(&(*pVm),"get_headers",PH7_builtin_get_headers,0);
#endif
}
#endif /* PH7_DISABLE_BUILTIN_FUNC */
