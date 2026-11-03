/*
 * SPDX-FileCopyrightText: 2007, 2018 Weijia Song <songweijia@gmail.com>
 * SPDX-FileCopyrightText: 2007, 2018, 2025 Sebastian Pipping <sebastian@pipping.org>
 * SPDX-FileCopyrightText: 2025 Máté Kocsis <kocsismate@php.net>
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * uriparser - RFC 3986 URI parsing library
 *
 * Copyright (C) 2007, 2018, Weijia Song <songweijia@gmail.com>
 * Copyright (C) 2007, 2018, 2025, Sebastian Pipping <sebastian@pipping.org>
 * Copyright (C) 2025, Máté Kocsis <kocsismate@php.net>
 * All rights reserved.
 *
 * Redistribution and use in source  and binary forms, with or without
 * modification, are permitted provided  that the following conditions
 * are met:
 *
 *     1. Redistributions  of  source  code   must  retain  the  above
 *        copyright notice, this list  of conditions and the following
 *        disclaimer.
 *
 *     2. Redistributions  in binary  form  must  reproduce the  above
 *        copyright notice, this list  of conditions and the following
 *        disclaimer  in  the  documentation  and/or  other  materials
 *        provided with the distribution.
 *
 *     3. Neither the  name of the  copyright holder nor the  names of
 *        its contributors may be used  to endorse or promote products
 *        derived from  this software  without specific  prior written
 *        permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND  ANY EXPRESS OR IMPLIED WARRANTIES,  INCLUDING, BUT NOT
 * LIMITED TO,  THE IMPLIED WARRANTIES OF  MERCHANTABILITY AND FITNESS
 * FOR  A  PARTICULAR  PURPOSE  ARE  DISCLAIMED.  IN  NO  EVENT  SHALL
 * THE  COPYRIGHT HOLDER  OR CONTRIBUTORS  BE LIABLE  FOR ANY  DIRECT,
 * INDIRECT, INCIDENTAL, SPECIAL,  EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO,  PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA,  OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
 * STRICT  LIABILITY,  OR  TORT (INCLUDING  NEGLIGENCE  OR  OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED
 * OF THE POSSIBILITY OF SUCH DAMAGE.
 */
/*
 * uriparser 1.0.2 -- the RFC 3986 library php 8.5 bundles behind Uri\Rfc3986\Uri --
 * reduced to its public declarations for the char (ANSI) pass: UriBase.h, Uri.h and
 * UriIp4.h, amalgamated with the URI_FUNC/URI_TYPE/URI_CHAR templating resolved
 * (uriFooA, UriFooA, char). uri_rfc3986.c is the library itself, built the same way.
 * The logic is uriparser's, unchanged: php's answers are this library's answers, so
 * the port reproduces it rather than re-deriving RFC 3986.
 */
#ifndef PHL_URI_RFC3986_H
#define PHL_URI_RFC3986_H
/* ---- UriBase.h ---- */
/**
 * @file UriBase.h
 * Holds definitions independent of the encoding pass.
 */

#  define URI_BASE_H 1

/* Version helper macro */
#  define URI_ANSI_TO_UNICODE_HELPER(x) L##x
#  define URI_ANSI_TO_UNICODE(x) URI_ANSI_TO_UNICODE_HELPER(x)

/* Version */
#  define URI_VER_MAJOR 1
#  define URI_VER_MINOR 0
#  define URI_VER_RELEASE 2
#  define URI_VER_SUFFIX_ANSI ""
#  define URI_VER_SUFFIX_UNICODE URI_ANSI_TO_UNICODE(URI_VER_SUFFIX_ANSI)

/* More version helper macros */
#  define URI_INT_TO_ANSI_HELPER(x) #x
#  define URI_INT_TO_ANSI(x) URI_INT_TO_ANSI_HELPER(x)

#  define URI_INT_TO_UNICODE_HELPER(x) URI_ANSI_TO_UNICODE(#x)
#  define URI_INT_TO_UNICODE(x) URI_INT_TO_UNICODE_HELPER(x)

#  define URI_VER_ANSI_HELPER(ma, mi, r, s)  URI_INT_TO_ANSI(ma) "." URI_INT_TO_ANSI(mi) "." URI_INT_TO_ANSI(r) s

#  define URI_VER_UNICODE_HELPER(ma, mi, r, s)  URI_INT_TO_UNICODE(ma) L"." URI_INT_TO_UNICODE(mi) L"." URI_INT_TO_UNICODE(r) s

/* Full version strings */
#  define URI_VER_ANSI  URI_VER_ANSI_HELPER(URI_VER_MAJOR, URI_VER_MINOR, URI_VER_RELEASE,  URI_VER_SUFFIX_ANSI)
#  define URI_VER_UNICODE  URI_VER_UNICODE_HELPER(URI_VER_MAJOR, URI_VER_MINOR, URI_VER_RELEASE,  URI_VER_SUFFIX_UNICODE)

/* Unused parameter macro */
#  ifdef __GNUC__
#    define URI_UNUSED(x) unused_##x __attribute__((unused))
#  else
#    define URI_UNUSED(x) x
#  endif

/* Import/export decorator */
#  if defined(_MSC_VER)
#      define URI_PUBLIC
#  else
#      define URI_PUBLIC
#  endif

typedef int UriBool; /**< Boolean type */

#  define URI_TRUE 1
#  define URI_FALSE 0

/* Shared errors */
#  define URI_SUCCESS 0
#  define URI_ERROR_SYNTAX 1 /* Parsed text violates expected format */
#  define URI_ERROR_NULL  2 /* One of the params passed was NULL although it mustn't be  */
#  define URI_ERROR_MALLOC 3 /* Requested memory could not be allocated */
#  define URI_ERROR_OUTPUT_TOO_LARGE  4 /* Some output is to large for the receiving buffer */
#  define URI_ERROR_NOT_IMPLEMENTED 8 /* The called function is not implemented yet */
#  define URI_ERROR_RANGE_INVALID 9 /* The parameters passed contained invalid ranges */
#  define URI_ERROR_MEMORY_MANAGER_INCOMPLETE  10 /* [>=0.9.0] The UriMemoryManager passed does not implement all needed  functions */

/* Errors specific to ToString */
#  define URI_ERROR_TOSTRING_TOO_LONG  URI_ERROR_OUTPUT_TOO_LARGE /* Deprecated, test for URI_ERROR_OUTPUT_TOO_LARGE  instead */

/* Errors specific to AddBaseUri */
#  define URI_ERROR_ADDBASE_REL_BASE 5 /* Given base is not absolute */

/* Errors specific to RemoveBaseUri */
#  define URI_ERROR_REMOVEBASE_REL_BASE 6 /* Given base is not absolute */
#  define URI_ERROR_REMOVEBASE_REL_SOURCE 7 /* Given base is not absolute */

/* Error specific to uriTestMemoryManager */
#  define URI_ERROR_MEMORY_MANAGER_FAULTY  11 /* [>=0.9.0] The UriMemoryManager given did not pass the test suite */

/* Error specific to uriSetUserInfo */
#  define URI_ERROR_SETUSERINFO_HOST_NOT_SET  12 /* [>=0.9.9] The %URI given does not have the host set */

/* Error specific to uriSetPort */
#  define URI_ERROR_SETPORT_HOST_NOT_SET  13 /* [>=0.9.9] The %URI given does not have the host set */

/* Error specific to uriSetHost* */
#  define URI_ERROR_SETHOST_USERINFO_SET  14 /* [>=0.9.9] The %URI given does have user info set */
#  define URI_ERROR_SETHOST_PORT_SET  15 /* [>=0.9.9] The %URI given does have a port set */

#    include <stdio.h> /* For NULL, snprintf */
#    include <ctype.h> /* For wchar_t */
#    include <string.h> /* For strlen, memset, memcpy */
#    include <stdlib.h> /* For malloc */

/**
 * Holds an IPv4 address.
 */
typedef struct UriIp4Struct {
    unsigned char data[4]; /**< Each octet in one byte */
} UriIp4; /**< @copydoc UriIp4Struct */

/**
 * Holds an IPv6 address.
 */
typedef struct UriIp6Struct {
    unsigned char data[16]; /**< Each quad in two bytes */
} UriIp6; /**< @copydoc UriIp6Struct */

struct UriMemoryManagerStruct; /* forward declaration to break loop */

/**
 * Function signature that custom malloc(3) functions must conform to
 *
 * @since 0.9.0
 */
typedef void * (*UriFuncMalloc)(struct UriMemoryManagerStruct *, size_t);

/**
 * Function signature that custom calloc(3) functions must conform to
 *
 * @since 0.9.0
 */
typedef void * (*UriFuncCalloc)(struct UriMemoryManagerStruct *, size_t, size_t);

/**
 * Function signature that custom realloc(3) functions must conform to
 *
 * @since 0.9.0
 */
typedef void * (*UriFuncRealloc)(struct UriMemoryManagerStruct *, void *, size_t);

/**
 * Function signature that custom reallocarray(3) functions must conform to
 *
 * @since 0.9.0
 */
typedef void * (*UriFuncReallocarray)(struct UriMemoryManagerStruct *, void *, size_t,
                                      size_t);

/**
 * Function signature that custom free(3) functions must conform to
 *
 * @since 0.9.0
 */
typedef void (*UriFuncFree)(struct UriMemoryManagerStruct *, void *);

/**
 * Class-like interface of custom memory managers
 *
 * @see uriCompleteMemoryManager
 * @see uriEmulateCalloc
 * @see uriEmulateReallocarray
 * @see uriTestMemoryManager
 * @since 0.9.0
 */
typedef struct UriMemoryManagerStruct {
    UriFuncMalloc malloc; /**< Pointer to custom malloc(3) */
    UriFuncCalloc calloc; /**< Pointer to custom calloc(3); to emulate using malloc and
                             memset see uriEmulateCalloc */
    UriFuncRealloc realloc; /**< Pointer to custom realloc(3) */
    UriFuncReallocarray reallocarray; /**< Pointer to custom reallocarray(3); to emulate
                                         using realloc see uriEmulateReallocarray */
    UriFuncFree free; /**< Pointer to custom free(3) */
    void *
        userData; /**< Pointer to data that the other function members need access to */
} UriMemoryManager; /**< @copydoc UriMemoryManagerStruct */

/**
 * Specifies a line break conversion mode.
 */
typedef enum UriBreakConversionEnum {
    URI_BR_TO_LF, /**< Convert to Unix line breaks ("\\x0a") */
    URI_BR_TO_CRLF, /**< Convert to Windows line breaks ("\\x0d\\x0a") */
    URI_BR_TO_CR, /**< Convert to Macintosh line breaks ("\\x0d") */
    URI_BR_TO_UNIX = URI_BR_TO_LF, /**< @copydoc UriBreakConversionEnum::URI_BR_TO_LF */
    URI_BR_TO_WINDOWS =
        URI_BR_TO_CRLF, /**< @copydoc UriBreakConversionEnum::URI_BR_TO_CRLF */
    URI_BR_TO_MAC = URI_BR_TO_CR, /**< @copydoc UriBreakConversionEnum::URI_BR_TO_CR */
    URI_BR_DONT_TOUCH /**< Copy line breaks unmodified */
} UriBreakConversion; /**< @copydoc UriBreakConversionEnum */

/**
 * Specifies which component of a %URI has to be normalized.
 */
typedef enum UriNormalizationMaskEnum {
    URI_NORMALIZED = 0, /**< Do not normalize anything */
    URI_NORMALIZE_SCHEME = 1 << 0, /**< Normalize scheme (fix uppercase letters) */
    URI_NORMALIZE_USER_INFO =
        1 << 1, /**< Normalize user info (fix uppercase percent-encodings) */
    URI_NORMALIZE_HOST = 1 << 2, /**< Normalize host (fix uppercase letters) */
    URI_NORMALIZE_PATH = 1 << 3, /**< Normalize path (fix uppercase percent-encodings and
                                    redundant dot segments) */
    URI_NORMALIZE_QUERY =
        1 << 4, /**< Normalize query (fix uppercase percent-encodings) */
    URI_NORMALIZE_FRAGMENT =
        1 << 5, /**< Normalize fragment (fix uppercase percent-encodings) */
    URI_NORMALIZE_PORT = 1 << 6 /**< Normalize port (drop leading zeros) @since 0.9.9 */
} UriNormalizationMask; /**< @copydoc UriNormalizationMaskEnum */

/**
 * Specifies how to resolve %URI references.
 */
typedef enum UriResolutionOptionsEnum {
    URI_RESOLVE_STRICTLY = 0, /**< Full RFC conformance */
    URI_RESOLVE_IDENTICAL_SCHEME_COMPAT =
        1 << 0 /**< Treat %URI to resolve with identical scheme as having no scheme */
} UriResolutionOptions; /**< @copydoc UriResolutionOptionsEnum */

