/*
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
/*
 * The WHATWG URL Standard's basic URL parser, host parser and serializers,
 * written from https://url.spec.whatwg.org/ -- see url_whatwg.h. The parser walks BYTES:
 * every code point the standard tests is ASCII, and percent-encoding a code point
 * is percent-encoding its UTF-8 bytes, so a byte walk answers the same. (A byte
 * that is not valid UTF-8 is percent-encoded as it is, which is php's answer.)
 */
#ifndef PH7_DISABLE_BUILTIN_FUNC
#include <string.h>
#include "url_whatwg.h"

/* ---- buffers ---- */
static int UwBufGrow(const UwAlloc *pA,UwBuf *pBuf,int nMore)
{
	int nNeed = pBuf->n + nMore + 1;
	if( nNeed > pBuf->nCap ){
		int nCap = pBuf->nCap ? pBuf->nCap * 2 : 32;
		char *z;
		while( nCap < nNeed ){
			nCap *= 2;
		}
		z = (char *)pA->xRealloc(pA->pUser,pBuf->z,(size_t)nCap);
		if( z == 0 ){
			return UW_NOMEM;
		}
		pBuf->z = z;
		pBuf->nCap = nCap;
	}
	return UW_OK;
}
static int UwBufAppend(const UwAlloc *pA,UwBuf *pBuf,const char *z,int n)
{
	if( n <= 0 ){
		return UW_OK;
	}
	if( UwBufGrow(pA,pBuf,n) ){
		return UW_NOMEM;
	}
	memcpy(&pBuf->z[pBuf->n],z,(size_t)n);
	pBuf->n += n;
	pBuf->z[pBuf->n] = 0;
	return UW_OK;
}
static int UwBufPutc(const UwAlloc *pA,UwBuf *pBuf,int c)
{
	char ch = (char)(c & 0xFF);
	return UwBufAppend(pA,pBuf,&ch,1);
}
static int UwBufSet(const UwAlloc *pA,UwBuf *pBuf,const char *z,int n)
{
	pBuf->n = 0;
	if( pBuf->z ){
		pBuf->z[0] = 0;
	}
	return UwBufAppend(pA,pBuf,z,n);
}
void UwBufRelease(const UwAlloc *pA,UwBuf *pBuf)
{
	if( pBuf->z ){
		pA->xRealloc(pA->pUser,pBuf->z,0);
	}
	pBuf->z = 0;
	pBuf->n = pBuf->nCap = 0;
}
void UwErrorsRelease(const UwAlloc *pA,UwErrors *pErr)
{
	int i;
	if( pErr && pErr->a ){
		for( i = 0 ; i < pErr->n ; ++i ){
			if( pErr->a[i].zCtx ){
				pA->xRealloc(pA->pUser,pErr->a[i].zCtx,0);
			}
		}
		pA->xRealloc(pA->pUser,pErr->a,0);
		pErr->a = 0;
		pErr->n = pErr->nCap = 0;
	}
}
/* ---- percent-encode sets ---- */
#define UW_SET_C0        0
#define UW_SET_FRAGMENT  1
#define UW_SET_QUERY     2
#define UW_SET_SQUERY    3
#define UW_SET_PATH      4
#define UW_SET_USERINFO  5
static int UwInSet(int iSet,unsigned char c)
{
	if( c < 0x20 || c > 0x7e ){
		return 1;
	}
	switch( iSet ){
	case UW_SET_C0:
		return 0;
	case UW_SET_FRAGMENT:
		return c == ' ' || c == '"' || c == '<' || c == '>' || c == '`';
	case UW_SET_QUERY:
		return c == ' ' || c == '"' || c == '#' || c == '<' || c == '>';
	case UW_SET_SQUERY:
		return c == ' ' || c == '"' || c == '#' || c == '<' || c == '>' || c == '\'';
	case UW_SET_PATH:
		return c == ' ' || c == '"' || c == '#' || c == '<' || c == '>'
			|| c == '?' || c == '^' || c == '`' || c == '{' || c == '}';
	default:
		return c == ' ' || c == '"' || c == '#' || c == '<' || c == '>'
			|| c == '?' || c == '^' || c == '`' || c == '{' || c == '}'
			|| c == '/' || c == ':' || c == ';' || c == '=' || c == '@'
			|| c == '[' || c == '\\' || c == ']' || c == '|';
	}
}
/* (c above 0xFF is a byte some multi-byte sequence swallowed: always encoded) */
static int UwPutEncoded(const UwAlloc *pA,UwBuf *pBuf,int c,int iSet)
{
	static const char zHex[] = "0123456789ABCDEF";
	char z[3];
	if( c < 0x100 && !UwInSet(iSet,(unsigned char)c) ){
		return UwBufPutc(pA,pBuf,c);
	}
	c &= 0xFF;
	z[0] = '%';
	z[1] = zHex[c >> 4];
	z[2] = zHex[c & 15];
	return UwBufAppend(pA,pBuf,z,3);
}
static int UwIsHex(int c)
{
	return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}
