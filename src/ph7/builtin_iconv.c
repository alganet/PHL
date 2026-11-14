/**
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
/*
 * Section:
 *    php's iconv extension: the character-set converter and the string,
 *    encoding-setting and MIME halves built on it.
 * Status:
 *    Stable.
 *
 * php's iconv is a thin shell over the C library's iconv(3), so its contract is
 * really glibc's -- and that is what is reproduced here, over PHL's own
 * converter rather than the platform's, so a Windows build answers what a Linux
 * one does. Three things had to be measured rather than read, because each is
 * the library's behaviour and not php's:
 *
 *   The NAME grammar. Everything before the first '/' is the code-set name,
 *   compared case-insensitively after every character outside
 *   [alnum] `_ - . , :` is DROPPED -- so `" ASCII "`, `"A SCII"` and `"ASCII\t"`
 *   all name ASCII. The segment between the first and second '/' must be empty;
 *   what follows is a list of error-handler tokens split on '/' and ',', and
 *   `TRANSLIT` anywhere in that list turns transliteration on. That is why
 *   `ASCII//TRANSLITX` is not transliteration and `ASCII//A/B/TRANSLIT` is.
 *
 *   //IGNORE is mostly NOT the library's. The library has one -- it drops a
 *   character the target cannot hold and carries on -- but it then reports the
 *   whole call as an illegal sequence anyway, so on its own it only turns one
 *   failure into another: `iconv("UTF-8","ASCII//IGNORE,X","a\u{4e2d}b")` is
 *   FALSE. What makes //IGNORE useful is php's own, in `_php_check_ignore()`,
 *   and that check is a case-SENSITIVE SUFFIX test on the TO charset only, for
 *   `//IGNORE` or `//IGNORE//TRANSLIT`, with a length guard that makes the bare
 *   string `"//IGNORE"` fail it. So `ASCII//ignore` ignores nothing,
 *   `UTF-8//IGNORE` as the FROM charset ignores nothing, and what php's does is
 *   byte-granular: on an illegal sequence it advances the input by ONE BYTE and
 *   converts again, and a failure with a single byte left is taken for success.
 *
 *   The UTF-8 accepted here is the ORIGINAL six-byte one, not Unicode's
 *   four-byte cut: `\xFC\x84\x80\x80\x80\x80` (U+4000000) converts, while
 *   overlong forms, the surrogate range and the lead bytes C0/C1/FE/FF do not.
 *   The difference between the two diagnostics is only WHERE the input ran out:
 *   a truncated but so-far-valid sequence at the END of the string is
 *   `Detected an incomplete multibyte character`, and everything else is
 *   `Detected an illegal character`.
 *
 * The transliteration table is glibc's own, swept out of it code point by code
 * point (3425 rows, 967 of them the EMPTY replacement that makes a combining
 * mark disappear), and so are the candidates glibc tries in front of each row
 * (builtin_iconv_cand.h: `Æ` before `AE`, a Greek letter before its Latin
 * spelling). A code point with no row is `?`. The code sets are UTF-8,
 * ISO-8859-1, US-ASCII, ISO-2022-JP and mbstring's single-byte code pages read
 * glibc's way (PH7_MbPageDecode()); a php-valid name outside them gets php's
 * own "Wrong encoding" warning, which is what php answers for a name the
 * platform's iconv does not have either.
 *
 * Verified differentially against php 8.5 over 16000 randomized conversions
 * (every encoding pair, every suffix spelling, well-formed and malformed
 * input). The one recorded divergence: an IGNORE token that is NOT
 * php's suffix (`ASCII//TRANSLIT,IGNORE`, `ASCII//ignore`) reaches the
 * library's error handler, whose skip-and-continue behaviour on MALFORMED input
 * is neither documented nor stable across iconv implementations; PHL answers
 * php's own suffix rule there, so those spellings fail where php sometimes
 * recovers. Well-formed input agrees for every spelling.
 */
#ifndef PH7_DISABLE_BUILTIN_FUNC

/* --- Encodings --------------------------------------------------------- */

#define ICV_UTF8       0
#define ICV_LATIN1     1
#define ICV_ASCII      2
#define ICV_ISO2022JP  3
/* ICV_PAGE0 + n is mbstring's code page n (PH7_MbPageDecode()), up to and
 * including Windows-1252 at PH7_MB_PAGE_CP1252. */
#define ICV_PAGE0      4
#define IcvIsPage(e)   ((e) >= ICV_PAGE0 && (e) <= ICV_PAGE0 + PH7_MB_PAGE_CP1252)
/*
 * The wide encodings, one row of aIcvWide each and in its order. glibc's
 * answers, measured on the x86 the oracle runs on: UTF-16, UTF-32 and UNICODE
 * read a byte-order mark at the START of the input (and only there; later it
 * is U+FEFF) and assume little-endian without one, and write the
 * little-endian mark before their first character; UCS-2 is little-endian
 * and UCS-4 big-endian, both without a mark.
 */
#define ICV_WIDE0      (ICV_PAGE0 + PH7_MB_PAGE_CP1252 + 1)
#define ICV_UTF16      (ICV_WIDE0 + 0)
#define ICV_UTF16LE    (ICV_WIDE0 + 1)
#define ICV_UTF16BE    (ICV_WIDE0 + 2)
#define ICV_UTF32      (ICV_WIDE0 + 3)
#define ICV_UTF32LE    (ICV_WIDE0 + 4)
#define ICV_UTF32BE    (ICV_WIDE0 + 5)
#define ICV_UNICODE    (ICV_WIDE0 + 6)
#define ICV_UCS2       (ICV_WIDE0 + 7)
#define ICV_UCS2BE     (ICV_WIDE0 + 8)
#define ICV_UCS4       (ICV_WIDE0 + 9)
#define ICV_UCS4LE     (ICV_WIDE0 + 10)
#define ICV_WCHAR_T    (ICV_WIDE0 + 11)
#define IcvIsWide(e)   ((e) >= ICV_WIDE0 && (e) <= ICV_WCHAR_T)
/*
 * UTF-7 (RFC 2152) as glibc's converter answers it. Both directions carry a
 * state in the shift-state int: whether a base64 run is open, the bits read or
 * owed that do not make a 16-bit unit yet, and -- decoding -- a high surrogate
 * waiting for its low half. ICV_U7_B64 is the open run; 0 is the direct state.
 */
#define ICV_UTF7       (ICV_WIDE0 + 12)
/* ...and its IMAP variant (RFC 3501): `&` opens a run, `,` stands for `/`, the
 * direct set is printable ASCII but `&`, and a run always closes with `-`. */
#define ICV_UTF7IMAP   (ICV_WIDE0 + 13)
#define IcvIsUtf7(e)   ((e) == ICV_UTF7 || (e) == ICV_UTF7IMAP)
/*
 * glibc's EUC-KR and UHC (CP949): php's mbstring cells -- the same at every
 * pair, swept -- under glibc's byte rules, which are its own. A decode error
 * says in the shift-state int how many bytes glibc steps over for it under
 * //IGNORE (the converters are otherwise stateless).
 */
#define ICV_EUCKR      (ICV_WIDE0 + 14)
#define ICV_UHC        (ICV_WIDE0 + 15)
#define IcvIsKr(e)     ((e) == ICV_EUCKR || (e) == ICV_UHC)
/* glibc's SJIS: JIS X 0201 Roman in the single bytes (0x5C is the yen sign,
 * 0x7E the overline), its katakana, and JIS X 0208 in the pairs. */
#define ICV_SJIS       (ICV_WIDE0 + 16)
/* ...and EUC-JP: JIS X 0208 in high-bit pairs, katakana behind 0x8E and JIS X
 * 0212 behind 0x8F, with the C1 controls as themselves. */
#define ICV_EUCJP      (ICV_WIDE0 + 17)
/* ...and EUC-CN: GB 2312 in high-bit pairs, nothing else above ASCII. */
#define ICV_EUCCN      (ICV_WIDE0 + 18)
/* ...and BIG5: glibc's table, 157 trails a lead, 0x80 as itself. */
#define ICV_BIG5       (ICV_WIDE0 + 19)
/*
 * ISO-2022-KR: KS X 1001 in 7-bit pairs between SO and SI, announced by the
 * `ESC $ ) C` header glibc writes at the head of every output (and again before
 * each transliterated replacement, which it converts as a stream of its own).
 * The encoder's shift state starts FRESH -- no header written yet -- so a reset
 * descriptor writes it again; the decoder skips the header wherever it stands.
 */
#define ICV_ISO2022KR  (ICV_WIDE0 + 20)
/* JOHAB: Hangul from three 5-bit jamo fields, KS X 1001's symbols and hanja two
 * rows a lead, 0x5C the won sign. */
#define ICV_JOHAB      (ICV_WIDE0 + 21)
/* GBK, which glibc's CP936 answers cell for cell: the euro in 0x80 too. */
#define ICV_GBK        (ICV_WIDE0 + 22)
/* GB18030: GBK's pairs as the 2005 standard reads them, and four-byte
 * sequences for every other code point. */
#define ICV_GB18030    (ICV_WIDE0 + 23)
/* CP932, Microsoft's Shift_JIS: ASCII as itself, NEC's and IBM's extension
 * rows, a private-use block, and six cells read as fullwidth forms. */
#define ICV_CP932      (ICV_WIDE0 + 24)
/* EUC-JP-MS: EUC-JP with CP932's readings, NEC's row 13, IBM's extensions and
 * the private-use area. */
#define ICV_EUCJPMS    (ICV_WIDE0 + 25)
/* IBM943, IBM's Shift_JIS (builtin_iconv_ibm943.h, as differences from CP932):
 * three control bytes rotated, a few cells, and a refused pair skipped whole. */
#define ICV_IBM943     (ICV_WIDE0 + 26)
/* BIG5-HKSCS (builtin_iconv_hkscs.h, as differences from BIG5): leads from
 * 0x81, a plane-2 half of its own, and four cells that read Ê or ê with a
 * macron or caron -- the second character parked in the decoder's state
 * (ICV_HK_PEND) for the trail byte's call, and on the way out Ê and ê held in
 * the encoder's state for the mark that may follow. */
#define ICV_BIG5HKSCS  (ICV_WIDE0 + 27)
#define ICV_HK_PEND    0x20000000
/* ISO-2022-CN: GB 2312 or CNS 11643 plane 1 behind SO (whichever `ESC $ ) A`
 * or `ESC $ ) G` designated last, GB 2312 with none), plane 2 behind `ESC N`
 * (builtin_iconv_cns.h). Its state: the shift in the low two bits (0 ASCII,
 * 1 GB 2312, 2 plane 1, 3 plane 2 -- the writer's last set), the SO
 * designation in the next two (4 GB 2312, 8 plane 1), the writer's plane-2
 * designation above them; a refusal's length rides in bits 16..19 for the
 * //IGNORE step, so the state survives it. */
#define ICV_ISO2022CN  (ICV_WIDE0 + 28)
#define ICV_CN_SODES   0x0C
#define ICV_CN_SS2     0x10
/* A DBCS decoder's refusal flag beside its skip length: under //IGNORE the
 * refused bytes are replaced by U+FFFD rather than dropped. */
#define ICV_SKIP_FFFD  0x100
#define ICV_KR_FRESH   0
#define ICV_KR_ASCII   1
#define ICV_KR_KS      2
/* glibc writes the header before a transliteration's replacement only while
 * its converter is in its first invocation -- the first 8160-character chunk
 * of the first call; past that this bit rides above the set. */
#define ICV_KR_SPENT   0x100
static const char zIcvKrHeader[] = "\033$)C";
/* The double-byte converters whose decode error carries its //IGNORE step. */
#define IcvIsDbcs(e)   (IcvIsKr(e) || (e) == ICV_SJIS || (e) == ICV_EUCJP || (e) == ICV_EUCCN || (e) == ICV_BIG5 || (e) == ICV_JOHAB || (e) == ICV_GBK || (e) == ICV_GB18030 || (e) == ICV_CP932 || (e) == ICV_EUCJPMS || (e) == ICV_IBM943 || (e) == ICV_BIG5HKSCS)
#define ICV_U7_B64     0x40000000

/*
 * ISO-2022-JP is the one code set here that is not a function of the bytes in
 * front of the converter: an escape sequence shifts which set the following
 * bytes are read in, and it stays shifted until the next one. So a decode may
 * consume bytes and hand back NO character, and an encode has to know which
 * set it is already in and return to ASCII before the string ends.
 *
 * Only the four shifts glibc's plain ISO-2022-JP converter answers are
 * recognised -- ASCII, JIS X 0201 Roman, and the two spellings of JIS X 0208.
 * ESC ( I (halfwidth katakana) is NOT one of them, which is why a halfwidth
 * katakana is unconvertible in this direction, and every other escape is left
 * to the pass-through arm below rather than refused.
 */
#define ICV_G0_ASCII  0
#define ICV_G0_ROMAN  1
#define ICV_G0_KANJI  2

/* A decode that consumed a shift and produced nothing. Above every code point
 * IcvDecode() can answer -- the six-byte UTF-8 form tops out at 0x7FFFFFFF. */
#define ICV_NOCHAR    0xFFFFFFFF

/*
 * php's own cap on an encoding NAME, checked before the name is looked at:
 * ICONV_CSNMAXLEN is 64 and the test is `>=`, so a 64-character name is already
 * "exceeds the maximum allowed length of 64 characters".
 */
#define ICV_CSNMAXLEN 64

/*
 * The names glibc registers for the code sets PHL models, minus its
 * numeric OSF/IBM aliases (`OSF00010020`, `IBM903`…), which are recorded as
 * refused rather than implemented. Compared after ICV normalisation, so the
 * spelling here is the canonical upper-case one.
 */
static const struct IcvEncName {
	const char *zName;
	int iEnc;
} aIcvEncName[] = {
	{ "UTF-8",            ICV_UTF8   },
	{ "UTF8",             ICV_UTF8   },
	{ "ISO-IR-193",       ICV_UTF8   },
	{ "ISO-10646/UTF8",   ICV_UTF8   },
	{ "ISO-10646/UTF-8",  ICV_UTF8   },
	/* The wide encodings: gconv-modules' names for UTF-16, UTF-32 and
	 * UNICODE, and the ones libc builds in for UCS-2 and UCS-4. */
	{ "UTF-16",           ICV_UTF16   },
	{ "UTF16",            ICV_UTF16   },
	{ "UTF-16LE",         ICV_UTF16LE },
	{ "UTF16LE",          ICV_UTF16LE },
	{ "UTF-16BE",         ICV_UTF16BE },
	{ "UTF16BE",          ICV_UTF16BE },
	{ "UTF-32",           ICV_UTF32   },
	{ "UTF32",            ICV_UTF32   },
	{ "UTF-32LE",         ICV_UTF32LE },
	{ "UTF32LE",          ICV_UTF32LE },
	{ "UTF-32BE",         ICV_UTF32BE },
	{ "UTF32BE",          ICV_UTF32BE },
	{ "UNICODE",          ICV_UNICODE },
	{ "CSUNICODE",        ICV_UNICODE },
	{ "UCS-2",            ICV_UCS2    },
	{ "UCS2",             ICV_UCS2    },
	{ "UCS-2LE",          ICV_UCS2    },
	{ "UNICODELITTLE",    ICV_UCS2    },
	{ "ISO-10646/UCS2",   ICV_UCS2    },
	{ "UCS-2BE",          ICV_UCS2BE  },
	{ "UNICODEBIG",       ICV_UCS2BE  },
	{ "UCS-4",            ICV_UCS4    },
	{ "UCS4",             ICV_UCS4    },
	{ "UCS-4BE",          ICV_UCS4    },
	{ "ISO-10646",        ICV_UCS4    },
	{ "ISO-10646/UCS4",   ICV_UCS4    },
	{ "10646-1:1993",     ICV_UCS4    },
	{ "10646-1:1993/UCS4",ICV_UCS4    },
	{ "CSUCS4",           ICV_UCS4    },
	{ "UCS-4LE",          ICV_UCS4LE  },
	/* glibc's own INTERNAL form (its name for it, INTERNAL, is not one
	 * iconv_open() takes): native-order 32-bit units, read UNCHECKED -- what
	 * checks a value is the converter writing it, and the two UCS-4 ones write
	 * whatever they are handed (IcvEncodeFrom). Into itself it has no step. */
	{ "WCHAR_T",          ICV_WCHAR_T },
	/* (UNICODE-1-1-UTF-7 glibc answers with nothing) */
	{ "UTF-7",            ICV_UTF7    },
	{ "UTF7",             ICV_UTF7    },
	{ "UTF-7-IMAP",       ICV_UTF7IMAP },
#ifdef PH7_ENABLE_JIS
	{ "EUC-KR",           ICV_EUCKR   },
	{ "EUCKR",            ICV_EUCKR   },
	{ "CSEUCKR",          ICV_EUCKR   },
	{ "CP949",            ICV_UHC     },
	{ "UHC",              ICV_UHC     },
	{ "MSCP949",          ICV_UHC     },
	{ "SJIS",             ICV_SJIS    },
	{ "SHIFT_JIS",        ICV_SJIS    },
	{ "SHIFT-JIS",        ICV_SJIS    },
	{ "MS_KANJI",         ICV_SJIS    },
	{ "CSSHIFTJIS",       ICV_SJIS    },
	{ "EUC-JP",           ICV_EUCJP   },
	{ "EUCJP",            ICV_EUCJP   },
	{ "UJIS",             ICV_EUCJP   },
	{ "CSEUCPKDFMTJAPANESE",ICV_EUCJP },
	{ "EUC-CN",           ICV_EUCCN   },
	{ "EUCCN",            ICV_EUCCN   },
	{ "GB2312",           ICV_EUCCN   },
	{ "CSGB2312",         ICV_EUCCN   },
	{ "CN-GB",            ICV_EUCCN   },
	{ "BIG5",             ICV_BIG5    },
	{ "BIG-5",            ICV_BIG5    },
	{ "BIG-FIVE",         ICV_BIG5    },
	{ "BIGFIVE",          ICV_BIG5    },
	{ "CN-BIG5",          ICV_BIG5    },
	{ "CP950",            ICV_BIG5    },
	{ "ISO-2022-KR",      ICV_ISO2022KR },
	{ "ISO2022KR",        ICV_ISO2022KR },
	{ "CSISO2022KR",      ICV_ISO2022KR },
	{ "JOHAB",            ICV_JOHAB   },
	{ "CP1361",           ICV_JOHAB   },
	{ "MSCP1361",         ICV_JOHAB   },
	{ "GBK",              ICV_GBK     },
	{ "CP936",            ICV_GBK     },
	{ "MS936",            ICV_GBK     },
	{ "WINDOWS-936",      ICV_GBK     },
	{ "GB13000",          ICV_GBK     },
	{ "GB18030",          ICV_GB18030 },
	{ "CP932",            ICV_CP932   },
	{ "WINDOWS-31J",      ICV_CP932   },
	{ "MS932",            ICV_CP932   },
	{ "SJIS-WIN",         ICV_CP932   },
	{ "SJIS-OPEN",        ICV_CP932   },
	{ "CSWINDOWS31J",     ICV_CP932   },
	{ "EUC-JP-MS",        ICV_EUCJPMS },
	{ "EUCJP-MS",         ICV_EUCJPMS },
	{ "EUCJP-OPEN",       ICV_EUCJPMS },
	{ "EUCJP-WIN",        ICV_EUCJPMS },
	{ "IBM943",           ICV_IBM943  },
	{ "IBM-943",          ICV_IBM943  },
	{ "CSIBM943",         ICV_IBM943  },
	{ "BIG5-HKSCS",       ICV_BIG5HKSCS },
	{ "BIG5HKSCS",        ICV_BIG5HKSCS },
	{ "ISO-2022-CN",      ICV_ISO2022CN },
	{ "ISO2022CN",        ICV_ISO2022CN },
	{ "CSISO2022CN",      ICV_ISO2022CN },
#endif
	{ "ISO-8859-1",       ICV_LATIN1 },
	{ "ISO_8859-1",       ICV_LATIN1 },
	{ "ISO8859-1",        ICV_LATIN1 },
	{ "ISO88591",         ICV_LATIN1 },
	{ "ISO_8859-1:1987",  ICV_LATIN1 },
	{ "ISO-IR-100",       ICV_LATIN1 },
	{ "LATIN1",           ICV_LATIN1 },
	{ "L1",               ICV_LATIN1 },
	{ "CP819",            ICV_LATIN1 },
	{ "IBM819",           ICV_LATIN1 },
	{ "CSISOLATIN1",      ICV_LATIN1 },
	{ "8859_1",           ICV_LATIN1 },
	{ "ASCII",            ICV_ASCII  },
	{ "US-ASCII",         ICV_ASCII  },
	{ "US",               ICV_ASCII  },
	{ "ANSI_X3.4-1968",   ICV_ASCII  },
	{ "ANSI_X3.4-1986",   ICV_ASCII  },
	{ "ANSI_X3.4",        ICV_ASCII  },
	{ "ISO646-US",        ICV_ASCII  },
	{ "ISO_646.IRV:1991", ICV_ASCII  },
	{ "ISO-IR-6",         ICV_ASCII  },
	{ "CP367",            ICV_ASCII  },
	{ "IBM367",           ICV_ASCII  },
	{ "CSASCII",          ICV_ASCII  },
	/* The single-byte code pages, in PH7_MbPageDecode()'s order: glibc's
	 * module name first, then every alias its gconv-modules gives it. */
	{ "CP1254",            ICV_PAGE0 + 0 },
	{ "MS-TURK",           ICV_PAGE0 + 0 },
	{ "WINDOWS-1254",      ICV_PAGE0 + 0 },
	{ "ISO-8859-2",        ICV_PAGE0 + 1 },
	{ "ISO-IR-101",        ICV_PAGE0 + 1 },
	{ "ISO_8859-2:1987",   ICV_PAGE0 + 1 },
	{ "ISO_8859-2",        ICV_PAGE0 + 1 },
	{ "ISO8859-2",         ICV_PAGE0 + 1 },
	{ "ISO88592",          ICV_PAGE0 + 1 },
	{ "LATIN2",            ICV_PAGE0 + 1 },
	{ "L2",                ICV_PAGE0 + 1 },
	{ "CSISOLATIN2",       ICV_PAGE0 + 1 },
	{ "8859_2",            ICV_PAGE0 + 1 },
	{ "IBM912",            ICV_PAGE0 + 1 },
	{ "CP912",             ICV_PAGE0 + 1 },
	{ "ISO-8859-3",        ICV_PAGE0 + 2 },
	{ "ISO-IR-109",        ICV_PAGE0 + 2 },
	{ "ISO_8859-3:1988",   ICV_PAGE0 + 2 },
	{ "ISO_8859-3",        ICV_PAGE0 + 2 },
	{ "ISO8859-3",         ICV_PAGE0 + 2 },
	{ "ISO88593",          ICV_PAGE0 + 2 },
	{ "LATIN3",            ICV_PAGE0 + 2 },
	{ "L3",                ICV_PAGE0 + 2 },
	{ "CSISOLATIN3",       ICV_PAGE0 + 2 },
	{ "8859_3",            ICV_PAGE0 + 2 },
	{ "ISO-8859-4",        ICV_PAGE0 + 3 },
	{ "ISO-IR-110",        ICV_PAGE0 + 3 },
	{ "ISO_8859-4:1988",   ICV_PAGE0 + 3 },
	{ "ISO_8859-4",        ICV_PAGE0 + 3 },
	{ "ISO8859-4",         ICV_PAGE0 + 3 },
	{ "ISO88594",          ICV_PAGE0 + 3 },
	{ "LATIN4",            ICV_PAGE0 + 3 },
	{ "L4",                ICV_PAGE0 + 3 },
	{ "CSISOLATIN4",       ICV_PAGE0 + 3 },
	{ "8859_4",            ICV_PAGE0 + 3 },
	{ "ISO-8859-5",        ICV_PAGE0 + 4 },
	{ "ISO-IR-144",        ICV_PAGE0 + 4 },
	{ "ISO_8859-5:1988",   ICV_PAGE0 + 4 },
	{ "ISO_8859-5",        ICV_PAGE0 + 4 },
	{ "ISO8859-5",         ICV_PAGE0 + 4 },
	{ "ISO88595",          ICV_PAGE0 + 4 },
	{ "CYRILLIC",          ICV_PAGE0 + 4 },
	{ "CSISOLATINCYRILLIC", ICV_PAGE0 + 4 },
	{ "8859_5",            ICV_PAGE0 + 4 },
	{ "IBM915",            ICV_PAGE0 + 4 },
	{ "CP915",             ICV_PAGE0 + 4 },
	{ "ISO-8859-6",        ICV_PAGE0 + 5 },
	{ "ISO-IR-127",        ICV_PAGE0 + 5 },
	{ "ISO_8859-6:1987",   ICV_PAGE0 + 5 },
	{ "ISO_8859-6",        ICV_PAGE0 + 5 },
	{ "ISO8859-6",         ICV_PAGE0 + 5 },
	{ "ISO88596",          ICV_PAGE0 + 5 },
	{ "ECMA-114",          ICV_PAGE0 + 5 },
	{ "ASMO-708",          ICV_PAGE0 + 5 },
	{ "ARABIC",            ICV_PAGE0 + 5 },
	{ "CSISOLATINARABIC",  ICV_PAGE0 + 5 },
	{ "8859_6",            ICV_PAGE0 + 5 },
	{ "IBM1089",           ICV_PAGE0 + 5 },
	{ "CP1089",            ICV_PAGE0 + 5 },
	{ "ISO-8859-7",        ICV_PAGE0 + 6 },
	{ "ISO-IR-126",        ICV_PAGE0 + 6 },
	{ "ISO_8859-7:2003",   ICV_PAGE0 + 6 },
	{ "ISO_8859-7:1987",   ICV_PAGE0 + 6 },
	{ "ISO_8859-7",        ICV_PAGE0 + 6 },
	{ "ISO8859-7",         ICV_PAGE0 + 6 },
	{ "ISO88597",          ICV_PAGE0 + 6 },
	{ "ELOT_928",          ICV_PAGE0 + 6 },
	{ "ECMA-118",          ICV_PAGE0 + 6 },
	{ "GREEK",             ICV_PAGE0 + 6 },
	{ "GREEK8",            ICV_PAGE0 + 6 },
	{ "CSISOLATINGREEK",   ICV_PAGE0 + 6 },
	{ "8859_7",            ICV_PAGE0 + 6 },
	{ "IBM813",            ICV_PAGE0 + 6 },
	{ "CP813",             ICV_PAGE0 + 6 },
	{ "ISO-8859-8",        ICV_PAGE0 + 7 },
	{ "ISO-IR-138",        ICV_PAGE0 + 7 },
	{ "ISO_8859-8:1988",   ICV_PAGE0 + 7 },
	{ "ISO_8859-8",        ICV_PAGE0 + 7 },
	{ "ISO8859-8",         ICV_PAGE0 + 7 },
	{ "ISO88598",          ICV_PAGE0 + 7 },
	{ "HEBREW",            ICV_PAGE0 + 7 },
	{ "CSISOLATINHEBREW",  ICV_PAGE0 + 7 },
	{ "8859_8",            ICV_PAGE0 + 7 },
	{ "IBM916",            ICV_PAGE0 + 7 },
	{ "CP916",             ICV_PAGE0 + 7 },
	{ "ISO-8859-9",        ICV_PAGE0 + 8 },
	{ "ISO-IR-148",        ICV_PAGE0 + 8 },
	{ "ISO_8859-9:1989",   ICV_PAGE0 + 8 },
	{ "ISO_8859-9",        ICV_PAGE0 + 8 },
	{ "ISO8859-9",         ICV_PAGE0 + 8 },
	{ "ISO88599",          ICV_PAGE0 + 8 },
	{ "LATIN5",            ICV_PAGE0 + 8 },
	{ "L5",                ICV_PAGE0 + 8 },
	{ "CSISOLATIN5",       ICV_PAGE0 + 8 },
	{ "8859_9",            ICV_PAGE0 + 8 },
	{ "IBM920",            ICV_PAGE0 + 8 },
	{ "CP920",             ICV_PAGE0 + 8 },
	{ "TS-5881",           ICV_PAGE0 + 8 },
	{ "ECMA-128",          ICV_PAGE0 + 8 },
	{ "ISO-8859-10",       ICV_PAGE0 + 9 },
	{ "ISO-IR-157",        ICV_PAGE0 + 9 },
	{ "ISO_8859-10:1992",  ICV_PAGE0 + 9 },
	{ "ISO_8859-10",       ICV_PAGE0 + 9 },
	{ "ISO8859-10",        ICV_PAGE0 + 9 },
	{ "ISO885910",         ICV_PAGE0 + 9 },
	{ "LATIN6",            ICV_PAGE0 + 9 },
	{ "L6",                ICV_PAGE0 + 9 },
	{ "CSISOLATIN6",       ICV_PAGE0 + 9 },
	{ "ISO-8859-13",       ICV_PAGE0 + 10 },
	{ "ISO8859-13",        ICV_PAGE0 + 10 },
	{ "ISO885913",         ICV_PAGE0 + 10 },
	{ "ISO-IR-179",        ICV_PAGE0 + 10 },
	{ "LATIN7",            ICV_PAGE0 + 10 },
	{ "L7",                ICV_PAGE0 + 10 },
	{ "BALTIC",            ICV_PAGE0 + 10 },
	{ "ISO-8859-14",       ICV_PAGE0 + 11 },
	{ "ISO8859-14",        ICV_PAGE0 + 11 },
	{ "ISO885914",         ICV_PAGE0 + 11 },
	{ "ISO-IR-199",        ICV_PAGE0 + 11 },
	{ "LATIN8",            ICV_PAGE0 + 11 },
	{ "L8",                ICV_PAGE0 + 11 },
	{ "ISO_8859-14:1998",  ICV_PAGE0 + 11 },
	{ "ISO_8859-14",       ICV_PAGE0 + 11 },
	{ "ISO-CELTIC",        ICV_PAGE0 + 11 },
	{ "ISO-8859-15",       ICV_PAGE0 + 12 },
	{ "ISO8859-15",        ICV_PAGE0 + 12 },
	{ "ISO885915",         ICV_PAGE0 + 12 },
	{ "ISO-IR-203",        ICV_PAGE0 + 12 },
	{ "ISO_8859-15",       ICV_PAGE0 + 12 },
	{ "LATIN-9",           ICV_PAGE0 + 12 },
	{ "LATIN9",            ICV_PAGE0 + 12 },
	{ "ISO_8859-15:1998",  ICV_PAGE0 + 12 },
	{ "ISO-8859-16",       ICV_PAGE0 + 13 },
	{ "ISO8859-16",        ICV_PAGE0 + 13 },
	{ "ISO885916",         ICV_PAGE0 + 13 },
	{ "ISO-IR-226",        ICV_PAGE0 + 13 },
	{ "LATIN10",           ICV_PAGE0 + 13 },
	{ "L10",               ICV_PAGE0 + 13 },
	{ "ISO_8859-16:2001",  ICV_PAGE0 + 13 },
	{ "ISO_8859-16",       ICV_PAGE0 + 13 },
	{ "CP1251",            ICV_PAGE0 + 14 },
	{ "MS-CYRL",           ICV_PAGE0 + 14 },
	{ "WINDOWS-1251",      ICV_PAGE0 + 14 },
	{ "IBM866",            ICV_PAGE0 + 15 },
	{ "CP866",             ICV_PAGE0 + 15 },
	{ "866",               ICV_PAGE0 + 15 },
	{ "CSIBM866",          ICV_PAGE0 + 15 },
	{ "KOI8-R",            ICV_PAGE0 + 16 },
	{ "CSKOI8R",           ICV_PAGE0 + 16 },
	{ "KOI8R",             ICV_PAGE0 + 16 },
	{ "KOI8-U",            ICV_PAGE0 + 17 },
	{ "KOI8U",             ICV_PAGE0 + 17 },
	{ "ARMSCII-8",         ICV_PAGE0 + 18 },
	{ "ARMSCII8",          ICV_PAGE0 + 18 },
	{ "IBM850",            ICV_PAGE0 + 19 },
	{ "CP850",             ICV_PAGE0 + 19 },
	{ "850",               ICV_PAGE0 + 19 },
	{ "CSPC850MULTILINGUAL", ICV_PAGE0 + 19 },
	{ "CP1252",            ICV_PAGE0 + 20 },
	{ "MS-ANSI",           ICV_PAGE0 + 20 },
	{ "WINDOWS-1252",      ICV_PAGE0 + 20 },
#ifdef PH7_ENABLE_JIS
	/* glibc registers exactly these three for the plain converter. Its
	 * ISO-2022-JP-2 and -3 are separate converters with wider set repertoires,
	 * so they stay unknown here rather than being answered by a narrower one. */
	{ "ISO-2022-JP",      ICV_ISO2022JP },
	{ "ISO2022JP",        ICV_ISO2022JP },
	{ "CSISO2022JP",      ICV_ISO2022JP }
#endif
};

