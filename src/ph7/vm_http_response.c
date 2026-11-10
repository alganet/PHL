/**
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
#include <time.h>
/*
 * HTTP response header and status code management.
 * Implements: header(), header_remove(), headers_sent(), headers_list(),
 *             http_response_code(), setcookie(), setrawcookie().
 */

static void VmFreeResponseHeader(ph7_vm *pVm, VmResponseHeader *pHdr)
{
	SyMemBackendFree(&pVm->sAllocator, (void *)pHdr->sName.zString);
	SyMemBackendFree(&pVm->sAllocator, (void *)pHdr->sValue.zString);
	SyMemBackendFree(&pVm->sAllocator, (void *)pHdr->sRaw.zString);
}
/*
 * Free all response header strings and reset the set.
 * Called from PH7_VmReset() and header_remove() with no arguments.
 */
PH7_PRIVATE void PH7_VmReleaseResponseHeaders(ph7_vm *pVm)
{
	VmResponseHeader *aHdr;
	sxu32 i, n;
	aHdr = (VmResponseHeader *)SySetBasePtr(&pVm->aResponseHeaders);
	n = SySetUsed(&pVm->aResponseHeaders);
	for( i = 0; i < n; i++ ){
		VmFreeResponseHeader(pVm, &aHdr[i]);
	}
	SySetReset(&pVm->aResponseHeaders);
}
/* One header's line as php sends it and headers_list() reports it. */
PH7_PRIVATE void PH7_VmResponseHeaderLine(const VmResponseHeader *pHdr,SyBlob *pOut)
{
	SyBlobReset(pOut);
	SyBlobAppend(pOut, pHdr->sName.zString, pHdr->sName.nByte);
	if( !pHdr->bBare ){
		SyBlobAppend(pOut, ":", 1);
		SyBlobAppend(pOut, pHdr->sRaw.zString, pHdr->sRaw.nByte);
	}
}
/*
 * Take header i out, keeping the others in their order: php's header list is a
 * list, and a replaced header goes to the END of it, after every other.
 */
static void VmDropResponseHeader(ph7_vm *pVm, sxu32 i)
{
	VmResponseHeader *aHdr = (VmResponseHeader *)SySetBasePtr(&pVm->aResponseHeaders);
	sxu32 n = SySetUsed(&pVm->aResponseHeaders);
	VmFreeResponseHeader(pVm, &aHdr[i]);
	for( ; i + 1 < n ; i++ ){
		aHdr[i] = aHdr[i + 1];
	}
	SySetPop(&pVm->aResponseHeaders);
}
/*
 * Remove all response headers matching the given name (case-insensitive).
 */
static void VmRemoveHeaderByName(ph7_vm *pVm, const char *zName, sxu32 nName)
{
	sxu32 i, n;
	VmResponseHeader *aHdr = (VmResponseHeader *)SySetBasePtr(&pVm->aResponseHeaders);
	n = SySetUsed(&pVm->aResponseHeaders);
	for( i = 0; i < n; ){
		if( !aHdr[i].bBare && aHdr[i].sName.nByte == nName &&
			SyStrnicmp(aHdr[i].sName.zString, zName, nName) == 0 ){
			VmDropResponseHeader(pVm, i);
			aHdr = (VmResponseHeader *)SySetBasePtr(&pVm->aResponseHeaders);
			n--;
		}else{
			i++;
		}
	}
}
/*
 * Store a response header in the VM.
 * If bReplace is TRUE, removes existing headers with the same name first.
 */
static sxi32 VmAddResponseHeaderRaw(ph7_vm *pVm, const char *zName, sxu32 nName,
								  const char *zValue, sxu32 nValue,
								  const char *zRaw, sxu32 nRaw, int bBare, int bReplace)
{
	VmResponseHeader sHeader;
	char *zNameDup, *zValueDup, *zRawDup;
	if( bReplace && !bBare ){
		VmRemoveHeaderByName(pVm, zName, nName);
	}
	/* Duplicate name and value into VM allocator */
	zNameDup = SyMemBackendStrDup(&pVm->sAllocator, zName, nName);
	zValueDup = SyMemBackendStrDup(&pVm->sAllocator, zValue, nValue);
	zRawDup = SyMemBackendStrDup(&pVm->sAllocator, zRaw, nRaw);
	if( zNameDup == 0 || zValueDup == 0 || zRawDup == 0 ){
		return SXERR_MEM;
	}
	SyStringInitFromBuf(&sHeader.sName, zNameDup, nName);
	SyStringInitFromBuf(&sHeader.sValue, zValueDup, nValue);
	SyStringInitFromBuf(&sHeader.sRaw, zRawDup, nRaw);
	sHeader.bBare = bBare;
	return SySetPut(&pVm->aResponseHeaders, (const void *)&sHeader);
}
/* A header the engine sets itself: sent as `Name: value`. */
static sxi32 VmAddResponseHeader(ph7_vm *pVm, const char *zName, sxu32 nName,
								  const char *zValue, sxu32 nValue, int bReplace)
{
	SyBlob sRaw;
	sxi32 rc;
	SyBlobInit(&sRaw, &pVm->sAllocator);
	SyBlobAppend(&sRaw, " ", 1);
	SyBlobAppend(&sRaw, zValue, nValue);
	rc = VmAddResponseHeaderRaw(pVm, zName, nName, zValue, nValue,
		(const char *)SyBlobData(&sRaw), SyBlobLength(&sRaw), 0, bReplace);
	SyBlobRelease(&sRaw);
	return rc;
}
/*
 * The same store, for an extension that sets a header of its own rather than
 * carrying out a script's header() call: ob_gzhandler() announces the
 * Content-Encoding it just applied. Always REPLACES, which is what php's own
 * sapi_add_header does for these two.
 */