static int UwHexVal(int c)
{
	return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10;
}
static int UwIsAlpha(int c)
{
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}
static int UwIsDigit(int c)
{
	return c >= '0' && c <= '9';
}
static int UwLower(int c)
{
	return (c >= 'A' && c <= 'Z') ? c | 0x20 : c;
}
/* ---- errors ---- */
/* php's mapping fixes each type's failure flag, whatever the occurrence was */
static const unsigned char aUwFailure[] = {
	1,0,1,1,0,1,1,0,1,1,1,1,1,1,1,1,1,1,1,0,0,1,0,0,1,1,1,0,0
};
static void UwErr(const UwAlloc *pA,UwErrors *pErr,int iType,int bFailure,int iStart,int iEnd)
{
	bFailure = aUwFailure[iType];
	if( pErr == 0 ){
		return;
	}
	if( pErr->n >= pErr->nCap ){
		int nCap = pErr->nCap ? pErr->nCap * 2 : 8;
		UwError *a = (UwError *)pA->xRealloc(pA->pUser,pErr->a,sizeof(UwError) * (size_t)nCap);
		if( a == 0 ){
			return;
		}
		pErr->a = a;
		pErr->nCap = nCap;
	}
	pErr->a[pErr->n].iType = iType;
	pErr->a[pErr->n].bFailure = bFailure;
	pErr->a[pErr->n].iCtxStart = iStart;
	pErr->a[pErr->n].iCtxEnd = iEnd;
	pErr->a[pErr->n].zCtx = 0;
	pErr->a[pErr->n].nCtx = 0;
	pErr->n++;
}
/* An error whose context is zBase from iPos to its end (copied) */
static void UwErrText(const UwAlloc *pA,UwErrors *pErr,int iType,const char *z,int n);
static void UwErrAt(const UwAlloc *pA,UwErrors *pErr,int iType,const char *zBase,int nBase,int iPos)
{
	if( iPos > nBase ) iPos = nBase;
	if( iPos < 0 ) iPos = 0;
	UwErrText(pA,pErr,iType,&zBase[iPos],nBase - iPos);
}
/* An error whose context is text of its own: z[0..n), copied */
static void UwErrText(const UwAlloc *pA,UwErrors *pErr,int iType,const char *z,int n)
{
	char *zCopy;
	if( pErr == 0 ){
		return;
	}
	UwErr(pA,pErr,iType,0,0,0);
	if( pErr->n == 0 || pErr->a[pErr->n-1].iType != iType ){
		return;
	}
	zCopy = (char *)pA->xRealloc(pA->pUser,0,(size_t)n + 1);
	if( zCopy ){
		if( n > 0 ) memcpy(zCopy,z,(size_t)n);
		zCopy[n] = 0;
		pErr->a[pErr->n-1].zCtx = zCopy;
		pErr->a[pErr->n-1].nCtx = n;
	}
}
/* ---- the URL record ---- */
void UwUrlInit(UwUrl *pUrl)
{
	memset(pUrl,0,sizeof(UwUrl));
	pUrl->iPort = -1;
}
static void UwPathClear(const UwAlloc *pA,UwUrl *pUrl)
{
	int i;
	for( i = 0 ; i < pUrl->nSeg ; ++i ){
		UwBufRelease(pA,&pUrl->aSeg[i]);
	}
	pUrl->nSeg = 0;
}
void UwUrlRelease(const UwAlloc *pA,UwUrl *pUrl)
{
	UwBufRelease(pA,&pUrl->sScheme);
	UwBufRelease(pA,&pUrl->sUser);
	UwBufRelease(pA,&pUrl->sPass);
	UwBufRelease(pA,&pUrl->sHost);
	UwPathClear(pA,pUrl);
	if( pUrl->aSeg ){
		pA->xRealloc(pA->pUser,pUrl->aSeg,0);
	}
	UwBufRelease(pA,&pUrl->sQuery);
	UwBufRelease(pA,&pUrl->sFragment);
	UwUrlInit(pUrl);
}
static int UwPathPush(const UwAlloc *pA,UwUrl *pUrl,const char *z,int n)
{
	if( pUrl->nSeg >= pUrl->nSegCap ){
		int nCap = pUrl->nSegCap ? pUrl->nSegCap * 2 : 8;
		UwBuf *a = (UwBuf *)pA->xRealloc(pA->pUser,pUrl->aSeg,sizeof(UwBuf) * (size_t)nCap);
		if( a == 0 ){
			return UW_NOMEM;
		}
		memset(&a[pUrl->nSegCap],0,sizeof(UwBuf) * (size_t)(nCap - pUrl->nSegCap));
		pUrl->aSeg = a;
		pUrl->nSegCap = nCap;
	}
	memset(&pUrl->aSeg[pUrl->nSeg],0,sizeof(UwBuf));
	if( UwBufAppend(pA,&pUrl->aSeg[pUrl->nSeg],z,n) ){
		return UW_NOMEM;
	}
	if( pUrl->aSeg[pUrl->nSeg].z == 0 && UwBufGrow(pA,&pUrl->aSeg[pUrl->nSeg],0) ){
		return UW_NOMEM;
	}
	if( pUrl->aSeg[pUrl->nSeg].z ){
		pUrl->aSeg[pUrl->nSeg].z[pUrl->aSeg[pUrl->nSeg].n] = 0;
	}
	pUrl->nSeg++;
	return UW_OK;
}
int UwUrlCopy(const UwAlloc *pA,UwUrl *pTo,const UwUrl *pFrom)
{
	int i, rc = 0;
	UwUrlInit(pTo);
	rc |= UwBufAppend(pA,&pTo->sScheme,pFrom->sScheme.z,pFrom->sScheme.n);
	rc |= UwBufAppend(pA,&pTo->sUser,pFrom->sUser.z,pFrom->sUser.n);
	rc |= UwBufAppend(pA,&pTo->sPass,pFrom->sPass.z,pFrom->sPass.n);
	pTo->iHostType = pFrom->iHostType;
	rc |= UwBufAppend(pA,&pTo->sHost,pFrom->sHost.z,pFrom->sHost.n);
	pTo->nIpv4 = pFrom->nIpv4;
	memcpy(pTo->aIpv6,pFrom->aIpv6,sizeof(pTo->aIpv6));
	pTo->iPort = pFrom->iPort;
	pTo->bOpaquePath = pFrom->bOpaquePath;
	for( i = 0 ; i < pFrom->nSeg ; ++i ){
		rc |= UwPathPush(pA,pTo,pFrom->aSeg[i].z,pFrom->aSeg[i].n);
	}
	pTo->bQuery = pFrom->bQuery;
	rc |= UwBufAppend(pA,&pTo->sQuery,pFrom->sQuery.z,pFrom->sQuery.n);
	pTo->bFragment = pFrom->bFragment;
	rc |= UwBufAppend(pA,&pTo->sFragment,pFrom->sFragment.z,pFrom->sFragment.n);
	return rc ? UW_NOMEM : UW_OK;
}
/* ---- special schemes ---- */
int UwDefaultPort(const char *z,int n)
{
	if( n == 4 && memcmp(z,"http",4) == 0 ) return 80;
	if( n == 5 && memcmp(z,"https",5) == 0 ) return 443;
	if( n == 2 && memcmp(z,"ws",2) == 0 ) return 80;
	if( n == 3 && memcmp(z,"wss",3) == 0 ) return 443;
	if( n == 3 && memcmp(z,"ftp",3) == 0 ) return 21;
	return -1;
}
static int UwSchemeIsSpecial(const char *z,int n)
{
	return UwDefaultPort(z,n) >= 0 || (n == 4 && memcmp(z,"file",4) == 0);
}
static int UwSchemeIsFile(const UwUrl *pUrl)
{
	return pUrl->sScheme.n == 4 && memcmp(pUrl->sScheme.z,"file",4) == 0;
}
int UwIsSpecial(const UwUrl *pUrl)
{
	return UwSchemeIsSpecial(pUrl->sScheme.z,pUrl->sScheme.n);
}
static int UwIncludesCredentials(const UwUrl *pUrl)
{
	return pUrl->sUser.n > 0 || pUrl->sPass.n > 0;
}
/* ---- path helpers ---- */
static int UwIsWinDriveLetter(const char *z,int n,int bNormalized)
{
	return n == 2 && UwIsAlpha((unsigned char)z[0]) && (z[1] == ':' || (!bNormalized && z[1] == '|'));
}
/* "starts with a Windows drive letter": z[0..n) */
static int UwStartsWithDrive(const char *z,int n)
{
	if( n < 2 || !UwIsAlpha((unsigned char)z[0]) || (z[1] != ':' && z[1] != '|') ){
		return 0;
	}
	return n == 2 || z[2] == '/' || z[2] == '\\' || z[2] == '?' || z[2] == '#';
}
static void UwShortenPath(const UwAlloc *pA,UwUrl *pUrl)
{
	if( UwSchemeIsFile(pUrl) && pUrl->nSeg == 1
	 && UwIsWinDriveLetter(pUrl->aSeg[0].z,pUrl->aSeg[0].n,1) ){
		return;
	}
	if( pUrl->nSeg > 0 ){
		UwBufRelease(pA,&pUrl->aSeg[pUrl->nSeg - 1]);
		pUrl->nSeg--;
	}
}
static int UwIsSingleDot(const char *z,int n)
{
	return (n == 1 && z[0] == '.') || (n == 3 && z[0] == '%' && z[1] == '2' && (z[2] | 0x20) == 'e');
}
static int UwIsDoubleDot(const char *z,int n)
{
	if( n == 2 ){
		return z[0] == '.' && z[1] == '.';
	}
	if( n == 4 ){
		return (z[0] == '.' && z[1] == '%' && z[2] == '2' && (z[3] | 0x20) == 'e')
			|| (z[0] == '%' && z[1] == '2' && (z[2] | 0x20) == 'e' && z[3] == '.');
	}
	if( n == 6 ){
		return z[0] == '%' && z[1] == '2' && (z[2] | 0x20) == 'e'
			&& z[3] == '%' && z[4] == '2' && (z[5] | 0x20) == 'e';
	}
	return 0;
}
/* ---- percent-decoding ---- */
static int UwPercentDecode(const UwAlloc *pA,const char *z,int n,UwBuf *pOut)
{
	int i;
	for( i = 0 ; i < n ; ++i ){
		unsigned char c = (unsigned char)z[i];
		if( c == '%' && i + 2 < n + 0 && i + 2 <= n - 1 + 0 && UwIsHex((unsigned char)z[i+1]) && UwIsHex((unsigned char)z[i+2]) ){
			if( UwBufPutc(pA,pOut,UwHexVal((unsigned char)z[i+1]) * 16 + UwHexVal((unsigned char)z[i+2])) ){
				return UW_NOMEM;
			}
			i += 2;
		}else if( UwBufPutc(pA,pOut,c) ){
			return UW_NOMEM;
		}
	}
	return UW_OK;
}
/* ---- IPv4 ---- */
/* the IPv4 number parser: -1 failure; *pbNonDec on a 0x/0 prefix */
static long long UwIpv4Number(const char *z,int n,int *pbNonDec)
{
	int R = 10, i;
	long long v = 0;
	*pbNonDec = 0;
	if( n == 0 ){
		return -1;
	}
	if( n >= 2 && z[0] == '0' && (z[1] | 0x20) == 'x' ){
		*pbNonDec = 1;
		z += 2; n -= 2;
		R = 16;
	}else if( n >= 2 && z[0] == '0' ){
		*pbNonDec = 1;
		z += 1; n -= 1;
		R = 8;
	}
	if( n == 0 ){
		return 0;
	}
	for( i = 0 ; i < n ; ++i ){
		unsigned char c = (unsigned char)z[i];
		int d;
		if( R == 16 ){
			if( !UwIsHex(c) ) return -1;
			d = UwHexVal(c);
		}else{
			if( !UwIsDigit(c) || (R == 8 && c > '7') ) return -1;
			d = c - '0';
		}
		if( v > ((long long)1 << 40) ){
			continue;  /* already out of range: keep checking the digits */
		}
		v = v * R + d;
	}
	return v;
}
/* "ends in a number" */
static int UwEndsInNumber(const char *z,int n)
{
	int iEnd = n, iStart, i, bNonDec;
	if( n > 0 && z[n-1] == '.' ){
		if( n == 1 ){
			return 0;
		}
		iEnd = n - 1;
	}
	iStart = iEnd;
	while( iStart > 0 && z[iStart-1] != '.' ){
		iStart--;
	}
	if( iEnd - iStart == 0 ){
		return 0;
	}
	for( i = iStart ; i < iEnd && UwIsDigit((unsigned char)z[i]) ; ++i );
	if( i == iEnd ){
		return 1;
	}
	return UwIpv4Number(&z[iStart],iEnd - iStart,&bNonDec) >= 0;
}
static int UwParseIpv4(const UwAlloc *pA,const char *z,int n,unsigned int *pOut,UwErrors *pErr,int *piNdErr)
{
	long long aNum[4];
	int nPart = 0, iStart = 0, i, iFirstNd = -1;
	int iEnd = n;
	if( n > 0 && z[n-1] == '.' ){
		iEnd = n - 1;   /* (its error is logged once the parts parse: php's order) */
	}
	/* php's lexbor walks the parts one at a time, logging a non-decimal and an
	 * out-of-range part as it meets them, and a fifth part where it finds it */
	for( i = 0 ; i <= iEnd ; ++i ){
		if( i == iEnd || z[i] == '.' ){
			int bNd;
			long long v;
			if( nPart >= 4 ){
				UwErrText(pA,pErr,UW_ERR_IPV4_TOO_MANY_PARTS,&z[iStart],n - iStart);
				return UW_FAILURE;
			}
			v = UwIpv4Number(&z[iStart],i - iStart,&bNd);
			if( v < 0 ){
				UwErrText(pA,pErr,UW_ERR_IPV4_NON_NUMERIC_PART,&z[iStart],n - iStart);
				return UW_FAILURE;
			}
			if( bNd ){
				if( nPart == 0 && pErr ){
					iFirstNd = pErr->n;
				}
				UwErrText(pA,pErr,UW_ERR_IPV4_NON_DECIMAL_PART,&z[iStart],n - iStart);
			}
			if( v > 255 ){
				UwErrText(pA,pErr,UW_ERR_IPV4_OUT_OF_RANGE_PART,&z[iStart],n - iStart);
			}
			aNum[nPart++] = v;
			iStart = i + 1;
		}
	}
	if( iEnd < n ){
		UwErrText(pA,pErr,UW_ERR_IPV4_EMPTY_PART,&z[n],0);
	}
	for( i = 0 ; i < nPart - 1 ; ++i ){
		if( aNum[i] > 255 ){
			return UW_FAILURE;
		}
	}
	{
		long long ipv4 = aNum[nPart - 1], limit = 1;
		for( i = 0 ; i < 5 - nPart ; ++i ){
			limit *= 256;
		}
		if( ipv4 >= limit ){
			return UW_FAILURE;
		}
		for( i = 0 ; i < nPart - 1 ; ++i ){
			long long m = aNum[i];
			int k;
			for( k = 0 ; k < 3 - i ; ++k ){
				m *= 256;
			}
			ipv4 += m;
		}
		*pOut = (unsigned int)ipv4;
	}
	if( piNdErr && iFirstNd >= 0 && nPart <= 2 && iEnd == n ){
		*piNdErr = iFirstNd;   /* see S_PATH_START */
	}
	return UW_OK;
}
/* ---- IPv6 ---- */
static int UwParseIpv6(const UwAlloc *pA,const char *z,int n,unsigned short *aOut,UwErrors *pErr,const char *zBase,int nBase,int iCtx)
{
	int pieceIndex = 0, compress = -1, p = 0;
	memset(aOut,0,sizeof(unsigned short) * 8);
	if( p < n && z[p] == ':' ){
		if( p + 1 >= n || z[p+1] != ':' ){
			UwErrAt(pA,pErr,UW_ERR_IPV6_INVALID_COMPRESSION,zBase,nBase,iCtx + p + 1);
			return UW_FAILURE;
		}
		p += 2;
		pieceIndex++;
		compress = pieceIndex;
	}
	while( p < n ){
		int value = 0, length = 0;
		if( pieceIndex == 8 ){
			UwErrAt(pA,pErr,UW_ERR_IPV6_TOO_MANY_PIECES,zBase,nBase,iCtx + p);
			return UW_FAILURE;
		}
		if( z[p] == ':' ){
			if( compress >= 0 ){
				UwErrAt(pA,pErr,UW_ERR_IPV6_MULTIPLE_COMPRESSION,zBase,nBase,iCtx + p);
				return UW_FAILURE;
			}
			p++;
			pieceIndex++;
			compress = pieceIndex;
			continue;
		}
		while( length < 4 && p < n && UwIsHex((unsigned char)z[p]) ){
			value = value * 16 + UwHexVal((unsigned char)z[p]);
			p++;
			length++;
		}
		if( p < n && z[p] == '.' ){
			int numbersSeen = 0;
			if( length == 0 ){
				UwErrAt(pA,pErr,UW_ERR_IPV4_IN_IPV6_INVALID_CODE_POINT,zBase,nBase,iCtx + p);
				return UW_FAILURE;
			}
			p -= length;
			if( pieceIndex > 6 ){
				UwErrAt(pA,pErr,UW_ERR_IPV4_IN_IPV6_TOO_MANY_PIECES,zBase,nBase,iCtx + p);
				return UW_FAILURE;
			}
			while( p < n ){
				int ipv4Piece = -1;
				if( numbersSeen > 0 ){
					if( z[p] == '.' && numbersSeen < 4 ){
						p++;
					}else{
						UwErrAt(pA,pErr,UW_ERR_IPV4_IN_IPV6_INVALID_CODE_POINT,zBase,nBase,iCtx + p);
						return UW_FAILURE;
					}
				}
				if( p >= n || !UwIsDigit((unsigned char)z[p]) ){
					UwErrAt(pA,pErr,UW_ERR_IPV4_IN_IPV6_INVALID_CODE_POINT,zBase,nBase,iCtx + p);
					return UW_FAILURE;
				}
				while( p < n && UwIsDigit((unsigned char)z[p]) ){
					int number = z[p] - '0';
					if( ipv4Piece < 0 ){
						ipv4Piece = number;
					}else if( ipv4Piece == 0 ){
						UwErrAt(pA,pErr,UW_ERR_IPV4_IN_IPV6_INVALID_CODE_POINT,zBase,nBase,iCtx + p);
						return UW_FAILURE;
					}else{
						ipv4Piece = ipv4Piece * 10 + number;
					}
					if( ipv4Piece > 255 ){
						UwErrAt(pA,pErr,UW_ERR_IPV4_IN_IPV6_OUT_OF_RANGE_PART,zBase,nBase,iCtx + p);
						return UW_FAILURE;
					}
					p++;
				}
				aOut[pieceIndex] = (unsigned short)(aOut[pieceIndex] * 0x100 + ipv4Piece);
				numbersSeen++;
				if( numbersSeen == 2 || numbersSeen == 4 ){
					pieceIndex++;
				}
			}
			if( numbersSeen != 4 ){
				UwErrAt(pA,pErr,UW_ERR_IPV4_IN_IPV6_TOO_FEW_PARTS,zBase,nBase,iCtx + p);
				return UW_FAILURE;
			}
			break;
		}else if( p < n && z[p] == ':' ){
			p++;
			if( p >= n ){
				UwErrAt(pA,pErr,UW_ERR_IPV6_INVALID_CODE_POINT,zBase,nBase,iCtx + p);
				return UW_FAILURE;
			}
		}else if( p < n ){
			UwErrAt(pA,pErr,UW_ERR_IPV6_INVALID_CODE_POINT,zBase,nBase,iCtx + p);
			return UW_FAILURE;
		}
		aOut[pieceIndex] = (unsigned short)value;
		pieceIndex++;
	}
	if( compress >= 0 ){
		int swaps = pieceIndex - compress;
		pieceIndex = 7;
		while( pieceIndex != 0 && swaps > 0 ){
			unsigned short t = aOut[pieceIndex];
			aOut[pieceIndex] = aOut[compress + swaps - 1];
			aOut[compress + swaps - 1] = t;
			pieceIndex--;
			swaps--;
		}
	}else if( pieceIndex != 8 ){
		UwErrAt(pA,pErr,UW_ERR_IPV6_TOO_FEW_PIECES,zBase,nBase,iCtx + p);
		return UW_FAILURE;
	}
	return UW_OK;
}
/* ---- hosts ---- */
static int UwIsForbiddenHost(unsigned char c)
{
	return c == 0 || c == '\t' || c == '\n' || c == '\r' || c == ' ' || c == '#' || c == '/'
		|| c == ':' || c == '<' || c == '>' || c == '?' || c == '@' || c == '[' || c == '\\'
		|| c == ']' || c == '^' || c == '|';
}
static int UwIsForbiddenDomain(unsigned char c)
{
	return UwIsForbiddenHost(c) || (c <= 0x1f) || c == '%' || c == 0x7f;
}
/*
 * The host parser. z[0..n) is the host's text, found at iCtx of zBase[0..nBase) -- the
 * cleaned input errors take their context from (php's lexbor names that copy).
 * span errors name. bNotSpecial selects the opaque-host parser.
 */