/* Is c one of the characters the name normaliser KEEPS? */
static int IcvNameChar(int c)
{
	return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')
		|| c == '_' || c == '-' || c == '.' || c == ',' || c == ':';
}
static int IcvUpper(int c)
{
	return (c >= 'a' && c <= 'z') ? c - 'a' + 'A' : c;
}

/* What a parsed charset argument came to. */
typedef struct icv_cs icv_cs;
struct icv_cs {
	int iEnc;        /* ICV_* id, or -1 when the name is not one PHL models */
	int bTranslit;   /* a TRANSLIT token appeared in the error-handler list */
	int bIgnore;     /* an IGNORE token did -- the LIBRARY's ignore, not php's */
	/* The name as it was GIVEN, kept because the string family reports an
	 * unknown one late -- at the point a conversion would have been opened --
	 * and by then the argument that carried it may be gone. Bounded by the
	 * length cap, which is checked before any of this. */
	char zName[ICV_CSNMAXLEN];
	int nName;
};

/*
 * How much of a charset argument the converter can SEE. php's ZPP hands the
 * whole php string down, but iconv_open() takes a C string, so a name stops at
 * its first NUL -- and so does the "Wrong encoding" message, which prints the
 * same pointer with %s.
 */
static int IcvNameLen(const char *z,int n)
{
	int i;
	for( i = 0 ; i < n && z[i] != 0 ; ++i ){}
	return i;
}
/* Copy z[0..n-1] into zOut, keeping only the characters the normaliser keeps
 * and upper-casing them. Answers the length written, capped at nOut. */
static int IcvNormalize(char *zOut,int nOut,const char *z,int n)
{
	int i,k = 0;
	for( i = 0 ; i < n ; ++i ){
		int c = (unsigned char)z[i];
		if( IcvNameChar(c) && k < nOut ){
			zOut[k++] = (char)IcvUpper(c);
		}
	}
	return k;
}
/*
 * Parse one charset argument. glibc reads it as a triplet split on '/': the
 * code-set name is the first two components, each normalised -- the second is
 * empty for every name but ISO-10646's (`ISO-10646/UTF8`), and a second
 * component no name has (`ASCII/x/TRANSLIT`) names nothing at all, which is why
 * php answers "Wrong encoding" for it while `ASCII/ /TRANSLIT` -- whose space
 * the normaliser drops -- converts. Every '/'- or ','-separated token after the
 * second '/' is an error handler, and `TRANSLIT` is the one that means anything
 * here.
 */
static void IcvParseCharset(const char *z,int n,icv_cs *pCs)
{
	char zBuf[2 * ICV_CSNMAXLEN + 1];
	int iFirst,iSecond,nBuf,nSecond,k;
	pCs->iEnc = -1;
	pCs->bTranslit = 0;
	pCs->bIgnore = 0;
	n = IcvNameLen(z,n);
	pCs->nName = n < ICV_CSNMAXLEN ? n : ICV_CSNMAXLEN;
	SyMemcpy(z,pCs->zName,(sxu32)pCs->nName);
	for( iFirst = 0 ; iFirst < n && z[iFirst] != '/' ; ++iFirst ){}
	for( iSecond = iFirst + 1 ; iSecond < n && z[iSecond] != '/' ; ++iSecond ){}
	nBuf = IcvNormalize(zBuf,ICV_CSNMAXLEN,z,iFirst);
	nSecond = iFirst < n
		? IcvNormalize(&zBuf[nBuf + 1],ICV_CSNMAXLEN,&z[iFirst+1],iSecond - iFirst - 1) : 0;
	if( nSecond > 0 ){
		zBuf[nBuf] = '/';
		nBuf += 1 + nSecond;
	}else if( nBuf == 0 ){
		/* php hands the name straight to iconv_open(), where an empty CODE SET
		 * means the LOCALE's charset -- which is why `"//IGNORE"` on its own
		 * names one. PHL has no locale and one charset it is written in, so the
		 * empty name is UTF-8 here: what php answers on any UTF-8 locale,
		 * deterministically rather than by environment. */
		pCs->iEnc = ICV_UTF8;
	}
	for( k = 0 ; nBuf > 0 && k < (int)SX_ARRAYSIZE(aIcvEncName) ; ++k ){
		const char *zCand = aIcvEncName[k].zName;
		int nCand = (int)SyStrlen(zCand);
		if( nCand == nBuf && SyMemcmp(zCand,zBuf,(sxu32)nCand) == 0 ){
			pCs->iEnc = aIcvEncName[k].iEnc;
			break;
		}
	}
	if( iFirst >= n ){
		return;
	}
	/* Everything past the second '/' is a '/'- or ','-separated list of
	 * error handlers. */
	nBuf = 0;
	for( k = iSecond + 1 ; k <= n ; ++k ){
		int c = (k < n) ? (unsigned char)z[k] : '/';
		if( c == '/' || c == ',' ){
			if( nBuf == 8 && SyMemcmp(zBuf,"TRANSLIT",8) == 0 ){
				pCs->bTranslit = 1;
			}
			if( nBuf == 6 && SyMemcmp(zBuf,"IGNORE",6) == 0 ){
				pCs->bIgnore = 1;
			}
			nBuf = 0;
			continue;
		}
		if( IcvNameChar(c) ){
			if( nBuf < (int)sizeof(zBuf) ){
				zBuf[nBuf++] = (char)IcvUpper(c);
			}else{
				nBuf = (int)sizeof(zBuf) + 1;
			}
		}
	}
}

/*
 * php's `_php_check_ignore()`: a case-SENSITIVE suffix test on the RAW name,
 * with the length guard that keeps the bare "//IGNORE" from matching.
 */
static int IcvCheckIgnore(const char *z,int n)
{
	n = IcvNameLen(z,n);
	if( n >= 9 && SyMemcmp(&z[n-8],"//IGNORE",8) == 0 ){
		return 1;
	}
	if( n >= 19 && SyMemcmp(&z[n-18],"//IGNORE//TRANSLIT",18) == 0 ){
		return 1;
	}
	return 0;
}

/* --- Transliteration --------------------------------------------------- */

/*
 * One transliteration row: the source code point and the offset/length of its
 * replacement in the shared blob beside it. glibc's table gives an ORDERED list
 * of candidate replacements and takes the first that fits the target: the
 * last of each list, the ASCII answer, is aIcvTranslit's, and the ones in front
 * of it are aIcvCand's, a code point's candidates adjacent and in order.
 */
typedef struct icv_translit icv_translit;
struct icv_translit {
	sxu32 cp;
	sxu16 iOfft;
	sxu16 nByte;
};
#include "builtin_iconv_translit.h"
#include "builtin_iconv_cand.h"

/* Binary-search a cp-sorted transliteration table. */
static const icv_translit * IcvTranslitFind(const icv_translit *aTab,int nTab,sxu32 cp)
{
	int lo = 0,hi = nTab - 1;
	while( lo <= hi ){
		int mid = lo + (hi - lo) / 2;
		if( aTab[mid].cp == cp ){
			return &aTab[mid];
		}
		if( aTab[mid].cp < cp ){
			lo = mid + 1;
		}else{
			hi = mid - 1;
		}
	}
	return 0;
}

/* --- The converter ----------------------------------------------------- */

/* php's php_iconv_err_t, in php's own order of preference. */
#define ICV_OK            0
#define ICV_ILLEGAL_CHAR  1   /* an incomplete sequence at the end of the input */
#define ICV_ILLEGAL_SEQ   2   /* anything else the source encoding refuses */
#define ICV_WRONG_CHARSET 3
#define ICV_TOO_BIG       4
#define ICV_MALFORMED     5
#define ICV_OUT_BY_BOUNDS 6
#define ICV_UNKNOWN_ERR   7
#define ICV_SHIFTED       9   /* (not an error: a decode consumed a shift or a mark
                               * and produced no character -- *pCp is ICV_NOCHAR,
                               * a value WCHAR_T's units can also spell) */
#define ICV_TOO_LONG      8

/*
 * Decode the character at z[0..n-1] under iEnc. Answers its byte length with
 * *pCp set to the code point, or 0 with *pErr set to the diagnostic the
 * sequence earns. The UTF-8 accepted is the original six-byte encoding, minus
 * overlongs, the surrogate range and the C0/C1/FE/FF lead bytes -- glibc's set,
 * not Unicode's.
 *
 * *pG0 is the shift state ISO-2022-JP reads in and carries forward; every other
 * code set leaves it alone. A shift consumes its three bytes and answers
 * ICV_NOCHAR, so a caller counts characters by what it stores, not by how many
 * times it went round.
 */
static int IcvDecodeWide(const unsigned char *z,int n,int iEnc,sxu32 *pCp,int *pErr,int *pG0);
/* A base64 digit's value in UTF-7's alphabet (IMAP's when bImap), or -1. */
static int IcvU7B64Val(unsigned int c,int bImap)
{
	if( c >= 'A' && c <= 'Z' ) return (int)(c - 'A');
	if( c >= 'a' && c <= 'z' ) return (int)(c - 'a') + 26;
	if( c >= '0' && c <= '9' ) return (int)(c - '0') + 52;
	if( c == '+' ) return 62;
	if( c == (bImap ? ',' : '/') ) return 63;
	return -1;
}
/* What glibc's decoder takes as itself outside a run: RFC 2152's direct and
 * optional-direct characters, with TAB, CR and LF -- but neither `\` nor `~`. */
static int IcvU7DecDirect(unsigned int c,int bImap)
{
	if( bImap ){
		return c >= 0x20 && c <= 0x7E && c != '&';
	}
	return c == '\t' || c == '\n' || c == '\r'
		|| (c >= 0x20 && c <= 0x7D && c != '+' && c != '\\');
}
/*
 * IcvDecode() for UTF-7, one byte a call. Inside a run each digit adds six
 * bits, and every 16 make a unit; a high surrogate waits for the low one (any
 * other unit after it is illegal), while a LOW surrogate on its own comes out
 * as the code point, for the target to refuse. A byte outside the alphabet
 * closes the run -- `-` is eaten, anything else is read again as direct -- and
 * nothing may be owed then: no waiting surrogate, fewer than six bits, all
 * zero. The INPUT ending inside a run drops whatever was owed. Every refusal
 * puts the state back to direct, as glibc's does.
 */
static int IcvDecodeUtf7(const unsigned char *z,int n,sxu32 *pCp,int *pErr,int *pG0,int bImap)
{
	unsigned int st = (unsigned int)*pG0;
	unsigned int c = z[0];
	unsigned int cShift = bImap ? '&' : '+';
	if( st & ICV_U7_B64 ){
		int v = IcvU7B64Val(c,bImap);
		unsigned int nb = st & 0xF,acc = (st >> 4) & 0x7FFF;
		unsigned int bHigh = (st >> 19) & 1,iHigh = (st >> 20) & 0x3FF;
		if( v < 0 ){
			*pG0 = 0;
			if( bHigh || nb >= 6 || acc != 0 || (bImap && c != '-') ){
				/* (IMAP closes a run with `-` and nothing else) */
				*pErr = ICV_ILLEGAL_SEQ;
				return 0;
			}
			if( c == '-' ){
				*pCp = ICV_NOCHAR;
				*pErr = ICV_SHIFTED;
				return 1;
			}
			/* ...and the byte is read again, as direct */
		}else{
			sxu32 u;
			acc = (acc << 6) | (unsigned int)v;
			nb += 6;
			if( bHigh && nb >= 6 && ((acc >> (nb - 6)) & 0x3F) != 0x37 ){
				/* after a high surrogate, glibc refuses a digit as soon as the
				 * bits owed can no longer begin a low one (110111...) */
				*pG0 = 0;
				*pErr = ICV_ILLEGAL_SEQ;
				return 0;
			}
			if( nb < 16 ){
				*pG0 = (int)(ICV_U7_B64 | nb | (acc << 4) | (bHigh << 19) | (iHigh << 20));
				*pCp = ICV_NOCHAR;
				*pErr = ICV_SHIFTED;
				return 1;
			}
			u = acc >> (nb - 16);
			nb -= 16;
			acc &= (1u << nb) - 1;
			if( bHigh ){
				if( u < 0xDC00 || u > 0xDFFF ){
					*pG0 = 0;
					*pErr = ICV_ILLEGAL_SEQ;
					return 0;
				}
				*pG0 = (int)(ICV_U7_B64 | nb | (acc << 4));
				*pCp = 0x10000 + (iHigh << 10) + (u - 0xDC00);
				return 1;
			}
			if( u >= 0xD800 && u <= 0xDBFF ){
				*pG0 = (int)(ICV_U7_B64 | nb | (acc << 4) | (1u << 19) | ((u & 0x3FF) << 20));
				*pCp = ICV_NOCHAR;
				*pErr = ICV_SHIFTED;
				return 1;
			}
			*pG0 = (int)(ICV_U7_B64 | nb | (acc << 4));
			*pCp = u;
			return 1;
		}
	}
	if( c == cShift ){
		if( n < 2 ){
			*pErr = ICV_ILLEGAL_CHAR;
			return 0;
		}
		if( z[1] == '-' ){
			*pCp = cShift;
			return 2;
		}
		*pG0 = (int)ICV_U7_B64;
		*pCp = ICV_NOCHAR;
		*pErr = ICV_SHIFTED;
		return 1;
	}
	if( IcvU7DecDirect(c,bImap) ){
		*pCp = c;
		return 1;
	}
	*pErr = ICV_ILLEGAL_SEQ;
	return 0;
}
#ifdef PH7_ENABLE_JIS
/*
 * IcvDecode() for EUC-KR and UHC. EUC-KR: a byte up to 0x9F is itself (the C1
 * controls too), 0xA0 is refused alone, and every other lead takes the byte
 * after it, the pair refused whole when it names nothing (A2E8 is U+327E, a
 * cell php's table lacks). UHC: 0x80, 0xC9, 0xFE and 0xFF are refused alone;
 * a pair below KS X 1001's square refuses its LEAD alone when the trail is
 * outside UHC's trail runs (or past lead 0xC6's 0x52), and any pair that names
 * nothing is refused whole.
 */
static int IcvDecodeKr(const unsigned char *z,int n,int iEnc,sxu32 *pCp,int *pErr,int *pG0)
{
	unsigned int l = z[0],t;
	sxu32 cp;
	if( l < 0x80 || (iEnc == ICV_EUCKR && l <= 0x9F) ){
		*pCp = l;
		return 1;
	}
	if( iEnc == ICV_EUCKR ? l == 0xA0 : (l == 0x80 || l == 0xC9 || l == 0xFE || l == 0xFF) ){
		*pErr = ICV_ILLEGAL_SEQ;
		*pG0 = 1;
		return 0;
	}
	if( n < 2 ){
		*pErr = ICV_ILLEGAL_CHAR;
		return 0;
	}
	t = z[1];
	if( iEnc == ICV_UHC && (l < 0xA1 || t < 0xA1)
	 && ( l > 0xC6 || t < 0x41 || t > 0xFE || (t > 0x5A && t < 0x61) || (t > 0x7A && t < 0x81)
	   || (l == 0xC6 && t > 0x52) ) ){
		*pErr = ICV_ILLEGAL_SEQ;
		*pG0 = 1;
		return 0;
	}
	if( iEnc == ICV_UHC && l == 0xA2 && t == 0xE8 ){
		/* KS X 1001's U+327E cell, which glibc's UHC refuses AFTER stepping
		 * over it: its //IGNORE steps four bytes, and fewer than four left is
		 * an incomplete character */
		*pErr = ICV_ILLEGAL_SEQ;
		*pG0 = 4;
		return 0;
	}
	cp = (iEnc == ICV_EUCKR && (l < 0xA1 || t < 0xA1)) ? 0
		: (iEnc == ICV_EUCKR && l == 0xA2 && t == 0xE8) ? 0x327E
		: PH7_MbKrCell(l,t);
	if( cp == 0 ){
		*pErr = ICV_ILLEGAL_SEQ;
		*pG0 = 2;
		return 0;
	}
	*pCp = cp;
	return 2;
}
/*
 * IcvDecode() for SJIS. 0x80, 0xA0 and 0xEB..0xFF are refused alone; a lead
 * (0x81..0x9F, 0xE0..0xEA) refuses itself alone before a trail under 0x40, and
 * the pair whole when it names no JIS X 0208 cell.
 */
static int IcvDecodeSjis(const unsigned char *z,int n,sxu32 *pCp,int *pErr,int *pG0)
{
	unsigned int l = z[0],t;
	int iRow,iCell;
	sxu32 cp;
	if( l < 0x80 ){
		*pCp = l == 0x5C ? 0xA5 : l == 0x7E ? 0x203E : l;
		return 1;
	}
	if( l >= 0xA1 && l <= 0xDF ){
		*pCp = PH7_JisX0201KanaToUni((int)l);
		return 1;
	}
	if( l == 0x80 || l == 0xA0 || l >= 0xEB ){
		*pErr = ICV_ILLEGAL_SEQ;
		*pG0 = 1;
		return 0;
	}
	if( n < 2 ){
		*pErr = ICV_ILLEGAL_CHAR;
		return 0;
	}
	t = z[1];
	if( t < 0x40 ){
		*pErr = ICV_ILLEGAL_SEQ;
		*pG0 = 1;
		return 0;
	}
	cp = 0;
	if( t != 0x7F && t <= 0xFC ){
		int k = (l <= 0x9F) ? ((int)l - 0x81) * 2 : ((int)l - 0xC1) * 2;
		if( t >= 0x9F ){
			iRow = k + 2; iCell = (int)t - 0x9E;
		}else{
			iRow = k + 1; iCell = (int)t - (t <= 0x7E ? 0x3F : 0x40);
		}
		cp = PH7_JisX0208ToUni(iRow + 0x20,iCell + 0x20);
	}
	if( cp == 0 ){
		*pErr = ICV_ILLEGAL_SEQ;
		*pG0 = 2;
		return 0;
	}
	*pCp = cp;
	return 2;
}
/*
 * IcvDecode() for EUC-JP. 0x80..0x8D and 0x90..0x9F are themselves and 0xFF
 * is refused; every other high byte leads: a trail under 0xA1 refuses it,
 * 0x8E takes a katakana byte, 0x8F a JIS X 0212 pair, the rest a JIS X 0208
 * pair -- and every refusal, whatever it was of, steps one byte, as glibc's
 * does.
 */
static int IcvDecodeEucJp(const unsigned char *z,int n,sxu32 *pCp,int *pErr,int *pG0)
{
	unsigned int l = z[0],t;
	sxu32 cp = 0;
	int nSeq = 2;
	if( l < 0x8E || (l >= 0x90 && l <= 0x9F) ){
		*pCp = l;
		return 1;
	}
	if( l == 0xFF ){
		goto refused;
	}
	if( n < 2 ){
		*pErr = ICV_ILLEGAL_CHAR;
		return 0;
	}
	t = z[1];
	if( t < 0xA1 || t == 0xFF ){
		goto refused;
	}
	if( l == 0x8E ){
		if( t <= 0xDF ){
			cp = PH7_JisX0201KanaToUni((int)t);
		}
	}else if( l == 0x8F ){
		if( n < 3 ){
			*pErr = ICV_ILLEGAL_CHAR;
			return 0;
		}
		if( z[2] >= 0xA1 && z[2] <= 0xFE ){
			cp = PH7_JisX0212ToUni((int)t - 0x80,(int)z[2] - 0x80);
		}
		nSeq = 3;
	}else{
		cp = PH7_JisX0208ToUni((int)l - 0x80,(int)t - 0x80);
	}
	if( cp != 0 ){
		*pCp = cp;
		return nSeq;
	}
refused:
	*pErr = ICV_ILLEGAL_SEQ;
	*pG0 = 1;
	return 0;
}
/*
 * IcvDecode() for EUC-CN. 0x80..0xA0 and 0xFF are refused alone; a lead refuses
 * itself alone before a trail under 0xA1, and the pair whole when it names no
 * GB 2312 cell.
 */
static int IcvDecodeEucCn(const unsigned char *z,int n,sxu32 *pCp,int *pErr,int *pG0)
{
	unsigned int l = z[0],t;
	sxu32 cp = 0;
	if( l < 0x80 ){
		*pCp = l;
		return 1;
	}
	if( l <= 0xA0 || l == 0xFF ){
		*pErr = ICV_ILLEGAL_SEQ;
		*pG0 = 1;
		return 0;
	}
	if( n < 2 ){
		*pErr = ICV_ILLEGAL_CHAR;
		return 0;
	}
	t = z[1];
	if( t < 0xA1 ){
		*pErr = ICV_ILLEGAL_SEQ;
		*pG0 = 1;
		return 0;
	}
	if( t < 0xFF ){
		cp = PH7_Gb2312ToUni((int)l - 0x80,(int)t - 0x80);
	}
	if( cp == 0 ){
		*pErr = ICV_ILLEGAL_SEQ;
		*pG0 = 2;
		return 0;
	}
	*pCp = cp;
	return 2;
}
/*
 * IcvDecode() for BIG5. 0x80 is itself; 0x81..0xA0 and 0xFA..0xFF are refused
 * alone; a lead refuses itself alone before a trail outside 0x40..0x7E and
 * 0xA1..0xFE, and the pair whole when it names nothing.
 */
