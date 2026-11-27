/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
#include <stdlib.h>  /* strtod */
#include <math.h>    /* HUGE_VAL */
#include <errno.h>   /* ERANGE (strtod range-error signal) */
/*
 * Section:
 *    Parsing/classification functions: filter_var, CSV, strip_tags,
 *    parse_ini_string, the ctype_* family and URL/base64 coding.
 * Status:
 *    Stable.
 */
#ifndef PH7_DISABLE_BUILTIN_FUNC
#define PH7_NEED_BUILTIN_REG 1
#endif
#ifndef PH7_DISABLE_DISK_IO
#define PH7_NEED_FMT_AND_INI 1
#endif
#ifdef PH7_NEED_BUILTIN_REG
/*
 * filter_var() — input validation and sanitization (the ext/filter API).
 *
 * Filter and flag identifiers (values match PHP 8.5; the constants themselves
 * are registered in constant.c). The validate filters are hand-rolled rather
 * than delegating to SyStrToInt64/SyStrToReal: the former silently skips leading
 * zeros and cannot signal overflow, and the latter treats ',' as a decimal point
 * unconditionally — neither matches PHP's filter semantics.
 */
#define FV_VALIDATE_INT     257
#define FV_VALIDATE_BOOLEAN 258
#define FV_VALIDATE_FLOAT   259
#define FV_VALIDATE_REGEXP  272
#define FV_VALIDATE_URL     273
#define FV_VALIDATE_EMAIL   274
#define FV_VALIDATE_IP      275
#define FV_VALIDATE_MAC     276
#define FV_VALIDATE_DOMAIN  277
#define FV_SANITIZE_STRING             513
#define FV_SANITIZE_ENCODED            514
#define FV_SANITIZE_SPECIAL_CHARS      515
#define FV_DEFAULT          516 /* == FILTER_UNSAFE_RAW: pass the value through */
#define FV_SANITIZE_EMAIL   517
#define FV_SANITIZE_URL     518
#define FV_SANITIZE_NUMBER_INT   519
#define FV_SANITIZE_NUMBER_FLOAT 520
#define FV_SANITIZE_FULL_SPECIAL_CHARS 522
#define FV_SANITIZE_ADD_SLASHES        523
#define FV_CALLBACK                    1024
#define FV_FLAG_ALLOW_OCTAL  1
#define FV_FLAG_ALLOW_HEX    2
#define FV_FLAG_STRIP_LOW    4
#define FV_FLAG_STRIP_HIGH   8
#define FV_FLAG_ENCODE_LOW   16
#define FV_FLAG_ENCODE_HIGH  32
#define FV_FLAG_ENCODE_AMP   64
#define FV_FLAG_NO_ENCODE_QUOTES 128
#define FV_FLAG_EMPTY_STRING_NULL 256
#define FV_FLAG_STRIP_BACKTICK   512
#define FV_FLAG_ALLOW_FRACTION   4096
#define FV_FLAG_ALLOW_THOUSAND   8192
#define FV_FLAG_ALLOW_SCIENTIFIC 16384
#define FV_FLAG_PATH_REQUIRED  262144
#define FV_FLAG_QUERY_REQUIRED 524288
#define FV_FLAG_IPV4  1048576
/* php gives one bit three names, one per filter it belongs to. */
#define FV_FLAG_HOSTNAME      1048576
#define FV_FLAG_EMAIL_UNICODE 1048576
#define FV_FLAG_IPV6  2097152
#define FV_FLAG_NO_RES_RANGE  4194304
#define FV_FLAG_NO_PRIV_RANGE 8388608
#define FV_FLAG_GLOBAL_RANGE  536870912
#define FV_REQUIRE_ARRAY   16777216
#define FV_REQUIRE_SCALAR  33554432
#define FV_FORCE_ARRAY     67108864
#define FV_NULL_ON_FAILURE 134217728
#define FV_THROW_ON_FAILURE 268435456
/* The subset of flags the UNSAFE_RAW/DEFAULT string filter (FvSanitizeString)
 * acts on: when none are set the filter is a verbatim pass-through, so FV_DEFAULT
 * can shortcut. Keep this in sync with FvSanitizeString's flag handling. */
#define FV_FLAG_STRING_MASK (FV_FLAG_STRIP_LOW|FV_FLAG_STRIP_HIGH|FV_FLAG_STRIP_BACKTICK \
                            |FV_FLAG_ENCODE_LOW|FV_FLAG_ENCODE_HIGH|FV_FLAG_ENCODE_AMP)

/* Trim leading/trailing filter whitespace, adjusting the (*pz,*pn) view in
 * place: php's PHP_FILTER_TRIM_DEFAULT set " \t\r\v\n" -- NOT isspace(), whose
 * form feed php leaves in place (so "\f5" is no int). */
#define FV_IS_TRIM(c) ((c)==' ' || (c)=='\t' || (c)=='\r' || (c)=='\v' || (c)=='\n')
static void FvTrim(const char **pz,int *pn){
	const char *z = *pz;
	int n = *pn;
	while( n>0 && FV_IS_TRIM(z[0]) ){ z++; n--; }
	while( n>0 && FV_IS_TRIM(z[n-1]) ){ n--; }
	*pz = z; *pn = n;
}
/*
 * FILTER_VALIDATE_INT, php's php_filter_int(). Returns 1 and sets *pOut on
 * success, 0 on failure. A leading '0' decides the base BEFORE any sign is
 * looked at: "0x" with ALLOW_HEX, "0o"/"0O" or a bare leading zero with
 * ALLOW_OCTAL, and otherwise only "0" itself -- so a sign is decimal-only
 * ("-0x1f" and "-07" fail). Hex and octal read UNSIGNED 64 bits, which is why
 * "0xffffffffffffffff" answers -1, as in php. Decimal is a sign, then 0 alone
 * or 1..9 and at most 19 more digits, overflow-checked in its own sign.
 */
static int FvValidateInt(const char *z,int n,int flags,ph7_int64 *pOut){
	int neg = 0, i;
	sxu64 u = 0;
	FvTrim(&z,&n);
	if( n==0 ){ return 0; }
	if( z[0]=='0' ){
		z++; n--;
		if( (flags & FV_FLAG_ALLOW_HEX) && n>0 && (z[0]=='x' || z[0]=='X') ){
			z++; n--;
			if( n==0 ){ return 0; }
			for( i=0; i<n; i++ ){
				int h = SyHexToint((unsigned char)z[i]);
				if( h<0 ){ return 0; }
				if( u > 0xFFFFFFFFFFFFFFFFULL/16 || u*16 > 0xFFFFFFFFFFFFFFFFULL - (sxu64)h ){ return 0; }
				u = u*16 + (sxu64)h;
			}
		}else if( flags & FV_FLAG_ALLOW_OCTAL ){
			if( n>0 && (z[0]=='o' || z[0]=='O') ){
				z++; n--;
				if( n==0 ){ return 0; }
			}
			for( i=0; i<n; i++ ){
				sxu64 d = (sxu64)(z[i]-'0');
				if( z[i]<'0' || z[i]>'7' ){ return 0; }
				if( u > 0xFFFFFFFFFFFFFFFFULL/8 || u*8 > 0xFFFFFFFFFFFFFFFFULL - d ){ return 0; }
				u = u*8 + d;
			}
		}else if( n!=0 ){
			return 0;   /* a leading zero is not decimal */
		}
		*pOut = (ph7_int64)u;   /* (two's complement, as php's cast) */
		return 1;
	}
	if( z[0]=='+' || z[0]=='-' ){ neg = (z[0]=='-'); z++; n--; }
	if( n==1 && z[0]=='0' ){ *pOut = 0; return 1; }   /* "+0" and "-0" */
	if( n==0 || z[0]<'1' || z[0]>'9' ){ return 0; }
	if( n-1 > 19 ){ return 0; }   /* php's MAX_LENGTH_OF_LONG screen */
	for( i=0; i<n; i++ ){
		if( !SyisDigit((unsigned char)z[i]) ){ return 0; }
		if( u > (0xFFFFFFFFFFFFFFFFULL - (sxu64)(z[i]-'0'))/10 ){ return 0; }
		u = u*10 + (sxu64)(z[i]-'0');
	}
	if( neg ){
		if( u > 0x8000000000000000ULL ){ return 0; }
		*pOut = (ph7_int64)(0ULL - u); /* two's-complement negate in unsigned space */
	}else{
		if( u > 0x7FFFFFFFFFFFFFFFULL ){ return 0; }
		*pOut = (ph7_int64)u;
	}
	return 1;
}
/* Is byte c one of the nSep thousand separators in zSep? */
static int FvIsThousandSep(const char *zSep,int nSep,int c){
	int i;
	for( i=0; i<nSep; i++ ){
		if( (unsigned char)zSep[i] == (unsigned char)c ){ return 1; }
	}
	return 0;
}
/*
 * FILTER_VALIDATE_FLOAT. Returns 1 and sets *pOut on success, 0 on failure.
 *
 * decSep is the byte that separates the fractional part (php's "decimal" option,
 * '.' by default) and zSep[0..nSep) the set that may group the INTEGER part when
 * FILTER_FLAG_ALLOW_THOUSAND is set (php's "thousand" option, "',." by default).
 * The two sets overlap by default, and php tests the decimal separator FIRST —
 * which is why `decimal => ','` leaves '.' working as a group separator.
 *
 * The number is normalized into zBuf as a plain C double literal (separators
 * dropped, decSep rewritten to '.') and handed to strtod.
 */
static int FvValidateFloat(const char *z,int n,int flags,int decSep,
                           const char *zSep,int nSep,double *pOut){
	/* decSep is a BYTE value (0..255): a separator above 127 — php takes any
	 * single byte, including one out of a UTF-8 sequence — must not be compared
	 * against a sign-extended char. */
	char zBuf[512];
	int i = 0, m = 0, seenDigit = 0, grouped = 0, nGroup = 0, runLen;
	int hasExp = 0, expNonZero = 0, hasDot = 0;
	double d = 0;
	FvTrim(&z,&n);
	/* Bound the input: zBuf[512] holds the separator-stripped copy, and the cap
	 * also rejects the pathological 500+ digit floats PHP refuses. */
	if( n==0 || n>500 ){ return 0; }
	if( i<n && (z[i]=='+'||z[i]=='-') ){ zBuf[m++] = z[i]; i++; }
	/* The integer part: digit runs, optionally separated by a thousand separator.
	 * A separator anywhere means the runs must GROUP — a leading run of 1..3
	 * digits then runs of exactly 3 ("1,000" and "1'234,567" ok, "1,5" and
	 * "1234,567" rejected); with no separator the run is any length at all
	 * (including zero, which is how ".5" parses). */
	for(;;){
		runLen = 0;
		while( i<n && SyisDigit((unsigned char)z[i]) ){ zBuf[m++] = z[i]; i++; runLen++; }
		if( runLen>0 ){ seenDigit = 1; }
		if( i<n && (unsigned char)z[i]!=decSep && (flags & FV_FLAG_ALLOW_THOUSAND)
		 && FvIsThousandSep(zSep,nSep,z[i]) ){
			if( nGroup==0 ){ if( runLen<1 || runLen>3 ){ return 0; } }
			else if( runLen!=3 ){ return 0; }
			grouped = 1; nGroup++;
			i++;                       /* drop the separator itself */
			continue;
		}
		if( grouped && runLen!=3 ){ return 0; } /* the run that closes a grouped number */
		break;
	}
	if( i<n && (unsigned char)z[i]==decSep ){
		zBuf[m++] = '.';
		hasDot = 1;
		i++;
		while( i<n && SyisDigit((unsigned char)z[i]) ){ zBuf[m++] = z[i]; i++; seenDigit = 1; }
	}
	if( !seenDigit ){ return 0; }
	if( i<n && (z[i]=='e'||z[i]=='E') ){
		zBuf[m++] = z[i];
		i++;
		if( i<n && (z[i]=='+'||z[i]=='-') ){ zBuf[m++] = z[i]; i++; }
		if( i>=n || !SyisDigit((unsigned char)z[i]) ){ return 0; }
		while( i<n && SyisDigit((unsigned char)z[i]) ){
			if( z[i]!='0' ){ expNonZero = 1; }
			zBuf[m++] = z[i]; i++;
		}
		hasExp = 1;
	}
	if( i!=n ){ return 0; } /* trailing junk */
	/* The grammar above guarantees zBuf[0..m) is a clean ASCII decimal float (no hex /
	 * inf / nan / trailing junk), so it is safe to hand to libc strtod, which — unlike
	 * SyStrToReal (15 sig-digits + exponent clamped to 308, so it silently saturates
	 * overflowing magnitudes to a finite value) — is overflow/underflow-aware and
	 * correctly rounded. Every byte written to zBuf consumed one input byte, so
	 * m <= n <= 500 < sizeof(zBuf) and the NUL below is in range.
	 * Matches PHP 8.5 byte-for-byte: reject overflow (-> +/-INF) and total underflow
	 * (-> 0.0), keep subnormals (nonzero, errno==ERANGE) and a genuine "0" (errno==0). */
	zBuf[m] = 0;
	errno = 0;
	d = strtod(zBuf,0);
	if( errno == ERANGE && (d == HUGE_VAL || d == -HUGE_VAL || d == 0.0) ){
		return 0;
	}
	/* php's own strtod reports a zero answer carrying a non-zero EXPONENT as an
	 * underflow, where glibc's leaves errno alone: "0e1", "0.e5" and ".0e5" are
	 * refused while "0", "0.0" and "0e0" are the float zero. */
	if( d == 0.0 && hasExp && expNonZero ){ return 0; }
	/* An INTEGER-shaped literal is answered through php's long path, which has no
	 * signed zero: "-0" is the float +0.0 where "-0.0" and "-0e0" stay negative. */
	if( d == 0.0 && !hasDot && !hasExp ){ d = 0.0; }
	*pOut = d;
	return 1;
}
/* FILTER_VALIDATE_BOOLEAN. Returns 1 if the string is recognized (sets *pBool),
 * 0 if it is unrecognized (the failure path). "0"/"false"/"" are recognized as
 * false, NOT failures. */
static int FvValidateBool(const char *z,int n,int *pBool){
	FvTrim(&z,&n);
	if( (n==1 && z[0]=='1') || (n==4 && SyStrnicmp(z,"true",4)==0)
	    || (n==2 && SyStrnicmp(z,"on",2)==0) || (n==3 && SyStrnicmp(z,"yes",3)==0) ){
		*pBool = 1; return 1;
	}
	if( n==0 || (n==1 && z[0]=='0') || (n==5 && SyStrnicmp(z,"false",5)==0)
	    || (n==3 && SyStrnicmp(z,"off",3)==0) || (n==2 && SyStrnicmp(z,"no",2)==0) ){
		*pBool = 0; return 1;
	}
	return 0;
}
/* IPv4 dotted-quad: exactly 4 octets 0..255, no leading zeros. The four octets
 * land in aOut[] (which the range flags below read); pass 0 to only validate. */
static int FvValidateIp4(const char *z,int n,unsigned char *aOut){
	int i = 0, parts = 0;
	while( i<n ){
		int val = 0, digits = 0, start = i;
		while( i<n && SyisDigit((unsigned char)z[i]) ){
			val = val*10 + (z[i]-'0');
			if( val>255 ){ return 0; }
			digits++; i++;
		}
		if( digits==0 || digits>3 ){ return 0; }
		if( digits>1 && z[start]=='0' ){ return 0; } /* leading zero */
		if( parts>3 ){ return 0; }
		if( aOut ){ aOut[parts] = (unsigned char)val; }
		parts++;
		if( i<n ){
			if( z[i]!='.' ){ return 0; }
			i++;
			if( i>=n ){ return 0; } /* trailing dot */
		}
	}
	return parts==4;
}
/* A colon-separated run of IPv6 hextets with no "::" (n may be 0 -> 0 groups),
 * allowing a trailing embedded IPv4. Returns the 16-bit group count or -1, and
 * writes the bytes it read at aOut (which must have room for 16). */
static int FvIp6Hextets(const char *z,int n,unsigned char *aOut){
	int i = 0, segStart = 0, groups = 0;
	if( n==0 ){ return 0; }
	while( i<=n ){
		if( i==n || z[i]==':' ){
			int segLen = i - segStart, j, isV4 = 0;
			if( segLen==0 ){ return -1; } /* an empty hextet (stray ':') */
			for( j=segStart; j<i; j++ ){ if( z[j]=='.' ){ isV4 = 1; break; } }
			if( isV4 ){
				if( i!=n ){ return -1; } /* IPv4 only as the final token */
				if( groups>6 ){ return -1; }
				if( !FvValidateIp4(z+segStart,segLen,aOut ? &aOut[groups*2] : 0) ){ return -1; }
				groups += 2;
			}else{
				int val = 0;
				if( segLen>4 ){ return -1; }
				if( groups>7 ){ return -1; }
				for( j=segStart; j<i; j++ ){
					int h = SyHexToint((unsigned char)z[j]);
					if( h<0 ){ return -1; }
					val = val*16 + h;
				}
				if( aOut ){
					aOut[groups*2]   = (unsigned char)(val>>8);
					aOut[groups*2+1] = (unsigned char)(val & 0xFF);
				}
				groups++;
			}
			segStart = i+1;
		}
		i++;
	}
	return groups;
}
/* IPv6: at most one "::" zero-run; 8 groups exactly, or fewer when "::" present.
 * The 16 address bytes land in aOut[] when it is not NULL. */
static int FvValidateIp6(const char *z,int n,unsigned char *aOut){
	const char *zDbl = 0;
	int i, ga, gb;
	unsigned char aHead[16], aTail[16];
	for( i=0; i+1<n; i++ ){
		if( z[i]==':' && z[i+1]==':' ){
			if( zDbl ){ return 0; } /* a second "::" is invalid */
			zDbl = z+i;
		}
	}
	SyZero(aHead,(sxu32)sizeof(aHead));
	SyZero(aTail,(sxu32)sizeof(aTail));
	if( zDbl==0 ){
		if( FvIp6Hextets(z,n,aHead)!=8 ){ return 0; }
		if( aOut ){ SyMemcpy(aHead,aOut,16); }
		return 1;
	}else{
		int lenA = (int)(zDbl - z);
		int lenB = n - lenA - 2;
		ga = (lenA==0) ? 0 : FvIp6Hextets(z,lenA,aHead);
		gb = (lenB==0) ? 0 : FvIp6Hextets(zDbl+2,lenB,aTail);
		if( ga<0 || gb<0 ){ return 0; }
		if( (ga+gb)>7 ){ return 0; } /* "::" stands for at least one zero group */
		if( aOut ){
			/* the head groups, then the elided zeros, then the tail groups */
			SyZero(aOut,16);
			if( ga>0 ){ SyMemcpy(aHead,aOut,(sxu32)(ga*2)); }
			if( gb>0 ){ SyMemcpy(aTail,&aOut[16-gb*2],(sxu32)(gb*2)); }
		}
		return 1;
	}
}
/*
 * php's three IP RANGE flags, which describe what an address is FOR rather than
 * how it is spelled. Every boundary below was derived by sweeping php 8.5 across
 * the whole IPv4 space and across the IPv6 first/second hextet space.
 *
 *   NO_PRIV_RANGE   RFC1918: 10/8, 172.16/12, 192.168/16 -- and fc00::/7.
 *   NO_RES_RANGE    0/8, 127/8, 169.254/16, 240/4 -- and ::, ::1,
 *                   ::ffff:0:0/96, ::ffff:0:0:0/96, fe80::/10.
 *   GLOBAL_RANGE    "not globally reachable": both sets above, plus the
 *                   shared / benchmarking / documentation blocks.
 */
static int FvIpRangeOk4(const unsigned char *ip,int flags){
	int priv, res;
	if( (flags & (FV_FLAG_NO_PRIV_RANGE|FV_FLAG_NO_RES_RANGE|FV_FLAG_GLOBAL_RANGE))==0 ){
		return 1;
	}
	priv = (ip[0]==10)
	    || (ip[0]==172 && ip[1]>=16 && ip[1]<=31)
	    || (ip[0]==192 && ip[1]==168);
	res  = (ip[0]==0) || (ip[0]==127)
	    || (ip[0]==169 && ip[1]==254)
	    || (ip[0]>=240);
	if( (flags & FV_FLAG_NO_PRIV_RANGE) && priv ){ return 0; }
	if( (flags & FV_FLAG_NO_RES_RANGE) && res ){ return 0; }
	if( flags & FV_FLAG_GLOBAL_RANGE ){
		if( priv || res ){ return 0; }
		if( ip[0]==100 && ip[1]>=64 && ip[1]<=127 ){ return 0; }            /* 100.64/10 shared */
		if( ip[0]==192 && ip[1]==0 && (ip[2]==0 || ip[2]==2) ){ return 0; } /* 192.0.0/24, TEST-NET-1 */
		if( ip[0]==198 && (ip[1]==18 || ip[1]==19) ){ return 0; }           /* 198.18/15 benchmarking */
		if( ip[0]==198 && ip[1]==51 && ip[2]==100 ){ return 0; }            /* TEST-NET-2 */
		if( ip[0]==203 && ip[1]==0 && ip[2]==113 ){ return 0; }             /* TEST-NET-3 */
	}
	return 1;
}
static int FvIp6BytesZero(const unsigned char *ip,int iFrom,int iTo){
	int i;
	for( i=iFrom; i<iTo; i++ ){ if( ip[i] ){ return 0; } }
	return 1;
}
static int FvIpRangeOk6(const unsigned char *ip,int flags){
	int priv, res;
	if( (flags & (FV_FLAG_NO_PRIV_RANGE|FV_FLAG_NO_RES_RANGE|FV_FLAG_GLOBAL_RANGE))==0 ){
		return 1;
	}
	priv = (ip[0] & 0xFE) == 0xFC;                                          /* fc00::/7 */
	res  = (FvIp6BytesZero(ip,0,15) && (ip[15]==0 || ip[15]==1))            /* ::, ::1 */
	    || (FvIp6BytesZero(ip,0,10) && ip[10]==0xFF && ip[11]==0xFF)        /* ::ffff:0:0/96 */
	    || (FvIp6BytesZero(ip,0,8) && ip[8]==0xFF && ip[9]==0xFF
	        && ip[10]==0 && ip[11]==0)                                      /* ::ffff:0:0:0/96 */
	    || (ip[0]==0xFE && (ip[1] & 0xC0)==0x80);                           /* fe80::/10 */
	if( (flags & FV_FLAG_NO_PRIV_RANGE) && priv ){ return 0; }
	if( (flags & FV_FLAG_NO_RES_RANGE) && res ){ return 0; }
	if( flags & FV_FLAG_GLOBAL_RANGE ){
		if( priv || res ){ return 0; }
		if( ip[0]==0x20 && ip[1]==0x01 && (ip[2] & 0xFE)==0 ){ return 0; }  /* 2001::/23 protocol assignments */
		if( ip[0]==0x20 && ip[1]==0x01 && ip[2]==0x0D && ip[3]==0xB8 ){ return 0; } /* 2001:db8::/32 documentation */
		if( ip[0]==0x20 && ip[1]==0x02 ){ return 0; }                       /* 2002::/16 6to4 */
		if( ip[0]==0x01 && ip[1]==0x00 && FvIp6BytesZero(ip,2,8) ){ return 0; } /* 100::/64 discard */
	}
	return 1;
}
static int FvValidateIp(const char *z,int n,int flags){
	int v4 = (flags & FV_FLAG_IPV4), v6 = (flags & FV_FLAG_IPV6);
	unsigned char aIp[16];
	if( !v4 && !v6 ){ v4 = v6 = 1; } /* default accepts either family */
	if( v4 && FvValidateIp4(z,n,aIp) ){ return FvIpRangeOk4(aIp,flags); }
	if( v6 && FvValidateIp6(z,n,aIp) ){ return FvIpRangeOk6(aIp,flags); }
	return 0;
}
/*
 * FILTER_VALIDATE_MAC, php's php_filter_validate_mac(): the LENGTH picks the
 * spelling -- 14 bytes is the dotted XXXX.XXXX.XXXX, 17 is six byte pairs
 * joined by the '-' or ':' that sits at offset 2 -- and every group is hex.
 * cSep is the "separator" option's one byte, or 0 when none was given; a
 * spelling with any other separator fails.
 */
static int FvValidateMac(const char *z,int n,int cSep){
	int i, nLen;
	char sep;
	if( n==14 ){
		nLen = 4; sep = '.';
	}else if( n==17 && (z[2]=='-' || z[2]==':') ){
		nLen = 2; sep = z[2];
	}else{
		return 0;
	}
	if( cSep && (char)cSep != sep ){ return 0; }
	for( i=0; i<n; i++ ){
		if( (i % (nLen+1)) == nLen ){ if( z[i]!=sep ){ return 0; } }
		else if( SyHexToint((unsigned char)z[i])<0 ){ return 0; }
	}
	return 1;
}
#ifdef PH7_ENABLE_PCRE
/*
 * FILTER_VALIDATE_EMAIL is a REGEX in php — one built on Michael Rushton's, cut
 * down to routable addresses — and the two spellings below are php 8.5's own,
 * byte for byte: the second is the one FILTER_FLAG_EMAIL_UNICODE selects, and
 * differs only by \pL\pN in the local-part classes (with /u, so a non-ASCII
 * local part is a letter rather than a stray byte).
 *
 * What the hand-rolled screen this replaces could not say: a quoted local part
 * (`"a@b"@c.com`), an address literal domain (`a@[127.0.0.1]`, `a@[IPv6:::1]`),
 * the 64-byte local-part and 254-byte total limits, the rule that a bare IPv4
 * domain is not an address (`a@1.2.3.4`), and the one that the last label must
 * start with a letter. It accepted a non-ASCII local part unconditionally,
 * which is the EMAIL_UNICODE answer for a program that did not ask for it.
 */
static const char zFvEmailRe[] =
	"/^(?!(?:(?:\\x22?\\x5C[\\x00-\\x7E]\\x22?)|(?:\\x22?[^\\x5C\\x22]\\x22?)){255,})(?!(?:(?:\\x22?\\x5C"
	"[\\x00-\\x7E]\\x22?)|(?:\\x22?[^\\x5C\\x22]\\x22?)){65,}@)(?:(?:[\\x21\\x23-\\x27\\x2A\\x2B\\x2D\\x2F"
	"-\\x39\\x3D\\x3F\\x5E-\\x7E]+)|(?:\\x22(?:[\\x01-\\x08\\x0B\\x0C\\x0E-\\x1F\\x21\\x23-\\x5B\\x5D-\\x"
	"7F]|(?:\\x5C[\\x00-\\x7F]))*\\x22))(?:\\.(?:(?:[\\x21\\x23-\\x27\\x2A\\x2B\\x2D\\x2F-\\x39\\x3D\\x3F"
	"\\x5E-\\x7E]+)|(?:\\x22(?:[\\x01-\\x08\\x0B\\x0C\\x0E-\\x1F\\x21\\x23-\\x5B\\x5D-\\x7F]|(?:\\x5C[\\x"
	"00-\\x7F]))*\\x22)))*@(?:(?:(?!.*[^.]{64,})(?:(?:(?:xn--)?[a-z0-9]+(?:-+[a-z0-9]+)*\\.){1,126}){1,}("
	"?:(?:[a-z][a-z0-9]*)|(?:(?:xn--)[a-z0-9]+))(?:-+[a-z0-9]+)*)|(?:\\[(?:(?:IPv6:(?:(?:[a-f0-9]{1,4}(?:"
	":[a-f0-9]{1,4}){7})|(?:(?!(?:.*[a-f0-9][:\\]]){7,})(?:[a-f0-9]{1,4}(?::[a-f0-9]{1,4}){0,5})?::(?:[a-"
	"f0-9]{1,4}(?::[a-f0-9]{1,4}){0,5})?)))|(?:(?:IPv6:(?:(?:[a-f0-9]{1,4}(?::[a-f0-9]{1,4}){5}:)|(?:(?!("
	"?:.*[a-f0-9]:){5,})(?:[a-f0-9]{1,4}(?::[a-f0-9]{1,4}){0,3})?::(?:[a-f0-9]{1,4}(?::[a-f0-9]{1,4}){0,3"
	"}:)?)))?(?:(?:25[0-5])|(?:2[0-4][0-9])|(?:1[0-9]{2})|(?:[1-9]?[0-9]))(?:\\.(?:(?:25[0-5])|(?:2[0-4]["
	"0-9])|(?:1[0-9]{2})|(?:[1-9]?[0-9]))){3}))\\]))$/iD";
static const char zFvEmailReUni[] =
	"/^(?!(?:(?:\\x22?\\x5C[\\x00-\\x7E]\\x22?)|(?:\\x22?[^\\x5C\\x22]\\x22?)){255,})(?!(?:(?:\\x22?\\x5C"
	"[\\x00-\\x7E]\\x22?)|(?:\\x22?[^\\x5C\\x22]\\x22?)){65,}@)(?:(?:[\\x21\\x23-\\x27\\x2A\\x2B\\x2D\\x2F"
	"-\\x39\\x3D\\x3F\\x5E-\\x7E\\pL\\pN]+)|(?:\\x22(?:[\\x01-\\x08\\x0B\\x0C\\x0E-\\x1F\\x21\\x23-\\x5B\\x"
	"5D-\\x7F\\pL\\pN]|(?:\\x5C[\\x00-\\x7F]))*\\x22))(?:\\.(?:(?:[\\x21\\x23-\\x27\\x2A\\x2B\\x2D\\x2F-\\x"
	"39\\x3D\\x3F\\x5E-\\x7E\\pL\\pN]+)|(?:\\x22(?:[\\x01-\\x08\\x0B\\x0C\\x0E-\\x1F\\x21\\x23-\\x5B\\x5D"
	"-\\x7F\\pL\\pN]|(?:\\x5C[\\x00-\\x7F]))*\\x22)))*@(?:(?:(?!.*[^.]{64,})(?:(?:(?:xn--)?[a-z0-9]+(?:-+"
	"[a-z0-9]+)*\\.){1,126}){1,}(?:(?:[a-z][a-z0-9]*)|(?:(?:xn--)[a-z0-9]+))(?:-+[a-z0-9]+)*)|(?:\\[(?:(?"
	":IPv6:(?:(?:[a-f0-9]{1,4}(?::[a-f0-9]{1,4}){7})|(?:(?!(?:.*[a-f0-9][:\\]]){7,})(?:[a-f0-9]{1,4}(?::["
	"a-f0-9]{1,4}){0,5})?::(?:[a-f0-9]{1,4}(?::[a-f0-9]{1,4}){0,5})?)))|(?:(?:IPv6:(?:(?:[a-f0-9]{1,4}(?:"
	":[a-f0-9]{1,4}){5}:)|(?:(?!(?:.*[a-f0-9]:){5,})(?:[a-f0-9]{1,4}(?::[a-f0-9]{1,4}){0,3})?::(?:[a-f0-9"
	"]{1,4}(?::[a-f0-9]{1,4}){0,3}:)?)))?(?:(?:25[0-5])|(?:2[0-4][0-9])|(?:1[0-9]{2})|(?:[1-9]?[0-9]))(?:"
	"\\.(?:(?:25[0-5])|(?:2[0-4][0-9])|(?:1[0-9]{2})|(?:[1-9]?[0-9]))){3}))\\]))$/iDu";
#endif /* PH7_ENABLE_PCRE */
/*
 * FILTER_VALIDATE_EMAIL. The regex above is the whole rule wherever PCRE is
 * built in; a PCRE-less build (the tiny target) keeps the approximation this
 * engine has always had, which is the same trade the REGEXP filter makes.
 */