PH7_PRIVATE void PH7_VmAddResponseHeader(ph7_vm *pVm,const char *zName,const char *zValue)
{
	VmAddResponseHeader(pVm,zName,(sxu32)SyStrlen(zName),
		zValue,(sxu32)SyStrlen(zValue),TRUE);
}
/*
 * php's headers-already-sent warning, in the two shapes php words it: the
 * header family's, which carries NO function prefix and hangs the origin off
 * the word "by", and http_response_code()'s, which is prefixed and does not.
 * Both name WHERE the response body began; with no origin recorded (nothing
 * emitted through a real consumer) the clause is left off entirely.
 */
static void VmHeadersAlreadySent(ph7_context *pCtx,int bResponseCode)
{
	ph7_vm *pVm = pCtx->pVm;
	SyBlob sMsg;
	SyString sFile;
	sxu32 nLine = 0;
	SyBlobInit(&sMsg,&pVm->sAllocator);
	if( bResponseCode ){
		SyBlobAppend(&sMsg,"http_response_code(): Cannot set response code - headers already sent",
			sizeof("http_response_code(): Cannot set response code - headers already sent")-1);
	}else{
		SyBlobAppend(&sMsg,"Cannot modify header information - headers already sent",
			sizeof("Cannot modify header information - headers already sent")-1);
	}
	if( PH7_VmOutputOrigin(pVm,&sFile,&nLine) ){
		char zTail[64];
		if( !bResponseCode ){
			SyBlobAppend(&sMsg," by",3);
		}
		SyBlobAppend(&sMsg," (output started at ",sizeof(" (output started at ")-1);
		SyBlobAppend(&sMsg,sFile.zString,sFile.nByte);
		SyBufferFormat(zTail,sizeof(zTail),":%u)",nLine);
		SyBlobAppend(&sMsg,zTail,(sxu32)SyStrlen(zTail));
	}
	SyBlobNullAppend(&sMsg);
	PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,(const char *)SyBlobData(&sMsg));
	SyBlobRelease(&sMsg);
}
/* Does this Content-Type value already say "charset=" (php's strstr, so case counts)? */
static int VmHeaderHasCharset(const char *z, sxu32 n)
{
	sxu32 i;
	for( i = 0 ; i + 8 <= n ; ++i ){
		if( SyMemcmp(&z[i], "charset=", 8) == 0 ){
			return 1;
		}
	}
	return 0;
}
/*
 * The Content-Type a response gets when the script set none (php's
 * get_default_content_type): default_mimetype, and for a text/ type
 * "; charset=" default_charset. Empty once the script set one of its own,
 * even if it removed it again.
 */
PH7_PRIVATE void PH7_VmDefaultContentType(ph7_vm *pVm,SyBlob *pOut)
{
	SyBlob sCharset;
	SyBlobReset(pOut);
	if( pVm->bContentTypeSet ){
		return;
	}
	PH7_VmIniGetStr(pVm, "default_mimetype", pOut);
	SyBlobInit(&sCharset, &pVm->sAllocator);
	PH7_VmIniGetStr(pVm, "default_charset", &sCharset);
	if( SyBlobLength(&sCharset) > 0 && SyBlobLength(pOut) >= 5
	 && SyStrnicmp((const char *)SyBlobData(pOut), "text/", 5) == 0 ){
		SyBlobAppend(pOut, "; charset=", sizeof("; charset=")-1);
		SyBlobAppend(pOut, SyBlobData(&sCharset), SyBlobLength(&sCharset));
	}
	SyBlobRelease(&sCharset);
}
/*
 * php's SAPI layer on a Content-Type line, whatever the SAPI does with the header:
 * the default type no longer goes out, and the first type set is the response's
 * mimetype for good (SG(sapi_headers).mimetype, which mb_output_handler() reads).
 */
static void VmNoteContentType(ph7_vm *pVm, const char *zValue, sxu32 nValue)
{
	pVm->bContentTypeSet = 1;
	if( SyBlobLength(&pVm->sSapiMimeType) == 0 ){
		SyBlobAppend(&pVm->sSapiMimeType, zValue, nValue);
	}
}
/*
 * void header(string $header [, bool $replace = true [, int $response_code = 0]])
 *   Send a raw HTTP header.
 */
static int vm_builtin_header(ph7_context *pCtx, int nArg, ph7_value **apArg)
{
	const char *zHeader;
	int nLen;
	int bReplace = 1;
	int iCode = 0;
	if( nArg < 1 || !ph7_value_is_string(apArg[0]) ){
		return PH7_OK;
	}
	zHeader = ph7_value_to_string(apArg[0], &nLen);
	if( nArg >= 2 ){
		bReplace = ph7_value_to_bool(apArg[1]);
	}
	if( nArg >= 3 ){
		iCode = ph7_value_to_int(apArg[2]);
	}
	return PH7_VmHeaderLine(pCtx, zHeader, nLen, bReplace, iCode);
}
/*
 * header()'s work on one line, for the builtins php routes through its SAPI
 * header layer too (mb_output_handler()'s Content-Type): the headers-sent
 * refusal, the line screens, and the response header table.
 */
