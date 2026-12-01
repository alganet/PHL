/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"

/* memory_limit: php's one sentence for an exhausted ceiling. Defined below, next to
 * the va_list raise funnel; declared here because the plain-message funnel is first. */
static int VmMemLimitMessage(ph7_vm *pVm,char *zBuf,sxu32 nBuf);
/*
 * Section:
 *    Error, diagnostics and type-enforcement machinery: PH7_VmThrowError
 *    and the error-handler invocation path, enum materialization and
 *    on-demand class constants, scalar/union/property/constant/return
 *    type enforcement, the TypeError/ArgumentCountError throwers,
 *    uncaught-exception rendering, VmBuildBacktrace, and the exception
 *    core VmUncaughtException/VmThrowException.
 * Status:
 *    Stable.
 */
/*
 * Remember a diagnostic for error_get_last(). php records the last error that reached
 * DEFAULT processing: one hidden by '@' or by error_reporting() still counts, but one a
 * user handler claimed (by returning true) does not -- so this is called only on the
 * default-processing path.
 */
/*
 * php's answer to a fatal error under a web request (php_error_cb): when its
 * display copy is off and nothing has been sent, a response still at 200
 * becomes "HTTP/1.0 500 Internal Server Error". It does not depend on
 * error_reporting: the bail-out happens whether or not the error is shown.
 */
static void VmFatalHttpStatus(ph7_vm *pVm)
{
	static const char zLine[] = "HTTP/1.0 500 Internal Server Error";
	if( pVm->bHttpContext && pVm->iDisplayErrors == PH7_DISPLAY_ERRORS_OFF
	 && !pVm->bHeadersSent && pVm->iResponseStatus == 200 ){
		PH7_VmSetStatusLine(pVm,zLine,sizeof(zLine)-1);
	}
}
/*
 * php's ignore_repeated_errors: a diagnostic whose message is the one recorded
 * last -- and, unless ignore_repeated_source is on too, raised at the same file
 * and line -- is neither recorded nor printed. error_clear_last() forgets the
 * last one, so the next is new again.
 */
static int VmIsRepeatedError(ph7_vm *pVm,const char *zMsg,sxu32 nMsg,SyString *pFile,sxu32 nLine)
{
	sxu32 nFile = pFile ? pFile->nByte : 0;
	if( pVm->nLastErrType == 0 || !PH7_VmIniGetBool(pVm,"ignore_repeated_errors",0) ){
		return 0;
	}
	if( SyBlobLength(&pVm->sLastErrMsg) != nMsg
	 || (nMsg > 0 && SyMemcmp(SyBlobData(&pVm->sLastErrMsg),zMsg,nMsg) != 0) ){
		return 0;
	}
	if( PH7_VmIniGetBool(pVm,"ignore_repeated_source",0) ){
		return 1;
	}
	return pVm->nLastErrLine == nLine && SyBlobLength(&pVm->sLastErrFile) == nFile
		&& (nFile == 0 || SyMemcmp(SyBlobData(&pVm->sLastErrFile),pFile->zString,nFile) == 0);
}
/* Record a diagnostic for error_get_last(). Answers 0 when php's repeat rule
 * (above) keeps it out of the record, and so out of the display and the log. */
static int VmRecordLastError(ph7_vm *pVm,sxi32 iErr,const char *zMsg,sxu32 nMsg,SyString *pFile,sxu32 nLine)
{
	/* E_ERROR, E_PARSE, E_CORE_ERROR, E_COMPILE_ERROR, E_USER_ERROR and
	 * E_RECOVERABLE_ERROR are php's fatals. */
	if( iErr & (1|4|16|64|256|4096) ){
		VmFatalHttpStatus(pVm);
	}
	/* php clears the last fatal's trace on EVERY error, and keeps one only for
	 * a fatal (E_FATAL_ERRORS) */
	if( pVm->pFatalTrace ){
		ph7_release_value(pVm,pVm->pFatalTrace);
		pVm->pFatalTrace = 0;
	}
	pVm->bFatalTraceWanted = 0;
	if( iErr & (1|4|16|64|256|4096) ){
		if( pVm->pFatalTracePending ){
			pVm->pFatalTrace = pVm->pFatalTracePending;
			pVm->pFatalTracePending = 0;
		}else{
			pVm->bFatalTraceWanted = 1;
		}
	}else if( pVm->pFatalTracePending ){
		ph7_release_value(pVm,pVm->pFatalTracePending);
		pVm->pFatalTracePending = 0;
	}
	if( VmIsRepeatedError(pVm,zMsg,nMsg,pFile,nLine) ){
		return 0;
	}
	pVm->nLastErrType = iErr;
	pVm->nLastErrLine = nLine;
	SyBlobReset(&pVm->sLastErrMsg);
	if( zMsg && nMsg > 0 ){
		SyBlobAppend(&pVm->sLastErrMsg,zMsg,nMsg);
	}
	SyBlobReset(&pVm->sLastErrFile);
	if( pFile ){
		SyBlobAppend(&pVm->sLastErrFile,pFile->zString,pFile->nByte);
	}
	return 1;
}
/*
 * The stream a diagnostic's LOG copy goes to: the registered stderr consumer,
 * or -- for embedders that never wired one -- the program-output consumer, so a
 * diagnostic is never silently swallowed.
 */
static ph7_output_consumer * VmErrConsumer(ph7_vm *pVm)
{
	return pVm->sVmErrConsumer.xConsumer ? &pVm->sVmErrConsumer : &pVm->sVmConsumer;
}
/*
 * php's `display_errors` value table, which is not a boolean one: the directive
 * names a DESTINATION. The words `on`, `yes`, `true` and `stdout` (matched
 * case-insensitively against the WHOLE value, so a stray space defeats them) mean
 * the program output stream and `stderr` means the error stream; anything else is
 * read as a base-ten number the way strtol() reads one -- leading blanks skipped,
 * an optional sign, trailing garbage ignored -- and then TRUNCATED TO EIGHT BITS.
 * That truncation is observable and is why `256` is off, `257` is stdout, `258`
 * is stderr and `-2` is stdout. A truncated value that is neither 0, 1 nor 2 is
 * stdout.
 *
 * The engine read the directive with the plain truth test every other boolean
 * directive gets. `stderr` and `stdout` are WORDS, so both read false and the
 * display copy was switched OFF by the two spellings that ask for it; `2` read
 * true and put on stdout what php puts on stderr; and the truth test trimmed the
 * value, so `ini_set('display_errors','on ')` was on where php reads it as a
 * number and gets off.
 */
PH7_PRIVATE int PH7_VmDisplayErrorsMode(const char *zVal,sxu32 nVal)
{
	sxu64 uAcc = 0;
	sxu32 i = 0;
	int bNeg = 0, bSat = 0;
	unsigned int uMode;
	if( zVal == 0 || nVal < 1 ){
		return PH7_DISPLAY_ERRORS_OFF;
	}
	if( nVal == 2 && SyStrnicmp(zVal,"on",2) == 0 ){ return PH7_DISPLAY_ERRORS_STDOUT; }
	if( nVal == 3 && SyStrnicmp(zVal,"yes",3) == 0 ){ return PH7_DISPLAY_ERRORS_STDOUT; }
	if( nVal == 4 && SyStrnicmp(zVal,"true",4) == 0 ){ return PH7_DISPLAY_ERRORS_STDOUT; }
	if( nVal == 6 && SyStrnicmp(zVal,"stderr",6) == 0 ){ return PH7_DISPLAY_ERRORS_STDERR; }
	if( nVal == 6 && SyStrnicmp(zVal,"stdout",6) == 0 ){ return PH7_DISPLAY_ERRORS_STDOUT; }
	/* strtol()'s own lead-in: the blanks it skips, then one optional sign */
	while( i < nVal && (zVal[i] == ' ' || zVal[i] == '\t' || zVal[i] == '\n'
	    || zVal[i] == '\v' || zVal[i] == '\f' || zVal[i] == '\r') ){
		i++;
	}
	if( i < nVal && (zVal[i] == '+' || zVal[i] == '-') ){
		bNeg = zVal[i] == '-';
		i++;
	}
	while( i < nVal && zVal[i] >= '0' && zVal[i] <= '9' ){
		/* strtol() saturates instead of wrapping, and the remaining digits cannot
		 * move a saturated value: LONG_MAX's low byte is 0xFF and LONG_MIN's 0x00.
		 * The two limits are not symmetric, which is exactly the difference
		 * between `-9223372036854775808` (off) and `-9223372036854775809` (off by
		 * saturation, not by truncation) -- and between the latter and
		 * `9223372036854775808`, which saturates the other way and is stdout. */
		sxu64 uLimit = bNeg ? (sxu64)9223372036854775808ULL : (sxu64)9223372036854775807ULL;
		if( uAcc > uLimit / 10 ){
			bSat = 1;
			break;
		}
		uAcc = uAcc * 10 + (sxu64)(zVal[i] - '0');
		if( uAcc > uLimit ){
			bSat = 1;
			break;
		}
		i++;
	}
	if( bSat ){
		uMode = bNeg ? 0u : 255u;
	}else{
		uMode = (unsigned int)((bNeg ? (sxu64)(0 - uAcc) : uAcc) & 0xFF);
	}
	if( uMode != PH7_DISPLAY_ERRORS_OFF
	 && uMode != PH7_DISPLAY_ERRORS_STDOUT
	 && uMode != PH7_DISPLAY_ERRORS_STDERR ){
		return PH7_DISPLAY_ERRORS_STDOUT;
	}
	return (int)uMode;
}
/*
 * php's error_prepend_string and error_append_string, which wrap every DISPLAY
 * copy written to the program output (php_error_cb), text or HTML: the first
 * before it, the second after its closing newline. Neither touches the log copy
 * or display_errors=stderr's copy.
 */
static void VmDisplayPrepend(ph7_vm *pVm,SyBlob *pCopy)
{
	PH7_VmIniGetStr(pVm,"error_prepend_string",pCopy);
}
static void VmDisplayAppend(ph7_vm *pVm,SyBlob *pCopy)
{
	SyBlob sTail;
	SyBlobInit(&sTail,&pVm->sAllocator);
	PH7_VmIniGetStr(pVm,"error_append_string",&sTail);
	SyBlobAppend(pCopy,SyBlobData(&sTail),SyBlobLength(&sTail));
	SyBlobRelease(&sTail);
}
/*
 * Append the platform newline and hand a finished diagnostic blob to a consumer.
 * bTrack counts the bytes toward program output length (only the stdout DISPLAY
 * copy is program output; the stderr LOG copy is not, and must not perturb
 * headers_sent()/output accounting).
 */
static sxi32 VmWriteDiagnostic(ph7_vm *pVm,ph7_output_consumer *pCons,SyBlob *pMsg,int bTrack)
{
	sxi32 rc;
	/* Append a new line */
#ifdef __WINNT__
	SyBlobAppend(pMsg,"\r\n",sizeof("\r\n")-1);
#else
	SyBlobAppend(pMsg,"\n",sizeof(char));
#endif
	if( bTrack ){
		/* A DISPLAY copy on the program output: php writes it inside
		 * error_append_string, after the newline. */
		VmDisplayAppend(pVm,pMsg);
	}
	/* Invoke the output consumer callback, tracked first: the first output
	 * runs a header callback before it */
	{
		ProcConsumer xCons = pCons->xConsumer;
		void *pUser = pCons->pUserData;
		if( bTrack ){
			VmTrackOutput(pVm, SyBlobLength(pMsg));
		}
		rc = xCons(SyBlobData(pMsg),SyBlobLength(pMsg),pUser);
	}
	return rc;
}
/*
 * php's xmlrpc_errors display copy (php_error_cb): the diagnostic as an XML-RPC
 * fault, on the program output whatever display_errors names and whatever
 * html_errors says, with no blank line before it, no newline after it and no
 * error_prepend_string / error_append_string around it. faultCode is
 * xmlrpc_error_number. zText is `LABEL:BODY in FILE on line N` (a fatal's body
 * already ends in its location and carries its trace). Answers 1 when it wrote.
 */
static int VmXmlrpcDisplay(ph7_vm *pVm,ph7_output_consumer *pCons,const char *zLabel,
	const char *zBody,sxu32 nBody,SyString *pFile,sxu32 nLine,int bAddLoc,sxi32 *pRc)
{
	SyBlob sOut,sNum;
	sxi64 iCode = 0;
	if( !PH7_VmIniGetBool(pVm,"xmlrpc_errors",0) ){
		return 0;
	}
	SyBlobInit(&sOut,&pVm->sAllocator);
	SyBlobInit(&sNum,&pVm->sAllocator);
	PH7_VmIniGetStr(pVm,"xmlrpc_error_number",&sNum);
	if( SyBlobLength(&sNum) > 0 ){
		SyStrToInt64((const char *)SyBlobData(&sNum),SyBlobLength(&sNum),(void *)&iCode,0);
	}
	SyBlobFormat(&sOut,"<?xml version=\"1.0\"?><methodResponse><fault><value><struct><member><name>faultCode"
		"</name><value><int>%qd</int></value></member><member><name>faultString</name><value><string>%s:",
		iCode,zLabel);
	SyBlobAppend(&sOut,zBody,nBody);
	if( bAddLoc && pFile ){
		SyBlobFormat(&sOut," in %.*s on line %u",(int)pFile->nByte,pFile->zString,nLine);
	}
	SyBlobAppend(&sOut,"</string></value></member></struct></value></fault></methodResponse>",
		sizeof("</string></value></member></struct></value></fault></methodResponse>")-1);
	if( pCons && pCons->xConsumer ){
		VmTrackOutput(pVm,SyBlobLength(&sOut));
		*pRc = pCons->xConsumer(SyBlobData(&sOut),SyBlobLength(&sOut),pCons->pUserData);
	}else if( pVm->pEngine && pVm->pEngine->xConf.xOut ){
		/* (the main script's own compile: no VM stream yet, VmWriteCompileCopy) */
		*pRc = pVm->pEngine->xConf.xOut(SyBlobData(&sOut),SyBlobLength(&sOut),pVm->pEngine->xConf.pOutData);
	}
	SyBlobRelease(&sNum);
	SyBlobRelease(&sOut);
	return 1;
}
/*
 * php's `error_log` ini destination, which used to be a directive this engine
 * stored and NOTHING read. Every LOG copy went to the error stream whatever it
 * was set to, so a program that pointed its log at a file -- which is what a
 * framework's bootstrap does before it does anything else -- had its
 * diagnostics written to the terminal instead and an empty log file to show
 * for it. The diagnostic was not lost, but it was not where the program said
 * to put it, and nothing on either end said so.
 *
 * php's routing, which is what this is: with a destination set, the LOG copy is
 * APPENDED to that file behind php's own `[d-M-Y H:i:s e] ` timestamp; with it
 * unset, and with a destination that will not open, it goes to the SAPI logger
 * -- the error stream -- with no timestamp at all. Answers TRUE when the file
 * took the write, so the caller knows the stream copy is not owed.
 */
PH7_PRIVATE int PH7_VmErrorLogToFile(ph7_vm *pVm,const char *zMsg,sxu32 nMsg)
{
#ifdef PH7_DISABLE_BUILTIN_FUNC
	/* The tiny build has neither the stream layer that opens the destination nor
	 * the date breakdown that timestamps it, so every LOG copy stays on the
	 * stream -- which is where a build with no file functions wants it anyway. */
	SXUNUSED(pVm); SXUNUSED(zMsg); SXUNUSED(nMsg);
	return 0;
#else
	const ph7_io_stream *pStream;
	const char *zPath;
	SyBlob sLine;
	void *pHandle;
	int nPath, rc = 0;
	nPath = (int)SyBlobLength(&pVm->sErrLogPath);
	if( nPath < 1 ){
		return 0;
	}
	/* The stream layer opens by C string, and the two doors that write this blob
	 * reset it in place -- so an unterminated path inherits the TAIL of whatever
	 * longer one preceded it, and `-d error_log=/no/such/dir/x.log` followed by
	 * ini_set('error_log','/tmp/a.log') opened "/tmp/a.logh/x.log" and quietly
	 * fell back to the stream. Both doors terminate; this reads the bytes before
	 * the terminator. */
	zPath = (const char *)SyBlobData(&pVm->sErrLogPath);
	pStream = PH7_VmGetStreamDevice(pVm,&zPath,nPath);
	if( pStream == 0 || pStream->xWrite == 0 ){
		return 0;
	}
	/* No warning on the way in: php's logger is SILENT about a destination it
	 * cannot open -- raising one here would be a diagnostic about a diagnostic,
	 * and the recursion is not the only reason php does not. */
	/* ...and open_basedir never sees it: php's logger is a bare open() */
	pVm->nBasedirOff++;
	{
		const ph7_vfs *pVfs = pVm->pEngine->pVfs;
		int bNew = pVfs && pVfs->xFileExists && pVfs->xFileExists(zPath) != PH7_OK;
		pHandle = PH7_StreamOpenHandle(pVm,pStream,zPath,
			PH7_IO_OPEN_CREATE|PH7_IO_OPEN_WRONLY|PH7_IO_OPEN_APPEND|PH7_IO_OPEN_LOG,FALSE,0,FALSE,0,0);
#ifndef __WINNT__
		if( pHandle && bNew && pVfs->xChmod && pVfs->xUmask ){
			/* php's open(O_CREAT, error_log_mode): a file this open made gets
			 * that mode, less the umask */
			int iMask = pVfs->xUmask(0);
			pVfs->xUmask(iMask);
			pVfs->xChmod(zPath,PH7_VmIniErrorLogMode(pVm) & ~iMask);
		}
#else
		SXUNUSED(bNew);
#endif
	}
	pVm->nBasedirOff--;
	/* php's logger writes through a bare descriptor, not a php stream. */
	PH7_VmResourceUnopened(pVm,pHandle);
	if( pHandle == 0 ){
		return 0;
	}
	SyBlobInit(&sLine,&pVm->sAllocator);
	PH7_VmLogTimestamp(pVm,&sLine);
	SyBlobAppend(&sLine,zMsg,nMsg);
#ifdef __WINNT__
	SyBlobAppend(&sLine,"\r\n",sizeof("\r\n")-1);
#else
	SyBlobAppend(&sLine,"\n",sizeof(char));
#endif
	/* One write: php builds the whole line and hands it over in one go, which is
	 * what keeps two processes appending to one log from interleaving mid-line. */
	if( SyBlobLength(&sLine) > 0
	 && pStream->xWrite(pHandle,SyBlobData(&sLine),(ph7_int64)SyBlobLength(&sLine)) > 0 ){
		rc = 1;
	}
	SyBlobRelease(&sLine);
	PH7_StreamCloseHandle(pStream,pHandle);
	return rc;
#endif /* PH7_DISABLE_BUILTIN_FUNC */
}
/*
 * Hand a finished LOG copy to whichever sink `error_log` names. The file wins
 * when it is set and takes the write; the error stream is what is left.
 */
static sxi32 VmWriteErrorLog(ph7_vm *pVm,ph7_output_consumer *pCons,SyBlob *pMsg)
{
	if( PH7_VmErrorLogToFile(pVm,(const char *)SyBlobData(pMsg),SyBlobLength(pMsg)) ){
		return SXRET_OK;
	}
	return VmWriteDiagnostic(pVm,pCons,pMsg,0);
}
/*
 * How many bytes php's UTF-8 decoder (html.c get_next_char) takes at z[0..n):
 * *pbBad says whether they are an ILLEGAL sequence, which is then as many bytes
 * as UTR #36 strategy 2 reports -- never a following byte that is itself a
 * valid lead.
 */
#define VM_UTF8_LEAD(c)  ((c) < 0x80 || ((c) >= 0xC2 && (c) <= 0xF4))
#define VM_UTF8_TRAIL(c) ((c) >= 0x80 && (c) <= 0xBF)
static sxu32 VmUtf8Step(const unsigned char *z,sxu32 n,int *pbBad)
{
	unsigned char c = z[0];
	sxu32 cp;
	*pbBad = 1;
	if( c < 0x80 ){
		*pbBad = 0;
		return 1;
	}
	if( c < 0xC2 ){
		return 1;
	}
	if( c < 0xE0 ){
		if( n < 2 ){
			return 1;
		}
		if( !VM_UTF8_TRAIL(z[1]) ){
			return VM_UTF8_LEAD(z[1]) ? 1 : 2;
		}
		*pbBad = 0;
		return 2;
	}
	if( c < 0xF0 ){
		if( n < 3 || !VM_UTF8_TRAIL(z[1]) || !VM_UTF8_TRAIL(z[2]) ){
			if( n < 2 || VM_UTF8_LEAD(z[1]) ) return 1;
			if( n < 3 || VM_UTF8_LEAD(z[2]) ) return 2;
			return 3;
		}
		cp = ((sxu32)(c & 0x0F) << 12) | ((sxu32)(z[1] & 0x3F) << 6) | (z[2] & 0x3F);
		*pbBad = cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF);
		return 3;
	}
	if( c < 0xF5 ){
		if( n < 4 || !VM_UTF8_TRAIL(z[1]) || !VM_UTF8_TRAIL(z[2]) || !VM_UTF8_TRAIL(z[3]) ){
			if( n < 2 || VM_UTF8_LEAD(z[1]) ) return 1;
			if( n < 3 || VM_UTF8_LEAD(z[2]) ) return 2;
			if( n < 4 || VM_UTF8_LEAD(z[3]) ) return 3;
			return 4;
		}
		cp = ((sxu32)(c & 0x07) << 18) | ((sxu32)(z[1] & 0x3F) << 12)
			| ((sxu32)(z[2] & 0x3F) << 6) | (z[3] & 0x3F);
		*pbBad = cp < 0x10000 || cp > 0x10FFFF;
		return 4;
	}
	return 1;
}
/*
 * php's escape_html for a diagnostic (ENT_COMPAT): &, <, > and the double quote
 * -- and, since its first try answers nothing for a message that is not valid
 * UTF-8 and the retry asks for ENT_SUBSTITUTE, every illegal sequence becomes
 * U+FFFD (a file name with a stray byte in it, say).
 */
static void VmHtmlEscape(SyBlob *pOut,const char *z,sxu32 n)
{
	sxu32 i,iStart = 0;
	for( i = 0 ; i < n ; ){
		const char *zRep;
		sxu32 nStep = 1;
		unsigned char c = (unsigned char)z[i];
		if( c >= 0x80 ){
			int bBad;
			nStep = VmUtf8Step((const unsigned char *)&z[i],n - i,&bBad);
			if( !bBad ){
				i += nStep;
				continue;
			}
			zRep = "\xEF\xBF\xBD";
		}else{
			switch( c ){
			case '&': zRep = "&amp;"; break;
			case '<': zRep = "&lt;"; break;
			case '>': zRep = "&gt;"; break;
			case '"': zRep = "&quot;"; break;
			default: i++; continue;
			}
		}
		SyBlobAppend(pOut,&z[iStart],i - iStart);
		SyBlobAppend(pOut,zRep,(sxu32)SyStrlen(zRep));
		i += nStep;
		iStart = i;
	}
	SyBlobAppend(pOut,&z[iStart],n - iStart);
}
/*
 * php's html_errors display copy (php_error_cb):
 *   `<br />\n<b>LABEL</b>:  MSG in <b>FILE</b> on line <b>N</b><br />` and a newline
 * The message is escaped for an E_ERROR or an E_PARSE there, and for a
 * diagnostic an internal function raised (php_verror escaped it already);
 * an engine one and a user one (trigger_error()) go out as they are.
 */
static void VmHtmlDisplayCopy(SyBlob *pOut,const char *zLabel,const char *zMsg,sxu32 nMsg,
	const char *zFile,sxu32 nFile,const char *zLine,sxu32 nLine,int bEscape)
{
	SyBlobFormat(pOut,"<br />\n<b>%s</b>:  ",zLabel);
	if( bEscape ){
		VmHtmlEscape(pOut,zMsg,nMsg);
	}else{
		SyBlobAppend(pOut,zMsg,nMsg);
	}
	if( zFile ){
		SyBlobAppend(pOut," in <b>",sizeof(" in <b>")-1);
		SyBlobAppend(pOut,zFile,nFile);
		SyBlobAppend(pOut,"</b> on line <b>",sizeof("</b> on line <b>")-1);
		SyBlobAppend(pOut,zLine,nLine);
		SyBlobAppend(pOut,"</b>",sizeof("</b>")-1);
	}
	/* ...and its closing newline is the writer's, as the text copy's is. */
	SyBlobAppend(pOut,"<br />",sizeof("<br />")-1);
}
/* docref_root is not empty: php's precondition for a manual link */
static int VmDocrefRootSet(ph7_vm *pVm)
{
	SyBlob sRoot;
	int bSet;
	SyBlobInit(&sRoot,&pVm->sAllocator);
	PH7_VmIniGetStr(pVm,"docref_root",&sRoot);
	bSet = SyBlobLength(&sRoot) > 0;
	SyBlobRelease(&sRoot);
	return bSet;
}
/*
 * php_verror's manual link, for a diagnostic an internal function raised while
 * html_errors is on and docref_root is set: after the escaped origin
 * (`name(params)`) comes ` [<a href='ROOT DOC'>DOC</a>]`, where DOC is
 * `function.<name>` (a method's `<class>.<name>`), leading underscores off, `_`
 * as `-`, lowercased, and docref_ext appended. Answers 0 when the body does not
 * open with such an origin.
 */
static int VmHtmlDocrefBody(ph7_vm *pVm,SyBlob *pOut,const char *zMsg,sxu32 nMsg)
{
	SyBlob sRoot,sExt,sDoc;
	sxu32 nName = 0,nOrigin,i;
	const char *zClose,*zName,*zFunc;
	sxu32 nFunc;
	while( nName < nMsg && (SyisAlphaNum((unsigned char)zMsg[nName]) || zMsg[nName] == '_'
	                     || zMsg[nName] == '\\' || zMsg[nName] == ':') ){
		nName++;
	}
	if( nName < 1 || nName >= nMsg || zMsg[nName] != '(' || SyisDigit((unsigned char)zMsg[0]) ){
		return 0;
	}
	zClose = 0;
	for( i = nName ; i + 2 < nMsg ; ++i ){
		if( zMsg[i] == ')' && zMsg[i+1] == ':' && zMsg[i+2] == ' ' ){
			zClose = &zMsg[i];
			break;
		}
	}
	if( zClose == 0 ){
		return 0;
	}
	nOrigin = (sxu32)(zClose - zMsg) + 1;
	SyBlobInit(&sRoot,&pVm->sAllocator);
	SyBlobInit(&sExt,&pVm->sAllocator);
	SyBlobInit(&sDoc,&pVm->sAllocator);
	PH7_VmIniGetStr(pVm,"docref_root",&sRoot);
	PH7_VmIniGetStr(pVm,"docref_ext",&sExt);
	zName = zMsg;
	zFunc = zName;
	nFunc = nName;
	{
		sxu32 nClass = 0;
		for( i = 0 ; i + 1 < nName ; ++i ){
			if( zName[i] == ':' && zName[i+1] == ':' ){
				nClass = i;
				zFunc = &zName[i + 2];
				nFunc = nName - i - 2;
				break;
			}
		}
		while( nFunc > 0 && zFunc[0] == '_' ){
			zFunc++;
			nFunc--;
		}
		if( nClass == 0 ){
			SyBlobAppend(&sDoc,"function.",sizeof("function.")-1);
		}else{
			SyBlobAppend(&sDoc,zName,nClass);   /* a method: "<class>." */
			SyBlobAppend(&sDoc,".",1);
		}
	}
	SyBlobAppend(&sDoc,zFunc,nFunc);
	{
		char *z = (char *)SyBlobData(&sDoc);
		sxu32 n = SyBlobLength(&sDoc);
		for( i = 0 ; i < n ; ++i ){
			if( z[i] == '_' ){
				z[i] = '-';
			}else if( z[i] >= 'A' && z[i] <= 'Z' ){
				z[i] = (char)(z[i] + 32);
			}
		}
	}
	SyBlobAppend(&sDoc,SyBlobData(&sExt),SyBlobLength(&sExt));
	VmHtmlEscape(pOut,zMsg,nOrigin);
	SyBlobAppend(pOut," [<a href='",sizeof(" [<a href='")-1);
	SyBlobAppend(pOut,SyBlobData(&sRoot),SyBlobLength(&sRoot));
	SyBlobAppend(pOut,SyBlobData(&sDoc),SyBlobLength(&sDoc));
	SyBlobAppend(pOut,"'>",2);
	SyBlobAppend(pOut,SyBlobData(&sDoc),SyBlobLength(&sDoc));
	SyBlobAppend(pOut,"</a>]",sizeof("</a>]")-1);
	VmHtmlEscape(pOut,&zMsg[nOrigin],nMsg - nOrigin);
	SyBlobRelease(&sRoot);
	SyBlobRelease(&sExt);
	SyBlobRelease(&sDoc);
	return 1;
}
/*
 * php_verror under html_errors: a diagnostic an internal function raises is
 * escaped -- and, with docref_root set, linked to its manual page -- in the
 * MESSAGE, before a handler, error_get_last(), the log or a conversion to an
 * exception (EH_THROW) sees it. Answers 1 with pOut holding that text.
 */
static int VmErrRaisedByInternal(ph7_vm *pVm);
static int VmHtmlInternalMessage(ph7_vm *pVm,sxi32 iErr,const char *zMsg,sxu32 nMsg,SyBlob *pOut)
{
	if( !pVm->bHtmlErrors || (iErr & (256|512|1024|16384)) != 0 /* E_USER_* */
	 || !VmErrRaisedByInternal(pVm) ){
		return 0;
	}
	if( VmDocrefRootSet(pVm) && VmHtmlDocrefBody(pVm,pOut,zMsg,nMsg) ){
		return 1;
	}
	VmHtmlEscape(pOut,zMsg,nMsg);
	return 1;
}
/* ...for a body that already ends in php's ` in FILE on line N`. A fatal with
 * php's own backtrace has the location before `\nStack trace:\n`; php closes
 * the location with its `<br />` and writes the trace after it. */
static void VmHtmlDisplayFromBody(SyBlob *pOut,const char *zLabel,const char *zBody,sxu32 nBody,
	int bEscape)
{
	static const char zTrace[] = "\nStack trace:\n";
	sxu32 nTrace = sizeof(zTrace) - 1,k;
	for( k = 0 ; k + nTrace <= nBody ; ++k ){
		if( SyMemcmp(&zBody[k],zTrace,nTrace) == 0 ){
			SyBlob sHead;
			sxu32 nHead;
			SyBlobInit(&sHead,pOut->pAllocator);
			VmHtmlDisplayFromBody(&sHead,zLabel,zBody,k,bEscape);
			nHead = SyBlobLength(&sHead);
			/* Only a head that ended in a location splits this way; an
			 * uncaught exception's trace sits inside its message. */
			if( nHead >= 10 && SyMemcmp((const char *)SyBlobData(&sHead) + nHead - 10,"</b><br />",10) == 0 ){
				SyBlobAppend(pOut,SyBlobData(&sHead),nHead);
				SyBlobAppend(pOut,&zBody[k],nBody - k);
				SyBlobRelease(&sHead);
				return;
			}
			SyBlobRelease(&sHead);
			break;
		}
	}
	sxu32 iOn = nBody,iIn,i;
	/* The last " on line " followed by digits alone, and the " in " before it. */
	while( iOn > 0 ){
		iOn--;
		if( iOn + 9 < nBody && SyMemcmp(&zBody[iOn]," on line ",9) == 0 ){
			for( i = iOn + 9 ; i < nBody && zBody[i] >= '0' && zBody[i] <= '9' ; ++i ){}
			if( i == nBody ){
				break;
			}
		}
		if( iOn == 0 ){
			iOn = nBody;
			break;
		}
	}
	if( iOn < nBody ){
		for( iIn = iOn ; iIn > 0 ; ){
			iIn--;
			if( iIn + 4 <= iOn && SyMemcmp(&zBody[iIn]," in ",4) == 0 ){
				VmHtmlDisplayCopy(pOut,zLabel,zBody,iIn,&zBody[iIn+4],iOn - iIn - 4,
					&zBody[iOn+9],nBody - iOn - 9,bEscape);
				return;
			}
		}
	}
	VmHtmlDisplayCopy(pOut,zLabel,zBody,nBody,0,0,0,0,bEscape);
}
/*
 * Emit a fatal report as php's two copies, each behind its own ini gate -- the
 * same split VmEmitDiagnostic makes for a warning or a notice, which fatals did
 * not have. The caller hands over the LABEL and a header-less BODY (the sentence,
 * the location and the `Stack trace:` block):
 *   - LOG copy     -> the error (stderr) stream when log_errors is on:
 *                     `PHP LABEL:  BODY`
 *   - DISPLAY copy -> the stream display_errors NAMES: program output (stdout) with
 *                     a leading blank line, `\nLABEL: BODY`, or -- for the `stderr`
 *                     spelling -- the error stream with no blank line, `LABEL: BODY`.
 * php prints BOTH when both are on, and the two are not the same bytes: the
 * display copy has no `PHP ` prefix, ONE space after the colon and a leading blank
 * line. Every fatal here used to be built as the log shape and then written to
 * whichever channel was on, so `display_errors=1` printed the stderr wording to
 * stdout and `display_errors=1 log_errors=1` printed one copy where php prints two.
 * Stock CLI php (display_errors off, log_errors on) is the one setting where the
 * old routing happened to be right, which is why it stood.
 */
static sxi32 VmEmitFatalReport(ph7_vm *pVm,const char *zLabel,const char *zBody,sxu32 nBody)
{
	SyBlob sCopy;
	sxi32 rc = SXRET_OK;
	if( pVm->bLogErrors ){
		SyBlobInit(&sCopy,&pVm->sAllocator);
		SyBlobFormat(&sCopy,"PHP %s:  ",zLabel);
		SyBlobAppend(&sCopy,zBody,nBody);
		rc = VmWriteErrorLog(pVm,VmErrConsumer(pVm),&sCopy);
		SyBlobRelease(&sCopy);
	}
	if( pVm->iDisplayErrors != PH7_DISPLAY_ERRORS_OFF
	 && !(pVm->bFatalNoDisplay
	      && !(pVm->iDisplayErrors == PH7_DISPLAY_ERRORS_STDERR && !pVm->bHtmlErrors)) ){
		int bErrStream = pVm->iDisplayErrors == PH7_DISPLAY_ERRORS_STDERR && !pVm->bHtmlErrors;
		sxi32 rc2;
		if( VmXmlrpcDisplay(pVm,&pVm->sVmConsumer,zLabel,zBody,nBody,0,0,0,&rc2) ){
			return rc == SXRET_OK ? rc2 : rc;
		}
		SyBlobInit(&sCopy,&pVm->sAllocator);
		if( !bErrStream ){
			VmDisplayPrepend(pVm,&sCopy);
		}
		if( pVm->bHtmlErrors ){
			/* Every report here is an E_ERROR: escaped. php prints the HTML
			 * copy to the output whatever display_errors names. */
			VmHtmlDisplayFromBody(&sCopy,zLabel,zBody,nBody,1);
		}else{
			if( !bErrStream ){
				/* php's text-mode display copy is prefixed with a blank line */
				SyBlobAppend(&sCopy,"\n",sizeof(char));
			}
			SyBlobFormat(&sCopy,"%s: ",zLabel);
			SyBlobAppend(&sCopy,zBody,nBody);
		}
		rc2 = VmWriteDiagnostic(pVm,
			bErrStream ? VmErrConsumer(pVm) : &pVm->sVmConsumer,&sCopy,!bErrStream);
		SyBlobRelease(&sCopy);
		/* keep the first failure rather than letting a later successful write mask it */
		if( rc == SXRET_OK ){
			rc = rc2;
		}
	}
	return rc;
}
/*
 * Throw a run-time error and invoke the supplied VM output consumer callback.
 * Refer to the implementation of [ph7_context_throw_error()] for additional
 * information.
 */
/*
 * Is the diagnostic being reported raised by an INTERNAL function -- one called from
 * the activation now running, or a builtin whose body is embedded PHP? php calls the
 * error handler from EG(current_execute_data), which is that function's frame when it
 * has one; a folded call links no record (bFoldedCallee), and an opcode's own
 * diagnostic has no function running at all. A builtin that loaded the unit now
 * running (spl_autoload()) shares this activation but not its include depth: that
 * unit's own code raised the diagnostic, not the builtin.
 */
static int VmErrRaisedByInternal(ph7_vm *pVm)
{
	VmNativeCall *pNat = pVm->pNativeCall;
	while( pNat && pNat->bElided ){
		pNat = pNat->pPrev;
	}
	if( pNat && pNat->pFrame == (void *)pVm->pFrame
	 && pNat->nIncDepth == SySetUsed(&pVm->aIncFrame) ){
		return 1;
	}
	return PH7_VmPreludeBuiltinFrame(pVm,0,0) != 0;
}
static sxi32 VmInvokeErrorHandler(ph7_vm *pVm, sxi32 iErr, const char *zMessage, sxi32 nLen, SyString *pFile, sxi32 iLine)
{
	/* A handler is only called for the levels it was REGISTERED for. php ANDs
	 * set_error_handler()'s $error_levels against the error's own bit and, when
	 * it misses, does NOT walk down to an outer handler -- the diagnostic falls
	 * straight through to the engine's own reporting, which is what returning
	 * TRUE below means. */
	if( !ph7_value_is_null(&pVm->sErrCB)
	 && (pVm->iErrCBLevels & (sxi64)PH7_VmErrPhpBit(iErr)) != 0 ){
		ph7_value apArg[4];
		ph7_value *apArgPtr[4];
		ph7_value sResult;
		ph7_value sRunning;
		SyString sErr;
		int bReport;
		int bInternal = 0;
		if( pVm->pHeldExc || pVm->pHeldStoreExc
		 || (pVm->pHandlerThrew != 0 && pVm->pHandlerThrew == pVm->pNativeCall) ){
			/* php calls no userland function while an exception is pending --
			 * one held for the running internal call, or the one this handler
			 * threw for an earlier diagnostic of it: the call is skipped, and
			 * with it the diagnostic, neither printed nor recorded. */
			return 0;
		}
		/* PH7_CTX_NOTICE is the engine's own severity token, 3 — a number php has no
		 * E_* constant for. The reporting mask and the "Notice: " label already read
		 * it as E_NOTICE; the handler was the one place it leaked, so a userland
		 * `set_error_handler` saw `$errno === 3` where php passes 8 and an
		 * `if ($errno & E_NOTICE)` test simply never fired. */
		if( iErr == PH7_CTX_NOTICE ){
			iErr = 8; /* E_NOTICE */
		}
		/* Prepare arguments */
		PH7_MemObjInitFromInt(pVm,&apArg[0],iErr);
			/* use explicit message length to avoid reading past buffer */
			SyStringInitFromBuf(&sErr,zMessage,nLen);
			PH7_MemObjInitFromString(pVm,&apArg[1],&sErr);
		if( pFile ){
			SyStringInitFromBuf(&sErr,pFile->zString,pFile->nByte);
			PH7_MemObjInitFromString(pVm,&apArg[2],&sErr);
		}else{
			PH7_MemObjInit(pVm,&apArg[2]);
		}
		PH7_MemObjInitFromInt(pVm,&apArg[3],iLine);
		PH7_MemObjInit(pVm,&sResult);
		/* Set up pointer array */
		apArgPtr[0] = &apArg[0];
		apArgPtr[1] = &apArg[1];
		apArgPtr[2] = &apArg[2];
		apArgPtr[3] = &apArg[3];
		/* php HIDES the handler for the duration of its own call: a diagnostic the
		 * handler itself raises reaches the engine's reporting instead of
		 * re-entering (PHL recursed until the stack ran out and printed nothing at
		 * all), and `set_error_handler()` called from inside one therefore replaces
		 * an EMPTY entry. What the handler leaves behind decides who is installed
		 * when it returns: an untouched slot gets the original back, and anything
		 * the handler installed itself STAYS. */
		PH7_MemObjInit(pVm,&sRunning);
		PH7_MemObjStore(&pVm->sErrCB,&sRunning);
		PH7_MemObjRelease(&pVm->sErrCB);
		MemObjSetType(&pVm->sErrCB,MEMOBJ_NULL);
		/* Call the handler */
		{
			char zReason[256];
			const char *zWhy;
			sxi32 rcCb;
			/* php stores the handler as a bare value and resolves it again at every
			 * call, against the scope the diagnostic was raised in -- not the one
			 * set_error_handler() ran in. A private or protected method registered
			 * from inside its class is therefore uncallable from outside it, and
			 * zend_call_function() throws `Invalid callback C::m, <reason>` in
			 * place of the diagnostic. The dispatcher skipped it in silence and the
			 * engine reported the diagnostic itself. */
			zWhy = PH7_VmCallableReason(pVm,&sRunning,zReason,sizeof(zReason));
			if( zWhy ){
				SyBlob sMsg;
				SyBlobInit(&sMsg,&pVm->sAllocator);
				SyBlobAppend(&sMsg,"Invalid callback ",sizeof("Invalid callback ")-1);
				PH7_VmCallableName(pVm,&sRunning,&sMsg);
				SyBlobFormat(&sMsg,", %s",zWhy);
				rcCb = VmThrowBuiltinError(pVm,"Error",sizeof("Error")-1,&sMsg);
				/* No caller of this dispatcher routes a status: park it for the
				 * fetch-point router, as the user-call dispatcher does for a
				 * handler that throws by itself. */
				VmBoundaryPark(pVm,rcCb);
			}else if( VmErrRaisedByInternal(pVm) ){
				bInternal = 1;
				rcCb = PH7_VmCallUserFunction(pVm,&sRunning,4,apArgPtr,&sResult);
			}else{
				/* Raised by the running userland code itself -- an opcode, or a
				 * call php's compiler folded into one (`sprintf('%s', $a)`,
				 * `strval($a)`): php calls the handler from that frame, so it is
				 * no internal callback. Its frame carries the call site and no
				 * builtin sits above it, its arguments bind in that file's mode,
				 * and a too-few error names where it was "passed in". */
				rcCb = PH7_VmCallUserFunctionWithMap(pVm,&sRunning,4,apArgPtr,&sResult,0);
			}
			if( ph7_value_is_null(&pVm->sErrCB) ){
				PH7_MemObjStore(&sRunning,&pVm->sErrCB);
			}
			PH7_MemObjRelease(&sRunning);
			if( rcCb == PH7_EXCEPTION || rcCb == PH7_ABORT ){
				/* The handler threw (or aborted) instead of returning: php never
				 * reports the original diagnostic then — the exception supersedes
				 * it (and is routed by the boundary parking / fetch-point router).
				 * Reporting it here would print a spurious Warning AFTER the
				 * user's catch already ran. An internal function that raised it
				 * goes on in php with the exception pending, and calls the handler
				 * no more. */
				if( bInternal ){
					pVm->pHandlerThrew = pVm->pNativeCall;
				}
				PH7_MemObjRelease(&apArg[0]);
				PH7_MemObjRelease(&apArg[1]);
				PH7_MemObjRelease(&apArg[2]);
				PH7_MemObjRelease(&apArg[3]);
				PH7_MemObjRelease(&sResult);
				return FALSE;
			}
		}
		/* Does the engine still report this diagnostic itself?
		 *
		 * php's rule is IDENTITY, not truthiness: `zend_user_error_handler` falls
		 * through to the built-in reporter only when the handler returned the
		 * BOOLEAN false. EVERY other answer means handled -- including the two
		 * commonest shapes there are, a bare `return;` and a handler with no return
		 * statement at all, both of which arrive here as NULL.
		 *
		 * This coerced the answer to bool, so seven of php's fourteen answers
		 * reported through: null, a bare return, 0, 0.0, "", "0" and []. Every
		 * `set_error_handler(function () {})` in the world -- the idiom a library
		 * uses to SILENCE a call it expects to fail -- printed the diagnostic
		 * anyway. It is the single largest divergence in the ecosystem gate: 930 of
		 * twig's 1949 accepted baseline lines are one `unserialize()` inside exactly
		 * that idiom, in symfony/phpunit-bridge.
		 *
		 * Read before the release, and before any coercion. */
		bReport = (sResult.iFlags & MEMOBJ_BOOL) != 0 && sResult.x.iVal == 0;
		/* Release */
		PH7_MemObjRelease(&apArg[0]);
		PH7_MemObjRelease(&apArg[1]);
		PH7_MemObjRelease(&apArg[2]);
		PH7_MemObjRelease(&apArg[3]);
		PH7_MemObjRelease(&sResult);
		return bReport ? TRUE : FALSE;
	}
	/* No handler, always call error handler */
	return TRUE;
}
/*
 * php's diagnostic label for a severity/errno (display shape; the caller
 * appends ": " after it). The PH7_CTX_* levels map to their php analogs, and
 * raw E_* errnos passed through by builtins/deprecation sites map by value.
 * PH7_CTX_ERR keeps the engine's native "Error" label: many CTX_ERR
 * diagnostics are PHL-specific continue-running notices php never prints, so
 * claiming php's "Fatal error" there would mislabel them — the per-diagnostic
 * severity reclassification is the remaining audit tail. Note the raw
 * errno reaches user handlers untouched (e.g. 8192 for E_DEPRECATED); this
 * only picks the DISPLAY label.
 */
/*
 * Map an internal severity onto php's error_reporting bit, then ask whether the current
 * error_reporting() level wants it. PH7 only had the bErrReport boolean, so ANY non-zero
 * level reported everything and `error_reporting(E_ALL & ~E_DEPRECATED)` still printed
 * every deprecation.
 */
PH7_PRIVATE sxi32 PH7_VmErrPhpBit(sxi32 iErr)
{
	switch( iErr ){
	case PH7_CTX_WARNING:            /* == 2 == E_WARNING */
		return 2;
	case 512  /* E_USER_WARNING */:
		return 512;
	case PH7_CTX_NOTICE:             /* 3 */
	case 8    /* E_NOTICE */:
		return 8;
	case 1024 /* E_USER_NOTICE */:
		return 1024;
	case 8192 /* E_DEPRECATED */:
		return 8192;
	case 16384 /* E_USER_DEPRECATED */:
		return 16384;
	case 256  /* E_USER_ERROR */:
		return 256;
	/* The COMPILER's three, which php reports under bits of their own rather
	 * than under E_WARNING/E_ERROR: a diagnostic the compiler raises is
	 * E_COMPILE_WARNING or E_COMPILE_ERROR, and the parser's own refusal is
	 * E_PARSE. `error_reporting(E_ALL & ~E_COMPILE_WARNING)` hides the first
	 * and leaves a compile-time E_WARNING standing, which is a distinction
	 * only these rows can express. */
	case 4    /* E_PARSE */:
		return 4;
	case 64   /* E_COMPILE_ERROR */:
		return 64;
	case 128  /* E_COMPILE_WARNING */:
		return 128;
	default:
		return 1; /* E_ERROR and everything else fatal-ish */
	}
}
static int VmErrReportWants(ph7_vm *pVm,sxi32 iErr)
{
	if( !pVm->bErrReport ){
		return 0;
	}
	return (pVm->iErrMask & PH7_VmErrPhpBit(iErr)) != 0;
}
static const char * VmDiagnosticLabel(sxi32 iErr)
{
	switch(iErr){
	case PH7_CTX_WARNING:          /* == 2 == E_WARNING */
	case 512  /* E_USER_WARNING */:
		return "Warning";
	case PH7_CTX_NOTICE:           /* 3 */
	case 8    /* E_NOTICE */:
	case 1024 /* E_USER_NOTICE */:
		return "Notice";
	case 8192  /* E_DEPRECATED */:
	case 16384 /* E_USER_DEPRECATED */:
		return "Deprecated";
	case 256 /* E_USER_ERROR */:
		return "Fatal error";
	default:
		return "Error";
	}
}
/*
 * Append php's display-shape diagnostic header/trailer around a message:
 * `LABEL: <func(): >message in FILE on line LINE`. The LINE is a fixed 1
 * pending the runtime-line-tracking gate (correct for `-r` one-liners;
 * cross-engine tests wildcard it with %d) — the SHAPE is php's, so tests can
 * be authored cross-engine with --EXPECTF--.
 */
static void VmDiagnosticHeader(SyBlob *pWorker,sxi32 iErr)
{
	SyBlobFormat(pWorker,"%s: ",VmDiagnosticLabel(iErr));
}
/*
 * WHERE a diagnostic happened, as php reports it.
 *
 * Normally the file being executed and the current line, with php's floor of 1 for a
 * line the engine never recorded. But a diagnostic can be raised with no PHP frame
 * under it at all -- php tests `EG(current_execute_data) == NULL` and then has nothing
 * to name, so `zend_get_executed_filename()` answers the literal string "Unknown" and
 * the line is 0. The shutdown destructor pass is where PHL reaches that state: the
 * refusal of a non-public __destruct is raised BETWEEN bodies, after the program's last
 * statement. A diagnostic raised INSIDE a destructor body has a frame again and reports
 * its real file and line, which is why this is a flag the raise site sets and not the
 * whole phase.
 */
static sxu32 VmDiagnosticWhere(ph7_vm *pVm,SyString **ppFile)
{
	static SyString sNoFrame = { "Unknown", sizeof("Unknown")-1 };
	if( pVm->bNoFrameLoc ){
		*ppFile = &sNoFrame;
		return 0;
	}
	if( pVm->nRecvLine && pVm->pRecvFrame == (void *)pVm->pFrame ){
		/* a parameter's coercion (VmEnforceArgType): php's RECV is the callee's */
		if( pVm->pRecvFile && SyStringLength(pVm->pRecvFile) > 0 ){
			*ppFile = (SyString *)pVm->pRecvFile;
		}
		return pVm->nRecvLine;
	}
	{
		/* A prelude builtin has no frame at all in php -- it is an INTERNAL
		 * function there -- so a diagnostic raised under one is reported at the
		 * call the program wrote, not inside the chunk (which is one line, so
		 * every one of them said `on line 1`). */
		SyString *pCallFile = 0;
		sxu32 nCallLine = 0;
		if( PH7_VmPreludeBuiltinFrame(&(*pVm),&pCallFile,&nCallLine) ){
			if( pCallFile ){
				*ppFile = pCallFile;
			}
			return nCallLine ? nCallLine : 1;
		}
	}
	{
		/* The file the RUNNING code is in, which is the defining file of the
		 * innermost active function -- not the top of the include stack. The two
		 * agree only while top-level code is running: once a call reaches a
		 * function defined in another unit, the include stack has moved on, so
		 * every diagnostic raised inside a library named the ENTRY SCRIPT. In a
		 * composer tree that is every warning any vendor package raises, and it is
		 * what a framework's error handler logs. The line was already right. */
		SyString *pUnit = PH7_VmExecutingUnitFile(&(*pVm));
		if( pUnit && pUnit->nByte > 0 ){
			*ppFile = pUnit;
		}
	}
	return pVm->nCurLine ? pVm->nCurLine : 1;
}
/*
 * session.auto_start's session_start() runs before any script, where php names
 * the phase instead of a function: `PHP Request Startup: ...`. Answers the
 * message to report, rewritten into pOut when that applies.
 */
static const char * VmDiagnosticReqStartup(ph7_vm *pVm,const char *zMsg,sxu32 *pnMsg,SyBlob *pOut)
{
	static const char zFrom[] = "session_start(): ";
	static const char zTo[] = "PHP Request Startup: ";
	if( !pVm->bReqStartup || *pnMsg < sizeof(zFrom)-1
	 || SyMemcmp(zMsg,zFrom,sizeof(zFrom)-1) != 0 ){
		return zMsg;
	}
	SyBlobReset(pOut);
	SyBlobAppend(pOut,zTo,sizeof(zTo)-1);
	SyBlobAppend(pOut,&zMsg[sizeof(zFrom)-1],*pnMsg - (sxu32)(sizeof(zFrom)-1));
	*pnMsg = SyBlobLength(pOut);
	return (const char *)SyBlobData(pOut);
}
static void VmDiagnosticLocation(SyBlob *pWorker,SyString *pFile,sxu32 nLine)
{
	if( pFile ){
		/* nLine arrives already normalized by VmDiagnosticWhere: "no line recorded"
		 * is php's 1, and a raise with no frame under it is php's literal 0. */
		SyBlobFormat(pWorker," in %.*s on line %u",(int)pFile->nByte,pFile->zString,nLine);
	}
}
/*
 * php's LOG-shape diagnostic header: `PHP LABEL:  <func(): >` -- the `PHP `
 * prefix and TWO spaces after the colon, matching the compile-error path
 * (compile.c) and stock CLI's stderr log copy.
 */
static void VmDiagnosticLogHeader(SyBlob *pWorker,sxi32 iErr)
{
	SyBlobAppend(pWorker,"PHP ",sizeof("PHP ")-1);
	SyBlobFormat(pWorker,"%s:  ",VmDiagnosticLabel(iErr));
}
/*
 * Prepend php's `func(): ` qualifier to a diagnostic body.
 *
 * php puts the raising function's name in the MESSAGE, not in the printed header,
 * so its user error handler ($errstr), its error_get_last()['message'] and its
 * printed copy all carry the same text. PHL used to add it in the two header
 * builders above, i.e. only to the PRINTED copy -- so a set_error_handler() that
 * matched on the function name never fired, and error_get_last() answered a body
 * php never produces. Building it into the message here is the single place that
 * fixes all three. Builtins that already spell the qualifier into their own text
 * (`fopen(%s): Failed to open stream`) pass a NULL name and are untouched.
 */
static void VmDiagnosticQualify(SyBlob *pOut,SyString *pFuncName)
{
	if( pFuncName && pFuncName->nByte > 0 ){
		SyBlobAppend(pOut,pFuncName->zString,pFuncName->nByte);
		SyBlobAppend(pOut,"(): ",sizeof("(): ")-1);
	}
}
/*
 * Emit a runtime diagnostic as php's two copies, each behind its own ini gate
 * (the caller has already cleared the error_reporting() mask and the '@' gate):
 *   - LOG copy     -> the error (stderr) stream when log_errors is on:
 *                     `PHP LABEL:  BODY in FILE on line N`
 *   - DISPLAY copy -> the stream display_errors NAMES: program output (stdout) with
 *                     a leading blank line, `\nLABEL: BODY in FILE on line N`, or --
 *                     for the `stderr` spelling -- the error stream with no blank
 *                     line. php writes the stderr form with fprintf(), outside the
 *                     output layer, so an ob_start() never captures it and it does
 *                     not count toward the program's output length.
 * BODY already carries php's `func(): ` qualifier (VmDiagnosticQualify).
 * Stock CLI php (display_errors off, log_errors on) writes only the stderr copy,
 * keeping program stdout clean. BODY/location are shared; only the header and the
 * display copy's leading blank line differ. sWorker is reused across the two
 * copies; BODY must live in a separate buffer (it does at both call sites).
 */
static sxi32 VmEmitDiagnostic(ph7_vm *pVm,sxi32 iErr,
	const char *zBody,sxu32 nBody,SyString *pFile,sxu32 nLine)
{
	SyBlob *pWorker = &pVm->sWorker;
	sxi32 rc = SXRET_OK;
	if( pVm->bLogErrors ){
		SyBlobReset(pWorker);
		VmDiagnosticLogHeader(pWorker,iErr);
		SyBlobAppend(pWorker,zBody,nBody);
		VmDiagnosticLocation(pWorker,pFile,nLine);
		rc = VmWriteErrorLog(pVm,VmErrConsumer(pVm),pWorker);
	}
	if( pVm->iDisplayErrors != PH7_DISPLAY_ERRORS_OFF ){
		sxi32 rcX = SXRET_OK;
		if( VmXmlrpcDisplay(pVm,&pVm->sVmConsumer,VmDiagnosticLabel(iErr),zBody,nBody,pFile,nLine,1,&rcX) ){
			return rc == SXRET_OK ? rcX : rc;
		}
	}
	if( pVm->iDisplayErrors != PH7_DISPLAY_ERRORS_OFF ){
		int bErrStream = pVm->iDisplayErrors == PH7_DISPLAY_ERRORS_STDERR && !pVm->bHtmlErrors;
		sxi32 rc2;
		SyBlobReset(pWorker);
		if( !bErrStream ){
			VmDisplayPrepend(pVm,pWorker);
		}
		if( pVm->bHtmlErrors ){
			char zLine[16];
			int nLineText = SyBufferFormat(zLine,sizeof(zLine),"%u",nLine);
			/* an internal function's message arrives escaped already
			 * (VmHtmlInternalMessage); php escapes again only an E_ERROR's
			 * or an E_PARSE's */
			VmHtmlDisplayCopy(pWorker,VmDiagnosticLabel(iErr),zBody,nBody,
				pFile ? pFile->zString : 0,pFile ? pFile->nByte : 0,zLine,(sxu32)nLineText,
				iErr == 1 || iErr == 4);
		}else{
			if( !bErrStream ){
				/* php's text-mode display copy is prefixed with a blank line */
				SyBlobAppend(pWorker,"\n",sizeof(char));
			}
			VmDiagnosticHeader(pWorker,iErr);
			SyBlobAppend(pWorker,zBody,nBody);
			VmDiagnosticLocation(pWorker,pFile,nLine);
		}
		rc2 = VmWriteDiagnostic(pVm,
			bErrStream ? VmErrConsumer(pVm) : &pVm->sVmConsumer,pWorker,!bErrStream);
		/* keep the first failure (e.g. a PH7_ABORT from a broken stderr) rather
		 * than letting a later successful write mask it */
		if( rc == SXRET_OK ){
			rc = rc2;
		}
	}
	return rc;
}
/*
 * php's EH_THROW (zend_replace_error_handling): a warning raised while a door
 * holds it is not a warning at all. The first becomes the door's exception and
 * every later one is dropped -- no handler, no error_get_last(), and no `@`
 * can keep it a warning. Notices and deprecations are reported as usual.
 */
static int VmEhThrowCapture(ph7_vm *pVm,sxi32 iErr,const char *zMsg,sxu32 nMsg)
{
	if( pVm->pEhThrow == 0 ){
		return 0;
	}
	if( iErr != PH7_CTX_WARNING && iErr != 32 /* E_CORE_WARNING */
	 && iErr != 128 /* E_COMPILE_WARNING */ && iErr != 512 /* E_USER_WARNING */ ){
		return 0;
	}
	if( SyBlobLength(pVm->pEhThrow) == 0 ){
		SyBlobAppend(pVm->pEhThrow,zMsg,nMsg);
		SyBlobNullAppend(pVm->pEhThrow);
	}
	return 1;
}
PH7_PRIVATE sxi32 PH7_VmThrowError(
	ph7_vm *pVm,         /* Target VM */
	SyString *pFuncName, /* Function name. NULL otherwise */
	sxi32 iErr,          /* Severity level: [i.e: Error,Warning or Notice]*/
	const char *zMessage /* Null terminated error message */
	)
{
	SyBlob sMsg;
	SyString *pFile;
	sxu32 nMsg;
	sxu32 nLine;
	sxi32 rc = SXRET_OK;
	char zMemMsg[128];
	if( VmMemLimitMessage(&(*pVm),zMemMsg,sizeof(zMemMsg)) ){
		/* Every engine "out of memory" wording downstream of the ceiling becomes
		 * php's one sentence, raised as php raises it: a bailing E_ERROR with its
		 * trace (error_get_last() type 1, exit status 255). */
		PH7_VmFatalError(&(*pVm),"%s",zMemMsg);
		return PH7_VmFatalHalt(&(*pVm));
	}
	nMsg = (sxu32)SyStrlen(zMessage);
	if( pVm->pConstCycleAttr && pVm->nConstEvalDepth > 0 && iErr != PH7_CTX_ERR ){
		/* A constant expression that met a self-referencing constant goes on with
		 * a null where php has already thrown (VmConstCycleThrow raises it at the
		 * outermost evaluation): what the rest of it would say never happened. */
		return SXRET_OK;
	}
	if( pVm->nSpeculative > 0 ){
		/* Speculative evaluation (PH7_VmEvalConstExpr): the value is being LOOKED at,
		 * not produced, so this diagnostic never happened. Count it -- the caller reads
		 * the counter as "php's compiler would not have folded this". */
		pVm->nSpecDiag++;
		return SXRET_OK;
	}
	/* Peek the processed file if available */
	pFile = (SyString *)SySetPeek(&pVm->aFiles);
	nLine = VmDiagnosticWhere(&(*pVm),&pFile);
	SyBlobInit(&sMsg,&pVm->sAllocator);
	if( pFuncName && pFuncName->nByte > 0 ){
		/* Qualify only when there IS a name: PH7_VmMemoryError() reports an
		 * out-of-memory fatal through this path with none, and must not need
		 * an allocation to say so. */
		VmDiagnosticQualify(&sMsg,pFuncName);
		SyBlobAppend(&sMsg,zMessage,nMsg);
		zMessage = (const char *)SyBlobData(&sMsg);
		nMsg = SyBlobLength(&sMsg);
	}
	if( pVm->bReqStartup ){
		SyBlob sStart;
		SyBlobInit(&sStart,&pVm->sAllocator);
		zMessage = VmDiagnosticReqStartup(pVm,zMessage,&nMsg,&sStart);
		if( zMessage == (const char *)SyBlobData(&sStart) ){
			SyBlobReset(&sMsg);
			SyBlobAppend(&sMsg,zMessage,nMsg);
			zMessage = (const char *)SyBlobData(&sMsg);
		}
		SyBlobRelease(&sStart);
	}
	{
		SyBlob sHtml;
		SyBlobInit(&sHtml,&pVm->sAllocator);
		if( VmHtmlInternalMessage(pVm,iErr,zMessage,nMsg,&sHtml) ){
			SyBlobReset(&sMsg);
			SyBlobAppend(&sMsg,SyBlobData(&sHtml),SyBlobLength(&sHtml));
			zMessage = (const char *)SyBlobData(&sMsg);
			nMsg = SyBlobLength(&sMsg);
		}
		SyBlobRelease(&sHtml);
	}
	if( VmEhThrowCapture(pVm,iErr,zMessage,nMsg) ){
		SyBlobRelease(&sMsg);
		return SXRET_OK;
	}
	/* Check for user error handler. php calls it whatever error_reporting() says
	 * (see VmThrowErrorAp) -- the mask gates only the printed copy below. */
	if( pVm->pEhThrow != 0 /* php's EH_THROW reaches no handler, whatever the level */
	 || VmInvokeErrorHandler(pVm, iErr, zMessage, (sxi32)nMsg, pFile, (sxi32)nLine) ){
		if( VmRecordLastError(&(*pVm),iErr,zMessage,nMsg,pFile,nLine)
		 && VmErrReportWants(pVm,iErr) && pVm->nErrSuppress == 0 ){
			/* error_reporting() masks a severity out of the DISPLAY, and inside
			 * '@' php still runs the handler (done just above) but prints
			 * nothing itself. */
			rc = VmEmitDiagnostic(pVm,iErr,zMessage,nMsg,pFile,nLine);
		}
	}
	SyBlobRelease(&sMsg);
	return rc;
}
/*
 * Raise an out-of-memory fatal and request a clean VM halt.
 *
 * This is the single choke point for surfacing an allocation failure that would
 * otherwise produce a silently-wrong result (a truncated string/array returned
 * with a success status). It mirrors PHP's non-catchable OOM fatal: it emits a
 * fatal-level diagnostic, sets a nonzero process exit status, and requests a
 * VM-wide halt that unwinds via the OP_CALL/abort path — which still runs
 * register_shutdown_function() callbacks (see PH7_VmByteCodeExec). Callers
 * return the value of this function (PH7_ABORT) directly, or `goto Abort` after
 * calling it from a VM op.
 */
PH7_PRIVATE sxi32 PH7_VmMemoryError(ph7_vm *pVm)
{
	PH7_VmThrowError(&(*pVm),0,PH7_CTX_ERR,"PH7 is running out of memory");
	/* Non-catchable, terminate with a PHP-like fatal exit status */
	PH7_VmFatalHalt(pVm);
	return PH7_ABORT;
}
/*
 * Context wrapper around PH7_VmMemoryError() for foreign/builtin functions.
 */
PH7_PRIVATE sxi32 PH7_ContextMemoryError(ph7_context *pCtx)
{
	return PH7_VmMemoryError(pCtx->pVm);
}
/*
 * php 8.1: an implicit float->int conversion deprecates when it loses
 * precision. Used by the integer-only OPERATORS (%, |, &, ^, <<, >>, ~),
 * which truncate their operands. An integral float like 2.0 is silent.
 * (Builtin int PARAMETERS need the same treatment — they coerce through each
 * function's own ph7_value_to_int call, so they ride the recorded ZPP sweep.)
 */
/*
 * TRUE when reading pVal as an `int` would lose what it holds -- the event php
 * 8.1 only DEPRECATES (`Implicit conversion from float 1.9 / float-string "1.9"
 * to int loses precision`) and the scope policy refuses outright.
 *
 * Two kinds of value can lose something, and php treats them as one: a FLOAT,
 * and a numeric STRING whose bytes spell a double. Which strings those are is
 * not just the ones carrying a '.' or an exponent — an integer-shaped run too
 * long for an int64 is a double in php too ("99999999999999999999"), and it
 * loses digits exactly the same way. So the question is asked of the NUMBER the
 * value converts to, whatever spelling it arrived in.
 *
 * A value is lossy when that number is not an exact int64: outside the range at
 * all (NaN and the infinities included), or carrying a fraction. An integral
 * float in range (`4.0 % 3`, `$o->i = 5.0`) loses nothing and is not lossy.
 */
PH7_PRIVATE int VmValueIsLossyToInt(ph7_value *pVal)
{
	ph7_real r;
	if( pVal == 0 ){
		return FALSE;
	}
	if( pVal->iFlags & MEMOBJ_REAL ){
		r = pVal->rVal;
	}else if( (pVal->iFlags & MEMOBJ_STRING) && pVal->pVm ){
		/* Asked of a COPY: the operand is still needed intact when the answer is
		 * no, and a numeric conversion would replace it. */
		ph7_value sProbe;
		SyString sStr;
		int bReal;
		const char *z = (const char *)SyBlobData(&pVal->sBlob);
		sxu32 n = SyBlobLength(&pVal->sBlob), i;
		/* A string with no '.', no exponent and fewer bytes than the shortest
		 * out-of-range integer cannot spell a double, so the ordinary `$s % 2`
		 * answers without building anything. Conservative on purpose: it may
		 * still probe a string that turns out to be an int, never the reverse. */
		if( n < 19 ){
			for( i = 0 ; i < n ; ++i ){
				if( z[i] == '.' || z[i] == 'e' || z[i] == 'E' ){
					break;
				}
			}
			if( i >= n ){
				return FALSE;
			}
		}
		SyStringInitFromBuf(&sStr,SyBlobData(&pVal->sBlob),SyBlobLength(&pVal->sBlob));
		PH7_MemObjInitFromString(pVal->pVm,&sProbe,&sStr);
		PH7_MemObjToNumeric(&sProbe);
		bReal = (sProbe.iFlags & MEMOBJ_REAL) != 0;
		r = sProbe.rVal;
		PH7_MemObjRelease(&sProbe);
		if( !bReal ){
			return FALSE;
		}
	}else{
		return FALSE;
	}
	/* The bounds are tested in DOUBLE space, BEFORE the cast: (sxi64)r is
	 * undefined outside them, and a test of an undefined cast's result is one an
	 * optimiser is entitled to delete -- which is exactly how the printf family's
	 * PHP_INT_MIN guard disappeared. NaN fails both comparisons and either
	 * infinity fails one, so all three are lossy without a libm predicate. */
	/* The cast is a no-op wherever ph7_real is the double this screen is written
	 * for. Under PH7_OMIT_FLOATING_POINT ph7_real is sxi64, and handing an
	 * integer to a double parameter is a narrowing MSVC reports as C4244 --
	 * which /WX makes a build error, so the tiny build is where it bites. */
	if( !PH7_RealFitsInt64((double)r) ){
		/* ...except that php reads a STRING through zend_dval_to_lval_cap: out of
		 * range it becomes PHP_INT_MAX or PHP_INT_MIN, and it only loses
		 * something when that int, read back as a double, is not the number.
		 * PHP_INT_MAX reads back as exactly 2^63, so "9223372036854775808" (and
		 * every string that rounds to it) is accepted as PHP_INT_MAX in silence,
		 * where the FLOAT 2^63 is lossy. */
		if( (pVal->iFlags & MEMOBJ_REAL) == 0 && (double)r == 9223372036854775808.0 ){
			return FALSE;
		}
		return TRUE;
	}
	return r != (ph7_real)(sxi64)r;
}
/* php only DEPRECATES a lossy float(-string) -> int operand (`5 % 2.7`,
 * `3 | 1.5`, `"1.9" % 2`); PHL targets php's non-deprecated surface and rejects
 * it with a TypeError. An INTEGRAL float (`4.0 % 3`) loses nothing and is
 * accepted. Returns SXRET_OK to continue, or the throw status for the caller to
 * route via PH7_DISPATCH_ENFORCE_RC. */
PH7_PRIVATE sxi32 VmRejectFloatOperand(ph7_vm *pVm,ph7_value *pVal)
{
#ifndef PH7_OMIT_FLOATING_POINT
	if( pVal && (pVal->iFlags & MEMOBJ_REAL) ){
		/* php 8.5 (zend_dval_to_lval_safe) deprecates only a float that FITS the
		 * int range and is not integral -- NaN passes its range macro, so NaN
		 * too. A float OUTSIDE the range is the cast WARNING and the wrapped
		 * value php's cast gives (INF is 0): `7 % 1e20` is 7, with "The float
		 * 1.0E+20 is not representable as an int". NaN warns first, then
		 * meets the deprecation the scope policy refuses. */
		double r = (double)pVal->rVal;
		int bWarned = ( pVal == pVm->pCastWarned );
		pVm->pCastWarned = 0;
		if( r != r ){
			if( !bWarned ){ PH7_MemObjWarnIntCast(pVal); }
		}else if( !PH7_RealFitsInt64(r) ){
			if( !bWarned ){ PH7_MemObjWarnIntCast(pVal); }
			return SXRET_OK;
		}
	}
	pVm->pCastWarned = 0;
#endif
	if( !VmValueIsLossyToInt(pVal) ){
		return SXRET_OK;
	}
	return VmThrowFixedError(pVm,"TypeError",
		(pVal->iFlags & MEMOBJ_REAL)
			? "Implicit conversion from float to int loses precision"
			: "Implicit conversion from float-string to int loses precision");
}
/*
 * Single source of truth for the PHP call-depth cap policy.
 * Only OP_CALL tests this — a PHP->PHP call is the sole thing that grows
 * nRecursionDepth. Native re-entries (eval/include, coroutine start/resume,
 * C->PHP callbacks) are bounded separately by nMaxNativeDepth in the
 * VmByteCodeExec wrapper, since PHP recursion no longer grows the C stack.
 */
PH7_PRIVATE int VmRecursionExceeded(ph7_vm *pVm)
{
	/* nMaxDepth == 0 means unbounded (the host default): PHP call depth is
	 * heap-bound, so only an embedder-configured cap can trip. */
	return pVm->nMaxDepth > 0 && pVm->nRecursionDepth > pVm->nMaxDepth;
}
/*
 * Single source of truth for the NATIVE VmByteCodeExec nesting cap (the C-stack
 * guard) — the twin of VmRecursionExceeded for the other axis. Tested by the
 * VmByteCodeExec wrapper and, before mutating VM state, by the coroutine
 * start/resume entries (which splice frames in before that wrapper runs). Always
 * bounded (unlike the PHP cap there is no unbounded mode — the whole point is to
 * keep native re-entries off a finite C stack).
 */
PH7_PRIVATE int VmNativeNestingExceeded(ph7_vm *pVm)
{
	if( pVm->nVmExecDepth >= pVm->nMaxNativeDepth ){
		return 1;
	}
	/* ...and the stack itself: a C->PHP->C loop whose native half is deep (a
	 * jsonSerialize() answering a fresh object re-enters the encoder at every
	 * hop) runs the stack out long before the entry count does. */
	return PH7_VmCStackExhausted(pVm,0);
}
/*
 * Is the native stack nearly gone? Asked by the C routines that recurse on a
 * value's own depth (a recursive count(), array_walk_recursive()) and by the
 * nesting guard above. The bounds are the ones the first compile found
 * (PH7_GenStackExhausted); a coroutine's own stack lies outside them and is not
 * judged. nSlack moves the floor up: a walker that answers with php's catchable
 * Error asks before the VM-entry guard's fatal would.
 */
PH7_PRIVATE int PH7_VmCStackExhausted(ph7_vm *pVm,sxu32 nSlack)
{
#if defined(__GNUC__)
	/* the real frame: a sanitizer may keep locals on a heap "fake stack" */
	const char *zHere = (const char *)__builtin_frame_address(0);
#else
	const char *zHere = (const char *)&pVm;
#endif
	return pVm->sCodeGen.zStackLow != 0
		&& zHere >= pVm->sCodeGen.zStackLow && zHere < pVm->sCodeGen.zStackFloor + nSlack;
}
/* php's catchable answer when a recursion runs its stack out
 * (zend_call_stack_size_error), with the size its CLI reports. */
PH7_PRIVATE sxi32 PH7_VmThrowStackSizeError(ph7_vm *pVm)
{
	SyBlob sMsg;
	SyBlobInit(&sMsg,&pVm->sAllocator);
	SyBlobFormat(&sMsg,"Maximum call stack size of %u bytes (zend.max_allowed_stack_size - "
		"zend.reserved_stack_size) reached. Infinite recursion?",
		(sxu32)(pVm->sCodeGen.zStackHigh - pVm->sCodeGen.zStackLow) - (48u << 10));
	return VmThrowBuiltinError(pVm,"Error",sizeof("Error")-1,&sMsg);
}
/*
 * The halt every fatal error -- php's bailing E_ERROR, E_CORE_ERROR, E_COMPILE_ERROR
 * -- ends the script with: exit status 255, and no object alive at this moment runs
 * its destructor again (php_error_cb's zend_objects_store_mark_destructed). An
 * uncaught throwable is NOT one: php reports it without bailing, and the
 * destructors still run. Always answers PH7_ABORT.
 */
PH7_PRIVATE sxi32 PH7_VmFatalHalt(ph7_vm *pVm)
{
	pVm->iExitStatus = 255;
	pVm->bHaltRequested = 1;
	pVm->bFatalBailout = 1;
	return PH7_ABORT;
}
/*
 * Raise the recursion-limit fatal and request a clean VM halt. Mirrors
 * PH7_VmMemoryError and PHP 8.3's non-catchable "Maximum call stack size
 * reached": a catchable Error can't be used here because PH7 runs the catch
 * body (and renders an uncaught exception) inline at the throw-site depth —
 * which is already over the cap, so getMessage()/__toString()/the catch body
 * would re-trip the limit and recurse forever. A clean fatal removes the old
 * silent "return NULL and continue" hazard while keeping the promise that deep
 * recursion never panics: it unwinds via the abort path and still runs
 * register_shutdown_function() callbacks. Raised by OP_CALL only (the sole
 * site testing the PHP call-depth cap); native nesting has its own fatal
 * (VmNativeNestingFatal).
 *
 * Halt is requested BEFORE emitting the diagnostic, and a re-entry guard makes
 * this idempotent, so an error handler that itself recurses past the cap can't
 * re-enter and loop.
 */
PH7_PRIVATE sxi32 VmRecursionFatal(ph7_vm *pVm)
{
	if( pVm->bHaltRequested ){
		return PH7_ABORT;
	}
	pVm->iExitStatus = 255;
	pVm->bHaltRequested = 1;
	VmErrorFormat(&(*pVm),PH7_CTX_ERR,"Maximum recursion depth of %d reached",pVm->nMaxDepth);
	return PH7_ABORT;
}
/*
 * Sibling of VmRecursionFatal for the NATIVE nesting bound (see the
 * VmByteCodeExec wrapper): same clean-halt semantics, its own message so the
 * two limits are distinguishable. Non-catchable for the same at-depth reason.
 */
PH7_PRIVATE sxi32 VmNativeNestingFatal(ph7_vm *pVm)
{
	if( pVm->bHaltRequested ){
		return PH7_ABORT;
	}
	pVm->iExitStatus = 255;
	pVm->bHaltRequested = 1;
	VmErrorFormat(&(*pVm),PH7_CTX_ERR,"Maximum native nesting depth reached");
	return PH7_ABORT;
}
/*
 * ext/pcntl's `Error installing signal handler for %d`, and it is the same
 * clean-halt fatal as the two above rather than a catchable Error -- because
 * php's is not catchable either: a disposition sigaction() refuses (SIGKILL,
 * SIGSTOP) is an E_ERROR under php, not the ValueError every other pcntl_signal()
 * refusal is. Raised only from PH7_builtin_pcntl_signal.
 */
PH7_PRIVATE sxi32 PH7_VmSignalInstallFatal(ph7_vm *pVm,int signo)
{
	if( pVm->bHaltRequested ){
		return PH7_ABORT;
	}
	PH7_VmFatalHalt(pVm);
	VmErrorFormat(&(*pVm),PH7_CTX_ERR,"Error installing signal handler for %d",signo);
	return PH7_ABORT;
}
/*
 * Format and throw a run-time error and invoke the supplied VM output consumer callback.
 * Refer to the implementation of [ph7_context_throw_error_format()] for additional
 * information.
 */
/*
 * Did memory_limit just stop this script, and if so what does php call it?
 *
 * The allocation that crossed the ceiling returned NULL into whichever site asked
 * for it, and that site then complains in its OWN words -- "PH7 is running out of
 * memory while loading variable", and a dozen others, each naming the operation
 * that happened to be unlucky. php has ONE sentence for this, and it is the one
 * every framework's OOM triage greps for, so the first diagnostic raised after the
 * ceiling is hit becomes that sentence whatever the site meant to say.
 *
 * Both raise funnels consult this (the va_list one and the plain-message one): which
 * of them a given allocation failure happens to reach is an accident of the site, and
 * the user-visible answer must not be.
 *
 * Answers 0 and writes nothing when no ceiling was hit. Clears the flag, so a script
 * that somehow survives its own allocation failure is not told twice -- and so the
 * PH7_VmThrowError this returns into does not see it again and recurse.
 */
static int VmMemLimitMessage(ph7_vm *pVm,char *zBuf,sxu32 nBuf)
{
	if( pVm->sAllocator.nMemTried == 0 ){
		return 0;
	}
	SyBufferFormat(zBuf,nBuf,
		"Allowed memory size of %u bytes exhausted (tried to allocate %u bytes)",
		pVm->sAllocator.nMemLimitHit,pVm->sAllocator.nMemTried);
	pVm->sAllocator.nMemTried = 0;
	return 1;
}
static sxi32 VmThrowErrorAp(
	ph7_vm *pVm,         /* Target VM */
	SyString *pFuncName, /* Function name. NULL otherwise */
	sxi32 iErr,          /* Severity level: [i.e: Error,Warning or Notice] */
	const char *zFormat, /* Format message */
	va_list ap           /* Variable list of arguments */
	)
{
	SyBlob sMsg;
	SyString *pFile;
	sxu32 nLine;
	sxi32 rc = SXRET_OK;
	char zMemMsg[128];
	if( pVm->nSpeculative > 0 ){
		/* See PH7_VmThrowError: nothing a speculative evaluation raises is observable. */
		pVm->nSpecDiag++;
		return SXRET_OK;
	}
	if( pVm->pConstCycleAttr && pVm->nConstEvalDepth > 0 && iErr != PH7_CTX_ERR ){
		return SXRET_OK;   /* (see PH7_VmThrowError) */
	}
	if( VmMemLimitMessage(&(*pVm),zMemMsg,sizeof(zMemMsg)) ){
		PH7_VmFatalError(&(*pVm),"%s",zMemMsg);
		return PH7_VmFatalHalt(&(*pVm));
	}
	/* Peek the processed file if available */
	pFile = (SyString *)SySetPeek(&pVm->aFiles);
	nLine = VmDiagnosticWhere(&(*pVm),&pFile);
	/* Format the raw message behind php's `func(): ` qualifier */
	SyBlobInit(&sMsg, &pVm->sAllocator);
	VmDiagnosticQualify(&sMsg,pFuncName);
	SyBlobFormatAp(&sMsg,zFormat,ap);
	if( pVm->bReqStartup ){
		SyBlob sStart;
		sxu32 nMsg = SyBlobLength(&sMsg);
		const char *zRe;
		SyBlobInit(&sStart,&pVm->sAllocator);
		zRe = VmDiagnosticReqStartup(pVm,(const char *)SyBlobData(&sMsg),&nMsg,&sStart);
		if( zRe == (const char *)SyBlobData(&sStart) ){
			SyBlobReset(&sMsg);
			SyBlobAppend(&sMsg,zRe,nMsg);
		}
		SyBlobRelease(&sStart);
	}
	{
		SyBlob sHtml;
		SyBlobInit(&sHtml,&pVm->sAllocator);
		if( VmHtmlInternalMessage(pVm,iErr,(const char *)SyBlobData(&sMsg),SyBlobLength(&sMsg),&sHtml) ){
			SyBlobReset(&sMsg);
			SyBlobAppend(&sMsg,SyBlobData(&sHtml),SyBlobLength(&sHtml));
		}
		SyBlobRelease(&sHtml);
	}
	if( VmEhThrowCapture(pVm,iErr,(const char *)SyBlobData(&sMsg),SyBlobLength(&sMsg)) ){
		SyBlobRelease(&sMsg);
		return SXRET_OK;
	}
	/* Check if a user error handler is installed. php calls it for EVERY diagnostic,
	 * whatever error_reporting() says -- the mask only gates the built-in printer,
	 * and a handler is expected to consult error_reporting() itself. Testing the
	 * mask up here instead skipped the handler entirely for a masked severity. */
	if( pVm->pEhThrow != 0 /* php's EH_THROW reaches no handler, whatever the level */
	 || VmInvokeErrorHandler(pVm, iErr, (const char *)SyBlobData(&sMsg), (sxi32)SyBlobLength(&sMsg), pFile, (sxi32)nLine) ){
		/* No handler or handler returned TRUE, normal processing — unless the
		 * expression is under '@', which suppresses the printed diagnostic. */
		if( !VmRecordLastError(&(*pVm),iErr,(const char *)SyBlobData(&sMsg),SyBlobLength(&sMsg),pFile,nLine)
		 || !VmErrReportWants(pVm,iErr) || pVm->nErrSuppress > 0 ){
			SyBlobRelease(&sMsg);
			return SXRET_OK;
		}
		rc = VmEmitDiagnostic(pVm,iErr,(const char *)SyBlobData(&sMsg),
			SyBlobLength(&sMsg),pFile,nLine);
	}
	SyBlobRelease(&sMsg);
	return rc;
}
/*
 * Return the class currently active on the self-stack (the innermost `self`
 * scope), or NULL when executing outside any class context.
 */
PH7_PRIVATE ph7_class * VmCurrentSelf(ph7_vm *pVm)
{
	if( SySetUsed(&pVm->aSelf) > 0 ){
		ph7_class **apSelf = (ph7_class **)SySetBasePtr(&pVm->aSelf);
		return apSelf[SySetUsed(&pVm->aSelf)-1];
	}
	return 0;
}
/*
 * May the engine run an exception class's __construct for a throw it is raising
 * itself? Yes, until the nesting gets absurd. The constructor CALL can throw in
 * turn (a message-formatting error, or — the case that forced this — a
 * constructor whose own class is not method-mounted yet, which OP_CALL reports
 * as an undefined function and therefore as another engine throw). Each such
 * throw would construct another exception and recurse until the native-nesting
 * cap halted the VM with no diagnostic. A small cap keeps legitimate nesting
 * (an engine throw from inside a user exception's constructor) working and
 * stops the self-feeding case at four levels: the innermost exception is simply
 * left with an empty message. On TRUE the caller must decrement nExcCtorDepth
 * after the call.
 */
#define VM_EXC_CTOR_MAX_DEPTH 4
static int VmExcCtorEnter(ph7_vm *pVm)
{
	if( pVm->nExcCtorDepth >= VM_EXC_CTOR_MAX_DEPTH ){
		return 0;
	}
	pVm->nExcCtorDepth++;
	return 1;
}
/*
 * Instantiate a built-in error class (e.g. "Error"/"TypeError"), construct it
 * with the message held in *pMsg, and throw it from the current frame. Consumes
 * and releases *pMsg. Returns PH7_EXCEPTION on success, or PH7_ABORT when the
 * class is unavailable or the engine is aborting. Shared scaffolding for the
 * typed-property / uninitialized-property / readonly error throwers.
 */
PH7_PRIVATE sxi32 VmThrowBuiltinErrorCode(ph7_vm *pVm,const char *zClass,sxu32 nClass,
	SyBlob *pMsg,sxi32 iCode)
{
	ph7_class *pErrClass;
	ph7_class_instance *pThis;
	ph7_class_method *pCons;
	VmFrame *pFrame;
	sxi32 rc;
	pErrClass = PH7_VmExtractClass(&(*pVm),zClass,nClass,TRUE,0);
	if( pErrClass == 0 ){
		SyBlobRelease(pMsg);
		return PH7_ABORT;
	}
	pThis = PH7_NewClassInstance(&(*pVm),pErrClass);
	if( pThis == 0 ){
		SyBlobRelease(pMsg);
		return PH7_ABORT;
	}
	pCons = PH7_ClassExtractMethod(pErrClass,"__construct",sizeof("__construct")-1);
	if( pCons && VmExcCtorEnter(&(*pVm)) ){
		ph7_value sArg,sCode;
		ph7_value *apArg[2];
		SyString sMsgStr;
		int nArg = 1;
		SyStringInitFromBuf(&sMsgStr,(const char *)SyBlobData(pMsg),SyBlobLength(pMsg));
		PH7_MemObjInitFromString(&(*pVm),&sArg,&sMsgStr);
		apArg[0] = &sArg;
		if( iCode != 0 ){
			/* php's $code, second constructor argument -- the DOMException codes a
			 * program compares against (DOM_NOT_FOUND_ERR & co) travel this way. */
			PH7_MemObjInitFromInt(&(*pVm),&sCode,(sxi64)iCode);
			apArg[1] = &sCode;
			nArg = 2;
		}
		PH7_VmCallClassMethod(&(*pVm),pThis,pCons,0,nArg,apArg);
		if( iCode != 0 ){
			PH7_MemObjRelease(&sCode);
		}
		PH7_MemObjRelease(&sArg);
		pVm->nExcCtorDepth--;
	}
	SyBlobRelease(pMsg);
	pFrame = pVm->pFrame;
	if( pFrame ){
		pFrame = VmSkipExceptionFrames(pFrame);
		pFrame->iFlags |= VM_FRAME_THROW;
	}
	rc = VmThrowException(&(*pVm),pThis);
	PH7_ClassInstanceUnref(pThis);
	if( rc == SXERR_ABORT ){
		return PH7_ABORT;
	}
	return PH7_EXCEPTION;
}
/* The same with php's default $code of 0, which is what all but the DOM refusals
 * carry. */
PH7_PRIVATE sxi32 VmThrowBuiltinError(ph7_vm *pVm,const char *zClass,sxu32 nClass,SyBlob *pMsg)
{
	return VmThrowBuiltinErrorCode(pVm,zClass,nClass,pMsg,0);
}
/*
 * Throw a built-in error class (e.g. "Error") carrying a FIXED message string.
 * Thin wrapper over VmThrowBuiltinError for the several dispatch-loop sites that
 * raise a constant-message catchable Error; returns PH7_EXCEPTION (or PH7_ABORT
 * when the class is unavailable / the engine is aborting) so the caller routes the
 * result through its normal goto Exception / goto Abort.
 */
PH7_PRIVATE sxi32 VmThrowFixedError(ph7_vm *pVm, const char *zClass, const char *zMsg)
{
	return VmThrowFixedErrorCode(pVm,zClass,0,zMsg);
}
/* The same, carrying php's $code: what a native class's property handler refused
 * with (PH7_NativePropCtx::iThrowCode) is raised through here. */
PH7_PRIVATE sxi32 VmThrowFixedErrorCode(ph7_vm *pVm,const char *zClass,sxi32 iCode,
	const char *zMsg)
{
	SyBlob sMsg;
	SyBlobInit(&sMsg, &pVm->sAllocator);
	SyBlobAppend(&sMsg, zMsg, SyStrlen(zMsg));
	return VmThrowBuiltinErrorCode(pVm, zClass, SyStrlen(zClass), &sMsg, iCode);
}
/*
 * Enum case singletons (PHP 8.1).
 *
 * Each `case` of an enum is a class constant (PH7_CLASS_ATTR_ENUMCASE) whose
 * slot holds THE singleton instance of the enum class for that case; strict
 * `===` between two accesses is then the ordinary instance-pointer identity.
 * Materialization is lazy and all-at-once on first access, matching php: the
 * backing-value type check and the duplicate-value check only fire when a
 * case (or cases()/from()/tryFrom()) is first touched.
 */
/* Write [pSrcVal] into the instance property [zProp] of [pObj], clearing the
 * readonly write-once latch so later user writes raise php's "Cannot modify
 * readonly property" through the normal store path. */

/* Return the backing value (the `value` property) of an already-materialized
 * enum case, or 0 when unavailable (pure enum / not yet materialized). */
PH7_PRIVATE ph7_value * VmEnumCaseBackingValue(ph7_vm *pVm,ph7_class_attr *pCase)
{
	ph7_value *pSlot = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pCase->nIdx);
	ph7_class_instance *pObj;
	SyHashEntry *pEntry;
	if( pSlot == 0 || (pSlot->iFlags & MEMOBJ_OBJ) == 0 ){
		return 0;
	}
	pObj = (ph7_class_instance *)pSlot->x.pOther;
	pEntry = SyHashGet(&pObj->hAttr,"value",sizeof("value")-1);
	if( pEntry == 0 ){
		return 0;
	}
	return (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,((VmClassAttr *)pEntry->pUserData)->nIdx);
}
/*
 * The actual arguments of a frame OP_CALL is still binding (pVm->pBindFrame): the
 * ones before the argument being checked (nBindAt) were already MOVED into the
 * frame's slots -- a variadic tail into its packed array -- and the rest are
 * still on the operand stack. php sent them all before checking any, so its
 * trace lists every one.
 */
/*
 * The parameters php's own functions declare `#[\SensitiveParameter]`, as a bit
 * per position. Derived from php's reflection -- every internal function's
 * parameter whose getAttributes('SensitiveParameter') is not empty -- and kept to
 * the functions PHL ships; a function added from that list needs its row.
 */
static const struct { const char *zName; sxu32 iMask; } aSensitiveBuiltin[] = {
	{ "crypt", 0x1 },
	{ "hash_equals", 0x3 },
	{ "hash_hkdf", 0x2 },
	{ "hash_hmac", 0x4 },
	{ "hash_hmac_file", 0x4 },
	{ "hash_init", 0x4 },
	{ "hash_pbkdf2", 0x2 },
	{ "openssl_cms_decrypt", 0xc },
	{ "openssl_cms_sign", 0x8 },
	{ "openssl_csr_new", 0x2 },
	{ "openssl_csr_sign", 0x4 },
	{ "openssl_decrypt", 0x4 },
	{ "openssl_dh_compute_key", 0x2 },
	{ "openssl_encrypt", 0x5 },
	{ "openssl_get_privatekey", 0x3 },
	{ "openssl_open", 0xa },
	{ "openssl_pbkdf2", 0x1 },
	{ "openssl_pkcs12_export", 0xc },
	{ "openssl_pkcs12_export_to_file", 0xc },
	{ "openssl_pkcs12_read", 0x4 },
	{ "openssl_pkcs7_decrypt", 0xc },
	{ "openssl_pkcs7_sign", 0x8 },
	{ "openssl_pkey_derive", 0x2 },
	{ "openssl_pkey_export", 0x5 },
	{ "openssl_pkey_export_to_file", 0x5 },
	{ "openssl_pkey_get_private", 0x3 },
	{ "openssl_private_decrypt", 0x6 },
	{ "openssl_private_encrypt", 0x5 },
	{ "openssl_public_decrypt", 0x2 },
	{ "openssl_public_encrypt", 0x1 },
	{ "openssl_seal", 0x1 },
	{ "openssl_sign", 0x4 },
	{ "openssl_spki_new", 0x1 },
	{ "openssl_x509_check_private_key", 0x2 },
	{ "password_hash", 0x1 },
	{ "password_verify", 0x1 },
};
/*
 * Is position iPos of the internal function pName `#[\SensitiveParameter]`? Read
 * by the trace builders and by ReflectionParameter::getAttributes().
 */
PH7_PRIVATE int PH7_BuiltinParamIsSensitive(const SyString *pName,sxu32 iPos)
{
	sxu32 n;
	if( pName == 0 || iPos >= 32 ){
		return 0;
	}
	for( n = 0 ; n < SX_ARRAYSIZE(aSensitiveBuiltin) ; ++n ){
		if( SyStringLength(pName) == SyStrlen(aSensitiveBuiltin[n].zName)
		 && SyStrnicmp(SyStringData(pName),aSensitiveBuiltin[n].zName,SyStringLength(pName)) == 0 ){
			return (aSensitiveBuiltin[n].iMask >> iPos) & 1;
		}
	}
	return 0;
}
/*
 * ...and the native METHODS' parameters php declares so, by declaring class and
 * method (ext/uri's credentials, PDO's and ZipArchive's passwords). A method
 * reached through a subclass asks its parents in turn: the attribute is the
 * declaration's.
 */
static const struct { const char *zClass; const char *zMethod; sxu32 iMask; } aSensitiveMethod[] = {
	{ "Uri\\Rfc3986\\Uri", "withUserInfo", 0x1 },
	{ "Uri\\WhatWg\\Url", "withPassword", 0x1 },
	/* the database password (a Pdo\Sqlite reaches PDO's through pBase) */
	{ "PDO", "__construct", 0x4 },
	{ "PDO", "connect", 0x4 },
	/* an archive's encryption password */
	{ "ZipArchive", "setPassword", 0x1 },
	{ "ZipArchive", "setEncryptionName", 0x4 },
	{ "ZipArchive", "setEncryptionIndex", 0x4 },
};
PH7_PRIVATE int PH7_BuiltinMethodParamIsSensitive(ph7_class *pClass,const SyString *pMethod,sxu32 iPos)
{
	sxu32 n;
	if( pMethod == 0 || iPos >= 32 ){
		return 0;
	}
	for( ; pClass ; pClass = pClass->pBase ){
		for( n = 0 ; n < SX_ARRAYSIZE(aSensitiveMethod) ; ++n ){
			if( SyStringLength(&pClass->sName) == SyStrlen(aSensitiveMethod[n].zClass)
			 && SyStrnicmp(SyStringData(&pClass->sName),aSensitiveMethod[n].zClass,
			     SyStringLength(&pClass->sName)) == 0
			 && SyStringLength(pMethod) == SyStrlen(aSensitiveMethod[n].zMethod)
			 && SyStrnicmp(SyStringData(pMethod),aSensitiveMethod[n].zMethod,
			     SyStringLength(pMethod)) == 0 ){
				return (aSensitiveMethod[n].iMask >> iPos) & 1;
			}
		}
	}
	return 0;
}
/*
 * Box one trace argument in a SensitiveParameterValue, in place. pBox caches the
 * class across a frame's arguments. Answers 0 when it cannot.
 */
static int VmSensitiveBox(ph7_vm *pVm,ph7_value *pVal,ph7_class **ppBox)
{
	ph7_class_instance *pThis;
	if( *ppBox == 0 ){
		*ppBox = PH7_VmExtractClass(pVm,"SensitiveParameterValue",
			sizeof("SensitiveParameterValue")-1,FALSE,0);
		if( *ppBox == 0 ){
			return 0;
		}
	}
	pThis = PH7_NewClassInstance(pVm,*ppBox);
	if( pThis == 0 ){
		return 0;
	}
	PH7_NativeSetProp(pVm,pThis,"value",sizeof("value")-1,pVal);
	PH7_MemObjRelease(pVal);
	pVal->x.pOther = pThis;
	MemObjSetType(pVal,MEMOBJ_OBJ);
	return 1;
}
/*
 * Does a parameter carry php's `#[\SensitiveParameter]`? (Its record holds the
 * name as resolved at compile time; an embedded-PHP builtin has none, and php's
 * own declaration answers for it.)
 */
static int VmParamIsSensitive(ph7_vm_func_arg *pFormal);
static int VmParamIsSensitiveAt(ph7_vm_func *pFunc,sxu32 iFormal)
{
	ph7_vm_func_arg *pFormal = (ph7_vm_func_arg *)SySetAt(&pFunc->aArgs,iFormal);
	if( (pFunc->iFlags & VM_FUNC_INTERNAL) && (pFunc->iFlags & VM_FUNC_CLASS_METHOD) == 0
	 && PH7_BuiltinParamIsSensitive(&pFunc->sName,iFormal) ){
		return 1;
	}
	return pFormal ? VmParamIsSensitive(pFormal) : 0;
}
static int VmParamIsSensitive(ph7_vm_func_arg *pFormal)
{
	ph7_attribute *aAttr = (ph7_attribute *)SySetBasePtr(&pFormal->aAttrs);
	sxu32 n;
	for( n = 0 ; n < SySetUsed(&pFormal->aAttrs) ; ++n ){
		const char *zName = SyStringData(&aAttr[n].sName);
		sxu32 nName = SyStringLength(&aAttr[n].sName);
		if( nName > 0 && zName[0] == '\\' ){
			zName++;
			nName--;
		}
		if( nName == sizeof("SensitiveParameter")-1
		 && SyStrnicmp(zName,"SensitiveParameter",nName) == 0 ){
			return 1;
		}
	}
	return 0;
}
/*
 * php's backtrace never shows an argument bound to a `#[\SensitiveParameter]`
 * parameter: each is boxed in a SensitiveParameterValue as the trace is taken --
 * every one a variadic so marked collected, its named extras included. Exception
 * traces and debug_backtrace() alike.
 */
static void VmRedactSensitiveArgs(ph7_vm *pVm,ph7_vm_func *pFunc,ph7_value *pArgs)
{
	ph7_vm_func_arg *aFormal;
	ph7_hashmap_node *pNode;
	ph7_class *pBox = 0;
	sxu32 nFormal, i;
	int bAny = 0;
	if( pFunc == 0 || (pArgs->iFlags & MEMOBJ_HASHMAP) == 0 ){
		return;
	}
	aFormal = (ph7_vm_func_arg *)SySetBasePtr(&pFunc->aArgs);
	nFormal = SySetUsed(&pFunc->aArgs);
	for( i = 0 ; i < nFormal && !bAny ; ++i ){
		bAny = VmParamIsSensitiveAt(pFunc,i);
	}
	if( !bAny ){
		return;
	}
	i = 0;
	for( pNode = PH7_HashmapFirst(((ph7_hashmap *)pArgs->x.pOther)) ; pNode ; pNode = pNode->pPrev, ++i ){
		sxu32 iFormal = i;
		ph7_value *pVal;
		if( iFormal >= nFormal || pNode->iType == HASHMAP_BLOB_NODE ){
			/* (past the formals, or named: the variadic's, if there is one) */
			if( nFormal == 0 || (aFormal[nFormal-1].iFlags & VM_FUNC_ARG_VARIADIC) == 0 ){
				continue;
			}
			iFormal = nFormal - 1;
		}
		if( !VmParamIsSensitiveAt(pFunc,iFormal) ){
			continue;
		}
		pVal = HashmapExtractNodeValue(pNode);
		if( pVal && !VmSensitiveBox(pVm,pVal,&pBox) ){
			return;
		}
	}
}
static int VmBindingFrameArgs(ph7_vm *pVm,VmFrame *pFrame,ph7_value *pOut)
{
	ph7_vm_func *pFunc = (ph7_vm_func *)pFrame->pUserData;
	VmSlot *aSlot = (VmSlot *)SySetBasePtr(&pFrame->sArg);
	sxu32 nSlot = SySetUsed(&pFrame->sArg);
	ph7_hashmap_node *pNode = 0;
	sxu32 nFixed, i;
	if( pFunc == 0 ){
		return 0;
	}
	nFixed = SySetUsed(&pFunc->aArgs);
	if( nFixed > 0
	 && (((ph7_vm_func_arg *)SySetBasePtr(&pFunc->aArgs))[nFixed-1].iFlags & VM_FUNC_ARG_VARIADIC) ){
		/* (a variadic tail is collected into a local the slots do not hold yet) */
		nFixed--;
		if( pVm->pBindVariadic ){
			pNode = PH7_HashmapFirst(pVm->pBindVariadic);
		}
	}
	if( pVm->aBindName && pVm->apBindArgv ){
		for( i = 0 ; i < pVm->nBindArgs ; i++ ){
			if( pVm->apBindArgv[i] == 0 ){
				continue;
			}
			if( pVm->aBindName[i].nByte > 0 ){
				ph7_value sKey;
				PH7_MemObjInitFromString(pVm,&sKey,&pVm->aBindName[i]);
				ph7_array_add_elem(pOut,&sKey,pVm->apBindArgv[i]);
				PH7_MemObjRelease(&sKey);
			}else{
				ph7_array_add_elem(pOut,0,pVm->apBindArgv[i]);
			}
		}
		return 1;
	}
	for( i = 0 ; i < pVm->nBindArgs ; i++ ){
		ph7_value *pVal = pVm->apBindArgv ? pVm->apBindArgv[i] : &pVm->pBindArgs[i];
		if( i < pVm->nBindAt && i < nFixed && i < nSlot ){
			ph7_value *pSlot = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,aSlot[i].nIdx);
			if( pSlot ){
				pVal = pSlot;
			}
		}else if( i < pVm->nBindAt && i >= nFixed && pNode ){
			ph7_value *pElem = HashmapExtractNodeValue(pNode);
			if( pElem ){
				pVal = pElem;
			}
			pNode = pNode->pPrev;   /* (insertion order) */
		}
		if( pVal == 0 ){
			continue;
		}
		ph7_array_add_elem(pOut,0,pVal);
	}
	return 1;
}
/*
 * Raise the pending self-referencing-constant Error recorded by an inner
 * initializer evaluation (pConstCycleAttr). Called only at nConstEvalDepth 0 —
 * a throw inside an initializer mini-exec cannot be routed to a user catch
 * (pre-existing engine restriction), so the outermost, opcode-level evaluation
 * raises it. Returns the throw status to park/route.
 */
PH7_PRIVATE sxi32 VmConstCycleThrow(ph7_vm *pVm)
{
	SyBlob sMsg;
	ph7_class_attr *pAttr = pVm->pConstCycleAttr;
	ph7_class *pOwner = pVm->pConstCycleClass;
	pVm->pConstCycleAttr = 0;
	pVm->pConstCycleClass = 0;
	SyBlobInit(&sMsg,&pVm->sAllocator);
	if( pVm->nConstCycleCls > 0 ){
		/* php names the reference that closed the cycle as it is written */
		SyBlobFormat(&sMsg,"Cannot declare self-referencing constant %.*s::%z",
			(int)pVm->nConstCycleCls,pVm->zConstCycleCls,&pAttr->sName);
	}else{
		SyBlobFormat(&sMsg,"Cannot declare self-referencing constant %z::%z",
			pOwner ? &pOwner->sDisp : &pAttr->sName,&pAttr->sName);
	}
	pVm->nConstCycleCls = 0;
	{
		/* php throws where the cycle closes, inside the evaluation the access
		 * started: the Error carries the line of the reference that met it, and
		 * the trace the `[constant expression]()` frame of that evaluation, at the
		 * access (VmConstExprSitePush, which an outermost single reference skips) */
		VmFrame *pInner = pVm->pFrame ? VmSkipExceptionFrames(pVm->pFrame) : 0;
		int bSite = 0;
		sxi32 rc;
		if( pInner && pVm->nConstExprSite < SX_ARRAYSIZE(pVm->aConstExprSite)
		 && (pVm->nConstExprSite == 0
		  || pVm->aConstExprSite[pVm->nConstExprSite - 1].pFrame != (void *)pInner)
		 && !(pInner->pUserData && ((ph7_vm_func *)pInner->pUserData)->sFile.nByte == 0) ){
			pVm->aConstExprSite[pVm->nConstExprSite].pFrame = (void *)pInner;
			pVm->aConstExprSite[pVm->nConstExprSite].pFile = PH7_VmExecutingUnitFile(pVm);
			pVm->aConstExprSite[pVm->nConstExprSite].nLine = pVm->nCurLine;
			pVm->aConstExprSite[pVm->nConstExprSite].pNat = (void *)pVm->pNativeCall;
			pVm->aConstExprSite[pVm->nConstExprSite].pInitFile = 0;
			pVm->nConstExprSite++;
			bSite = 1;
		}
		if( pVm->nConstCycleLine && bSite ){
			pVm->nArgSiteLine = pVm->nConstCycleLine;
			pVm->pArgSiteFile = 0;
		}
		pVm->nConstCycleLine = 0;
		rc = VmThrowBuiltinError(pVm,"Error",sizeof("Error")-1,&sMsg);
		pVm->nArgSiteLine = 0;
		if( bSite ){
			pVm->nConstExprSite--;
		}
		return rc;
	}
}
/*
 * Materialize ONE case singleton of an enum class. php 8.1 semantics: cases
 * materialize lazily and individually on first access — the backing-value
 * type check fires per case, and the duplicate-value check compares only
 * against cases that have already materialized (a broken sibling case does
 * not poison a valid one). Returns SXRET_OK, or the PH7_EXCEPTION/PH7_ABORT
 * of a thrown catchable error — TypeError (backing type mismatch) or Error
 * (duplicate value / self-reference) — which the caller routes
 * (VmBoundaryPark at an opcode site, direct return from a builtin thunk).
 */
PH7_PRIVATE sxi32 VmEnumMaterializeCase(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pCase)
{
	ph7_class_instance *pObj;
	ph7_value *pSlot;
	ph7_value sBacking,sPropVal;
	if( pCase->nIdx != SXU32_HIGH ){
		return SXRET_OK;
	}
	if( (pCase->iFlags & PH7_CLASS_ATTR_EVALING)
	 && (pCase != pVm->pConstRootAttr || pVm->bConstRootAgain) ){
		/* `case A = self::A->value` — record the cycle; the outermost
		 * evaluation raises it (see VmConstCycleThrow). A case is a class
		 * constant to php, and the one an access started from is evaluated
		 * once more before the cycle is seen (VmClassConstEvalOnDemand's
		 * root rule): `case A = self::B; case B = self::A;` names self::B. The
		 * reference is named as it is written. */
		if( pVm->pConstCycleAttr == 0 ){
			pVm->nConstCycleCls = 0;
			if( pVm->zConstRefCls && pVm->nConstRefCls > 0 && pVm->nConstRefCls < sizeof(pVm->zConstCycleCls) ){
				SyMemcpy(pVm->zConstRefCls,pVm->zConstCycleCls,pVm->nConstRefCls);
				pVm->nConstCycleCls = pVm->nConstRefCls;
			}
			pVm->pConstCycleAttr = pCase;
			pVm->pConstCycleClass = pClass;
			pVm->nConstCycleLine = pVm->nCurLine;
		}
		return SXRET_OK;
	}
	PH7_MemObjInit(pVm,&sBacking);
	if( pClass->nEnumBacking != 0 ){
		if( pCase->pNativeValue ){
			/* A NATIVE enum states its backing value as a literal: there is no
			 * compiler to have emitted the byte-code branch below, and a literal
			 * is what that byte-code would have produced anyway. */
			PH7_NativeLiteralValue(&(*pVm),pCase->pNativeValue,&sBacking);
		}else if( SySetUsed(&pCase->aByteCode) > 0 ){
			/* pConstEvalClass: `case A = self::OFF + 1` resolves self::, and the
			 * frame marker keeps it reachable when the first access happens
			 * inside another class's method (VmLocalExec pushes no frame, so
			 * that method's frame is still the current one). */
			ph7_class *pSaveCtx = pVm->pConstEvalClass;
			void *pSaveFrame = pVm->pConstEvalFrame;
			ph7_class_attr *pSaveCycle = pVm->pConstCycleAttr;
			ph7_class_attr *pSaveRoot = pVm->pConstRootAttr;
			sxi8 bSaveRootAgain = pVm->bConstRootAgain;
			int bWasEvaling = (pCase->iFlags & PH7_CLASS_ATTR_EVALING) != 0;
			sxi32 rcExec;
			int bCxSite;
			if( bWasEvaling ){
				pVm->bConstRootAgain = 1;    /* the root's one unvisited re-entry */
			}else if( pVm->nConstEvalDepth == 0 ){
				pVm->pConstRootAttr = pCase;
				pVm->bConstRootAgain = pVm->bConstFetchVisits;
			}
			pVm->pConstEvalClass = pClass;
			pVm->pConstEvalFrame = (void *)VmSkipExceptionFrames(pVm->pFrame);
			pCase->iFlags |= PH7_CLASS_ATTR_EVALING;
			bCxSite = VmConstExprSitePush(&(*pVm),&pCase->aByteCode,1);
			pVm->nConstEvalDepth++;
			rcExec = VmLocalExec(&(*pVm),&pCase->aByteCode,&sBacking,FALSE);
			pVm->nConstEvalDepth--;
			if( bCxSite ){
				pVm->nConstExprSite--;
			}
			if( !bWasEvaling ){
				pCase->iFlags &= ~PH7_CLASS_ATTR_EVALING;
			}
			pVm->pConstRootAttr = pSaveRoot;
			pVm->bConstRootAgain = bSaveRootAgain;
			pVm->pConstEvalClass = pSaveCtx;
			pVm->pConstEvalFrame = pSaveFrame;
			if( rcExec == PH7_EXCEPTION || rcExec == PH7_ABORT ){
				/* The backing expression raised: abandon materialization and
				 * hand the status to the caller to park/route. */
				PH7_MemObjRelease(&sBacking);
				return rcExec;
			}
			if( pVm->pConstCycleAttr && pVm->nConstEvalDepth == 0 ){
				PH7_MemObjRelease(&sBacking);
				return VmConstCycleThrow(&(*pVm));
			}
			if( pVm->pConstCycleAttr != pSaveCycle ){
				/* (a cycle below: this case is not made, and the outermost
				 * evaluation raises it -- the value it read is no answer) */
				PH7_MemObjRelease(&sBacking);
				return SXRET_OK;
			}
		}
		/* No check here: php makes a case from whatever its initializer
		 * produced (cases() hands out an int enum's 'x' case), and only the
		 * class update (VmEnumMaterialize) refuses a wrong type or a
		 * duplicate value. */
	}
	/* Create the singleton and fill its readonly props */
	pObj = PH7_NewClassInstance(&(*pVm),pClass);
	if( pObj == 0 ){
		PH7_MemObjRelease(&sBacking);
		VmErrorFormat(&(*pVm),PH7_CTX_ERR,
			"Cannot create enum case %z::%z due to a memory failure",
			&pClass->sDisp,&pCase->sName);
		return PH7_ABORT;
	}
	pObj->nEnumOrd = ++pVm->nEnumCaseSeq;
	PH7_MemObjInitFromString(pVm,&sPropVal,&pCase->sName);
	PH7_NativeSetProp(&(*pVm),pObj,"name",sizeof("name")-1,&sPropVal);
	PH7_MemObjRelease(&sPropVal);
	if( pClass->nEnumBacking != 0 ){
		PH7_NativeSetProp(&(*pVm),pObj,"value",sizeof("value")-1,&sBacking);
	}
	PH7_MemObjRelease(&sBacking);
	/* Park the singleton in the case's constant slot. The slot takes over
	 * the instance's initial iRef=1 (synthesized-object invariant). */
	pSlot = PH7_ReserveMemObj(&(*pVm));
	if( pSlot == 0 ){
		PH7_ClassInstanceUnref(pObj);
		VmErrorFormat(&(*pVm),PH7_CTX_ERR,
			"Cannot reserve a memory object for enum case %z::%z",
			&pClass->sDisp,&pCase->sName);
		return PH7_ABORT;
	}
	pSlot->x.pOther = pObj;
	MemObjSetType(pSlot,MEMOBJ_OBJ);
	PH7_VmRefObjInstall(&(*pVm),pSlot->nIdx,0,0,VM_REF_IDX_KEEP);
	pCase->nIdx = pSlot->nIdx;
	return SXRET_OK;
}
/*
 * Make EVERY case singleton of [pClass], in declaration order, unchecked --
 * php's cases(), which evaluates each case constant and nothing more.
 */
PH7_PRIVATE sxi32 VmEnumMaterializeAll(ph7_vm *pVm,ph7_class *pClass)
{
	ph7_class_attr **apCase;
	sxu32 n;
	if( (pClass->iFlags & PH7_CLASS_ENUM) == 0 ){
		return SXRET_OK;
	}
	apCase = (ph7_class_attr **)SySetBasePtr(&pClass->aEnumCases);
	for( n = 0 ; n < SySetUsed(&pClass->aEnumCases) ; n++ ){
		sxi32 rc = VmEnumMaterializeCase(&(*pVm),pClass,apCase[n]);
		if( rc != SXRET_OK ){
			return rc;
		}
	}
	return SXRET_OK;
}
/*
 * php's class update of an enum (zend_update_class_constants, then
 * zend_enum_build_backed_enum_table): make every case, then walk them in
 * declaration order refusing a value of the wrong type and a value an earlier
 * case already holds. Reached by a class-constant fetch and by from()/tryFrom().
 * Only a clean pass latches PH7_CLASS_ENUM_VALID, so a broken enum raises again
 * at every access, as php's does.
 */
PH7_PRIVATE sxi32 VmEnumMaterialize(ph7_vm *pVm,ph7_class *pClass)
{
	ph7_class_attr **apCase;
	sxu32 n,i;
	sxi32 rc;
	if( (pClass->iFlags & (PH7_CLASS_ENUM|PH7_CLASS_ENUM_VALID)) != PH7_CLASS_ENUM ){
		return SXRET_OK;
	}
	rc = VmEnumMaterializeAll(&(*pVm),pClass);
	if( rc != SXRET_OK ){
		return rc;
	}
	apCase = (ph7_class_attr **)SySetBasePtr(&pClass->aEnumCases);
	for( n = 0 ; pClass->nEnumBacking != 0 && n < SySetUsed(&pClass->aEnumCases) ; n++ ){
		ph7_value *pVal = VmEnumCaseBackingValue(&(*pVm),apCase[n]);
		SyBlob sMsg;
		if( pVal == 0 ){
			/* (a cycle below left this case unmade: its owner raises) */
			return SXRET_OK;
		}
		if( (pClass->nEnumBacking == MEMOBJ_INT)
			? (pVal->iFlags & (MEMOBJ_INT|MEMOBJ_REAL)) != MEMOBJ_INT
			: (pVal->iFlags & MEMOBJ_STRING) == 0 ){
			SyBlobInit(&sMsg,&pVm->sAllocator);
			SyBlobFormat(&sMsg,"Enum case type %s does not match enum backing type %s",
				ph7_type_name(pVal),(pClass->nEnumBacking == MEMOBJ_INT) ? "int" : "string");
			return VmThrowBuiltinError(pVm,"TypeError",sizeof("TypeError")-1,&sMsg);
		}
		for( i = 0 ; i < n ; i++ ){
			ph7_value *pPrev = VmEnumCaseBackingValue(&(*pVm),apCase[i]);
			int bDup;
			if( pClass->nEnumBacking == MEMOBJ_INT ){
				bDup = pPrev->x.iVal == pVal->x.iVal;
			}else{
				bDup = SyBlobLength(&pPrev->sBlob) == SyBlobLength(&pVal->sBlob)
					&& SyMemcmp(SyBlobData(&pPrev->sBlob),SyBlobData(&pVal->sBlob),
						SyBlobLength(&pVal->sBlob)) == 0;
			}
			if( bDup ){
				SyBlobInit(&sMsg,&pVm->sAllocator);
				SyBlobFormat(&sMsg,"Duplicate value in enum %z for cases %z and %z",
					&pClass->sDisp,&apCase[i]->sName,&apCase[n]->sName);
				return VmThrowBuiltinError(pVm,"Error",sizeof("Error")-1,&sMsg);
			}
		}
	}
	pClass->iFlags |= PH7_CLASS_ENUM_VALID;
	return SXRET_OK;
}
/*
 * Resolve [pName] (a string ph7_value holding an enum FQN) to its enum class,
 * or 0 when the name does not name an enum.
 */
PH7_PRIVATE ph7_class * VmExtractEnumClass(ph7_vm *pVm,ph7_value *pName)
{
	ph7_class *pClass;
	if( (pName->iFlags & MEMOBJ_STRING) == 0 || SyBlobLength(&pName->sBlob) < 1 ){
		return 0;
	}
	pClass = PH7_VmExtractClass(&(*pVm),(const char *)SyBlobData(&pName->sBlob),
		SyBlobLength(&pName->sBlob),FALSE,0);
	while( pClass && (pClass->iFlags & PH7_CLASS_ENUM) == 0 ){
		pClass = pClass->pNextName;
	}
	return pClass;
}
/*
 * The line a LAZY class initializer about to run should report a throw at: the
 * line of the access that triggered it. Answers 0 — meaning "keep the
 * initializer's own line" — when the access site is INTERNAL code (a prelude
 * chunk, e.g. ReflectionClass::getConstants() calling the materializer): its
 * line numbers belong to an embedded source that PH7_VmStampThrowableSite will
 * not name, so reporting one would pair a foreign line with the user's file.
 */
/*
 * php evaluates a class initializer that is more than one constant reference
 * (zend_ast_evaluate) inside a frame of its own, `[constant expression]()`, at
 * the line of the access that asked for it. Record one for the trace builder;
 * answers whether it did (the caller pops it after the evaluation).
 */
PH7_PRIVATE int VmConstExprSitePush(ph7_vm *pVm,SySet *pByteCode,int bAlways)
{
	VmInstr *aIn = (VmInstr *)SySetBasePtr(pByteCode);
	sxu32 nIn = SySetUsed(pByteCode);
	VmFrame *pInner = pVm->pFrame ? VmSkipExceptionFrames(pVm->pFrame) : 0;
	if( pInner == 0 || pVm->nConstExprSite >= SX_ARRAYSIZE(pVm->aConstExprSite) ){
		return 0;
	}
	if( pVm->nConstExprSite > 0
	 && pVm->aConstExprSite[pVm->nConstExprSite - 1].pFrame == (void *)pInner ){
		return 0;   /* (one evaluation reached for another: still php's one frame) */
	}
	if( pInner->pUserData && ((ph7_vm_func *)pInner->pUserData)->sFile.nByte == 0 ){
		return 0;   /* (asked for by internal code: no userland access site) */
	}
	while( nIn > 0 && aIn[nIn - 1].iOp == PH7_OP_DONE ){
		nIn--;
	}
	if( !bAlways && nIn == 1 && aIn[0].iOp == PH7_OP_LOADC && (aIn[0].iP1 & PH7_LOADC_EXPAND) ){
		return 0;   /* a lone constant reference: php reads it without a frame (an
		             * enum case's value it always evaluates as an expression) */
	}
	pVm->aConstExprSite[pVm->nConstExprSite].pFrame = (void *)pInner;
	pVm->aConstExprSite[pVm->nConstExprSite].pFile = PH7_VmExecutingUnitFile(pVm);
	pVm->aConstExprSite[pVm->nConstExprSite].nLine = pVm->nCurLine;
	pVm->aConstExprSite[pVm->nConstExprSite].pNat = (void *)pVm->pNativeCall;
	pVm->aConstExprSite[pVm->nConstExprSite].pInitFile = pVm->pConstEvalClass
		&& pVm->pConstEvalClass->sFile.nByte > 0 ? &pVm->pConstEvalClass->sFile : 0;
	pVm->nConstExprSite++;
	return 1;
}
static sxu32 VmLazyInitLineHere(ph7_vm *pVm,SySet *pByteCode)
{
	VmFrame *pInner = pVm->pFrame ? VmSkipExceptionFrames(pVm->pFrame) : 0;
	VmInstr *aIn = (VmInstr *)SySetBasePtr(pByteCode);
	sxu32 nIn = SySetUsed(pByteCode);
	if( pInner && pInner->pUserData
	 && ((ph7_vm_func *)pInner->pUserData)->sFile.nByte == 0 ){
		return 0;
	}
	/* ...and only for an initializer that is ONE constant reference (`= UNDEF`):
	 * php evaluates any other expression with its line overridden to the node
	 * that throws (zend_ast_evaluate's lineno_override), which is the line this
	 * initializer's own instructions carry (`= [\n UNDEF ]`, `= self::B`) */
	while( nIn > 0 && aIn[nIn - 1].iOp == PH7_OP_DONE ){
		nIn--;
	}
	if( nIn != 1 || aIn[0].iOp != PH7_OP_LOADC || (aIn[0].iP1 & PH7_LOADC_EXPAND) == 0 ){
		return 0;
	}
	return pVm->nCurLine;
}
/*
 * Hand a reserved memory-object slot back to the free list. Takes the INDEX,
 * not the pointer -- which used to be load-bearing, because a nested evaluation
 * (an initializer, or the constructor of the very TypeError being raised) grew
 * and REALLOC'd the pool and left a pointer taken before it dangling. P1's fixed
 * segments retired that; an index is still the right currency for a free, since
 * the free list is keyed by one. The slot's contents are released first:
 * PH7_ReserveMemObj re-inits a recycled slot without releasing it, so a string
 * blob / array / object left in there would be orphaned once per evaluation,
 * which for a constant that re-evaluates on every access grows without bound.
 */
static void VmRecycleMemObj(ph7_vm *pVm,sxu32 nIdx)
{
	ph7_value *pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nIdx);
	if( pObj == 0 ){
		return;
	}
	PH7_MemObjRelease(pObj);
	VmMemPoolFreeSlot(&pVm->aMemObj,nIdx);
}
/*
 * Evaluate a class constant's initializer on demand.
 *
 * Constant slots are normally filled eagerly at class mount, but a constant
 * whose initializer references ANOTHER not-yet-mounted constant (same class —
 * `const B = self::A + 1` — or a class mounted later in hash order) reaches
 * OP_MEMBER with nIdx still unset; before this helper the load silently
 * produced NULL (a mount-order-dependent silent wrong answer, surfaced by the
 * enum work, 13 Jul 2026). Evaluates the initializer now — with
 * pConstEvalClass set so self::/parent:: resolve — memoizes the slot, and
 * leaves the mount loop's later visit to skip it (nIdx already set).
 * A re-entrant evaluation of the SAME constant is php's catchable
 * "Cannot declare self-referencing constant" Error.
 */
PH7_PRIVATE sxi32 VmClassConstEvalOnDemand(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr)
{
	ph7_value *pMemObj;
	if( pAttr->nIdx != SXU32_HIGH
		|| (pAttr->iFlags & PH7_CLASS_ATTR_CONSTANT) == 0
		|| (pAttr->iFlags & PH7_CLASS_ATTR_ENUMCASE) != 0 ){
		return SXRET_OK;
	}
	if( (pAttr->iFlags & PH7_CLASS_ATTR_EVALING)
	 && (pAttr != pVm->pConstRootAttr || pVm->bConstRootAgain) ){
		/* Cycle: record it for the OUTERMOST evaluation to raise
		 * (VmConstCycleThrow) — a throw at this inner level would be lost
		 * inside the initializer mini-exec. Loads NULL benignly here. */
		if( pVm->pConstCycleAttr == 0 ){
			pVm->pConstCycleAttr = pAttr;
			pVm->pConstCycleClass = PH7_VmMemberOwnerClass(pAttr->pDeclClass,pClass);
			pVm->nConstCycleLine = pVm->nCurLine;
			pVm->nConstCycleCls = 0;
			if( pVm->zConstRefCls && pVm->nConstRefCls > 0 && pVm->nConstRefCls < sizeof(pVm->zConstCycleCls) ){
				SyMemcpy(pVm->zConstRefCls,pVm->zConstCycleCls,pVm->nConstRefCls);
				pVm->nConstCycleCls = pVm->nConstRefCls;
			}
		}
		return SXRET_OK;
	}
	pMemObj = PH7_ReserveMemObj(&(*pVm));
	if( pMemObj == 0 ){
		return SXERR_MEM;
	}
	if( pAttr->pNativeValue ){
		/* A NATIVE class's constant carries a literal instead of byte-code. The
		 * mount loop materializes those, but it stopped visiting untyped constants
		 * when they went lazy (17th session), so this path — the only one an
		 * untyped constant now reaches — has to know about them too. It did not,
		 * which is why every native class constant read NULL: nothing had declared
		 * one until the date family did (DateTimeInterface::ATOM,
		 * DatePeriod::EXCLUDE_START_DATE). A literal cannot throw, so there is no
		 * failure path to mirror below. */
		PH7_NativeLiteralValue(&(*pVm),pAttr->pNativeValue,pMemObj);
		pAttr->nIdx = pMemObj->nIdx;
		return SXRET_OK;
	}
	if( SySetUsed(&pAttr->aByteCode) > 0 ){
		ph7_class *pSaveCtx = pVm->pConstEvalClass;
		void *pSaveFrame = pVm->pConstEvalFrame;
		ph7_class_attr *pSaveCycle = pVm->pConstCycleAttr;
		ph7_class_attr *pSaveRoot = pVm->pConstRootAttr;
		sxi8 bSaveRootAgain = pVm->bConstRootAgain;
		int bWasEvaling = (pAttr->iFlags & PH7_CLASS_ATTR_EVALING) != 0;
		sxu32 nSaveLazyLine;
		sxi32 nSaveLazyDepth;
		sxu32 nSlot;
		sxi32 rcExec;
		int bCxSite;
		if( bWasEvaling ){
			pVm->bConstRootAgain = 1;    /* the root's one unvisited re-entry */
		}else if( pVm->nConstEvalDepth == 0 ){
			pVm->pConstRootAttr = pAttr;
			pVm->bConstRootAgain = pVm->bConstFetchVisits;
		}
		pAttr->iFlags |= PH7_CLASS_ATTR_EVALING;
		pVm->pConstEvalClass = PH7_VmMemberOwnerClass(pAttr->pDeclClass,pClass);
		/* Mark the frame current at eval start: while it stays current, self::/
		 * parent:: in the initializer resolve to pConstEvalClass rather than the
		 * enclosing method's class (VmLocalExec pushes no frame of its own). */
		pVm->pConstEvalFrame = (void *)VmSkipExceptionFrames(pVm->pFrame);
		/* php evaluates this expression HERE, at the access, so that is the line a
		 * throw out of its own bytecode carries. */
		nSaveLazyLine = pVm->nLazyInitLine;
		nSaveLazyDepth = pVm->nLazyInitDepth;
		pVm->nLazyInitLine = VmLazyInitLineHere(&(*pVm),&pAttr->aByteCode);
		pVm->nLazyInitDepth = pVm->nVmExecDepth + 1; /* the activation VmLocalExec is about to push */
		bCxSite = VmConstExprSitePush(&(*pVm),&pAttr->aByteCode,0);
		pVm->nConstEvalDepth++;
		rcExec = VmLocalExecIntoObj(&(*pVm),&pAttr->aByteCode,&pMemObj,FALSE);
		pVm->nConstEvalDepth--;
		if( bCxSite ){
			pVm->nConstExprSite--;
		}
		pVm->nLazyInitLine = nSaveLazyLine;
		pVm->nLazyInitDepth = nSaveLazyDepth;
		pVm->pConstEvalClass = pSaveCtx;
		pVm->pConstEvalFrame = pSaveFrame;
		if( !bWasEvaling ){
			pAttr->iFlags &= ~PH7_CLASS_ATTR_EVALING;
		}
		pVm->pConstRootAttr = pSaveRoot;
		pVm->bConstRootAgain = bSaveRootAgain;
		nSlot = pMemObj->nIdx; /* the pool can move below; address the slot by index */
		if( rcExec == PH7_EXCEPTION || rcExec == PH7_ABORT
		 || pVm->pConstCycleAttr != pSaveCycle ){
			/* The initializer FAILED. Do not memoize the slot: php evaluates a
			 * class constant's expression at each access until one of them
			 * succeeds, so `class C { const K = UNDEF; }` raises
			 * `Undefined constant "UNDEF"` on EVERY read of C::K, not just the
			 * first. Memoizing left the constant reading NULL, in silence, for
			 * the rest of the run — and made a static default that named it
			 * (whose own evaluation is deferred to first access) find it
			 * materialized and raise nothing at all. Give the reserved slot back
			 * and leave nIdx unset, which is what keys the on-demand path.
			 * A recorded CYCLE is a failure the same way: it does not throw where
			 * it is found — an inner level only records it — but the value is
			 * unusable and the next access must be able to detect it again.
			 * No loop: each access runs the initializer once and raises. */
			VmRecycleMemObj(&(*pVm),nSlot);
			if( rcExec == PH7_EXCEPTION || rcExec == PH7_ABORT ){
				/* Hand the status to the caller to park/route. */
				return rcExec;
			}
			if( pVm->nConstEvalDepth == 0 ){
				/* Outermost level: raise the cycle here, at opcode level, where it
				 * routes to a catch. Deeper in, the record travels outward. */
				return VmConstCycleThrow(&(*pVm));
			}
			return SXRET_OK;
		}
		if( pAttr->iFlags & PH7_CLASS_ATTR_TYPED ){
			/* Typed constant (PHP 8.3) whose value only exists now: check BEFORE
			 * memoizing, so a mismatch leaves the slot unmaterialized and the next
			 * access raises again — php re-runs the whole materialization each
			 * time. A pass may widen int -> float in place, which is the value
			 * memoized below. The check can THROW, and constructing that TypeError
			 * runs php code that used to grow (and realloc) aMemObj — so the slot is
			 * addressed by index from here on, never through pMemObj. Redundant
			 * now the table is segmented; left for the harvest sweep. */
			sxi32 rcType = VmEnforceConstantType(&(*pVm),pClass,pAttr,pMemObj,1 /* lazy */);
			if( rcType != SXRET_OK ){
				VmRecycleMemObj(&(*pVm),nSlot);
				return rcType;
			}
		}
		/* Memoize the value. */
		pAttr->nIdx = nSlot;
		PH7_VmRefObjInstall(&(*pVm),nSlot,0,0,VM_REF_IDX_KEEP);
		return SXRET_OK;
	}
	pAttr->nIdx = pMemObj->nIdx;
	PH7_VmRefObjInstall(&(*pVm),pMemObj->nIdx,0,0,VM_REF_IDX_KEEP);
	return SXRET_OK;
}
/*
 * Public seam for the constant-slot readers outside vm.c (reflection,
 * get_class_vars): class constants evaluate lazily, so a listing-style read
 * must materialize the slot first. Returns SXRET_OK or a throw status.
 */
PH7_PRIVATE sxi32 PH7_VmMaterializeClassConst(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr)
{
	if( pAttr->nIdx != SXU32_HIGH || (pAttr->iFlags & PH7_CLASS_ATTR_CONSTANT) == 0 ){
		return SXRET_OK;
	}
	if( pAttr->iFlags & PH7_CLASS_ATTR_ENUMCASE ){
		return VmEnumMaterializeCase(&(*pVm),pClass,pAttr);
	}
	return VmClassConstEvalOnDemand(&(*pVm),pClass,pAttr);
}
/*
 * Throw php's catchable Error for an append (`$a[] = v`) whose saturated
 * auto-index slot (PHP_INT_MAX) is already occupied. Called by the hashmap
 * layer; the store opcodes route the returned PH7_EXCEPTION through the
 * standard dispatch (PH7_DISPATCH_ENFORCE_RC), builtins return it as-is.
 */
PH7_PRIVATE sxi32 PH7_VmThrowArrayNextIndexError(ph7_vm *pVm)
{
	SyBlob sMsg;
	SyBlobInit(&sMsg,&pVm->sAllocator);
	SyBlobFormat(&sMsg,"Cannot add element to the array as the next element is already occupied");
	return VmThrowBuiltinError(pVm,"Error",sizeof("Error")-1,&sMsg);
}
/*
 * php's fatal for `$GLOBALS[] = ...` — appending to the global symbol table
 * has no name to bind. A compile-time fatal in php (NOT a catchable Error);
 * raised at the store site here with the same message and the same
 * non-catchable outcome. Returns PH7_ABORT (dispatched via
 * PH7_DISPATCH_ENFORCE_RC at the store sites).
 */
PH7_PRIVATE sxi32 PH7_VmThrowGlobalsAppendError(ph7_vm *pVm)
{
	PH7_VmThrowError(&(*pVm),0,PH7_CTX_ERR,"Cannot append to $GLOBALS");
	PH7_VmFatalHalt(pVm);
	return PH7_ABORT;
}
/*
 * Throw a PHP-compatible TypeError whose message describes a failed typed
 * property assignment. Called from the STORE path when coercion is not
 * possible.
 */
static sxi32 VmThrowPropertyTypeError(ph7_vm *pVm,VmClassAttr *pVmAttr,const char *zGiven,
	int bViaRef)
{
	ph7_class_attr *pAttr = pVmAttr->pAttr;
	ph7_class *pOwner = PH7_VmMemberOwnerClass(pAttr->pDeclClass,PH7_VmAttrOwner(pVmAttr));
	char zType[192];
	const char *zTypeText = VmHintTextResolved(pVm,&pAttr->sTypeName,
		VmHintScopeDeclared(pAttr->pDeclClass),zType,sizeof(zType));
	/* php words a write that arrived through a REFERENCE differently: the slot
	 * is the property's, but the assignment names no property, so the sentence
	 * says which property is HOLDING the reference. */
	const char *zWhat = bViaRef ? "reference held by property" : "property";
	SyBlob sMsg;
	SyBlobInit(&sMsg,&pVm->sAllocator);
	if( bViaRef == 2 ){
		/* __get's answer for a typed property unset() emptied (php's
		 * zend_magic_get_property_type_inconsistency_error: the declaring
		 * class names both the method and the property) */
		ph7_class *pDecl = pAttr->pDeclClass ? pAttr->pDeclClass : pOwner;
		SyBlobFormat(&sMsg,"Value of type %s returned from %z::__get() must be compatible "
			"with unset property %z::$%z of type %s",zGiven,
			pDecl ? &pDecl->sDisp : &pAttr->sName,pDecl ? &pDecl->sDisp : &pAttr->sName,
			&pAttr->sName,zTypeText);
		return VmThrowBuiltinError(pVm,"TypeError",sizeof("TypeError")-1,&sMsg);
	}
	/* Prefer the declaring class over the runtime instance class so that an
	 * inherited typed property reports its original owner, matching PHP. */
	if( pOwner ){
		SyBlobFormat(&sMsg,"Cannot assign %s to %s %z::$%z of type %s",
			zGiven,zWhat,&pOwner->sDisp,&pAttr->sName,zTypeText);
	}else{
		SyBlobFormat(&sMsg,"Cannot assign %s to %s $%z of type %s",
			zGiven,zWhat,&pAttr->sName,zTypeText);
	}
	return VmThrowBuiltinError(pVm,"TypeError",sizeof("TypeError")-1,&sMsg);
}
static sxi32 VmEnforcePropertyTypeOnStoreBody(ph7_vm *pVm,sxu32 nIdx,ph7_value *pValue,int iStoreFlags);
/*
 * php's check on what __get answered for a typed property unset() emptied
 * (zend_verify_prop_assignable_by_ref_ex, MAGIC_GET context): the property's own
 * type, under the strict_types of the file __get is declared in, coercing the
 * answer in place. The slot stays as unset() left it.
 */
PH7_PRIVATE sxi32 VmMagicGetTypeCheck(ph7_vm *pVm,VmClassAttr *pVmAttr,ph7_value *pValue,int bStrict)
{
	sxi32 iState = pVmAttr->iState;
	sxu8 bSaveStrict = pVm->bCurStrict;
	sxi32 rc;
	pVm->bCurStrict = (sxu8)(bStrict ? 1 : 0);
	rc = VmEnforcePropertyTypeOnStoreBody(pVm,pVmAttr->nIdx,pValue,VM_TYPED_STORE_MAGIC_GET);
	pVm->bCurStrict = bSaveStrict;
	pVmAttr->iState = iState;
	return rc;
}
/*
 * php's refusal for `++`/`--` that would leave an int past its range in a typed
 * property whose type has no float in it (zend_incdec_typed_prop and _ref): the
 * TypeError, and the value stays the int it was. The sentence names "a reference
 * held by" the property when its slot is a reference -- one php keeps as such
 * after the other holder goes. SXRET_OK when the overflow may stand.
 */
/*
 * Does `++`/`--` on this slot owe the property's type check on its result?
 * A typed declared property does; a readonly one is settled by its own mutate
 * check (which a __clone re-initialization spends), and a native one by its
 * write handler after the step (PH7_NATIVE_SET_AFTER_MUTATE).
 */
PH7_PRIVATE int VmIncDecTypedCheck(ph7_vm *pVm,sxu32 nIdx)
{
	SyHashEntry *pSlot;
	VmClassAttr *pVmAttr;
	if( nIdx == SXU32_HIGH || !PH7_VM_STORE_FILTERED(pVm,nIdx) ){
		return 0;
	}
	pSlot = SyHashGet(&pVm->hTypedSlot,(const void *)&nIdx,sizeof(sxu32));
	pVmAttr = pSlot ? (VmClassAttr *)pSlot->pUserData : 0;
	return pVmAttr && pVmAttr->pAttr && (pVmAttr->pAttr->iFlags & PH7_CLASS_ATTR_TYPED)
		&& (pVmAttr->pAttr->iFlags & (PH7_CLASS_ATTR_READONLY|PH7_CLASS_ATTR_NATIVE_SET
		                              |PH7_CLASS_ATTR_NATIVE_NOWRITE)) == 0;
}
PH7_PRIVATE sxi32 VmIncDecTypedOverflow(ph7_vm *pVm,sxu32 nIdx,int bInc)
{
	SyHashEntry *pSlot;
	VmClassAttr *pVmAttr;
	ph7_class_attr *pAttr;
	ph7_class *pOwner;
	const char *zT,*zEnd;
	char zType[192];
	const char *zTypeText;
	SyBlob sMsg;
	if( !PH7_VM_STORE_FILTERED(pVm,nIdx) ){
		return SXRET_OK;
	}
	pSlot = SyHashGet(&pVm->hTypedSlot,(const void *)&nIdx,sizeof(sxu32));
	pVmAttr = pSlot ? (VmClassAttr *)pSlot->pUserData : 0;
	pAttr = pVmAttr ? pVmAttr->pAttr : 0;
	if( pAttr == 0 || (pAttr->iFlags & PH7_CLASS_ATTR_TYPED) == 0 ){
		return SXRET_OK;
	}
	/* does the declared type hold a float? (`float`, `mixed`, or a union with one) */
	zT = pAttr->sTypeName.zString;
	zEnd = zT + pAttr->sTypeName.nByte;
	while( zT < zEnd ){
		const char *zW;
		while( zT < zEnd && !((zT[0] >= 'a' && zT[0] <= 'z') || (zT[0] >= 'A' && zT[0] <= 'Z')) ){
			zT++;
		}
		zW = zT;
		while( zT < zEnd && ((zT[0] >= 'a' && zT[0] <= 'z') || (zT[0] >= 'A' && zT[0] <= 'Z')
		 || (zT[0] >= '0' && zT[0] <= '9') || zT[0] == '_' || zT[0] == '\\') ){
			zT++;
		}
		if( (zT - zW == 5 && SyStrnicmp(zW,"float",5) == 0)
		 || (zT - zW == 5 && SyStrnicmp(zW,"mixed",5) == 0) ){
			return SXRET_OK;
		}
	}
	pOwner = PH7_VmMemberOwnerClass(pAttr->pDeclClass,PH7_VmAttrOwner(pVmAttr));
	zTypeText = VmHintTextResolved(pVm,&pAttr->sTypeName,
		VmHintScopeDeclared(pAttr->pDeclClass),zType,sizeof(zType));
	SyBlobInit(&sMsg,&pVm->sAllocator);
	SyBlobFormat(&sMsg,"Cannot %s %sproperty %z::$%z of type %s past its %s value",
		bInc ? "increment" : "decrement",
		PH7_VmSlotWasShared(pVm,nIdx) ? "a reference held by " : "",
		pOwner ? &pOwner->sDisp : &PH7_VmAttrOwner(pVmAttr)->sDisp,&pAttr->sName,zTypeText,
		bInc ? "maximal" : "minimal");
	return VmThrowBuiltinError(pVm,"TypeError",sizeof("TypeError")-1,&sMsg);
}
/*
 * Of the pseudo-types a property may be declared with, the two whose mask holds
 * an array. `object` does not, and neither does any real class or interface --
 * php looks at the type MASK, so `ArrayAccess` and `Traversable` are refused
 * exactly like `int`.
 */
static int VmPseudoTypeAcceptsArray(const SyString *pClass)
{
	return (pClass->nByte == 8 && SyStrnicmp(pClass->zString,"iterable",8) == 0)
	    || (pClass->nByte == 5 && SyStrnicmp(pClass->zString,"mixed",5) == 0);
}
/*
 * TRUE when a property's declared type admits an ARRAY, which is what decides
 * whether a dimension write to it may AUTO-INITIALIZE one. php asks the type's
 * mask (`MAY_BE_ARRAY`), so `array`, `?array`, `iterable`, `mixed` and any union
 * with an array alternative say yes and every class type says no -- `ArrayAccess`
 * and `Traversable` included, which is the part a "does it behave like an array"
 * reading would get wrong.
 */
static int VmAttrTypeAcceptsArray(ph7_class_attr *pAttr)
{
	if( (pAttr->iFlags & PH7_CLASS_ATTR_TYPED) == 0 ){
		return 1; /* untyped: a dimension write vivifies as it always has */
	}
	if( pAttr->iFlags & PH7_CLASS_ATTR_UNION ){
		ph7_type_alt *aAlt = (ph7_type_alt *)SySetBasePtr(&pAttr->aUnionAlts);
		sxu32 i;
		for( i = 0 ; i < SySetUsed(&pAttr->aUnionAlts) ; ++i ){
			if( aAlt[i].nType == MEMOBJ_HASHMAP ){
				return 1;
			}
			if( aAlt[i].nType == SXU32_HIGH && VmPseudoTypeAcceptsArray(&aAlt[i].sClass) ){
				return 1;
			}
		}
		return 0;
	}
	if( pAttr->nType == MEMOBJ_HASHMAP ){
		return 1;
	}
	if( pAttr->nType == SXU32_HIGH ){
		return VmPseudoTypeAcceptsArray(&pAttr->sClass);
	}
	return 0;
}
/*
 * Throw php's TypeError for a dimension write that would have to auto-initialize
 * an array inside a property whose declared type has no room for one.
 */
static sxi32 VmThrowAutoInitArrayErrorEx(ph7_vm *pVm,VmClassAttr *pVmAttr,int bViaRef);
PH7_PRIVATE sxi32 VmThrowAutoInitArrayError(ph7_vm *pVm,VmClassAttr *pVmAttr)
{
	return VmThrowAutoInitArrayErrorEx(pVm,pVmAttr,0);
}
static sxi32 VmThrowAutoInitArrayErrorEx(ph7_vm *pVm,VmClassAttr *pVmAttr,int bViaRef)
{
	ph7_class_attr *pAttr = pVmAttr->pAttr;
	ph7_class *pOwner = PH7_VmMemberOwnerClass(pAttr->pDeclClass,PH7_VmAttrOwner(pVmAttr));
	char zType[256];
	const char *zTypeText = VmHintTextResolved(pVm,&pAttr->sTypeName,
		VmHintScopeDeclared(pAttr->pDeclClass),zType,sizeof(zType));
	SyBlob sMsg;
	SyBlobInit(&sMsg,&pVm->sAllocator);
	if( pOwner ){
		SyBlobFormat(&sMsg,"Cannot auto-initialize an array inside %sproperty %z::$%z of type %s",
			bViaRef ? "a reference held by " : "",&pOwner->sDisp,&pAttr->sName,zTypeText);
	}else{
		SyBlobFormat(&sMsg,"Cannot auto-initialize an array inside %sproperty $%z of type %s",
			bViaRef ? "a reference held by " : "",&pAttr->sName,zTypeText);
	}
	return VmThrowBuiltinError(pVm,"TypeError",sizeof("TypeError")-1,&sMsg);
}
/*
 * Decide what a DIMENSION write to an uninitialized typed property does, which
 * is php's `zend_handle_fetch_obj_flags`: auto-initialize an empty array when the
 * declared type admits one, and refuse otherwise. Returns SXRET_OK with the slot
 * left holding a fresh empty array, or the thrown TypeError.
 */
PH7_PRIVATE sxi32 VmAutoInitArrayProperty(ph7_vm *pVm,VmClassAttr *pVmAttr,ph7_value *pSlot)
{
	if( pVmAttr->pAttr == 0 || pSlot == 0 ){
		return SXRET_OK;
	}
	if( !VmAttrTypeAcceptsArray(pVmAttr->pAttr) ){
		return VmThrowAutoInitArrayError(pVm,pVmAttr);
	}
	PH7_MemObjRelease(pSlot);
	PH7_MemObjToHashmap(pSlot);
	pVmAttr->iState &= ~(VM_CLASS_ATTR_UNINIT|VM_CLASS_ATTR_TYPE_DEFER);
	return SXRET_OK;
}
/*
 * The same rule for a typed property that HOLDS a value a dimension write would
 * turn into an array -- null or false (php's promotes_to_array): refused with the
 * auto-initialize TypeError when the declared type has no room for an array, and
 * SXRET_OK (the write goes on as before) otherwise.
 */
PH7_PRIVATE sxi32 VmAutoInitArrayRefused(ph7_vm *pVm,VmClassAttr *pVmAttr,ph7_value *pSlot)
{
	if( pVmAttr->pAttr == 0 || pSlot == 0 ){
		return SXRET_OK;
	}
	if( (pSlot->iFlags & MEMOBJ_NULL)
	 || ((pSlot->iFlags & (MEMOBJ_BOOL|MEMOBJ_INT|MEMOBJ_REAL|MEMOBJ_STRING|MEMOBJ_HASHMAP|MEMOBJ_OBJ))
	       == MEMOBJ_BOOL && pSlot->x.iVal == 0) ){
		if( !VmAttrTypeAcceptsArray(pVmAttr->pAttr) ){
			return VmThrowAutoInitArrayError(pVm,pVmAttr);
		}
	}
	return SXRET_OK;
}
/*
 * A dimension write into a VARIABLE about to promote its null or false to an
 * array: when the variable is a reference a typed property holds, the array
 * must fit that property's type (php's zend_verify_ref_array_assignable),
 * refused as "Cannot auto-initialize an array inside a reference held by
 * property C::$p of type T". SXRET_OK for any other slot.
 */
PH7_PRIVATE sxi32 VmAutoInitArrayRefusedRef(ph7_vm *pVm,sxu32 nIdx,ph7_value *pSlot)
{
	SyHashEntry *pEntry;
	VmClassAttr *pVmAttr;
	if( nIdx == SXU32_HIGH || pSlot == 0 || !PH7_VM_STORE_FILTERED(pVm,nIdx) ){
		return SXRET_OK;
	}
	if( (pSlot->iFlags & MEMOBJ_NULL) == 0
	 && !((pSlot->iFlags & (MEMOBJ_BOOL|MEMOBJ_INT|MEMOBJ_REAL|MEMOBJ_STRING|MEMOBJ_HASHMAP|MEMOBJ_OBJ))
	       == MEMOBJ_BOOL && pSlot->x.iVal == 0) ){
		return SXRET_OK;
	}
	pEntry = SyHashGet(&pVm->hTypedSlot,(const void *)&nIdx,sizeof(sxu32));
	pVmAttr = pEntry ? (VmClassAttr *)pEntry->pUserData : 0;
	if( pVmAttr == 0 || pVmAttr->pAttr == 0 || VmAttrTypeAcceptsArray(pVmAttr->pAttr) ){
		return SXRET_OK;
	}
	return VmThrowAutoInitArrayErrorEx(pVm,pVmAttr,1);
}
/*
 * TRUE when a property's declared type admits NULL, which is what decides whether a
 * REFERENCE fetch of an uninitialized one may bind at all. `?T` and a `T|null` union
 * both carry the nullable flag; `mixed` is the one type that admits null without it.
 */
static int VmAttrTypeAcceptsNull(ph7_class_attr *pAttr)
{
	if( (pAttr->iFlags & PH7_CLASS_ATTR_TYPED) == 0 ){
		return 1; /* untyped: the slot already holds NULL */
	}
	if( pAttr->iFlags & PH7_CLASS_ATTR_NULLABLE ){
		return 1;
	}
	if( pAttr->nType == SXU32_HIGH && pAttr->sClass.nByte == 5
	 && SyStrnicmp(pAttr->sClass.zString,"mixed",5) == 0 ){
		return 1;
	}
	return 0;
}
/*
 * Decide what a REFERENCE fetch of an uninitialized typed property does, which is
 * php's `zend_handle_fetch_obj_flags` under BP_VAR_W: the slot becomes NULL and the
 * bind reaches it when the declared type admits null, and the fetch is refused
 * otherwise -- php's `Cannot access uninitialized non-nullable property C::$p by
 * reference`. It is NOT the auto-initialize-array rule: that one belongs to a
 * DIMENSION write, and running it here made `?int $t` an array and `int $t` the
 * wrong TypeError.
 */
PH7_PRIVATE sxi32 VmRefUninitTypedProperty(ph7_vm *pVm,ph7_class *pClass,VmClassAttr *pVmAttr,ph7_value *pSlot)
{
	ph7_class_attr *pAttr;
	ph7_class *pOwner;
	SyBlob sMsg;
	if( pVmAttr == 0 || pVmAttr->pAttr == 0 ){
		return SXRET_OK;
	}
	pAttr = pVmAttr->pAttr;
	if( PH7_VmPropertyRefusesReference(pVm,pVmAttr) ){
		/* a property no reference can reach is refused before anything else --
		 * nullable or not, and before the slot is made NULL */
		return PH7_VmCheckIndirectModifyAttr(pVm,pClass,pAttr);
	}
	if( VmAttrTypeAcceptsNull(pAttr) ){
		if( pSlot ){
			PH7_MemObjRelease(pSlot);
			MemObjSetType(pSlot,MEMOBJ_NULL);
		}
		pVmAttr->iState &= ~(VM_CLASS_ATTR_UNINIT|VM_CLASS_ATTR_TYPE_DEFER);
		return SXRET_OK;
	}
	pOwner = PH7_VmMemberOwnerClass(pAttr->pDeclClass,pClass);
	SyBlobInit(&sMsg,&pVm->sAllocator);
	SyBlobFormat(&sMsg,"Cannot access uninitialized non-nullable property %z::$%z by reference",
		pOwner ? &pOwner->sDisp : &pClass->sDisp,&pAttr->sName);
	return VmThrowBuiltinError(pVm,"Error",sizeof("Error")-1,&sMsg);
}
/*
 * Throw a PHP-compatible Error for reading an uninitialized typed property.
 */
PH7_PRIVATE sxi32 VmThrowUninitializedPropertyError(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr)
{
	ph7_class *pOwner = PH7_VmMemberOwnerClass(pAttr->pDeclClass,pClass);
	const char *zKind = (pAttr->iFlags & PH7_CLASS_ATTR_STATIC) ? "static property" : "property";
	SyBlob sMsg;
	SyBlobInit(&sMsg,&pVm->sAllocator);
	SyBlobFormat(&sMsg,"Typed %s %z::$%z must not be accessed before initialization",
		zKind,&pOwner->sDisp,&pAttr->sName);
	return VmThrowBuiltinError(pVm,"Error",sizeof("Error")-1,&sMsg);
}
/*
 * Throw the PHP-compatible Error raised on an illegal write to a readonly
 * property (PHP 8.1). bModify TRUE → a write to an already-initialized property
 * ("Cannot modify readonly property C::$x"); bModify FALSE → a first write from
 * a scope that cannot satisfy the readonly set-scope ("Cannot modify
 * protected(set) readonly property C::$x from {global scope|scope X}").
 */
/*
 * Throw the PHP 8.4 Error raised on a write to an asymmetric-visibility
 * property from a scope its set-visibility excludes:
 * "Cannot modify private(set) property C::$x from {global scope|scope X}".
 */
#define VM_SETVIS_MODIFY   0
#define VM_SETVIS_INDIRECT 1
#define VM_SETVIS_UNSET    2
static sxi32 VmThrowSetVisibilityErrorEx(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr,
	int iVerb)
{
	ph7_class *pOwner = PH7_VmMemberOwnerClass(pAttr->pDeclClass,pClass);
	/* php DECIDES against the executed scope but NAMES the called one
	 * (zend_get_called_scope): a refusal inside an inherited method says the
	 * subclass. */
	ph7_class *pActive = VmCurrentSelf(pVm);
	const char *zVis = (pAttr->iFlags & PH7_CLASS_ATTR_PRIVATE_SET) ? "private(set)"
		: (pAttr->iFlags & PH7_CLASS_ATTR_READONLY) ? "protected(set) readonly" : "protected(set)";
	static const char * const azVerb[] = { "modify", "indirectly modify", "unset" };
	/* php words a write that only reaches the property THROUGH something it holds
	 * -- `$o->arr['k'] = v`, a by-reference bind -- as an INDIRECT modification,
	 * the same distinction its readonly sentence makes. */
	const char *zVerb = azVerb[iVerb];
	SyString sName = pAttr->sName;
	SyBlob sMsg;
	if( pAttr->iProtection != PH7_CLASS_PROT_PUBLIC ){
		/* php prints the property's MANGLED name, which for a protected or private
		 * one begins with a NUL: `Cannot modify private(set) property A::$ from`. */
		sName.nByte = 0;
	}
	SyBlobInit(&sMsg,&pVm->sAllocator);
	if( pActive ){
		SyBlobFormat(&sMsg,"Cannot %s %s property %z::$%z from scope %z",
			zVerb,zVis,&pOwner->sDisp,&sName,&pActive->sDisp);
	}else{
		SyBlobFormat(&sMsg,"Cannot %s %s property %z::$%z from global scope",
			zVerb,zVis,&pOwner->sDisp,&sName);
	}
	return VmThrowBuiltinError(pVm,"Error",sizeof("Error")-1,&sMsg);
}
static sxi32 VmThrowSetVisibilityError(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr)
{
	return VmThrowSetVisibilityErrorEx(pVm,pClass,pAttr,VM_SETVIS_MODIFY);
}
/*
 * The class that FIRST declared this property along pDecl's ancestry -- php's
 * prototype->ce: a redeclaration keeps its parent's prototype, a private one
 * starts none.
 */
static ph7_class * VmPropPrototypeClass(ph7_class *pDecl,ph7_class_attr *pAttr)
{
	ph7_class *pRoot = pDecl,*pWalk;
	for( pWalk = pDecl ? pDecl->pBase : 0 ; pWalk ; pWalk = pWalk->pBase ){
		SyHashEntry *pE = SyHashGet(&pWalk->hAttr,(const void *)SyStringData(&pAttr->sName),
			SyStringLength(&pAttr->sName));
		ph7_class_attr *pBaseAttr = pE ? (ph7_class_attr *)pE->pUserData : 0;
		if( pBaseAttr == 0 || pBaseAttr->iProtection == PH7_CLASS_PROT_PRIVATE
		 || (pBaseAttr->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT))
		 != (pAttr->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT)) ){
			break;
		}
		pRoot = pWalk;
	}
	return pRoot;
}
/*
 * Check the PHP 8.4 asymmetric set-visibility of a property write against the
 * active class scope (php's zend_asymmetric_property_has_set_access). The
 * declaring class may always write; private(set) admits no one else, and
 * protected(set) admits any scope related either way to the property's PROTOTYPE
 * class -- so two siblings that both inherit it from one parent write each
 * other's, as they read each other's protected ones.
 * Returns SXRET_OK when allowed, else the throw status.
 */
static int VmSetVisibilityAllows(ph7_vm *pVm,ph7_class *pOwner,ph7_class_attr *pAttr)
{
	ph7_class *pDecl = PH7_VmMemberOwnerClass(pAttr->pDeclClass,pOwner);
	ph7_class *pActive = PH7_VmCallerScope(pVm);
	if( pActive != 0 && pActive == pDecl ){
		return 1;
	}
	if( pAttr->iFlags & PH7_CLASS_ATTR_PRIVATE_SET ){
		return 0;
	}
	{
		ph7_class *pProto = VmPropPrototypeClass(pDecl,pAttr);
		return pActive != 0 && pProto != 0
			&& (PH7_VmInstanceOf(pActive,pProto) || PH7_VmInstanceOf(pProto,pActive));
	}
}
PH7_PRIVATE sxi32 VmCheckSetVisibility(ph7_vm *pVm,ph7_class *pOwner,ph7_class_attr *pAttr)
{
	int bOk = VmSetVisibilityAllows(pVm,pOwner,pAttr);
	if( !bOk ){
		return VmThrowSetVisibilityError(pVm,pOwner,pAttr);
	}
	return SXRET_OK;
}
/*
 * php's write refusal for a native property whose handler takes NO write
 * (PH7_CLASS_ATTR_NATIVE_NOWRITE). The sentence is the readonly one -- php's
 * date_period_write_property says exactly that -- but the property carries no
 * readonly FLAG, so this is spelled apart from VmThrowReadonlyError rather than
 * reached through it: Reflection reports isReadOnly() false for DatePeriod's
 * seven in both engines, and the readonly rules (write-once, set-scope, the
 * __clone re-initialization window) do not apply to a handler that never
 * accepts one.
 */
PH7_PRIVATE sxi32 VmThrowNativeNoWrite(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr)
{
	/* ext/dom words its refusal under the OBJECT's class (dom_write_property
	 * names `object->ce`), and its lazily-filled slots reach this refusal once
	 * filled: `Dom\XMLDocument::$children`, not the declaring Dom\Document. */
	ph7_class *pOwner = (pAttr->iFlags & PH7_CLASS_ATTR_NATIVE_LAZYSLOT) ? pClass
		: PH7_VmMemberOwnerClass(pAttr->pDeclClass,pClass);
	SyBlob sMsg;
	SyBlobInit(&sMsg,&pVm->sAllocator);
	SyBlobFormat(&sMsg,"Cannot modify readonly property %z::$%z",&pOwner->sDisp,&pAttr->sName);
	return VmThrowBuiltinError(pVm,"Error",sizeof("Error")-1,&sMsg);
}
/*
 * And its unset half, which php words differently: `Cannot unset C::$p`, with
 * neither "readonly" nor "property" in it.
 */
PH7_PRIVATE sxi32 VmThrowNativeNoUnset(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr)
{
	SyBlob sMsg;
	SyBlobInit(&sMsg,&pVm->sAllocator);
	/* The OBJECT's class, not the declaring one -- php's two refusals disagree
	 * about which to print, and a subclass of DatePeriod shows it: the write says
	 * `DatePeriod::$interval` and the unset says `SubDp::$interval`. */
	SyBlobFormat(&sMsg,"Cannot unset %z::$%z",&pClass->sDisp,&pAttr->sName);
	return VmThrowBuiltinError(pVm,"Error",sizeof("Error")-1,&sMsg);
}
/*
 * And php's THIRD refusal for a property its handler will not have written:
 * `Property p is read only`, which names neither the class nor the `$`.
 * PDOStatement's `queryString` is php's case, and the shapes it applies to are
 * the plain store and the unset alone -- see PH7_CLASS_ATTR_NATIVE_RDONLY.
 */
PH7_PRIVATE sxi32 VmThrowNativeReadOnly(ph7_vm *pVm,ph7_class_attr *pAttr)
{
	SyBlob sMsg;
	SyBlobInit(&sMsg,&pVm->sAllocator);
	SyBlobFormat(&sMsg,"Property %z is read only",&pAttr->sName);
	return VmThrowBuiltinError(pVm,"Error",sizeof("Error")-1,&sMsg);
}
/*
 * php's answer to `unset($o->p)` where p is READONLY or has a set visibility
 * (zend_std_unset_property), in its order:
 *
 *   * an INITIALIZED readonly one refuses from every scope, its own included --
 *     `Cannot unset readonly property C::$p`. Destroying it would re-arm the
 *     write-once latch, which is exactly what readonly exists to prevent;
 *
 *   * otherwise an unset is a WRITE-shaped act and takes the set-visibility
 *     rule, decided against the executed scope: an explicit private(set) or
 *     protected(set), or the protected(set) php gives a public readonly property
 *     with none of its own, refuses outside that scope with the asymmetric
 *     sentence and the verb "unset" (`Cannot unset private(set) property C::$p
 *     from global scope`, `... protected(set) readonly ...`).
 *
 * Answers SXRET_OK when the unset may proceed, else the throw status.
 */
PH7_PRIVATE sxi32 VmCheckReadonlyUnset(ph7_vm *pVm,ph7_class *pClass,VmClassAttr *pVmAttr)
{
	ph7_class_attr *pAttr = pVmAttr->pAttr;
	ph7_class *pOwner;
	ph7_class *pActive;
	SyBlob sMsg;
	sxi32 iSet = 0;
	if( pAttr == 0 ){
		return SXRET_OK;
	}
	if( pAttr->iFlags & PH7_CLASS_ATTR_PRIVATE_SET ){
		iSet = PH7_CLASS_PROT_PRIVATE;
	}else if( (pAttr->iFlags & PH7_CLASS_ATTR_PROTECTED_SET)
	 || ( (pAttr->iFlags & (PH7_CLASS_ATTR_READONLY|PH7_CLASS_ATTR_PUBLIC_SET)) == PH7_CLASS_ATTR_READONLY
	   && pAttr->iProtection == PH7_CLASS_PROT_PUBLIC ) ){
		iSet = PH7_CLASS_PROT_PROTECTED;
	}
	if( (pAttr->iFlags & PH7_CLASS_ATTR_READONLY) == 0 && iSet == 0 ){
		return SXRET_OK;
	}
	pOwner = PH7_VmMemberOwnerClass(pAttr->pDeclClass,pClass);
	if( (pAttr->iFlags & PH7_CLASS_ATTR_READONLY) && (pVmAttr->iState & VM_CLASS_ATTR_REINIT) ){
		/* inside __clone() php lets the copy's readonly property be re-initialized once
		 * (IS_PROP_REINITABLE), and an unset() is that once: it spends the mark, and
		 * the property is then empty and takes its next write as a first one */
		pVmAttr->iState &= ~VM_CLASS_ATTR_REINIT;
		return SXRET_OK;
	}
	if( (pAttr->iFlags & PH7_CLASS_ATTR_READONLY) && (pVmAttr->iState & VM_CLASS_ATTR_UNINIT) == 0 ){
		SyBlobInit(&sMsg,&pVm->sAllocator);
		SyBlobFormat(&sMsg,"Cannot unset readonly property %z::$%z",&pOwner->sDisp,&pAttr->sName);
		return VmThrowBuiltinError(pVm,"Error",sizeof("Error")-1,&sMsg);
	}
	if( iSet == 0 ){
		return SXRET_OK;
	}
	pActive = PH7_VmCallerScope(pVm);
	if( iSet == PH7_CLASS_PROT_PRIVATE ? (pActive != 0 && pActive == pOwner)
	    : (pActive != 0 && pOwner != 0 && PH7_VmInstanceOf(pActive,pOwner)) ){
		return SXRET_OK;
	}
	if( iSet == PH7_CLASS_PROT_PROTECTED && (pAttr->iFlags & PH7_CLASS_ATTR_PROTECTED_SET) == 0 ){
		/* readonly's implicit protected(set) is spelled the same way */
		ph7_class_attr sImplicit = *pAttr;
		sImplicit.iFlags |= PH7_CLASS_ATTR_PROTECTED_SET;
		return VmThrowSetVisibilityErrorEx(pVm,pClass,&sImplicit,VM_SETVIS_UNSET);
	}
	return VmThrowSetVisibilityErrorEx(pVm,pClass,pAttr,VM_SETVIS_UNSET);
}
static sxi32 VmThrowReadonlyError(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr,int bModify)
{
	ph7_class *pOwner = PH7_VmMemberOwnerClass(pAttr->pDeclClass,pClass);
	SyBlob sMsg;
	SyBlobInit(&sMsg,&pVm->sAllocator);
	if( bModify ){
		SyBlobFormat(&sMsg,"Cannot modify readonly property %z::$%z",&pOwner->sDisp,&pAttr->sName);
	}else{
		ph7_class *pActive = VmCurrentSelf(pVm);   /* php names the CALLED scope */
		if( pActive ){
			SyBlobFormat(&sMsg,"Cannot modify protected(set) readonly property %z::$%z from scope %z",
				&pOwner->sDisp,&pAttr->sName,&pActive->sDisp);
		}else{
			SyBlobFormat(&sMsg,"Cannot modify protected(set) readonly property %z::$%z from global scope",
				&pOwner->sDisp,&pAttr->sName);
		}
	}
	return VmThrowBuiltinError(pVm,"Error",sizeof("Error")-1,&sMsg);
}
/*
 * INDIRECT modification: this SLOT is about to be reached as something other than
 * a plain store -- aliased by `=&`, handed to a by-reference parameter, walked by
 * a by-reference foreach, or used as the BASE of a subscript write. php screens
 * every one of them where it screens a store, because the alias outlives the
 * statement and the next write through it would reach the property with no
 * handler and no readonly latch in the way.
 *
 * Two sentences. A php-readonly property gets its own: `Cannot indirectly modify
 * readonly property C::$p`, raised whatever the scope and whether or not the
 * property has been initialized -- the reference is refused before the
 * uninitialized read is. A NATIVE class whose handler refuses every write
 * (PH7_CLASS_ATTR_NATIVE_NOWRITE) gets that handler's own sentence, the one a
 * plain store to it gets.
 *
 * Answers SXRET_OK to proceed, or the throw status. Asked by the sites that reach
 * a property through its memobj index rather than through its declaration.
 */
PH7_PRIVATE sxi32 PH7_VmCheckIndirectModify(ph7_vm *pVm,sxu32 nIdx)
{
	SyHashEntry *pSlot;
	VmClassAttr *pVmAttr;
	if( nIdx == SXU32_HIGH || !PH7_VM_STORE_FILTERED(pVm,nIdx) ){
		return SXRET_OK;
	}
	pSlot = SyHashGet(&pVm->hTypedSlot,(const void *)&nIdx,sizeof(sxu32));
	if( pSlot == 0 ){
		return SXRET_OK;
	}
	pVmAttr = (VmClassAttr *)pSlot->pUserData;
	if( pVmAttr->pAttr == 0 ){
		return SXRET_OK;
	}
	return PH7_VmCheckIndirectModifyAttr(pVm,PH7_VmAttrOwner(pVmAttr),pVmAttr->pAttr);
}
/*
 * Is this slot an uninitialized typed property? An unset() reaching through one
 * finds nothing to remove, and php's BP_VAR_UNSET fetch answers silently -- no
 * indirect-modification refusal, readonly or not.
 */
PH7_PRIVATE int PH7_VmSlotIsUninitProperty(ph7_vm *pVm,sxu32 nIdx)
{
	SyHashEntry *pSlot;
	if( nIdx == SXU32_HIGH || !PH7_VM_STORE_FILTERED(pVm,nIdx) ){
		return 0;
	}
	pSlot = SyHashGet(&pVm->hTypedSlot,(const void *)&nIdx,sizeof(sxu32));
	return pSlot && (((VmClassAttr *)pSlot->pUserData)->iState & VM_CLASS_ATTR_UNINIT) != 0;
}
/*
 * php's one way past that refusal: an initialized readonly property holding an
 * OBJECT is fetched for writing as a COPY (read_property in W mode -- an object
 * is a handle, so writing through the copy cannot change the property), so
 * `$r = &$o->obj` binds a temporary and says nothing. A private(set) or
 * protected(set) property the scope may not write takes the same way.
 */
PH7_PRIVATE int PH7_VmGuardedObjectByCopy(ph7_vm *pVm,sxu32 nIdx)
{
	SyHashEntry *pSlot;
	VmClassAttr *pVmAttr;
	ph7_value *pVal;
	if( nIdx == SXU32_HIGH || !PH7_VM_STORE_FILTERED(pVm,nIdx) ){
		return 0;
	}
	pSlot = SyHashGet(&pVm->hTypedSlot,(const void *)&nIdx,sizeof(sxu32));
	if( pSlot == 0 ){
		return 0;
	}
	pVmAttr = (VmClassAttr *)pSlot->pUserData;
	if( pVmAttr->pAttr == 0 || (pVmAttr->iState & VM_CLASS_ATTR_UNINIT) ){
		return 0;
	}
	if( (pVmAttr->pAttr->iFlags & PH7_CLASS_ATTR_READONLY) == 0
	 && ((pVmAttr->pAttr->iFlags & (PH7_CLASS_ATTR_PRIVATE_SET|PH7_CLASS_ATTR_PROTECTED_SET)) == 0
	  || VmSetVisibilityAllows(pVm,PH7_VmAttrOwner(pVmAttr),pVmAttr->pAttr)) ){
		return 0;
	}
	pVal = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,nIdx);
	return pVal != 0 && (pVal->iFlags & MEMOBJ_OBJ) != 0;
}
/*
 * Can a reference to this property ever be made from here? Not to a readonly one,
 * a native one no write may reach, or one whose set-visibility the scope lacks:
 * the bind takes an object by copy (above) and refuses anything else, so the
 * property never becomes the source of a reference.
 */
PH7_PRIVATE int PH7_VmPropertyRefusesReference(ph7_vm *pVm,VmClassAttr *pVmAttr)
{
	ph7_class_attr *pAttr = pVmAttr->pAttr;
	if( pAttr == 0 ){
		return 0;
	}
	if( pAttr->iFlags & (PH7_CLASS_ATTR_READONLY|PH7_CLASS_ATTR_NATIVE_NOWRITE) ){
		return 1;
	}
	return (pAttr->iFlags & (PH7_CLASS_ATTR_PRIVATE_SET|PH7_CLASS_ATTR_PROTECTED_SET))
		&& !VmSetVisibilityAllows(pVm,PH7_VmAttrOwner(pVmAttr),pAttr);
}
/*
 * The same question asked of the DECLARATION, for a site that holds the property
 * itself: a slot that is already a reference (bound from inside the class) is no
 * longer the one the typed-slot table knows, and the refusal belongs to the
 * property, not to whatever its slot aliases now.
 */
PH7_PRIVATE sxi32 PH7_VmCheckIndirectModifyAttr(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr)
{
	if( pAttr->iFlags & PH7_CLASS_ATTR_NATIVE_NOWRITE ){
		return VmThrowNativeNoWrite(pVm,pClass,pAttr);
	}
	if( pAttr->iFlags & PH7_CLASS_ATTR_READONLY ){
		ph7_class *pOwner = PH7_VmMemberOwnerClass(pAttr->pDeclClass,pClass);
		SyBlob sMsg;
		SyBlobInit(&sMsg,&pVm->sAllocator);
		SyBlobFormat(&sMsg,"Cannot indirectly modify readonly property %z::$%z",
			&pOwner->sDisp,&pAttr->sName);
		return VmThrowBuiltinError(pVm,"Error",sizeof("Error")-1,&sMsg);
	}
	/* An asymmetric set-visibility (PHP 8.4) gates the indirect write exactly as
	 * readonly does, and from the same scopes as a store (VmSetVisibilityAllows):
	 * `$o->arr['k'] = v` on a `public private(set) array $arr` is refused outside
	 * the declaring class. */
	if( (pAttr->iFlags & (PH7_CLASS_ATTR_PRIVATE_SET|PH7_CLASS_ATTR_PROTECTED_SET))
	 && !VmSetVisibilityAllows(pVm,pClass,pAttr) ){
		return VmThrowSetVisibilityErrorEx(pVm,pClass,pAttr,VM_SETVIS_INDIRECT);
	}
	return SXRET_OK;
}
/*
 * Reject an in-place mutation (`++`/`--`) of a readonly property. The increment
 * and decrement opcodes mutate the per-instance slot directly, bypassing
 * VmEnforcePropertyTypeOnStore, so they consult the typed-slot table here. A
 * readonly property reached by `++`/`--` is necessarily already initialized (an
 * uninitialized read is rejected earlier at OP_MEMBER), so the mutation is always
 * the "Cannot modify readonly property" case. Returns SXRET_OK to proceed, or the
 * PH7_EXCEPTION/PH7_ABORT produced by the throw.
 */
PH7_PRIVATE sxi32 VmCheckReadonlyMutate(ph7_vm *pVm,sxu32 nIdx)
{
	SyHashEntry *pSlot;
	VmClassAttr *pVmAttr;
	if( nIdx == SXU32_HIGH || !PH7_VM_STORE_FILTERED(pVm,nIdx) ){
		return SXRET_OK; /* Non-lvalue operand, or no typed/readonly properties — skip */
	}
	pSlot = SyHashGet(&pVm->hTypedSlot,(const void *)&nIdx,sizeof(sxu32));
	if( pSlot == 0 ){
		return SXRET_OK; /* Not a typed slot */
	}
	pVmAttr = (VmClassAttr *)pSlot->pUserData;
	if( pVmAttr->pAttr && (pVmAttr->pAttr->iFlags & PH7_CLASS_ATTR_NATIVE_NOWRITE) ){
		return VmThrowNativeNoWrite(pVm,PH7_VmAttrOwner(pVmAttr),pVmAttr->pAttr);
	}
	if( pVmAttr->pAttr && (pVmAttr->pAttr->iFlags & PH7_CLASS_ATTR_READONLY) ){
		/* ...but __clone() may re-initialize it once, `++` included */
		VmFrame *pCloneFr = pVm->pFrame ? VmSkipExceptionFrames(pVm->pFrame) : 0;
		if( pCloneFr && pCloneFr->pThis && (pCloneFr->pThis->iFlags & VM_INSTANCE_CLONING)
		 && (pVmAttr->iState & VM_CLASS_ATTR_REINIT) ){
			pVmAttr->iState &= ~VM_CLASS_ATTR_REINIT;
			return SXRET_OK;
		}
		return VmThrowReadonlyError(pVm,PH7_VmAttrOwner(pVmAttr),pVmAttr->pAttr,1);
	}
	if( pVmAttr->pAttr
	 && (pVmAttr->pAttr->iFlags & (PH7_CLASS_ATTR_PRIVATE_SET|PH7_CLASS_ATTR_PROTECTED_SET)) ){
		/* `++`/`--` is a write: enforce the asymmetric set-visibility (PHP 8.4) */
		return VmCheckSetVisibility(pVm,PH7_VmAttrOwner(pVmAttr),pVmAttr->pAttr);
	}
	return SXRET_OK;
}
/*
 * Enforce a typed-property assignment. On entry pValue holds the incoming
 * value. For scalar types it may be coerced in place (PHP 7.4 weak mode).
 * For class types, instanceof is verified.
 *
 * Returns SXRET_OK on success (value may have been coerced), PH7_EXCEPTION
 * after throwing TypeError, or PH7_ABORT on fatal error.
 */

/*
 * Numeric-string classification used by union weak-mode coercion. Returns:
 *   1 if the string is a strictly-numeric integer (no fraction, no exponent)
 *   2 if it's strictly numeric with a fractional/exponent part (i.e. float)
 *   0 if it's not strictly numeric.
 */
static int VmStringNumericKind(ph7_value *pValue)
{
	const char *z, *zEnd, *zTail;
	sxu32 n;
	sxu8 bReal = 0;
	sxi32 rc;
	if( (pValue->iFlags & MEMOBJ_STRING) == 0 ){
		return 0;
	}
	z = (const char *)SyBlobData(&pValue->sBlob);
	n = SyBlobLength(&pValue->sBlob);
	zEnd = z + n;
	if( n == 0 ) return 0;
	zTail = 0;
	rc = SyStrIsNumeric(z,n,&bReal,&zTail);
	if( rc != SXRET_OK || zTail == 0 ) return 0;
	while( zTail < zEnd && SyisSpace(zTail[0]) ) zTail++;
	if( zTail != zEnd ) return 0;
	return bReal ? 2 : 1;
}

/*
 * Check a value against a "pseudo-type" stored as an SXU32_HIGH class-name atom.
 * PH7 parses `true`/`false`/`iterable`/`callable`/`mixed` as class-name atoms
 * (they are not scalar keywords), so without this every enforcement site —
 * return, parameter, property, union alternative — would have to string-match
 * the name itself.
 * Centralising it here keeps the four sites consistent and is the single place
 * to extend when another literal/pseudo type is added.
 *   returns  1 : recognised pseudo-type AND the value satisfies it
 *            0 : recognised pseudo-type AND the value does NOT satisfy it
 *           -1 : not a pseudo-type (caller should treat sClass as a real class)
 */
PH7_PRIVATE int VmCheckPseudoType(ph7_vm *pVm, ph7_value *pValue, const SyString *pClass)
{
	const char *z = pClass->zString;
	sxu32 n = pClass->nByte;
	if( n == 5 && SyStrnicmp(z,"mixed",5) == 0 ){
		return 1; /* `mixed` accepts any value, including null */
	}
	if( n == 4 && SyStrnicmp(z,"true",4) == 0 ){
		return ( (pValue->iFlags & MEMOBJ_BOOL) && pValue->x.iVal != 0 ) ? 1 : 0;
	}
	if( n == 5 && SyStrnicmp(z,"false",5) == 0 ){
		return ( (pValue->iFlags & MEMOBJ_BOOL) && pValue->x.iVal == 0 ) ? 1 : 0;
	}
	if( n == 8 && SyStrnicmp(z,"callable",8) == 0 ){
		/* php's `callable` type is is_callable() itself — a function-name string,
		 * a "C::m" string, a [target,method] pair, a Closure, or an __invoke
		 * object; scope-sensitive, so a private method is callable only from
		 * inside. Same predicate the builtin answers with, so the type and
		 * is_callable() can never disagree. (Parameters and return values only:
		 * the compiler rejects `callable` on a property or class constant, as
		 * php does.) A user declaration checks it the way is_callable() does, so it
		 * raises the scope deprecation too. */
		if( pVm->bReturnTypeFence ){
			/* A RETURN value: php makes the exception an error handler throws on the
			 * deprecation the previous of its return TypeError, so the handler runs
			 * behind the fence and the value counts as not callable. (Its own calls
			 * are not a return check: the flag is down while it runs.) */
			ph7_class_instance *pExc;
			pVm->bReturnTypeFence = 0;
			PH7_VmCallableDeprecationFenced(pVm,pValue,&pExc);
			pVm->bReturnTypeFence = 1;
			if( pExc ){
				if( pVm->pReturnTypeExc ){
					PH7_ClassInstanceUnref(pVm->pReturnTypeExc);
				}
				pVm->pReturnTypeExc = pExc;
				return 0;
			}
		}else{
			PH7_VmCallableDeprecation(pVm,pValue);
		}
		return PH7_VmIsCallable(pVm,pValue,TRUE) ? 1 : 0;
	}
	if( n == 8 && SyStrnicmp(z,"iterable",8) == 0 ){
		/* iterable === array | Traversable */
		if( pValue->iFlags & MEMOBJ_HASHMAP ){
			return 1;
		}
		if( (pValue->iFlags & MEMOBJ_OBJ) && pVm->pTraversableClass ){
			ph7_class_instance *pInst = (ph7_class_instance *)pValue->x.pOther;
			if( PH7_VmInstanceOf(pInst->pClass,pVm->pTraversableClass) ){
				return 1;
			}
		}
		return 0;
	}
	return -1;
}
/*
 * The scope a `self`/`parent` written in a TYPE HINT resolves against: the class
 * the hint was DECLARED in, never the class the value happens to be reached
 * through. php binds the keyword where the hint is written, so
 * `class P { public function s(): self {…} }` still expects a P when called on a
 * `Q extends P` — resolving against the runtime (late-static-binding) class made
 * such a return, and a `self`-typed property written from an inherited method,
 * throw a TypeError over perfectly valid code.
 *
 * pDecl is the declaring class (0 when the site cannot name one); pUsing is the
 * composing/runtime class to stand in for a TRAIT — php flattens a trait into
 * the using class, and the trait itself sits in no instanceof hierarchy — or 0
 * to fall back to the active self. This is the same rule OP_CALL already applies
 * to PARAMETER hints when it computes pSelfHint (vm_exec.c), and the one
 * VmResolveTypeClass applies to `parent`.
 */
PH7_PRIVATE ph7_class *VmHintScopeClass(ph7_vm *pVm, ph7_class *pDecl, ph7_class *pUsing)
{
	if( pDecl && (pDecl->iFlags & PH7_CLASS_TRAIT) == 0 ){
		return pDecl;
	}
	return pUsing ? pUsing : VmCurrentSelf(pVm);
}
/*
 * The scope a member's declared type is PRINTED against, which is not the scope
 * it is CHECKED against.
 *
 * php resolves `self`/`parent` in a member's stored type TEXT at compile time,
 * and a TRAIT has no class to resolve them to -- so what it stores for a trait
 * member keeps the keyword, and every display of that text says `self` however
 * many classes composed the trait: `uninitialized(self)` in var_dump,
 * `of type ?parent` in the assign TypeError, `self` from
 * ReflectionProperty::getType(). The CHECK still resolves against the composing
 * class, which is what VmHintScopeClass answers; this is its display twin, and
 * telling the two apart is what the recorded reference-property row was waiting for.
 */
PH7_PRIVATE ph7_class *VmHintScopeDeclared(ph7_class *pDecl)
{
	return ( pDecl && (pDecl->iFlags & PH7_CLASS_TRAIT) == 0 ) ? pDecl : 0;
}
/*
 * Try to coerce *pValue* to fit one of the alternatives in *pAlts*. When
 * *bStrict* is zero this applies PHP 8 weak-mode union semantics (permissive
 * scalar coercion). When bStrict is non-zero, only exact type matches are
 * accepted, plus the single implicit widening int -> float (so an int value
 * against a `float|X` union succeeds; string -> int does not).
 * Returns SXRET_OK on accept (pValue may have been mutated by the cast),
 * SXERR_INVALID on reject. Caller is responsible for the actual TypeError
 * throw.
 *
 * The class match for object values resolves `self`/`parent` alternatives
 * against *pSelf* — the DECLARING scope of the hint the union came from, which
 * every caller computes through VmHintScopeClass (the self-stack top is the
 * runtime class, which is the wrong answer for an inherited hint).
 */
/*
 * Resolve a class/interface name from a type declaration to its ph7_class*,
 * handling the `self`/`parent` aliases against the supplied scope class pSelf —
 * the class the hint was DECLARED in, which every enforcement site computes
 * through VmHintScopeClass above (OP_CALL's pSelfHint for parameters) — and
 * `static`, which is php's late-static-binding CALLED class and so ignores pSelf.
 * Used by every type-enforcement site so the resolution rule — including the
 * iLoadable flag — lives in one place.
 *
 * The three keyword names are matched case-INSENSITIVELY, like every other type
 * keyword (VmCheckPseudoType's mixed/true/false/iterable) and like php: a hint
 * spelled `SELF` used to miss the exact-match arm, fall through to the class
 * table, find nothing, and leave the caller with 0 — which every caller reads as
 * "unresolvable, accept anything", so the hint enforced NOTHING.
 *
 * Always resolves with iLoadable=FALSE: every caller is an instanceof/type-
 * compatibility target, where the type may legitimately be an interface or
 * abstract class (TRUE would filter those out → the check is skipped → any
 * object wrongly accepted). Centralizing FALSE here keeps a future caller from
 * reintroducing that bug. (Instantiation/`new` uses PH7_VmExtractClass directly
 * with TRUE; it does not go through this helper.)
 */
PH7_PRIVATE ph7_class *VmResolveTypeClass(ph7_vm *pVm, const SyString *pCN, ph7_class *pSelf)
{
	if( pCN->nByte == 4 && SyStrnicmp(pCN->zString,"self",4) == 0 ){
		return pSelf;
	}
	if( pCN->nByte == 6 && SyStrnicmp(pCN->zString,"static",6) == 0 ){
		/* php 8.0 `static` return type: the LATE-STATIC-BINDING class, i.e. the
		 * class the call was made through — so `P::s(): static` returning a P is a
		 * TypeError once s() is reached on a `Q extends P`. It is deliberately NOT
		 * pSelf (that is where the hint was written); php allows the keyword in a
		 * return position only, but resolving it here keeps every site consistent. */
		return PH7_VmPeekTopClass(pVm);
	}
	if( pCN->nByte == 6 && SyStrnicmp(pCN->zString,"parent",6) == 0 ){
		/* A trait method's declaring class is the trait (shared by pointer); parent::
		 * resolves against the class that USED it, matching the self:: trait rule. */
		if( pSelf && (pSelf->iFlags & PH7_CLASS_TRAIT) ){
			pSelf = PH7_VmTraitUsingClass(pVm,pSelf,PH7_VmPeekTopClass(pVm));
		}
		return pSelf ? pSelf->pBase : 0;
	}
	/* never the autoloader: php checks a type against the classes it HAS */
	return PH7_VmLookupClass(pVm,pCN->zString,pCN->nByte);
}
/*
 * Is *pCN* one of the three SCOPE KEYWORDS rather than a class name? Those are
 * the only hints VmResolveTypeClass may legitimately answer 0 for — `self` with
 * no active scope, `parent` with no base class — which php rejects at COMPILE
 * time, so there is no runtime behaviour to be faithful to and the caller keeps
 * accepting. Any OTHER name that resolves to nothing is a class that does not
 * exist, and that is a mismatch (see VmClassHintMatches).
 * (vm_builtin_call.c carries the same list for CALLABLE strings — `'self::m'`,
 * `['parent','m']` — where the rule is about dispatch, not types.)
 */
static int VmHintIsScopeKeyword(const SyString *pCN)
{
	return (pCN->nByte == 4 && SyStrnicmp(pCN->zString,"self",4) == 0)
		|| (pCN->nByte == 6 && SyStrnicmp(pCN->zString,"parent",6) == 0)
		|| (pCN->nByte == 6 && SyStrnicmp(pCN->zString,"static",6) == 0);
}
/*
 * Does *pVal* satisfy the single (non-union) CLASS hint *pName*, written in the
 * scope *pScope* (see VmHintScopeClass)? THE one implementation of the rule,
 * shared by the argument, variadic-element, return, property, class-constant and
 * typed-default checks — each of which then formats its own message. The
 * resolved class is handed back through *ppResolved for the message builder
 * (VmClassHintTypeName prints the resolved name, or the name as written when
 * nothing resolved).
 *
 * A name that resolves to NOTHING used to make every one of those sites skip its
 * check, so a hint naming a class that does not exist enforced nothing at all:
 * `function f(Missing $c){} f(new Oth);` ran the body where php throws. Nothing
 * can be an instance of a class that does not exist, so that is a mismatch.
 * A scope KEYWORD is the exception, and only half of one: with no scope to
 * resolve against there is no class to compare to — a position php rejects at
 * compile time, so any object passes — but a class hint still demands an object.
 *
 * Null never reaches here: a nullable hint accepts it at every call site before
 * the class branch. The resolution does NOT autoload (php's type check asks with
 * ZEND_FETCH_CLASS_NO_AUTOLOAD): an object can only be an instance of classes
 * already loaded, so an unloaded name is simply a mismatch.
 */
PH7_PRIVATE int VmClassHintMatches(ph7_vm *pVm,const SyString *pName,ph7_class *pScope,
	ph7_value *pVal,ph7_class **ppResolved)
{
	ph7_class *pExpected = VmResolveTypeClass(pVm,pName,pScope);
	*ppResolved = pExpected;
	if( (pVal->iFlags & MEMOBJ_OBJ) == 0 ){
		return 0;
	}
	if( pExpected == 0 ){
		/* `static` is checked at RUN time, and with no called scope (a closure
		 * declared outside any class) php finds nothing for an object to be */
		if( pName->nByte == 6 && SyStrnicmp(pName->zString,"static",6) == 0 ){
			return 0;
		}
		return VmHintIsScopeKeyword(pName);
	}
	return PH7_VmInstanceOf(((ph7_class_instance *)pVal->x.pOther)->pClass,pExpected);
}
/* A character that can be part of a type NAME, as opposed to the punctuation
 * that separates the parts of a declared type (`?A`, `A|B`, `(A&B)|null`). */
static int VmHintNameChar(int c)
{
	return !(c == '|' || c == '&' || c == '?' || c == '(' || c == ')'
		|| c == ' ' || c == '\t');
}
/*
 * Render a DECLARED type text for a message with the scope keywords RESOLVED,
 * the way php prints it: `of type self` reads `of type P`, `self|false` reads
 * `P|false`, `?static` reads `?Q`. The declared text is what the compiler
 * canonicalised (php's own member order, `?T` shorthand and all), so rewriting
 * it name-by-name keeps that shape — only the three names that cannot be
 * resolved until the call site are substituted.
 *
 * A single CLASS hint has its own builder, VmClassHintTypeName, which resolves
 * from the ph7_class* the check already produced; this one is for the texts that
 * are only ever available as source: unions/intersections, and the property /
 * class-constant messages, which print the declared type whatever its shape.
 * An unresolvable keyword is left as written (there is no class to name).
 *
 * `iterable` is the one name php SPELLS DIFFERENTLY in a message than in the
 * canonical text: Reflection prints `iterable`/`?iterable` (which is what the
 * compiler stores, and what a COMPOUND type already has expanded in place —
 * `iterable|int` is stored `Traversable|array|int`), while every diagnostic
 * names the two types it stands for. Only the standalone spellings can still
 * reach here, so the substitution is over the whole text rather than per token —
 * `?iterable` is `Traversable|array|null`, not `?Traversable|array`.
 */
PH7_PRIVATE const char *VmHintTextResolved(ph7_vm *pVm,const SyString *pDeclared,ph7_class *pScope,
	char *zBuf,sxu32 nBuf)
{
	return VmHintTextResolvedEx(&(*pVm),pDeclared,pScope,
		PH7_HINT_TEXT_ITERABLE|PH7_HINT_TEXT_STATIC,zBuf,nBuf);
}
/*
 * The two halves of the rewrite above, asked for separately.
 *
 * PH7_HINT_TEXT_ITERABLE expands a standalone `iterable`; every DIAGNOSTIC wants
 * that and Reflection wants none of it (php prints `iterable` there).
 * PH7_HINT_TEXT_STATIC resolves `static` beside `self`/`parent`; a diagnostic
 * names the class it stands for, while Reflection and the declaration renderer
 * both print the keyword, php having no class to name until the call.
 */
PH7_PRIVATE const char *VmHintTextResolvedEx(ph7_vm *pVm,const SyString *pDeclared,ph7_class *pScope,
	int iFlags,char *zBuf,sxu32 nBuf)
{
	const char *z;
	sxu32 n, i = 0, nAt = 0;
	int bCut = 0;
	if( nBuf == 0 ){
		return "";
	}
	z = pDeclared ? pDeclared->zString : 0;
	n = z ? pDeclared->nByte : 0;
	if( z && (iFlags & PH7_HINT_TEXT_ITERABLE) ){
		const char *zIter = 0;
		if( n == 8 && SyStrnicmp(z,"iterable",8) == 0 ){
			zIter = "Traversable|array";
		}else if( n == 9 && z[0] == '?' && SyStrnicmp(&z[1],"iterable",8) == 0 ){
			zIter = "Traversable|array|null";
		}
		if( zIter ){
			sxu32 nIter = SyStrlen(zIter);
			if( nIter > nBuf - 1 ){
				nIter = nBuf - 1;
			}
			SyMemcpy(zIter,zBuf,nIter);
			zBuf[nIter] = 0;
			return zBuf;
		}
	}
	while( i < n && nAt + 1 < nBuf ){
		sxu32 nStart, nCopy;
		SyString sTok;
		const SyString *pOut;
		if( !VmHintNameChar(z[i]) ){
			zBuf[nAt++] = z[i++];
			continue;
		}
		nStart = i;
		while( i < n && VmHintNameChar(z[i]) ){
			i++;
		}
		SyStringInitFromBuf(&sTok,&z[nStart],i - nStart);
		pOut = &sTok;
		if( VmHintIsScopeKeyword(&sTok)
		 && ( (iFlags & PH7_HINT_TEXT_STATIC)
		   || sTok.nByte != sizeof("static")-1
		   || SyStrnicmp(sTok.zString,"static",sizeof("static")-1) != 0 ) ){
			ph7_class *pRes = VmResolveTypeClass(pVm,&sTok,pScope);
			if( pRes && (pRes->iFlags & PH7_CLASS_ANON) == 0 ){
				/* (an anonymous class has no name a type could spell: php keeps
				 * the keyword -- `of type self` on a class@anonymous property) */
				pOut = &pRes->sName;
			}else if( pRes && (iFlags & PH7_HINT_TEXT_ANON) ){
				/* ...except where php resolves the type against the function's
				 * scope as it reports it: an argument's or a return value's
				 * `self|string` reads `class@anonymous|string`. php cuts the
				 * anonymous name at its NUL for self and parent, but appends the
				 * called scope's name WHOLE for static, so the message it prints
				 * ends there: `static|int` reads `class@anonymous`. */
				pOut = &pRes->sDisp;
				if( sTok.nByte == sizeof("static")-1
				 && SyStrnicmp(sTok.zString,"static",sizeof("static")-1) == 0 ){
					bCut = 1;
				}
			}
		}
		nCopy = pOut->nByte;
		if( nCopy > nBuf - nAt - 1 ){
			nCopy = nBuf - nAt - 1;
		}
		if( nCopy > 0 ){
			SyMemcpy(pOut->zString,&zBuf[nAt],nCopy);
			nAt += nCopy;
		}
		if( bCut ){
			break;
		}
	}
	zBuf[nAt] = 0;
	return zBuf;
}
/*
 * PHL's number model flags a whole-valued real MEMOBJ_REAL|MEMOBJ_INT (the
 * float-identity leniency — see the typed-constant note above
 * VmEnforceConstantType). Observer sites (is_int, gettype, var_dump, ===)
 * treat REAL as dominant, so such a value READS as a float. But every
 * TYPE-CHECK mask test (`iFlags & nType`) accepts it through its INT bit,
 * so an int-typed parameter / return / property / union member silently
 * kept the value LOOKING like a float where php produces a genuine int
 * (weak-mode float->int here is lossless by construction). Call this after
 * a mask ACCEPT to materialize the int. No-op for any other value/type
 * pairing — including SXU32_HIGH and int|float-style masks (REAL bit
 * present).
 *
 * Recorded leniency (strict_types): php rejects a float literal (`f(1.0)`)
 * under strict_types, but the SAME dual-flagged shape also comes out of
 * PHL arithmetic/builtins where php produces a genuine INT — `pow(2,3)`
 * is php int(8), PHL whole-real float(8). PHL cannot tell those apart by
 * flags, so strict mode accepts-and-materializes both rather than
 * rejecting the php-valid `f(pow(2,3))`.
 */
PH7_PRIVATE void VmMaterializeIntTyped(ph7_value *pVal, sxu32 nType)
{
	if( (nType & MEMOBJ_INT) && (nType & MEMOBJ_REAL) == 0
	 && (pVal->iFlags & (MEMOBJ_INT|MEMOBJ_REAL)) == (MEMOBJ_INT|MEMOBJ_REAL) ){
		/* NOT PH7_MemObjToInteger — that no-ops when the INT bit is already
		 * set, which is exactly the dual-flag case. x.iVal already holds the
		 * exact integer (MemObjTryIntger only sets the INT bit when the
		 * real->int->real round-trip is lossless); drop the REAL identity. */
		pVal->x.iVal = (sxi64)pVal->rVal;
		SyBlobRelease(&pVal->sBlob);
		MemObjSetType(pVal, MEMOBJ_INT);
	}
}
PH7_PRIVATE sxi32 VmCoerceToUnion(ph7_vm *pVm, ph7_value *pValue, SySet *pAlts, int bNullable, int bStrict,
	ph7_class *pSelf)
{
	sxu32 i;
	sxu32 nAlts;
	ph7_type_alt *aAlts;
	int bHasArray, bHasObjAlt, bHasClassAlt;
	int bHasInt, bHasFloat, bHasString, bHasBool;
	int bHasIntersection = 0;
	sxu32 aGroupCount[PHL_UNION_MAX_ALTS];
	if( pValue->iFlags & MEMOBJ_NULL ){
		return bNullable ? SXRET_OK : SXERR_INVALID;
	}
	aAlts = (ph7_type_alt *)SySetBasePtr(pAlts);
	nAlts = SySetUsed(pAlts);
	/* Tally OR-group sizes: a group of ≥2 alternatives is an intersection (the
	 * value must match ALL its members); singleton groups are ordinary union
	 * alternatives (match ANY). Group ids are NOT dense in the stored set —
	 * `null`-only parts are dropped at store time, leaving gaps — so an id can be
	 * up to (parts-1) ≥ nAlts; index the full PHL_UNION_MAX_ALTS-wide tally. */
	for( i = 0; i < PHL_UNION_MAX_ALTS; i++ ) aGroupCount[i] = 0;
	for( i = 0; i < nAlts; i++ ){
		if( aAlts[i].nGroup < PHL_UNION_MAX_ALTS && ++aGroupCount[aAlts[i].nGroup] == 2 ){
			bHasIntersection = 1;
		}
	}
	/* Intersection phase: an object satisfies an intersection group iff it is
	 * instanceof every member. Members are always class types (enforced at parse),
	 * so a non-object value can never satisfy a group. Skipped entirely for a pure
	 * union (the common case), which then pays nothing for the group machinery. */
	if( bHasIntersection && (pValue->iFlags & MEMOBJ_OBJ) ){
		ph7_class_instance *pInst = (ph7_class_instance *)pValue->x.pOther;
		sxu32 g;
		for( g = 0; g < PHL_UNION_MAX_ALTS; g++ ){
			int bAll;
			if( aGroupCount[g] < 2 ) continue;
			bAll = 1;
			for( i = 0; i < nAlts; i++ ){
				ph7_class *pExpected;
				if( aAlts[i].nGroup != g ) continue;
				if( aAlts[i].nType != SXU32_HIGH ){ bAll = 0; break; }
				pExpected = VmResolveTypeClass(pVm,&aAlts[i].sClass,pSelf);
				if( pExpected == 0 || !PH7_VmInstanceOf(pInst->pClass,pExpected) ){
					bAll = 0;
					break;
				}
			}
			if( bAll ) return SXRET_OK;
		}
	}
	/* Pseudo-type alternatives (true/false/iterable; `mixed` never unions) are
	 * stored as SXU32_HIGH name atoms and need value-checking, not instanceof.
	 * A match on any one accepts the value (handles e.g. `true|int`, `?true`,
	 * `iterable|Foo`). Only singleton-group (ordinary union) atoms apply here.
	 * php takes a value its own type's arm names before it asks `callable`
	 * anything, so `callable|string` given 'self::m' raises no callable
	 * deprecation: accept a plain string or an array on that arm first. */
	if( (pValue->iFlags & (MEMOBJ_STRING|MEMOBJ_INT|MEMOBJ_REAL|MEMOBJ_BOOL)) == MEMOBJ_STRING
	 || (pValue->iFlags & MEMOBJ_HASHMAP) ){
		sxu32 nOwn = (pValue->iFlags & MEMOBJ_HASHMAP) ? MEMOBJ_HASHMAP : MEMOBJ_STRING;
		for( i = 0; i < nAlts; i++ ){
			if( aGroupCount[aAlts[i].nGroup] < 2 && aAlts[i].nType == nOwn ){
				return SXRET_OK;
			}
		}
	}
	for( i = 0; i < nAlts; i++ ){
		if( aGroupCount[aAlts[i].nGroup] >= 2 ) continue;
		if( aAlts[i].nType == SXU32_HIGH
		 && VmCheckPseudoType(pVm, pValue, &aAlts[i].sClass) == 1 ){
			return SXRET_OK;
		}
	}
	bHasArray = bHasObjAlt = bHasClassAlt = 0;
	bHasInt = bHasFloat = bHasString = bHasBool = 0;
	for( i = 0; i < nAlts; i++ ){
		if( aGroupCount[aAlts[i].nGroup] >= 2 ) continue;
		if( aAlts[i].nType == SXU32_HIGH ) bHasClassAlt = 1;
		else if( aAlts[i].nType == MEMOBJ_OBJ ) bHasObjAlt = 1;
		else if( aAlts[i].nType == MEMOBJ_HASHMAP ) bHasArray = 1;
		else if( aAlts[i].nType == MEMOBJ_INT ) bHasInt = 1;
		else if( aAlts[i].nType == MEMOBJ_REAL ) bHasFloat = 1;
		else if( aAlts[i].nType == MEMOBJ_STRING ) bHasString = 1;
		else if( aAlts[i].nType == MEMOBJ_BOOL ) bHasBool = 1;
	}
	/* Object handling */
	if( pValue->iFlags & MEMOBJ_OBJ ){
		if( bHasObjAlt ) return SXRET_OK;
		if( bHasClassAlt ){
			ph7_class_instance *pInst = (ph7_class_instance *)pValue->x.pOther;
			for( i = 0; i < nAlts; i++ ){
				ph7_class *pExpected;
				if( aGroupCount[aAlts[i].nGroup] >= 2 ) continue;
				if( aAlts[i].nType != SXU32_HIGH ) continue;
				pExpected = VmResolveTypeClass(pVm,&aAlts[i].sClass,pSelf);
				if( pExpected && PH7_VmInstanceOf(pInst->pClass,pExpected) ){
					return SXRET_OK;
				}
			}
		}
		if( !bStrict && bHasString
		 && PH7_ClassExtractMethod(((ph7_class_instance *)pValue->x.pOther)->pClass,
				"__toString",sizeof("__toString")-1) != 0 ){
			/* weak mode: a Stringable object takes the union's `string` */
			PH7_MemObjToString(pValue);
			return (pValue->iFlags & MEMOBJ_STRING) ? SXRET_OK : SXERR_INVALID;
		}
		return SXERR_INVALID;
	}
	/* Array handling */
	if( pValue->iFlags & MEMOBJ_HASHMAP ){
		return bHasArray ? SXRET_OK : SXERR_INVALID;
	}
	/* Scalar handling — exact match first. REAL before INT: a whole-valued
	 * real carries MEMOBJ_REAL|MEMOBJ_INT (float-identity leniency), reads as
	 * a float, and must prefer a `float` member (php: 1.0 into int|float
	 * stays float); absent one, an `int` member takes it as a genuine int
	 * (php: 1.0 into int|string is int(1)) — materialize so it stops READING
	 * as a float. A pure int never carries REAL, so its arm is unaffected. */
	if( pValue->iFlags & MEMOBJ_REAL ){
		if( bHasFloat ) return SXRET_OK;
	}
	if( pValue->iFlags & MEMOBJ_INT ){
		if( bHasInt ){
			VmMaterializeIntTyped(pValue, MEMOBJ_INT);
			return SXRET_OK;
		}
	}
	if( pValue->iFlags & MEMOBJ_STRING ){
		if( bHasString ) return SXRET_OK;
	}
	if( pValue->iFlags & MEMOBJ_BOOL ){
		if( bHasBool ) return SXRET_OK;
	}
	if( bStrict ){
		/* Strict mode: only int -> float widening is allowed implicitly. */
		if( (pValue->iFlags & MEMOBJ_INT) && bHasFloat ){
			PH7_MemObjToReal(pValue);
			return SXRET_OK;
		}
		return SXERR_INVALID;
	}
	/* Weak coercion preference order: int > float > string > bool.
	 * Numeric-string handling distinguishes integer-shaped from float-shaped
	 * to match PHP's union RFC. */
	{
		int kind = VmStringNumericKind(pValue);
		if( bHasInt ){
			/* int target accepts: bool, int (already exact), float w/o fraction,
			 * numeric-string-int. Float→int with fraction loses info → skip. */
			if( pValue->iFlags & MEMOBJ_BOOL ){
				PH7_MemObjToInteger(pValue);
				return SXRET_OK;
			}
			if( pValue->iFlags & MEMOBJ_REAL ){
				ph7_real r = pValue->rVal;
				/* Range first: `(sxi64)r` is undefined outside it, and NaN
				 * and the infinities are not exact ints either way. */
				/* (double)r: see VmValueIsLossyToInt -- a no-op where ph7_real
				 * is double, and the narrowing MSVC turns into an error under
				 * PH7_OMIT_FLOATING_POINT otherwise. */
				if( PH7_RealFitsInt64((double)r) && r == (ph7_real)(sxi64)r ){
					PH7_MemObjToInteger(pValue);
					return SXRET_OK;
				}
				if( PH7_RealFitsInt64((double)r) ){
					/* A fractional float that fits: php's `int` member TAKES it, behind
					 * "Implicit conversion ... loses precision" (zend_parse_arg_long_weak
					 * answers yes), so no later member is ever asked -- `int|string`
					 * given 0.5 is int(0), not "0.5". The scope policy refuses that
					 * deprecation, which refuses the whole union. */
					return SXERR_INVALID;
				}
			}
			if( kind == 1 ){
				PH7_MemObjToInteger(pValue);
				return SXRET_OK;
			}
			if( kind == 2 && !bHasFloat ){
				/* a float-shaped numeric string with no float to take it: `int`
				 * has it when its value is whole ("42.0" -> 42) */
				ph7_value sNum;
				PH7_MemObjInit(pVm,&sNum);
				PH7_MemObjStore(pValue,&sNum);
				PH7_MemObjToReal(&sNum);
				if( PH7_RealFitsInt64((double)sNum.rVal) && sNum.rVal == (ph7_real)(sxi64)sNum.rVal ){
					PH7_MemObjRelease(&sNum);
					PH7_MemObjToInteger(pValue);
					return SXRET_OK;
				}
				if( PH7_RealFitsInt64((double)sNum.rVal) ){
					/* "0.5" into int|bool: the same deprecated take as a float (above) */
					PH7_MemObjRelease(&sNum);
					return SXERR_INVALID;
				}
				PH7_MemObjRelease(&sNum);
			}
		}
		if( bHasFloat ){
			if( pValue->iFlags & (MEMOBJ_BOOL|MEMOBJ_INT) ){
				PH7_MemObjToReal(pValue);
				return SXRET_OK;
			}
			if( kind == 1 || kind == 2 ){
				PH7_MemObjToReal(pValue);
				return SXRET_OK;
			}
		}
		if( bHasString ){
			if( pValue->iFlags & (MEMOBJ_BOOL|MEMOBJ_INT|MEMOBJ_REAL) ){
				if( (pValue->iFlags & MEMOBJ_REAL) && PH7_IS_NAN(pValue->rVal) ){
					/* the union's string member warns for a NaN as a lone `string`
					 * does (VmEnforceScalarType) */
					VmErrorFormat(pVm,PH7_CTX_WARNING,"unexpected NAN value was coerced to string");
				}
				PH7_MemObjToString(pValue);
				return SXRET_OK;
			}
		}
		if( bHasBool ){
			if( pValue->iFlags & (MEMOBJ_INT|MEMOBJ_REAL|MEMOBJ_STRING) ){
				PH7_MemObjToBool(pValue);
				return SXRET_OK;
			}
		}
	}
	return SXERR_INVALID;
}

/*
 * Enforce a scalar type hint on a single argument/return value under the
 * current strict-types mode. Pre: *pVal* does not already match *nType*,
 * and *nType* is a scalar MEMOBJ_* flag (not SXU32_HIGH, not MEMOBJ_OBJ).
 * Returns SXRET_OK after coercion/widening, or SXERR_INVALID if strict
 * mode rejects the value. Callers throw the TypeError on rejection.
 */
PH7_PRIVATE sxi32 VmEnforceScalarType(ph7_value *pVal, sxu32 nType, int bStrict)
{
	/* A standalone `null` type is not a weak-coercion target: only an actual
	 * null value satisfies it (and a null value matches via the flag test
	 * before this is ever called, so pVal is non-null here). Reject rather than
	 * casting the value to null — otherwise a `null`-typed parameter would
	 * silently swallow any argument. */
	if( nType == MEMOBJ_NULL ){
		return SXERR_INVALID;
	}
	/* Array and scalar never coerce into each other. php throws a TypeError
	 * rather than wrapping a scalar into a 1-element array or stringifying an
	 * array (`function f(array $a){} f(true)` — php: "must be of type array,
	 * true given"; PHL used to run the body with $a=[true], and `f(int $a){}
	 * f([1,2])` truncated the array to int(1)). The typed-property store and
	 * return-type paths already guard this inline; enforcing it here closes the
	 * same hole for typed PARAMETERS (positional/variadic/union) and generator
	 * params, which all funnel their scalar coercion through this helper. An
	 * object value against an array type is caught here too (never valid);
	 * object->scalar stays a separate case handled by the callers. */
	if( ((pVal->iFlags & MEMOBJ_HASHMAP) != 0) != (nType == MEMOBJ_HASHMAP) ){
		return SXERR_INVALID;
	}
	if( bStrict ){
		/* Only int -> float widening is allowed implicitly. */
		if( nType == MEMOBJ_REAL && (pVal->iFlags & MEMOBJ_INT) ){
			PH7_MemObjToReal(pVal);
			return SXRET_OK;
		}
		return SXERR_INVALID;
	}
	/* Weak mode, but PHP still rejects some coercions with a TypeError rather
	 * than silently fabricating a value (mirroring the return-type path above):
	 *   - null to a non-nullable scalar (a null reaching here is always
	 *     non-nullable — the caller's guards skip nullable+null, and a
	 *     `Type $x = null` default is flagged implicitly nullable at compile time).
	 *   - a non-numeric string to int/float ("abc"/"12abc"). Only a strictly
	 *     numeric string (optional surrounding whitespace) coerces. */
	if( pVal->iFlags & MEMOBJ_NULL ){
		return SXERR_INVALID;
	}
	/* Nor does php ever coerce a RESOURCE: zend_verify_weak_scalar_type_hint
	 * converts only null, bool, int, float and string (and a stringable object
	 * to string). The casts below would hand an int parameter the resource's
	 * number, a string one "Resource id #N" and a bool one true. */
	if( pVal->iFlags & MEMOBJ_RES ){
		return SXERR_INVALID;
	}
	/* An object satisfies a scalar type in exactly ONE php weak-mode case: an
	 * object with __toString() coerces to a `string` parameter (its __toString
	 * is invoked by the string cast below). Every other scalar target —
	 * int/float/bool, or a `string` target on an object WITHOUT __toString —
	 * is a TypeError. Without this, PH7_MemObjCastMethod() silently produced
	 * int(1)/float(1)/bool(true) for any object and "Object" for a
	 * non-stringable object passed to a string parameter. (Strict mode already
	 * rejected all of these in the bStrict block above; the array<->object case
	 * is caught by the array guard.) */
	if( pVal->iFlags & MEMOBJ_OBJ ){
		ph7_class_instance *pInst = (ph7_class_instance *)pVal->x.pOther;
		if( !(nType == MEMOBJ_STRING && pInst && pInst->pClass
		      && PH7_ClassExtractMethod(pInst->pClass,"__toString",sizeof("__toString")-1)) ){
			return SXERR_INVALID;
		}
	}
	if( (nType == MEMOBJ_INT || nType == MEMOBJ_REAL)
		&& (pVal->iFlags & MEMOBJ_STRING)
		&& !PH7_MemObjStringIsNumeric(pVal) ){
		return SXERR_INVALID;
	}
	if( nType == MEMOBJ_INT && VmValueIsLossyToInt(pVal) ){
		/* php 8.1 only DEPRECATES a lossy float(-string) -> int weak coercion;
		 * PHL rejects it (the scope policy). SXERR_INVALID routes to the caller's TypeError,
		 * exactly like the null / non-numeric-string cases above. An INTEGRAL
		 * float loses nothing and coerces normally. One predicate answers this
		 * for the typed parameters and returns that reach here, for the typed
		 * PROPERTY store (which has its own weak path below) and for the
		 * integer-only operators. */
		return SXERR_INVALID;
	}
	if( nType == MEMOBJ_STRING && (pVal->iFlags & (MEMOBJ_REAL|MEMOBJ_STRING)) == MEMOBJ_REAL
	 && pVal->pVm && PH7_IS_NAN(pVal->rVal) ){
		/* A userland `string` parameter, return or property taking a NaN: php's
		 * weak coercion warns there exactly as its ZPP does for an internal one
		 * (`unexpected NAN value was coerced to string`). The cast below is the
		 * silent conversion -- it is shared with the engine's own -- so the
		 * diagnostic is raised here, where the DECLARED type is known. */
		VmErrorFormat(pVal->pVm,PH7_CTX_WARNING,
			"unexpected NAN value was coerced to string");
	}
	{
		ProcMemObjCast xCast = PH7_MemObjCastMethod(nType);
		if( xCast ) xCast(pVal);
	}
	return SXRET_OK;
}

/*
 * Render a scalar-type name suitable for the "Argument ... must be of type X"
 * TypeError message. Prefers the declared textual form when available.
 *
 * The declared SyString is length-delimited, not necessarily NUL-terminated,
 * so we bounded-copy it into the caller's *zBuf* before returning it as a
 * C string safe for "%s" formatting. If no declared text is present we fall
 * back to a static literal and ignore zBuf entirely.
 */
PH7_PRIVATE const char *VmScalarTypeName(sxu32 nType, SyString *pDeclared, char *zBuf, sxu32 nBuf)
{
	if( pDeclared && SyStringLength(pDeclared) > 0 && zBuf && nBuf > 0 ){
		sxu32 nCopy = SyStringLength(pDeclared);
		if( nCopy >= nBuf ) nCopy = nBuf - 1;
		if( pDeclared->zString && nCopy > 0 ){
			SyMemcpy(pDeclared->zString, zBuf, nCopy);
		}
		zBuf[nCopy] = 0;
		return zBuf;
	}
	switch( nType ){
		case MEMOBJ_INT:     return "int";
		case MEMOBJ_REAL:    return "float";
		case MEMOBJ_STRING:  return "string";
		case MEMOBJ_BOOL:    return "bool";
		case MEMOBJ_HASHMAP: return "array";
		case MEMOBJ_OBJ:     return "object";
		default:             return "scalar";
	}
}

/*
 * Render the expected-type text of a single (non-union) CLASS or pseudo-type hint
 * the way php writes it in a TypeError:
 *
 *   - the RESOLVED class, so `self`/`parent` name the class they stand for
 *     (`?self` in class Cee reads `?Cee`); an unresolvable name stays as written;
 *   - `iterable` expanded to its real alternatives, `Traversable|array`;
 *   - a leading `?` whenever the hint is nullable — including the implicit
 *     `Cee $c = null` form, which php also prints as `?Cee`.
 *
 * The scalar half of this is VmScalarTypeName (which reads the declared text
 * straight off the formal, `?` included). A class hint cannot do that: its text
 * is resolved per call site, so the `?` has to be re-applied here — which is why
 * the message used to say `Cee` where php says `?Cee`.
 */
PH7_PRIVATE const char *VmClassHintTypeName(const SyString *pAsWritten,ph7_class *pResolved,
	int bNullable,char *zBuf,sxu32 nBuf)
{
	/* php prints a class type AS WRITTEN (namespace-resolved, written case:
	 * `integer $x` with a class Integer declared reads "of type integer", an alias
	 * reads the alias); only the three scope words are replaced by their class */
	int bScopeWord = pAsWritten && pAsWritten->zString
		&& ((pAsWritten->nByte == 4 && SyStrnicmp(pAsWritten->zString,"self",4) == 0)
		 || (pAsWritten->nByte == 6 && (SyStrnicmp(pAsWritten->zString,"parent",6) == 0
		                             || SyStrnicmp(pAsWritten->zString,"static",6) == 0)));
	const SyString *pName = (pResolved && (bScopeWord || pAsWritten == 0 || pAsWritten->nByte == 0))
		? &pResolved->sName : pAsWritten;
	sxu32 nCopy;
	sxu32 nAt = 0;
	if( nBuf == 0 ){
		return "";
	}
	if( pName && SyStringLength(pName) == sizeof("iterable")-1 && pName->zString
	 && SyStrnicmp(pName->zString,"iterable",sizeof("iterable")-1) == 0 ){
		const char *zIter = bNullable ? "Traversable|array|null" : "Traversable|array";
		nCopy = SyStrlen(zIter);
		if( nCopy >= nBuf ) nCopy = nBuf - 1;
		SyMemcpy(zIter,zBuf,nCopy);
		zBuf[nCopy] = 0;
		return zBuf;
	}
	if( bNullable && nBuf > 1 ){
		zBuf[nAt++] = '?';
	}
	nCopy = (pName && pName->zString) ? SyStringLength(pName) : 0;
	if( nCopy >= nBuf - nAt ) nCopy = nBuf - nAt - 1;
	if( nCopy > 0 ) SyMemcpy(pName->zString,&zBuf[nAt],nCopy);
	zBuf[nAt + nCopy] = 0;
	return zBuf;
}

/*
 * Format the class name of an object-typed ph7_value into a small caller
 * buffer, for use in TypeError messages. Returns the buffer pointer.
 */
PH7_PRIVATE const char *VmFormatValueClassName(ph7_value *pValue,char *zBuf,sxu32 nBuf)
{
	ph7_class_instance *pInst = (ph7_class_instance *)pValue->x.pOther;
	SyBufferFormat(zBuf,nBuf,"%.*s",
		(int)pInst->pClass->sName.nByte,pInst->pClass->sName.zString);
	return zBuf;
}

/*
 * php's write_property handler (ph7_class::xSet): a native class whose properties
 * are its own C struct converts the incoming value the way that struct demands —
 * and may refuse the write outright. The value is rewritten IN PLACE, so what the
 * caller goes on to store is what the hook left behind.
 */
static sxi32 VmRunNativeSet(ph7_vm *pVm,VmClassAttr *pVmAttr,ph7_value *pValue)
{
	PH7_NativeSetCtx sSet;
	if( PH7_VmAttrInst(pVmAttr) == 0 ){
		return SXRET_OK;   /* a class static: no object for a handler to run on */
	}
	sSet.pName = &pVmAttr->pAttr->sName;
	sSet.pValue = pValue;
	sSet.zThrowClass = 0;
	sSet.zThrowMsg[0] = 0;
	if( PH7_ClassNativeSet(PH7_VmAttrInst(pVmAttr),&sSet) && sSet.zThrowClass ){
		return VmThrowFixedError(pVm,sSet.zThrowClass,sSet.zThrowMsg);
	}
	return SXRET_OK;
}
/*
 * The same handler, asked of a SLOT that an opcode has already mutated in place.
 * `$i->f++` and `$i->f--` never pass a value through the store filter — they
 * increment the slot where it lies — so the conversion has to be applied after
 * the fact, which is exactly what php does (it reads, increments, and writes
 * back through the handler: `$i->f = 1.456008; ++$i->f` leaves the property at
 * 2.456007, the microsecond truncation of the sum). Answers SXRET_OK when the
 * slot is not a native one.
 */
static void VmFilterBitSet(ph7_vm *pVm,sxu32 nIdx)
{
	if( pVm->bFilterBitsOff ){
		return;
	}
	if( nIdx >= pVm->nFilterBits ){
		sxu32 nNew = pVm->nFilterBits ? pVm->nFilterBits : 1024;
		unsigned char *pNew;
		/* An index this large cannot be a real slot, and doubling toward it would
		 * wrap. Treat it exactly like a failed allocation. */
		if( nIdx >= (1u << 30) ){
			pVm->bFilterBitsOff = 1;
			return;
		}
		while( nNew <= nIdx ){
			nNew <<= 1;
		}
		pNew = (unsigned char *)SyMemBackendAlloc(&pVm->sAllocator,nNew >> 3);
		if( pNew == 0 ){
			/* This slot IS filtered and the bitmap cannot say so. It must not answer
			 * for anything else either, or the screens in front of it would skip a
			 * type check, a readonly refusal or a native write handler. */
			pVm->bFilterBitsOff = 1;
			return;
		}
		SyZero(pNew,nNew >> 3);
		if( pVm->pFilterBits ){
			SyMemcpy(pVm->pFilterBits,pNew,pVm->nFilterBits >> 3);
			SyMemBackendFree(&pVm->sAllocator,pVm->pFilterBits);
		}
		pVm->pFilterBits = pNew;
		pVm->nFilterBits = nNew;
	}
	pVm->pFilterBits[nIdx >> 3] |= (unsigned char)(1 << (nIdx & 7));
}
/*
 * Register a property slot with the store filter, and drop it again. These two
 * are the ONLY writers of pVm->hTypedSlot: the predicate that decides membership
 * lives here once (a declared type, a native write handler, or both), and the
 * handler COUNT that lets the mutation opcodes skip the table entirely is kept
 * beside it -- registering in one place and forgetting to drop in another is
 * exactly how a recycled memobj index would inherit a stale entry.
 *
 * They also keep the SLOT BITMAP the hot-path screens read (see pFilterBits): it
 * answers the membership question without hashing, and because it is written here
 * and nowhere else it cannot drift from the table it screens.
 */
PH7_PRIVATE sxi32 PH7_VmStoreFilterRegister(ph7_vm *pVm,VmClassAttr *pVmAttr)
{
	if( !PH7_ATTR_STORE_FILTERED(pVmAttr->pAttr) ){
		return SXRET_OK;
	}
	if( SyHashInsert(&pVm->hTypedSlot,(const void *)&pVmAttr->nIdx,sizeof(sxu32),pVmAttr) != SXRET_OK ){
		return SXERR_MEM;
	}
	VmFilterBitSet(&(*pVm),pVmAttr->nIdx);
	if( pVmAttr->pAttr->iFlags & PH7_CLASS_ATTR_NATIVE_SET ){
		pVm->nNativeSetSlot++;
	}
	return SXRET_OK;
}
PH7_PRIVATE void PH7_VmStoreFilterDrop(ph7_vm *pVm,ph7_class_attr *pAttr,sxu32 nIdx)
{
	if( pAttr == 0 || !PH7_ATTR_STORE_FILTERED(pAttr) ){
		return;
	}
	if( SyHashDeleteEntry(&pVm->hTypedSlot,(const void *)&nIdx,sizeof(sxu32),0) == SXRET_OK ){
		if( nIdx < pVm->nFilterBits ){
			pVm->pFilterBits[nIdx >> 3] &= (unsigned char)~(1 << (nIdx & 7));
		}
		if( (pAttr->iFlags & PH7_CLASS_ATTR_NATIVE_SET) && pVm->nNativeSetSlot > 0 ){
			pVm->nNativeSetSlot--;
		}
	}
}
PH7_PRIVATE sxi32 PH7_VmNativeSetSlot(ph7_vm *pVm,sxu32 nIdx,ph7_value *pValue)
{
	SyHashEntry *pSlot;
	VmClassAttr *pVmAttr;
	if( nIdx == SXU32_HIGH || pVm->nNativeSetSlot == 0 || !PH7_VM_STORE_FILTERED(pVm,nIdx) ){
		return SXRET_OK;
	}
	pSlot = SyHashGet(&pVm->hTypedSlot,(const void *)&nIdx,sizeof(sxu32));
	if( pSlot == 0 ){
		return SXRET_OK;
	}
	pVmAttr = (VmClassAttr *)pSlot->pUserData;
	if( pVmAttr->pAttr == 0 || (pVmAttr->pAttr->iFlags & PH7_CLASS_ATTR_NATIVE_SET) == 0 ){
		return SXRET_OK;
	}
	return VmRunNativeSet(pVm,pVmAttr,pValue);
}
static sxi32 VmEnforcePropertyTypeOnStoreBody(ph7_vm *pVm,sxu32 nIdx,ph7_value *pValue,int iStoreFlags);
/*
 * The typed-property store check, with the OBJECT held across it: coercing the
 * value can run user code (__toString), and that code can drop the last other
 * reference to the very object being written (`global $a; $a = null;`). php holds
 * it too, and when the hold turns out to be the last reference the object is
 * released and the store refused with "Object was released while assigning to
 * property C::$p".
 */
PH7_PRIVATE sxi32 VmEnforcePropertyTypeOnStore(ph7_vm *pVm,sxu32 nIdx,ph7_value *pValue,int iStoreFlags)
{
	ph7_class_instance *pHold = 0;
	ph7_class_attr *pHoldAttr = 0;
	sxi32 rc;
	if( PH7_VM_STORE_FILTERED(pVm,nIdx) ){
		SyHashEntry *pSlot = SyHashGet(&pVm->hTypedSlot,(const void *)&nIdx,sizeof(sxu32));
		VmClassAttr *pVmAttr = pSlot ? (VmClassAttr *)pSlot->pUserData : 0;
		if( pVmAttr && pVmAttr->pHolder && (pVmAttr->iState & VM_CLASS_ATTR_CLASSHELD) == 0
		 && (pValue->iFlags & MEMOBJ_OBJ) ){
			pHold = (ph7_class_instance *)pVmAttr->pHolder;
			pHoldAttr = pVmAttr->pAttr;
			pHold->iRef++;
		}
	}
	pVm->pReinitSpent = 0;
	rc = VmEnforcePropertyTypeOnStoreBody(pVm,nIdx,pValue,iStoreFlags);
	if( rc != SXRET_OK && pVm->pReinitSpent ){
		pVm->pReinitSpent->iState |= VM_CLASS_ATTR_REINIT;
	}
	pVm->pReinitSpent = 0;
	if( pHold ){
		if( pHold->iRef == 1 ){
			ph7_class *pDecl = pHoldAttr ? pHoldAttr->pDeclClass : 0;
			SyString sCls = pDecl ? pDecl->sDisp : pHold->pClass->sDisp;
			SyString sProp = pHoldAttr ? pHoldAttr->sName : sCls;
			SyBlob sMsg;
			PH7_ClassInstanceUnref(pHold);
			if( rc == PH7_ABORT || rc == PH7_EXCEPTION ){
				return rc;
			}
			SyBlobInit(&sMsg,&pVm->sAllocator);
			SyBlobFormat(&sMsg,"Object was released while assigning to property %z::$%z",&sCls,&sProp);
			return VmThrowBuiltinError(pVm,"Error",sizeof("Error")-1,&sMsg);
		}
		pHold->iRef--;
	}
	return rc;
}
/*
 * Binding typed property slot nIdx to the reference in slot nSrcIdx (php's
 * zend_verify_prop_assignable_by_ref_ex). A reference that already carries a
 * typed property's type cannot be coerced for a second one: a value of the
 * target's type binds, one the target's check would CONVERT is refused as
 * "Reference with value of type T held by property A::$a of type X is not
 * compatible with property B::$b of type Y", and anything else gets the plain
 * assignment refusal. Any other source is checked -- and coerced in place --
 * as an assignment would be.
 */
static sxi32 VmEnforcePropertyTypeOnRefBindAs(ph7_vm *pVm,VmClassAttr *pTgtAttr,sxu32 nSrcIdx,ph7_value *pValue);
PH7_PRIVATE sxi32 VmEnforcePropertyTypeOnRefBind(ph7_vm *pVm,VmClassAttr *pTgtAttr,sxu32 nSrcIdx,ph7_value *pValue)
{
	/* The slot the property names now may be a reference ANOTHER typed property
	 * registered (the property was bound into it before): the check is this
	 * property's, so it stands in for that entry while the check runs. */
	sxu32 nIdx = pTgtAttr->nIdx;
	SyHashEntry *pEntry = SyHashGet(&pVm->hTypedSlot,(const void *)&nIdx,sizeof(sxu32));
	void *pOwner = pEntry ? pEntry->pUserData : 0;
	sxi32 rc;
	if( pEntry && pOwner != (void *)pTgtAttr ){
		pEntry->pUserData = (void *)pTgtAttr;
	}
	rc = VmEnforcePropertyTypeOnRefBindAs(pVm,pTgtAttr,nSrcIdx,pValue);
	if( pEntry && pOwner != (void *)pTgtAttr ){
		pEntry = SyHashGet(&pVm->hTypedSlot,(const void *)&nIdx,sizeof(sxu32));
		if( pEntry && pEntry->pUserData == (void *)pTgtAttr ){
			pEntry->pUserData = pOwner;
		}
	}
	return rc;
}
static sxi32 VmEnforcePropertyTypeOnRefBindAs(ph7_vm *pVm,VmClassAttr *pTgtAttr,sxu32 nSrcIdx,ph7_value *pValue)
{
	SyHashEntry *pSlot;
	VmClassAttr *pSrcAttr;
	sxu32 nIdx = pTgtAttr->nIdx;
	ph7_value sTmp;
	sxi32 iState;
	sxi32 rc;
	if( nSrcIdx == SXU32_HIGH || !PH7_VM_STORE_FILTERED(pVm,nSrcIdx)
	 || !PH7_VM_STORE_FILTERED(pVm,nIdx) ){
		return VmEnforcePropertyTypeOnStore(pVm,nIdx,pValue,0);
	}
	pSlot = SyHashGet(&pVm->hTypedSlot,(const void *)&nSrcIdx,sizeof(sxu32));
	pSrcAttr = pSlot ? (VmClassAttr *)pSlot->pUserData : 0;
	if( pSrcAttr == 0 || pSrcAttr->pAttr == 0 || (pSrcAttr->pAttr->iFlags & PH7_CLASS_ATTR_TYPED) == 0
	 || pTgtAttr->pAttr == 0 || (pTgtAttr->pAttr->iFlags & PH7_CLASS_ATTR_TYPED) == 0 ){
		return VmEnforcePropertyTypeOnStore(pVm,nIdx,pValue,0);
	}
	iState = pTgtAttr->iState;
	PH7_MemObjInit(&(*pVm),&sTmp);
	PH7_MemObjStore(pValue,&sTmp);
	rc = VmEnforcePropertyTypeOnStore(pVm,nIdx,&sTmp,0);
	if( rc == SXRET_OK && (sTmp.iFlags & MEMOBJ_ALL) != (pValue->iFlags & MEMOBJ_ALL) ){
		ph7_class_attr *pA = pSrcAttr->pAttr, *pB = pTgtAttr->pAttr;
		ph7_class *pOwnA = PH7_VmMemberOwnerClass(pA->pDeclClass,PH7_VmAttrOwner(pSrcAttr));
		ph7_class *pOwnB = PH7_VmMemberOwnerClass(pB->pDeclClass,PH7_VmAttrOwner(pTgtAttr));
		char zTypeA[192], zTypeB[192], zGiven[128];
		const char *zTA = VmHintTextResolved(pVm,&pA->sTypeName,VmHintScopeDeclared(pA->pDeclClass),
			zTypeA,sizeof(zTypeA));
		const char *zTB = VmHintTextResolved(pVm,&pB->sTypeName,VmHintScopeDeclared(pB->pDeclClass),
			zTypeB,sizeof(zTypeB));
		/* php names the value's TYPE here (zend_zval_type_name): bool, not true */
		const char *zG = (pValue->iFlags & MEMOBJ_BOOL) ? "bool"
			: VmValueGivenName(pValue,zGiven,sizeof(zGiven));
		SyBlob sMsg;
		SyBlobInit(&sMsg,&pVm->sAllocator);
		SyBlobFormat(&sMsg,"Reference with value of type %s held by property %z::$%z of type %s "
			"is not compatible with property %z::$%z of type %s",zG,
			pOwnA ? &pOwnA->sDisp : &pA->sName,&pA->sName,zTA,
			pOwnB ? &pOwnB->sDisp : &pB->sName,&pB->sName,zTB);
		rc = VmThrowBuiltinError(pVm,"TypeError",sizeof("TypeError")-1,&sMsg);
	}
	PH7_MemObjRelease(&sTmp);
	if( rc != SXRET_OK ){
		/* nothing is bound: a property the check called initialized is not */
		pTgtAttr->iState = iState;
	}
	return rc;
}
static sxi32 VmEnforcePropertyTypeOnStoreBody(ph7_vm *pVm,sxu32 nIdx,ph7_value *pValue,int iStoreFlags)
{
	int bMagicGet = (iStoreFlags & VM_TYPED_STORE_MAGIC_GET) != 0;
	int bViaRef = bMagicGet ? 2 : (iStoreFlags & VM_TYPED_STORE_VIA_REF) != 0;
	int bCloneInit = (iStoreFlags & VM_TYPED_STORE_CLONE_INIT) != 0;
	SyHashEntry *pSlot;
	VmClassAttr *pVmAttr;
	ph7_class_attr *pAttr;
	ph7_class *pHintScope;
	char zGivenBuf[128];
	/* php decides a typed-property store by the strict_types mode of the file the
	 * ASSIGNMENT sits in — not the class's — which is what the executing
	 * instruction's own unit mode says (pVm->bCurStrict, published under the
	 * nLine != 0 gate so an engine-dispatched write keeps the calling file's). */
	int bStrict = pVm->bCurStrict ? 1 : 0;
	if( !PH7_VM_STORE_FILTERED(pVm,nIdx) ){
		return SXRET_OK; /* Not a filtered slot -- the common answer, and free */
	}
	pSlot = SyHashGet(&pVm->hTypedSlot,(const void *)&nIdx,sizeof(sxu32));
	if( pSlot == 0 ){
		return SXRET_OK; /* Not a typed slot */
	}
	pVmAttr = (VmClassAttr *)pSlot->pUserData;
	pAttr = pVmAttr->pAttr;
	if( pAttr == 0 ){
		return SXRET_OK;
	}
	if( bMagicGet && (pAttr->iFlags & PH7_CLASS_ATTR_TYPED) == 0 ){
		return SXRET_OK;
	}
	if( bMagicGet ){
		/* (no write: the readonly, set-scope and write-handler rules do not apply) */
		pHintScope = VmHintScopeClass(pVm,pAttr->pDeclClass,PH7_VmAttrOwner(pVmAttr));
		goto TypeOnly;
	}
	if( pAttr->iFlags & PH7_CLASS_ATTR_NATIVE_NOWRITE ){
		/* php's write_property handler for this class refuses outright, and its
		 * sentence is the readonly one -- without the readonly FLAG, which is why
		 * Reflection still reports isReadOnly() false for DatePeriod's seven. The
		 * C bodies that fill them write the slot directly and never come here. */
		return VmThrowNativeNoWrite(pVm,PH7_VmAttrOwner(pVmAttr),pAttr);
	}
	if( pAttr->iFlags & PH7_CLASS_ATTR_NATIVE_SET ){
		sxi32 rcNat = VmRunNativeSet(pVm,pVmAttr,pValue);
		if( rcNat != SXRET_OK ){
			return rcNat;
		}
	}
	if( (pAttr->iFlags & PH7_CLASS_ATTR_TYPED) == 0 ){
		return SXRET_OK;
	}
	/* `self`/`parent` in the declared type resolve against the class that DECLARED
	 * the property (a trait's members count as the composing class), not the
	 * instance's runtime class — see VmHintScopeClass. */
	pHintScope = VmHintScopeClass(pVm,pAttr->pDeclClass,PH7_VmAttrOwner(pVmAttr));
	/* readonly enforcement (PHP 8.1), checked before type coercion. A readonly
	 * property may be written exactly once and only from within the declaring
	 * class scope (its set-scope is protected). */
	if( pAttr->iFlags & PH7_CLASS_ATTR_READONLY ){
		/* A readonly property is always typed and default-less, so it starts
		 * VM_CLASS_ATTR_UNINIT and that flag is cleared only by a *successful*
		 * write below — making it the write-once latch (a type-rejected write
		 * leaves it set, so a later valid initialization still works). */
		if( (pVmAttr->iState & VM_CLASS_ATTR_UNINIT) == 0 ){
			/* Already initialized: any further write is forbidden, any scope —
			 * checked BEFORE the set-visibility scope, matching php's order.
			 * Exceptions that fall through to the set-scope check below:
			 *   - PHP 8.5 clone($o,[...]) with-updates (bCloneInit), and
			 *   - PHP 8.3 __clone(): the object under clone (the executing $this,
			 *     flagged VM_INSTANCE_CLONING) may re-initialize its readonly props. */
			VmFrame *pCloneFr = pVm->pFrame ? VmSkipExceptionFrames(pVm->pFrame) : 0;
			/* clone-with's update and a __clone() write share the ONE
			 * re-initialization each property gets: a set hook that wrote the
			 * property first has spent it, and the update is then refused */
			if( !((bCloneInit || (pCloneFr && pCloneFr->pThis
				    && (pCloneFr->pThis->iFlags & VM_INSTANCE_CLONING)))
				&& (pVmAttr->iState & VM_CLASS_ATTR_REINIT)) ){
				return VmThrowReadonlyError(pVm,PH7_VmAttrOwner(pVmAttr),pAttr,1);
			}
			/* ...once: the re-initialization is spent -- by a write that lands
			 * (the caller gives it back when this one is refused) */
			pVmAttr->iState &= ~VM_CLASS_ATTR_REINIT;
			pVm->pReinitSpent = pVmAttr;
		}
	}
	if( pAttr->iFlags & (PH7_CLASS_ATTR_PRIVATE_SET|PH7_CLASS_ATTR_PROTECTED_SET) ){
		/* Asymmetric set-visibility (PHP 8.4): EVERY write is scope-checked.
		 * An explicit set-visibility replaces readonly's implicit protected(set). */
		sxi32 rcVis = VmCheckSetVisibility(pVm,PH7_VmAttrOwner(pVmAttr),pAttr);
		if( rcVis != SXRET_OK ){
			return rcVis;
		}
	}else if( (pAttr->iFlags & (PH7_CLASS_ATTR_READONLY|PH7_CLASS_ATTR_PUBLIC_SET)) == PH7_CLASS_ATTR_READONLY ){
		/* First write (or a clone re-init) must come from within the declaring
		 * class scope (readonly's set-scope is protected — a subclass may set).
		 * An explicit public(set) is no such scope: php drops it as equal to the
		 * public read side, and the first write may come from anywhere. */
		ph7_class *pDecl = PH7_VmMemberOwnerClass(pAttr->pDeclClass,PH7_VmAttrOwner(pVmAttr));
		ph7_class *pActive = PH7_VmCallerScope(pVm);
		/* A readonly property imported from a TRAIT is, per php, declared in the
		 * USING class (traits are flattened in). The trait is not in any instanceof
		 * hierarchy, so use the composing class (PH7_VmAttrOwner(pVmAttr)) as the set-scope. */
		if( pDecl && (pDecl->iFlags & PH7_CLASS_TRAIT) && PH7_VmAttrOwner(pVmAttr) ){
			pDecl = PH7_VmAttrOwner(pVmAttr);
		}
		if( pActive == 0 || pDecl == 0
		 || (!PH7_VmInstanceOf(pActive,pDecl) && !PH7_VmInstanceOf(pDecl,pActive)) ){
			/* (php's protected check runs both ways up the hierarchy: an ANCESTOR
			 * may initialize a property a child declares, a sibling may not) */
			return VmThrowReadonlyError(pVm,PH7_VmAttrOwner(pVmAttr),pAttr,0);
		}
	}
TypeOnly:
	/* Union type: dispatch to the shared coercion helper, under the mode of the
	 * file the ASSIGNMENT is written in — php applies strict_types to a typed
	 * property store exactly as to an argument (`$o->u = 1.5` on an `int|string`
	 * is its TypeError there), which this used to deny outright. */
	if( pAttr->iFlags & PH7_CLASS_ATTR_UNION ){
		sxi32 nBrcCast = pVm->nBoundaryRc;
		const void *pResCast = (const void *)pVm->pResumeFrame;
		sxi32 rc = VmCoerceToUnion(pVm, pValue, &pAttr->aUnionAlts,
			(pAttr->iFlags & PH7_CLASS_ATTR_NULLABLE) ? 1 : 0,
			bStrict,pHintScope);
		if( rc != SXRET_OK && PH7_VmClassLookupRaised(pVm,nBrcCast,pResCast) ){
			return PH7_EXCEPTION;   /* (the string member's __toString() threw) */
		}
		if( rc == SXRET_OK ){
			pVmAttr->iState &= ~(VM_CLASS_ATTR_UNINIT|VM_CLASS_ATTR_TYPE_DEFER);
			return SXRET_OK;
		}
		if( pValue->iFlags & MEMOBJ_OBJ ){
			char zBuf[128];
			return VmThrowPropertyTypeError(pVm,pVmAttr,
				VmFormatValueClassName(pValue,zBuf,sizeof(zBuf)),bViaRef);
		}
		return VmThrowPropertyTypeError(pVm,pVmAttr,
			VmValueGivenName(pValue,zGivenBuf,sizeof(zGivenBuf)),bViaRef);
	}
	/* NULL handling: allowed if the type is nullable, or is `mixed` (which
	 * includes null). */
	if( pValue->iFlags & MEMOBJ_NULL ){
		if( (pAttr->iFlags & PH7_CLASS_ATTR_NULLABLE)
		 || (pAttr->nType == SXU32_HIGH && pAttr->sClass.nByte == 5
		     && SyStrnicmp(pAttr->sClass.zString,"mixed",5) == 0) ){
			pVmAttr->iState &= ~(VM_CLASS_ATTR_UNINIT|VM_CLASS_ATTR_TYPE_DEFER);
			return SXRET_OK;
		}
		return VmThrowPropertyTypeError(pVm,pVmAttr,"null",bViaRef);
	}
	/* standalone `null` property type (PHP 8.2): a null value was already
	 * accepted by the nullable check above, so any non-null value here is a
	 * type error. */
	if( pAttr->nType == MEMOBJ_NULL ){
		return VmThrowPropertyTypeError(pVm,pVmAttr,
			VmValueGivenName(pValue,zGivenBuf,sizeof(zGivenBuf)),bViaRef);
	}
	/* Bare 'object' type hint: accept any class instance, reject non-objects.
	 * Must be checked before the generic scalar branch since MEMOBJ_OBJ is
	 * otherwise treated as "scalar, not array" and would be rejected. */
	if( pAttr->nType == MEMOBJ_OBJ ){
		if( pValue->iFlags & MEMOBJ_OBJ ){
			pVmAttr->iState &= ~(VM_CLASS_ATTR_UNINIT|VM_CLASS_ATTR_TYPE_DEFER);
			return SXRET_OK;
		}
		return VmThrowPropertyTypeError(pVm,pVmAttr,
			VmValueGivenName(pValue,zGivenBuf,sizeof(zGivenBuf)),bViaRef);
	}
	/* Pseudo-types stored as class-name atoms: `iterable` (array|Traversable),
	 * `true`/`false` (matching bool), `mixed` (any value — its null case is
	 * handled by the nullable check above). Checked by value before the generic
	 * class-instanceof branch, which would resolve no such class and then
	 * wrongly accept any object / reject arrays. */
	if( pAttr->nType == SXU32_HIGH ){
		int rcPseudo = VmCheckPseudoType(pVm, pValue, &pAttr->sClass);
		if( rcPseudo == 1 ){
			pVmAttr->iState &= ~(VM_CLASS_ATTR_UNINIT|VM_CLASS_ATTR_TYPE_DEFER);
			return SXRET_OK;
		}
		if( rcPseudo == 0 ){
			return VmThrowPropertyTypeError(pVm,pVmAttr,
				VmValueGivenName(pValue,zGivenBuf,sizeof(zGivenBuf)),bViaRef);
		}
		/* rcPseudo == -1: real class — fall through to the instanceof branch. */
	}
	if( pAttr->nType == SXU32_HIGH ){
		/* Class / interface type. Resolve self/parent relative to the DECLARING
		 * class (pHintScope), not the instance's runtime class. */
		ph7_class *pExpected = 0;
		if( !VmClassHintMatches(pVm,&pAttr->sClass,pHintScope,pValue,&pExpected) ){
			char zBuf[128];
			return VmThrowPropertyTypeError(pVm,pVmAttr,
				(pValue->iFlags & MEMOBJ_OBJ)
					? VmFormatValueClassName(pValue,zBuf,sizeof(zBuf))
					: VmValueGivenName(pValue,zGivenBuf,sizeof(zGivenBuf)),bViaRef);
		}
		pVmAttr->iState &= ~(VM_CLASS_ATTR_UNINIT|VM_CLASS_ATTR_TYPE_DEFER);
		return SXRET_OK;
	}
	/* Scalar type, strict mode: no coercion at all, and the one widening is
	 * int -> float. The flag test the weak path below uses cannot answer this on
	 * its own — an integer-valued real carries MEMOBJ_INT as a cached
	 * representation, so `$o->i = 5.0` would read as a match — hence the value's
	 * own type is asked in ph7_type_name()'s order, float before int. */
	if( bStrict ){
		int bOk;
		if( ph7_value_is_bool(pValue) ){
			bOk = (pAttr->nType == MEMOBJ_BOOL);
		}else if( ph7_value_is_float(pValue) ){
			bOk = (pAttr->nType == MEMOBJ_REAL);
		}else if( ph7_value_is_int(pValue) ){
			bOk = (pAttr->nType == MEMOBJ_INT || pAttr->nType == MEMOBJ_REAL);
		}else if( ph7_value_is_string(pValue) ){
			bOk = (pAttr->nType == MEMOBJ_STRING);
		}else{
			/* array / resource / an object against a scalar type: no coercion in
			 * either mode, so the flag test is the whole answer (an object never
			 * carries the target's flag, and __toString is a coercion strict mode
			 * does not perform). */
			bOk = ((pValue->iFlags & pAttr->nType) != 0) && !(pValue->iFlags & MEMOBJ_OBJ);
		}
		if( !bOk ){
			char zObjBuf[128];
			return VmThrowPropertyTypeError(pVm,pVmAttr,
				(pValue->iFlags & MEMOBJ_OBJ)
					? VmFormatValueClassName(pValue,zObjBuf,sizeof(zObjBuf))
					: VmValueGivenName(pValue,zGivenBuf,sizeof(zGivenBuf)),bViaRef);
		}
		if( pAttr->nType == MEMOBJ_REAL && !ph7_value_is_float(pValue) ){
			PH7_MemObjToReal(pValue); /* the int -> float widening */
		}else{
			VmMaterializeIntTyped(pValue,pAttr->nType);
		}
		pVmAttr->iState &= ~(VM_CLASS_ATTR_UNINIT|VM_CLASS_ATTR_TYPE_DEFER);
		return SXRET_OK;
	}
	/* Scalar type. PHP 7.4 weak mode: attempt coercion using the same cast
	 * helpers used by function-argument hints. Reject object→scalar, EXCEPT an
	 * object with __toString() stored into a `string` property — php coerces it
	 * via __toString, so fall through to the string cast below. */
	if( pValue->iFlags & MEMOBJ_OBJ ){
		ph7_class_instance *pInst = (ph7_class_instance *)pValue->x.pOther;
		if( !(pAttr->nType == MEMOBJ_STRING && pInst && pInst->pClass
		      && PH7_ClassExtractMethod(pInst->pClass,"__toString",sizeof("__toString")-1)) ){
			char zBuf[128];
			return VmThrowPropertyTypeError(pVm,pVmAttr,
				VmFormatValueClassName(pValue,zBuf,sizeof(zBuf)),bViaRef);
		}
	}
	/* A resource never coerces into a scalar slot (VmEnforceScalarType). */
	if( pValue->iFlags & MEMOBJ_RES ){
		return VmThrowPropertyTypeError(pVm,pVmAttr,"resource",bViaRef);
	}
	/* An `int` slot takes the same lossy refusal a typed PARAMETER and a return
	 * take (VmCoerceScalarWeak's own rule, the scope policy) -- and it had none of it, so this
	 * one weak path was storing a number the script never wrote: `$o->i = 1.9`
	 * stored 1 in silence, `$o->i = 1e20` stored PHP_INT_MIN, and
	 * `$o->i = "99999999999999999999"` stored PHP_INT_MAX. php refuses the last
	 * two outright (`Cannot assign float to property C::$i of type int`) and
	 * deprecates the first; PHL refuses all three, with the message the other two
	 * write-sites already use. Asked before the cast branches below, so a value
	 * that arrives carrying a cached int representation is asked too. */
	if( pAttr->nType == MEMOBJ_INT && VmValueIsLossyToInt(pValue) ){
		return VmThrowPropertyTypeError(pVm,pVmAttr,
			VmValueGivenName(pValue,zGivenBuf,sizeof(zGivenBuf)),bViaRef);
	}
	if( (pValue->iFlags & pAttr->nType) == 0 ){
		ProcMemObjCast xCast = PH7_MemObjCastMethod(pAttr->nType);
		if( xCast ){
			/* Reject array<->scalar coercion to match PHP strictness */
			if( pAttr->nType == MEMOBJ_HASHMAP && (pValue->iFlags & MEMOBJ_HASHMAP) == 0 ){
				return VmThrowPropertyTypeError(pVm,pVmAttr,
					VmValueGivenName(pValue,zGivenBuf,sizeof(zGivenBuf)),bViaRef);
			}
			if( pAttr->nType != MEMOBJ_HASHMAP && (pValue->iFlags & MEMOBJ_HASHMAP) ){
				return VmThrowPropertyTypeError(pVm,pVmAttr,
					VmValueGivenName(pValue,zGivenBuf,sizeof(zGivenBuf)),bViaRef);
			}
			/* PHP weak mode: reject string->int/float unless the string is
			 * strictly numeric. Silent coercion of "abc" or "43x" to 0/43
			 * would hide bugs and diverges from PHP's TypeError. */
			if( (pAttr->nType == MEMOBJ_INT || pAttr->nType == MEMOBJ_REAL)
			 && (pValue->iFlags & MEMOBJ_STRING)
			 && !PH7_MemObjStringIsNumeric(pValue) ){
				return VmThrowPropertyTypeError(pVm,pVmAttr,"string",bViaRef);
			}
			{
				/* A __toString() that throws leaves the object as it was: the
				 * store is abandoned, never made with the uncoerced value */
				sxi32 nBrcCast = pVm->nBoundaryRc;
				const void *pResCast = (const void *)pVm->pResumeFrame;
				xCast(pValue);
				if( PH7_VmClassLookupRaised(pVm,nBrcCast,pResCast) ){
					return PH7_EXCEPTION;
				}
			}
		}
	}else{
		/* Mask matched — an int property accepting a whole-real must
		 * materialize it as a genuine int (php: $o->i = 1.0 stores int(1)). */
		VmMaterializeIntTyped(pValue,pAttr->nType);
	}
	pVmAttr->iState &= ~VM_CLASS_ATTR_UNINIT;
	return SXRET_OK;
}
/*
 * Apply ONE property update from a PHP 8.5 clone($obj, [ 'name' => value, ... ])
 * to the freshly-produced clone. The write happens in the caller's scope, so:
 *   - visibility is enforced (a private/protected property is only writable from
 *     a scope that could normally reach it — else a catchable Error),
 *   - a readonly property may be RE-initialized here (bCloneInit) provided the
 *     caller's scope could set it (else the readonly set-scope Error),
 *   - typed properties are coerced/validated exactly as a normal store, and
 *   - an unknown name creates a dynamic property where the class allows one
 *     (stdClass, #[AllowDynamicProperties]); elsewhere it is the scope policy's
 *     refusal of php's deprecated creation.
 * Returns SXRET_OK, or PH7_EXCEPTION/PH7_ABORT (already thrown) on failure.
 */
PH7_PRIVATE sxi32 VmCloneApplyUpdate(ph7_vm *pVm,ph7_class_instance *pClone,
	const char *zName,sxu32 nName,ph7_value *pValue)
{
	ph7_class *pClass = pClone->pClass;
	SyHashEntry *pEntry;
	VmClassAttr *pVmAttr;
	ph7_class_attr *pAttr;
	ph7_value *pSlot;
	sxi32 rc;
	/* the slot the CALLING scope means: a parent's private is keyed under its own
	 * mangled name, and is what `clone($this, ['c' => ...])` from that parent writes */
	pEntry = (nName > 0) ? PH7_ClassInstanceScopedAttrEntry(pVm,pClone,zName,nName,
		SyHashKey(&pClone->hAttr,(const void *)zName,nName)) : 0;
	if( pEntry == 0 ){
		/* Unknown property: php creates a dynamic property -- deprecated on a class
		 * without #[AllowDynamicProperties], which the scope policy refuses here as
		 * it does at every other door (`$o->p = v`), and php's Error on a readonly
		 * class. */
		if( (pClass->iFlags & PH7_CLASS_READONLY) || !VmClassAllowsDynamicProps(pVm,pClass) ){
			SyBlob sMsg;
			SyBlobInit(&sMsg,&pVm->sAllocator);
			SyBlobFormat(&sMsg,"Cannot create dynamic property %z::$%.*s",&pClass->sDisp,(int)nName,zName);
			return VmThrowBuiltinError(pVm,"Error",sizeof("Error")-1,&sMsg);
		}
		pSlot = PH7_VmCreateDynamicAttr(pVm,pClone,zName,nName,0);
		if( pSlot == 0 ){
			return PH7_VmMemoryError(pVm);
		}
		PH7_MemObjStore(pValue,pSlot);
		return SXRET_OK;
	}
	pVmAttr = (VmClassAttr *)pEntry->pUserData;
	pAttr = pVmAttr->pAttr;
	/* Static / class-constant "properties" are not per-instance state. */
	if( pAttr->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT) ){
		SyBlob sMsg;
		SyBlobInit(&sMsg,&pVm->sAllocator);
		SyBlobFormat(&sMsg,"Cannot update static property %z::$%z via clone()",
			&pClass->sDisp,&pAttr->sName);
		return VmThrowBuiltinError(pVm,"Error",sizeof("Error")-1,&sMsg);
	}
	/* Visibility: enforced against the current (calling) frame's scope. A public
	 * readonly property passes here and is handled by the readonly set-scope check
	 * inside VmEnforcePropertyTypeOnStore below. */
	if( !PH7_VmClassMemberAccess(pVm,pClass,&pAttr->sName,pAttr->iProtection,FALSE) ){
		const char *zProt = (pAttr->iProtection == PH7_CLASS_PROT_PRIVATE) ? "private" : "protected";
		ph7_class *pOwner = PH7_VmMemberOwnerClass(pAttr->pDeclClass,PH7_VmAttrOwner(pVmAttr));
		SyBlob sMsg;
		SyBlobInit(&sMsg,&pVm->sAllocator);
		SyBlobFormat(&sMsg,"Cannot access %s property %z::$%z",zProt,&pOwner->sDisp,&pAttr->sName);
		return VmThrowBuiltinError(pVm,"Error",sizeof("Error")-1,&sMsg);
	}
	/* A hooked property is written as an assignment writes it: through its set hook
	 * (which stores to the backing slot itself), or php's read-only Error for a
	 * virtual one without. */
	if( pAttr->iFlags & (PH7_CLASS_ATTR_HOOK_SET|PH7_CLASS_ATTR_HOOK_VIRTUAL) ){
		rc = VmHookSetForCloneWith(pVm,pClone,pAttr,pValue);
		if( rc != SXERR_NOTFOUND ){
			return rc == PH7_EXCEPTION || rc == PH7_ABORT ? rc : SXRET_OK;
		}
	}
	/* Typed + readonly (clone re-init) enforcement — may coerce pValue in place. */
	rc = VmEnforcePropertyTypeOnStore(pVm,pVmAttr->nIdx,pValue,VM_TYPED_STORE_CLONE_INIT);
	if( rc != SXRET_OK ){
		return rc;
	}
	/* Commit the (possibly coerced) value into the property slot. */
	pSlot = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pVmAttr->nIdx);
	if( pSlot ){
		PH7_MemObjStore(pValue,pSlot);
	}
	return SXRET_OK;
}
/*
 * Raise the non-catchable fatal PHP emits when a typed class constant is given
 * a value incompatible with its declared type. Mirrors PH7_VmMemoryError: it
 * prints the diagnostic, sets a nonzero exit status, requests a clean halt and
 * returns PH7_ABORT (so the caller unwinds and shutdown callbacks still run).
 */
static sxi32 VmConstantTypeError(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr,ph7_value *pValue,int bLazy)
{
	ph7_class *pOwner = PH7_VmMemberOwnerClass(pAttr->pDeclClass,pClass);
	char zBuf[128],zType[192];
	const char *zGiven;
	const char *zTypeText = VmHintTextResolved(pVm,&pAttr->sTypeName,
		VmHintScopeDeclared(pAttr->pDeclClass),zType,sizeof(zType));
	if( pValue->iFlags & MEMOBJ_OBJ ){
		zGiven = VmFormatValueClassName(pValue,zBuf,sizeof(zBuf));
	}else{
		zGiven = ph7_type_name(pValue);
	}
	if( bLazy ){
		/* The value only materialized at the first ACCESS, because the initializer
		 * could not be evaluated at the declaration (it named a constant that did
		 * not exist yet). php reports THAT with its own wording and its own kind:
		 * a CATCHABLE `TypeError: Cannot assign string to class constant C::K of
		 * type int`, raised at the access site — not the declaration-time fatal
		 * below. The caller leaves the slot unmaterialized, so every later access
		 * re-evaluates and re-raises, as php's does. */
		SyBlob sMsg;
		SyBlobInit(&sMsg,&pVm->sAllocator);
		SyBlobFormat(&sMsg,"Cannot assign %s to class constant %z::%z of type %s",
			zGiven,&pOwner->sDisp,&pAttr->sName,zTypeText);
		return VmThrowBuiltinError(pVm,"TypeError",sizeof("TypeError")-1,&sMsg);
	}
	/* A class is normally mounted during the compile/VmMakeReady phase, where the
	 * code-generator's error consumer is active but the host VM output consumer is
	 * not yet installed — so the diagnostic is routed through PH7_GenCompileError,
	 * matching the other compile-time fatals ("PHP Fatal error:  ... in F on line N").
	 * A class declared at runtime inside plain eval() reaches here with the codegen
	 * consumer cleared (VmEvalChunk nulls it); fall back to the VM output consumer
	 * so the fatal is still reported rather than the program halting silently. */
	if( pVm->sCodeGen.xErr ){
		PH7_GenCompileError(&pVm->sCodeGen,E_ERROR,pAttr->nLine,
			"Cannot use %s as value for class constant %z::%z of type %s",
			zGiven,&pOwner->sDisp,&pAttr->sName,zTypeText);
	}else{
		VmErrorFormat(&(*pVm),PH7_CTX_ERR,
			"Cannot use %s as value for class constant %z::%z of type %s",
			zGiven,&pOwner->sDisp,&pAttr->sName,zTypeText);
	}
	PH7_VmFatalHalt(pVm);
	return SXERR_ABORT;
}
/*
 * Enforce a typed class constant's value against its declared type (PHP 8.3).
 * Unlike typed properties (weak mode), constants are checked strictly: the only
 * implicit coercion allowed is int -> float widening (so `const float X = 1` is
 * accepted but `const int X = "5"` is not), matching PHP. On entry pValue holds
 * the computed constant value (it may be widened in place). Returns SXRET_OK on
 * accept, or PH7_ABORT after raising the non-catchable fatal on mismatch.
 */
PH7_PRIVATE sxi32 VmEnforceConstantType(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr,ph7_value *pValue,int bLazy)
{
	int bNullable = (pAttr->iFlags & PH7_CLASS_ATTR_NULLABLE) ? 1 : 0;
	/* NULL value: allowed only for nullable, standalone `null`, or `mixed`. */
	if( pValue->iFlags & MEMOBJ_NULL ){
		if( bNullable || pAttr->nType == MEMOBJ_NULL ){
			return SXRET_OK;
		}
		if( pAttr->nType == SXU32_HIGH && pAttr->sClass.nByte == 5
			&& SyStrnicmp(pAttr->sClass.zString,"mixed",5) == 0 ){
			return SXRET_OK;
		}
		return VmConstantTypeError(&(*pVm),pClass,pAttr,pValue,bLazy);
	}
	/* Union type: reuse the shared coercion helper in strict mode. */
	if( pAttr->iFlags & PH7_CLASS_ATTR_UNION ){
		/* a `static` arm is the class the constant is evaluated for, which no
		 * frame names while a constant expression runs (see the lone `static`
		 * branch below) */
		if( pClass != 0 && (pValue->iFlags & MEMOBJ_OBJ)
		 && PH7_VmInstanceOf(((ph7_class_instance *)pValue->x.pOther)->pClass,pClass) ){
			ph7_type_alt *aAlts = (ph7_type_alt *)SySetBasePtr(&pAttr->aUnionAlts);
			sxu32 i;
			for( i = 0; i < SySetUsed(&pAttr->aUnionAlts); i++ ){
				if( aAlts[i].nType == SXU32_HIGH && aAlts[i].sClass.nByte == 6
				 && SyStrnicmp(aAlts[i].sClass.zString,"static",6) == 0 ){
					return SXRET_OK;
				}
			}
		}
		if( VmCoerceToUnion(&(*pVm),pValue,&pAttr->aUnionAlts,bNullable,1 /* strict */,
			VmHintScopeClass(pVm,pAttr->pDeclClass,pClass)) == SXRET_OK ){
			return SXRET_OK;
		}
		return VmConstantTypeError(&(*pVm),pClass,pAttr,pValue,bLazy);
	}
	/* standalone `null` type: a non-null value is a mismatch. */
	if( pAttr->nType == MEMOBJ_NULL ){
		return VmConstantTypeError(&(*pVm),pClass,pAttr,pValue,bLazy);
	}
	/* Bare `object` type: any class instance, nothing else. */
	if( pAttr->nType == MEMOBJ_OBJ ){
		if( pValue->iFlags & MEMOBJ_OBJ ){
			return SXRET_OK;
		}
		return VmConstantTypeError(&(*pVm),pClass,pAttr,pValue,bLazy);
	}
	/* Class-name atom: pseudo-types (mixed/true/false/iterable) by value, else
	 * a real class/interface verified by instanceof. */
	if( pAttr->nType == SXU32_HIGH ){
		int rcPseudo = VmCheckPseudoType(&(*pVm),pValue,&pAttr->sClass);
		if( rcPseudo == 1 ){
			return SXRET_OK;
		}
		if( rcPseudo == 0 ){
			return VmConstantTypeError(&(*pVm),pClass,pAttr,pValue,bLazy);
		}
		/* rcPseudo == -1: a real class/interface type. A class constant's
		 * self/parent resolve against the declaring class. */
		{
			ph7_class *pExpected = 0;
			if( pAttr->sClass.nByte == 6 && SyStrnicmp(pAttr->sClass.zString,"static",6) == 0
			 && pClass != 0 ){
				/* a class constant's `static` is the class it is evaluated for */
				if( (pValue->iFlags & MEMOBJ_OBJ) == 0
				 || !PH7_VmInstanceOf(((ph7_class_instance *)pValue->x.pOther)->pClass,pClass) ){
					return VmConstantTypeError(&(*pVm),pClass,pAttr,pValue,bLazy);
				}
				return SXRET_OK;
			}
			if( !VmClassHintMatches(pVm,&pAttr->sClass,
				VmHintScopeClass(pVm,pAttr->pDeclClass,pClass),pValue,&pExpected) ){
				return VmConstantTypeError(&(*pVm),pClass,pAttr,pValue,bLazy);
			}
		}
		return SXRET_OK;
	}
	/* Scalar type, strict: an exact flag match, or the single int -> float
	 * implicit widening. Everything else is a type error.
	 *
	 * Known lenient divergence: PHL's number model leaves a whole-valued real
	 * flagged MEMOBJ_REAL|MEMOBJ_INT, so a computed whole-real (e.g. `1.0 + 0.0`,
	 * or the evenly-dividing `4/2` — `/` always yields a real) satisfies a `: int`
	 * constant here. PHP accepts `const int X = 4/2` (its `/` yields a genuine int)
	 * but rejects `const int X = 1.0 + 0.0`; PHL cannot tell them apart by flag, so
	 * it accepts both rather than rejecting the valid `4/2`. The common bare-literal
	 * case `const int X = 1.0` is caught earlier, at definition time, by the
	 * syntactic check in GenStateCompileClassConstant (compile.c) — the literal
	 * shape is the only reliable signal. A fractional real (`1.5`, MEMOBJ_REAL only)
	 * carries no MEMOBJ_INT and is correctly rejected here. Tightening the computed
	 * residual needs PHL's float-identity/division model, which is out of scope. */
	if( pValue->iFlags & pAttr->nType ){
		VmMaterializeIntTyped(pValue,pAttr->nType);
		return SXRET_OK;
	}
	if( pAttr->nType == MEMOBJ_REAL && (pValue->iFlags & MEMOBJ_INT) ){
		PH7_MemObjToReal(pValue);
		return SXRET_OK;
	}
	return VmConstantTypeError(&(*pVm),pClass,pAttr,pValue,bLazy);
}
/*
 * php's CATCHABLE TypeError for a typed property DEFAULT whose computed value
 * does not match the declared type: "Cannot assign <kind> to property
 * C::$p of type T". Same value-kind naming as the constant fatal above.
 * Returns PH7_ABORT or PH7_EXCEPTION (VmThrowBuiltinError's protocol).
 */
static sxi32 VmDefaultPropertyTypeError(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr,ph7_value *pValue)
{
	ph7_class *pOwner = PH7_VmMemberOwnerClass(pAttr->pDeclClass,pClass);
	const char *zGiven;
	char zBuf[128],zType[192];
	const char *zTypeText = VmHintTextResolved(pVm,&pAttr->sTypeName,
		VmHintScopeDeclared(pAttr->pDeclClass),zType,sizeof(zType));
	SyBlob sMsg;
	if( pValue->iFlags & MEMOBJ_OBJ ){
		zGiven = VmFormatValueClassName(pValue,zBuf,sizeof(zBuf));
	}else{
		zGiven = ph7_type_name(pValue);
	}
	SyBlobInit(&sMsg,&pVm->sAllocator);
	SyBlobFormat(&sMsg,"Cannot assign %s to property %z::$%z of type %s",
		zGiven,&pOwner->sDisp,&pAttr->sName,zTypeText);
	return VmThrowBuiltinError(pVm,"TypeError",sizeof("TypeError")-1,&sMsg);
}
/*
 * Enforce a typed INSTANCE property's computed DEFAULT value against its
 * declared type at instantiation time. php applies the typed-CONSTANT rule
 * here, not the weak store rule: the only implicit coercion is int -> float
 * widening — `public int $p = "5"` is a TypeError even in weak mode — but
 * unlike a typed constant the failure is a CATCHABLE TypeError raised when
 * the default is materialized (at `new`), php-exact since PHL evaluates
 * instance defaults per-instantiation. Matching structure of
 * VmEnforceConstantType above; only the throw differs (catchable, property
 * wording). The whole-real dual-flag leniency applies here too (php rejects
 * `public int $p = FLC` with FLC = 2.0; PHL cannot tell FLC's shape from a
 * php-int-producing builtin, so it accepts-and-materializes — recorded).
 * Returns SXRET_OK, or PH7_ABORT/PH7_EXCEPTION after throwing.
 */
/*
 * The CHECK core of typed-default enforcement: validate (and possibly coerce
 * in place — int -> float widening, whole-real materialization) a computed
 * DEFAULT value against the property's declared type using the typed-CONSTANT
 * rule. Returns SXRET_OK on accept or SXERR_INVALID on mismatch WITHOUT
 * throwing, so the static-property mount path can defer the failure (php
 * evaluates static defaults lazily — see VM_CLASS_ATTR_TYPE_DEFER) while the
 * instance path throws immediately via the wrapper below.
 */
PH7_PRIVATE sxi32 VmCheckTypedDefault(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr,ph7_value *pValue)
{
	int bNullable = (pAttr->iFlags & PH7_CLASS_ATTR_NULLABLE) ? 1 : 0;
	if( pValue->iFlags & MEMOBJ_NULL ){
		if( bNullable || pAttr->nType == MEMOBJ_NULL ){
			return SXRET_OK;
		}
		if( pAttr->nType == SXU32_HIGH && pAttr->sClass.nByte == 5
			&& SyStrnicmp(pAttr->sClass.zString,"mixed",5) == 0 ){
			return SXRET_OK;
		}
		return SXERR_INVALID;
	}
	if( pAttr->iFlags & PH7_CLASS_ATTR_UNION ){
		if( VmCoerceToUnion(&(*pVm),pValue,&pAttr->aUnionAlts,bNullable,1 /* strict */,
			VmHintScopeClass(pVm,pAttr->pDeclClass,pClass)) == SXRET_OK ){
			return SXRET_OK;
		}
		return SXERR_INVALID;
	}
	if( pAttr->nType == MEMOBJ_NULL ){
		return SXERR_INVALID;
	}
	if( pAttr->nType == MEMOBJ_OBJ ){
		if( pValue->iFlags & MEMOBJ_OBJ ){
			return SXRET_OK;
		}
		return SXERR_INVALID;
	}
	if( pAttr->nType == SXU32_HIGH ){
		int rcPseudo = VmCheckPseudoType(&(*pVm),pValue,&pAttr->sClass);
		if( rcPseudo == 1 ){
			return SXRET_OK;
		}
		if( rcPseudo == 0 ){
			return SXERR_INVALID;
		}
		{
			/* self/parent in the hint resolve against the declaring class. */
			ph7_class *pExpected = 0;
			if( !VmClassHintMatches(pVm,&pAttr->sClass,
				VmHintScopeClass(pVm,pAttr->pDeclClass,pClass),pValue,&pExpected) ){
				return SXERR_INVALID;
			}
		}
		return SXRET_OK;
	}
	if( pValue->iFlags & pAttr->nType ){
		VmMaterializeIntTyped(pValue,pAttr->nType);
		return SXRET_OK;
	}
	if( pAttr->nType == MEMOBJ_REAL && (pValue->iFlags & MEMOBJ_INT) ){
		PH7_MemObjToReal(pValue);
		return SXRET_OK;
	}
	return SXERR_INVALID;
}
/*
 * php's COMPILE-time refusal of a typed property default (zend_compile_prop_decl):
 * a default its compiler FOLDED to a value is held to the same rule as above then
 * and there, so `public int $x = "a";` stops the file before a line of it runs,
 * whether or not the class is ever instantiated. What did not fold (a constant
 * name, a class constant) is left to the instantiation-time TypeError.
 *
 * Two sentences, and php's own value naming: a bool is `true`/`false` here, where
 * the TypeError says `bool`. A null default php explains with the nullable spelling
 * of the type (`?int`, `string|int|null`) -- except on a pure intersection, which
 * has no such spelling and takes the ordinary sentence.
 * Returns TRUE with the sentence appended to pMsg, or FALSE when the value fits.
 */
PH7_PRIVATE int VmTypedDefaultRefusal(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr,ph7_value *pValue,SyBlob *pMsg)
{
	char zType[192];
	const char *zTypeText, *z;
	int bUnion = 0, bInter = 0;
	if( VmCheckTypedDefault(&(*pVm),pClass,pAttr,pValue) == SXRET_OK ){
		return 0;
	}
	zTypeText = VmHintTextResolved(pVm,&pAttr->sTypeName,
		VmHintScopeDeclared(pAttr->pDeclClass),zType,sizeof(zType));
	for( z = zTypeText ; *z ; ++z ){
		if( *z == '|' ){
			bUnion = 1;
		}else if( *z == '&' ){
			bInter = 1;
		}
	}
	if( (pValue->iFlags & MEMOBJ_NULL) && (bUnion || !bInter) ){
		SyBlobFormat(pMsg,"Default value for property of type %s may not be null. "
			"Use the nullable type %s%s%s to allow null default value",
			zTypeText,bUnion ? "" : "?",zTypeText,bUnion ? "|null" : "");
	}else{
		const char *zGiven = (pValue->iFlags & MEMOBJ_BOOL)
			? (pValue->x.iVal ? "true" : "false") : ph7_type_name(pValue);
		SyBlobFormat(pMsg,"Cannot use %s as default value for property %z::$%z of type %s",
			zGiven,&pClass->sDisp,&pAttr->sName,zTypeText);
	}
	return 1;
}
/*
 * The same judgement for a typed CLASS CONSTANT's folded value, which php makes
 * when it compiles the declaration (zend_compile_class_const_decl) -- before
 * the class links, so before a parent is looked for. Returns TRUE with php's
 * sentence appended to pMsg, or FALSE when the value fits.
 */
PH7_PRIVATE int VmConstantTypeRefusal(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr,ph7_value *pValue,SyBlob *pMsg)
{
	char zBuf[128],zType[192];
	const char *zGiven;
	const char *zTypeText;
	if( VmCheckTypedDefault(&(*pVm),pClass,pAttr,pValue) == SXRET_OK ){
		return 0;
	}
	zTypeText = VmHintTextResolved(pVm,&pAttr->sTypeName,
		VmHintScopeDeclared(pAttr->pDeclClass ? pAttr->pDeclClass : pClass),zType,sizeof(zType));
	if( pValue->iFlags & MEMOBJ_OBJ ){
		zGiven = VmFormatValueClassName(pValue,zBuf,sizeof(zBuf));
	}else{
		zGiven = ph7_type_name(pValue);
	}
	SyBlobFormat(pMsg,"Cannot use %s as value for class constant %z::%z of type %s",
		zGiven,&pClass->sDisp,&pAttr->sName,zTypeText);
	return 1;
}
/*
 * One declared type atom against a FOLDED default, php's ZEND_TYPE_CONTAINS_CODE:
 * the value's own type is in the atom, and nothing coerces. No predicate runs --
 * `callable` holds no folded value (php: `callable $f = "strlen"` is refused), and a
 * class holds only an object, which a folded default never is.
 */
static int VmArgDefaultAtomHolds(sxu32 nType,const SyString *pClass,ph7_value *pValue)
{
	if( nType == SXU32_HIGH ){
		const char *z = pClass->zString;
		sxu32 n = pClass->nByte;
		if( n == 5 && SyStrnicmp(z,"mixed",5) == 0 ){
			return 1;
		}
		if( (n == 4 && SyStrnicmp(z,"true",4) == 0) || (n == 5 && SyStrnicmp(z,"false",5) == 0) ){
			return (pValue->iFlags & MEMOBJ_BOOL) && (pValue->x.iVal != 0) == (n == 4);
		}
		if( n == 8 && SyStrnicmp(z,"iterable",8) == 0 ){
			return (pValue->iFlags & MEMOBJ_HASHMAP) != 0;
		}
		return 0;
	}
	if( nType == MEMOBJ_OBJ || nType == MEMOBJ_NULL ){
		return (pValue->iFlags & nType) != 0;
	}
	if( (pValue->iFlags & MEMOBJ_BOOL) && (nType & MEMOBJ_BOOL) == 0 ){
		return 0;
	}
	return (pValue->iFlags & nType) != 0
		|| ((nType & MEMOBJ_REAL) && (pValue->iFlags & MEMOBJ_INT));
}
/*
 * php's COMPILE-time refusal of a parameter default (zend_compile_params): a
 * default its compiler FOLDED is held to the declared type there and then, so
 * `function f(int $x = "a")` stops the file before a line of it runs, whether or
 * not f is ever called. The rule is the property's, the type's own codes plus int
 * for a float; the sentence names a bool `bool`, and a self/parent by the class it
 * resolves to (a trait's keeps the keyword). A null default reaches here only from a
 * PROMOTED parameter: a plain one php makes implicitly nullable instead.
 * Returns TRUE with the sentence appended to pMsg, or FALSE when the value fits.
 */
PH7_PRIVATE int VmArgDefaultRefusal(ph7_vm *pVm,ph7_class *pScope,ph7_vm_func_arg *pArg,ph7_value *pValue,SyBlob *pMsg)
{
	char zType[192];
	const char *zTypeText;
	int bFits = 0;
	if( (pValue->iFlags & MEMOBJ_NULL) && (pArg->iFlags & VM_FUNC_ARG_NULLABLE) ){
		bFits = 1;
	}else if( pArg->iFlags & VM_FUNC_ARG_UNION ){
		ph7_type_alt *aAlt = (ph7_type_alt *)SySetBasePtr(&pArg->aUnionAlts);
		sxu32 n;
		for( n = 0 ; n < SySetUsed(&pArg->aUnionAlts) && !bFits ; ++n ){
			bFits = VmArgDefaultAtomHolds(aAlt[n].nType,&aAlt[n].sClass,pValue);
		}
	}else{
		bFits = VmArgDefaultAtomHolds(pArg->nType,&pArg->sClass,pValue);
	}
	if( bFits ){
		return 0;
	}
	zTypeText = VmHintTextResolved(pVm,&pArg->sTypeName,VmHintScopeDeclared(pScope),
		zType,sizeof(zType));
	SyBlobFormat(pMsg,"Cannot use %s as default value for parameter $%z of type %s",
		ph7_type_name(pValue),&pArg->sName,zTypeText);
	return 1;
}
/*
 * TRUE when php CONVERTS a folded parameter default it accepted: the one widening
 * zend_is_valid_default_value makes, an int let into a type that lists float but not
 * int (`float $x = 1`, `float|string $x = 1`, `bool|float $x = 4`). php stores the
 * converted value, so getDefaultValue() reads float(1) and the export prints `1.0`;
 * `int|float $x = 1` keeps the int, since the type holds it as written.
 */
PH7_PRIVATE int VmArgDefaultWidens(ph7_vm_func_arg *pArg,ph7_value *pValue)
{
	const ph7_type_alt *aAlt;
	ph7_type_alt sOne;
	sxu32 nAlt,n;
	int bReal = 0;
	if( (pValue->iFlags & MEMOBJ_INT) == 0 || (pValue->iFlags & (MEMOBJ_BOOL|MEMOBJ_NULL)) ){
		return 0;
	}
	if( pArg->iFlags & VM_FUNC_ARG_UNION ){
		aAlt = (const ph7_type_alt *)SySetBasePtr(&pArg->aUnionAlts);
		nAlt = SySetUsed(&pArg->aUnionAlts);
	}else{
		sOne.nType = pArg->nType;
		sOne.sClass = pArg->sClass;
		sOne.nGroup = 0;
		aAlt = &sOne;
		nAlt = 1;
	}
	for( n = 0 ; n < nAlt ; ++n ){
		sxu32 nType = aAlt[n].nType;
		if( nType == SXU32_HIGH ){
			if( aAlt[n].sClass.nByte == 5 && SyStrnicmp(aAlt[n].sClass.zString,"mixed",5) == 0 ){
				return 0;
			}
			continue;
		}
		if( nType == MEMOBJ_OBJ || nType == MEMOBJ_NULL ){
			continue;
		}
		if( nType & MEMOBJ_INT ){
			return 0;
		}
		if( nType & MEMOBJ_REAL ){
			bReal = 1;
		}
	}
	return bReal;
}
PH7_PRIVATE sxi32 VmEnforceTypedDefault(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr,ph7_value *pValue)
{
	if( VmCheckTypedDefault(&(*pVm),pClass,pAttr,pValue) == SXRET_OK ){
		return SXRET_OK;
	}
	return VmDefaultPropertyTypeError(&(*pVm),pClass,pAttr,pValue);
}
/*
 * Deferred typed-STATIC-default failure (VM_CLASS_ATTR_TYPE_DEFER): scan the
 * class chain for a static typed slot whose mount-time default failed its
 * type check, and throw php's catchable "Cannot assign <kind> to property
 * C::$s of type T" TypeError for the first one found. php evaluates static
 * defaults lazily, so the failure surfaces at the FIRST static-property
 * access (read/write/isset — any property of the class) or instantiation; a
 * never-touched class stays silent, and the throw repeats on every access
 * (the flag is not cleared — php's table materialization keeps failing too).
 * Returns SXRET_OK when nothing is pending (the class flag is only a hint),
 * else the PH7_EXCEPTION/PH7_ABORT of the throw.
 */
static sxi32 VmThrowDeferredStaticType(ph7_vm *pVm,ph7_class *pClass)
{
	ph7_class *pScan;
	for( pScan = pClass ; pScan ; pScan = pScan->pBase ){
		SyHashEntry *pEntry;
		SyHashResetLoopCursor(&pScan->hAttr);
		while( (pEntry = SyHashGetNextEntry(&pScan->hAttr)) != 0 ){
			ph7_class_attr *pAttr = (ph7_class_attr *)pEntry->pUserData;
			if( (pAttr->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_TYPED)) ==
				(PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_TYPED)
			 && (pAttr->iFlags & PH7_CLASS_ATTR_CONSTANT) == 0
			 && pAttr->nIdx != SXU32_HIGH ){
				SyHashEntry *pSlot = SyHashGet(&pVm->hTypedSlot,(const void *)&pAttr->nIdx,sizeof(sxu32));
				if( pSlot ){
					VmClassAttr *pVmAttr = (VmClassAttr *)pSlot->pUserData;
					if( pVmAttr->iState & VM_CLASS_ATTR_TYPE_DEFER ){
						ph7_value *pValue = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pAttr->nIdx);
						ph7_value sNull;
						if( pValue == 0 ){
							PH7_MemObjInit(&(*pVm),&sNull);
							pValue = &sNull;
						}
						return VmDefaultPropertyTypeError(&(*pVm),PH7_VmAttrOwner(pVmAttr),pAttr,pValue);
					}
				}
			}
		}
	}
	return SXRET_OK;
}
/*
 * TRUE when [pClass] (or any of its bases) still owes its static table a
 * materialization: an initializer that threw at mount and was deferred
 * (PH7_CLASS_ATTR_STATIC_DEFER) or a typed default that failed its check
 * (VM_CLASS_ATTR_TYPE_DEFER). The gate the access sites test before paying for
 * PH7_VmMaterializeClassStatics. The BASES are walked here rather than relying
 * on the flag being copied down at mount, because classes mount in hash order:
 * a subclass can be mounted before the base whose default failed.
 */
/*
 * A site where php RESOLVES a class (zend_update_class_constants: instantiation,
 * a static property touched, its defaults asked for): mark the chain resolved
 * (PH7_CLASS_RESOLVED), then answer whether a deferred static still waits.
 */
PH7_PRIVATE int PH7_VmClassResolving(ph7_class *pClass)
{
	ph7_class *pScan;
	for( pScan = pClass ; pScan ; pScan = pScan->pBase ){
		pScan->iFlags |= PH7_CLASS_RESOLVED;
	}
	return (pClass->iFlags & PH7_CLASS_CONSTS_DONE) == 0 || !pClass->bDefsResolved
		|| VmClassStaticDeferPending(pClass);
}
/*
 * The constant half of php's class resolution: zend_update_class_constants
 * evaluates EVERY class constant the first time the class resolves -- the base's
 * first, then the class's own table, inherited entries included -- so a broken
 * initializer (`const C = UNDEF;`, an enum case used as an array key) raises at
 * `new C` or at the first static-property access, not only where C::C is read.
 * A chain that evaluated whole is marked PH7_CLASS_CONSTS_DONE; a failure leaves
 * the mark clear and the next resolution raises again, as php's does.
 */
static sxi32 VmEvalClassConstants(ph7_vm *pVm,ph7_class *pClass)
{
	SySet aPend; /* ph7_class_attr * , declaration order */
	ph7_class_attr **apPend;
	SyHashEntry *pEntry;
	sxu32 n;
	sxi32 rc = SXRET_OK;
	if( pClass->iFlags & PH7_CLASS_CONSTS_DONE ){
		return SXRET_OK;
	}
	if( pClass->pBase ){
		rc = VmEvalClassConstants(&(*pVm),pClass->pBase);
		if( rc != SXRET_OK ){
			return rc;
		}
	}
	SySetInit(&aPend,&pVm->sAllocator,sizeof(ph7_class_attr *));
	SyHashResetLoopCursor(&pClass->hConst);
	while( (pEntry = SyHashGetNextEntry(&pClass->hConst)) != 0 ){
		ph7_class_attr *pAttr = (ph7_class_attr *)pEntry->pUserData;
		if( pAttr->nIdx == SXU32_HIGH && pAttr->pNativeValue == 0
		 && (pAttr->iFlags & (PH7_CLASS_ATTR_CONSTANT|PH7_CLASS_ATTR_ENUMCASE)) == PH7_CLASS_ATTR_CONSTANT
		 && SySetUsed(&pAttr->aByteCode) > 0 ){
			SySetPut(&aPend,(const void *)&pAttr);
		}
	}
	/* collected first: an initializer can run code that touches the table */
	apPend = (ph7_class_attr **)SySetBasePtr(&aPend);
	for( n = 0 ; n < SySetUsed(&aPend) ; ++n ){
		rc = VmClassConstEvalOnDemand(&(*pVm),pClass,apPend[n]);
		if( rc != SXRET_OK ){
			break;
		}
	}
	SySetRelease(&aPend);
	if( rc == SXRET_OK ){
		pClass->iFlags |= PH7_CLASS_CONSTS_DONE;
	}
	return rc;
}
PH7_PRIVATE int VmClassStaticDeferPending(ph7_class *pClass)
{
	while( pClass ){
		if( pClass->iFlags & PH7_CLASS_STATIC_DEFER ){
			return 1;
		}
		pClass = pClass->pBase;
	}
	return 0;
}
/*
 * Re-run the initializers of the static properties whose evaluation was
 * DEFERRED at class mount because they threw (PH7_CLASS_ATTR_STATIC_DEFER).
 *
 * php builds a class's static table on first use, evaluating each slot's
 * initializer THERE — so `class C { public static $s = UNDEF; }` is silent at
 * the declaration and raises `Undefined constant "UNDEF"` at the first access,
 * catchably, at THAT line. It also means the re-run sees the world as it is at
 * the access: a constant define()d after the class declaration resolves.
 *
 * Order is php's table order: the BASE's slots first (a subclass access raises
 * the base's broken default, not its own), then declaration order within a
 * class. A slot that evaluates cleanly is memoized (the flag is cleared) and a
 * later failure of a SIBLING slot re-runs only what is still pending, matching
 * php's partially-materialized table. A slot that throws keeps its flag: php
 * re-raises on every access too.
 */
static sxi32 VmCollectDeferredStaticDefaults(ph7_class *pClass,SySet *pOut,int *pbLeft)
{
	SyHashEntry *pEntry;
	sxi32 rc;
	if( pClass->pBase ){
		rc = VmCollectDeferredStaticDefaults(pClass->pBase,pOut,pbLeft);
		if( rc != SXRET_OK ){
			return rc;
		}
	}
	SyHashResetLoopCursor(&pClass->hAttr);
	while( (pEntry = SyHashGetNextEntry(&pClass->hAttr)) != 0 ){
		ph7_class_attr *pAttr = (ph7_class_attr *)pEntry->pUserData;
		if( (pAttr->iFlags & PH7_CLASS_ATTR_STATIC_DEFER) == 0 ){
			/* Not pending. An inherited slot the base pass already collected
			 * lands here too (a subclass's hAttr shares the base's attribute);
			 * the evaluation loop re-tests the flag, so a duplicate is a no-op. */
			continue;
		}
		if( pAttr->iFlags & PH7_CLASS_ATTR_EVALING ){
			/* Pending but already RUNNING: an initializer that reads a static
			 * property re-enters this walk through OP_MEMBER, and re-running the
			 * initializer it is inside would not terminate. The in-flight slot
			 * reads as it stands, like the constant path's cycle guard — and the
			 * class keeps its hint flag so a later access retries. */
			*pbLeft = 1;
			continue;
		}
		rc = SySetPut(pOut,(const void *)&pAttr);
		if( rc != SXRET_OK ){
			return rc;
		}
	}
	return SXRET_OK;
}
/*
 * Re-run the initializers of the static properties whose evaluation was
 * DEFERRED at class mount because they threw (PH7_CLASS_ATTR_STATIC_DEFER).
 *
 * php builds a class's static table on first use, evaluating each slot's
 * initializer THERE — so `class C { public static $s = UNDEF; }` is silent at
 * the declaration and raises `Undefined constant "UNDEF"` at the first access,
 * catchably, at THAT line. It also means the re-run sees the world as it is at
 * the access: a constant define()d after the class declaration resolves.
 *
 * Order is php's table order: the BASE's slots first (a subclass access raises
 * the base's broken default, not its own), then declaration order within a
 * class. A slot that evaluates cleanly is memoized (the flag is cleared) and a
 * later failure of a SIBLING slot re-runs only what is still pending, matching
 * php's partially-materialized table. A slot that throws keeps its flag: php
 * re-raises on every access too.
 *
 * The pending slots are COLLECTED before any of them runs: an initializer is
 * user-visible execution that can re-enter this walk, and SyHash carries a
 * single shared loop cursor, so evaluating mid-walk would let the nested walk
 * cut the outer one short.
 */
static sxi32 VmEvalDeferredStaticDefaults(ph7_vm *pVm,ph7_class *pClass,int *pbLeft)
{
	SySet aPending; /* ph7_class_attr * , php's static-table order */
	ph7_class_attr **apPending;
	sxu32 n,nUsed;
	sxi32 rc;
	SySetInit(&aPending,&pVm->sAllocator,sizeof(ph7_class_attr *));
	rc = VmCollectDeferredStaticDefaults(pClass,&aPending,pbLeft);
	apPending = (ph7_class_attr **)SySetBasePtr(&aPending);
	nUsed = SySetUsed(&aPending);
	for( n = 0 ; rc == SXRET_OK && n < nUsed ; ++n ){
		ph7_class_attr *pAttr = apPending[n];
		ph7_class *pOwner = PH7_VmMemberOwnerClass(pAttr->pDeclClass,pClass);
		ph7_class *pSaveCtx;
		void *pSaveFrame;
		sxu32 nSaveLazyLine;
		sxi32 nSaveLazyDepth;
		ph7_value *pMemObj;
		sxi32 rcExec;
		int bCxSite;
		if( (pAttr->iFlags & PH7_CLASS_ATTR_STATIC_DEFER) == 0 ){
			continue; /* the base pass already ran this shared slot */
		}
		pMemObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pAttr->nIdx);
		if( pMemObj == 0 ){
			continue;
		}
		pSaveCtx = pVm->pConstEvalClass;
		pSaveFrame = pVm->pConstEvalFrame;
		pVm->pConstEvalClass = pOwner;
		/* Unlike the mount pass, this runs at an arbitrary point in execution —
		 * possibly inside a METHOD of another class. Mark the frame current at
		 * eval start so self::/parent:: in the initializer resolve against the
		 * DECLARING class rather than that method's, exactly as the class-constant
		 * on-demand path does (VmLocalExec pushes no frame of its own). */
		pVm->pConstEvalFrame = (void *)VmSkipExceptionFrames(pVm->pFrame);
		/* The initializer runs HERE, at the access: that is the line php reports
		 * for a throw out of its own bytecode (see PH7_VmStampThrowableSite). */
		nSaveLazyLine = pVm->nLazyInitLine;
		nSaveLazyDepth = pVm->nLazyInitDepth;
		pVm->nLazyInitLine = VmLazyInitLineHere(&(*pVm),&pAttr->aByteCode);
		pVm->nLazyInitDepth = pVm->nVmExecDepth + 1; /* the activation VmLocalExec is about to push */
		pAttr->iFlags |= PH7_CLASS_ATTR_EVALING; /* cycle guard, as at mount */
		bCxSite = VmConstExprSitePush(&(*pVm),&pAttr->aByteCode,0);
		pVm->nConstEvalDepth++;
		rcExec = VmLocalExecIntoObj(&(*pVm),&pAttr->aByteCode,&pMemObj,FALSE);
		pVm->nConstEvalDepth--;
		if( bCxSite ){
			pVm->nConstExprSite--;
		}
		pVm->nLazyInitLine = nSaveLazyLine;
		pVm->nLazyInitDepth = nSaveLazyDepth;
		pAttr->iFlags &= ~PH7_CLASS_ATTR_EVALING;
		pVm->pConstEvalClass = pSaveCtx;
		pVm->pConstEvalFrame = pSaveFrame;
		if( rcExec == PH7_EXCEPTION || rcExec == PH7_ABORT ){
			/* Raised at the access site, where it belongs: hand the status to the
			 * caller to route (a catch here is the user's own). */
			rc = rcExec;
			break;
		}
		pAttr->iFlags &= ~PH7_CLASS_ATTR_STATIC_DEFER;
		if( pVm->pConstCycleAttr && pVm->nConstEvalDepth == 0 ){
			/* The initializer named a self-referencing constant. Like the mount
			 * path, the innermost evaluation only RECORDS it; raise it here, at
			 * the access, where a catch can see it. */
			rc = VmConstCycleThrow(&(*pVm));
			break;
		}
		if( (pAttr->iFlags & PH7_CLASS_ATTR_TYPED)
		 && (pAttr->iFlags & PH7_CLASS_ATTR_CONSTANT) == 0 ){
			/* Now that a value exists, apply the typed-default rule the mount pass
			 * had to skip. Flag the slot as well so every later access re-throws
			 * through the deferred-type scan, as php's failing materialization does. */
			SyHashEntry *pSlot = SyHashGet(&pVm->hTypedSlot,(const void *)&pAttr->nIdx,sizeof(sxu32));
			if( pSlot && VmCheckTypedDefault(&(*pVm),pOwner,pAttr,pMemObj) != SXRET_OK ){
				VmClassAttr *pVmAttr = (VmClassAttr *)pSlot->pUserData;
				pVmAttr->iState |= VM_CLASS_ATTR_TYPE_DEFER;
				rc = VmDefaultPropertyTypeError(&(*pVm),PH7_VmAttrOwner(pVmAttr),pAttr,pMemObj);
				break;
			}
		}
	}
	if( rc != SXRET_OK ){
		*pbLeft = 1; /* whatever is still flagged stays pending for the next access */
	}
	SySetRelease(&aPending);
	return rc;
}
/*
 * TRUE for an INSTANCE property whose default the class's resolution holds to its
 * declared type: typed, with an initializer of its own (a native literal states its
 * type itself).
 */
static int VmIsTypedInstanceDefault(ph7_class_attr *pAttr)
{
	return (pAttr->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT|PH7_CLASS_ATTR_TYPED))
			== PH7_CLASS_ATTR_TYPED
		&& (pAttr->iFlags & PH7_CLASS_ATTR_HOOK_VIRTUAL) == 0
		&& pAttr->pNativeValue == 0
		&& SySetUsed(&pAttr->aByteCode) > 0;
}
/*
 * The instance half of php's class resolution (zend_update_class_constants): every
 * INSTANCE default is evaluated once, the base class's table first, after the
 * constants and before the static table, and the class keeps the result
 * (aDefCache) for every instance it makes. A typed one is held to its type --
 * strictly, so an int into a float widens and nothing else converts. This runs
 * the first time anything resolves the class: `new`, a static-property access,
 * get_class_vars(), getDefaultProperties() -- so a default's diagnostics are said
 * there, in that order, and never again at a later `new`. A subclass evaluates
 * its inherited defaults again, in its own table, as php's copy of them does.
 * The pending set is collected before any initializer runs, for the reason
 * VmEvalDeferredStaticDefaults gives.
 */
typedef struct VmPendingDef VmPendingDef;
struct VmPendingDef {
	ph7_class_attr *pAttr;
	sxu32 nPos;   /* hAttr position: the aDefCache key */
};
static sxi32 VmResolveInstanceDefaults(ph7_vm *pVm,ph7_class *pClass)
{
	SySet aPend; /* VmPendingDef , declaration order */
	VmPendingDef *aDef;
	SyHashEntry *pEntry;
	sxu32 n,nUsed,nPos = 0;
	sxi32 rc = SXRET_OK;
	if( pClass->bDefsResolved ){
		return SXRET_OK;
	}
	if( pClass->pBase ){
		rc = VmResolveInstanceDefaults(&(*pVm),pClass->pBase);
		if( rc != SXRET_OK ){
			return rc;
		}
	}
	SySetInit(&aPend,&pVm->sAllocator,sizeof(VmPendingDef));
	SyHashResetLoopCursor(&pClass->hAttr);
	while( (pEntry = SyHashGetNextEntry(&pClass->hAttr)) != 0 ){
		ph7_class_attr *pAttr = (ph7_class_attr *)pEntry->pUserData;
		VmPendingDef sDef;
		sDef.pAttr = pAttr;
		sDef.nPos = nPos++;
		if( (pAttr->iFlags & (PH7_CLASS_ATTR_STATIC|PH7_CLASS_ATTR_CONSTANT
		                     |PH7_CLASS_ATTR_NATIVE_NOSLOT|PH7_CLASS_ATTR_NATIVE_LAZY
		                     |PH7_CLASS_ATTR_HOOK_VIRTUAL)) != 0
		 || pAttr->pNativeValue != 0
		 || SySetUsed(&pAttr->aByteCode) < 1
		 || PH7_VmDefCacheGet(&(*pVm),pClass,sDef.nPos) != 0 ){
			continue;
		}
		rc = SySetPut(&aPend,(const void *)&sDef);
		if( rc != SXRET_OK ){
			break;
		}
	}
	aDef = (VmPendingDef *)SySetBasePtr(&aPend);
	nUsed = SySetUsed(&aPend);
	for( n = 0 ; rc == SXRET_OK && n < nUsed ; ++n ){
		ph7_class_attr *pAttr = aDef[n].pAttr;
		ph7_class *pSaveCtx = pVm->pConstEvalClass;
		void *pSaveFrame = pVm->pConstEvalFrame;
		sxu32 nSaveLazyLine = pVm->nLazyInitLine;
		sxi32 nSaveLazyDepth = pVm->nLazyInitDepth;
		ph7_value sValue;
		sxi32 rcExec;
		int bCxSite;
		PH7_MemObjInit(&(*pVm),&sValue);
		/* The evaluation context `new` gives an instance default, at THIS line. */
		pVm->pConstEvalClass = PH7_VmMemberOwnerClass(pAttr->pDeclClass,pClass);
		pVm->pConstEvalFrame = (void *)VmSkipExceptionFrames(pVm->pFrame);
		pVm->nLazyInitLine = VmLazyInitLineHere(&(*pVm),&pAttr->aByteCode);
		pVm->nLazyInitDepth = pVm->nVmExecDepth + 1;
		bCxSite = VmConstExprSitePush(&(*pVm),&pAttr->aByteCode,0);
		rcExec = VmLocalExec(&(*pVm),&pAttr->aByteCode,&sValue,FALSE);
		if( bCxSite ){
			pVm->nConstExprSite--;
		}
		pVm->nLazyInitLine = nSaveLazyLine;
		pVm->nLazyInitDepth = nSaveLazyDepth;
		pVm->pConstEvalClass = pSaveCtx;
		pVm->pConstEvalFrame = pSaveFrame;
		if( rcExec == PH7_EXCEPTION || rcExec == PH7_ABORT ){
			rc = rcExec;
		}else if( pAttr->iFlags & PH7_CLASS_ATTR_TYPED ){
			rc = VmEnforceTypedDefault(&(*pVm),pClass,pAttr,&sValue);
		}
		if( rc == SXRET_OK ){
			PH7_VmDefCachePut(&(*pVm),pClass,aDef[n].nPos,&sValue);
		}
		PH7_MemObjRelease(&sValue);
	}
	SySetRelease(&aPend);
	if( rc == SXRET_OK ){
		/* one that threw stays unresolved, and is tried again, as php's */
		pClass->bDefsResolved = 1;
	}
	return rc;
}
/*
 * A typed INSTANCE property's default as its class's resolution leaves it: once the
 * declaring class has resolved, php's default table holds the converted value, so
 * getDefaultValue(), getDefaultProperties(), get_class_vars() and the export read
 * `float $f = K` as float(1); before that they read the constant's own int. A
 * static's default is never rewritten -- php resolves it into the live table -- and
 * a default the compiler folded carries its conversion in its own byte-code.
 */
PH7_PRIVATE void PH7_VmResolvedDefault(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pAttr,ph7_value *pValue)
{
	ph7_class *pOwner;
	if( !VmIsTypedInstanceDefault(pAttr) ){
		return;
	}
	pOwner = PH7_VmMemberOwnerClass(pAttr->pDeclClass,pClass);
	if( pOwner == 0 || VmClassStaticDeferPending(pOwner) ){
		return;
	}
	VmCheckTypedDefault(&(*pVm),pOwner,pAttr,pValue);
}
/*
 * Materialize [pClass]'s static table, php's way: evaluate its constants, then its
 * instance defaults (held to their types), then whatever the mount pass deferred,
 * then raise any typed-default failure. Called by the sites php resolves a class at — the first
 * static-PROPERTY access (read, write, isset; a class CONSTANT or a static METHOD
 * CALL does not materialize, php-exact), instantiation, get_class_vars() and
 * getDefaultProperties(). Returns SXRET_OK when the class is (or already was)
 * resolved, else the PH7_EXCEPTION/PH7_ABORT of the throw for the caller to route.
 */
PH7_PRIVATE sxi32 PH7_VmMaterializeClassStatics(ph7_vm *pVm,ph7_class *pClass)
{
	int bLeft = 0;
	sxi32 rc = VmEvalClassConstants(&(*pVm),pClass);
	if( rc == SXRET_OK ){
		rc = VmResolveInstanceDefaults(&(*pVm),pClass);
	}
	if( rc != SXRET_OK || !VmClassStaticDeferPending(pClass) ){
		return rc;   /* the static table was whole already */
	}
	rc = VmEvalDeferredStaticDefaults(&(*pVm),pClass,&bLeft);
	if( rc == SXRET_OK ){
		rc = VmThrowDeferredStaticType(&(*pVm),pClass);
	}
	if( rc == SXRET_OK ){
		ph7_class *pScan;
		for( pScan = pClass ; pScan ; pScan = pScan->pBase ){
			pScan->iFlags |= PH7_CLASS_RESOLVED;
		}
	}
	if( rc == SXRET_OK && !bLeft ){
		/* The table is whole and nothing failed: retire the hint on the whole
		 * chain, so the ordinary static accesses that follow stop paying for the
		 * scan. A re-mount (VM reset) re-arms it, and a failure above leaves it
		 * set — php's materialization keeps failing too. */
		ph7_class *pScan;
		for( pScan = pClass ; pScan ; pScan = pScan->pBase ){
			pScan->iFlags &= ~PH7_CLASS_STATIC_DEFER;
		}
	}
	return rc;
}

/*
 * Format and throw a run-time error and invoke the supplied VM output consumer callback.
 * Refer to the implementation of [ph7_context_throw_error_format()] for additional
 * information.
 * ------------------------------------
 * Simple boring wrapper function.
 * ------------------------------------
 */
/*
 * php's RUNTIME fatal (E_ERROR), in the shape php prints it.
 *
 * PHL's COMPILE-time fatal has been php's for a long time -- the `PHP Fatal error:  `
 * label, the sentence, ` in FILE on line N`, then the `Stack trace:` block and its
 * `#N {main}` terminator (PH7_GenCompileError). Its RUNTIME one was not: the ordinary
 * diagnostic printer behind VmErrorFormat(PH7_CTX_ERR, ...) labels the same event
 * `PHP Error:  ` and stops at the location, so a refusal php reports with four lines
 * and a frame chain came out here as one line and no chain at all.
 *
 * This is that renderer, and it borrows both halves rather than writing either: the
 * label the compile-time path prints, and the trace builder the uncaught-exception
 * path walks the frame chain with (PH7_FATAL_TRACE_RUNTIME, the kind that KEEPS the
 * include/require that loaded the unit -- a runtime refusal happens with that
 * activation live, where a compiler's does not).
 *
 * It is deliberately NOT the ordinary diagnostic path: php never runs a
 * set_error_handler() for an E_ERROR, so no handler is consulted, and `@` does not
 * suppress one either. error_get_last() DOES see it, which a
 * register_shutdown_function() callback can still read. Requesting the halt and the
 * exit status is the caller's, as it is at every other fatal site.
 */
/*
 * Write one copy of a COMPILE-time diagnostic.
 *
 * A compile-time refusal can happen before the host has wired the VM's streams
 * at all -- the main script's own compile CREATES the VM, so a `phl bad.php`
 * diagnostic is raised with `sVmConsumer`/`sVmErrConsumer` still empty. The
 * engine-level compile-error consumer (PH7_CONFIG_ERR_OUTPUT) is the one channel
 * that always exists, so it is the fallback for either copy.
 *
 * The terminator is `\n` on every platform, which is what this path has always
 * written -- VmWriteDiagnostic's `\r\n` belongs to the runtime one and is not
 * borrowed here.
 */
static sxi32 VmWriteCompileCopy(ph7_vm *pVm,ph7_output_consumer *pCons,SyBlob *pMsg,int bDisplay)
{
	SyBlobAppend(pMsg,"\n",sizeof(char));
	if( bDisplay ){
		VmDisplayAppend(pVm,pMsg);
	}
	if( pCons && pCons->xConsumer ){
		sxi32 rc = pCons->xConsumer(SyBlobData(pMsg),SyBlobLength(pMsg),pCons->pUserData);
		if( bDisplay ){
			VmTrackOutput(pVm,SyBlobLength(pMsg));
		}
		return rc;
	}
	/* No VM stream yet -- the main script's own compile. The DISPLAY copy is
	 * program output and belongs on the host's output stream; falling through to
	 * the compile-error consumer below put php's stdout text on stderr, so
	 * `-d display_errors=1` moved nothing. */
	if( bDisplay && pVm->pEngine && pVm->pEngine->xConf.xOut ){
		return pVm->pEngine->xConf.xOut(SyBlobData(pMsg),SyBlobLength(pMsg),
			pVm->pEngine->xConf.pOutData);
	}
	if( pVm->pEngine && pVm->pEngine->xConf.xErr ){
		return pVm->pEngine->xConf.xErr(SyBlobData(pMsg),SyBlobLength(pMsg),
			pVm->pEngine->xConf.pErrData);
	}
	return SXRET_OK;
}
/*
 * A COMPILE-time diagnostic's two copies, the same pair and the same two ini
 * gates a runtime one gets (VmEmitFatalReport). The compiler used to write ONE
 * copy, in the log shape, to the engine's compile-error consumer -- which the CLI
 * pointed at STDOUT, so `phl -l bad.php` and `phl bad.php` both put php's stderr
 * text into program output, where anything capturing stdout reads it as data.
 *
 * The caller hands over the LABEL and a header-less BODY.
 */
/*
 * The program-output stream to give a compile diagnostic's DISPLAY copy, or NULL
 * when the host has not wired one yet.
 *
 * PH7_VmMakeReady installs PH7_VmBlobConsumer as the VM's output consumer, and
 * MakeReady runs INSIDE ph7_compile_file -- before the host has replaced it. A
 * diagnostic written there lands in an internal blob nobody reads, which is a
 * silent LOSS, not a fallback: a typed class constant's mount-time fatal is
 * raised in exactly that window and disappeared entirely. An output buffer
 * (ob_start) also swaps this consumer and is NOT that case -- php buffers its
 * display copy too -- so the test is the blob consumer by identity, not merely
 * "something is installed". Once the program RUNS, though, the blob is no
 * window: a host that reads the VM's output afterwards (the -S server's
 * request) has nothing else, and a unit compiled at run time (an include)
 * shows its diagnostic there, where it happened.
 */
static ph7_output_consumer * VmCompileDisplaySink(ph7_vm *pVm)
{
	if( pVm->sVmConsumer.xConsumer
	 && (pVm->sVmConsumer.xConsumer != PH7_VmBlobConsumer || pVm->nMagic == PH7_VM_EXEC) ){
		return &pVm->sVmConsumer;
	}
	return 0;
}
PH7_PRIVATE sxi32 PH7_VmEmitCompileDiagnostic(ph7_vm *pVm,sxi32 iErr,const char *zLabel,
	const char *zBody,sxu32 nBody,const char *zBare,sxu32 nBare,sxu32 nLine)
{
	SyBlob sCopy,sHold;
	sxi32 rc = SXRET_OK;
	if( pVm == 0 ){
		return SXRET_OK;
	}
	/*
	 * A compile diagnostic owes the same three things a runtime one does
	 * (PH7_VmThrowError): the user handler, error_get_last(), and the
	 * error_reporting() mask. It used to owe NONE of them, so a library that
	 * silences a probe -- `error_reporting(0); class_exists('X');` , which is
	 * how a php-console-style optional dependency is tested and how monolog's
	 * suite loads one -- got the compiler's warning printed anyway.
	 *
	 * Who sees what is php's split. E_COMPILE_WARNING/E_COMPILE_ERROR/E_PARSE
	 * are on `set_error_handler`'s own exclusion list, so those go straight to
	 * default processing; a compile-time E_WARNING (php raises `"continue"
	 * targeting switch` and the magic-visibility rules at that level) reaches
	 * the handler like any other. error_get_last() records what reached
	 * DEFAULT processing, masked or not -- so it is recorded here even when
	 * the mask hides the print, and NOT when a handler claimed it.
	 *
	 * Both texts are the CALLER's buffer -- the code generator's one-message
	 * store -- and a user handler can compile (an `include`, an `eval`), which
	 * resets and reallocates exactly that buffer. Everything below reads the
	 * copy instead; only the copy's lifetime is this function's.
	 */
	SyBlobInit(&sHold,&pVm->sAllocator);
	SyBlobAppend(&sHold,zBody,nBody);
	zBody = (const char *)SyBlobData(&sHold);
	zBare = zBody;
	if( nBare > nBody ){
		nBare = nBody;
	}
	{
		/* The handler and error_get_last() take the BARE sentence and the line
		 * as their own fields; only the printed copies carry php's
		 * ` in FILE on line N` tail, which the caller has already appended to
		 * zBody. */
		SyString *pFile = (SyString *)SySetPeek(&pVm->aFiles);
		if( iErr == 2 /* E_WARNING */ || iErr == 8 /* E_NOTICE */
		 || iErr == 8192 /* E_DEPRECATED */ ){
			if( !VmInvokeErrorHandler(pVm,iErr,zBare,(sxi32)nBare,pFile,(sxi32)nLine) ){
				SyBlobRelease(&sHold);
				return SXRET_OK;
			}
			/* The handler may have moved the file stack (its own include) and it
			 * may have written the copy's backing store's neighbours; re-read
			 * both before they are used again. */
			zBody = (const char *)SyBlobData(&sHold);
			zBare = zBody;
			pFile = (SyString *)SySetPeek(&pVm->aFiles);
		}
		if( !VmRecordLastError(&(*pVm),iErr,zBare,nBare,pFile,nLine) ){
			SyBlobRelease(&sHold);
			return SXRET_OK;
		}
	}
	/*
	 * A host that has said nothing about the level leaves iErrMask at zero, which
	 * must not be read as `error_reporting(0)`. bErrMaskSet says whether anybody
	 * has spoken; until somebody has, the pre-mask behaviour (report it) stands.
	 * The CLI speaks before it compiles -- PH7_CONFIG_ERR_REPORT and the -d/-c
	 * queue are engine-level, so the main script's OWN compile is already gated --
	 * and an embedder that configures nothing still gets the fallback.
	 */
	if( pVm->bErrMaskSet && !VmErrReportWants(pVm,iErr) ){
		SyBlobRelease(&sHold);
		return SXRET_OK;
	}
	if( pVm->nErrSuppress > 0 && iErr != 1 /* E_ERROR */ && iErr != 4 /* E_PARSE */
	 && iErr != 64 /* E_COMPILE_ERROR */ ){
		/* A unit compiled inside `@` -- `@include 'x.php'`, an autoloader called
		 * from `@class_exists()` -- compiles under the expression's suppression, as
		 * php's does: the handler and error_get_last() have already seen it, and
		 * nothing is printed. php 8's `@` never hides a fatal. */
		SyBlobRelease(&sHold);
		return SXRET_OK;
	}
	if( pVm->bLogErrors ){
		SyBlobInit(&sCopy,&pVm->sAllocator);
		SyBlobFormat(&sCopy,"PHP %s:  ",zLabel);
		SyBlobAppend(&sCopy,zBody,nBody);
		/* Same order VmErrConsumer takes at run time: the error stream, then the
		 * output one for an embedder that wired only that, then the engine's. */
		/* A compile diagnostic owes the `error_log` destination the same copy a
		 * runtime one does: a bootstrap that sets the directive from php.ini has
		 * it in hand before the unit compiles. */
		if( PH7_VmErrorLogToFile(pVm,(const char *)SyBlobData(&sCopy),SyBlobLength(&sCopy)) ){
			rc = SXRET_OK;
		}else{
			rc = VmWriteCompileCopy(&(*pVm),
				pVm->sVmErrConsumer.xConsumer ? &pVm->sVmErrConsumer : VmCompileDisplaySink(pVm),
				&sCopy,0);
		}
		SyBlobRelease(&sCopy);
	}
	if( pVm->iDisplayErrors != PH7_DISPLAY_ERRORS_OFF ){
		int bErrStream = pVm->iDisplayErrors == PH7_DISPLAY_ERRORS_STDERR && !pVm->bHtmlErrors;
		sxi32 rc2;
		if( VmXmlrpcDisplay(pVm,VmCompileDisplaySink(pVm),zLabel,zBody,nBody,0,0,0,&rc2) ){
			return rc == SXRET_OK ? rc2 : rc;
		}
		SyBlobInit(&sCopy,&pVm->sAllocator);
		if( !bErrStream ){
			VmDisplayPrepend(pVm,&sCopy);
		}
		if( pVm->bHtmlErrors ){
			/* php escapes an E_ERROR's or an E_PARSE's message, not a compile
			 * error's or a compile warning's. */
			VmHtmlDisplayFromBody(&sCopy,zLabel,zBody,nBody,iErr == 1 || iErr == 4);
		}else{
			if( !bErrStream ){
				/* php's text-mode display copy is prefixed with a blank line */
				SyBlobAppend(&sCopy,"\n",sizeof(char));
			}
			SyBlobFormat(&sCopy,"%s: ",zLabel);
			SyBlobAppend(&sCopy,zBody,nBody);
		}
		/* `display_errors=stderr` sends the display copy down the SAME channel the
		 * log copy takes, and it is not program output there: no output tracking. */
		rc2 = VmWriteCompileCopy(&(*pVm),
			bErrStream
				? (pVm->sVmErrConsumer.xConsumer ? &pVm->sVmErrConsumer : (ph7_output_consumer *)0)
				: VmCompileDisplaySink(pVm),
			&sCopy,!bErrStream);
		SyBlobRelease(&sCopy);
		if( rc == SXRET_OK ){
			rc = rc2;
		}
	}
	SyBlobRelease(&sHold);
	return rc;
}
PH7_PRIVATE sxi32 PH7_VmFatalError(ph7_vm *pVm,const char *zFormat,...)
{
	SyBlob sMsg,sOut;
	SyString *pFile;
	sxu32 nLine;
	va_list ap;
	if( pVm->nSpeculative > 0 ){
		/* See PH7_VmThrowError: nothing a speculative evaluation raises is observable. */
		pVm->nSpecDiag++;
		return SXRET_OK;
	}
	pFile = (SyString *)SySetPeek(&pVm->aFiles);
	nLine = VmDiagnosticWhere(&(*pVm),&pFile);
	SyBlobInit(&sMsg,&pVm->sAllocator);
	va_start(ap,zFormat);
	SyBlobFormatAp(&sMsg,zFormat,ap);
	va_end(ap);
	VmRecordLastError(&(*pVm),1 /* E_ERROR */,(const char *)SyBlobData(&sMsg),
		SyBlobLength(&sMsg),pFile,nLine);
	if( pVm->bErrReport && (pVm->iErrMask & 1) != 0 ){
		SyBlobInit(&sOut,&pVm->sAllocator);
		SyBlobAppend(&sOut,SyBlobData(&sMsg),SyBlobLength(&sMsg));
		VmDiagnosticLocation(&sOut,pFile,nLine);
		/* A builtin running in this activation raised it (class_alias()): php's
		 * trace names that call as its #0. */
		PH7_GenAppendFatalTrace(&(*pVm),&sOut,
			pVm->bFatalNoTrace ? PH7_FATAL_TRACE_NONE
			: (pVm->pNativeCall && pVm->pNativeCall->pFrame == (void *)pVm->pFrame)
				? PH7_FATAL_TRACE_NATIVE : PH7_FATAL_TRACE_RUNTIME);
		VmEmitFatalReport(&(*pVm),"Fatal error",
			(const char *)SyBlobData(&sOut),SyBlobLength(&sOut));
		SyBlobRelease(&sOut);
	}
	SyBlobRelease(&sMsg);
	return SXRET_OK;
}
PH7_PRIVATE sxi32 VmErrorFormat(ph7_vm *pVm,sxi32 iErr,const char *zFormat,...)
{
	va_list ap;
	sxi32 rc;
	va_start(ap,zFormat);
	rc = VmThrowErrorAp(&(*pVm),0,iErr,zFormat,ap);
	va_end(ap);
	return rc;
}
/*
 * php prefixes an argument diagnostic with the class the callee belongs to: the
 * owner the caller already knows for a METHOD, and for a CLOSURE the class it was
 * WRITTEN inside -- `C::{closure:C::m():5}`, which php reads off the function's own
 * scope and PHL records at compile time. Appends `Name::` and answers 1 when there
 * is one.
 */
/*
 * The owner NAME an argument diagnostic prefixes the callee with, in FULL (an
 * anonymous class's carries its NUL; the two callers below differ over what they
 * do with it). NULL when the callee has no owner.
 */
static SyString * VmArgOwnerName(ph7_vm *pVm,ph7_class *pOwnerClass,ph7_vm_func *pCallee)
{
	SyString *pName = 0;
	if( pOwnerClass ){
		pName = &pOwnerClass->sName;
	}else if( pCallee ){
		/* A closure's scope is REBINDABLE (`Closure::bind($c, null, B::class)`), and
		 * php reports the scope it is running under -- which the frame records. The
		 * declared one is the answer when there is no frame of the callee's to ask,
		 * or when nothing rebound it. */
		VmFrame *pFrame = pVm->pFrame ? VmSkipExceptionFrames(pVm->pFrame) : 0;
		if( pFrame && pFrame->pUserData == (void *)pCallee && pFrame->pBoundScope ){
			pName = &pFrame->pBoundScope->sName;
		}else if( SyStringLength(&pCallee->sClosureScope) > 0 ){
			pName = &pCallee->sClosureScope;
		}
	}
	return pName;
}
/* The name plus php's `::`, cut at the NUL an anonymous class carries -- this is the
 * spelling of the family that prints the class and the method as SEPARATE `%s`
 * (`Too few arguments to function class@anonymous::need()`). */
static int VmArgOwnerPrefix(ph7_vm *pVm,SyBlob *pOut,ph7_class *pOwnerClass,ph7_vm_func *pCallee)
{
	SyString *pName = VmArgOwnerName(&(*pVm),pOwnerClass,pCallee);
	sxu32 nPos;
	if( pName == 0 ){
		return 0;
	}
	if( SyByteFind(pName->zString,pName->nByte,0,&nPos) != SXRET_OK ){
		nPos = pName->nByte;
	}
	SyBlobAppend(pOut,pName->zString,nPos);
	SyBlobAppend(pOut,"::",sizeof("::")-1);
	return 1;
}
/*
 * php's name for the callee in the `Argument #N ...` family: `Class::method`, or the
 * bare function/closure name when there is no owner class. php builds it as ONE
 * string (get_active_function_or_method_name()) and then prints it with `%s`, so an
 * ANONYMOUS owner's NUL cuts the `::method` off with it -- the message php really
 * prints is `class@anonymous(): Argument #1 ($i) must be of type int, string given`,
 * and it says exactly that for every method of that class, __invoke and a closure
 * declared in one of its methods included.
 *
 * Reproduced rather than tidied: it is what php's output says, and a library's
 * expected output has it. The neighbouring diagnostics that print the class and the
 * method as SEPARATE `%s` keep both halves -- `Too few arguments to function
 * class@anonymous::need()`, `class@anonymous::ret(): Return value must be of type` --
 * which is why this is one family's helper and not a rule about class names.
 */
static void VmArgFuncLabel(ph7_vm *pVm,SyBlob *pOut,ph7_class *pOwnerClass,
	ph7_vm_func *pCallee,const char *zShow,int nShow)
{
	SyString *pOwner = VmArgOwnerName(&(*pVm),pOwnerClass,pCallee);
	sxu32 nPos;
	if( pOwner && SyByteFind(pOwner->zString,pOwner->nByte,0,&nPos) == SXRET_OK ){
		/* Anonymous owner: php's `%s` stops inside the class name, so the `::method`
		 * it assembled behind the NUL is never printed. */
		SyBlobAppend(pOut,pOwner->zString,nPos);
		return;
	}
	if( pOwner ){
		SyBlobAppend(pOut,pOwner->zString,pOwner->nByte);
		SyBlobAppend(pOut,"::",sizeof("::")-1);
	}
	if( nShow > 0 ){
		SyBlobAppend(pOut,zShow,(sxu32)nShow);
	}
}
/*
 * Where php reports an argument refusal: INSIDE the callee, on the refused
 * parameter's own declaration line -- the RECV opcode that refuses it carries that
 * line and runs in the callee's op array, whatever door the call came through.
 * PHL stamped the call's line instead, so every such getLine() named the caller
 * (and a fiber body's or a generator's, bound before its frame exists, the
 * caller's file too). An INTERNAL callee (a prelude builtin) is left alone: php
 * has no frame for one and reports its refusals at the call.
 *
 * pName selects the formal by name; NULL is a variadic-collected element, which
 * belongs to the last formal. iFormal (0-based) is used when pName is NULL and
 * bByIndex is set.
 */
static void VmArgSiteArm(ph7_vm *pVm,ph7_vm_func *pCallee,SyString *pName,sxu32 iFormal,int bByIndex)
{
	ph7_vm_func_arg *aFormal;
	ph7_vm_func_arg *pFormal = 0;
	sxu32 nFormal;
	sxu32 n;
	if( pCallee == 0 || (pCallee->iFlags & VM_FUNC_INTERNAL) ){
		return;
	}
	aFormal = (ph7_vm_func_arg *)SySetBasePtr(&pCallee->aArgs);
	nFormal = SySetUsed(&pCallee->aArgs);
	if( nFormal < 1 ){
		return;
	}
	if( pName ){
		for( n = 0 ; n < nFormal ; n++ ){
			if( SyStringCmp(&aFormal[n].sName,pName,SyMemcmp) == 0 ){
				pFormal = &aFormal[n];
				break;
			}
		}
	}else if( bByIndex ){
		if( iFormal < nFormal ){
			pFormal = &aFormal[iFormal];
		}
	}else if( aFormal[nFormal - 1].iFlags & VM_FUNC_ARG_VARIADIC ){
		pFormal = &aFormal[nFormal - 1];
	}
	if( pFormal == 0 || pFormal->nLine == 0 ){
		return;
	}
	pVm->nArgSiteLine = pFormal->nLine;
	pVm->pArgSiteFile = &pCallee->sFile;
}
static void VmArgSiteDisarm(ph7_vm *pVm)
{
	pVm->nArgSiteLine = 0;
	pVm->pArgSiteFile = 0;
}
/*
 * The CALL SITE php names in an argument diagnostic: the `called in FILE on line
 * N` tail of a TypeError, and the `in FILE on line N` of an ArgumentCountError.
 * It is the CALLER's position -- which the callee's frame recorded for itself when
 * it was entered (VmEnterFrame). PHL read the top of the INCLUDE stack, and the
 * count error had a hard-coded line 1, so every one of these raised inside a
 * vendor package named the entry script and an arbitrary line.
 *
 * The top frame is only the callee's when the raise happens AFTER VmEnterFrame; a
 * generator/fiber argument install runs before one is pushed, so the identity is
 * checked rather than assumed. With no frame of the callee's to read, the position
 * running right now IS the call site, which is what the fallback names.
 */
static void VmArgCallSite(ph7_vm *pVm,ph7_vm_func *pCallee,SyString **ppFile,sxu32 *pnLine)
{
	VmFrame *pFrame = pVm->pFrame ? VmSkipExceptionFrames(pVm->pFrame) : 0;
	*ppFile = 0;
	*pnLine = pVm->nCurLine;
	if( pCallee && pFrame && pFrame->pUserData == (void *)pCallee ){
		if( SyStringLength(&pFrame->sCallFile) > 0 ){
			*ppFile = &pFrame->sCallFile;
		}
		if( pFrame->nCallLine ){
			*pnLine = pFrame->nCallLine;
		}
	}
	if( *ppFile == 0 ){
		*ppFile = PH7_VmExecutingUnitFile(pVm);
	}
}
/*
 * TRUE when the callee's own activation was entered by an INTERNAL function reaching
 * for a userland callback -- `array_map`, `usort`, `preg_replace_callback`, an
 * autoloader, a shutdown function. php reads prev_execute_data and asks whether it is
 * USER code, without walking past it, so such a callback's argument diagnostics carry
 * no `, called in FILE on line N` tail at all. PHL walked to the nearest userland frame
 * instead and so always found one -- the `array_map(...)` line, which php never prints.
 *
 * php's two callback FORWARDS are not exceptions to the rule: its compiler elides the
 * frame for `call_user_func()`/`call_user_func_array()`, so the frame above the callee
 * IS the userland caller and the tail belongs. The same latch that says so here says it
 * for the binding mode and the too-few wording (VM_FRAME_NATIVE_CALLER).
 */
static int VmArgCallerIsNative(ph7_vm *pVm,ph7_vm_func *pCallee)
{
	VmFrame *pFrame = pVm->pFrame ? VmSkipExceptionFrames(pVm->pFrame) : 0;
	return pCallee && pFrame && pFrame->pUserData == (void *)pCallee
		&& (pFrame->iFlags & VM_FRAME_NATIVE_CALLER) != 0;
}
/*
 * Throw a TypeError exception from within the VM execution loop.
 * Used for user-defined function type hint violations (e.g. object type hint).
 */
PH7_PRIVATE sxi32 VmThrowTypeErrorForArg(ph7_vm *pVm,ph7_class *pOwnerClass,ph7_vm_func *pCallee,sxu32 nArg,SyString *pArgName,const char *zExpected,const char *zGiven)
{
	ph7_class *pClass;
	ph7_class_instance *pThis;
	ph7_class_method *pCons;
	ph7_value sArg;
	ph7_value *apArg[1];
	SyBlob sMsg;
	SyString sMsgStr;
	SyString *pFuncName = &pCallee->sName;
	VmFrame *pFrame;
	sxi32 rc;
	pClass = PH7_VmExtractClass(&(*pVm),"TypeError",sizeof("TypeError")-1,TRUE,0);
	if( pClass == 0 ){
		return PH7_ABORT;
	}
	VmArgSiteArm(&(*pVm),pCallee,pArgName,0,0);
	pThis = PH7_NewClassInstance(&(*pVm),pClass);
	VmArgSiteDisarm(&(*pVm));
	if( pThis == 0 ){
		return PH7_ABORT;
	}
	SyBlobInit(&sMsg,&pVm->sAllocator);
	/* PHP qualifies a method's type-error with its declaring class ("Class::m()"); a free
	 * function uses the bare name. pOwnerClass is NULL for free functions/closures. */
	/* A NULL pArgName omits the ` ($name)` clause: php drops the parameter name
	 * for a VARIADIC-collected element (many values share the one variadic
	 * formal, so no single name applies) — "Argument #2 must be of type …". */
	if( pOwnerClass ){
		/* A property hook is named after its PROPERTY, never after the method
		 * PHL synthesizes for it (`C::$p::set`, not `C::__phl_hook_set_p`). */
		SyBlob sHook;
		SyBlobInit(&sHook,&pVm->sAllocator);
		if( PH7_VmHookFuncName(pOwnerClass,pCallee,&sHook) ){
			if( pArgName ){
				SyBlobFormat(&sMsg,"%.*s(): Argument #%u ($%z) must be of type %s, %s given",
					(int)SyBlobLength(&sHook),(const char *)SyBlobData(&sHook),
					nArg,pArgName,zExpected,zGiven);
			}else{
				SyBlobFormat(&sMsg,"%.*s(): Argument #%u must be of type %s, %s given",
					(int)SyBlobLength(&sHook),(const char *)SyBlobData(&sHook),
					nArg,zExpected,zGiven);
			}
			SyBlobRelease(&sHook);
			goto ArgMsgBuilt;
		}
		SyBlobRelease(&sHook);
		VmArgFuncLabel(pVm,&sMsg,pOwnerClass,pCallee,
			SyStringData(pFuncName),(int)SyStringLength(pFuncName));
		if( pArgName ){
			SyBlobFormat(&sMsg,"(): Argument #%u ($%z) must be of type %s, %s given",
				nArg,pArgName,zExpected,zGiven);
		}else{
			SyBlobFormat(&sMsg,"(): Argument #%u must be of type %s, %s given",
				nArg,zExpected,zGiven);
		}
	}else{
		/* A closure's internal lookup key ("[closure_3]") is not what php shows. */
		const char *zShow = 0;
		int nShow = PH7_VmFuncDisplayName(pVm,pCallee,&zShow);
		VmArgFuncLabel(pVm,&sMsg,0,pCallee,zShow,nShow);
		if( pArgName ){
			SyBlobFormat(&sMsg,"(): Argument #%u ($%z) must be of type %s, %s given",
				nArg,pArgName,zExpected,zGiven);
		}else{
			SyBlobFormat(&sMsg,"(): Argument #%u must be of type %s, %s given",
				nArg,zExpected,zGiven);
		}
	}
ArgMsgBuilt:
	/* php appends the CALL SITE to a userland callee's type error — internal
	 * (hosted C) functions get the bare message, and so does a callback an internal
	 * function reached for, whose caller frame is that builtin's rather than user
	 * code. nCurLine is the line of the call instruction being bound, which is
	 * exactly php's "called in". */
	if( (pCallee->iFlags & VM_FUNC_INTERNAL) == 0 && !VmArgCallerIsNative(pVm,pCallee) ){
		SyString *pCallFile;
		sxu32 nCallLine;
		VmArgCallSite(pVm,pCallee,&pCallFile,&nCallLine);
		if( pCallFile && pCallFile->nByte > 0 ){
			SyBlobFormat(&sMsg,", called in %z on line %u",pCallFile,nCallLine);
		}
	}
	pCons = PH7_ClassExtractMethod(pClass,"__construct",sizeof("__construct")-1);
	if( pCons ){
		SyStringInitFromBuf(&sMsgStr,(const char *)SyBlobData(&sMsg),SyBlobLength(&sMsg));
		PH7_MemObjInitFromString(&(*pVm),&sArg,&sMsgStr);
		apArg[0] = &sArg;
		PH7_VmCallClassMethod(&(*pVm),pThis,pCons,0,1,apArg);
		PH7_MemObjRelease(&sArg);
	}
	SyBlobRelease(&sMsg);
	pFrame = pVm->pFrame;
	if( pFrame ){
		pFrame = VmSkipExceptionFrames(pFrame);
		pFrame->iFlags |= VM_FRAME_THROW;
	}
	rc = VmThrowException(&(*pVm),pThis);
	PH7_ClassInstanceUnref(pThis);
	if( rc == SXERR_ABORT ){
		return PH7_ABORT;
	}
	return PH7_EXCEPTION;
}
/*
 * Type-check (and weak-mode coerce, in place) ONE element collected into a
 * variadic parameter — the shared per-element enforcement for BOTH the
 * positional and the named-argument binding paths of OP_CALL.
 *
 * nArgPos is php's 1-based argument number for the message: a positional
 * element uses its overall call position; a NAMED element always reports
 * (total positional args) + 1, whichever named element fails. The `($name)`
 * clause is omitted (pArgName = 0): many values share the one variadic
 * formal, so no single parameter name applies.
 *
 * Returns SXRET_OK when the element passes (possibly coerced), PH7_ABORT or
 * PH7_EXCEPTION after throwing php's TypeError otherwise.
 */
PH7_PRIVATE sxi32 VmVariadicElementTypeCheck(ph7_vm *pVm,ph7_class *pSelfHint,ph7_vm_func *pCallee,
	ph7_vm_func_arg *pFormal,ph7_value *pVal,sxu32 nArgPos,int bCallIsStrict)
{
	sxi32 rc;
	if( pFormal->iFlags & VM_FUNC_ARG_UNION ){
		if( VmCoerceToUnion(&(*pVm), pVal, &pFormal->aUnionAlts,
			(pFormal->iFlags & VM_FUNC_ARG_NULLABLE) ? 1 : 0, bCallIsStrict, pSelfHint) != SXRET_OK ){
			const char *zGiven;
			const char *zExpected = "union";
			char zBuf[128];
			char zTypeBuf[128];
			if( pVal->iFlags & MEMOBJ_OBJ ){
				zGiven = VmFormatValueClassName(pVal,zBuf,sizeof(zBuf));
			}else if( pVal->iFlags & MEMOBJ_NULL ){
				zGiven = "null";
			}else{
				zGiven = VmValueGivenName(pVal,zBuf,sizeof(zBuf));
			}
			if( SyStringLength(&pFormal->sTypeName) > 0 ){
				zExpected = VmHintTextResolvedEx(&(*pVm),&pFormal->sTypeName,pSelfHint,
					PH7_HINT_TEXT_ITERABLE|PH7_HINT_TEXT_STATIC|PH7_HINT_TEXT_ANON,zTypeBuf,sizeof(zTypeBuf));
			}
			rc = VmThrowTypeErrorForArg(&(*pVm),pSelfHint,pCallee,nArgPos,0,zExpected,zGiven);
			return (rc == PH7_ABORT) ? PH7_ABORT : PH7_EXCEPTION;
		}
		return SXRET_OK;
	}
	if( pFormal->nType < 1
	 || ((pFormal->iFlags & VM_FUNC_ARG_NULLABLE) && (pVal->iFlags & MEMOBJ_NULL)) ){
		return SXRET_OK;
	}
	if( pFormal->nType == SXU32_HIGH ){
		/* Class or pseudo-type (true/false/iterable/mixed) hint — enforced
		 * per element exactly like the non-variadic paths. */
		SyString *pName = &pFormal->sClass;
		ph7_class *pClass;
		int rcPseudo = VmCheckPseudoType(&(*pVm),pVal,pName);
		if( rcPseudo == 0 ){
			/* Recognised pseudo-type; value mismatches */
			char zTypeBuf[128],zGivenBuf[128];
			rc = VmThrowTypeErrorForArg(&(*pVm),pSelfHint,pCallee,nArgPos,0,
				VmClassHintTypeName(pName,0,
					(pFormal->iFlags & VM_FUNC_ARG_NULLABLE) != 0,zTypeBuf,sizeof(zTypeBuf)),
				VmValueGivenName(pVal,zGivenBuf,sizeof(zGivenBuf)));
			return (rc == PH7_ABORT) ? PH7_ABORT : PH7_EXCEPTION;
		}
		/* rcPseudo==1 -> matched pseudo-type (accept); -1 -> real class, put
		 * through the shared VmClassHintMatches rule (self/parent/static,
		 * interface/abstract hints via iLoadable=FALSE, and a name that resolves
		 * to nothing). Non-nullable here — the guard above skips nullable+null —
		 * so ANY non-object is a TypeError, matching php. */
		pClass = 0;
		if( rcPseudo != 1 && !VmClassHintMatches(&(*pVm),pName,pSelfHint,pVal,&pClass) ){
			char zTypeBuf[128],zGivenBuf[128];
			rc = VmThrowTypeErrorForArg(&(*pVm),pSelfHint,pCallee,nArgPos,0,
				VmClassHintTypeName(pName,pClass,
					(pFormal->iFlags & VM_FUNC_ARG_NULLABLE) != 0,zTypeBuf,sizeof(zTypeBuf)),
				VmValueGivenName(pVal,zGivenBuf,sizeof(zGivenBuf)));
			return (rc == PH7_ABORT) ? PH7_ABORT : PH7_EXCEPTION;
		}
		return SXRET_OK;
	}
	if( (pVal->iFlags & pFormal->nType) == 0 ){
		if( pFormal->nType == MEMOBJ_OBJ ){
			char zGivenBuf[128];
			rc = VmThrowTypeErrorForArg(&(*pVm),pSelfHint,pCallee,nArgPos,0,
				"object",VmValueGivenName(pVal,zGivenBuf,sizeof(zGivenBuf)));
			return (rc == PH7_ABORT) ? PH7_ABORT : PH7_EXCEPTION;
		}
		if( VmEnforceScalarType(pVal, pFormal->nType, bCallIsStrict) != SXRET_OK ){
			char zTypeBuf[128];
			char zGivenBuf[128];
			rc = VmThrowTypeErrorForArg(&(*pVm),pSelfHint,pCallee,nArgPos,0,
				VmScalarTypeName(pFormal->nType, &pFormal->sTypeName, zTypeBuf, sizeof(zTypeBuf)),
				VmValueGivenName(pVal,zGivenBuf,sizeof(zGivenBuf)));
			return (rc == PH7_ABORT) ? PH7_ABORT : PH7_EXCEPTION;
		}
	}else{
		/* Mask matched — an int variadic accepting a whole-real materializes
		 * it as a genuine int (php: f(int ...$a) with 1.0 collects int(1)). */
		VmMaterializeIntTyped(pVal,pFormal->nType);
	}
	return SXRET_OK;
}
/*
 * Count php's REQUIRED arity for a user function: formals up to and including
 * the LAST one with no default value (php 8 treats an optional declared
 * before a required parameter as implicitly required), excluding a trailing
 * variadic. Also reports the total non-variadic formal count so callers can
 * pick php's wording — "exactly N expected" when required == total,
 * "at least N" when trailing optionals exist.
 */
PH7_PRIVATE sxu32 VmFuncRequiredArgCount(ph7_vm_func *pFunc,sxu32 *pnNonVariadic)
{
	ph7_vm_func_arg *aFormal = (ph7_vm_func_arg *)SySetBasePtr(&pFunc->aArgs);
	sxu32 nFormal = SySetUsed(&pFunc->aArgs);
	sxu32 nRequired = 0;
	sxu32 n;
	if( nFormal > 0 && (aFormal[nFormal - 1].iFlags & VM_FUNC_ARG_VARIADIC) ){
		nFormal--;
	}
	for( n = 0 ; n < nFormal ; ++n ){
		if( SySetUsed(&aFormal[n].aByteCode) < 1 ){
			nRequired = n + 1;
		}
	}
	*pnNonVariadic = nFormal;
	return nRequired;
}
/*
 * Throw php's catchable ArgumentCountError for a user function/method called
 * with too few arguments:
 *   Too few arguments to function C::f(), N passed in FILE on line L and
 *   {exactly|at least} M expected
 * php embeds the CALL SITE's file+line mid-message; VmInstr carries no line
 * info yet (the runtime line-tracking gate), so the line is a
 * fixed 1 — the SHAPE stays php-exact for --EXPECTF-- tests and self-heals
 * when line tracking lands. bCallSite=FALSE omits the segment entirely,
 * matching php for Fiber::start() (no userland call site in the message).
 */
PH7_PRIVATE sxi32 VmThrowTooFewArgs(ph7_vm *pVm,ph7_class *pOwnerClass,SyString *pFuncName,
	ph7_vm_func *pCallee,sxu32 nPassed,sxu32 nRequired,sxu32 nNonVariadic,int bCallSite)
{
	static const SyString sUnknown = { "unknown", sizeof("unknown") - 1 };
	SyBlob sMsg;
	sxi32 rc;
	/* A CLOSURE has no name of its own: php calls it `{closure:file:line}` (or
	 * `{closure:enclosing():line}` for one written inside a function), and this
	 * message was the last of the four argument diagnostics still printing the
	 * engine's internal `[closure_N]` instead. */
	{
		const char *zShow = 0;
		int nShow = PH7_VmFuncDisplayName(pVm,pCallee,&zShow);
		if( nShow < 1 ){
			zShow = SyStringData(pFuncName);
			nShow = (int)SyStringLength(pFuncName);
		}
		SyBlobInit(&sMsg,&pVm->sAllocator);
		SyBlobAppend(&sMsg,"Too few arguments to function ",sizeof("Too few arguments to function ")-1);
		VmArgOwnerPrefix(pVm,&sMsg,pOwnerClass,pCallee);
		SyBlobFormat(&sMsg,"%.*s(), %u passed",nShow,zShow,nPassed);
	}
	if( bCallSite ){
		SyString *pFile;
		sxu32 nCallLine;
		VmArgCallSite(pVm,pCallee,&pFile,&nCallLine);
		SyBlobFormat(&sMsg," in %z on line %u",
			(pFile && pFile->nByte > 0) ? (const SyString *)pFile : &sUnknown,nCallLine);
	}
	SyBlobFormat(&sMsg," and %s %u expected",
		nRequired >= nNonVariadic ? "exactly" : "at least",nRequired);
	/* php raises it from the RECV of the first parameter nobody passed. */
	VmArgSiteArm(pVm,pCallee,0,nPassed,1);
	/* VmThrowBuiltinError consumes (releases) sMsg */
	rc = VmThrowBuiltinError(pVm,"ArgumentCountError",sizeof("ArgumentCountError")-1,&sMsg);
	VmArgSiteDisarm(pVm);
	return rc;
}
/*
 * Throw php's catchable Error for a by-reference parameter handed something that
 * cannot be referenced:
 *   C::m(): Argument #1 ($x) could not be passed by reference
 * php refuses this at the CALL, before the callee's ZPP runs, and it decides from
 * the argument's compile-time SHAPE (VmCallArgMap.nNonLvalMask) rather than from
 * the value that arrived. The class prefix follows the same rule as the too-few
 * ArgumentCountError above — php names the method's owner, and PHL used to report
 * the bare `m()`.
 */
/*
 * php's `X(): Argument #N ($p) must be passed by reference, value given` — a WARNING,
 * raised where a by-REFERENCE parameter is handed something the site cannot alias, and
 * then the callee operates on a copy. Two sites reach it: call_user_func_array(), whose
 * argument-array element is a plain VALUE rather than a reference, and Fiber::start(),
 * whose own `...$args` are by value whatever the body declares. The callee is named the
 * way every other argument diagnostic names it — a method with its class, a closure with
 * php's `{closure:file:line}`.
 */
PH7_PRIVATE void PH7_VmWarnByRefValueGiven(ph7_vm *pVm,ph7_class *pOwnerClass,
	ph7_vm_func *pCallee,sxu32 nArgPos,SyString *pArgName)
{
	const char *zShow = 0;
	int nShow = PH7_VmFuncDisplayName(&(*pVm),pCallee,&zShow);
	if( pOwnerClass && pCallee && (pCallee->iFlags & VM_FUNC_CLASS_METHOD) && pCallee->pUserData
	 && (((ph7_class *)pCallee->pUserData)->iFlags & PH7_CLASS_TRAIT) == 0 ){
		/* php names the method's DECLARING class (`P::cb()` reached through a child
		 * instance); a trait's method is named for the class that uses it */
		pOwnerClass = (ph7_class *)pCallee->pUserData;
	}
	/* A NULL pArgName omits the ` ($name)` clause, php's wording for an element
	 * collected by a by-ref VARIADIC tail: many values share one formal, so no
	 * single name applies (the refusal message splits the same way). */
	if( pOwnerClass && pArgName ){
		VmErrorFormat(&(*pVm),PH7_CTX_WARNING,
			"%z::%.*s(): Argument #%u ($%z) must be passed by reference, value given",
			&pOwnerClass->sDisp,nShow,zShow,nArgPos,pArgName);
	}else if( pOwnerClass ){
		VmErrorFormat(&(*pVm),PH7_CTX_WARNING,
			"%z::%.*s(): Argument #%u must be passed by reference, value given",
			&pOwnerClass->sDisp,nShow,zShow,nArgPos);
	}else if( pArgName ){
		VmErrorFormat(&(*pVm),PH7_CTX_WARNING,
			"%.*s(): Argument #%u ($%z) must be passed by reference, value given",
			nShow,zShow,nArgPos,pArgName);
	}else{
		VmErrorFormat(&(*pVm),PH7_CTX_WARNING,
			"%.*s(): Argument #%u must be passed by reference, value given",
			nShow,zShow,nArgPos);
	}
}
PH7_PRIVATE sxi32 VmThrowByRefRefusal(ph7_vm *pVm,ph7_class *pOwnerClass,SyString *pFuncName,
	ph7_vm_func *pCallee,sxu32 nArgPos,SyString *pArgName)
{
	SyBlob sMsg;
	const char *zShow = 0;
	int nShow = PH7_VmFuncDisplayName(pVm,pCallee,&zShow);
	if( nShow < 1 ){
		zShow = SyStringData(pFuncName);
		nShow = (int)SyStringLength(pFuncName);
	}
	SyBlobInit(&sMsg,&pVm->sAllocator);
	VmArgFuncLabel(pVm,&sMsg,pOwnerClass,pCallee,zShow,nShow);
	SyBlobFormat(&sMsg,"(): Argument #%u ($%z) could not be passed by reference",
		nArgPos,pArgName);
	return PH7_VmThrowCallSiteError(pVm,pCallee,&sMsg);
}
/*
 * Throw an Error php raises while SENDING a call's arguments -- a by-reference
 * parameter refusing a non-variable, $GLOBALS -- which is before the callee has a
 * frame: its trace starts at the caller. OP_CALL pushes pCallee's frame before it
 * binds, so that frame, when it is the current one, is left off the trace.
 * Consumes (releases) pMsg, as VmThrowBuiltinError does.
 */
PH7_PRIVATE sxi32 PH7_VmThrowCallSiteError(ph7_vm *pVm,ph7_vm_func *pCallee,SyBlob *pMsg)
{
	VmFrame *pSaved = pVm->pTraceSkipFrame;
	sxi32 rc;
	if( pVm->pFrame && pVm->pFrame->pParent && pVm->pFrame->pUserData == (void *)pCallee ){
		pVm->pTraceSkipFrame = pVm->pFrame;
	}
	rc = VmThrowBuiltinError(pVm,"Error",sizeof("Error")-1,pMsg);
	pVm->pTraceSkipFrame = pSaved;
	return rc;
}
/*
 * Throw php's ArgumentCountError for an INTERNAL (builtin-chunk) method
 * called with too few arguments, in php's ZPP wording:
 *   ReflectionProperty::__construct() expects exactly 2 arguments, 0 given
 * (php words internal callables this way — no call-site segment, argument(s)
 * pluralized on the expected count).
 *
 * nMaxDeclared is the TOTAL formal count, variadic tail included — php's ZPP
 * says "exactly" only when the callable accepts no more than it requires, and
 * a variadic tail leaves no maximum at all (`max()` is "at least 1"). That is
 * NOT the user-function rule VmThrowTooFewArgs applies: php words
 * `function f($a, ...$b)` as "exactly 1 expected", ignoring the variadic.
 */
PH7_PRIVATE sxi32 VmThrowBuiltinTooFewArgs(ph7_vm *pVm,ph7_class *pOwnerClass,SyString *pFuncName,
	sxu32 nPassed,sxu32 nRequired,sxu32 nMaxDeclared)
{
	SyBlob sMsg;
	const char *zKind = (nRequired >= nMaxDeclared) ? "exactly" : "at least";
	const char *zPlural = (nRequired == 1) ? "" : "s";
	SyBlobInit(&sMsg,&pVm->sAllocator);
	if( pOwnerClass ){
		SyBlobFormat(&sMsg,"%z::%z() expects %s %u argument%s, %u given",
			&pOwnerClass->sDisp,pFuncName,zKind,nRequired,zPlural,nPassed);
	}else{
		SyBlobFormat(&sMsg,"%z() expects %s %u argument%s, %u given",
			pFuncName,zKind,nRequired,zPlural,nPassed);
	}
	/* VmThrowBuiltinError consumes (releases) sMsg */
	return VmThrowBuiltinError(pVm,"ArgumentCountError",sizeof("ArgumentCountError")-1,&sMsg);
}
/*
 * php's ArgumentCountError for an INTERNAL (builtin-chunk) callable handed too
 * MANY arguments, in php's ZPP wording:
 *   count_chars() expects at most 2 arguments, 3 given
 * "exactly" when the bounds coincide, "at most" when optional parameters make
 * them differ; the plural follows the MAXIMUM, so a zero-parameter builtin
 * reports "exactly 0 arguments". A variadic tail leaves php no maximum at all,
 * so the caller must not route such a callee here.
 */
PH7_PRIVATE sxi32 VmThrowBuiltinTooManyArgs(ph7_vm *pVm,ph7_class *pOwnerClass,SyString *pFuncName,
	sxu32 nPassed,sxu32 nMax,sxu32 nRequired)
{
	SyBlob sMsg;
	const char *zKind = (nRequired >= nMax) ? "exactly" : "at most";
	const char *zPlural = (nMax == 1) ? "" : "s";
	SyBlobInit(&sMsg,&pVm->sAllocator);
	if( pOwnerClass ){
		SyBlobFormat(&sMsg,"%z::%z() expects %s %u argument%s, %u given",
			&pOwnerClass->sDisp,pFuncName,zKind,nMax,zPlural,nPassed);
	}else{
		SyBlobFormat(&sMsg,"%z() expects %s %u argument%s, %u given",
			pFuncName,zKind,nMax,zPlural,nPassed);
	}
	/* VmThrowBuiltinError consumes (releases) sMsg */
	return VmThrowBuiltinError(pVm,"ArgumentCountError",sizeof("ArgumentCountError")-1,&sMsg);
}
/*
 * php's refusal of an unknown-name EXTRA by an INTERNAL (builtin-chunk) variadic,
 * raised from inside the callee like PH7_VmRefuseExtraNamed is for a host function:
 *   array_replace_recursive() does not accept unknown named parameters
 */
PH7_PRIVATE sxi32 VmThrowBuiltinExtraNamed(ph7_vm *pVm,ph7_class *pOwnerClass,SyString *pFuncName)
{
	SyBlob sMsg;
	SyBlobInit(&sMsg,&pVm->sAllocator);
	if( pOwnerClass ){
		SyBlobFormat(&sMsg,"%z::%z() does not accept unknown named parameters",
			&pOwnerClass->sDisp,pFuncName);
	}else{
		SyBlobFormat(&sMsg,"%z() does not accept unknown named parameters",pFuncName);
	}
	/* VmThrowBuiltinError consumes (releases) sMsg */
	return VmThrowBuiltinError(pVm,"ArgumentCountError",sizeof("ArgumentCountError")-1,&sMsg);
}
/*
 * Throw php's named-call ArgumentCountError for a required parameter no
 * named or positional argument resolved to:
 *   C::f(): Argument #N ($x) not passed
 * (php's named-hole shape — no file/line or expected-count segment).
 */
PH7_PRIVATE sxi32 VmThrowArgNotPassed(ph7_vm *pVm,ph7_class *pOwnerClass,SyString *pFuncName,
	ph7_vm_func *pCallee,sxu32 nArg,SyString *pArgName)
{
	SyBlob sMsg;
	sxi32 rc;
	const char *zShow = 0;
	int nShow = PH7_VmFuncDisplayName(pVm,pCallee,&zShow);
	if( nShow < 1 ){
		zShow = SyStringData(pFuncName);
		nShow = (int)SyStringLength(pFuncName);
	}
	SyBlobInit(&sMsg,&pVm->sAllocator);
	VmArgOwnerPrefix(pVm,&sMsg,pOwnerClass,pCallee);
	SyBlobFormat(&sMsg,"%.*s(): Argument #%u ($%z) not passed",nShow,zShow,nArg,pArgName);
	VmArgSiteArm(pVm,pCallee,0,nArg - 1,1);
	/* VmThrowBuiltinError consumes (releases) sMsg */
	rc = VmThrowBuiltinError(pVm,"ArgumentCountError",sizeof("ArgumentCountError")-1,&sMsg);
	VmArgSiteDisarm(pVm);
	return rc;
}
/*
 * Throw a PHP-compatible TypeError describing a return-value type mismatch.
 * Message format: "funcname(): Return value must be of type X, Y returned".
 */
/* Build a catchable TypeError from a pre-formatted message blob and throw it.
 * The message is copied into the instance by __construct, so the caller owns
 * (and releases) pMsg. Sets VM_FRAME_THROW so the terminal OP_DONE unwinds. */
static void VmExceptionLinkPrevious(ph7_class_instance *pThis,ph7_class_instance *pPrev);
static sxi32 VmThrowTypeErrorMsg(ph7_vm *pVm,SyBlob *pMsg)
{
	ph7_class *pClass;
	ph7_class_instance *pThis;
	ph7_class_method *pCons;
	ph7_value sArg;
	ph7_value *apArg[1];
	SyString sMsgStr;
	VmFrame *pFrame;
	sxi32 rc;
	pClass = PH7_VmExtractClass(&(*pVm),"TypeError",sizeof("TypeError")-1,TRUE,0);
	if( pClass == 0 ){
		return PH7_ABORT;
	}
	pThis = PH7_NewClassInstance(&(*pVm),pClass);
	if( pThis == 0 ){
		return PH7_ABORT;
	}
	pCons = PH7_ClassExtractMethod(pClass,"__construct",sizeof("__construct")-1);
	if( pCons ){
		SyStringInitFromBuf(&sMsgStr,(const char *)SyBlobData(pMsg),SyBlobLength(pMsg));
		PH7_MemObjInitFromString(&(*pVm),&sArg,&sMsgStr);
		apArg[0] = &sArg;
		PH7_VmCallClassMethod(&(*pVm),pThis,pCons,0,1,apArg);
		PH7_MemObjRelease(&sArg);
	}
	if( pVm->pReturnTypeExc ){
		/* The return check's `callable` arm refused because an error handler threw. */
		VmExceptionLinkPrevious(pThis,pVm->pReturnTypeExc);
		PH7_ClassInstanceUnref(pVm->pReturnTypeExc);
		pVm->pReturnTypeExc = 0;
	}
	pFrame = pVm->pFrame;
	if( pFrame ){
		pFrame = VmSkipExceptionFrames(pFrame);
		pFrame->iFlags |= VM_FRAME_THROW;
	}
	rc = VmThrowException(&(*pVm),pThis);
	PH7_ClassInstanceUnref(pThis);
	if( rc == SXERR_ABORT ){
		return PH7_ABORT;
	}
	return PH7_EXCEPTION;
}
/*
 * php names a property HOOK after the property it belongs to — `C::$p::get()`,
 * `C::$p::set()` — never after a method, because in php a hook is not one. PHL
 * synthesizes each hook as a hidden method `__phl_hook_get_NAME` /
 * `__phl_hook_set_NAME` on the declaring class, so the php-facing name is a
 * prefix rewrite. Returns TRUE (and writes pOut) only for such a method; every
 * other callee falls through to the ordinary Class::method rendering.
 */
#define PH7_HOOK_METH_PFX "__phl_hook_"
PH7_PRIVATE int PH7_VmHookSplitName(SyString *pName,SyString *pProp,const char **pzKind)
{
	const sxu32 nPfx = sizeof(PH7_HOOK_METH_PFX)-1;
	if( pName->zString == 0 || pName->nByte <= nPfx + 4 ){
		return 0;
	}
	if( SyMemcmp(pName->zString,PH7_HOOK_METH_PFX,nPfx) != 0 ){
		return 0;
	}
	if( SyStrnicmp(&pName->zString[nPfx],"get_",4) == 0 ){
		*pzKind = "get";
	}else if( SyStrnicmp(&pName->zString[nPfx],"set_",4) == 0 ){
		*pzKind = "set";
	}else{
		return 0;
	}
	SyStringInitFromBuf(pProp,&pName->zString[nPfx+4],pName->nByte-(nPfx+4));
	return 1;
}
PH7_PRIVATE int PH7_VmHookFuncName(ph7_class *pClass,ph7_vm_func *pFunc,SyBlob *pOut)
{
	SyString sProp;
	const char *zKind;
	if( pClass == 0 || !PH7_VmHookSplitName(&pFunc->sName,&sProp,&zKind) ){
		return 0;
	}
	SyBlobFormat(pOut,"%z::$%z::%s",&pClass->sDisp,&sProp,zKind);
	return 1;
}
/*
 * The callee name php puts in front of a return-side message. A METHOD is
 * qualified with its DECLARING class ("P::m", even when called on a subclass);
 * anything else uses its display name (which is also what strips a closure's
 * internal key). The argument-side messages take the owner class as a parameter
 * instead — they are thrown from call sites that already resolved it.
 */
static void VmReturnFuncName(ph7_vm *pVm,ph7_vm_func *pFunc,SyBlob *pOut)
{
	if( (pFunc->iFlags & VM_FUNC_CLASS_METHOD) && pFunc->pUserData ){
		/* ...and a TRAIT method's declaring class is the trait, which php does not
		 * have at run time: it composed the method INTO the using class, and names
		 * that class here. `trait T { function m(): self {…} } class C { use T; }`
		 * reported `T::m(): Return value must be…` where php says `C::m()`, while
		 * the ARGUMENT-side twin (which is handed an already-resolved owner) said
		 * `C::m()` in the same function. PH7_VmMemberOwnerClass is the shared walk;
		 * it needs the class the call was made THROUGH to find the user, and answers
		 * 0 only when there is none — keep the declaring class for that. */
		ph7_class *pDecl = (ph7_class *)pFunc->pUserData;
		ph7_class *pOwner = PH7_VmMemberOwnerClass(pDecl,PH7_VmPeekTopClass(pVm));
		if( pOwner == 0 ){
			pOwner = pDecl;
		}
		if( PH7_VmHookFuncName(pOwner,pFunc,pOut) ){
			return;
		}
		SyBlobFormat(pOut,"%z::%z",&pOwner->sDisp,&pFunc->sName);
		return;
	}
	{
		const char *zShow = 0;
		int nShow = PH7_VmFuncDisplayName(pVm,pFunc,&zShow);
		/* A closure written in a class is that class's in php's name for it
		 * (`C::{closure:C::m():5}()`), the prefix its ARGUMENT twin prints too. */
		VmArgOwnerPrefix(&(*pVm),pOut,0,pFunc);
		if( zShow && nShow > 0 ){
			/* (cut at a NUL, as php's %s cuts an anonymous class's closure name) */
			sxu32 nPos;
			if( SyByteFind(zShow,(sxu32)nShow,0,&nPos) == SXRET_OK ){
				nShow = (int)nPos;
			}
			SyBlobAppend(pOut,zShow,(sxu32)nShow);
		}
	}
}
static sxi32 VmThrowTypeErrorForReturn(ph7_vm *pVm,ph7_vm_func *pFunc,const char *zExpected,const char *zGiven)
{
	SyBlob sMsg,sName;
	sxi32 rc;
	SyBlobInit(&sMsg,&pVm->sAllocator);
	SyBlobInit(&sName,&pVm->sAllocator);
	VmReturnFuncName(pVm,pFunc,&sName);
	SyBlobFormat(&sMsg,"%.*s(): Return value must be of type %s, %s returned",
		(int)SyBlobLength(&sName),(const char *)SyBlobData(&sName),zExpected,zGiven);
	rc = VmThrowTypeErrorMsg(pVm,&sMsg);
	SyBlobRelease(&sName);
	SyBlobRelease(&sMsg);
	return rc;
}
/* A never-returning function that returned normally (fall-off). PHP bans an
 * explicit `return` at compile time, so this fires only for an implicit return.
 * php calls it a "method" when it is one. */
static sxi32 VmThrowNeverReturnError(ph7_vm *pVm,ph7_vm_func *pFunc)
{
	SyBlob sMsg,sName;
	sxi32 rc;
	SyBlobInit(&sMsg,&pVm->sAllocator);
	SyBlobInit(&sName,&pVm->sAllocator);
	VmReturnFuncName(pVm,pFunc,&sName);
	SyBlobFormat(&sMsg,"%.*s(): never-returning %s must not implicitly return",
		(int)SyBlobLength(&sName),(const char *)SyBlobData(&sName),
		(pFunc->iFlags & VM_FUNC_CLASS_METHOD) ? "method" : "function");
	rc = VmThrowTypeErrorMsg(pVm,&sMsg);
	SyBlobRelease(&sName);
	SyBlobRelease(&sMsg);
	return rc;
}
/*
 * Format the "X given" portion of error messages following PHP's value-name
 * convention: "true"/"false" for booleans, class name for objects, otherwise
 * the bare type name. zBuf must hold at least 64 bytes.
 *
 * A class name LONGER than the buffer is answered from the class itself rather
 * than cut down to fit: PH7_NewClass() duplicates the name with
 * SyMemBackendStrDup(), which appends the NUL, and the class outlives the
 * message being built. php prints the whole name however long it is, and a
 * truncated one would name a class that does not exist.
 */
PH7_PRIVATE const char * VmValueGivenName(ph7_value *pVal,char *zBuf,sxu32 nBuf)
{
	if( pVal->iFlags & MEMOBJ_BOOL ){
		return pVal->x.iVal ? "true" : "false";
	}
	if( pVal->iFlags & MEMOBJ_OBJ ){
		ph7_class_instance *pThis = (ph7_class_instance *)pVal->x.pOther;
		if( pThis && pThis->pClass ){
			SyString *pName = &pThis->pClass->sName;
			if( pName->nByte >= nBuf ){
				return pName->zString;
			}
			SyMemcpy(pName->zString,zBuf,pName->nByte);
			zBuf[pName->nByte] = 0;
			return zBuf;
		}
		return "object";
	}
	return ph7_type_name(pVal);
}
/*
 * Throw a PHP-compatible Error when unpacking ('...$expr') receives something
 * that is neither an array nor a Traversable. Matches the message and class PHP
 * raises ("Only arrays and Traversables can be unpacked, X given").
 *
 * php picks the class from BOTH the value and the site: an ARRAY-literal unpack
 * (`[...$x]`) is \TypeError for an object and plain \Error for every scalar,
 * while an ARGUMENT unpack (`f(...$x)`, `new C(...$x)`) is \TypeError for all of
 * them — bArgUnpack says which site is asking.
 */
PH7_PRIVATE sxi32 VmThrowSpreadError(ph7_vm *pVm,ph7_value *pBad,int bArgUnpack)
{
	ph7_class *pClass;
	ph7_class_instance *pThis;
	ph7_class_method *pCons;
	ph7_value sArg;
	ph7_value *apArg[1];
	SyBlob sMsg;
	SyString sMsgStr;
	VmFrame *pFrame;
	sxi32 rc;
	const char *zErrClass = (bArgUnpack || (pBad->iFlags & MEMOBJ_OBJ)) ? "TypeError" : "Error";
	char zNameBuf[64];
	const char *zGiven = VmValueGivenName(pBad,zNameBuf,sizeof(zNameBuf));
	pClass = PH7_VmExtractClass(&(*pVm),zErrClass,SyStrlen(zErrClass),TRUE,0);
	if( pClass == 0 ){
		return PH7_ABORT;
	}
	pThis = PH7_NewClassInstance(&(*pVm),pClass);
	if( pThis == 0 ){
		return PH7_ABORT;
	}
	SyBlobInit(&sMsg,&pVm->sAllocator);
	SyBlobFormat(&sMsg,"Only arrays and Traversables can be unpacked, %s given",zGiven);
	pCons = PH7_ClassExtractMethod(pClass,"__construct",sizeof("__construct")-1);
	if( pCons ){
		SyStringInitFromBuf(&sMsgStr,(const char *)SyBlobData(&sMsg),SyBlobLength(&sMsg));
		PH7_MemObjInitFromString(&(*pVm),&sArg,&sMsgStr);
		apArg[0] = &sArg;
		PH7_VmCallClassMethod(&(*pVm),pThis,pCons,0,1,apArg);
		PH7_MemObjRelease(&sArg);
	}
	SyBlobRelease(&sMsg);
	pFrame = pVm->pFrame;
	if( pFrame ){
		pFrame = VmSkipExceptionFrames(pFrame);
		pFrame->iFlags |= VM_FRAME_THROW;
	}
	rc = VmThrowException(&(*pVm),pThis);
	PH7_ClassInstanceUnref(pThis);
	if( rc == SXERR_ABORT ){
		return PH7_ABORT;
	}
	return PH7_EXCEPTION;
}
/*
 * Enforce the declared return type of *pFunc* against the value returned
 * (or NULL if the function returned without a value). Mutates *pValue* to
 * perform allowed widening (int->float) or weak-mode coercion. On
 * violation, throws TypeError and returns PH7_EXCEPTION.
 */
/*
 * TRUE if a function declares a return type that must be enforced — a single
 * type (nReturnType) OR a union/intersection (aReturnUnion, where nReturnType is
 * left 0). The return-enforcement gates must consult both, not just the single
 * type field.
 */
PH7_PRIVATE int VmFuncHasReturnType(ph7_vm_func *pFunc)
{
	return pFunc->nReturnType > 0 || SySetUsed(&pFunc->aReturnUnion) > 0;
}
static sxi32 VmEnforceReturnTypeCheck(ph7_vm *pVm, ph7_vm_func *pFunc, ph7_value *pValue);
PH7_PRIVATE sxi32 VmEnforceReturnType(ph7_vm *pVm, ph7_vm_func *pFunc, ph7_value *pValue)
{
	int bFenceIn = pVm->bReturnTypeFence;
	ph7_class_instance *pExcIn = pVm->pReturnTypeExc;
	sxi32 rc;
	pVm->bReturnTypeFence = 1;
	pVm->pReturnTypeExc = 0;
	rc = VmEnforceReturnTypeCheck(&(*pVm),pFunc,pValue);
	if( pVm->pReturnTypeExc ){
		PH7_ClassInstanceUnref(pVm->pReturnTypeExc); /* another arm took the value */
	}
	pVm->bReturnTypeFence = bFenceIn;
	pVm->pReturnTypeExc = pExcIn;
	return rc;
}
static sxi32 VmEnforceReturnTypeCheck(ph7_vm *pVm, ph7_vm_func *pFunc, ph7_value *pValue)
{
	int bStrict = pFunc->bStrictTypes ? 1 : 0;
	int bNullable = (pFunc->iFlags & VM_FUNC_RETURN_NULLABLE) ? 1 : 0;
	const char *zGiven;
	ph7_class *pHintScope;
	char zBuf[128];
	char zTypeBuf[128];
	/* Untyped function: no enforcement (no single type and no union/intersection). */
	if( !VmFuncHasReturnType(pFunc) ){
		return SXRET_OK;
	}
	/* never return type: the function must not return at all. An explicit
	 * `return` is a compile error, so reaching here means the function ran off
	 * the end normally (a throw/exit is skipped by the VM_FRAME_THROW guard at
	 * the call site). */
	if( pFunc->nReturnType == MEMOBJ_NEVER ){
		return VmThrowNeverReturnError(pVm,pFunc);
	}
	/* void return type: the function must not produce a value. */
	if( pFunc->nReturnType == MEMOBJ_VOID ){
		if( pValue == 0 ){
			return SXRET_OK;
		}
		/* PHP allows `return;` but rejects `return null;` — iP1=1 with NULL
		 * still counts as "returned a value" here. */
		zGiven = (pValue->iFlags & MEMOBJ_NULL) ? "null" : ph7_type_name(pValue);
		return VmThrowTypeErrorForReturn(pVm,pFunc,"void",zGiven);
	}
	/* Fell off the end or a bare `return;` with no value: PHP requires any typed
	 * return (even a nullable one) to return a value explicitly — only an explicit
	 * `return null;` satisfies a nullable type, which is handled below. */
	if( pValue == 0 ){
		const char *zExpected = "value";
		if( SyStringLength(&pFunc->sReturnTypeName) > 0 ){
			zExpected = VmHintTextResolvedEx(pVm,&pFunc->sReturnTypeName,
				VmHintScopeClass(pVm,PH7_VmPeekDeclaringClass(pVm),0),
				PH7_HINT_TEXT_ITERABLE|PH7_HINT_TEXT_STATIC|PH7_HINT_TEXT_ANON,zTypeBuf,sizeof(zTypeBuf));
		}
		/* php's word for "no value at all" is `none`, not `null` — `null returned`
		 * is what it says for an explicit `return null;`, a different program. */
		return VmThrowTypeErrorForReturn(pVm,pFunc,zExpected,"none");
	}
	/* standalone `null` return type (PHP 8.2): an explicit non-null return is a
	 * TypeError. (Falling off the end is handled by the generic check above,
	 * matching how every other typed return reports a missing value.) */
	if( pFunc->nReturnType == MEMOBJ_NULL ){
		if( pValue->iFlags & MEMOBJ_NULL ){
			return SXRET_OK;
		}
		return VmThrowTypeErrorForReturn(pVm,pFunc,"null",
			VmValueGivenName(pValue,zBuf,sizeof(zBuf)));
	}
	/* An explicit `return null` satisfies any nullable return type (`?T`, `T|null`,
	 * `A|B|null`) uniformly — handle it before the per-shape branches below, none
	 * of which (scalar/class/union) carry their own nullable check. */
	if( (pValue->iFlags & MEMOBJ_NULL) && bNullable ){
		return SXRET_OK;
	}
	/* Pseudo-types parsed as class-name atoms: `mixed` (any value),
	 * `true`/`false` (the matching bool literal), `iterable` (array|Traversable).
	 * Check by value before the real-class instanceof branch below. */
	if( pFunc->nReturnType == SXU32_HIGH ){
		int rcPseudo = VmCheckPseudoType(pVm, pValue, &pFunc->sReturnClass);
		if( rcPseudo == 1 ){
			return SXRET_OK;
		}
		if( rcPseudo == 0 ){
			return VmThrowTypeErrorForReturn(pVm,pFunc,
				VmClassHintTypeName(&pFunc->sReturnClass,0,bNullable,zTypeBuf,sizeof(zTypeBuf)),
				VmValueGivenName(pValue,zBuf,sizeof(zBuf)));
		}
		/* rcPseudo == -1: a real class — fall through to the instanceof branch. */
	}
	/* The two branches below are the only ones that can name a class, so the
	 * hint scope is resolved here rather than on every scalar/void return.
	 * `self`/`parent` in a return hint resolve against the class that DECLARED
	 * the callee — the check runs inside the callee's own frame, so the same walk
	 * `self::` uses answers it (a closure's bound scope included). The self-STACK
	 * top is the late-static-binding class, which made an inherited `: self`
	 * demand the SUBCLASS. See VmHintScopeClass. */
	pHintScope = VmHintScopeClass(pVm,PH7_VmPeekDeclaringClass(pVm),0);
	/* Union/intersection return type — delegate. A null alternative is not stored
	 * in aReturnUnion (dropped at parse), so nullability comes from the func's
	 * VM_FUNC_RETURN_NULLABLE flag (already consumed above for an explicit null). */
	if( SySetUsed(&pFunc->aReturnUnion) > 0 ){
		sxi32 rcU;
		const char *zExpected = "union";
		rcU = VmCoerceToUnion(pVm, pValue, &pFunc->aReturnUnion, bNullable, bStrict, pHintScope);
		if( rcU == SXRET_OK ){
			return SXRET_OK;
		}
		if( pValue->iFlags & MEMOBJ_OBJ ){
			zGiven = VmFormatValueClassName(pValue,zBuf,sizeof(zBuf));
		}else if( pValue->iFlags & MEMOBJ_NULL ){
			zGiven = "null";
		}else{
			zGiven = VmValueGivenName(pValue,zBuf,sizeof(zBuf));
		}
		if( SyStringLength(&pFunc->sReturnTypeName) > 0 ){
			zExpected = VmHintTextResolvedEx(pVm,&pFunc->sReturnTypeName,pHintScope,
				PH7_HINT_TEXT_ITERABLE|PH7_HINT_TEXT_STATIC|PH7_HINT_TEXT_ANON,zTypeBuf,sizeof(zTypeBuf));
		}
		return VmThrowTypeErrorForReturn(pVm,pFunc,zExpected,zGiven);
	}
	/* Class return type — instanceof check. The class name is a length-
	 * delimited SyString; copy it into a local buffer before formatting
	 * it into the TypeError message. */
	if( pFunc->nReturnType == SXU32_HIGH ){
		SyString *pClassName = &pFunc->sReturnClass;
		ph7_class *pExpected = 0;
		if( !VmClassHintMatches(pVm,pClassName,pHintScope,pValue,&pExpected) ){
			if( pValue->iFlags & MEMOBJ_OBJ ){
				zGiven = VmFormatValueClassName(pValue,zBuf,sizeof(zBuf));
			}else{
				zGiven = (pValue->iFlags & MEMOBJ_NULL) ? "null" : VmValueGivenName(pValue,zBuf,sizeof(zBuf));
			}
			return VmThrowTypeErrorForReturn(pVm,pFunc,
				VmClassHintTypeName(pClassName,pExpected,bNullable,zTypeBuf,sizeof(zTypeBuf)),zGiven);
		}
		return SXRET_OK;
	}
	/* Scalar return type. A nullable scalar accepting null was already handled by
	 * the unified MEMOBJ_NULL+bNullable check above, so any null reaching here is a
	 * non-nullable scalar return — a TypeError. */
	if( pValue->iFlags & MEMOBJ_NULL ){
		return VmThrowTypeErrorForReturn(pVm,pFunc,
			VmScalarTypeName(pFunc->nReturnType,&pFunc->sReturnTypeName,zTypeBuf,sizeof(zTypeBuf)),
			"null");
	}
	/* Exact match? Done. An `: int` return accepting a whole-real
	 * materializes it (php: `return 1.0` from `: int` yields int(1)). */
	if( pValue->iFlags & pFunc->nReturnType ){
		VmMaterializeIntTyped(pValue,pFunc->nReturnType);
		return SXRET_OK;
	}
	/* `: object` admits an object and nothing else: no scalar converts to
	 * one (VmEnforceScalarType's object cast would wrap it in a stdClass). */
	if( pFunc->nReturnType == MEMOBJ_OBJ ){
		return VmThrowTypeErrorForReturn(pVm,pFunc,
			VmScalarTypeName(pFunc->nReturnType,&pFunc->sReturnTypeName,zTypeBuf,sizeof(zTypeBuf)),
			VmValueGivenName(pValue,zBuf,sizeof(zBuf)));
	}
	/* Object->scalar is never compatible, EXCEPT an object with __toString()
	 * returned as a `string`: php coerces it in weak mode. Fall through to
	 * VmEnforceScalarType below, which invokes __toString in weak mode and
	 * still rejects the object under strict_types. */
	if( pValue->iFlags & MEMOBJ_OBJ ){
		ph7_class_instance *pInst = (ph7_class_instance *)pValue->x.pOther;
		if( !(pFunc->nReturnType == MEMOBJ_STRING && pInst && pInst->pClass
		      && PH7_ClassExtractMethod(pInst->pClass,"__toString",sizeof("__toString")-1)) ){
			zGiven = VmFormatValueClassName(pValue,zBuf,sizeof(zBuf));
			return VmThrowTypeErrorForReturn(pVm,pFunc,
				VmScalarTypeName(pFunc->nReturnType,&pFunc->sReturnTypeName,zTypeBuf,sizeof(zTypeBuf)),
				zGiven);
		}
	}
	/* Array <-> scalar is never compatible. */
	if( ((sxu32)(pValue->iFlags) & MEMOBJ_HASHMAP) != (pFunc->nReturnType & MEMOBJ_HASHMAP) ){
		return VmThrowTypeErrorForReturn(pVm,pFunc,
			VmScalarTypeName(pFunc->nReturnType,&pFunc->sReturnTypeName,zTypeBuf,sizeof(zTypeBuf)),
			VmValueGivenName(pValue,zBuf,sizeof(zBuf)));
	}
	/* PHP's weak-mode rule: string -> int/float is allowed only if the
	 * string is strictly numeric. Silently coercing "abc"/"43x" to 0/43
	 * would hide the bug and diverges from PHP. Strict mode falls through
	 * to VmEnforceScalarType below which rejects string->int outright. */
	if( !bStrict
	 && (pFunc->nReturnType == MEMOBJ_INT || pFunc->nReturnType == MEMOBJ_REAL)
	 && (pValue->iFlags & MEMOBJ_STRING)
	 && !PH7_MemObjStringIsNumeric(pValue) ){
		return VmThrowTypeErrorForReturn(pVm,pFunc,
			VmScalarTypeName(pFunc->nReturnType,&pFunc->sReturnTypeName,zTypeBuf,sizeof(zTypeBuf)),
			"string");
	}
	if( VmEnforceScalarType(pValue, pFunc->nReturnType, bStrict) == SXRET_OK ){
		return SXRET_OK;
	}
	return VmThrowTypeErrorForReturn(pVm,pFunc,
		VmScalarTypeName(pFunc->nReturnType,&pFunc->sReturnTypeName,zTypeBuf,sizeof(zTypeBuf)),
		VmValueGivenName(pValue,zBuf,sizeof(zBuf)));
}
/*
 * Report a fatal named-argument error.
 * Outputs a PHP-compatible "Uncaught Error:" message and aborts execution.
 */
PH7_PRIVATE sxi32 VmThrowNamedArgError(ph7_vm *pVm,const char *zMsg,sxu32 nMsg)
{
	SyBlob sMsg;
	/* php raises these as CATCHABLE \Error (`try { f(b:1); } catch (Error $e)`
	 * runs the catch), so build a real exception object and hand the resulting
	 * PH7_EXCEPTION back for the caller to route. This used to report straight
	 * to the uncaught renderer, which made every named-argument mistake an
	 * unconditional fatal even inside try/catch. */
	SyBlobInit(&sMsg,&pVm->sAllocator);
	SyBlobAppend(&sMsg,zMsg,nMsg);
	return VmThrowBuiltinError(pVm,"Error",sizeof("Error")-1,&sMsg);
}
/*
 * Format and throw a run-time error and invoke the supplied VM output consumer callback.
 * Refer to the implementation of [ph7_context_throw_error_format()] for additional
 * information.
 * ------------------------------------
 * Simple boring wrapper function.
 * ------------------------------------
 */
PH7_PRIVATE sxi32 PH7_VmThrowErrorAp(ph7_vm *pVm,SyString *pFuncName,sxi32 iErr,const char *zFormat,va_list ap)
{
	sxi32 rc;
	rc = VmThrowErrorAp(&(*pVm),&(*pFuncName),iErr,zFormat,ap);
	return rc;
}
/*
 * Resolve function context from the current frame.
 */
/*
 * The name to SHOW for a function. Closures/lambdas carry a synthesized internal name
 * ("[closure_3]") that doubles as their lookup key; php reports them as
 * "{closure:/path/file.php:22}". Result points into pVm->zDisplayName for those, or
 * straight at the function's own name otherwise.
 */
PH7_PRIVATE int PH7_VmFuncDisplayName(ph7_vm *pVm,ph7_vm_func *pFunc,const char **pzOut)
{
	const char *zName = pFunc->sName.zString;
	int nName = (int)pFunc->sName.nByte;
	int bClosure = (nName > 9 && SyMemcmp(zName,"[closure_",9) == 0)
		|| (nName > 8 && SyMemcmp(zName,"[lambda_",8) == 0);
	/* A property hook is not a method in php and never shows the name PHL
	 * synthesizes for it: php calls it `$p::get` / `$p::set` — which is what
	 * `__FUNCTION__`, `debug_backtrace()['function']` and a Throwable's trace
	 * report from inside one, and what makes the trace line read
	 * `C->$p::get()`. `__METHOD__` prepends the class and lands on php's
	 * `C::$p::get` for free. */
	{
		SyString sProp;
		const char *zKind;
		if( PH7_VmHookSplitName(&pFunc->sName,&sProp,&zKind) ){
			int n = (int)SyBufferFormat(pVm->zDisplayName,sizeof(pVm->zDisplayName),
				"$%z::%s",&sProp,zKind);
			*pzOut = pVm->zDisplayName;
			return n;
		}
	}
	if( bClosure ){
		int n;
		if( pFunc->sClosureName.nByte > 0 ){
			/* The compiler built php's name: it words the ENCLOSING scope, which a
			 * file/line pair cannot reach (`{closure:Foo::bar():3}`). */
			*pzOut = pFunc->sClosureName.zString;
			return (int)pFunc->sClosureName.nByte;
		}
		if( pFunc->sFile.nByte > 0 ){
			n = (int)SyBufferFormat(pVm->zDisplayName,sizeof(pVm->zDisplayName),
				"{closure:%.*s:%u}",(int)pFunc->sFile.nByte,pFunc->sFile.zString,pFunc->nLine);
		}else{
			n = (int)SyBufferFormat(pVm->zDisplayName,sizeof(pVm->zDisplayName),"{closure}");
		}
		*pzOut = pVm->zDisplayName;
		return n;
	}
	*pzOut = zName;
	return nName;
}
/*
 * php's name for the ACTIVE function -- the one its `name(): ` diagnostic
 * qualifier prints. A method is rendered with its declaring class ("W::go"),
 * a closure with php's `{closure:file:line}`, and the global scope with php's
 * own "main". VmGetFrameContext answers the same question in the shape the
 * uncaught-exception reporter wants (a bare display name, nothing at global
 * scope); this one is for a diagnostic raised from INSIDE an internal
 * function on the caller's behalf, which is how php attributes libxml's
 * errors -- `$el->nodeValue = 'a&b'` warns under the caller's name, not under
 * the accessor's.
 */
PH7_PRIVATE void PH7_VmActiveFuncName(ph7_vm *pVm,SyBlob *pOut)
{
	VmFrame *pFrame = pVm->pFrame;
	ph7_vm_func *pFunc = 0;
	if( pFrame ){
		pFrame = VmSkipExceptionFrames(pFrame);
		if( pFrame->pParent ){
			pFunc = (ph7_vm_func *)pFrame->pUserData;
		}
	}
	if( pFunc ){
		VmReturnFuncName(&(*pVm),pFunc,pOut);
	}else{
		SyBlobAppend(pOut,"main",sizeof("main")-1);
	}
	SyBlobNullAppend(pOut);
}
PH7_PRIVATE void VmGetFrameContext(ph7_vm *pVm,const char **pzFuncName,int *pnFuncLen)
{
	VmFrame *pFrame;
	ph7_vm_func *pFunc;
	*pzFuncName = 0;
	*pnFuncLen = 0;
	pFrame = pVm->pFrame;
	if( pFrame == 0 ){
		return;
	}
	pFrame = VmSkipExceptionFrames(pFrame);
	if( pFrame->pParent == 0 ){
		return;
	}
	pFunc = (ph7_vm_func *)pFrame->pUserData;
	if( pFunc == 0 ){
		return;
	}
	*pnFuncLen = PH7_VmFuncDisplayName(&(*pVm),pFunc,pzFuncName);
}
/*
 * Append the exception's own rendered stack trace (php's "#N file(line):
 * func()" lines plus the "#N {main}" terminator) to pOut. Returns 1 when it
 * emitted a trace. The instance's trace walks the FULL frame chain, so this is
 * what the uncaught report should print; getTraceAsString() lives in the
 * built-in library and already produces php's exact byte format, which keeps
 * one renderer for both the caught (userland) and uncaught (engine) paths.
 * Returns 0 when there is no instance or no such method, leaving the caller to
 * synthesize what it can.
 */
static int VmAppendExceptionTrace(ph7_vm *pVm,ph7_class_instance *pThis,SyBlob *pOut)
{
	ph7_class_method *pGetTrace;
	ph7_value sTrace;
	const char *zTmp;
	int nTmp;
	int bDone = 0;
	int bSaved;
	if( pThis == 0 ){
		return 0;
	}
	if( pVm->bRenderingUncaught ){
		/* Already inside a report: do not run userland trace code again. */
		return 0;
	}
	pGetTrace = PH7_ClassExtractMethod(pThis->pClass,"getTraceAsString",sizeof("getTraceAsString")-1);
	if( pGetTrace == 0 ){
		return 0;
	}
	PH7_MemObjInit(pVm,&sTrace);
	/* getTraceAsString() is userland code from the builtin prelude; if it (or
	 * anything it calls) throws, the throw would be reported by this very
	 * renderer. Fence the window so that report falls back to the synthesized
	 * trace rather than re-entering here forever. */
	bSaved = pVm->bRenderingUncaught;
	pVm->bRenderingUncaught = 1;
	if( PH7_VmCallClassMethod(&(*pVm),pThis,pGetTrace,&sTrace,0,0) == SXRET_OK ){
		zTmp = ph7_value_to_string(&sTrace,&nTmp);
		if( zTmp && nTmp > 0 ){
			SyBlobAppend(pOut,zTmp,(sxu32)nTmp);
			bDone = 1;
		}
	}
	PH7_MemObjRelease(&sTrace);
	pVm->bRenderingUncaught = bSaved;
	return bDone;
}
/*
 * Render one exception entry of an uncaught-exception report into pOut.
 *
 * The output is the single-exception PHP format, factored so a `$previous`
 * chain can emit several entries into one blob (see VmReportUncaughtChain):
 *   bFirst -> the head entry is prefixed "PHP Fatal error:  Uncaught "; a
 *             chained entry is prefixed "\n\nNext " (blank-line separated).
 *   bLast  -> only the tail entry appends the "  thrown in <file> on line 1"
 *             trailer.
 * A single entry (bFirst && bLast) is byte-identical to the historical output.
 * The caller owns the blob lifecycle (init/release) and the output consumer
 * call; this routine only appends.
 */
static void VmRenderUncaughtEntry(
	ph7_vm *pVm,SyBlob *pOut,
	ph7_class_instance *pExc, /* the exception being reported (0 when the caller has no instance) */
	const char *zClass,sxu32 nClass,const char *zMsg,sxu32 nMsg,
	const char *zFuncName,int nFuncLen,int bFirst,int bLast,
	sxu32 nThrowLine,  /* line the exception was raised at (0 -> the line running now) */
	sxu32 nCallLine,   /* line of the call that entered the throwing frame (0 -> same) */
	SyString *pThrowFile, /* file the exception was raised IN (0/empty -> derive it) */
	const char **pzLabel) /* OUT (head entry only): php's label for the report */
{
	SyString *pFile;
	SyString *pCallFile;
	int bParseErr,bCompileErr;
	if( nThrowLine == 0 && pExc == 0 ){
		/* an instance's own `line` is printed as it stands, 0 included */
		nThrowLine = pVm->nCurLine ? pVm->nCurLine : 1;
	}
	if( nCallLine == 0 ){
		VmFrame *pTraceFrame = pVm->pFrame ? VmSkipExceptionFrames(pVm->pFrame) : 0;
		nCallLine = (pTraceFrame && pTraceFrame->nCallLine) ? pTraceFrame->nCallLine : nThrowLine;
	}
	if( zClass == 0 || nClass == 0 ){
		zClass = "Exception";
		nClass = (sxu32)sizeof("Exception") - 1;
	}
	if( zFuncName == 0 || nFuncLen <= 0 ){
		VmGetFrameContext(pVm,&zFuncName,&nFuncLen);
	}
	/* WHERE php says the exception was raised. php's `zend_exception_error` reads the
	 * throwable's OWN `file`/`line` properties, which are stamped where it was
	 * constructed -- so an exception that escapes a vendor package names that
	 * package's file, however many frames it unwound through on the way out. PHL read
	 * the top of the INCLUDE stack instead, which is the entry script once anything
	 * defined elsewhere is running: every uncaught report in a composer tree -- a
	 * `throw`, an undefined function or method, a TypeError, a DivisionByZeroError,
	 * each link of a `$previous` chain -- named the wrong file, in the one message a
	 * user reads when a program dies. (`getFile()` was already right; only the report
	 * was not.) A caller with no instance to ask -- the internal Error reports -- has
	 * a live frame instead, so it takes the file the RUNNING code is in, the same
	 * source every other diagnostic uses (see VmDiagnosticWhere).
	 *
	 * pCallFile stays the include-stack top: the synthesized trace frame below names a
	 * CALL SITE, which is the caller's file, not the throw's. */
	pCallFile = (SyString *)SySetPeek(&pVm->aFiles);
	pFile = pCallFile;
	if( pThrowFile && (pThrowFile->nByte > 0 || pExc) ){
		pFile = pThrowFile;   /* ...and its `file`, an emptied one included */
	}else{
		SyString *pUnit = PH7_VmExecutingUnitFile(&(*pVm));
		if( pUnit && pUnit->nByte > 0 ){
			pFile = pUnit;
		}
	}
	bParseErr = (nClass == sizeof("ParseError")-1
	          && SyMemcmp(zClass,"ParseError",nClass) == 0);
	bCompileErr = (nClass == sizeof("CompileError")-1
	            && SyMemcmp(zClass,"CompileError",nClass) == 0);
	if( bFirst && bLast && (bParseErr || bCompileErr) ){
		/* php's zend_exception_error asks for the class by IDENTITY: an uncaught
		 * ParseError is reported as the E_PARSE it stands for and an uncaught
		 * CompileError as an E_COMPILE_ERROR -- one plain line naming the file and
		 * the line, with no "Uncaught", no stack trace and no "thrown in" trailer.
		 * (A user SUBCLASS of either is an ordinary uncaught exception, which is why
		 * this is a name match and not an instanceof.) */
		*pzLabel = bParseErr ? "Parse error" : "Fatal error";
		if( zMsg && nMsg > 0 ){
			SyBlobAppend(pOut,zMsg,nMsg);
		}
		/* Recorded as the E_PARSE / E_COMPILE_ERROR it is reported as. */
		VmRecordLastError(&(*pVm),bParseErr ? 4 : 64,(const char *)SyBlobData(pOut),
			SyBlobLength(pOut),pFile,nThrowLine);
		if( pFile ){
			SyBlobFormat(pOut," in %.*s on line %u",(int)pFile->nByte,pFile->zString,nThrowLine);
		}
		return;
	}
	if( bFirst ){
		*pzLabel = "Fatal error";
		SyBlobAppend(pOut,"Uncaught ",sizeof("Uncaught ")-1);
	}else{
		SyBlobAppend(pOut,"\n\nNext ",sizeof("\n\nNext ")-1);
	}
	SyBlobAppend(pOut,zClass,nClass);
	if( zMsg && nMsg > 0 ){
		SyBlobAppend(pOut,": ",sizeof(": ")-1);
		SyBlobAppend(pOut,zMsg,nMsg);
		/* php's one message rewrite, which this text comes from (it is
		 * __toString's): a TypeError or ArgumentCountError -- those exact
		 * classes -- raised at a CALL SITE says "..., called in F on line N",
		 * and the sentence is finished with " and defined". */
		if( ((nClass == sizeof("TypeError")-1 && SyMemcmp(zClass,"TypeError",(sxu32)nClass) == 0)
		  || (nClass == sizeof("ArgumentCountError")-1
		   && SyMemcmp(zClass,"ArgumentCountError",(sxu32)nClass) == 0)) ){
			sxu32 k;
			const sxu32 nPat = sizeof(", called in ")-1;
			for( k = 0 ; k + nPat <= (sxu32)nMsg ; ++k ){
				if( SyMemcmp(&zMsg[k],", called in ",nPat) == 0 ){
					SyBlobAppend(pOut," and defined",sizeof(" and defined")-1);
					break;
				}
			}
		}
	}
	if( pFile ){
		SyBlobFormat(pOut," in %.*s:%u",(int)pFile->nByte,pFile->zString,nThrowLine);
	}
	SyBlobAppend(pOut,"\nStack trace:\n",sizeof("\nStack trace:\n")-1);
	/* Prefer the exception's OWN trace: it walks the full frame chain (shared
	 * with debug_backtrace) and getTraceAsString() already renders php's exact
	 * "#N file(line): func()" body plus the "#N {main}" terminator. The
	 * synthesized fallback below can only ever describe ONE frame, so it
	 * silently dropped every intermediate frame of a nested call chain and, at
	 * file scope, invented a "#0 file(line): {main}" entry that php does not
	 * print ({main} is the bottom marker, not a called frame). */
	if( pVm->bRenderingUncaught || !VmAppendExceptionTrace(pVm,pExc,pOut) ){
		int bFrame = 0;
		if( zFuncName && nFuncLen > 0 ){
			if( pCallFile ){
				/* php reports a trace frame at its CALL SITE, not at the line
				 * running inside it. */
				SyBlobFormat(pOut,"#0 %.*s(%u): %.*s()\n",
					(int)pCallFile->nByte,pCallFile->zString,nCallLine,nFuncLen,zFuncName);
			}else{
				SyBlobFormat(pOut,"#0 [internal function]: %.*s()\n",nFuncLen,zFuncName);
			}
			bFrame = 1;
		}
		/* {main} closes the trace, numbered after whatever frames precede it. */
		SyBlobAppend(pOut,bFrame ? "#1 {main}" : "#0 {main}",
			bFrame ? sizeof("#1 {main}")-1 : sizeof("#0 {main}")-1);
	}
	if( bLast ){
		SyString sUnknown;
		if( pFile && pFile->nByte == 0 ){
			/* php's error report names an EMPTY file "Unknown", in the display and
			 * in error_get_last() alike; the header above printed the property */
			SyStringInitFromBuf(&sUnknown,"Unknown",sizeof("Unknown")-1);
			pFile = &sUnknown;
		}
		if( pFile ){
			SyBlobAppend(pOut,"\n  thrown",sizeof("\n  thrown")-1);
		}
		/* php records the report as the last error before it adds the location:
		 * error_get_last() in a shutdown function answers this text, ending at
		 * "thrown", with the throw's own file and line -- whatever error_reporting
		 * says, since only the display depends on it. */
		VmRecordLastError(&(*pVm),1 /* E_ERROR */,(const char *)SyBlobData(pOut),
			SyBlobLength(pOut),pFile,nThrowLine);
		if( pFile ){
			SyBlobFormat(pOut," in %.*s on line %u",(int)pFile->nByte,pFile->zString,nThrowLine);
		}
	}
}
/*
 * Emit a PHP-compatible uncaught exception message and stack trace for a
 * single exception (no `$previous` chain). Used by the callers that have no
 * exception instance to walk (internal Error reports, type errors, ...).
 */
PH7_PRIVATE sxi32 VmReportUncaughtException(ph7_vm *pVm,const char *zClass,sxu32 nClass,const char *zMsg,sxu32 nMsg,const char *zFuncName,int nFuncLen)
{
	SyBlob sOut;
	const char *zLabel = "Fatal error";
	/* An uncaught exception is a fatal: php exits 255 whether or not the
	 * report is displayed. Set the status before the bErrReport gate. */
	pVm->iExitStatus = 255;
	VmFatalHttpStatus(pVm);
	/* Rendered whether or not it is shown: the render is what records it for
	 * error_get_last(). Shown when error_reporting holds the recorded level. */
	SyBlobInit(&sOut,&pVm->sAllocator);
	VmRenderUncaughtEntry(pVm,&sOut,0,zClass,nClass,zMsg,nMsg,zFuncName,nFuncLen,TRUE,TRUE,0,0,0,&zLabel);
	if( pVm->iErrMask & pVm->nLastErrType ){
		VmEmitFatalReport(pVm,zLabel,(const char *)SyBlobData(&sOut),SyBlobLength(&sOut));
	}
	SyBlobRelease(&sOut);
	return pVm->bErrReport ? PH7_ABORT : PH7_OK;
}
/*
 * Return the `$previous` exception linked on pThis (the Throwable data model:
 * a protected $previous property, inherited by every user subclass), or NULL
 * if there is none / it isn't an object. Reads the per-instance attribute
 * directly (no getPrevious() dispatch), mirroring PHP's internal reporter.
 */
static const SyString sExcPrevName = { "previous", sizeof("previous") - 1 };
static ph7_class_instance * VmExceptionGetPrevious(ph7_class_instance *pThis)
{
	ph7_value *pValue;
	ph7_class_instance *pPrev;
	ph7_class *pThrowable;
	if( pThis == 0 ){
		return 0;
	}
	pValue = PH7_ClassInstanceFetchAttr(pThis,&sExcPrevName);
	if( pValue == 0 || (pValue->iFlags & MEMOBJ_OBJ) == 0 ){
		return 0;
	}
	pPrev = (ph7_class_instance *)pValue->x.pOther;
	/* PHP's $previous is always a Throwable; a PHL subclass could assign a
	 * non-Throwable to the (untyped, protected) slot — ignore it so the report
	 * never renders a stray object as an exception entry. */
	pThrowable = PH7_VmExtractClass(pThis->pVm,"Throwable",sizeof("Throwable")-1,FALSE,0);
	if( pThrowable && pPrev && !PH7_VmInstanceOf(pPrev->pClass,pThrowable) ){
		return 0;
	}
	return pPrev;
}
/*
 * php's zend_exception_set_previous: hang pPrev (the exception a new throw
 * supersedes) at the END of pThis's chain -- an explicitly constructed previous
 * is kept and pPrev goes below it -- unless pPrev's own chain already reaches the
 * link being extended (`throw $e` out of a finally run for an exception chained
 * on $e), where it is dropped, so no chain ever loops. The link takes a ref on
 * pPrev; the slot is released by the normal instance teardown.
 */
static void VmExceptionLinkPrevious(ph7_class_instance *pThis,ph7_class_instance *pPrev)
{
	ph7_class_instance *pEx = pThis;
	if( pThis == 0 || pPrev == 0 || pThis == pPrev ){
		return;
	}
	do{
		ph7_class_instance *pAnc;
		ph7_value *pValue;
		for( pAnc = VmExceptionGetPrevious(pPrev) ; pAnc ; pAnc = VmExceptionGetPrevious(pAnc) ){
			if( pAnc == pEx ){
				return;
			}
		}
		pValue = PH7_ClassInstanceFetchAttr(pEx,&sExcPrevName);
		if( pValue == 0 ){
			return; /* (not the Exception/Error model) */
		}
		if( (pValue->iFlags & MEMOBJ_OBJ) == 0 ){
			pPrev->iRef++;
			/* (a scalar a subclass wrote is released before the overwrite) */
			PH7_MemObjRelease(pValue);
			pValue->x.pOther = pPrev;
			MemObjSetType(pValue,MEMOBJ_OBJ);
			return;
		}
		pEx = VmExceptionGetPrevious(pEx);
	}while( pEx && pEx != pPrev );
}
/* The same link for the callers outside this file. */
PH7_PRIVATE void PH7_VmExceptionChainPrevious(ph7_class_instance *pThis,ph7_class_instance *pPrev)
{
	VmExceptionLinkPrevious(pThis,pPrev);
}
/*
 * Append the message of the exception instance pThis to pOut by invoking its
 * getMessage() (so a user override is honored). A no-op if the method is
 * absent or yields an empty string.
 */
/*
 * Read a Throwable's `line` (the site it was created at — see PH7_VmStampThrowableSite).
 * 0 when the class exposes no getLine().
 */
static sxu32 VmExtractExceptionLine(ph7_vm *pVm,ph7_class_instance *pThis)
{
	ph7_class_method *pGetLine;
	ph7_value sLine;
	sxu32 nLine = 0;
	pGetLine = PH7_ClassExtractMethod(pThis->pClass,"getLine",sizeof("getLine")-1);
	if( pGetLine == 0 ){
		return 0;
	}
	PH7_MemObjInit(pVm,&sLine);
	if( PH7_VmCallClassMethod(&(*pVm),pThis,pGetLine,&sLine,0,0) == SXRET_OK ){
		sxi64 n = ph7_value_to_int64(&sLine);
		if( n > 0 ){
			nLine = (sxu32)n;
		}
	}
	PH7_MemObjRelease(&sLine);
	return nLine;
}
/*
 * The throwable's own `file` -- what php's uncaught report names. Read through
 * `getFile()`, the way the message and the line beside it are read: the accessor is
 * `final` in php (and refused here too), so it can only ever answer the property.
 */
static void VmExtractExceptionFile(ph7_vm *pVm,ph7_class_instance *pThis,SyBlob *pOut)
{
	ph7_class_method *pGetFile;
	ph7_value sFile;
	const char *zTmp;
	int nTmp;
	pGetFile = PH7_ClassExtractMethod(pThis->pClass,"getFile",sizeof("getFile")-1);
	if( pGetFile == 0 ){
		return;
	}
	PH7_MemObjInit(pVm,&sFile);
	if( PH7_VmCallClassMethod(&(*pVm),pThis,pGetFile,&sFile,0,0) == SXRET_OK ){
		zTmp = ph7_value_to_string(&sFile,&nTmp);
		if( zTmp && nTmp > 0 ){
			SyBlobAppend(pOut,zTmp,(sxu32)nTmp);
		}
	}
	PH7_MemObjRelease(&sFile);
}
static void VmExtractExceptionMessage(ph7_vm *pVm,ph7_class_instance *pThis,SyBlob *pOut)
{
	ph7_class_method *pGetMessage;
	ph7_value sMsg;
	const char *zTmp;
	int nTmp;
	pGetMessage = PH7_ClassExtractMethod(pThis->pClass,"getMessage",sizeof("getMessage")-1);
	if( pGetMessage == 0 ){
		return;
	}
	PH7_MemObjInit(pVm,&sMsg);
	if( PH7_VmCallClassMethod(&(*pVm),pThis,pGetMessage,&sMsg,0,0) == SXRET_OK ){
		zTmp = ph7_value_to_string(&sMsg,&nTmp);
		if( zTmp && nTmp > 0 ){
			SyBlobAppend(pOut,zTmp,(sxu32)nTmp);
		}
	}
	PH7_MemObjRelease(&sMsg);
}
/*
 * Emit a PHP-compatible uncaught-exception report for pThis, walking its
 * `$previous` chain. PHP prints the DEEPEST previous as "Uncaught", then each
 * outer one as "Next ...", with a single "thrown in ..." trailer after the
 * outermost (the actually-uncaught) exception.
 *
 * The walk starts at pThis (outermost) and follows $previous inward; entries
 * are rendered in reverse (deepest first). A cyclic $previous (e.g.
 * $a->previous = $a, or A<->B) is broken on the first already-seen instance so
 * it is not duplicated, and the depth is hard-capped as a final backstop.
 */
#define VM_EXCEPTION_CHAIN_MAX 64
static sxi32 VmReportUncaughtChain(ph7_vm *pVm,ph7_class_instance *pThis,const char *zFuncName,int nFuncLen)
{
	ph7_class_instance *apChain[VM_EXCEPTION_CHAIN_MAX];
	int nChain = 0;
	int i;
	SyBlob sOut;
	/* The report's label is the HEAD entry's: only that one can be a bare
	 * `Parse error` (an uncaught ParseError reports as the E_PARSE it stands
	 * for), and a chain's head is always an ordinary `Fatal error`. */
	const char *zLabel = "Fatal error";
	/* Same rule as VmReportUncaughtException: an uncaught exception is a
	 * fatal — php exits 255 whether or not the report is displayed. One rule
	 * per report entry point, so a future direct caller can't miss it. */
	pVm->iExitStatus = 255;
	VmFatalHttpStatus(pVm);
	/* Rendered whether or not it is shown, as in VmReportUncaughtException. */
	/* Collect outermost -> deepest, stopping on a cycle (an instance already
	 * collected) or the hard cap. */
	while( pThis && nChain < VM_EXCEPTION_CHAIN_MAX ){
		for( i = 0 ; i < nChain ; ++i ){
			if( apChain[i] == pThis ){
				pThis = 0; /* cycle: stop the walk */
				break;
			}
		}
		if( pThis == 0 ){
			break;
		}
		apChain[nChain++] = pThis;
		pThis = VmExceptionGetPrevious(pThis);
	}
	SyBlobInit(&sOut,&pVm->sAllocator);
	/* Render deepest -> outermost: index nChain-1 is the deepest ("Uncaught"),
	 * index 0 is the outermost (gets the "thrown in" trailer). */
	for( i = nChain - 1 ; i >= 0 ; --i ){
		ph7_class_instance *pEnt = apChain[i];
		SyBlob sMsg;
		SyBlob sFile;
		SyString sThrowFile;
		sxu32 nEntLine;
		SyBlobInit(&sMsg,&pVm->sAllocator);
		SyBlobInit(&sFile,&pVm->sAllocator);
		VmExtractExceptionMessage(pVm,pEnt,&sMsg);
		/* Each link of the chain reports its OWN file and line: php prints the
		 * deepest as "Uncaught", every outer one as "Next ...", and they routinely
		 * come from different packages. Both accessors run PHP code, so read them
		 * before the render rather than inside its argument list. */
		VmExtractExceptionFile(pVm,pEnt,&sFile);
		nEntLine = VmExtractExceptionLine(pVm,pEnt);
		SyStringInitFromBuf(&sThrowFile,SyBlobData(&sFile),SyBlobLength(&sFile));
		VmRenderUncaughtEntry(pVm,&sOut,pEnt,
			pEnt->pClass->sName.zString,pEnt->pClass->sName.nByte,
			(const char *)SyBlobData(&sMsg),(sxu32)SyBlobLength(&sMsg),
			zFuncName,nFuncLen,
			(i == nChain - 1) ? TRUE : FALSE,   /* bFirst: deepest entry */
			(i == 0) ? TRUE : FALSE,            /* bLast: outermost entry */
			nEntLine,0,&sThrowFile,&zLabel);
		SyBlobRelease(&sFile);
		SyBlobRelease(&sMsg);
	}
	if( pVm->iErrMask & pVm->nLastErrType ){
		VmEmitFatalReport(pVm,zLabel,(const char *)SyBlobData(&sOut),SyBlobLength(&sOut));
	}
	SyBlobRelease(&sOut);
	return pVm->bErrReport ? PH7_ABORT : PH7_OK;
}
/*
 * The report for a throwable whose class overrides __toString(). php builds every
 * uncaught report out of that method -- `Uncaught <__toString()>` then `  thrown in F on
 * line N` -- and the engine's own Exception::__toString is the standard text, which
 * VmReportUncaughtChain renders without making the call. Only a USER override answers
 * something else, so only then is it called: whatever it returns is the whole body, no
 * class name, no stack trace, no `Next` chain. If the override throws, that throwable is
 * the one reported, by the uncaught path it escapes through during the call, and this
 * report adds nothing.
 */
static sxi32 VmReportUncaughtToString(ph7_vm *pVm,ph7_class_instance *pThis,ph7_class_method *pMeth)
{
	ph7_value sStr;
	SyBlob sOut,sFile;
	SyString sThrowFile;
	const char *zStr;
	int nStr = 0;
	sxu32 nLine;
	sxi32 rcCall;
	pVm->iExitStatus = 255;
	VmFatalHttpStatus(pVm);
	PH7_MemObjInit(pVm,&sStr);
	{
		/* php renders the report once the throw has unwound every frame, so the
		 * override runs as the engine's own call over {main} alone: `[internal
		 * function]: E->__toString()`, not the frames that threw. */
		VmFrame *pSaveFrame = pVm->pFrame,*pRoot = pVm->pFrame;
		while( pRoot && pRoot->pParent ){
			pRoot = pRoot->pParent;
		}
		pVm->pFrame = pRoot;
		pVm->bCallbackWeak = 1;
		rcCall = PH7_VmCallClassMethod(&(*pVm),pThis,pMeth,&sStr,0,0);
		pVm->bCallbackWeak = 0;   /* clear if the dispatch never reached an OP_CALL */
		pVm->pFrame = pSaveFrame;
	}
	if( rcCall != SXRET_OK ){
		PH7_MemObjRelease(&sStr);
		return PH7_ABORT;
	}
	SyBlobInit(&sFile,&pVm->sAllocator);
	VmExtractExceptionFile(pVm,pThis,&sFile);
	nLine = VmExtractExceptionLine(pVm,pThis);
	SyStringInitFromBuf(&sThrowFile,SyBlobData(&sFile),SyBlobLength(&sFile));
	SyBlobInit(&sOut,&pVm->sAllocator);
	SyBlobAppend(&sOut,"Uncaught ",sizeof("Uncaught ")-1);
	zStr = ph7_value_to_string(&sStr,&nStr);
	if( zStr && nStr > 0 ){
		SyBlobAppend(&sOut,zStr,(sxu32)nStr);
	}
	SyBlobAppend(&sOut,"\n  thrown",sizeof("\n  thrown")-1);
	VmRecordLastError(&(*pVm),1 /* E_ERROR */,(const char *)SyBlobData(&sOut),SyBlobLength(&sOut),
		sThrowFile.nByte > 0 ? &sThrowFile : 0,nLine);
	if( sThrowFile.nByte > 0 ){
		SyBlobFormat(&sOut," in %z on line %u",&sThrowFile,nLine);
	}
	if( pVm->iErrMask & pVm->nLastErrType ){
		VmEmitFatalReport(pVm,"Fatal error",(const char *)SyBlobData(&sOut),SyBlobLength(&sOut));
	}
	SyBlobRelease(&sOut);
	SyBlobRelease(&sFile);
	PH7_MemObjRelease(&sStr);
	return pVm->bErrReport ? PH7_ABORT : PH7_OK;
}
/*
 * Disarm the null-coalesce-assign scratch slot armed by LOAD_IDX iP2=3.
 *
 * Arming holds a ref on the cached ArrayAccess instance so it survives the
 * intervening RHS evaluation until NULLC_STORE consumes it. Anything that
 * abandons that store path before NULLC_STORE runs — an exception thrown
 * while evaluating the RHS, a re-arm for a different target — must disarm
 * here, both to release the leaked instance ref/key and to stop a later
 * unrelated NULLC_STORE from dispatching offsetSet() on the stale slot.
 */
PH7_PRIVATE void VmCoalesceDisarm(ph7_vm *pVm)
{
	if( pVm->bCoalesceArmed ){
		/* Detach first, release after: dropping the object or the KEY can run a
		 * destructor (`$o[new D] ??= v`), and one that throws reaches this very
		 * function again from the throw path -- which, with the slot still armed,
		 * released both a second time. */
		ph7_class_instance *pObj = pVm->pCoalesceObj;
		ph7_value sKey;
		PH7_MemObjInit(pVm,&sKey);
		PH7_MemObjStore(&pVm->sCoalesceKey,&sKey);
		PH7_MemObjRelease(&pVm->sCoalesceKey);
		pVm->pCoalesceObj = 0;
		pVm->bCoalesceArmed = 0;
		if( pObj ){
			PH7_ClassInstanceUnref(pObj);
		}
		PH7_MemObjRelease(&sKey);
	}
}
/*
 * Throw a PHP-compatible exception of the named class from inside the VM
 * bytecode dispatch loop (where no ph7_context is available). The message
 * is a literal, non-formatted string; callers that need formatting should
 * build the SyBlob themselves and pass its data + length.
 *
 * Returns SXERR_ABORT if the throw machinery itself fails, SXRET_OK on
 * successful throw (the caller should typically `goto Abort` afterwards if
 * the surrounding opcode cannot continue). Mirrors the inline pattern in
 * PH7_OP_THROW (see "case PH7_OP_THROW").
 */
static sxi32 VmThrowFromVmEx(ph7_vm *pVm,const char *zClass,const char *zMsg,sxu32 nMsg,
	ph7_class_instance *pPrev);
PH7_PRIVATE sxi32 VmThrowFromVm(
	ph7_vm *pVm,
	const char *zClass,
	const char *zMsg,
	sxu32 nMsg
){
	return VmThrowFromVmEx(pVm,zClass,zMsg,nMsg,0);
}
/* The same, with pPrev (may be 0) linked in as the new throwable's $previous --
 * php's zend_exception_set_previous for an engine refusal raised over a throw
 * the opcode held back behind the fence. */
PH7_PRIVATE sxi32 PH7_VmThrowFromVmPrev(ph7_vm *pVm,const char *zClass,const char *zMsg,sxu32 nMsg,
	ph7_class_instance *pPrev)
{
	return VmThrowFromVmEx(pVm,zClass,zMsg,nMsg,pPrev);
}
static sxi32 VmThrowFromVmEx(ph7_vm *pVm,const char *zClass,const char *zMsg,sxu32 nMsg,
	ph7_class_instance *pPrev)
{
	ph7_class *pClass;
	ph7_class_instance *pThis;
	ph7_class_method *pCons;
	VmFrame *pFrame;
	sxi32 rc;
	pClass = PH7_VmExtractClass(pVm,zClass,SyStrlen(zClass),TRUE,0);
	if( pClass == 0 ){
		return SXERR_ABORT;
	}
	pThis = PH7_NewClassInstance(pVm,pClass);
	if( pThis == 0 ){
		return SXERR_ABORT;
	}
	pCons = PH7_ClassExtractMethod(pClass,"__construct",sizeof("__construct")-1);
	if( pCons && VmExcCtorEnter(pVm) ){
		ph7_value sArg;
		ph7_value *apArg[1];
		SyString sMsgStr;
		SyStringInitFromBuf(&sMsgStr,zMsg,nMsg);
		PH7_MemObjInit(pVm,&sArg);
		PH7_MemObjInitFromString(pVm,&sArg,&sMsgStr);
		apArg[0] = &sArg;
		PH7_VmCallClassMethod(pVm,pThis,pCons,0,1,apArg);
		PH7_MemObjRelease(&sArg);
		pVm->nExcCtorDepth--;
	}
	if( pPrev ){
		VmExceptionLinkPrevious(pThis,pPrev);
	}
	pFrame = pVm->pFrame;
	if( pFrame ){
		pFrame = VmSkipExceptionFrames(pFrame);
		pFrame->iFlags |= VM_FRAME_THROW;
	}
	rc = VmThrowExceptionGive(pVm,pThis);
	return rc;
}
/*
 * A native compare handler REFUSED the pair (ph7_class::xCmp wrote a class name
 * into its context, which PH7_ClassNativeCmp parked on the VM). php raises that
 * exception out of the comparison itself; PH7_MemObjCmp cannot, because it is
 * also the comparator sort(), in_array(), max() and switch drive, none of which
 * is a throw boundary. So the refusal waits here until a site that CAN route a
 * throw asks for it — the comparison opcodes and the switch arm raise it where
 * the expression's value would have landed, and the host-call boundary raises it
 * on the builtin's own context, which is where every other builtin throw is
 * reported from. Both doors clear it first: a raise that itself unwinds must not
 * leave the record standing for the next comparison to fire again.
 */
PH7_PRIVATE int PH7_CmpRefusalPending(ph7_vm *pVm)
{
	return pVm->zCmpRefusalClass != 0;
}
PH7_PRIVATE void PH7_CmpRefusalNesting(ph7_vm *pVm)
{
	static const char zMsg[] = "Nesting level too deep - recursive dependency?";
	if( pVm->zCmpRefusalClass != 0 ){
		/* FIRST refusal wins, like every other writer of this record: a driver that
		 * keeps comparing after one must not overwrite the message the script sees. */
		return;
	}
	pVm->zCmpRefusalClass = "Error";
	SyMemcpy(zMsg,pVm->zCmpRefusalMsg,sizeof(zMsg));
}
PH7_PRIVATE void PH7_CmpRefusalClear(ph7_vm *pVm)
{
	pVm->zCmpRefusalClass = 0;
	pVm->zCmpRefusalMsg[0] = 0;
}
PH7_PRIVATE sxi32 PH7_CmpRefusalRaise(ph7_vm *pVm)
{
	const char *zClass = pVm->zCmpRefusalClass;
	char zMsg[sizeof(pVm->zCmpRefusalMsg)];
	if( zClass == 0 ){
		return SXRET_OK;
	}
	SyMemcpy(pVm->zCmpRefusalMsg,zMsg,sizeof(zMsg));
	PH7_CmpRefusalClear(&(*pVm));
	return VmThrowFromVm(&(*pVm),zClass,zMsg,(sxu32)SyStrlen(zMsg));
}
PH7_PRIVATE sxi32 PH7_CmpRefusalRaiseCtx(ph7_context *pCtx)
{
	ph7_vm *pVm = pCtx->pVm;
	const char *zClass = pVm->zCmpRefusalClass;
	char zMsg[sizeof(pVm->zCmpRefusalMsg)];
	if( zClass == 0 ){
		return SXRET_OK;
	}
	SyMemcpy(pVm->zCmpRefusalMsg,zMsg,sizeof(zMsg));
	PH7_CmpRefusalClear(&(*pVm));
	return PH7_VmThrowException(pCtx,zClass,"%s",zMsg);
}
/*
 * php's arithmetic operand contract, which PH7 never enforced — every case below was a
 * SILENT WRONG ANSWER: `5 + "abc"` evaluated to int(5), `1 * "x"` to int(0), `[1] + 1`
 * returned the array, and `5 / "x"` raised DivisionByZero instead of a TypeError.
 *
 *   int/float/bool/null      arithmetic proceeds
 *   fully numeric string     proceeds ("1e3", " 5 ")
 *   LEADING-numeric string   proceeds on the numeric prefix, with a warning
 *                            ("5abc" + 1 == 6, "A non-numeric value encountered")
 *   non-numeric string       TypeError: Unsupported operand types: int + string
 *   array                    TypeError, EXCEPT array + array, which is php's union
 *   object/resource          TypeError, naming the object's CLASS
 *
 * Returns SXRET_OK to proceed, or the status of the thrown TypeError.
 */
/*
 * A running internal call's `args`, unless they were asked away
 * (DEBUG_BACKTRACE_IGNORE_ARGS): php lists an internal frame's arguments exactly as it
 * lists a user frame's, and always with the key, so `array_map('f', [1])` shows
 * ['f', [1]] above f's frame and a call that passed nothing shows [].
 */
static void VmTraceNativeArgs(ph7_vm *pVm,sxi32 iOptions,VmNativeCall *pNat,ph7_value *pEntry)
{
	ph7_value *pArg;
	ph7_class *pBox = 0;
	int i;
	if( (iOptions & 2 /*DEBUG_BACKTRACE_IGNORE_ARGS*/) != 0 ){
		return;
	}
	pArg = ph7_new_array(&(*pVm));
	if( pArg == 0 ){
		return;
	}
	for( i = 0 ; pNat && i < (pNat->aArgName ? pNat->nArgAll : pNat->nArg) ; i++ ){
		if( pNat->apArg[i] == 0 ){
			continue;
		}
		if( pNat->aArgName && pNat->aArgName[i].nByte > 0 ){
			ph7_value sKey;
			PH7_MemObjInitFromString(pVm,&sKey,&pNat->aArgName[i]);
			ph7_array_add_elem(pArg,&sKey,pNat->apArg[i]);
			PH7_MemObjRelease(&sKey);
		}else{
			ph7_array_add_elem(pArg,0,pNat->apArg[i]);
		}
		if( pNat->pClass == 0 ? PH7_BuiltinParamIsSensitive(pNat->pName,(sxu32)i)
		    : PH7_BuiltinMethodParamIsSensitive(pNat->pClass,pNat->pName,(sxu32)i) ){
			/* (php's own `#[\SensitiveParameter]`: see VmRedactSensitiveArgs) */
			ph7_hashmap *pMap = (ph7_hashmap *)pArg->x.pOther;
			ph7_value *pLast = pMap && PH7_HashmapLast(pMap) ? HashmapExtractNodeValue(PH7_HashmapLast(pMap)) : 0;
			if( pLast ){
				VmSensitiveBox(pVm,pLast,&pBox);
			}
		}
	}
	ph7_array_add_strkey_elem(pEntry,"args",pArg);
	ph7_release_value(&(*pVm),pArg);
}
/*
 * The frame of the INTERNAL function or method that reached for pFrame's body as a
 * callback (VM_FRAME_NATIVE_CALLER's pNativeCaller, or the Fiber method that last
 * entered a fiber's body, VM_FRAME_FIBER). It carries the userland call site the
 * callback's own frame declines, and php gives it `file`, `line` and `function`, plus
 * `class`, `object` (PROVIDE_OBJECT only) and `type` for a method -- in that order,
 * which is not a user frame's -- and then `args`, which only a fiber's entry has the
 * record to list; a dispatch no record describes shows none.
 */
static void VmTraceNativeCallerEntry(ph7_vm *pVm,sxi32 iOptions,VmFrame *pFrame,
	SyString *pFile,ph7_value *pValue,ph7_value *pList)
{
	SyString *pNatFile = SyStringLength(&pFrame->sCallFile) > 0 ? &pFrame->sCallFile : pFile;
	ph7_class_instance *pRecv = pFrame->pNativeCallerThis;
	ph7_value *pNat = ph7_new_array(&(*pVm));
	if( pNat == 0 ){
		return;
	}
	if( pNatFile ){
		ph7_value_string(pValue,pNatFile->zString,(int)pNatFile->nByte);
		ph7_array_add_strkey_elem(pNat,"file",pValue);
		ph7_value_reset_string_cursor(pValue);
	}
	ph7_value_int(pValue,(int)(pFrame->nCallLine ? pFrame->nCallLine : 1));
	ph7_array_add_strkey_elem(pNat,"line",pValue);
	ph7_value_string(pValue,pFrame->pNativeCaller->zString,(int)pFrame->pNativeCaller->nByte);
	ph7_array_add_strkey_elem(pNat,"function",pValue);
	ph7_value_reset_string_cursor(pValue);
	if( pRecv && pRecv->pClass ){
		ph7_value_string(pValue,pRecv->pClass->sName.zString,(int)pRecv->pClass->sName.nByte);
		ph7_array_add_strkey_elem(pNat,"class",pValue);
		ph7_value_reset_string_cursor(pValue);
		if( iOptions & 1 /*DEBUG_BACKTRACE_PROVIDE_OBJECT*/ ){
			ph7_value *pObjVal = ph7_new_scalar(&(*pVm));
			if( pObjVal ){
				pRecv->iRef++;
				pObjVal->x.pOther = pRecv;
				MemObjSetType(pObjVal,MEMOBJ_OBJ);
				ph7_array_add_strkey_elem(pNat,"object",pObjVal);
				ph7_release_value(&(*pVm),pObjVal);
			}
		}
		ph7_value_string(pValue,"->",2);
		ph7_array_add_strkey_elem(pNat,"type",pValue);
		ph7_value_reset_string_cursor(pValue);
	}
	if( pFrame->iFlags & VM_FRAME_FIBER ){
		VmTraceNativeArgs(&(*pVm),iOptions,pFrame->pNativeCallerRec,pNat);
	}
	ph7_array_add_elem(pList,0,pNat);
	ph7_release_value(&(*pVm),pNat);
}
/*
 * The running internal call made before pNat, stepping over any a folded forward left
 * (VmNativeCall.bElided): php's compiler turned that call_user_func into a direct call,
 * so what it ran was reached from wherever the forward itself was.
 */
static VmNativeCall * VmNativeCallPrev(VmNativeCall *pNat)
{
	for( pNat = pNat->pPrev ; pNat && pNat->bElided ; pNat = pNat->pPrev ){
	}
	return pNat;
}
/*
 * Are two running internal calls one NEST -- the second reached from inside the first,
 * with no userland code between? They share an activation, and they share the include
 * depth too: a builtin that loads a unit (spl_autoload()) runs it in its caller's
 * activation, so a call that unit makes is on the same frame but is not inside the
 * builtin as far as php's trace goes. It has a call site of its own.
 */
static int VmNativeCallSameNest(const VmNativeCall *pA,const VmNativeCall *pB)
{
	return pA && pB && pA->pFrame == pB->pFrame && pA->nIncDepth == pB->nIncDepth;
}
/*
 * Render pNat and every internal call of its nest it was reached from, innermost first:
 * each inner one with no file or line -- php's `[internal function]` -- and the
 * outermost, the one userland code called, at pOuterFile and nOuterLine (the record's
 * own line when that is 0). Answers how many entries it added.
 */
static sxi32 VmTraceNativeNest(ph7_vm *pVm,sxi32 iOptions,sxi32 iLimit,sxi32 nDone,
	VmNativeCall *pNat,SyString *pOuterFile,sxu32 nOuterLine,ph7_value *pValue,ph7_value *pList)
{
	VmNativeCall *pFirst = pNat;
	sxi32 nAdded = 0;
	for( ; VmNativeCallSameNest(pNat,pFirst) ; pNat = VmNativeCallPrev(pNat) ){
		ph7_value *pEntry;
		if( iLimit != 0 && nDone + nAdded >= iLimit ){
			break;
		}
		pEntry = ph7_new_array(&(*pVm));
		if( pEntry == 0 ){
			break;
		}
		nAdded++;
		if( !VmNativeCallSameNest(VmNativeCallPrev(pNat),pNat) ){
			/* The outermost: the one userland code called. */
			if( pOuterFile ){
				ph7_value_string(pValue,pOuterFile->zString,(int)pOuterFile->nByte);
				ph7_array_add_strkey_elem(pEntry,"file",pValue);
				ph7_value_reset_string_cursor(pValue);
			}
			ph7_value_int(pValue,(int)(nOuterLine ? nOuterLine : (pNat->nLine ? pNat->nLine : 1)));
			ph7_array_add_strkey_elem(pEntry,"line",pValue);
		}
		ph7_value_string(pValue,pNat->pName->zString,(int)pNat->pName->nByte);
		ph7_array_add_strkey_elem(pEntry,"function",pValue);
		ph7_value_reset_string_cursor(pValue);
		if( pNat->pClass ){
			ph7_value_string(pValue,pNat->pClass->sName.zString,(int)pNat->pClass->sName.nByte);
			ph7_array_add_strkey_elem(pEntry,"class",pValue);
			ph7_value_reset_string_cursor(pValue);
			ph7_value_string(pValue,pNat->bStatic ? "::" : "->",2);
			ph7_array_add_strkey_elem(pEntry,"type",pValue);
			ph7_value_reset_string_cursor(pValue);
		}
		VmTraceNativeArgs(&(*pVm),iOptions,pNat,pEntry);
		ph7_array_add_elem(pList,0,pEntry);
		ph7_release_value(&(*pVm),pEntry);
	}
	return nAdded;
}
/*
 * The INTERNAL calls that reached for pFrame's body as a callback. There can be more
 * than one: `array_map('call_user_func', ['f'])` runs f from inside call_user_func,
 * itself run from inside array_map, and php gives each a frame -- the inner ones with
 * no file or line, the outermost with the userland call site. They are exactly the
 * innermost nest of running records entered from the activation above pFrame
 * (VmNativeCall), since that activation is suspended in the outermost of them; a native
 * method is named the way php names it, by its declaring class and its own separator.
 * Answers how many entries it added; 0 leaves the frame's single pNativeCaller to
 * VmTraceNativeCallerEntry, which is also the only rendering for a dispatch no record
 * describes (a shutdown function, an autoloader an opcode triggered).
 */
static sxi32 VmTraceNativeCallerChain(ph7_vm *pVm,sxi32 iOptions,sxi32 iLimit,sxi32 nDone,
	VmFrame *pFrame,SyString *pFile,ph7_value *pValue,ph7_value *pList)
{
	VmNativeCall *pNat = pVm->pNativeCall;
	while( pNat && (pNat->bElided || pNat->pFrame != (void *)pFrame->pParent) ){
		pNat = pNat->pPrev;
	}
	return VmTraceNativeNest(&(*pVm),iOptions,iLimit,nDone,pNat,
		SyStringLength(&pFrame->sCallFile) > 0 ? &pFrame->sCallFile : pFile,
		pFrame->nCallLine ? pFrame->nCallLine : 1,pValue,pList);
}
/*
 * VmSkipExceptionFrames for a trace. A fiber's TRAMPOLINE body frame is transparent --
 * the callee it dispatched pushed the frame the trace shows -- but the Fiber method
 * that entered it is still a frame of php's, so it is emitted on the way past.
 */
static VmFrame * VmTraceSkipFrames(ph7_vm *pVm,sxi32 iOptions,sxi32 iLimit,sxi32 *pnDone,
	VmFrame *pFrame,SyString *pFile,ph7_value *pValue,ph7_value *pList)
{
	while( pFrame->pParent && (pFrame->iFlags & VM_FRAME_EXCEPTION) ){
		if( (pFrame->iFlags & VM_FRAME_FIBER) && pFrame->pNativeCaller
		 && (iLimit == 0 || *pnDone < iLimit) ){
			(*pnDone)++;
			VmTraceNativeCallerEntry(&(*pVm),iOptions,pFrame,pFile,pValue,pList);
		}
		pFrame = pFrame->pParent;
	}
	return pFrame;
}
/*
 * Build php's backtrace (innermost active call first) into pList: one map per
 * ACTIVE call frame, describing the callee (function/class) and the CALL SITE
 * position -- so a frame can see who called it. Shared by debug_backtrace() and
 * the Throwable trace stamp so BOTH walk the full frame chain identically (the
 * stamp used to emit only the innermost frame, truncating every exception trace
 * to depth 1).
 *   iOptions bit1 = DEBUG_BACKTRACE_PROVIDE_OBJECT (attach the frame's $this as
 *   'object'); bit2 = DEBUG_BACKTRACE_IGNORE_ARGS (omit the 'args' list); bit8 =
 *   lead with the INTERNAL functions and methods currently running, which is
 *   php's exception trace and is NOT debug_backtrace() (php leaves its own
 *   internal frame off the array it hands back).
 * php's exception trace passes no PROVIDE_OBJECT, and IGNORE_ARGS while
 * zend.exception_ignore_args is On -- then its frame shape is
 * file/line/function[/class/type].
 */
/* One `[constant expression]()` pseudo-frame of the trace (aConstExprSite[iCx]). */
static void VmTraceConstExprSite(ph7_vm *pVm,sxu32 iCx,ph7_value *pValue,ph7_value *pList)
{
	ph7_value *pCxEntry = ph7_new_array(&(*pVm));
	if( pCxEntry == 0 ){
		return;
	}
	if( pVm->aConstExprSite[iCx].pFile && SyStringLength(pVm->aConstExprSite[iCx].pFile) > 0 ){
		ph7_value_string(pValue,pVm->aConstExprSite[iCx].pFile->zString,
			(int)pVm->aConstExprSite[iCx].pFile->nByte);
		ph7_array_add_strkey_elem(pCxEntry,"file",pValue);
		ph7_value_reset_string_cursor(pValue);
	}
	ph7_value_int(pValue,(int)pVm->aConstExprSite[iCx].nLine);
	ph7_array_add_strkey_elem(pCxEntry,"line",pValue);
	ph7_value_string(pValue,"[constant expression]",-1);
	ph7_array_add_strkey_elem(pCxEntry,"function",pValue);
	ph7_value_reset_string_cursor(pValue);
	/* (php's pseudo-frame carries no `args`, kept or not) */
	ph7_array_add_elem(pList,0,pCxEntry);
	ph7_release_value(&(*pVm),pCxEntry);
}
/* php drops the pseudo-frame a throw would print as #0 when it names the very
 * file and line the throw is stamped with -- the initializer's own: an access on
 * the line it was written on (`class C { const K = 1 + X; } C::K;`) traces
 * nothing for it. */
static int VmTraceConstExprIsThrowSite(ph7_vm *pVm,sxu32 iCx,sxi32 iOptions,sxi32 nDone)
{
	SyString *pInit = pVm->aConstExprSite[iCx].pInitFile;
	SyString *pAt = pVm->aConstExprSite[iCx].pFile;
	if( nDone != 0 || (iOptions & 8) == 0 || pInit == 0 || pAt == 0
	 || pVm->aConstExprSite[iCx].nLine != pVm->nCurLine ){
		return 0;
	}
	return SyStringCmp(pInit,pAt,SyMemcmp) == 0;
}
PH7_PRIVATE void VmBuildBacktrace(ph7_vm *pVm,sxi32 iOptions,sxi32 iLimit,ph7_value *pList)
{
	SyString *pFile;
	VmFrame *pFrame;
	ph7_value *pValue;
	sxi32 nDone = 0;
	sxu32 nCxDone = 0;   /* the sites already emitted inside an internal call */
	pValue = ph7_new_scalar(&(*pVm));
	if( pValue == 0 ){
		return;
	}
	pFile = (SyString *)SySetPeek(&pVm->aFiles);
	/* The INTERNAL functions and methods running right now come first: php gives each
	 * an execute_data of its own, so a throw raised inside a C body names that body as
	 * frame #0 (`#0 file(line): str_repeat()`), and a native method names its class
	 * too (`#0 file(line): SplFileObject->__construct()`). Only the run entered from
	 * THIS activation is emitted here -- one entered from further out is reached by the
	 * VM_FRAME_NATIVE_CALLER path below, which already renders it, and emitting it
	 * twice would double every array_map() line. Off for debug_backtrace(), which php
	 * leaves its own frame out of. */
	if( (iOptions & 8) != 0 ){
		VmNativeCall *pNat = pVm->pNativeCall;
		if( pNat && pNat->bElided ){
			pNat = VmNativeCallPrev(pNat);
		}
		/* ...and only the nest the running code called: a builtin that loaded the
		 * unit now running (spl_autoload()) is on this activation too, but is reached
		 * by the include walk below, where php's trace puts it. */
		while( pNat && pNat->pFrame == (void *)pVm->pFrame
		    && pNat->nIncDepth == SySetUsed(&pVm->aIncFrame) ){
			ph7_value *pNatEntry;
			sxu32 iCx;
			/* A class initializer an INTERNAL call evaluated (`constant('C::K')`) is
			 * inner to that call: its pseudo-frame comes first */
			for( iCx = pVm->nConstExprSite ; iCx > 0 ; ){
				iCx--;
				if( pVm->aConstExprSite[iCx].pNat == (void *)pNat ){
					if( iLimit != 0 && nDone >= iLimit ){
						break;
					}
					nCxDone |= (sxu32)1 << iCx;
					if( VmTraceConstExprIsThrowSite(&(*pVm),iCx,iOptions,nDone) ){
						continue;
					}
					nDone++;
					VmTraceConstExprSite(&(*pVm),iCx,pValue,pList);
				}
			}
			if( iLimit != 0 && nDone >= iLimit ){
				break;
			}
			pNatEntry = ph7_new_array(&(*pVm));
			if( pNatEntry == 0 ){
				break;
			}
			nDone++;
			/* A call made from inside ANOTHER internal function has no source position
			 * at all, and php omits both keys rather than inventing one -- that is the
			 * `#0 [internal function]: str_repeat()` under `array_map('str_repeat',…)`.
			 * The predecessor sharing this record's activation is exactly that case, and
			 * so is a C function a fiber runs AS its body: its record sits on the fiber
			 * trampoline's transparent frame, called by Fiber->start() rather than by
			 * any bytecode. */
			if( !VmNativeCallSameNest(VmNativeCallPrev(pNat),pNat) && !pNat->bSiteless
			 && (pVm->pFrame->iFlags & (VM_FRAME_FIBER|VM_FRAME_EXCEPTION))
					!= (VM_FRAME_FIBER|VM_FRAME_EXCEPTION) ){
				SyString *pNatFile = PH7_VmExecutingUnitFile(&(*pVm));
				if( pNatFile == 0 ){
					pNatFile = pFile;
				}
				if( pNatFile ){
					ph7_value_string(pValue,pNatFile->zString,(int)pNatFile->nByte);
					ph7_array_add_strkey_elem(pNatEntry,"file",pValue);
					ph7_value_reset_string_cursor(pValue);
				}
				ph7_value_int(pValue,(int)(pNat->nLine ? pNat->nLine : 1));
				ph7_array_add_strkey_elem(pNatEntry,"line",pValue);
			}
			ph7_value_string(pValue,pNat->pName->zString,(int)pNat->pName->nByte);
			ph7_array_add_strkey_elem(pNatEntry,"function",pValue);
			ph7_value_reset_string_cursor(pValue);
			if( pNat->pClass ){
				ph7_value_string(pValue,pNat->pClass->sName.zString,
					(int)pNat->pClass->sName.nByte);
				ph7_array_add_strkey_elem(pNatEntry,"class",pValue);
				ph7_value_reset_string_cursor(pValue);
				ph7_value_string(pValue,pNat->bStatic ? "::" : "->",2);
				ph7_array_add_strkey_elem(pNatEntry,"type",pValue);
				ph7_value_reset_string_cursor(pValue);
			}
			/* No 'object' here: php has none for an internal frame a throw left. */
			VmTraceNativeArgs(&(*pVm),iOptions,pNat,pNatEntry);
			ph7_array_add_elem(pList,0,pNatEntry);
			ph7_release_value(&(*pVm),pNatEntry);
			pNat = VmNativeCallPrev(pNat);
		}
	}
	pFrame = pVm->pFrame;
	if( pFrame && pFrame == pVm->pTraceSkipFrame ){
		pFrame = pFrame->pParent; /* a call-site refusal: the callee is not running yet */
	}
	pFrame = pFrame
		? VmTraceSkipFrames(&(*pVm),iOptions,iLimit,&nDone,pFrame,pFile,pValue,pList) : 0;
	while( pFrame ){
		/* A class initializer evaluated from THIS frame comes before everything it
		 * started: php's `[constant expression]()`, at the access's file and line */
		{
			sxu32 iCx = pVm->nConstExprSite;
			while( iCx > 0 ){
				iCx--;
				if( pVm->aConstExprSite[iCx].pFrame != (void *)pFrame || ((nCxDone >> iCx) & 1) ){
					continue;
				}
				if( iLimit != 0 && nDone >= iLimit ){
					break;
				}
				if( VmTraceConstExprIsThrowSite(&(*pVm),iCx,iOptions,nDone) ){
					continue;
				}
				nDone++;
				VmTraceConstExprSite(&(*pVm),iCx,pValue,pList);
			}
		}
		/* The include/require/eval activations started from THIS frame come first:
		 * they are still running, so they are inner to whatever called the frame.
		 * php shows each as a frame whose function is the construct's name, whose
		 * file and line are the call site, and whose single argument is the unit --
		 * except for the innermost entry of the whole trace, which php leaves
		 * argument-less. Nothing else records them: an include shares its caller's
		 * variable scope and pushes no VmFrame. */
		sxu32 nInc = SySetUsed(&pVm->aIncFrame);
		if( (iOptions & 4) != 0 && nInc > 0 && nDone == 0 ){
			/* The caller is a compile-time refusal, which php raises BEFORE it pushes
			 * the include/require/eval activation that is loading this unit -- so that
			 * one innermost activation is not on php's trace. (A class REDECLARATION
			 * is php's run-time refusal and does carry it; the caller says which.) */
			VmIncFrame *pTop = (VmIncFrame *)SySetAt(&pVm->aIncFrame,nInc - 1);
			if( pTop && pTop->pFrame == (void *)pFrame && pTop->pNat == 0 ){
				nInc--;
			}
		}
		while( nInc > 0 ){
			VmIncFrame *pInc = (VmIncFrame *)SySetAt(&pVm->aIncFrame,--nInc);
			ph7_value *pIncEntry;
			if( pInc == 0 || pInc->pFrame != (void *)pFrame ){
				continue;
			}
			if( iLimit != 0 && nDone >= iLimit ){
				break;
			}
			if( pInc->pNat ){
				/* A builtin loaded this unit (spl_autoload()): php has no include
				 * frame, only the builtin's and those of the internal calls that
				 * reached for it, the outermost at the line userland wrote. */
				nDone += VmTraceNativeNest(&(*pVm),iOptions,iLimit,nDone,pInc->pNat,
					SyStringLength(&pInc->sFile) > 0 ? &pInc->sFile : 0,0,pValue,pList);
				continue;
			}
			pIncEntry = ph7_new_array(&(*pVm));
			if( pIncEntry == 0 ){
				break;
			}
			nDone++;
			if( SyStringLength(&pInc->sFile) > 0 ){
				ph7_value_string(pValue,pInc->sFile.zString,(int)pInc->sFile.nByte);
				ph7_array_add_strkey_elem(pIncEntry,"file",pValue);
				ph7_value_reset_string_cursor(pValue);
			}
			ph7_value_int(pValue,(int)pInc->nLine);
			ph7_array_add_strkey_elem(pIncEntry,"line",pValue);
			ph7_value_string(pValue,pInc->zName,-1);
			ph7_array_add_strkey_elem(pIncEntry,"function",pValue);
			ph7_value_reset_string_cursor(pValue);
			if( SyStringLength(&pInc->sPath) > 0 && ph7_array_count(pList) > 0 ){
				ph7_value *pArgs = ph7_new_array(&(*pVm));
				if( pArgs ){
					ph7_value *pArg = ph7_new_scalar(&(*pVm));
					if( pArg ){
						ph7_value_string(pArg,pInc->sPath.zString,(int)pInc->sPath.nByte);
						ph7_array_add_elem(pArgs,0,pArg);
						ph7_release_value(&(*pVm),pArg);
					}
					ph7_array_add_strkey_elem(pIncEntry,"args",pArgs);
					ph7_release_value(&(*pVm),pArgs);
				}
			}
			ph7_array_add_elem(pList,0,pIncEntry);
			ph7_release_value(&(*pVm),pIncEntry);
		}
		/* $limit stops the walk after that many frames, 0 meaning "no limit".
		 * The test is php's own, on the NARROWED value: a limit that wraps
		 * negative reports NOTHING (frame 0 is already >= it), which is why
		 * debug_backtrace(0, PHP_INT_MAX) answers an empty array. */
		if( iLimit != 0 && nDone >= iLimit ){
			break;
		}
		nDone++;
		ph7_vm_func *pFunc = (ph7_vm_func *)pFrame->pUserData;
		ph7_value *pEntry;
		if( pFrame->pParent == 0 || pFunc == 0 ){
			/* The global frame is not a call: php stops before it (no "{main}"). */
			break;
		}
		pEntry = ph7_new_array(&(*pVm));
		if( pEntry == 0 ){
			break;
		}
		/* php's key order: file, line, function[, class, type][, object][, args]. */
		{
			/* A callback an INTERNAL function reached for has no userland call site, and
			 * php says so by OMITTING both keys -- `array_keys()` on such a frame answers
			 * `['function']` alone, and the renderer prints `[internal function]: `. The
			 * builtin that reached for it becomes a frame of its own, below. PHL gave the
			 * callback the builtin's OWN call site and emitted no second frame, so a
			 * program walking a trace saw one frame where php has two, and saw a file on
			 * a frame php leaves fileless. (Respect\Validation's exception walks a trace
			 * until a frame has no file; here it never stopped, and blamed an eval()'d
			 * unit for a throw written in a test file.) */
			SyString *pFrameFile = SyStringLength(&pFrame->sCallFile) > 0
				? &pFrame->sCallFile : pFile;
			if( pFrameFile && (pFrame->iFlags & (VM_FRAME_NATIVE_CALLER|VM_FRAME_NATIVE_TRACE|VM_FRAME_FIBER)) == 0 ){
				ph7_value_string(pValue,pFrameFile->zString,(int)pFrameFile->nByte);
				ph7_array_add_strkey_elem(pEntry,"file",pValue);
				ph7_value_reset_string_cursor(pValue);
			}
		}
		if( (pFrame->iFlags & (VM_FRAME_NATIVE_CALLER|VM_FRAME_NATIVE_TRACE|VM_FRAME_FIBER)) == 0 ){
			ph7_value_int(pValue,(int)(pFrame->nCallLine ? pFrame->nCallLine : 1));
			ph7_array_add_strkey_elem(pEntry,"line",pValue);
		}
		{
			const char *zDisp = 0;
			int nDisp = PH7_VmFuncDisplayName(&(*pVm),pFunc,&zDisp);
			ph7_value_string(pValue,zDisp,nDisp);
		}
		ph7_array_add_strkey_elem(pEntry,"function",pValue);
		ph7_value_reset_string_cursor(pValue);
		{
			/* php's 'class' is the DECLARING class of the executing method (where it
			 * is defined), NOT the runtime $this class — an inherited method called
			 * on a subclass reports the base. pFunc->pUserData is that declaring
			 * class (oo.c installs methods with it). 'type' is '->' for an instance
			 * call and '::' for a static one (so static frames get class/type too,
			 * which the old $this-only path dropped). Fall back to the $this class
			 * for a bound closure (has $this but is not VM_FUNC_CLASS_METHOD). */
			SyString *pClsName = 0;
			const char *zType = "->";
			int bStatic = 0;
			ph7_class_instance *pRecv = pFrame->pThis;
			if( (pFunc->iFlags & VM_FUNC_CLOSURE) && (pFunc->iFlags & VM_FUNC_CLASS_METHOD) == 0 ){
				/* A closure frame is its SCOPE's: `C->{closure:C::m():5}()` for one made in
				 * an instance method, `C::` for a static one, and nothing for one written at
				 * the top level and never bound. The receiver a closure made in a method
				 * carries is a frame VARIABLE here, not pFrame->pThis, which only a rebind
				 * sets; php's separator and `object` follow that receiver. */
				ph7_class *pScope;
				pRecv = PH7_VmFrameThis(&(*pVm),pFrame);
				pScope = (pFrame->iFlags & VM_FRAME_UNSCOPED) ? 0
					: PH7_VmClosureFuncScope(&(*pVm),pFunc,pFrame->pBoundScope,pRecv != 0,
						pFrame->pSelfClass);
				if( pScope ){
					pClsName = &pScope->sName;
					bStatic = pRecv == 0;
					zType = bStatic ? "::" : "->";
				}
			}else if( (pFunc->iFlags & VM_FUNC_CLASS_METHOD) && pFunc->pUserData ){
				/* php's separator says what the CALLEE is, not how the caller
				 * happened to reach it: a static method is `::` even when the
				 * calling frame has a $this bound (`self::s()` from inside an
				 * instance method), which the pThis test reported as `->`.
				 * ph7_class_method embeds its ph7_vm_func FIRST, so the method's
				 * own flags are one cast away. */
				ph7_class *pDecl = (ph7_class *)pFunc->pUserData;
				bStatic = (((ph7_class_method *)pFunc)->iFlags & PH7_CLASS_ATTR_STATIC) != 0;
				if( (pDecl->iFlags & PH7_CLASS_TRAIT) != 0 && pFrame->pSelfClass ){
					/* php COMPOSES a trait method into the using class, so a frame running
					 * one reports that class and never the trait. The class the call was
					 * made THROUGH names it -- the receiver's for an instance call, the
					 * named one for a static call -- and its ancestry is walked, so
					 * `class Base { use T; } class Kid extends Base {}` is Base from a Kid
					 * instance, where php composed the method. */
					pDecl = PH7_VmTraitUsingClass(&(*pVm),pDecl,pFrame->pSelfClass);
				}
				pClsName = &pDecl->sName;
				zType = bStatic ? "::" : "->";
			}else if( pFrame->pThis && pFrame->pThis->pClass ){
				pClsName = &pFrame->pThis->pClass->sName;
			}
			if( pClsName ){
				ph7_value_string(pValue,pClsName->zString,(int)pClsName->nByte);
				ph7_array_add_strkey_elem(pEntry,"class",pValue);
				ph7_value_reset_string_cursor(pValue);
				/* php's key order: class, object, type -- the object sits between */
				if( (iOptions & 1 /*DEBUG_BACKTRACE_PROVIDE_OBJECT*/) && pRecv
				 && !bStatic ){
					ph7_value *pObjVal = ph7_new_scalar(&(*pVm));
					if( pObjVal ){
						pRecv->iRef++;
						pObjVal->x.pOther = pRecv;
						MemObjSetType(pObjVal,MEMOBJ_OBJ);
						ph7_array_add_strkey_elem(pEntry,"object",pObjVal);
						ph7_release_value(&(*pVm),pObjVal);
					}
				}
				ph7_value_string(pValue,zType,(int)SyStrlen(zType));
				ph7_array_add_strkey_elem(pEntry,"type",pValue);
				ph7_value_reset_string_cursor(pValue);
			}
		}
		if( (iOptions & 2 /*DEBUG_BACKTRACE_IGNORE_ARGS*/) == 0 ){
			ph7_value *pArg = ph7_new_array(&(*pVm));
			if( pArg ){
				/* The arguments the caller actually PASSED, which is not the same
				 * list as the frame's installed slots -- see PH7_VmFrameActualArgs
				 * (shared with func_get_args()). A frame still BINDING them (an
				 * argument's TypeError) has no slots yet: its actuals are the
				 * operand-stack values OP_CALL published. */
				if( pFrame == (VmFrame *)pVm->pBindFrame && (pVm->pBindArgs || pVm->apBindArgv)
				 && VmBindingFrameArgs(&(*pVm),pFrame,pArg) ){
					/* (listed from the binding) */
				}else{
					PH7_VmFrameActualArgs(&(*pVm),pFrame,pArg,1);
				}
				VmRedactSensitiveArgs(&(*pVm),(ph7_vm_func *)pFrame->pUserData,pArg);
				ph7_array_add_strkey_elem(pEntry,"args",pArg);
				ph7_release_value(&(*pVm),pArg);
			}
		}
		ph7_array_add_elem(pList,0/* Automatic index assign*/,pEntry);
		ph7_release_value(&(*pVm),pEntry);
		if( (pFrame->iFlags & (VM_FRAME_NATIVE_CALLER|VM_FRAME_NATIVE_TRACE|VM_FRAME_FIBER)) != 0
		 && pFrame->pNativeCaller && !PH7_VmObIsShutdownCaller(pFrame->pNativeCaller) ){
			/* php gives the INTERNAL function that reached for the callback a frame of
			 * its own, and that one carries the userland call site the callback's frame
			 * just declined (VmTraceNativeCallerEntry). A fiber's body is one of these:
			 * php runs it as a callback of the Fiber method that entered it last.
			 *
			 * Not every such dispatch gets one: php's two FORWARDS, call_user_func()
			 * and call_user_func_array(), are ELIDED BY THE COMPILER when written
			 * literally, so the callback's frame is the caller's own -- and those
			 * spellings never reach here, because the forwards pass the caller's mode
			 * through PH7_VmCallUserFunctionWithMap and set no latch. A `$n('cuf')($c)`
			 * through a variable is NOT elided, does set the latch, and does get this
			 * frame, exactly as php's does. */
			sxi32 nChain;
			if( iLimit != 0 && nDone >= iLimit ){
				break;
			}
			nChain = (pFrame->iFlags & VM_FRAME_FIBER) == 0
				? VmTraceNativeCallerChain(&(*pVm),iOptions,iLimit,nDone,pFrame,pFile,pValue,pList)
				: 0;
			if( nChain > 0 ){
				nDone += nChain;
			}else{
				nDone++;
				VmTraceNativeCallerEntry(&(*pVm),iOptions,pFrame,pFile,pValue,pList);
			}
		}
		pFrame = pFrame->pParent
			? VmTraceSkipFrames(&(*pVm),iOptions,iLimit,&nDone,pFrame->pParent,pFile,pValue,pList)
			: 0;
	}
	ph7_release_value(&(*pVm),pValue);
}
/*
 * Stamp a freshly created Throwable with the site it was created at.
 *
 * php records `file`/`line` on the OBJECT at creation time -- not inside
 * Exception::__construct -- so a subclass that overrides the constructor and never
 * calls parent::__construct still reports the right position. The embedded
 * Exception/Error constructors used to assign `$this->line = __LINE__`, which
 * resolved against the EMBEDDED chunk (always line 1); they no longer touch either
 * field, and this runs for every instantiation path (OP_NEW and the engine's own
 * VmThrowBuiltinError / VmThrowFixedError).
 */
PH7_PRIVATE void PH7_VmStampThrowableSite(ph7_vm *pVm,ph7_class_instance *pThis)
{
	static const char *azField[] = { "file", "line", "trace" };
	ph7_class *pThrowable;
	SyString *pFile;
	SyString *pSiteFile;
	sxu32 nPreLine;
	int bLineZero = 0;
	sxu32 n;
	if( pThis == 0 || pThis->pClass == 0 ){
		return;
	}
	pThrowable = PH7_VmExtractClass(&(*pVm),"Throwable",sizeof("Throwable")-1,FALSE,0);
	if( pThrowable == 0 || !PH7_VmInstanceOf(pThis->pClass,pThrowable) ){
		return;
	}
	pFile = (SyString *)SySetPeek(&pVm->aFiles);
	/* getFile() is the file the `new` is WRITTEN in, which is the same question
	 * __FILE__ asks and PH7_VmExecutingUnitFile is the one answer to: the running
	 * function's DEFINING file, the include-stack top for code at a loaded unit's
	 * top level, and an eval()'d chunk's own name inside one. This asked it by
	 * hand and knew only the first half, so an undefined function called at the
	 * top level of a file some METHOD included was reported in the method's file
	 * (PHPUnit's TestSuiteLoader is exactly that shape, and named itself instead
	 * of the test file it had just loaded). */
	pSiteFile = PH7_VmExecutingUnitFile(&(*pVm));
	if( pSiteFile == 0 ){
		pSiteFile = pFile;
	}
	/* ...unless a prelude builtin is what is running: php has no frame for one,
	 * so the throw it makes is reported at the call the program wrote. Without
	 * this every exception these ~24 builtins raise answered getLine() 1 -- the
	 * whole embedded chunk is a single source line. */
	{
		SyString *pPreFile = 0;
		nPreLine = 0;
		if( PH7_VmPreludeBuiltinFrame(&(*pVm),&pPreFile,&nPreLine) ){
			if( pPreFile ){
				pSiteFile = pPreFile;
			}
			if( nPreLine < 1 ){
				nPreLine = 1;
			}
		}
	}
	/* ...and an argument refusal belongs to the refused parameter (VmArgSiteArm),
	 * which wins over both: a prelude builtin that calls back into user code is
	 * still not where the callee's parameter is written. One-shot. */
	if( pVm->nArgSiteLine ){
		if( pVm->pArgSiteFile && SyStringLength(pVm->pArgSiteFile) > 0 ){
			pSiteFile = (SyString *)pVm->pArgSiteFile;
		}
		nPreLine = pVm->nArgSiteLine;
		pVm->nArgSiteLine = 0;
		pVm->pArgSiteFile = 0;
	}
	if( pVm->pNativeCall && pVm->pNativeCall->bSiteless
	 && pVm->pNativeCall->pFrame == (void *)pVm->pFrame ){
		/* raised by an internal function the engine called with no PHP frame under
		 * it: php has no active file to name */
		static SyString sNoFile = { "[no active file]", sizeof("[no active file]")-1 };
		pSiteFile = &sNoFile;
		bLineZero = 1;
	}
	for( n = 0 ; n < SX_ARRAYSIZE(azField) ; ++n ){
		SyHashEntry *pEntry;
		VmClassAttr *pVmAttr;
		ph7_value *pAttrValue;
		pEntry = SyHashGet(&pThis->hAttr,(const void *)azField[n],SyStrlen(azField[n]));
		if( pEntry == 0 ){
			continue;
		}
		pVmAttr = (VmClassAttr *)pEntry->pUserData;
		pAttrValue = PH7_ClassInstanceExtractAttrValue(pThis,pVmAttr);
		if( pAttrValue == 0 ){
			continue;
		}
		/* The stamp IS this slot's initialization. `Error` declares
		 * `protected int $line` with no default (php's stub, and php's own
		 * Reflection agrees), so its slot starts UNINITIALIZED -- and writing
		 * it here without clearing that flag left every Error, TypeError and
		 * ValueError reporting `uninitialized(int)` in var_dump, one property
		 * short in the (array) cast, get_object_vars(), get_mangled_object_vars(),
		 * json_encode(), serialize() and array_walk(), while getLine() answered
		 * the real number. Exception hid it by declaring a default. */
		pVmAttr->iState &= ~VM_CLASS_ATTR_UNINIT;
		if( n == 0 ){
			if( pSiteFile ){
				/* Re-initializing the slot in place zeroes its own index, which a
				 * by-reference binding to it reads: array_walk()'s `&$v` over an
				 * exception bound slot 0 -- $GLOBALS -- and was refused. */
				sxu32 nSlot = pAttrValue->nIdx;
				PH7_MemObjRelease(pAttrValue);
				PH7_MemObjInitFromString(&(*pVm),pAttrValue,pSiteFile);
				pAttrValue->nIdx = nSlot;
			}
		}else if( n == 1 ){
			/* nLazyInitLine wins while a lazily-evaluated class initializer runs its
			 * OWN bytecode: php evaluates that expression AT THE ACCESS, so
			 * `class C { public static $s = UNDEF; } ... C::$s;` reports the
			 * access's line, not the declaration's. The depth test keeps the window
			 * off everything the initializer calls — an autoloader, a nested
			 * constant's evaluation — which report their own lines in both engines.
			 * (Enum cases never set it: php reports the CASE's own line there, and
			 * PHL already matches.) */
			sxu32 nLine = bLineZero ? 0 : nPreLine ? nPreLine
				: (pVm->nLazyInitLine && pVm->nVmExecDepth == pVm->nLazyInitDepth)
				? pVm->nLazyInitLine
				: (pVm->nCurLine ? pVm->nCurLine : 1);
			sxu32 nSlot = pAttrValue->nIdx;
			PH7_MemObjRelease(pAttrValue);
			PH7_MemObjInitFromInt(&(*pVm),pAttrValue,(sxi64)nLine);
			pAttrValue->nIdx = nSlot;
		}else{
			/* trace: php captures the FULL backtrace at the CREATION site (innermost
			 * = the function that ran `new`, reported at its call site). Reuse the
			 * shared walk with no PROVIDE_OBJECT, and with IGNORE_ARGS exactly when
			 * zend.exception_ignore_args says so -- php reads the directive here, at
			 * construction, so an ini_set() made after the throw changes nothing. */
			ph7_value *pList = ph7_new_array(&(*pVm));
			if( pList == 0 ){
				continue;
			}
			VmBuildBacktrace(&(*pVm),
				(PH7_VmIniGetBool(&(*pVm),"zend.exception_ignore_args",1) ? 2 : 0)|8,0,pList);
			/* Building the trace reserves new memobjs, which used to realloc
			 * pVm->aMemObj and INVALIDATE pAttrValue (a pointer INTO the pool,
			 * from PH7_ClassInstanceExtractAttrValue above). Redundant since P1
			 * (fixed segments); left for the harvest sweep. */
			pAttrValue = PH7_ClassInstanceExtractAttrValue(pThis,pVmAttr);
			if( pAttrValue ){
				PH7_MemObjRelease(pAttrValue);
				PH7_MemObjStore(pList,pAttrValue);
			}
			ph7_release_value(&(*pVm),pList);
		}
	}
}
PH7_PRIVATE const char * VmArithTypeName(ph7_value *pVal)
{
	if( (pVal->iFlags & MEMOBJ_OBJ) != 0 ){
		ph7_class_instance *pInst = (ph7_class_instance *)pVal->x.pOther;
		if( pInst && pInst->pClass ){
			return pInst->pClass->sName.zString;
		}
	}
	return ph7_type_name(pVal);
}
/*
 * php's VALUE name (zend_zval_value_name, 8.3+) rather than its TYPE name: a
 * boolean is named by the value it holds — `false` / `true` — everywhere php
 * describes an operand it could not use as one ("on false", "false given").
 * Deliberately NOT the whole diagnostic surface: the ZPP messages,
 * `Value of type bool is not callable` and `Unsupported operand types: bool +
 * array` stay on the TYPE name, which is why this sits beside VmArithTypeName
 * instead of replacing it.
 */
PH7_PRIVATE const char * VmArithValueName(ph7_value *pVal)
{
	if( (pVal->iFlags & (MEMOBJ_BOOL|MEMOBJ_OBJ)) == MEMOBJ_BOOL ){
		return pVal->x.iVal ? "true" : "false";
	}
	return VmArithTypeName(&(*pVal));
}
/*
 * php's ++/-- operand contract: an array, object or resource operand is a
 * TypeError ("Cannot increment array", "Cannot decrement P", "Cannot increment
 * resource"), never the silent no-op PH7 used to perform. Word it once here so
 * the plain opcode path and the hooked-property path cannot drift apart.
 * bIncr selects the verb; the value itself is left untouched by php.
 */
PH7_PRIVATE void VmIncDecTypeErrorMsg(ph7_value *pVal,int bIncr,SyBlob *pMsgOut)
{
	const char *zVerb = bIncr ? "increment" : "decrement";
	if( (pVal->iFlags & MEMOBJ_OBJ) != 0 ){
		ph7_class_instance *pInst = (ph7_class_instance *)pVal->x.pOther;
		if( pInst && pInst->pClass ){
			SyBlobFormat(pMsgOut,"Cannot %s %z",zVerb,&pInst->pClass->sDisp);
			return;
		}
	}
	SyBlobFormat(pMsgOut,"Cannot %s %s",zVerb,ph7_type_name(pVal));
}
/*
 * php's `&`, `|` and `^` over TWO STRINGS: a per-BYTE operation whose result is
 * a binary STRING, not an integer — `"abc" & "abd"` is "ab`", and PHL answered
 * int(0) for every such pair because it cast both sides to int first. `&` and
 * `^` stop at the SHORTER operand; `|` runs to the LONGER one, the missing bytes
 * reading as 0, so the longer operand's tail is copied verbatim. cOp is '&', '|'
 * or '^'; the result is appended to *pOut (the caller owns it).
 */
PH7_PRIVATE void VmStringBitwise(ph7_value *pLeft,ph7_value *pRight,int cOp,SyBlob *pOut)
{
	const unsigned char *zL = (const unsigned char *)SyBlobData(&pLeft->sBlob);
	const unsigned char *zR = (const unsigned char *)SyBlobData(&pRight->sBlob);
	sxu32 nL = SyBlobLength(&pLeft->sBlob);
	sxu32 nR = SyBlobLength(&pRight->sBlob);
	sxu32 nMin = nL < nR ? nL : nR;
	sxu32 i;
	for( i = 0 ; i < nMin ; ++i ){
		unsigned char c;
		if( cOp == '|' ){
			c = (unsigned char)(zL[i] | zR[i]);
		}else if( cOp == '^' ){
			c = (unsigned char)(zL[i] ^ zR[i]);
		}else{
			c = (unsigned char)(zL[i] & zR[i]);
		}
		SyBlobAppend(pOut,(const void *)&c,sizeof(char));
	}
	if( cOp == '|' && nL != nR ){
		const unsigned char *zTail = nL > nR ? &zL[nMin] : &zR[nMin];
		sxu32 nTail = (nL > nR ? nL : nR) - nMin;
		SyBlobAppend(pOut,(const void *)zTail,nTail);
	}
}
/*
 * php's operand name in the bitwise-not diagnostic. It is NOT the arithmetic
 * type name: zend spells a BOOL there as the literal `true`/`false` (where
 * "Unsupported operand types" says `bool`), and an object as its CLASS. Only the
 * types `~` refuses reach this — a string is complemented byte-wise and a
 * number is complemented as an integer — and an UNINITIALIZED slot is php's
 * null, which is what an undefined variable answers.
 */
PH7_PRIVATE void VmBitNotTypeErrorMsg(ph7_value *pVal,SyBlob *pMsgOut)
{
	if( (pVal->iFlags & MEMOBJ_OBJ) != 0 ){
		ph7_class_instance *pInst = (ph7_class_instance *)pVal->x.pOther;
		if( pInst && pInst->pClass ){
			SyBlobFormat(pMsgOut,"Cannot perform bitwise not on %z",&pInst->pClass->sDisp);
			return;
		}
	}
	if( pVal->iFlags & MEMOBJ_BOOL ){
		SyBlobFormat(pMsgOut,"Cannot perform bitwise not on %s",
			pVal->x.iVal ? "true" : "false");
	}else if( pVal->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_RES|MEMOBJ_OBJ) ){
		SyBlobFormat(pMsgOut,"Cannot perform bitwise not on %s",ph7_type_name(pVal));
	}else{
		SyBlobAppend(pMsgOut,"Cannot perform bitwise not on null",
			sizeof("Cannot perform bitwise not on null")-1);
	}
}
/*
 * php compiles unary minus as `$x * -1` and unary plus as `$x * 1`, so both
 * inherit the MULTIPLICATION operand contract -- message included: `-$o` is
 * "Unsupported operand types: P * int", `-[1]` is "array * int" and `-"abc"` is
 * "string * int", while a leading-numeric string ("-\"12abc\"") warns and
 * computes with the prefix. Classify pVal against that contract.
 */
PH7_PRIVATE sxi32 VmUnaryArithOperandCheck(ph7_vm *pVm,ph7_value *pVal,SyBlob *pMsgOut)
{
	ph7_value sInt;
	sxi32 rc;
	PH7_MemObjInitFromInt(&(*pVm),&sInt,1);
	rc = VmArithOperandCheck(&(*pVm),pVal,&sInt,"*",pMsgOut);
	PH7_MemObjRelease(&sInt);
	return rc;
}
/*
 * One arithmetic operator's whole prologue: php's do_operation handler first,
 * then the ordinary operand contract.
 *
 * php asks the LEFT operand's class for a handler and falls back to the RIGHT
 * one's, which is why an `int + Number` works as well as a `Number + int`. A
 * handler that answers writes into pDest (the slot the opcode was going to
 * leave its result in), so the caller's only job is to skip the numeric
 * arithmetic. A handler that REFUSES hands back an exception class and a
 * message, and the caller throws them where it would have thrown the TypeError
 * -- after settling the operand stack.
 */
/* Does this value's class declare php's do_operation? `++`/`--` ask before they
 * refuse an object, since everything below that refusal is numeric. */
PH7_PRIVATE int PH7_ValueHasArithHandler(ph7_value *pVal)
{
	ph7_class_instance *pInst;
	if( (pVal->iFlags & MEMOBJ_OBJ) == 0 || pVal->x.pOther == 0 ){
		return 0;
	}
	pInst = (ph7_class_instance *)pVal->x.pOther;
	return pInst->pClass != 0 && pInst->pClass->xArith != 0;
}
PH7_PRIVATE int VmArithOperandStep(ph7_vm *pVm,ph7_value *pLeft,ph7_value *pRight,
	const char *zOp,ph7_value *pDest,const char **pzClass,SyBlob *pMsgOut)
{
	ph7_class_instance *pInst = 0;
	int i;
	*pzClass = "TypeError";
	for( i = 0 ; i < 2 ; ++i ){
		ph7_value *pSide = i == 0 ? pLeft : pRight;
		if( (pSide->iFlags & MEMOBJ_OBJ) != 0 && pSide->x.pOther ){
			ph7_class_instance *pCand = (ph7_class_instance *)pSide->x.pOther;
			if( pCand->pClass && pCand->pClass->xArith ){
				pInst = pCand;
				break;
			}
		}
	}
	if( pInst ){
		PH7_NativeArithCtx sCtx;
		ph7_value sRes;
		PH7_MemObjInit(&(*pVm),&sRes);
		sCtx.zOp = zOp;
		sCtx.pLeft = pLeft;
		sCtx.pRight = pRight;
		sCtx.pResult = &sRes;
		sCtx.bHandled = 0;
		sCtx.zThrowClass = 0;
		sCtx.zThrowMsg[0] = 0;
		pInst->pClass->xArith(&(*pVm),pInst,&sCtx);
		if( sCtx.zThrowClass ){
			PH7_MemObjRelease(&sRes);
			*pzClass = sCtx.zThrowClass;
			SyBlobAppend(pMsgOut,sCtx.zThrowMsg,(sxu32)SyStrlen(sCtx.zThrowMsg));
			return PH7_ARITH_REFUSED;
		}
		if( sCtx.bHandled ){
			PH7_MemObjStore(&sRes,pDest);
			PH7_MemObjRelease(&sRes);
			return PH7_ARITH_HANDLED;
		}
		PH7_MemObjRelease(&sRes);
	}
	if( VmArithOperandCheck(&(*pVm),pLeft,pRight,zOp,pMsgOut) != SXRET_OK ){
		return PH7_ARITH_REFUSED;
	}
	return PH7_ARITH_ORDINARY;
}
PH7_PRIVATE sxi32 VmArithOperandCheck(ph7_vm *pVm,ph7_value *pLeft,ph7_value *pRight,const char *zOp,SyBlob *pMsgOut)
{
	int bBadL = 0, bBadR = 0;
	int i;
	ph7_value *apOperand[2];
	apOperand[0] = pLeft;
	apOperand[1] = pRight;
	/* array + array is php's union operator, not arithmetic */
	if( zOp[0] == '+' && zOp[1] == '\0'
	 && (pLeft->iFlags & MEMOBJ_HASHMAP) && (pRight->iFlags & MEMOBJ_HASHMAP) ){
		return SXRET_OK;
	}
	pVm->pCastWarned = 0;
	for( i = 0 ; i < 2 ; ++i ){
		ph7_value *pVal = apOperand[i];
		int bBad = 0;
#ifndef PH7_OMIT_FLOATING_POINT
		if( i == 1 && (pLeft->iFlags & MEMOBJ_REAL)
		 && (((zOp[0] == '%' || zOp[0] == '&' || zOp[0] == '|' || zOp[0] == '^') && zOp[1] == 0)
		  || ((zOp[0] == '<' || zOp[0] == '>') && zOp[1] == zOp[0])) ){
			/* An integer operator: php converts op1 -- and warns for a float
			 * out of the int range -- before it looks at op2 at all */
			double r = (double)pLeft->rVal;
			if( r != r || !PH7_RealFitsInt64(r) ){
				PH7_MemObjWarnIntCast(pLeft);
				pVm->pCastWarned = pLeft;
			}
		}
#endif
		if( pVal->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_OBJ|MEMOBJ_RES) ){
			bBad = 1;
			if( pVal->iFlags & MEMOBJ_OBJ ){
				ph7_class_instance *pInst = (ph7_class_instance *)pVal->x.pOther;
				/* A class whose cast_object really answers a number is an operand
				 * php accepts: `$xml->qty + 1` adds to the element's text. */
				if( pInst && pInst->pClass && PH7_ClassNumberIsString(pInst->pClass) ){
					bBad = 0;
				}
			}
		}else if( pVal->iFlags & MEMOBJ_STRING ){
			const char *zTail = 0;
			const char *zEnd = (const char *)SyBlobData(&pVal->sBlob) + SyBlobLength(&pVal->sBlob);
			if( !PH7_MemObjStringNumericPrefix(pVal,&zTail) ){
				/* Nothing numeric at all ("abc", "") -> TypeError. */
				bBad = 1;
			}else{
				/* Starts with a number. php only calls it numeric when the WHOLE string
				 * is consumed (bar trailing space); a leftover tail ("5abc", "0x1A") is a
				 * leading-numeric string -- php warns and computes with the prefix. */
				while( zTail < zEnd && (unsigned char)zTail[0] < 0xc0 && SyisSpace(zTail[0]) ){
					zTail++;
				}
				if( zTail < zEnd ){
					VmErrorFormat(&(*pVm),PH7_CTX_WARNING,"A non-numeric value encountered");
				}
			}
		}
		if( bBad ){
			if( i == 0 ){ bBadL = 1; } else { bBadR = 1; }
			/* php converts the operands one at a time and STOPS at the first one it
			 * refuses — the second is never looked at, so it never says anything about
			 * it. `"abc" + "5x"` is the TypeError alone, where walking both operands
			 * first announced `A non-numeric value encountered` for the "5x" php never
			 * reached. The other order is unaffected: `"5x" + "abc"` warns for the left
			 * operand and then throws, in both engines. */
			break;
		}
	}
	if( bBadL || bBadR ){
		/* Only CLASSIFY here — the caller must settle the operand stack BEFORE the throw,
		 * or the catch runs with the abandoned operands still on it and execution resumes
		 * inside the try (the catch fired, then `5 + "abc"` carried on and produced 5). */
		SyBlobFormat(pMsgOut,"Unsupported operand types: %s %s %s",
			VmArithTypeName(pLeft),zOp,VmArithTypeName(pRight));
		return SXERR_INVALID;
	}
	return SXRET_OK;
}
/*
 * Throw an internal exception instance that can be intercepted by try/catch.
 * iCode becomes the exception's $code (php's second constructor argument);
 * pass 0 for the engine errors that leave it at its default.
 */
static sxi32 VmThrowInternalAp(ph7_context *pCtx,const char *zClass,sxi32 iCode,ph7_class_instance *pPrev,const char *zFormat,va_list ap)
{
	ph7_vm *pVm;
	ph7_class *pClass;
	ph7_class_instance *pThis;
	ph7_class_method *pCons;
	ph7_value sArg,sCode;
	ph7_value *apArg[2];
	SyBlob sMsg;
	SyString sMsgStr;
	VmFrame *pFrame;
	sxi32 rc;

	if( pCtx == 0 || pCtx->pVm == 0 ){
		return PH7_ABORT;
	}
	pVm = pCtx->pVm;
	if( zClass == 0 || zClass[0] == 0 ){
		zClass = "Error";
	}
	/* The two degraded paths below cannot build the exception object, so they report an
	 * uncaught fatal with a trace instead. They record whatever status that reporting
	 * settled on, so the "nThrowRc mirrors what this function returned" invariant holds
	 * on every exit and a caller that returns PH7_OK anyway still cannot resume past a
	 * reported error (VmHostFuncThrowRc). */
	pClass = PH7_VmExtractClass(&(*pVm),zClass,SyStrlen(zClass),TRUE,0);
	if( pClass == 0 ){
		pCtx->nThrowRc = PH7_VmThrowExceptionTrace(pCtx,zClass,
			"Cannot throw internal exception, class '%s' is not available",
			zClass
			);
		return pCtx->nThrowRc;
	}
	pThis = PH7_NewClassInstance(&(*pVm),pClass);
	if( pThis == 0 ){
		pCtx->nThrowRc = PH7_VmThrowExceptionTrace(pCtx,zClass,
			"Cannot throw internal exception, PH7 is running out of memory"
			);
		return pCtx->nThrowRc;
	}

	SyBlobInit(&sMsg,&pVm->sAllocator);
	SyBlobFormatAp(&sMsg,zFormat,ap);

	{
		/* php's zend_throw_error()/zend_throw_exception() never call a
		 * constructor: they write the message (and code) properties. The ROOT
		 * class's constructor -- Exception's or Error's -- is exactly that and no
		 * more, so it is the one used, whatever the thrown class declares
		 * (FiberError's own refuses to run at all). */
		ph7_class *pRoot = pClass;
		while( pRoot->pBase ){
			pRoot = pRoot->pBase;
		}
		pCons = PH7_ClassExtractMethod(pRoot,"__construct",sizeof("__construct")-1);
	}
	if( pCons ){
		int nArg = 1;
		SyStringInitFromBuf(&sMsgStr,(const char *)SyBlobData(&sMsg),SyBlobLength(&sMsg));
		PH7_MemObjInitFromString(&(*pVm),&sArg,&sMsgStr);
		apArg[0] = &sArg;
		if( iCode != 0 ){
			PH7_MemObjInitFromInt(&(*pVm),&sCode,(sxi64)iCode);
			apArg[1] = &sCode;
			nArg = 2;
		}
		PH7_VmCallClassMethod(&(*pVm),pThis,pCons,0,nArg,apArg);
		if( iCode != 0 ){
			PH7_MemObjRelease(&sCode);
		}
		PH7_MemObjRelease(&sArg);
	}
	SyBlobRelease(&sMsg);
	VmExceptionLinkPrevious(pThis,pPrev);
	if( pVm->pHeldExc && pVm->pHeldCall == pVm->pNativeCall ){
		/* php's zend_throw_exception_internal: a throw while the running internal
		 * call has one PENDING (PH7_VmHoldException) takes it as its $previous,
		 * and the new one is what surfaces. */
		ph7_class_instance *pHeld = pVm->pHeldExc;
		pVm->pHeldExc = 0;
		pVm->pHeldCall = 0;
		VmExceptionLinkPrevious(pThis,pHeld);
		PH7_ClassInstanceUnref(pHeld);
	}

	pFrame = pVm->pFrame;
	if( pFrame ){
		pFrame = VmSkipExceptionFrames(pFrame);
		pFrame->iFlags |= VM_FRAME_THROW;
	}
	rc = VmThrowExceptionGive(&(*pVm),pThis);
	if( rc == SXERR_ABORT ){
		pCtx->nThrowRc = PH7_ABORT;
		return PH7_ABORT;
	}
	/* Record the status on the CALL CONTEXT as well. A host function that raises
	 * here and then returns PH7_OK anyway — because the throw sits in a shared
	 * argument-validation helper whose callers have no status channel — would
	 * otherwise let OP_CALL treat the call as a normal return: the catch has
	 * already run in place, so execution would carry on INSIDE the try the throw
	 * abandoned (and, uncaught, past the reported fatal). VmHostFuncThrowRc()
	 * re-reads this at the boundary; a caller that DOES propagate its rc is
	 * unaffected (the escalation only fires on a non-throwing status). Same
	 * rationale as VmBoundaryPark for callback throws, one call-frame narrower. */
	pCtx->nThrowRc = PH7_EXCEPTION;
	return PH7_EXCEPTION;
}
PH7_PRIVATE sxi32 PH7_VmThrowException(ph7_context *pCtx,const char *zClass,const char *zFormat,...)
{
	va_list ap;
	sxi32 rc;
	va_start(ap,zFormat);
	rc = VmThrowInternalAp(pCtx,zClass,0,0,zFormat,ap);
	va_end(ap);
	return rc;
}
/*
 * The exception php raises from a php_error_docref() warning under EH_THROW
 * (DateTime::modify(), SplFileObject's and DirectoryIterator's constructors):
 * its message is the warning's, so under html_errors it is escaped and carries
 * the docref_root manual link (VmHtmlInternalMessage).
 */
PH7_PRIVATE sxi32 PH7_VmThrowDocrefException(ph7_context *pCtx,const char *zClass,const char *zFormat,...)
{
	ph7_vm *pVm = pCtx->pVm;
	SyBlob sMsg,sHtml;
	va_list ap;
	sxi32 rc;
	SyBlobInit(&sMsg,&pVm->sAllocator);
	SyBlobInit(&sHtml,&pVm->sAllocator);
	va_start(ap,zFormat);
	SyBlobFormatAp(&sMsg,zFormat,ap);
	va_end(ap);
	if( pVm->bHtmlErrors ){
		if( !(VmDocrefRootSet(pVm)
		   && VmHtmlDocrefBody(pVm,&sHtml,(const char *)SyBlobData(&sMsg),SyBlobLength(&sMsg))) ){
			VmHtmlEscape(&sHtml,(const char *)SyBlobData(&sMsg),SyBlobLength(&sMsg));
		}
		rc = PH7_VmThrowException(pCtx,zClass,"%.*s",(int)SyBlobLength(&sHtml),(const char *)SyBlobData(&sHtml));
	}else{
		rc = PH7_VmThrowException(pCtx,zClass,"%.*s",(int)SyBlobLength(&sMsg),(const char *)SyBlobData(&sMsg));
	}
	SyBlobRelease(&sHtml);
	SyBlobRelease(&sMsg);
	return rc;
}
/*
 * Throw an instance a C door already holds (one reference, consumed): the exception
 * a throw fence parked while the door's operation went on, raised once it is over.
 */
/*
 * php's pending exception: a C function whose callee threw (an object whose
 * property default failed, say) is NOT unwound -- it carries on, raises its own
 * diagnostics, and the exception surfaces when it returns. PH7_VmHoldingCall
 * answers the internal call that may hold one: the running one, when it is the
 * code executing right now (its own frame and include depth), else 0 -- and the
 * caller then throws the ordinary way. The C body runs the throwing step under a
 * throw fence and hands what the fence caught to PH7_VmHoldException, which keeps
 * the first (one reference, consumed).
 */
PH7_PRIVATE VmNativeCall * PH7_VmHoldingCall(ph7_vm *pVm)
{
	VmNativeCall *pNat = pVm->pNativeCall;
	if( pNat == 0 || pNat->pFrame != (void *)pVm->pFrame
	 || pNat->nIncDepth != SySetUsed(&pVm->aIncFrame) ){
		return 0;
	}
	return pNat;
}
PH7_PRIVATE void PH7_VmHoldException(ph7_vm *pVm,VmNativeCall *pNat,ph7_class_instance *pExc)
{
	if( pVm->pHeldExc ){
		PH7_ClassInstanceUnref(pExc);
		return;
	}
	pVm->pHeldExc = pExc;
	pVm->pHeldCall = pNat;
}
/*
 * php's zval_get_string() inside a C body that carries on: the user-visible cast
 * ("Array to string conversion" for an array), and an object that cannot be a
 * string is an Error left PENDING for the running internal call while the value
 * reads as "". Without an internal call to hold it on, the cast throws the
 * ordinary way.
 */
PH7_PRIVATE void PH7_MemObjToStringHeld(ph7_vm *pVm,ph7_value *pVal)
{
	VmNativeCall *pNat = PH7_VmHoldingCall(pVm);
	ph7_class_instance *pExcIn,*pExc;
	sxi32 nBrcIn;
	sxu32 nFenceIn;
	if( pNat == 0 ){
		PH7_MemObjToStringUV(pVal);
		return;
	}
	nBrcIn = pVm->nBoundaryRc;
	nFenceIn = pVm->nThrowFence;
	pExcIn = pVm->pFencedExc;
	pVm->pFencedExc = 0;
	pVm->nThrowFence = SySetUsed(&pVm->aException) + 1;
	PH7_MemObjToStringUV(pVal);
	pVm->nThrowFence = nFenceIn;
	pExc = pVm->pFencedExc;
	pVm->pFencedExc = pExcIn;
	if( pExc ){
		pVm->nBoundaryRc = nBrcIn; /* nothing was caught in place */
		PH7_VmHoldException(pVm,pNat,pExc);
		PH7_MemObjRelease(pVal);
		ph7_value_string(pVal,"",0);
	}
}
PH7_PRIVATE sxi32 PH7_VmThrowInstance(ph7_context *pCtx,ph7_class_instance *pExc)
{
	ph7_vm *pVm = pCtx->pVm;
	VmFrame *pFrame = pVm->pFrame;
	sxi32 rc;
	if( pFrame ){
		pFrame = VmSkipExceptionFrames(pFrame);
		pFrame->iFlags |= VM_FRAME_THROW;
	}
	rc = VmThrowException(&(*pVm),pExc);
	PH7_ClassInstanceUnref(pExc);
	pCtx->nThrowRc = rc == SXERR_ABORT ? PH7_ABORT : PH7_EXCEPTION;
	return pCtx->nThrowRc;
}
/*
 * Raise an exception a fence held back (pVm->pFencedExc) from inside an opcode, once the
 * opcode has done what php lets it finish. Consumes the caller's reference.
 */
PH7_PRIVATE sxi32 PH7_VmThrowHeldInstance(ph7_vm *pVm,ph7_class_instance *pExc)
{
	VmFrame *pFrame = pVm->pFrame;
	sxi32 rc;
	if( pFrame ){
		pFrame = VmSkipExceptionFrames(pFrame);
		pFrame->iFlags |= VM_FRAME_THROW;
	}
	rc = VmThrowException(&(*pVm),pExc);
	PH7_ClassInstanceUnref(pExc);
	return rc;
}
/* Same, with pPrev (may be 0) as the new exception's $previous. */
PH7_PRIVATE sxi32 PH7_VmThrowExceptionPrev(ph7_context *pCtx,ph7_class_instance *pPrev,const char *zClass,const char *zFormat,...)
{
	va_list ap;
	sxi32 rc;
	va_start(ap,zFormat);
	rc = VmThrowInternalAp(pCtx,zClass,0,pPrev,zFormat,ap);
	va_end(ap);
	return rc;
}
/* Same, carrying php's exception $code (JsonException gets json_last_error()). */
PH7_PRIVATE sxi32 PH7_VmThrowExceptionCode(ph7_context *pCtx,const char *zClass,sxi32 iCode,const char *zFormat,...)
{
	va_list ap;
	sxi32 rc;
	va_start(ap,zFormat);
	rc = VmThrowInternalAp(pCtx,zClass,iCode,0,zFormat,ap);
	va_end(ap);
	return rc;
}
/*
 * The status a host function's own throw should have returned. Consulted at the
 * single OP_CALL host boundary right after the C routine returns: it upgrades a
 * normal-looking status to the one PH7_VmThrowException recorded on the context,
 * and is the identity when the routine never threw or already reported it.
 *
 * PH7_SUSPEND passes through with ABORT/EXCEPTION even though it is not a "throw
 * already reported" status: it is a control transfer the fiber machinery must
 * honour (the CALL's state is saved and the operand stack is left mid-flight), and
 * no path produces both — every Fiber throw returns PH7_EXCEPTION.
 */
PH7_PRIVATE sxi32 VmHostFuncThrowRc(ph7_context *pCtx,sxi32 rc)
{
	if( pCtx->nThrowRc == 0
	 || rc == PH7_ABORT || rc == PH7_EXCEPTION || rc == PH7_SUSPEND ){
		return rc;
	}
	return pCtx->nThrowRc;
}
/*
 * Throw an internal error as a PHP-like uncaught exception message with stack trace.
 * This is intentionally separate from PH7_VmThrowError*() to allow gradual migration.
 */
PH7_PRIVATE sxi32 PH7_VmThrowExceptionTrace(ph7_context *pCtx,const char *zClass,const char *zFormat,...)
{
	ph7_vm *pVm;
	SyBlob sMsg;
	const char *zFuncName = 0;
	int nFuncLen = 0;
	va_list ap;
	sxi32 rc;

	if( pCtx == 0 || pCtx->pVm == 0 ){
		return PH7_OK;
	}
	pVm = pCtx->pVm;
	if( zClass == 0 || zClass[0] == 0 ){
		zClass = "Error";
	}

	SyBlobInit(&sMsg,&pVm->sAllocator);

	va_start(ap,zFormat);
	SyBlobFormatAp(&sMsg,zFormat,ap);
	va_end(ap);

	if( pCtx->pFunc ){
		zFuncName = pCtx->pFunc->sName.zString;
		nFuncLen = (int)pCtx->pFunc->sName.nByte;
	}
	if( zFuncName == 0 || nFuncLen <= 0 ){
		VmGetFrameContext(pVm,&zFuncName,&nFuncLen);
	}
	rc = VmReportUncaughtException(pVm,zClass,SyStrlen(zClass),
		(const char *)SyBlobData(&sMsg),SyBlobLength(&sMsg),zFuncName,nFuncLen);
	SyBlobRelease(&sMsg);
	return rc;
}
static sxi32 VmUncaughtRun(ph7_vm *pVm,ph7_class_instance *pThis);
/*
 * The following routine is invoked by the engine when an uncaught
 * exception is triggered.
 */
PH7_PRIVATE sxi32 VmUncaughtException(
	ph7_vm *pVm, /* Target VM */
	ph7_class_instance *pThis /* Exception class instance [i.e: Exception $e] */
	)
{
	VmFrame *pSaveFrame,*pRoot;
	VmNativeCall *pSaveNat;
	SyString *pSaveCallee;
	SySet sSaveInc;
	sxi32 rc;
	if( pVm->nMuteThrow > 0 ){
		/* A MUTED initializer (VmEvalDefaultMuted: a class static property's
		 * default at mount) — php has not reached this code, so nothing may be
		 * observable: no exception handler runs, no report is printed and the
		 * exit status stays put. Unwind the mini-program at once; the mount path
		 * rolls the attempt back and re-runs the initializer at first access. */
		return SXERR_ABORT;
	}
	if( pVm->nExceptDepth > 15 ){
		/* Nesting limit reached */
		return SXRET_OK;
	}
	/* php calls the handler, and renders its report, once the throw has unwound
	 * every activation: both run over {main} alone. Here the frames that threw are
	 * still live (their locals already gone), so set them aside for the duration --
	 * the call frames, the include/require/eval activations and the builtins that
	 * called back into PHP, each of which a backtrace would otherwise show (the
	 * builtin still running, include/eval included, would name the handler's
	 * caller: php's is `[internal function]` alone). */
	pSaveFrame = pRoot = pVm->pFrame;
	while( pRoot && pRoot->pParent ){
		pRoot = pRoot->pParent;
	}
	pSaveNat = pVm->pNativeCall;
	pSaveCallee = pVm->pCalleeName;
	sSaveInc = pVm->aIncFrame;
	SySetInit(&pVm->aIncFrame,&pVm->sAllocator,sizeof(VmIncFrame));
	pVm->pFrame = pRoot;
	pVm->pNativeCall = 0;
	pVm->pCalleeName = 0;
	rc = VmUncaughtRun(&(*pVm),pThis);
	SySetRelease(&pVm->aIncFrame);
	pVm->aIncFrame = sSaveInc;
	pVm->pCalleeName = pSaveCallee;
	pVm->pNativeCall = pSaveNat;
	pVm->pFrame = pSaveFrame;
	return rc;
}
static sxi32 VmUncaughtRun(ph7_vm *pVm,ph7_class_instance *pThis)
{
	ph7_value *apArg[2],sArg;
	int nArg = 1;
	int bHandled = 0;
	sxi32 rc;
	/* Call any exception handler if available */
	PH7_MemObjInit(pVm,&sArg);
	if( pThis ){
		/* Load the exception instance */
		sArg.x.pOther = pThis;
		pThis->iRef++;
		MemObjSetType(&sArg,MEMOBJ_OBJ);
	}else{
		nArg = 0;
	}
	apArg[0] = &sArg;
	/* Call the exception handler if available */
	pVm->nExceptDepth++;
	if( pVm->bEvalOwnsUncaught ){
		/* code php evaluated with its exceptions handled: the report is the
		 * eval's own, the handler stays installed and is not called */
		rc = SXERR_NOTFOUND;
	}else
	{
		/* Hidden for the duration of its own call, exactly like the error handler
		 * above: an exception escaping the handler is not handed back to it, and a
		 * set_exception_handler() from inside replaces an EMPTY entry. */
		ph7_value sRunning;
		VmHandlerSlot sSlot;
		int bPushed;
		PH7_MemObjInit(pVm,&sRunning);
		PH7_MemObjStore(&pVm->sExceptionCB,&sRunning);
		/* ...and, unlike the error handler, PUSHED onto the handler stack while it
		 * runs (php's zend_user_exception_handler), to be popped back if the slot is
		 * still empty when it returns. So a restore_exception_handler() inside pops
		 * the RUNNING handler itself back into place -- one that "removes itself"
		 * stays installed, for an exception a shutdown function throws later -- and
		 * one the handler sets stays, with the running one left on the stack. */
		PH7_MemObjInit(pVm,&sSlot.sCb);
		PH7_MemObjStore(&pVm->sExceptionCB,&sSlot.sCb);
		sSlot.iLevels = PH7_E_ALL_MASK;
		bPushed = SySetPut(&pVm->aExceptionCBSaved,(const void *)&sSlot) == SXRET_OK;
		if( !bPushed ){
			PH7_MemObjRelease(&sSlot.sCb);
		}
		PH7_MemObjRelease(&pVm->sExceptionCB);
		MemObjSetType(&pVm->sExceptionCB,MEMOBJ_NULL);
		bHandled = ph7_value_is_callable(&sRunning);
		pVm->bNoActiveFile = 1;   /* (the script is over: no PHP frame under it) */
		pVm->bEntryNoLoc = 1;
		rc = PH7_VmCallUserFunction(&(*pVm),&sRunning,nArg,apArg,0);
		pVm->bEntryNoLoc = 0;
		pVm->bNoActiveFile = 0;
		if( !ph7_value_is_callable(&pVm->sExceptionCB) ){
			VmHandlerSlot *pTop = bPushed ? (VmHandlerSlot *)SySetPop(&pVm->aExceptionCBSaved) : 0;
			PH7_MemObjRelease(&pVm->sExceptionCB);
			MemObjSetType(&pVm->sExceptionCB,MEMOBJ_NULL);
			if( pTop ){
				PH7_MemObjStore(&pTop->sCb,&pVm->sExceptionCB);
				PH7_MemObjRelease(&pTop->sCb);
			}else if( !bPushed ){
				PH7_MemObjStore(&sRunning,&pVm->sExceptionCB);
			}
		}
		PH7_MemObjRelease(&sRunning);
	}
	pVm->nExceptDepth--;
	if( rc != SXRET_OK && bHandled ){
		/* The handler ran and did not come back: an exit() (whose status stands), a
		 * fatal, or a throw of its own -- which the uncaught path it escaped through
		 * has already reported, with the exception it was handed as no part of it.
		 * php reports the original only when there is no handler to give it to. */
		rc = SXERR_ABORT;
	}else if( rc != SXRET_OK ){
		const char *zFuncName;
		int nFuncLen;
		VmGetFrameContext(pVm,&zFuncName,&nFuncLen);
		/* Both report entry points below stamp iExitStatus = 255 themselves. */
		ph7_class_method *pToString = pThis
			? PH7_ClassExtractMethod(pThis->pClass,"__toString",sizeof("__toString")-1) : 0;
		if( pToString && (pToString->sFunc.iFlags & VM_FUNC_NATIVE) == 0 ){
			/* The class overrides __toString(): php's report IS its answer. */
			VmReportUncaughtToString(pVm,pThis,pToString);
		}else if( pThis ){
			/* Walk the $previous chain: deepest is "Uncaught", each outer one
			 * "Next ..." (PHP). A non-chained exception is a length-1 chain and
			 * renders byte-identically to the historical single-entry report. */
			VmReportUncaughtChain(pVm,pThis,zFuncName,nFuncLen);
		}else{
			/* No instance (internal report path) — default-class single entry. */
			VmReportUncaughtException(pVm,0,0,0,0,zFuncName,nFuncLen);
		}
		/* Tell the upper layer to stop VM execution immediately  */
		rc = SXERR_ABORT;
	}
	PH7_MemObjRelease(&sArg);
	return rc;
}
/*
 * Throw a user exception.
 *
 * Exception dispatch follows this sequence:
 *
 * 1. Walk the exception stack (pVm->aException) from top to find a
 *    try/catch whose catch block matches the exception class.
 *
 * 2. If NO catch matches:
 *    a. Run finally (if present) for the current try block.
 *    b. If outer handlers exist on the stack, re-throw recursively.
 *    c. If we're inside a catch body (VM_FRAME_CATCH on frame stack)
 *       whose outer handlers were temporarily hidden, DEFER the
 *       exception in pVm->pPendingException instead of reporting it
 *       uncaught. It will be re-thrown after finally runs (step 3d).
 *    d. Otherwise, report as truly uncaught.
 *
 * 3. If a catch DOES match:
 *    a. Temporarily HIDE all outer exception handlers by saving the
 *       aException stack and resetting it. This prevents a re-throw
 *       inside the catch body from immediately propagating past our
 *       finally block.
 *    b. Execute the catch body via VmLocalExec in a VM_FRAME_CATCH
 *       frame. If the catch body throws, dispatch recurses but finds
 *       no handlers (they're hidden), so the exception is deferred
 *       in pPendingException (step 2c).
 *    c. Restore outer handlers from the saved copy.
 *    d. Run finally (if present).
 *    e. If pPendingException is set (catch re-threw), re-throw it now
 *       that handlers are restored and finally has run.
 */
/*
 * ROOT C: advance a pending return/break through the chain of enclosing INLINE trys.
 * Pops each enclosing try's handler (this function's inline trys, innermost first) off
 * aException; when one has a finally, sets *pPc to its iFinallyPc and returns 1 (the
 * caller re-queues the action and jumps there — OP_END_FINALLY calls back in after the
 * finally runs). A try without a finally is torn down (handler + transparent frame) and
 * the walk continues. Returns 0 when no more of this function's inline trys remain (the
 * action is terminal: materialize the return / take the break jump). A try WITH a finally
 * keeps its transparent frame — OP_END_FINALLY leaves it; a try WITHOUT one is left here.
 * pStop, when non-NULL, bounds the walk (used by break/continue: stop after crossing it).
 */
PH7_PRIVATE int VmFinallyAdvance(ph7_vm *pVm, VmInstr *aInstr, int *pnCross, sxu32 *pPc)
{
	while( *pnCross != 0 && SySetUsed(&pVm->aException) > 0 ){
		ph7_exception **ap = (ph7_exception **)SySetBasePtr(&pVm->aException);
		ph7_exception *pT = ap[SySetUsed(&pVm->aException) - 1];
		if( !pT->iInlined || pT->pOwnerInstr != (void *)aInstr ){
			break; /* reached an outer exec's / legacy handler */
		}
		(void)SySetPop(&pVm->aException);
		if( *pnCross > 0 ){ (*pnCross)--; }   /* bounded (break/continue); -1 stays unbounded */
		if( pT->iHasFinally ){
			*pPc = pT->iFinallyPc;
			VmExcRelease(&(*pVm),pT); /* popped for good; the redirect uses the pc value */
			return 1;
		}
		/* No finally: tear the try's transparent frame down now. */
		if( pVm->pFrame->iFlags & VM_FRAME_EXCEPTION ){
			VmLeaveFrame(&(*pVm));
		}
		VmExcRelease(&(*pVm),pT);
	}
	return 0;
}
/*
 * ROOT C: classify a throw against an INLINE try (generator body) and set up a
 * pc-redirect for the throw site — never runs bytecode itself. pException has been
 * popped off aException by the caller; pCatch is the matching catch block or 0.
 *
 *  - catch matched: re-push the handler marked iInCatch (so a throw inside the catch
 *    still runs this try's finally), hold a ref to the exception for OP_CATCH to bind,
 *    and redirect to the catch body (iHandlerPc).
 *  - no catch but finally: queue a RETHROW action and redirect to the finally
 *    (iFinallyPc); OP_END_FINALLY re-raises after the finally runs.
 *  - no catch, no finally: leave this try's transparent frame and propagate to the
 *    next handler (inline or legacy) by re-entering VmThrowException.
 * The operand-stack drain to iStackDepth happens at the throw site (PH7_INLINE_RESUME_BREAK).
 */
/*
 * BYTECODE stage 2b: run a legacy (detached) finally mini-program in the scope
 * of the try-OWNING body — a transparent VM_FRAME_EXCEPTION wrapper re-parented
 * onto pOwner, exactly the catch body's mechanism (see the re-parent note in
 * VmThrowException's catch path). Before this, a finally reached by a throw
 * from a NESTED call ran against the throw-site frame: it read the wrong
 * function's variables and a `return` inside it parked on the wrong body
 * (the finally_return_cross_frame twin). Same-frame execution (the common
 * case) is unchanged: no wrapper.
 */
/*
 * php runs a catch body and a finally body in the scope of the function that
 * DECLARED the try. This engine runs them AT THE THROW SITE (the in-place catch),
 * and the throw site can be several calls deeper -- so pVm->aSelf, the
 * late-static-binding stack that `static::`, `new static` and get_called_class()
 * read, still carries the class of every call the throw left open above the try.
 * A handler entered that way answered the THROWING method's class: for
 * `try { (new T)->boom(); } catch (E $e) { new static(); }` php constructs the
 * catching class and this engine constructed T.
 *
 * So park that slice for the duration of the handler and put it back after --
 * the same treatment the exception stack beside it already gets. The depth to
 * park back to is the one the try recorded when it opened (nSelfDepth).
 */
typedef struct VmParkedSelf VmParkedSelf;
struct VmParkedSelf
{
	ph7_class **apSaved; /* Entries above the try's depth, or NULL when there are none */
	sxu32 nSaved;        /* How many */
	sxu32 nBase;         /* Depth the handler runs at */
};
static void VmParkSelfForHandler(ph7_vm *pVm,ph7_exception *pException,VmParkedSelf *pPark)
{
	sxu32 nUsed = SySetUsed(&pVm->aSelf);
	pPark->apSaved = 0;
	pPark->nSaved = 0;
	pPark->nBase = nUsed;
	if( pException == 0 || nUsed <= pException->nSelfDepth ){
		/* The throw never left the try owner's activation (or a coroutine already
		 * parked this slice): the top is the owner's class already. */
		return;
	}
	pPark->nBase = pException->nSelfDepth;
	pPark->nSaved = nUsed - pPark->nBase;
	pPark->apSaved = (ph7_class **)SyMemBackendAlloc(&pVm->sAllocator,
		pPark->nSaved * sizeof(ph7_class *));
	if( pPark->apSaved == 0 ){
		/* No room to remember them: leave the stack as it is rather than lose it. */
		pPark->nSaved = 0;
		pPark->nBase = nUsed;
		return;
	}
	SyMemcpy((const void *)((ph7_class **)SySetBasePtr(&pVm->aSelf) + pPark->nBase),
		(void *)pPark->apSaved,pPark->nSaved * sizeof(ph7_class *));
	SySetTruncate(&pVm->aSelf,pPark->nBase);
}
static void VmUnparkSelfForHandler(ph7_vm *pVm,VmParkedSelf *pPark)
{
	sxu32 k;
	if( pPark->apSaved == 0 ){
		return;
	}
	/* Whatever the handler body pushed and did not pop is its own business and must
	 * not sit under the entries that belong to the still-open calls above. */
	if( SySetUsed(&pVm->aSelf) > pPark->nBase ){
		SySetTruncate(&pVm->aSelf,pPark->nBase);
	}
	for( k = 0 ; k < pPark->nSaved ; ++k ){
		SySetPut(&pVm->aSelf,(const void *)&pPark->apSaved[k]);
	}
	SyMemBackendFree(&pVm->sAllocator,(void *)pPark->apSaved);
	pPark->apSaved = 0;
}
static sxi32 VmExecFinallyInOwner(ph7_vm *pVm,SySet *pByteCode,VmFrame *pOwner)
{
	VmFrame *pWrap = 0;
	VmFrame *pThrowSite;
	sxi32 rc;
	if( pOwner == 0 || pOwner == VmSkipExceptionFrames(pVm->pFrame) ){
		return VmLocalExec(&(*pVm),pByteCode,0,TRUE);
	}
	if( SXRET_OK != VmEnterFrame(&(*pVm),0,0,&pWrap) ){
		/* OOM: degrade to in-place execution rather than losing the finally. */
		return VmLocalExec(&(*pVm),pByteCode,0,TRUE);
	}
	pThrowSite = pWrap->pParent;
	pWrap->pParent = pOwner;
	pWrap->iFlags |= VM_FRAME_EXCEPTION;
	rc = VmLocalExec(&(*pVm),pByteCode,0,TRUE);
	/* Leave the wrapper (pVm->pFrame becomes pOwner via the re-parent), then
	 * restore the real throw site so the unwind continues normally. Guarded:
	 * a finally that suspends/aborts mid-mini-program can leave the frame
	 * chain unbalanced — never pop somebody else's frame. */
	if( pVm->pFrame == pWrap ){
		VmLeaveFrame(&(*pVm));
	}
	pVm->pFrame = pThrowSite;
	return rc;
}
/*
 * VmThrowInline -> VmThrowException private protocol: "no catch/finally in
 * this inline try — keep unwinding outward" (the caller loops back to its
 * Rethrow label). Aliased so the generic retry code's other contract (the
 * sxmem xMemError release-and-retry callback) is not confused with this one.
 */
#define VM_THROW_KEEP_UNWINDING SXERR_RETRY
static sxi32 VmThrowInline(ph7_vm *pVm, ph7_class_instance *pThis,
	ph7_exception *pException, ph7_exception_block *pCatch)
{
	if( pCatch ){
		pException->iInCatch = 1;
		SySetPut(&pVm->aException,(const void *)&pException);
		if( pThis ){ pThis->iRef++; }
		pException->pInflight = pThis;
		pVm->pInlineInstr = pException->pOwnerInstr;
		pVm->pInlineFrame = (void *)pException->pFrame;
		pVm->iInlinePc = pCatch->iHandlerPc;
		pVm->iInlineDrain = pException->iStackDepth;
		return SXRET_OK;
	}
	if( pException->iHasFinally ){
		VmFinallyAction sAct;
		SyZero(&sAct,sizeof(sAct));
		sAct.eKind = PH7_FA_RETHROW;
		if( pThis ){ pThis->iRef++; }
		sAct.pExc = pThis;
		sAct.pOwnerFrame = (void *)pException->pFrame;
		SySetPut(&pVm->aFinallyAction,(const void *)&sAct);
		pVm->pInlineInstr = pException->pOwnerInstr;
		pVm->pInlineFrame = (void *)pException->pFrame;
		pVm->iInlinePc = pException->iFinallyPc;
		pVm->iInlineDrain = pException->iStackDepth;
		VmExcRelease(&(*pVm),pException); /* not re-pushed: activation ends here */
		return SXRET_OK;
	}
	/* No catch, no finally: drop this try's frame and continue unwinding —
	 * flat native stack instead of mutual recursion. */
	if( pVm->pFrame->iFlags & VM_FRAME_EXCEPTION ){
		VmLeaveFrame(&(*pVm));
	}
	VmExcRelease(&(*pVm),pException); /* not re-pushed: activation ends here */
	return VM_THROW_KEEP_UNWINDING;
}
/* The exception-stack depth a throw may unwind to: the fence, when one is up. */
static sxu32 VmThrowFloor(ph7_vm *pVm)
{
	return pVm->nThrowFence > 0 ? pVm->nThrowFence - 1 : 0;
}
/*
 * The walk a frame is stepping right now (pBusyWalk) whose OWN Iterator method
 * threw: its step stays for the instruction that is still mid-call, but php has
 * freed the loop's iterator by the time a catch runs, so the step lets go of it
 * here (PH7_4EACH_STEP_LETGO; the instruction's teardown then skips it). A
 * Generator is excluded: it is the body running, and its finally already ran on
 * the way out. Runs under the caller's throw fence; answers the exception the
 * iterator's destructor threw (one reference), or 0.
 */
static ph7_class_instance * VmLetGoBusyIterator(ph7_vm *pVm,VmFrame *pFrame)
{
	ph7_foreach_step *pStep;
	for( pStep = pFrame->pForeachSteps ; pStep ; pStep = pStep->pNextFrameStep ){
		ph7_class_instance *pIt;
		if( pFrame->pBusyWalk == 0 || pStep->pInfo != pFrame->pBusyWalk ){
			continue;
		}
		pIt = pStep->xIter.pThis;
		if( (pStep->iFlags & PH7_4EACH_STEP_ITERATOR) && !(pStep->iFlags & PH7_4EACH_STEP_LETGO)
		 && pIt && !(pVm->pGeneratorClass && pIt->pClass == pVm->pGeneratorClass) ){
			ph7_class_instance *pNew;
			pStep->iFlags |= PH7_4EACH_STEP_LETGO;
			pStep->xIter.pThis = 0;   /* nothing may read it once it is gone */
			PH7_ClassInstanceUnref(pIt);
			pNew = pVm->pFencedExc;
			pVm->pFencedExc = 0;
			return pNew;
		}
		break;   /* the newest step of the busy loop is the one mid-call */
	}
	return 0;
}
/*
 * php unwinds to the handler's frame BEFORE it runs the handler: every activation
 * the throw leaves -- from the throw site out to the frame owning the try that
 * takes it -- frees its locals on the way (destructors run, a foreach's iterator
 * goes, a suspended generator's finally runs), innermost first. The handler here
 * runs in place at the throw site, so those frames are emptied by hand first, as
 * the uncaught path below does for all of them; their VmLeaveFrame later finds
 * nothing left. Answers the newest exception a destructor threw (chained, one
 * reference), or 0. Frames are only touched when pOwner is on the chain.
 */
static ph7_class_instance * VmUnwindDropTo(ph7_vm *pVm,VmFrame *pOwner)
{
	ph7_class_instance *pNewest = 0;
	VmFrame *pTopFrame = pVm->pFrame;
	sxu32 nTopLine = pVm->nCurLine;
	VmFrame *pUf;
	if( pOwner == 0 ){
		return 0;
	}
	for( pUf = pTopFrame ; pUf && pUf != pOwner ; pUf = pUf->pParent ){
	}
	if( pUf != pOwner ){
		return 0;
	}
	for( pUf = pTopFrame ; pUf && pUf != pOwner ; pUf = pUf->pParent ){
		ph7_class_instance *pT;
		sxu32 nFenceIn;
		ph7_class_instance *pExcIn;
		if( pUf->pParent == 0 || (pUf->iFlags & VM_FRAME_EXCEPTION) ){
			continue;      /* a try's own wrapper frame: no activation */
		}
		/* (torn down as VmLeaveFrame would: from its caller, at the call line) */
		pVm->pFrame = pUf->pParent;
		if( pUf->nCallLine ){
			pVm->nCurLine = pUf->nCallLine;
		}
		nFenceIn = pVm->nThrowFence;
		pExcIn = pVm->pFencedExc;
		pVm->pFencedExc = 0;
		pVm->nThrowFence = SySetUsed(&pVm->aException) + 1;
		VmReleaseFrameSuspendedGenSteps(&(*pVm),pUf);
		pT = VmLetGoBusyIterator(&(*pVm),pUf);
		if( pT ){
			if( pNewest ){
				VmExceptionLinkPrevious(pT,pNewest);
				PH7_ClassInstanceUnref(pNewest);
			}
			pNewest = pT;
		}
		pT = pVm->pFencedExc;
		pVm->nThrowFence = nFenceIn;
		pVm->pFencedExc = pExcIn;
		if( pT ){
			if( pNewest ){
				VmExceptionLinkPrevious(pT,pNewest);
				PH7_ClassInstanceUnref(pNewest);
			}
			pNewest = pT;
		}
		/* the destructors only: the frame is mid-instruction (see the helper) */
		pT = PH7_VmFrameReleaseLocalObjects(&(*pVm),pUf);
		if( pT ){
			if( pNewest ){
				VmExceptionLinkPrevious(pT,pNewest);
				PH7_ClassInstanceUnref(pNewest);
			}
			pNewest = pT;
		}
	}
	pVm->pFrame = pTopFrame;
	pVm->nCurLine = nTopLine;
	return pNewest;
}
/*
 * The foreach walks a throw LEAVES in the try owner's own activation: php frees
 * each loop's iterator as the throw passes out of it, before the try's catch or
 * finally runs -- a generator it was walking runs its finally first. The loops
 * are the ones the try's body holds (pCompiled->aWalks); their live walks are
 * ended oldest (outermost) first, as php's live-range cleanup takes them, each
 * as OP_FOREACH_FREE ends one. A walk the activation is stepping right now
 * (pBusyWalk) is left to its instruction.
 * Answers the newest exception that release threw (one reference), or 0.
 */
static ph7_class_instance * VmEndTryWalks(ph7_vm *pVm,ph7_exception *pExc)
{
	ph7_exception *pDecl = pExc->pCompiled ? pExc->pCompiled : pExc;
	ph7_foreach_info **aInfo = (ph7_foreach_info **)SySetBasePtr(&pDecl->aWalks);
	sxu32 nInfo = SySetUsed(&pDecl->aWalks);
	VmFrame *pFrame = pExc->pFrame;
	ph7_foreach_step *pStep,*pOldest = 0,**ppLink,*pRun = 0;
	ph7_class_instance *pThrown = 0;
	sxu32 nFenceIn;
	ph7_class_instance *pExcIn;
	if( nInfo == 0 || pFrame == 0 ){
		return 0;
	}
	for( pStep = pFrame->pForeachSteps ; pStep ; pStep = pStep->pNextFrameStep ){
		sxu32 i;
		if( pStep->pInfo == pFrame->pBusyWalk ){
			continue;
		}
		for( i = 0 ; i < nInfo ; ++i ){
			if( pStep->pInfo == aInfo[i] ){
				pOldest = pStep;
				break;
			}
		}
	}
	nFenceIn = pVm->nThrowFence;
	pExcIn = pVm->pFencedExc;
	pVm->pFencedExc = 0;
	pVm->nThrowFence = SySetUsed(&pVm->aException) + 1;
	ppLink = pOldest ? &pFrame->pForeachSteps : 0;
	while( ppLink ){
		ph7_foreach_step *pHead = *ppLink;
		int bLast;
		if( pHead == 0 ){
			break;
		}
		if( pHead->pInfo != 0 && pHead->pInfo == pFrame->pBusyWalk ){
			/* mid-instruction: its OP_FOREACH_INIT/STEP ends it when the call returns */
			ppLink = &pHead->pNextFrameStep;
			continue;
		}
		bLast = (pHead == pOldest);
		*ppLink = pHead->pNextFrameStep;
		pHead->pNextFrameStep = pRun;
		pRun = pHead;
		if( bLast ){
			break;
		}
	}
	/* php's cleanup takes the loops in the order they started: the outermost
	 * walk ends first */
	while( pRun ){
		ph7_foreach_step *pHead = pRun;
		pRun = pHead->pNextFrameStep;
		pHead->pNextFrameStep = 0;
		if( pHead->pInfo ){
			VmForeachStepRelease(&(*pVm),pHead->pInfo,pHead);
		}else{
			SyMemBackendPoolFree(&pVm->sAllocator,pHead);
		}
		if( pVm->pFencedExc ){
			ph7_class_instance *pNew = pVm->pFencedExc;
			pVm->pFencedExc = 0;
			if( pThrown ){
				VmExceptionLinkPrevious(pNew,pThrown);
				PH7_ClassInstanceUnref(pThrown);
			}
			pThrown = pNew;
		}
	}
	/* ...and then the walk whose OWN Iterator method threw, when it is one of
	 * this try's loops */
	if( pFrame->pBusyWalk ){
		sxu32 i;
		for( i = 0 ; i < nInfo && aInfo[i] != pFrame->pBusyWalk ; ++i ){}
		if( i < nInfo ){
			ph7_class_instance *pNew = VmLetGoBusyIterator(&(*pVm),pFrame);
			if( pNew ){
				if( pThrown ){
					VmExceptionLinkPrevious(pNew,pThrown);
					PH7_ClassInstanceUnref(pThrown);
				}
				pThrown = pNew;
			}
		}
	}
	pVm->nThrowFence = nFenceIn;
	pVm->pFencedExc = pExcIn;
	return pThrown;
}
/*
 * php unwinds before it runs a handler: every activation between the throw and the
 * try that catches it is gone, and so is whatever the try owner's own unfinished
 * expression had pushed above the try's base -- `take(new D, thrower())` destructs
 * the D before the catch prints a line, and so do `return f(new D, g())` in a
 * callee and `[new D, thrower()]`. Here the handler runs at the throw site, with
 * all of those activations still standing, and their operand stacks were drained
 * only when control got back to them, after the handler.
 *
 * So release them first. The dispatch chain (VmExecLink) names every live
 * invocation; within one, the callers its call records suspended hold nothing in
 * flight (a call pops its own operands before its record is pushed), so all they
 * hold is abandoned temporaries. An invocation's CURRENT activation is running an
 * instruction in C -- an OP_CALL into a builtin, the OP_NEW or magic dispatch that
 * re-entered the VM -- whose operands are raw pointers into its slots (a Closure
 * being called among them), so it is left alone -- except at the throw site itself
 * when that instruction is the `throw` (its operand is already gone), and below
 * the operands of an OP_CALL running a builtin, which says where they start
 * (VmExecState.pHeldFrom): `take(new D, intdiv(1, 0))`.
 *
 * Nothing is released unless the walk reaches the try owner, by its bytecode and
 * operand stack: a chain that ends first (a fiber's starts empty) means the owner
 * is not where the walk can see, and the drains
 * that run when control returns to each activation release everything later, as
 * they always did. Releasing early leaves each slot NULL for those drains.
 */
static int VmAbandonedOwnerIs(ph7_exception *pException,VmExecState *pAct)
{
	return pAct->aInstr == (VmInstr *)pException->pOwnerInstr
		&& pAct->pStack == (ph7_value *)pException->pOwnerStack;
}
static void VmReleaseActivationAbove(VmExecState *pAct,sxi32 iFloor)
{
	ph7_value *pSlot;
	if( pAct->pStack == 0 || pAct->pTos == 0 ){
		return;
	}
	for( pSlot = pAct->pTos ; (sxi32)(pSlot - pAct->pStack) > iFloor ; --pSlot ){
		PH7_MemObjRelease(pSlot);
	}
}
/* An activation running a builtin (pHeldFrom): what is below that call's own
 * operands, down to the floor */
static void VmReleaseBelowHeld(VmExecState *pAct,sxi32 iFloor)
{
	ph7_value *pSlot;
	if( pAct->pHeldFrom == 0 || pAct->pStack == 0 || pAct->pTos == 0
	 || pAct->pHeldFrom < pAct->pStack || pAct->pHeldFrom > pAct->pTos + 1
	 || pAct->aInstr[pAct->pc].iOp != PH7_OP_CALL ){
		return;
	}
	for( pSlot = pAct->pHeldFrom - 1 ; (sxi32)(pSlot - pAct->pStack) > iFloor ; --pSlot ){
		PH7_MemObjRelease(pSlot);
	}
}
static int VmAtThrow(VmExecState *pAct)
{
	return pAct->pc >= 0 && pAct->aInstr[pAct->pc].iOp == PH7_OP_THROW;
}
static void VmReleaseAbandonedOperands(ph7_vm *pVm,ph7_exception *pException)
{
	VmExecLink *pLink;
	int bFound = 0, bPass;
	if( pException == 0 || pException->pOwnerStack == 0 || pException->iInlined ){
		return;
	}
	/* pass 0 finds the owner; pass 1 releases, innermost first, up to it */
	for( bPass = 0 ; bPass < 2 ; ++bPass ){
		int bInnermost = 1;
		for( pLink = pVm->pExecLink ; pLink ; pLink = pLink->pPrev ){
			VmExecState *pCur = pLink->pState;
			VmCallFrame *pRec;
			if( pCur == 0 || pLink->ppCallTop == 0 ){
				break;   /* an invocation not running yet: nothing past it is visible */
			}
			/* its current activation */
			if( VmAbandonedOwnerIs(pException,pCur) ){
				bFound = 1;
				if( bPass == 1 && bInnermost && VmAtThrow(pCur) ){
					VmReleaseActivationAbove(pCur,pException->iStackDepth);
				}else if( bPass == 1 ){
					VmReleaseBelowHeld(pCur,pException->iStackDepth);
				}
				break;
			}
			if( bPass == 1 && bInnermost && VmAtThrow(pCur) ){
				VmReleaseActivationAbove(pCur,-1);
			}else if( bPass == 1 ){
				VmReleaseBelowHeld(pCur,-1);
			}
			bInnermost = 0;
			/* the callers its call records suspended */
			for( pRec = *pLink->ppCallTop ; pRec ; pRec = pRec->pPrev ){
				VmExecState *pAct = &pRec->sCaller;
				if( VmAbandonedOwnerIs(pException,pAct) ){
					bFound = 1;
					if( bPass == 1 ){
						VmReleaseActivationAbove(pAct,pException->iStackDepth);
					}
					break;
				}
				if( bPass == 1 ){
					VmReleaseActivationAbove(pAct,-1);
				}
			}
			if( pRec ){
				break;   /* (the owner) */
			}
		}
		if( !bFound ){
			return;
		}
	}
}
/*
 * The operands of the activations that run on pFrame, for an UNCAUGHT throw: php
 * unwinds frame by frame before it reports one, each frame's temporaries first and
 * then its locals, so the uncaught path (which drops each frame's locals) calls this
 * for each frame just before. The same rules as above decide what an activation
 * may give up; there is no owner to stop at, every activation is abandoned.
 */
static VmFrame * VmActivationFrame(VmFrame *pFrame)
{
	return pFrame ? VmSkipExceptionFrames(pFrame) : 0;
}
static void VmReleaseFrameOperands(ph7_vm *pVm,VmFrame *pFrame)
{
	VmExecLink *pLink;
	int bInnermost = 1;
	for( pLink = pVm->pExecLink ; pLink ; pLink = pLink->pPrev ){
		VmExecState *pCur = pLink->pState;
		VmCallFrame *pRec;
		if( pCur == 0 || pLink->ppCallTop == 0 ){
			break;
		}
		pRec = *pLink->ppCallTop;
		if( VmActivationFrame(pRec ? pRec->sCall.pFrame : pCur->pEntryFrame) == pFrame ){
			if( bInnermost && VmAtThrow(pCur) ){
				VmReleaseActivationAbove(pCur,-1);
			}else{
				VmReleaseBelowHeld(pCur,-1);
			}
		}
		bInnermost = 0;
		for( ; pRec ; pRec = pRec->pPrev ){
			VmFrame *pCallerFrame = pRec->pPrev ? pRec->pPrev->sCall.pFrame : pRec->sCaller.pEntryFrame;
			if( VmActivationFrame(pCallerFrame) == pFrame ){
				VmReleaseActivationAbove(&pRec->sCaller,-1);
			}
		}
	}
}
/*
 * The same, behind the throw fence VmEndTryWalks puts up: a destructor those
 * releases run that throws is held back and answered (one reference), not
 * caught here.
 */
static ph7_class_instance * VmReleaseAbandonedFenced(ph7_vm *pVm,ph7_exception *pException)
{
	sxu32 nFenceIn = pVm->nThrowFence;
	ph7_class_instance *pExcIn = pVm->pFencedExc;
	ph7_class_instance *pThrown;
	pVm->pFencedExc = 0;
	pVm->nThrowFence = SySetUsed(&pVm->aException) + 1;
	VmReleaseAbandonedOperands(&(*pVm),pException);
	pThrown = pVm->pFencedExc;
	pVm->nThrowFence = nFenceIn;
	pVm->pFencedExc = pExcIn;
	return pThrown;
}
static sxi32 VmThrowExceptionStep(
	ph7_vm *pVm,              /* Target VM */
	ph7_class_instance *pThis,/* Exception class instance [i.e: Exception $e] */
	ph7_class_instance **ppNext,/* OUT: a catch body's re-throw, carrying one reference */
	ph7_class_instance **ppGiven /* IN/OUT: pThis when the throw gave it one reference;
	                              * set to 0 once a catch has taken that reference over */
	)
{
	ph7_exception_block *pCatch; /* Catch block to execute */
	ph7_exception **apException;
	ph7_exception *pException;
	ph7_class_instance *pBindThrew = 0; /* pPendingException before a catch binds */
	*ppNext = 0;
Rethrow:
	/* Unwinding to the next outer handler loops back here instead of the old
	 * self tail-call: a throw from N frames deep runs N finallys at constant
	 * native depth (the ASan deep-tier stress overflowed the C stack on the
	 * recursive form; the dispatch-loop trampoline made PHP depth heap-bound,
	 * so the throw path must be too). */
	/* An in-flight throw abandons any pending null-coalesce-assign store:
	 * disarm so the RHS-evaluation throw can't leave the slot live for a
	 * later unrelated NULLC_STORE (stale offsetSet) or leak the instance ref. */
	VmCoalesceDisarm(pVm);
	/* Finally-supersede chaining (PHP): when a finally runs for an in-flight
	 * exception (pInflightException) and a NEW exception thrown by that finally
	 * is leaving it — i.e. the exception stack has unwound to/below the depth it
	 * had when the finally started (nInflightExcBase), so no finally-local catch
	 * will handle it — link the in-flight one as its $previous. A finally
	 * exception caught locally (a try/catch inside the finally) sits ABOVE the
	 * base, so it is not chained, matching PHP. VmExceptionLinkPrevious is a no-op
	 * if pThis already carries a previous, so re-entry across propagation is safe. */
	if( pVm->pInflightException && pThis && pThis != pVm->pInflightException
	 && (pVm->pInflightException->iFlags & VM_INSTANCE_GRACEFUL_EXIT) == 0
	 && SySetUsed(&pVm->aException) <= pVm->nInflightExcBase ){
		VmExceptionLinkPrevious(pThis,pVm->pInflightException);
	}
	/* A throw supersedes a pending catch/finally `return` ONLY when it actually
	 * unwinds past that return's body frame. We do NOT clear anything here: each
	 * body's pending return lives on its own frame and is discarded at that body's
	 * Exception/Abort exit (or its terminal throw-unwind OP_DONE). A throw caught
	 * locally — e.g. an inline try/catch inside a finally — never unwinds the body
	 * that owns the pending return, so it must leave that return intact. */
	/* A fresh throw invalidates any unconsumed in-place-catch resume target (ROOT B):
	 * the previous catch's landing is no longer where control should resume. Cleared
	 * here so nested in-place catches resolve correctly — the OUTERMOST catch to finish
	 * records last (on its SXRET_OK return below) and therefore owns the resume. */
	VmClearResumeTarget(&(*pVm));
	/* Point to the stack of loaded exceptions */
	apException = (ph7_exception **)SySetBasePtr(&pVm->aException);
	pException = 0;
	pCatch = 0;
	if( SySetUsed(&pVm->aException) > VmThrowFloor(pVm) ){
		ph7_exception_block *aCatch;
		ph7_class *pClass;
		SyString *aNames;
		sxu32 nNames;
		int matched;
		sxu32 j,k;
		/* Locate the appropriate block to execute */
		pException = apException[SySetUsed(&pVm->aException) - 1];
		(void)SySetPop(&pVm->aException);
		aCatch = (ph7_exception_block *)SySetBasePtr(&pException->sEntry);
		/* ROOT C: a handler re-pushed for the duration of a catch body (iInCatch) does
		 * NOT re-match its own catches — a throw inside the catch runs the finally then
		 * propagates. Skip the class scan so pCatch stays 0. */
		for( j = 0 ; !pException->iInCatch && (pThis->iFlags & VM_INSTANCE_GRACEFUL_EXIT) == 0
			&& j < SySetUsed(&pException->sEntry) ; ++j ){
			/* Iterate over all class names in this catch block (multi-catch support) */
			aNames = (SyString *)SySetBasePtr(&aCatch[j].aClasses);
			nNames = SySetUsed(&aCatch[j].aClasses);
			matched = 0;
			for( k = 0 ; k < nNames ; ++k ){
				/* Extract the target class or interface (interfaces like Throwable
				 * are catch targets). Never through the autoloader: php's catch
				 * asks ZEND_FETCH_CLASS_NO_AUTOLOAD -- an exception can only be an
				 * instance of a loaded class. Traits are never instance-compatible,
				 * so skip them explicitly. */
				pClass = PH7_VmLookupClass(&(*pVm),aNames[k].zString,aNames[k].nByte);
				if( pClass == 0 || (pClass->iFlags & PH7_CLASS_TRAIT) ){
					/* No such class, or trait — cannot match */
					continue;
				}
				if( PH7_VmInstanceOf(pThis->pClass,pClass) ){
					matched = 1;
					break;
				}
			}
			if( matched ){
				/* Catch block found,break immediately */
				pCatch = &aCatch[j];
				break;
			}
		}
	}
	/* Restore the '@' error-control depth recorded when this try was entered. The throw
	 * unwinds past the ERR_CTRL that would have closed any window opened inside the try,
	 * so without this the suppression leaks and silences every later diagnostic. Done
	 * once here, where the catching try is known, because the handler is entered by two
	 * different routes below (the inline/generator pc-redirect and the legacy path) —
	 * and on a Rethrow the outermost try that actually catches gets the last word. A
	 * try/catch nested INSIDE an `@` correctly restores a non-zero depth. */
	if( pException ){
		/* each '@' the throw leaves gives its level back the way its end would */
		PH7_VmErrSilenceUnwind(pVm,pException->iErrSilence);
		pVm->nErrSuppress = pException->iErrSuppress;
	}
	/* ROOT C: an inline try (generator body) is not executed here — VmThrowException
	 * only classifies the throw and sets a pc-redirect (pInlineInstr/iInlinePc) that the
	 * throw site jumps to, so catch/finally run in the generator's own dispatch loop. */
	if( pException && pException->iInlined ){
		sxi32 rcInline;
		if( pCatch || pException->iHasFinally ){
			/* the walks the throw leaves in the generator's own body go first */
			ph7_class_instance *pDtorExc = VmEndTryWalks(&(*pVm),pException);
			if( pDtorExc ){
				VmExceptionLinkPrevious(pDtorExc,pThis);
				SySetPut(&pVm->aException,(const void *)&pException);
				*ppNext = pDtorExc;
				return SXRET_OK;
			}
		}
		rcInline = VmThrowInline(&(*pVm),pThis,pException,pCatch);
		if( rcInline == VM_THROW_KEEP_UNWINDING ){
			/* No catch/finally in that inline try: keep unwinding outward. */
			goto Rethrow;
		}
		return rcInline;
	}
	/* Execute the cached block if available */
	if( pCatch == 0 ){
		sxi32 rc;
		/* No catch matched. Execute finally, then propagate to outer try/catch. */
		if( pException && pException->iHasFinally ){
			sxu32 nExcBefore = SySetUsed(&pVm->aException);
			ph7_class_instance *pSaveInflight = pVm->pInflightException;
			sxu32 nSaveBase = pVm->nInflightExcBase;
			/* Seeded at the declaration: cl cannot prove the helper below writes
			 * every field through the pointer, and /WX turns C4701 into an error. */
			VmParkedSelf sParkSelf = {0,0,0};
			{
				/* the activations the throw leaves go before the finally runs, and
				 * the walks it leaves in the owner's own */
				ph7_class_instance *pDtorExc = VmUnwindDropTo(&(*pVm),pException->pFrame);
				if( pDtorExc == 0 ){
					pDtorExc = VmEndTryWalks(&(*pVm),pException);
				}
				if( pDtorExc == 0 ){
					pDtorExc = VmReleaseAbandonedFenced(&(*pVm),pException);
				}
				if( pDtorExc ){
					/* a destructor threw on the way: that exception, with this one
					 * as its previous, is the one this try now meets */
					VmExceptionLinkPrevious(pDtorExc,pThis);
					SySetPut(&pVm->aException,(const void *)&pException);
					*ppNext = pDtorExc;
					return SXRET_OK;
				}
			}
			pException->iFinallyDone = 1;
			/* Mark pThis in-flight (base = current exception-stack depth) so a throw
			 * from the finally that leaves it chains pThis as $previous; restore after. */
			pVm->pInflightException = pThis;
			pVm->nInflightExcBase = nExcBefore;
			/* Stage 2b: the finally runs in the try-OWNING body's scope (its own
			 * variables; a `return` parks on the owning body), like the catch. */
			VmParkSelfForHandler(&(*pVm),pException,&sParkSelf);
			rc = VmExecFinallyInOwner(&(*pVm),&pException->sFinally,pException->pFrame);
			VmUnparkSelfForHandler(&(*pVm),&sParkSelf);
			pVm->pInflightException = pSaveInflight;
			pVm->nInflightExcBase = nSaveBase;
			if( rc == SXERR_ABORT ){
				VmExcRelease(&(*pVm),pException);
				return SXERR_ABORT;
			}
			/* A `return` inside the finally swallows the in-flight exception (PHP
			 * semantics). The finally stored it on the body frame it returns from
			 * (the try-OWNING body, via the wrapper above); pThis is discarded; the
			 * owner's OP_POP_EXCEPTION landing pad materializes it. Same frame:
			 * clear VM_FRAME_THROW (this body now returns normally, so its caller
			 * takes the value instead of unwinding) and resume in place.
			 * Cross-frame: record the OWNER's landing pad as the resume target —
			 * the same transport an in-place catch uses — and unwind as an
			 * exception; the owner's activation consumes the resume
			 * (VmCallFinish/VmRecordedResume), lands at its OP_POP_EXCEPTION and
			 * its bHasRet tail materializes the return. */
			{
				VmFrame *pThrowFrame = VmSkipExceptionFrames(pVm->pFrame);
				VmFrame *pOwnerFrame = pException->pFrame ? pException->pFrame : pThrowFrame;
				if( pOwnerFrame->bHasRet ){
					if( pOwnerFrame == pThrowFrame ){
						pThrowFrame->iFlags &= ~VM_FRAME_THROW;
						/* Record the landing pad like the cross-frame case below.
						 * OP_THROW lands on its compiler-given nJump anyway, but a
						 * VM-RAISED throw site (undefined function, non-callable,
						 * arith TypeError…) has no nJump: without a recorded target
						 * its router unwound as an exception and the Unwind discard
						 * dropped the parked return — `function f(){ try {
						 * nosuchfn(); } finally { return 5; } }` returned null
						 * where php returns 5. The pad's OP_POP_EXCEPTION tears the
						 * try frame down and its bHasRet tail materializes the
						 * return, same as the in-place-catch landing. */
						VmSetResumeTarget(&(*pVm),pOwnerFrame,pException->iLandingPc,
							pException->pOwnerInstr,pException->iStackDepth);
						VmExcRelease(&(*pVm),pException);
						return SXRET_OK;
					}
					VmSetResumeTarget(&(*pVm),pOwnerFrame,pException->iLandingPc,
						pException->pOwnerInstr,pException->iStackDepth);
					VmExcRelease(&(*pVm),pException);
					return PH7_EXCEPTION;
				}
			}
			/* The finally threw an exception that superseded pThis — it either
			 * escaped (PH7_EXCEPTION) or was caught in place by an outer handler
			 * (which consumed an entry from the exception stack). Either way the
			 * original pThis is discarded; unwind with the finally's exception (the
			 * OP_THROW caller resumes at the catching frame or propagates). */
			if( rc == PH7_EXCEPTION || SySetUsed(&pVm->aException) < nExcBefore ){
				VmExcRelease(&(*pVm),pException);
				return PH7_EXCEPTION;
			}
		}
		/* Check if there is an outer exception handler on the stack */
		if( SySetUsed(&pVm->aException) > VmThrowFloor(pVm) ){
			/* Re-throw to the outer handler — flat loop (see Rethrow), one
			 * iteration per unwound level instead of one native frame. */
			VmExcRelease(&(*pVm),pException);
			goto Rethrow;
		}
		if( pVm->nMuteThrow > 0 ){
			/* MUTED evaluation (VmEvalDefaultMuted: a class static property's
			 * default at class mount, which php would not have evaluated yet).
			 * Nothing outside the initializer may observe this throw: no
			 * deferral into pPendingException for an enclosing catch to pick up,
			 * no handler, no report. The tries pushed INSIDE the eval had their
			 * chance above; hand the status back so the mini-program unwinds and
			 * the mount path rolls the whole attempt back. */
			VmExcRelease(&(*pVm),pException);
			return SXERR_ABORT;
		}
		if( pVm->nThrowFence > 0 && pThis && (pThis->iFlags & VM_INSTANCE_GRACEFUL_EXIT) == 0 ){
			/* Stopped at the fence: the handlers below it belong to the code that
			 * called the fenced callback, and php leaves this exception pending for
			 * THAT door to wrap rather than letting any of them catch it now. Carry
			 * the instance out (one reference) and unwind the callback's frames. */
			pThis->iRef++;
			if( pVm->pFencedExc ){
				PH7_ClassInstanceUnref(pVm->pFencedExc);
			}
			pVm->pFencedExc = pThis;
			VmExcRelease(&(*pVm),pException);
			return PH7_EXCEPTION;
		}
		/* No outer handler. If the handlers were temporarily hidden
		 * (catch body re-throw with finally pending), defer the
		 * exception instead of reporting it uncaught.
		 */
		if( pVm->pPendingException == 0 && pThis ){
			/* Check if we are inside a catch execution with hidden handlers
			 * by looking for a catch frame on the stack.
			 */
			VmFrame *pF = pVm->pFrame;
			int inCatch = 0;
			while( pF ){
				if( pF->iFlags & VM_FRAME_CATCH ){
					inCatch = 1;
					break;
				}
				pF = pF->pParent;
			}
			if( inCatch ){
				/* Defer — will be re-thrown after finally runs */
				pThis->iRef++;
				pVm->pPendingException = pThis;
				VmExcRelease(&(*pVm),pException);
				return SXRET_OK;
			}
		}
		/* Nothing is left to catch it, so it leaves here rather than looping back to
		 * Rethrow -- where a throw out of a finally takes the exception in flight as
		 * its $previous once it has unwound past the finally's own tries. A miss in
		 * a try INSIDE that finally unwound it there just now: link it the same way
		 * (php's uncaught report is then the in-flight one and "Next" this one). */
		if( pVm->pInflightException && pThis && pThis != pVm->pInflightException
		 && (pVm->pInflightException->iFlags & VM_INSTANCE_GRACEFUL_EXIT) == 0
		 && SySetUsed(&pVm->aException) <= pVm->nInflightExcBase ){
			VmExceptionLinkPrevious(pThis,pVm->pInflightException);
		}
#ifdef PH7_CORO_STACK
		if( pVm->pCoroCtx && pThis && pVm->pCoroCtx->pEscaped == 0 ){
			/* Not uncaught -- OUT OF A FIBER. A fiber running on its own native
			 * stack owns its handler stack outright, so "nothing here matches" is
			 * the end of the FIBER, not of the script: php terminates the fiber and
			 * re-raises the exception at the start()/resume() that ran it, where the
			 * resumer's own handlers are. Carry the instance out on the ctx (one
			 * reference, given back by VmFiberRaiseEscaped) and unwind the body with
			 * the status OP_THROW routes as an exception. */
			pThis->iRef++;
			pVm->pCoroCtx->pEscaped = pThis;
			VmExcRelease(&(*pVm),pException);
			return PH7_EXCEPTION;
		}
#endif
		/* Truly uncaught. php unwinds every activation before it reports one (each
		 * frame's live temporaries -- a foreach's iterator -- and each call's locals
		 * go, their destructors and a suspended generator's finally running first),
		 * and a destructor that throws there chains the uncaught exception as its
		 * previous: the report is then the newest, with "Next". The globals stay for
		 * the shutdown phase. VmLeaveFrame finds those frames already emptied. */
		if( pThis && (pThis->iFlags & VM_INSTANCE_GRACEFUL_EXIT) == 0 ){
			ph7_class_instance *pNewest = 0;
			VmFrame *pUf;
			VmFrame *pTopFrame = pVm->pFrame;
			sxu32 nTopLine = pVm->nCurLine;
			for( pUf = pTopFrame ; pUf ; pUf = pUf->pParent ){
				/* (each frame's teardown runs as VmLeaveFrame's would: from its
				 * caller, at the line it was called from) */
				pVm->pFrame = pUf->pParent ? pUf->pParent : pUf;
				if( pUf->nCallLine ){
					pVm->nCurLine = pUf->nCallLine;
				}
				ph7_class_instance *pT = 0;
				sxu32 nFenceIn = pVm->nThrowFence;
				ph7_class_instance *pExcIn = pVm->pFencedExc;
				pVm->pFencedExc = 0;
				pVm->nThrowFence = SySetUsed(&pVm->aException) + 1;
				VmReleaseFrameSuspendedGenSteps(&(*pVm),pUf);
				if( (pUf->iFlags & VM_FRAME_EXCEPTION) == 0 ){
					/* its unfinished expressions' operands, before its locals */
					VmReleaseFrameOperands(&(*pVm),pUf);
				}
				pT = pVm->pFencedExc;
				pVm->nThrowFence = nFenceIn;
				pVm->pFencedExc = pExcIn;
				if( pT ){
					if( pNewest ){
						VmExceptionLinkPrevious(pT,pNewest);
						PH7_ClassInstanceUnref(pNewest);
					}
					pNewest = pT;
				}
				if( pUf->pParent && (pUf->iFlags & VM_FRAME_EXCEPTION) == 0 ){
					pT = PH7_VmFrameDropLocals(&(*pVm),pUf);
					if( pT ){
						if( pNewest ){
							VmExceptionLinkPrevious(pT,pNewest);
							PH7_ClassInstanceUnref(pNewest);
						}
						pNewest = pT;
					}
				}
			}
			pVm->pFrame = pTopFrame;
			pVm->nCurLine = nTopLine;
			if( pNewest ){
				VmExceptionLinkPrevious(pNewest,pThis);
				rc = VmUncaughtException(&(*pVm),pNewest);
				PH7_ClassInstanceUnref(pNewest);
				if( rc == SXRET_OK && pException ){
					VmFrame *pFrame = VmSkipExceptionFrames(pVm->pFrame);
					if( pException->pFrame == pFrame ){
						pFrame->iFlags &= ~VM_FRAME_THROW;
					}
				}
				VmExcRelease(&(*pVm),pException);
				return rc;
			}
		}
		rc = VmUncaughtException(&(*pVm),pThis);
		if( rc == SXRET_OK && pException ){
			VmFrame *pFrame = pVm->pFrame;
			pFrame = VmSkipExceptionFrames(pFrame);
			if( pException->pFrame == pFrame ){
				pFrame->iFlags &= ~VM_FRAME_THROW;
			}
		}
		VmExcRelease(&(*pVm),pException);
		return rc;
	}else{
		VmFrame *pFrame = pVm->pFrame;
		ph7_exception **apSaved = 0;
		sxu32 nSavedCount;
		/* Seeded at the declaration -- see the other one. */
		VmParkedSelf sParkSelf = {0,0,0};
		sxi32 rc;
		/* Snapshot the resume target BEFORE running the catch/finally mini-programs
		 * (which may push/pop nested exceptions): the body frame that owns this
		 * matching try, and its post-try landing pad. Recorded onto the VM only on
		 * the caught (SXRET_OK) fall-through below, so the throwing site resumes at
		 * THIS catching body rather than the lexically-nearest try (ROOT B). */
		VmFrame *pCatchBody = pException->pFrame;
		sxu32 iCatchPc = pException->iLandingPc;
		void *pCatchInstr = pException->pOwnerInstr;
		{
			/* the activations the throw leaves go before the catch binds, and
			 * the walks it leaves in the owner's own */
			ph7_class_instance *pDtorExc = VmUnwindDropTo(&(*pVm),pCatchBody);
			if( pDtorExc == 0 ){
				pDtorExc = VmEndTryWalks(&(*pVm),pException);
			}
			if( pDtorExc == 0 ){
				/* ...and the operands those activations, and the owner's unfinished
				 * expression, left on their stacks */
				pDtorExc = VmReleaseAbandonedFenced(&(*pVm),pException);
			}
			if( pDtorExc ){
				VmExceptionLinkPrevious(pDtorExc,pThis);
				SySetPut(&pVm->aException,(const void *)&pException);
				*ppNext = pDtorExc;
				return SXRET_OK;
			}
		}
		pFrame = VmSkipExceptionFrames(pFrame);
		if( pException->pFrame == pFrame ){
			pFrame->iFlags &= ~VM_FRAME_THROW;
		}
		/* Temporarily hide outer exception handlers so that if the catch
		 * body re-throws, the exception does not immediately propagate past
		 * our finally block. We save the stack contents and restore after.
		 */
		nSavedCount = SySetUsed(&pVm->aException);
		if( nSavedCount > 0 ){
			apSaved = (ph7_exception **)SyMemBackendAlloc(&pVm->sAllocator,
				nSavedCount * sizeof(ph7_exception *));
			if( apSaved ){
				SyMemcpy(SySetBasePtr(&pVm->aException),apSaved,
					nSavedCount * sizeof(ph7_exception *));
				SySetReset(&pVm->aException);
			}
		}
		/* Create the catch frame (made transparent below) */
		rc = VmEnterFrame(&(*pVm),0,0,&pFrame);
		if( rc == SXRET_OK ){
			ph7_value *pObj;
			/* VmEnterFrame parented this frame to the CURRENT frame — which, for a
			 * throw raised in a nested call, is the deeper throw-site frame, not the
			 * body that declared the try. Re-parent onto the try-owning body
			 * (pCatchBody = pException->pFrame) and remember the throw site to restore
			 * after. This makes the transparent wrapper resolve the catch's variable
			 * scope AND its `return` target against the body that owns the try, so a
			 * `return` parks on that body — matching the recorded resume target. Before
			 * this, an in-place catch for a deep throw parked its return on the callee's
			 * frame, which the unwind then discarded (ROOT B, face c). */
			VmFrame *pThrowSite = pFrame->pParent;
			/* A NULL pCatchBody (owner invalidated at park — its frame died with
			 * a lossy deep suspend) keeps the natural parent: the catch then runs
			 * against the live current scope rather than a freed frame. */
			if( pCatchBody ){
				pFrame->pParent = pCatchBody;
			}
			/* Transparent wrapper: the catch body shares the enclosing variable
			 * scope (PHP semantics). VM_FRAME_EXCEPTION makes VmSkipExceptionFrames
			 * resolve variables — and bind $e — against the real enclosing frame, so
			 * outer locals, $this and a closure held in a variable are all visible
			 * inside the catch (and $e/any var written there persists afterwards).
			 * VM_FRAME_CATCH is kept for the deferred-exception walk. iExceptionJump
			 * stays 0, so the try-frame-only paths (all guarded by iExceptionJump>0)
			 * are unaffected. Must be set BEFORE binding $e below. */
			pFrame->iFlags |= VM_FRAME_CATCH | VM_FRAME_EXCEPTION;
			/* sThis empty => PHP 8.0 non-capturing catch: caught, not bound. */
			pObj = (pCatch->sThis.nByte > 0)
				? VmExtractMemObj(&(*pVm),&pCatch->sThis,FALSE,TRUE) : 0;
			pBindThrew = pVm->pPendingException;   /* (the snapshot; see below) */
			if( pObj ){
				/* The catch variable now resolves in the (shared) enclosing frame,
				 * so it may already hold a value from a prior catch or assignment.
				 * Pin the new instance, then release the slot's prior contents
				 * (runs its __destruct / frees the old value) before rebinding —
				 * iRef++ first keeps a re-thrown same exception alive across the
				 * release. Mirrors PH7_MemObjStore's overwrite-then-release. */
				sxu32 nSavedLine = pVm->nCurLine;
				if( pCatch->nLine ){
					pVm->nCurLine = pCatch->nLine;   /* php binds at the `catch` line */
				}
				int bRefused = 0;
				if( PH7_VM_STORE_FILTERED(pVm,pObj->nIdx) ){
					/* The variable is a reference a typed property holds (`$r =
					 * &$o->i; catch (Exception $r)`): the binding is a write like
					 * any other, and php refuses one the property's type does not
					 * take -- the variable keeps its value and the body never
					 * runs (the refusal is deferred like a throw from the body). */
					ph7_value sExcVal;
					PH7_MemObjInit(pVm,&sExcVal);
					sExcVal.x.pOther = pThis;
					MemObjSetType(&sExcVal,MEMOBJ_OBJ);
					sxu8 bSavedStrict = pVm->bCurStrict;
					pThis->iRef++;
					/* (php binds a catch variable strictly: a Stringable exception
					 * is no string for it) */
					pVm->bCurStrict = 1;
					bRefused = VmEnforcePropertyTypeOnStore(&(*pVm),pObj->nIdx,&sExcVal,
						VM_TYPED_STORE_VIA_REF) != SXRET_OK;
					pVm->bCurStrict = bSavedStrict;
					PH7_MemObjRelease(&sExcVal);
				}
				if( !bRefused ){
					pThis->iRef++;
					PH7_MemObjRelease(pObj);
					pObj->x.pOther = pThis;
					MemObjSetType(pObj,MEMOBJ_OBJ);
					if( *ppGiven == pThis ){
						/* php's throw hands its operand to the exception slot and its
						 * catch moves it into the variable: once bound, the variable
						 * is the only holder. The throw's own reference goes now, so
						 * a body that rebinds or unsets the variable -- or a throw out
						 * of it that an outer catch binds to the same name -- lets the
						 * exception go there and then, its destructor running before
						 * the code after it, not when the throw's site finishes. */
						*ppGiven = 0;
						PH7_ClassInstanceUnref(pThis);
					}
				}
				pVm->nCurLine = nSavedLine;
			}else if( *ppGiven == pThis && pThis->iRef == 1 ){
				/* A catch with no variable releases the exception as its first act
				 * (ZEND_CATCH); the throw gave it its only reference */
				sxu32 nSavedLine = pVm->nCurLine;
				if( pCatch->nLine ){
					pVm->nCurLine = pCatch->nLine;
				}
				*ppGiven = 0;
				PH7_ClassInstanceUnref(pThis);
				pVm->nCurLine = nSavedLine;
			}else if( pThis->iRef == 1 ){
				/* A catch with no variable releases the exception as its first act
				 * (ZEND_CATCH), so an exception nothing else holds is destructed
				 * before the body runs. Its memory goes with the throw's own
				 * reference later; the destructor is not run twice. */
				sxu32 nSavedLine = pVm->nCurLine;
				if( pCatch->nLine ){
					pVm->nCurLine = pCatch->nLine;
				}
				PH7_ClassInstanceCallDestructor(pThis);
				pVm->nCurLine = nSavedLine;
			}
			/* The release above may run a destructor, and one that THROWS leaves the
			 * catch before its body: binding the variable is the catch's first act
			 * in php. That throw is deferred like any the body raises (outer handlers
			 * are hidden here), so the body is skipped and the finally and the
			 * propagation below proceed as if its first statement had thrown. */
			if( pVm->pPendingException != pBindThrew ){
				rc = SXRET_OK;
			}else{
				/* Execute the catch block, at the try owner's late-static-binding depth. */
				VmParkSelfForHandler(&(*pVm),pException,&sParkSelf);
				rc = VmLocalExec(&(*pVm),pCatch->pByteCode,0,TRUE);
				VmUnparkSelfForHandler(&(*pVm),&sParkSelf);
			}
			/* Leave the frame (sets pVm->pFrame = pCatchBody via the re-parent), then
			 * restore the real throw-site frame so the unwind continues normally.
			 * Guarded like VmExecFinallyInOwner's wrapper teardown: a catch body
			 * that suspends/aborts mid-mini-program can leave the frame chain
			 * unbalanced — never pop somebody else's frame. */
			if( pVm->pFrame == pFrame ){
				VmLeaveFrame(&(*pVm));
			}
			pVm->pFrame = pThrowSite;
		}
		/* Restore the outer exception handlers */
		if( apSaved ){
			sxu32 k;
			/* Entries pushed during catch execution (nested try blocks inside
			 * the catch body) are normally already consumed; on an abnormal
			 * mini-program exit (e.g. a suspend escaping the catch) they can
			 * linger — release those activations before discarding the set. */
			VmExcReleaseAll(&(*pVm),&pVm->aException);
			SySetReset(&pVm->aException);
			for(k = 0; k < nSavedCount; k++){
				SySetPut(&pVm->aException,(const void *)&apSaved[k]);
			}
			SyMemBackendFree(&pVm->sAllocator,apSaved);
		}
		/* Execute the finally block after catch */
		if( pException->iHasFinally ){
			sxi32 rcf;
			/* Snapshot, before the finally runs: the body frame this try returns
			 * from, its pending-return write generation (set if the catch above
			 * returned), and the exception-stack depth. After the finally we use
			 * these to decide whether the finally's throw superseded THIS try's
			 * catch-return. */
			/* Stage 2b: anchor on the try-OWNING body (pCatchBody) — for a deep
			 * throw the current frame is the THROW SITE, and both the catch's
			 * return (parked via the re-parented wrapper) and the finally's
			 * supersede decision belong to the owner, not the thrower. */
			VmFrame *pBody = pCatchBody ? pCatchBody : VmSkipExceptionFrames(pVm->pFrame);
			sxu32 nGenBefore = pBody->nRetGen;
			sxu32 nExcBefore = SySetUsed(&pVm->aException);
			/* The exception in flight while this finally runs is the catch body's
			 * re-throw (deferred in pPendingException), if any — NOT the original
			 * pThis, which the catch already handled. A finally throw chains to that
			 * re-throw (PHP: `catch{throw C}finally{throw B}` => B->previous == C;
			 * a normally-handled catch leaves nothing in flight => B->previous null). */
			ph7_class_instance *pSaveInflight = pVm->pInflightException;
			sxu32 nSaveBase = pVm->nInflightExcBase;
			/* ...and while it runs, the deferral is the in-flight exception only:
			 * a throw out of the finally that an outer try takes in place must not
			 * find it pending and re-throw it there (it is that throw's $previous) */
			ph7_class_instance *pSavePending = pVm->pPendingException;
			pException->iFinallyDone = 1;
			pVm->pInflightException = pVm->pPendingException;
			pVm->pPendingException = 0;
			pVm->nInflightExcBase = nExcBefore;
			/* Stage 2b: the finally runs in the owner's scope, like the catch. */
			VmParkSelfForHandler(&(*pVm),pException,&sParkSelf);
			rcf = VmExecFinallyInOwner(&(*pVm),&pException->sFinally,pCatchBody);
			VmUnparkSelfForHandler(&(*pVm),&sParkSelf);
			pVm->pInflightException = pSaveInflight;
			pVm->nInflightExcBase = nSaveBase;
			if( pVm->pPendingException == 0 ){
				pVm->pPendingException = pSavePending;
			}else if( pSavePending ){
				PH7_ClassInstanceUnref(pSavePending);
			}
			if( rcf == SXERR_ABORT ){
				VmExcRelease(&(*pVm),pException);
				return SXERR_ABORT;
			}
			/* Did the finally throw an exception that escaped THIS try? Two shapes:
			 * it propagated out (rcf == PH7_EXCEPTION), or it was caught in place by
			 * a handler that lived BELOW this try (the exception stack shrank). In
			 * either case that exception supersedes this try's catch-return — but
			 * ONLY if the slot still holds it (nRetGen unchanged). If an outer catch
			 * (same body frame) ran during the finally and OVERWROTE the slot with
			 * its own return, nRetGen advanced and that return must survive. */
			if( rcf == PH7_EXCEPTION || SySetUsed(&pVm->aException) < nExcBefore ){
				if( pBody->bHasRet && pBody->nRetGen == nGenBefore ){
					VmClearFramePending(pBody);
				}
				/* Same rule for a `break`/`continue` parked by the catch
				 * (OP_CATCH_JMP): the escaping exception supersedes the loop exit.
				 * Unconditional — a jump has no nRetGen equivalent, nothing can
				 * legitimately have re-armed it during the finally. */
				pBody->nCatchJmpPc = 0;
			}
			if( rcf == PH7_EXCEPTION ){
				/* The finally's exception propagated past this try; drop any deferred
				 * re-throw and signal the OP_THROW site to unwind THIS function so it
				 * reaches the frame that caught the finally's throw. */
				if( pVm->pPendingException ){
					PH7_ClassInstanceUnref(pVm->pPendingException);
					pVm->pPendingException = 0;
				}
				VmExcRelease(&(*pVm),pException);
				return PH7_EXCEPTION;
			}
		}
		if( rc == SXERR_ABORT ){
			VmExcRelease(&(*pVm),pException);
			return SXERR_ABORT;
		}
		/* If the catch body re-threw, the exception was deferred in
		 * pPendingException (because outer handlers were hidden).
		 * Now that finally has run and handlers are restored, re-throw —
		 * unless the catch/finally issued a `return` (parked on this body frame,
		 * the catch frame having been left above), which swallows the in-flight
		 * exception (PHP semantics).
		 */
		if( pVm->pPendingException ){
			/* Stage 2b: the swallow decision reads the OWNER's parked return. */
			VmFrame *pOwner = pCatchBody ? pCatchBody : VmSkipExceptionFrames(pVm->pFrame);
			if( !pOwner->bHasRet ){
				ph7_class_instance *pReThrow = pVm->pPendingException;
				/* Unlike a `return`, a parked `break`/`continue` does NOT swallow the
				 * re-throw: control unwinds past the loop, so drop the loop exit rather
				 * than leave it armed for an unrelated later landing. */
				pOwner->nCatchJmpPc = 0;
				pVm->pPendingException = 0;
				VmExcRelease(&(*pVm),pException);
				/* Continue unwinding with the re-thrown exception -- in the
				 * caller's flat loop, which owns the reference the deferral took */
				*ppNext = pReThrow;
				return SXRET_OK;
			}
			/* Swallowed by the catch/finally's return: drop the deferred exception.
			 * The owner returns normally now, so it is no longer unwinding (the
			 * no-catch path above clears the same mark) */
			PH7_ClassInstanceUnref(pVm->pPendingException);
			pVm->pPendingException = 0;
			pOwner->iFlags &= ~VM_FRAME_THROW;
		}
		/* The catch (and finally) ran in place and control did NOT unwind past this
		 * try (no PH7_EXCEPTION/ABORT return above). Record the resume target so the
		 * throwing site — which may be several frames below — resumes at this catching
		 * body's landing pad. Consumed one-shot by VmRecordedResume at the resume site. */
		VmSetResumeTarget(&(*pVm),pCatchBody,iCatchPc,pCatchInstr,pException->iStackDepth);
		/* (TICKET 1433-60 is retired by stage 2b: this frees the per-entry
		 * ACTIVATION; a `goto` re-entering the try mints a fresh one at
		 * OP_LOAD_EXCEPTION. The compiled object is untouched.) */
		VmExcRelease(&(*pVm),pException);
	}
	return SXRET_OK;
}
/*
 * Throw pThis to the nearest handler. A catch body that throws has its exception
 * DEFERRED (pPendingException, one reference) until that catch's finally has run;
 * the step then hands it back to be thrown on, and this loop -- flat, so a chain of
 * re-throws costs no native depth -- gives that reference back once the next step
 * has bound, deferred or reported the exception with references of its own. It used
 * to be carried into the next pass and never released: every exception thrown out of
 * a catch block lived to the end of the run, with its trace and its previous chain.
 */
static sxi32 VmThrowExceptionLoop(ph7_vm *pVm,ph7_class_instance *pThis,int bGiven);
PH7_PRIVATE sxi32 VmThrowException(
	ph7_vm *pVm,              /* Target VM */
	ph7_class_instance *pThis /* Exception class instance [i.e: Exception $e] */
	)
{
	/* The caller keeps its own reference (and releases it afterwards) */
	return VmThrowExceptionLoop(&(*pVm),pThis,0);
}
/*
 * The same, with the caller GIVING the throw one reference it no longer touches:
 * php's throw consumes its operand. A catch that binds the exception takes that
 * reference over and drops it (see VmThrowExceptionStep), so the catch variable
 * is the exception's only holder while the body runs; otherwise it goes when the
 * throw is done, as the caller's own release would have.
 */
PH7_PRIVATE sxi32 VmThrowExceptionGive(
	ph7_vm *pVm,              /* Target VM */
	ph7_class_instance *pThis /* Exception class instance, one reference given */
	)
{
	return VmThrowExceptionLoop(&(*pVm),pThis,1);
}
static sxi32 VmThrowExceptionLoop(ph7_vm *pVm,ph7_class_instance *pThis,int bGiven)
{
	ph7_class_instance *pGiven = bGiven ? pThis : 0;
	sxi32 rc;
	if( pVm->pHeldStoreExc && pVm->pHeldStoreExc != pThis ){
		/* A store holding its value's exception (pHeldStoreExc) raised one of its
		 * own: php's zend_throw_exception_internal makes the pending one its
		 * $previous, and the new one is what surfaces. */
		ph7_class_instance *pHeld = pVm->pHeldStoreExc;
		pVm->pHeldStoreExc = 0;
		VmExceptionLinkPrevious(pThis,pHeld);
		PH7_ClassInstanceUnref(pHeld);
	}
	for(;;){
		ph7_class_instance *pNext = 0;
		rc = VmThrowExceptionStep(&(*pVm),pThis,&pNext,&pGiven);
		if( pGiven ){
			PH7_ClassInstanceUnref(pGiven);
		}
		if( pNext == 0 ){
			return rc;
		}
		/* the re-throw's one reference is given to the next step the same way */
		pGiven = pThis = pNext;
	}
}