/**
 * Wraps a memory manager backend that only provides <c>malloc(3)</c> and
 * <c>free(3)</c> to make a complete memory manager ready to be used.
 *
 * The core feature of this wrapper is that you don't need to implement
 * <c>realloc(3)</c> if you don't want to.  The wrapped memory manager uses
 * <c>backend-&gt;malloc</c>, <c>memcpy(3)</c>, and <c>backend-&gt;free</c> and
 * (at least) <c>sizeof(size_t)</c> extra bytes per allocation to emulate
 * fallback <c>realloc(3)</c> for you.
 *
 * <ul>
 * <li><c>memory-&gt;calloc</c> is <c>uriEmulateCalloc</c>.</li>
 * <li><c>memory-&gt;free</c> uses <c>backend-&gt;free</c>,
 *     and handles the size header.</li>
 * <li><c>memory-&gt;malloc</c> uses <c>backend-&gt;malloc</c>,
 *     and adds a size header.</li>
 * <li><c>memory-&gt;realloc</c> uses <c>memory-&gt;malloc</c>,
 *     <c>memcpy(3)</c> and <c>memory-&gt;free</c>,
 *     and reads the size header.</li>
 * <li><c>memory-&gt;reallocarray</c> is <c>uriEmulateReallocarray</c>.</li>
 * </ul>
 *
 * The internal workings behind <c>memory-&gt;free</c>, <c>memory-&gt;malloc</c>,
 * and <c>memory-&gt;realloc</c> may change, and the functions exposed by these
 * function pointers should be considered internal and not public API.
 *
 * @param memory   <b>OUT</b>: Where to write the wrapped memory manager to
 * @param backend  <b>IN</b>: Memory manager to use as a backend
 * @return         Error code or 0 on success
 *
 * @see uriEmulateCalloc
 * @see uriEmulateReallocarray
 * @see UriMemoryManager
 * @since 0.9.0
 */
URI_PUBLIC int uriCompleteMemoryManager(UriMemoryManager * memory,
                                        UriMemoryManager * backend);

/**
 * Offers emulation of calloc(3) based on memory-&gt;malloc and memset.
 * See "man 3 calloc" as well.
 *
 * @param memory  <b>IN</b>: Memory manager to use, should not be NULL
 * @param nmemb   <b>IN</b>: Number of elements to allocate
 * @param size    <b>IN</b>: Size in bytes per element
 * @return        Pointer to allocated memory or NULL
 *
 * @see uriCompleteMemoryManager
 * @see uriEmulateReallocarray
 * @see UriMemoryManager
 * @since 0.9.0
 */
URI_PUBLIC void * uriEmulateCalloc(UriMemoryManager * memory, size_t nmemb, size_t size);

/**
 * Offers emulation of reallocarray(3) based on memory-&gt;realloc.
 * See "man 3 reallocarray" as well.
 *
 * @param memory  <b>IN</b>: Memory manager to use, should not be NULL
 * @param ptr     <b>IN</b>: Pointer allocated using memory-&gt;malloc/... or NULL
 * @param nmemb   <b>IN</b>: Number of elements to allocate
 * @param size    <b>IN</b>: Size in bytes per element
 * @return        Pointer to allocated memory or NULL
 *
 * @see uriCompleteMemoryManager
 * @see uriEmulateCalloc
 * @see UriMemoryManager
 * @since 0.9.0
 */
URI_PUBLIC void * uriEmulateReallocarray(UriMemoryManager * memory, void * ptr,
                                         size_t nmemb, size_t size);

/**
 * Run multiple tests against a given memory manager.
 * For example, one test
 * 1. allocates a small amount of memory,
 * 2. writes some magic bytes to it,
 * 3. reallocates it,
 * 4. checks that previous values are still present,
 * 5. and frees that memory.
 *
 * It is recommended to compile with AddressSanitizer enabled
 * to take full advantage of <c>uriTestMemoryManager</c>.
 *
 * For backwards-compatibility, <c>uriTestMemoryManager</c>
 * does not challenge pointer alignment; please see
 * <c>uriTestMemoryManagerEx</c> for that feature.
 *
 * @param memory  <b>IN</b>: Memory manager to use, should not be NULL
 * @return        Error code or 0 on success
 *
 * @see uriEmulateCalloc
 * @see uriEmulateReallocarray
 * @see UriMemoryManager
 * @see uriTestMemoryManagerEx
 * @since 0.9.0
 */
URI_PUBLIC int uriTestMemoryManager(UriMemoryManager * memory);

/**
 * Run multiple tests against a given memory manager.
 * For example, one test
 * 1. allocates a small amount of memory,
 * 2. writes some magic bytes to it,
 * 3. reallocates it,
 * 4. checks that previous values are still present,
 * 5. and frees that memory.
 *
 * It is recommended to compile with both AddressSanitizer and
 * UndefinedBehaviorSanitizer enabled to take full advantage of
 * <c>uriTestMemoryManagerEx</c>. Note that environment variable
 * <c>UBSAN_OPTIONS</c> may need adjustment to make UndefinedBehaviorSanitizer
 * fatal (which by default it is not).
 *
 * @param memory              <b>IN</b>: Memory manager to use, should not be NULL
 * @param challengeAlignment  <b>IN</b>: Whether to challenge pointer alignment
 * @return                    Error code or 0 on success
 *
 * @see uriEmulateCalloc
 * @see uriEmulateReallocarray
 * @see UriMemoryManager
 * @see uriTestMemoryManager
 * @since 1.0.0
 */
URI_PUBLIC int uriTestMemoryManagerEx(UriMemoryManager * memory,
                                      UriBool challengeAlignment);


/* ---- Uri.h ---- */
/**
 * @file Uri.h
 * Holds the RFC 3986 %URI parser interface.
 * NOTE: This header includes itself twice.
 */

/* What encodings are enabled? */
#      define URI_H_ANSI 1



/**
 * Specifies a range of characters within a string.
 * The range includes all characters from <c>first</c>
 * to one before <c>afterLast</c>. So if both are
 * non-NULL the difference is the length of the text range.
 *
 * @see UriUriA
 * @see UriPathSegmentA
 * @see UriHostDataA
 * @since 0.3.0
 */
typedef struct UriTextRangeStructA {
    const char * first; /**< Pointer to first character */
    const char * afterLast; /**< Pointer to character after the last one still in */
} UriTextRangeA; /**< @copydoc UriTextRangeStructA */

/**
 * Represents a path segment within a %URI path.
 * More precisely it is a node in a linked
 * list of path segments.
 *
 * @see UriUriA
 * @since 0.3.0
 */
typedef struct UriPathSegmentStructA {
    UriTextRangeA text; /**< Path segment name */
    struct UriPathSegmentStructA * next; /**< Pointer to the next path segment in
                                                  the list, can be NULL if last already */

    void * reserved; /**< Reserved to the parser */
} UriPathSegmentA; /**< @copydoc UriPathSegmentStructA */

/**
 * Holds structured host information.
 * This is either a IPv4, IPv6, plain
 * text for IPvFuture or all zero for
 * a registered name.
 *
 * @see UriUriA
 * @since 0.3.0
 */
typedef struct UriHostDataStructA {
    UriIp4 * ip4; /**< IPv4 address */
    UriIp6 * ip6; /**< IPv6 address */
    UriTextRangeA
    ipFuture; /**< IPvFuture address
@note
With non-<c>NULL</c> members in UriUriStructA.hostData context,
this text range's pointers must be <em>identical</em> to those
of UriUriStructA.hostText at all times. */
} UriHostDataA; /**< @copydoc UriHostDataStructA */

/**
 * Represents an RFC 3986 %URI.
 * Missing components can be {NULL, NULL} ranges.
 *
 * @see uriFreeUriMembersA
 * @see uriFreeUriMembersMmA
 * @see UriParserStateA
 * @since 0.3.0
 */
typedef struct UriUriStructA {
    UriTextRangeA scheme; /**< Scheme (e.g. "http") */
    UriTextRangeA userInfo; /**< User info (e.g. "user:pass") */
    UriTextRangeA
    hostText; /**< Host text (set for all hosts, excluding square brackets) */
    UriHostDataA hostData; /**< Structured host type specific data */
    UriTextRangeA portText; /**< Port (e.g. "80") */
    UriPathSegmentA * pathHead; /**< Head of a linked list of path segments */
    UriPathSegmentA * pathTail; /**< Tail of the list behind pathHead */
    UriTextRangeA query; /**< Query without leading "?" */
    UriTextRangeA fragment; /**< Query without leading "#" */
    UriBool absolutePath; /**< Absolute path flag, distincting "a" and "/a"; always
                             <c>URI_FALSE</c> for URIs with host */
    UriBool owner; /**< Memory owner flag */

    void * reserved; /**< Reserved to the parser */
} UriUriA; /**< @copydoc UriUriStructA */

/**
 * Represents a state of the %URI parser.
 * Missing components can be NULL to reflect
 * a components absence.
 *
 * @see uriFreeUriMembersA
 * @see uriFreeUriMembersMmA
 * @since 0.3.0
 */
typedef struct UriParserStateStructA {
    UriUriA
    *uri; /**< Plug in the %URI structure to be filled while parsing here */
    int errorCode; /**< Code identifying the error which occurred */
    const char * errorPos; /**< Pointer to position in case of a syntax error */

    void * reserved; /**< Reserved to the parser */
} UriParserStateA; /**< @copydoc UriParserStateStructA */

/**
 * Represents a query element.
 * More precisely it is a node in a linked
 * list of query elements.
 *
 * @since 0.7.0
 */
typedef struct UriQueryListStructA {
    const char * key; /**< Key of the query element */
    const char * value; /**< Value of the query element, can be NULL */

    struct UriQueryListStructA * next; /**< Pointer to the next key/value pair in
                                                the list, can be NULL if last already */
} UriQueryListA; /**< @copydoc UriQueryListStructA */

/**
 * Checks if a URI has the host component set.
 *
 * @param uri <b>IN</b>: %URI to check
 * @return <c>URI_TRUE</c> when host is set, <c>URI_FALSE</c> otherwise
 *
 * @since 0.9.9
 */
URI_PUBLIC UriBool uriHasHostA(const UriUriA * uri);

/**
 * Converts an IPv6 text representation into 16 bytes.
 *
 * Uses default libc-based memory manager.
 *
 * @param output       <b>OUT</b>: Output destination, can be <c>NULL</c>
 * @param first        <b>IN</b>: First character of IPv6 text to parse
 * @param afterLast    <b>IN</b>: Position to stop parsing at
 * @return Error code or <c>URI_SUCCESS</c> on success
 *
 * @see uriParseIpFourAddressA
 * @see uriParseIpSixAddressMmA
 * @see uriIsWellFormedHostIp6A
 * @since 0.9.9
 */
URI_PUBLIC int uriParseIpSixAddressA(UriIp6 * output, const char * first,
                                           const char * afterLast);

/**
 * Converts an IPv6 text representation into 16 bytes.
 *
 * @param output       <b>OUT</b>: Output destination, can be <c>NULL</c>
 * @param first        <b>IN</b>: First character of IPv6 text to parse
 * @param afterLast    <b>IN</b>: Position to stop parsing at
 * @param memory       <b>IN</b>: Memory manager to use, <c>NULL</c> for default libc
 * @return Error code or <c>URI_SUCCESS</c> on success
 *
 * @see uriParseIpFourAddressA
 * @see uriParseIpSixAddressA
 * @see uriIsWellFormedHostIp6MmA
 * @since 0.9.9
 */
URI_PUBLIC int uriParseIpSixAddressMmA(UriIp6 * output, const char * first,
                                             const char * afterLast,
                                             UriMemoryManager * memory);

/**
 * Parses a RFC 3986 %URI.
 * Uses default libc-based memory manager.
 *
 * @param state       <b>INOUT</b>: Parser state with set output %URI, must not be NULL
 * @param first       <b>IN</b>: Pointer to the first character to parse, must not be NULL
 * @param afterLast   <b>IN</b>: Pointer to the character after the last to parse, must
 * not be NULL
 * @return            0 on success, error code otherwise
 *
 * @see uriParseUriA
 * @see uriParseSingleUriA
 * @see uriParseSingleUriExA
 * @see uriToStringA
 * @since 0.3.0
 * @deprecated Deprecated since 0.9.0, please migrate to uriParseSingleUriExA (with
 * "Single").
 */
URI_PUBLIC int uriParseUriExA(UriParserStateA * state, const char * first,
                                    const char * afterLast);

/**
 * Parses a RFC 3986 %URI.
 * Uses default libc-based memory manager.
 *
 * @param state   <b>INOUT</b>: Parser state with set output %URI, must not be NULL
 * @param text    <b>IN</b>: Text to parse, must not be NULL
 * @return        0 on success, error code otherwise
 *
 * @see uriParseUriExA
 * @see uriParseSingleUriA
 * @see uriParseSingleUriExA
 * @see uriToStringA
 * @since 0.3.0
 * @deprecated Deprecated since 0.9.0, please migrate to uriParseSingleUriA (with
 * "Single").
 */
URI_PUBLIC int uriParseUriA(UriParserStateA * state, const char * text);

/**
 * Parses a single RFC 3986 %URI.
 * Uses default libc-based memory manager.
 *
 * @param uri         <b>OUT</b>: Output %URI, must not be NULL
 * @param text        <b>IN</b>: Pointer to the first character to parse,
 *                               must not be NULL
 * @param errorPos    <b>OUT</b>: Pointer to a pointer to the first character
 *                                causing a syntax error, can be NULL;
 *                                only set when URI_ERROR_SYNTAX was returned
 * @return            0 on success, error code otherwise
 *
 * @see uriParseSingleUriExA
 * @see uriParseSingleUriExMmA
 * @see uriToStringA
 * @since 0.9.0
 */
URI_PUBLIC int uriParseSingleUriA(UriUriA * uri, const char * text,
                                        const char ** errorPos);

