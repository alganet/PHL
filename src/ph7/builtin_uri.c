/*
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
/*
 * php 8.5's ext/uri: Uri\Rfc3986\Uri and Uri\WhatWg\Url, Uri\UriComparisonMode, the
 * exception hierarchy (Uri\UriException, Uri\UriError, Uri\InvalidUriException,
 * Uri\WhatWg\InvalidUrlException) and Uri\WhatWg\UrlValidationError[Type].
 *
 * Uri\WhatWg\Url is url_whatwg.c's URL Standard parser -- php's is lexbor's, whose
 * license keeps it out, so that one is written from the standard and calibrated
 * against php's answers -- with the same kind of glue around it.
 *
 * The URI itself is uriparser's (uri_rfc3986.c, the library php bundles), and this
 * file is the glue php's uri_parser_rfc3986.c and php_uri.c are: every component a
 * getter answers, every refusal a wither raises and every string the object turns
 * into is read off uriparser's structure the way php's glue reads it -- a raw
 * getter off the URI as parsed, a normalized one off a copy uriparser normalized,
 * made on first use and dropped by nothing (a wither works on a clone).
 *
 * An instance keeps its two URIs in a C record behind a hidden slot; the class's
 * release hook frees it and its clone hook copies it. The record allocates through
 * the VM, so nothing outlives the VM even when an instance is never released.
 */
#include "ph7int.h"
#ifndef PH7_DISABLE_BUILTIN_FUNC
#include "uri_rfc3986.h"
#include "url_whatwg.h"

#define URI_RFC3986_CLASS  "Uri\\Rfc3986\\Uri"
#define URI_INVALID_CLASS  "Uri\\InvalidUriException"
#define URI_ERROR_CLASS    "Uri\\UriError"
#define URI_REC_SLOT       "__res"

typedef struct PhlUriRec PhlUriRec;
struct PhlUriRec
{
	ph7_vm *pVm;
	UriMemoryManager sMm;     /* uriparser's allocator, routed to the VM's */
	UriUriA sUri;             /* the URI as parsed (or as the last wither left it) */
	UriUriA sNorm;            /* ...and uriparser's normalization of it, on demand */
	int bNorm;
	ph7_class_instance *pOwner;
};
/* ---- uriparser's memory manager over the VM allocator ---- */
static void * UriMmMalloc(UriMemoryManager *pMm,size_t nSize)
{
	ph7_vm *pVm = (ph7_vm *)pMm->userData;
	if( nSize > 0x7fffffff ){
		return 0;
	}
	return SyMemBackendAlloc(&pVm->sAllocator,(sxu32)(nSize ? nSize : 1));
}
static void * UriMmCalloc(UriMemoryManager *pMm,size_t nMemb,size_t nSize)
{
	void *p;
	if( nSize && nMemb > 0x7fffffff / nSize ){
		return 0;
	}
	p = UriMmMalloc(pMm,nMemb * nSize);
	if( p ){
		SyZero(p,(sxu32)(nMemb * nSize));
	}
	return p;
}
static void * UriMmRealloc(UriMemoryManager *pMm,void *pOld,size_t nSize)
{
	ph7_vm *pVm = (ph7_vm *)pMm->userData;
	if( nSize > 0x7fffffff ){
		return 0;
	}
	if( pOld == 0 ){
		return UriMmMalloc(pMm,nSize);
	}
	return SyMemBackendRealloc(&pVm->sAllocator,pOld,(sxu32)(nSize ? nSize : 1));
}
static void * UriMmReallocArray(UriMemoryManager *pMm,void *pOld,size_t nMemb,size_t nSize)
{
	if( nSize && nMemb > 0x7fffffff / nSize ){
		return 0;
	}
	return UriMmRealloc(pMm,pOld,nMemb * nSize);
}
static void UriMmFree(UriMemoryManager *pMm,void *p)
{
	ph7_vm *pVm = (ph7_vm *)pMm->userData;
	if( p ){
		SyMemBackendFree(&pVm->sAllocator,p);
	}
}
static PhlUriRec * UriRecNew(ph7_vm *pVm)
{
	PhlUriRec *pRec = (PhlUriRec *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(PhlUriRec));
	if( pRec == 0 ){
		return 0;
	}
	SyZero(pRec,sizeof(PhlUriRec));
	pRec->pVm = pVm;
	pRec->sMm.malloc = UriMmMalloc;
	pRec->sMm.calloc = UriMmCalloc;
	pRec->sMm.realloc = UriMmRealloc;
	pRec->sMm.reallocarray = UriMmReallocArray;
	pRec->sMm.free = UriMmFree;
	pRec->sMm.userData = pVm;
	return pRec;
}
static void UriRecFree(PhlUriRec *pRec)
{
	if( pRec == 0 ){
		return;
	}
	uriFreeUriMembersMmA(&pRec->sUri,&pRec->sMm);
	if( pRec->bNorm ){
		uriFreeUriMembersMmA(&pRec->sNorm,&pRec->sMm);
	}
	SyMemBackendFree(&pRec->pVm->sAllocator,pRec);
}
/* php's get_normalized_uri(): a copy, normalized once and kept */
static UriUriA * UriRecNormalized(PhlUriRec *pRec)
{
	if( !pRec->bNorm ){
		SyZero(&pRec->sNorm,sizeof(UriUriA));
		uriCopyUriMmA(&pRec->sNorm,&pRec->sUri,&pRec->sMm);
		uriNormalizeSyntaxExMmA(&pRec->sNorm,(unsigned int)-1,&pRec->sMm);
		pRec->bNorm = 1;
	}
	return &pRec->sNorm;
}
/* ---- the record behind an instance ---- */
static ph7_value * UriRecSlot(ph7_class_instance *pThis)
{
	SyString sAttr;
	if( pThis == 0 ){
		return 0;
	}
	SyStringInitFromBuf(&sAttr,URI_REC_SLOT,sizeof(URI_REC_SLOT)-1);
	return PH7_ClassInstanceFetchAttr(pThis,&sAttr);
}
static PhlUriRec * UriRecOf(ph7_class_instance *pThis)
{
	ph7_value *pSlot = UriRecSlot(pThis);
	PhlUriRec *pRec;
	if( pSlot == 0 || (pSlot->iFlags & MEMOBJ_RES) == 0 ){
		return 0;
	}
	pRec = (PhlUriRec *)pSlot->x.pOther;
	/* a slot copied by `clone` before the hook ran still names the source's record */
	return pRec && pRec->pOwner == pThis ? pRec : 0;
}
static int UriRecAttach(ph7_class_instance *pThis,PhlUriRec *pRec)
{
	ph7_value *pSlot = UriRecSlot(pThis);
	if( pSlot == 0 ){
		return -1;
	}
	PH7_MemObjRelease(pSlot);
	pSlot->x.pOther = pRec;
	MemObjSetType(pSlot,MEMOBJ_RES);
	pRec->pOwner = pThis;
	return 0;
}
static void UriInstanceRelease(ph7_vm *pVm,ph7_class_instance *pThis)
{
	PhlUriRec *pRec = UriRecOf(pThis);
	ph7_value *pSlot;
	SXUNUSED(pVm);
	if( pRec == 0 ){
		return;
	}
	pSlot = UriRecSlot(pThis);
	pSlot->x.pOther = 0;
	MemObjSetType(pSlot,MEMOBJ_NULL);
	UriRecFree(pRec);
}
/* php's clone handler: the copy gets its own URI, and no normalization (the
 * expected next step is a wither, which would invalidate it) */
static void UriInstanceClone(ph7_vm *pVm,ph7_class_instance *pClone,ph7_class_instance *pSrc)
{
	PhlUriRec *pFrom = UriRecOf(pSrc);
	PhlUriRec *pRec;
	ph7_value *pSlot = UriRecSlot(pClone);
	if( pSlot ){
		/* the slot-by-slot copy handed it the source's pointer: not its own */
		pSlot->x.pOther = 0;
		MemObjSetType(pSlot,MEMOBJ_NULL);
	}
	if( pFrom == 0 ){
		return;
	}
	pRec = UriRecNew(pVm);
	if( pRec == 0 ){
		return;
	}
	if( uriCopyUriMmA(&pRec->sUri,&pFrom->sUri,&pRec->sMm) != URI_SUCCESS || UriRecAttach(pClone,pRec) != 0 ){
		UriRecFree(pRec);
	}
}
/* ---- parsing (php_uri_parser_rfc3986_parse_ex) ---- */
static int UriTextHas(const UriTextRangeA *pRange)
{
	return pRange->first != 0 && pRange->afterLast != 0;
}
static int UriTextLen(const UriTextRangeA *pRange)
{
	return (int)(pRange->afterLast - pRange->first);
}
/* A port's digits as php reads them: -1 past ZEND_LONG_MAX (or 20 digits) */
static sxi64 UriPortValue(const char *z,int n)
{
	sxu64 uVal = 0;
	int i;
	if( n > 20 ){
		return -1;
	}
	for( i = 0 ; i < n ; ++i ){
		sxu64 uNext = uVal * 10 + (sxu64)(z[i] - '0');
		if( uVal > (sxu64)0x7fffffffffffffffULL / 10 || uNext > (sxu64)0x7fffffffffffffffULL ){
			return -1;
		}
		uVal = uNext;
	}
	return (sxi64)uVal;
}
/*
 * Parse zUri (against pBase when given) into a new record. On failure answers 0,
 * having thrown php's refusal unless bSilent; *pRc carries the throw's status.
 */