PH7_PRIVATE int PH7_VmHeaderLine(ph7_context *pCtx, const char *zHeader, int nLen, int bReplace, int iCode)
{
	ph7_vm *pVm = pCtx->pVm;
	const char *zColon;
	/* php raises the headers-sent refusal in EVERY SAPI, the CLI included --
	 * its own header handler asks whether the response has begun before it
	 * asks whether anything will ever print the header. Only once that is
	 * settled does a build with no HTTP context stop caring. */
	if( pVm->bHeadersSent ){
		VmHeadersAlreadySent(pCtx,0);
		return PH7_OK;
	}
	/* php drops trailing whitespace from a header line before anything else. */
	while( nLen > 0 && (zHeader[nLen-1] == ' ' || (zHeader[nLen-1] >= '\t' && zHeader[nLen-1] <= '\r')) ){
		nLen--;
	}
	if( nLen < 1 ){
		return PH7_OK;
	}
	/* Reject headers containing CR or LF (prevents response splitting) or a NUL,
	 * whichever comes first -- in every SAPI, the CLI included, as php does */
	{
		int k;
		for( k = 0; k < nLen; k++ ){
			if( zHeader[k] == '\r' || zHeader[k] == '\n' ){
				/* (php's SAPI layer words both of these bare, no `header(): `) */
				PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,
					"Header may not contain more than a single header, new line detected");
				return PH7_OK;
			}
			if( zHeader[k] == 0 ){
				PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,"Header may not contain NUL bytes");
				return PH7_OK;
			}
		}
	}
	if( !pVm->bHttpContext ){
		/* CLI: php takes the header and prints nothing -- but its SAPI layer has
		 * already recorded a Content-Type's mimetype (and stopped the default
		 * one), which mb_output_handler() reads. */
		if( nLen > 12 && zHeader[12] == ':' && SyStrnicmp(zHeader, "Content-Type", 12) == 0 ){
			const char *zValue = &zHeader[13];
			while( zValue < &zHeader[nLen] && (*zValue == ' ' || *zValue == '\t') ){
				zValue++;
			}
			VmNoteContentType(pVm, zValue, (sxu32)(&zHeader[nLen] - zValue));
		}
		return PH7_OK;
	}
	/* A status line is kept as written, and its code is php's reading of it;
	 * header()'s own code argument does not apply to one. */
	if( nLen >= 5 && SyStrnicmp(zHeader, "HTTP/", 5) == 0 ){
		PH7_VmSetStatusLine(pVm, zHeader, (sxu32)nLen);
		return PH7_OK;
	}
	/* Split on first ':' */
	{
		sxu32 nPos;
		if( SyByteFind(zHeader, (sxu32)nLen, ':', &nPos) == SXRET_OK ){
			zColon = zHeader + nPos;
		}else{
			zColon = 0;
		}
	}
	if( zColon == 0 ){
		/* No colon: php keeps the line as written and sends it. */
		VmAddResponseHeaderRaw(pVm, zHeader, (sxu32)nLen, "", 0, "", 0, 1, bReplace);
		if( iCode != 0 ){
			PH7_VmUpdateResponseCode(pVm, iCode);
		}
		return PH7_OK;
	}
	{
		sxu32 nName = (sxu32)(zColon - zHeader);
		const char *zValue = zColon + 1;
		sxu32 nValue;
		/* Skip leading whitespace in value (the line's trailing whitespace is
		 * already gone, so stay inside its length) */
		while( zValue < zHeader + nLen && (*zValue == ' ' || *zValue == '\t') ) zValue++;
		nValue = (sxu32)(nLen - (int)(zValue - zHeader));
		if( nName == 12 && SyStrnicmp(zHeader, "Content-Type", 12) == 0 ){
			/* php's sapi_apply_default_charset: a text/ type that names no
			 * charset gets default_charset's, and the header is then spelled
			 * "Content-type". Any Content-Type at all stops the default one. */
			SyBlob sCharset;
			VmNoteContentType(pVm, zValue, nValue);
			SyBlobInit(&sCharset, &pVm->sAllocator);
			PH7_VmIniGetStr(pVm, "default_charset", &sCharset);
			if( SyBlobLength(&sCharset) > 0 && nValue >= 5 && SyMemcmp(zValue, "text/", 5) == 0
			 && !VmHeaderHasCharset(zValue, nValue) ){
				SyBlob sType;
				SyBlobInit(&sType, &pVm->sAllocator);
				SyBlobAppend(&sType, zValue, nValue);
				SyBlobAppend(&sType, ";charset=", sizeof(";charset=")-1);
				SyBlobAppend(&sType, SyBlobData(&sCharset), SyBlobLength(&sCharset));
				VmAddResponseHeader(pVm, "Content-type", 12, (const char *)SyBlobData(&sType),
					SyBlobLength(&sType), bReplace);
				SyBlobRelease(&sType);
				SyBlobRelease(&sCharset);
				if( iCode != 0 ){
					PH7_VmUpdateResponseCode(pVm, iCode);
				}
				return PH7_OK;
			}
			SyBlobRelease(&sCharset);
		}
		/* Auto-set 302 for Location header if status is still 200 */
		if( nName == 8 && SyStrnicmp(zHeader, "Location", 8) == 0 && pVm->iResponseStatus == 200 ){
			PH7_VmUpdateResponseCode(pVm, 302);
		}
		VmAddResponseHeaderRaw(pVm, zHeader, nName, zValue, nValue,
			zColon + 1, (sxu32)(nLen - (int)(zColon + 1 - zHeader)), 0, bReplace);
	}
	if( iCode != 0 ){
		PH7_VmUpdateResponseCode(pVm, iCode);
	}
	return PH7_OK;
}
/*
 * void header_remove([string $name])
 *   Remove a previously set header. If no name given, remove all.
 */
static int vm_builtin_header_remove(ph7_context *pCtx, int nArg, ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	/* The refusal comes first here too, for the reason header() gives. */
	if( pVm->bHeadersSent ){
		VmHeadersAlreadySent(pCtx,0);
		return PH7_OK;
	}
	if( !pVm->bHttpContext ){
		return PH7_OK;
	}
	if( nArg < 1 ){
		/* Remove all headers */
		PH7_VmReleaseResponseHeaders(pVm);
	}else{
		const char *zName = ph7_value_to_string(apArg[0], 0);
		VmRemoveHeaderByName(pVm, zName, (sxu32)SyStrlen(zName));
	}
	return PH7_OK;
}
/*
 * bool headers_sent([&$filename [, &$line]])
 *   Whether the response body has begun -- and, through its two by-ref
 *   out-params, WHERE it began. php writes both whatever the answer is: the
 *   empty string and 0 while nothing has been emitted, so a caller that reads
 *   them never sees its own previous value. This engine declared neither, so
 *   both variables kept whatever they held.
 */
