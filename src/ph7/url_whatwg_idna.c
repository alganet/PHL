/*
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
/*
 * The URL Standard's "domain to ASCII" and "domain to Unicode": UTS #46 processing
 * (https://www.unicode.org/reports/tr46/) with the options the standard fixes --
 * CheckHyphens off, UseSTD3ASCIIRules off, nontransitional -- except that, as
 * php's lexbor does, neither CheckBidi nor CheckJoiners is applied -- plus NFC and RFC 3492 Punycode, all written from those
 * specifications over the tables in url_whatwg_idna_data.h.
 */
#ifndef PH7_DISABLE_BUILTIN_FUNC
#include <string.h>
#include "url_whatwg.h"
#include "url_whatwg_idna_data.h"

typedef struct UwCps UwCps;
struct UwCps
{
	unsigned int *a;
	int n;
	int nCap;
};
static int CpsPush(const UwAlloc *pA,UwCps *p,unsigned int c)
{
	if( p->n >= p->nCap ){
		int nCap = p->nCap ? p->nCap * 2 : 64;
		unsigned int *a = (unsigned int *)pA->xRealloc(pA->pUser,p->a,sizeof(unsigned int) * (size_t)nCap);
		if( a == 0 ){
			return UW_NOMEM;
		}
		p->a = a;
		p->nCap = nCap;
	}
	p->a[p->n++] = c;
	return UW_OK;
}
static void CpsRelease(const UwAlloc *pA,UwCps *p)
{
	if( p->a ){
		pA->xRealloc(pA->pUser,p->a,0);
	}
	p->a = 0;
	p->n = p->nCap = 0;
}
/* ---- UTF-8 ---- */
/* Decode z[0..n): -1 on an invalid sequence */
static int Utf8Decode(const UwAlloc *pA,const unsigned char *z,int n,UwCps *pOut)
{
	int i = 0;
	while( i < n ){
		unsigned int c = z[i], cp;
		int k, len;
		if( c < 0x80 ){ cp = c; len = 1; }
		else if( c >= 0xC2 && c <= 0xDF ){ cp = c & 0x1F; len = 2; }
		else if( c >= 0xE0 && c <= 0xEF ){ cp = c & 0x0F; len = 3; }
		else if( c >= 0xF0 && c <= 0xF4 ){ cp = c & 0x07; len = 4; }
		else return -1;
		if( i + len > n ){
			return -1;
		}
		for( k = 1 ; k < len ; ++k ){
			if( (z[i+k] & 0xC0) != 0x80 ){
				return -1;
			}
			cp = (cp << 6) | (z[i+k] & 0x3F);
		}
		if( (len == 3 && (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF))) || (len == 4 && (cp < 0x10000 || cp > 0x10FFFF)) ){
			return -1;
		}
		if( CpsPush(pA,pOut,cp) ){
			return UW_NOMEM;
		}
		i += len;
	}
	return UW_OK;
}
static int Utf8Encode(const UwAlloc *pA,UwBuf *pOut,unsigned int c)
{
	char z[4];
	int n;
	if( c < 0x80 ){ z[0] = (char)c; n = 1; }
	else if( c < 0x800 ){ z[0] = (char)(0xC0 | (c >> 6)); z[1] = (char)(0x80 | (c & 0x3F)); n = 2; }
	else if( c < 0x10000 ){ z[0] = (char)(0xE0 | (c >> 12)); z[1] = (char)(0x80 | ((c >> 6) & 0x3F)); z[2] = (char)(0x80 | (c & 0x3F)); n = 3; }
	else { z[0] = (char)(0xF0 | (c >> 18)); z[1] = (char)(0x80 | ((c >> 12) & 0x3F)); z[2] = (char)(0x80 | ((c >> 6) & 0x3F)); z[3] = (char)(0x80 | (c & 0x3F)); n = 4; }
	{
		/* append through a tiny local grow */
		int nNeed = pOut->n + n + 1;
		if( nNeed > pOut->nCap ){
			int nCap = pOut->nCap ? pOut->nCap * 2 : 32;
			char *zNew;
			while( nCap < nNeed ) nCap *= 2;
			zNew = (char *)pA->xRealloc(pA->pUser,pOut->z,(size_t)nCap);
			if( zNew == 0 ) return UW_NOMEM;
			pOut->z = zNew;
			pOut->nCap = nCap;
		}
		memcpy(&pOut->z[pOut->n],z,(size_t)n);
		pOut->n += n;
		pOut->z[pOut->n] = 0;
	}
	return UW_OK;
}
/* ---- table lookups ---- */
static const UwMapRow * MapLookup(unsigned int c)
{
	int lo = 0, hi = (int)(sizeof(aUwMap) / sizeof(aUwMap[0])) - 1;
	while( lo < hi ){
		int mid = (lo + hi + 1) / 2;
		if( aUwMap[mid].nStart <= c ) lo = mid; else hi = mid - 1;
	}
	return &aUwMap[lo];
}
static int RangeVal(const unsigned int (*a)[3],int n,unsigned int c)
{
	int lo = 0, hi = n - 1;
	while( lo <= hi ){
		int mid = (lo + hi) / 2;
		if( c < a[mid][0] ) hi = mid - 1;
		else if( c > a[mid][1] ) lo = mid + 1;
		else return (int)a[mid][2];
	}
	return 0;
}
#define NROWS(a) ((int)(sizeof(a) / sizeof(a[0])))
static int Ccc(unsigned int c){ return RangeVal(aUwCcc,NROWS(aUwCcc),c); }
/* ---- NFC ---- */
#define HANGUL_SBASE 0xAC00
#define HANGUL_LBASE 0x1100
#define HANGUL_VBASE 0x1161
#define HANGUL_TBASE 0x11A7
#define HANGUL_LCOUNT 19
#define HANGUL_VCOUNT 21
#define HANGUL_TCOUNT 28
#define HANGUL_NCOUNT (HANGUL_VCOUNT * HANGUL_TCOUNT)
#define HANGUL_SCOUNT (HANGUL_LCOUNT * HANGUL_NCOUNT)
static int Decompose(const UwAlloc *pA,unsigned int c,UwCps *pOut)
{
	int lo = 0, hi = NROWS(aUwDecomp) - 1;
	if( c >= HANGUL_SBASE && c < HANGUL_SBASE + HANGUL_SCOUNT ){
		unsigned int s = c - HANGUL_SBASE;
		if( CpsPush(pA,pOut,HANGUL_LBASE + s / HANGUL_NCOUNT)
		 || CpsPush(pA,pOut,HANGUL_VBASE + (s % HANGUL_NCOUNT) / HANGUL_TCOUNT) ){
			return UW_NOMEM;
		}
		if( s % HANGUL_TCOUNT && CpsPush(pA,pOut,HANGUL_TBASE + s % HANGUL_TCOUNT) ){
			return UW_NOMEM;
		}
		return UW_OK;
	}
	while( lo <= hi ){
		int mid = (lo + hi) / 2;
		if( c < aUwDecomp[mid][0] ) hi = mid - 1;
		else if( c > aUwDecomp[mid][0] ) lo = mid + 1;
		else{
			unsigned int k;
			for( k = 0 ; k < aUwDecomp[mid][2] ; ++k ){
				if( CpsPush(pA,pOut,aUwDecompBlob[aUwDecomp[mid][1] + k]) ) return UW_NOMEM;
			}
			return UW_OK;
		}
	}
	return CpsPush(pA,pOut,c);
}
static unsigned int Compose(unsigned int a,unsigned int b)
{
	int lo = 0, hi = NROWS(aUwCompose) - 1;
	if( a >= HANGUL_LBASE && a < HANGUL_LBASE + HANGUL_LCOUNT && b >= HANGUL_VBASE && b < HANGUL_VBASE + HANGUL_VCOUNT ){
		return HANGUL_SBASE + ((a - HANGUL_LBASE) * HANGUL_VCOUNT + (b - HANGUL_VBASE)) * HANGUL_TCOUNT;
	}
	if( a >= HANGUL_SBASE && a < HANGUL_SBASE + HANGUL_SCOUNT && (a - HANGUL_SBASE) % HANGUL_TCOUNT == 0
	 && b > HANGUL_TBASE && b < HANGUL_TBASE + HANGUL_TCOUNT ){
		return a + (b - HANGUL_TBASE);
	}
	while( lo <= hi ){
		int mid = (lo + hi) / 2;
		if( a < aUwCompose[mid][0] || (a == aUwCompose[mid][0] && b < aUwCompose[mid][1]) ) hi = mid - 1;
		else if( a > aUwCompose[mid][0] || b > aUwCompose[mid][1] ) lo = mid + 1;
		else return aUwCompose[mid][2];
	}
	return 0;
}
static int Nfc(const UwAlloc *pA,const UwCps *pIn,UwCps *pOut)
{
	UwCps d;
	int i, j, iStarter = -1, lastCcc;
	memset(&d,0,sizeof(d));
	for( i = 0 ; i < pIn->n ; ++i ){
		if( Decompose(pA,pIn->a[i],&d) ){
			CpsRelease(pA,&d);
			return UW_NOMEM;
		}
	}
	/* canonical ordering: a stable insertion sort over each run of non-starters --
	 * except that php's lexbor leaves a string made of nothing BUT non-starters in
	 * the order it came */
	for( i = 0 ; i < d.n && Ccc(d.a[i]) != 0 ; ++i );
	for( i = i < d.n ? 1 : d.n ; i < d.n ; ++i ){
		int c = Ccc(d.a[i]);
		if( c == 0 ) continue;
		for( j = i ; j > 0 && Ccc(d.a[j-1]) > c ; --j ){
			unsigned int t = d.a[j];
			d.a[j] = d.a[j-1];
			d.a[j-1] = t;
		}
	}
	/* canonical composition (UAX #15): a character composes with the last starter
	 * unless something between them blocks it */
	pOut->n = 0;
	lastCcc = 0;
	for( i = 0 ; i < d.n ; ++i ){
		unsigned int c = d.a[i];
		int cc = Ccc(c);
		if( iStarter >= 0 && (lastCcc < cc || lastCcc == 0) ){
			unsigned int comp = Compose(pOut->a[iStarter],c);
			if( comp ){
				pOut->a[iStarter] = comp;
				continue;
			}
		}
		if( cc == 0 ){
			iStarter = pOut->n;
		}
		lastCcc = cc;
		if( CpsPush(pA,pOut,c) ){
			CpsRelease(pA,&d);
			return UW_NOMEM;
		}
	}
	CpsRelease(pA,&d);
	return UW_OK;
}
/* ---- Punycode (RFC 3492) ---- */
#define PC_BASE 36
#define PC_TMIN 1
#define PC_TMAX 26
#define PC_SKEW 38
#define PC_DAMP 700
#define PC_IBIAS 72
#define PC_IN 128
static unsigned int PcAdapt(unsigned int delta,unsigned int numpoints,int first)
{
	unsigned int k = 0;
	delta = first ? delta / PC_DAMP : delta / 2;
	delta += delta / numpoints;
	while( delta > ((PC_BASE - PC_TMIN) * PC_TMAX) / 2 ){
		delta /= PC_BASE - PC_TMIN;
		k += PC_BASE;
	}
	return k + (PC_BASE - PC_TMIN + 1) * delta / (delta + PC_SKEW);
}
static int PcDigit(unsigned int d)
{
	return (int)(d < 26 ? 'a' + d : '0' + d - 26);
}
static int PunyEncode(const UwAlloc *pA,const unsigned int *a,int n,UwBuf *pOut)
{
	unsigned int nn = PC_IN, delta = 0, bias = PC_IBIAS, h, b, m;
	int j;
	for( j = 0 ; j < n ; ++j ){
		if( a[j] < 0x80 && Utf8Encode(pA,pOut,a[j]) ) return UW_NOMEM;
	}
	h = b = 0;
	for( j = 0 ; j < n ; ++j ){
		if( a[j] < 0x80 ) b++;
	}
	h = b;
	if( b > 0 && Utf8Encode(pA,pOut,'-') ) return UW_NOMEM;
	while( h < (unsigned int)n ){
		m = 0xFFFFFFFF;
		for( j = 0 ; j < n ; ++j ){
			if( a[j] >= nn && a[j] < m ) m = a[j];
		}
		if( m - nn > (0xFFFFFFFF - delta) / (h + 1) ) return UW_FAILURE;
		delta += (m - nn) * (h + 1);
		nn = m;
		for( j = 0 ; j < n ; ++j ){
			if( a[j] < nn ){
				if( ++delta == 0 ) return UW_FAILURE;
			}
			if( a[j] == nn ){
				unsigned int q = delta, k;
				for( k = PC_BASE ; ; k += PC_BASE ){
					unsigned int t = k <= bias ? PC_TMIN : (k >= bias + PC_TMAX ? PC_TMAX : k - bias);
					if( q < t ) break;
					if( Utf8Encode(pA,pOut,(unsigned int)PcDigit(t + (q - t) % (PC_BASE - t))) ) return UW_NOMEM;
					q = (q - t) / (PC_BASE - t);
				}
				if( Utf8Encode(pA,pOut,(unsigned int)PcDigit(q)) ) return UW_NOMEM;
				bias = PcAdapt(delta,h + 1,h == b);
				delta = 0;
				h++;
			}
		}
		delta++;
		nn++;
	}
	return UW_OK;
}
static int PunyDecode(const UwAlloc *pA,const unsigned int *a,int n,UwCps *pOut)
{
	unsigned int nn = PC_IN, i = 0, bias = PC_IBIAS;
	int b = 0, j, in;
	for( j = 0 ; j < n ; ++j ){
		if( a[j] == '-' ) b = j;
	}
	pOut->n = 0;
	for( j = 0 ; j < b ; ++j ){
		if( a[j] >= 0x80 ) return UW_FAILURE;
		if( CpsPush(pA,pOut,a[j]) ) return UW_NOMEM;
	}
	for( in = b > 0 ? b + 1 : 0 ; in < n ; ){
		unsigned int oldi = i, w = 1, k;
		for( k = PC_BASE ; ; k += PC_BASE ){
			unsigned int c, digit, t;
			if( in >= n ) return UW_FAILURE;
			c = a[in++];
			if( c >= '0' && c <= '9' ) digit = c - '0' + 26;
			else if( c >= 'a' && c <= 'z' ) digit = c - 'a';
			else if( c >= 'A' && c <= 'Z' ) digit = c - 'A';
			else return UW_FAILURE;
			if( digit > (0xFFFFFFFF - i) / w ) return UW_FAILURE;
			i += digit * w;
			t = k <= bias ? PC_TMIN : (k >= bias + PC_TMAX ? PC_TMAX : k - bias);
			if( digit < t ) break;
			if( w > 0xFFFFFFFF / (PC_BASE - t) ) return UW_FAILURE;
			w *= PC_BASE - t;
		}
		bias = PcAdapt(i - oldi,(unsigned int)pOut->n + 1,oldi == 0);
		if( i / ((unsigned int)pOut->n + 1) > 0xFFFFFFFF - nn ) return UW_FAILURE;
		nn += i / ((unsigned int)pOut->n + 1);
		i %= (unsigned int)pOut->n + 1;
		if( nn > 0x10FFFF || (nn >= 0xD800 && nn <= 0xDFFF) ) return UW_FAILURE;
		if( CpsPush(pA,pOut,0) ) return UW_NOMEM;
		memmove(&pOut->a[i + 1],&pOut->a[i],sizeof(unsigned int) * (size_t)(pOut->n - 1 - (int)i));
		pOut->a[i] = nn;
		i++;
	}
	return UW_OK;
}
/* ---- UTS #46 ---- */
static int StatusValid(unsigned int c)
{
	const UwMapRow *pRow = MapLookup(c);
	return pRow->iStatus == UW_MAP_VALID || pRow->iStatus == UW_MAP_DEVIATION
		|| (pRow->iStatus == UW_MAP_STD3 && pRow->nLen == 0);
}
/* the validity criteria (UTS #46 section 4.1) with the URL Standard's options */
static int LabelValid(const UwAlloc *pA,const unsigned int *a,int n,int bDecoded)
{
	int i;
	if( n == 0 ) return 1;
	if( bDecoded ){
		UwCps sIn, sNfc;
		int bSame;
		sIn.a = (unsigned int *)a; sIn.n = n; sIn.nCap = n;
		memset(&sNfc,0,sizeof(sNfc));
		if( Nfc(pA,&sIn,&sNfc) ){
			return -1;
		}
		bSame = sNfc.n == n && memcmp(sNfc.a,a,sizeof(unsigned int) * (size_t)n) == 0;
		CpsRelease(pA,&sNfc);
		if( !bSame ) return 0;
		if( n >= 4 && a[0] == 'x' && a[1] == 'n' && a[2] == '-' && a[3] == '-' ) return 0;
	}
	/* php's lexbor checks neither a leading combining mark, nor CONTEXTJ, nor the
	 * Bidi Rule: only the code points themselves */
	for( i = 0 ; i < n ; ++i ){
		if( a[i] == '.' || !StatusValid(a[i]) ) return 0;
	}
	return 1;
}
/*
 * UTS #46 processing (mapping, normalization, conversion, validation) of z[0..n).
 * The labels come back in pLabels with every xn-- label decoded; *pbErr says
 * whether any step recorded an error.
 */