/**
 * Parses a single RFC 3986 %URI.
 * Uses default libc-based memory manager.
 *
 * @param uri         <b>OUT</b>: Output %URI, must not be NULL
 * @param first       <b>IN</b>: Pointer to the first character to parse,
 *                               must not be NULL
 * @param afterLast   <b>IN</b>: Pointer to the character after the last to
 *                               parse, can be NULL
 *                               (to use first + strlen(first))
 * @param errorPos    <b>OUT</b>: Pointer to a pointer to the first character
 *                                causing a syntax error, can be NULL;
 *                                only set when URI_ERROR_SYNTAX was returned
 * @return            0 on success, error code otherwise
 *
 * @see uriParseSingleUriA
 * @see uriParseSingleUriExMmA
 * @see uriToStringA
 * @since 0.9.0
 */
URI_PUBLIC int uriParseSingleUriExA(UriUriA * uri, const char * first,
                                          const char * afterLast,
                                          const char ** errorPos);

/**
 * Parses a single RFC 3986 %URI.
 *
 * @param uri         <b>OUT</b>: Output %URI, must not be NULL
 * @param first       <b>IN</b>: Pointer to the first character to parse,
 *                               must not be NULL
 * @param afterLast   <b>IN</b>: Pointer to the character after the last to
 *                               parse, can be NULL
 *                               (to use first + strlen(first))
 * @param errorPos    <b>OUT</b>: Pointer to a pointer to the first character
 *                                causing a syntax error, can be NULL;
 *                                only set when URI_ERROR_SYNTAX was returned
 * @param memory      <b>IN</b>: Memory manager to use, NULL for default libc
 * @return            0 on success, error code otherwise
 *
 * @see uriParseSingleUriA
 * @see uriParseSingleUriExA
 * @see uriToStringA
 * @since 0.9.0
 */
URI_PUBLIC int uriParseSingleUriExMmA(UriUriA * uri, const char * first,
                                            const char * afterLast,
                                            const char ** errorPos,
                                            UriMemoryManager * memory);

/**
 * Frees all memory associated with the members
 * of the %URI structure. Note that the structure
 * itself is not freed, only its members.
 * Uses default libc-based memory manager.
 *
 * @remarks
 * Calling on an all-zeros structure (e.g. through <c>memset</c> or <c>calloc</c>) is
 * safe.<br/> Calling on an uninitialized structure is <em>not</em> safe.
 *
 * @param uri   <b>INOUT</b>: %URI structure whose members should be freed
 *
 * @see uriFreeUriMembersMmA
 * @since 0.3.0
 */
URI_PUBLIC void uriFreeUriMembersA(UriUriA * uri);

/**
 * Frees all memory associated with the members
 * of the %URI structure. Note that the structure
 * itself is not freed, only its members.
 *
 * @remarks
 * Calling on an all-zeros structure (e.g. through <c>memset</c> or <c>calloc</c>) is
 * safe.<br/> Calling on an uninitialized structure is <em>not</em> safe.
 *
 * @param uri     <b>INOUT</b>: %URI structure whose members should be freed
 * @param memory  <b>IN</b>: Memory manager to use, NULL for default libc
 * @return        0 on success, error code otherwise
 *
 * @see uriFreeUriMembersA
 * @since 0.9.0
 */
URI_PUBLIC int uriFreeUriMembersMmA(UriUriA * uri, UriMemoryManager * memory);

/**
 * Percent-encodes all but unreserved characters from the input string and
 * writes the encoded version to the output string.
 *
 * NOTE: Be sure to allocate <b>3 times</b> the space of the input buffer for
 * the output buffer for <c>normalizeBreaks == URI_FALSE</c> and <b>6 times</b>
 * the space for <c>normalizeBreaks == URI_TRUE</c>
 * (since e.g. "\x0d" becomes "%0D%0A" in that case).
 *
 * NOTE: The implementation treats (both <c>char</c> and) <c>wchar_t</c> units
 * as code point integers, which works well for code points <c>U+0001</c> to <c>U+00ff</c>
 * in host-native endianness but nothing more;
 * in particular, using <c>uriEscapeExW</c> with arbitrary Unicode input will
 * not produce healthy results.
 * Passing UTF-8 input to <c>uriEscapeExA</c> may be useful in some scenarios.
 * Keep in mind that uriparser is about %URI (RFC 3986) not %IRI (RFC 3987).
 *
 * @param inFirst           <b>IN</b>: Pointer to first character of the input text
 * @param inAfterLast       <b>IN</b>: Pointer after the last character of the input text
 * @param out               <b>OUT</b>: Encoded text destination
 * @param spaceToPlus       <b>IN</b>: Whether to convert ' ' to '+' or not
 * @param normalizeBreaks   <b>IN</b>: Whether to convert CR and LF to CR-LF or not.
 * @return                  Position of terminator in output string
 *
 * @see uriEscapeA
 * @see uriUnescapeInPlaceExA
 * @since 0.5.2
 */
URI_PUBLIC char * uriEscapeExA(const char * inFirst,
                                         const char * inAfterLast, char * out,
                                         UriBool spaceToPlus, UriBool normalizeBreaks);

/**
 * Percent-encodes all but unreserved characters from the input string and
 * writes the encoded version to the output string.
 *
 * NOTE: Be sure to allocate <b>3 times</b> the space of the input buffer for
 * the output buffer for <c>normalizeBreaks == URI_FALSE</c> and <b>6 times</b>
 * the space for <c>normalizeBreaks == URI_TRUE</c>
 * (since e.g. "\x0d" becomes "%0D%0A" in that case).
 *
 * NOTE: The implementation treats (both <c>char</c> and) <c>wchar_t</c> units
 * as code point integers, which works well for code points <c>U+0001</c> to <c>U+00ff</c>
 * in host-native endianness but nothing more;
 * in particular, using <c>uriEscapeW</c> with arbitrary Unicode input will
 * not produce healthy results.
 * Passing UTF-8 input to <c>uriEscapeA</c> may be useful in some scenarios.
 * Keep in mind that uriparser is about %URI (RFC 3986) not %IRI (RFC 3987).
 *
 * @param in                <b>IN</b>: Text source
 * @param out               <b>OUT</b>: Encoded text destination
 * @param spaceToPlus       <b>IN</b>: Whether to convert ' ' to '+' or not
 * @param normalizeBreaks   <b>IN</b>: Whether to convert CR and LF to CR-LF or not.
 * @return                  Position of terminator in output string
 *
 * @see uriEscapeExA
 * @see uriUnescapeInPlaceA
 * @since 0.5.0
 */
URI_PUBLIC char * uriEscapeA(const char * in, char * out,
                                       UriBool spaceToPlus, UriBool normalizeBreaks);

/**
 * Unescapes percent-encoded groups in a given string.
 * E.g. "%20" will become " ". Unescaping is done in place.
 * The return value will be point to the new position
 * of the terminating zero. Use this value to get the new
 * length of the string. NULL is only returned if <c>inout</c>
 * is NULL.
 *
 * @param inout             <b>INOUT</b>: Text to unescape/decode
 * @param plusToSpace       <b>IN</b>: Whether to convert '+' to ' ' or not
 * @param breakConversion   <b>IN</b>: Line break conversion mode
 * @return                  Pointer to new position of the terminating zero
 *
 * @see uriUnescapeInPlaceA
 * @see uriEscapeExA
 * @since 0.5.0
 */
URI_PUBLIC const char *
    uriUnescapeInPlaceExA(char * inout, UriBool plusToSpace,
                                UriBreakConversion breakConversion);

/**
 * Unescapes percent-encoded groups in a given string.
 * E.g. "%20" will become " ". Unescaping is done in place.
 * The return value will be point to the new position
 * of the terminating zero. Use this value to get the new
 * length of the string. NULL is only returned if <c>inout</c>
 * is NULL.
 *
 * NOTE: '+' is not decoded to ' ' and line breaks are not converted.
 * Use the more advanced UnescapeInPlaceEx for that features instead.
 *
 * @param inout   <b>INOUT</b>: Text to unescape/decode
 * @return        Pointer to new position of the terminating zero
 *
 * @see uriUnescapeInPlaceExA
 * @see uriEscapeA
 * @since 0.3.0
 */
URI_PUBLIC const char * uriUnescapeInPlaceA(char * inout);

/**
 * Performs reference resolution as described in
 * <a href="https://datatracker.ietf.org/doc/html/rfc3986#section-5.2.2">section 5.2.2 of
 * RFC 3986</a>. Uses default libc-based memory manager. NOTE: On success you have to call
 * uriFreeUriMembersA on \p absoluteDest manually later.
 *
 * @param absoluteDest     <b>OUT</b>: Result %URI
 * @param relativeSource   <b>IN</b>: Reference to resolve
 * @param absoluteBase     <b>IN</b>: Base %URI to apply
 * @return                 Error code or 0 on success
 *
 * @see uriRemoveBaseUriA
 * @see uriRemoveBaseUriMmA
 * @see uriAddBaseUriExA
 * @see uriAddBaseUriExMmA
 * @since 0.4.0
 */
URI_PUBLIC int uriAddBaseUriA(UriUriA * absoluteDest,
                                    const UriUriA * relativeSource,
                                    const UriUriA * absoluteBase);

/**
 * Performs reference resolution as described in
 * <a href="https://datatracker.ietf.org/doc/html/rfc3986#section-5.2.2">section 5.2.2 of
 * RFC 3986</a>. Uses default libc-based memory manager. NOTE: On success you have to call
 * uriFreeUriMembersA on \p absoluteDest manually later.
 *
 * @param absoluteDest     <b>OUT</b>: Result %URI
 * @param relativeSource   <b>IN</b>: Reference to resolve
 * @param absoluteBase     <b>IN</b>: Base %URI to apply
 * @param options          <b>IN</b>: Configuration to apply
 * @return                 Error code or 0 on success
 *
 * @see uriRemoveBaseUriA
 * @see uriAddBaseUriA
 * @see uriAddBaseUriExMmA
 * @since 0.8.1
 */
URI_PUBLIC int uriAddBaseUriExA(UriUriA * absoluteDest,
                                      const UriUriA * relativeSource,
                                      const UriUriA * absoluteBase,
                                      UriResolutionOptions options);

/**
 * Performs reference resolution as described in
 * <a href="https://datatracker.ietf.org/doc/html/rfc3986#section-5.2.2">section 5.2.2 of
 * RFC 3986</a>. NOTE: On success you have to call uriFreeUriMembersMmA on \p absoluteDest
 * manually later.
 *
 * @param absoluteDest     <b>OUT</b>: Result %URI
 * @param relativeSource   <b>IN</b>: Reference to resolve
 * @param absoluteBase     <b>IN</b>: Base %URI to apply
 * @param options          <b>IN</b>: Configuration to apply
 * @param memory           <b>IN</b>: Memory manager to use, NULL for default libc
 * @return                 Error code or 0 on success
 *
 * @see uriRemoveBaseUriA
 * @see uriRemoveBaseUriMmA
 * @see uriAddBaseUriA
 * @see uriAddBaseUriExA
 * @since 0.9.0
 */
URI_PUBLIC int uriAddBaseUriExMmA(UriUriA * absoluteDest,
                                        const UriUriA * relativeSource,
                                        const UriUriA * absoluteBase,
                                        UriResolutionOptions options,
                                        UriMemoryManager * memory);

/**
 * Tries to make a relative %URI (a reference) from an
 * absolute %URI and a given base %URI. The resulting %URI is going to be
 * relative if the absolute %URI and base %UI share both scheme and authority.
 * If that is not the case, the result will still be
 * an absolute URI (with scheme part if necessary).
 * Uses default libc-based memory manager.
 * NOTE: On success you have to call uriFreeUriMembersA on
 * \p dest manually later.
 *
 * @param dest             <b>OUT</b>: Result %URI
 * @param absoluteSource   <b>IN</b>: Absolute %URI to make relative
 * @param absoluteBase     <b>IN</b>: Base %URI
 * @param domainRootMode   <b>IN</b>: Create %URI with path relative to domain root
 * @return                 Error code or 0 on success
 *
 * @see uriRemoveBaseUriMmA
 * @see uriAddBaseUriA
 * @see uriAddBaseUriExA
 * @see uriAddBaseUriExMmA
 * @since 0.5.2
 */
URI_PUBLIC int uriRemoveBaseUriA(UriUriA * dest,
                                       const UriUriA * absoluteSource,
                                       const UriUriA * absoluteBase,
                                       UriBool domainRootMode);

/**
 * Tries to make a relative %URI (a reference) from an
 * absolute %URI and a given base %URI. The resulting %URI is going to be
 * relative if the absolute %URI and base %UI share both scheme and authority.
 * If that is not the case, the result will still be
 * an absolute URI (with scheme part if necessary).
 * NOTE: On success you have to call uriFreeUriMembersMmA on
 * \p dest manually later.
 *
 * @param dest             <b>OUT</b>: Result %URI
 * @param absoluteSource   <b>IN</b>: Absolute %URI to make relative
 * @param absoluteBase     <b>IN</b>: Base %URI
 * @param domainRootMode   <b>IN</b>: Create %URI with path relative to domain root
 * @param memory           <b>IN</b>: Memory manager to use, NULL for default libc
 * @return                 Error code or 0 on success
 *
 * @see uriRemoveBaseUriA
 * @see uriAddBaseUriA
 * @see uriAddBaseUriExA
 * @see uriAddBaseUriExMmA
 * @since 0.9.0
 */
