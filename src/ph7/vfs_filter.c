/**
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
#include <string.h>

#ifndef PH7_DISABLE_DISK_IO
/*
 * Section:
 *    Stream filters — php's stream_filter_* family and the chains it runs.
 * Status:
 *    Stable.
 *
 * A php stream carries two chains of filters: everything that comes off the
 * device is run through the READ chain before the script sees a byte of it, and
 * everything the script writes is run through the WRITE chain before the device
 * does. Neither is a byte-for-byte mapping — base64 makes four bytes out of
 * three and dechunk throws whole runs away — which is why a filtered read
 * cannot be served straight into the caller's buffer and why the chain speaks
 * in BRIGADES: a filter takes the buckets that arrived and appends what it made
 * to a second brigade, and what it ANSWERS says whether that output may go on
 * (PASS_ON), whether it needs more input before it can produce any (FEED_ME) or
 * whether the stream is finished (ERR_FATAL).
 *
 * Every chain call carries a FLAG saying which kind of call it is, and
 * FLUSH_CLOSE — the one a filter gets when the device hit its end, when the
 * handle is closed and when the filter is removed — is the only chance a
 * buffering filter has to emit the tail it is holding.
 */
/* --------------------------------------------------------------------------
 * Brigades.
 * -------------------------------------------------------------------------- */
PH7_PRIVATE phl_bucket * PH7_FilterBucketNew(ph7_vm *pVm,const void *pData,sxu32 nLen)
{
	phl_bucket *pBucket;
	if( pVm == 0 ){
		return 0;
	}
	pBucket = (phl_bucket *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(phl_bucket));
	if( pBucket == 0 ){
		return 0;
	}
	SyZero(pBucket,sizeof(phl_bucket));
	{
		static sxu32 nBucketSerial = 0;
		pBucket->nSerial = ++nBucketSerial;
	}
	SyBlobInit(&pBucket->sData,&pVm->sAllocator);
	if( nLen > 0 && pData != 0 ){
		if( SyBlobAppend(&pBucket->sData,pData,nLen) != SXRET_OK ){
			SyBlobRelease(&pBucket->sData);
			SyMemBackendFree(&pVm->sAllocator,pBucket);
			return 0;
		}
	}
	return pBucket;
}
PH7_PRIVATE void PH7_FilterBucketAppend(phl_brigade *pBrig,phl_bucket *pBucket)
{
	if( pBucket == 0 ){
		return;
	}
	pBucket->pNext = 0;
	if( pBrig->pTail ){
		pBrig->pTail->pNext = pBucket;
	}else{
		pBrig->pHead = pBucket;
	}
	pBrig->pTail = pBucket;
}
PH7_PRIVATE void PH7_FilterBucketFree(ph7_vm *pVm,phl_bucket *pBucket)
{
	if( pBucket == 0 ){
		return;
	}
	SyBlobRelease(&pBucket->sData);
	SyMemBackendFree(&pVm->sAllocator,pBucket);
}
/* Unlink and answer the first bucket of a brigade, or 0 when it is empty. */
PH7_PRIVATE phl_bucket * PH7_FilterBucketPop(phl_brigade *pBrig)
{
	phl_bucket *pBucket = pBrig->pHead;
	if( pBucket == 0 ){
		return 0;
	}
	pBrig->pHead = pBucket->pNext;
	if( pBrig->pHead == 0 ){
		pBrig->pTail = 0;
	}
	pBucket->pNext = 0;
	return pBucket;
}
PH7_PRIVATE void PH7_FilterBrigadeRelease(ph7_vm *pVm,phl_brigade *pBrig)
{
	phl_bucket *pBucket;
	while( (pBucket = PH7_FilterBucketPop(pBrig)) != 0 ){
		PH7_FilterBucketFree(pVm,pBucket);
	}
}
/* The stream_filter_register() registry, defined with the userland half at the
 * bottom of this file; the chain, the lookup and the create are needed by the
 * attach path above it. */
typedef struct phl_ufilter_reg phl_ufilter_reg;
struct phl_ufilter_reg
{
	SyBlob sName;              /* the filter name, wildcards included */
	SyBlob sClass;             /* the class that serves it */
	phl_ufilter_reg *pNext;
};

static phl_ufilter_reg * UserFilterFind(ph7_vm *pVm,const char *zName,int nName);
static phl_stream_filter * UserFilterCreate(ph7_vm *pVm,phl_ufilter_reg *pReg,
	const char *zName,int nName,ph7_value *pParams,ph7_value *pStream);
/* --------------------------------------------------------------------------
 * The built-in filters.
 * -------------------------------------------------------------------------- */
/* php's string.* trio: one byte in, one byte out, no state at all. */
#define PHL_STRF_ROT13   0
#define PHL_STRF_TOUPPER 1
#define PHL_STRF_TOLOWER 2
static int StringFilterRun(phl_stream_filter *pFilter,phl_brigade *pIn,phl_brigade *pOut,
	int iFlags,int iMode)
{
	phl_bucket *pBucket;
	SXUNUSED(iFlags);
	SXUNUSED(pFilter);
	while( (pBucket = PH7_FilterBucketPop(pIn)) != 0 ){
		unsigned char *zData = (unsigned char *)SyBlobData(&pBucket->sData);
		sxu32 n,nLen = SyBlobLength(&pBucket->sData);
		for( n = 0 ; n < nLen ; n++ ){
			int c = zData[n];
			if( iMode == PHL_STRF_TOUPPER ){
				if( c >= 'a' && c <= 'z' ){
					c -= 32;
				}
			}else if( iMode == PHL_STRF_TOLOWER ){
				if( c >= 'A' && c <= 'Z' ){
					c += 32;
				}
			}else{
				if( c >= 'a' && c <= 'z' ){
					c = 'a' + (c - 'a' + 13) % 26;
				}else if( c >= 'A' && c <= 'Z' ){
					c = 'A' + (c - 'A' + 13) % 26;
				}
			}
			zData[n] = (unsigned char)c;
		}
		PH7_FilterBucketAppend(pOut,pBucket);
	}
	return PHL_PSFS_PASS_ON;
}
static int Rot13Filter(phl_stream_filter *pF,phl_brigade *pIn,phl_brigade *pOut,int iFlags)
{
	return StringFilterRun(pF,pIn,pOut,iFlags,PHL_STRF_ROT13);
}
static int ToUpperFilter(phl_stream_filter *pF,phl_brigade *pIn,phl_brigade *pOut,int iFlags)
{
	return StringFilterRun(pF,pIn,pOut,iFlags,PHL_STRF_TOUPPER);
}
static int ToLowerFilter(phl_stream_filter *pF,phl_brigade *pIn,phl_brigade *pOut,int iFlags)
{
	return StringFilterRun(pF,pIn,pOut,iFlags,PHL_STRF_TOLOWER);
}
/* --------------------------------------------------------------------------
 * convert.* — the CODEC filters, and the shape they share.
 *
 * php registers ONE factory for the whole `convert.` prefix and picks the codec
 * from the rest of the name. All four are stateful across calls: a chunk
 * boundary can fall in the middle of a base64 group or of a `=XX` escape, so
 * what cannot be finished yet is carried to the next call and what is still
 * carried at the closing one is what the tail is made of.
 * -------------------------------------------------------------------------- */
#define PHL_CONV_B64_ENCODE 0
#define PHL_CONV_B64_DECODE 1
#define PHL_CONV_QP_ENCODE  2
#define PHL_CONV_QP_DECODE  3
typedef struct phl_conv_state phl_conv_state;
struct phl_conv_state
{
	int iKind;        /* PHL_CONV_* */
	int iLineLen;     /* `line-length`, 0 = never wrap */
	int iCol;         /* how much of the current output line is used */
	int bBinary;      /* quoted-printable's `binary`: space and tab encoded too */
	int bErr;         /* a byte sequence php refuses was seen */
	int bPadded;      /* base64-decode: the `=` arrived, the rest is ignored */
	int iMatch;       /* qp-encode: bytes of sBreak matched so far in the INPUT */
	SyBlob sBreak;    /* `line-break-chars` */
	int bBreakGiven;  /* qp-decode: `line-break-chars` was passed; without it the
	                   * decoder auto-detects \r\n, \r and \n soft breaks */
	/* qp-decode: php's own decoder registers, kept across calls as php keeps
	 * them -- a refusal included, which leaves them where the refused byte
	 * found them. */
	unsigned int iQpScan,iQpNext,iQpLbPtr,iQpLbCnt;
};
/* The `line-length`/`line-break-chars`/`binary` triple, read once. php refuses a
 * $params that is present and not an array — which an explicit NULL is, so
 * `stream_filter_append($h,'convert.base64-encode',STREAM_FILTER_READ,null)`
 * fails where omitting the argument works. */
