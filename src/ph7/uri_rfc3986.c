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
 * uriparser 1.0.2, the library php 8.5 bundles for Uri\Rfc3986\Uri: the sources php
 * builds that its glue reaches (parse, normalize, recompose, resolve, copy and the
 * component setters), char (ANSI) pass only, amalgamated into one unit with the
 * library's char/wchar_t templating resolved. See uri_rfc3986.h. The tiny build has
 * no Uri classes and compiles none of it.
 */
#ifndef PH7_DISABLE_BUILTIN_FUNC
#include "uri_rfc3986.h"
#if defined(_MSC_VER)
/* Vendored uriparser, kept as upstream wrote it. Under cl /W4 /WX two of its
 * idioms are fatal: URI_UNUSED() names a parameter gcc's attribute marks unused
 * and cl does not (C4100), and the toString writers add a size_t to an int
 * count that the line before each one has already bounded by INT_MAX (C4267). */
#pragma warning(disable:4100 4267)
#endif
#define URI_UT(x) x
/* ---- UriSets.h ---- */
/**
 * @file UriSets.h
 * Holds character set definitions.
 */

// NOTE: We cannot use a regular include-once guard here because the
//       file must support being included twice, e.g. from file UriParse.c.

// clang-format off
#  define URI_SET_DIGIT(ut)  ut('0'):   case ut('1'):  /* clang-format on */  case ut('2'):  case ut('3'):  case ut('4'):  case ut('5'):  case ut('6'):  case ut('7'):  case ut('8'):  case ut('9')

// clang-format off
#  define URI_SET_HEX_LETTER_LOWER(ut)  ut('a'):  case ut('b'):  /* clang-format on */  case ut('c'):  case ut('d'):  case ut('e'):  case ut('f')

// clang-format off
#  define URI_SET_HEX_LETTER_UPPER(ut)  ut('A'):  case ut('B'):  /* clang-format on */  case ut('C'):  case ut('D'):  case ut('E'):  case ut('F')

// clang-format off
#  define URI_SET_HEXDIG(ut)  URI_SET_DIGIT(ut):  case URI_SET_HEX_LETTER_LOWER(ut):  /* clang-format on */  case URI_SET_HEX_LETTER_UPPER(ut)

// clang-format off
#  define URI_SET_ALPHA(ut)  URI_SET_HEX_LETTER_UPPER(ut):  case URI_SET_HEX_LETTER_LOWER(ut):  /* clang-format on */  case ut('g'):  case ut('G'):  case ut('h'):  case ut('H'):  case ut('i'):  case ut('I'):  case ut('j'):  case ut('J'):  case ut('k'):  case ut('K'):  case ut('l'):  case ut('L'):  case ut('m'):  case ut('M'):  case ut('n'):  case ut('N'):  case ut('o'):  case ut('O'):  case ut('p'):  case ut('P'):  case ut('q'):  case ut('Q'):  case ut('r'):  case ut('R'):  case ut('s'):  case ut('S'):  case ut('t'):  case ut('T'):  case ut('u'):  case ut('U'):  case ut('v'):  case ut('V'):  case ut('w'):  case ut('W'):  case ut('x'):  case ut('X'):  case ut('y'):  case ut('Y'):  case ut('z'):  case ut('Z')

// clang-format off
#  define URI_SET_SUB_DELIMS(ut)  ut('!'):  case ut('$'):  /* clang-format on */  case ut('&'):  case ut('\''):  case ut('('):  case ut(')'):  case ut('*'):  case ut('+'):  case ut(','):  case ut(';'):  case ut('=')

// clang-format off
#  define URI_SET_UNRESERVED(ut)  URI_SET_ALPHA(ut):  case URI_SET_DIGIT(ut):  /* clang-format on */  case ut('-'):  case ut('.'):  case ut('_'):  case ut('~')

// clang-format off
#  define URI_SET_PCHAR_WITHOUT_PERCENT(ut)  URI_SET_UNRESERVED(ut):  case URI_SET_SUB_DELIMS(ut):  /* clang-format on */  case ut(':'):  case ut('@')

// clang-format off
#  define URI_SET_PCHAR(ut)  URI_SET_PCHAR_WITHOUT_PERCENT(ut):  case ut('%')
/* clang-format on */


/* ---- UriCommon.h ---- */
/* What encodings are enabled? */
#      define URI_COMMON_H_ANSI 1

#    include <stdbool.h>

/* Used to point to from empty path segments.
 * X.first and X.afterLast must be the same non-NULL value then. */
extern const char * const uriSafeToPointToA;
extern const char * const uriConstPwdA;
extern const char * const uriConstParentA;

void uriResetUriA(UriUriA * uri);

int uriFreeUriPathA(UriUriA * uri, UriMemoryManager * memory);

bool uriRangeEqualsA(const UriTextRangeA * a, const UriTextRangeA * b);

UriBool uriCopyRangeA(UriTextRangeA * destRange,
                            const UriTextRangeA * sourceRange,
                            UriMemoryManager * memory);
UriBool uriCopyRangeAsNeededA(UriTextRangeA * destRange,
                                    const UriTextRangeA * sourceRange,
                                    UriMemoryManager * memory);

UriBool uriRemoveDotSegmentsAbsoluteA(UriUriA * uri,
                                            UriMemoryManager * memory);
UriBool uriRemoveDotSegmentsExA(UriUriA * uri, UriBool relative,
                                      UriBool pathOwned, UriMemoryManager * memory);

unsigned char uriHexdigToIntA(char hexdig);
char uriHexToLetterExA(unsigned int value, UriBool uppercase);

UriBool uriCopyPathA(UriUriA * dest, const UriUriA * source,
                           UriMemoryManager * memory);
UriBool uriCopyAuthorityA(UriUriA * dest, const UriUriA * source,
                                UriMemoryManager * memory);

UriBool uriFixAmbiguityA(UriUriA * uri, UriMemoryManager * memory);
UriBool uriFixPathNoSchemeA(UriUriA * uri, UriMemoryManager * memory);
UriBool uriEnsureThatPathIsNotMistakenForHostA(UriUriA * uri,
                                                     UriMemoryManager * memory);
void uriFixEmptyTrailSegmentA(UriUriA * uri, UriMemoryManager * memory);


/* ---- UriMemory.h ---- */
#  define URI_MEMORY_H 1


#  define URI_CHECK_MEMORY_MANAGER(memory)  do {  if (memory == NULL) {  memory = &defaultMemoryManager;  } else if (uriMemoryManagerIsComplete(memory) != URI_TRUE) {  return URI_ERROR_MEMORY_MANAGER_INCOMPLETE;  }  } while (0)

#    define URIPARSER_EXTERN extern

URIPARSER_EXTERN UriMemoryManager defaultMemoryManager;

#  undef URIPARSER_EXTERN

UriBool uriMemoryManagerIsComplete(const UriMemoryManager * memory);


/* ---- UriCopy.h ---- */
/* What encodings are enabled? */
#      define URI_COPY_H_ANSI 1

int uriCopyUriMmA(UriUriA * destUri, const UriUriA * sourceUri,
                        UriMemoryManager * memory);
int uriCopyUriA(UriUriA * destUri, const UriUriA * sourceUri);


/* ---- UriIp4Base.h ---- */
#  define URI_IP4_BASE_H 1

typedef struct UriIp4ParserStruct {
    unsigned char stackCount;
    unsigned char stackOne;
    unsigned char stackTwo;
    unsigned char stackThree;
} UriIp4Parser;

void uriPushToStack(UriIp4Parser * parser, unsigned char digit);
void uriStackToOctet(UriIp4Parser * parser, unsigned char * octet);


/* ---- UriParseBase.h ---- */
#  define URI_PARSE_BASE_H 1


void uriWriteQuadToDoubleByte(const unsigned char * hexDigits, int digitCount,
                              unsigned char * output);
unsigned char uriGetOctetValue(const unsigned char * digits, int digitCount);


/* ---- UriNormalizeBase.h ---- */
#  define URI_NORMALIZE_BASE_H 1


UriBool uriIsUnreserved(int code);


/* ---- UriNormalize.h ---- */
/* What encodings are enabled? */
#      define URI_NORMALIZE_H_ANSI 1

void uriPreventLeakageA(UriUriA * uri, unsigned int revertMask,
                              UriMemoryManager * memory);


/* ---- UriSetHostBase.h ---- */
#  define URI_SET_HOST_BASE_H 1

typedef enum UriHostTypeEnum {
    URI_HOST_TYPE_IP4,
    URI_HOST_TYPE_IP6,
    URI_HOST_TYPE_IPFUTURE,
    URI_HOST_TYPE_REGNAME
} UriHostType;


/* ---- UriSetHostCommon.h ---- */
/* What encodings are enabled? */
#      define URI_SET_HOST_COMMON_H_ANSI 1

int uriInternalSetHostMmA(UriUriA * uri, UriHostType hostType,
                                const char * first, const char * afterLast,
                                UriMemoryManager * memory);


/* ---- UriMemory.c ---- */
/**
 * @file UriMemory.c
 * Holds memory manager implementation.
 */



#include <errno.h>
#include <stdlib.h>


#define URI_MAX(a, b) (((a) > (b)) ? (a) : (b))

/* NOTE: This intends to mimic MALLOC_ALIGNMENT of glibc */
#define URI_MALLOC_ALIGNMENT URI_MAX(2 * sizeof(size_t), sizeof(long double))

#define URI_MALLOC_PADDING (URI_MALLOC_ALIGNMENT - sizeof(size_t))

#define URI_CHECK_ALLOC_OVERFLOW(total_size, nmemb, size)  do {  /* check for unsigned overflow */  if ((nmemb != 0) && (total_size / nmemb != size)) {  errno = ENOMEM;  return NULL;  }  } while (0)

static void * uriDefaultMalloc(UriMemoryManager * URI_UNUSED(memory), size_t size) {
    return malloc(size);
}

static void * uriDefaultCalloc(UriMemoryManager * URI_UNUSED(memory), size_t nmemb,
                               size_t size) {
    return calloc(nmemb, size);
}

static void * uriDefaultRealloc(UriMemoryManager * URI_UNUSED(memory), void * ptr,
                                size_t size) {
    return realloc(ptr, size);
}

static void * uriDefaultReallocarray(UriMemoryManager * URI_UNUSED(memory), void * ptr,
                                     size_t nmemb, size_t size) {
    const size_t total_size = nmemb * size;

    URI_CHECK_ALLOC_OVERFLOW(total_size, nmemb, size); /* may return */

    return realloc(ptr, total_size);
}

static void uriDefaultFree(UriMemoryManager * URI_UNUSED(memory), void * ptr) {
    free(ptr);
}

UriBool uriMemoryManagerIsComplete(const UriMemoryManager * memory) {
    return (memory && memory->malloc && memory->calloc && memory->realloc
            && memory->reallocarray && memory->free)
               ? URI_TRUE
               : URI_FALSE;
}

void * uriEmulateCalloc(UriMemoryManager * memory, size_t nmemb, size_t size) {
    void * buffer;
    const size_t total_size = nmemb * size;

    if (memory == NULL) {
        errno = EINVAL;
        return NULL;
    }

    URI_CHECK_ALLOC_OVERFLOW(total_size, nmemb, size); /* may return */

    buffer = memory->malloc(memory, total_size);
    if (buffer == NULL) {
        /* errno set by malloc */
        return NULL;
    }
    memset(buffer, 0, total_size);
    return buffer;
}

void * uriEmulateReallocarray(UriMemoryManager * memory, void * ptr, size_t nmemb,
                              size_t size) {
    const size_t total_size = nmemb * size;

    if (memory == NULL) {
        errno = EINVAL;
        return NULL;
    }

    URI_CHECK_ALLOC_OVERFLOW(total_size, nmemb, size); /* may return */

    return memory->realloc(memory, ptr, total_size);
}

static void * uriDecorateMalloc(UriMemoryManager * memory, size_t size) {
    UriMemoryManager * backend;
    const size_t extraBytes = sizeof(size_t) + URI_MALLOC_PADDING;
    void * buffer;

    if (memory == NULL) {
        errno = EINVAL;
        return NULL;
    }

    /* check for unsigned overflow */
    if (size > ((size_t)-1) - extraBytes) {
        errno = ENOMEM;
        return NULL;
    }

    backend = (UriMemoryManager *)memory->userData;
    if (backend == NULL) {
        errno = EINVAL;
        return NULL;
    }

    buffer = backend->malloc(backend, extraBytes + size);
    if (buffer == NULL) {
        return NULL;
    }

    *(size_t *)buffer = size;

    return (char *)buffer + extraBytes;
}

static void * uriDecorateRealloc(UriMemoryManager * memory, void * ptr, size_t size) {
    void * newBuffer;
    size_t prevSize;

    if (memory == NULL) {
        errno = EINVAL;
        return NULL;
    }

    /* man realloc: "If ptr is NULL, then the call is equivalent to
     * malloc(size), for *all* values of size" */
    if (ptr == NULL) {
        return memory->malloc(memory, size);
    }

    /* man realloc: "If size is equal to zero, and ptr is *not* NULL,
     * then the call is equivalent to free(ptr)." */
    if (size == 0) {
        memory->free(memory, ptr);
        return NULL;
    }

    prevSize = *((size_t *)((char *)ptr - sizeof(size_t) - URI_MALLOC_PADDING));

    /* Anything to do? */
    /* mull-ignore-next cxx_le_to_lt */
    if (size <= prevSize) {
        return ptr;
    }

    newBuffer = memory->malloc(memory, size);
    if (newBuffer == NULL) {
        /* errno set by malloc */
        return NULL;
    }

    memcpy(newBuffer, ptr, prevSize);

    memory->free(memory, ptr);

    return newBuffer;
}

static void uriDecorateFree(UriMemoryManager * memory, void * ptr) {
    UriMemoryManager * backend;

    if ((ptr == NULL) || (memory == NULL)) {
        return;
    }

    backend = (UriMemoryManager *)memory->userData;
    if (backend == NULL) {
        return;
    }

    backend->free(backend, (char *)ptr - sizeof(size_t) - URI_MALLOC_PADDING);
}

int uriCompleteMemoryManager(UriMemoryManager * memory, UriMemoryManager * backend) {
    if ((memory == NULL) || (backend == NULL)) {
        return URI_ERROR_NULL;
    }

    if ((backend->malloc == NULL) || (backend->free == NULL)) {
        return URI_ERROR_MEMORY_MANAGER_INCOMPLETE;
    }

    memory->calloc = uriEmulateCalloc;
    memory->reallocarray = uriEmulateReallocarray;

    memory->malloc = uriDecorateMalloc;
    memory->realloc = uriDecorateRealloc;
    memory->free = uriDecorateFree;

    memory->userData = backend;

    return URI_SUCCESS;
}

/* mull-off */
int uriTestMemoryManagerEx(UriMemoryManager * memory, UriBool challengeAlignment) {
    const size_t mallocSize = 7;
    const size_t callocNmemb = 3;
    const size_t callocSize = 5;
    const size_t callocTotalSize = callocNmemb * callocSize;
    const size_t reallocSize = 11;
    const size_t reallocarrayNmemb = 5;
    const size_t reallocarraySize = 7;
    const size_t reallocarrayTotal = reallocarrayNmemb * reallocarraySize;
    size_t index;
    char * buffer;

    if (memory == NULL) {
        return URI_ERROR_NULL;
    }

    if (uriMemoryManagerIsComplete(memory) != URI_TRUE) {
        return URI_ERROR_MEMORY_MANAGER_INCOMPLETE;
    }

    /* malloc + free*/
    buffer = memory->malloc(memory, mallocSize);
    if (buffer == NULL) {
        return URI_ERROR_MEMORY_MANAGER_FAULTY;
    }
    buffer[mallocSize - 1] = '\xF1';
    memory->free(memory, buffer);
    buffer = NULL;

    /* calloc + free */
    buffer = memory->calloc(memory, callocNmemb, callocSize);
    if (buffer == NULL) {
        return URI_ERROR_MEMORY_MANAGER_FAULTY;
    }
    for (index = 0; index < callocTotalSize; index++) { /* all zeros? */
        if (buffer[index] != '\0') {
            return URI_ERROR_MEMORY_MANAGER_FAULTY;
        }
    }
    buffer[callocTotalSize - 1] = '\xF2';
    memory->free(memory, buffer);
    buffer = NULL;

    /* malloc + realloc + free */
    buffer = memory->malloc(memory, mallocSize);
    if (buffer == NULL) {
        return URI_ERROR_MEMORY_MANAGER_FAULTY;
    }
    for (index = 0; index < mallocSize; index++) {
        buffer[index] = '\xF3';
    }
    buffer = memory->realloc(memory, buffer, reallocSize);
    if (buffer == NULL) {
        return URI_ERROR_MEMORY_MANAGER_FAULTY;
    }
    for (index = 0; index < mallocSize; index++) { /* previous content? */
        if (buffer[index] != '\xF3') {
            return URI_ERROR_MEMORY_MANAGER_FAULTY;
        }
    }
    buffer[reallocSize - 1] = '\xF4';
    memory->free(memory, buffer);
    buffer = NULL;

    /* malloc + realloc ptr!=NULL size==0 (equals free) */
    buffer = memory->malloc(memory, mallocSize);
    if (buffer == NULL) {
        return URI_ERROR_MEMORY_MANAGER_FAULTY;
    }
    buffer[mallocSize - 1] = '\xF5';
    memory->realloc(memory, buffer, 0);
    buffer = NULL;

    /* realloc ptr==NULL size!=0 (equals malloc) + free */
    buffer = memory->realloc(memory, NULL, mallocSize);
    if (buffer == NULL) {
        return URI_ERROR_MEMORY_MANAGER_FAULTY;
    }
    buffer[mallocSize - 1] = '\xF6';
    memory->free(memory, buffer);
    buffer = NULL;

    /* realloc ptr==NULL size==0 (equals malloc) + free */
    buffer = memory->realloc(memory, NULL, 0);
    if (buffer != NULL) {
        memory->free(memory, buffer);
        buffer = NULL;
    }

    /* malloc + reallocarray + free */
    buffer = memory->malloc(memory, mallocSize);
    if (buffer == NULL) {
        return URI_ERROR_MEMORY_MANAGER_FAULTY;
    }
    for (index = 0; index < mallocSize; index++) {
        buffer[index] = '\xF7';
    }
    buffer = memory->reallocarray(memory, buffer, reallocarrayNmemb, reallocarraySize);
    if (buffer == NULL) {
        return URI_ERROR_MEMORY_MANAGER_FAULTY;
    }
    for (index = 0; index < mallocSize; index++) { /* previous content? */
        if (buffer[index] != '\xF7') {
            return URI_ERROR_MEMORY_MANAGER_FAULTY;
        }
    }
    buffer[reallocarrayTotal - 1] = '\xF8';
    memory->free(memory, buffer);
    buffer = NULL;

    /* malloc + reallocarray ptr!=NULL nmemb==0 size!=0 (equals free) */
    buffer = memory->malloc(memory, mallocSize);
    if (buffer == NULL) {
        return URI_ERROR_MEMORY_MANAGER_FAULTY;
    }
    buffer[mallocSize - 1] = '\xF9';
    memory->reallocarray(memory, buffer, 0, reallocarraySize);
    buffer = NULL;

    /* malloc + reallocarray ptr!=NULL nmemb!=0 size==0 (equals free) */
    buffer = memory->malloc(memory, mallocSize);
    if (buffer == NULL) {
        return URI_ERROR_MEMORY_MANAGER_FAULTY;
    }
    buffer[mallocSize - 1] = '\xFA';
    memory->reallocarray(memory, buffer, reallocarrayNmemb, 0);
    buffer = NULL;

    /* malloc + reallocarray ptr!=NULL nmemb==0 size==0 (equals free) */
    buffer = memory->malloc(memory, mallocSize);
    if (buffer == NULL) {
        return URI_ERROR_MEMORY_MANAGER_FAULTY;
    }
    buffer[mallocSize - 1] = '\xFB';
    memory->reallocarray(memory, buffer, 0, 0);
    buffer = NULL;

    /* reallocarray ptr==NULL nmemb!=0 size!=0 (equals malloc) + free */
    buffer = memory->reallocarray(memory, NULL, callocNmemb, callocSize);
    if (buffer == NULL) {
        return URI_ERROR_MEMORY_MANAGER_FAULTY;
    }
    buffer[callocTotalSize - 1] = '\xFC';
    memory->free(memory, buffer);
    buffer = NULL;

    /* reallocarray ptr==NULL nmemb==0 size!=0 (equals malloc) + free */
    buffer = memory->reallocarray(memory, NULL, 0, callocSize);
    if (buffer != NULL) {
        memory->free(memory, buffer);
        buffer = NULL;
    }

    /* reallocarray ptr==NULL nmemb!=0 size==0 (equals malloc) + free */
    buffer = memory->reallocarray(memory, NULL, callocNmemb, 0);
    if (buffer != NULL) {
        memory->free(memory, buffer);
        buffer = NULL;
    }

    /* reallocarray ptr==NULL nmemb==0 size==0 (equals malloc) + free */
    buffer = memory->reallocarray(memory, NULL, 0, 0);
    if (buffer != NULL) {
        memory->free(memory, buffer);
        buffer = NULL;
    }

    /* challenge pointer alignment */
    if (challengeAlignment == URI_TRUE) {
        long double * ptr = memory->malloc(memory, 4 * sizeof(long double));
        if (ptr != NULL) {
            ptr[0] = 0.0L;
            ptr[1] = 1.1L;
            ptr[2] = 2.2L;
            ptr[3] = 3.3L;

            long double * const ptrNew =
                memory->realloc(memory, ptr, 8 * sizeof(long double));
            if (ptrNew != NULL) {
                ptr = ptrNew;
                ptr[4] = 4.4L;
                ptr[5] = 5.5L;
                ptr[6] = 6.6L;
                ptr[7] = 7.7L;
            }

            memory->free(memory, ptr);
        }
    }

    return URI_SUCCESS;
}
/* mull-on */

int uriTestMemoryManager(UriMemoryManager * memory) {
    return uriTestMemoryManagerEx(memory, /*challengeAlignment=*/URI_FALSE);
}

/*extern*/ UriMemoryManager defaultMemoryManager = {
    uriDefaultMalloc,       uriDefaultCalloc, uriDefaultRealloc,
    uriDefaultReallocarray, uriDefaultFree,   NULL /* userData */
};

/* ---- UriCommon.c ---- */
/* What encodings are enabled? */


#  include <assert.h>
#  include <stddef.h>
#  include <stdint.h>  // SIZE_MAX

/*extern*/ const char * const uriSafeToPointToA = "X";
/*extern*/ const char * const uriConstPwdA = ".";
/*extern*/ const char * const uriConstParentA = "..";

void uriResetUriA(UriUriA * uri) {
    if (uri == NULL) {
        return;
    }
    memset(uri, 0, sizeof(UriUriA));
}

int uriFreeUriPathA(UriUriA * uri, UriMemoryManager * memory) {
    assert(uri != NULL);
    assert(memory != NULL);

    if (uri->pathHead != NULL) {
        UriPathSegmentA * segWalk = uri->pathHead;
        while (segWalk != NULL) {
            UriPathSegmentA * const next = segWalk->next;
            if ((uri->owner == URI_TRUE)
                && (segWalk->text.first != segWalk->text.afterLast)) {
                memory->free(memory, (char *)segWalk->text.first);
            }
            segWalk->text.first = NULL;
            segWalk->text.afterLast = NULL;
            segWalk->next = NULL;
            memory->free(memory, segWalk);
            segWalk = next;
        }
        uri->pathHead = NULL;
        uri->pathTail = NULL;
    }

    return URI_SUCCESS;
}

/* Compares two text ranges for equal text content */
bool uriRangeEqualsA(const UriTextRangeA * a, const UriTextRangeA * b) {
    /* NOTE: Both NULL means equal! */
    if ((a == NULL) || (b == NULL)) {
        return a == b;
    }

    /* NOTE: Both NULL means equal! */
    if ((a->first == NULL) || (b->first == NULL)) {
        return a->first == b->first;
    }

    const size_t lenA = a->afterLast - a->first;
    const size_t lenB = b->afterLast - b->first;

    if (lenA != lenB) {
        return false;
    }

    return strncmp(a->first, b->first, lenA) == 0;
}

UriBool uriCopyRangeA(UriTextRangeA * destRange,
                            const UriTextRangeA * sourceRange,
                            UriMemoryManager * memory) {
    const size_t lenInChars = sourceRange->afterLast - sourceRange->first;
    if (lenInChars > SIZE_MAX / sizeof(char)) {  // detect integer overflow
        return URI_FALSE;
    }
    const size_t lenInBytes = lenInChars * sizeof(char);
    char * dup = memory->malloc(memory, lenInBytes);
    if (dup == NULL) {
        return URI_FALSE;
    }
    memcpy(dup, sourceRange->first, lenInBytes);
    destRange->first = dup;
    destRange->afterLast = dup + lenInChars;

    return URI_TRUE;
}

UriBool uriCopyRangeAsNeededA(UriTextRangeA * destRange,
                                    const UriTextRangeA * sourceRange,
                                    UriMemoryManager * memory) {
    if (sourceRange->first == NULL) {
        destRange->first = NULL;
        destRange->afterLast = NULL;
    } else if (sourceRange->first == sourceRange->afterLast) {
        destRange->first = uriSafeToPointToA;
        destRange->afterLast = uriSafeToPointToA;
    } else {
        return uriCopyRangeA(destRange, sourceRange, memory);
    }

    return URI_TRUE;
}

