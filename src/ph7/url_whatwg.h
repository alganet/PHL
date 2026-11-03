/*
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
/*
 * A WHATWG URL Standard parser (https://url.spec.whatwg.org/), written from the
 * standard: the basic URL parser with its state override (the setters), the host
 * parser (domain, IPv4, IPv6, opaque), and the serializers. Self-contained -- it
 * allocates through the callbacks the caller hands it -- so the engine and a test
 * harness drive the same code.
 */
#ifndef PHL_URL_WHATWG_H
#define PHL_URL_WHATWG_H
#include <stddef.h>

typedef struct UwAlloc UwAlloc;
struct UwAlloc
{
	void *(*xRealloc)(void *pUser,void *pOld,size_t nNew); /* nNew 0 frees */
	void *pUser;
};
typedef struct UwBuf UwBuf;
struct UwBuf
{
	char *z;
	int n;
	int nCap;
};
/* url's host */
#define UW_HOST_NULL    0
#define UW_HOST_DOMAIN  1   /* zHost: the ASCII domain */
#define UW_HOST_IPV4    2   /* nIpv4 */
#define UW_HOST_IPV6    3   /* aIpv6 */
#define UW_HOST_OPAQUE  4   /* zHost */
#define UW_HOST_EMPTY   5   /* the empty host */
typedef struct UwUrl UwUrl;
struct UwUrl
{
	UwBuf sScheme;
	UwBuf sUser;
	UwBuf sPass;
	int iHostType;
	UwBuf sHost;
	unsigned int nIpv4;
	unsigned short aIpv6[8];
	int iPort;              /* -1: null */
	int bOpaquePath;        /* the path is one opaque string, in aSeg[0] */
	UwBuf *aSeg;            /* path segments */
	int nSeg;
	int nSegCap;
	int bQuery;
	UwBuf sQuery;
	int bFragment;
	UwBuf sFragment;
};
/* validation errors, by php's Uri\WhatWg\UrlValidationErrorType case order */
#define UW_ERR_DOMAIN_TO_ASCII                 0
#define UW_ERR_DOMAIN_TO_UNICODE               1
#define UW_ERR_DOMAIN_INVALID_CODE_POINT       2
#define UW_ERR_HOST_INVALID_CODE_POINT         3
#define UW_ERR_IPV4_EMPTY_PART                 4
#define UW_ERR_IPV4_TOO_MANY_PARTS             5
#define UW_ERR_IPV4_NON_NUMERIC_PART           6
#define UW_ERR_IPV4_NON_DECIMAL_PART           7
#define UW_ERR_IPV4_OUT_OF_RANGE_PART          8
#define UW_ERR_IPV6_UNCLOSED                   9
#define UW_ERR_IPV6_INVALID_COMPRESSION        10
#define UW_ERR_IPV6_TOO_MANY_PIECES            11
#define UW_ERR_IPV6_MULTIPLE_COMPRESSION       12
#define UW_ERR_IPV6_INVALID_CODE_POINT         13
#define UW_ERR_IPV6_TOO_FEW_PIECES             14
#define UW_ERR_IPV4_IN_IPV6_TOO_MANY_PIECES    15
#define UW_ERR_IPV4_IN_IPV6_INVALID_CODE_POINT 16
#define UW_ERR_IPV4_IN_IPV6_OUT_OF_RANGE_PART  17
#define UW_ERR_IPV4_IN_IPV6_TOO_FEW_PARTS      18
#define UW_ERR_INVALID_URL_UNIT                19
#define UW_ERR_SPECIAL_SCHEME_MISSING_SOLIDUS  20
#define UW_ERR_MISSING_SCHEME_NON_RELATIVE_URL 21
#define UW_ERR_INVALID_REVERSE_SOLIDUS         22
#define UW_ERR_INVALID_CREDENTIALS             23
#define UW_ERR_HOST_MISSING                    24
#define UW_ERR_PORT_OUT_OF_RANGE               25
#define UW_ERR_PORT_INVALID                    26
#define UW_ERR_FILE_INVALID_WINDOWS_DRIVE_LETTER      27
#define UW_ERR_FILE_INVALID_WINDOWS_DRIVE_LETTER_HOST 28
typedef struct UwError UwError;
struct UwError
{
	int iType;
	int bFailure;
	int iCtxStart;   /* the context: the input from here ... */
	int iCtxEnd;     /* ... to here (offsets into the ORIGINAL input) */
	char *zCtx;      /* ...unless it is text of its own (a host's), owned here */
	int nCtx;
};
typedef struct UwErrors UwErrors;
struct UwErrors
{
	UwError *a;
	int n;
	int nCap;
};
/* state overrides (the setters) */
#define UW_STATE_NONE             0
#define UW_STATE_SCHEME_START     1
#define UW_STATE_AUTHORITY        2
#define UW_STATE_HOST             3
#define UW_STATE_HOSTNAME         4
#define UW_STATE_PORT             5
#define UW_STATE_PATH_START       6
#define UW_STATE_QUERY            7
#define UW_STATE_FRAGMENT         8
/* results */
#define UW_OK        0
#define UW_FAILURE   1
#define UW_NOMEM     2
#define UW_UNCHANGED 3   /* a state override that returned without changing url */