URI_PUBLIC int uriRemoveBaseUriMmA(UriUriA * dest,
                                         const UriUriA * absoluteSource,
                                         const UriUriA * absoluteBase,
                                         UriBool domainRootMode,
                                         UriMemoryManager * memory);

/**
 * Checks two URIs for equivalence. Comparison is done
 * the naive way, without prior normalization.
 * NOTE: Two <c>NULL</c> URIs are equal as well.
 *
 * @param a   <b>IN</b>: First %URI
 * @param b   <b>IN</b>: Second %URI
 * @return    <c>URI_TRUE</c> when equal, <c>URI_FAlSE</c> else
 *
 * @since 0.4.0
 */
URI_PUBLIC UriBool uriEqualsUriA(const UriUriA * a, const UriUriA * b);

/**
 * Calculates the number of characters needed to store the
 * string representation of the given %URI excluding the
 * terminator.
 *
 * @param uri             <b>IN</b>: %URI to measure
 * @param charsRequired   <b>OUT</b>: Length of the string representation in characters
 * <b>excluding</b> terminator
 * @return                Error code or 0 on success
 *
 * @see uriToStringA
 * @since 0.5.0
 */
URI_PUBLIC int uriToStringCharsRequiredA(const UriUriA * uri,
                                               int * charsRequired);

/**
 * Converts a %URI structure back to text as described in
 * <a href="https://datatracker.ietf.org/doc/html/rfc3986#section-5.3">section 5.3 of RFC
 * 3986</a>.
 *
 * NOTE: Scheme-based normalization
 * (<a href="https://datatracker.ietf.org/doc/html/rfc3986#section-6.2.3">section 6.2.3 of
 * RFC 3986</a>) is not applied and is considered a responsibility of the application
 * using uriparser.
 *
 * @param dest           <b>OUT</b>: Output destination
 * @param uri            <b>IN</b>: %URI to convert
 * @param maxChars       <b>IN</b>: Maximum number of characters to copy <b>including</b>
 * terminator
 * @param charsWritten   <b>OUT</b>: Number of characters written, can be lower than
 * maxChars even if the %URI is too long!
 * @return               Error code or 0 on success
 *
 * @see uriToStringCharsRequiredA
 * @since 0.4.0
 */
URI_PUBLIC int uriToStringA(char * dest, const UriUriA * uri,
                                  int maxChars, int * charsWritten);

/**
 * Copies a %URI structure.
 *
 * @param destUri        <b>OUT</b>: Output destination
 * @param sourceUri      <b>IN</b>: %URI to copy
 * @param memory         <b>IN</b>: Memory manager to use, NULL for default libc
 * @return               Error code or 0 on success
 *
 * @see uriCopyUriA
 * @since 0.9.9
 */
URI_PUBLIC int uriCopyUriMmA(UriUriA * destUri,
                                   const UriUriA * sourceUri,
                                   UriMemoryManager * memory);

/**
 * Copies a %URI structure.
 *
 * @param destUri        <b>OUT</b>: Output destination
 * @param sourceUri      <b>IN</b>: %URI to copy
 * @return               Error code or 0 on success
 *
 * @see uriCopyUriMmA
 * @since 0.9.9
 */
URI_PUBLIC int uriCopyUriA(UriUriA * destUri,
                                 const UriUriA * sourceUri);

/**
 * Determines the components of a %URI that are not normalized.
 *
 * @param uri   <b>IN</b>: %URI to check
 * @return      Normalization job mask
 *
 * @see uriNormalizeSyntaxA
 * @see uriNormalizeSyntaxExA
 * @see uriNormalizeSyntaxExMmA
 * @see uriNormalizeSyntaxMaskRequiredExA
 * @since 0.5.0
 * @deprecated Deprecated since 0.9.0, please migrate to uriNormalizeSyntaxMaskRequiredExA
 * (with "Ex").
 */
URI_PUBLIC unsigned int uriNormalizeSyntaxMaskRequiredA(const UriUriA * uri);

/**
 * Determines the components of a %URI that are not normalized.
 *
 * @param uri      <b>IN</b>: %URI to check
 * @param outMask  <b>OUT</b>: Normalization job mask
 * @return         Error code or 0 on success
 *
 * @see uriNormalizeSyntaxA
 * @see uriNormalizeSyntaxExA
 * @see uriNormalizeSyntaxExMmA
 * @see uriNormalizeSyntaxMaskRequiredA
 * @since 0.9.0
 */
URI_PUBLIC int uriNormalizeSyntaxMaskRequiredExA(const UriUriA * uri,
                                                       unsigned int * outMask);

/**
 * Normalizes a %URI using a normalization mask.
 * The normalization mask decides what components are normalized.
 *
 * NOTE: If necessary the %URI becomes owner of all memory
 * behind the text pointed to. Text is duplicated in that case.
 * Uses default libc-based memory manager.
 *
 * @param uri    <b>INOUT</b>: %URI to normalize
 * @param mask   <b>IN</b>: Normalization mask
 * @return       Error code or 0 on success
 *
 * @see uriNormalizeSyntaxA
 * @see uriNormalizeSyntaxExMmA
 * @see uriNormalizeSyntaxMaskRequiredA
 * @since 0.5.0
 */
URI_PUBLIC int uriNormalizeSyntaxExA(UriUriA * uri, unsigned int mask);

/**
 * Normalizes a %URI using a normalization mask.
 * The normalization mask decides what components are normalized.
 *
 * NOTE: If necessary the %URI becomes owner of all memory
 * behind the text pointed to. Text is duplicated in that case.
 *
 * @param uri    <b>INOUT</b>: %URI to normalize
 * @param mask   <b>IN</b>: Normalization mask
 * @param memory <b>IN</b>: Memory manager to use, NULL for default libc
 * @return       Error code or 0 on success
 *
 * @see uriNormalizeSyntaxA
 * @see uriNormalizeSyntaxExA
 * @see uriNormalizeSyntaxMaskRequiredA
 * @since 0.9.0
 */
URI_PUBLIC int uriNormalizeSyntaxExMmA(UriUriA * uri, unsigned int mask,
                                             UriMemoryManager * memory);

/**
 * Normalizes all components of a %URI.
 *
 * NOTE: If necessary the %URI becomes owner of all memory
 * behind the text pointed to. Text is duplicated in that case.
 * Uses default libc-based memory manager.
 *
 * @param uri   <b>INOUT</b>: %URI to normalize
 * @return      Error code or 0 on success
 *
 * @see uriNormalizeSyntaxExA
 * @see uriNormalizeSyntaxExMmA
 * @see uriNormalizeSyntaxMaskRequiredA
 * @since 0.5.0
 */
URI_PUBLIC int uriNormalizeSyntaxA(UriUriA * uri);

/**
 * Converts a Unix filename to a %URI string.
 * The destination buffer must be large enough to hold 7 + 3 * len(filename) + 1
 * characters in case of an absolute filename or 3 * len(filename) + 1 in case
 * of a relative filename.
 *
 * EXAMPLE
 *   Input:  "/bin/bash"
 *   Output: "file:///bin/bash"
 *
 * @param filename     <b>IN</b>: Unix filename to convert
 * @param uriString    <b>OUT</b>: Destination to write %URI string to
 * @return             Error code or 0 on success
 *
 * @see uriUriStringToUnixFilenameA
 * @see uriWindowsFilenameToUriStringA
 * @since 0.5.2
 */
URI_PUBLIC int uriUnixFilenameToUriStringA(const char * filename,
                                                 char * uriString);

/**
 * Converts a Windows filename to a %URI string.
 * The destination buffer must be large enough to hold 8 + 3 * len(filename) + 1
 * characters in case of an absolute filename or 3 * len(filename) + 1 in case
 * of a relative filename.
 *
 * EXAMPLE
 *   Input:  "E:\\Documents and Settings"
 *   Output: "file:///E:/Documents%20and%20Settings"
 *
 * @param filename     <b>IN</b>: Windows filename to convert
 * @param uriString    <b>OUT</b>: Destination to write %URI string to
 * @return             Error code or 0 on success
 *
 * @see uriUriStringToWindowsFilenameA
 * @see uriUnixFilenameToUriStringA
 * @since 0.5.2
 */
URI_PUBLIC int uriWindowsFilenameToUriStringA(const char * filename,
                                                    char * uriString);

/**
 * Extracts a Unix filename from a %URI string.
 * The destination buffer must be large enough to hold len(uriString) + 1 - 5
 * characters in case of an absolute %URI or len(uriString) + 1 in case
 * of a relative %URI.
 *
 * @param uriString    <b>IN</b>: %URI string to convert
 * @param filename     <b>OUT</b>: Destination to write filename to
 * @return             Error code or 0 on success
 *
 * @see uriUnixFilenameToUriStringA
 * @see uriUriStringToWindowsFilenameA
 * @since 0.5.2
 */
URI_PUBLIC int uriUriStringToUnixFilenameA(const char * uriString,
                                                 char * filename);

/**
 * Extracts a Windows filename from a %URI string.
 * The destination buffer must be large enough to hold len(uriString) + 1 - 5
 * characters in case of an absolute %URI or len(uriString) + 1 in case
 * of a relative %URI.
 *
 * @param uriString    <b>IN</b>: %URI string to convert
 * @param filename     <b>OUT</b>: Destination to write filename to
 * @return             Error code or 0 on success
 *
 * @see uriWindowsFilenameToUriStringA
 * @see uriUriStringToUnixFilenameA
 * @since 0.5.2
 */
URI_PUBLIC int uriUriStringToWindowsFilenameA(const char * uriString,
                                                    char * filename);

/**
 * Calculates the number of characters needed to store the
 * string representation of the given query list excluding the
 * terminator. It is assumed that line breaks are will be
 * normalized to "%0D%0A".
 *
 * @param queryList         <b>IN</b>: Query list to measure
 * @param charsRequired     <b>OUT</b>: Length of the string representation in characters
 * <b>excluding</b> terminator
 * @return                  Error code or 0 on success
 *
 * @see uriComposeQueryCharsRequiredExA
 * @see uriComposeQueryA
 * @since 0.7.0
 */
URI_PUBLIC int uriComposeQueryCharsRequiredA(const UriQueryListA * queryList,
                                                   int * charsRequired);

/**
 * Calculates the number of characters needed to store the
 * string representation of the given query list excluding the
 * terminator.
 *
 * @param queryList         <b>IN</b>: Query list to measure
 * @param charsRequired     <b>OUT</b>: Length of the string representation in characters
 * <b>excluding</b> terminator
 * @param spaceToPlus       <b>IN</b>: Whether to convert ' ' to '+' or not
 * @param normalizeBreaks   <b>IN</b>: Whether to convert CR and LF to CR-LF or not.
 * @return                  Error code or 0 on success
 *
 * @see uriComposeQueryCharsRequiredA
 * @see uriComposeQueryExA
 * @since 0.7.0
 */
URI_PUBLIC int
    uriComposeQueryCharsRequiredExA(const UriQueryListA * queryList,
                                          int * charsRequired, UriBool spaceToPlus,
                                          UriBool normalizeBreaks);

/**
 * Converts a query list structure back to a query string.
 * The composed string does not start with '?',
 * on the way ' ' is converted to '+' and line breaks are
 * normalized to "%0D%0A".
 *
 * @param dest              <b>OUT</b>: Output destination
 * @param queryList         <b>IN</b>: Query list to convert
 * @param maxChars          <b>IN</b>: Maximum number of characters to copy
 * <b>including</b> terminator
 * @param charsWritten      <b>OUT</b>: Number of characters written, can be lower than
 * maxChars even if the query list is too long!
 * @return                  Error code or 0 on success
 *
 * @see uriComposeQueryExA
 * @see uriComposeQueryMallocA
 * @see uriComposeQueryMallocExA
 * @see uriComposeQueryMallocExMmA
 * @see uriComposeQueryCharsRequiredA
 * @see uriDissectQueryMallocA
 * @see uriDissectQueryMallocExA
 * @see uriDissectQueryMallocExMmA
 * @since 0.7.0
 */
URI_PUBLIC int uriComposeQueryA(char * dest,
                                      const UriQueryListA * queryList, int maxChars,
                                      int * charsWritten);

/**
 * Converts a query list structure back to a query string.
 * The composed string does not start with '?'.
 *
 * @param dest              <b>OUT</b>: Output destination
 * @param queryList         <b>IN</b>: Query list to convert
 * @param maxChars          <b>IN</b>: Maximum number of characters to copy
 * <b>including</b> terminator
 * @param charsWritten      <b>OUT</b>: Number of characters written, can be lower than
 * maxChars even if the query list is too long!
 * @param spaceToPlus       <b>IN</b>: Whether to convert ' ' to '+' or not
 * @param normalizeBreaks   <b>IN</b>: Whether to convert CR and LF to CR-LF or not.
 * @return                  Error code or 0 on success
 *
 * @see uriComposeQueryA
 * @see uriComposeQueryMallocA
 * @see uriComposeQueryMallocExA
 * @see uriComposeQueryMallocExMmA
 * @see uriComposeQueryCharsRequiredExA
 * @see uriDissectQueryMallocA
 * @see uriDissectQueryMallocExA
 * @see uriDissectQueryMallocExMmA
 * @since 0.7.0
 */