static int IcvDecodeBig5(const unsigned char *z,int n,sxu32 *pCp,int *pErr,int *pG0)
{
	unsigned int l = z[0],t;
	sxu32 cp;
	if( l <= 0x80 ){
		*pCp = l;
		return 1;
	}
	if( l < 0xA1 || l > 0xF9 ){
		*pErr = ICV_ILLEGAL_SEQ;
		*pG0 = 1;
		return 0;
	}
	if( n < 2 ){
		*pErr = ICV_ILLEGAL_CHAR;
		return 0;
	}
	t = z[1];
	if( !((t >= 0x40 && t <= 0x7E) || (t >= 0xA1 && t <= 0xFE)) ){
		*pErr = ICV_ILLEGAL_SEQ;
		*pG0 = 1;
		return 0;
	}
	cp = PH7_Big5ToUni((int)l,(int)t);
	if( cp == 0 ){
		*pErr = ICV_ILLEGAL_SEQ;
		*pG0 = 2;
		return 0;
	}
	*pCp = cp;
	return 2;
}
/*
 * IcvDecode() for ISO-2022-KR. A byte above 0x7F is refused; the header is
 * skipped (and its prefix at the end is an incomplete character); SO and SI
 * switch the set. In KS X 1001 a lone last byte is an incomplete character
 * whatever it is; a lead outside 0x21..0x7D, or row 0x49, a trail outside
 * 0x21..0x7E, or a pair naming nothing, is refused -- every refusal one byte,
 * the set kept.
 */
static int IcvDecodeIso2022Kr(const unsigned char *z,int n,sxu32 *pCp,int *pErr,int *pG0)
{
	unsigned int c = z[0],t;
	sxu32 cp;
	if( c > 0x7F ){
		*pErr = ICV_ILLEGAL_SEQ;
		return 0;
	}
	if( c == 0x1B ){
		if( n < 2 || (z[1] == '$' && (n < 3 || (z[2] == ')' && n < 4))) ){
			*pErr = ICV_ILLEGAL_CHAR;
			return 0;
		}
		if( z[1] == '$' && z[2] == ')' && z[3] == 'C' ){
			*pCp = ICV_NOCHAR;
			*pErr = ICV_SHIFTED;
			return 4;
		}
	}else if( c == 0x0E || c == 0x0F ){
		*pG0 = c == 0x0E ? 1 : 0;
		*pCp = ICV_NOCHAR;
		*pErr = ICV_SHIFTED;
		return 1;
	}
	if( *pG0 == 0 ){
		*pCp = c;
		return 1;
	}
	if( n < 2 ){
		*pErr = ICV_ILLEGAL_CHAR;   /* (asked before the lead is judged) */
		return 0;
	}
	if( c <= 0x20 || c >= 0x7E || c == 0x49 ){
		*pErr = ICV_ILLEGAL_SEQ;
		return 0;
	}
	t = z[1];
	if( t <= 0x20 || t >= 0x7F ){
		*pErr = ICV_ILLEGAL_SEQ;
		return 0;
	}
	cp = (c == 0x22 && t == 0x68) ? 0x327E : PH7_MbKrCell(c | 0x80,t | 0x80);
	if( cp == 0 ){
		*pErr = ICV_ILLEGAL_SEQ;
		return 0;
	}
	*pCp = cp;
	return 2;
}
/*
 * JOHAB's jamo fields: what each 5-bit value of the initial, medial and final
 * field stands for (-1 refused, 0 the fill), the compatibility jamo a lone
 * initial or final is, and the bits each one is written as.
 */
static const signed char aJohabInit[32] = { -1,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,
	-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1 };
static const signed char aJohabMid[32] = { -1,-1,0,1,2,3,4,5,-1,-1,6,7,8,9,10,11,-1,-1,12,13,14,15,16,17,
	-1,-1,18,19,20,21,-1,-1 };
static const signed char aJohabFinal[32] = { -1,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,-1,17,18,19,20,21,
	22,23,24,25,26,27,-1,-1 };
static const sxu16 aJohabInitUcs[19] = { 0x3131,0x3132,0x3134,0x3137,0x3138,0x3139,0x3141,0x3142,0x3143,
	0x3145,0x3146,0x3147,0x3148,0x3149,0x314A,0x314B,0x314C,0x314D,0x314E };
/* a final that is not also an initial; 0 where the jamo is written as its initial */
static const sxu16 aJohabFinalUcs[27] = { 0,0,0x3133,0,0x3135,0x3136,0,0,0x313A,0x313B,0x313C,0x313D,0x313E,
	0x313F,0x3140,0,0,0x3144,0,0,0,0,0,0,0,0,0 };
static const sxu16 aJohabInitBit[19] = { 0x8800,0x8C00,0x9000,0x9400,0x9800,0x9C00,0xA000,0xA400,0xA800,
	0xAC00,0xB000,0xB400,0xB800,0xBC00,0xC000,0xC400,0xC800,0xCC00,0xD000 };
static const sxu16 aJohabMidBit[21] = { 0x060,0x080,0x0A0,0x0C0,0x0E0,0x140,0x160,0x180,0x1A0,0x1C0,0x1E0,
	0x240,0x260,0x280,0x2A0,0x2C0,0x2E0,0x340,0x360,0x380,0x3A0 };
static const unsigned char aJohabFinalBit[28] = { 1,2,3,4,5,6,7,8,9,0xA,0xB,0xC,0xD,0xE,0xF,0x10,0x11,0x13,
	0x14,0x15,0x16,0x17,0x18,0x19,0x1A,0x1B,0x1C,0x1D };
/* A KS X 1001 cell (row/cell 0x21..0x7E) under EUC-KR's table, U+327E's included. */
static sxu32 IcvKsCell(unsigned int iRow,unsigned int iCell)
{
	if( iRow == 0x22 && iCell == 0x68 ){
		return 0x327E;
	}
	return PH7_MbKrCell(iRow | 0x80,iCell | 0x80);
}
/*
 * IcvDecode() for JOHAB. 0x5C is the won sign. A lead outside 0x84..0xD3,
 * 0xD9..0xDE, 0xE0..0xF9 is refused alone. A Hangul pair whose fields are not
 * a syllable, a lone jamo or a lone final is refused by its lead alone; a lone
 * final that is also an initial names nothing and is refused whole. A symbol or
 * hanja pair with a trail outside 0x31..0x7E, 0x91..0xFE -- or in a hole of
 * its row -- is refused by its lead alone, and a cell naming nothing whole.
 */
static int IcvDecodeJohab(const unsigned char *z,int n,sxu32 *pCp,int *pErr,int *pG0)
{
	unsigned int l = z[0],t,idx;
	sxu32 cp = 0;
	if( l < 0x80 ){
		*pCp = l == 0x5C ? 0x20A9 : l;
		return 1;
	}
	if( l > 0xF9 || l == 0xDF || l < 0x84 || (l > 0xD3 && l < 0xD9) ){
		goto alone;
	}
	if( n < 2 ){
		*pErr = ICV_ILLEGAL_CHAR;
		return 0;
	}
	t = z[1];
	idx = (l << 8) | t;
	if( l <= 0xD3 ){
		int i = aJohabInit[(idx & 0x7C00) >> 10];
		int m = aJohabMid[(idx & 0x03E0) >> 5];
		int f = aJohabFinal[idx & 0x1F];
		if( i < 0 || m < 0 || f < 0 ){
			goto alone;
		}
		if( i > 0 && m > 0 ){
			cp = (sxu32)(((i - 1) * 21 + (m - 1)) * 28 + f + 0xAC00);
		}else if( i > 0 && m == 0 && f == 0 ){
			cp = aJohabInitUcs[i - 1];
		}else if( i == 0 && m > 0 && f == 0 ){
			cp = (sxu32)(0x314E + m);
		}else if( i == 0 && m == 0 && f > 0 ){
			cp = aJohabFinalUcs[f - 1];
		}else{
			goto alone;
		}
	}else{
		unsigned int iRow,iCell;
		if( t < 0x31 || (t > 0x7E && t < 0x91) || t == 0xFF || (l == 0xD9 && t > 0xE8)
		 || (l == 0xDA && t > 0xA0 && t < 0xD4) || (l == 0xDE && t > 0xF1) ){
			goto alone;
		}
		iRow = (l <= 0xDE ? 0x21 + (l - 0xD9) * 2 : 0x4A + (l - 0xE0) * 2) + (t >= 0xA1 ? 1 : 0);
		iCell = t >= 0xA1 ? t - 0x80 : t <= 0x7E ? t - 0x10 : t - 0x22;
		cp = IcvKsCell(iRow,iCell);
	}
	if( cp == 0 ){
		*pErr = ICV_ILLEGAL_SEQ;
		*pG0 = 2;
		return 0;
	}
	*pCp = cp;
	return 2;
alone:
	*pErr = ICV_ILLEGAL_SEQ;
	*pG0 = 1;
	return 0;
}
/*
 * IcvDecode() for GBK. 0x80 is the euro and 0xFF is refused alone; a lead
 * refuses itself alone before a trail under 0x40 (0xFE before one over 0xA0
 * too), and the pair whole when it names nothing.
 */
static int IcvDecodeGbk(const unsigned char *z,int n,sxu32 *pCp,int *pErr,int *pG0)
{
	unsigned int l = z[0],t;
	sxu32 cp;
	if( l < 0x80 ){
		*pCp = l;
		return 1;
	}
	if( l == 0x80 ){
		*pCp = 0x20AC;
		return 1;
	}
	if( l == 0xFF ){
		*pErr = ICV_ILLEGAL_SEQ;
		*pG0 = 1;
		return 0;
	}
	if( n < 2 ){
		*pErr = ICV_ILLEGAL_CHAR;
		return 0;
	}
	t = z[1];
	if( t < 0x40 || (l == 0xFE && t > 0xA0) ){
		/* (glibc's table stops at FE A0: past it the lead is refused alone) */
		*pErr = ICV_ILLEGAL_SEQ;
		*pG0 = 1;
		return 0;
	}
	cp = PH7_GbkToUni((int)l,(int)t);
	if( cp == 0 ){
		*pErr = ICV_ILLEGAL_SEQ;
		*pG0 = 2;
		return 0;
	}
	*pCp = cp;
	return 2;
}
/*
 * Shift_JIS lead/trail l,t as the JIS X 0208 row and cell (both + 0x20).
 */
static void IcvSjisToJis(unsigned int l,unsigned int t,int *piRow,int *piCell)
{
	int k = (l <= 0x9F) ? ((int)l - 0x81) * 2 : ((int)l - 0xC1) * 2;
	if( t >= 0x9F ){
		*piRow = k + 2 + 0x20; *piCell = (int)t - 0x9E + 0x20;
	}else{
		*piRow = k + 1 + 0x20; *piCell = (int)t - (t <= 0x7E ? 0x3F : 0x40) + 0x20;
	}
}
/*
 * JIS X 0208 row and cell (both + 0x20) as Shift_JIS lead/trail.
 */
static void IcvJisToSjis(int iRow,int iCell,int *piLead,int *piTrail)
{
	iRow -= 0x20;
	iCell -= 0x20;
	*piLead = (iRow + 1) / 2 + (iRow <= 62 ? 0x80 : 0xC0);
	if( iRow & 1 ){
		*piTrail = iCell + 0x3F >= 0x7F ? iCell + 0x40 : iCell + 0x3F;
	}else{
		*piTrail = iCell + 0x9E;
	}
}
/*
 * IcvDecode() for CP932, glibc's grammar: 0x80, 0xA0 and 0xFD..0xFF are
 * refused alone, every other high byte but the katakana leads; a trail out of
 * 0x40..0xFC (or 0x7F), or a pair in one of the gaps between the blocks,
 * refuses the lead alone; an unassigned cell inside a block refuses itself.
 */
static int IcvDecodeCp932(const unsigned char *z,int n,sxu32 *pCp,int *pErr,int *pG0)
{
	unsigned int l = z[0],t,k;
	int iRow,iCell;
	sxu32 cp;
	if( l < 0x80 ){
		*pCp = l;
		return 1;
	}
	if( l >= 0xA1 && l <= 0xDF ){
		*pCp = PH7_JisX0201KanaToUni((int)l);
		return 1;
	}
	if( l == 0x80 || l == 0xA0 || l >= 0xFD ){
		*pErr = ICV_ILLEGAL_SEQ;
		*pG0 = 1;
		return 0;
	}
	if( n < 2 ){
		*pErr = ICV_ILLEGAL_CHAR;
		return 0;
	}
	t = z[1];
	k = (l << 8) | t;
	if( t < 0x40 || t == 0x7F || t > 0xFC || (k > 0x84BE && k < 0x8740) || (k > 0x879C && k < 0x889F)
	 || (k > 0xEAA4 && k < 0xED40) || (k > 0xEEFC && k < 0xF040) || k > 0xFC4B ){
		*pErr = ICV_ILLEGAL_SEQ;
		*pG0 = 1;
		return 0;
	}
	if( l >= 0xF0 && l <= 0xF9 ){
		cp = 0xE000 + (l - 0xF0) * 188 + (t <= 0x7E ? t - 0x40 : t - 0x41);
	}else if( l == 0x87 || l >= 0xED ){
		cp = PH7_Cp932ExtToUni((int)l,(int)t);
	}else{
		cp = PH7_Cp932OverToUni((int)l,(int)t);
		if( cp == 0 ){
			IcvSjisToJis(l,t,&iRow,&iCell);
			cp = PH7_JisX0208ToUni(iRow,iCell);
		}
	}
	if( cp == 0 ){
		*pErr = ICV_ILLEGAL_SEQ;
		*pG0 = 2;
		return 0;
	}
	*pCp = cp;
	return 2;
}
#include "builtin_iconv_ibm943.h"
/* IcvDecode() for IBM943: its byte table, then CP932's pairs but where they
 * differ -- and a refused pair is refused two bytes long. */
static int IcvDecodeIbm943(const unsigned char *z,int n,sxu32 *pCp,int *pErr,int *pG0)
{
	unsigned int v = aIcvIbm943Sb[z[0]],k;
	int iLo = 0,iHi = PH7_ICV_IBM943_NPAIR - 1;
	if( v == 0xFFFF ){
		*pErr = ICV_ILLEGAL_SEQ;
		*pG0 = 1;
		return 0;
	}
	if( v != 0xFFFE ){
		*pCp = v;
		return 1;
	}
	if( n < 2 ){
		*pErr = ICV_ILLEGAL_CHAR;
		return 0;
	}
	k = (unsigned int)z[0] << 8 | z[1];
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		if( aIcvIbm943Pair[2 * iMid] == k ){
			if( aIcvIbm943Pair[2 * iMid + 1] == 0 ){
				break;
			}
			*pCp = aIcvIbm943Pair[2 * iMid + 1];
			return 2;
		}
		if( aIcvIbm943Pair[2 * iMid] < k ){
			iLo = iMid + 1;
		}else{
			iHi = iMid - 1;
		}
	}
	if( iLo > iHi && IcvDecodeCp932(z,2,pCp,pErr,pG0) == 2 ){
		return 2;
	}
	*pErr = ICV_ILLEGAL_SEQ;
	*pG0 = 2;
	return 0;
}
#include "builtin_iconv_hkscs.h"
/* IcvDecode() for BIG5-HKSCS: its byte table, its pairs where BIG5's differ,
 * else BIG5's grammar; a two-character cell answers its first character for
 * the lead byte and parks the second for the trail's call. */
static int IcvDecodeHkscs(const unsigned char *z,int n,sxu32 *pCp,int *pErr,int *pG0)
{
	unsigned int v,k;
	int iLo = 0,iHi = PH7_ICV_HK_NPAIR - 1;
	if( (unsigned int)*pG0 & ICV_HK_PEND ){
		*pCp = (unsigned int)*pG0 & 0x1FFFFF;
		*pG0 = 0;
		return 1;
	}
	v = aIcvHkSb[z[0]];
	if( v == 0xFFFF ){
		*pErr = ICV_ILLEGAL_SEQ;
		*pG0 = 1;
		return 0;
	}
	if( v != 0xFFFE ){
		*pCp = v;
		return 1;
	}
	if( n < 2 ){
		*pErr = ICV_ILLEGAL_CHAR;
		return 0;
	}
	k = (unsigned int)z[0] << 8 | z[1];
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		if( aIcvHkPair[2 * iMid] == k ){
			sxu32 w = aIcvHkPair[2 * iMid + 1];
			if( w <= 1 ){
				*pErr = ICV_ILLEGAL_SEQ;
				*pG0 = w ? 1 : 2;
				return 0;
			}
			if( w & 0x80000000u ){
				sxu32 m = w & 0xFF;
				*pCp = aIcvHkMulti[2 * m];
				*pG0 = (int)(ICV_HK_PEND | aIcvHkMulti[2 * m + 1]);
				return 1;
			}
			*pCp = w;
			return 2;
		}
		if( aIcvHkPair[2 * iMid] < k ){
			iLo = iMid + 1;
		}else{
			iHi = iMid - 1;
		}
	}
	return IcvDecodeBig5(z,2,pCp,pErr,pG0);
}
/* BIG5-HKSCS's bytes for one character: its own where they differ from BIG5's. */
static int IcvHkscsEncode(sxu32 cp,unsigned char *zOut)
{
	int iLo = 0,iHi = PH7_ICV_HK_NENC - 1,iRow,iCell;
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		if( aIcvHkEnc[2 * iMid] == cp ){
			sxu32 v = aIcvHkEnc[2 * iMid + 1];
			if( v == 0xFFFF ){
				return 0;
			}
			if( v <= 0xFF ){
				zOut[0] = (unsigned char)v;
				return 1;
			}
			zOut[0] = (unsigned char)(v >> 8);
			zOut[1] = (unsigned char)(v & 0xFF);
			return 2;
		}
		if( aIcvHkEnc[2 * iMid] < cp ){
			iLo = iMid + 1;
		}else{
			iHi = iMid - 1;
		}
	}
	if( cp <= 0x80 ){
		zOut[0] = (unsigned char)cp;
		return 1;
	}
	if( !PH7_Big5FromUni(cp,&iRow,&iCell) ){
		return 0;
	}
	zOut[0] = (unsigned char)iRow;
	zOut[1] = (unsigned char)iCell;
	return 2;
}
/* The cell a held Ê/ê and a following mark make, 0 for none. */
static int IcvHkCombo(sxu32 h,sxu32 cp,unsigned char *zOut)
{
	int m;
	for( m = 0 ; m < PH7_ICV_HK_NMULTI ; m++ ){
		if( aIcvHkMulti[2 * m] == h && aIcvHkMulti[2 * m + 1] == cp ){
			int k;
			for( k = 0 ; k < PH7_ICV_HK_NPAIR ; k++ ){
				if( aIcvHkPair[2 * k + 1] == (0x80000000u | (sxu32)m) ){
					zOut[0] = (unsigned char)(aIcvHkPair[2 * k] >> 8);
					zOut[1] = (unsigned char)(aIcvHkPair[2 * k] & 0xFF);
					return 2;
				}
			}
		}
	}
	return 0;
}
#include "builtin_iconv_cns.h"
/*
 * IcvDecode() for ISO-2022-CN, glibc's grammar: a byte from 0x7F up is refused
 * alone; an escape short of what it could be is an incomplete character; the
 * three designations shift nothing (one inside SO does not change the set SO
 * already chose); `ESC N` reads a plane-2 pair whatever was designated, and a
 * bad one is refused two bytes long; any other escape is the byte ESC in ASCII.
 * Inside SO everything is a pair of 0x21..0x7E, else refused alone.
 */
static int IcvDecodeIso2022Cn(const unsigned char *z,int n,sxu32 *pCp,int *pErr,int *pG0)
{
	unsigned int c = z[0],c2;
	int st = *pG0 & 0xFFFF,set = st & 3;
	sxu32 cp = 0;
	if( c >= 0x7F ){
		goto refused;
	}
	if( c == 0x1B ){
		if( n < 2 || (z[1] == '$' && (n < 3 || ((z[2] == ')' || z[2] == '*') && n < 4))) ){
			*pErr = ICV_ILLEGAL_CHAR;
			return 0;
		}
		if( z[1] == '$' && ((z[2] == ')' && (z[3] == 'A' || z[3] == 'G')) || (z[2] == '*' && z[3] == 'H')) ){
			if( z[2] == ')' ){
				st = (st & ~ICV_CN_SODES) | (z[3] == 'A' ? 4 : 8);
			}
			*pG0 = st;
			*pErr = ICV_SHIFTED;
			return 4;
		}
		if( z[1] == 'N' ){
			if( n < 4 ){
				*pErr = ICV_ILLEGAL_CHAR;
				return 0;
			}
			if( z[2] >= 0x21 && z[2] <= 0x7E && z[3] >= 0x21 && z[3] <= 0x7E ){
				cp = aIcvCns2[(z[2] - 0x21) * 94 + (z[3] - 0x21)];
			}
			if( cp == 0 ){
				*pErr = ICV_ILLEGAL_SEQ;
				*pG0 = st | (2 << 16);
				return 0;
			}
			*pG0 = st;
			*pCp = cp;
			return 4;
		}
	}else if( c == 0x0E ){
		*pG0 = (st & ~3) | ((st & ICV_CN_SODES) == 8 ? 2 : 1);
		*pErr = ICV_SHIFTED;
		return 1;
	}else if( c == 0x0F ){
		*pG0 = st & ~3;
		*pErr = ICV_SHIFTED;
		return 1;
	}
	*pG0 = st;
	if( set == 0 ){
		*pCp = c;
		return 1;
	}
	if( c < 0x21 || c > (set == 1 ? 0x77u : 0x7Du) ){
		goto refused;   /* glibc judges the row (GB 2312 ends at 0x77, plane 1 at
		                 * 0x7D) before it asks for a second byte */
	}
	if( n < 2 ){
		*pErr = ICV_ILLEGAL_CHAR;
		return 0;
	}
	c2 = z[1];
	if( c2 >= 0x21 && c2 <= 0x7E ){
		cp = set == 1 ? PH7_Gb2312ToUni((int)c,(int)c2) : aIcvCns1[(c - 0x21) * 94 + (c2 - 0x21)];
	}
	if( cp == 0 ){
		goto refused;
	}
	*pCp = cp;
	return 2;
refused:
	*pErr = ICV_ILLEGAL_SEQ;
	*pG0 = st | (1 << 16);
	return 0;
}
/* cp's 7-bit cell in CNS 11643 plane iPlane, 0 for none. */
static int IcvCnPlane(sxu32 cp,int iPlane,unsigned char *zOut)
{
	int iLo = 0,iHi = PH7_ICV_CNS_NENC - 1;
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		sxu32 k = aIcvCnsEnc[2 * iMid],v = aIcvCnsEnc[2 * iMid + 1];
		if( k == cp && (int)(v >> 16) == iPlane ){
			zOut[0] = (unsigned char)((v >> 8) & 0xFF);
			zOut[1] = (unsigned char)(v & 0xFF);
			return 1;
		}
		if( k < cp || (k == cp && (int)(v >> 16) < iPlane) ){
			iLo = iMid + 1;
		}else{
			iHi = iMid - 1;
		}
	}
	return 0;
}
static int IcvCnGb(sxu32 cp,unsigned char *zOut)
{
	int iRow,iCell;
	if( !PH7_Gb2312FromUni(cp,&iRow,&iCell) ){
		return 0;
	}
	zOut[0] = (unsigned char)iRow;
	zOut[1] = (unsigned char)iCell;
	return 1;
}
/* The set (1 GB 2312, 2 plane 1, 3 plane 2) and 7-bit cell glibc writes cp in
 * from state st, 0 for none: the SO set in use first (GB 2312 unless plane 1
 * is designated and not shifted away from), then plane 2, then the other. */
static int IcvCnCell(sxu32 cp,int st,unsigned char *zOut)
{
	int used;
	if( (st & 3) == 1 || (st & ICV_CN_SODES) != 8 ){
		if( IcvCnGb(cp,zOut) ){
			return 1;
		}
		used = 1;
	}else{
		if( IcvCnPlane(cp,1,zOut) ){
			return 2;
		}
		used = 2;
	}
	if( IcvCnPlane(cp,2,zOut) ){
		return 3;
	}
	if( used == 1 ){
		return IcvCnPlane(cp,1,zOut) ? 2 : 0;
	}
	return IcvCnGb(cp,zOut) ? 1 : 0;
}
/*
 * ISO-2022-CN's writer, part by part as glibc writes it -- SI before ASCII, a
 * designation, SO or `ESC N`, the pair -- each kept when it fits (pnLeft 0:
 * no limit). Answers 1, 0 when cp has no cell, -1 when a part did not fit.
 * A newline drops the designations. glibc writes escapes only when the set
 * CHANGES, and SO only from ASCII: plane 2's `ESC N` leaves its set at plane
 * 2, so a second plane-2 character goes out bare, and SO is skipped after it.
 */
static int IcvCnPut(SyBlob *pOut,sxu32 cp,int *pG0,sxi64 *pnLeft)
{
	int st = *pG0 & 0xFFFF,used;
	unsigned char z[2];
#define CN_ROOM(N) (pnLeft == 0 || *pnLeft >= (N))
#define CN_TAKE(N) do{ if( pnLeft ){ *pnLeft -= (N); } }while(0)
	if( cp < 0x80 ){
		if( st & 3 ){
			if( !CN_ROOM(1) ){
				return -1;
			}
			SyBlobAppend(pOut,"\017",1);
			CN_TAKE(1);
			st &= ~3;
			*pG0 = st;
		}
		if( !CN_ROOM(1) ){
			return -1;
		}
		z[0] = (unsigned char)cp;
		SyBlobAppend(pOut,z,1);
		CN_TAKE(1);
		if( cp == '\n' ){
			st &= ~(ICV_CN_SODES | ICV_CN_SS2);
		}
		*pG0 = st;
		return 1;
	}
	used = IcvCnCell(cp,st,z);
	if( used == 0 ){
		return 0;
	}
	if( used == (st & 3) ){
		/* the same set: no escape at all */
	}else if( used == 3 ){
		if( !(st & ICV_CN_SS2) ){
			if( !CN_ROOM(4) ){
				return -1;
			}
			SyBlobAppend(pOut,"\033$*H",4);
			CN_TAKE(4);
			st |= ICV_CN_SS2;
			*pG0 = st;
		}
		if( !CN_ROOM(2) ){
			return -1;
		}
		SyBlobAppend(pOut,"\033N",2);
		CN_TAKE(2);
	}else{
		int want = used == 1 ? 4 : 8;
		if( (st & ICV_CN_SODES) != want ){
			if( !CN_ROOM(4) ){
				return -1;
			}
			SyBlobAppend(pOut,used == 1 ? "\033$)A" : "\033$)G",4);
			CN_TAKE(4);
			st = (st & ~ICV_CN_SODES) | want;
			*pG0 = st;
		}
		if( (st & 3) == 0 ){
			if( !CN_ROOM(1) ){
				return -1;
			}
			SyBlobAppend(pOut,"\016",1);
			CN_TAKE(1);
			/* (glibc moves its set only once the pair is written: an SO the
			 * pair does not fit after is written again next time) */
		}
	}
	if( !CN_ROOM(2) ){
		return -1;
	}
	SyBlobAppend(pOut,z,2);
	CN_TAKE(2);
	*pG0 = (st & ~3) | used;
	return 1;
#undef CN_ROOM
#undef CN_TAKE
}
/* IBM943's bytes for cp: its own where they differ from CP932's. */
static int IcvIbm943Encode(sxu32 cp,unsigned char *zOut)
{
	int iLo = 0,iHi = PH7_ICV_IBM943_NENC - 1;
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		if( aIcvIbm943Enc[2 * iMid] == cp ){
			unsigned int v = aIcvIbm943Enc[2 * iMid + 1];
			if( v == 0xFFFF ){
				return 0;
			}
			if( v <= 0xFF ){
				zOut[0] = (unsigned char)v;
				return 1;
			}
			zOut[0] = (unsigned char)(v >> 8);
			zOut[1] = (unsigned char)(v & 0xFF);
			return 2;
		}
		if( aIcvIbm943Enc[2 * iMid] < cp ){
			iLo = iMid + 1;
		}else{
			iHi = iMid - 1;
		}
	}
	return PH7_Cp932Encode(cp,zOut);
}
/*
 * IcvDecode() for EUC-JP-MS, glibc's grammar. A lead before a bad trail is
 * refused alone, a two-byte cell with no character whole (but after 0xA0); a
 * single shift 0x8E before a byte over 0xDF writes U+FFFD under //IGNORE and
 * is refused two long; a three-byte cell with no character is refused whole.
 */