void UwUrlInit(UwUrl *pUrl);
void UwUrlRelease(const UwAlloc *pA,UwUrl *pUrl);
int UwUrlCopy(const UwAlloc *pA,UwUrl *pTo,const UwUrl *pFrom);
/* Parse zIn (against pBase if non-0) into pUrl, or with iOverride into an existing pUrl. */
int UwParse(const UwAlloc *pA,const char *zIn,int nIn,const UwUrl *pBase,UwUrl *pUrl,
	int iOverride,UwErrors *pErr);
/* Serialize: bUnicode 0 for the ASCII form, 1 for the Unicode host form. bNoFragment drops it. */
int UwSerialize(const UwAlloc *pA,const UwUrl *pUrl,int bUnicode,int bNoFragment,UwBuf *pOut);
int UwSerializeHost(const UwAlloc *pA,const UwUrl *pUrl,int bUnicode,UwBuf *pOut);
int UwSerializePath(const UwAlloc *pA,const UwUrl *pUrl,UwBuf *pOut);
int UwIsSpecial(const UwUrl *pUrl);
int UwDefaultPort(const char *zScheme,int nScheme);
/* the setters php's withers are (URL API setters, over a copy) */
int UwSetScheme(const UwAlloc *pA,UwUrl *pUrl,const char *z,int n,UwErrors *pErr);
int UwSetUsername(const UwAlloc *pA,UwUrl *pUrl,const char *z,int n);
int UwSetPassword(const UwAlloc *pA,UwUrl *pUrl,const char *z,int n);
int UwSetHost(const UwAlloc *pA,UwUrl *pUrl,const char *z,int n,UwErrors *pErr);
int UwSetHostname(const UwAlloc *pA,UwUrl *pUrl,const char *z,int n,UwErrors *pErr);
int UwSetPort(const UwAlloc *pA,UwUrl *pUrl,const char *z,int n,UwErrors *pErr);
int UwSetPath(const UwAlloc *pA,UwUrl *pUrl,const char *z,int n,UwErrors *pErr);
int UwSetQuery(const UwAlloc *pA,UwUrl *pUrl,const char *z,int n,UwErrors *pErr);
int UwSetFragment(const UwAlloc *pA,UwUrl *pUrl,const char *z,int n,UwErrors *pErr);
void UwBufRelease(const UwAlloc *pA,UwBuf *pBuf);
void UwErrorsRelease(const UwAlloc *pA,UwErrors *pErr);
/* domain to ASCII / to Unicode (UTS #46), in url_whatwg_idna.c */
/* bKeepCase: php's lexbor skips the ASCII lowercasing for a host that had any
 * percent-encoding and decodes to plain ASCII */
int UwDomainToAscii(const UwAlloc *pA,const char *z,int n,int bBeStrict,int bKeepCase,UwBuf *pOut,int *piErr);
int UwDomainToUnicode(const UwAlloc *pA,const char *z,int n,UwBuf *pOut);
#endif