UriBool uriRemoveDotSegmentsExA(UriUriA * uri, UriBool relative,
                                      UriBool pathOwned, UriMemoryManager * memory) {
    UriPathSegmentA * walker;
    if ((uri == NULL) || (uri->pathHead == NULL)) {
        return URI_TRUE;
    }

    walker = uri->pathHead;
    walker->reserved = NULL; /* Prev pointer */
    do {
        UriBool removeSegment = URI_FALSE;
        const size_t len = walker->text.afterLast - walker->text.first;
        switch (len) {
        case 1:
            if ((walker->text.first)[0] == '.') {
                /* "." segment -> remove if not essential */
                UriPathSegmentA * const prev = walker->reserved;
                UriPathSegmentA * const nextBackup = walker->next;

                /*
                 * Is this dot segment essential,
                 * i.e. is there a chance of changing semantics by dropping this dot
                 * segment?
                 *
                 * For example, changing "./http://foo" into "http://foo" would change
                 * semantics and hence the dot segment is essential to that case and
                 * cannot be removed.
                 *
                 * Other examples that would change semantics are:
                 * - cutting "/.//" down to "//"
                 * - cutting "scheme:/.//" down to "scheme://".
                 */
                removeSegment = URI_TRUE;
                if ((walker == uri->pathHead) && (walker->next != NULL)) {
                    /* Detect case "/.//" (with or without scheme) */
                    if ((walker->next->text.first == walker->next->text.afterLast)
                        && (uriHasHostA(uri) == URI_FALSE)) {
                        removeSegment = URI_FALSE;
                        /* Detect case "./withcolon:" */
                    } else if (relative) {
                        const char * ch = walker->next->text.first;
                        for (; ch < walker->next->text.afterLast; ch++) {
                            if (*ch == ':') {
                                removeSegment = URI_FALSE;
                                break;
                            }
                        }
                    }
                }

                if (removeSegment) {
                    /* .. then let's go remove that segment. */
                    /* Last segment? */
                    if (walker->next != NULL) {
                        /* Not last segment, i.e. first or middle segment
                         * OLD: (prev|NULL) <- walker <- next
                         * NEW: (prev|NULL) <----------- next */
                        walker->next->reserved = prev;

                        if (prev == NULL) {
                            /* First but not last segment
                             * OLD: head -> walker -> next
                             * NEW: head -----------> next */
                            uri->pathHead = walker->next;
                        } else {
                            /* Middle segment
                             * OLD: prev -> walker -> next
                             * NEW: prev -----------> next */
                            prev->next = walker->next;
                        }

                        if (pathOwned && (walker->text.first != walker->text.afterLast)) {
                            memory->free(memory, (char *)walker->text.first);
                        }
                        memory->free(memory, walker);
                    } else {
                        /* Last segment */
                        if (pathOwned && (walker->text.first != walker->text.afterLast)) {
                            memory->free(memory, (char *)walker->text.first);
                        }

                        if (prev == NULL) {
                            /* Last and first */
                            if (uriHasHostA(uri)) {
                                /* Replace "." with empty segment to represent trailing
                                 * slash */
                                walker->text.first = uriSafeToPointToA;
                                walker->text.afterLast = uriSafeToPointToA;
                            } else {
                                memory->free(memory, walker);

                                uri->pathHead = NULL;
                                uri->pathTail = NULL;
                            }
                        } else {
                            /* Last but not first, replace "." with empty segment to
                             * represent trailing slash */
                            walker->text.first = uriSafeToPointToA;
                            walker->text.afterLast = uriSafeToPointToA;
                        }
                    }

                    walker = nextBackup;
                }
            }
            break;

        case 2:
            if (((walker->text.first)[0] == '.')
                && ((walker->text.first)[1] == '.')) {
                /* Path ".." -> remove this and the previous segment */
                UriPathSegmentA * const prev = walker->reserved;
                UriPathSegmentA * prevPrev;
                UriPathSegmentA * const nextBackup = walker->next;

                removeSegment = URI_TRUE;
                if (relative) {
                    if (prev == NULL) {
                        /* We cannot remove traversal beyond because the
                         * URI is relative and may be resolved later.
                         * So we can simplify "a/../b/d" to "b/d" but
                         * we cannot simplify "../b/d" (outside of reference resolution).
                         */
                        removeSegment = URI_FALSE;
                    } else if ((prev != NULL)
                               && ((prev->text.afterLast - prev->text.first) == 2)
                               && ((prev->text.first)[0] == '.')
                               && ((prev->text.first)[1] == '.')) {
                        /* We need to protect against mis-simplifying "a/../../b" to
                         * "a/b". */
                        removeSegment = URI_FALSE;
                    }
                }

                if (removeSegment) {
                    if (prev != NULL) {
                        /* Not first segment */
                        prevPrev = prev->reserved;
                        if (prevPrev != NULL) {
                            /* Not even prev is the first one
                             * OLD: prevPrev -> prev -> walker -> (next|NULL)
                             * NEW: prevPrev -------------------> (next|NULL) */
                            prevPrev->next = walker->next;
                            if (walker->next != NULL) {
                                /* Update parent relationship as well
                                 * OLD: prevPrev <- prev <- walker <- next
                                 * NEW: prevPrev <------------------- next */
                                walker->next->reserved = prevPrev;
                            } else {
                                /* Last segment -> insert "" segment to represent trailing
                                 * slash, update tail */
                                UriPathSegmentA * const segment = memory->calloc(
                                    memory, 1, sizeof(UriPathSegmentA));
                                if (segment == NULL) {
                                    if (pathOwned
                                        && (walker->text.first
                                            != walker->text.afterLast)) {
                                        memory->free(memory,
                                                     (char *)walker->text.first);
                                    }
                                    memory->free(memory, walker);

                                    if (pathOwned
                                        && (prev->text.first != prev->text.afterLast)) {
                                        memory->free(memory,
                                                     (char *)prev->text.first);
                                    }
                                    memory->free(memory, prev);

                                    return URI_FALSE; /* Raises malloc error */
                                }
                                segment->text.first = uriSafeToPointToA;
                                segment->text.afterLast = uriSafeToPointToA;
                                prevPrev->next = segment;
                                uri->pathTail = segment;
                            }

                            if (pathOwned
                                && (walker->text.first != walker->text.afterLast)) {
                                memory->free(memory, (char *)walker->text.first);
                            }
                            memory->free(memory, walker);

                            if (pathOwned && (prev->text.first != prev->text.afterLast)) {
                                memory->free(memory, (char *)prev->text.first);
                            }
                            memory->free(memory, prev);

                            walker = nextBackup;
                        } else {
                            /* Prev is the first segment */
                            if (walker->next != NULL) {
                                uri->pathHead = walker->next;
                                walker->next->reserved = NULL;

                                if (pathOwned
                                    && (walker->text.first != walker->text.afterLast)) {
                                    memory->free(memory, (char *)walker->text.first);
                                }
                                memory->free(memory, walker);
                            } else {
                                /* Reuse segment for "" path segment to represent trailing
                                 * slash, update tail */
                                UriPathSegmentA * const segment = walker;
                                if (pathOwned
                                    && (segment->text.first != segment->text.afterLast)) {
                                    memory->free(memory, (char *)segment->text.first);
                                }
                                segment->text.first = uriSafeToPointToA;
                                segment->text.afterLast = uriSafeToPointToA;
                                uri->pathHead = segment;
                                uri->pathTail = segment;
                            }

                            if (pathOwned && (prev->text.first != prev->text.afterLast)) {
                                memory->free(memory, (char *)prev->text.first);
                            }
                            memory->free(memory, prev);

                            walker = nextBackup;
                        }
                    } else {
                        UriPathSegmentA * const anotherNextBackup = walker->next;
                        int freeWalker = URI_TRUE;

                        /* First segment */
                        if (walker->next != NULL) {
                            /* First segment of multiple -> update head
                             * OLD: head -> walker -> next
                             * NEW: head -----------> next */
                            uri->pathHead = walker->next;

                            /* Update parent link as well
                             * OLD: head <- walker <- next
                             * NEW: head <----------- next */
                            walker->next->reserved = NULL;
                        } else {
                            if (uri->absolutePath) {
                                /* First and only segment -> update head
                                 * OLD: head -> walker -> NULL
                                 * NEW: head -----------> NULL */
                                uri->pathHead = NULL;

                                /* Last segment -> update tail
                                 * OLD: tail -> walker
                                 * NEW: tail -> NULL */
                                uri->pathTail = NULL;
                            } else {
                                /* Reuse segment for "" path segment to represent trailing
                                 * slash, then update head and tail */
                                if (pathOwned
                                    && (walker->text.first != walker->text.afterLast)) {
                                    memory->free(memory, (char *)walker->text.first);
                                }
                                walker->text.first = uriSafeToPointToA;
                                walker->text.afterLast = uriSafeToPointToA;
                                freeWalker = URI_FALSE;
                            }
                        }

                        if (freeWalker) {
                            if (pathOwned
                                && (walker->text.first != walker->text.afterLast)) {
                                memory->free(memory, (char *)walker->text.first);
                            }
                            memory->free(memory, walker);
                        }

                        walker = anotherNextBackup;
                    }
                }
            }
            break;
        } /* end of switch */

        if (!removeSegment) {
            /* .. then let's move to the next element, and start again. */
            if (walker->next != NULL) {
                walker->next->reserved = walker;
            } else {
                /* Last segment -> update tail */
                uri->pathTail = walker;
            }
            walker = walker->next;
        }
    } while (walker != NULL);

    return URI_TRUE;
}

/* Properly removes "." and ".." path segments */
UriBool uriRemoveDotSegmentsAbsoluteA(UriUriA * uri,
                                            UriMemoryManager * memory) {
    const UriBool ABSOLUTE = URI_FALSE;
    if (uri == NULL) {
        return URI_TRUE;
    }
    return uriRemoveDotSegmentsExA(uri, ABSOLUTE, uri->owner, memory);
}

unsigned char uriHexdigToIntA(char hexdig) {
    switch (hexdig) {
    case URI_SET_DIGIT(URI_UT):
        return (unsigned char)(9 + hexdig - '9');
    case URI_SET_HEX_LETTER_LOWER(URI_UT):
        return (unsigned char)(15 + hexdig - 'f');
    case URI_SET_HEX_LETTER_UPPER(URI_UT):
        return (unsigned char)(15 + hexdig - 'F');

    default:
        return 0;
    }
}

char uriHexToLetterExA(unsigned int value, UriBool uppercase) {
    switch (value) {
    case 0:
        return '0';
    case 1:
        return '1';
    case 2:
        return '2';
    case 3:
        return '3';
    case 4:
        return '4';
    case 5:
        return '5';
    case 6:
        return '6';
    case 7:
        return '7';
    case 8:
        return '8';
    case 9:
        return '9';

    case 10:
        return (uppercase == URI_TRUE) ? 'A' : 'a';
    case 11:
        return (uppercase == URI_TRUE) ? 'B' : 'b';
    case 12:
        return (uppercase == URI_TRUE) ? 'C' : 'c';
    case 13:
        return (uppercase == URI_TRUE) ? 'D' : 'd';
    case 14:
        return (uppercase == URI_TRUE) ? 'E' : 'e';
    default:
        return (uppercase == URI_TRUE) ? 'F' : 'f';
    }
}

/* Checks if a URI has the host component set. */
UriBool uriHasHostA(const UriUriA * uri) {
    /* NOTE: .hostData.ipFuture.first is not being checked,   *
     *       because we do check .hostText.first and          *
     *       .hostData.ipFuture.first has to be identical to  *
     *       .hostText.first if set, and hence there is       *
     *       no more information to be gained.                */
    return (uri != NULL)
           && ((uri->hostText.first != NULL) || (uri->hostData.ip4 != NULL)
               || (uri->hostData.ip6 != NULL));
}

/* Copies the path segment list from one URI to another. */
UriBool uriCopyPathA(UriUriA * dest, const UriUriA * source,
                           UriMemoryManager * memory) {
    if (source->pathHead == NULL) {
        /* No path component */
        dest->pathHead = NULL;
        dest->pathTail = NULL;
    } else {
        /* Copy list but not the text contained */
        UriPathSegmentA * sourceWalker = source->pathHead;
        UriPathSegmentA * destPrev = NULL;
        do {
            UriPathSegmentA * cur =
                memory->malloc(memory, sizeof(UriPathSegmentA));
            if (cur == NULL) {
                /* Fix broken list */
                if (destPrev != NULL) {
                    destPrev->next = NULL;
                }
                return URI_FALSE; /* Raises malloc error */
            }

            /* From this functions usage we know that *
             * the dest URI cannot be uri->owner      */
            cur->text = sourceWalker->text;
            if (destPrev == NULL) {
                /* First segment ever */
                dest->pathHead = cur;
            } else {
                destPrev->next = cur;
            }
            destPrev = cur;
            sourceWalker = sourceWalker->next;
        } while (sourceWalker != NULL);
        dest->pathTail = destPrev;
        dest->pathTail->next = NULL;
    }

    dest->absolutePath = source->absolutePath;
    return URI_TRUE;
}

/* Copies the authority part of an URI over to another. */
UriBool uriCopyAuthorityA(UriUriA * dest, const UriUriA * source,
                                UriMemoryManager * memory) {
    /* From this functions usage we know that *
     * the dest URI cannot be uri->owner      */

    /* Copy userInfo */
    dest->userInfo = source->userInfo;

    /* Copy hostText */
    dest->hostText = source->hostText;

    /* Copy hostData */
    if (source->hostData.ip4 != NULL) {
        dest->hostData.ip4 = memory->malloc(memory, sizeof(UriIp4));
        if (dest->hostData.ip4 == NULL) {
            return URI_FALSE; /* Raises malloc error */
        }
        *(dest->hostData.ip4) = *(source->hostData.ip4);
        dest->hostData.ip6 = NULL;
        dest->hostData.ipFuture.first = NULL;
        dest->hostData.ipFuture.afterLast = NULL;
    } else if (source->hostData.ip6 != NULL) {
        dest->hostData.ip4 = NULL;
        dest->hostData.ip6 = memory->malloc(memory, sizeof(UriIp6));
        if (dest->hostData.ip6 == NULL) {
            return URI_FALSE; /* Raises malloc error */
        }
        *(dest->hostData.ip6) = *(source->hostData.ip6);
        dest->hostData.ipFuture.first = NULL;
        dest->hostData.ipFuture.afterLast = NULL;
    } else {
        dest->hostData.ip4 = NULL;
        dest->hostData.ip6 = NULL;
        dest->hostData.ipFuture = source->hostData.ipFuture;
    }

    /* Copy portText */
    dest->portText = source->portText;

    return URI_TRUE;
}

UriBool uriFixAmbiguityA(UriUriA * uri, UriMemoryManager * memory) {
    UriPathSegmentA * segment;

    if (/* Case 1: absolute path, empty first segment */
        (uri->absolutePath && (uri->pathHead != NULL)
         && (uri->pathHead->text.afterLast == uri->pathHead->text.first))

        /* Case 2: relative path, empty first and second segment */
        || (!uri->absolutePath && (uri->pathHead != NULL) && (uri->pathHead->next != NULL)
            && (uri->pathHead->text.afterLast == uri->pathHead->text.first)
            && (uri->pathHead->next->text.afterLast
                == uri->pathHead->next->text.first))) {
        /* NOOP */
    } else {
        return URI_TRUE;
    }

    segment = memory->malloc(memory, 1 * sizeof(UriPathSegmentA));
    if (segment == NULL) {
        return URI_FALSE; /* Raises malloc error */
    }

    /* Insert "." segment in front */
    segment->next = uri->pathHead;
    segment->text.first = uriConstPwdA;
    segment->text.afterLast = uriConstPwdA + 1;
    uri->pathHead = segment;
    return URI_TRUE;
}

static UriBool uriPrependNewDotSegmentA(UriUriA * uri,
                                              UriMemoryManager * memory) {
    assert(uri != NULL);
    assert(memory != NULL);

    UriPathSegmentA * const segment =
        memory->malloc(memory, 1 * sizeof(UriPathSegmentA));

    if (segment == NULL) {
        return URI_FALSE; /* i.e. raise malloc error */
    }

    segment->next = uri->pathHead;

    UriTextRangeA dotRange;
    dotRange.first = uriConstPwdA;
    dotRange.afterLast = uriConstPwdA + 1;

    if (uri->owner == URI_TRUE) {
        if (uriCopyRangeA(&(segment->text), &dotRange, memory) == URI_FALSE) {
            memory->free(memory, segment);
            return URI_FALSE; /* i.e. raise malloc error */
        }
    } else {
        segment->text = dotRange; /* copies all members */
    }

    uri->pathHead = segment;

    return URI_TRUE;
}

/* When dropping a scheme from a URI without a host and with a colon (":")
 * in the first path segment, a consecutive reparse would rightfully
 * mis-classify the first path segment as a scheme due to the colon.
 * To protect against this case, we prepend an artificial "." segment
 * to the path in here; the function is called after the scheme has
 * just been dropped.
 *
 * 0. We start with parsed URI "scheme:path1:/path2/path3".
 * 1. We drop the scheme naively and yield "path1:/path2/path3".
 * 2. We prepend "." and yield unambiguous "./path1:/path2/path3".
 *
 * From the view of the RFC 3986 grammar, this is replacing rule path-rootless
 * by path-noscheme content.
 *
 * Returns URI_TRUE for (a) nothing to do or (b) successful changes.
 * Returns URI_FALSE to signal out-of-memory.
 */
UriBool uriFixPathNoSchemeA(UriUriA * uri, UriMemoryManager * memory) {
    assert(uri != NULL);
    assert(memory != NULL);

    if ((uri->absolutePath == URI_TRUE) || (uri->pathHead == NULL)
        || (uri->scheme.first != NULL) || uriHasHostA(uri)) {
        return URI_TRUE; /* i.e. nothing to do */
    }

    /* Check for troublesome first path segment containing a colon */
    UriBool colonFound = URI_FALSE;
    const char * walker = uri->pathHead->text.first;

    while (walker < uri->pathHead->text.afterLast) {
        if (walker[0] == ':') {
            colonFound = URI_TRUE;
            break;
        }
        walker++;
    }

    assert((walker == uri->pathHead->text.afterLast) || (colonFound == URI_TRUE));

    if (colonFound == URI_FALSE) {
        return URI_TRUE; /* i.e. nothing to do */
    }

    /* Insert "." segment in front */
    return uriPrependNewDotSegmentA(uri, memory);
}

/* When dropping a host from a URI without a scheme, an absolute path
 * and empty first path segment, a consecutive reparse would rightfully
 * mis-classify the first path segment as a host marker due to the "//".
 * To protect against this case, we prepend an artificial "." segment
 * to the path in here; the function is called after the host has
 * just been dropped.
 *
 * 0. We start with parsed URI "//host//path1/path2".
 * 1. We drop the host naively and yield "//path1/path2".
 * 2. We insert "./" and yield unambiguous "/.//path1/path2".
 *
 * Returns URI_TRUE for (a) nothing to do or (b) successful changes.
 * Returns URI_FALSE to signal out-of-memory.
 */
UriBool uriEnsureThatPathIsNotMistakenForHostA(UriUriA * uri,
                                                     UriMemoryManager * memory) {
    assert(uri != NULL);
    assert(memory != NULL);

    if ((uriHasHostA(uri) == URI_TRUE) || (uri->absolutePath == URI_FALSE)
        || (uri->pathHead == NULL)
        || (uri->pathHead == uri->pathTail) /* i.e. no second slash */
        || (uri->pathHead->text.first != uri->pathHead->text.afterLast)) {
        return URI_TRUE; /* i.e. nothing to do */
    }

    /* Insert "." segment in front */
    return uriPrependNewDotSegmentA(uri, memory);
}

void uriFixEmptyTrailSegmentA(UriUriA * uri, UriMemoryManager * memory) {
    /* Fix path if only one empty segment */
    if (!uri->absolutePath && !uriHasHostA(uri) && (uri->pathHead != NULL)
        && (uri->pathHead->next == NULL)
        && (uri->pathHead->text.first == uri->pathHead->text.afterLast)) {
        memory->free(memory, uri->pathHead);
        uri->pathHead = NULL;
        uri->pathTail = NULL;
    }
}


/* ---- UriCopy.c ---- */
/**
 * @file UriCopy.c
 * Holds the RFC 3986 %URI normalization implementation.
 * NOTE: This source file includes itself twice.
 */

/* What encodings are enabled? */


static void uriPreventLeakageAfterCopyA(UriUriA * uri,
                                              unsigned int revertMask,
                                              UriMemoryManager * memory) {
    uriPreventLeakageA(uri, revertMask, memory);

    if (uri->hostData.ip4 != NULL) {
        memory->free(memory, uri->hostData.ip4);
        uri->hostData.ip4 = NULL;
    } else if (uri->hostData.ip6 != NULL) {
        memory->free(memory, uri->hostData.ip6);
        uri->hostData.ip6 = NULL;
    }

    if (revertMask & URI_NORMALIZE_PORT) {
        if (uri->portText.first != uri->portText.afterLast) {
            memory->free(memory, (char *)uri->portText.first);
        }
        uri->portText.first = NULL;
        uri->portText.afterLast = NULL;
    }
}

int uriCopyUriMmA(UriUriA * destUri, const UriUriA * sourceUri,
                        UriMemoryManager * memory) {
    unsigned int revertMask = URI_NORMALIZED;

    if (sourceUri == NULL || destUri == NULL) {
        return URI_ERROR_NULL;
    }

    URI_CHECK_MEMORY_MANAGER(memory); /* may return */

    uriResetUriA(destUri);

    if (uriCopyRangeAsNeededA(&destUri->scheme, &sourceUri->scheme, memory)
        == URI_FALSE) {
        return URI_ERROR_MALLOC;
    }

    revertMask |= URI_NORMALIZE_SCHEME;

    if (uriCopyRangeAsNeededA(&destUri->userInfo, &sourceUri->userInfo, memory)
        == URI_FALSE) {
        uriPreventLeakageAfterCopyA(destUri, revertMask, memory);
        return URI_ERROR_MALLOC;
    }

    revertMask |= URI_NORMALIZE_USER_INFO;

    if (uriCopyRangeAsNeededA(&destUri->hostText, &sourceUri->hostText, memory)
        == URI_FALSE) {
        uriPreventLeakageAfterCopyA(destUri, revertMask, memory);
        return URI_ERROR_MALLOC;
    }

    revertMask |= URI_NORMALIZE_HOST;

    if (sourceUri->hostData.ip4 == NULL) {
        destUri->hostData.ip4 = NULL;
    } else {
        destUri->hostData.ip4 = memory->malloc(memory, sizeof(UriIp4));
        if (destUri->hostData.ip4 == NULL) {
            uriPreventLeakageAfterCopyA(destUri, revertMask, memory);
            return URI_ERROR_MALLOC;
        }
        *(destUri->hostData.ip4) = *(sourceUri->hostData.ip4);
    }

    if (sourceUri->hostData.ip6 == NULL) {
        destUri->hostData.ip6 = NULL;
    } else {
        destUri->hostData.ip6 = memory->malloc(memory, sizeof(UriIp6));
        if (destUri->hostData.ip6 == NULL) {
            uriPreventLeakageAfterCopyA(destUri, revertMask, memory);
            return URI_ERROR_MALLOC;
        }
        *(destUri->hostData.ip6) = *(sourceUri->hostData.ip6);
    }

    if (sourceUri->hostData.ipFuture.first != NULL) {
        destUri->hostData.ipFuture.first = destUri->hostText.first;
        destUri->hostData.ipFuture.afterLast = destUri->hostText.afterLast;
    } else if (uriCopyRangeAsNeededA(&destUri->hostData.ipFuture,
                                           &sourceUri->hostData.ipFuture, memory)
               == URI_FALSE) {
        uriPreventLeakageAfterCopyA(destUri, revertMask, memory);
        return URI_ERROR_MALLOC;
    }

    if (uriCopyRangeAsNeededA(&destUri->portText, &sourceUri->portText, memory)
        == URI_FALSE) {
        uriPreventLeakageAfterCopyA(destUri, revertMask, memory);
        return URI_ERROR_MALLOC;
    }

    revertMask |= URI_NORMALIZE_PORT;

    destUri->pathHead = NULL;
    destUri->pathTail = NULL;

    if (sourceUri->pathHead != NULL) {
        UriPathSegmentA * sourceWalker = sourceUri->pathHead;
        UriPathSegmentA * destPrev = NULL;

        while (sourceWalker != NULL) {
            UriPathSegmentA * destWalker =
                memory->malloc(memory, sizeof(UriPathSegmentA));
            if (destWalker == NULL) {
                uriPreventLeakageAfterCopyA(destUri, revertMask, memory);
                return URI_ERROR_MALLOC;
            }

            destWalker->text.first = NULL;
            destWalker->text.afterLast = NULL;
            destWalker->next = NULL;
            destWalker->reserved = NULL;

            if (destUri->pathHead == NULL) {
                destUri->pathHead = destWalker;
                revertMask |= URI_NORMALIZE_PATH;
            }

            if (uriCopyRangeAsNeededA(&destWalker->text, &sourceWalker->text,
                                            memory)
                == URI_FALSE) {
                // Unless wired to `destUri` above, `destWalker` may be hanging
                // in the air now
                if (destUri->pathHead != destWalker) {
                    memory->free(memory, destWalker);
                }

                uriPreventLeakageAfterCopyA(destUri, revertMask, memory);
                return URI_ERROR_MALLOC;
            }

            if (destPrev != NULL) {
                destPrev->next = destWalker;
            }

            destPrev = destWalker;
            sourceWalker = sourceWalker->next;

            destUri->pathTail = destWalker;
        }
    }

    if (uriCopyRangeAsNeededA(&destUri->query, &sourceUri->query, memory)
        == URI_FALSE) {
        uriPreventLeakageAfterCopyA(destUri, revertMask, memory);
        return URI_ERROR_MALLOC;
    }

    revertMask |= URI_NORMALIZE_QUERY;

    if (uriCopyRangeAsNeededA(&destUri->fragment, &sourceUri->fragment, memory)
        == URI_FALSE) {
        uriPreventLeakageAfterCopyA(destUri, revertMask, memory);
        return URI_ERROR_MALLOC;
    }

    destUri->absolutePath = sourceUri->absolutePath;
    destUri->owner = URI_TRUE;
    destUri->reserved = NULL;

    return URI_SUCCESS;
}

int uriCopyUriA(UriUriA * destUri, const UriUriA * sourceUri) {
    return uriCopyUriMmA(destUri, sourceUri, NULL);
}


/* ---- UriEscape.c ---- */
/* What encodings are enabled? */


char * uriEscapeA(const char * in, char * out, UriBool spaceToPlus,
                            UriBool normalizeBreaks) {
    return uriEscapeExA(in, NULL, out, spaceToPlus, normalizeBreaks);
}

char * uriEscapeExA(const char * inFirst, const char * inAfterLast,
                              char * out, UriBool spaceToPlus,
                              UriBool normalizeBreaks) {
    const char * read = inFirst;
    char * write = out;
    UriBool prevWasCr = URI_FALSE;
    if ((out == NULL) || (inFirst == out)) {
        return NULL;
    } else if (inFirst == NULL) {
        if (out != NULL) {
            out[0] = '\0';
        }
        return out;
    }

    for (;;) {
        if ((inAfterLast != NULL) && (read >= inAfterLast)) {
            write[0] = '\0';
            return write;
        }

        switch (read[0]) {
        case '\0':
            write[0] = '\0';
            return write;

        case ' ':
            if (spaceToPlus) {
                write[0] = '+';
                write++;
            } else {
                write[0] = '%';
                write[1] = '2';
                write[2] = '0';
                write += 3;
            }
            prevWasCr = URI_FALSE;
            break;

        case URI_SET_UNRESERVED(URI_UT):
            /* Copy unmodified */
            write[0] = read[0];
            write++;

            prevWasCr = URI_FALSE;
            break;

        case '\x0a':
            if (normalizeBreaks) {
                if (!prevWasCr) {
                    write[0] = '%';
                    write[1] = '0';
                    write[2] = 'D';
                    write[3] = '%';
                    write[4] = '0';
                    write[5] = 'A';
                    write += 6;
                }
            } else {
                write[0] = '%';
                write[1] = '0';
                write[2] = 'A';
                write += 3;
            }
            prevWasCr = URI_FALSE;
            break;

        case '\x0d':
            if (normalizeBreaks) {
                write[0] = '%';
                write[1] = '0';
                write[2] = 'D';
                write[3] = '%';
                write[4] = '0';
                write[5] = 'A';
                write += 6;
            } else {
                write[0] = '%';
                write[1] = '0';
                write[2] = 'D';
                write += 3;
            }
            prevWasCr = URI_TRUE;
            break;

        default:
            /* Percent encode */
            {
                const unsigned char code = (unsigned char)read[0];
                /* Uppercase recommended in (last sentence of) section 2.1   *
                 * of RFC 3986:                                              *
                 * https://datatracker.ietf.org/doc/html/rfc3986#section-2.1 */
                write[0] = '%';
                write[1] = uriHexToLetterExA(code >> 4, URI_TRUE);
                write[2] = uriHexToLetterExA(code & 0x0f, URI_TRUE);
                write += 3;
            }
            prevWasCr = URI_FALSE;
            break;
        }

        read++;
    }
}

const char * uriUnescapeInPlaceA(char * inout) {
    return uriUnescapeInPlaceExA(inout, URI_FALSE, URI_BR_DONT_TOUCH);
}

const char * uriUnescapeInPlaceExA(char * inout, UriBool plusToSpace,
                                             UriBreakConversion breakConversion) {
    char * read = inout;
    char * write = inout;
    UriBool prevWasCr = URI_FALSE;

    if (inout == NULL) {
        return NULL;
    }

    for (;;) {
        switch (read[0]) {
        case '\0':
            if (read > write) {
                write[0] = '\0';
            }
            return write;

        case '%':
            switch (read[1]) {
            case URI_SET_HEXDIG(URI_UT):
                switch (read[2]) {
                case URI_SET_HEXDIG(URI_UT): {
                    /* Percent group found */
                    const unsigned char left = uriHexdigToIntA(read[1]);
                    const unsigned char right = uriHexdigToIntA(read[2]);
                    const int code = 16 * left + right;
                    switch (code) {
                    case 10:
                        switch (breakConversion) {
                        case URI_BR_TO_LF:
                            if (!prevWasCr) {
                                write[0] = (char)10;
                                write++;
                            }
                            break;

                        case URI_BR_TO_CRLF:
                            if (!prevWasCr) {
                                write[0] = (char)13;
                                write[1] = (char)10;
                                write += 2;
                            }
                            break;

                        case URI_BR_TO_CR:
                            if (!prevWasCr) {
                                write[0] = (char)13;
                                write++;
                            }
                            break;

                        case URI_BR_DONT_TOUCH:
                        default:
                            write[0] = (char)10;
                            write++;
                        }
                        prevWasCr = URI_FALSE;
                        break;

                    case 13:
                        switch (breakConversion) {
                        case URI_BR_TO_LF:
                            write[0] = (char)10;
                            write++;
                            break;

                        case URI_BR_TO_CRLF:
                            write[0] = (char)13;
                            write[1] = (char)10;
                            write += 2;
                            break;

                        case URI_BR_TO_CR:
                            write[0] = (char)13;
                            write++;
                            break;

                        case URI_BR_DONT_TOUCH:
                        default:
                            write[0] = (char)13;
                            write++;
                        }
                        prevWasCr = URI_TRUE;
                        break;

                    default:
                        write[0] = (char)(code);
                        write++;

                        prevWasCr = URI_FALSE;
                    }
                    read += 3;
                } break;

                default:
                    /* Copy two chars unmodified and */
                    /* look at this char again */
                    if (read > write) {
                        write[0] = read[0];
                        write[1] = read[1];
                    }
                    read += 2;
                    write += 2;

                    prevWasCr = URI_FALSE;
                }
                break;

            default:
                /* Copy one char unmodified and */
                /* look at this char again */
                if (read > write) {
                    write[0] = read[0];
                }
                read++;
                write++;

                prevWasCr = URI_FALSE;
            }
            break;

        case '+':
            if (plusToSpace) {
                /* Convert '+' to ' ' */
                write[0] = ' ';
            } else {
                /* Copy one char unmodified */
                if (read > write) {
                    write[0] = read[0];
                }
            }
            read++;
            write++;

            prevWasCr = URI_FALSE;
            break;

        default:
            /* Copy one char unmodified */
            if (read > write) {
                write[0] = read[0];
            }
            read++;
            write++;

            prevWasCr = URI_FALSE;
        }
    }
}


/* ---- UriIp4Base.c ---- */
/**
 * @file UriIp4Base.c
 * Holds code independent of the encoding pass.
 */


void uriStackToOctet(UriIp4Parser * parser, unsigned char * octet) {
    switch (parser->stackCount) {
    case 1:
        *octet = parser->stackOne;
        break;

    case 2:
        *octet = parser->stackOne * 10 + parser->stackTwo;
        break;

    case 3:
        *octet = parser->stackOne * 100 + parser->stackTwo * 10 + parser->stackThree;
        break;

    default:;
    }
    parser->stackCount = 0;
}