static int IcvDecodeEucJpMs(const unsigned char *z,int n,sxu32 *pCp,int *pErr,int *pG0)
{
	unsigned int l = z[0],t,b;
	sxu32 cp = 0;
	int nSkip = 1;
	if( l < 0x8E || (l >= 0x90 && l <= 0x9F) ){
		*pCp = l;
		return 1;
	}
	if( l == 0xFF ){
		goto refused;
	}
	if( n < 2 ){
		*pErr = ICV_ILLEGAL_CHAR;
		return 0;
	}
	t = z[1];
	if( l == 0x8E ){
		if( t < 0xA1 ){
			goto refused;
		}
		if( t > 0xDF ){
			nSkip = 2 | ICV_SKIP_FFFD;
			goto refused;
		}
		*pCp = PH7_JisX0201KanaToUni((int)t);
		return 2;
	}
	if( l == 0x8F ){
		if( t < 0xA1 ){
			goto refused;
		}
		if( n < 3 ){
			*pErr = ICV_ILLEGAL_CHAR;
			return 0;
		}
		b = z[2];
		if( b < 0xA1 || b == 0xFF || t == 0xFF ){
			nSkip = 3;
			goto refused;
		}
		if( t >= 0xF5 ){
			cp = 0xE3AC + (t - 0xF5) * 94 + (b - 0xA1);
		}else if( (t == 0xF3 && b >= 0xF3) || t == 0xF4 ){
			cp = PH7_EucJpMsIbmToUni((int)((t - 0xF3) * 94 + b - 0xA1) - 0x52);
		}else if( t == 0xA2 && b == 0xC3 ){
			cp = 0xFFE4;
		}else{
			cp = PH7_JisX0212ToUni((int)t - 0x80,(int)b - 0x80);
		}
		if( cp == 0 ){
			nSkip = 3;
			goto refused;
		}
		*pCp = cp;
		return 3;
	}
	if( t < 0xA1 || t == 0xFF ){
		goto refused;
	}
	if( l >= 0xF5 ){
		cp = 0xE000 + (l - 0xF5) * 94 + (t - 0xA1);
	}else if( l == 0xAD ){
		cp = PH7_Cp932ExtToUni(0x87,(int)(t - 0xA1 < 0x3F ? t - 0xA1 + 0x40 : t - 0xA1 + 0x41));
	}else{
		int iLead,iTrail;
		IcvJisToSjis((int)l - 0x80,(int)t - 0x80,&iLead,&iTrail);
		cp = PH7_Cp932OverToUni(iLead,iTrail);
		if( cp == 0 ){
			cp = PH7_JisX0208ToUni((int)l - 0x80,(int)t - 0x80);
		}
	}
	if( cp != 0 ){
		*pCp = cp;
		return 2;
	}
	nSkip = l == 0xA0 ? 1 : 2;
refused:
	*pErr = ICV_ILLEGAL_SEQ;
	*pG0 = nSkip;
	return 0;
}
/*
 * IcvDecode() for GB18030. 0x80 and 0xFF are refused alone. A second byte that
 * is a digit makes a four-byte sequence: incomplete until all four are there,
 * refused three bytes long when the third is out of 0x81..0xFE and four long
 * when the fourth is not a digit or the sequence names nothing (0x85..0x8F,
 * past U+10FFFF). A pair whose trail is out of range is refused whole.
 */
static int IcvDecodeGb18030(const unsigned char *z,int n,sxu32 *pCp,int *pErr,int *pG0)
{
	unsigned int l = z[0],t;
	sxu32 cp = 0;
	int nSkip = 2;
	if( l < 0x80 ){
		*pCp = l;
		return 1;
	}
	if( l == 0x80 || l == 0xFF ){
		nSkip = 1;
		goto refused;
	}
	if( n < 2 ){
		*pErr = ICV_ILLEGAL_CHAR;
		return 0;
	}
	t = z[1];
	if( t >= 0x30 && t <= 0x39 ){
		sxu32 idx;
		if( n < 4 ){
			*pErr = ICV_ILLEGAL_CHAR;
			return 0;
		}
		if( z[2] < 0x81 || z[2] > 0xFE ){
			nSkip = 3;
			goto refused;
		}
		nSkip = 4;
		if( z[3] < 0x30 || z[3] > 0x39 ){
			goto refused;
		}
		idx = (((l - 0x81) * 10 + (t - 0x30)) * 126 + (z[2] - 0x81)) * 10 + (z[3] - 0x30);
		if( l <= 0x84 ){
			cp = idx < 39420 ? PH7_Gb18030FourToUni(idx) : 0;
		}else if( l >= 0x90 ){
			idx -= (0x90 - 0x81) * 12600;
			cp = idx <= 0xFFFFF ? 0x10000 + idx : 0;
		}
		if( cp == 0 ){
			goto refused;
		}
		*pCp = cp;
		return 4;
	}
	cp = PH7_Gb18030TwoToUni((int)l,(int)t);
	if( cp == 0 ){
		goto refused;
	}
	*pCp = cp;
	return 2;
refused:
	*pErr = ICV_ILLEGAL_SEQ;
	*pG0 = nSkip;
	return 0;
}
#endif
static int IcvDecode(const unsigned char *z,int n,int iEnc,sxu32 *pCp,int *pErr,int *pG0)
{
	static const struct { unsigned char iLow,iHigh; int nSeq; sxu32 iMin; } aLead[] = {
		{ 0xC2,0xDF,2,0x80       },
		{ 0xE0,0xEF,3,0x800      },
		{ 0xF0,0xF7,4,0x10000    },
		{ 0xF8,0xFB,5,0x200000   },
		{ 0xFC,0xFD,6,0x4000000  }
	};
	unsigned int c = z[0];
	int i,k;
	if( iEnc == ICV_LATIN1 ){
		*pCp = c;
		return 1;
	}
	if( iEnc == ICV_ASCII ){
		if( c > 0x7F ){
			*pErr = ICV_ILLEGAL_SEQ;
			return 0;
		}
		*pCp = c;
		return 1;
	}
	if( IcvIsWide(iEnc) ){
		return IcvDecodeWide(z,n,iEnc,pCp,pErr,pG0);
	}
	if( IcvIsUtf7(iEnc) ){
		return IcvDecodeUtf7(z,n,pCp,pErr,pG0,iEnc == ICV_UTF7IMAP);
	}
#ifdef PH7_ENABLE_JIS
	if( IcvIsKr(iEnc) ){
		return IcvDecodeKr(z,n,iEnc,pCp,pErr,pG0);
	}
	if( iEnc == ICV_SJIS ){
		return IcvDecodeSjis(z,n,pCp,pErr,pG0);
	}
	if( iEnc == ICV_EUCJP ){
		return IcvDecodeEucJp(z,n,pCp,pErr,pG0);
	}
	if( iEnc == ICV_EUCCN ){
		return IcvDecodeEucCn(z,n,pCp,pErr,pG0);
	}
	if( iEnc == ICV_BIG5 ){
		return IcvDecodeBig5(z,n,pCp,pErr,pG0);
	}
	if( iEnc == ICV_ISO2022KR ){
		return IcvDecodeIso2022Kr(z,n,pCp,pErr,pG0);
	}
	if( iEnc == ICV_JOHAB ){
		return IcvDecodeJohab(z,n,pCp,pErr,pG0);
	}
	if( iEnc == ICV_GBK ){
		return IcvDecodeGbk(z,n,pCp,pErr,pG0);
	}
	if( iEnc == ICV_GB18030 ){
		return IcvDecodeGb18030(z,n,pCp,pErr,pG0);
	}
	if( iEnc == ICV_CP932 ){
		return IcvDecodeCp932(z,n,pCp,pErr,pG0);
	}
	if( iEnc == ICV_EUCJPMS ){
		return IcvDecodeEucJpMs(z,n,pCp,pErr,pG0);
	}
	if( iEnc == ICV_IBM943 ){
		return IcvDecodeIbm943(z,n,pCp,pErr,pG0);
	}
	if( iEnc == ICV_BIG5HKSCS ){
		return IcvDecodeHkscs(z,n,pCp,pErr,pG0);
	}
	if( iEnc == ICV_ISO2022CN ){
		return IcvDecodeIso2022Cn(z,n,pCp,pErr,pG0);
	}
#endif
	if( IcvIsPage(iEnc) ){
		sxu32 cp = PH7_MbPageDecode(iEnc - ICV_PAGE0,(unsigned char)c);
		if( cp == 0xFFFFFFFF ){
			/* a byte the page leaves undefined */
			*pErr = ICV_ILLEGAL_SEQ;
			return 0;
		}
		*pCp = cp;
		return 1;
	}
#ifdef PH7_ENABLE_JIS
	if( iEnc == ICV_ISO2022JP ){
		sxu32 cp;
		if( c == 0x1B ){
			/* An escape needs three bytes before it can be told from an
			 * unrecognised one, so two bytes at the end of the input are an
			 * INCOMPLETE character rather than an illegal sequence -- which is
			 * what makes a truncated shift refuse even under //IGNORE. */
			if( n < 3 ){
				*pErr = ICV_ILLEGAL_CHAR;
				return 0;
			}
			if( z[1] == '(' && (z[2] == 'B' || z[2] == 'J') ){
				*pG0 = z[2] == 'B' ? ICV_G0_ASCII : ICV_G0_ROMAN;
				*pCp = ICV_NOCHAR;
				*pErr = ICV_SHIFTED;
				return 3;
			}
			if( z[1] == '$' && (z[2] == 'B' || z[2] == '@') ){
				/* The 1978 and 1983 spellings name the same cells. */
				*pG0 = ICV_G0_KANJI;
				*pCp = ICV_NOCHAR;
				*pErr = ICV_SHIFTED;
				return 3;
			}
			/* Anything else is not a shift at all: 0x1B is below 0x21, so it
			 * falls into the pass-through arm below and comes out as U+001B
			 * with the two bytes after it read in whatever set is current. */
		}
		if( c > 0x7F ){
			*pErr = ICV_ILLEGAL_SEQ;
			return 0;
		}
		if( *pG0 == ICV_G0_ASCII || c < 0x21 || c == 0x7F ){
			/* The controls, the space and DEL sit outside every shifted set
			 * and are read as themselves wherever the converter stands. */
			*pCp = c;
			return 1;
		}
		if( *pG0 == ICV_G0_ROMAN ){
			*pCp = PH7_JisX0201RomanToUni((int)c);
			return 1;
		}
		if( n < 2 ){
			*pErr = ICV_ILLEGAL_CHAR;
			return 0;
		}
		cp = PH7_JisX0208ToUni((int)c,(int)z[1]);
		if( cp == 0 ){
			*pErr = ICV_ILLEGAL_SEQ;
			return 0;
		}
		*pCp = cp;
		return 2;
	}
#endif /* PH7_ENABLE_JIS */
	if( c < 0x80 ){
		*pCp = c;
		return 1;
	}
	for( k = 0 ; k < (int)SX_ARRAYSIZE(aLead) ; ++k ){
		int nSeq;
		sxu32 cp;
		if( c < aLead[k].iLow || c > aLead[k].iHigh ){
			continue;
		}
		nSeq = aLead[k].nSeq;
		cp = c & (sxu32)(0x7F >> nSeq);
		for( i = 1 ; i < nSeq ; ++i ){
			if( i >= n ){
				/* Ran out mid-sequence with everything so far valid: php's
				 * "incomplete multibyte character", not its "illegal" one. */
				*pErr = ICV_ILLEGAL_CHAR;
				return 0;
			}
			if( (z[i] & 0xC0) != 0x80 ){
				*pErr = ICV_ILLEGAL_SEQ;
				return 0;
			}
			cp = (cp << 6) | (sxu32)(z[i] & 0x3F);
		}
		if( cp < aLead[k].iMin || (cp >= 0xD800 && cp <= 0xDFFF) ){
			*pErr = ICV_ILLEGAL_SEQ;   /* overlong, or a lone surrogate */
			return 0;
		}
		*pCp = cp;
		return nSeq;
	}
	*pErr = ICV_ILLEGAL_SEQ;
	return 0;
}

/*
 * What a wide encoding is: its unit, whether it reads and writes a byte-order
 * mark, its byte order without one, the largest code point it holds -- UTF-16
 * by surrogate pairs, UCS-2 only the BMP -- and whether a surrogate code point
 * is a character to it. Only UCS-4's is: glibc reads and writes those values
 * like any other, so they travel between the two UCS-4 spellings and are
 * refused by whatever else has to write one. The others refuse a surrogate
 * both ways, and writing one is an illegal sequence //TRANSLIT does not
 * replace (//IGNORE still drops it).
 */
static const struct IcvWide {
	unsigned char nUnit,bMark,bLe,bPairs,bSurrogates;
	sxu32 iMax;
} aIcvWide[] = {
	{ 2,1,1,1,0,0x10FFFF },   /* UTF-16 */
	{ 2,0,1,1,0,0x10FFFF },   /* UTF-16LE */
	{ 2,0,0,1,0,0x10FFFF },   /* UTF-16BE */
	{ 4,1,1,0,0,0x10FFFF },   /* UTF-32 */
	{ 4,0,1,0,0,0x10FFFF },   /* UTF-32LE */
	{ 4,0,0,0,0,0x10FFFF },   /* UTF-32BE */
	{ 2,1,1,0,0,0xFFFF },     /* UNICODE: UCS-2 with a mark */
	{ 2,0,1,0,0,0xFFFF },     /* UCS-2 */
	{ 2,0,0,0,0,0xFFFF },     /* UCS-2BE */
	{ 4,0,0,0,1,0x7FFFFFFF }, /* UCS-4 */
	{ 4,0,1,0,1,0x7FFFFFFF }, /* UCS-4LE */
	{ 4,0,1,0,1,0xFFFFFFFF }  /* WCHAR_T (glibc's INTERNAL, little-endian here) */
};
#define IcvIsSurrogate(cp) ((cp) >= 0xD800 && (cp) <= 0xDFFF)
/* The state a marked encoding's decoder carries: no unit read yet, or the byte
 * order the mark (or its absence) settled. */
#define ICV_WIDE_START 0
#define ICV_WIDE_LE    1
#define ICV_WIDE_BE    2
/* One unit of nUnit bytes in the given order. */
static sxu32 IcvWideUnit(const unsigned char *z,int nUnit,int bLe)
{
	if( nUnit == 2 ){
		return bLe ? (sxu32)z[0] | ((sxu32)z[1] << 8) : ((sxu32)z[0] << 8) | (sxu32)z[1];
	}
	return bLe
		? (sxu32)z[0] | ((sxu32)z[1] << 8) | ((sxu32)z[2] << 16) | ((sxu32)z[3] << 24)
		: ((sxu32)z[0] << 24) | ((sxu32)z[1] << 16) | ((sxu32)z[2] << 8) | (sxu32)z[3];
}
/*
 * IcvDecode() for a wide encoding. A mark at the start is consumed and answers
 * ICV_NOCHAR, as a shift does; input that runs out inside a unit, or between a
 * high surrogate and the low one it needs, is the incomplete character.
 */
static int IcvDecodeWide(const unsigned char *z,int n,int iEnc,sxu32 *pCp,int *pErr,int *pG0)
{
	const struct IcvWide *pW = &aIcvWide[iEnc - ICV_WIDE0];
	int nUnit = pW->nUnit,bLe = pW->bLe;
	sxu32 u,lo;
	if( n < nUnit ){
		*pErr = ICV_ILLEGAL_CHAR;
		return 0;
	}
	if( pW->bMark ){
		if( *pG0 == ICV_WIDE_START ){
			if( IcvWideUnit(z,nUnit,0) == 0xFEFF ){
				*pG0 = ICV_WIDE_BE;
				*pCp = ICV_NOCHAR;
				*pErr = ICV_SHIFTED;
				return nUnit;
			}
			*pG0 = ICV_WIDE_LE;
			if( IcvWideUnit(z,nUnit,1) == 0xFEFF ){
				*pCp = ICV_NOCHAR;
				*pErr = ICV_SHIFTED;
				return nUnit;
			}
		}
		bLe = *pG0 == ICV_WIDE_LE;
	}
	u = IcvWideUnit(z,nUnit,bLe);
	if( pW->bPairs && u >= 0xD800 && u <= 0xDBFF ){
		if( n < 2 * nUnit ){
			*pErr = ICV_ILLEGAL_CHAR;
			return 0;
		}
		lo = IcvWideUnit(&z[nUnit],nUnit,bLe);
		if( lo < 0xDC00 || lo > 0xDFFF ){
			*pErr = ICV_ILLEGAL_SEQ;
			return 0;
		}
		*pCp = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
		return 2 * nUnit;
	}
	if( (IcvIsSurrogate(u) && !pW->bSurrogates) || u > pW->iMax ){
		*pErr = ICV_ILLEGAL_SEQ;
		return 0;
	}
	*pCp = u;
	return nUnit;
}
/* Append one unit of nUnit bytes in the given order. */
static void IcvWidePut(SyBlob *pOut,sxu32 u,int nUnit,int bLe)
{
	unsigned char z[4] = { 0,0,0,0 };
	int i;
	for( i = 0 ; i < nUnit ; ++i ){
		int iShift = 8 * (bLe ? i : nUnit - 1 - i);
		z[i] = (unsigned char)(u >> iShift);
	}
	SyBlobAppend(pOut,z,(sxu32)nUnit);
}

/*
 * Is cp one of Unicode's TAG characters (U+E0000..U+E007F)? glibc's converter
 * skeleton tests exactly this block when a target cannot hold a character, and
 * skips it -- no output, no error, transliteration or not -- so a language tag
 * vanishes from an ASCII or Latin-1 conversion instead of failing it. Its
 * ISO-2022-JP converter has no such skip, and no transliteration rule for the
 * block either, so the character is a failure there and `?` under //TRANSLIT.
 */
#define IcvIsTagChar(cp) (((cp) >> 7) == (0xE0000 >> 7))

/*
 * Write cp in iEnc when the encoding can hold it; 0 when it cannot. *pG0 is
 * the shift state, read and advanced for ISO-2022-JP and untouched by every
 * other code set.
 */
static const char zIcvU7B64[] =
	"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static const char zIcvU7ImapB64[] =
	"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+,";
