/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
/*
 * Section:
 *    HTTP/URI related routines.
 * Status:
 *    Stable.
 */
 /*
  * URI Parser: Split an URI into components [i.e: Host,Path,Query,...].
  * URI syntax: [method:/][/[user[:pwd]@]host[:port]/][document]
  * This almost, but not quite, RFC1738 URI syntax.
  * This routine is not a validator,it does not check for validity
  * nor decode URI parts,the only thing this routine does is splitting
  * the input to its fields.
  * Upper layer are responsible of decoding and validating URI parts.
  * On success,this function populate the "SyhttpUri" structure passed
  * as the first argument. Otherwise SXERR_* is returned when a malformed
  * input is encountered.
  */
 PH7_PRIVATE sxi32 PH7_VmHttpSplitURI(SyhttpUri *pOut,const char *zUri,sxu32 nLen)
 {
	 const char *zEnd = &zUri[nLen];
	 sxu8 bHostOnly = FALSE;
	 sxu8 bIPv6 = FALSE	;
	 const char *zCur;
	 SyString *pComp;
	 sxu32 nPos = 0;
	 sxi32 rc;
	 /* Zero the structure first */
	 SyZero(pOut,sizeof(SyhttpUri));
	 /* Remove leading and trailing white spaces  */
	 SyStringInitFromBuf(&pOut->sRaw,zUri,nLen);
	 SyStringFullTrim(&pOut->sRaw);
	 /* Find the first '/' separator */
	 rc = SyByteFind(zUri,(sxu32)(zEnd - zUri),'/',&nPos);
	 if( rc != SXRET_OK ){
		 /* Assume a host name only */
		 zCur = zEnd;
		 bHostOnly = TRUE;
		 goto ProcessHost;
	 }
	 zCur = &zUri[nPos];
	 if( zUri != zCur && zCur[-1] == ':' ){
		 /* Extract a scheme:
		  * Not that we can get an invalid scheme here.
		  * Fortunately the caller can discard any URI by comparing this scheme with its
		  * registered schemes and will report the error as soon as his comparison function
		  * fail.
		  */
	 	pComp = &pOut->sScheme;
		SyStringInitFromBuf(pComp,zUri,(sxu32)(zCur - zUri - 1));
		SyStringLeftTrim(pComp);
	 }
	 if( zCur[1] != '/' ){
		 if( zCur == zUri || zCur[-1] == ':' ){
		  /* No authority */
		  goto PathSplit;
		}
		 /* There is something here , we will assume its an authority
		  * and someone has forgot the two prefix slashes "//",
		  * sooner or later we will detect if we are dealing with a malicious
		  * user or not,but now assume we are dealing with an authority
		  * and let the caller handle all the validation process.
		  */
		 goto ProcessHost;
	 }
	 zUri = &zCur[2];
	 zCur = zEnd;
	 rc = SyByteFind(zUri,(sxu32)(zEnd - zUri),'/',&nPos);
	 if( rc == SXRET_OK ){
		 zCur = &zUri[nPos];
	 }
 ProcessHost:
	 /* Extract user information if present */
	 rc = SyByteFind(zUri,(sxu32)(zCur - zUri),'@',&nPos);
	 if( rc == SXRET_OK ){
		 if( nPos > 0 ){
			 sxu32 nPassOfft; /* Password offset */
			 pComp = &pOut->sUser;
			 SyStringInitFromBuf(pComp,zUri,nPos);
			 /* Extract the password if available */
			 rc = SyByteFind(zUri,(sxu32)(zCur - zUri),':',&nPassOfft);
			 if( rc == SXRET_OK && nPassOfft < nPos){
				 pComp->nByte = nPassOfft;
				 pComp = &pOut->sPass;
				 pComp->zString = &zUri[nPassOfft+sizeof(char)];
				 pComp->nByte = nPos - nPassOfft - 1;
			 }
			 /* Update the cursor */
			 zUri = &zUri[nPos+1];
		 }else{
			 zUri++;
		 }
	 }
	 pComp = &pOut->sHost;
	 while( zUri < zCur && SyisSpace(zUri[0])){
		 zUri++;
	 }
	 SyStringInitFromBuf(pComp,zUri,(sxu32)(zCur - zUri));
	 if( pComp->zString[0] == '[' ){
		 /* An IPv6 Address: Make a simple naive test
		  */
		 zUri++; pComp->zString++; pComp->nByte = 0;
		 while( ((unsigned char)zUri[0] < 0xc0 && SyisHex(zUri[0])) || zUri[0] == ':' ){
			 zUri++; pComp->nByte++;
		 }
		 if( zUri[0] != ']' ){
			 return SXERR_CORRUPT; /* Malformed IPv6 address */
		 }
		 zUri++;
		 bIPv6 = TRUE;
	 }
	 /* Extract a port number if available */
	 rc = SyByteFind(zUri,(sxu32)(zCur - zUri),':',&nPos);
	 if( rc == SXRET_OK ){
		 if( bIPv6 == FALSE ){
			 pComp->nByte = (sxu32)(&zUri[nPos] - zUri);
		 }
		 pComp = &pOut->sPort;
		 SyStringInitFromBuf(pComp,&zUri[nPos+1],(sxu32)(zCur - &zUri[nPos+1]));
	 }
	 if( bHostOnly == TRUE ){
		 return SXRET_OK;
	 }
PathSplit:
	 zUri = zCur;
	 pComp = &pOut->sPath;
	 SyStringInitFromBuf(pComp,zUri,(sxu32)(zEnd-zUri));
	 if( pComp->nByte == 0 ){
		 return SXRET_OK; /* Empty path */
	 }
	 /* The fragment ends the URI: a `?` past its `#` is part of it */
	 if( SXRET_OK == SyByteFind(zUri,(sxu32)(zEnd-zUri),'#',&nPos) ){
		 SyStringInitFromBuf(&pOut->sFragment,&zUri[nPos+1],(sxu32)(zEnd-&zUri[nPos+1]));
		 zEnd = &zUri[nPos];
		 pComp->nByte = nPos;
	 }
	 if( SXRET_OK == SyByteFind(zUri,(sxu32)(zEnd-zUri),'?',&nPos) ){
		 pComp->nByte = nPos; /* Update path length */
		 pComp = &pOut->sQuery;
		 SyStringInitFromBuf(pComp,&zUri[nPos+1],(sxu32)(zEnd-&zUri[nPos+1]));
	 }
	 return SXRET_OK;
 }
 /*
 * Extract a single line from a raw HTTP request.
 * Return SXRET_OK on success,SXERR_EOF when end of input
 * and SXERR_MORE when more input is needed.
 */