URI_PUBLIC int uriComposeQueryExA(char * dest,
                                        const UriQueryListA * queryList,
                                        int maxChars, int * charsWritten,
                                        UriBool spaceToPlus, UriBool normalizeBreaks);

/**
 * Converts a query list structure back to a query string.
 * Memory for this string is allocated internally.
 * The composed string does not start with '?',
 * on the way ' ' is converted to '+' and line breaks are
 * normalized to "%0D%0A".
 * Uses default libc-based memory manager.
 *
 * @param dest              <b>OUT</b>: Output destination
 * @param queryList         <b>IN</b>: Query list to convert
 * @return                  Error code or 0 on success
 *
 * @see uriComposeQueryMallocExA
 * @see uriComposeQueryMallocExMmA
 * @see uriComposeQueryA
 * @see uriDissectQueryMallocA
 * @see uriDissectQueryMallocExA
 * @see uriDissectQueryMallocExMmA
 * @since 0.7.0
 */
URI_PUBLIC int uriComposeQueryMallocA(char ** dest,
                                            const UriQueryListA * queryList);

/**
 * Converts a query list structure back to a query string.
 * Memory for this string is allocated internally.
 * The composed string does not start with '?'.
 * Uses default libc-based memory manager.
 *
 * @param dest              <b>OUT</b>: Output destination
 * @param queryList         <b>IN</b>: Query list to convert
 * @param spaceToPlus       <b>IN</b>: Whether to convert ' ' to '+' or not
 * @param normalizeBreaks   <b>IN</b>: Whether to convert CR and LF to CR-LF or not.
 * @return                  Error code or 0 on success
 *
 * @see uriComposeQueryMallocA
 * @see uriComposeQueryMallocExMmA
 * @see uriComposeQueryExA
 * @see uriDissectQueryMallocA
 * @see uriDissectQueryMallocExA
 * @see uriDissectQueryMallocExMmA
 * @since 0.7.0
 */
URI_PUBLIC int uriComposeQueryMallocExA(char ** dest,
                                              const UriQueryListA * queryList,
                                              UriBool spaceToPlus,
                                              UriBool normalizeBreaks);

/**
 * Converts a query list structure back to a query string.
 * Memory for this string is allocated internally.
 * The composed string does not start with '?'.
 *
 * @param dest              <b>OUT</b>: Output destination
 * @param queryList         <b>IN</b>: Query list to convert
 * @param spaceToPlus       <b>IN</b>: Whether to convert ' ' to '+' or not
 * @param normalizeBreaks   <b>IN</b>: Whether to convert CR and LF to CR-LF or not.
 * @param memory            <b>IN</b>: Memory manager to use, NULL for default libc
 * @return                  Error code or 0 on success
 *
 * @see uriComposeQueryMallocA
 * @see uriComposeQueryMallocExA
 * @see uriComposeQueryExA
 * @see uriDissectQueryMallocA
 * @see uriDissectQueryMallocExA
 * @see uriDissectQueryMallocExMmA
 * @since 0.9.0
 */
URI_PUBLIC int uriComposeQueryMallocExMmA(char ** dest,
                                                const UriQueryListA * queryList,
                                                UriBool spaceToPlus,
                                                UriBool normalizeBreaks,
                                                UriMemoryManager * memory);

/**
 * Constructs a query list from the raw query string of a given URI.
 * On the way '+' is converted back to ' ', line breaks are not modified.
 * Uses default libc-based memory manager.
 *
 * @param dest              <b>OUT</b>: Output destination
 * @param itemCount         <b>OUT</b>: Number of items found, can be NULL
 * @param first             <b>IN</b>: Pointer to first character <b>after</b> '?'
 * @param afterLast         <b>IN</b>: Pointer to character after the last one still in
 * @return                  Error code or 0 on success
 *
 * @see uriDissectQueryMallocExA
 * @see uriDissectQueryMallocExMmA
 * @see uriComposeQueryA
 * @see uriFreeQueryListA
 * @see uriFreeQueryListMmA
 * @since 0.7.0
 */
URI_PUBLIC int uriDissectQueryMallocA(UriQueryListA * *dest, int * itemCount,
                                            const char * first,
                                            const char * afterLast);

/**
 * Constructs a query list from the raw query string of a given URI.
 * Uses default libc-based memory manager.
 *
 * @param dest              <b>OUT</b>: Output destination
 * @param itemCount         <b>OUT</b>: Number of items found, can be NULL
 * @param first             <b>IN</b>: Pointer to first character <b>after</b> '?'
 * @param afterLast         <b>IN</b>: Pointer to character after the last one still in
 * @param plusToSpace       <b>IN</b>: Whether to convert '+' to ' ' or not
 * @param breakConversion   <b>IN</b>: Line break conversion mode
 * @return                  Error code or 0 on success
 *
 * @see uriDissectQueryMallocA
 * @see uriDissectQueryMallocExMmA
 * @see uriComposeQueryExA
 * @see uriFreeQueryListA
 * @since 0.7.0
 */
URI_PUBLIC int uriDissectQueryMallocExA(UriQueryListA * *dest,
                                              int * itemCount, const char * first,
                                              const char * afterLast,
                                              UriBool plusToSpace,
                                              UriBreakConversion breakConversion);

/**
 * Constructs a query list from the raw query string of a given URI.
 *
 * @param dest              <b>OUT</b>: Output destination
 * @param itemCount         <b>OUT</b>: Number of items found, can be NULL
 * @param first             <b>IN</b>: Pointer to first character <b>after</b> '?'
 * @param afterLast         <b>IN</b>: Pointer to character after the last one still in
 * @param plusToSpace       <b>IN</b>: Whether to convert '+' to ' ' or not
 * @param breakConversion   <b>IN</b>: Line break conversion mode
 * @param memory            <b>IN</b>: Memory manager to use, NULL for default libc
 * @return                  Error code or 0 on success
 *
 * @see uriDissectQueryMallocA
 * @see uriDissectQueryMallocExA
 * @see uriComposeQueryExA
 * @see uriFreeQueryListA
 * @see uriFreeQueryListMmA
 * @since 0.9.0
 */
URI_PUBLIC int uriDissectQueryMallocExMmA(UriQueryListA * *dest,
                                                int * itemCount, const char * first,
                                                const char * afterLast,
                                                UriBool plusToSpace,
                                                UriBreakConversion breakConversion,
                                                UriMemoryManager * memory);

/**
 * Frees all memory associated with the given query list.
 * The structure itself is freed as well.
 *
 * @param queryList   <b>INOUT</b>: Query list to free
 *
 * @see uriFreeQueryListMmA
 * @since 0.7.0
 */
URI_PUBLIC void uriFreeQueryListA(UriQueryListA * queryList);

/**
 * Frees all memory associated with the given query list.
 * The structure itself is freed as well.
 *
 * @param queryList  <b>INOUT</b>: Query list to free
 * @param memory     <b>IN</b>: Memory manager to use, NULL for default libc
 * @return           Error code or 0 on success
 *
 * @see uriFreeQueryListA
 * @since 0.9.0
 */
URI_PUBLIC int uriFreeQueryListMmA(UriQueryListA * queryList,
                                         UriMemoryManager * memory);

/**
 * Makes the %URI hold copies of strings so that it no longer depends
 * on the original %URI string.  If the %URI is already owner of copies,
 * this function returns <c>URI_TRUE</c> and does not modify the %URI further.
 *
 * Uses default libc-based memory manager.
 *
 * @param uri    <b>INOUT</b>: %URI to make independent
 * @return       Error code or 0 on success
 *
 * @see uriMakeOwnerMmA
 * @since 0.9.4
 */
URI_PUBLIC int uriMakeOwnerA(UriUriA * uri);

/**
 * Makes the %URI hold copies of strings so that it no longer depends
 * on the original %URI string.  If the %URI is already owner of copies,
 * this function returns <c>URI_TRUE</c> and does not modify the %URI further.
 *
 * @param uri     <b>INOUT</b>: %URI to make independent
 * @param memory  <b>IN</b>: Memory manager to use, NULL for default libc
 * @return        Error code or 0 on success
 *
 * @see uriMakeOwnerA
 * @since 0.9.4
 */
URI_PUBLIC int uriMakeOwnerMmA(UriUriA * uri, UriMemoryManager * memory);

/**
 * Determines if the given text range contains a well-formed fragment
 * according to RFC 3986 or not.
 *
 * @param first      <b>IN</b>: Pointer to first character
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in
 * @return           <c>URI_TRUE</c> if non-<c>NULL</c> and well-formed, else
 * <c>URI_FALSE</c>
 *
 * @see uriIsWellFormedHostIp4A
 * @see uriIsWellFormedHostIp6A
 * @see uriIsWellFormedHostIpFutureA
 * @see uriIsWellFormedHostRegNameA
 * @see uriIsWellFormedPathA
 * @see uriIsWellFormedPortA
 * @see uriIsWellFormedQueryA
 * @see uriIsWellFormedSchemeA
 * @see uriIsWellFormedUserInfoA
 * @see uriSetFragmentA
 * @see uriSetFragmentMmA
 * @since 0.9.9
 */
URI_PUBLIC UriBool uriIsWellFormedFragmentA(const char * first,
                                                  const char * afterLast);

/**
 * Determines if the given text range contains a well-formed IPv4 address
 * according to RFC 3986 or not.
 *
 * @param first      <b>IN</b>: Pointer to first character
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in
 * @return           <c>URI_TRUE</c> if non-<c>NULL</c> and well-formed, else
 * <c>URI_FALSE</c>
 *
 * @see uriIsWellFormedFragmentA
 * @see uriIsWellFormedHostIp6A
 * @see uriIsWellFormedHostIpFutureA
 * @see uriIsWellFormedHostRegNameA
 * @see uriIsWellFormedPathA
 * @see uriIsWellFormedPortA
 * @see uriIsWellFormedQueryA
 * @see uriIsWellFormedSchemeA
 * @see uriIsWellFormedUserInfoA
 * @see uriSetHostIp4A
 * @see uriSetHostIp4MmA
 * @since 0.9.9
 */
URI_PUBLIC UriBool uriIsWellFormedHostIp4A(const char * first,
                                                 const char * afterLast);

/**
 * Determines if the given text range contains a well-formed IPv6 address
 * according to RFC 3986 or not.
 *
 * Uses default libc-based memory manager.
 *
 * @param first      <b>IN</b>: Pointer to first character
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in
 * @return           <c>URI_SUCCESS</c> if non-<c>NULL</c> and well-formed, else an error
 * code
 *
 * @see uriIsWellFormedFragmentA
 * @see uriIsWellFormedHostIp4A
 * @see uriIsWellFormedHostIp6MmA
 * @see uriIsWellFormedHostIpFutureA
 * @see uriIsWellFormedHostRegNameA
 * @see uriIsWellFormedPathA
 * @see uriIsWellFormedPortA
 * @see uriIsWellFormedQueryA
 * @see uriIsWellFormedSchemeA
 * @see uriIsWellFormedUserInfoA
 * @see uriParseIpSixAddressA
 * @see uriParseIpSixAddressMmA
 * @since 0.9.9
 */
int uriIsWellFormedHostIp6A(const char * first, const char * afterLast);

/**
 * Determines if the given text range contains a well-formed IPv6 address
 * according to RFC 3986 or not.
 *
 * @param first      <b>IN</b>: Pointer to first character
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in
 * @param memory     <b>IN</b>: Memory manager to use, <c>NULL</c> for default libc
 * @return           <c>URI_SUCCESS</c> if non-<c>NULL</c> and well-formed, else an error
 * code
 *
 * @see uriIsWellFormedFragmentA
 * @see uriIsWellFormedHostIp4A
 * @see uriIsWellFormedHostIp6A
 * @see uriIsWellFormedHostIpFutureMmA
 * @see uriIsWellFormedHostRegNameA
 * @see uriIsWellFormedPathA
 * @see uriIsWellFormedPortA
 * @see uriIsWellFormedQueryA
 * @see uriIsWellFormedSchemeA
 * @see uriIsWellFormedUserInfoA
 * @since 0.9.9
 */
int uriIsWellFormedHostIp6MmA(const char * first, const char * afterLast,
                                    UriMemoryManager * memory);

/**
 * Determines if the given text range contains a well-formed IPvFuture address
 * according to RFC 3986 or not.
 *
 * Uses default libc-based memory manager.
 *
 * @param first      <b>IN</b>: Pointer to first character
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in
 * @return           <c>URI_SUCCESS</c> if non-<c>NULL</c> and well-formed, else an error
 * code
 *
 * @see uriIsWellFormedFragmentA
 * @see uriIsWellFormedHostIp4A
 * @see uriIsWellFormedHostIp6A
 * @see uriIsWellFormedHostIpFutureMmA
 * @see uriIsWellFormedHostRegNameA
 * @see uriIsWellFormedPathA
 * @see uriIsWellFormedPortA
 * @see uriIsWellFormedQueryA
 * @see uriIsWellFormedSchemeA
 * @see uriIsWellFormedUserInfoA
 * @see uriSetHostIpFutureA
 * @see uriSetHostIpFutureMmA
 * @since 0.9.9
 */
int uriIsWellFormedHostIpFutureA(const char * first,
                                       const char * afterLast);