static PhlUriRec * UriParseEx(ph7_context *pCtx,const char *zUri,int nUri,PhlUriRec *pBase,int bSilent,sxi32 *pRc)
{
	ph7_vm *pVm = pCtx->pVm;
	PhlUriRec *pRec = UriRecNew(pVm);
	UriUriA sUri;
	int rc;
	*pRc = PH7_OK;
	if( pRec == 0 ){
		*pRc = PH7_ContextMemoryError(pCtx);
		return 0;
	}
	SyZero(&sUri,sizeof(UriUriA));
	rc = uriParseSingleUriExMmA(&sUri,zUri,zUri + nUri,0,&pRec->sMm);
	if( rc != URI_SUCCESS ){
		if( !bSilent ){
			*pRc = rc == URI_ERROR_SYNTAX
				? PH7_VmThrowException(pCtx,URI_INVALID_CLASS,"The specified URI is malformed")
				: PH7_VmThrowException(pCtx,URI_ERROR_CLASS,"Failed to parse the specified URI");
		}
		goto Fail;
	}
	if( pBase ){
		UriUriA sTmp;
		SyZero(&sTmp,sizeof(UriUriA));
		rc = uriAddBaseUriExMmA(&sTmp,&sUri,&pBase->sUri,URI_RESOLVE_STRICTLY,&pRec->sMm);
		if( rc != URI_SUCCESS ){
			if( !bSilent ){
				*pRc = rc == URI_ERROR_ADDBASE_REL_BASE
					? PH7_VmThrowException(pCtx,URI_INVALID_CLASS,"The specified base URI must be absolute")
					: PH7_VmThrowException(pCtx,URI_ERROR_CLASS,"Failed to resolve the specified URI against the base URI");
			}
			uriFreeUriMembersMmA(&sTmp,&pRec->sMm);
			goto Fail;
		}
		uriFreeUriMembersMmA(&sUri,&pRec->sMm);
		sUri = sTmp;
	}
	/* independent of zUri from here on */
	uriMakeOwnerMmA(&sUri,&pRec->sMm);
	if( UriTextHas(&sUri.portText) && UriTextLen(&sUri.portText) > 0
	 && UriPortValue(sUri.portText.first,UriTextLen(&sUri.portText)) < 0 ){
		if( !bSilent ){
			*pRc = PH7_VmThrowException(pCtx,URI_INVALID_CLASS,"The port is out of range");
		}
		goto Fail;
	}
	pRec->sUri = sUri;
	return pRec;
Fail:
	uriFreeUriMembersMmA(&sUri,&pRec->sMm);
	SyMemBackendFree(&pVm->sAllocator,pRec);
	return 0;
}
/* ---- reading a component (php's *_read handlers) ---- */
#define URI_PART_SCHEME   0
#define URI_PART_USERINFO 1
#define URI_PART_USERNAME 2
#define URI_PART_PASSWORD 3
#define URI_PART_HOST     4
#define URI_PART_PORT     5
#define URI_PART_PATH     6
#define URI_PART_QUERY    7
#define URI_PART_FRAGMENT 8
static void UriTextValue(ph7_value *pOut,const UriTextRangeA *pRange)
{
	if( UriTextHas(pRange) ){
		ph7_value_string(pOut,pRange->first,UriTextLen(pRange));
	}else{
		ph7_value_null(pOut);
	}
}
static void UriReadPart(const UriUriA *pUri,int iPart,ph7_value *pOut)
{
	switch( iPart ){
	case URI_PART_SCHEME:
		UriTextValue(pOut,&pUri->scheme);
		break;
	case URI_PART_USERINFO:
		UriTextValue(pOut,&pUri->userInfo);
		break;
	case URI_PART_USERNAME:
	case URI_PART_PASSWORD:
		if( !UriTextHas(&pUri->userInfo) ){
			ph7_value_null(pOut);
		}else{
			const char *zInfo = pUri->userInfo.first;
			int nInfo = UriTextLen(&pUri->userInfo);
			const char *zColon = 0;
			int i;
			for( i = 0 ; i < nInfo ; ++i ){
				if( zInfo[i] == ':' ){
					zColon = &zInfo[i];
					break;
				}
			}
			ph7_value_string(pOut,"",0);
			if( iPart == URI_PART_USERNAME ){
				if( zColon == 0 && nInfo > 0 ){
					ph7_value_string(pOut,zInfo,nInfo);
				}else if( zColon && zColon > zInfo ){
					ph7_value_string(pOut,zInfo,(int)(zColon - zInfo));
				}
			}else if( zColon && pUri->userInfo.afterLast - zColon - 1 > 0 ){
				ph7_value_string(pOut,zColon + 1,(int)(pUri->userInfo.afterLast - zColon - 1));
			}
		}
		break;
	case URI_PART_HOST:
		if( !UriTextHas(&pUri->hostText) ){
			ph7_value_null(pOut);
		}else if( pUri->hostData.ip6 != 0 || pUri->hostData.ipFuture.first != 0 ){
			/* an IP literal's text is inside the brackets: php puts them back */
			ph7_value_string(pOut,"[",1);
			ph7_value_string(pOut,pUri->hostText.first,UriTextLen(&pUri->hostText));
			ph7_value_string(pOut,"]",1);
		}else{
			ph7_value_string(pOut,pUri->hostText.first,UriTextLen(&pUri->hostText));
		}
		break;
	case URI_PART_PORT:
		if( UriTextHas(&pUri->portText) && UriTextLen(&pUri->portText) > 0 ){
			ph7_value_int64(pOut,UriPortValue(pUri->portText.first,UriTextLen(&pUri->portText)));
		}else{
			ph7_value_null(pOut);
		}
		break;
	case URI_PART_PATH: {
		const UriPathSegmentA *pSeg;
		ph7_value_string(pOut,"",0);
		if( pUri->pathHead ){
			if( pUri->absolutePath || uriHasHostA(pUri) ){
				ph7_value_string(pOut,"/",1);
			}
			for( pSeg = pUri->pathHead ; pSeg ; pSeg = pSeg->next ){
				ph7_value_string(pOut,pSeg->text.first,UriTextLen(&pSeg->text));
				if( pSeg->next ){
					ph7_value_string(pOut,"/",1);
				}
			}
		}else if( pUri->absolutePath ){
			ph7_value_string(pOut,"/",1);
		}
		break;
	}
	case URI_PART_QUERY:
		UriTextValue(pOut,&pUri->query);
		break;
	default:
		UriTextValue(pOut,&pUri->fragment);
		break;
	}
}
/* php's to_string(): uriparser's recomposition, the fragment cut at the LAST '#' */
static int UriRecompose(PhlUriRec *pRec,int bNormalized,int bExcludeFragment,SyBlob *pOut)
{
	const UriUriA *pUri = bNormalized ? UriRecNormalized(pRec) : &pRec->sUri;
	int nNeed = 0;
	char *zBuf;
	int nLen;
	if( uriToStringCharsRequiredA(pUri,&nNeed) != URI_SUCCESS ){
		return -1;
	}
	nNeed++;
	zBuf = (char *)SyMemBackendAlloc(&pRec->pVm->sAllocator,(sxu32)nNeed);
	if( zBuf == 0 ){
		return -1;
	}
	if( uriToStringA(zBuf,pUri,nNeed,0) != URI_SUCCESS ){
		SyMemBackendFree(&pRec->pVm->sAllocator,zBuf);
		return -1;
	}
	nLen = (int)SyStrlen(zBuf);
	if( bExcludeFragment ){
		int i;
		for( i = nLen - 1 ; i >= 0 ; --i ){
			if( zBuf[i] == '#' ){
				nLen = i;
				break;
			}
		}
	}
	SyBlobAppend(pOut,zBuf,(sxu32)nLen);
	SyMemBackendFree(&pRec->pVm->sAllocator,zBuf);
	return 0;
}
/* ---- the methods ---- */
/*
 * The record of $this. An instance the constructor never initialized has none
 * (php's own objects cannot get there: Reflection refuses to make one), and every
 * method then answers as for nothing at all.
 */