/* What glibc's encoder writes as itself: RFC 2152's set D, SPACE, TAB, CR, LF. */
static int IcvU7EncDirect(sxu32 c,int bImap)
{
	if( bImap ){
		return c >= 0x20 && c <= 0x7E && c != '&';
	}
	return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')
		|| c == ' ' || c == '\t' || c == '\r' || c == '\n'
		|| c == '\'' || c == '(' || c == ')' || c == ',' || c == '-' || c == '.'
		|| c == '/' || c == ':' || c == '?';
}
/* One 16-bit unit into the open run: six bits a digit, the rest owed. */
static void IcvU7PutUnit(SyBlob *pOut,sxu32 u,int *pG0,int bImap)
{
	const char *zAlpha = bImap ? zIcvU7ImapB64 : zIcvU7B64;
	unsigned int st = (unsigned int)*pG0;
	unsigned int nb = st & 0xF;
	sxu32 acc = ((st >> 4) & 0xF);
	acc = (acc << 16) | (u & 0xFFFF);
	nb += 16;
	while( nb >= 6 ){
		SyBlobAppend(pOut,&zAlpha[(acc >> (nb - 6)) & 0x3F],1);
		nb -= 6;
	}
	acc &= (1u << nb) - 1;
	*pG0 = (int)(ICV_U7_B64 | nb | (acc << 4));
}
/* Close an open run: the owed bits as one last digit, zero-padded. */
static void IcvU7CloseRun(SyBlob *pOut,int *pG0,int bImap)
{
	unsigned int st = (unsigned int)*pG0;
	unsigned int nb = st & 0xF,acc = (st >> 4) & 0xF;
	if( nb > 0 ){
		SyBlobAppend(pOut,&(bImap ? zIcvU7ImapB64 : zIcvU7B64)[(acc << (6 - nb)) & 0x3F],1);
	}
	*pG0 = 0;
}
static int IcvEncodeDirect(SyBlob *pOut,sxu32 cp,int iEnc,int *pG0)
{
	unsigned char zEnc[6];
	int n = 0;
#ifdef PH7_ENABLE_JIS
	if( IcvIsKr(iEnc) ){
		/* EUC-KR also writes the C1 controls as themselves, the won sign into
		 * the fullwidth won's cell, and U+327E into A2E8; UHC is php's table */
		unsigned char l,t;
		if( cp < 0x80 || (iEnc == ICV_EUCKR && cp <= 0x9F) ){
			zEnc[0] = (unsigned char)cp;
			SyBlobAppend(pOut,zEnc,1);
			return 1;
		}
		if( iEnc == ICV_EUCKR && (cp == 0x20A9 || cp == 0x327E) ){
			zEnc[0] = cp == 0x20A9 ? 0xA3 : 0xA2;
			zEnc[1] = cp == 0x20A9 ? 0xDC : 0xE8;
			SyBlobAppend(pOut,zEnc,2);
			return 1;
		}
		if( !PH7_MbKrCellOf(cp,&l,&t) || (iEnc == ICV_EUCKR && (l < 0xA1 || t < 0xA1)) ){
			return IcvIsTagChar(cp);
		}
		zEnc[0] = l;
		zEnc[1] = t;
		SyBlobAppend(pOut,zEnc,2);
		return 1;
	}
	if( iEnc == ICV_SJIS ){
		/* The yen sign and the overline share 0x5C and 0x7E with ASCII's
		 * backslash and tilde; four characters php's mbstring folds into a
		 * neighbour's cell glibc refuses, and three fullwidth signs it does
		 * write into their halfwidth twins' cells. */
		int iRow,iCell,iByte;
		if( cp < 0x80 || cp == 0xA5 || cp == 0x203E ){
			zEnc[0] = (unsigned char)(cp == 0xA5 ? 0x5C : cp == 0x203E ? 0x7E : cp);
			SyBlobAppend(pOut,zEnc,1);
			return 1;
		}
		if( PH7_JisX0201KanaFromUni(cp,&iByte) ){
			zEnc[0] = (unsigned char)iByte;
			SyBlobAppend(pOut,zEnc,1);
			return 1;
		}
		if( cp == 0xAF || cp == 0x2225 || cp == 0xFF0D || cp == 0xFF5E ){
			return 0;
		}
		if( !PH7_JisX0208FromUni(cp,&iRow,&iCell) ){
			sxu32 cpAlt = cp == 0xFFE0 ? 0xA2 : cp == 0xFFE1 ? 0xA3 : cp == 0xFFE2 ? 0xAC : 0;
			if( cpAlt == 0 || !PH7_JisX0208FromUni(cpAlt,&iRow,&iCell) ){
				return IcvIsTagChar(cp);
			}
		}
		iRow -= 0x20;
		iCell -= 0x20;
		zEnc[0] = (unsigned char)((iRow + 1) / 2 + (iRow <= 62 ? 0x80 : 0xC0));
		if( iRow & 1 ){
			int iT = iCell + 0x3F;
			zEnc[1] = (unsigned char)(iT >= 0x7F ? iT + 1 : iT);
		}else{
			zEnc[1] = (unsigned char)(iCell + 0x9E);
		}
		SyBlobAppend(pOut,zEnc,2);
		return 1;
	}
	if( iEnc == ICV_EUCJP ){
		/* The yen sign and the overline into 0x5C and 0x7E as SJIS does, the
		 * C1 controls but the two single shifts as themselves, and JIS X 0208
		 * before JIS X 0212 -- where the fullwidth tilde, the macron and the
		 * numero sign live; the four folded characters and the fullwidth
		 * cent/pound/not signs glibc refuses here. */
		int iRow,iCell,iByte;
		if( cp < 0x80 || cp == 0xA5 || cp == 0x203E
		 || (cp >= 0x80 && cp <= 0x9F && cp != 0x8E && cp != 0x8F) ){
			zEnc[0] = (unsigned char)(cp == 0xA5 ? 0x5C : cp == 0x203E ? 0x7E : cp);
			SyBlobAppend(pOut,zEnc,1);
			return 1;
		}
		if( PH7_JisX0201KanaFromUni(cp,&iByte) ){
			zEnc[0] = 0x8E;
			zEnc[1] = (unsigned char)iByte;
			SyBlobAppend(pOut,zEnc,2);
			return 1;
		}
		if( PH7_JisX0208FromUni(cp,&iRow,&iCell) ){
			zEnc[0] = (unsigned char)(iRow | 0x80);
			zEnc[1] = (unsigned char)(iCell | 0x80);
			SyBlobAppend(pOut,zEnc,2);
			return 1;
		}
		if( PH7_JisX0212FromUni(cp,&iRow,&iCell) ){
			zEnc[0] = 0x8F;
			zEnc[1] = (unsigned char)(iRow | 0x80);
			zEnc[2] = (unsigned char)(iCell | 0x80);
			SyBlobAppend(pOut,zEnc,3);
			return 1;
		}
		return IcvIsTagChar(cp);
	}
	if( iEnc == ICV_EUCCN ){
		int iRow,iCell;
		if( cp < 0x80 ){
			zEnc[0] = (unsigned char)cp;
			SyBlobAppend(pOut,zEnc,1);
			return 1;
		}
		if( !PH7_Gb2312FromUni(cp,&iRow,&iCell) ){
			return IcvIsTagChar(cp);
		}
		zEnc[0] = (unsigned char)(iRow | 0x80);
		zEnc[1] = (unsigned char)(iCell | 0x80);
		SyBlobAppend(pOut,zEnc,2);
		return 1;
	}
	if( iEnc == ICV_EUCJPMS ){
		int n = PH7_EucJpMsEncode(cp,zEnc);
		if( n == 0 ){
			return IcvIsTagChar(cp);
		}
		SyBlobAppend(pOut,zEnc,(sxu32)n);
		return 1;
	}
	if( iEnc == ICV_ISO2022CN ){
		int r = IcvCnPut(pOut,cp,pG0,0);
		return r > 0 ? 1 : IcvIsTagChar(cp);
	}
	if( iEnc == ICV_BIG5HKSCS ){
		int n = IcvHkscsEncode(cp,zEnc);
		if( n == 0 ){
			return IcvIsTagChar(cp);
		}
		SyBlobAppend(pOut,zEnc,(sxu32)n);
		return 1;
	}
	if( iEnc == ICV_IBM943 ){
		int n = IcvIbm943Encode(cp,zEnc);
		if( n == 0 ){
			return IcvIsTagChar(cp);
		}
		SyBlobAppend(pOut,zEnc,(sxu32)n);
		return 1;
	}
	if( iEnc == ICV_CP932 ){
		int n = PH7_Cp932Encode(cp,zEnc);
		if( n == 0 ){
			return IcvIsTagChar(cp);
		}
		SyBlobAppend(pOut,zEnc,(sxu32)n);
		return 1;
	}
	if( iEnc == ICV_GB18030 ){
		int n = PH7_Gb18030Encode(cp,zEnc);
		if( n == 0 ){
			return 0;
		}
		SyBlobAppend(pOut,zEnc,(sxu32)n);
		return 1;
	}
	if( iEnc == ICV_GBK ){
		int iLead,iTrail;
		if( cp < 0x80 || cp == 0x20AC ){
			zEnc[0] = (unsigned char)(cp == 0x20AC ? 0x80 : cp);
			SyBlobAppend(pOut,zEnc,1);
			return 1;
		}
		if( !PH7_GbkFromUni(cp,&iLead,&iTrail) ){
			return IcvIsTagChar(cp);
		}
		zEnc[0] = (unsigned char)iLead;
		zEnc[1] = (unsigned char)iTrail;
		SyBlobAppend(pOut,zEnc,2);
		return 1;
	}
	if( iEnc == ICV_JOHAB ){
		/* a syllable by its fields; a modern jamo as its initial, vowel or
		 * lone final; the rest of KS X 1001 (symbols, hanja, the archaic jamo
		 * and the filler) two rows a lead; the won sign as 0x5C, which is
		 * why the backslash has no byte */
		unsigned int w = 0;
		unsigned char l,t;
		if( cp < 0x80 && cp != 0x5C ){
			zEnc[0] = (unsigned char)cp;
			SyBlobAppend(pOut,zEnc,1);
			return 1;
		}
		if( cp == 0x20A9 ){
			SyBlobAppend(pOut,"\\",1);
			return 1;
		}
		if( cp >= 0xAC00 && cp <= 0xD7A3 ){
			sxu32 k = cp - 0xAC00;
			w = aJohabInitBit[k / 588] + aJohabMidBit[(k / 28) % 21] + aJohabFinalBit[k % 28];
		}else if( cp >= 0x3131 && cp <= 0x3163 ){
			int j;
			if( cp >= 0x314F ){
				w = 0x8401 | aJohabMidBit[cp - 0x314F];
			}else{
				for( j = 0 ; j < 19 && aJohabInitUcs[j] != cp ; ++j ){}
				if( j < 19 ){
					w = aJohabInitBit[j] | 0x41;
				}else{
					for( j = 0 ; j < 27 && aJohabFinalUcs[j] != cp ; ++j ){}
					if( j < 27 ){
						w = 0x8440 | aJohabFinalBit[j + 1];
					}
				}
			}
		}else if( PH7_MbKrCellOf(cp,&l,&t) || cp == 0x327E ){
			unsigned int iRow,iCell;
			if( cp == 0x327E ){
				l = 0xA2; t = 0xE8;
			}
			iRow = l & 0x7F; iCell = t & 0x7F;
			if( l < 0xA1 || t < 0xA1 ){
				iRow = 0;   /* (a UHC extension cell: no JOHAB byte) */
			}
			if( iRow >= 0x21 && iRow <= 0x2C && !(iRow == 0x24 && iCell < 0x54) ){
				w = (0xD9 + (iRow - 0x21) / 2) << 8;
			}else if( iRow >= 0x4A && iRow <= 0x7D
			       && ((cp >= 0x4E00 && cp <= 0x9FA5) || (cp >= 0xF900 && cp <= 0xFA0B)) ){
				w = (0xE0 + (iRow - 0x4A) / 2) << 8;
			}
			if( w ){
				int bOdd = (iRow - (iRow <= 0x2C ? 0x21 : 0x4A)) & 1;
				w |= bOdd ? iCell + 0x80 : iCell <= 0x6E ? iCell + 0x10 : iCell + 0x22;
			}
		}
		if( w == 0 ){
			return IcvIsTagChar(cp);
		}
		zEnc[0] = (unsigned char)(w >> 8);
		zEnc[1] = (unsigned char)(w & 0xFF);
		SyBlobAppend(pOut,zEnc,2);
		return 1;
	}
	if( iEnc == ICV_ISO2022KR ){
		unsigned char l,t;
		int iSpent = *pG0 & ICV_KR_SPENT;
		if( (*pG0 & 0xFF) == ICV_KR_FRESH ){
			SyBlobAppend(pOut,zIcvKrHeader,4);
			*pG0 = iSpent | ICV_KR_ASCII;
		}
		if( cp < 0x80 ){
			if( (*pG0 & 0xFF) == ICV_KR_KS ){
				SyBlobAppend(pOut,"\017",1);
				*pG0 = iSpent | ICV_KR_ASCII;
			}
			zEnc[0] = (unsigned char)cp;
			SyBlobAppend(pOut,zEnc,1);
			return 1;
		}
		if( cp == 0x327E ){
			l = 0xA2; t = 0xE8;
		}else if( !PH7_MbKrCellOf(cp,&l,&t) || l < 0xA1 || t < 0xA1 ){
			return IcvIsTagChar(cp);   /* (glibc's skeleton skips the TAG block here) */
		}
		if( (*pG0 & 0xFF) != ICV_KR_KS ){
			SyBlobAppend(pOut,"\016",1);
			*pG0 = iSpent | ICV_KR_KS;
		}
		zEnc[0] = (unsigned char)(l & 0x7F);
		zEnc[1] = (unsigned char)(t & 0x7F);
		SyBlobAppend(pOut,zEnc,2);
		return 1;
	}
	if( iEnc == ICV_BIG5 ){
		int iLead,iTrail;
		if( cp <= 0x80 ){
			zEnc[0] = (unsigned char)cp;
			SyBlobAppend(pOut,zEnc,1);
			return 1;
		}
		if( !PH7_Big5FromUni(cp,&iLead,&iTrail) ){
			return IcvIsTagChar(cp);
		}
		zEnc[0] = (unsigned char)iLead;
		zEnc[1] = (unsigned char)iTrail;
		SyBlobAppend(pOut,zEnc,2);
		return 1;
	}
#endif
	if( IcvIsUtf7(iEnc) ){
		int bImap = iEnc == ICV_UTF7IMAP;
		char cShift = bImap ? '&' : '+';
		/* A direct character closes an open run, behind a `-` only where it
		 * would otherwise read as part of it (a base64 digit, or `-`). `+`
		 * outside a run is `+-`; everything else goes into a run, surrogate
		 * code points as the units they are and the planes above as pairs. */
		if( cp > 0x10FFFF ){
			return 0;
		}
		if( IcvU7EncDirect(cp,bImap) ){
			if( (unsigned int)*pG0 & ICV_U7_B64 ){
				IcvU7CloseRun(pOut,pG0,bImap);
				if( bImap || IcvU7B64Val(cp,0) >= 0 || cp == '-' ){
					SyBlobAppend(pOut,"-",1);
				}
			}
			zEnc[0] = (unsigned char)cp;
			SyBlobAppend(pOut,zEnc,1);
			return 1;
		}
		if( bImap && cp == '&' && ((unsigned int)*pG0 & ICV_U7_B64) ){
			/* IMAP's `&` is never a unit: the run closes, then `&-` */
			IcvU7CloseRun(pOut,pG0,1);
			SyBlobAppend(pOut,"-",1);
		}
		if( ((unsigned int)*pG0 & ICV_U7_B64) == 0 ){
			if( (sxu32)(unsigned char)cShift == cp ){
				SyBlobAppend(pOut,&cShift,1);
				SyBlobAppend(pOut,"-",1);
				return 1;
			}
			SyBlobAppend(pOut,&cShift,1);
			*pG0 = (int)ICV_U7_B64;
		}
		if( cp > 0xFFFF ){
			IcvU7PutUnit(pOut,0xD800 + ((cp - 0x10000) >> 10),pG0,bImap);
			IcvU7PutUnit(pOut,0xDC00 + ((cp - 0x10000) & 0x3FF),pG0,bImap);
		}else{
			IcvU7PutUnit(pOut,cp,pG0,bImap);
		}
		return 1;
	}
	if( iEnc == ICV_ASCII ){
		if( cp > 0x7F ){
			return IcvIsTagChar(cp);
		}
	}else if( iEnc == ICV_LATIN1 ){
		if( cp > 0xFF ){
			return IcvIsTagChar(cp);
		}
	}else if( IcvIsWide(iEnc) ){
		const struct IcvWide *pW = &aIcvWide[iEnc - ICV_WIDE0];
		if( pW->bMark && *pG0 == ICV_WIDE_START ){
			/* The mark goes out when the first character reaches the
			 * encoder -- held or not, so a string whose every character is
			 * dropped is the mark alone, while an empty string, or one that
			 * was only a mark itself, stays empty. */
			IcvWidePut(pOut,0xFEFF,pW->nUnit,1);
			*pG0 = ICV_WIDE_LE;
		}
		if( cp > pW->iMax ){
			return IcvIsTagChar(cp);
		}
		if( IcvIsSurrogate(cp) && !pW->bSurrogates ){
			return 0;
		}
		if( pW->bPairs && cp > 0xFFFF ){
			IcvWidePut(pOut,0xD800 + ((cp - 0x10000) >> 10),pW->nUnit,pW->bLe);
			IcvWidePut(pOut,0xDC00 + ((cp - 0x10000) & 0x3FF),pW->nUnit,pW->bLe);
		}else{
			IcvWidePut(pOut,cp,pW->nUnit,pW->bLe);
		}
		return 1;
	}else if( IcvIsPage(iEnc) ){
		int iByte = PH7_MbPageEncode(iEnc - ICV_PAGE0,cp);
		if( iByte < 0 ){
			return IcvIsTagChar(cp);
		}
		cp = (sxu32)iByte;
#ifdef PH7_ENABLE_JIS
	}else if( iEnc == ICV_ISO2022JP ){
		int iRow,iCell,iByte;
		if( cp < 0x80 ){
			/* An ASCII character is written where it stands when the current
			 * set spells it the same way. JIS X 0201 Roman covers 0x21..0x7E
			 * and spells all but two of them the same way, so the backslash
			 * and the tilde -- the two cells that set moved -- cost a shift
			 * back, and so do the controls, the space and DEL, which sit
			 * outside every shifted set in this direction too. */
			if( *pG0 == ICV_G0_KANJI
			 || (*pG0 == ICV_G0_ROMAN
			  && (cp < 0x21 || cp == 0x7F || cp == 0x5C || cp == 0x7E)) ){
				SyBlobAppend(pOut,"\033(B",3);
				*pG0 = ICV_G0_ASCII;
			}
			zEnc[0] = (unsigned char)cp;
			SyBlobAppend(pOut,zEnc,1);
			return 1;
		}
		if( PH7_JisX0201RomanFromUni(cp,&iByte) ){
			/* Only the yen sign and the overline reach here: everything else
			 * this set holds is below 0x80 and was answered above. */
			if( *pG0 != ICV_G0_ROMAN ){
				SyBlobAppend(pOut,"\033(J",3);
				*pG0 = ICV_G0_ROMAN;
			}
			zEnc[0] = (unsigned char)iByte;
			SyBlobAppend(pOut,zEnc,1);
			return 1;
		}
		if( PH7_JisX0208FromUni(cp,&iRow,&iCell) ){
			if( *pG0 != ICV_G0_KANJI ){
				SyBlobAppend(pOut,"\033$B",3);
				*pG0 = ICV_G0_KANJI;
			}
			zEnc[0] = (unsigned char)iRow;
			zEnc[1] = (unsigned char)iCell;
			SyBlobAppend(pOut,zEnc,2);
			return 1;
		}
		/* The halfwidth katakana land here, and so does everything JIS X 0208
		 * has no cell for. */
		return 0;
#endif /* PH7_ENABLE_JIS */
	}else{
		/* The six-byte encoding, so every code point IcvDecode() produced can
		 * be written back -- but a surrogate, which only a UCS-4 source can
		 * produce, and which UTF-8 does not hold, nor a WCHAR_T unit past the
		 * six-byte form's 0x7FFFFFFF. */
		if( IcvIsSurrogate(cp) || cp > 0x7FFFFFFF ){
			return 0;
		}
		if( cp < 0x80 ){
			zEnc[n++] = (unsigned char)cp;
		}else if( cp < 0x800 ){
			zEnc[n++] = (unsigned char)(0xC0 | (cp >> 6));
			zEnc[n++] = (unsigned char)(0x80 | (cp & 0x3F));
		}else if( cp < 0x10000 ){
			zEnc[n++] = (unsigned char)(0xE0 | (cp >> 12));
			zEnc[n++] = (unsigned char)(0x80 | ((cp >> 6) & 0x3F));
			zEnc[n++] = (unsigned char)(0x80 | (cp & 0x3F));
		}else if( cp < 0x200000 ){
			zEnc[n++] = (unsigned char)(0xF0 | (cp >> 18));
			zEnc[n++] = (unsigned char)(0x80 | ((cp >> 12) & 0x3F));
			zEnc[n++] = (unsigned char)(0x80 | ((cp >> 6) & 0x3F));
			zEnc[n++] = (unsigned char)(0x80 | (cp & 0x3F));
		}else if( cp < 0x4000000 ){
			zEnc[n++] = (unsigned char)(0xF8 | (cp >> 24));
			zEnc[n++] = (unsigned char)(0x80 | ((cp >> 18) & 0x3F));
			zEnc[n++] = (unsigned char)(0x80 | ((cp >> 12) & 0x3F));
			zEnc[n++] = (unsigned char)(0x80 | ((cp >> 6) & 0x3F));
			zEnc[n++] = (unsigned char)(0x80 | (cp & 0x3F));
		}else{
			zEnc[n++] = (unsigned char)(0xFC | (cp >> 30));
			zEnc[n++] = (unsigned char)(0x80 | ((cp >> 24) & 0x3F));
			zEnc[n++] = (unsigned char)(0x80 | ((cp >> 18) & 0x3F));
			zEnc[n++] = (unsigned char)(0x80 | ((cp >> 12) & 0x3F));
			zEnc[n++] = (unsigned char)(0x80 | ((cp >> 6) & 0x3F));
			zEnc[n++] = (unsigned char)(0x80 | (cp & 0x3F));
		}
		SyBlobAppend(pOut,zEnc,(sxu32)n);
		return 1;
	}
	zEnc[0] = (unsigned char)cp;
	SyBlobAppend(pOut,zEnc,1);
	return 1;
}

/*
 * Return a stateful target to ASCII. Every byte a caller is about to write
 * outside IcvEncodeDirect() -- a transliteration, the '?' a miss produces, the
 * tail of a finished string -- is ASCII, and ISO-2022-JP cannot carry one
 * while it stands in another set.
 */
static void IcvEncodeShiftAscii(SyBlob *pOut,int iEnc,int *pG0)
{
#ifdef PH7_ENABLE_JIS
	if( iEnc == ICV_ISO2022CN ){
		/* SI before the ASCII a caller writes; the designations stay */
		if( *pG0 & 3 ){
			SyBlobAppend(pOut,"\017",1);
			*pG0 &= ~3;
		}
		return;
	}
	if( iEnc == ICV_BIG5HKSCS ){
		/* a held Ê or ê goes out alone */
		if( *pG0 ){
			unsigned char z[2];
			int n = IcvHkscsEncode((sxu32)*pG0,z);
			SyBlobAppend(pOut,z,(sxu32)n);
			*pG0 = 0;
		}
		return;
	}
	if( iEnc == ICV_ISO2022KR ){
		/* the header heads even an empty output; a KS run ends with SI */
		if( (*pG0 & 0xFF) == ICV_KR_FRESH ){
			SyBlobAppend(pOut,zIcvKrHeader,4);
		}else if( (*pG0 & 0xFF) == ICV_KR_KS ){
			SyBlobAppend(pOut,"\017",1);
		}
		*pG0 = (*pG0 & ICV_KR_SPENT) | ICV_KR_ASCII;
		return;
	}
#endif
	if( IcvIsUtf7(iEnc) ){
		/* the end of the output closes a run with its `-` whatever follows */
		if( (unsigned int)*pG0 & ICV_U7_B64 ){
			IcvU7CloseRun(pOut,pG0,iEnc == ICV_UTF7IMAP);
			SyBlobAppend(pOut,"-",1);
		}
		return;
	}
#ifdef PH7_ENABLE_JIS
	if( iEnc == ICV_ISO2022JP && *pG0 != ICV_G0_ASCII ){
		SyBlobAppend(pOut,"\033(B",3);
		*pG0 = ICV_G0_ASCII;
	}
#else
	SXUNUSED(pOut); SXUNUSED(iEnc); SXUNUSED(pG0);
#endif
}

/* The end of a text: ISO-2022-CN writes SI while ANY shift or designation is
 * in force (glibc's whole state is nonzero), then starts over; every other
 * stateful target shifts back as above. */
static void IcvEncodeEnd(SyBlob *pOut,int iEnc,int *pG0)
{
#ifdef PH7_ENABLE_JIS
	if( iEnc == ICV_ISO2022CN ){
		if( *pG0 & 0xFFFF ){
			SyBlobAppend(pOut,"\017",1);
		}
		*pG0 = 0;
		return;
	}
#endif
	IcvEncodeShiftAscii(pOut,iEnc,pG0);
}
/*
 * Write one transliteration candidate -- UTF-8 text -- in iEnc when the target
 * holds ALL of it, which is the test glibc applies; otherwise write nothing,
 * put the shift state back, and answer 0.
 */
static int IcvEncodeCandidate(SyBlob *pOut,const char *z,int n,int iEnc,int *pG0)
{
	sxu32 nBefore = SyBlobLength(pOut);
	int iG0 = *pG0;
	int i = 0;
	if( IcvIsWide(iEnc) && aIcvWide[iEnc - ICV_WIDE0].bMark ){
		/* glibc converts a replacement as a stream of its own, so a marked
		 * encoding writes a mark before EACH one -- after the string's own,
		 * when the replacement is the first thing written. */
		int nUnit = aIcvWide[iEnc - ICV_WIDE0].nUnit;
		if( *pG0 == ICV_WIDE_START ){
			IcvWidePut(pOut,0xFEFF,nUnit,1);
			*pG0 = ICV_WIDE_LE;
		}
		IcvWidePut(pOut,0xFEFF,nUnit,1);
	}
	while( i < n ){
		sxu32 cp;
		int err = 0,iNoShift = 0;
		int k = IcvDecode((const unsigned char *)&z[i],n - i,ICV_UTF8,&cp,&err,&iNoShift);
		if( k < 1 || !IcvEncodeDirect(pOut,cp,iEnc,pG0) ){
			SyBlobLength(pOut) = nBefore;
			if( iEnc != ICV_ISO2022CN && iEnc != ICV_ISO2022JP && iEnc != ICV_ISO2022KR ){
				*pG0 = iG0;
			}
			/* (ISO-2022-CN and -JP: glibc takes the candidate's output back
			 * but not the shifts its converted prefix made -- the `?` after a
			 * failed katakana candidate needs an SI first, and ㎕'s `μl` after
			 * a failed `μℓ` goes out with no shift into JIS X 0208) */
			return 0;
		}
		i += k;
	}
	return 1;
}

/*
 * Write cp in iEnc, transliterating when bTranslit is set. Answers 0 only when
 * the encoding cannot hold cp and transliteration is off -- the '?' a
 * transliterated miss produces is glibc's own answer, and it is a SUCCESS, as
 * is the EMPTY replacement a combining mark transliterates to.
 */
static int IcvEncode(SyBlob *pOut,sxu32 cp,int iEnc,int bTranslit,int *pG0)
{
	const icv_translit *pRow;
#ifdef PH7_ENABLE_JIS
	if( iEnc == ICV_BIG5HKSCS ){
		/* glibc holds Ê and ê for a macron or caron after them: the pair is
		 * one cell, anything else writes the held one first */
		if( *pG0 ){
			unsigned char z[2];
			sxu32 h = (sxu32)*pG0;
			if( IcvHkCombo(h,cp,z) ){
				*pG0 = 0;
				SyBlobAppend(pOut,z,2);
				return 1;
			}
			IcvEncodeShiftAscii(pOut,iEnc,pG0);
		}
		if( cp == 0xCA || cp == 0xEA ){
			*pG0 = (int)cp;
			return 1;
		}
	}
#endif
	if( IcvEncodeDirect(pOut,cp,iEnc,pG0) ){
		return 1;
	}
	if( !bTranslit || (IcvIsWide(iEnc) && IcvIsSurrogate(cp)) ){
		/* a surrogate a wide encoder refuses is an illegal sequence to it,
		 * not a character without room, so it never reaches the table */
		return 0;
	}
#ifdef PH7_ENABLE_JIS
	if( iEnc == ICV_ISO2022KR && !(*pG0 & ICV_KR_SPENT) ){
		/* glibc converts a replacement as a stream of its own, so its header
		 * comes first -- inside whatever set the string stands in -- while the
		 * converter is in its first invocation */
		SyBlobAppend(pOut,zIcvKrHeader,4);
	}
#endif
	/* glibc's list of replacements is ORDERED and the first one the target
	 * holds whole wins: the candidates in front of the ASCII answer come
	 * first, written in the target's own set (a Greek letter in JIS X 0208
	 * shifts there), so this runs before the shift back to ASCII. */
	pRow = IcvTranslitFind(aIcvCand,(int)SX_ARRAYSIZE(aIcvCand),cp);
	if( pRow ){
		const icv_translit *pEnd = &aIcvCand[SX_ARRAYSIZE(aIcvCand)];
		while( pRow > aIcvCand && pRow[-1].cp == cp ){
			pRow--;
		}
		for( ; pRow < pEnd && pRow->cp == cp ; pRow++ ){
			if( IcvEncodeCandidate(pOut,&zIcvCand[pRow->iOfft],pRow->nByte,iEnc,pG0) ){
				return 1;
			}
		}
	}
	/* Then the ASCII answer, or `?` with no rule (a tag character reaching
	 * here has none: only a target without the tag skip gets this far). It is
	 * text like any candidate and goes through the target's encoder: JIS X
	 * 0201 Roman spells all of ASCII but the backslash and the tilde as ASCII
	 * does, so after a yen sign glibc writes a `|` or a `?` where it stands
	 * rather than shifting back first. Every target holds ASCII. */
	pRow = IcvIsTagChar(cp) ? 0 : IcvTranslitFind(aIcvTranslit,(int)SX_ARRAYSIZE(aIcvTranslit),cp);
	if( pRow ){
		if( !IcvEncodeCandidate(pOut,&zIcvTranslit[pRow->iOfft],pRow->nByte,iEnc,pG0) ){
			/* an ASCII answer the target cannot hold (JOHAB has no backslash)
			 * is glibc's `?` */
			IcvEncodeCandidate(pOut,"?",1,iEnc,pG0);
		}
	}else{
		IcvEncodeCandidate(pOut,"?",1,iEnc,pG0);
	}
	return 1;
}

/*
 * IcvEncode() for a character decoded from iFrom. glibc writes a WCHAR_T unit
 * into either UCS-4 unchecked -- a surrogate, a value past U+10FFFF or past
 * 0x7FFFFFFF alike -- where every other converter checks what it is handed.
 */
static int IcvEncodeFrom(SyBlob *pOut,sxu32 cp,int iFrom,const icv_cs *pTo,int *pG0)
{
	if( iFrom == ICV_WCHAR_T && (pTo->iEnc == ICV_UCS4 || pTo->iEnc == ICV_UCS4LE) ){
		IcvWidePut(pOut,cp,4,pTo->iEnc == ICV_UCS4LE);
		return 1;
	}
	return IcvEncode(pOut,cp,pTo->iEnc,pTo->bTranslit,pG0);
}
/* glibc has no step from its INTERNAL form into itself: WCHAR_T to WCHAR_T is
 * a conversion iconv_open() refuses. */
#define IcvPairRefused(iFrom,iTo) ((iFrom) == ICV_WCHAR_T && (iTo) == ICV_WCHAR_T)

/*
 * One iconv(3) CALL over zIn[*pi..nIn-1]: convert until the input runs out or
 * the library would stop, leaving *pi where it stopped and answering the status
 * php's loop then reads.
 *
 * There are TWO ignore mechanisms and they are not the same one. The LIBRARY's
 * (`pTo->bIgnore`, an IGNORE token anywhere in the error-handler list) drops a
 * character the TARGET cannot hold and carries on, and reports the whole call
 * as an illegal sequence AFTERWARDS -- so on its own it only ever turns one
 * failure into another, which is why `iconv("UTF-8","ASCII//IGNORE,X",…)` is
 * still FALSE. php's own (`bIgnore` in IcvConvert()) is what makes //IGNORE
 * useful, and it lives one level up.
 *
 * *pbDropped is that afterwards: once a character has been dropped because the
 * target could not hold it, a TRUNCATED tail is reported as an illegal
 * sequence rather than an incomplete character. For a wide source that holds
 * for one call; for any other it is STICKY across the calls php makes, standing
 * in for glibc's decoder skipping the illegal bytes php steps over -- which is
 * what lets
 * `iconv("UTF-8","ISO-8859-1//IGNORE","\xE1\x88\xA2ab\xFD")` answer "ab"
 * while the same string without the unconvertible character in front of it is a
 * hard failure.
 */