/**
 * Determines if the given text range contains a well-formed IPvFuture address
 * according to RFC 3986 or not.
 *
 * @param first      <b>IN</b>: Pointer to first character
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in
 * @param memory     <b>IN</b>: Memory manager to use, <c>NULL</c> for default libc
 * @return           <c>URI_SUCCESS</c> if non-<c>NULL</c> and well-formed, else an error
 * code
 *
 * @see uriIsWellFormedFragmentA
 * @see uriIsWellFormedHostIp4A
 * @see uriIsWellFormedHostIp6A
 * @see uriIsWellFormedHostIpFutureA
 * @see uriIsWellFormedHostRegNameA
 * @see uriIsWellFormedPathA
 * @see uriIsWellFormedPortA
 * @see uriIsWellFormedQueryA
 * @see uriIsWellFormedSchemeA
 * @see uriIsWellFormedUserInfoA
 * @see uriSetHostIpFutureA
 * @see uriSetHostIpFutureMmA
 * @since 0.9.9
 */
int uriIsWellFormedHostIpFutureMmA(const char * first,
                                         const char * afterLast,
                                         UriMemoryManager * memory);

/**
 * Determines if the given text range contains a well-formed registered host name
 * according to RFC 3986 or not.
 *
 * @param first      <b>IN</b>: Pointer to first character
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in
 * @return           <c>URI_TRUE</c> if non-<c>NULL</c> and well-formed, else
 * <c>URI_FALSE</c>
 *
 * @see uriIsWellFormedFragmentA
 * @see uriIsWellFormedHostIp4A
 * @see uriIsWellFormedHostIp6A
 * @see uriIsWellFormedHostIpFutureA
 * @see uriIsWellFormedPathA
 * @see uriIsWellFormedPortA
 * @see uriIsWellFormedQueryA
 * @see uriIsWellFormedSchemeA
 * @see uriIsWellFormedUserInfoA
 * @see uriSetHostRegNameA
 * @see uriSetHostRegNameMmA
 * @since 0.9.9
 */
URI_PUBLIC UriBool uriIsWellFormedHostRegNameA(const char * first,
                                                     const char * afterLast);

/**
 * Determines if the given text range contains a well-formed path
 * according to RFC 3986 or not.
 *
 * @param first      <b>IN</b>: Pointer to first character
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in
 * @param hasHost    <b>IN</b>: Whether the target %URI has a non-<c>NULL</c> host set or
 * not
 * @return           <c>URI_TRUE</c> if non-<c>NULL</c> and well-formed, else
 * <c>URI_FALSE</c>
 *
 * @see uriIsWellFormedFragmentA
 * @see uriIsWellFormedHostIp4A
 * @see uriIsWellFormedHostIp6A
 * @see uriIsWellFormedHostIpFutureA
 * @see uriIsWellFormedHostRegNameA
 * @see uriIsWellFormedPathA
 * @see uriIsWellFormedPortA
 * @see uriIsWellFormedQueryA
 * @see uriIsWellFormedSchemeA
 * @see uriIsWellFormedUserInfoA
 * @see uriSetPathA
 * @see uriSetPathMmA
 * @since 0.9.9
 */
URI_PUBLIC UriBool uriIsWellFormedPathA(const char * first,
                                              const char * afterLast,
                                              UriBool hasHost);

/**
 * Determines if the given text range contains a well-formed port text
 * according to RFC 3986 or not.
 *
 * @param first      <b>IN</b>: Pointer to first character
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in
 * @return           <c>URI_TRUE</c> if non-<c>NULL</c> and well-formed, else
 * <c>URI_FALSE</c>
 *
 * @see uriIsWellFormedFragmentA
 * @see uriIsWellFormedHostIp4A
 * @see uriIsWellFormedHostIp6A
 * @see uriIsWellFormedHostIpFutureA
 * @see uriIsWellFormedHostRegNameA
 * @see uriIsWellFormedPathA
 * @see uriIsWellFormedQueryA
 * @see uriIsWellFormedSchemeA
 * @see uriIsWellFormedUserInfoA
 * @see uriSetPortTextA
 * @see uriSetPortTextMmA
 * @since 0.9.9
 */
URI_PUBLIC UriBool uriIsWellFormedPortA(const char * first,
                                              const char * afterLast);

/**
 * Determines if the given text range contains a well-formed query
 * according to RFC 3986 or not.
 *
 * @param first      <b>IN</b>: Pointer to first character
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in
 * @return           <c>URI_TRUE</c> if non-<c>NULL</c> and well-formed, else
 * <c>URI_FALSE</c>
 *
 * @see uriIsWellFormedFragmentA
 * @see uriIsWellFormedHostIp4A
 * @see uriIsWellFormedHostIp6A
 * @see uriIsWellFormedHostIpFutureA
 * @see uriIsWellFormedHostRegNameA
 * @see uriIsWellFormedPathA
 * @see uriIsWellFormedPortA
 * @see uriIsWellFormedSchemeA
 * @see uriIsWellFormedUserInfoA
 * @see uriSetQueryA
 * @see uriSetQueryMmA
 * @since 0.9.9
 */
URI_PUBLIC UriBool uriIsWellFormedQueryA(const char * first,
                                               const char * afterLast);

/**
 * Determines if the given text range contains a well-formed scheme
 * according to RFC 3986 or not.
 *
 * @param first      <b>IN</b>: Pointer to first character
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in
 * @return           <c>URI_TRUE</c> if non-<c>NULL</c> and well-formed, else
 * <c>URI_FALSE</c>
 *
 * @see uriIsWellFormedFragmentA
 * @see uriIsWellFormedHostIp4A
 * @see uriIsWellFormedHostIp6A
 * @see uriIsWellFormedHostIpFutureA
 * @see uriIsWellFormedHostRegNameA
 * @see uriIsWellFormedPathA
 * @see uriIsWellFormedPortA
 * @see uriIsWellFormedQueryA
 * @see uriIsWellFormedSchemeA
 * @see uriIsWellFormedUserInfoA
 * @see uriSetSchemeA
 * @see uriSetSchemeMmA
 * @since 0.9.9
 */
URI_PUBLIC UriBool uriIsWellFormedSchemeA(const char * first,
                                                const char * afterLast);

/**
 * Determines if the given text range contains a well-formed user info
 * according to RFC 3986 or not.
 *
 * @param first      <b>IN</b>: Pointer to first character
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in
 * @return           <c>URI_TRUE</c> if non-<c>NULL</c> and well-formed, else
 * <c>URI_FALSE</c>
 *
 * @see uriIsWellFormedFragmentA
 * @see uriIsWellFormedHostIp4A
 * @see uriIsWellFormedHostIp6A
 * @see uriIsWellFormedHostIpFutureA
 * @see uriIsWellFormedHostRegNameA
 * @see uriIsWellFormedPathA
 * @see uriIsWellFormedPortA
 * @see uriIsWellFormedQueryA
 * @see uriIsWellFormedSchemeA
 * @see uriSetUserInfoA
 * @see uriSetUserInfoMmA
 * @since 0.9.9
 */
URI_PUBLIC UriBool uriIsWellFormedUserInfoA(const char * first,
                                                  const char * afterLast);

/**
 * Sets the fragment of the given %URI to the given value.
 *
 * Parameters <c>first</c> and <c>afterLast</c> must both be <c>NULL</c>
 * or non-<c>NULL</c> at the same time.
 *
 * The function may make the %URI own its memory if needed (if it is not already owned).
 *
 * For all return values but <c>URI_ERROR_MALLOC</c>, all-or-nothing behavior
 * can be expected, e.g. trying to apply a malformed value will leave the
 * %URI unchanged.
 *
 * Uses default libc-based memory manager.
 *
 * @param uri        <b>INOUT</b>: %URI to modify
 * @param first      <b>IN</b>: Pointer to first character, can be <c>NULL</c>
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in, can be
 * <c>NULL</c>
 * @return           Error code or 0 on success
 *
 * @see uriIsWellFormedFragmentA
 * @see uriSetFragmentMmA
 * @see uriSetHostAutoA
 * @see uriSetHostIp4A
 * @see uriSetHostIp6A
 * @see uriSetHostIpFutureA
 * @see uriSetHostRegNameA
 * @see uriSetPortTextA
 * @see uriSetQueryA
 * @see uriSetSchemeA
 * @see uriSetUserInfoA
 * @since 0.9.9
 */
URI_PUBLIC int uriSetFragmentA(UriUriA * uri, const char * first,
                                     const char * afterLast);

/**
 * Sets the fragment of the given %URI to the given value.
 *
 * Parameters <c>first</c> and <c>afterLast</c> must both be <c>NULL</c>
 * or non-<c>NULL</c> at the same time.
 *
 * The function may make the %URI own its memory if needed (if it is not already owned).
 *
 * For all return values but <c>URI_ERROR_MALLOC</c>, all-or-nothing behavior
 * can be expected, e.g. trying to apply a malformed value will leave the
 * %URI unchanged.
 *
 * @param uri        <b>INOUT</b>: %URI to modify
 * @param first      <b>IN</b>: Pointer to first character, can be <c>NULL</c>
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in, can be
 * <c>NULL</c>
 * @param memory     <b>IN</b>: Memory manager to use, <c>NULL</c> for default libc
 * @return           Error code or 0 on success
 *
 * @see uriIsWellFormedFragmentA
 * @see uriSetFragmentA
 * @see uriSetHostAutoMmA
 * @see uriSetHostIp4MmA
 * @see uriSetHostIp6MmA
 * @see uriSetHostIpFutureMmA
 * @see uriSetHostRegNameMmA
 * @see uriSetPortTextMmA
 * @see uriSetQueryMmA
 * @see uriSetSchemeMmA
 * @see uriSetUserInfoMmA
 * @since 0.9.9
 */
URI_PUBLIC int uriSetFragmentMmA(UriUriA * uri, const char * first,
                                       const char * afterLast,
                                       UriMemoryManager * memory);

/**
 * Sets the host of the given %URI to the given value.
 *
 * Parameters <c>first</c> and <c>afterLast</c> must both be <c>NULL</c>
 * or non-<c>NULL</c> at the same time.
 *
 * The function may make the %URI own its memory if needed (if it is not already owned).
 *
 * For all return values but <c>URI_ERROR_MALLOC</c>, all-or-nothing behavior
 * can be expected, e.g. trying to apply a malformed value will leave the
 * %URI unchanged.
 *
 * Uses default libc-based memory manager.
 *
 * @param uri        <b>INOUT</b>: %URI to modify
 * @param first      <b>IN</b>: Pointer to first character, can be <c>NULL</c>
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in, can be
 * <c>NULL</c>
 * @return           Error code or 0 on success
 *
 * @see uriIsWellFormedHostIp4A
 * @see uriIsWellFormedHostIp6A
 * @see uriIsWellFormedHostIp6MmA
 * @see uriIsWellFormedHostIpFutureA
 * @see uriIsWellFormedHostIpFutureMmA
 * @see uriIsWellFormedHostRegNameA
 * @see uriSetFragmentA
 * @see uriSetHostAutoMmA
 * @see uriSetHostIp4A
 * @see uriSetHostIp6A
 * @see uriSetHostIpFutureA
 * @see uriSetHostRegNameA
 * @see uriSetPortTextA
 * @see uriSetQueryA
 * @see uriSetSchemeA
 * @see uriSetUserInfoA
 * @since 0.9.9
 */
URI_PUBLIC int uriSetHostAutoA(UriUriA * uri, const char * first,
                                     const char * afterLast);

/**
 * Sets the host of the given %URI to the given value.
 *
 * Parameters <c>first</c> and <c>afterLast</c> must both be <c>NULL</c>
 * or non-<c>NULL</c> at the same time.
 *
 * The function may make the %URI own its memory if needed (if it is not already owned).
 *
 * For all return values but <c>URI_ERROR_MALLOC</c>, all-or-nothing behavior
 * can be expected, e.g. trying to apply a malformed value will leave the
 * %URI unchanged.
 *
 * @param uri        <b>INOUT</b>: %URI to modify
 * @param first      <b>IN</b>: Pointer to first character, can be <c>NULL</c>
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in, can be
 * <c>NULL</c>
 * @param memory     <b>IN</b>: Memory manager to use, <c>NULL</c> for default libc
 * @return           Error code or 0 on success
 *
 * @see uriIsWellFormedHostIp4A
 * @see uriIsWellFormedHostIp6A
 * @see uriIsWellFormedHostIp6MmA
 * @see uriIsWellFormedHostIpFutureA
 * @see uriIsWellFormedHostIpFutureMmA
 * @see uriIsWellFormedHostRegNameA
 * @see uriSetFragmentMmA
 * @see uriSetHostAutoA
 * @see uriSetHostIp4MmA
 * @see uriSetHostIp6MmA
 * @see uriSetHostIpFutureMmA
 * @see uriSetHostRegNameMmA
 * @see uriSetPortTextMmA
 * @see uriSetQueryMmA
 * @see uriSetSchemeMmA
 * @see uriSetUserInfoMmA
 * @since 0.9.9
 */
URI_PUBLIC int uriSetHostAutoMmA(UriUriA * uri, const char * first,
                                       const char * afterLast,
                                       UriMemoryManager * memory);