static int vm_builtin_headers_sent(ph7_context *pCtx, int nArg, ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	SyString sFile;
	sxu32 nLine = 0;
	PH7_VmOutputOrigin(pVm,&sFile,&nLine);
	if( !pVm->bHeadersSent ){
		/* php names the place only once the headers ARE sent: a header
		 * callback runs after output began and before they go out */
		SyStringInitFromBuf(&sFile,"",0);
		nLine = 0;
	}
	/* php answers $line first, then $filename: a destructor the old $filename
	 * runs already reads the line */
	if( nArg > 1 ){
		ph7_value *pVal = ph7_context_new_scalar(pCtx);
		if( pVal ){
			ph7_value_int64(pVal,(ph7_int64)nLine);
			PH7_VmStoreArgByRef(pVm,apArg[1],pVal);
		}
	}
	if( nArg > 0 ){
		ph7_value *pVal = ph7_context_new_scalar(pCtx);
		if( pVal ){
			ph7_value_string(pVal,sFile.nByte > 0 ? sFile.zString : "",(int)sFile.nByte);
			PH7_VmStoreArgByRef(pVm,apArg[0],pVal);
		}
	}
	ph7_result_bool(pCtx, pVm->bHeadersSent);
	return PH7_OK;
}
/*
 * array headers_list()
 *   Returns a list of response headers as "Name: Value" strings.
 */
