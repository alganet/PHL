/*
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
/*
 * php 8.5's ext/uri: Uri\Rfc3986\Uri, Uri\UriComparisonMode and the exception
 * hierarchy (Uri\UriException, Uri\UriError, Uri\InvalidUriException).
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
		/* php raises the readonly Error and then the Exception over it, which
		 * takes the Error as its $previous */
		ph7_vm *pVm = pCtx->pVm;
		sxu32 nFenceIn = pVm->nThrowFence;
		ph7_class_instance *pExcIn = pVm->pFencedExc, *pPrev;
		sxi32 nBrcIn = pVm->nBoundaryRc;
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
	ph7_class *pClass;
	sxi32 rc;
	rc = PH7_InstallNativeEnum(&(*pVm),"Uri\\UriComparisonMode",0,aMode,SX_ARRAYSIZE(aMode),0,0);
	if( rc != SXRET_OK ){
		return rc;
	}
	rc = PH7_InstallNativeClasses(&(*pVm),aExc,SX_ARRAYSIZE(aExc));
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
		pClass->iFlags |= PH7_CLASS_CTOR_STATE;
	}
	return SXRET_OK;
}
#else
/* The tiny build has no Uri classes. */
PH7_PRIVATE sxi32 PH7_VmInstallUri(ph7_vm *pVm){ SXUNUSED(pVm); return SXRET_OK; }
#endif /* PH7_DISABLE_BUILTIN_FUNC */