/**
 * Sets the host of the given %URI to the given value.
 *
 * Parameters <c>first</c> and <c>afterLast</c> must both be <c>NULL</c>
 * or non-<c>NULL</c> at the same time.
 *
 * The function may make the %URI own its memory if needed (if it is not already owned).
 *
 * For all return values but <c>URI_ERROR_MALLOC</c>, all-or-nothing behavior
 * can be expected, e.g. trying to apply a malformed value will leave the
 * %URI unchanged.
 *
 * Uses default libc-based memory manager.
 *
 * @param uri        <b>INOUT</b>: %URI to modify
 * @param first      <b>IN</b>: Pointer to first character, can be <c>NULL</c>
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in, can be
 * <c>NULL</c>
 * @return           Error code or 0 on success
 *
 * @see uriIsWellFormedHostRegNameA
 * @see uriSetFragmentA
 * @see uriSetHostAutoA
 * @see uriSetHostIp4A
 * @see uriSetHostIp6A
 * @see uriSetHostIpFutureA
 * @see uriSetHostRegNameMmA
 * @see uriSetPortTextA
 * @see uriSetQueryA
 * @see uriSetSchemeA
 * @see uriSetUserInfoA
 * @since 0.9.9
 */
URI_PUBLIC int uriSetHostRegNameA(UriUriA * uri, const char * first,
                                        const char * afterLast);

/**
 * Sets the host of the given %URI to the given value.
 *
 * Parameters <c>first</c> and <c>afterLast</c> must both be <c>NULL</c>
 * or non-<c>NULL</c> at the same time.
 *
 * The function may make the %URI own its memory if needed (if it is not already owned).
 *
 * For all return values but <c>URI_ERROR_MALLOC</c>, all-or-nothing behavior
 * can be expected, e.g. trying to apply a malformed value will leave the
 * %URI unchanged.
 *
 * @param uri        <b>INOUT</b>: %URI to modify
 * @param first      <b>IN</b>: Pointer to first character, can be <c>NULL</c>
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in, can be
 * <c>NULL</c>
 * @param memory     <b>IN</b>: Memory manager to use, <c>NULL</c> for default libc
 * @return           Error code or 0 on success
 *
 * @see uriIsWellFormedHostRegNameA
 * @see uriSetFragmentMmA
 * @see uriSetHostAutoMmA
 * @see uriSetHostIp4MmA
 * @see uriSetHostIp6MmA
 * @see uriSetHostIpFutureMmA
 * @see uriSetHostRegNameA
 * @see uriSetPortTextMmA
 * @see uriSetQueryMmA
 * @see uriSetSchemeMmA
 * @see uriSetUserInfoMmA
 * @since 0.9.9
 */
URI_PUBLIC int uriSetHostRegNameMmA(UriUriA * uri, const char * first,
                                          const char * afterLast,
                                          UriMemoryManager * memory);

/**
 * Sets the host of the given %URI to the given value.
 *
 * Parameters <c>first</c> and <c>afterLast</c> must both be <c>NULL</c>
 * or non-<c>NULL</c> at the same time.
 *
 * The function may make the %URI own its memory if needed (if it is not already owned).
 *
 * For all return values but <c>URI_ERROR_MALLOC</c>, all-or-nothing behavior
 * can be expected, e.g. trying to apply a malformed value will leave the
 * %URI unchanged.
 *
 * Uses default libc-based memory manager.
 *
 * @param uri        <b>INOUT</b>: %URI to modify
 * @param first      <b>IN</b>: Pointer to first character, can be <c>NULL</c>
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in, can be
 * <c>NULL</c>
 * @return           Error code or 0 on success
 *
 * @see uriIsWellFormedHostIp4A
 * @see uriSetFragmentA
 * @see uriSetHostAutoA
 * @see uriSetHostIp4MmA
 * @see uriSetHostIp6A
 * @see uriSetHostIpFutureA
 * @see uriSetHostRegNameA
 * @see uriSetPortTextA
 * @see uriSetQueryA
 * @see uriSetSchemeA
 * @see uriSetUserInfoA
 * @since 0.9.9
 */
URI_PUBLIC int uriSetHostIp4A(UriUriA * uri, const char * first,
                                    const char * afterLast);

/**
 * Sets the host of the given %URI to the given value.
 *
 * Parameters <c>first</c> and <c>afterLast</c> must both be <c>NULL</c>
 * or non-<c>NULL</c> at the same time.
 *
 * The function may make the %URI own its memory if needed (if it is not already owned).
 *
 * For all return values but <c>URI_ERROR_MALLOC</c>, all-or-nothing behavior
 * can be expected, e.g. trying to apply a malformed value will leave the
 * %URI unchanged.
 *
 * @param uri        <b>INOUT</b>: %URI to modify
 * @param first      <b>IN</b>: Pointer to first character, can be <c>NULL</c>
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in, can be
 * <c>NULL</c>
 * @param memory     <b>IN</b>: Memory manager to use, <c>NULL</c> for default libc
 * @return           Error code or 0 on success
 *
 * @see uriIsWellFormedHostIp4A
 * @see uriSetFragmentMmA
 * @see uriSetHostAutoMmA
 * @see uriSetHostIp4A
 * @see uriSetHostIp6MmA
 * @see uriSetHostIpFutureMmA
 * @see uriSetHostRegNameMmA
 * @see uriSetPortTextMmA
 * @see uriSetQueryMmA
 * @see uriSetSchemeMmA
 * @see uriSetUserInfoMmA
 * @since 0.9.9
 */
URI_PUBLIC int uriSetHostIp4MmA(UriUriA * uri, const char * first,
                                      const char * afterLast,
                                      UriMemoryManager * memory);

/**
 * Sets the host of the given %URI to the given value.
 *
 * Parameters <c>first</c> and <c>afterLast</c> must both be <c>NULL</c>
 * or non-<c>NULL</c> at the same time.
 *
 * The function may make the %URI own its memory if needed (if it is not already owned).
 *
 * For all return values but <c>URI_ERROR_MALLOC</c>, all-or-nothing behavior
 * can be expected, e.g. trying to apply a malformed value will leave the
 * %URI unchanged.
 *
 * Uses default libc-based memory manager.
 *
 * @param uri        <b>INOUT</b>: %URI to modify
 * @param first      <b>IN</b>: Pointer to first character, can be <c>NULL</c>
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in, can be
 * <c>NULL</c>
 * @return           Error code or 0 on success
 *
 * @see uriIsWellFormedHostIp6A
 * @see uriSetFragmentA
 * @see uriSetHostAutoA
 * @see uriSetHostIp4A
 * @see uriSetHostIp6MmA
 * @see uriSetHostIpFutureA
 * @see uriSetHostRegNameA
 * @see uriSetPortTextA
 * @see uriSetQueryA
 * @see uriSetSchemeA
 * @see uriSetUserInfoA
 * @since 0.9.9
 */
URI_PUBLIC int uriSetHostIp6A(UriUriA * uri, const char * first,
                                    const char * afterLast);

/**
 * Sets the host of the given %URI to the given value.
 *
 * Parameters <c>first</c> and <c>afterLast</c> must both be <c>NULL</c>
 * or non-<c>NULL</c> at the same time.
 *
 * The function may make the %URI own its memory if needed (if it is not already owned).
 *
 * For all return values but <c>URI_ERROR_MALLOC</c>, all-or-nothing behavior
 * can be expected, e.g. trying to apply a malformed value will leave the
 * %URI unchanged.
 *
 * @param uri        <b>INOUT</b>: %URI to modify
 * @param first      <b>IN</b>: Pointer to first character, can be <c>NULL</c>
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in, can be
 * <c>NULL</c>
 * @param memory     <b>IN</b>: Memory manager to use, <c>NULL</c> for default libc
 * @return           Error code or 0 on success
 *
 * @see uriIsWellFormedHostIp6A
 * @see uriSetFragmentMmA
 * @see uriSetHostAutoMmA
 * @see uriSetHostIp4MmA
 * @see uriSetHostIp6A
 * @see uriSetHostIpFutureMmA
 * @see uriSetHostRegNameMmA
 * @see uriSetPortTextMmA
 * @see uriSetQueryMmA
 * @see uriSetSchemeMmA
 * @see uriSetUserInfoMmA
 * @since 0.9.9
 */
URI_PUBLIC int uriSetHostIp6MmA(UriUriA * uri, const char * first,
                                      const char * afterLast,
                                      UriMemoryManager * memory);

/**
 * Sets the host of the given %URI to the given value.
 *
 * Parameters <c>first</c> and <c>afterLast</c> must both be <c>NULL</c>
 * or non-<c>NULL</c> at the same time.
 *
 * The function may make the %URI own its memory if needed (if it is not already owned).
 *
 * For all return values but <c>URI_ERROR_MALLOC</c>, all-or-nothing behavior
 * can be expected, e.g. trying to apply a malformed value will leave the
 * %URI unchanged.
 *
 * Uses default libc-based memory manager.
 *
 * @param uri        <b>INOUT</b>: %URI to modify
 * @param first      <b>IN</b>: Pointer to first character, can be <c>NULL</c>
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in, can be
 * <c>NULL</c>
 * @return           Error code or 0 on success
 *
 * @see uriIsWellFormedHostIp4A
 * @see uriSetFragmentA
 * @see uriSetHostAutoA
 * @see uriSetHostIp4A
 * @see uriSetHostIp6A
 * @see uriSetHostIpFutureMmA
 * @see uriSetHostRegNameA
 * @see uriSetPortTextA
 * @see uriSetQueryA
 * @see uriSetSchemeA
 * @see uriSetUserInfoA
 * @since 0.9.9
 */
URI_PUBLIC int uriSetHostIpFutureA(UriUriA * uri, const char * first,
                                         const char * afterLast);

/**
 * Sets the host of the given %URI to the given value.
 *
 * Parameters <c>first</c> and <c>afterLast</c> must both be <c>NULL</c>
 * or non-<c>NULL</c> at the same time.
 *
 * The function may make the %URI own its memory if needed (if it is not already owned).
 *
 * For all return values but <c>URI_ERROR_MALLOC</c>, all-or-nothing behavior
 * can be expected, e.g. trying to apply a malformed value will leave the
 * %URI unchanged.
 *
 * @param uri        <b>INOUT</b>: %URI to modify
 * @param first      <b>IN</b>: Pointer to first character, can be <c>NULL</c>
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in, can be
 * <c>NULL</c>
 * @param memory     <b>IN</b>: Memory manager to use, <c>NULL</c> for default libc
 * @return           Error code or 0 on success
 *
 * @see uriIsWellFormedHostIp4A
 * @see uriSetFragmentMmA
 * @see uriSetHostAutoMmA
 * @see uriSetHostIp4MmA
 * @see uriSetHostIp6MmA
 * @see uriSetHostIpFutureA
 * @see uriSetHostRegNameMmA
 * @see uriSetPortTextMmA
 * @see uriSetQueryMmA
 * @see uriSetSchemeMmA
 * @see uriSetUserInfoMmA
 * @since 0.9.9
 */
URI_PUBLIC int uriSetHostIpFutureMmA(UriUriA * uri, const char * first,
                                           const char * afterLast,
                                           UriMemoryManager * memory);

/**
 * Sets the path of the given %URI to the given value.
 *
 * Non-<c>NULL</c> values must start with a leading slash for %URIs that have a host.
 *
 * Parameters <c>first</c> and <c>afterLast</c> must both be <c>NULL</c>
 * or non-<c>NULL</c> at the same time.
 *
 * The function may make the %URI own its memory if needed (if it is not already owned).
 *
 * For all return values but <c>URI_ERROR_MALLOC</c>, all-or-nothing behavior
 * can be expected, e.g. trying to apply a malformed value will leave the
 * %URI unchanged.
 *
 * Uses default libc-based memory manager.
 *
 * @param uri        <b>INOUT</b>: %URI to modify
 * @param first      <b>IN</b>: Pointer to first character, can be <c>NULL</c>
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in, can be
 * <c>NULL</c>
 * @return           Error code or 0 on success
 *
 * @see uriIsWellFormedPathA
 * @see uriSetFragmentA
 * @see uriSetHostAutoA
 * @see uriSetHostIp4A
 * @see uriSetHostIp6A
 * @see uriSetHostIpFutureA
 * @see uriSetHostRegNameA
 * @see uriSetPathMmA
 * @see uriSetPortTextA
 * @see uriSetQueryA
 * @see uriSetSchemeA
 * @see uriSetUserInfoA
 * @since 0.9.9
 */
URI_PUBLIC int uriSetPathA(UriUriA * uri, const char * first,
                                 const char * afterLast);

/**
 * Sets the path of the given %URI to the given value.
 *
 * Non-<c>NULL</c> values must start with a leading slash for %URIs that have a host.
 *
 * The %URI must have a non-<c>NULL</c> host set.
 *
 * Parameters <c>first</c> and <c>afterLast</c> must both be <c>NULL</c>
 * or non-<c>NULL</c> at the same time.
 *
 * The function may make the %URI own its memory if needed (if it is not already owned).
 *
 * For all return values but <c>URI_ERROR_MALLOC</c>, all-or-nothing behavior
 * can be expected, e.g. trying to apply a malformed value will leave the
 * %URI unchanged.
 *
 * @param uri        <b>INOUT</b>: %URI to modify
 * @param first      <b>IN</b>: Pointer to first character, can be <c>NULL</c>
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in, can be
 * <c>NULL</c>
 * @param memory     <b>IN</b>: Memory manager to use, <c>NULL</c> for default libc
 * @return           Error code or 0 on success
 *
 * @see uriIsWellFormedPathA
 * @see uriSetFragmentMmA
 * @see uriSetHostAutoMmA
 * @see uriSetHostIp4MmA
 * @see uriSetHostIp6MmA
 * @see uriSetHostIpFutureMmA
 * @see uriSetHostRegNameMmA
 * @see uriSetPathA
 * @see uriSetPortTextMmA
 * @see uriSetQueryMmA
 * @see uriSetSchemeMmA
 * @see uriSetUserInfoMmA
 * @since 0.9.9
 */