static int FvValidateEmail(ph7_context *pCtx,const char *z,int n,int flags){
	/* The maximum length of an e-mail address is 320 octets, per RFC 2821. */
	if( n>320 ){ return 0; }
#ifdef PH7_ENABLE_PCRE
	{
		const char *zRe = (flags & FV_FLAG_EMAIL_UNICODE) ? zFvEmailReUni : zFvEmailRe;
		int matched = 0;
		if( PH7_PcreMatchQuiet(pCtx,zRe,(int)SyStrlen(zRe),z,n,&matched)!=SXRET_OK ){
			return 0;
		}
		return matched;
	}
#else
	{
		int at = -1, i, localLen, domLen, labelStart, dotCount = 0;
		const char *zDom;
		SXUNUSED(pCtx); SXUNUSED(flags);
		if( n==0 ){ return 0; }
		for( i=0; i<n; i++ ){
			if( z[i]=='@' ){ if( at>=0 ){ return 0; } at = i; }
		}
		if( at<=0 || at==n-1 ){ return 0; } /* one '@', non-empty local and domain */
		localLen = at;
		zDom = z + at + 1;
		domLen = n - at - 1;
		if( z[0]=='.' || z[at-1]=='.' ){ return 0; }
		for( i=0; i<localLen; i++ ){
			unsigned char c = (unsigned char)z[i];
			if( c<=' ' ){ return 0; }
			if( c=='.' && i+1<localLen && z[i+1]=='.' ){ return 0; }
		}
		if( zDom[0]=='.' || zDom[domLen-1]=='.' ){ return 0; }
		labelStart = 0;
		for( i=0; i<=domLen; i++ ){
			if( i==domLen || zDom[i]=='.' ){
				int ll = i - labelStart;
				if( ll==0 ){ return 0; } /* consecutive dots */
				if( zDom[labelStart]=='-' || zDom[i-1]=='-' ){ return 0; }
				if( i<domLen ){ dotCount++; }
				labelStart = i+1;
			}else{
				unsigned char c = (unsigned char)zDom[i];
				if( !((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-') ){ return 0; }
			}
		}
		if( dotCount<1 ){ return 0; } /* PHP requires a dot in the domain (any TLD length) */
		return 1;
	}
#endif /* PH7_ENABLE_PCRE */
}
static int FvIsAlnum(unsigned char c){
	return (c>='a'&&c<='z') || (c>='A'&&c<='Z') || (c>='0'&&c<='9');
}
/*
 * FILTER_VALIDATE_DOMAIN, a byte-for-byte port of php's own walk.
 *
 * Without FILTER_FLAG_HOSTNAME php checks LENGTHS and nothing else — one
 * trailing dot is ignored, the rest is at most 253 bytes and splits into labels
 * of at most 63 with no empty one — so `" spaced "`, `"a b"`, `"ex@mple.com"`
 * and the empty string are all domains there. The flag adds the host-NAME rule:
 * a label carries only alphanumerics and hyphens and does not start or end with
 * one of the hyphens.
 *
 * Two edges follow from php walking the ORIGINAL string rather than a trimmed
 * copy: a lone "." fails on the first-character test (the trailing-dot rule
 * moved the END, not the start), and a hyphen is refused only when the byte
 * after it is the string's NUL — so `"0-"` is not a hostname and `"0-."` is.
 */
static int FvValidateDomain(const char *z,int n,int flags){
	int hostname = (flags & FV_FLAG_HOSTNAME) != 0;
	int i, iEnd = n, nLen = n, nLabel = 1;
	if( n>0 && z[n-1]=='.' ){ iEnd = n-1; nLen = n-1; } /* the final dot is not part of the name */
	if( nLen>253 ){ return 0; }
	/* php reads the first byte even for the empty string, where it is the NUL
	 * terminator: "" is a domain, and is not a hostname. */
	if( n>0 && z[0]=='.' ){ return 0; }
	if( hostname && !(n>0 && FvIsAlnum((unsigned char)z[0])) ){ return 0; }
	for( i=0; i<iEnd; i++ ){
		unsigned char c = (unsigned char)z[i];
		unsigned char nx = (i+1<n) ? (unsigned char)z[i+1] : 0; /* php's NUL byte */
		if( c=='.' ){
			/* i>0 here: a leading dot was refused above */
			if( nx=='.' || (hostname && (!FvIsAlnum((unsigned char)z[i-1]) || !FvIsAlnum(nx))) ){
				return 0;
			}
			nLabel = 1;
		}else{
			if( nLabel>63 || (hostname && (c!='-' || nx==0) && !FvIsAlnum(c)) ){ return 0; }
			nLabel++;
		}
	}
	return 1;
}
/* The bytes php's SANITIZE_URL map keeps: every printable ASCII byte. Shared
 * with the URL VALIDATION below, which php runs that map over first. */
static int FvUrlAllowed(unsigned char c){
	return c>=33 && c<=126;
}
/*
 * php's userinfo rule: the bytes it lets stand in a URL's user and password.
 * A percent escape is `%` + a DIGIT + a hex digit, which is php's own asymmetry
 * and not a transcription slip.
 */
static int FvUserinfoValid(const char *z,int n){
	int i = 0;
	while( i<n ){
		unsigned char c = (unsigned char)z[i];
		if( FvIsAlnum(c) || c=='-' || c=='.' || c=='_' || c=='~' || c=='!' || c=='$'
		 || c=='&' || c=='\'' || c=='(' || c==')' || c=='*' || c=='+' || c==','
		 || c==';' || c=='=' || c==':' ){
			i++;
		}else if( c=='%' && i+2<n && SyisDigit((unsigned char)z[i+1])
		       && SyHexToint((unsigned char)z[i+2])>=0 ){
			i += 3;
		}else{
			return 0;
		}
	}
	return 1;
}
static int FvSyStrEqNoCase(const SyString *pStr,const char *zLit){
	sxu32 n = SyStrlen(zLit);
	return pStr->nByte==n && SyStrnicmp(pStr->zString,zLit,n)==0;
}
static int FvSyStrEq(const SyString *pStr,const char *zLit){
	sxu32 n = SyStrlen(zLit);
	return pStr->nByte==n && SyMemcmp(pStr->zString,zLit,n)==0;
}
/*
 * FILTER_VALIDATE_URL, php's own sequence.
 *
 * php runs the SANITIZE_URL map over the value FIRST and fails the validation
 * when a byte was dropped -- which is what refuses a space, a newline or a
 * non-ASCII byte anywhere in the name. Then parse_url must succeed and answer a
 * SCHEME; a host is required for every scheme except the three php names
 * (`mailto:`, `news:`, `file:`), and for http/https the host must be either a
 * bracketed IPv6 literal or a name that passes the HOSTNAME domain rule -- so
 * `http://x_y.com/` is not a URL while `x-y://x_y.com/` is. PATH_REQUIRED and
 * QUERY_REQUIRED test the presence of those two components, and a user or
 * password that is present has to be spellable.
 */
static int FvValidateUrl(const char *z,int n,int flags){
	VmUrlParts sUrl;
	int i;
	if( n==0 ){ return 0; }
	for( i=0; i<n; i++ ){
		if( !FvUrlAllowed((unsigned char)z[i]) ){ return 0; }
	}
	SyZero(&sUrl,(sxu32)sizeof(sUrl));
	if( !PH7_VmUrlSplit(z,n,&sUrl) ){ return 0; }
	if( !sUrl.bScheme ){ return 0; }
	if( FvSyStrEqNoCase(&sUrl.sScheme,"http") || FvSyStrEqNoCase(&sUrl.sScheme,"https") ){
		int bIp6;
		if( !sUrl.bHost ){ return 0; }
		bIp6 = sUrl.sHost.nByte>2 && sUrl.sHost.zString[0]=='['
		    && sUrl.sHost.zString[sUrl.sHost.nByte-1]==']'
		    && FvValidateIp6(sUrl.sHost.zString+1,(int)sUrl.sHost.nByte-2,0);
		if( !bIp6 && !FvValidateDomain(sUrl.sHost.zString,(int)sUrl.sHost.nByte,FV_FLAG_HOSTNAME) ){
			return 0;
		}
	}
	if( !sUrl.bHost && !FvSyStrEq(&sUrl.sScheme,"mailto")
	 && !FvSyStrEq(&sUrl.sScheme,"news") && !FvSyStrEq(&sUrl.sScheme,"file") ){
		return 0;
	}
	if( (flags & FV_FLAG_PATH_REQUIRED) && !sUrl.bPath ){ return 0; }
	if( (flags & FV_FLAG_QUERY_REQUIRED) && !sUrl.bQuery ){ return 0; }
	if( sUrl.bUser && !FvUserinfoValid(sUrl.sUser.zString,(int)sUrl.sUser.nByte) ){ return 0; }
	if( sUrl.bPass && !FvUserinfoValid(sUrl.sPass.zString,(int)sUrl.sPass.nByte) ){ return 0; }
	return 1;
}
/* The Fv sanitizers build their result by appending directly to the call
 * context (ph7_result_string accumulates, like htmlspecialchars), emitting each
 * kept run in one call and seeding "" so an all-stripped input yields "". */
/* SANITIZE_NUMBER_INT (isFloat=0) / SANITIZE_NUMBER_FLOAT (isFloat=1). */
static void FvSanitizeNumber(ph7_context *pCtx,const char *z,int n,int isFloat,int flags){
	int i, runStart = 0;
	ph7_result_string(pCtx,"",0);
	for( i=0; i<n; i++ ){
		char c = z[i];
		int keep = (c>='0'&&c<='9') || c=='+' || c=='-';
		if( !keep && isFloat ){
			keep = (c=='.' && (flags & FV_FLAG_ALLOW_FRACTION))
			    || (c==',' && (flags & FV_FLAG_ALLOW_THOUSAND))
			    || ((c=='e'||c=='E') && (flags & FV_FLAG_ALLOW_SCIENTIFIC));
		}
		if( !keep ){
			if( i>runStart ){ ph7_result_string(pCtx,z+runStart,i-runStart); }
			runStart = i+1;
		}
	}
	if( n>runStart ){ ph7_result_string(pCtx,z+runStart,n-runStart); }
}
/* Return non-zero when byte c must be stripped under the STRIP_* flags. Shared
 * by the UNSAFE_RAW string filter and SANITIZE_SPECIAL_CHARS. STRIP_LOW drops
 * bytes <32, STRIP_HIGH drops bytes >=127 (incl. DEL), STRIP_BACKTICK drops '`'.
 * Matches php_filter_strip(); verified byte-exact vs php 8.5.7. */
static int FvStripByte(unsigned char c,int flags){
	if( (flags & FV_FLAG_STRIP_LOW)      && c<32 )    { return 1; }
	if( (flags & FV_FLAG_STRIP_HIGH)     && c>=127 )  { return 1; }
	if( (flags & FV_FLAG_STRIP_BACKTICK) && c==0x60 ) { return 1; }
	return 0;
}
/* FILTER_UNSAFE_RAW / FILTER_DEFAULT with flags: no default transform, but the
 * STRIP/ENCODE flags apply. Precedence (per php_filter_unsafe_raw, verified
 * vs php 8.5.7): a byte is first tested for stripping; a surviving byte is then
 * encoded as a decimal numeric entity if ENCODE_LOW (<32) / ENCODE_HIGH (>=127)
 * is set, and '&' becomes "&#38;" under ENCODE_AMP. So STRIP_LOW|ENCODE_LOW
 * strips (nothing left to encode). Bytes are treated individually — ENCODE_HIGH
 * numeric-encodes each byte of a multibyte sequence separately, not the codepoint. */
static void FvSanitizeString(ph7_context *pCtx,const char *z,int n,int flags){
	int i, runStart = 0;
	ph7_result_string(pCtx,"",0);
	for( i=0; i<n; i++ ){
		unsigned char c = (unsigned char)z[i];
		if( FvStripByte(c,flags) ){
			if( i>runStart ){ ph7_result_string(pCtx,z+runStart,i-runStart); }
			runStart = i+1;
			continue;
		}
		if( c=='&' && (flags & FV_FLAG_ENCODE_AMP) ){
			if( i>runStart ){ ph7_result_string(pCtx,z+runStart,i-runStart); }
			ph7_result_string(pCtx,"&#38;",-1);
			runStart = i+1;
		}else if( (c<32 && (flags & FV_FLAG_ENCODE_LOW))
		       || (c>=127 && (flags & FV_FLAG_ENCODE_HIGH)) ){
			if( i>runStart ){ ph7_result_string(pCtx,z+runStart,i-runStart); }
			ph7_result_string_format(pCtx,"&#%d;",(int)c);
			runStart = i+1;
		}
	}
	if( n>runStart ){ ph7_result_string(pCtx,z+runStart,n-runStart); }
}
/*
 * The strip-then-encode pass php runs before SANITIZE_STRING's strip_tags, into
 * a blob rather than the call context because there is a second transform after
 * it. bQuotes carries the NO_ENCODE_QUOTES decision; the rest is the same
 * strip/encode precedence FvSanitizeString() applies.
 */
static void FvStripEncodeBlob(SyBlob *pOut,const char *z,int n,int flags,int bQuotes){
	int i;
	for( i=0; i<n; i++ ){
		unsigned char c = (unsigned char)z[i];
		if( FvStripByte(c,flags) ){ continue; }
		if( (bQuotes && (c=='\'' || c=='"'))
		 || (c=='&' && (flags & FV_FLAG_ENCODE_AMP))
		 || (c<32 && (flags & FV_FLAG_ENCODE_LOW))
		 || (c>=127 && (flags & FV_FLAG_ENCODE_HIGH)) ){
			char zBuf[16];
			int nBuf = SyBufferFormat(zBuf,sizeof(zBuf),"&#%u;",(unsigned int)c);
			SyBlobAppend(pOut,zBuf,(sxu32)nBuf);
		}else{
			SyBlobAppend(pOut,&z[i],1);
		}
	}
}
/*
 * FILTER_SANITIZE_STRING (php's filter id 513, whose two CONSTANT names php
 * deprecated in 8.1 and the scope policy therefore does not define): strip, encode the
 * quotes unless NO_ENCODE_QUOTES, then strip_tags -- and answer NULL rather
 * than "" for an empty result under FILTER_FLAG_EMPTY_STRING_NULL.
 */
static void FvSanitizeStripString(ph7_context *pCtx,const char *z,int n,int flags){
	SyBlob sEnc;
	SyBlobInit(&sEnc,&pCtx->pVm->sAllocator);
	FvStripEncodeBlob(&sEnc,z,n,flags,(flags & FV_FLAG_NO_ENCODE_QUOTES) ? 0 : 1);
	/* php's filter passes allow_tag_spaces: inside SANITIZE_STRING a `<` followed
	 * by whitespace DOES open a tag, where strip_tags() itself leaves it as text. */
	PH7_StripTagsFromString(pCtx,(const char *)SyBlobData(&sEnc),(int)SyBlobLength(&sEnc),0,0,1);
	SyBlobRelease(&sEnc);
	if( ph7_context_result_buf_length(pCtx)==0 ){
		if( flags & FV_FLAG_EMPTY_STRING_NULL ){ ph7_result_null(pCtx); }
		else{ ph7_result_string(pCtx,"",0); }
	}
}
/*
 * FILTER_SANITIZE_ENCODED: strip, then percent-encode every byte outside
 * [A-Za-z0-9-._] with php's UPPERCASE hex.
 */
static void FvSanitizeEncoded(ph7_context *pCtx,const char *z,int n,int flags){
	static const char zHex[] = "0123456789ABCDEF";
	int i;
	ph7_result_string(pCtx,"",0);
	for( i=0; i<n; i++ ){
		unsigned char c = (unsigned char)z[i];
		if( FvStripByte(c,flags) ){ continue; }
		if( FvIsAlnum(c) || c=='-' || c=='.' || c=='_' ){
			ph7_result_string(pCtx,&z[i],1);
		}else{
			char zBuf[3];
			zBuf[0] = '%'; zBuf[1] = zHex[c>>4]; zBuf[2] = zHex[c & 15];
			ph7_result_string(pCtx,zBuf,3);
		}
	}
}
/*
 * FILTER_SANITIZE_ADD_SLASHES: php's addslashes(), flags and all ignored.
 */
static void FvSanitizeAddSlashes(ph7_context *pCtx,const char *z,int n){
	int i, runStart = 0;
	ph7_result_string(pCtx,"",0);
	for( i=0; i<n; i++ ){
		char c = z[i];
		if( c=='\'' || c=='"' || c=='\\' || c==0 ){
			if( i>runStart ){ ph7_result_string(pCtx,z+runStart,i-runStart); }
			if( c==0 ){ ph7_result_string(pCtx,"\\0",2); }
			else{ ph7_result_string_format(pCtx,"\\%c",c); }
			runStart = i+1;
		}
	}
	if( n>runStart ){ ph7_result_string(pCtx,z+runStart,n-runStart); }
}
/* FILTER_SANITIZE_SPECIAL_CHARS: encode <>&"' and every control byte <32 as a
 * decimal numeric entity (&#60; &#38; &#34; ...). The STRIP_* flags remove bytes
 * before encoding; ENCODE_HIGH numeric-encodes surviving bytes >=127. Bytes >=128
 * are otherwise passed through verbatim (this filter is NOT UTF-8-aware — only the
 * FULL variant is). Byte-exact vs php 8.5.7. */
static void FvSanitizeSpecial(ph7_context *pCtx,const char *z,int n,int flags){
	int i, runStart = 0;
	const char *zEnt;
	ph7_result_string(pCtx,"",0);
	for( i=0; i<n; i++ ){
		unsigned char c = (unsigned char)z[i];
		if( FvStripByte(c,flags) ){
			if( i>runStart ){ ph7_result_string(pCtx,z+runStart,i-runStart); }
			runStart = i+1;
			continue;
		}
		switch( c ){
		case '<':  zEnt = "&#60;"; break;
		case '>':  zEnt = "&#62;"; break;
		case '&':  zEnt = "&#38;"; break;
		case '"':  zEnt = "&#34;"; break;
		case '\'': zEnt = "&#39;"; break;
		default:
			/* Control bytes <32 are always numeric-encoded; bytes >=127 only when
			 * ENCODE_HIGH is set. Everything else stays in the current run. */
			if( c<32 || (c>=127 && (flags & FV_FLAG_ENCODE_HIGH)) ){
				if( i>runStart ){ ph7_result_string(pCtx,z+runStart,i-runStart); }
				ph7_result_string_format(pCtx,"&#%d;",(int)c);
				runStart = i+1;
			}
			continue; /* keep in the current run */
		}
		if( i>runStart ){ ph7_result_string(pCtx,z+runStart,i-runStart); }
		ph7_result_string(pCtx,zEnt,-1); /* -1: length from strlen */
		runStart = i+1;
	}
	if( n>runStart ){ ph7_result_string(pCtx,z+runStart,n-runStart); }
}
/* HTML 4.01 named-entity table (codepoint -> "&name;") used by the UTF-8-aware
 * FULL_SPECIAL_CHARS filter, sorted ascending by codepoint for binary search.
 * Generated from php 8.5.7 (the exact set php_escape_html_entities emits for the
 * default document type); the five inline specials <>&"' are handled separately,
 * so every entry here is a codepoint >=0xA0. 248 rows. */
static const struct { sxu32 cp; const char *zEnt; } aHtml401Ent[] = {
	{0x00A0,"&nbsp;"},{0x00A1,"&iexcl;"},{0x00A2,"&cent;"},{0x00A3,"&pound;"},
	{0x00A4,"&curren;"},{0x00A5,"&yen;"},{0x00A6,"&brvbar;"},{0x00A7,"&sect;"},
	{0x00A8,"&uml;"},{0x00A9,"&copy;"},{0x00AA,"&ordf;"},{0x00AB,"&laquo;"},
	{0x00AC,"&not;"},{0x00AD,"&shy;"},{0x00AE,"&reg;"},{0x00AF,"&macr;"},
	{0x00B0,"&deg;"},{0x00B1,"&plusmn;"},{0x00B2,"&sup2;"},{0x00B3,"&sup3;"},
	{0x00B4,"&acute;"},{0x00B5,"&micro;"},{0x00B6,"&para;"},{0x00B7,"&middot;"},
	{0x00B8,"&cedil;"},{0x00B9,"&sup1;"},{0x00BA,"&ordm;"},{0x00BB,"&raquo;"},
	{0x00BC,"&frac14;"},{0x00BD,"&frac12;"},{0x00BE,"&frac34;"},{0x00BF,"&iquest;"},
	{0x00C0,"&Agrave;"},{0x00C1,"&Aacute;"},{0x00C2,"&Acirc;"},{0x00C3,"&Atilde;"},
	{0x00C4,"&Auml;"},{0x00C5,"&Aring;"},{0x00C6,"&AElig;"},{0x00C7,"&Ccedil;"},
	{0x00C8,"&Egrave;"},{0x00C9,"&Eacute;"},{0x00CA,"&Ecirc;"},{0x00CB,"&Euml;"},
	{0x00CC,"&Igrave;"},{0x00CD,"&Iacute;"},{0x00CE,"&Icirc;"},{0x00CF,"&Iuml;"},
	{0x00D0,"&ETH;"},{0x00D1,"&Ntilde;"},{0x00D2,"&Ograve;"},{0x00D3,"&Oacute;"},
	{0x00D4,"&Ocirc;"},{0x00D5,"&Otilde;"},{0x00D6,"&Ouml;"},{0x00D7,"&times;"},
	{0x00D8,"&Oslash;"},{0x00D9,"&Ugrave;"},{0x00DA,"&Uacute;"},{0x00DB,"&Ucirc;"},
	{0x00DC,"&Uuml;"},{0x00DD,"&Yacute;"},{0x00DE,"&THORN;"},{0x00DF,"&szlig;"},
	{0x00E0,"&agrave;"},{0x00E1,"&aacute;"},{0x00E2,"&acirc;"},{0x00E3,"&atilde;"},
	{0x00E4,"&auml;"},{0x00E5,"&aring;"},{0x00E6,"&aelig;"},{0x00E7,"&ccedil;"},
	{0x00E8,"&egrave;"},{0x00E9,"&eacute;"},{0x00EA,"&ecirc;"},{0x00EB,"&euml;"},
	{0x00EC,"&igrave;"},{0x00ED,"&iacute;"},{0x00EE,"&icirc;"},{0x00EF,"&iuml;"},
	{0x00F0,"&eth;"},{0x00F1,"&ntilde;"},{0x00F2,"&ograve;"},{0x00F3,"&oacute;"},
	{0x00F4,"&ocirc;"},{0x00F5,"&otilde;"},{0x00F6,"&ouml;"},{0x00F7,"&divide;"},
	{0x00F8,"&oslash;"},{0x00F9,"&ugrave;"},{0x00FA,"&uacute;"},{0x00FB,"&ucirc;"},
	{0x00FC,"&uuml;"},{0x00FD,"&yacute;"},{0x00FE,"&thorn;"},{0x00FF,"&yuml;"},
	{0x0152,"&OElig;"},{0x0153,"&oelig;"},{0x0160,"&Scaron;"},{0x0161,"&scaron;"},
	{0x0178,"&Yuml;"},{0x0192,"&fnof;"},{0x02C6,"&circ;"},{0x02DC,"&tilde;"},
	{0x0391,"&Alpha;"},{0x0392,"&Beta;"},{0x0393,"&Gamma;"},{0x0394,"&Delta;"},
	{0x0395,"&Epsilon;"},{0x0396,"&Zeta;"},{0x0397,"&Eta;"},{0x0398,"&Theta;"},
	{0x0399,"&Iota;"},{0x039A,"&Kappa;"},{0x039B,"&Lambda;"},{0x039C,"&Mu;"},
	{0x039D,"&Nu;"},{0x039E,"&Xi;"},{0x039F,"&Omicron;"},{0x03A0,"&Pi;"},
	{0x03A1,"&Rho;"},{0x03A3,"&Sigma;"},{0x03A4,"&Tau;"},{0x03A5,"&Upsilon;"},
	{0x03A6,"&Phi;"},{0x03A7,"&Chi;"},{0x03A8,"&Psi;"},{0x03A9,"&Omega;"},
	{0x03B1,"&alpha;"},{0x03B2,"&beta;"},{0x03B3,"&gamma;"},{0x03B4,"&delta;"},
	{0x03B5,"&epsilon;"},{0x03B6,"&zeta;"},{0x03B7,"&eta;"},{0x03B8,"&theta;"},
	{0x03B9,"&iota;"},{0x03BA,"&kappa;"},{0x03BB,"&lambda;"},{0x03BC,"&mu;"},
	{0x03BD,"&nu;"},{0x03BE,"&xi;"},{0x03BF,"&omicron;"},{0x03C0,"&pi;"},
	{0x03C1,"&rho;"},{0x03C2,"&sigmaf;"},{0x03C3,"&sigma;"},{0x03C4,"&tau;"},
	{0x03C5,"&upsilon;"},{0x03C6,"&phi;"},{0x03C7,"&chi;"},{0x03C8,"&psi;"},
	{0x03C9,"&omega;"},{0x03D1,"&thetasym;"},{0x03D2,"&upsih;"},{0x03D6,"&piv;"},
	{0x2002,"&ensp;"},{0x2003,"&emsp;"},{0x2009,"&thinsp;"},{0x200C,"&zwnj;"},
	{0x200D,"&zwj;"},{0x200E,"&lrm;"},{0x200F,"&rlm;"},{0x2013,"&ndash;"},
	{0x2014,"&mdash;"},{0x2018,"&lsquo;"},{0x2019,"&rsquo;"},{0x201A,"&sbquo;"},
	{0x201C,"&ldquo;"},{0x201D,"&rdquo;"},{0x201E,"&bdquo;"},{0x2020,"&dagger;"},
	{0x2021,"&Dagger;"},{0x2022,"&bull;"},{0x2026,"&hellip;"},{0x2030,"&permil;"},
	{0x2032,"&prime;"},{0x2033,"&Prime;"},{0x2039,"&lsaquo;"},{0x203A,"&rsaquo;"},
	{0x203E,"&oline;"},{0x2044,"&frasl;"},{0x20AC,"&euro;"},{0x2111,"&image;"},
	{0x2118,"&weierp;"},{0x211C,"&real;"},{0x2122,"&trade;"},{0x2135,"&alefsym;"},
	{0x2190,"&larr;"},{0x2191,"&uarr;"},{0x2192,"&rarr;"},{0x2193,"&darr;"},
	{0x2194,"&harr;"},{0x21B5,"&crarr;"},{0x21D0,"&lArr;"},{0x21D1,"&uArr;"},
	{0x21D2,"&rArr;"},{0x21D3,"&dArr;"},{0x21D4,"&hArr;"},{0x2200,"&forall;"},
	{0x2202,"&part;"},{0x2203,"&exist;"},{0x2205,"&empty;"},{0x2207,"&nabla;"},
	{0x2208,"&isin;"},{0x2209,"&notin;"},{0x220B,"&ni;"},{0x220F,"&prod;"},
	{0x2211,"&sum;"},{0x2212,"&minus;"},{0x2217,"&lowast;"},{0x221A,"&radic;"},
	{0x221D,"&prop;"},{0x221E,"&infin;"},{0x2220,"&ang;"},{0x2227,"&and;"},
	{0x2228,"&or;"},{0x2229,"&cap;"},{0x222A,"&cup;"},{0x222B,"&int;"},
	{0x2234,"&there4;"},{0x223C,"&sim;"},{0x2245,"&cong;"},{0x2248,"&asymp;"},
	{0x2260,"&ne;"},{0x2261,"&equiv;"},{0x2264,"&le;"},{0x2265,"&ge;"},
	{0x2282,"&sub;"},{0x2283,"&sup;"},{0x2284,"&nsub;"},{0x2286,"&sube;"},
	{0x2287,"&supe;"},{0x2295,"&oplus;"},{0x2297,"&otimes;"},{0x22A5,"&perp;"},
	{0x22C5,"&sdot;"},{0x2308,"&lceil;"},{0x2309,"&rceil;"},{0x230A,"&lfloor;"},
	{0x230B,"&rfloor;"},{0x2329,"&lang;"},{0x232A,"&rang;"},{0x25CA,"&loz;"},
	{0x2660,"&spades;"},{0x2663,"&clubs;"},{0x2665,"&hearts;"},{0x2666,"&diams;"}
};
/* Binary-search aHtml401Ent[] for cp; return its "&name;" entity or 0. */
static const char *FvHtml401Lookup(sxu32 cp){
	int lo = 0, hi = (int)SX_ARRAYSIZE(aHtml401Ent) - 1;
	while( lo <= hi ){
		int mid = (lo + hi) / 2;
		sxu32 c = aHtml401Ent[mid].cp;
		if( c == cp ){ return aHtml401Ent[mid].zEnt; }
		if( c < cp ){ lo = mid + 1; } else { hi = mid - 1; }
	}
	return 0;
}
#include "html5_entities.h"
#include "html_charsets.h"
/* The code point a single-byte charset's byte stands for, 0 when the code page
 * leaves it undefined (cp1252's 0x81, cp1251's 0x98). */
static sxu32 HtmlSbToCp(int iCs,unsigned char b){
	if( b < 0x80 || iCs == PH7_HTML_CS_LATIN1 ){
		return b;
	}
	return aHtmlSbHigh[iCs - PH7_HTML_CS_CP1252][b - 0x80];
}
/* php's MacRoman map starts at the space: its control bytes (0x00..0x1F, 0x7F)
 * stand for no code point, so htmlentities() neither names nor screens them. */
static int HtmlSbCtrlUnmapped(int iCs,unsigned char b){
	return iCs == PH7_HTML_CS_MACROMAN && (b < 0x20 || b == 0x7F);
}
/* The byte a single-byte charset spells cp with, or 0 when it has none. */
static int HtmlCpToSb(int iCs,sxu32 cp,unsigned char *pb){
	int i;
	if( cp < 0x80 || (iCs == PH7_HTML_CS_LATIN1 && cp <= 0xFF) ){
		*pb = (unsigned char)cp;
		return 1;
	}
	if( !PH7_HTML_CS_SINGLE(iCs) || iCs == PH7_HTML_CS_LATIN1 ){
		return 0;   /* (a multibyte set spells only ASCII here) */
	}
	for( i = 0 ; i < 128 ; i++ ){
		if( aHtmlSbHigh[iCs - PH7_HTML_CS_CP1252][i] == cp ){
			*pb = (unsigned char)(0x80 + i);
			return 1;
		}
	}
	return 0;
}
/* What html_entity_decode() writes in a multibyte charset other than UTF-8: php
 * has no map, so only the printable ASCII every one of them shares -- 0x20..0x7D,
 * and not the backslash where Shift_JIS and EUC-JP put the yen sign. */
static int HtmlMbDecodable(int iCs,sxu32 cp){
	if( cp < 0x20 || cp > 0x7D ){
		return 0;
	}
	return !(cp == 0x5C && (iCs == PH7_HTML_CS_SJIS || iCs == PH7_HTML_CS_EUCJP));
}
/*
 * One character of php's multibyte "partial support" charsets: its byte length
 * when the sequence at p is valid (*pnLen), or 0 with *pnLen set to how far php
 * skips past a malformed one. The lead/trail ranges are each encoding's own
 * (BIG5 and BIG5-HKSCS, GB2312 as EUC-CN, Shift_JIS, EUC-JP with its 0x8E kana
 * and 0x8F three-byte JIS X 0212 forms), and how far a failure skips is php's:
 * one byte, or two when the trail is a byte that could not lead either.
 */
static int HtmlMbNext(int iCs,const unsigned char *p,const unsigned char *zEnd,int *pnLen){
	unsigned char c = p[0], n;
	sxi64 nAvail = zEnd - p;
	*pnLen = 1;
	switch( iCs ){
	case PH7_HTML_CS_BIG5:
	case PH7_HTML_CS_BIG5HKSCS:
		if( c < 0x81 || c > 0xFE ){ return 1; }
		if( nAvail < 2 ){ return 0; }
		n = p[1];
		if( (n >= 0x40 && n <= 0x7E) || (n >= 0xA1 && n <= 0xFE) ){ *pnLen = 2; return 2; }
		if( iCs == PH7_HTML_CS_BIG5HKSCS && (n == 0x80 || n == 0xFF) ){ *pnLen = 2; }
		return 0;
	case PH7_HTML_CS_GB2312:
		if( c >= 0xA1 && c <= 0xFE ){
			if( nAvail < 2 ){ return 0; }
			n = p[1];
			if( n >= 0xA1 && n <= 0xFE ){ *pnLen = 2; return 2; }
			if( n == 0x8E || n == 0x8F || n == 0xA0 || n == 0xFF ){ *pnLen = 2; }
			return 0;
		}
		return (c != 0x8E && c != 0x8F && c != 0xA0 && c != 0xFF) ? 1 : 0;
	case PH7_HTML_CS_SJIS:
		if( (c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC) ){
			if( nAvail < 2 ){ return 0; }
			n = p[1];
			if( n >= 0x40 && n != 0x7F && n < 0xFD ){ *pnLen = 2; return 2; }
			if( !(n != 0x80 && n != 0xA0 && n < 0xFD) ){ *pnLen = 2; }
			return 0;
		}
		return (c < 0x80 || (c >= 0xA1 && c <= 0xDF)) ? 1 : 0;
	case PH7_HTML_CS_EUCJP:
		if( c >= 0xA1 && c <= 0xFE ){
			if( nAvail < 2 ){ return 0; }
			n = p[1];
			if( n >= 0xA1 && n <= 0xFE ){ *pnLen = 2; return 2; }
			if( n == 0xA0 || n == 0xFF ){ *pnLen = 2; }
			return 0;
		}
		if( c == 0x8E ){
			if( nAvail < 2 ){ return 0; }
			n = p[1];
			if( n >= 0xA1 && n <= 0xDF ){ *pnLen = 2; return 2; }
			if( n == 0xA0 || n == 0xFF ){ *pnLen = 2; }
			return 0;
		}
		if( c == 0x8F ){
			if( nAvail >= 3 && p[1] >= 0xA1 && p[1] <= 0xFE && p[2] >= 0xA1 && p[2] <= 0xFE ){
				*pnLen = 3;
				return 3;
			}
			if( nAvail < 2 || (p[1] != 0xA0 && p[1] != 0xFF) ){ *pnLen = 1; }
			else if( nAvail < 3 || (p[2] != 0xA0 && p[2] != 0xFF) ){ *pnLen = 2; }
			else { *pnLen = 3; }
			return 0;
		}
		return (c != 0xA0 && c != 0xFF) ? 1 : 0;
	default:
		return 1;
	}
}
/* php's HTML5 entity for cp -- or, when cpNext is not 0 and the table has a row
 * for the PAIR, that one, with *pbPair set: htmlentities(ENT_HTML5) prefers the
 * pair (`<` then U+20D2 is &nvlt;, "fj" is &fjlig;). 0 when neither exists. */
static const char *Html5EncLookup(sxu32 cp,sxu32 cpNext,int *pbPair){
	int lo = 0, hi = (int)SX_ARRAYSIZE(aHtml5Enc) - 1;
	const char *zSingle = 0;
	*pbPair = 0;
	while( lo <= hi ){
		int mid = (lo + hi) / 2;
		if( aHtml5Enc[mid].cp1 < cp ){ lo = mid + 1; } else { hi = mid - 1; }
	}
	for( ; lo < (int)SX_ARRAYSIZE(aHtml5Enc) && aHtml5Enc[lo].cp1 == cp ; lo++ ){
		if( aHtml5Enc[lo].cp2 == 0 ){
			zSingle = aHtml5Enc[lo].zEnt;
		}else if( cpNext != 0 && aHtml5Enc[lo].cp2 == cpNext ){
			*pbPair = 1;
			return aHtml5Enc[lo].zEnt;
		}
	}
	return zSingle;
}
/* php's HTML5 name (the bytes between `&` and `;`) -> its one or two code points. */
static int Html5DecLookup(const unsigned char *zName,sxu32 nName,sxu32 *pCp1,sxu32 *pCp2){
	int lo = 0, hi = (int)SX_ARRAYSIZE(aHtml5Dec) - 1;
	while( lo <= hi ){
		int mid = (lo + hi) / 2;
		const char *zRow = aHtml5Dec[mid].zName;
		sxu32 nRow = SyStrlen(zRow);
		int c = SyMemcmp(zRow,zName,nRow < nName ? nRow : nName);
		if( c == 0 ){
			c = nRow < nName ? -1 : (nRow > nName ? 1 : 0);
		}
		if( c == 0 ){
			*pCp1 = aHtml5Dec[mid].cp1;
			*pCp2 = aHtml5Dec[mid].cp2;
			return 1;
		}
		if( c < 0 ){ lo = mid + 1; } else { hi = mid - 1; }
	}
	return 0;
}
/* Decode one strict-UTF-8 sequence at p (< zEnd). On success returns its byte
 * length (1..4) and sets *pCp to the codepoint; on any malformed, overlong,
 * surrogate, truncated or out-of-range (>U+10FFFF) sequence returns 0. Matches
 * PHP's UTF-8 validation used by FULL_SPECIAL_CHARS (verified vs php 8.5.7). */
static int FvUtf8Next(const unsigned char *p,const unsigned char *zEnd,sxu32 *pCp){
	unsigned char c = p[0];
	if( c < 0x80 ){ *pCp = c; return 1; }
	if( c < 0xC2 ){ return 0; }              /* 0x80-0xBF stray cont / 0xC0-0xC1 overlong */
	if( c < 0xE0 ){                          /* 2-byte: U+0080..U+07FF */
		if( zEnd-p < 2 || (p[1]&0xC0)!=0x80 ){ return 0; }
		*pCp = ((sxu32)(c&0x1F)<<6) | (p[1]&0x3F);
		return 2;
	}
	if( c < 0xF0 ){                          /* 3-byte: U+0800..U+FFFF minus surrogates */
		sxu32 cp;
		if( zEnd-p < 3 || (p[1]&0xC0)!=0x80 || (p[2]&0xC0)!=0x80 ){ return 0; }
		cp = ((sxu32)(c&0x0F)<<12) | ((sxu32)(p[1]&0x3F)<<6) | (p[2]&0x3F);
		if( cp < 0x800 || (cp>=0xD800 && cp<=0xDFFF) ){ return 0; }
		*pCp = cp;
		return 3;
	}
	if( c < 0xF5 ){                          /* 4-byte: U+10000..U+10FFFF */
		sxu32 cp;
		if( zEnd-p < 4 || (p[1]&0xC0)!=0x80 || (p[2]&0xC0)!=0x80 || (p[3]&0xC0)!=0x80 ){ return 0; }
		cp = ((sxu32)(c&0x07)<<18) | ((sxu32)(p[1]&0x3F)<<12) | ((sxu32)(p[2]&0x3F)<<6) | (p[3]&0x3F);
		if( cp < 0x10000 || cp > 0x10FFFF ){ return 0; }
		*pCp = cp;
		return 4;
	}
	return 0;                                /* 0xF5-0xFF */
}
/* FILTER_SANITIZE_FULL_SPECIAL_CHARS: htmlentities-style, UTF-8-aware. Encodes
 * <>&"' as named entities ("'" -> &#039;; quotes suppressed under NO_ENCODE_QUOTES),
 * and every valid UTF-8 codepoint with an HTML 4.01 named entity as that entity;
 * valid codepoints without a named entity (and low control bytes) pass through
 * verbatim. If the input contains ANY invalid UTF-8 the whole result is "".
 * The STRIP/ENCODE flags do NOT apply to this filter (only NO_ENCODE_QUOTES).
 * php's filter does NOT re-encode valid pre-existing entities ("&amp;" stays,
 * "&bogus;" becomes "&amp;bogus;"), i.e. double_encode=false semantics —
 * exactly htmlentities(ENT_QUOTES|ENT_HTML401, double_encode: false), so this
 * delegates to the shared encoder. Byte-exact vs php 8.5.7. */
static void FvSanitizeFull(ph7_context *pCtx,const char *z,int n,int flags){
	int iEntFlags = (flags & FV_FLAG_NO_ENCODE_QUOTES) ? 0 : PH7_ENT_QUOTES;
	/* filter_var's FULL_SPECIAL_CHARS has no charset argument: php runs it in the
	 * default charset. */
	HtmlEscape(pCtx,z,n,iEntFlags,1/*bAll*/,0/*bDoubleEncode*/,PH7_HTML_CS_UTF8);
}
/* ---------------------------------------------------------------------------
 * UTF-8-aware HTML entity core (htmlspecialchars/htmlentities family).
 * Prototyped next to the five builtins earlier in this file; lives here so it
 * can share aHtml401Ent[]/FvHtml401Lookup()/FvUtf8Next() with the filter_var
 * FULL_SPECIAL_CHARS filter above. Byte-exact vs php 8.5.7 (oracle-swept).
 * ------------------------------------------------------------------------ */
/* Encode cp as UTF-8 into zBuf (>= 4 bytes); return the byte length 1..4.
 * Thin wrapper over the engine-wide SX_WRITE_UTF8 (sxmacros.h). */
static int HtmlCpUtf8(sxu32 cp,char *zBuf){
	sxu8 *z = (sxu8 *)zBuf;
	SX_WRITE_UTF8(z,cp);
	return (int)(z - (sxu8 *)zBuf);
}
/* Doctype-allowed codepoint test (php's unicode_cp_is_allowed) — gates what a
 * numeric reference may DECODE to. Oracle-pinned per doctype: HTML401
 * disallows C0 (except TAB/LF/CR) and DEL..U+009F; XML1 and XHTML share the
 * XML rules — DEL..U+009F allowed, U+FFFE/U+FFFF excluded; HTML5 swaps CR
 * for FF (0x0C) and excludes the noncharacters (U+FDD0..U+FDEF and every
 * U+xFFFE/U+xFFFF). Surrogates are disallowed everywhere. */
static int HtmlCpAllowed(sxu32 cp,int iFlags){
	int iDoc = iFlags & PH7_ENT_DOC_MASK;
	if( cp==0x09 || cp==0x0A ){ return 1; }
	if( cp==0x0D ){ return iDoc != PH7_ENT_DOC_HTML5; }
	if( cp==0x0C ){ return iDoc == PH7_ENT_DOC_HTML5; }
	if( cp < 0x20 || cp > 0x10FFFF ){ return 0; }
	if( cp>=0xD800 && cp<=0xDFFF ){ return 0; }
	if( cp>=0x7F && cp<=0x9F ){ return iDoc == PH7_ENT_DOC_XML1 || iDoc == PH7_ENT_DOC_XHTML; }
	if( iDoc == PH7_ENT_DOC_XML1 || iDoc == PH7_ENT_DOC_XHTML ){
		return cp!=0xFFFE && cp!=0xFFFF;
	}
	if( iDoc == PH7_ENT_DOC_HTML5 ){
		if( cp>=0xFDD0 && cp<=0xFDEF ){ return 0; }
		if( (cp & 0xFFFF) >= 0xFFFE ){ return 0; }
	}
	return 1;
}
/* The ENT_DISALLOWED gate for RAW characters on the ENCODE side. Same as the
 * decode gate except CR under HTML5: php's encode-side unicode_cp_is_allowed
 * keeps a literal "\r" verbatim under ENT_HTML5|ENT_DISALLOWED while the
 * decode side leaves "&#13;" un-decoded (oracle-pinned at flags 176). */
static int HtmlCpAllowedEncode(sxu32 cp,int iFlags){
	if( cp==0x0D && (iFlags & PH7_ENT_DOC_MASK)==PH7_ENT_DOC_HTML5 ){ return 1; }
	return HtmlCpAllowed(cp,iFlags);
}
/* Numeric-reference validity for the double_encode=false "is this already a
 * valid entity" test — a MUCH looser predicate than the decode gate above:
 * any codepoint <= U+10FFFF is valid (controls and surrogates included, every
 * doctype). ENT_DISALLOWED re-tightens non-HTML401 doctypes to the decode
 * gate, except that HTML5 exempts surrogates. All oracle-pinned: &#0; and
 * &#xD800; stay verbatim at flags 11 and 139; flags -1 (HTML5+DISALLOWED)
 * re-encodes &#0; and &#x10FFFF; but still keeps &#xD800;; flags 144
 * (XML1+DISALLOWED) re-encodes &#xD800;. */
static int HtmlNumericAllowed(sxu32 cp,int iFlags){
	if( cp > 0x10FFFF ){ return 0; }
	if( (iFlags & PH7_ENT_DOC_MASK)==PH7_ENT_DOC_HTML401 ){ return 1; /* never tightened */ }
	if( (iFlags & PH7_ENT_DISALLOWED)
	 && !((iFlags & PH7_ENT_DOC_MASK)==PH7_ENT_DOC_HTML5 && cp>=0xD800 && cp<=0xDFFF)
	 && !HtmlCpAllowed(cp,iFlags) ){ return 0; }
	return 1;
}
/* How many bytes the malformed UTF-8 sequence at p consumes — php's
 * get_next_char failure step (one U+FFFD substitution / one ENT_IGNORE drop
 * per MAXIMAL invalid subpart, not per byte): a prefix-valid sequence eats
 * its continuation bytes ("\xE0\x80\xAF" is ONE unit) while a byte that could
 * start a new sequence is left for the next round. */
static int HtmlUtf8Trail(unsigned char c){ return c>=0x80 && c<=0xBF; }
static int HtmlUtf8Lead(unsigned char c){ return c<0x80 || (c>=0xC2 && c<=0xF4); }
static int HtmlUtf8FailAdvance(const unsigned char *p,const unsigned char *zEnd){
	unsigned char c = p[0];
	int nAvail = (int)(zEnd - p);
	if( c < 0xC2 || c > 0xF4 ){ return 1; } /* stray trail / C0-C1 / F5-FF */
	if( c < 0xE0 ){
		if( nAvail < 2 ){ return 1; }
		return HtmlUtf8Lead(p[1]) ? 1 : 2;
	}
	if( c < 0xF0 ){
		if( nAvail >= 3 && HtmlUtf8Trail(p[1]) && HtmlUtf8Trail(p[2]) ){
			return 3; /* complete but overlong/surrogate */
		}
		if( nAvail < 2 || HtmlUtf8Lead(p[1]) ){ return 1; }
		if( nAvail < 3 || HtmlUtf8Lead(p[2]) ){ return 2; }
		return 3;
	}
	if( nAvail >= 4 && HtmlUtf8Trail(p[1]) && HtmlUtf8Trail(p[2]) && HtmlUtf8Trail(p[3]) ){
		return 4; /* complete but overlong / > U+10FFFF */
	}
	if( nAvail < 2 || HtmlUtf8Lead(p[1]) ){ return 1; }
	if( nAvail < 3 || HtmlUtf8Lead(p[2]) ){ return 2; }
	if( nAvail < 4 || HtmlUtf8Lead(p[3]) ){ return 3; }
	return 4;
}
/* The basic special entities, shared by named matching, the hsc_decode
 * numeric whitelist and the translation-table builder so the sets can never
 * drift apart. (&apos; is not an HTML 4.01 entity — doctype-gated below.) */
static const struct { const char *zEnt; int n; sxu32 cp; } aHtmlSpecEnt[] = {
	{"&amp;",5,38},{"&lt;",4,60},{"&gt;",4,62},{"&quot;",6,34},{"&apos;",6,39}
};
/* Does this doctype consult a named-entity table? XML 1.0 has no named entities
 * beyond the specials; XHTML's names are HTML 4.01's (aHtml401Ent), and HTML5
 * has its own table (aHtml5Enc/aHtml5Dec), taken before this is asked. */
static int HtmlDocHasNamedTable(int iDoc){
	return iDoc != PH7_ENT_DOC_XML1;
}
/* The single-quote entity per doctype. Oracle-pinned asymmetry: for every
 * non-HTML401 doctype htmlspecialchars emits &apos; while htmlentities
 * (bEntities) keeps &#039; under XHTML too. The translation table mirrors
 * whichever function the requested table belongs to. */
static const char *HtmlAposEntity(int iDoc,int bEntities){
	if( iDoc == PH7_ENT_DOC_HTML401 || (bEntities && iDoc == PH7_ENT_DOC_XHTML) ){
		return "&#039;";
	}
	return "&apos;";
}
/* Try to parse one HTML entity at z (z[0]=='&', z < zEnd). bFull selects the
 * html_entity_decode set (doctype named table + any allowed numeric ref) vs
 * the htmlspecialchars_decode set (the basic specials + quote numerics only).
 * Named matching is case-SENSITIVE and the ';' is required (both PHP-exact);
 * numeric refs accept dec/hex (x or X) with any number of leading zeros but
 * reject out-of-range, surrogate and doctype-disallowed codepoints (the
 * caller then leaves the source verbatim). Quote-flag gating is NOT applied
 * here — the same routine doubles as the "is this a valid entity" test for
 * double_encode=false, which ignores the quote bits (oracle-pinned).
 * bEncodeCheck selects the looser HtmlNumericAllowed predicate used by that
 * double_encode test; decode callers pass 0 for the HtmlCpAllowed gate.
 * On success sets *pCp / *pnConsumed and returns 1. */
static int HtmlParseEntity(const unsigned char *z,const unsigned char *zEnd,
                           int iFlags,int bFull,int bEncodeCheck,sxu32 *pCp,sxu32 *pCp2,int *pnConsumed){
	int nAvail = (int)(zEnd - z);
	int iDoc = iFlags & PH7_ENT_DOC_MASK;
	sxu32 n;
	*pCp2 = 0;   /* only an HTML5 name stands for two code points */
	if( nAvail < 4 ){ return 0; } /* shortest entities: &lt; &#9; */
	if( z[1] == '#' ){
		/* Numeric reference */
		sxu32 cp = 0;
		int i = 2, bHex = 0, nDig = 0;
		if( z[i]=='x' || z[i]=='X' ){ bHex = 1; i++; }
		for( ; i < nAvail && z[i] != ';' ; i++ ){
			int v;
			unsigned char c = z[i];
			if( c>='0' && c<='9' ){ v = c - '0'; }
			else if( bHex && c>='a' && c<='f' ){ v = c - 'a' + 10; }
			else if( bHex && c>='A' && c<='F' ){ v = c - 'A' + 10; }
			else { return 0; }
			/* Stop accumulating once out of range (keeps validating the shape;
			 * max intermediate is 0x10FFFF*16+15, no sxu32 overflow). */
			if( cp <= 0x10FFFF ){ cp = cp * (bHex ? 16 : 10) + (sxu32)v; }
			nDig++;
		}
		if( nDig == 0 || i >= nAvail ){ return 0; } /* no digits / no ';' */
		if( bEncodeCheck ? !HtmlNumericAllowed(cp,iFlags) : !HtmlCpAllowed(cp,iFlags) ){ return 0; }
		if( !bFull ){
			/* hsc_decode: numeric refs to the five specials only. */
			for( n = 0 ; n < SX_ARRAYSIZE(aHtmlSpecEnt) && aHtmlSpecEnt[n].cp != cp ; n++ ){}
			if( n >= SX_ARRAYSIZE(aHtmlSpecEnt) ){ return 0; }
		}
		*pCp = cp;
		*pnConsumed = i + 1;
		return 1;
	}
	/* Named reference — every entity name starts with a letter, so anything
	 * else can bail out before touching the tables. */
	if( !((z[1]>='a' && z[1]<='z') || (z[1]>='A' && z[1]<='Z')) ){ return 0; }
	for( n = 0 ; n < SX_ARRAYSIZE(aHtmlSpecEnt) ; n++ ){
		if( aHtmlSpecEnt[n].cp == 39 && iDoc == PH7_ENT_DOC_HTML401 ){ continue; }
		if( nAvail >= aHtmlSpecEnt[n].n && SyMemcmp(z,aHtmlSpecEnt[n].zEnt,(sxu32)aHtmlSpecEnt[n].n) == 0 ){
			*pCp = aHtmlSpecEnt[n].cp;
			*pnConsumed = aHtmlSpecEnt[n].n;
			return 1;
		}
	}
	if( bFull && iDoc == PH7_ENT_DOC_HTML5 ){
		/* HTML5's own table: 2125 names, some for two code points. */
		int i;
		for( i = 1 ; i < nAvail && i <= 33 && z[i] != ';' ; i++ ){
			unsigned char c = z[i];
			if( !((c>='a' && c<='z') || (c>='A' && c<='Z') || (c>='0' && c<='9')) ){ return 0; }
		}
		if( i >= nAvail || z[i] != ';' ){ return 0; }
		if( !Html5DecLookup(&z[1],(sxu32)(i - 1),pCp,pCp2) ){ return 0; }
		*pnConsumed = i + 1;
		return 1;
	}
	if( bFull && HtmlDocHasNamedTable(iDoc) ){
		/* Linear scan of the 248-row table: runs only at '&'-then-letter
		 * positions and guarantees the decode set can never drift from the
		 * encode table. The first-letter guard skips the SyStrlen/SyMemcmp
		 * for ~96% of rows. */
		for( n = 0 ; n < SX_ARRAYSIZE(aHtml401Ent) ; n++ ){
			sxu32 nEnt;
			if( z[1] != (unsigned char)aHtml401Ent[n].zEnt[1] ){ continue; }
			nEnt = SyStrlen(aHtml401Ent[n].zEnt);
			if( (sxu32)nAvail >= nEnt && SyMemcmp(z,aHtml401Ent[n].zEnt,nEnt) == 0 ){
				*pCp = aHtml401Ent[n].cp;
				*pnConsumed = (int)nEnt;
				return 1;
			}
		}
	}
	return 0;
}
/* The character after the one at p, for htmlentities(ENT_HTML5)'s two-character
 * entities: its code point and byte length, or 0 when there is none (or it is
 * malformed, which no pair can start with). */
static sxu32 HtmlPeekCp(const unsigned char *p,const unsigned char *zEnd,int iCs,int *pnLen){
	sxu32 cp = 0;
	*pnLen = 0;
	if( p >= zEnd ){ return 0; }
	if( *p < 0x80 || PH7_HTML_CS_SINGLE(iCs) ){ *pnLen = 1; return HtmlSbToCp(iCs,*p); }
	if( PH7_HTML_CS_MULTI(iCs) ){ return 0; }
	*pnLen = FvUtf8Next(p,zEnd,&cp);
	return *pnLen ? cp : 0;
}
/* htmlentities(ENT_HTML5)'s entity for the character at p (cp, nLen bytes): the
 * pair's when the next character completes one (*pnLen then covers both). */
static const char *HtmlEnt5At(const unsigned char *p,const unsigned char *zEnd,int iCs,sxu32 cp,int *pnLen){
	int nNext, bPair;
	sxu32 cpNext = HtmlPeekCp(&p[*pnLen],zEnd,iCs,&nNext);
	const char *zEnt = Html5EncLookup(cp,cpNext,&bPair);
	if( bPair ){ *pnLen += nNext; }
	return zEnt;
}
/* htmlspecialchars($z, $iFlags, 'UTF-8', $bDoubleEncode) into a blob, for a
 * caller with no call context (the built-in server's error pages): the five
 * specials only, under the HTML 4.01 doctype, and an invalid UTF-8 sequence
 * empties the whole result as it does with neither ENT_IGNORE nor
 * ENT_SUBSTITUTE set. */
PH7_PRIVATE void PH7_HtmlSpecialCharsBlob(SyBlob *pOut,const char *zIn,int nIn,int iFlags,int bDoubleEncode){
	const unsigned char *zEnd = (const unsigned char *)(zIn + nIn);
	const unsigned char *p = (const unsigned char *)zIn;
	const unsigned char *runStart;
	sxu32 cp;
	while( p < zEnd ){
		int len;
		if( *p < 0x80 ){ p++; continue; }
		len = FvUtf8Next(p,zEnd,&cp);
		if( len == 0 ){ return; }
		p += len;
	}
	p = runStart = (const unsigned char *)zIn;
	while( p < zEnd ){
		const char *zEnt = 0;
		int len = 1;
		switch( *p ){
		case '<': zEnt = "&lt;"; break;
		case '>': zEnt = "&gt;"; break;
		case '&':
			zEnt = "&amp;";
			if( !bDoubleEncode ){
				sxu32 eCp,eCp2; int nEat;
				if( HtmlParseEntity(p,zEnd,iFlags,1,1,&eCp,&eCp2,&nEat) ){
					zEnt = 0;
					len = nEat;
				}
			}
			break;
		case '"':
			if( iFlags & PH7_ENT_QUOTE_DOUBLE ){ zEnt = "&quot;"; }
			break;
		case '\'':
			if( iFlags & PH7_ENT_QUOTE_SINGLE ){ zEnt = HtmlAposEntity(iFlags & PH7_ENT_DOC_MASK,0); }
			break;
		default:
			break;
		}
		if( zEnt ){
			SyBlobAppend(pOut,runStart,(sxu32)(p - runStart));
			SyBlobAppend(pOut,zEnt,(sxu32)SyStrlen(zEnt));
			p += len;
			runStart = p;
		}else{
			p += len;
		}
	}
	SyBlobAppend(pOut,runStart,(sxu32)(p - runStart));
}
/* Shared encoder for htmlspecialchars (bAll=0) and htmlentities (bAll=1).
 * Invalid UTF-8 policy: ENT_IGNORE drops the byte (and wins over SUBSTITUTE),
 * ENT_SUBSTITUTE emits one U+FFFD per invalid byte, neither -> the whole
 * result is "" (pre-validated in a first pass: the accumulating result API
 * cannot roll back — same reason FvSanitizeFull is two-pass). */
PH7_PRIVATE void HtmlEscape(ph7_context *pCtx,const char *zIn,int nIn,
                       int iFlags,int bAll,int bDoubleEncode,int iCs){
	const unsigned char *zEnd = (const unsigned char *)(zIn + nIn);
	const unsigned char *p = (const unsigned char *)zIn;
	const unsigned char *runStart;
	int iDoc = iFlags & PH7_ENT_DOC_MASK;
	/* ENT_DISALLOWED replaces a character the doctype forbids with U+FFFD — as a
	 * CHARACTER where the charset can hold one, and as the numeric REFERENCE for
	 * it where it cannot, which is every single-byte charset. */
	const char *zRepl = (iCs != PH7_HTML_CS_UTF8) ? "&#xFFFD;" : "\xEF\xBF\xBD";
	int bH5, bUniCheck, bSbTable;
	sxu32 cp;
	if( bAll && PH7_HTML_CS_MULTI(iCs) ){
		/* php names no entity in its multibyte charsets other than UTF-8, and
		 * says so on every htmlentities() call. */
		ph7_context_throw_error(pCtx,PH7_CTX_NOTICE,
			"Only basic entities substitution is supported for multi-byte encodings "
			"other than UTF-8; functionality is equivalent to htmlspecialchars");
		bAll = 0;
	}
	/* htmlentities(ENT_HTML5) writes HTML5's names -- ASCII punctuation, tab and
	 * newline included -- and prefers a two-character entity where one exists. */
	bH5 = bAll && iDoc == PH7_ENT_DOC_HTML5;
	/* ENT_DISALLOWED asks about a Unicode code point. UTF-8 and Latin-1 bytes
	 * ARE one; another single-byte charset's are only mapped by htmlentities
	 * outside XML 1.0 (htmlspecialchars, and an XML document, load no table),
	 * and without a map php can only vouch for 0x00..0x7D -- the range every
	 * charset here shares with Unicode. */
	bSbTable = bAll && iDoc != PH7_ENT_DOC_XML1 && PH7_HTML_CS_SINGLE(iCs);
	bUniCheck = iCs == PH7_HTML_CS_UTF8 || iCs == PH7_HTML_CS_LATIN1 || bSbTable;
	if( !PH7_HTML_CS_SINGLE(iCs) && (iFlags & (PH7_ENT_IGNORE|PH7_ENT_SUBSTITUTE)) == 0 ){
		/* Pass 1: any malformed sequence rejects the entire input. ASCII
		 * bytes cannot be malformed, so skip them without the decoder.
		 * A single-byte charset has no malformed sequences to find. */
		while( p < zEnd ){
			int len;
			if( *p < 0x80 ){ p++; continue; }
			if( PH7_HTML_CS_MULTI(iCs) ){
				if( !HtmlMbNext(iCs,p,zEnd,&len) ){ ph7_result_string(pCtx,"",0); return; }
			}else{
				len = FvUtf8Next(p,zEnd,&cp);
				if( len == 0 ){ ph7_result_string(pCtx,"",0); return; }
			}
			p += len;
		}
		p = (const unsigned char *)zIn;
	}
	runStart = p;
	ph7_result_string(pCtx,"",0);
	while( p < zEnd ){
		const char *zEnt = 0;
		int len;
		if( *p < 0x80 ){
			len = 1;
			switch( *p ){
			case '<': zEnt = bH5 ? HtmlEnt5At(p,zEnd,iCs,*p,&len) : "&lt;"; break;
			case '>': zEnt = bH5 ? HtmlEnt5At(p,zEnd,iCs,*p,&len) : "&gt;"; break;
			case '&':
				zEnt = "&amp;";
				if( !bDoubleEncode ){
					sxu32 eCp,eCp2; int nEat;
					if( HtmlParseEntity(p,zEnd,iFlags,1,1,&eCp,&eCp2,&nEat) ){
						/* A valid existing entity: keep it verbatim. */
						zEnt = 0;
						len = nEat;
					}
				}
				break;
			case '"':
				if( iFlags & PH7_ENT_QUOTE_DOUBLE ){ zEnt = "&quot;"; }
				break;
			case '\'':
				if( iFlags & PH7_ENT_QUOTE_SINGLE ){
					zEnt = HtmlAposEntity(iDoc,bAll);
				}
				break;
			default:
				if( bSbTable && HtmlSbCtrlUnmapped(iCs,*p) ){
					break;
				}
				if( bH5 ){
					zEnt = HtmlEnt5At(p,zEnd,iCs,*p,&len);
				}
				if( zEnt == 0 && (iFlags & PH7_ENT_DISALLOWED) && (bUniCheck || *p <= 0x7D)
				 && !HtmlCpAllowedEncode((sxu32)*p,iFlags) ){
					zEnt = zRepl;
				}
				break;
			}
		}else if( PH7_HTML_CS_MULTI(iCs) ){
			/* Validated and passed through: php has no entity to name here. */
			if( !HtmlMbNext(iCs,p,zEnd,&len) ){
				/* Malformed (IGNORE or SUBSTITUTE is set, else pass 1 would have
				 * rejected): drop it, or write U+FFFD as the reference the
				 * charset cannot spell otherwise. */
				if( p > runStart ){ ph7_result_string(pCtx,(const char *)runStart,(int)(p-runStart)); }
				if( (iFlags & PH7_ENT_IGNORE) == 0 ){ ph7_result_string(pCtx,"&#xFFFD;",-1); }
				p += len;
				runStart = p;
				continue;
			}
		}else if( PH7_HTML_CS_SINGLE(iCs) ){
			/* Every byte is a character; Latin-1's value IS the code point, the
			 * other code pages map it. A byte the code page leaves undefined is
			 * passed through untouched. */
			len = 1;
			cp = HtmlSbToCp(iCs,*p);
			if( cp == 0 ){
				p += len;
				continue;
			}
			if( bH5 ){
				zEnt = HtmlEnt5At(p,zEnd,iCs,cp,&len);
			}else if( bAll && HtmlDocHasNamedTable(iDoc) ){
				zEnt = FvHtml401Lookup(cp);
			}
			if( zEnt == 0 && (iFlags & PH7_ENT_DISALLOWED) && bUniCheck && !HtmlCpAllowedEncode(cp,iFlags) ){
				zEnt = zRepl;
			}
		}else{
			len = FvUtf8Next(p,zEnd,&cp);
			if( len == 0 ){
				/* Malformed subpart (IGNORE or SUBSTITUTE is set, else pass 1
				 * would have rejected): drop it or emit ONE U+FFFD for the
				 * whole unit (php substitutes per maximal invalid subpart). */
				if( p > runStart ){ ph7_result_string(pCtx,(const char *)runStart,(int)(p-runStart)); }
				if( (iFlags & PH7_ENT_IGNORE) == 0 ){ ph7_result_string(pCtx,"\xEF\xBF\xBD",3); }
				p += HtmlUtf8FailAdvance(p,zEnd);
				runStart = p;
				continue;
			}
			if( bH5 ){
				zEnt = HtmlEnt5At(p,zEnd,iCs,cp,&len);
			}else if( bAll && HtmlDocHasNamedTable(iDoc) ){
				zEnt = FvHtml401Lookup(cp);
			}
			if( zEnt == 0 && (iFlags & PH7_ENT_DISALLOWED) && !HtmlCpAllowedEncode(cp,iFlags) ){
				zEnt = zRepl;
			}
		}
		if( zEnt ){
			if( p > runStart ){ ph7_result_string(pCtx,(const char *)runStart,(int)(p-runStart)); }
			ph7_result_string(pCtx,zEnt,-1);
			runStart = p + len;
		}
		p += len;
	}
	if( zEnd > runStart ){ ph7_result_string(pCtx,(const char *)runStart,(int)(zEnd-runStart)); }
}
/* Shared decoder for html_entity_decode (bFull=1) and htmlspecialchars_decode
 * (bFull=0). Quote refs (cp 34/39, named or numeric) are gated by the quote
 * bits and left verbatim when suppressed; an invalid entity leaves its '&'
 * verbatim and rescans right after it, which also yields PHP's no-double-
 * decode behavior ("&amp;lt;" -> "&lt;"). */
PH7_PRIVATE void HtmlUnescape(ph7_context *pCtx,const char *zIn,int nIn,
                         int iFlags,int bFull,int iCs){
	const unsigned char *zEnd = (const unsigned char *)(zIn + nIn);
	const unsigned char *p = (const unsigned char *)zIn;
	const unsigned char *runStart = p;
	ph7_result_string(pCtx,"",0);
	while( p < zEnd ){
		sxu32 cp,cp2;
		unsigned char zByte = 0;
		int nEat;
		if( *p != '&' ){ p++; continue; }
		if( !HtmlParseEntity(p,zEnd,iFlags,bFull,0,&cp,&cp2,&nEat) ){ p++; continue; }
		if( (cp == 34 && (iFlags & PH7_ENT_QUOTE_DOUBLE) == 0)
		 || (cp == 39 && (iFlags & PH7_ENT_QUOTE_SINGLE) == 0) ){
			/* Suppressed quote: leave the entity source verbatim. */
			p += nEat;
			continue;
		}
		if( iCs != PH7_HTML_CS_UTF8
		 && (cp2 != 0 || (PH7_HTML_CS_MULTI(iCs) ? !HtmlMbDecodable(iCs,cp) : !HtmlCpToSb(iCs,cp,&zByte))) ){
			/* The charset cannot hold it, so php leaves the entity SOURCE alone —
			 * `&hearts;` stays `&hearts;` in a Latin-1 document, any two-character
			 * HTML5 name (`&fjlig;`) does whatever its characters, and a multibyte
			 * charset other than UTF-8 takes only what decodes to ASCII. */
			p += nEat;
			continue;
		}
		if( p > runStart ){ ph7_result_string(pCtx,(const char *)runStart,(int)(p-runStart)); }
		if( iCs != PH7_HTML_CS_UTF8 ){
			if( PH7_HTML_CS_MULTI(iCs) ){ zByte = (unsigned char)cp; }
			ph7_result_string(pCtx,(const char *)&zByte,1);
		}else{
			char zBuf[4];
			int n = HtmlCpUtf8(cp,zBuf);
			ph7_result_string(pCtx,zBuf,n);
			if( cp2 != 0 ){
				n = HtmlCpUtf8(cp2,zBuf);
				ph7_result_string(pCtx,zBuf,n);
			}
		}
		p += nEat;
		runStart = p;
	}
	if( zEnd > runStart ){ ph7_result_string(pCtx,(const char *)runStart,(int)(zEnd-runStart)); }
}
/* Resolve the optional charset argument at apArg[idx] to a PH7_HTML_CS_* code.
 *
 * The argument was SCREENED and then dropped: every charset but UTF-8 warned and
 * was answered in UTF-8, so `htmlentities($s, ENT_QUOTES, 'ISO-8859-1')` — the
 * ordinary call for a Latin-1 page — answered a table of 253 rows where php
 * answers 101, encoded a Latin-1 byte as a broken UTF-8 sequence, and decoded
 * `&eacute;` to two bytes where php writes one.
 *
 * All fourteen of php's charsets are real here now. An omitted, null or empty
 * charset is php's default: internal_encoding, else default_charset -- read
 * through the same names and the same warning -- and UTF-8 when both are empty. */
PH7_PRIVATE int HtmlCheckCharset(ph7_context *pCtx,int nArg,ph7_value **apArg,int idx){
	const char *zCs = 0;
	int nCs = 0;
	SyBlob sDefault;
	int iCs = -1;
	SyBlobInit(&sDefault,&pCtx->pVm->sAllocator);
	if( nArg > idx && !ph7_value_is_null(apArg[idx]) ){
		zCs = ph7_value_to_string(apArg[idx],&nCs);
	}
	if( nCs == 0 ){
		PH7_VmIniGetStr(pCtx->pVm,"internal_encoding",&sDefault);
		if( SyBlobLength(&sDefault) == 0 ){
			PH7_VmIniGetStr(pCtx->pVm,"default_charset",&sDefault);
		}
		if( SyBlobLength(&sDefault) == 0 ){
			SyBlobRelease(&sDefault);
			return PH7_HTML_CS_UTF8;
		}
		zCs = (const char *)SyBlobData(&sDefault);
		nCs = (int)SyBlobLength(&sDefault);
	}
	{
		/* php's own names, matched whole and without regard to case ("UTF8"
		 * is not one of them, and warns). */
		static const struct { const char *zName; int iCs; } aCs[] = {
			{"ISO-8859-1",PH7_HTML_CS_LATIN1},{"ISO8859-1",PH7_HTML_CS_LATIN1},
			{"ISO-8859-15",PH7_HTML_CS_LATIN9},{"ISO8859-15",PH7_HTML_CS_LATIN9},
			{"utf-8",PH7_HTML_CS_UTF8},
			{"cp1252",PH7_HTML_CS_CP1252},{"Windows-1252",PH7_HTML_CS_CP1252},{"1252",PH7_HTML_CS_CP1252},
			{"BIG5",PH7_HTML_CS_BIG5},{"950",PH7_HTML_CS_BIG5},
			{"GB2312",PH7_HTML_CS_GB2312},{"936",PH7_HTML_CS_GB2312},
			{"BIG5-HKSCS",PH7_HTML_CS_BIG5HKSCS},
			{"Shift_JIS",PH7_HTML_CS_SJIS},{"SJIS",PH7_HTML_CS_SJIS},{"932",PH7_HTML_CS_SJIS},
			{"SJIS-win",PH7_HTML_CS_SJIS},{"CP932",PH7_HTML_CS_SJIS},
			{"EUCJP",PH7_HTML_CS_EUCJP},{"EUC-JP",PH7_HTML_CS_EUCJP},{"eucJP-win",PH7_HTML_CS_EUCJP},
			{"KOI8-R",PH7_HTML_CS_KOI8R},{"koi8-ru",PH7_HTML_CS_KOI8R},{"koi8r",PH7_HTML_CS_KOI8R},
			{"cp1251",PH7_HTML_CS_CP1251},{"Windows-1251",PH7_HTML_CS_CP1251},{"win-1251",PH7_HTML_CS_CP1251},
			{"iso8859-5",PH7_HTML_CS_ISO8859_5},{"iso-8859-5",PH7_HTML_CS_ISO8859_5},
			{"cp866",PH7_HTML_CS_CP866},{"866",PH7_HTML_CS_CP866},{"ibm866",PH7_HTML_CS_CP866},
			{"MacRoman",PH7_HTML_CS_MACROMAN}
		};
		sxu32 i;
		for( i = 0 ; i < SX_ARRAYSIZE(aCs) ; i++ ){
			if( (sxu32)nCs == SyStrlen(aCs[i].zName) && SyStrnicmp(zCs,aCs[i].zName,(sxu32)nCs) == 0 ){
				iCs = aCs[i].iCs;
				break;
			}
		}
	}
	if( iCs < 0 ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"Charset \"%.*s\" is not supported, assuming UTF-8",nCs,zCs);
		iCs = PH7_HTML_CS_UTF8;
	}
	SyBlobRelease(&sDefault);
	return iCs;
}
/* get_html_translation_table() worker: character (UTF-8 bytes) => entity.
 * The five specials come first in byte order, then — for HTML_ENTITIES with a
 * named-table doctype — the 248 aHtml401Ent rows ascending (oracle-pinned
 * ordering; 253 entries under the defaults). */
static void HtmlTableAdd(ph7_value *pArray,ph7_value *pValue,const char *zKey,const char *zEnt){
	ph7_value_string(pValue,zEnt,-1);
	ph7_array_add_strkey_elem(pArray,zKey,pValue);
	ph7_value_reset_string_cursor(pValue);
}
/* One HTML5 row into a translation table whose charset is not UTF-8: the key is
 * the charset's byte. A pair's second character is its low byte in Latin-1
 * (php's own truncation -- see below); any other code page maps it, and a pair
 * whose second character it cannot spell is left out. */
static void HtmlTable5RowSb(ph7_value *pArray,ph7_value *pValue,int iCs,unsigned char b,sxu32 n){
	char zKey[3];
	int nK = 0;
	zKey[nK++] = (char)b;
	if( aHtml5Enc[n].cp2 != 0 ){
		unsigned char b2 = (unsigned char)(aHtml5Enc[n].cp2 & 0xFF);
		if( iCs != PH7_HTML_CS_LATIN1 && !HtmlCpToSb(iCs,aHtml5Enc[n].cp2,&b2) ){
			return;
		}
		zKey[nK++] = (char)b2;
	}
	zKey[nK] = 0;
	HtmlTableAdd(pArray,pValue,zKey,aHtml5Enc[n].zEnt);
}
PH7_PRIVATE void HtmlTranslationTable(ph7_context *pCtx,int iTable,int iFlags,int iCs){
	ph7_value *pArray,*pValue;
	int iDoc = iFlags & PH7_ENT_DOC_MASK;
	sxu32 n;
	pValue = ph7_context_new_scalar(pCtx);
	pArray = ph7_context_new_array(pCtx);
	if( pValue == 0 || pArray == 0 ){
		ph7_result_null(pCtx);
		return;
	}
	if( PH7_HTML_CS_MULTI(iCs) ){
		/* php names nothing but the specials in these, as htmlspecialchars does. */
		iTable = 0;
	}
	if( iTable != 0 && iDoc == PH7_ENT_DOC_HTML5 ){
		/* HTML5's whole table, the quotes as the flags allow them. UTF-8 lists it
		 * in code-point order (a character's own row ahead of the pairs it
		 * starts); a single-byte charset lists its ASCII rows that way and then
		 * its bytes in BYTE order, each with the rows its code point starts --
		 * and writes a pair's second character as its low byte, so `<` and
		 * U+20D2 (&nvlt;) is listed under "<\xD2" (php's encoder never matches
		 * that key). */
		int b;
		for( n = 0 ; n < SX_ARRAYSIZE(aHtml5Enc) ; n++ ){
			sxu32 cp1 = aHtml5Enc[n].cp1, cp2 = aHtml5Enc[n].cp2;
			if( (cp1 == '"' && cp2 == 0 && (iFlags & PH7_ENT_QUOTE_DOUBLE) == 0)
			 || (cp1 == '\'' && cp2 == 0 && (iFlags & PH7_ENT_QUOTE_SINGLE) == 0) ){
				continue;
			}
			if( iCs == PH7_HTML_CS_UTF8 ){
				char zKey[12];
				int nK = HtmlCpUtf8(cp1,zKey);
				if( cp2 != 0 ){
					nK += HtmlCpUtf8(cp2,&zKey[nK]);
				}
				zKey[nK] = 0;
				HtmlTableAdd(pArray,pValue,zKey,aHtml5Enc[n].zEnt);
			}else if( cp1 < 0x80 && !HtmlSbCtrlUnmapped(iCs,(unsigned char)cp1) ){
				HtmlTable5RowSb(pArray,pValue,iCs,(unsigned char)cp1,n);
			}
		}
		for( b = 0x80 ; iCs != PH7_HTML_CS_UTF8 && b <= 0xFF ; b++ ){
			sxu32 cp = HtmlSbToCp(iCs,(unsigned char)b);
			for( n = 0 ; cp != 0 && n < SX_ARRAYSIZE(aHtml5Enc) ; n++ ){
				if( aHtml5Enc[n].cp1 == cp ){
					HtmlTable5RowSb(pArray,pValue,iCs,(unsigned char)b,n);
				}
			}
		}
		ph7_result_value(pCtx,pArray);
		return;
	}
	if( iFlags & PH7_ENT_QUOTE_DOUBLE ){
		HtmlTableAdd(pArray,pValue,"\"","&quot;");
	}
	HtmlTableAdd(pArray,pValue,"&","&amp;");
	if( iFlags & PH7_ENT_QUOTE_SINGLE ){
		/* The apostrophe row mirrors the function each table belongs to:
		 * SPECIALCHARS follows htmlspecialchars, ENTITIES follows
		 * htmlentities (oracle-pinned at flags 35). */
		HtmlTableAdd(pArray,pValue,"'",HtmlAposEntity(iDoc,iTable != 0));
	}
	HtmlTableAdd(pArray,pValue,"<","&lt;");
	HtmlTableAdd(pArray,pValue,">","&gt;");
	if( iTable != 0 /*php: any non-HTML_SPECIALCHARS table => entities*/ && HtmlDocHasNamedTable(iDoc) ){
		if( iCs == PH7_HTML_CS_UTF8 ){
			char zKey[8];
			for( n = 0 ; n < SX_ARRAYSIZE(aHtml401Ent) ; n++ ){
				int nK = HtmlCpUtf8(aHtml401Ent[n].cp,zKey);
				zKey[nK] = 0;
				HtmlTableAdd(pArray,pValue,zKey,aHtml401Ent[n].zEnt);
			}
		}else{
			/* One byte per character, in byte order, and only the characters the
			 * charset HAS: php's Latin-1 table is the 96 rows below U+0100 plus
			 * the specials, 101 in all. */
			int b;
			for( b = 0x80 ; b <= 0xFF ; b++ ){
				sxu32 cp = HtmlSbToCp(iCs,(unsigned char)b);
				const char *zEnt = cp ? FvHtml401Lookup(cp) : 0;
				if( zEnt ){
					char zKey[2];
					zKey[0] = (char)b;
					zKey[1] = 0;
					HtmlTableAdd(pArray,pValue,zKey,zEnt);
				}
			}
		}
	}
	ph7_result_value(pCtx,pArray);
}
static int FvEmailAllowed(unsigned char c){
	if( (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9') ){ return 1; }
	return c=='!'||c=='#'||c=='$'||c=='%'||c=='&'||c=='\''||c=='*'||c=='+'
	    || c=='-'||c=='='||c=='?'||c=='^'||c=='_'||c=='`'||c=='{'||c=='|'
	    || c=='}'||c=='~'||c=='@'||c=='.'||c=='['||c==']';
}
/* SANITIZE_EMAIL (isUrl=0) / SANITIZE_URL (isUrl=1): strip disallowed bytes. */
static void FvSanitizeChars(ph7_context *pCtx,const char *z,int n,int isUrl){
	int i, runStart = 0;
	ph7_result_string(pCtx,"",0);
	for( i=0; i<n; i++ ){
		unsigned char c = (unsigned char)z[i];
		if( !(isUrl ? FvUrlAllowed(c) : FvEmailAllowed(c)) ){
			if( i>runStart ){ ph7_result_string(pCtx,z+runStart,i-runStart); }
			runStart = i+1;
		}
	}
	if( n>runStart ){ ph7_result_string(pCtx,z+runStart,n-runStart); }
}
/*
 * php's filter NAME table, in php's own order: what filter_list() answers and
 * what filter_id() looks names up in. Two names share id 513 ("string" and
 * "stripped"), which is why filter_id() is a name->id map and not a bijection.
 */
static const struct FvFilterName {
	const char *zName;
	int iId;
} aFvFilterName[] = {
	{ "int",                257 }, { "boolean",            258 },
	{ "float",              259 }, { "validate_regexp",    272 },
	{ "validate_domain",    277 }, { "validate_url",       273 },
	{ "validate_email",     274 }, { "validate_ip",        275 },
	{ "validate_mac",       276 }, { "string",             513 },
	{ "stripped",           513 }, { "encoded",            514 },
	{ "special_chars",      515 }, { "full_special_chars", 522 },
	{ "unsafe_raw",         516 }, { "email",              517 },
	{ "url",                518 }, { "number_int",         519 },
	{ "number_float",       520 }, { "add_slashes",        523 },
	{ "callback",          1024 }
};
/* The NAME php words a filter's failure with. The first row wins for the two
 * ids that have two names, which is the one php's own table answers. */
static const char * FvFilterIdName(int iFilter)
{
	sxu32 n;
	for( n = 0 ; n < SX_ARRAYSIZE(aFvFilterName) ; ++n ){
		if( aFvFilterName[n].iId == iFilter ){ return aFvFilterName[n].zName; }
	}
	return "unsafe_raw";
}
/* Is this a filter id php has? php answers a filter_var() with an unknown one
 * with a warning and false, and an unknown one INSIDE an array definition with
 * the warning and then the DEFAULT filter. */
static int FvFilterIdExists(int iFilter)
{
	sxu32 n;
	for( n = 0 ; n < SX_ARRAYSIZE(aFvFilterName) ; ++n ){
		if( aFvFilterName[n].iId == iFilter ){ return 1; }
	}
	return 0;
}
/*
 * The superglobal an INPUT_* constant names. Answers 0 for a constant php does
 * not have, where the caller raises php's ValueError under its own name.
 */
static const char * FvInputSuper(int iType,sxu32 *pnLen)
{
	switch( iType ){
	case 0: *pnLen = (sxu32)sizeof("_POST")-1;   return "_POST";
	case 1: *pnLen = (sxu32)sizeof("_GET")-1;    return "_GET";
	case 2: *pnLen = (sxu32)sizeof("_COOKIE")-1; return "_COOKIE";
	case 4: *pnLen = (sxu32)sizeof("_ENV")-1;    return "_ENV";
	case 5: *pnLen = (sxu32)sizeof("_SERVER")-1; return "_SERVER";
	default: break;
	}
	*pnLen = 0;
	return 0;
}
/*
 * Apply the selected filter to one already-resolved input value and write the
 * result into pCtx. Shared by filter_var() and filter_input(): the caller has
 * already parsed $filter/$flags/$options. On validation failure the 'default'
 * option (if any) is returned, else null when FILTER_NULL_ON_FAILURE is set,
 * else false. A validating filter that passes returns the (string) input
 * unchanged; a sanitizer writes its transformed output directly.
 */
static int FvApplyFilterRaw(ph7_context *pCtx,ph7_value *pInput,
                            int iFilter,int iFlags,ph7_value *pOpts,
                            ph7_value *pDefault,const char *zFunc)
{
	int bNull = (iFlags & FV_NULL_ON_FAILURE) ? 1 : 0;
	const char *zVal; int nVal, rc;
	/* An array/object input fails every scalar filter. */
	if( ph7_value_is_array(pInput) ){ goto fail; }
	if( iFilter == FV_CALLBACK ){
		/* php's callback filter: `options` IS the callable (not an array of
		 * options), it is handed the value, and whatever it answers is the
		 * result. A missing or unusable one is a TypeError, and the value
		 * becomes null. */
		ph7_value *pRes;
		char zReason[256];
		/* the callable SCREEN, not the screen's own message: php words this one
		 * itself ("Option must be a valid callback") */
		if( pOpts==0 || PH7_VmCallableReason(pCtx->pVm,pOpts,zReason,sizeof(zReason))!=0 ){
			ph7_result_null(pCtx);
			return PH7_VmThrowException(pCtx,"TypeError",
				"%s(): Option must be a valid callback",zFunc);
		}
		pRes = ph7_context_new_scalar(pCtx);
		if( pRes==0 ){ ph7_result_null(pCtx); return PH7_OK; }
		/* the value is the callback's COPY: a by-reference parameter is php's
		 * "must be passed by reference, value given" warning, not an Error */
		if( PH7_VmCallCallbackByValue(pCtx->pVm,pOpts,1,&pInput,pRes,0)==SXRET_OK ){
			ph7_result_value(pCtx,pRes);
		}else{
			ph7_result_null(pCtx);
		}
		ph7_context_release_value(pCtx,pRes);
		return PH7_OK;
	}
	zVal = ph7_value_to_string(pInput,&nVal);
	switch( iFilter ){
	case FV_VALIDATE_INT: {
		ph7_int64 v;
		if( !FvValidateInt(zVal,nVal,iFlags,&v) ){ goto fail; }
		if( pOpts ){
			ph7_value *pMin = ph7_array_fetch(pOpts,"min_range",(int)sizeof("min_range")-1);
			ph7_value *pMax = ph7_array_fetch(pOpts,"max_range",(int)sizeof("max_range")-1);
			/* Read through a COPY: ph7_value_to_int64() would rewrite the entry in
			 * the caller's own $options array (php's zval_get_long() does not). */
			if( pMin && v<PH7_ValuePeekInt64(pMin) ){ goto fail; }
			if( pMax && v>PH7_ValuePeekInt64(pMax) ){ goto fail; }
		}
		ph7_result_int64(pCtx,v);
		return PH7_OK;
	}
	case FV_VALIDATE_FLOAT: {
		double d;
		int decSep = '.';
		const char *zSep = "',."; int nSep = 3;
		/* php reads "decimal"/"thousand" only when the option IS a string — an int,
		 * a bool, null or an array leaves the defaults in place rather than being
		 * cast — and rejects a decimal that is not exactly one byte, or an empty
		 * separator set, with a ValueError naming the calling function. */
		if( pOpts ){
			ph7_value *pDec = ph7_array_fetch(pOpts,"decimal",(int)sizeof("decimal")-1);
			ph7_value *pSep = ph7_array_fetch(pOpts,"thousand",(int)sizeof("thousand")-1);
			if( pDec && ph7_value_is_string(pDec) ){
				int nDec; const char *zDec = ph7_value_to_string(pDec,&nDec); /* already a string: no conversion */
				if( nDec!=1 ){
					return PH7_VmThrowException(pCtx,"ValueError",
						"%s(): \"decimal\" option must be one character long",zFunc);
				}
				decSep = (unsigned char)zDec[0];
			}
			if( pSep && ph7_value_is_string(pSep) ){
				zSep = ph7_value_to_string(pSep,&nSep);
				if( nSep<1 ){
					return PH7_VmThrowException(pCtx,"ValueError",
						"%s(): \"thousand\" option must not be empty",zFunc);
				}
			}
		}
		if( !FvValidateFloat(zVal,nVal,iFlags,decSep,zSep,nSep,&d) ){ goto fail; }
		/* php's range check is the same one the int filter carries, read as a
		 * double (a non-numeric option casts to 0.0, php's own zval_get_double). */
		if( pOpts ){
			ph7_value *pMin = ph7_array_fetch(pOpts,"min_range",(int)sizeof("min_range")-1);
			ph7_value *pMax = ph7_array_fetch(pOpts,"max_range",(int)sizeof("max_range")-1);
			if( pMin && d<PH7_ValuePeekReal(pMin) ){ goto fail; }
			if( pMax && d>PH7_ValuePeekReal(pMax) ){ goto fail; }
		}
		ph7_result_double(pCtx,d);
		return PH7_OK;
	}
	case FV_VALIDATE_BOOLEAN: {
		int b;
		if( !FvValidateBool(zVal,nVal,&b) ){ goto fail; }
		ph7_result_bool(pCtx,b);
		return PH7_OK;
	}
	case FV_VALIDATE_IP:     if( !FvValidateIp(zVal,nVal,iFlags) ){ goto fail; } goto pass;
	case FV_VALIDATE_MAC: {
		/* php reads "separator" only when it IS a string, and refuses one that
		 * is not exactly one byte before looking at the value */
		ph7_value *pSep = pOpts ? ph7_array_fetch(pOpts,"separator",(int)sizeof("separator")-1) : 0;
		int cSep = 0;
		if( pSep && ph7_value_is_string(pSep) ){
			int nSep; const char *zSep = ph7_value_to_string(pSep,&nSep);
			if( nSep!=1 ){
				return PH7_VmThrowException(pCtx,"ValueError",
					"%s(): \"separator\" option must be one character long",zFunc);
			}
			cSep = (unsigned char)zSep[0];
		}
		if( !FvValidateMac(zVal,nVal,cSep) ){ goto fail; }
		goto pass;
	}
	case FV_VALIDATE_EMAIL:  if( !FvValidateEmail(pCtx,zVal,nVal,iFlags) ){ goto fail; } goto pass;
	case FV_VALIDATE_DOMAIN: if( !FvValidateDomain(zVal,nVal,iFlags) ){ goto fail; } goto pass;
	case FV_VALIDATE_URL:    if( !FvValidateUrl(zVal,nVal,iFlags) ){ goto fail; } goto pass;
	case FV_VALIDATE_REGEXP: {
#ifdef PH7_ENABLE_PCRE
		ph7_value *pRe = pOpts ? ph7_array_fetch(pOpts,"regexp",(int)sizeof("regexp")-1) : 0;
		const char *zRe; int nRe, matched = 0;
		if( pRe==0 ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"%s(): \"regexp\" option is missing",zFunc);
		}
		zRe = ph7_value_to_string(pRe,&nRe);
		if( PH7_PcreMatchQuiet(pCtx,zRe,nRe,zVal,nVal,&matched)!=SXRET_OK || !matched ){ goto fail; }
		goto pass;
#else
		goto fail;
#endif
	}
	case FV_SANITIZE_STRING:       FvSanitizeStripString(pCtx,zVal,nVal,iFlags); return PH7_OK;
	case FV_SANITIZE_ENCODED:      FvSanitizeEncoded(pCtx,zVal,nVal,iFlags);     return PH7_OK;
	case FV_SANITIZE_ADD_SLASHES:  FvSanitizeAddSlashes(pCtx,zVal,nVal);         return PH7_OK;
	case FV_SANITIZE_NUMBER_INT:   FvSanitizeNumber(pCtx,zVal,nVal,0,0);      return PH7_OK;
	case FV_SANITIZE_NUMBER_FLOAT: FvSanitizeNumber(pCtx,zVal,nVal,1,iFlags); return PH7_OK;
	case FV_SANITIZE_SPECIAL_CHARS:      FvSanitizeSpecial(pCtx,zVal,nVal,iFlags); return PH7_OK;
	case FV_SANITIZE_FULL_SPECIAL_CHARS: FvSanitizeFull(pCtx,zVal,nVal,iFlags);    return PH7_OK;
	case FV_SANITIZE_EMAIL: FvSanitizeChars(pCtx,zVal,nVal,0); return PH7_OK;
	case FV_SANITIZE_URL:   FvSanitizeChars(pCtx,zVal,nVal,1); return PH7_OK;
	case FV_DEFAULT:
		/* FILTER_UNSAFE_RAW / FILTER_DEFAULT: pass through unchanged unless a
		 * STRIP/ENCODE flag is set, in which case apply the string filter. php
		 * takes that branch only for a NON-empty value, so an empty one falls to
		 * the EMPTY_STRING_NULL rule either way. */
		if( nVal>0 && (iFlags & FV_FLAG_STRING_MASK) ){
			FvSanitizeString(pCtx,zVal,nVal,iFlags);
			return PH7_OK;
		}
		if( nVal==0 && (iFlags & FV_FLAG_EMPTY_STRING_NULL) ){
			ph7_result_null(pCtx);
			return PH7_OK;
		}
		goto pass;
	default:
		/* php's php_zval_filter falls back to the DEFAULT filter for an id it
		 * does not have; the WARNING is raised by the caller that knows which
		 * argument named it. */
		goto pass;
	}
fail:
	if( iFlags & FV_THROW_ON_FAILURE ){
		/* php's message names the FILTER and the value it was given, and the
		 * `default` option does not suppress it. */
		ph7_value sTmp;
		int nGiven; const char *zGiven;
		PH7_MemObjInit(pCtx->pVm,&sTmp);
		zGiven = ph7_value_to_string(PH7_ValuePeek(pInput,&sTmp),&nGiven);
		ph7_result_null(pCtx);
		rc = PH7_VmThrowException(pCtx,"Filter\\FilterFailedException",
			"filter validation failed: filter %s not satisfied by '%.*s'",
			FvFilterIdName(iFilter),nGiven,zGiven);
		PH7_MemObjRelease(&sTmp);
		return rc;
	}
	if( pDefault ){ ph7_result_value(pCtx,pDefault); }
	else if( bNull ){ ph7_result_null(pCtx); }
	else { ph7_result_bool(pCtx,0); }
	return PH7_OK;
pass: /* validation passed: return the (string) input unchanged */
	ph7_result_string(pCtx,zVal,nVal);
	return PH7_OK;
}
/*
 * php applies the "default" option by looking at what the filter ANSWERED, not
 * at whether it failed: any false (or, under NULL_ON_FAILURE, any null) is
 * replaced. So `['default' => 'D']` replaces the boolean filter's legitimate
 * FALSE too, which is the one place the two readings differ.
 */
static int FvApplyFilter(ph7_context *pCtx,ph7_value *pInput,
                         int iFilter,int iFlags,ph7_value *pOpts,
                         ph7_value *pDefault,const char *zFunc)
{
	/* The filters read the input as a string, and that conversion is made on
	 * a COPY: the value may be the caller's own array element (filter_var_array)
	 * and php leaves it as it was. */
	ph7_value sCopy;
	int bCopy = (pInput->iFlags & (MEMOBJ_STRING|MEMOBJ_HASHMAP)) == 0;
	int rc;
	if( PH7_MemObjIsNotStringable(pInput) ){
		/* php's php_zval_filter(): an object with no __toString() fails every
		 * filter -- the callback is never called -- and the "default" option
		 * still replaces that failure */
		if( iFlags & FV_THROW_ON_FAILURE ){
			ph7_class_instance *pObj = (ph7_class_instance *)pInput->x.pOther;
			ph7_result_null(pCtx);
			return PH7_VmThrowException(pCtx,"Filter\\FilterFailedException",
				"filter validation failed: object of type %z has no __toString() method",
				&pObj->pClass->sDisp);
		}
		if( pDefault ){ ph7_result_value(pCtx,pDefault); }
		else if( iFlags & FV_NULL_ON_FAILURE ){ ph7_result_null(pCtx); }
		else{ ph7_result_bool(pCtx,0); }
		return PH7_OK;
	}
	if( bCopy ){
		PH7_MemObjInit(pCtx->pVm,&sCopy);
		PH7_MemObjStore(pInput,&sCopy);
		pInput = &sCopy;
	}
	rc = FvApplyFilterRaw(pCtx,pInput,iFilter,iFlags,pOpts,pDefault,zFunc);
	if( bCopy ){
		PH7_MemObjRelease(&sCopy);
	}
	if( rc==PH7_OK && pDefault && pCtx->pRet ){
		int bNull = (iFlags & FV_NULL_ON_FAILURE) ? 1 : 0;
		ph7_value *pRet = pCtx->pRet;
		if( bNull ? ph7_value_is_null(pRet)
		          : (ph7_value_is_bool(pRet) && pRet->x.iVal==0) ){
			ph7_result_value(pCtx,pDefault);
		}
	}
	return rc;
}
/*
 * Filter one value into pOut instead of into the call's own result slot. The
 * filters write through ph7_result_xxx(), so the target is switched by pointing
 * the context's return slot at pOut for the duration.
 */
static int FvApplyFilterInto(ph7_context *pCtx,ph7_value *pIn,ph7_value *pOut,
                             int iFilter,int iFlags,ph7_value *pOpts,
                             ph7_value *pDefault,const char *zFunc)
{
	ph7_value *pSaved = pCtx->pRet;
	int rc;
	pCtx->pRet = pOut;
	rc = FvApplyFilter(pCtx,pIn,iFilter,iFlags,pOpts,pDefault,zFunc);
	pCtx->pRet = pSaved;
	return rc;
}
/*
 * php's recursive walk for an ARRAY input: every element is filtered under the
 * same filter and flags, KEYS are kept, and a nested array is walked rather
 * than failed. (php stops at a self-referencing node; the depth cap here is
 * what stands in for its recursion mark.)
 */
typedef struct FvArrayWalk FvArrayWalk;
struct FvArrayWalk {
	ph7_context *pCtx;
	ph7_value *pOut;
	int iFilter, iFlags, iDepth;
	ph7_value *pOpts, *pDefault;
	const char *zFunc;
	int rc;
};
static int FvArrayWalker(ph7_value *pKey,ph7_value *pData,void *pUserData);
static int FvFilterArrayInto(ph7_context *pCtx,ph7_value *pIn,ph7_value *pOut,
                             int iFilter,int iFlags,ph7_value *pOpts,
                             ph7_value *pDefault,const char *zFunc,int iDepth)
{
	FvArrayWalk sWalk;
	sWalk.pCtx = pCtx; sWalk.pOut = pOut;
	sWalk.iFilter = iFilter; sWalk.iFlags = iFlags; sWalk.iDepth = iDepth;
	sWalk.pOpts = pOpts; sWalk.pDefault = pDefault; sWalk.zFunc = zFunc;
	sWalk.rc = PH7_OK;
	ph7_array_walk(pIn,FvArrayWalker,&sWalk);
	return sWalk.rc;
}
/* The walk is C-recursive, as php's is. php stops at a node it has already
 * entered (its recursion mark); this cap is the same idea with a number on it,
 * set to the engine's usual nesting bound so no realistic input reaches it —
 * and a node AT the cap is copied through unfiltered rather than dropped, which
 * is what php does with the node its mark stops at. */
#define FV_MAX_ARRAY_DEPTH 512
static int FvArrayWalker(ph7_value *pKey,ph7_value *pData,void *pUserData)
{
	FvArrayWalk *pWalk = (FvArrayWalk *)pUserData;
	ph7_context *pCtx = pWalk->pCtx;
	ph7_value *pElem;
	int rc;
	if( ph7_value_is_array(pData) ){
		if( pWalk->iDepth >= FV_MAX_ARRAY_DEPTH ){
			ph7_array_add_elem(pWalk->pOut,pKey,pData);
			return PH7_OK;
		}
		pElem = ph7_context_new_array(pCtx);
		if( pElem == 0 ){ return PH7_OK; }
		rc = FvFilterArrayInto(pCtx,pData,pElem,pWalk->iFilter,pWalk->iFlags,
		                       pWalk->pOpts,pWalk->pDefault,pWalk->zFunc,pWalk->iDepth+1);
	}else{
		pElem = ph7_context_new_scalar(pCtx);
		if( pElem == 0 ){ return PH7_OK; }
		rc = FvApplyFilterInto(pCtx,pData,pElem,pWalk->iFilter,pWalk->iFlags,
		                       pWalk->pOpts,pWalk->pDefault,pWalk->zFunc);
	}
	ph7_array_add_elem(pWalk->pOut,pKey,pElem);
	ph7_context_release_value(pCtx,pElem);
	if( rc != PH7_OK ){
		pWalk->rc = rc;
		return SXERR_ABORT; /* a filter threw: stop the walk */
	}
	return PH7_OK;
}
/*
 * Parse the ($filter, $options) pair shared by filter_var()/filter_input() out
 * of apArg[iBase] ($filter) and apArg[iBase+1] ($options): $options is either a
 * plain flags int, or an array with 'flags' and an 'options' sub-array (whose
 * 'default' entry is the fallback value). Fills the four output pointers;
 * unset outputs keep the caller-provided defaults.
 *
 * php's own rule for the flags: whichever spelling carries them, a set that
 * names neither REQUIRE_ARRAY nor FORCE_ARRAY gets REQUIRE_SCALAR added -- so
 * "no flags at all" means "an array input is a failure", and asking for one of
 * the array shapes is what turns that off.
 */
static void FvParseFilterArgs(int nArg,ph7_value **apArg,int iBase,
                              int *piFilter,int *piFlags,
                              ph7_value **ppOpts,ph7_value **ppDefault)
{
	if( nArg>iBase ){ *piFilter = PH7_ValueToIntSat(apArg[iBase]); }
	if( nArg>iBase+1 ){
		if( ph7_value_is_array(apArg[iBase+1]) ){
			ph7_value *pF = ph7_array_fetch(apArg[iBase+1],"filter",(int)sizeof("filter")-1);
			if( pF ){ *piFilter = (int)PH7_ValuePeekInt64(pF); }
			*ppOpts = ph7_array_fetch(apArg[iBase+1],"options",(int)sizeof("options")-1);
			if( *ppOpts && *piFilter == FV_CALLBACK ){
				/* the CALLBACK filter's "options" IS the callable, and php clears
				 * the shape flags for it -- before it reads "flags", which
				 * therefore still apply */
				*piFlags = 0;
			}else{
				if( *ppOpts && !ph7_value_is_array(*ppOpts) ){ *ppOpts = 0; }
				if( *ppOpts ){ *ppDefault = ph7_array_fetch(*ppOpts,"default",(int)sizeof("default")-1); }
			}
			pF = ph7_array_fetch(apArg[iBase+1],"flags",(int)sizeof("flags")-1);
			if( pF ){
				*piFlags = (int)PH7_ValuePeekInt64(pF);
				if( (*piFlags & (FV_REQUIRE_ARRAY|FV_FORCE_ARRAY))==0 ){ *piFlags |= FV_REQUIRE_SCALAR; }
			}
		}else{
			*piFlags = (int)PH7_ValuePeekInt64(apArg[iBase+1]);
			if( (*piFlags & (FV_REQUIRE_ARRAY|FV_FORCE_ARRAY))==0 ){ *piFlags |= FV_REQUIRE_SCALAR; }
		}
	}
}
/*
 * php refuses the two failure modes together, and words it against the argument
 * that carried them.
 */
static int FvCheckFailureFlags(ph7_context *pCtx,int iFlags,const char *zFunc,int iArgNo,
                               const char *zArgName)
{
	if( (iFlags & FV_NULL_ON_FAILURE) && (iFlags & FV_THROW_ON_FAILURE) ){
		ph7_result_null(pCtx);
		return PH7_VmThrowException(pCtx,"ValueError",
			"%s(): Argument #%d ($%s) cannot use both FILTER_NULL_ON_FAILURE and FILTER_THROW_ON_FAILURE",
			zFunc,iArgNo,zArgName);
	}
	return PH7_OK;
}
/*
 * php's `array|int $options`: an array or an int, and nothing else. The shared
 * type screen leaves a union with an `array` arm alone (php words those from
 * the builtin's own check), so this is that check.
 */
static int FvCheckOptionsArg(ph7_context *pCtx,ph7_value *pArg,const char *zFunc,int iArgNo,
                             const char *zArgName)
{
	char zGiven[64];
	if( pArg==0 || ph7_value_is_array(pArg) || ph7_value_is_int(pArg)
	 || ph7_value_is_bool(pArg) || ph7_value_is_null(pArg) ){
		return PH7_OK;
	}
	if( ph7_value_is_float(pArg) || PH7_MemObjStringIsNumeric(pArg) ){
		return PH7_OK; /* weak mode coerces a number the way php's ZPP does */
	}
	ph7_result_null(pCtx);
	return PH7_VmThrowException(pCtx,"TypeError",
		"%s(): Argument #%d ($%s) must be of type array|int, %s given",
		zFunc,iArgNo,zArgName,VmValueGivenName(pArg,zGiven,sizeof(zGiven)));
}
/*
 * php's php_filter_call: what the ARRAY shape flags decide before any filter
 * runs. An array input is refused under REQUIRE_SCALAR and walked otherwise; a
 * scalar input is refused under REQUIRE_ARRAY; and FORCE_ARRAY wraps whatever
 * the filter answered in a one-element list.
 */
static int FvFilterCall(ph7_context *pCtx,ph7_value *pInput,
                        int iFilter,int iFlags,ph7_value *pOpts,
                        ph7_value *pDefault,const char *zFunc)
{
	if( ph7_value_is_array(pInput) ){
		ph7_value *pOut;
		int rc;
		if( iFlags & FV_REQUIRE_SCALAR ){
			if( iFlags & FV_THROW_ON_FAILURE ){
				ph7_result_null(pCtx);
				return PH7_VmThrowException(pCtx,"Filter\\FilterFailedException",
					"filter validation failed: not a scalar value (got an array)");
			}
			if( iFlags & FV_NULL_ON_FAILURE ){ ph7_result_null(pCtx); }
			else{ ph7_result_bool(pCtx,0); }
			return PH7_OK;
		}
		pOut = ph7_context_new_array(pCtx);
		if( pOut == 0 ){ ph7_result_bool(pCtx,0); return PH7_OK; }
		rc = FvFilterArrayInto(pCtx,pInput,pOut,iFilter,iFlags,pOpts,pDefault,zFunc,0);
		if( rc == PH7_OK ){ ph7_result_value(pCtx,pOut); }
		ph7_context_release_value(pCtx,pOut);
		return rc;
	}
	if( iFlags & FV_REQUIRE_ARRAY ){
		if( iFlags & FV_THROW_ON_FAILURE ){
			char zGiven[64];
			ph7_result_null(pCtx);
			return PH7_VmThrowException(pCtx,"Filter\\FilterFailedException",
				"filter validation failed: not an array (got %s)",
				VmValueGivenName(pInput,zGiven,sizeof(zGiven)));
		}
		if( iFlags & FV_NULL_ON_FAILURE ){ ph7_result_null(pCtx); }
		else{ ph7_result_bool(pCtx,0); }
		return PH7_OK;
	}
	if( iFlags & FV_FORCE_ARRAY ){
		ph7_value *pOut = ph7_context_new_array(pCtx);
		ph7_value *pElem = ph7_context_new_scalar(pCtx);
		int rc;
		if( pOut == 0 || pElem == 0 ){ ph7_result_bool(pCtx,0); return PH7_OK; }
		rc = FvApplyFilterInto(pCtx,pInput,pElem,iFilter,iFlags,pOpts,pDefault,zFunc);
		if( rc == PH7_OK ){
			ph7_array_add_elem(pOut,0,pElem);
			ph7_result_value(pCtx,pOut);
		}
		ph7_context_release_value(pCtx,pElem);
		ph7_context_release_value(pCtx,pOut);
		return rc;
	}
	return FvApplyFilter(pCtx,pInput,iFilter,iFlags,pOpts,pDefault,zFunc);
}
/*
 * filter_var($value, $filter = FILTER_DEFAULT, $options = 0)
 *  Validate or sanitize a value; see FvApplyFilter for the failure semantics.
 */
PH7_PRIVATE int PH7_builtin_filter_var(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int iFilter = FV_DEFAULT, iFlags = FV_REQUIRE_SCALAR;
	ph7_value *pOpts = 0, *pDefault = 0;
	if( nArg<1 ){ ph7_result_null(pCtx); return PH7_OK; }
	if( nArg>2 && FvCheckOptionsArg(pCtx,apArg[2],"filter_var",3,"options")!=PH7_OK ){
		return PH7_EXCEPTION;
	}
	FvParseFilterArgs(nArg,apArg,1,&iFilter,&iFlags,&pOpts,&pDefault);
	if( FvCheckFailureFlags(pCtx,iFlags,"filter_var",3,"options")!=PH7_OK ){
		return PH7_EXCEPTION;
	}
	if( !FvFilterIdExists(iFilter) ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Unknown filter with ID %d",iFilter);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	return FvFilterCall(pCtx,apArg[0],iFilter,iFlags,pOpts,pDefault,"filter_var");
}
/*
 * filter_input($type, $var_name, $filter = FILTER_DEFAULT, $options = 0)
 *  Look up $var_name in the requested INPUT_* superglobal, then apply the
 *  filter. Semantics verified byte-for-byte against php 8.5:
 *   - variable NOT set: 'default' option wins, else false when
 *     FILTER_NULL_ON_FAILURE is set, else null. (Note the null/false roles are
 *     INVERTED relative to a present value that fails validation, which yields
 *     default > null-if-NULL_ON_FAILURE > false via FvApplyFilter.)
 *   - variable present: delegate to FvApplyFilter.
 *  Divergence: php reads a SAPI snapshot of the original request variables
 *  captured at startup; PHL reads the live superglobal. In CLI they match for
 *  the SAPI-registered keys (SCRIPT_NAME/PHP_SELF/DOCUMENT_ROOT); keys added
 *  only to the live $_SERVER (REQUEST_TIME/PWD/…) are visible here but not in
 *  php's snapshot.
 */
PH7_PRIVATE int PH7_builtin_filter_input(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int iType, iFilter = FV_DEFAULT, iFlags = FV_REQUIRE_SCALAR;
	ph7_value *pOpts = 0, *pDefault = 0, *pSuper, *pElem;
	const char *zVar, *zSuper; int nVar; sxu32 nSuper;
	if( nArg<2 ){
		return PH7_VmThrowException(pCtx,"ArgumentCountError",
			"filter_input() expects at least 2 arguments, %d given",nArg);
	}
	iType = PH7_ValueToIntSat(apArg[0]);
	switch( iType ){
	case 0: zSuper = "_POST";   nSuper = (sxu32)sizeof("_POST")-1;   break; /* INPUT_POST */
	case 1: zSuper = "_GET";    nSuper = (sxu32)sizeof("_GET")-1;    break; /* INPUT_GET */
	case 2: zSuper = "_COOKIE"; nSuper = (sxu32)sizeof("_COOKIE")-1; break; /* INPUT_COOKIE */
	case 4: zSuper = "_ENV";    nSuper = (sxu32)sizeof("_ENV")-1;    break; /* INPUT_ENV */
	case 5: zSuper = "_SERVER"; nSuper = (sxu32)sizeof("_SERVER")-1; break; /* INPUT_SERVER */
	default:
		return PH7_VmThrowException(pCtx,"ValueError",
			"filter_input(): Argument #1 ($type) must be an INPUT_* constant");
	}
	zVar = ph7_value_to_string(apArg[1],&nVar);
	if( nArg>3 && FvCheckOptionsArg(pCtx,apArg[3],"filter_input",4,"options")!=PH7_OK ){
		return PH7_EXCEPTION;
	}
	FvParseFilterArgs(nArg,apArg,2,&iFilter,&iFlags,&pOpts,&pDefault);
	if( FvCheckFailureFlags(pCtx,iFlags,"filter_input",4,"options")!=PH7_OK ){
		return PH7_EXCEPTION;
	}
	if( !FvFilterIdExists(iFilter) ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Unknown filter with ID %d",iFilter);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Resolve the variable from the request array (missing/non-array -> not set). */
	pSuper = PH7_VmFilterInput(pCtx->pVm,iType,zSuper,nSuper);
	pElem = (pSuper && ph7_value_is_array(pSuper))
		? ph7_array_fetch(pSuper,zVar,nVar) : 0;
	if( pElem==0 ){
		/* Variable not set: default > false(if NULL_ON_FAILURE) > null. Note the
		 * false/null roles are inverted vs FvApplyFilter's present-but-fails path. */
		if( pDefault ){ ph7_result_value(pCtx,pDefault); }
		else if( iFlags & FV_NULL_ON_FAILURE ){ ph7_result_bool(pCtx,0); }
		else { ph7_result_null(pCtx); }
		return PH7_OK;
	}
	return FvFilterCall(pCtx,pElem,iFilter,iFlags,pOpts,pDefault,"filter_input");
}
/*
 * filter_list(): every filter NAME php knows, in php's order.
 */
PH7_PRIVATE int PH7_builtin_filter_list(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_value *pArray, *pVal;
	sxu32 n;
	SXUNUSED(nArg); SXUNUSED(apArg);
	pArray = ph7_context_new_array(pCtx);
	pVal = ph7_context_new_scalar(pCtx);
	if( pArray==0 || pVal==0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	for( n = 0 ; n < SX_ARRAYSIZE(aFvFilterName) ; ++n ){
		ph7_value_string(pVal,aFvFilterName[n].zName,-1);
		ph7_array_add_elem(pArray,0,pVal);
		ph7_value_reset_string_cursor(pVal);
	}
	ph7_result_value(pCtx,pArray);
	ph7_context_release_value(pCtx,pVal);
	ph7_context_release_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * filter_id(string $name): the id behind a filter name, or false. The lookup is
 * php's: exact, case-SENSITIVE, over the same table filter_list() answers.
 */
PH7_PRIVATE int PH7_builtin_filter_id(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zName; int nName; sxu32 n;
	if( nArg<1 ){
		return PH7_VmThrowException(pCtx,"ArgumentCountError",
			"filter_id() expects exactly 1 argument, %d given",nArg);
	}
	zName = ph7_value_to_string(apArg[0],&nName);
	for( n = 0 ; n < SX_ARRAYSIZE(aFvFilterName) ; ++n ){
		if( (int)SyStrlen(aFvFilterName[n].zName)==nName
		 && SyMemcmp(aFvFilterName[n].zName,zName,(sxu32)nName)==0 ){
			ph7_result_int(pCtx,aFvFilterName[n].iId);
			return PH7_OK;
		}
	}
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}
/*
 * filter_has_var(int $input_type, string $var_name): is the variable there at
 * all, before any filter runs. (Same divergence filter_input() records: php
 * reads the SAPI's startup snapshot of the request variables, PHL the live
 * superglobal.)
 */
PH7_PRIVATE int PH7_builtin_filter_has_var(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zSuper, *zVar; sxu32 nSuper; int nVar;
	ph7_value *pSuper;
	if( nArg<2 ){
		return PH7_VmThrowException(pCtx,"ArgumentCountError",
			"filter_has_var() expects exactly 2 arguments, %d given",nArg);
	}
	zSuper = FvInputSuper(PH7_ValueToIntSat(apArg[0]),&nSuper);
	if( zSuper==0 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"filter_has_var(): Argument #1 ($input_type) must be an INPUT_* constant");
	}
	zVar = ph7_value_to_string(apArg[1],&nVar);
	pSuper = PH7_VmFilterInput(pCtx->pVm,PH7_ValueToIntSat(apArg[0]),zSuper,nSuper);
	ph7_result_bool(pCtx,(pSuper && ph7_value_is_array(pSuper)
	                      && ph7_array_fetch(pSuper,zVar,nVar)) ? 1 : 0);
	return PH7_OK;
}
/*
 * The body php's filter_var_array()/filter_input_array() share.
 *
 * A plain int $options is one filter for the WHOLE array (php defaults the
 * shape flag to REQUIRE_ARRAY there, so the array is walked rather than
 * refused). A definition ARRAY is per-key: its keys name the entries to read,
 * and each value is either a filter id or the same {filter, flags, options}
 * array filter_var() takes. A key that is not in the input answers NULL when
 * $add_empty is on, and is left out otherwise.
 */
static int FvArrayHandler(ph7_context *pCtx,ph7_value *pInput,int nArg,ph7_value **apArg,
                          int iSpecArg,const char *zFunc)
{
	int bAddEmpty = 1;
	ph7_value *pSpec = (nArg>iSpecArg) ? apArg[iSpecArg] : 0;
	if( pSpec && FvCheckOptionsArg(pCtx,pSpec,zFunc,iSpecArg+1,"options")!=PH7_OK ){
		return PH7_EXCEPTION;
	}
	if( nArg>iSpecArg+1 ){ bAddEmpty = PH7_ValuePeekBool(apArg[iSpecArg+1]); }
	if( pSpec==0 || !ph7_value_is_array(pSpec) ){
		/* one filter over the whole array */
		int iFilter = pSpec ? (int)PH7_ValuePeekInt64(pSpec) : FV_DEFAULT;
		if( !FvFilterIdExists(iFilter) ){
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Unknown filter with ID %d",iFilter);
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		return FvFilterCall(pCtx,pInput,iFilter,FV_REQUIRE_ARRAY,0,0,zFunc);
	}else{
		ph7_value *pOut = ph7_context_new_array(pCtx);
		ph7_hashmap *pMap;
		ph7_hashmap_node *pNode;
		sxu32 n;
		if( pOut==0 ){ ph7_result_bool(pCtx,0); return PH7_OK; }
		pMap = (ph7_hashmap *)pSpec->x.pOther;
		pNode = PH7_HashmapFirst(pMap);
		for( n = 0 ; n < pMap->nEntry && pNode ; ++n, pNode = pNode->pPrev ){
			ph7_value sKey, sElem, *pSrc, *pRes;
			const char *zKey; int nKey;
			int iFilter = FV_DEFAULT, iFlags = FV_REQUIRE_SCALAR;
			ph7_value *pOpts = 0, *pDefault = 0;
			PH7_MemObjInit(pCtx->pVm,&sKey);
			PH7_MemObjInit(pCtx->pVm,&sElem);
			PH7_HashmapExtractNodeKey(pNode,&sKey);
			PH7_HashmapExtractNodeValue(pNode,&sElem,FALSE);
			if( !ph7_value_is_string(&sKey) ){
				PH7_MemObjRelease(&sKey); PH7_MemObjRelease(&sElem);
				ph7_context_release_value(pCtx,pOut);
				return PH7_VmThrowException(pCtx,"TypeError",
					"%s(): Argument #2 ($options) must contain only string keys",zFunc);
			}
			zKey = ph7_value_to_string(&sKey,&nKey);
			if( nKey<1 ){
				PH7_MemObjRelease(&sKey); PH7_MemObjRelease(&sElem);
				ph7_context_release_value(pCtx,pOut);
				return PH7_VmThrowException(pCtx,"ValueError",
					"%s(): Argument #2 ($options) cannot contain empty keys",zFunc);
			}
			/* the per-key spelling: a bare filter id, or filter_var()'s own
			 * {filter, flags, options} array */
			if( ph7_value_is_array(&sElem) ){
				ph7_value *pF = ph7_array_fetch(&sElem,"filter",(int)sizeof("filter")-1);
				if( pF ){ iFilter = (int)PH7_ValuePeekInt64(pF); }
				pOpts = ph7_array_fetch(&sElem,"options",(int)sizeof("options")-1);
				if( pOpts && iFilter == FV_CALLBACK ){
					iFlags = 0; /* the callable is the option; php clears the shape flags */
				}else{
					if( pOpts && !ph7_value_is_array(pOpts) ){ pOpts = 0; }
					if( pOpts ){ pDefault = ph7_array_fetch(pOpts,"default",(int)sizeof("default")-1); }
				}
				/* read after "options", as php does: given flags survive the clear */
				pF = ph7_array_fetch(&sElem,"flags",(int)sizeof("flags")-1);
				if( pF ){
					iFlags = (int)PH7_ValuePeekInt64(pF);
					if( (iFlags & (FV_REQUIRE_ARRAY|FV_FORCE_ARRAY))==0 ){ iFlags |= FV_REQUIRE_SCALAR; }
				}
			}else{
				iFilter = (int)PH7_ValuePeekInt64(&sElem);
			}
			pSrc = (pInput && ph7_value_is_array(pInput)) ? ph7_array_fetch(pInput,zKey,nKey) : 0;
			if( pSrc && !ph7_value_is_array(&sElem) && !FvFilterIdExists(iFilter) ){
				/* php's filter call raises it, so a key the input lacks says nothing */
				ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
					"Unknown filter with ID %d",iFilter);
			}
			pRes = ph7_context_new_scalar(pCtx);
			if( pRes==0 ){ PH7_MemObjRelease(&sKey); PH7_MemObjRelease(&sElem); break; }
			if( pSrc==0 ){
				if( bAddEmpty ){
					ph7_value_null(pRes);
					ph7_array_add_elem(pOut,&sKey,pRes);
				}
			}else{
				ph7_value *pSaved = pCtx->pRet;
				int rc;
				pCtx->pRet = pRes;
				rc = FvFilterCall(pCtx,pSrc,iFilter,iFlags,pOpts,pDefault,zFunc);
				pCtx->pRet = pSaved;
				if( rc != PH7_OK ){
					ph7_context_release_value(pCtx,pRes);
					PH7_MemObjRelease(&sKey); PH7_MemObjRelease(&sElem);
					ph7_context_release_value(pCtx,pOut);
					return rc;
				}
				ph7_array_add_elem(pOut,&sKey,pRes);
			}
			ph7_context_release_value(pCtx,pRes);
			PH7_MemObjRelease(&sKey);
			PH7_MemObjRelease(&sElem);
		}
		ph7_result_value(pCtx,pOut);
		ph7_context_release_value(pCtx,pOut);
		return PH7_OK;
	}
}
/*
 * filter_var_array($array, $options = FILTER_DEFAULT, $add_empty = true)
 */
PH7_PRIVATE int PH7_builtin_filter_var_array(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	if( nArg<1 ){
		return PH7_VmThrowException(pCtx,"ArgumentCountError",
			"filter_var_array() expects at least 1 argument, %d given",nArg);
	}
	if( !ph7_value_is_array(apArg[0]) ){
		return PH7_VmThrowException(pCtx,"TypeError",
			"filter_var_array(): Argument #1 ($array) must be of type array, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven)));
	}
	return FvArrayHandler(pCtx,apArg[0],nArg,apArg,1,"filter_var_array");
}
/*
 * filter_input_array($type, $options = FILTER_DEFAULT, $add_empty = true)
 *  The same handler over an INPUT_* superglobal; a source with no data at all
 *  is php's NULL rather than an empty array.
 */
PH7_PRIVATE int PH7_builtin_filter_input_array(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zSuper; sxu32 nSuper;
	ph7_value *pSuper;
	if( nArg<1 ){
		return PH7_VmThrowException(pCtx,"ArgumentCountError",
			"filter_input_array() expects at least 1 argument, %d given",nArg);
	}
	/* php's ZPP screens the arguments before it looks at the source at all. */
	if( nArg>1 && FvCheckOptionsArg(pCtx,apArg[1],"filter_input_array",2,"options")!=PH7_OK ){
		return PH7_EXCEPTION;
	}
	zSuper = FvInputSuper(PH7_ValueToIntSat(apArg[0]),&nSuper);
	if( zSuper==0 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"filter_input_array(): Argument #1 ($type) must be an INPUT_* constant");
	}
	pSuper = PH7_VmFilterInput(pCtx->pVm,PH7_ValueToIntSat(apArg[0]),zSuper,nSuper);
	if( pSuper==0 || !ph7_value_is_array(pSuper) || ph7_array_count(pSuper)<1 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	return FvArrayHandler(pCtx,pSuper,nArg,apArg,1,"filter_input_array");
}
#endif /* PH7_NEED_BUILTIN_REG */
#ifdef PH7_NEED_FMT_AND_INI
/*
 * The incremental half of the parser below: walk a partially-read record and
 * answer whether it ends INSIDE an enclosure, which is how fgetcsv() knows the
 * value contains the newline and the record continues on the next line.
 *
 * It carries its position and state across appended chunks on purpose. Deciding
 * it by re-parsing the whole accumulated record after every line is quadratic,
 * and one stray quote in a large file is exactly the input that triggers it.
 * The trailing line ending PH7_ProcessCsv strips cannot close an enclosure, so
 * this scan ignores it and both agree on every record.
 */
PH7_PRIVATE void PH7_CsvScanInit(PH7_CsvScan *pScan)
{
	pScan->iState = 0;
	pScan->nPos = 0;
}
PH7_PRIVATE int PH7_CsvScanOpen(PH7_CsvScan *pScan,const char *zIn,sxu32 nByte,
	int delim,int encl,int escape)
{
	sxu32 i = pScan->nPos;
	while( i < nByte ){
		int c = (unsigned char)zIn[i];
		switch( pScan->iState ){
		case 0: /* at a field start: whitespace only counts as padding when an
		         * enclosure is what it leads to */
			if( c != delim && SyisSpace(c) ){
				i++;
				continue;
			}
			if( c == encl ){
				pScan->iState = 2;
				i++;
				continue;
			}
			if( c == delim ){
				i++;
				continue;
			}
			pScan->iState = 1;
			continue;
		case 1: /* unquoted field: an enclosure here is ordinary content */
			if( c == delim ){
				pScan->iState = 0;
			}
			i++;
			continue;
		case 2: /* inside the enclosure */
			if( c == encl ){
				if( i + 1 < nByte && (unsigned char)zIn[i+1] == encl ){
					i += 2;   /* doubled: a literal enclosure */
					continue;
				}
				pScan->iState = 3;
				i++;
				continue;
			}
			if( escape != PH7_CSV_NO_ESCAPE && c == escape ){
				i += (i + 1 < nByte) ? 2 : 1;
				continue;
			}
			i++;
			continue;
		default: /* past the closing enclosure, up to the delimiter */
			if( c == delim ){
				pScan->iState = 0;
			}
			i++;
			continue;
		}
	}
	pScan->nPos = i;
	return pScan->iState == 2;
}
/*
 * Strip ONE trailing line ending -- "\r\n", "\n" or "\r" -- and answer the
 * length left. php applies it to the whole line before parsing, and again to
 * each UNQUOTED field's own content (which is how a lone "\n" reads back as the
 * empty string while "a\r\rb" keeps both of its carriage returns).
 */
static int CsvStripEol(const char *zIn,int nByte)
{
	if( nByte > 0 && zIn[nByte-1] == '\n' ){
		nByte--;
		if( nByte > 0 && zIn[nByte-1] == '\r' ){
			nByte--;
		}
	}else if( nByte > 0 && zIn[nByte-1] == '\r' ){
		nByte--;
	}
	return nByte;
}
/*
 * Parse one CSV record and append each field to pArray.
 *
 * A port of php's php_fgetcsv rules, derived from the oracle field by field.
 * PH7's tokenizer answered a different record for most inputs that were not
 * already trivial:
 *  - an EMPTY field was dropped along with its delimiter, so `,a` read as one
 *    column and `a,b,` as two -- every later column shifted;
 *  - a doubled enclosure was not undoubled, and the closing one was located by
 *    a parity toggle, so `"a""b"` came back with its quoting intact;
 *  - the field content was TRIMMED of whitespace and NUL bytes by the consumer,
 *    so `" a "` -- quoted precisely to keep those spaces -- lost them;
 *  - the escape character consumed the byte after it even OUTSIDE an enclosure,
 *    where php gives it no meaning at all.
 * The rules that are not guessable are the ones php's own parser reaches by
 * accident and programs depend on: whitespace before an opening enclosure is
 * skipped (but kept when no enclosure follows), whatever trails a CLOSING
 * enclosure up to the delimiter is APPENDED to the field (`"a"b` is `ab`), an
 * escape keeps BOTH bytes rather than the escaped one alone, and a record whose
 * whole text is empty is a single NULL field rather than an empty string.
 *
 * *pbOpen (optional) reports that the text ran out inside an enclosure, which is
 * how fgetcsv() knows a quoted newline means the record continues on the next
 * line.
 */
PH7_PRIVATE sxi32 PH7_ProcessCsv(
	ph7_value *pArray, /* Fields are appended here */
	const char *zInput, /* Raw input */
	int nByte,  /* Input length */
	int delim,  /* Delimiter */
	int encl,   /* Enclosure */
	int escape, /* Escape character, or PH7_CSV_NO_ESCAPE */
	int *pbOpen /* OUT: the text ended inside an enclosure */
	)
{
	ph7_vm *pVm = pArray->pVm;
	SyBlob sField;
	ph7_value sEntry;
	int nLimit = CsvStripEol(zInput,nByte);
	int i = 0;
	int bFirst = 1;
	if( pbOpen ){
		*pbOpen = 0;
	}
	SyBlobInit(&sField,&pVm->sAllocator);
	for(;;){
		int bQuoted;
		SyBlobReset(&sField);
		/* Whitespace in front of an OPENING enclosure is not part of the field --
		 * but only when an enclosure is what it leads to. */
		if( i < nLimit ){
			int t = i;
			while( t < nLimit && (unsigned char)zInput[t] != delim
			 && SyisSpace((unsigned char)zInput[t]) ){
				t++;
			}
			if( t < nLimit && (unsigned char)zInput[t] == encl ){
				i = t;
			}
		}
		if( bFirst && i >= nLimit ){
			/* A record with no text at all is ONE null field, not an empty one. */
			PH7_MemObjInit(pVm,&sEntry);
			ph7_array_add_elem(pArray,0,&sEntry);
			PH7_MemObjRelease(&sEntry);
			break;
		}
		bFirst = 0;
		bQuoted = (i < nLimit && (unsigned char)zInput[i] == encl);
		if( bQuoted ){
			int bClosed = 0;
			i++;
			if( i == nLimit ){
				/* An enclosure that opens on the LAST byte of the text: php's
				 * loop looks at the byte past it before it knows it is done --
				 * the line ending's first byte, or the string's terminating NUL
				 * -- so an escape (or enclosure) set to that byte is matched
				 * there. An escape is copied into the field, which stays open; an
				 * enclosure closes it empty. (`str_getcsv('"', ',', '"', "\0")`
				 * is "\0".) */
				int c0 = nByte > nLimit ? (unsigned char)zInput[nLimit] : 0;
				if( c0 == encl ){
					bClosed = 1;
				}else if( escape != PH7_CSV_NO_ESCAPE && c0 == escape ){
					char cByte = (char)c0;
					SyBlobAppend(&sField,(const void *)&cByte,sizeof(char));
				}
			}
			while( !bClosed && i < nLimit ){
				int c = (unsigned char)zInput[i];
				/* The ENCLOSURE is tested first, which only shows when the two
				 * are the same character: `str_getcsv('"aa"b', ',', '"', '"')`
				 * closes on the second quote rather than escaping past it. (The
				 * WRITER's order is the other way round -- php's is too.) */
				if( c == encl ){
					if( i + 1 < nLimit && (unsigned char)zInput[i+1] == encl ){
						/* Doubled: one literal enclosure. */
						SyBlobAppend(&sField,(const void *)&zInput[i],sizeof(char));
						i += 2;
						continue;
					}
					i++;
					bClosed = 1;
					break;
				}
				if( escape != PH7_CSV_NO_ESCAPE && c == escape ){
					/* php keeps the escape AND the byte it protects. */
					SyBlobAppend(&sField,(const void *)&zInput[i],sizeof(char));
					i++;
					if( i < nLimit ){
						SyBlobAppend(&sField,(const void *)&zInput[i],sizeof(char));
						i++;
					}
					continue;
				}
				SyBlobAppend(&sField,(const void *)&zInput[i],sizeof(char));
				i++;
			}
			if( !bClosed ){
				/* The text ran out with the enclosure still open, so the line
				 * ending stripped off the top is INSIDE the value: php puts it
				 * back (which is also how a record that continues on the next
				 * line keeps its embedded newline). */
				if( nByte > nLimit ){
					SyBlobAppend(&sField,(const void *)&zInput[nLimit],
						(sxu32)(nByte - nLimit));
				}
				if( pbOpen ){
					*pbOpen = 1;
				}
			}
			/* Whatever trails the closing enclosure belongs to the field too. */
			while( i < nLimit && (unsigned char)zInput[i] != delim ){
				SyBlobAppend(&sField,(const void *)&zInput[i],sizeof(char));
				i++;
			}
		}else{
			int iStart = i;
			int nRaw;
			while( i < nLimit && (unsigned char)zInput[i] != delim ){
				i++;
			}
			nRaw = CsvStripEol(&zInput[iStart],i - iStart);
			if( nRaw > 0 ){
				SyBlobAppend(&sField,(const void *)&zInput[iStart],(sxu32)nRaw);
			}
		}
		PH7_MemObjInitFromString(pVm,&sEntry,0);
		if( SyBlobLength(&sField) > 0 ){
			ph7_value_string(&sEntry,(const char *)SyBlobData(&sField),
				(int)SyBlobLength(&sField));
		}
		ph7_array_add_elem(pArray,0,&sEntry);
		PH7_MemObjRelease(&sEntry);
		if( i < nLimit && (unsigned char)zInput[i] == delim ){
			/* A trailing delimiter still opens one more (empty) field. */
			i++;
			continue;
		}
		break;
	}
	SyBlobRelease(&sField);
	return SXRET_OK;
}
/*
 * Validate a CSV $separator/$enclosure/$escape argument like php 8 and
 * extract its character. $separator/$enclosure must be exactly one
 * character; $escape may also be empty, which disables escape processing
 * (the caller gets PH7_CSV_NO_ESCAPE). The argument is coerced to string
 * first like php's ZPP, so an int 5 separates on "5"; null and array
 * arguments never reach here — the central type screen rejects them.
 * Returns PH7_OK on success; otherwise the ValueError has been thrown and
 * the caller must return the propagated status.
 */
PH7_PRIVATE sxi32 PH7_CsvCharArg(ph7_context *pCtx,ph7_value *pArg,int iArg,
	const char *zName,int bAllowEmpty,int *pChar)
{
	const char *zPtr;
	int n;
	zPtr = ph7_value_to_string(pArg,&n);
	if( n == 1 ){
		/* UNSIGNED: every comparison downstream is against a byte read out of a
		 * field, so a separator of "\xE9" stored as a negative char would match
		 * nothing at all and the field would go out unquoted. */
		*pChar = (unsigned char)zPtr[0];
		return PH7_OK;
	}
	if( n < 1 && bAllowEmpty ){
		*pChar = PH7_CSV_NO_ESCAPE;
		return PH7_OK;
	}
	return PH7_VmThrowException(pCtx,"ValueError",
		"%s(): Argument #%d ($%s) must be %sa single character",
		ph7_function_name(pCtx),iArg,zName,bAllowEmpty ? "empty or " : ""
		);
}
/*
 * array str_getcsv(string $input[,string $delimiter = ','[,string $enclosure = '"' [,string $escape='\\']]])
 *  Parse a CSV string into an array.
 * Parameters
 *  $input
 *   The string to parse.
 *  $delimiter
 *   Set the field delimiter (one character only).
 *  $enclosure
 *   Set the field enclosure character (one character only).
 *  $escape
 *   Set the escape character (one character only). Defaults as a backslash (\)
 * Return
 *  An indexed array containing the CSV fields or NULL on failure.
 */
PH7_PRIVATE int PH7_builtin_str_getcsv(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zInput;
	ph7_value *pArray;
	int delim  = ',';   /* Delimiter */
	int encl   = '"' ;  /* Enclosure */
	int escape = '\\';  /* Escape character */
	int nLen;
	if( nArg < 1 || !ph7_value_is_string(apArg[0]) ){
		/* Missing/Invalid arguments,return NULL */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* Extract the raw input */
	zInput = ph7_value_to_string(apArg[0],&nLen);
	if( nArg > 1 ){
		sxi32 rc = PH7_CsvCharArg(pCtx,apArg[1],2,"separator",0,&delim);
		if( rc != PH7_OK ){
			return rc;
		}
		if( nArg > 2 ){
			rc = PH7_CsvCharArg(pCtx,apArg[2],3,"enclosure",0,&encl);
			if( rc != PH7_OK ){
				return rc;
			}
			if( nArg > 3 ){
				rc = PH7_CsvCharArg(pCtx,apArg[3],4,"escape",1,&escape);
				if( rc != PH7_OK ){
					return rc;
				}
			}
		}
	}
	/* Create our array */
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		/* Surface a fatal instead of silently returning null on OOM */
		return PH7_ContextMemoryError(pCtx);
	}
	/* Parse the raw input */
	PH7_ProcessCsv(pArray,zInput,nLen,delim,encl,escape,0);
	/* Return the freshly created array */
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * Is the collected tag (`<a href=...>`, `</a>`) one of the allowed ones?
 *
 * php normalizes what it collected — lowercased, leading/trailing whitespace
 * dropped, everything after the tag NAME dropped, a closing `</x>` read as
 * `<x>` — and then looks for that `<name>` as a SUBSTRING of the allow string,
 * which is why the allow list is written as `"<a><b>"` and why a tag name that
 * is a prefix of an allowed one is refused.
 */
static int FvTagAllowed(const char *zTag,int nTag,const char *zAllow,int nAllow)
{
	char zNorm[128];
	int n = 0, i = 0, state = 0, done = 0;
	if( nTag<1 || nAllow<1 ){ return 0; }
	while( !done && i<=nTag && n<(int)sizeof(zNorm)-2 ){
		/* php walks past the collected span into its NUL terminator */
		int c = (i<nTag) ? SyToLower((unsigned char)zTag[i]) : 0;
		switch( c ){
		case '<':
			zNorm[n++] = (char)c;
			break;
		case '>':
			done = 1;
			break;
		default:
			if( c && !SyisSpace((unsigned char)c) ){
				if( state==0 ){ state = 1; }
				if( c!='/' || (i>0 && zTag[i-1]!='<' && !(i+1<nTag && zTag[i+1]=='>')) ){
					zNorm[n++] = (char)c;
				}
			}else{
				if( state==1 ){ done = 1; }
				if( c==0 ){ done = 1; }
			}
			break;
		}
		i++;
	}
	zNorm[n++] = '>';
	zNorm[n] = 0;
	/* the allow list is matched case-insensitively as a substring */
	for( i=0; i+n<=nAllow; i++ ){
		int j;
		for( j=0; j<n; j++ ){
			if( SyToLower((unsigned char)zAllow[i+j]) != (unsigned char)zNorm[j] ){ break; }
		}
		if( j==n ){ return 1; }
	}
	return 0;
}
/*
 * strip_tags(), a port of php's own state machine.
 *
 * State 0 is the output, state 1 an html tag, state 2 a php tag, state 3 an
 * `<!` construct and state 4 a comment. What the previous hand-rolled scan (find
 * a '<', drop through to the next '>') got wrong is everything the machine
 * tracks beside the two brackets: a '<' followed by WHITESPACE is text and not a
 * tag opener; a quoted attribute may hold a '>' without closing the tag; a
 * nested '<' inside a tag raises a depth that the matching '>' lowers; a NUL is
 * dropped rather than ending the scan; `<?php ... ?>`, `<!-- ... -->` and
 * `<!DOCTYPE ...>` each have their own exit rule; and an unterminated tag eats
 * the rest of the input instead of reappearing as text.
 */
PH7_PRIVATE sxi32 PH7_StripTagsFromString(ph7_context *pCtx,const char *zIn,int nByte,const char *zTaglist,int nTaglen,int bTagSpaces)
{
	SyBlob sOut, sTag;
	int i = 0, state = 0, depth = 0, in_q = 0, br = 0, is_xml = 0;
	int lc = 0;
	int bAllow = (zTaglist && nTaglen>0);
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	SyBlobInit(&sTag,&pCtx->pVm->sAllocator);
	while( i<nByte ){
		unsigned char c = (unsigned char)zIn[i];
		/* php reads one byte past the current one; its buffer is NUL-terminated */
		unsigned char nx = (i+1<nByte) ? (unsigned char)zIn[i+1] : 0;
		switch( state ){
		case 0:
			if( c==0 ){
				break;
			}else if( c=='<' && !in_q ){
				if( SyisSpace(nx) && !bTagSpaces ){
					SyBlobAppend(&sOut,&zIn[i],1);
					break;
				}
				lc = '<';
				state = 1;
				if( bAllow ){ SyBlobAppend(&sTag,"<",1); }
				i++;
				continue;
			}else if( c=='>' ){
				if( depth ){ depth--; break; }
				if( in_q ){ break; }
				SyBlobAppend(&sOut,&zIn[i],1);
			}else{
				SyBlobAppend(&sOut,&zIn[i],1);
			}
			break;
		case 1:
			if( c==0 ){
				break;
			}else if( c=='<' && !in_q ){
				if( SyisSpace(nx) && !bTagSpaces ){
					if( bAllow ){ SyBlobAppend(&sTag,&zIn[i],1); }
					break;
				}
				depth++;
				break;
			}else if( c=='>' ){
				if( depth ){ depth--; break; }
				if( in_q ){ break; }
				lc = '>';
				if( is_xml && i>=1 && zIn[i-1]=='-' ){ break; }
				in_q = state = is_xml = 0;
				if( bAllow ){
					SyBlobAppend(&sTag,">",1);
					if( FvTagAllowed((const char *)SyBlobData(&sTag),(int)SyBlobLength(&sTag),
					                 zTaglist,nTaglen) ){
						SyBlobAppend(&sOut,SyBlobData(&sTag),SyBlobLength(&sTag));
					}
					SyBlobReset(&sTag);
				}
				i++;
				continue;
			}else if( c=='"' || c=='\'' ){
				if( i!=0 && (!in_q || (int)c==in_q) ){
					in_q = in_q ? 0 : (int)c;
				}
				if( bAllow ){ SyBlobAppend(&sTag,&zIn[i],1); }
			}else if( c=='!' && i>=1 && zIn[i-1]=='<' ){
				state = 3;
				lc = c;
				i++;
				continue;
			}else if( c=='?' && i>=1 && zIn[i-1]=='<' ){
				br = 0;
				state = 2;
				i++;
				continue;
			}else{
				if( bAllow ){ SyBlobAppend(&sTag,&zIn[i],1); }
			}
			break;
		case 2:
			if( c=='(' ){
				if( lc!='"' && lc!='\'' ){ lc = '('; br++; }
			}else if( c==')' ){
				if( lc!='"' && lc!='\'' ){ lc = ')'; br--; }
			}else if( c=='>' ){
				if( depth ){ depth--; break; }
				if( in_q ){ break; }
				if( !br && i>=1 && lc!='"' && zIn[i-1]=='?' ){
					in_q = state = 0;
					SyBlobReset(&sTag);
					i++;
					continue;
				}
			}else if( c=='"' || c=='\'' ){
				if( i>=1 && zIn[i-1]!='\\' ){
					if( lc==(int)c ){ lc = 0; }
					else if( lc!='\\' ){ lc = (int)c; }
					if( i!=0 && (!in_q || (int)c==in_q) ){
						in_q = in_q ? 0 : (int)c;
					}
				}
			}else if( c=='l' || c=='L' ){
				/* `<?xml` is not php: back to the html state */
				if( state==2 && i>4
				 && (zIn[i-1]=='m' || zIn[i-1]=='M')
				 && (zIn[i-2]=='x' || zIn[i-2]=='X')
				 && zIn[i-3]=='?' && zIn[i-4]=='<' ){
					state = 1; is_xml = 1;
					i++;
					continue;
				}
			}
			break;
		case 3:
			if( c=='>' ){
				if( depth ){ depth--; break; }
				if( in_q ){ break; }
				in_q = state = 0;
				SyBlobReset(&sTag);
				i++;
				continue;
			}else if( c=='"' || c=='\'' ){
				if( i!=0 && zIn[i-1]!='\\' && (!in_q || (int)c==in_q) ){
					in_q = in_q ? 0 : (int)c;
				}
			}else if( c=='-' ){
				if( i>=2 && zIn[i-1]=='-' && zIn[i-2]=='!' ){
					state = 4;
					i++;
					continue;
				}
			}else if( c=='E' || c=='e' ){
				/* the !DOCTYPE exception */
				if( i>6
				 && (zIn[i-1]=='p'||zIn[i-1]=='P') && (zIn[i-2]=='y'||zIn[i-2]=='Y')
				 && (zIn[i-3]=='t'||zIn[i-3]=='T') && (zIn[i-4]=='c'||zIn[i-4]=='C')
				 && (zIn[i-5]=='o'||zIn[i-5]=='O') && (zIn[i-6]=='d'||zIn[i-6]=='D') ){
					state = 1;
					i++;
					continue;
				}
			}
			break;
		default: /* state 4: inside a comment */
			if( c=='>' && !in_q && i>=2 && zIn[i-1]=='-' && zIn[i-2]=='-' ){
				in_q = state = 0;
				SyBlobReset(&sTag);
			}
			break;
		}
		i++;
	}
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
	SyBlobRelease(&sTag);
	return SXRET_OK;
}
/*
 * string strip_tags(string $str[,string $allowable_tags])
 *   Strip HTML and PHP tags from a string.
 * Parameters
 *  $str
 *  The input string.
 * $allowable_tags
 *  You can use the optional second parameter to specify tags which should not be stripped.
 * Return
 *  Returns the stripped string.
 */
static int VmStripTagsListWalk(ph7_value *pKey,ph7_value *pData,void *pUserData)
{
	SyBlob *pOut = (SyBlob *)pUserData;
	ph7_value sTmp;
	const char *zTag; int nTag;
	SXUNUSED(pKey);
	/* through a COPY: the array is the caller's */
	PH7_MemObjInit(pData->pVm,&sTmp);
	zTag = ph7_value_to_string(PH7_ValuePeek(pData,&sTmp),&nTag);
	SyBlobAppend(pOut,"<",1);
	if( nTag>0 ){ SyBlobAppend(pOut,zTag,(sxu32)nTag); }
	SyBlobAppend(pOut,">",1);
	PH7_MemObjRelease(&sTmp);
	return PH7_OK;
}
PH7_PRIVATE int PH7_builtin_strip_tags(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zTaglist = 0;
	const char *zString;
	SyBlob sTags;
	int nTaglen = 0;
	int nLen;
	if( nArg < 1 ){
		/* Missing arguments,return the empty string */
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	/* The string, whatever scalar or stringable object it was handed as (the
	 * signature screen has already refused anything else): `strip_tags(123)` is
	 * "123", not the empty string. */
	zString = ph7_value_to_string(apArg[0],&nLen);
	SyBlobInit(&sTags,&pCtx->pVm->sAllocator);
	if( nArg > 1 && ph7_value_is_object(apArg[1]) ){
		/* a stringable object is the STRING spelling of the list */
		sxi32 rcTl = PH7_ValueToStringUV(pCtx,apArg[1],&zTaglist,&nTaglen);
		if( rcTl != SXRET_OK ){
			return rcTl;
		}
	}else if( nArg > 1 && !ph7_value_is_array(apArg[1]) && !ph7_value_is_null(apArg[1]) ){
		/* Allowed tag (a scalar is its string) */
		zTaglist = ph7_value_to_string(apArg[1],&nTaglen);
	}else if( nArg > 1 && ph7_value_is_array(apArg[1]) ){
		/* php 7.4's ARRAY spelling of the same list: each entry is a bare tag
		 * NAME, and php builds the `<a><b>` string out of them. */
		ph7_array_walk(apArg[1],VmStripTagsListWalk,&sTags);
		zTaglist = (const char *)SyBlobData(&sTags);
		nTaglen = (int)SyBlobLength(&sTags);
	}
	/* Process input */
	PH7_StripTagsFromString(pCtx,zString,nLen,zTaglist,nTaglen,0);
	SyBlobRelease(&sTags);
	return PH7_OK;
}
#endif /* PH7_NEED_FMT_AND_INI */
#ifdef PH7_NEED_FMT_AND_INI
/*
 * Parse an INI string.

 * According to wikipedia
 *  The INI file format is an informal standard for configuration files for some platforms or software.
 *  INI files are simple text files with a basic structure composed of "sections" and "properties".
 *  Format
*    Properties
*     The basic element contained in an INI file is the property. Every property has a name and a value
*     delimited by an equals sign (=). The name appears to the left of the equals sign.
*     Example:
*      name=value
*    Sections
*     Properties may be grouped into arbitrarily named sections. The section name appears on a line by itself
*     in square brackets ([ and ]). All properties after the section declaration are associated with that section.
*     There is no explicit "end of section" delimiter; sections end at the next section declaration
*     or the end of the file. Sections may not be nested.
*     Example:
*      [section]
*   Comments
*    Semicolons (;) at the beginning of the line indicate a comment. Comment lines are ignored.
* This function return an array holding parsed values on success.FALSE otherwise.
*/
/*
 * The ini scanner's ${NAME} expansion, php's zend_ini_get_var(): a known ini
 * OPTION answers first and the process environment second, then the
 * `${NAME:-fallback}` text, then the empty string — a defined CONSTANT
 * deliberately does NOT answer here (that is the bare-identifier rule below).
 * Only an UNSET name reaches the fallback: one set to the EMPTY string answers
 * that empty string, which is why the environment lookup is judged by its
 * return code and not by what it wrote. The VFS environment reader answers
 * through the call context's RESULT slot (it was written for getenv()), so the
 * read borrows pCtx->pRet around the call and empties it again; the parse's own
 * result is not written until the very end.
 */
static void VmIniExpandDollarVar(ph7_context *pCtx,const char *zName,sxu32 nName,SyBlob *pOut,
	const char *zFall,sxu32 nFall)
{
	char zVar[128];
	SyBlob sVal;
	if( nName >= sizeof(zVar) ){
		return; /* php answers "" for an unknown name; an unreasonable one is unknown */
	}
	if( nName > 0 ){
		SyMemcpy(zName,zVar,nName);
	}
	zVar[nName] = 0;
	if( nName > 0 ){
		SyBlobInit(&sVal,&pCtx->pVm->sAllocator);
		PH7_VmIniGetStr(pCtx->pVm,zVar,&sVal);
		if( SyBlobLength(&sVal) > 0 ){
			SyBlobAppend(pOut,SyBlobData(&sVal),SyBlobLength(&sVal));
			SyBlobRelease(&sVal);
			return;
		}
		SyBlobRelease(&sVal);
		{
			const ph7_vfs *pVfs = pCtx->pVm->pEngine->pVfs;
			ph7_value *pRet = pCtx->pRet;
			sxu32 nBefore = SyBlobLength(&pRet->sBlob);
			if( pVfs && pVfs->xGetenv ){
				if( pVfs->xGetenv(zVar,pCtx) == PH7_OK ){
					if( SyBlobLength(&pRet->sBlob) > nBefore ){
						SyBlobAppend(pOut,(const char *)SyBlobData(&pRet->sBlob) + nBefore,
							SyBlobLength(&pRet->sBlob) - nBefore);
					}
					ph7_value_reset_string_cursor(pRet);
					return;
				}
				ph7_value_reset_string_cursor(pRet);
			}
		}
	}
	if( nFall > 0 ){
		SyBlobAppend(pOut,zFall,nFall);
	}
}
/*
 * php's ini VALUE grammar, derived from Zend/zend_ini_scanner.l and
 * Zend/zend_ini_parser.y and re-derived against the running php.
 *
 * An unquoted value is NOT one literal token. The scanner cuts it up -- a
 * maximal run of value bytes is ONE token, and `&`, `|`, `^`, `~`, `!`, `(`
 * and `)` are operators of their own -- and the parser either CONCATENATES
 * the pieces, when no operator appears, or evaluates them as a 32-bit
 * bitwise expression:
 *
 *   . `foo bar`           -> "foo bar": two pieces joined, each looked up as
 *                           a constant and left standing as its own name
 *                           when none is defined.
 *   . `E_ALL & ~E_NOTICE` -> "30711": every operand goes through atoi(), the
 *                           whole thing is computed in an `int`, and the
 *                           DECIMAL TEXT of that int is what gets stored.
 *   . `foo|bar`           -> "0": the same rule, and neither name reads as a
 *                           number.
 *   . `something (note)`  -> a syntax error -- and one syntax error anywhere
 *                           makes the WHOLE parse answer FALSE.
 *
 * A run is one token, so `MYC.x` is those five bytes and never the constant:
 * the constant lookup fires only when the run is exactly an identifier, and
 * the numeric shape INI_SCANNER_TYPED converts fires only when the run is
 * exactly a number (`1e3` is a string, `007` is the int 7).
 *
 * The boolean words are tokens of their own, so they may stand as the whole
 * value and nowhere else: `on x` and `x on` are both syntax errors.
 */
#define VM_INI_VAL_MAX_DEPTH 32
typedef struct VmIniVal VmIniVal;
struct VmIniVal {
	ph7_context *pCtx;
	const char *zCur;
	const char *zEnd;
	const char *zErr;    /* first byte of the offending token, 0 while all is well */
	const char *zTok;    /* how php's parser names that token in its warning */
	char zOp[32];        /* room for the `'X'` an operator is named by, and for
	                      * the `, expecting '='` an offset statement adds */
};
/*
 * One parsed piece: the text php would store in INI_SCANNER_NORMAL, plus the
 * two marks INI_SCANNER_TYPED needs -- whether an operator ran (the value is
 * that int) and whether the leading token was a NUMBER (php's parser carries
 * that mark through a concatenation and through parentheses, so `((1))` and
 * `1 ` are ints while `(E_ALL)` and `1 2` are strings).
 */
typedef struct VmIniRes VmIniRes;
struct VmIniRes {
	SyBlob sText;
	sxi32 iNum;
	int bOp;
	int bNumTok;
};
static const struct {
	const char *zWord;
	sxu32 nWord;
	const char *zTok;
	int iKind;           /* 1: true, 0: false, 2: null */
} aIniBool[] = {
	{ "true" ,4,"BOOL_TRUE" ,1 }, { "on"  ,2,"BOOL_TRUE" ,1 }, { "yes",3,"BOOL_TRUE",1 },
	{ "false",5,"BOOL_FALSE",0 }, { "off" ,3,"BOOL_FALSE",0 }, { "no" ,2,"BOOL_FALSE",0 },
	{ "none" ,4,"BOOL_FALSE",0 }, { "null",4,"NULL_NULL" ,2 }
};
static int VmIniValIsBinOp(int c)
{
	return c == '|' || c == '&' || c == '^';
}
static int VmIniValIsOperator(int c)
{
	return VmIniValIsBinOp(c) || c == '~' || c == '!' || c == '(' || c == ')';
}
/*
 * php's VALUE_CHARS: every byte a run may hold. A `$` joins the run only when
 * a byte that is not `{` follows it (php's LITERAL_DOLLAR), so `$x` is text
 * and `${x}` is a variable.
 */
static int VmIniValRunChar(const char *z,const char *zEnd,int *pnLen)
{
	int c = (unsigned char)z[0];
	if( c == '$' ){
		if( &z[1] < zEnd && z[1] != '{' ){
			*pnLen = (z[1] == '\\' && &z[2] < zEnd) ? 3 : 2;
			return 1;
		}
		return 0;
	}
	if( c == '=' || c == ' ' || c == '\t' || c == '\n' || c == '\r'
	 || c == ';' || c == '"' || c == '\'' || VmIniValIsOperator(c) ){
		return 0;
	}
	*pnLen = 1;
	return 1;
}
static int VmIniValBoolWord(const char *z,sxu32 n)
{
	sxu32 i;
	for( i = 0 ; i < SX_ARRAYSIZE(aIniBool) ; i++ ){
		if( n == aIniBool[i].nWord && SyStrnicmp(z,aIniBool[i].zWord,n) == 0 ){
			return (int)i;
		}
	}
	return -1;
}
/* php's NUMBER: `-?[0-9]+`, or a decimal with digits on at least one side and
 * no sign at all (`-0.5` is therefore a string, not a number). */
static int VmIniValRunIsNumber(const char *z,sxu32 n)
{
	sxu32 i = 0,nDig = 0,nDot = 0;
	if( n < 1 ){
		return 0;
	}
	if( z[0] == '-' ){
		for( i = 1 ; i < n ; i++ ){
			if( z[i] < '0' || z[i] > '9' ){
				return 0;
			}
			nDig++;
		}
		return nDig > 0;
	}
	for( ; i < n ; i++ ){
		if( z[i] >= '0' && z[i] <= '9' ){
			nDig++;
		}else if( z[i] == '.' ){
			nDot++;
		}else{
			return 0;
		}
	}
	return nDig > 0 && nDot < 2;
}
static int VmIniValRunIsName(const char *z,sxu32 n)
{
	sxu32 i;
	if( n < 1 || (unsigned char)z[0] >= 0xc0 || (!SyisAlpha(z[0]) && z[0] != '_') ){
		return 0;
	}
	for( i = 1 ; i < n ; i++ ){
		if( (unsigned char)z[i] >= 0xc0 || (!SyisAlphaNum(z[i]) && z[i] != '_') ){
			return 0;
		}
	}
	return 1;
}
/*
 * php's INITIAL TOKENS, narrowed to the bytes that can actually be met at the
 * end of a label: the scanner hands any of its punctuation set (`:`, `.`, a
 * quote, a paren, an arithmetic or bitwise sign, `%$!~<>?@{}`) to the parser
 * as itself, but a `{LABEL_CHAR}+` run swallows all of them except these
 * twelve -- plus `=` and `[`, which have statements of their own. So `a.b`,
 * `a:b` and `a'b` are ordinary keys while `a&b` is not a key at all.
 */
static int VmIniVarNameChar(int c);
static int VmIniLabelStopIsToken(int c)
{
	return c == '&' || c == '|' || c == '^' || c == '$' || c == '~'
		|| c == '(' || c == ')' || c == '{' || c == '}' || c == '!'
		|| c == '"' || c == ']';
}
/*
 * php's comment rule is `[;][^\r\n]*{NEWLINE}`: it returns END_OF_LINE and
 * takes the line with it -- but a comment running into the end of the input
 * matches no rule at all, and the parser meets the end of file instead.
 */
static int VmIniCommentEndsLine(const char *z,const char *zEnd)
{
	for( ; z < zEnd ; z++ ){
		if( z[0] == '\n' || z[0] == '\r' ){
			return 1;
		}
	}
	return 0;
}
/*
 * php's INITIAL holds a rule for each of its bool words ahead of the one that
 * reads a LABEL, and no statement of its grammar starts with the token they
 * return: `on = 1` is a syntax error where `onx = 1` is the entry "onx". The
 * word has to OPEN the run -- the rule carries no leading blanks of its own,
 * so `  on = 1` is still the entry "on" -- and its `{TABS_AND_SPACES}*` tail
 * is what lets it outrun a LABEL, which stops dead at a TAB. flex takes the
 * longest match and, on a tie, the earliest rule, so `on\t= 1` is BOOL_TRUE,
 * `on x = 1` is the entry "on x", and `none = 1` is BOOL_FALSE only because
 * the four-byte word outruns the two-byte one inside it.
 *
 * nRun is the length of the `{LABEL}` run competing for the same bytes.
 */
static const char * VmIniStmtBoolTok(const char *z,const char *zEnd,int nRun)
{
	const char *zTok = 0;
	int nBest = 0;
	sxu32 i;
	for( i = 0 ; i < SX_ARRAYSIZE(aIniBool) ; i++ ){
		const char *zTail;
		sxu32 nWord = aIniBool[i].nWord;
		int nMatch;
		if( (sxu32)(zEnd - z) < nWord || SyStrnicmp(z,aIniBool[i].zWord,nWord) != 0 ){
			continue;
		}
		zTail = &z[nWord];
		while( zTail < zEnd && (zTail[0] == ' ' || zTail[0] == '\t') ){
			zTail++;
		}
		nMatch = (int)(zTail - z);
		if( nMatch > nBest ){
			nBest = nMatch;
			zTok = aIniBool[i].zTok;
		}
	}
	return nBest >= nRun ? zTok : 0;
}
/*
 * Which rule eats the blank run standing at a statement position decides what
 * the statement behind it IS, because a SPACE is a LABEL_CHAR and a TAB is
 * not. `{TABS_AND_SPACES}*[=]`, the comment rule and the newline rule outrun
 * everything; failing those, `{LABEL}` and `{LABEL}"["` swallow a SPACES-ONLY
 * run and trim it back off the name, and only a run holding a TAB is left to
 * `{TABS_AND_SPACES}+` and thrown away whole. So `  [s]` is the OFFSET
 * `  `[s] where `\t[s]` is the section, and `  on = 1` is the entry "on"
 * where `\ton = 1` opens with php's BOOL_TRUE.
 *
 * Answers the byte the next token starts at.
 */
static const char * VmIniStmtStart(const char *z,const char *zEnd)
{
	const char *zBlank = z;
	int bTab = 0;
	while( z < zEnd && (z[0] == ' ' || z[0] == '\t') ){
		if( z[0] == '\t' ){
			bTab = 1;
		}
		z++;
	}
	if( !bTab && z > zBlank && z < zEnd
	 && z[0] != '=' && z[0] != ';' && z[0] != '\n' && z[0] != '\r' ){
		return zBlank;   /* the label run owns the spaces */
	}
	return z;
}
/*
 * Name the token php's INITIAL reads at this position the way its parser names
 * it. Three rules overlap here and flex ranks them by length, then by the
 * order they are written in: `{LABEL}"["` is TC_OFFSET (TC_SECTION when the
 * run in front of the bracket is empty), the bool words come next, and
 * `{LABEL}` is last -- which is why `a[x] [y]` is an unexpected TC_OFFSET and
 * `a[x]\t[y]` an unexpected TC_SECTION. With bAfterOffset the statement is
 * already committed -- `TC_OFFSET option_offset ']' '=' string_or_value` is
 * the only shape an offset has -- so every name carries php's
 * `, expecting '='`, and a byte that would merely have ended a bare-label
 * statement is refused here too.
 */
static const char * VmIniLabelStopTok(VmIniVal *p,const char *z,const char *zEnd,int bAfterOffset)
{
	const char *zName;
	const char *zRun = z;
	char *zOut = p->zOp;
	while( zRun < zEnd && VmIniVarNameChar((unsigned char)zRun[0]) ){
		zRun++;
	}
	if( zRun > z ){
		if( zRun < zEnd && zRun[0] == '[' ){
			zName = "TC_OFFSET";
		}else{
			zName = VmIniStmtBoolTok(z,zEnd,(int)(zRun - z));
			if( zName == 0 ){
				zName = "TC_LABEL";
			}
		}
	}else if( z >= zEnd || z[0] == 0 ){
		zName = "end of file";
	}else if( z[0] == '\n' || z[0] == '\r' ){
		zName = "END_OF_LINE";
	}else if( z[0] == ';' ){
		zName = VmIniCommentEndsLine(z,zEnd) ? "END_OF_LINE" : "end of file";
	}else if( z[0] == '[' ){
		zName = "TC_SECTION";
	}else if( VmIniLabelStopIsToken((unsigned char)z[0]) ){
		zName = 0;   /* the byte names itself */
	}else{
		zName = "TC_LABEL";
	}
	if( zName ){
		while( zName[0] ){
			*zOut++ = *zName++;
		}
	}else{
		*zOut++ = '\'';
		*zOut++ = z[0];
		*zOut++ = '\'';
	}
	if( bAfterOffset ){
		const char *zWant = ", expecting '='";
		while( zWant[0] ){
			*zOut++ = *zWant++;
		}
	}
	zOut[0] = 0;
	return p->zOp;
}
static void VmIniValBlanks(VmIniVal *p)
{
	while( p->zCur < p->zEnd && (p->zCur[0] == ' ' || p->zCur[0] == '\t') ){
		p->zCur++;
	}
}
/* Name the token sitting at the cursor the way php's parser names it in its
 * `syntax error, unexpected ...` warning. */
static const char * VmIniValTokName(VmIniVal *p)
{
	int nLen;
	if( p->zCur >= p->zEnd ){
		return "END_OF_LINE";
	}
	if( VmIniValIsOperator(p->zCur[0]) || p->zCur[0] == '"' ){
		p->zOp[0] = '\'';
		p->zOp[1] = p->zCur[0];
		p->zOp[2] = '\'';
		p->zOp[3] = 0;
		return p->zOp;
	}
	if( p->zCur[0] == ' ' || p->zCur[0] == '\t' ){
		return "TC_WHITESPACE";
	}
	if( p->zCur[0] == '\'' ){
		return "TC_RAW";
	}
	if( VmIniValRunChar(p->zCur,p->zEnd,&nLen) ){
		const char *z = p->zCur;
		sxu32 nRun;
		int iBool;
		do {
			z += nLen;
		}while( z < p->zEnd && VmIniValRunChar(z,p->zEnd,&nLen) );
		nRun = (sxu32)(z - p->zCur);
		iBool = VmIniValBoolWord(p->zCur,nRun);
		if( iBool >= 0 ){
			return aIniBool[iBool].zTok;
		}
		if( VmIniValRunIsNumber(p->zCur,nRun) ){
			return "TC_NUMBER";
		}
		return VmIniValRunIsName(p->zCur,nRun) ? "TC_CONSTANT" : "TC_STRING";
	}
	return "END_OF_LINE";
}
static void VmIniResInit(VmIniRes *pRes,ph7_context *pCtx)
{
	SyBlobInit(&pRes->sText,&pCtx->pVm->sAllocator);
	pRes->iNum = 0;
	pRes->bOp = 0;
	pRes->bNumTok = 0;
}
static void VmIniResRelease(VmIniRes *pRes)
{
	SyBlobRelease(&pRes->sText);
}
/*
 * php's get_int_val(): atoi() over the piece's text -- 0 when the text does
 * not start with a number, and the LOW 32 BITS of what it reads when it does,
 * because atoi() reads a long and hands back an int (`4294967296|0` is 0 and
 * `2147483648|0` is -2147483648). A number too wide for the long saturates
 * first, so `99999999999999999999|0` is -1.
 */
static sxi32 VmIniResInt(VmIniRes *pRes)
{
	const char *z,*zEnd;
	sxi64 iVal = 0;
	int bNeg = 0;
	if( pRes->bOp ){
		return pRes->iNum;
	}
	z = (const char *)SyBlobData(&pRes->sText);
	zEnd = &z[SyBlobLength(&pRes->sText)];
	while( z < zEnd && (z[0] == ' ' || z[0] == '\t') ){
		z++;
	}
	if( z < zEnd && (z[0] == '-' || z[0] == '+') ){
		bNeg = (z[0] == '-');
		z++;
	}
	for( ; z < zEnd && z[0] >= '0' && z[0] <= '9' ; z++ ){
		if( iVal > (SXI64_HIGH - (z[0] - '0')) / 10 ){
			/* strtol() stops at its own ceiling, whose low 32 bits are -1;
			 * at its floor, they are 0 */
			return bNeg ? 0 : -1;
		}
		iVal = iVal * 10 + (z[0] - '0');
	}
	return (sxi32)(bNeg ? -iVal : iVal);
}
static void VmIniResSetInt(VmIniRes *pRes,sxi32 iVal)
{
	char zBuf[32];
	int nBuf = SyBufferFormat(zBuf,sizeof(zBuf),"%d",(int)iVal);
	SyBlobReset(&pRes->sText);
	SyBlobAppend(&pRes->sText,zBuf,(sxu32)nBuf);
	pRes->iNum = iVal;
	pRes->bOp = 1;
	pRes->bNumTok = 0;
}
static int VmIniValQuoted(VmIniVal *p,SyBlob *pOut);
static int VmIniValRaw(VmIniVal *p,SyBlob *pOut);
static int VmIniPieces(VmIniVal *p,SyBlob *pOut,int cClose,int bConst);
/*
 * php's LABEL_CHAR, the byte set ST_VARNAME reads a name out of. Everything an
 * operator, a bracket or a line end could be is excluded, so `${a b}` is the
 * name "a b" while `${a$b}` never finds a name at all.
 */
static int VmIniVarNameChar(int c)
{
	return c != '=' && c != '\n' && c != '\r' && c != '\t' && c != ';'
		&& c != '&' && c != '|' && c != '^' && c != '$' && c != '~'
		&& c != '(' && c != ')' && c != '{' && c != '}' && c != '!'
		&& c != '"' && c != '[' && c != ']' && c != 0;
}
/*
 * php's cfg_var_ref: `${NAME}` or `${NAME:-fallback}`. The name is trimmed on
 * both sides by the scanner's own rule; the fallback is a var_string_list read
 * in ST_VAR_FALLBACK, where a `\'` and a `;` have no rule at all and end the
 * parse. Answers 0 for the syntax errors php's parser raises.
 */
static int VmIniValDollar(VmIniVal *p,SyBlob *pOut)
{
	const char *z = &p->zCur[2];
	const char *zName = z;
	SyString sName;
	while( z < p->zEnd && VmIniVarNameChar((unsigned char)z[0]) ){
		if( z[0] == ':' && &z[1] < p->zEnd && z[1] == '-' ){
			break;
		}
		z++;
	}
	if( z == zName ){
		/* Nothing ST_VARNAME can read: php names whichever token it found */
		p->zErr = p->zCur = z;
		if( z < p->zEnd && z[0] == '}' ){
			p->zTok = "'}', expecting TC_VARNAME";
		}else if( z < p->zEnd && z[0] == ':' ){
			p->zTok = "TC_FALLBACK, expecting TC_VARNAME";
		}else{
			p->zTok = "end of file, expecting TC_VARNAME";
		}
		return 0;
	}
	if( z - zName == 1 && z < p->zEnd && z[0] == ':' ){
		/* php's ST_VARNAME rule reads ONE name byte and, seeing `:-` right
		 * behind it, jumps to the fallback rule without returning the name:
		 * a one-byte name before `:-` is its "unexpected TC_FALLBACK". */
		p->zErr = p->zCur = z;
		p->zTok = "TC_FALLBACK, expecting TC_VARNAME";
		return 0;
	}
	SyStringInitFromBuf(&sName,zName,(int)(z - zName));
	SyStringFullTrim(&sName);
	if( z < p->zEnd && z[0] == '}' ){
		p->zCur = &z[1];
		VmIniExpandDollarVar(p->pCtx,sName.zString,sName.nByte,pOut,0,0);
		return 1;
	}
	if( z < p->zEnd && z[0] == ':' ){
		SyBlob sFall;
		int rc;
		p->zCur = &z[2];
		SyBlobInit(&sFall,&p->pCtx->pVm->sAllocator);
		rc = VmIniPieces(p,&sFall,'}',1);
		if( rc && (p->zCur >= p->zEnd || p->zCur[0] != '}') ){
			p->zErr = p->zCur;
			p->zTok = "end of file, expecting '}'";
			rc = 0;
		}
		if( !rc ){
			SyBlobRelease(&sFall);
			return 0;
		}
		p->zCur++;
		VmIniExpandDollarVar(p->pCtx,sName.zString,sName.nByte,pOut,
			(const char *)SyBlobData(&sFall),SyBlobLength(&sFall));
		SyBlobRelease(&sFall);
		return 1;
	}
	p->zErr = p->zCur = z;
	p->zTok = "end of file, expecting TC_FALLBACK or '}'";
	return 0;
}
/*
 * One double-quoted piece. php's closing-quote rule is `["]{TABS_AND_SPACES}*`,
 * so the quote eats the blanks BEHIND it as well -- that is why a value that
 * ends `"q"  ` at end of file keeps none of them while an unquoted one keeps
 * all of them.
 */
static int VmIniValQuoted(VmIniVal *p,SyBlob *pOut)
{
	p->zCur++;
	for(;;){
		if( p->zCur >= p->zEnd ){
			p->zErr = p->zCur;
			p->zTok = "end of file, expecting TC_DOLLAR_CURLY or TC_QUOTED_STRING or '\"'";
			return 0;
		}
		if( p->zCur[0] == '"' ){
			p->zCur++;
			break;
		}
		if( p->zCur[0] == '$' && &p->zCur[1] < p->zEnd && p->zCur[1] == '{' ){
			if( !VmIniValDollar(p,pOut) ){
				return 0;
			}
			continue;
		}
		if( p->zCur[0] == '\\' && &p->zCur[1] < p->zEnd ){
			int e = (unsigned char)p->zCur[1];
			/* php collapses exactly three escapes and keeps the rest */
			if( e == '"' || e == '\\' || e == '$' ){
				SyBlobAppend(pOut,&p->zCur[1],sizeof(char));
			}else{
				SyBlobAppend(pOut,p->zCur,2*sizeof(char));
			}
			p->zCur += 2;
			continue;
		}
		SyBlobAppend(pOut,p->zCur,sizeof(char));
		p->zCur++;
	}
	VmIniValBlanks(p);
	return 1;
}
/*
 * One single-quoted piece: SINGLE_QUOTED_CHARS is `[^']`, so nothing inside
 * is interpreted at all.
 */
static int VmIniValRaw(VmIniVal *p,SyBlob *pOut)
{
	const char *zRaw = &p->zCur[1];
	const char *z = zRaw;
	while( z < p->zEnd && z[0] != '\'' ){
		z++;
	}
	if( z >= p->zEnd ){
		p->zErr = p->zCur;
		p->zTok = "end of file";
		return 0;
	}
	SyBlobAppend(pOut,zRaw,(sxu32)(z - zRaw));
	p->zCur = &z[1];
	return 1;
}
/*
 * One element of php's SECTION_VALUE_CHARS / FALLBACK_CHARS run. Both sets are
 * `[^$\n\r;"']` minus the byte that CLOSES the construct, plus a backslash and
 * whatever follows it, plus a LITERAL_DOLLAR -- a `$` that does not open a
 * `${`. All three stand for themselves, which is why `[a\]b]` is the five-byte
 * section name `a\]b` and `[$]` swallows its own `]` and never finds another.
 */
static int VmIniRunElem(const char *z,const char *zEnd,int cClose)
{
	int c = (unsigned char)z[0];
	if( c == '\\' ){
		return &z[1] < zEnd ? 2 : 0;
	}
	if( c == '$' ){
		if( &z[1] >= zEnd || z[1] == '{' ){
			return 0;
		}
		if( z[1] == '\\' && &z[2] < zEnd ){
			return 3;
		}
		return 2;
	}
	if( c == '\n' || c == '\r' || c == ';' || c == '"' || c == '\'' || c == cClose || c == 0 ){
		return 0;
	}
	return 1;
}
/*
 * The text php builds in the three scanner states that share that run shape --
 * ST_SECTION_VALUE, ST_OFFSET and ST_VAR_FALLBACK. They differ in two places
 * only: the byte that ENDS the run (`]` for a section and an offset, `}` for a
 * fallback), and whether a run that is exactly an identifier is looked up as a
 * CONSTANT. php's grammar gives a section `constant_literal`, which keeps the
 * name as written -- `[MYC]` is the section "MYC" even where MYC is defined --
 * and gives the other two `constant_string`, which does not. A single-quoted
 * raw string is a rule of the first two states and of neither the third, so a
 * `'` inside a fallback ends the parse where inside a section it opens a piece.
 *
 * Stops at the first byte no production can take, leaving it for the caller;
 * answers 0 only for a syntax error inside a piece.
 */
static int VmIniPieces(VmIniVal *p,SyBlob *pOut,int cClose,int bConst)
{
	while( p->zCur < p->zEnd ){
		int c = (unsigned char)p->zCur[0];
		int nLen;
		if( c == ' ' || c == '\t' ){
			/* php's opening-quote rule is `{TABS_AND_SPACES}*["]`, and re2c
			 * takes the longest match, so blanks in FRONT of a quote belong to
			 * the quote and are gone. Behind anything else they are the head of
			 * an ordinary run -- and being inside one is what stops the name
			 * that follows them being read as a constant. */
			const char *zSave = p->zCur;
			VmIniValBlanks(p);
			if( p->zCur < p->zEnd && p->zCur[0] == '"' ){
				continue;
			}
			p->zCur = zSave;
		}
		if( c == '$' && &p->zCur[1] < p->zEnd && p->zCur[1] == '{' ){
			if( !VmIniValDollar(p,pOut) ){
				return 0;
			}
			continue;
		}
		if( c == '"' ){
			if( !VmIniValQuoted(p,pOut) ){
				return 0;
			}
			continue;
		}
		if( c == '\'' && cClose == ']' ){
			if( !VmIniValRaw(p,pOut) ){
				return 0;
			}
			continue;
		}
		nLen = VmIniRunElem(p->zCur,p->zEnd,cClose);
		if( nLen < 1 ){
			break;
		}
		{
			const char *zRun = p->zCur;
			sxu32 nRun;
			do {
				p->zCur += nLen;
			}while( p->zCur < p->zEnd
			 && (nLen = VmIniRunElem(p->zCur,p->zEnd,cClose)) > 0 );
			nRun = (sxu32)(p->zCur - zRun);
			if( bConst && VmIniValRunIsName(zRun,nRun) ){
				ph7_value sCons;
				/* php's three case-insensitive constants are not in the
				 * engine's constant table here, and this asks the TABLE:
				 * `true` is the string "1" and `false` and `null` are the
				 * empty one, which as an offset takes an automatic index. The
				 * boolean WORDS that are not constants -- `on`, `yes`, `off`,
				 * `no`, `none` -- stay as they are written. */
				if( nRun == 4 && SyStrnicmp(zRun,"true",4) == 0 ){
					SyBlobAppend(pOut,"1",sizeof(char));
					continue;
				}
				if( (nRun == 5 && SyStrnicmp(zRun,"false",5) == 0)
				 || (nRun == 4 && SyStrnicmp(zRun,"null",4) == 0) ){
					continue;
				}
				PH7_MemObjInit(p->pCtx->pVm,&sCons);
				if( PH7_VmQueryConstant(p->pCtx->pVm,zRun,nRun,&sCons) ){
					int nCons;
					const char *zCons = ph7_value_to_string(&sCons,&nCons);
					SyBlobAppend(pOut,zCons,(sxu32)nCons);
				}else{
					SyBlobAppend(pOut,zRun,nRun);
				}
				PH7_MemObjRelease(&sCons);
			}else{
				SyBlobAppend(pOut,zRun,nRun);
			}
		}
	}
	return 1;
}
/*
 * The key php's ST_OFFSET makes of the bytes between `[` and `]`. Its run set
 * is far wider than a VALUE's -- `=`, `#`, `|`, `(` and a blank are all
 * ordinary bytes here, which is why `a[1|2]` is the three-byte key "1|2" and
 * never the bitwise expression a value of the same text would be. The blanks in
 * FRONT of the offset are already gone -- they belong to the scanner's own
 * `{LABEL}"["{TABS_AND_SPACES}*` rule -- and the ones behind it are not, so
 * `a[ 4 ]` is the key "4 " and never the int 4.
 */
static void VmIniOffsetText(ph7_context *pCtx,const char *z,const char *zEnd,SyBlob *pOut)
{
	VmIniVal sVal;
	SyZero(&sVal,sizeof(sVal));
	sVal.pCtx = pCtx;
	sVal.zCur = z;
	sVal.zEnd = zEnd;
	VmIniPieces(&sVal,pOut,']',1);
}
/*
 * php's var_string_list: one or more adjacent pieces, concatenated. Returns 0
 * when there is no piece here at all, or when a piece is a boolean word (a
 * whole-value token that can never join a list).
 */
static int VmIniValList(VmIniVal *p,VmIniRes *pRes)
{
	int bAny = 0;
	while( p->zCur < p->zEnd ){
		int c = (unsigned char)p->zCur[0];
		int nLen;
		if( c == ' ' || c == '\t' ){
			const char *zBlank = p->zCur;
			VmIniValBlanks(p);
			/* php's opening-quote rule eats the blanks in front of it, so
			 * `x "y"` is "xy" and not "x y" */
			if( p->zCur < p->zEnd && p->zCur[0] == '"' ){
				continue;
			}
			SyBlobAppend(&pRes->sText,zBlank,(sxu32)(p->zCur - zBlank));
			bAny = 1;
			continue;
		}
		if( c == '"' ){
			if( !VmIniValQuoted(p,&pRes->sText) ){
				return 0;
			}
			bAny = 1;
			continue;
		}
		if( c == '\'' ){
			if( !VmIniValRaw(p,&pRes->sText) ){
				return 0;
			}
			bAny = 1;
			continue;
		}
		if( c == '$' && &p->zCur[1] < p->zEnd && p->zCur[1] == '{' ){
			if( !VmIniValDollar(p,&pRes->sText) ){
				return 0;
			}
			bAny = 1;
			continue;
		}
		if( c == '$' && &p->zCur[1] >= p->zEnd ){
			/* A `$` with nothing behind it is the one byte php's scanner
			 * stops on without complaining: the value ends there, empty. */
			p->zCur++;
			bAny = 1;
			continue;
		}
		if( VmIniValRunChar(p->zCur,p->zEnd,&nLen) ){
			const char *zRun = p->zCur;
			sxu32 nRun;
			int iBool;
			do {
				p->zCur += nLen;
			}while( p->zCur < p->zEnd && VmIniValRunChar(p->zCur,p->zEnd,&nLen) );
			nRun = (sxu32)(p->zCur - zRun);
			iBool = VmIniValBoolWord(zRun,nRun);
			if( iBool >= 0 ){
				p->zCur = zRun;
				p->zErr = zRun;
				p->zTok = aIniBool[iBool].zTok;
				return 0;
			}
			if( VmIniValRunIsNumber(zRun,nRun) ){
				if( !bAny ){
					pRes->bNumTok = 1;
				}
				SyBlobAppend(&pRes->sText,zRun,nRun);
			}else if( VmIniValRunIsName(zRun,nRun) ){
				ph7_value sCons;
				PH7_MemObjInit(p->pCtx->pVm,&sCons);
				if( PH7_VmQueryConstant(p->pCtx->pVm,zRun,nRun,&sCons) ){
					int nCons;
					const char *zCons = ph7_value_to_string(&sCons,&nCons);
					SyBlobAppend(&pRes->sText,zCons,(sxu32)nCons);
				}else{
					SyBlobAppend(&pRes->sText,zRun,nRun);
				}
				PH7_MemObjRelease(&sCons);
			}else{
				SyBlobAppend(&pRes->sText,zRun,nRun);
			}
			bAny = 1;
			continue;
		}
		break;
	}
	return bAny;
}
static int VmIniValExpr(VmIniVal *p,VmIniRes *pRes,int nDepth);
static int VmIniValUnary(VmIniVal *p,VmIniRes *pRes,int nDepth)
{
	int c;
	if( nDepth > VM_INI_VAL_MAX_DEPTH ){
		p->zErr = p->zCur;
		p->zTok = "'('";
		return 0;
	}
	if( p->zCur >= p->zEnd ){
		p->zErr = p->zCur;
		p->zTok = "END_OF_LINE";
		return 0;
	}
	c = (unsigned char)p->zCur[0];
	if( c == '~' || c == '!' ){
		p->zCur++;
		VmIniValBlanks(p);   /* php's operator rule eats its own trailing blanks */
		if( !VmIniValUnary(p,pRes,nDepth+1) ){
			return 0;
		}
		VmIniResSetInt(pRes,c == '~' ? ~VmIniResInt(pRes) : (sxi32)(VmIniResInt(pRes) == 0));
		return 1;
	}
	if( c == '(' ){
		p->zCur++;
		VmIniValBlanks(p);
		if( !VmIniValExpr(p,pRes,nDepth+1) ){
			return 0;
		}
		if( p->zCur >= p->zEnd || p->zCur[0] == '=' ){
			/* (an `=` ends the value: php's END_OF_LINE) */
			p->zErr = p->zCur;
			p->zTok = "END_OF_LINE, expecting '^' or '|' or '&' or ')'";
			return 0;
		}
		if( p->zCur[0] != ')' ){
			p->zErr = p->zCur;
			p->zTok = VmIniValTokName(p);
			return 0;
		}
		p->zCur++;
		VmIniValBlanks(p);
		return 1;
	}
	if( !VmIniValList(p,pRes) ){
		if( p->zTok == 0 ){
			p->zErr = p->zCur;
			p->zTok = VmIniValTokName(p);
		}
		return 0;
	}
	return 1;
}
/* php gives `|`, `&` and `^` one precedence level and makes them left
 * associative, so `1&2^3|4` is `((1&2)^3)|4`. */
static int VmIniValExpr(VmIniVal *p,VmIniRes *pRes,int nDepth)
{
	if( nDepth > VM_INI_VAL_MAX_DEPTH ){
		p->zErr = p->zCur;
		p->zTok = "'('";
		return 0;
	}
	if( !VmIniValUnary(p,pRes,nDepth) ){
		return 0;
	}
	for(;;){
		VmIniRes sRhs;
		sxi32 iLhs,iRhs,iRes;
		int c,rc;
		if( p->zCur >= p->zEnd || !VmIniValIsBinOp(p->zCur[0]) ){
			break;
		}
		c = (unsigned char)p->zCur[0];
		p->zCur++;
		VmIniValBlanks(p);
		iLhs = VmIniResInt(pRes);
		VmIniResInit(&sRhs,p->pCtx);
		rc = VmIniValUnary(p,&sRhs,nDepth+1);
		iRhs = rc ? VmIniResInt(&sRhs) : 0;
		VmIniResRelease(&sRhs);
		if( !rc ){
			return 0;
		}
		iRes = c == '|' ? (iLhs | iRhs) : (c == '&' ? (iLhs & iRhs) : (iLhs ^ iRhs));
		VmIniResSetInt(pRes,iRes);
	}
	return 1;
}
/*
 * INI_SCANNER_TYPED's number: php re-reads the text of a NUMBER token and
 * keeps it a string when it does not fit. `-?[0-9]+` is an int, a decimal is
 * a float, and an int too wide for one stays the source text.
 */
static int VmIniValNormalize(SyBlob *pText,ph7_value *pValue)
{
	const char *z = (const char *)SyBlobData(pText);
	sxu32 n = SyBlobLength(pText);
	sxu32 i;
	int bDot = 0;
	while( n > 0 && (z[n-1] == ' ' || z[n-1] == '\t') ){
		n--;
	}
	if( n < 1 || !VmIniValRunIsNumber(z,n) ){
		/* the concatenation grew past the number token: `1 2` is a string */
		return 0;
	}
	for( i = (z[0] == '-') ? 1 : 0 ; i < n ; i++ ){
		if( z[i] == '.' ){
			bDot = 1;
		}
	}
	if( bDot ){
		double rVal = 0;
		SyStrToReal(z,n,(void *)&rVal,0);
		ph7_value_double(pValue,rVal);
		return 1;
	}else{
		sxi64 iVal = 0;
		int iOverflow = 0;
		SyStrToInt64Ex(z,n,(void *)&iVal,0,&iOverflow);
		if( iOverflow ){
			return 0;
		}
		ph7_value_int64(pValue,iVal);
		return 1;
	}
}
/*
 * Interpret one ini value the way php's INI_SCANNER_NORMAL and
 * INI_SCANNER_TYPED do (RAW never reaches here). Answers 0 for the syntax
 * errors php's own parser raises, leaving the offending token in *p.
 *
 * pValue arrives as an empty string.
 */
static int VmIniInterpretValue(ph7_context *pCtx,const SyString *pRaw,int iMode,
	ph7_value *pValue,VmIniVal *p)
{
	VmIniRes sRes;
	int nLen;
	p->pCtx = pCtx;
	p->zCur = pRaw->zString;
	p->zEnd = &pRaw->zString[pRaw->nByte];
	p->zErr = 0;
	p->zTok = 0;
	if( pRaw->nByte == 0 ){
		return 1;   /* the empty string, both modes */
	}
	/* A boolean word is a token of its own: it stands as the whole value and
	 * is a syntax error anywhere else. */
	if( VmIniValRunChar(p->zCur,p->zEnd,&nLen) ){
		const char *z = p->zCur;
		int iBool;
		do {
			z += nLen;
		}while( z < p->zEnd && VmIniValRunChar(z,p->zEnd,&nLen) );
		iBool = VmIniValBoolWord(p->zCur,(sxu32)(z - p->zCur));
		if( iBool >= 0 ){
			while( z < p->zEnd && (z[0] == ' ' || z[0] == '\t') ){
				z++;
			}
			if( z < p->zEnd ){
				p->zCur = z;
				p->zErr = z;
				p->zTok = z[0] == '=' ? "'='" : VmIniValTokName(p);
				return 0;
			}
			if( iMode == PH7_INI_SCANNER_TYPED ){
				if( aIniBool[iBool].iKind == 2 ){
					ph7_value_null(pValue);
				}else{
					ph7_value_bool(pValue,aIniBool[iBool].iKind);
				}
			}else if( aIniBool[iBool].iKind == 1 ){
				ph7_value_string(pValue,"1",1);
			}
			/* NORMAL false/null: the empty string pValue already holds */
			return 1;
		}
	}
	VmIniResInit(&sRes,pCtx);
	if( !VmIniValExpr(p,&sRes,0) ){
		/* An `=` in a value is php's END_OF_LINE (its scanner ends the value
		 * there and rescans the `=` as a statement token). A value that is
		 * EMPTY up to it is complete, so the parser trips on that `=` next. */
		const char *z = pRaw->zString;
		while( z < p->zErr && (z[0] == ' ' || z[0] == '\t') ){
			z++;
		}
		if( p->zErr == z && p->zErr < p->zEnd && p->zErr[0] == '=' ){
			p->zTok = "'='";
		}
		VmIniResRelease(&sRes);
		return 0;
	}
	if( p->zCur < p->zEnd ){
		/* A byte no production can take: `2)`, `hello!`, `something (note)`.
		 * An `=` after a complete value ends it, and is then the statement
		 * token php's parser did not expect. */
		p->zErr = p->zCur;
		p->zTok = p->zCur[0] == '=' ? "'='" : VmIniValTokName(p);
		VmIniResRelease(&sRes);
		return 0;
	}
	if( iMode == PH7_INI_SCANNER_TYPED && sRes.bOp ){
		ph7_value_int64(pValue,(sxi64)sRes.iNum);
	}else if( iMode == PH7_INI_SCANNER_TYPED && sRes.bNumTok
	 && VmIniValNormalize(&sRes.sText,pValue) ){
		/* the int or the float php's normalize_value() makes of it */
	}else if( SyBlobLength(&sRes.sText) > 0 ){
		ph7_value_string(pValue,(const char *)SyBlobData(&sRes.sText),(int)SyBlobLength(&sRes.sText));
	}
	VmIniResRelease(&sRes);
	return 1;
}
/*
 * php's `syntax error, unexpected <token> in <file> on line <n>` warning, and
 * FALSE for the whole call: one bad value discards every entry parsed so far.
 * parse_ini_string() has no file to name and says `Unknown`.
 */
static void VmIniSyntaxError(ph7_context *pCtx,const char *zStart,const char *zFile,VmIniVal *p,
	int nLineBias)
{
	const char *z;
	SyBlob sMsg;
	int nLine = 1 + nLineBias;
	for( z = zStart ; z < p->zErr ; z++ ){
		if( z[0] == '\n' ){
			nLine++;
		}
	}
	SyBlobInit(&sMsg,&pCtx->pVm->sAllocator);
	SyBlobFormat(&sMsg,"syntax error, unexpected %s in %s on line %d\n",
		p->zTok,zFile ? zFile : "Unknown",nLine);
	if( pCtx->pVm->pIniLenient ){
		/* a lenient parse hands its (first) error back instead of raising it */
		if( SyBlobLength(pCtx->pVm->pIniLenient) == 0 ){
			SyBlobAppend(pCtx->pVm->pIniLenient,SyBlobData(&sMsg),SyBlobLength(&sMsg));
		}
	}else if( SyBlobNullAppend(&sMsg) == SXRET_OK ){
		PH7_VmThrowError(pCtx->pVm,0,PH7_CTX_WARNING,(const char *)SyBlobData(&sMsg));
	}
	SyBlobRelease(&sMsg);
}
PH7_PRIVATE sxi32 PH7_ParseIniString(ph7_context *pCtx,const char *zIn,sxu32 nByte,int bProcessSection,int iScannerMode,const char *zFile)
{
	ph7_value *pCur,*pArray,*pSection,*pWorker,*pValue;
	ph7_value *pEmptyArr = 0;   /* the array of the "" option name, which SyHash cannot key */
	const char *zStart = zIn;
	const char *zCur,*zEnd = &zIn[nByte];
	SyHashEntry *pEntry;
	SyString sEntry;
	SyHash sHash;
	VmIniVal sVal;
	int nLineBias = 0;
	int c;
	/* Create an empty array and worker variables */
	pArray = ph7_context_new_array(pCtx);
	pWorker = ph7_context_new_scalar(pCtx);
	pValue = ph7_context_new_scalar(pCtx);
	if( pArray == 0 || pWorker == 0 || pValue == 0){
		/* Out of memory: surface a fatal instead of returning FALSE */
		return PH7_ContextMemoryError(pCtx);
	}
	SyHashInit(&sHash,&pCtx->pVm->sAllocator,0,0);
	SyZero(&sVal,sizeof(sVal));
	sVal.pCtx = pCtx;
	pCur = pArray;
	/* Start the parse process */
	for(;;){
		/* Ignore leading white spaces -- all but the ones a LABEL claims */
		for(;;){
			zIn = VmIniStmtStart(zIn,zEnd);
			if( zIn < zEnd && (zIn[0] == '\n' || zIn[0] == '\r') ){
				zIn++;   /* END_OF_LINE, the one rule that eats a byte by itself */
				continue;
			}
			break;
		}
		if( zIn >= zEnd ){
			/* No more input to process */
			break;
		}
		if( zIn[0] == ';' ){
			/* Comment til the end of line. `#` is NOT one: php's scanner has
			 * named `;` alone since the hash form was dropped, so `# a = 1`
			 * is the entry "# a" and `a = 1 # tail` keeps its tail. */
			zIn++;
			while(zIn < zEnd && zIn[0] != '\n' ){
				zIn++;
			}
			continue;
		}
		/* Reset the string cursor of the working variable */
		ph7_value_reset_string_cursor(pWorker);
		if( zIn[0] == '[' ){
			/* Section. php reads the name with the same grammar an option
			 * VALUE gets -- `${...}` expansions, double-quoted pieces and
			 * single-quoted raw ones -- and with one difference: a bare
			 * identifier is NOT looked up as a constant. Nothing is trimmed
			 * either, so `[ a ]` is the section " a ". INI_SCANNER_RAW reads
			 * `[^\]\n\r]` instead and interprets none of it. */
			SyBlob sSec;
			int rc;
			zIn++;
			SyBlobInit(&sSec,&pCtx->pVm->sAllocator);
			sVal.zCur = zIn;
			sVal.zEnd = zEnd;
			if( iScannerMode == PH7_INI_SCANNER_RAW ){
				zCur = zIn;
				while( sVal.zCur < zEnd && sVal.zCur[0] != ']'
				 && sVal.zCur[0] != '\n' && sVal.zCur[0] != '\r' ){
					sVal.zCur++;
				}
				SyBlobAppend(&sSec,zCur,(sxu32)(sVal.zCur - zCur));
				rc = 1;
			}else{
				rc = VmIniPieces(&sVal,&sSec,']',0);
			}
			if( rc && (sVal.zCur >= zEnd || sVal.zCur[0] != ']') ){
				/* Nothing in either section state matches a newline, a `;` or
				 * the end of input, so the scanner falls off the end and php
				 * names the failure the same way every time. */
				sVal.zErr = sVal.zCur;
				sVal.zTok = "end of file, expecting ']'";
				rc = 0;
			}
			if( !rc ){
				SyBlobRelease(&sSec);
				goto ini_syntax_error;
			}
			zIn = &sVal.zCur[1]; /* Trailing square bracket ']' */
			if( bProcessSection ){
				/* An EMPTY name is a section like any other: php stores it
				 * under "" and every option behind it lands there. */
				ph7_value_string(pWorker,(const char *)SyBlobData(&sSec),(int)SyBlobLength(&sSec));
				pSection = ph7_context_new_array(pCtx);
				if( pSection ){
					ph7_array_add_elem(pArray,pWorker/*Section name*/,pSection);
					pCur = pSection;
					/* A section is a new option namespace, so the memo of the
					 * arrays an offset has already opened cannot outlive it:
					 * `a[x]` under [s] and `a[x]` under [t] are two entries.
					 * Where the sections are NOT kept every option shares the
					 * one array, and so does the memo -- `a[x]`, a section,
					 * then `a[y]` is one `a` holding both. */
					SyHashRelease(&sHash);
					SyHashInit(&sHash,&pCtx->pVm->sAllocator,0,0);
					pEmptyArr = 0;
				}
			}
			SyBlobRelease(&sSec);
			/* php's `"]"{TABS_AND_SPACES}*{NEWLINE}?` rule counts a line
			 * whether or not it ate a newline, so a statement AFTER the
			 * bracket on the same line is reported one line further down
			 * than it is written: `[] = 1` is an error "on line 2". */
			while( zIn < zEnd && (zIn[0] == ' ' || zIn[0] == '\t') ){
				zIn++;
			}
			if( zIn < zEnd && (zIn[0] == '\n' || zIn[0] == '\r') ){
				if( zIn[0] == '\r' && &zIn[1] < zEnd && zIn[1] == '\n' ){
					zIn++;
				}
				zIn++;
			}else{
				nLineBias++;
			}
		}else{
			ph7_value *pOldCur;
			ph7_value *pOffset;
			const char *zOff,*zOffEnd,*zEq;
			int is_array;
			int iLen;
			/* Properties */
			is_array = 0;
			zCur = zIn;
			iLen = 0; /* cc warning */
			zOff = zOffEnd = 0;
			pOffset = 0;
			pOldCur = pCur;
			/* Scan the option name, and the offset when one is bracketed onto
			 * it. Nothing is created yet: php's grammar has no statement for a
			 * label with no `=`, so the line may still turn out to be dropped
			 * whole -- and a stray `a[x]` must not leave an empty `a` behind. */
			while( zIn < zEnd && VmIniVarNameChar((unsigned char)zIn[0]) ){
				zIn++;
			}
			iLen = (int)(zIn-zCur);
			if( !(zIn < zEnd && zIn[0] == '[') ){
				/* php reads a bool word here as the VALUE token it is, and no
				 * statement of its grammar starts with one -- but `{LABEL}"["`
				 * outruns the word, so an offset is still an offset. */
				const char *zBool = VmIniStmtBoolTok(zCur,zEnd,iLen);
				if( zBool ){
					sVal.zErr = sVal.zCur = zCur;
					sVal.zTok = zBool;
					goto ini_syntax_error;
				}
			}
			if( zIn < zEnd && zIn[0] == '[' ){
				{
					/* Array */
					is_array = 1;
					zIn++;
					/* The scanner's own rule eats the blanks in front of the
					 * offset; the ones behind it are the offset's own */
					while( zIn < zEnd && (zIn[0] == ' ' || zIn[0] == '\t') ){
						zIn++;
					}
					zOff = zIn;
					/* A quote inside the offset pauses the `]` that ends it,
					 * exactly as the pushed ST_DOUBLE_QUOTES state does */
					while( zIn < zEnd && zIn[0] != ']' && zIn[0] != '\n'
					 && zIn[0] != '\r' && zIn[0] != ';' ){
						if( zIn[0] == '\\' && &zIn[1] < zEnd ){
							/* SECTION_VALUE_CHARS takes a backslash and
							 * whatever follows it as one piece, so `\]` is two
							 * ordinary bytes and never the end of the offset */
							zIn += 2;
							continue;
						}
						if( zIn[0] == '"' || zIn[0] == '\'' ){
							int q = zIn[0];
							zIn++;
							while( zIn < zEnd && zIn[0] != q && zIn[0] != '\n' ){
								if( q == '"' && zIn[0] == '\\' && &zIn[1] < zEnd ){
									zIn++;
								}
								zIn++;
							}
							if( zIn >= zEnd || zIn[0] == '\n' ){
								break;
							}
						}
						zIn++;
					}
					zOffEnd = zIn;
					if( zIn >= zEnd || zIn[0] != ']' ){
						/* Nothing in ST_OFFSET matches a newline, a `;` or the
						 * end of input, so the scanner falls off the end and
						 * php names the failure the same way every time --
						 * whatever input is left behind the broken line. */
						sVal.zErr = sVal.zCur = zOff;
						sVal.zTok = "end of file, expecting ']'";
						goto ini_syntax_error;
					}
					zIn++;   /* ']' */
				}
				/* Only `{TABS_AND_SPACES}*[=]` may stand behind the bracket,
				 * and that rule outruns every other reading of the blanks it
				 * eats, mixed TABS and SPACES alike. */
				zEq = zIn;
				while( zEq < zEnd && (zEq[0] == ' ' || zEq[0] == '\t') ){
					zEq++;
				}
				if( zEq < zEnd && zEq[0] == '=' ){
					zIn = zEq;
				}else{
					/* `TC_OFFSET option_offset ']' '='` is the only statement
					 * an offset has -- there is no bare `a[x]` the way there
					 * is a bare `a` -- so whatever stands where the `=` was
					 * due is named and the whole parse is discarded. */
					zIn = VmIniStmtStart(zIn,zEnd);
					sVal.zErr = sVal.zCur = zIn;
					sVal.zTok = VmIniLabelStopTok(&sVal,zIn,zEnd,1);
					if( zIn < zEnd && (zIn[0] == '\n' || zIn[0] == '\r'
					 || (zIn[0] == ';' && VmIniCommentEndsLine(zIn,zEnd))) ){
						/* php's END_OF_LINE rule counts the line it just ate
						 * before its parser refuses the token, so the report
						 * lands one line below the offset that caused it. */
						nLineBias++;
					}
					goto ini_syntax_error;
				}
			}else if( zIn >= zEnd || zIn[0] != '=' ){
				zEq = zIn;
				while( zEq < zEnd && (zEq[0] == ' ' || zEq[0] == '\t') ){
					zEq++;
				}
				if( zEq < zEnd && zEq[0] == '=' ){
					/* php's `{TABS_AND_SPACES}*[=]{TABS_AND_SPACES}*` outruns
					 * the rule that merely eats the blanks, so the TAB that
					 * ended the label does not end the statement with it:
					 * `b<TAB>= 1` is still the entry "b". */
					zIn = zEq;
				}else if( zIn < zEnd && VmIniLabelStopIsToken((unsigned char)zIn[0]) ){
					/* A byte no statement can start with. php's LABEL run
					 * stops dead at it and INITIAL hands it to the parser as
					 * itself, so `a&b = 1` is the bare label `a` and then an
					 * unexpected `&` -- never the three-byte key "a&b". */
					sVal.zErr = sVal.zCur = zIn;
					sVal.zTok = VmIniLabelStopTok(&sVal,zIn,zEnd,0);
					goto ini_syntax_error;
				}else{
					/* No `=`: php's grammar has a statement that is a bare
					 * TC_LABEL and does nothing, so `justaword` alone is
					 * neither an entry nor an error, and never eats the line
					 * behind it. The scan resumes at the byte that ended the
					 * run, which is why `a<TAB>b = 1` is the entry "b" and
					 * not "a<TAB>b". */
					pCur = pOldCur;
					if( zIn < zEnd && zIn[0] == 0 ){
						/* php's scanner reads a NUL-terminated buffer and
						 * never sees the byte behind one */
						break;
					}
					continue;
				}
			}
			/* Trim the key. php's EAT_LEADING_WHITESPACE eats a SPACE and a
			 * TAB and nothing else, and its LABEL_CHAR set holds every other
			 * blank there is, so `\v` and `\f` stay part of the name: `\va = 1`
			 * is the entry "\va" and `\v = 1` the entry "\v". */
			SyStringInitFromBuf(&sEntry,zCur,iLen);
			while( sEntry.nByte > 0
			 && (sEntry.zString[0] == ' ' || sEntry.zString[0] == '\t') ){
				sEntry.zString++;
				sEntry.nByte--;
			}
			while( sEntry.nByte > 0
			 && (sEntry.zString[sEntry.nByte-1] == ' '
			  || sEntry.zString[sEntry.nByte-1] == '\t') ){
				sEntry.nByte--;
			}
			if( sEntry.nByte < 1 && !is_array ){
				/* php's grammar has no statement that starts with `=`, and
				 * INITIAL hands the byte straight to the parser: a line whose
				 * label is empty is a syntax error and not an empty key. */
				sVal.zErr = sVal.zCur = zIn;
				sVal.zTok = "'='";
				goto ini_syntax_error;
			}
			if( sEntry.nByte > 0 || is_array ){
				if( is_array ){
					ph7_value *pvArr = 0; /* cc warning */
					/* Query the hashtable. An option name that came out EMPTY
					 * -- ` [x] = 1`, where the leading SPACES were the whole
					 * label -- is an entry under "" like any other and reuses
					 * its array across lines, but SyHashGet answers no
					 * zero-length key, so that one array is memoed apart. */
					if( sEntry.nByte < 1 ){
						pvArr = pEmptyArr;
					}else{
						pEntry = SyHashGet(&sHash,(const void *)sEntry.zString,sEntry.nByte);
						if( pEntry ){
							pvArr = (ph7_value *)SyHashEntryGetUserData(pEntry);
						}
					}
					if( pvArr == 0 ){
						/* Create an empty array */
						pvArr = ph7_context_new_array(pCtx);
						if( pvArr ){
							/* Save the entry */
							if( sEntry.nByte > 0 ){
								SyHashInsert(&sHash,(const void *)sEntry.zString,sEntry.nByte,pvArr);
							}else{
								pEmptyArr = pvArr;
							}
							/* Insert the entry */
							ph7_value_reset_string_cursor(pWorker);
							ph7_value_string(pWorker,sEntry.zString,(int)sEntry.nByte);
							ph7_array_add_elem(pCur,pWorker,pvArr);
							ph7_value_reset_string_cursor(pWorker);
						}
					}
					if( pvArr ){
						pCur = pvArr;
					}
					/* The offset names the entry to write. An EMPTY one -- the
					 * `a[]` form -- is the only one that takes the next
					 * automatic index. */
					if( zOffEnd > zOff ){
						SyBlob sOff;
						SyBlobInit(&sOff,&pCtx->pVm->sAllocator);
						VmIniOffsetText(pCtx,zOff,zOffEnd,&sOff);
						/* An offset whose TEXT came out empty is the automatic
						 * index too: `a[false]` and `a[]` are the same entry */
						if( SyBlobLength(&sOff) > 0 ){
							pOffset = ph7_context_new_scalar(pCtx);
							if( pOffset ){
								ph7_value_string(pOffset,(const char *)SyBlobData(&sOff),
									(int)SyBlobLength(&sOff));
							}
						}
						SyBlobRelease(&sOff);
					}
				}else{
					/* Save the key name */
					ph7_value_string(pWorker,sEntry.zString,(int)sEntry.nByte);
				}
				/* extract key value. pValue must come back to an EMPTY STRING
				 * whatever the last entry typed it as (INI_SCANNER_TYPED sets
				 * bool/int/float/null): ph7_value_string() re-types it, the
				 * cursor reset then empties it. */
				ph7_value_string(pValue,"",0);
				ph7_value_reset_string_cursor(pValue);
				zIn++; /* '=' */
				/* Skip the spaces BEFORE the value but never the newline that
				 * ENDS it: `key =` at end of line is php's empty-string entry,
				 * and the old skip ran onto the next line and swallowed it
				 * whole — `e1 =` followed by `c1 = 10K` answered
				 * ["e1" => "c1 = 10K"] with c1 GONE. */
				while( zIn < zEnd && (unsigned char)zIn[0] < 0xc0 && zIn[0] != '\n' && SyisSpace(zIn[0]) ){
					zIn++;
				}
				if( zIn < zEnd && zIn[0] != '\n' && iScannerMode == PH7_INI_SCANNER_RAW ){
					/* php's ST_RAW value: one walk to the end of the line. The first `;`
					 * marks where the value would end; a `"` clears that mark, but only
					 * for a value that STARTS with one (a single quote is no quote
					 * here). Trailing blanks go, and a value both opened and closed by
					 * `"` loses the pair. */
					const char *zSemi = 0;
					const char *zV;
					zCur = zIn;
					while( zIn < zEnd && zIn[0] != '\n' && zIn[0] != '\r' ){
						if( zIn[0] == ';' ){
							if( zSemi == 0 ){
								zSemi = zIn;
							}
						}else if( zIn[0] == '"' && zCur[0] == '"' ){
							zSemi = 0;
						}
						zIn++;
					}
					zV = zSemi ? zSemi : zIn;
					while( zV > zCur && (zV[-1] == ' ' || zV[-1] == '\t') ){
						zV--;
					}
					if( zV - zCur > 1 && zCur[0] == '"' && zV[-1] == '"' ){
						zCur++;
						zV--;
					}
					if( zV > zCur ){
						ph7_value_string(pValue,zCur,(int)(zV - zCur));
					}
				}else if( zIn < zEnd && zIn[0] != '\n' ){
					int bQuoted;
					zCur = zIn;
					c = zIn[0];
					bQuoted = (c == '"' || c == '\'');
					{
						/* A quote pauses the `;` comment and the end of the
						 * value, exactly as php's pushed ST_DOUBLE_QUOTES
						 * state does: `a = "x" & "y"` is ONE value and not the
						 * three bytes in front of its second quote. */
						bQuoted = 0;
						while( zIn < zEnd ){
							if( zIn[0] == '"' || zIn[0] == '\'' ){
								int q = zIn[0];
								zIn++;
								while( zIn < zEnd && zIn[0] != q ){
									if( q == '"' && zIn[0] == '\\' && &zIn[1] < zEnd ){
										zIn++;
									}
									zIn++;
								}
								if( zIn < zEnd ){
									zIn++;
								}
								continue;
							}
							if( zIn[0] == '\n' || zIn[0] == '\r' ){
								/* php's NEWLINE is ("\r"|"\n"|"\r\n") */
								if( zIn[0] == '\r' || zIn[-1] != '\\' ){
									break;
								}
							}else if( zIn[0] == ';' ){
								/* Inline comments -- `;` only */
								break;
							}
							zIn++;
						}
					}
					/* Trim the value. The blanks BEHIND it belong to the rule
					 * that ends it (`{TABS_AND_SPACES}*{NEWLINE}`, and the
					 * comment rule likewise), so they are the newline's and
					 * not the value's -- but a value that runs out at end of
					 * file ends on a rule with no such run, and keeps them:
					 * `b = ends   ` unterminated is the eight-byte "ends   ". */
					SyStringInitFromBuf(&sEntry,zCur,(int)(zIn-zCur));
					SyStringLeftTrim(&sEntry);
					if( zIn < zEnd ){
						SyStringRightTrim(&sEntry);
					}
					if( bQuoted ){
						SyStringTrimLeadingChar(&sEntry,c);
						SyStringTrimTrailingChar(&sEntry,c);
					}
					{
						VmIniVal sErr;
						if( !VmIniInterpretValue(pCtx,&sEntry,iScannerMode,pValue,&sErr) ){
							/* php discards the whole parse over one bad value */
							VmIniSyntaxError(pCtx,zStart,zFile,&sErr,nLineBias);
							goto ini_syntax_done;
						}
					}
				}
				/* Insert the key and it's value (an empty value included) */
				ph7_array_add_elem(pCur,is_array ? pOffset /*0: automatic index*/ : pWorker,pValue);
			}else{
				while( zIn < zEnd && (unsigned char)zIn[0] < 0xc0 && ( SyisSpace(zIn[0]) || zIn[0] == '=' ) ){
					zIn++;
				}
			}
			pCur = pOldCur;
		}
	}
	SyHashRelease(&sHash);
	/* Return the parse of the INI string */
	ph7_result_value(pCtx,pArray);
	return SXRET_OK;
ini_syntax_error:
	/* php discards the whole parse over one bad line */
	VmIniSyntaxError(pCtx,zStart,zFile,&sVal,nLineBias);
ini_syntax_done:
	SyHashRelease(&sHash);
	if( pCtx->pVm->pIniLenient ){
		/* ...unless the caller keeps what came before it (pIniLenient) */
		ph7_result_value(pCtx,pArray);
	}else{
		ph7_result_bool(pCtx,0);
	}
	return SXRET_OK;
}
/*
 * array parse_ini_string(string $ini[,bool $process_sections = false[,int $scanner_mode = INI_SCANNER_NORMAL ]])
 *  Parse a configuration string.
 * Parameters
 *  $ini
 *   The contents of the ini file being parsed.
 *  $process_sections
 *   By setting the process_sections parameter to TRUE, you get a multidimensional array, with the section names
 *   and settings included. The default for process_sections is FALSE.
 *  $scanner_mode
 *   INI_SCANNER_NORMAL (default: values interpreted — booleans, constants,
 *   ${var}), INI_SCANNER_RAW (values kept verbatim) or INI_SCANNER_TYPED
 *   (booleans, null and numbers come back as their own types). Any other
 *   value is php's "Invalid scanner mode" warning and FALSE.
 * Return
 *  The settings are returned as an associative array on success, and FALSE on failure.
 */
PH7_PRIVATE int PH7_builtin_parse_ini_string(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zIni;
	int nByte;
	int iMode = PH7_INI_SCANNER_NORMAL;
	if( nArg < 1 || !ph7_value_is_string(apArg[0]) ){
		/* Missing/Invalid arguments,return FALSE*/
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nArg > 2 && ph7_value_is_int(apArg[2]) ){
		iMode = ph7_value_to_int(apArg[2]);
		if( iMode != PH7_INI_SCANNER_NORMAL && iMode != PH7_INI_SCANNER_RAW
		 && iMode != PH7_INI_SCANNER_TYPED ){
			/* php's bare message: no `func(): ` qualifier on this one */
			PH7_VmThrowError(pCtx->pVm,0,PH7_CTX_WARNING,"Invalid scanner mode");
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
	}
	/* Extract the raw INI buffer */
	zIni = ph7_value_to_string(apArg[0],&nByte);
	/* Process the INI buffer; propagate an OOM abort so the fatal actually halts */
	return PH7_ParseIniString(pCtx,zIni,(sxu32)nByte,(nArg > 1) ? ph7_value_to_bool(apArg[1]) : 0,iMode,0);
}
#endif /* PH7_NEED_FMT_AND_INI */
#ifdef PH7_NEED_BUILTIN_REG

/*
 * Ctype Functions.
 * Status:
 *    Stable.
 */
/*
 * bool ctype_alnum(string $text)
 *  Checks if all of the characters in the provided string, text, are alphanumeric.
 * Parameters
 *  $text
 *   The tested string.
 * Return
 *   TRUE if every character in text is either a letter or a digit, FALSE otherwise.
 */
PH7_PRIVATE int PH7_builtin_ctype_alnum(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const unsigned char *zIn,*zEnd;
	int nLen;
	if( nArg < 1 ){
		/* Missing arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the target string */
	zIn  = (const unsigned char *)ph7_value_to_string(apArg[0],&nLen);
	zEnd = &zIn[nLen];
	if( nLen < 1 ){
		/* Empty string,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	for(;;){
		if( zIn >= zEnd ){
			/* If we reach the end of the string,then the test succeeded. */
			ph7_result_bool(pCtx,1);
			return PH7_OK;
		}
		if( !SyisAlphaNum(zIn[0]) ){
			break;
		}
		/* Point to the next character */
		zIn++;
	}
	/* The test failed,return FALSE */
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}
/*
 * bool ctype_alpha(string $text)
 *  Checks if all of the characters in the provided string, text, are alphabetic.
 * Parameters
 *  $text
 *   The tested string.
 * Return
 *  TRUE if every character in text is a letter from the current locale, FALSE otherwise.
 */
PH7_PRIVATE int PH7_builtin_ctype_alpha(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const unsigned char *zIn,*zEnd;
	int nLen;
	if( nArg < 1 ){
		/* Missing arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the target string */
	zIn  = (const unsigned char *)ph7_value_to_string(apArg[0],&nLen);
	zEnd = &zIn[nLen];
	if( nLen < 1 ){
		/* Empty string,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	for(;;){
		if( zIn >= zEnd ){
			/* If we reach the end of the string,then the test succeeded. */
			ph7_result_bool(pCtx,1);
			return PH7_OK;
		}
		if( !SyisAlpha(zIn[0]) ){
			break;
		}
		/* Point to the next character */
		zIn++;
	}
	/* The test failed,return FALSE */
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}
/*
 * bool ctype_cntrl(string $text)
 *  Checks if all of the characters in the provided string, text, are control characters.
 * Parameters
 *  $text
 *   The tested string.
 * Return
 *  TRUE if every character in text is a control characters,FALSE otherwise.
 */
PH7_PRIVATE int PH7_builtin_ctype_cntrl(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const unsigned char *zIn,*zEnd;
	int nLen;
	if( nArg < 1 ){
		/* Missing arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the target string */
	zIn  = (const unsigned char *)ph7_value_to_string(apArg[0],&nLen);
	zEnd = &zIn[nLen];
	if( nLen < 1 ){
		/* Empty string,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	for(;;){
		if( zIn >= zEnd ){
			/* If we reach the end of the string,then the test succeeded. */
			ph7_result_bool(pCtx,1);
			return PH7_OK;
		}
		if( zIn[0] >= 0xc0 ){
			/* UTF-8 stream  */
			break;
		}
		if( !SyisCtrl(zIn[0]) ){
			break;
		}
		/* Point to the next character */
		zIn++;
	}
	/* The test failed,return FALSE */
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}
/*
 * bool ctype_digit(string $text)
 *  Checks if all of the characters in the provided string, text, are numerical.
 * Parameters
 *  $text
 *   The tested string.
 * Return
 *  TRUE if every character in the string text is a decimal digit, FALSE otherwise.
 */
PH7_PRIVATE int PH7_builtin_ctype_digit(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const unsigned char *zIn,*zEnd;
	int nLen;
	if( nArg < 1 ){
		/* Missing arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the target string */
	zIn  = (const unsigned char *)ph7_value_to_string(apArg[0],&nLen);
	zEnd = &zIn[nLen];
	if( nLen < 1 ){
		/* Empty string,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	for(;;){
		if( zIn >= zEnd ){
			/* If we reach the end of the string,then the test succeeded. */
			ph7_result_bool(pCtx,1);
			return PH7_OK;
		}
		if( zIn[0] >= 0xc0 ){
			/* UTF-8 stream  */
			break;
		}
		if( !SyisDigit(zIn[0]) ){
			break;
		}
		/* Point to the next character */
		zIn++;
	}
	/* The test failed,return FALSE */
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}
/*
 * bool ctype_xdigit(string $text)
 *  Check for character(s) representing a hexadecimal digit.
 * Parameters
 *  $text
 *   The tested string.
 * Return
 *  Returns TRUE if every character in text is a hexadecimal 'digit', that is
 * a decimal digit or a character from [A-Fa-f] , FALSE otherwise.
 */
PH7_PRIVATE int PH7_builtin_ctype_xdigit(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const unsigned char *zIn,*zEnd;
	int nLen;
	if( nArg < 1 ){
		/* Missing arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the target string */
	zIn  = (const unsigned char *)ph7_value_to_string(apArg[0],&nLen);
	zEnd = &zIn[nLen];
	if( nLen < 1 ){
		/* Empty string,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	for(;;){
		if( zIn >= zEnd ){
			/* If we reach the end of the string,then the test succeeded. */
			ph7_result_bool(pCtx,1);
			return PH7_OK;
		}
		if( zIn[0] >= 0xc0 ){
			/* UTF-8 stream  */
			break;
		}
		if( !SyisHex(zIn[0]) ){
			break;
		}
		/* Point to the next character */
		zIn++;
	}
	/* The test failed,return FALSE */
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}
/*
 * bool ctype_graph(string $text)
 *  Checks if all of the characters in the provided string, text, creates visible output.
 * Parameters
 *  $text
 *   The tested string.
 * Return
 *  Returns TRUE if every character in text is printable and actually creates visible output
 * (no white space), FALSE otherwise.
 */
PH7_PRIVATE int PH7_builtin_ctype_graph(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const unsigned char *zIn,*zEnd;
	int nLen;
	if( nArg < 1 ){
		/* Missing arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the target string */
	zIn  = (const unsigned char *)ph7_value_to_string(apArg[0],&nLen);
	zEnd = &zIn[nLen];
	if( nLen < 1 ){
		/* Empty string,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	for(;;){
		if( zIn >= zEnd ){
			/* If we reach the end of the string,then the test succeeded. */
			ph7_result_bool(pCtx,1);
			return PH7_OK;
		}
		if( zIn[0] >= 0xc0 ){
			/* UTF-8 stream  */
			break;
		}
		if( !SyisGraph(zIn[0]) ){
			break;
		}
		/* Point to the next character */
		zIn++;
	}
	/* The test failed,return FALSE */
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}
/*
 * bool ctype_print(string $text)
 *  Checks if all of the characters in the provided string, text, are printable.
 * Parameters
 *  $text
 *   The tested string.
 * Return
 *  Returns TRUE if every character in text will actually create output (including blanks).
 *  Returns FALSE if text contains control characters or characters that do not have any output
 *  or control function at all.
 */
PH7_PRIVATE int PH7_builtin_ctype_print(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const unsigned char *zIn,*zEnd;
	int nLen;
	if( nArg < 1 ){
		/* Missing arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the target string */
	zIn  = (const unsigned char *)ph7_value_to_string(apArg[0],&nLen);
	zEnd = &zIn[nLen];
	if( nLen < 1 ){
		/* Empty string,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	for(;;){
		if( zIn >= zEnd ){
			/* If we reach the end of the string,then the test succeeded. */
			ph7_result_bool(pCtx,1);
			return PH7_OK;
		}
		if( zIn[0] >= 0xc0 ){
			/* UTF-8 stream  */
			break;
		}
		if( !SyisPrint(zIn[0]) ){
			break;
		}
		/* Point to the next character */
		zIn++;
	}
	/* The test failed,return FALSE */
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}
/*
 * bool ctype_punct(string $text)
 *  Checks if all of the characters in the provided string, text, are punctuation character.
 * Parameters
 *  $text
 *   The tested string.
 * Return
 *  Returns TRUE if every character in text is printable, but neither letter
 *  digit or blank, FALSE otherwise.
 */
PH7_PRIVATE int PH7_builtin_ctype_punct(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const unsigned char *zIn,*zEnd;
	int nLen;
	if( nArg < 1 ){
		/* Missing arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the target string */
	zIn  = (const unsigned char *)ph7_value_to_string(apArg[0],&nLen);
	zEnd = &zIn[nLen];
	if( nLen < 1 ){
		/* Empty string,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	for(;;){
		if( zIn >= zEnd ){
			/* If we reach the end of the string,then the test succeeded. */
			ph7_result_bool(pCtx,1);
			return PH7_OK;
		}
		if( zIn[0] >= 0xc0 ){
			/* UTF-8 stream  */
			break;
		}
		if( !SyisPunct(zIn[0]) ){
			break;
		}
		/* Point to the next character */
		zIn++;
	}
	/* The test failed,return FALSE */
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}
/*
 * bool ctype_space(string $text)
 *  Checks if all of the characters in the provided string, text, creates whitespace.
 * Parameters
 *  $text
 *   The tested string.
 * Return
 *  Returns TRUE if every character in text creates some sort of white space, FALSE otherwise.
 *  Besides the blank character this also includes tab, vertical tab, line feed, carriage return
 *  and form feed characters.
 */
PH7_PRIVATE int PH7_builtin_ctype_space(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const unsigned char *zIn,*zEnd;
	int nLen;
	if( nArg < 1 ){
		/* Missing arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the target string */
	zIn  = (const unsigned char *)ph7_value_to_string(apArg[0],&nLen);
	zEnd = &zIn[nLen];
	if( nLen < 1 ){
		/* Empty string,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	for(;;){
		if( zIn >= zEnd ){
			/* If we reach the end of the string,then the test succeeded. */
			ph7_result_bool(pCtx,1);
			return PH7_OK;
		}
		if( zIn[0] >= 0xc0 ){
			/* UTF-8 stream  */
			break;
		}
		if( !SyisSpace(zIn[0]) ){
			break;
		}
		/* Point to the next character */
		zIn++;
	}
	/* The test failed,return FALSE */
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}
/*
 * bool ctype_lower(string $text)
 *  Checks if all of the characters in the provided string, text, are lowercase letters.
 * Parameters
 *  $text
 *   The tested string.
 * Return
 *  Returns TRUE if every character in text is a lowercase letter in the current locale.
 */
PH7_PRIVATE int PH7_builtin_ctype_lower(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const unsigned char *zIn,*zEnd;
	int nLen;
	if( nArg < 1 ){
		/* Missing arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the target string */
	zIn  = (const unsigned char *)ph7_value_to_string(apArg[0],&nLen);
	zEnd = &zIn[nLen];
	if( nLen < 1 ){
		/* Empty string,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	for(;;){
		if( zIn >= zEnd ){
			/* If we reach the end of the string,then the test succeeded. */
			ph7_result_bool(pCtx,1);
			return PH7_OK;
		}
		if( !SyisLower(zIn[0]) ){
			break;
		}
		/* Point to the next character */
		zIn++;
	}
	/* The test failed,return FALSE */
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}
/*
 * bool ctype_upper(string $text)
 *  Checks if all of the characters in the provided string, text, are uppercase letters.
 * Parameters
 *  $text
 *   The tested string.
 * Return
 *  Returns TRUE if every character in text is a uppercase letter in the current locale.
 */
PH7_PRIVATE int PH7_builtin_ctype_upper(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const unsigned char *zIn,*zEnd;
	int nLen;
	if( nArg < 1 ){
		/* Missing arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the target string */
	zIn  = (const unsigned char *)ph7_value_to_string(apArg[0],&nLen);
	zEnd = &zIn[nLen];
	if( nLen < 1 ){
		/* Empty string,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Perform the requested operation */
	for(;;){
		if( zIn >= zEnd ){
			/* If we reach the end of the string,then the test succeeded. */
			ph7_result_bool(pCtx,1);
			return PH7_OK;
		}
		if( !SyisUpper(zIn[0]) ){
			break;
		}
		/* Point to the next character */
		zIn++;
	}
	/* The test failed,return FALSE */
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}
/* Date/Time functions moved to builtin_date.c */
/*
 * Section:
 *    URL handling Functions.
 * Status:
 *    Stable.
 */
/*
 * Output consumer callback for the standard Symisc routines.
 * [i.e: SyBase64Encode(),SyBase64Decode(),SyUriEncode(),...].
 */
static int Consumer(const void *pData,unsigned int nLen,void *pUserData)
{
	/* Store in the call context result buffer */
	ph7_result_string((ph7_context *)pUserData,(const char *)pData,(int)nLen);
	return SXRET_OK;
}
/*
 * string base64_encode(string $data)
 *  Encodes data with MIME base64
 * Parameter
 *  $data
 *    Data to encode
 * Return
 *  Encoded data or FALSE on failure.
 */
PH7_PRIVATE int PH7_builtin_base64_encode(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zIn;
	int nLen;
	if( nArg < 1 ){
		/* Missing arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the input string */
	zIn = ph7_value_to_string(apArg[0],&nLen);
	if( nLen < 1 ){
		/* php encodes the empty string to the EMPTY STRING; base64_encode() cannot
		 * fail at all, so FALSE was never one of its answers. */
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	/* Perform the BASE64 encoding */
	SyBase64Encode(zIn,(sxu32)nLen,Consumer,pCtx);
	return PH7_OK;
}
/*
 * php's base64 reverse table: -1 is skippable whitespace (\t \n \r and space,
 * exactly php's set -- \v/\f are NOT skipped), -2 is an invalid byte, 0..63 the
 * decoded 6-bit value. The pad byte '=' is handled before the lookup, so its
 * table slot is never consulted.
 */
static const signed char aB64Rev[256] = {
	-2,-2,-2,-2,-2,-2,-2,-2,-2,-1,-1,-2,-2,-1,-2,-2,
	-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,
	-1,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,62,-2,-2,-2,63,
	52,53,54,55,56,57,58,59,60,61,-2,-2,-2,-2,-2,-2,
	-2, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,
	15,16,17,18,19,20,21,22,23,24,25,-2,-2,-2,-2,-2,
	-2,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,
	41,42,43,44,45,46,47,48,49,50,51,-2,-2,-2,-2,-2,
	-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,
	-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,
	-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,
	-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,
	-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,
	-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,
	-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,
	-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2
};
/*
 * string base64_decode(string $data, bool $strict = false)
 *  Decodes data encoded with MIME base64
 * Parameters
 *  $data
 *    Encoded data.
 *  $strict
 *    When true, return FALSE if the input contains a character outside the
 *    base64 alphabet (whitespace is still skipped) or the padding/length is
 *    malformed. When false, such bytes are silently skipped (best effort).
 * Return
 *  Returns the original data or FALSE on failure.
 * Implementation note: a faithful port of php's php_base64_decode_ex(). The old
 * code ignored $strict entirely and ran the shared SyBase64Decode(), which maps
 * every non-alphabet byte (whitespace included) to 0 rather than skipping it --
 * a silent wrong answer on padded/whitespace input in BOTH modes.
 */
/*
 * php_base64_decode_ex() itself: decodes nLen bytes of zIn into zOut, which must
 * hold nLen bytes, and answers the decoded length -- or -1 when $strict refuses
 * the input. Shared with the data:// wrapper, which decodes STRICTLY.
 */
PH7_PRIVATE int PH7_Base64DecodePhp(const unsigned char *zIn,sxu32 nLen,int strict,unsigned char *zOut)
{
	int i = 0,j = 0,padding = 0;
	sxu32 k;
	for( k = 0 ; k < nLen ; ++k ){
		int ch = zIn[k];
		int val;
		if( ch == '=' ){
			/* Pad byte: count it, decode nothing. */
			padding++;
			continue;
		}
		val = aB64Rev[ch];
		if( !strict ){
			/* Lenient: skip whitespace AND any invalid byte. */
			if( val < 0 ){
				continue;
			}
		}else{
			if( val == -1 ){
				/* Skippable whitespace. */
				continue;
			}
			if( val == -2 || padding ){
				/* A byte outside the base64 alphabet, or data after the
				 * padding. */
				return -1;
			}
		}
		switch( i & 3 ){
			case 0:
				zOut[j] = (unsigned char)(val << 2);
				break;
			case 1:
				zOut[j++] |= (unsigned char)(val >> 4);
				zOut[j] = (unsigned char)((val & 0x0F) << 4);
				break;
			case 2:
				zOut[j++] |= (unsigned char)(val >> 2);
				zOut[j] = (unsigned char)((val & 0x03) << 6);
				break;
			case 3:
				zOut[j++] |= (unsigned char)val;
				break;
		}
		i++;
	}
	if( strict ){
		/* A lone trailing 6-bit group (one leftover char) cannot form a byte. */
		if( (i & 3) == 1 ){
			return -1;
		}
		/* Padding must be 1 or 2 bytes and complete the 4-char group. */
		if( padding && (padding > 2 || ((i + padding) & 3) != 0) ){
			return -1;
		}
	}
	return j;
}
PH7_PRIVATE int PH7_builtin_base64_decode(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const unsigned char *zIn;
	unsigned char *zOut;
	int nLen,strict = 0,nOut;
	if( nArg < 1 ){
		/* Missing arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the input string */
	zIn = (const unsigned char *)ph7_value_to_string(apArg[0],&nLen);
	if( nLen < 1 ){
		/* php decodes the empty string to the EMPTY STRING, not FALSE (FALSE is reserved
		 * for input that cannot be decoded at all). */
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	if( nArg > 1 ){
		strict = ph7_value_to_bool(apArg[1]);
	}
	/* Output is at most 3/4 of the input; nLen bytes is a safe upper bound. */
	zOut = (unsigned char *)SyMemBackendAlloc(&pCtx->pVm->sAllocator,(sxu32)nLen + 1);
	if( zOut == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	nOut = PH7_Base64DecodePhp(zIn,(sxu32)nLen,strict,zOut);
	if( nOut < 0 ){
		ph7_result_bool(pCtx,0);
	}else{
		ph7_result_string(pCtx,(const char *)zOut,nOut);
	}
	SyMemBackendFree(&pCtx->pVm->sAllocator,zOut);
	return PH7_OK;
}
/*
 * uuencode's six-bit alphabet: a value of 0 is written as the backtick php uses
 * instead of the historical space, every other value as ' ' + value. The three
 * PH7_UU_ENC_C* helpers pack the 6-bit groups exactly like php's macros: each
 * contribution is masked to its own bit window, so the result never depends on
 * whether the platform's char is signed.
 */
#define PH7_UU_ENC(c)      ((char)((c) ? (((c) & 077) + ' ') : '`'))
#define PH7_UU_ENC_C1(a)   PH7_UU_ENC((a) >> 2)
#define PH7_UU_ENC_C2(a,b) PH7_UU_ENC((((a) << 4) & 060) | (((b) >> 4) & 017))
#define PH7_UU_ENC_C3(b,c) PH7_UU_ENC((((b) << 2) & 074) | (((c) >> 6) & 003))
#define PH7_UU_ENC_C4(c)   PH7_UU_ENC((c) & 077)
#define PH7_UU_DEC(c)      ((((int)(c)) - ' ') & 077)
/*
 * string convert_uuencode(string $data)
 *  Uuencode a string.
 * Parameter
 *  $data
 *   Data to encode.
 * Return
 *  The uuencoded data: 45-byte lines, each prefixed with its encoded length and
 *  terminated by a newline, followed by php's "`\n" end marker. An empty input
 *  answers just that marker.
 * Implementation note: a faithful port of php's php_uuencode(). This used to be
 * registered as an ALIAS of base64_encode() -- a wrong ALGORITHM, so every answer
 * was silently a base64 string (convert_uuencode("abc") gave "YWJj" where php
 * gives "#86)C\n`\n").
 */
PH7_PRIVATE int PH7_builtin_convert_uuencode(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const unsigned char *zIn,*zEnd,*zStop;
	char zLine[64]; /* one full line is 1 length byte + 60 data bytes + '\n' */
	int nLen,iLen = 45,n;
	if( nArg < 1 ){
		/* Missing arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the input string */
	zIn = (const unsigned char *)ph7_value_to_string(apArg[0],&nLen);
	if( nLen < 0 ){
		nLen = 0;
	}
	zEnd = &zIn[nLen];
	/* Emit whole groups while at least four bytes remain: the last line is closed by
	 * the tail block below so a group of one or two bytes gets php's '`' filler. */
	while( &zIn[3] < zEnd ){
		zStop = &zIn[iLen];
		if( zStop > zEnd ){
			/* A short final line: its length byte counts every remaining byte, but only
			 * whole three-byte groups are encoded here -- the leftovers ride the tail
			 * block, which then adds no length byte of its own. */
			iLen = (int)(zEnd - zIn);
			zStop = &zIn[(iLen/3)*3];
		}
		n = 0;
		zLine[n++] = PH7_UU_ENC(iLen);
		while( zIn < zStop ){
			zLine[n++] = PH7_UU_ENC_C1(zIn[0]);
			zLine[n++] = PH7_UU_ENC_C2(zIn[0],zIn[1]);
			zLine[n++] = PH7_UU_ENC_C3(zIn[1],zIn[2]);
			zLine[n++] = PH7_UU_ENC_C4(zIn[2]);
			zIn += 3;
		}
		if( iLen == 45 ){
			zLine[n++] = '\n';
		}
		ph7_result_string(pCtx,zLine,n);
	}
	if( zIn < zEnd ){
		/* One to three trailing bytes. php reads the bytes past the end of the string
		 * (its buffers are NUL terminated); the missing ones are zero here. */
		unsigned char c0 = zIn[0];
		unsigned char c1 = (&zIn[1] < zEnd) ? zIn[1] : 0;
		unsigned char c2 = (&zIn[2] < zEnd) ? zIn[2] : 0;
		n = 0;
		if( iLen == 45 ){
			/* No short line was opened above: this group is a line of its own. */
			zLine[n++] = PH7_UU_ENC((int)(zEnd - zIn));
			iLen = 0;
		}
		zLine[n++] = PH7_UU_ENC_C1(c0);
		zLine[n++] = PH7_UU_ENC_C2(c0,c1);
		zLine[n++] = ((zEnd - zIn) > 1) ? PH7_UU_ENC_C3(c1,c2) : '`';
		zLine[n++] = ((zEnd - zIn) > 2) ? PH7_UU_ENC_C4(c2)     : '`';
		ph7_result_string(pCtx,zLine,n);
	}
	if( iLen != 45 ){
		/* A short (or tail) line is still open; a run of whole 45-byte lines -- and the
		 * empty input, which opens no line at all -- is already newline-terminated. */
		ph7_result_string(pCtx,"\n",1);
	}
	/* php's end marker: a zero-length line. */
	ph7_result_string(pCtx,"`\n",2);
	return PH7_OK;
}
/*
 * string|false convert_uudecode(string $data)
 *  Decode a uuencoded string.
 * Parameter
 *  $data
 *   Uuencoded data.
 * Return
 *  The decoded data, or FALSE (with a warning) when $data is not a valid uuencoded
 *  string: an empty input, a line claiming more bytes than the whole input holds, or
 *  a line whose data is truncated. Trailing garbage after the first short line is
 *  ignored, exactly like php.
 * Implementation note: a faithful port of php's php_uudecode(); see the encoder above
 * for why this was not a decoder at all before.
 */
PH7_PRIVATE int PH7_builtin_convert_uudecode(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const unsigned char *zIn,*zEnd,*zStop;
	unsigned char *zOut;
	int nLen,iLen;
	sxu32 nOut = 0,nTotal = 0;
	if( nArg < 1 ){
		/* Missing arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the input string */
	zIn = (const unsigned char *)ph7_value_to_string(apArg[0],&nLen);
	if( nLen < 1 ){
		/* php refuses the empty string rather than decoding it to "". */
		goto fail;
	}
	zEnd = &zIn[nLen];
	/* Every four input characters yield three bytes and each line spends one more
	 * character on its length, so the input length is a safe upper bound. */
	zOut = (unsigned char *)SyMemBackendAlloc(&pCtx->pVm->sAllocator,(sxu32)nLen + 1);
	if( zOut == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	while( zIn < zEnd ){
		iLen = PH7_UU_DEC(*zIn++);
		if( iLen == 0 ){
			/* The end marker (or any line claiming zero bytes) stops the decoding. */
			break;
		}
		if( iLen > nLen ){
			goto err;
		}
		nTotal += (sxu32)iLen;
		/* A line carries four characters per three-byte group, whole groups only. */
		zStop = zIn + ((iLen + 2)/3)*4;
		if( zStop > zEnd ){
			goto err;
		}
		while( zIn < zStop ){
			zOut[nOut++] = (unsigned char)((PH7_UU_DEC(zIn[0]) << 2) | (PH7_UU_DEC(zIn[1]) >> 4));
			zOut[nOut++] = (unsigned char)((PH7_UU_DEC(zIn[1]) << 4) | (PH7_UU_DEC(zIn[2]) >> 2));
			zOut[nOut++] = (unsigned char)((PH7_UU_DEC(zIn[2]) << 6) |  PH7_UU_DEC(zIn[3]));
			zIn += 4;
		}
		if( iLen < 45 ){
			/* A short line ends the payload; whatever follows is ignored. */
			break;
		}
		zIn++; /* Skip the line separator */
	}
	/* Drop the padding the last group carried: php keeps only as many bytes as the
	 * length bytes declared, counted over the WHOLE input rather than per line. */
	if( nOut > nTotal ){
		nOut = nTotal;
	}
	ph7_result_string(pCtx,(const char *)zOut,(int)nOut);
	SyMemBackendFree(&pCtx->pVm->sAllocator,zOut);
	return PH7_OK;
err:
	SyMemBackendFree(&pCtx->pVm->sAllocator,zOut);
fail:
	ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
		"Argument #1 ($data) is not a valid uuencoded string"); /* the "convert_uudecode(): " prefix is added by the handler */
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}
/*
 * string urlencode(string $str)
 *  URL encoding
 * Parameter
 *  $data
 *   Input string.
 * Return
 *  Returns a string in which all non-alphanumeric characters except -_. have
 *  been replaced with a percent (%) sign followed by two hex digits and spaces
 *  encoded as plus (+) signs.
 */
PH7_PRIVATE int PH7_builtin_urlencode(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zIn;
	int nLen;
	if( nArg < 1 ){
		/* Missing arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the input string */
	zIn = ph7_value_to_string(apArg[0],&nLen);
	if( nLen < 1 ){
		/* php returns an empty string for empty input, not FALSE */
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	/* Perform the URL encoding */
	SyUriEncode(zIn,(sxu32)nLen,Consumer,pCtx);
	return PH7_OK;
}
/*
 * string rawurlencode(string $str)
 *  RFC 3986 URL encoding: spaces become %20 (not '+') and '~' is left intact.
 */
PH7_PRIVATE int PH7_builtin_rawurlencode(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zIn;
	int nLen;
	if( nArg < 1 ){
		/* Missing arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the input string */
	zIn = ph7_value_to_string(apArg[0],&nLen);
	if( nLen < 1 ){
		/* php returns an empty string for empty input, not FALSE */
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	/* Perform the RFC 3986 URL encoding */
	SyUriEncodeRaw(zIn,(sxu32)nLen,Consumer,pCtx);
	return PH7_OK;
}
/* SyUriEncode/SyUriDecode write through a consumer; both query-string builtins
 * below want the bytes in a blob. */
static int UriBlobConsumer(const void *pData,unsigned int nLen,void *pUserData)
{
	return (int)SyBlobAppend((SyBlob *)pUserData,pData,(sxu32)nLen);
}
/* --- parse_str (php's main/php_variables.c) ---------------------------- */

/*
 * php_register_variable_ex(): register ONE decoded "name[idx][idx]" against a
 * target array. The name arrives ALREADY url-decoded, which is the rule the
 * chunk did not have -- php decodes the whole key first and only then looks for
 * brackets, so "a%5Bb%5D=1" is the NESTED a[b], not a flat key spelled "a[b]".
 *
 * The walk is destructive on its own copy of the name (php writes NULs over the
 * brackets), so zVar must be a writable NUL-terminated buffer.
 */
static ph7_hashmap * ParseStrDescend(ph7_context *pCtx,ph7_hashmap *pMap,
	const char *zKey,ph7_value *pKey)
{
	ph7_hashmap_node *pNode = 0;
	ph7_value *pSlot,*pEmpty;
	if( zKey ){
		ph7_value_reset_string_cursor(pKey);
		ph7_value_string(pKey,zKey,(int)SyStrlen(zKey));
		if( PH7_HashmapLookup(pMap,pKey,&pNode) == SXRET_OK ){
			pSlot = HashmapExtractNodeValue(pNode);
			if( pSlot && (pSlot->iFlags & MEMOBJ_HASHMAP) ){
				return (ph7_hashmap *)pSlot->x.pOther;
			}
		}
	}
	/* Nothing usable there: php OVERWRITES whatever scalar is in the way with a
	 * fresh array ("a=1&a[b]=2" ends as a['b']). */
	pEmpty = ph7_context_new_array(pCtx);
	if( pEmpty == 0 || PH7_HashmapInsert(pMap,zKey ? pKey : 0,pEmpty) != SXRET_OK ){
		return 0;
	}
	if( zKey ){
		if( PH7_HashmapLookup(pMap,pKey,&pNode) != SXRET_OK ){
			return 0;
		}
	}else{
		pNode = PH7_HashmapLast(pMap);   /* the append just made */
	}
	pSlot = pNode ? HashmapExtractNodeValue(pNode) : 0;
	return (pSlot && (pSlot->iFlags & MEMOBJ_HASHMAP)) ? (ph7_hashmap *)pSlot->x.pOther : 0;
}
/*
 * A warning of the input parsers. Raised while the SAPI builds the request
 * arrays (no function is running: the request has not started), it is php's
 * "PHP Request Startup: ..." diagnostic, reported when the script starts.
 */
static void ParseInputWarning(ph7_context *pCtx,const char *zFormat,...)
{
	SyBlob sMsg;
	va_list ap;
	SyBlobInit(&sMsg,&pCtx->pVm->sAllocator);
	if( pCtx->pFunc == 0 ){
		SyBlobAppend(&sMsg,"PHP Request Startup: ",sizeof("PHP Request Startup: ") - 1);
	}
	va_start(ap,zFormat);
	SyBlobFormatAp(&sMsg,zFormat,ap);
	va_end(ap);
	SyBlobNullAppend(&sMsg);
	if( pCtx->pFunc == 0 ){
		PH7_VmIniRequestStartupWarning(pCtx->pVm,(const char *)SyBlobData(&sMsg));
	}else{
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,(const char *)SyBlobData(&sMsg));
	}
	SyBlobRelease(&sMsg);
}
static void ParseStrRegister(ph7_context *pCtx,ph7_value *pTarget,char *zVar,
	ph7_value *pVal,int nMaxNest,int bCookie)
{
	ph7_hashmap *pCur = (ph7_hashmap *)pTarget->x.pOther;
	ph7_value *pIdxKey;
	char *p,*ip = 0,*index;
	int bIsArray = 0,nNest = 0;
	/* php ignores leading SPACES in the name outright -- they are not mangled to
	 * '_' the way an interior space is. */
	while( zVar[0] == ' ' ){
		zVar++;
	}
	/* Neither a space nor a dot may live in a php variable name; both become '_'.
	 * The scan stops at the first '[', so only the BASE name is mangled. */
	for( p = zVar ; p[0] ; p++ ){
		if( p[0] == ' ' || p[0] == '.' ){
			p[0] = '_';
		}else if( p[0] == '[' ){
			bIsArray = 1;
			ip = p;
			p[0] = 0;
			break;
		}
	}
	if( p == zVar ){
		return; /* empty name (or a name that was nothing but a space) */
	}
	index = zVar;
	pIdxKey = ph7_context_new_scalar(pCtx);
	if( pIdxKey == 0 ){
		return;
	}
	while( bIsArray ){
		char *zSeg;
		ph7_hashmap *pNext;
		if( ++nNest > nMaxNest ){
			/* php drops the whole top-level variable it was building, and warns
			 * only while errors are NOT displayed (php_register_variable_ex:
			 * "do not output the error message to the screen, this helps us to
			 * avoid information disclosure") -- `stderr` displays too. */
			ph7_hashmap_node *pNode = 0;
			ph7_hashmap *pRoot = (ph7_hashmap *)pTarget->x.pOther;
			ph7_value_reset_string_cursor(pIdxKey);
			ph7_value_string(pIdxKey,zVar,(int)SyStrlen(zVar));
			if( PH7_HashmapLookup(pRoot,pIdxKey,&pNode) == SXRET_OK ){
				PH7_HashmapUnlinkNode(pNode,TRUE);
			}
			if( pCtx->pVm->iDisplayErrors == PH7_DISPLAY_ERRORS_OFF ){
				ParseInputWarning(pCtx,
					"Input variable nesting level exceeded %d. To increase the limit "
					"change max_input_nesting_level in php.ini.",nMaxNest);
			}
			return;
		}
		ip++;
		zSeg = ip;
		if( ip[0] == ' ' || ip[0] == '\t' || ip[0] == '\n' || ip[0] == '\r' ){
			ip++;   /* php skips ONE leading space before testing for ']' */
		}
		if( ip[0] == ']' ){
			zSeg = 0;   /* "[]" (and "[ ]") appends */
		}else{
			while( ip[0] && ip[0] != ']' ){ ip++; }
			if( ip[0] == 0 ){
				/* An unterminated '[': php un-terminates the name -- the bracket
				 * itself becomes '_' -- and the rest is mangled and used as a
				 * PLAIN key, so "a[b=1" registers "a_b". */
				zSeg[-1] = '_';
				for( p = zSeg ; p[0] ; p++ ){
					if( p[0] == ' ' || p[0] == '.' || p[0] == '[' ){
						p[0] = '_';
					}
				}
				break;
			}
			ip[0] = 0;
		}
		pNext = ParseStrDescend(pCtx,pCur,index,pIdxKey);
		if( pNext == 0 ){
			return;
		}
		pCur = pNext;
		index = zSeg;
		ip++;
		if( ip[0] == '[' ){
			ip[0] = 0;   /* another level follows */
		}else{
			break;       /* whatever trails the last ']' is ignored */
		}
	}
	if( index == 0 ){
		PH7_HashmapInsert(pCur,0,pVal);
	}else{
		ph7_hashmap_node *pHave = 0;
		ph7_value_reset_string_cursor(pIdxKey);
		ph7_value_string(pIdxKey,index,(int)SyStrlen(index));
		if( bCookie && pCur == (ph7_hashmap *)pTarget->x.pOther
		 && PH7_HashmapLookup(pCur,pIdxKey,&pHave) == SXRET_OK ){
			/* php keeps the FIRST of two cookies with one plain name (rfc2965:
			 * the more specific path is listed first) */
			return;
		}
		PH7_HashmapInsert(pCur,pIdxKey,pVal);
	}
}
/*
 * A urlencoded request body into pArray the way php's standard POST handler
 * reads it (php_std_post_handler/add_post_vars): fields split at `&` alone
 * (arg_separator.input is the query string's), the name ends at the first
 * `=`, both halves url-decoded; a field is registered BEFORE it is counted,
 * so the one past nMaxVars is kept when the warning stops the walk.
 */
PH7_PRIVATE void PH7_ParsePostBody(ph7_context *pCtx,const char *zIn,int nByte,
	ph7_value *pArray,sxi64 nMaxVars)
{
	const char *zEnd = zIn + nByte;
	ph7_value *pVal;
	SyBlob sName,sValue;
	sxi64 nCount = 0,nMaxNest;
	pVal = ph7_context_new_scalar(pCtx);
	if( pVal == 0 ){
		PH7_ContextMemoryError(pCtx);
		return;
	}
	nMaxNest = PH7_VmIniGetInt(pCtx->pVm,"max_input_nesting_level",64);
	SyBlobInit(&sName,&pCtx->pVm->sAllocator);
	SyBlobInit(&sValue,&pCtx->pVm->sAllocator);
	while( zIn < zEnd ){
		const char *zSep = (const char *)memchr(zIn,'&',(size_t)(zEnd - zIn));
		const char *zEq;
		if( zSep == 0 ){
			zSep = zEnd;
		}
		zEq = (const char *)memchr(zIn,'=',(size_t)(zSep - zIn));
		SyBlobReset(&sName);
		SyBlobReset(&sValue);
		SyUriDecode(zIn,(sxu32)((zEq ? zEq : zSep) - zIn),UriBlobConsumer,&sName,TRUE);
		if( zEq && zSep > zEq + 1 ){
			SyUriDecode(zEq + 1,(sxu32)(zSep - (zEq + 1)),UriBlobConsumer,&sValue,TRUE);
		}
		if( SyBlobLength(&sName) > 0 ){
			SyBlobAppend(&sName,"\0",sizeof(char));
			ph7_value_string(pVal,(const char *)SyBlobData(&sValue),(int)SyBlobLength(&sValue));
			ParseStrRegister(pCtx,pArray,(char *)SyBlobData(&sName),pVal,(int)nMaxNest,0);
			ph7_value_reset_string_cursor(pVal);
		}
		zIn = zSep + (zSep < zEnd);
		if( ++nCount > nMaxVars ){
			ParseInputWarning(pCtx,
				"Input variables exceeded %qd. To increase the limit change "
				"max_input_vars in php.ini.",nMaxVars);
			break;
		}
	}
	SyBlobRelease(&sName);
	SyBlobRelease(&sValue);
}
/*
 * Parse a query string into pArray the way php's own GET/POST parser does, and
 * answer how many fields it held. xConv, when given, rewrites each url-decoded
 * name and value in place before the name is parsed for brackets -- which is
 * where mb_parse_str() converts them to the internal encoding. bCountOnly walks
 * the fields without registering anything (mb_parse_str() refuses the whole
 * string when it has too many, where parse_str() keeps the first ones).
 */
PH7_PRIVATE sxi64 PH7_ParseQueryString(ph7_context *pCtx,const char *zIn,int nByte,
	ph7_value *pArray,int bCountOnly,void (*xConv)(ph7_context *,SyBlob *,void *),void *pConvArg)
{
	ph7_value *pVal;
	SyBlob sSep,sName,sValue;
	const char *zSep;
	int nSep;
	sxu32 i = 0;
	sxi64 nCount = 0,nMaxVars,nMaxNest;
	pVal = ph7_context_new_scalar(pCtx);
	if( pVal == 0 ){
		PH7_ContextMemoryError(pCtx);
		return 0;
	}
	nMaxVars = PH7_VmIniGetInt(pCtx->pVm,"max_input_vars",1000);
	nMaxNest = PH7_VmIniGetInt(pCtx->pVm,"max_input_nesting_level",64);
	SyBlobInit(&sSep,&pCtx->pVm->sAllocator);
	SyBlobInit(&sName,&pCtx->pVm->sAllocator);
	SyBlobInit(&sValue,&pCtx->pVm->sAllocator);
	PH7_VmIniGetStr(pCtx->pVm,"arg_separator.input",&sSep);
	if( SyBlobLength(&sSep) < 1 ){
		SyBlobAppend(&sSep,"&",sizeof(char));
	}
	zSep = (const char *)SyBlobData(&sSep);
	nSep = (int)SyBlobLength(&sSep);
	/* php tokenizes with strtok(), so the separator is a SET of bytes and a run
	 * of them yields no empty field -- and an embedded NUL ends the input. */
	while( i < (sxu32)nByte && zIn[i] ){
		sxu32 iStart,iEq;
		int bFound;
		while( i < (sxu32)nByte && zIn[i] ){
			int s;
			for( s = 0 ; s < nSep ; ++s ){
				if( zIn[i] == zSep[s] ){ break; }
			}
			if( s == nSep ){ break; }
			i++;
		}
		if( i >= (sxu32)nByte || zIn[i] == 0 ){
			break;
		}
		iStart = i;
		iEq = 0;
		bFound = 0;
		while( i < (sxu32)nByte && zIn[i] ){
			int s;
			for( s = 0 ; s < nSep ; ++s ){
				if( zIn[i] == zSep[s] ){ break; }
			}
			if( s < nSep ){ break; }
			if( zIn[i] == '=' && !bFound ){
				iEq = i;
				bFound = 1;
			}
			i++;
		}
		if( bCountOnly ){
			nCount++;
			continue;
		}
		if( ++nCount > nMaxVars ){
			ParseInputWarning(pCtx,
				"Input variables exceeded %qd. To increase the limit change "
				"max_input_vars in php.ini.",nMaxVars);
			break;
		}
		/* Both halves are url-decoded BEFORE the name is parsed for brackets. */
		SyBlobReset(&sName);
		SyBlobReset(&sValue);
		if( bFound ){
			if( iEq > iStart ){
				SyUriDecode(&zIn[iStart],iEq - iStart,UriBlobConsumer,&sName,TRUE);
			}
			if( i > iEq + 1 ){
				SyUriDecode(&zIn[iEq + 1],i - (iEq + 1),UriBlobConsumer,&sValue,TRUE);
			}
		}else{
			SyUriDecode(&zIn[iStart],i - iStart,UriBlobConsumer,&sName,TRUE);
		}
		if( xConv ){
			xConv(pCtx,&sName,pConvArg);
			xConv(pCtx,&sValue,pConvArg);
		}
		SyBlobAppend(&sName,"\0",sizeof(char));   /* the walk is C-string based */
		ph7_value_string(pVal,(const char *)SyBlobData(&sValue),(int)SyBlobLength(&sValue));
		ParseStrRegister(pCtx,pArray,(char *)SyBlobData(&sName),pVal,(int)nMaxNest,0);
		ph7_value_reset_string_cursor(pVal);
	}
	SyBlobRelease(&sSep);
	SyBlobRelease(&sName);
	SyBlobRelease(&sValue);
	ph7_context_release_value(pCtx,pVal);
	return nCount;
}
/*
 * A Cookie: header into pArray, as php's php_default_treat_data(PARSE_COOKIE)
 * does: `;` separates, leading spaces of a name are dropped (and an empty name
 * skipped), the NAME is not url-decoded while the value is RAW-decoded (a `+`
 * stays a plus), the name then goes through the same bracket and mangling rules
 * as a query's, and a plain name already set keeps its first value.
 */
PH7_PRIVATE void PH7_ParseCookieString(ph7_context *pCtx,const char *zIn,int nByte,ph7_value *pArray)
{
	ph7_value *pVal;
	SyBlob sName,sValue;
	sxi64 nCount = 0,nMaxVars,nMaxNest;
	int i = 0;
	pVal = ph7_context_new_scalar(pCtx);
	if( pVal == 0 ){
		return;
	}
	nMaxVars = PH7_VmIniGetInt(pCtx->pVm,"max_input_vars",1000);
	nMaxNest = PH7_VmIniGetInt(pCtx->pVm,"max_input_nesting_level",64);
	SyBlobInit(&sName,&pCtx->pVm->sAllocator);
	SyBlobInit(&sValue,&pCtx->pVm->sAllocator);
	while( i < nByte && zIn[i] ){
		int iStart,iEq = -1;
		while( i < nByte && zIn[i] == ';' ){
			i++;
		}
		if( i >= nByte || zIn[i] == 0 ){
			break;
		}
		iStart = i;
		while( i < nByte && zIn[i] && zIn[i] != ';' ){
			if( zIn[i] == '=' && iEq < 0 ){
				iEq = i;
			}
			i++;
		}
		while( iStart < i && SyisSpace((unsigned char)zIn[iStart]) ){
			iStart++;
		}
		if( iStart == i || iStart == iEq ){
			continue;
		}
		if( ++nCount > nMaxVars ){
			ParseInputWarning(pCtx,
				"Input variables exceeded %qd. To increase the limit change "
				"max_input_vars in php.ini.",nMaxVars);
			break;
		}
		SyBlobReset(&sName);
		SyBlobReset(&sValue);
		SyBlobAppend(&sName,&zIn[iStart],(sxu32)((iEq >= 0 ? iEq : i) - iStart));
		if( iEq >= 0 && i > iEq + 1 ){
			SyUriDecode(&zIn[iEq + 1],(sxu32)(i - (iEq + 1)),UriBlobConsumer,&sValue,FALSE);
		}
		SyBlobAppend(&sName,"\0",sizeof(char));
		ph7_value_string(pVal,(const char *)SyBlobData(&sValue),(int)SyBlobLength(&sValue));
		ParseStrRegister(pCtx,pArray,(char *)SyBlobData(&sName),pVal,(int)nMaxNest,1);
		ph7_value_reset_string_cursor(pVal);
	}
	SyBlobRelease(&sName);
	SyBlobRelease(&sValue);
	ph7_context_release_value(pCtx,pVal);
}
/*
 * void parse_str(string $string, array &$result)
 *  Parse a query string into $result the way php's own GET/POST parser does.
 */
PH7_PRIVATE int PH7_builtin_parse_str(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_value *pArray;
	const char *zIn;
	int nByte;
	if( nArg < 2 ){
		/* Arity is enforced from aBuiltinSig[] before the call. */
		return PH7_OK;
	}
	if( !PH7_VmArrayInitArgByRef(pCtx,apArg[1]) ){
		return PH7_OK;
	}
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	zIn = ph7_value_to_string(apArg[0],&nByte);
	PH7_ParseQueryString(pCtx,zIn,nByte,pArray,FALSE,0,0);
	/* $result is by REFERENCE and php REPLACES it, empty array included. */
	PH7_VmStoreArgByRef(pCtx->pVm,apArg[1],pArray);
	return PH7_OK;
}
/* --- http_build_query (php's ext/standard/http.c) ---------------------- */

/*
 * The chain of hashmaps and instances the walk is currently INSIDE. This is
 * php's GC_TRY_PROTECT_RECURSION without a mark bit: a container that is its own
 * ancestor contributes nothing, so `$a['self'] = &$a` builds "a=1" rather than
 * recursing forever. PHL had no guard here at all and ran the allocator out of
 * memory on exactly that input.
 */
typedef struct http_query_frame http_query_frame;
struct http_query_frame {
	const void *pWalked;                  /* the ph7_hashmap / ph7_class_instance */
	const http_query_frame *pParent;
};
typedef struct http_query_state http_query_state;
struct http_query_state {
	ph7_context *pCtx;
	SyBlob *pOut;      /* the form string built so far */
	const char *zSep;  /* argument separator */
	sxu32 nSep;
	int bRaw;          /* PHP_QUERY_RFC3986 rather than RFC1738 */
	int nDepth;
	int rc;            /* PH7_OK, or the status of a throw in flight */
};
/*
 * php has no fixed nesting limit here -- it asks the platform whether the C
 * stack is nearly gone and throws "Maximum call stack size reached." when it is.
 * PHL walks the same tree on the same C stack, so it needs a bound; this one is
 * far above any query string anyone builds and reports php's own error.
 */
#define HTTP_QUERY_MAX_DEPTH 512

static int HttpQueryIsAncestor(const http_query_frame *pFrame,const void *pWalked)
{
	while( pFrame ){
		if( pFrame->pWalked == pWalked ){
			return 1;
		}
		pFrame = pFrame->pParent;
	}
	return 0;
}
static void HttpQueryEncodeTo(SyBlob *pOut,int bRaw,const char *zIn,sxu32 nByte)
{
	if( nByte < 1 ){
		return;
	}
	if( bRaw ){
		SyUriEncodeRaw(zIn,nByte,UriBlobConsumer,pOut);
	}else{
		SyUriEncode(zIn,nByte,UriBlobConsumer,pOut);
	}
}
static int HttpQueryWalk(http_query_state *p,ph7_value *pData,
	const char *zNumPrefix,sxu32 nNumPrefix,
	const char *zKeyPrefix,sxu32 nKeyPrefix,
	const http_query_frame *pParent);

/*
 * php_url_encode_scalar(): one "<key_prefix><key>[%5D]=<value>" leaf, preceded
 * by the separator once anything has been written.
 */
static void HttpQueryScalar(http_query_state *p,
	int bIntKey,sxi64 iKey,const char *zKey,sxu32 nKey,
	ph7_value *pVal,
	const char *zNumPrefix,sxu32 nNumPrefix,
	const char *zKeyPrefix,sxu32 nKeyPrefix)
{
	if( SyBlobLength(p->pOut) > 0 ){
		SyBlobAppend(p->pOut,p->zSep,p->nSep);
	}
	if( nKeyPrefix > 0 ){
		SyBlobAppend(p->pOut,zKeyPrefix,nKeyPrefix);
	}
	if( bIntKey ){
		/* The numeric prefix is appended RAW -- php never url-encodes it, which
		 * is why http_build_query([1,2], "a b") answers "a b0=1&a b1=2". The
		 * chunk encoded it and answered "a+b0=1". */
		if( nNumPrefix > 0 ){
			SyBlobAppend(p->pOut,zNumPrefix,nNumPrefix);
		}
		SyBlobFormat(p->pOut,"%qd",iKey);
	}else{
		HttpQueryEncodeTo(p->pOut,p->bRaw,zKey,nKey);
	}
	if( nKeyPrefix > 0 ){
		SyBlobAppend(p->pOut,"%5D",sizeof("%5D")-1);
	}
	SyBlobAppend(p->pOut,"=",sizeof(char));
	if( ph7_value_is_bool(pVal) ){
		/* php writes the digit itself: to_string() would give "" for false. */
		SyBlobAppend(p->pOut,ph7_value_to_bool(pVal) ? "1" : "0",sizeof(char));
	}else{
		int nVal;
		const char *zVal = ph7_value_to_string(pVal,&nVal);
		HttpQueryEncodeTo(p->pOut,p->bRaw,zVal,(sxu32)nVal);
	}
}
/*
 * Build the key prefix a nested container's members carry: php closes the
 * PREVIOUS bracket and opens the next one in the same step, so a second level
 * appends "%5D%5B" where the first opened with "%5B".
 */
static void HttpQueryNestPrefix(http_query_state *p,SyBlob *pPrefix,
	int bIntKey,sxi64 iKey,const char *zKey,sxu32 nKey,
	const char *zNumPrefix,sxu32 nNumPrefix,
	const char *zKeyPrefix,sxu32 nKeyPrefix)
{
	if( nKeyPrefix > 0 ){
		SyBlobAppend(pPrefix,zKeyPrefix,nKeyPrefix);
	}else if( bIntKey && nNumPrefix > 0 ){
		SyBlobAppend(pPrefix,zNumPrefix,nNumPrefix);
	}
	if( bIntKey ){
		SyBlobFormat(pPrefix,"%qd",iKey);
	}else{
		HttpQueryEncodeTo(pPrefix,p->bRaw,zKey,nKey);
	}
	SyBlobAppend(pPrefix,nKeyPrefix > 0 ? "%5D%5B" : "%5B",
		nKeyPrefix > 0 ? sizeof("%5D%5B")-1 : sizeof("%5B")-1);
}
/*
 * One (key, value) pair, whichever container it came from. php skips NULL and
 * RESOURCE outright, descends into an array or a non-enum object, and treats
 * everything else -- a backed enum case included -- as a scalar.
 */
static void HttpQueryPair(http_query_state *p,
	int bIntKey,sxi64 iKey,const char *zKey,sxu32 nKey,
	ph7_value *pVal,
	const char *zNumPrefix,sxu32 nNumPrefix,
	const char *zKeyPrefix,sxu32 nKeyPrefix,
	const http_query_frame *pParent)
{
	int bDescend;
	if( p->rc != PH7_OK ){
		return;
	}
	if( ph7_value_is_null(pVal) || ph7_value_is_resource(pVal) ){
		return;
	}
	bDescend = ph7_value_is_array(pVal);
	if( ph7_value_is_object(pVal) ){
		ph7_class_instance *pInst = (ph7_class_instance *)pVal->x.pOther;
		if( (pInst->pClass->iFlags & PH7_CLASS_ENUM) == 0 ){
			bDescend = 1;
		}else{
			/* php compares an enum case by its BACKING value here; the chunk
			 * descended into it and emitted its name/value properties. */
			ph7_value *pBacking = PH7_EnumCaseBackingValueOf(pInst);
			if( pBacking == 0 ){
				p->rc = PH7_VmThrowException(p->pCtx,"ValueError",
					"Unbacked enum %z cannot be converted to a string",
					&pInst->pClass->sDisp);
				return;
			}
			HttpQueryScalar(p,bIntKey,iKey,zKey,nKey,pBacking,
				zNumPrefix,nNumPrefix,zKeyPrefix,nKeyPrefix);
			return;
		}
	}
	if( bDescend ){
		SyBlob sPrefix;
		SyBlobInit(&sPrefix,&p->pCtx->pVm->sAllocator);
		HttpQueryNestPrefix(p,&sPrefix,bIntKey,iKey,zKey,nKey,
			zNumPrefix,nNumPrefix,zKeyPrefix,nKeyPrefix);
		/* php passes no numeric prefix down: it only ever prefixes a TOP-LEVEL
		 * integer key. */
		HttpQueryWalk(p,pVal,0,0,
			(const char *)SyBlobData(&sPrefix),SyBlobLength(&sPrefix),pParent);
		SyBlobRelease(&sPrefix);
		return;
	}
	HttpQueryScalar(p,bIntKey,iKey,zKey,nKey,pVal,
		zNumPrefix,nNumPrefix,zKeyPrefix,nKeyPrefix);
}
/* Every visible, non-static, materialized property of an instance, in
 * declaration order. php asks the CALLER's scope, so http_build_query($this)
 * from inside the class sees its private members -- the chunk reached them
 * through a global-scope get_object_vars() and never did. */
static void HttpQueryWalkObject(http_query_state *p,ph7_class_instance *pThis,
	const char *zKeyPrefix,sxu32 nKeyPrefix,const http_query_frame *pFrame)
{
	SyHashEntry *pEntry;
	ph7_value sValue;
	PH7_MemObjInit(pThis->pVm,&sValue);
	SyHashResetLoopCursor(&pThis->hAttr);
	while( p->rc == PH7_OK && (pEntry = SyHashGetNextEntry(&pThis->hAttr)) != 0 ){
		VmClassAttr *pAttr = (VmClassAttr *)pEntry->pUserData;
		SyString *pName = &pAttr->pAttr->sName;
		ph7_value *pValue;
		if( PH7_ATTR_UNPRESENTED(pAttr) ){
			continue;
		}
		if( pAttr->pAttr->iFlags & PH7_CLASS_ATTR_HOOK_VIRTUAL ){
			/* A virtual hooked property has no backing store, and php reads the
			 * raw property table here rather than dispatching the get hook. */
			continue;
		}
		if( !PH7_VmClassMemberAccess(pThis->pVm,pThis->pClass,pName,
				pAttr->pAttr->iProtection,FALSE) ){
			continue;
		}
		pValue = PH7_ClassInstanceExtractAttrValue(pThis,pAttr);
		if( pValue == 0 ){
			continue;
		}
		PH7_MemObjLoad(pValue,&sValue);
		HttpQueryPair(p,0,0,SyStringData(pName),SyStringLength(pName),&sValue,
			0,0,zKeyPrefix,nKeyPrefix,pFrame);
		PH7_MemObjRelease(&sValue);
	}
	PH7_MemObjRelease(&sValue);
}
/* php_url_encode_hash_ex() over one array or object. */
static int HttpQueryWalk(http_query_state *p,ph7_value *pData,
	const char *zNumPrefix,sxu32 nNumPrefix,
	const char *zKeyPrefix,sxu32 nKeyPrefix,
	const http_query_frame *pParent)
{
	http_query_frame sFrame;
	const void *pWalked = pData->x.pOther;
	if( HttpQueryIsAncestor(pParent,pWalked) ){
		return PH7_OK;
	}
	if( p->nDepth >= HTTP_QUERY_MAX_DEPTH ){
		p->rc = PH7_VmThrowException(p->pCtx,"Error","Maximum call stack size reached.");
		return p->rc;
	}
	sFrame.pWalked = pWalked;
	sFrame.pParent = pParent;
	p->nDepth++;
	if( ph7_value_is_object(pData) ){
		HttpQueryWalkObject(p,(ph7_class_instance *)pWalked,zKeyPrefix,nKeyPrefix,&sFrame);
	}else{
		ph7_hashmap *pMap = (ph7_hashmap *)pWalked;
		ph7_hashmap_node *pNode = PH7_HashmapFirst(pMap);
		ph7_value sValue;
		sxu32 n = pMap->nEntry;
		PH7_MemObjInit(pMap->pVm,&sValue);
		/* Insertion order runs pFirst then the pPrev chain (MACRO_LD_PUSH links
		 * a new node in through pNext, so pNext is the OLDER neighbour). */
		while( n > 0 && p->rc == PH7_OK ){
			int bIntKey = (pNode->iType == HASHMAP_INT_NODE);
			PH7_HashmapExtractNodeValue(pNode,&sValue,FALSE);
			HttpQueryPair(p,bIntKey,bIntKey ? pNode->xKey.iKey : 0,
				bIntKey ? 0 : (const char *)SyBlobData(&pNode->xKey.sKey),
				bIntKey ? 0 : SyBlobLength(&pNode->xKey.sKey),
				&sValue,zNumPrefix,nNumPrefix,zKeyPrefix,nKeyPrefix,&sFrame);
			PH7_MemObjRelease(&sValue);
			pNode = pNode->pPrev;
			n--;
		}
		PH7_MemObjRelease(&sValue);
	}
	p->nDepth--;
	return p->rc;
}
/*
 * string http_build_query(object|array $data, string $numeric_prefix = "",
 *                         ?string $arg_separator = null,
 *                         int $encoding_type = PHP_QUERY_RFC1738)
 *  Generate a URL-encoded query string from an array or an object.
 */
PH7_PRIVATE int PH7_builtin_http_build_query(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	http_query_state sState;
	SyBlob sOut;
	char zName[64];
	const char *zNumPrefix = 0,*zSep = "&";
	int nNumPrefix = 0,nSep = 1;
	if( nArg < 1 ){
		/* Arity is enforced from aBuiltinSig[] before the call. */
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	/* php DECLARES `object|array $data` and REPORTS "must be of type array" --
	 * the shared ZPP screen leaves a union arm holding `array` alone for exactly
	 * this reason, so the wording is the builtin's own. */
	if( !ph7_value_is_array(apArg[0]) && !ph7_value_is_object(apArg[0]) ){
		return PH7_VmThrowException(pCtx,"TypeError",
			"http_build_query(): Argument #1 ($data) must be of type array, %s given",
			VmValueGivenName(apArg[0],zName,sizeof(zName)));
	}
	if( ph7_value_is_object(apArg[0]) ){
		ph7_class_instance *pInst = (ph7_class_instance *)apArg[0]->x.pOther;
		if( pInst->pClass->iFlags & PH7_CLASS_ENUM ){
			return PH7_VmThrowException(pCtx,"TypeError",
				"http_build_query(): Argument #1 ($data) must not be an enum, %z given",
				&pInst->pClass->sDisp);
		}
	}
	if( nArg > 1 ){
		zNumPrefix = ph7_value_to_string(apArg[1],&nNumPrefix);
	}
	if( nArg > 2 && !ph7_value_is_null(apArg[2]) ){
		zSep = ph7_value_to_string(apArg[2],&nSep);
	}
	sState.pCtx = pCtx;
	sState.zSep = zSep;
	sState.nSep = (sxu32)nSep;
	sState.bRaw = (nArg > 3) && (ph7_value_to_int(apArg[3]) == 2 /* PHP_QUERY_RFC3986 */);
	sState.nDepth = 0;
	sState.rc = PH7_OK;
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	sState.pOut = &sOut;
	HttpQueryWalk(&sState,apArg[0],zNumPrefix,(sxu32)nNumPrefix,0,0,0);
	if( sState.rc == PH7_OK ){
		ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	}
	SyBlobRelease(&sOut);
	return sState.rc;
}
/*
 * string urldecode(string $str)
 *  Decodes any %## encoding in the given string.
 *  Plus symbols ('+') are decoded to a space character.
 * string rawurldecode(string $str)
 *  The same, except that '+' is NOT a space: RFC 3986 has no plus convention, so
 *  php leaves it alone. rawurldecode() used to be registered as an ALIAS of
 *  urldecode(), which turned every literal '+' into a space.
 * Parameter
 *  $data
 *    Input string.
 * Return
 *  Decoded URL or FALSE on failure.
 */
static int UrlDecodeCommon(ph7_context *pCtx,int nArg,ph7_value **apArg,int bPlus)
{
	const char *zIn;
	int nLen;
	if( nArg < 1 ){
		/* Missing arguments,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* Extract the input string */
	zIn = ph7_value_to_string(apArg[0],&nLen);
	if( nLen < 1 ){
		/* php returns an empty string for empty input, not FALSE */
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	/* Perform the URL decoding */
	SyUriDecode(zIn,(sxu32)nLen,Consumer,pCtx,bPlus);
	return PH7_OK;
}
PH7_PRIVATE int PH7_builtin_urldecode(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return UrlDecodeCommon(pCtx,nArg,apArg,TRUE);
}
PH7_PRIVATE int PH7_builtin_rawurldecode(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return UrlDecodeCommon(pCtx,nArg,apArg,FALSE);
}
#endif /* PH7_NEED_BUILTIN_REG */