void uriPushToStack(UriIp4Parser * parser, unsigned char digit) {
    switch (parser->stackCount) {
    case 0:
        parser->stackOne = digit;
        parser->stackCount = 1;
        break;

    case 1:
        parser->stackTwo = digit;
        parser->stackCount = 2;
        break;

    case 2:
        parser->stackThree = digit;
        parser->stackCount = 3;
        break;

    default:;
    }
}

/* ---- UriIp4.c ---- */
/**
 * @file UriIp4.c
 * Holds the IPv4 parser implementation.
 * NOTE: This source file includes itself twice.
 */

/* What encodings are enabled? */


/* Prototypes */
static const char * uriParseDecOctetA(UriIp4Parser * parser,
                                                const char * first,
                                                const char * afterLast);
static const char * uriParseDecOctetOneA(UriIp4Parser * parser,
                                                   const char * first,
                                                   const char * afterLast);
static const char * uriParseDecOctetTwoA(UriIp4Parser * parser,
                                                   const char * first,
                                                   const char * afterLast);
static const char * uriParseDecOctetThreeA(UriIp4Parser * parser,
                                                     const char * first,
                                                     const char * afterLast);
static const char * uriParseDecOctetFourA(UriIp4Parser * parser,
                                                    const char * first,
                                                    const char * afterLast);

/*
 * [ipFourAddress]->[decOctet]<.>[decOctet]<.>[decOctet]<.>[decOctet]
 */
int uriParseIpFourAddressA(unsigned char * octetOutput, const char * first,
                                 const char * afterLast) {
    const char * after;
    UriIp4Parser parser;

    /* Essential checks */
    if ((octetOutput == NULL) || (first == NULL) || (afterLast <= first)) {
        return URI_ERROR_SYNTAX;
    }

    /* Reset parser */
    parser.stackCount = 0;

    /* Octet #1 */
    after = uriParseDecOctetA(&parser, first, afterLast);
    if ((after == NULL) || (after >= afterLast) || (*after != '.')) {
        return URI_ERROR_SYNTAX;
    }
    uriStackToOctet(&parser, octetOutput);

    /* Octet #2 */
    after = uriParseDecOctetA(&parser, after + 1, afterLast);
    if ((after == NULL) || (after >= afterLast) || (*after != '.')) {
        return URI_ERROR_SYNTAX;
    }
    uriStackToOctet(&parser, octetOutput + 1);

    /* Octet #3 */
    after = uriParseDecOctetA(&parser, after + 1, afterLast);
    if ((after == NULL) || (after >= afterLast) || (*after != '.')) {
        return URI_ERROR_SYNTAX;
    }
    uriStackToOctet(&parser, octetOutput + 2);

    /* Octet #4 */
    after = uriParseDecOctetA(&parser, after + 1, afterLast);
    if (after != afterLast) {
        return URI_ERROR_SYNTAX;
    }
    uriStackToOctet(&parser, octetOutput + 3);

    return URI_SUCCESS;
}

/*
 * [decOctet]-><0>
 * [decOctet]-><1>[decOctetOne]
 * [decOctet]-><2>[decOctetTwo]
 * [decOctet]-><3>[decOctetThree]
 * [decOctet]-><4>[decOctetThree]
 * [decOctet]-><5>[decOctetThree]
 * [decOctet]-><6>[decOctetThree]
 * [decOctet]-><7>[decOctetThree]
 * [decOctet]-><8>[decOctetThree]
 * [decOctet]-><9>[decOctetThree]
 */
static const char * uriParseDecOctetA(UriIp4Parser * parser,
                                                           const char * first,
                                                           const char * afterLast) {
    if (first >= afterLast) {
        return NULL;
    }

    switch (*first) {
    case '0':
        uriPushToStack(parser, 0);
        return first + 1;

    case '1':
        uriPushToStack(parser, 1);
        return (const char *)uriParseDecOctetOneA(parser, first + 1, afterLast);

    case '2':
        uriPushToStack(parser, 2);
        return (const char *)uriParseDecOctetTwoA(parser, first + 1, afterLast);

    case '3':
    case '4':
    case '5':
    case '6':
    case '7':
    case '8':
    case '9':
        uriPushToStack(parser, (unsigned char)(9 + *first - '9'));
        return (const char *)uriParseDecOctetThreeA(parser, first + 1,
                                                              afterLast);

    default:
        return NULL;
    }
}

/*
 * [decOctetOne]-><NULL>
 * [decOctetOne]->[DIGIT][decOctetThree]
 */
static const char *
uriParseDecOctetOneA(UriIp4Parser * parser, const char * first,
                           const char * afterLast) {
    if (first >= afterLast) {
        return afterLast;
    }

    switch (*first) {
    case URI_SET_DIGIT(URI_UT):
        uriPushToStack(parser, (unsigned char)(9 + *first - '9'));
        return (const char *)uriParseDecOctetThreeA(parser, first + 1,
                                                              afterLast);

    default:
        return first;
    }
}

/*
 * [decOctetTwo]-><NULL>
 * [decOctetTwo]-><0>[decOctetThree]
 * [decOctetTwo]-><1>[decOctetThree]
 * [decOctetTwo]-><2>[decOctetThree]
 * [decOctetTwo]-><3>[decOctetThree]
 * [decOctetTwo]-><4>[decOctetThree]
 * [decOctetTwo]-><5>[decOctetFour]
 * [decOctetTwo]-><6>
 * [decOctetTwo]-><7>
 * [decOctetTwo]-><8>
 * [decOctetTwo]-><9>
 */
static const char *
uriParseDecOctetTwoA(UriIp4Parser * parser, const char * first,
                           const char * afterLast) {
    if (first >= afterLast) {
        return afterLast;
    }

    switch (*first) {
    case '0':
    case '1':
    case '2':
    case '3':
    case '4':
        uriPushToStack(parser, (unsigned char)(9 + *first - '9'));
        return (const char *)uriParseDecOctetThreeA(parser, first + 1,
                                                              afterLast);

    case '5':
        uriPushToStack(parser, 5);
        return (const char *)uriParseDecOctetFourA(parser, first + 1,
                                                             afterLast);

    case '6':
    case '7':
    case '8':
    case '9':
        uriPushToStack(parser, (unsigned char)(9 + *first - '9'));
        return first + 1;

    default:
        return first;
    }
}

/*
 * [decOctetThree]-><NULL>
 * [decOctetThree]->[DIGIT]
 */
static const char *
uriParseDecOctetThreeA(UriIp4Parser * parser, const char * first,
                             const char * afterLast) {
    if (first >= afterLast) {
        return afterLast;
    }

    switch (*first) {
    case URI_SET_DIGIT(URI_UT):
        uriPushToStack(parser, (unsigned char)(9 + *first - '9'));
        return first + 1;

    default:
        return first;
    }
}

/*
 * [decOctetFour]-><NULL>
 * [decOctetFour]-><0>
 * [decOctetFour]-><1>
 * [decOctetFour]-><2>
 * [decOctetFour]-><3>
 * [decOctetFour]-><4>
 * [decOctetFour]-><5>
 */
static const char *
uriParseDecOctetFourA(UriIp4Parser * parser, const char * first,
                            const char * afterLast) {
    if (first >= afterLast) {
        return afterLast;
    }

    switch (*first) {
    case '0':
    case '1':
    case '2':
    case '3':
    case '4':
    case '5':
        uriPushToStack(parser, (unsigned char)(9 + *first - '9'));
        return first + 1;

    default:
        return first;
    }
}


/* ---- UriParseBase.c ---- */

void uriWriteQuadToDoubleByte(const unsigned char * hexDigits, int digitCount,
                              unsigned char * output) {
    switch (digitCount) {
    case 1:
        /* 0x___? -> \x00 \x0? */
        output[0] = 0;
        output[1] = hexDigits[0];
        break;

    case 2:
        /* 0x__?? -> \0xx \x?? */
        output[0] = 0;
        output[1] = 16 * hexDigits[0] + hexDigits[1];
        break;

    case 3:
        /* 0x_??? -> \0x? \x?? */
        output[0] = hexDigits[0];
        output[1] = 16 * hexDigits[1] + hexDigits[2];
        break;

    case 4:
        /* 0x???? -> \0?? \x?? */
        output[0] = 16 * hexDigits[0] + hexDigits[1];
        output[1] = 16 * hexDigits[2] + hexDigits[3];
        break;
    }
}

unsigned char uriGetOctetValue(const unsigned char * digits, int digitCount) {
    switch (digitCount) {
    case 1:
        return digits[0];

    case 2:
        return 10 * digits[0] + digits[1];

    case 3:
    default:
        return 100 * digits[0] + 10 * digits[1] + digits[2];
    }
}

/* ---- UriParse.c ---- */
/**
 * @file UriParse.c
 * Holds the RFC 3986 %URI parsing implementation.
 * NOTE: This source file includes itself twice.
 */

/* What encodings are enabled? */


static const char * uriParseAuthorityA(UriParserStateA * state,
                                                 const char * first,
                                                 const char * afterLast,
                                                 UriMemoryManager * memory);
static const char * uriParseAuthorityTwoA(UriParserStateA * state,
                                                    const char * first,
                                                    const char * afterLast);
static const char * uriParseHexZeroA(const char * first,
                                               const char * afterLast);
static const char * uriParseHierPartA(UriParserStateA * state,
                                                const char * first,
                                                const char * afterLast,
                                                UriMemoryManager * memory);
static const char * uriParseIpFutLoopA(UriParserStateA * state,
                                                 const char * first,
                                                 const char * afterLast,
                                                 UriMemoryManager * memory);
static const char * uriParseIpLit2A(UriParserStateA * state,
                                              const char * first,
                                              const char * afterLast,
                                              UriMemoryManager * memory);
static const char * uriParseIPv6address2A(UriParserStateA * state,
                                                    const char * first,
                                                    const char * afterLast,
                                                    UriMemoryManager * memory);
static const char * uriParseMustBeSegmentNzNcA(UriParserStateA * state,
                                                         const char * first,
                                                         const char * afterLast,
                                                         UriMemoryManager * memory);
static const char * uriParseOwnHostA(UriParserStateA * state,
                                               const char * first,
                                               const char * afterLast,
                                               UriMemoryManager * memory);
static const char * uriParseOwnHost2A(UriParserStateA * state,
                                                const char * first,
                                                const char * afterLast,
                                                UriMemoryManager * memory);
static const char * uriParseOwnHostUserInfoNzA(UriParserStateA * state,
                                                         const char * first,
                                                         const char * afterLast,
                                                         UriMemoryManager * memory);
static const char * uriParseOwnPortUserInfoA(UriParserStateA * state,
                                                       const char * first,
                                                       const char * afterLast,
                                                       UriMemoryManager * memory);
static const char * uriParseOwnUserInfoA(UriParserStateA * state,
                                                   const char * first,
                                                   const char * afterLast,
                                                   UriMemoryManager * memory);
static const char * uriParsePartHelperTwoA(UriParserStateA * state,
                                                     const char * first,
                                                     const char * afterLast,
                                                     UriMemoryManager * memory);
static const char * uriParsePathAbsEmptyA(UriParserStateA * state,
                                                    const char * first,
                                                    const char * afterLast,
                                                    UriMemoryManager * memory);
static const char * uriParsePathAbsNoLeadSlashA(UriParserStateA * state,
                                                          const char * first,
                                                          const char * afterLast,
                                                          UriMemoryManager * memory);
static const char * uriParsePathRootlessA(UriParserStateA * state,
                                                    const char * first,
                                                    const char * afterLast,
                                                    UriMemoryManager * memory);
static const char * uriParsePcharA(UriParserStateA * state,
                                             const char * first,
                                             const char * afterLast,
                                             UriMemoryManager * memory);
static const char * uriParsePctEncodedA(UriParserStateA * state,
                                                  const char * first,
                                                  const char * afterLast,
                                                  UriMemoryManager * memory);
static const char * uriParsePctSubUnresA(UriParserStateA * state,
                                                   const char * first,
                                                   const char * afterLast,
                                                   UriMemoryManager * memory);
static const char * uriParsePortA(const char * first,
                                            const char * afterLast);
static const char * uriParseQueryFragA(UriParserStateA * state,
                                                 const char * first,
                                                 const char * afterLast,
                                                 UriMemoryManager * memory);
static const char * uriParseSegmentA(UriParserStateA * state,
                                               const char * first,
                                               const char * afterLast,
                                               UriMemoryManager * memory);
static const char * uriParseSegmentNzA(UriParserStateA * state,
                                                 const char * first,
                                                 const char * afterLast,
                                                 UriMemoryManager * memory);
static const char * uriParseSegmentNzNcOrScheme2A(UriParserStateA * state,
                                                            const char * first,
                                                            const char * afterLast,
                                                            UriMemoryManager * memory);
static const char * uriParseUriReferenceA(UriParserStateA * state,
                                                    const char * first,
                                                    const char * afterLast,
                                                    UriMemoryManager * memory);
static const char * uriParseUriTailA(UriParserStateA * state,
                                               const char * first,
                                               const char * afterLast,
                                               UriMemoryManager * memory);
static const char * uriParseUriTailTwoA(UriParserStateA * state,
                                                  const char * first,
                                                  const char * afterLast,
                                                  UriMemoryManager * memory);
static const char * uriParseZeroMoreSlashSegsA(UriParserStateA * state,
                                                         const char * first,
                                                         const char * afterLast,
                                                         UriMemoryManager * memory);

static UriBool uriOnExitOwnHost2A(UriParserStateA * state,
                                        const char * first,
                                        UriMemoryManager * memory);
static UriBool uriOnExitOwnHostUserInfoA(UriParserStateA * state,
                                               const char * first,
                                               UriMemoryManager * memory);
static UriBool uriOnExitOwnPortUserInfoA(UriParserStateA * state,
                                               const char * first,
                                               UriMemoryManager * memory);
static UriBool uriOnExitSegmentNzNcOrScheme2A(UriParserStateA * state,
                                                    const char * first,
                                                    UriMemoryManager * memory);
static void uriOnExitPartHelperTwoA(UriParserStateA * state);

static void uriResetParserStateExceptUriA(UriParserStateA * state);

static UriBool uriPushPathSegmentA(UriParserStateA * state,
                                         const char * first,
                                         const char * afterLast,
                                         UriMemoryManager * memory);

static void uriStopSyntaxA(UriParserStateA * state, const char * errorPos,
                                 UriMemoryManager * memory);
static void uriStopMallocA(UriParserStateA * state,
                                 UriMemoryManager * memory);

static int uriParseUriExMmA(UriParserStateA * state, const char * first,
                                  const char * afterLast, UriMemoryManager * memory);

static void uriStopSyntaxA(UriParserStateA * state,
                                            const char * errorPos,
                                            UriMemoryManager * memory) {
    uriFreeUriMembersMmA(state->uri, memory);
    state->errorPos = errorPos;
    state->errorCode = URI_ERROR_SYNTAX;
}

static void uriStopMallocA(UriParserStateA * state,
                                            UriMemoryManager * memory) {
    uriFreeUriMembersMmA(state->uri, memory);
    state->errorPos = NULL;
    state->errorCode = URI_ERROR_MALLOC;
}

/*
 * [authority]-><[>[ipLit2][authorityTwo]
 * [authority]->[ownHostUserInfoNz]
 * [authority]-><NULL>
 */
static const char * uriParseAuthorityA(UriParserStateA * state,
                                                            const char * first,
                                                            const char * afterLast,
                                                            UriMemoryManager * memory) {
    if (first >= afterLast) {
        /* "" regname host */
        state->uri->hostText.first = uriSafeToPointToA;
        state->uri->hostText.afterLast = uriSafeToPointToA;
        return afterLast;
    }

    switch (*first) {
    case '[': {
        const char * const afterIpLit2 =
            uriParseIpLit2A(state, first + 1, afterLast, memory);
        if (afterIpLit2 == NULL) {
            return NULL;
        }
        state->uri->hostText.first = first + 1; /* HOST BEGIN */
        return uriParseAuthorityTwoA(state, afterIpLit2, afterLast);
    }

    case URI_SET_PCHAR(URI_UT):
        state->uri->userInfo.first = first; /* USERINFO BEGIN */
        return uriParseOwnHostUserInfoNzA(state, first, afterLast, memory);

    default:
        /* "" regname host */
        state->uri->hostText.first = uriSafeToPointToA;
        state->uri->hostText.afterLast = uriSafeToPointToA;
        return first;
    }
}

/*
 * [authorityTwo]-><:>[port]
 * [authorityTwo]-><NULL>
 */
static const char *
uriParseAuthorityTwoA(UriParserStateA * state, const char * first,
                            const char * afterLast) {
    if (first >= afterLast) {
        return afterLast;
    }

    switch (*first) {
    case ':': {
        const char * const afterPort = uriParsePortA(first + 1, afterLast);
        if (afterPort == NULL) {
            return NULL;
        }
        state->uri->portText.first = first + 1; /* PORT BEGIN */
        state->uri->portText.afterLast = afterPort; /* PORT END */
        return afterPort;
    }

    default:
        return first;
    }
}

/*
 * [hexZero]->[HEXDIG][hexZero]
 * [hexZero]-><NULL>
 */
static const char * uriParseHexZeroA(const char * first,
                                               const char * afterLast) {
tail_call:
    if (first >= afterLast) {
        return afterLast;
    }

    switch (*first) {
    case URI_SET_HEXDIG(URI_UT):
        first += 1;
        goto tail_call;

    default:
        return first;
    }
}

/*
 * [hierPart]->[pathRootless]
 * [hierPart]-></>[partHelperTwo]
 * [hierPart]-><NULL>
 */
static const char * uriParseHierPartA(UriParserStateA * state,
                                                           const char * first,
                                                           const char * afterLast,
                                                           UriMemoryManager * memory) {
    if (first >= afterLast) {
        return afterLast;
    }

    switch (*first) {
    case URI_SET_PCHAR(URI_UT):
        return uriParsePathRootlessA(state, first, afterLast, memory);

    case '/':
        return uriParsePartHelperTwoA(state, first + 1, afterLast, memory);

    default:
        return first;
    }
}

/*
 * [ipFutLoop]->[subDelims][ipFutStopGo]
 * [ipFutLoop]->[unreserved][ipFutStopGo]
 * [ipFutLoop]-><:>[ipFutStopGo]
 *
 * [ipFutStopGo]->[ipFutLoop]
 * [ipFutStopGo]-><NULL>
 */
static const char * uriParseIpFutLoopA(UriParserStateA * state,
                                                 const char * first,
                                                 const char * afterLast,
                                                 UriMemoryManager * memory) {
    const char * const originalFirst = first;

    while (first < afterLast) {
        switch (*first) {
        case ':':
        case URI_SET_SUB_DELIMS(URI_UT):
        case URI_SET_UNRESERVED(URI_UT):
            first += 1;
            break;

        default:
            goto done_looping;
            break;
        }
    }

done_looping:
    if (first == originalFirst) {
        uriStopSyntaxA(state, first, memory);
        return NULL;
    }

    return first;
}

/*
 * [ipFuture]-><v>[HEXDIG][hexZero]<.>[ipFutLoop]
 */
static const char * uriParseIpFutureA(UriParserStateA * state,
                                                const char * first,
                                                const char * afterLast,
                                                UriMemoryManager * memory) {
    if (first >= afterLast) {
        uriStopSyntaxA(state, afterLast, memory);
        return NULL;
    }

    /*
    First character has already been
    checked before entering this rule.

    switch (*first) {
    case 'v':
    case 'V':
    */
    if (afterLast - first < 2) {
        uriStopSyntaxA(state, afterLast, memory);
        return NULL;
    }

    switch (first[1]) {
    case URI_SET_HEXDIG(URI_UT): {
        const char * afterIpFutLoop;
        const char * const afterHexZero =
            uriParseHexZeroA(first + 2, afterLast);
        if (afterHexZero == NULL) {
            return NULL;
        }
        if (afterHexZero >= afterLast) {
            uriStopSyntaxA(state, afterLast, memory);
            return NULL;
        }
        if (*afterHexZero != '.') {
            uriStopSyntaxA(state, afterHexZero, memory);
            return NULL;
        }
        state->uri->hostText.first = first; /* HOST BEGIN */
        state->uri->hostData.ipFuture.first = first; /* IPFUTURE BEGIN */
        afterIpFutLoop =
            uriParseIpFutLoopA(state, afterHexZero + 1, afterLast, memory);
        if (afterIpFutLoop == NULL) {
            return NULL;
        }
        state->uri->hostText.afterLast = afterIpFutLoop; /* HOST END */
        state->uri->hostData.ipFuture.afterLast = afterIpFutLoop; /* IPFUTURE END */
        return afterIpFutLoop;
    }

    default:
        uriStopSyntaxA(state, first + 1, memory);
        return NULL;
    }

    /*
    default:
            uriStopSyntaxA(state, first, memory);
            return NULL;
    }
    */
}

/*
 * [ipLit2]->[ipFuture]<]>
 * [ipLit2]->[IPv6address2]
 */
static const char * uriParseIpLit2A(UriParserStateA * state,
                                                         const char * first,
                                                         const char * afterLast,
                                                         UriMemoryManager * memory) {
    if (first >= afterLast) {
        uriStopSyntaxA(state, afterLast, memory);
        return NULL;
    }

    switch (*first) {
    /* The leading "v" of IPvFuture is case-insensitive. */
    case 'v':
    case 'V': {
        const char * const afterIpFuture =
            uriParseIpFutureA(state, first, afterLast, memory);
        if (afterIpFuture == NULL) {
            return NULL;
        }
        if (afterIpFuture >= afterLast) {
            uriStopSyntaxA(state, afterLast, memory);
            return NULL;
        }
        if (*afterIpFuture != ']') {
            uriStopSyntaxA(state, afterIpFuture, memory);
            return NULL;
        }
        return afterIpFuture + 1;
    }

    case ':':
    case ']':
    case URI_SET_HEXDIG(URI_UT):
        state->uri->hostData.ip6 = memory->malloc(
            memory, 1 * sizeof(UriIp6)); /* Freed when stopping on parse error */
        if (state->uri->hostData.ip6 == NULL) {
            uriStopMallocA(state, memory);
            return NULL;
        }
        return uriParseIPv6address2A(state, first, afterLast, memory);

    default:
        uriStopSyntaxA(state, first, memory);
        return NULL;
    }
}

/*
 * [IPv6address2]->..<]>
 */
static const char * uriParseIPv6address2A(UriParserStateA * state,
                                                    const char * first,
                                                    const char * afterLast,
                                                    UriMemoryManager * memory) {
    int zipperEver = 0;
    int quadsDone = 0;
    int digitCount = 0;
    unsigned char digitHistory[4];
    int ip4OctetsDone = 0;

    unsigned char quadsAfterZipper[14];
    int quadsAfterZipperCount = 0;

    for (;;) {
        if (first >= afterLast) {
            uriStopSyntaxA(state, afterLast, memory);
            return NULL;
        }

        /* Inside IPv4 part? */
        if (ip4OctetsDone > 0) {
            /* Eat rest of IPv4 address */
            for (;;) {
                switch (*first) {
                case URI_SET_DIGIT(URI_UT):
                    if (digitCount == 4) {
                        uriStopSyntaxA(state, first, memory);
                        return NULL;
                    }
                    digitHistory[digitCount++] = (unsigned char)(9 + *first - '9');
                    break;

                case '.':
                    if ((ip4OctetsDone == 4) /* NOTE! */
                        || (digitCount == 0) || (digitCount == 4)) {
                        /* Invalid digit or octet count */
                        uriStopSyntaxA(state, first, memory);
                        return NULL;
                    } else if ((digitCount > 1) && (digitHistory[0] == 0)) {
                        /* Leading zero */
                        uriStopSyntaxA(state, first - digitCount, memory);
                        return NULL;
                    } else if ((digitCount == 3)
                               && (100 * digitHistory[0] + 10 * digitHistory[1]
                                       + digitHistory[2]
                                   > 255)) {
                        /* Octet value too large */
                        if (digitHistory[0] > 2) {
                            uriStopSyntaxA(state, first - 3, memory);
                        } else if (digitHistory[1] > 5) {
                            uriStopSyntaxA(state, first - 2, memory);
                        } else {
                            uriStopSyntaxA(state, first - 1, memory);
                        }
                        return NULL;
                    }

                    /* Copy IPv4 octet */
                    state->uri->hostData.ip6->data[16 - 4 + ip4OctetsDone] =
                        uriGetOctetValue(digitHistory, digitCount);
                    digitCount = 0;
                    ip4OctetsDone++;
                    break;

                case ']':
                    if ((ip4OctetsDone != 3) /* NOTE! */
                        || (digitCount == 0) || (digitCount == 4)) {
                        /* Invalid digit or octet count */
                        uriStopSyntaxA(state, first, memory);
                        return NULL;
                    } else if ((digitCount > 1) && (digitHistory[0] == 0)) {
                        /* Leading zero */
                        uriStopSyntaxA(state, first - digitCount, memory);
                        return NULL;
                    } else if ((digitCount == 3)
                               && (100 * digitHistory[0] + 10 * digitHistory[1]
                                       + digitHistory[2]
                                   > 255)) {
                        /* Octet value too large */
                        if (digitHistory[0] > 2) {
                            uriStopSyntaxA(state, first - 3, memory);
                        } else if (digitHistory[1] > 5) {
                            uriStopSyntaxA(state, first - 2, memory);
                        } else {
                            uriStopSyntaxA(state, first - 1, memory);
                        }
                        return NULL;
                    }

                    state->uri->hostText.afterLast = first; /* HOST END */

                    /* Copy missing quads right before IPv4 */
                    memcpy(state->uri->hostData.ip6->data + 16 - 4
                               - 2 * quadsAfterZipperCount,
                           quadsAfterZipper, 2 * quadsAfterZipperCount);

                    /* Copy last IPv4 octet */
                    state->uri->hostData.ip6->data[16 - 4 + 3] =
                        uriGetOctetValue(digitHistory, digitCount);

                    return first + 1;

                default:
                    uriStopSyntaxA(state, first, memory);
                    return NULL;
                }
                first++;

                if (first >= afterLast) {
                    uriStopSyntaxA(state, afterLast, memory);
                    return NULL;
                }
            }
        } else {
            /* Eat while no dot in sight */
            int letterAmong = 0;
            int walking = 1;
            do {
                switch (*first) {
                case URI_SET_HEX_LETTER_LOWER(URI_UT):
                    letterAmong = 1;
                    if (digitCount == 4) {
                        uriStopSyntaxA(state, first, memory);
                        return NULL;
                    }
                    digitHistory[digitCount] = (unsigned char)(15 + *first - 'f');
                    digitCount++;
                    break;

                case URI_SET_HEX_LETTER_UPPER(URI_UT):
                    letterAmong = 1;
                    if (digitCount == 4) {
                        uriStopSyntaxA(state, first, memory);
                        return NULL;
                    }
                    digitHistory[digitCount] = (unsigned char)(15 + *first - 'F');
                    digitCount++;
                    break;

                case URI_SET_DIGIT(URI_UT):
                    if (digitCount == 4) {
                        uriStopSyntaxA(state, first, memory);
                        return NULL;
                    }
                    digitHistory[digitCount] = (unsigned char)(9 + *first - '9');
                    digitCount++;
                    break;

                case ':': {
                    int setZipper = 0;

                    if (digitCount > 0) {
                        if (zipperEver) {
                            uriWriteQuadToDoubleByte(digitHistory, digitCount,
                                                     quadsAfterZipper
                                                         + 2 * quadsAfterZipperCount);
                            quadsAfterZipperCount++;
                        } else {
                            uriWriteQuadToDoubleByte(digitHistory, digitCount,
                                                     state->uri->hostData.ip6->data
                                                         + 2 * quadsDone);
                        }
                        quadsDone++;
                        digitCount = 0;
                    }
                    letterAmong = 0;

                    /* Too many quads? */
                    if (quadsDone >= 8 - zipperEver) {
                        uriStopSyntaxA(state, first, memory);
                        return NULL;
                    }

                    /* "::"? */
                    if (afterLast - first < 2) {
                        uriStopSyntaxA(state, afterLast, memory);
                        return NULL;
                    }
                    if (first[1] == ':') {
                        const int resetOffset = 2 * (quadsDone + (digitCount > 0));

                        first++;
                        if (zipperEver) {
                            uriStopSyntaxA(state, first, memory);
                            return NULL; /* "::.+::" */
                        }

                        /* Zero everything after zipper */
                        memset(state->uri->hostData.ip6->data + resetOffset, 0,
                               16 - resetOffset);
                        setZipper = 1;

                        /* ":::+"? */
                        if (afterLast - first < 2) {
                            uriStopSyntaxA(state, afterLast, memory);
                            return NULL; /* No ']' yet */
                        }
                        if (first[1] == ':') {
                            uriStopSyntaxA(state, first + 1, memory);
                            return NULL; /* ":::+ "*/
                        }
                    } else if (quadsDone == 0 || first[1] == ']') {
                        /* Single leading or trailing ":" */
                        uriStopSyntaxA(state, first, memory);
                        return NULL;
                    }

                    if (setZipper) {
                        zipperEver = 1;
                    }
                } break;

                case '.':
                    if ((quadsDone + zipperEver > 6) /* NOTE */
                        || (!zipperEver && (quadsDone < 6)) || letterAmong
                        || (digitCount == 0) || (digitCount == 4)) {
                        /* Invalid octet before */
                        uriStopSyntaxA(state, first, memory);
                        return NULL;
                    } else if ((digitCount > 1) && (digitHistory[0] == 0)) {
                        /* Leading zero */
                        uriStopSyntaxA(state, first - digitCount, memory);
                        return NULL;
                    } else if ((digitCount == 3)
                               && (100 * digitHistory[0] + 10 * digitHistory[1]
                                       + digitHistory[2]
                                   > 255)) {
                        /* Octet value too large */
                        if (digitHistory[0] > 2) {
                            uriStopSyntaxA(state, first - 3, memory);
                        } else if (digitHistory[1] > 5) {
                            uriStopSyntaxA(state, first - 2, memory);
                        } else {
                            uriStopSyntaxA(state, first - 1, memory);
                        }
                        return NULL;
                    }

                    /* Copy first IPv4 octet */
                    state->uri->hostData.ip6->data[16 - 4] =
                        uriGetOctetValue(digitHistory, digitCount);
                    digitCount = 0;

                    /* Switch over to IPv4 loop */
                    ip4OctetsDone = 1;
                    walking = 0;
                    break;

                case ']':
                    /* Too little quads? */
                    if (!zipperEver && !((quadsDone == 7) && (digitCount > 0))) {
                        uriStopSyntaxA(state, first, memory);
                        return NULL;
                    }

                    if (digitCount > 0) {
                        if (zipperEver) {
                            /* Too many quads? */
                            if (quadsDone >= 7) {
                                uriStopSyntaxA(state, first, memory);
                                return NULL;
                            }
                            uriWriteQuadToDoubleByte(digitHistory, digitCount,
                                                     quadsAfterZipper
                                                         + 2 * quadsAfterZipperCount);
                            quadsAfterZipperCount++;
                        } else {
                            uriWriteQuadToDoubleByte(digitHistory, digitCount,
                                                     state->uri->hostData.ip6->data
                                                         + 2 * quadsDone);
                        }
                        /*
                        quadsDone++;
                        digitCount = 0;
                        */
                    }

                    /* Copy missing quads to the end */
                    memcpy(state->uri->hostData.ip6->data + 16
                               - 2 * quadsAfterZipperCount,
                           quadsAfterZipper, 2 * quadsAfterZipperCount);

                    state->uri->hostText.afterLast = first; /* HOST END */
                    return first + 1; /* Fine */

                default:
                    uriStopSyntaxA(state, first, memory);
                    return NULL;
                }
                first++;

                if (first >= afterLast) {
                    uriStopSyntaxA(state, afterLast, memory);
                    return NULL; /* No ']' yet */
                }
            } while (walking);
        }
    }
}

