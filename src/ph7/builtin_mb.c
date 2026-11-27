/**
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
#include <stdlib.h>  /* strtol: mbstring.substitute_character */
#ifndef PH7_DISABLE_BUILTIN_FUNC
/*
 * mb_* multibyte string functions, UTF-8 only (the recorded
 * scope cut — php's full encoding zoo is out). Codepoint semantics match
 * php 8.5 byte-for-byte for UTF-8 input; case mapping is algorithmic over
 * ASCII, Latin-1, Latin Extended-A, Greek and Cyrillic (full Unicode tables
 * recorded as a residual — unmapped codepoints pass through unchanged).
 */

/* --- UTF-8 primitives ------------------------------------------------- */

/* Byte length of the ill-formed run at z[0..n-1]: the maximal prefix php's
 * decoder consumes before giving up — the lead byte plus every continuation
 * byte that is still in range for it. mbstring reports that whole prefix as ONE
 * character and substitutes ONE '?' for it, so "\xe0\xa0" (a truncated 3-byte
 * sequence) is one character, while "\xff\xfe" is two: neither byte can lead. */
static sxu32 MbUtf8BadLen(const unsigned char *z,sxu32 n)
{
	sxu32 c = z[0],need,iLow,iHigh,i;
	if( c >= 0xC2 && c <= 0xDF ){
		need = 2; iLow = 0x80; iHigh = 0xBF;
	}else if( c >= 0xE0 && c <= 0xEF ){
		need = 3; iLow = (c == 0xE0) ? 0xA0 : 0x80; iHigh = (c == 0xED) ? 0x9F : 0xBF;
	}else if( c >= 0xF0 && c <= 0xF4 ){
		need = 4; iLow = (c == 0xF0) ? 0x90 : 0x80; iHigh = (c == 0xF4) ? 0x8F : 0xBF;
	}else{
		return 1; /* 80..C1 or F5..FF: cannot lead anything */
	}
	for( i = 1 ; i < need && i < n ; ++i ){
		sxu32 lo = (i == 1) ? iLow : 0x80;
		sxu32 hi = (i == 1) ? iHigh : 0xBF;
		if( z[i] < lo || z[i] > hi ){
			break;
		}
	}
	return i;
}
/* Decode the character at z (n bytes available); *pLen = the bytes it occupies.
 * Returns the codepoint, or -1 when the sequence is ILL-FORMED — in which case
 * *pLen is the run above, which php's mbstring counts as one character and
 * re-encodes as '?'.
 *
 * This used to be byte-transparent: an undecodable byte came back AS ITSELF
 * with length 1, so mb_strtolower("\xff\xfe") answered the two bytes
 * re-encoded as UTF-8 (\xc3\xbf\xc3\xbe) — latin-1 semantics php does not have,
 * and characters PHL invented — where php answers "??". The over-long,
 * surrogate and past-U+10FFFF forms were accepted as well; validation is
 * PH7_Utf8ReadStrict's job now (the same reader json_encode uses). */
static sxi32 MbUtf8Decode(const unsigned char *z,sxu32 n,sxu32 *pLen)
{
	sxi32 iCp = PH7_Utf8ReadStrict(z,n,pLen);
	if( iCp < 0 ){
		*pLen = MbUtf8BadLen(z,n);
	}
	return iCp;
}
/* Encode cp into z (up to 4 bytes); returns the byte count */
static sxu32 MbUtf8Encode(sxu32 cp,unsigned char *z)
{
	if( cp < 0x80 ){
		z[0] = (unsigned char)cp;
		return 1;
	}
	if( cp < 0x800 ){
		z[0] = (unsigned char)(0xC0 | (cp >> 6));
		z[1] = (unsigned char)(0x80 | (cp & 0x3F));
		return 2;
	}
	if( cp < 0x10000 ){
		z[0] = (unsigned char)(0xE0 | (cp >> 12));
		z[1] = (unsigned char)(0x80 | ((cp >> 6) & 0x3F));
		z[2] = (unsigned char)(0x80 | (cp & 0x3F));
		return 3;
	}
	z[0] = (unsigned char)(0xF0 | (cp >> 18));
	z[1] = (unsigned char)(0x80 | ((cp >> 12) & 0x3F));
	z[2] = (unsigned char)(0x80 | ((cp >> 6) & 0x3F));
	z[3] = (unsigned char)(0x80 | (cp & 0x3F));
	return 4;
}
/* Byte offset of codepoint index iCp (clamped to the buffer end) */
static sxu32 MbUtf8Skip(const char *zIn,sxu32 nByte,sxu32 iCp)
{
	const unsigned char *z = (const unsigned char *)zIn;
	sxu32 i = 0,nLen;
	while( i < nByte && iCp > 0 ){
		MbUtf8Decode(&z[i],nByte - i,&nLen);
		i += nLen;
		iCp--;
	}
	return i;
}

/* --- Case mapping (Unicode's own tables) ------------------------------ */

/*
 * php's mb_* case conversion is Unicode's, and these tables are php 8.5's own
 * answers for every code point, re-derived rather than reasoned about: a sweep
 * of all 1114112 of them through mb_convert_case() produced the mappings, run
 * -length encoded here (the paired blocks — U+0100..U+0177 and friends, where an
 * even code point upper-cases and the odd one after it lowers — are the reason a
 * row carries a STEP).
 *
 * What they replace is five hand-written ranges covering ASCII, Latin-1, Latin
 * Ext-A, Greek and Cyrillic, which left 1387 upper-case and 1299 lower-case
 * mappings unmade: mb_strtoupper() answered its argument unchanged for every
 * Latin Ext-B, Armenian, Georgian, Cherokee, Greek Extended, full-width and
 * Deseret letter, and got U+0131 (dotless i) wrong outright.
 *
 * Three tables, because Unicode has three mappings and title is not upper:
 * U+00DF upper-cases to "SS" and title-cases to "Ss", and the Latin digraphs
 * (U+01C4..U+01CC and friends) have a third form of their own. A mapping that
 * produces MORE than one character (php's full mapping — ﬁ upper-cases to FI)
 * lives in the *Full tables beside them.
 */
typedef struct mb_case_range mb_case_range;
struct mb_case_range {
	sxu32 iFirst;   /* first code point of the run */
	sxu32 iLast;    /* last one */
	sxu8  iStep;    /* 1 = every code point in the run, 2 = every other one */
	sxi32 iDelta;   /* what to add to reach the mapped code point */
};
typedef struct mb_case_full mb_case_full;
struct mb_case_full {
	sxu32 iCp;
	sxu32 aTo[3];   /* the replacement, NUL-terminated when shorter than 3 */
};
/* Simple UPPER-case mapping: [iFirst,iLast] stepping iStep, plus iDelta */
static const mb_case_range aMbUpper[] = {
	{0x61,0x7A,1,-32}, {0xB5,0xB5,1,743}, {0xE0,0xF6,1,-32}, {0xF8,0xFE,1,-32},
	{0xFF,0xFF,1,121}, {0x101,0x12F,2,-1}, {0x131,0x131,1,-232}, {0x133,0x137,2,-1},
	{0x13A,0x148,2,-1}, {0x14B,0x177,2,-1}, {0x17A,0x17E,2,-1}, {0x17F,0x17F,1,-300},
	{0x180,0x180,1,195}, {0x183,0x185,2,-1}, {0x188,0x188,1,-1}, {0x18C,0x18C,1,-1},
	{0x192,0x192,1,-1}, {0x195,0x195,1,97}, {0x199,0x199,1,-1}, {0x19A,0x19A,1,163},
	{0x19B,0x19B,1,42561}, {0x19E,0x19E,1,130}, {0x1A1,0x1A5,2,-1}, {0x1A8,0x1A8,1,-1},
	{0x1AD,0x1AD,1,-1}, {0x1B0,0x1B0,1,-1}, {0x1B4,0x1B6,2,-1}, {0x1B9,0x1B9,1,-1},
	{0x1BD,0x1BD,1,-1}, {0x1BF,0x1BF,1,56}, {0x1C5,0x1C5,1,-1}, {0x1C6,0x1C6,1,-2},
	{0x1C8,0x1C8,1,-1}, {0x1C9,0x1C9,1,-2}, {0x1CB,0x1CB,1,-1}, {0x1CC,0x1CC,1,-2},
	{0x1CE,0x1DC,2,-1}, {0x1DD,0x1DD,1,-79}, {0x1DF,0x1EF,2,-1}, {0x1F2,0x1F2,1,-1},
	{0x1F3,0x1F3,1,-2}, {0x1F5,0x1F5,1,-1}, {0x1F9,0x21F,2,-1}, {0x223,0x233,2,-1},
	{0x23C,0x23C,1,-1}, {0x23F,0x240,1,10815}, {0x242,0x242,1,-1}, {0x247,0x24F,2,-1},
	{0x250,0x250,1,10783}, {0x251,0x251,1,10780}, {0x252,0x252,1,10782}, {0x253,0x253,1,-210},
	{0x254,0x254,1,-206}, {0x256,0x257,1,-205}, {0x259,0x259,1,-202}, {0x25B,0x25B,1,-203},
	{0x25C,0x25C,1,42319}, {0x260,0x260,1,-205}, {0x261,0x261,1,42315}, {0x263,0x263,1,-207},
	{0x264,0x264,1,42343}, {0x265,0x265,1,42280}, {0x266,0x266,1,42308}, {0x268,0x268,1,-209},
	{0x269,0x269,1,-211}, {0x26A,0x26A,1,42308}, {0x26B,0x26B,1,10743}, {0x26C,0x26C,1,42305},
	{0x26F,0x26F,1,-211}, {0x271,0x271,1,10749}, {0x272,0x272,1,-213}, {0x275,0x275,1,-214},
	{0x27D,0x27D,1,10727}, {0x280,0x280,1,-218}, {0x282,0x282,1,42307}, {0x283,0x283,1,-218},
	{0x287,0x287,1,42282}, {0x288,0x288,1,-218}, {0x289,0x289,1,-69}, {0x28A,0x28B,1,-217},
	{0x28C,0x28C,1,-71}, {0x292,0x292,1,-219}, {0x29D,0x29D,1,42261}, {0x29E,0x29E,1,42258},
	{0x345,0x345,1,84}, {0x371,0x373,2,-1}, {0x377,0x377,1,-1}, {0x37B,0x37D,1,130},
	{0x3AC,0x3AC,1,-38}, {0x3AD,0x3AF,1,-37}, {0x3B1,0x3C1,1,-32}, {0x3C2,0x3C2,1,-31},
	{0x3C3,0x3CB,1,-32}, {0x3CC,0x3CC,1,-64}, {0x3CD,0x3CE,1,-63}, {0x3D0,0x3D0,1,-62},
	{0x3D1,0x3D1,1,-57}, {0x3D5,0x3D5,1,-47}, {0x3D6,0x3D6,1,-54}, {0x3D7,0x3D7,1,-8},
	{0x3D9,0x3EF,2,-1}, {0x3F0,0x3F0,1,-86}, {0x3F1,0x3F1,1,-80}, {0x3F2,0x3F2,1,7},
	{0x3F3,0x3F3,1,-116}, {0x3F5,0x3F5,1,-96}, {0x3F8,0x3F8,1,-1}, {0x3FB,0x3FB,1,-1},
	{0x430,0x44F,1,-32}, {0x450,0x45F,1,-80}, {0x461,0x481,2,-1}, {0x48B,0x4BF,2,-1},
	{0x4C2,0x4CE,2,-1}, {0x4CF,0x4CF,1,-15}, {0x4D1,0x52F,2,-1}, {0x561,0x586,1,-48},
	{0x10D0,0x10FA,1,3008}, {0x10FD,0x10FF,1,3008}, {0x13F8,0x13FD,1,-8}, {0x1C80,0x1C80,1,-6254},
	{0x1C81,0x1C81,1,-6253}, {0x1C82,0x1C82,1,-6244}, {0x1C83,0x1C84,1,-6242}, {0x1C85,0x1C85,1,-6243},
	{0x1C86,0x1C86,1,-6236}, {0x1C87,0x1C87,1,-6181}, {0x1C88,0x1C88,1,35266}, {0x1C8A,0x1C8A,1,-1},
	{0x1D79,0x1D79,1,35332}, {0x1D7D,0x1D7D,1,3814}, {0x1D8E,0x1D8E,1,35384}, {0x1E01,0x1E95,2,-1},
	{0x1E9B,0x1E9B,1,-59}, {0x1EA1,0x1EFF,2,-1}, {0x1F00,0x1F07,1,8}, {0x1F10,0x1F15,1,8},
	{0x1F20,0x1F27,1,8}, {0x1F30,0x1F37,1,8}, {0x1F40,0x1F45,1,8}, {0x1F51,0x1F57,2,8},
	{0x1F60,0x1F67,1,8}, {0x1F70,0x1F71,1,74}, {0x1F72,0x1F75,1,86}, {0x1F76,0x1F77,1,100},
	{0x1F78,0x1F79,1,128}, {0x1F7A,0x1F7B,1,112}, {0x1F7C,0x1F7D,1,126}, {0x1FB0,0x1FB1,1,8},
	{0x1FBE,0x1FBE,1,-7205}, {0x1FD0,0x1FD1,1,8}, {0x1FE0,0x1FE1,1,8}, {0x1FE5,0x1FE5,1,7},
	{0x214E,0x214E,1,-28}, {0x2170,0x217F,1,-16}, {0x2184,0x2184,1,-1}, {0x24D0,0x24E9,1,-26},
	{0x2C30,0x2C5F,1,-48}, {0x2C61,0x2C61,1,-1}, {0x2C65,0x2C65,1,-10795}, {0x2C66,0x2C66,1,-10792},
	{0x2C68,0x2C6C,2,-1}, {0x2C73,0x2C73,1,-1}, {0x2C76,0x2C76,1,-1}, {0x2C81,0x2CE3,2,-1},
	{0x2CEC,0x2CEE,2,-1}, {0x2CF3,0x2CF3,1,-1}, {0x2D00,0x2D25,1,-7264}, {0x2D27,0x2D27,1,-7264},
	{0x2D2D,0x2D2D,1,-7264}, {0xA641,0xA66D,2,-1}, {0xA681,0xA69B,2,-1}, {0xA723,0xA72F,2,-1},
	{0xA733,0xA76F,2,-1}, {0xA77A,0xA77C,2,-1}, {0xA77F,0xA787,2,-1}, {0xA78C,0xA78C,1,-1},
	{0xA791,0xA793,2,-1}, {0xA794,0xA794,1,48}, {0xA797,0xA7A9,2,-1}, {0xA7B5,0xA7C3,2,-1},
	{0xA7C8,0xA7CA,2,-1}, {0xA7CD,0xA7DB,2,-1}, {0xA7F6,0xA7F6,1,-1}, {0xAB53,0xAB53,1,-928},
	{0xAB70,0xABBF,1,-38864}, {0xFF41,0xFF5A,1,-32}, {0x10428,0x1044F,1,-40}, {0x104D8,0x104FB,1,-40},
	{0x10597,0x105A1,1,-39}, {0x105A3,0x105B1,1,-39}, {0x105B3,0x105B9,1,-39}, {0x105BB,0x105BC,1,-39},
	{0x10CC0,0x10CF2,1,-64}, {0x10D70,0x10D85,1,-32}, {0x118C0,0x118DF,1,-32}, {0x16E60,0x16E7F,1,-32},
	{0x16EBB,0x16ED3,1,-27}, {0x1E922,0x1E943,1,-34},
};
/* Upper-casing that produces more than one character (php's full mapping) */
static const mb_case_full aMbUpperFull[] = {
	{0xDF,{0x53,0x53,0x0}},
	{0x149,{0x2BC,0x4E,0x0}},
	{0x1F0,{0x4A,0x30C,0x0}},
	{0x390,{0x399,0x308,0x301}},
	{0x3B0,{0x3A5,0x308,0x301}},
	{0x587,{0x535,0x552,0x0}},
	{0x1E96,{0x48,0x331,0x0}},
	{0x1E97,{0x54,0x308,0x0}},
	{0x1E98,{0x57,0x30A,0x0}},
	{0x1E99,{0x59,0x30A,0x0}},
	{0x1E9A,{0x41,0x2BE,0x0}},
	{0x1F50,{0x3A5,0x313,0x0}},
	{0x1F52,{0x3A5,0x313,0x300}},
	{0x1F54,{0x3A5,0x313,0x301}},
	{0x1F56,{0x3A5,0x313,0x342}},
	{0x1F80,{0x1F08,0x399,0x0}},
	{0x1F81,{0x1F09,0x399,0x0}},
	{0x1F82,{0x1F0A,0x399,0x0}},
	{0x1F83,{0x1F0B,0x399,0x0}},
	{0x1F84,{0x1F0C,0x399,0x0}},
	{0x1F85,{0x1F0D,0x399,0x0}},
	{0x1F86,{0x1F0E,0x399,0x0}},
	{0x1F87,{0x1F0F,0x399,0x0}},
	{0x1F88,{0x1F08,0x399,0x0}},
	{0x1F89,{0x1F09,0x399,0x0}},
	{0x1F8A,{0x1F0A,0x399,0x0}},
	{0x1F8B,{0x1F0B,0x399,0x0}},
	{0x1F8C,{0x1F0C,0x399,0x0}},
	{0x1F8D,{0x1F0D,0x399,0x0}},
	{0x1F8E,{0x1F0E,0x399,0x0}},
	{0x1F8F,{0x1F0F,0x399,0x0}},
	{0x1F90,{0x1F28,0x399,0x0}},
	{0x1F91,{0x1F29,0x399,0x0}},
	{0x1F92,{0x1F2A,0x399,0x0}},
	{0x1F93,{0x1F2B,0x399,0x0}},
	{0x1F94,{0x1F2C,0x399,0x0}},
	{0x1F95,{0x1F2D,0x399,0x0}},
	{0x1F96,{0x1F2E,0x399,0x0}},
	{0x1F97,{0x1F2F,0x399,0x0}},
	{0x1F98,{0x1F28,0x399,0x0}},
	{0x1F99,{0x1F29,0x399,0x0}},
	{0x1F9A,{0x1F2A,0x399,0x0}},
	{0x1F9B,{0x1F2B,0x399,0x0}},
	{0x1F9C,{0x1F2C,0x399,0x0}},
	{0x1F9D,{0x1F2D,0x399,0x0}},
	{0x1F9E,{0x1F2E,0x399,0x0}},
	{0x1F9F,{0x1F2F,0x399,0x0}},
	{0x1FA0,{0x1F68,0x399,0x0}},
	{0x1FA1,{0x1F69,0x399,0x0}},
	{0x1FA2,{0x1F6A,0x399,0x0}},
	{0x1FA3,{0x1F6B,0x399,0x0}},
	{0x1FA4,{0x1F6C,0x399,0x0}},
	{0x1FA5,{0x1F6D,0x399,0x0}},
	{0x1FA6,{0x1F6E,0x399,0x0}},
	{0x1FA7,{0x1F6F,0x399,0x0}},
	{0x1FA8,{0x1F68,0x399,0x0}},
	{0x1FA9,{0x1F69,0x399,0x0}},
	{0x1FAA,{0x1F6A,0x399,0x0}},
	{0x1FAB,{0x1F6B,0x399,0x0}},
	{0x1FAC,{0x1F6C,0x399,0x0}},
	{0x1FAD,{0x1F6D,0x399,0x0}},
	{0x1FAE,{0x1F6E,0x399,0x0}},
	{0x1FAF,{0x1F6F,0x399,0x0}},
	{0x1FB2,{0x1FBA,0x399,0x0}},
	{0x1FB3,{0x391,0x399,0x0}},
	{0x1FB4,{0x386,0x399,0x0}},
	{0x1FB6,{0x391,0x342,0x0}},
	{0x1FB7,{0x391,0x342,0x399}},
	{0x1FBC,{0x391,0x399,0x0}},
	{0x1FC2,{0x1FCA,0x399,0x0}},
	{0x1FC3,{0x397,0x399,0x0}},
	{0x1FC4,{0x389,0x399,0x0}},
	{0x1FC6,{0x397,0x342,0x0}},
	{0x1FC7,{0x397,0x342,0x399}},
	{0x1FCC,{0x397,0x399,0x0}},
	{0x1FD2,{0x399,0x308,0x300}},
	{0x1FD3,{0x399,0x308,0x301}},
	{0x1FD6,{0x399,0x342,0x0}},
	{0x1FD7,{0x399,0x308,0x342}},
	{0x1FE2,{0x3A5,0x308,0x300}},
	{0x1FE3,{0x3A5,0x308,0x301}},
	{0x1FE4,{0x3A1,0x313,0x0}},
	{0x1FE6,{0x3A5,0x342,0x0}},
	{0x1FE7,{0x3A5,0x308,0x342}},
	{0x1FF2,{0x1FFA,0x399,0x0}},
	{0x1FF3,{0x3A9,0x399,0x0}},
	{0x1FF4,{0x38F,0x399,0x0}},
	{0x1FF6,{0x3A9,0x342,0x0}},
	{0x1FF7,{0x3A9,0x342,0x399}},
	{0x1FFC,{0x3A9,0x399,0x0}},
	{0xFB00,{0x46,0x46,0x0}},
	{0xFB01,{0x46,0x49,0x0}},
	{0xFB02,{0x46,0x4C,0x0}},
	{0xFB03,{0x46,0x46,0x49}},
	{0xFB04,{0x46,0x46,0x4C}},
	{0xFB05,{0x53,0x54,0x0}},
	{0xFB06,{0x53,0x54,0x0}},
	{0xFB13,{0x544,0x546,0x0}},
	{0xFB14,{0x544,0x535,0x0}},
	{0xFB15,{0x544,0x53B,0x0}},
	{0xFB16,{0x54E,0x546,0x0}},
	{0xFB17,{0x544,0x53D,0x0}},
};
/* Simple LOWER-case mapping */
static const mb_case_range aMbLower[] = {
	{0x41,0x5A,1,32}, {0xC0,0xD6,1,32}, {0xD8,0xDE,1,32}, {0x100,0x12E,2,1},
	{0x132,0x136,2,1}, {0x139,0x147,2,1}, {0x14A,0x176,2,1}, {0x178,0x178,1,-121},
	{0x179,0x17D,2,1}, {0x181,0x181,1,210}, {0x182,0x184,2,1}, {0x186,0x186,1,206},
	{0x187,0x187,1,1}, {0x189,0x18A,1,205}, {0x18B,0x18B,1,1}, {0x18E,0x18E,1,79},
	{0x18F,0x18F,1,202}, {0x190,0x190,1,203}, {0x191,0x191,1,1}, {0x193,0x193,1,205},
	{0x194,0x194,1,207}, {0x196,0x196,1,211}, {0x197,0x197,1,209}, {0x198,0x198,1,1},
	{0x19C,0x19C,1,211}, {0x19D,0x19D,1,213}, {0x19F,0x19F,1,214}, {0x1A0,0x1A4,2,1},
	{0x1A6,0x1A6,1,218}, {0x1A7,0x1A7,1,1}, {0x1A9,0x1A9,1,218}, {0x1AC,0x1AC,1,1},
	{0x1AE,0x1AE,1,218}, {0x1AF,0x1AF,1,1}, {0x1B1,0x1B2,1,217}, {0x1B3,0x1B5,2,1},
	{0x1B7,0x1B7,1,219}, {0x1B8,0x1B8,1,1}, {0x1BC,0x1BC,1,1}, {0x1C4,0x1C4,1,2},
	{0x1C5,0x1C5,1,1}, {0x1C7,0x1C7,1,2}, {0x1C8,0x1C8,1,1}, {0x1CA,0x1CA,1,2},
	{0x1CB,0x1DB,2,1}, {0x1DE,0x1EE,2,1}, {0x1F1,0x1F1,1,2}, {0x1F2,0x1F4,2,1},
	{0x1F6,0x1F6,1,-97}, {0x1F7,0x1F7,1,-56}, {0x1F8,0x21E,2,1}, {0x220,0x220,1,-130},
	{0x222,0x232,2,1}, {0x23A,0x23A,1,10795}, {0x23B,0x23B,1,1}, {0x23D,0x23D,1,-163},
	{0x23E,0x23E,1,10792}, {0x241,0x241,1,1}, {0x243,0x243,1,-195}, {0x244,0x244,1,69},
	{0x245,0x245,1,71}, {0x246,0x24E,2,1}, {0x370,0x372,2,1}, {0x376,0x376,1,1},
	{0x37F,0x37F,1,116}, {0x386,0x386,1,38}, {0x388,0x38A,1,37}, {0x38C,0x38C,1,64},
	{0x38E,0x38F,1,63}, {0x391,0x3A1,1,32}, {0x3A3,0x3AB,1,32}, {0x3CF,0x3CF,1,8},
	{0x3D8,0x3EE,2,1}, {0x3F4,0x3F4,1,-60}, {0x3F7,0x3F7,1,1}, {0x3F9,0x3F9,1,-7},
	{0x3FA,0x3FA,1,1}, {0x3FD,0x3FF,1,-130}, {0x400,0x40F,1,80}, {0x410,0x42F,1,32},
	{0x460,0x480,2,1}, {0x48A,0x4BE,2,1}, {0x4C0,0x4C0,1,15}, {0x4C1,0x4CD,2,1},
	{0x4D0,0x52E,2,1}, {0x531,0x556,1,48}, {0x10A0,0x10C5,1,7264}, {0x10C7,0x10C7,1,7264},
	{0x10CD,0x10CD,1,7264}, {0x13A0,0x13EF,1,38864}, {0x13F0,0x13F5,1,8}, {0x1C89,0x1C89,1,1},
	{0x1C90,0x1CBA,1,-3008}, {0x1CBD,0x1CBF,1,-3008}, {0x1E00,0x1E94,2,1}, {0x1E9E,0x1E9E,1,-7615},
	{0x1EA0,0x1EFE,2,1}, {0x1F08,0x1F0F,1,-8}, {0x1F18,0x1F1D,1,-8}, {0x1F28,0x1F2F,1,-8},
	{0x1F38,0x1F3F,1,-8}, {0x1F48,0x1F4D,1,-8}, {0x1F59,0x1F5F,2,-8}, {0x1F68,0x1F6F,1,-8},
	{0x1F88,0x1F8F,1,-8}, {0x1F98,0x1F9F,1,-8}, {0x1FA8,0x1FAF,1,-8}, {0x1FB8,0x1FB9,1,-8},
	{0x1FBA,0x1FBB,1,-74}, {0x1FBC,0x1FBC,1,-9}, {0x1FC8,0x1FCB,1,-86}, {0x1FCC,0x1FCC,1,-9},
	{0x1FD8,0x1FD9,1,-8}, {0x1FDA,0x1FDB,1,-100}, {0x1FE8,0x1FE9,1,-8}, {0x1FEA,0x1FEB,1,-112},
	{0x1FEC,0x1FEC,1,-7}, {0x1FF8,0x1FF9,1,-128}, {0x1FFA,0x1FFB,1,-126}, {0x1FFC,0x1FFC,1,-9},
	{0x2126,0x2126,1,-7517}, {0x212A,0x212A,1,-8383}, {0x212B,0x212B,1,-8262}, {0x2132,0x2132,1,28},
	{0x2160,0x216F,1,16}, {0x2183,0x2183,1,1}, {0x24B6,0x24CF,1,26}, {0x2C00,0x2C2F,1,48},
	{0x2C60,0x2C60,1,1}, {0x2C62,0x2C62,1,-10743}, {0x2C63,0x2C63,1,-3814}, {0x2C64,0x2C64,1,-10727},
	{0x2C67,0x2C6B,2,1}, {0x2C6D,0x2C6D,1,-10780}, {0x2C6E,0x2C6E,1,-10749}, {0x2C6F,0x2C6F,1,-10783},
	{0x2C70,0x2C70,1,-10782}, {0x2C72,0x2C72,1,1}, {0x2C75,0x2C75,1,1}, {0x2C7E,0x2C7F,1,-10815},
	{0x2C80,0x2CE2,2,1}, {0x2CEB,0x2CED,2,1}, {0x2CF2,0x2CF2,1,1}, {0xA640,0xA66C,2,1},
	{0xA680,0xA69A,2,1}, {0xA722,0xA72E,2,1}, {0xA732,0xA76E,2,1}, {0xA779,0xA77B,2,1},
	{0xA77D,0xA77D,1,-35332}, {0xA77E,0xA786,2,1}, {0xA78B,0xA78B,1,1}, {0xA78D,0xA78D,1,-42280},
	{0xA790,0xA792,2,1}, {0xA796,0xA7A8,2,1}, {0xA7AA,0xA7AA,1,-42308}, {0xA7AB,0xA7AB,1,-42319},
	{0xA7AC,0xA7AC,1,-42315}, {0xA7AD,0xA7AD,1,-42305}, {0xA7AE,0xA7AE,1,-42308}, {0xA7B0,0xA7B0,1,-42258},
	{0xA7B1,0xA7B1,1,-42282}, {0xA7B2,0xA7B2,1,-42261}, {0xA7B3,0xA7B3,1,928}, {0xA7B4,0xA7C2,2,1},
	{0xA7C4,0xA7C4,1,-48}, {0xA7C5,0xA7C5,1,-42307}, {0xA7C6,0xA7C6,1,-35384}, {0xA7C7,0xA7C9,2,1},
	{0xA7CB,0xA7CB,1,-42343}, {0xA7CC,0xA7DA,2,1}, {0xA7DC,0xA7DC,1,-42561}, {0xA7F5,0xA7F5,1,1},
	{0xFF21,0xFF3A,1,32}, {0x10400,0x10427,1,40}, {0x104B0,0x104D3,1,40}, {0x10570,0x1057A,1,39},
	{0x1057C,0x1058A,1,39}, {0x1058C,0x10592,1,39}, {0x10594,0x10595,1,39}, {0x10C80,0x10CB2,1,64},
	{0x10D50,0x10D65,1,32}, {0x118A0,0x118BF,1,32}, {0x16E40,0x16E5F,1,32}, {0x16EA0,0x16EB8,1,27},
	{0x1E900,0x1E921,1,34},
};
/* Lower-casing that produces more than one character */
static const mb_case_full aMbLowerFull[] = {
	{0x130,{0x69,0x307,0x0}},
};
/* Simple case FOLDING where it is not simple lower-casing: php 8.5's
 * MB_CASE_FOLD_SIMPLE for every code point, kept only where it differs from
 * MB_CASE_LOWER_SIMPLE (Cherokee folds to its UPPER case, so its capitals
 * and U+0130 fold to themselves; the Greek symbol forms, µ and ſ fold to the
 * letters they stand for). */
static const sxu32 aMbFoldSimple[][2] = {
	{0xB5,0x3BC}, {0x130,0x130}, {0x17F,0x73}, {0x345,0x3B9}, {0x3C2,0x3C3}, {0x3D0,0x3B2},
	{0x3D1,0x3B8}, {0x3D5,0x3C6}, {0x3D6,0x3C0}, {0x3F0,0x3BA}, {0x3F1,0x3C1}, {0x3F5,0x3B5},
	{0x13A0,0x13A0}, {0x13A1,0x13A1}, {0x13A2,0x13A2}, {0x13A3,0x13A3}, {0x13A4,0x13A4}, {0x13A5,0x13A5},
	{0x13A6,0x13A6}, {0x13A7,0x13A7}, {0x13A8,0x13A8}, {0x13A9,0x13A9}, {0x13AA,0x13AA}, {0x13AB,0x13AB},
	{0x13AC,0x13AC}, {0x13AD,0x13AD}, {0x13AE,0x13AE}, {0x13AF,0x13AF}, {0x13B0,0x13B0}, {0x13B1,0x13B1},
	{0x13B2,0x13B2}, {0x13B3,0x13B3}, {0x13B4,0x13B4}, {0x13B5,0x13B5}, {0x13B6,0x13B6}, {0x13B7,0x13B7},
	{0x13B8,0x13B8}, {0x13B9,0x13B9}, {0x13BA,0x13BA}, {0x13BB,0x13BB}, {0x13BC,0x13BC}, {0x13BD,0x13BD},
	{0x13BE,0x13BE}, {0x13BF,0x13BF}, {0x13C0,0x13C0}, {0x13C1,0x13C1}, {0x13C2,0x13C2}, {0x13C3,0x13C3},
	{0x13C4,0x13C4}, {0x13C5,0x13C5}, {0x13C6,0x13C6}, {0x13C7,0x13C7}, {0x13C8,0x13C8}, {0x13C9,0x13C9},
	{0x13CA,0x13CA}, {0x13CB,0x13CB}, {0x13CC,0x13CC}, {0x13CD,0x13CD}, {0x13CE,0x13CE}, {0x13CF,0x13CF},
	{0x13D0,0x13D0}, {0x13D1,0x13D1}, {0x13D2,0x13D2}, {0x13D3,0x13D3}, {0x13D4,0x13D4}, {0x13D5,0x13D5},
	{0x13D6,0x13D6}, {0x13D7,0x13D7}, {0x13D8,0x13D8}, {0x13D9,0x13D9}, {0x13DA,0x13DA}, {0x13DB,0x13DB},
	{0x13DC,0x13DC}, {0x13DD,0x13DD}, {0x13DE,0x13DE}, {0x13DF,0x13DF}, {0x13E0,0x13E0}, {0x13E1,0x13E1},
	{0x13E2,0x13E2}, {0x13E3,0x13E3}, {0x13E4,0x13E4}, {0x13E5,0x13E5}, {0x13E6,0x13E6}, {0x13E7,0x13E7},
	{0x13E8,0x13E8}, {0x13E9,0x13E9}, {0x13EA,0x13EA}, {0x13EB,0x13EB}, {0x13EC,0x13EC}, {0x13ED,0x13ED},
	{0x13EE,0x13EE}, {0x13EF,0x13EF}, {0x13F0,0x13F0}, {0x13F1,0x13F1}, {0x13F2,0x13F2}, {0x13F3,0x13F3},
	{0x13F4,0x13F4}, {0x13F5,0x13F5}, {0x13F8,0x13F0}, {0x13F9,0x13F1}, {0x13FA,0x13F2}, {0x13FB,0x13F3},
	{0x13FC,0x13F4}, {0x13FD,0x13F5}, {0x1C80,0x432}, {0x1C81,0x434}, {0x1C82,0x43E}, {0x1C83,0x441},
	{0x1C84,0x442}, {0x1C85,0x442}, {0x1C86,0x44A}, {0x1C87,0x463}, {0x1C88,0xA64B}, {0x1E9B,0x1E61},
	{0x1FBE,0x3B9}, {0x1FD3,0x390}, {0x1FE3,0x3B0}, {0xAB70,0x13A0}, {0xAB71,0x13A1}, {0xAB72,0x13A2},
	{0xAB73,0x13A3}, {0xAB74,0x13A4}, {0xAB75,0x13A5}, {0xAB76,0x13A6}, {0xAB77,0x13A7}, {0xAB78,0x13A8},
	{0xAB79,0x13A9}, {0xAB7A,0x13AA}, {0xAB7B,0x13AB}, {0xAB7C,0x13AC}, {0xAB7D,0x13AD}, {0xAB7E,0x13AE},
	{0xAB7F,0x13AF}, {0xAB80,0x13B0}, {0xAB81,0x13B1}, {0xAB82,0x13B2}, {0xAB83,0x13B3}, {0xAB84,0x13B4},
	{0xAB85,0x13B5}, {0xAB86,0x13B6}, {0xAB87,0x13B7}, {0xAB88,0x13B8}, {0xAB89,0x13B9}, {0xAB8A,0x13BA},
	{0xAB8B,0x13BB}, {0xAB8C,0x13BC}, {0xAB8D,0x13BD}, {0xAB8E,0x13BE}, {0xAB8F,0x13BF}, {0xAB90,0x13C0},
	{0xAB91,0x13C1}, {0xAB92,0x13C2}, {0xAB93,0x13C3}, {0xAB94,0x13C4}, {0xAB95,0x13C5}, {0xAB96,0x13C6},
	{0xAB97,0x13C7}, {0xAB98,0x13C8}, {0xAB99,0x13C9}, {0xAB9A,0x13CA}, {0xAB9B,0x13CB}, {0xAB9C,0x13CC},
	{0xAB9D,0x13CD}, {0xAB9E,0x13CE}, {0xAB9F,0x13CF}, {0xABA0,0x13D0}, {0xABA1,0x13D1}, {0xABA2,0x13D2},
	{0xABA3,0x13D3}, {0xABA4,0x13D4}, {0xABA5,0x13D5}, {0xABA6,0x13D6}, {0xABA7,0x13D7}, {0xABA8,0x13D8},
	{0xABA9,0x13D9}, {0xABAA,0x13DA}, {0xABAB,0x13DB}, {0xABAC,0x13DC}, {0xABAD,0x13DD}, {0xABAE,0x13DE},
	{0xABAF,0x13DF}, {0xABB0,0x13E0}, {0xABB1,0x13E1}, {0xABB2,0x13E2}, {0xABB3,0x13E3}, {0xABB4,0x13E4},
	{0xABB5,0x13E5}, {0xABB6,0x13E6}, {0xABB7,0x13E7}, {0xABB8,0x13E8}, {0xABB9,0x13E9}, {0xABBA,0x13EA},
	{0xABBB,0x13EB}, {0xABBC,0x13EC}, {0xABBD,0x13ED}, {0xABBE,0x13EE}, {0xABBF,0x13EF}, {0xFB05,0xFB06},
};
/* Full case folding that produces more than one character (MB_CASE_FOLD), or
 * one that differs from the simple fold: ß folds to "ss", ﬁ to "fi". */
static const mb_case_full aMbFoldFull[] = {
	{0xDF,{0x73,0x73,0x0}}, {0x130,{0x69,0x307,0x0}}, {0x149,{0x2BC,0x6E,0x0}},
	{0x1F0,{0x6A,0x30C,0x0}}, {0x390,{0x3B9,0x308,0x301}}, {0x3B0,{0x3C5,0x308,0x301}},
	{0x587,{0x565,0x582,0x0}}, {0x1E96,{0x68,0x331,0x0}}, {0x1E97,{0x74,0x308,0x0}},
	{0x1E98,{0x77,0x30A,0x0}}, {0x1E99,{0x79,0x30A,0x0}}, {0x1E9A,{0x61,0x2BE,0x0}},
	{0x1E9E,{0x73,0x73,0x0}}, {0x1F50,{0x3C5,0x313,0x0}}, {0x1F52,{0x3C5,0x313,0x300}},
	{0x1F54,{0x3C5,0x313,0x301}}, {0x1F56,{0x3C5,0x313,0x342}}, {0x1F80,{0x1F00,0x3B9,0x0}},
	{0x1F81,{0x1F01,0x3B9,0x0}}, {0x1F82,{0x1F02,0x3B9,0x0}}, {0x1F83,{0x1F03,0x3B9,0x0}},
	{0x1F84,{0x1F04,0x3B9,0x0}}, {0x1F85,{0x1F05,0x3B9,0x0}}, {0x1F86,{0x1F06,0x3B9,0x0}},
	{0x1F87,{0x1F07,0x3B9,0x0}}, {0x1F88,{0x1F00,0x3B9,0x0}}, {0x1F89,{0x1F01,0x3B9,0x0}},
	{0x1F8A,{0x1F02,0x3B9,0x0}}, {0x1F8B,{0x1F03,0x3B9,0x0}}, {0x1F8C,{0x1F04,0x3B9,0x0}},
	{0x1F8D,{0x1F05,0x3B9,0x0}}, {0x1F8E,{0x1F06,0x3B9,0x0}}, {0x1F8F,{0x1F07,0x3B9,0x0}},
	{0x1F90,{0x1F20,0x3B9,0x0}}, {0x1F91,{0x1F21,0x3B9,0x0}}, {0x1F92,{0x1F22,0x3B9,0x0}},
	{0x1F93,{0x1F23,0x3B9,0x0}}, {0x1F94,{0x1F24,0x3B9,0x0}}, {0x1F95,{0x1F25,0x3B9,0x0}},
	{0x1F96,{0x1F26,0x3B9,0x0}}, {0x1F97,{0x1F27,0x3B9,0x0}}, {0x1F98,{0x1F20,0x3B9,0x0}},
	{0x1F99,{0x1F21,0x3B9,0x0}}, {0x1F9A,{0x1F22,0x3B9,0x0}}, {0x1F9B,{0x1F23,0x3B9,0x0}},
	{0x1F9C,{0x1F24,0x3B9,0x0}}, {0x1F9D,{0x1F25,0x3B9,0x0}}, {0x1F9E,{0x1F26,0x3B9,0x0}},
	{0x1F9F,{0x1F27,0x3B9,0x0}}, {0x1FA0,{0x1F60,0x3B9,0x0}}, {0x1FA1,{0x1F61,0x3B9,0x0}},
	{0x1FA2,{0x1F62,0x3B9,0x0}}, {0x1FA3,{0x1F63,0x3B9,0x0}}, {0x1FA4,{0x1F64,0x3B9,0x0}},
	{0x1FA5,{0x1F65,0x3B9,0x0}}, {0x1FA6,{0x1F66,0x3B9,0x0}}, {0x1FA7,{0x1F67,0x3B9,0x0}},
	{0x1FA8,{0x1F60,0x3B9,0x0}}, {0x1FA9,{0x1F61,0x3B9,0x0}}, {0x1FAA,{0x1F62,0x3B9,0x0}},
	{0x1FAB,{0x1F63,0x3B9,0x0}}, {0x1FAC,{0x1F64,0x3B9,0x0}}, {0x1FAD,{0x1F65,0x3B9,0x0}},
	{0x1FAE,{0x1F66,0x3B9,0x0}}, {0x1FAF,{0x1F67,0x3B9,0x0}}, {0x1FB2,{0x1F70,0x3B9,0x0}},
	{0x1FB3,{0x3B1,0x3B9,0x0}}, {0x1FB4,{0x3AC,0x3B9,0x0}}, {0x1FB6,{0x3B1,0x342,0x0}},
	{0x1FB7,{0x3B1,0x342,0x3B9}}, {0x1FBC,{0x3B1,0x3B9,0x0}}, {0x1FC2,{0x1F74,0x3B9,0x0}},
	{0x1FC3,{0x3B7,0x3B9,0x0}}, {0x1FC4,{0x3AE,0x3B9,0x0}}, {0x1FC6,{0x3B7,0x342,0x0}},
	{0x1FC7,{0x3B7,0x342,0x3B9}}, {0x1FCC,{0x3B7,0x3B9,0x0}}, {0x1FD2,{0x3B9,0x308,0x300}},
	{0x1FD3,{0x3B9,0x308,0x301}}, {0x1FD6,{0x3B9,0x342,0x0}}, {0x1FD7,{0x3B9,0x308,0x342}},
	{0x1FE2,{0x3C5,0x308,0x300}}, {0x1FE3,{0x3C5,0x308,0x301}}, {0x1FE4,{0x3C1,0x313,0x0}},
	{0x1FE6,{0x3C5,0x342,0x0}}, {0x1FE7,{0x3C5,0x308,0x342}}, {0x1FF2,{0x1F7C,0x3B9,0x0}},
	{0x1FF3,{0x3C9,0x3B9,0x0}}, {0x1FF4,{0x3CE,0x3B9,0x0}}, {0x1FF6,{0x3C9,0x342,0x0}},
	{0x1FF7,{0x3C9,0x342,0x3B9}}, {0x1FFC,{0x3C9,0x3B9,0x0}}, {0xFB00,{0x66,0x66,0x0}},
	{0xFB01,{0x66,0x69,0x0}}, {0xFB02,{0x66,0x6C,0x0}}, {0xFB03,{0x66,0x66,0x69}},
	{0xFB04,{0x66,0x66,0x6C}}, {0xFB05,{0x73,0x74,0x0}}, {0xFB06,{0x73,0x74,0x0}},
	{0xFB13,{0x574,0x576,0x0}}, {0xFB14,{0x574,0x565,0x0}}, {0xFB15,{0x574,0x56B,0x0}},
	{0xFB16,{0x57E,0x576,0x0}}, {0xFB17,{0x574,0x56D,0x0}},
};
/* The one-character mappings of characters whose FULL mapping expands, so
 * the simple tables above (built from the full answers) do not carry them:
 * php's MB_CASE_UPPER_SIMPLE and MB_CASE_LOWER_SIMPLE take these. */
static const sxu32 aMbUpperSimpleOnly[][2] = {
	{0x1F80,0x1F88}, {0x1F81,0x1F89}, {0x1F82,0x1F8A}, {0x1F83,0x1F8B}, {0x1F84,0x1F8C}, {0x1F85,0x1F8D},
	{0x1F86,0x1F8E}, {0x1F87,0x1F8F}, {0x1F90,0x1F98}, {0x1F91,0x1F99}, {0x1F92,0x1F9A}, {0x1F93,0x1F9B},
	{0x1F94,0x1F9C}, {0x1F95,0x1F9D}, {0x1F96,0x1F9E}, {0x1F97,0x1F9F}, {0x1FA0,0x1FA8}, {0x1FA1,0x1FA9},
	{0x1FA2,0x1FAA}, {0x1FA3,0x1FAB}, {0x1FA4,0x1FAC}, {0x1FA5,0x1FAD}, {0x1FA6,0x1FAE}, {0x1FA7,0x1FAF},
	{0x1FB3,0x1FBC}, {0x1FC3,0x1FCC}, {0x1FF3,0x1FFC},
};
static const sxu32 aMbLowerSimpleOnly[][2] = {
	{0x130,0x69},
};
/* Simple TITLE-case mapping (upper-case, except where Unicode has a third form) */
static const mb_case_range aMbTitle[] = {
	{0x61,0x7A,1,-32}, {0xB5,0xB5,1,743}, {0xE0,0xF6,1,-32}, {0xF8,0xFE,1,-32},
	{0xFF,0xFF,1,121}, {0x101,0x12F,2,-1}, {0x131,0x131,1,-232}, {0x133,0x137,2,-1},
	{0x13A,0x148,2,-1}, {0x14B,0x177,2,-1}, {0x17A,0x17E,2,-1}, {0x17F,0x17F,1,-300},
	{0x180,0x180,1,195}, {0x183,0x185,2,-1}, {0x188,0x188,1,-1}, {0x18C,0x18C,1,-1},
	{0x192,0x192,1,-1}, {0x195,0x195,1,97}, {0x199,0x199,1,-1}, {0x19A,0x19A,1,163},
	{0x19B,0x19B,1,42561}, {0x19E,0x19E,1,130}, {0x1A1,0x1A5,2,-1}, {0x1A8,0x1A8,1,-1},
	{0x1AD,0x1AD,1,-1}, {0x1B0,0x1B0,1,-1}, {0x1B4,0x1B6,2,-1}, {0x1B9,0x1B9,1,-1},
	{0x1BD,0x1BD,1,-1}, {0x1BF,0x1BF,1,56}, {0x1C4,0x1C4,1,1}, {0x1C6,0x1C6,1,-1},
	{0x1C7,0x1C7,1,1}, {0x1C9,0x1C9,1,-1}, {0x1CA,0x1CA,1,1}, {0x1CC,0x1DC,2,-1},
	{0x1DD,0x1DD,1,-79}, {0x1DF,0x1EF,2,-1}, {0x1F1,0x1F1,1,1}, {0x1F3,0x1F5,2,-1},
	{0x1F9,0x21F,2,-1}, {0x223,0x233,2,-1}, {0x23C,0x23C,1,-1}, {0x23F,0x240,1,10815},
	{0x242,0x242,1,-1}, {0x247,0x24F,2,-1}, {0x250,0x250,1,10783}, {0x251,0x251,1,10780},
	{0x252,0x252,1,10782}, {0x253,0x253,1,-210}, {0x254,0x254,1,-206}, {0x256,0x257,1,-205},
	{0x259,0x259,1,-202}, {0x25B,0x25B,1,-203}, {0x25C,0x25C,1,42319}, {0x260,0x260,1,-205},
	{0x261,0x261,1,42315}, {0x263,0x263,1,-207}, {0x264,0x264,1,42343}, {0x265,0x265,1,42280},
	{0x266,0x266,1,42308}, {0x268,0x268,1,-209}, {0x269,0x269,1,-211}, {0x26A,0x26A,1,42308},
	{0x26B,0x26B,1,10743}, {0x26C,0x26C,1,42305}, {0x26F,0x26F,1,-211}, {0x271,0x271,1,10749},
	{0x272,0x272,1,-213}, {0x275,0x275,1,-214}, {0x27D,0x27D,1,10727}, {0x280,0x280,1,-218},
	{0x282,0x282,1,42307}, {0x283,0x283,1,-218}, {0x287,0x287,1,42282}, {0x288,0x288,1,-218},
	{0x289,0x289,1,-69}, {0x28A,0x28B,1,-217}, {0x28C,0x28C,1,-71}, {0x292,0x292,1,-219},
	{0x29D,0x29D,1,42261}, {0x29E,0x29E,1,42258}, {0x345,0x345,1,84}, {0x371,0x373,2,-1},
	{0x377,0x377,1,-1}, {0x37B,0x37D,1,130}, {0x3AC,0x3AC,1,-38}, {0x3AD,0x3AF,1,-37},
	{0x3B1,0x3C1,1,-32}, {0x3C2,0x3C2,1,-31}, {0x3C3,0x3CB,1,-32}, {0x3CC,0x3CC,1,-64},
	{0x3CD,0x3CE,1,-63}, {0x3D0,0x3D0,1,-62}, {0x3D1,0x3D1,1,-57}, {0x3D5,0x3D5,1,-47},
	{0x3D6,0x3D6,1,-54}, {0x3D7,0x3D7,1,-8}, {0x3D9,0x3EF,2,-1}, {0x3F0,0x3F0,1,-86},
	{0x3F1,0x3F1,1,-80}, {0x3F2,0x3F2,1,7}, {0x3F3,0x3F3,1,-116}, {0x3F5,0x3F5,1,-96},
	{0x3F8,0x3F8,1,-1}, {0x3FB,0x3FB,1,-1}, {0x430,0x44F,1,-32}, {0x450,0x45F,1,-80},
	{0x461,0x481,2,-1}, {0x48B,0x4BF,2,-1}, {0x4C2,0x4CE,2,-1}, {0x4CF,0x4CF,1,-15},
	{0x4D1,0x52F,2,-1}, {0x561,0x586,1,-48}, {0x13F8,0x13FD,1,-8}, {0x1C80,0x1C80,1,-6254},
	{0x1C81,0x1C81,1,-6253}, {0x1C82,0x1C82,1,-6244}, {0x1C83,0x1C84,1,-6242}, {0x1C85,0x1C85,1,-6243},
	{0x1C86,0x1C86,1,-6236}, {0x1C87,0x1C87,1,-6181}, {0x1C88,0x1C88,1,35266}, {0x1C8A,0x1C8A,1,-1},
	{0x1D79,0x1D79,1,35332}, {0x1D7D,0x1D7D,1,3814}, {0x1D8E,0x1D8E,1,35384}, {0x1E01,0x1E95,2,-1},
	{0x1E9B,0x1E9B,1,-59}, {0x1EA1,0x1EFF,2,-1}, {0x1F00,0x1F07,1,8}, {0x1F10,0x1F15,1,8},
	{0x1F20,0x1F27,1,8}, {0x1F30,0x1F37,1,8}, {0x1F40,0x1F45,1,8}, {0x1F51,0x1F57,2,8},
	{0x1F60,0x1F67,1,8}, {0x1F70,0x1F71,1,74}, {0x1F72,0x1F75,1,86}, {0x1F76,0x1F77,1,100},
	{0x1F78,0x1F79,1,128}, {0x1F7A,0x1F7B,1,112}, {0x1F7C,0x1F7D,1,126}, {0x1F80,0x1F87,1,8},
	{0x1F90,0x1F97,1,8}, {0x1FA0,0x1FA7,1,8}, {0x1FB0,0x1FB1,1,8}, {0x1FB3,0x1FB3,1,9},
	{0x1FBE,0x1FBE,1,-7205}, {0x1FC3,0x1FC3,1,9}, {0x1FD0,0x1FD1,1,8}, {0x1FE0,0x1FE1,1,8},
	{0x1FE5,0x1FE5,1,7}, {0x1FF3,0x1FF3,1,9}, {0x214E,0x214E,1,-28}, {0x2170,0x217F,1,-16},
	{0x2184,0x2184,1,-1}, {0x24D0,0x24E9,1,-26}, {0x2C30,0x2C5F,1,-48}, {0x2C61,0x2C61,1,-1},
	{0x2C65,0x2C65,1,-10795}, {0x2C66,0x2C66,1,-10792}, {0x2C68,0x2C6C,2,-1}, {0x2C73,0x2C73,1,-1},
	{0x2C76,0x2C76,1,-1}, {0x2C81,0x2CE3,2,-1}, {0x2CEC,0x2CEE,2,-1}, {0x2CF3,0x2CF3,1,-1},
	{0x2D00,0x2D25,1,-7264}, {0x2D27,0x2D27,1,-7264}, {0x2D2D,0x2D2D,1,-7264}, {0xA641,0xA66D,2,-1},
	{0xA681,0xA69B,2,-1}, {0xA723,0xA72F,2,-1}, {0xA733,0xA76F,2,-1}, {0xA77A,0xA77C,2,-1},
	{0xA77F,0xA787,2,-1}, {0xA78C,0xA78C,1,-1}, {0xA791,0xA793,2,-1}, {0xA794,0xA794,1,48},
	{0xA797,0xA7A9,2,-1}, {0xA7B5,0xA7C3,2,-1}, {0xA7C8,0xA7CA,2,-1}, {0xA7CD,0xA7DB,2,-1},
	{0xA7F6,0xA7F6,1,-1}, {0xAB53,0xAB53,1,-928}, {0xAB70,0xABBF,1,-38864}, {0xFF41,0xFF5A,1,-32},
	{0x10428,0x1044F,1,-40}, {0x104D8,0x104FB,1,-40}, {0x10597,0x105A1,1,-39}, {0x105A3,0x105B1,1,-39},
	{0x105B3,0x105B9,1,-39}, {0x105BB,0x105BC,1,-39}, {0x10CC0,0x10CF2,1,-64}, {0x10D70,0x10D85,1,-32},
	{0x118C0,0x118DF,1,-32}, {0x16E60,0x16E7F,1,-32}, {0x16EBB,0x16ED3,1,-27}, {0x1E922,0x1E943,1,-34},
};
/* Title-casing that produces more than one character */
static const mb_case_full aMbTitleFull[] = {
	{0xDF,{0x53,0x73,0x0}},
	{0x149,{0x2BC,0x4E,0x0}},
	{0x1F0,{0x4A,0x30C,0x0}},
	{0x390,{0x399,0x308,0x301}},
	{0x3B0,{0x3A5,0x308,0x301}},
	{0x587,{0x535,0x582,0x0}},
	{0x1E96,{0x48,0x331,0x0}},
	{0x1E97,{0x54,0x308,0x0}},
	{0x1E98,{0x57,0x30A,0x0}},
	{0x1E99,{0x59,0x30A,0x0}},
	{0x1E9A,{0x41,0x2BE,0x0}},
	{0x1F50,{0x3A5,0x313,0x0}},
	{0x1F52,{0x3A5,0x313,0x300}},
	{0x1F54,{0x3A5,0x313,0x301}},
	{0x1F56,{0x3A5,0x313,0x342}},
	{0x1FB2,{0x1FBA,0x345,0x0}},
	{0x1FB4,{0x386,0x345,0x0}},
	{0x1FB6,{0x391,0x342,0x0}},
	{0x1FB7,{0x391,0x342,0x345}},
	{0x1FC2,{0x1FCA,0x345,0x0}},
	{0x1FC4,{0x389,0x345,0x0}},
	{0x1FC6,{0x397,0x342,0x0}},
	{0x1FC7,{0x397,0x342,0x345}},
	{0x1FD2,{0x399,0x308,0x300}},
	{0x1FD3,{0x399,0x308,0x301}},
	{0x1FD6,{0x399,0x342,0x0}},
	{0x1FD7,{0x399,0x308,0x342}},
	{0x1FE2,{0x3A5,0x308,0x300}},
	{0x1FE3,{0x3A5,0x308,0x301}},
	{0x1FE4,{0x3A1,0x313,0x0}},
	{0x1FE6,{0x3A5,0x342,0x0}},
	{0x1FE7,{0x3A5,0x308,0x342}},
	{0x1FF2,{0x1FFA,0x345,0x0}},
	{0x1FF4,{0x38F,0x345,0x0}},
	{0x1FF6,{0x3A9,0x342,0x0}},
	{0x1FF7,{0x3A9,0x342,0x345}},
	{0xFB00,{0x46,0x66,0x0}},
	{0xFB01,{0x46,0x69,0x0}},
	{0xFB02,{0x46,0x6C,0x0}},
	{0xFB03,{0x46,0x66,0x69}},
	{0xFB04,{0x46,0x66,0x6C}},
	{0xFB05,{0x53,0x74,0x0}},
	{0xFB06,{0x53,0x74,0x0}},
	{0xFB13,{0x544,0x576,0x0}},
	{0xFB14,{0x544,0x565,0x0}},
	{0xFB15,{0x544,0x56B,0x0}},
	{0xFB16,{0x54E,0x576,0x0}},
	{0xFB17,{0x544,0x56D,0x0}},
};
/* Unicode's Cased property: a character that CARRIES case */
static const sxu32 aMbCased[][2] = {
	{0x41,0x5A}, {0x61,0x7A}, {0xAA,0xAA}, {0xB5,0xB5}, {0xBA,0xBA},
	{0xC0,0xD6}, {0xD8,0xF6}, {0xF8,0x1BA}, {0x1BC,0x1BF}, {0x1C4,0x293},
	{0x296,0x2AF}, {0x370,0x373}, {0x376,0x377}, {0x37B,0x37D}, {0x37F,0x37F},
	{0x386,0x386}, {0x388,0x38A}, {0x38C,0x38C}, {0x38E,0x3A1}, {0x3A3,0x3F5},
	{0x3F7,0x481}, {0x48A,0x52F}, {0x531,0x556}, {0x560,0x588}, {0x10A0,0x10C5},
	{0x10C7,0x10C7}, {0x10CD,0x10CD}, {0x10D0,0x10FA}, {0x10FD,0x10FF}, {0x13A0,0x13F5},
	{0x13F8,0x13FD}, {0x1C80,0x1C8A}, {0x1C90,0x1CBA}, {0x1CBD,0x1CBF}, {0x1D00,0x1D2B},
	{0x1D6B,0x1D77}, {0x1D79,0x1D9A}, {0x1E00,0x1F15}, {0x1F18,0x1F1D}, {0x1F20,0x1F45},
	{0x1F48,0x1F4D}, {0x1F50,0x1F57}, {0x1F59,0x1F59}, {0x1F5B,0x1F5B}, {0x1F5D,0x1F5D},
	{0x1F5F,0x1F7D}, {0x1F80,0x1FB4}, {0x1FB6,0x1FBC}, {0x1FBE,0x1FBE}, {0x1FC2,0x1FC4},
	{0x1FC6,0x1FCC}, {0x1FD0,0x1FD3}, {0x1FD6,0x1FDB}, {0x1FE0,0x1FEC}, {0x1FF2,0x1FF4},
	{0x1FF6,0x1FFC}, {0x2102,0x2102}, {0x2107,0x2107}, {0x210A,0x2113}, {0x2115,0x2115},
	{0x2119,0x211D}, {0x2124,0x2124}, {0x2126,0x2126}, {0x2128,0x2128}, {0x212A,0x212D},
	{0x212F,0x2134}, {0x2139,0x2139}, {0x213C,0x213F}, {0x2145,0x2149}, {0x214E,0x214E},
	{0x2160,0x217F}, {0x2183,0x2184}, {0x24B6,0x24E9}, {0x2C00,0x2C7B}, {0x2C7E,0x2CE4},
	{0x2CEB,0x2CEE}, {0x2CF2,0x2CF3}, {0x2D00,0x2D25}, {0x2D27,0x2D27}, {0x2D2D,0x2D2D},
	{0xA640,0xA66D}, {0xA680,0xA69B}, {0xA722,0xA76F}, {0xA771,0xA787}, {0xA78B,0xA78E},
	{0xA790,0xA7DC}, {0xA7F5,0xA7F6}, {0xA7FA,0xA7FA}, {0xAB30,0xAB5A}, {0xAB60,0xAB68},
	{0xAB70,0xABBF}, {0xFB00,0xFB06}, {0xFB13,0xFB17}, {0xFF21,0xFF3A}, {0xFF41,0xFF5A},
	{0x10400,0x1044F}, {0x104B0,0x104D3}, {0x104D8,0x104FB}, {0x10570,0x1057A}, {0x1057C,0x1058A},
	{0x1058C,0x10592}, {0x10594,0x10595}, {0x10597,0x105A1}, {0x105A3,0x105B1}, {0x105B3,0x105B9},
	{0x105BB,0x105BC}, {0x10C80,0x10CB2}, {0x10CC0,0x10CF2}, {0x10D50,0x10D65}, {0x10D70,0x10D85},
	{0x118A0,0x118DF}, {0x16E40,0x16E7F}, {0x16EA0,0x16EB8}, {0x16EBB,0x16ED3}, {0x1D400,0x1D454},
	{0x1D456,0x1D49C}, {0x1D49E,0x1D49F}, {0x1D4A2,0x1D4A2}, {0x1D4A5,0x1D4A6}, {0x1D4A9,0x1D4AC},
	{0x1D4AE,0x1D4B9}, {0x1D4BB,0x1D4BB}, {0x1D4BD,0x1D4C3}, {0x1D4C5,0x1D505}, {0x1D507,0x1D50A},
	{0x1D50D,0x1D514}, {0x1D516,0x1D51C}, {0x1D51E,0x1D539}, {0x1D53B,0x1D53E}, {0x1D540,0x1D544},
	{0x1D546,0x1D546}, {0x1D54A,0x1D550}, {0x1D552,0x1D6A5}, {0x1D6A8,0x1D6C0}, {0x1D6C2,0x1D6DA},
	{0x1D6DC,0x1D6FA}, {0x1D6FC,0x1D714}, {0x1D716,0x1D734}, {0x1D736,0x1D74E}, {0x1D750,0x1D76E},
	{0x1D770,0x1D788}, {0x1D78A,0x1D7A8}, {0x1D7AA,0x1D7C2}, {0x1D7C4,0x1D7CB}, {0x1DF00,0x1DF09},
	{0x1DF0B,0x1DF1E}, {0x1DF25,0x1DF2A}, {0x1E900,0x1E943}, {0x1F130,0x1F149}, {0x1F150,0x1F169},
	{0x1F170,0x1F189},
};
/* Unicode's Case_Ignorable property: apostrophes, combining marks, modifier letters -- they leave a title-case word boundary exactly as they found it */
static const sxu32 aMbIgnorable[][2] = {
	{0x27,0x27}, {0x2E,0x2E}, {0x3A,0x3A}, {0x5E,0x5E}, {0x60,0x60},
	{0xA8,0xA8}, {0xAD,0xAD}, {0xAF,0xAF}, {0xB4,0xB4}, {0xB7,0xB8},
	{0x2B0,0x36F}, {0x374,0x375}, {0x37A,0x37A}, {0x384,0x385}, {0x387,0x387},
	{0x483,0x489}, {0x559,0x559}, {0x55F,0x55F}, {0x591,0x5BD}, {0x5BF,0x5BF},
	{0x5C1,0x5C2}, {0x5C4,0x5C5}, {0x5C7,0x5C7}, {0x5F4,0x5F4}, {0x600,0x605},
	{0x610,0x61A}, {0x61C,0x61C}, {0x640,0x640}, {0x64B,0x65F}, {0x670,0x670},
	{0x6D6,0x6DD}, {0x6DF,0x6E8}, {0x6EA,0x6ED}, {0x70F,0x70F}, {0x711,0x711},
	{0x730,0x74A}, {0x7A6,0x7B0}, {0x7EB,0x7F5}, {0x7FA,0x7FA}, {0x7FD,0x7FD},
	{0x816,0x82D}, {0x859,0x85B}, {0x888,0x888}, {0x890,0x891}, {0x897,0x89F},
	{0x8C9,0x902}, {0x93A,0x93A}, {0x93C,0x93C}, {0x941,0x948}, {0x94D,0x94D},
	{0x951,0x957}, {0x962,0x963}, {0x971,0x971}, {0x981,0x981}, {0x9BC,0x9BC},
	{0x9C1,0x9C4}, {0x9CD,0x9CD}, {0x9E2,0x9E3}, {0x9FE,0x9FE}, {0xA01,0xA02},
	{0xA3C,0xA3C}, {0xA41,0xA42}, {0xA47,0xA48}, {0xA4B,0xA4D}, {0xA51,0xA51},
	{0xA70,0xA71}, {0xA75,0xA75}, {0xA81,0xA82}, {0xABC,0xABC}, {0xAC1,0xAC5},
	{0xAC7,0xAC8}, {0xACD,0xACD}, {0xAE2,0xAE3}, {0xAFA,0xAFF}, {0xB01,0xB01},
	{0xB3C,0xB3C}, {0xB3F,0xB3F}, {0xB41,0xB44}, {0xB4D,0xB4D}, {0xB55,0xB56},
	{0xB62,0xB63}, {0xB82,0xB82}, {0xBC0,0xBC0}, {0xBCD,0xBCD}, {0xC00,0xC00},
	{0xC04,0xC04}, {0xC3C,0xC3C}, {0xC3E,0xC40}, {0xC46,0xC48}, {0xC4A,0xC4D},
	{0xC55,0xC56}, {0xC62,0xC63}, {0xC81,0xC81}, {0xCBC,0xCBC}, {0xCBF,0xCBF},
	{0xCC6,0xCC6}, {0xCCC,0xCCD}, {0xCE2,0xCE3}, {0xD00,0xD01}, {0xD3B,0xD3C},
	{0xD41,0xD44}, {0xD4D,0xD4D}, {0xD62,0xD63}, {0xD81,0xD81}, {0xDCA,0xDCA},
	{0xDD2,0xDD4}, {0xDD6,0xDD6}, {0xE31,0xE31}, {0xE34,0xE3A}, {0xE46,0xE4E},
	{0xEB1,0xEB1}, {0xEB4,0xEBC}, {0xEC6,0xEC6}, {0xEC8,0xECE}, {0xF18,0xF19},
	{0xF35,0xF35}, {0xF37,0xF37}, {0xF39,0xF39}, {0xF71,0xF7E}, {0xF80,0xF84},
	{0xF86,0xF87}, {0xF8D,0xF97}, {0xF99,0xFBC}, {0xFC6,0xFC6}, {0x102D,0x1030},
	{0x1032,0x1037}, {0x1039,0x103A}, {0x103D,0x103E}, {0x1058,0x1059}, {0x105E,0x1060},
	{0x1071,0x1074}, {0x1082,0x1082}, {0x1085,0x1086}, {0x108D,0x108D}, {0x109D,0x109D},
	{0x10FC,0x10FC}, {0x135D,0x135F}, {0x1712,0x1714}, {0x1732,0x1733}, {0x1752,0x1753},
	{0x1772,0x1773}, {0x17B4,0x17B5}, {0x17B7,0x17BD}, {0x17C6,0x17C6}, {0x17C9,0x17D3},
	{0x17D7,0x17D7}, {0x17DD,0x17DD}, {0x180B,0x180F}, {0x1843,0x1843}, {0x1885,0x1886},
	{0x18A9,0x18A9}, {0x1920,0x1922}, {0x1927,0x1928}, {0x1932,0x1932}, {0x1939,0x193B},
	{0x1A17,0x1A18}, {0x1A1B,0x1A1B}, {0x1A56,0x1A56}, {0x1A58,0x1A5E}, {0x1A60,0x1A60},
	{0x1A62,0x1A62}, {0x1A65,0x1A6C}, {0x1A73,0x1A7C}, {0x1A7F,0x1A7F}, {0x1AA7,0x1AA7},
	{0x1AB0,0x1ADD}, {0x1AE0,0x1AEB}, {0x1B00,0x1B03}, {0x1B34,0x1B34}, {0x1B36,0x1B3A},
	{0x1B3C,0x1B3C}, {0x1B42,0x1B42}, {0x1B6B,0x1B73}, {0x1B80,0x1B81}, {0x1BA2,0x1BA5},
	{0x1BA8,0x1BA9}, {0x1BAB,0x1BAD}, {0x1BE6,0x1BE6}, {0x1BE8,0x1BE9}, {0x1BED,0x1BED},
	{0x1BEF,0x1BF1}, {0x1C2C,0x1C33}, {0x1C36,0x1C37}, {0x1C78,0x1C7D}, {0x1CD0,0x1CD2},
	{0x1CD4,0x1CE0}, {0x1CE2,0x1CE8}, {0x1CED,0x1CED}, {0x1CF4,0x1CF4}, {0x1CF8,0x1CF9},
	{0x1D2C,0x1D6A}, {0x1D78,0x1D78}, {0x1D9B,0x1DFF}, {0x1FBD,0x1FBD}, {0x1FBF,0x1FC1},
	{0x1FCD,0x1FCF}, {0x1FDD,0x1FDF}, {0x1FED,0x1FEF}, {0x1FFD,0x1FFE}, {0x200B,0x200F},
	{0x2018,0x2019}, {0x2024,0x2024}, {0x2027,0x2027}, {0x202A,0x202E}, {0x2060,0x2064},
	{0x2066,0x206F}, {0x2071,0x2071}, {0x207F,0x207F}, {0x2090,0x209C}, {0x20D0,0x20F0},
	{0x2C7C,0x2C7D}, {0x2CEF,0x2CF1}, {0x2D6F,0x2D6F}, {0x2D7F,0x2D7F}, {0x2DE0,0x2DFF},
	{0x2E2F,0x2E2F}, {0x3005,0x3005}, {0x302A,0x302D}, {0x3031,0x3035}, {0x303B,0x303B},
	{0x3099,0x309E}, {0x30FC,0x30FE}, {0xA015,0xA015}, {0xA4F8,0xA4FD}, {0xA60C,0xA60C},
	{0xA66F,0xA672}, {0xA674,0xA67D}, {0xA67F,0xA67F}, {0xA69C,0xA69F}, {0xA6F0,0xA6F1},
	{0xA700,0xA721}, {0xA770,0xA770}, {0xA788,0xA78A}, {0xA7F1,0xA7F4}, {0xA7F8,0xA7F9},
	{0xA802,0xA802}, {0xA806,0xA806}, {0xA80B,0xA80B}, {0xA825,0xA826}, {0xA82C,0xA82C},
	{0xA8C4,0xA8C5}, {0xA8E0,0xA8F1}, {0xA8FF,0xA8FF}, {0xA926,0xA92D}, {0xA947,0xA951},
	{0xA980,0xA982}, {0xA9B3,0xA9B3}, {0xA9B6,0xA9B9}, {0xA9BC,0xA9BD}, {0xA9CF,0xA9CF},
	{0xA9E5,0xA9E6}, {0xAA29,0xAA2E}, {0xAA31,0xAA32}, {0xAA35,0xAA36}, {0xAA43,0xAA43},
	{0xAA4C,0xAA4C}, {0xAA70,0xAA70}, {0xAA7C,0xAA7C}, {0xAAB0,0xAAB0}, {0xAAB2,0xAAB4},
	{0xAAB7,0xAAB8}, {0xAABE,0xAABF}, {0xAAC1,0xAAC1}, {0xAADD,0xAADD}, {0xAAEC,0xAAED},
	{0xAAF3,0xAAF4}, {0xAAF6,0xAAF6}, {0xAB5B,0xAB5F}, {0xAB69,0xAB6B}, {0xABE5,0xABE5},
	{0xABE8,0xABE8}, {0xABED,0xABED}, {0xFB1E,0xFB1E}, {0xFBB2,0xFBC2}, {0xFE00,0xFE0F},
	{0xFE13,0xFE13}, {0xFE20,0xFE2F}, {0xFE52,0xFE52}, {0xFE55,0xFE55}, {0xFEFF,0xFEFF},
	{0xFF07,0xFF07}, {0xFF0E,0xFF0E}, {0xFF1A,0xFF1A}, {0xFF3E,0xFF3E}, {0xFF40,0xFF40},
	{0xFF70,0xFF70}, {0xFF9E,0xFF9F}, {0xFFE3,0xFFE3}, {0xFFF9,0xFFFB}, {0x101FD,0x101FD},
	{0x102E0,0x102E0}, {0x10376,0x1037A}, {0x10780,0x10785}, {0x10787,0x107B0}, {0x107B2,0x107BA},
	{0x10A01,0x10A03}, {0x10A05,0x10A06}, {0x10A0C,0x10A0F}, {0x10A38,0x10A3A}, {0x10A3F,0x10A3F},
	{0x10AE5,0x10AE6}, {0x10D24,0x10D27}, {0x10D4E,0x10D4E}, {0x10D69,0x10D6D}, {0x10D6F,0x10D6F},
	{0x10EAB,0x10EAC}, {0x10EC5,0x10EC5}, {0x10EFA,0x10EFF}, {0x10F46,0x10F50}, {0x10F82,0x10F85},
	{0x11001,0x11001}, {0x11038,0x11046}, {0x11070,0x11070}, {0x11073,0x11074}, {0x1107F,0x11081},
	{0x110B3,0x110B6}, {0x110B9,0x110BA}, {0x110BD,0x110BD}, {0x110C2,0x110C2}, {0x110CD,0x110CD},
	{0x11100,0x11102}, {0x11127,0x1112B}, {0x1112D,0x11134}, {0x11173,0x11173}, {0x11180,0x11181},
	{0x111B6,0x111BE}, {0x111C9,0x111CC}, {0x111CF,0x111CF}, {0x1122F,0x11231}, {0x11234,0x11234},
	{0x11236,0x11237}, {0x1123E,0x1123E}, {0x11241,0x11241}, {0x112DF,0x112DF}, {0x112E3,0x112EA},
	{0x11300,0x11301}, {0x1133B,0x1133C}, {0x11340,0x11340}, {0x11366,0x1136C}, {0x11370,0x11374},
	{0x113BB,0x113C0}, {0x113CE,0x113CE}, {0x113D0,0x113D0}, {0x113D2,0x113D2}, {0x113E1,0x113E2},
	{0x11438,0x1143F}, {0x11442,0x11444}, {0x11446,0x11446}, {0x1145E,0x1145E}, {0x114B3,0x114B8},
	{0x114BA,0x114BA}, {0x114BF,0x114C0}, {0x114C2,0x114C3}, {0x115B2,0x115B5}, {0x115BC,0x115BD},
	{0x115BF,0x115C0}, {0x115DC,0x115DD}, {0x11633,0x1163A}, {0x1163D,0x1163D}, {0x1163F,0x11640},
	{0x116AB,0x116AB}, {0x116AD,0x116AD}, {0x116B0,0x116B5}, {0x116B7,0x116B7}, {0x1171D,0x1171D},
	{0x1171F,0x1171F}, {0x11722,0x11725}, {0x11727,0x1172B}, {0x1182F,0x11837}, {0x11839,0x1183A},
	{0x1193B,0x1193C}, {0x1193E,0x1193E}, {0x11943,0x11943}, {0x119D4,0x119D7}, {0x119DA,0x119DB},
	{0x119E0,0x119E0}, {0x11A01,0x11A0A}, {0x11A33,0x11A38}, {0x11A3B,0x11A3E}, {0x11A47,0x11A47},
	{0x11A51,0x11A56}, {0x11A59,0x11A5B}, {0x11A8A,0x11A96}, {0x11A98,0x11A99}, {0x11B60,0x11B60},
	{0x11B62,0x11B64}, {0x11B66,0x11B66}, {0x11C30,0x11C36}, {0x11C38,0x11C3D}, {0x11C3F,0x11C3F},
	{0x11C92,0x11CA7}, {0x11CAA,0x11CB0}, {0x11CB2,0x11CB3}, {0x11CB5,0x11CB6}, {0x11D31,0x11D36},
	{0x11D3A,0x11D3A}, {0x11D3C,0x11D3D}, {0x11D3F,0x11D45}, {0x11D47,0x11D47}, {0x11D90,0x11D91},
	{0x11D95,0x11D95}, {0x11D97,0x11D97}, {0x11DD9,0x11DD9}, {0x11EF3,0x11EF4}, {0x11F00,0x11F01},
	{0x11F36,0x11F3A}, {0x11F40,0x11F40}, {0x11F42,0x11F42}, {0x11F5A,0x11F5A}, {0x13430,0x13440},
	{0x13447,0x13455}, {0x1611E,0x16129}, {0x1612D,0x1612F}, {0x16AF0,0x16AF4}, {0x16B30,0x16B36},
	{0x16B40,0x16B43}, {0x16D40,0x16D42}, {0x16D6B,0x16D6C}, {0x16F4F,0x16F4F}, {0x16F8F,0x16F9F},
	{0x16FE0,0x16FE1}, {0x16FE3,0x16FE4}, {0x16FF2,0x16FF3}, {0x1AFF0,0x1AFF3}, {0x1AFF5,0x1AFFB},
	{0x1AFFD,0x1AFFE}, {0x1BC9D,0x1BC9E}, {0x1BCA0,0x1BCA3}, {0x1CF00,0x1CF2D}, {0x1CF30,0x1CF46},
	{0x1D167,0x1D169}, {0x1D173,0x1D182}, {0x1D185,0x1D18B}, {0x1D1AA,0x1D1AD}, {0x1D242,0x1D244},
	{0x1DA00,0x1DA36}, {0x1DA3B,0x1DA6C}, {0x1DA75,0x1DA75}, {0x1DA84,0x1DA84}, {0x1DA9B,0x1DA9F},
	{0x1DAA1,0x1DAAF}, {0x1E000,0x1E006}, {0x1E008,0x1E018}, {0x1E01B,0x1E021}, {0x1E023,0x1E024},
	{0x1E026,0x1E02A}, {0x1E030,0x1E06D}, {0x1E08F,0x1E08F}, {0x1E130,0x1E13D}, {0x1E2AE,0x1E2AE},
	{0x1E2EC,0x1E2EF}, {0x1E4EB,0x1E4EF}, {0x1E5EE,0x1E5EF}, {0x1E6E3,0x1E6E3}, {0x1E6E6,0x1E6E6},
	{0x1E6EE,0x1E6EF}, {0x1E6F5,0x1E6F5}, {0x1E6FF,0x1E6FF}, {0x1E8D0,0x1E8D6}, {0x1E944,0x1E94B},
	{0x1F3FB,0x1F3FF}, {0xE0001,0xE0001}, {0xE0020,0xE007F}, {0xE0100,0xE01EF},
};

/* Binary search a case table for the row covering cp, honouring its step. */
static const mb_case_range * MbCaseFind(const mb_case_range *aTab,sxu32 nTab,sxu32 cp)
{
	sxu32 iLo = 0,iHi = nTab;
	while( iLo < iHi ){
		sxu32 iMid = iLo + (iHi - iLo) / 2;
		if( cp < aTab[iMid].iFirst ){
			iHi = iMid;
		}else if( cp > aTab[iMid].iLast ){
			iLo = iMid + 1;
		}else{
			return ((cp - aTab[iMid].iFirst) % aTab[iMid].iStep) == 0 ? &aTab[iMid] : 0;
		}
	}
	return 0;
}
static sxu32 MbMapSimple(const mb_case_range *aTab,sxu32 nTab,sxu32 cp)
{
	const mb_case_range *pRow = MbCaseFind(aTab,nTab,cp);
	return pRow ? (sxu32)((sxi64)cp + pRow->iDelta) : cp;
}
/* The multi-character mapping for cp, or 0 when it has none. */
static const sxu32 * MbMapFull(const mb_case_full *aTab,sxu32 nTab,sxu32 cp)
{
	sxu32 iLo = 0,iHi = nTab;
	while( iLo < iHi ){
		sxu32 iMid = iLo + (iHi - iLo) / 2;
		if( cp < aTab[iMid].iCp ){
			iHi = iMid;
		}else if( cp > aTab[iMid].iCp ){
			iLo = iMid + 1;
		}else{
			return aTab[iMid].aTo;
		}
	}
	return 0;
}
static int MbInPairs(const sxu32 (*aTab)[2],sxu32 nTab,sxu32 cp)
{
	sxu32 iLo = 0,iHi = nTab;
	while( iLo < iHi ){
		sxu32 iMid = iLo + (iHi - iLo) / 2;
		if( cp < aTab[iMid][0] ){
			iHi = iMid;
		}else if( cp > aTab[iMid][1] ){
			iLo = iMid + 1;
		}else{
			return 1;
		}
	}
	return 0;
}
static sxu32 MbToLower(sxu32 c){ return MbMapSimple(aMbLower,SX_ARRAYSIZE(aMbLower),c); }
static sxu32 MbToUpper(sxu32 c){ return MbMapSimple(aMbUpper,SX_ARRAYSIZE(aMbUpper),c); }
static sxu32 MbToTitle(sxu32 c){ return MbMapSimple(aMbTitle,SX_ARRAYSIZE(aMbTitle),c); }
/* The [cp,to] row for c: TRUE with *pTo set, or FALSE when it has none. A row
 * may map a code point to ITSELF (aMbFoldSimple's Cherokee capitals), which is
 * why the answer is not just "c when absent". */
static int MbMapPair(const sxu32 (*aTab)[2],sxu32 nTab,sxu32 c,sxu32 *pTo)
{
	sxu32 iLo = 0,iHi = nTab;
	while( iLo < iHi ){
		sxu32 iMid = iLo + (iHi - iLo) / 2;
		if( c < aTab[iMid][0] ){
			iHi = iMid;
		}else if( c > aTab[iMid][0] ){
			iLo = iMid + 1;
		}else{
			*pTo = aTab[iMid][1];
			return 1;
		}
	}
	return 0;
}
/* Simple case folding: the lower-case mapping, but for the code points
 * aMbFoldSimple lists. */
static sxu32 MbToFold(sxu32 c)
{
	sxu32 f;
	return MbMapPair(aMbFoldSimple,SX_ARRAYSIZE(aMbFoldSimple),c,&f) ? f : MbToLower(c);
}
/* Does this character CARRY case? It is what a title-case word boundary is made
 * of: a word starts at a cased character whose predecessor was neither cased nor
 * case-ignorable, which is why "a1b" titles to "A1B" (a digit carries no case
 * and ends the word) while "o'neil" titles to "O'neil" (an apostrophe is
 * ignorable and the word runs on through it). */
static int MbIsCased(sxu32 c){ return MbInPairs(aMbCased,SX_ARRAYSIZE(aMbCased),c); }
static int MbIsCaseIgnorable(sxu32 c){ return MbInPairs(aMbIgnorable,SX_ARRAYSIZE(aMbIgnorable),c); }
/* The code a case-INSENSITIVE comparison sees: php folds through the simple
 * upper mapping and back down, so ς, σ and Σ are one character and the Kelvin
 * sign is a plain k — but ı is NOT an i (its upper case is I, whose lower case
 * is i, and php still keeps the two apart), and a character whose case mapping
 * expands (ß) folds to itself because a simple mapping is all this asks for. */
static sxu32 MbFoldCode(sxu32 c)
{
	if( c == 0x0131 ){
		return c;   /* U+0131 LATIN SMALL LETTER DOTLESS I */
	}
	return MbToLower(MbToUpper(c));
}
/* php's East Asian WIDE and FULLWIDTH set: two columns each, one for
 * everything else. Derived from php 8.5 by asking mb_strwidth() for every
 * code point, which is the only way to keep up with it — php 8.4 replaced the
 * old wcwidth-shaped ranges with Unicode's East Asian Width property, and that
 * is where the emoji blocks (U+1F300.., two columns) came from. */
static const sxu32 aMbWide[][2] = {
	{0x1100,0x115F}, {0x231A,0x231B}, {0x2329,0x232A}, {0x23E9,0x23EC}, {0x23F0,0x23F0},
	{0x23F3,0x23F3}, {0x25FD,0x25FE}, {0x2614,0x2615}, {0x2630,0x2637}, {0x2648,0x2653},
	{0x267F,0x267F}, {0x268A,0x268F}, {0x2693,0x2693}, {0x26A1,0x26A1}, {0x26AA,0x26AB},
	{0x26BD,0x26BE}, {0x26C4,0x26C5}, {0x26CE,0x26CE}, {0x26D4,0x26D4}, {0x26EA,0x26EA},
	{0x26F2,0x26F3}, {0x26F5,0x26F5}, {0x26FA,0x26FA}, {0x26FD,0x26FD}, {0x2705,0x2705},
	{0x270A,0x270B}, {0x2728,0x2728}, {0x274C,0x274C}, {0x274E,0x274E}, {0x2753,0x2755},
	{0x2757,0x2757}, {0x2795,0x2797}, {0x27B0,0x27B0}, {0x27BF,0x27BF}, {0x2B1B,0x2B1C},
	{0x2B50,0x2B50}, {0x2B55,0x2B55}, {0x2E80,0x2E99}, {0x2E9B,0x2EF3}, {0x2F00,0x2FD5},
	{0x2FF0,0x303E}, {0x3041,0x3096}, {0x3099,0x30FF}, {0x3105,0x312F}, {0x3131,0x318E},
	{0x3190,0x31E5}, {0x31EF,0x321E}, {0x3220,0x3247}, {0x3250,0xA48C}, {0xA490,0xA4C6},
	{0xA960,0xA97C}, {0xAC00,0xD7A3}, {0xF900,0xFAFF}, {0xFE10,0xFE19}, {0xFE30,0xFE52},
	{0xFE54,0xFE66}, {0xFE68,0xFE6B}, {0xFF01,0xFF60}, {0xFFE0,0xFFE6}, {0x16FE0,0x16FE4},
	{0x16FF0,0x16FF6}, {0x17000,0x18CD5}, {0x18CFF,0x18D1E}, {0x18D80,0x18DF2}, {0x1AFF0,0x1AFF3},
	{0x1AFF5,0x1AFFB}, {0x1AFFD,0x1AFFE}, {0x1B000,0x1B122}, {0x1B132,0x1B132}, {0x1B150,0x1B152},
	{0x1B155,0x1B155}, {0x1B164,0x1B167}, {0x1B170,0x1B2FB}, {0x1D300,0x1D356}, {0x1D360,0x1D376},
	{0x1F004,0x1F004}, {0x1F0CF,0x1F0CF}, {0x1F18E,0x1F18E}, {0x1F191,0x1F19A}, {0x1F200,0x1F202},
	{0x1F210,0x1F23B}, {0x1F240,0x1F248}, {0x1F250,0x1F251}, {0x1F260,0x1F265}, {0x1F300,0x1F320},
	{0x1F32D,0x1F335}, {0x1F337,0x1F37C}, {0x1F37E,0x1F393}, {0x1F3A0,0x1F3CA}, {0x1F3CF,0x1F3D3},
	{0x1F3E0,0x1F3F0}, {0x1F3F4,0x1F3F4}, {0x1F3F8,0x1F43E}, {0x1F440,0x1F440}, {0x1F442,0x1F4FC},
	{0x1F4FF,0x1F53D}, {0x1F54B,0x1F54E}, {0x1F550,0x1F567}, {0x1F57A,0x1F57A}, {0x1F595,0x1F596},
	{0x1F5A4,0x1F5A4}, {0x1F5FB,0x1F64F}, {0x1F680,0x1F6C5}, {0x1F6CC,0x1F6CC}, {0x1F6D0,0x1F6D2},
	{0x1F6D5,0x1F6D8}, {0x1F6DC,0x1F6DF}, {0x1F6EB,0x1F6EC}, {0x1F6F4,0x1F6FC}, {0x1F7E0,0x1F7EB},
	{0x1F7F0,0x1F7F0}, {0x1F90C,0x1F93A}, {0x1F93C,0x1F945}, {0x1F947,0x1F9FF}, {0x1FA70,0x1FA7C},
	{0x1FA80,0x1FA8A}, {0x1FA8E,0x1FAC6}, {0x1FAC8,0x1FAC8}, {0x1FACD,0x1FADC}, {0x1FADF,0x1FAEA},
	{0x1FAEF,0x1FAF8}, {0x20000,0x2FFFD}, {0x30000,0x3FFFD},
};
static int MbCodeWidth(sxu32 cp)
{
	return MbInPairs(aMbWide,SX_ARRAYSIZE(aMbWide),cp) ? 2 : 1;
}

/* --- Encodings and the character walk ---------------------------------- */

/*
 * The three encodings PHL models (the scope cut — php's full encoding zoo
 * is out; a php-VALID name PHL does not model, e.g. SJIS, raises the same
 * ValueError php uses for a truly invalid name). They differ in exactly two
 * ways, and both matter to every function here: how many BYTES a character
 * takes, and which byte sequences are characters at all.
 *
 *   UTF-8    1..4 bytes per character; an ill-formed run is php's error
 *            character, which mbstring counts as one and re-encodes as '?'.
 *   LATIN1   one byte per character, and its VALUE is the code point — which
 *            is what makes 8bit/binary/ISO-8859-1 one encoding here: php's
 *            answers for the three are byte-identical on every function below.
 *   ASCII    one byte per character; a byte over 0x7F is an error character.
 */
#define MB_ENC_UTF8    0
#define MB_ENC_LATIN1  1
#define MB_ENC_ASCII   2
/*
 *   CP1252   one byte per character too, and identical to LATIN1 except for the
 *            0x80..0x9F band, where Windows-1252 puts twenty-seven typographic
 *            characters (the euro sign, the curly quotes, the dashes) instead of
 *            the C1 controls. The five bytes the code page leaves undefined keep
 *            their LATIN1 code point, which is what php's own table does -- every
 *            byte is a character, `mb_check_encoding()` answers true for all 256,
 *            and the round trip is exact.
 *
 * It is here because egulias/email-validator -- the email validator under
 * Respect\Validation, Symfony, Laravel and PHPUnit's own dependencies -- converts
 * every single character it lexes `from` Windows-1252, so refusing the name put an
 * unhandled TypeError through every email validation in the ecosystem.
 */
#define MB_ENC_CP1252  3
/* The 0x80..0x9F band. A zero entry is one of the five undefined bytes, which
 * take their own value as their code point. */
static const sxu32 aMbCp1252[32] = {
	0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
	0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0,
	0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
	0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178
};
/* One CP1252 byte as a code point. */
static sxu32 MbCp1252Decode(unsigned char c)
{
	if( c >= 0x80 && c <= 0x9F && aMbCp1252[c - 0x80] != 0 ){
		return aMbCp1252[c - 0x80];
	}
	return (sxu32)c;
}
/* ...and back: the CP1252 byte for a code point, or -1 when it has none. */
static int MbCp1252Encode(sxu32 cp)
{
	int i;
	if( cp <= 0xFF ){
		/* A byte in the band means the C1 control, which CP1252 only keeps for
		 * the five undefined slots; everything else outside the band is LATIN1. */
		if( cp < 0x80 || cp > 0x9F ){
			return (int)cp;
		}
		return aMbCp1252[cp - 0x80] == 0 ? (int)cp : -1;
	}
	for( i = 0 ; i < 32 ; i++ ){
		if( aMbCp1252[i] == cp ){
			return 0x80 + i;
		}
	}
	return -1;
}
/*
 * The other single-byte code pages php's mbstring has: ISO-8859-2 to -16 but -11
 * and -12, Windows-1251 and -1254, CP866 and CP850, KOI8-R and KOI8-U, ArmSCII-8.
 * Each is ASCII below 0x80 and a table above it, swept from php byte by byte;
 * 0xFFFF is a byte the page leaves undefined, which php decodes as an error
 * character. php's encoders are the exact inverse, the HIGHEST byte answering for
 * a code point two bytes share (ArmSCII-8's). One byte per character, so every
 * length and slice question is the byte count's, as for ISO-8859-1.
 */
#define MB_ENC_SB_FIRST 20
#define MB_ENC_SB_LAST  39
#define MbEncIsTable(e)  ((e) >= MB_ENC_SB_FIRST && (e) <= MB_ENC_SB_LAST)
static const sxu16 aMbSbWin1254[128] = {
	0x20AC, 0xFFFF, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
	0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0xFFFF, 0xFFFF, 0xFFFF,
	0xFFFF, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
	0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0xFFFF, 0xFFFF, 0x0178,
	0x00A0, 0x00A1, 0x00A2, 0x00A3, 0x00A4, 0x00A5, 0x00A6, 0x00A7,
	0x00A8, 0x00A9, 0x00AA, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x00AF,
	0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x00B4, 0x00B5, 0x00B6, 0x00B7,
	0x00B8, 0x00B9, 0x00BA, 0x00BB, 0x00BC, 0x00BD, 0x00BE, 0x00BF,
	0x00C0, 0x00C1, 0x00C2, 0x00C3, 0x00C4, 0x00C5, 0x00C6, 0x00C7,
	0x00C8, 0x00C9, 0x00CA, 0x00CB, 0x00CC, 0x00CD, 0x00CE, 0x00CF,
	0x011E, 0x00D1, 0x00D2, 0x00D3, 0x00D4, 0x00D5, 0x00D6, 0x00D7,
	0x00D8, 0x00D9, 0x00DA, 0x00DB, 0x00DC, 0x0130, 0x015E, 0x00DF,
	0x00E0, 0x00E1, 0x00E2, 0x00E3, 0x00E4, 0x00E5, 0x00E6, 0x00E7,
	0x00E8, 0x00E9, 0x00EA, 0x00EB, 0x00EC, 0x00ED, 0x00EE, 0x00EF,
	0x011F, 0x00F1, 0x00F2, 0x00F3, 0x00F4, 0x00F5, 0x00F6, 0x00F7,
	0x00F8, 0x00F9, 0x00FA, 0x00FB, 0x00FC, 0x0131, 0x015F, 0x00FF
};
static const sxu16 aMbSbIso8859_2[128] = {
	0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087,
	0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
	0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097,
	0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
	0x00A0, 0x0104, 0x02D8, 0x0141, 0x00A4, 0x013D, 0x015A, 0x00A7,
	0x00A8, 0x0160, 0x015E, 0x0164, 0x0179, 0x00AD, 0x017D, 0x017B,
	0x00B0, 0x0105, 0x02DB, 0x0142, 0x00B4, 0x013E, 0x015B, 0x02C7,
	0x00B8, 0x0161, 0x015F, 0x0165, 0x017A, 0x02DD, 0x017E, 0x017C,
	0x0154, 0x00C1, 0x00C2, 0x0102, 0x00C4, 0x0139, 0x0106, 0x00C7,
	0x010C, 0x00C9, 0x0118, 0x00CB, 0x011A, 0x00CD, 0x00CE, 0x010E,
	0x0110, 0x0143, 0x0147, 0x00D3, 0x00D4, 0x0150, 0x00D6, 0x00D7,
	0x0158, 0x016E, 0x00DA, 0x0170, 0x00DC, 0x00DD, 0x0162, 0x00DF,
	0x0155, 0x00E1, 0x00E2, 0x0103, 0x00E4, 0x013A, 0x0107, 0x00E7,
	0x010D, 0x00E9, 0x0119, 0x00EB, 0x011B, 0x00ED, 0x00EE, 0x010F,
	0x0111, 0x0144, 0x0148, 0x00F3, 0x00F4, 0x0151, 0x00F6, 0x00F7,
	0x0159, 0x016F, 0x00FA, 0x0171, 0x00FC, 0x00FD, 0x0163, 0x02D9
};
static const sxu16 aMbSbIso8859_3[128] = {
	0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087,
	0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
	0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097,
	0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
	0x00A0, 0x0126, 0x02D8, 0x00A3, 0x00A4, 0xFFFF, 0x0124, 0x00A7,
	0x00A8, 0x0130, 0x015E, 0x011E, 0x0134, 0x00AD, 0xFFFF, 0x017B,
	0x00B0, 0x0127, 0x00B2, 0x00B3, 0x00B4, 0x00B5, 0x0125, 0x00B7,
	0x00B8, 0x0131, 0x015F, 0x011F, 0x0135, 0x00BD, 0xFFFF, 0x017C,
	0x00C0, 0x00C1, 0x00C2, 0xFFFF, 0x00C4, 0x010A, 0x0108, 0x00C7,
	0x00C8, 0x00C9, 0x00CA, 0x00CB, 0x00CC, 0x00CD, 0x00CE, 0x00CF,
	0xFFFF, 0x00D1, 0x00D2, 0x00D3, 0x00D4, 0x0120, 0x00D6, 0x00D7,
	0x011C, 0x00D9, 0x00DA, 0x00DB, 0x00DC, 0x016C, 0x015C, 0x00DF,
	0x00E0, 0x00E1, 0x00E2, 0xFFFF, 0x00E4, 0x010B, 0x0109, 0x00E7,
	0x00E8, 0x00E9, 0x00EA, 0x00EB, 0x00EC, 0x00ED, 0x00EE, 0x00EF,
	0xFFFF, 0x00F1, 0x00F2, 0x00F3, 0x00F4, 0x0121, 0x00F6, 0x00F7,
	0x011D, 0x00F9, 0x00FA, 0x00FB, 0x00FC, 0x016D, 0x015D, 0x02D9
};
static const sxu16 aMbSbIso8859_4[128] = {
	0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087,
	0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
	0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097,
	0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
	0x00A0, 0x0104, 0x0138, 0x0156, 0x00A4, 0x0128, 0x013B, 0x00A7,
	0x00A8, 0x0160, 0x0112, 0x0122, 0x0166, 0x00AD, 0x017D, 0x00AF,
	0x00B0, 0x0105, 0x02DB, 0x0157, 0x00B4, 0x0129, 0x013C, 0x02C7,
	0x00B8, 0x0161, 0x0113, 0x0123, 0x0167, 0x014A, 0x017E, 0x014B,
	0x0100, 0x00C1, 0x00C2, 0x00C3, 0x00C4, 0x00C5, 0x00C6, 0x012E,
	0x010C, 0x00C9, 0x0118, 0x00CB, 0x0116, 0x00CD, 0x00CE, 0x012A,
	0x0110, 0x0145, 0x014C, 0x0136, 0x00D4, 0x00D5, 0x00D6, 0x00D7,
	0x00D8, 0x0172, 0x00DA, 0x00DB, 0x00DC, 0x0168, 0x016A, 0x00DF,
	0x0101, 0x00E1, 0x00E2, 0x00E3, 0x00E4, 0x00E5, 0x00E6, 0x012F,
	0x010D, 0x00E9, 0x0119, 0x00EB, 0x0117, 0x00ED, 0x00EE, 0x012B,
	0x0111, 0x0146, 0x014D, 0x0137, 0x00F4, 0x00F5, 0x00F6, 0x00F7,
	0x00F8, 0x0173, 0x00FA, 0x00FB, 0x00FC, 0x0169, 0x016B, 0x02D9
};
static const sxu16 aMbSbIso8859_5[128] = {
	0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087,
	0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
	0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097,
	0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
	0x00A0, 0x0401, 0x0402, 0x0403, 0x0404, 0x0405, 0x0406, 0x0407,
	0x0408, 0x0409, 0x040A, 0x040B, 0x040C, 0x00AD, 0x040E, 0x040F,
	0x0410, 0x0411, 0x0412, 0x0413, 0x0414, 0x0415, 0x0416, 0x0417,
	0x0418, 0x0419, 0x041A, 0x041B, 0x041C, 0x041D, 0x041E, 0x041F,
	0x0420, 0x0421, 0x0422, 0x0423, 0x0424, 0x0425, 0x0426, 0x0427,
	0x0428, 0x0429, 0x042A, 0x042B, 0x042C, 0x042D, 0x042E, 0x042F,
	0x0430, 0x0431, 0x0432, 0x0433, 0x0434, 0x0435, 0x0436, 0x0437,
	0x0438, 0x0439, 0x043A, 0x043B, 0x043C, 0x043D, 0x043E, 0x043F,
	0x0440, 0x0441, 0x0442, 0x0443, 0x0444, 0x0445, 0x0446, 0x0447,
	0x0448, 0x0449, 0x044A, 0x044B, 0x044C, 0x044D, 0x044E, 0x044F,
	0x2116, 0x0451, 0x0452, 0x0453, 0x0454, 0x0455, 0x0456, 0x0457,
	0x0458, 0x0459, 0x045A, 0x045B, 0x045C, 0x00A7, 0x045E, 0x045F
};
static const sxu16 aMbSbIso8859_6[128] = {
	0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087,
	0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
	0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097,
	0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
	0x00A0, 0xFFFF, 0xFFFF, 0xFFFF, 0x00A4, 0xFFFF, 0xFFFF, 0xFFFF,
	0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0x060C, 0x00AD, 0xFFFF, 0xFFFF,
	0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
	0xFFFF, 0xFFFF, 0xFFFF, 0x061B, 0xFFFF, 0xFFFF, 0xFFFF, 0x061F,
	0xFFFF, 0x0621, 0x0622, 0x0623, 0x0624, 0x0625, 0x0626, 0x0627,
	0x0628, 0x0629, 0x062A, 0x062B, 0x062C, 0x062D, 0x062E, 0x062F,
	0x0630, 0x0631, 0x0632, 0x0633, 0x0634, 0x0635, 0x0636, 0x0637,
	0x0638, 0x0639, 0x063A, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
	0x0640, 0x0641, 0x0642, 0x0643, 0x0644, 0x0645, 0x0646, 0x0647,
	0x0648, 0x0649, 0x064A, 0x064B, 0x064C, 0x064D, 0x064E, 0x064F,
	0x0650, 0x0651, 0x0652, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
	0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF
};
static const sxu16 aMbSbIso8859_7[128] = {
	0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087,
	0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
	0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097,
	0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
	0x00A0, 0x2018, 0x2019, 0x00A3, 0x20AC, 0x20AF, 0x00A6, 0x00A7,
	0x00A8, 0x00A9, 0x037A, 0x00AB, 0x00AC, 0x00AD, 0xFFFF, 0x2015,
	0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x0384, 0x0385, 0x0386, 0x00B7,
	0x0388, 0x0389, 0x038A, 0x00BB, 0x038C, 0x00BD, 0x038E, 0x038F,
	0x0390, 0x0391, 0x0392, 0x0393, 0x0394, 0x0395, 0x0396, 0x0397,
	0x0398, 0x0399, 0x039A, 0x039B, 0x039C, 0x039D, 0x039E, 0x039F,
	0x03A0, 0x03A1, 0xFFFF, 0x03A3, 0x03A4, 0x03A5, 0x03A6, 0x03A7,
	0x03A8, 0x03A9, 0x03AA, 0x03AB, 0x03AC, 0x03AD, 0x03AE, 0x03AF,
	0x03B0, 0x03B1, 0x03B2, 0x03B3, 0x03B4, 0x03B5, 0x03B6, 0x03B7,
	0x03B8, 0x03B9, 0x03BA, 0x03BB, 0x03BC, 0x03BD, 0x03BE, 0x03BF,
	0x03C0, 0x03C1, 0x03C2, 0x03C3, 0x03C4, 0x03C5, 0x03C6, 0x03C7,
	0x03C8, 0x03C9, 0x03CA, 0x03CB, 0x03CC, 0x03CD, 0x03CE, 0xFFFF
};
static const sxu16 aMbSbIso8859_8[128] = {
	0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087,
	0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
	0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097,
	0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
	0x00A0, 0xFFFF, 0x00A2, 0x00A3, 0x00A4, 0x00A5, 0x00A6, 0x00A7,
	0x00A8, 0x00A9, 0x00D7, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x00AF,
	0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x00B4, 0x00B5, 0x00B6, 0x00B7,
	0x00B8, 0x00B9, 0x00F7, 0x00BB, 0x00BC, 0x00BD, 0x00BE, 0xFFFF,
	0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
	0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
	0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
	0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0x2017,
	0x05D0, 0x05D1, 0x05D2, 0x05D3, 0x05D4, 0x05D5, 0x05D6, 0x05D7,
	0x05D8, 0x05D9, 0x05DA, 0x05DB, 0x05DC, 0x05DD, 0x05DE, 0x05DF,
	0x05E0, 0x05E1, 0x05E2, 0x05E3, 0x05E4, 0x05E5, 0x05E6, 0x05E7,
	0x05E8, 0x05E9, 0x05EA, 0xFFFF, 0xFFFF, 0x200E, 0x200F, 0xFFFF
};
static const sxu16 aMbSbIso8859_9[128] = {
	0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087,
	0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
	0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097,
	0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
	0x00A0, 0x00A1, 0x00A2, 0x00A3, 0x00A4, 0x00A5, 0x00A6, 0x00A7,
	0x00A8, 0x00A9, 0x00AA, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x00AF,
	0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x00B4, 0x00B5, 0x00B6, 0x00B7,
	0x00B8, 0x00B9, 0x00BA, 0x00BB, 0x00BC, 0x00BD, 0x00BE, 0x00BF,
	0x00C0, 0x00C1, 0x00C2, 0x00C3, 0x00C4, 0x00C5, 0x00C6, 0x00C7,
	0x00C8, 0x00C9, 0x00CA, 0x00CB, 0x00CC, 0x00CD, 0x00CE, 0x00CF,
	0x011E, 0x00D1, 0x00D2, 0x00D3, 0x00D4, 0x00D5, 0x00D6, 0x00D7,
	0x00D8, 0x00D9, 0x00DA, 0x00DB, 0x00DC, 0x0130, 0x015E, 0x00DF,
	0x00E0, 0x00E1, 0x00E2, 0x00E3, 0x00E4, 0x00E5, 0x00E6, 0x00E7,
	0x00E8, 0x00E9, 0x00EA, 0x00EB, 0x00EC, 0x00ED, 0x00EE, 0x00EF,
	0x011F, 0x00F1, 0x00F2, 0x00F3, 0x00F4, 0x00F5, 0x00F6, 0x00F7,
	0x00F8, 0x00F9, 0x00FA, 0x00FB, 0x00FC, 0x0131, 0x015F, 0x00FF
};
static const sxu16 aMbSbIso8859_10[128] = {
	0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087,
	0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
	0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097,
	0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
	0x00A0, 0x0104, 0x0112, 0x0122, 0x012A, 0x0128, 0x0136, 0x00A7,
	0x013B, 0x0110, 0x0160, 0x0166, 0x017D, 0x00AD, 0x016A, 0x014A,
	0x00B0, 0x0105, 0x0113, 0x0123, 0x012B, 0x0129, 0x0137, 0x00B7,
	0x013C, 0x0111, 0x0161, 0x0167, 0x017E, 0x2015, 0x016B, 0x014B,
	0x0100, 0x00C1, 0x00C2, 0x00C3, 0x00C4, 0x00C5, 0x00C6, 0x012E,
	0x010C, 0x00C9, 0x0118, 0x00CB, 0x0116, 0x00CD, 0x00CE, 0x00CF,
	0x00D0, 0x0145, 0x014C, 0x00D3, 0x00D4, 0x00D5, 0x00D6, 0x0168,
	0x00D8, 0x0172, 0x00DA, 0x00DB, 0x00DC, 0x00DD, 0x00DE, 0x00DF,
	0x0101, 0x00E1, 0x00E2, 0x00E3, 0x00E4, 0x00E5, 0x00E6, 0x012F,
	0x010D, 0x00E9, 0x0119, 0x00EB, 0x0117, 0x00ED, 0x00EE, 0x00EF,
	0x00F0, 0x0146, 0x014D, 0x00F3, 0x00F4, 0x00F5, 0x00F6, 0x0169,
	0x00F8, 0x0173, 0x00FA, 0x00FB, 0x00FC, 0x00FD, 0x00FE, 0x0138
};
static const sxu16 aMbSbIso8859_13[128] = {
	0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087,
	0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
	0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097,
	0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
	0x00A0, 0x201D, 0x00A2, 0x00A3, 0x00A4, 0x201E, 0x00A6, 0x00A7,
	0x00D8, 0x00A9, 0x0156, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x00C6,
	0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x201C, 0x00B5, 0x00B6, 0x00B7,
	0x00F8, 0x00B9, 0x0157, 0x00BB, 0x00BC, 0x00BD, 0x00BE, 0x00E6,
	0x0104, 0x012E, 0x0100, 0x0106, 0x00C4, 0x00C5, 0x0118, 0x0112,
	0x010C, 0x00C9, 0x0179, 0x0116, 0x0122, 0x0136, 0x012A, 0x013B,
	0x0160, 0x0143, 0x0145, 0x00D3, 0x014C, 0x00D5, 0x00D6, 0x00D7,
	0x0172, 0x0141, 0x015A, 0x016A, 0x00DC, 0x017B, 0x017D, 0x00DF,
	0x0105, 0x012F, 0x0101, 0x0107, 0x00E4, 0x00E5, 0x0119, 0x0113,
	0x010D, 0x00E9, 0x017A, 0x0117, 0x0123, 0x0137, 0x012B, 0x013C,
	0x0161, 0x0144, 0x0146, 0x00F3, 0x014D, 0x00F5, 0x00F6, 0x00F7,
	0x0173, 0x0142, 0x015B, 0x016B, 0x00FC, 0x017C, 0x017E, 0x2019
};
static const sxu16 aMbSbIso8859_14[128] = {
	0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087,
	0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
	0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097,
	0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
	0x00A0, 0x1E02, 0x1E03, 0x00A3, 0x010A, 0x010B, 0x1E0A, 0x00A7,
	0x1E80, 0x00A9, 0x1E82, 0x1E0B, 0x1EF2, 0x00AD, 0x00AE, 0x0178,
	0x1E1E, 0x1E1F, 0x0120, 0x0121, 0x1E40, 0x1E41, 0x00B6, 0x1E56,
	0x1E81, 0x1E57, 0x1E83, 0x1E60, 0x1EF3, 0x1E84, 0x1E85, 0x1E61,
	0x00C0, 0x00C1, 0x00C2, 0x00C3, 0x00C4, 0x00C5, 0x00C6, 0x00C7,
	0x00C8, 0x00C9, 0x00CA, 0x00CB, 0x00CC, 0x00CD, 0x00CE, 0x00CF,
	0x0174, 0x00D1, 0x00D2, 0x00D3, 0x00D4, 0x00D5, 0x00D6, 0x1E6A,
	0x00D8, 0x00D9, 0x00DA, 0x00DB, 0x00DC, 0x00DD, 0x0176, 0x00DF,
	0x00E0, 0x00E1, 0x00E2, 0x00E3, 0x00E4, 0x00E5, 0x00E6, 0x00E7,
	0x00E8, 0x00E9, 0x00EA, 0x00EB, 0x00EC, 0x00ED, 0x00EE, 0x00EF,
	0x0175, 0x00F1, 0x00F2, 0x00F3, 0x00F4, 0x00F5, 0x00F6, 0x1E6B,
	0x00F8, 0x00F9, 0x00FA, 0x00FB, 0x00FC, 0x00FD, 0x0177, 0x00FF
};
static const sxu16 aMbSbIso8859_15[128] = {
	0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087,
	0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
	0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097,
	0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
	0x00A0, 0x00A1, 0x00A2, 0x00A3, 0x20AC, 0x00A5, 0x0160, 0x00A7,
	0x0161, 0x00A9, 0x00AA, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x00AF,
	0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x017D, 0x00B5, 0x00B6, 0x00B7,
	0x017E, 0x00B9, 0x00BA, 0x00BB, 0x0152, 0x0153, 0x0178, 0x00BF,
	0x00C0, 0x00C1, 0x00C2, 0x00C3, 0x00C4, 0x00C5, 0x00C6, 0x00C7,
	0x00C8, 0x00C9, 0x00CA, 0x00CB, 0x00CC, 0x00CD, 0x00CE, 0x00CF,
	0x00D0, 0x00D1, 0x00D2, 0x00D3, 0x00D4, 0x00D5, 0x00D6, 0x00D7,
	0x00D8, 0x00D9, 0x00DA, 0x00DB, 0x00DC, 0x00DD, 0x00DE, 0x00DF,
	0x00E0, 0x00E1, 0x00E2, 0x00E3, 0x00E4, 0x00E5, 0x00E6, 0x00E7,
	0x00E8, 0x00E9, 0x00EA, 0x00EB, 0x00EC, 0x00ED, 0x00EE, 0x00EF,
	0x00F0, 0x00F1, 0x00F2, 0x00F3, 0x00F4, 0x00F5, 0x00F6, 0x00F7,
	0x00F8, 0x00F9, 0x00FA, 0x00FB, 0x00FC, 0x00FD, 0x00FE, 0x00FF
};
static const sxu16 aMbSbIso8859_16[128] = {
	0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087,
	0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
	0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097,
	0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
	0x00A0, 0x0104, 0x0105, 0x0141, 0x20AC, 0x201E, 0x0160, 0x00A7,
	0x0161, 0x00A9, 0x0218, 0x00AB, 0x0179, 0x00AD, 0x017A, 0x017B,
	0x00B0, 0x00B1, 0x010C, 0x0142, 0x017D, 0x201D, 0x00B6, 0x00B7,
	0x017E, 0x010D, 0x0219, 0x00BB, 0x0152, 0x0153, 0x0178, 0x017C,
	0x00C0, 0x00C1, 0x00C2, 0x0102, 0x00C4, 0x0106, 0x00C6, 0x00C7,
	0x00C8, 0x00C9, 0x00CA, 0x00CB, 0x00CC, 0x00CD, 0x00CE, 0x00CF,
	0x0110, 0x0143, 0x00D2, 0x00D3, 0x00D4, 0x0150, 0x00D6, 0x015A,
	0x0170, 0x00D9, 0x00DA, 0x00DB, 0x00DC, 0x0118, 0x021A, 0x00DF,
	0x00E0, 0x00E1, 0x00E2, 0x0103, 0x00E4, 0x0107, 0x00E6, 0x00E7,
	0x00E8, 0x00E9, 0x00EA, 0x00EB, 0x00EC, 0x00ED, 0x00EE, 0x00EF,
	0x0111, 0x0144, 0x00F2, 0x00F3, 0x00F4, 0x0151, 0x00F6, 0x015B,
	0x0171, 0x00F9, 0x00FA, 0x00FB, 0x00FC, 0x0119, 0x021B, 0x00FF
};
static const sxu16 aMbSbWin1251[128] = {
	0x0402, 0x0403, 0x201A, 0x0453, 0x201E, 0x2026, 0x2020, 0x2021,
	0x20AC, 0x2030, 0x0409, 0x2039, 0x040A, 0x040C, 0x040B, 0x040F,
	0x0452, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
	0xFFFF, 0x2122, 0x0459, 0x203A, 0x045A, 0x045C, 0x045B, 0x045F,
	0x00A0, 0x040E, 0x045E, 0x0408, 0x00A4, 0x0490, 0x00A6, 0x00A7,
	0x0401, 0x00A9, 0x0404, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x0407,
	0x00B0, 0x00B1, 0x0406, 0x0456, 0x0491, 0x00B5, 0x00B6, 0x00B7,
	0x0451, 0x2116, 0x0454, 0x00BB, 0x0458, 0x0405, 0x0455, 0x0457,
	0x0410, 0x0411, 0x0412, 0x0413, 0x0414, 0x0415, 0x0416, 0x0417,
	0x0418, 0x0419, 0x041A, 0x041B, 0x041C, 0x041D, 0x041E, 0x041F,
	0x0420, 0x0421, 0x0422, 0x0423, 0x0424, 0x0425, 0x0426, 0x0427,
	0x0428, 0x0429, 0x042A, 0x042B, 0x042C, 0x042D, 0x042E, 0x042F,
	0x0430, 0x0431, 0x0432, 0x0433, 0x0434, 0x0435, 0x0436, 0x0437,
	0x0438, 0x0439, 0x043A, 0x043B, 0x043C, 0x043D, 0x043E, 0x043F,
	0x0440, 0x0441, 0x0442, 0x0443, 0x0444, 0x0445, 0x0446, 0x0447,
	0x0448, 0x0449, 0x044A, 0x044B, 0x044C, 0x044D, 0x044E, 0x044F
};
static const sxu16 aMbSbCP866[128] = {
	0x0410, 0x0411, 0x0412, 0x0413, 0x0414, 0x0415, 0x0416, 0x0417,
	0x0418, 0x0419, 0x041A, 0x041B, 0x041C, 0x041D, 0x041E, 0x041F,
	0x0420, 0x0421, 0x0422, 0x0423, 0x0424, 0x0425, 0x0426, 0x0427,
	0x0428, 0x0429, 0x042A, 0x042B, 0x042C, 0x042D, 0x042E, 0x042F,
	0x0430, 0x0431, 0x0432, 0x0433, 0x0434, 0x0435, 0x0436, 0x0437,
	0x0438, 0x0439, 0x043A, 0x043B, 0x043C, 0x043D, 0x043E, 0x043F,
	0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556,
	0x2555, 0x2563, 0x2551, 0x2557, 0x255D, 0x255C, 0x255B, 0x2510,
	0x2514, 0x2534, 0x252C, 0x251C, 0x2500, 0x253C, 0x255E, 0x255F,
	0x255A, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256C, 0x2567,
	0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256B,
	0x256A, 0x2518, 0x250C, 0x2588, 0x2584, 0x258C, 0x2590, 0x2580,
	0x0440, 0x0441, 0x0442, 0x0443, 0x0444, 0x0445, 0x0446, 0x0447,
	0x0448, 0x0449, 0x044A, 0x044B, 0x044C, 0x044D, 0x044E, 0x044F,
	0x0401, 0x0451, 0x0404, 0x0454, 0x0407, 0x0457, 0x040E, 0x045E,
	0x00B0, 0x2219, 0x00B7, 0x221A, 0x2116, 0x00A4, 0x25A0, 0x00A0
};
static const sxu16 aMbSbKoi8R[128] = {
	0x2500, 0x2502, 0x250C, 0x2510, 0x2514, 0x2518, 0x251C, 0x2524,
	0x252C, 0x2534, 0x253C, 0x2580, 0x2584, 0x2588, 0x258C, 0x2590,
	0x2591, 0x2592, 0x2593, 0x2320, 0x25A0, 0x2219, 0x221A, 0x2248,
	0x2264, 0x2265, 0x00A0, 0x2321, 0x00B0, 0x00B2, 0x00B7, 0x00F7,
	0x2550, 0x2551, 0x2552, 0x0451, 0x2553, 0x2554, 0x2555, 0x2556,
	0x2557, 0x2558, 0x2559, 0x255A, 0x255B, 0x255C, 0x255D, 0x255E,
	0x255F, 0x2560, 0x2561, 0x0401, 0x2562, 0x2563, 0x2564, 0x2565,
	0x2566, 0x2567, 0x2568, 0x2569, 0x256A, 0x256B, 0x256C, 0x00A9,
	0x044E, 0x0430, 0x0431, 0x0446, 0x0434, 0x0435, 0x0444, 0x0433,
	0x0445, 0x0438, 0x0439, 0x043A, 0x043B, 0x043C, 0x043D, 0x043E,
	0x043F, 0x044F, 0x0440, 0x0441, 0x0442, 0x0443, 0x0436, 0x0432,
	0x044C, 0x044B, 0x0437, 0x0448, 0x044D, 0x0449, 0x0447, 0x044A,
	0x042E, 0x0410, 0x0411, 0x0426, 0x0414, 0x0415, 0x0424, 0x0413,
	0x0425, 0x0418, 0x0419, 0x041A, 0x041B, 0x041C, 0x041D, 0x041E,
	0x041F, 0x042F, 0x0420, 0x0421, 0x0422, 0x0423, 0x0416, 0x0412,
	0x042C, 0x042B, 0x0417, 0x0428, 0x042D, 0x0429, 0x0427, 0x042A
};
static const sxu16 aMbSbKoi8U[128] = {
	0x2500, 0x2502, 0x250C, 0x2510, 0x2514, 0x2518, 0x251C, 0x2524,
	0x252C, 0x2534, 0x253C, 0x2580, 0x2584, 0x2588, 0x258C, 0x2590,
	0x2591, 0x2592, 0x2593, 0x2320, 0x25A0, 0x2219, 0x221A, 0x2248,
	0x2264, 0x2265, 0x00A0, 0x2321, 0x00B0, 0x00B2, 0x00B7, 0x00F7,
	0x2550, 0x2551, 0x2552, 0x0451, 0x0454, 0x2554, 0x0456, 0x0457,
	0x2557, 0x2558, 0x2559, 0x255A, 0x255B, 0x0491, 0x255D, 0x255E,
	0x255F, 0x2560, 0x2561, 0x0401, 0x0404, 0x2563, 0x0406, 0x0407,
	0x2566, 0x2567, 0x2568, 0x2569, 0x256A, 0x0490, 0x256C, 0x00A9,
	0x044E, 0x0430, 0x0431, 0x0446, 0x0434, 0x0435, 0x0444, 0x0433,
	0x0445, 0x0438, 0x0439, 0x043A, 0x043B, 0x043C, 0x043D, 0x043E,
	0x043F, 0x044F, 0x0440, 0x0441, 0x0442, 0x0443, 0x0436, 0x0432,
	0x044C, 0x044B, 0x0437, 0x0448, 0x044D, 0x0449, 0x0447, 0x044A,
	0x042E, 0x0410, 0x0411, 0x0426, 0x0414, 0x0415, 0x0424, 0x0413,
	0x0425, 0x0418, 0x0419, 0x041A, 0x041B, 0x041C, 0x041D, 0x041E,
	0x041F, 0x042F, 0x0420, 0x0421, 0x0422, 0x0423, 0x0416, 0x0412,
	0x042C, 0x042B, 0x0417, 0x0428, 0x042D, 0x0429, 0x0427, 0x042A
};
static const sxu16 aMbSbArmscii8[128] = {
	0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087,
	0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
	0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097,
	0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
	0x00A0, 0xFFFF, 0x0587, 0x0589, 0x0029, 0x0028, 0x00BB, 0x00AB,
	0x2014, 0x002E, 0x055D, 0x002C, 0x002D, 0x058A, 0x2026, 0x055C,
	0x055B, 0x055E, 0x0531, 0x0561, 0x0532, 0x0562, 0x0533, 0x0563,
	0x0534, 0x0564, 0x0535, 0x0565, 0x0536, 0x0566, 0x0537, 0x0567,
	0x0538, 0x0568, 0x0539, 0x0569, 0x053A, 0x056A, 0x053B, 0x056B,
	0x053C, 0x056C, 0x053D, 0x056D, 0x053E, 0x056E, 0x053F, 0x056F,
	0x0540, 0x0570, 0x0541, 0x0571, 0x0542, 0x0572, 0x0543, 0x0573,
	0x0544, 0x0574, 0x0545, 0x0575, 0x0546, 0x0576, 0x0547, 0x0577,
	0x0548, 0x0578, 0x0549, 0x0579, 0x054A, 0x057A, 0x054B, 0x057B,
	0x054C, 0x057C, 0x054D, 0x057D, 0x054E, 0x057E, 0x054F, 0x057F,
	0x0550, 0x0580, 0x0551, 0x0581, 0x0552, 0x0582, 0x0553, 0x0583,
	0x0554, 0x0584, 0x0555, 0x0585, 0x0556, 0x0586, 0x055A, 0xFFFF
};
static const sxu16 aMbSbCP850[128] = {
	0x00C7, 0x00FC, 0x00E9, 0x00E2, 0x00E4, 0x00E0, 0x00E5, 0x00E7,
	0x00EA, 0x00EB, 0x00E8, 0x00EF, 0x00EE, 0x00EC, 0x00C4, 0x00C5,
	0x00C9, 0x00E6, 0x00C6, 0x00F4, 0x00F6, 0x00F2, 0x00FB, 0x00F9,
	0x00FF, 0x00D6, 0x00DC, 0x00F8, 0x00A3, 0x00D8, 0x00D7, 0x0192,
	0x00E1, 0x00ED, 0x00F3, 0x00FA, 0x00F1, 0x00D1, 0x00AA, 0x00BA,
	0x00BF, 0x00AE, 0x00AC, 0x00BD, 0x00BC, 0x00A1, 0x00AB, 0x00BB,
	0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x00C1, 0x00C2, 0x00C0,
	0x00A9, 0x2563, 0x2551, 0x2557, 0x255D, 0x00A2, 0x00A5, 0x2510,
	0x2514, 0x2534, 0x252C, 0x251C, 0x2500, 0x253C, 0x00E3, 0x00C3,
	0x255A, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256C, 0x00A4,
	0x00F0, 0x00D0, 0x00CA, 0x00CB, 0x00C8, 0x0131, 0x00CD, 0x00CE,
	0x00CF, 0x2518, 0x250C, 0x2588, 0x2584, 0x00A6, 0x00CC, 0x2580,
	0x00D3, 0x00DF, 0x00D4, 0x00D2, 0x00F5, 0x00D5, 0x00B5, 0x00FE,
	0x00DE, 0x00DA, 0x00DB, 0x00D9, 0x00FD, 0x00DD, 0x00AF, 0x00B4,
	0x00AD, 0x00B1, 0x2017, 0x00BE, 0x00B6, 0x00A7, 0x00F7, 0x00B8,
	0x00B0, 0x00A8, 0x00B7, 0x00B9, 0x00B3, 0x00B2, 0x25A0, 0x00A0
};
static const sxu16 *const aMbSbTable[MB_ENC_SB_LAST - MB_ENC_SB_FIRST + 1] = {
	aMbSbWin1254, aMbSbIso8859_2, aMbSbIso8859_3, aMbSbIso8859_4, aMbSbIso8859_5, aMbSbIso8859_6, aMbSbIso8859_7, aMbSbIso8859_8, aMbSbIso8859_9, aMbSbIso8859_10, aMbSbIso8859_13, aMbSbIso8859_14, aMbSbIso8859_15, aMbSbIso8859_16, aMbSbWin1251, aMbSbCP866, aMbSbKoi8R, aMbSbKoi8U, aMbSbArmscii8, aMbSbCP850
};
/* A table page's byte as a code point, MB_BAD_CODE for an undefined one. */
static sxu32 MbSbDecode(int iEnc,unsigned char c)
{
	sxu16 u;
	if( c < 0x80 ){
		return (sxu32)c;
	}
	u = aMbSbTable[iEnc - MB_ENC_SB_FIRST][c - 0x80];
	return u == 0xFFFF ? 0xFFFFFFFFu /* MB_BAD_CODE, defined below */ : (sxu32)u;
}
/* ...and back: the byte, or -1 when the page has none for the code point. */
static int MbSbEncode(int iEnc,sxu32 cp)
{
	const sxu16 *aTab = aMbSbTable[iEnc - MB_ENC_SB_FIRST];
	int i;
	if( cp >= 0xFFFF ){
		/* 0xFFFF is also the table's mark for an undefined byte, so U+FFFF
		 * itself would "find" the page's last gap */
		return -1;
	}
	/* the high half first, even for ASCII: ArmSCII-8 duplicates five
	 * punctuation marks up there, and php writes those bytes */
	for( i = 127 ; i >= 0 ; i-- ){
		if( aTab[i] == (sxu16)cp ){
			return 0x80 + i;
		}
	}
	return cp < 0x80 ? (int)cp : -1;
}
#define MB_ENC_ISO8859_9 (MB_ENC_SB_FIRST + 8)
/* Turkish casing, iMode as MbMapOne's (0 lower, 1 upper, 2 title, 3 fold):
 * i -> U+0130 and U+0131 -> I going up, I -> U+0131 and U+0130 -> i going down.
 * Any other code point comes back as it was. */
static sxu32 MbTurkishCase(sxu32 cp,int iMode)
{
	if( iMode == 1 || iMode == 2 ){
		return cp == 'i' ? 0x0130 : (cp == 0x0131 ? 'I' : cp);
	}
	return cp == 'I' ? 0x0131 : (cp == 0x0130 ? 'i' : cp);
}
/* The code an error character carries. Not a code point (php's own marker is
 * not one either), so it compares equal to another error character and to
 * nothing else — a literal '?' in the haystack is NOT a match for an
 * undecodable needle, which is what folding through '?' used to make it. */
#define MB_BAD_CODE  0xFFFFFFFFu
/*
 * The code pages as glibc's iconv(3) converts them. Swept against the oracle's
 * iconv byte by byte and code point by code point: every byte both libraries
 * define is the same character in both, and they differ in exactly two ways.
 * A byte the page leaves undefined is REFUSED (MB_BAD_CODE), where mbstring
 * reads it as its error character -- for Windows-1252 that includes the five
 * bytes mbstring reads as their own C1 control. And a code point two bytes
 * share, ArmSCII-8's five doubled punctuation marks, is written as its ASCII
 * byte, where mbstring writes the high one.
 */
PH7_PRIVATE sxu32 PH7_MbPageDecode(int iPage,unsigned char c)
{
	if( c < 0x80 ){
		return (sxu32)c;
	}
	if( iPage == PH7_MB_PAGE_CP1252 ){
		if( c >= 0xA0 ){
			return (sxu32)c;
		}
		return aMbCp1252[c - 0x80] ? aMbCp1252[c - 0x80] : MB_BAD_CODE;
	}
	return MbSbDecode(MB_ENC_SB_FIRST + iPage,c);
}
PH7_PRIVATE int PH7_MbPageEncode(int iPage,sxu32 cp)
{
	int i;
	if( cp < 0x80 ){
		return (int)cp;
	}
	if( iPage != PH7_MB_PAGE_CP1252 ){
		return MbSbEncode(MB_ENC_SB_FIRST + iPage,cp);
	}
	if( cp >= 0xA0 && cp <= 0xFF ){
		return (int)cp;
	}
	for( i = 0 ; i < 32 ; i++ ){
		if( aMbCp1252[i] == cp ){
			return 0x80 + i;
		}
	}
	return -1;
}
#ifdef PH7_ENABLE_JIS
/*
 *   EUC-JP   ASCII, JIS X 0201's katakana behind a 0x8E shift, and JIS X 0208 as
 *            a 0xA1..0xFE pair whose two bytes are the row and the cell with the
 *            high bit set. php's third code set -- JIS X 0212, behind 0x8F -- has
 *            no table here, so those three-byte sequences are error characters;
 *            everything else round-trips.
 *   SJIS     the same two code sets packed differently: the katakana are BARE
 *            bytes 0xA1..0xDF, and JIS X 0208 is a 0x81..0x9F/0xE0..0xEF lead
 *            with a 0x40..0xFC trail that carries two rows per lead. Its ASCII
 *            half is ASCII -- 0x5C is the backslash and 0x7E the tilde, not JIS
 *            X 0201 Roman's yen sign and overline (php's SJIS-mac is the one
 *            that moves them, and is not modelled).
 *
 * Both are STATELESS, which is what separates them from ISO-2022-JP: every
 * character carries its own code set in its own bytes, so a decode never has to
 * remember what came before it.
 */
#define MB_ENC_EUCJP   4
#define MB_ENC_SJIS    5
/* Does iEnc spend more than one byte on some character? The one-byte encodings
 * answer every length question by counting bytes; these two have to walk. */
/*
 *   EUC-KR   KS X 1001 as a 0xA1..0xFE pair, and
 *   UHC      (CP949) its superset: the same cells, plus lead 0x81..0xFE with
 *            trail 0x41..0xFE beyond them. Both cut from php's mbstring by
 *            build-aux/gen_mb_kr.php; a lead owns its trail as the JIS pair's
 *            does, except the runs where php errs on the lead alone and reads
 *            the trail again (aMbKr*Alone).
 */
#define MB_ENC_EUCKR   40
#define MB_ENC_UHC     41
#define MbEncIsKr(e)    ((e) == MB_ENC_EUCKR || (e) == MB_ENC_UHC)
/*
 *   EUC-CN   GB 2312 as a high-bit pair (builtin_jis's GB table). php's leads are
 *            the rows GB 2312 assigns -- 0xA1..0xA9 and 0xB0..0xF7 -- and each
 *            takes the byte after it whatever that is; every other byte above
 *            ASCII is an error alone.
 */
#define MB_ENC_EUCCN   42
/*
 *   CP936    glibc's GBK table (builtin_jis), 0x80 the euro and 0xFF U+F8F5, and
 *            every cell GBK leaves unassigned a private-use code point. A lead
 *            0x81..0xFE takes the byte after it whatever that is.
 */
#define MB_ENC_CP936   43
/*
 *   GB18030-2022  glibc's GB18030 (builtin_jis), and
 *   GB18030       the same with the 2000 standard's readings of the 19
 *                 characters the 2005 one moved: a vertical form, U+1E3F or a
 *                 CJK ideograph trades places with the private-use code point
 *                 its cell had. A lead before a digit makes a four-byte
 *                 sequence; every refusal eats what it has read.
 */
#define MB_ENC_GB18030      44
#define MB_ENC_GB18030_2022 45
#define MbEncIsGb18030(e) ((e) == MB_ENC_GB18030 || (e) == MB_ENC_GB18030_2022)
/*
 *   BIG-5    php's ETEN table (builtin_mb_big5.h's runs over glibc's BIG5): leads
 *            0xA1..0xF9, a bad trail or an empty cell an error two bytes long --
 *            one after 0xC8 -- and a lead that ends the string an error alone;
 *   CP950    the same table with the private-use area in the leads around it and
 *            Microsoft's readings of a few cells; leads 0x81..0xFE.
 */
#define MB_ENC_BIG5    46
#define MB_ENC_CP950   47
#define MbEncIsBig5(e)  ((e) == MB_ENC_BIG5 || (e) == MB_ENC_CP950)
/*
 *   CP932    Microsoft's Shift_JIS, read as glibc's CP932 reads it (builtin_jis),
 *            and
 *   SJIS-win the same, but for four characters it writes into fullwidth
 *            cells. A lead takes the byte after it whatever it is -- only after
 *            0x80, 0xA0 or 0xFD..0xFF does an empty cell give the trail back.
 */
#define MB_ENC_CP932   52
#define MB_ENC_SJISWIN 53
#define MbEncIsCp932(e) ((e) == MB_ENC_CP932 || (e) == MB_ENC_SJISWIN)
/*
 *   eucJP-win  glibc's EUC-JP-MS (builtin_jis) but for the C1 controls, which
 *              are errors both ways, and
 *   CP51932    the EUC form of CP932: JIS X 0208, NEC's row 13 and NEC's copy
 *              of the IBM extensions, no JIS X 0212 and no private use.
 *              A lead with a byte after it takes it; 0x8F takes two.
 */
#define MB_ENC_EUCJPWIN 54
#define MB_ENC_CP51932  55
#define MbEncIsEucWin(e) ((e) == MB_ENC_EUCJPWIN || (e) == MB_ENC_CP51932)
/*
 *   EUC-TW   the older CNS 11643 (builtin_mb_euctw.h): plane 1 as a bare pair,
 *            planes 1, 2 and 14 behind 0x8E 0xA1 / 0xA2 / 0xAE. An error ends
 *            what it read; it measures by EUC-CN's lead table, so a four-byte
 *            plane character is three of its "characters" there.
 */
#define MB_ENC_EUCTW    60
/*
 *   EUC-JP-2004 and SJIS-2004  JIS X 0213 (builtin_mb_jis2004.h): a cell reads
 *            one character or two (a kana or IPA letter and a combining mark),
 *            some past the BMP; the pair is written back as its cell when the
 *            mark follows. Their lengths are lead-byte counts, as php's are,
 *            and every function that decodes reaches them whole (MbJ2004Decode
 *            through the stateful door) so a cell's second character is seen.
 */
#define MB_ENC_EUCJP2004 61
#define MB_ENC_SJIS2004  62
/*
 *   ISO-2022-JP-2004  the same cells behind escapes: `ESC $ ( Q` plane 1,
 *            `ESC $ ( P` plane 2, and `ESC $ B` JIS X 0208 on input only; no
 *            halfwidth katakana. A shifted encoding whose writer holds a base
 *            for the mark that may follow it.
 */
#define MB_ENC_ISO2022JP2004 63
/*
 *   SJIS-mac  MacJapanese (builtin_mb_sjismac.h): Shift_JIS leads 0x81..0x9F and
 *            0xE0..0xED, 0x80 the backslash, 0xFD..0xFF (C), TM and an ellipsis;
 *            a cell reads up to five characters (Apple's private-use transcoding
 *            hints and suffixes), written back by php's sequence matcher.
 */
#define MB_ENC_SJISMAC 64
/*
 *   SJIS-Mobile#DOCOMO, #KDDI and #SOFTBANK  CP932 with each carrier's emoji
 *            (builtin_mb_mobile.h, as differences from CP932): a keycap cell
 *            reads a digit or '#' and U+20E3, a KDDI or SOFTBANK flag cell two
 *            regional indicators; SOFTBANK also reads `ESC $ E/F/G/O/P/Q`, a run
 *            of one-byte emoji, then SI. The writer looks ahead for the second
 *            character, and writes its error markers back through itself.
 */
#define MB_ENC_SJISDOCOMO 65
#define MB_ENC_SJISKDDI   66
#define MB_ENC_SJISSB     67
#define MbEncIsMobSjis(e) ((e) >= MB_ENC_SJISDOCOMO && (e) <= MB_ENC_SJISSB)
/*
 *   UTF-8-Mobile#DOCOMO, #KDDI-A, #KDDI-B and #SOFTBANK  UTF-8 with each carrier's
 *            private-use emoji (builtin_mb_utf8_mobile.h): read as Unicode emoji
 *            (a keycap or flag as two characters), written back; the writer's
 *            look-ahead stays inside php's 128-character chunk, and a surrogate
 *            from UCS-4 goes out as its three bytes.
 */
#define MB_ENC_U8MDOCOMO 68
#define MB_ENC_U8MKDDIA  69
#define MB_ENC_U8MKDDIB  70
#define MB_ENC_U8MSB     71
#define MbEncIsU8m(e)   ((e) >= MB_ENC_U8MDOCOMO && (e) <= MB_ENC_U8MSB)
#define MbEncIsMob(e)   (MbEncIsMobSjis(e) || MbEncIsU8m(e))
/*
 *   ISO-2022-JP-MOBILE#KDDI  JIS X 0208 behind `ESC $ B`, `ESC $ @` or
 *            `ESC $ ( B/@`, katakana behind `ESC ( I` (and 8-bit in ASCII), with
 *            KDDI's emoji in the rows past 84 (builtin_mb_kddi_jis.h, as
 *            differences from CP932): a keycap or flag reads two characters and
 *            is written back from them inside php's 128-character chunk. A
 *            shifted encoding.
 */
#define MB_ENC_ISO2022JPKDDI 72
#ifdef PH7_ENABLE_JIS
#define MbEncIsJ2004(e) ((e) == MB_ENC_EUCJP2004 || (e) == MB_ENC_SJIS2004)
#define MbEncIsCell(e)  (MbEncIsJ2004(e) || (e) == MB_ENC_SJISMAC || MbEncIsMob(e))   /* a cell may read 2+ characters */
#else
#define MbEncIsJ2004(e) 0
#define MbEncIsCell(e)  0
#endif
#include "builtin_mb_kr.h"
#define MbEncIsWide(e)  ((e) == MB_ENC_EUCJP || (e) == MB_ENC_SJIS || MbEncIsKr(e) || (e) == MB_ENC_EUCCN || (e) == MB_ENC_CP936 || MbEncIsGb18030(e) || MbEncIsBig5(e) || MbEncIsCp932(e) || MbEncIsEucWin(e) || (e) == MB_ENC_EUCTW || MbEncIsCell(e))
/*
 * UCS-2, php's fixed-width 16-bit encoding: every character is one code unit,
 * so a length is the byte count halved and an offset doubles -- php never
 * decodes to answer either -- and every unit is a character, a lone surrogate
 * included (it passes straight through to UTF-8 as its own three bytes). A
 * trailing odd byte is the one error character; a code point above U+FFFF has
 * no unit and is substituted on the way in. Only the plain `UCS-2` name reads a
 * leading byte-order mark, and only when a whole string is converted: it is
 * consumed and, as FF FE, turns the rest little-endian. Not stateless the way
 * the JIS pair is, so its BOM rule lives where a conversion starts.
 */
#define MB_ENC_UCS2BE  6
#define MB_ENC_UCS2LE  7
#define MB_ENC_UCS2    8
#define MbEncIsUcs2(e)  ((e) >= MB_ENC_UCS2BE && (e) <= MB_ENC_UCS2)
/*
 * The four-byte pair, each in the same three spellings. UCS-4 is php's 32-bit
 * code unit as it stands: every value is a character -- a surrogate, a value past
 * U+10FFFF, 0x80000000 -- except 0xFFFFFFFF, which is php's own error marker
 * (MB_BAD_CODE is that value too). UTF-32 is the strict one: a surrogate or a
 * value past U+10FFFF is an error character. Writing, UTF-32 holds what UTF-8
 * does plus the surrogates, and UCS-4 holds everything. A trailing partial unit
 * is one error character, and only the plain names read a byte-order mark.
 */
#define MB_ENC_UCS4BE   9
#define MB_ENC_UCS4LE  10
#define MB_ENC_UCS4    11
#define MB_ENC_UTF32BE 12
#define MB_ENC_UTF32LE 13
#define MB_ENC_UTF32   14
#define MbEncIs32(e)    ((e) >= MB_ENC_UCS4BE && (e) <= MB_ENC_UTF32)
#define MbEncIsUtf32(e) ((e) >= MB_ENC_UTF32BE && (e) <= MB_ENC_UTF32)
/*
 * UTF-16, in the same three spellings: a unit, or a high surrogate followed by
 * a low one. A surrogate out of a pair -- alone, reversed, or at the end -- is
 * an error character of one unit, and an odd byte at the end is one more.
 * Writing, a code point past U+FFFF becomes its pair, and a lone surrogate (a
 * UCS-2 or UCS-4 one) is written as the unit it is. Not fixed width: php
 * decodes to count and to slice, so even mb_strlen() reads the plain name's
 * byte-order mark, and a slice is decoded and written back (an error comes out
 * as the substitute, the plain name big-endian).
 */
#define MB_ENC_UTF16BE 15
#define MB_ENC_UTF16LE 16
#define MB_ENC_UTF16   17
#define MbEncIsUtf16(e) ((e) >= MB_ENC_UTF16BE && (e) <= MB_ENC_UTF16)
/*
 * UTF-7 (RFC 2152) and IMAP's modified UTF-7 (RFC 3501): a shift character opens
 * a base64 run of UTF-16 units, so the pair is STATEFUL and nothing decodes it a
 * character at a time. A whole string is decoded into a code sink (MbUtf7Decode)
 * and written from a code sequence (MbUtf7Put); conversion, mb_check_encoding()
 * and mb_strlen() speak it natively, and every other function reaches it through
 * the UTF-8 pivot (MbUtf7Pivot).
 */
#define MB_ENC_UTF7      18
#define MB_ENC_UTF7IMAP  19
#define MbEncIsUtf7(e)  ((e) == MB_ENC_UTF7 || (e) == MB_ENC_UTF7IMAP)
/*
 * ISO-2022-JP and php's JIS: escape sequences shift between ASCII, JIS X 0201's
 * Roman and katakana halves and JIS X 0208/0212 pairs, so they are stateful as
 * UTF-7 is and reached the same ways -- decoded whole (MbJis2022Decode), written
 * through a shift-keeping writer (MbJis2022Put), every other function through
 * the UTF-8 pivot. JIS also writes katakana (ESC ( I), JIS X 0212 and the
 * overline; ISO-2022-JP refuses them. Both read the same bytes.
 */
#define MB_ENC_JIS        48
#define MB_ENC_ISO2022JP  49
/*
 * ISO-2022-KR and HZ shift too: Shift Out/In between ASCII and KS X 1001 after
 * a once-per-text `ESC $ ) C`, and `~{` / `~}` around GB 2312 pairs (`~~` a
 * tilde, `~` before a newline a continuation). They share ISO-2022-JP's
 * writer, decoder door and pivot (MbEncIsShifted).
 */
#define MB_ENC_ISO2022KR  50
#define MB_ENC_HZ         51
/* ISO-2022-JP-MS: CP51932's JIS X 0208 (NEC's row 13 and NEC's copy of the IBM
 * extensions with it), katakana, and the private-use area behind `ESC $ ( ?`. */
#define MB_ENC_ISO2022JPMS 56
/* CP50220, CP50221 and CP50222: Microsoft's ISO-2022 CP932 -- JIS X 0208 with
 * NEC's row 13, both copies of the IBM extensions and the private-use rows
 * past row 94 (leads up to 0x97), but none of CP932's fullwidth readings.
 * CP50221 writes katakana behind `ESC ( I`, CP50222 behind Shift Out, and
 * CP50220 turns them into fullwidth katakana first. */
#define MB_ENC_CP50220 57
#define MB_ENC_CP50221 58
#define MB_ENC_CP50222 59
#define MbEncIsCp5022x(e) ((e) >= MB_ENC_CP50220 && (e) <= MB_ENC_CP50222)
#ifdef PH7_ENABLE_JIS
#define MbEncIsJis2022(e) ((e) == MB_ENC_JIS || (e) == MB_ENC_ISO2022JP)
#define MbEncIsShifted(e) (MbEncIsJis2022(e) || (e) == MB_ENC_ISO2022KR || (e) == MB_ENC_HZ || (e) == MB_ENC_ISO2022JPMS || MbEncIsCp5022x(e) || (e) == MB_ENC_ISO2022JP2004 || (e) == MB_ENC_ISO2022JPKDDI)
#else
#define MbEncIsJis2022(e) 0
#define MbEncIsShifted(e) 0
#endif
#define MbEncIsStateful(e) (MbEncIsUtf7(e) || MbEncIsShifted(e))
/* The little-endian spellings; the plain names read big-endian until a BOM says
 * otherwise (MbBomStart). */
#define MbEncIsLittle(e) ((e) == MB_ENC_UCS2LE || (e) == MB_ENC_UCS4LE || (e) == MB_ENC_UTF32LE \
	|| (e) == MB_ENC_UTF16LE)
/* The three names that read a leading byte-order mark. php consumes it wherever
 * it decodes a WHOLE string -- a conversion, a case mapping, a scrub, a check, a
 * width, a search's positions -- and writes the plain name big-endian, with no
 * mark; its fixed-width slicers (mb_strlen, mb_substr, mb_str_split, mb_strcut)
 * never decode, so there the mark is a unit like any other. */
#define MbEncReadsBom(e) ((e) == MB_ENC_UCS2 || (e) == MB_ENC_UCS4 || (e) == MB_ENC_UTF32 \
	|| (e) == MB_ENC_UTF16)
static sxu32 MbBomStart(const unsigned char *z,sxu32 n,int *piEnc);
typedef void (*MbCodeSink)(void *pArg,sxu32 cp);
typedef struct mb_utf7_out mb_utf7_out;
struct mb_utf7_out {   /* the UTF-7 writer's run in progress */
	SyBlob *pOut;
	int bImap;
	int bRun;
	sxu32 uBuf;
	sxu32 nBits;
};
static void MbUtf7Put(mb_utf7_out *p,sxu32 cp);
static void MbUtf7Close(mb_utf7_out *p,int cNext);
static void MbUtf7Decode(const unsigned char *z,sxu32 n,int bImap,MbCodeSink xSink,void *pArg);
static void MbStatefulDecode(const unsigned char *z,sxu32 n,int iEnc,MbCodeSink xSink,void *pArg);
static int MbJis2022Cell(sxu32 cp,int iEnc,unsigned char *zOut);
static int MbJis2022Valid(const unsigned char *z,sxu32 n,int iEnc);
static sxu32 MbCp50220Fold(SyBlob *pW);
#ifdef PH7_ENABLE_JIS
static void MbJ2004Write(ph7_context *pCtx,SyBlob *pOut,const sxu32 *aCp,sxu32 n,int idTo);
static void MbMacWrite(ph7_context *pCtx,SyBlob *pOut,const sxu32 *aCp,sxu32 n);
static void MbKjWrite(ph7_context *pCtx,SyBlob *pOut,const sxu32 *aCp,sxu32 n);
static void MbMobWrite(ph7_context *pCtx,SyBlob *pOut,const sxu32 *aCp,sxu32 n,int iEnc);
typedef struct mb_mob_out mb_mob_out;
static void MbMobEncode(mb_mob_out *o,const sxu32 *in,sxu32 len,int bEnd,int *piState);
static void MbMacEncode(ph7_context *pCtx,SyBlob *pOut,const sxu32 *in,sxu32 len,int bEnd,int *piState);
#endif
static sxu32 MbKanaOne(sxu32 cp,int iMask,sxu32 *pSecond);
static sxu32 MbKanaGlue(sxu32 cp,sxu32 iMark,int iMask);
#define MB_KANA_V       0x10000
#define MB_KANA_K       0x0010
static void MbJis2022Strcut(ph7_context *pCtx,const unsigned char *z,sxu32 n,sxu32 iFrom,sxu32 nLen,int iEnc);
static void MbUtf7Strcut(ph7_context *pCtx,const unsigned char *z,sxu32 n,sxu32 iFrom,sxu32 nLen,int bImap);
static int MbUtf7Valid(const unsigned char *z,sxu32 n,int bImap);
static int MbUtf7Pivot(ph7_context *pCtx,int nArg,ph7_value **apArg,int iEncArg,int iEnc,
	ProchHostFunction xSelf,int bKeep);
static void MbConvertBuffer(ph7_context *pCtx,SyBlob *pOut,const char *zIn,sxu32 nByte,
	int idFrom,int idTo);
static void MbConvertCodes(ph7_context *pCtx,SyBlob *pOut,const char *zIn,sxu32 nByte,
	int idFrom,int idTo);
/* The bytes every character of a fixed-width encoding takes (php's WCS2/WCS4
 * flag), 0 for the others. php slices these by BYTES -- index times width,
 * clamped to the string -- so a trailing partial unit is a reachable piece of
 * its own (mb_substr, mb_str_split, mb_strcut), where a length counts whole
 * units only. */
#define MbEncFixedWidth(e)  (MbEncIsUcs2(e) ? 2u : (MbEncIs32(e) ? 4u : 0u))
/* Can this byte START a multi-byte sequence? php consumes the byte AFTER a lead
 * even when the pair is not a character -- `mb_strlen("\xa9\xa1","EUC-JP")` is
 * one error character over two bytes, where `mb_strlen("\xff\xff","EUC-JP")` is
 * two over two -- so the lead set is what an ERROR's length is measured against,
 * not just a valid character's. Both were swept byte by byte from php. */
static int MbJisIsLead(int iEnc,unsigned char c)
{
	if( iEnc == MB_ENC_EUCJP ){
		return c == 0x8E || c == 0x8F || (c >= 0xA1 && c <= 0xFE);
	}
	return (c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xEF);
}
/* One EUC-JP or Shift_JIS character as a code point, MB_BAD_CODE for a sequence
 * the encoding does not carry; *pLen is the bytes it spans either way. */
static sxu32 MbKrDecode(const unsigned char *z,sxu32 n,int iEnc,sxu32 *pLen)
{
	const unsigned char (*aAlone)[3] = iEnc == MB_ENC_UHC ? aMbKrUhcAlone : aMbKrEucAlone;
	sxu32 nAlone = iEnc == MB_ENC_UHC ? SX_ARRAYSIZE(aMbKrUhcAlone) : SX_ARRAYSIZE(aMbKrEucAlone);
	sxu32 k,cp = 0;
	unsigned char l = z[0],t;
	*pLen = 1;
	if( l < 0x80 ){
		return (sxu32)l;
	}
	if( n < 2 ){
		return MB_BAD_CODE;   /* a lead with nothing after it */
	}
	t = z[1];
	for( k = 0 ; k < nAlone ; k++ ){
		if( aAlone[k][0] == l && t >= aAlone[k][1] && t <= aAlone[k][2] ){
			return MB_BAD_CODE;   /* the lead alone; the trail is read again */
		}
	}
	*pLen = 2;
	if( l >= MB_KR_LEAD0 && l <= MB_KR_LEAD1 && t >= MB_KR_TRAIL0 && t <= MB_KR_TRAIL1
	 && (iEnc == MB_ENC_UHC || (l >= 0xA1 && t >= 0xA1)) ){
		cp = aMbKrDecode[(l - MB_KR_LEAD0) * MB_KR_NCOL + (t - MB_KR_TRAIL0)];
	}
	return cp ? cp : MB_BAD_CODE;
}
/* ...and back, by binary search of the encoder index; EUC-KR takes only the
 * cells inside its own range. */
static int MbKrEncode(sxu32 cp,int iEnc,unsigned char *zOut)
{
	sxu32 lo = 0,hi = SX_ARRAYSIZE(aMbKrEncode);
	if( cp < 0x80 ){
		zOut[0] = (unsigned char)cp;
		return 1;
	}
	while( lo < hi ){
		sxu32 mid = lo + (hi - lo) / 2;
		sxu32 v = aMbKrDecode[aMbKrEncode[mid]];
		if( v == cp ){
			sxu32 iCell = aMbKrEncode[mid];
			unsigned char l = (unsigned char)(MB_KR_LEAD0 + iCell / MB_KR_NCOL);
			unsigned char t = (unsigned char)(MB_KR_TRAIL0 + iCell % MB_KR_NCOL);
			if( iEnc == MB_ENC_EUCKR && (l < 0xA1 || t < 0xA1) ){
				return 0;
			}
			zOut[0] = l;
			zOut[1] = t;
			return 2;
		}
		if( v < cp ){
			lo = mid + 1;
		}else{
			hi = mid;
		}
	}
	return 0;
}
#ifdef PH7_ENABLE_JIS
/* The 19 characters GB18030-2005 moved, each beside the private-use code
 * point it traded places with: GB18030 (the 2000 readings) swaps them. */
static const sxu16 aMbGb2000Swap[19 * 2] = {
	0xFE10,0xE78D, 0xFE12,0xE78E, 0xFE11,0xE78F, 0xFE13,0xE790, 0xFE14,0xE791,
	0xFE15,0xE792, 0xFE16,0xE793, 0xFE17,0xE794, 0xFE18,0xE795, 0xFE19,0xE796,
	0x1E3F,0xE7C7, 0x9FB4,0xE81E, 0x9FB5,0xE826, 0x9FB6,0xE82B, 0x9FB7,0xE82C,
	0x9FB8,0xE832, 0x9FB9,0xE843, 0x9FBA,0xE854, 0x9FBB,0xE864
};
static sxu32 MbGb2000Swap(sxu32 cp,int iEnc)
{
	int i;
	if( iEnc != MB_ENC_GB18030 || (cp < 0xE78D && (cp < 0x1E3F || cp > 0x9FBB)) ){
		return cp;
	}
	for( i = 0 ; i < 38 ; i++ ){
		if( aMbGb2000Swap[i] == cp ){
			return aMbGb2000Swap[i ^ 1];
		}
	}
	return cp;
}
/* php's GB18030 decoder: 0x80 and 0xFF are errors alone, a lead takes the byte
 * after it, and a lead 0x81..0x84 or 0x90..0xE3 before a digit reads on -- a
 * third byte out of 0x81..0xFE ends the error there, a fourth that is no digit
 * after it. */
static sxu32 MbGb18030Decode(const unsigned char *z,sxu32 n,int iEnc,sxu32 *pLen)
{
	unsigned int c = z[0],c2;
	sxu32 cp;
	*pLen = 1;
	if( c < 0x80 ){
		return c;
	}
	if( c == 0x80 || c == 0xFF || n < 2 ){
		return MB_BAD_CODE;
	}
	c2 = z[1];
	*pLen = 2;
	if( ((c >= 0x81 && c <= 0x84) || (c >= 0x90 && c <= 0xE3)) && c2 >= 0x30 && c2 <= 0x39 ){
		sxu32 w;
		if( n < 3 ){
			return MB_BAD_CODE;
		}
		*pLen = 3;
		if( z[2] < 0x81 || z[2] > 0xFE || n < 4 ){
			return MB_BAD_CODE;
		}
		*pLen = 4;
		if( z[3] < 0x30 || z[3] > 0x39 ){
			return MB_BAD_CODE;
		}
		if( c >= 0x90 ){
			w = (((c - 0x90) * 10 + (c2 - 0x30)) * 126 + (z[2] - 0x81)) * 10 + (z[3] - 0x30) + 0x10000;
			return w > 0x10FFFF ? MB_BAD_CODE : w;
		}
		w = (((c - 0x81) * 10 + (c2 - 0x30)) * 126 + (z[2] - 0x81)) * 10 + (z[3] - 0x30);
		cp = w <= 39419 ? PH7_Gb18030FourToUni(w) : 0;
		return cp == 0 ? MB_BAD_CODE : MbGb2000Swap(cp,iEnc);
	}
	if( c2 < 0x40 || c2 == 0x7F || c2 == 0xFF ){
		return MB_BAD_CODE;
	}
	cp = PH7_Gb18030TwoToUni((int)c,(int)c2);
	return cp == 0 ? MB_BAD_CODE : MbGb2000Swap(cp,iEnc);
}
#include "builtin_mb_big5.h"
/* The run of aRun (nRun triples, by index) holding cell index i: 1 and its
 * code point (0 for none) in *pCp, or 0 when no run holds it. */
static int MbBig5RunAt(const sxu16 *aRun,int nRun,int i,sxu32 *pCp)
{
	int iLo = 0,iHi = nRun - 1;
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		int iFirst = aRun[3 * iMid],nLen = aRun[3 * iMid + 1];
		if( i < iFirst ){
			iHi = iMid - 1;
		}else if( i >= iFirst + nLen ){
			iLo = iMid + 1;
		}else{
			*pCp = aRun[3 * iMid + 2] ? (sxu32)aRun[3 * iMid + 2] + (sxu32)(i - iFirst) : 0;
			return 1;
		}
	}
	return 0;
}
/* What cell l,t (a valid trail) reads in BIG-5 or CP950, 0 for nothing. */
static sxu32 MbBig5Cell(int iEnc,int l,int t)
{
	int i = (l - 0x81) * 157 + (t <= 0x7E ? t - 0x40 : 0x3F + t - 0xA1);
	sxu32 cp;
	if( iEnc == MB_ENC_CP950 && MbBig5RunAt(aMbCp950Run,PH7_MB_CP950_NRUN,i,&cp) ){
		return cp;
	}
	if( MbBig5RunAt(aMbBig5Run,PH7_MB_BIG5_NRUN,i,&cp) ){
		return cp;
	}
	return PH7_Big5ToUni(l,t);
}
static sxu32 MbBig5Decode(const unsigned char *z,sxu32 n,int iEnc,sxu32 *pLen)
{
	unsigned int c = z[0],c2;
	sxu32 cp;
	*pLen = 1;
	if( c < 0x80 ){
		return c;
	}
	if( n < 2 || (iEnc == MB_ENC_BIG5 ? (c < 0xA1 || c > 0xF9) : (c == 0x80 || c == 0xFF)) ){
		return MB_BAD_CODE;
	}
	c2 = z[1];
	*pLen = 2;
	if( c2 < 0x40 || (c2 > 0x7E && c2 < 0xA1) || c2 == 0xFF ){
		return MB_BAD_CODE;
	}
	cp = MbBig5Cell(iEnc,(int)c,(int)c2);
	if( cp == 0 ){
		if( iEnc == MB_ENC_BIG5 && c == 0xC8 ){
			*pLen = 1;
		}
		return MB_BAD_CODE;
	}
	return cp;
}
/* ...and the cell a character is written into: glibc's when the encoding
 * reads it back, else the first run cell carrying it -- CP950's runs, then
 * BIG-5's -- else the generator's exceptions. */
static int MbBig5Encode(sxu32 cp,int iEnc,unsigned char *zOut)
{
	const sxu16 *aExc = iEnc == MB_ENC_CP950 ? aMbCp950Exc : aMbBig5Exc;
	int l,t,k,r,i;
	if( cp < 0x80 ){
		zOut[0] = (unsigned char)cp;
		return 1;
	}
	for( k = 0 ; aExc[2 * k] ; k++ ){
		if( aExc[2 * k] == cp ){
			sxu32 c = aExc[2 * k + 1];
			if( c == 0 ){
				return 0;
			}
			if( c < 0x100 ){
				zOut[0] = (unsigned char)c;
				return 1;
			}
			zOut[0] = (unsigned char)(c >> 8);
			zOut[1] = (unsigned char)(c & 0xFF);
			return 2;
		}
	}
	if( PH7_Big5FromUni(cp,&l,&t) && MbBig5Cell(iEnc,l,t) == cp ){
		zOut[0] = (unsigned char)l;
		zOut[1] = (unsigned char)t;
		return 2;
	}
	for( r = iEnc == MB_ENC_CP950 ? 0 : 1 ; r < 2 ; r++ ){
		const sxu16 *aRun = r == 0 ? aMbCp950Run : aMbBig5Run;
		int nRun = r == 0 ? PH7_MB_CP950_NRUN : PH7_MB_BIG5_NRUN;
		for( k = 0 ; k < nRun ; k++ ){
			sxu32 u = aRun[3 * k + 2];
			if( u && cp >= u && cp < u + aRun[3 * k + 1] ){
				i = aRun[3 * k] + (int)(cp - u);
				l = 0x81 + i / 157;
				t = i % 157 < 0x3F ? 0x40 + i % 157 : 0xA1 + i % 157 - 0x3F;
				if( MbBig5Cell(iEnc,l,t) != cp ){
					return 0;
				}
				zOut[0] = (unsigned char)l;
				zOut[1] = (unsigned char)t;
				return 2;
			}
		}
	}
	return 0;
}
#include "builtin_mb_euctw.h"
/* The character of plane p's (1, 2 or 14) row/cell pair, 0 for none. */
static sxu32 MbEucTwCell(int p,unsigned int r,unsigned int c)
{
	int nRows = p == 1 ? PH7_MB_EUCTW_ROWS1 : p == 2 ? PH7_MB_EUCTW_ROWS2 : PH7_MB_EUCTW_ROWS14;
	int iBase = p == 1 ? 0 : p == 2 ? PH7_MB_EUCTW_ROWS1 * 94 : (PH7_MB_EUCTW_ROWS1 + PH7_MB_EUCTW_ROWS2) * 94;
	if( r < 0xA1 || r > 0xFE || c < 0xA1 || c > 0xFE || (int)(r - 0xA1) >= nRows ){
		return 0;
	}
	return aMbEucTw[iBase + (int)(r - 0xA1) * 94 + (int)(c - 0xA1)];
}
static sxu32 MbEucTwDecode(const unsigned char *z,sxu32 n,sxu32 *pLen)
{
	unsigned int c = z[0];
	sxu32 cp;
	*pLen = 1;
	if( c < 0x80 ){
		return c;
	}
	if( ((c >= 0xA1 && c <= 0xA6) || (c >= 0xC2 && c <= 0xFD)) && c != 0xC3 && n >= 2 ){
		*pLen = 2;
		cp = MbEucTwCell(1,c,z[1]);
		return cp ? cp : MB_BAD_CODE;
	}
	if( c == 0x8E && n >= 2 ){
		unsigned int c2 = z[1],c3;
		int p;
		*pLen = 2;
		if( (c2 != 0xA1 && c2 != 0xA2 && c2 != 0xAE) || n < 3 ){
			return MB_BAD_CODE;
		}
		p = c2 == 0xA1 ? 1 : c2 == 0xA2 ? 2 : 14;
		c3 = z[2];
		*pLen = 3;
		if( c3 < 0xA1 || n < 4
		 || (p == 1 && !(((c3 >= 0xA1 && c3 <= 0xA6) || (c3 >= 0xC2 && c3 <= 0xFD)) && c3 != 0xC3))
		 || (p == 2 && c3 > 0xF2) || (p == 14 && c3 > 0xE7) ){
			return MB_BAD_CODE;
		}
		*pLen = 4;
		cp = MbEucTwCell(p,c3,z[3]);
		return cp ? cp : MB_BAD_CODE;
	}
	return MB_BAD_CODE;
}
static int MbEucTwEncode(sxu32 cp,unsigned char *zOut)
{
	int iLo = 0,iHi = PH7_MB_EUCTW_NIDX - 1,i,p,k;
	if( cp < 0x80 ){
		zOut[0] = (unsigned char)cp;
		return 1;
	}
	if( cp > 0xFFFF ){
		return 0;
	}
	/* the first index entry for cp: php's own cell */
	while( iLo < iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		if( aMbEucTw[aMbEucTwIdx[iMid]] < cp ){
			iLo = iMid + 1;
		}else{
			iHi = iMid;
		}
	}
	i = aMbEucTwIdx[iLo];
	if( aMbEucTw[i] != cp ){
		return 0;
	}
	if( i < PH7_MB_EUCTW_ROWS1 * 94 ){
		p = 1; k = i;
	}else if( i < (PH7_MB_EUCTW_ROWS1 + PH7_MB_EUCTW_ROWS2) * 94 ){
		p = 2; k = i - PH7_MB_EUCTW_ROWS1 * 94;
	}else{
		p = 14; k = i - (PH7_MB_EUCTW_ROWS1 + PH7_MB_EUCTW_ROWS2) * 94;
	}
	if( p == 1 ){
		zOut[0] = (unsigned char)(0xA1 + k / 94);
		zOut[1] = (unsigned char)(0xA1 + k % 94);
		return 2;
	}
	zOut[0] = 0x8E;
	zOut[1] = (unsigned char)(0xA0 + p);
	zOut[2] = (unsigned char)(0xA1 + k / 94);
	zOut[3] = (unsigned char)(0xA1 + k % 94);
	return 4;
}
#include "builtin_mb_jis2004.h"
/* JIS X 0213's plane-2 rows in use, in the order of the linear cell index. */
static const unsigned char aMbJ4P2[26] = { 1,3,4,5,8,12,13,14,15,78,79,80,81,82,83,84,85,86,87,88,89,90,91,92,93,94 };
/* Shift_JIS-2004's plane-2 leads 0xF0..0xF4: the two rows each carries. */
static const unsigned char aMbJ4SjisP2[5][2] = { {1,8},{3,4},{5,12},{13,14},{15,78} };
/* What linear cell L reads: 0, 1 or 2 characters into pCp1/pCp2. */
static int MbJ2004Cell(int L,sxu32 *pCp1,sxu32 *pCp2)
{
	int iLo = 0,iHi = PH7_MB_J4_NSIDE - 1;
	*pCp2 = 0;
	if( L < 0 || L >= PH7_MB_J4_NL ){
		return 0;
	}
	if( aMbJ4[L] ){
		*pCp1 = aMbJ4[L];
		return 1;
	}
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		int k = (int)aMbJ4Side[3 * iMid];
		if( k == L ){
			*pCp1 = aMbJ4Side[3 * iMid + 1];
			*pCp2 = aMbJ4Side[3 * iMid + 2];
			return *pCp2 ? 2 : 1;
		}
		if( k < L ){
			iLo = iMid + 1;
		}else{
			iHi = iMid - 1;
		}
	}
	return 0;
}
static sxu32 MbJ2004CellCp(int L)
{
	sxu32 a,b;
	return MbJ2004Cell(L,&a,&b) == 1 ? a : 0;
}
/* The linear cell of a plane-2 row (1-based), or -1. */
static int MbJ2004P2Row(int R)
{
	int k;
	for( k = 0 ; k < 26 ; k++ ){
		if( aMbJ4P2[k] == R ){
			return 94 + k;
		}
	}
	return -1;
}
/* One character's cell: the exceptions, else the index (php's own first), -1 for none,
 * or 0x1nn for a single byte nn. */
static int MbJ2004Lookup(sxu32 cp,int iEnc)
{
	const sxu32 *aExc = iEnc == MB_ENC_EUCJP2004 ? aMbJ4ExcEuc : aMbJ4ExcSjis;
	int k,iLo = 0,iHi = PH7_MB_J4_NIDX - 1;
	for( k = 0 ; aExc[2 * k] ; k++ ){
		if( aExc[2 * k] == cp ){
			sxu32 v = aExc[2 * k + 1];
			return v == 0xFFFF ? -1 : (v & 0xF000) == 0xF000 ? (int)(0x100 | (v & 0xFF)) + 0x10000 : (int)v;
		}
	}
	while( iLo < iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		if( MbJ2004CellCp(aMbJ4Idx[iMid]) < cp ){
			iLo = iMid + 1;
		}else{
			iHi = iMid;
		}
	}
	return MbJ2004CellCp(aMbJ4Idx[iLo]) == cp ? (int)aMbJ4Idx[iLo] : -1;
}
/* The pair cell a base and a mark make, or -1. */
static int MbJ2004Pair(sxu32 cp,sxu32 cpNext)
{
	int k;
	for( k = 0 ; k < PH7_MB_J4_NPAIR ; k++ ){
		if( aMbJ4Pair[3 * k] == cp && aMbJ4Pair[3 * k + 1] == cpNext ){
			return (int)aMbJ4Pair[3 * k + 2];
		}
	}
	return -1;
}
/* Linear cell L in iEnc's bytes. */
static int MbJ2004Bytes(int L,int iEnc,unsigned char *zOut)
{
	int r = L / 94,c = L % 94,lead,half;
	if( iEnc == MB_ENC_EUCJP2004 ){
		if( r < 94 ){
			zOut[0] = (unsigned char)(0xA1 + r);
			zOut[1] = (unsigned char)(0xA1 + c);
			return 2;
		}
		zOut[0] = 0x8F;
		zOut[1] = (unsigned char)(0xA0 + aMbJ4P2[r - 94]);
		zOut[2] = (unsigned char)(0xA1 + c);
		return 3;
	}
	if( r < 94 ){
		lead = (r >> 1) + (r < 62 ? 0x81 : 0xC1);
		half = r & 1;
	}else{
		int R = aMbJ4P2[r - 94],i;
		lead = 0;
		half = 0;
		for( i = 0 ; i < 5 ; i++ ){
			if( aMbJ4SjisP2[i][0] == R || aMbJ4SjisP2[i][1] == R ){
				lead = 0xF0 + i;
				half = aMbJ4SjisP2[i][1] == R;
			}
		}
		if( !lead ){
			lead = 0xF5 + (R - 79) / 2;
			half = (R - 79) % 2;
		}
	}
	zOut[0] = (unsigned char)lead;
	zOut[1] = (unsigned char)(half ? 0x9F + c : 0x40 + c + (c >= 0x3F ? 1 : 0));
	return 2;
}
/* php's decoders: a cell's characters into pCp1 (and *pCp2, 0 for none). */
static sxu32 MbJ2004Decode(const unsigned char *z,sxu32 n,int iEnc,sxu32 *pLen,sxu32 *pCp2)
{
	unsigned int c = z[0],c2;
	sxu32 cp1;
	int L = -1;
	*pLen = 1;
	*pCp2 = 0;
	if( iEnc == MB_ENC_EUCJP2004 ){
		if( c <= 0x7F ){
			return c;
		}
		if( c >= 0xA1 && c <= 0xFE ){
			if( n < 2 ){
				return MB_BAD_CODE;
			}
			c2 = z[1];
			*pLen = 2;
			if( c2 <= 0xA0 || c2 == 0xFF ){
				return MB_BAD_CODE;
			}
			L = (int)(c - 0xA1) * 94 + (int)(c2 - 0xA1);
		}else if( c == 0x8E && n >= 2 ){
			*pLen = 2;
			return (z[1] >= 0xA1 && z[1] <= 0xDF) ? 0xFEC0 + (sxu32)z[1] : MB_BAD_CODE;
		}else if( c == 0x8F && n >= 2 ){
			int r;
			c2 = z[1];
			*pLen = 2;
			r = (c2 >= 0xA1 && c2 <= 0xFE) ? MbJ2004P2Row((int)c2 - 0xA0) : -1;
			if( r < 0 || n < 3 ){
				return MB_BAD_CODE;
			}
			*pLen = 3;
			if( z[2] < 0xA1 || z[2] == 0xFF ){
				return MB_BAD_CODE;
			}
			L = r * 94 + (int)(z[2] - 0xA1);
		}else{
			return MB_BAD_CODE;
		}
	}else{
		int r,cell;
		if( c <= 0x7F ){
			return c == 0x5C ? 0xA5 : c == 0x7E ? 0x203E : c;
		}
		if( c >= 0xA1 && c <= 0xDF ){
			return 0xFEC0 + c;
		}
		if( n < 2 ){
			return MB_BAD_CODE;
		}
		c2 = z[1];
		*pLen = 2;
		if( (c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC) ){
			int half;
			if( c2 >= 0x40 && c2 <= 0x7E ){
				half = 0; cell = (int)c2 - 0x40;
			}else if( c2 >= 0x80 && c2 <= 0x9E ){
				half = 0; cell = (int)c2 - 0x41;
			}else if( c2 >= 0x9F && c2 <= 0xFC ){
				half = 1; cell = (int)c2 - 0x9F;
			}else{
				half = -1; cell = 0;
			}
			if( half >= 0 ){
				if( c <= 0xEF ){
					r = (int)(c <= 0x9F ? c - 0x81 : c - 0xC1) * 2 + half;
					L = r * 94 + cell;
				}else{
					int R = c <= 0xF4 ? aMbJ4SjisP2[c - 0xF0][half] : 79 + (int)(c - 0xF5) * 2 + half;
					r = MbJ2004P2Row(R);
					L = r < 0 ? -1 : r * 94 + cell;
				}
			}
		}
		if( L < 0 ){
			if( c == 0x80 || c == 0xA0 || c >= 0xFD ){
				*pLen = 1;
			}
			return MB_BAD_CODE;
		}
	}
	switch( MbJ2004Cell(L,&cp1,pCp2) ){
	case 0:
		if( iEnc == MB_ENC_SJIS2004 && (c == 0x80 || c == 0xA0 || c >= 0xFD) ){
			*pLen = 1;
		}
		return MB_BAD_CODE;
	default:
		return cp1;
	}
}
/* One character's bytes, alone (no pairing): 0 for none. */
static int MbJ2004Encode(sxu32 cp,int iEnc,unsigned char *zOut)
{
	int L;
	if( cp < 0x80 ){
		zOut[0] = (unsigned char)cp;
		return 1;
	}
	if( cp >= 0xFF61 && cp <= 0xFF9F ){
		if( iEnc == MB_ENC_EUCJP2004 ){
			zOut[0] = 0x8E;
			zOut[1] = (unsigned char)(cp - 0xFEC0);
			return 2;
		}
		zOut[0] = (unsigned char)(cp - 0xFEC0);
		return 1;
	}
	L = MbJ2004Lookup(cp,iEnc);
	if( L < 0 ){
		return 0;
	}
	if( L >= 0x10000 ){
		zOut[0] = (unsigned char)(L & 0xFF);
		return 1;
	}
	return MbJ2004Bytes(L,iEnc,zOut);
}
#include "builtin_mb_sjismac.h"
/* SJIS-mac's decoder: a cell's characters into aCp (up to five), their count. */
static int MbMacDecode(const unsigned char *z,sxu32 n,sxu32 *pLen,sxu32 *aCp)
{
	unsigned int c = z[0],t;
	*pLen = 1;
	aCp[0] = MB_BAD_CODE;
	if( c <= 0x80 || c == 0xA0 ){
		aCp[0] = c == 0x5C ? 0xA5 : c == 0x80 ? 0x5C : c;
	}else if( c >= 0xA1 && c <= 0xDF ){
		aCp[0] = 0xFEC0 + c;
	}else if( c <= 0xED ){
		int idx,iLo = 0,iHi = PH7_MB_MAC_NSIDE - 1;
		if( n < 2 ){
			return 1;
		}
		*pLen = 2;
		t = z[1];
		if( t < 0x40 || t > 0xFC ){
			return 1;
		}
		idx = (int)(c <= 0x9F ? c - 0x81 : c - 0xE0 + 31) * 189 + (int)(t - 0x40);
		if( aMbMacDec[idx] ){
			aCp[0] = aMbMacDec[idx];
			return 1;
		}
		while( iLo <= iHi ){
			int iMid = iLo + (iHi - iLo) / 2,k;
			if( aMbMacSide[7 * iMid] == idx ){
				int nc = aMbMacSide[7 * iMid + 1];
				for( k = 0 ; k < nc ; k++ ){
					aCp[k] = aMbMacSide[7 * iMid + 2 + k];
				}
				return nc;
			}
			if( aMbMacSide[7 * iMid] < idx ){
				iLo = iMid + 1;
			}else{
				iHi = iMid - 1;
			}
		}
	}else if( c == 0xFD ){
		aCp[0] = 0xA9;
	}else if( c == 0xFE ){
		aCp[0] = 0x2122;
	}else if( c == 0xFF ){
		aCp[0] = 0x2026;
		aCp[1] = 0xF87F;
		return 2;
	}
	return 1;
}
/* One character alone as php writes it at the end of a text: its bytes as one
 * value (a single byte below 0x100), -1 for none. */
static int MbMacOne(sxu32 cp)
{
	int iLo = 0,iHi = PH7_MB_MAC_NENC - 1;
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		if( aMbMacEnc[2 * iMid] == cp ){
			return aMbMacEnc[2 * iMid + 1];
		}
		if( aMbMacEnc[2 * iMid] < cp ){
			iLo = iMid + 1;
		}else{
			iHi = iMid - 1;
		}
	}
	return -1;
}
#include "builtin_mb_mobile.h"
static sxu32 MbJisDecode(const unsigned char *z,sxu32 n,int iEnc,sxu32 *pLen);
static int MbJisEncode(sxu32 cp,int iEnc,unsigned char *zOut);
/* One SJIS-Mobile unit: its characters into aCp (none for SOFTBANK's escape
 * and SI), their count; *piEsc is the escape run's set letter, 0 outside one. */
#include "builtin_mb_utf8_mobile.h"
/* UTF-8-Mobile: php's own UTF-8 reader for the four (how much a broken
 * sequence takes), then a carrier private-use character as its emoji. */
static int MbU8mDecode(const unsigned char *z,sxu32 n,int iEnc,sxu32 *pLen,sxu32 *aCp)
{
	const sxu32 *aDec = iEnc == MB_ENC_U8MDOCOMO ? aMbU8mDecDocomo : iEnc == MB_ENC_U8MKDDIA ? aMbU8mDecKddiA : iEnc == MB_ENC_U8MKDDIB ? aMbU8mDecKddiB : aMbU8mDecSb;
	int iLo = 0,iHi = (iEnc == MB_ENC_U8MDOCOMO ? PH7_MB_U8M_NDEC_DOCOMO : iEnc == MB_ENC_U8MKDDIA ? PH7_MB_U8M_NDEC_KDDIA : iEnc == MB_ENC_U8MKDDIB ? PH7_MB_U8M_NDEC_KDDIB : PH7_MB_U8M_NDEC_SB) - 1;
	unsigned int c = z[0],c2,c3,c4;
	sxu32 cp,p = 1;
	*pLen = 1;
	aCp[0] = MB_BAD_CODE;
	if( c <= 0x7F ){
		aCp[0] = c;
		return 1;
	}
	if( c >= 0xC2 && c <= 0xDF && n > 1 ){
		c2 = z[1];
		if( (c2 & 0xC0) != 0x80 ){
			return 1;
		}
		cp = ((c & 0x1F) << 6) | (c2 & 0x3F);
		p = 2;
	}else if( c >= 0xE0 && c <= 0xEF ){
		if( n < 3 ){
			if( n > 1 && (c != 0xE0 || z[1] >= 0xA0) && (c != 0xED || z[1] < 0xA0) && (z[1] & 0xC0) == 0x80 ){
				p = 2;
			}
			*pLen = p;
			return 1;
		}
		c2 = z[1];
		c3 = z[2];
		if( (c2 & 0xC0) != 0x80 || (c == 0xE0 && c2 < 0xA0) || (c == 0xED && c2 >= 0xA0) ){
			return 1;
		}
		if( (c3 & 0xC0) != 0x80 ){
			*pLen = 2;
			return 1;
		}
		cp = ((c & 0xF) << 12) | ((c2 & 0x3F) << 6) | (c3 & 0x3F);
		p = 3;
	}else if( c >= 0xF0 && c <= 0xF4 ){
		if( n < 4 ){
			if( n > 1 ){
				c2 = z[1];
				if( (c == 0xF0 && c2 >= 0x90) || (c == 0xF4 && c2 < 0x90) || (c >= 0xF1 && c <= 0xF3) ){
					while( p < n && (z[p] & 0xC0) == 0x80 ){
						p++;
					}
				}
			}
			*pLen = p;
			return 1;
		}
		c2 = z[1];
		c3 = z[2];
		c4 = z[3];
		if( (c2 & 0xC0) != 0x80 || (c == 0xF0 && c2 < 0x90) || (c == 0xF4 && c2 >= 0x90) ){
			return 1;
		}
		if( (c3 & 0xC0) != 0x80 ){
			*pLen = 2;
			return 1;
		}
		if( (c4 & 0xC0) != 0x80 ){
			*pLen = 3;
			return 1;
		}
		cp = ((c & 0x7) << 18) | ((c2 & 0x3F) << 12) | ((c3 & 0x3F) << 6) | (c4 & 0x3F);
		p = 4;
	}else{
		return 1;
	}
	*pLen = p;
	aCp[0] = cp;
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		if( aDec[4 * iMid] == cp ){
			aCp[0] = aDec[4 * iMid + 2];
			aCp[1] = aDec[4 * iMid + 3];
			return (int)aDec[4 * iMid + 1];
		}
		if( aDec[4 * iMid] < cp ){
			iLo = iMid + 1;
		}else{
			iHi = iMid - 1;
		}
	}
	return 1;
}
/* What a UTF-8-Mobile writer puts out for one character: a private-use one or
 * the character itself. */
static sxu32 MbU8mOne(int iEnc,sxu32 cp)
{
	const sxu32 *aEnc = iEnc == MB_ENC_U8MDOCOMO ? aMbU8mEncDocomo : iEnc == MB_ENC_U8MKDDIA ? aMbU8mEncKddiA : iEnc == MB_ENC_U8MKDDIB ? aMbU8mEncKddiB : aMbU8mEncSb;
	int iLo = 0,iHi = (iEnc == MB_ENC_U8MDOCOMO ? PH7_MB_U8M_NENC_DOCOMO : iEnc == MB_ENC_U8MKDDIA ? PH7_MB_U8M_NENC_KDDIA : iEnc == MB_ENC_U8MKDDIB ? PH7_MB_U8M_NENC_KDDIB : PH7_MB_U8M_NENC_SB) - 1;
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		if( aEnc[2 * iMid] == cp ){
			return aEnc[2 * iMid + 1];
		}
		if( aEnc[2 * iMid] < cp ){
			iLo = iMid + 1;
		}else{
			iHi = iMid - 1;
		}
	}
	return cp;
}
static int MbMobDecode(const unsigned char *z,sxu32 n,int iEnc,sxu32 *pLen,sxu32 *aCp,int *piEsc)
{
	const sxu32 *aDec = iEnc == MB_ENC_SJISDOCOMO ? aMbMobDecDocomo : iEnc == MB_ENC_SJISKDDI ? aMbMobDecKddi : aMbMobDecSb;
	int nDec = iEnc == MB_ENC_SJISDOCOMO ? PH7_MB_MOB_NDEC_DOCOMO : iEnc == MB_ENC_SJISKDDI ? PH7_MB_MOB_NDEC_KDDI : PH7_MB_MOB_NDEC_SB;
	unsigned int c = z[0];
	int iLo = 0,iHi;
	if( MbEncIsU8m(iEnc) ){
		return MbU8mDecode(z,n,iEnc,pLen,aCp);
	}
	*pLen = 1;
	if( *piEsc ){
		sxu32 key = (sxu32)*piEsc << 8 | c;
		if( c == 0x0F ){
			*piEsc = 0;
			return 0;
		}
		iHi = PH7_MB_MOB_NESC - 1;
		while( iLo <= iHi ){
			int iMid = iLo + (iHi - iLo) / 2;
			if( aMbMobEsc[4 * iMid] == key ){
				aCp[0] = aMbMobEsc[4 * iMid + 2];
				aCp[1] = aMbMobEsc[4 * iMid + 3];
				return (int)aMbMobEsc[4 * iMid + 1];
			}
			if( aMbMobEsc[4 * iMid] < key ){
				iLo = iMid + 1;
			}else{
				iHi = iMid - 1;
			}
		}
		*piEsc = 0;   /* no emoji: the run ends in an error */
		aCp[0] = MB_BAD_CODE;
		return 1;
	}
	if( c == 0x1B && iEnc == MB_ENC_SJISSB ){
		unsigned int c2;
		aCp[0] = MB_BAD_CODE;
		if( n < 2 ){
			return 1;
		}
		*pLen = 2;
		if( z[1] != '$' || n < 3 ){
			return 1;
		}
		*pLen = 3;
		c2 = z[2];
		if( (c2 < 'E' || c2 > 'G') && (c2 < 'O' || c2 > 'Q') ){
			return 1;
		}
		*piEsc = (int)c2;
		return 0;
	}
	aCp[0] = MbJisDecode(z,n,MB_ENC_CP932,pLen);
	if( *pLen == 2 && ((c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC)) && z[1] >= 0x40 && z[1] <= 0xFC ){
		int idx = (int)(c <= 0x9F ? c - 0x81 : c - 0xE0 + 31) * 189 + (int)(z[1] - 0x40);
		iHi = nDec - 1;
		while( iLo <= iHi ){
			int iMid = iLo + (iHi - iLo) / 2;
			if( aDec[4 * iMid] == (sxu32)idx ){
				if( aDec[4 * iMid + 1] == 0 ){
					aCp[0] = MB_BAD_CODE;
					return 1;
				}
				aCp[0] = aDec[4 * iMid + 2];
				aCp[1] = aDec[4 * iMid + 3];
				return (int)aDec[4 * iMid + 1];
			}
			if( aDec[4 * iMid] < (sxu32)idx ){
				iLo = iMid + 1;
			}else{
				iHi = iMid - 1;
			}
		}
	}
	return 1;
}
/* One character alone as the set writes it at the end of a text: its bytes as
 * one value (a single byte below 0x100), -1 for none. */
static int MbMobOne(int iEnc,sxu32 cp)
{
	const sxu32 *aEnc = iEnc == MB_ENC_SJISDOCOMO ? aMbMobEncDocomo : iEnc == MB_ENC_SJISKDDI ? aMbMobEncKddi : aMbMobEncSb;
	int iLo = 0,iHi = (iEnc == MB_ENC_SJISDOCOMO ? PH7_MB_MOB_NENC_DOCOMO : iEnc == MB_ENC_SJISKDDI ? PH7_MB_MOB_NENC_KDDI : PH7_MB_MOB_NENC_SB) - 1;
	unsigned char z[4];
	int nb;
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		if( aEnc[2 * iMid] == cp ){
			return aEnc[2 * iMid + 1] == 0xFFFFFFFFu ? -1 : (int)aEnc[2 * iMid + 1];
		}
		if( aEnc[2 * iMid] < cp ){
			iLo = iMid + 1;
		}else{
			iHi = iMid - 1;
		}
	}
	if( cp == MB_BAD_CODE ){
		return -1;
	}
	nb = MbJisEncode(cp,MB_ENC_CP932,z);
	return nb == 1 ? z[0] : nb == 2 ? (z[0] << 8 | z[1]) : -1;
}
/* The last sequence end at or before iLimit, stepping from p. */
static sxu32 MbGb18030Step(const unsigned char *z,sxu32 p,sxu32 iLimit)
{
	while( p < iLimit ){
		sxu32 w;
		if( z[p] < 0x81 || z[p] == 0xFF ){
			p++;
			continue;
		}
		if( iLimit - p == 1 ){
			break;
		}
		w = (z[p + 1] >= 0x30 && z[p + 1] <= 0x39) ? 4 : 2;
		if( iLimit - p < w ){
			break;
		}
		p += w;
	}
	return p;
}
#endif
static sxu32 MbJisDecode(const unsigned char *z,sxu32 n,int iEnc,sxu32 *pLen)
{
	sxu32 cp;
	int iRow,iCell;
	if( MbEncIsKr(iEnc) ){
		return MbKrDecode(z,n,iEnc,pLen);   /* the wide kind's other tables */
	}
	if( MbEncIsGb18030(iEnc) ){
		return MbGb18030Decode(z,n,iEnc,pLen);
	}
	if( MbEncIsBig5(iEnc) ){
		return MbBig5Decode(z,n,iEnc,pLen);
	}
	if( iEnc == MB_ENC_EUCTW ){
		return MbEucTwDecode(z,n,pLen);
	}
	if( MbEncIsJ2004(iEnc) ){
		sxu32 cp2;
		return MbJ2004Decode(z,n,iEnc,pLen,&cp2);   /* the pair's mark: MbStatefulDecode */
	}
	if( iEnc == MB_ENC_SJISMAC ){
		sxu32 aCp[5];
		MbMacDecode(z,n,pLen,aCp);   /* the rest of a cell: MbStatefulDecode */
		return aCp[0];
	}
	if( MbEncIsMob(iEnc) ){
		sxu32 aCp[2];
		int iEsc = 0;
		return MbMobDecode(z,n,iEnc,pLen,aCp,&iEsc) ? aCp[0] : MB_BAD_CODE;
	}
	if( MbEncIsEucWin(iEnc) ){
		unsigned int c = z[0];
		*pLen = 1;
		if( c < 0x80 ){
			return (sxu32)c;
		}
		if( n < 2 ){
			return MB_BAD_CODE;
		}
		if( c >= 0xA1 && c <= 0xFE ){
			*pLen = 2;
			cp = iEnc == MB_ENC_CP51932 ? PH7_Cp51932Cell((int)c,(int)z[1]) : PH7_EucJpMsCell2((int)c,(int)z[1]);
			return cp ? cp : MB_BAD_CODE;
		}
		if( c == 0x8E ){
			*pLen = 2;
			return (z[1] >= 0xA1 && z[1] <= 0xDF) ? 0xFEC0 + (sxu32)z[1] : MB_BAD_CODE;
		}
		if( c == 0x8F && iEnc == MB_ENC_EUCJPWIN ){
			if( n < 3 ){
				*pLen = 2;
				return MB_BAD_CODE;
			}
			*pLen = 3;
			cp = PH7_EucJpMsCell3((int)z[1],(int)z[2]);
			return cp ? cp : MB_BAD_CODE;
		}
		return MB_BAD_CODE;
	}
	if( MbEncIsCp932(iEnc) ){
		*pLen = 1;
		if( z[0] < 0x80 ){
			return (sxu32)z[0];
		}
		if( z[0] >= 0xA1 && z[0] <= 0xDF ){
			return 0xFEC0 + (sxu32)z[0];
		}
		if( n < 2 ){
			return MB_BAD_CODE;
		}
		cp = PH7_Cp932Cell((int)z[0],(int)z[1]);
		if( cp == 0 ){
			*pLen = (z[0] == 0x80 || z[0] == 0xA0 || z[0] >= 0xFD) ? 1 : 2;
			return MB_BAD_CODE;
		}
		*pLen = 2;
		return cp;
	}
	if( iEnc == MB_ENC_CP936 ){
		*pLen = 1;
		if( z[0] < 0x80 ){
			return (sxu32)z[0];
		}
		if( z[0] == 0x80 || z[0] == 0xFF ){
			return z[0] == 0x80 ? 0x20AC : 0xF8F5;
		}
		if( n < 2 ){
			return MB_BAD_CODE;
		}
		*pLen = 2;
		cp = PH7_GbkToUni((int)z[0],(int)z[1]);
		if( cp == 0 ){
			cp = PH7_GbkPuaToUni((int)z[0],(int)z[1]);
		}
		return cp == 0 ? MB_BAD_CODE : cp;
	}
	if( iEnc == MB_ENC_EUCCN ){
		*pLen = 1;
		if( z[0] < 0x80 ){
			return (sxu32)z[0];
		}
		if( z[0] < 0xA1 || z[0] > 0xF7 || (z[0] >= 0xAA && z[0] <= 0xAF) || n < 2 ){
			return MB_BAD_CODE;
		}
		*pLen = 2;
		cp = (z[1] >= 0xA1 && z[1] <= 0xFE) ? PH7_Gb2312ToUni((int)z[0] - 0x80,(int)z[1] - 0x80) : 0;
		return cp == 0 ? MB_BAD_CODE : cp;
	}
	*pLen = 1;
	if( z[0] < 0x80 ){
		return (sxu32)z[0];
	}
	if( iEnc == MB_ENC_SJIS && z[0] >= 0xA1 && z[0] <= 0xDF ){
		return PH7_JisX0201KanaToUni((int)z[0]);   /* bare halfwidth katakana */
	}
	if( !MbJisIsLead(iEnc,z[0]) || n < 2 ){
		return MB_BAD_CODE;
	}
	/* A lead byte owns the byte after it whatever that byte is. */
	*pLen = 2;
	if( iEnc == MB_ENC_EUCJP ){
		if( z[0] == 0x8E ){
			cp = PH7_JisX0201KanaToUni((int)z[1]);
			return cp == 0 ? MB_BAD_CODE : cp;
		}
		if( z[0] == 0x8F ){
			/* JIS X 0212 (builtin_jis's second table). php takes the two bytes
			 * after the shift whatever they are, and its table reads cell 2237
			 * as the ASCII tilde where glibc's has the fullwidth one. */
			if( n < 3 ){
				*pLen = n;
				return MB_BAD_CODE;
			}
			*pLen = 3;
			if( z[1] < 0xA1 || z[1] > 0xFE || z[2] < 0xA1 || z[2] > 0xFE ){
				return MB_BAD_CODE;
			}
			if( z[1] == 0xA2 && z[2] == 0xB7 ){
				return 0x7E;
			}
			cp = PH7_JisX0212ToUni((int)z[1] - 0x80,(int)z[2] - 0x80);
			return cp == 0 ? MB_BAD_CODE : cp;
		}
		if( z[1] < 0xA1 || z[1] > 0xFE ){
			return MB_BAD_CODE;
		}
		iRow  = (int)z[0] - 0x80;
		iCell = (int)z[1] - 0x80;
	}else{
		int k = (z[0] <= 0x9F) ? ((int)z[0] - 0x81) * 2 : ((int)z[0] - 0xC1) * 2;
		if( z[1] == 0x7F ){
			/* The one hole in the trail set: 0x40..0x7E then 0x80..0xFC. Reading
			 * it arithmetically instead put 36 characters at a byte pair php
			 * rejects, one per lead. */
			return MB_BAD_CODE;
		}
		if( z[1] >= 0x9F ){
			iRow = k + 2; iCell = (int)z[1] - 0x9E;
		}else{
			iRow = k + 1; iCell = (int)z[1] - (z[1] <= 0x7E ? 0x3F : 0x40);
		}
		if( iCell < 1 || iCell > 94 ){
			return MB_BAD_CODE;
		}
		iRow += 0x20; iCell += 0x20;
	}
	cp = PH7_JisX0208ToUni(iRow,iCell);
	return cp == 0 ? MB_BAD_CODE : cp;   /* an unassigned cell is not a character */
}
/* ...and back: the bytes cp takes in iEnc, or 0 when the encoding has no cell
 * for it. Writes at most four bytes (GB18030's four-byte sequences). */
static int MbJisEncode(sxu32 cp,int iEnc,unsigned char *zOut)
{
	int iRow,iCell,iByte,h;
	if( MbEncIsKr(iEnc) ){
		return MbKrEncode(cp,iEnc,zOut);
	}
	if( MbEncIsGb18030(iEnc) ){
		return PH7_Gb18030Encode(MbGb2000Swap(cp,iEnc),zOut);
	}
	if( MbEncIsBig5(iEnc) ){
		return MbBig5Encode(cp,iEnc,zOut);
	}
	if( iEnc == MB_ENC_EUCTW ){
		return MbEucTwEncode(cp,zOut);
	}
	if( MbEncIsJ2004(iEnc) ){
		return MbJ2004Encode(cp,iEnc,zOut);
	}
	if( MbEncIsU8m(iEnc) ){
		if( cp >= 0x110000 || ((iEnc != MB_ENC_U8MDOCOMO) && cp >= 0x1F1A5 + 'C' && cp <= 0x1F1A5 + 'U') ){
			return 0;
		}
		return (int)MbUtf8Encode(MbU8mOne(iEnc,cp),zOut);
	}
	if( MbEncIsMobSjis(iEnc) ){
		int v = MbMobOne(iEnc,cp);
		if( v < 0 ){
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
	if( iEnc == MB_ENC_SJISMAC ){
		int v = MbMacOne(cp);
		if( v < 0 ){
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
	if( iEnc == MB_ENC_EUCJPWIN ){
		if( cp >= 0x80 && cp <= 0x9F ){
			return 0;   /* the C1 controls glibc writes as themselves */
		}
		return PH7_EucJpMsEncode(cp,zOut);
	}
	if( iEnc == MB_ENC_CP51932 ){
		/* EUC-JP's JIS X 0208 and katakana, the yen sign into the fullwidth
		 * yen's cell, then NEC's row 13 and NEC's copy of the IBM extensions */
		int l,t,k;
		unsigned char e[4];
		if( cp < 0x80 ){
			zOut[0] = (unsigned char)cp;
			return 1;
		}
		if( cp == 0xA5 ){
			zOut[0] = 0xA1; zOut[1] = 0xEF;
			return 2;
		}
		if( cp == 0x2014 ){
			return 0;
		}
		if( cp == 0xAF ){
			zOut[0] = 0xA1; zOut[1] = 0xB1;
			return 2;
		}
		k = MbJisEncode(cp,MB_ENC_EUCJP,e);
		if( k == 2 ){
			zOut[0] = e[0]; zOut[1] = e[1];
			return 2;
		}
		if( PH7_NecRow13FromUni(cp,&k) ){
			zOut[0] = 0xAD;
			zOut[1] = (unsigned char)(0xA1 + k);
			return 2;
		}
		if( PH7_Cp51932NecIbmFromUni(cp,&l,&t) ){
			zOut[0] = (unsigned char)l;
			zOut[1] = (unsigned char)t;
			return 2;
		}
		return 0;
	}
	if( MbEncIsCp932(iEnc) ){
		/* glibc's CP932 but for the em dash (php writes none), the macron (the
		 * fullwidth macron's cell) and, under SJIS-win, the yen sign and the
		 * overline (fullwidth ones', where CP932 keeps ASCII's) */
		if( cp == 0x2014 ){
			return 0;
		}
		if( cp == 0xAF || (iEnc == MB_ENC_SJISWIN && cp == 0x203E) ){
			zOut[0] = 0x81; zOut[1] = 0x50;
			return 2;
		}
		if( iEnc == MB_ENC_SJISWIN && cp == 0xA5 ){
			zOut[0] = 0x81; zOut[1] = 0x8F;
			return 2;
		}
		return PH7_Cp932Encode(cp,zOut);
	}
	if( iEnc == MB_ENC_CP936 ){
		if( cp < 0x80 || cp == 0x20AC || cp == 0xF8F5 ){
			zOut[0] = (unsigned char)(cp == 0x20AC ? 0x80 : cp == 0xF8F5 ? 0xFF : cp);
			return 1;
		}
		if( !PH7_GbkMbFold(cp,&iRow,&iCell) && !PH7_GbkFromUni(cp,&iRow,&iCell)
		 && !PH7_GbkPuaFromUni(cp,&iRow,&iCell) ){
			return 0;
		}
		zOut[0] = (unsigned char)iRow;
		zOut[1] = (unsigned char)iCell;
		return 2;
	}
	if( iEnc == MB_ENC_EUCCN ){
		if( cp < 0x80 ){
			zOut[0] = (unsigned char)cp;
			return 1;
		}
		if( !PH7_Gb2312FromUni(cp,&iRow,&iCell) ){
			return 0;
		}
		zOut[0] = (unsigned char)(iRow + 0x80);
		zOut[1] = (unsigned char)(iCell + 0x80);
		return 2;
	}
	if( cp < 0x80 ){
		zOut[0] = (unsigned char)cp;
		return 1;
	}
	if( PH7_JisX0201KanaFromUni(cp,&iByte) ){
		if( iEnc == MB_ENC_SJIS ){
			zOut[0] = (unsigned char)iByte;
			return 1;
		}
		zOut[0] = 0x8E; zOut[1] = (unsigned char)iByte;
		return 2;
	}
	if( !PH7_JisX0208FromUni(cp,&iRow,&iCell) ){
		/* php's encoder is many-to-one where the decoder is one-to-one: nine
		 * Unicode characters have no cell of their own and are written into the
		 * cell of the character they duplicate -- the fullwidth tilde into the
		 * wave dash's, the fullwidth hyphen-minus into the minus sign's, the
		 * fullwidth cent/pound/not signs into the halfwidth ones'. Swept from
		 * php by asking every BMP code point for its bytes; without them a
		 * round trip through either encoding lost exactly these. */
		static const sxu16 aDup[][2] = {
			{ 0x203E, 0xFFE3 },   /* overline           -> fullwidth macron */
			{ 0x2225, 0x2016 },   /* parallel to        -> double vertical line */
			{ 0xFF0D, 0x2212 },   /* fullwidth hyphen   -> minus sign */
			{ 0xFF5E, 0x301C },   /* fullwidth tilde    -> wave dash */
			{ 0xFFE0, 0x00A2 },   /* fullwidth cent     -> cent sign */
			{ 0xFFE1, 0x00A3 },   /* fullwidth pound    -> pound sign */
			{ 0xFFE2, 0x00AC }    /* fullwidth not      -> not sign */
		};
		sxu32 i;
		sxu32 cpAlt = 0;
		for( i = 0 ; i < SX_ARRAYSIZE(aDup) ; i++ ){
			if( (sxu32)aDup[i][0] == cp ){ cpAlt = (sxu32)aDup[i][1]; break; }
		}
		if( cpAlt == 0 && iEnc == MB_ENC_SJIS ){
			/* Two more, and only here: EUC-JP has a JIS X 0212 cell for each and
			 * spends it rather than falling back, which is a difference between
			 * the two encodings in php and not one between their tables. */
			if( cp == 0x00A5 ){ cpAlt = 0xFFE5; }
			else if( cp == 0x00AF ){ cpAlt = 0xFFE3; }
		}
		if( cpAlt == 0 || !PH7_JisX0208FromUni(cpAlt,&iRow,&iCell) ){
			if( iEnc == MB_ENC_EUCJP && cp != 0x7E && PH7_JisX0212FromUni(cp,&iRow,&iCell) ){
				/* ...and EUC-JP has JIS X 0212 behind its 0x8F shift */
				zOut[0] = 0x8F;
				zOut[1] = (unsigned char)(iRow + 0x80);
				zOut[2] = (unsigned char)(iCell + 0x80);
				return 3;
			}
			return 0;
		}
	}
	if( iEnc == MB_ENC_EUCJP ){
		zOut[0] = (unsigned char)(iRow + 0x80);
		zOut[1] = (unsigned char)(iCell + 0x80);
		return 2;
	}
	iRow -= 0x20; iCell -= 0x20;          /* back to the 1..94 numbering */
	h = (iRow - 1) >> 1;
	zOut[0] = (unsigned char)(h + (h <= 0x1E ? 0x81 : 0xC1));
	if( iRow & 1 ){
		iByte = iCell + 0x3F;
		if( iByte >= 0x7F ){ iByte++; }   /* the trail set skips 0x7F */
	}else{
		iByte = iCell + 0x9E;
	}
	zOut[1] = (unsigned char)iByte;
	return 2;
}
/*
 * The Korean cell table for iconv's EUC-KR and UHC, which share php's cells
 * (swept: every pair decodes alike) but not its byte rules: the code point at
 * a lead/trail pair, or 0; and the pair a code point sits at, or 0.
 */
PH7_PRIVATE sxu32 PH7_MbKrCell(unsigned int l,unsigned int t)
{
	if( l < MB_KR_LEAD0 || l > MB_KR_LEAD1 || t < MB_KR_TRAIL0 || t > MB_KR_TRAIL1 ){
		return 0;
	}
	return aMbKrDecode[(l - MB_KR_LEAD0) * MB_KR_NCOL + (t - MB_KR_TRAIL0)];
}
PH7_PRIVATE int PH7_MbKrCellOf(sxu32 cp,unsigned char *pL,unsigned char *pT)
{
	unsigned char z[2];
	if( cp < 0x80 || MbKrEncode(cp,MB_ENC_UHC,z) != 2 ){
		return 0;
	}
	*pL = z[0];
	*pT = z[1];
	return 1;
}
#endif /* PH7_ENABLE_JIS */

/* php canonicalises every alias it accepts to one of four NAMES, and two of
 * them — "8bit" and "ISO-8859-1" — ask for the same behaviour here, which is
 * why the name and the behaviour are two different ids: mb_internal_encoding()
 * has to answer with the name it was given, canonicalised. */
struct MbEncName {
	const char *zName;
	int iEnc;
	/* php's own ALIAS list for this name, in php's own order -- what
	 * mb_encoding_aliases() answers, and the set every encoding argument accepts
	 * beside the canonical spelling. Taken from the oracle
	 * (`mb_encoding_aliases()` over each of the five, php 8.5.9). NULL-terminated.
	 *
	 * One table for both faces on purpose: the door used to carry a hand-written
	 * chain of the four or five spellings somebody had happened to need, so php
	 * took `us`, `IBM367`, `csASCII` and six more ASCII aliases where this engine
	 * raised its "must be a valid encoding" ValueError. A name php has an alias
	 * row for is a name php accepts. */
	const char *const *azAlias;
};
static const char *const azMbAliasUtf8[]   = { "utf8", 0 };
static const char *const azMbAlias8bit[]   = { "binary", 0 };
static const char *const azMbAliasLatin1[] = { "ISO8859-1", "latin1", 0 };
static const char *const azMbAliasAscii[]  = {
	"ANSI_X3.4-1968", "iso-ir-6", "ANSI_X3.4-1986", "ISO_646.irv:1991",
	"US-ASCII", "ISO646-US", "us", "IBM367", "IBM-367", "cp367", "csASCII", 0
};
static const char *const azMbAliasCp1252[] = { "cp1252", 0 };
#ifdef PH7_ENABLE_JIS
static const char *const azMbAliasEucJp[]  = { "EUC", "EUC_JP", "eucJP", "x-euc-jp", 0 };
static const char *const azMbAliasSjis[]   = { "x-sjis", "SHIFT-JIS", 0 };
static const char *const azMbAliasEucKr[]  = { "EUC_KR", "eucKR", "x-euc-kr", 0 };
static const char *const azMbAliasUhc[]    = { "CP949", 0 };
static const char *const azMbAliasEucCn[]  = { "CN-GB", "EUC_CN", "eucCN", "x-euc-cn", "gb2312", 0 };
static const char *const azMbAliasCp936[]  = { "CP-936", "GBK", 0 };
static const char *const azMbAliasGb18030[] = { "gb-18030", "gb-18030-2000", 0 };
static const char *const azMbAliasBig5[]   = { "CN-BIG5", "BIG-FIVE", "BIGFIVE", 0 };
static const char *const azMbAliasCp932[]  = { "MS932", "Windows-31J", "MS_Kanji", 0 };
static const char *const azMbAliasSjisWin[] = { "SJIS-ms", "SJIS-open", 0 };
static const char *const azMbAliasEucJpWin[] = { "eucJP-open", "eucJP-ms", 0 };
static const char *const azMbAliasCp51932[] = { "cp51932", 0 };
static const char *const azMbAliasJpms[]   = { "ISO2022JPMS", 0 };
static const char *const azMbAliasCp50220[] = { "cp50220raw", "cp50220-raw", "JIS-ms", 0 };
static const char *const azMbAliasEucTw[]  = { "EUC_TW", "eucTW", "x-euc-tw", 0 };
static const char *const azMbAliasEucJp2004[] = { "EUC_JP-2004", 0 };
static const char *const azMbAliasSjis2004[] = { "SJIS2004", "Shift_JIS-2004", 0 };
static const char *const azMbAliasSjisMac[] = { "MacJapanese", "x-Mac-Japanese", 0 };
static const char *const azMbAliasSjisDocomo[] = { "SJIS-DOCOMO", "shift_jis-imode", "x-sjis-emoji-docomo", 0 };
static const char *const azMbAliasSjisKddi[] = { "SJIS-KDDI", "shift_jis-kddi", "x-sjis-emoji-kddi", 0 };
static const char *const azMbAliasSjisSb[] = { "SJIS-SOFTBANK", "shift_jis-softbank", "x-sjis-emoji-softbank", 0 };
static const char *const azMbAliasU8mDocomo[] = { "UTF-8-DOCOMO", "UTF8-DOCOMO", 0 };
static const char *const azMbAliasU8mKddiB[] = { "UTF-8-Mobile#KDDI", "UTF-8-KDDI", "UTF8-KDDI", 0 };
static const char *const azMbAliasU8mSb[] = { "UTF-8-SOFTBANK", "UTF8-SOFTBANK", 0 };
static const char *const azMbAliasJpKddi[] = { "ISO-2022-JP-KDDI", 0 };
#endif
static const char *const azMbAliasUcs2[]   = { "ISO-10646-UCS-2", "UCS2", "UNICODE", 0 };
static const char *const azMbAliasUcs2Be[] = { "byte2be", 0 };
static const char *const azMbAliasUcs2Le[] = { "byte2le", 0 };
static const char *const azMbAliasUcs4[]   = { "ISO-10646-UCS-4", "UCS4", 0 };
static const char *const azMbAliasUcs4Be[] = { "byte4be", 0 };
static const char *const azMbAliasUcs4Le[] = { "byte4le", 0 };
static const char *const azMbAliasUtf32[]  = { "utf32", 0 };
static const char *const azMbAliasUtf16[]  = { "utf16", 0 };
static const char *const azMbAliasUtf7[]   = { "utf7", 0 };
static const char *const azMbAliasUtf7Imap[] = { "mUTF-7", 0 };
static const char *const azMbAliasSbWin1254[] = { "CP1254", "CP-1254", "WINDOWS-1254", 0 };
static const char *const azMbAliasSbIso8859_2[] = { "ISO8859-2", "latin2", 0 };
static const char *const azMbAliasSbIso8859_3[] = { "ISO8859-3", "latin3", 0 };
static const char *const azMbAliasSbIso8859_4[] = { "ISO8859-4", "latin4", 0 };
static const char *const azMbAliasSbIso8859_5[] = { "ISO8859-5", "cyrillic", 0 };
static const char *const azMbAliasSbIso8859_6[] = { "ISO8859-6", "arabic", 0 };
static const char *const azMbAliasSbIso8859_7[] = { "ISO8859-7", "greek", 0 };
static const char *const azMbAliasSbIso8859_8[] = { "ISO8859-8", "hebrew", 0 };
static const char *const azMbAliasSbIso8859_9[] = { "ISO8859-9", "latin5", 0 };
static const char *const azMbAliasSbIso8859_10[] = { "ISO8859-10", "latin6", 0 };
static const char *const azMbAliasSbIso8859_13[] = { "ISO8859-13", 0 };
static const char *const azMbAliasSbIso8859_14[] = { "ISO8859-14", "latin8", 0 };
static const char *const azMbAliasSbIso8859_15[] = { "ISO8859-15", 0 };
static const char *const azMbAliasSbIso8859_16[] = { "ISO8859-16", 0 };
static const char *const azMbAliasSbWin1251[] = { "CP1251", "CP-1251", "WINDOWS-1251", 0 };
static const char *const azMbAliasSbCP866[] = { "CP-866", "IBM866", "IBM-866", 0 };
static const char *const azMbAliasSbKoi8R[] = { "KOI8R", 0 };
static const char *const azMbAliasSbKoi8U[] = { "KOI8U", 0 };
static const char *const azMbAliasSbArmscii8[] = { "ArmSCII8", "ARMSCII-8", "ARMSCII8", 0 };
static const char *const azMbAliasSbCP850[] = { "CP-850", "IBM850", "IBM-850", 0 };
static const char *const azMbAliasNone[]   = { 0 };
static const struct MbEncName aMbEncName[] = {
	{ "UTF-8", MB_ENC_UTF8, azMbAliasUtf8 },
	{ "8bit", MB_ENC_LATIN1, azMbAlias8bit },
	{ "ISO-8859-1", MB_ENC_LATIN1, azMbAliasLatin1 },
	{ "ASCII", MB_ENC_ASCII, azMbAliasAscii },
	/* php's second spelling for this one is an ALIAS (`cp1252`), not a name:
	 * `1252` and `Windows1252` are neither, and stay refused (probed). */
	{ "Windows-1252", MB_ENC_CP1252, azMbAliasCp1252 }
#ifdef PH7_ENABLE_JIS
	/* Appended rather than slotted in beside the code sets they belong with:
	 * three parallel tables are indexed by this one's position, and a build
	 * without the JIS table has to lose the rows without renumbering the rest. */
	,{ "EUC-JP", MB_ENC_EUCJP, azMbAliasEucJp }
	,{ "SJIS", MB_ENC_SJIS, azMbAliasSjis }
#endif
	,{ "UCS-2", MB_ENC_UCS2, azMbAliasUcs2 }
	,{ "UCS-2BE", MB_ENC_UCS2BE, azMbAliasUcs2Be }
	,{ "UCS-2LE", MB_ENC_UCS2LE, azMbAliasUcs2Le }
	,{ "UCS-4", MB_ENC_UCS4, azMbAliasUcs4 }
	,{ "UCS-4BE", MB_ENC_UCS4BE, azMbAliasUcs4Be }
	,{ "UCS-4LE", MB_ENC_UCS4LE, azMbAliasUcs4Le }
	,{ "UTF-32", MB_ENC_UTF32, azMbAliasUtf32 }
	,{ "UTF-32BE", MB_ENC_UTF32BE, azMbAliasNone }
	,{ "UTF-32LE", MB_ENC_UTF32LE, azMbAliasNone }
	,{ "UTF-16", MB_ENC_UTF16, azMbAliasUtf16 }
	,{ "UTF-16BE", MB_ENC_UTF16BE, azMbAliasNone }
	,{ "UTF-16LE", MB_ENC_UTF16LE, azMbAliasNone }
	,{ "UTF-7", MB_ENC_UTF7, azMbAliasUtf7 }
	,{ "UTF7-IMAP", MB_ENC_UTF7IMAP, azMbAliasUtf7Imap }
	/* the single-byte table pages, in php's list order */
	,{ "Windows-1254", MB_ENC_SB_FIRST + 0, azMbAliasSbWin1254 }
	,{ "ISO-8859-2", MB_ENC_SB_FIRST + 1, azMbAliasSbIso8859_2 }
	,{ "ISO-8859-3", MB_ENC_SB_FIRST + 2, azMbAliasSbIso8859_3 }
	,{ "ISO-8859-4", MB_ENC_SB_FIRST + 3, azMbAliasSbIso8859_4 }
	,{ "ISO-8859-5", MB_ENC_SB_FIRST + 4, azMbAliasSbIso8859_5 }
	,{ "ISO-8859-6", MB_ENC_SB_FIRST + 5, azMbAliasSbIso8859_6 }
	,{ "ISO-8859-7", MB_ENC_SB_FIRST + 6, azMbAliasSbIso8859_7 }
	,{ "ISO-8859-8", MB_ENC_SB_FIRST + 7, azMbAliasSbIso8859_8 }
	,{ "ISO-8859-9", MB_ENC_SB_FIRST + 8, azMbAliasSbIso8859_9 }
	,{ "ISO-8859-10", MB_ENC_SB_FIRST + 9, azMbAliasSbIso8859_10 }
	,{ "ISO-8859-13", MB_ENC_SB_FIRST + 10, azMbAliasSbIso8859_13 }
	,{ "ISO-8859-14", MB_ENC_SB_FIRST + 11, azMbAliasSbIso8859_14 }
	,{ "ISO-8859-15", MB_ENC_SB_FIRST + 12, azMbAliasSbIso8859_15 }
	,{ "ISO-8859-16", MB_ENC_SB_FIRST + 13, azMbAliasSbIso8859_16 }
	,{ "Windows-1251", MB_ENC_SB_FIRST + 14, azMbAliasSbWin1251 }
	,{ "CP866", MB_ENC_SB_FIRST + 15, azMbAliasSbCP866 }
	,{ "KOI8-R", MB_ENC_SB_FIRST + 16, azMbAliasSbKoi8R }
	,{ "KOI8-U", MB_ENC_SB_FIRST + 17, azMbAliasSbKoi8U }
	,{ "ArmSCII-8", MB_ENC_SB_FIRST + 18, azMbAliasSbArmscii8 }
	,{ "CP850", MB_ENC_SB_FIRST + 19, azMbAliasSbCP850 }
#ifdef PH7_ENABLE_JIS
	/* the Korean pair, last for the reason the JIS rows give above */
	,{ "EUC-KR", MB_ENC_EUCKR, azMbAliasEucKr }
	,{ "UHC", MB_ENC_UHC, azMbAliasUhc }
	,{ "EUC-CN", MB_ENC_EUCCN, azMbAliasEucCn }
	,{ "CP936", MB_ENC_CP936, azMbAliasCp936 }
	,{ "GB18030", MB_ENC_GB18030, azMbAliasGb18030 }
	,{ "GB18030-2022", MB_ENC_GB18030_2022, azMbAliasNone }
	,{ "BIG-5", MB_ENC_BIG5, azMbAliasBig5 }
	,{ "CP950", MB_ENC_CP950, azMbAliasNone }
	,{ "JIS", MB_ENC_JIS, azMbAliasNone }
	,{ "ISO-2022-JP", MB_ENC_ISO2022JP, azMbAliasNone }
	,{ "HZ", MB_ENC_HZ, azMbAliasNone }
	,{ "ISO-2022-KR", MB_ENC_ISO2022KR, azMbAliasNone }
	,{ "CP932", MB_ENC_CP932, azMbAliasCp932 }
	,{ "SJIS-win", MB_ENC_SJISWIN, azMbAliasSjisWin }
	,{ "eucJP-win", MB_ENC_EUCJPWIN, azMbAliasEucJpWin }
	,{ "CP51932", MB_ENC_CP51932, azMbAliasCp51932 }
	,{ "ISO-2022-JP-MS", MB_ENC_ISO2022JPMS, azMbAliasJpms }
	,{ "CP50220", MB_ENC_CP50220, azMbAliasCp50220 }
	,{ "CP50221", MB_ENC_CP50221, azMbAliasNone }
	,{ "CP50222", MB_ENC_CP50222, azMbAliasNone }
	,{ "EUC-TW", MB_ENC_EUCTW, azMbAliasEucTw }
	,{ "EUC-JP-2004", MB_ENC_EUCJP2004, azMbAliasEucJp2004 }
	,{ "SJIS-2004", MB_ENC_SJIS2004, azMbAliasSjis2004 }
	,{ "ISO-2022-JP-2004", MB_ENC_ISO2022JP2004, azMbAliasNone }
	,{ "SJIS-mac", MB_ENC_SJISMAC, azMbAliasSjisMac }
	,{ "SJIS-Mobile#DOCOMO", MB_ENC_SJISDOCOMO, azMbAliasSjisDocomo }
	,{ "SJIS-Mobile#KDDI", MB_ENC_SJISKDDI, azMbAliasSjisKddi }
	,{ "SJIS-Mobile#SOFTBANK", MB_ENC_SJISSB, azMbAliasSjisSb }
	,{ "UTF-8-Mobile#DOCOMO", MB_ENC_U8MDOCOMO, azMbAliasU8mDocomo }
	,{ "UTF-8-Mobile#KDDI-A", MB_ENC_U8MKDDIA, azMbAliasNone }
	,{ "UTF-8-Mobile#KDDI-B", MB_ENC_U8MKDDIB, azMbAliasU8mKddiB }
	,{ "UTF-8-Mobile#SOFTBANK", MB_ENC_U8MSB, azMbAliasU8mSb }
	,{ "ISO-2022-JP-MOBILE#KDDI", MB_ENC_ISO2022JPKDDI, azMbAliasJpKddi }
#endif
	/* php's 7bit: ASCII under another name, its own MIME name, never a
	 * detection answer (as 8bit is never one) */
	,{ "7bit", MB_ENC_ASCII, azMbAliasNone }
};
/* Resolve an encoding name to an aMbEncName[] index, or -1 when it is outside
 * PHL's modelled set. The canonical name and every alias above, case-insensitive.
 *
 * NO whitespace is trimmed here, and that is php's line: a name is a name. Only a
 * STRING parsed as a comma-separated LIST trims its tokens (MbEncListBuild), which
 * is why `mb_convert_encoding($s, "UTF-8", " utf8")` works in php and
 * `mb_strlen($s, " utf8")` -- and the same list door given an ARRAY, `[" UTF-8"]` --
 * do not. Trimming here made all twelve single-encoding arguments permissive and
 * quoted the untrimmed token back in the list door's own diagnostic. */
static const char * MbPreferredMimeName(int iName);
static int MbEncodingNameId(const char *z,int n)
{
	int i;
	if( n < 1 ){
		return -1;
	}
	for( i = 0 ; i < (int)SX_ARRAYSIZE(aMbEncName) ; i++ ){
		const char *const *pz;
		int nName = (int)SyStrlen(aMbEncName[i].zName);
		if( n == nName && SyStrnicmp(z,aMbEncName[i].zName,(sxu32)n) == 0 ){
			return i;
		}
		for( pz = aMbEncName[i].azAlias ; *pz ; pz++ ){
			int nAlias = (int)SyStrlen(*pz);
			if( n == nAlias && SyStrnicmp(z,*pz,(sxu32)n) == 0 ){
				return i;
			}
		}
	}
	/* php's lookup also reads each encoding's MIME charset name, between the
	 * names and the aliases: SJIS's `Shift_JIS` and BIG-5's `BIG5` (CP950's
	 * too, but BIG-5 is met first) are names nothing else answers to */
	for( i = 0 ; i < (int)SX_ARRAYSIZE(aMbEncName) ; i++ ){
		const char *zMime = MbPreferredMimeName(i);
		if( zMime && n == (int)SyStrlen(zMime) && SyStrnicmp(z,zMime,(sxu32)n) == 0 ){
			return i;
		}
	}
	/* php also takes `UTF8` for `UTF-8`, which is not in its alias list: the name
	 * itself is matched with the hyphen ignored (`mb_encoding_aliases("UTF8")`
	 * answers, and does not list it). One name does this, so it is spelled out
	 * rather than made a rule. */
	if( n == 4 && SyStrnicmp(z,"UTF8",4) == 0 ){
		return 0;
	}
	return -1;
}
static const char * MbEncodingName(int iNameId)
{
	if( iNameId < 0 || iNameId >= (int)SX_ARRAYSIZE(aMbEncName) ){
		iNameId = 0;
	}
	return aMbEncName[iNameId].zName;
}
/* Resolve an encoding name to an MB_ENC_* id, or -1 when it is outside PHL's
 * modelled set. */
static int MbConvEncId(const char *z,int n)
{
	int iName = MbEncodingNameId(z,n);
	return iName < 0 ? -1 : aMbEncName[iName].iEnc;
}
/* How a substitution is written. The code point it uses is a separate value,
 * which is php's own split: mb_substitute_character("long") leaves the code
 * point where it was, and an ERROR character still takes that code point
 * because "long" has nothing to spell out for it. */
#define MB_SUBST_CHAR    0
#define MB_SUBST_NONE    1
#define MB_SUBST_LONG    2
#define MB_SUBST_ENTITY  3
/* --- ISO-2022-JP and JIS ------------------------------------------------ */
#define MB_JS_ASCII  1
#define MB_JS_ROMAN  2
#define MB_JS_KANA   3
#define MB_JS_0208   4
#define MB_JS_0212   5
#define MB_JS_UDC    6
#define MB_JS_J4P1   7   /* ISO-2022-JP-2004's JIS X 0213 planes */
#define MB_JS_J4P2   8
#define MB_J4_CELL   0x80000000u   /* a JIS X 0213 pair cell on its way to the writer */
/* A JIS X 0208 (or 0212) pair as its EUC-JP spelling reads it: php's tables
 * for the two are one. */
static sxu32 MbJis2022Pair(int iState,unsigned int c,unsigned int c2)
{
#ifdef PH7_ENABLE_JIS
	unsigned char z[3];
	sxu32 nLen;
	if( iState == MB_JS_0208 ){
		z[0] = (unsigned char)(c | 0x80);
		z[1] = (unsigned char)(c2 | 0x80);
		return MbJisDecode(z,2,MB_ENC_EUCJP,&nLen);
	}
	z[0] = 0x8F;
	z[1] = (unsigned char)(c | 0x80);
	z[2] = (unsigned char)(c2 | 0x80);
	return MbJisDecode(z,3,MB_ENC_EUCJP,&nLen);
#else
	SXUNUSED(iState); SXUNUSED(c); SXUNUSED(c2);
	return MB_BAD_CODE;
#endif
}
/* php's ISO-2022-JP decoder, JIS's too: an escape it does not know is an error
 * and its bytes after ESC are read again as text; Shift Out/In switch to the
 * katakana half and back; JIS X 0201's Roman half reads 0x5C and 0x7E as the yen
 * sign and the overline; a byte 0xA1..0xDF is a katakana in any state. */
/* A CP5022x pair: CP932's cell for the JIS row and cell -- reaching the
 * private-use and IBM rows past row 94 -- but JIS X 0208's own reading where
 * CP932 reads a fullwidth form; JIS X 0212's pair as EUC-JP reads it. */
static sxu32 MbCp5022xPair(int iState,unsigned int c,unsigned int c2)
{
#ifdef PH7_ENABLE_JIS
	int iRow = (int)c - 0x20,iCell = (int)c2 - 0x20,sl,st;
	sxu32 cp;
	if( iState != MB_JS_0208 ){
		return c <= 0x7E ? MbJis2022Pair(MB_JS_0212,c,c2) : MB_BAD_CODE;
	}
	sl = (iRow + 1) / 2 + (iRow <= 62 ? 0x80 : 0xC0);
	st = (iRow & 1) ? (iCell + 0x3F >= 0x7F ? iCell + 0x40 : iCell + 0x3F) : iCell + 0x9E;
	if( PH7_Cp932OverToUni(sl,st) ){
		return MbJis2022Pair(MB_JS_0208,c,c2);
	}
	cp = PH7_Cp932Cell(sl,st);
	return cp ? cp : MB_BAD_CODE;
#else
	SXUNUSED(iState); SXUNUSED(c); SXUNUSED(c2);
	return MB_BAD_CODE;
#endif
}
static void MbJis2022Decode(const unsigned char *z,sxu32 n,int iEnc,MbCodeSink xSink,void *pArg)
{
	sxu32 p = 0;
	int iState = MB_JS_ASCII,bCp = MbEncIsCp5022x(iEnc);
	while( p < n ){
		unsigned int c = z[p++],c2,c3;
		if( c == 0x1B ){
			if( n - p < 2 ){
				xSink(pArg,MB_BAD_CODE);
				if( p != n && (z[p] == '$' || z[p] == '(') ){
					p++;
				}
				continue;
			}
			c2 = z[p++];
			if( c2 == '$' ){
				c3 = z[p++];
				if( c3 == '@' || c3 == 'B' ){
					iState = MB_JS_0208;
				}else if( c3 == '(' ){
					unsigned int c4;
					if( p == n ){
						xSink(pArg,MB_BAD_CODE);
						break;
					}
					c4 = z[p++];
					if( c4 == '@' || c4 == 'B' ){
						iState = MB_JS_0208;
					}else if( c4 == 'D' ){
						iState = MB_JS_0212;
					}else{
						xSink(pArg,MB_BAD_CODE);
						xSink(pArg,'$');
						xSink(pArg,'(');
						p--;
					}
				}else{
					xSink(pArg,MB_BAD_CODE);
					xSink(pArg,'$');
					p--;
				}
			}else if( c2 == '(' ){
				c3 = z[p++];
				if( c3 == 'B' || c3 == 'H' ){
					iState = MB_JS_ASCII;
				}else if( c3 == 'J' ){
					iState = MB_JS_ROMAN;
				}else if( c3 == 'I' ){
					iState = MB_JS_KANA;
				}else{
					xSink(pArg,MB_BAD_CODE);
					xSink(pArg,'(');
					p--;
				}
			}else{
				xSink(pArg,MB_BAD_CODE);
				p--;
			}
		}else if( c == 0x0E ){
			iState = MB_JS_KANA;
		}else if( c == 0x0F ){
			iState = MB_JS_ASCII;
		}else if( iState == MB_JS_ROMAN && (c == 0x5C || c == 0x7E) ){
			xSink(pArg,c == 0x5C ? 0xA5 : 0x203E);
		}else if( iState == MB_JS_KANA && c > 0x20 && c < 0x60 ){
			xSink(pArg,0xFF40 + c);
		}else if( iState >= MB_JS_0208 && c > 0x20 && (bCp ? c <= 0x97 : c < 0x7F) ){
			if( p == n ){
				xSink(pArg,MB_BAD_CODE);
				break;
			}
			c2 = z[p++];
			xSink(pArg,(c2 > 0x20 && c2 < 0x7F) ? (bCp ? MbCp5022xPair(iState,c,c2) : MbJis2022Pair(iState,c,c2)) : MB_BAD_CODE);
		}else if( c < 0x80 ){
			xSink(pArg,c);
		}else if( c >= 0xA1 && c <= 0xDF ){
			xSink(pArg,0xFEC0 + c);
		}else{
			xSink(pArg,MB_BAD_CODE);
		}
	}
}
/* php's ISO-2022-KR decoder: a KS X 1001 pair reads as php's UHC cell, but
 * for the euro and registered signs php leaves out of row 0x22, row 0x49 and
 * past 0x7D; an escape other than `ESC $ ) C` is an error, the bytes after a
 * byte that is not `$` or `)` read again. */
static void MbKr2022Decode(const unsigned char *z,sxu32 n,MbCodeSink xSink,void *pArg)
{
	sxu32 p = 0;
	int bKs = 0;
	while( p < n ){
		unsigned int c = z[p++],c2,c3,c4;
		if( c == 0x1B ){
			if( n - p < 3 ){
				xSink(pArg,MB_BAD_CODE);
				if( p < n && z[p++] == '$' ){
					if( p < n ){
						p++;
					}
				}
				continue;
			}
			c2 = z[p++];
			c3 = z[p++];
			c4 = z[p++];
			if( c2 == '$' && c3 == ')' && c4 == 'C' ){
				bKs = 0;
			}else{
				if( c3 != ')' ){
					p--;
					if( c2 != '$' ){
						p--;
					}
				}
				xSink(pArg,MB_BAD_CODE);
			}
		}else if( c == 0x0F ){
			bKs = 0;
		}else if( c == 0x0E ){
			bKs = 1;
		}else if( c >= 0x21 && c <= 0x7E && bKs ){
			sxu32 cp = MB_BAD_CODE;
			if( p == n ){
				xSink(pArg,MB_BAD_CODE);
				break;
			}
			c2 = z[p++];
			if( c2 < 0x21 || c2 > 0x7E ){
				xSink(pArg,MB_BAD_CODE);
				continue;
			}
#ifdef PH7_ENABLE_JIS
			if( !(c == 0x22 && c2 > 0x65) && c != 0x49 && c <= 0x7D ){
				unsigned char zk[2];
				sxu32 nLen;
				zk[0] = (unsigned char)(c | 0x80);
				zk[1] = (unsigned char)(c2 | 0x80);
				cp = MbKrDecode(zk,2,MB_ENC_EUCKR,&nLen);
			}
#endif
			xSink(pArg,cp);
		}else if( c < 0x80 && !bKs ){
			xSink(pArg,c);
		}else{
			xSink(pArg,MB_BAD_CODE);
		}
	}
}
/* A GB 2312 pair as HZ reads it: EUC-CN's cell, but 0x212C the parallel sign. */
static sxu32 MbHzPair(unsigned int c,unsigned int c2)
{
#ifdef PH7_ENABLE_JIS
	unsigned char zk[2];
	sxu32 nLen;
	if( c == 0x21 && c2 == 0x2C ){
		return 0x2225;
	}
	zk[0] = (unsigned char)(c | 0x80);
	zk[1] = (unsigned char)(c2 | 0x80);
	return MbJisDecode(zk,2,MB_ENC_EUCCN,&nLen);
#else
	SXUNUSED(c); SXUNUSED(c2);
	return MB_BAD_CODE;
#endif
}
/* php's HZ decoder: `~{` and `~}` shift, `~~` is a tilde in ASCII, `~` before
 * a newline is nothing; a lead of GB 2312's rows takes the next byte. */
static void MbHzDecode(const unsigned char *z,sxu32 n,MbCodeSink xSink,void *pArg)
{
	sxu32 p = 0;
	int bGb = 0;
	while( p < n ){
		unsigned int c = z[p++],c2;
		if( c == '~' ){
			if( p == n ){
				break;
			}
			c2 = z[p++];
			if( c2 == '}' && bGb ){
				bGb = 0;
			}else if( c2 == '{' && !bGb ){
				bGb = 1;
			}else if( c2 == '~' && !bGb ){
				xSink(pArg,'~');
			}else if( c2 != '\n' ){
				xSink(pArg,MB_BAD_CODE);
			}
		}else if( ((c > 0x20 && c <= 0x29) || (c >= 0x30 && c <= 0x77)) && p < n && bGb ){
			c2 = z[p++];
			xSink(pArg,(c2 > 0x20 && c2 < 0x7F) ? MbHzPair(c,c2) : MB_BAD_CODE);
		}else if( c < 0x80 && !bGb ){
			xSink(pArg,c);
		}else{
			xSink(pArg,MB_BAD_CODE);
		}
	}
}
/* php's ISO-2022-JP-MS decoder: an escape it does not know is an error and
 * ends the bytes it read, but for a third byte after ESC that is neither `$`
 * nor `(`, which is read again; a truncated escape ends the text. */
static void MbJpmsDecode(const unsigned char *z,sxu32 n,MbCodeSink xSink,void *pArg)
{
	sxu32 p = 0;
	int iState = MB_JS_ASCII;
	while( p < n ){
		unsigned int c = z[p++],c2,c3;
		if( c == 0x1B ){
			if( n - p < 2 ){
				xSink(pArg,MB_BAD_CODE);
				break;
			}
			c2 = z[p++];
			c3 = z[p++];
			if( c2 == '$' ){
				if( c3 == '@' || c3 == 'B' ){
					iState = MB_JS_0208;
				}else if( c3 == '(' && p < n ){
					unsigned int c4 = z[p++];
					if( c4 == '@' || c4 == 'B' ){
						iState = MB_JS_0208;
					}else if( c4 == '?' ){
						iState = MB_JS_UDC;
					}else{
						xSink(pArg,MB_BAD_CODE);
					}
				}else{
					xSink(pArg,MB_BAD_CODE);
				}
			}else if( c2 == '(' ){
				if( c3 == 'B' || c3 == 'J' ){
					iState = MB_JS_ASCII;
				}else if( c3 == 'I' ){
					iState = MB_JS_KANA;
				}else{
					xSink(pArg,MB_BAD_CODE);
				}
			}else{
				p--;
				xSink(pArg,MB_BAD_CODE);
			}
		}else if( iState == MB_JS_KANA && c >= 0x21 && c <= 0x5F ){
			xSink(pArg,0xFF40 + c);
		}else if( (iState == MB_JS_0208 || iState == MB_JS_UDC) && c >= 0x21 && c <= 0x7F ){
			sxu32 cp = 0;
			if( p == n ){
				xSink(pArg,MB_BAD_CODE);
				break;
			}
			c2 = z[p++];
			if( c2 >= 0x21 && c2 <= 0x7E ){
				if( iState == MB_JS_0208 ){
#ifdef PH7_ENABLE_JIS
					cp = PH7_Cp51932Cell((int)(c | 0x80),(int)(c2 | 0x80));
#endif
				}else if( c <= 0x34 ){
					cp = 0xE000 + (c - 0x21) * 94 + c2 - 0x21;
				}
			}
			xSink(pArg,cp ? cp : MB_BAD_CODE);
		}else if( c <= 0x7F ){
			xSink(pArg,c);
		}else if( c >= 0xA1 && c <= 0xDF ){
			xSink(pArg,0xFEC0 + c);
		}else{
			xSink(pArg,MB_BAD_CODE);
		}
	}
}
static void MbBadFlagSink(void *pArg,sxu32 cp)
{
	if( cp == MB_BAD_CODE ){
		*(int *)pArg = 1;
	}
}
#ifdef PH7_ENABLE_JIS
/* ISO-2022-JP-2004: linear cell L's two bytes and the plane they are in. */
static int MbJ4IsoBytes(int L,unsigned char *zOut)
{
	int r = L / 94;
	zOut[1] = (unsigned char)(0x21 + L % 94);
	if( r < 94 ){
		zOut[0] = (unsigned char)(0x21 + r);
		return MB_JS_J4P1;
	}
	zOut[0] = (unsigned char)(0x20 + aMbJ4P2[r - 94]);
	return MB_JS_J4P2;
}
/* Does a mark follow cp into a pair cell? */
static int MbJ2004IsBase(sxu32 cp)
{
	int k;
	for( k = 0 ; k < PH7_MB_J4_NPAIR ; k++ ){
		if( aMbJ4Pair[3 * k] == cp ){
			return 1;
		}
	}
	return 0;
}
/* php's decoder: an escape short of its bytes ends the input as one error,
 * an unknown one is an error of its bytes (the third given back when the
 * second is neither `$` nor `(`), a pair's bad second byte is taken with it. */
static void MbJ4IsoDecode(const unsigned char *z,sxu32 n,MbCodeSink xSink,void *pArg)
{
	sxu32 p = 0;
	int iState = MB_JS_ASCII;
	while( p < n ){
		unsigned int c = z[p++],c2,c3;
		if( c >= 0x80 ){
			xSink(pArg,MB_BAD_CODE);
		}else if( c == 0x1B ){
			if( n - p < 2 ){
				xSink(pArg,MB_BAD_CODE);
				return;
			}
			c2 = z[p++];
			c3 = z[p++];
			if( c2 == '$' && c3 == 'B' ){
				iState = MB_JS_0208;
			}else if( c2 == '$' && c3 == '(' ){
				if( p == n ){
					xSink(pArg,MB_BAD_CODE);
					return;
				}
				c3 = z[p++];
				if( c3 == 'Q' ){
					iState = MB_JS_J4P1;
				}else if( c3 == 'P' ){
					iState = MB_JS_J4P2;
				}else{
					xSink(pArg,MB_BAD_CODE);
				}
			}else if( c2 == '(' && c3 == 'B' ){
				iState = MB_JS_ASCII;
			}else{
				if( c2 != '$' && c2 != '(' ){
					p--;
				}
				xSink(pArg,MB_BAD_CODE);
			}
		}else if( iState != MB_JS_ASCII && c > 0x20 && c < 0x7F ){
			sxu32 cp1 = MB_BAD_CODE,cp2 = 0;
			int L = -1;
			if( p == n ){
				xSink(pArg,MB_BAD_CODE);
				return;
			}
			c2 = z[p++];
			if( c2 < 0x21 || c2 > 0x7E ){
				xSink(pArg,MB_BAD_CODE);
				continue;
			}
			if( iState == MB_JS_0208 ){
				cp1 = MbJis2022Pair(MB_JS_0208,c,c2);
			}else{
				if( iState == MB_JS_J4P1 ){
					L = (int)(c - 0x21) * 94 + (int)(c2 - 0x21);
				}else{
					int r = MbJ2004P2Row((int)c - 0x20);
					L = r < 0 ? -1 : r * 94 + (int)(c2 - 0x21);
				}
				if( L < 0 || MbJ2004Cell(L,&cp1,&cp2) == 0 ){
					cp1 = MB_BAD_CODE;
					cp2 = 0;
				}
			}
			xSink(pArg,cp1);
			if( cp2 ){
				xSink(pArg,cp2);
			}
		}else{
			xSink(pArg,c);
		}
	}
}
#endif
#ifdef PH7_ENABLE_JIS
#include "builtin_mb_kddi_jis.h"
/* ISO-2022-JP-MOBILE#KDDI's kuten s (from 0): its characters into aCp, their
 * count -- the difference table, else CP932's twin cell. */
static int MbKjCell(int s,sxu32 *aCp)
{
	int iLo = 0,iHi = PH7_MB_KJ_NDEC - 1,r,c;
	unsigned char z[2];
	sxu32 nLen;
	aCp[0] = MB_BAD_CODE;
	if( s < 0 || s >= 94 * 94 ){
		return 1;
	}
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		if( aMbKjDec[4 * iMid] == (sxu32)s ){
			if( aMbKjDec[4 * iMid + 1] == 0 ){
				return 1;
			}
			aCp[0] = aMbKjDec[4 * iMid + 2];
			aCp[1] = aMbKjDec[4 * iMid + 3];
			return (int)aMbKjDec[4 * iMid + 1];
		}
		if( aMbKjDec[4 * iMid] < (sxu32)s ){
			iLo = iMid + 1;
		}else{
			iHi = iMid - 1;
		}
	}
	r = s / 94;
	c = s % 94;
	z[0] = (unsigned char)((r >> 1) + (r < 62 ? 0x81 : 0xC1));
	z[1] = (unsigned char)((r & 1) ? 0x9F + c : 0x40 + c + (c >= 0x3F ? 1 : 0));
	aCp[0] = MbJisDecode(z,2,MB_ENC_CP932,&nLen);
	return 1;
}
/* One character alone: its set (MB_JS_ASCII, _KANA, _0208; 0 for none) and bytes. */
static int MbKjOne(sxu32 cp,unsigned char *zOut)
{
	int iLo = 0,iHi = PH7_MB_KJ_NENC - 1,nb;
	unsigned char e[4];
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		if( aMbKjEnc[2 * iMid] == cp ){
			sxu32 v = aMbKjEnc[2 * iMid + 1];
			int k = (int)(v >> 16);
			if( k == MB_JS_0208 ){
				zOut[0] = (unsigned char)((v >> 8) & 0xFF);
				zOut[1] = (unsigned char)(v & 0xFF);
			}else{
				zOut[0] = (unsigned char)(v & 0xFF);
			}
			return k;
		}
		if( aMbKjEnc[2 * iMid] < cp ){
			iLo = iMid + 1;
		}else{
			iHi = iMid - 1;
		}
	}
	if( cp == MB_BAD_CODE ){
		return 0;
	}
	nb = MbJisEncode(cp,MB_ENC_CP932,e);
	if( nb == 1 ){
		if( e[0] < 0x80 ){
			zOut[0] = e[0];
			return MB_JS_ASCII;
		}
		if( e[0] >= 0xA1 && e[0] <= 0xDF ){
			zOut[0] = (unsigned char)(e[0] & 0x7F);
			return MB_JS_KANA;
		}
		return 0;
	}
	if( nb == 2 ){
		int r = (e[0] <= 0x9F ? e[0] - 0x81 : e[0] - 0xC1) * 2,c;
		if( e[1] >= 0x9F ){
			r++;
			c = e[1] - 0x9F;
		}else{
			c = e[1] - 0x40 - (e[1] > 0x7F ? 1 : 0);
		}
		if( r >= 94 ){
			return 0;
		}
		zOut[0] = (unsigned char)(0x21 + r);
		zOut[1] = (unsigned char)(0x21 + c);
		return MB_JS_0208;
	}
	return 0;
}
/* The keycap or flag cell aCp[i] and aCp[i + 1] make, 0 for none (php's
 * look-ahead stops at the end of its chunk, nEnd). */
static sxu32 MbKjGlue(const sxu32 *aCp,sxu32 i,sxu32 nEnd)
{
	sxu32 w = aCp[i],w2;
	int k;
	if( i + 1 >= nEnd ){
		return 0;
	}
	w2 = aCp[i + 1];
	if( w == '#' || (w >= '0' && w <= '9') ){
		return w2 == 0x20E3 ? aMbKjKey[w == '#' ? 0 : w - '0' + 1] : 0;
	}
	if( w >= 0x1F1A5 + 'C' && w <= 0x1F1A5 + 'U' && w2 >= 0x1F1A5 + 'B' && w2 <= 0x1F1A5 + 'U' ){
		for( k = 0 ; k < PH7_MB_KJ_NFLAG ; k++ ){
			if( aMbKjFlag[3 * k] == w && aMbKjFlag[3 * k + 1] == w2 ){
				return aMbKjFlag[3 * k + 2];
			}
		}
	}
	return 0;
}
/* php's decoder: an escape short of its bytes ends the input as one error. */
static void MbKjDecode(const unsigned char *z,sxu32 n,MbCodeSink xSink,void *pArg)
{
	sxu32 p = 0;
	int iState = MB_JS_ASCII;
	while( p < n ){
		unsigned int c = z[p++],c2,c3;
		if( c == 0x1B ){
			if( n - p < 2 ){
				xSink(pArg,MB_BAD_CODE);
				return;
			}
			c2 = z[p++];
			c3 = z[p++];
			if( c2 == '$' ){
				if( c3 == '@' || c3 == 'B' ){
					iState = MB_JS_0208;
				}else if( c3 == '(' ){
					if( p == n ){
						xSink(pArg,MB_BAD_CODE);
						return;
					}
					c3 = z[p++];
					if( c3 == '@' || c3 == 'B' ){
						iState = MB_JS_0208;
					}else{
						xSink(pArg,MB_BAD_CODE);
					}
				}else{
					xSink(pArg,MB_BAD_CODE);
				}
			}else if( c2 == '(' ){
				if( c3 == 'B' || c3 == 'J' ){
					iState = MB_JS_ASCII;
				}else if( c3 == 'I' ){
					iState = MB_JS_KANA;
				}else{
					xSink(pArg,MB_BAD_CODE);
				}
			}else{
				p--;
				xSink(pArg,MB_BAD_CODE);
			}
		}else if( iState == MB_JS_KANA && c >= 0x21 && c <= 0x5F ){
			xSink(pArg,0xFF40 + c);
		}else if( iState == MB_JS_0208 && c >= 0x21 && c <= 0x7F ){
			sxu32 aCp[2];
			int k,nc;
			if( p == n ){
				xSink(pArg,MB_BAD_CODE);
				return;
			}
			c2 = z[p++];
			if( c2 < 0x21 || c2 > 0x7E ){
				xSink(pArg,MB_BAD_CODE);
				continue;
			}
			nc = MbKjCell((int)(c - 0x21) * 94 + (int)(c2 - 0x21),aCp);
			for( k = 0 ; k < nc ; k++ ){
				xSink(pArg,aCp[k]);
			}
		}else if( c <= 0x7F ){
			xSink(pArg,c);
		}else if( c >= 0xA1 && c <= 0xDF ){
			xSink(pArg,0xFEC0 + c);
		}else{
			xSink(pArg,MB_BAD_CODE);
		}
	}
}
#endif
/* php's mb_check_encoding() for the two: stricter than the decoder -- every
 * escape must be one the encoding knows, Shift Out/In must pair up (and are
 * none of ISO-2022-JP's), and the string must end back in ASCII. */
static int MbJis2022Valid(const unsigned char *z,sxu32 n,int iEnc)
{
	sxu32 p = 0;
	int iState = MB_JS_ASCII,bJis = iEnc == MB_ENC_JIS,bSo = 0;
	if( iEnc == MB_ENC_ISO2022KR || iEnc == MB_ENC_HZ || iEnc == MB_ENC_ISO2022JPMS || MbEncIsCp5022x(iEnc) || iEnc == MB_ENC_ISO2022JP2004 || iEnc == MB_ENC_ISO2022JPKDDI ){
		/* no check of their own: valid is what decodes without an error */
		int bBad = 0;
		MbStatefulDecode(z,n,iEnc,MbBadFlagSink,&bBad);
		return !bBad;
	}
	while( p < n ){
		unsigned int c = z[p++],c2,c3;
		if( c == 0x1B ){
			if( bSo || n - p < 2 ){
				return 0;
			}
			c2 = z[p++];
			c3 = z[p++];
			if( c2 == '$' ){
				if( c3 == '@' || c3 == 'B' ){
					iState = MB_JS_0208;
				}else if( c3 == '(' && bJis ){
					if( p == n ){
						return 0;
					}
					c3 = z[p++];
					if( c3 == '@' || c3 == 'B' ){
						iState = MB_JS_0208;
					}else if( c3 == 'D' ){
						iState = MB_JS_0212;
					}else{
						return 0;
					}
				}else{
					return 0;
				}
			}else if( c2 == '(' ){
				if( c3 == 'B' || (bJis && c3 == 'H') ){
					iState = MB_JS_ASCII;
				}else if( c3 == 'J' ){
					iState = MB_JS_ROMAN;
				}else if( c3 == 'I' && bJis ){
					iState = MB_JS_KANA;
				}else{
					return 0;
				}
			}else{
				return 0;
			}
		}else if( c == 0x0E || c == 0x0F ){
			if( !bJis || (c == 0x0E ? (bSo || iState != MB_JS_ASCII) : !bSo) ){
				return 0;
			}
			bSo = c == 0x0E;
		}else if( !bSo && iState >= MB_JS_0208 && c > 0x20 && c < 0x7F ){
			if( p == n ){
				return 0;
			}
			c2 = z[p++];
			if( c2 <= 0x20 || c2 >= 0x7F || MbJis2022Pair(iState,c,c2) == MB_BAD_CODE ){
				return 0;
			}
		}else if( c >= 0x80 && !(bJis && c >= 0xA1 && c <= 0xDF) ){
			return 0;
		}
	}
	return iState == MB_JS_ASCII && !bSo;
}
/* The set and the bytes cp is written as: MB_JS_* (0 for none) and one byte, or
 * a pair for the two JIS X 0208/0212 states. */
static int MbJis2022Cell(sxu32 cp,int iEnc,unsigned char *zOut)
{
#ifdef PH7_ENABLE_JIS
	if( iEnc == MB_ENC_ISO2022KR ){
		/* php's UHC cell when it is a KS X 1001 one; else the code point
		 * itself, which php writes as a "pair" when it falls in 0x2121..0x8080 */
		unsigned char e[4];
		sxu32 s = cp;
		if( cp < 0x80 ){
			zOut[0] = (unsigned char)cp;
			return MB_JS_ASCII;
		}
		if( MbKrEncode(cp,MB_ENC_UHC,e) == 2 && e[0] >= 0xA1 && e[1] >= 0xA1 ){
			s = ((sxu32)(e[0] & 0x7F) << 8) | (e[1] & 0x7F);
		}
		if( (s >= 0x80 && s < 0x2121) || s > 0x8080 ){
			return 0;
		}
		zOut[0] = (unsigned char)(s >> 8);
		zOut[1] = (unsigned char)(s & 0xFF);
		return MB_JS_0208;
	}
	if( MbEncIsCp5022x(iEnc) ){
		/* php's lookup: JIS X 0208 as EUC-JP writes it, the Roman half's yen
		 * sign and overline, katakana, the private-use rows past 94 in the
		 * JIS X 0208 set, then NEC's row 13 and NEC's copy of IBM's */
		unsigned char e[4];
		int iByte,l,t,k;
		if( cp < 0x80 ){
			zOut[0] = (unsigned char)cp;
			return MB_JS_ASCII;
		}
		if( cp == 0xA5 || cp == 0x203E ){
			zOut[0] = cp == 0xA5 ? 0x5C : 0x7E;
			return MB_JS_ROMAN;
		}
		if( PH7_JisX0201KanaFromUni(cp,&iByte) ){
			zOut[0] = (unsigned char)(iByte & 0x7F);
			return MB_JS_KANA;
		}
		if( cp >= 0xE000 && cp <= 0xE757 ){
			zOut[0] = (unsigned char)((cp - 0xE000) / 94 + 0x7F);
			zOut[1] = (unsigned char)((cp - 0xE000) % 94 + 0x21);
			return MB_JS_0208;
		}
		if( cp == 0xAF ){
			zOut[0] = 0x21; zOut[1] = 0x31;
			return MB_JS_0208;
		}
		if( MbJisEncode(cp,MB_ENC_EUCJP,e) == 2 && e[0] != 0x8E ){
			zOut[0] = (unsigned char)(e[0] & 0x7F);
			zOut[1] = (unsigned char)(e[1] & 0x7F);
			return MB_JS_0208;
		}
		if( PH7_NecRow13FromUni(cp,&k) ){
			zOut[0] = 0x2D;
			zOut[1] = (unsigned char)(0x21 + k);
			return MB_JS_0208;
		}
		if( PH7_Cp51932NecIbmFromUni(cp,&l,&t) ){
			zOut[0] = (unsigned char)(l & 0x7F);
			zOut[1] = (unsigned char)(t & 0x7F);
			return MB_JS_0208;
		}
		return 0;
	}
	if( iEnc == MB_ENC_ISO2022JPMS ){
		/* CP51932's cells, katakana, and the private-use area's own set */
		unsigned char e[4];
		int iByte;
		if( cp < 0x80 ){
			zOut[0] = (unsigned char)cp;
			return MB_JS_ASCII;
		}
		if( PH7_JisX0201KanaFromUni(cp,&iByte) ){
			zOut[0] = (unsigned char)(iByte & 0x7F);
			return MB_JS_KANA;
		}
		if( cp >= 0xE000 && cp < 0xE000 + 20 * 94 ){
			zOut[0] = (unsigned char)((cp - 0xE000) / 94 + 0x21);
			zOut[1] = (unsigned char)((cp - 0xE000) % 94 + 0x21);
			return MB_JS_UDC;
		}
		if( MbJisEncode(cp,MB_ENC_CP51932,e) == 2 && e[0] >= 0xA1 ){
			zOut[0] = (unsigned char)(e[0] & 0x7F);
			zOut[1] = (unsigned char)(e[1] & 0x7F);
			return MB_JS_0208;
		}
		return 0;
	}
	if( iEnc == MB_ENC_ISO2022JPKDDI ){
		return MbKjOne(cp,zOut);
	}
	if( iEnc == MB_ENC_ISO2022JP2004 ){
		/* EUC-JP-2004's lookup, its yen sign and overline as the ASCII bytes */
		int L;
		if( cp < 0x80 ){
			zOut[0] = (unsigned char)cp;
			return MB_JS_ASCII;
		}
		L = MbJ2004Lookup(cp,MB_ENC_EUCJP2004);
		if( L < 0 ){
			return 0;
		}
		if( L >= 0x10000 ){
			zOut[0] = (unsigned char)(L & 0xFF);
			return MB_JS_ASCII;
		}
		return MbJ4IsoBytes(L,zOut);
	}
	if( iEnc == MB_ENC_HZ ){
		unsigned char e[4];
		if( cp < 0x80 ){
			zOut[0] = (unsigned char)cp;
			return MB_JS_ASCII;
		}
		if( cp != 0x2016 && MbJisEncode(cp,MB_ENC_EUCCN,e) == 2 ){
			zOut[0] = (unsigned char)(e[0] & 0x7F);
			zOut[1] = (unsigned char)(e[1] & 0x7F);
			return MB_JS_0208;
		}
		return 0;
	}
#endif
	if( cp < 0x80 ){
		zOut[0] = (unsigned char)cp;
		return MB_JS_ASCII;
	}
	if( cp == 0xA5 || (cp == 0x203E && iEnc == MB_ENC_JIS) ){
		zOut[0] = cp == 0xA5 ? 0x5C : 0x7E;
		return MB_JS_ROMAN;
	}
#ifdef PH7_ENABLE_JIS
	{
		unsigned char e[4];
		int n;
		if( cp == 0xAF ){
			/* the macron into the fullwidth macron's cell, not JIS X 0212's */
			zOut[0] = 0x21;
			zOut[1] = 0x31;
			return MB_JS_0208;
		}
		n = MbJisEncode(cp,MB_ENC_EUCJP,e);
		if( n == 2 && e[0] != 0x8E ){
			zOut[0] = (unsigned char)(e[0] & 0x7F);
			zOut[1] = (unsigned char)(e[1] & 0x7F);
			return MB_JS_0208;
		}
		if( iEnc == MB_ENC_JIS && n == 2 ){
			zOut[0] = (unsigned char)(e[1] & 0x7F);
			return MB_JS_KANA;
		}
		if( iEnc == MB_ENC_JIS && n == 3 ){
			zOut[0] = (unsigned char)(e[1] & 0x7F);
			zOut[1] = (unsigned char)(e[2] & 0x7F);
			return MB_JS_0212;
		}
	}
#endif
	return 0;
}
typedef struct mb_jis_out mb_jis_out;
struct mb_jis_out {   /* the ISO-2022-JP writer: the set it is shifted into */
	SyBlob *pOut;
	int iEnc;
	int iState;
};
/* ISO-2022-KR's designator, written once a text has any character in it. */
#define MB_KR_HEADER 0x100
static void MbShiftedBegin(mb_jis_out *p)
{
	if( p->iEnc == MB_ENC_ISO2022KR && !(p->iState & MB_KR_HEADER) ){
		SyBlobAppend(p->pOut,"\033$)C",4);
		p->iState |= MB_KR_HEADER;
	}
}
#ifdef PH7_ENABLE_JIS
/* ISO-2022-JP-2004's writer. A pair cell arrives as MB_J4_CELL | L: the
 * pairing is decided on the characters, before an unwritable mark alone
 * becomes the substitute (MbJ2004Write). */
static void MbJ4IsoSet(mb_jis_out *p,int k,const unsigned char *z)
{
	if( k != (p->iState & 0xFF) ){
		SyBlobAppend(p->pOut,k == MB_JS_ASCII ? "\033(B" : k == MB_JS_J4P1 ? "\033$(Q" : "\033$(P",k == MB_JS_ASCII ? 3 : 4);
		p->iState = (p->iState & ~0xFF) | k;
	}
	SyBlobAppend(p->pOut,z,k == MB_JS_ASCII ? 1 : 2);
}
static void MbJ4IsoOne(mb_jis_out *p,sxu32 cp)
{
	unsigned char z[2];
	int k = MbJis2022Cell(cp,MB_ENC_ISO2022JP2004,z);
	if( k == 0 ){
		k = MB_JS_ASCII;
		z[0] = '?';
	}
	MbJ4IsoSet(p,k,z);
}
static void MbJ4IsoPut(mb_jis_out *p,sxu32 cp)
{
	if( cp & MB_J4_CELL ){
		unsigned char z[2];
		int k = MbJ4IsoBytes((int)(cp & 0xFFFF),z);
		MbJ4IsoSet(p,k,z);
		return;
	}
	MbJ4IsoOne(p,cp);
}
#endif
static void MbJis2022Put(mb_jis_out *p,sxu32 cp)
{
	static const char *const azShift[] = { 0, "\033(B", "\033(J", "\033(I", "\033$B", "\033$(D", "\033$(?" };
	unsigned char z[2];
	int k;
#ifdef PH7_ENABLE_JIS
	if( p->iEnc == MB_ENC_ISO2022JP2004 ){
		MbJ4IsoPut(p,cp);
		return;
	}
	if( p->iEnc == MB_ENC_ISO2022JPKDDI && (cp & MB_J4_CELL) ){
		/* a keycap or flag cell, glued before the substitution */
		z[0] = (unsigned char)((cp >> 8) & 0xFF);
		z[1] = (unsigned char)(cp & 0xFF);
		k = MB_JS_0208;
	}else
#endif
	k = MbJis2022Cell(cp,p->iEnc,z);
	if( k == 0 ){
		k = MB_JS_ASCII;   /* never handed one: the caller substituted already */
		z[0] = '?';
	}
	if( p->iEnc == MB_ENC_ISO2022KR || p->iEnc == MB_ENC_HZ ){
		int bKr = p->iEnc == MB_ENC_ISO2022KR;
		MbShiftedBegin(p);
		if( k != (p->iState & 0xFF) ){
			if( bKr ){
				SyBlobAppend(p->pOut,k == MB_JS_ASCII ? "\017" : "\016",1);
			}else{
				SyBlobAppend(p->pOut,k == MB_JS_ASCII ? "~}" : "~{",2);
			}
			p->iState = (p->iState & ~0xFF) | k;
		}
		if( k == MB_JS_ASCII && !bKr && z[0] == '~' ){
			SyBlobAppend(p->pOut,"~",1);   /* HZ's tilde is doubled */
		}
		SyBlobAppend(p->pOut,z,k == MB_JS_ASCII ? 1 : 2);
		return;
	}
	if( p->iEnc == MB_ENC_CP50222 && (k == MB_JS_KANA || p->iState == MB_JS_KANA) && k != p->iState ){
		/* katakana behind Shift Out; leaving it, Shift In is the way back to
		 * ASCII, and before any other set's escape */
		if( k == MB_JS_KANA ){
			SyBlobAppend(p->pOut,"\016",1);
			p->iState = MB_JS_KANA;
		}else{
			SyBlobAppend(p->pOut,"\017",1);
			if( k != MB_JS_ASCII ){
				SyBlobAppend(p->pOut,azShift[k],(sxu32)SyStrlen(azShift[k]));
			}
			p->iState = k;
		}
	}
	if( k != p->iState ){
		SyBlobAppend(p->pOut,azShift[k],(sxu32)SyStrlen(azShift[k]));
		p->iState = k;
	}
	SyBlobAppend(p->pOut,z,k >= MB_JS_0208 ? 2 : 1);
}
static void MbJis2022Close(mb_jis_out *p)
{
#ifdef PH7_ENABLE_JIS
	if( p->iEnc == MB_ENC_ISO2022JP2004 ){
		if( p->iState >> 8 ){
			/* a base held for its mark (MbMimeEmit, MbMimeOutSink) goes alone */
			sxu32 h = (sxu32)p->iState >> 8;
			p->iState &= 0xFF;
			MbJ4IsoOne(p,h);
		}
		if( p->iState != MB_JS_ASCII ){
			SyBlobAppend(p->pOut,"\033(B",3);
			p->iState = MB_JS_ASCII;
		}
		return;
	}
#endif
	if( p->iEnc == MB_ENC_ISO2022KR || p->iEnc == MB_ENC_HZ ){
		if( (p->iState & 0xFF) != MB_JS_ASCII ){
			if( p->iEnc == MB_ENC_ISO2022KR ){
				SyBlobAppend(p->pOut,"\017",1);
			}else{
				SyBlobAppend(p->pOut,"~}",2);
			}
			p->iState = (p->iState & ~0xFF) | MB_JS_ASCII;
		}
		return;
	}
	if( p->iState != MB_JS_ASCII ){
		if( p->iEnc == MB_ENC_CP50222 && p->iState == MB_JS_KANA ){
			SyBlobAppend(p->pOut,"\017",1);
		}else{
			SyBlobAppend(p->pOut,"\033(B",3);
		}
		p->iState = MB_JS_ASCII;
	}
}
/*
 * php's mb_strcut() for the two runs its older byte-at-a-time filters -- a
 * decoder fed every byte before the start for its state, then each byte after
 * it while the re-encoded text, with its way back to ASCII, still fits; a fast
 * step to 20 bytes short of the length first. The older writer differs from the
 * converter's: ISO-2022-JP's drops what it cannot write, an error included, and
 * JIS's writes an error as '?' and a halfwidth katakana as a JIS X 0208 "pair"
 * of a zero byte and its low seven bits. The final flush writes no error for a
 * sequence the cut truncated.
 */
typedef struct mb_jcut mb_jcut;
struct mb_jcut {
	int iD;         /* the decoder's status: charset in the high nibble, step low */
	int iCache;     /* a pair's first byte */
	int iE;         /* the writer's charset: 0 ASCII, 2 JIS X 0208, 3 0212, 4 Roman */
	sxu32 nOut;     /* bytes written */
	sxu32 p;        /* the next input byte */
	sxu32 iHeld;    /* CP50220's writer: the character it holds for a voiced mark */
};
static void MbJcutRaw(SyBlob *pOut,mb_jcut *c,const char *z,sxu32 n)
{
	pOut->nByte = c->nOut;   /* a restore may have rolled the output back */
	SyBlobAppend(pOut,z,n);
	c->nOut += n;
}
static void MbJcutShift(SyBlob *pOut,mb_jcut *c,int iSet)
{
	static const char *const az[] = { "\033(B", 0, "\033$B", "\033$(D", "\033(J" };
	if( c->iE != iSet ){
		MbJcutRaw(pOut,c,az[iSet],(sxu32)SyStrlen(az[iSet]));
	}
	c->iE = iSet;
}
/* The older CP50221/CP50222 writers (CP50220's hands its characters on to
 * CP50221's): JIS X 0212 and the unwritable are errors, '?' unless the
 * final flush is writing. */
static void MbJcutPutCp(SyBlob *pOut,mb_jcut *c,sxu32 cp,int iEnc,int bIllegal)
{
	static const char *const azShift[] = { "\033(B", 0, "\033$B", 0, "\033(J", "\033(I" };
	unsigned char z[2];
	int k,iSet,b22 = iEnc == MB_ENC_CP50222;
	if( cp == 0 ){
		z[0] = 0;
		k = MB_JS_ASCII;
	}else{
		k = cp == MB_BAD_CODE ? 0 : MbJis2022Cell(cp,iEnc,z);
	}
	if( k == 0 ){
		if( !bIllegal ){
			return;
		}
		z[0] = '?';
		k = MB_JS_ASCII;
	}
	iSet = k == MB_JS_ASCII ? 0 : k == MB_JS_ROMAN ? 4 : k == MB_JS_KANA ? 5 : 2;
	if( b22 && c->iE == 5 && iSet != 5 ){
		MbJcutRaw(pOut,c,"\017",1);   /* Shift In */
		c->iE = 0;
		if( iSet == 0 ){
			MbJcutRaw(pOut,c,(const char *)z,1);
			return;
		}
	}
	if( c->iE != iSet ){
		if( b22 && iSet == 5 ){
			MbJcutRaw(pOut,c,"\016",1);   /* Shift Out */
		}else if( iSet != 0 || c->iE != 0 ){
			MbJcutRaw(pOut,c,azShift[iSet],3);
		}
	}
	c->iE = iSet;
	MbJcutRaw(pOut,c,(const char *)z,iSet == 2 ? 2 : 1);
}
/* CP50220's: a character is held until the next shows whether a voiced mark
 * glues to it; NUL goes straight out. */
static void MbJcutPut50220(SyBlob *pOut,mb_jcut *c,sxu32 cp,int bIllegal)
{
	if( c->iHeld ){
		sxu32 h = c->iHeld,g = 0,cp2;
		int bGlued = 0;
		if( h != MB_BAD_CODE && (cp == 0xFF9E || cp == 0xFF9F) ){
			g = MbKanaGlue(h,cp,MB_KANA_K | MB_KANA_V);
		}
		if( g ){
			h = g;
			bGlued = 1;
		}else if( h != MB_BAD_CODE ){
			h = MbKanaOne(h,MB_KANA_K | MB_KANA_V,&cp2);
		}
		c->iHeld = bGlued ? 0 : cp;
		MbJcutPutCp(pOut,c,h,MB_ENC_CP50221,bIllegal);
		if( cp == 0 && !bGlued ){
			MbJcutRaw(pOut,c,"",1);
		}
	}else if( cp == 0 ){
		MbJcutRaw(pOut,c,"",1);
	}else{
		c->iHeld = cp;
	}
}
static void MbJcutPut(SyBlob *pOut,mb_jcut *c,sxu32 cp,int iEnc,int bIllegal)
{
	if( iEnc == MB_ENC_CP50220 ){
		MbJcutPut50220(pOut,c,cp,bIllegal);
		return;
	}
	if( MbEncIsCp5022x(iEnc) ){
		MbJcutPutCp(pOut,c,cp,iEnc,bIllegal);
		return;
	}
	unsigned char z[2];
	int k;
	if( cp == MB_BAD_CODE ){
		if( iEnc == MB_ENC_ISO2022JP || !bIllegal ){
			return;
		}
		cp = '?';
	}
	k = cp == 0 ? MB_JS_ASCII : MbJis2022Cell(cp,iEnc,z);
	if( cp == 0 ){
		z[0] = 0;
	}
	if( k == MB_JS_KANA ){
		/* the older JIS writer has no katakana state */
		z[1] = z[0];
		z[0] = 0;
		k = MB_JS_0208;
	}
	switch( k ){
	case MB_JS_ASCII: MbJcutShift(pOut,c,0); MbJcutRaw(pOut,c,(const char *)z,1); break;
	case MB_JS_ROMAN: MbJcutShift(pOut,c,4); MbJcutRaw(pOut,c,(const char *)z,1); break;
	case MB_JS_0208:  MbJcutShift(pOut,c,2); MbJcutRaw(pOut,c,(const char *)z,2); break;
	case MB_JS_0212:  MbJcutShift(pOut,c,3); MbJcutRaw(pOut,c,(const char *)z,2); break;
	default:
		if( iEnc == MB_ENC_JIS && bIllegal ){
			MbJcutShift(pOut,c,0);
			MbJcutRaw(pOut,c,"?",1);
		}
		break;
	}
}
/* The older ISO-2022-KR and HZ filters, for mb_strcut(): ISO-2022-KR's writer
 * puts its designator before its first character -- an error included -- and
 * its flush forgets it; its decoder resets to ASCII at `ESC $ )`'s end and
 * steps over a byte that breaks an escape. HZ's flush owes an error only for a
 * pair cut in two. */
static void MbJcutPutKr(SyBlob *pOut,mb_jcut *c,sxu32 cp,int bIllegal)
{
	unsigned char z[2];
	int k;
	if( !(c->iE & 0x100) ){
		MbJcutRaw(pOut,c,"\033$)C",4);
		c->iE |= 0x100;
	}
	k = cp == MB_BAD_CODE ? 0 : MbJis2022Cell(cp,MB_ENC_ISO2022KR,z);
	if( k == 0 ){
		if( !bIllegal ){
			return;
		}
		z[0] = '?';
		k = MB_JS_ASCII;
	}
	if( k == MB_JS_ASCII ){
		if( c->iE & 0x10 ){
			MbJcutRaw(pOut,c,"\017",1);
			c->iE &= ~0x10;
		}
		MbJcutRaw(pOut,c,(const char *)z,1);
	}else{
		if( !(c->iE & 0x10) ){
			MbJcutRaw(pOut,c,"\016",1);
			c->iE |= 0x10;
		}
		MbJcutRaw(pOut,c,(const char *)z,2);
	}
}
static void MbJcutPutHz(SyBlob *pOut,mb_jcut *c,sxu32 cp,int bIllegal)
{
	unsigned char z[2];
	int k = cp == MB_BAD_CODE ? 0 : MbJis2022Cell(cp,MB_ENC_HZ,z);
	if( k == 0 ){
		if( !bIllegal ){
			return;
		}
		z[0] = '?';
		k = MB_JS_ASCII;
	}
	if( k == MB_JS_ASCII ){
		if( c->iE ){
			MbJcutRaw(pOut,c,"~}",2);
		}
		c->iE = 0;
		if( z[0] == '~' ){
			MbJcutRaw(pOut,c,"~",1);
		}
		MbJcutRaw(pOut,c,(const char *)z,1);
	}else{
		if( c->iE != 0x200 ){
			MbJcutRaw(pOut,c,"~{",2);
		}
		c->iE = 0x200;
		MbJcutRaw(pOut,c,(const char *)z,2);
	}
}
static void MbJcutFeedKr(SyBlob *pOut,mb_jcut *c,unsigned int b,int bOut)
{
#define KC_PUT(X) do{ if( bOut ){ MbJcutPutKr(pOut,c,(X),1); } }while(0)
	switch( c->iD & 0xF ){
	case 0:
		if( b == 0x1B ){
			c->iD += 2;
		}else if( b == 0x0F ){
			c->iD = 0;
		}else if( b == 0x0E ){
			c->iD = 0x10;
		}else if( (c->iD & 0x10) && b > 0x20 && b < 0x7F ){
			c->iCache = (int)b;
			c->iD = 0x11;
		}else if( !(c->iD & 0x10) && b < 0x80 ){
			KC_PUT(b);
		}else{
			KC_PUT(MB_BAD_CODE);
		}
		break;
	case 1: {
		unsigned int c1 = (unsigned int)c->iCache;
		sxu32 cp = MB_BAD_CODE;
		c->iD = 0x10;
		if( c1 > 0x20 && c1 <= 0x7E && c1 != 0x49 && b > 0x20 && b < 0x7F && !(c1 == 0x22 && b > 0x65) ){
			unsigned char zk[2];
			sxu32 nLen;
			zk[0] = (unsigned char)(c1 | 0x80);
			zk[1] = (unsigned char)(b | 0x80);
			cp = MbKrDecode(zk,2,MB_ENC_EUCKR,&nLen);
		}
		KC_PUT(cp);
		break;
	}
	case 2:
		if( b == '$' ){
			c->iD++;
		}else{
			c->iD &= ~0xF;
			KC_PUT(MB_BAD_CODE);
		}
		break;
	case 3:
		if( b == ')' ){
			c->iD++;
		}else{
			c->iD &= ~0xF;
			KC_PUT(MB_BAD_CODE);
		}
		break;
	default:   /* 4: ESC $ ) */
		c->iD = 0;
		if( b != 'C' ){
			KC_PUT(MB_BAD_CODE);
		}
		break;
	}
#undef KC_PUT
}
static void MbJcutFeedHz(SyBlob *pOut,mb_jcut *c,unsigned int b,int bOut)
{
#define HC_PUT(X) do{ if( bOut ){ MbJcutPutHz(pOut,c,(X),1); } }while(0)
	switch( c->iD & 0xF ){
	case 0:
		if( b == '~' ){
			c->iD += 2;
		}else if( c->iD == 0x10 && ((b > 0x20 && b <= 0x29) || (b >= 0x30 && b <= 0x77)) ){
			c->iCache = (int)b;
			c->iD += 1;
		}else if( c->iD == 0 && b < 0x80 ){
			HC_PUT(b);
		}else{
			HC_PUT(MB_BAD_CODE);
		}
		break;
	case 1: {
		unsigned int c1 = (unsigned int)c->iCache;
		c->iD &= ~0xF;
		HC_PUT((c1 > 0x20 && c1 < 0x7F && b > 0x20 && b < 0x7F) ? MbHzPair(c1,b) : MB_BAD_CODE);
		break;
	}
	default:   /* 2: after '~' */
		if( b == '}' && c->iD == 0x12 ){
			c->iD = 0;
		}else if( b == '{' && c->iD == 2 ){
			c->iD = 0x10;
		}else if( b == '~' && c->iD == 2 ){
			HC_PUT('~');
			c->iD -= 2;
		}else if( b == '\n' ){
			c->iD -= 2;
		}else{
			c->iD -= 2;
			HC_PUT(MB_BAD_CODE);
		}
		break;
	}
#undef HC_PUT
}
/* The older ISO-2022-JP-MS filters: its writer has no Roman half and puts the
 * private-use area behind `ESC $ ( ?`; its decoder steps over a byte that
 * breaks an escape. */
static void MbJcutPutJpms(SyBlob *pOut,mb_jcut *c,sxu32 cp,int bIllegal)
{
	static const char *const azShift[] = { 0, "\033(B", 0, "\033(I", "\033$B", 0, "\033$(?" };
	static const int aStatus[] = { 0, 0, 0, 0x100, 0x200, 0, 0x800 };
	unsigned char z[2];
	int k = cp == MB_BAD_CODE ? 0 : MbJis2022Cell(cp,MB_ENC_ISO2022JPMS,z);
	if( k == 0 ){
		if( !bIllegal ){
			return;
		}
		z[0] = '?';
		k = MB_JS_ASCII;
	}
	if( k == MB_JS_ASCII ){
		if( c->iE ){
			MbJcutRaw(pOut,c,azShift[MB_JS_ASCII],3);
		}
		c->iE = 0;
		MbJcutRaw(pOut,c,(const char *)z,1);
		return;
	}
	if( c->iE != aStatus[k] ){
		MbJcutRaw(pOut,c,azShift[k],(sxu32)SyStrlen(azShift[k]));
	}
	c->iE = aStatus[k];
	MbJcutRaw(pOut,c,(const char *)z,k == MB_JS_KANA ? 1 : 2);
}
static void MbJcutFeedJpms(SyBlob *pOut,mb_jcut *c,unsigned int b,int bOut)
{
#define MC_PUT(X) do{ if( bOut ){ MbJcutPutJpms(pOut,c,(X),1); } }while(0)
	switch( c->iD & 0xF ){
	case 0:
		if( b == 0x1B ){
			c->iD += 2;
		}else if( c->iD == 0x20 && b > 0x20 && b < 0x60 ){
			MC_PUT(0xFF40 + b);
		}else if( (c->iD == 0x80 || c->iD == 0xA0) && b > 0x20 && b < 0x80 ){
			c->iCache = (int)b;
			c->iD += 1;
		}else if( b < 0x80 ){
			MC_PUT(b);
		}else if( b > 0xA0 && b < 0xE0 ){
			MC_PUT(0xFEC0 + b);
		}else{
			MC_PUT(MB_BAD_CODE);
		}
		break;
	case 1: {
		unsigned int c1 = (unsigned int)c->iCache;
		sxu32 cp = MB_BAD_CODE;
		c->iD &= ~0xF;
		if( b > 0x20 && b < 0x7F ){
			if( c->iD == 0x80 ){
				cp = PH7_Cp51932Cell((int)(c1 | 0x80),(int)(b | 0x80));
				if( cp == 0 ){
					cp = MB_BAD_CODE;
				}
			}else if( c1 > 0x20 && c1 < 0x35 ){
				cp = 0xE000 + (c1 - 0x21) * 94 + b - 0x21;
			}
		}
		MC_PUT(cp);
		break;
	}
	case 2:
		if( b == '$' ){
			c->iD++;
		}else if( b == '(' ){
			c->iD += 3;
		}else{
			c->iD &= ~0xF;
			MC_PUT(MB_BAD_CODE);
		}
		break;
	case 3:
		if( b == '@' || b == 'B' ){
			c->iD = 0x80;
		}else if( b == '(' ){
			c->iD++;
		}else{
			c->iD &= ~0xF;
			MC_PUT(MB_BAD_CODE);
		}
		break;
	case 4:
		if( b == '@' || b == 'B' ){
			c->iD = 0x80;
		}else if( b == '?' ){
			c->iD = 0xA0;
		}else{
			c->iD &= ~0xF;
			MC_PUT(MB_BAD_CODE);
		}
		break;
	default:   /* 5: ESC ( */
		if( b == 'B' || b == 'J' ){
			c->iD = 0;
		}else if( b == 'I' ){
			c->iD = 0x20;
		}else{
			c->iD &= ~0xF;
			MC_PUT(MB_BAD_CODE);
		}
		break;
	}
#undef MC_PUT
}
#ifdef PH7_ENABLE_JIS
/* The older ISO-2022-JP-2004 filters. The writer has one "kanji" state for
 * both planes, so going from one plane to the other writes no escape; it holds
 * a base for its mark, and its flush writes a held base only from ASCII --
 * held after a kanji, it is dropped. */
static void MbJcutJ4Cell(SyBlob *pOut,mb_jcut *c,const unsigned char *z,int k)
{
	if( c->iE != 0x200 ){
		MbJcutRaw(pOut,c,k == MB_JS_J4P1 ? "\033$(Q" : "\033$(P",4);
	}
	c->iE = 0x200;
	MbJcutRaw(pOut,c,(const char *)z,2);
}
static void MbJcutPutJ4(SyBlob *pOut,mb_jcut *c,sxu32 cp,int bIllegal)
{
	unsigned char z[2];
	int k;
	if( c->iHeld ){
		sxu32 h = c->iHeld;
		int L = MbJ2004Pair(h,cp);
		c->iHeld = 0;
		if( L >= 0 ){
			k = MbJ4IsoBytes(L,z);
			MbJcutJ4Cell(pOut,c,z,k);
			return;
		}
		k = MbJis2022Cell(h,MB_ENC_ISO2022JP2004,z);
		MbJcutJ4Cell(pOut,c,z,k);
	}
	if( cp != MB_BAD_CODE && MbJ2004IsBase(cp) ){
		c->iHeld = cp;
		return;
	}
	k = cp == MB_BAD_CODE ? 0 : MbJis2022Cell(cp,MB_ENC_ISO2022JP2004,z);
	if( k == 0 ){
		if( bIllegal ){
			MbJcutPutJ4(pOut,c,'?',bIllegal);
		}
		return;
	}
	if( k == MB_JS_ASCII ){
		if( c->iE ){
			MbJcutRaw(pOut,c,"\033(B",3);
		}
		c->iE = 0;
		MbJcutRaw(pOut,c,(const char *)z,1);
		return;
	}
	MbJcutJ4Cell(pOut,c,z,k);
}
static void MbJcutFeedJ4(SyBlob *pOut,mb_jcut *c,unsigned int b,int bOut)
{
#define J4_PUT(X) do{ if( bOut ){ MbJcutPutJ4(pOut,c,(X),1); } }while(0)
	unsigned int c1 = (unsigned int)c->iCache;
	switch( c->iD & 0xF ){
	case 0:
		if( b >= 0x80 ){
			J4_PUT(MB_BAD_CODE);
		}else if( b == 0x1B ){
			c->iD += 6;
		}else if( c->iD && b > 0x20 && b < 0x7F ){
			c->iCache = (int)b;
			c->iD += c->iD == 0x90 ? 1 : c->iD == 0xA0 ? 4 : 5;
		}else{
			J4_PUT(b);
		}
		break;
	case 1:
	case 4: {
		sxu32 cp1 = MB_BAD_CODE,cp2 = 0;
		int L = -1,bP2 = (c->iD & 0xF) == 4;
		c->iD &= ~0xF;
		if( b >= 0x21 && b <= 0x7E ){
			if( !bP2 ){
				L = (int)(c1 - 0x21) * 94 + (int)(b - 0x21);
			}else{
				int r = MbJ2004P2Row((int)c1 - 0x20);
				L = r < 0 ? -1 : r * 94 + (int)(b - 0x21);
			}
		}
		if( L < 0 || MbJ2004Cell(L,&cp1,&cp2) == 0 ){
			cp1 = MB_BAD_CODE;
			cp2 = 0;
		}
		J4_PUT(cp1);
		if( cp2 ){
			J4_PUT(cp2);
		}
		break;
	}
	case 5:
		c->iD &= ~0xF;
		J4_PUT(b > 0x20 && b < 0x7F ? MbJis2022Pair(MB_JS_0208,c1,b) : MB_BAD_CODE);
		break;
	case 6:
		if( b == '$' ){
			c->iD++;
		}else if( b == '(' ){
			c->iD += 3;
		}else{
			c->iD &= ~0xF;
			J4_PUT(MB_BAD_CODE);
		}
		break;
	case 7:
		if( b == 'B' ){
			c->iD = 0x80;
		}else if( b == '(' ){
			c->iD++;
		}else{
			c->iD &= ~0xF;
			J4_PUT(MB_BAD_CODE);
		}
		break;
	case 8:
		if( b == 'Q' || b == 'P' ){
			c->iD = b == 'Q' ? 0x90 : 0xA0;
		}else{
			c->iD &= ~0xF;
			J4_PUT(MB_BAD_CODE);
		}
		break;
	default:   /* 9: ESC ( */
		if( b == 'B' ){
			c->iD = 0;
		}else{
			c->iD &= ~0xF;
			J4_PUT(MB_BAD_CODE);
		}
		break;
	}
#undef J4_PUT
}
#endif
#ifdef PH7_ENABLE_JIS
/* The older ISO-2022-JP-MOBILE#KDDI filters. The writer knows no flags; it
 * holds a digit or '#' for U+20E3 (iHeld), writes a held one before the next
 * character -- after `ESC ( B` -- and its flush writes `ESC ( B` and then the
 * held one. iE: 0 ASCII, 0x100 katakana, 0x200 JIS X 0208. */
static void MbJcutPutKddi(SyBlob *pOut,mb_jcut *c,sxu32 cp,int bIllegal)
{
	unsigned char z[2];
	int k;
	if( c->iHeld ){
		sxu32 h = c->iHeld;
		c->iHeld = 0;
		if( cp == 0x20E3 ){
			sxu32 v = aMbKjKey[h == '#' ? 0 : h - '0' + 1];
			if( c->iE != 0x200 ){
				MbJcutRaw(pOut,c,"\033$B",3);
			}
			c->iE = 0x200;
			z[0] = (unsigned char)(v >> 8);
			z[1] = (unsigned char)(v & 0x7F);
			MbJcutRaw(pOut,c,(const char *)z,2);
			return;
		}
		if( c->iE ){
			MbJcutRaw(pOut,c,"\033(B",3);
		}
		c->iE = 0;
		z[0] = (unsigned char)h;
		MbJcutRaw(pOut,c,(const char *)z,1);
	}
	if( cp == '#' || (cp >= '0' && cp <= '9') ){
		c->iHeld = cp;
		return;
	}
	k = cp == MB_BAD_CODE ? 0 : MbKjOne(cp,z);
	if( k == 0 ){
		if( bIllegal ){
			MbJcutPutKddi(pOut,c,'?',bIllegal);
		}
		return;
	}
	if( k == MB_JS_ASCII ){
		if( c->iE ){
			MbJcutRaw(pOut,c,"\033(B",3);
		}
		c->iE = 0;
		MbJcutRaw(pOut,c,(const char *)z,1);
	}else if( k == MB_JS_KANA ){
		if( c->iE != 0x100 ){
			MbJcutRaw(pOut,c,"\033(I",3);
		}
		c->iE = 0x100;
		MbJcutRaw(pOut,c,(const char *)z,1);
	}else{
		if( c->iE != 0x200 ){
			MbJcutRaw(pOut,c,"\033$B",3);
		}
		c->iE = 0x200;
		z[1] &= 0x7F;
		MbJcutRaw(pOut,c,(const char *)z,2);
	}
}
static void MbJcutFeedKddi(SyBlob *pOut,mb_jcut *c,unsigned int b,int bOut)
{
#define KD_PUT(X) do{ if( bOut ){ MbJcutPutKddi(pOut,c,(X),1); } }while(0)
	switch( c->iD & 0xF ){
	case 0:
		if( b == 0x1B ){
			c->iD += 2;
		}else if( c->iD == 0x20 && b > 0x20 && b < 0x60 ){
			KD_PUT(0xFF40 + b);
		}else if( c->iD == 0x80 && b > 0x20 && b < 0x80 ){
			c->iCache = (int)b;
			c->iD += 1;
		}else if( b < 0x80 ){
			KD_PUT(b);
		}else if( b > 0xA0 && b < 0xE0 ){
			KD_PUT(0xFEC0 + b);
		}else{
			KD_PUT(MB_BAD_CODE);
		}
		break;
	case 1:
		c->iD &= ~0xF;
		if( b > 0x20 && b < 0x7F ){
			sxu32 aCp[2];
			int k,nc = MbKjCell((c->iCache - 0x21) * 94 + (int)(b - 0x21),aCp);
			for( k = 0 ; k < nc ; k++ ){
				KD_PUT(aCp[k]);
			}
		}else{
			KD_PUT(MB_BAD_CODE);
		}
		break;
	case 2:
		if( b == '$' ){
			c->iD++;
		}else if( b == '(' ){
			c->iD += 3;
		}else{
			c->iD &= ~0xF;
			KD_PUT(MB_BAD_CODE);
		}
		break;
	case 3:
		if( b == '@' || b == 'B' ){
			c->iD = 0x80;
		}else if( b == '(' ){
			c->iD++;
		}else{
			c->iD &= ~0xF;
			KD_PUT(MB_BAD_CODE);
		}
		break;
	case 4:
		if( b == '@' || b == 'B' ){
			c->iD = 0x80;
		}else{
			c->iD &= ~0xF;
			KD_PUT(MB_BAD_CODE);
		}
		break;
	default:   /* 5: ESC ( */
		if( b == 'B' || b == 'J' ){
			c->iD = 0;
		}else if( b == 'I' ){
			c->iD = 0x20;
		}else{
			c->iD &= ~0xF;
			KD_PUT(MB_BAD_CODE);
		}
		break;
	}
#undef KD_PUT
}
#endif
/* One byte into the older decoder (php's mbfl_filt_conv_jis_wchar). */
static void MbJcutFeed(SyBlob *pOut,mb_jcut *c,unsigned int b,int iEnc,int bOut)
{
#define JC_PUT(X) do{ if( bOut ){ MbJcutPut(pOut,c,(X),iEnc,1); } }while(0)
	int iSet;
	if( iEnc == MB_ENC_ISO2022KR ){
		MbJcutFeedKr(pOut,c,b,bOut);
		return;
	}
	if( iEnc == MB_ENC_HZ ){
		MbJcutFeedHz(pOut,c,b,bOut);
		return;
	}
	if( iEnc == MB_ENC_ISO2022JPMS ){
		MbJcutFeedJpms(pOut,c,b,bOut);
		return;
	}
#ifdef PH7_ENABLE_JIS
	if( iEnc == MB_ENC_ISO2022JP2004 ){
		MbJcutFeedJ4(pOut,c,b,bOut);
		return;
	}
	if( iEnc == MB_ENC_ISO2022JPKDDI ){
		MbJcutFeedKddi(pOut,c,b,bOut);
		return;
	}
#endif
retry:
	iSet = c->iD & ~0xF;
	switch( c->iD & 0xF ){
	case 0:
		if( b == 0x1B ){
			c->iD += 2;
		}else if( b == 0x0E ){
			c->iD = 0x20;
		}else if( b == 0x0F ){
			c->iD = 0;
		}else if( c->iD == 0x10 && (b == 0x5C || b == 0x7E) ){
			JC_PUT(b == 0x5C ? 0xA5 : 0x203E);
		}else if( c->iD == 0x20 && b > 0x20 && b < 0x60 ){
			JC_PUT(0xFF40 + b);
		}else if( (c->iD == 0x80 || c->iD == 0x90) && b > 0x20 && (MbEncIsCp5022x(iEnc) ? b <= 0x97 : b < 0x7F) ){
			c->iCache = (int)b;
			c->iD += 1;
		}else if( b < 0x80 ){
			JC_PUT(b);
		}else if( b > 0xA0 && b < 0xE0 ){
			JC_PUT(0xFEC0 + b);
		}else{
			JC_PUT(MB_BAD_CODE);
		}
		break;
	case 1:
		c->iD = iSet;
		JC_PUT((b > 0x20 && b < 0x7F) ? (MbEncIsCp5022x(iEnc) ? MbCp5022xPair(iSet == 0x80 ? MB_JS_0208 : MB_JS_0212,(unsigned int)c->iCache,b)
			: MbJis2022Pair(iSet == 0x80 ? MB_JS_0208 : MB_JS_0212,(unsigned int)c->iCache,b)) : MB_BAD_CODE);
		break;
	case 2:
		if( b == '$' ){
			c->iD++;
		}else if( b == '(' ){
			c->iD += 3;
		}else{
			c->iD = iSet;
			JC_PUT(MB_BAD_CODE);
			goto retry;
		}
		break;
	case 3:
		if( b == '@' || b == 'B' ){
			c->iD = 0x80;
		}else if( b == '(' ){
			c->iD++;
		}else{
			c->iD = iSet;
			JC_PUT(MB_BAD_CODE);
			JC_PUT('$');
			goto retry;
		}
		break;
	case 4:
		if( b == '@' || b == 'B' ){
			c->iD = 0x80;
		}else if( b == 'D' ){
			c->iD = 0x90;
		}else{
			c->iD = iSet;
			JC_PUT(MB_BAD_CODE);
			JC_PUT('$');
			JC_PUT('(');
			goto retry;
		}
		break;
	default:   /* 5: ESC ( */
		if( b == 'B' || b == 'H' ){
			c->iD = 0;
		}else if( b == 'J' ){
			c->iD = 0x10;
		}else if( b == 'I' ){
			c->iD = 0x20;
		}else{
			c->iD = iSet;
			JC_PUT(MB_BAD_CODE);
			JC_PUT('(');
			goto retry;
		}
		break;
	}
#undef JC_PUT
}
/* The decoder's flush, then the writer's: a truncated sequence is an error
 * (written only while bIllegal), then the way back to ASCII. */
static void MbJcutFlush(SyBlob *pOut,mb_jcut *c,int iEnc,int bIllegal)
{
	if( iEnc == MB_ENC_ISO2022KR ){
		if( c->iD & 0xF ){
			MbJcutPutKr(pOut,c,MB_BAD_CODE,bIllegal);
		}
		c->iD = 0;
		if( c->iE & 0x10 ){
			MbJcutRaw(pOut,c,"\017",1);
		}
		c->iE = 0;
		return;
	}
	if( MbEncIsCp5022x(iEnc) ){
		if( c->iD & 0xF ){
			MbJcutPut(pOut,c,MB_BAD_CODE,iEnc,bIllegal);
		}
		c->iD = 0;
		if( iEnc == MB_ENC_CP50220 && c->iHeld ){
			sxu32 cp2,h = c->iHeld;
			if( h != MB_BAD_CODE ){
				h = MbKanaOne(h,MB_KANA_K | MB_KANA_V,&cp2);
			}
			c->iHeld = 0;
			MbJcutPutCp(pOut,c,h,MB_ENC_CP50221,bIllegal);
		}
		if( iEnc == MB_ENC_CP50222 && c->iE == 5 ){
			MbJcutRaw(pOut,c,"\017",1);
		}else if( c->iE ){
			MbJcutRaw(pOut,c,"\033(B",3);
		}
		c->iE = 0;
		return;
	}
#ifdef PH7_ENABLE_JIS
	if( iEnc == MB_ENC_ISO2022JPKDDI ){
		if( c->iD & 0xF ){
			MbJcutPutKddi(pOut,c,MB_BAD_CODE,bIllegal);
		}
		c->iD = 0;
		if( c->iE ){
			MbJcutRaw(pOut,c,"\033(B",3);
		}
		if( c->iHeld ){
			unsigned char z = (unsigned char)c->iHeld;
			MbJcutRaw(pOut,c,(const char *)&z,1);
		}
		c->iHeld = 0;
		c->iE = 0;
		return;
	}
	if( iEnc == MB_ENC_ISO2022JP2004 ){
		if( c->iD & 0xF ){
			MbJcutPutJ4(pOut,c,MB_BAD_CODE,bIllegal);
		}
		c->iD = 0;
		if( c->iHeld ){
			if( c->iE == 0 ){
				unsigned char z[2];
				int k = MbJis2022Cell(c->iHeld,MB_ENC_ISO2022JP2004,z);
				MbJcutJ4Cell(pOut,c,z,k);
			}
			c->iHeld = 0;
		}
		if( c->iE ){
			MbJcutRaw(pOut,c,"\033(B",3);
		}
		c->iE = 0;
		return;
	}
#endif
	if( iEnc == MB_ENC_ISO2022JPMS ){
		if( c->iD & 0xF ){
			MbJcutPutJpms(pOut,c,MB_BAD_CODE,bIllegal);
		}
		c->iD = 0;
		if( c->iE ){
			MbJcutRaw(pOut,c,"\033(B",3);
		}
		c->iE = 0;
		return;
	}
	if( iEnc == MB_ENC_HZ ){
		if( c->iD == 0x11 ){
			MbJcutPutHz(pOut,c,MB_BAD_CODE,bIllegal);
		}
		c->iD = 0;
		if( c->iE ){
			MbJcutRaw(pOut,c,"~}",2);
		}
		c->iE = 0;
		return;
	}
	if( c->iD & 0xF ){
		MbJcutPut(pOut,c,MB_BAD_CODE,iEnc,bIllegal);
	}
	c->iD = 0;
	MbJcutShift(pOut,c,0);
}
static void MbJis2022Strcut(ph7_context *pCtx,const unsigned char *z,sxu32 n,sxu32 iFrom,sxu32 nLen,int iEnc)
{
	SyBlob sOut;
	mb_jcut c,bk,bk2;
	sxu32 i;
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	SyZero(&c,sizeof(c));
	if( iFrom > n ){
		iFrom = n;
	}
	for( i = 0 ; i < iFrom ; i++ ){
		MbJcutFeed(&sOut,&c,z[i],iEnc,0);
	}
	c.p = iFrom;
	bk2 = c;   /* the state at the start */
	if( nLen > n - c.p ){
		nLen = n - c.p;
	}
	if( nLen >= 20 ){
		sxu32 r = c.p + nLen - 20;
		for( ; c.p < r ; c.p++ ){
			MbJcutFeed(&sOut,&c,z[c.p],iEnc,1);
		}
		if( c.nOut > nLen ){
			c = bk2;
			bk = bk2;
		}else{
			bk = c;
			MbJcutFlush(&sOut,&c,iEnc,1);
			c = c.nOut > nLen ? bk2 : bk;
			bk = c;
		}
	}else{
		bk = bk2;
	}
	while( c.p < n ){
		MbJcutFeed(&sOut,&c,z[c.p],iEnc,1);
		if( c.nOut > nLen ){
			c = bk;
			break;
		}
		c.p++;
		bk2 = c;
		MbJcutFlush(&sOut,&c,iEnc,1);
		if( c.nOut > nLen ){
			c = bk;
			break;
		}
		c = bk2;
		bk = bk2;
	}
	MbJcutFlush(&sOut,&c,iEnc,0);
	sOut.nByte = c.nOut;
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
}
/* A stateful encoding's whole-string decode, whichever it is. */
static void MbStatefulDecode(const unsigned char *z,sxu32 n,int iEnc,MbCodeSink xSink,void *pArg)
{
	if( MbEncIsUtf7(iEnc) ){
		MbUtf7Decode(z,n,iEnc == MB_ENC_UTF7IMAP,xSink,pArg);
	}else if( iEnc == MB_ENC_ISO2022KR ){
		MbKr2022Decode(z,n,xSink,pArg);
	}else if( iEnc == MB_ENC_HZ ){
		MbHzDecode(z,n,xSink,pArg);
	}else if( iEnc == MB_ENC_ISO2022JPMS ){
		MbJpmsDecode(z,n,xSink,pArg);
#ifdef PH7_ENABLE_JIS
	}else if( iEnc == MB_ENC_ISO2022JP2004 ){
		MbJ4IsoDecode(z,n,xSink,pArg);
	}else if( iEnc == MB_ENC_ISO2022JPKDDI ){
		MbKjDecode(z,n,xSink,pArg);
	}else if( MbEncIsMob(iEnc) ){
		sxu32 i = 0,nLen,aCp[2];
		int iEsc = 0;
		while( i < n ){
			int k,nc = MbMobDecode(&z[i],n - i,iEnc,&nLen,aCp,&iEsc);
			for( k = 0 ; k < nc ; k++ ){
				xSink(pArg,aCp[k]);
			}
			i += nLen;
		}
	}else if( iEnc == MB_ENC_SJISMAC ){
		sxu32 i = 0,nLen,aCp[5];
		while( i < n ){
			int k,nc = MbMacDecode(&z[i],n - i,&nLen,aCp);
			for( k = 0 ; k < nc ; k++ ){
				xSink(pArg,aCp[k]);
			}
			i += nLen;
		}
	}else if( MbEncIsJ2004(iEnc) ){
		/* JIS X 0213: a cell may read two characters */
		sxu32 i = 0,nLen,cp2;
		while( i < n ){
			xSink(pArg,MbJ2004Decode(&z[i],n - i,iEnc,&nLen,&cp2));
			if( cp2 ){
				xSink(pArg,cp2);
			}
			i += nLen;
		}
#endif
	}else{
		MbJis2022Decode(z,n,iEnc,xSink,pArg);
	}
}

/* Can iEnc hold this code point at all? UTF-8 holds everything; the one-byte
 * encodings hold what their table has a byte for -- which for Windows-1252 is
 * neither "under 0x100" nor a contiguous range, since it trades the C1 controls
 * for characters from four different Unicode blocks. */
static int MbEncHolds(int iEnc,sxu32 cp)
{
	if( iEnc == MB_ENC_UTF8 && cp >= 0xD800 && cp <= 0xDFFF ){
		/* a surrogate decodes from UCS-2/UCS-4 (and entities) as itself, but
		 * php's UTF-8 encoder refuses one: '?', or "U+D800" in long mode.
		 * The UTF-16/32 and UCS writers take it as it stands. */
		return 0;
	}
	if( iEnc == MB_ENC_UTF8 || MbEncIsUtf32(iEnc) || MbEncIsUtf16(iEnc) || MbEncIsUtf7(iEnc) ){
		return cp <= 0x10FFFF;   /* a UCS-4 value past it has no UTF sequence */
	}
	if( MbEncIsShifted(iEnc) ){
		unsigned char z[2];
		return MbJis2022Cell(cp,iEnc,z) != 0;
	}
	if( MbEncIs32(iEnc) ){
		return cp != MB_BAD_CODE;
	}
	if( MbEncIsUcs2(iEnc) ){
		return cp <= 0xFFFF;
	}
	if( iEnc == MB_ENC_CP1252 ){
		return MbCp1252Encode(cp) >= 0;
	}
	if( MbEncIsTable(iEnc) ){
		return MbSbEncode(iEnc,cp) >= 0;
	}
#ifdef PH7_ENABLE_JIS
	if( MbEncIsWide(iEnc) ){
		unsigned char zEnc[4];
		return MbJisEncode(cp,iEnc,zEnc) > 0;
	}
#endif
	return cp <= (sxu32)(iEnc == MB_ENC_ASCII ? 0x7F : 0xFF);
}
/* Write one code point in iEnc, with no substitution of its own: a code the
 * encoding cannot hold becomes '?', which is where the fallback stops. */
static void MbEncodeRaw(SyBlob *pOut,sxu32 cp,int iEnc)
{
	unsigned char zEnc[4];
	if( MbEncIsShifted(iEnc) ){
		/* a stateful target is written in two steps: its code points first, as
		 * UCS-4BE, then shifted by MbJis2022Put (MbConvertBuffer) */
		if( MbJis2022Cell(cp,iEnc,zEnc) == 0 ){ cp = '?'; }
		zEnc[0] = (unsigned char)(cp >> 24); zEnc[1] = (unsigned char)(cp >> 16);
		zEnc[2] = (unsigned char)(cp >> 8); zEnc[3] = (unsigned char)cp;
		SyBlobAppend(pOut,zEnc,4);
		return;
	}
	if( iEnc == MB_ENC_UTF8 ){
		if( cp > 0x10FFFF ){ cp = '?'; }
		SyBlobAppend(pOut,zEnc,MbUtf8Encode(cp,zEnc));
		return;
	}
	if( MbEncIsUcs2(iEnc) ){
		if( cp > 0xFFFF ){ cp = '?'; }
		zEnc[iEnc == MB_ENC_UCS2LE ? 1 : 0] = (unsigned char)(cp >> 8);
		zEnc[iEnc == MB_ENC_UCS2LE ? 0 : 1] = (unsigned char)(cp & 0xFF);
		SyBlobAppend(pOut,zEnc,2);
		return;
	}
	if( MbEncIsUtf16(iEnc) ){
		sxu32 aUnit[2],nUnit = 1,k;
		int bLe = MbEncIsLittle(iEnc);
		if( cp > 0x10FFFF ){ cp = '?'; }
		if( cp > 0xFFFF ){
			aUnit[0] = 0xD800 + ((cp - 0x10000) >> 10);
			aUnit[1] = 0xDC00 + ((cp - 0x10000) & 0x3FF);
			nUnit = 2;
		}else{
			aUnit[0] = cp;
		}
		for( k = 0 ; k < nUnit ; k++ ){
			zEnc[2*k + (bLe ? 1 : 0)] = (unsigned char)(aUnit[k] >> 8);
			zEnc[2*k + (bLe ? 0 : 1)] = (unsigned char)(aUnit[k] & 0xFF);
		}
		SyBlobAppend(pOut,zEnc,2 * nUnit);
		return;
	}
	if( MbEncIs32(iEnc) ){
		int k;
		if( !MbEncHolds(iEnc,cp) ){ cp = '?'; }
		for( k = 0 ; k < 4 ; k++ ){
			zEnc[MbEncIsLittle(iEnc) ? k : 3 - k] = (unsigned char)((cp >> (8 * k)) & 0xFF);
		}
		SyBlobAppend(pOut,zEnc,4);
		return;
	}
	if( iEnc == MB_ENC_CP1252 ){
		int b = MbCp1252Encode(cp);
		zEnc[0] = (unsigned char)(b < 0 ? '?' : b);
		SyBlobAppend(pOut,zEnc,1);
		return;
	}
	if( MbEncIsTable(iEnc) ){
		int b = MbSbEncode(iEnc,cp);
		zEnc[0] = (unsigned char)(b < 0 ? '?' : b);
		SyBlobAppend(pOut,zEnc,1);
		return;
	}
#ifdef PH7_ENABLE_JIS
	if( MbEncIsWide(iEnc) ){
		int n = MbJisEncode(cp,iEnc,zEnc);
		if( n < 1 ){ zEnc[0] = '?'; n = 1; }
		SyBlobAppend(pOut,zEnc,(sxu32)n);
		return;
	}
#endif
	zEnc[0] = (unsigned char)((cp <= (iEnc == MB_ENC_ASCII ? 0x7Fu : 0xFFu)) ? cp : '?');
	SyBlobAppend(pOut,zEnc,1);
}
/*
 * Write what takes the place of a character that could not be written.
 * iCpOrig is the code point the target encoding had no room for, or -1 for an
 * ERROR character, which has no code point of its own — and that is the whole
 * difference between php's four substitutes: "long" and "entity" spell the code
 * point out (`U+178`, `&#xE1;`) and so have nothing to say about an error
 * character, which falls back to the substitute code point instead.
 */
static void MbSubstAppend(ph7_context *pCtx,SyBlob *pOut,int iEnc,sxi64 iCpOrig)
{
	sxi32 iSub = pCtx->pVm->iMbSubstitute;
	int iMode = pCtx->pVm->iMbSubstMode;
	if( iMode == MB_SUBST_NONE ){
		return;
	}
	if( iMode == MB_SUBST_LONG || iMode == MB_SUBST_ENTITY ){
		char zBuf[32];
		int n;
		if( iCpOrig < 0 ){
			/* An error character has no code point to spell out, so these two
			 * modes fall back to the substitute code point — and, unlike the
			 * plain one, write NOTHING when the encoding cannot hold it. */
			if( !MbEncHolds(iEnc,(sxu32)iSub) ){
				return;
			}
			MbEncodeRaw(pOut,(sxu32)iSub,iEnc);
			return;
		}
		n = (int)SyBufferFormat(zBuf,sizeof(zBuf),
			iMode == MB_SUBST_LONG ? "U+%X" : "&#x%X;",(unsigned int)iCpOrig);
		if( MbEncFixedWidth(iEnc) || MbEncIsUtf16(iEnc) || MbEncIsShifted(iEnc) ){
			/* the spelling is text in the target encoding, a unit per letter */
			int k;
			for( k = 0 ; k < n ; k++ ){
				MbEncodeRaw(pOut,(sxu32)(unsigned char)zBuf[k],iEnc);
			}
			return;
		}
		SyBlobAppend(pOut,zBuf,(sxu32)n);
		return;
	}
	MbEncodeRaw(pOut,(sxu32)iSub,iEnc);
}
/* Validate the optional $encoding argument: an MB_ENC_* id, or -1 after raising
 * php's ValueError. A missing/null argument is php's internal encoding, which
 * PHL fixes at UTF-8. */
static int MbEncodingArg(ph7_context *pCtx,ph7_value *pArg,const char *zFunc,int iArgNo)
{
	const char *zEnc;
	int nEnc,iEnc;
	if( pArg == 0 || ph7_value_is_null(pArg) ){
		/* php's internal encoding, which mb_internal_encoding() sets */
		return aMbEncName[pCtx->pVm->iMbEncoding].iEnc;
	}
	zEnc = ph7_value_to_string(pArg,&nEnc);
	iEnc = MbConvEncId(zEnc,nEnc);
	if( iEnc < 0 ){
		PH7_VmThrowException(pCtx,"ValueError",
			"%s(): Argument #%d ($encoding) must be a valid encoding, \"%.*s\" given",
			zFunc,iArgNo,nEnc,zEnc);
		return -1;
	}
	return iEnc;
}
/* Decode the character at z[0..n-1] under iEnc: its code (a code point, or
 * MB_BAD_CODE for an error character) with *pLen set to the bytes it spans. */
static sxu32 MbNextCode(const unsigned char *z,sxu32 n,int iEnc,sxu32 *pLen)
{
	sxi32 iCp;
	if( MbEncIsUcs2(iEnc) ){
		if( n < 2 ){
			*pLen = n;   /* the odd byte at the end */
			return MB_BAD_CODE;
		}
		*pLen = 2;
		return iEnc == MB_ENC_UCS2LE ? ((sxu32)z[1] << 8 | z[0]) : ((sxu32)z[0] << 8 | z[1]);
	}
	if( MbEncIsUtf7(iEnc) ){
		/* never reached: UTF-7 is decoded a whole string at a time */
		*pLen = 1;
		return z[0] < 0x80 ? (sxu32)z[0] : MB_BAD_CODE;
	}
	if( MbEncIsUtf16(iEnc) ){
		int bLe = MbEncIsLittle(iEnc);
		sxu32 u;
		if( n < 2 ){
			*pLen = n;   /* the odd byte at the end */
			return MB_BAD_CODE;
		}
		*pLen = 2;
		u = bLe ? ((sxu32)z[1] << 8 | z[0]) : ((sxu32)z[0] << 8 | z[1]);
		if( u >= 0xD800 && u <= 0xDBFF ){
			sxu32 v;
			if( n < 4 ){
				return MB_BAD_CODE;   /* a high surrogate with no unit after it */
			}
			v = bLe ? ((sxu32)z[3] << 8 | z[2]) : ((sxu32)z[2] << 8 | z[3]);
			if( v < 0xDC00 || v > 0xDFFF ){
				return MB_BAD_CODE;   /* ...or with no low one: the next unit stands */
			}
			*pLen = 4;
			return 0x10000 + ((u - 0xD800) << 10) + (v - 0xDC00);
		}
		if( u >= 0xDC00 && u <= 0xDFFF ){
			return MB_BAD_CODE;   /* a low surrogate leading */
		}
		return u;
	}
	if( MbEncIs32(iEnc) ){
		sxu32 cp;
		if( n < 4 ){
			*pLen = n;   /* the partial unit at the end */
			return MB_BAD_CODE;
		}
		*pLen = 4;
		cp = MbEncIsLittle(iEnc)
			? ((sxu32)z[3] << 24 | (sxu32)z[2] << 16 | (sxu32)z[1] << 8 | z[0])
			: ((sxu32)z[0] << 24 | (sxu32)z[1] << 16 | (sxu32)z[2] << 8 | z[3]);
		if( MbEncIsUtf32(iEnc) && (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) ){
			return MB_BAD_CODE;
		}
		return cp;
	}
	if( iEnc != MB_ENC_UTF8 ){
#ifdef PH7_ENABLE_JIS
		if( MbEncIsWide(iEnc) ){
			return MbJisDecode(z,n,iEnc,pLen);
		}
#endif
		*pLen = 1;
		if( iEnc == MB_ENC_CP1252 ){
			return MbCp1252Decode(z[0]);
		}
		if( MbEncIsTable(iEnc) ){
			return MbSbDecode(iEnc,z[0]);
		}
		return (iEnc == MB_ENC_ASCII && z[0] > 0x7F) ? MB_BAD_CODE : (sxu32)z[0];
	}
	iCp = MbUtf8Decode(z,n,pLen);
	return iCp < 0 ? MB_BAD_CODE : (sxu32)iCp;
}
static void MbCountSink(void *pArg,sxu32 cp)
{
	SXUNUSED(cp);
	(*(sxu32 *)pArg)++;
}
/* Character count of zIn[0..nByte-1] under iEnc */
static sxu32 MbStrlen(const char *zIn,sxu32 nByte,int iEnc)
{
	const unsigned char *z = (const unsigned char *)zIn;
	sxu32 i = 0,nCp = 0,nLen;
	if( MbEncFixedWidth(iEnc) ){
		return nByte / MbEncFixedWidth(iEnc);   /* php counts whole units, a partial one not */
	}
	if( MbEncIsStateful(iEnc) ){
		MbStatefulDecode(z,nByte,iEnc,MbCountSink,&nCp);
		return nCp;
	}
	if( MbEncIsUtf16(iEnc) ){
		i = MbBomStart(z,nByte,&iEnc);   /* php decodes to count, mark and all */
		while( i < nByte ){
			MbNextCode(&z[i],nByte - i,iEnc,&nLen);
			i += nLen;
			nCp++;
		}
		return nCp;
	}
#ifdef PH7_ENABLE_JIS
	if( MbEncIsMob(iEnc) ){
		MbStatefulDecode(z,nByte,iEnc,MbCountSink,&nCp);   /* SOFTBANK's escapes */
		return nCp;
	}
	if( MbEncIsWide(iEnc) ){
		while( i < nByte ){
			if( MbEncIsJ2004(iEnc) ){
				/* php counts what it decodes: a JIS X 0213 pair cell is two */
				sxu32 cp2;
				MbJ2004Decode(&z[i],nByte - i,iEnc,&nLen,&cp2);
				nCp += cp2 ? 1 : 0;
			}else if( iEnc == MB_ENC_SJISMAC ){
				sxu32 aCp[5];
				nCp += (sxu32)MbMacDecode(&z[i],nByte - i,&nLen,aCp) - 1;
			}else{
				MbJisDecode(&z[i],nByte - i,iEnc,&nLen);
			}
			i += nLen;
			nCp++;
		}
		return nCp;
	}
#endif
	if( iEnc != MB_ENC_UTF8 ){
		return nByte;   /* one byte per character */
	}
	while( i < nByte ){
		MbUtf8Decode(&z[i],nByte - i,&nLen);
		i += nLen;
		nCp++;
	}
	return nCp;
}
/* Byte offset of character index iCp (clamped to the buffer end) */
static sxu32 MbSkip(const char *zIn,sxu32 nByte,sxu32 iCp,int iEnc)
{
	if( MbEncFixedWidth(iEnc) ){
		sxu32 w = MbEncFixedWidth(iEnc);
		return iCp < (nByte + w - 1) / w ? iCp * w : nByte;
	}
	if( MbEncIsUtf16(iEnc) ){
		const unsigned char *z = (const unsigned char *)zIn;
		sxu32 i = 0,nLen;
		while( i < nByte && iCp > 0 ){
			MbNextCode(&z[i],nByte - i,iEnc,&nLen);
			i += nLen;
			iCp--;
		}
		return i;
	}
#ifdef PH7_ENABLE_JIS
	if( MbEncIsWide(iEnc) ){
		const unsigned char *z = (const unsigned char *)zIn;
		sxu32 i = 0,nLen;
		while( i < nByte && iCp > 0 ){
			MbJisDecode(&z[i],nByte - i,iEnc,&nLen);
			i += nLen;
			iCp--;
		}
		return i;
	}
#endif
	if( iEnc != MB_ENC_UTF8 ){
		return iCp < nByte ? iCp : nByte;
	}
	return MbUtf8Skip(zIn,nByte,iCp);
}
/*
 * A decoded string: one code per character plus the byte offset each one starts
 * at (nChar+1 entries, so the last is the buffer length). php works the same
 * way — mbstring converts to a wchar buffer and operates there — and it is what
 * lets a search answer in CHARACTERS while slicing in BYTES. The cost is two
 * words per input byte, which is why the buffer is capped well inside what the
 * allocator's byte count can express.
 */
#define MB_TEXT_MAX  0x0FFFFFFFu
typedef struct mb_text mb_text;
struct mb_text {
	const char *zIn;   /* the source buffer (not owned) */
	sxu32 nByte;
	sxu32 *aCode;      /* nChar codes */
	sxu32 *aOfft;      /* nChar+1 byte offsets */
	sxu32 nChar;
	int iDec;          /* the encoding the bytes were read in, a mark resolved */
};
static void MbAppendCodes(ph7_context *pCtx,SyBlob *pOut,const mb_text *pText,sxu32 iFrom,sxu32 iTo,int iEnc);
static void MbResultCodes(ph7_context *pCtx,const mb_text *pText,sxu32 iFrom,sxu32 iTo,int iEnc);
static void MbAppendUtf7Codes(ph7_context *pCtx,SyBlob *pOut,const mb_text *pText,sxu32 iFrom,sxu32 iTo,int iEnc);
/* Decode zIn under iEnc into pText, lower-casing every code when bFold has
 * MB_TEXT_FOLD (which is what makes an error character equal to any other one:
 * they share MB_BAD_CODE, and folding is the only mode php compares them loosely
 * in). MB_TEXT_SEARCH is the search family's view: php searches the UTF-8 it
 * converted both strings to, where a UCS-4 value past U+10FFFF became the same
 * bad-input marker an error character did -- so it is one, there. */
typedef struct mb_text_sink mb_text_sink;
struct mb_text_sink {
	mb_text *pText;
	int bFold;
};
static void MbTextSink(void *pArg,sxu32 cp)
{
	mb_text_sink *p = (mb_text_sink *)pArg;   /* (UTF-7 is never ISO-8859-9) */
	if( (p->bFold & 1) && cp != MB_BAD_CODE ){
		cp = MbFoldCode(cp);
	}
	p->pText->aCode[p->pText->nChar++] = cp;
}
#define MB_TEXT_FOLD    1
#define MB_TEXT_SEARCH  2
/* MB_TEXT_BOM consumes a plain name's leading byte-order mark (php decodes the
 * whole string there). The search family consumes it too, and then slices the
 * way php does, by the position it found used as a RAW index -- mb_strstr()
 * cuts at position times width, mark and all -- so under MB_TEXT_SEARCH a
 * consumed mark leaves the offsets in that index space. */
#define MB_TEXT_BOM     4
static int MbTextDecode(ph7_context *pCtx,mb_text *pText,const char *zIn,sxu32 nByte,
	int iEnc,int bFold)
{
	const unsigned char *z = (const unsigned char *)zIn;
	sxu32 i = 0,n = 0,nLen,nSlot,wRaw = 0;
	pText->zIn = zIn;
	pText->nByte = nByte;
	pText->nChar = 0;
	if( nByte > MB_TEXT_MAX ){
		return PH7_ContextMemoryError(pCtx);
	}
	/* One slot per byte is the upper bound on the character count -- but an
	 * SJIS-mac cell of two bytes reads up to five */
	nSlot = iEnc == MB_ENC_SJISMAC ? nByte * 5 / 2 + 2 : MbEncIsMob(iEnc) ? nByte * 2 + 2 : nByte + 1;
	pText->aCode = (sxu32 *)ph7_context_alloc_chunk(pCtx,
		(unsigned int)(nSlot * 2 * sizeof(sxu32)),FALSE,TRUE);
	if( pText->aCode == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	pText->aOfft = &pText->aCode[nSlot];
	if( MbEncIsStateful(iEnc) ){
		/* stateful: decoded whole; a character's offset is not one php slices
		 * by, so every slice of it is written back from its codes */
		mb_text_sink sSink;
		sSink.pText = pText;
		sSink.bFold = bFold;
		MbStatefulDecode(z,nByte,iEnc,MbTextSink,&sSink);
		for( n = 0 ; n <= pText->nChar ; n++ ){
			pText->aOfft[n] = 0;
		}
		pText->aOfft[pText->nChar] = nByte;
		pText->iDec = iEnc;
		return PH7_OK;
	}
#ifdef PH7_ENABLE_JIS
	if( MbEncIsMob(iEnc) ){
		/* a unit reads none (SOFTBANK's escape and SI), one or two characters */
		int iEsc = 0;
		while( i < nByte ){
			sxu32 aCp[2];
			int k,nc = MbMobDecode(&z[i],nByte - i,iEnc,&nLen,aCp,&iEsc);
			for( k = 0 ; k < nc ; k++ ){
				pText->aCode[n] = (bFold & MB_TEXT_FOLD) && aCp[k] != MB_BAD_CODE ? MbFoldCode(aCp[k]) : aCp[k];
				pText->aOfft[n] = i;
				n++;
			}
			i += nLen;
		}
		pText->aOfft[n] = nByte;
		pText->nChar = n;
		pText->iDec = iEnc;
		return PH7_OK;
	}
#endif
	if( bFold & (MB_TEXT_BOM|MB_TEXT_SEARCH) ){
		i = MbBomStart(z,nByte,&iEnc);
		if( i > 0 && (bFold & MB_TEXT_SEARCH) ){
			wRaw = MbEncFixedWidth(iEnc);
		}
	}
	while( i < nByte ){
		sxu32 cp = MbNextCode(&z[i],nByte - i,iEnc,&nLen);
		if( (bFold & MB_TEXT_SEARCH) && cp > 0x10FFFF ){
			cp = MB_BAD_CODE;
		}
		if( (bFold & MB_TEXT_FOLD) && cp != MB_BAD_CODE ){
			cp = iEnc == MB_ENC_ISO8859_9 && (cp == 'I' || cp == 0x0130) ? MbTurkishCase(cp,3)
				: MbFoldCode(cp);
		}
		pText->aCode[n] = cp;
		pText->aOfft[n] = wRaw ? n * wRaw : i;
		n++;
#ifdef PH7_ENABLE_JIS
		if( MbEncIsJ2004(iEnc) ){
			/* a JIS X 0213 cell's second character: the cell's bytes are the
			 * pair's, so it is the one that carries them */
			sxu32 cp2,nLen2;
			MbJ2004Decode(&z[i],nByte - i,iEnc,&nLen2,&cp2);
			if( cp2 ){
				pText->aCode[n] = (bFold & MB_TEXT_FOLD) ? MbFoldCode(cp2) : cp2;
				pText->aOfft[n] = i;
				n++;
			}
		}else if( iEnc == MB_ENC_SJISMAC ){
			sxu32 aCp[5],nLen2;
			int k,nc = MbMacDecode(&z[i],nByte - i,&nLen2,aCp);
			for( k = 1 ; k < nc ; k++ ){
				pText->aCode[n] = (bFold & MB_TEXT_FOLD) ? MbFoldCode(aCp[k]) : aCp[k];
				pText->aOfft[n] = i;
				n++;
			}
		}
#endif
		i += nLen;
	}
	pText->aOfft[n] = nByte;
	pText->nChar = n;
	pText->iDec = iEnc;
	return PH7_OK;
}
/* Does pN occur in pH starting at character i? bExactBad compares the raw bytes
 * of an error character rather than taking every one for equal, which is php's
 * rule for a case-SENSITIVE UTF-8 search: mb_strpos("a\xffb","\xfe") is false
 * there, where the same pair matches under mb_stripos (and under ASCII, whose
 * error character carries nothing to tell apart). */
static int MbTextMatchAt(const mb_text *pH,sxu32 i,const mb_text *pN,int bExactBad)
{
	sxu32 k;
	for( k = 0 ; k < pN->nChar ; ++k ){
		if( pH->aCode[i+k] != pN->aCode[k] ){
			return 0;
		}
		if( bExactBad && pH->aCode[i+k] == MB_BAD_CODE ){
			sxu32 nH = pH->aOfft[i+k+1] - pH->aOfft[i+k];
			sxu32 nN = pN->aOfft[k+1] - pN->aOfft[k];
			if( nH != nN || SyMemcmp(&pH->zIn[pH->aOfft[i+k]],&pN->zIn[pN->aOfft[k]],nH) != 0 ){
				return 0;
			}
		}
	}
	return 1;
}

/* --- The functions ----------------------------------------------------- */

/* int mb_strlen(string $string, ?string $encoding = null) */
static int PH7_builtin_mb_strlen(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zIn;
	int nByte,iEnc;
	if( nArg < 1 ){
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	iEnc = MbEncodingArg(pCtx,nArg > 1 ? apArg[1] : 0,"mb_strlen",2);
	if( iEnc < 0 ){
		return PH7_OK;
	}
	zIn = ph7_value_to_string(apArg[0],&nByte);
	ph7_result_int64(pCtx,(ph7_int64)MbStrlen(zIn,(sxu32)nByte,iEnc));
	return PH7_OK;
}
/* Set the call result to zIn[0..nByte-1] with every ill-formed run replaced by
 * '?', php's substitution character. A well-formed buffer copies verbatim. */
static void MbBlobSubstituted(ph7_context *pCtx,SyBlob *pOut,const char *zIn,sxu32 nByte)
{
	const unsigned char *z = (const unsigned char *)zIn;
	sxu32 i = 0,nLen;
	while( i < nByte ){
		if( MbUtf8Decode(&z[i],nByte - i,&nLen) < 0 ){
			MbSubstAppend(pCtx,pOut,MB_ENC_UTF8,-1);
		}else{
			SyBlobAppend(pOut,&z[i],nLen);
		}
		i += nLen;
	}
}
static void MbResultSubstituted(ph7_context *pCtx,const char *zIn,sxu32 nByte)
{
	const unsigned char *z = (const unsigned char *)zIn;
	SyBlob sOut;
	sxu32 i = 0,nLen;
	/* Well-formed is the overwhelmingly common case: check first and hand back
	 * the buffer as it stands rather than rebuilding it. */
	while( i < nByte && MbUtf8Decode(&z[i],nByte - i,&nLen) >= 0 ){
		i += nLen;
	}
	if( i >= nByte ){
		ph7_result_string(pCtx,zIn,(int)nByte);
		return;
	}
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	MbBlobSubstituted(pCtx,&sOut,zIn,nByte);
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
}
/* string mb_substr(string $string, int $start, ?int $length = null,
 *                  ?string $encoding = null) */
static int PH7_builtin_mb_substr(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zIn;
	int nByte,iEnc;
	sxi64 iStart,iLen;
	sxu32 nCp,iOfft,iEnd;
	int bLenSet = 0;
	if( nArg < 2 ){
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	iEnc = MbEncodingArg(pCtx,nArg > 3 ? apArg[3] : 0,"mb_substr",4);
	if( iEnc < 0 ){
		return PH7_OK;
	}
	if( MbEncIsStateful(iEnc) || MbEncIsCell(iEnc) ){
		return MbUtf7Pivot(pCtx,nArg,apArg,3,iEnc,PH7_builtin_mb_substr,0);
	}
	zIn = ph7_value_to_string(apArg[0],&nByte);
	iStart = ph7_value_to_int64(apArg[1]);
	iLen = 0;
	if( nArg > 2 && !ph7_value_is_null(apArg[2]) ){
		iLen = ph7_value_to_int64(apArg[2]);
		bLenSet = 1;
	}
	/* php refuses the one value whose negation does not exist, $start first */
	if( iStart == SMALLEST_INT64 || (bLenSet && iLen == SMALLEST_INT64) ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"mb_substr(): Argument #%d ($%s) must be between -9223372036854775807 and 9223372036854775807",
			iStart == SMALLEST_INT64 ? 2 : 3,iStart == SMALLEST_INT64 ? "start" : "length");
	}
	nCp = MbStrlen(zIn,(sxu32)nByte,iEnc);
	if( MbEncFixedWidth(iEnc) ){
		/* php's mb_get_substr for a fixed width: a negative end is resolved
		 * against the whole units, and the slice is then BYTES -- index times
		 * width, clamped to the string, so a trailing partial unit is reached. */
		sxu64 w = MbEncFixedWidth(iEnc),uFrom,uStart,uEnd;
		if( iStart >= 0 ){
			uFrom = (sxu64)iStart;
		}else if( -iStart < (sxi64)nCp ){
			uFrom = (sxu64)((sxi64)nCp + iStart);
		}else{
			uFrom = 0;
		}
		if( bLenSet && iLen < 0 ){
			iLen = (uFrom < (sxu64)nCp && -iLen < (sxi64)nCp - (sxi64)uFrom)
				? ((sxi64)nCp - (sxi64)uFrom) + iLen : 0;
		}
		if( (bLenSet && iLen == 0) || uFrom >= (sxu64)nByte ){
			ph7_result_string(pCtx,"",0);
			return PH7_OK;
		}
		uStart = uFrom * w;
		if( uStart >= (sxu64)nByte ){
			ph7_result_string(pCtx,"",0);
			return PH7_OK;
		}
		uEnd = (!bLenSet || (sxu64)iLen > ((sxu64)nByte - uStart) / w) ? (sxu64)nByte : uStart + (sxu64)iLen * w;
		if( uEnd > (sxu64)nByte ){
			uEnd = (sxu64)nByte;
		}
		ph7_result_string(pCtx,&zIn[uStart],(int)(uEnd - uStart));
		return PH7_OK;
	}
	if( iStart < 0 ){
		iStart = (sxi64)nCp + iStart;
		if( iStart < 0 ){ iStart = 0; }
	}
	if( iStart >= (sxi64)nCp ){
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	if( !bLenSet ){
		iLen = (sxi64)nCp - iStart;
	}else if( iLen < 0 ){
		iLen = ((sxi64)nCp - iStart) + iLen;
		if( iLen < 0 ){ iLen = 0; }
	}
	if( iStart + iLen > (sxi64)nCp ){
		iLen = (sxi64)nCp - iStart;
	}
	if( MbEncIsUtf16(iEnc) ){
		/* decoded, sliced and written back, as php has to for UTF-16 */
		mb_text sIn;
		int rc;
		SyZero(&sIn,sizeof(sIn));
		rc = MbTextDecode(pCtx,&sIn,zIn,(sxu32)nByte,iEnc,MB_TEXT_BOM);
		if( rc != PH7_OK ){
			return rc;
		}
		MbResultCodes(pCtx,&sIn,(sxu32)iStart,(sxu32)(iStart + iLen),iEnc);
		return PH7_OK;
	}
	if( iEnc != MB_ENC_UTF8 && !(iEnc == MB_ENC_LATIN1 || iEnc == MB_ENC_ASCII
	 || iEnc == MB_ENC_CP1252 || MbEncIsTable(iEnc)) ){
		/* A variable-width encoding other than UTF-8 -- EUC-JP, SJIS, EUC-KR,
		 * UHC -- is decoded and written back, as php's mb_get_substr_slow()
		 * does for every encoding without a fixed width, so an error character
		 * inside the slice comes out as the substitute character. */
		mb_text sIn;
		int rc;
		SyZero(&sIn,sizeof(sIn));
		rc = MbTextDecode(pCtx,&sIn,zIn,(sxu32)nByte,iEnc,0);
		if( rc != PH7_OK ){
			return rc;
		}
		MbResultCodes(pCtx,&sIn,(sxu32)iStart,(sxu32)(iStart + iLen),iEnc);
		return PH7_OK;
	}
	if( iEnc != MB_ENC_UTF8 ){
		/* The slice is the byte range its characters occupy, handed back as it
		 * stands (php substitutes nothing here — mb_substr("\xff",0,1,"ASCII")
		 * is the raw byte, error character or not): a one-byte encoding is
		 * php's fixed-width case, where the character index IS the offset. */
		sxu32 iFrom = MbSkip(zIn,(sxu32)nByte,(sxu32)iStart,iEnc);
		sxu32 iTo = iFrom + MbSkip(&zIn[iFrom],(sxu32)nByte - iFrom,(sxu32)iLen,iEnc);
		ph7_result_string(pCtx,&zIn[iFrom],(int)(iTo - iFrom));
		return PH7_OK;
	}
	iOfft = MbUtf8Skip(zIn,(sxu32)nByte,(sxu32)iStart);
	iEnd  = iOfft + MbUtf8Skip(&zIn[iOfft],(sxu32)nByte - iOfft,(sxu32)iLen);
	/* php decodes and re-encodes the slice rather than copying its bytes, so an
	 * undecodable run inside it comes out as '?' — mb_substr("ab\xffcd",2,1) is
	 * "?", not the raw \xff PHL used to hand back. */
	MbResultSubstituted(pCtx,&zIn[iOfft],iEnd - iOfft);
	return PH7_OK;
}
/* Append one code in iEnc's encoding. A code the target cannot hold — U+0178,
 * which is what upper-casing 0xFF produces, in a one-byte encoding — is php's
 * substitute character, the same '?' an error character gets. */
static void MbAppendCode(ph7_context *pCtx,SyBlob *pOut,sxu32 cp,int iEnc)
{
	if( !MbEncHolds(iEnc,cp) ){
		/* Upper-casing 0xFF is U+0178, which no one-byte encoding can hold */
		MbSubstAppend(pCtx,pOut,iEnc,(sxi64)cp);
		return;
	}
	MbEncodeRaw(pOut,cp,iEnc);
}
/* Is there a cased character after byte i, reading past the case-ignorable ones?
 * Unicode's Final_Sigma condition asks that of both sides of a Σ. */
static int MbCasedFollows(const unsigned char *z,sxu32 i,sxu32 nByte,int iEnc)
{
	while( i < nByte ){
		sxu32 nLen,cp = MbNextCode(&z[i],nByte - i,iEnc,&nLen);
		i += nLen;
		if( cp == MB_BAD_CODE ){
			return 0;   /* an error character carries no case */
		}
		if( MbIsCaseIgnorable(cp) ){
			continue;
		}
		return MbIsCased(cp);
	}
	return 0;
}
/* Case-map one character into pOut. iMode 0 = lower, 1 = upper, 2 = title,
 * 3 = fold, plus MB_MAP_SIMPLE for php's *_SIMPLE modes, which take only the
 * one-character mappings; bFinalSigma picks ς over σ for a Σ that ends a word. */
#define MB_MAP_SIMPLE 4
static void MbMapOne(ph7_context *pCtx,SyBlob *pOut,sxu32 cp,int iMode,int iEnc,int bFinalSigma)
{
	const sxu32 *aFull = 0;
	int bSimple = (iMode & MB_MAP_SIMPLE) != 0;
	iMode &= ~MB_MAP_SIMPLE;
	if( iEnc == MB_ENC_ISO8859_9 ){
		/* php cases ISO-8859-9 by Turkish rules, in every mode: the dotted and
		 * the dotless i are two letters, each with its own capital */
		sxu32 cpT = MbTurkishCase(cp,iMode);
		if( cpT != cp || cp == 'i' || cp == 'I' ){
			MbAppendCode(pCtx,pOut,cpT,iEnc);
			return;
		}
	}
	if( bFinalSigma && cp == 0x03A3 ){
		MbAppendCode(pCtx,pOut,0x03C2,iEnc);
		return;
	}
	if( iMode == 3 ){
		aFull = bSimple ? 0 : MbMapFull(aMbFoldFull,SX_ARRAYSIZE(aMbFoldFull),cp);
		if( aFull == 0 ){
			MbAppendCode(pCtx,pOut,MbToFold(cp),iEnc);
			return;
		}
	}else if( !bSimple ){
		aFull = (iMode == 1) ? MbMapFull(aMbUpperFull,SX_ARRAYSIZE(aMbUpperFull),cp)
			: ((iMode == 0) ? MbMapFull(aMbLowerFull,SX_ARRAYSIZE(aMbLowerFull),cp)
			: MbMapFull(aMbTitleFull,SX_ARRAYSIZE(aMbTitleFull),cp));
	}
	if( aFull ){
		/* php's full mapping: ß upper-cases to SS and title-cases to Ss */
		int k;
		for( k = 0 ; k < 3 && aFull[k] ; ++k ){
			MbAppendCode(pCtx,pOut,aFull[k],iEnc);
		}
		return;
	}
	if( bSimple ){
		sxu32 to;
		if( (iMode == 1 && MbMapPair(aMbUpperSimpleOnly,SX_ARRAYSIZE(aMbUpperSimpleOnly),cp,&to))
		 || (iMode == 0 && MbMapPair(aMbLowerSimpleOnly,SX_ARRAYSIZE(aMbLowerSimpleOnly),cp,&to)) ){
			MbAppendCode(pCtx,pOut,to,iEnc);
			return;
		}
	}
	MbAppendCode(pCtx,pOut,(iMode == 1) ? MbToUpper(cp) : ((iMode == 0) ? MbToLower(cp) : MbToTitle(cp)),iEnc);
}
/*
 * Shared case transform: iMode 0 = lower, 1 = upper, 2 = title, 3 = fold, with
 * MB_MAP_SIMPLE for the one-character mappings alone (php's *_SIMPLE modes,
 * which also skip Final_Sigma). Folding has no word structure at all.
 *
 * TITLE mode is Unicode's, which is not "upper-case after a non-letter": a word
 * starts at a CASED character whose predecessor was neither cased nor
 * case-ignorable. That is what makes `a1b` title to `A1B` (a digit carries no
 * case, so it ends the word), `o'neil` to `O'neil` (an apostrophe is ignorable
 * and the word runs through it), and `a日b` to `A日B` (an uncased letter ends the
 * word just as a digit does). Uncased characters pass through untouched.
 *
 * LOWER mode carries Unicode's Final_Sigma condition, which needs both sides:
 * a Σ lowers to ς only when a cased character precedes it and none follows —
 * `ΑΣ` is `ας` but a lone `Σ` is `σ`, and looking only forward (which is what
 * this used to do) got the lone one wrong.
 */
static int MbCaseTransform(ph7_context *pCtx,const char *zIn,sxu32 nByte,int iMode,int iEnc)
{
	SyBlob sOut;
	const unsigned char *z = (const unsigned char *)zIn;
	sxu32 i = 0,nLen,cp;
	int bWordStart = 1,bPrevCased = 0;
	int iDec = iEnc;   /* what the input reads as, once a byte-order mark has spoken */
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	i = MbBomStart(z,nByte,&iDec);
	while( i < nByte ){
		cp = MbNextCode(&z[i],nByte - i,iDec,&nLen);
		i += nLen;
		if( cp == MB_BAD_CODE ){
			/* php substitutes '?' for an error character and leaves the word
			 * boundary exactly as it found it, the way a case-ignorable
			 * character does: "\xffab" titles to "?Ab" (the run did not open the
			 * word, 'a' still does) and "a\xffb" to "A?b" ('b' is still
			 * mid-word). Reading FORWARD it is not ignorable — it ends the scan
			 * for a following cased character, so `ΑΣ\xffΑ` still lowers its
			 * sigma to the final form. */
			MbSubstAppend(pCtx,&sOut,iEnc,-1);
			continue;
		}
		/* Every character is mapped — an uncased one simply has no mapping to
		 * apply, and a case-ignorable one that HAS a mapping still takes it
		 * (U+0345 title-cases to iota); what ignorable means is that the word
		 * boundary is left exactly as it was found. */
		MbMapOne(pCtx,&sOut,cp,
			(iMode & ~MB_MAP_SIMPLE) == 2 ? ((bWordStart ? 2 : 0) | (iMode & MB_MAP_SIMPLE)) : iMode,iEnc,
			(iMode == 0 || iMode == 2) && bPrevCased && !MbCasedFollows(z,i,nByte,iDec));
		if( !MbIsCaseIgnorable(cp) ){
			bPrevCased = MbIsCased(cp);
			bWordStart = !bPrevCased;
		}
	}
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
	return PH7_OK;
}
/* string mb_ucfirst/mb_lcfirst(string $string, ?string $encoding = null) — php 8.4 */
static int PH7_builtin_mb_ucfirst(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zIn,*zFunc;
	int nByte,iEnc;
	sxu32 cp,nLen;
	SyBlob sOut;
	if( nArg < 1 ){
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	zFunc = ph7_function_name(pCtx);
	iEnc = MbEncodingArg(pCtx,nArg > 1 ? apArg[1] : 0,zFunc,2);
	if( iEnc < 0 ){
		return PH7_OK;
	}
	if( MbEncIsStateful(iEnc) || MbEncIsCell(iEnc) ){
		/* php's head and tail are two slices, each written back on its own:
		 * the head's run closes before the tail's opens */
		mb_text sIn,sHead;
		SyBlob sU8;
		int rc;
		zIn = ph7_value_to_string(apArg[0],&nByte);
		SyZero(&sIn,sizeof(sIn));
		SyZero(&sHead,sizeof(sHead));
		if( (rc = MbTextDecode(pCtx,&sIn,zIn,(sxu32)nByte,iEnc,0)) != PH7_OK ){
			return rc;
		}
		if( sIn.nChar == 0 || sIn.aCode[0] == MB_BAD_CODE ){
			/* nothing, or an error character, which carries no case */
			ph7_result_string(pCtx,zIn,nByte);
			return PH7_OK;
		}
		SyBlobInit(&sU8,&pCtx->pVm->sAllocator);
		MbMapOne(pCtx,&sU8,sIn.aCode[0],zFunc[3] == 'u' ? 2 : 0,MB_ENC_UTF8,0);
		rc = MbTextDecode(pCtx,&sHead,(const char *)SyBlobData(&sU8),SyBlobLength(&sU8),MB_ENC_UTF8,0);
		if( rc == PH7_OK ){
			if( sHead.nChar == 1 && sHead.aCode[0] == sIn.aCode[0] ){
				ph7_result_string(pCtx,zIn,nByte);   /* nothing to change */
			}else{
				SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
				MbAppendUtf7Codes(pCtx,&sOut,&sHead,0,sHead.nChar,iEnc);
				if( sIn.nChar > 1 ){
					MbAppendUtf7Codes(pCtx,&sOut,&sIn,1,sIn.nChar,iEnc);
				}
				ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
				SyBlobRelease(&sOut);
			}
		}
		SyBlobRelease(&sU8);
		return rc;
	}
	zIn = ph7_value_to_string(apArg[0],&nByte);
	if( nByte < 1 ){
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	if( MbEncIsUtf16(iEnc) ){
		/* php's head and tail are slices, which UTF-16 decodes for: the first
		 * character after the mark case-mapped, the rest written back */
		int iDec = iEnc;
		sxu32 iAt = MbBomStart((const unsigned char *)zIn,(sxu32)nByte,&iDec);
		if( iAt >= (sxu32)nByte ){
			/* no character after the mark: an empty head, which matches */
			ph7_result_string(pCtx,zIn,nByte);
			return PH7_OK;
		}
		SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
		if( iAt < (sxu32)nByte ){
			cp = MbNextCode((const unsigned char *)&zIn[iAt],(sxu32)nByte - iAt,iDec,&nLen);
			if( cp == MB_BAD_CODE ){
				MbSubstAppend(pCtx,&sOut,iEnc,-1);
			}else{
				sxu32 nHead;
				MbMapOne(pCtx,&sOut,cp,zFunc[3] == 'u' ? 2 : 0,iEnc,0);
				if( MbNextCode((const unsigned char *)SyBlobData(&sOut),SyBlobLength(&sOut),iEnc,&nHead) == cp
				 && nHead == SyBlobLength(&sOut) ){
					/* the head had nothing to change: php hands the ORIGINAL string
					 * back, its mark and byte order included */
					SyBlobRelease(&sOut);
					ph7_result_string(pCtx,zIn,nByte);
					return PH7_OK;
				}
			}
			MbConvertBuffer(pCtx,&sOut,&zIn[iAt + nLen],(sxu32)nByte - iAt - nLen,iDec,iEnc);
		}
		ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
		SyBlobRelease(&sOut);
		return PH7_OK;
	}
	if( MbEncReadsBom(iEnc) ){
		/* UCS-2, UCS-4, UTF-32: php's head is mb_substr($s, 0, 1), which slices
		 * fixed units without decoding -- so a leading byte-order mark IS the head
		 * -- and the case mapping it then runs decodes, consuming the mark into
		 * nothing. An empty head is no match for the mark, so the answer is the
		 * tail alone, as raw units: mb_ucfirst("\xFF\xFEa\0", "UCS-2") is "a\0". */
		int iDec = iEnc;
		sxu32 nMark = MbBomStart((const unsigned char *)zIn,(sxu32)nByte,&iDec);
		if( nMark > 0 ){
			ph7_result_string(pCtx,&zIn[nMark],nByte - (int)nMark);
			return PH7_OK;
		}
	}
	cp = MbNextCode((const unsigned char *)zIn,(sxu32)nByte,iEnc,&nLen);
	if( cp == MB_BAD_CODE && iEnc == MB_ENC_UTF8 ){
		/* An error character carries no case, so nothing changes and php hands
		 * back the string it was given, bytes and all. (Under ASCII the same
		 * character is not one php can write, so it substitutes — that is php's
		 * own difference between the two, not a shortcut here.) */
		ph7_result_string(pCtx,zIn,nByte);
		return PH7_OK;
	}
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	if( cp == MB_BAD_CODE ){
		MbSubstAppend(pCtx,&sOut,iEnc,-1);
	}else{
		/* mb_Ucfirst TITLE-cases (php: 'ß' becomes 'Ss', where upper-casing it is
		 * 'SS'); mb_lcfirst lowers, and a leading Σ is never a FINAL sigma
		 * because nothing precedes it. */
		MbMapOne(pCtx,&sOut,cp,zFunc[3] == 'u' ? 2 : 0,iEnc,0);
	}
	if( SyBlobLength(&sOut) == nLen
	 && SyMemcmp(SyBlobData(&sOut),zIn,nLen) == 0 ){
		/* The first character had nothing to change, so php returns the ORIGINAL
		 * string — which is what keeps an ill-formed run further along from being
		 * substituted by a call that did no work. */
		SyBlobRelease(&sOut);
		ph7_result_string(pCtx,zIn,nByte);
		return PH7_OK;
	}
	if( iEnc == MB_ENC_UTF8 ){
		/* The rest rides through the same decode/re-encode a slice takes, so an
		 * ill-formed run in it becomes '?' — mb_ucfirst("a\xffb") is "A?b". */
		SyBlob sTail;
		SyBlobInit(&sTail,&pCtx->pVm->sAllocator);
		MbBlobSubstituted(pCtx,&sTail,&zIn[nLen],(sxu32)nByte - nLen);
		SyBlobAppend(&sOut,SyBlobData(&sTail),SyBlobLength(&sTail));
		SyBlobRelease(&sTail);
	}else{
		SyBlobAppend(&sOut,&zIn[nLen],(sxu32)nByte - nLen);
	}
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
	return PH7_OK;
}
/* string mb_strtolower/mb_strtoupper(string $string, ?string $encoding) */
static int PH7_builtin_mb_strtolower(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zIn,*zFunc;
	int nByte,iEnc;
	if( nArg < 1 ){
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	zFunc = ph7_function_name(pCtx);
	iEnc = MbEncodingArg(pCtx,nArg > 1 ? apArg[1] : 0,zFunc,2);
	if( iEnc < 0 ){
		return PH7_OK;
	}
	if( MbEncIsStateful(iEnc) || MbEncIsCell(iEnc) ){
		return MbUtf7Pivot(pCtx,nArg,apArg,1,iEnc,PH7_builtin_mb_strtolower,0);
	}
	zIn = ph7_value_to_string(apArg[0],&nByte);
	return MbCaseTransform(pCtx,zIn,(sxu32)nByte,
		zFunc[sizeof("mb_strto")-1] == 'u' ? 1 : 0,iEnc); /* mb_strtoUpper */
}
/* string mb_convert_case(string $string, int $mode, ?string $encoding) */
static int PH7_builtin_mb_convert_case(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zIn;
	int nByte,iMode,iEnc;
	if( nArg < 2 ){
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	iEnc = MbEncodingArg(pCtx,nArg > 2 ? apArg[2] : 0,"mb_convert_case",3);
	if( iEnc < 0 ){
		return PH7_OK;
	}
	if( MbEncIsStateful(iEnc) || MbEncIsCell(iEnc) ){
		return MbUtf7Pivot(pCtx,nArg,apArg,2,iEnc,PH7_builtin_mb_convert_case,0);
	}
	iMode = PH7_ValueToIntSat(apArg[1]);
	if( iMode < 0 || iMode > 7 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"mb_convert_case(): Argument #2 ($mode) must be one of the MB_CASE_* constants");
	}
	zIn = ph7_value_to_string(apArg[0],&nByte);
	/* php: MB_CASE_UPPER=0, MB_CASE_LOWER=1, MB_CASE_TITLE=2, MB_CASE_FOLD=3, and
	 * the same four again from 4 as their *_SIMPLE forms */
	{
		static const int aTransform[] = { 1, 0, 2, 3 };
		return MbCaseTransform(pCtx,zIn,(sxu32)nByte,
			aTransform[iMode & 3] | ((iMode & 4) ? MB_MAP_SIMPLE : 0),iEnc);
	}
}
/*
 * string mb_convert_kana(string $string, string $mode = "KV", ?string $encoding = null)
 *
 * php's flag letters, bit i of the mode being "ARNSKHMCarnskhmcV"[i]: the upper
 * half widens (A all, R letters, N digits, S space, K and H halfwidth kana to
 * fullwidth katakana or hiragana, M the quotation marks and yen, C hiragana to
 * katakana), the lower half narrows the same sets (c katakana to hiragana), and
 * V glues a halfwidth kana to the voiced mark after it under K or H. The
 * conversions themselves are the generated table: a code point becomes what the
 * one selected flag covering it makes of it (two flags that cover the same one
 * agree), and only the glue reads the code point after.
 */
#include "builtin_mb_kana.h"
#define MB_KANA_V       0x10000
#define MB_KANA_K       0x0010
#define MB_KANA_H       0x0020
#define MB_KANA_C       0x0080
#define MB_KANA_LK      0x1000
#define MB_KANA_LH      0x2000
#define MB_KANA_LC      0x8000
static sxu32 MbKanaOne(sxu32 cp,int iMask,sxu32 *pSecond)
{
	int lo = 0,hi = (int)(sizeof(aMbKana)/sizeof(aMbKana[0])) - 1;
	*pSecond = 0;
	if( cp > 0xFFFF ){
		return cp;
	}
	while( lo < hi ){
		int mid = (lo + hi) / 2;
		if( aMbKana[mid].iCp < cp ){
			lo = mid + 1;
		}else{
			hi = mid;
		}
	}
	for( ; lo < (int)(sizeof(aMbKana)/sizeof(aMbKana[0])) && aMbKana[lo].iCp == cp ; lo++ ){
		if( aMbKana[lo].iMask & iMask ){
			*pSecond = aMbKana[lo].iOut2;
			return aMbKana[lo].iOut1;
		}
	}
	return cp;
}
static sxu32 MbKanaGlue(sxu32 cp,sxu32 iMark,int iMask)
{
	sxu32 i;
	for( i = 0 ; i < sizeof(aMbKanaGlue)/sizeof(aMbKanaGlue[0]) ; i++ ){
		if( aMbKanaGlue[i].iKana == cp && aMbKanaGlue[i].iMark == iMark ){
			return (iMask & MB_KANA_K) ? aMbKanaGlue[i].iK : aMbKanaGlue[i].iH;
		}
	}
	return 0;
}
/* CP50220's writer turns halfwidth katakana into fullwidth ones first -- a
 * voiced mark after one glued to it -- as mb_convert_kana()'s "KV" does. pW is
 * code points as UCS-4BE, rewritten in place; answers the new length. */
static sxu32 MbCp50220Fold(SyBlob *pW)
{
	unsigned char *w = (unsigned char *)SyBlobData(pW);
	sxu32 n = SyBlobLength(pW) / 4,i,o = 0;
	for( i = 0 ; i < n ; i++ ){
		sxu32 cp = (sxu32)w[4*i] << 24 | (sxu32)w[4*i+1] << 16 | (sxu32)w[4*i+2] << 8 | w[4*i+3],cp2,g = 0;
		if( i + 1 < n ){
			sxu32 nx = (sxu32)w[4*i+4] << 24 | (sxu32)w[4*i+5] << 16 | (sxu32)w[4*i+6] << 8 | w[4*i+7];
			if( nx == 0xFF9E || nx == 0xFF9F ){
				g = MbKanaGlue(cp,nx,MB_KANA_K | MB_KANA_V);
			}
		}
		if( g ){
			cp = g;
			i++;
		}else{
			cp = MbKanaOne(cp,MB_KANA_K | MB_KANA_V,&cp2);
		}
		w[4*o] = (unsigned char)(cp >> 24); w[4*o+1] = (unsigned char)(cp >> 16);
		w[4*o+2] = (unsigned char)(cp >> 8); w[4*o+3] = (unsigned char)cp;
		o++;
	}
	pW->nByte = o * 4;
	return o;
}
static int PH7_builtin_mb_convert_kana(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	static const char zFlags[] = "ARNSKHMCarnskhmcV";
	const char *zIn;
	int nByte,iEnc,iMask = MB_KANA_K | MB_KANA_V,rc;
	mb_text sIn,sOut;
	sxu32 i,n;
	if( nArg < 1 ){
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	if( nArg > 1 ){
		int nMode,k;
		const char *zMode = ph7_value_to_string(apArg[1],&nMode);
		iMask = 0;
		for( k = 0 ; k < nMode ; k++ ){
			char c = zMode[k];
			sxu32 iAt;
			if( c == 0 ){
				/* php formats the flag with %c into a C string, which ends at
				 * a NUL flag: the message stops at its opening quote */
				return PH7_VmThrowException(pCtx,"ValueError",
					"mb_convert_kana(): Argument #2 ($mode) contains invalid flag: '");
			}
			if( SyByteFind(zFlags,sizeof(zFlags) - 1,c,&iAt) != SXRET_OK ){
				return PH7_VmThrowException(pCtx,"ValueError",
					"mb_convert_kana(): Argument #2 ($mode) contains invalid flag: '%c'",c);
			}
			iMask |= 1 << (int)iAt;
			if( c == 'A' ){
				iMask |= 0x0006;   /* all, and so letters and digits */
			}else if( c == 'a' ){
				iMask |= 0x0600;
			}
		}
		/* php refuses a mode that converts a set both ways, naming the first
		 * such pair it finds -- as the A/a it was written with when that is
		 * how the letters or digits got selected */
		if( ((iMask & 0xFF00) >> 8) & iMask ){
			int iBad = ((iMask & 0xFF00) >> 8) & iMask,b;
			char c1,c2;
			for( b = 0 ; (iBad & 1) == 0 ; iBad >>= 1,b++ );
			c1 = zFlags[b];
			c2 = zFlags[b + 8];
			if( (c1 == 'R' || c1 == 'N') && (iMask & 0x0001) ){
				c1 = 'A';
			}
			if( (c2 == 'r' || c2 == 'n') && (iMask & 0x0100) ){
				c2 = 'a';
			}
			return PH7_VmThrowException(pCtx,"ValueError",
				"mb_convert_kana(): Argument #2 ($mode) must not combine '%c' and '%c' flags",c1,c2);
		}
		if( (iMask & MB_KANA_H) && (iMask & MB_KANA_K) ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"mb_convert_kana(): Argument #2 ($mode) must not combine 'H' and 'K' flags");
		}
		if( (iMask & (MB_KANA_LH|MB_KANA_LK)) && (iMask & (MB_KANA_C|MB_KANA_LC)) ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"mb_convert_kana(): Argument #2 ($mode) must not combine '%c' and '%c' flags",
				(iMask & MB_KANA_LH) ? 'h' : 'k',(iMask & MB_KANA_C) ? 'C' : 'c');
		}
	}
	iEnc = MbEncodingArg(pCtx,nArg > 2 ? apArg[2] : 0,"mb_convert_kana",3);
	if( iEnc < 0 ){
		return PH7_OK;
	}
	if( MbEncIsStateful(iEnc) || MbEncIsCell(iEnc) ){
		return MbUtf7Pivot(pCtx,nArg,apArg,2,iEnc,PH7_builtin_mb_convert_kana,0);
	}
	zIn = ph7_value_to_string(apArg[0],&nByte);
	SyZero(&sIn,sizeof(sIn));
	if( (rc = MbTextDecode(pCtx,&sIn,zIn,(sxu32)nByte,iEnc,MB_TEXT_BOM)) != PH7_OK ){
		return rc;
	}
	/* a narrowed kana may come out as two code points */
	SyZero(&sOut,sizeof(sOut));
	sOut.aCode = (sxu32 *)ph7_context_alloc_chunk(pCtx,
		(unsigned int)((sIn.nChar * 2 + 1) * sizeof(sxu32)),FALSE,TRUE);
	if( sOut.aCode == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	for( i = 0,n = 0 ; i < sIn.nChar ; i++ ){
		sxu32 cp = sIn.aCode[i],cp2;
		if( cp == MB_BAD_CODE ){
			sOut.aCode[n++] = cp;
			continue;
		}
		if( (iMask & MB_KANA_V) && (iMask & (MB_KANA_K|MB_KANA_H)) && i + 1 < sIn.nChar
		 && (sIn.aCode[i + 1] == 0xFF9E || sIn.aCode[i + 1] == 0xFF9F) ){
			sxu32 g = MbKanaGlue(cp,sIn.aCode[i + 1],iMask);
			if( g ){
				sOut.aCode[n++] = g;
				i++;
				continue;
			}
		}
		sOut.aCode[n++] = MbKanaOne(cp,iMask,&cp2);
		if( cp2 ){
			sOut.aCode[n++] = cp2;
		}
	}
	sOut.nChar = n;
	MbResultCodes(pCtx,&sOut,0,n,iEnc);
	return PH7_OK;
}
/* Shared search core: returns the character index of a match, or -1.
 *
 * iOfftCp is the LOWEST character index a match may start at; iMaxCp the highest,
 * or -1 for no upper bound. The pair is php's asymmetric strrpos rule (a negative
 * $offset is an upper bound counted back from the end, a non-negative one a lower
 * bound) — the same split StrRSearchWindow() applies to the 8-bit family. */
static sxi64 MbTextSearch(const mb_text *pH,const mb_text *pN,
	sxi64 iOfftCp,sxi64 iMaxCp,int bExactBad,int bReverse)
{
	sxi64 iFound = -1;
	sxu32 i,iFrom;
	if( pN->nChar == 0 || pN->nChar > pH->nChar ){
		return -1;
	}
	iFrom = (sxu32)(iOfftCp > 0 ? iOfftCp : 0);
	for( i = iFrom ; i + pN->nChar <= pH->nChar ; ++i ){
		if( iMaxCp >= 0 && (sxi64)i > iMaxCp ){
			break; /* past the window's upper bound; nothing later qualifies */
		}
		if( MbTextMatchAt(pH,i,pN,bExactBad) ){
			iFound = (sxi64)i;
			if( !bReverse ){
				break;
			}
			/* keep scanning for the last hit */
		}
	}
	return iFound;
}
/*
 * php's mblen_table for the encodings that have one: the byte length a lead
 * byte CLAIMS, read without looking at what follows. mb_str_split() walks this
 * and nothing else, so a lead byte swallows whatever comes after it --
 * "\xC3A" is one UTF-8 character there, "\x8FAB" one EUC-JP character. Swept
 * from php byte by byte. 0 is no table: the decoder decides.
 */
static int MbMblen(int iEnc,unsigned char c)
{
	if( iEnc == MB_ENC_UTF8 || MbEncIsU8m(iEnc) ){
		return (c >= 0xC2 && c <= 0xDF) ? 2 : (c >= 0xE0 && c <= 0xEF) ? 3 : (c >= 0xF0 && c <= 0xF4) ? 4 : 1;
	}
#ifdef PH7_ENABLE_JIS
	if( iEnc == MB_ENC_SJIS ){
		return ((c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xEF)) ? 2 : 1;
	}
	if( iEnc == MB_ENC_EUCJP || MbEncIsEucWin(iEnc) || iEnc == MB_ENC_EUCJP2004 ){
		return c == 0x8F ? 3 : (c == 0x8E || (c >= 0xA1 && c <= 0xFE)) ? 2 : 1;
	}
	if( iEnc == MB_ENC_SJIS2004 ){
		return ((c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC)) ? 2 : 1;
	}
	if( iEnc == MB_ENC_SJISMAC ){
		return ((c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xED)) ? 2 : 1;
	}
	if( MbEncIsMobSjis(iEnc) ){
		return ((c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC)) ? 2 : 1;
	}
	if( iEnc == MB_ENC_EUCKR ){
		return (c >= 0xA1 && c <= 0xFE) ? 2 : 1;
	}
	if( iEnc == MB_ENC_UHC ){
		return (c >= 0x81 && c <= 0xFE) ? 2 : 1;
	}
	if( iEnc == MB_ENC_EUCCN || iEnc == MB_ENC_EUCTW ){
		return (c >= 0xA1 && c <= 0xFE) ? 2 : 1;
	}
	if( iEnc == MB_ENC_CP936 || MbEncIsBig5(iEnc) ){
		return (c >= 0x81 && c <= 0xFE) ? 2 : 1;
	}
	if( MbEncIsCp932(iEnc) ){
		return ((c >= 0x81 && c <= 0x9F) || c >= 0xE0) ? 2 : 1;
	}
#endif /* PH7_ENABLE_JIS */
	return 0;
}
/*
 * php's mb_find_strpos() when the encoding IS UTF-8: no decoding at all. The
 * search is a byte search over the raw strings; a non-negative $offset walks
 * the lead-byte table (MbMblen) that many steps, a negative one walks back from
 * the end counting the bytes that are not continuation bytes (0x80..0xBF); and
 * the answer is how many such bytes come before the match. On valid UTF-8 that
 * is the character index; on invalid input a stray continuation byte counts for
 * nothing, so mb_strpos("\xA4\xA4x", "x") is 0.
 */
static const unsigned char * MbUtf8OffsetPtr(const unsigned char *z,const unsigned char *zEnd,sxi64 iOfft)
{
	const unsigned char *p;
	if( iOfft < 0 ){
		p = zEnd;
		while( iOfft < 0 ){
			if( p <= z ){
				return 0;
			}
			--p;
			if( (*p & 0xC0) != 0x80 ){
				iOfft++;
			}
		}
		return p;
	}
	p = z;
	while( iOfft-- > 0 ){
		if( p >= zEnd ){
			return 0;
		}
		p += MbMblen(MB_ENC_UTF8,*p);
	}
	/* php keeps a pointer a lead byte carried past the end; nothing lies there */
	return p > zEnd ? zEnd : p;
}
static sxi64 MbUtf8PtrOfft(const unsigned char *z,const unsigned char *p)
{
	sxi64 n = 0;
	for( ; z < p ; ++z ){
		if( (*z & 0xC0) != 0x80 ){
			n++;
		}
	}
	return n;
}
/* memmem forward (bRev 0) or backward over [zFrom,zEnd); 0 when absent */
static const unsigned char * MbMemFind(const unsigned char *zFrom,const unsigned char *zEnd,
	const unsigned char *zN,sxu32 nN,int bRev)
{
	const unsigned char *p;
	if( nN == 0 ){
		return bRev ? zEnd : zFrom;
	}
	if( zEnd < zFrom || (sxu32)(zEnd - zFrom) < nN ){
		return 0;
	}
	if( !bRev ){
		for( p = zFrom ; p + nN <= zEnd ; ++p ){
			if( *p == zN[0] && SyMemcmp(p,zN,nN) == 0 ){
				return p;
			}
		}
		return 0;
	}
	for( p = zEnd - nN ; ; --p ){
		if( *p == zN[0] && SyMemcmp(p,zN,nN) == 0 ){
			return p;
		}
		if( p == zFrom ){
			return 0;
		}
	}
}
static int MbUtf8StrposRaw(ph7_context *pCtx,const char *zFunc,const char *zH,int nH,
	const char *zN,int nN,sxi64 iOfft,int bRev)
{
	const unsigned char *z = (const unsigned char *)zH,*zEnd = z + nH,*pOff,*pFound;
	const unsigned char *zNd = (const unsigned char *)zN;
	pOff = MbUtf8OffsetPtr(z,zEnd,iOfft);
	if( pOff == 0 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"%s(): Argument #3 ($offset) must be contained in argument #1 ($haystack)",zFunc);
	}
	if( nH < nN ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( !bRev ){
		pFound = MbMemFind(pOff,zEnd,zNd,(sxu32)nN,0);
	}else if( iOfft >= 0 ){
		pFound = MbMemFind(pOff,zEnd,zNd,(sxu32)nN,1);
	}else{
		/* a negative offset bounds where the match may START, so the window
		 * reaches the needle's length past it */
		const unsigned char *pLim = MbUtf8OffsetPtr(pOff,zEnd,MbUtf8PtrOfft(zNd,zNd + nN));
		pFound = MbMemFind(z,pLim ? pLim : zEnd,zNd,(sxu32)nN,1);
	}
	if( pFound == 0 ){
		ph7_result_bool(pCtx,0);
	}else{
		ph7_result_int64(pCtx,MbUtf8PtrOfft(z,pFound));
	}
	return PH7_OK;
}
/* mb_strpos / mb_stripos / mb_strrpos / mb_strripos */
static int PH7_builtin_mb_strpos(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zH,*zN,*zFunc;
	mb_text sH,sN;
	int nH,nN,iEnc,rc;
	sxi64 iOfft = 0,iMax = -1,iPos,nCp;
	int bFold,bRev;
	if( nArg < 2 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zFunc = ph7_function_name(pCtx);
	/* "mb_str" + "pos" / "ipos" / "rpos" / "ripos" */
	bRev  = zFunc[sizeof("mb_str")-1] == 'r';
	bFold = zFunc[sizeof("mb_str")-1+(bRev?1:0)] == 'i';
	iEnc = MbEncodingArg(pCtx,nArg > 3 ? apArg[3] : 0,zFunc,4);
	if( iEnc < 0 ){
		return PH7_OK;
	}
	if( MbEncIsU8m(iEnc) && !bFold ){
		iEnc = MB_ENC_UTF8;   /* php's UTF-8 family: its raw bytes searched as UTF-8's are */
	}
	if( MbEncIsStateful(iEnc) || MbEncIsCell(iEnc) ){
		return MbUtf7Pivot(pCtx,nArg,apArg,3,iEnc,PH7_builtin_mb_strpos,0);
	}
	zH = ph7_value_to_string(apArg[0],&nH);
	zN = ph7_value_to_string(apArg[1],&nN);
	if( iEnc == MB_ENC_UTF8 && !bFold ){
		return MbUtf8StrposRaw(pCtx,zFunc,zH,nH,zN,nN,nArg > 2 ? ph7_value_to_int64(apArg[2]) : 0,bRev);
	}
	nCp = (sxi64)MbStrlen(zH,(sxu32)nH,iEnc);
	if( nArg > 2 ){
		iOfft = ph7_value_to_int64(apArg[2]);
		/* php requires -strlen <= $offset <= strlen, in CODE POINTS here, and
		 * raises rather than answering "not found" — the same rule the 8-bit
		 * family got, which these three were left out of: mb_strpos("abc","c",7)
		 * answered false, and false is what a genuine miss answers too. */
		if( iOfft < 0 ? (iOfft < -nCp) : (iOfft > nCp) ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"%s(): Argument #3 ($offset) must be contained in argument #1 ($haystack)",
				zFunc);
		}
		if( bRev ){
			/* A negative offset is an UPPER bound on where the match may START,
			 * not a start position: mb_strrpos("áéíóú","í",-1) is 2 in php, where
			 * counting it forward answered false — and -5 is php's false, where
			 * counting it forward answered 2. */
			if( iOfft < 0 ){
				iMax = nCp + iOfft;
				iOfft = 0;
			}
		}else if( iOfft < 0 ){
			iOfft = nCp + iOfft;
		}
	}
	if( nN > 0 && MbEncReadsBom(iEnc) ){
		/* php decodes the needle before it looks: one that is nothing but a
		 * byte-order mark is the EMPTY needle below */
		int iDecN = iEnc;
		if( MbBomStart((const unsigned char *)zN,(sxu32)nN,&iDecN) == (sxu32)nN ){
			nN = 0;
		}
	}
	if( nN == 0 ){
		/* php 8 matches an EMPTY needle at the offset itself (and, searching
		 * backwards, at the last position the window allows) — `mb_strpos("abc","")`
		 * is 0 and `mb_strrpos("abc","")` is 3. These three answered false, which is
		 * also what a genuine miss answers; the 8-bit family already had the rule. */
		iPos = bRev ? (iMax >= 0 ? iMax : nCp) : iOfft;
		if( iPos > nCp ){
			iPos = nCp;
		}
		if( iPos < iOfft ){
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		ph7_result_int64(pCtx,iPos);
		return PH7_OK;
	}
	SyZero(&sH,sizeof(sH));
	SyZero(&sN,sizeof(sN));
	rc = MbTextDecode(pCtx,&sH,zH,(sxu32)nH,iEnc,(bFold ? MB_TEXT_FOLD : 0)|MB_TEXT_SEARCH);
	if( rc == PH7_OK ){
		rc = MbTextDecode(pCtx,&sN,zN,(sxu32)nN,iEnc,(bFold ? MB_TEXT_FOLD : 0)|MB_TEXT_SEARCH);
	}
	if( rc != PH7_OK ){
		return rc;   /* the decode already raised; do not raise a second time */
	}
	iPos = MbTextSearch(&sH,&sN,iOfft,iMax,iEnc == MB_ENC_UTF8 && !bFold,bRev);
	if( iPos < 0 ){
		ph7_result_bool(pCtx,0);
	}else{
		ph7_result_int64(pCtx,iPos);
	}
	return PH7_OK;
}
/* Characters [iFrom,iTo) of pText written back in iEnc, an error character as
 * the substitute -- php's slice of an encoding it has to decode to cut (UTF-16).
 * The plain name writes big-endian. */
static void MbAppendCodes(ph7_context *pCtx,SyBlob *pOut,const mb_text *pText,sxu32 iFrom,sxu32 iTo,int iEnc)
{
	sxu32 k;
	for( k = iFrom ; k < iTo ; k++ ){
		if( pText->aCode[k] == MB_BAD_CODE ){
			MbSubstAppend(pCtx,pOut,iEnc,-1);
		}else{
			MbAppendCode(pCtx,pOut,pText->aCode[k],iEnc);
		}
	}
}
/* The bytes zIn[iFrom,iTo), read in iDec, written back in iEnc: a slice of an
 * encoding php decodes to cut (UTF-16), whose error characters come out as the
 * substitute and whose plain name comes out big-endian. */
static void MbResultRange(ph7_context *pCtx,const char *zIn,sxu32 iFrom,sxu32 iTo,int iDec,int iEnc)
{
	SyBlob sOut;
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	MbConvertBuffer(pCtx,&sOut,&zIn[iFrom],iTo - iFrom,iDec,iEnc);
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
}
/* Characters [iFrom,iTo) of pText as one UTF-7 stretch, closed where it ends. */
static void MbAppendUtf7Codes(ph7_context *pCtx,SyBlob *pOut,const mb_text *pText,sxu32 iFrom,sxu32 iTo,int iEnc)
{
	mb_utf7_out sOut;
	sxu32 k;
#ifdef PH7_ENABLE_JIS
	if( MbEncIsJ2004(iEnc) ){
		/* JIS X 0213's stretch: a base and its mark back into their cell */
		MbJ2004Write(pCtx,pOut,&pText->aCode[iFrom],iTo - iFrom,iEnc);
		return;
	}
	if( iEnc == MB_ENC_SJISMAC ){
		MbMacWrite(pCtx,pOut,&pText->aCode[iFrom],iTo - iFrom);
		return;
	}
	if( MbEncIsMob(iEnc) ){
		MbMobWrite(pCtx,pOut,&pText->aCode[iFrom],iTo - iFrom,iEnc);
		return;
	}
#endif
	if( MbEncIsShifted(iEnc) ){
		/* ISO-2022-JP's stretch: its code points (substitutes decided), then
		 * shifted, back in ASCII where it ends */
		mb_jis_out sJis;
		SyBlob sW;
		const unsigned char *w;
		SyBlobInit(&sW,&pCtx->pVm->sAllocator);
#ifdef PH7_ENABLE_JIS
		if( iEnc == MB_ENC_ISO2022JP2004 ){
			MbJ2004Write(pCtx,&sW,&pText->aCode[iFrom],iTo - iFrom,iEnc);
		}else if( iEnc == MB_ENC_ISO2022JPKDDI ){
			MbKjWrite(pCtx,&sW,&pText->aCode[iFrom],iTo - iFrom);
		}else
#endif
		MbAppendCodes(pCtx,&sW,pText,iFrom,iTo,iEnc);
		sJis.pOut = pOut;
		sJis.iEnc = iEnc;
		sJis.iState = MB_JS_ASCII;
		if( iTo > iFrom ){
			MbShiftedBegin(&sJis);
		}
		if( iEnc == MB_ENC_CP50220 ){
			MbCp50220Fold(&sW);
		}
		w = (const unsigned char *)SyBlobData(&sW);
		for( k = 0 ; k + 4 <= SyBlobLength(&sW) ; k += 4 ){
			MbJis2022Put(&sJis,(sxu32)w[k] << 24 | (sxu32)w[k+1] << 16 | (sxu32)w[k+2] << 8 | w[k+3]);
		}
		MbJis2022Close(&sJis);
		SyBlobRelease(&sW);
		return;
	}
	SyZero(&sOut,sizeof(sOut));
	sOut.pOut = pOut;
	sOut.bImap = iEnc == MB_ENC_UTF7IMAP;
	for( k = iFrom ; k < iTo ; k++ ){
		sxu32 cp = pText->aCode[k];
		if( cp == MB_BAD_CODE ){
			cp = (sxu32)pCtx->pVm->iMbSubstitute;   /* the substitute's code point */
		}
		MbUtf7Put(&sOut,cp);
	}
	MbUtf7Close(&sOut,-1);
}
static void MbResultCodes(ph7_context *pCtx,const mb_text *pText,sxu32 iFrom,sxu32 iTo,int iEnc)
{
	SyBlob sOut;
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	MbAppendCodes(pCtx,&sOut,pText,iFrom,iTo,iEnc);
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
}
/* Hand back pText's characters [iFrom,iTo) as the call result: the byte range
 * they occupy, decoded and re-encoded under UTF-8 (so an ill-formed run inside
 * it becomes '?', the rule every UTF-8 slice here follows) and copied verbatim
 * under a one-byte encoding, where a slice is a byte range and nothing else. */
static void MbResultSlice(ph7_context *pCtx,const mb_text *pText,sxu32 iFrom,sxu32 iTo,int iEnc)
{
	sxu32 iOfft = pText->aOfft[iFrom],iEnd = pText->aOfft[iTo];
	if( MbEncIsUtf16(iEnc) ){
		/* the bytes as they were, not the codes: a case-blind search folded those */
		MbResultRange(pCtx,pText->zIn,iOfft,iEnd,pText->iDec,iEnc);
		return;
	}
	if( iEnc != MB_ENC_UTF8 ){
		ph7_result_string(pCtx,&pText->zIn[iOfft],(int)(iEnd - iOfft));
		return;
	}
	MbResultSubstituted(pCtx,&pText->zIn[iOfft],iEnd - iOfft);
}
/*
 * string|false mb_strstr / mb_stristr / mb_strrchr / mb_strrichr(
 *     string $haystack, string $needle, bool $before_needle = false,
 *     ?string $encoding = null)
 *
 * The four are one routine over two flags, as php has them: fold the case or
 * not, take the FIRST match or the LAST. php's mb_strrchr is not the 8-bit
 * strrchr — it searches for the whole needle, not for its first character —
 * and an EMPTY needle matches at the position the direction starts from, so
 * mb_strstr("abc","") is "abc" and mb_strrchr("abc","") is "".
 */
static int PH7_builtin_mb_strstr(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zH,*zN,*zFunc;
	mb_text sH,sN;
	int nH,nN,iEnc,rc,bBefore = 0,bFold,bRev;
	sxi64 iPos;
	if( nArg < 2 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zFunc = ph7_function_name(pCtx);
	/* "mb_str" + "str" / "istr" / "rchr" / "richr" */
	bRev  = zFunc[sizeof("mb_str")-1] == 'r';
	bFold = zFunc[sizeof("mb_str")-1+(bRev?1:0)] == 'i';
	iEnc = MbEncodingArg(pCtx,nArg > 3 ? apArg[3] : 0,zFunc,4);
	if( iEnc < 0 ){
		return PH7_OK;
	}
#ifdef PH7_ENABLE_JIS
	if( MbEncIsU8m(iEnc) && !bFold ){
		/* php's UTF-8 family: the match found in the raw bytes and counted
		 * as UTF-8's characters, the string then cut at that count DECODED
		 * and written back by the carrier's writer */
		const unsigned char *zU,*pFound;
		SyBlob sOut;
		if( nArg > 2 ){
			bBefore = ph7_value_to_bool(apArg[2]);
		}
		zH = ph7_value_to_string(apArg[0],&nH);
		zN = ph7_value_to_string(apArg[1],&nN);
		zU = (const unsigned char *)zH;
		pFound = MbMemFind(zU,zU + nH,(const unsigned char *)zN,(sxu32)nN,bRev);
		if( pFound == 0 ){
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		iPos = MbUtf8PtrOfft(zU,pFound);
		SyZero(&sH,sizeof(sH));
		rc = MbTextDecode(pCtx,&sH,zH,(sxu32)nH,iEnc,0);
		if( rc != PH7_OK ){
			return rc;
		}
		if( iPos > (sxi64)sH.nChar ){
			iPos = (sxi64)sH.nChar;
		}
		SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
		MbAppendUtf7Codes(pCtx,&sOut,&sH,bBefore ? 0 : (sxu32)iPos,bBefore ? (sxu32)iPos : sH.nChar,iEnc);
		ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
		SyBlobRelease(&sOut);
		return PH7_OK;
	}
#endif
	if( MbEncIsStateful(iEnc) || MbEncIsCell(iEnc) ){
		return MbUtf7Pivot(pCtx,nArg,apArg,3,iEnc,PH7_builtin_mb_strstr,0);
	}
	if( nArg > 2 ){
		bBefore = ph7_value_to_bool(apArg[2]);
	}
	zH = ph7_value_to_string(apArg[0],&nH);
	zN = ph7_value_to_string(apArg[1],&nN);
	SyZero(&sH,sizeof(sH));
	SyZero(&sN,sizeof(sN));
	rc = MbTextDecode(pCtx,&sH,zH,(sxu32)nH,iEnc,(bFold ? MB_TEXT_FOLD : 0)|MB_TEXT_SEARCH);
	if( rc == PH7_OK ){
		rc = MbTextDecode(pCtx,&sN,zN,(sxu32)nN,iEnc,(bFold ? MB_TEXT_FOLD : 0)|MB_TEXT_SEARCH);
	}
	if( rc != PH7_OK ){
		return rc;
	}
	if( iEnc == MB_ENC_UTF8 && !bFold ){
		/* php finds the match the raw way (MbUtf8StrposRaw()) and then cuts
		 * the DECODED string at that number, so a stray continuation byte,
		 * which the count skips, moves the cut */
		const unsigned char *zU = (const unsigned char *)zH;
		const unsigned char *pFound = MbMemFind(zU,zU + nH,(const unsigned char *)zN,(sxu32)nN,bRev);
		iPos = pFound ? MbUtf8PtrOfft(zU,pFound) : -1;
	}else if( sN.nChar == 0 ){
		iPos = bRev ? (sxi64)sH.nChar : 0;
	}else{
		iPos = MbTextSearch(&sH,&sN,0,-1,0,bRev);
	}
	if( iPos < 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( bBefore ){
		MbResultSlice(pCtx,&sH,0,(sxu32)iPos,iEnc);
	}else{
		MbResultSlice(pCtx,&sH,(sxu32)iPos,sH.nChar,iEnc);
	}
	return PH7_OK;
}
/*
 * int mb_substr_count(string $haystack, string $needle, ?string $encoding = null)
 *
 * Non-overlapping, like the 8-bit substr_count: a match consumes its own
 * characters, so "aaa" contains ONE "aa". An empty needle is php's ValueError
 * rather than an infinite answer. Error characters compare equal to each other
 * here whatever the encoding — this is the one search php does not tell two
 * ill-formed runs apart in.
 */
static int PH7_builtin_mb_substr_count(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zH,*zN;
	mb_text sH,sN;
	int nH,nN,iEnc,rc;
	sxu32 i;
	ph7_int64 nCount = 0;
	if( nArg < 2 ){
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	iEnc = MbEncodingArg(pCtx,nArg > 2 ? apArg[2] : 0,"mb_substr_count",3);
	if( iEnc < 0 ){
		return PH7_OK;
	}
	if( MbEncIsStateful(iEnc) || MbEncIsCell(iEnc) ){
		return MbUtf7Pivot(pCtx,nArg,apArg,2,iEnc,PH7_builtin_mb_substr_count,0);
	}
	zH = ph7_value_to_string(apArg[0],&nH);
	zN = ph7_value_to_string(apArg[1],&nN);
	if( nN > 0 && MbEncReadsBom(iEnc) ){
		/* php decodes the needle first: a byte-order mark alone is empty */
		int iDecN = iEnc;
		if( MbBomStart((const unsigned char *)zN,(sxu32)nN,&iDecN) == (sxu32)nN ){
			nN = 0;
		}
	}
	if( nN < 1 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"mb_substr_count(): Argument #2 ($needle) must not be empty");
	}
	SyZero(&sH,sizeof(sH));
	SyZero(&sN,sizeof(sN));
	rc = MbTextDecode(pCtx,&sH,zH,(sxu32)nH,iEnc,MB_TEXT_SEARCH);
	if( rc == PH7_OK ){
		rc = MbTextDecode(pCtx,&sN,zN,(sxu32)nN,iEnc,MB_TEXT_SEARCH);
	}
	if( rc != PH7_OK ){
		return rc;
	}
	for( i = 0 ; sN.nChar > 0 && i + sN.nChar <= sH.nChar ; ){
		if( MbTextMatchAt(&sH,i,&sN,0) ){
			nCount++;
			i += sN.nChar;
		}else{
			i++;
		}
	}
	ph7_result_int64(pCtx,nCount);
	return PH7_OK;
}
/*
 * string mb_str_pad(string $string, int $length, string $pad_string = " ",
 *                   int $pad_type = STR_PAD_RIGHT, ?string $encoding = null)
 *
 * php 8.3's multibyte str_pad: $length is a count of CHARACTERS, not of bytes
 * and not of columns — mb_str_pad("日",4,"ab") is 日 plus three characters, not
 * two. STR_PAD_BOTH splits the shortfall with the smaller half on the LEFT, the
 * rule str_pad() has had all along.
 */
static int PH7_builtin_mb_str_pad(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zIn,*zPad = " ";
	mb_text sIn,sPad;
	int nByte,nPad = 1,iEnc,rc,iType = 1;
	sxi64 iLen;
	sxu32 nLeft,nRight,nMissing,i;
	SyBlob sOut;
	if( nArg < 2 ){
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	iEnc = MbEncodingArg(pCtx,nArg > 4 ? apArg[4] : 0,"mb_str_pad",5);
	if( iEnc < 0 ){
		return PH7_OK;
	}
	iLen = ph7_value_to_int64(apArg[1]);
	if( nArg > 2 ){
		zPad = ph7_value_to_string(apArg[2],&nPad);
	}
	if( nPad < 1 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"mb_str_pad(): Argument #3 ($pad_string) must not be empty");
	}
	if( nArg > 3 ){
		iType = PH7_ValueToIntSat(apArg[3]);
	}
	if( iType < 0 || iType > 2 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"mb_str_pad(): Argument #4 ($pad_type) must be STR_PAD_LEFT, STR_PAD_RIGHT, or STR_PAD_BOTH");
	}
	zIn = ph7_value_to_string(apArg[0],&nByte);
	if( MbEncFixedWidth(iEnc) ){
		/* php's own arithmetic, which never decodes a fixed width: both lengths
		 * are whole units, a full repeat appends the pad string's raw bytes
		 * (partial unit and all), and the rest is a raw slice of whole units.
		 * A pad string with no whole unit is "empty" -- once padding is due. */
		sxu32 w = MbEncFixedWidth(iEnc),nInU = (sxu32)nByte / w,nPadU = (sxu32)nPad / w,j,k;
		if( iLen <= (sxi64)nInU ){
			ph7_result_string(pCtx,zIn,nByte);
			return PH7_OK;
		}
		if( nPadU == 0 ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"mb_str_pad(): Argument #3 ($pad_string) must not be empty");
		}
		nMissing = (sxu32)(iLen - (sxi64)nInU);
		nLeft = (iType == 0) ? nMissing : ((iType == 2) ? nMissing / 2 : 0);
		nRight = nMissing - nLeft;
		SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
		for( k = 0 ; k < 2 ; k++ ){
			sxu32 nSide = k == 0 ? nLeft : nRight;
			if( k == 1 ){
				SyBlobAppend(&sOut,zIn,(sxu32)nByte);
			}
			for( j = 0 ; j < nSide / nPadU ; j++ ){
				SyBlobAppend(&sOut,zPad,(sxu32)nPad);
			}
			SyBlobAppend(&sOut,zPad,(nSide % nPadU) * w);
		}
		ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
		SyBlobRelease(&sOut);
		return PH7_OK;
	}
	SyZero(&sIn,sizeof(sIn));
	SyZero(&sPad,sizeof(sPad));
	rc = MbTextDecode(pCtx,&sIn,zIn,(sxu32)nByte,iEnc,MbEncIsUtf16(iEnc) ? MB_TEXT_BOM : 0);
	if( rc == PH7_OK ){
		rc = MbTextDecode(pCtx,&sPad,zPad,(sxu32)nPad,iEnc,0);
	}
	if( rc != PH7_OK ){
		return rc;
	}
	if( iLen <= (sxi64)sIn.nChar || (sPad.nChar == 0 && !MbEncIsStateful(iEnc)) ){
		/* php hands the original back when there is nothing to add */
		ph7_result_string(pCtx,zIn,nByte);
		return PH7_OK;
	}
	if( sPad.nChar == 0 ){
		/* a UTF-7 pad string can hold no character at all (`+`) */
		return PH7_VmThrowException(pCtx,"ValueError",
			"mb_str_pad(): Argument #3 ($pad_string) must not be empty");
	}
	nMissing = (sxu32)(iLen - (sxi64)sIn.nChar);
	nLeft = (iType == 0) ? nMissing : ((iType == 2) ? nMissing / 2 : 0);
	nRight = nMissing - nLeft;
	if( MbEncIsStateful(iEnc) ){
		/* php's arithmetic over raw bytes: whole repeats of the pad string as
		 * given, the rest the first characters of it written back, the input
		 * as given */
		sxu32 k,j;
		SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
		for( k = 0 ; k < 2 ; k++ ){
			sxu32 nSide = k == 0 ? nLeft : nRight;
			if( k == 1 ){
				SyBlobAppend(&sOut,zIn,(sxu32)nByte);
			}
			for( j = 0 ; j < nSide / sPad.nChar ; j++ ){
				SyBlobAppend(&sOut,zPad,(sxu32)nPad);
			}
			if( nSide % sPad.nChar ){
				MbAppendUtf7Codes(pCtx,&sOut,&sPad,0,nSide % sPad.nChar,iEnc);
			}
		}
		ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
		SyBlobRelease(&sOut);
		return PH7_OK;
	}
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	for( i = 0 ; i < nLeft ; ++i ){
		sxu32 k = i % sPad.nChar;
		SyBlobAppend(&sOut,&sPad.zIn[sPad.aOfft[k]],sPad.aOfft[k+1] - sPad.aOfft[k]);
	}
	SyBlobAppend(&sOut,zIn,(sxu32)nByte);
	for( i = 0 ; i < nRight ; ++i ){
		sxu32 k = i % sPad.nChar;
		SyBlobAppend(&sOut,&sPad.zIn[sPad.aOfft[k]],sPad.aOfft[k+1] - sPad.aOfft[k]);
	}
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
	return PH7_OK;
}
/* The byte offset of the character containing byte i — the boundary at or
 * BEFORE it, which is the direction mb_strcut rounds in on both ends. */
static sxu32 MbCutBoundary(const mb_text *pText,sxu32 iByte)
{
	sxu32 iLo = 0,iHi = pText->nChar;
	if( iByte >= pText->nByte ){
		return pText->nByte;
	}
	while( iLo < iHi ){
		sxu32 iMid = iLo + (iHi - iLo) / 2;
		if( pText->aOfft[iMid] <= iByte ){
			iLo = iMid + 1;
		}else{
			iHi = iMid;
		}
	}
	return pText->aOfft[iLo - 1];
}
/*
 * string mb_strcut(string $string, int $start, ?int $length = null,
 *                  ?string $encoding = null)
 *
 * mb_substr's byte-counting cousin: $start and $length are BYTES, and an offset
 * that lands inside a character rounds BACK to where that character began —
 * which is the whole point of the function, since the answer is always a
 * sequence of whole characters. A negative $length is a count of bytes to leave
 * off the end, measured from the $start php was GIVEN rather than from the
 * rounded one (mb_strcut("áéí",1,-2) is "á", not "áé").
 */
static int PH7_builtin_mb_strcut(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zIn;
	mb_text sIn;
	int nByte,iEnc,rc;
	sxi64 iStart,iLen;
	sxu32 iFrom,iTo;
	if( nArg < 2 ){
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	iEnc = MbEncodingArg(pCtx,nArg > 3 ? apArg[3] : 0,"mb_strcut",4);
	if( iEnc < 0 ){
		return PH7_OK;
	}
	zIn = ph7_value_to_string(apArg[0],&nByte);
	iStart = ph7_value_to_int64(apArg[1]);
	if( iStart < 0 ){
		iStart += nByte;
		if( iStart < 0 ){
			iStart = 0;
		}
	}
	if( iStart > nByte ){
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	if( nArg > 2 && !ph7_value_is_null(apArg[2]) ){
		iLen = ph7_value_to_int64(apArg[2]);
		if( iLen < 0 ){
			iLen += (sxi64)nByte - iStart;
		}
	}else{
		iLen = (sxi64)nByte;   /* to the end, from wherever the start rounds to */
	}
	if( iLen < 0 ){
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	if( MbEncIsUtf7(iEnc) ){
		if( iLen == 0 ){
			ph7_result_string(pCtx,"",0);
			return PH7_OK;
		}
		MbUtf7Strcut(pCtx,(const unsigned char *)zIn,(sxu32)nByte,(sxu32)iStart,
			iLen > (sxi64)nByte ? (sxu32)nByte : (sxu32)iLen,iEnc == MB_ENC_UTF7IMAP);
		return PH7_OK;
	}
	if( MbEncIsShifted(iEnc) ){
		if( iLen == 0 ){
			ph7_result_string(pCtx,"",0);
			return PH7_OK;
		}
		MbJis2022Strcut(pCtx,(const unsigned char *)zIn,(sxu32)nByte,(sxu32)iStart,
			iLen > (sxi64)nByte ? (sxu32)nByte : (sxu32)iLen,iEnc);
		return PH7_OK;
	}
	if( MbEncIsUtf16(iEnc) ){
		/* php's UTF-16 cut: whole units as a fixed width cuts them, and the last
		 * one kept may not be a high surrogate, which would split its pair. The
		 * plain name's mark picks the endianness and is never cut into. */
		const unsigned char *z = (const unsigned char *)zIn;
		sxu32 iMin = MbBomStart(z,(sxu32)nByte,&iEnc),iEnd;
		int bLe = MbEncIsLittle(iEnc);
		if( iLen > (sxi64)nByte - iStart ){
			iLen = (sxi64)nByte - iStart;   /* capped from the start as GIVEN */
		}
		iFrom = (sxu32)iStart & ~1u;
		if( iFrom < iMin ){
			iFrom = iMin;
		}
		if( iFrom >= (sxu32)nByte ){
			ph7_result_string(pCtx,"",0);
			return PH7_OK;
		}
		iEnd = iFrom + ((sxu32)iLen & ~1u);
		if( iEnd > (sxu32)nByte ){
			iEnd = iFrom + (((sxu32)nByte - iFrom) & ~1u);
		}
		if( iEnd >= iFrom + 2 && (z[iEnd - (bLe ? 1 : 2)] & 0xFC) == 0xD8 ){
			iEnd -= 2;
		}
		ph7_result_string(pCtx,&zIn[iFrom],(int)(iEnd - iFrom));
		return PH7_OK;
	}
#ifdef PH7_ENABLE_JIS
	if( MbEncIsGb18030(iEnc) ){
		/* php's GB18030 cut: the length is capped from the start as GIVEN,
		 * then both ends step whole sequences from the string's head -- a
		 * lead before a digit is four bytes long, valid or not -- and stop
		 * before one that does not fit */
		const unsigned char *z = (const unsigned char *)zIn;
		sxu32 p,e;
		if( iLen == 0 ){
			ph7_result_string(pCtx,"",0);
			return PH7_OK;
		}
		if( iLen > (sxi64)nByte - iStart ){
			iLen = (sxi64)nByte - iStart;
		}
		p = MbGb18030Step(z,0,(sxu32)iStart);
		e = (sxi64)p + iLen >= (sxi64)nByte ? (sxu32)nByte : MbGb18030Step(z,p,p + (sxu32)iLen);
		ph7_result_string(pCtx,&zIn[p],(int)(e - p));
		return PH7_OK;
	}
#endif
	if( MbEncFixedWidth(iEnc) ){
		/* php's mbfl_strcut for a fixed width: the start rounds down to a unit,
		 * the length is capped at what is left and then rounds down too. */
		sxu32 w = MbEncFixedWidth(iEnc);
		iFrom = (sxu32)iStart - (sxu32)iStart % w;
		if( iLen >= (sxi64)nByte - (sxi64)iFrom ){
			iLen = (sxi64)nByte - (sxi64)iFrom;
		}
		iLen -= iLen % w;
		ph7_result_string(pCtx,&zIn[iFrom],(int)iLen);
		return PH7_OK;
	}
	if( iEnc == MB_ENC_UTF8 || MbMblen(iEnc,0) ){
		const unsigned char *z = (const unsigned char *)zIn;
		sxi64 p,q,m = 0,iEnd;
		if( iLen == 0 ){
			ph7_result_string(pCtx,"",0);
			return PH7_OK;
		}
		if( iEnc == MB_ENC_UTF8 || MbEncIsU8m(iEnc) ){
			/* php's mb_cut_utf8(): bytes, not characters -- the start backs
			 * off the continuation bytes (0x80..0xBF) it lands on, and so does
			 * the end, valid sequence or not */
			p = iStart;
			while( p > 0 && p < nByte && z[p] >= 0x80 && z[p] <= 0xBF ){
				p--;
			}
			if( iLen >= (sxi64)nByte - p ){
				iEnd = nByte;
			}else{
				iEnd = p + iLen;
				while( iEnd > p && z[iEnd] >= 0x80 && z[iEnd] <= 0xBF ){
					iEnd--;
				}
			}
		}else{
			/* the lead-byte table walk php does for an encoding that has one:
			 * step by claimed lengths and back off the step that overshot */
			for( p = 0,q = iStart ; p < q ; p += (m = MbMblen(iEnc,z[p])) ){}
			if( p > q ){
				p -= m;
			}
			if( iLen >= (sxi64)nByte - p ){
				iEnd = nByte;
			}else{
				sxi64 e;
				for( e = p,q = p + iLen ; e < q ; e += (m = MbMblen(iEnc,z[e])) ){}
				if( e > q ){
					e -= m;
				}
				iEnd = e;
			}
		}
		ph7_result_string(pCtx,&zIn[p],(int)(iEnd - p));
		return PH7_OK;
	}
	SyZero(&sIn,sizeof(sIn));
	rc = MbTextDecode(pCtx,&sIn,zIn,(sxu32)nByte,iEnc,0);
	if( rc != PH7_OK ){
		return rc;
	}
	iFrom = MbCutBoundary(&sIn,(sxu32)iStart);
	iTo = ((sxi64)iFrom + iLen >= (sxi64)nByte) ? (sxu32)nByte
		: MbCutBoundary(&sIn,iFrom + (sxu32)iLen);
	if( iTo < iFrom ){
		iTo = iFrom;
	}
	/* Whole characters by construction, so the bytes go out as they are */
	ph7_result_string(pCtx,&zIn[iFrom],(int)(iTo - iFrom));
	return PH7_OK;
}
/*
 * string mb_strimwidth(string $string, int $start, int $width,
 *                      string $trim_marker = "", ?string $encoding = null)
 *
 * Trim to a COLUMN count rather than a character count, appending $trim_marker
 * when something was cut — and the marker's own width comes out of the budget,
 * so a marker wider than the whole width is all that is left. $start counts
 * characters and is php's ValueError when it names no position at all; a
 * negative $width is measured back from the width the string has FROM $start.
 */
static int PH7_builtin_mb_strimwidth(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zIn,*zMark = "";
	mb_text sIn;
	int nByte,nMark = 0,iEnc,rc,bTrim;
	sxi64 iStart,iWidth,nHave = 0,nBudget,nSoFar = 0,nMarkW = 0;
	sxu32 i,iEnd;
	SyBlob sOut;
	if( nArg < 3 ){
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	iEnc = MbEncodingArg(pCtx,nArg > 4 ? apArg[4] : 0,"mb_strimwidth",5);
	if( iEnc < 0 ){
		return PH7_OK;
	}
	zIn = ph7_value_to_string(apArg[0],&nByte);
	iStart = ph7_value_to_int64(apArg[1]);
	iWidth = ph7_value_to_int64(apArg[2]);
	if( nArg > 3 ){
		zMark = ph7_value_to_string(apArg[3],&nMark);
	}
	SyZero(&sIn,sizeof(sIn));
	rc = MbTextDecode(pCtx,&sIn,zIn,(sxu32)nByte,iEnc,MbEncReadsBom(iEnc) ? MB_TEXT_BOM : 0);
	if( rc != PH7_OK ){
		return rc;
	}
	{
		/* php measures $start against mb_strlen(), which for UCS-2, UCS-4 and
		 * UTF-32 counts fixed units -- a leading mark among them */
		sxi64 nCount = (sxi64)sIn.nChar;
		if( MbEncReadsBom(iEnc) && !MbEncIsUtf16(iEnc) ){
			int iDec = iEnc;
			if( MbBomStart((const unsigned char *)zIn,(sxu32)nByte,&iDec) > 0 ){
				nCount++;
			}
		}
		if( iStart < 0 ){
			iStart += nCount;
		}
		if( iStart < 0 || iStart > nCount ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"mb_strimwidth(): Argument #2 ($start) is out of range");
		}
	}
	for( i = (sxu32)iStart ; i < sIn.nChar ; ++i ){
		nHave += MbCodeWidth(sIn.aCode[i] == MB_BAD_CODE ? (sxu32)'?' : sIn.aCode[i]);
	}
	if( iWidth < 0 ){
		/* php measures a negative width back from what is there to trim: the
		 * whole string's width, less its head's -- which for a stateful
		 * encoding is the head as written back, where a character the
		 * encoding cannot write has become the substitute */
		sxi64 nAdj = nHave;
		if( (MbEncIsStateful(iEnc) || MbEncIsCell(iEnc)) && iStart > 0 ){
			SyBlob sHead;
			mb_text sHt;
			nAdj = 0;
			for( i = 0 ; i < sIn.nChar ; ++i ){
				nAdj += MbCodeWidth(sIn.aCode[i] == MB_BAD_CODE ? (sxu32)'?' : sIn.aCode[i]);
			}
			SyBlobInit(&sHead,&pCtx->pVm->sAllocator);
			MbAppendUtf7Codes(pCtx,&sHead,&sIn,0,(sxu32)iStart,iEnc);
			SyZero(&sHt,sizeof(sHt));
			rc = MbTextDecode(pCtx,&sHt,(const char *)SyBlobData(&sHead),SyBlobLength(&sHead),iEnc,0);
			SyBlobRelease(&sHead);
			if( rc != PH7_OK ){
				return rc;
			}
			for( i = 0 ; i < sHt.nChar ; ++i ){
				nAdj -= MbCodeWidth(sHt.aCode[i] == MB_BAD_CODE ? (sxu32)'?' : sHt.aCode[i]);
			}
		}
		iWidth += nAdj;
		if( iWidth < 0 ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"mb_strimwidth(): Argument #3 ($width) is out of range");
		}
	}
	bTrim = (nHave > iWidth);
	iEnd = sIn.nChar;
	if( bTrim ){
		mb_text sMark;
		SyZero(&sMark,sizeof(sMark));
		rc = MbTextDecode(pCtx,&sMark,zMark,(sxu32)nMark,iEnc,0);
		if( rc != PH7_OK ){
			return rc;
		}
		for( i = 0 ; i < sMark.nChar ; ++i ){
			nMarkW += MbCodeWidth(sMark.aCode[i] == MB_BAD_CODE ? (sxu32)'?' : sMark.aCode[i]);
		}
		/* The marker's own width comes out of the budget, so a marker wider than
		 * the whole width leaves nothing of the string at all. */
		nBudget = iWidth - nMarkW;
		if( nBudget < 0 ){
			nBudget = 0;
		}
		iEnd = (sxu32)iStart;
		for( i = (sxu32)iStart ; i < sIn.nChar ; ++i ){
			sxi64 w = MbCodeWidth(sIn.aCode[i] == MB_BAD_CODE ? (sxu32)'?' : sIn.aCode[i]);
			if( nSoFar + w > nBudget ){
				break;
			}
			nSoFar += w;
			iEnd = i + 1;
		}
	}
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	/* Unlike a slice, this one is written a CHARACTER at a time in every
	 * encoding — which is why an error character comes out as '?' even under
	 * ASCII, where mb_substr() hands the raw byte back. The marker is the
	 * caller's own bytes and goes out as it came in. */
	if( MbEncIsStateful(iEnc) || MbEncIsCell(iEnc) ){
		/* the characters kept written back as UTF-7 (or through a writer that
		 * puts several characters into one cell), the marker as given; a clean
		 * string nothing was cut from comes back as it was */
		if( iStart == 0 && !bTrim ){
			for( i = 0 ; i < sIn.nChar && sIn.aCode[i] != MB_BAD_CODE ; ++i ){}
			if( i >= sIn.nChar ){
				SyBlobRelease(&sOut);
				ph7_result_string(pCtx,zIn,nByte);
				return PH7_OK;
			}
		}
		MbAppendUtf7Codes(pCtx,&sOut,&sIn,(sxu32)iStart,iEnd,iEnc);
		if( bTrim ){
			SyBlobAppend(&sOut,zMark,(sxu32)nMark);
		}
		ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
		SyBlobRelease(&sOut);
		return PH7_OK;
	}
	if( iStart == 0 && !bTrim ){
		/* nothing cut: php hands the string back, a UTF-16 mark and all --
		 * unless it held an error character, which the written-back copy
		 * substitutes */
		for( i = 0 ; i < sIn.nChar && sIn.aCode[i] != MB_BAD_CODE ; ++i ){}
		if( i >= sIn.nChar ){
			SyBlobRelease(&sOut);
			ph7_result_string(pCtx,zIn,nByte);
			return PH7_OK;
		}
	}
	if( iStart > 0 && !bTrim && MbEncReadsBom(iEnc) && !MbEncIsUtf16(iEnc) ){
		/* ...and with a start, php slices the raw string from that CHARACTER
		 * position -- mb_substr's fixed units, which count a leading mark as one */
		int iDec = iEnc;
		sxu32 nUnit = MbBomStart((const unsigned char *)zIn,(sxu32)nByte,&iDec);
		for( i = 0 ; i < sIn.nChar && sIn.aCode[i] != MB_BAD_CODE ; ++i ){}
		if( nUnit > 0 && i >= sIn.nChar ){
			sxu32 iAt = (sxu32)iStart * nUnit;
			SyBlobRelease(&sOut);
			ph7_result_string(pCtx,&zIn[iAt],nByte - (int)iAt);
			return PH7_OK;
		}
	}
	for( i = (sxu32)iStart ; i < iEnd ; ++i ){
		if( sIn.aCode[i] == MB_BAD_CODE ){
			MbSubstAppend(pCtx,&sOut,iEnc,-1);
		}else{
			/* a cut string is written back through the encoder, which for
			 * ArmSCII-8's five doubled marks is the high byte */
			MbAppendCode(pCtx,&sOut,sIn.aCode[i],iEnc);
		}
	}
	if( bTrim ){
		SyBlobAppend(&sOut,zMark,(sxu32)nMark);
	}
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
	return PH7_OK;
}
/* array mb_str_split(string $string, int $length = 1, ?string $encoding) */
static int PH7_builtin_mb_str_split(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zIn;
	int nByte,iEnc;
	sxi64 iChunk = 1;
	ph7_value *pArr,*pV;
	sxu32 i;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	iEnc = MbEncodingArg(pCtx,nArg > 2 ? apArg[2] : 0,"mb_str_split",3);
	if( iEnc < 0 ){
		return PH7_OK;
	}
	if( MbEncIsStateful(iEnc) ){
		return MbUtf7Pivot(pCtx,nArg,apArg,2,iEnc,PH7_builtin_mb_str_split,0);
	}
	if( nArg > 1 ){
		iChunk = ph7_value_to_int64(apArg[1]);
		if( iChunk < 1 ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"mb_str_split(): Argument #2 ($length) must be greater than 0");
		}
		if( iChunk >= 0x40000000 ){
			/* php's own ceiling, and the reason it is not just "clamp to the
			 * string": the chunk count is what it allocates for. Without it the
			 * count was TRUNCATED into 32 bits here, so a $length of 2^32+1
			 * split into single characters. */
			return PH7_VmThrowException(pCtx,"ValueError",
				"mb_str_split(): Argument #2 ($length) is too large");
		}
	}
	zIn = ph7_value_to_string(apArg[0],&nByte);
	pArr = ph7_context_new_array(pCtx);
	pV = ph7_context_new_scalar(pCtx);
	if( pArr == 0 || pV == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	if( MbEncIsUtf16(iEnc) || MbEncIsGb18030(iEnc) ){
		/* each chunk decoded and written back, as php has to for UTF-16 and
		 * for GB18030 (which has no lead-byte table): a byte the decoder
		 * refuses comes back as the substitute character */
		mb_text sIn;
		SyBlob sChunk;
		int rc;
		SyZero(&sIn,sizeof(sIn));
		rc = MbTextDecode(pCtx,&sIn,zIn,(sxu32)nByte,iEnc,MbEncIsUtf16(iEnc) ? MB_TEXT_BOM : 0);
		if( rc != PH7_OK ){
			return rc;
		}
		SyBlobInit(&sChunk,&pCtx->pVm->sAllocator);
		for( i = 0 ; i < sIn.nChar ; ){
			sxu32 iEnd = (sxu64)i + (sxu64)iChunk > sIn.nChar ? sIn.nChar : i + (sxu32)iChunk;
			SyBlobReset(&sChunk);
			MbAppendCodes(pCtx,&sChunk,&sIn,i,iEnd,iEnc);
			ph7_value_string(pV,(const char *)SyBlobData(&sChunk),(int)SyBlobLength(&sChunk));
			ph7_array_add_elem(pArr,0,pV);
			ph7_value_reset_string_cursor(pV);
			i = iEnd;
		}
		SyBlobRelease(&sChunk);
		ph7_result_value(pCtx,pArr);
		return PH7_OK;
	}
	if( MbMblen(iEnc,0) ){
		/* php's table walk: no decoding, a chunk ends after $length lead
		 * bytes' claims, clamped to the string */
		for( i = 0 ; i < (sxu32)nByte ; ){
			sxu32 iStart = i;
			sxi64 k;
			for( k = 0 ; k < iChunk && i < (sxu32)nByte ; ++k ){
				i += (sxu32)MbMblen(iEnc,(unsigned char)zIn[i]);
			}
			if( i > (sxu32)nByte ){
				i = (sxu32)nByte;
			}
			ph7_value_string(pV,&zIn[iStart],(int)(i - iStart));
			ph7_array_add_elem(pArr,0,pV);
			ph7_value_reset_string_cursor(pV);
		}
		ph7_result_value(pCtx,pArr);
		return PH7_OK;
	}
	for( i = 0 ; i < (sxu32)nByte ; ){
		sxu32 iEnd = i + MbSkip(&zIn[i],(sxu32)nByte - i,(sxu32)iChunk,iEnc);
		ph7_value_string(pV,&zIn[i],(int)(iEnd - i));
		ph7_array_add_elem(pArr,0,pV);
		ph7_value_reset_string_cursor(pV);
		i = iEnd;
	}
	ph7_result_value(pCtx,pArr);
	return PH7_OK;
}
/* --- mb_trim / mb_ltrim / mb_rtrim (php 8.4) --------------------------- */

#define MB_TRIM_LEFT  1
#define MB_TRIM_RIGHT 2

/*
 * The character set a trim walks against. php builds a hash of code points;
 * this splits it in two so the common case costs nothing: a 256-bit map for
 * everything below U+0100 (which is where a hand-written trim set almost
 * always lives) and a linear array for the rest, whose length is the number of
 * DISTINCT high code points in $characters. php's own fast path is a linear
 * scan of up to four, so the shape is not a departure.
 */
typedef struct mb_trim_set mb_trim_set;
struct mb_trim_set {
	unsigned char aLow[32];   /* bitmap of U+0000 .. U+00FF */
	sxu32 *aHigh;             /* the rest, in encounter order */
	sxu32 nHigh;
	sxu32 nAlloc;
};
static int MbTrimSetAdd(ph7_context *pCtx,mb_trim_set *pSet,sxu32 cp)
{
	sxu32 i;
	if( cp < 256 ){
		pSet->aLow[cp >> 3] |= (unsigned char)(1 << (cp & 7));
		return PH7_OK;
	}
	for( i = 0 ; i < pSet->nHigh ; ++i ){
		if( pSet->aHigh[i] == cp ){
			return PH7_OK;
		}
	}
	if( pSet->nHigh >= pSet->nAlloc ){
		sxu32 nNew = pSet->nAlloc ? pSet->nAlloc * 2 : 16;
		sxu32 *aNew = (sxu32 *)ph7_context_alloc_chunk(pCtx,
			(unsigned int)(nNew * sizeof(sxu32)),FALSE,TRUE);
		if( aNew == 0 ){
			return PH7_ContextMemoryError(pCtx);
		}
		if( pSet->nHigh > 0 ){
			SyMemcpy(pSet->aHigh,aNew,pSet->nHigh * (sxu32)sizeof(sxu32));
		}
		pSet->aHigh = aNew;
		pSet->nAlloc = nNew;
	}
	pSet->aHigh[pSet->nHigh++] = cp;
	return PH7_OK;
}
static int MbTrimSetHas(const mb_trim_set *pSet,sxu32 cp)
{
	sxu32 i;
	if( cp < 256 ){
		return (pSet->aLow[cp >> 3] & (1 << (cp & 7))) != 0;
	}
	for( i = 0 ; i < pSet->nHigh ; ++i ){
		if( pSet->aHigh[i] == cp ){
			return 1;
		}
	}
	return 0;
}
/*
 * string mb_trim(string $string, ?string $characters = null, ?string $encoding = null)
 * string mb_ltrim(...) / string mb_rtrim(...)
 *  Strip whole CHARACTERS -- there is no `a..z` range syntax here, unlike
 *  trim() -- from one or both ends, defaulting to php's Unicode whitespace set.
 *  Where a chunk implementation compared the encoded bytes, this decodes: an
 *  ill-formed run is ONE character that compares equal to every other
 *  ill-formed run, which is what makes mb_trim("\xff\xfeab\xff", "\xff")
 *  answer "ab" rather than leaving the bytes it could not read in place.
 */
static int PH7_builtin_mb_trim(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	/* php's trim_default_chars[], in its own order (mb_trim_default_chars()) */
	static const sxu32 aDefault[] = {
		0x20, 0x0C, 0x0A, 0x0D, 0x09, 0x0B, 0x00, 0xA0, 0x1680,
		0x2000, 0x2001, 0x2002, 0x2003, 0x2004, 0x2005, 0x2006, 0x2007,
		0x2008, 0x2009, 0x200A, 0x2028, 0x2029, 0x202F, 0x205F, 0x3000,
		0x85, 0x180E
	};
	const char *zFunc = ph7_function_name(pCtx);
	const char *zIn;
	mb_trim_set sSet;
	int nByte,iEnc,iMode,iDec;
	sxu32 i,iLeft,iRight,nLen,iBom;
	if( nArg < 1 ){
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	/* One body, three names: "mb_|l|trim" and "mb_|r|trim" against "mb_|t|rim". */
	iMode = (zFunc[3] == 'l') ? MB_TRIM_LEFT
		: ((zFunc[3] == 'r') ? MB_TRIM_RIGHT : (MB_TRIM_LEFT|MB_TRIM_RIGHT));
	iEnc = MbEncodingArg(pCtx,nArg > 2 ? apArg[2] : 0,zFunc,3);
	if( iEnc < 0 ){
		return PH7_OK;
	}
	if( MbEncIsStateful(iEnc) || MbEncIsCell(iEnc) ){
		return MbUtf7Pivot(pCtx,nArg,apArg,2,iEnc,PH7_builtin_mb_trim,1);
	}
	SyZero(&sSet,sizeof(sSet));
	if( nArg > 1 && !ph7_value_is_null(apArg[1]) ){
		const char *zWhat = ph7_value_to_string(apArg[1],&nByte);
		for( i = 0 ; i < (sxu32)nByte ; i += nLen ){
			/* Every error character decodes to the same member, php's error
			 * marker, so one bad byte in $characters strips them all. */
			sxu32 cp = MbNextCode((const unsigned char *)&zWhat[i],(sxu32)nByte - i,iEnc,&nLen);
			if( MbTrimSetAdd(pCtx,&sSet,cp) != PH7_OK ){
				return PH7_ContextMemoryError(pCtx);
			}
		}
	}else{
		for( i = 0 ; i < SX_ARRAYSIZE(aDefault) ; ++i ){
			if( MbTrimSetAdd(pCtx,&sSet,aDefault[i]) != PH7_OK ){
				return PH7_ContextMemoryError(pCtx);
			}
		}
	}
	zIn = ph7_value_to_string(apArg[0],&nByte);
	iDec = iEnc;
	iLeft = MbEncReadsBom(iEnc) ? MbBomStart((const unsigned char *)zIn,(sxu32)nByte,&iDec) : 0;
	iBom = iLeft;
	iRight = (sxu32)nByte;
	if( iMode & MB_TRIM_LEFT ){
		while( iLeft < iRight ){
			sxu32 cp = MbNextCode((const unsigned char *)&zIn[iLeft],iRight - iLeft,iDec,&nLen);
			if( !MbTrimSetHas(&sSet,cp) ){
				break;
			}
			iLeft += nLen;
		}
	}
	if( iMode & MB_TRIM_RIGHT ){
		/* UTF-8 has no backwards reader here, so re-walk from the left edge and
		 * keep the offset where the CURRENT run of trim characters began; the
		 * last one still open when the walk ends is the trailing run. */
		sxu32 iRun = iRight;
		int bInRun = 0;
		for( i = iLeft ; i < iRight ; i += nLen ){
			sxu32 cp = MbNextCode((const unsigned char *)&zIn[i],iRight - i,iDec,&nLen);
			if( MbTrimSetHas(&sSet,cp) ){
				if( !bInRun ){
					iRun = i;
					bInRun = 1;
				}
			}else{
				bInRun = 0;
			}
		}
		if( bInRun ){
			iRight = iRun;
		}
	}
	if( MbEncIsUtf16(iEnc) && !(iLeft == iBom && iRight == (sxu32)nByte) ){
		/* what is kept is decoded and written back, the mark gone */
		MbResultRange(pCtx,zIn,iLeft,iRight,iDec,iEnc);
		return PH7_OK;
	}
	if( iBom > 0 && !MbEncIsUtf16(iEnc) && !(iLeft == iBom && iRight == (sxu32)nByte) ){
		/* UCS-2, UCS-4, UTF-32 behind a mark: php finds what to keep among the
		 * DECODED characters (the mark consumed) and then slices the raw string by
		 * those character positions, which count the mark as the unit it is there
		 * -- so the slice comes out one unit early: mb_trim() of " a " behind a
		 * UCS-2 mark is " ". (iBom is the unit's width.) */
		sxu32 iFrom = iLeft - iBom,iTo = iRight - iBom;
		ph7_result_string(pCtx,&zIn[iFrom],(int)(iTo - iFrom));
		return PH7_OK;
	}
	if( iLeft == iBom && iRight == (sxu32)nByte ){
		/* php hands the ORIGINAL string back when it trimmed nothing
		 * (trim_each_wchar()'s zend_string_copy), so an ill-formed run survives
		 * a no-op trim and is substituted only when something was sliced off --
		 * and a UTF-16 mark stays where it was. */
		ph7_result_string(pCtx,zIn,nByte);
		return PH7_OK;
	}
	if( iEnc != MB_ENC_UTF8 ){
		ph7_result_string(pCtx,&zIn[iLeft],(int)(iRight - iLeft));
		return PH7_OK;
	}
	/* What it does keep is decoded and re-encoded, so an ill-formed run left in
	 * the middle comes back as '?' -- the same rule mb_substr() follows. */
	MbResultSubstituted(pCtx,&zIn[iLeft],iRight - iLeft);
	return PH7_OK;
}
/*
 * string|bool mb_internal_encoding(?string $encoding = null)
 *
 * Reading it answers the name it was SET with (php canonicalises "utf8" to
 * "UTF-8" and "latin1" to "ISO-8859-1", but keeps "8bit" and "ASCII" as their
 * own names, so the three ids each carry one). Setting it changes the default
 * every mb_ function here takes when its own $encoding argument is absent —
 * which is what makes it a setting rather than a validated no-op.
 */
static int PH7_builtin_mb_internal_encoding(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int iEnc;
	if( nArg < 1 || ph7_value_is_null(apArg[0]) ){
		const char *zName = MbEncodingName(pCtx->pVm->iMbEncoding);
		ph7_result_string(pCtx,zName,-1);
		return PH7_OK;
	}
	iEnc = MbEncodingArg(pCtx,apArg[0],"mb_internal_encoding",1);
	if( iEnc < 0 ){
		return PH7_OK;
	}
	{
		int nName;
		const char *zName = ph7_value_to_string(apArg[0],&nName);
		/* the NAME id, not the behaviour id: "8bit" and "ISO-8859-1" behave
		 * alike and read back differently */
		pCtx->pVm->iMbEncoding = MbEncodingNameId(zName,nName);
		/* php's internal_encoding_set: the configuration no longer moves it */
		pCtx->pVm->bMbInternalSet = 1;
	}
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/*
 * string|int|bool mb_substitute_character(string|int|null $substitute_character = null)
 *
 * What takes the place of a character that cannot be written: an error
 * character in the input, or one the target encoding has no room for. php's
 * four kinds, and the difference between the last three matters at exactly one
 * site — a CONVERSION knows which code point it could not write, an error
 * character has none:
 *
 *   a code point   written as itself, or as '?' when the target cannot hold it
 *   "none"         nothing is written at all
 *   "long"         "U+00E1" for a conversion; '?' for an error character
 *   "entity"       "&#xE1;" for a conversion; '?' for an error character
 */
static int PH7_builtin_mb_substitute_character(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	if( nArg < 1 || ph7_value_is_null(apArg[0]) ){
		int iMode = pCtx->pVm->iMbSubstMode;
		sxi32 iCur = pCtx->pVm->iMbSubstitute;
		if( iMode == MB_SUBST_NONE ){
			ph7_result_string(pCtx,"none",sizeof("none")-1);
		}else if( iMode == MB_SUBST_LONG ){
			ph7_result_string(pCtx,"long",sizeof("long")-1);
		}else if( iMode == MB_SUBST_ENTITY ){
			ph7_result_string(pCtx,"entity",sizeof("entity")-1);
		}else{
			ph7_result_int64(pCtx,iCur);
		}
		return PH7_OK;
	}
	if( ph7_value_is_string(apArg[0]) ){
		/* php's string|int union takes a STRING as one of its three names, and
		 * only those three: "63" is a ValueError, not the code point 63. */
		const char *zVal;
		int nVal;
		zVal = ph7_value_to_string(apArg[0],&nVal);
		if( nVal == 4 && SyStrnicmp(zVal,"none",4) == 0 ){
			pCtx->pVm->iMbSubstMode = MB_SUBST_NONE;
		}else if( nVal == 4 && SyStrnicmp(zVal,"long",4) == 0 ){
			pCtx->pVm->iMbSubstMode = MB_SUBST_LONG;
		}else if( nVal == 6 && SyStrnicmp(zVal,"entity",6) == 0 ){
			pCtx->pVm->iMbSubstMode = MB_SUBST_ENTITY;
		}else{
			return PH7_VmThrowException(pCtx,"ValueError",
				"mb_substitute_character(): Argument #1 ($substitute_character) must be \"none\", \"long\", \"entity\" or a valid codepoint");
		}
		ph7_result_bool(pCtx,1);
		return PH7_OK;
	}
	{
		sxi64 iCp = ph7_value_to_int64(apArg[0]);
		if( iCp < 0 || iCp > 0x10FFFF || (iCp >= 0xD800 && iCp <= 0xDFFF) ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"mb_substitute_character(): Argument #1 ($substitute_character) is not a valid codepoint");
		}
		pCtx->pVm->iMbSubstitute = (sxi32)iCp;
		pCtx->pVm->iMbSubstMode = MB_SUBST_CHAR;
	}
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/*
 * string mb_scrub(string $string, ?string $encoding = null)
 *
 * Every error character replaced by the substitute character, and nothing else
 * touched. Under a one-byte encoding whose code point IS the byte there are no
 * error characters at all, so the string comes back as it went in.
 */
static int PH7_builtin_mb_scrub(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zIn;
	int nByte,iEnc;
	if( nArg < 1 ){
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	iEnc = MbEncodingArg(pCtx,nArg > 1 ? apArg[1] : 0,"mb_scrub",2);
	if( iEnc < 0 ){
		return PH7_OK;
	}
	if( MbEncIsStateful(iEnc) || MbEncIsCell(iEnc) ){
		return MbUtf7Pivot(pCtx,nArg,apArg,1,iEnc,PH7_builtin_mb_scrub,0);
	}
	zIn = ph7_value_to_string(apArg[0],&nByte);
	if( MbEncReadsBom(iEnc) ){
		/* A conversion to itself, literally: the mark is read and dropped and
		 * the rest is written big-endian, as the plain name writes. */
		SyBlob sOut;
		SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
		MbConvertBuffer(pCtx,&sOut,zIn,(sxu32)nByte,iEnc,iEnc);
		ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
		SyBlobRelease(&sOut);
		return PH7_OK;
	}
	{
		/* php's scrub is a conversion from the encoding to itself, and every
		 * error character it replaces counts toward mb_get_info('illegal_chars'). */
		const unsigned char *z = (const unsigned char *)zIn;
		sxu32 i,nLen;
		for( i = 0 ; i < (sxu32)nByte ; i += nLen ){
			if( MbNextCode(&z[i],(sxu32)nByte - i,iEnc,&nLen) == MB_BAD_CODE ){
				pCtx->pVm->nMbIllegalChars++;
			}
		}
	}
	if( iEnc != MB_ENC_UTF8 ){
		SyBlob sOut;
		const unsigned char *z = (const unsigned char *)zIn;
		sxu32 i,nLen;
		SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
		for( i = 0 ; i < (sxu32)nByte ; i += nLen ){
			sxu32 cp = MbNextCode(&z[i],(sxu32)nByte - i,iEnc,&nLen);
			if( cp == MB_BAD_CODE ){
				MbSubstAppend(pCtx,&sOut,iEnc,-1);
			}else{
				/* written back through the encoder, as a conversion is: for
				 * ArmSCII-8's five doubled marks that is the high byte */
				MbAppendCode(pCtx,&sOut,cp,iEnc);
			}
		}
		ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
		SyBlobRelease(&sOut);
		return PH7_OK;
	}
	MbResultSubstituted(pCtx,zIn,(sxu32)nByte);
	return PH7_OK;
}
/* Is every character of zIn[0..nByte-1] a character of iEnc? LATIN1 answers yes
 * to any buffer at all — every byte is a code point there, which is what makes
 * mb_check_encoding("\xff","8bit") true where the ASCII and UTF-8 answers are
 * false. */
static int MbBufferIsValid(const char *zIn,sxu32 nByte,int iEnc)
{
	const unsigned char *z = (const unsigned char *)zIn;
	sxu32 i = 0,nLen;
	if( iEnc == MB_ENC_LATIN1 || iEnc == MB_ENC_CP1252 ){
		return 1;   /* every byte is a character of both */
	}
	if( MbEncIsUtf7(iEnc) ){
		return MbUtf7Valid(z,nByte,iEnc == MB_ENC_UTF7IMAP);
	}
	if( MbEncIsShifted(iEnc) ){
		return MbJis2022Valid(z,nByte,iEnc);
	}
	if( MbEncIsMob(iEnc) ){
		/* SOFTBANK's escape runs: what decodes without an error */
		int bBad = 0;
		MbStatefulDecode(z,nByte,iEnc,MbBadFlagSink,&bBad);
		return !bBad;
	}
	i = MbBomStart(z,nByte,&iEnc);
	while( i < nByte ){
		if( MbNextCode(&z[i],nByte - i,iEnc,&nLen) == MB_BAD_CODE ){
			return 0;
		}
		i += nLen;
	}
	return 1;
}
/* how deep an array walk may nest (php has no limit; this one is the C stack's) */
#define MB_CE_DEPTH 256
/* mb_check_encoding()'s walk over an array: the verdict so far, the encoding, and
 * the arrays being walked right now (php's recursion protection) */
typedef struct mb_check_walk mb_check_walk;
struct mb_check_walk
{
	int bOk;
	int iEnc;
	ph7_context *pCtx;
	ph7_hashmap *apPath[MB_CE_DEPTH];
	int nPath;
};
/* ph7_array_walk() callback: fold one element's validity into bOk. */
static int MbCheckWalker(ph7_value *pKey,ph7_value *pData,void *pUserData)
{
	mb_check_walk *p = (mb_check_walk *)pUserData;
	const char *zIn;
	int nByte;
	/* php checks a STRING key too, and before its value */
	if( pKey && ph7_value_is_string(pKey) ){
		zIn = ph7_value_to_string(pKey,&nByte);
		if( !MbBufferIsValid(zIn,(sxu32)nByte,p->iEnc) ){
			p->bOk = 0;
			return SXERR_ABORT;
		}
	}
	if( ph7_value_is_array(pData) ){
		/* php_mb_check_encoding_recursive: an array met inside itself is refused
		 * with php's own (doubled-negative) sentence, and the answer is false --
		 * this walk recursed until the C stack ran out */
		ph7_hashmap *pMap = (ph7_hashmap *)pData->x.pOther;
		int i;
		sxi32 rc;
		for( i = 0 ; i < p->nPath ; i++ ){
			if( p->apPath[i] == pMap ){
				break;
			}
		}
		if( i < p->nPath || p->nPath >= MB_CE_DEPTH ){
			ph7_context_throw_error_format(p->pCtx,PH7_CTX_WARNING,"Cannot not handle circular references");
			p->bOk = 0;
			return SXERR_ABORT;
		}
		p->apPath[p->nPath++] = pMap;
		rc = ph7_array_walk(pData,MbCheckWalker,pUserData);
		p->nPath--;
		return p->bOk ? rc : SXERR_ABORT;
	}
	if( ph7_value_is_string(pData) ){
		zIn = ph7_value_to_string(pData,&nByte);
		if( !MbBufferIsValid(zIn,(sxu32)nByte,p->iEnc) ){
			p->bOk = 0;
			return SXERR_ABORT;
		}
		return PH7_OK;
	}
	if( pData->iFlags & (MEMOBJ_OBJ|MEMOBJ_RES) ){
		/* an object or a resource is no text at all: invalid, never stringified */
		p->bOk = 0;
		return SXERR_ABORT;
	}
	return PH7_OK;   /* int, float, bool and null are valid as they stand */
}
/* bool mb_check_encoding(array|string|null $value = null, ?string $encoding = null) */
static int PH7_builtin_mb_check_encoding(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zIn;
	int nByte,iEnc;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,1);
		return PH7_OK;
	}
	iEnc = MbEncodingArg(pCtx,nArg > 1 ? apArg[1] : 0,"mb_check_encoding",2);
	if( iEnc < 0 ){
		return PH7_OK;
	}
	if( ph7_value_is_array(apArg[0]) ){
		/* php checks EVERY element (the declared type is array|string|null);
		 * stringifying the array checked the six bytes of the word "Array". */
		mb_check_walk sWalk;
		sWalk.bOk = 1;
		sWalk.iEnc = iEnc;
		sWalk.pCtx = pCtx;
		sWalk.apPath[0] = (ph7_hashmap *)apArg[0]->x.pOther;
		sWalk.nPath = 1;
		ph7_array_walk(apArg[0],MbCheckWalker,&sWalk);
		ph7_result_bool(pCtx,sWalk.bOk);
		return PH7_OK;
	}
	zIn = ph7_value_to_string(apArg[0],&nByte);
	ph7_result_bool(pCtx,MbBufferIsValid(zIn,(sxu32)nByte,iEnc));
	return PH7_OK;
}
/* int mb_strwidth(string $string, ?string $encoding = null) */
static int PH7_builtin_mb_strwidth(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const unsigned char *z;
	const char *zIn;
	int nByte,iEnc;
	sxu32 i = 0,nLen,cp;
	ph7_int64 nWidth = 0;
	if( nArg < 1 ){
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	iEnc = MbEncodingArg(pCtx,nArg > 1 ? apArg[1] : 0,"mb_strwidth",2);
	if( iEnc < 0 ){
		return PH7_OK;
	}
	if( MbEncIsStateful(iEnc) || MbEncIsCell(iEnc) ){
		return MbUtf7Pivot(pCtx,nArg,apArg,1,iEnc,PH7_builtin_mb_strwidth,0);
	}
	zIn = ph7_value_to_string(apArg[0],&nByte);
	z = (const unsigned char *)zIn;
	i = MbBomStart(z,(sxu32)nByte,&iEnc);
	while( i < (sxu32)nByte ){
		cp = MbNextCode(&z[i],(sxu32)nByte - i,iEnc,&nLen);
		i += nLen;
		/* An error character stands in for '?': one column */
		if( cp == MB_BAD_CODE ){
			cp = (sxu32)'?';
		}
		nWidth += MbCodeWidth(cp);
	}
	ph7_result_int64(pCtx,nWidth);
	return PH7_OK;
}

/* string|false mb_chr(int $codepoint, ?string $encoding = null) */
static int PH7_builtin_mb_chr(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	sxi64 cp;
	unsigned char zOut[4];
	sxu32 n;
	int iEnc;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	iEnc = MbEncodingArg(pCtx,nArg > 1 ? apArg[1] : 0,"mb_chr",2);
	if( iEnc < 0 ){
		return PH7_OK;
	}
	if( MbEncIsU8m(iEnc) ){
		iEnc = MB_ENC_UTF8;   /* php writes the UTF-8 family's code point as UTF-8 */
	}
	if( MbEncIsUtf7(iEnc) || MbEncIsJis2022(iEnc) || iEnc == MB_ENC_ISO2022JPMS || MbEncIsCp5022x(iEnc) || iEnc == MB_ENC_ISO2022JP2004 || iEnc == MB_ENC_ISO2022JPKDDI ){
		/* php's two code-point functions refuse UTF-7 and ISO-2022-JP's kind
		 * (ISO-2022-KR and HZ they decode and convert) */
		return PH7_VmThrowException(pCtx,"ValueError","mb_chr() does not support the \"%s\" encoding",
			iEnc == MB_ENC_UTF7 ? "UTF-7" : iEnc == MB_ENC_UTF7IMAP ? "UTF7-IMAP" : iEnc == MB_ENC_JIS ? "JIS" : iEnc == MB_ENC_ISO2022JPMS ? "ISO-2022-JP-MS" : iEnc == MB_ENC_ISO2022JP2004 ? "ISO-2022-JP-2004" : iEnc == MB_ENC_ISO2022JPKDDI ? "ISO-2022-JP-MOBILE#KDDI" : iEnc == MB_ENC_CP50220 ? "CP50220" : iEnc == MB_ENC_CP50221 ? "CP50221" : iEnc == MB_ENC_CP50222 ? "CP50222" : "ISO-2022-JP");
	}
	cp = ph7_value_to_int64(apArg[0]);
	/* php rejects negatives and code points past U+10FFFF with FALSE, the
	 * UTF-16 surrogate range under UTF-8 (UCS-2, UCS-4 and UTF-32 write one as
	 * its own unit) -- and, in a one-byte encoding, everything the encoding
	 * cannot hold: mb_chr(233,"ASCII") is false where mb_chr(233,"8bit") is the
	 * single byte 0xE9. */
	if( cp < 0 || cp > 0x10FFFF || (iEnc == MB_ENC_UTF8 && cp >= 0xD800 && cp <= 0xDFFF)
	 || !MbEncHolds(iEnc,(sxu32)cp) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( MbEncIsShifted(iEnc) ){
		/* a conversion of the one character, shifts and designator included */
		SyBlob sOne;
		unsigned char zU[4];
		zU[0] = (unsigned char)(cp >> 24); zU[1] = (unsigned char)(cp >> 16);
		zU[2] = (unsigned char)(cp >> 8); zU[3] = (unsigned char)cp;
		SyBlobInit(&sOne,&pCtx->pVm->sAllocator);
		MbConvertBuffer(pCtx,&sOne,(const char *)zU,4,MB_ENC_UCS4BE,iEnc);
		ph7_result_string(pCtx,(const char *)SyBlobData(&sOne),(int)SyBlobLength(&sOne));
		SyBlobRelease(&sOne);
		return PH7_OK;
	}
	if( iEnc == MB_ENC_CP1252 ){
		zOut[0] = (unsigned char)MbCp1252Encode((sxu32)cp);
		ph7_result_string(pCtx,(const char *)zOut,1);
		return PH7_OK;
	}
	if( MbEncIsTable(iEnc) ){
		zOut[0] = (unsigned char)MbSbEncode(iEnc,(sxu32)cp);
		ph7_result_string(pCtx,(const char *)zOut,1);
		return PH7_OK;
	}
	if( MbEncFixedWidth(iEnc) || MbEncIsUtf16(iEnc) ){
		SyBlob sOne;
		SyBlobInit(&sOne,&pCtx->pVm->sAllocator);
		MbEncodeRaw(&sOne,(sxu32)cp,iEnc);
		ph7_result_string(pCtx,(const char *)SyBlobData(&sOne),(int)SyBlobLength(&sOne));
		SyBlobRelease(&sOne);
		return PH7_OK;
	}
#ifdef PH7_ENABLE_JIS
	if( MbEncIsWide(iEnc) ){
		n = (sxu32)MbJisEncode((sxu32)cp,iEnc,zOut);
		ph7_result_string(pCtx,(const char *)zOut,(int)n);
		return PH7_OK;
	}
#endif
	if( iEnc != MB_ENC_UTF8 ){
		zOut[0] = (unsigned char)cp;
		ph7_result_string(pCtx,(const char *)zOut,1);
		return PH7_OK;
	}
	n = MbUtf8Encode((sxu32)cp,zOut);
	ph7_result_string(pCtx,(const char *)zOut,(int)n);
	return PH7_OK;
}
/* int|false mb_ord(string $string, ?string $encoding = null) */
static void MbFirstSink(void *pArg,sxu32 cp)
{
	sxu32 *a = (sxu32 *)pArg;
	if( a[0]++ == 0 ){
		a[1] = cp;
	}
}
static int PH7_builtin_mb_ord(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zIn;
	const unsigned char *z;
	int nByte,iEnc;
	sxu32 cp,nLen;
	iEnc = MbEncodingArg(pCtx,nArg > 1 ? apArg[1] : 0,"mb_ord",2);
	if( iEnc < 0 ){
		return PH7_OK;
	}
	zIn = ph7_value_to_string(apArg[0],&nByte);
	if( nByte < 1 ){
		/* php throws on an empty string rather than returning FALSE */
		return PH7_VmThrowException(pCtx,"ValueError",
			"mb_ord(): Argument #1 ($string) must not be empty");
	}
	if( MbEncIsUtf7(iEnc) || MbEncIsJis2022(iEnc) || iEnc == MB_ENC_ISO2022JPMS || MbEncIsCp5022x(iEnc) || iEnc == MB_ENC_ISO2022JP2004 || iEnc == MB_ENC_ISO2022JPKDDI ){
		/* php's two code-point functions refuse UTF-7 and ISO-2022-JP's kind
		 * (ISO-2022-KR and HZ they decode and convert) (after the empty check) */
		return PH7_VmThrowException(pCtx,"ValueError","mb_ord() does not support the \"%s\" encoding",
			iEnc == MB_ENC_UTF7 ? "UTF-7" : iEnc == MB_ENC_UTF7IMAP ? "UTF7-IMAP" : iEnc == MB_ENC_JIS ? "JIS" : iEnc == MB_ENC_ISO2022JPMS ? "ISO-2022-JP-MS" : iEnc == MB_ENC_ISO2022JP2004 ? "ISO-2022-JP-2004" : iEnc == MB_ENC_ISO2022JPKDDI ? "ISO-2022-JP-MOBILE#KDDI" : iEnc == MB_ENC_CP50220 ? "CP50220" : iEnc == MB_ENC_CP50221 ? "CP50221" : iEnc == MB_ENC_CP50222 ? "CP50222" : "ISO-2022-JP");
	}
	z = (const unsigned char *)zIn;
	if( MbEncIsShifted(iEnc) || MbEncIsMob(iEnc) ){
		/* the first character the decoder hands back, from its initial state */
		sxu32 aFirst[2];
		aFirst[0] = 0;   /* how many seen */
		aFirst[1] = MB_BAD_CODE;
		MbStatefulDecode(z,(sxu32)nByte,iEnc,MbFirstSink,aFirst);
		if( aFirst[0] == 0 || aFirst[1] == MB_BAD_CODE ){
			ph7_result_bool(pCtx,0);
		}else{
			ph7_result_int64(pCtx,(ph7_int64)aFirst[1]);
		}
		return PH7_OK;
	}
	/* An error character answers FALSE — a malformed UTF-8 first character
	 * (invalid lead / truncated / bad continuation / over-long / surrogate), or a
	 * byte over 0x7F under ASCII. Under a one-byte encoding whose code point IS
	 * the byte there is no such thing, so mb_ord("\xff","8bit") is 255. */
	{
		/* the first character after a byte-order mark; a mark alone is none */
		sxu32 iSkip = MbBomStart(z,(sxu32)nByte,&iEnc);
		cp = iSkip < (sxu32)nByte ? MbNextCode(&z[iSkip],(sxu32)nByte - iSkip,iEnc,&nLen) : MB_BAD_CODE;
	}
	if( cp == MB_BAD_CODE ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	ph7_result_int64(pCtx,(sxi64)cp);
	return PH7_OK;
}
/*
 * mb_detect_encoding(string $string, array|string|null $encodings = null,
 *                    bool $strict = false): string|false
 *
 * PHL's detectable set is ASCII, UTF-8 and ISO-8859-1 (the scope cut).
 * php's default detect order is exactly ASCII,UTF-8, so the null/default path
 * is byte-identical. A candidate encoding php supports but PHL does not (e.g.
 * SJIS) raises the same ValueError php uses for a truly invalid name — a
 * recorded scope divergence, not silent.
 *
 * Two numbers decide it, and both are php's: a candidate that cannot decode the
 * input at all loses to one that can, and among those that can, the one that
 * reads the FEWEST characters wins — which is why "\xc3\xa1" is UTF-8 (one
 * character) rather than the ISO-8859-1 listed ahead of it (two), while a pure
 * ASCII string, where every candidate reads the same count, is the first one
 * named. In strict mode a candidate with any error at all answers false.
 * `8bit`/`binary` are php's non-detectable pair: named, counted, never chosen.
 */
#define MB_DETECT_NEVER  3   /* 8bit / binary: a candidate php never selects */
#define MB_DETECT_7BIT  61   /* ...and 7bit, which converts as ASCII */
#define MB_DETECT_EUCTW 62   /* EUC-TW, scored by a walk */
#define MbDetectIsNever(e) ((e) == MB_DETECT_NEVER || (e) == MB_DETECT_7BIT)
#define MB_DETECT_UCS2   7   /* UCS-2, UCS-2BE, UCS-2LE: named, never selected... */
#define MB_DETECT_UCS4  10   /* ...and UCS-4 and UTF-32, three spellings each */
#define MB_DETECT_UTF32 13
#define MB_DETECT_UTF16 16   /* ...and UTF-16's */
#define MB_DETECT_UTF7  19   /* ...and UTF-7, UTF7-IMAP */
#define MB_DETECT_SB    21   /* the twenty table pages, scored as ISO-8859-1 is */
#define MB_DETECT_KR    41   /* EUC-KR, UHC: scored by a walk, as the JIS pair is */
#define MbDetectIsWide(enc)  ((enc) >= MB_DETECT_UCS2 && (enc) <= MB_DETECT_UTF7 + 1)
static int MbAsciiErrors(const unsigned char *z,int n)
{
	int i,e = 0;
	for( i = 0 ; i < n ; i++ ){
		if( z[i] >= 0x80 ){ e++; }
	}
	return e;
}
static int MbUtf8Errors(const unsigned char *z,int n)
{
	sxu32 i = 0,nLen;
	int e = 0;
	while( i < (sxu32)n ){
		if( MbUtf8Decode(&z[i],(sxu32)n - i,&nLen) < 0 ){ e++; i++; }
		else{ i += nLen; }
	}
	return e;
}
/* Map an encoding name to PHL's detectable set: 0 = ASCII, 1 = UTF-8,
 * 2 = ISO-8859-1, MB_DETECT_NEVER = 8bit/binary, -1 = out of scope.
 *
 * The NAMES are aMbEncName[]'s -- this door carried its own copy of the spelling
 * chain, which is how `mb_convert_encoding($s,'UTF-8','us')` came to refuse an
 * alias `mb_strlen($s,'us')` took. It only owns the id space, which is a different
 * one (the detect candidates are ordered and 8bit is a row php never selects), so
 * that is all it maps. */
static const int aMbNameToDetect[] = {
	1,                 /* UTF-8 */
	MB_DETECT_NEVER,   /* 8bit / binary */
	2,                 /* ISO-8859-1 */
	0,                 /* ASCII */
	4                  /* Windows-1252 */
#ifdef PH7_ENABLE_JIS
	,5                 /* EUC-JP */
	,6                 /* SJIS */
#endif
	/* php scores UCS-2 as a detection candidate; this detector has no model
	 * for it, so a list naming one is accepted and never answers it -- but it
	 * IS an id of its own, because a convert-from list rides this door. */
	,MB_DETECT_UCS2    /* UCS-2 */
	,MB_DETECT_UCS2+1  /* UCS-2BE */
	,MB_DETECT_UCS2+2  /* UCS-2LE */
	,MB_DETECT_UCS4    /* UCS-4 */
	,MB_DETECT_UCS4+1  /* UCS-4BE */
	,MB_DETECT_UCS4+2  /* UCS-4LE */
	,MB_DETECT_UTF32   /* UTF-32 */
	,MB_DETECT_UTF32+1 /* UTF-32BE */
	,MB_DETECT_UTF32+2 /* UTF-32LE */
	,MB_DETECT_UTF16   /* UTF-16 */
	,MB_DETECT_UTF16+1 /* UTF-16BE */
	,MB_DETECT_UTF16+2 /* UTF-16LE */
	,MB_DETECT_UTF7    /* UTF-7 */
	,MB_DETECT_UTF7+1  /* UTF7-IMAP */
	,MB_DETECT_SB+0
	,MB_DETECT_SB+1
	,MB_DETECT_SB+2
	,MB_DETECT_SB+3
	,MB_DETECT_SB+4
	,MB_DETECT_SB+5
	,MB_DETECT_SB+6
	,MB_DETECT_SB+7
	,MB_DETECT_SB+8
	,MB_DETECT_SB+9
	,MB_DETECT_SB+10
	,MB_DETECT_SB+11
	,MB_DETECT_SB+12
	,MB_DETECT_SB+13
	,MB_DETECT_SB+14
	,MB_DETECT_SB+15
	,MB_DETECT_SB+16
	,MB_DETECT_SB+17
	,MB_DETECT_SB+18
	,MB_DETECT_SB+19
#ifdef PH7_ENABLE_JIS
	,MB_DETECT_KR      /* EUC-KR */
	,MB_DETECT_KR+1    /* UHC */
	,MB_DETECT_KR+2    /* EUC-CN */
	,MB_DETECT_KR+3    /* CP936 */
	,MB_DETECT_KR+4    /* GB18030 */
	,MB_DETECT_KR+5    /* GB18030-2022 */
	,MB_DETECT_KR+6    /* BIG-5 */
	,MB_DETECT_KR+7    /* CP950 */
	,MB_DETECT_KR+8    /* JIS */
	,MB_DETECT_KR+9    /* ISO-2022-JP */
	,MB_DETECT_KR+10   /* HZ */
	,MB_DETECT_KR+11   /* ISO-2022-KR */
	,MB_DETECT_KR+12   /* CP932 */
	,MB_DETECT_KR+13   /* SJIS-win */
	,MB_DETECT_KR+14   /* eucJP-win */
	,MB_DETECT_KR+15   /* CP51932 */
	,MB_DETECT_KR+16   /* ISO-2022-JP-MS */
	,MB_DETECT_KR+17   /* CP50220 */
	,MB_DETECT_KR+18   /* CP50221 */
	,MB_DETECT_KR+19   /* CP50222 */
	,MB_DETECT_EUCTW   /* EUC-TW */
	,MB_DETECT_EUCTW+1 /* EUC-JP-2004 */
	,MB_DETECT_EUCTW+2 /* SJIS-2004 */
	,MB_DETECT_EUCTW+3 /* ISO-2022-JP-2004 */
	,MB_DETECT_EUCTW+4 /* SJIS-mac */
	,MB_DETECT_EUCTW+5 /* SJIS-Mobile#DOCOMO */
	,MB_DETECT_EUCTW+6 /* SJIS-Mobile#KDDI */
	,MB_DETECT_EUCTW+7 /* SJIS-Mobile#SOFTBANK */
	,MB_DETECT_EUCTW+8 /* UTF-8-Mobile#DOCOMO */
	,MB_DETECT_EUCTW+9 /* UTF-8-Mobile#KDDI-A */
	,MB_DETECT_EUCTW+10 /* UTF-8-Mobile#KDDI-B */
	,MB_DETECT_EUCTW+11 /* UTF-8-Mobile#SOFTBANK */
	,MB_DETECT_EUCTW+12 /* ISO-2022-JP-MOBILE#KDDI */
#endif
	,MB_DETECT_7BIT    /* 7bit */
};
static int MbDetectEncId(const char *z,int n)
{
	int iName = MbEncodingNameId(z,n);
	return iName < 0 ? -1 : aMbNameToDetect[iName];
}
/* The canonical spelling php's `mb_detect_order()` answers for each of them --
 * `binary` reads back as `8bit`, `latin1` as `ISO-8859-1`, `UTF8` as `UTF-8`. */
static const char *const azMbDetectName[] = { "ASCII", "UTF-8", "ISO-8859-1", "8bit", "Windows-1252"
	, "EUC-JP", "SJIS"   /* ids 5 and 6: produced only by a JIS build */
	, "UCS-2", "UCS-2BE", "UCS-2LE"
	, "UCS-4", "UCS-4BE", "UCS-4LE"
	, "UTF-32", "UTF-32BE", "UTF-32LE"
	, "UTF-16", "UTF-16BE", "UTF-16LE"
	, "UTF-7", "UTF7-IMAP"
	, "Windows-1254", "ISO-8859-2", "ISO-8859-3", "ISO-8859-4", "ISO-8859-5", "ISO-8859-6", "ISO-8859-7", "ISO-8859-8", "ISO-8859-9", "ISO-8859-10", "ISO-8859-13", "ISO-8859-14", "ISO-8859-15", "ISO-8859-16", "Windows-1251", "CP866", "KOI8-R", "KOI8-U", "ArmSCII-8", "CP850"
	, "EUC-KR", "UHC"   /* ids 41 and 42: produced only by a JIS build */
	, "EUC-CN", "CP936" /* ids 43 and 44, likewise */
	, "GB18030", "GB18030-2022" /* ids 45 and 46, likewise */
	, "BIG-5", "CP950"  /* ids 47 and 48, likewise */
	, "JIS", "ISO-2022-JP" /* ids 49 and 50, likewise */
	, "HZ", "ISO-2022-KR" /* ids 51 and 52, likewise */
	, "CP932", "SJIS-win" /* ids 53 and 54, likewise */
	, "eucJP-win", "CP51932" /* ids 55 and 56, likewise */
	, "ISO-2022-JP-MS"  /* id 57, likewise */
	, "CP50220", "CP50221", "CP50222" /* ids 58..60, likewise */
	, "7bit"            /* id 61: named, never chosen, converts as ASCII */
	, "EUC-TW"          /* id 62, likewise a JIS build's */
	, "EUC-JP-2004", "SJIS-2004" /* ids 63 and 64, likewise */
	, "ISO-2022-JP-2004" /* id 65, likewise */
	, "SJIS-mac"        /* id 66, likewise */
	, "SJIS-Mobile#DOCOMO", "SJIS-Mobile#KDDI", "SJIS-Mobile#SOFTBANK" /* ids 67..69, likewise */
	, "UTF-8-Mobile#DOCOMO", "UTF-8-Mobile#KDDI-A", "UTF-8-Mobile#KDDI-B", "UTF-8-Mobile#SOFTBANK" /* ids 70..73, likewise */
	, "ISO-2022-JP-MOBILE#KDDI" /* id 74, likewise */
};
/* How many of them index the per-candidate count arrays (the `8bit` row never
 * does: it is named and counted, and never chosen; nor do the fixed-width nine). */
#define MB_DETECT_SLOTS 75
/*
 * php's `auto`: not an encoding, an encoding LIST. It is accepted exactly where a
 * list is expected -- `mb_detect_encoding()`'s $encodings and
 * `mb_convert_encoding()`'s $from_encoding -- and refused everywhere a single
 * encoding is (`mb_strlen($s,'auto')` is php's `must be a valid encoding` ValueError,
 * which this engine already answers).
 *
 * It expands to the LANGUAGE's default detect order, which for php's neutral default
 * is exactly ASCII then UTF-8 -- and NOT to whatever `mb_detect_order()` currently
 * holds. The two are indistinguishable until a script sets an order: with
 * `mb_detect_order(['ISO-8859-1'])` in force, php still answers false for a latin-1
 * byte asked with `auto` and answers `ISO-8859-1` when asked with null.
 */
static int MbNameIsAuto(const char *z,int n)
{
	while( n > 0 && (z[0]==' '||z[0]=='\t'||z[0]=='\n'||z[0]=='\r') ){ z++; n--; }
	while( n > 0 && (z[n-1]==' '||z[n-1]=='\t'||z[n-1]=='\n'||z[n-1]=='\r') ){ n--; }
	return n == 4 && SyStrnicmp(z,"auto",4) == 0;
}
/* Per-detection running state, shared by the array walker and the string path. */
typedef struct mb_detect_state mb_detect_state;
struct mb_detect_state {
	ph7_context *pCtx;
	int aErr[MB_DETECT_SLOTS];  /* precomputed per-candidate error counts */
	int aChar[MB_DETECT_SLOTS]; /* and the character count each one reads */
	int iBestEnc;     /* winning encoding id, -1 until the first that can win */
	int iBestErr;     /* its error count */
	int iBestChar;    /* and its character count */
	int nSeen;        /* candidates considered (0 -> "must specify at least one") */
	int bError;       /* an out-of-scope name threw -> abort */
	int rc;           /* the throw's propagation code (PH7_ABORT/PH7_EXCEPTION) */
};
/* A detect id (ASCII/UTF-8/ISO-8859-1/8bit/Windows-1252) as the MB_ENC_* the
 * converters speak. `8bit` reaches this only as a NAMED source encoding -- it is
 * never a detection winner -- and decodes the way ISO-8859-1 does. */
static int MbDetectIdToConvId(int iDetect)
{
	if( iDetect == 1 ){ return MB_ENC_UTF8; }
	if( iDetect == 2 || iDetect == MB_DETECT_NEVER ){ return MB_ENC_LATIN1; }
	if( iDetect == MB_DETECT_7BIT ){ return MB_ENC_ASCII; }
#ifdef PH7_ENABLE_JIS
	if( iDetect == MB_DETECT_EUCTW ){ return MB_ENC_EUCTW; }
	if( iDetect == MB_DETECT_EUCTW + 1 ){ return MB_ENC_EUCJP2004; }
	if( iDetect == MB_DETECT_EUCTW + 2 ){ return MB_ENC_SJIS2004; }
	if( iDetect == MB_DETECT_EUCTW + 3 ){ return MB_ENC_ISO2022JP2004; }
	if( iDetect == MB_DETECT_EUCTW + 4 ){ return MB_ENC_SJISMAC; }
	if( iDetect >= MB_DETECT_EUCTW + 5 && iDetect <= MB_DETECT_EUCTW + 7 ){ return MB_ENC_SJISDOCOMO + iDetect - (MB_DETECT_EUCTW + 5); }
	if( iDetect >= MB_DETECT_EUCTW + 8 && iDetect <= MB_DETECT_EUCTW + 11 ){ return MB_ENC_U8MDOCOMO + iDetect - (MB_DETECT_EUCTW + 8); }
	if( iDetect == MB_DETECT_EUCTW + 12 ){ return MB_ENC_ISO2022JPKDDI; }
#endif
	if( iDetect == 4 ){ return MB_ENC_CP1252; }
	if( iDetect == MB_DETECT_UCS2 ){ return MB_ENC_UCS2; }
	if( iDetect == MB_DETECT_UCS2 + 1 ){ return MB_ENC_UCS2BE; }
	if( iDetect == MB_DETECT_UCS2 + 2 ){ return MB_ENC_UCS2LE; }
	if( iDetect == MB_DETECT_UCS4 ){ return MB_ENC_UCS4; }
	if( iDetect == MB_DETECT_UCS4 + 1 ){ return MB_ENC_UCS4BE; }
	if( iDetect == MB_DETECT_UCS4 + 2 ){ return MB_ENC_UCS4LE; }
	if( iDetect == MB_DETECT_UTF32 ){ return MB_ENC_UTF32; }
	if( iDetect == MB_DETECT_UTF32 + 1 ){ return MB_ENC_UTF32BE; }
	if( iDetect == MB_DETECT_UTF32 + 2 ){ return MB_ENC_UTF32LE; }
	if( iDetect == MB_DETECT_UTF16 ){ return MB_ENC_UTF16; }
	if( iDetect == MB_DETECT_UTF16 + 1 ){ return MB_ENC_UTF16BE; }
	if( iDetect == MB_DETECT_UTF16 + 2 ){ return MB_ENC_UTF16LE; }
	if( iDetect == MB_DETECT_UTF7 ){ return MB_ENC_UTF7; }
	if( iDetect == MB_DETECT_UTF7 + 1 ){ return MB_ENC_UTF7IMAP; }
	if( iDetect >= MB_DETECT_SB && iDetect < MB_DETECT_SB + 20 ){
		return MB_ENC_SB_FIRST + (iDetect - MB_DETECT_SB);
	}
#ifdef PH7_ENABLE_JIS
	if( iDetect == MB_DETECT_KR ){ return MB_ENC_EUCKR; }
	if( iDetect == MB_DETECT_KR + 1 ){ return MB_ENC_UHC; }
	if( iDetect == MB_DETECT_KR + 2 ){ return MB_ENC_EUCCN; }
	if( iDetect == MB_DETECT_KR + 3 ){ return MB_ENC_CP936; }
	if( iDetect == MB_DETECT_KR + 4 ){ return MB_ENC_GB18030; }
	if( iDetect == MB_DETECT_KR + 5 ){ return MB_ENC_GB18030_2022; }
	if( iDetect == MB_DETECT_KR + 6 ){ return MB_ENC_BIG5; }
	if( iDetect == MB_DETECT_KR + 7 ){ return MB_ENC_CP950; }
	if( iDetect == MB_DETECT_KR + 8 ){ return MB_ENC_JIS; }
	if( iDetect == MB_DETECT_KR + 9 ){ return MB_ENC_ISO2022JP; }
	if( iDetect == MB_DETECT_KR + 10 ){ return MB_ENC_HZ; }
	if( iDetect == MB_DETECT_KR + 11 ){ return MB_ENC_ISO2022KR; }
	if( iDetect == MB_DETECT_KR + 12 ){ return MB_ENC_CP932; }
	if( iDetect == MB_DETECT_KR + 13 ){ return MB_ENC_SJISWIN; }
	if( iDetect == MB_DETECT_KR + 14 ){ return MB_ENC_EUCJPWIN; }
	if( iDetect == MB_DETECT_KR + 15 ){ return MB_ENC_CP51932; }
	if( iDetect == MB_DETECT_KR + 16 ){ return MB_ENC_ISO2022JPMS; }
	if( iDetect == MB_DETECT_KR + 17 ){ return MB_ENC_CP50220; }
	if( iDetect == MB_DETECT_KR + 18 ){ return MB_ENC_CP50221; }
	if( iDetect == MB_DETECT_KR + 19 ){ return MB_ENC_CP50222; }
#endif
#ifdef PH7_ENABLE_JIS
	if( iDetect == 5 ){ return MB_ENC_EUCJP; }
	if( iDetect == 6 ){ return MB_ENC_SJIS; }
#endif
	return MB_ENC_ASCII;
}
/* Fold one candidate encoding, already screened and expanded, into the running best. */
static void MbDetectConsider(mb_detect_state *pState,int enc)
{
	pState->nSeen++;
	if( MbDetectIsNever(enc) || MbDetectIsWide(enc) ){
		return;
	}
	if( pState->iBestEnc < 0
	 || pState->aErr[enc] < pState->iBestErr
	 || (pState->aErr[enc] == pState->iBestErr && pState->aChar[enc] < pState->iBestChar) ){
		pState->iBestEnc = enc;
		pState->iBestErr = pState->aErr[enc];
		pState->iBestChar = pState->aChar[enc];
	}
}
/*
 * One encoding LIST, expanded and screened: php takes an array, a comma-separated
 * string or the name `auto` wherever it wants a list, and answers the SAME two
 * ValueErrors for every one of them -- only the function and the argument change.
 * Building the list once and folding it afterwards is what lets the three list
 * positions (detect, convert-from, detect_order) share the rules.
 */
#define MB_ENCLIST_MAX 16
typedef struct mb_enclist mb_enclist;
struct mb_enclist {
	ph7_context *pCtx;
	const char *zFn;   /* "mb_detect_encoding" */
	int iArgNo;        /* php's argument NUMBER in the message */
	const char *zArg;  /* ...and its name, without the `$` */
	sxu8 aEnc[MB_ENCLIST_MAX];
	int nEnc;
	int bError;
	int rc;
};
static void MbEncListInit(mb_enclist *p,ph7_context *pCtx,const char *zFn,int iArgNo,const char *zArg)
{
	p->pCtx = pCtx; p->zFn = zFn; p->iArgNo = iArgNo; p->zArg = zArg;
	p->nEnc = 0; p->bError = 0; p->rc = PH7_OK;
}
static void MbEncListPut(mb_enclist *p,int iEnc)
{
	if( p->nEnc < MB_ENCLIST_MAX ){
		p->aEnc[p->nEnc++] = (sxu8)iEnc;
	}
}
static int MbEncListAdd(mb_enclist *p,const char *zName,int nName)
{
	int enc;
	if( MbNameIsAuto(zName,nName) ){
		MbEncListPut(p,0);   /* the language default order: ASCII, */
		MbEncListPut(p,1);   /* then UTF-8 */
		return PH7_OK;
	}
	enc = MbDetectEncId(zName,nName);
	if( enc < 0 ){
		p->bError = 1;
		p->rc = PH7_VmThrowException(p->pCtx,"ValueError",
			"%s(): Argument #%d ($%s) contains invalid encoding \"%.*s\"",
			p->zFn,p->iArgNo,p->zArg,nName,zName);
		return SXERR_ABORT;
	}
	MbEncListPut(p,enc);
	return PH7_OK;
}
/* ph7_array_walk() callback over an $encodings array. */
static int MbEncListWalker(ph7_value *pKey,ph7_value *pData,void *pUserData)
{
	mb_enclist *p = (mb_enclist *)pUserData;
	const char *zName;
	int nName;
	SXUNUSED(pKey);
	zName = ph7_value_to_string(pData,&nName);
	return MbEncListAdd(p,zName,nName);
}
/*
 * Expand pVal -- an array or a comma-separated string -- into p. Returns SXERR_ABORT
 * with p->rc carrying the throw when a name is outside this engine's set, and raises
 * php's "must specify at least one encoding" for a list that names none.
 */
static int MbEncListBuild(mb_enclist *p,ph7_value *pVal)
{
	if( ph7_value_is_array(pVal) ){
		if( ph7_array_count(pVal) < 1 ){
			p->bError = 1;
			p->rc = PH7_VmThrowException(p->pCtx,"ValueError",
				"%s(): Argument #%d ($%s) must specify at least one encoding",
				p->zFn,p->iArgNo,p->zArg);
			return SXERR_ABORT;
		}
		ph7_array_walk(pVal,MbEncListWalker,p);
		if( p->bError ){
			return SXERR_ABORT;
		}
	}else{
		const char *z;
		int n,i,iStart = 0;
		z = ph7_value_to_string(pVal,&n);
		for( i = 0 ; i <= n ; i++ ){
			if( i == n || z[i] == ',' ){
				const char *zTok = &z[iStart];
				int t = i - iStart;
				/* THE list door's trim, and the only one: a token is trimmed at both
				 * ends before it is looked up, and it is the trimmed spelling php
				 * quotes back when it does not know the name. An empty or
				 * all-whitespace token is ignored rather than refused. */
				while( t > 0 && (zTok[0]==' '||zTok[0]=='\t'||zTok[0]=='\n'||zTok[0]=='\r') ){ zTok++; t--; }
				while( t > 0 && (zTok[t-1]==' '||zTok[t-1]=='\t'||zTok[t-1]=='\n'||zTok[t-1]=='\r') ){ t--; }
				if( t > 0 && MbEncListAdd(p,zTok,t) == SXERR_ABORT ){
					return SXERR_ABORT;
				}
				iStart = i + 1;
			}
		}
	}
	if( p->nEnc < 1 ){
		p->bError = 1;
		p->rc = PH7_VmThrowException(p->pCtx,"ValueError",
			"%s(): Argument #%d ($%s) must specify at least one encoding",
			p->zFn,p->iArgNo,p->zArg);
		return SXERR_ABORT;
	}
	return PH7_OK;
}
/* The order `mb_detect_encoding()` walks with no list of its own: whatever
 * `mb_detect_order()` last set, and php's default pair until something does. */
static void MbEncListFromVmOrder(mb_enclist *p,ph7_vm *pVm)
{
	int i;
	if( pVm->nMbDetectOrder < 1 ){
		MbEncListPut(p,0);
		MbEncListPut(p,1);
		return;
	}
	for( i = 0 ; i < (int)pVm->nMbDetectOrder ; i++ ){
		MbEncListPut(p,pVm->aMbDetectOrder[i]);
	}
}
#ifdef PH7_ENABLE_JIS
typedef struct mb_count_sink mb_count_sink;
struct mb_count_sink { sxu32 nErr; sxu32 nCp; };
static void MbErrCountSink(void *pArg,sxu32 cp)
{
	mb_count_sink *p = (mb_count_sink *)pArg;
	p->nCp++;
	if( cp == MB_BAD_CODE ){
		p->nErr++;
	}
}
#endif
/* Precompute the per-candidate error and character counts for one input. */
static void MbDetectInit(mb_detect_state *pState,ph7_context *pCtx,const char *zIn,int nByte)
{
	/* Every row starts at zero: the named-never-chosen ones are not scored, and
	 * the callers that sum a state per string (mb_parse_str, the variables
	 * walk) would otherwise add whatever the stack held there. */
	SyZero(pState->aErr,sizeof(pState->aErr));
	SyZero(pState->aChar,sizeof(pState->aChar));
	pState->pCtx = pCtx;
	pState->aErr[0] = MbAsciiErrors((const unsigned char *)zIn,nByte);
	pState->aErr[1] = MbUtf8Errors((const unsigned char *)zIn,nByte);
	pState->aErr[2] = 0;   /* every byte is a character of ISO-8859-1 */
	pState->aErr[3] = 0;   /* (the 8bit row: named, counted, never chosen) */
	pState->aErr[4] = 0;   /* ...and of Windows-1252 */
	pState->aChar[0] = nByte;
	pState->aChar[1] = (int)MbStrlen(zIn,(sxu32)nByte,MB_ENC_UTF8);
	pState->aChar[2] = nByte;
	pState->aChar[3] = nByte;
	pState->aChar[4] = nByte;
	{
		/* the table pages: every byte a character, an undefined one an error */
		int j,k;
		for( j = 0 ; j < 20 ; j++ ){
			int nErr = 0;
			for( k = 0 ; k < nByte ; k++ ){
				if( MbSbDecode(MB_ENC_SB_FIRST + j,(unsigned char)zIn[k]) == MB_BAD_CODE ){
					nErr++;
				}
			}
			pState->aErr[MB_DETECT_SB + j] = nErr;
			pState->aChar[MB_DETECT_SB + j] = nByte;
		}
	}
#ifdef PH7_ENABLE_JIS
	{
		/* The wide candidates have to be walked: their error count and their
		 * character count are the same walk, and neither is the byte count. */
		static const int aWide[] = { 5, 6, MB_DETECT_KR, MB_DETECT_KR + 1, MB_DETECT_KR + 2, MB_DETECT_KR + 3,
			MB_DETECT_KR + 4, MB_DETECT_KR + 5, MB_DETECT_KR + 6, MB_DETECT_KR + 7,
			MB_DETECT_KR + 12, MB_DETECT_KR + 13, MB_DETECT_KR + 14, MB_DETECT_KR + 15, MB_DETECT_EUCTW,
			MB_DETECT_EUCTW + 1, MB_DETECT_EUCTW + 2, MB_DETECT_EUCTW + 4, MB_DETECT_EUCTW + 5,
			MB_DETECT_EUCTW + 6, MB_DETECT_EUCTW + 7, MB_DETECT_EUCTW + 8, MB_DETECT_EUCTW + 9,
			MB_DETECT_EUCTW + 10, MB_DETECT_EUCTW + 11 };
		int w;
		for( w = 0 ; w < (int)SX_ARRAYSIZE(aWide) ; w++ ){
			int j = aWide[w];
			int iEnc = MbDetectIdToConvId(j);
			const unsigned char *z = (const unsigned char *)zIn;
			sxu32 i = 0,nLen,nErr = 0,nCp = 0;
			while( i < (sxu32)nByte ){
				if( MbJisDecode(&z[i],(sxu32)nByte - i,iEnc,&nLen) == MB_BAD_CODE ){
					nErr++;
				}
				i += nLen;
				nCp++;
			}
			pState->aErr[j] = (int)nErr;
			pState->aChar[j] = (int)nCp;
		}
		{
			/* the two ISO-2022-JP readings, decoded whole; php's stricter
			 * check failing counts as one more error */
			int j;
			for( j = MB_DETECT_KR + 8 ; j <= MB_DETECT_KR + 19 ; j += (j == MB_DETECT_KR + 11 ? 5 : 1) ){
				int iEnc = MbDetectIdToConvId(j);
				mb_count_sink sCnt;
				sCnt.nErr = 0;
				sCnt.nCp = 0;
				MbStatefulDecode((const unsigned char *)zIn,(sxu32)nByte,iEnc,MbErrCountSink,&sCnt);
				if( MbEncIsJis2022(iEnc) && !MbJis2022Valid((const unsigned char *)zIn,(sxu32)nByte,iEnc) ){
					sCnt.nErr++;
				}
				pState->aErr[j] = (int)sCnt.nErr;
				pState->aChar[j] = (int)sCnt.nCp;
			}
		}
		{
			/* ISO-2022-JP-2004: no check of its own, its decode is the count */
			mb_count_sink sCnt;
			sCnt.nErr = 0;
			sCnt.nCp = 0;
			MbStatefulDecode((const unsigned char *)zIn,(sxu32)nByte,MB_ENC_ISO2022JP2004,MbErrCountSink,&sCnt);
			pState->aErr[MB_DETECT_EUCTW + 3] = (int)sCnt.nErr;
			pState->aChar[MB_DETECT_EUCTW + 3] = (int)sCnt.nCp;
			sCnt.nErr = 0;
			sCnt.nCp = 0;
			MbStatefulDecode((const unsigned char *)zIn,(sxu32)nByte,MB_ENC_ISO2022JPKDDI,MbErrCountSink,&sCnt);
			pState->aErr[MB_DETECT_EUCTW + 12] = (int)sCnt.nErr;
			pState->aChar[MB_DETECT_EUCTW + 12] = (int)sCnt.nCp;
		}
	}
#endif
	pState->iBestEnc = -1;
	pState->iBestErr = 0;
	pState->iBestChar = 0;
	pState->nSeen = 0;
	pState->bError = 0;
	pState->rc = PH7_OK;
}
static int PH7_builtin_mb_detect_encoding(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zIn;
	int nByte,bStrict = 0;
	mb_detect_state sState;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zIn = ph7_value_to_string(apArg[0],&nByte);
	/* An omitted $strict is mbstring.strict_detection's, not false. */
	bStrict = nArg > 2 ? ph7_value_to_bool(apArg[2])
		: PH7_VmIniGetBool(pCtx->pVm,"mbstring.strict_detection",0);
	MbDetectInit(&sState,pCtx,zIn,nByte);
	{
		/* php walks a LIST here: an array, a comma string, or `auto` -- and with
		 * nothing given at all, the detect ORDER a script may have set. */
		mb_enclist sList;
		int i;
		MbEncListInit(&sList,pCtx,"mb_detect_encoding",2,"encodings");
		if( nArg < 2 || ph7_value_is_null(apArg[1]) ){
			MbEncListFromVmOrder(&sList,pCtx->pVm);
		}else if( MbEncListBuild(&sList,apArg[1]) == SXERR_ABORT ){
			return sList.rc;
		}
		{
			/* php takes the non-encodings (8bit, binary) out of the list first, and
			 * a list of ONE is no contest: that encoding is the answer -- only
			 * strict detection still asks whether the string is valid in it
			 * (mb_check_encoding's own rule). A wide one included. */
			int nReal = 0,iOnly = -1;
			for( i = 0 ; i < sList.nEnc ; i++ ){
				if( !MbDetectIsNever(sList.aEnc[i]) ){
					nReal++;
					iOnly = sList.aEnc[i];
				}
			}
			if( nReal == 1 ){
				if( bStrict && !MbBufferIsValid(zIn,(sxu32)nByte,MbDetectIdToConvId(iOnly)) ){
					ph7_result_bool(pCtx,0);
				}else{
					ph7_result_string(pCtx,azMbDetectName[iOnly],-1);
				}
				return PH7_OK;
			}
		}
		for( i = 0 ; i < sList.nEnc ; i++ ){
			MbDetectConsider(&sState,sList.aEnc[i]);
		}
	}
	if( sState.iBestEnc < 0 || (bStrict && sState.iBestErr > 0) ){
		/* nothing but 8bit/binary was named, or the best candidate still had an
		 * error and the caller asked for a strict answer */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	{
		const char *zWin = azMbDetectName[sState.iBestEnc];
		ph7_result_string(pCtx,zWin,-1);
	}
	return PH7_OK;
}
/*
 * array mb_list_encodings(): the encodings this engine models, in php's own
 * spelling and php's own order for the five they share. php answers 79 names;
 * this is the scope cut, spelled out rather than hidden -- a program that asks
 * (Respect\Validation's Charset validator does, to screen its argument) gets a
 * truthful list of what will actually work here.
 */
static int PH7_builtin_mb_list_encodings(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	static const char *const azList[] = { "7bit", "8bit", "UCS-4", "UCS-4BE", "UCS-4LE",
		"UCS-2", "UCS-2BE", "UCS-2LE", "UTF-32", "UTF-32BE", "UTF-32LE",
		"UTF-16", "UTF-16BE", "UTF-16LE", "UTF-8", "UTF-7", "UTF7-IMAP", "ASCII",
#ifdef PH7_ENABLE_JIS
		"EUC-JP", "SJIS", "eucJP-win", "EUC-JP-2004", "SJIS-Mobile#DOCOMO", "SJIS-Mobile#KDDI", "SJIS-Mobile#SOFTBANK", "SJIS-mac", "SJIS-2004", "UTF-8-Mobile#DOCOMO", "UTF-8-Mobile#KDDI-A", "UTF-8-Mobile#KDDI-B", "UTF-8-Mobile#SOFTBANK", "CP932", "SJIS-win", "CP51932", "JIS", "ISO-2022-JP", "ISO-2022-JP-MS", "GB18030", "GB18030-2022",
#endif
		"Windows-1252", "Windows-1254", "ISO-8859-1", "ISO-8859-2", "ISO-8859-3", "ISO-8859-4",
		"ISO-8859-5", "ISO-8859-6", "ISO-8859-7", "ISO-8859-8", "ISO-8859-9", "ISO-8859-10",
		"ISO-8859-13", "ISO-8859-14", "ISO-8859-15", "ISO-8859-16",
#ifdef PH7_ENABLE_JIS
		"EUC-CN", "CP936", "HZ", "EUC-TW", "BIG-5", "CP950", "EUC-KR", "UHC", "ISO-2022-KR",
#endif
		"Windows-1251", "CP866",
		"KOI8-R", "KOI8-U", "ArmSCII-8", "CP850"
#ifdef PH7_ENABLE_JIS
		, "ISO-2022-JP-2004", "ISO-2022-JP-MOBILE#KDDI", "CP50220", "CP50221", "CP50222"
#endif
		};
	ph7_value *pArray, *pName;
	int i;
	SXUNUSED(nArg); SXUNUSED(apArg);
	pArray = ph7_context_new_array(pCtx);
	pName = ph7_context_new_scalar(pCtx);
	if( pArray == 0 || pName == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	for( i = 0 ; i < (int)SX_ARRAYSIZE(azList) ; i++ ){
		ph7_value_string(pName,azList[i],-1);
		ph7_array_add_elem(pArray,0,pName);
		ph7_value_reset_string_cursor(pName);
	}
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * array mb_encoding_aliases(string $encoding)
 *
 * The OTHER aliases php knows for an encoding -- never its canonical name, and an
 * empty array for one that has none. The lookup takes an alias too (`latin1`
 * answers ISO-8859-1's list) and is case-insensitive; a name outside this engine's
 * modelled set is the family's usual "must be a valid encoding" ValueError, which
 * is what php raises for a name IT does not know.
 *
 * Something asks for it: every static analyser built on phpstan reads its supported
 * encodings as `mb_list_encodings()` crossed with this, and treats a `false` as
 * unreachable -- so with the name missing, symfony/polyfill-mbstring's stand-in ran
 * instead and returned `false` against its own declared `: array`.
 */
static int PH7_builtin_mb_encoding_aliases(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zEnc;
	int nEnc,iName;
	ph7_value *pArray, *pName;
	const char *const *pz;
	if( nArg < 1 ){
		return PH7_OK; /* the declared `string $encoding` screen already spoke */
	}
	zEnc = ph7_value_to_string(apArg[0],&nEnc);
	iName = MbEncodingNameId(zEnc,nEnc);
	if( iName < 0 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"mb_encoding_aliases(): Argument #1 ($encoding) must be a valid encoding, \"%.*s\" given",
			nEnc,zEnc);
	}
	pArray = ph7_context_new_array(pCtx);
	pName = ph7_context_new_scalar(pCtx);
	if( pArray == 0 || pName == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	for( pz = aMbEncName[iName].azAlias ; *pz ; pz++ ){
		ph7_value_string(pName,*pz,-1);
		ph7_array_add_elem(pArray,0,pName);
		ph7_value_reset_string_cursor(pName);
	}
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * array|bool mb_detect_order(array|string|null $encoding = null)
 *
 * php's detect ORDER: the list `mb_detect_encoding()` walks when it is given no list
 * of its own. Reading it answers the canonical names; setting it answers `true` and
 * takes an array, a comma string, or `auto` -- which resets it to the LANGUAGE's
 * default pair rather than to whatever is in force (php's own reading of the name).
 * A name outside this engine's set, and an empty list, raise php's two ValueErrors.
 */
static int PH7_builtin_mb_detect_order(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	mb_enclist sList;
	int i;
	if( nArg < 1 || ph7_value_is_null(apArg[0]) ){
		/* Read it back, in the spelling php answers. */
		ph7_value *pArray = ph7_context_new_array(pCtx);
		ph7_value *pName = ph7_context_new_scalar(pCtx);
		if( pArray == 0 || pName == 0 ){
			return PH7_ContextMemoryError(pCtx);
		}
		MbEncListInit(&sList,pCtx,"mb_detect_order",1,"encoding");
		MbEncListFromVmOrder(&sList,pVm);
		for( i = 0 ; i < sList.nEnc ; i++ ){
			const char *zName = azMbDetectName[sList.aEnc[i]];
			ph7_value_string(pName,zName,-1);
			ph7_array_add_elem(pArray,0,pName);
			ph7_value_reset_string_cursor(pName);
		}
		ph7_result_value(pCtx,pArray);
		return PH7_OK;
	}
	MbEncListInit(&sList,pCtx,"mb_detect_order",1,"encoding");
	if( MbEncListBuild(&sList,apArg[0]) == SXERR_ABORT ){
		return sList.rc;
	}
	if( sList.nEnc > (int)sizeof(pVm->aMbDetectOrder) ){
		sList.nEnc = (int)sizeof(pVm->aMbDetectOrder);
	}
	for( i = 0 ; i < sList.nEnc ; i++ ){
		pVm->aMbDetectOrder[i] = sList.aEnc[i];
	}
	pVm->nMbDetectOrder = (sxu8)sList.nEnc;
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/*
 * mb_convert_encoding(array|string $string, string $to_encoding,
 *                     array|string|null $from_encoding = null): array|string
 *
 * PHL's encoding scope is UTF-8, the byte encodings (8bit/binary/ASCII) and
 * ISO-8859-1 (the scope cut — php's full encoding zoo is out; a php-valid
 * name PHL does not model, e.g. SJIS, raises the same ValueError php uses for a
 * truly invalid name). ISO-8859-1 is carried because it is the documented
 * replacement path for the removed utf8_encode()/utf8_decode() builtins:
 * mb_convert_encoding($s,'UTF-8','ISO-8859-1') and its inverse. Conversion is
 * codepoint-exact for the modelled encodings; a source byte or codepoint that
 * cannot be represented in the target maps to '?' (0x3F), php's default
 * substitute character.
 */
/* The plain UCS-2, UCS-4 and UTF-32 names read a leading byte-order mark when a
 * whole string is decoded: it is consumed and says which endianness the rest
 * takes, big-endian without one. Returns the bytes to skip and resolves *piEnc to
 * the endian spelling; any other encoding is left as it is. */
static sxu32 MbBomStart(const unsigned char *z,sxu32 n,int *piEnc)
{
	if( *piEnc == MB_ENC_UCS2 || *piEnc == MB_ENC_UTF16 ){
		int bUcs2 = *piEnc == MB_ENC_UCS2;
		if( n >= 2 && z[0] == 0xFF && z[1] == 0xFE ){
			*piEnc = bUcs2 ? MB_ENC_UCS2LE : MB_ENC_UTF16LE;
			return 2;
		}
		*piEnc = bUcs2 ? MB_ENC_UCS2BE : MB_ENC_UTF16BE;
		return (n >= 2 && z[0] == 0xFE && z[1] == 0xFF) ? 2 : 0;
	}
	if( *piEnc == MB_ENC_UCS4 || *piEnc == MB_ENC_UTF32 ){
		int bUcs4 = *piEnc == MB_ENC_UCS4;
		if( n >= 4 && z[0] == 0xFF && z[1] == 0xFE && z[2] == 0 && z[3] == 0 ){
			*piEnc = bUcs4 ? MB_ENC_UCS4LE : MB_ENC_UTF32LE;
			return 4;
		}
		*piEnc = bUcs4 ? MB_ENC_UCS4BE : MB_ENC_UTF32BE;
		return (n >= 4 && z[0] == 0 && z[1] == 0 && z[2] == 0xFE && z[3] == 0xFF) ? 4 : 0;
	}
	return 0;
}
/* --- UTF-7 and UTF7-IMAP ------------------------------------------------ */
static int MbUtf7B64(int c,int bImap)
{
	if( c >= 'A' && c <= 'Z' ){ return c - 'A'; }
	if( c >= 'a' && c <= 'z' ){ return c - 'a' + 26; }
	if( c >= '0' && c <= '9' ){ return c - '0' + 52; }
	if( c == '+' ){ return 62; }
	if( c == (bImap ? ',' : '/') ){ return 63; }
	return -1;
}
/*
 * Decode a whole string. Outside a run a byte is its own character -- under
 * UTF-7 any one below 0x80 (the check is stricter than the decoder, see
 * MbUtf7Valid), under IMAP the printable ASCII but `&` -- and anything else is
 * an error character. A run accumulates six bits a base64 character and hands
 * out a UTF-16 unit for every sixteen; a surrogate pair is one character, a
 * surrogate out of one an error, and under IMAP a unit IMAP must write directly
 * (printable ASCII) is one too. The run ends at the first byte outside the
 * alphabet: a `-` there is consumed, and a pending high surrogate or bits left
 * over that are not padding make ONE error character -- as does, under IMAP, a
 * run not closed by `-` (whose closing byte the error takes). An empty run is
 * the escape for the shift character itself (`+-`, `&-`); under UTF-7 a shift
 * with no run at all is nothing.
 */
static void MbUtf7Decode(const unsigned char *z,sxu32 n,int bImap,MbCodeSink xSink,void *pArg)
{
	int cShift = bImap ? '&' : '+';
	sxu32 i = 0;
	while( i < n ){
		sxu32 nBits = 0,uBuf = 0,uHigh = 0;
		int c = z[i],bAny = 0,bBad;
		if( c != cShift ){
			if( bImap ? (c < 0x20 || c > 0x7E) : (c >= 0x80) ){
				xSink(pArg,MB_BAD_CODE);
			}else{
				xSink(pArg,(sxu32)c);
			}
			i++;
			continue;
		}
		i++;
		while( i < n ){
			int v = MbUtf7B64(z[i],bImap);
			sxu32 u;
			if( v < 0 ){
				break;
			}
			i++;
			bAny = 1;
			uBuf = ((uBuf << 6) | (sxu32)v) & 0x3FFFFF;
			nBits += 6;
			if( nBits < 16 ){
				continue;
			}
			nBits -= 16;
			u = (uBuf >> nBits) & 0xFFFF;
			if( uHigh ){
				if( u >= 0xDC00 && u <= 0xDFFF ){
					xSink(pArg,0x10000 + ((uHigh - 0xD800) << 10) + (u - 0xDC00));
					uHigh = 0;
					continue;
				}
				xSink(pArg,MB_BAD_CODE);
				uHigh = 0;
			}
			if( u >= 0xD800 && u <= 0xDBFF ){
				uHigh = u;
			}else if( (u >= 0xDC00 && u <= 0xDFFF) || (bImap && u >= 0x20 && u <= 0x7E) ){
				xSink(pArg,MB_BAD_CODE);
			}else{
				xSink(pArg,u);
			}
		}
		if( !bAny ){
			if( i < n && z[i] == '-' ){
				xSink(pArg,(sxu32)cShift);
				i++;
			}else if( bImap ){
				xSink(pArg,MB_BAD_CODE);
				if( i < n ){
					i++;
				}
			}
			continue;
		}
		bBad = uHigh != 0 || nBits >= 6 || (uBuf & ((1u << nBits) - 1)) != 0;
		if( i < n && z[i] == '-' ){
			i++;
		}else if( bImap ){
			/* No `-`: a byte that cut the run short is one error with whatever
			 * was wrong, and goes with it; at the end of the string the missing
			 * `-` is an error of its own, after bad padding but not after an
			 * incomplete last character. */
			if( i >= n && bBad && nBits < 6 ){
				xSink(pArg,MB_BAD_CODE);
			}
			bBad = 1;
			if( i < n ){
				i++;
			}
		}
		if( bBad ){
			xSink(pArg,MB_BAD_CODE);
		}
	}
}
/* No error character: php's validator, which under UTF-7 is stricter than its
 * decoder -- outside a run only NUL, the tab, LF and CR and the printable ASCII
 * but `\` and `~` are UTF-7, and a shift followed by neither the alphabet nor
 * `-` is malformed. */
static void MbBadSink(void *pArg,sxu32 cp)
{
	if( cp == MB_BAD_CODE ){
		*(int *)pArg = 0;
	}
}
static int MbUtf7Valid(const unsigned char *z,sxu32 n,int bImap)
{
	int bOk = 1;
	sxu32 i;
	MbUtf7Decode(z,n,bImap,MbBadSink,&bOk);
	if( !bOk || bImap ){
		return bOk;
	}
	for( i = 0 ; i < n ; ){
		int c = z[i];
		if( c == '+' ){
			i++;
			if( i < n && MbUtf7B64(z[i],0) < 0 && z[i] != '-' ){
				return 0;
			}
			while( i < n && MbUtf7B64(z[i],0) >= 0 ){
				i++;
			}
			if( i < n && z[i] == '-' ){
				i++;
			}
			continue;
		}
		if( !(c == 0 || c == '\t' || c == '\n' || c == '\r' || (c >= 0x20 && c <= 0x7D && c != '\\')) ){
			return 0;
		}
		i++;
	}
	return 1;
}
/* The writer. Under UTF-7 only RFC 2152's set D, the space, tab, CR, LF and NUL
 * go out as they are; under IMAP the printable ASCII, `&` written `&-`. Anything
 * else joins a base64 run of its UTF-16 units, which always closes with `-`. */
static int MbUtf7Direct(sxu32 cp,int bImap)
{
	if( bImap ){
		return cp >= 0x20 && cp <= 0x7E && cp != '&';
	}
	if( (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z') || (cp >= '0' && cp <= '9') ){
		return 1;
	}
	return cp == 0 || cp == '\t' || cp == '\n' || cp == '\r' || cp == ' ' || cp == '\''
		|| cp == '(' || cp == ')' || cp == ',' || cp == '-' || cp == '.' || cp == '/'
		|| cp == ':' || cp == '?';
}
static void MbUtf7Char(mb_utf7_out *p,int c)
{
	char ch = (char)c;
	SyBlobAppend(p->pOut,&ch,1);
}
static void MbUtf7Unit(mb_utf7_out *p,sxu32 u)
{
	static const char zB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+";
	p->uBuf = (p->uBuf << 16) | u;
	p->nBits += 16;
	while( p->nBits >= 6 ){
		sxu32 v;
		p->nBits -= 6;
		v = (p->uBuf >> p->nBits) & 63;
		MbUtf7Char(p,v < 63 ? zB64[v] : (p->bImap ? ',' : '/'));
	}
	p->uBuf &= (1u << p->nBits) - 1;
}
/* End a run before cNext (-1 at the end of the string). IMAP always writes the
 * closing `-`; UTF-7 writes it only where the next byte would otherwise read as
 * part of the run -- the alphabet, or a `-` of its own -- before a NUL, and at
 * the end. */
static void MbUtf7Close(mb_utf7_out *p,int cNext)
{
	static const char zB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+";
	if( !p->bRun ){
		return;
	}
	if( p->nBits > 0 ){
		sxu32 v = (p->uBuf << (6 - p->nBits)) & 63;
		MbUtf7Char(p,v < 63 ? zB64[v] : (p->bImap ? ',' : '/'));
	}
	if( p->bImap || cNext <= 0 || cNext == '-' || MbUtf7B64(cNext,0) >= 0 ){   /* NUL too */
		MbUtf7Char(p,'-');
	}
	p->bRun = 0;
	p->uBuf = 0;
	p->nBits = 0;
}
static void MbUtf7Put(mb_utf7_out *p,sxu32 cp)
{
	if( cp > 0x10FFFF ){
		cp = '?';
	}
	if( MbUtf7Direct(cp,p->bImap) ){
		MbUtf7Close(p,(int)cp);
		MbUtf7Char(p,(int)cp);
		return;
	}
	if( p->bImap && cp == '&' ){
		MbUtf7Close(p,'&');
		SyBlobAppend(p->pOut,"&-",2);
		return;
	}
	if( !p->bRun ){
		MbUtf7Char(p,p->bImap ? '&' : '+');
		p->bRun = 1;
	}
	if( cp > 0xFFFF ){
		MbUtf7Unit(p,0xD800 + ((cp - 0x10000) >> 10));
		MbUtf7Unit(p,0xDC00 + ((cp - 0x10000) & 0x3FF));
	}else{
		MbUtf7Unit(p,cp);
	}
}
/*
 * mb_strcut() under UTF-7 and UTF7-IMAP. php cuts BYTES there: the ones before
 * $start are read (so a cut that starts inside a run reads on in it), then the
 * byte range grows one byte at a time while what it decodes to, written out
 * again and closed, still fits $length -- so the answer is a re-encoding of the
 * characters those bytes hold, never longer than $length. Written from that
 * observable rule over this file's own reader and writer (php's libmbfl is
 * LGPL): the reader below is MbUtf7Decode one byte at a time, with no end of
 * input -- a run the range cuts into simply has not produced its character.
 */
typedef struct mb_utf7_rd mb_utf7_rd;
struct mb_utf7_rd {
	int bImap,bRun,bAny;
	sxu32 uBuf,nBits,uHigh;
};
static void MbUtf7Feed(mb_utf7_rd *r,int c,MbCodeSink xSink,void *pArg)
{
	int cShift = r->bImap ? '&' : '+';
	if( r->bRun ){
		int v = MbUtf7B64(c,r->bImap);
		if( v >= 0 ){
			sxu32 u;
			r->bAny = 1;
			r->uBuf = ((r->uBuf << 6) | (sxu32)v) & 0x3FFFFF;
			r->nBits += 6;
			if( r->nBits < 16 ){
				return;
			}
			r->nBits -= 16;
			u = (r->uBuf >> r->nBits) & 0xFFFF;
			if( r->uHigh ){
				if( u >= 0xDC00 && u <= 0xDFFF ){
					xSink(pArg,0x10000 + ((r->uHigh - 0xD800) << 10) + (u - 0xDC00));
					r->uHigh = 0;
					return;
				}
				xSink(pArg,MB_BAD_CODE);
				r->uHigh = 0;
			}
			if( u >= 0xD800 && u <= 0xDBFF ){
				r->uHigh = u;
			}else if( (u >= 0xDC00 && u <= 0xDFFF) || (r->bImap && u >= 0x20 && u <= 0x7E) ){
				xSink(pArg,MB_BAD_CODE);
			}else{
				xSink(pArg,u);
			}
			return;
		}
		/* the run ends at this byte (MbUtf7Decode's rules) */
		r->bRun = 0;
		if( !r->bAny ){
			if( c == '-' ){
				xSink(pArg,(sxu32)cShift);
				return;
			}
			if( r->bImap ){
				xSink(pArg,MB_BAD_CODE);
				return;
			}
		}else{
			int bBad = r->uHigh != 0 || r->nBits >= 6 || (r->uBuf & ((1u << r->nBits) - 1)) != 0;
			if( c == '-' ){
				if( bBad ){
					xSink(pArg,MB_BAD_CODE);
				}
				return;
			}
			if( r->bImap ){
				xSink(pArg,MB_BAD_CODE);
				return;
			}
			if( bBad ){
				xSink(pArg,MB_BAD_CODE);
			}
		}
		/* under UTF-7 the byte that ended the run is read as itself */
	}
	if( c == cShift ){
		r->bRun = 1;
		r->bAny = 0;
		r->uBuf = r->nBits = r->uHigh = 0;
		return;
	}
	if( r->bImap ? (c < 0x20 || c > 0x7E) : (c >= 0x80) ){
		xSink(pArg,MB_BAD_CODE);
	}else{
		xSink(pArg,(sxu32)c);
	}
}
/* The error characters the reader would hand out if the input ended here
 * (MbUtf7Decode's end of input): what a trial close of the range says. */
static sxu32 MbUtf7RdEndErrors(const mb_utf7_rd *r)
{
	int bBad;
	if( !r->bRun ){
		return 0;
	}
	if( !r->bAny ){
		return r->bImap ? 1 : 0;
	}
	bBad = r->uHigh != 0 || r->nBits >= 6 || (r->uBuf & ((1u << r->nBits) - 1)) != 0;
	if( r->bImap ){
		return 1;
	}
	return bBad ? 1 : 0;
}
typedef struct mb_utf7_cut mb_utf7_cut;
struct mb_utf7_cut {
	SySet aCp;     /* the characters the range has produced so far */
	int bOn;       /* past $start: keep them */
};
static void MbUtf7CutSink(void *pArg,sxu32 cp)
{
	mb_utf7_cut *p = (mb_utf7_cut *)pArg;
	if( p->bOn ){
		SySetPut(&p->aCp,(const void *)&cp);
	}
}
/* The characters written out and closed, as the cut would answer them -- with
 * nErr error characters after them for a TRIAL close (each written `?`). */
static void MbUtf7CutWrite(SyBlob *pOut,const sxu32 *aCp,sxu32 nCp,int bImap,sxu32 nErr)
{
	mb_utf7_out sW;
	sxu32 k;
	SyBlobReset(pOut);
	sW.pOut = pOut;
	sW.bImap = bImap;
	sW.bRun = 0;
	sW.uBuf = sW.nBits = 0;
	for( k = 0 ; k < nCp ; k++ ){
		MbUtf7Put(&sW,aCp[k] == MB_BAD_CODE ? '?' : aCp[k]);
	}
	for( k = 0 ; k < nErr ; k++ ){
		MbUtf7Put(&sW,'?');
	}
	MbUtf7Close(&sW,-1);
}
static void MbUtf7Strcut(ph7_context *pCtx,const unsigned char *z,sxu32 n,sxu32 iFrom,sxu32 nLen,int bImap)
{
	ph7_vm *pVm = pCtx->pVm;
	mb_utf7_rd sRd;
	mb_utf7_cut sCut;
	SyBlob sTry,sKept;
	sxu32 i,nKept = 0;
	SyZero(&sRd,sizeof(sRd));
	sRd.bImap = bImap;
	SySetInit(&sCut.aCp,&pVm->sAllocator,sizeof(sxu32));
	sCut.bOn = 0;
	SyBlobInit(&sTry,&pVm->sAllocator);
	SyBlobInit(&sKept,&pVm->sAllocator);
	if( iFrom > n ){
		iFrom = n;
	}
	for( i = 0 ; i < iFrom ; i++ ){
		MbUtf7Feed(&sRd,z[i],MbUtf7CutSink,&sCut);
	}
	sCut.bOn = 1;
	if( nLen > n - iFrom ){
		nLen = n - iFrom;
	}
	for( ; i < n ; i++ ){
		MbUtf7Feed(&sRd,z[i],MbUtf7CutSink,&sCut);
		/* the trial close: the range so far, and what a run it cuts into would
		 * report if the input ended there -- which the answer itself never
		 * carries (the final close says nothing about the cut) */
		MbUtf7CutWrite(&sTry,(const sxu32 *)SySetBasePtr(&sCut.aCp),SySetUsed(&sCut.aCp),bImap,
			MbUtf7RdEndErrors(&sRd));
		if( SyBlobLength(&sTry) > nLen ){
			break;
		}
		if( SySetUsed(&sCut.aCp) != nKept ){
			nKept = SySetUsed(&sCut.aCp);
			MbUtf7CutWrite(&sKept,(const sxu32 *)SySetBasePtr(&sCut.aCp),nKept,bImap,0);
		}
	}
	ph7_result_string(pCtx,(const char *)SyBlobData(&sKept),(int)SyBlobLength(&sKept));
	SyBlobRelease(&sTry);
	SyBlobRelease(&sKept);
	SySetRelease(&sCut.aCp);
}
/* One decoded character into idTo, as every conversion writes it. */
static void MbConvertOne(ph7_context *pCtx,SyBlob *pOut,sxu32 cp,int idTo)
{
	if( cp == MB_BAD_CODE ){
		/* an error character in the SOURCE: no code point to spell out */
		MbSubstAppend(pCtx,pOut,idTo,-1);
		pCtx->pVm->nMbIllegalChars++;   /* mb_get_info('illegal_chars') */
		return;
	}
	if( !MbEncHolds(idTo,cp) ){
		/* a code point the TARGET cannot hold, which is the one substitution
		 * that knows what it lost — php's "long" and "entity" spell it out */
		MbSubstAppend(pCtx,pOut,idTo,(sxi64)cp);
		pCtx->pVm->nMbIllegalChars++;
		return;
	}
	MbEncodeRaw(pOut,cp,idTo);
}
typedef struct mb_conv_sink mb_conv_sink;
struct mb_conv_sink {
	ph7_context *pCtx;
	SyBlob *pOut;
	int idTo;
};
static void MbConvertSink(void *pArg,sxu32 cp)
{
	mb_conv_sink *p = (mb_conv_sink *)pArg;
	MbConvertOne(p->pCtx,p->pOut,cp,p->idTo);
}
/* Transcode one byte buffer from idFrom to idTo, appending to pOut. Input that
 * cannot be represented in the target substitutes '?' (0x3F), php's default. */
#ifdef PH7_ENABLE_JIS
/*
 * php's SJIS-mac writer, step for step: a base with a suffix cell waits for the
 * character after it (its suffix: the cell; else its fallback, or a NUL byte for
 * a base that has none), a transcoding hint must be followed by one of php's
 * sequences -- the FIRST whose second character matches, after which every
 * character must match or each one seen is an error. *piState carries a wait
 * across calls (bEnd false), as php's does: the character, or for a sequence its
 * row << 24 | position << 16 | hint -- and row 0 reads back as a bare hint, as
 * php's does. Errors go through the substitute (pCtx 0: php's MIME '?').
 */
static void MbMacErr(ph7_context *pCtx,SyBlob *pOut,sxu32 cp)
{
	if( pCtx == 0 ){
		SyBlobAppend(pOut,"?",1);
		return;
	}
	MbSubstAppend(pCtx,pOut,MB_ENC_SJISMAC,cp == MB_BAD_CODE ? -1 : (sxi64)cp);
	pCtx->pVm->nMbIllegalChars++;
}
static void MbMacPut(SyBlob *pOut,int s,int bTwo)
{
	unsigned char z[2];
	if( s <= 0xFF && !bTwo ){
		z[0] = (unsigned char)s;
		SyBlobAppend(pOut,z,1);
		return;
	}
	z[0] = (unsigned char)(s >> 8);
	z[1] = (unsigned char)(s & 0xFF);
	SyBlobAppend(pOut,z,2);
}
static int MbMacSf(sxu32 w,sxu32 w2,int bAny)
{
	int k;
	for( k = 0 ; k < PH7_MB_MAC_NSF ; k++ ){
		if( aMbMacSf[3 * k] == w && (bAny || aMbMacSf[3 * k + 1] == w2) ){
			return aMbMacSf[3 * k + 2];
		}
	}
	return -1;
}
static int MbMacFallback(sxu32 w)
{
	int k;
	for( k = 0 ; k < PH7_MB_MAC_NFB ; k++ ){
		if( aMbMacFb[2 * k] == w ){
			return aMbMacFb[2 * k + 1];
		}
	}
	return 0;
}
static void MbMacEncode(ph7_context *pCtx,SyBlob *pOut,const sxu32 *in,sxu32 len,int bEnd,int *piState)
{
	sxu32 w,w2;
	int i,index,expected,j,s;
	if( *piState ){
		sxu32 st = (sxu32)*piState;
		w = st & 0xFFFF;
		*piState = 0;
		if( st & 0xFF000000u ){
			i = (int)(st >> 24);
			index = (int)((st >> 16) & 0xFF);
			goto resume_hint;
		}
		goto process;
	}
	while( len-- ){
		w = *in++;
process:
		if( w >= 0x2000 && w != MB_BAD_CODE ){
			if( MbMacSf(w,0,1) >= 0 ){
				if( len == 0 ){
					if( bEnd ){
						s = MbMacFallback(w);
						if( s ){
							MbMacPut(pOut,s,1);
						}else{
							MbMacErr(pCtx,pOut,w);
						}
					}else{
						*piState = (int)w;
					}
					return;
				}
				w2 = *in++;
				len--;
				s = MbMacSf(w,w2,0);
				if( s < 0 ){
					in--;
					len++;
					s = MbMacFallback(w);
				}
				MbMacPut(pOut,s,0);
				continue;
			}
			if( w >= 0xF860 && w <= 0xF862 ){
				if( len == 0 ){
					if( bEnd ){
						MbMacErr(pCtx,pOut,w);
					}else{
						*piState = (int)w;
					}
					return;
				}
				w2 = *in++;
				len--;
				for( i = 0 ; i < PH7_MB_MAC_NHINT ; i++ ){
					if( aMbMacHint[7 * i + 2] == w && aMbMacHint[7 * i + 3] == w2 ){
						index = 3;
resume_hint:
						expected = (int)(w - 0xF860) + 3;
						while( index <= expected ){
							if( len == 0 ){
								if( bEnd ){
									for( j = 1 ; j < index ; j++ ){
										MbMacErr(pCtx,pOut,aMbMacHint[7 * i + 1 + j]);
									}
								}else{
									*piState = (int)(((sxu32)i << 24) | ((sxu32)index << 16) | (w & 0xFFFF));
								}
								return;
							}
							w2 = *in++;
							len--;
							if( w2 != aMbMacHint[7 * i + 1 + index] ){
								for( j = 1 ; j < index ; j++ ){
									MbMacErr(pCtx,pOut,aMbMacHint[7 * i + 1 + j]);
								}
								MbMacErr(pCtx,pOut,w2);
								goto next;
							}
							index++;
						}
						MbMacPut(pOut,aMbMacHint[7 * i],1);
						goto next;
					}
				}
				in--;
				len++;
				MbMacErr(pCtx,pOut,w);
				continue;
			}
		}
		s = w == MB_BAD_CODE ? -1 : MbMacOne(w);
		if( s < 0 ){
			MbMacErr(pCtx,pOut,w);
		}else{
			MbMacPut(pOut,s,0);
		}
next: ;
	}
}
static void MbMacWrite(ph7_context *pCtx,SyBlob *pOut,const sxu32 *aCp,sxu32 n)
{
	int iState = 0;
	MbMacEncode(pCtx,pOut,aCp,n,1,&iState);
}
/*
 * php's SJIS-Mobile writers: a digit or '#' waits for U+20E3 (its keycap cell),
 * a KDDI/SOFTBANK regional indicator C..U for one B..U (a flag cell, else an
 * error for the first). An error marker -- the substitute, or long mode's
 * U+XXXX -- is written back through the writer itself with the error mode
 * off, as php's mb_illegal_output() does, and not at the end of the text: a
 * marker ending in a digit leaves that digit waiting, which the next chunk
 * writes first and the end of the text drops. php converts 128 characters at a
 * time (MbMobWrite).
 */
struct mb_mob_out {
	ph7_context *pCtx;   /* 0: the MIME words' fixed '?' */
	SyBlob *pOut;
	int iEnc;
	int iMode;           /* MB_SUBST_* */
	sxu32 iRepl;
};
static void MbMobPut(SyBlob *pOut,int s)
{
	unsigned char z[2];
	if( s <= 0xFF ){
		z[0] = (unsigned char)s;
		SyBlobAppend(pOut,z,1);
		return;
	}
	z[0] = (unsigned char)(s >> 8);
	z[1] = (unsigned char)(s & 0xFF);
	SyBlobAppend(pOut,z,2);
}
static void MbMobErr(mb_mob_out *o,sxu32 cp,int *piState)
{
	sxu32 a[16];
	int n = 0,iMode = o->iMode;
	sxu32 iRepl = o->iRepl;
	if( o->pCtx ){
		o->pCtx->pVm->nMbIllegalChars++;
	}
	if( cp == MB_BAD_CODE ){
		if( iMode != MB_SUBST_NONE ){
			a[n++] = iRepl;
		}
	}else if( iMode == MB_SUBST_CHAR ){
		a[n++] = iRepl;
	}else if( iMode == MB_SUBST_LONG || iMode == MB_SUBST_ENTITY ){
		char zBuf[24];
		int k,nb = (int)SyBufferFormat(zBuf,sizeof(zBuf),iMode == MB_SUBST_LONG ? "U+%X" : "&#x%X;",(unsigned int)cp);
		for( k = 0 ; k < nb && n < 16 ; k++ ){
			a[n++] = (unsigned char)zBuf[k];
		}
	}
	if( iMode == MB_SUBST_CHAR && iRepl != '?' ){
		o->iRepl = '?';
	}else{
		o->iMode = MB_SUBST_NONE;
	}
	MbMobEncode(o,a,(sxu32)n,0,piState);
	o->iMode = iMode;
	o->iRepl = iRepl;
}
static void MbMobEncode(mb_mob_out *o,const sxu32 *in,sxu32 len,int bEnd,int *piState)
{
	const sxu16 *aKey = o->iEnc == MB_ENC_SJISDOCOMO ? aMbMobKeyDocomo : o->iEnc == MB_ENC_SJISKDDI ? aMbMobKeyKddi : aMbMobKeySb;
	const sxu32 *aFlag = o->iEnc == MB_ENC_SJISKDDI ? aMbMobFlagKddi : aMbMobFlagSb;
	int nFlag = o->iEnc == MB_ENC_SJISKDDI ? PH7_MB_MOB_NFLAG_KDDI : PH7_MB_MOB_NFLAG_SB;
	sxu32 w,w2;
	int s,k;
	if( MbEncIsU8m(o->iEnc) ){
		/* no wait across calls: the look-ahead is the chunk's own */
		const sxu16 *aKey8 = o->iEnc == MB_ENC_U8MDOCOMO ? aMbU8mKeyDocomo : o->iEnc == MB_ENC_U8MKDDIA ? aMbU8mKeyKddiA : o->iEnc == MB_ENC_U8MKDDIB ? aMbU8mKeyKddiB : aMbU8mKeySb;
		const sxu32 *aFlag8 = o->iEnc == MB_ENC_U8MKDDIA ? aMbU8mFlagKddiA : o->iEnc == MB_ENC_U8MKDDIB ? aMbU8mFlagKddiB : aMbU8mFlagSb;
		unsigned char z[4];
		SXUNUSED(bEnd);
		while( len-- ){
			sxu32 v;
			w = *in++;
			if( w >= 0x110000 ){
				MbMobErr(o,w,piState);
				continue;
			}
			if( (w == '#' || (w >= '0' && w <= '9')) && len ){
				w2 = *in++;
				len--;
				if( w2 == 0x20E3 ){
					SyBlobAppend(o->pOut,z,MbUtf8Encode(aKey8[w == '#' ? 0 : w - '0' + 1],z));
					continue;
				}
				in--;
				len++;
				SyBlobAppend(o->pOut,z,MbUtf8Encode(w,z));
				continue;
			}
			if( o->iEnc != MB_ENC_U8MDOCOMO && w >= 0x1F1A5 + 'C' && w <= 0x1F1A5 + 'U' ){
				if( len ){
					w2 = *in++;
					len--;
					if( w2 >= 0x1F1A5 + 'B' && w2 <= 0x1F1A5 + 'U' ){
						for( k = 0 ; k < 10 ; k++ ){
							if( aFlag8[3 * k] == w && aFlag8[3 * k + 1] == w2 ){
								break;
							}
						}
						if( k < 10 ){
							SyBlobAppend(o->pOut,z,MbUtf8Encode(aFlag8[3 * k + 2],z));
							continue;
						}
					}
					in--;
					len++;
				}
				MbMobErr(o,w,piState);
				continue;
			}
			v = MbU8mOne(o->iEnc,w);
			SyBlobAppend(o->pOut,z,MbUtf8Encode(v,z));
		}
		return;
	}
	if( *piState ){
		w = (sxu32)*piState;
		*piState = 0;
		goto reprocess;
	}
	while( len-- ){
		w = *in++;
reprocess:
		if( w == '#' || (w >= '0' && w <= '9') ){
			if( len == 0 ){
				if( !bEnd ){
					*piState = (int)w;
					return;
				}
				MbMobPut(o->pOut,(int)w);
				continue;
			}
			w2 = *in++;
			len--;
			if( w2 == 0x20E3 ){
				MbMobPut(o->pOut,aKey[w == '#' ? 0 : w - '0' + 1]);
				continue;
			}
			in--;
			len++;
			MbMobPut(o->pOut,(int)w);
			continue;
		}
		if( o->iEnc != MB_ENC_SJISDOCOMO && w >= 0x1F1A5 + 'C' && w <= 0x1F1A5 + 'U' ){
			if( len == 0 ){
				if( bEnd ){
					MbMobErr(o,w,piState);
				}else{
					*piState = (int)w;
				}
				return;
			}
			w2 = *in++;
			len--;
			if( w2 >= 0x1F1A5 + 'B' && w2 <= 0x1F1A5 + 'U' ){
				for( k = 0 ; k < nFlag ; k++ ){
					if( aFlag[3 * k] == w && aFlag[3 * k + 1] == w2 ){
						break;
					}
				}
				if( k < nFlag ){
					MbMobPut(o->pOut,(int)aFlag[3 * k + 2]);
					continue;
				}
			}
			in--;
			len++;
			MbMobErr(o,w,piState);
			continue;
		}
		s = MbMobOne(o->iEnc,w);
		if( s < 0 ){
			MbMobErr(o,w,piState);
		}else{
			MbMobPut(o->pOut,s);
		}
	}
}
static void MbMobWrite(ph7_context *pCtx,SyBlob *pOut,const sxu32 *aCp,sxu32 n,int iEnc)
{
	mb_mob_out o;
	int iState = 0;
	sxu32 i = 0;
	o.pCtx = pCtx;
	o.pOut = pOut;
	o.iEnc = iEnc;
	o.iMode = pCtx->pVm->iMbSubstMode;
	o.iRepl = (sxu32)pCtx->pVm->iMbSubstitute;
	while( i < n ){
		sxu32 k = n - i > 128 ? 128 : n - i;
		MbMobEncode(&o,&aCp[i],k,i + k >= n,&iState);
		i += k;
	}
}
/* Characters into JIS X 0213: a base and the mark after it go into their pair
 * cell; anything else as a conversion writes it. */
typedef struct mb_code_sink mb_code_sink;
struct mb_code_sink { SySet *pSet; };
static void MbCodeCollect(void *pArg,sxu32 cp)
{
	SySetPut(((mb_code_sink *)pArg)->pSet,(const void *)&cp);
}
/* ISO-2022-JP-MOBILE#KDDI's code points as UCS-4, a keycap or flag pair as
 * its tagged cell -- glued only inside php's 128-character chunk. */
static void MbKjWrite(ph7_context *pCtx,SyBlob *pOut,const sxu32 *aCp,sxu32 n)
{
	sxu32 i,c0;
	for( c0 = 0 ; c0 < n ; c0 += 128 ){
		sxu32 nEnd = n - c0 > 128 ? c0 + 128 : n;
		for( i = c0 ; i < nEnd ; i++ ){
			sxu32 v = MbKjGlue(aCp,i,nEnd);
			if( v ){
				unsigned char z[4];
				v |= MB_J4_CELL;
				z[0] = (unsigned char)(v >> 24); z[1] = (unsigned char)(v >> 16);
				z[2] = (unsigned char)(v >> 8); z[3] = (unsigned char)v;
				SyBlobAppend(pOut,z,4);
				i++;
				continue;
			}
			MbConvertOne(pCtx,pOut,aCp[i],MB_ENC_ISO2022JPKDDI);
		}
	}
}
static void MbJ2004Write(ph7_context *pCtx,SyBlob *pOut,const sxu32 *aCp,sxu32 n,int idTo)
{
	sxu32 i;
	for( i = 0 ; i < n ; i++ ){
		if( i + 1 < n && aCp[i] != MB_BAD_CODE ){
			int L = MbJ2004Pair(aCp[i],aCp[i + 1]);
			if( L >= 0 ){
				unsigned char z[4];
				if( idTo == MB_ENC_ISO2022JP2004 ){
					sxu32 w = MB_J4_CELL | (sxu32)L;
					z[0] = (unsigned char)(w >> 24); z[1] = (unsigned char)(w >> 16);
					z[2] = (unsigned char)(w >> 8); z[3] = (unsigned char)w;
					SyBlobAppend(pOut,z,4);
				}else{
					SyBlobAppend(pOut,z,(sxu32)MbJ2004Bytes(L,idTo,z));
				}
				i++;
				continue;
			}
		}
		MbConvertOne(pCtx,pOut,aCp[i],idTo);
	}
}
#endif
static void MbConvertBuffer(ph7_context *pCtx,SyBlob *pOut,const char *zIn,sxu32 nByte,
	int idFrom,int idTo)
{
	const unsigned char *z = (const unsigned char *)zIn;
	sxu32 i = 0,nLen,cp;
#ifdef PH7_ENABLE_JIS
	if( MbEncIsCell(idTo) || idTo == MB_ENC_ISO2022JP2004 || idTo == MB_ENC_ISO2022JPKDDI ){
		/* decoded whole first, for the pairs */
		SySet sCp;
		mb_code_sink sSink;
		SySetInit(&sCp,&pCtx->pVm->sAllocator,sizeof(sxu32));
		sSink.pSet = &sCp;
		if( MbEncIsStateful(idFrom) || MbEncIsCell(idFrom) ){
			MbStatefulDecode(z,nByte,idFrom,MbCodeCollect,&sSink);
		}else{
			i = MbBomStart(z,nByte,&idFrom);
			while( i < nByte ){
				cp = MbNextCode(&z[i],nByte - i,idFrom,&nLen);
				i += nLen;
				MbCodeCollect(&sSink,cp);
			}
		}
		if( idTo == MB_ENC_ISO2022JP2004 || idTo == MB_ENC_ISO2022JPKDDI ){
			/* its code points (a pair as its cell), then through the shifts */
			mb_jis_out sOut;
			SyBlob sW;
			const unsigned char *w;
			SyBlobInit(&sW,&pCtx->pVm->sAllocator);
			if( idTo == MB_ENC_ISO2022JPKDDI ){
				MbKjWrite(pCtx,&sW,(const sxu32 *)SySetBasePtr(&sCp),SySetUsed(&sCp));
			}else{
				MbJ2004Write(pCtx,&sW,(const sxu32 *)SySetBasePtr(&sCp),SySetUsed(&sCp),idTo);
			}
			sOut.pOut = pOut;
			sOut.iEnc = idTo;
			sOut.iState = MB_JS_ASCII;
			w = (const unsigned char *)SyBlobData(&sW);
			for( i = 0 ; i + 4 <= SyBlobLength(&sW) ; i += 4 ){
				MbJis2022Put(&sOut,(sxu32)w[i] << 24 | (sxu32)w[i+1] << 16 | (sxu32)w[i+2] << 8 | w[i+3]);
			}
			MbJis2022Close(&sOut);
			SyBlobRelease(&sW);
		}else if( idTo == MB_ENC_SJISMAC ){
			MbMacWrite(pCtx,pOut,(const sxu32 *)SySetBasePtr(&sCp),SySetUsed(&sCp));
		}else if( MbEncIsMob(idTo) ){
			MbMobWrite(pCtx,pOut,(const sxu32 *)SySetBasePtr(&sCp),SySetUsed(&sCp),idTo);
		}else{
			MbJ2004Write(pCtx,pOut,(const sxu32 *)SySetBasePtr(&sCp),SySetUsed(&sCp),idTo);
		}
		SySetRelease(&sCp);
		return;
	}
#endif
	if( MbEncIsShifted(idTo) ){
		/* the code points the target holds, substitutes decided by it, then
		 * written through the shifts */
		mb_jis_out sOut;
		SyBlob sW;
		const unsigned char *w;
		SyBlobInit(&sW,&pCtx->pVm->sAllocator);
		MbConvertCodes(pCtx,&sW,zIn,nByte,idFrom,idTo);
		sOut.pOut = pOut;
		sOut.iEnc = idTo;
		sOut.iState = MB_JS_ASCII;
		if( SyBlobLength(&sW) == 0 && nByte > 0 && MbStrlen(zIn,nByte,idFrom) > 0 ){
			MbShiftedBegin(&sOut);   /* every character dropped: php's header still */
		}
		if( idTo == MB_ENC_CP50220 ){
			MbCp50220Fold(&sW);
		}
		w = (const unsigned char *)SyBlobData(&sW);
		for( i = 0 ; i + 4 <= SyBlobLength(&sW) ; i += 4 ){
			MbJis2022Put(&sOut,(sxu32)w[i] << 24 | (sxu32)w[i+1] << 16 | (sxu32)w[i+2] << 8 | w[i+3]);
		}
		MbJis2022Close(&sOut);
		SyBlobRelease(&sW);
		return;
	}
	MbConvertCodes(pCtx,pOut,zIn,nByte,idFrom,idTo);
	SXUNUSED(z); SXUNUSED(nLen); SXUNUSED(cp);
}
/* MbConvertBuffer() but for a stateful target's second step: idTo's bytes, or
 * for ISO-2022-JP its code points. */
static void MbConvertCodes(ph7_context *pCtx,SyBlob *pOut,const char *zIn,sxu32 nByte,
	int idFrom,int idTo)
{
	const unsigned char *z = (const unsigned char *)zIn;
	sxu32 i = 0,nLen,cp;
	if( MbEncIsUtf7(idTo) ){
		/* through UCS-4, which holds every substitute, then written as runs */
		mb_utf7_out sOut;
		SyBlob sW;
		const unsigned char *w;
		SyBlobInit(&sW,&pCtx->pVm->sAllocator);
		MbConvertBuffer(pCtx,&sW,zIn,nByte,idFrom,MB_ENC_UCS4BE);
		SyZero(&sOut,sizeof(sOut));
		sOut.pOut = pOut;
		sOut.bImap = idTo == MB_ENC_UTF7IMAP;
		w = (const unsigned char *)SyBlobData(&sW);
		for( i = 0 ; i + 4 <= SyBlobLength(&sW) ; i += 4 ){
			MbUtf7Put(&sOut,(sxu32)w[i] << 24 | (sxu32)w[i+1] << 16 | (sxu32)w[i+2] << 8 | w[i+3]);
		}
		MbUtf7Close(&sOut,-1);
		SyBlobRelease(&sW);
		return;
	}
	if( MbEncIsStateful(idFrom) || MbEncIsCell(idFrom) ){
		mb_conv_sink sSink;
		sSink.pCtx = pCtx;
		sSink.pOut = pOut;
		sSink.idTo = idTo;
		MbStatefulDecode(z,nByte,idFrom,MbConvertSink,&sSink);
		return;
	}
	i = MbBomStart(z,nByte,&idFrom);   /* the plain names' byte-order mark */
	while( i < nByte ){
		cp = MbNextCode(&z[i],nByte - i,idFrom,&nLen);
		i += nLen;
		MbConvertOne(pCtx,pOut,cp,idTo);
	}
}
/* The pivot's text: UTF-8, an error character the one byte UTF-8 never has. */
static void MbPivotSink(void *pArg,sxu32 cp)
{
	unsigned char zEnc[4];
	if( cp == MB_BAD_CODE ){
		zEnc[0] = 0xFF;
		SyBlobAppend((SyBlob *)pArg,zEnc,1);
		return;
	}
	SyBlobAppend((SyBlob *)pArg,zEnc,MbUtf8Encode(cp,zEnc));
}
/* A UTF-7 result written back from the UTF-8 the pivot answered in. */
static void MbPivotBack(ph7_context *pCtx,ph7_value *pVal,int iEnc)
{
	SyBlob sOut;
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	MbConvertBuffer(pCtx,&sOut,(const char *)SyBlobData(&pVal->sBlob),SyBlobLength(&pVal->sBlob),MB_ENC_UTF8,iEnc);
	ph7_value_string(pVal,"",0);
	ph7_value_reset_string_cursor(pVal);
	ph7_value_string(pVal,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
}
/*
 * Every mb function but the converters, the check and the length reaches UTF-7
 * through UTF-8: its text arguments decoded (an error character the byte 0xFF,
 * which UTF-8 takes for one), the call run under UTF-8 with the encoding argument
 * withdrawn and UTF-8 the internal encoding for its duration, and a text answer
 * written back. A character index means the same thing on both sides. bKeep is
 * for the calls php hands the ORIGINAL string back from when they change
 * nothing (a trim with nothing to trim, a pad with nothing to add).
 */
static int MbUtf7Pivot(ph7_context *pCtx,int nArg,ph7_value **apArg,int iEncArg,int iEnc,
	ProchHostFunction xSelf,int bKeep)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_value **apNew,*pRet;
	SyBlob sFirst;
	int i,rc,iSaved = pVm->iMbEncoding;
	apNew = (ph7_value **)ph7_context_alloc_chunk(pCtx,(unsigned int)(sizeof(ph7_value *) * (nArg > 0 ? nArg : 1)),FALSE,TRUE);
	if( apNew == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	SyBlobInit(&sFirst,&pVm->sAllocator);
	for( i = 0 ; i < nArg ; i++ ){
		if( i == iEncArg ){
			apNew[i] = ph7_context_new_scalar(pCtx);   /* null: the internal encoding */
		}else if( apArg[i]->iFlags & MEMOBJ_STRING ){
			SyBlob sU8;
			SyBlobInit(&sU8,&pVm->sAllocator);
			MbStatefulDecode((const unsigned char *)SyBlobData(&apArg[i]->sBlob),SyBlobLength(&apArg[i]->sBlob),
				iEnc,MbPivotSink,&sU8);
			apNew[i] = ph7_context_new_scalar(pCtx);
			if( apNew[i] ){
				ph7_value_string(apNew[i],(const char *)SyBlobData(&sU8),(int)SyBlobLength(&sU8));
			}
			if( i == 0 ){
				SyBlobAppend(&sFirst,SyBlobData(&sU8),SyBlobLength(&sU8));
			}
			SyBlobRelease(&sU8);
		}else{
			apNew[i] = apArg[i];
		}
		if( apNew[i] == 0 ){
			SyBlobRelease(&sFirst);
			return PH7_ContextMemoryError(pCtx);
		}
	}
	pVm->iMbEncoding = 0;   /* UTF-8 */
	rc = xSelf(pCtx,nArg,apNew);
	pVm->iMbEncoding = iSaved;
	pRet = pCtx->pRet;
	if( pRet->iFlags & MEMOBJ_STRING ){
		if( bKeep && nArg > 0 && SyBlobLength(&pRet->sBlob) == SyBlobLength(&sFirst)
		 && SyMemcmp(SyBlobData(&pRet->sBlob),SyBlobData(&sFirst),SyBlobLength(&sFirst)) == 0 ){
			ph7_result_value(pCtx,apArg[0]);   /* nothing changed: the string as given */
		}else{
			MbPivotBack(pCtx,pRet,iEnc);
		}
	}else if( pRet->iFlags & MEMOBJ_HASHMAP ){
		ph7_hashmap *pMap = (ph7_hashmap *)pRet->x.pOther;
		ph7_hashmap_node *pEntry = PH7_HashmapFirst(pMap);
		sxu32 n;
		for( n = 0 ; n < pMap->nEntry ; n++ ){
			ph7_value *pData = HashmapExtractNodeValue(pEntry);
			if( pData && (pData->iFlags & MEMOBJ_STRING) ){
				MbPivotBack(pCtx,pData,iEnc);
			}
			pEntry = pEntry->pPrev;
		}
	}
	SyBlobRelease(&sFirst);
	return rc;
}
/*
 * The conversion of one mb_convert_encoding() call. php detects PER STRING: a
 * list names candidates, and each string -- an array's values and its string
 * KEYS too, at every depth -- is detected on its own. One that cannot be (only
 * under mbstring.strict_detection) is "Unable to detect character encoding":
 * the string answer is false, and an array drops that element.
 */
typedef struct mb_ce_walk mb_ce_walk;
struct mb_ce_walk {
	ph7_context *pCtx;
	mb_enclist *pList;   /* the candidates; one of them is a given name */
	int idFixed;         /* no list at all: the internal encoding's MB_ENC_* id */
	int idTo;
	int bStrict;         /* mbstring.strict_detection */
	const void *apPath[MB_CE_DEPTH]; /* the arrays the walk is inside */
	int nPath;
};
/* The source encoding of one string, or -1 when it cannot be detected. */
static int MbConvertSource(mb_ce_walk *p,const char *zIn,int nByte)
{
	mb_detect_state sDet;
	int i;
	if( p->idFixed >= 0 ){
		return p->idFixed;
	}
	if( p->pList->nEnc == 1 ){
		/* ONE name is not a detection: php decodes with exactly that encoding,
		 * which is the only way `8bit` -- a name detection never selects -- can
		 * be a source at all (`mb_convert_encoding($s,'UTF-8','8bit')`). */
		return MbDetectIdToConvId(p->pList->aEnc[0]);
	}
	SyZero(&sDet,sizeof(sDet));
	MbDetectInit(&sDet,p->pCtx,zIn,nByte);
	for( i = 0 ; i < p->pList->nEnc ; i++ ){
		MbDetectConsider(&sDet,p->pList->aEnc[i]);
	}
	if( p->bStrict && sDet.iBestEnc >= 0 && sDet.iBestErr > 0 ){
		ph7_context_throw_error_format(p->pCtx,PH7_CTX_WARNING,"Unable to detect character encoding");
		return -1;
	}
	/* A list this detector cannot answer from (UCS-2 alone) leaves the internal
	 * encoding standing, as having no list does. */
	return sDet.iBestEnc < 0
		? aMbEncName[p->pCtx->pVm->iMbEncoding].iEnc
		: MbDetectIdToConvId(sDet.iBestEnc);
}
/* One string converted, as a fresh context value; 0 when it cannot be. */
static ph7_value * MbConvertString(mb_ce_walk *p,const char *zIn,int nByte)
{
	ph7_value *pVal;
	SyBlob sOut;
	int idFrom = MbConvertSource(p,zIn,nByte);
	if( idFrom < 0 ){
		return 0;
	}
	pVal = ph7_context_new_scalar(p->pCtx);
	if( pVal == 0 ){
		return 0;
	}
	SyBlobInit(&sOut,&p->pCtx->pVm->sAllocator);
	MbConvertBuffer(p->pCtx,&sOut,zIn,(sxu32)nByte,idFrom,p->idTo);
	ph7_value_string(pVal,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
	return pVal;
}
/*
 * An array's converted copy, as php_mb_convert_encoding_recursive builds it: an
 * element whose key or value cannot be detected is dropped; null, booleans and
 * numbers are copied; an object (and anything else) is "Object is not
 * supported" and dropped; a reference is read through, so the copy holds plain
 * values. An array met inside itself is "Cannot convert recursively referenced
 * values" and comes back empty -- this engine recursed until the stack ran out.
 */
static ph7_value * MbConvertArray(mb_ce_walk *p,ph7_value *pIn)
{
	ph7_hashmap *pMap = (ph7_hashmap *)pIn->x.pOther;
	ph7_hashmap_node *pEntry = PH7_HashmapFirst(pMap),*pNext = 0;
	ph7_value *pArr = ph7_context_new_array(p->pCtx);
	ph7_value sKey;
	sxu32 n;
	int i;
	if( pArr == 0 ){
		return 0;
	}
	for( i = 0 ; i < p->nPath ; i++ ){
		if( p->apPath[i] == pMap ){
			break;
		}
	}
	if( i < p->nPath || p->nPath >= MB_CE_DEPTH ){
		ph7_context_throw_error_format(p->pCtx,PH7_CTX_WARNING,"Cannot convert recursively referenced values");
		return pArr;
	}
	p->apPath[p->nPath++] = pMap;
	PH7_MemObjInit(p->pCtx->pVm,&sKey);
	for( n = 0 ; n < pMap->nEntry ; n++, pEntry = pNext ){
		ph7_value *pData = HashmapExtractNodeValue(pEntry);
		ph7_value *pConv = 0,*pKeyConv = 0;
		ph7_hashmap_node *pDup = 0;
		pNext = pEntry->pPrev; /* forward walk (reverse link) */
		if( pData == 0 ){
			continue;
		}
		PH7_HashmapExtractNodeKey(pEntry,&sKey);
		if( sKey.iFlags & MEMOBJ_STRING ){
			pKeyConv = MbConvertString(p,(const char *)SyBlobData(&sKey.sBlob),(int)SyBlobLength(&sKey.sBlob));
			PH7_MemObjRelease(&sKey);
			if( pKeyConv == 0 ){
				continue;
			}
		}
		if( pData->iFlags & MEMOBJ_STRING ){
			pConv = MbConvertString(p,(const char *)SyBlobData(&pData->sBlob),(int)SyBlobLength(&pData->sBlob));
		}else if( pData->iFlags & MEMOBJ_HASHMAP ){
			pConv = MbConvertArray(p,pData);
		}else if( pData->iFlags & (MEMOBJ_NULL|MEMOBJ_BOOL|MEMOBJ_INT|MEMOBJ_REAL) ){
			pConv = ph7_context_new_scalar(p->pCtx);
			if( pConv ){
				PH7_MemObjLoad(pData,pConv);
			}
		}else{
			ph7_context_throw_error_format(p->pCtx,PH7_CTX_WARNING,"Object is not supported");
		}
		if( pConv ){
			/* php ADDS: two keys that convert to one keep the first */
			ph7_value *pK = pKeyConv ? pKeyConv : &sKey;
			if( PH7_HashmapLookup((ph7_hashmap *)pArr->x.pOther,pK,&pDup) != SXRET_OK ){
				ph7_array_add_elem(pArr,pK,pConv);
			}
			ph7_context_release_value(p->pCtx,pConv);
		}
		if( pKeyConv ){
			ph7_context_release_value(p->pCtx,pKeyConv);
		}else{
			PH7_MemObjRelease(&sKey);
		}
	}
	p->nPath--;
	return pArr;
}
static int PH7_builtin_mb_convert_encoding(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zTo;
	int nTo,idTo;
	mb_enclist sList;
	mb_ce_walk *pWalk;
	ph7_value *pResult;
	if( nArg < 2 ){
		/* the arity guard fires first; stay defensive */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zTo = ph7_value_to_string(apArg[1],&nTo);
	idTo = MbConvEncId(zTo,nTo);
	if( idTo < 0 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"mb_convert_encoding(): Argument #2 ($to_encoding) must be a valid encoding, \"%.*s\" given",
			nTo,zTo);
	}
	MbEncListInit(&sList,pCtx,"mb_convert_encoding",3,"from_encoding");
	pWalk = (mb_ce_walk *)SyMemBackendAlloc(&pCtx->pVm->sAllocator,sizeof(mb_ce_walk));
	if( pWalk == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	SyZero(pWalk,sizeof(mb_ce_walk));
	pWalk->pCtx = pCtx;
	pWalk->pList = &sList;
	pWalk->idTo = idTo;
	pWalk->idFixed = -1;
	pWalk->bStrict = PH7_VmIniGetBool(pCtx->pVm,"mbstring.strict_detection",0);
	if( nArg > 2 && !ph7_value_is_null(apArg[2]) ){
		/* php's $from_encoding is a LIST -- an array, a comma string or `auto` --
		 * and what it names is DETECTED over the input, not taken as given. Only a
		 * single name was read here, so `auto` and every real list were refused;
		 * egulias/email-validator asks for exactly `auto`, which put an unhandled
		 * ValueError through every email validation in the ecosystem. */
		if( MbEncListBuild(&sList,apArg[2]) == SXERR_ABORT ){
			SyMemBackendFree(&pCtx->pVm->sAllocator,pWalk);
			return sList.rc;
		}
		if( sList.nEnc > 1 ){
			/* php takes the byte "encodings" (8bit, binary) out of a LIST before it
			 * detects, and a list that named nothing else names nothing at all. */
			int i,j = 0;
			for( i = 0 ; i < sList.nEnc ; i++ ){
				if( !MbDetectIsNever(sList.aEnc[i]) ){
					sList.aEnc[j++] = sList.aEnc[i];
				}
			}
			sList.nEnc = j;
			if( j == 0 ){
				SyMemBackendFree(&pCtx->pVm->sAllocator,pWalk);
				return PH7_VmThrowException(pCtx,"ValueError",
					"mb_convert_encoding(): Argument #3 ($from_encoding) must specify at least one encoding");
			}
		}
	}else{
		/* php falls back to the internal encoding, which is a setting now */
		pWalk->idFixed = aMbEncName[pCtx->pVm->iMbEncoding].iEnc;
	}
	if( ph7_value_is_array(apArg[0]) ){
		pResult = MbConvertArray(pWalk,apArg[0]);
	}else{
		const char *zIn;
		int nByte;
		zIn = ph7_value_to_string(apArg[0],&nByte);
		pResult = MbConvertString(pWalk,zIn,nByte);
	}
	SyMemBackendFree(&pCtx->pVm->sAllocator,pWalk);
	if( pResult == 0 ){
		ph7_result_bool(pCtx,0);   /* a string whose encoding could not be detected */
		return PH7_OK;
	}
	ph7_result_value(pCtx,pResult);
	return PH7_OK;
}
/*
 * string mb_decode_mimeheader(string $string)
 *
 * RFC 2047 header decoding as php's mbstring does it: each `=?charset?B|Q?…?=`
 * encoded word in a charset this engine knows is decoded into the internal
 * encoding; a run of whitespace AFTER a decoded word is dropped when another
 * encoded word follows and is one space otherwise; a CR/LF run (a folded line)
 * becomes one space, except at the very end. Everything else is ASCII text. A
 * byte the source cannot read and a character the internal encoding cannot
 * hold are a plain '?', whatever mb_substitute_character() says, and none of
 * it counts toward mb_get_info('illegal_chars').
 */
static int MbMimeB64(int c)
{
	if( c >= 'A' && c <= 'Z' ){ return c - 'A'; }
	if( c >= 'a' && c <= 'z' ){ return c - 'a' + 26; }
	if( c >= '0' && c <= '9' ){ return c - '0' + 52; }
	if( c == '+' ){ return 62; }
	if( c == '/' ){ return 63; }
	return -1;
}
static int MbMimeHex(int c)
{
	if( c >= '0' && c <= '9' ){ return c - '0'; }
	if( c >= 'A' && c <= 'F' ){ return c - 'A' + 10; }
	if( c >= 'a' && c <= 'f' ){ return c - 'a' + 10; }
	return -1;
}
/* Bytes of idFrom appended to pOut in idTo, with php's fixed '?' for errors. */
typedef struct mb_mime_out mb_mime_out;
struct mb_mime_out {   /* one decoded word's characters into the output charset */
	SyBlob *pOut;
	int idTo;
	mb_jis_out sJis;   /* ...through the shifts, when that is ISO-2022-JP */
};
static void MbMimeOutSink(void *pArg,sxu32 cp)
{
	mb_mime_out *p = (mb_mime_out *)pArg;
#ifdef PH7_ENABLE_JIS
	if( MbEncIsMob(p->idTo) ){
		mb_mob_out o;
		int st = p->sJis.iState == MB_JS_ASCII ? 0 : p->sJis.iState;
		o.pCtx = 0; o.pOut = p->pOut; o.iEnc = p->idTo; o.iMode = MB_SUBST_CHAR; o.iRepl = '?';
		MbMobEncode(&o,&cp,1,0,&st);
		p->sJis.iState = st ? st : MB_JS_ASCII;
		return;
	}
	if( p->idTo == MB_ENC_SJISMAC ){
		/* php's writer and its wait, kept in the shift state's slot */
		int st = p->sJis.iState == MB_JS_ASCII ? 0 : p->sJis.iState;
		MbMacEncode(0,p->pOut,&cp,1,0,&st);
		p->sJis.iState = st ? st : MB_JS_ASCII;
		return;
	}
	if( p->idTo == MB_ENC_ISO2022JP2004 ){
		/* a base waits in the writer's state for the mark that may follow */
		sxu32 h = (sxu32)p->sJis.iState >> 8;
		if( h ){
			int L = MbJ2004Pair(h,cp);
			p->sJis.iState &= 0xFF;
			if( L >= 0 ){
				MbJis2022Put(&p->sJis,MB_J4_CELL | (sxu32)L);
				return;
			}
			MbJis2022Put(&p->sJis,h);
		}
		if( cp != MB_BAD_CODE && MbJ2004IsBase(cp) ){
			p->sJis.iState |= (int)(cp << 8);
			return;
		}
	}
#endif
	if( cp == MB_BAD_CODE || !MbEncHolds(p->idTo,cp) ){
		cp = '?';
	}
	if( MbEncIsShifted(p->idTo) ){
		MbJis2022Put(&p->sJis,cp);
	}else{
		MbEncodeRaw(p->pOut,cp,p->idTo);
	}
}
static void MbMimeAppend(SyBlob *pOut,const unsigned char *z,sxu32 n,int idFrom,int idTo)
{
	sxu32 i = 0,nLen,cp;
	mb_mime_out sOut;
	sOut.pOut = pOut;
	sOut.idTo = idTo;
	sOut.sJis.pOut = pOut;
	sOut.sJis.iEnc = idTo;
	sOut.sJis.iState = MB_JS_ASCII;
#ifdef PH7_ENABLE_JIS
	if( MbEncIsU8m(idTo) || idTo == MB_ENC_ISO2022JPKDDI ){
		/* the word's characters whole: the writer looks ahead within them */
		SySet sCp;
		mb_code_sink sSink;
		mb_mob_out o;
		int st = 0;
		SySetInit(&sCp,pOut->pAllocator,sizeof(sxu32));
		sSink.pSet = &sCp;
		if( MbEncIsStateful(idFrom) || MbEncIsCell(idFrom) ){
			MbStatefulDecode(z,n,idFrom,MbCodeCollect,&sSink);
		}else{
			i = MbBomStart(z,n,&idFrom);
			while( i < n ){
				cp = MbNextCode(&z[i],n - i,idFrom,&nLen);
				i += nLen;
				MbCodeCollect(&sSink,cp);
			}
		}
		if( idTo == MB_ENC_ISO2022JPKDDI ){
			const sxu32 *aW = (const sxu32 *)SySetBasePtr(&sCp);
			sxu32 nW = SySetUsed(&sCp);
			for( i = 0 ; i < nW ; i++ ){
				sxu32 v = MbKjGlue(aW,i,nW);
				if( v ){
					MbJis2022Put(&sOut.sJis,MB_J4_CELL | v);
					i++;
					continue;
				}
				MbMimeOutSink(&sOut,aW[i]);
			}
			MbJis2022Close(&sOut.sJis);
			SySetRelease(&sCp);
			SXUNUSED(o); SXUNUSED(st);
			return;
		}
		o.pCtx = 0; o.pOut = pOut; o.iEnc = idTo; o.iMode = MB_SUBST_CHAR; o.iRepl = '?';
		MbMobEncode(&o,(const sxu32 *)SySetBasePtr(&sCp),SySetUsed(&sCp),1,&st);
		SySetRelease(&sCp);
		return;
	}
#endif
	if( MbEncIsStateful(idFrom) || MbEncIsCell(idFrom) ){
		/* a stateful charset is decoded whole, its shifts from ASCII */
		MbStatefulDecode(z,n,idFrom,MbMimeOutSink,&sOut);
	}else{
		i = MbBomStart(z,n,&idFrom);   /* the plain names' byte-order mark */
		while( i < n ){
			cp = MbNextCode(&z[i],n - i,idFrom,&nLen);
			i += nLen;
			MbMimeOutSink(&sOut,cp);
		}
	}
#ifdef PH7_ENABLE_JIS
	if( idTo == MB_ENC_SJISMAC ){
		int st = sOut.sJis.iState == MB_JS_ASCII ? 0 : sOut.sJis.iState;
		MbMacEncode(0,pOut,0,0,1,&st);
		return;
	}
	if( MbEncIsMob(idTo) ){
		mb_mob_out o;
		int st = sOut.sJis.iState == MB_JS_ASCII ? 0 : sOut.sJis.iState;
		o.pCtx = 0; o.pOut = pOut; o.iEnc = idTo; o.iMode = MB_SUBST_CHAR; o.iRepl = '?';
		MbMobEncode(&o,0,0,1,&st);
		return;
	}
#endif
	MbJis2022Close(&sOut.sJis);
}
/*
 * One encoded word at p (which starts `=?`). Answers where decoding resumes, or
 * 0 when p is not a word this engine can decode -- an unknown charset, an
 * encoding other than B or Q -- and the caller reads it as plain text.
 */
static const unsigned char * MbMimeDecodeWord(ph7_vm *pVm,const unsigned char *p,const unsigned char *e,
	const unsigned char *zAll,int idTo,SyBlob *pOut)
{
	const unsigned char *zCharset,*zCharsetEnd,*zEnc,*q;
	SyBlob sBuf;
	int idFrom;
	if( e - p < 6 ){
		return 0;
	}
	p += 2;
	zCharset = p;
	zCharsetEnd = (const unsigned char *)memchr(zCharset,'?',(size_t)(e - zCharset));
	if( zCharsetEnd == 0 ){
		return 0;
	}
	zEnc = zCharsetEnd + 1;
	p = zEnc + 1;
	if( p >= e || *p++ != '?' ){
		return 0;
	}
	idFrom = MbConvEncId((const char *)zCharset,(int)(zCharsetEnd - zCharset));
	if( idFrom < 0 ){
		return 0;
	}
	for( q = p ; q + 1 < e ; q++ ){
		if( q[0] == '?' && q[1] == '=' ){
			break;
		}
	}
	if( q + 1 < e ){
		e = q;
	}else if( p < e && e[-1] == '?' ){
		e--;   /* php's legacy reading: an unterminated word ending in '?' */
	}
	SyBlobInit(&sBuf,&pVm->sAllocator);
	if( *zEnc == 'Q' || *zEnc == 'q' ){
		while( p < e ){
			unsigned char c = *p++;
			if( c == '_' ){
				c = ' ';
			}else if( c == '=' && e - p >= 2 ){
				unsigned char c2 = *p++, c3 = *p++;
				if( MbMimeHex(c2) >= 0 && MbMimeHex(c3) >= 0 ){
					c = (unsigned char)((MbMimeHex(c2) << 4) | MbMimeHex(c3));
				}else if( c2 == '\r' ){
					if( c3 != '\n' ){
						p--;
					}
					continue;   /* a soft line break */
				}else if( c2 == '\n' ){
					p--;
					continue;
				}
			}
			SyBlobAppend(&sBuf,&c,1);
		}
	}else if( *zEnc == 'B' || *zEnc == 'b' ){
		unsigned int nBits = 0,iCache = 0;
		unsigned char a[3];
		while( p < e ){
			unsigned char c = *p++;
			int v;
			if( c == '\r' || c == '\n' || c == ' ' || c == '\t' || c == '=' ){
				continue;
			}
			v = MbMimeB64(c);
			if( v < 0 ){
				SyBlobAppend(&sBuf,"?",1);
				continue;
			}
			nBits += 6;
			iCache = (iCache << 6) | (unsigned int)v;
			if( nBits == 24 ){
				a[0] = (unsigned char)(iCache >> 16); a[1] = (unsigned char)(iCache >> 8); a[2] = (unsigned char)iCache;
				SyBlobAppend(&sBuf,a,3);
				nBits = iCache = 0;
			}
		}
		if( nBits == 18 ){
			a[0] = (unsigned char)(iCache >> 10); a[1] = (unsigned char)(iCache >> 2);
			SyBlobAppend(&sBuf,a,2);
		}else if( nBits == 12 ){
			a[0] = (unsigned char)(iCache >> 4);
			SyBlobAppend(&sBuf,a,1);
		}
	}else{
		SyBlobRelease(&sBuf);
		return 0;
	}
	MbMimeAppend(pOut,(const unsigned char *)SyBlobData(&sBuf),SyBlobLength(&sBuf),idFrom,idTo);
	SyBlobRelease(&sBuf);
	/* past the `?=` -- or the input's end, where php's pointer overshoots it */
	return (e + 2 > zAll) ? zAll : e + 2;
}
static int PH7_builtin_mb_decode_mimeheader(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const unsigned char *p,*e;
	int nByte,idTo,bSpacePending = 0;
	SyBlob sOut;
	if( nArg < 1 ){
		return PH7_OK; /* the declared signature's count screen already spoke */
	}
	p = (const unsigned char *)ph7_value_to_string(apArg[0],&nByte);
	e = p + nByte;
	idTo = aMbEncName[pCtx->pVm->iMbEncoding].iEnc;
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	while( p < e ){
		unsigned char c = *p;
		if( c == '=' && p + 1 < e && p[1] == '?' && e - p >= 6 ){
			const unsigned char *zEnd = (const unsigned char *)memchr(p + 2,'?',(size_t)(e - p - 2));
			if( zEnd && e - zEnd >= 3 ){
				const unsigned char *zNext = MbMimeDecodeWord(pCtx->pVm,p,e,e,idTo,&sOut);
				if( zNext ){
					p = zNext;
					/* a whitespace run after a word is one space -- unless another
					 * encoded word follows it */
					if( p < e && (*p == '\n' || *p == '\r' || *p == '\t' || *p == ' ') ){
						do{
							p++;
						}while( p < e && (*p == '\n' || *p == '\r' || *p == '\t' || *p == ' ') );
						bSpacePending = 1;
					}else{
						bSpacePending = 0;
					}
					continue;
				}
			}
		}
		if( bSpacePending ){
			MbMimeAppend(&sOut,(const unsigned char *)" ",1,MB_ENC_ASCII,idTo);
			bSpacePending = 0;
		}
		if( c != '\n' && c != '\r' ){
			/* a run of plain text, read as ASCII */
			const unsigned char *zRun = p + 1;
			while( zRun < e && *zRun != '=' && *zRun != '\n' && *zRun != '\r' ){
				zRun++;
			}
			MbMimeAppend(&sOut,p,(sxu32)(zRun - p),MB_ENC_ASCII,idTo);
			p = zRun;
		}
		if( p < e && (*p == '\n' || *p == '\r') ){
			do{
				p++;
			}while( p < e && (*p == '\n' || *p == '\r' || *p == '\t' || *p == ' ') );
			if( p < e ){
				MbMimeAppend(&sOut,(const unsigned char *)" ",1,MB_ENC_ASCII,idTo);   /* not at the very end: php's legacy */
			}
		}
	}
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
	return PH7_OK;
}
/*
 * string|false mb_convert_variables(string $to_encoding, array|string $from_encoding,
 *                                   mixed &$var, mixed &...$vars)
 *
 * Converts every string it can reach from the variables -- inside arrays, and
 * inside objects' properties of any visibility -- and answers the encoding it
 * converted FROM. One name is taken as given. A list is detected over all the
 * strings at once (each one's counts summed), and `8bit` is a candidate here,
 * scored as ISO-8859-1 is, though mb_detect_encoding() drops it; with
 * mbstring.strict_detection on, a candidate any string is invalid in is out.
 *
 * php writes the way its walk reaches things: an array is separated and rebuilt,
 * so an element that was a REFERENCE to a string comes back a plain converted
 * value (the other holder keeps the old bytes), while an object is a handle and
 * is converted in place -- twice, if the walk meets it twice. A walk that meets
 * an array or object it is already inside answers "Cannot handle recursive
 * references" and false: before converting anything when it was detecting, and
 * after what it had already converted when one name was given.
 */
#define MB_CV_DEPTH 256
typedef struct mb_cv_walk mb_cv_walk;
struct mb_cv_walk {
	ph7_context *pCtx;
	int idFrom,idTo;               /* the conversion pass's two MB_ENC_* ids */
	mb_detect_state sSum;          /* the detection pass: every string's counts, summed */
	const void *apPath[MB_CV_DEPTH]; /* the arrays and objects the walk is inside */
	int nPath;
	int bCycle;                    /* the walk met one of them again */
};
/* Step into a container; 0 when the walk is already inside it (or too deep). */
static int MbCvEnter(mb_cv_walk *p,const void *pContainer)
{
	int i;
	for( i = 0 ; i < p->nPath ; i++ ){
		if( p->apPath[i] == pContainer ){
			p->bCycle = 1;
			return 0;
		}
	}
	if( p->nPath >= MB_CV_DEPTH ){
		p->bCycle = 1;
		return 0;
	}
	p->apPath[p->nPath++] = pContainer;
	return 1;
}
/* Does this property belong to what php's walk sees (its property table)? */
static int MbCvAttrWalked(VmClassAttr *pAttr)
{
	return PH7_ClassInstanceAttrPresented(pAttr)
		&& (pAttr->pAttr->iFlags & (PH7_CLASS_ATTR_NATIVE_SET|PH7_CLASS_ATTR_NATIVE_VIRTUAL
			|PH7_CLASS_ATTR_NATIVE_LAZY)) == 0;
}
/* The detection pass: fold every reachable string's counts into p->sSum. */
static void MbCvCount(mb_cv_walk *p,ph7_value *pIn)
{
	if( p->bCycle ){
		return;
	}
	if( pIn->iFlags & MEMOBJ_STRING ){
		mb_detect_state sOne;
		int i;
		SyZero(&sOne,sizeof(sOne));
		MbDetectInit(&sOne,p->pCtx,(const char *)SyBlobData(&pIn->sBlob),(int)SyBlobLength(&pIn->sBlob));
		for( i = 0 ; i < MB_DETECT_SLOTS ; i++ ){
			p->sSum.aErr[i] += sOne.aErr[i];
			p->sSum.aChar[i] += sOne.aChar[i];
		}
	}else if( pIn->iFlags & MEMOBJ_HASHMAP ){
		ph7_hashmap *pMap = (ph7_hashmap *)pIn->x.pOther;
		ph7_hashmap_node *pEntry = PH7_HashmapFirst(pMap);
		sxu32 n;
		if( !MbCvEnter(p,pMap) ){
			return;
		}
		for( n = 0 ; n < pMap->nEntry && !p->bCycle ; n++ ){
			ph7_value *pData = HashmapExtractNodeValue(pEntry);
			if( pData ){
				MbCvCount(p,pData);
			}
			pEntry = pEntry->pPrev; /* forward walk (reverse link) */
		}
		p->nPath--;
	}else if( pIn->iFlags & MEMOBJ_OBJ ){
		ph7_class_instance *pThis = (ph7_class_instance *)pIn->x.pOther;
		SyHashEntry *pEntry;
		if( !MbCvEnter(p,pThis) ){
			return;
		}
		SyHashResetLoopCursor(&pThis->hAttr);
		while( !p->bCycle && (pEntry = SyHashGetNextEntry(&pThis->hAttr)) != 0 ){
			VmClassAttr *pAttr = (VmClassAttr *)pEntry->pUserData;
			ph7_value *pVal;
			if( MbCvAttrWalked(pAttr) && (pVal = PH7_ClassInstanceExtractAttrValue(pThis,pAttr)) != 0 ){
				MbCvCount(p,pVal);
			}
		}
		p->nPath--;
	}
}
/*
 * The conversion pass. Answers the converted copy of a string or an array, or 0
 * for a value left where it is -- anything else, and an object, which is
 * converted in place. Once p->bCycle is set nothing more is converted; an array
 * being rebuilt copies the rest of its elements as they were, references
 * included, so the cycle php leaves in place is still there.
 */
static ph7_value * MbCvConvert(mb_cv_walk *p,ph7_value *pIn)
{
	if( p->bCycle ){
		return 0;
	}
	if( pIn->iFlags & MEMOBJ_STRING ){
		ph7_value *pVal = ph7_context_new_scalar(p->pCtx);
		SyBlob sOut;
		if( pVal == 0 ){
			return 0;
		}
		SyBlobInit(&sOut,&p->pCtx->pVm->sAllocator);
		MbConvertBuffer(p->pCtx,&sOut,(const char *)SyBlobData(&pIn->sBlob),SyBlobLength(&pIn->sBlob),
			p->idFrom,p->idTo);
		ph7_value_string(pVal,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
		SyBlobRelease(&sOut);
		return pVal;
	}
	if( pIn->iFlags & MEMOBJ_HASHMAP ){
		ph7_hashmap *pMap = (ph7_hashmap *)pIn->x.pOther;
		ph7_hashmap_node *pEntry = PH7_HashmapFirst(pMap);
		ph7_value *pArr;
		ph7_value sKey;
		sxu32 n;
		if( !MbCvEnter(p,pMap) ){
			return 0;
		}
		pArr = ph7_context_new_array(p->pCtx);
		if( pArr == 0 ){
			p->nPath--;
			return 0;
		}
		PH7_MemObjInit(p->pCtx->pVm,&sKey);
		for( n = 0 ; n < pMap->nEntry ; n++ ){
			ph7_value *pData = HashmapExtractNodeValue(pEntry);
			ph7_value *pConv = pData ? MbCvConvert(p,pData) : 0;
			if( pConv && (pData->iFlags & MEMOBJ_HASHMAP) && PH7_HashmapNodeIsRef(pEntry) ){
				/* an array reached through a reference is converted THROUGH it,
				 * for every holder to see; a string one is replaced (below) */
				PH7_MemObjStore(pConv,pData);
				ph7_context_release_value(p->pCtx,pConv);
				HashmapInsertNode((ph7_hashmap *)pArr->x.pOther,pEntry,1);
			}else if( pConv ){
				/* by value: an element that was a reference is one no longer */
				PH7_HashmapExtractNodeKey(pEntry,&sKey);
				ph7_array_add_elem(pArr,&sKey,pConv);
				PH7_MemObjRelease(&sKey);
				ph7_context_release_value(p->pCtx,pConv);
			}else{
				/* left as it was, a reference still one */
				HashmapInsertNode((ph7_hashmap *)pArr->x.pOther,pEntry,1);
			}
			pEntry = pEntry->pPrev; /* forward walk (reverse link) */
		}
		p->nPath--;
		return pArr;
	}
	if( pIn->iFlags & MEMOBJ_OBJ ){
		ph7_class_instance *pThis = (ph7_class_instance *)pIn->x.pOther;
		SyHashEntry *pEntry;
		if( !MbCvEnter(p,pThis) ){
			return 0;
		}
		SyHashResetLoopCursor(&pThis->hAttr);
		while( !p->bCycle && (pEntry = SyHashGetNextEntry(&pThis->hAttr)) != 0 ){
			VmClassAttr *pAttr = (VmClassAttr *)pEntry->pUserData;
			ph7_value *pVal,*pConv;
			if( !MbCvAttrWalked(pAttr) || (pVal = PH7_ClassInstanceExtractAttrValue(pThis,pAttr)) == 0 ){
				continue;
			}
			pConv = MbCvConvert(p,pVal);
			if( pConv ){
				if( (pAttr->iState & (VM_CLASS_ATTR_REFBOUND|VM_CLASS_ATTR_REFSRCPIN))
				 && (pVal->iFlags & MEMOBJ_STRING) ){
					/* php REPLACES a string property that is a reference -- the
					 * other holder keeps the bytes it had -- where an array one is
					 * converted through the reference, for both to see */
					PH7_VmUnbindAttrRef(p->pCtx->pVm,pAttr,pConv);
				}else{
					PH7_MemObjStore(pConv,pVal);
				}
				ph7_context_release_value(p->pCtx,pConv);
			}
		}
		p->nPath--;
	}
	return 0;
}
static int PH7_builtin_mb_convert_variables(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	mb_cv_walk sWalk,*pWalk = &sWalk;
	mb_enclist sList;
	const char *zTo;
	int nTo,idTo,iFrom,i;
	if( nArg < 3 ){
		return PH7_OK; /* the declared signature's count screen already spoke */
	}
	zTo = ph7_value_to_string(apArg[0],&nTo);
	idTo = MbConvEncId(zTo,nTo);
	if( idTo < 0 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"mb_convert_variables(): Argument #1 ($to_encoding) must be a valid encoding, \"%.*s\" given",
			nTo,zTo);
	}
	MbEncListInit(&sList,pCtx,"mb_convert_variables",2,"from_encoding");
	if( MbEncListBuild(&sList,apArg[1]) == SXERR_ABORT ){
		return sList.rc;
	}
	SyZero(pWalk,sizeof(sWalk));
	pWalk->pCtx = pCtx;
	iFrom = sList.aEnc[0];
	if( sList.nEnc > 1 ){
		int bStrict = PH7_VmIniGetBool(pCtx->pVm,"mbstring.strict_detection",0);
		int iBest = -1;
		for( i = 2 ; i < nArg ; i++ ){
			MbCvCount(pWalk,apArg[i]);
		}
		if( pWalk->bCycle ){
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Cannot handle recursive references");
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		for( i = 0 ; i < sList.nEnc ; i++ ){
			int enc = sList.aEnc[i];
			if( MbDetectIsWide(enc) ){
				continue;   /* named, never answered (see MbDetectConsider) */
			}
			if( bStrict && pWalk->sSum.aErr[enc] > 0 ){
				continue;
			}
			if( iBest < 0 || pWalk->sSum.aErr[enc] < pWalk->sSum.aErr[iBest]
			 || (pWalk->sSum.aErr[enc] == pWalk->sSum.aErr[iBest] && pWalk->sSum.aChar[enc] < pWalk->sSum.aChar[iBest]) ){
				iBest = enc;
			}
		}
		if( iBest < 0 ){
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Unable to detect encoding");
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		iFrom = iBest;
	}
	pWalk->idFrom = MbDetectIdToConvId(iFrom);
	pWalk->idTo = idTo;
	for( i = 2 ; i < nArg && !pWalk->bCycle ; i++ ){
		ph7_value *pConv = MbCvConvert(pWalk,apArg[i]);
		if( pConv ){
			PH7_VmStoreArgByRef(pCtx->pVm,apArg[i],pConv);
			ph7_context_release_value(pCtx,pConv);
		}
	}
	if( pWalk->bCycle ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Cannot handle recursive references");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	ph7_result_string(pCtx,azMbDetectName[iFrom],-1);
	return PH7_OK;
}
/*
 * Install the mb_* functions (called from PH7_RegisterBuiltInFunction's
 * table in builtin.c via these PH7_PRIVATE symbols).
 */
PH7_PRIVATE int PH7_builtin_mb_strlen_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_strlen(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_mb_substr_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_substr(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_mb_case_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_strtolower(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_mb_convert_case_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_convert_case(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_mb_ucfirst_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_ucfirst(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_mb_strpos_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_strpos(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_mb_strstr_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_strstr(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_mb_substr_count_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_substr_count(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_mb_str_pad_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_str_pad(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_mb_strcut_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_strcut(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_mb_strimwidth_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_strimwidth(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_mb_str_split_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_str_split(pCtx,nArg,apArg); }
/*
 * string|false mb_preferred_mime_name(string $encoding)
 *  The MIME charset name php's encoding table gives the named encoding. For the
 *  set PHL models that is the canonical name itself except two: ASCII is
 *  `US-ASCII` and SJIS is `Shift_JIS`. A name naming no encoding is the
 *  ValueError every encoding argument raises.
 */
/* An encoding's MIME charset name (php's mime_name), or 0 when php's table has none. */
static const char * MbPreferredMimeName(int iName)
{
	if( aMbEncName[iName].iEnc == MB_ENC_UTF7IMAP ){
		return 0;   /* the one modelled encoding php's table names no MIME charset for */
	}
	if( aMbEncName[iName].iEnc == MB_ENC_ASCII ){
		return aMbEncName[iName].zName[0] == '7' ? "7bit" : "US-ASCII";
	}
#ifdef PH7_ENABLE_JIS
	if( aMbEncName[iName].iEnc == MB_ENC_SJIS || MbEncIsCp932(aMbEncName[iName].iEnc) || aMbEncName[iName].iEnc == MB_ENC_SJIS2004 || aMbEncName[iName].iEnc == MB_ENC_SJISMAC || MbEncIsMobSjis(aMbEncName[iName].iEnc) ){
		return "Shift_JIS";
	}
	if( MbEncIsU8m(aMbEncName[iName].iEnc) ){
		return "UTF-8";
	}
	if( aMbEncName[iName].iEnc == MB_ENC_EUCCN ){
		return "CN-GB";
	}
	if( MbEncIsBig5(aMbEncName[iName].iEnc) ){
		return "BIG5";
	}
	if( aMbEncName[iName].iEnc == MB_ENC_JIS || aMbEncName[iName].iEnc == MB_ENC_ISO2022JPMS || MbEncIsCp5022x(aMbEncName[iName].iEnc) || aMbEncName[iName].iEnc == MB_ENC_ISO2022JPKDDI ){
		return "ISO-2022-JP";
	}
	if( aMbEncName[iName].iEnc == MB_ENC_HZ ){
		return "HZ-GB-2312";
	}
	if( aMbEncName[iName].iEnc == MB_ENC_EUCJPWIN || aMbEncName[iName].iEnc == MB_ENC_EUCJP2004 ){
		return "EUC-JP";
	}
#endif
	return aMbEncName[iName].zName;
}
PH7_PRIVATE int PH7_builtin_mb_preferred_mime_name_f(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zName,*zMime;
	int nName = 0,iName;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zName = ph7_value_to_string(apArg[0],&nName);
	iName = MbEncodingNameId(zName,nName);
	if( iName < 0 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"mb_preferred_mime_name(): Argument #1 ($encoding) must be a valid encoding, \"%.*s\" given",
			nName,zName);
	}
	zMime = MbPreferredMimeName(iName);
	if( zMime == 0 ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"No MIME preferred name corresponding to \"%.*s\"",nName,zName);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	ph7_result_string(pCtx,zMime,-1);
	return PH7_OK;
}
/*
 * ---------------------------------------------------------------------------
 * The configuration's three encodings.
 *
 * php derives mbstring's INTERNAL encoding from internal_encoding, its HTTP
 * INPUT list from input_encoding and its HTTP OUTPUT encoding from
 * output_encoding -- each falling back to default_charset, then to UTF-8 --
 * and derives them again whenever one of those four directives changes
 * (php_internal_encoding_changed), except the ones a script has named outright.
 * The three setters differ in how they take a bad name:
 *  - internal: warns `Unknown encoding "x" in ini setting` and uses UTF-8; the
 *    regex encoding follows the name only when the regex side knows it;
 *  - output:   keeps what it had, silently ("pass" is a name here);
 *  - input:    a comma LIST, each token trimmed, `auto` the detect order;
 *    a token it does not know warns `INI setting contains invalid encoding
 *    "x"` and the list stays as it was.
 * ---------------------------------------------------------------------------
 */
#define MB_NAME_PASS (-2)
/* php's php_mb_get_encoding_or_pass() compares with strncmp(name, "pass", len),
 * so EVERY prefix of "pass" -- the empty name included -- means "pass". */
static int MbIsPassName(const char *z,int n)
{
	return n <= 4 && SyMemcmp(z,"pass",(sxu32)n) == 0;
}
/* What php_get_{internal,input,output}_encoding() answer: the directive, else
 * default_charset, else UTF-8. */
static void MbIniEncodingName(ph7_vm *pVm,const char *zDirective,SyBlob *pOut)
{
	SyBlobReset(pOut);
	PH7_VmIniGetStr(pVm,zDirective,pOut);
	if( SyBlobLength(pOut) < 1 ){
		PH7_VmIniGetStr(pVm,"default_charset",pOut);
	}
	if( SyBlobLength(pOut) < 1 ){
		SyBlobAppend(pOut,"UTF-8",sizeof("UTF-8")-1);
	}
	SyBlobNullAppend(pOut);
}
/* Say one of the derivation's warnings: through the builtin that changed the
 * directive, queued as php's startup diagnostic, or not at all (zFunc 0). */
static void MbIniWarn(ph7_vm *pVm,const char *zFunc,int bStartup,const char *zMsg)
{
	if( bStartup ){
		SyBlob sMsg;
		SyBlobInit(&sMsg,&pVm->sAllocator);
		SyBlobAppend(&sMsg,"PHP Startup: ",sizeof("PHP Startup: ")-1);
		SyBlobAppend(&sMsg,zMsg,(sxu32)SyStrlen(zMsg));
		SyBlobNullAppend(&sMsg);
		PH7_VmIniStartupWarning(pVm,(const char *)SyBlobData(&sMsg));
		SyBlobRelease(&sMsg);
	}else if( zFunc ){
		PH7_VmThrowWarningFmt(pVm,"%s(): %s",zFunc,zMsg);
	}
}
/* The internal encoding from a NAME (php's _php_mb_ini_mbstring_internal_
 * encoding_set): a name it does not know warns and is UTF-8; the regex side
 * takes the name only when it knows it, and keeps what it had otherwise. */
static void MbIniInternalFrom(ph7_vm *pVm,const char *zName,int nName,const char *zFunc,int bStartup)
{
	int iName = MbEncodingNameId(zName,nName);
	if( iName < 0 ){
		char zMsg[512];
		SyBufferFormat(zMsg,sizeof(zMsg),"Unknown encoding \"%.*s\" in ini setting",nName,zName);
		MbIniWarn(pVm,zFunc,bStartup,zMsg);
		iName = 0;   /* falls back to UTF-8 */
	}
	pVm->iMbEncoding = iName;
#ifdef PH7_ENABLE_PCRE
	{
		int iRow = 0;
		int iRe = PH7_MbReEncodingLookup(zName,nName,&iRow);
		if( iRe >= 0 ){
			pVm->iMbReEnc = iRe;
			pVm->iMbReRow = (sxu8)iRow;
		}
	}
#endif
}
static void MbIniSetInternal(ph7_vm *pVm,const char *zFunc,int bStartup)
{
	SyBlob sName;
	SyBlobInit(&sName,&pVm->sAllocator);
	MbIniEncodingName(pVm,"internal_encoding",&sName);
	MbIniInternalFrom(pVm,(const char *)SyBlobData(&sName),(int)SyStrlen((const char *)SyBlobData(&sName)),
		zFunc,bStartup);
	SyBlobRelease(&sName);
}
/* The output encoding from a name: answers 0, changing nothing, for one php
 * does not know (php_mb_get_encoding_or_pass). */
static int MbIniOutputFrom(ph7_vm *pVm,const char *zName,int nName)
{
	int iName;
	if( MbIsPassName(zName,nName) ){
		pVm->iMbHttpOutput = MB_NAME_PASS;
		return 1;
	}
	iName = MbEncodingNameId(zName,nName);
	if( iName < 0 ){
		return 0;
	}
	pVm->iMbHttpOutput = iName;
	return 1;
}
static void MbIniSetOutput(ph7_vm *pVm)
{
	SyBlob sName;
	SyBlobInit(&sName,&pVm->sAllocator);
	MbIniEncodingName(pVm,"output_encoding",&sName);
	(void)MbIniOutputFrom(pVm,(const char *)SyBlobData(&sName),(int)SyStrlen((const char *)SyBlobData(&sName)));
	SyBlobRelease(&sName);
}
/*
 * php_mb_parse_encoding_list(): a comma LIST, each token trimmed, `auto` the
 * neutral language's detect order (ASCII, UTF-8), an empty token skipped.
 * bDetect selects the id space: detect ids (the detect order) or encoding name
 * ids (the HTTP input list). Answers the count, or -1 with the bad token.
 */
static int MbIniParseList(const char *z,int n,int bDetect,int *aOut,int nMax,const char **pzBad,int *pnBad)
{
	int nOut = 0,i,iStart = 0;
	for( i = 0 ; i <= n ; i++ ){
		const char *zTok;
		int t;
		if( i < n && z[i] != ',' ){
			continue;
		}
		zTok = &z[iStart];
		t = i - iStart;
		iStart = i + 1;
		while( t > 0 && (zTok[0] == ' ' || zTok[0] == '\t') ){ zTok++; t--; }
		while( t > 0 && (zTok[t-1] == ' ' || zTok[t-1] == '\t') ){ t--; }
		if( t < 1 ){
			continue;
		}
		if( MbNameIsAuto(zTok,t) ){
			if( nOut < nMax ){ aOut[nOut++] = bDetect ? 0 : MbEncodingNameId("ASCII",5); }
			if( nOut < nMax ){ aOut[nOut++] = bDetect ? 1 : 0; }
			continue;
		}
		{
			int id = bDetect ? MbDetectEncId(zTok,t) : MbEncodingNameId(zTok,t);
			if( id < 0 ){
				*pzBad = zTok;
				*pnBad = t;
				return -1;
			}
			if( nOut < nMax ){
				aOut[nOut++] = id;
			}
		}
	}
	return nOut;
}
/* The input LIST from a value: "pass" alone is the pass list. Answers 0, the
 * list unchanged, for a bad token (warned) or an empty list. */
static int MbIniInputFrom(ph7_vm *pVm,const char *z,int n,const char *zFunc,int bStartup)
{
	int aList[SX_ARRAYSIZE(pVm->aMbHttpInput)];
	const char *zBad = 0;
	int nBad = 0,nList;
	if( n == 4 && SyMemcmp(z,"pass",4) == 0 ){
		pVm->aMbHttpInput[0] = MB_NAME_PASS;
		pVm->nMbHttpInput = 1;
		return 1;
	}
	nList = MbIniParseList(z,n,0,aList,(int)SX_ARRAYSIZE(aList),&zBad,&nBad);
	if( nList < 0 ){
		char zMsg[512];
		SyBufferFormat(zMsg,sizeof(zMsg),"INI setting contains invalid encoding \"%.*s\"",nBad,zBad);
		MbIniWarn(pVm,zFunc,bStartup,zMsg);
		return 0;
	}
	if( nList < 1 ){
		return 0;
	}
	SyMemcpy(aList,pVm->aMbHttpInput,(sxu32)(nList * (int)sizeof(int)));
	pVm->nMbHttpInput = nList;
	return 1;
}
static void MbIniSetInput(ph7_vm *pVm,const char *zFunc,int bStartup)
{
	SyBlob sName;
	SyBlobInit(&sName,&pVm->sAllocator);
	MbIniEncodingName(pVm,"input_encoding",&sName);
	(void)MbIniInputFrom(pVm,(const char *)SyBlobData(&sName),(int)SyStrlen((const char *)SyBlobData(&sName)),
		zFunc,bStartup);
	SyBlobRelease(&sName);
}
/*
 * libmbfl's language table, in its own order: a name, a short name and at most
 * one alias each. php resolves a language by looking for the name across the
 * whole table, then the short name, then the aliases, ignoring case.
 */
static const struct {
	const char *zName,*zShort,*zAlias;
	/* what mb_get_info() reports for mail: the charset, and the header and body
	 * transfer encodings, by libmbfl's names for them */
	const char *zMailCharset,*zMailHeader,*zMailBody;
} aMbLanguage[] = {
	{ "uni", "uni", "universal", "UTF-8", "BASE64", "BASE64" },
	{ "Japanese", "ja", 0, "ISO-2022-JP", "BASE64", "7bit" },
	{ "Korean", "ko", 0, "ISO-2022-KR", "BASE64", "7bit" },
	{ "Simplified Chinese", "zh-cn", 0, "HZ", "BASE64", "7bit" },
	{ "Traditional Chinese", "zh-tw", 0, "BIG-5", "BASE64", "8bit" },
	{ "English", "en", 0, "ISO-8859-1", "Quoted-Printable", "8bit" },
	{ "German", "de", "Deutsch", "ISO-8859-15", "Quoted-Printable", "8bit" },
	{ "Russian", "ru", 0, "KOI8-R", "Quoted-Printable", "8bit" },
	{ "Ukrainian", "ua", 0, "KOI8-U", "Quoted-Printable", "8bit" },
	{ "Armenian", "hy", 0, "ArmSCII-8", "Quoted-Printable", "8bit" },
	{ "Turkish", "tr", 0, "ISO-8859-9", "Quoted-Printable", "8bit" },
	{ "neutral", "neutral", 0, "UTF-8", "BASE64", "BASE64" }
};
/* The language a name means, by its NAME (what mb_language() answers), or 0. */
static const char * MbLanguageName(const char *z,int n)
{
	int iPass;
	sxu32 i;
	for( iPass = 0 ; iPass < 3 ; iPass++ ){
		for( i = 0 ; i < SX_ARRAYSIZE(aMbLanguage) ; i++ ){
			const char *zTry = iPass == 0 ? aMbLanguage[i].zName
				: iPass == 1 ? aMbLanguage[i].zShort : aMbLanguage[i].zAlias;
			if( zTry && (int)SyStrlen(zTry) == n && SyStrnicmp(zTry,z,(sxu32)n) == 0 ){
				return aMbLanguage[i].zName;
			}
		}
	}
	return 0;
}
static int MbIniLanguageKnown(const char *z,int n)
{
	return MbLanguageName(z,n) != 0;
}
#define MB_INI_IS(zDir) (nName == (int)sizeof(zDir)-1 && SyMemcmp(zName,zDir,sizeof(zDir)-1) == 0)
/*
 * A `-d` value php's startup handler refuses: the directive goes back to its
 * default. mbstring.language takes only its table's names (silently);
 * mbstring.detect_order a list of known encodings (a bad token is php's
 * startup warning, an empty list a silent refusal). Answers 0 to refuse.
 */
PH7_PRIVATE int PH7_MbIniStartupAccepted(ph7_vm *pVm,const char *zName,int nName,const char *zVal,int nVal)
{
	if( MB_INI_IS("mbstring.language") ){
		return MbIniLanguageKnown(zVal,nVal);
	}
	if( MB_INI_IS("mbstring.detect_order") ){
		int aList[16];
		const char *zBad = 0;
		int nBad = 0,nList = MbIniParseList(zVal,nVal,1,aList,(int)SX_ARRAYSIZE(aList),&zBad,&nBad);
		if( nList < 0 ){
			char zMsg[512];
			SyBufferFormat(zMsg,sizeof(zMsg),"INI setting contains invalid encoding \"%.*s\"",nBad,zBad);
			MbIniWarn(pVm,0,1,zMsg);
			return 0;
		}
		return nList > 0;
	}
	return 1;
}
/*
 * ini_set() of one of the mbstring.* directives, BEFORE it is written: php's
 * refusals. Answers 1 to take the value, 0 to refuse it, -1 for a directive
 * with no rule of its own here.
 */
PH7_PRIVATE int PH7_MbIniValueAccepted(ph7_vm *pVm,const char *zName,int nName,
	const char *zVal,int nVal,const char *zWho)
{
	char zMsg[512];
	const char *zBad = 0;
	int nBad = 0,aList[16];
	if( MB_INI_IS("mbstring.detect_order") ){
		int nList = MbIniParseList(zVal,nVal,1,aList,(int)SX_ARRAYSIZE(aList),&zBad,&nBad);
		if( nList < 0 ){
			SyBufferFormat(zMsg,sizeof(zMsg),"%s: INI setting contains invalid encoding \"%.*s\"",
				zWho,nBad,zBad);
			PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,zMsg);
			return 0;
		}
		return nList > 0;
	}
	if( MB_INI_IS("mbstring.language") ){
		if( !MbIniLanguageKnown(zVal,nVal) ){
			/* php's update handler resets the language before it refuses. */
			pVm->zMbLanguage = 0;
			return 0;
		}
		return 1;
	}
	return -1;
}
/*
 * ...and what a written mbstring.* directive does to the state.
 * substitute_character takes "none", "long", "entity" or a number strtol()
 * reads whole, in any base, and anything else turns the mode to a character
 * while keeping the one it had. detect_order and language move nothing once
 * the run has started -- php copies them at request startup.
 */
PH7_PRIVATE int PH7_MbIniDirectiveSet(ph7_vm *pVm,const char *zName,int nName,
	const char *zVal,int nVal,const char *zFunc)
{
	char zBuf[256];
	SXUNUSED(zFunc);
	if( nVal >= (int)sizeof(zBuf) ){
		nVal = (int)sizeof(zBuf) - 1;
	}
	SyMemcpy(zVal,zBuf,(sxu32)nVal);
	zBuf[nVal] = 0;
	if( MB_INI_IS("mbstring.language") ){
		pVm->zMbLanguage = MbLanguageName(zBuf,nVal);
		return 0;
	}
	if( MB_INI_IS("mbstring.substitute_character") ){
		if( !pVm->bIniStartupDone ){
			return 1;   /* php's startup value never reaches the request */
		}
		if( nVal == 4 && SyStrnicmp(zBuf,"none",4) == 0 ){
			pVm->iMbSubstMode = MB_SUBST_NONE;
		}else if( nVal == 4 && SyStrnicmp(zBuf,"long",4) == 0 ){
			pVm->iMbSubstMode = MB_SUBST_LONG;
		}else if( nVal == 6 && SyStrnicmp(zBuf,"entity",6) == 0 ){
			pVm->iMbSubstMode = MB_SUBST_ENTITY;
		}else{
			pVm->iMbSubstMode = MB_SUBST_CHAR;
			if( nVal > 0 ){
				char *zEnd = 0;
				long c = strtol(zBuf,&zEnd,0);
				if( zEnd && *zEnd == 0 ){
					pVm->iMbSubstitute = (sxi32)c;
				}
			}
		}
		return 1;
	}
	return 0;
}
#undef MB_INI_IS
/* php_internal_encoding_changed: one of default_charset, internal_encoding,
 * input_encoding or output_encoding was written. Before the run starts the
 * startup pass below has not happened yet, and does all of this itself. */
PH7_PRIVATE void PH7_MbIniEncodingChanged(ph7_vm *pVm,const char *zFunc)
{
	if( !pVm->bIniStartupDone ){
		return;
	}
	if( !pVm->bMbInternalSet ){
		MbIniSetInternal(pVm,zFunc,0);
	}
	if( !pVm->bMbHttpOutputSet ){
		MbIniSetOutput(pVm);
	}
	MbIniSetInput(pVm,zFunc,0);
}
/* mbstring's startup: the output starts as "pass" and the input list empty,
 * which is what a bad name leaves behind; then the ini entries are read in
 * their registration order (input, output, internal) and the change hook runs
 * once more (internal, output, input) -- which is why php says each warning
 * TWICE at startup, the second pair in the opposite order. */
PH7_PRIVATE void PH7_MbIniStartup(ph7_vm *pVm)
{
	SyBlob sVal;
	const char *zVal;
	int nVal;
	SyBlobInit(&sVal,&pVm->sAllocator);
	pVm->iMbHttpOutput = MB_NAME_PASS;
	pVm->nMbHttpInput = 0;
	pVm->nMbIllegalChars = 0;
	/* mbstring.language: a startup value the table did not know was refused
	 * when it came in, so whatever is there now names a language. */
	SyBlobReset(&sVal);
	PH7_VmIniGetStr(pVm,"mbstring.language",&sVal);
	pVm->zMbLanguage = MbLanguageName((const char *)SyBlobData(&sVal),(int)SyBlobLength(&sVal));
	SyBlobReset(&sVal);
	/* ...and its language's detect order is the one a run starts with when
	 * mbstring.detect_order names none (php reads it there, at startup only:
	 * mb_language() later moves nothing). A name this build has no encoding
	 * for -- Traditional Chinese's EUC-TW -- is left out. */
	{
		static const struct { const char *zLang; const char *zList; } aOrder[] = {
			{ "Japanese",            "ASCII,JIS,UTF-8,EUC-JP,SJIS" },
			{ "Simplified Chinese",  "ASCII,UTF-8,EUC-CN,CP936" },
			{ "Traditional Chinese", "ASCII,UTF-8,EUC-TW,BIG-5" },
			{ "Korean",              "ASCII,UTF-8,EUC-KR,UHC" },
			{ "Russian",             "ASCII,UTF-8,KOI8-R,Windows-1251,CP866" },
			{ "Armenian",            "ASCII,UTF-8,ArmSCII-8" },
			{ "Turkish",             "ASCII,UTF-8,Windows-1254,ISO-8859-9" },
			{ "Ukrainian",           "ASCII,UTF-8,KOI8-U" }
		};
		sxu32 k;
		for( k = 0 ; k < SX_ARRAYSIZE(aOrder) && pVm->zMbLanguage ; k++ ){
			const char *z = aOrder[k].zList;
			int n = 0;
			if( SyStrlen(pVm->zMbLanguage) != SyStrlen(aOrder[k].zLang)
			 || SyMemcmp(pVm->zMbLanguage,aOrder[k].zLang,SyStrlen(aOrder[k].zLang)) != 0 ){
				continue;
			}
			while( *z && n < (int)sizeof(pVm->aMbDetectOrder) ){
				const char *zEnd = z;
				int id;
				while( *zEnd && *zEnd != ',' ){
					zEnd++;
				}
				id = MbDetectEncId(z,(int)(zEnd - z));
				if( id >= 0 ){
					pVm->aMbDetectOrder[n++] = (sxu8)id;
				}
				z = *zEnd ? zEnd + 1 : zEnd;
			}
			pVm->nMbDetectOrder = (sxu8)n;
		}
	}
	/* mbstring.detect_order: a startup value IS the order the run starts with */
	if( PH7_VmIniIsSet(pVm,"mbstring.detect_order",&sVal) ){
		int aList[16],nList;
		const char *zBad = 0;
		int nBad = 0;
		zVal = (const char *)SyBlobData(&sVal);
		nVal = (int)SyBlobLength(&sVal);
		/* a bad list was refused, and warned about, when the value came in */
		nList = MbIniParseList(zVal,nVal,1,aList,(int)SX_ARRAYSIZE(aList),&zBad,&nBad);
		if( nList > 0 ){
			int i;
			if( nList > (int)sizeof(pVm->aMbDetectOrder) ){
				nList = (int)sizeof(pVm->aMbDetectOrder);
			}
			for( i = 0 ; i < nList ; i++ ){
				pVm->aMbDetectOrder[i] = (sxu8)aList[i];
			}
			pVm->nMbDetectOrder = (sxu8)nList;
		}
	}
	/* the three in their registration order: input, output, internal */
	MbIniSetInput(pVm,0,1);
	MbIniSetOutput(pVm);
	MbIniSetInternal(pVm,0,1);
	/* ...and the change hook once more, for what no directive latched */
	if( !pVm->bMbInternalSet ){
		MbIniSetInternal(pVm,0,1);
	}
	if( !pVm->bMbHttpOutputSet ){
		MbIniSetOutput(pVm);
	}
	MbIniSetInput(pVm,0,1);
	SyBlobRelease(&sVal);
}
/*
 * bool mb_parse_str(string $string, array &$result)
 *  parse_str() with every url-decoded name and value converted from the HTTP
 *  input encoding to the internal one -- so an invalid UTF-8 byte comes back as
 *  the substitute character -- and two answers of its own: an empty string is
 *  false, and a string with more fields than max_input_vars is refused whole
 *  (false, nothing registered) where parse_str() keeps the first ones. The
 *  input encoding is the HTTP input LIST (MbIniSetInput): empty or "pass" is no
 *  conversion at all, one name is that encoding, and several are a detection
 *  over every decoded name and value -- the first listed encoding all of them
 *  are valid in, or "Unable to detect encoding" and no conversion.
 */
typedef struct mb_parse_conv mb_parse_conv;
struct mb_parse_conv {
	int idFrom,idTo;
	SyBlob sOut;
	mb_detect_state sAcc;  /* detection pass: the counts summed over every string */
};
/* The detection pass: rewrite nothing, add each decoded string's error and
 * character counts to the running totals -- php's mb_guess_encoding_for_strings
 * scores the strings together, under the same rule mb_detect_encoding() uses. */
static void MbParseStrDetect(ph7_context *pCtx,SyBlob *pBlob,void *pArg)
{
	mb_parse_conv *pConv = (mb_parse_conv *)pArg;
	mb_detect_state sOne;
	int j;
	MbDetectInit(&sOne,pCtx,(const char *)SyBlobData(pBlob),(int)SyBlobLength(pBlob));
	for( j = 0 ; j < (int)SX_ARRAYSIZE(sOne.aErr) ; j++ ){
		pConv->sAcc.aErr[j] += sOne.aErr[j];
		pConv->sAcc.aChar[j] += sOne.aChar[j];
	}
}
static void MbParseStrConvert(ph7_context *pCtx,SyBlob *pBlob,void *pArg)
{
	mb_parse_conv *pConv = (mb_parse_conv *)pArg;
	SyBlobReset(&pConv->sOut);
	MbConvertBuffer(pCtx,&pConv->sOut,(const char *)SyBlobData(pBlob),SyBlobLength(pBlob),
		pConv->idFrom,pConv->idTo);
	SyBlobReset(pBlob);
	SyBlobAppend(pBlob,SyBlobData(&pConv->sOut),SyBlobLength(&pConv->sOut));
}
/*
 * string|bool mb_language(?string $language = null)
 *  php's door onto mbstring.language. With no language it answers the current
 *  one by its table name ("neutral" by default, "Japanese" for "ja"); with one
 *  it sets the directive as ini_set() would, answering true, and a name the
 *  table does not know is a ValueError rather than ini_set()'s quiet false.
 */
PH7_PRIVATE int PH7_builtin_mb_language_f(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zLang;
	int nLang = 0;
	if( nArg < 1 || ph7_value_is_null(apArg[0]) ){
		ph7_result_string(pCtx,pCtx->pVm->zMbLanguage ? pCtx->pVm->zMbLanguage : "neutral",-1);
		return PH7_OK;
	}
	zLang = ph7_value_to_string(apArg[0],&nLang);
	if( !PH7_VmIniSet(pCtx->pVm,"mbstring.language",sizeof("mbstring.language")-1,
		zLang,(sxu32)nLang,"mb_language") ){
		pCtx->pVm->zMbLanguage = 0;
		return PH7_VmThrowException(pCtx,"ValueError",
			"mb_language(): Argument #1 ($language) must be a valid language, \"%.*s\" given",
			nLang,zLang);
	}
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
static const char * MbHttpEncName(int iName);
/* The mail row of the language the run is in (php's MBSTRG(language)). */
static int MbLanguageRow(ph7_vm *pVm)
{
	sxu32 i;
	const char *zLang = pVm->zMbLanguage ? pVm->zMbLanguage : "neutral";
	for( i = 0 ; i < SX_ARRAYSIZE(aMbLanguage) ; i++ ){
		if( SyStrlen(aMbLanguage[i].zName) == SyStrlen(zLang)
		 && SyMemcmp(aMbLanguage[i].zName,zLang,SyStrlen(zLang)) == 0 ){
			return (int)i;
		}
	}
	return (int)SX_ARRAYSIZE(aMbLanguage) - 1;
}
/* mb_get_info()'s detect_order value: the order in force, by php's names. */
static ph7_value * MbInfoDetectOrder(ph7_context *pCtx)
{
	ph7_value *pArray = ph7_context_new_array(pCtx);
	ph7_value *pName = ph7_context_new_scalar(pCtx);
	mb_enclist sList;
	int i;
	if( pArray == 0 || pName == 0 ){
		return 0;
	}
	MbEncListInit(&sList,pCtx,"mb_get_info",1,"type");
	MbEncListFromVmOrder(&sList,pCtx->pVm);
	for( i = 0 ; i < sList.nEnc ; i++ ){
		ph7_value_string(pName,azMbDetectName[sList.aEnc[i]],-1);
		ph7_array_add_elem(pArray,0,pName);
		ph7_value_reset_string_cursor(pName);
	}
	return pArray;
}
/* mb_get_info()'s substitute_character value: a mode's name, or the code point. */
static void MbInfoSubstitute(ph7_vm *pVm,ph7_value *pOut)
{
	if( pVm->iMbSubstMode == MB_SUBST_NONE ){
		ph7_value_string(pOut,"none",-1);
	}else if( pVm->iMbSubstMode == MB_SUBST_LONG ){
		ph7_value_string(pOut,"long",-1);
	}else if( pVm->iMbSubstMode == MB_SUBST_ENTITY ){
		ph7_value_string(pOut,"entity",-1);
	}else{
		ph7_value_int64(pOut,(ph7_int64)pVm->iMbSubstitute);
	}
}
/*
 * array|string|int|false|null mb_get_info(string $type = "all")
 *  php's view of the mbstring settings in force: every one under "all", or the
 *  one $type names (case-insensitively). http_input appears only once input
 *  has been identified, and answers NULL before. The mail rows follow the
 *  language, and illegal_chars counts the characters conversions substituted
 *  this run. A type php does not know is a WARNING and false, not an error.
 */
static int PH7_builtin_mb_get_info(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	static const char *const azType[] = {
		"internal_encoding", "http_input", "http_output", "http_output_conv_mimetypes",
		"mail_charset", "mail_header_encoding", "mail_body_encoding", "illegal_chars",
		"encoding_translation", "language", "detect_order", "substitute_character",
		"strict_detection"
	};
	ph7_vm *pVm = pCtx->pVm;
	const char *zType = "all";
	int nType = 3,bAll,iRow = MbLanguageRow(pVm);
	ph7_value *pArray = 0,*pVal;
	SyBlob sIni;
	sxu32 i;
	if( nArg > 0 ){
		zType = ph7_value_to_string(apArg[0],&nType);
	}
	bAll = nType == 3 && SyStrnicmp(zType,"all",3) == 0;
	if( !bAll ){
		for( i = 0 ; i < SX_ARRAYSIZE(azType) ; i++ ){
			if( (int)SyStrlen(azType[i]) == nType && SyStrnicmp(azType[i],zType,(sxu32)nType) == 0 ){
				break;
			}
		}
		if( i >= SX_ARRAYSIZE(azType) ){
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"argument #1 ($type) must be a valid type");
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
	}else{
		pArray = ph7_context_new_array(pCtx);
		if( pArray == 0 ){
			return PH7_ContextMemoryError(pCtx);
		}
	}
	pVal = ph7_context_new_scalar(pCtx);
	if( pVal == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	SyBlobInit(&sIni,&pVm->sAllocator);
	for( i = 0 ; i < SX_ARRAYSIZE(azType) ; i++ ){
		const char *zKey = azType[i];
		ph7_value *pItem = pVal;
		if( !bAll && !((int)SyStrlen(zKey) == nType && SyStrnicmp(zKey,zType,(sxu32)nType) == 0) ){
			continue;
		}
		ph7_value_null(pVal);
		switch( i ){
		case 0: ph7_value_string(pVal,MbEncodingName(pVm->iMbEncoding),-1); break;
		case 1:
			if( !pVm->bMbHttpIdent ){
				if( bAll ){
					continue;   /* absent from the array, NULL on its own */
				}
				break;
			}
			ph7_value_string(pVal,MbHttpEncName(pVm->iMbHttpIdent),-1);
			break;
		case 2: ph7_value_string(pVal,MbHttpEncName(pVm->iMbHttpOutput),-1); break;
		case 3:
			SyBlobReset(&sIni);
			PH7_VmIniGetStr(pVm,"mbstring.http_output_conv_mimetypes",&sIni);
			ph7_value_string(pVal,(const char *)SyBlobData(&sIni),(int)SyBlobLength(&sIni));
			break;
		case 4: ph7_value_string(pVal,aMbLanguage[iRow].zMailCharset,-1); break;
		case 5: ph7_value_string(pVal,aMbLanguage[iRow].zMailHeader,-1); break;
		case 6: ph7_value_string(pVal,aMbLanguage[iRow].zMailBody,-1); break;
		case 7: ph7_value_int64(pVal,(ph7_int64)pVm->nMbIllegalChars); break;
		case 8:
			ph7_value_string(pVal,PH7_VmIniGetBool(pVm,"mbstring.encoding_translation",0) ? "On" : "Off",-1);
			break;
		case 9: ph7_value_string(pVal,aMbLanguage[iRow].zName,-1); break;
		case 10:
			pItem = MbInfoDetectOrder(pCtx);
			if( pItem == 0 ){
				SyBlobRelease(&sIni);
				return PH7_ContextMemoryError(pCtx);
			}
			break;
		case 11: MbInfoSubstitute(pVm,pVal); break;
		default:
			ph7_value_string(pVal,PH7_VmIniGetBool(pVm,"mbstring.strict_detection",0) ? "On" : "Off",-1);
			break;
		}
		if( !bAll ){
			ph7_result_value(pCtx,pItem);
			SyBlobRelease(&sIni);
			return PH7_OK;
		}
		ph7_array_add_strkey_elem(pArray,zKey,pItem);
	}
	SyBlobRelease(&sIni);
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
PH7_PRIVATE int PH7_builtin_mb_get_info_f(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return PH7_builtin_mb_get_info(pCtx,nArg,apArg);
}
PH7_PRIVATE int PH7_builtin_mb_parse_str_f(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	mb_parse_conv sConv;
	ph7_value *pArray;
	const char *zIn;
	sxi64 nMaxVars;
	int nByte = 0,bOk = 0;
	sxu32 n;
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
	if( nByte > 0 && zIn[0] != 0 ){
		nMaxVars = PH7_VmIniGetInt(pCtx->pVm,"max_input_vars",1000);
		if( PH7_ParseQueryString(pCtx,zIn,nByte,pArray,TRUE,0,0) > nMaxVars ){
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
				"Input variables exceeded %qd. To increase the limit change "
				"max_input_vars in php.ini.",nMaxVars);
		}else{
			ph7_vm *pVm = pCtx->pVm;
			int iIdent = MB_NAME_PASS;
			sConv.idFrom = -1;   /* "pass": no conversion */
			if( pVm->nMbHttpInput == 1 ){
				iIdent = pVm->aMbHttpInput[0];
				if( iIdent != MB_NAME_PASS ){
					sConv.idFrom = aMbEncName[iIdent].iEnc;
				}
			}else if( pVm->nMbHttpInput > 1 ){
				ph7_value *pScratch = ph7_context_new_array(pCtx);
				MbDetectInit(&sConv.sAcc,pCtx,"",0);
				if( pScratch ){
					PH7_ParseQueryString(pCtx,zIn,nByte,pScratch,FALSE,MbParseStrDetect,&sConv);
					ph7_context_release_value(pCtx,pScratch);
				}
				for( n = 0 ; n < (sxu32)pVm->nMbHttpInput ; n++ ){
					int iName = pVm->aMbHttpInput[n],iDetect;
					if( iName == MB_NAME_PASS ){
						continue;
					}
					iDetect = MbDetectEncId(aMbEncName[iName].zName,(int)SyStrlen(aMbEncName[iName].zName));
					if( iDetect >= 0 ){
						MbDetectConsider(&sConv.sAcc,iDetect);
					}
				}
				if( sConv.sAcc.iBestEnc >= 0 && sConv.sAcc.iBestErr > 0
				 && PH7_VmIniGetInt(pVm,"mbstring.strict_detection",0) != 0 ){
					sConv.sAcc.iBestEnc = -1;   /* strict: a candidate with an error is out */
				}
				if( sConv.sAcc.iBestEnc < 0 ){
					ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Unable to detect encoding");
				}else{
					const char *zWin = azMbDetectName[sConv.sAcc.iBestEnc];
					sConv.idFrom = MbDetectIdToConvId(sConv.sAcc.iBestEnc);
					iIdent = MbEncodingNameId(zWin,(int)SyStrlen(zWin));
				}
			}
			/* what mb_http_input() answers from now on */
			pVm->bMbHttpIdent = 1;
			pVm->iMbHttpIdent = iIdent;
			sConv.idTo = aMbEncName[pCtx->pVm->iMbEncoding].iEnc;
			SyBlobInit(&sConv.sOut,&pCtx->pVm->sAllocator);
			PH7_ParseQueryString(pCtx,zIn,nByte,pArray,FALSE,
				sConv.idFrom < 0 ? 0 : MbParseStrConvert,&sConv);
			SyBlobRelease(&sConv.sOut);
			bOk = 1;
		}
	}
	if( !bOk ){
		pCtx->pVm->bMbHttpIdent = 0;   /* php stores the NULL it detected */
	}
	/* $result is by REFERENCE and php REPLACES it, empty array included. */
	PH7_VmStoreArgByRef(pCtx->pVm,apArg[1],pArray);
	ph7_result_bool(pCtx,bOk);
	return PH7_OK;
}
/* The name a stored encoding id reads back as: its canonical name, or "pass". */
static const char * MbHttpEncName(int iName)
{
	return iName == MB_NAME_PASS ? "pass" : MbEncodingName(iName);
}
/*
 * array|string|false mb_http_input(?string $type = null)
 *  With no type, the input encoding the last mb_parse_str() identified (false
 *  before one ran, or after one found nothing to parse). G, P, C and S ask what
 *  the request's GET/POST/cookie/string input was identified as, which a CLI
 *  run never has: false. I is the input encoding LIST and L the same joined
 *  with commas (false when empty). The letter's case does not matter.
 */
PH7_PRIVATE int PH7_builtin_mb_http_input_f(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	const char *zType;
	int nType = 0,i;
	if( nArg < 1 || ph7_value_is_null(apArg[0]) ){
		if( pVm->bMbHttpIdent ){
			ph7_result_string(pCtx,MbHttpEncName(pVm->iMbHttpIdent),-1);
		}else{
			ph7_result_bool(pCtx,0);
		}
		return PH7_OK;
	}
	zType = ph7_value_to_string(apArg[0],&nType);
	if( nType == 1 ){
		switch( zType[0] ){
		case 'G': case 'g': case 'P': case 'p':
		case 'C': case 'c': case 'S': case 's':
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		case 'I': case 'i': {
			ph7_value *pArr = ph7_context_new_array(pCtx);
			ph7_value *pName = ph7_context_new_scalar(pCtx);
			if( pArr == 0 || pName == 0 ){
				return PH7_ContextMemoryError(pCtx);
			}
			for( i = 0 ; i < pVm->nMbHttpInput ; i++ ){
				ph7_value_string(pName,MbHttpEncName(pVm->aMbHttpInput[i]),-1);
				ph7_array_add_elem(pArr,0,pName);
				ph7_value_reset_string_cursor(pName);
			}
			ph7_result_value(pCtx,pArr);
			return PH7_OK;
		}
		case 'L': case 'l':
			if( pVm->nMbHttpInput < 1 ){
				ph7_result_bool(pCtx,0);
				return PH7_OK;
			}
			for( i = 0 ; i < pVm->nMbHttpInput ; i++ ){
				if( i > 0 ){
					ph7_result_string(pCtx,",",1);
				}
				ph7_result_string(pCtx,MbHttpEncName(pVm->aMbHttpInput[i]),-1);
			}
			return PH7_OK;
		default:
			break;
		}
	}
	return PH7_VmThrowException(pCtx,"ValueError",
		"mb_http_input(): Argument #1 ($type) must be one of \"G\", \"P\", \"C\", \"S\", \"I\", or \"L\"");
}
/*
 * string|bool mb_http_output(?string $encoding = null)
 *  The HTTP output encoding: what output_encoding or default_charset names
 *  until a script sets one here, after which the configuration no longer moves
 *  it. "pass" is a name it takes -- and so is every prefix of it, the empty
 *  name included, which is php's strncmp.
 */
PH7_PRIVATE int PH7_builtin_mb_http_output_f(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	const char *zName;
	int nName = 0,iName;
	if( nArg < 1 || ph7_value_is_null(apArg[0]) ){
		ph7_result_string(pCtx,MbHttpEncName(pVm->iMbHttpOutput),-1);
		return PH7_OK;
	}
	zName = ph7_value_to_string(apArg[0],&nName);
	if( MbIsPassName(zName,nName) ){
		iName = MB_NAME_PASS;
	}else{
		iName = MbEncodingNameId(zName,nName);
		if( iName < 0 ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"mb_http_output(): Argument #1 ($encoding) must be a valid encoding, \"%.*s\" given",
				nName,zName);
		}
	}
	pVm->iMbHttpOutput = iName;
	pVm->bMbHttpOutputSet = 1;
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/*
 * mb_encode_numericentity() / mb_decode_numericentity()
 *
 * php's conversion map is a flat array of integers, four per range: the lowest
 * and highest code point it covers, an offset and a mask. Each entry is read the
 * way php's zval_try_get_long() reads it -- null and bools are 0/1, a numeric
 * string its number (a leading-numeric one warns first), anything with no number
 * in it a ValueError -- and kept as an unsigned 32-bit word, which is where php's
 * arithmetic on it happens.
 */
typedef struct mb_nument_map mb_nument_map;
struct mb_nument_map {
	ph7_context *pCtx;
	const char *zFunc;
	sxu32 *aMap;
	sxu32 n;
	sxi32 rc;      /* a throw raised while reading an entry */
};
static int MbNumentMapWalker(ph7_value *pKey,ph7_value *pVal,void *pUserData)
{
	mb_nument_map *p = (mb_nument_map *)pUserData;
	sxi64 iVal = 0;
	SXUNUSED(pKey);
	if( pVal->iFlags & (MEMOBJ_INT|MEMOBJ_BOOL) ){
		iVal = pVal->x.iVal;
	}else if( pVal->iFlags & MEMOBJ_NULL ){
		iVal = 0;
	}else if( pVal->iFlags & MEMOBJ_REAL ){
		double d = (double)pVal->rVal;
		if( !PH7_RealFitsInt64(d) ){
			p->rc = PH7_VmThrowException(p->pCtx,"ValueError",
				"%s(): Argument #2 ($map) must only be composed of values of type int",p->zFunc);
			return SXERR_ABORT;
		}
		if( (p->rc = VmRejectFloatOperand(p->pCtx->pVm,pVal)) != SXRET_OK ){
			return SXERR_ABORT;
		}
		iVal = (sxi64)d;
	}else if( pVal->iFlags & MEMOBJ_STRING ){
		const char *zTail = 0;
		ph7_value sNum;
		if( !PH7_MemObjStringNumericPrefix(pVal,&zTail) ){
			p->rc = PH7_VmThrowException(p->pCtx,"ValueError",
				"%s(): Argument #2 ($map) must only be composed of values of type int",p->zFunc);
			return SXERR_ABORT;
		}
		if( !PH7_MemObjStringIsNumeric(pVal) ){
			PH7_VmThrowError(p->pCtx->pVm,0,PH7_CTX_WARNING,"A non-numeric value encountered");
		}
		PH7_MemObjInit(p->pCtx->pVm,&sNum);
		PH7_MemObjLoad(pVal,&sNum);
		PH7_MemObjToNumeric(&sNum);
		if( sNum.iFlags & MEMOBJ_REAL ){
			if( (p->rc = VmRejectFloatOperand(p->pCtx->pVm,pVal)) != SXRET_OK ){
				PH7_MemObjRelease(&sNum);
				return SXERR_ABORT;
			}
			iVal = (sxi64)sNum.rVal;
		}else{
			iVal = sNum.x.iVal;
		}
		PH7_MemObjRelease(&sNum);
	}else{
		p->rc = PH7_VmThrowException(p->pCtx,"ValueError",
			"%s(): Argument #2 ($map) must only be composed of values of type int",p->zFunc);
		return SXERR_ABORT;
	}
	p->aMap[p->n++] = (sxu32)iVal;
	return SXRET_OK;
}
/* The map, or 0 after raising php's refusal (*pRc carries the throw). */
static sxu32 * MbNumentMap(ph7_context *pCtx,ph7_value *pArg,const char *zFunc,sxu32 *pnMap,sxi32 *pRc)
{
	mb_nument_map sMap;
	int nElem = ph7_array_count(pArg);
	*pRc = PH7_OK;
	if( nElem % 4 != 0 ){
		*pRc = PH7_VmThrowException(pCtx,"ValueError",
			"%s(): Argument #2 ($map) must have a multiple of 4 elements",zFunc);
		return 0;
	}
	sMap.pCtx = pCtx;
	sMap.zFunc = zFunc;
	sMap.n = 0;
	sMap.rc = PH7_OK;
	sMap.aMap = (sxu32 *)ph7_context_alloc_chunk(pCtx,(unsigned int)((nElem + 1) * sizeof(sxu32)),FALSE,TRUE);
	if( sMap.aMap == 0 ){
		*pRc = PH7_ContextMemoryError(pCtx);
		return 0;
	}
	ph7_array_walk(pArg,MbNumentMapWalker,&sMap);
	if( sMap.rc != PH7_OK ){
		*pRc = sMap.rc;
		return 0;
	}
	*pnMap = sMap.n;
	return sMap.aMap;
}
static void MbNumentAppendAscii(ph7_context *pCtx,SyBlob *pOut,const char *z,int iEnc)
{
	while( *z ){
		MbAppendCode(pCtx,pOut,(sxu32)(unsigned char)*z,iEnc);
		z++;
	}
}
PH7_PRIVATE int PH7_builtin_mb_encode_numericentity_f(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const unsigned char *z;
	int nByte = 0,iEnc,iDec,bHex;
	sxu32 *aMap,nMap = 0,i = 0,nLen,k;
	sxi32 rc;
	SyBlob sOut;
	if( nArg < 2 ){
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	z = (const unsigned char *)ph7_value_to_string(apArg[0],&nByte);
	iEnc = MbEncodingArg(pCtx,nArg > 2 ? apArg[2] : 0,"mb_encode_numericentity",3);
	if( iEnc < 0 ){
		return PH7_OK;
	}
	if( MbEncIsStateful(iEnc) || MbEncIsCell(iEnc) ){
		return MbUtf7Pivot(pCtx,nArg,apArg,2,iEnc,PH7_builtin_mb_encode_numericentity_f,0);
	}
	aMap = MbNumentMap(pCtx,apArg[1],"mb_encode_numericentity",&nMap,&rc);
	if( aMap == 0 ){
		return rc;
	}
	bHex = nArg > 3 && ph7_value_to_bool(apArg[3]);
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	iDec = iEnc;
	i = MbBomStart(z,(sxu32)nByte,&iDec);
	while( i < (sxu32)nByte ){
		sxu32 cp = MbNextCode(&z[i],(sxu32)nByte - i,iDec,&nLen);
		int bConv = 0;
		i += nLen;
		/* an error character goes through the map too, as php's error marker
		 * 0xFFFFFFFF -- a map covering it turns it into an entity -- and only
		 * one no range takes is substituted */
		for( k = 0 ; k + 3 < nMap ; k += 4 ){
			if( cp >= aMap[k] && cp <= aMap[k+1] ){
				char zNum[24];
				sxu32 w = (cp + aMap[k+2]) & aMap[k+3];
				SyBufferFormat(zNum,sizeof(zNum),bHex ? "&#x%X;" : "&#%u;",(unsigned int)w);
				MbNumentAppendAscii(pCtx,&sOut,zNum,iEnc);
				bConv = 1;
				break;
			}
		}
		if( !bConv ){
			if( cp == MB_BAD_CODE ){
				MbSubstAppend(pCtx,&sOut,iEnc,-1);
			}else{
				MbAppendCode(pCtx,&sOut,cp,iEnc);
			}
		}
	}
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
	return PH7_OK;
}
/* php's html_numeric_entity_deconvert: the first range the number lands in once
 * its offset is taken off (no mask on the way back). */
static int MbNumentDeconvert(sxu32 nNum,const sxu32 *aMap,sxu32 nMap,sxu32 *pCp)
{
	sxu32 k;
	for( k = 0 ; k + 3 < nMap ; k += 4 ){
		sxu32 cp = nNum - aMap[k+2];
		if( cp >= aMap[k] && cp <= aMap[k+1] ){
			*pCp = cp;
			return 1;
		}
	}
	return 0;
}
static void MbNumentCopy(ph7_context *pCtx,SyBlob *pOut,const sxu32 *a,sxu32 iFrom,sxu32 iTo,int iEnc)
{
	for( ; iFrom < iTo ; ++iFrom ){
		if( a[iFrom] == MB_BAD_CODE ){
			MbSubstAppend(pCtx,pOut,iEnc,-1);
		}else{
			MbAppendCode(pCtx,pOut,a[iFrom],iEnc);
		}
	}
}
#define MB_IS_DIGIT(c)  ((c) >= '0' && (c) <= '9')
#define MB_IS_XDIGIT(c) (MB_IS_DIGIT(c) || ((c) >= 'a' && (c) <= 'f') || ((c) >= 'A' && (c) <= 'F'))
PH7_PRIVATE int PH7_builtin_mb_decode_numericentity_f(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zIn;
	int nByte = 0,iEnc;
	sxu32 *aMap,nMap = 0,i,n;
	const sxu32 *a;
	mb_text sText;
	sxi32 rc;
	SyBlob sOut;
	if( nArg < 2 ){
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	zIn = ph7_value_to_string(apArg[0],&nByte);
	iEnc = MbEncodingArg(pCtx,nArg > 2 ? apArg[2] : 0,"mb_decode_numericentity",3);
	if( iEnc < 0 ){
		return PH7_OK;
	}
	if( MbEncIsStateful(iEnc) || MbEncIsCell(iEnc) ){
		return MbUtf7Pivot(pCtx,nArg,apArg,2,iEnc,PH7_builtin_mb_decode_numericentity_f,0);
	}
	aMap = MbNumentMap(pCtx,apArg[1],"mb_decode_numericentity",&nMap,&rc);
	if( aMap == 0 ){
		return rc;
	}
	if( (rc = MbTextDecode(pCtx,&sText,zIn,(sxu32)nByte,iEnc,MB_TEXT_BOM)) != PH7_OK ){
		return rc;
	}
	a = sText.aCode;
	n = sText.nChar;
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	/* php's html_numeric_entity_decode, over the whole string at once: an `&`
	 * starts a candidate, `&#` a decimal one of 1-10 digits and `&#x` a hex one
	 * of 1-8, an optional `;` closes one that converts, and anything that does
	 * not convert is copied as written. */
	for( i = 0 ; i < n ; ){
		sxu32 p = i,p2,cp,nNum;
		if( a[i] != '&' ){
			MbNumentCopy(pCtx,&sOut,a,i,i + 1,iEnc);
			i++;
			continue;
		}
		p2 = p + 1;
		if( p2 < n && a[p2] == '#' ){
			p2++;
			if( p2 < n && a[p2] == 'x' ){
				p2++;
				while( p2 < n && MB_IS_XDIGIT(a[p2]) ){
					p2++;
				}
				if( p2 - p < 4 || p2 - p > 11 ){
					MbNumentCopy(pCtx,&sOut,a,p,p2,iEnc);
				}else{
					sxu32 q;
					nNum = 0;
					for( q = p + 3 ; q < p2 ; ++q ){
						sxu32 w = a[q];
						nNum = nNum * 16 + (w <= '9' ? w - '0' : (w >= 'a' ? 10 + w - 'a' : 10 + w - 'A'));
					}
					if( MbNumentDeconvert(nNum,aMap,nMap,&cp) ){
						MbAppendCode(pCtx,&sOut,cp,iEnc);
						if( p2 < n && a[p2] == ';' ){
							p2++;
						}
					}else{
						MbNumentCopy(pCtx,&sOut,a,p,p2,iEnc);
					}
				}
			}else{
				while( p2 < n && MB_IS_DIGIT(a[p2]) ){
					p2++;
				}
				if( p2 - p < 3 || p2 - p > 12 ){
					MbNumentCopy(pCtx,&sOut,a,p,p2,iEnc);
				}else{
					sxu32 q;
					int bBig = 0;
					nNum = 0;
					for( q = p + 2 ; q < p2 ; ++q ){
						if( nNum > 0x19999999u ){
							bBig = 1;
							break;
						}
						nNum = nNum * 10 + (a[q] - '0');
					}
					if( !bBig && MbNumentDeconvert(nNum,aMap,nMap,&cp) ){
						MbAppendCode(pCtx,&sOut,cp,iEnc);
						if( p2 < n && a[p2] == ';' ){
							p2++;
						}
					}else{
						MbNumentCopy(pCtx,&sOut,a,p,p2,iEnc);
					}
				}
			}
		}else{
			MbAppendCode(pCtx,&sOut,'&',iEnc);
		}
		i = p2;
	}
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
	return PH7_OK;
}
#undef MB_IS_DIGIT
#undef MB_IS_XDIGIT

PH7_PRIVATE int PH7_builtin_mb_trim_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_trim(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_mb_internal_encoding_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_internal_encoding(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_mb_substitute_character_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_substitute_character(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_mb_scrub_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_scrub(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_mb_check_encoding_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_check_encoding(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_mb_strwidth_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_strwidth(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_mb_chr_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_chr(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_mb_ord_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_ord(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_mb_detect_encoding_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_detect_encoding(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_mb_detect_order_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_detect_order(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_mb_list_encodings_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_list_encodings(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_mb_encoding_aliases_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_encoding_aliases(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_mb_convert_encoding_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_convert_encoding(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_mb_convert_variables_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_convert_variables(pCtx,nArg,apArg); }
/*
 * string mb_encode_mimeheader(string $string, ?string $charset = null,
 *     ?string $transfer_encoding = null, string $newline = "\r\n", int $indent = 0)
 *
 * php's RFC 2047 encoder, ported: an all-ASCII string with no inner space comes
 * back as it is; otherwise the leading run of space-separated ASCII words is
 * kept as text, folded before column 75, and from the first word that needs it
 * to the end everything is encoded words of at most 74 columns, each holding as
 * many characters as fit. Which characters land on which line depends on php
 * reading its input 90 characters at a time, so that is how this reads it too.
 * A character the charset cannot hold, and an error in the input, are a plain
 * '?' whatever mb_substitute_character() says.
 */
#define MB_MIME_WBUF 90   /* php's MBSTRING_HEADER_ENC_WCHAR_BUFSIZE */
#define MB_MIME_WMIN 5    /* and MBSTRING_MIN_WCHAR_BUFSIZE */
typedef struct mb_mime_src mb_mime_src;
struct mb_mime_src {
	const sxu32 *aW;   /* the whole input, decoded */
	sxu32 nW,iW;
};
/* php's to_wchar(): the next characters, as many as fit. */
static sxu32 MbMimeFill(mb_mime_src *s,sxu32 *aDst,sxu32 nCap)
{
	sxu32 n = s->nW - s->iW;
	if( n > nCap ){
		n = nCap;
	}
	SyMemcpy((const void *)&s->aW[s->iW],(void *)aDst,n * sizeof(sxu32));
	s->iW += n;
	return n;
}
/* php's mime_char_needs_qencode[] as a bit set (digits included: php encodes
 * them), plus its own `> 0x7F || '='` test */
static int MbMimeQNeeds(unsigned char c)
{
	static const sxu32 aNeeds[4] = { 0xFFFFFFFFu, 0xDFFF53FDu, 0xF8000001u, 0xF8000001u };
	return c > 0x7F || c == '=' || ((aNeeds[c >> 5] >> (c & 31)) & 1);
}
static sxu64 MbMimeEncodedSize(SyBlob *pTmp,int bB64)
{
	const unsigned char *z = (const unsigned char *)SyBlobData(pTmp);
	sxu32 i,n = SyBlobLength(pTmp);
	sxu64 nOut = 0;
	if( bB64 ){
		return ((sxu64)n + 2) / 3 * 4;
	}
	for( i = 0 ; i < n ; i++ ){
		nOut += MbMimeQNeeds(z[i]) ? 3 : 1;
	}
	return nOut;
}
/* The transfer encoding of pTmp's bytes onto pOut; pTmp is emptied. */
static void MbMimeTransfer(SyBlob *pTmp,SyBlob *pOut,int bB64)
{
	static const char zB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	static const char zHex[] = "0123456789ABCDEF";
	const unsigned char *z = (const unsigned char *)SyBlobData(pTmp);
	sxu32 i = 0,n = SyBlobLength(pTmp);
	char a[4];
	if( bB64 ){
		for( ; n - i >= 3 ; i += 3 ){
			sxu32 b = ((sxu32)z[i] << 16) | ((sxu32)z[i+1] << 8) | z[i+2];
			a[0] = zB64[(b >> 18) & 0x3F]; a[1] = zB64[(b >> 12) & 0x3F];
			a[2] = zB64[(b >> 6) & 0x3F];  a[3] = zB64[b & 0x3F];
			SyBlobAppend(pOut,a,4);
		}
		if( n - i == 1 ){
			a[0] = zB64[(z[i] >> 2) & 0x3F]; a[1] = zB64[(z[i] & 0x3) << 4]; a[2] = '='; a[3] = '=';
			SyBlobAppend(pOut,a,4);
		}else if( n - i == 2 ){
			sxu32 b = ((sxu32)z[i] << 8) | z[i+1];
			a[0] = zB64[(b >> 10) & 0x3F]; a[1] = zB64[(b >> 4) & 0x3F]; a[2] = zB64[(b & 0xF) << 2]; a[3] = '=';
			SyBlobAppend(pOut,a,4);
		}
	}else{
		for( ; i < n ; i++ ){
			if( MbMimeQNeeds(z[i]) ){
				a[0] = '='; a[1] = zHex[(z[i] >> 4) & 0xF]; a[2] = zHex[z[i] & 0xF];
				SyBlobAppend(pOut,a,3);
			}else{
				SyBlobAppend(pOut,&z[i],1);
			}
		}
	}
	SyBlobReset(pTmp);
}
/* php's from_wchar() into the charset, errors and the unrepresentable as '?';
 * a stateful charset (ISO-2022-JP, JIS) keeps its shift in *piState */
static void MbMimeEmit(SyBlob *pTmp,const sxu32 *aW,sxu32 n,int idOut,int *piState)
{
	sxu32 i;
	mb_jis_out sJis;
	if( idOut == MB_ENC_CP50220 && n > 0 ){
		/* CP50220's katakana fold, over this chunk's characters */
		SyBlob sW;
		sxu32 *aF;
		SyBlobInit(&sW,pTmp->pAllocator);
		for( i = 0 ; i < n ; i++ ){
			unsigned char zU[4];
			zU[0] = (unsigned char)(aW[i] >> 24); zU[1] = (unsigned char)(aW[i] >> 16);
			zU[2] = (unsigned char)(aW[i] >> 8); zU[3] = (unsigned char)aW[i];
			SyBlobAppend(&sW,zU,4);
		}
		n = MbCp50220Fold(&sW);
		aF = (sxu32 *)SyMemBackendAlloc(pTmp->pAllocator,(n ? n : 1) * sizeof(sxu32));
		if( aF ){
			const unsigned char *w = (const unsigned char *)SyBlobData(&sW);
			for( i = 0 ; i < n ; i++ ){
				aF[i] = (sxu32)w[4*i] << 24 | (sxu32)w[4*i+1] << 16 | (sxu32)w[4*i+2] << 8 | w[4*i+3];
			}
			MbMimeEmit(pTmp,aF,n,MB_ENC_CP50221,piState);
			SyMemBackendFree(pTmp->pAllocator,aF);
		}
		SyBlobRelease(&sW);
		return;
	}
	sJis.pOut = pTmp;
	sJis.iEnc = idOut;
	sJis.iState = *piState;
#ifdef PH7_ENABLE_JIS
	if( MbEncIsMob(idOut) ){
		mb_mob_out o;
		int st = *piState == MB_JS_ASCII ? 0 : *piState;
		o.pCtx = 0; o.pOut = pTmp; o.iEnc = idOut; o.iMode = MB_SUBST_CHAR; o.iRepl = '?';
		MbMobEncode(&o,aW,n,0,&st);
		*piState = st ? st : MB_JS_ASCII;
		return;
	}
	if( idOut == MB_ENC_SJISMAC ){
		/* php's writer and its wait, '?' for an error (the driver's ASCII
		 * state is no wait) */
		int st = *piState == MB_JS_ASCII ? 0 : *piState;
		MbMacEncode(0,pTmp,aW,n,0,&st);
		*piState = st ? st : MB_JS_ASCII;
		return;
	}
	if( idOut == MB_ENC_ISO2022JP2004 ){
		/* php's encoder holds a base that ends the chunk in its state, for the
		 * mark the next chunk may start with; its end flush writes it alone */
		sxu32 h = (sxu32)sJis.iState >> 8;
		sJis.iState &= 0xFF;
		i = 0;
		for(;;){
			sxu32 cp;
			if( h ){
				cp = h;
				h = 0;
			}else if( i < n ){
				cp = aW[i++];
			}else{
				break;
			}
			if( cp != MB_BAD_CODE && MbJ2004IsBase(cp) ){
				int L;
				if( i >= n ){
					sJis.iState |= (int)(cp << 8);
					break;
				}
				L = MbJ2004Pair(cp,aW[i]);
				if( L >= 0 ){
					MbJis2022Put(&sJis,MB_J4_CELL | (sxu32)L);
					i++;
					continue;
				}
			}
			if( cp == MB_BAD_CODE || !MbEncHolds(idOut,cp) ){
				cp = '?';
			}
			MbJis2022Put(&sJis,cp);
		}
		*piState = sJis.iState;
		return;
	}
#endif
	for( i = 0 ; i < n ; i++ ){
		sxu32 cp = aW[i];
		if( cp == MB_BAD_CODE || !MbEncHolds(idOut,cp) ){
			cp = '?';
		}
#ifdef PH7_ENABLE_JIS
		if( idOut == MB_ENC_ISO2022JPKDDI ){
			sxu32 v = MbKjGlue(aW,i,n);
			if( v ){
				MbJis2022Put(&sJis,MB_J4_CELL | v);
				i++;
				continue;
			}
		}
#endif
		if( MbEncIsShifted(idOut) ){
			MbJis2022Put(&sJis,cp);
		}else{
#ifdef PH7_ENABLE_JIS
			if( MbEncIsJ2004(idOut) && i + 1 < n && aW[i] != MB_BAD_CODE ){
				int L = MbJ2004Pair(aW[i],aW[i + 1]);
				if( L >= 0 ){
					unsigned char z[4];
					SyBlobAppend(pTmp,z,(sxu32)MbJ2004Bytes(L,idOut,z));
					i++;
					continue;
				}
			}
#endif
			MbEncodeRaw(pTmp,cp,idOut);
		}
	}
	*piState = sJis.iState;
}
/* ...and the bytes that return a stateful charset to ASCII (none for others) */
static void MbMimeFlush(SyBlob *pTmp,int idOut,int *piState)
{
#ifdef PH7_ENABLE_JIS
	if( idOut == MB_ENC_SJISMAC ){
		int st = *piState == MB_JS_ASCII ? 0 : *piState;
		MbMacEncode(0,pTmp,0,0,1,&st);
		*piState = MB_JS_ASCII;
		return;
	}
	if( MbEncIsMob(idOut) ){
		mb_mob_out o;
		int st = *piState == MB_JS_ASCII ? 0 : *piState;
		o.pCtx = 0; o.pOut = pTmp; o.iEnc = idOut; o.iMode = MB_SUBST_CHAR; o.iRepl = '?';
		MbMobEncode(&o,0,0,1,&st);
		*piState = MB_JS_ASCII;
		return;
	}
#endif
	if( MbEncIsShifted(idOut) ){
		mb_jis_out sJis;
		sJis.pOut = pTmp;
		sJis.iEnc = idOut;
		sJis.iState = *piState;
		MbJis2022Close(&sJis);
		*piState = sJis.iState;
	}
}
static void MbMimeNewline(SyBlob *pOut,const char *zLf,int nLf)
{
	SyBlobAppend(pOut,zLf,(sxu32)nLf);
	SyBlobAppend(pOut," ",1);
}
static void MbMimeEncode(ph7_vm *pVm,SyBlob *pOut,mb_mime_src *s,int idOut,const char *zMime,
	int bB64,const char *zLf,int nLf,sxi64 iIndent)
{
	sxu32 aBuf[MB_MIME_WBUF];
	sxu32 p = 0,e = 0,iWord,nOffset = 0,n;
	sxu32 nMime = (sxu32)SyStrlen(zMime);
	sxu64 nLineStart = 0,nSpace;
	SyBlob sTmp;
	char zHead[3];
	int iState = MB_JS_ASCII;   /* a stateful charset's shift, across words */
	/* Plain ASCII words as long as possible; once one needs encoding, the rest
	 * of the string is encoded words. */
	while( s->iW < s->nW ){
		e = nOffset + MbMimeFill(s,&aBuf[nOffset],MB_MIME_WBUF - nOffset);
		p = 0;
		iWord = 0;
		while( p < e && aBuf[p] == ' ' && (p - iWord) <= 74 ){
			p++;   /* no line break for the spaces a word starts with */
		}
		while( p < e ){
			sxu32 w = aBuf[p++];
			if( w < 0x20 || w > 0x7E || w == '?' || w == '=' || w == '_' || (w == ' ' && (p - iWord) > 74) ){
feed_and_mime_encode:
				if( (sxu64)SyBlobLength(pOut) - nLineStart + (sxu64)iIndent + nMime > 55 ){
					MbMimeNewline(pOut,zLf,nLf);
					iIndent = 0;
					nLineStart = SyBlobLength(pOut);
				}else if( SyBlobLength(pOut) > 0 ){
					SyBlobAppend(pOut," ",1);
				}
				p = iWord;   /* encoding starts with this word */
				goto mime_encoding_needed;
			}else if( w == ' ' ){
				if( (sxu64)SyBlobLength(pOut) - nLineStart + (p - iWord) + (sxu64)iIndent > 75 ){
					MbMimeNewline(pOut,zLf,nLf);
					iIndent = 0;
					nLineStart = SyBlobLength(pOut);
				}else if( SyBlobLength(pOut) > 0 ){
					SyBlobAppend(pOut," ",1);
				}
				for( ; iWord < p - 1 ; iWord++ ){
					char c = (char)(aBuf[iWord] & 0xFF);
					SyBlobAppend(pOut,&c,1);
				}
				iWord++;
				while( p < e && aBuf[p] == ' ' ){
					p++;
				}
			}
		}
		if( s->iW < s->nW ){
			/* the unfinished word goes to the front and is read again -- unless it
			 * is so long that nothing more would fit beside it */
			if( iWord < MB_MIME_WMIN ){
				goto feed_and_mime_encode;
			}
			nOffset = e - iWord;
			if( nOffset ){
				memmove(aBuf,&aBuf[iWord],nOffset * sizeof(sxu32));
			}
		}else{
			if( iWord < e && SyBlobLength(pOut) > 0 ){
				if( (sxu64)SyBlobLength(pOut) - nLineStart + (p - iWord) + (sxu64)iIndent > 74 ){
					MbMimeNewline(pOut,zLf,nLf);
				}else{
					SyBlobAppend(pOut," ",1);
				}
			}
			for( ; iWord < e ; iWord++ ){
				char c = (char)(aBuf[iWord] & 0xFF);
				SyBlobAppend(pOut,&c,1);
			}
		}
	}
	return;
mime_encoding_needed:
	SyBlobInit(&sTmp,&pVm->sAllocator);
	zHead[0] = '?'; zHead[1] = bB64 ? 'B' : 'Q'; zHead[2] = '?';
	nOffset = e - p;
	if( MB_MIME_WBUF - nOffset < MB_MIME_WMIN ){
		goto start_new_line;
	}
	memmove(aBuf,&aBuf[p],nOffset * sizeof(sxu32));
	for(;;){
		e = nOffset + MbMimeFill(s,&aBuf[nOffset],MB_MIME_WBUF - nOffset);
		p = 0;
start_new_line:
		SyBlobAppend(pOut,"=?",2);
		SyBlobAppend(pOut,zMime,nMime);
		SyBlobAppend(pOut,zHead,3);
		n = 12;
		/* php's size_t arithmetic, wrap included */
		nSpace = (sxu64)(73 - iIndent) - ((sxu64)SyBlobLength(pOut) - nLineStart);
		for(;;){
			sxu32 nTmpPos = SyBlobLength(&sTmp),nTmpPos2;
			int iState0 = iState,iState2;
			if( n > e - p ){
				n = e - p;
			}
			MbMimeEmit(&sTmp,&aBuf[p],n,idOut,&iState);
			/* a stateful charset's way back to ASCII counts toward the line,
			 * and is taken back off while more may still fit */
			nTmpPos2 = SyBlobLength(&sTmp);
			iState2 = iState;
			MbMimeFlush(&sTmp,idOut,&iState);
			if( MbMimeEncodedSize(&sTmp,bB64) <= nSpace || (n == 1 && nTmpPos == 0) ){
				p += n;
				if( p == e ){
					MbMimeTransfer(&sTmp,pOut,bB64);
					SyBlobAppend(pOut,"?=",2);
					SyBlobRelease(&sTmp);
					return;
				}
				sTmp.nByte = nTmpPos2;
				iState = iState2;
			}else{
				sTmp.nByte = nTmpPos;   /* too many: back up */
				iState = iState0;
				if( n == 1 ){
					/* exactly what fits: close this word, start a line */
					MbMimeFlush(&sTmp,idOut,&iState);
					MbMimeTransfer(&sTmp,pOut,bB64);
					iState = MB_JS_ASCII;
					SyBlobAppend(pOut,"?=",2);
					iIndent = 0;   /* the indent is the first line's alone */
					if( s->iW < s->nW || p < e ){
						MbMimeNewline(pOut,zLf,nLf);
						nLineStart = SyBlobLength(pOut);
						nOffset = e - p;
						if( s->iW < s->nW && MB_MIME_WBUF - nOffset >= MB_MIME_WMIN ){
							memmove(aBuf,&aBuf[p],nOffset * sizeof(sxu32));
							break;   /* refill */
						}
						goto start_new_line;
					}
					SyBlobRelease(&sTmp);
					return;
				}
				n = (n >> 1) > 1 ? (n >> 1) : 1;
			}
		}
	}
}
/* the name an encoded word carries for each charset this engine models */
static const char * MbMimeName(int iName)
{
	if( aMbEncName[iName].iEnc == MB_ENC_ASCII ){
		return aMbEncName[iName].zName[0] == '7' ? "7bit" : "US-ASCII";
	}
#ifdef PH7_ENABLE_JIS
	if( aMbEncName[iName].iEnc == MB_ENC_SJIS || MbEncIsCp932(aMbEncName[iName].iEnc) || aMbEncName[iName].iEnc == MB_ENC_SJIS2004 || aMbEncName[iName].iEnc == MB_ENC_SJISMAC || MbEncIsMobSjis(aMbEncName[iName].iEnc) ){
		return "Shift_JIS";
	}
	if( MbEncIsU8m(aMbEncName[iName].iEnc) ){
		return "UTF-8";
	}
	if( aMbEncName[iName].iEnc == MB_ENC_EUCCN ){
		return "CN-GB";
	}
	if( MbEncIsBig5(aMbEncName[iName].iEnc) ){
		return "BIG5";
	}
	if( aMbEncName[iName].iEnc == MB_ENC_JIS || aMbEncName[iName].iEnc == MB_ENC_ISO2022JPMS || MbEncIsCp5022x(aMbEncName[iName].iEnc) || aMbEncName[iName].iEnc == MB_ENC_ISO2022JPKDDI ){
		return "ISO-2022-JP";
	}
	if( aMbEncName[iName].iEnc == MB_ENC_HZ ){
		return "HZ-GB-2312";
	}
	if( aMbEncName[iName].iEnc == MB_ENC_EUCJPWIN || aMbEncName[iName].iEnc == MB_ENC_EUCJP2004 ){
		return "EUC-JP";
	}
#endif
	return aMbEncName[iName].zName;
}
/*
 * The encoder proper: zIn (in idIn) as RFC 2047 header text in the charset
 * aMbEncName[iNameOut], appended to pOut -- unchanged when it is ASCII with no
 * inner space, nothing for an empty input.
 */
static void MbMimeHeaderEncode(ph7_vm *pVm,SyBlob *pOut,const unsigned char *zIn,int nIn,int idIn,
	int iNameOut,int bB64,const char *zLf,int nLf,sxi64 iIndent)
{
	SyBlob sW;
	mb_mime_src sSrc;
	sxu32 i,nLen;
	if( nIn < 1 ){
		return;
	}
	if( iIndent < 0 || iIndent >= 74 ){
		iIndent = 0;
	}
	/* the input, as characters */
	SyBlobInit(&sW,&pVm->sAllocator);
	i = MbBomStart(zIn,(sxu32)nIn,&idIn);
	while( i < (sxu32)nIn ){
		sxu32 cp = MbNextCode(&zIn[i],(sxu32)nIn - i,idIn,&nLen);
		i += nLen;
		SyBlobAppend(&sW,&cp,sizeof(cp));
	}
	sSrc.aW = (const sxu32 *)SyBlobData(&sW);
	sSrc.nW = SyBlobLength(&sW) / sizeof(sxu32);
	sSrc.iW = 0;
	/* ASCII with no inner space passes through untouched */
	{
		sxu32 k = 0;
		while( k < sSrc.nW && sSrc.aW[k] == ' ' ){
			k++;
		}
		for( ; k < sSrc.nW ; k++ ){
			sxu32 w = sSrc.aW[k];
			if( w < 0x21 || w > 0x7E || w == '=' || w == '?' || w == '_' ){
				break;
			}
		}
		if( k >= sSrc.nW ){
			SyBlobRelease(&sW);
			SyBlobAppend(pOut,zIn,(sxu32)nIn);
			return;
		}
	}
	MbMimeEncode(pVm,pOut,&sSrc,aMbEncName[iNameOut].iEnc,MbMimeName(iNameOut),bB64,zLf,nLf,iIndent);
	SyBlobRelease(&sW);
}
static int PH7_builtin_mb_encode_mimeheader(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	const unsigned char *zIn;
	const char *zLf = "\r\n";
	int nIn,nLf = 2,bB64 = 1,iName = -1;
	sxi64 iIndent = 0;
	sxu32 i;
	if( nArg < 1 ){
		return PH7_OK; /* the declared signature's count screen already spoke */
	}
	zIn = (const unsigned char *)ph7_value_to_string(apArg[0],&nIn);
	if( nArg > 1 ){
		/* php reads $charset as a plain string: an explicit null is "", which
		 * names no encoding (the ValueError), not "use the language's" */
		const char *zCs;
		int nCs;
		zCs = ph7_value_to_string(apArg[1],&nCs);
		iName = MbEncodingNameId(zCs,nCs);
		if( iName < 0 ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"mb_encode_mimeheader(): Argument #2 ($charset) must be a valid encoding, \"%.*s\" given",nCs,zCs);
		}
		if( aMbEncName[iName].iEnc == MB_ENC_UTF7IMAP ){
			/* an encoding with no MIME name (php: and Quoted-Printable, which
			 * is gone here with the deprecated encodings) */
			return PH7_VmThrowException(pCtx,"ValueError",
				"mb_encode_mimeheader(): Argument #2 ($charset) \"%.*s\" cannot be used for MIME header encoding",nCs,zCs);
		}
	}else{
		/* the language's mail charset and header encoding */
		const char *zLang = pVm->zMbLanguage ? pVm->zMbLanguage : "neutral";
		for( i = 0 ; i < SX_ARRAYSIZE(aMbLanguage) ; i++ ){
			if( SyStrlen(aMbLanguage[i].zName) == SyStrlen(zLang)
			 && SyMemcmp(aMbLanguage[i].zName,zLang,SyStrlen(zLang)) == 0 ){
				iName = MbEncodingNameId(aMbLanguage[i].zMailCharset,(int)SyStrlen(aMbLanguage[i].zMailCharset));
				if( aMbLanguage[i].zMailHeader[0] == 'Q' || aMbLanguage[i].zMailHeader[0] == 'q' ){
					bB64 = 0;
				}
				break;
			}
		}
		if( iName < 0 ){
			/* a mail charset this engine does not model (ISO-2022-JP, KOI8-R, ...) */
			iName = MbEncodingNameId("UTF-8",5);
		}
	}
	if( nArg > 2 && !ph7_value_is_null(apArg[2]) ){
		int nT;
		const char *zT = ph7_value_to_string(apArg[2],&nT);
		if( nT > 0 && (zT[0] == 'Q' || zT[0] == 'q') ){
			bB64 = 0;
		}
	}
	if( nArg > 3 ){
		zLf = ph7_value_to_string(apArg[3],&nLf);
		if( nLf > 8 ){
			nLf = 8;
		}
		for( i = 0 ; i < (sxu32)nLf ; i++ ){
			if( zLf[i] == 0 ){
				nLf = (int)i;   /* php's legacy: a NUL ends the newline */
				break;
			}
		}
	}
	if( nArg > 4 ){
		iIndent = ph7_value_to_int64(apArg[4]);
	}
	{
		SyBlob sOut;
		SyBlobInit(&sOut,&pVm->sAllocator);
		MbMimeHeaderEncode(pVm,&sOut,zIn,nIn,aMbEncName[pVm->iMbEncoding].iEnc,iName,bB64,zLf,nLf,iIndent);
		ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
		SyBlobRelease(&sOut);
	}
	return PH7_OK;
}
/*
 * php's _php_mbstr_parse_mail_headers(), as written: a state machine that reads
 * `Name: value` lines -- folded continuations included -- into lower-cased names
 * and their values. mb_send_mail() only asks it three names, so it answers the
 * three values it found (an absent one is a null pointer; a later line of the
 * same name replaces an earlier one, as php's hash update does).
 */
typedef struct MbMailHdrs MbMailHdrs;
struct MbMailHdrs {
	SyBlob sType,sEnc;     /* content-type, content-transfer-encoding */
	int bType,bEnc,bMime;  /* ...found, and mime-version found */
};
static void MbMailHdrStore(MbMailHdrs *p,const char *zName,sxu32 nName,const char *zVal,sxu32 nVal)
{
	if( nName == 12 && SyStrnicmp(zName,"content-type",12) == 0 ){
		SyBlobReset(&p->sType);
		SyBlobAppend(&p->sType,zVal,nVal);
		p->bType = 1;
	}else if( nName == 25 && SyStrnicmp(zName,"content-transfer-encoding",25) == 0 ){
		SyBlobReset(&p->sEnc);
		SyBlobAppend(&p->sEnc,zVal,nVal);
		p->bEnc = 1;
	}else if( nName == 12 && SyStrnicmp(zName,"mime-version",12) == 0 ){
		p->bMime = 1;
	}
}
static void MbMailParseHeaders(MbMailHdrs *p,const char *zStr,sxu32 nStr)
{
	const char *ps = zStr;
	sxu32 icnt = nStr;
	int state = 0,crlf_state = -1;
	const char *token = 0;
	sxu32 token_pos = 0;
	const char *zName = 0,*zVal = 0;
	sxu32 nName = 0,nVal = 0;
	int bName = 0,bVal = 0;
	while( icnt > 0 ){
		switch( *ps ){
		case ':':
			if( crlf_state == 1 ){
				token_pos++;
			}
			if( state == 0 || state == 1 ){
				if( token && token_pos > 0 ){
					zName = token; nName = token_pos; bName = 1;
				}
				state = 2;
			}else{
				token_pos++;
			}
			crlf_state = 0;
			break;
		case '\n':
			if( crlf_state == -1 ){
				goto out;
			}
			crlf_state = -1;
			break;
		case '\r':
			if( crlf_state == 1 ){
				token_pos++;
			}else{
				crlf_state = 1;
			}
			break;
		case ' ': case '\t':
			if( crlf_state == -1 ){
				if( state == 3 ){
					state = 4;   /* continuing from the previous line */
				}else{
					state = 5;   /* simply skipping this new line */
				}
			}else{
				if( crlf_state == 1 ){
					token_pos++;
				}
				if( state == 1 || state == 3 ){
					token_pos++;
				}
			}
			crlf_state = 0;
			break;
		default:
			switch( state ){
			case 0:
				token = ps;
				token_pos = 0;
				state = 1;
				break;
			case 2:
				if( crlf_state != -1 ){
					token = ps;
					token_pos = 0;
					state = 3;
					break;
				}
				/* fall through */
			case 3:
				if( crlf_state == -1 ){
					if( token && token_pos > 0 ){
						zVal = token; nVal = token_pos; bVal = 1;
					}
					if( bName && bVal ){
						MbMailHdrStore(p,zName,nName,zVal,nVal);
					}
					bName = bVal = 0;
					token = ps;
					token_pos = 0;
					state = 1;
				}
				break;
			case 4:
				token_pos++;
				state = 3;
				break;
			}
			if( crlf_state == 1 ){
				token_pos++;
			}
			token_pos++;
			crlf_state = 0;
			break;
		}
		ps++;
		icnt--;
	}
out:
	if( state == 2 ){
		token = "";
		token_pos = 0;
		state = 3;
	}
	if( state == 3 ){
		if( token && token_pos > 0 ){
			zVal = token; nVal = token_pos; bVal = 1;
		}
		if( bName && bVal ){
			MbMailHdrStore(p,zName,nName,zVal,nVal);
		}
	}
}
/* The body in the transfer encoding: base64 in 76-column CRLF lines, 7bit with
 * every byte past 0x7F a '?', 8bit as it is. */
static void MbMailBodyEncode(SyBlob *pIn,SyBlob *pOut,int iBody)
{
	static const char zB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	const unsigned char *z = (const unsigned char *)SyBlobData(pIn);
	sxu32 i,n = SyBlobLength(pIn),nCol = 0;
	char a[4];
	if( iBody == 0 ){
		for( i = 0 ; i + 3 <= n ; i += 3 ){
			sxu32 b = ((sxu32)z[i] << 16) | ((sxu32)z[i+1] << 8) | z[i+2];
			if( nCol >= 76 ){
				SyBlobAppend(pOut,"\r\n",2);
				nCol = 0;
			}
			a[0] = zB64[(b >> 18) & 0x3F]; a[1] = zB64[(b >> 12) & 0x3F];
			a[2] = zB64[(b >> 6) & 0x3F];  a[3] = zB64[b & 0x3F];
			SyBlobAppend(pOut,a,4);
			nCol += 4;
		}
		if( i < n ){
			sxu32 b = (sxu32)z[i] << 16;
			if( i + 1 < n ){
				b |= (sxu32)z[i+1] << 8;
			}
			if( nCol >= 76 ){
				SyBlobAppend(pOut,"\r\n",2);
			}
			a[0] = zB64[(b >> 18) & 0x3F]; a[1] = zB64[(b >> 12) & 0x3F];
			a[2] = (i + 1 < n) ? zB64[(b >> 6) & 0x3F] : '=';
			a[3] = '=';
			SyBlobAppend(pOut,a,4);
		}
	}else if( iBody == 7 ){
		for( i = 0 ; i < n ; i++ ){
			char c = z[i] > 0x7F ? '?' : (char)z[i];
			SyBlobAppend(pOut,&c,1);
		}
	}else{
		SyBlobAppend(pOut,z,n);
	}
}
/*
 * bool mb_send_mail(string $to, string $subject, string $message,
 *                   array|string $additional_headers = [], ?string $additional_params = null)
 *
 * mail() with MIME: the subject becomes encoded words and the body is converted
 * to the language's mail charset (or the charset a Content-Type header names)
 * and sent in its body transfer encoding (or the Content-Transfer-Encoding a
 * header names: base64, 7bit or 8bit, anything else 8bit with php's warning),
 * with MIME-Version, Content-Type and Content-Transfer-Encoding added unless the
 * headers already have them. A charset this engine does not model is php's
 * "Unsupported charset" warning and ASCII; so is a language whose mail charset
 * it does not model, which falls back to UTF-8 and BASE64.
 */
static int PH7_builtin_mb_send_mail(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	const char *zLineSep;
	const unsigned char *zSubject;
	const char *zMessage;
	int nSubject,nMessage,i,bB64Head = 1,iBody = 0 /* base64 */,iTran = -1,bOk;
	SyBlob sTo,sHdr,sSubj,sConv,sBody,sAll,sExtra;
	MbMailHdrs sParsed;
	sxi32 rc;
	if( nArg < 3 ){
		return PH7_OK; /* the declared signature's count screen already spoke */
	}
	for( i = 0 ; i < 3 ; i++ ){
		static const char *const azName[] = { "to", "subject", "message" };
		const char *z;
		int n;
		z = ph7_value_to_string(apArg[i],&n);
		if( n > 0 && SyByteFind(z,(sxu32)n,0,0) == SXRET_OK ){
			return PH7_VmThrowException(pCtx,"ValueError","mb_send_mail(): Argument #%d ($%s) must not contain any null bytes",
				i + 1,azName[i]);
		}
	}
	if( nArg > 4 && !ph7_value_is_null(apArg[4]) ){
		const char *z;
		int n;
		z = ph7_value_to_string(apArg[4],&n);
		if( n > 0 && SyByteFind(z,(sxu32)n,0,0) == SXRET_OK ){
			return PH7_VmThrowException(pCtx,"ValueError","mb_send_mail(): Argument #5 ($additional_params) must not contain any null bytes");
		}
	}
	/* the language's mail charset and header and body encodings */
	{
		const char *zLang = pVm->zMbLanguage ? pVm->zMbLanguage : "neutral";
		sxu32 k;
		for( k = 0 ; k < SX_ARRAYSIZE(aMbLanguage) ; k++ ){
			if( SyStrlen(aMbLanguage[k].zName) == SyStrlen(zLang)
			 && SyMemcmp(aMbLanguage[k].zName,zLang,SyStrlen(zLang)) == 0 ){
				iTran = MbEncodingNameId(aMbLanguage[k].zMailCharset,(int)SyStrlen(aMbLanguage[k].zMailCharset));
				bB64Head = aMbLanguage[k].zMailHeader[0] == 'B';
				iBody = aMbLanguage[k].zMailBody[0] == 'B' ? 0 : aMbLanguage[k].zMailBody[0] - '0';
				if( iTran < 0 ){
					/* a mail charset this engine does not model: UTF-8 and BASE64 */
					bB64Head = 1;
					iBody = 0;
				}
				break;
			}
		}
		if( iTran < 0 ){
			iTran = MbEncodingNameId("UTF-8",5);
		}
	}
	SyBlobInit(&sHdr,&pVm->sAllocator);
	if( nArg > 3 ){
		if( ph7_value_is_array(apArg[3]) ){
			rc = PH7_MailBuildHeaders(pCtx,apArg[3],&sHdr);
			if( rc != PH7_OK ){
				SyBlobRelease(&sHdr);
				return rc;
			}
		}else{
			const char *z;
			int n;
			z = ph7_value_to_string(apArg[3],&n);
			if( n > 0 && SyByteFind(z,(sxu32)n,0,0) == SXRET_OK ){
				SyBlobRelease(&sHdr);
				return PH7_VmThrowException(pCtx,"ValueError",
					"mb_send_mail(): Argument #4 ($additional_headers) must not contain any null bytes");
			}
			while( n > 0 && (z[n-1] == ' ' || z[n-1] == '\t' || z[n-1] == '\n' || z[n-1] == '\r'
			       || z[n-1] == '\v' || z[n-1] == 0) ){
				n--;
			}
			SyBlobAppend(&sHdr,z,(sxu32)n);
		}
	}
	SyBlobInit(&sParsed.sType,&pVm->sAllocator);
	SyBlobInit(&sParsed.sEnc,&pVm->sAllocator);
	sParsed.bType = sParsed.bEnc = sParsed.bMime = 0;
	if( SyBlobLength(&sHdr) > 0 ){
		MbMailParseHeaders(&sParsed,(const char *)SyBlobData(&sHdr),SyBlobLength(&sHdr));
	}
	if( sParsed.bType ){
		/* `...; charset=X` names the charset the body travels in */
		const char *z = (const char *)SyBlobData(&sParsed.sType);
		sxu32 n = SyBlobLength(&sParsed.sType),k = 0;
		while( k < n && z[k] != ';' ){
			k++;
		}
		if( k < n ){
			k++;
			while( k < n && (z[k] == ' ' || z[k] == '\t') ){
				k++;
			}
			if( k < n ){
				/* php_strtok_r(p, "= "), then (NULL, "= \"") */
				sxu32 nNameStart = k,nNameEnd;
				while( k < n && z[k] != '=' && z[k] != ' ' ){
					k++;
				}
				nNameEnd = k;
				if( nNameEnd - nNameStart == 7 && SyStrnicmp(&z[nNameStart],"charset",7) == 0 ){
					sxu32 nCsStart,nCsEnd;
					int iCs;
					while( k < n && (z[k] == '=' || z[k] == ' ' || z[k] == '"') ){
						k++;
					}
					nCsStart = k;
					while( k < n && z[k] != '=' && z[k] != ' ' && z[k] != '"' ){
						k++;
					}
					nCsEnd = k;
					iCs = nCsEnd > nCsStart ? MbEncodingNameId(&z[nCsStart],(int)(nCsEnd - nCsStart)) : iTran;
					if( iCs < 0 ){
						ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
							"Unsupported charset \"%.*s\" - will be regarded as ascii",(int)(nCsEnd - nCsStart),&z[nCsStart]);
						iCs = MbEncodingNameId("ASCII",5);
					}
					iTran = iCs;
				}
			}
		}
	}
	if( sParsed.bEnc ){
		const char *z = (const char *)SyBlobData(&sParsed.sEnc);
		sxu32 n = SyBlobLength(&sParsed.sEnc);
		int iName = MbEncodingNameId(z,(int)n);
		if( n == 6 && SyStrnicmp(z,"base64",6) == 0 ){
			iBody = 0;
		}else if( n == 4 && SyStrnicmp(z,"7bit",4) == 0 ){
			iBody = 7;
		}else if( iName >= 0 && SyStrlen(aMbEncName[iName].zName) == 4
		       && SyStrnicmp(aMbEncName[iName].zName,"8bit",4) == 0 ){
			iBody = 8;
		}else{
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
				"Unsupported transfer encoding \"%.*s\" - will be regarded as 8bit",(int)n,z);
			iBody = 8;
		}
	}
	SyBlobInit(&sTo,&pVm->sAllocator);
	{
		const char *z;
		int n;
		z = ph7_value_to_string(apArg[0],&n);
		PH7_MailCleanField(z,(sxu32)n,&sTo);
	}
	zLineSep = PH7_VmIniGetBool(pVm,"mail.mixed_lf_and_crlf",0) ? "\n" : "\r\n";
	/* the subject, as encoded words in the transfer charset */
	zSubject = (const unsigned char *)ph7_value_to_string(apArg[1],&nSubject);
	SyBlobInit(&sSubj,&pVm->sAllocator);
	MbMimeHeaderEncode(pVm,&sSubj,zSubject,nSubject,aMbEncName[pVm->iMbEncoding].iEnc,iTran,bB64Head,
		zLineSep,(int)SyStrlen(zLineSep),(sxi64)(sizeof("Subject: [PHP-jp nnnnnnnn]") - 1 + SyStrlen(zLineSep)));
	SyBlobNullAppend(&sSubj);
	/* the body: converted, '?' for what cannot be, then transfer-encoded */
	zMessage = ph7_value_to_string(apArg[2],&nMessage);
	SyBlobInit(&sConv,&pVm->sAllocator);
	MbMimeAppend(&sConv,(const unsigned char *)zMessage,(sxu32)nMessage,aMbEncName[pVm->iMbEncoding].iEnc,
		aMbEncName[iTran].iEnc);
	SyBlobInit(&sBody,&pVm->sAllocator);
	MbMailBodyEncode(&sConv,&sBody,iBody);
	SyBlobNullAppend(&sBody);
	/* the headers: the caller's, then whichever of the three MIME ones are missing */
	SyBlobInit(&sAll,&pVm->sAllocator);
	{
		sxu32 n = SyBlobLength(&sHdr);
		const char *z = (const char *)SyBlobData(&sHdr);
		if( n > 0 ){
			if( z[n-1] == '\n' ){
				n--;
			}
			if( n > 0 && z[n-1] == '\r' ){
				n--;
			}
			SyBlobAppend(&sAll,z,n);
		}
		if( !sParsed.bMime ){
			if( SyBlobLength(&sAll) > 0 ){
				SyBlobAppend(&sAll,zLineSep,(sxu32)SyStrlen(zLineSep));
			}
			SyBlobAppend(&sAll,"MIME-Version: 1.0",17);
		}
		if( !sParsed.bType ){
			if( SyBlobLength(&sAll) > 0 ){
				SyBlobAppend(&sAll,zLineSep,(sxu32)SyStrlen(zLineSep));
			}
			SyBlobAppend(&sAll,"Content-Type: text/plain; charset=",34);
			SyBlobAppend(&sAll,MbMimeName(iTran),(sxu32)SyStrlen(MbMimeName(iTran)));
		}
		if( !sParsed.bEnc ){
			const char *zEnc = iBody == 0 ? "BASE64" : iBody == 7 ? "7bit" : "8bit";
			if( SyBlobLength(&sAll) > 0 ){
				SyBlobAppend(&sAll,zLineSep,(sxu32)SyStrlen(zLineSep));
			}
			SyBlobAppend(&sAll,"Content-Transfer-Encoding: ",27);
			SyBlobAppend(&sAll,zEnc,(sxu32)SyStrlen(zEnc));
		}
	}
	SyBlobInit(&sExtra,&pVm->sAllocator);
	{
		const char *z = "";
		int n = 0;
		if( nArg > 4 && !ph7_value_is_null(apArg[4]) ){
			z = ph7_value_to_string(apArg[4],&n);
		}
		PH7_MailExtraParams(pVm,z,n,&sExtra);
	}
	bOk = PH7_MailDeliver(pCtx,(const char *)SyBlobData(&sTo),(const char *)SyBlobData(&sSubj),
		(const char *)SyBlobData(&sBody),(int)SyBlobLength(&sBody),&sAll,
		(const char *)SyBlobData(&sExtra),SyBlobLength(&sExtra));
	SyBlobRelease(&sTo);
	SyBlobRelease(&sHdr);
	SyBlobRelease(&sSubj);
	SyBlobRelease(&sConv);
	SyBlobRelease(&sBody);
	SyBlobRelease(&sAll);
	SyBlobRelease(&sExtra);
	SyBlobRelease(&sParsed.sType);
	SyBlobRelease(&sParsed.sEnc);
	ph7_result_bool(pCtx,bOk);
	return PH7_OK;
}
/*
 * string mb_output_handler(string $string, int $status)
 *
 * The output handler that converts a response from the internal encoding to
 * the HTTP output encoding. Nothing happens when that encoding is "pass".
 * The first chunk (PHP_OUTPUT_HANDLER_START) decides whether this response is
 * converted at all: when its Content-Type matches
 * mbstring.http_output_conv_mimetypes -- or when it has none yet, so the
 * default one applies -- and the conversion stays on until the last chunk
 * (PHP_OUTPUT_HANDLER_END). A chunk outside that window passes through.
 * Converting substitutes and counts as mb_convert_encoding() does.
 */
static int MbOutputMimeConverts(ph7_context *pCtx,SyBlob *pMime)
{
	ph7_vm *pVm = pCtx->pVm;
	SyString sType;
	SyBlob sPat;
	int bMatch = 0;
	/* php's SG(sapi_headers).mimetype: the first Content-Type set, in every SAPI */
	SyStringInitFromBuf(&sType,SyBlobData(&pVm->sSapiMimeType),SyBlobLength(&pVm->sSapiMimeType));
	if( sType.nByte == 0 ){
		if( pVm->bContentTypeSet ){
			return 0;
		}
		/* php's send_default_content_type: the default type, converted */
		PH7_VmIniGetStr(pVm,"default_mimetype",pMime);
		if( SyBlobLength(pMime) == 0 ){
			SyBlobAppend(pMime,"text/html",sizeof("text/html")-1);
		}
		return 1;
	}
	SyBlobInit(&sPat,&pVm->sAllocator);
	PH7_VmIniGetStr(pVm,"mbstring.http_output_conv_mimetypes",&sPat);
	if( SyBlobLength(&sPat) == 0 ){
		SyBlobRelease(&sPat);
		return 0;
	}
#ifdef PH7_ENABLE_PCRE
	{
		/* php compiles it case-insensitively (Oniguruma, Perl syntax) */
		SyBlob sFull;
		const char *z = (const char *)SyBlobData(&sPat);
		sxu32 k;
		SyBlobInit(&sFull,&pVm->sAllocator);
		SyBlobAppend(&sFull,"/",1);
		for( k = 0 ; k < SyBlobLength(&sPat) ; k++ ){
			if( z[k] == '/' ){
				SyBlobAppend(&sFull,"\\",1);
			}
			SyBlobAppend(&sFull,&z[k],1);
		}
		SyBlobAppend(&sFull,"/i",2);
		if( PH7_PcreMatchQuiet(pCtx,(const char *)SyBlobData(&sFull),(int)SyBlobLength(&sFull),
			sType.zString,(int)sType.nByte,&bMatch) != SXRET_OK ){
			bMatch = 0;
		}
		SyBlobRelease(&sFull);
	}
#else
	/* no regex engine in this build: php's default list, by prefix */
	bMatch = (sType.nByte >= 5 && SyStrnicmp(sType.zString,"text/",5) == 0)
		|| (sType.nByte >= 21 && SyStrnicmp(sType.zString,"application/xhtml+xml",21) == 0);
#endif
	SyBlobRelease(&sPat);
	if( bMatch ){
		/* the type without its parameters */
		sxu32 k = 0;
		while( k < sType.nByte && sType.zString[k] != ';' ){
			k++;
		}
		SyBlobAppend(pMime,sType.zString,k);
	}
	return bMatch;
}
static int PH7_builtin_mb_output_handler(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	const char *zIn;
	int nIn;
	sxi64 iStatus;
	SyBlob sOut;
	if( nArg < 2 ){
		return PH7_OK; /* the declared signature's count screen already spoke */
	}
	zIn = ph7_value_to_string(apArg[0],&nIn);
	iStatus = ph7_value_to_int64(apArg[1]);
	if( pVm->iMbHttpOutput == MB_NAME_PASS ){
		ph7_result_string(pCtx,zIn,nIn);
		return PH7_OK;
	}
	if( iStatus & 0x01 /* PHP_OUTPUT_HANDLER_START */ ){
		SyBlob sMime;
		SyBlobInit(&sMime,&pVm->sAllocator);
		if( MbOutputMimeConverts(pCtx,&sMime) ){
			const char *zCharset = MbPreferredMimeName(pVm->iMbHttpOutput);
			if( zCharset && !PH7_VmObInHandler(pVm) ){
				/* Called outside an output handler, php sets the response's
				 * Content-Type to the type with the output encoding's charset --
				 * through the SAPI header layer, so once output has begun that
				 * is its headers-sent warning. */
				SyBlob sLine;
				SyBlobInit(&sLine,&pVm->sAllocator);
				SyBlobFormat(&sLine,"Content-Type: %.*s; charset=%s",
					(int)SyBlobLength(&sMime),(const char *)SyBlobData(&sMime),zCharset);
				PH7_VmHeaderLine(pCtx,(const char *)SyBlobData(&sLine),(int)SyBlobLength(&sLine),1,0);
				SyBlobRelease(&sLine);
			}
			pVm->bMbOutconv = 1;
		}
		SyBlobRelease(&sMime);
	}
	if( !pVm->bMbOutconv ){
		ph7_result_string(pCtx,zIn,nIn);
		return PH7_OK;
	}
	SyBlobInit(&sOut,&pVm->sAllocator);
	MbConvertBuffer(pCtx,&sOut,zIn,(sxu32)nIn,aMbEncName[pVm->iMbEncoding].iEnc,aMbEncName[pVm->iMbHttpOutput].iEnc);
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
	if( iStatus & 0x08 /* PHP_OUTPUT_HANDLER_END */ ){
		pVm->bMbOutconv = 0;
	}
	return PH7_OK;
}
PH7_PRIVATE int PH7_builtin_mb_decode_mimeheader_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_decode_mimeheader(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_mb_convert_kana_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_convert_kana(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_mb_output_handler_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_output_handler(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_mb_send_mail_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_send_mail(pCtx,nArg,apArg); }
PH7_PRIVATE int PH7_builtin_mb_encode_mimeheader_f(ph7_context *pCtx,int nArg,ph7_value **apArg){ return PH7_builtin_mb_encode_mimeheader(pCtx,nArg,apArg); }

/* The regex family (vm_pcre.c) needs the encoding table this file owns: it must
 * resolve mb_regex_encoding()'s argument by exactly the names mb_internal_encoding()
 * takes, answer the canonical spelling back, and know whether the framing it landed
 * on is UTF-8 -- the one PCRE2 can be told about. */
PH7_PRIVATE int PH7_MbEncodingLookup(const char *z,int n){ return MbEncodingNameId(z,n); }
PH7_PRIVATE const char * PH7_MbEncodingCanonical(int iNameId){ return MbEncodingName(iNameId); }
PH7_PRIVATE int PH7_MbEncodingIsUtf8(int iNameId)
{
	if( iNameId < 0 || iNameId >= (int)SX_ARRAYSIZE(aMbEncName) ){
		return 1;
	}
	return aMbEncName[iNameId].iEnc == MB_ENC_UTF8;
}
/* php_mb_check_encoding() under an encoding named by its name-table id: what
 * the mbregex family asks of each pattern and subject before it uses one */
PH7_PRIVATE int PH7_MbBufferValid(const char *z,sxu32 n,int iNameId)
{
	int iEnc = MB_ENC_UTF8;
	if( iNameId >= 0 && iNameId < (int)SX_ARRAYSIZE(aMbEncName) ){
		iEnc = aMbEncName[iNameId].iEnc;
	}
	return MbBufferIsValid(z,n,iEnc);
}
/* One character of z[0..n-1] under an encoding named by its name-table id, as
 * a code point (*pLen bytes), or 0xFFFFFFFF for bytes that are none: the
 * regex family decodes UTF-16/32 and the single-byte encodings with it. Only
 * stateless encodings may be asked. */
PH7_PRIVATE sxu32 PH7_MbDecodeAt(const char *z,sxu32 n,int iNameId,sxu32 *pLen)
{
	int iEnc = MB_ENC_UTF8;
	if( iNameId >= 0 && iNameId < (int)SX_ARRAYSIZE(aMbEncName) ){
		iEnc = aMbEncName[iNameId].iEnc;
	}
	return MbNextCode((const unsigned char *)z,n,iEnc,pLen);
}

#endif /* PH7_DISABLE_BUILTIN_FUNC */