URI_PUBLIC int uriSetPathMmA(UriUriA * uri, const char * first,
                                   const char * afterLast, UriMemoryManager * memory);

/**
 * Sets the port text of the given %URI to the given value.
 *
 * The %URI must have a non-<c>NULL</c> host set.
 *
 * Parameters <c>first</c> and <c>afterLast</c> must both be <c>NULL</c>
 * or non-<c>NULL</c> at the same time.
 *
 * The function may make the %URI own its memory if needed (if it is not already owned).
 *
 * For all return values but <c>URI_ERROR_MALLOC</c>, all-or-nothing behavior
 * can be expected, e.g. trying to apply a malformed value will leave the
 * %URI unchanged.
 *
 * Uses default libc-based memory manager.
 *
 * @param uri        <b>INOUT</b>: %URI to modify
 * @param first      <b>IN</b>: Pointer to first character, can be <c>NULL</c>
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in, can be
 * <c>NULL</c>
 * @return           Error code or 0 on success
 *
 * @see uriIsWellFormedPortA
 * @see uriSetFragmentA
 * @see uriSetHostAutoA
 * @see uriSetHostIp4A
 * @see uriSetHostIp6A
 * @see uriSetHostIpFutureA
 * @see uriSetHostRegNameA
 * @see uriSetPortTextMmA
 * @see uriSetQueryA
 * @see uriSetSchemeA
 * @see uriSetUserInfoA
 * @since 0.9.9
 */
URI_PUBLIC int uriSetPortTextA(UriUriA * uri, const char * first,
                                     const char * afterLast);

/**
 * Sets the port text of the given %URI to the given value.
 *
 * The %URI must have a non-<c>NULL</c> host set.
 *
 * Parameters <c>first</c> and <c>afterLast</c> must both be <c>NULL</c>
 * or non-<c>NULL</c> at the same time.
 *
 * The function may make the %URI own its memory if needed (if it is not already owned).
 *
 * For all return values but <c>URI_ERROR_MALLOC</c>, all-or-nothing behavior
 * can be expected, e.g. trying to apply a malformed value will leave the
 * %URI unchanged.
 *
 * @param uri        <b>INOUT</b>: %URI to modify
 * @param first      <b>IN</b>: Pointer to first character, can be <c>NULL</c>
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in, can be
 * <c>NULL</c>
 * @param memory     <b>IN</b>: Memory manager to use, <c>NULL</c> for default libc
 * @return           Error code or 0 on success
 *
 * @see uriIsWellFormedPortA
 * @see uriSetFragmentMmA
 * @see uriSetHostAutoMmA
 * @see uriSetHostIp4MmA
 * @see uriSetHostIp6MmA
 * @see uriSetHostIpFutureMmA
 * @see uriSetHostRegNameMmA
 * @see uriSetPortTextA
 * @see uriSetQueryMmA
 * @see uriSetSchemeMmA
 * @see uriSetUserInfoMmA
 * @since 0.9.9
 */
URI_PUBLIC int uriSetPortTextMmA(UriUriA * uri, const char * first,
                                       const char * afterLast,
                                       UriMemoryManager * memory);

/**
 * Sets the query of the given %URI to the given value.
 *
 * Parameters <c>first</c> and <c>afterLast</c> must both be <c>NULL</c>
 * or non-<c>NULL</c> at the same time.
 *
 * The function may make the %URI own its memory if needed (if it is not already owned).
 *
 * For all return values but <c>URI_ERROR_MALLOC</c>, all-or-nothing behavior
 * can be expected, e.g. trying to apply a malformed value will leave the
 * %URI unchanged.
 *
 * Uses default libc-based memory manager.
 *
 * @param uri        <b>INOUT</b>: %URI to modify
 * @param first      <b>IN</b>: Pointer to first character, can be <c>NULL</c>
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in, can be
 * <c>NULL</c>
 * @return           Error code or 0 on success
 *
 * @see uriIsWellFormedQueryA
 * @see uriSetFragmentA
 * @see uriSetHostAutoA
 * @see uriSetHostIp4A
 * @see uriSetHostIp6A
 * @see uriSetHostIpFutureA
 * @see uriSetHostRegNameA
 * @see uriSetPortTextA
 * @see uriSetQueryMmA
 * @see uriSetSchemeA
 * @see uriSetUserInfoA
 * @since 0.9.9
 */
URI_PUBLIC int uriSetQueryA(UriUriA * uri, const char * first,
                                  const char * afterLast);

/**
 * Sets the query of the given %URI to the given value.
 *
 * Parameters <c>first</c> and <c>afterLast</c> must both be <c>NULL</c>
 * or non-<c>NULL</c> at the same time.
 *
 * The function may make the %URI own its memory if needed (if it is not already owned).
 *
 * For all return values but <c>URI_ERROR_MALLOC</c>, all-or-nothing behavior
 * can be expected, e.g. trying to apply a malformed value will leave the
 * %URI unchanged.
 *
 * @param uri        <b>INOUT</b>: %URI to modify
 * @param first      <b>IN</b>: Pointer to first character, can be <c>NULL</c>
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in, can be
 * <c>NULL</c>
 * @param memory     <b>IN</b>: Memory manager to use, <c>NULL</c> for default libc
 * @return           Error code or 0 on success
 *
 * @see uriIsWellFormedQueryA
 * @see uriSetFragmentMmA
 * @see uriSetHostAutoMmA
 * @see uriSetHostIp4MmA
 * @see uriSetHostIp6MmA
 * @see uriSetHostIpFutureMmA
 * @see uriSetHostRegNameMmA
 * @see uriSetPortTextMmA
 * @see uriSetQueryA
 * @see uriSetSchemeMmA
 * @see uriSetUserInfoMmA
 * @since 0.9.9
 */
URI_PUBLIC int uriSetQueryMmA(UriUriA * uri, const char * first,
                                    const char * afterLast,
                                    UriMemoryManager * memory);

/**
 * Sets the scheme of the given %URI to the given value.
 *
 * Parameters <c>first</c> and <c>afterLast</c> must both be <c>NULL</c>
 * or non-<c>NULL</c> at the same time.
 *
 * The function may make the %URI own its memory if needed (if it is not already owned).
 *
 * For all return values but <c>URI_ERROR_MALLOC</c>, all-or-nothing behavior
 * can be expected, e.g. trying to apply a malformed value will leave the
 * %URI unchanged.
 *
 * Uses default libc-based memory manager.
 *
 * @param uri        <b>INOUT</b>: %URI to modify
 * @param first      <b>IN</b>: Pointer to first character, can be <c>NULL</c>
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in, can be
 * <c>NULL</c>
 * @return           Error code or 0 on success
 *
 * @see uriIsWellFormedSchemeA
 * @see uriSetFragmentA
 * @see uriSetHostAutoA
 * @see uriSetHostIp4A
 * @see uriSetHostIp6A
 * @see uriSetHostIpFutureA
 * @see uriSetHostRegNameA
 * @see uriSetPortTextA
 * @see uriSetQueryA
 * @see uriSetSchemeMmA
 * @see uriSetUserInfoA
 * @since 0.9.9
 */
URI_PUBLIC int uriSetSchemeA(UriUriA * uri, const char * first,
                                   const char * afterLast);

/**
 * Sets the scheme of the given %URI to the given value.
 *
 * Parameters <c>first</c> and <c>afterLast</c> must both be <c>NULL</c>
 * or non-<c>NULL</c> at the same time.
 *
 * The function may make the %URI own its memory if needed (if it is not already owned).
 *
 * For all return values but <c>URI_ERROR_MALLOC</c>, all-or-nothing behavior
 * can be expected, e.g. trying to apply a malformed value will leave the
 * %URI unchanged.
 *
 * @param uri        <b>INOUT</b>: %URI to modify
 * @param first      <b>IN</b>: Pointer to first character, can be <c>NULL</c>
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in, can be
 * <c>NULL</c>
 * @param memory     <b>IN</b>: Memory manager to use, <c>NULL</c> for default libc
 * @return           Error code or 0 on success
 *
 * @see uriIsWellFormedSchemeA
 * @see uriSetFragmentMmA
 * @see uriSetHostAutoMmA
 * @see uriSetHostIp4MmA
 * @see uriSetHostIp6MmA
 * @see uriSetHostIpFutureMmA
 * @see uriSetHostRegNameMmA
 * @see uriSetPortTextMmA
 * @see uriSetQueryMmA
 * @see uriSetSchemeA
 * @see uriSetUserInfoMmA
 * @since 0.9.9
 */
URI_PUBLIC int uriSetSchemeMmA(UriUriA * uri, const char * first,
                                     const char * afterLast,
                                     UriMemoryManager * memory);

/**
 * Sets the user info of the given %URI to the given value.
 *
 * The %URI must have a non-<c>NULL</c> host set.
 *
 * Parameters <c>first</c> and <c>afterLast</c> must both be <c>NULL</c>
 * or non-<c>NULL</c> at the same time.
 *
 * The function may make the %URI own its memory if needed (if it is not already owned).
 *
 * For all return values but <c>URI_ERROR_MALLOC</c>, all-or-nothing behavior
 * can be expected, e.g. trying to apply a malformed value will leave the
 * %URI unchanged.
 *
 * Uses default libc-based memory manager.
 *
 * @param uri        <b>INOUT</b>: %URI to modify
 * @param first      <b>IN</b>: Pointer to first character, can be <c>NULL</c>
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in, can be
 * <c>NULL</c>
 * @return           Error code or 0 on success
 *
 * @see uriIsWellFormedUserInfoA
 * @see uriSetFragmentA
 * @see uriSetHostAutoA
 * @see uriSetHostIp4A
 * @see uriSetHostIp6A
 * @see uriSetHostIpFutureA
 * @see uriSetHostRegNameA
 * @see uriSetPortTextA
 * @see uriSetQueryA
 * @see uriSetSchemeA
 * @see uriSetUserInfoMmA
 * @since 0.9.9
 */
URI_PUBLIC int uriSetUserInfoA(UriUriA * uri, const char * first,
                                     const char * afterLast);

/**
 * Sets the user info of the given %URI to the given value.
 *
 * The %URI must have a non-<c>NULL</c> host set.
 *
 * Parameters <c>first</c> and <c>afterLast</c> must both be <c>NULL</c>
 * or non-<c>NULL</c> at the same time.
 *
 * The function may make the %URI own its memory if needed (if it is not already owned).
 *
 * For all return values but <c>URI_ERROR_MALLOC</c>, all-or-nothing behavior
 * can be expected, e.g. trying to apply a malformed value will leave the
 * %URI unchanged.
 *
 * @param uri        <b>INOUT</b>: %URI to modify
 * @param first      <b>IN</b>: Pointer to first character, can be <c>NULL</c>
 * @param afterLast  <b>IN</b>: Pointer to character after the last one still in, can be
 * <c>NULL</c>
 * @param memory     <b>IN</b>: Memory manager to use, <c>NULL</c> for default libc
 * @return           Error code or 0 on success
 *
 * @see uriIsWellFormedUserInfoA
 * @see uriSetFragmentMmA
 * @see uriSetHostAutoMmA
 * @see uriSetHostIp4MmA
 * @see uriSetHostIp6MmA
 * @see uriSetHostIpFutureMmA
 * @see uriSetHostRegNameMmA
 * @see uriSetPortTextMmA
 * @see uriSetQueryMmA
 * @see uriSetSchemeMmA
 * @see uriSetUserInfoA
 * @since 0.9.9
 */
URI_PUBLIC int uriSetUserInfoMmA(UriUriA * uri, const char * first,
                                       const char * afterLast,
                                       UriMemoryManager * memory);

/**
 * Obtain the base runtime version of uriparser.
 *
 * The string returned is based on the compile time version
 * of uriparser.
 *
 * @note Distributors may have applied backports of security
 *       fixes (potentially with adjusting packaging version but often
 *       <em>without</em> adjusting runtime version)
 *       or even fully custom patches. As a result, the version string
 *       returned serves as nothing more than "based on that version",
 *       it does not guarantee equivalence to vanilla upstream releases
 *       or absence of additional downstream patches.
 *       It is nothing more than "a hint" and MUST NEVER be used to
 *       make decisions on in application code at runtime.
 *
 * @return Pointer to a read-only zero terminated version string
 *
 * @since 0.9.9
 */
URI_PUBLIC const char * uriBaseRuntimeVersionA(void);



/* ---- UriIp4.h ---- */
/**
 * @file UriIp4.h
 * Holds the IPv4 parser interface.
 * NOTE: This header includes itself twice.
 */

/* What encodings are enabled? */
#      define URI_IP4_TWICE_H_ANSI 1



/**
 * Converts an IPv4 text representation into four bytes.
 *
 * @param octetOutput  Output destination
 * @param first        First character of IPv4 text to parse
 * @param afterLast    Position to stop parsing at
 * @return Error code or 0 on success
 *
 * @see uriParseIpSixAddressA
 * @see uriParseIpSixAddressMmA
 */
URI_PUBLIC int uriParseIpFourAddressA(unsigned char * octetOutput,
                                            const char * first,
                                            const char * afterLast);



#endif /* PHL_URI_RFC3986_H */