/*
 * [mustBeSegmentNzNc]->[pctEncoded][mustBeSegmentNzNc]
 * [mustBeSegmentNzNc]->[subDelims][mustBeSegmentNzNc]
 * [mustBeSegmentNzNc]->[unreserved][mustBeSegmentNzNc]
 * [mustBeSegmentNzNc]->[uriTail] // can take <NULL>
 * [mustBeSegmentNzNc]-></>[segment][zeroMoreSlashSegs][uriTail]
 * [mustBeSegmentNzNc]-><@>[mustBeSegmentNzNc]
 */
static const char * uriParseMustBeSegmentNzNcA(UriParserStateA * state,
                                                         const char * first,
                                                         const char * afterLast,
                                                         UriMemoryManager * memory) {
tail_call:
    if (first >= afterLast) {
        if (!uriPushPathSegmentA(state, state->uri->scheme.first, first,
                                       memory)) { /* SEGMENT BOTH */
            uriStopMallocA(state, memory);
            return NULL;
        }
        state->uri->scheme.first = NULL; /* Not a scheme, reset */
        return afterLast;
    }

    switch (*first) {
    case '%': {
        const char * const afterPctEncoded =
            uriParsePctEncodedA(state, first, afterLast, memory);
        if (afterPctEncoded == NULL) {
            return NULL;
        }
        first = afterPctEncoded;
        goto tail_call;
    }

    case '@':
    case URI_SET_SUB_DELIMS(URI_UT):
    case URI_SET_UNRESERVED(URI_UT):
        first += 1;
        goto tail_call;

    case '/': {
        const char * afterZeroMoreSlashSegs;
        const char * afterSegment;
        if (!uriPushPathSegmentA(state, state->uri->scheme.first, first,
                                       memory)) { /* SEGMENT BOTH */
            uriStopMallocA(state, memory);
            return NULL;
        }
        state->uri->scheme.first = NULL; /* Not a scheme, reset */
        afterSegment = uriParseSegmentA(state, first + 1, afterLast, memory);
        if (afterSegment == NULL) {
            return NULL;
        }
        if (!uriPushPathSegmentA(state, first + 1, afterSegment,
                                       memory)) { /* SEGMENT BOTH */
            uriStopMallocA(state, memory);
            return NULL;
        }
        afterZeroMoreSlashSegs =
            uriParseZeroMoreSlashSegsA(state, afterSegment, afterLast, memory);
        if (afterZeroMoreSlashSegs == NULL) {
            return NULL;
        }
        return uriParseUriTailA(state, afterZeroMoreSlashSegs, afterLast, memory);
    }

    default:
        if (!uriPushPathSegmentA(state, state->uri->scheme.first, first,
                                       memory)) { /* SEGMENT BOTH */
            uriStopMallocA(state, memory);
            return NULL;
        }
        state->uri->scheme.first = NULL; /* Not a scheme, reset */
        return uriParseUriTailA(state, first, afterLast, memory);
    }
}

/*
 * [ownHost]-><[>[ipLit2][authorityTwo]
 * [ownHost]->[ownHost2] // can take <NULL>
 */
static const char * uriParseOwnHostA(UriParserStateA * state,
                                                          const char * first,
                                                          const char * afterLast,
                                                          UriMemoryManager * memory) {
    if (first >= afterLast) {
        state->uri->hostText.afterLast = afterLast; /* HOST END */
        return afterLast;
    }

    switch (*first) {
    case '[': {
        const char * const afterIpLit2 =
            uriParseIpLit2A(state, first + 1, afterLast, memory);
        if (afterIpLit2 == NULL) {
            return NULL;
        }
        state->uri->hostText.first = first + 1; /* HOST BEGIN */
        return uriParseAuthorityTwoA(state, afterIpLit2, afterLast);
    }

    default:
        return uriParseOwnHost2A(state, first, afterLast, memory);
    }
}

static UriBool uriOnExitOwnHost2A(UriParserStateA * state,
                                                   const char * first,
                                                   UriMemoryManager * memory) {
    state->uri->hostText.afterLast = first; /* HOST END */

    /* Valid IPv4 or just a regname? */
    state->uri->hostData.ip4 = memory->malloc(
        memory, 1 * sizeof(UriIp4)); /* Freed when stopping on parse error */
    if (state->uri->hostData.ip4 == NULL) {
        return URI_FALSE; /* Raises malloc error */
    }
    if (uriParseIpFourAddressA(state->uri->hostData.ip4->data,
                                     state->uri->hostText.first,
                                     state->uri->hostText.afterLast)) {
        /* Not IPv4 */
        memory->free(memory, state->uri->hostData.ip4);
        state->uri->hostData.ip4 = NULL;
    }
    return URI_TRUE; /* Success */
}

/*
 * [ownHost2]->[authorityTwo] // can take <NULL>
 * [ownHost2]->[pctSubUnres][ownHost2]
 */
static const char * uriParseOwnHost2A(UriParserStateA * state,
                                                const char * first,
                                                const char * afterLast,
                                                UriMemoryManager * memory) {
tail_call:
    if (first >= afterLast) {
        if (!uriOnExitOwnHost2A(state, first, memory)) {
            uriStopMallocA(state, memory);
            return NULL;
        }
        return afterLast;
    }

    switch (*first) {
    case '%':
    case URI_SET_SUB_DELIMS(URI_UT):
    case URI_SET_UNRESERVED(URI_UT): {
        const char * const afterPctSubUnres =
            uriParsePctSubUnresA(state, first, afterLast, memory);
        if (afterPctSubUnres == NULL) {
            return NULL;
        }
        first = afterPctSubUnres;
        goto tail_call;
    }

    default:
        if (!uriOnExitOwnHost2A(state, first, memory)) {
            uriStopMallocA(state, memory);
            return NULL;
        }
        return uriParseAuthorityTwoA(state, first, afterLast);
    }
}

static UriBool uriOnExitOwnHostUserInfoA(UriParserStateA * state,
                                                          const char * first,
                                                          UriMemoryManager * memory) {
    state->uri->hostText.first =
        state->uri->userInfo.first; /* Host instead of userInfo, update */
    state->uri->userInfo.first = NULL; /* Not a userInfo, reset */
    state->uri->hostText.afterLast = first; /* HOST END */

    /* Valid IPv4 or just a regname? */
    state->uri->hostData.ip4 = memory->malloc(
        memory, 1 * sizeof(UriIp4)); /* Freed when stopping on parse error */
    if (state->uri->hostData.ip4 == NULL) {
        return URI_FALSE; /* Raises malloc error */
    }
    if (uriParseIpFourAddressA(state->uri->hostData.ip4->data,
                                     state->uri->hostText.first,
                                     state->uri->hostText.afterLast)) {
        /* Not IPv4 */
        memory->free(memory, state->uri->hostData.ip4);
        state->uri->hostData.ip4 = NULL;
    }
    return URI_TRUE; /* Success */
}

/*
 * [ownHostUserInfoNz]->[pctSubUnres][ownHostUserInfo]
 * [ownHostUserInfoNz]-><:>[ownPortUserInfo]
 * [ownHostUserInfoNz]-><@>[ownHost]
 *
 * [ownHostUserInfo]->[ownHostUserInfoNz]
 * [ownHostUserInfo]-><NULL>
 */
static const char * uriParseOwnHostUserInfoNzA(UriParserStateA * state,
                                                         const char * first,
                                                         const char * afterLast,
                                                         UriMemoryManager * memory) {
    const char * const originalFirst = first;

    while (first < afterLast) {
        switch (*first) {
        case '%':
        case URI_SET_SUB_DELIMS(URI_UT):
        case URI_SET_UNRESERVED(URI_UT): {
            const char * const afterPctSubUnres =
                uriParsePctSubUnresA(state, first, afterLast, memory);
            if (afterPctSubUnres == NULL) {
                return NULL;
            }
            first = afterPctSubUnres;
            break;
        }

        default:
            goto done_looping;
            break;
        }
    }

done_looping:
    if (first < afterLast) {
        switch (*first) {
        case ':':
            state->uri->hostText.afterLast = first; /* HOST END */
            state->uri->portText.first = first + 1; /* PORT BEGIN */
            return uriParseOwnPortUserInfoA(state, first + 1, afterLast, memory);

        case '@':
            state->uri->userInfo.afterLast = first; /* USERINFO END */
            state->uri->hostText.first = first + 1; /* HOST BEGIN */
            return uriParseOwnHostA(state, first + 1, afterLast, memory);

        default:
            break;
        }
    }

    if (first == originalFirst) {
        uriStopSyntaxA(state, afterLast, memory);
        return NULL;
    }

    if (!uriOnExitOwnHostUserInfoA(state, first, memory)) {
        uriStopMallocA(state, memory);
        return NULL;
    }

    return first;
}

static UriBool uriOnExitOwnPortUserInfoA(UriParserStateA * state,
                                                          const char * first,
                                                          UriMemoryManager * memory) {
    state->uri->hostText.first =
        state->uri->userInfo.first; /* Host instead of userInfo, update */
    state->uri->userInfo.first = NULL; /* Not a userInfo, reset */
    state->uri->portText.afterLast = first; /* PORT END */

    /* Valid IPv4 or just a regname? */
    state->uri->hostData.ip4 = memory->malloc(
        memory, 1 * sizeof(UriIp4)); /* Freed when stopping on parse error */
    if (state->uri->hostData.ip4 == NULL) {
        return URI_FALSE; /* Raises malloc error */
    }
    if (uriParseIpFourAddressA(state->uri->hostData.ip4->data,
                                     state->uri->hostText.first,
                                     state->uri->hostText.afterLast)) {
        /* Not IPv4 */
        memory->free(memory, state->uri->hostData.ip4);
        state->uri->hostData.ip4 = NULL;
    }
    return URI_TRUE; /* Success */
}

/*
 * [ownPortUserInfo]->[ALPHA][ownUserInfo]
 * [ownPortUserInfo]->[DIGIT][ownPortUserInfo]
 * [ownPortUserInfo]-><.>[ownUserInfo]
 * [ownPortUserInfo]-><_>[ownUserInfo]
 * [ownPortUserInfo]-><~>[ownUserInfo]
 * [ownPortUserInfo]-><->[ownUserInfo]
 * [ownPortUserInfo]->[subDelims][ownUserInfo]
 * [ownPortUserInfo]->[pctEncoded][ownUserInfo]
 * [ownPortUserInfo]-><:>[ownUserInfo]
 * [ownPortUserInfo]-><@>[ownHost]
 * [ownPortUserInfo]-><NULL>
 */
static const char * uriParseOwnPortUserInfoA(UriParserStateA * state,
                                                       const char * first,
                                                       const char * afterLast,
                                                       UriMemoryManager * memory) {
tail_call:
    if (first >= afterLast) {
        if (!uriOnExitOwnPortUserInfoA(state, first, memory)) {
            uriStopMallocA(state, memory);
            return NULL;
        }
        return afterLast;
    }

    switch (*first) {
    case URI_SET_SUB_DELIMS(URI_UT):
    /* begin unreserved (except alpha and digit) */
    case '-':
    case '.':
    case '_':
    case '~':
    /* end unreserved (except alpha and digit) */
    case ':':
    case URI_SET_ALPHA(URI_UT):
        state->uri->hostText.afterLast = NULL; /* Not a host, reset */
        state->uri->portText.first = NULL; /* Not a port, reset */
        return uriParseOwnUserInfoA(state, first + 1, afterLast, memory);

    case URI_SET_DIGIT(URI_UT):
        first += 1;
        goto tail_call;

    case '%':
        state->uri->portText.first = NULL; /* Not a port, reset */
        const char * const afterPct =
            uriParsePctEncodedA(state, first, afterLast, memory);
        if (afterPct == NULL) {
            return NULL;
        }
        return uriParseOwnUserInfoA(state, afterPct, afterLast, memory);

    case '@':
        state->uri->hostText.afterLast = NULL; /* Not a host, reset */
        state->uri->portText.first = NULL; /* Not a port, reset */
        state->uri->userInfo.afterLast = first; /* USERINFO END */
        state->uri->hostText.first = first + 1; /* HOST BEGIN */
        return uriParseOwnHostA(state, first + 1, afterLast, memory);

    default:
        if (!uriOnExitOwnPortUserInfoA(state, first, memory)) {
            uriStopMallocA(state, memory);
            return NULL;
        }
        return first;
    }
}

/*
 * [ownUserInfo]->[pctSubUnres][ownUserInfo]
 * [ownUserInfo]-><:>[ownUserInfo]
 * [ownUserInfo]-><@>[ownHost]
 */
static const char * uriParseOwnUserInfoA(UriParserStateA * state,
                                                   const char * first,
                                                   const char * afterLast,
                                                   UriMemoryManager * memory) {
tail_call:
    if (first >= afterLast) {
        uriStopSyntaxA(state, afterLast, memory);
        return NULL;
    }

    switch (*first) {
    case '%':
    case URI_SET_SUB_DELIMS(URI_UT):
    case URI_SET_UNRESERVED(URI_UT): {
        const char * const afterPctSubUnres =
            uriParsePctSubUnresA(state, first, afterLast, memory);
        if (afterPctSubUnres == NULL) {
            return NULL;
        }
        first = afterPctSubUnres;
        goto tail_call;
    }

    case ':':
        first += 1;
        goto tail_call;

    case '@':
        /* SURE */
        state->uri->userInfo.afterLast = first; /* USERINFO END */
        state->uri->hostText.first = first + 1; /* HOST BEGIN */
        return uriParseOwnHostA(state, first + 1, afterLast, memory);

    default:
        uriStopSyntaxA(state, first, memory);
        return NULL;
    }
}

static void uriOnExitPartHelperTwoA(UriParserStateA * state) {
    state->uri->absolutePath = URI_TRUE;
}

/*
 * [partHelperTwo]->[pathAbsNoLeadSlash] // can take <NULL>
 * [partHelperTwo]-></>[authority][pathAbsEmpty]
 */
static const char *
uriParsePartHelperTwoA(UriParserStateA * state, const char * first,
                             const char * afterLast, UriMemoryManager * memory) {
    if (first >= afterLast) {
        uriOnExitPartHelperTwoA(state);
        return afterLast;
    }

    switch (*first) {
    case '/': {
        const char * const afterAuthority =
            uriParseAuthorityA(state, first + 1, afterLast, memory);
        const char * afterPathAbsEmpty;
        if (afterAuthority == NULL) {
            return NULL;
        }
        afterPathAbsEmpty =
            uriParsePathAbsEmptyA(state, afterAuthority, afterLast, memory);

        uriFixEmptyTrailSegmentA(state->uri, memory);

        return afterPathAbsEmpty;
    }

    default:
        uriOnExitPartHelperTwoA(state);
        return uriParsePathAbsNoLeadSlashA(state, first, afterLast, memory);
    }
}

/*
 * [pathAbsEmpty]-></>[segment][pathAbsEmpty]
 * [pathAbsEmpty]-><NULL>
 */
static const char * uriParsePathAbsEmptyA(UriParserStateA * state,
                                                    const char * first,
                                                    const char * afterLast,
                                                    UriMemoryManager * memory) {
tail_call:
    if (first >= afterLast) {
        return afterLast;
    }

    switch (*first) {
    case '/': {
        const char * const afterSegment =
            uriParseSegmentA(state, first + 1, afterLast, memory);
        if (afterSegment == NULL) {
            return NULL;
        }
        if (!uriPushPathSegmentA(state, first + 1, afterSegment,
                                       memory)) { /* SEGMENT BOTH */
            uriStopMallocA(state, memory);
            return NULL;
        }
        first = afterSegment;
        goto tail_call;
    }

    default:
        return first;
    }
}

/*
 * [pathAbsNoLeadSlash]->[segmentNz][zeroMoreSlashSegs]
 * [pathAbsNoLeadSlash]-><NULL>
 */
static const char *
uriParsePathAbsNoLeadSlashA(UriParserStateA * state, const char * first,
                                  const char * afterLast, UriMemoryManager * memory) {
    if (first >= afterLast) {
        return afterLast;
    }

    switch (*first) {
    case URI_SET_PCHAR(URI_UT): {
        const char * const afterSegmentNz =
            uriParseSegmentNzA(state, first, afterLast, memory);
        if (afterSegmentNz == NULL) {
            return NULL;
        }
        if (!uriPushPathSegmentA(state, first, afterSegmentNz,
                                       memory)) { /* SEGMENT BOTH */
            uriStopMallocA(state, memory);
            return NULL;
        }
        return uriParseZeroMoreSlashSegsA(state, afterSegmentNz, afterLast, memory);
    }

    default:
        return first;
    }
}

/*
 * [pathRootless]->[segmentNz][zeroMoreSlashSegs]
 */
static const char *
uriParsePathRootlessA(UriParserStateA * state, const char * first,
                            const char * afterLast, UriMemoryManager * memory) {
    const char * const afterSegmentNz =
        uriParseSegmentNzA(state, first, afterLast, memory);
    if (afterSegmentNz == NULL) {
        return NULL;
    } else {
        if (!uriPushPathSegmentA(state, first, afterSegmentNz,
                                       memory)) { /* SEGMENT BOTH */
            uriStopMallocA(state, memory);
            return NULL;
        }
    }
    return uriParseZeroMoreSlashSegsA(state, afterSegmentNz, afterLast, memory);
}

/*
 * [pchar]->[pctEncoded]
 * [pchar]->[subDelims]
 * [pchar]->[unreserved]
 * [pchar]-><:>
 * [pchar]-><@>
 */
static const char * uriParsePcharA(UriParserStateA * state,
                                             const char * first,
                                             const char * afterLast,
                                             UriMemoryManager * memory) {
    if (first >= afterLast) {
        uriStopSyntaxA(state, afterLast, memory);
        return NULL;
    }

    switch (*first) {
    case '%':
        return uriParsePctEncodedA(state, first, afterLast, memory);

    case URI_SET_PCHAR_WITHOUT_PERCENT(URI_UT):
        return first + 1;

    default:
        uriStopSyntaxA(state, first, memory);
        return NULL;
    }
}

/*
 * [pctEncoded]-><%>[HEXDIG][HEXDIG]
 */
static const char * uriParsePctEncodedA(UriParserStateA * state,
                                                  const char * first,
                                                  const char * afterLast,
                                                  UriMemoryManager * memory) {
    if (first >= afterLast) {
        uriStopSyntaxA(state, afterLast, memory);
        return NULL;
    }

    /*
    First character has already been
    checked before entering this rule.

    switch (*first) {
    case '%':
    */
    if (afterLast - first < 2) {
        uriStopSyntaxA(state, afterLast, memory);
        return NULL;
    }

    switch (first[1]) {
    case URI_SET_HEXDIG(URI_UT):
        if (afterLast - first < 3) {
            uriStopSyntaxA(state, afterLast, memory);
            return NULL;
        }

        switch (first[2]) {
        case URI_SET_HEXDIG(URI_UT):
            return first + 3;

        default:
            uriStopSyntaxA(state, first + 2, memory);
            return NULL;
        }

    default:
        uriStopSyntaxA(state, first + 1, memory);
        return NULL;
    }

    /*
    default:
            uriStopSyntaxA(state, first, memory);
            return NULL;
    }
    */
}

/*
 * [pctSubUnres]->[pctEncoded]
 * [pctSubUnres]->[subDelims]
 * [pctSubUnres]->[unreserved]
 */
static const char * uriParsePctSubUnresA(UriParserStateA * state,
                                                   const char * first,
                                                   const char * afterLast,
                                                   UriMemoryManager * memory) {
    if (first >= afterLast) {
        uriStopSyntaxA(state, afterLast, memory);
        return NULL;
    }

    switch (*first) {
    case '%':
        return uriParsePctEncodedA(state, first, afterLast, memory);

    case URI_SET_SUB_DELIMS(URI_UT):
    case URI_SET_UNRESERVED(URI_UT):
        return first + 1;

    default:
        uriStopSyntaxA(state, first, memory);
        return NULL;
    }
}

/*
 * [port]->[DIGIT][port]
 * [port]-><NULL>
 */
static const char * uriParsePortA(const char * first,
                                            const char * afterLast) {
tail_call:
    if (first >= afterLast) {
        return afterLast;
    }

    switch (*first) {
    case URI_SET_DIGIT(URI_UT):
        first += 1;
        goto tail_call;

    default:
        return first;
    }
}

/*
 * [queryFrag]->[pchar][queryFrag]
 * [queryFrag]-></>[queryFrag]
 * [queryFrag]-><?>[queryFrag]
 * [queryFrag]-><NULL>
 */
static const char * uriParseQueryFragA(UriParserStateA * state,
                                                 const char * first,
                                                 const char * afterLast,
                                                 UriMemoryManager * memory) {
tail_call:
    if (first >= afterLast) {
        return afterLast;
    }

    switch (*first) {
    case URI_SET_PCHAR(URI_UT): {
        const char * const afterPchar =
            uriParsePcharA(state, first, afterLast, memory);
        if (afterPchar == NULL) {
            return NULL;
        }
        first = afterPchar;
        goto tail_call;
    }

    case '/':
    case '?':
        first += 1;
        goto tail_call;

    default:
        return first;
    }
}

/*
 * [segment]->[pchar][segment]
 * [segment]-><NULL>
 */
static const char * uriParseSegmentA(UriParserStateA * state,
                                               const char * first,
                                               const char * afterLast,
                                               UriMemoryManager * memory) {
tail_call:
    if (first >= afterLast) {
        return afterLast;
    }

    switch (*first) {
    case URI_SET_PCHAR(URI_UT): {
        const char * const afterPchar =
            uriParsePcharA(state, first, afterLast, memory);
        if (afterPchar == NULL) {
            return NULL;
        }
        first = afterPchar;
        goto tail_call;
    }

    default:
        return first;
    }
}

/*
 * [segmentNz]->[pchar][segment]
 */
static const char * uriParseSegmentNzA(UriParserStateA * state,
                                                            const char * first,
                                                            const char * afterLast,
                                                            UriMemoryManager * memory) {
    const char * const afterPchar =
        uriParsePcharA(state, first, afterLast, memory);
    if (afterPchar == NULL) {
        return NULL;
    }
    return uriParseSegmentA(state, afterPchar, afterLast, memory);
}

static UriBool uriOnExitSegmentNzNcOrScheme2A(
    UriParserStateA * state, const char * first, UriMemoryManager * memory) {
    if (!uriPushPathSegmentA(state, state->uri->scheme.first, first,
                                   memory)) { /* SEGMENT BOTH */
        return URI_FALSE; /* Raises malloc error*/
    }
    state->uri->scheme.first = NULL; /* Not a scheme, reset */
    return URI_TRUE; /* Success */
}

/*
 * [segmentNzNcOrScheme2]->[ALPHA][segmentNzNcOrScheme2]
 * [segmentNzNcOrScheme2]->[DIGIT][segmentNzNcOrScheme2]
 * [segmentNzNcOrScheme2]->[pctEncoded][mustBeSegmentNzNc]
 * [segmentNzNcOrScheme2]->[uriTail] // can take <NULL>
 * [segmentNzNcOrScheme2]-><!>[mustBeSegmentNzNc]
 * [segmentNzNcOrScheme2]-><$>[mustBeSegmentNzNc]
 * [segmentNzNcOrScheme2]-><&>[mustBeSegmentNzNc]
 * [segmentNzNcOrScheme2]-><(>[mustBeSegmentNzNc]
 * [segmentNzNcOrScheme2]-><)>[mustBeSegmentNzNc]
 * [segmentNzNcOrScheme2]-><*>[mustBeSegmentNzNc]
 * [segmentNzNcOrScheme2]-><,>[mustBeSegmentNzNc]
 * [segmentNzNcOrScheme2]-><.>[segmentNzNcOrScheme2]
 * [segmentNzNcOrScheme2]-></>[segment][zeroMoreSlashSegs][uriTail]
 * [segmentNzNcOrScheme2]-><:>[hierPart][uriTail]
 * [segmentNzNcOrScheme2]-><;>[mustBeSegmentNzNc]
 * [segmentNzNcOrScheme2]-><@>[mustBeSegmentNzNc]
 * [segmentNzNcOrScheme2]-><_>[mustBeSegmentNzNc]
 * [segmentNzNcOrScheme2]-><~>[mustBeSegmentNzNc]
 * [segmentNzNcOrScheme2]-><+>[segmentNzNcOrScheme2]
 * [segmentNzNcOrScheme2]-><=>[mustBeSegmentNzNc]
 * [segmentNzNcOrScheme2]-><'>[mustBeSegmentNzNc]
 * [segmentNzNcOrScheme2]-><->[segmentNzNcOrScheme2]
 */
static const char * uriParseSegmentNzNcOrScheme2A(UriParserStateA * state,
                                                            const char * first,
                                                            const char * afterLast,
                                                            UriMemoryManager * memory) {
tail_call:
    if (first >= afterLast) {
        if (!uriOnExitSegmentNzNcOrScheme2A(state, first, memory)) {
            uriStopMallocA(state, memory);
            return NULL;
        }
        return afterLast;
    }

    switch (*first) {
    case '.':
    case '+':
    case '-':
    case URI_SET_ALPHA(URI_UT):
    case URI_SET_DIGIT(URI_UT):
        first += 1;
        goto tail_call;

    case '%': {
        const char * const afterPctEncoded =
            uriParsePctEncodedA(state, first, afterLast, memory);
        if (afterPctEncoded == NULL) {
            return NULL;
        }
        return uriParseMustBeSegmentNzNcA(state, afterPctEncoded, afterLast,
                                                memory);
    }

    case '!':
    case '$':
    case '&':
    case '(':
    case ')':
    case '*':
    case ',':
    case ';':
    case '@':
    case '_':
    case '~':
    case '=':
    case '\'':
        return uriParseMustBeSegmentNzNcA(state, first + 1, afterLast, memory);

    case '/': {
        const char * afterZeroMoreSlashSegs;
        const char * const afterSegment =
            uriParseSegmentA(state, first + 1, afterLast, memory);
        if (afterSegment == NULL) {
            return NULL;
        }
        if (!uriPushPathSegmentA(state, state->uri->scheme.first, first,
                                       memory)) { /* SEGMENT BOTH */
            uriStopMallocA(state, memory);
            return NULL;
        }
        state->uri->scheme.first = NULL; /* Not a scheme, reset */
        if (!uriPushPathSegmentA(state, first + 1, afterSegment,
                                       memory)) { /* SEGMENT BOTH */
            uriStopMallocA(state, memory);
            return NULL;
        }
        afterZeroMoreSlashSegs =
            uriParseZeroMoreSlashSegsA(state, afterSegment, afterLast, memory);
        if (afterZeroMoreSlashSegs == NULL) {
            return NULL;
        }
        return uriParseUriTailA(state, afterZeroMoreSlashSegs, afterLast, memory);
    }

    case ':': {
        const char * const afterHierPart =
            uriParseHierPartA(state, first + 1, afterLast, memory);
        state->uri->scheme.afterLast = first; /* SCHEME END */
        if (afterHierPart == NULL) {
            return NULL;
        }
        return uriParseUriTailA(state, afterHierPart, afterLast, memory);
    }

    default:
        if (!uriOnExitSegmentNzNcOrScheme2A(state, first, memory)) {
            uriStopMallocA(state, memory);
            return NULL;
        }
        return uriParseUriTailA(state, first, afterLast, memory);
    }
}