static sxi32 VmGetNextLine(SyString *pCursor,SyString *pCurrent)
{
  	const char *zIn;
  	sxu32 nPos;
	/* Jump leading white spaces */
	SyStringLeftTrim(pCursor);
	if( pCursor->nByte < 1 ){
		SyStringInitFromBuf(pCurrent,0,0);
		return SXERR_EOF; /* End of input */
	}
	zIn = SyStringData(pCursor);
	if( SXRET_OK != SyByteListFind(pCursor->zString,pCursor->nByte,"\r\n",&nPos) ){
		/* Line not found,tell the caller to read more input from source */
		SyStringDupPtr(pCurrent,pCursor);
		return SXERR_MORE;
	}
  	pCurrent->zString = zIn;
  	pCurrent->nByte	= nPos;
  	/* advance the cursor so we can call this routine again */
  	pCursor->zString = &zIn[nPos];
  	pCursor->nByte -= nPos;
  	return SXRET_OK;
 }
 /*
  * Split a single MIME header into a name value pair.
  * This function return SXRET_OK,SXERR_CONTINUE on success.
  * Otherwise SXERR_NEXT is returned when a malformed header
  * is encountered.
  * Note: This function handle also mult-line headers.
  */
 static sxi32 VmHttpProcessOneHeader(SyhttpHeader *pHdr,SyhttpHeader *pLast,const char *zLine,sxu32 nLen)
 {
	 SyString *pName;
	 sxu32 nPos;
	 sxi32 rc;
	 if( nLen < 1 ){
		 return SXERR_NEXT;
	 }
	 /* Check for multi-line header */
	if( pLast && (zLine[-1] == ' ' || zLine[-1] == '\t') ){
		SyString *pTmp = &pLast->sValue;
		SyStringFullTrim(pTmp);
		if( pTmp->nByte == 0 ){
			SyStringInitFromBuf(pTmp,zLine,nLen);
		}else{
			/* Update header value length */
			pTmp->nByte = (sxu32)(&zLine[nLen] - pTmp->zString);
		}
		 /* Simply tell the caller to reset its states and get another line */
		 return SXERR_CONTINUE;
	 }
	/* Split the header */
	pName = &pHdr->sName;
	rc = SyByteFind(zLine,nLen,':',&nPos);
	if(rc != SXRET_OK ){
		return SXERR_NEXT; /* Malformed header;Check the next entry */
	}
	SyStringInitFromBuf(pName,zLine,nPos);
	SyStringFullTrim(pName);
	/* Extract a header value */
	SyStringInitFromBuf(&pHdr->sValue,&zLine[nPos + 1],nLen - nPos - 1);
	/* Remove leading and trailing whitespaces */
	SyStringFullTrim(&pHdr->sValue);
	return SXRET_OK;
 }
 /*
  * Extract all MIME headers associated with a HTTP request.
  * After processing the first line of a HTTP request,the following
  * routine is called in order to extract MIME headers.
  * This function return SXRET_OK on success,SXERR_MORE when it needs
  * more inputs.
  * Note: Any malformed header is simply discarded.
  */
 static sxi32 VmHttpExtractHeaders(SyString *pRequest,SySet *pOut)
 {
	 SyhttpHeader *pLast = 0;
	 SyString sCurrent;
	 SyhttpHeader sHdr;
	 sxu8 bEol;
	 sxi32 rc;
	 if( SySetUsed(pOut) > 0 ){
		 pLast = (SyhttpHeader *)SySetAt(pOut,SySetUsed(pOut)-1);
	 }
	 bEol = FALSE;
	 for(;;){
		 SyZero(&sHdr,sizeof(SyhttpHeader));
		 /* Extract a single line from the raw HTTP request */
		 rc = VmGetNextLine(pRequest,&sCurrent);
		 if(rc != SXRET_OK ){
			 if( sCurrent.nByte < 1 ){
				 break;
			 }
			 bEol = TRUE;
		 }
		 /* Process the header */
		 if( SXRET_OK == VmHttpProcessOneHeader(&sHdr,pLast,sCurrent.zString,sCurrent.nByte)){
			 if( SXRET_OK != SySetPut(pOut,(const void *)&sHdr) ){
				 break;
			 }
			 /* Retrieve the last parsed header so we can handle multi-line header
			  * in case we face one of them.
			  */
			 pLast = (SyhttpHeader *)SySetPeek(pOut);
		 }
		 if( bEol ){
			 break;
		 }
	 } /* for(;;) */
	 return SXRET_OK;
 }
 /*
  * Process the first line of a HTTP request.
  * This routine perform the following operations
  *  1) Extract the HTTP method.
  *  2) Split the request URI to it's fields [ie: host,path,query,...].
  *  3) Extract the HTTP protocol version.
  */
 static sxi32 VmHttpProcessFirstLine(
	 SyString *pRequest, /* Raw HTTP request */
	 sxi32 *pMethod,     /* OUT: HTTP method */
	 SyString *pMethodName, /* OUT: the method token, as sent */
	 SyhttpUri *pUri,    /* OUT: Parse of the URI */
	 sxi32 *pProto       /* OUT: HTTP protocol */
	 )
 {
	 static const char *azMethods[] = { "get","post","head","put"};
	 static const sxi32 aMethods[]  = { HTTP_METHOD_GET,HTTP_METHOD_POST,HTTP_METHOD_HEAD,HTTP_METHOD_PUT};
	 const char *zIn,*zEnd,*zPtr;
	 SyString sLine;
	 sxu32 nLen;
	 sxi32 rc;
	 /* Extract the first line and update the pointer. A request with no
	  * header line is that line alone once trimmed: it is the whole input */
	 rc = VmGetNextLine(pRequest,&sLine);
	 if( rc == SXERR_MORE && sLine.nByte > 0 ){
		 pRequest->zString += pRequest->nByte;
		 pRequest->nByte = 0;
	 }else if( rc != SXRET_OK ){
		 return rc;
	 }
	 if ( sLine.nByte < 1 ){
		 /* Empty HTTP request */
		 return SXERR_EMPTY;
	 }
	 /* Delimit the line and ignore trailing and leading white spaces */
	 zIn = sLine.zString;
	 zEnd = &zIn[sLine.nByte];
	 while( zIn < zEnd && (unsigned char)zIn[0] < 0xc0 && SyisSpace(zIn[0]) ){
		 zIn++;
	 }
	 /* Extract the HTTP method */
	 zPtr = zIn;
	 while( zIn < zEnd && !SyisSpace(zIn[0]) ){
		 zIn++;
	 }
	 *pMethod = HTTP_METHOD_OTHR;
	 SyStringInitFromBuf(pMethodName,zPtr,(sxu32)(zIn-zPtr));
	 if( zIn > zPtr ){
		 sxu32 i;
		 nLen = (sxu32)(zIn-zPtr);
		 for( i = 0 ; i < SX_ARRAYSIZE(azMethods) ; ++i ){
			 /* the whole token: "PO" is not a POST */
			 if( SyStrlen(azMethods[i]) == nLen && SyStrnicmp(azMethods[i],zPtr,nLen) == 0 ){
				 *pMethod = aMethods[i];
				 break;
			 }
		 }
	 }
	 /* Jump trailing white spaces */
	 while( zIn < zEnd && (unsigned char)zIn[0] < 0xc0 && SyisSpace(zIn[0]) ){
		 zIn++;
	 }
	  /* Extract the request URI */
	 zPtr = zIn;
	 while( zIn < zEnd && !SyisSpace(zIn[0]) ){
		 zIn++;
	 }
	 if( zIn > zPtr ){
		 nLen = (sxu32)(zIn-zPtr);
		 /* Split raw URI to it's fields */
		 PH7_VmHttpSplitURI(pUri,zPtr,nLen);
	 }
	 /* Jump trailing white spaces */
	 while( zIn < zEnd && (unsigned char)zIn[0] < 0xc0 && SyisSpace(zIn[0]) ){
		 zIn++;
	 }
	 /* Extract the HTTP version */
	 zPtr = zIn;
	 while( zIn < zEnd && !SyisSpace(zIn[0]) ){
		 zIn++;
	 }
	 *pProto = HTTP_PROTO_11; /* HTTP/1.1 */
	 rc = 1;
	 if( zIn > zPtr ){
		 rc = SyStrnicmp(zPtr,"http/1.0",(sxu32)(zIn-zPtr));
	 }
	 if( !rc ){
		 *pProto = HTTP_PROTO_10; /* HTTP/1.0 */
	 }
	 return SXRET_OK;
 }
 /*
  * Tokenize,decode and split a raw query encoded as: "x-www-form-urlencoded"
  * into a name value pair.
  * Note that this encoding is implicit in GET based requests.
  * After the tokenization process,register the decoded queries
  * in the $_GET/$_POST/$_REQUEST superglobals arrays.
  */
 static sxi32 VmHttpSplitEncodedQuery(
	 ph7_vm *pVm,       /* Target VM */
	 SyString *pQuery,  /* Raw query to decode */
	 SyBlob *pWorker,   /* Working buffer */
	 int is_post        /* TRUE if we are dealing with a POST request */
	 )
 {
	 const char *zEnd = &pQuery->zString[pQuery->nByte];
	 const char *zIn = pQuery->zString;
	 ph7_value *pGet,*pRequest;
	 SyString sName,sValue;
	 const char *zPtr;
	 sxu32 nBlobOfft;
	 /* Extract superglobals */
	 if( is_post ){
		 /* $_POST superglobal */
		 pGet = PH7_VmExtractSuper(&(*pVm),"_POST",sizeof("_POST")-1);
	 }else{
		 /* $_GET superglobal */
		 pGet = PH7_VmExtractSuper(&(*pVm),"_GET",sizeof("_GET")-1);
	 }
	 pRequest = PH7_VmExtractSuper(&(*pVm),"_REQUEST",sizeof("_REQUEST")-1);
#ifndef PH7_DISABLE_BUILTIN_FUNC
	 {
		 /* php's own GET/POST parser (php_default_treat_data): `+` and %XX
		  * decoded, brackets make nested arrays, a dot or a space in a base name
		  * becomes `_` -- the same walk parse_str() takes */
		 ph7_context sCtx;
		 ph7_value sOut;
		 SXUNUSED(pWorker);
		 PH7_MemObjInit(pVm,&sOut);
		 VmInitCallContext(&sCtx,pVm,0,&sOut,0);
		 /* ($_REQUEST is merged from the three afterwards: VmHttpBuildRequest) */
		 SXUNUSED(pRequest);
		 if( pGet && (pGet->iFlags & MEMOBJ_HASHMAP) ){
			 PH7_ParseQueryString(&sCtx,pQuery->zString,(int)pQuery->nByte,pGet,FALSE,0,0);
		 }
		 VmReleaseCallContext(&sCtx);
		 PH7_MemObjRelease(&sOut);
		 SXUNUSED(zEnd); SXUNUSED(zIn); SXUNUSED(zPtr); SXUNUSED(nBlobOfft);
		 SXUNUSED(sName); SXUNUSED(sValue);
		 return SXRET_OK;
	 }
#endif
	 /* Split up the raw query */
	 for(;;){
		 /* Jump leading white spaces */
		 while(zIn < zEnd  && SyisSpace(zIn[0]) ){
			 zIn++;
		 }
		 if( zIn >= zEnd ){
			 break;
		 }
		 zPtr = zIn;
		 while( zPtr < zEnd && zPtr[0] != '=' && zPtr[0] != '&' && zPtr[0] != ';' ){
			 zPtr++;
		 }
		 /* Reset the working buffer */
		 SyBlobReset(pWorker);
		 /* Decode the entry */
		 SyUriDecode(zIn,(sxu32)(zPtr-zIn),PH7_VmBlobConsumer,pWorker,TRUE);
		 /* Save the entry */
		 sName.nByte = SyBlobLength(pWorker);
		 sValue.zString = 0;
		 sValue.nByte = 0;
		 if( zPtr < zEnd && zPtr[0] == '=' ){
			 zPtr++;
			 zIn = zPtr;
			 /* Store field value */
			 while( zPtr < zEnd && zPtr[0] != '&' && zPtr[0] != ';' ){
				 zPtr++;
			 }
			 if( zPtr > zIn ){
				 /* Decode the value */
				  nBlobOfft = SyBlobLength(pWorker);
				  SyUriDecode(zIn,(sxu32)(zPtr-zIn),PH7_VmBlobConsumer,pWorker,TRUE);
				  sValue.zString = (const char *)SyBlobDataAt(pWorker,nBlobOfft);
				  sValue.nByte = SyBlobLength(pWorker) - nBlobOfft;

			 }
			 /* Synchronize pointers */
			 zIn = zPtr;
		 }
		 sName.zString = (const char *)SyBlobData(pWorker);
		 /* Install the decoded query in the $_GET/$_REQUEST array */
		 if( pGet && (pGet->iFlags & MEMOBJ_HASHMAP) ){
			 PH7_VmHashmapInsert((ph7_hashmap *)pGet->x.pOther,
				 sName.zString,(int)sName.nByte,
				 sValue.zString,(int)sValue.nByte
				 );
		 }
		 if( pRequest && (pRequest->iFlags & MEMOBJ_HASHMAP) ){
			 PH7_VmHashmapInsert((ph7_hashmap *)pRequest->x.pOther,
				 sName.zString,(int)sName.nByte,
				 sValue.zString,(int)sValue.nByte
					 );
		 }
		 /* Advance the pointer */
		 zIn = &zPtr[1];
	 }
	/* All done*/
	return SXRET_OK;
 }
 /*
  * Extract MIME header value from the given set.
  * Return header value on success. NULL otherwise.
  */
 static SyString * VmHttpExtractHeaderValue(SySet *pSet,const char *zMime,sxu32 nByte)
 {
	 SyhttpHeader *aMime,*pMime;
	 SyString sMime;
	 sxu32 n;
	 SyStringInitFromBuf(&sMime,zMime,nByte);
	 /* Point to the MIME entries */
	 aMime = (SyhttpHeader *)SySetBasePtr(pSet);
	 /* Perform the lookup */
	 for( n = 0 ; n < SySetUsed(pSet) ; ++n ){
		 pMime = &aMime[n];
		 if( SyStringCmp(&sMime,&pMime->sName,SyStrnicmp) == 0 ){
			 /* Header found,return it's associated value */
			 return &pMime->sValue;
		 }
	 }
	 /* No such MIME header */
	 return 0;
 }
 /*
  * Tokenize and decode a raw "Cookie:" MIME header into a name value pair
  * and insert it's fields [i.e name,value] in the $_COOKIE superglobal.
  */
 static sxi32 VmHttpPorcessCookie(ph7_vm *pVm,SyBlob *pWorker,const char *zIn,sxu32 nByte)
 {
	 const char *zPtr,*zDelimiter,*zEnd = &zIn[nByte];
	 SyString sName,sValue;
	 ph7_value *pCookie;
	 sxu32 nOfft;
	 /* Make sure the $_COOKIE superglobal is available */
	 pCookie = PH7_VmExtractSuper(&(*pVm),"_COOKIE",sizeof("_COOKIE")-1);
	 if( pCookie == 0 || (pCookie->iFlags & MEMOBJ_HASHMAP) == 0 ){
		 /* $_COOKIE superglobal not available */
		 return SXERR_NOTFOUND;
	 }
#ifndef PH7_DISABLE_BUILTIN_FUNC
	 {
		 /* php_default_treat_data(PARSE_COOKIE) (PH7_ParseCookieString) */
		 ph7_context sCtx;
		 ph7_value sOut;
		 SXUNUSED(pWorker); SXUNUSED(zPtr); SXUNUSED(zDelimiter); SXUNUSED(zEnd);
		 SXUNUSED(sName); SXUNUSED(sValue); SXUNUSED(nOfft);
		 PH7_MemObjInit(pVm,&sOut);
		 VmInitCallContext(&sCtx,pVm,0,&sOut,0);
		 PH7_ParseCookieString(&sCtx,zIn,(int)nByte,pCookie);
		 VmReleaseCallContext(&sCtx);
		 PH7_MemObjRelease(&sOut);
		 return SXRET_OK;
	 }
#endif
	 for(;;){
		  /* Jump leading white spaces */
		 while( zIn < zEnd && SyisSpace(zIn[0]) ){
			 zIn++;
		 }
		 if( zIn >= zEnd ){
			 break;
		 }
		  /* Reset the working buffer */
		 SyBlobReset(pWorker);
		 zDelimiter = zIn;
		 /* Delimit the name[=value]; pair */
		 while( zDelimiter < zEnd && zDelimiter[0] != ';' ){
			 zDelimiter++;
		 }
		 zPtr = zIn;
		 while( zPtr < zDelimiter && zPtr[0] != '=' ){
			 zPtr++;
		 }
		 /* Decode the cookie. RAW url-decoding, php's: a `+` in a cookie value is a
		  * PLUS, not a space — the browser hands back what setcookie() wrote with
		  * rawurlencode(), and reading it as a query string turns every literal
		  * `+` in a token or a base64 payload into a space. */
		 SyUriDecode(zIn,(sxu32)(zPtr-zIn),PH7_VmBlobConsumer,pWorker,FALSE);
		 sName.nByte = SyBlobLength(pWorker);
		 zPtr++;
		 sValue.zString = 0;
		 sValue.nByte = 0;
		 if( zPtr < zDelimiter ){
			 /* Got a Cookie value */
			 nOfft = SyBlobLength(pWorker);
			 SyUriDecode(zPtr,(sxu32)(zDelimiter-zPtr),PH7_VmBlobConsumer,pWorker,FALSE);
			 SyStringInitFromBuf(&sValue,SyBlobDataAt(pWorker,nOfft),SyBlobLength(pWorker)-nOfft);
		 }
		 /* Synchronize pointers */
		 zIn = &zDelimiter[1];
		 /* Perform the insertion */
		 sName.zString = (const char *)SyBlobData(pWorker);
		 PH7_VmHashmapInsert((ph7_hashmap *)pCookie->x.pOther,
			 sName.zString,(int)sName.nByte,
			 sValue.zString,(int)sValue.nByte
			 );
	 }
	 return SXRET_OK;
 }
 #ifndef PH7_DISABLE_BUILTIN_FUNC