static PhlUriRec * UriThisRec(ph7_context *pCtx)
{
	return UriRecOf(PH7_ContextThis(pCtx));
}
/* A new instance of $this's class over pRec (taking it) */
static int UriResultNew(ph7_context *pCtx,PhlUriRec *pRec)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class *pClass = PH7_VmExtractClass(&(*pVm),URI_RFC3986_CLASS,sizeof(URI_RFC3986_CLASS)-1,FALSE,0);
	ph7_class_instance *pObj = pClass ? PH7_NewClassInstance(&(*pVm),pClass) : 0;
	if( pObj == 0 || UriRecAttach(pObj,pRec) != 0 ){
		UriRecFree(pRec);
		if( pObj ){
			PH7_ClassInstanceUnref(pObj);
		}
		return PH7_ContextMemoryError(pCtx);
	}
	PH7_NativeResultObject(pCtx,pObj);
	return PH7_OK;
}
/* Uri::parse(string $uri, ?Uri $baseUrl = null): ?static */
static int vm_builtin_Uri_parse(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	PhlUriRec *pBase = 0, *pRec;
	const char *zUri;
	int nUri = 0;
	sxi32 rc;
	if( nArg < 1 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	zUri = ph7_value_to_string(apArg[0],&nUri);
	if( nArg > 1 && ph7_value_is_object(apArg[1]) ){
		pBase = UriRecOf((ph7_class_instance *)apArg[1]->x.pOther);
	}
	pRec = UriParseEx(pCtx,zUri,nUri,pBase,1,&rc);
	if( pRec == 0 ){
		if( rc != PH7_OK ){
			return rc;
		}
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	return UriResultNew(pCtx,pRec);
}
/* Uri::__construct(string $uri, ?Uri $baseUrl = null) */
static int vm_builtin_Uri_construct(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	PhlUriRec *pBase = 0, *pRec;
	const char *zUri;
	int nUri = 0;
	sxi32 rc;
	if( pThis == 0 || nArg < 1 ){
		return PH7_OK;
	}
	if( UriRecOf(pThis) ){
		return PH7_VmThrowException(pCtx,"Error","Cannot modify readonly object of class %z",
			&pThis->pClass->sDisp);
	}
	zUri = ph7_value_to_string(apArg[0],&nUri);
	if( nArg > 1 && ph7_value_is_object(apArg[1]) ){
		pBase = UriRecOf((ph7_class_instance *)apArg[1]->x.pOther);
	}
	pRec = UriParseEx(pCtx,zUri,nUri,pBase,0,&rc);
	if( pRec == 0 ){
		return rc;
	}
	if( UriRecAttach(pThis,pRec) != 0 ){
		UriRecFree(pRec);
		return PH7_ContextMemoryError(pCtx);
	}
	return PH7_OK;
}
/* Uri::resolve(string $uri): static -- a new URI over $this as its base */
static int vm_builtin_Uri_resolve(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	PhlUriRec *pBase = UriThisRec(pCtx), *pRec;
	const char *zUri;
	int nUri = 0;
	sxi32 rc;
	if( pBase == 0 || nArg < 1 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	zUri = ph7_value_to_string(apArg[0],&nUri);
	pRec = UriParseEx(pCtx,zUri,nUri,pBase,0,&rc);
	if( pRec == 0 ){
		return rc;
	}
	return UriResultNew(pCtx,pRec);
}
/* One getter body: the part, raw or normalized (the port is always raw) */
static int UriGetter(ph7_context *pCtx,int iPart,int bRaw)
{
	PhlUriRec *pRec = UriThisRec(pCtx);
	ph7_value sOut;
	if( pRec == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	PH7_MemObjInit(pCtx->pVm,&sOut);
	UriReadPart(bRaw ? &pRec->sUri : UriRecNormalized(pRec),iPart,&sOut);
	ph7_result_value(pCtx,&sOut);
	PH7_MemObjRelease(&sOut);
	return PH7_OK;
}
#define URI_GETTERS(NAME,PART) \
static int vm_builtin_Uri_get##NAME(ph7_context *pCtx,int nArg,ph7_value **apArg) \
{ SXUNUSED(nArg); SXUNUSED(apArg); return UriGetter(pCtx,PART,0); } \
static int vm_builtin_Uri_getRaw##NAME(ph7_context *pCtx,int nArg,ph7_value **apArg) \
{ SXUNUSED(nArg); SXUNUSED(apArg); return UriGetter(pCtx,PART,1); }
URI_GETTERS(Scheme,URI_PART_SCHEME)
URI_GETTERS(UserInfo,URI_PART_USERINFO)
URI_GETTERS(Username,URI_PART_USERNAME)
URI_GETTERS(Password,URI_PART_PASSWORD)
URI_GETTERS(Host,URI_PART_HOST)
URI_GETTERS(Path,URI_PART_PATH)
URI_GETTERS(Query,URI_PART_QUERY)
URI_GETTERS(Fragment,URI_PART_FRAGMENT)
static int vm_builtin_Uri_getPort(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	return UriGetter(pCtx,URI_PART_PORT,1);
}
/*
 * One wither body (php's property write helper): a clone of $this takes the new
 * component through uriparser's setter, and php's sentence for what it refuses.
 */
static int UriWither(ph7_context *pCtx,int iPart,ph7_value *pArg)
{
	ph7_vm *pVm = pCtx->pVm;
	PhlUriRec *pFrom = UriThisRec(pCtx), *pRec;
	const char *z = 0, *zEnd = 0;
	char zPort[24];
	const char *zWhat;
	int nVal = 0, rc;
	if( pFrom == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	pRec = UriRecNew(pVm);
	if( pRec == 0 || uriCopyUriMmA(&pRec->sUri,&pFrom->sUri,&pRec->sMm) != URI_SUCCESS ){
		if( pRec ){
			SyMemBackendFree(&pVm->sAllocator,pRec);
		}
		return PH7_ContextMemoryError(pCtx);
	}
	if( pArg && !ph7_value_is_null(pArg) ){
		if( iPart == URI_PART_PORT ){
			nVal = (int)SyBufferFormat(zPort,sizeof(zPort),"%qd",ph7_value_to_int64(pArg));
			z = zPort;
		}else{
			z = ph7_value_to_string(pArg,&nVal);
		}
		zEnd = z + nVal;
	}
	switch( iPart ){
	case URI_PART_SCHEME:
		rc = uriSetSchemeMmA(&pRec->sUri,z,zEnd,&pRec->sMm);
		zWhat = "scheme";
		break;
	case URI_PART_USERINFO:
		rc = uriSetUserInfoMmA(&pRec->sUri,z,zEnd,&pRec->sMm);
		zWhat = "userinfo";
		break;
	case URI_PART_HOST:
		rc = uriSetHostAutoMmA(&pRec->sUri,z,zEnd,&pRec->sMm);
		zWhat = "host";
		break;
	case URI_PART_PORT:
		rc = uriSetPortTextMmA(&pRec->sUri,z,zEnd,&pRec->sMm);
		zWhat = "port";
		break;
	case URI_PART_PATH:
		/* php hands an empty path over as none at all */
		rc = nVal == 0 ? uriSetPathMmA(&pRec->sUri,0,0,&pRec->sMm)
		               : uriSetPathMmA(&pRec->sUri,z,zEnd,&pRec->sMm);
		zWhat = "path";
		break;
	case URI_PART_QUERY:
		rc = uriSetQueryMmA(&pRec->sUri,z,zEnd,&pRec->sMm);
		zWhat = "query";
		break;
	default:
		rc = uriSetFragmentMmA(&pRec->sUri,z,zEnd,&pRec->sMm);
		zWhat = "fragment";
		break;
	}
	if( rc != URI_SUCCESS ){
		UriRecFree(pRec);
		switch( rc ){
		case URI_ERROR_SYNTAX:
			return PH7_VmThrowException(pCtx,URI_INVALID_CLASS,"The specified %s is malformed",zWhat);
		case URI_ERROR_SETUSERINFO_HOST_NOT_SET:
			return PH7_VmThrowException(pCtx,URI_INVALID_CLASS,"Cannot set a userinfo without having a host");
		case URI_ERROR_SETPORT_HOST_NOT_SET:
			return PH7_VmThrowException(pCtx,URI_INVALID_CLASS,"Cannot set a port without having a host");
		case URI_ERROR_SETHOST_PORT_SET:
			return PH7_VmThrowException(pCtx,URI_INVALID_CLASS,"Cannot remove the host from a URI that has a port");
		case URI_ERROR_SETHOST_USERINFO_SET:
			return PH7_VmThrowException(pCtx,URI_INVALID_CLASS,"Cannot remove the host from a URI that has a userinfo");
		default:
			return PH7_VmThrowException(pCtx,URI_ERROR_CLASS,"Failed to update the %s",zWhat);
		}
	}
	return UriResultNew(pCtx,pRec);
}
#define URI_WITHER(NAME,PART) \
static int vm_builtin_Uri_with##NAME(ph7_context *pCtx,int nArg,ph7_value **apArg) \
{ return UriWither(pCtx,PART,nArg > 0 ? apArg[0] : 0); }
URI_WITHER(Scheme,URI_PART_SCHEME)
URI_WITHER(UserInfo,URI_PART_USERINFO)
URI_WITHER(Host,URI_PART_HOST)
URI_WITHER(Port,URI_PART_PORT)
URI_WITHER(Path,URI_PART_PATH)
URI_WITHER(Query,URI_PART_QUERY)
URI_WITHER(Fragment,URI_PART_FRAGMENT)
/* toString()/toRawString() */
static int UriToStringResult(ph7_context *pCtx,int bNormalized)
{
	PhlUriRec *pRec = UriThisRec(pCtx);
	SyBlob sOut;
	if( pRec == 0 ){
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	if( UriRecompose(pRec,bNormalized,0,&sOut) != 0 ){
		SyBlobRelease(&sOut);
		return PH7_VmThrowException(pCtx,URI_ERROR_CLASS,"Cannot recompose %s to a string",URI_RFC3986_CLASS);
	}
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
	return PH7_OK;
}
static int vm_builtin_Uri_toString(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	return UriToStringResult(pCtx,1);
}
static int vm_builtin_Uri_toRawString(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	return UriToStringResult(pCtx,0);
}
/*
 * equals(Uri $uri, UriComparisonMode $comparisonMode = ExcludeFragment): the two
 * NORMALIZED strings, without their fragments unless the mode includes them
 */
static int vm_builtin_Uri_equals(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	PhlUriRec *pThis = UriThisRec(pCtx), *pThat = 0;
	int bExclude = 1, bEq;
	SyBlob sA,sB;
	if( nArg > 0 && ph7_value_is_object(apArg[0]) ){
		pThat = UriRecOf((ph7_class_instance *)apArg[0]->x.pOther);
	}
	if( nArg > 1 && ph7_value_is_object(apArg[1]) ){
		ph7_value *pCase = PH7_EnumCaseNameValue((ph7_class_instance *)apArg[1]->x.pOther);
		if( pCase && (pCase->iFlags & MEMOBJ_STRING) ){
			bExclude = SyBlobLength(&pCase->sBlob) == sizeof("ExcludeFragment")-1
				&& SyMemcmp(SyBlobData(&pCase->sBlob),"ExcludeFragment",sizeof("ExcludeFragment")-1) == 0;
		}
	}
	if( pThis == 0 || pThat == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	SyBlobInit(&sA,&pCtx->pVm->sAllocator);
	SyBlobInit(&sB,&pCtx->pVm->sAllocator);
	if( UriRecompose(pThis,1,bExclude,&sA) != 0 || UriRecompose(pThat,1,bExclude,&sB) != 0 ){
		SyBlobRelease(&sA);
		SyBlobRelease(&sB);
		return PH7_VmThrowException(pCtx,URI_ERROR_CLASS,"Cannot recompose %s to a string",URI_RFC3986_CLASS);
	}
	bEq = SyBlobLength(&sA) == SyBlobLength(&sB)
		&& SyMemcmp(SyBlobData(&sA),SyBlobData(&sB),SyBlobLength(&sA)) == 0;
	SyBlobRelease(&sA);
	SyBlobRelease(&sB);
	ph7_result_bool(pCtx,bEq);
	return PH7_OK;
}
/* __serialize(): [["uri" => raw string], []] */
static int vm_builtin_Uri_serialize(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	PhlUriRec *pRec = UriThisRec(pCtx);
	ph7_value *pOuter, *pState, *pProps, *pStr;
	SyBlob sOut;
	SXUNUSED(nArg); SXUNUSED(apArg);
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	if( pRec && UriRecompose(pRec,0,0,&sOut) != 0 ){
		SyBlobRelease(&sOut);
		return PH7_VmThrowException(pCtx,URI_ERROR_CLASS,"Cannot recompose %s to a string",URI_RFC3986_CLASS);
	}
	pOuter = ph7_context_new_array(pCtx);
	pState = ph7_context_new_array(pCtx);
	pProps = ph7_context_new_array(pCtx);
	pStr = ph7_context_new_scalar(pCtx);
	if( pOuter == 0 || pState == 0 || pProps == 0 || pStr == 0 ){
		SyBlobRelease(&sOut);
		return PH7_ContextMemoryError(pCtx);
	}
	ph7_value_string(pStr,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
	ph7_array_add_strkey_elem(pState,"uri",pStr);
	ph7_array_add_elem(pOuter,0,pState);
	ph7_array_add_elem(pOuter,0,pProps);
	ph7_result_value(pCtx,pOuter);
	return PH7_OK;
}
/*
 * __unserialize() on an object that already holds its URI: php raises the
 * readonly Error and then the Exception over it, which takes the Error as its
 * $previous.
 */
static int UriUnserializeRefusal(ph7_context *pCtx,ph7_class_instance *pThis)
{
	ph7_vm *pVm = pCtx->pVm;
	sxu32 nFenceIn = pVm->nThrowFence;
	ph7_class_instance *pExcIn = pVm->pFencedExc, *pPrev;
	sxi32 nBrcIn = pVm->nBoundaryRc;
	sxi32 rc;
	pVm->pFencedExc = 0;
	pVm->nThrowFence = SySetUsed(&pVm->aException) + 1;
	PH7_VmThrowException(pCtx,"Error","Cannot modify readonly object of class %z",&pThis->pClass->sDisp);
	pVm->nThrowFence = nFenceIn;
	pPrev = pVm->pFencedExc;
	pVm->pFencedExc = pExcIn;
	pVm->nBoundaryRc = nBrcIn;
	rc = PH7_VmThrowExceptionPrev(pCtx,pPrev,"Exception","Invalid serialization data for %z object",
		&pThis->pClass->sDisp);
	if( pPrev ){
		PH7_ClassInstanceUnref(pPrev);
	}
	return rc;
}
/* __unserialize(array $data): php's checks, each the same sentence */
static int vm_builtin_Uri_unserialize(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	ph7_value *pState, *pUri, *pProps;
	PhlUriRec *pRec;
	const char *zUri;
	int nUri = 0;
	sxi32 rc;
	if( pThis == 0 || nArg < 1 || !ph7_value_is_array(apArg[0]) ){
		return PH7_OK;
	}
	if( UriRecOf(pThis) ){
		return UriUnserializeRefusal(pCtx,pThis);
	}
	if( ph7_array_count(apArg[0]) != 2
	 || (pState = ph7_array_fetch(apArg[0],"0",1)) == 0 || !ph7_value_is_array(pState)
	 || ph7_array_count(pState) != 1
	 || (pUri = ph7_array_fetch(pState,"uri",3)) == 0 || !ph7_value_is_string(pUri) ){
		goto Bad;
	}
	zUri = ph7_value_to_string(pUri,&nUri);
	pRec = UriParseEx(pCtx,zUri,nUri,0,1,&rc);
	if( pRec == 0 ){
		if( rc != PH7_OK ){
			return rc;
		}
		goto Bad;
	}
	if( UriRecAttach(pThis,pRec) != 0 ){
		UriRecFree(pRec);
		return PH7_ContextMemoryError(pCtx);
	}
	if( (pProps = ph7_array_fetch(apArg[0],"1",1)) == 0 || !ph7_value_is_array(pProps)
	 || ph7_array_count(pProps) > 0 ){
		goto Bad;
	}
	return PH7_OK;
Bad:
	return PH7_VmThrowException(pCtx,"Exception","Invalid serialization data for %z object",
		&pThis->pClass->sDisp);
}
/* __debugInfo(): the eight RAW components, by php's names */
static int vm_builtin_Uri_debugInfo(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	static const struct { const char *zKey; int iPart; } aKey[] = {
		{ "scheme", URI_PART_SCHEME }, { "username", URI_PART_USERNAME },
		{ "password", URI_PART_PASSWORD }, { "host", URI_PART_HOST },
		{ "port", URI_PART_PORT }, { "path", URI_PART_PATH },
		{ "query", URI_PART_QUERY }, { "fragment", URI_PART_FRAGMENT }
	};
	PhlUriRec *pRec = UriThisRec(pCtx);
	ph7_value *pArr = ph7_context_new_array(pCtx);
	ph7_value sVal;
	sxu32 n;
	SXUNUSED(nArg); SXUNUSED(apArg);
	if( pArr == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	if( pRec ){
		PH7_MemObjInit(pCtx->pVm,&sVal);
		for( n = 0 ; n < SX_ARRAYSIZE(aKey) ; ++n ){
			PH7_MemObjRelease(&sVal);
			UriReadPart(&pRec->sUri,aKey[n].iPart,&sVal);
			ph7_array_add_strkey_elem(pArr,aKey[n].zKey,&sVal);
		}
		PH7_MemObjRelease(&sVal);
	}
	ph7_result_value(pCtx,pArr);
	return PH7_OK;
}
/* ==== Uri\WhatWg\Url: the URL Standard (url_whatwg.c) ==== */
#define URL_WHATWG_CLASS   "Uri\\WhatWg\\Url"
#define URL_INVALID_CLASS  "Uri\\WhatWg\\InvalidUrlException"
#define URL_VERR_CLASS     "Uri\\WhatWg\\UrlValidationError"
#define URL_VERR_TYPE      "Uri\\WhatWg\\UrlValidationErrorType"
/* php's UrlValidationErrorType cases, in url_whatwg.h's UW_ERR_* order */
static const char * const azUrlErrType[] = {
	"DomainToAscii", "DomainToUnicode", "DomainInvalidCodePoint", "HostInvalidCodePoint",
	"Ipv4EmptyPart", "Ipv4TooManyParts", "Ipv4NonNumericPart", "Ipv4NonDecimalPart",
	"Ipv4OutOfRangePart", "Ipv6Unclosed", "Ipv6InvalidCompression", "Ipv6TooManyPieces",
	"Ipv6MultipleCompression", "Ipv6InvalidCodePoint", "Ipv6TooFewPieces",
	"Ipv4InIpv6TooManyPieces", "Ipv4InIpv6InvalidCodePoint", "Ipv4InIpv6OutOfRangePart",
	"Ipv4InIpv6TooFewParts", "InvalidUrlUnit", "SpecialSchemeMissingFollowingSolidus",
	"MissingSchemeNonRelativeUrl", "InvalidReverseSoldius", "InvalidCredentials", "HostMissing",
	"PortOutOfRange", "PortInvalid", "FileInvalidWindowsDriveLetter",
	"FileInvalidWindowsDriveLetterHost"
};
typedef struct PhlUrlRec PhlUrlRec;
struct PhlUrlRec
{
	ph7_vm *pVm;
	UwAlloc sA;
	UwUrl sUrl;
	ph7_class_instance *pOwner;
};
static void * UrlRealloc(void *pUser,void *pOld,size_t nNew)
{
	ph7_vm *pVm = (ph7_vm *)pUser;
	if( nNew == 0 ){
		if( pOld ){
			SyMemBackendFree(&pVm->sAllocator,pOld);
		}
		return 0;
	}
	if( nNew > 0x7fffffff ){
		return 0;
	}
	return pOld ? SyMemBackendRealloc(&pVm->sAllocator,pOld,(sxu32)nNew)
	            : SyMemBackendAlloc(&pVm->sAllocator,(sxu32)nNew);
}
static PhlUrlRec * UrlRecNew(ph7_vm *pVm)
{
	PhlUrlRec *pRec = (PhlUrlRec *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(PhlUrlRec));
	if( pRec == 0 ){
		return 0;
	}
	SyZero(pRec,sizeof(PhlUrlRec));
	pRec->pVm = pVm;
	pRec->sA.xRealloc = UrlRealloc;
	pRec->sA.pUser = pVm;
	UwUrlInit(&pRec->sUrl);
	return pRec;
}
static void UrlRecFree(PhlUrlRec *pRec)
{
	if( pRec ){
		UwUrlRelease(&pRec->sA,&pRec->sUrl);
		SyMemBackendFree(&pRec->pVm->sAllocator,pRec);
	}
}
static PhlUrlRec * UrlRecOf(ph7_class_instance *pThis)
{
	ph7_value *pSlot = UriRecSlot(pThis);
	PhlUrlRec *pRec;
	if( pSlot == 0 || (pSlot->iFlags & MEMOBJ_RES) == 0 ){
		return 0;
	}
	pRec = (PhlUrlRec *)pSlot->x.pOther;
	return pRec && pRec->pOwner == pThis ? pRec : 0;
}
static int UrlRecAttach(ph7_class_instance *pThis,PhlUrlRec *pRec)
{
	ph7_value *pSlot = UriRecSlot(pThis);
	if( pSlot == 0 ){
		return -1;
	}
	PH7_MemObjRelease(pSlot);
	pSlot->x.pOther = pRec;
	MemObjSetType(pSlot,MEMOBJ_RES);
	pRec->pOwner = pThis;
	return 0;
}
static void UrlInstanceRelease(ph7_vm *pVm,ph7_class_instance *pThis)
{
	PhlUrlRec *pRec = UrlRecOf(pThis);
	ph7_value *pSlot;
	SXUNUSED(pVm);
	if( pRec == 0 ){
		return;
	}
	pSlot = UriRecSlot(pThis);
	pSlot->x.pOther = 0;
	MemObjSetType(pSlot,MEMOBJ_NULL);
	UrlRecFree(pRec);
}
static void UrlInstanceClone(ph7_vm *pVm,ph7_class_instance *pClone,ph7_class_instance *pSrc)
{
	PhlUrlRec *pFrom = UrlRecOf(pSrc), *pRec;
	ph7_value *pSlot = UriRecSlot(pClone);
	if( pSlot ){
		pSlot->x.pOther = 0;
		MemObjSetType(pSlot,MEMOBJ_NULL);
	}
	if( pFrom == 0 || (pRec = UrlRecNew(pVm)) == 0 ){
		return;
	}
	if( UwUrlCopy(&pRec->sA,&pRec->sUrl,&pFrom->sUrl) != UW_OK || UrlRecAttach(pClone,pRec) != 0 ){
		UrlRecFree(pRec);
	}
}
/* One UrlValidationErrorType case into pOut */
static int UrlErrTypeCase(ph7_vm *pVm,int iType,ph7_value *pOut)
{
	ph7_class *pClass = PH7_VmExtractClass(&(*pVm),URL_VERR_TYPE,sizeof(URL_VERR_TYPE)-1,FALSE,0);
	ph7_class_attr *pCase;
	ph7_value *pVal;
	const char *zName = azUrlErrType[iType];
	if( pClass == 0 ){
		return -1;
	}
	pCase = PH7_ClassExtractConstant(pClass,zName,(sxu32)SyStrlen(zName));
	if( pCase == 0 ){
		return -1;
	}
	if( pCase->nIdx == SXU32_HIGH && VmEnumMaterializeCase(&(*pVm),pClass,pCase) != SXRET_OK ){
		return -1;
	}
	pVal = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pCase->nIdx);
	if( pVal == 0 ){
		return -1;
	}
	PH7_MemObjStore(pVal,pOut);
	return 0;
}
/*
 * php's fill_errors(): the parser's log as an array of UrlValidationError -- popped
 * off lexbor's stack, so the LAST error comes first. *pzReason gets the type of
 * the earliest failure, which is the one php names in an exception.
 */
static int UrlErrorsValue(ph7_context *pCtx,const UwErrors *pErr,const char *zIn,int nIn,
	ph7_value *pOut,const char **pzReason)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class *pClass = PH7_VmExtractClass(&(*pVm),URL_VERR_CLASS,sizeof(URL_VERR_CLASS)-1,FALSE,0);
	ph7_value *pArr = ph7_context_new_array(pCtx);
	int i;
	*pzReason = 0;
	if( pArr == 0 || pClass == 0 ){
		return -1;
	}
	for( i = pErr->n - 1 ; i >= 0 ; --i ){
		const UwError *pE = &pErr->a[i];
		ph7_class_instance *pObj = PH7_NewClassInstance(&(*pVm),pClass);
		ph7_value sV;
		if( pObj == 0 ){
			return -1;
		}
		PH7_MemObjInit(pVm,&sV);
		if( pE->zCtx ){
			ph7_value_string(&sV,pE->zCtx,pE->nCtx);
		}else{
			int iEnd = pE->iCtxEnd > nIn ? nIn : pE->iCtxEnd;
			int iStart = pE->iCtxStart > iEnd ? iEnd : pE->iCtxStart;
			ph7_value_string(&sV,&zIn[iStart],iEnd - iStart);
		}
		{
			/* php reads the context as a C string: it stops at a NUL */
			int nLen = 0;
			const char *z = ph7_value_to_string(&sV,&nLen);
			int k;
			for( k = 0 ; k < nLen && z[k] ; ++k );
			if( k < nLen ){
				ph7_value sCut;
				PH7_MemObjInit(pVm,&sCut);
				ph7_value_string(&sCut,z,k);
				PH7_MemObjStore(&sCut,&sV);
				PH7_MemObjRelease(&sCut);
			}
		}
		PH7_NativeSetProp(pVm,pObj,"context",sizeof("context")-1,&sV);
		PH7_MemObjRelease(&sV);
		if( UrlErrTypeCase(pVm,pE->iType,&sV) == 0 ){
			PH7_NativeSetProp(pVm,pObj,"type",sizeof("type")-1,&sV);
		}
		PH7_MemObjRelease(&sV);
		ph7_value_bool(&sV,pE->bFailure);
		PH7_NativeSetProp(pVm,pObj,"failure",sizeof("failure")-1,&sV);
		if( pE->bFailure ){
			*pzReason = azUrlErrType[pE->iType];
		}
		PH7_MemObjRelease(&sV);
		sV.x.pOther = pObj;
		sV.iFlags = MEMOBJ_OBJ;
		ph7_array_add_elem(pArr,0,&sV);
		PH7_ClassInstanceUnref(pObj);
		PH7_MemObjInit(pVm,&sV);
	}
	PH7_MemObjStore(pArr,pOut);
	return 0;
}
/*
 * Throw Uri\WhatWg\InvalidUrlException "The specified <what> is malformed (Reason)"
 * carrying the errors: built first, so a catch that runs at the throw sees them.
 */
static int UrlThrowInvalid(ph7_context *pCtx,const char *zWhat,const UwErrors *pErr,const char *zIn,int nIn)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class *pClass = PH7_VmExtractClass(&(*pVm),URL_INVALID_CLASS,sizeof(URL_INVALID_CLASS)-1,FALSE,0);
	ph7_class_instance *pExc;
	ph7_value sErrors, sMsg, *apArg[1];
	const char *zReason = 0;
	SyBlob sText;
	if( pClass == 0 || (pExc = PH7_NewClassInstance(&(*pVm),pClass)) == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	PH7_MemObjInit(pVm,&sErrors);
	UrlErrorsValue(pCtx,pErr,zIn,nIn,&sErrors,&zReason);
	SyBlobInit(&sText,&pVm->sAllocator);
	SyBlobFormat(&sText,"The specified %s is malformed",zWhat);
	if( zReason ){
		SyBlobFormat(&sText," (%s)",zReason);
	}
	PH7_MemObjInit(pVm,&sMsg);
	ph7_value_string(&sMsg,(const char *)SyBlobData(&sText),(int)SyBlobLength(&sText));
	SyBlobRelease(&sText);
	apArg[0] = &sMsg;
	PH7_ExceptionInitProps(pCtx,pExc,1,apArg,2);
	PH7_MemObjRelease(&sMsg);
	PH7_NativeSetProp(pVm,pExc,"errors",sizeof("errors")-1,&sErrors);
	PH7_MemObjRelease(&sErrors);
	return PH7_VmThrowInstance(pCtx,pExc);
}
/* Write an error array to a by-reference argument */
static void UrlStoreErrors(ph7_context *pCtx,ph7_value *pArg,const UwErrors *pErr,const char *zIn,int nIn)
{
	ph7_value sErrors;
	const char *zReason;
	PH7_MemObjInit(pCtx->pVm,&sErrors);
	if( UrlErrorsValue(pCtx,pErr,zIn,nIn,&sErrors,&zReason) == 0 ){
		PH7_VmStoreArgByRef(pCtx->pVm,pArg,&sErrors);
	}
	PH7_MemObjRelease(&sErrors);
}
static int UrlResultNew(ph7_context *pCtx,PhlUrlRec *pRec)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_class *pClass = PH7_VmExtractClass(&(*pVm),URL_WHATWG_CLASS,sizeof(URL_WHATWG_CLASS)-1,FALSE,0);
	ph7_class_instance *pObj = pClass ? PH7_NewClassInstance(&(*pVm),pClass) : 0;
	if( pObj == 0 || UrlRecAttach(pObj,pRec) != 0 ){
		UrlRecFree(pRec);
		if( pObj ){
			PH7_ClassInstanceUnref(pObj);
		}
		return PH7_ContextMemoryError(pCtx);
	}
	PH7_NativeResultObject(pCtx,pObj);
	return PH7_OK;
}
/*
 * php_uri_instantiate_uri() for a Url: parse (against pBase), then either throw
 * (bThrow: errors on the exception, the by-reference one left alone) or answer
 * null (errors through pErrArg). On success the errors go through pErrArg too.
 * pThis set: the constructor's object takes the URL.
 */
static int UrlInstantiate(ph7_context *pCtx,ph7_class_instance *pThis,ph7_value *pUri,PhlUrlRec *pBase,
	ph7_value *pErrArg,int bThrow)
{
	ph7_vm *pVm = pCtx->pVm;
	PhlUrlRec *pRec = UrlRecNew(pVm);
	ph7_class_instance *pNew = 0;
	UwErrors sErr;
	const char *zIn;
	int nIn = 0, rc;
	if( pRec == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	if( pThis == 0 ){
		/* php makes the object before it parses (object_init_ex), so it takes the
		 * handle number ahead of any error object */
		ph7_class *pClass = PH7_VmExtractClass(&(*pVm),URL_WHATWG_CLASS,sizeof(URL_WHATWG_CLASS)-1,FALSE,0);
		pNew = pClass ? PH7_NewClassInstance(&(*pVm),pClass) : 0;
		if( pNew == 0 ){
			UrlRecFree(pRec);
			return PH7_ContextMemoryError(pCtx);
		}
	}
	zIn = ph7_value_to_string(pUri,&nIn);
	SyZero(&sErr,sizeof(sErr));
	rc = UwParse(&pRec->sA,zIn,nIn,pBase ? &pBase->sUrl : 0,&pRec->sUrl,UW_STATE_NONE,&sErr);
	if( rc == UW_NOMEM ){
		UwErrorsRelease(&pRec->sA,&sErr);
		UrlRecFree(pRec);
		if( pNew ) PH7_ClassInstanceUnref(pNew);
		return PH7_ContextMemoryError(pCtx);
	}
	if( rc != UW_OK ){
		int rcT = PH7_OK;
		if( bThrow ){
			rcT = UrlThrowInvalid(pCtx,"URI",&sErr,zIn,nIn);
		}else{
			if( pErrArg ){
				UrlStoreErrors(pCtx,pErrArg,&sErr,zIn,nIn);
			}
			ph7_result_null(pCtx);
		}
		UwErrorsRelease(&pRec->sA,&sErr);
		UrlRecFree(pRec);
		if( pNew ) PH7_ClassInstanceUnref(pNew);
		return rcT;
	}
	if( pErrArg ){
		UrlStoreErrors(pCtx,pErrArg,&sErr,zIn,nIn);
	}
	UwErrorsRelease(&pRec->sA,&sErr);
	if( UrlRecAttach(pThis ? pThis : pNew,pRec) != 0 ){
		UrlRecFree(pRec);
		if( pNew ) PH7_ClassInstanceUnref(pNew);
		return PH7_ContextMemoryError(pCtx);
	}
	if( pNew ){
		PH7_NativeResultObject(pCtx,pNew);
	}
	return PH7_OK;
}
static PhlUrlRec * UrlArgRec(int nArg,ph7_value **apArg,int i)
{
	if( nArg > i && ph7_value_is_object(apArg[i]) ){
		return UrlRecOf((ph7_class_instance *)apArg[i]->x.pOther);
	}
	return 0;
}
/* Url::parse(string $uri, ?Url $baseUrl = null, &$errors = null): ?static */
static int vm_builtin_Url_parse(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	if( nArg < 1 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	return UrlInstantiate(pCtx,0,apArg[0],UrlArgRec(nArg,apArg,1),nArg > 2 ? apArg[2] : 0,0);
}
/* Url::__construct(string $uri, ?Url $baseUrl = null, &$softErrors = null) */
static int vm_builtin_Url_construct(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	if( pThis == 0 || nArg < 1 ){
		return PH7_OK;
	}
	if( UrlRecOf(pThis) ){
		return PH7_VmThrowException(pCtx,"Error","Cannot modify readonly object of class %z",
			&pThis->pClass->sDisp);
	}
	return UrlInstantiate(pCtx,pThis,apArg[0],UrlArgRec(nArg,apArg,1),nArg > 2 ? apArg[2] : 0,1);
}
/* Url::resolve(string $uri, &$softErrors = null): static */
static int vm_builtin_Url_resolve(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	PhlUrlRec *pBase = UrlRecOf(PH7_ContextThis(pCtx));
	if( pBase == 0 || nArg < 1 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	return UrlInstantiate(pCtx,0,apArg[0],pBase,nArg > 1 ? apArg[1] : 0,1);
}
#define URL_PART_SCHEME   0
#define URL_PART_USERNAME 1
#define URL_PART_PASSWORD 2
#define URL_PART_ASCII    3
#define URL_PART_UNICODE  4
#define URL_PART_PORT     5
#define URL_PART_PATH     6
#define URL_PART_QUERY    7
#define URL_PART_FRAGMENT 8
static void UrlReadPart(PhlUrlRec *pRec,int iPart,ph7_value *pOut)
{
	const UwUrl *pUrl = &pRec->sUrl;
	UwBuf sBuf;
	SyZero(&sBuf,sizeof(sBuf));
	switch( iPart ){
	case URL_PART_SCHEME:
		ph7_value_string(pOut,pUrl->sScheme.z ? pUrl->sScheme.z : "",pUrl->sScheme.n);
		break;
	case URL_PART_USERNAME:
	case URL_PART_PASSWORD:
		/* php's: null unless the URL includes credentials */
		if( pUrl->sUser.n == 0 && pUrl->sPass.n == 0 ){
			ph7_value_null(pOut);
		}else if( iPart == URL_PART_USERNAME ){
			ph7_value_string(pOut,pUrl->sUser.z ? pUrl->sUser.z : "",pUrl->sUser.n);
		}else{
			ph7_value_string(pOut,pUrl->sPass.z ? pUrl->sPass.z : "",pUrl->sPass.n);
		}
		break;
	case URL_PART_ASCII:
	case URL_PART_UNICODE:
		if( pUrl->iHostType == UW_HOST_NULL ){
			ph7_value_null(pOut);
			break;
		}
		UwSerializeHost(&pRec->sA,pUrl,iPart == URL_PART_UNICODE,&sBuf);
		ph7_value_string(pOut,sBuf.z ? sBuf.z : "",sBuf.n);
		break;
	case URL_PART_PORT:
		if( pUrl->iPort < 0 ){
			ph7_value_null(pOut);
		}else{
			ph7_value_int64(pOut,pUrl->iPort);
		}
		break;
	case URL_PART_PATH:
		UwSerializePath(&pRec->sA,pUrl,&sBuf);
		ph7_value_string(pOut,sBuf.z ? sBuf.z : "",sBuf.n);
		break;
	case URL_PART_QUERY:
		if( pUrl->bQuery ){
			ph7_value_string(pOut,pUrl->sQuery.z ? pUrl->sQuery.z : "",pUrl->sQuery.n);
		}else{
			ph7_value_null(pOut);
		}
		break;
	default:
		if( pUrl->bFragment ){
			ph7_value_string(pOut,pUrl->sFragment.z ? pUrl->sFragment.z : "",pUrl->sFragment.n);
		}else{
			ph7_value_null(pOut);
		}
		break;
	}
	UwBufRelease(&pRec->sA,&sBuf);
}
static int UrlGetter(ph7_context *pCtx,int iPart)
{
	PhlUrlRec *pRec = UrlRecOf(PH7_ContextThis(pCtx));
	ph7_value sOut;
	if( pRec == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	PH7_MemObjInit(pCtx->pVm,&sOut);
	ph7_value_string(&sOut,"",0);
	PH7_MemObjRelease(&sOut);
	UrlReadPart(pRec,iPart,&sOut);
	ph7_result_value(pCtx,&sOut);
	PH7_MemObjRelease(&sOut);
	return PH7_OK;
}
#define URL_GETTER(NAME,PART) \
static int vm_builtin_Url_get##NAME(ph7_context *pCtx,int nArg,ph7_value **apArg) \
{ SXUNUSED(nArg); SXUNUSED(apArg); return UrlGetter(pCtx,PART); }
URL_GETTER(Scheme,URL_PART_SCHEME)
URL_GETTER(Username,URL_PART_USERNAME)
URL_GETTER(Password,URL_PART_PASSWORD)
URL_GETTER(AsciiHost,URL_PART_ASCII)
URL_GETTER(UnicodeHost,URL_PART_UNICODE)
URL_GETTER(Port,URL_PART_PORT)
URL_GETTER(Path,URL_PART_PATH)
URL_GETTER(Query,URL_PART_QUERY)
URL_GETTER(Fragment,URL_PART_FRAGMENT)
/* One wither: a copy takes the URL API setter php's lexbor runs (a null is "") */
static int UrlWither(ph7_context *pCtx,int iPart,ph7_value *pArg)
{
	ph7_vm *pVm = pCtx->pVm;
	PhlUrlRec *pFrom = UrlRecOf(PH7_ContextThis(pCtx)), *pRec;
	UwErrors sErr;
	const char *z = "", *zWhat;
	char zPort[24];
	int n = 0, rc;
	if( pFrom == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	pRec = UrlRecNew(pVm);
	if( pRec == 0 || UwUrlCopy(&pRec->sA,&pRec->sUrl,&pFrom->sUrl) != UW_OK ){
		UrlRecFree(pRec);
		return PH7_ContextMemoryError(pCtx);
	}
	if( pArg && !ph7_value_is_null(pArg) ){
		if( iPart == URL_PART_PORT ){
			n = (int)SyBufferFormat(zPort,sizeof(zPort),"%qd",ph7_value_to_int64(pArg));
			z = zPort;
		}else{
			z = ph7_value_to_string(pArg,&n);
		}
	}
	SyZero(&sErr,sizeof(sErr));
	switch( iPart ){
	case URL_PART_SCHEME:   rc = UwSetScheme(&pRec->sA,&pRec->sUrl,z,n,&sErr);   zWhat = "scheme"; break;
	case URL_PART_USERNAME: rc = UwSetUsername(&pRec->sA,&pRec->sUrl,z,n);       zWhat = "username"; break;
	case URL_PART_PASSWORD: rc = UwSetPassword(&pRec->sA,&pRec->sUrl,z,n);       zWhat = "password"; break;
	case URL_PART_ASCII:    rc = UwSetHostname(&pRec->sA,&pRec->sUrl,z,n,&sErr); zWhat = "host"; break;
	case URL_PART_PORT:     rc = UwSetPort(&pRec->sA,&pRec->sUrl,z,n,&sErr);     zWhat = "port"; break;
	case URL_PART_PATH:     rc = UwSetPath(&pRec->sA,&pRec->sUrl,z,n,&sErr);     zWhat = "path"; break;
	case URL_PART_QUERY:    rc = UwSetQuery(&pRec->sA,&pRec->sUrl,z,n,&sErr);    zWhat = "query string"; break;
	default:                rc = UwSetFragment(&pRec->sA,&pRec->sUrl,z,n,&sErr); zWhat = "fragment"; break;
	}
	if( rc == UW_NOMEM ){
		UwErrorsRelease(&pRec->sA,&sErr);
		UrlRecFree(pRec);
		return PH7_ContextMemoryError(pCtx);
	}
	if( rc == UW_FAILURE ){
		int rcT = UrlThrowInvalid(pCtx,zWhat,&sErr,z,n);
		UwErrorsRelease(&pRec->sA,&sErr);
		UrlRecFree(pRec);
		return rcT;
	}
	UwErrorsRelease(&pRec->sA,&sErr);
	if( rc == UW_UNCHANGED ){
		UwUrlRelease(&pRec->sA,&pRec->sUrl);
		if( UwUrlCopy(&pRec->sA,&pRec->sUrl,&pFrom->sUrl) != UW_OK ){
			UrlRecFree(pRec);
			return PH7_ContextMemoryError(pCtx);
		}
	}
	return UrlResultNew(pCtx,pRec);
}
#define URL_WITHER(NAME,PART) \
static int vm_builtin_Url_with##NAME(ph7_context *pCtx,int nArg,ph7_value **apArg) \
{ return UrlWither(pCtx,PART,nArg > 0 ? apArg[0] : 0); }
URL_WITHER(Scheme,URL_PART_SCHEME)
URL_WITHER(Username,URL_PART_USERNAME)
URL_WITHER(Password,URL_PART_PASSWORD)
URL_WITHER(Host,URL_PART_ASCII)
URL_WITHER(Port,URL_PART_PORT)
URL_WITHER(Path,URL_PART_PATH)
URL_WITHER(Query,URL_PART_QUERY)
URL_WITHER(Fragment,URL_PART_FRAGMENT)
static int UrlSerializeResult(ph7_context *pCtx,int bUnicode)
{
	PhlUrlRec *pRec = UrlRecOf(PH7_ContextThis(pCtx));
	UwBuf sBuf;
	if( pRec == 0 ){
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	SyZero(&sBuf,sizeof(sBuf));
	if( UwSerialize(&pRec->sA,&pRec->sUrl,bUnicode,0,&sBuf) != UW_OK ){
		UwBufRelease(&pRec->sA,&sBuf);
		return PH7_ContextMemoryError(pCtx);
	}
	ph7_result_string(pCtx,sBuf.z ? sBuf.z : "",sBuf.n);
	UwBufRelease(&pRec->sA,&sBuf);
	return PH7_OK;
}
static int vm_builtin_Url_toAsciiString(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	return UrlSerializeResult(pCtx,0);
}
static int vm_builtin_Url_toUnicodeString(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	return UrlSerializeResult(pCtx,1);
}
/* equals(Url $url, UriComparisonMode $comparisonMode = ExcludeFragment) */
static int vm_builtin_Url_equals(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	PhlUrlRec *pThis = UrlRecOf(PH7_ContextThis(pCtx)), *pThat = UrlArgRec(nArg,apArg,0);
	int bExclude = 1, bEq;
	UwBuf sA, sB;
	if( nArg > 1 && ph7_value_is_object(apArg[1]) ){
		ph7_value *pCase = PH7_EnumCaseNameValue((ph7_class_instance *)apArg[1]->x.pOther);
		if( pCase && (pCase->iFlags & MEMOBJ_STRING) ){
			bExclude = SyBlobLength(&pCase->sBlob) == sizeof("ExcludeFragment")-1
				&& SyMemcmp(SyBlobData(&pCase->sBlob),"ExcludeFragment",sizeof("ExcludeFragment")-1) == 0;
		}
	}
	if( pThis == 0 || pThat == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	SyZero(&sA,sizeof(sA));
	SyZero(&sB,sizeof(sB));
	if( UwSerialize(&pThis->sA,&pThis->sUrl,0,bExclude,&sA) != UW_OK
	 || UwSerialize(&pThis->sA,&pThat->sUrl,0,bExclude,&sB) != UW_OK ){
		UwBufRelease(&pThis->sA,&sA);
		UwBufRelease(&pThis->sA,&sB);
		return PH7_ContextMemoryError(pCtx);
	}
	bEq = sA.n == sB.n && (sA.n == 0 || SyMemcmp(sA.z,sB.z,(sxu32)sA.n) == 0);
	UwBufRelease(&pThis->sA,&sA);
	UwBufRelease(&pThis->sA,&sB);
	ph7_result_bool(pCtx,bEq);
	return PH7_OK;
}
/* __serialize(): [["uri" => the ASCII serialization], []] */
static int vm_builtin_Url_serialize(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	PhlUrlRec *pRec = UrlRecOf(PH7_ContextThis(pCtx));
	ph7_value *pOuter, *pState, *pProps, *pStr;
	UwBuf sBuf;
	SXUNUSED(nArg); SXUNUSED(apArg);
	SyZero(&sBuf,sizeof(sBuf));
	pOuter = ph7_context_new_array(pCtx);
	pState = ph7_context_new_array(pCtx);
	pProps = ph7_context_new_array(pCtx);
	pStr = ph7_context_new_scalar(pCtx);
	if( pOuter == 0 || pState == 0 || pProps == 0 || pStr == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	if( pRec ){
		UwSerialize(&pRec->sA,&pRec->sUrl,0,0,&sBuf);
		ph7_value_string(pStr,sBuf.z ? sBuf.z : "",sBuf.n);
		UwBufRelease(&pRec->sA,&sBuf);
	}else{
		ph7_value_string(pStr,"",0);
	}
	ph7_array_add_strkey_elem(pState,"uri",pStr);
	ph7_array_add_elem(pOuter,0,pState);
	ph7_array_add_elem(pOuter,0,pProps);
	ph7_result_value(pCtx,pOuter);
	return PH7_OK;
}
static int vm_builtin_Url_unserialize(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	ph7_value *pState, *pUri, *pProps;
	PhlUrlRec *pRec;
	UwErrors sErr;
	const char *zUri;
	int nUri = 0, rc;
	if( pThis == 0 || nArg < 1 || !ph7_value_is_array(apArg[0]) ){
		return PH7_OK;
	}
	if( UrlRecOf(pThis) ){
		return UriUnserializeRefusal(pCtx,pThis);
	}
	if( ph7_array_count(apArg[0]) != 2
	 || (pState = ph7_array_fetch(apArg[0],"0",1)) == 0 || !ph7_value_is_array(pState)
	 || ph7_array_count(pState) != 1
	 || (pUri = ph7_array_fetch(pState,"uri",3)) == 0 || !ph7_value_is_string(pUri) ){
		goto Bad;
	}
	pRec = UrlRecNew(pCtx->pVm);
	if( pRec == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	zUri = ph7_value_to_string(pUri,&nUri);
	SyZero(&sErr,sizeof(sErr));
	rc = UwParse(&pRec->sA,zUri,nUri,0,&pRec->sUrl,UW_STATE_NONE,&sErr);
	UwErrorsRelease(&pRec->sA,&sErr);
	if( rc != UW_OK ){
		UrlRecFree(pRec);
		goto Bad;
	}
	if( UrlRecAttach(pThis,pRec) != 0 ){
		UrlRecFree(pRec);
		return PH7_ContextMemoryError(pCtx);
	}
	if( (pProps = ph7_array_fetch(apArg[0],"1",1)) == 0 || !ph7_value_is_array(pProps)
	 || ph7_array_count(pProps) > 0 ){
		goto Bad;
	}
	return PH7_OK;
Bad:
	return PH7_VmThrowException(pCtx,"Exception","Invalid serialization data for %z object",
		&pThis->pClass->sDisp);
}
static int vm_builtin_Url_debugInfo(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	static const struct { const char *zKey; int iPart; } aKey[] = {
		{ "scheme", URL_PART_SCHEME }, { "username", URL_PART_USERNAME },
		{ "password", URL_PART_PASSWORD }, { "host", URL_PART_ASCII },
		{ "port", URL_PART_PORT }, { "path", URL_PART_PATH },
		{ "query", URL_PART_QUERY }, { "fragment", URL_PART_FRAGMENT }
	};
	PhlUrlRec *pRec = UrlRecOf(PH7_ContextThis(pCtx));
	ph7_value *pArr = ph7_context_new_array(pCtx);
	ph7_value sVal;
	sxu32 n;
	SXUNUSED(nArg); SXUNUSED(apArg);
	if( pArr == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	if( pRec ){
		PH7_MemObjInit(pCtx->pVm,&sVal);
		for( n = 0 ; n < SX_ARRAYSIZE(aKey) ; ++n ){
			PH7_MemObjRelease(&sVal);
			UrlReadPart(pRec,aKey[n].iPart,&sVal);
			ph7_array_add_strkey_elem(pArr,aKey[n].zKey,&sVal);
		}
		PH7_MemObjRelease(&sVal);
	}
	ph7_result_value(pCtx,pArr);
	return PH7_OK;
}
/*
 * php's constructors write their readonly properties through the ordinary write,
 * so a second __construct() is refused at the first one already set. Answers 1
 * when it threw.
 */
static int UrlReadonlyRefusal(ph7_context *pCtx,ph7_class_instance *pThis,const char *zProp)
{
	if( PH7_NativeAttrIsUninit(pThis,zProp) ){
		return 0;
	}
	PH7_VmThrowException(pCtx,"Error","Cannot modify readonly property %z::$%s",&pThis->pClass->sDisp,zProp);
	return 1;
}
/* UrlValidationError::__construct(string $context, UrlValidationErrorType $type, bool $failure) */
static int vm_builtin_UrlValidationError_construct(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	static const char * const azProp[] = { "context", "type", "failure" };
	int i;
	if( pThis == 0 || nArg < 3 ){
		return PH7_OK;
	}
	for( i = 0 ; i < 3 ; ++i ){
		if( UrlReadonlyRefusal(pCtx,pThis,azProp[i]) ){
			return pCtx->nThrowRc;
		}
		PH7_NativeSetProp(pCtx->pVm,pThis,azProp[i],(sxu32)SyStrlen(azProp[i]),apArg[i]);
	}
	return PH7_OK;
}
/* InvalidUrlException::__construct(string $message = "", array $errors = [], int $code = 0, ?Throwable $previous = null) */
static int vm_builtin_InvalidUrlException_construct(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pThis = PH7_ContextThis(pCtx);
	ph7_value *apExc[3];
	int nExc = 0;
	if( pThis == 0 ){
		return PH7_OK;
	}
	/* the Exception three, laid out as (message, code, previous) */
	if( nArg > 0 ) apExc[nExc++] = apArg[0];
	if( nArg > 2 ) apExc[nExc++] = apArg[2];
	if( nArg > 3 ) apExc[nExc++] = apArg[3];
	if( PH7_ExceptionInitProps(pCtx,pThis,nExc,apExc,2) ){
		return PH7_OK;
	}
	if( UrlReadonlyRefusal(pCtx,pThis,"errors") ){
		return pCtx->nThrowRc;
	}
	if( nArg > 1 ){
		/* a LIST of UrlValidationError, or php's ValueError */
		ph7_hashmap *pMap = (ph7_hashmap *)apArg[1]->x.pOther;
		ph7_hashmap_node *pNode;
		ph7_class *pVerr = PH7_VmExtractClass(pCtx->pVm,URL_VERR_CLASS,sizeof(URL_VERR_CLASS)-1,FALSE,0);
		sxi64 iExpect = 0;
		int bOk = (apArg[1]->iFlags & MEMOBJ_HASHMAP) != 0;
		for( pNode = bOk ? PH7_HashmapFirst(pMap) : 0 ; pNode && bOk ; pNode = pNode->pPrev ){
			ph7_value *pVal = HashmapExtractNodeValue(pNode);
			if( pNode->iType != HASHMAP_INT_NODE || pNode->xKey.iKey != iExpect++
			 || pVal == 0 || (pVal->iFlags & MEMOBJ_OBJ) == 0
			 || pVerr == 0 || !PH7_VmInstanceOf(((ph7_class_instance *)pVal->x.pOther)->pClass,pVerr) ){
				bOk = 0;
			}
		}
		if( !bOk ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"%s::__construct(): Argument #2 ($errors) must be a list of %s",URL_INVALID_CLASS,URL_VERR_CLASS);
		}
		PH7_NativeSetProp(pCtx->pVm,pThis,"errors",sizeof("errors")-1,apArg[1]);
	}else{
		ph7_value *pArr = ph7_context_new_array(pCtx);
		if( pArr == 0 ){
			return PH7_ContextMemoryError(pCtx);
		}
		PH7_NativeSetProp(pCtx->pVm,pThis,"errors",sizeof("errors")-1,pArr);
	}
	return PH7_OK;
}
/*
 * Declare the classes. The exceptions and the enum come first: a method
 * signature names them.
 */
PH7_PRIVATE sxi32 PH7_VmInstallUri(ph7_vm *pVm)
{
	static const PH7_NativeEnumCase aMode[] = {
		{ "IncludeFragment", { 0, 0, PH7_NATIVE_VAL_NULL, 0, 0, 0.0 } },
		{ "ExcludeFragment", { 0, 0, PH7_NATIVE_VAL_NULL, 0, 0, 0.0 } }
	};
	static const PH7_NativeClassSpec aExc[] = {
		{ "Uri\\UriException", "Exception", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ "Uri\\UriError", "Error", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ URI_INVALID_CLASS, "Uri\\UriException", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }
	};
	static const PH7_NativePropDef aProp[] = {
		{ URI_REC_SLOT, PH7_MOD_PRIVATE|PH7_MOD_HIDDEN,
		  { 0, 0, PH7_NATIVE_VAL_NULL, 0, 0, 0.0 }, 0 }
	};
#define URI_GET(NAME,RET) \
		{ "get" #NAME, PH7_MOD_PUBLIC, "", RET, vm_builtin_Uri_get##NAME }, \
		{ "getRaw" #NAME, PH7_MOD_PUBLIC, "", RET, vm_builtin_Uri_getRaw##NAME }
	static const PH7_NativeMethodDef aMethod[] = {
		{ "parse", PH7_MOD_PUBLIC|PH7_MOD_STATIC, "string $uri, ?Uri\\Rfc3986\\Uri $baseUrl = NULL",
		  "?static", vm_builtin_Uri_parse },
		{ "__construct", PH7_MOD_PUBLIC, "string $uri, ?Uri\\Rfc3986\\Uri $baseUrl = NULL",
		  0, vm_builtin_Uri_construct },
		URI_GET(Scheme,"?string"),
		{ "withScheme", PH7_MOD_PUBLIC, "?string $scheme", "static", vm_builtin_Uri_withScheme },
		URI_GET(UserInfo,"?string"),
		{ "withUserInfo", PH7_MOD_PUBLIC, "?string $userinfo", "static", vm_builtin_Uri_withUserInfo },
		URI_GET(Username,"?string"),
		URI_GET(Password,"?string"),
		URI_GET(Host,"?string"),
		{ "withHost", PH7_MOD_PUBLIC, "?string $host", "static", vm_builtin_Uri_withHost },
		{ "getPort", PH7_MOD_PUBLIC, "", "?int", vm_builtin_Uri_getPort },
		{ "withPort", PH7_MOD_PUBLIC, "?int $port", "static", vm_builtin_Uri_withPort },
		URI_GET(Path,"string"),
		{ "withPath", PH7_MOD_PUBLIC, "string $path", "static", vm_builtin_Uri_withPath },
		URI_GET(Query,"?string"),
		{ "withQuery", PH7_MOD_PUBLIC, "?string $query", "static", vm_builtin_Uri_withQuery },
		URI_GET(Fragment,"?string"),
		{ "withFragment", PH7_MOD_PUBLIC, "?string $fragment", "static", vm_builtin_Uri_withFragment },
		{ "equals", PH7_MOD_PUBLIC,
		  "Uri\\Rfc3986\\Uri $uri, Uri\\UriComparisonMode $comparisonMode = Uri\\UriComparisonMode::ExcludeFragment",
		  "bool", vm_builtin_Uri_equals },
		{ "toString", PH7_MOD_PUBLIC, "", "string", vm_builtin_Uri_toString },
		{ "toRawString", PH7_MOD_PUBLIC, "", "string", vm_builtin_Uri_toRawString },
		{ "resolve", PH7_MOD_PUBLIC, "string $uri", "static", vm_builtin_Uri_resolve },
		{ "__serialize", PH7_MOD_PUBLIC, "", "array", vm_builtin_Uri_serialize },
		{ "__unserialize", PH7_MOD_PUBLIC, "array $data", "void", vm_builtin_Uri_unserialize },
		{ "__debugInfo", PH7_MOD_PUBLIC, "", "array", vm_builtin_Uri_debugInfo }
	};
#undef URI_GET
	static const PH7_NativeClassSpec sUri = {
		URI_RFC3986_CLASS, 0, 0, PH7_CLASS_FINAL|PH7_CLASS_READONLY,
		aMethod, SX_ARRAYSIZE(aMethod), 0, 0, aProp, SX_ARRAYSIZE(aProp),
		UriInstanceRelease, 0, 0
	};
	static const PH7_NativePropDef aVerrProp[] = {
		{ "context", PH7_MOD_PUBLIC|PH7_MOD_PROT_SET|PH7_MOD_READONLY,
		  { 0, 0, PH7_NATIVE_VAL_NONE, 0, 0, 0.0 }, "string" },
		{ "type", PH7_MOD_PUBLIC|PH7_MOD_PROT_SET|PH7_MOD_READONLY,
		  { 0, 0, PH7_NATIVE_VAL_NONE, 0, 0, 0.0 }, URL_VERR_TYPE },
		{ "failure", PH7_MOD_PUBLIC|PH7_MOD_PROT_SET|PH7_MOD_READONLY,
		  { 0, 0, PH7_NATIVE_VAL_NONE, 0, 0, 0.0 }, "bool" }
	};
	static const PH7_NativeMethodDef aVerrMethod[] = {
		{ "__construct", PH7_MOD_PUBLIC, "string $context, Uri\\WhatWg\\UrlValidationErrorType $type, bool $failure",
		  0, vm_builtin_UrlValidationError_construct }
	};
	static const PH7_NativePropDef aInvProp[] = {
		{ "errors", PH7_MOD_PUBLIC|PH7_MOD_PROT_SET|PH7_MOD_READONLY,
		  { 0, 0, PH7_NATIVE_VAL_NONE, 0, 0, 0.0 }, "array" }
	};
	static const PH7_NativeMethodDef aInvMethod[] = {
		{ "__construct", PH7_MOD_PUBLIC,
		  "string $message = \"\", array $errors = [], int $code = 0, ?Throwable $previous = NULL",
		  0, vm_builtin_InvalidUrlException_construct }
	};
	static const PH7_NativeClassSpec aUrlExc[] = {
		{ URL_INVALID_CLASS, URI_INVALID_CLASS, 0, 0, aInvMethod, SX_ARRAYSIZE(aInvMethod), 0, 0,
		  aInvProp, SX_ARRAYSIZE(aInvProp), 0, 0, 0 },
		{ URL_VERR_CLASS, 0, 0, PH7_CLASS_FINAL|PH7_CLASS_READONLY, aVerrMethod, SX_ARRAYSIZE(aVerrMethod),
		  0, 0, aVerrProp, SX_ARRAYSIZE(aVerrProp), 0, 0, 0 }
	};
#define URL_GET(NAME,RET) { "get" #NAME, PH7_MOD_PUBLIC, "", RET, vm_builtin_Url_get##NAME }
	static const PH7_NativeMethodDef aUrlMethod[] = {
		{ "parse", PH7_MOD_PUBLIC|PH7_MOD_STATIC,
		  "string $uri, ?Uri\\WhatWg\\Url $baseUrl = NULL, &$errors = NULL", "?static", vm_builtin_Url_parse },
		{ "__construct", PH7_MOD_PUBLIC,
		  "string $uri, ?Uri\\WhatWg\\Url $baseUrl = NULL, &$softErrors = NULL", 0, vm_builtin_Url_construct },
		URL_GET(Scheme,"string"),
		{ "withScheme", PH7_MOD_PUBLIC, "string $scheme", "static", vm_builtin_Url_withScheme },
		URL_GET(Username,"?string"),
		{ "withUsername", PH7_MOD_PUBLIC, "?string $username", "static", vm_builtin_Url_withUsername },
		URL_GET(Password,"?string"),
		{ "withPassword", PH7_MOD_PUBLIC, "?string $password", "static", vm_builtin_Url_withPassword },
		URL_GET(AsciiHost,"?string"),
		URL_GET(UnicodeHost,"?string"),
		{ "withHost", PH7_MOD_PUBLIC, "?string $host", "static", vm_builtin_Url_withHost },
		URL_GET(Port,"?int"),
		{ "withPort", PH7_MOD_PUBLIC, "?int $port", "static", vm_builtin_Url_withPort },
		URL_GET(Path,"string"),
		{ "withPath", PH7_MOD_PUBLIC, "string $path", "static", vm_builtin_Url_withPath },
		URL_GET(Query,"?string"),
		{ "withQuery", PH7_MOD_PUBLIC, "?string $query", "static", vm_builtin_Url_withQuery },
		URL_GET(Fragment,"?string"),
		{ "withFragment", PH7_MOD_PUBLIC, "?string $fragment", "static", vm_builtin_Url_withFragment },
		{ "equals", PH7_MOD_PUBLIC,
		  "Uri\\WhatWg\\Url $url, Uri\\UriComparisonMode $comparisonMode = Uri\\UriComparisonMode::ExcludeFragment",
		  "bool", vm_builtin_Url_equals },
		{ "toAsciiString", PH7_MOD_PUBLIC, "", "string", vm_builtin_Url_toAsciiString },
		{ "toUnicodeString", PH7_MOD_PUBLIC, "", "string", vm_builtin_Url_toUnicodeString },
		{ "resolve", PH7_MOD_PUBLIC, "string $uri, &$softErrors = NULL", "static", vm_builtin_Url_resolve },
		{ "__serialize", PH7_MOD_PUBLIC, "", "array", vm_builtin_Url_serialize },
		{ "__unserialize", PH7_MOD_PUBLIC, "array $data", "void", vm_builtin_Url_unserialize },
		{ "__debugInfo", PH7_MOD_PUBLIC, "", "array", vm_builtin_Url_debugInfo }
	};
#undef URL_GET
	static const PH7_NativeClassSpec sUrl = {
		URL_WHATWG_CLASS, 0, 0, PH7_CLASS_FINAL|PH7_CLASS_READONLY,
		aUrlMethod, SX_ARRAYSIZE(aUrlMethod), 0, 0, aProp, SX_ARRAYSIZE(aProp),
		UrlInstanceRelease, 0, 0
	};
	PH7_NativeEnumCase aType[SX_ARRAYSIZE(azUrlErrType)];
	ph7_class *pClass;
	sxu32 n;
	sxi32 rc;
	rc = PH7_InstallNativeEnum(&(*pVm),"Uri\\UriComparisonMode",0,aMode,SX_ARRAYSIZE(aMode),0,0);
	if( rc != SXRET_OK ){
		return rc;
	}
	rc = PH7_InstallNativeClasses(&(*pVm),aExc,SX_ARRAYSIZE(aExc));
	if( rc != SXRET_OK ){
		return rc;
	}
	for( n = 0 ; n < SX_ARRAYSIZE(azUrlErrType) ; ++n ){
		aType[n].zName = azUrlErrType[n];
		aType[n].sValue.zName = 0;
		aType[n].sValue.iMods = 0;
		aType[n].sValue.iType = PH7_NATIVE_VAL_NULL;
		aType[n].sValue.iValue = 0;
		aType[n].sValue.zValue = 0;
		aType[n].sValue.rValue = 0.0;
	}
	rc = PH7_InstallNativeEnum(&(*pVm),URL_VERR_TYPE,0,aType,SX_ARRAYSIZE(aType),0,0);
	if( rc != SXRET_OK ){
		return rc;
	}
	rc = PH7_InstallNativeClasses(&(*pVm),aUrlExc,SX_ARRAYSIZE(aUrlExc));
	if( rc != SXRET_OK ){
		return rc;
	}
	rc = PH7_InstallNativeClasses(&(*pVm),&sUri,1);
	if( rc != SXRET_OK ){
		return rc;
	}
	pClass = PH7_VmExtractClass(&(*pVm),URI_RFC3986_CLASS,sizeof(URI_RFC3986_CLASS)-1,FALSE,0);
	if( pClass ){
		pClass->xClone = UriInstanceClone;
	}
	rc = PH7_InstallNativeClasses(&(*pVm),&sUrl,1);
	if( rc != SXRET_OK ){
		return rc;
	}
	pClass = PH7_VmExtractClass(&(*pVm),URL_WHATWG_CLASS,sizeof(URL_WHATWG_CLASS)-1,FALSE,0);
	if( pClass ){
		pClass->xClone = UrlInstanceClone;
	}
	return SXRET_OK;
}
/*
 * The http wrapper's `uri_parser_class` context option names one of php's
 * registered parsers, and a url it refuses never becomes a request. This asks
 * that parser, silently: iKind PHL_URI_PARSER_RFC3986 or _WHATWG. Answers 1 when
 * it accepts zUri, 0 when it refuses (or memory ran out).
 */
PH7_PRIVATE int PH7_UriParserAccepts(ph7_vm *pVm,int iKind,const char *zUri,int nUri)
{
	if( iKind == PHL_URI_PARSER_RFC3986 ){
		PhlUriRec *pRec = UriRecNew(pVm);
		UriUriA sUri;
		int bOk;
		if( pRec == 0 ){
			return 0;
		}
		SyZero(&sUri,sizeof(UriUriA));
		bOk = uriParseSingleUriExMmA(&sUri,zUri,zUri + nUri,0,&pRec->sMm) == URI_SUCCESS;
		if( bOk && UriTextHas(&sUri.portText) && UriTextLen(&sUri.portText) > 0
		 && UriPortValue(sUri.portText.first,UriTextLen(&sUri.portText)) < 0 ){
			bOk = 0;
		}
		uriFreeUriMembersMmA(&sUri,&pRec->sMm);
		SyMemBackendFree(&pVm->sAllocator,pRec);
		return bOk;
	}
	if( iKind == PHL_URI_PARSER_WHATWG ){
		PhlUrlRec *pRec = UrlRecNew(pVm);
		UwErrors sErr;
		int rc;
		if( pRec == 0 ){
			return 0;
		}
		SyZero(&sErr,sizeof(sErr));
		rc = UwParse(&pRec->sA,zUri,nUri,0,&pRec->sUrl,UW_STATE_NONE,&sErr);
		UwErrorsRelease(&pRec->sA,&sErr);
		UrlRecFree(pRec);
		return rc == UW_OK;
	}
	return 1;
}
#else
/* The tiny build has no Uri classes. */
PH7_PRIVATE sxi32 PH7_VmInstallUri(ph7_vm *pVm){ SXUNUSED(pVm); return SXRET_OK; }
#endif /* PH7_DISABLE_BUILTIN_FUNC */