/*
 * [uriReference]->[ALPHA][segmentNzNcOrScheme2]
 * [uriReference]->[DIGIT][mustBeSegmentNzNc]
 * [uriReference]->[pctEncoded][mustBeSegmentNzNc]
 * [uriReference]->[subDelims][mustBeSegmentNzNc]
 * [uriReference]->[uriTail] // can take <NULL>
 * [uriReference]-><.>[mustBeSegmentNzNc]
 * [uriReference]-></>[partHelperTwo][uriTail]
 * [uriReference]-><@>[mustBeSegmentNzNc]
 * [uriReference]-><_>[mustBeSegmentNzNc]
 * [uriReference]-><~>[mustBeSegmentNzNc]
 * [uriReference]-><->[mustBeSegmentNzNc]
 */
static const char * uriParseUriReferenceA(UriParserStateA * state,
                                                    const char * first,
                                                    const char * afterLast,
                                                    UriMemoryManager * memory) {
    if (first >= afterLast) {
        return afterLast;
    }

    switch (*first) {
    case URI_SET_ALPHA(URI_UT):
        state->uri->scheme.first = first; /* SCHEME BEGIN */
        return uriParseSegmentNzNcOrScheme2A(state, first + 1, afterLast, memory);

    case URI_SET_DIGIT(URI_UT):
    case URI_SET_SUB_DELIMS(URI_UT):
    case '.':
    case '_':
    case '~':
    case '-':
    case '@':
        state->uri->scheme.first = first; /* SEGMENT BEGIN, ABUSE SCHEME POINTER */
        return uriParseMustBeSegmentNzNcA(state, first + 1, afterLast, memory);

    case '%': {
        const char * const afterPctEncoded =
            uriParsePctEncodedA(state, first, afterLast, memory);
        if (afterPctEncoded == NULL) {
            return NULL;
        }
        state->uri->scheme.first = first; /* SEGMENT BEGIN, ABUSE SCHEME POINTER */
        return uriParseMustBeSegmentNzNcA(state, afterPctEncoded, afterLast,
                                                memory);
    }

    case '/': {
        const char * const afterPartHelperTwo =
            uriParsePartHelperTwoA(state, first + 1, afterLast, memory);
        if (afterPartHelperTwo == NULL) {
            return NULL;
        }
        return uriParseUriTailA(state, afterPartHelperTwo, afterLast, memory);
    }

    default:
        return uriParseUriTailA(state, first, afterLast, memory);
    }
}

/*
 * [uriTail]-><#>[queryFrag]
 * [uriTail]-><?>[queryFrag][uriTailTwo]
 * [uriTail]-><NULL>
 */
static const char * uriParseUriTailA(UriParserStateA * state,
                                                          const char * first,
                                                          const char * afterLast,
                                                          UriMemoryManager * memory) {
    if (first >= afterLast) {
        return afterLast;
    }

    switch (*first) {
    case '#': {
        const char * const afterQueryFrag =
            uriParseQueryFragA(state, first + 1, afterLast, memory);
        if (afterQueryFrag == NULL) {
            return NULL;
        }
        state->uri->fragment.first = first + 1; /* FRAGMENT BEGIN */
        state->uri->fragment.afterLast = afterQueryFrag; /* FRAGMENT END */
        return afterQueryFrag;
    }

    case '?': {
        const char * const afterQueryFrag =
            uriParseQueryFragA(state, first + 1, afterLast, memory);
        if (afterQueryFrag == NULL) {
            return NULL;
        }
        state->uri->query.first = first + 1; /* QUERY BEGIN */
        state->uri->query.afterLast = afterQueryFrag; /* QUERY END */
        return uriParseUriTailTwoA(state, afterQueryFrag, afterLast, memory);
    }

    default:
        return first;
    }
}

/*
 * [uriTailTwo]-><#>[queryFrag]
 * [uriTailTwo]-><NULL>
 */
static const char *
uriParseUriTailTwoA(UriParserStateA * state, const char * first,
                          const char * afterLast, UriMemoryManager * memory) {
    if (first >= afterLast) {
        return afterLast;
    }

    switch (*first) {
    case '#': {
        const char * const afterQueryFrag =
            uriParseQueryFragA(state, first + 1, afterLast, memory);
        if (afterQueryFrag == NULL) {
            return NULL;
        }
        state->uri->fragment.first = first + 1; /* FRAGMENT BEGIN */
        state->uri->fragment.afterLast = afterQueryFrag; /* FRAGMENT END */
        return afterQueryFrag;
    }

    default:
        return first;
    }
}

/*
 * [zeroMoreSlashSegs]-></>[segment][zeroMoreSlashSegs]
 * [zeroMoreSlashSegs]-><NULL>
 */
static const char * uriParseZeroMoreSlashSegsA(UriParserStateA * state,
                                                         const char * first,
                                                         const char * afterLast,
                                                         UriMemoryManager * memory) {
tail_call:
    if (first >= afterLast) {
        return afterLast;
    }

    switch (*first) {
    case '/': {
        const char * const afterSegment =
            uriParseSegmentA(state, first + 1, afterLast, memory);
        if (afterSegment == NULL) {
            return NULL;
        }
        if (!uriPushPathSegmentA(state, first + 1, afterSegment,
                                       memory)) { /* SEGMENT BOTH */
            uriStopMallocA(state, memory);
            return NULL;
        }
        first = afterSegment;
        goto tail_call;
    }

    default:
        return first;
    }
}

static void uriResetParserStateExceptUriA(UriParserStateA
                                                           * state) {
    UriUriA * const uriBackup = state->uri;
    memset(state, 0, sizeof(UriParserStateA));
    state->uri = uriBackup;
}

static UriBool uriPushPathSegmentA(UriParserStateA * state,
                                                    const char * first,
                                                    const char * afterLast,
                                                    UriMemoryManager * memory) {
    UriPathSegmentA * segment =
        memory->calloc(memory, 1, sizeof(UriPathSegmentA));
    if (segment == NULL) {
        return URI_FALSE; /* Raises malloc error */
    }
    if (first == afterLast) {
        segment->text.first = uriSafeToPointToA;
        segment->text.afterLast = uriSafeToPointToA;
    } else {
        segment->text.first = first;
        segment->text.afterLast = afterLast;
    }

    /* First segment ever? */
    if (state->uri->pathHead == NULL) {
        /* First segment ever, set head and tail */
        state->uri->pathHead = segment;
        state->uri->pathTail = segment;
    } else {
        /* Append, update tail */
        state->uri->pathTail->next = segment;
        state->uri->pathTail = segment;
    }

    return URI_TRUE; /* Success */
}

int uriParseUriExA(UriParserStateA * state, const char * first,
                         const char * afterLast) {
    return uriParseUriExMmA(state, first, afterLast, NULL);
}

static int uriParseUriExMmA(UriParserStateA * state, const char * first,
                                  const char * afterLast, UriMemoryManager * memory) {
    const char * afterUriReference;
    UriUriA * uri;

    /* Check params */
    if ((state == NULL) || (first == NULL) || (afterLast == NULL)) {
        return URI_ERROR_NULL;
    }
    URI_CHECK_MEMORY_MANAGER(memory); /* may return */

    uri = state->uri;

    /* Init parser */
    uriResetParserStateExceptUriA(state);
    uriResetUriA(uri);

    /* Parse */
    afterUriReference = uriParseUriReferenceA(state, first, afterLast, memory);
    if (afterUriReference == NULL) {
        /* Waterproof errorPos <= afterLast */
        if (state->errorPos && (state->errorPos > afterLast)) {
            state->errorPos = afterLast;
        }
        return state->errorCode;
    }
    if (afterUriReference != afterLast) {
        if (afterUriReference < afterLast) {
            uriStopSyntaxA(state, afterUriReference, memory);
        } else {
            uriStopSyntaxA(state, afterLast, memory);
        }
        return state->errorCode;
    }
    return URI_SUCCESS;
}

int uriParseUriA(UriParserStateA * state, const char * text) {
    if ((state == NULL) || (text == NULL)) {
        return URI_ERROR_NULL;
    }
    return uriParseUriExA(state, text, text + strlen(text));
}

int uriParseSingleUriA(UriUriA * uri, const char * text,
                             const char ** errorPos) {
    return uriParseSingleUriExA(uri, text, NULL, errorPos);
}

int uriParseSingleUriExA(UriUriA * uri, const char * first,
                               const char * afterLast, const char ** errorPos) {
    if ((afterLast == NULL) && (first != NULL)) {
        afterLast = first + strlen(first);
    }
    return uriParseSingleUriExMmA(uri, first, afterLast, errorPos, NULL);
}

int uriParseSingleUriExMmA(UriUriA * uri, const char * first,
                                 const char * afterLast, const char ** errorPos,
                                 UriMemoryManager * memory) {
    UriParserStateA state;
    int res;

    /* Check params */
    if ((uri == NULL) || (first == NULL) || (afterLast == NULL)) {
        return URI_ERROR_NULL;
    }
    URI_CHECK_MEMORY_MANAGER(memory); /* may return */

    state.uri = uri;

    res = uriParseUriExMmA(&state, first, afterLast, memory);

    if (res != URI_SUCCESS) {
        if (errorPos != NULL) {
            *errorPos = state.errorPos;
        }
        uriFreeUriMembersMmA(uri, memory);
    }

    return res;
}

void uriFreeUriMembersA(UriUriA * uri) {
    uriFreeUriMembersMmA(uri, NULL);
}

int uriFreeUriMembersMmA(UriUriA * uri, UriMemoryManager * memory) {
    if (uri == NULL) {
        return URI_ERROR_NULL;
    }

    URI_CHECK_MEMORY_MANAGER(memory); /* may return */

    if (uri->owner) {
        /* Scheme */
        if (uri->scheme.first != NULL) {
            if (uri->scheme.first != uri->scheme.afterLast) {
                memory->free(memory, (char *)uri->scheme.first);
            }
            uri->scheme.first = NULL;
            uri->scheme.afterLast = NULL;
        }

        /* User info */
        if (uri->userInfo.first != NULL) {
            if (uri->userInfo.first != uri->userInfo.afterLast) {
                memory->free(memory, (char *)uri->userInfo.first);
            }
            uri->userInfo.first = NULL;
            uri->userInfo.afterLast = NULL;
        }

        /* Host data - IPvFuture (may affect host text) */
        if (uri->hostData.ipFuture.first != NULL) {
            /* NOTE: .hostData.ipFuture holds the very same range pointers
             *       as .hostText; we must not free memory twice. */
            uri->hostText.first = NULL;
            uri->hostText.afterLast = NULL;

            if (uri->hostData.ipFuture.first != uri->hostData.ipFuture.afterLast) {
                memory->free(memory, (char *)uri->hostData.ipFuture.first);
            }
            uri->hostData.ipFuture.first = NULL;
            uri->hostData.ipFuture.afterLast = NULL;
        }

        /* Host text (after IPvFuture, see above) */
        if (uri->hostText.first != NULL) {
            if (uri->hostText.first != uri->hostText.afterLast) {
                memory->free(memory, (char *)uri->hostText.first);
            }
            uri->hostText.first = NULL;
            uri->hostText.afterLast = NULL;
        }
    }

    /* Host data - IPv4 */
    if (uri->hostData.ip4 != NULL) {
        memory->free(memory, uri->hostData.ip4);
        uri->hostData.ip4 = NULL;
    }

    /* Host data - IPv6 */
    if (uri->hostData.ip6 != NULL) {
        memory->free(memory, uri->hostData.ip6);
        uri->hostData.ip6 = NULL;
    }

    /* Port text */
    if (uri->owner && (uri->portText.first != NULL)) {
        if (uri->portText.first != uri->portText.afterLast) {
            memory->free(memory, (char *)uri->portText.first);
        }
        uri->portText.first = NULL;
        uri->portText.afterLast = NULL;
    }

    /* Path */
    uriFreeUriPathA(uri, memory);

    if (uri->owner) {
        /* Query */
        if (uri->query.first != NULL) {
            if (uri->query.first != uri->query.afterLast) {
                memory->free(memory, (char *)uri->query.first);
            }
            uri->query.first = NULL;
            uri->query.afterLast = NULL;
        }

        /* Fragment */
        if (uri->fragment.first != NULL) {
            if (uri->fragment.first != uri->fragment.afterLast) {
                memory->free(memory, (char *)uri->fragment.first);
            }
            uri->fragment.first = NULL;
            uri->fragment.afterLast = NULL;
        }
    }

    return URI_SUCCESS;
}

UriBool uri_TESTING_ONLY_ParseIpSixA(const char * text) {
    UriMemoryManager * const memory = &defaultMemoryManager;
    UriUriA uri;
    UriParserStateA parser;
    const char * const afterIpSix = text + strlen(text);
    const char * res;

    uriResetUriA(&uri);
    parser.uri = &uri;
    uriResetParserStateExceptUriA(&parser);
    parser.uri->hostData.ip6 = memory->malloc(memory, 1 * sizeof(UriIp6));
    res = uriParseIPv6address2A(&parser, text, afterIpSix, memory);
    uriFreeUriMembersMmA(&uri, memory);
    return res == afterIpSix ? URI_TRUE : URI_FALSE;
}

UriBool uri_TESTING_ONLY_ParseIpFourA(const char * text) {
    unsigned char octets[4];
    int res = uriParseIpFourAddressA(octets, text, text + strlen(text));
    return (res == URI_SUCCESS) ? URI_TRUE : URI_FALSE;
}



/* ---- UriNormalizeBase.c ---- */

UriBool uriIsUnreserved(int code) {
    switch (code) {
    case L'a': /* ALPHA */
    case L'A':
    case L'b':
    case L'B':
    case L'c':
    case L'C':
    case L'd':
    case L'D':
    case L'e':
    case L'E':
    case L'f':
    case L'F':
    case L'g':
    case L'G':
    case L'h':
    case L'H':
    case L'i':
    case L'I':
    case L'j':
    case L'J':
    case L'k':
    case L'K':
    case L'l':
    case L'L':
    case L'm':
    case L'M':
    case L'n':
    case L'N':
    case L'o':
    case L'O':
    case L'p':
    case L'P':
    case L'q':
    case L'Q':
    case L'r':
    case L'R':
    case L's':
    case L'S':
    case L't':
    case L'T':
    case L'u':
    case L'U':
    case L'v':
    case L'V':
    case L'w':
    case L'W':
    case L'x':
    case L'X':
    case L'y':
    case L'Y':
    case L'z':
    case L'Z':
    case L'0': /* DIGIT */
    case L'1':
    case L'2':
    case L'3':
    case L'4':
    case L'5':
    case L'6':
    case L'7':
    case L'8':
    case L'9':
    case L'-': /* "-" / "." / "_" / "~" */
    case L'.':
    case L'_':
    case L'~':
        return URI_TRUE;

    default:
        return URI_FALSE;
    }
}

/* ---- UriNormalize.c ---- */
/**
 * @file UriNormalize.c
 * Holds the RFC 3986 %URI normalization implementation.
 * NOTE: This source file includes itself twice.
 */

/* What encodings are enabled? */


#  include <assert.h>
#  include <stdint.h>  // SIZE_MAX

static int uriNormalizeSyntaxEngineA(UriUriA * uri, unsigned int inMask,
                                           unsigned int * outMask,
                                           UriMemoryManager * memory);

static UriBool uriMakeRangeOwnerA(unsigned int * revertMask, unsigned int maskTest,
                                        UriTextRangeA * range,
                                        UriMemoryManager * memory);
static UriBool uriMakeOwnerEngineA(UriUriA * uri, unsigned int * revertMask,
                                         UriMemoryManager * memory);

static void uriFixPercentEncodingInplaceA(const char * first,
                                                const char ** afterLast);
static UriBool uriFixPercentEncodingMallocA(const char ** first,
                                                  const char ** afterLast,
                                                  UriMemoryManager * memory);
static void uriFixPercentEncodingEngineA(const char * inFirst,
                                               const char * inAfterLast,
                                               const char * outFirst,
                                               const char ** outAfterLast);

static UriBool uriContainsUppercaseLettersA(const char * first,
                                                  const char * afterLast);
static UriBool uriContainsUglyPercentEncodingA(const char * first,
                                                     const char * afterLast);

static void uriLowercaseInplaceA(const char * first,
                                       const char * afterLast);
static void uriLowercaseInplaceExceptPercentEncodingA(const char * first,
                                                            const char * afterLast);
static UriBool uriLowercaseMallocA(const char ** first,
                                         const char ** afterLast,
                                         UriMemoryManager * memory);

void uriPreventLeakageA(UriUriA * uri, unsigned int revertMask,
                              UriMemoryManager * memory) {
    if (revertMask & URI_NORMALIZE_SCHEME) {
        /* NOTE: A scheme cannot be the empty string
         *       so no need to compare .first with .afterLast, here. */
        memory->free(memory, (char *)uri->scheme.first);
        uri->scheme.first = NULL;
        uri->scheme.afterLast = NULL;
    }

    if (revertMask & URI_NORMALIZE_USER_INFO) {
        if (uri->userInfo.first != uri->userInfo.afterLast) {
            memory->free(memory, (char *)uri->userInfo.first);
        }
        uri->userInfo.first = NULL;
        uri->userInfo.afterLast = NULL;
    }

    if (revertMask & URI_NORMALIZE_HOST) {
        if (uri->hostData.ipFuture.first != NULL) {
            /* IPvFuture */
            /* NOTE: An IPvFuture address cannot be the empty string
             *       so no need to compare .first with .afterLast, here. */
            memory->free(memory, (char *)uri->hostData.ipFuture.first);
            uri->hostData.ipFuture.first = NULL;
            uri->hostData.ipFuture.afterLast = NULL;
            uri->hostText.first = NULL;
            uri->hostText.afterLast = NULL;
        } else if (uri->hostText.first != NULL) {
            /* Regname */
            if (uri->hostText.first != uri->hostText.afterLast) {
                memory->free(memory, (char *)uri->hostText.first);
            }
            uri->hostText.first = NULL;
            uri->hostText.afterLast = NULL;
        }
    }

    /* NOTE: Port cannot happen! */

    if (revertMask & URI_NORMALIZE_PATH) {
        UriPathSegmentA * walker = uri->pathHead;
        while (walker != NULL) {
            UriPathSegmentA * const next = walker->next;
            if (walker->text.afterLast > walker->text.first) {
                memory->free(memory, (char *)walker->text.first);
            }
            memory->free(memory, walker);
            walker = next;
        }
        uri->pathHead = NULL;
        uri->pathTail = NULL;
    }

    if (revertMask & URI_NORMALIZE_QUERY) {
        if (uri->query.first != uri->query.afterLast) {
            memory->free(memory, (char *)uri->query.first);
        }
        uri->query.first = NULL;
        uri->query.afterLast = NULL;
    }

    if (revertMask & URI_NORMALIZE_FRAGMENT) {
        if (uri->fragment.first != uri->fragment.afterLast) {
            memory->free(memory, (char *)uri->fragment.first);
        }
        uri->fragment.first = NULL;
        uri->fragment.afterLast = NULL;
    }
}

static UriBool uriContainsUppercaseLettersA(const char * first,
                                                             const char * afterLast) {
    if ((first != NULL) && (afterLast != NULL) && (afterLast > first)) {
        const char * i = first;
        for (; i < afterLast; i++) {
            /* 6.2.2.1 Case Normalization: uppercase letters in scheme or host */
            if ((*i >= 'A') && (*i <= 'Z')) {
                return URI_TRUE;
            }
        }
    }
    return URI_FALSE;
}

static UriBool uriContainsUglyPercentEncodingA(
    const char * first, const char * afterLast) {
    if ((first != NULL) && (afterLast != NULL) && (afterLast > first)) {
        const char * i = first;
        for (; i + 2 < afterLast; i++) {
            if (i[0] == '%') {
                /* 6.2.2.1 Case Normalization: *
                 * lowercase percent-encodings */
                if (((i[1] >= 'a') && (i[1] <= 'f'))
                    || ((i[2] >= 'a') && (i[2] <= 'f'))) {
                    return URI_TRUE;
                } else {
                    /* 6.2.2.2 Percent-Encoding Normalization: *
                     * percent-encoded unreserved characters   */
                    const unsigned char left = uriHexdigToIntA(i[1]);
                    const unsigned char right = uriHexdigToIntA(i[2]);
                    const int code = 16 * left + right;
                    if (uriIsUnreserved(code)) {
                        return URI_TRUE;
                    }
                }
            }
        }
    }
    return URI_FALSE;
}

static void uriLowercaseInplaceA(const char * first,
                                                  const char * afterLast) {
    if ((first != NULL) && (afterLast != NULL) && (afterLast > first)) {
        char * i = (char *)first;
        const int lowerUpperDiff = ('a' - 'A');
        for (; i < afterLast; i++) {
            if ((*i >= 'A') && (*i <= 'Z')) {
                *i = (char)(*i + lowerUpperDiff);
            }
        }
    }
}

static void
uriLowercaseInplaceExceptPercentEncodingA(const char * first,
                                                const char * afterLast) {
    if ((first != NULL) && (afterLast != NULL) && (afterLast > first)) {
        char * i = (char *)first;
        const int lowerUpperDiff = ('a' - 'A');
        for (; i < afterLast; i++) {
            if ((*i >= 'A') && (*i <= 'Z')) {
                *i = (char)(*i + lowerUpperDiff);
            } else if (*i == '%') {
                if (i + 3 >= afterLast) {
                    return;
                }
                i += 2;
            }
        }
    }
}

static UriBool uriLowercaseMallocA(const char ** first,
                                                    const char ** afterLast,
                                                    UriMemoryManager * memory) {
    const int lowerUpperDiff = ('a' - 'A');
    char * buffer;
    size_t i = 0;

    if ((first == NULL) || (afterLast == NULL) || (*first == NULL)
        || (*afterLast == NULL)) {
        return URI_FALSE;
    }

    const size_t lenInChars = *afterLast - *first;
    if (lenInChars == 0) {
        return URI_TRUE;
    }

    // Detect and avoid integer overflow
    if (lenInChars > SIZE_MAX / sizeof(char)) {
        return URI_FALSE;
    }

    buffer = memory->malloc(memory, lenInChars * sizeof(char));
    if (buffer == NULL) {
        return URI_FALSE;
    }

    for (; i < lenInChars; i++) {
        if (((*first)[i] >= 'A') && ((*first)[i] <= 'Z')) {
            buffer[i] = (char)((*first)[i] + lowerUpperDiff);
        } else {
            buffer[i] = (*first)[i];
        }
    }

    *first = buffer;
    *afterLast = buffer + lenInChars;
    return URI_TRUE;
}

/* NOTE: Implementation must stay inplace-compatible */
static void
uriFixPercentEncodingEngineA(const char * inFirst, const char * inAfterLast,
                                   const char * outFirst,
                                   const char ** outAfterLast) {
    char * write = (char *)outFirst;
    const size_t lenInChars = inAfterLast - inFirst;
    size_t i = 0;

    /* All but last two */
    for (; i + 2 < lenInChars; i++) {
        if (inFirst[i] != '%') {
            write[0] = inFirst[i];
            write++;
        } else {
            /* 6.2.2.2 Percent-Encoding Normalization: *
             * percent-encoded unreserved characters   */
            const char one = inFirst[i + 1];
            const char two = inFirst[i + 2];
            const unsigned char left = uriHexdigToIntA(one);
            const unsigned char right = uriHexdigToIntA(two);
            const int code = 16 * left + right;
            if (uriIsUnreserved(code)) {
                write[0] = (char)(code);
                write++;
            } else {
                /* 6.2.2.1 Case Normalization: *
                 * uppercase percent-encodings */
                write[0] = '%';
                write[1] = uriHexToLetterExA(left, URI_TRUE);
                write[2] = uriHexToLetterExA(right, URI_TRUE);
                write += 3;
            }

            i += 2; /* For the two chars of the percent group we just ate */
        }
    }

    /* Last two */
    for (; i < lenInChars; i++) {
        write[0] = inFirst[i];
        write++;
    }

    *outAfterLast = write;
}

static void uriFixPercentEncodingInplaceA(const char * first,
                                                           const char ** afterLast) {
    /* Death checks */
    if ((first == NULL) || (afterLast == NULL) || (*afterLast == NULL)) {
        return;
    }

    /* Fix inplace */
    uriFixPercentEncodingEngineA(first, *afterLast, first, afterLast);
}

static UriBool uriFixPercentEncodingMallocA(const char ** first,
                                                             const char ** afterLast,
                                                             UriMemoryManager * memory) {
    char * buffer;

    /* Death checks */
    if ((first == NULL) || (afterLast == NULL) || (*first == NULL)
        || (*afterLast == NULL)) {
        return URI_FALSE;
    }

    /* Old text length */
    const size_t lenInChars = *afterLast - *first;
    if (lenInChars == 0) {
        return URI_TRUE;
    }

    // Detect and avoid integer overflow
    if (lenInChars > SIZE_MAX / sizeof(char)) {
        return URI_FALSE;
    }

    /* New buffer */
    buffer = memory->malloc(memory, lenInChars * sizeof(char));
    if (buffer == NULL) {
        return URI_FALSE;
    }

    /* Fix on copy */
    uriFixPercentEncodingEngineA(*first, *afterLast, buffer, afterLast);
    *first = buffer;
    return URI_TRUE;
}

static UriBool uriMakeRangeOwnerA(unsigned int * revertMask,
                                                   unsigned int maskTest,
                                                   UriTextRangeA * range,
                                                   UriMemoryManager * memory) {
    if (((*revertMask & maskTest) == 0) && (range->first != NULL)
        && (range->afterLast != NULL) && (range->afterLast > range->first)) {
        if (uriCopyRangeA(range, range, memory) == URI_FALSE) {
            return URI_FALSE;
        }
        *revertMask |= maskTest;
    }
    return URI_TRUE;
}

static UriBool uriMakeOwnerEngineA(UriUriA * uri,
                                                    unsigned int * revertMask,
                                                    UriMemoryManager * memory) {
    UriPathSegmentA * walker = uri->pathHead;
    if (!uriMakeRangeOwnerA(revertMask, URI_NORMALIZE_SCHEME, &(uri->scheme),
                                  memory)
        || !uriMakeRangeOwnerA(revertMask, URI_NORMALIZE_USER_INFO,
                                     &(uri->userInfo), memory)
        || !uriMakeRangeOwnerA(revertMask, URI_NORMALIZE_QUERY, &(uri->query),
                                     memory)
        || !uriMakeRangeOwnerA(revertMask, URI_NORMALIZE_FRAGMENT, &(uri->fragment),
                                     memory)) {
        return URI_FALSE; /* Raises malloc error */
    }

    /* Host */
    if ((*revertMask & URI_NORMALIZE_HOST) == 0) {
        if (uri->hostData.ipFuture.first != NULL) {
            /* IPvFuture */
            if (!uriMakeRangeOwnerA(revertMask, URI_NORMALIZE_HOST,
                                          &(uri->hostData.ipFuture), memory)) {
                return URI_FALSE; /* Raises malloc error */
            }
            uri->hostText.first = uri->hostData.ipFuture.first;
            uri->hostText.afterLast = uri->hostData.ipFuture.afterLast;
        } else if (uri->hostText.first != NULL) {
            /* Regname */
            if (!uriMakeRangeOwnerA(revertMask, URI_NORMALIZE_HOST,
                                          &(uri->hostText), memory)) {
                return URI_FALSE; /* Raises malloc error */
            }
        }
    }

    /* Path */
    if ((*revertMask & URI_NORMALIZE_PATH) == 0) {
        while (walker != NULL) {
            if (!uriMakeRangeOwnerA(revertMask, 0, &(walker->text), memory)) {
                /* Free allocations done so far and kill path */

                /* Kill path to one before walker (if any) */
                UriPathSegmentA * ranger = uri->pathHead;
                while (ranger != walker) {
                    UriPathSegmentA * const next = ranger->next;
                    if ((ranger->text.first != NULL) && (ranger->text.afterLast != NULL)
                        && (ranger->text.afterLast > ranger->text.first)) {
                        memory->free(memory, (char *)ranger->text.first);
                    }
                    memory->free(memory, ranger);
                    ranger = next;
                }

                /* Kill path from walker */
                while (walker != NULL) {
                    UriPathSegmentA * const next = walker->next;
                    memory->free(memory, walker);
                    walker = next;
                }

                uri->pathHead = NULL;
                uri->pathTail = NULL;
                return URI_FALSE; /* Raises malloc error */
            }
            walker = walker->next;
        }
        *revertMask |= URI_NORMALIZE_PATH;
    }

    /* Port text, must come last so we don't have to undo that one if it fails. *
     * Otherwise we would need and extra enum flag for it although the port      *
     * cannot go unnormalized...                                                */
    if (!uriMakeRangeOwnerA(revertMask, 0, &(uri->portText), memory)) {
        return URI_FALSE; /* Raises malloc error */
    }

    return URI_TRUE;
}