static int UwParseHost(const UwAlloc *pA,const char *z,int n,int bNotSpecial,UwUrl *pUrl,UwErrors *pErr,const char *zBase,int nBase,int iCtx,int *piNdErr)
{
	UwBuf sDomain, sAscii;
	int i, rc, iIdnaErr = 0;
	if( n > 0 && z[0] == '[' ){
		unsigned short a[8];
		if( z[n-1] != ']' ){
			UwErrAt(pA,pErr,UW_ERR_IPV6_UNCLOSED,zBase,nBase,iCtx + n - 1);   /* (its last character) */
			return UW_FAILURE;
		}
		rc = UwParseIpv6(pA,&z[1],n - 2,a,pErr,zBase,nBase,iCtx + 1);
		if( rc ){
			return rc;
		}
		pUrl->iHostType = UW_HOST_IPV6;
		memcpy(pUrl->aIpv6,a,sizeof(a));
		pUrl->sHost.n = 0;
		return UW_OK;
	}
	if( bNotSpecial ){
		/* the opaque-host parser */
		for( i = 0 ; i < n ; ++i ){
			unsigned char c = (unsigned char)z[i];
			if( UwIsForbiddenHost(c) ){
				UwErrAt(pA,pErr,UW_ERR_HOST_INVALID_CODE_POINT,zBase,nBase,iCtx + i);
				return UW_FAILURE;
			}
		}
		if( UwBufSet(pA,&pUrl->sHost,"",0) ){
			return UW_NOMEM;
		}
		for( i = 0 ; i < n ; ++i ){
			if( UwPutEncoded(pA,&pUrl->sHost,(unsigned char)z[i],UW_SET_C0) ){
				return UW_NOMEM;
			}
		}
		pUrl->iHostType = n == 0 ? UW_HOST_EMPTY : UW_HOST_OPAQUE;
		return UW_OK;
	}
	memset(&sDomain,0,sizeof(sDomain));
	memset(&sAscii,0,sizeof(sAscii));
	if( UwPercentDecode(pA,z,n,&sDomain) ){
		return UW_NOMEM;
	}
	rc = UwDomainToAscii(pA,sDomain.z ? sDomain.z : "",sDomain.n,0,(n > 0 && memchr(z,'%',(size_t)n) != 0),&sAscii,&iIdnaErr);
	UwBufRelease(pA,&sDomain);
	if( rc ){
		UwBufRelease(pA,&sAscii);
		if( rc == UW_NOMEM ){
			return rc;
		}
		/* php's lexbor logs nothing for a domain UTS #46 refuses */
		(void)iIdnaErr;
		return UW_FAILURE;
	}
	for( i = 0 ; i < sAscii.n ; ++i ){
		if( UwIsForbiddenDomain((unsigned char)sAscii.z[i]) ){
			UwErrText(pA,pErr,UW_ERR_DOMAIN_INVALID_CODE_POINT,&sAscii.z[i],sAscii.n - i);
			UwBufRelease(pA,&sAscii);
			return UW_FAILURE;
		}
	}
	if( UwEndsInNumber(sAscii.z ? sAscii.z : "",sAscii.n) ){
		unsigned int v;
		rc = UwParseIpv4(pA,sAscii.z,sAscii.n,&v,pErr,piNdErr);
		UwBufRelease(pA,&sAscii);
		if( rc ){
			return rc;
		}
		pUrl->iHostType = UW_HOST_IPV4;
		pUrl->nIpv4 = v;
		pUrl->sHost.n = 0;
		return UW_OK;
	}
	UwBufRelease(pA,&pUrl->sHost);
	pUrl->sHost = sAscii;
	pUrl->iHostType = sAscii.n == 0 ? UW_HOST_EMPTY : UW_HOST_DOMAIN;
	return UW_OK;
}
/* php's lexbor reads a lead byte's length off its high bits and takes that many
 * bytes, continuation or not; a byte in 80..BF or F8..FF stands alone */