static int IcvConvertCall(SyBlob *pOut,const char *zIn,int nIn,int *pi,
	int iFrom,const icv_cs *pTo,int *pbDropped,int *pG0In,int *pG0Out,sxu32 nBase,sxi64 *pnCap)
{
	const unsigned char *z = (const unsigned char *)zIn;
	int i = *pi,rc = ICV_OK,bSkipped = 0;
	/* glibc converts through its internal form 8160 characters at a time;
	 * when the library's ignore dropped a character the target cannot hold
	 * inside one of those chunks, the call ends at the chunk's end with an
	 * illegal sequence -- and php's loop then steps over the next input byte,
	 * so the character after the chunk is lost (all of it, when it is longer
	 * than a byte: its tail no longer decodes) */
	int nChunk = 0,bChunkDrop = 0;
	if( IcvIsWide(iFrom) || IcvIsUtf7(iFrom) || IcvIsDbcs(iFrom) || iFrom == ICV_ISO2022KR || iFrom == ICV_ISO2022CN ){
		/* The drop is the library's report and lasts for ONE call: after php
		 * steps a byte and calls again, a truncated tail is incomplete once
		 * more. What made it look sticky for a UTF-8 source is glibc's UTF-8
		 * decoder skipping the illegal bytes it meets under the same flag,
		 * which the //IGNORE step stands in for here; a wide decoder's skip
		 * is modelled inside the call, so its source gets the true rule. */
		*pbDropped = 0;
	}
	while( i < nIn ){
		sxu32 cp = 0;
		int err = ICV_OK;
		int nSeq = IcvDecode(&z[i],nIn - i,iFrom,&cp,&err,pG0In);
		if( nSeq == 0 ){
			if( err == ICV_ILLEGAL_SEQ && pTo->bIgnore && (IcvIsWide(iFrom) || IcvIsUtf7(iFrom) || IcvIsDbcs(iFrom) || iFrom == ICV_ISO2022KR || iFrom == ICV_ISO2022CN) ){
				/* glibc's wide decoders honour the library's ignore on the
				 * INPUT side too: a refused unit is stepped over whole and
				 * the call carries on, to report it at the end. That is the
				 * decoding step's own report, not a dropped character's: a
				 * truncated tail after it is still incomplete. */
				if( IcvIsDbcs(iFrom) ){
					int nSkip = *pG0In;   /* the decoder said how many */
					*pG0In = 0;
					if( nSkip & ICV_SKIP_FFFD ){
						nSkip &= ~ICV_SKIP_FFFD;
						if( !IcvEncodeFrom(pOut,0xFFFD,iFrom,pTo,pG0Out) ){
							*pbDropped = 1;
						}
					}
					if( nSkip > nIn - i ){
						rc = ICV_ILLEGAL_CHAR;
						break;
					}
					i += nSkip;
				}else if( iFrom == ICV_ISO2022CN ){
					int nSkip = (*pG0In >> 16) & 0xF;   /* the decoder said how many */
					*pG0In &= 0xFFFF;
					if( nSkip > nIn - i ){
						rc = ICV_ILLEGAL_CHAR;
						break;
					}
					i += nSkip;
				}else{
					i += (IcvIsUtf7(iFrom) || iFrom == ICV_ISO2022KR) ? 1 : aIcvWide[iFrom - ICV_WIDE0].nUnit;
				}
				bSkipped = 1;
				continue;
			}
			rc = err;
			break;
		}
		if( err == ICV_SHIFTED ){
			/* A shift: it moved the source's state and produced nothing. */
			i += nSeq;
			continue;
		}
#ifdef PH7_ENABLE_JIS
		if( pTo->iEnc == ICV_ISO2022CN && pnCap ){
			/* php's output buffer starts at the input's length plus 32 and
			 * grows by that length on E2BIG: glibc writes what fits part by
			 * part first, and an SO whose pair did not fit is written again
			 * (its set moves only with the pair) */
			sxi64 nRoom = *pnCap - (sxi64)(SyBlobLength(pOut) - nBase);
			int r;
			while( nRoom < 0 ){
				*pnCap += nIn;
				nRoom += nIn;
			}
			r = IcvCnPut(pOut,cp,pG0Out,&nRoom);
			while( r < 0 ){
				*pnCap += nIn;
				nRoom = *pnCap - (sxi64)(SyBlobLength(pOut) - nBase);
				r = IcvCnPut(pOut,cp,pG0Out,&nRoom);
			}
			if( r > 0 ){
				i += nSeq;
				goto counted;
			}
		}
		if( pTo->iEnc == ICV_ISO2022KR && pnCap && !(*pG0Out & ICV_KR_SPENT) ){
			/* the character that does not fit php's buffer ends the call
			 * (E2BIG): php grows the buffer and calls again, a later
			 * invocation, so it goes out with no transliteration header */
			sxu32 n0 = SyBlobLength(pOut);
			int st0 = *pG0Out;
			if( IcvEncodeFrom(pOut,cp,iFrom,pTo,pG0Out) ){
				if( (sxi64)(SyBlobLength(pOut) - nBase) > *pnCap ){
					SyBlobLength(pOut) = n0;
					*pG0Out = st0 | ICV_KR_SPENT;
					while( *pnCap < (sxi64)(n0 - nBase) + 1 ){
						*pnCap += nIn;
					}
					(void)IcvEncodeFrom(pOut,cp,iFrom,pTo,pG0Out);
				}
				i += nSeq;
				goto counted;
			}
			SyBlobLength(pOut) = n0;
			*pG0Out = st0;
		}
#endif
		if( IcvEncodeFrom(pOut,cp,iFrom,pTo,pG0Out) ){
			i += nSeq;
		}else if( pTo->bIgnore ){
			i += nSeq;
			*pbDropped = 1;
			bChunkDrop = 1;
		}else{
			rc = ICV_ILLEGAL_SEQ;
			break;
		}
#ifdef PH7_ENABLE_JIS
counted:
#endif
		if( ++nChunk == 8160 ){
			if( pTo->iEnc == ICV_ISO2022KR ){
				*pG0Out |= ICV_KR_SPENT;
			}
			if( bChunkDrop && i < nIn ){
				rc = ICV_ILLEGAL_SEQ;
				break;
			}
			nChunk = 0;
			bChunkDrop = 0;
		}
	}
	if( *pbDropped && (rc == ICV_OK || rc == ICV_ILLEGAL_CHAR) ){
		rc = ICV_ILLEGAL_SEQ;
	}else if( bSkipped && rc == ICV_OK ){
		rc = ICV_ILLEGAL_SEQ;
	}
	*pi = i;
	return rc;
}

/*
 * The whole of php_iconv_string(): drive IcvConvertCall() the way php's loop
 * drives iconv(3). php's own `//IGNORE` handling sits HERE and is byte-granular
 * -- on an illegal sequence it steps the input forward by one byte and converts
 * again, and a failure with a single byte left is taken for a success.
 */
static int IcvConvert(SyBlob *pOut,const char *zIn,int nIn,int iFrom,const icv_cs *pTo,int bIgnore)
{
	int i = 0,bDropped = 0;
	/* Both states live across the whole string and across every call the
	 * //IGNORE loop makes: php reuses one conversion descriptor, so stepping
	 * over a bad byte does not put the converter back in ASCII. */
	int iG0In = ICV_G0_ASCII,iG0Out = ICV_G0_ASCII;
	sxu32 nBase = SyBlobLength(pOut);
	sxi64 nCap = (sxi64)nIn + 32;   /* php's output buffer */
	if( IcvPairRefused(iFrom,pTo->iEnc) ){
		return ICV_WRONG_CHARSET;
	}
	for(;;){
		int rc = IcvConvertCall(pOut,zIn,nIn,&i,iFrom,pTo,&bDropped,&iG0In,&iG0Out,nBase,&nCap);
#ifdef PH7_ENABLE_JIS
		if( pTo->iEnc == ICV_ISO2022KR ){
			iG0Out |= ICV_KR_SPENT;   /* a later call is a later invocation */
		}
#endif
		if( rc == ICV_OK ){
			IcvEncodeEnd(pOut,pTo->iEnc,&iG0Out);
			return ICV_OK;
		}
		if( bIgnore && rc == ICV_ILLEGAL_SEQ ){
			if( nIn - i <= 1 ){
				IcvEncodeEnd(pOut,pTo->iEnc,&iG0Out);
				return ICV_OK;
			}
			i++;
			continue;
		}
		return rc;
	}
}

/*
 * glibc's conversion descriptor as php's MIME encoder drives it: ONE for the
 * whole header, so the shift and mark states it carries live from one encoded
 * word into the next, and only a flush or a reset puts them back.
 */
typedef struct icv_cd icv_cd;
struct icv_cd {
	int iFrom;
	const icv_cs *pTo;
	int iG0In,iG0Out;
};

/*
 * iconv(cd,&in,&in_left,&out,&out_left) with *pnLeft bytes of room: convert
 * from z[*pi..] until the input runs out or the next character would not fit,
 * which is E2BIG (ICV_TOO_BIG) with *pi left on that character. A mark or an
 * ISO-2022-JP escape is written on its own ahead of its character, so it stays
 * -- and the state it set with it -- when it fits and the character does not.
 */
static int IcvCdConvert(icv_cd *pCd,SyBlob *pOut,const unsigned char *z,int nIn,int *pi,sxi64 *pnLeft)
{
	int i = *pi;
	while( i < nIn ){
		sxu32 cp = 0;
		int err = ICV_OK;
		sxu32 nBefore = SyBlobLength(pOut);
		int iG0Before = pCd->iG0Out,iG0InBefore = pCd->iG0In;
		int nSeq = IcvDecode(&z[i],nIn - i,pCd->iFrom,&cp,&err,&pCd->iG0In);
		if( nSeq == 0 ){
			*pi = i;
			return err;
		}
		if( err == ICV_SHIFTED ){
			i += nSeq;
			continue;
		}
		{
			/* glibc's step writes what opens its output first -- a marked
			 * wide target's mark, ISO-2022-KR's header -- and then wants the
			 * target's smallest unit of room before it takes a character at
			 * all: even the Ê or ê BIG5-HKSCS would only hold, and before it
			 * would find one illegal, so a full buffer is E2BIG first */
			int iTo = pCd->pTo->iEnc;
			sxi64 nMin = 1;
			if( IcvIsWide(iTo) ){
				const struct IcvWide *pW = &aIcvWide[iTo - ICV_WIDE0];
				nMin = pW->nUnit;
				if( pW->bMark && pCd->iG0Out == ICV_WIDE_START && *pnLeft >= pW->nUnit && *pnLeft < 2 * pW->nUnit ){
					IcvWidePut(pOut,0xFEFF,pW->nUnit,1);
					pCd->iG0Out = ICV_WIDE_LE;
					*pnLeft -= pW->nUnit;
				}
			}
#ifdef PH7_ENABLE_JIS
			else if( iTo == ICV_ISO2022KR && pCd->iG0Out == ICV_KR_FRESH ){
				if( *pnLeft < 4 ){
					nMin = 4;   /* the header itself does not fit */
				}else if( *pnLeft < 5 ){
					IcvEncodeShiftAscii(pOut,ICV_ISO2022KR,&pCd->iG0Out);
					*pnLeft -= 4;
				}
			}
#endif
			if( *pnLeft < nMin ){
				pCd->iG0In = iG0InBefore;
				*pi = i;
				return ICV_TOO_BIG;
			}
		}
#ifdef PH7_ENABLE_JIS
		if( pCd->pTo->iEnc == ICV_BIG5HKSCS && pCd->iG0Out ){
			/* glibc writes a held Ê or ê that cp does not combine with as a
			 * step of its own, then takes cp with a fresh room check */
			unsigned char zC[2];
			if( !IcvHkCombo((sxu32)pCd->iG0Out,cp,zC) ){
				if( *pnLeft < 2 ){
					pCd->iG0In = iG0InBefore;
					*pi = i;
					return ICV_TOO_BIG;
				}
				IcvEncodeShiftAscii(pOut,ICV_BIG5HKSCS,&pCd->iG0Out);
				*pnLeft -= 2;
				if( *pnLeft < 1 ){
					pCd->iG0In = iG0InBefore;
					*pi = i;
					return ICV_TOO_BIG;
				}
				nBefore = SyBlobLength(pOut);
				iG0Before = 0;
			}
		}
#endif
#ifdef PH7_ENABLE_JIS
		if( pCd->pTo->iEnc == ICV_ISO2022CN ){
			/* its parts as glibc writes them, each kept when it fits */
			int r = IcvCnPut(pOut,cp,&pCd->iG0Out,pnLeft);
			if( r < 0 ){
				pCd->iG0In = iG0InBefore;
				*pi = i;
				return ICV_TOO_BIG;
			}
			if( r > 0 ){
				i += nSeq;
				continue;
			}
		}
#endif
		if( !IcvEncodeFrom(pOut,cp,pCd->iFrom,pCd->pTo,&pCd->iG0Out) ){
			*pi = i;
			return ICV_ILLEGAL_SEQ;
		}
		if( (sxi64)(SyBlobLength(pOut) - nBefore) > *pnLeft ){
			sxu32 nKeep = 0;
			if( IcvIsWide(pCd->pTo->iEnc) && iG0Before == ICV_WIDE_START && pCd->iG0Out != ICV_WIDE_START
			 && (sxi64)aIcvWide[pCd->pTo->iEnc - ICV_WIDE0].nUnit <= *pnLeft ){
				nKeep = aIcvWide[pCd->pTo->iEnc - ICV_WIDE0].nUnit;
			}else if( pCd->pTo->iEnc == ICV_ISO2022JP && pCd->iG0Out != iG0Before && *pnLeft >= 3 ){
				/* the escape is written on its own, ahead of the character */
				nKeep = 3;
			}
#ifdef PH7_ENABLE_JIS
			else if( pCd->pTo->iEnc == ICV_ISO2022KR && pCd->iG0Out != iG0Before ){
				/* so are ISO-2022-KR's header (a fresh descriptor's) and its SO:
				 * each stays when it fits, and the set with it */
				sxu32 nHead = iG0Before == ICV_KR_FRESH ? 4 : 0;
				int bSo = pCd->iG0Out == ICV_KR_KS && iG0Before != ICV_KR_KS;
				if( nHead + (bSo ? 1 : 0) <= (sxu32)*pnLeft && (nHead || bSo) ){
					nKeep = nHead + (bSo ? 1 : 0);
				}else if( nHead && nHead <= (sxu32)*pnLeft ){
					nKeep = nHead;
					pCd->iG0Out = ICV_KR_ASCII;
				}
			}
			else if( pCd->pTo->iEnc == ICV_BIG5HKSCS && iG0Before != 0 && pCd->iG0Out == 0
			 && SyBlobLength(pOut) - nBefore > 2 && *pnLeft >= 2 ){
				/* glibc writes the held Ê or ê as soon as it has room, and
				 * keeps it written when the character after it does not fit */
				nKeep = 2;
			}
#endif
			SyBlobLength(pOut) = nBefore + nKeep;
			if( nKeep == 0 ){
				pCd->iG0Out = iG0Before;
			}
			pCd->iG0In = iG0InBefore;
			*pnLeft -= nKeep;
			*pi = i;
			return ICV_TOO_BIG;
		}
		*pnLeft -= (sxi64)(SyBlobLength(pOut) - nBefore);
		i += nSeq;
	}
	*pi = i;
	return ICV_OK;
}

/*
 * iconv(cd,NULL,NULL,&out,&out_left): write the shift back to the initial
 * state if there is room for it -- E2BIG when there is not, with the state
 * left where it was -- and on success put BOTH states back to the start.
 */
static int IcvCdFlush(icv_cd *pCd,SyBlob *pOut,sxi64 *pnLeft)
{
#ifdef PH7_ENABLE_JIS
	if( pCd->pTo->iEnc == ICV_ISO2022KR && pCd->iG0Out != ICV_KR_ASCII ){
		sxi64 nNeed = pCd->iG0Out == ICV_KR_FRESH ? 4 : 1;
		if( *pnLeft < nNeed ){
			return ICV_TOO_BIG;
		}
		IcvEncodeShiftAscii(pOut,ICV_ISO2022KR,&pCd->iG0Out);
		*pnLeft -= nNeed;
	}
#endif
#ifdef PH7_ENABLE_JIS
	if( pCd->pTo->iEnc == ICV_ISO2022CN ){
		if( pCd->iG0Out & 0xFFFF ){
			if( *pnLeft < 1 ){
				return ICV_TOO_BIG;
			}
			SyBlobAppend(pOut,"\017",1);
			*pnLeft -= 1;
		}
		pCd->iG0In = pCd->iG0Out = 0;
		return ICV_OK;
	}
	if( pCd->pTo->iEnc == ICV_BIG5HKSCS && pCd->iG0Out ){
		if( *pnLeft < 2 ){
			return ICV_TOO_BIG;   /* the held character stays held */
		}
		IcvEncodeShiftAscii(pOut,ICV_BIG5HKSCS,&pCd->iG0Out);
		*pnLeft -= 2;
	}
#endif
	if( IcvIsUtf7(pCd->pTo->iEnc) && ((unsigned int)pCd->iG0Out & ICV_U7_B64) ){
		sxi64 nNeed = (((unsigned int)pCd->iG0Out & 0xF) ? 1 : 0) + 1;
		if( *pnLeft < nNeed ){
			return ICV_TOO_BIG;
		}
		IcvEncodeShiftAscii(pOut,pCd->pTo->iEnc,&pCd->iG0Out);
		*pnLeft -= nNeed;
	}
	if( pCd->pTo->iEnc == ICV_ISO2022JP && pCd->iG0Out != ICV_G0_ASCII ){
		if( *pnLeft < 3 ){
			return ICV_TOO_BIG;
		}
		SyBlobAppend(pOut,"\033(B",3);
		*pnLeft -= 3;
	}
	pCd->iG0In = pCd->iG0Out = ICV_G0_ASCII;
	return ICV_OK;
}

/* iconv(cd,NULL,NULL,NULL,NULL): back to the initial state, writing nothing. */
static void IcvCdReset(icv_cd *pCd)
{
	pCd->iG0In = pCd->iG0Out = ICV_G0_ASCII;
}

/*
 * One buffer converted between two charsets NAMED the way a MO catalog's
 * `Content-Type` header names them: ext/gettext's whole conversion door.
 *
 * Transliteration is on unconditionally because glibc's gettext opens its own
 * conversion that way (`norm_add_slashes (outcharset, "TRANSLIT")` in
 * loadmsgcat.c), which is why a translated string a narrower target cannot hold
 * comes back approximated rather than refused. Answers -1 when either name is
 * outside the code sets PHL models, which is the case php answers the
 * msgid UNTRANSLATED for -- the same thing its iconv_open() failure does.
 */
PH7_PRIVATE int PH7_IconvTranslate(SyBlob *pOut,const char *zIn,int nIn,
	const char *zFrom,int nFrom,const char *zTo,int nTo)
{
	icv_cs sFrom,sTo;
	if( nFrom < 1 || nTo < 1 ){
		return -1;
	}
	IcvParseCharset(zFrom,nFrom,&sFrom);
	IcvParseCharset(zTo,nTo,&sTo);
	if( sFrom.iEnc < 0 || sTo.iEnc < 0 ){
		return -1;
	}
	if( sFrom.iEnc == sTo.iEnc ){
		/* Same code set: glibc's conversion is a copy, and so is this. */
		SyBlobAppend(pOut,zIn,(sxu32)nIn);
		return PH7_OK;
	}
	sTo.bTranslit = 1;
	sTo.bIgnore = 0;
	return IcvConvert(pOut,zIn,nIn,sFrom.iEnc,&sTo,0) == ICV_OK ? PH7_OK : -1;
}

/* --- Diagnostics ------------------------------------------------------- */

/*
 * php's `_php_iconv_show_error()`. The context prefixes the function name, so
 * these are the message bodies only; the two decoder diagnostics are E_NOTICE
 * and everything else E_WARNING, which is php's own split.
 */
static void IcvShowError(ph7_context *pCtx,int err,const char *zTo,int nTo,
	const char *zFrom,int nFrom)
{
	switch( err ){
	case ICV_OK:
		break;
	case ICV_WRONG_CHARSET:
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"Wrong encoding, conversion from \"%.*s\" to \"%.*s\" is not allowed",
			nFrom,zFrom,nTo,zTo);
		break;
	case ICV_ILLEGAL_CHAR:
		ph7_context_throw_error(pCtx,PH7_CTX_NOTICE,
			"Detected an incomplete multibyte character in input string");
		break;
	case ICV_ILLEGAL_SEQ:
		ph7_context_throw_error(pCtx,PH7_CTX_NOTICE,
			"Detected an illegal character in input string");
		break;
	case ICV_TOO_BIG:
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Buffer length exceeded");
		break;
	case ICV_MALFORMED:
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Malformed string");
		break;
	case ICV_UNKNOWN_ERR:
		/* php prints `errno` here, and nothing has SET it -- the number is
		 * whatever the last libc call in the process left behind (22 and 84
		 * are what the same input produces on this box, in the same run). PHL
		 * has no stale errno to leak, so it says 0; twin-paired. */
		ph7_context_throw_error(pCtx,PH7_CTX_NOTICE,"Unknown error (0)");
		break;
	default:
		break;
	}
}

/*
 * Read one charset ARGUMENT: php's length cap first (it is checked before the
 * name is looked at, so an over-long name never reaches the "Wrong encoding"
 * message), then the grammar. Answers 0 after raising the length warning.
 */
static int IcvCharsetArg(ph7_context *pCtx,const char *z,int n,icv_cs *pCs)
{
	if( n >= ICV_CSNMAXLEN ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"Encoding parameter exceeds the maximum allowed length of %d characters",
			ICV_CSNMAXLEN);
		return 0;
	}
	IcvParseCharset(z,n,pCs);
	return 1;
}

/* --- The functions ----------------------------------------------------- */