static int vm_builtin_headers_list(ph7_context *pCtx, int nArg, ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_value *pArray;
	ph7_value *pEntry;
	VmResponseHeader *aHdr;
	sxu32 i, n;
	(void)nArg; (void)apArg;
	pArray = ph7_context_new_array(pCtx);
	pEntry = ph7_context_new_scalar(pCtx);
	if( pArray == 0 || pEntry == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	aHdr = (VmResponseHeader *)SySetBasePtr(&pVm->aResponseHeaders);
	n = SySetUsed(&pVm->aResponseHeaders);
	{
		SyBlob sLine;
		SyBlobInit(&sLine, &pVm->sAllocator);
		for( i = 0; i < n; i++ ){
			PH7_VmResponseHeaderLine(&aHdr[i], &sLine);
			ph7_value_reset_string_cursor(pEntry);
			ph7_value_string(pEntry, (const char *)SyBlobData(&sLine), (int)SyBlobLength(&sLine));
			ph7_array_add_elem(pArray, 0, pEntry);
		}
		SyBlobRelease(&sLine);
	}
	ph7_result_value(pCtx, pArray);
	return PH7_OK;
}
/*
 * int|bool http_response_code([int $response_code = 0])
 *   Get or set the HTTP response status code.
 *
 * php keeps ONE code, in every SAPI. Zero means "nothing set": a CLI script
 * that has not set one reads FALSE, and the first set answers TRUE rather than
 * a previous code -- while a request-driven run starts at 200 and every set
 * answers the code it replaced. A zero ARGUMENT is a read and not a write, and
 * php range-checks nothing at all, so 99 and -5 are stored as written. The one
 * refusal is a response that has already begun.
 *
 * This engine used to answer FALSE for every call outside the server and warn
 * on every set, so a CLI script could neither set a code nor read one back,
 * and it clamped 100..599 in the server where php clamps nothing.
 */
static int vm_builtin_http_response_code(ph7_context *pCtx, int nArg, ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_int64 iCode = 0;
	if( nArg >= 1 ){
		iCode = ph7_value_to_int64(apArg[0]);
	}
	if( iCode == 0 ){
		/* A read: the standing code, or FALSE when there is none. */
		if( pVm->iResponseStatus ){
			ph7_result_int(pCtx, pVm->iResponseStatus);
		}else{
			ph7_result_bool(pCtx, 0);
		}
		return PH7_OK;
	}
	if( pVm->bHeadersSent ){
		VmHeadersAlreadySent(pCtx,1);
		ph7_result_bool(pCtx, 0);
		return PH7_OK;
	}
	if( pVm->iResponseStatus ){
		ph7_result_int(pCtx, pVm->iResponseStatus);
	}else{
		ph7_result_bool(pCtx, 1);
	}
	pVm->iResponseStatus = (int)iCode;
	return PH7_OK;
}
/*
 * int connection_status()
 *   The state of the connection to the client: NORMAL, or one of the two ways
 *   php ends a request early. A CLI run has no client to lose and no time
 *   limit that ends anything, so php's own answer there is NORMAL for the
 *   whole run -- which is what makes the constant, not the number, the thing
 *   a program should compare against.
 */
static int vm_builtin_connection_status(ph7_context *pCtx, int nArg, ph7_value **apArg)
{
	(void)nArg; (void)apArg;
	ph7_result_int(pCtx, 0 /* CONNECTION_NORMAL */);
	return PH7_OK;
}
/*
 * int connection_aborted()
 *   Whether the client has gone away. Zero for the same reason.
 */
static int vm_builtin_connection_aborted(ph7_context *pCtx, int nArg, ph7_value **apArg)
{
	(void)nArg; (void)apArg;
	ph7_result_int(pCtx, 0);
	return PH7_OK;
}
/*
 * int ignore_user_abort([?bool $enable = null])
 *   Read or write the `ignore_user_abort` directive, answering the value it
 *   held BEFORE the call -- which is what makes the setting restorable. `null`
 *   is the value that only reads. The directive is a real one (ini_get() and
 *   ini_set() reach the same slot), so a program that saves and restores it
 *   through either door sees the same number.
 */
static int vm_builtin_ignore_user_abort(ph7_context *pCtx, int nArg, ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	sxi64 iOld = PH7_VmIniGetInt(pVm,"ignore_user_abort",0);
	if( nArg > 0 && !ph7_value_is_null(apArg[0]) ){
		int bOn = ph7_value_to_bool(apArg[0]);
		PH7_VmIniSet(pVm,"ignore_user_abort",sizeof("ignore_user_abort")-1,
			bOn ? "1" : "0",1,"ignore_user_abort()");
	}
	ph7_result_int(pCtx, (int)(iOld ? 1 : 0));
	return PH7_OK;
}
/*
 * bool set_time_limit(int $seconds)
 *   php's own body is one ini write: `max_execution_time` takes the new value, as a
 *   runtime user change, and the answer is whether the write was accepted. The
 *   directive is the one ini_get() reads back.
 */
static int vm_builtin_set_time_limit(ph7_context *pCtx, int nArg, ph7_value **apArg)
{
	char zBuf[32];
	int nBuf;
	sxi64 iSeconds = nArg > 0 ? ph7_value_to_int64(apArg[0]) : 0;
	nBuf = SyBufferFormat(zBuf,sizeof(zBuf),"%qd",iSeconds);
	ph7_result_bool(pCtx,PH7_VmIniSet(pCtx->pVm,"max_execution_time",sizeof("max_execution_time")-1,
		zBuf,(sxu32)nBuf,"set_time_limit()") != 0);
	return PH7_OK;
}
/*
 * The bytes a cookie NAME may not carry, and the ones a RAW value may not: php
 * refuses them where they are written rather than emitting a header a proxy would
 * read as two. A setcookie() VALUE is url-encoded and so has no such rule.
 */
#define VM_COOKIE_NAME_BAD  "=,; \t\r\n\013\014"
#define VM_COOKIE_VALUE_BAD  ",; \t\r\n\013\014"

static int VmCookieBadByte(const char *zVal,sxu32 nVal,const char *zBad,sxu32 nBad)
{
	sxu32 i;
	for( i = 0 ; i < nVal ; i++ ){
		if( SyByteFind(zBad,nBad,zVal[i],0) == SXRET_OK ){
			return 1;
		}
	}
	return 0;
}
/*
 * The options ARRAY php's third parameter has taken since 7.3 -- declared in
 * aBuiltinSig[] here and read as an INT, so every documented
 * `setcookie($n,$v,['expires'=>…,'samesite'=>'Lax'])` emitted a cookie with no
 * attributes at ALL: no expiry, no path, no SameSite. The key match is
 * case-insensitive and an unknown key is a ValueError, so a typo cannot silently
 * drop the attribute that makes the cookie safe.
 */
struct VmCookieOpts {
	sxi64 iExpires;
	/* COPIES, not the walk's own pointers: ph7_array_walk hands the callback a
	 * value it reuses for the next entry, so a `const char *` kept out of it is
	 * dangling by the time the header is built. */
	SyBlob sPath, sDomain, sSame;
	int bSecure, bHttpOnly, bPartitioned;
	int bNumericKey;   /* the walk met an integer key: php refuses those apart */
	char zBadKey[64];
};
static void VmCookieOptStr(SyBlob *pOut,ph7_value *pVal)
{
	int nVal = 0;
	const char *zVal = ph7_value_to_string(pVal,&nVal);
	SyBlobReset(pOut);
	if( nVal > 0 ){
		SyBlobAppend(pOut,zVal,(sxu32)nVal);
	}
}
static int VmCookieOptionWalker(ph7_value *pKey,ph7_value *pVal,void *pUserData)
{
	struct VmCookieOpts *pOpt = (struct VmCookieOpts *)pUserData;
	const char *zKey;
	int nKey = 0;
	if( ph7_value_is_int(pKey) ){
		pOpt->bNumericKey = 1;
		return SXERR_ABORT;
	}
	zKey = ph7_value_to_string(pKey,&nKey);
	if( nKey == (int)sizeof("expires")-1 && SyStrnicmp(zKey,"expires",(sxu32)nKey) == 0 ){
		pOpt->iExpires = ph7_value_to_int64(pVal);
	}else if( nKey == (int)sizeof("path")-1 && SyStrnicmp(zKey,"path",(sxu32)nKey) == 0 ){
		VmCookieOptStr(&pOpt->sPath,pVal);
	}else if( nKey == (int)sizeof("domain")-1 && SyStrnicmp(zKey,"domain",(sxu32)nKey) == 0 ){
		VmCookieOptStr(&pOpt->sDomain,pVal);
	}else if( nKey == (int)sizeof("samesite")-1 && SyStrnicmp(zKey,"samesite",(sxu32)nKey) == 0 ){
		VmCookieOptStr(&pOpt->sSame,pVal);
	}else if( nKey == (int)sizeof("secure")-1 && SyStrnicmp(zKey,"secure",(sxu32)nKey) == 0 ){
		pOpt->bSecure = ph7_value_to_bool(pVal);
	}else if( nKey == (int)sizeof("httponly")-1 && SyStrnicmp(zKey,"httponly",(sxu32)nKey) == 0 ){
		pOpt->bHttpOnly = ph7_value_to_bool(pVal);
	}else if( nKey == (int)sizeof("partitioned")-1 && SyStrnicmp(zKey,"partitioned",(sxu32)nKey) == 0 ){
		pOpt->bPartitioned = ph7_value_to_bool(pVal);
	}else{
		sxu32 nCopy = (sxu32)nKey;
		if( nCopy > sizeof(pOpt->zBadKey)-1 ){
			nCopy = sizeof(pOpt->zBadKey)-1;
		}
		SyMemcpy(zKey,pOpt->zBadKey,nCopy);
		pOpt->zBadKey[nCopy] = 0;
		return SXERR_ABORT;   /* the caller reports which key it was */
	}
	return PH7_OK;
}
/*
 * An HTTP-date: "Thu, 19 Nov 1981 08:52:00 GMT", with the three-letter day and
 * month names an HTTP-date is defined in (locale-independent, from sxlib's own
 * tables). Answers the byte count, or 0 for a time the C library will not break
 * down.
 */
PH7_PRIVATE int PH7_VmHttpDate(sxi64 iWhen,char *zBuf,int nBuf)
{
#ifdef PH7_DISABLE_BUILTIN_FUNC
	/* The day/month name tables live behind the same switch: a build without the
	 * builtins has no date to print. */
	(void)iWhen; (void)zBuf; (void)nBuf;
	return 0;
#else
	time_t t = (time_t)iWhen;
	struct tm tm_buf;
	int tm_ok;
#ifdef __WINNT__
	tm_ok = (gmtime_s(&tm_buf,&t) == 0);
#else
	tm_ok = (gmtime_r(&t,&tm_buf) != 0);
#endif
	if( !tm_ok ){
		return 0;
	}
	return SyBufferFormat(zBuf,(sxu32)nBuf,"%.3s, %02d %.3s %04d %02d:%02d:%02d GMT",
		SyTimeGetDay(tm_buf.tm_wday),tm_buf.tm_mday,
		SyTimeGetMonth(tm_buf.tm_mon),1900 + tm_buf.tm_year,
		tm_buf.tm_hour,tm_buf.tm_min,tm_buf.tm_sec);
#endif
}
/*
 * php's sapi_update_response_code: a CHANGED code drops the status line a
 * script wrote, which is then rebuilt from the code; the same code keeps it.
 */
PH7_PRIVATE void PH7_VmUpdateResponseCode(ph7_vm *pVm,int iCode)
{
	if( pVm->iResponseStatus == iCode ){
		return;
	}
	SyBlobReset(&pVm->sStatusLine);
	pVm->iResponseStatus = iCode;
}
/*
 * header("HTTP/..."): the line goes out exactly as written, and the response
 * code is what php reads from it (sapi_extract_response_code) -- the number
 * after the first space that is not followed by another, 200 with no such
 * space, and whatever atoi() makes of anything else.
 */
PH7_PRIVATE void PH7_VmSetStatusLine(ph7_vm *pVm,const char *zLine,sxu32 nLine)
{
	int iCode = 200;
	sxu32 i;
	for( i = 0 ; i < nLine ; ++i ){
		if( zLine[i] == ' ' && (i + 1 >= nLine || zLine[i+1] != ' ') ){
			const char *z = &zLine[i+1];
			const char *zEnd = &zLine[nLine];
			int bNeg = 0;
			iCode = 0;
			while( z < zEnd && (*z == ' ' || (*z >= '\t' && *z <= '\r')) ){
				z++;
			}
			if( z < zEnd && (*z == '-' || *z == '+') ){
				bNeg = *z == '-';
				z++;
			}
			while( z < zEnd && *z >= '0' && *z <= '9' ){
				iCode = iCode * 10 + (*z - '0');
				z++;
			}
			if( bNeg ){
				iCode = -iCode;
			}
			break;
		}
	}
	PH7_VmUpdateResponseCode(pVm,iCode);
	SyBlobReset(&pVm->sStatusLine);
	SyBlobAppend(&pVm->sStatusLine,zLine,nLine);
}
/* Queue a response header, replacing any of the same name. */
PH7_PRIVATE void PH7_VmSetResponseHeader(ph7_vm *pVm,const char *zName,const char *zValue,
	sxu32 nValue)
{
	VmAddResponseHeader(pVm,zName,(sxu32)SyStrlen(zName),zValue,nValue,1);
}
/*
 * Drop any Set-Cookie already queued for this cookie NAME. php does this before it
 * sends the session cookie (php_session_remove_cookie): a request that regenerates
 * its id must not leave the OLD id in the reply beside the new one, and only the
 * cookie of that name goes -- the header name is shared with every other cookie.
 */
PH7_PRIVATE void PH7_VmRemoveCookieByName(ph7_vm *pVm,const char *zName,sxu32 nName)
{
	VmResponseHeader *aHdr = (VmResponseHeader *)SySetBasePtr(&pVm->aResponseHeaders);
	sxu32 i,n = SySetUsed(&pVm->aResponseHeaders);
	for( i = 0 ; i < n ; ){
		const SyString *pVal = &aHdr[i].sValue;
		if( aHdr[i].sName.nByte == sizeof("Set-Cookie")-1
		 && SyStrnicmp(aHdr[i].sName.zString,"Set-Cookie",sizeof("Set-Cookie")-1) == 0
		 && pVal->nByte > nName
		 && SyMemcmp(pVal->zString,zName,nName) == 0
		 && pVal->zString[nName] == '=' ){
			VmDropResponseHeader(pVm, i);
			aHdr = (VmResponseHeader *)SySetBasePtr(&pVm->aResponseHeaders);
			n--;
		}else{
			i++;
		}
	}
}
/*
 * Build the Set-Cookie value php builds, and append it (never replace).
 * PH7_PRIVATE because the session's own cookie is this same header with the
 * session's parameters, not a second spelling of it.
 */
PH7_PRIVATE void PH7_VmEmitCookie(ph7_vm *pVm,const char *zName,sxu32 nName,
	const char *zValue,sxu32 nValue,int bEncode,sxi64 iExpires,
	const char *zPath,sxu32 nPath,const char *zDomain,sxu32 nDomain,
	int bSecure,int bHttpOnly,const char *zSame,sxu32 nSame,int bPartitioned)
{
	SyBlob sWorker;
	SyBlobInit(&sWorker,&pVm->sAllocator);
#ifndef PH7_DISABLE_BUILTIN_FUNC
	if( bEncode ){
		/* RAW url-encoding, php's: a space becomes %20 and `~` is left alone,
		 * which is not what urlencode() does — and a cookie value is read back by
		 * a browser, so the two spellings are not interchangeable. */
		SyUriEncodeRaw(zName,nName,PH7_VmBlobConsumer,&sWorker);
	}else
#else
	(void)bEncode;
#endif
	{
		SyBlobAppend(&sWorker,zName,nName);
	}
	SyBlobAppend(&sWorker,"=",1);
	if( nValue < 1 ){
		/* php replaces an EMPTY value with the literal `deleted` and dates the
		 * cookie to the epoch: that is what "unset this cookie" IS on the wire. */
		SyBlobAppend(&sWorker,"deleted",sizeof("deleted")-1);
		iExpires = 1;
	}else
#ifndef PH7_DISABLE_BUILTIN_FUNC
	if( bEncode ){
		SyUriEncodeRaw(zValue,nValue,PH7_VmBlobConsumer,&sWorker);
	}else
#endif
	{
		SyBlobAppend(&sWorker,zValue,nValue);
	}
#ifndef PH7_DISABLE_BUILTIN_FUNC
	if( iExpires > 0 ){
		char zDate[80];
		int nDate = PH7_VmHttpDate(iExpires,zDate,(int)sizeof(zDate));
		if( nDate > 0 ){
			sxi64 iMaxAge = iExpires - (sxi64)time(0);
			char zTail[64];
			SyBlobAppend(&sWorker,"; expires=",sizeof("; expires=")-1);
			SyBlobAppend(&sWorker,zDate,(sxu32)nDate);
			nDate = SyBufferFormat(zTail,sizeof(zTail),"; Max-Age=%qd",
				iMaxAge < 0 ? (sxi64)0 : iMaxAge);
			SyBlobAppend(&sWorker,zTail,(sxu32)nDate);
		}
	}
#else
	(void)iExpires;
#endif /* PH7_DISABLE_BUILTIN_FUNC */
	if( nPath > 0 ){
		SyBlobAppend(&sWorker,"; path=",sizeof("; path=")-1);
		SyBlobAppend(&sWorker,zPath,nPath);
	}
	if( nDomain > 0 ){
		SyBlobAppend(&sWorker,"; domain=",sizeof("; domain=")-1);
		SyBlobAppend(&sWorker,zDomain,nDomain);
	}
	if( bSecure ){
		SyBlobAppend(&sWorker,"; secure",sizeof("; secure")-1);
	}
	if( bHttpOnly ){
		SyBlobAppend(&sWorker,"; HttpOnly",sizeof("; HttpOnly")-1);
	}
	if( nSame > 0 ){
		SyBlobAppend(&sWorker,"; SameSite=",sizeof("; SameSite=")-1);
		SyBlobAppend(&sWorker,zSame,nSame);
	}
	if( bPartitioned ){
		SyBlobAppend(&sWorker,"; Partitioned",sizeof("; Partitioned")-1);
	}
	VmAddResponseHeader(pVm,"Set-Cookie",10,
		(const char *)SyBlobData(&sWorker),SyBlobLength(&sWorker),
		0 /* bReplace = false */);
	SyBlobRelease(&sWorker);
}
/*
 * Internal helper for setcookie/setrawcookie.
 */
static int VmSetCookieImpl(ph7_context *pCtx, int nArg, ph7_value **apArg, int bEncode)
{
	ph7_vm *pVm = pCtx->pVm;
	const char *zName, *zValue;
	const char *zFunc = bEncode ? "setcookie" : "setrawcookie";
	int nNameLen, nValueLen = 0, bBadOpt = 0;
	struct VmCookieOpts sOpt;
	if( nArg < 1 ){
		ph7_result_bool(pCtx, 0);
		return PH7_OK;
	}
	zName = ph7_value_to_string(apArg[0], &nNameLen);
	if( nNameLen < 1 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"%s(): Argument #1 ($name) must not be empty",zFunc);
	}
	if( VmCookieBadByte(zName,(sxu32)nNameLen,
		VM_COOKIE_NAME_BAD,sizeof(VM_COOKIE_NAME_BAD)-1) ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"%s(): Argument #1 ($name) cannot contain \"=\", \",\", \";\","
			" \" \", \"\\t\", \"\\r\", \"\\n\", \"\\013\", or \"\\014\"",zFunc);
	}
	if( nArg >= 2 ){
		zValue = ph7_value_to_string(apArg[1], &nValueLen);
	}else{
		zValue = "";
	}
	if( !bEncode && VmCookieBadByte(zValue,(sxu32)nValueLen,
		VM_COOKIE_VALUE_BAD,sizeof(VM_COOKIE_VALUE_BAD)-1) ){
		/* Only the RAW value reaches the wire unchanged, so only it is screened;
		 * setcookie() url-encodes and can carry anything. */
		return PH7_VmThrowException(pCtx,"ValueError",
			"%s(): Argument #2 ($value) cannot contain \",\", \";\", \" \","
			" \"\\t\", \"\\r\", \"\\n\", \"\\013\", or \"\\014\"",zFunc);
	}
	SyZero(&sOpt,sizeof(sOpt));
	SyBlobInit(&sOpt.sPath,&pVm->sAllocator);
	SyBlobInit(&sOpt.sDomain,&pVm->sAllocator);
	SyBlobInit(&sOpt.sSame,&pVm->sAllocator);
	if( nArg > 3 && ph7_value_is_array(apArg[2]) ){
		/* php refuses the call shape before it reads a single option */
		SyBlobRelease(&sOpt.sPath);
		SyBlobRelease(&sOpt.sDomain);
		SyBlobRelease(&sOpt.sSame);
		return PH7_VmThrowException(pCtx,"ArgumentCountError",
			"%s(): Expects exactly 3 arguments when argument #3 ($expires_or_options) is an array",zFunc);
	}
	if( nArg >= 3 && ph7_value_is_array(apArg[2]) ){
		bBadOpt = ph7_array_walk(apArg[2],VmCookieOptionWalker,&sOpt) != PH7_OK;
	}else if( nArg >= 3 ){
		sOpt.iExpires = ph7_value_to_int64(apArg[2]);
		if( nArg >= 4 ){
			VmCookieOptStr(&sOpt.sPath,apArg[3]);
		}
		if( nArg >= 5 ){
			VmCookieOptStr(&sOpt.sDomain,apArg[4]);
		}
		if( nArg >= 6 ){
			sOpt.bSecure = ph7_value_to_bool(apArg[5]);
		}
		if( nArg >= 7 ){
			sOpt.bHttpOnly = ph7_value_to_bool(apArg[6]);
		}
	}
	if( !bBadOpt ){
		/* php_setcookie()'s own refusals, in its order, once the options are read */
		const char *zWhy = 0;
		if( VmCookieBadByte((const char *)SyBlobData(&sOpt.sPath),SyBlobLength(&sOpt.sPath),
			VM_COOKIE_VALUE_BAD,sizeof(VM_COOKIE_VALUE_BAD)-1) ){
			zWhy = "\"path\" option cannot contain \",\", \";\", \" \", \"\\t\", \"\\r\", \"\\n\", \"\\013\", or \"\\014\"";
		}else if( VmCookieBadByte((const char *)SyBlobData(&sOpt.sDomain),SyBlobLength(&sOpt.sDomain),
			VM_COOKIE_VALUE_BAD,sizeof(VM_COOKIE_VALUE_BAD)-1) ){
			zWhy = "\"domain\" option cannot contain \",\", \";\", \" \", \"\\t\", \"\\r\", \"\\n\", \"\\013\", or \"\\014\"";
		}else if( sOpt.iExpires >= (ph7_int64)253402300800LL ){
			zWhy = "\"expires\" option cannot have a year greater than 9999";
		}else if( sOpt.bPartitioned && !sOpt.bSecure ){
			zWhy = "\"partitioned\" option cannot be used without \"secure\" option";
		}
		if( zWhy ){
			SyBlobRelease(&sOpt.sPath);
			SyBlobRelease(&sOpt.sDomain);
			SyBlobRelease(&sOpt.sSame);
			return PH7_VmThrowException(pCtx,"ValueError","%s(): %s",zFunc,zWhy);
		}
		/* php's CLI SAPI takes the header and answers TRUE even though nothing will
		 * ever print it; only a real header ALREADY sent is a refusal. */
		if( pVm->bHeadersSent ){
			VmHeadersAlreadySent(pCtx,0);
			ph7_result_bool(pCtx, 0);
		}else{
			if( pVm->bHttpContext ){
				PH7_VmEmitCookie(pVm,zName,(sxu32)nNameLen,zValue,(sxu32)nValueLen,bEncode,
					sOpt.iExpires,
					(const char *)SyBlobData(&sOpt.sPath),SyBlobLength(&sOpt.sPath),
					(const char *)SyBlobData(&sOpt.sDomain),SyBlobLength(&sOpt.sDomain),
					sOpt.bSecure,sOpt.bHttpOnly,
					(const char *)SyBlobData(&sOpt.sSame),SyBlobLength(&sOpt.sSame),
					sOpt.bPartitioned);
			}
			ph7_result_bool(pCtx, 1);
		}
	}
	SyBlobRelease(&sOpt.sPath);
	SyBlobRelease(&sOpt.sDomain);
	SyBlobRelease(&sOpt.sSame);
	if( bBadOpt && sOpt.bNumericKey ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"%s(): option array cannot have numeric keys",zFunc);
	}
	if( bBadOpt ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"%s(): option \"%s\" is invalid",zFunc,sOpt.zBadKey);
	}
	return PH7_OK;
}
/*
 * bool setcookie(string $name [, string $value [, int $expires [, string $path
 *                [, string $domain [, bool $secure [, bool $httponly]]]]]])
 */