static int UwLeadLen(unsigned char c)
{
	return c < 0x80 ? 1 : c < 0xC0 ? 0 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : c < 0xF8 ? 4 : 0;
}
/*
 * lexbor's lxb_encoding_decode_valid_utf_8_single and its _reverse twin, which its
 * URL parser trims the input with: -1 is LXB_ENCODING_DECODE_ERROR. Forward, a
 * lead byte takes its length in bytes whatever they are (a sequence the input
 * ends in the middle of is an error that consumes the rest); a byte that is no
 * lead is an error of its own. Backward, the walk skips bytes that are no lead,
 * up to four, and the lead it reaches decodes from there.
 */
static long UwLxbDecode(const char *z,int *pi,int n)
{
	int i = *pi, len = UwLeadLen((unsigned char)z[i]), k;
	long cp;
	if( len == 1 ){
		*pi = i + 1;
		return (unsigned char)z[i];
	}
	if( len == 0 ){
		*pi = i + 1;
		return -1;
	}
	if( n - i < len ){
		*pi = n;
		return -1;
	}
	cp = (unsigned char)z[i] & (len == 2 ? 0x3F : len == 3 ? 0x1F : 0x0F);
	for( k = 1 ; k < len ; ++k ){
		cp = (cp << 6) | ((unsigned char)z[i+k] & 0x7F);
	}
	*pi = i + len;
	return cp;
}
static long UwLxbDecodeReverse(const char *z,int *pEnd,int iBegin)
{
	int p = *pEnd, len, k;
	long cp;
	while( p > iBegin ){
		p--;
		len = UwLeadLen((unsigned char)z[p]);
		if( len == 1 ){
			*pEnd = p;
			return (unsigned char)z[p];
		}
		if( len > 1 ){
			if( *pEnd - p < len ){
				*pEnd = p;
				return -1;
			}
			cp = (unsigned char)z[p] & (len == 2 ? 0x3F : len == 3 ? 0x1F : 0x0F);
			for( k = 1 ; k < len ; ++k ){
				cp = (cp << 6) | ((unsigned char)z[p+k] & 0x7F);
			}
			*pEnd = p;
			return cp;
		}
		if( *pEnd - p >= 4 ){
			break;
		}
	}
	*pEnd = p;
	return -1;
}
/*
 * "c is not a URL code point and not %", for the code point at z[0..n) as php's
 * lexbor decodes it; *pnLen gets the bytes it spans. 2 says a MULTI-BYTE
 * sequence decoded to `%` (`\xC0\x25`, `\xC0\xA5`): URLUNIT_CHECK judges that one.
 */