/* string|false iconv(string $from_encoding, string $to_encoding, string $string) */
static int PH7_builtin_iconv(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zFrom,*zTo,*zIn;
	int nFrom,nTo,nIn,err;
	icv_cs sFrom,sTo;
	SyBlob sOut;
	if( nArg < 3 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zFrom = ph7_value_to_string(apArg[0],&nFrom);
	zTo = ph7_value_to_string(apArg[1],&nTo);
	zIn = ph7_value_to_string(apArg[2],&nIn);
	if( !IcvCharsetArg(pCtx,zFrom,nFrom,&sFrom) || !IcvCharsetArg(pCtx,zTo,nTo,&sTo) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( sFrom.iEnc < 0 || sTo.iEnc < 0 ){
		IcvShowError(pCtx,ICV_WRONG_CHARSET,
			zTo,IcvNameLen(zTo,nTo),zFrom,IcvNameLen(zFrom,nFrom));
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	err = IcvConvert(&sOut,zIn,nIn,sFrom.iEnc,&sTo,IcvCheckIgnore(zTo,nTo));
	if( err != ICV_OK ){
		SyBlobRelease(&sOut);
		IcvShowError(pCtx,err,zTo,nTo,zFrom,nFrom);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
	return PH7_OK;
}


/* --- The string quartet ------------------------------------------------ */

/*
 * php's own name for the wide intermediate every one of these four converts
 * THROUGH, and the one that shows up in their "Wrong encoding" message: the
 * conversion that fails is the one INTO it, so the message always reads
 * `from "<the argument>" to "UCS-4LE"`.
 */
#define ICV_SUPERSET "UCS-4LE"

/*
 * The `?string $encoding = null` the string family shares. A missing or null
 * argument is php's INTERNAL encoding, which is `iconv.internal_encoding`
 * falling back to `default_charset` -- and since the scope policy removes the deprecated
 * `iconv.*` directives, `default_charset` is the whole of it here.
 *
 * Only php's LENGTH cap is a diagnostic at this point (answers 0 for it). An
 * unknown NAME is not, because php does not learn of one until it opens a
 * conversion -- which is why `iconv_strpos($h, "", 0, "NOPE")` is a silent
 * false while the same call with a needle warns. IcvEncReady() is that moment.
 */
static int IcvStrEncArg(ph7_context *pCtx,ph7_value *pArg,icv_cs *pCs)
{
	SyBlob sIni;
	int rc;
	if( pArg != 0 && !ph7_value_is_null(pArg) ){
		int nEnc;
		const char *zEnc = ph7_value_to_string(pArg,&nEnc);
		return IcvCharsetArg(pCtx,zEnc,nEnc,pCs);
	}
	SyBlobInit(&sIni,&pCtx->pVm->sAllocator);
	PH7_VmIniGetStr(pCtx->pVm,"default_charset",&sIni);
	rc = IcvCharsetArg(pCtx,(const char *)SyBlobData(&sIni),(int)SyBlobLength(&sIni),pCs);
	SyBlobRelease(&sIni);
	return rc;
}
/*
 * The "Wrong encoding" php raises where it would have opened the conversion.
 * The conversion the string family opens is the one INTO the wide intermediate,
 * so the message always names UCS-4LE as the target. Answers 0 after raising.
 */
static int IcvEncReady(ph7_context *pCtx,const icv_cs *pCs)
{
	if( pCs->iEnc >= 0 ){
		return 1;
	}
	IcvShowError(pCtx,ICV_WRONG_CHARSET,ICV_SUPERSET,(int)sizeof(ICV_SUPERSET)-1,
		pCs->zName,pCs->nName);
	return 0;
}

/*
 * A decoded string: one code point per character plus the byte offset each one
 * starts at (nChar+1 entries, so the last is the buffer length). php works the
 * same way -- it converts to UCS-4 and operates there -- and it is what lets a
 * search answer in CHARACTERS while a slice is taken in BYTES.
 */
typedef struct icv_text icv_text;
struct icv_text {
	const char *zIn;
	int nByte;
	sxu32 *aCode;
	int *aOfft;
	int nChar;
};
#define ICV_TEXT_MAX 0x0FFFFFFF

/*
 * Decode zIn under iEnc into pText. Answers PH7_OK, or PH7_OK with *pErr set to
 * the diagnostic the input earns -- in which case pText is not usable but was
 * still allocated, so IcvTextRelease() is safe either way.
 */
static int IcvTextDecode(ph7_context *pCtx,icv_text *pText,const char *zIn,int nByte,
	int iEnc,int *pErr)
{
	const unsigned char *z = (const unsigned char *)zIn;
	int i = 0,n = 0,nSlot,iG0 = ICV_G0_ASCII;
	pText->zIn = zIn;
	pText->nByte = nByte;
	pText->nChar = 0;
	pText->aCode = 0;
	pText->aOfft = 0;
	*pErr = ICV_OK;
	if( nByte > ICV_TEXT_MAX ){
		return PH7_ContextMemoryError(pCtx);
	}
	nSlot = nByte + 1;
	pText->aCode = (sxu32 *)ph7_context_alloc_chunk(pCtx,
		(unsigned int)((sxu32)nSlot * (sizeof(sxu32) + sizeof(int))),FALSE,TRUE);
	if( pText->aCode == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	pText->aOfft = (int *)&pText->aCode[nSlot];
	while( i < nByte ){
		sxu32 cp = 0;
		int errD = ICV_OK;
		int nSeq = IcvDecode(&z[i],nByte - i,iEnc,&cp,&errD,&iG0);
		if( nSeq == 0 ){
			*pErr = errD;
			/* The good PREFIX is the answer here, not zero: php's own walk
			 * stops at the bad character and everything before it has already
			 * been converted, so nChar is how far a search got and the count
			 * an out-of-bounds $offset is measured against. */
			pText->aOfft[n] = i;
			pText->nChar = n;
			return PH7_OK;
		}
		if( errD == ICV_SHIFTED ){
			/* A shift is not a character: it is not counted, and no offset
			 * points at it. */
			i += nSeq;
			continue;
		}
		pText->aCode[n] = cp;
		pText->aOfft[n] = i;
		i += nSeq;
		n++;
	}
	pText->aOfft[n] = nByte;
	pText->nChar = n;
	return PH7_OK;
}
static void IcvTextRelease(ph7_context *pCtx,icv_text *pText)
{
	if( pText->aCode ){
		ph7_context_free_chunk(pCtx,pText->aCode);
		pText->aCode = 0;
	}
}

/* int|false iconv_strlen(string $string, ?string $encoding = null) */
static int PH7_builtin_iconv_strlen(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zIn;
	int nIn,err = ICV_OK;
	icv_cs sCs;
	icv_text sText;
	if( nArg < 1 || !IcvStrEncArg(pCtx,nArg > 1 ? apArg[1] : 0,&sCs)
	 || !IcvEncReady(pCtx,&sCs) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zIn = ph7_value_to_string(apArg[0],&nIn);
	if( IcvTextDecode(pCtx,&sText,zIn,nIn,sCs.iEnc,&err) != PH7_OK ){
		return PH7_OK;
	}
	IcvTextRelease(pCtx,&sText);
	if( err != ICV_OK ){
		IcvShowError(pCtx,err,ICV_SUPERSET,(int)sizeof(ICV_SUPERSET)-1,"",0);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	ph7_result_int(pCtx,sText.nChar);
	return PH7_OK;
}

#ifdef PH7_ENABLE_JIS
/* Is character i of a decoded text the queued second character of a
 * two-character cell (its byte the trail of the cell before it)? */
static int IcvHkQueued(const icv_text *pText,const char *zIn,int i)
{
	sxu32 cp;
	int err = 0,iG0 = 0,o;
	if( i < 1 || pText->aOfft[i] != pText->aOfft[i - 1] + 1 ){
		return 0;
	}
	o = pText->aOfft[i - 1];
	return IcvDecodeHkscs((const unsigned char *)&zIn[o],2,&cp,&err,&iG0) == 1
		&& ((unsigned int)iG0 & ICV_HK_PEND) != 0;
}
#endif
/*
 * string|false iconv_substr(string $string, int $offset, ?int $length = null,
 *                           ?string $encoding = null)
 *
 * php clamps in the order its own code does, and the order is visible: a null
 * $length starts life as the string's BYTE count and is then clamped to the
 * character count, so it can never reach past the end however the two differ.
 */
static int PH7_builtin_iconv_substr(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zIn;
	int nIn,err = ICV_OK,iStart,iStop;
	sxi64 iOfft,iLen;
	icv_cs sCs;
	icv_text sText;
	if( nArg < 2 || !IcvStrEncArg(pCtx,nArg > 3 ? apArg[3] : 0,&sCs)
	 || !IcvEncReady(pCtx,&sCs) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zIn = ph7_value_to_string(apArg[0],&nIn);
	if( PH7_IntArgResolve(pCtx,apArg[1],"iconv_substr",2,"$offset","int",&iOfft) != PH7_OK ){
		return PH7_OK;
	}
	if( nArg > 2 && !ph7_value_is_null(apArg[2]) ){
		if( PH7_IntArgResolve(pCtx,apArg[2],"iconv_substr",3,"$length","?int",&iLen) != PH7_OK ){
			return PH7_OK;
		}
	}else{
		iLen = nIn;
	}
	if( IcvTextDecode(pCtx,&sText,zIn,nIn,sCs.iEnc,&err) != PH7_OK ){
		return PH7_OK;
	}
	if( err != ICV_OK ){
		IcvTextRelease(pCtx,&sText);
		IcvShowError(pCtx,err,ICV_SUPERSET,(int)sizeof(ICV_SUPERSET)-1,"",0);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( iOfft < 0 ){
		iOfft += sText.nChar;
		if( iOfft < 0 ){
			iOfft = 0;
		}
	}else if( iOfft > sText.nChar ){
		iOfft = sText.nChar;
	}
	if( iLen < 0 ){
		iLen += sText.nChar - iOfft;
		if( iLen < 0 ){
			iLen = 0;
		}
	}else if( iLen > sText.nChar ){
		iLen = sText.nChar;
	}
	if( iOfft + iLen > sText.nChar ){
		iLen = sText.nChar - iOfft;
	}
	if( iLen <= 0 && sCs.iEnc == ICV_ISO2022KR ){
		/* nothing to slice: php answers "" before it converts anything, so
		 * not even ISO-2022-KR's header */
		ph7_result_string(pCtx,"",0);
		IcvTextRelease(pCtx,&sText);
		return PH7_OK;
	}
	if( sCs.iEnc == ICV_ISO2022JP || IcvIsPage(sCs.iEnc) || IcvIsWide(sCs.iEnc) || IcvIsUtf7(sCs.iEnc) || IcvIsDbcs(sCs.iEnc) || sCs.iEnc == ICV_ISO2022KR || sCs.iEnc == ICV_ISO2022CN ){
		/* A slice of a SHIFTED encoding is not a slice of its bytes. php goes
		 * through code points and back, so the answer carries the shifts it
		 * needs of its own and none of the ones it inherited -- a substring
		 * that starts inside a kanji run opens with the shift into it, and one
		 * that ends there closes with the shift back out. The way back also
		 * writes a code page's character the way its encoder does, which for
		 * ArmSCII-8's five doubled punctuation marks is the ASCII byte, and a
		 * marked wide encoding's slice opens with a mark of its own --
		 * little-endian, whichever order the string was in. */
		SyBlob sOut;
		int k,iG0 = ICV_G0_ASCII;
		SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
#ifdef PH7_ENABLE_JIS
		if( sCs.iEnc == ICV_BIG5HKSCS ){
			/* php converts one character at a time into a four-byte room,
			 * so glibc queues a two-character cell's second character -- and
			 * php's final flush of that conversion hands it on PAST the slice
			 * when the slice ends on the first. Written back through the
			 * holding encoder, a lone mark is php's illegal character. */
			int nTake = (int)iLen,bBad = 0;
			if( nTake > 0 && iOfft + nTake < sText.nChar && IcvHkQueued(&sText,zIn,(int)iOfft + nTake) ){
				nTake++;
			}
			for( k = 0 ; k < nTake && !bBad ; ++k ){
				bBad = !IcvEncode(&sOut,sText.aCode[iOfft + k],sCs.iEnc,0,&iG0);
			}
			if( bBad ){
				SyBlobRelease(&sOut);
				IcvTextRelease(pCtx,&sText);
				IcvShowError(pCtx,ICV_ILLEGAL_SEQ,ICV_SUPERSET,(int)sizeof(ICV_SUPERSET)-1,"",0);
				ph7_result_bool(pCtx,0);
				return PH7_OK;
			}
			iLen = 0;
		}
#endif
		for( k = 0 ; k < (int)iLen ; ++k ){
			IcvEncodeDirect(&sOut,sText.aCode[iOfft + k],sCs.iEnc,&iG0);
		}
		IcvEncodeEnd(&sOut,sCs.iEnc,&iG0);
		ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
		SyBlobRelease(&sOut);
		IcvTextRelease(pCtx,&sText);
		return PH7_OK;
	}
	iStart = sText.aOfft[iOfft];
	iStop = sText.aOfft[iOfft + iLen];
	ph7_result_string(pCtx,&zIn[iStart],iStop - iStart);
	IcvTextRelease(pCtx,&sText);
	return PH7_OK;
}

/*
 * The search both position builtins run: the first match at or after iFrom, or
 * the LAST one when bReverse is set. Answers the character index or -1.
 */
static int IcvSearch(const icv_text *pH,const icv_text *pN,int iFrom,int bReverse)
{
	int i,iFound = -1;
	if( pN->nChar < 1 || pN->nChar > pH->nChar ){
		return -1;
	}
	for( i = iFrom ; i + pN->nChar <= pH->nChar ; ++i ){
		int k;
		for( k = 0 ; k < pN->nChar && pH->aCode[i+k] == pN->aCode[k] ; ++k ){}
		if( k == pN->nChar ){
			if( !bReverse ){
				return i;
			}
			iFound = i;
		}
	}
	return iFound;
}

/*
 * int|false iconv_strpos(string $haystack, string $needle, int $offset = 0,
 *                        ?string $encoding = null)
 * int|false iconv_strrpos(string $haystack, string $needle,
 *                         ?string $encoding = null)
 *
 * One body, because php's two differ only in four places: strrpos has no
 * $offset at all, it tests the empty needle BEFORE the encoding is looked at
 * (so an over-long name is silent there and warns in strpos), it keeps looking
 * after a match instead of stopping at the first, and it has no out-of-bounds
 * ValueError to raise.
 *
 * The ORDER below is php's and it is visible from the outside, because the two
 * halves of the search report differently. The NEEDLE goes through a whole
 * conversion, so an ill-formed one raises the same two diagnostics anything
 * else does. The HAYSTACK is walked one character at a time into a buffer
 * exactly one wide, and php's loop leaves that walk the moment a character
 * fails to convert -- WITHOUT recording why. So an ill-formed haystack is
 * silent: the search simply cannot see past the bad byte, and
 * `iconv_strpos("ab\xFFcd","cd")` is FALSE with nothing said. What it does
 * decide is the count the out-of-bounds ValueError is measured against, which
 * is why an $offset past the first bad byte raises where the same call on a
 * clean string answers false.
 */
static int IcvStrposBody(ph7_context *pCtx,int nArg,ph7_value **apArg,int bReverse)
{
	const char *zH,*zN;
	int nH,nN,err = ICV_OK,iScanned,iFound;
	sxi64 iOfft = 0;
	icv_cs sCs;
	icv_text sH,sN;
	if( nArg < 2 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zH = ph7_value_to_string(apArg[0],&nH);
	zN = ph7_value_to_string(apArg[1],&nN);
	if( bReverse && nN < 1 ){
		/* php's order: the empty needle answers false before the name is
		 * measured, which is why an over-long $encoding is silent here. */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( !IcvStrEncArg(pCtx,nArg > (bReverse ? 2 : 3) ? apArg[bReverse ? 2 : 3] : 0,&sCs) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( !bReverse && nArg > 2
	 && PH7_IntArgResolve(pCtx,apArg[2],"iconv_strpos",3,"$offset","int",&iOfft) != PH7_OK ){
		/* $offset is php's plain `int`, so a null is the deprecation the scope policy turns
		 * into a TypeError -- and it has to be REFUSED here rather than skipped,
		 * which is what treating a null argument as "not passed" would do. */
		return PH7_OK;
	}
	if( iOfft < 0 ){
		/* A negative offset counts from the end, so THIS is the one path that
		 * measures the haystack before the needle -- and the one place an
		 * ill-formed haystack is heard about at all. */
		if( !IcvEncReady(pCtx,&sCs) ){
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		if( IcvTextDecode(pCtx,&sH,zH,nH,sCs.iEnc,&err) != PH7_OK ){
			return PH7_OK;
		}
		IcvTextRelease(pCtx,&sH);
		if( err != ICV_OK ){
			IcvShowError(pCtx,err,ICV_SUPERSET,(int)sizeof(ICV_SUPERSET)-1,"",0);
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		iOfft += sH.nChar;
		if( iOfft < 0 ){
			PH7_VmThrowException(pCtx,"ValueError",
				"iconv_strpos(): Argument #3 ($offset) must be contained in argument #1 ($haystack)");
			return PH7_OK;
		}
	}
	if( nN < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php converts the NEEDLE whole before it scans, so an ill-formed needle is
	 * the same two diagnostics as an ill-formed argument anywhere else. */
	if( !IcvEncReady(pCtx,&sCs) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( IcvTextDecode(pCtx,&sN,zN,nN,sCs.iEnc,&err) != PH7_OK ){
		return PH7_OK;
	}
	if( err != ICV_OK ){
		IcvTextRelease(pCtx,&sN);
		IcvShowError(pCtx,err,ICV_SUPERSET,(int)sizeof(ICV_SUPERSET)-1,"",0);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( IcvTextDecode(pCtx,&sH,zH,nH,sCs.iEnc,&err) != PH7_OK ){
		IcvTextRelease(pCtx,&sN);
		return PH7_OK;
	}
	iScanned = sH.nChar;
	iFound = IcvSearch(&sH,&sN,bReverse ? 0 : (int)iOfft,bReverse);
	IcvTextRelease(pCtx,&sN);
	IcvTextRelease(pCtx,&sH);
	if( err != ICV_OK ){
		/* Whether the walk SAYS anything about the bad character depends on how
		 * far it got, because php hears about it from the call that converted
		 * the character BEFORE it. An error at index 0 is therefore silent, and
		 * so is one the walk never reached -- a full match ends the walk, so
		 * `iconv_strpos(str_repeat("x",100)."\xFF","xx")` answers 0 with
		 * nothing said while `iconv_strpos("ab\xFF","ab")` answers FALSE with
		 * the notice. */
		int iStop = (!bReverse && iFound >= 0) ? iFound + sN.nChar - 1 : iScanned;
		if( iScanned >= 1 && iStop >= iScanned - 1 ){
			IcvShowError(pCtx,err,ICV_SUPERSET,(int)sizeof(ICV_SUPERSET)-1,"",0);
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
	}
	if( !bReverse && iOfft > iScanned ){
		PH7_VmThrowException(pCtx,"ValueError",
			"iconv_strpos(): Argument #3 ($offset) must be contained in argument #1 ($haystack)");
		return PH7_OK;
	}
	if( iFound < 0 ){
		ph7_result_bool(pCtx,0);
	}else{
		ph7_result_int(pCtx,iFound);
	}
	return PH7_OK;
}
static int PH7_builtin_iconv_strpos(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return IcvStrposBody(pCtx,nArg,apArg,0);
}
static int PH7_builtin_iconv_strrpos(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return IcvStrposBody(pCtx,nArg,apArg,1);
}

/* --- The encoding settings --------------------------------------------- */

/*
 * array|string|false iconv_get_encoding(string $type = "all")
 *
 * php answers `iconv.input_encoding` / `output_encoding` / `internal_encoding`,
 * each falling back to `default_charset`. The scope policy removes all three of those
 * directives -- every one of them is deprecated, which is also why this
 * function's SETTER counterpart is not here at all (see the twin pair in
 * 002-integration) -- so `default_charset` is what all three answer, and
 * moving it moves them together, exactly as php does when the iconv directives
 * are left unset. $type matches case-insensitively; anything else is FALSE,
 * with no diagnostic of any kind.
 */
static int PH7_builtin_iconv_get_encoding(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	static const char * const azType[] = { "input_encoding", "output_encoding", "internal_encoding" };
	SyBlob sIni;
	const char *zType = "all";
	int nType = 3,k;
	if( nArg > 0 ){
		zType = ph7_value_to_string(apArg[0],&nType);
	}
	SyBlobInit(&sIni,&pCtx->pVm->sAllocator);
	PH7_VmIniGetStr(pCtx->pVm,"default_charset",&sIni);
	if( nType == 3 && SyStrnicmp(zType,"all",3) == 0 ){
		ph7_value *pArray = ph7_context_new_array(pCtx);
		ph7_value *pVal = ph7_context_new_scalar(pCtx);
		if( pArray == 0 || pVal == 0 ){
			SyBlobRelease(&sIni);
			return PH7_ContextMemoryError(pCtx);
		}
		ph7_value_string(pVal,(const char *)SyBlobData(&sIni),(int)SyBlobLength(&sIni));
		for( k = 0 ; k < (int)SX_ARRAYSIZE(azType) ; ++k ){
			ph7_array_add_strkey_elem(pArray,azType[k],pVal);
		}
		ph7_result_value(pCtx,pArray);
		ph7_context_release_value(pCtx,pVal);
		SyBlobRelease(&sIni);
		return PH7_OK;
	}
	for( k = 0 ; k < (int)SX_ARRAYSIZE(azType) ; ++k ){
		if( nType == (int)SyStrlen(azType[k]) && SyStrnicmp(zType,azType[k],(sxu32)nType) == 0 ){
			ph7_result_string(pCtx,(const char *)SyBlobData(&sIni),(int)SyBlobLength(&sIni));
			SyBlobRelease(&sIni);
			return PH7_OK;
		}
	}
	SyBlobRelease(&sIni);
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}

/* --- MIME header words -------------------------------------------------- */

/*
 * Convert zIn into pOut, appending NOTHING unless the whole run converts. This
 * is php's _php_iconv_appendl(), which builds its own buffer and only hands it
 * over on success -- so a header run that fails part-way leaves no partial
 * bytes behind, which is visible whenever CONTINUE_ON_ERROR lets the scan go on
 * afterwards.
 */
static int IcvAppendConv(ph7_context *pCtx,SyBlob *pOut,const char *zIn,int nIn,
	int iFrom,const icv_cs *pTo)
{
	SyBlob sTmp;
	int rc;
	SyBlobInit(&sTmp,&pCtx->pVm->sAllocator);
	rc = IcvConvert(&sTmp,zIn,nIn,iFrom,pTo,0);
	if( rc == ICV_OK ){
		SyBlobAppend(pOut,SyBlobData(&sTmp),SyBlobLength(&sTmp));
	}
	SyBlobRelease(&sTmp);
	return rc;
}


/*
 * base64, in the two shapes RFC 2047 needs. The DECODER is php's
 * php_base64_decode() in its non-strict mode: every byte outside the alphabet
 * is skipped, and a partial final group contributes what its bits allow, so
 * "!!!" decodes to the empty string rather than failing.
 */
static const signed char aIcvB64[128] = {
	-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
	-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
	-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,62,-1,-1,-1,63,
	52,53,54,55,56,57,58,59,60,61,-1,-1,-1,-2,-1,-1,
	-1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,
	15,16,17,18,19,20,21,22,23,24,25,-1,-1,-1,-1,-1,
	-1,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,
	41,42,43,44,45,46,47,48,49,50,51,-1,-1,-1,-1,-1
};
static void IcvBase64Encode(SyBlob *pOut,const unsigned char *z,int n)
{
	static const char zAlpha[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	char zGrp[4];
	int i = 0;
	while( i + 2 < n ){
		sxu32 v = ((sxu32)z[i] << 16) | ((sxu32)z[i+1] << 8) | z[i+2];
		zGrp[0] = zAlpha[(v >> 18) & 0x3F]; zGrp[1] = zAlpha[(v >> 12) & 0x3F];
		zGrp[2] = zAlpha[(v >> 6) & 0x3F];  zGrp[3] = zAlpha[v & 0x3F];
		SyBlobAppend(pOut,zGrp,4);
		i += 3;
	}
	if( i < n ){
		sxu32 v = (sxu32)z[i] << 16;
		int nRem = n - i;
		if( nRem > 1 ){
			v |= (sxu32)z[i+1] << 8;
		}
		zGrp[0] = zAlpha[(v >> 18) & 0x3F];
		zGrp[1] = zAlpha[(v >> 12) & 0x3F];
		zGrp[2] = nRem > 1 ? zAlpha[(v >> 6) & 0x3F] : '=';
		zGrp[3] = '=';
		SyBlobAppend(pOut,zGrp,4);
	}
}
/* How many base64 characters n input bytes become. */
static int IcvBase64Len(int n)
{
	return ((n + 2) / 3) * 4;
}
static void IcvBase64Decode(SyBlob *pOut,const char *z,int n)
{
	sxu32 v = 0;
	int i,nBit = 0;
	for( i = 0 ; i < n ; ++i ){
		int c = (unsigned char)z[i];
		int d = (c < 128) ? aIcvB64[c] : -1;
		if( d < 0 ){
			/* php's non-strict decoder skips EVERYTHING outside the alphabet,
			 * and that includes the padding: `=` is counted and stepped over,
			 * not treated as the end, so ":!!!=ZZ" still decodes its "ZZ". */
			continue;
		}
		v = (v << 6) | (sxu32)d;
		nBit += 6;
		if( nBit >= 8 ){
			unsigned char b = (unsigned char)((v >> (nBit - 8)) & 0xFF);
			SyBlobAppend(pOut,&b,1);
			nBit -= 8;
		}
	}
}

/*
 * quoted-printable, php's php_quot_print_decode() with `replace_us_by_ws` on --
 * which is the `Q` of RFC 2047, where `_` stands for a space. Answers 0 for the
 * strings php refuses (a `=` followed by one hex digit and a non-hex one, and a
 * soft break that runs off the end); those are what make its caller fall back
 * to the raw encoded word. Stops at a NUL, as php's does.
 */
static int IcvQPrintDecode(SyBlob *pOut,const char *z,int n,int bUnderscore)
{
	int i = 0;
	while( i < n && z[i] != 0 ){
		int c = (unsigned char)z[i];
		if( c != '=' ){
			unsigned char b = (unsigned char)((bUnderscore && c == '_') ? ' ' : c);
			SyBlobAppend(pOut,&b,1);
			i++;
			continue;
		}
		i++;
		if( i >= n || z[i] == 0 ){
			break;
		}
		if( SyisHex(z[i]) ){
			int hi = SyHexToint(z[i]);
			if( i + 1 >= n || !SyisHex(z[i+1]) ){
				return 0;
			}
			{
				unsigned char b = (unsigned char)((hi << 4) | SyHexToint(z[i+1]));
				SyBlobAppend(pOut,&b,1);
			}
			i += 2;
			continue;
		}
		/* A soft line break: any run of spaces and tabs, then the newline. */
		while( z[i] == ' ' || z[i] == '\t' ){
			i++;
			if( i >= n || z[i] == 0 ){
				return 0;
			}
		}
		if( z[i] != '\r' && z[i] != '\n' ){
			return 0;
		}
		if( z[i] == '\r' && i + 1 < n && z[i+1] == '\n' ){
			i++;
		}
		i++;
	}
	return 1;
}

/* php's qp_table: 1 = the byte may be written as itself, 3 = it needs `=XX`. */
static int IcvQPrintCost(int c)
{
	if( c < 0x21 || c > 0x7E || c == '=' || c == '?' || c == '_' ){
		return 3;
	}
	return 1;
}

#define ICV_SCHEME_B64 0
#define ICV_SCHEME_QP  1

/*
 * php's _php_iconv_mime_encode(). The line budget is a single running counter
 * that every piece of the header subtracts from, and the two schemes spend it
 * differently: base64 works out how many INPUT bytes fit a line by arithmetic
 * (`(char_cnt - 2) / 4 * 3`, minus a four-byte reserve), while quoted-printable
 * converts a candidate run, PRICES it through the table above, and shrinks the
 * run until the price fits -- which is why a value made of three-byte
 * characters wraps where it does. The counter is charged the field name's RAW
 * byte length even when the name is dropped for not being ASCII.
 */
static int IcvMimeEncode(ph7_context *pCtx,SyBlob *pOut,
	const char *zName,int nName,const char *zVal,int nVal,
	sxi64 iMaxLine,const char *zLf,int nLf,int iScheme,
	const icv_cs *pTo,const char *zToName,int nToName,int iFrom)
{
	SyBlob sChunk;
	icv_cd sCd;
	sxi64 iBudget;
	int i = 0,rc = ICV_OK;
	if( (sxi64)nName + 2 >= iMaxLine || (sxi64)nToName + 12 >= iMaxLine ){
		return ICV_TOO_BIG;
	}
	sCd.iFrom = iFrom;
	sCd.pTo = pTo;
	IcvCdReset(&sCd);
	iBudget = iMaxLine;
	SyBlobInit(&sChunk,&pCtx->pVm->sAllocator);
	/* The field NAME goes out in ASCII, and php ignores whether that worked --
	 * so a name carrying a byte ASCII cannot hold contributes NOTHING (the
	 * append is all-or-nothing) while still costing its raw length. */
	{
		icv_cs sAscii;
		sAscii.iEnc = ICV_ASCII;
		sAscii.bTranslit = 0;
		sAscii.bIgnore = 0;
		sAscii.nName = 0;
		(void)IcvAppendConv(pCtx,pOut,zName,nName,iFrom,&sAscii);
	}
	iBudget -= nName;
	SyBlobAppend(pOut,": ",2);
	iBudget -= 2;
	do{
		/* `=?`, the charset, `?`, the scheme letter, `?` and the closing `?=`;
		 * base64 needs one more character than quoted-printable can get away
		 * with, which is what makes the two minimums differ. */
		sxi64 iMinWord = 7 + nToName + (iScheme == ICV_SCHEME_B64 ? 4 : 3);
		if( iBudget < iMinWord + nLf + 1 ){
			SyBlobAppend(pOut,zLf,(sxu32)nLf);
			SyBlobAppend(pOut," ",1);
			iBudget = iMaxLine - 1;
		}
		SyBlobAppend(pOut,"=?",2);
		SyBlobAppend(pOut,zToName,(sxu32)nToName);
		SyBlobAppend(pOut,"?",1);
		SyBlobAppend(pOut,iScheme == ICV_SCHEME_B64 ? "B" : "Q",1);
		SyBlobAppend(pOut,"?",1);
		iBudget -= 2 + nToName + 3;
		if( iScheme == ICV_SCHEME_B64 ){
			/* php converts into a buffer of (budget - 2) / 4 * 3 bytes minus
			 * a reserve, then flushes into the reserve; when the flush -- the
			 * shift back to ASCII -- does not fit, it resets the descriptor,
			 * grows the reserve by four and converts the word again. */
			sxi64 iOutSize = (iBudget - 2) / 4 * 3,iReserved = 4;
			int iIni = i;
			for(;;){
				sxi64 nLeft;
				SyBlobReset(&sChunk);
				if( iOutSize <= iReserved ){
					rc = ICV_TOO_BIG;
					break;
				}
				nLeft = iOutSize - iReserved;
				rc = IcvCdConvert(&sCd,&sChunk,(const unsigned char *)zVal,nVal,&i,&nLeft);
				if( rc == ICV_TOO_BIG && i != iIni ){
					rc = ICV_OK;
				}
				if( rc != ICV_OK ){
					/* E2BIG having consumed nothing is php's refusal too */
					break;
				}
				nLeft += iReserved;
				if( IcvCdFlush(&sCd,&sChunk,&nLeft) == ICV_OK ){
					break;
				}
				IcvCdReset(&sCd);
				iReserved += 4;
				i = iIni;
			}
			if( rc != ICV_OK ){
				break;
			}
			if( IcvBase64Len((int)SyBlobLength(&sChunk)) > iBudget ){
				rc = ICV_UNKNOWN_ERR;
				break;
			}
			IcvBase64Encode(pOut,(const unsigned char *)SyBlobData(&sChunk),
				(int)SyBlobLength(&sChunk));
			iBudget -= IcvBase64Len((int)SyBlobLength(&sChunk));
		}else{
			/* php converts a run into (budget - 2) bytes, flushes after it
			 * (a flush that does not fit is ignored, and then the descriptor
			 * STAYS shifted, so the next attempt's kanji come out with no
			 * shift in front of them -- php's answer too), prices the bytes,
			 * and shrinks the run until the price fits. */
			sxi64 iOutSize = iBudget - 2;
			int iIni = i,k,iCost = 0;
			for(;;){
				sxi64 nLeft = iOutSize;
				if( iOutSize <= 0 ){
					rc = ICV_UNKNOWN_ERR;
					break;
				}
				SyBlobReset(&sChunk);
				rc = IcvCdConvert(&sCd,&sChunk,(const unsigned char *)zVal,nVal,&i,&nLeft);
				if( rc == ICV_TOO_BIG ){
					/* E2BIG having consumed nothing: php's own refusal, which
					 * keeps this from emitting an empty word for ever */
					rc = i != iIni ? ICV_OK : ICV_UNKNOWN_ERR;
				}
				if( rc != ICV_OK ){
					break;
				}
				(void)IcvCdFlush(&sCd,&sChunk,&nLeft);
				iCost = 0;
				for( k = 0 ; k < (int)SyBlobLength(&sChunk) ; ++k ){
					iCost += IcvQPrintCost(((const unsigned char *)SyBlobData(&sChunk))[k]);
				}
				if( iCost <= iBudget - 2 ){
					break;
				}
				iOutSize -= ((iCost - (iBudget - 2)) + 2) / 3;
				i = iIni;
			}
			if( rc != ICV_OK ){
				break;
			}
			for( k = 0 ; k < (int)SyBlobLength(&sChunk) ; ++k ){
				int c = ((const unsigned char *)SyBlobData(&sChunk))[k];
				if( IcvQPrintCost(c) == 1 ){
					char b = (char)c;
					SyBlobAppend(pOut,&b,1);
					iBudget--;
				}else{
					static const char zHex[] = "0123456789ABCDEF";
					char zEsc[3];
					zEsc[0] = '='; zEsc[1] = zHex[(c >> 4) & 0x0F]; zEsc[2] = zHex[c & 0x0F];
					SyBlobAppend(pOut,zEsc,3);
					iBudget -= 3;
				}
			}
			IcvCdReset(&sCd);
		}
		SyBlobAppend(pOut,"?=",2);
		iBudget -= 2;
	}while( i < nVal );
	SyBlobRelease(&sChunk);
	return rc;
}

/*
 * php's _php_iconv_mime_decode(), a thirteen-state scanner over the header
 * text. What makes it a scanner rather than a matcher is what it does with the
 * things RFC 2047 does not allow: an encoded word that turns out not to be one
 * is re-emitted as the RAW TEXT it was, from the '=' the scan started at, and
 * the whitespace BETWEEN two encoded words is dropped while whitespace between
 * a word and plain text is kept -- which is why `=?..?= =?..?=` joins and
 * `=?..?= x` does not.
 *
 * $mode carries two bits. STRICT (1) refuses the non-RFC forms php otherwise
 * accepts -- an encoded word not followed by whitespace, above all -- and
 * CONTINUE_ON_ERROR (2) turns every refusal into "emit the raw word and carry
 * on". *pNext is left at the byte the scan stopped on, which is how
 * iconv_mime_decode_headers() walks a whole header block one field at a time.
 */
static int IcvMimeDecode(ph7_context *pCtx,SyBlob *pOut,const char *zIn,int nIn,
	const icv_cs *pTo,int *pNext,int *pbTouched,int iMode)
{
	SyBlob sWord;
	const char *z = zIn;
	int i = 0,rc = ICV_OK;
	int iState = 0,iScheme = ICV_SCHEME_B64,nLeft,bTouched = 0;
	int iWord = -1,iSpaces = -1,iCsName = -1,nCsName = 0,iText = -1,nText = 0;
	icv_cs sWordCs;
	int bStrict = (iMode & 1) != 0,bGoOn = (iMode & 2) != 0;
	SyBlobInit(&sWord,&pCtx->pVm->sAllocator);
	sWordCs.iEnc = -1;
	sWordCs.bTranslit = 0;
	sWordCs.bIgnore = 0;
	sWordCs.nName = 0;
	/*
	 * Emit z[iFrom..iTo) as literal text. php converts it from US-ASCII into the
	 * output charset, so a byte over 0x7F cannot go -- and what happens then is
	 * NOT one rule but three, because php checks the conversion's answer at some
	 * of these sites and not others. HARD fails whatever $mode says; CHECKED is
	 * the one CONTINUE_ON_ERROR was written for; SILENT drops the byte and says
	 * nothing, which is why a stray high byte AFTER a complete encoded word
	 * disappears while the same byte inside one is a failure.
	 */
/* php's _php_iconv_appendl() is ALL OR NOTHING: it converts into a buffer of
 * its own and only hands that to the output when the whole run went, so a run
 * that fails part-way appends nothing at all. And with a NULL source it appends
 * nothing and answers success, which is what an already-consumed `encoded_word`
 * becomes -- load-bearing, because state 9 stays in state 9 and re-runs for
 * every character after a word it could not convert. */
#define ICV_RAW_AT(iFrom,iTo,eMode) do { \
		int rcRaw = (iFrom) < 0 ? ICV_OK \
			: IcvAppendConv(pCtx,pOut,&z[iFrom],(iTo) - (iFrom),ICV_ASCII,pTo); \
		bTouched = 1; \
		if( (eMode) != 2 ){ \
			/* php's `err` is a RUNNING variable at the checked sites: a later \
			 * successful append assigns SUCCESS over an earlier failure, so a \
			 * refusal recorded mid-scan can still be forgotten. The silent \
			 * sites never touch it at all. */ \
			rc = rcRaw; \
			if( rcRaw != ICV_OK && ((eMode) == 1 || !bGoOn) ){ \
				goto done; \
			} \
			if( rcRaw != ICV_OK ){ rc = ICV_OK; } \
		} \
	} while(0)
#define ICV_RAW(iFrom,iTo)        ICV_RAW_AT(iFrom,iTo,0)
#define ICV_RAW_HARD(iFrom,iTo)   ICV_RAW_AT(iFrom,iTo,1)
#define ICV_RAW_SILENT(iFrom,iTo) ICV_RAW_AT(iFrom,iTo,2)
	/*
	 * php walks with a POSITION and a separate COUNT, and the two go out of step
	 * on purpose: several states rewind the position by one (`--p1`) without
	 * giving the count back, so the scan re-reads a byte and then stops one byte
	 * SHORT of the end. That is not an accident of style -- it is what makes
	 * `iconv_mime_decode("UHLDvGZ1bmc=\r\n")` a "Malformed string": the final
	 * "\n" is never reached, so the scanner ends mid-EOL instead of after one.
	 */
	nLeft = nIn;
	while( nLeft > 0 ){
		int c = (unsigned char)z[i];
		int bEos = 0;
		switch( iState ){
		case 0:   /* anything at all */
			if( c == '\r' ){ iState = 7; break; }
			if( c == '\n' ){ iState = 8; break; }
			if( c == '=' ){ iWord = i; iState = 1; break; }
			if( c == ' ' || c == '\t' ){ iSpaces = i; iState = 11; break; }
			ICV_RAW(i,i+1);
			iWord = -1;
			if( bStrict ){ iState = 12; }
			break;
		case 1:   /* after '=': expecting '?' */
			if( c != '?' ){
				if( c == '\r' || c == '\n' ){ i--; }
				ICV_RAW_HARD(iWord,i+1);
				iWord = -1;
				iState = bStrict ? 12 : 0;
				break;
			}
			iCsName = i + 1;
			iState = 2;
			break;
		case 2:   /* the charset name */
			if( c == '\r' || c == '\n' ){
				i--;
				ICV_RAW_HARD(iWord,i+1);
				iCsName = -1;
				iState = bStrict ? 12 : 0;
				break;
			}
			if( c != '?' && c != '*' ){
				break;
			}
			nCsName = i - iCsName;
			if( nCsName > ICV_CSNMAXLEN + 15 ){
				/* php's own 80-byte scratch buffer for the name. */
				if( !bGoOn ){ rc = ICV_MALFORMED; goto done; }
				ICV_RAW_HARD(iWord,i+1);
				iWord = -1;
				iState = bStrict ? 12 : 0;
				break;
			}
			IcvParseCharset(&z[iCsName],nCsName,&sWordCs);
			if( sWordCs.iEnc < 0 || IcvPairRefused(sWordCs.iEnc,pTo->iEnc) ){
				if( !bGoOn ){
					rc = ICV_WRONG_CHARSET;
					goto done;
				}
				/* php skips to the end of the word and hands it over raw. */
				{
					int nQ = 2;
					while( nQ > 0 && nLeft > 1 ){
						if( z[++i] == '?' ){ nQ--; }
						nLeft--;
					}
					if( i + 1 < nIn && z[i+1] == '=' ){
						i++;
						if( nLeft > 1 ){ nLeft--; }
					}
				}
				ICV_RAW_HARD(iWord,i+1);
				iState = 12;
				break;
			}
			iState = (c == '*') ? 10 : 3;
			break;
		case 3:   /* the scheme letter */
			if( c == 'b' || c == 'B' ){ iScheme = ICV_SCHEME_B64; iState = 4; break; }
			if( c == 'q' || c == 'Q' ){ iScheme = ICV_SCHEME_QP; iState = 4; break; }
			if( !bGoOn ){ rc = ICV_MALFORMED; goto done; }
			ICV_RAW_HARD(iWord,i+1);
			iWord = -1;
			iState = bStrict ? 12 : 0;
			break;
		case 4:   /* expecting '?' */
			if( c != '?' ){
				if( !bGoOn ){ rc = ICV_MALFORMED; goto done; }
				ICV_RAW_HARD(iWord,i+1);
				iWord = -1;
				iState = bStrict ? 12 : 0;
				break;
			}
			iText = i + 1;
			iState = 5;
			break;
		case 5:   /* the encoded text */
			if( c == '?' ){
				nText = i - iText;
				iState = 6;
			}
			break;
		case 6:   /* expecting the closing '=' */
			if( c != '=' ){
				if( !bGoOn ){ rc = ICV_MALFORMED; goto done; }
				ICV_RAW_HARD(iWord,i+1);
				iWord = -1;
				iState = bStrict ? 12 : 0;
				break;
			}
			iState = 9;
			if( nLeft == 1 ){
				bEos = 1;
			}else{
				break;
			}
			/* fall through -- the word ended with the string */
			/* FALLTHROUGH */
		case 9:   /* what follows a complete word */
			if( !bEos && c != '\r' && c != '\n' && c != ' ' && c != '\t' && bStrict ){
				ICV_RAW_HARD(iWord,i+1);
				iState = 12;
				break;
			}
			SyBlobReset(&sWord);
			if( iScheme == ICV_SCHEME_B64 ){
				IcvBase64Decode(&sWord,&z[iText],nText);
			}else if( !IcvQPrintDecode(&sWord,&z[iText],nText,1) ){
				if( !bGoOn ){ rc = ICV_UNKNOWN_ERR; goto done; }
				ICV_RAW_HARD(iWord,i+1);
				iWord = -1;
				iState = bStrict ? 12 : 0;
				break;
			}
			{
				int rcW;
				bTouched = 1;
				rcW = IcvAppendConv(pCtx,pOut,(const char *)SyBlobData(&sWord),
					(int)SyBlobLength(&sWord),sWordCs.iEnc,pTo);
				if( rcW != ICV_OK ){
					if( !bGoOn ){ rc = rcW; goto done; }
					/* php hands the raw word over and carries on. If THAT will
					 * not convert either it keeps the failure in `err` and stays
					 * in this state, so the next character re-runs the whole
					 * branch; when it DOES convert the state moves on below. */
				rc = iWord < 0 ? ICV_OK
						: IcvAppendConv(pCtx,pOut,&z[iWord],i - iWord,ICV_ASCII,pTo);
					bTouched = 1;
					iWord = -1;
					if( rc != ICV_OK ){
						break;
					}
				}
			}
			if( bEos ){
				iState = 0;
				break;
			}
			if( c == '\r' ){ iState = 7; break; }
			if( c == '\n' ){ iState = 8; break; }
			if( c == '=' ){ iWord = i; iState = 1; break; }
			if( c == ' ' || c == '\t' ){ iSpaces = i; iState = 11; break; }
			bTouched = 1;
			ICV_RAW_SILENT(i,i+1);
			iState = 12;
			break;
		case 7:   /* after CR: expecting LF */
			if( c == '\n' ){
				iState = 8;
			}else{
				SyBlobAppend(pOut,"\r",1);
				bTouched = 1;
				ICV_RAW_SILENT(i,i+1);
				iState = 0;
			}
			break;
		case 8:   /* after a newline: is the next line a continuation? */
			if( c != ' ' && c != '\t' ){
				/* The field ended here. Rewinding the position and setting the
				 * count to one leaves *pNext pointing AT this character, so the
				 * caller's next field starts on it. */
				nLeft = 1;
				i--;
				break;
			}
			if( iWord < 0 ){
				SyBlobAppend(pOut," ",1);
				bTouched = 1;
			}
			iSpaces = -1;
			iState = 11;
			break;
		case 10:  /* a language tag after the charset: dismissed */
			if( c == '?' ){ iState = 3; }
			break;
		case 11:  /* a run of whitespace */
			if( c == '\r' ){ iState = 7; break; }
			if( c == '\n' ){ iState = 8; break; }
			if( c == '=' ){
				/* Whitespace BETWEEN two encoded words disappears; whitespace
				 * that followed plain text does not. */
				if( iSpaces >= 0 && iWord < 0 ){
					bTouched = 1;
					ICV_RAW_SILENT(iSpaces,i);
					iSpaces = -1;
				}
				iWord = i;
				iState = 1;
				break;
			}
			if( c == ' ' || c == '\t' ){
				break;
			}
			if( iSpaces >= 0 ){
				ICV_RAW_SILENT(iSpaces,i);
			}
			iSpaces = -1;
			bTouched = 1;
			ICV_RAW_SILENT(i,i+1);
			iWord = -1;
			iState = bStrict ? 12 : 0;
			break;
		case 12:  /* plain text */
			if( c == '\r' ){ iState = 7; break; }
			if( c == '\n' ){ iState = 8; break; }
			if( c == ' ' || c == '\t' ){ iSpaces = i; iState = 11; break; }
			if( c == '=' && !bStrict ){ iWord = i; iState = 1; break; }
			bTouched = 1;
			ICV_RAW_SILENT(i,i+1);
			break;
		}
		nLeft--;
		i++;
	}
	switch( iState ){
	case 0: case 8: case 11: case 12:
		break;
	default:
		if( bGoOn ){
			if( iState == 1 ){
				SyBlobAppend(pOut,"=",1);
			}
			/* CONTINUE_ON_ERROR clears whatever the scan recorded on its way
			 * through, which is why a header full of bytes the output charset
			 * cannot hold comes back as the empty string rather than FALSE. */
			rc = ICV_OK;
		}else{
			rc = ICV_MALFORMED;
		}
		break;
	}
done:
	SyBlobRelease(&sWord);
	if( pNext ){
		*pNext = i;
	}
	if( pbTouched ){
		*pbTouched = bTouched;
	}
	return rc;
}
#undef ICV_RAW_AT
#undef ICV_RAW
#undef ICV_RAW_HARD
#undef ICV_RAW_SILENT

/*
 * Read one option out of an OPTIONS array. php reads three of the five as
 * STRINGS ONLY -- a non-string `scheme`, `input-charset` or `output-charset` is
 * not coerced, it is ignored -- so those need no conversion at all and the
 * array is never touched. The other two ARE coerced, and a coercion has to go
 * through a scratch copy: `ph7_value_to_xxx()` converts the value it is handed,
 * which would rewrite the caller's own array (a recorded defect, four
 * builtins share it).
 */
static const char * IcvOptionRawStr(ph7_value *pOpt,const char *zKey,int *pnOut)
{
	ph7_value *pV = ph7_array_fetch(pOpt,zKey,(int)SyStrlen(zKey));
	if( pV == 0 || !ph7_value_is_string(pV) ){
		return 0;
	}
	return ph7_value_to_string(pV,pnOut);
}
static int IcvOptionInt(ph7_context *pCtx,ph7_value *pOpt,const char *zKey,sxi64 *pOut)
{
	ph7_value *pV = ph7_array_fetch(pOpt,zKey,(int)SyStrlen(zKey));
	if( pV == 0 ){
		return 0;
	}
	SXUNUSED(pCtx);
	*pOut = PH7_ValuePeekInt64(pV);
	return 1;
}
/* Copy one option into pOut as a string, coercing whatever it is. */
static int IcvOptionCopyStr(ph7_context *pCtx,ph7_value *pOpt,const char *zKey,SyBlob *pOut)
{
	ph7_value *pV = ph7_array_fetch(pOpt,zKey,(int)SyStrlen(zKey));
	ph7_value sScratch,*pCopy;
	const char *z;
	int n = 0;
	if( pV == 0 ){
		return 0;
	}
	PH7_MemObjInit(pCtx->pVm,&sScratch);
	pCopy = PH7_ValuePeek(pV,&sScratch);
	z = ph7_value_to_string(pCopy,&n);
	if( n > 0 ){
		SyBlobAppend(pOut,z,(sxu32)n);
	}
	PH7_MemObjRelease(&sScratch);
	return 1;
}

/*
 * string|false iconv_mime_encode(string $field_name, string $field_value,
 *                                array $options = [])
 *
 * The five options php reads, and the exact way it reads them: `scheme` is one
 * LETTER (its first, case-insensitively, and anything but B/b/Q/q leaves the
 * default alone rather than failing), `input-charset` and `output-charset` are
 * only honoured when they are non-empty STRINGS, `line-length` goes through an
 * ordinary int cast, and `line-break-chars` is taken as a string whatever it is.
 */
static int PH7_builtin_iconv_mime_encode(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zName,*zVal,*zLf = "\r\n",*zIn = 0,*zOut = 0;
	int nName,nVal,nLf = 2,nIn = 0,nOut = 0,iScheme = ICV_SCHEME_B64,err;
	sxi64 iMaxLine = 76;
	icv_cs sFrom,sTo;
	SyBlob sOut,sIniLf,sIniIn,sIniOut,sIniCharset;
	ph7_value *pOpt;
	if( nArg < 2 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zName = ph7_value_to_string(apArg[0],&nName);
	zVal = ph7_value_to_string(apArg[1],&nVal);
	SyBlobInit(&sIniLf,&pCtx->pVm->sAllocator);
	SyBlobInit(&sIniIn,&pCtx->pVm->sAllocator);
	SyBlobInit(&sIniOut,&pCtx->pVm->sAllocator);
	SyBlobInit(&sIniCharset,&pCtx->pVm->sAllocator);
	PH7_VmIniGetStr(pCtx->pVm,"default_charset",&sIniCharset);
	zIn = (const char *)SyBlobData(&sIniCharset);
	nIn = (int)SyBlobLength(&sIniCharset);
	zOut = zIn;
	nOut = nIn;
	pOpt = (nArg > 2 && ph7_value_is_array(apArg[2])) ? apArg[2] : 0;
	if( pOpt ){
		const char *zS;
		int nS = 0;
		if( (zS = IcvOptionRawStr(pOpt,"scheme",&nS)) != 0 && nS > 0 ){
			/* One LETTER, case-insensitively, and anything but B or Q leaves the
			 * default where it was rather than failing. */
			int c = IcvUpper((unsigned char)zS[0]);
			if( c == 'B' ){ iScheme = ICV_SCHEME_B64; }
			else if( c == 'Q' ){ iScheme = ICV_SCHEME_QP; }
		}
		if( (zS = IcvOptionRawStr(pOpt,"input-charset",&nS)) != 0 ){
			if( nS >= ICV_CSNMAXLEN ){
				err = ICV_TOO_LONG;
				goto fail;
			}
			if( nS > 0 ){
				SyBlobAppend(&sIniIn,zS,(sxu32)nS);
				zIn = (const char *)SyBlobData(&sIniIn);
				nIn = nS;
			}
		}
		if( (zS = IcvOptionRawStr(pOpt,"output-charset",&nS)) != 0 ){
			if( nS >= ICV_CSNMAXLEN ){
				err = ICV_TOO_LONG;
				goto fail;
			}
			if( nS > 0 ){
				SyBlobAppend(&sIniOut,zS,(sxu32)nS);
				zOut = (const char *)SyBlobData(&sIniOut);
				nOut = nS;
			}
		}
		IcvOptionInt(pCtx,pOpt,"line-length",&iMaxLine);
		if( IcvOptionCopyStr(pCtx,pOpt,"line-break-chars",&sIniLf) ){
			zLf = (const char *)SyBlobData(&sIniLf);
			nLf = (int)SyBlobLength(&sIniLf);
		}
	}
	/* php measures the LINE BUDGET before it opens a converter, so a header
	 * that cannot fit is refused whatever the charsets say. (php compares the
	 * budget as a size_t, so a NEGATIVE `line-length` is a huge one there and it
	 * dies in the allocator instead -- "Possible integer overflow in memory
	 * allocation"; PHL compares signed, so it lands on the same refusal every
	 * other impossible budget gets. Recorded.) */
	if( (sxi64)nName + 2 >= iMaxLine || (sxi64)nOut + 12 >= iMaxLine ){
		err = ICV_TOO_BIG;
		goto fail;
	}
	IcvParseCharset(zIn,nIn,&sFrom);
	IcvParseCharset(zOut,nOut,&sTo);
	if( sFrom.iEnc < 0 || sTo.iEnc < 0 || IcvPairRefused(sFrom.iEnc,sTo.iEnc) ){
		err = ICV_WRONG_CHARSET;
		goto fail;
	}
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	err = IcvMimeEncode(pCtx,&sOut,zName,nName,zVal,nVal,iMaxLine,zLf,nLf,
		iScheme,&sTo,zOut,nOut,sFrom.iEnc);
	if( err == ICV_OK ){
		ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	}
	SyBlobRelease(&sOut);
	if( err != ICV_OK ){
		goto fail;
	}
	SyBlobRelease(&sIniLf); SyBlobRelease(&sIniIn);
	SyBlobRelease(&sIniOut); SyBlobRelease(&sIniCharset);
	return PH7_OK;
fail:
	if( err == ICV_TOO_LONG ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"Encoding parameter exceeds the maximum allowed length of %d characters",
			ICV_CSNMAXLEN);
	}else{
		IcvShowError(pCtx,err,zOut,nOut,zIn,nIn);
	}
	ph7_result_bool(pCtx,0);
	SyBlobRelease(&sIniLf); SyBlobRelease(&sIniIn);
	SyBlobRelease(&sIniOut); SyBlobRelease(&sIniCharset);
	return PH7_OK;
}

/* Resolve the `?string $encoding = null` the two decoders share: php's
 * internal encoding, with only the length cap raised here. */
static int IcvMimeDecodeArgs(ph7_context *pCtx,int nArg,ph7_value **apArg,
	icv_cs *pCs,sxi64 *pMode)
{
	*pMode = 0;
	if( nArg > 1 && !ph7_value_is_null(apArg[1])
	 && PH7_IntArgResolve(pCtx,apArg[1],"iconv_mime_decode",2,"$mode","int",pMode) != PH7_OK ){
		return 0;
	}
	if( !IcvStrEncArg(pCtx,nArg > 2 ? apArg[2] : 0,pCs) ){
		return 0;
	}
	if( pCs->iEnc < 0 ){
		/* php names the source `"???"` here: the decoder learns the real one
		 * word by word, so there is nothing to report but the target. */
		IcvShowError(pCtx,ICV_WRONG_CHARSET,pCs->zName,pCs->nName,"???",3);
		return 0;
	}
	return 1;
}

/* string|false iconv_mime_decode(string $string, int $mode = 0,
 *                                ?string $encoding = null) */
static int PH7_builtin_iconv_mime_decode(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zIn;
	int nIn,err;
	sxi64 iMode;
	icv_cs sCs;
	SyBlob sOut;
	if( nArg < 1 || !IcvMimeDecodeArgs(pCtx,nArg,apArg,&sCs,&iMode) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zIn = ph7_value_to_string(apArg[0],&nIn);
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	err = IcvMimeDecode(pCtx,&sOut,zIn,nIn,&sCs,0,0,(int)iMode);
	if( err == ICV_OK ){
		ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	}else{
		IcvShowError(pCtx,err,sCs.zName,sCs.nName,"???",3);
		ph7_result_bool(pCtx,0);
	}
	SyBlobRelease(&sOut);
	return PH7_OK;
}

/*
 * array|false iconv_mime_decode_headers(string $headers, int $mode = 0,
 *                                       ?string $encoding = null)
 *
 * Decode one field at a time, splitting each at its FIRST ':' -- a line with
 * none is dropped entirely, which is what ends the walk at the blank line that
 * separates headers from a body. A name seen twice becomes a LIST, and the
 * first value is kept as a plain string until the second arrives.
 */
static int PH7_builtin_iconv_mime_decode_headers(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zIn;
	int nIn,i = 0,err = ICV_OK;
	sxi64 iMode;
	icv_cs sCs;
	ph7_value *pArray,*pVal;
	if( nArg < 1 || !IcvMimeDecodeArgs(pCtx,nArg,apArg,&sCs,&iMode) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zIn = ph7_value_to_string(apArg[0],&nIn);
	pArray = ph7_context_new_array(pCtx);
	pVal = ph7_context_new_scalar(pCtx);
	if( pArray == 0 || pVal == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	while( i < nIn ){
		SyBlob sLine;
		const char *zLine;
		int nLine,iColon,iNext = 0,k,bTouched = 0;
		SyBlobInit(&sLine,&pCtx->pVm->sAllocator);
		err = IcvMimeDecode(pCtx,&sLine,&zIn[i],nIn - i,&sCs,&iNext,&bTouched,(int)iMode);
		if( err != ICV_OK ){
			SyBlobRelease(&sLine);
			break;
		}
		nLine = (int)SyBlobLength(&sLine);
		if( !bTouched ){
			/* php's buffer is still NULL here -- nothing was appended AT ALL,
			 * not even zero bytes -- and it leaves the loop. That is the blank
			 * line that ends a header block, so a body beyond it is never read;
			 * a field whose value is EMPTY did append and keeps the walk going. */
			SyBlobRelease(&sLine);
			break;
		}
		zLine = (const char *)SyBlobData(&sLine);
		for( iColon = 0 ; iColon < nLine && zLine[iColon] != ':' ; ++iColon ){}
		if( iColon < nLine ){
			ph7_value *pSlot;
			k = iColon + 1;
			while( k < nLine && (zLine[k] == ' ' || zLine[k] == '\t') ){ k++; }
			ph7_value_string(pVal,&zLine[k],nLine - k);
			pSlot = ph7_array_fetch(pArray,zLine,iColon);
			if( pSlot == 0 ){
				PH7_HashmapInsertRawKey((ph7_hashmap *)pArray->x.pOther,
					zLine,(sxu32)iColon,pVal);
			}else{
				/* A name seen twice becomes a LIST -- and the first value was
				 * stored as a plain string, so it has to be lifted into one
				 * now, which is php's own shape for a repeated header. */
				if( !ph7_value_is_array(pSlot) ){
					ph7_value *pList = ph7_context_new_array(pCtx);
					if( pList == 0 ){
						SyBlobRelease(&sLine);
						ph7_context_release_value(pCtx,pVal);
						return PH7_ContextMemoryError(pCtx);
					}
					ph7_array_add_strkey_elem(pList,0,pSlot);
					ph7_array_add_strkey_elem(pList,0,pVal);
					PH7_HashmapInsertRawKey((ph7_hashmap *)pArray->x.pOther,
						zLine,(sxu32)iColon,pList);
					ph7_context_release_value(pCtx,pList);
				}else{
					ph7_array_add_strkey_elem(pSlot,0,pVal);
				}
			}
			ph7_value_reset_string_cursor(pVal);
		}
		SyBlobRelease(&sLine);
		if( iNext <= 0 ){
			break;
		}
		i += iNext;
	}
	ph7_context_release_value(pCtx,pVal);
	if( err != ICV_OK ){
		IcvShowError(pCtx,err,sCs.zName,sCs.nName,"???",3);
		ph7_result_bool(pCtx,0);
	}else{
		ph7_result_value(pCtx,pArray);
	}
	return PH7_OK;
}

PH7_PRIVATE int PH7_builtin_iconv_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_iconv(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_iconv_get_encoding_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_iconv_get_encoding(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_iconv_mime_encode_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_iconv_mime_encode(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_iconv_mime_decode_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_iconv_mime_decode(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_iconv_mime_decode_headers_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_iconv_mime_decode_headers(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_iconv_strlen_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_iconv_strlen(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_iconv_substr_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_iconv_substr(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_iconv_strpos_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_iconv_strpos(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_iconv_strrpos_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_iconv_strrpos(pCtx,nArg,apArg); }

#endif /* PH7_DISABLE_BUILTIN_FUNC */