static int vm_builtin_setcookie(ph7_context *pCtx, int nArg, ph7_value **apArg)
{
	return VmSetCookieImpl(pCtx, nArg, apArg, 1 /* URL-encode */);
}
/*
 * bool setrawcookie(string $name [, string $value [, ...]])
 */
static int vm_builtin_setrawcookie(ph7_context *pCtx, int nArg, ph7_value **apArg)
{
	return VmSetCookieImpl(pCtx, nArg, apArg, 0 /* no encoding */);
}
/*
 * bool header_register_callback(callable $callback)
 *   The function to call just before the headers are sent -- at the first
 *   output that reaches the client, or at the end of the run when there was
 *   none. One slot: a second registration replaces the first.
 */
static int vm_builtin_header_register_callback(ph7_context *pCtx, int nArg, ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	{
		sxi32 rc = PH7_CheckCallbackArg(pCtx,apArg[0],1,"callback",0);
		if( rc != PH7_OK ){
			return rc;   /* php's TypeError, raised by the screen */
		}
	}
	PH7_MemObjRelease(&pVm->sHeaderCb);
	PH7_MemObjStore(apArg[0],&pVm->sHeaderCb);
	pVm->bHeaderCb = 1;
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/*
 * Register all HTTP response functions with the VM.
 */
PH7_PRIVATE void PH7_RegisterHttpResponseFunctions(ph7_vm *pVm)
{
	static const ph7_builtin_func aFunc[] = {
		{ "header",             vm_builtin_header             },
		{ "header_remove",      vm_builtin_header_remove      },
		{ "headers_sent",       vm_builtin_headers_sent       },
		{ "header_register_callback", vm_builtin_header_register_callback },
		{ "connection_status",  vm_builtin_connection_status  },
		{ "connection_aborted", vm_builtin_connection_aborted },
		{ "ignore_user_abort",  vm_builtin_ignore_user_abort  },
		{ "set_time_limit",     vm_builtin_set_time_limit     },
		{ "headers_list",       vm_builtin_headers_list       },
		{ "http_response_code", vm_builtin_http_response_code },
		{ "setcookie",          vm_builtin_setcookie          },
		{ "setrawcookie",       vm_builtin_setrawcookie       },
	};
	sxu32 n;
	for( n = 0; n < SX_ARRAYSIZE(aFunc); n++ ){
		ph7_create_function(&(*pVm), aFunc[n].zName, aFunc[n].xFunc, 0);
	}
}