static int UwNotUrlCodePoint(const char *z,int n,int *pnLen)
{
	unsigned char c = (unsigned char)z[0];
	unsigned int cp;
	int len, k;
	*pnLen = 1;
	if( c < 0x80 ){
		if( (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ){
			return 0;
		}
		return c == 0 || strchr("!$&'()*+,-./:;=?@_~%",c) == 0;
	}
	len = UwLeadLen(c);
	if( len == 0 ) return 1;
	cp = c & (len == 2 ? 0x1F : len == 3 ? 0x0F : 0x07);
	if( len > n ){
		*pnLen = n;
		return 1;     /* runs past the end */
	}
	for( k = 1 ; k < len ; ++k ){
		/* lexbor clears only a following byte's TOP bit (see UwLxbDecode): `\xC0D`
		 * reads as `D`, `\xC0\xFF` as DEL */
		cp = (cp << 6) | ((unsigned char)z[k] & 0x7F);
	}
	*pnLen = len;
	if( cp == '%' ) return 2;
	/* (U+0080..U+009F are out, as lexbor's table has them) */
	if( cp >= 0x80 && cp < 0xA0 ) return 1;
	if( cp < 0x80 ) return cp == 0 || (strchr("!$&'()*+,-./:;=?@_~%",(int)cp) == 0 && !((cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') || (cp >= '0' && cp <= '9')));
	if( cp >= 0xD800 && cp <= 0xDFFF ) return 1;
	if( cp > 0x10FFFF ) return 1;
	if( (cp >= 0xFDD0 && cp <= 0xFDEF) || (cp & 0xFFFE) == 0xFFFE ) return 1;
	return 0;
}
/* ---- the basic URL parser ---- */
#define S_SCHEME_START       1
#define S_SCHEME             2
#define S_NO_SCHEME          3
#define S_SPECIAL_REL_OR_AUTH 4
#define S_PATH_OR_AUTH       5
#define S_RELATIVE           6
#define S_RELATIVE_SLASH     7
#define S_SPECIAL_AUTH_SLASHES 8
#define S_SPECIAL_AUTH_IGNORE 9
#define S_AUTHORITY          10
#define S_HOST               11
#define S_HOSTNAME           12
#define S_PORT               13
#define S_FILE               14
#define S_FILE_SLASH         15
#define S_FILE_HOST          16
#define S_PATH_START         17
#define S_PATH               18
#define S_OPAQUE_PATH        19
#define S_QUERY              20
#define S_FRAGMENT           21
static int UwStateOf(int iOverride)
{
	switch( iOverride ){
	case UW_STATE_SCHEME_START: return S_SCHEME_START;
	case UW_STATE_AUTHORITY:    return S_AUTHORITY;
	case UW_STATE_HOST:         return S_HOST;
	case UW_STATE_HOSTNAME:     return S_HOSTNAME;
	case UW_STATE_PORT:         return S_PORT;
	case UW_STATE_PATH_START:   return S_PATH_START;
	case UW_STATE_QUERY:        return S_QUERY;
	case UW_STATE_FRAGMENT:     return S_FRAGMENT;
	default:                    return S_SCHEME_START;
	}
}
int UwParse(const UwAlloc *pA,const char *zIn,int nIn,const UwUrl *pBase,UwUrl *pUrl,
	int iOverride,UwErrors *pErr)
{
	char *zBuf;          /* the input, trimmed and with tab/newline removed: the copy
	                      * php's lexbor parses, whose tail every context names */
	unsigned char *aUnit; /* see below */
	const char *zCB;     /* see below */
	int nCB;
	int n = 0, iLead = 0, iTrail = nIn, i;
	int state, p, rc = UW_OK;
	int bAtSign = 0, bInsideBrackets = 0, bPasswordToken = 0, bTabSeen = 0, iUnitEnd = 0, iNdErr = -1;
	UwBuf sBuf;
	const UwAlloc *A = pA;
	/* a continuation byte of a sequence already judged is not judged again */
/* (a sequence that decoded to `%`: lexbor's path state has no `%` exception, so it
 * is always an InvalidUrlUnit there; elsewhere it is one unless two hex digits
 * follow the sequence, as for a written `%`) */
#define URLUNIT_CHECK() \
	if( p >= iUnitEnd ){ \
		int nLenU, rcU = UwNotUrlCodePoint(&zBuf[p],n - p,&nLenU); \
		if( rcU == 2 ){ \
			int qU = p + nLenU; \
			rcU = state == S_PATH || !(n - qU >= 2 && UwIsHex((unsigned char)zBuf[qU]) \
				&& UwIsHex((unsigned char)zBuf[qU + 1])); \
		} \
		if( rcU ){ ERR(UW_ERR_INVALID_URL_UNIT,0,p); } \
		iUnitEnd = p + nLenU; \
	}
#define ERR(t,f,pos) UwErrAt(A,pErr,t,zCB,nCB,pos)
	memset(&sBuf,0,sizeof(sBuf));
	{
		/* php's lexbor trims leading and trailing C0 controls and spaces by CODE
		 * POINT, as its own decoder reads them, on a fresh parse alone: a setter's
		 * value keeps a sequence it ends in the middle of (`withPath("/a\xC3")` is
		 * `/a%C3`) */
		int bTrim = iOverride == UW_STATE_NONE;
		long cp;
		if( bTrim ){
			/* lxb_url_leading_trailing, step for step: a leading multi-byte
			 * space stops the trim where a trailing one does not, and a decode
			 * error is trimmed on both ends */
			int iStart = iLead, iEnd, iTmp;
			UwUrlInit(pUrl);
			while( iLead < iTrail ){
				unsigned char c = (unsigned char)zIn[iLead];
				if( c > 0x1F && c < 0x80 && c != 0x20 ){
					break;
				}
				if( c >= 0x80 ){
					iTmp = iLead;
					cp = UwLxbDecode(zIn,&iLead,iTrail);
					if( cp > 0x1F ){
						iLead = iTmp;
						break;
					}
					continue;
				}
				iLead++;
			}
			if( iLead != iStart ){
				UwErr(A,pErr,UW_ERR_INVALID_URL_UNIT,0,iStart,nIn);
			}
			iEnd = iTrail;
			while( iEnd > iLead ){
				iTmp = iEnd;
				cp = UwLxbDecodeReverse(zIn,&iEnd,iLead);
				if( cp > 0x20 ){
					iEnd = iTmp;
					break;
				}
			}
			if( iEnd != nIn ){
				UwErr(A,pErr,UW_ERR_INVALID_URL_UNIT,0,iEnd,nIn);
			}
			iTrail = iEnd;
		}
	}
	zBuf = (char *)A->xRealloc(A->pUser,0,(size_t)(iTrail - iLead) + 1);
	aUnit = (unsigned char *)A->xRealloc(A->pUser,0,(size_t)(iTrail - iLead) + 1);
	if( zBuf == 0 || aUnit == 0 ){
		if( zBuf ) A->xRealloc(A->pUser,zBuf,0);
		if( aUnit ) A->xRealloc(A->pUser,aUnit,0);
		return UW_NOMEM;
	}
	for( i = iLead ; i < iTrail ; ++i ){
		if( zIn[i] == '\t' || zIn[i] == '\n' || zIn[i] == '\r' ){
			if( !bTabSeen ){
				UwErr(A,pErr,UW_ERR_INVALID_URL_UNIT,0,i,nIn);
				bTabSeen = 1;
			}
			continue;
		}
		zBuf[n++] = zIn[i];
	}
	zBuf[n] = 0;
	/* What a context is read from: php's lexbor makes its cleaned copy only when it
	 * had tabs or newlines to take out, and otherwise reads the input itself, on to
	 * its end -- trailing spaces included */
	zCB = bTabSeen ? zBuf : &zIn[iLead];
	nCB = bTabSeen ? n : nIn - iLead;
	/* aUnit[i] is set on a byte some earlier lead byte took into its sequence --
	 * php's lexbor takes the next bytes whatever they are */
	for( i = 0 ; i < n ; ){
		int nLen = UwLeadLen((unsigned char)zBuf[i]), k;
		aUnit[i] = 0;
		if( nLen < 2 ){
			i++;
			continue;
		}
		for( k = 1 ; k < nLen && i + k < n ; ++k ){
			aUnit[i + k] = 1;
		}
		i += k;
	}
	state = iOverride != UW_STATE_NONE ? UwStateOf(iOverride) : S_SCHEME_START;
	p = 0;
	for(;;){
		int c = p < n ? ((unsigned char)zBuf[p] | (aUnit[p] ? 0x100 : 0)) : -1;    /* -1: EOF */
		const char *zRem = &zBuf[p < n ? p + 1 : n];      /* "remaining" */
		int nRem = p < n ? n - p - 1 : 0;
		if( c >= 0x100 && (state == S_AUTHORITY || state == S_HOST || state == S_HOSTNAME
		                   || state == S_PORT || state == S_FILE_HOST) ){
			/* php's lexbor reads the authority byte by byte: no lead byte swallows
			 * what follows it there, so an `@`, `/` or `#` after one still ends
			 * its part (`https://u\xC3@h.com/` has the username `u%C3`) */
			c &= 0xFF;
		}
		switch( state ){
		case S_SCHEME_START:
			if( c >= 0 && UwIsAlpha(c) ){
				if( UwBufPutc(A,&sBuf,UwLower(c)) ) goto NoMem;
				state = S_SCHEME;
			}else if( iOverride == UW_STATE_NONE ){
				state = S_NO_SCHEME;
				p--;
			}else{
				rc = UW_FAILURE;
				goto Done;
			}
			break;
		case S_SCHEME:
			if( c >= 0 && (UwIsAlpha(c) || UwIsDigit(c) || c == '+' || c == '-' || c == '.') ){
				if( UwBufPutc(A,&sBuf,UwLower(c)) ) goto NoMem;
			}else if( c == ':' ){
				if( iOverride != UW_STATE_NONE ){
					int bNewSpecial = UwSchemeIsSpecial(sBuf.z,sBuf.n);
					if( UwIsSpecial(pUrl) != bNewSpecial ){
						rc = UW_UNCHANGED;
						goto Done;
					}
					if( (UwIncludesCredentials(pUrl) || pUrl->iPort >= 0)
					 && sBuf.n == 4 && memcmp(sBuf.z,"file",4) == 0 ){
						rc = UW_UNCHANGED;
						goto Done;
					}
					if( UwSchemeIsFile(pUrl) && pUrl->iHostType == UW_HOST_EMPTY ){
						rc = UW_UNCHANGED;
						goto Done;
					}
				}
				if( UwBufSet(A,&pUrl->sScheme,sBuf.z,sBuf.n) ) goto NoMem;
				if( iOverride != UW_STATE_NONE ){
					if( pUrl->iPort >= 0 && pUrl->iPort == UwDefaultPort(pUrl->sScheme.z,pUrl->sScheme.n) ){
						pUrl->iPort = -1;
					}
					goto Done;
				}
				sBuf.n = 0;
				if( UwSchemeIsFile(pUrl) ){
					if( !(nRem >= 2 && zRem[0] == '/' && zRem[1] == '/') ){
						ERR(UW_ERR_SPECIAL_SCHEME_MISSING_SOLIDUS,0,p + 1);
					}
					state = S_FILE;
				}else if( UwIsSpecial(pUrl) && pBase && pBase->sScheme.n == pUrl->sScheme.n
				       && memcmp(pBase->sScheme.z,pUrl->sScheme.z,(size_t)pUrl->sScheme.n) == 0 ){
					state = S_SPECIAL_REL_OR_AUTH;
				}else if( UwIsSpecial(pUrl) ){
					state = S_SPECIAL_AUTH_SLASHES;
				}else if( nRem >= 1 && zRem[0] == '/' ){
					state = S_PATH_OR_AUTH;
					p++;
				}else{
					pUrl->bOpaquePath = 1;
					UwPathClear(A,pUrl);
					if( UwPathPush(A,pUrl,"",0) ) goto NoMem;
					state = S_OPAQUE_PATH;
				}
			}else if( iOverride == UW_STATE_NONE ){
				sBuf.n = 0;
				state = S_NO_SCHEME;
				p = -1;
			}else{
				rc = UW_FAILURE;
				goto Done;
			}
			break;
		case S_NO_SCHEME:
			if( pBase == 0 || (pBase->bOpaquePath && c != '#') ){
				ERR(UW_ERR_MISSING_SCHEME_NON_RELATIVE_URL,1,p);
				rc = UW_FAILURE;
				goto Done;
			}else if( pBase->bOpaquePath && c == '#' ){
				if( UwBufSet(A,&pUrl->sScheme,pBase->sScheme.z,pBase->sScheme.n) ) goto NoMem;
				UwPathClear(A,pUrl);
				pUrl->bOpaquePath = 1;
				if( UwPathPush(A,pUrl,pBase->aSeg[0].z,pBase->aSeg[0].n) ) goto NoMem;
				pUrl->bQuery = pBase->bQuery;
				if( UwBufSet(A,&pUrl->sQuery,pBase->sQuery.z,pBase->sQuery.n) ) goto NoMem;
				pUrl->bFragment = 1;
				pUrl->sFragment.n = 0;
				state = S_FRAGMENT;
			}else if( !(pBase->sScheme.n == 4 && memcmp(pBase->sScheme.z,"file",4) == 0) ){
				state = S_RELATIVE;
				p--;
			}else{
				state = S_FILE;
				p--;
			}
			break;
		case S_SPECIAL_REL_OR_AUTH:
			if( c == '/' && nRem >= 1 && zRem[0] == '/' ){
				state = S_SPECIAL_AUTH_IGNORE;
				p++;
			}else{
				ERR(UW_ERR_SPECIAL_SCHEME_MISSING_SOLIDUS,0,p);
				state = S_RELATIVE;
				p--;
			}
			break;
		case S_PATH_OR_AUTH:
			if( c == '/' ){
				state = S_AUTHORITY;
			}else{
				state = S_PATH;
				p--;
			}
			break;
		case S_RELATIVE:
			if( UwBufSet(A,&pUrl->sScheme,pBase->sScheme.z,pBase->sScheme.n) ) goto NoMem;
			if( c == '/' ){
				state = S_RELATIVE_SLASH;
			}else if( UwIsSpecial(pUrl) && c == '\\' ){
				ERR(UW_ERR_INVALID_REVERSE_SOLIDUS,0,p + 1);   /* (php's: past it) */
				state = S_RELATIVE_SLASH;
			}else{
				int k;
				if( UwBufSet(A,&pUrl->sUser,pBase->sUser.z,pBase->sUser.n) ) goto NoMem;
				if( UwBufSet(A,&pUrl->sPass,pBase->sPass.z,pBase->sPass.n) ) goto NoMem;
				pUrl->iHostType = pBase->iHostType;
				if( UwBufSet(A,&pUrl->sHost,pBase->sHost.z,pBase->sHost.n) ) goto NoMem;
				pUrl->nIpv4 = pBase->nIpv4;
				memcpy(pUrl->aIpv6,pBase->aIpv6,sizeof(pUrl->aIpv6));
				pUrl->iPort = pBase->iPort;
				UwPathClear(A,pUrl);
				pUrl->bOpaquePath = pBase->bOpaquePath;
				for( k = 0 ; k < pBase->nSeg ; ++k ){
					if( UwPathPush(A,pUrl,pBase->aSeg[k].z,pBase->aSeg[k].n) ) goto NoMem;
				}
				pUrl->bQuery = pBase->bQuery;
				if( UwBufSet(A,&pUrl->sQuery,pBase->sQuery.z,pBase->sQuery.n) ) goto NoMem;
				if( c == '?' ){
					pUrl->bQuery = 1;
					pUrl->sQuery.n = 0;
					state = S_QUERY;
				}else if( c == '#' ){
					pUrl->bFragment = 1;
					pUrl->sFragment.n = 0;
					state = S_FRAGMENT;
				}else if( c >= 0 ){
					pUrl->bQuery = 0;
					pUrl->sQuery.n = 0;
					UwShortenPath(A,pUrl);
					state = S_PATH;
					p--;
				}
			}
			break;
		case S_RELATIVE_SLASH:
			if( UwIsSpecial(pUrl) && (c == '/' || c == '\\') ){
				if( c == '\\' ){
					ERR(UW_ERR_INVALID_REVERSE_SOLIDUS,0,p);
				}
				state = S_SPECIAL_AUTH_IGNORE;
			}else if( c == '/' ){
				state = S_AUTHORITY;
			}else{
				if( UwBufSet(A,&pUrl->sUser,pBase->sUser.z,pBase->sUser.n) ) goto NoMem;
				if( UwBufSet(A,&pUrl->sPass,pBase->sPass.z,pBase->sPass.n) ) goto NoMem;
				pUrl->iHostType = pBase->iHostType;
				if( UwBufSet(A,&pUrl->sHost,pBase->sHost.z,pBase->sHost.n) ) goto NoMem;
				pUrl->nIpv4 = pBase->nIpv4;
				memcpy(pUrl->aIpv6,pBase->aIpv6,sizeof(pUrl->aIpv6));
				pUrl->iPort = pBase->iPort;
				state = S_PATH;
				p--;
			}
			break;
		case S_SPECIAL_AUTH_SLASHES:
			if( c == '/' && nRem >= 1 && zRem[0] == '/' ){
				state = S_SPECIAL_AUTH_IGNORE;
				p++;
			}else{
				ERR(UW_ERR_SPECIAL_SCHEME_MISSING_SOLIDUS,0,p);
				state = S_SPECIAL_AUTH_IGNORE;
				p--;
			}
			break;
		case S_SPECIAL_AUTH_IGNORE:
			if( c != '/' && c != '\\' ){
				state = S_AUTHORITY;
				p--;
			}else{
				ERR(UW_ERR_SPECIAL_SCHEME_MISSING_SOLIDUS,0,p);
			}
			break;
		case S_AUTHORITY:
			if( c == '@' ){
				int k;
				ERR(UW_ERR_INVALID_CREDENTIALS,0,p);
				if( bAtSign ){
					/* prepend "%40" to buffer */
					UwBuf sTmp;
					memset(&sTmp,0,sizeof(sTmp));
					if( UwBufAppend(A,&sTmp,"%40",3) || UwBufAppend(A,&sTmp,sBuf.z,sBuf.n) ) goto NoMem;
					UwBufRelease(A,&sBuf);
					sBuf = sTmp;
				}
				bAtSign = 1;
				for( k = 0 ; k < sBuf.n ; ++k ){
					unsigned char cp = (unsigned char)sBuf.z[k];
					if( cp == ':' && !bPasswordToken ){
						bPasswordToken = 1;
						continue;
					}
					if( UwPutEncoded(A,bPasswordToken ? &pUrl->sPass : &pUrl->sUser,cp,UW_SET_USERINFO) ) goto NoMem;
				}
				sBuf.n = 0;
			}else if( c < 0 || c == '/' || c == '?' || c == '#' || (UwIsSpecial(pUrl) && c == '\\') ){
				if( bAtSign && sBuf.n == 0 ){
					ERR(UW_ERR_HOST_MISSING,1,p);
					rc = UW_FAILURE;
					goto Done;
				}
				p -= sBuf.n + 1;
				sBuf.n = 0;
				state = S_HOST;
			}else{
				if( UwBufPutc(A,&sBuf,c) ) goto NoMem;
			}
			break;
		case S_HOST:
		case S_HOSTNAME:
			if( iOverride != UW_STATE_NONE && UwSchemeIsFile(pUrl) ){
				p--;
				state = S_FILE_HOST;
			}else if( c == ':' && !bInsideBrackets ){
				if( sBuf.n == 0 ){
					ERR(UW_ERR_HOST_MISSING,1,p);
					rc = UW_FAILURE;
					goto Done;
				}
				if( iOverride == UW_STATE_HOSTNAME ){
					rc = UW_FAILURE;
					goto Done;
				}
				rc = UwParseHost(A,sBuf.z,sBuf.n,!UwIsSpecial(pUrl),pUrl,pErr,zCB,nCB,p - sBuf.n,&iNdErr);
				if( rc ) goto Done;
				sBuf.n = 0;
				state = S_PORT;
			}else if( c < 0 || c == '/' || c == '?' || c == '#' || (UwIsSpecial(pUrl) && c == '\\') ){
				p--;
				if( UwIsSpecial(pUrl) && sBuf.n == 0 ){
					ERR(UW_ERR_HOST_MISSING,1,p + 1);
					rc = UW_FAILURE;
					goto Done;
				}else if( iOverride != UW_STATE_NONE && sBuf.n == 0
				       && (UwIncludesCredentials(pUrl) || pUrl->iPort >= 0) ){
					rc = UW_UNCHANGED;
					goto Done;
				}
				rc = UwParseHost(A,sBuf.z ? sBuf.z : "",sBuf.n,!UwIsSpecial(pUrl),pUrl,pErr,zCB,nCB,p + 1 - sBuf.n,&iNdErr);
				if( rc ) goto Done;
				sBuf.n = 0;
				state = S_PATH_START;
				if( iOverride != UW_STATE_NONE ){
					goto Done;
				}
			}else{
				if( c == '[' ) bInsideBrackets = 1;
				if( c == ']' ) bInsideBrackets = 0;
				if( UwBufPutc(A,&sBuf,c) ) goto NoMem;
			}
			break;
		case S_PORT:
			if( c >= 0 && UwIsDigit(c) ){
				if( UwBufPutc(A,&sBuf,c) ) goto NoMem;
			}else if( c < 0 || c == '/' || c == '?' || c == '#' || (UwIsSpecial(pUrl) && c == '\\')
			       || iOverride != UW_STATE_NONE ){
				if( sBuf.n != 0 ){
					long v = 0;
					int k;
					for( k = 0 ; k < sBuf.n ; ++k ){
						v = v * 10 + (sBuf.z[k] - '0');
						if( v > 65535 ){
							break;
						}
					}
					if( v > 65535 ){
						ERR(UW_ERR_PORT_OUT_OF_RANGE,1,p);
						rc = UW_FAILURE;
						goto Done;
					}
					pUrl->iPort = (v == UwDefaultPort(pUrl->sScheme.z,pUrl->sScheme.n)) ? -1 : (int)v;
					sBuf.n = 0;
					if( iOverride != UW_STATE_NONE ){
						goto Done;
					}
				}
				if( iOverride != UW_STATE_NONE ){
					rc = UW_FAILURE;
					goto Done;
				}
				state = S_PATH_START;
				p--;
			}else{
				ERR(UW_ERR_PORT_INVALID,1,p);
				rc = UW_FAILURE;
				goto Done;
			}
			break;
		case S_FILE:
			if( UwBufSet(A,&pUrl->sScheme,"file",4) ) goto NoMem;
			pUrl->iHostType = UW_HOST_EMPTY;
			pUrl->sHost.n = 0;
			if( c == '/' || c == '\\' ){
				if( c == '\\' ){
					ERR(UW_ERR_INVALID_REVERSE_SOLIDUS,0,p);
				}
				state = S_FILE_SLASH;
			}else if( pBase && pBase->sScheme.n == 4 && memcmp(pBase->sScheme.z,"file",4) == 0 ){
				int k;
				pUrl->iHostType = pBase->iHostType;
				if( UwBufSet(A,&pUrl->sHost,pBase->sHost.z,pBase->sHost.n) ) goto NoMem;
				pUrl->nIpv4 = pBase->nIpv4;
				memcpy(pUrl->aIpv6,pBase->aIpv6,sizeof(pUrl->aIpv6));
				UwPathClear(A,pUrl);
				for( k = 0 ; k < pBase->nSeg ; ++k ){
					if( UwPathPush(A,pUrl,pBase->aSeg[k].z,pBase->aSeg[k].n) ) goto NoMem;
				}
				pUrl->bQuery = pBase->bQuery;
				if( UwBufSet(A,&pUrl->sQuery,pBase->sQuery.z,pBase->sQuery.n) ) goto NoMem;
				if( c == '?' ){
					pUrl->bQuery = 1;
					pUrl->sQuery.n = 0;
					state = S_QUERY;
				}else if( c == '#' ){
					pUrl->bFragment = 1;
					pUrl->sFragment.n = 0;
					state = S_FRAGMENT;
				}else if( c >= 0 ){
					pUrl->bQuery = 0;
					pUrl->sQuery.n = 0;
					if( !UwStartsWithDrive(&zBuf[p],n - p) ){
						UwShortenPath(A,pUrl);
					}else{
						ERR(UW_ERR_FILE_INVALID_WINDOWS_DRIVE_LETTER,0,p);
						UwPathClear(A,pUrl);
					}
					state = S_PATH;
					p--;
				}
			}else{
				state = S_PATH;
				p--;
			}
			break;
		case S_FILE_SLASH:
			if( c == '/' || c == '\\' ){
				if( c == '\\' ){
					ERR(UW_ERR_INVALID_REVERSE_SOLIDUS,0,p);
				}
				state = S_FILE_HOST;
			}else{
				if( pBase && pBase->sScheme.n == 4 && memcmp(pBase->sScheme.z,"file",4) == 0 ){
					pUrl->iHostType = pBase->iHostType;
					if( UwBufSet(A,&pUrl->sHost,pBase->sHost.z,pBase->sHost.n) ) goto NoMem;
					pUrl->nIpv4 = pBase->nIpv4;
					memcpy(pUrl->aIpv6,pBase->aIpv6,sizeof(pUrl->aIpv6));
					if( !UwStartsWithDrive(&zBuf[p],n - p) && pBase->nSeg > 0
					 && UwIsWinDriveLetter(pBase->aSeg[0].z,pBase->aSeg[0].n,1) ){
						UwPathClear(A,pUrl);
						if( UwPathPush(A,pUrl,pBase->aSeg[0].z,pBase->aSeg[0].n) ) goto NoMem;
					}
				}
				state = S_PATH;
				p--;
			}
			break;
		case S_FILE_HOST:
			if( c < 0 || c == '/' || c == '\\' || c == '?' || c == '#' ){
				p--;
				if( iOverride == UW_STATE_NONE && UwIsWinDriveLetter(sBuf.z,sBuf.n,0) ){
					ERR(UW_ERR_FILE_INVALID_WINDOWS_DRIVE_LETTER_HOST,0,p + 1 - sBuf.n);
					state = S_PATH;
				}else if( sBuf.n == 0 ){
					pUrl->iHostType = UW_HOST_EMPTY;
					pUrl->sHost.n = 0;
					if( iOverride != UW_STATE_NONE ){
						goto Done;
					}
					state = S_PATH_START;
				}else{
					rc = UwParseHost(A,sBuf.z,sBuf.n,!UwIsSpecial(pUrl),pUrl,pErr,zCB,nCB,p + 1 - sBuf.n,&iNdErr);
					if( rc ) goto Done;
					if( pUrl->iHostType == UW_HOST_DOMAIN && pUrl->sHost.n == 9
					 && memcmp(pUrl->sHost.z,"localhost",9) == 0 ){
						pUrl->iHostType = UW_HOST_EMPTY;
						pUrl->sHost.n = 0;
					}
					if( iOverride != UW_STATE_NONE ){
						goto Done;
					}
					sBuf.n = 0;
					state = S_PATH_START;
				}
			}else{
				if( UwBufPutc(A,&sBuf,c) ) goto NoMem;
			}
			break;
		case S_PATH_START:
			if( iNdErr >= 0 && pErr && iNdErr < pErr->n && pErr->a[iNdErr].zCtx ){
				/* what php's lexbor shows for the host's first non-decimal part here
				 * is the path buffer that reused its memory: "/" and what follows */
				char *zNew;
				int nTail = (c == '/' || c == '\\') && p + 1 < n ? nCB - (p + 1) : 0;
				zNew = (char *)A->xRealloc(A->pUser,pErr->a[iNdErr].zCtx,(size_t)nTail + 2);
				if( zNew ){
					zNew[0] = '/';
					if( nTail > 0 ) memcpy(&zNew[1],&zCB[p + 1],(size_t)nTail);
					zNew[nTail + 1] = 0;
					pErr->a[iNdErr].zCtx = zNew;
					pErr->a[iNdErr].nCtx = nTail + 1;
				}
				iNdErr = -1;
			}
			if( UwIsSpecial(pUrl) ){
				if( c == '\\' ){
					ERR(UW_ERR_INVALID_REVERSE_SOLIDUS,0,p);
				}
				state = S_PATH;
				if( c != '/' && c != '\\' ){
					p--;
				}
			}else if( iOverride == UW_STATE_NONE && c == '?' ){
				pUrl->bQuery = 1;
				pUrl->sQuery.n = 0;
				state = S_QUERY;
			}else if( iOverride == UW_STATE_NONE && c == '#' ){
				pUrl->bFragment = 1;
				pUrl->sFragment.n = 0;
				state = S_FRAGMENT;
			}else if( c >= 0 ){
				state = S_PATH;
				if( c != '/' ){
					p--;
				}
			}else if( iOverride != UW_STATE_NONE && pUrl->iHostType == UW_HOST_NULL ){
				if( UwPathPush(A,pUrl,"",0) ) goto NoMem;
			}
			break;
		case S_PATH:
			if( c < 0 || c == '/' || (UwIsSpecial(pUrl) && c == '\\')
			 || (iOverride == UW_STATE_NONE && (c == '?' || c == '#')) ){
				if( UwIsSpecial(pUrl) && c == '\\' ){
					ERR(UW_ERR_INVALID_REVERSE_SOLIDUS,0,p);
				}
				if( UwIsDoubleDot(sBuf.z,sBuf.n) ){
					UwShortenPath(A,pUrl);
					if( c != '/' && !(UwIsSpecial(pUrl) && c == '\\') ){
						if( UwPathPush(A,pUrl,"",0) ) goto NoMem;
					}
				}else if( UwIsSingleDot(sBuf.z,sBuf.n) && c != '/' && !(UwIsSpecial(pUrl) && c == '\\') ){
					if( UwPathPush(A,pUrl,"",0) ) goto NoMem;
				}else if( !UwIsSingleDot(sBuf.z,sBuf.n) ){
					if( UwSchemeIsFile(pUrl) && pUrl->nSeg == 0 && UwIsWinDriveLetter(sBuf.z,sBuf.n,0) ){
						sBuf.z[1] = ':';
					}
					if( UwPathPush(A,pUrl,sBuf.z ? sBuf.z : "",sBuf.n) ) goto NoMem;
				}
				sBuf.n = 0;
				if( c == '?' ){
					pUrl->bQuery = 1;
					pUrl->sQuery.n = 0;
					state = S_QUERY;
				}
				if( c == '#' ){
					pUrl->bFragment = 1;
					pUrl->sFragment.n = 0;
					state = S_FRAGMENT;
				}
			}else{
				URLUNIT_CHECK();
				if( c == '%' && !(nRem >= 2 && UwIsHex((unsigned char)zRem[0]) && UwIsHex((unsigned char)zRem[1])) ){
					ERR(UW_ERR_INVALID_URL_UNIT,0,p);
				}
				if( UwPutEncoded(A,&sBuf,c,UW_SET_PATH) ) goto NoMem;
			}
			break;
		case S_OPAQUE_PATH:
			if( c == '?' ){
				pUrl->bQuery = 1;
				pUrl->sQuery.n = 0;
				state = S_QUERY;
			}else if( c == '#' ){
				pUrl->bFragment = 1;
				pUrl->sFragment.n = 0;
				state = S_FRAGMENT;
			}else if( (c & 0xFF) == ' ' ){
				/* (a swallowed space too: it is no delimiter, but this rule is not
				 * one -- `foo:a\xC3 ?q` writes `%C3%20`) */
				URLUNIT_CHECK();
				if( nRem >= 1 && (zRem[0] == '?' || zRem[0] == '#') ){
					if( UwBufAppend(A,&pUrl->aSeg[0],"%20",3) ) goto NoMem;
				}else if( UwBufPutc(A,&pUrl->aSeg[0],' ') ) goto NoMem;
			}else if( c >= 0 ){
				URLUNIT_CHECK();
				if( c == '%' && !(nRem >= 2 && UwIsHex((unsigned char)zRem[0]) && UwIsHex((unsigned char)zRem[1])) ){
					ERR(UW_ERR_INVALID_URL_UNIT,0,p);
				}
				/* (a swallowed ASCII byte: judged by this set, as in S_FRAGMENT) */
				if( UwPutEncoded(A,&pUrl->aSeg[0],(c & 0xFF) < 0x80 ? (c & 0xFF) : c,UW_SET_C0) ) goto NoMem;
			}
			break;
		case S_QUERY:
			if( (iOverride == UW_STATE_NONE && c == '#') || c < 0 ){
				int k, iSet = UwIsSpecial(pUrl) ? UW_SET_SQUERY : UW_SET_QUERY;
				for( k = 0 ; k < sBuf.n ; ++k ){
					if( UwPutEncoded(A,&pUrl->sQuery,(unsigned char)sBuf.z[k],iSet) ) goto NoMem;
				}
				sBuf.n = 0;
				if( c == '#' ){
					pUrl->bFragment = 1;
					pUrl->sFragment.n = 0;
					state = S_FRAGMENT;
				}
			}else if( c >= 0 ){
				URLUNIT_CHECK();
				if( c == '%' && !(nRem >= 2 && UwIsHex((unsigned char)zRem[0]) && UwIsHex((unsigned char)zRem[1])) ){
					ERR(UW_ERR_INVALID_URL_UNIT,0,p);
				}
				if( c >= 0x100 && (c & 0xFF) >= 0x80 ){
					/* a swallowed byte is encoded now: the flush below sees plain bytes */
					if( UwPutEncoded(A,&sBuf,c,UW_SET_C0) ) goto NoMem;
				}else if( UwBufPutc(A,&sBuf,c & 0xFF) ) goto NoMem;   /* see S_FRAGMENT */
			}
			break;
		case S_FRAGMENT:
			if( c >= 0 ){
				URLUNIT_CHECK();
				if( c == '%' && !(nRem >= 2 && UwIsHex((unsigned char)zRem[0]) && UwIsHex((unsigned char)zRem[1])) ){
					ERR(UW_ERR_INVALID_URL_UNIT,0,p);
				}
				/* A swallowed ASCII byte stays swallowed (a `#` there starts nothing),
				 * but php's query and fragment encoders judge it by their own set --
				 * `\xC3z` is `%C3z` here where the path writes `%C3%7A` */
				if( UwPutEncoded(A,&pUrl->sFragment,(c & 0xFF) < 0x80 ? (c & 0xFF) : c,UW_SET_FRAGMENT) ) goto NoMem;
			}
			break;
		}
		/* the standard: after a run that leaves the pointer on EOF, stop; a state
		 * that stepped back runs again over what it gave back */
		if( p >= n ){
			break;
		}
		p++;
	}
	goto Done;
NoMem:
	rc = UW_NOMEM;
Done:
	UwBufRelease(A,&sBuf);
	A->xRealloc(A->pUser,zBuf,0);
	A->xRealloc(A->pUser,aUnit,0);
#undef ERR
	return rc;
}
/* ---- serializers ---- */
static int UwSerializeIpv6(const UwAlloc *pA,const unsigned short *a,UwBuf *pOut)
{
	int i, compress = -1, bestLen = 1, runStart = -1, runLen = 0, ignore0 = 0;
	char z[8];
	for( i = 0 ; i < 8 ; ++i ){
		if( a[i] == 0 ){
			if( runStart < 0 ){ runStart = i; runLen = 0; }
			runLen++;
			if( runLen > bestLen ){ bestLen = runLen; compress = runStart; }
		}else{
			runStart = -1;
		}
	}
	if( UwBufPutc(pA,pOut,'[') ) return UW_NOMEM;
	for( i = 0 ; i < 8 ; ++i ){
		int k, m = 0;
		static const char zHex[] = "0123456789abcdef";
		if( ignore0 && a[i] == 0 ){
			continue;
		}
		ignore0 = 0;
		if( compress == i ){
			if( UwBufAppend(pA,pOut,i == 0 ? "::" : ":",i == 0 ? 2 : 1) ) return UW_NOMEM;
			ignore0 = 1;
			continue;
		}
		for( k = 12 ; k >= 0 ; k -= 4 ){
			int d = (a[i] >> k) & 15;
			if( m == 0 && d == 0 && k > 0 ){
				continue;
			}
			z[m++] = zHex[d];
		}
		if( UwBufAppend(pA,pOut,z,m) ) return UW_NOMEM;
		if( i != 7 && UwBufPutc(pA,pOut,':') ) return UW_NOMEM;
	}
	return UwBufPutc(pA,pOut,']');
}
int UwSerializeHost(const UwAlloc *pA,const UwUrl *pUrl,int bUnicode,UwBuf *pOut)
{
	switch( pUrl->iHostType ){
	case UW_HOST_IPV4: {
		char z[16];
		int i, m = 0;
		for( i = 3 ; i >= 0 ; --i ){
			unsigned int v = (pUrl->nIpv4 >> (i * 8)) & 255;
			if( v >= 100 ) z[m++] = (char)('0' + v / 100);
			if( v >= 10 ) z[m++] = (char)('0' + (v / 10) % 10);
			z[m++] = (char)('0' + v % 10);
			if( i ) z[m++] = '.';
		}
		return UwBufAppend(pA,pOut,z,m);
	}
	case UW_HOST_IPV6:
		return UwSerializeIpv6(pA,pUrl->aIpv6,pOut);
	case UW_HOST_DOMAIN:
	case UW_HOST_OPAQUE:
		/* (php's lexbor runs an OPAQUE host through domain to Unicode too) */
		if( bUnicode ){
			return UwDomainToUnicode(pA,pUrl->sHost.z,pUrl->sHost.n,pOut);
		}
		return UwBufAppend(pA,pOut,pUrl->sHost.z,pUrl->sHost.n);
	default:
		return UW_OK;
	}
}
int UwSerializePath(const UwAlloc *pA,const UwUrl *pUrl,UwBuf *pOut)
{
	int i;
	if( pUrl->bOpaquePath ){
		return pUrl->nSeg > 0 ? UwBufAppend(pA,pOut,pUrl->aSeg[0].z,pUrl->aSeg[0].n) : UW_OK;
	}
	for( i = 0 ; i < pUrl->nSeg ; ++i ){
		if( UwBufPutc(pA,pOut,'/') || UwBufAppend(pA,pOut,pUrl->aSeg[i].z,pUrl->aSeg[i].n) ){
			return UW_NOMEM;
		}
	}
	return UW_OK;
}
int UwSerialize(const UwAlloc *pA,const UwUrl *pUrl,int bUnicode,int bNoFragment,UwBuf *pOut)
{
	int rc = 0;
	rc |= UwBufAppend(pA,pOut,pUrl->sScheme.z,pUrl->sScheme.n);
	rc |= UwBufPutc(pA,pOut,':');
	if( pUrl->iHostType != UW_HOST_NULL ){
		rc |= UwBufAppend(pA,pOut,"//",2);
		if( UwIncludesCredentials(pUrl) ){
			rc |= UwBufAppend(pA,pOut,pUrl->sUser.z,pUrl->sUser.n);
			if( pUrl->sPass.n > 0 ){
				rc |= UwBufPutc(pA,pOut,':');
				rc |= UwBufAppend(pA,pOut,pUrl->sPass.z,pUrl->sPass.n);
			}
			rc |= UwBufPutc(pA,pOut,'@');
		}
		rc |= UwSerializeHost(pA,pUrl,bUnicode,pOut);
		if( pUrl->iPort >= 0 ){
			char z[8];
			int m = 0, v = pUrl->iPort, k;
			char t[8];
			do{ t[m++] = (char)('0' + v % 10); v /= 10; }while( v );
			for( k = 0 ; k < m ; ++k ) z[k] = t[m - 1 - k];
			rc |= UwBufPutc(pA,pOut,':');
			rc |= UwBufAppend(pA,pOut,z,m);
		}
	}else if( !pUrl->bOpaquePath && pUrl->nSeg > 1 && pUrl->aSeg[0].n == 0 ){
		rc |= UwBufAppend(pA,pOut,"/.",2);
	}
	rc |= UwSerializePath(pA,pUrl,pOut);
	if( pUrl->bQuery ){
		rc |= UwBufPutc(pA,pOut,'?');
		rc |= UwBufAppend(pA,pOut,pUrl->sQuery.z,pUrl->sQuery.n);
	}
	if( !bNoFragment && pUrl->bFragment ){
		rc |= UwBufPutc(pA,pOut,'#');
		rc |= UwBufAppend(pA,pOut,pUrl->sFragment.z,pUrl->sFragment.n);
	}
	if( pOut->z == 0 && UwBufGrow(pA,pOut,0) ){
		return UW_NOMEM;
	}
	return rc ? UW_NOMEM : UW_OK;
}
/* ---- the URL API setters ---- */
static int UwCannotHaveCredsOrPort(const UwUrl *pUrl)
{
	return pUrl->iHostType == UW_HOST_NULL || pUrl->iHostType == UW_HOST_EMPTY || UwSchemeIsFile(pUrl);
}
int UwSetScheme(const UwAlloc *pA,UwUrl *pUrl,const char *z,int n,UwErrors *pErr)
{
	UwBuf s;
	int rc;
	memset(&s,0,sizeof(s));
	if( UwBufAppend(pA,&s,z,n) || UwBufPutc(pA,&s,':') ){
		UwBufRelease(pA,&s);
		return UW_NOMEM;
	}
	rc = UwParse(pA,s.z,s.n,0,pUrl,UW_STATE_SCHEME_START,pErr);
	UwBufRelease(pA,&s);
	return rc;
}
int UwSetUsername(const UwAlloc *pA,UwUrl *pUrl,const char *z,int n)
{
	int i;
	if( UwCannotHaveCredsOrPort(pUrl) ){
		return UW_UNCHANGED;
	}
	pUrl->sUser.n = 0;
	if( UwBufGrow(pA,&pUrl->sUser,0) ) return UW_NOMEM;
	pUrl->sUser.z[0] = 0;
	for( i = 0 ; i < n ; ++i ){
		if( UwPutEncoded(pA,&pUrl->sUser,(unsigned char)z[i],UW_SET_USERINFO) ) return UW_NOMEM;
	}
	return UW_OK;
}
int UwSetPassword(const UwAlloc *pA,UwUrl *pUrl,const char *z,int n)
{
	int i;
	if( UwCannotHaveCredsOrPort(pUrl) ){
		return UW_UNCHANGED;
	}
	pUrl->sPass.n = 0;
	if( UwBufGrow(pA,&pUrl->sPass,0) ) return UW_NOMEM;
	pUrl->sPass.z[0] = 0;
	for( i = 0 ; i < n ; ++i ){
		if( UwPutEncoded(pA,&pUrl->sPass,(unsigned char)z[i],UW_SET_USERINFO) ) return UW_NOMEM;
	}
	return UW_OK;
}
int UwSetHost(const UwAlloc *pA,UwUrl *pUrl,const char *z,int n,UwErrors *pErr)
{
	if( pUrl->bOpaquePath ){
		return UW_UNCHANGED;
	}
	return UwParse(pA,z,n,0,pUrl,UW_STATE_HOST,pErr);
}
int UwSetHostname(const UwAlloc *pA,UwUrl *pUrl,const char *z,int n,UwErrors *pErr)
{
	if( pUrl->bOpaquePath ){
		return UW_UNCHANGED;
	}
	return UwParse(pA,z,n,0,pUrl,UW_STATE_HOSTNAME,pErr);
}
int UwSetPort(const UwAlloc *pA,UwUrl *pUrl,const char *z,int n,UwErrors *pErr)
{
	if( UwCannotHaveCredsOrPort(pUrl) ){
		return UW_UNCHANGED;
	}
	if( n == 0 ){
		pUrl->iPort = -1;
		return UW_OK;
	}
	return UwParse(pA,z,n,0,pUrl,UW_STATE_PORT,pErr);
}
int UwSetPath(const UwAlloc *pA,UwUrl *pUrl,const char *z,int n,UwErrors *pErr)
{
	if( pUrl->bOpaquePath ){
		return UW_UNCHANGED;
	}
	UwPathClear(pA,pUrl);
	return UwParse(pA,z,n,0,pUrl,UW_STATE_PATH_START,pErr);
}
int UwSetQuery(const UwAlloc *pA,UwUrl *pUrl,const char *z,int n,UwErrors *pErr)
{
	if( n == 0 ){
		pUrl->bQuery = 0;
		pUrl->sQuery.n = 0;
		return UW_OK;
	}
	if( z[0] == '?' ){
		z++;
		n--;
	}
	pUrl->bQuery = 1;
	pUrl->sQuery.n = 0;
	return UwParse(pA,z,n,0,pUrl,UW_STATE_QUERY,pErr);
}
int UwSetFragment(const UwAlloc *pA,UwUrl *pUrl,const char *z,int n,UwErrors *pErr)
{
	if( n == 0 ){
		pUrl->bFragment = 0;
		pUrl->sFragment.n = 0;
		return UW_OK;
	}
	if( z[0] == '#' ){
		z++;
		n--;
	}
	pUrl->bFragment = 1;
	pUrl->sFragment.n = 0;
	return UwParse(pA,z,n,0,pUrl,UW_STATE_FRAGMENT,pErr);
}
#else
extern int phl_url_whatwg_omitted; /* (an empty unit is a warning to MSVC) */
#endif /* PH7_DISABLE_BUILTIN_FUNC */