static int Uts46Process(const UwAlloc *pA,const char *z,int n,UwCps *pOut,int *pbErr)
{
	UwCps sIn, sMapped;
	int i, rc, iStart;
	memset(&sIn,0,sizeof(sIn));
	memset(&sMapped,0,sizeof(sMapped));
	*pbErr = 0;
	rc = Utf8Decode(pA,(const unsigned char *)z,n,&sIn);
	if( rc ){
		CpsRelease(pA,&sIn);
		if( rc == UW_NOMEM ) return rc;
		*pbErr = 1;
		return UW_OK;
	}
	for( i = 0 ; i < sIn.n ; ++i ){
		const UwMapRow *pRow = MapLookup(sIn.a[i]);
		switch( pRow->iStatus ){
		case UW_MAP_IGNORED:
			break;
		case UW_MAP_MAPPED:
		case UW_MAP_STD3:
			if( pRow->nLen ){
				UwCps sM;
				int k;
				memset(&sM,0,sizeof(sM));
				Utf8Decode(pA,&aUwMapBlob[pRow->iOff],pRow->nLen,&sM);
				for( k = 0 ; k < sM.n ; ++k ){
					if( CpsPush(pA,&sMapped,sM.a[k]) ){ CpsRelease(pA,&sM); goto NoMem; }
				}
				CpsRelease(pA,&sM);
				break;
			}
			if( CpsPush(pA,&sMapped,sIn.a[i]) ) goto NoMem;
			break;
		case UW_MAP_DISALLOWED:
			*pbErr = 1;
			if( CpsPush(pA,&sMapped,sIn.a[i]) ) goto NoMem;
			break;
		default:
			if( CpsPush(pA,&sMapped,sIn.a[i]) ) goto NoMem;
			break;
		}
	}
	CpsRelease(pA,&sIn);
	if( Nfc(pA,&sMapped,pOut) ) goto NoMem;
	CpsRelease(pA,&sMapped);
	/* break into labels; decode and validate each in place */
	{
		UwCps sRes;
		memset(&sRes,0,sizeof(sRes));
		iStart = 0;
		for( i = 0 ; i <= pOut->n ; ++i ){
			if( i == pOut->n || pOut->a[i] == '.' ){
				const unsigned int *aL = &pOut->a[iStart];
				int nL = i - iStart, k, bDecoded = 0;
				UwCps sDec;
				memset(&sDec,0,sizeof(sDec));
				if( nL >= 4 && aL[0] == 'x' && aL[1] == 'n' && aL[2] == '-' && aL[3] == '-' ){
					for( k = 0 ; k < nL ; ++k ){
						if( aL[k] >= 0x80 ) *pbErr = 1;
					}
					rc = PunyDecode(pA,&aL[4],nL - 4,&sDec);
					if( rc == UW_NOMEM ){ CpsRelease(pA,&sDec); CpsRelease(pA,&sRes); return rc; }
					if( rc ){
						*pbErr = 1;
						CpsRelease(pA,&sDec);
						for( k = 0 ; k < nL ; ++k ){
							if( CpsPush(pA,&sRes,aL[k]) ){ CpsRelease(pA,&sRes); return UW_NOMEM; }
						}
						goto NextLabel;
					}
					aL = sDec.a;
					nL = sDec.n;
					bDecoded = 1;
				}
				rc = LabelValid(pA,aL,nL,bDecoded);
				if( rc < 0 ){ CpsRelease(pA,&sDec); CpsRelease(pA,&sRes); return UW_NOMEM; }
				if( rc == 0 ) *pbErr = 1;
				for( k = 0 ; k < nL ; ++k ){
					if( CpsPush(pA,&sRes,aL[k]) ){ CpsRelease(pA,&sDec); CpsRelease(pA,&sRes); return UW_NOMEM; }
				}
				CpsRelease(pA,&sDec);
NextLabel:
				if( i < pOut->n && CpsPush(pA,&sRes,'.') ){ CpsRelease(pA,&sRes); return UW_NOMEM; }
				iStart = i + 1;
			}
		}
		CpsRelease(pA,pOut);
		*pOut = sRes;
	}
	return UW_OK;
NoMem:
	CpsRelease(pA,&sIn);
	CpsRelease(pA,&sMapped);
	return UW_NOMEM;
}
int UwDomainToAscii(const UwAlloc *pA,const char *z,int n,int bBeStrict,int bKeepCase,UwBuf *pOut,int *piErr)
{
	UwCps sLab;
	int i, rc, bErr, bAscii = 1, bXn = 0, iStart;
	(void)bBeStrict;
	*piErr = 0;
	for( i = 0 ; i < n ; ++i ){
		if( (unsigned char)z[i] >= 0x80 ) bAscii = 0;
	}
	/* (php's lexbor takes the shortcut only when "xn--" appears nowhere at all) */
	for( i = 0 ; i + 3 < n ; ++i ){
		if( (z[i] | 0x20) == 'x' && (z[i+1] | 0x20) == 'n' && z[i+2] == '-' && z[i+3] == '-' ){
			bXn = 1;
		}
	}
	pOut->n = 0;
	if( bAscii && !bXn ){
		/* the standard's shortcut: ASCII lowercasing (php keeps a percent-decoded
		 * host's case) */
		for( i = 0 ; i < n ; ++i ){
			unsigned int c = (unsigned char)z[i];
			if( !bKeepCase && c >= 'A' && c <= 'Z' ) c |= 0x20;
			if( Utf8Encode(pA,pOut,c) ) return UW_NOMEM;
		}
		if( pOut->z == 0 && Utf8Encode(pA,pOut,0) == UW_OK ) pOut->n = 0;
		return UW_OK;
	}
	memset(&sLab,0,sizeof(sLab));
	rc = Uts46Process(pA,z,n,&sLab,&bErr);
	if( rc ){
		CpsRelease(pA,&sLab);
		return rc;
	}
	if( bErr ){
		CpsRelease(pA,&sLab);
		*piErr = UW_ERR_DOMAIN_TO_ASCII + 1;
		return UW_FAILURE;
	}
	iStart = 0;
	for( i = 0 ; i <= sLab.n ; ++i ){
		if( i == sLab.n || sLab.a[i] == '.' ){
			int k, bNonAscii = 0;
			for( k = iStart ; k < i ; ++k ){
				if( sLab.a[k] >= 0x80 ) bNonAscii = 1;
			}
			if( bNonAscii ){
				if( Utf8Encode(pA,pOut,'x') || Utf8Encode(pA,pOut,'n') || Utf8Encode(pA,pOut,'-') || Utf8Encode(pA,pOut,'-') ){
					CpsRelease(pA,&sLab);
					return UW_NOMEM;
				}
				rc = PunyEncode(pA,&sLab.a[iStart],i - iStart,pOut);
				if( rc ){
					CpsRelease(pA,&sLab);
					if( rc == UW_FAILURE ) *piErr = UW_ERR_DOMAIN_TO_ASCII + 1;
					return rc;
				}
			}else{
				for( k = iStart ; k < i ; ++k ){
					if( Utf8Encode(pA,pOut,sLab.a[k]) ){ CpsRelease(pA,&sLab); return UW_NOMEM; }
				}
			}
			if( i < sLab.n && Utf8Encode(pA,pOut,'.') ){ CpsRelease(pA,&sLab); return UW_NOMEM; }
			iStart = i + 1;
		}
	}
	CpsRelease(pA,&sLab);
	if( pOut->n == 0 ){
		*piErr = UW_ERR_DOMAIN_TO_ASCII + 1;
		return UW_FAILURE;
	}
	return UW_OK;
}
int UwDomainToUnicode(const UwAlloc *pA,const char *z,int n,UwBuf *pOut)
{
	UwCps sLab;
	int i, rc, bErr;
	memset(&sLab,0,sizeof(sLab));
	rc = Uts46Process(pA,z,n,&sLab,&bErr);
	if( rc ){
		CpsRelease(pA,&sLab);
		return rc;
	}
	for( i = 0 ; i < sLab.n ; ++i ){
		if( Utf8Encode(pA,pOut,sLab.a[i]) ){
			CpsRelease(pA,&sLab);
			return UW_NOMEM;
		}
	}
	CpsRelease(pA,&sLab);
	return UW_OK;
}
#else
extern int phl_url_whatwg_idna_omitted; /* (an empty unit is a warning to MSVC) */
#endif /* PH7_DISABLE_BUILTIN_FUNC */