unsigned int uriNormalizeSyntaxMaskRequiredA(const UriUriA * uri) {
    unsigned int outMask = URI_NORMALIZED; /* for NULL uri */
    uriNormalizeSyntaxMaskRequiredExA(uri, &outMask);
    return outMask;
}

int uriNormalizeSyntaxMaskRequiredExA(const UriUriA * uri,
                                            unsigned int * outMask) {
    UriMemoryManager * const memory = NULL; /* no use of memory manager */

#  if defined(__GNUC__)  && ((__GNUC__ > 4)  || ((__GNUC__ == 4) && defined(__GNUC_MINOR__) && (__GNUC_MINOR__ >= 2)))
    /* Slower code that fixes a warning, not sure if this is a smart idea */
    UriUriA writeableClone;
#  endif

    if ((uri == NULL) || (outMask == NULL)) {
        return URI_ERROR_NULL;
    }

#  if defined(__GNUC__)  && ((__GNUC__ > 4)  || ((__GNUC__ == 4) && defined(__GNUC_MINOR__) && (__GNUC_MINOR__ >= 2)))
    /* Slower code that fixes a warning, not sure if this is a smart idea */
    memcpy(&writeableClone, uri, 1 * sizeof(UriUriA));
    uriNormalizeSyntaxEngineA(&writeableClone, 0, outMask, memory);
#  else
    uriNormalizeSyntaxEngineA((UriUriA *)uri, 0, outMask, memory);
#  endif
    return URI_SUCCESS;
}

int uriNormalizeSyntaxExA(UriUriA * uri, unsigned int mask) {
    return uriNormalizeSyntaxExMmA(uri, mask, NULL);
}

int uriNormalizeSyntaxExMmA(UriUriA * uri, unsigned int mask,
                                  UriMemoryManager * memory) {
    URI_CHECK_MEMORY_MANAGER(memory); /* may return */
    return uriNormalizeSyntaxEngineA(uri, mask, NULL, memory);
}

int uriNormalizeSyntaxA(UriUriA * uri) {
    return uriNormalizeSyntaxExA(uri, (unsigned int)-1);
}

static const char * uriPastLeadingZerosA(const char * first,
                                                   const char * afterLast) {
    assert(first != NULL);
    assert(afterLast != NULL);
    assert(first != afterLast);

    /* Find the first non-zero character */
    const char * remainderFirst = first;
    while ((remainderFirst < afterLast) && (remainderFirst[0] == '0')) {
        remainderFirst++;
    }

    /* Is the string /all/ zeros? */
    if (remainderFirst == afterLast) {
        /* Yes, and length is >=1 because we ruled out the empty string earlier;
         * pull back onto rightmost zero */
        assert(remainderFirst > first);
        remainderFirst--;
        assert(remainderFirst[0] == '0');
    }

    return remainderFirst;
}

static void uriDropLeadingZerosInplaceA(char * first,
                                              const char ** afterLast) {
    assert(first != NULL);
    assert(afterLast != NULL);
    assert(*afterLast != NULL);

    if (first == *afterLast) {
        return;
    }

    const char * const remainderFirst = uriPastLeadingZerosA(first, *afterLast);

    if (remainderFirst > first) {
        const size_t remainderLen = *afterLast - remainderFirst;
        memmove(first, remainderFirst, remainderLen * sizeof(char));
        first[remainderLen] = '\0';
        *afterLast = first + remainderLen;
    }
}

static void uriAdvancePastLeadingZerosA(const char ** first,
                                              const char * afterLast) {
    assert(first != NULL);
    assert(*first != NULL);
    assert(afterLast != NULL);

    if (*first == afterLast) {
        return;
    }

    const char * const remainderFirst = uriPastLeadingZerosA(*first, afterLast);

    /* Cut off leading zeros */
    *first = remainderFirst;
}

static int uriNormalizeSyntaxEngineA(UriUriA * uri,
                                                      unsigned int inMask,
                                                      unsigned int * outMask,
                                                      UriMemoryManager * memory) {
    unsigned int revertMask = URI_NORMALIZED;

    /* Not just doing inspection? -> memory manager required! */
    if (outMask == NULL) {
        assert(memory != NULL);
    }

    if (uri == NULL) {
        if (outMask != NULL) {
            *outMask = URI_NORMALIZED;
            return URI_SUCCESS;
        } else {
            return URI_ERROR_NULL;
        }
    }

    if (outMask != NULL) {
        /* Reset mask */
        *outMask = URI_NORMALIZED;
    } else if (inMask == URI_NORMALIZED) {
        /* Nothing to do */
        return URI_SUCCESS;
    }

    /* Scheme, host */
    if (outMask != NULL) {
        const UriBool normalizeScheme =
            uriContainsUppercaseLettersA(uri->scheme.first, uri->scheme.afterLast);
        const UriBool normalizeHostCase = uriContainsUppercaseLettersA(
            uri->hostText.first, uri->hostText.afterLast);
        if (normalizeScheme) {
            *outMask |= URI_NORMALIZE_SCHEME;
        }

        if (normalizeHostCase) {
            *outMask |= URI_NORMALIZE_HOST;
        } else {
            const UriBool normalizeHostPrecent = uriContainsUglyPercentEncodingA(
                uri->hostText.first, uri->hostText.afterLast);
            if (normalizeHostPrecent) {
                *outMask |= URI_NORMALIZE_HOST;
            }
        }
    } else {
        /* Scheme */
        if ((inMask & URI_NORMALIZE_SCHEME) && (uri->scheme.first != NULL)) {
            if (uri->owner) {
                uriLowercaseInplaceA(uri->scheme.first, uri->scheme.afterLast);
            } else {
                if (!uriLowercaseMallocA(&(uri->scheme.first),
                                               &(uri->scheme.afterLast), memory)) {
                    uriPreventLeakageA(uri, revertMask, memory);
                    return URI_ERROR_MALLOC;
                }
                revertMask |= URI_NORMALIZE_SCHEME;
            }
        }

        /* Host */
        if (inMask & URI_NORMALIZE_HOST) {
            if (uri->hostData.ipFuture.first != NULL) {
                /* IPvFuture */
                if (uri->owner) {
                    uriLowercaseInplaceA(uri->hostData.ipFuture.first,
                                               uri->hostData.ipFuture.afterLast);
                } else {
                    if (!uriLowercaseMallocA(&(uri->hostData.ipFuture.first),
                                                   &(uri->hostData.ipFuture.afterLast),
                                                   memory)) {
                        uriPreventLeakageA(uri, revertMask, memory);
                        return URI_ERROR_MALLOC;
                    }
                    revertMask |= URI_NORMALIZE_HOST;
                }
                uri->hostText.first = uri->hostData.ipFuture.first;
                uri->hostText.afterLast = uri->hostData.ipFuture.afterLast;
            } else if ((uri->hostText.first != NULL) && (uri->hostData.ip4 == NULL)) {
                /* Regname or IPv6 */
                if (uri->owner) {
                    uriFixPercentEncodingInplaceA(uri->hostText.first,
                                                        &(uri->hostText.afterLast));
                } else {
                    if (!uriFixPercentEncodingMallocA(
                            &(uri->hostText.first), &(uri->hostText.afterLast), memory)) {
                        uriPreventLeakageA(uri, revertMask, memory);
                        return URI_ERROR_MALLOC;
                    }
                    revertMask |= URI_NORMALIZE_HOST;
                }

                uriLowercaseInplaceExceptPercentEncodingA(uri->hostText.first,
                                                                uri->hostText.afterLast);
            }
        }
    }

    /* Port */
    if (outMask != NULL) {
        /* Is there a port even? */
        if (uri->portText.first != NULL) {
            /* Determine whether the port is already normalized, i.e. either "", "0" or no
             * leading zeros */
            const size_t portLen = uri->portText.afterLast - uri->portText.first;
            if ((portLen > 1) && (uri->portText.first[0] == '0')) {
                *outMask |= URI_NORMALIZE_PORT;
            }
        }
    } else {
        /* Normalize the port, i.e. drop leading zeros (except for string "0") */
        if ((inMask & URI_NORMALIZE_PORT) && (uri->portText.first != NULL)) {
            if (uri->owner) {
                uriDropLeadingZerosInplaceA((char *)uri->portText.first,
                                                  &(uri->portText.afterLast));
            } else {
                uriAdvancePastLeadingZerosA(&(uri->portText.first),
                                                  uri->portText.afterLast);
            }
        }
    }

    /* User info */
    if (outMask != NULL) {
        const UriBool normalizeUserInfo = uriContainsUglyPercentEncodingA(
            uri->userInfo.first, uri->userInfo.afterLast);
        if (normalizeUserInfo) {
            *outMask |= URI_NORMALIZE_USER_INFO;
        }
    } else {
        if ((inMask & URI_NORMALIZE_USER_INFO) && (uri->userInfo.first != NULL)) {
            if (uri->owner) {
                uriFixPercentEncodingInplaceA(uri->userInfo.first,
                                                    &(uri->userInfo.afterLast));
            } else {
                if (!uriFixPercentEncodingMallocA(
                        &(uri->userInfo.first), &(uri->userInfo.afterLast), memory)) {
                    uriPreventLeakageA(uri, revertMask, memory);
                    return URI_ERROR_MALLOC;
                }
                revertMask |= URI_NORMALIZE_USER_INFO;
            }
        }
    }

    /* Path */
    if (outMask != NULL) {
        const UriPathSegmentA * walker = uri->pathHead;
        while (walker != NULL) {
            const char * const first = walker->text.first;
            const char * const afterLast = walker->text.afterLast;
            if ((first != NULL) && (afterLast != NULL) && (afterLast > first)
                && ((((afterLast - first) == 1) && (first[0] == '.'))
                    || (((afterLast - first) == 2) && (first[0] == '.')
                        && (first[1] == '.'))
                    || uriContainsUglyPercentEncodingA(first, afterLast))) {
                *outMask |= URI_NORMALIZE_PATH;
                break;
            }
            walker = walker->next;
        }
    } else if (inMask & URI_NORMALIZE_PATH) {
        UriPathSegmentA * walker;
        const UriBool relative =
            ((uri->scheme.first == NULL) && !uri->absolutePath) ? URI_TRUE : URI_FALSE;

        /* Fix percent-encoding for each segment */
        walker = uri->pathHead;
        if (uri->owner) {
            while (walker != NULL) {
                uriFixPercentEncodingInplaceA(walker->text.first,
                                                    &(walker->text.afterLast));
                walker = walker->next;
            }
        } else {
            while (walker != NULL) {
                if (!uriFixPercentEncodingMallocA(
                        &(walker->text.first), &(walker->text.afterLast), memory)) {
                    uriPreventLeakageA(uri, revertMask, memory);
                    return URI_ERROR_MALLOC;
                }
                walker = walker->next;
            }
            revertMask |= URI_NORMALIZE_PATH;
        }

        /* 6.2.2.3 Path Segment Normalization */
        if (!uriRemoveDotSegmentsExA(
                uri, relative,
                (uri->owner == URI_TRUE) || ((revertMask & URI_NORMALIZE_PATH) != 0),
                memory)) {
            uriPreventLeakageA(uri, revertMask, memory);
            return URI_ERROR_MALLOC;
        }
        uriFixEmptyTrailSegmentA(uri, memory);
    }

    /* Query, fragment */
    if (outMask != NULL) {
        const UriBool normalizeQuery =
            uriContainsUglyPercentEncodingA(uri->query.first, uri->query.afterLast);
        const UriBool normalizeFragment = uriContainsUglyPercentEncodingA(
            uri->fragment.first, uri->fragment.afterLast);
        if (normalizeQuery) {
            *outMask |= URI_NORMALIZE_QUERY;
        }

        if (normalizeFragment) {
            *outMask |= URI_NORMALIZE_FRAGMENT;
        }
    } else {
        /* Query */
        if ((inMask & URI_NORMALIZE_QUERY) && (uri->query.first != NULL)) {
            if (uri->owner) {
                uriFixPercentEncodingInplaceA(uri->query.first,
                                                    &(uri->query.afterLast));
            } else {
                if (!uriFixPercentEncodingMallocA(
                        &(uri->query.first), &(uri->query.afterLast), memory)) {
                    uriPreventLeakageA(uri, revertMask, memory);
                    return URI_ERROR_MALLOC;
                }
                revertMask |= URI_NORMALIZE_QUERY;
            }
        }

        /* Fragment */
        if ((inMask & URI_NORMALIZE_FRAGMENT) && (uri->fragment.first != NULL)) {
            if (uri->owner) {
                uriFixPercentEncodingInplaceA(uri->fragment.first,
                                                    &(uri->fragment.afterLast));
            } else {
                if (!uriFixPercentEncodingMallocA(
                        &(uri->fragment.first), &(uri->fragment.afterLast), memory)) {
                    uriPreventLeakageA(uri, revertMask, memory);
                    return URI_ERROR_MALLOC;
                }
                revertMask |= URI_NORMALIZE_FRAGMENT;
            }
        }
    }

    /* Dup all not duped yet */
    if ((outMask == NULL) && !uri->owner) {
        if (!uriMakeOwnerEngineA(uri, &revertMask, memory)) {
            uriPreventLeakageA(uri, revertMask, memory);
            return URI_ERROR_MALLOC;
        }
        uri->owner = URI_TRUE;
    }

    return URI_SUCCESS;
}

int uriMakeOwnerMmA(UriUriA * uri, UriMemoryManager * memory) {
    unsigned int revertMask = URI_NORMALIZED;

    URI_CHECK_MEMORY_MANAGER(memory); /* may return */

    if (uri == NULL) {
        return URI_ERROR_NULL;
    }

    if (uri->owner == URI_TRUE) {
        return URI_SUCCESS;
    }

    if (!uriMakeOwnerEngineA(uri, &revertMask, memory)) {
        uriPreventLeakageA(uri, revertMask, memory);
        return URI_ERROR_MALLOC;
    }

    uri->owner = URI_TRUE;

    return URI_SUCCESS;
}

int uriMakeOwnerA(UriUriA * uri) {
    return uriMakeOwnerMmA(uri, NULL);
}


/* ---- UriRecompose.c ---- */
/* What encodings are enabled? */


#  include <limits.h>  // INT_MAX
#  include <stdint.h>  // SIZE_MAX

static int uriToStringEngineA(char * dest, const UriUriA * uri,
                                    int maxChars, int * charsWritten,
                                    int * charsRequired);

int uriToStringCharsRequiredA(const UriUriA * uri, int * charsRequired) {
    const int MAX_CHARS = ((unsigned int)-1) >> 1;
    return uriToStringEngineA(NULL, uri, MAX_CHARS, NULL, charsRequired);
}

int uriToStringA(char * dest, const UriUriA * uri, int maxChars,
                       int * charsWritten) {
    return uriToStringEngineA(dest, uri, maxChars, charsWritten, NULL);
}

static int uriToStringEngineA(char * dest, const UriUriA * uri,
                                               int maxChars, int * charsWritten,
                                               int * charsRequired) {
    int written = 0;
    if ((uri == NULL) || ((dest == NULL) && (charsRequired == NULL))) {
        if (charsWritten != NULL) {
            *charsWritten = 0;
        }
        return URI_ERROR_NULL;
    }

    if (maxChars < 1) {
        if (charsWritten != NULL) {
            *charsWritten = 0;
        }
        return URI_ERROR_TOSTRING_TOO_LONG;
    }
    maxChars--; /* So we don't have to subtract 1 for '\0' all the time */

    /* NOTE: The curly brackets here force deeper indent (and that's all) */
    {
        {
            {
                /* clang-format off */
    /* [01/19] result = "" */
                /* clang-format on */
                if (dest != NULL) {
                    dest[0] = '\0';
                } else {
                    (*charsRequired) = 0;
                }
                /* clang-format off */
    /* [02/19] if defined(scheme) then */
                /* clang-format on */
                if (uri->scheme.first != NULL) {
                    /* clang-format off */
    /* [03/19]     append scheme to result; */
                    /* clang-format on */
                    const size_t charsToWrite = uri->scheme.afterLast - uri->scheme.first;
                    if (dest != NULL) {
                        // Detect and avoid integer overflow
                        if (charsToWrite > (size_t)INT_MAX - written) {
                            return URI_ERROR_TOSTRING_TOO_LONG;
                        }

                        if (written + charsToWrite <= (size_t)maxChars) {
                            // Detect and avoid integer overflow
                            if (charsToWrite > SIZE_MAX / sizeof(char)) {
                                return URI_ERROR_TOSTRING_TOO_LONG;
                            }

                            memcpy(dest + written, uri->scheme.first,
                                   charsToWrite * sizeof(char));
                            written += charsToWrite;
                        } else {
                            dest[0] = '\0';
                            if (charsWritten != NULL) {
                                *charsWritten = 0;
                            }
                            return URI_ERROR_TOSTRING_TOO_LONG;
                        }
                    } else {
                        // Detect and avoid integer overflow
                        if (charsToWrite > (size_t)INT_MAX - *charsRequired) {
                            return URI_ERROR_TOSTRING_TOO_LONG;
                        }

                        (*charsRequired) += charsToWrite;
                    }
                    /* clang-format off */
    /* [04/19]     append ":" to result; */
                    /* clang-format on */
                    if (dest != NULL) {
                        if (written + 1 <= maxChars) {
                            memcpy(dest + written, ":", 1 * sizeof(char));
                            written += 1;
                        } else {
                            dest[0] = '\0';
                            if (charsWritten != NULL) {
                                *charsWritten = 0;
                            }
                            return URI_ERROR_TOSTRING_TOO_LONG;
                        }
                    } else {
                        (*charsRequired) += 1;
                    }
                    /* clang-format off */
    /* [05/19] endif; */
                    /* clang-format on */
                }
                /* clang-format off */
    /* [06/19] if defined(authority) then */
                /* clang-format on */
                if (uriHasHostA(uri)) {
                    /* clang-format off */
    /* [07/19]     append "//" to result; */
                    /* clang-format on */
                    if (dest != NULL) {
                        if (written + 2 <= maxChars) {
                            memcpy(dest + written, "//", 2 * sizeof(char));
                            written += 2;
                        } else {
                            dest[0] = '\0';
                            if (charsWritten != NULL) {
                                *charsWritten = 0;
                            }
                            return URI_ERROR_TOSTRING_TOO_LONG;
                        }
                    } else {
                        (*charsRequired) += 2;
                    }
                    /* clang-format off */
    /* [08/19]     append authority to result; */
                    /* clang-format on */
                    /* UserInfo */
                    if (uri->userInfo.first != NULL) {
                        const size_t charsToWrite =
                            uri->userInfo.afterLast - uri->userInfo.first;
                        if (dest != NULL) {
                            // Detect and avoid integer overflow
                            if (charsToWrite > (size_t)INT_MAX - written) {
                                return URI_ERROR_TOSTRING_TOO_LONG;
                            }

                            if (written + charsToWrite <= (size_t)maxChars) {
                                // Detect and avoid integer overflow
                                if (charsToWrite > SIZE_MAX / sizeof(char)) {
                                    return URI_ERROR_TOSTRING_TOO_LONG;
                                }

                                memcpy(dest + written, uri->userInfo.first,
                                       charsToWrite * sizeof(char));
                                written += charsToWrite;
                            } else {
                                dest[0] = '\0';
                                if (charsWritten != NULL) {
                                    *charsWritten = 0;
                                }
                                return URI_ERROR_TOSTRING_TOO_LONG;
                            }

                            if (written + 1 <= maxChars) {
                                memcpy(dest + written, "@", 1 * sizeof(char));
                                written += 1;
                            } else {
                                dest[0] = '\0';
                                if (charsWritten != NULL) {
                                    *charsWritten = 0;
                                }
                                return URI_ERROR_TOSTRING_TOO_LONG;
                            }
                        } else {
                            // Detect and avoid integer overflow
                            if ((charsToWrite > (size_t)INT_MAX - 1)
                                || (charsToWrite + 1
                                    > (size_t)INT_MAX - *charsRequired)) {
                                return URI_ERROR_TOSTRING_TOO_LONG;
                            }

                            (*charsRequired) += charsToWrite + 1;
                        }
                    }

                    /* Host */
                    if (uri->hostData.ip4 != NULL) {
                        /* IPv4 */
                        int i = 0;
                        for (; i < 4; i++) {
                            const unsigned char value = uri->hostData.ip4->data[i];
                            const int charsToWrite =
                                (value > 99) ? 3 : ((value > 9) ? 2 : 1);
                            if (dest != NULL) {
                                if (written + charsToWrite <= maxChars) {
                                    char text[4];
                                    if (value > 99) {
                                        text[0] = '0' + (value / 100);
                                        text[1] = '0' + ((value % 100) / 10);
                                        text[2] = '0' + (value % 10);
                                    } else if (value > 9) {
                                        text[0] = '0' + (value / 10);
                                        text[1] = '0' + (value % 10);
                                    } else {
                                        text[0] = '0' + value;
                                    }
                                    text[charsToWrite] = '\0';
                                    memcpy(dest + written, text,
                                           charsToWrite * sizeof(char));
                                    written += charsToWrite;
                                } else {
                                    dest[0] = '\0';
                                    if (charsWritten != NULL) {
                                        *charsWritten = 0;
                                    }
                                    return URI_ERROR_TOSTRING_TOO_LONG;
                                }
                                if (i < 3) {
                                    if (written + 1 <= maxChars) {
                                        memcpy(dest + written, ".",
                                               1 * sizeof(char));
                                        written += 1;
                                    } else {
                                        dest[0] = '\0';
                                        if (charsWritten != NULL) {
                                            *charsWritten = 0;
                                        }
                                        return URI_ERROR_TOSTRING_TOO_LONG;
                                    }
                                }
                            } else {
                                (*charsRequired) += charsToWrite + ((i == 3) ? 0 : 1);
                            }
                        }
                    } else if (uri->hostData.ip6 != NULL) {
                        /* IPv6 */
                        int i = 0;
                        if (dest != NULL) {
                            if (written + 1 <= maxChars) {
                                memcpy(dest + written, "[", 1 * sizeof(char));
                                written += 1;
                            } else {
                                dest[0] = '\0';
                                if (charsWritten != NULL) {
                                    *charsWritten = 0;
                                }
                                return URI_ERROR_TOSTRING_TOO_LONG;
                            }
                        } else {
                            (*charsRequired) += 1;
                        }

                        for (; i < 16; i++) {
                            const unsigned char value = uri->hostData.ip6->data[i];
                            if (dest != NULL) {
                                if (written + 2 <= maxChars) {
                                    char text[3];
                                    text[0] =
                                        uriHexToLetterExA(value / 16, URI_FALSE);
                                    text[1] =
                                        uriHexToLetterExA(value % 16, URI_FALSE);
                                    text[2] = '\0';
                                    memcpy(dest + written, text, 2 * sizeof(char));
                                    written += 2;
                                } else {
                                    dest[0] = '\0';
                                    if (charsWritten != NULL) {
                                        *charsWritten = 0;
                                    }
                                    return URI_ERROR_TOSTRING_TOO_LONG;
                                }
                            } else {
                                (*charsRequired) += 2;
                            }
                            if (((i & 1) == 1) && (i < 15)) {
                                if (dest != NULL) {
                                    if (written + 1 <= maxChars) {
                                        memcpy(dest + written, ":",
                                               1 * sizeof(char));
                                        written += 1;
                                    } else {
                                        dest[0] = '\0';
                                        if (charsWritten != NULL) {
                                            *charsWritten = 0;
                                        }
                                        return URI_ERROR_TOSTRING_TOO_LONG;
                                    }
                                } else {
                                    (*charsRequired) += 1;
                                }
                            }
                        }

                        if (dest != NULL) {
                            if (written + 1 <= maxChars) {
                                memcpy(dest + written, "]", 1 * sizeof(char));
                                written += 1;
                            } else {
                                dest[0] = '\0';
                                if (charsWritten != NULL) {
                                    *charsWritten = 0;
                                }
                                return URI_ERROR_TOSTRING_TOO_LONG;
                            }
                        } else {
                            (*charsRequired) += 1;
                        }
                    } else if (uri->hostData.ipFuture.first != NULL) {
                        /* IPvFuture */
                        const size_t charsToWrite = uri->hostData.ipFuture.afterLast
                                                    - uri->hostData.ipFuture.first;
                        if (dest != NULL) {
                            if (written + 1 <= maxChars) {
                                memcpy(dest + written, "[", 1 * sizeof(char));
                                written += 1;
                            } else {
                                dest[0] = '\0';
                                if (charsWritten != NULL) {
                                    *charsWritten = 0;
                                }
                                return URI_ERROR_TOSTRING_TOO_LONG;
                            }

                            // Detect and avoid integer overflow
                            if (charsToWrite > (size_t)INT_MAX - written) {
                                return URI_ERROR_TOSTRING_TOO_LONG;
                            }

                            if (written + charsToWrite <= (size_t)maxChars) {
                                // Detect and avoid integer overflow
                                if (charsToWrite > SIZE_MAX / sizeof(char)) {
                                    return URI_ERROR_TOSTRING_TOO_LONG;
                                }

                                memcpy(dest + written, uri->hostData.ipFuture.first,
                                       charsToWrite * sizeof(char));
                                written += charsToWrite;
                            } else {
                                dest[0] = '\0';
                                if (charsWritten != NULL) {
                                    *charsWritten = 0;
                                }
                                return URI_ERROR_TOSTRING_TOO_LONG;
                            }

                            if (written + 1 <= maxChars) {
                                memcpy(dest + written, "]", 1 * sizeof(char));
                                written += 1;
                            } else {
                                dest[0] = '\0';
                                if (charsWritten != NULL) {
                                    *charsWritten = 0;
                                }
                                return URI_ERROR_TOSTRING_TOO_LONG;
                            }
                        } else {
                            // Detect and avoid integer overflow
                            if ((charsToWrite > (size_t)INT_MAX - 1 - 1)
                                || (1 + charsToWrite + 1
                                    > (size_t)INT_MAX - *charsRequired)) {
                                return URI_ERROR_TOSTRING_TOO_LONG;
                            }

                            (*charsRequired) += 1 + charsToWrite + 1;
                        }
                    } else if (uri->hostText.first != NULL) {
                        /* Regname */
                        const size_t charsToWrite =
                            uri->hostText.afterLast - uri->hostText.first;
                        if (dest != NULL) {
                            // Detect and avoid integer overflow
                            if (charsToWrite > (size_t)INT_MAX - written) {
                                return URI_ERROR_TOSTRING_TOO_LONG;
                            }

                            if (written + charsToWrite <= (size_t)maxChars) {
                                // Detect and avoid integer overflow
                                if (charsToWrite > SIZE_MAX / sizeof(char)) {
                                    return URI_ERROR_TOSTRING_TOO_LONG;
                                }

                                memcpy(dest + written, uri->hostText.first,
                                       charsToWrite * sizeof(char));
                                written += charsToWrite;
                            } else {
                                dest[0] = '\0';
                                if (charsWritten != NULL) {
                                    *charsWritten = 0;
                                }
                                return URI_ERROR_TOSTRING_TOO_LONG;
                            }
                        } else {
                            // Detect and avoid integer overflow
                            if (charsToWrite > (size_t)INT_MAX - *charsRequired) {
                                return URI_ERROR_TOSTRING_TOO_LONG;
                            }

                            (*charsRequired) += charsToWrite;
                        }
                    }

                    /* Port */
                    if (uri->portText.first != NULL) {
                        const size_t charsToWrite =
                            uri->portText.afterLast - uri->portText.first;
                        if (dest != NULL) {
                            /* Leading ':' */
                            if (written + 1 <= maxChars) {
                                memcpy(dest + written, ":", 1 * sizeof(char));
                                written += 1;
                            } else {
                                dest[0] = '\0';
                                if (charsWritten != NULL) {
                                    *charsWritten = 0;
                                }
                                return URI_ERROR_TOSTRING_TOO_LONG;
                            }

                            // Detect and avoid integer overflow
                            if (charsToWrite > (size_t)INT_MAX - written) {
                                return URI_ERROR_TOSTRING_TOO_LONG;
                            }

                            /* Port number */
                            if (written + charsToWrite <= (size_t)maxChars) {
                                // Detect and avoid integer overflow
                                if (charsToWrite > SIZE_MAX / sizeof(char)) {
                                    return URI_ERROR_TOSTRING_TOO_LONG;
                                }

                                memcpy(dest + written, uri->portText.first,
                                       charsToWrite * sizeof(char));
                                written += charsToWrite;
                            } else {
                                dest[0] = '\0';
                                if (charsWritten != NULL) {
                                    *charsWritten = 0;
                                }
                                return URI_ERROR_TOSTRING_TOO_LONG;
                            }
                        } else {
                            // Detect and avoid integer overflow
                            if ((charsToWrite > (size_t)INT_MAX - 1)
                                || (1 + charsToWrite
                                    > (size_t)INT_MAX - *charsRequired)) {
                                return URI_ERROR_TOSTRING_TOO_LONG;
                            }

                            (*charsRequired) += 1 + charsToWrite;
                        }
                    }
                    /* clang-format off */
    /* [09/19] endif; */
                    /* clang-format on */
                }
                /* clang-format off */
    /* [10/19] append path to result; */
                /* clang-format on */
                /* Slash needed here? */
                if (uri->absolutePath
                    || ((uri->pathHead != NULL) && uriHasHostA(uri))) {
                    if (dest != NULL) {
                        if (written + 1 <= maxChars) {
                            memcpy(dest + written, "/", 1 * sizeof(char));
                            written += 1;
                        } else {
                            dest[0] = '\0';
                            if (charsWritten != NULL) {
                                *charsWritten = 0;
                            }
                            return URI_ERROR_TOSTRING_TOO_LONG;
                        }
                    } else {
                        (*charsRequired) += 1;
                    }
                }

                if (uri->pathHead != NULL) {
                    UriPathSegmentA * walker = uri->pathHead;
                    do {
                        const size_t charsToWrite =
                            walker->text.afterLast - walker->text.first;
                        if (dest != NULL) {
                            // Detect and avoid integer overflow
                            if (charsToWrite > (size_t)INT_MAX - written) {
                                return URI_ERROR_TOSTRING_TOO_LONG;
                            }

                            if (written + charsToWrite <= (size_t)maxChars) {
                                // Detect and avoid integer overflow
                                if (charsToWrite > SIZE_MAX / sizeof(char)) {
                                    return URI_ERROR_TOSTRING_TOO_LONG;
                                }

                                memcpy(dest + written, walker->text.first,
                                       charsToWrite * sizeof(char));
                                written += charsToWrite;
                            } else {
                                dest[0] = '\0';
                                if (charsWritten != NULL) {
                                    *charsWritten = 0;
                                }
                                return URI_ERROR_TOSTRING_TOO_LONG;
                            }
                        } else {
                            // Detect and avoid integer overflow
                            if (charsToWrite > (size_t)INT_MAX - *charsRequired) {
                                return URI_ERROR_TOSTRING_TOO_LONG;
                            }

                            (*charsRequired) += charsToWrite;
                        }

                        /* Not last segment -> append slash */
                        if (walker->next != NULL) {
                            if (dest != NULL) {
                                if (written + 1 <= maxChars) {
                                    memcpy(dest + written, "/",
                                           1 * sizeof(char));
                                    written += 1;
                                } else {
                                    dest[0] = '\0';
                                    if (charsWritten != NULL) {
                                        *charsWritten = 0;
                                    }
                                    return URI_ERROR_TOSTRING_TOO_LONG;
                                }
                            } else {
                                (*charsRequired) += 1;
                            }
                        }

                        walker = walker->next;
                    } while (walker != NULL);
                }
                /* clang-format off */
    /* [11/19] if defined(query) then */
                /* clang-format on */
                if (uri->query.first != NULL) {
                    /* clang-format off */
    /* [12/19]     append "?" to result; */
                    /* clang-format on */
                    if (dest != NULL) {
                        if (written + 1 <= maxChars) {
                            memcpy(dest + written, "?", 1 * sizeof(char));
                            written += 1;
                        } else {
                            dest[0] = '\0';
                            if (charsWritten != NULL) {
                                *charsWritten = 0;
                            }
                            return URI_ERROR_TOSTRING_TOO_LONG;
                        }
                    } else {
                        (*charsRequired) += 1;
                    }
                    /* clang-format off */
    /* [13/19]     append query to result; */
                    /* clang-format on */
                    const size_t charsToWrite = uri->query.afterLast - uri->query.first;
                    if (dest != NULL) {
                        // Detect and avoid integer overflow
                        if (charsToWrite > (size_t)INT_MAX - written) {
                            return URI_ERROR_TOSTRING_TOO_LONG;
                        }

                        if (written + charsToWrite <= (size_t)maxChars) {
                            // Detect and avoid integer overflow
                            if (charsToWrite > SIZE_MAX / sizeof(char)) {
                                return URI_ERROR_TOSTRING_TOO_LONG;
                            }

                            memcpy(dest + written, uri->query.first,
                                   charsToWrite * sizeof(char));
                            written += charsToWrite;
                        } else {
                            dest[0] = '\0';
                            if (charsWritten != NULL) {
                                *charsWritten = 0;
                            }
                            return URI_ERROR_TOSTRING_TOO_LONG;
                        }
                    } else {
                        // Detect and avoid integer overflow
                        if (charsToWrite > (size_t)INT_MAX - *charsRequired) {
                            return URI_ERROR_TOSTRING_TOO_LONG;
                        }

                        (*charsRequired) += charsToWrite;
                    }
                    /* clang-format off */
    /* [14/19] endif; */
                    /* clang-format on */
                }
                /* clang-format off */
    /* [15/19] if defined(fragment) then */
                /* clang-format on */
                if (uri->fragment.first != NULL) {
                    /* clang-format off */
    /* [16/19]     append "#" to result; */
                    /* clang-format on */
                    if (dest != NULL) {
                        if (written + 1 <= maxChars) {
                            memcpy(dest + written, "#", 1 * sizeof(char));
                            written += 1;
                        } else {
                            dest[0] = '\0';
                            if (charsWritten != NULL) {
                                *charsWritten = 0;
                            }
                            return URI_ERROR_TOSTRING_TOO_LONG;
                        }
                    } else {
                        (*charsRequired) += 1;
                    }
                    /* clang-format off */
    /* [17/19]     append fragment to result; */
                    /* clang-format on */
                    const size_t charsToWrite =
                        uri->fragment.afterLast - uri->fragment.first;
                    if (dest != NULL) {
                        // Detect and avoid integer overflow
                        if (charsToWrite > (size_t)INT_MAX - written) {
                            return URI_ERROR_TOSTRING_TOO_LONG;
                        }

                        if (written + charsToWrite <= (size_t)maxChars) {
                            // Detect and avoid integer overflow
                            if (charsToWrite > SIZE_MAX / sizeof(char)) {
                                return URI_ERROR_TOSTRING_TOO_LONG;
                            }

                            memcpy(dest + written, uri->fragment.first,
                                   charsToWrite * sizeof(char));
                            written += charsToWrite;
                        } else {
                            dest[0] = '\0';
                            if (charsWritten != NULL) {
                                *charsWritten = 0;
                            }
                            return URI_ERROR_TOSTRING_TOO_LONG;
                        }
                    } else {
                        // Detect and avoid integer overflow
                        if (charsToWrite > (size_t)INT_MAX - *charsRequired) {
                            return URI_ERROR_TOSTRING_TOO_LONG;
                        }

                        (*charsRequired) += charsToWrite;
                    }
                    /* clang-format off */
    /* [18/19] endif; */
                    /* clang-format on */
                }
                /* clang-format off */
    /* [19/19] return result; */
                /* clang-format on */
                if (dest != NULL) {
                    dest[written++] = '\0';
                    if (charsWritten != NULL) {
                        *charsWritten = written;
                    }
                }
                return URI_SUCCESS;
            }
        }
    }
}