/* Collect decoded Basic credentials (the tiny build has no base64 decoder). */
static sxi32 VmHttpAuthConsumer(const void *pData,sxu32 nLen,void *pUserData)
{
	return SyBlobAppend((SyBlob *)pUserData,pData,nLen);
}
#endif
/* enable_post_data_reading: is a POST body read as the request starts? */
static int VmHttpPostReading(ph7_vm *pVm)
{
	return PH7_VmIniGetBool(&(*pVm),"enable_post_data_reading",1);
}
#ifndef PH7_DISABLE_BUILTIN_FUNC
/* Does php's variables_order (or request_order) name this track? (any case) */
static int VmHttpOrderHas(const SyBlob *pOrder,char c)
{
	const char *z = (const char *)SyBlobData(pOrder);
	sxu32 i;
	for( i = 0 ; i < SyBlobLength(pOrder) ; ++i ){
		if( z[i] == c || z[i] == c + 32 ){
			return 1;
		}
	}
	return 0;
}
/*
 * php_autoglobal_merge: every entry of pSrc into pDest, a key both hold as an
 * ARRAY merged recursively (into a copy of pDest's, so the track it came from is
 * left alone) and any other one overwritten -- an integer key too, so GET's
 * arr[]=0 and POST's arr[]=1 end as ["1"].
 */