static int ConvFilterCreate(phl_stream_filter *pFilter,ph7_value *pParams)
{
	phl_conv_state *pState;
	const char *zName = (const char *)SyBlobData(&pFilter->sName);
	int nName = (int)SyBlobLength(&pFilter->sName);
	int iKind;
	if( nName > 8 && SyMemcmp(zName,"convert.",8) == 0 ){
		const char *z = &zName[8];
		int n = nName - 8;
		if( n == (int)sizeof("base64-encode")-1 && SyMemcmp(z,"base64-encode",13) == 0 ){
			iKind = PHL_CONV_B64_ENCODE;
		}else if( n == (int)sizeof("base64-decode")-1 && SyMemcmp(z,"base64-decode",13) == 0 ){
			iKind = PHL_CONV_B64_DECODE;
		}else if( n == (int)sizeof("quoted-printable-encode")-1
		       && SyMemcmp(z,"quoted-printable-encode",23) == 0 ){
			iKind = PHL_CONV_QP_ENCODE;
		}else if( n == (int)sizeof("quoted-printable-decode")-1
		       && SyMemcmp(z,"quoted-printable-decode",23) == 0 ){
			iKind = PHL_CONV_QP_DECODE;
		}else{
			return -1; /* convert.<something this build has no codec for> */
		}
	}else{
		return -1;
	}
	if( pParams != 0 && !ph7_value_is_array(pParams) ){
		char zMsg[96];
		SyBufferFormat(zMsg,sizeof(zMsg),"Stream filter (%.*s): invalid filter parameter",
			nName,zName);
		PH7_VmThrowError(pFilter->pVm,pFilter->pVm->pCalleeName,PH7_CTX_WARNING,zMsg);
		return -1;
	}
	pState = (phl_conv_state *)SyMemBackendAlloc(&pFilter->pVm->sAllocator,sizeof(phl_conv_state));
	if( pState == 0 ){
		return -1;
	}
	SyZero(pState,sizeof(phl_conv_state));
	pState->iKind = iKind;
	SyBlobInit(&pState->sBreak,&pFilter->pVm->sAllocator);
	SyBlobAppend(&pState->sBreak,"\r\n",2); /* php's default */
	if( pParams ){
		ph7_value *pVal;
		/* $params is the script's own array: every read goes through a COPY, since
		 * ph7_value_to_xxx() would convert the entry in place and rewrite it. */
		pVal = ph7_array_fetch(pParams,"line-length",-1);
		if( pVal ){
			pState->iLineLen = (int)PH7_ValuePeekInt64(pVal);
		}
		pVal = ph7_array_fetch(pParams,"line-break-chars",-1);
		if( pVal ){
			ph7_value sTmp;
			int nLb;
			const char *zLb;
			PH7_MemObjInit(pFilter->pVm,&sTmp);
			zLb = ph7_value_to_string(PH7_ValuePeek(pVal,&sTmp),&nLb);
			SyBlobReset(&pState->sBreak);
			if( nLb > 0 ){
				SyBlobAppend(&pState->sBreak,zLb,(sxu32)nLb);
			}
			pState->bBreakGiven = 1;
			PH7_MemObjRelease(&sTmp);
		}
		pVal = ph7_array_fetch(pParams,"binary",-1);
		if( pVal ){
			pState->bBinary = PH7_ValuePeekBool(pVal);
		}
	}
	/* php's wrapping thresholds, which are not the same on the two encoders:
	 * base64 rounds the length DOWN to a whole group of four and wraps only at
	 * four or more, and quoted-printable wants room for a `=XX` escape plus its
	 * own soft-break `=` — so anything under four never wraps at all. */
	if( iKind == PHL_CONV_B64_ENCODE ){
		pState->iLineLen = (pState->iLineLen / 4) * 4;
	}
	if( pState->iLineLen < 4 ){
		pState->iLineLen = 0;
	}
	pFilter->pPriv = (void *)pState;
	return PH7_OK;
}
static void ConvFilterClose(phl_stream_filter *pFilter)
{
	phl_conv_state *pState = (phl_conv_state *)pFilter->pPriv;
	if( pState ){
		SyBlobRelease(&pState->sBreak);
		SyMemBackendFree(&pFilter->pVm->sAllocator,pState);
		pFilter->pPriv = 0;
	}
}
/* Emit one output byte, wrapping when the codec asked for a line length. */
static void ConvEmit(phl_conv_state *pState,SyBlob *pOut,int c,int bSoftBreak)
{
	if( pState->iLineLen > 0 && SyBlobLength(&pState->sBreak) > 0 ){
		int nRoom = bSoftBreak ? pState->iLineLen - 1 : pState->iLineLen;
		if( pState->iCol >= nRoom ){
			if( bSoftBreak ){
				char eq = '=';
				SyBlobAppend(pOut,&eq,1);
			}
			SyBlobAppend(pOut,SyBlobData(&pState->sBreak),SyBlobLength(&pState->sBreak));
			pState->iCol = 0;
		}
	}
	{
		char ch = (char)c;
		SyBlobAppend(pOut,&ch,1);
	}
	pState->iCol++;
}
static const char zB64Alpha[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
/* -1 for a byte base64 does not use; php SKIPS those rather than refusing. */
static int ConvB64Value(int c)
{
	const char *z = zB64Alpha;
	int i;
	for( i = 0 ; i < 64 ; i++ ){
		if( z[i] == c ){
			return i;
		}
	}
	return -1;
}
static void ConvB64EncodeBytes(phl_conv_state *pState,phl_stream_filter *pFilter,
	const unsigned char *zIn,sxu32 nIn,SyBlob *pOut,int bClosing)
{
	sxu32 i;
	for( i = 0 ; i < nIn ; i++ ){
		char b = (char)zIn[i];
		SyBlobAppend(&pFilter->sCarry,&b,1);
		if( SyBlobLength(&pFilter->sCarry) == 3 ){
			const unsigned char *z = (const unsigned char *)SyBlobData(&pFilter->sCarry);
			ConvEmit(pState,pOut,zB64Alpha[z[0]>>2],0);
			ConvEmit(pState,pOut,zB64Alpha[((z[0]&0x03)<<4)|(z[1]>>4)],0);
			ConvEmit(pState,pOut,zB64Alpha[((z[1]&0x0F)<<2)|(z[2]>>6)],0);
			ConvEmit(pState,pOut,zB64Alpha[z[2]&0x3F],0);
			SyBlobReset(&pFilter->sCarry);
		}
	}
	if( bClosing && SyBlobLength(&pFilter->sCarry) > 0 ){
		const unsigned char *z = (const unsigned char *)SyBlobData(&pFilter->sCarry);
		sxu32 n = SyBlobLength(&pFilter->sCarry);
		ConvEmit(pState,pOut,zB64Alpha[z[0]>>2],0);
		if( n == 1 ){
			ConvEmit(pState,pOut,zB64Alpha[(z[0]&0x03)<<4],0);
			ConvEmit(pState,pOut,'=',0);
		}else{
			ConvEmit(pState,pOut,zB64Alpha[((z[0]&0x03)<<4)|(z[1]>>4)],0);
			ConvEmit(pState,pOut,zB64Alpha[(z[1]&0x0F)<<2],0);
		}
		ConvEmit(pState,pOut,'=',0);
		SyBlobReset(&pFilter->sCarry);
	}
}
static void ConvB64DecodeTail(phl_stream_filter *pFilter,SyBlob *pOut);
static void ConvB64DecodeBytes(phl_conv_state *pState,phl_stream_filter *pFilter,
	const unsigned char *zIn,sxu32 nIn,SyBlob *pOut)
{
	sxu32 i;
	for( i = 0 ; i < nIn ; i++ ){
		int v;
		if( zIn[i] == '=' ){
			/* Padding. php refuses one that BEGINS a group — there is nothing for
			 * it to pad — and otherwise ends the stream. A second `=` is the rest
			 * of the same padding and never a new group. */
			if( pState->bPadded ){
				continue;
			}
			if( SyBlobLength(&pFilter->sCarry) == 0 ){
				pState->bErr = 1;
			}else{
				/* The padding CLOSES the group: what the carry holds is decoded
				 * now, not at the end of the stream — php hands those bytes to
				 * the reader before anything that follows can refuse. */
				ConvB64DecodeTail(pFilter,pOut);
			}
			pState->bPadded = 1;
			continue;
		}
		v = ConvB64Value(zIn[i]);
		if( pState->bPadded ){
			/* php ends the stream at the padding: another alphabet byte after it
			 * is an invalid sequence, not something to ignore. */
			if( v >= 0 ){
				pState->bErr = 1;
			}
			continue;
		}
		if( v < 0 ){
			continue; /* php SKIPS a byte outside the alphabet */
		}
		{
			char b = (char)v;
			SyBlobAppend(&pFilter->sCarry,&b,1);
		}
		if( SyBlobLength(&pFilter->sCarry) == 4 ){
			const unsigned char *z = (const unsigned char *)SyBlobData(&pFilter->sCarry);
			char zOut[3];
			zOut[0] = (char)((z[0]<<2)|(z[1]>>4));
			zOut[1] = (char)((z[1]<<4)|(z[2]>>2));
			zOut[2] = (char)((z[2]<<6)|z[3]);
			SyBlobAppend(pOut,zOut,3);
			SyBlobReset(&pFilter->sCarry);
		}
	}
}
/* What is left in the carry when the padding (or the stream) arrived. */
static void ConvB64DecodeTail(phl_stream_filter *pFilter,SyBlob *pOut)
{
	const unsigned char *z = (const unsigned char *)SyBlobData(&pFilter->sCarry);
	sxu32 n = SyBlobLength(&pFilter->sCarry);
	char zOut[2];
	if( n >= 2 ){
		zOut[0] = (char)((z[0]<<2)|(z[1]>>4));
		if( n >= 3 ){
			zOut[1] = (char)((z[1]<<4)|(z[2]>>2));
			SyBlobAppend(pOut,zOut,2);
		}else{
			SyBlobAppend(pOut,zOut,1);
		}
	}
	SyBlobReset(&pFilter->sCarry);
}
/* php's printable set: everything but a byte that has to be escaped. Space and
 * tab are literal in TEXT mode and escaped in binary mode; the line break the
 * input carries is always escaped, since the only breaks php's encoder writes
 * are the SOFT ones it makes itself. */
static int ConvQpLiteral(phl_conv_state *pState,int c)
{
	if( c == '=' ){
		return 0;
	}
	if( c == ' ' || c == '\t' ){
		return !pState->bBinary;
	}
	return c >= 33 && c <= 126;
}
static void ConvQpEncodeOne(phl_conv_state *pState,int c,SyBlob *pOut);
/*
 * php only looks for lines once a line LENGTH is set: with no wrapping there
 * are no lines, so the configured break is not recognised in the input and a
 * space is just a space. With wrapping on, two more rules appear, and they do
 * NOT see the same distance.
 *
 * The input's own line break is a HARD one — written through untouched and
 * starting the column over — and php remembers a partial match ACROSS calls, so
 * a break split by a chunk boundary is still one.
 *
 * WHITESPACE is decided with what this call holds and nothing more: a space or
 * tab may be written literally only when the next byte is a non-whitespace one
 * with two more bytes behind it, because trailing whitespace is exactly what
 * quoted-printable must escape and php cannot see past the buffer it was given.
 * That is why the same input encodes DIFFERENTLY under a small chunk size —
 * `stream_set_chunk_size($h,1)` escapes every space — and matching php means
 * looking exactly as far as php does.
 */
static void ConvQpEncodeBytes(phl_conv_state *pState,const unsigned char *zIn,sxu32 nIn,SyBlob *pOut)
{
	const unsigned char *zBreak = (const unsigned char *)SyBlobData(&pState->sBreak);
	int nBreak = (int)SyBlobLength(&pState->sBreak);
	/* BINARY mode has no lines at all: every byte that is not printable is
	 * escaped, the input's own line ending included. */
	int bLines = pState->iLineLen > 0 && nBreak > 0 && !pState->bBinary;
	sxu32 i;
	for( i = 0 ; i < nIn ; i++ ){
		int c = zIn[i];
		if( bLines ){
			if( c == zBreak[pState->iMatch] ){
				pState->iMatch++;
				if( pState->iMatch >= nBreak ){
					SyBlobAppend(pOut,zBreak,(sxu32)nBreak);
					pState->iCol = 0;
					pState->iMatch = 0;
				}
				continue;
			}
			if( pState->iMatch > 0 ){
				int k,nMatched = pState->iMatch;
				pState->iMatch = 0;
				for( k = 0 ; k < nMatched ; k++ ){
					ConvQpEncodeOne(pState,zBreak[k],pOut);
				}
				if( c == zBreak[0] ){
					pState->iMatch = 1;
					continue;
				}
			}
			if( c == ' ' || c == '\t' ){
				/* …and the whitespace that ENDS a line is the whole point of the
				 * escape, so a space right before the break is never literal. */
				int bLiteral = (i + 2 < nIn) && zIn[i+1] != ' ' && zIn[i+1] != '\t'
					&& zIn[i+1] != zBreak[0];
				if( bLiteral ){
					ConvEmit(pState,pOut,c,1);
				}else{
					pState->bBinary = 1;   /* escape it, just this once */
					ConvQpEncodeOne(pState,c,pOut);
					pState->bBinary = 0;
				}
				continue;
			}
		}
		ConvQpEncodeOne(pState,c,pOut);
	}
}
static void ConvQpEncodeOne(phl_conv_state *pState,int c,SyBlob *pOut)
{
	static const char zHex[] = "0123456789ABCDEF";
	{
		if( ConvQpLiteral(pState,c) ){
			ConvEmit(pState,pOut,c,1);
		}else{
			/* A three-byte escape is never split across a soft break. */
			if( pState->iLineLen > 0 && SyBlobLength(&pState->sBreak) > 0
			 && pState->iCol + 3 > pState->iLineLen - 1 ){
				char eq = '=';
				SyBlobAppend(pOut,&eq,1);
				SyBlobAppend(pOut,SyBlobData(&pState->sBreak),SyBlobLength(&pState->sBreak));
				pState->iCol = 0;
			}
			ConvEmit(pState,pOut,'=',0);
			ConvEmit(pState,pOut,zHex[(c>>4)&0x0F],0);
			ConvEmit(pState,pOut,zHex[c&0x0F],0);
		}
	}
}
static int ConvHexValue(int c)
{
	if( c >= '0' && c <= '9' ){
		return c - '0';
	}
	if( c >= 'A' && c <= 'F' ){
		return c - 'A' + 10;
	}
	if( c >= 'a' && c <= 'f' ){
		return c - 'a' + 10;
	}
	return -1;
}
/*
 * php's quoted-printable decoder (php_conv_qprint_decode_convert), state for
 * state, because its answers are the contract: a `=` followed by space or tab
 * is transport padding that must reach a line break, the line break is
 * auto-detected (\r\n, \r or \n) unless `line-break-chars` names one, and a
 * break that only STARTS to match is given back literally. Answers 1 for php's
 * invalid byte sequence; the registers then stay where the refused byte found
 * them, and the rest of the input is dropped.
 */
static int ConvQpDecodeBytes(phl_conv_state *pState,const unsigned char *zIn,sxu32 nIn,SyBlob *pOut)
{
	const unsigned char *zLb = pState->bBreakGiven ? (const unsigned char *)SyBlobData(&pState->sBreak) : 0;
	unsigned int nLb = pState->bBreakGiven ? (unsigned int)SyBlobLength(&pState->sBreak) : 0;
	unsigned int iScan = pState->iQpScan, iNext = pState->iQpNext;
	unsigned int iLbPtr = pState->iQpLbPtr, iLbCnt = pState->iQpLbCnt;
	sxu32 i = 0;
	int rc = 0;
	char ch;
	for(;;){
		switch( iScan ){
		case 0:
			if( i >= nIn ){
				goto out;
			}
			if( zIn[i] == '=' ){
				iScan = 1;
			}else{
				ch = (char)zIn[i];
				SyBlobAppend(pOut,&ch,1);
			}
			i++;
			break;
		case 1:
			if( i >= nIn ){
				goto out;
			}
			if( zIn[i] == ' ' || zIn[i] == '\t' ){
				iScan = 4;
				i++;
				break;
			}else if( zLb == 0 && iLbCnt == 0 && zIn[i] == '\r' ){
				iLbCnt++;
				iScan = 5;
				i++;
				break;
			}else if( zLb == 0 && iLbCnt == 0 && zIn[i] == '\n' ){
				iLbCnt = iLbPtr = 0;
				iScan = 0;
				i++;
				break;
			}else if( iLbCnt < nLb && zIn[i] == zLb[iLbCnt] ){
				iLbCnt++;
				iScan = 5;
				i++;
				break;
			}
			/* FALLTHRU */
		case 2:
			if( i >= nIn ){
				goto out;
			}
			if( !SyisHex(zIn[i]) ){
				rc = 1;
				goto out;
			}
			iNext = (iNext << 4) | (unsigned int)ConvHexValue(zIn[i]);
			iScan++;
			i++;
			if( iScan != 3 ){
				break;
			}
			/* FALLTHRU */
		case 3:
			ch = (char)iNext;
			SyBlobAppend(pOut,&ch,1);
			iScan = 0;
			break;
		case 4:
			if( i >= nIn ){
				goto out;
			}
			if( iLbCnt < nLb && zIn[i] == zLb[iLbCnt] ){
				iLbCnt++;
				iScan = 5;
			}else if( zIn[i] != '\t' && zIn[i] != ' ' ){
				rc = 1;
				goto out;
			}
			i++;
			break;
		case 5:
			if( i >= nIn ){
				goto out;
			}
			if( zLb == 0 && iLbCnt == 1 && zIn[i] == '\n' ){
				iLbCnt = iLbPtr = 0;
				iScan = 0;
				i++;
			}else if( zLb == 0 && iLbCnt > 0 ){
				iLbCnt = iLbPtr = 0;
				iScan = 0;
			}else if( iLbCnt >= nLb ){
				iLbCnt = iLbPtr = 0;
				iScan = 0;
			}else if( zIn[i] == zLb[iLbCnt] ){
				iLbCnt++;
				i++;
			}else{
				iScan = 6;
			}
			break;
		default: /* 6: a break that only started to match goes out literally */
			if( iLbPtr < iLbCnt ){
				ch = (char)zLb[iLbPtr++];
				SyBlobAppend(pOut,&ch,1);
			}else{
				iScan = 0;
				iLbCnt = iLbPtr = 0;
			}
			break;
		}
	}
out:
	pState->iQpScan = iScan;
	pState->iQpNext = iNext;
	pState->iQpLbPtr = iLbPtr;
	pState->iQpLbCnt = iLbCnt;
	return rc;
}
static int ConvFilter(phl_stream_filter *pFilter,phl_brigade *pIn,phl_brigade *pOut,int iFlags)
{
	phl_conv_state *pState = (phl_conv_state *)pFilter->pPriv;
	int bClosing = (iFlags & PHL_PSFS_FLAG_FLUSH_CLOSE) != 0;
	phl_bucket *pBucket;
	SyBlob sOut;
	if( pState == 0 ){
		return PHL_PSFS_ERR_FATAL;
	}
	SyBlobInit(&sOut,&pFilter->pVm->sAllocator);
	while( (pBucket = PH7_FilterBucketPop(pIn)) != 0 ){
		const unsigned char *z = (const unsigned char *)SyBlobData(&pBucket->sData);
		sxu32 n = SyBlobLength(&pBucket->sData);
		switch( pState->iKind ){
		case PHL_CONV_B64_ENCODE: ConvB64EncodeBytes(pState,pFilter,z,n,&sOut,0); break;
		case PHL_CONV_B64_DECODE: ConvB64DecodeBytes(pState,pFilter,z,n,&sOut); break;
		case PHL_CONV_QP_ENCODE:  ConvQpEncodeBytes(pState,z,n,&sOut); break;
		default:
			if( ConvQpDecodeBytes(pState,z,n,&sOut) ){
				pState->bErr = 1;
			}
			break;
		}
		PH7_FilterBucketFree(pFilter->pVm,pBucket);
	}
	if( bClosing ){
		switch( pState->iKind ){
		case PHL_CONV_B64_ENCODE: ConvB64EncodeBytes(pState,pFilter,0,0,&sOut,1); break;
		case PHL_CONV_B64_DECODE: ConvB64DecodeTail(pFilter,&sOut); break;
		default:
			/* A dangling `=` at the end of a quoted-printable stream is dropped,
			 * and an unfinished base64 group has already been handled above. */
			SyBlobReset(&pFilter->sCarry);
			break;
		}
	}
	if( pState->bErr ){
		char zMsg[96];
		SyBufferFormat(zMsg,sizeof(zMsg),"Stream filter (%.*s): invalid byte sequence",
			(int)SyBlobLength(&pFilter->sName),(const char *)SyBlobData(&pFilter->sName));
		/* php names the READER in this warning — it is raised from inside the
		 * read, not from the call that attached the filter. */
		PH7_VmThrowError(pFilter->pVm,pFilter->pVm->pCalleeName,PH7_CTX_WARNING,zMsg);
		/* Reported for the bytes that carried it, once: php's converter keeps
		 * no memory of the refusal, so a later call -- the flush
		 * stream_filter_remove() asks for -- answers for its own input. */
		pState->bErr = 0;
		SyBlobRelease(&sOut);
		return PHL_PSFS_ERR_FATAL;
	}
	if( SyBlobLength(&sOut) > 0 ){
		PH7_FilterBucketAppend(pOut,
			PH7_FilterBucketNew(pFilter->pVm,SyBlobData(&sOut),SyBlobLength(&sOut)));
	}
	SyBlobRelease(&sOut);
	return PHL_PSFS_PASS_ON;
}
/* --------------------------------------------------------------------------
 * dechunk — HTTP's chunked transfer encoding, taken apart.
 *
 * php's own decoder (php_dechunk), state for state, because its forgiveness is
 * the contract: a body whose first byte is not a hex digit, or whose chunk
 * does not end in a line break, is passed through unchanged from there on; an
 * extension after the size is skipped; a size that would overflow size_t
 * stops the parse the same way; and a lone \r or \n is accepted where \r\n
 * belongs. It works bucket by bucket, in place, emitting body bytes as soon as
 * they arrive, so nothing waits for a whole line.
 * -------------------------------------------------------------------------- */
#define PHL_CHUNK_SIZE_START 0
#define PHL_CHUNK_SIZE       1
#define PHL_CHUNK_SIZE_EXT   2
#define PHL_CHUNK_SIZE_CR    3
#define PHL_CHUNK_SIZE_LF    4
#define PHL_CHUNK_BODY       5
#define PHL_CHUNK_BODY_CR    6
#define PHL_CHUNK_BODY_LF    7
#define PHL_CHUNK_TRAILER    8
#define PHL_CHUNK_ERROR      9
typedef struct phl_dechunk_state phl_dechunk_state;
struct phl_dechunk_state
{
	int iState;
	size_t nChunk;
};
static int DechunkCreate(phl_stream_filter *pFilter,ph7_value *pParams)
{
	phl_dechunk_state *pState;
	SXUNUSED(pParams);
	pState = (phl_dechunk_state *)SyMemBackendAlloc(&pFilter->pVm->sAllocator,
		sizeof(phl_dechunk_state));
	if( pState == 0 ){
		return -1;
	}
	SyZero(pState,sizeof(phl_dechunk_state));
	pFilter->pPriv = (void *)pState;
	return PH7_OK;
}
static void DechunkClose(phl_stream_filter *pFilter)
{
	if( pFilter->pPriv ){
		SyMemBackendFree(&pFilter->pVm->sAllocator,pFilter->pPriv);
		pFilter->pPriv = 0;
	}
}
/* Decode one bucket's bytes in place; answers how many are left at the front. */
static size_t DechunkRun(phl_dechunk_state *pState,char *zBuf,size_t nLen)
{
	char *p = zBuf;
	char *zEnd = p + nLen;
	char *zOut = zBuf;
	size_t nOut = 0;
	while( p < zEnd ){
		switch( pState->iState ){
		case PHL_CHUNK_SIZE_START:
			pState->nChunk = 0;
			/* FALLTHRU */
		case PHL_CHUNK_SIZE:
			while( p < zEnd ){
				size_t iDigit;
				if( *p >= '0' && *p <= '9' ){
					iDigit = (size_t)(*p - '0');
				}else if( *p >= 'A' && *p <= 'F' ){
					iDigit = (size_t)(*p - 'A' + 10);
				}else if( *p >= 'a' && *p <= 'f' ){
					iDigit = (size_t)(*p - 'a' + 10);
				}else if( pState->iState == PHL_CHUNK_SIZE_START ){
					pState->iState = PHL_CHUNK_ERROR;
					break;
				}else{
					pState->iState = PHL_CHUNK_SIZE_EXT;
					break;
				}
				if( pState->nChunk > ((size_t)-1) / 16 ){
					pState->iState = PHL_CHUNK_ERROR;
					break;
				}
				pState->nChunk = pState->nChunk * 16 + iDigit;
				pState->iState = PHL_CHUNK_SIZE;
				p++;
			}
			if( pState->iState == PHL_CHUNK_ERROR ){
				continue;
			}else if( p == zEnd ){
				return nOut;
			}
			/* FALLTHRU */
		case PHL_CHUNK_SIZE_EXT:
			while( p < zEnd && *p != '\r' && *p != '\n' ){
				p++;
			}
			if( p == zEnd ){
				return nOut;
			}
			/* FALLTHRU */
		case PHL_CHUNK_SIZE_CR:
			if( *p == '\r' ){
				p++;
				if( p == zEnd ){
					pState->iState = PHL_CHUNK_SIZE_LF;
					return nOut;
				}
			}
			/* FALLTHRU */
		case PHL_CHUNK_SIZE_LF:
			if( *p == '\n' ){
				p++;
				if( pState->nChunk == 0 ){
					pState->iState = PHL_CHUNK_TRAILER;
					continue;
				}else if( p == zEnd ){
					pState->iState = PHL_CHUNK_BODY;
					return nOut;
				}
			}else{
				pState->iState = PHL_CHUNK_ERROR;
				continue;
			}
			/* FALLTHRU */
		case PHL_CHUNK_BODY:
			if( (size_t)(zEnd - p) >= pState->nChunk ){
				if( p != zOut ){
					memmove(zOut,p,pState->nChunk);
				}
				zOut += pState->nChunk;
				nOut += pState->nChunk;
				p += pState->nChunk;
				if( p == zEnd ){
					pState->iState = PHL_CHUNK_BODY_CR;
					return nOut;
				}
			}else{
				if( p != zOut ){
					memmove(zOut,p,(size_t)(zEnd - p));
				}
				pState->nChunk -= (size_t)(zEnd - p);
				pState->iState = PHL_CHUNK_BODY;
				nOut += (size_t)(zEnd - p);
				return nOut;
			}
			/* FALLTHRU */
		case PHL_CHUNK_BODY_CR:
			if( *p == '\r' ){
				p++;
				if( p == zEnd ){
					pState->iState = PHL_CHUNK_BODY_LF;
					return nOut;
				}
			}
			/* FALLTHRU */
		case PHL_CHUNK_BODY_LF:
			if( *p == '\n' ){
				p++;
				pState->iState = PHL_CHUNK_SIZE_START;
			}else{
				pState->iState = PHL_CHUNK_ERROR;
			}
			continue;
		case PHL_CHUNK_TRAILER:
			p = zEnd; /* the trailer is ignored */
			continue;
		default: /* PHL_CHUNK_ERROR: the rest passes through as it is */
			if( p != zOut ){
				memmove(zOut,p,(size_t)(zEnd - p));
			}
			nOut += (size_t)(zEnd - p);
			return nOut;
		}
	}
	return nOut;
}
static int DechunkFilter(phl_stream_filter *pFilter,phl_brigade *pIn,phl_brigade *pOut,int iFlags)
{
	phl_dechunk_state *pState = (phl_dechunk_state *)pFilter->pPriv;
	phl_bucket *pBucket;
	SXUNUSED(iFlags);
	if( pState == 0 ){
		return PHL_PSFS_ERR_FATAL;
	}
	/* One bucket out for every bucket in, as php's does -- an emptied one too. */
	while( (pBucket = PH7_FilterBucketPop(pIn)) != 0 ){
		SyBlob sWork;
		size_t nKeep = 0;
		phl_bucket *pNew;
		SyBlobInit(&sWork,&pFilter->pVm->sAllocator);
		if( SyBlobLength(&pBucket->sData) > 0 ){
			SyBlobAppend(&sWork,SyBlobData(&pBucket->sData),SyBlobLength(&pBucket->sData));
			nKeep = DechunkRun(pState,(char *)SyBlobData(&sWork),(size_t)SyBlobLength(&sWork));
		}
		PH7_FilterBucketFree(pFilter->pVm,pBucket);
		pNew = PH7_FilterBucketNew(pFilter->pVm,SyBlobData(&sWork),(sxu32)nKeep);
		SyBlobRelease(&sWork);
		if( pNew == 0 ){
			return PHL_PSFS_ERR_FATAL;
		}
		PH7_FilterBucketAppend(pOut,pNew);
	}
	return PHL_PSFS_PASS_ON;
}
/*
 * The registry, in php's own registration order — which is the order
 * stream_get_filters() answers in. A name ending in `.*` is a FACTORY: php
 * registers `convert.*` once and lets it answer for every convert.<something>,
 * which is why the lookup below falls back to progressively shorter wildcards.
 *
 * php's own list carries one more this build has no engine for —
 * `convert.iconv.*` — and one it has no explicable behaviour for: `consumed`
 * passes every byte through (a userland filter placed after it receives them
 * all) and yet php answers "" to `fgets()`, to `fread($h,100)` and to
 * `stream_get_contents()` while answering `fread($h,3)` correctly. It exists
 * for php://input's own bookkeeping; a name whose answer depends on WHICH
 * reader asked is not one to reproduce, so it is left out rather than guessed.
 */
static const phl_filter_ops aBuiltinFilters[] = {
#ifdef PH7_ENABLE_ZLIB
	/* php registers this one FIRST, which is where stream_get_filters() lists
	 * it. Its body is ext/zlib's own (builtin_zlib.c). */
	{ "zlib.*",         PH7_ZlibFilterCreate, PH7_ZlibFilterRun, PH7_ZlibFilterClose },
#endif
	{ "string.rot13",   0, Rot13Filter,   0 },
	{ "string.toupper", 0, ToUpperFilter, 0 },
	{ "string.tolower", 0, ToLowerFilter, 0 },
	{ "convert.*",      ConvFilterCreate, ConvFilter, ConvFilterClose },
	{ "dechunk",        DechunkCreate,    DechunkFilter, DechunkClose },
};
/*
 * Locate the ops behind a filter NAME. php tries the exact name first, then
 * replaces everything after each trailing `.` with `*` and tries again, so
 * `convert.iconv.utf-8/utf-16` finds `convert.iconv.*` and then `convert.*`.
 * The comparison is case SENSITIVE: php answers `Unable to locate filter` for
 * `STRING.ROT13`.
 */
static const phl_filter_ops * FilterFindOpsExact(const char *zName,int nName)
{
	sxu32 n;
	for( n = 0 ; n < SX_ARRAYSIZE(aBuiltinFilters) ; ++n ){
		const char *zCur = aBuiltinFilters[n].zName;
		if( (int)SyStrlen(zCur) == nName && SyMemcmp(zCur,zName,(sxu32)nName) == 0 ){
			return &aBuiltinFilters[n];
		}
	}
	return 0;
}
static const phl_filter_ops * FilterFindOps(const char *zName,int nName)
{
	char zWild[128];
	sxu32 n;
	int nTry;
	for( n = 0 ; n < SX_ARRAYSIZE(aBuiltinFilters) ; ++n ){
		const char *zCur = aBuiltinFilters[n].zName;
		if( (int)SyStrlen(zCur) == nName && SyMemcmp(zCur,zName,(sxu32)nName) == 0 ){
			return &aBuiltinFilters[n];
		}
	}
	nTry = nName;
	for(;;){
		/* Strip back to (and including) the last period still inside the prefix. */
		while( nTry > 0 && zName[nTry-1] != '.' ){
			nTry--;
		}
		if( nTry < 1 ){
			break;
		}
		if( nTry + 1 < (int)sizeof(zWild) ){
			SyMemcpy(zName,zWild,(sxu32)nTry);
			zWild[nTry] = '*';
			for( n = 0 ; n < SX_ARRAYSIZE(aBuiltinFilters) ; ++n ){
				const char *zCur = aBuiltinFilters[n].zName;
				if( (int)SyStrlen(zCur) == nTry + 1 && SyMemcmp(zCur,zWild,(sxu32)(nTry+1)) == 0 ){
					return &aBuiltinFilters[n];
				}
			}
		}
		nTry--; /* step past the period we just matched on */
	}
	return 0;
}
/* --------------------------------------------------------------------------
 * Filter instances.
 * -------------------------------------------------------------------------- */
PH7_PRIVATE phl_stream_filter * PH7_StreamFilterFromValue(ph7_value *pVal)
{
	phl_stream_filter *pFilter;
	if( pVal == 0 || !ph7_value_is_resource(pVal) ){
		return 0;
	}
	pFilter = (phl_stream_filter *)ph7_value_to_resource(pVal);
	if( pFilter == 0 || pFilter->base.iMagic != STREAM_FILTER_MAGIC ){
		return 0;
	}
	return pFilter;
}
/* Allocate one filter, chained on the VM registry so it goes back at reset. */
static phl_stream_filter * FilterNew(ph7_vm *pVm,const phl_filter_ops *pOps,
	const char *zName,int nName)
{
	phl_stream_filter *pFilter;
	pFilter = (phl_stream_filter *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(phl_stream_filter));
	if( pFilter == 0 ){
		return 0;
	}
	SyZero(pFilter,sizeof(phl_stream_filter));
	pFilter->base.iHead = IO_PRIVATE_HEAD_MAGIC;
	pFilter->base.iMagic = STREAM_FILTER_MAGIC;
	/* The two brigade handles are part of this allocation, so a value naming one
	 * of them keeps the whole filter alive; they are counted from here rather
	 * than from the call that hands them out. */
	pFilter->sIn.base.iHead = IO_PRIVATE_HEAD_MAGIC;
	pFilter->sOut.base.iHead = IO_PRIVATE_HEAD_MAGIC;
	pFilter->sIn.pOwner = pFilter;
	pFilter->sOut.pOwner = pFilter;
	pFilter->pVm = pVm;
	pFilter->pOps = pOps;
	SyBlobInit(&pFilter->sName,&pVm->sAllocator);
	SyBlobInit(&pFilter->sCarry,&pVm->sAllocator);
	if( nName > 0 ){
		SyBlobAppend(&pFilter->sName,zName,(sxu32)nName);
	}
	pFilter->pRegNext = (phl_stream_filter *)pVm->pStreamFilter;
	pVm->pStreamFilter = (void *)pFilter;
	return pFilter;
}
/*
 * Release one filter's own resources. The instance itself stays allocated while
 * a ph7_value still names it — a probe of that value has to stay in bounds — so
 * the magic becomes the CLOSED one, which is what makes `is_resource($f)` false
 * after stream_filter_remove() exactly as php reports it. Once the last value
 * lets go, FilterMaybeFree() hands the memory back.
 */
static void FilterDispose(phl_stream_filter *pFilter)
{
	if( pFilter->pOps && pFilter->pOps->xClose ){
		pFilter->pOps->xClose(pFilter);
	}
	SyBlobRelease(&pFilter->sCarry);
	pFilter->pDev = 0;
	pFilter->pNext = 0;
	pFilter->base.iMagic = STREAM_FILTER_CLOSED_MAGIC;
}
/*
 * A disposed filter's memory goes back the moment nothing can still reach it:
 * it has left the chain that owned it, no value names its own handle, and no
 * value names either brigade handle living inside the same allocation. php has
 * no separate step here — its filter resource is refcounted and the last holder
 * frees it — where this engine used to park every removed filter on the VM
 * registry until reset, so a loop of append/remove pairs grew without bound.
 */
static void FilterMaybeFree(phl_stream_filter *pFilter)
{
	phl_stream_filter **ppSlot;
	ph7_vm *pVm = pFilter->pVm;
	if( pFilter->base.iMagic != STREAM_FILTER_CLOSED_MAGIC || pFilter->pDev != 0 ){
		/* Still live, or still on a chain: the chain is an owner of its own. */
		return;
	}
	if( pFilter->base.nValRef > 0
	 || pFilter->sIn.base.nValRef > 0 || pFilter->sOut.base.nValRef > 0 ){
		return;
	}
	/* Off the registry first: the reset walk must never meet a freed link. */
	for( ppSlot = (phl_stream_filter **)&pVm->pStreamFilter ; *ppSlot ;
	     ppSlot = &(*ppSlot)->pRegNext ){
		if( *ppSlot == pFilter ){
			*ppSlot = pFilter->pRegNext;
			break;
		}
	}
	SyBlobRelease(&pFilter->sName);
	/* Its number goes with it: the allocator may hand this address to the next
	 * filter, which is a new resource. */
	PH7_VmResourceForget(pVm,(void *)pFilter);
	PH7_VmResourceForget(pVm,(void *)&pFilter->sIn);
	PH7_VmResourceForget(pVm,(void *)&pFilter->sOut);
	pFilter->base.iHead = 0;
	pFilter->base.iMagic = 0;
	pFilter->sIn.base.iHead = pFilter->sOut.base.iHead = 0;
	pFilter->sIn.base.iMagic = pFilter->sOut.base.iMagic = 0;
	SyMemBackendFree(&pVm->sAllocator,pFilter);
}
/*
 * The value doors call in here through PH7_StreamValueUnref() when the last
 * ph7_value naming a filter -- or one of its brigade handles -- goes away.
 */
PH7_PRIVATE void PH7_StreamFilterValueGone(void *pResource)
{
	io_private *pHead = (io_private *)pResource;
	if( pHead->iMagic == STREAM_BRIGADE_MAGIC ){
		phl_brigade_res *pRes = (phl_brigade_res *)pHead;
		if( pRes->pOwner ){
			FilterMaybeFree(pRes->pOwner);
		}
		return;
	}
	FilterMaybeFree((phl_stream_filter *)pHead);
}
/* --------------------------------------------------------------------------
 * Running a chain.
 * -------------------------------------------------------------------------- */
/* One filter's turn. Built-in ops run their routine; the userland half hooks in
 * here when it lands. */
static int UserFilterRun(phl_stream_filter *pFilter,phl_brigade *pIn,phl_brigade *pOut,int iFlags);
static int FilterInvoke(phl_stream_filter *pFilter,phl_brigade *pIn,phl_brigade *pOut,int iFlags)
{
	if( pFilter->pOps == 0 || pFilter->pOps->xFilter == 0 ){
		return PHL_PSFS_ERR_FATAL;
	}
	if( (iFlags & PHL_PSFS_FLAG_FLUSH_CLOSE) && pFilter->pOps->xFilter != UserFilterRun ){
		if( pFilter->bClosed ){
			/* A built-in codec gets exactly ONE closing call: the device's end
			 * already made it, and running its tail a second time (a
			 * stream_filter_remove() after the last read, say) would emit that
			 * tail twice. Whatever arrives now simply passes through. A USER
			 * filter is php's to ask again -- every flush calls it -- and its
			 * own to answer. */
			phl_bucket *pBucket;
			while( (pBucket = PH7_FilterBucketPop(pIn)) != 0 ){
				PH7_FilterBucketAppend(pOut,pBucket);
			}
			return PHL_PSFS_PASS_ON;
		}
		pFilter->bClosed = 1;
	}
	{
		int rc = pFilter->pOps->xFilter(pFilter,pIn,pOut,iFlags);
		if( rc == PHL_PSFS_ERR_FATAL ){
			/* Marked, not skipped: php runs a filter that has already refused
			 * once again on the next write and reports the refusal again — what
			 * it does NOT do is run it a last time at close. */
			pFilter->bDead = 1;
		}
		return rc;
	}
}
/*
 * iFlags describes the call for the HEAD of the chain and iRestFlags for
 * everything behind it, because the two are not always the same: the device's
 * end of file closes every filter on the stream, but flushing ONE filter — what
 * stream_filter_remove() does — closes only that one and hands its tail to the
 * others as ordinary data. Closing them too would make a codec below emit its
 * own tail early: removing an upstream `string.toupper` from a chain ending in
 * `convert.base64-encode` padded the base64 there and then, where php leaves it
 * mid-group.
 */
PH7_PRIVATE int PH7_FilterChainProcess(phl_stream_filter *pHead,
	const void *pData,sxu32 nLen,int iFlags,int iRestFlags,SyBlob *pOut,int *pbUnread)
{
	ph7_vm *pVm = pHead->pVm;
	phl_brigade sA,sB;
	phl_brigade *pIn,*pOutBrig,*pSwap;
	phl_stream_filter *pFilter;
	phl_bucket *pBucket;
	int iStatus = PHL_PSFS_PASS_ON;
	SyZero(&sA,sizeof(sA));
	SyZero(&sB,sizeof(sB));
	if( nLen > 0 ){
		pBucket = PH7_FilterBucketNew(pVm,pData,nLen);
		if( pBucket == 0 ){
			return PHL_PSFS_ERR_FATAL;
		}
		PH7_FilterBucketAppend(&sA,pBucket);
	}
	pIn = &sA;
	pOutBrig = &sB;
	for( pFilter = pHead ; pFilter ; pFilter = pFilter->pNext ){
		iStatus = FilterInvoke(pFilter,pIn,pOutBrig,pFilter == pHead ? iFlags : iRestFlags);
		if( iStatus != PHL_PSFS_PASS_ON ){
			break;
		}
		/* Whatever the filter left behind is dropped: php warns about it from
		 * the reader ("Unprocessed filter buckets remaining on input brigade")
		 * and hands the read back as a failure, which is the ERR_FATAL path. */
		PH7_FilterBrigadeRelease(pVm,pIn);
		/* This filter's output is the next one's input. */
		pSwap = pIn;
		pIn = pOutBrig;
		pOutBrig = pSwap;
	}
	if( iStatus != PHL_PSFS_PASS_ON && pIn->pHead != 0 ){
		/* A filter that gave up on its input without taking it: php says so and
		 * the READ answers FALSE rather than an end of file. A filter that
		 * consumed everything and then refused is the quiet shape. */
		if( pbUnread ){
			*pbUnread = 1;
		}
		PH7_VmThrowError(pVm,pVm->pCalleeName,PH7_CTX_WARNING,
			"Unprocessed filter buckets remaining on input brigade");
	}
	if( iStatus == PHL_PSFS_PASS_ON && pOut ){
		while( (pBucket = PH7_FilterBucketPop(pIn)) != 0 ){
			if( SyBlobLength(&pBucket->sData) > 0 ){
				SyBlobAppend(pOut,SyBlobData(&pBucket->sData),SyBlobLength(&pBucket->sData));
			}
			PH7_FilterBucketFree(pVm,pBucket);
		}
	}
	PH7_FilterBrigadeRelease(pVm,&sA);
	PH7_FilterBrigadeRelease(pVm,&sB);
	return iStatus;
}
/* --------------------------------------------------------------------------
 * Attaching, removing and releasing.
 * -------------------------------------------------------------------------- */
/* The chain head slot of a handle for one direction. */
static phl_stream_filter ** FilterChainSlot(io_private *pDev,int iChain)
{
	if( iChain == PHL_STREAM_FILTER_WRITE ){
		return (phl_stream_filter **)&pDev->pWriteFilters;
	}
	return (phl_stream_filter **)&pDev->pReadFilters;
}
/* Unlink a filter from the chain it sits on. */
static void FilterUnlink(phl_stream_filter *pFilter)
{
	phl_stream_filter **ppSlot,*pCur;
	if( pFilter->pDev == 0 ){
		return;
	}
	ppSlot = FilterChainSlot(pFilter->pDev,pFilter->iChain);
	pCur = *ppSlot;
	if( pCur == pFilter ){
		*ppSlot = pFilter->pNext;
		return;
	}
	while( pCur ){
		if( pCur->pNext == pFilter ){
			pCur->pNext = pFilter->pNext;
			return;
		}
		pCur = pCur->pNext;
	}
}
/*
 * The last call a filter ever gets. A write filter's tail has to reach the
 * device, and a read filter's has to reach the reader, so a flush is a chain
 * run from THIS filter down with no input and the closing flag. Answers the
 * chain's status: stream_filter_remove() keeps a filter whose flush refused.
 */
static int FilterFlushTail(phl_stream_filter *pFilter,int iRestFlags,int bEvenRefused)
{
	io_private *pDev = pFilter->pDev;
	phl_stream_filter *pCur;
	SyBlob sOut;
	int iStatus;
	if( pDev == 0 ){
		return PHL_PSFS_PASS_ON;
	}
	for( pCur = pFilter ; pCur ; pCur = pCur->pNext ){
		if( pCur->bDead && !bEvenRefused && pCur->pOps->xFilter != UserFilterRun ){
			/* A chain that already refused its input is finished: php does not
			 * run it again at close, and running it here would report the same
			 * refusal a second time from fclose(). stream_filter_remove() is
			 * another matter: php asks the filter again there -- and a USER
			 * filter is asked again at close too, every flush runs it. */
			return PHL_PSFS_PASS_ON;
		}
	}
	SyBlobInit(&sOut,&pFilter->pVm->sAllocator);
	{
		/* The close is php's filtered write of nothing, whose head is handed a
		 * $consumed of 0; stream_filter_remove()'s flush hands NULL. */
		ph7_int64 nIgnored = 0;
		void *pForIn = pDev->pConsumedFor;
		ph7_int64 *pConsumedIn = pDev->pConsumed;
		if( !bEvenRefused && pFilter->iChain == PHL_STREAM_FILTER_WRITE ){
			pDev->pConsumedFor = (void *)pFilter;
			pDev->pConsumed = &nIgnored;
		}
		iStatus = PH7_FilterChainProcess(pFilter,0,0,PHL_PSFS_FLAG_FLUSH_CLOSE,iRestFlags,&sOut,0);
		pDev->pConsumedFor = pForIn;
		pDev->pConsumed = pConsumedIn;
	}
	if( iStatus == PHL_PSFS_PASS_ON && SyBlobLength(&sOut) > 0 ){
		if( pFilter->iChain == PHL_STREAM_FILTER_WRITE ){
			PH7_StreamWriteFilterTail(pDev,SyBlobData(&sOut),SyBlobLength(&sOut));
		}else{
			SyBlobAppend(&pDev->sFilt,SyBlobData(&sOut),SyBlobLength(&sOut));
		}
	}
	SyBlobRelease(&sOut);
	return iStatus;
}
PH7_PRIVATE void PH7_StreamFilterReleaseChains(io_private *pDev)
{
	int i;
	for( i = 0 ; i < 2 ; i++ ){
		int iChain = i == 0 ? PHL_STREAM_FILTER_WRITE : PHL_STREAM_FILTER_READ;
		phl_stream_filter **ppSlot = FilterChainSlot(pDev,iChain);
		phl_stream_filter *pFilter = *ppSlot;
		/* The WRITE chain is flushed first and as a whole: the head's tail has
		 * to travel through the filters below it before anything reaches the
		 * device. */
		if( iChain == PHL_STREAM_FILTER_WRITE && pFilter ){
			FilterFlushTail(pFilter,PHL_PSFS_FLAG_FLUSH_CLOSE,0);
		}
		/* Emptied before the walk, not after: a filter the walk hands back must
		 * not still be reachable from the handle it was attached to. */
		*ppSlot = 0;
		while( pFilter ){
			phl_stream_filter *pNext = pFilter->pNext;
			FilterDispose(pFilter);
			FilterMaybeFree(pFilter);
			pFilter = pNext;
		}
	}
}
PH7_PRIVATE void PH7_StreamFilterRewound(io_private *pDev)
{
	int i;
	for( i = 0 ; i < 2 ; i++ ){
		phl_stream_filter *pFilter = *FilterChainSlot(pDev,
			i == 0 ? PHL_STREAM_FILTER_READ : PHL_STREAM_FILTER_WRITE);
		while( pFilter ){
			/* The stream moved, so the end it had reached is not the end any
			 * more: a chain closed at the old one must be able to run — and to
			 * emit its tail — again. */
			pFilter->bClosed = 0;
			pFilter = pFilter->pNext;
		}
	}
}
PH7_PRIVATE void PH7_StreamFilterVmReset(ph7_vm *pVm)
{
	phl_stream_filter *pFilter;
	if( pVm == 0 ){
		return;
	}
	pFilter = (phl_stream_filter *)pVm->pStreamFilter;
	while( pFilter ){
		phl_stream_filter *pNext = pFilter->pRegNext;
		if( pFilter->base.iMagic == STREAM_FILTER_MAGIC ){
			/* The std handles outlive a reset (the -S server reuses one VM), so
			 * a filter that was never removed has to leave their chain before
			 * its memory goes back — otherwise the next request's first write
			 * walks a freed one. */
			io_private *pDev = pFilter->pDev;
			FilterUnlink(pFilter);
			if( pDev ){
				SyBlobReset(&pDev->sFilt);
				pDev->nFiltOfft = 0;
				pDev->bFiltDone = 0;
			}
			FilterDispose(pFilter);
		}
		SyBlobRelease(&pFilter->sName);
		pFilter->base.iHead = 0;
		pFilter->base.iMagic = 0;
		SyMemBackendFree(&pVm->sAllocator,pFilter);
		pFilter = pNext;
	}
	pVm->pStreamFilter = 0;
	{
		phl_ufilter_reg *pReg = (phl_ufilter_reg *)pVm->pUserFilters;
		while( pReg ){
			phl_ufilter_reg *pNext = pReg->pNext;
			SyBlobRelease(&pReg->sName);
			SyBlobRelease(&pReg->sClass);
			SyMemBackendFree(&pVm->sAllocator,pReg);
			pReg = pNext;
		}
		pVm->pUserFilters = 0;
	}
	pVm->pFilterCall = 0;
}
/* php's own two diagnostics, worded from the builtin that is running — which is
 * `stream_filter_append` on one path and the READER (file_get_contents, fopen)
 * on the php://filter one. */
static void FilterWarn(ph7_vm *pVm,const char *zFmt,int nName,const char *zName)
{
	char zMsg[160];
	SyBufferFormat(zMsg,sizeof(zMsg),zFmt,nName,zName);
	PH7_VmThrowError(pVm,pVm->pCalleeName,PH7_CTX_WARNING,zMsg);
}
PH7_PRIVATE phl_stream_filter * PH7_StreamFilterAttach(ph7_vm *pVm,io_private *pDev,
	const char *zName,int nName,int iChain,int bPrepend,ph7_value *pParams,
	ph7_value *pStreamVal)
{
	const phl_filter_ops *pOps;
	phl_ufilter_reg *pReg = 0;
	phl_stream_filter *pFilter;
	pOps = FilterFindOps(zName,nName);
	if( pOps == 0 ){
		/* Nothing built in answers to it; a script may have registered one. */
		pReg = UserFilterFind(pVm,zName,nName);
		if( pReg == 0 ){
			FilterWarn(pVm,"Unable to locate filter \"%.*s\"",nName,zName);
			return 0;
		}
		pFilter = UserFilterCreate(pVm,pReg,zName,nName,pParams,pStreamVal);
		if( pFilter == 0 ){
			FilterWarn(pVm,"Unable to create or locate filter \"%.*s\"",nName,zName);
			return 0;
		}
		goto attach;
	}
	pFilter = FilterNew(pVm,pOps,zName,nName);
	if( pFilter == 0 ){
		PH7_VmThrowError(pVm,pVm->pCalleeName,PH7_CTX_ERR,"PH7 is running out of memory");
		return 0;
	}
	if( pOps->xCreate && pOps->xCreate(pFilter,pParams) != PH7_OK ){
		FilterDispose(pFilter);
		FilterMaybeFree(pFilter);
		FilterWarn(pVm,"Unable to create or locate filter \"%.*s\"",nName,zName);
		return 0;
	}
attach:
	pFilter->pDev = pDev;
	pFilter->iChain = iChain;
	if( bPrepend ){
		phl_stream_filter **ppSlot = FilterChainSlot(pDev,iChain);
		pFilter->pNext = *ppSlot;
		*ppSlot = pFilter;
	}else{
		phl_stream_filter **ppSlot = FilterChainSlot(pDev,iChain);
		phl_stream_filter *pCur = *ppSlot;
		if( pCur == 0 ){
			*ppSlot = pFilter;
		}else{
			while( pCur->pNext ){
				pCur = pCur->pNext;
			}
			pCur->pNext = pFilter;
		}
	}
	return pFilter;
}
/*
 * php winds what a handle has ALREADY buffered through a read filter appended to
 * it: those bytes came off the device before the filter existed and would
 * otherwise reach the reader unfiltered. Only the new filter sees them, once,
 * as ordinary data. Its answer decides the buffer: PASS_ON replaces it with what
 * the filter emitted, FEED_ME empties it (the filter holds those bytes now) and
 * a refusal leaves the filter off the stream with php's warning.
 */
static int FilterWindPreBuffered(io_private *pDev,phl_stream_filter *pFilter)
{
	ph7_vm *pVm = pFilter->pVm;
	phl_brigade sIn,sOut;
	phl_bucket *pBucket;
	SyBlob sRaw;
	sxu32 nBuf = 0,nFilt = 0;
	int iStatus;
	if( SyBlobLength(&pDev->sBuffer) > pDev->nOfft ){
		nBuf = SyBlobLength(&pDev->sBuffer) - pDev->nOfft;
	}
	if( SyBlobLength(&pDev->sFilt) > pDev->nFiltOfft ){
		nFilt = SyBlobLength(&pDev->sFilt) - pDev->nFiltOfft;
	}
	if( nBuf + nFilt < 1 ){
		return PH7_OK;
	}
	SyZero(&sIn,sizeof(sIn));
	SyZero(&sOut,sizeof(sOut));
	SyBlobInit(&sRaw,&pVm->sAllocator);
	if( nBuf > 0 ){
		SyBlobAppend(&sRaw,SyBlobDataAt(&pDev->sBuffer,pDev->nOfft),nBuf);
	}
	if( nFilt > 0 ){
		SyBlobAppend(&sRaw,SyBlobDataAt(&pDev->sFilt,pDev->nFiltOfft),nFilt);
	}
	pBucket = PH7_FilterBucketNew(pVm,SyBlobData(&sRaw),SyBlobLength(&sRaw));
	SyBlobRelease(&sRaw);
	if( pBucket == 0 ){
		iStatus = PHL_PSFS_ERR_FATAL;
	}else{
		ph7_int64 nIgnored = 0;
		void *pForIn = pDev->pConsumedFor;
		ph7_int64 *pConsumedIn = pDev->pConsumed;
		PH7_FilterBucketAppend(&sIn,pBucket);
		/* php hands this pass a $consumed of 0. */
		pDev->pConsumedFor = (void *)pFilter;
		pDev->pConsumed = &nIgnored;
		iStatus = FilterInvoke(pFilter,&sIn,&sOut,PHL_PSFS_FLAG_NORMAL);
		pDev->pConsumedFor = pForIn;
		pDev->pConsumed = pConsumedIn;
		if( sIn.pHead != 0 ){
			/* php's user filter says so itself, whatever it answered; a
			 * built-in one always takes all of its input. */
			PH7_VmThrowError(pVm,pVm->pCalleeName,PH7_CTX_WARNING,
				"Unprocessed filter buckets remaining on input brigade");
		}
	}
	PH7_FilterBrigadeRelease(pVm,&sIn);
	if( iStatus == PHL_PSFS_ERR_FATAL ){
		PH7_FilterBrigadeRelease(pVm,&sOut);
		PH7_VmThrowError(pVm,pVm->pCalleeName,PH7_CTX_WARNING,
			"Filter failed to process pre-buffered data");
		return SXERR_ABORT;
	}
	if( iStatus == PHL_PSFS_FEED_ME || iStatus == PHL_PSFS_PASS_ON ){
		SyBlobReset(&pDev->sBuffer);
		pDev->nOfft = 0;
		SyBlobReset(&pDev->sFilt);
		pDev->nFiltOfft = 0;
		while( iStatus == PHL_PSFS_PASS_ON && (pBucket = PH7_FilterBucketPop(&sOut)) != 0 ){
			if( SyBlobLength(&pBucket->sData) > 0 ){
				SyBlobAppend(&pDev->sBuffer,SyBlobData(&pBucket->sData),SyBlobLength(&pBucket->sData));
			}
			PH7_FilterBucketFree(pVm,pBucket);
		}
	}
	PH7_FilterBrigadeRelease(pVm,&sOut);
	return PH7_OK;
}
/* --------------------------------------------------------------------------
 * The builtins.
 * -------------------------------------------------------------------------- */
/*
 * resource|false stream_filter_append(resource $stream, string $filter_name,
 *                                     int $mode = 0, mixed $params = null)
 * resource|false stream_filter_prepend(...)
 *
 * php's $mode of 0 is not "no chain": it means "whichever chains this handle's
 * MODE makes sense for", so a stream opened `r+` gets the filter on BOTH — two
 * separate instances, since a filter carries state and one cannot serve two
 * directions. The resource answered is the LAST one created, which is why
 * removing what `stream_filter_append($h,'…')` gave back on an `r+` handle
 * leaves the READ half of it still filtering.
 */
static int StreamFilterAddCommon(ph7_context *pCtx,int nArg,ph7_value **apArg,int bPrepend)
{
	phl_stream_filter *pFilter = 0;
	ph7_value *pParams;
	io_private *pDev;
	const char *zName;
	int nName,iChain,rc;
	pDev = PH7_StreamHandleArg(pCtx,apArg[0],1,"stream",&rc);
	if( pDev == 0 ){
		return rc;
	}
	zName = ph7_value_to_string(apArg[1],&nName);
	iChain = nArg > 2 ? (int)ph7_value_to_int(apArg[2]) : 0;
	pParams = nArg > 3 ? apArg[3] : 0;
	if( iChain == 0 ){
		/* php reads the mode the handle was OPENED with, by the letters it
		 * CONTAINS: an 'r' or '+' places the read chain, a 'w', 'a' or '+' the
		 * write one -- so popen()'s "br" reads, a bare "x" or "c" places
		 * neither, and php://memory (whose mode is always "w+b") gets both. */
		const char *zMode = pDev->zMode;
		sxu32 nMode = SyStrlen(zMode), nDummy;
		if( SyByteFind(zMode,nMode,'r',&nDummy) == SXRET_OK
		 || SyByteFind(zMode,nMode,'+',&nDummy) == SXRET_OK ){
			iChain |= PHL_STREAM_FILTER_READ;
		}
		if( SyByteFind(zMode,nMode,'w',&nDummy) == SXRET_OK
		 || SyByteFind(zMode,nMode,'a',&nDummy) == SXRET_OK
		 || SyByteFind(zMode,nMode,'+',&nDummy) == SXRET_OK ){
			iChain |= PHL_STREAM_FILTER_WRITE;
		}
	}
	if( iChain & PHL_STREAM_FILTER_READ ){
		/* The script's position does not move: what it already consumed stays
		 * consumed whatever the filter makes of the rest. The first read filter
		 * is also where the position stops being the device's and becomes the
		 * count of what the chain delivered (PH7_StreamLogicalTell()). */
		ph7_int64 iTell = PH7_StreamLogicalTell(pDev);
		pFilter = PH7_StreamFilterAttach(pCtx->pVm,pDev,zName,nName,PHL_STREAM_FILTER_READ,
			bPrepend,pParams,apArg[0]);
		if( pFilter == 0 ){
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		if( !bPrepend && FilterWindPreBuffered(pDev,pFilter) != PH7_OK ){
			FilterUnlink(pFilter);
			FilterDispose(pFilter);
			FilterMaybeFree(pFilter);
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		if( iTell >= 0 ){
			pDev->iFiltPos = iTell;
			if( SyBlobLength(&pDev->sBuffer) > pDev->nOfft ){
				pDev->iFiltPos += (ph7_int64)(SyBlobLength(&pDev->sBuffer) - pDev->nOfft);
			}
		}
	}
	if( iChain & PHL_STREAM_FILTER_WRITE ){
		pFilter = PH7_StreamFilterAttach(pCtx->pVm,pDev,zName,nName,PHL_STREAM_FILTER_WRITE,
			bPrepend,pParams,apArg[0]);
		if( pFilter == 0 ){
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
	}
	if( pFilter == 0 ){
		/* A mode this engine could not place the filter on. */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* A filtered stream is one php's end of run has to close: that is where a
	 * write chain flushes its tail (zlib.deflate's last block, base64's padding)
	 * and every filter gets its onClose(). Asked of the SCRIPT's handle: a
	 * php://filter chain sits on an inner handle its proxy owns and frees. */
	PH7_StreamShutdownWatch(pCtx->pVm,pDev);
	ph7_result_resource(pCtx,pFilter);
	return PH7_OK;
}
PH7_PRIVATE int PH7_builtin_stream_filter_append(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return StreamFilterAddCommon(pCtx,nArg,apArg,0);
}
PH7_PRIVATE int PH7_builtin_stream_filter_prepend(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return StreamFilterAddCommon(pCtx,nArg,apArg,1);
}
/*
 * bool stream_filter_remove(resource $stream_filter)
 *
 * php FLUSHES the filter on the way out — a write filter's tail still reaches
 * the device and a read filter's still reaches the reader — and then the
 * resource is dead: passing it again is a TypeError, not FALSE.
 */
PH7_PRIVATE int PH7_builtin_stream_filter_remove(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	phl_stream_filter *pFilter;
	SXUNUSED(nArg);
	if( !ph7_value_is_resource(apArg[0]) ){
		/* php's ZPP runs first: a string is not "the wrong resource", it is not
		 * a resource at all, and the two diagnostics are different. */
		return PH7_VmThrowException(pCtx,"TypeError",
			"%s(): Argument #1 ($stream_filter) must be of type resource, %s given",
			ph7_function_name(pCtx),VmValueGivenName(apArg[0],zGiven,sizeof(zGiven)));
	}
	pFilter = PH7_StreamFilterFromValue(apArg[0]);
	if( pFilter == 0 ){
		return PH7_VmThrowException(pCtx,"TypeError",
			"%s(): supplied resource is not a valid stream filter resource",
			ph7_function_name(pCtx));
	}
	/* Only THIS filter closes; what it emits travels through the rest of the
	 * chain as ordinary data, because those filters stay on the stream. */
	if( FilterFlushTail(pFilter,PHL_PSFS_FLAG_NORMAL,1) == PHL_PSFS_ERR_FATAL ){
		/* A refusing flush leaves the filter where it is, resource and all. */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Unable to flush filter, not removing");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	FilterUnlink(pFilter);
	FilterDispose(pFilter);
	FilterMaybeFree(pFilter);
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/*
 * array stream_get_filters(void)
 *  The filter names this build can create, in php's own registration order.
 */
PH7_PRIVATE int PH7_builtin_stream_get_filters(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_value *pArray,*pValue;
	sxu32 n;
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	pArray = ph7_context_new_array(pCtx);
	pValue = ph7_context_new_scalar(pCtx);
	if( pArray == 0 || pValue == 0 ){
		ph7_context_throw_error(pCtx,PH7_CTX_ERR,"PH7 is running out of memory");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	for( n = 0 ; n < SX_ARRAYSIZE(aBuiltinFilters) ; ++n ){
		ph7_value_string(pValue,aBuiltinFilters[n].zName,-1);
		ph7_array_add_elem(pArray,0,pValue);
		ph7_value_reset_string_cursor(pValue);
	}
	{
		/* And whatever the script registered, newest last — php lists them
		 * beside its own. */
		phl_ufilter_reg *pReg;
		SySet aName;
		sxu32 i;
		SySetInit(&aName,&pCtx->pVm->sAllocator,sizeof(phl_ufilter_reg *));
		for( pReg = (phl_ufilter_reg *)pCtx->pVm->pUserFilters ; pReg ; pReg = pReg->pNext ){
			SySetPut(&aName,(const void *)&pReg);
		}
		for( i = SySetUsed(&aName) ; i > 0 ; --i ){
			phl_ufilter_reg **ppReg = (phl_ufilter_reg **)SySetAt(&aName,i-1);
			ph7_value_string(pValue,(const char *)SyBlobData(&(*ppReg)->sName),
				(int)SyBlobLength(&(*ppReg)->sName));
			ph7_array_add_elem(pArray,0,pValue);
			ph7_value_reset_string_cursor(pValue);
		}
		SySetRelease(&aName);
	}
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * ---------------------------------------------------------------------------
 * php://filter/…/resource=… — the URL form of the same chain.
 *
 * The path after `filter/` is a list of `/`-separated segments: `read=a|b` and
 * `write=a|b` name one chain each, and a bare `a|b` names both (as far as the
 * OPEN MODE allows — a read filter on a write-only handle is dropped). What php
 * does with the RESOURCE is worth spelling out, because it is not a clean split:
 * it looks for `/resource=` and truncates the list there, and when the path
 * BEGINS with `resource=` — no slash before it — it takes the resource and
 * leaves the list alone, so every segment of the resource path is then tried as
 * a filter name too. `php://filter/resource=/tmp/x` really does warn about
 * `resource=`, `tmp` and `x` and then open the file.
 * ---------------------------------------------------------------------------
 */
static void FilterUrlOne(ph7_vm *pVm,io_private *pDev,const char *zList,int nList,int iChains)
{
	int i = 0;
	while( i < nList ){
		int j = i;
		while( j < nList && zList[j] != '|' ){
			j++;
		}
		if( j > i ){
			int bOk = 1;
			/* php url-decodes each name first (php_url_decode: %XX, and + as a
			 * space), so `convert.iconv.UTF-8%2FISO-8859-1` names the filter
			 * with a slash in it -- the one character the url form cannot
			 * carry raw. A decoded NUL ends the name, as php's C string does. */
			char zName[256];
			int k = i,nName = 0;
			while( k < j && nName < (int)sizeof(zName) - 1 ){
				char c = zList[k];
				if( c == '%' && k + 2 < j && SyisHex(zList[k+1]) && SyisHex(zList[k+2]) ){
					c = (char)((SyHexToint(zList[k+1]) << 4) | SyHexToint(zList[k+2]));
					k += 3;
				}else{
					if( c == '+' ){
						c = ' ';
					}
					k++;
				}
				if( c == 0 ){
					break;
				}
				zName[nName++] = c;
			}
			if( iChains & PHL_STREAM_FILTER_READ ){
				bOk = PH7_StreamFilterAttach(pVm,pDev,zName,nName,
					PHL_STREAM_FILTER_READ,0,0,0) != 0;
			}
			if( bOk && (iChains & PHL_STREAM_FILTER_WRITE) ){
				bOk = PH7_StreamFilterAttach(pVm,pDev,zName,nName,
					PHL_STREAM_FILTER_WRITE,0,0,0) != 0;
			}
			if( !bOk ){
				/* The URL form says it TWICE: once about the name and once about
				 * the chain it could not be put on. The open still succeeds —
				 * php opens the resource with the filters it could make. */
				char zMsg[320];
				SyBufferFormat(zMsg,sizeof(zMsg),"Unable to create filter (%.*s)",
					nName,zName);
				PH7_VmThrowError(pVm,pVm->pCalleeName,PH7_CTX_WARNING,zMsg);
			}
		}
		i = j + 1;
	}
}
PH7_PRIVATE int PH7_StreamFilterParseUrl(ph7_vm *pVm,const char *zSpec,int nSpec,
	io_private *pDev,int iChains)
{
	int i = 0;
	while( i < nSpec ){
		int j = i,iWant = iChains;
		const char *zList;
		int nName;
		while( j < nSpec && zSpec[j] != '/' ){
			j++;
		}
		zList = &zSpec[i];
		nName = j - i;
		if( nName >= 5 && SyMemcmp(zList,"read=",5) == 0 ){
			iWant = iChains & PHL_STREAM_FILTER_READ;
			zList += 5;
			nName -= 5;
		}else if( nName >= 6 && SyMemcmp(zList,"write=",6) == 0 ){
			iWant = iChains & PHL_STREAM_FILTER_WRITE;
			zList += 6;
			nName -= 6;
		}
		if( nName > 0 && iWant != 0 ){
			FilterUrlOne(pVm,pDev,zList,nName,iWant);
		}
		i = j + 1;
	}
	return PH7_OK;
}

/*
 * ---------------------------------------------------------------------------
 * Userland filters: stream_filter_register(), php_user_filter and the buckets.
 *
 * A userland filter is a CLASS, not a function: php instantiates it once per
 * attachment, tells it what name it was created under and what params it was
 * given, and then calls filter($in,$out,&$consumed,$closing) with two BRIGADE
 * handles. The script walks `$in` with stream_bucket_make_writeable(), which
 * hands over one bucket at a time as a StreamBucket object, and appends what it
 * made to `$out`. What it RETURNS is the chain's answer: PSFS_PASS_ON,
 * PSFS_FEED_ME or PSFS_ERR_FATAL.
 *
 * The bucket the script sees is a VALUE — its bytes live in the object's `data`
 * property, which the script may replace outright — so the C bucket ends at
 * make_writeable and stream_bucket_append() builds a new one from whatever the
 * object holds when it is appended. `$bucket->bucket` is the handle php shows
 * there; it is a token owned by the call, and it goes back with it.
 * ---------------------------------------------------------------------------
 */
/* The `bucket` handle a StreamBucket carries. It names nothing the engine reads
 * back — the bytes are in the object — and exists because php shows one. */
typedef struct phl_bucket_tok phl_bucket_tok;
struct phl_bucket_tok
{
	io_private base;           /* resource header (base.iMagic == STREAM_BUCKET_MAGIC) */
	phl_bucket_tok *pNext;
	/* The brigade bucket this object was last put in as, and which brigade --
	 * only ever COMPARED with the brigade being put into, never followed, since
	 * the filter that owned it may be gone. */
	void *pPutRes;
	phl_bucket *pPut;
	sxu32 nPutSerial;
	/* How many StreamBucket objects carry it: `clone $bucket` copies the
	 * handle, and php's clone names the SAME bucket -- so the token lives as
	 * long as its last holder, not its first. */
	sxu32 nHold;
};
/* The registration behind a name, php's own lookup: the exact name, then
 * progressively shorter `prefix.*` wildcards. */
static phl_ufilter_reg * UserFilterFind(ph7_vm *pVm,const char *zName,int nName)
{
	phl_ufilter_reg *pReg;
	char zWild[128];
	int nTry;
	for( pReg = (phl_ufilter_reg *)pVm->pUserFilters ; pReg ; pReg = pReg->pNext ){
		if( (int)SyBlobLength(&pReg->sName) == nName
		 && SyMemcmp(SyBlobData(&pReg->sName),zName,(sxu32)nName) == 0 ){
			return pReg;
		}
	}
	nTry = nName;
	for(;;){
		while( nTry > 0 && zName[nTry-1] != '.' ){
			nTry--;
		}
		if( nTry < 1 ){
			break;
		}
		if( nTry + 1 < (int)sizeof(zWild) ){
			SyMemcpy(zName,zWild,(sxu32)nTry);
			zWild[nTry] = '*';
			for( pReg = (phl_ufilter_reg *)pVm->pUserFilters ; pReg ; pReg = pReg->pNext ){
				if( (int)SyBlobLength(&pReg->sName) == nTry + 1
				 && SyMemcmp(SyBlobData(&pReg->sName),zWild,(sxu32)(nTry+1)) == 0 ){
					return pReg;
				}
			}
		}
		nTry--;
	}
	return 0;
}
/* Call one of the three methods on the filter's instance. */
static int UserFilterCall(phl_stream_filter *pFilter,const char *zMethod,int nArg,
	ph7_value **apArg,ph7_value *pResult)
{
	ph7_class_instance *pObj = (ph7_class_instance *)pFilter->pObj;
	ph7_class_method *pMeth;
	if( pObj == 0 ){
		return -1;
	}
	pMeth = PH7_ClassExtractMethod(pObj->pClass,zMethod,(sxu32)SyStrlen(zMethod));
	if( pMeth == 0 ){
		/* php requires nothing of the class but the name: a class that does not
		 * extend php_user_filter and declares none of the three is registered
		 * and attached without complaint, and only the missing filter() is ever
		 * noticed — at the READ. */
		return 1;
	}
	if( PH7_VmCallClassMethod(pFilter->pVm,pObj,pMeth,pResult,nArg,apArg) != SXRET_OK ){
		return -1;
	}
	return 0;
}
static void UserFilterClose(phl_stream_filter *pFilter)
{
	ph7_value sRet;
	if( pFilter->pObj ){
		PH7_MemObjInit(pFilter->pVm,&sRet);
		UserFilterCall(pFilter,"onClose",0,0,&sRet);
		PH7_MemObjRelease(&sRet);
		/* The instance was created here and is held by nothing else. */
		PH7_ClassInstanceUnref((ph7_class_instance *)pFilter->pObj);
		pFilter->pObj = 0;
	}
	pFilter->sIn.pBrig = 0;
	pFilter->sOut.pBrig = 0;
}
/* Build a brigade handle for one filter() call. */
static void UserBrigadeInit(phl_brigade_res *pRes,ph7_vm *pVm,phl_brigade *pBrig)
{
	pRes->base.iHead = IO_PRIVATE_HEAD_MAGIC;
	pRes->base.iMagic = STREAM_BRIGADE_MAGIC;
	pRes->pVm = pVm;
	pRes->pBrig = pBrig;
}
/* The brigade behind the handle goes away with the call; the handle itself
 * stays in bounds, so a script that kept one simply finds it empty. */
static void UserBrigadeDetach(phl_brigade_res *pRes)
{
	pRes->pBrig = 0;
}
static phl_brigade_res * UserBrigadeFromValue(ph7_value *pVal)
{
	phl_brigade_res *pRes;
	if( pVal == 0 || !ph7_value_is_resource(pVal) ){
		return 0;
	}
	pRes = (phl_brigade_res *)ph7_value_to_resource(pVal);
	if( pRes == 0 || pRes->base.iMagic != STREAM_BRIGADE_MAGIC ){
		return 0;
	}
	return pRes;
}
/* One StreamBucket object around a run of bytes, with the token php shows. */
static ph7_class_instance * UserBucketObject(ph7_vm *pVm,const char *zData,int nData)
{
	ph7_class *pClass;
	ph7_class_instance *pObj;
	phl_bucket_tok *pTok;
	ph7_value *pSlot;
	pClass = PH7_VmExtractClass(pVm,"StreamBucket",sizeof("StreamBucket")-1,FALSE,0);
	pObj = pClass ? PH7_NewClassInstance(pVm,pClass) : 0;
	if( pObj == 0 ){
		return 0;
	}
	pTok = (phl_bucket_tok *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(phl_bucket_tok));
	if( pTok ){
		SyZero(pTok,sizeof(*pTok));
		pTok->base.iHead = IO_PRIVATE_HEAD_MAGIC;   /* so a probe may read iMagic */
		pTok->base.iMagic = STREAM_BUCKET_MAGIC;
		pTok->nHold = 1;
		pSlot = PH7_NativeAttr(pObj,"bucket");
		if( pSlot ){
			PH7_MemObjRelease(pSlot);
			pSlot->x.pOther = (void *)pTok;
			pSlot->iFlags = MEMOBJ_RES;
			/* php registers the bucket's resource as it makes the bucket. */
			PH7_VmResourceId(pVm,(void *)pTok);
		}
	}
	PH7_NativeSetAttrStr(pVm,pObj,"data",zData,nData);
	PH7_NativeSetAttrInt(pVm,pObj,"datalen",(sxi64)nData);
	PH7_NativeSetAttrInt(pVm,pObj,"dataLength",(sxi64)nData);
	return pObj;
}
/* The token goes back with the object that owns it — which is what keeps
 * `$bucket->bucket` in bounds for as long as the script holds the bucket. */
static void UserBucketRelease(ph7_vm *pVm,ph7_class_instance *pObj)
{
	ph7_value *pSlot = PH7_NativeAttr(pObj,"bucket");
	if( pSlot && (pSlot->iFlags & MEMOBJ_RES) && pSlot->x.pOther ){
		phl_bucket_tok *pTok = (phl_bucket_tok *)pSlot->x.pOther;
		if( pTok->base.iMagic == STREAM_BUCKET_MAGIC && --pTok->nHold == 0 ){
			pTok->base.iMagic = 0;
			PH7_VmResourceForget(pVm,(void *)pTok);
			SyMemBackendFree(&pVm->sAllocator,pTok);
		}
		pSlot->x.pOther = 0;
		pSlot->iFlags = MEMOBJ_NULL;
	}
}
/* A clone names the same bucket: one more holder of its token. */
static void UserBucketClone(ph7_vm *pVm,ph7_class_instance *pClone,ph7_class_instance *pSrc)
{
	ph7_value *pSlot = PH7_NativeAttr(pClone,"bucket");
	SXUNUSED(pVm);
	SXUNUSED(pSrc);
	if( pSlot && (pSlot->iFlags & MEMOBJ_RES) && pSlot->x.pOther
	 && ((phl_bucket_tok *)pSlot->x.pOther)->base.iMagic == STREAM_BUCKET_MAGIC ){
		((phl_bucket_tok *)pSlot->x.pOther)->nHold++;
	}
}
/*
 * The filter() call itself. php hands over four arguments — the two brigades,
 * a by-reference $consumed that arrives as NULL, and whether this is the last
 * call — and reads the answer as one of the PSFS_* codes.
 */
static int UserFilterRun(phl_stream_filter *pFilter,phl_brigade *pIn,phl_brigade *pOut,int iFlags)
{
	ph7_vm *pVm = pFilter->pVm;
	ph7_value *apArg[4];
	ph7_value sRet;
	void *pSavedCall;
	sxu32 nConsumedIdx = SXU32_HIGH;
	ph7_value *pConsumedSlot = 0;
	ph7_int64 *pConsumed = 0;
	int i,rc,iStatus;
	if( pFilter->pDev && pFilter->pDev->pConsumedFor == (void *)pFilter ){
		pConsumed = pFilter->pDev->pConsumed;
	}
	if( pFilter->pObj == 0 ){
		return PHL_PSFS_ERR_FATAL;
	}
	{
		/* php assigns `$this->stream` as a PROPERTY, typed check and all, before
		 * every call -- the handle, or null while the stream is being freed. A
		 * declared type that refuses it is the TypeError, and the filter is not
		 * run. */
		ph7_value *pSlot = PH7_NativeAttr((ph7_class_instance *)pFilter->pObj,"stream");
		if( pSlot ){
			ph7_value sStream;
			sxi32 rcStore;
			PH7_MemObjInit(pVm,&sStream);
			if( pFilter->pDev && !pVm->bInShutClose && pFilter->pDev->nValRef > 0 ){
				ph7_value_resource(&sStream,(void *)pFilter->pDev);
			}
			/* The TypeError is php's PENDING exception: the stream call goes on,
			 * warns, and lets it out when it returns -- so the store runs under
			 * a throw fence and what it caught is held for the running call. */
			{
				VmNativeCall *pNat = PH7_VmHoldingCall(pVm);
				ph7_class_instance *pExc = 0;
				if( pNat ){
					sxi32 nBrcIn = pVm->nBoundaryRc;
					sxu32 nFenceIn = pVm->nThrowFence;
					ph7_class_instance *pExcIn = pVm->pFencedExc;
					pVm->pFencedExc = 0;
					pVm->nThrowFence = SySetUsed(&pVm->aException) + 1;
					rcStore = PH7_VmEnforcePropStore(pVm,pSlot->nIdx,&sStream);
					pVm->nThrowFence = nFenceIn;
					pExc = pVm->pFencedExc;
					pVm->pFencedExc = pExcIn;
					if( pExc ){
						pVm->nBoundaryRc = nBrcIn; /* nothing was caught in place */
					}
				}else{
					rcStore = PH7_VmEnforcePropStore(pVm,pSlot->nIdx,&sStream);
				}
				PH7_MemObjRelease(&sStream);
				if( rcStore != SXRET_OK ){
					/* What it was handed stays on the input brigade, which the
					 * chain reports as php's user filter does. */
					if( pExc ){
						PH7_VmHoldException(pVm,pNat,pExc);
					}
					return PHL_PSFS_ERR_FATAL;
				}
			}
		}
	}
	UserBrigadeInit(&pFilter->sIn,pVm,pIn);
	UserBrigadeInit(&pFilter->sOut,pVm,pOut);
	for( i = 0 ; i < 4 ; i++ ){
		apArg[i] = ph7_new_scalar(pVm);
	}
	if( apArg[0] == 0 || apArg[1] == 0 || apArg[2] == 0 || apArg[3] == 0 ){
		for( i = 0 ; i < 4 ; i++ ){
			if( apArg[i] ){
				ph7_release_value(pVm,apArg[i]);
			}
		}
		UserBrigadeDetach(&pFilter->sIn);
		UserBrigadeDetach(&pFilter->sOut);
		return PHL_PSFS_ERR_FATAL;
	}
	ph7_value_resource(apArg[0],(void *)&pFilter->sIn);
	ph7_value_resource(apArg[1],(void *)&pFilter->sOut);
	/* php's $consumed is BY REFERENCE: 0 for the filter whose count the stream
	 * call reports (the write chain's head), NULL for every other. A by-ref
	 * parameter binds to a caller SLOT, and the engine building the argument
	 * has none to offer — so one is reserved here, exactly as a variable would
	 * have, and the filter writes into it for real. */
	{
		ph7_value *pSlot = VmReserveMemObj(pVm,&nConsumedIdx);
		if( pSlot == 0 ){
			for( i = 0 ; i < 4 ; i++ ){
				ph7_release_value(pVm,apArg[i]);
			}
			UserBrigadeDetach(&pFilter->sIn);
			UserBrigadeDetach(&pFilter->sOut);
			return PHL_PSFS_ERR_FATAL;
		}
		PH7_MemObjInit(pVm,pSlot);
		pSlot->nIdx = nConsumedIdx;
		if( pConsumed ){
			ph7_value_int64(pSlot,0);
			ph7_value_int64(apArg[2],0);
		}else{
			ph7_value_null(apArg[2]);
		}
		apArg[2]->nIdx = nConsumedIdx;
		pConsumedSlot = pSlot;   /* a slot's address never moves */
	}
	ph7_value_bool(apArg[3],(iFlags & PHL_PSFS_FLAG_FLUSH_CLOSE) != 0);
	/* php sets `$this->stream` for the duration of the call and for no longer:
	 * onCreate() sees nothing there. It is the handle the filter sits on, held
	 * for the call only -- php's filter keeps a bare pointer, so the filter
	 * never keeps its stream alive -- and while the stream is being FREED (its
	 * last value gone, or the end of the run closing what was left open) php's
	 * closing call finds null there; an fclose() still hands the resource. */
	if( pFilter->pDev && !pVm->bInShutClose && pFilter->pDev->nValRef > 0 ){
		ph7_value *pSlot = PH7_NativeAttr((ph7_class_instance *)pFilter->pObj,"stream");
		if( pSlot ){
			ph7_value_resource(pSlot,(void *)pFilter->pDev);
		}
	}
	pSavedCall = pVm->pFilterCall;
	pVm->pFilterCall = (void *)&pFilter->sOut;
	PH7_MemObjInit(pVm,&sRet);
	if( pFilter->pDev ){
		pFilter->pDev->nNoClose++;
	}
	rc = UserFilterCall(pFilter,"filter",4,apArg,&sRet);
	if( pFilter->pDev && pFilter->pDev->nNoClose ){
		pFilter->pDev->nNoClose--;
	}
	pVm->pFilterCall = pSavedCall;
	iStatus = rc == 0 ? (int)ph7_value_to_int(&sRet) : PHL_PSFS_ERR_FATAL;
	if( pConsumed && pConsumedSlot && rc == 0 ){
		/* php reads it back as zval_get_long(), whatever the filter left. */
		*pConsumed = PH7_ValuePeekInt64(pConsumedSlot);
	}
	PH7_MemObjRelease(&sRet);
	for( i = 0 ; i < 4 ; i++ ){
		ph7_release_value(pVm,apArg[i]);
	}
	/* php registers a fresh pair of brigade resources for every call; these
	 * two live in the filter and are handed out again by the next one. */
	PH7_VmResourceForget(pVm,(void *)&pFilter->sIn);
	PH7_VmResourceForget(pVm,(void *)&pFilter->sOut);
	if( nConsumedIdx != SXU32_HIGH ){
		PH7_VmReleaseUnheldSlot(pVm,nConsumedIdx);
	}
	/* `stream` is set for the DURATION of the call, so onClose() finds nothing
	 * there — which is what php shows. */
	{
		ph7_value *pSlot = PH7_NativeAttr((ph7_class_instance *)pFilter->pObj,"stream");
		if( pSlot ){
			PH7_MemObjRelease(pSlot);
		}
	}
	UserBrigadeDetach(&pFilter->sIn);
	UserBrigadeDetach(&pFilter->sOut);
	if( iStatus != PHL_PSFS_PASS_ON && iStatus != PHL_PSFS_FEED_ME ){
		return PHL_PSFS_ERR_FATAL;
	}
	return iStatus;
}
static const phl_filter_ops sUserFilterOps = { "", 0, UserFilterRun, UserFilterClose };
/*
 * Create the instance behind one attachment. php refuses when the class is not
 * defined and when onCreate() answers FALSE, and says so twice on the second
 * one — once about the class, once about the filter.
 */
static phl_stream_filter * UserFilterCreate(ph7_vm *pVm,phl_ufilter_reg *pReg,
	const char *zName,int nName,ph7_value *pParams,ph7_value *pStream)
{
	phl_stream_filter *pFilter;
	ph7_class *pClass;
	ph7_class_instance *pObj;
	ph7_value sRet;
	int nClass = (int)SyBlobLength(&pReg->sClass);
	const char *zClass = (const char *)SyBlobData(&pReg->sClass);
	pClass = PH7_VmExtractClass(pVm,zClass,(sxu32)nClass,FALSE,0);
	if( pClass == 0 ){
		char zMsg[192];
		SyBufferFormat(zMsg,sizeof(zMsg),
			"User-filter \"%.*s\" requires class \"%.*s\", but that class is not defined",
			nName,zName,nClass,zClass);
		PH7_VmThrowError(pVm,pVm->pCalleeName,PH7_CTX_WARNING,zMsg);
		return 0;
	}
	{
		/* php's object_init_ex() FAILS when a property default throws (an
		 * undefined constant): there is no filter, the caller says so, and the
		 * exception is pending until the builtin returns. */
		VmNativeCall *pNat = PH7_VmHoldingCall(pVm);
		if( pNat ){
			sxi32 nBrcIn = pVm->nBoundaryRc;
			sxu32 nFenceIn = pVm->nThrowFence;
			ph7_class_instance *pExcIn = pVm->pFencedExc,*pExc;
			pVm->pFencedExc = 0;
			pVm->nThrowFence = SySetUsed(&pVm->aException) + 1;
			pObj = PH7_NewClassInstance(pVm,pClass);
			pVm->nThrowFence = nFenceIn;
			pExc = pVm->pFencedExc;
			pVm->pFencedExc = pExcIn;
			if( pExc ){
				pVm->nBoundaryRc = nBrcIn; /* nothing was caught in place */
				PH7_VmHoldException(pVm,pNat,pExc);
				if( pObj ){
					PH7_ClassInstanceUnref(pObj);
					pObj = 0;
				}
			}
		}else{
			sxi32 nBrc = pVm->nBoundaryRc;
			const void *pResume = (const void *)pVm->pResumeFrame;
			pObj = PH7_NewClassInstance(pVm,pClass);
			if( pObj && PH7_VmClassLookupRaised(pVm,nBrc,pResume) ){
				PH7_ClassInstanceUnref(pObj);
				pObj = 0;
			}
		}
	}
	if( pObj == 0 ){
		return 0;
	}
	pFilter = FilterNew(pVm,&sUserFilterOps,zName,nName);
	if( pFilter == 0 ){
		PH7_ClassInstanceUnref(pObj);
		return 0;
	}
	pFilter->pObj = (void *)pObj;
	/* The name it was created UNDER, which a wildcard registration needs: a
	 * `my.*` filter asked for as `my.thing` is told `my.thing`. */
	PH7_NativeSetAttrStr(pVm,pObj,"filtername",zName,nName);
	{
		ph7_value *pSlot = PH7_NativeAttr(pObj,"params");
		if( pSlot ){
			if( pParams ){
				PH7_MemObjStore(pParams,pSlot);
			}else{
				PH7_MemObjRelease(pSlot);
			}
		}
	}
	SXUNUSED(pStream);
	PH7_MemObjInit(pVm,&sRet);
	/* A class with no onCreate() of its own simply has nothing to refuse with. */
	if( UserFilterCall(pFilter,"onCreate",0,0,&sRet) == 0 && !ph7_value_to_bool(&sRet) ){
		PH7_MemObjRelease(&sRet);
		/* php does not call onClose() for a filter onCreate() refused, so the
		 * instance goes back here rather than through the close path. */
		PH7_ClassInstanceUnref(pObj);
		pFilter->pObj = 0;
		FilterDispose(pFilter);
		return 0;
	}
	PH7_MemObjRelease(&sRet);
	return pFilter;
}
/*
 * bool stream_filter_register(string $filter_name, string $class)
 *  php refuses an empty name or class outright, and answers FALSE for a name
 *  that is already taken rather than replacing it.
 */
PH7_PRIVATE int PH7_builtin_stream_filter_register(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	phl_ufilter_reg *pReg;
	const char *zName,*zClass;
	int nName,nClass;
	SXUNUSED(nArg);
	zName = ph7_value_to_string(apArg[0],&nName);
	zClass = ph7_value_to_string(apArg[1],&nClass);
	if( nName < 1 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"%s(): Argument #1 ($filter_name) must be a non-empty string",
			ph7_function_name(pCtx));
	}
	if( nClass < 1 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"%s(): Argument #2 ($class) must be a non-empty string",
			ph7_function_name(pCtx));
	}
	if( FilterFindOpsExact(zName,nName) != 0 ){
		/* A name one of the built-ins answers to is taken. */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	for( pReg = (phl_ufilter_reg *)pVm->pUserFilters ; pReg ; pReg = pReg->pNext ){
		if( (int)SyBlobLength(&pReg->sName) == nName
		 && SyMemcmp(SyBlobData(&pReg->sName),zName,(sxu32)nName) == 0 ){
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
	}
	pReg = (phl_ufilter_reg *)SyMemBackendAlloc(&pVm->sAllocator,sizeof(phl_ufilter_reg));
	if( pReg == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	SyZero(pReg,sizeof(*pReg));
	SyBlobInit(&pReg->sName,&pVm->sAllocator);
	SyBlobInit(&pReg->sClass,&pVm->sAllocator);
	SyBlobAppend(&pReg->sName,zName,(sxu32)nName);
	SyBlobAppend(&pReg->sClass,zClass,(sxu32)nClass);
	pReg->pNext = (phl_ufilter_reg *)pVm->pUserFilters;
	pVm->pUserFilters = (void *)pReg;
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/*
 * ?StreamBucket stream_bucket_make_writeable(resource $brigade)
 *  Take the next bucket off the brigade, as an object the script owns.
 */
PH7_PRIVATE int PH7_builtin_stream_bucket_make_writeable(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	phl_brigade_res *pRes;
	phl_bucket *pBucket;
	ph7_class_instance *pObj;
	SXUNUSED(nArg);
	pRes = UserBrigadeFromValue(apArg[0]);
	if( pRes == 0 ){
		return PH7_VmThrowException(pCtx,"TypeError",
			"%s(): Argument #1 ($brigade) must be of type resource, %s given",
			ph7_function_name(pCtx),VmValueGivenName(apArg[0],zGiven,sizeof(zGiven)));
	}
	pBucket = pRes->pBrig ? PH7_FilterBucketPop(pRes->pBrig) : 0;
	if( pBucket == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	pObj = UserBucketObject(pRes->pVm,(const char *)SyBlobData(&pBucket->sData),
		(int)SyBlobLength(&pBucket->sData));
	PH7_FilterBucketFree(pRes->pVm,pBucket);
	if( pObj == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	PH7_NativeResultObject(pCtx,pObj);
	return PH7_OK;
}
/* The two that put one back, differing only in WHICH end. */
static int UserBucketPut(ph7_context *pCtx,ph7_value **apArg,int bPrepend)
{
	char zGiven[64];
	phl_brigade_res *pRes;
	ph7_class_instance *pObj;
	phl_bucket *pBucket;
	phl_bucket_tok *pTok;
	const char *zData = "";
	int nData = 0;
	pRes = UserBrigadeFromValue(apArg[0]);
	if( pRes == 0 ){
		return PH7_VmThrowException(pCtx,"TypeError",
			"%s(): Argument #1 ($brigade) must be of type resource, %s given",
			ph7_function_name(pCtx),VmValueGivenName(apArg[0],zGiven,sizeof(zGiven)));
	}
	if( !ph7_value_is_object(apArg[1]) ){
		return PH7_VmThrowException(pCtx,"TypeError",
			"%s(): Argument #2 ($bucket) must be of type object, %s given",
			ph7_function_name(pCtx),VmValueGivenName(apArg[1],zGiven,sizeof(zGiven)));
	}
	pObj = (ph7_class_instance *)apArg[1]->x.pOther;
	/* The bytes are whatever the object holds NOW: a filter that replaced
	 * `$bucket->data` outright is the ordinary way to write one. php reads it
	 * as a property, so a `data` the filter unset() is the typed property's
	 * uninitialized-access Error. */
	{
		SyHashEntry *pData = PH7_ClassInstanceAttrEntry(pObj,"data",sizeof("data")-1);
		if( pData && PH7_ClassAttrUninitialized((VmClassAttr *)pData->pUserData) ){
			return PH7_VmThrowException(pCtx,"Error",
				"Typed property StreamBucket::$data must not be accessed before initialization");
		}
	}
	PH7_NativeAttrStr(pObj,"data",&zData,&nData);
	if( pRes->pBrig == 0 ){
		/* A handle kept past the call it belonged to: there is nothing to put
		 * it back into. */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	{
		/* php unlinks a bucket that is already on a brigade before it links it
		 * again, so putting the same one twice MOVES it to the end asked for
		 * rather than writing its bytes twice (bug35916). */
		ph7_value *pTokVal = PH7_NativeAttr(pObj,"bucket");
		pTok = 0;
		if( pTokVal && (pTokVal->iFlags & MEMOBJ_RES) && pTokVal->x.pOther
		 && ((io_private *)pTokVal->x.pOther)->iHead == IO_PRIVATE_HEAD_MAGIC
		 && ((io_private *)pTokVal->x.pOther)->iMagic == STREAM_BUCKET_MAGIC ){
			pTok = (phl_bucket_tok *)pTokVal->x.pOther;
		}
		if( pTok && pTok->pPut && pTok->pPutRes == (void *)pRes ){
			phl_bucket *pPrev = 0, *pCur = pRes->pBrig->pHead;
			while( pCur && !(pCur == pTok->pPut && pCur->nSerial == pTok->nPutSerial) ){
				pPrev = pCur;
				pCur = pCur->pNext;
			}
			if( pCur ){
				if( pPrev ){
					pPrev->pNext = pCur->pNext;
				}else{
					pRes->pBrig->pHead = pCur->pNext;
				}
				if( pRes->pBrig->pTail == pCur ){
					pRes->pBrig->pTail = pPrev;
				}
				PH7_FilterBucketFree(pRes->pVm,pCur);
			}
			pTok->pPut = 0;
		}
	}
	pBucket = PH7_FilterBucketNew(pRes->pVm,zData,(sxu32)nData);
	if( pBucket == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	if( pTok ){
		pTok->pPut = pBucket;
		pTok->pPutRes = (void *)pRes;
		pTok->nPutSerial = pBucket->nSerial;
	}
	if( bPrepend ){
		pBucket->pNext = pRes->pBrig->pHead;
		pRes->pBrig->pHead = pBucket;
		if( pRes->pBrig->pTail == 0 ){
			pRes->pBrig->pTail = pBucket;
		}
	}else{
		PH7_FilterBucketAppend(pRes->pBrig,pBucket);
	}
	ph7_result_null(pCtx);
	return PH7_OK;
}
PH7_PRIVATE int PH7_builtin_stream_bucket_append(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg);
	return UserBucketPut(pCtx,apArg,0);
}
PH7_PRIVATE int PH7_builtin_stream_bucket_prepend(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg);
	return UserBucketPut(pCtx,apArg,1);
}
/*
 * StreamBucket stream_bucket_new(resource $stream, string $buffer)
 *  A bucket of the filter's own making — the only way to emit a TAIL, since the
 *  closing call arrives with an empty brigade.
 */
PH7_PRIVATE int PH7_builtin_stream_bucket_new(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_class_instance *pObj;
	const char *zData;
	int nData,rc;
	SXUNUSED(nArg);
	/* php's parser takes a live STREAM first: a null -- what $this->stream
	 * holds during the closing call of a stream being freed -- is the
	 * TypeError, as is a closed handle or another resource. */
	if( PH7_StreamHandleArg(pCtx,apArg[0],1,"stream",&rc) == 0 ){
		return rc;
	}
	zData = ph7_value_to_string(apArg[1],&nData);
	pObj = UserBucketObject(pCtx->pVm,zData,nData);
	if( pObj == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	PH7_NativeResultObject(pCtx,pObj);
	return PH7_OK;
}
/*
 * php_user_filter and StreamBucket. The three methods are the ones a filter
 * OVERRIDES; their bodies here are php's own do-nothing defaults, and a class
 * that overrides none of them is a filter that refuses every read — which is
 * what php answers too.
 */
static int vm_builtin_user_filter_filter(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	ph7_result_int(pCtx,PHL_PSFS_ERR_FATAL);
	return PH7_OK;
}
static int vm_builtin_user_filter_onCreate(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
static int vm_builtin_user_filter_onClose(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	ph7_result_null(pCtx);
	return PH7_OK;
}
PH7_PRIVATE sxi32 PH7_VmInstallStreamFilter(ph7_vm *pVm)
{
	static const PH7_NativeMethodDef aFilterMethod[] = {
		{ "filter", PH7_MOD_PUBLIC, "$in, $out, &$consumed, bool $closing", "@int",
		  vm_builtin_user_filter_filter },
		{ "onCreate", PH7_MOD_PUBLIC, "", "@bool", vm_builtin_user_filter_onCreate },
		{ "onClose", PH7_MOD_PUBLIC, "", "@void", vm_builtin_user_filter_onClose },
	};
	static const PH7_NativePropDef aFilterProp[] = {
		{ "filtername", PH7_MOD_PUBLIC, { 0, 0, PH7_NATIVE_VAL_STRING, 0, "", 0.0 }, "string" },
		{ "params", PH7_MOD_PUBLIC, { 0, 0, PH7_NATIVE_VAL_STRING, 0, "", 0.0 }, "mixed" },
		{ "stream", PH7_MOD_PUBLIC, { 0, 0, PH7_NATIVE_VAL_NULL, 0, 0, 0.0 }, 0 },
	};
	static const PH7_NativePropDef aBucketProp[] = {
		{ "bucket", PH7_MOD_PUBLIC, { 0, 0, PH7_NATIVE_VAL_NULL, 0, 0, 0.0 }, 0 },
		/* php declares the three TYPED and without a default, so a bucket the
		 * stream layer has not filled yet carries them UNINITIALIZED: absent from
		 * the (array) cast, get_object_vars() and json_encode(), printed as
		 * `uninitialized(string)` by var_dump and uncounted in its header, and a
		 * read before the first write is php's "must not be accessed before
		 * initialization" Error rather than an empty string. */
		{ "data", PH7_MOD_PUBLIC, { 0, 0, PH7_NATIVE_VAL_NONE, 0, 0, 0.0 }, "string" },
		{ "datalen", PH7_MOD_PUBLIC, { 0, 0, PH7_NATIVE_VAL_NONE, 0, 0, 0.0 }, "int" },
		{ "dataLength", PH7_MOD_PUBLIC, { 0, 0, PH7_NATIVE_VAL_NONE, 0, 0, 0.0 }, "int" },
	};
	static const PH7_NativeClassSpec aSpec[] = {
		{ "php_user_filter", 0, 0, 0,
		  aFilterMethod, SX_ARRAYSIZE(aFilterMethod), 0, 0,
		  aFilterProp, SX_ARRAYSIZE(aFilterProp), 0, 0, 0 },
		{ "StreamBucket", 0, 0, PH7_CLASS_FINAL,
		  0, 0, 0, 0,
		  aBucketProp, SX_ARRAYSIZE(aBucketProp), UserBucketRelease, 0, 0 },
	};
	ph7_class *pClass;
	sxi32 rc = PH7_InstallNativeClasses(&(*pVm),aSpec,SX_ARRAYSIZE(aSpec));
	if( rc != SXRET_OK ){
		return rc;
	}
	pClass = PH7_VmExtractClass(&(*pVm),"StreamBucket",sizeof("StreamBucket")-1,FALSE,0);
	if( pClass ){
		pClass->xClone = UserBucketClone;
	}
	return SXRET_OK;
}
#endif /* PH7_DISABLE_DISK_IO */