/* ---- UriResolve.c ---- */
/* What encodings are enabled? */


/* Appends a relative URI to an absolute. The last path segment of
 * the absolute URI is replaced. */
static UriBool uriMergePathA(UriUriA * absWork,
                                              const UriUriA * relAppend,
                                              UriMemoryManager * memory) {
    UriPathSegmentA * sourceWalker;
    UriPathSegmentA * destPrev;
    if (relAppend->pathHead == NULL) {
        return URI_TRUE;
    }

    /* Replace last segment ("" if trailing slash) with first of append chain */
    if (absWork->pathHead == NULL) {
        UriPathSegmentA * const dup =
            memory->malloc(memory, sizeof(UriPathSegmentA));
        if (dup == NULL) {
            return URI_FALSE; /* Raises malloc error */
        }
        dup->next = NULL;
        absWork->pathHead = dup;
        absWork->pathTail = dup;
    }
    absWork->pathTail->text.first = relAppend->pathHead->text.first;
    absWork->pathTail->text.afterLast = relAppend->pathHead->text.afterLast;

    /* Append all the others */
    sourceWalker = relAppend->pathHead->next;
    if (sourceWalker == NULL) {
        return URI_TRUE;
    }
    destPrev = absWork->pathTail;

    for (;;) {
        UriPathSegmentA * const dup =
            memory->malloc(memory, sizeof(UriPathSegmentA));
        if (dup == NULL) {
            destPrev->next = NULL;
            absWork->pathTail = destPrev;
            return URI_FALSE; /* Raises malloc error */
        }
        dup->text = sourceWalker->text;
        destPrev->next = dup;

        if (sourceWalker->next == NULL) {
            absWork->pathTail = dup;
            absWork->pathTail->next = NULL;
            break;
        }
        destPrev = dup;
        sourceWalker = sourceWalker->next;
    }

    return URI_TRUE;
}

static int uriResolveAbsolutePathFlagA(UriUriA * absWork,
                                             UriMemoryManager * memory) {
    if (absWork == NULL) {
        return URI_ERROR_NULL;
    }

    if (uriHasHostA(absWork) && absWork->absolutePath) {
        /* Empty segment needed, instead? */
        if (absWork->pathHead == NULL) {
            UriPathSegmentA * const segment =
                memory->malloc(memory, sizeof(UriPathSegmentA));
            if (segment == NULL) {
                return URI_ERROR_MALLOC;
            }
            segment->text.first = uriSafeToPointToA;
            segment->text.afterLast = uriSafeToPointToA;
            segment->next = NULL;

            absWork->pathHead = segment;
            absWork->pathTail = segment;
        }

        absWork->absolutePath = URI_FALSE;
    }

    return URI_SUCCESS;
}

static int uriAddBaseUriImplA(UriUriA * absDest,
                                    const UriUriA * relSource,
                                    const UriUriA * absBase,
                                    UriResolutionOptions options,
                                    UriMemoryManager * memory) {
    UriBool relSourceHasScheme;

    if (absDest == NULL) {
        return URI_ERROR_NULL;
    }
    uriResetUriA(absDest);

    if ((relSource == NULL) || (absBase == NULL)) {
        return URI_ERROR_NULL;
    }

    /* absBase absolute? */
    if (absBase->scheme.first == NULL) {
        return URI_ERROR_ADDBASE_REL_BASE;
    }

    /* NOTE: The curly brackets here force deeper indent (and that's all) */
    {
        {
            {
                /* clang-format off */
    /* [00/32] -- A non-strict parser may ignore a scheme in the reference */
    /* [00/32] -- if it is identical to the base URI's scheme. */
    /* [00/32] if ((not strict) and (R.scheme == Base.scheme)) then */
                /* clang-format on */
                relSourceHasScheme =
                    (relSource->scheme.first != NULL) ? URI_TRUE : URI_FALSE;
                if ((options & URI_RESOLVE_IDENTICAL_SCHEME_COMPAT)
                    && (absBase->scheme.first != NULL)
                    && (relSource->scheme.first != NULL)
                    && (uriRangeEqualsA(&(absBase->scheme),
                                              &(relSource->scheme)))) {
                    /* clang-format off */
    /* [00/32]     undefine(R.scheme); */
                    /* clang-format on */
                    relSourceHasScheme = URI_FALSE;
                    /* clang-format off */
    /* [00/32] endif; */
                    /* clang-format on */
                }

                /* clang-format off */
    /* [01/32] if defined(R.scheme) then */
                /* clang-format on */
                if (relSourceHasScheme) {
                    /* clang-format off */
    /* [02/32]     T.scheme = R.scheme; */
                    /* clang-format on */
                    absDest->scheme = relSource->scheme;
                    /* clang-format off */
    /* [03/32]     T.authority = R.authority; */
                    /* clang-format on */
                    if (!uriCopyAuthorityA(absDest, relSource, memory)) {
                        return URI_ERROR_MALLOC;
                    }
                    /* clang-format off */
    /* [04/32]     T.path = remove_dot_segments(R.path); */
                    /* clang-format on */
                    if (!uriCopyPathA(absDest, relSource, memory)) {
                        return URI_ERROR_MALLOC;
                    }
                    if (!uriRemoveDotSegmentsAbsoluteA(absDest, memory)) {
                        return URI_ERROR_MALLOC;
                    }
                    /* clang-format off */
    /* [05/32]     T.query = R.query; */
                    /* clang-format on */
                    absDest->query = relSource->query;
                    /* clang-format off */
    /* [06/32] else */
                    /* clang-format on */
                } else {
                    /* clang-format off */
    /* [07/32]     if defined(R.authority) then */
                    /* clang-format on */
                    if (uriHasHostA(relSource)) {
                        /* clang-format off */
    /* [08/32]         T.authority = R.authority; */
                        /* clang-format on */
                        if (!uriCopyAuthorityA(absDest, relSource, memory)) {
                            return URI_ERROR_MALLOC;
                        }
                        /* clang-format off */
    /* [09/32]         T.path = remove_dot_segments(R.path); */
                        /* clang-format on */
                        if (!uriCopyPathA(absDest, relSource, memory)) {
                            return URI_ERROR_MALLOC;
                        }
                        if (!uriRemoveDotSegmentsAbsoluteA(absDest, memory)) {
                            return URI_ERROR_MALLOC;
                        }
                        /* clang-format off */
    /* [10/32]         T.query = R.query; */
                        /* clang-format on */
                        absDest->query = relSource->query;
                        /* clang-format off */
    /* [11/32]     else */
                        /* clang-format on */
                    } else {
                        /* clang-format off */
    /* [28/32]         T.authority = Base.authority; */
                        /* clang-format on */
                        if (!uriCopyAuthorityA(absDest, absBase, memory)) {
                            return URI_ERROR_MALLOC;
                        }
                        /* clang-format off */
    /* [12/32]         if (R.path == "") then */
                        /* clang-format on */
                        if (relSource->pathHead == NULL && !relSource->absolutePath) {
                            /* clang-format off */
    /* [13/32]             T.path = Base.path; */
                            /* clang-format on */
                            if (!uriCopyPathA(absDest, absBase, memory)) {
                                return URI_ERROR_MALLOC;
                            }
                            /* clang-format off */
    /* [14/32]             if defined(R.query) then */
                            /* clang-format on */
                            if (relSource->query.first != NULL) {
                                /* clang-format off */
    /* [15/32]                 T.query = R.query; */
                                /* clang-format on */
                                absDest->query = relSource->query;
                                /* clang-format off */
    /* [16/32]             else */
                                /* clang-format on */
                            } else {
                                /* clang-format off */
    /* [17/32]                 T.query = Base.query; */
                                /* clang-format on */
                                absDest->query = absBase->query;
                                /* clang-format off */
    /* [18/32]             endif; */
                                /* clang-format on */
                            }
                            /* clang-format off */
    /* [19/32]         else */
                            /* clang-format on */
                        } else {
                            /* clang-format off */
    /* [20/32]             if (R.path starts-with "/") then */
                            /* clang-format on */
                            if (relSource->absolutePath) {
                                int res;
                                /* clang-format off */
    /* [21/32]                 T.path = remove_dot_segments(R.path); */
                                /* clang-format on */
                                if (!uriCopyPathA(absDest, relSource, memory)) {
                                    return URI_ERROR_MALLOC;
                                }
                                res = uriResolveAbsolutePathFlagA(absDest, memory);
                                if (res != URI_SUCCESS) {
                                    return res;
                                }
                                if (!uriRemoveDotSegmentsAbsoluteA(absDest,
                                                                         memory)) {
                                    return URI_ERROR_MALLOC;
                                }
                                /* clang-format off */
    /* [22/32]             else */
                                /* clang-format on */
                            } else {
                                /* clang-format off */
    /* [23/32]                 T.path = merge(Base.path, R.path); */
                                /* clang-format on */
                                if (!uriCopyPathA(absDest, absBase, memory)) {
                                    return URI_ERROR_MALLOC;
                                }
                                if (!uriMergePathA(absDest, relSource, memory)) {
                                    return URI_ERROR_MALLOC;
                                }
                                /* clang-format off */
    /* [24/32]                 T.path = remove_dot_segments(T.path); */
                                /* clang-format on */
                                if (!uriRemoveDotSegmentsAbsoluteA(absDest,
                                                                         memory)) {
                                    return URI_ERROR_MALLOC;
                                }

                                if (!uriFixAmbiguityA(absDest, memory)) {
                                    return URI_ERROR_MALLOC;
                                }
                                /* clang-format off */
    /* [25/32]             endif; */
                            }
    /* clang-format off */
    /* [26/32]             T.query = R.query; */
                            /* clang-format on */
                            absDest->query = relSource->query;
                            /* clang-format off */
    /* [27/32]         endif; */
                            /* clang-format on */
                        }
                        uriFixEmptyTrailSegmentA(absDest, memory);
                        /* clang-format off */
    /* [29/32]     endif; */
                        /* clang-format on */
                    }
                    /* clang-format off */
    /* [30/32]     T.scheme = Base.scheme; */
                    /* clang-format on */
                    absDest->scheme = absBase->scheme;
                    /* clang-format off */
    /* [31/32] endif; */
                    /* clang-format on */
                }
                /* clang-format off */
    /* [32/32] T.fragment = R.fragment; */
                /* clang-format on */
                absDest->fragment = relSource->fragment;
            }
        }
    }
    return URI_SUCCESS;
}

int uriAddBaseUriA(UriUriA * absDest, const UriUriA * relSource,
                         const UriUriA * absBase) {
    const UriResolutionOptions options = URI_RESOLVE_STRICTLY;
    return uriAddBaseUriExA(absDest, relSource, absBase, options);
}

int uriAddBaseUriExA(UriUriA * absDest, const UriUriA * relSource,
                           const UriUriA * absBase, UriResolutionOptions options) {
    return uriAddBaseUriExMmA(absDest, relSource, absBase, options, NULL);
}

int uriAddBaseUriExMmA(UriUriA * absDest, const UriUriA * relSource,
                             const UriUriA * absBase, UriResolutionOptions options,
                             UriMemoryManager * memory) {
    int res;

    URI_CHECK_MEMORY_MANAGER(memory); /* may return */

    res = uriAddBaseUriImplA(absDest, relSource, absBase, options, memory);
    if ((res != URI_SUCCESS) && (absDest != NULL)) {
        uriFreeUriMembersMmA(absDest, memory);
    }
    return res;
}


/* ---- UriSetHostCommon.c ---- */
/**
 * @file UriSetHostCommon.c
 * Holds code used by multiple SetHost* functions.
 * NOTE: This source file includes itself twice.
 */

/* What encodings are enabled? */


#  include <assert.h>

int uriInternalSetHostMmA(UriUriA * uri, UriHostType hostType,
                                const char * first, const char * afterLast,
                                UriMemoryManager * memory) {
    /* Superficial input validation (before making any changes) */
    if ((uri == NULL) || ((first == NULL) != (afterLast == NULL))) {
        return URI_ERROR_NULL;
    }

    URI_CHECK_MEMORY_MANAGER(memory); /* may return */

    /* The RFC 3986 grammar reads:
     *   authority = [ userinfo "@" ] host [ ":" port ]
     * So no user info or port without a host. */
    if (first == NULL) {
        if (uri->userInfo.first != NULL) {
            return URI_ERROR_SETHOST_USERINFO_SET;
        } else if (uri->portText.first != NULL) {
            return URI_ERROR_SETHOST_PORT_SET;
        }
    }

    /* Syntax-check the new value */
    if (first != NULL) {
        switch (hostType) {
        case URI_HOST_TYPE_IP4:
            if (uriIsWellFormedHostIp4A(first, afterLast) == URI_FALSE) {
                return URI_ERROR_SYNTAX;
            }
            break;
        case URI_HOST_TYPE_IP6: {
            const int res = uriIsWellFormedHostIp6MmA(first, afterLast, memory);
            assert((res == URI_SUCCESS) || (res == URI_ERROR_SYNTAX)
                   || (res == URI_ERROR_MALLOC));
            if (res != URI_SUCCESS) {
                return res;
            }
        } break;
        case URI_HOST_TYPE_IPFUTURE: {
            const int res =
                uriIsWellFormedHostIpFutureMmA(first, afterLast, memory);
            assert((res == URI_SUCCESS) || (res == URI_ERROR_SYNTAX)
                   || (res == URI_ERROR_MALLOC));
            if (res != URI_SUCCESS) {
                return res;
            }
        } break;
        case URI_HOST_TYPE_REGNAME:
            if (uriIsWellFormedHostRegNameA(first, afterLast) == URI_FALSE) {
                return URI_ERROR_SYNTAX;
            }
            break;
        default:
            assert(0 && "Unsupported URI host type");
        }
    }

    /* Clear old value */
    const UriBool hadHostBefore = uriHasHostA(uri);
    if (uri->hostData.ipFuture.first != NULL) {
        /* NOTE: .hostData.ipFuture holds the very same range pointers
         *       as .hostText; we must not free memory twice. */
        uri->hostText.first = NULL;
        uri->hostText.afterLast = NULL;

        if ((uri->owner == URI_TRUE)
            && (uri->hostData.ipFuture.first != uri->hostData.ipFuture.afterLast)) {
            memory->free(memory, (char *)uri->hostData.ipFuture.first);
        }
        uri->hostData.ipFuture.first = NULL;
        uri->hostData.ipFuture.afterLast = NULL;
    } else if (uri->hostText.first != NULL) {
        if ((uri->owner == URI_TRUE)
            && (uri->hostText.first != uri->hostText.afterLast)) {
            memory->free(memory, (char *)uri->hostText.first);
        }
        uri->hostText.first = NULL;
        uri->hostText.afterLast = NULL;
    }

    if (uri->hostData.ip4 != NULL) {
        memory->free(memory, uri->hostData.ip4);
        uri->hostData.ip4 = NULL;
    } else if (uri->hostData.ip6 != NULL) {
        memory->free(memory, uri->hostData.ip6);
        uri->hostData.ip6 = NULL;
    }

    /* Already done setting? */
    if (first == NULL) {
        /* Yes, but disambiguate as needed */
        if (hadHostBefore == URI_TRUE) {
            if (uri->pathHead != NULL) {
                uri->absolutePath = URI_TRUE;
            }

            const UriBool success =
                uriEnsureThatPathIsNotMistakenForHostA(uri, memory);
            return (success == URI_TRUE) ? URI_SUCCESS : URI_ERROR_MALLOC;
        }

        return URI_SUCCESS;
    }

    assert(first != NULL);

    /* Ensure owned */
    if (uri->owner == URI_FALSE) {
        const int res = uriMakeOwnerMmA(uri, memory);
        if (res != URI_SUCCESS) {
            return res;
        }
    }

    assert(uri->owner == URI_TRUE);

    /* Apply new value; NOTE that .hostText is set for all four host types */
    UriTextRangeA sourceRange;
    sourceRange.first = first;
    sourceRange.afterLast = afterLast;

    if (uriCopyRangeAsNeededA(&uri->hostText, &sourceRange, memory) == URI_FALSE) {
        return URI_ERROR_MALLOC;
    }

    uri->absolutePath = URI_FALSE; /* always URI_FALSE for URIs with host  */

    /* Fill .hostData as needed */
    switch (hostType) {
    case URI_HOST_TYPE_IP4: {
        uri->hostData.ip4 = memory->malloc(memory, sizeof(UriIp4));
        if (uri->hostData.ip4 == NULL) {
            return URI_ERROR_MALLOC;
        }

        const int res =
            uriParseIpFourAddressA(uri->hostData.ip4->data, first, afterLast);
#  if defined(NDEBUG)
        (void)res; /* i.e. mark as unused */
#  else
        assert(res == URI_SUCCESS); /* because checked for well-formedness earlier */
#  endif
    } break;
    case URI_HOST_TYPE_IP6: {
        uri->hostData.ip6 = memory->malloc(memory, sizeof(UriIp6));
        if (uri->hostData.ip6 == NULL) {
            return URI_ERROR_MALLOC;
        }

        const int res =
            uriParseIpSixAddressMmA(uri->hostData.ip6, first, afterLast, memory);
        assert((res == URI_SUCCESS)
               || (res == URI_ERROR_MALLOC)); /* because checked for
                                                 well-formedness earlier */
        if (res != URI_SUCCESS) {
            return res;
        }
    } break;
    case URI_HOST_TYPE_IPFUTURE:
        uri->hostData.ipFuture.first = uri->hostText.first;
        uri->hostData.ipFuture.afterLast = uri->hostText.afterLast;
        break;
    case URI_HOST_TYPE_REGNAME:
        break;
    default:
        assert(0 && "Unsupported URI host type");
    }

    return URI_SUCCESS;
}


/* ---- UriSetHostIp4.c ---- */
/* What encodings are enabled? */


UriBool uriIsWellFormedHostIp4A(const char * first,
                                      const char * afterLast) {
    if ((first == NULL) || (afterLast == NULL)) {
        return URI_FALSE;
    }

    unsigned char octetOutput[4];
    return (uriParseIpFourAddressA(octetOutput, first, afterLast) == URI_SUCCESS)
               ? URI_TRUE
               : URI_FALSE;
}

int uriSetHostIp4MmA(UriUriA * uri, const char * first,
                           const char * afterLast, UriMemoryManager * memory) {
    return uriInternalSetHostMmA(uri, URI_HOST_TYPE_IP4, first, afterLast, memory);
}

int uriSetHostIp4A(UriUriA * uri, const char * first,
                         const char * afterLast) {
    return uriSetHostIp4MmA(uri, first, afterLast, NULL);
}


/* ---- UriSetHostIp6.c ---- */
/* What encodings are enabled? */


#  include <assert.h>
#  include <string.h> /* for memcpy */

#  define URI_MAX_IP6_LEN  (8 * 4 + 7 * 1) /* i.e. 8 full quads plus 7 colon separators  */

int uriParseIpSixAddressMmA(UriIp6 * output, const char * first,
                                  const char * afterLast, UriMemoryManager * memory) {
    /* NOTE: output is allowed to be NULL */
    if ((first == NULL) || (afterLast == NULL)) {
        return URI_ERROR_NULL;
    }

    URI_CHECK_MEMORY_MANAGER(memory); /* may return */

    /* Are we dealing with potential IPvFuture input? */
    if (first < afterLast) {
        switch (first[0]) {
        case 'v':
        case 'V':
            return URI_ERROR_SYNTAX;
        default:
            break;
        }
    }

    /* Are we dealing with IPv6 input? */
    /* Assemble "//[..]" input wrap for upcoming parse as a URI
     * NOTE: If the input contains closing "]" on its own, the resulting
     *       string will not be valid URI syntax, and hence there is
     *       no risk of false positives from "bracket injection". */
    char candidate[3 + URI_MAX_IP6_LEN + 1 + 1] = "//[";
    const size_t inputLenChars = (afterLast - first);

    /* Detect overflow */
    if (inputLenChars > URI_MAX_IP6_LEN) {
        return URI_ERROR_SYNTAX;
    }

    memcpy(candidate + 3, first, inputLenChars * sizeof(char));
    memcpy(candidate + 3 + inputLenChars, "]",
           2 * sizeof(char)); /* includes zero terminator */

    /* Parse as an RFC 3986 URI */
    const size_t candidateLenChars = 3 + inputLenChars + 1;
    UriUriA uri;
    const int res = uriParseSingleUriExMmA(
        &uri, candidate, candidate + candidateLenChars, NULL, memory);

    assert((res == URI_SUCCESS) || (res == URI_ERROR_SYNTAX)
           || (res == URI_ERROR_MALLOC));

    if (res == URI_SUCCESS) {
        assert(uri.hostData.ip6 != NULL);

        if (output != NULL) {
            memcpy(output->data, uri.hostData.ip6->data, sizeof(output->data));
        }

        uriFreeUriMembersMmA(&uri, memory);
    }

    return res;
}

int uriParseIpSixAddressA(UriIp6 * output, const char * first,
                                const char * afterLast) {
    return uriParseIpSixAddressMmA(output, first, afterLast, NULL);
}

int uriIsWellFormedHostIp6MmA(const char * first, const char * afterLast,
                                    UriMemoryManager * memory) {
    return uriParseIpSixAddressMmA(NULL, first, afterLast, memory);
}

int uriIsWellFormedHostIp6A(const char * first, const char * afterLast) {
    return uriIsWellFormedHostIp6MmA(first, afterLast, NULL);
}

int uriSetHostIp6MmA(UriUriA * uri, const char * first,
                           const char * afterLast, UriMemoryManager * memory) {
    return uriInternalSetHostMmA(uri, URI_HOST_TYPE_IP6, first, afterLast, memory);
}

int uriSetHostIp6A(UriUriA * uri, const char * first,
                         const char * afterLast) {
    return uriSetHostIp6MmA(uri, first, afterLast, NULL);
}


/* ---- UriSetHostIpFuture.c ---- */
/* What encodings are enabled? */


#  include <assert.h>
#  include <string.h> /* for memcpy */