static void VmHttpMergeTrack(ph7_context *pCtx,ph7_hashmap *pDest,ph7_hashmap *pSrc,int nDepth)
{
	ph7_hashmap_node *pEntry = PH7_HashmapFirst(pSrc);
	ph7_value sKey;
	sxu32 n;
	PH7_MemObjInit(pCtx->pVm,&sKey);
	for( n = 0 ; n < pSrc->nEntry && pEntry ; ++n, pEntry = pEntry->pPrev ){
		ph7_value *pSrcVal = HashmapExtractNodeValue(pEntry);
		ph7_hashmap_node *pHave = 0;
		ph7_value *pDestVal = 0;
		if( pSrcVal == 0 ){
			continue;
		}
		PH7_HashmapExtractNodeKey(pEntry,&sKey);
		if( PH7_HashmapLookup(pDest,&sKey,&pHave) == SXRET_OK && pHave ){
			pDestVal = HashmapExtractNodeValue(pHave);
		}
		if( (pSrcVal->iFlags & MEMOBJ_HASHMAP) == 0 || pDestVal == 0
		 || (pDestVal->iFlags & MEMOBJ_HASHMAP) == 0 || nDepth > 64 ){
			PH7_HashmapInsert(pDest,&sKey,pSrcVal);
		}else{
			ph7_value *pCopy = ph7_context_new_array(pCtx);
			ph7_hashmap_node *pNow = 0;
			if( pCopy == 0 ){
				break;
			}
			PH7_HashmapDup((ph7_hashmap *)pDestVal->x.pOther,(ph7_hashmap *)pCopy->x.pOther);
			PH7_HashmapInsert(pDest,&sKey,pCopy);
			ph7_context_release_value(pCtx,pCopy);
			if( PH7_HashmapLookup(pDest,&sKey,&pNow) == SXRET_OK && pNow ){
				ph7_value *pMine = HashmapExtractNodeValue(pNow);
				if( pMine && (pMine->iFlags & MEMOBJ_HASHMAP) ){
					VmHttpMergeTrack(pCtx,(ph7_hashmap *)pMine->x.pOther,
						(ph7_hashmap *)pSrcVal->x.pOther,nDepth + 1);
				}
			}
		}
	}
	PH7_MemObjRelease(&sKey);
}
/*
 * php_auto_globals_create_request: $_REQUEST is $_GET, $_POST and $_COOKIE
 * merged in the order request_order names them -- variables_order's when
 * request_order is unset (an EMPTY request_order builds nothing).
 */