int uriIsWellFormedHostIpFutureMmA(const char * first,
                                         const char * afterLast,
                                         UriMemoryManager * memory) {
    if ((first == NULL) || (afterLast == NULL)) {
        return URI_ERROR_NULL;
    }

    URI_CHECK_MEMORY_MANAGER(memory); /* may return */

    /* Are we dealing with potential IPv6 input? */
    if (first < afterLast) {
        switch (first[0]) {
        case 'v':
        case 'V':
            break;
        default:
            return URI_ERROR_SYNTAX;
        }
    }

    /* Are we dealing with IPvFuture input? */
    /* Assemble "//[..]" input wrap for upcoming parse as a URI
     * NOTE: If the input contains closing "]" on its own, the resulting
     *       string will not be valid URI syntax, and hence there is
     *       no risk of false positives from "bracket injection". */
    const size_t inputLenChars = (afterLast - first);
    const size_t MAX_SIZE_T = (size_t)-1;

    /* Detect overflow */
    if (MAX_SIZE_T - inputLenChars < 3 + 1 + 1) {
        return URI_ERROR_MALLOC;
    }

    const size_t candidateLenChars = 3 + inputLenChars + 1;

    /* Detect overflow */
    if (MAX_SIZE_T / sizeof(char) < candidateLenChars + 1) {
        return URI_ERROR_MALLOC;
    }

    char * const candidate =
        memory->malloc(memory, (candidateLenChars + 1) * sizeof(char));

    if (candidate == NULL) {
        return URI_ERROR_MALLOC;
    }

    memcpy(candidate, "//[", 3 * sizeof(char));
    memcpy(candidate + 3, first, inputLenChars * sizeof(char));
    memcpy(candidate + 3 + inputLenChars, "]",
           2 * sizeof(char)); /* includes zero terminator */

    /* Parse as an RFC 3986 URI */
    UriUriA uri;
    const int res = uriParseSingleUriExMmA(
        &uri, candidate, candidate + candidateLenChars, NULL, memory);

    assert((res == URI_SUCCESS) || (res == URI_ERROR_SYNTAX)
           || (res == URI_ERROR_MALLOC));

    if (res == URI_SUCCESS) {
        assert(uri.hostData.ipFuture.first != NULL);
        uriFreeUriMembersMmA(&uri, memory);
    }

    memory->free(memory, candidate);

    return res;
}

int uriIsWellFormedHostIpFutureA(const char * first,
                                       const char * afterLast) {
    return uriIsWellFormedHostIpFutureMmA(first, afterLast, NULL);
}

int uriSetHostIpFutureMmA(UriUriA * uri, const char * first,
                                const char * afterLast, UriMemoryManager * memory) {
    return uriInternalSetHostMmA(uri, URI_HOST_TYPE_IPFUTURE, first, afterLast,
                                       memory);
}

int uriSetHostIpFutureA(UriUriA * uri, const char * first,
                              const char * afterLast) {
    return uriSetHostIpFutureMmA(uri, first, afterLast, NULL);
}


/* ---- UriSetHostRegName.c ---- */
/* What encodings are enabled? */


UriBool uriIsWellFormedHostRegNameA(const char * first,
                                          const char * afterLast) {
    if ((first == NULL) || (afterLast == NULL)) {
        return URI_FALSE;
    }

    /* reg-name = *( unreserved / pct-encoded / sub-delims ) */
    while (first < afterLast) {
        switch (first[0]) {
        case URI_SET_UNRESERVED(URI_UT):
            break;

        /* pct-encoded */
        case '%':
            if (afterLast - first < 3) {
                return URI_FALSE;
            }
            switch (first[1]) {
            case URI_SET_HEXDIG(URI_UT):
                break;
            default:
                return URI_FALSE;
            }
            switch (first[2]) {
            case URI_SET_HEXDIG(URI_UT):
                break;
            default:
                return URI_FALSE;
            }
            first += 2;
            break;

        case URI_SET_SUB_DELIMS(URI_UT):
            break;

        default:
            return URI_FALSE;
        }

        first++;
    }
    return URI_TRUE;
}

int uriSetHostRegNameMmA(UriUriA * uri, const char * first,
                               const char * afterLast, UriMemoryManager * memory) {
    return uriInternalSetHostMmA(uri, URI_HOST_TYPE_REGNAME, first, afterLast,
                                       memory);
}

int uriSetHostRegNameA(UriUriA * uri, const char * first,
                             const char * afterLast) {
    return uriSetHostRegNameMmA(uri, first, afterLast, NULL);
}


/* ---- UriSetHostAuto.c ---- */
/* What encodings are enabled? */


#  include <assert.h>

int uriSetHostAutoMmA(UriUriA * uri, const char * first,
                            const char * afterLast, UriMemoryManager * memory) {
    if ((uri == NULL) || ((first == NULL) != (afterLast == NULL))) {
        return URI_ERROR_NULL;
    }

    URI_CHECK_MEMORY_MANAGER(memory); /* may return */

    if ((first == NULL) || (first >= afterLast)) {
        return uriSetHostRegNameMmA(uri, first, afterLast, memory);
    }

    /* Auto-detect type and then apply */
    UriHostType hostType;

    /* IPv6 or IPvFuture? */
    if (first[0] == '[') {
        if ((afterLast - first < 2) || (afterLast[-1] != ']')) {
            return URI_ERROR_SYNTAX;
        }

        /* Drop the bracket wrap (for InternalSetHostMm call below) */
        first++;
        afterLast--;

        if (first >= afterLast) {
            return URI_ERROR_SYNTAX;
        }

        switch (first[0]) {
        case 'v':
        case 'V':
            hostType = URI_HOST_TYPE_IPFUTURE;
            break;
        default:
            hostType = URI_HOST_TYPE_IP6;
            break;
        }
        /* IPv4? */
    } else if (uriIsWellFormedHostIp4A(first, afterLast)) {
        hostType = URI_HOST_TYPE_IP4;
    } else {
        /* RegName! */
        hostType = URI_HOST_TYPE_REGNAME;
    }

    return uriInternalSetHostMmA(uri, hostType, first, afterLast, memory);
}

int uriSetHostAutoA(UriUriA * uri, const char * first,
                          const char * afterLast) {
    return uriSetHostAutoMmA(uri, first, afterLast, NULL);
}


/* ---- UriSetFragment.c ---- */
/* What encodings are enabled? */


#  include <assert.h>

UriBool uriIsWellFormedFragmentA(const char * first,
                                       const char * afterLast) {
    if ((first == NULL) || (afterLast == NULL)) {
        return URI_FALSE;
    }

    /* The related part of the grammar in RFC 3986 reads:
     *
     *   fragment      = *( pchar / "/" / "?" )
     *   pchar         = unreserved / pct-encoded / sub-delims / ":" / "@"
     */
    while (first < afterLast) {
        switch (first[0]) {
        case URI_SET_PCHAR_WITHOUT_PERCENT(URI_UT):
            break;

        /* pct-encoded */
        case '%':
            if (afterLast - first < 3) {
                return URI_FALSE;
            }
            switch (first[1]) {
            case URI_SET_HEXDIG(URI_UT):
                break;
            default:
                return URI_FALSE;
            }
            switch (first[2]) {
            case URI_SET_HEXDIG(URI_UT):
                break;
            default:
                return URI_FALSE;
            }
            first += 2;
            break;

        case '/':
        case '?':
            break;

        default:
            return URI_FALSE;
        }

        first++;
    }
    return URI_TRUE;
}

int uriSetFragmentMmA(UriUriA * uri, const char * first,
                            const char * afterLast, UriMemoryManager * memory) {
    /* Input validation (before making any changes) */
    if ((uri == NULL) || ((first == NULL) != (afterLast == NULL))) {
        return URI_ERROR_NULL;
    }

    URI_CHECK_MEMORY_MANAGER(memory); /* may return */

    if ((first != NULL)
        && (uriIsWellFormedFragmentA(first, afterLast) == URI_FALSE)) {
        return URI_ERROR_SYNTAX;
    }

    /* Clear old value */
    if ((uri->owner == URI_TRUE) && (uri->fragment.first != uri->fragment.afterLast)) {
        memory->free(memory, (char *)uri->fragment.first);
    }
    uri->fragment.first = NULL;
    uri->fragment.afterLast = NULL;

    /* Already done? */
    if (first == NULL) {
        return URI_SUCCESS;
    }

    assert(first != NULL);

    /* Ensure owned */
    if (uri->owner == URI_FALSE) {
        const int res = uriMakeOwnerMmA(uri, memory);
        if (res != URI_SUCCESS) {
            return res;
        }
    }

    assert(uri->owner == URI_TRUE);

    /* Apply new value */
    UriTextRangeA sourceRange;
    sourceRange.first = first;
    sourceRange.afterLast = afterLast;

    if (uriCopyRangeAsNeededA(&uri->fragment, &sourceRange, memory) == URI_FALSE) {
        return URI_ERROR_MALLOC;
    }

    return URI_SUCCESS;
}

int uriSetFragmentA(UriUriA * uri, const char * first,
                          const char * afterLast) {
    return uriSetFragmentMmA(uri, first, afterLast, NULL);
}


/* ---- UriSetPath.c ---- */
/* What encodings are enabled? */


#  include <assert.h>

UriBool uriIsWellFormedPathA(const char * first, const char * afterLast,
                                   UriBool hasHost) {
    if ((first == NULL) || (afterLast == NULL)) {
        return URI_FALSE;
    }

    if ((hasHost == URI_TRUE) && ((first >= afterLast) || (first[0] != '/'))) {
        return URI_FALSE;
    }

    /* The related part of the grammar in RFC 3986 (section 3.3) reads:
     *
     *   path          = path-abempty    ; begins with "/" or is empty
     *                 / path-absolute   ; begins with "/" but not "//"
     *                 / path-noscheme   ; begins with a non-colon segment
     *                 / path-rootless   ; begins with a segment
     *                 / path-empty      ; zero characters
     *
     *   path-abempty  = *( "/" segment )
     *   path-absolute = "/" [ segment-nz *( "/" segment ) ]
     *   path-noscheme = segment-nz-nc *( "/" segment )
     *   path-rootless = segment-nz *( "/" segment )
     *   path-empty    = 0<pchar>
     *
     *   segment       = *pchar
     *   segment-nz    = 1*pchar
     *   segment-nz-nc = 1*( unreserved / pct-encoded / sub-delims / "@" )
     *                 ; non-zero-length segment without any colon ":"
     *
     *   pchar         = unreserved / pct-encoded / sub-delims / ":" / "@"
     *
     * The check below simplifies this to ..
     *
     *   path          = *( unreserved / pct-encoded / sub-delims / ":" / "@" / "/" )
     *
     * .. and leaves the rest to pre-return removal of ambiguity
     * from cases like "path1:/path2" and "//path1/path2" inside SetPath.
     */
    while (first < afterLast) {
        switch (first[0]) {
        case URI_SET_PCHAR_WITHOUT_PERCENT(URI_UT):
            break;

        /* pct-encoded */
        case '%':
            if (afterLast - first < 3) {
                return URI_FALSE;
            }
            switch (first[1]) {
            case URI_SET_HEXDIG(URI_UT):
                break;
            default:
                return URI_FALSE;
            }
            switch (first[2]) {
            case URI_SET_HEXDIG(URI_UT):
                break;
            default:
                return URI_FALSE;
            }
            first += 2;
            break;

        case '/':
            break;

        default:
            return URI_FALSE;
        }

        first++;
    }
    return URI_TRUE;
}

static void uriDropEmptyFirstPathSegmentA(UriUriA * uri,
                                                UriMemoryManager * memory) {
    assert(uri != NULL);
    assert(memory != NULL);
    assert(uri->pathHead != NULL);
    assert(uri->pathHead->text.first == uri->pathHead->text.afterLast);

    UriPathSegmentA * const originalHead = uri->pathHead;

    uri->pathHead = uri->pathHead->next;

    originalHead->text.first = NULL;
    originalHead->text.afterLast = NULL;
    memory->free(memory, originalHead);
}

/* URIs without a host encode a leading slash in the path as .absolutePath == URI_TRUE.
 * This function checks for a leading empty path segment (that would have the "visual
 * effect" of a leading slash during stringification) and transforms it into .absolutePath
 * == URI_TRUE instead, if present. */
static void uriTransformEmptyLeadPathSegmentsA(UriUriA * uri,
                                                     UriMemoryManager * memory) {
    assert(uri != NULL);
    assert(memory != NULL);

    if ((uriHasHostA(uri) == URI_TRUE) || (uri->pathHead == NULL)
        || (uri->pathHead->text.first != uri->pathHead->text.afterLast)) {
        return; /* i.e. nothing to do */
    }

    assert(uri->absolutePath == URI_FALSE);

    uriDropEmptyFirstPathSegmentA(uri, memory);

    uri->absolutePath = URI_TRUE;
}

static int uriInternalSetPathA(UriUriA * destUri, const char * first,
                                     const char * afterLast,
                                     UriMemoryManager * memory) {
    assert(destUri != NULL);
    assert(first != NULL);
    assert(afterLast != NULL);
    assert(memory != NULL);
    assert(destUri->pathHead == NULL); /* set by SetPathMm right before */
    assert(destUri->pathTail == NULL); /* set by SetPathMm right before */
    assert(destUri->absolutePath == URI_FALSE); /* set by SetPathMm right before */

    /* Skip the leading slash from target URIs with a host (so that we can
     * transfer the path 1:1 further down) */
    if (uriHasHostA(destUri) == URI_TRUE) {
        /* NOTE: This is because SetPathMm called IsWellFormedPath earlier: */
        assert((afterLast - first >= 1) && (first[0] == '/'));
        first++;
    } else if (first == afterLast) {
        /* This avoids (1) all the expensive but unnecessary work below
         * and also (2) mis-encoding as single empty path segment
         * that would need (detection and) repair further down otherwise */
        return URI_SUCCESS;
    }

    /* Assemble "///.." input wrap for upcoming parse as a URI */
    const size_t inputLenChars = (afterLast - first);
    const size_t MAX_SIZE_T = (size_t)-1;

    /* Detect overflow */
    if (MAX_SIZE_T - inputLenChars < 3 + 1) {
        return URI_ERROR_MALLOC;
    }

    const size_t candidateLenChars = 3 + inputLenChars;

    /* Detect overflow */
    if (MAX_SIZE_T / sizeof(char) < candidateLenChars + 1) {
        return URI_ERROR_MALLOC;
    }

    char * const candidate =
        memory->malloc(memory, (candidateLenChars + 1) * sizeof(char));

    if (candidate == NULL) {
        return URI_ERROR_MALLOC;
    }

    memcpy(candidate, "///", 3 * sizeof(char));
    memcpy(candidate + 3, first, inputLenChars * sizeof(char));
    candidate[3 + inputLenChars] = '\0';

    /* Parse as an RFC 3986 URI */
    UriUriA tempUri;
    int res = uriParseSingleUriExMmA(&tempUri, candidate,
                                           candidate + candidateLenChars, NULL, memory);
    assert((res == URI_SUCCESS) || (res == URI_ERROR_SYNTAX)
           || (res == URI_ERROR_MALLOC));
    if (res != URI_SUCCESS) {
        memory->free(memory, candidate);
        return res;
    }

    /* Nothing but path and host is supposed to be set by the parse, in
     * particular not: */
    assert(tempUri.query.first == NULL);
    assert(tempUri.fragment.first == NULL);

    /* Ensure that the strings in the path segments are all owned by
     * `tempUri` because we want to (1) rip out and keep the full path
     * list further down and (2) be able to free the parsed string
     * (`candidate`) also. */
    res = uriMakeOwnerMmA(&tempUri, memory);
    assert((res == URI_SUCCESS) || (res == URI_ERROR_MALLOC));
    if (res != URI_SUCCESS) {
        uriFreeUriMembersMmA(&tempUri, memory);
        memory->free(memory, candidate);
        return res;
    }
    assert(tempUri.owner == URI_TRUE);

    /* Move path to destination URI */
    assert(tempUri.absolutePath == URI_FALSE); /* always URI_FALSE for URIs with host */
    destUri->pathHead = tempUri.pathHead;
    destUri->pathTail = tempUri.pathTail;
    destUri->absolutePath = URI_FALSE;

    tempUri.pathHead = NULL;
    tempUri.pathTail = NULL;

    /* Free the rest of the temp URI */
    uriFreeUriMembersMmA(&tempUri, memory);
    memory->free(memory, candidate);

    /* Restore use of .absolutePath as needed */
    uriTransformEmptyLeadPathSegmentsA(destUri, memory);

    /* Disambiguate as needed */
    UriBool success = uriFixPathNoSchemeA(destUri, memory);
    if (success == URI_FALSE) {
        return URI_ERROR_MALLOC;
    }

    success = uriEnsureThatPathIsNotMistakenForHostA(destUri, memory);
    if (success == URI_FALSE) {
        return URI_ERROR_MALLOC;
    }

    return URI_SUCCESS;
}

int uriSetPathMmA(UriUriA * uri, const char * first,
                        const char * afterLast, UriMemoryManager * memory) {
    /* Input validation (before making any changes) */
    if ((uri == NULL) || ((first == NULL) != (afterLast == NULL))) {
        return URI_ERROR_NULL;
    }

    URI_CHECK_MEMORY_MANAGER(memory); /* may return */

    if ((first != NULL)
        && (uriIsWellFormedPathA(first, afterLast, uriHasHostA(uri))
            == URI_FALSE)) {
        return URI_ERROR_SYNTAX;
    }

    /* Clear old value */
    int res = uriFreeUriPathA(uri, memory);
    if (res != URI_SUCCESS) {
        return res;
    }
    uri->absolutePath = URI_FALSE;

    /* Already done? */
    if (first == NULL) {
        return URI_SUCCESS;
    }

    assert(first != NULL);

    /* Ensure owned */
    if (uri->owner == URI_FALSE) {
        res = uriMakeOwnerMmA(uri, memory);
        if (res != URI_SUCCESS) {
            return res;
        }
    }

    assert(uri->owner == URI_TRUE);

    /* Apply new value */
    res = uriInternalSetPathA(uri, first, afterLast, memory);
    assert((res == URI_SUCCESS) || (res == URI_ERROR_SYNTAX)
           || (res == URI_ERROR_MALLOC));
    return res;
}

int uriSetPathA(UriUriA * uri, const char * first,
                      const char * afterLast) {
    return uriSetPathMmA(uri, first, afterLast, NULL);
}


/* ---- UriSetPort.c ---- */
/* What encodings are enabled? */


#  include <assert.h>

UriBool uriIsWellFormedPortA(const char * first, const char * afterLast) {
    if ((first == NULL) || (afterLast == NULL)) {
        return URI_FALSE;
    }

    /* NOTE: Grammar reads "port = *DIGIT" which includes the empty string. */
    while (first < afterLast) {
        switch (first[0]) {
        case URI_SET_DIGIT(URI_UT):
            break;
        default:
            return URI_FALSE;
        }
        first++;
    }
    return URI_TRUE;
}

int uriSetPortTextMmA(UriUriA * uri, const char * first,
                            const char * afterLast, UriMemoryManager * memory) {
    /* Input validation (before making any changes) */
    if ((uri == NULL) || ((first == NULL) != (afterLast == NULL))) {
        return URI_ERROR_NULL;
    }

    URI_CHECK_MEMORY_MANAGER(memory); /* may return */

    /* The RFC 3986 grammar reads:
     *   authority = [ userinfo "@" ] host [ ":" port ]
     * So no port without a host. */
    if ((first != NULL) && (uriHasHostA(uri) == URI_FALSE)) {
        return URI_ERROR_SETPORT_HOST_NOT_SET;
    }

    if ((first != NULL) && (uriIsWellFormedPortA(first, afterLast) == URI_FALSE)) {
        return URI_ERROR_SYNTAX;
    }

    /* Clear old value */
    if ((uri->owner == URI_TRUE) && (uri->portText.first != uri->portText.afterLast)) {
        memory->free(memory, (char *)uri->portText.first);
    }
    uri->portText.first = NULL;
    uri->portText.afterLast = NULL;

    /* Already done? */
    if (first == NULL) {
        return URI_SUCCESS;
    }

    assert(first != NULL);

    /* Ensure owned */
    if (uri->owner == URI_FALSE) {
        const int res = uriMakeOwnerMmA(uri, memory);
        if (res != URI_SUCCESS) {
            return res;
        }
    }

    assert(uri->owner == URI_TRUE);

    /* Apply new value */
    UriTextRangeA sourceRange;
    sourceRange.first = first;
    sourceRange.afterLast = afterLast;

    if (uriCopyRangeAsNeededA(&uri->portText, &sourceRange, memory) == URI_FALSE) {
        return URI_ERROR_MALLOC;
    }

    return URI_SUCCESS;
}

int uriSetPortTextA(UriUriA * uri, const char * first,
                          const char * afterLast) {
    return uriSetPortTextMmA(uri, first, afterLast, NULL);
}


/* ---- UriSetQuery.c ---- */
/* What encodings are enabled? */


#  include <assert.h>

UriBool uriIsWellFormedQueryA(const char * first, const char * afterLast) {
    if ((first == NULL) || (afterLast == NULL)) {
        return URI_FALSE;
    }

    /* The related part of the grammar in RFC 3986 reads:
     *
     *   query         = *( pchar / "/" / "?" )
     *   pchar         = unreserved / pct-encoded / sub-delims / ":" / "@"
     */
    while (first < afterLast) {
        switch (first[0]) {
        case URI_SET_PCHAR_WITHOUT_PERCENT(URI_UT):
            break;

        /* pct-encoded */
        case '%':
            if (afterLast - first < 3) {
                return URI_FALSE;
            }
            switch (first[1]) {
            case URI_SET_HEXDIG(URI_UT):
                break;
            default:
                return URI_FALSE;
            }
            switch (first[2]) {
            case URI_SET_HEXDIG(URI_UT):
                break;
            default:
                return URI_FALSE;
            }
            first += 2;
            break;

        case '/':
        case '?':
            break;

        default:
            return URI_FALSE;
        }

        first++;
    }
    return URI_TRUE;
}

int uriSetQueryMmA(UriUriA * uri, const char * first,
                         const char * afterLast, UriMemoryManager * memory) {
    /* Input validation (before making any changes) */
    if ((uri == NULL) || ((first == NULL) != (afterLast == NULL))) {
        return URI_ERROR_NULL;
    }

    URI_CHECK_MEMORY_MANAGER(memory); /* may return */

    if ((first != NULL) && (uriIsWellFormedQueryA(first, afterLast) == URI_FALSE)) {
        return URI_ERROR_SYNTAX;
    }

    /* Clear old value */
    if ((uri->owner == URI_TRUE) && (uri->query.first != uri->query.afterLast)) {
        memory->free(memory, (char *)uri->query.first);
    }
    uri->query.first = NULL;
    uri->query.afterLast = NULL;

    /* Already done? */
    if (first == NULL) {
        return URI_SUCCESS;
    }

    assert(first != NULL);

    /* Ensure owned */
    if (uri->owner == URI_FALSE) {
        const int res = uriMakeOwnerMmA(uri, memory);
        if (res != URI_SUCCESS) {
            return res;
        }
    }

    assert(uri->owner == URI_TRUE);

    /* Apply new value */
    UriTextRangeA sourceRange;
    sourceRange.first = first;
    sourceRange.afterLast = afterLast;

    if (uriCopyRangeAsNeededA(&uri->query, &sourceRange, memory) == URI_FALSE) {
        return URI_ERROR_MALLOC;
    }

    return URI_SUCCESS;
}

int uriSetQueryA(UriUriA * uri, const char * first,
                       const char * afterLast) {
    return uriSetQueryMmA(uri, first, afterLast, NULL);
}


/* ---- UriSetScheme.c ---- */
/* What encodings are enabled? */


#  include <assert.h>

UriBool uriIsWellFormedSchemeA(const char * first, const char * afterLast) {
    if ((first == NULL) || (afterLast == NULL)) {
        return URI_FALSE;
    }

    /* The related part of the grammar in RFC 3986 reads:
     *
     *   scheme      = ALPHA *( ALPHA / DIGIT / "+" / "-" / "." )
     */
    if (first >= afterLast) {
        return URI_FALSE;
    }

    switch (first[0]) {
    case URI_SET_ALPHA(URI_UT):
        break;

    default:
        return URI_FALSE;
    }

    first++;

    while (first < afterLast) {
        switch (first[0]) {
        case URI_SET_ALPHA(URI_UT):
        case URI_SET_DIGIT(URI_UT):
        case '+':
        case '-':
        case '.':
            break;

        default:
            return URI_FALSE;
        }

        first++;
    }
    return URI_TRUE;
}

int uriSetSchemeMmA(UriUriA * uri, const char * first,
                          const char * afterLast, UriMemoryManager * memory) {
    /* Input validation (before making any changes) */
    if ((uri == NULL) || ((first == NULL) != (afterLast == NULL))) {
        return URI_ERROR_NULL;
    }

    URI_CHECK_MEMORY_MANAGER(memory); /* may return */

    if ((first != NULL)
        && (uriIsWellFormedSchemeA(first, afterLast) == URI_FALSE)) {
        return URI_ERROR_SYNTAX;
    }

    /* Clear old value */
    if ((uri->owner == URI_TRUE) && (uri->scheme.first != uri->scheme.afterLast)) {
        memory->free(memory, (char *)uri->scheme.first);
    }
    uri->scheme.first = NULL;
    uri->scheme.afterLast = NULL;

    /* Already done setting? */
    if (first == NULL) {
        /* Yes, but disambiguate as needed */
        const UriBool success = uriFixPathNoSchemeA(uri, memory);
        return (success == URI_TRUE) ? URI_SUCCESS : URI_ERROR_MALLOC;
    }

    assert(first != NULL);

    /* Ensure owned */
    if (uri->owner == URI_FALSE) {
        const int res = uriMakeOwnerMmA(uri, memory);
        if (res != URI_SUCCESS) {
            return res;
        }
    }

    assert(uri->owner == URI_TRUE);

    /* Apply new value */
    UriTextRangeA sourceRange;
    sourceRange.first = first;
    sourceRange.afterLast = afterLast;

    if (uriCopyRangeAsNeededA(&uri->scheme, &sourceRange, memory) == URI_FALSE) {
        return URI_ERROR_MALLOC;
    }

    return URI_SUCCESS;
}

int uriSetSchemeA(UriUriA * uri, const char * first,
                        const char * afterLast) {
    return uriSetSchemeMmA(uri, first, afterLast, NULL);
}


/* ---- UriSetUserInfo.c ---- */
/* What encodings are enabled? */


#  include <assert.h>

UriBool uriIsWellFormedUserInfoA(const char * first,
                                       const char * afterLast) {
    if ((first == NULL) || (afterLast == NULL)) {
        return URI_FALSE;
    }

    /* userinfo = *( unreserved / pct-encoded / sub-delims / ":" ) */
    while (first < afterLast) {
        switch (first[0]) {
        case URI_SET_UNRESERVED(URI_UT):
            break;

        /* pct-encoded */
        case '%':
            if (afterLast - first < 3) {
                return URI_FALSE;
            }
            switch (first[1]) {
            case URI_SET_HEXDIG(URI_UT):
                break;
            default:
                return URI_FALSE;
            }
            switch (first[2]) {
            case URI_SET_HEXDIG(URI_UT):
                break;
            default:
                return URI_FALSE;
            }
            first += 2;
            break;

        case URI_SET_SUB_DELIMS(URI_UT):
            break;

        /* ":" */
        case ':':
            break;

        default:
            return URI_FALSE;
        }

        first++;
    }
    return URI_TRUE;
}

int uriSetUserInfoMmA(UriUriA * uri, const char * first,
                            const char * afterLast, UriMemoryManager * memory) {
    /* Input validation (before making any changes) */
    if ((uri == NULL) || ((first == NULL) != (afterLast == NULL))) {
        return URI_ERROR_NULL;
    }

    URI_CHECK_MEMORY_MANAGER(memory); /* may return */

    /* The RFC 3986 grammar reads:
     *   authority = [ userinfo "@" ] host [ ":" port ]
     * So no user info without a host. */
    if ((first != NULL) && (uriHasHostA(uri) == URI_FALSE)) {
        return URI_ERROR_SETUSERINFO_HOST_NOT_SET;
    }

    if ((first != NULL)
        && (uriIsWellFormedUserInfoA(first, afterLast) == URI_FALSE)) {
        return URI_ERROR_SYNTAX;
    }

    /* Clear old value */
    if ((uri->owner == URI_TRUE) && (uri->userInfo.first != uri->userInfo.afterLast)) {
        memory->free(memory, (char *)uri->userInfo.first);
    }
    uri->userInfo.first = NULL;
    uri->userInfo.afterLast = NULL;

    /* Already done? */
    if (first == NULL) {
        return URI_SUCCESS;
    }

    assert(first != NULL);

    /* Ensure owned */
    if (uri->owner == URI_FALSE) {
        const int res = uriMakeOwnerMmA(uri, memory);
        if (res != URI_SUCCESS) {
            return res;
        }
    }

    assert(uri->owner == URI_TRUE);

    /* Apply new value */
    UriTextRangeA sourceRange;
    sourceRange.first = first;
    sourceRange.afterLast = afterLast;

    if (uriCopyRangeAsNeededA(&uri->userInfo, &sourceRange, memory) == URI_FALSE) {
        return URI_ERROR_MALLOC;
    }

    return URI_SUCCESS;
}

int uriSetUserInfoA(UriUriA * uri, const char * first,
                          const char * afterLast) {
    return uriSetUserInfoMmA(uri, first, afterLast, NULL);
}


#else
extern int phl_uri_rfc3986_omitted; /* (an empty unit is a warning to MSVC) */
#endif /* PH7_DISABLE_BUILTIN_FUNC */