static void VmHttpBuildRequest(ph7_vm *pVm)
{
	ph7_value *pRequest = PH7_VmExtractSuper(&(*pVm),"_REQUEST",sizeof("_REQUEST")-1);
	ph7_context sCtx;
	ph7_value sOut,*pNew;
	SyBlob sOrder;
	sxu32 i;
	if( pRequest == 0 ){
		return;
	}
	SyBlobInit(&sOrder,&pVm->sAllocator);
	PH7_VmIniGetStr(pVm,PH7_VmIniIsUnset(pVm,"request_order") ? "variables_order" : "request_order",&sOrder);
	PH7_MemObjInit(pVm,&sOut);
	VmInitCallContext(&sCtx,pVm,0,&sOut,0);
	pNew = ph7_context_new_array(&sCtx);
	if( pNew ){
		const char *z = (const char *)SyBlobData(&sOrder);
		for( i = 0 ; i < SyBlobLength(&sOrder) ; ++i ){
			const char *zTrack = 0;
			ph7_value *pTrack;
			switch( z[i] ){
			case 'g': case 'G': zTrack = "_GET"; break;
			case 'p': case 'P': zTrack = "_POST"; break;
			case 'c': case 'C': zTrack = "_COOKIE"; break;
			default: break;
			}
			if( zTrack == 0 ){
				continue;
			}
			pTrack = PH7_VmExtractSuper(&(*pVm),zTrack,(int)SyStrlen(zTrack));
			if( pTrack && (pTrack->iFlags & MEMOBJ_HASHMAP) ){
				VmHttpMergeTrack(&sCtx,(ph7_hashmap *)pNew->x.pOther,(ph7_hashmap *)pTrack->x.pOther,0);
			}
		}
		PH7_MemObjStore(pNew,pRequest);
	}
	VmReleaseCallContext(&sCtx);
	PH7_MemObjRelease(&sOut);
	SyBlobRelease(&sOrder);
}
#endif
/*
  * Process a full HTTP request and populate the appropriate arrays
  * such as $_SERVER,$_GET,$_POST,$_COOKIE,$_REQUEST,... with the information
  * extracted from the raw HTTP request (each MIME header is $_SERVER's HTTP_*).
  * This function return SXRET_OK on success. Any other return value indicates
  * a malformed HTTP request.
  */
 PH7_PRIVATE sxi32 PH7_VmHttpProcessRequest(ph7_vm *pVm,const char *zRequest,int nByte)
 {
	 SyString *pName,*pValue,sRequest; /* Raw HTTP request */
	 SyhttpHeader *pHeader;            /* MIME header */
	 SyhttpUri sUri;     /* Parse of the raw URI*/
	 SyBlob sWorker;     /* General purpose working buffer */
	 SySet sHeader;      /* MIME headers set */
	 sxi32 iMethod;      /* HTTP method [i.e: GET,POST,HEAD...]*/
	 SyString sMethodName; /* the method token, as sent */
	 sxi32 iVer;         /* HTTP protocol version */
	 sxi32 rc;
	 int bTrackG = 1,bTrackP = 1,bTrackC = 1;
	 SyStringInitFromBuf(&sRequest,zRequest,nByte);
	 SySetInit(&sHeader,&pVm->sAllocator,sizeof(SyhttpHeader));
	 SyBlobInit(&sWorker,&pVm->sAllocator);
#ifndef PH7_DISABLE_BUILTIN_FUNC
	 {
		 /* php_hash_environment: a track variables_order does not name stays an
		  * empty array */
		 SyBlob sOrder;
		 SyBlobInit(&sOrder,&pVm->sAllocator);
		 PH7_VmIniGetStr(pVm,"variables_order",&sOrder);
		 bTrackG = VmHttpOrderHas(&sOrder,'G');
		 bTrackP = VmHttpOrderHas(&sOrder,'P');
		 bTrackC = VmHttpOrderHas(&sOrder,'C');
		 SyBlobRelease(&sOrder);
	 }
#endif
	 /* Ignore leading and trailing white spaces*/
	 SyStringFullTrim(&sRequest);
	 /* Process the first line */
	 rc = VmHttpProcessFirstLine(&sRequest,&iMethod,&sMethodName,&sUri,&iVer);
	 if( rc != SXRET_OK ){
		 return rc;
	 }
	 /* Process MIME headers */
	 VmHttpExtractHeaders(&sRequest,&sHeader);
	 /* The body, as php://input reads it: what follows the headers, cut to the
	  * Content-Length, whatever the method -- except a multipart one, which php
	  * consumes itself while it builds $_POST and $_FILES */
	 SyBlobReset(&pVm->sHttpBody);
	 SyBlobReset(&pVm->sHttpCType);
	 {
		 SyString *pLen = VmHttpExtractHeaderValue(&sHeader,"Content-Length",sizeof("Content-Length") - 1);
		 SyString *pType = VmHttpExtractHeaderValue(&sHeader,"Content-Type",sizeof("Content-Type") - 1);
		 sxi32 iLen = 0;
		 if( pLen ){
			 SyStrToInt32(pLen->zString,pLen->nByte,(void *)&iLen,0);
		 }
		 /* what request_parse_body() asks of the request (SG(request_info)) */
		 pVm->bHttpCType = pType != 0;
		 if( pType ){
			 SyBlobAppend(&pVm->sHttpCType,pType->zString,pType->nByte);
		 }
		 pVm->nHttpCLen = iLen;
		 pVm->bHttpPost = iMethod == HTTP_METHOD_POST;
		 /* php's SAPI reads a POST that names its type at request startup --
		  * unless enable_post_data_reading is off, when the body waits for the
		  * first php://input or request_parse_body() */
		 pVm->bHttpBodyTaken = pVm->bHttpPost && pType != 0 && VmHttpPostReading(&(*pVm));
		 /* (a multipart body is the upload parser's at startup -- but with the
		  * startup read off, it is php://input's like any other) */
		 if( iLen > 0 && (!(pType && pType->nByte >= sizeof("multipart/form-data") - 1
			 && SyStrnicmp(pType->zString,"multipart/form-data",sizeof("multipart/form-data") - 1) == 0)
			 || !VmHttpPostReading(&(*pVm))) ){
			 /* from the RAW request: the parse above trims it, and a body's own
			  * leading and trailing blanks are part of it */
			 int k;
			 for( k = 0 ; k + 1 < nByte ; ++k ){
				 if( zRequest[k] == '\n' && (zRequest[k+1] == '\n'
					 || (zRequest[k+1] == '\r' && k + 2 < nByte && zRequest[k+2] == '\n')) ){
					 int iBody = k + (zRequest[k+1] == '\n' ? 2 : 3);
					 int nAvail = nByte - iBody;
					 SyBlobAppend(&pVm->sHttpBody,&zRequest[iBody],(sxu32)(iLen < nAvail ? iLen : nAvail));
					 break;
				 }
			 }
		 }
	 }
	 /*
	  * Setup $_SERVER environments
	  */
	 /* 'SERVER_PROTOCOL': Name and revision of the information protocol via which the page was requested */
	 ph7_vm_config(pVm,
		 PH7_VM_CONFIG_SERVER_ATTR,
		 "SERVER_PROTOCOL",
		 iVer == HTTP_PROTO_10 ? "HTTP/1.0" : "HTTP/1.1",
		 sizeof("HTTP/1.1")-1
		 );
	 /* 'REQUEST_METHOD':  Which request method was used to access the page,
	  * as the request named it (DELETE, OPTIONS, PROPFIND...) */
	 ph7_vm_config(pVm,
		 PH7_VM_CONFIG_SERVER_ATTR,
		 "REQUEST_METHOD",
		 sMethodName.zString,
		 (int)sMethodName.nByte
		 );
	 /* php fills $_GET from the query string whatever the method (a POST to
	  * `/form?step=2` has both), and QUERY_STRING with it */
	 if( SyStringLength(&sUri.sQuery) > 0 ){
		 pValue = &sUri.sQuery;
		 /* 'QUERY_STRING': The query string, if any, via which the page was accessed */
		 ph7_vm_config(pVm,
			 PH7_VM_CONFIG_SERVER_ATTR,
			 "QUERY_STRING",
			 pValue->zString,
			 pValue->nByte
			 );
		 /* Decoded the raw query (php fills $_GET only when variables_order
		  * names G) */
		 if( bTrackG ){
			 VmHttpSplitEncodedQuery(&(*pVm),pValue,&sWorker,FALSE);
		 }
	 }
	 /* REQUEST_URI: The URI which was given in order to access this page; for instance, '/index.html' */
	 pValue = &sUri.sRaw;
	 ph7_vm_config(pVm,
		 PH7_VM_CONFIG_SERVER_ATTR,
		 "REQUEST_URI",
		 pValue->zString,
		 pValue->nByte
		 );
	 /* PATH_INFO is the SERVER's to set: only it knows where the script ends. */
	 /* Every request header, in the order the client sent them, as HTTP_<NAME>
	  * (upper case, '-' made '_'), and Content-Type / Content-Length once more
	  * under their bare names, just before -- php's built-in server registers
	  * them so (sapi_cli_server_register_entry_cb). This used to be a fixed list
	  * of eight. */
	 /* php keeps one entry per header name, any case: a repeat is appended to
	  * the first with ", " (a repeated Set-Cookie replaces it), and the entry
	  * keeps the first one's place (php_cli_server_client_save_header). */
	 {
	 SyhttpHeader *aHdr = (SyhttpHeader *)SySetBasePtr(&sHeader);
	 sxu32 nHdr = SySetUsed(&sHeader),iHdr;
	 SyBlob sJoin;
	 SyBlobInit(&sJoin,&pVm->sAllocator);
	 for( iHdr = 0 ; iHdr < nHdr ; ++iHdr ){
		 char zKey[256];
		 sxu32 nName,i,j;
		 SyString sVal;
		 int bSeen = 0;
		 pHeader = &aHdr[iHdr];
		 nName = pHeader->sName.nByte;
		 if( nName < 1 || nName > sizeof(zKey) - sizeof("HTTP_") ){
			 continue;
		 }
		 for( j = 0 ; j < iHdr ; ++j ){
			 if( aHdr[j].sName.nByte == nName && SyStrnicmp(aHdr[j].sName.zString,pHeader->sName.zString,nName) == 0 ){
				 bSeen = 1;
				 break;
			 }
		 }
		 if( bSeen ){
			 continue;
		 }
		 SyBlobReset(&sJoin);
		 SyBlobAppend(&sJoin,pHeader->sValue.zString,pHeader->sValue.nByte);
		 for( j = iHdr + 1 ; j < nHdr ; ++j ){
			 if( aHdr[j].sName.nByte == nName && SyStrnicmp(aHdr[j].sName.zString,pHeader->sName.zString,nName) == 0 ){
				 if( nName == sizeof("Set-Cookie")-1 && SyStrnicmp(pHeader->sName.zString,"Set-Cookie",nName) == 0 ){
					 SyBlobReset(&sJoin);
				 }else{
					 SyBlobAppend(&sJoin,", ",2);
				 }
				 SyBlobAppend(&sJoin,aHdr[j].sValue.zString,aHdr[j].sValue.nByte);
			 }
		 }
		 if( SyBlobLength(&sJoin) > 0 ){
			 sVal.zString = (const char *)SyBlobData(&sJoin);
			 sVal.nByte = SyBlobLength(&sJoin);
		 }else{
			 sVal.zString = "";
			 sVal.nByte = 0;
		 }
		 SyMemcpy("HTTP_",zKey,sizeof("HTTP_")-1);
		 for( i = 0 ; i < nName ; ++i ){
			 char c = pHeader->sName.zString[i];
			 zKey[sizeof("HTTP_")-1 + i] = (char)(c == '-' ? '_' : ((c >= 'a' && c <= 'z') ? c - 32 : c));
		 }
		 zKey[sizeof("HTTP_")-1 + nName] = 0;
		 if( (nName == sizeof("CONTENT_TYPE")-1
		   && SyMemcmp(&zKey[sizeof("HTTP_")-1],"CONTENT_TYPE",nName) == 0)
		  || (nName == sizeof("CONTENT_LENGTH")-1
		   && SyMemcmp(&zKey[sizeof("HTTP_")-1],"CONTENT_LENGTH",nName) == 0) ){
			 ph7_vm_config(pVm,PH7_VM_CONFIG_SERVER_ATTR,&zKey[sizeof("HTTP_")-1],
				 sVal.zString,(int)sVal.nByte);
		 }
		 ph7_vm_config(pVm,PH7_VM_CONFIG_SERVER_ATTR,zKey,
			 sVal.zString,(int)sVal.nByte);
	 }
	 SyBlobRelease(&sJoin);
	 }
	 pHeader = 0;
	 /* php_handle_auth_data(): `Basic` credentials become PHP_AUTH_USER and
	  * PHP_AUTH_PW (base64-decoded, split at the first ':'), `Digest` ones
	  * PHP_AUTH_DIGEST (what follows the scheme), and any other scheme
	  * nothing -- the header itself is HTTP_AUTHORIZATION above. */
	 pValue = VmHttpExtractHeaderValue(&sHeader,"Authorization",sizeof("Authorization")-1);
#ifndef PH7_DISABLE_BUILTIN_FUNC
	 if( pValue && pValue->nByte > sizeof("Basic ")-1
	  && SyStrnicmp(pValue->zString,"Basic ",sizeof("Basic ")-1) == 0 ){
		 SyBlob sCred;
		 SyBlobInit(&sCred,&pVm->sAllocator);
		 if( SyBase64Decode(&pValue->zString[sizeof("Basic ")-1],pValue->nByte - (sizeof("Basic ")-1),
			 VmHttpAuthConsumer,&sCred) == SXRET_OK ){
			 const char *zCred = (const char *)SyBlobData(&sCred);
			 sxu32 nCred = SyBlobLength(&sCred),i;
			 for( i = 0 ; i < nCred && zCred[i] != ':' ; ++i ){}
			 if( i < nCred ){
				 ph7_vm_config(pVm,PH7_VM_CONFIG_SERVER_ATTR,"PHP_AUTH_USER",zCred,(int)i);
				 ph7_vm_config(pVm,PH7_VM_CONFIG_SERVER_ATTR,"PHP_AUTH_PW",&zCred[i+1],(int)(nCred - i - 1));
			 }
		 }
		 SyBlobRelease(&sCred);
	 }else
#endif
	 if( pValue && pValue->nByte > sizeof("Digest ")-1
	  && SyStrnicmp(pValue->zString,"Digest ",sizeof("Digest ")-1) == 0 ){
		 ph7_vm_config(pVm,PH7_VM_CONFIG_SERVER_ATTR,"PHP_AUTH_DIGEST",
			 &pValue->zString[sizeof("Digest ")-1],(int)(pValue->nByte - (sizeof("Digest ")-1)));
	 }
	 /* $_COOKIE from the one Cookie entry php keeps: several Cookie headers
	  * are joined with ", " first (sapi_cli_server_read_cookies), so a cookie
	  * that follows the join is part of the value before it */
	 if( bTrackC ){
		 SyBlob sCookie;
		 int bAny = 0;
		 SyBlobInit(&sCookie,&pVm->sAllocator);
		 SySetResetCursor(&sHeader);
		 pHeader = 0; /* stupid cc warning */
		 while( SXRET_OK == SySetGetNextEntry(&sHeader,(void **)&pHeader) ){
			 pName  = &pHeader->sName;
			 pValue = &pHeader->sValue;
			 if( pName->nByte == sizeof("Cookie")-1 && SyStrnicmp(pName->zString,"Cookie",sizeof("Cookie")-1) == 0 ){
				 if( bAny ){
					 SyBlobAppend(&sCookie,", ",2);
				 }
				 SyBlobAppend(&sCookie,pValue->zString,pValue->nByte);
				 bAny = 1;
			 }
		 }
		 if( SyBlobLength(&sCookie) > 0 ){
			 VmHttpPorcessCookie(&(*pVm),&sWorker,(const char *)SyBlobData(&sCookie),SyBlobLength(&sCookie));
		 }
		 SyBlobRelease(&sCookie);
	 }
	 if( bTrackP && iMethod == HTTP_METHOD_POST && VmHttpPostReading(&(*pVm)) ){
		 /* php's POST handler for its type: sapi_read_post_data names it by the
		  * Content-Type lowercased and cut at `;`, `,` or a space, so
		  * "application/x-www-form-urlencoded; charset=UTF-8" is one too */
		 sxu32 nCut = 0;
		 pValue = VmHttpExtractHeaderValue(&sHeader,"Content-Type",sizeof("Content-Type") - 1);
		 while( pValue && nCut < pValue->nByte && pValue->zString[nCut] != ';'
			 && pValue->zString[nCut] != ',' && pValue->zString[nCut] != ' ' ){
			 nCut++;
		 }
		 if( pValue && nCut == sizeof("application/x-www-form-urlencoded") - 1
			 && SyStrnicmp(pValue->zString,"application/x-www-form-urlencoded",nCut) == 0 ){
#ifndef PH7_DISABLE_BUILTIN_FUNC
			 /* the body as sent -- no trimming -- read the way php_std_post_handler
			  * reads it: `&` alone separates (arg_separator.input is the query
			  * string's) */
			 ph7_value *pPost = PH7_VmExtractSuper(&(*pVm),"_POST",sizeof("_POST")-1);
			 if( pPost && (pPost->iFlags & MEMOBJ_HASHMAP) && SyBlobLength(&pVm->sHttpBody) > 0 ){
				 ph7_context sCtx;
				 ph7_value sOut;
				 PH7_MemObjInit(pVm,&sOut);
				 VmInitCallContext(&sCtx,pVm,0,&sOut,0);
				 PH7_ParsePostBody(&sCtx,(const char *)SyBlobData(&pVm->sHttpBody),(int)SyBlobLength(&pVm->sHttpBody),
					 pPost,PH7_VmIniGetInt(pVm,"max_input_vars",1000));
				 VmReleaseCallContext(&sCtx);
				 PH7_MemObjRelease(&sOut);
			 }
#else
			 SyString sBody;
			 SyStringInitFromBuf(&sBody,SyBlobData(&pVm->sHttpBody),SyBlobLength(&pVm->sHttpBody));
			 VmHttpSplitEncodedQuery(&(*pVm),&sBody,&sWorker,TRUE);
#endif
		 }
	 }
#ifndef PH7_DISABLE_BUILTIN_FUNC
	 VmHttpBuildRequest(&(*pVm));
#endif
	 /* All done,clean-up the mess left behind */
	 SySetRelease(&sHeader);
	 SyBlobRelease(&sWorker);
	 return SXRET_OK;
 }
