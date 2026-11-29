/**
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#ifdef PH7_ENABLE_LIBXML
#include "ph7int.h"
#include <libxml/tree.h>
#include <libxml/valid.h>

/* Defined beside the DOM's own namespace bookkeeping: a binding the ENGINE
 * minted to name something, which no attribute map lists. */
PH7_PRIVATE void PH7_DomNsMarkUnspelt(xmlNsPtr pNs);
PH7_PRIVATE xmlNsPtr PH7_DomNsForParsedAttr(xmlNodePtr pAttr,const char *zUri,const char *zPrefix);

/*
 * The named character references: the HTML Standard's table (its published
 * entities.json, 2231 names -- the HTML Living Standard, (c) WHATWG, CC BY
 * 4.0), which is lexbor's and so php's.  A name is
 * stored with its `;` when it has one; the 106 legacy names are there a second
 * time without it, which is what lets `&amp b` and `&notit;` decode.  Two
 * code points for the handful that expand to a pair (`&ngE;` is U+2267
 * U+0338), the second 0 otherwise.  Sorted bytewise, so a lookup -- whole name
 * or prefix -- is a binary search.
 */
static const struct { const char *zName; sxu32 cp; sxu32 cp2; } aHtml5Ent[] = {
	{"AElig",0x00C6,0x0},{"AElig;",0x00C6,0x0},{"AMP",0x0026,0x0},{"AMP;",0x0026,0x0},
	{"Aacute",0x00C1,0x0},{"Aacute;",0x00C1,0x0},{"Abreve;",0x0102,0x0},{"Acirc",0x00C2,0x0},
	{"Acirc;",0x00C2,0x0},{"Acy;",0x0410,0x0},{"Afr;",0x1D504,0x0},{"Agrave",0x00C0,0x0},
	{"Agrave;",0x00C0,0x0},{"Alpha;",0x0391,0x0},{"Amacr;",0x0100,0x0},{"And;",0x2A53,0x0},
	{"Aogon;",0x0104,0x0},{"Aopf;",0x1D538,0x0},{"ApplyFunction;",0x2061,0x0},{"Aring",0x00C5,0x0},
	{"Aring;",0x00C5,0x0},{"Ascr;",0x1D49C,0x0},{"Assign;",0x2254,0x0},{"Atilde",0x00C3,0x0},
	{"Atilde;",0x00C3,0x0},{"Auml",0x00C4,0x0},{"Auml;",0x00C4,0x0},{"Backslash;",0x2216,0x0},
	{"Barv;",0x2AE7,0x0},{"Barwed;",0x2306,0x0},{"Bcy;",0x0411,0x0},{"Because;",0x2235,0x0},
	{"Bernoullis;",0x212C,0x0},{"Beta;",0x0392,0x0},{"Bfr;",0x1D505,0x0},{"Bopf;",0x1D539,0x0},
	{"Breve;",0x02D8,0x0},{"Bscr;",0x212C,0x0},{"Bumpeq;",0x224E,0x0},{"CHcy;",0x0427,0x0},
	{"COPY",0x00A9,0x0},{"COPY;",0x00A9,0x0},{"Cacute;",0x0106,0x0},{"Cap;",0x22D2,0x0},
	{"CapitalDifferentialD;",0x2145,0x0},{"Cayleys;",0x212D,0x0},{"Ccaron;",0x010C,0x0},
	{"Ccedil",0x00C7,0x0},{"Ccedil;",0x00C7,0x0},{"Ccirc;",0x0108,0x0},{"Cconint;",0x2230,0x0},
	{"Cdot;",0x010A,0x0},{"Cedilla;",0x00B8,0x0},{"CenterDot;",0x00B7,0x0},{"Cfr;",0x212D,0x0},
	{"Chi;",0x03A7,0x0},{"CircleDot;",0x2299,0x0},{"CircleMinus;",0x2296,0x0},
	{"CirclePlus;",0x2295,0x0},{"CircleTimes;",0x2297,0x0},
	{"ClockwiseContourIntegral;",0x2232,0x0},{"CloseCurlyDoubleQuote;",0x201D,0x0},
	{"CloseCurlyQuote;",0x2019,0x0},{"Colon;",0x2237,0x0},{"Colone;",0x2A74,0x0},
	{"Congruent;",0x2261,0x0},{"Conint;",0x222F,0x0},{"ContourIntegral;",0x222E,0x0},
	{"Copf;",0x2102,0x0},{"Coproduct;",0x2210,0x0},{"CounterClockwiseContourIntegral;",0x2233,0x0},
	{"Cross;",0x2A2F,0x0},{"Cscr;",0x1D49E,0x0},{"Cup;",0x22D3,0x0},{"CupCap;",0x224D,0x0},
	{"DD;",0x2145,0x0},{"DDotrahd;",0x2911,0x0},{"DJcy;",0x0402,0x0},{"DScy;",0x0405,0x0},
	{"DZcy;",0x040F,0x0},{"Dagger;",0x2021,0x0},{"Darr;",0x21A1,0x0},{"Dashv;",0x2AE4,0x0},
	{"Dcaron;",0x010E,0x0},{"Dcy;",0x0414,0x0},{"Del;",0x2207,0x0},{"Delta;",0x0394,0x0},
	{"Dfr;",0x1D507,0x0},{"DiacriticalAcute;",0x00B4,0x0},{"DiacriticalDot;",0x02D9,0x0},
	{"DiacriticalDoubleAcute;",0x02DD,0x0},{"DiacriticalGrave;",0x0060,0x0},
	{"DiacriticalTilde;",0x02DC,0x0},{"Diamond;",0x22C4,0x0},{"DifferentialD;",0x2146,0x0},
	{"Dopf;",0x1D53B,0x0},{"Dot;",0x00A8,0x0},{"DotDot;",0x20DC,0x0},{"DotEqual;",0x2250,0x0},
	{"DoubleContourIntegral;",0x222F,0x0},{"DoubleDot;",0x00A8,0x0},
	{"DoubleDownArrow;",0x21D3,0x0},{"DoubleLeftArrow;",0x21D0,0x0},
	{"DoubleLeftRightArrow;",0x21D4,0x0},{"DoubleLeftTee;",0x2AE4,0x0},
	{"DoubleLongLeftArrow;",0x27F8,0x0},{"DoubleLongLeftRightArrow;",0x27FA,0x0},
	{"DoubleLongRightArrow;",0x27F9,0x0},{"DoubleRightArrow;",0x21D2,0x0},
	{"DoubleRightTee;",0x22A8,0x0},{"DoubleUpArrow;",0x21D1,0x0},{"DoubleUpDownArrow;",0x21D5,0x0},
	{"DoubleVerticalBar;",0x2225,0x0},{"DownArrow;",0x2193,0x0},{"DownArrowBar;",0x2913,0x0},
	{"DownArrowUpArrow;",0x21F5,0x0},{"DownBreve;",0x0311,0x0},{"DownLeftRightVector;",0x2950,0x0},
	{"DownLeftTeeVector;",0x295E,0x0},{"DownLeftVector;",0x21BD,0x0},
	{"DownLeftVectorBar;",0x2956,0x0},{"DownRightTeeVector;",0x295F,0x0},
	{"DownRightVector;",0x21C1,0x0},{"DownRightVectorBar;",0x2957,0x0},{"DownTee;",0x22A4,0x0},
	{"DownTeeArrow;",0x21A7,0x0},{"Downarrow;",0x21D3,0x0},{"Dscr;",0x1D49F,0x0},
	{"Dstrok;",0x0110,0x0},{"ENG;",0x014A,0x0},{"ETH",0x00D0,0x0},{"ETH;",0x00D0,0x0},
	{"Eacute",0x00C9,0x0},{"Eacute;",0x00C9,0x0},{"Ecaron;",0x011A,0x0},{"Ecirc",0x00CA,0x0},
	{"Ecirc;",0x00CA,0x0},{"Ecy;",0x042D,0x0},{"Edot;",0x0116,0x0},{"Efr;",0x1D508,0x0},
	{"Egrave",0x00C8,0x0},{"Egrave;",0x00C8,0x0},{"Element;",0x2208,0x0},{"Emacr;",0x0112,0x0},
	{"EmptySmallSquare;",0x25FB,0x0},{"EmptyVerySmallSquare;",0x25AB,0x0},{"Eogon;",0x0118,0x0},
	{"Eopf;",0x1D53C,0x0},{"Epsilon;",0x0395,0x0},{"Equal;",0x2A75,0x0},{"EqualTilde;",0x2242,0x0},
	{"Equilibrium;",0x21CC,0x0},{"Escr;",0x2130,0x0},{"Esim;",0x2A73,0x0},{"Eta;",0x0397,0x0},
	{"Euml",0x00CB,0x0},{"Euml;",0x00CB,0x0},{"Exists;",0x2203,0x0},{"ExponentialE;",0x2147,0x0},
	{"Fcy;",0x0424,0x0},{"Ffr;",0x1D509,0x0},{"FilledSmallSquare;",0x25FC,0x0},
	{"FilledVerySmallSquare;",0x25AA,0x0},{"Fopf;",0x1D53D,0x0},{"ForAll;",0x2200,0x0},
	{"Fouriertrf;",0x2131,0x0},{"Fscr;",0x2131,0x0},{"GJcy;",0x0403,0x0},{"GT",0x003E,0x0},
	{"GT;",0x003E,0x0},{"Gamma;",0x0393,0x0},{"Gammad;",0x03DC,0x0},{"Gbreve;",0x011E,0x0},
	{"Gcedil;",0x0122,0x0},{"Gcirc;",0x011C,0x0},{"Gcy;",0x0413,0x0},{"Gdot;",0x0120,0x0},
	{"Gfr;",0x1D50A,0x0},{"Gg;",0x22D9,0x0},{"Gopf;",0x1D53E,0x0},{"GreaterEqual;",0x2265,0x0},
	{"GreaterEqualLess;",0x22DB,0x0},{"GreaterFullEqual;",0x2267,0x0},
	{"GreaterGreater;",0x2AA2,0x0},{"GreaterLess;",0x2277,0x0},{"GreaterSlantEqual;",0x2A7E,0x0},
	{"GreaterTilde;",0x2273,0x0},{"Gscr;",0x1D4A2,0x0},{"Gt;",0x226B,0x0},{"HARDcy;",0x042A,0x0},
	{"Hacek;",0x02C7,0x0},{"Hat;",0x005E,0x0},{"Hcirc;",0x0124,0x0},{"Hfr;",0x210C,0x0},
	{"HilbertSpace;",0x210B,0x0},{"Hopf;",0x210D,0x0},{"HorizontalLine;",0x2500,0x0},
	{"Hscr;",0x210B,0x0},{"Hstrok;",0x0126,0x0},{"HumpDownHump;",0x224E,0x0},
	{"HumpEqual;",0x224F,0x0},{"IEcy;",0x0415,0x0},{"IJlig;",0x0132,0x0},{"IOcy;",0x0401,0x0},
	{"Iacute",0x00CD,0x0},{"Iacute;",0x00CD,0x0},{"Icirc",0x00CE,0x0},{"Icirc;",0x00CE,0x0},
	{"Icy;",0x0418,0x0},{"Idot;",0x0130,0x0},{"Ifr;",0x2111,0x0},{"Igrave",0x00CC,0x0},
	{"Igrave;",0x00CC,0x0},{"Im;",0x2111,0x0},{"Imacr;",0x012A,0x0},{"ImaginaryI;",0x2148,0x0},
	{"Implies;",0x21D2,0x0},{"Int;",0x222C,0x0},{"Integral;",0x222B,0x0},
	{"Intersection;",0x22C2,0x0},{"InvisibleComma;",0x2063,0x0},{"InvisibleTimes;",0x2062,0x0},
	{"Iogon;",0x012E,0x0},{"Iopf;",0x1D540,0x0},{"Iota;",0x0399,0x0},{"Iscr;",0x2110,0x0},
	{"Itilde;",0x0128,0x0},{"Iukcy;",0x0406,0x0},{"Iuml",0x00CF,0x0},{"Iuml;",0x00CF,0x0},
	{"Jcirc;",0x0134,0x0},{"Jcy;",0x0419,0x0},{"Jfr;",0x1D50D,0x0},{"Jopf;",0x1D541,0x0},
	{"Jscr;",0x1D4A5,0x0},{"Jsercy;",0x0408,0x0},{"Jukcy;",0x0404,0x0},{"KHcy;",0x0425,0x0},
	{"KJcy;",0x040C,0x0},{"Kappa;",0x039A,0x0},{"Kcedil;",0x0136,0x0},{"Kcy;",0x041A,0x0},
	{"Kfr;",0x1D50E,0x0},{"Kopf;",0x1D542,0x0},{"Kscr;",0x1D4A6,0x0},{"LJcy;",0x0409,0x0},
	{"LT",0x003C,0x0},{"LT;",0x003C,0x0},{"Lacute;",0x0139,0x0},{"Lambda;",0x039B,0x0},
	{"Lang;",0x27EA,0x0},{"Laplacetrf;",0x2112,0x0},{"Larr;",0x219E,0x0},{"Lcaron;",0x013D,0x0},
	{"Lcedil;",0x013B,0x0},{"Lcy;",0x041B,0x0},{"LeftAngleBracket;",0x27E8,0x0},
	{"LeftArrow;",0x2190,0x0},{"LeftArrowBar;",0x21E4,0x0},{"LeftArrowRightArrow;",0x21C6,0x0},
	{"LeftCeiling;",0x2308,0x0},{"LeftDoubleBracket;",0x27E6,0x0},
	{"LeftDownTeeVector;",0x2961,0x0},{"LeftDownVector;",0x21C3,0x0},
	{"LeftDownVectorBar;",0x2959,0x0},{"LeftFloor;",0x230A,0x0},{"LeftRightArrow;",0x2194,0x0},
	{"LeftRightVector;",0x294E,0x0},{"LeftTee;",0x22A3,0x0},{"LeftTeeArrow;",0x21A4,0x0},
	{"LeftTeeVector;",0x295A,0x0},{"LeftTriangle;",0x22B2,0x0},{"LeftTriangleBar;",0x29CF,0x0},
	{"LeftTriangleEqual;",0x22B4,0x0},{"LeftUpDownVector;",0x2951,0x0},
	{"LeftUpTeeVector;",0x2960,0x0},{"LeftUpVector;",0x21BF,0x0},{"LeftUpVectorBar;",0x2958,0x0},
	{"LeftVector;",0x21BC,0x0},{"LeftVectorBar;",0x2952,0x0},{"Leftarrow;",0x21D0,0x0},
	{"Leftrightarrow;",0x21D4,0x0},{"LessEqualGreater;",0x22DA,0x0},{"LessFullEqual;",0x2266,0x0},
	{"LessGreater;",0x2276,0x0},{"LessLess;",0x2AA1,0x0},{"LessSlantEqual;",0x2A7D,0x0},
	{"LessTilde;",0x2272,0x0},{"Lfr;",0x1D50F,0x0},{"Ll;",0x22D8,0x0},{"Lleftarrow;",0x21DA,0x0},
	{"Lmidot;",0x013F,0x0},{"LongLeftArrow;",0x27F5,0x0},{"LongLeftRightArrow;",0x27F7,0x0},
	{"LongRightArrow;",0x27F6,0x0},{"Longleftarrow;",0x27F8,0x0},
	{"Longleftrightarrow;",0x27FA,0x0},{"Longrightarrow;",0x27F9,0x0},{"Lopf;",0x1D543,0x0},
	{"LowerLeftArrow;",0x2199,0x0},{"LowerRightArrow;",0x2198,0x0},{"Lscr;",0x2112,0x0},
	{"Lsh;",0x21B0,0x0},{"Lstrok;",0x0141,0x0},{"Lt;",0x226A,0x0},{"Map;",0x2905,0x0},
	{"Mcy;",0x041C,0x0},{"MediumSpace;",0x205F,0x0},{"Mellintrf;",0x2133,0x0},{"Mfr;",0x1D510,0x0},
	{"MinusPlus;",0x2213,0x0},{"Mopf;",0x1D544,0x0},{"Mscr;",0x2133,0x0},{"Mu;",0x039C,0x0},
	{"NJcy;",0x040A,0x0},{"Nacute;",0x0143,0x0},{"Ncaron;",0x0147,0x0},{"Ncedil;",0x0145,0x0},
	{"Ncy;",0x041D,0x0},{"NegativeMediumSpace;",0x200B,0x0},{"NegativeThickSpace;",0x200B,0x0},
	{"NegativeThinSpace;",0x200B,0x0},{"NegativeVeryThinSpace;",0x200B,0x0},
	{"NestedGreaterGreater;",0x226B,0x0},{"NestedLessLess;",0x226A,0x0},{"NewLine;",0x000A,0x0},
	{"Nfr;",0x1D511,0x0},{"NoBreak;",0x2060,0x0},{"NonBreakingSpace;",0x00A0,0x0},
	{"Nopf;",0x2115,0x0},{"Not;",0x2AEC,0x0},{"NotCongruent;",0x2262,0x0},
	{"NotCupCap;",0x226D,0x0},{"NotDoubleVerticalBar;",0x2226,0x0},{"NotElement;",0x2209,0x0},
	{"NotEqual;",0x2260,0x0},{"NotEqualTilde;",0x2242,0x338},{"NotExists;",0x2204,0x0},
	{"NotGreater;",0x226F,0x0},{"NotGreaterEqual;",0x2271,0x0},
	{"NotGreaterFullEqual;",0x2267,0x338},{"NotGreaterGreater;",0x226B,0x338},
	{"NotGreaterLess;",0x2279,0x0},{"NotGreaterSlantEqual;",0x2A7E,0x338},
	{"NotGreaterTilde;",0x2275,0x0},{"NotHumpDownHump;",0x224E,0x338},
	{"NotHumpEqual;",0x224F,0x338},{"NotLeftTriangle;",0x22EA,0x0},
	{"NotLeftTriangleBar;",0x29CF,0x338},{"NotLeftTriangleEqual;",0x22EC,0x0},
	{"NotLess;",0x226E,0x0},{"NotLessEqual;",0x2270,0x0},{"NotLessGreater;",0x2278,0x0},
	{"NotLessLess;",0x226A,0x338},{"NotLessSlantEqual;",0x2A7D,0x338},{"NotLessTilde;",0x2274,0x0},
	{"NotNestedGreaterGreater;",0x2AA2,0x338},{"NotNestedLessLess;",0x2AA1,0x338},
	{"NotPrecedes;",0x2280,0x0},{"NotPrecedesEqual;",0x2AAF,0x338},
	{"NotPrecedesSlantEqual;",0x22E0,0x0},{"NotReverseElement;",0x220C,0x0},
	{"NotRightTriangle;",0x22EB,0x0},{"NotRightTriangleBar;",0x29D0,0x338},
	{"NotRightTriangleEqual;",0x22ED,0x0},{"NotSquareSubset;",0x228F,0x338},
	{"NotSquareSubsetEqual;",0x22E2,0x0},{"NotSquareSuperset;",0x2290,0x338},
	{"NotSquareSupersetEqual;",0x22E3,0x0},{"NotSubset;",0x2282,0x20D2},
	{"NotSubsetEqual;",0x2288,0x0},{"NotSucceeds;",0x2281,0x0},{"NotSucceedsEqual;",0x2AB0,0x338},
	{"NotSucceedsSlantEqual;",0x22E1,0x0},{"NotSucceedsTilde;",0x227F,0x338},
	{"NotSuperset;",0x2283,0x20D2},{"NotSupersetEqual;",0x2289,0x0},{"NotTilde;",0x2241,0x0},
	{"NotTildeEqual;",0x2244,0x0},{"NotTildeFullEqual;",0x2247,0x0},{"NotTildeTilde;",0x2249,0x0},
	{"NotVerticalBar;",0x2224,0x0},{"Nscr;",0x1D4A9,0x0},{"Ntilde",0x00D1,0x0},
	{"Ntilde;",0x00D1,0x0},{"Nu;",0x039D,0x0},{"OElig;",0x0152,0x0},{"Oacute",0x00D3,0x0},
	{"Oacute;",0x00D3,0x0},{"Ocirc",0x00D4,0x0},{"Ocirc;",0x00D4,0x0},{"Ocy;",0x041E,0x0},
	{"Odblac;",0x0150,0x0},{"Ofr;",0x1D512,0x0},{"Ograve",0x00D2,0x0},{"Ograve;",0x00D2,0x0},
	{"Omacr;",0x014C,0x0},{"Omega;",0x03A9,0x0},{"Omicron;",0x039F,0x0},{"Oopf;",0x1D546,0x0},
	{"OpenCurlyDoubleQuote;",0x201C,0x0},{"OpenCurlyQuote;",0x2018,0x0},{"Or;",0x2A54,0x0},
	{"Oscr;",0x1D4AA,0x0},{"Oslash",0x00D8,0x0},{"Oslash;",0x00D8,0x0},{"Otilde",0x00D5,0x0},
	{"Otilde;",0x00D5,0x0},{"Otimes;",0x2A37,0x0},{"Ouml",0x00D6,0x0},{"Ouml;",0x00D6,0x0},
	{"OverBar;",0x203E,0x0},{"OverBrace;",0x23DE,0x0},{"OverBracket;",0x23B4,0x0},
	{"OverParenthesis;",0x23DC,0x0},{"PartialD;",0x2202,0x0},{"Pcy;",0x041F,0x0},
	{"Pfr;",0x1D513,0x0},{"Phi;",0x03A6,0x0},{"Pi;",0x03A0,0x0},{"PlusMinus;",0x00B1,0x0},
	{"Poincareplane;",0x210C,0x0},{"Popf;",0x2119,0x0},{"Pr;",0x2ABB,0x0},{"Precedes;",0x227A,0x0},
	{"PrecedesEqual;",0x2AAF,0x0},{"PrecedesSlantEqual;",0x227C,0x0},{"PrecedesTilde;",0x227E,0x0},
	{"Prime;",0x2033,0x0},{"Product;",0x220F,0x0},{"Proportion;",0x2237,0x0},
	{"Proportional;",0x221D,0x0},{"Pscr;",0x1D4AB,0x0},{"Psi;",0x03A8,0x0},{"QUOT",0x0022,0x0},
	{"QUOT;",0x0022,0x0},{"Qfr;",0x1D514,0x0},{"Qopf;",0x211A,0x0},{"Qscr;",0x1D4AC,0x0},
	{"RBarr;",0x2910,0x0},{"REG",0x00AE,0x0},{"REG;",0x00AE,0x0},{"Racute;",0x0154,0x0},
	{"Rang;",0x27EB,0x0},{"Rarr;",0x21A0,0x0},{"Rarrtl;",0x2916,0x0},{"Rcaron;",0x0158,0x0},
	{"Rcedil;",0x0156,0x0},{"Rcy;",0x0420,0x0},{"Re;",0x211C,0x0},{"ReverseElement;",0x220B,0x0},
	{"ReverseEquilibrium;",0x21CB,0x0},{"ReverseUpEquilibrium;",0x296F,0x0},{"Rfr;",0x211C,0x0},
	{"Rho;",0x03A1,0x0},{"RightAngleBracket;",0x27E9,0x0},{"RightArrow;",0x2192,0x0},
	{"RightArrowBar;",0x21E5,0x0},{"RightArrowLeftArrow;",0x21C4,0x0},{"RightCeiling;",0x2309,0x0},
	{"RightDoubleBracket;",0x27E7,0x0},{"RightDownTeeVector;",0x295D,0x0},
	{"RightDownVector;",0x21C2,0x0},{"RightDownVectorBar;",0x2955,0x0},{"RightFloor;",0x230B,0x0},
	{"RightTee;",0x22A2,0x0},{"RightTeeArrow;",0x21A6,0x0},{"RightTeeVector;",0x295B,0x0},
	{"RightTriangle;",0x22B3,0x0},{"RightTriangleBar;",0x29D0,0x0},
	{"RightTriangleEqual;",0x22B5,0x0},{"RightUpDownVector;",0x294F,0x0},
	{"RightUpTeeVector;",0x295C,0x0},{"RightUpVector;",0x21BE,0x0},
	{"RightUpVectorBar;",0x2954,0x0},{"RightVector;",0x21C0,0x0},{"RightVectorBar;",0x2953,0x0},
	{"Rightarrow;",0x21D2,0x0},{"Ropf;",0x211D,0x0},{"RoundImplies;",0x2970,0x0},
	{"Rrightarrow;",0x21DB,0x0},{"Rscr;",0x211B,0x0},{"Rsh;",0x21B1,0x0},
	{"RuleDelayed;",0x29F4,0x0},{"SHCHcy;",0x0429,0x0},{"SHcy;",0x0428,0x0},{"SOFTcy;",0x042C,0x0},
	{"Sacute;",0x015A,0x0},{"Sc;",0x2ABC,0x0},{"Scaron;",0x0160,0x0},{"Scedil;",0x015E,0x0},
	{"Scirc;",0x015C,0x0},{"Scy;",0x0421,0x0},{"Sfr;",0x1D516,0x0},{"ShortDownArrow;",0x2193,0x0},
	{"ShortLeftArrow;",0x2190,0x0},{"ShortRightArrow;",0x2192,0x0},{"ShortUpArrow;",0x2191,0x0},
	{"Sigma;",0x03A3,0x0},{"SmallCircle;",0x2218,0x0},{"Sopf;",0x1D54A,0x0},{"Sqrt;",0x221A,0x0},
	{"Square;",0x25A1,0x0},{"SquareIntersection;",0x2293,0x0},{"SquareSubset;",0x228F,0x0},
	{"SquareSubsetEqual;",0x2291,0x0},{"SquareSuperset;",0x2290,0x0},
	{"SquareSupersetEqual;",0x2292,0x0},{"SquareUnion;",0x2294,0x0},{"Sscr;",0x1D4AE,0x0},
	{"Star;",0x22C6,0x0},{"Sub;",0x22D0,0x0},{"Subset;",0x22D0,0x0},{"SubsetEqual;",0x2286,0x0},
	{"Succeeds;",0x227B,0x0},{"SucceedsEqual;",0x2AB0,0x0},{"SucceedsSlantEqual;",0x227D,0x0},
	{"SucceedsTilde;",0x227F,0x0},{"SuchThat;",0x220B,0x0},{"Sum;",0x2211,0x0},{"Sup;",0x22D1,0x0},
	{"Superset;",0x2283,0x0},{"SupersetEqual;",0x2287,0x0},{"Supset;",0x22D1,0x0},
	{"THORN",0x00DE,0x0},{"THORN;",0x00DE,0x0},{"TRADE;",0x2122,0x0},{"TSHcy;",0x040B,0x0},
	{"TScy;",0x0426,0x0},{"Tab;",0x0009,0x0},{"Tau;",0x03A4,0x0},{"Tcaron;",0x0164,0x0},
	{"Tcedil;",0x0162,0x0},{"Tcy;",0x0422,0x0},{"Tfr;",0x1D517,0x0},{"Therefore;",0x2234,0x0},
	{"Theta;",0x0398,0x0},{"ThickSpace;",0x205F,0x200A},{"ThinSpace;",0x2009,0x0},
	{"Tilde;",0x223C,0x0},{"TildeEqual;",0x2243,0x0},{"TildeFullEqual;",0x2245,0x0},
	{"TildeTilde;",0x2248,0x0},{"Topf;",0x1D54B,0x0},{"TripleDot;",0x20DB,0x0},
	{"Tscr;",0x1D4AF,0x0},{"Tstrok;",0x0166,0x0},{"Uacute",0x00DA,0x0},{"Uacute;",0x00DA,0x0},
	{"Uarr;",0x219F,0x0},{"Uarrocir;",0x2949,0x0},{"Ubrcy;",0x040E,0x0},{"Ubreve;",0x016C,0x0},
	{"Ucirc",0x00DB,0x0},{"Ucirc;",0x00DB,0x0},{"Ucy;",0x0423,0x0},{"Udblac;",0x0170,0x0},
	{"Ufr;",0x1D518,0x0},{"Ugrave",0x00D9,0x0},{"Ugrave;",0x00D9,0x0},{"Umacr;",0x016A,0x0},
	{"UnderBar;",0x005F,0x0},{"UnderBrace;",0x23DF,0x0},{"UnderBracket;",0x23B5,0x0},
	{"UnderParenthesis;",0x23DD,0x0},{"Union;",0x22C3,0x0},{"UnionPlus;",0x228E,0x0},
	{"Uogon;",0x0172,0x0},{"Uopf;",0x1D54C,0x0},{"UpArrow;",0x2191,0x0},{"UpArrowBar;",0x2912,0x0},
	{"UpArrowDownArrow;",0x21C5,0x0},{"UpDownArrow;",0x2195,0x0},{"UpEquilibrium;",0x296E,0x0},
	{"UpTee;",0x22A5,0x0},{"UpTeeArrow;",0x21A5,0x0},{"Uparrow;",0x21D1,0x0},
	{"Updownarrow;",0x21D5,0x0},{"UpperLeftArrow;",0x2196,0x0},{"UpperRightArrow;",0x2197,0x0},
	{"Upsi;",0x03D2,0x0},{"Upsilon;",0x03A5,0x0},{"Uring;",0x016E,0x0},{"Uscr;",0x1D4B0,0x0},
	{"Utilde;",0x0168,0x0},{"Uuml",0x00DC,0x0},{"Uuml;",0x00DC,0x0},{"VDash;",0x22AB,0x0},
	{"Vbar;",0x2AEB,0x0},{"Vcy;",0x0412,0x0},{"Vdash;",0x22A9,0x0},{"Vdashl;",0x2AE6,0x0},
	{"Vee;",0x22C1,0x0},{"Verbar;",0x2016,0x0},{"Vert;",0x2016,0x0},{"VerticalBar;",0x2223,0x0},
	{"VerticalLine;",0x007C,0x0},{"VerticalSeparator;",0x2758,0x0},{"VerticalTilde;",0x2240,0x0},
	{"VeryThinSpace;",0x200A,0x0},{"Vfr;",0x1D519,0x0},{"Vopf;",0x1D54D,0x0},{"Vscr;",0x1D4B1,0x0},
	{"Vvdash;",0x22AA,0x0},{"Wcirc;",0x0174,0x0},{"Wedge;",0x22C0,0x0},{"Wfr;",0x1D51A,0x0},
	{"Wopf;",0x1D54E,0x0},{"Wscr;",0x1D4B2,0x0},{"Xfr;",0x1D51B,0x0},{"Xi;",0x039E,0x0},
	{"Xopf;",0x1D54F,0x0},{"Xscr;",0x1D4B3,0x0},{"YAcy;",0x042F,0x0},{"YIcy;",0x0407,0x0},
	{"YUcy;",0x042E,0x0},{"Yacute",0x00DD,0x0},{"Yacute;",0x00DD,0x0},{"Ycirc;",0x0176,0x0},
	{"Ycy;",0x042B,0x0},{"Yfr;",0x1D51C,0x0},{"Yopf;",0x1D550,0x0},{"Yscr;",0x1D4B4,0x0},
	{"Yuml;",0x0178,0x0},{"ZHcy;",0x0416,0x0},{"Zacute;",0x0179,0x0},{"Zcaron;",0x017D,0x0},
	{"Zcy;",0x0417,0x0},{"Zdot;",0x017B,0x0},{"ZeroWidthSpace;",0x200B,0x0},{"Zeta;",0x0396,0x0},
	{"Zfr;",0x2128,0x0},{"Zopf;",0x2124,0x0},{"Zscr;",0x1D4B5,0x0},{"aacute",0x00E1,0x0},
	{"aacute;",0x00E1,0x0},{"abreve;",0x0103,0x0},{"ac;",0x223E,0x0},{"acE;",0x223E,0x333},
	{"acd;",0x223F,0x0},{"acirc",0x00E2,0x0},{"acirc;",0x00E2,0x0},{"acute",0x00B4,0x0},
	{"acute;",0x00B4,0x0},{"acy;",0x0430,0x0},{"aelig",0x00E6,0x0},{"aelig;",0x00E6,0x0},
	{"af;",0x2061,0x0},{"afr;",0x1D51E,0x0},{"agrave",0x00E0,0x0},{"agrave;",0x00E0,0x0},
	{"alefsym;",0x2135,0x0},{"aleph;",0x2135,0x0},{"alpha;",0x03B1,0x0},{"amacr;",0x0101,0x0},
	{"amalg;",0x2A3F,0x0},{"amp",0x0026,0x0},{"amp;",0x0026,0x0},{"and;",0x2227,0x0},
	{"andand;",0x2A55,0x0},{"andd;",0x2A5C,0x0},{"andslope;",0x2A58,0x0},{"andv;",0x2A5A,0x0},
	{"ang;",0x2220,0x0},{"ange;",0x29A4,0x0},{"angle;",0x2220,0x0},{"angmsd;",0x2221,0x0},
	{"angmsdaa;",0x29A8,0x0},{"angmsdab;",0x29A9,0x0},{"angmsdac;",0x29AA,0x0},
	{"angmsdad;",0x29AB,0x0},{"angmsdae;",0x29AC,0x0},{"angmsdaf;",0x29AD,0x0},
	{"angmsdag;",0x29AE,0x0},{"angmsdah;",0x29AF,0x0},{"angrt;",0x221F,0x0},
	{"angrtvb;",0x22BE,0x0},{"angrtvbd;",0x299D,0x0},{"angsph;",0x2222,0x0},{"angst;",0x00C5,0x0},
	{"angzarr;",0x237C,0x0},{"aogon;",0x0105,0x0},{"aopf;",0x1D552,0x0},{"ap;",0x2248,0x0},
	{"apE;",0x2A70,0x0},{"apacir;",0x2A6F,0x0},{"ape;",0x224A,0x0},{"apid;",0x224B,0x0},
	{"apos;",0x0027,0x0},{"approx;",0x2248,0x0},{"approxeq;",0x224A,0x0},{"aring",0x00E5,0x0},
	{"aring;",0x00E5,0x0},{"ascr;",0x1D4B6,0x0},{"ast;",0x002A,0x0},{"asymp;",0x2248,0x0},
	{"asympeq;",0x224D,0x0},{"atilde",0x00E3,0x0},{"atilde;",0x00E3,0x0},{"auml",0x00E4,0x0},
	{"auml;",0x00E4,0x0},{"awconint;",0x2233,0x0},{"awint;",0x2A11,0x0},{"bNot;",0x2AED,0x0},
	{"backcong;",0x224C,0x0},{"backepsilon;",0x03F6,0x0},{"backprime;",0x2035,0x0},
	{"backsim;",0x223D,0x0},{"backsimeq;",0x22CD,0x0},{"barvee;",0x22BD,0x0},
	{"barwed;",0x2305,0x0},{"barwedge;",0x2305,0x0},{"bbrk;",0x23B5,0x0},{"bbrktbrk;",0x23B6,0x0},
	{"bcong;",0x224C,0x0},{"bcy;",0x0431,0x0},{"bdquo;",0x201E,0x0},{"becaus;",0x2235,0x0},
	{"because;",0x2235,0x0},{"bemptyv;",0x29B0,0x0},{"bepsi;",0x03F6,0x0},{"bernou;",0x212C,0x0},
	{"beta;",0x03B2,0x0},{"beth;",0x2136,0x0},{"between;",0x226C,0x0},{"bfr;",0x1D51F,0x0},
	{"bigcap;",0x22C2,0x0},{"bigcirc;",0x25EF,0x0},{"bigcup;",0x22C3,0x0},{"bigodot;",0x2A00,0x0},
	{"bigoplus;",0x2A01,0x0},{"bigotimes;",0x2A02,0x0},{"bigsqcup;",0x2A06,0x0},
	{"bigstar;",0x2605,0x0},{"bigtriangledown;",0x25BD,0x0},{"bigtriangleup;",0x25B3,0x0},
	{"biguplus;",0x2A04,0x0},{"bigvee;",0x22C1,0x0},{"bigwedge;",0x22C0,0x0},
	{"bkarow;",0x290D,0x0},{"blacklozenge;",0x29EB,0x0},{"blacksquare;",0x25AA,0x0},
	{"blacktriangle;",0x25B4,0x0},{"blacktriangledown;",0x25BE,0x0},
	{"blacktriangleleft;",0x25C2,0x0},{"blacktriangleright;",0x25B8,0x0},{"blank;",0x2423,0x0},
	{"blk12;",0x2592,0x0},{"blk14;",0x2591,0x0},{"blk34;",0x2593,0x0},{"block;",0x2588,0x0},
	{"bne;",0x003D,0x20E5},{"bnequiv;",0x2261,0x20E5},{"bnot;",0x2310,0x0},{"bopf;",0x1D553,0x0},
	{"bot;",0x22A5,0x0},{"bottom;",0x22A5,0x0},{"bowtie;",0x22C8,0x0},{"boxDL;",0x2557,0x0},
	{"boxDR;",0x2554,0x0},{"boxDl;",0x2556,0x0},{"boxDr;",0x2553,0x0},{"boxH;",0x2550,0x0},
	{"boxHD;",0x2566,0x0},{"boxHU;",0x2569,0x0},{"boxHd;",0x2564,0x0},{"boxHu;",0x2567,0x0},
	{"boxUL;",0x255D,0x0},{"boxUR;",0x255A,0x0},{"boxUl;",0x255C,0x0},{"boxUr;",0x2559,0x0},
	{"boxV;",0x2551,0x0},{"boxVH;",0x256C,0x0},{"boxVL;",0x2563,0x0},{"boxVR;",0x2560,0x0},
	{"boxVh;",0x256B,0x0},{"boxVl;",0x2562,0x0},{"boxVr;",0x255F,0x0},{"boxbox;",0x29C9,0x0},
	{"boxdL;",0x2555,0x0},{"boxdR;",0x2552,0x0},{"boxdl;",0x2510,0x0},{"boxdr;",0x250C,0x0},
	{"boxh;",0x2500,0x0},{"boxhD;",0x2565,0x0},{"boxhU;",0x2568,0x0},{"boxhd;",0x252C,0x0},
	{"boxhu;",0x2534,0x0},{"boxminus;",0x229F,0x0},{"boxplus;",0x229E,0x0},
	{"boxtimes;",0x22A0,0x0},{"boxuL;",0x255B,0x0},{"boxuR;",0x2558,0x0},{"boxul;",0x2518,0x0},
	{"boxur;",0x2514,0x0},{"boxv;",0x2502,0x0},{"boxvH;",0x256A,0x0},{"boxvL;",0x2561,0x0},
	{"boxvR;",0x255E,0x0},{"boxvh;",0x253C,0x0},{"boxvl;",0x2524,0x0},{"boxvr;",0x251C,0x0},
	{"bprime;",0x2035,0x0},{"breve;",0x02D8,0x0},{"brvbar",0x00A6,0x0},{"brvbar;",0x00A6,0x0},
	{"bscr;",0x1D4B7,0x0},{"bsemi;",0x204F,0x0},{"bsim;",0x223D,0x0},{"bsime;",0x22CD,0x0},
	{"bsol;",0x005C,0x0},{"bsolb;",0x29C5,0x0},{"bsolhsub;",0x27C8,0x0},{"bull;",0x2022,0x0},
	{"bullet;",0x2022,0x0},{"bump;",0x224E,0x0},{"bumpE;",0x2AAE,0x0},{"bumpe;",0x224F,0x0},
	{"bumpeq;",0x224F,0x0},{"cacute;",0x0107,0x0},{"cap;",0x2229,0x0},{"capand;",0x2A44,0x0},
	{"capbrcup;",0x2A49,0x0},{"capcap;",0x2A4B,0x0},{"capcup;",0x2A47,0x0},{"capdot;",0x2A40,0x0},
	{"caps;",0x2229,0xFE00},{"caret;",0x2041,0x0},{"caron;",0x02C7,0x0},{"ccaps;",0x2A4D,0x0},
	{"ccaron;",0x010D,0x0},{"ccedil",0x00E7,0x0},{"ccedil;",0x00E7,0x0},{"ccirc;",0x0109,0x0},
	{"ccups;",0x2A4C,0x0},{"ccupssm;",0x2A50,0x0},{"cdot;",0x010B,0x0},{"cedil",0x00B8,0x0},
	{"cedil;",0x00B8,0x0},{"cemptyv;",0x29B2,0x0},{"cent",0x00A2,0x0},{"cent;",0x00A2,0x0},
	{"centerdot;",0x00B7,0x0},{"cfr;",0x1D520,0x0},{"chcy;",0x0447,0x0},{"check;",0x2713,0x0},
	{"checkmark;",0x2713,0x0},{"chi;",0x03C7,0x0},{"cir;",0x25CB,0x0},{"cirE;",0x29C3,0x0},
	{"circ;",0x02C6,0x0},{"circeq;",0x2257,0x0},{"circlearrowleft;",0x21BA,0x0},
	{"circlearrowright;",0x21BB,0x0},{"circledR;",0x00AE,0x0},{"circledS;",0x24C8,0x0},
	{"circledast;",0x229B,0x0},{"circledcirc;",0x229A,0x0},{"circleddash;",0x229D,0x0},
	{"cire;",0x2257,0x0},{"cirfnint;",0x2A10,0x0},{"cirmid;",0x2AEF,0x0},{"cirscir;",0x29C2,0x0},
	{"clubs;",0x2663,0x0},{"clubsuit;",0x2663,0x0},{"colon;",0x003A,0x0},{"colone;",0x2254,0x0},
	{"coloneq;",0x2254,0x0},{"comma;",0x002C,0x0},{"commat;",0x0040,0x0},{"comp;",0x2201,0x0},
	{"compfn;",0x2218,0x0},{"complement;",0x2201,0x0},{"complexes;",0x2102,0x0},
	{"cong;",0x2245,0x0},{"congdot;",0x2A6D,0x0},{"conint;",0x222E,0x0},{"copf;",0x1D554,0x0},
	{"coprod;",0x2210,0x0},{"copy",0x00A9,0x0},{"copy;",0x00A9,0x0},{"copysr;",0x2117,0x0},
	{"crarr;",0x21B5,0x0},{"cross;",0x2717,0x0},{"cscr;",0x1D4B8,0x0},{"csub;",0x2ACF,0x0},
	{"csube;",0x2AD1,0x0},{"csup;",0x2AD0,0x0},{"csupe;",0x2AD2,0x0},{"ctdot;",0x22EF,0x0},
	{"cudarrl;",0x2938,0x0},{"cudarrr;",0x2935,0x0},{"cuepr;",0x22DE,0x0},{"cuesc;",0x22DF,0x0},
	{"cularr;",0x21B6,0x0},{"cularrp;",0x293D,0x0},{"cup;",0x222A,0x0},{"cupbrcap;",0x2A48,0x0},
	{"cupcap;",0x2A46,0x0},{"cupcup;",0x2A4A,0x0},{"cupdot;",0x228D,0x0},{"cupor;",0x2A45,0x0},
	{"cups;",0x222A,0xFE00},{"curarr;",0x21B7,0x0},{"curarrm;",0x293C,0x0},
	{"curlyeqprec;",0x22DE,0x0},{"curlyeqsucc;",0x22DF,0x0},{"curlyvee;",0x22CE,0x0},
	{"curlywedge;",0x22CF,0x0},{"curren",0x00A4,0x0},{"curren;",0x00A4,0x0},
	{"curvearrowleft;",0x21B6,0x0},{"curvearrowright;",0x21B7,0x0},{"cuvee;",0x22CE,0x0},
	{"cuwed;",0x22CF,0x0},{"cwconint;",0x2232,0x0},{"cwint;",0x2231,0x0},{"cylcty;",0x232D,0x0},
	{"dArr;",0x21D3,0x0},{"dHar;",0x2965,0x0},{"dagger;",0x2020,0x0},{"daleth;",0x2138,0x0},
	{"darr;",0x2193,0x0},{"dash;",0x2010,0x0},{"dashv;",0x22A3,0x0},{"dbkarow;",0x290F,0x0},
	{"dblac;",0x02DD,0x0},{"dcaron;",0x010F,0x0},{"dcy;",0x0434,0x0},{"dd;",0x2146,0x0},
	{"ddagger;",0x2021,0x0},{"ddarr;",0x21CA,0x0},{"ddotseq;",0x2A77,0x0},{"deg",0x00B0,0x0},
	{"deg;",0x00B0,0x0},{"delta;",0x03B4,0x0},{"demptyv;",0x29B1,0x0},{"dfisht;",0x297F,0x0},
	{"dfr;",0x1D521,0x0},{"dharl;",0x21C3,0x0},{"dharr;",0x21C2,0x0},{"diam;",0x22C4,0x0},
	{"diamond;",0x22C4,0x0},{"diamondsuit;",0x2666,0x0},{"diams;",0x2666,0x0},{"die;",0x00A8,0x0},
	{"digamma;",0x03DD,0x0},{"disin;",0x22F2,0x0},{"div;",0x00F7,0x0},{"divide",0x00F7,0x0},
	{"divide;",0x00F7,0x0},{"divideontimes;",0x22C7,0x0},{"divonx;",0x22C7,0x0},
	{"djcy;",0x0452,0x0},{"dlcorn;",0x231E,0x0},{"dlcrop;",0x230D,0x0},{"dollar;",0x0024,0x0},
	{"dopf;",0x1D555,0x0},{"dot;",0x02D9,0x0},{"doteq;",0x2250,0x0},{"doteqdot;",0x2251,0x0},
	{"dotminus;",0x2238,0x0},{"dotplus;",0x2214,0x0},{"dotsquare;",0x22A1,0x0},
	{"doublebarwedge;",0x2306,0x0},{"downarrow;",0x2193,0x0},{"downdownarrows;",0x21CA,0x0},
	{"downharpoonleft;",0x21C3,0x0},{"downharpoonright;",0x21C2,0x0},{"drbkarow;",0x2910,0x0},
	{"drcorn;",0x231F,0x0},{"drcrop;",0x230C,0x0},{"dscr;",0x1D4B9,0x0},{"dscy;",0x0455,0x0},
	{"dsol;",0x29F6,0x0},{"dstrok;",0x0111,0x0},{"dtdot;",0x22F1,0x0},{"dtri;",0x25BF,0x0},
	{"dtrif;",0x25BE,0x0},{"duarr;",0x21F5,0x0},{"duhar;",0x296F,0x0},{"dwangle;",0x29A6,0x0},
	{"dzcy;",0x045F,0x0},{"dzigrarr;",0x27FF,0x0},{"eDDot;",0x2A77,0x0},{"eDot;",0x2251,0x0},
	{"eacute",0x00E9,0x0},{"eacute;",0x00E9,0x0},{"easter;",0x2A6E,0x0},{"ecaron;",0x011B,0x0},
	{"ecir;",0x2256,0x0},{"ecirc",0x00EA,0x0},{"ecirc;",0x00EA,0x0},{"ecolon;",0x2255,0x0},
	{"ecy;",0x044D,0x0},{"edot;",0x0117,0x0},{"ee;",0x2147,0x0},{"efDot;",0x2252,0x0},
	{"efr;",0x1D522,0x0},{"eg;",0x2A9A,0x0},{"egrave",0x00E8,0x0},{"egrave;",0x00E8,0x0},
	{"egs;",0x2A96,0x0},{"egsdot;",0x2A98,0x0},{"el;",0x2A99,0x0},{"elinters;",0x23E7,0x0},
	{"ell;",0x2113,0x0},{"els;",0x2A95,0x0},{"elsdot;",0x2A97,0x0},{"emacr;",0x0113,0x0},
	{"empty;",0x2205,0x0},{"emptyset;",0x2205,0x0},{"emptyv;",0x2205,0x0},{"emsp13;",0x2004,0x0},
	{"emsp14;",0x2005,0x0},{"emsp;",0x2003,0x0},{"eng;",0x014B,0x0},{"ensp;",0x2002,0x0},
	{"eogon;",0x0119,0x0},{"eopf;",0x1D556,0x0},{"epar;",0x22D5,0x0},{"eparsl;",0x29E3,0x0},
	{"eplus;",0x2A71,0x0},{"epsi;",0x03B5,0x0},{"epsilon;",0x03B5,0x0},{"epsiv;",0x03F5,0x0},
	{"eqcirc;",0x2256,0x0},{"eqcolon;",0x2255,0x0},{"eqsim;",0x2242,0x0},
	{"eqslantgtr;",0x2A96,0x0},{"eqslantless;",0x2A95,0x0},{"equals;",0x003D,0x0},
	{"equest;",0x225F,0x0},{"equiv;",0x2261,0x0},{"equivDD;",0x2A78,0x0},{"eqvparsl;",0x29E5,0x0},
	{"erDot;",0x2253,0x0},{"erarr;",0x2971,0x0},{"escr;",0x212F,0x0},{"esdot;",0x2250,0x0},
	{"esim;",0x2242,0x0},{"eta;",0x03B7,0x0},{"eth",0x00F0,0x0},{"eth;",0x00F0,0x0},
	{"euml",0x00EB,0x0},{"euml;",0x00EB,0x0},{"euro;",0x20AC,0x0},{"excl;",0x0021,0x0},
	{"exist;",0x2203,0x0},{"expectation;",0x2130,0x0},{"exponentiale;",0x2147,0x0},
	{"fallingdotseq;",0x2252,0x0},{"fcy;",0x0444,0x0},{"female;",0x2640,0x0},
	{"ffilig;",0xFB03,0x0},{"fflig;",0xFB00,0x0},{"ffllig;",0xFB04,0x0},{"ffr;",0x1D523,0x0},
	{"filig;",0xFB01,0x0},{"fjlig;",0x0066,0x6A},{"flat;",0x266D,0x0},{"fllig;",0xFB02,0x0},
	{"fltns;",0x25B1,0x0},{"fnof;",0x0192,0x0},{"fopf;",0x1D557,0x0},{"forall;",0x2200,0x0},
	{"fork;",0x22D4,0x0},{"forkv;",0x2AD9,0x0},{"fpartint;",0x2A0D,0x0},{"frac12",0x00BD,0x0},
	{"frac12;",0x00BD,0x0},{"frac13;",0x2153,0x0},{"frac14",0x00BC,0x0},{"frac14;",0x00BC,0x0},
	{"frac15;",0x2155,0x0},{"frac16;",0x2159,0x0},{"frac18;",0x215B,0x0},{"frac23;",0x2154,0x0},
	{"frac25;",0x2156,0x0},{"frac34",0x00BE,0x0},{"frac34;",0x00BE,0x0},{"frac35;",0x2157,0x0},
	{"frac38;",0x215C,0x0},{"frac45;",0x2158,0x0},{"frac56;",0x215A,0x0},{"frac58;",0x215D,0x0},
	{"frac78;",0x215E,0x0},{"frasl;",0x2044,0x0},{"frown;",0x2322,0x0},{"fscr;",0x1D4BB,0x0},
	{"gE;",0x2267,0x0},{"gEl;",0x2A8C,0x0},{"gacute;",0x01F5,0x0},{"gamma;",0x03B3,0x0},
	{"gammad;",0x03DD,0x0},{"gap;",0x2A86,0x0},{"gbreve;",0x011F,0x0},{"gcirc;",0x011D,0x0},
	{"gcy;",0x0433,0x0},{"gdot;",0x0121,0x0},{"ge;",0x2265,0x0},{"gel;",0x22DB,0x0},
	{"geq;",0x2265,0x0},{"geqq;",0x2267,0x0},{"geqslant;",0x2A7E,0x0},{"ges;",0x2A7E,0x0},
	{"gescc;",0x2AA9,0x0},{"gesdot;",0x2A80,0x0},{"gesdoto;",0x2A82,0x0},{"gesdotol;",0x2A84,0x0},
	{"gesl;",0x22DB,0xFE00},{"gesles;",0x2A94,0x0},{"gfr;",0x1D524,0x0},{"gg;",0x226B,0x0},
	{"ggg;",0x22D9,0x0},{"gimel;",0x2137,0x0},{"gjcy;",0x0453,0x0},{"gl;",0x2277,0x0},
	{"glE;",0x2A92,0x0},{"gla;",0x2AA5,0x0},{"glj;",0x2AA4,0x0},{"gnE;",0x2269,0x0},
	{"gnap;",0x2A8A,0x0},{"gnapprox;",0x2A8A,0x0},{"gne;",0x2A88,0x0},{"gneq;",0x2A88,0x0},
	{"gneqq;",0x2269,0x0},{"gnsim;",0x22E7,0x0},{"gopf;",0x1D558,0x0},{"grave;",0x0060,0x0},
	{"gscr;",0x210A,0x0},{"gsim;",0x2273,0x0},{"gsime;",0x2A8E,0x0},{"gsiml;",0x2A90,0x0},
	{"gt",0x003E,0x0},{"gt;",0x003E,0x0},{"gtcc;",0x2AA7,0x0},{"gtcir;",0x2A7A,0x0},
	{"gtdot;",0x22D7,0x0},{"gtlPar;",0x2995,0x0},{"gtquest;",0x2A7C,0x0},{"gtrapprox;",0x2A86,0x0},
	{"gtrarr;",0x2978,0x0},{"gtrdot;",0x22D7,0x0},{"gtreqless;",0x22DB,0x0},
	{"gtreqqless;",0x2A8C,0x0},{"gtrless;",0x2277,0x0},{"gtrsim;",0x2273,0x0},
	{"gvertneqq;",0x2269,0xFE00},{"gvnE;",0x2269,0xFE00},{"hArr;",0x21D4,0x0},
	{"hairsp;",0x200A,0x0},{"half;",0x00BD,0x0},{"hamilt;",0x210B,0x0},{"hardcy;",0x044A,0x0},
	{"harr;",0x2194,0x0},{"harrcir;",0x2948,0x0},{"harrw;",0x21AD,0x0},{"hbar;",0x210F,0x0},
	{"hcirc;",0x0125,0x0},{"hearts;",0x2665,0x0},{"heartsuit;",0x2665,0x0},{"hellip;",0x2026,0x0},
	{"hercon;",0x22B9,0x0},{"hfr;",0x1D525,0x0},{"hksearow;",0x2925,0x0},{"hkswarow;",0x2926,0x0},
	{"hoarr;",0x21FF,0x0},{"homtht;",0x223B,0x0},{"hookleftarrow;",0x21A9,0x0},
	{"hookrightarrow;",0x21AA,0x0},{"hopf;",0x1D559,0x0},{"horbar;",0x2015,0x0},
	{"hscr;",0x1D4BD,0x0},{"hslash;",0x210F,0x0},{"hstrok;",0x0127,0x0},{"hybull;",0x2043,0x0},
	{"hyphen;",0x2010,0x0},{"iacute",0x00ED,0x0},{"iacute;",0x00ED,0x0},{"ic;",0x2063,0x0},
	{"icirc",0x00EE,0x0},{"icirc;",0x00EE,0x0},{"icy;",0x0438,0x0},{"iecy;",0x0435,0x0},
	{"iexcl",0x00A1,0x0},{"iexcl;",0x00A1,0x0},{"iff;",0x21D4,0x0},{"ifr;",0x1D526,0x0},
	{"igrave",0x00EC,0x0},{"igrave;",0x00EC,0x0},{"ii;",0x2148,0x0},{"iiiint;",0x2A0C,0x0},
	{"iiint;",0x222D,0x0},{"iinfin;",0x29DC,0x0},{"iiota;",0x2129,0x0},{"ijlig;",0x0133,0x0},
	{"imacr;",0x012B,0x0},{"image;",0x2111,0x0},{"imagline;",0x2110,0x0},{"imagpart;",0x2111,0x0},
	{"imath;",0x0131,0x0},{"imof;",0x22B7,0x0},{"imped;",0x01B5,0x0},{"in;",0x2208,0x0},
	{"incare;",0x2105,0x0},{"infin;",0x221E,0x0},{"infintie;",0x29DD,0x0},{"inodot;",0x0131,0x0},
	{"int;",0x222B,0x0},{"intcal;",0x22BA,0x0},{"integers;",0x2124,0x0},{"intercal;",0x22BA,0x0},
	{"intlarhk;",0x2A17,0x0},{"intprod;",0x2A3C,0x0},{"iocy;",0x0451,0x0},{"iogon;",0x012F,0x0},
	{"iopf;",0x1D55A,0x0},{"iota;",0x03B9,0x0},{"iprod;",0x2A3C,0x0},{"iquest",0x00BF,0x0},
	{"iquest;",0x00BF,0x0},{"iscr;",0x1D4BE,0x0},{"isin;",0x2208,0x0},{"isinE;",0x22F9,0x0},
	{"isindot;",0x22F5,0x0},{"isins;",0x22F4,0x0},{"isinsv;",0x22F3,0x0},{"isinv;",0x2208,0x0},
	{"it;",0x2062,0x0},{"itilde;",0x0129,0x0},{"iukcy;",0x0456,0x0},{"iuml",0x00EF,0x0},
	{"iuml;",0x00EF,0x0},{"jcirc;",0x0135,0x0},{"jcy;",0x0439,0x0},{"jfr;",0x1D527,0x0},
	{"jmath;",0x0237,0x0},{"jopf;",0x1D55B,0x0},{"jscr;",0x1D4BF,0x0},{"jsercy;",0x0458,0x0},
	{"jukcy;",0x0454,0x0},{"kappa;",0x03BA,0x0},{"kappav;",0x03F0,0x0},{"kcedil;",0x0137,0x0},
	{"kcy;",0x043A,0x0},{"kfr;",0x1D528,0x0},{"kgreen;",0x0138,0x0},{"khcy;",0x0445,0x0},
	{"kjcy;",0x045C,0x0},{"kopf;",0x1D55C,0x0},{"kscr;",0x1D4C0,0x0},{"lAarr;",0x21DA,0x0},
	{"lArr;",0x21D0,0x0},{"lAtail;",0x291B,0x0},{"lBarr;",0x290E,0x0},{"lE;",0x2266,0x0},
	{"lEg;",0x2A8B,0x0},{"lHar;",0x2962,0x0},{"lacute;",0x013A,0x0},{"laemptyv;",0x29B4,0x0},
	{"lagran;",0x2112,0x0},{"lambda;",0x03BB,0x0},{"lang;",0x27E8,0x0},{"langd;",0x2991,0x0},
	{"langle;",0x27E8,0x0},{"lap;",0x2A85,0x0},{"laquo",0x00AB,0x0},{"laquo;",0x00AB,0x0},
	{"larr;",0x2190,0x0},{"larrb;",0x21E4,0x0},{"larrbfs;",0x291F,0x0},{"larrfs;",0x291D,0x0},
	{"larrhk;",0x21A9,0x0},{"larrlp;",0x21AB,0x0},{"larrpl;",0x2939,0x0},{"larrsim;",0x2973,0x0},
	{"larrtl;",0x21A2,0x0},{"lat;",0x2AAB,0x0},{"latail;",0x2919,0x0},{"late;",0x2AAD,0x0},
	{"lates;",0x2AAD,0xFE00},{"lbarr;",0x290C,0x0},{"lbbrk;",0x2772,0x0},{"lbrace;",0x007B,0x0},
	{"lbrack;",0x005B,0x0},{"lbrke;",0x298B,0x0},{"lbrksld;",0x298F,0x0},{"lbrkslu;",0x298D,0x0},
	{"lcaron;",0x013E,0x0},{"lcedil;",0x013C,0x0},{"lceil;",0x2308,0x0},{"lcub;",0x007B,0x0},
	{"lcy;",0x043B,0x0},{"ldca;",0x2936,0x0},{"ldquo;",0x201C,0x0},{"ldquor;",0x201E,0x0},
	{"ldrdhar;",0x2967,0x0},{"ldrushar;",0x294B,0x0},{"ldsh;",0x21B2,0x0},{"le;",0x2264,0x0},
	{"leftarrow;",0x2190,0x0},{"leftarrowtail;",0x21A2,0x0},{"leftharpoondown;",0x21BD,0x0},
	{"leftharpoonup;",0x21BC,0x0},{"leftleftarrows;",0x21C7,0x0},{"leftrightarrow;",0x2194,0x0},
	{"leftrightarrows;",0x21C6,0x0},{"leftrightharpoons;",0x21CB,0x0},
	{"leftrightsquigarrow;",0x21AD,0x0},{"leftthreetimes;",0x22CB,0x0},{"leg;",0x22DA,0x0},
	{"leq;",0x2264,0x0},{"leqq;",0x2266,0x0},{"leqslant;",0x2A7D,0x0},{"les;",0x2A7D,0x0},
	{"lescc;",0x2AA8,0x0},{"lesdot;",0x2A7F,0x0},{"lesdoto;",0x2A81,0x0},{"lesdotor;",0x2A83,0x0},
	{"lesg;",0x22DA,0xFE00},{"lesges;",0x2A93,0x0},{"lessapprox;",0x2A85,0x0},
	{"lessdot;",0x22D6,0x0},{"lesseqgtr;",0x22DA,0x0},{"lesseqqgtr;",0x2A8B,0x0},
	{"lessgtr;",0x2276,0x0},{"lesssim;",0x2272,0x0},{"lfisht;",0x297C,0x0},{"lfloor;",0x230A,0x0},
	{"lfr;",0x1D529,0x0},{"lg;",0x2276,0x0},{"lgE;",0x2A91,0x0},{"lhard;",0x21BD,0x0},
	{"lharu;",0x21BC,0x0},{"lharul;",0x296A,0x0},{"lhblk;",0x2584,0x0},{"ljcy;",0x0459,0x0},
	{"ll;",0x226A,0x0},{"llarr;",0x21C7,0x0},{"llcorner;",0x231E,0x0},{"llhard;",0x296B,0x0},
	{"lltri;",0x25FA,0x0},{"lmidot;",0x0140,0x0},{"lmoust;",0x23B0,0x0},{"lmoustache;",0x23B0,0x0},
	{"lnE;",0x2268,0x0},{"lnap;",0x2A89,0x0},{"lnapprox;",0x2A89,0x0},{"lne;",0x2A87,0x0},
	{"lneq;",0x2A87,0x0},{"lneqq;",0x2268,0x0},{"lnsim;",0x22E6,0x0},{"loang;",0x27EC,0x0},
	{"loarr;",0x21FD,0x0},{"lobrk;",0x27E6,0x0},{"longleftarrow;",0x27F5,0x0},
	{"longleftrightarrow;",0x27F7,0x0},{"longmapsto;",0x27FC,0x0},{"longrightarrow;",0x27F6,0x0},
	{"looparrowleft;",0x21AB,0x0},{"looparrowright;",0x21AC,0x0},{"lopar;",0x2985,0x0},
	{"lopf;",0x1D55D,0x0},{"loplus;",0x2A2D,0x0},{"lotimes;",0x2A34,0x0},{"lowast;",0x2217,0x0},
	{"lowbar;",0x005F,0x0},{"loz;",0x25CA,0x0},{"lozenge;",0x25CA,0x0},{"lozf;",0x29EB,0x0},
	{"lpar;",0x0028,0x0},{"lparlt;",0x2993,0x0},{"lrarr;",0x21C6,0x0},{"lrcorner;",0x231F,0x0},
	{"lrhar;",0x21CB,0x0},{"lrhard;",0x296D,0x0},{"lrm;",0x200E,0x0},{"lrtri;",0x22BF,0x0},
	{"lsaquo;",0x2039,0x0},{"lscr;",0x1D4C1,0x0},{"lsh;",0x21B0,0x0},{"lsim;",0x2272,0x0},
	{"lsime;",0x2A8D,0x0},{"lsimg;",0x2A8F,0x0},{"lsqb;",0x005B,0x0},{"lsquo;",0x2018,0x0},
	{"lsquor;",0x201A,0x0},{"lstrok;",0x0142,0x0},{"lt",0x003C,0x0},{"lt;",0x003C,0x0},
	{"ltcc;",0x2AA6,0x0},{"ltcir;",0x2A79,0x0},{"ltdot;",0x22D6,0x0},{"lthree;",0x22CB,0x0},
	{"ltimes;",0x22C9,0x0},{"ltlarr;",0x2976,0x0},{"ltquest;",0x2A7B,0x0},{"ltrPar;",0x2996,0x0},
	{"ltri;",0x25C3,0x0},{"ltrie;",0x22B4,0x0},{"ltrif;",0x25C2,0x0},{"lurdshar;",0x294A,0x0},
	{"luruhar;",0x2966,0x0},{"lvertneqq;",0x2268,0xFE00},{"lvnE;",0x2268,0xFE00},
	{"mDDot;",0x223A,0x0},{"macr",0x00AF,0x0},{"macr;",0x00AF,0x0},{"male;",0x2642,0x0},
	{"malt;",0x2720,0x0},{"maltese;",0x2720,0x0},{"map;",0x21A6,0x0},{"mapsto;",0x21A6,0x0},
	{"mapstodown;",0x21A7,0x0},{"mapstoleft;",0x21A4,0x0},{"mapstoup;",0x21A5,0x0},
	{"marker;",0x25AE,0x0},{"mcomma;",0x2A29,0x0},{"mcy;",0x043C,0x0},{"mdash;",0x2014,0x0},
	{"measuredangle;",0x2221,0x0},{"mfr;",0x1D52A,0x0},{"mho;",0x2127,0x0},{"micro",0x00B5,0x0},
	{"micro;",0x00B5,0x0},{"mid;",0x2223,0x0},{"midast;",0x002A,0x0},{"midcir;",0x2AF0,0x0},
	{"middot",0x00B7,0x0},{"middot;",0x00B7,0x0},{"minus;",0x2212,0x0},{"minusb;",0x229F,0x0},
	{"minusd;",0x2238,0x0},{"minusdu;",0x2A2A,0x0},{"mlcp;",0x2ADB,0x0},{"mldr;",0x2026,0x0},
	{"mnplus;",0x2213,0x0},{"models;",0x22A7,0x0},{"mopf;",0x1D55E,0x0},{"mp;",0x2213,0x0},
	{"mscr;",0x1D4C2,0x0},{"mstpos;",0x223E,0x0},{"mu;",0x03BC,0x0},{"multimap;",0x22B8,0x0},
	{"mumap;",0x22B8,0x0},{"nGg;",0x22D9,0x338},{"nGt;",0x226B,0x20D2},{"nGtv;",0x226B,0x338},
	{"nLeftarrow;",0x21CD,0x0},{"nLeftrightarrow;",0x21CE,0x0},{"nLl;",0x22D8,0x338},
	{"nLt;",0x226A,0x20D2},{"nLtv;",0x226A,0x338},{"nRightarrow;",0x21CF,0x0},
	{"nVDash;",0x22AF,0x0},{"nVdash;",0x22AE,0x0},{"nabla;",0x2207,0x0},{"nacute;",0x0144,0x0},
	{"nang;",0x2220,0x20D2},{"nap;",0x2249,0x0},{"napE;",0x2A70,0x338},{"napid;",0x224B,0x338},
	{"napos;",0x0149,0x0},{"napprox;",0x2249,0x0},{"natur;",0x266E,0x0},{"natural;",0x266E,0x0},
	{"naturals;",0x2115,0x0},{"nbsp",0x00A0,0x0},{"nbsp;",0x00A0,0x0},{"nbump;",0x224E,0x338},
	{"nbumpe;",0x224F,0x338},{"ncap;",0x2A43,0x0},{"ncaron;",0x0148,0x0},{"ncedil;",0x0146,0x0},
	{"ncong;",0x2247,0x0},{"ncongdot;",0x2A6D,0x338},{"ncup;",0x2A42,0x0},{"ncy;",0x043D,0x0},
	{"ndash;",0x2013,0x0},{"ne;",0x2260,0x0},{"neArr;",0x21D7,0x0},{"nearhk;",0x2924,0x0},
	{"nearr;",0x2197,0x0},{"nearrow;",0x2197,0x0},{"nedot;",0x2250,0x338},{"nequiv;",0x2262,0x0},
	{"nesear;",0x2928,0x0},{"nesim;",0x2242,0x338},{"nexist;",0x2204,0x0},{"nexists;",0x2204,0x0},
	{"nfr;",0x1D52B,0x0},{"ngE;",0x2267,0x338},{"nge;",0x2271,0x0},{"ngeq;",0x2271,0x0},
	{"ngeqq;",0x2267,0x338},{"ngeqslant;",0x2A7E,0x338},{"nges;",0x2A7E,0x338},
	{"ngsim;",0x2275,0x0},{"ngt;",0x226F,0x0},{"ngtr;",0x226F,0x0},{"nhArr;",0x21CE,0x0},
	{"nharr;",0x21AE,0x0},{"nhpar;",0x2AF2,0x0},{"ni;",0x220B,0x0},{"nis;",0x22FC,0x0},
	{"nisd;",0x22FA,0x0},{"niv;",0x220B,0x0},{"njcy;",0x045A,0x0},{"nlArr;",0x21CD,0x0},
	{"nlE;",0x2266,0x338},{"nlarr;",0x219A,0x0},{"nldr;",0x2025,0x0},{"nle;",0x2270,0x0},
	{"nleftarrow;",0x219A,0x0},{"nleftrightarrow;",0x21AE,0x0},{"nleq;",0x2270,0x0},
	{"nleqq;",0x2266,0x338},{"nleqslant;",0x2A7D,0x338},{"nles;",0x2A7D,0x338},
	{"nless;",0x226E,0x0},{"nlsim;",0x2274,0x0},{"nlt;",0x226E,0x0},{"nltri;",0x22EA,0x0},
	{"nltrie;",0x22EC,0x0},{"nmid;",0x2224,0x0},{"nopf;",0x1D55F,0x0},{"not",0x00AC,0x0},
	{"not;",0x00AC,0x0},{"notin;",0x2209,0x0},{"notinE;",0x22F9,0x338},{"notindot;",0x22F5,0x338},
	{"notinva;",0x2209,0x0},{"notinvb;",0x22F7,0x0},{"notinvc;",0x22F6,0x0},{"notni;",0x220C,0x0},
	{"notniva;",0x220C,0x0},{"notnivb;",0x22FE,0x0},{"notnivc;",0x22FD,0x0},{"npar;",0x2226,0x0},
	{"nparallel;",0x2226,0x0},{"nparsl;",0x2AFD,0x20E5},{"npart;",0x2202,0x338},
	{"npolint;",0x2A14,0x0},{"npr;",0x2280,0x0},{"nprcue;",0x22E0,0x0},{"npre;",0x2AAF,0x338},
	{"nprec;",0x2280,0x0},{"npreceq;",0x2AAF,0x338},{"nrArr;",0x21CF,0x0},{"nrarr;",0x219B,0x0},
	{"nrarrc;",0x2933,0x338},{"nrarrw;",0x219D,0x338},{"nrightarrow;",0x219B,0x0},
	{"nrtri;",0x22EB,0x0},{"nrtrie;",0x22ED,0x0},{"nsc;",0x2281,0x0},{"nsccue;",0x22E1,0x0},
	{"nsce;",0x2AB0,0x338},{"nscr;",0x1D4C3,0x0},{"nshortmid;",0x2224,0x0},
	{"nshortparallel;",0x2226,0x0},{"nsim;",0x2241,0x0},{"nsime;",0x2244,0x0},
	{"nsimeq;",0x2244,0x0},{"nsmid;",0x2224,0x0},{"nspar;",0x2226,0x0},{"nsqsube;",0x22E2,0x0},
	{"nsqsupe;",0x22E3,0x0},{"nsub;",0x2284,0x0},{"nsubE;",0x2AC5,0x338},{"nsube;",0x2288,0x0},
	{"nsubset;",0x2282,0x20D2},{"nsubseteq;",0x2288,0x0},{"nsubseteqq;",0x2AC5,0x338},
	{"nsucc;",0x2281,0x0},{"nsucceq;",0x2AB0,0x338},{"nsup;",0x2285,0x0},{"nsupE;",0x2AC6,0x338},
	{"nsupe;",0x2289,0x0},{"nsupset;",0x2283,0x20D2},{"nsupseteq;",0x2289,0x0},
	{"nsupseteqq;",0x2AC6,0x338},{"ntgl;",0x2279,0x0},{"ntilde",0x00F1,0x0},{"ntilde;",0x00F1,0x0},
	{"ntlg;",0x2278,0x0},{"ntriangleleft;",0x22EA,0x0},{"ntrianglelefteq;",0x22EC,0x0},
	{"ntriangleright;",0x22EB,0x0},{"ntrianglerighteq;",0x22ED,0x0},{"nu;",0x03BD,0x0},
	{"num;",0x0023,0x0},{"numero;",0x2116,0x0},{"numsp;",0x2007,0x0},{"nvDash;",0x22AD,0x0},
	{"nvHarr;",0x2904,0x0},{"nvap;",0x224D,0x20D2},{"nvdash;",0x22AC,0x0},{"nvge;",0x2265,0x20D2},
	{"nvgt;",0x003E,0x20D2},{"nvinfin;",0x29DE,0x0},{"nvlArr;",0x2902,0x0},{"nvle;",0x2264,0x20D2},
	{"nvlt;",0x003C,0x20D2},{"nvltrie;",0x22B4,0x20D2},{"nvrArr;",0x2903,0x0},
	{"nvrtrie;",0x22B5,0x20D2},{"nvsim;",0x223C,0x20D2},{"nwArr;",0x21D6,0x0},
	{"nwarhk;",0x2923,0x0},{"nwarr;",0x2196,0x0},{"nwarrow;",0x2196,0x0},{"nwnear;",0x2927,0x0},
	{"oS;",0x24C8,0x0},{"oacute",0x00F3,0x0},{"oacute;",0x00F3,0x0},{"oast;",0x229B,0x0},
	{"ocir;",0x229A,0x0},{"ocirc",0x00F4,0x0},{"ocirc;",0x00F4,0x0},{"ocy;",0x043E,0x0},
	{"odash;",0x229D,0x0},{"odblac;",0x0151,0x0},{"odiv;",0x2A38,0x0},{"odot;",0x2299,0x0},
	{"odsold;",0x29BC,0x0},{"oelig;",0x0153,0x0},{"ofcir;",0x29BF,0x0},{"ofr;",0x1D52C,0x0},
	{"ogon;",0x02DB,0x0},{"ograve",0x00F2,0x0},{"ograve;",0x00F2,0x0},{"ogt;",0x29C1,0x0},
	{"ohbar;",0x29B5,0x0},{"ohm;",0x03A9,0x0},{"oint;",0x222E,0x0},{"olarr;",0x21BA,0x0},
	{"olcir;",0x29BE,0x0},{"olcross;",0x29BB,0x0},{"oline;",0x203E,0x0},{"olt;",0x29C0,0x0},
	{"omacr;",0x014D,0x0},{"omega;",0x03C9,0x0},{"omicron;",0x03BF,0x0},{"omid;",0x29B6,0x0},
	{"ominus;",0x2296,0x0},{"oopf;",0x1D560,0x0},{"opar;",0x29B7,0x0},{"operp;",0x29B9,0x0},
	{"oplus;",0x2295,0x0},{"or;",0x2228,0x0},{"orarr;",0x21BB,0x0},{"ord;",0x2A5D,0x0},
	{"order;",0x2134,0x0},{"orderof;",0x2134,0x0},{"ordf",0x00AA,0x0},{"ordf;",0x00AA,0x0},
	{"ordm",0x00BA,0x0},{"ordm;",0x00BA,0x0},{"origof;",0x22B6,0x0},{"oror;",0x2A56,0x0},
	{"orslope;",0x2A57,0x0},{"orv;",0x2A5B,0x0},{"oscr;",0x2134,0x0},{"oslash",0x00F8,0x0},
	{"oslash;",0x00F8,0x0},{"osol;",0x2298,0x0},{"otilde",0x00F5,0x0},{"otilde;",0x00F5,0x0},
	{"otimes;",0x2297,0x0},{"otimesas;",0x2A36,0x0},{"ouml",0x00F6,0x0},{"ouml;",0x00F6,0x0},
	{"ovbar;",0x233D,0x0},{"par;",0x2225,0x0},{"para",0x00B6,0x0},{"para;",0x00B6,0x0},
	{"parallel;",0x2225,0x0},{"parsim;",0x2AF3,0x0},{"parsl;",0x2AFD,0x0},{"part;",0x2202,0x0},
	{"pcy;",0x043F,0x0},{"percnt;",0x0025,0x0},{"period;",0x002E,0x0},{"permil;",0x2030,0x0},
	{"perp;",0x22A5,0x0},{"pertenk;",0x2031,0x0},{"pfr;",0x1D52D,0x0},{"phi;",0x03C6,0x0},
	{"phiv;",0x03D5,0x0},{"phmmat;",0x2133,0x0},{"phone;",0x260E,0x0},{"pi;",0x03C0,0x0},
	{"pitchfork;",0x22D4,0x0},{"piv;",0x03D6,0x0},{"planck;",0x210F,0x0},{"planckh;",0x210E,0x0},
	{"plankv;",0x210F,0x0},{"plus;",0x002B,0x0},{"plusacir;",0x2A23,0x0},{"plusb;",0x229E,0x0},
	{"pluscir;",0x2A22,0x0},{"plusdo;",0x2214,0x0},{"plusdu;",0x2A25,0x0},{"pluse;",0x2A72,0x0},
	{"plusmn",0x00B1,0x0},{"plusmn;",0x00B1,0x0},{"plussim;",0x2A26,0x0},{"plustwo;",0x2A27,0x0},
	{"pm;",0x00B1,0x0},{"pointint;",0x2A15,0x0},{"popf;",0x1D561,0x0},{"pound",0x00A3,0x0},
	{"pound;",0x00A3,0x0},{"pr;",0x227A,0x0},{"prE;",0x2AB3,0x0},{"prap;",0x2AB7,0x0},
	{"prcue;",0x227C,0x0},{"pre;",0x2AAF,0x0},{"prec;",0x227A,0x0},{"precapprox;",0x2AB7,0x0},
	{"preccurlyeq;",0x227C,0x0},{"preceq;",0x2AAF,0x0},{"precnapprox;",0x2AB9,0x0},
	{"precneqq;",0x2AB5,0x0},{"precnsim;",0x22E8,0x0},{"precsim;",0x227E,0x0},
	{"prime;",0x2032,0x0},{"primes;",0x2119,0x0},{"prnE;",0x2AB5,0x0},{"prnap;",0x2AB9,0x0},
	{"prnsim;",0x22E8,0x0},{"prod;",0x220F,0x0},{"profalar;",0x232E,0x0},{"profline;",0x2312,0x0},
	{"profsurf;",0x2313,0x0},{"prop;",0x221D,0x0},{"propto;",0x221D,0x0},{"prsim;",0x227E,0x0},
	{"prurel;",0x22B0,0x0},{"pscr;",0x1D4C5,0x0},{"psi;",0x03C8,0x0},{"puncsp;",0x2008,0x0},
	{"qfr;",0x1D52E,0x0},{"qint;",0x2A0C,0x0},{"qopf;",0x1D562,0x0},{"qprime;",0x2057,0x0},
	{"qscr;",0x1D4C6,0x0},{"quaternions;",0x210D,0x0},{"quatint;",0x2A16,0x0},
	{"quest;",0x003F,0x0},{"questeq;",0x225F,0x0},{"quot",0x0022,0x0},{"quot;",0x0022,0x0},
	{"rAarr;",0x21DB,0x0},{"rArr;",0x21D2,0x0},{"rAtail;",0x291C,0x0},{"rBarr;",0x290F,0x0},
	{"rHar;",0x2964,0x0},{"race;",0x223D,0x331},{"racute;",0x0155,0x0},{"radic;",0x221A,0x0},
	{"raemptyv;",0x29B3,0x0},{"rang;",0x27E9,0x0},{"rangd;",0x2992,0x0},{"range;",0x29A5,0x0},
	{"rangle;",0x27E9,0x0},{"raquo",0x00BB,0x0},{"raquo;",0x00BB,0x0},{"rarr;",0x2192,0x0},
	{"rarrap;",0x2975,0x0},{"rarrb;",0x21E5,0x0},{"rarrbfs;",0x2920,0x0},{"rarrc;",0x2933,0x0},
	{"rarrfs;",0x291E,0x0},{"rarrhk;",0x21AA,0x0},{"rarrlp;",0x21AC,0x0},{"rarrpl;",0x2945,0x0},
	{"rarrsim;",0x2974,0x0},{"rarrtl;",0x21A3,0x0},{"rarrw;",0x219D,0x0},{"ratail;",0x291A,0x0},
	{"ratio;",0x2236,0x0},{"rationals;",0x211A,0x0},{"rbarr;",0x290D,0x0},{"rbbrk;",0x2773,0x0},
	{"rbrace;",0x007D,0x0},{"rbrack;",0x005D,0x0},{"rbrke;",0x298C,0x0},{"rbrksld;",0x298E,0x0},
	{"rbrkslu;",0x2990,0x0},{"rcaron;",0x0159,0x0},{"rcedil;",0x0157,0x0},{"rceil;",0x2309,0x0},
	{"rcub;",0x007D,0x0},{"rcy;",0x0440,0x0},{"rdca;",0x2937,0x0},{"rdldhar;",0x2969,0x0},
	{"rdquo;",0x201D,0x0},{"rdquor;",0x201D,0x0},{"rdsh;",0x21B3,0x0},{"real;",0x211C,0x0},
	{"realine;",0x211B,0x0},{"realpart;",0x211C,0x0},{"reals;",0x211D,0x0},{"rect;",0x25AD,0x0},
	{"reg",0x00AE,0x0},{"reg;",0x00AE,0x0},{"rfisht;",0x297D,0x0},{"rfloor;",0x230B,0x0},
	{"rfr;",0x1D52F,0x0},{"rhard;",0x21C1,0x0},{"rharu;",0x21C0,0x0},{"rharul;",0x296C,0x0},
	{"rho;",0x03C1,0x0},{"rhov;",0x03F1,0x0},{"rightarrow;",0x2192,0x0},
	{"rightarrowtail;",0x21A3,0x0},{"rightharpoondown;",0x21C1,0x0},{"rightharpoonup;",0x21C0,0x0},
	{"rightleftarrows;",0x21C4,0x0},{"rightleftharpoons;",0x21CC,0x0},
	{"rightrightarrows;",0x21C9,0x0},{"rightsquigarrow;",0x219D,0x0},
	{"rightthreetimes;",0x22CC,0x0},{"ring;",0x02DA,0x0},{"risingdotseq;",0x2253,0x0},
	{"rlarr;",0x21C4,0x0},{"rlhar;",0x21CC,0x0},{"rlm;",0x200F,0x0},{"rmoust;",0x23B1,0x0},
	{"rmoustache;",0x23B1,0x0},{"rnmid;",0x2AEE,0x0},{"roang;",0x27ED,0x0},{"roarr;",0x21FE,0x0},
	{"robrk;",0x27E7,0x0},{"ropar;",0x2986,0x0},{"ropf;",0x1D563,0x0},{"roplus;",0x2A2E,0x0},
	{"rotimes;",0x2A35,0x0},{"rpar;",0x0029,0x0},{"rpargt;",0x2994,0x0},{"rppolint;",0x2A12,0x0},
	{"rrarr;",0x21C9,0x0},{"rsaquo;",0x203A,0x0},{"rscr;",0x1D4C7,0x0},{"rsh;",0x21B1,0x0},
	{"rsqb;",0x005D,0x0},{"rsquo;",0x2019,0x0},{"rsquor;",0x2019,0x0},{"rthree;",0x22CC,0x0},
	{"rtimes;",0x22CA,0x0},{"rtri;",0x25B9,0x0},{"rtrie;",0x22B5,0x0},{"rtrif;",0x25B8,0x0},
	{"rtriltri;",0x29CE,0x0},{"ruluhar;",0x2968,0x0},{"rx;",0x211E,0x0},{"sacute;",0x015B,0x0},
	{"sbquo;",0x201A,0x0},{"sc;",0x227B,0x0},{"scE;",0x2AB4,0x0},{"scap;",0x2AB8,0x0},
	{"scaron;",0x0161,0x0},{"sccue;",0x227D,0x0},{"sce;",0x2AB0,0x0},{"scedil;",0x015F,0x0},
	{"scirc;",0x015D,0x0},{"scnE;",0x2AB6,0x0},{"scnap;",0x2ABA,0x0},{"scnsim;",0x22E9,0x0},
	{"scpolint;",0x2A13,0x0},{"scsim;",0x227F,0x0},{"scy;",0x0441,0x0},{"sdot;",0x22C5,0x0},
	{"sdotb;",0x22A1,0x0},{"sdote;",0x2A66,0x0},{"seArr;",0x21D8,0x0},{"searhk;",0x2925,0x0},
	{"searr;",0x2198,0x0},{"searrow;",0x2198,0x0},{"sect",0x00A7,0x0},{"sect;",0x00A7,0x0},
	{"semi;",0x003B,0x0},{"seswar;",0x2929,0x0},{"setminus;",0x2216,0x0},{"setmn;",0x2216,0x0},
	{"sext;",0x2736,0x0},{"sfr;",0x1D530,0x0},{"sfrown;",0x2322,0x0},{"sharp;",0x266F,0x0},
	{"shchcy;",0x0449,0x0},{"shcy;",0x0448,0x0},{"shortmid;",0x2223,0x0},
	{"shortparallel;",0x2225,0x0},{"shy",0x00AD,0x0},{"shy;",0x00AD,0x0},{"sigma;",0x03C3,0x0},
	{"sigmaf;",0x03C2,0x0},{"sigmav;",0x03C2,0x0},{"sim;",0x223C,0x0},{"simdot;",0x2A6A,0x0},
	{"sime;",0x2243,0x0},{"simeq;",0x2243,0x0},{"simg;",0x2A9E,0x0},{"simgE;",0x2AA0,0x0},
	{"siml;",0x2A9D,0x0},{"simlE;",0x2A9F,0x0},{"simne;",0x2246,0x0},{"simplus;",0x2A24,0x0},
	{"simrarr;",0x2972,0x0},{"slarr;",0x2190,0x0},{"smallsetminus;",0x2216,0x0},
	{"smashp;",0x2A33,0x0},{"smeparsl;",0x29E4,0x0},{"smid;",0x2223,0x0},{"smile;",0x2323,0x0},
	{"smt;",0x2AAA,0x0},{"smte;",0x2AAC,0x0},{"smtes;",0x2AAC,0xFE00},{"softcy;",0x044C,0x0},
	{"sol;",0x002F,0x0},{"solb;",0x29C4,0x0},{"solbar;",0x233F,0x0},{"sopf;",0x1D564,0x0},
	{"spades;",0x2660,0x0},{"spadesuit;",0x2660,0x0},{"spar;",0x2225,0x0},{"sqcap;",0x2293,0x0},
	{"sqcaps;",0x2293,0xFE00},{"sqcup;",0x2294,0x0},{"sqcups;",0x2294,0xFE00},
	{"sqsub;",0x228F,0x0},{"sqsube;",0x2291,0x0},{"sqsubset;",0x228F,0x0},
	{"sqsubseteq;",0x2291,0x0},{"sqsup;",0x2290,0x0},{"sqsupe;",0x2292,0x0},
	{"sqsupset;",0x2290,0x0},{"sqsupseteq;",0x2292,0x0},{"squ;",0x25A1,0x0},{"square;",0x25A1,0x0},
	{"squarf;",0x25AA,0x0},{"squf;",0x25AA,0x0},{"srarr;",0x2192,0x0},{"sscr;",0x1D4C8,0x0},
	{"ssetmn;",0x2216,0x0},{"ssmile;",0x2323,0x0},{"sstarf;",0x22C6,0x0},{"star;",0x2606,0x0},
	{"starf;",0x2605,0x0},{"straightepsilon;",0x03F5,0x0},{"straightphi;",0x03D5,0x0},
	{"strns;",0x00AF,0x0},{"sub;",0x2282,0x0},{"subE;",0x2AC5,0x0},{"subdot;",0x2ABD,0x0},
	{"sube;",0x2286,0x0},{"subedot;",0x2AC3,0x0},{"submult;",0x2AC1,0x0},{"subnE;",0x2ACB,0x0},
	{"subne;",0x228A,0x0},{"subplus;",0x2ABF,0x0},{"subrarr;",0x2979,0x0},{"subset;",0x2282,0x0},
	{"subseteq;",0x2286,0x0},{"subseteqq;",0x2AC5,0x0},{"subsetneq;",0x228A,0x0},
	{"subsetneqq;",0x2ACB,0x0},{"subsim;",0x2AC7,0x0},{"subsub;",0x2AD5,0x0},
	{"subsup;",0x2AD3,0x0},{"succ;",0x227B,0x0},{"succapprox;",0x2AB8,0x0},
	{"succcurlyeq;",0x227D,0x0},{"succeq;",0x2AB0,0x0},{"succnapprox;",0x2ABA,0x0},
	{"succneqq;",0x2AB6,0x0},{"succnsim;",0x22E9,0x0},{"succsim;",0x227F,0x0},{"sum;",0x2211,0x0},
	{"sung;",0x266A,0x0},{"sup1",0x00B9,0x0},{"sup1;",0x00B9,0x0},{"sup2",0x00B2,0x0},
	{"sup2;",0x00B2,0x0},{"sup3",0x00B3,0x0},{"sup3;",0x00B3,0x0},{"sup;",0x2283,0x0},
	{"supE;",0x2AC6,0x0},{"supdot;",0x2ABE,0x0},{"supdsub;",0x2AD8,0x0},{"supe;",0x2287,0x0},
	{"supedot;",0x2AC4,0x0},{"suphsol;",0x27C9,0x0},{"suphsub;",0x2AD7,0x0},
	{"suplarr;",0x297B,0x0},{"supmult;",0x2AC2,0x0},{"supnE;",0x2ACC,0x0},{"supne;",0x228B,0x0},
	{"supplus;",0x2AC0,0x0},{"supset;",0x2283,0x0},{"supseteq;",0x2287,0x0},
	{"supseteqq;",0x2AC6,0x0},{"supsetneq;",0x228B,0x0},{"supsetneqq;",0x2ACC,0x0},
	{"supsim;",0x2AC8,0x0},{"supsub;",0x2AD4,0x0},{"supsup;",0x2AD6,0x0},{"swArr;",0x21D9,0x0},
	{"swarhk;",0x2926,0x0},{"swarr;",0x2199,0x0},{"swarrow;",0x2199,0x0},{"swnwar;",0x292A,0x0},
	{"szlig",0x00DF,0x0},{"szlig;",0x00DF,0x0},{"target;",0x2316,0x0},{"tau;",0x03C4,0x0},
	{"tbrk;",0x23B4,0x0},{"tcaron;",0x0165,0x0},{"tcedil;",0x0163,0x0},{"tcy;",0x0442,0x0},
	{"tdot;",0x20DB,0x0},{"telrec;",0x2315,0x0},{"tfr;",0x1D531,0x0},{"there4;",0x2234,0x0},
	{"therefore;",0x2234,0x0},{"theta;",0x03B8,0x0},{"thetasym;",0x03D1,0x0},
	{"thetav;",0x03D1,0x0},{"thickapprox;",0x2248,0x0},{"thicksim;",0x223C,0x0},
	{"thinsp;",0x2009,0x0},{"thkap;",0x2248,0x0},{"thksim;",0x223C,0x0},{"thorn",0x00FE,0x0},
	{"thorn;",0x00FE,0x0},{"tilde;",0x02DC,0x0},{"times",0x00D7,0x0},{"times;",0x00D7,0x0},
	{"timesb;",0x22A0,0x0},{"timesbar;",0x2A31,0x0},{"timesd;",0x2A30,0x0},{"tint;",0x222D,0x0},
	{"toea;",0x2928,0x0},{"top;",0x22A4,0x0},{"topbot;",0x2336,0x0},{"topcir;",0x2AF1,0x0},
	{"topf;",0x1D565,0x0},{"topfork;",0x2ADA,0x0},{"tosa;",0x2929,0x0},{"tprime;",0x2034,0x0},
	{"trade;",0x2122,0x0},{"triangle;",0x25B5,0x0},{"triangledown;",0x25BF,0x0},
	{"triangleleft;",0x25C3,0x0},{"trianglelefteq;",0x22B4,0x0},{"triangleq;",0x225C,0x0},
	{"triangleright;",0x25B9,0x0},{"trianglerighteq;",0x22B5,0x0},{"tridot;",0x25EC,0x0},
	{"trie;",0x225C,0x0},{"triminus;",0x2A3A,0x0},{"triplus;",0x2A39,0x0},{"trisb;",0x29CD,0x0},
	{"tritime;",0x2A3B,0x0},{"trpezium;",0x23E2,0x0},{"tscr;",0x1D4C9,0x0},{"tscy;",0x0446,0x0},
	{"tshcy;",0x045B,0x0},{"tstrok;",0x0167,0x0},{"twixt;",0x226C,0x0},
	{"twoheadleftarrow;",0x219E,0x0},{"twoheadrightarrow;",0x21A0,0x0},{"uArr;",0x21D1,0x0},
	{"uHar;",0x2963,0x0},{"uacute",0x00FA,0x0},{"uacute;",0x00FA,0x0},{"uarr;",0x2191,0x0},
	{"ubrcy;",0x045E,0x0},{"ubreve;",0x016D,0x0},{"ucirc",0x00FB,0x0},{"ucirc;",0x00FB,0x0},
	{"ucy;",0x0443,0x0},{"udarr;",0x21C5,0x0},{"udblac;",0x0171,0x0},{"udhar;",0x296E,0x0},
	{"ufisht;",0x297E,0x0},{"ufr;",0x1D532,0x0},{"ugrave",0x00F9,0x0},{"ugrave;",0x00F9,0x0},
	{"uharl;",0x21BF,0x0},{"uharr;",0x21BE,0x0},{"uhblk;",0x2580,0x0},{"ulcorn;",0x231C,0x0},
	{"ulcorner;",0x231C,0x0},{"ulcrop;",0x230F,0x0},{"ultri;",0x25F8,0x0},{"umacr;",0x016B,0x0},
	{"uml",0x00A8,0x0},{"uml;",0x00A8,0x0},{"uogon;",0x0173,0x0},{"uopf;",0x1D566,0x0},
	{"uparrow;",0x2191,0x0},{"updownarrow;",0x2195,0x0},{"upharpoonleft;",0x21BF,0x0},
	{"upharpoonright;",0x21BE,0x0},{"uplus;",0x228E,0x0},{"upsi;",0x03C5,0x0},
	{"upsih;",0x03D2,0x0},{"upsilon;",0x03C5,0x0},{"upuparrows;",0x21C8,0x0},
	{"urcorn;",0x231D,0x0},{"urcorner;",0x231D,0x0},{"urcrop;",0x230E,0x0},{"uring;",0x016F,0x0},
	{"urtri;",0x25F9,0x0},{"uscr;",0x1D4CA,0x0},{"utdot;",0x22F0,0x0},{"utilde;",0x0169,0x0},
	{"utri;",0x25B5,0x0},{"utrif;",0x25B4,0x0},{"uuarr;",0x21C8,0x0},{"uuml",0x00FC,0x0},
	{"uuml;",0x00FC,0x0},{"uwangle;",0x29A7,0x0},{"vArr;",0x21D5,0x0},{"vBar;",0x2AE8,0x0},
	{"vBarv;",0x2AE9,0x0},{"vDash;",0x22A8,0x0},{"vangrt;",0x299C,0x0},{"varepsilon;",0x03F5,0x0},
	{"varkappa;",0x03F0,0x0},{"varnothing;",0x2205,0x0},{"varphi;",0x03D5,0x0},
	{"varpi;",0x03D6,0x0},{"varpropto;",0x221D,0x0},{"varr;",0x2195,0x0},{"varrho;",0x03F1,0x0},
	{"varsigma;",0x03C2,0x0},{"varsubsetneq;",0x228A,0xFE00},{"varsubsetneqq;",0x2ACB,0xFE00},
	{"varsupsetneq;",0x228B,0xFE00},{"varsupsetneqq;",0x2ACC,0xFE00},{"vartheta;",0x03D1,0x0},
	{"vartriangleleft;",0x22B2,0x0},{"vartriangleright;",0x22B3,0x0},{"vcy;",0x0432,0x0},
	{"vdash;",0x22A2,0x0},{"vee;",0x2228,0x0},{"veebar;",0x22BB,0x0},{"veeeq;",0x225A,0x0},
	{"vellip;",0x22EE,0x0},{"verbar;",0x007C,0x0},{"vert;",0x007C,0x0},{"vfr;",0x1D533,0x0},
	{"vltri;",0x22B2,0x0},{"vnsub;",0x2282,0x20D2},{"vnsup;",0x2283,0x20D2},{"vopf;",0x1D567,0x0},
	{"vprop;",0x221D,0x0},{"vrtri;",0x22B3,0x0},{"vscr;",0x1D4CB,0x0},{"vsubnE;",0x2ACB,0xFE00},
	{"vsubne;",0x228A,0xFE00},{"vsupnE;",0x2ACC,0xFE00},{"vsupne;",0x228B,0xFE00},
	{"vzigzag;",0x299A,0x0},{"wcirc;",0x0175,0x0},{"wedbar;",0x2A5F,0x0},{"wedge;",0x2227,0x0},
	{"wedgeq;",0x2259,0x0},{"weierp;",0x2118,0x0},{"wfr;",0x1D534,0x0},{"wopf;",0x1D568,0x0},
	{"wp;",0x2118,0x0},{"wr;",0x2240,0x0},{"wreath;",0x2240,0x0},{"wscr;",0x1D4CC,0x0},
	{"xcap;",0x22C2,0x0},{"xcirc;",0x25EF,0x0},{"xcup;",0x22C3,0x0},{"xdtri;",0x25BD,0x0},
	{"xfr;",0x1D535,0x0},{"xhArr;",0x27FA,0x0},{"xharr;",0x27F7,0x0},{"xi;",0x03BE,0x0},
	{"xlArr;",0x27F8,0x0},{"xlarr;",0x27F5,0x0},{"xmap;",0x27FC,0x0},{"xnis;",0x22FB,0x0},
	{"xodot;",0x2A00,0x0},{"xopf;",0x1D569,0x0},{"xoplus;",0x2A01,0x0},{"xotime;",0x2A02,0x0},
	{"xrArr;",0x27F9,0x0},{"xrarr;",0x27F6,0x0},{"xscr;",0x1D4CD,0x0},{"xsqcup;",0x2A06,0x0},
	{"xuplus;",0x2A04,0x0},{"xutri;",0x25B3,0x0},{"xvee;",0x22C1,0x0},{"xwedge;",0x22C0,0x0},
	{"yacute",0x00FD,0x0},{"yacute;",0x00FD,0x0},{"yacy;",0x044F,0x0},{"ycirc;",0x0177,0x0},
	{"ycy;",0x044B,0x0},{"yen",0x00A5,0x0},{"yen;",0x00A5,0x0},{"yfr;",0x1D536,0x0},
	{"yicy;",0x0457,0x0},{"yopf;",0x1D56A,0x0},{"yscr;",0x1D4CE,0x0},{"yucy;",0x044E,0x0},
	{"yuml",0x00FF,0x0},{"yuml;",0x00FF,0x0},{"zacute;",0x017A,0x0},{"zcaron;",0x017E,0x0},
	{"zcy;",0x0437,0x0},{"zdot;",0x017C,0x0},{"zeetrf;",0x2128,0x0},{"zeta;",0x03B6,0x0},
	{"zfr;",0x1D537,0x0},{"zhcy;",0x0436,0x0},{"zigrarr;",0x21DD,0x0},{"zopf;",0x1D56B,0x0},
	{"zscr;",0x1D4CF,0x0},{"zwj;",0x200D,0x0},{"zwnj;",0x200C,0x0},
};
/* Compare a table name with the first n bytes of zKey, as strcmp would compare
 * the name with that prefix as a whole string. */
static int Html5EntCmp(const char *zName,const char *zKey,int n)
{
	int i;
	for( i = 0 ; i < n ; ++i ){
		if( zName[i] != zKey[i] ){
			return zName[i] == 0 ? -1 : (int)(unsigned char)zName[i] - (int)(unsigned char)zKey[i];
		}
	}
	return zName[n] == 0 ? 0 : 1;
}
/* The index of the name zKey[0..n) exactly, or -1. */
static int Html5EntFind(const char *zKey,int n)
{
	int iLo = 0,iHi = (int)SX_ARRAYSIZE(aHtml5Ent) - 1;
	while( iLo <= iHi ){
		int iMid = (iLo + iHi) / 2;
		int iCmp = Html5EntCmp(aHtml5Ent[iMid].zName,zKey,n);
		if( iCmp == 0 ){
			return iMid;
		}
		if( iCmp < 0 ){
			iLo = iMid + 1;
		}else{
			iHi = iMid - 1;
		}
	}
	return -1;
}
/* Does some name START with zKey[0..n)?  The first name not below the prefix
 * is the only candidate. */
static int Html5EntPrefix(const char *zKey,int n)
{
	int iLo = 0,iHi = (int)SX_ARRAYSIZE(aHtml5Ent);
	while( iLo < iHi ){
		int iMid = (iLo + iHi) / 2;
		if( Html5EntCmp(aHtml5Ent[iMid].zName,zKey,n) < 0 ){
			iLo = iMid + 1;
		}else{
			iHi = iMid;
		}
	}
	return iLo < (int)SX_ARRAYSIZE(aHtml5Ent)
		&& SyMemcmp(aHtml5Ent[iLo].zName,zKey,(sxu32)n) == 0;
}

/*
 * The HTML5 tokenizer and tree constructor behind `Dom\HTMLDocument`'s two
 * parsing producers.
 *
 * php 8.4 parses HTML for the namespaced tree through lexbor, and the shape it
 * answers is NOT libxml's `htmlReadMemory`: libxml mints no `<head>` for a
 * document that states none and no `<tbody>` around a bare `<tr>`, where the
 * HTML5 tree construction algorithm mints both.  Nothing in libxml can be asked
 * for that shape, so the algorithm is written here, over libxml's tree as the
 * output type -- the same tree every other door of this family already reads.
 *
 * What the file owes the rest of the engine is one entry point, PH7_Html5Parse:
 * source bytes in, an xmlDocPtr out, and every diagnostic handed back through a
 * callback so the two doors can name themselves in it.  It never touches a
 * ph7_context, which is what keeps the algorithm testable against the one thing
 * that decides it -- the tree a document produces.
 *
 * The tokenizer is the spec's states reachable from an HTML (never foreign)
 * insertion point: data, the tag and attribute states, comments, doctype, and
 * the two text-only variants (RCDATA for `<title>`/`<textarea>`, RAWTEXT for
 * `<style>`, `<script>` and their kin) that the tree constructor arms by name.
 * Character references resolve through the name table at the top of this file,
 * plus the numeric forms and their C1 replacement table.
 *
 * The tree constructor runs the insertion modes down to `in body` and then
 * reads the OPEN ELEMENT STACK rather than carrying separate table modes: the
 * only thing `in table` and its three children decide is which implied element
 * a `<tr>` or a `<td>` needs above it, and the stack already says.
 */

#define HTML5_NS "http://www.w3.org/1999/xhtml"
/*
 * The two namespaces a `<svg>` or a `<math>` start tag switches the tree into,
 * and the two an adjusted attribute name is moved into.  A foreign element is
 * namespaced whatever the document's options say: `HTML_NO_DEFAULT_NS` speaks
 * about the HTML declaration alone, because an SVG subtree that lost its
 * namespace would stop being SVG rather than stop being decorated.
 */
#define HTML5_SVG_NS   "http://www.w3.org/2000/svg"
#define HTML5_MATH_NS  "http://www.w3.org/1998/Math/MathML"
#define HTML5_XLINK_NS "http://www.w3.org/1999/xlink"
#define HTML5_XMLNS_NS "http://www.w3.org/2000/xmlns/"
#define HTML5_XML_NS   "http://www.w3.org/XML/1998/namespace"
/* ...as the three answers to "which rules does this element parse under". */
#define HTML5_NSK_HTML 0
#define HTML5_NSK_SVG  1
#define HTML5_NSK_MATH 2

/* Parse flags; the door maps php's option bits onto these. */
#define HTML5_NOIMPLIED    0x01   /* LIBXML_HTML_NOIMPLIED */
#define HTML5_NO_DEF_NS    0x02   /* Dom\HTML_NO_DEFAULT_NS */

/* Token kinds */
#define HTML5_TOK_EOF      0
#define HTML5_TOK_TEXT     1
#define HTML5_TOK_START    2
#define HTML5_TOK_END      3
#define HTML5_TOK_COMMENT  4
#define HTML5_TOK_DOCTYPE  5

/*
 * Insertion modes.  The table modes past IN_BODY are decided by the open
 * stack, but the three frameset ones cannot be: a frameset document has no
 * body at all, and what it accepts is a closed list rather than a question
 * about what is open.
 */
#define HTML5_M_INITIAL      0
#define HTML5_M_BEFORE_HTML  1
#define HTML5_M_BEFORE_HEAD  2
#define HTML5_M_IN_HEAD      3
#define HTML5_M_AFTER_HEAD   4
#define HTML5_M_IN_BODY      5
#define HTML5_M_AFTER_BODY   6
#define HTML5_M_IN_FRAMESET  7
#define HTML5_M_AFTER_FRAMESET 8
#define HTML5_M_AFTER_AFTER_FRAMESET 9
#define HTML5_M_AFTER_AFTER_BODY 12
/* A template whose content began with a <col>: the spec's `in column group`,
 * with the template -- never a colgroup -- as the current node. */
#define HTML5_M_TMPL_COLGROUP 13
/* Marks a parked mode on the template stack: that template's content began
 * with a table tag, so the table modes are its own -- and which one it began
 * in: `in table` (a caption, colgroup or row group), `in table body` (a row)
 * or `in row` (a cell). */
#define HTML5_TMPL_TABLE 0x100
#define HTML5_TMPL_TBODY 0x200
#define HTML5_TMPL_ROW   0x400
#define HTML5_TMPL_KIND  0x700
#define HTML5_M_IN_TEMPLATE  10
/*
 * `in head noscript` cannot be answered from the open stack either: what it
 * accepts is a closed list, and everything else CLOSES the noscript and is
 * re-run one mode out.
 */
#define HTML5_M_IN_HEAD_NOSCRIPT 11

/* Text-only element flavours the tree constructor arms the tokenizer with. */
#define HTML5_TEXT_NONE    0
#define HTML5_TEXT_RCDATA  1
#define HTML5_TEXT_RAW     2
/*
 * `<plaintext>` has no end tag at all: the state it switches the tokenizer
 * into is never left, so every remaining byte of the document is its text.
 */
#define HTML5_TEXT_PLAIN   3

typedef struct html5_attr html5_attr;
struct html5_attr {
	sxu32 nNameOfs;  /* offset into sAttrBuf of the NUL-terminated name  */
	sxu32 nValOfs;   /* offset into sAttrBuf of the NUL-terminated value */
};

typedef struct html5_parser html5_parser;
struct html5_parser {
	const unsigned char *zIn;      /* normalized source (CRLF and CR folded) */
	sxu32 nIn;
	sxu32 iPos;
	sxu32 iLine;                   /* 1-based, of the NEXT byte */
	sxu32 iCol;                    /* 1-based, of the NEXT byte */
	SyMemBackend *pAlloc;
	xmlDocPtr pDoc;
	xmlNsPtr pNs;                  /* the XHTML declaration of the current root */
	int iFlags;
	int iMode;
	int iText;                     /* armed text flavour for the next token   */
	SySet sOpen;                   /* xmlNodePtr, the open element stack      */
	SySet sFmt;                    /* xmlNodePtr, the active formatting list;
	                                * a 0 entry is the spec's MARKER          */
	SySet sTmpl;                   /* int, the insertion mode each open
	                                * `<template>` will be handed back        */
	xmlNodePtr pHead;
	xmlNodePtr pHtml;
	/* the current token */
	int iTok;
	SyBlob sName;                  /* tag or doctype name, folded, NUL-ended  */
	SyBlob sBuf;                   /* text or comment data                    */
	SyBlob sLastTxt;               /* the last data-state text token, decoded */
	sxu32 iLastTxtEnd;             /* ...and the input offset it ended at     */
	SyBlob sPubId;                 /* the doctype's public identifier         */
	SyBlob sSysId;                 /* ... and its system identifier           */
	int bDocSys;                   /* was a system identifier spelled at all? */
	int bDocEof;                   /* did the end of the input end the doctype? */
	sxu32 iNulAt;                  /* where the text token's first NUL sat once
	                                * NULs are gone, or (sxu32)-1: whitespace
	                                * past it is no LEADING whitespace -- the NUL
	                                * already took the token out of the modes
	                                * that ignore it */
	int bForceQuirks;              /* THIS doctype's force-quirks flag        */
	int bQuirks;                   /* the DOCUMENT is in quirks mode          */
	SyBlob sAttrBuf;
	SySet sAttr;
	int bSelfClose;
	int bTextTok;                  /* the token is an armed element's TEXT     */
	sxu32 iRunErrAt;               /* the run (its iRunStart + 1) a run error last
	                                * named, and the span it named it by: a NUL
	                                * error in the same run takes that span      */
	sxu32 iRunErrLine,iRunErrCol,iRunErrCol2;
	int bTableTextErr;             /* table text with a non-space byte is pending:
	                                * the next non-text token reports it        */
	int bSkipLf;                   /* a pre/listing/textarea start tag just went
	                                * in: the NEXT token's leading LF is dropped */
	xmlNodePtr pTextEl;            /* the RCDATA/RAWTEXT element that armed it */
	int bFoster;                   /* this token's content leaves the table    */
	int bFramesetOk;               /* may a `<frameset>` still replace the body */
	int bHtmlRules;  /* this token skips the namespace question exactly once */
	int bCloseP;     /* a `</p>` minted a `<p>`; close it once the token is done */
	sxu32 iTokLine,iTokCol,iTokCol2;  /* the NAME's span, which is what php prints */
	sxu32 iNodeLine;               /* where the current TOKEN starts: the line a
	                                * node built from it answers getLineNo() with */
	sxu32 iTxtLine,iTxtCol,iTxtCol2;  /* a data-state TEXT token's span */
	int bTxtLt;      /* ...and whether it ended at a `<` rather than the input's end */
	/* lexbor's text token is a RUN this tokenizer hands out in pieces: it
	 * starts at the first text byte after a real token and goes on past a
	 * stray `<` or a dropped `</>` to the next tag, comment or doctype. */
	int bRunOpen;
	sxu32 iRunStart,iRunLine,iRunCol;
	sxu32 nRunWs;    /* DECODED whitespace bytes the initial mode skipped of it */
	/* The fragment parsing algorithm's CONTEXT element (innerHTML/outerHTML):
	 * a detached stand-in pushed above the root, which every question about
	 * the current node sees -- the table, select and foreign rules read the
	 * stack here -- and no walk by NAME does, because the spec's stack holds
	 * the root alone. It is never popped; what it collects is the result. */
	xmlNodePtr pFloor;
	int iCtxText;
	/* The spec's form element pointer: the last `<form>` inserted outside a
	 * template, which a second `<form>` defers to and `</form>` closes --
	 * by identity, wherever it now sits on the stack. */
	xmlNodePtr pForm;
	/* LIBXML_HTML_NOIMPLIED, php's way: the tree is built in full and the
	 * html, head and body the SOURCE did not write are taken out afterwards
	 * (Html5NoImpliedPost). Which were written is lexbor's own record: an
	 * `<html>` met in before html, a `<head>` in before head, a `<body>` in
	 * after head. */
	int bNoImplied;
	int bExplHtml,bExplHead,bExplBody;    /* the context's tokenizer state: text to the END of input */
	void (*xErr)(void *,const char *,const char *,sxu32,sxu32,sxu32);
	void *pErrUser;
};

/*
 * The elements that never take children, so a start tag is the whole element
 * and an end tag for one is ignored.
 */
static const char * const azHtml5Void[] = {
	"area","base","basefont","bgsound","br","col","embed","frame","hr","img",
	"input","keygen","link","meta","param","source","track","wbr"
};
/* `<title>` and `<textarea>` take character references but no markup. */
static const char * const azHtml5Rcdata[] = { "textarea","title" };
/*
 * These take neither: everything to the matching end tag is one text node.
 * `<noscript>` is NOT here.  It is RAWTEXT only where the scripting flag is
 * set, and this parser -- like php's -- parses with scripting DISABLED, so a
 * `<noscript>` holds markup: in the body an ordinary element, in the head the
 * insertion mode of its own below.
 */
static const char * const azHtml5Raw[] = {
	"iframe","noembed","noframes","script","style","xmp"
};
/*
 * The head elements `in head noscript` keeps INSIDE the noscript.  It is not
 * azHtml5Head: a `<base>`, `<script>`, `<template>` or `<title>` written there
 * is the mode's anything-else branch, so it closes the noscript and lands in
 * the head beside it.
 */
static const char * const azHtml5HeadNoscript[] = {
	"basefont","bgsound","link","meta","noframes","style"
};
/*
 * A start tag that closes an open `<p>`.  This is the spec's list verbatim: it
 * is the one piece of `in body` that cannot be derived from the stack, because
 * it is a property of the tag being opened rather than of what is open.
 *
 * `table` is the one row with a condition on it -- it closes a `<p>` only when
 * the document is NOT in quirks mode -- and it is the only thing quirks mode
 * decides in this parser.  Swept: of the whole list, `table` under
 * `<body><p>a<NAME>` is the only name whose answer moves with the doctype.
 */
static const char * const azHtml5ClosesP[] = {
	"address","article","aside","blockquote","center","dd","details","dialog","dir",
	"div","dl","dt","fieldset","figcaption","figure","footer","form","h1","h2","h3",
	"h4","h5","h6","header","hgroup","hr","li","listing","main","menu","nav","ol","p",
	"plaintext","pre","search","section","summary","table","ul","xmp"
};
/*
 * A doctype that puts the document in QUIRKS mode.  The three lists below are
 * matched against the identifiers LOWERCASED, because every comparison the
 * question makes is ASCII case-insensitive -- `-//w3c//dtd html 4.01
 * transitional//en` is the same answer as the spelling with capitals, and the
 * IBM system identifier answers under `HTTP://WWW.IBM.COM/...` too.
 *
 * `azHtml5QuirksPubPfx` is matched as a PREFIX, so a public identifier that
 * carries a trailing `//EN` still answers; the other two are matched whole.
 * Swept out of php rather than read off the spec: all 55 prefixes were asked
 * with and without a system identifier, in both cases, and the near misses
 * (`-//IETF//DTD HTML 4.0//EN`, `-//W3C//DTD HTML 3.3//EN`, a leading space)
 * were asked too, to prove the list is not merely a substring test.
 */
static const char * const azHtml5QuirksPubPfx[] = {
	"+//silmaril//dtd html pro v0r11 19970101//",
	"-//as//dtd html 3.0 aswedit + extensions//",
	"-//advasoft ltd//dtd html 3.0 aswedit + extensions//",
	"-//ietf//dtd html 2.0 level 1//",
	"-//ietf//dtd html 2.0 level 2//",
	"-//ietf//dtd html 2.0 strict level 1//",
	"-//ietf//dtd html 2.0 strict level 2//",
	"-//ietf//dtd html 2.0 strict//",
	"-//ietf//dtd html 2.0//",
	"-//ietf//dtd html 2.1e//",
	"-//ietf//dtd html 3.0//",
	"-//ietf//dtd html 3.2 final//",
	"-//ietf//dtd html 3.2//",
	"-//ietf//dtd html 3//",
	"-//ietf//dtd html level 0//",
	"-//ietf//dtd html level 1//",
	"-//ietf//dtd html level 2//",
	"-//ietf//dtd html level 3//",
	"-//ietf//dtd html strict level 0//",
	"-//ietf//dtd html strict level 1//",
	"-//ietf//dtd html strict level 2//",
	"-//ietf//dtd html strict level 3//",
	"-//ietf//dtd html strict//",
	"-//ietf//dtd html//",
	"-//metrius//dtd metrius presentational//",
	"-//microsoft//dtd internet explorer 2.0 html strict//",
	"-//microsoft//dtd internet explorer 2.0 html//",
	"-//microsoft//dtd internet explorer 2.0 tables//",
	"-//microsoft//dtd internet explorer 3.0 html strict//",
	"-//microsoft//dtd internet explorer 3.0 html//",
	"-//microsoft//dtd internet explorer 3.0 tables//",
	"-//netscape comm. corp.//dtd html//",
	"-//netscape comm. corp.//dtd strict html//",
	"-//o'reilly and associates//dtd html 2.0//",
	"-//o'reilly and associates//dtd html extended 1.0//",
	"-//o'reilly and associates//dtd html extended relaxed 1.0//",
	"-//sq//dtd html 2.0 hotmetal + extensions//",
	"-//softquad software//dtd hotmetal pro 6.0::19990601::extensions to html 4.0//",
	"-//softquad//dtd hotmetal pro 4.0::19971010::extensions to html 4.0//",
	"-//spyglass//dtd html 2.0 extended//",
	"-//sun microsystems corp.//dtd hotjava html//",
	"-//sun microsystems corp.//dtd hotjava strict html//",
	"-//w3c//dtd html 3 1995-03-24//",
	"-//w3c//dtd html 3.2 draft//",
	"-//w3c//dtd html 3.2 final//",
	"-//w3c//dtd html 3.2//",
	"-//w3c//dtd html 3.2s draft//",
	"-//w3c//dtd html 4.0 frameset//",
	"-//w3c//dtd html 4.0 transitional//",
	"-//w3c//dtd html experimental 19960712//",
	"-//w3c//dtd html experimental 970421//",
	"-//w3c//dtd w3 html//",
	"-//w3o//dtd w3 html 3.0//",
	"-//webtechs//dtd mozilla html 2.0//",
	"-//webtechs//dtd mozilla html//"
};
/* The public identifiers that answer only when spelled WHOLE. */
static const char * const azHtml5QuirksPubEq[] = {
	"-//w3o//dtd w3 html strict 3.0//en//",
	"-/w3c/dtd html 4.0 transitional/en",
	"html"
};
/*
 * The two prefixes that answer only when NO system identifier was spelled.
 * Spelling one turns them into the spec's LIMITED quirks (2), which is not
 * quirks for the parser's own question but is for the selector engine's.
 */
static const char * const azHtml5QuirksPubNoSys[] = {
	"-//w3c//dtd html 4.01 frameset//",
	"-//w3c//dtd html 4.01 transitional//"
};
/* The one system identifier that answers by itself. */
#define HTML5_QUIRKS_SYS \
	"http://www.ibm.com/data/dtd/v11/ibmxhtml1-transitional.dtd"

/*
 * The start tags that make a later `<frameset>` unwritable -- the spec's
 * frameset-ok flag, swept out of php rather than read off the list, because
 * the two disagree in one place: php clears the flag for `<input type=HIDDEN>`
 * where the spec asks for an ASCII case-INSENSITIVE match, so the comparison
 * below is the byte one php makes.  `<body>` is here too, but only its
 * explicit spelling clears the flag, so it is handled where a body is opened
 * rather than by name.
 */
static const char * const azHtml5NoFrameset[] = {
	"applet","area","br","button","dd","dt","embed","hr","iframe","image",
	"img","keygen","li","listing","marquee","object","plaintext","pre",
	"select","table","textarea","wbr","xmp"
};
/* The elements the head collects, wherever in the source they are spelled. */
static const char * const azHtml5Head[] = {
	"base","basefont","bgsound","link","meta","noframes","script","style",
	"template","title"
};
/*
 * The formatting elements: the ones an end tag does not simply close, because
 * a document that leaves one open across a close has it REOPENED after it.
 */
static const char * const azHtml5Fmt[] = {
	"a","b","big","code","em","font","i","nobr","s","small","strike","strong",
	"tt","u"
};
/*
 * The `special` category.  Only two questions ask it: which open element is
 * the `furthest block` an adoption moves out of, and which start tags skip the
 * reconstruction (everything here but the handful listed in Html5Reconstructs).
 */
static const char * const azHtml5Special[] = {
	"address","applet","area","article","aside","base","basefont","bgsound",
	"blockquote","body","br","button","caption","center","col","colgroup","dd",
	"details","dir","div","dl","dt","embed","fieldset","figcaption","figure",
	"footer","form","frame","frameset","h1","h2","h3","h4","h5","h6","head",
	"header","hgroup","hr","html","iframe","img","input","keygen","li","link",
	"listing","main","marquee","menu","meta","nav","noembed","noframes",
	"noscript","object","ol","p","param","plaintext","pre","script","search",
	"section","select","source","style","summary","table","tbody","td",
	"template","textarea","tfoot","th","thead","title","tr","track","ul","wbr",
	"xmp"
};
/* The elements "generate implied end tags" closes. */
static const char * const azHtml5ImpliedEnd[] = {
	"dd","dt","li","optgroup","option","p","rb","rp","rt","rtc"
};
/* The elements a scope question stops at -- a select among them, as php's
 * parser has it: what is open outside a select is not in scope inside it. */
static const char * const azHtml5Scope[] = {
	"applet","caption","html","marquee","object","select","table","td","template","th"
};
/*
 * The elements whose contents are their own formatting world: opening one
 * parks a MARKER on the list, and popping it clears back past that marker, so
 * a `<b>` left open outside is not reopened inside -- nor the other way.
 */
static const char * const azHtml5FmtMark[] = {
	"applet","caption","marquee","object","td","th"
};
/*
 * The special elements whose start tag reconstructs anyway.  Everything NOT
 * special reconstructs; these are the exceptions on the other side, and the
 * rest of the special list (the block containers, the head elements and the
 * table internals) does not.
 */
static const char * const azHtml5ReconSpecial[] = {
	"applet","area","br","button","embed","img","input","keygen","marquee",
	"noscript","object","select","wbr","xmp"
};
/*
 * The start tags a table's own insertion modes handle.  Everything else
 * spelled while a table, a row group or a row is the current node is content
 * the table cannot hold, and is FOSTER PARENTED -- moved out to just before
 * the table rather than left inside it.  `<form>` and a hidden `<input>` are
 * on this list too but are asked for by name: `<input>` only qualifies when
 * its `type` says `hidden`.
 */
static const char * const azHtml5TableOwn[] = {
	"caption","col","colgroup","script","style","table","tbody","td","template",
	"tfoot","th","thead","tr"
};
/*
 * The table furniture, written where no table is open.  Each of these names
 * belongs to a table's own insertion mode, and `in body` -- which is where one
 * arrives when the source forgot the `<table>`, or put the tag inside a
 * `<select>` or a `<p>` -- DROPS it and carries on, so the text after it lands
 * in whatever was already open rather than inside an element nothing can nest.
 *
 * `head` and `frame` are the same refusal and are answered on their own, because
 * they are dropped whether or not a table is open.
 */
static const char * const azHtml5NoTable[] = {
	"caption","col","colgroup","tbody","td","tfoot","th","thead","tr"
};

/* sx has no NUL-terminated comparator; every name here is one. */
/*
 * SyBlobNullAppend terminates a blob without counting the NUL, which is what
 * every reader of one wants -- but the attribute buffer packs name after value
 * after name and reads each back by offset, so its separators have to be real
 * bytes or the next append lands on top of them.
 */
static void Html5EndStr(SyBlob *pBlob)
{
	char zNul = 0;
	SyBlobAppend(pBlob,&zNul,1);
}
static int Html5Eq(const char *zLeft,const char *zRight)
{
	sxu32 n = SyStrlen(zLeft);
	return n == SyStrlen(zRight) && SyMemcmp(zLeft,zRight,n) == 0;
}
static int Html5NameIn(const char * const *apList,int nList,const char *zName)
{
	int i;
	for( i = 0 ; i < nList ; ++i ){
		if( Html5Eq(apList[i],zName) ){
			return 1;
		}
	}
	return 0;
}
#define HTML5_IN(L,z) Html5NameIn((L),(int)SX_ARRAYSIZE(L),(z))

/* ------------------------------------------------------------------ *
 * The tokenizer
 * ------------------------------------------------------------------ */

/* The tokenizer asks the tree exactly one question -- see the CDATA branch. */
static xmlNodePtr Html5Top(html5_parser *p);
static int Html5NsKind(xmlNodePtr pEl);
static int Html5ForeignScopeEl(xmlNodePtr pEl);

static int Html5Peek(html5_parser *p,sxu32 nAhead)
{
	return (p->iPos + nAhead < p->nIn) ? p->zIn[p->iPos + nAhead] : -1;
}
static int Html5Read(html5_parser *p)
{
	int c;
	if( p->iPos >= p->nIn ){
		return -1;
	}
	c = p->zIn[p->iPos++];
	if( c == '\n' ){
		p->iLine++;
		p->iCol = 1;
	}else if( (c & 0xC0) != 0x80 ){
		/* lexbor's columns count CODE POINTS: a UTF-8 continuation byte does
		 * not move the column (the lengths its spans add stay bytes) */
		p->iCol++;
	}
	return c;
}
/* A fragment context that runs one of the table modes (see Html5FloorMode). */
static int Html5FloorIsTable(const char *zFloor)
{
	return zFloor && (Html5Eq(zFloor,"table") || Html5Eq(zFloor,"tbody")
		|| Html5Eq(zFloor,"thead") || Html5Eq(zFloor,"tfoot") || Html5Eq(zFloor,"tr"));
}
static int Html5IsSpace(int c)
{
	return c == ' ' || c == '\n' || c == '\t' || c == '\f' || c == '\r';
}
/*
 * The tree constructor's whitespace is not the tokenizer's.  A run reaching a
 * mode that IGNORES whitespace -- or that keeps only the leading whitespace of
 * a run and hands the rest one mode out -- stops at a form feed, which php
 * reads as content there: `<head>\f<title>` closes the head where
 * `<head> <title>` does not, and a `\f` before `<html>` is body text rather
 * than nothing.  It is whitespace again wherever a run is KEPT rather than
 * dropped, which is why the frameset modes and the table's foster question
 * still ask `Html5IsSpace`.
 */
static int Html5IsIgnSpace(int c)
{
	return c != '\f' && Html5IsSpace(c);
}
static int Html5Lower(int c)
{
	return (c >= 'A' && c <= 'Z') ? c + 32 : c;
}
/* Does the source at the cursor spell `zWord`, case-insensitively? */
static int Html5LookWord(html5_parser *p,const char *zWord)
{
	sxu32 i;
	for( i = 0 ; zWord[i] != 0 ; ++i ){
		int c = Html5Peek(p,i);
		if( c < 0 || Html5Lower(c) != Html5Lower((unsigned char)zWord[i]) ){
			return 0;
		}
	}
	return 1;
}
static void Html5Skip(html5_parser *p,sxu32 n)
{
	while( n-- > 0 ){
		Html5Read(p);
	}
}
static void Html5Err(html5_parser *p,const char *zKind,const char *zName,
	sxu32 iLine,sxu32 iCol,sxu32 iCol2)
{
	if( p->bNoImplied && iLine == 1
	 && Html5Eq(zName,"unexpected-token-in-initial-mode") ){
		/* php mimics libxml's silence about a missing doctype here */
		return;
	}
	if( p->xErr ){
		p->xErr(p->pErrUser,zKind,zName,iLine,iCol,iCol2);
	}
}
/* Append one code point as UTF-8. */
static void Html5PutUtf8(SyBlob *pOut,unsigned int c)
{
	unsigned char zBuf[4];
	int n = 0;
	if( c < 0x80 ){
		zBuf[n++] = (unsigned char)c;
	}else if( c < 0x800 ){
		zBuf[n++] = (unsigned char)(0xC0 | (c >> 6));
		zBuf[n++] = (unsigned char)(0x80 | (c & 0x3F));
	}else if( c < 0x10000 ){
		zBuf[n++] = (unsigned char)(0xE0 | (c >> 12));
		zBuf[n++] = (unsigned char)(0x80 | ((c >> 6) & 0x3F));
		zBuf[n++] = (unsigned char)(0x80 | (c & 0x3F));
	}else{
		zBuf[n++] = (unsigned char)(0xF0 | (c >> 18));
		zBuf[n++] = (unsigned char)(0x80 | ((c >> 12) & 0x3F));
		zBuf[n++] = (unsigned char)(0x80 | ((c >> 6) & 0x3F));
		zBuf[n++] = (unsigned char)(0x80 | (c & 0x3F));
	}
	SyBlobAppend(pOut,(const void *)zBuf,(sxu32)n);
}
/*
 * One source byte into a name, an attribute, a comment or a text-state run.
 * Every state but the data one REPLACES a NUL rather than passing it on: the
 * byte terminates a C string, so a tag name or a comment that kept one would
 * be truncated at it rather than carry it, and php's answer everywhere here
 * is the replacement character.
 */
static void Html5PutByte(SyBlob *pOut,int c)
{
	char zc = (char)c;
	if( zc != 0 ){
		SyBlobAppend(pOut,&zc,1);
	}else{
		Html5PutUtf8(pOut,0xFFFD);
	}
}
/*
 * The numeric reference's replacement table: the C1 block is not what the
 * bytes say it is, and every other refused value is the replacement character.
 */
static unsigned int Html5NumRepl(unsigned int c)
{
	static const unsigned int aC1[32] = {
		0x20AC,0x0081,0x201A,0x0192,0x201E,0x2026,0x2020,0x2021,
		0x02C6,0x2030,0x0160,0x2039,0x0152,0x008D,0x017D,0x008F,
		0x0090,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,
		0x02DC,0x2122,0x0161,0x203A,0x0153,0x009D,0x017E,0x0178
	};
	if( c >= 0x80 && c <= 0x9F ){
		return aC1[c - 0x80];
	}
	if( c == 0 || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF) ){
		return 0xFFFD;
	}
	return c;
}
/*
 * A character reference at the cursor, which has NOT yet consumed the `&`.
 * Anything that does not resolve is the literal text it was spelled with,
 * which is why the whole thing is written as "copy on failure".
 */
static void Html5CharRef(html5_parser *p,SyBlob *pOut,int bAttr)
{
	sxu32 iSave = p->iPos;
	sxu32 iLine = p->iLine,iCol = p->iCol;
	int c;
	Html5Read(p);  /* the '&' */
	c = Html5Peek(p,0);
	if( c == '#' ){
		unsigned int iVal = 0;
		int nDig = 0,bHex = 0;
		Html5Read(p);
		c = Html5Peek(p,0);
		if( c == 'x' || c == 'X' ){
			bHex = 1;
			Html5Read(p);
		}
		for(;;){
			c = Html5Peek(p,0);
			if( c < 0 ){
				break;
			}
			if( c >= '0' && c <= '9' ){
				iVal = iVal * (bHex ? 16 : 10) + (unsigned int)(c - '0');
			}else if( bHex && Html5Lower(c) >= 'a' && Html5Lower(c) <= 'f' ){
				iVal = iVal * 16 + (unsigned int)(Html5Lower(c) - 'a' + 10);
			}else{
				break;
			}
			if( iVal > 0x10FFFF ){
				iVal = 0x110000;   /* clamped; the table answers FFFD for it */
			}
			nDig++;
			Html5Read(p);
		}
		if( nDig < 1 ){
			/* `&#;`, `&#x;`, `&#xZ`: no reference at all, reported where the
			 * digits should have started */
			Html5Err(p,"tokenizer","absence-of-digits-in-numeric-character-reference",
				iLine,iCol + 2 + (sxu32)bHex,iCol + 2 + (sxu32)bHex);
			p->iPos = iSave;
			p->iLine = iLine;
			p->iCol = iCol;
			Html5Read(p);
			SyBlobAppend(pOut,"&",1);
			return;
		}
		{
			/* The numeric end state's diagnostics, in lexbor's order: the
			 * missing `;` first, then what the value is.  A value error sits
			 * on the `#` when the `;` was there, and on the character after
			 * the digits when it was not. */
			sxu32 iEnd = iCol + 2 + (sxu32)bHex + (sxu32)nDig;
			sxu32 iAt;
			const char *zWhat = 0;
			if( Html5Peek(p,0) == ';' ){
				Html5Read(p);
				iAt = iCol + 1;
			}else{
				if( Html5Peek(p,0) >= 0 ){
					Html5Err(p,"tokenizer","missing-semicolon-after-character-reference",
						iLine,iEnd,iEnd);
				}
				iAt = iEnd;
			}
			if( iVal == 0 ){
				zWhat = "null-character-reference";
			}else if( iVal > 0x10FFFF ){
				zWhat = "character-reference-outside-unicode-range";
			}else if( iVal >= 0xD800 && iVal <= 0xDFFF ){
				zWhat = "surrogate-character-reference";
			}else if( (iVal >= 0xFDD0 && iVal <= 0xFDEF) || (iVal & 0xFFFE) == 0xFFFE ){
				zWhat = "noncharacter-character-reference";
			}else if( iVal == 0x0D || (iVal < 0x20 && iVal != 0x09 && iVal != 0x0A && iVal != 0x0C)
			       || (iVal >= 0x7F && iVal <= 0x9F) ){
				zWhat = "control-character-reference";
			}
			if( zWhat ){
				Html5Err(p,"tokenizer",zWhat,iLine,iAt,iAt);
			}
		}
		Html5PutUtf8(pOut,Html5NumRepl(iVal));
		return;
	}
	/*
	 * A named reference, the spec's named character reference state: the
	 * longest run of input that is a name in the table wins -- `;` included
	 * when the name has one -- and lexbor walks its trie as far as the input
	 * follows SOME name, which is the column a missing `;` is reported at.
	 */
	{
		char zBuf[48];
		int n = 0,nb,k,iWalk = 0,m = 0,iHit = -1;
		for(;;){
			c = Html5Peek(p,(sxu32)n);
			if( c < 0 || n >= (int)sizeof(zBuf) - 2 ){
				break;
			}
			if( !((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
			   || (c >= '0' && c <= '9')) ){
				break;
			}
			zBuf[n++] = (char)c;
		}
		c = Html5Peek(p,(sxu32)n);   /* what follows the run */
		nb = n;
		if( c == ';' ){
			zBuf[nb++] = ';';
		}
		zBuf[nb] = 0;
		for( k = 1 ; k <= nb && Html5EntPrefix(zBuf,k) ; ++k ){
			iWalk = k;
		}
		for( k = iWalk ; k > 0 ; --k ){
			iHit = Html5EntFind(zBuf,k);
			if( iHit >= 0 ){
				m = k;
				break;
			}
		}
		if( iHit < 0 ){
			/* The ambiguous ampersand: a run of name characters a `;` ends is
			 * a reference to a name nobody declared. */
			if( n > 0 && c == ';' ){
				Html5Err(p,"tokenizer","unknown-named-character-reference",
					iLine,iCol + (sxu32)n + 1,iCol + (sxu32)n + 1);
			}
		}else{
			int bSemi = zBuf[m - 1] == ';';
			int cNext = m < n ? zBuf[m] : (m == n ? c : Html5Peek(p,(sxu32)m));
			/*
			 * In an attribute a reference that states no `;` and is followed
			 * by a name character or `=` is NOT one: that rule is what keeps
			 * a query string's `?a=1&copy=2` from becoming a copyright sign.
			 */
			if( !(bAttr && !bSemi && (cNext == '='
			   || (cNext >= 'a' && cNext <= 'z') || (cNext >= 'A' && cNext <= 'Z')
			   || (cNext >= '0' && cNext <= '9'))) ){
				if( !bSemi && cNext >= 0 ){
					/* (at the end of the input lexbor says nothing) */
					Html5Err(p,"tokenizer","missing-semicolon-after-character-reference",
						iLine,iCol + (sxu32)iWalk + 1,iCol + (sxu32)iWalk + 1);
				}
				Html5Skip(p,(sxu32)m);
				Html5PutUtf8(pOut,(unsigned int)aHtml5Ent[iHit].cp);
				if( aHtml5Ent[iHit].cp2 ){
					Html5PutUtf8(pOut,(unsigned int)aHtml5Ent[iHit].cp2);
				}
				return;
			}
		}
	}
	SyBlobAppend(pOut,"&",1);
}
/*
 * The attribute states, entered with the cursor past the tag name.  Answers 0
 * when the input ENDS inside the tag: the spec emits nothing for such a tag,
 * and php's tree has no trace of it.  The diagnostics are lexbor's, at its
 * columns -- most at the character that draws them, an unquoted value's at
 * the end of the TAG NAME (lexbor's own quirk), and an end tag's two at the
 * start of its last attribute when it has one.
 */
static int Html5ReadAttrs(html5_parser *p)
{
	int bEnd = p->iTok == HTML5_TOK_END;
	sxu32 iLastAttrCol = 0,iLastAttrLine = 0;
	for(;;){
		html5_attr sAttr;
		int c;
		while( Html5IsSpace(Html5Peek(p,0)) ){
			Html5Read(p);
		}
		c = Html5Peek(p,0);
		if( c < 0 ){
			return 0;
		}
		if( c == '>' ){
			break;
		}
		if( c == '/' ){
			sxu32 iSlash = p->iCol;
			int d;
			Html5Read(p);
			d = Html5Peek(p,0);
			if( d == '>' ){
				if( bEnd ){
					if( iLastAttrCol ){
						Html5Err(p,"tokenizer","end-tag-with-attributes",
							iLastAttrLine,iLastAttrCol,iLastAttrCol);
					}
					/* lexbor's position for it: the last attribute's, on
					 * that attribute's line; with none, just past the tag's
					 * name on the tag's line, wherever the `/` sits */
					if( iLastAttrCol ){
						Html5Err(p,"tokenizer","end-tag-with-trailing-solidus",
							iLastAttrLine,iLastAttrCol,iLastAttrCol);
					}else{
						Html5Err(p,"tokenizer","end-tag-with-trailing-solidus",
							p->iTokLine,p->iTokCol2 + 1,p->iTokCol2 + 1);
					}
					(void)iSlash;
					iLastAttrCol = 0;
				}else{
					p->bSelfClose = 1;
				}
				break;
			}
			if( d < 0 ){
				return 0;
			}
			Html5Err(p,"tokenizer","unexpected-solidus-in-tag",p->iLine,p->iCol,p->iCol);
			continue;
		}
		sAttr.nNameOfs = SyBlobLength(&p->sAttrBuf);
		iLastAttrCol = p->iCol;
		iLastAttrLine = p->iLine;
		if( c == '=' ){
			/* a name may START with `=`: it is the name's first character */
			Html5Err(p,"tokenizer","unexpected-equals-sign-before-attribute-name",
				p->iLine,p->iCol,p->iCol);
			Html5PutByte(&p->sAttrBuf,Html5Read(p));
		}
		for(;;){
			c = Html5Peek(p,0);
			if( c < 0 || Html5IsSpace(c) || c == '>' || c == '=' || c == '/' ){
				break;
			}
			if( c == '"' || c == '\'' || c == '<' ){
				Html5Err(p,"tokenizer","unexpected-character-in-attribute-name",
					p->iLine,p->iCol,p->iCol);
			}
			if( c == 0 ){
				Html5Err(p,"tokenizer","unexpected-null-character",p->iLine,p->iCol,p->iCol);
				Html5Read(p);
				SyBlobAppend(&p->sAttrBuf,"\xEF\xBF\xBD",3);
				continue;
			}
			Html5PutByte(&p->sAttrBuf,Html5Lower(Html5Read(p)));
		}
		Html5EndStr(&p->sAttrBuf);
		while( Html5IsSpace(Html5Peek(p,0)) ){
			Html5Read(p);
		}
		sAttr.nValOfs = SyBlobLength(&p->sAttrBuf);
		if( Html5Peek(p,0) == '=' ){
			int qc;
			Html5Read(p);
			while( Html5IsSpace(Html5Peek(p,0)) ){
				Html5Read(p);
			}
			qc = Html5Peek(p,0);
			if( qc == '>' ){
				Html5Err(p,"tokenizer","missing-attribute-value",p->iLine,p->iCol,p->iCol);
			}else if( qc == '"' || qc == '\'' ){
				Html5Read(p);
				for(;;){
					c = Html5Peek(p,0);
					if( c < 0 ){
						return 0;
					}
					if( c == qc ){
						Html5Read(p);
						break;
					}
					if( c == '&' ){
						Html5CharRef(p,&p->sAttrBuf,TRUE);
					}else if( c == 0 ){
						Html5Err(p,"tokenizer","unexpected-null-character",p->iLine,p->iCol,p->iCol);
						Html5Read(p);
						SyBlobAppend(&p->sAttrBuf,"\xEF\xBF\xBD",3);
					}else{
						Html5PutByte(&p->sAttrBuf,Html5Read(p));
					}
				}
				c = Html5Peek(p,0);
				if( c >= 0 && !Html5IsSpace(c) && c != '/' && c != '>' ){
					Html5Err(p,"tokenizer","missing-whitespace-between-attributes",
						p->iLine,p->iCol,p->iCol);
				}
			}else{
				for(;;){
					c = Html5Peek(p,0);
					if( c < 0 ){
						return 0;
					}
					if( Html5IsSpace(c) || c == '>' ){
						break;
					}
					if( c == '&' ){
						Html5CharRef(p,&p->sAttrBuf,TRUE);
						continue;
					}
					if( c == '"' || c == '\'' || c == '<' || c == '=' || c == '`' ){
						/* (just past the tag's name, on the TAG's line) */
						Html5Err(p,"tokenizer","unexpected-character-in-unquoted-attribute-value",
							p->iTokLine,p->iTokCol2 + 1,p->iTokCol2 + 1);
					}
					if( c == 0 ){
						Html5Err(p,"tokenizer","unexpected-null-character",p->iLine,p->iCol,p->iCol);
						Html5Read(p);
						SyBlobAppend(&p->sAttrBuf,"\xEF\xBF\xBD",3);
						continue;
					}
					Html5PutByte(&p->sAttrBuf,Html5Read(p));
				}
			}
		}
		Html5EndStr(&p->sAttrBuf);
		SySetPut(&p->sAttr,(const void *)&sAttr);
	}
	if( bEnd && iLastAttrCol ){
		Html5Err(p,"tokenizer","end-tag-with-attributes",iLastAttrLine,iLastAttrCol,iLastAttrCol);
	}
	Html5Read(p);   /* the '>' */
	return 1;
}
/* The comment states: everything to `-->`, or to the end of the source. */
/*
 * One quoted doctype identifier.  Answers 0 when the source ENDED it rather
 * than closed it -- either at end of input or at a `>`, both of which the spec
 * calls abrupt and both of which set the force-quirks flag.  What was read
 * before the abrupt end is KEPT: php answers `<!DOCTYPE html PUBLIC "abc>def`
 * with the public identifier `abc` and the rest of the line as content, so
 * neither the bytes nor the `>` may be given back.
 */
static int Html5ReadDoctypeId(html5_parser *p,SyBlob *pOut,int cQuote)
{
	int bPublic = pOut == &p->sPubId;
	for(;;){
		int c = Html5Peek(p,0);
		if( c < 0 ){
			return 0;
		}
		if( c == '>' ){
			Html5Err(p,"tokenizer",bPublic ? "abrupt-doctype-public-identifier"
				: "abrupt-doctype-system-identifier",p->iLine,p->iCol,p->iCol);
			Html5Read(p);
			return 0;
		}
		if( c == 0 ){
			Html5Err(p,"tokenizer","unexpected-null-character",p->iLine,p->iCol,p->iCol);
			Html5Read(p);
			SyBlobAppend(pOut,"\xEF\xBF\xBD",3);
			continue;
		}
		if( c == cQuote ){
			Html5Read(p);
			return 1;
		}
		Html5PutByte(pOut,Html5Read(p));
	}
}
/* Everything to the doctype's `>`, kept by nobody. */
static void Html5BogusDoctype(html5_parser *p)
{
	for(;;){
		int c = Html5Peek(p,0);
		if( c < 0 ){
			return;
		}
		if( c == 0 ){
			Html5Err(p,"tokenizer","unexpected-null-character",p->iLine,p->iCol,p->iCol);
		}
		Html5Read(p);
		if( c == '>' ){
			return;
		}
	}
}
/*
 * Past the system identifier.  Junk here is a parse error and nothing more:
 * php answers `<!DOCTYPE HTML SYSTEM "b" extra>` with the system identifier
 * intact and the document NOT in quirks mode.
 */
static void Html5AfterDoctypeSysId(html5_parser *p)
{
	for(;;){
		int c = Html5Peek(p,0);
		if( c < 0 ){
			p->bForceQuirks = 1;
			return;
		}
		if( c == '>' ){
			Html5Read(p);
			return;
		}
		if( !Html5IsSpace(c) ){
			Html5Err(p,"tokenizer","unexpected-character-after-doctype-system-identifier",p->iLine,p->iCol,p->iCol);
			Html5BogusDoctype(p);
			return;
		}
		Html5Read(p);
	}
}
/*
 * The doctype's public and system identifiers, read from just past its name.
 * php keeps both on the node -- `$doctype->publicId` and `->systemId` answer
 * them -- and asks the pair one further question of its own: whether the
 * document is in QUIRKS mode, which is the one thing that decides whether a
 * `<table>` closes an open `<p>`.  Neither may be dropped.
 *
 * The force-quirks flag is set exactly where the spec sets it, and the one
 * place that is easy to get wrong is the bogus tail: reached from after the
 * SYSTEM identifier it sets nothing, reached from anywhere earlier it sets the
 * flag.  php agrees -- `PUBLIC "a" junk` is quirks and `SYSTEM "b" extra` is
 * not -- so the two exits below are deliberately not shared.
 */
static void Html5ReadDoctypeIds(html5_parser *p)
{
	int c,bPublic;
	for(;;){
		c = Html5Peek(p,0);
		if( c < 0 ){
			p->bForceQuirks = 1;
			return;
		}
		if( c == '>' ){
			Html5Read(p);
			return;
		}
		if( !Html5IsSpace(c) ){
			break;
		}
		Html5Read(p);
	}
	if( Html5LookWord(p,"PUBLIC") ){
		bPublic = 1;
		Html5Skip(p,6);
	}else if( Html5LookWord(p,"SYSTEM") ){
		bPublic = 0;
		Html5Skip(p,6);
	}else{
		/* A word that is neither keyword: the rest is bogus and quirks --
		 * reported unless what is left is only the START of one, which lexbor
		 * is still waiting to read when the input ends. */
		sxu32 nLeft = 0,k;
		int bPrefix = 0;
		while( Html5Peek(p,nLeft) >= 0 && nLeft < 7 ){
			nLeft++;
		}
		if( nLeft < 6 ){
			bPrefix = 1;
			for( k = 0 ; k < nLeft ; ++k ){
				int c2 = Html5Lower(Html5Peek(p,k));
				if( c2 != "public"[k] ){
					bPrefix = 0;
					break;
				}
			}
			if( !bPrefix ){
				bPrefix = 1;
				for( k = 0 ; k < nLeft ; ++k ){
					int c2 = Html5Lower(Html5Peek(p,k));
					if( c2 != "system"[k] ){
						bPrefix = 0;
						break;
					}
				}
			}
		}
		if( !bPrefix ){
			Html5Err(p,"tokenizer","invalid-character-sequence-after-doctype-name",p->iLine,p->iCol,p->iCol);
		}
		p->bForceQuirks = 1;
		Html5BogusDoctype(p);
		return;
	}
	/*
	 * The keyword and its identifier need no whitespace between them: php
	 * reads `PUBLIC"a""b"` as the pair, a parse error that changes nothing
	 * else -- in particular it does NOT force quirks.
	 */
	{
		int bSpace = 0;
		while( Html5IsSpace(Html5Peek(p,0)) ){
			Html5Read(p);
			bSpace = 1;
		}
		c = Html5Peek(p,0);
		if( (c == '"' || c == '\'') && !bSpace ){
			Html5Err(p,"tokenizer",bPublic ? "missing-whitespace-after-doctype-public-keyword"
				: "missing-whitespace-after-doctype-system-keyword",p->iLine,p->iCol,p->iCol);
		}
	}
	if( c != '"' && c != '\'' ){
		/* No identifier where one was promised. */
		p->bForceQuirks = 1;
		if( c == '>' ){
			Html5Err(p,"tokenizer",bPublic ? "missing-doctype-public-identifier"
				: "missing-doctype-system-identifier",p->iLine,p->iCol,p->iCol);
			Html5Read(p);
		}else if( c >= 0 ){
			Html5Err(p,"tokenizer",bPublic ? "missing-quote-before-doctype-public-identifier"
				: "missing-quote-before-doctype-system-identifier",p->iLine,p->iCol,p->iCol);
			Html5BogusDoctype(p);
		}
		return;
	}
	Html5Read(p);
	if( !Html5ReadDoctypeId(p,bPublic ? &p->sPubId : &p->sSysId,c) ){
		p->bForceQuirks = 1;
		p->bDocSys = !bPublic;
		return;
	}
	if( !bPublic ){
		p->bDocSys = 1;
		Html5AfterDoctypeSysId(p);
		return;
	}
	/*
	 * Between the two identifiers.  A quote reached with no whitespace before
	 * it is again only a parse error; anything else that is not the close is
	 * bogus AND quirks, which is where this path differs from the one after a
	 * system identifier.
	 */
	{
		int bSpace = 0;
		for(;;){
			c = Html5Peek(p,0);
			if( c < 0 ){
				p->bForceQuirks = 1;
				return;
			}
			if( c == '>' ){
				Html5Read(p);
				return;
			}
			if( !Html5IsSpace(c) ){
				break;
			}
			Html5Read(p);
			bSpace = 1;
		}
		if( (c == '"' || c == '\'') && !bSpace ){
			Html5Err(p,"tokenizer","missing-whitespace-between-doctype-public-and-system-identifiers",p->iLine,p->iCol,p->iCol);
		}
	}
	if( c != '"' && c != '\'' ){
		Html5Err(p,"tokenizer","missing-quote-before-doctype-system-identifier",p->iLine,p->iCol,p->iCol);
		p->bForceQuirks = 1;
		Html5BogusDoctype(p);
		return;
	}
	Html5Read(p);
	if( !Html5ReadDoctypeId(p,&p->sSysId,c) ){
		p->bForceQuirks = 1;
		p->bDocSys = 1;
		return;
	}
	p->bDocSys = 1;
	Html5AfterDoctypeSysId(p);
}
/*
 * The comment states, the spec's, entered past `<!--`.  An empty comment may
 * close at once (`<!-->`, `<!--->`: abrupt, but closed), `--!>` closes one too
 * (incorrectly), a `<!--` inside one is reported where it is followed by
 * anything but its own close, and a NUL is U+FFFD.
 */
static void Html5ReadComment(html5_parser *p)
{
	int c = Html5Peek(p,0);
	/* comment start, comment start dash */
	if( c == '>' ){
		Html5Err(p,"tokenizer","abrupt-closing-of-empty-comment",p->iLine,p->iCol,p->iCol);
		Html5Read(p);
		p->iTok = HTML5_TOK_COMMENT;
		return;
	}
	if( c == '-' ){
		int d = Html5Peek(p,1);
		if( d == '>' ){
			Html5Read(p);
			Html5Err(p,"tokenizer","abrupt-closing-of-empty-comment",p->iLine,p->iCol,p->iCol);
			Html5Read(p);
			p->iTok = HTML5_TOK_COMMENT;
			return;
		}
	}
	for(;;){
		c = Html5Peek(p,0);
		if( c < 0 ){
			break;
		}
		if( c == '-' && Html5Peek(p,1) == '-' ){
			/* comment end */
			int d = Html5Peek(p,2);
			if( d == '>' ){
				Html5Skip(p,3);
				break;
			}
			if( d == '!' ){
				int e = Html5Peek(p,3);
				if( e == '>' ){
					Html5Skip(p,3);
					Html5Err(p,"tokenizer","incorrectly-closed-comment",p->iLine,p->iCol,p->iCol);
					Html5Read(p);
					break;
				}
				if( e < 0 ){
					Html5Skip(p,3);
					break;
				}
				/* `--!` and on: the bytes are the comment's (a `-` after
				 * them goes back to the end-dash state) */
				Html5Skip(p,3);
				SyBlobAppend(&p->sBuf,"--!",3);
				continue;
			}
			if( d == '-' ){
				/* `---`: one dash is data, the run continues */
				Html5Read(p);
				SyBlobAppend(&p->sBuf,"-",1);
				continue;
			}
			Html5Skip(p,2);
			if( d >= 0 ){
				SyBlobAppend(&p->sBuf,"--",2);
			}
			continue;
		}
		if( c == '-' && Html5Peek(p,1) < 0 ){
			/* comment end dash at the end of the input: the dash goes */
			Html5Read(p);
			break;
		}
		if( c == '<' && Html5Peek(p,1) == '!' && Html5Peek(p,2) == '-' && Html5Peek(p,3) == '-' ){
			/* comment less-than sign bang dash dash: a nested opener, unless
			 * it is this comment's own `-->` or the end of the input */
			int e = Html5Peek(p,4);
			Html5Skip(p,2);
			SyBlobAppend(&p->sBuf,"<!",2);
			if( e != '>' && e >= 0 && !(e == '!' && 0) ){
				sxu32 iL = p->iLine,iC = p->iCol + 2;
				Html5Err(p,"tokenizer","nested-comment",iL,iC,iC);
			}
			continue;
		}
		if( c == 0 ){
			Html5Err(p,"tokenizer","unexpected-null-character",p->iLine,p->iCol,p->iCol);
			Html5Read(p);
			SyBlobAppend(&p->sBuf,"\xEF\xBF\xBD",3);
			continue;
		}
		Html5PutByte(&p->sBuf,Html5Read(p));
	}
	p->iTok = HTML5_TOK_COMMENT;
}
/* A bogus comment: everything to the next `>` is the comment's data. */
static void Html5BogusComment(html5_parser *p)
{
	for(;;){
		int c = Html5Peek(p,0);
		if( c < 0 ){
			break;
		}
		if( c == '>' ){
			Html5Read(p);
			break;
		}
		if( c == 0 ){
			Html5Err(p,"tokenizer","unexpected-null-character",p->iLine,p->iCol,p->iCol);
			Html5Read(p);
			SyBlobAppend(&p->sBuf,"\xEF\xBF\xBD",3);
			continue;
		}
		Html5PutByte(&p->sBuf,Html5Read(p));
	}
	p->iTok = HTML5_TOK_COMMENT;
}
/*
 * The text-only tokenizer the tree constructor arms by name: one text token
 * running to the matching end tag, which is then the next token -- or, when
 * zEnd is 0, to end of file, because `<plaintext>` has no end tag.
 *
 * Unlike the data state, these states do not DROP a NUL: the spec replaces it
 * with U+FFFD here, and the byte is observable in the text node that results.
 */
/* Does the input at nAhead spell `script` (any case) followed by whitespace,
 * `/` or `>` -- the word the script escape states turn on? */
static int Html5ScriptWordAt(html5_parser *p,sxu32 nAhead)
{
	static const char zWord[] = "script";
	sxu32 i;
	int d;
	for( i = 0 ; i < 6 ; ++i ){
		d = Html5Peek(p,nAhead + i);
		if( d < 0 || Html5Lower(d) != zWord[i] ){
			return 0;
		}
	}
	d = Html5Peek(p,nAhead + 6);
	return d == '/' || d == '>' || Html5IsSpace(d);
}
static void Html5ReadText(html5_parser *p,const char *zEnd,int bRcdata)
{
	/* Script data's escape states: `<!--` escapes it, a `<script` inside
	 * that DOUBLE-escapes it, and while double-escaped a `</script` only
	 * steps back out to escaped instead of ending the element; `-->` (any
	 * run of dashes before the `>`) returns to plain script data. */
	int bScript = zEnd && !bRcdata && Html5Eq(zEnd,"script");
	int iEsc = 0;          /* 0 script data, 1 escaped, 2 double-escaped */
	int nDash = 0;         /* consecutive dashes just read while escaped */
	for(;;){
		int c = Html5Peek(p,0);
		if( c < 0 ){
			break;
		}
		if( bScript ){
			if( iEsc == 0 && c == '<' && Html5Peek(p,1) == '!'
			 && Html5Peek(p,2) == '-' && Html5Peek(p,3) == '-' ){
				Html5PutByte(&p->sBuf,Html5Read(p));
				Html5PutByte(&p->sBuf,Html5Read(p));
				Html5PutByte(&p->sBuf,Html5Read(p));
				Html5PutByte(&p->sBuf,Html5Read(p));
				iEsc = 1;
				nDash = 2;
				continue;
			}
			if( iEsc ){
				if( c == '-' ){
					nDash++;
					Html5PutByte(&p->sBuf,Html5Read(p));
					continue;
				}
				if( c == '>' && nDash >= 2 ){
					iEsc = 0;
					nDash = 0;
					Html5PutByte(&p->sBuf,Html5Read(p));
					continue;
				}
				nDash = 0;
				if( c == '<' && iEsc == 1 && Html5ScriptWordAt(p,1) ){
					iEsc = 2;
					Html5PutByte(&p->sBuf,Html5Read(p));
					continue;
				}
				if( c == '<' && iEsc == 2 && Html5Peek(p,1) == '/' && Html5ScriptWordAt(p,2) ){
					iEsc = 1;
					Html5PutByte(&p->sBuf,Html5Read(p));
					Html5PutByte(&p->sBuf,Html5Read(p));
					continue;
				}
				if( iEsc == 2 ){
					if( c == 0 ){
						Html5Err(p,"tokenizer","unexpected-null-character",p->iLine,p->iCol,p->iCol);
					}
					Html5PutByte(&p->sBuf,Html5Read(p));
					continue;
				}
			}
		}
		if( zEnd && c == '<' && Html5Peek(p,1) == '/' ){
			sxu32 n = (sxu32)SyStrlen(zEnd);
			sxu32 i;
			int bMatch = 1;
			for( i = 0 ; i < n ; ++i ){
				int d = Html5Peek(p,2 + i);
				if( d < 0 || Html5Lower(d) != (int)(unsigned char)zEnd[i] ){
					bMatch = 0;
					break;
				}
			}
			if( bMatch ){
				int d = Html5Peek(p,2 + n);
				if( d < 0 || d == '>' || d == '/' || Html5IsSpace(d) ){
					break;
				}
			}
		}
		if( bRcdata && c == '&' ){
			Html5CharRef(p,&p->sBuf,FALSE);
			continue;
		}
		if( c == 0 ){
			/* each NUL is its own unexpected-null-character, at its column, in
			 * all four text states -- as the data state reports one */
			Html5Err(p,"tokenizer","unexpected-null-character",p->iLine,p->iCol,p->iCol);
		}
		Html5PutByte(&p->sBuf,Html5Read(p));
	}
	p->iTok = HTML5_TOK_TEXT;
}
/*
 * One token.  The tree constructor drives this and may arm p->iText first,
 * which takes the text-only path above instead of the data state.
 */
/* Is what is left of the input after `<!` only the START of `--`, `DOCTYPE`
 * or `[CDATA[`?  lexbor is still waiting for the rest when the input ends,
 * and reports no incorrectly opened comment for it. */
static int Html5MarkupPrefixAtEof(html5_parser *p)
{
	static const char *azWord[] = { "--", "doctype", "[CDATA[" };
	sxu32 n,i,w;
	for( n = 0 ; Html5Peek(p,n) >= 0 ; ++n ){
		if( n > 8 ){
			return 0;
		}
	}
	if( n == 0 ){
		return 1;
	}
	for( w = 0 ; w < SX_ARRAYSIZE(azWord) ; ++w ){
		const char *z = azWord[w];
		if( n >= (sxu32)SyStrlen(z) ){
			continue;
		}
		for( i = 0 ; i < n ; ++i ){
			int c = Html5Peek(p,i);
			if( w == 1 ? Html5Lower(c) != z[i] : c != z[i] ){
				break;
			}
		}
		if( i == n ){
			return 1;
		}
	}
	return 0;
}
/* A text piece starts here: the first one after a real token opens a run. */
static void Html5RunBegin(html5_parser *p)
{
	if( !p->bRunOpen ){
		p->bRunOpen = 1;
		p->iRunStart = p->iPos;
		p->iRunLine = p->iLine;
		p->iRunCol = p->iCol;
		p->nRunWs = 0;
	}
}
/*
 * Where the open text run ends: the `<` of the next start tag, end tag,
 * comment, doctype or bogus comment -- a `<` that opens nothing, a `</>` and
 * a `</` at the very end stay inside it -- or the input's end.
 */
static sxu32 Html5RunEnd(html5_parser *p,sxu32 i)
{
	const unsigned char *z = (const unsigned char *)p->zIn;
	while( i < p->nIn ){
		if( z[i] == '<' && i + 1 < p->nIn ){
			int d = z[i + 1];
			if( (d >= 'a' && d <= 'z') || (d >= 'A' && d <= 'Z') || d == '!' || d == '?' ){
				return i;
			}
			if( d == '/' && i + 2 < p->nIn ){
				if( z[i + 2] != '>' ){
					return i;
				}
				i += 3;
				continue;
			}
		}
		i++;
	}
	return p->nIn;
}
/*
 * A tree error about text: lexbor's is at the column where the RUN starts,
 * and its length is the run's SOURCE bytes -- less, in a mode that skips or
 * splits off leading whitespace (bSkip), the whitespace it skipped, counted
 * in DECODED bytes, so a leading `&#32;` takes one off, not five. A form
 * feed is text to that skip. A run the input's end closes raises nothing,
 * as a doctype the end cuts short does not.
 */
static void Html5RunErr(html5_parser *p,const char *zName,int bSkip)
{
	const unsigned char *z = (const unsigned char *)SyBlobData(&p->sBuf);
	sxu32 i = 0,n = SyBlobLength(&p->sBuf),iEnd = Html5RunEnd(p,p->iPos),nLen,nSkip = 0;
	if( !p->bRunOpen || iEnd >= p->nIn ){
		return;
	}
	if( bSkip ){
		while( i < n && (z[i] == ' ' || z[i] == '\t' || z[i] == '\n' || z[i] == '\r') ){
			i++;
		}
		nSkip = p->nRunWs + i;
	}
	nLen = iEnd - p->iRunStart;
	nLen = nLen > nSkip ? nLen - nSkip : 1;
	if( p->iRunErrAt == p->iRunStart + 1 ){
		/* a later error about the same run (its NULs) names it as the first
		 * did -- a mode may have split the leading whitespace off since */
		Html5Err(p,"tree",zName,p->iRunErrLine,p->iRunErrCol,p->iRunErrCol2);
		return;
	}
	p->iRunErrAt = p->iRunStart + 1;
	p->iRunErrLine = p->iRunLine;
	p->iRunErrCol = p->iRunCol;
	p->iRunErrCol2 = p->iRunCol + nLen - 1;
	Html5Err(p,"tree",zName,p->iRunLine,p->iRunCol,p->iRunCol + nLen - 1);
}
/* The standard's one-shot rule after a `pre`, `listing` or `textarea` start
 * tag: if the next token is a LINE FEED character token it is ignored -- one,
 * however it was spelled (`&#10;` too), and only by the very next token. */
static void Html5DropLeadLf(html5_parser *p,int bSkipLf)
{
	sxu32 n = SyBlobLength(&p->sBuf);
	char *z = (char *)SyBlobData(&p->sBuf);
	if( !bSkipLf || n == 0 || z[0] != '\n' ){
		return;
	}
	{
		sxu32 i;
		for( i = 1 ; i < n ; ++i ){
			z[i - 1] = z[i];       /* a left shift by one: forward is safe */
		}
	}
	p->sBuf.nByte = n - 1;
}
static void Html5NextToken(html5_parser *p)
{
	int c;
	sxu32 iNamePos;
	int bSkipLf = p->bSkipLf;
	p->bSkipLf = 0;
	p->iNodeLine = p->iLine;
	p->iNulAt = (sxu32)-1;
	p->iTok = HTML5_TOK_EOF;
	p->bSelfClose = 0;
	p->bTextTok = 0;
	SyBlobReset(&p->sBuf);
	SyBlobReset(&p->sAttrBuf);
	SySetReset(&p->sAttr);
	if( p->iCtxText != HTML5_TEXT_NONE ){
		/* A fragment parsed for a `<title>`, a `<style>`, a `<plaintext>`...
		 * starts in that element's text state, and no start tag was ever
		 * emitted for an end tag to be the APPROPRIATE one: the whole input
		 * is the one text token, its `</title>` included. */
		int bRc = p->iCtxText == HTML5_TEXT_RCDATA;
		p->iCtxText = HTML5_TEXT_NONE;
		Html5ReadText(p,0,bRc);
		Html5DropLeadLf(p,bSkipLf);
		if( SyBlobLength(&p->sBuf) > 0 ){
			p->bTextTok = 1;
			return;
		}
	}
	if( p->iText != HTML5_TEXT_NONE ){
		char zEnd[32];
		int nEnd = (int)SyBlobLength(&p->sName);
		int bRc = p->iText == HTML5_TEXT_RCDATA;
		int bPlain = p->iText == HTML5_TEXT_PLAIN;
		if( nEnd > (int)sizeof(zEnd) - 1 ){
			nEnd = (int)sizeof(zEnd) - 1;
		}
		SyMemcpy(SyBlobData(&p->sName),zEnd,(sxu32)nEnd);
		zEnd[nEnd] = 0;
		p->iText = HTML5_TEXT_NONE;
		if( bPlain || SyBlobLength(&p->sName) > 0 ){
			Html5ReadText(p,bPlain ? 0 : zEnd,bRc);
			Html5DropLeadLf(p,bSkipLf);
			if( SyBlobLength(&p->sBuf) > 0 ){
				p->bTextTok = 1;
				return;
			}
		}
	}
	SyBlobReset(&p->sName);
	c = Html5Peek(p,0);
	if( c < 0 ){
		return;
	}
	if( c != '<' ){
		/* The data state: text to the next `<`, references resolved. A NUL
		 * stays in the token: the tree builder drops it in HTML content and
		 * replaces it in foreign content (Html5NulText). */
		sxu32 iStart = p->iPos;
		Html5RunBegin(p);
		p->iTxtLine = p->iLine;
		p->iTxtCol = p->iCol;
		for(;;){
			c = Html5Peek(p,0);
			if( c < 0 || c == '<' ){
				break;
			}
			if( c == '&' ){
				Html5CharRef(p,&p->sBuf,FALSE);
				continue;
			}
			{
				sxu32 iLine = p->iLine,iCol = p->iCol;
				char zc = (char)Html5Read(p);
				if( zc == 0 ){
					Html5Err(p,"tokenizer","unexpected-null-character",
						iLine,iCol,iCol);
				}
				SyBlobAppend(&p->sBuf,&zc,1);
			}
		}
		Html5DropLeadLf(p,bSkipLf);
		/* lexbor reports a text span as a byte range from where it starts,
		 * across any newline in it. */
		p->iTxtCol2 = p->iTxtCol + (p->iPos > iStart ? p->iPos - iStart - 1 : 0);
		p->bTxtLt = Html5Peek(p,0) == '<';
		p->iTok = HTML5_TOK_TEXT;
		/* lexbor's text token is the whole run, a stray `<` included */
		if( p->iLastTxtEnd != iStart ){
			SyBlobReset(&p->sLastTxt);
		}
		SyBlobAppend(&p->sLastTxt,SyBlobData(&p->sBuf),SyBlobLength(&p->sBuf));
		p->iLastTxtEnd = p->iPos;
		return;
	}
	c = Html5Peek(p,1);
	if( c == '!' && Html5Peek(p,2) < 0 ){
		/* `<!` ending the input: lexbor's bogus comment takes, as its data,
		 * the text token that ran up to it -- and says nothing */
		if( p->iLastTxtEnd == p->iPos ){
			SyBlobAppend(&p->sBuf,SyBlobData(&p->sLastTxt),SyBlobLength(&p->sLastTxt));
		}
		Html5Skip(p,2);
		p->iTok = HTML5_TOK_COMMENT;
		return;
	}
	if( c == '!' ){
		Html5Skip(p,2);
		if( Html5Peek(p,0) == '-' && Html5Peek(p,1) == '-' ){
			Html5Skip(p,2);
			/* the span a tree error names a comment by: its data's first
			 * column (characters-in-table-text flushed by one) */
			p->iTokLine = p->iLine;
			p->iTokCol = p->iCol;
			p->iTokCol2 = p->iCol;
			Html5ReadComment(p);
			return;
		}
		/*
		 * `<![CDATA[` is a bogus COMMENT in HTML and a run of character data
		 * in foreign content -- the one question the tokenizer has to ask the
		 * tree, because the same bytes mean two different things depending on
		 * what is open.  The run is raw: no character reference is resolved
		 * inside it.
		 */
		if( Html5NsKind(Html5Top(p)) != HTML5_NSK_HTML
		 && Html5Peek(p,0) == '[' && Html5Peek(p,1) == 'C'
		 && Html5Peek(p,2) == 'D' && Html5Peek(p,3) == 'A'
		 && Html5Peek(p,4) == 'T' && Html5Peek(p,5) == 'A'
		 && Html5Peek(p,6) == '[' ){
			Html5Skip(p,7);
			for(;;){
				int d = Html5Peek(p,0);
				char zc;
				if( d < 0 ){
					break;
				}
				if( d == ']' && Html5Peek(p,1) == ']' && Html5Peek(p,2) == '>' ){
					Html5Skip(p,3);
					break;
				}
				zc = (char)Html5Read(p);
				SyBlobAppend(&p->sBuf,&zc,1);
			}
			p->iTok = HTML5_TOK_TEXT;
			return;
		}
		if( Html5LookWord(p,"DOCTYPE") ){
			int d0;
			/* the span a tree error names a doctype by: the keyword itself */
			p->iTokLine = p->iLine;
			p->iTokCol = p->iCol;
			p->iTokCol2 = p->iCol + 6;
			Html5Skip(p,7);
			SyBlobReset(&p->sPubId);
			SyBlobReset(&p->sSysId);
			p->bDocSys = 0;
			p->bForceQuirks = 0;
			d0 = Html5Peek(p,0);
			if( d0 >= 0 && d0 != '>' && !Html5IsSpace(d0) ){
				Html5Err(p,"tokenizer","missing-whitespace-before-doctype-name",p->iLine,p->iCol,p->iCol);
			}
			while( Html5IsSpace(Html5Peek(p,0)) ){
				Html5Read(p);
			}
			if( Html5Peek(p,0) == '>' ){
				Html5Err(p,"tokenizer","missing-doctype-name",p->iLine,p->iCol,p->iCol);
			}
			for(;;){
				int d = Html5Peek(p,0);
				if( d < 0 || Html5IsSpace(d) || d == '>' ){
					break;
				}
				if( d == 0 ){
					Html5Err(p,"tokenizer","unexpected-null-character",p->iLine,p->iCol,p->iCol);
					Html5Read(p);
					SyBlobAppend(&p->sName,"\xEF\xBF\xBD",3);
					continue;
				}
				Html5PutByte(&p->sName,Html5Lower(Html5Read(p)));
			}
			SyBlobNullAppend(&p->sName);
			Html5ReadDoctypeIds(p);
			/* closed by its `>`, or by the end of the input */
			p->bDocEof = !(p->iPos > 0 && p->iPos <= p->nIn && p->zIn[p->iPos - 1] == '>');
			SyBlobNullAppend(&p->sPubId);
			SyBlobNullAppend(&p->sSysId);
			p->iTok = HTML5_TOK_DOCTYPE;
			return;
		}
		if( Html5Peek(p,0) == '[' && Html5Peek(p,1) == 'C'
		 && Html5Peek(p,2) == 'D' && Html5Peek(p,3) == 'A'
		 && Html5Peek(p,4) == 'T' && Html5Peek(p,5) == 'A'
		 && Html5Peek(p,6) == '[' ){
			/* `<![CDATA[` in HTML content: its own diagnostic, and the whole
			 * `[CDATA[...` run is the bogus comment's data */
			Html5Err(p,"tokenizer","cdata-in-html-content",p->iLine,p->iCol,p->iCol);
		}else if( !Html5MarkupPrefixAtEof(p) ){
			Html5Err(p,"tokenizer","incorrectly-opened-comment",
				p->iLine,p->iCol,p->iCol);
		}else if( Html5Peek(p,0) == '[' ){
			/* a cut-short `[CDATA[` is consumed by the look-ahead and
			 * leaves its comment empty */
			while( Html5Peek(p,0) >= 0 ){
				Html5Read(p);
			}
		}
		Html5BogusComment(p);
		return;
	}
	if( c == '?' ){
		Html5Read(p);
		Html5Err(p,"tokenizer","unexpected-question-mark-instead-of-tag-name",
			p->iLine,p->iCol,p->iCol);
		Html5BogusComment(p);
		return;
	}
	if( c == '/' ){
		int d = Html5Peek(p,2);
		if( d < 0 ){
			/* `</` at the end of the source is literal text. */
			Html5RunBegin(p);
			SyBlobAppend(&p->sBuf,"</",2);
			Html5Skip(p,2);
			p->iTok = HTML5_TOK_TEXT;
			return;
		}
		if( d == '>' ){
			/* `</>`: no tag, no comment -- nothing at all, but it is where
			 * lexbor's text run starts if none has */
			Html5RunBegin(p);
			Html5Skip(p,2);
			Html5Err(p,"tokenizer","missing-end-tag-name",p->iLine,p->iCol,p->iCol);
			Html5Read(p);
			Html5NextToken(p);
			return;
		}
		if( !((d >= 'a' && d <= 'z') || (d >= 'A' && d <= 'Z')) ){
			Html5Skip(p,2);
			Html5Err(p,"tokenizer","invalid-first-character-of-tag-name",p->iLine,p->iCol,p->iCol);
			Html5BogusComment(p);
			return;
		}
		Html5Skip(p,2);
		p->iTok = HTML5_TOK_END;
	}else if( (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ){
		Html5Read(p);
		p->iTok = HTML5_TOK_START;
	}else{
		/* `<` that opens nothing is the character it is. */
		Html5RunBegin(p);
		if( p->iLastTxtEnd != p->iPos ){
			SyBlobReset(&p->sLastTxt);
		}
		SyBlobAppend(&p->sLastTxt,"<",1);
		Html5Read(p);
		p->iLastTxtEnd = p->iPos;
		if( c >= 0 ){
			Html5Err(p,"tokenizer","invalid-first-character-of-tag-name",p->iLine,p->iCol,p->iCol);
		}
		SyBlobAppend(&p->sBuf,"<",1);
		p->iTok = HTML5_TOK_TEXT;
		return;
	}
	p->iTokLine = p->iLine;
	p->iTokCol = p->iCol;
	iNamePos = p->iPos;
	for(;;){
		int d = Html5Peek(p,0);
		if( d < 0 || Html5IsSpace(d) || d == '>' || d == '/' ){
			break;
		}
		if( d == 0 ){
			Html5Err(p,"tokenizer","unexpected-null-character",p->iLine,p->iCol,p->iCol);
			Html5Read(p);
			SyBlobAppend(&p->sName,"\xEF\xBF\xBD",3);
			continue;
		}
		Html5PutByte(&p->sName,Html5Lower(Html5Read(p)));
	}
	/* lexbor's span: the name's first column plus its length in BYTES */
	p->iTokCol2 = p->iPos > iNamePos ? p->iTokCol + (p->iPos - iNamePos) - 1 : p->iTokCol;
	SyBlobNullAppend(&p->sName);
	if( !Html5ReadAttrs(p) ){
		/* the input ended inside the tag: the spec emits no tag token */
		SyBlobReset(&p->sName);
		SySetReset(&p->sAttr);
		p->bSelfClose = 0;
		p->iTok = HTML5_TOK_EOF;
	}
}

/* ------------------------------------------------------------------ *
 * The tree constructor
 * ------------------------------------------------------------------ */

static const char * Html5TokName(html5_parser *p)
{
	return SyBlobLength(&p->sName) > 0 ? (const char *)SyBlobData(&p->sName) : "";
}
static xmlNodePtr Html5Top(html5_parser *p)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	sxu32 n = SySetUsed(&p->sOpen);
	return n > 0 ? apStack[n - 1] : 0;
}
/* Where a node goes: the innermost open element, or the document itself. */
static xmlNodePtr Html5Target(html5_parser *p)
{
	xmlNodePtr pTop = Html5Top(p);
	return pTop ? pTop : (xmlNodePtr)p->pDoc;
}
static void Html5Push(html5_parser *p,xmlNodePtr pNode)
{
	SySetPut(&p->sOpen,(const void *)&pNode);
}
static void Html5FmtClearToMarker(html5_parser *p);
static void Html5Pop(html5_parser *p)
{
	xmlNodePtr pTop = Html5Top(p);
	if( pTop && pTop == p->pFloor ){
		return;
	}
	SySetPop(&p->sOpen);
	if( pTop && HTML5_IN(azHtml5FmtMark,(const char *)pTop->name) ){
		Html5FmtClearToMarker(p);
	}
}
/* Where `pEl` sits in the open stack, counted from the root, or -1. */
static int Html5StackIndex(html5_parser *p,xmlNodePtr pEl)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	int i,n = (int)SySetUsed(&p->sOpen);
	for( i = 0 ; i < n ; ++i ){
		if( apStack[i] == pEl ){
			return i;
		}
	}
	return -1;
}
/*
 * The adoption moves entries about in the middle of both lists, which is the
 * one thing SySet has no verb for; its slots are contiguous, so a shift is the
 * whole of it.
 */
static void Html5SetRemoveAt(SySet *pSet,int i)
{
	xmlNodePtr *ap = (xmlNodePtr *)SySetBasePtr(pSet);
	int n = (int)SySetUsed(pSet);
	if( i < 0 || i >= n ){
		return;
	}
	for( ; i + 1 < n ; ++i ){
		ap[i] = ap[i + 1];
	}
	pSet->nUsed = (sxu32)(n - 1);
}
static void Html5SetInsertAt(SySet *pSet,int i,xmlNodePtr pEl)
{
	xmlNodePtr *ap;
	int j,n;
	SySetPut(pSet,(const void *)&pEl);       /* grow by one, then shift */
	ap = (xmlNodePtr *)SySetBasePtr(pSet);
	n = (int)SySetUsed(pSet);
	if( i < 0 ){
		i = 0;
	}
	if( i > n - 1 ){
		return;
	}
	for( j = n - 1 ; j > i ; --j ){
		ap[j] = ap[j - 1];
	}
	ap[i] = pEl;
}
/* Is `zName` open?  Answers the depth from the top, or -1. */
static int Html5OpenDepth(html5_parser *p,const char *zName)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	sxu32 n = SySetUsed(&p->sOpen);
	while( n-- > 0 ){
		if( apStack[n] == p->pFloor ){
			break;
		}
		if( Html5Eq((const char *)apStack[n]->name,zName) ){
			return (int)(SySetUsed(&p->sOpen) - 1 - n);
		}
	}
	return -1;
}
/* Pop everything down to and including the innermost `zName`, if it is open. */
static void Html5PopTo(html5_parser *p,const char *zName)
{
	int iDepth = Html5OpenDepth(p,zName);
	if( iDepth < 0 ){
		return;
	}
	while( iDepth-- >= 0 ){
		Html5Pop(p);
	}
}
/*
 * The declaration for `zHref` that `pEl` should carry: the innermost one
 * already in scope above it, or a fresh one minted on the element itself.  A
 * foreign subtree therefore states its namespace once, on the `<svg>` or
 * `<math>` that opened it, and every descendant points at that same one.
 */
static xmlNsPtr Html5NsGet(html5_parser *p,xmlNodePtr pEl,const char *zHref,
	const char *zPrefix)
{
	xmlNsPtr pNs = xmlSearchNsByHref(p->pDoc,pEl,(const xmlChar *)zHref);
	if( pNs == 0 ){
		pNs = xmlNewNs(pEl,(const xmlChar *)zHref,(const xmlChar *)zPrefix);
		/* The source did not write this one -- the tree construction rules
		 * did, because an element or an attribute has to be in SOME namespace.
		 * php spells such a binding nowhere: it is on no attribute map, and a
		 * serializer that needs a declaration mints its own. */
		PH7_DomNsMarkUnspelt(pNs);
	}
	return pNs;
}
/*
 * Is one of the table's own insertion modes running?  The question is about
 * the CURRENT node rather than about a table being open anywhere: content
 * inside a `<td>` -- or inside an element already fostered out -- nests
 * normally, and only what lands directly in a table, a row group or a row is
 * misplaced.
 */
static int Html5InTableCtx(html5_parser *p)
{
	xmlNodePtr pTop = Html5Top(p);
	const char *z;
	if( pTop == 0 || Html5NsKind(pTop) != HTML5_NSK_HTML ){
		return 0;     /* a MathML or SVG <tbody> holds no table */
	}
	z = (const char *)pTop->name;
	return Html5Eq(z,"table") || Html5Eq(z,"tbody") || Html5Eq(z,"thead")
		|| Html5Eq(z,"tfoot") || Html5Eq(z,"tr");
}
/*
 * Is a table open ANYWHERE on the stack?  Html5InTableCtx asks only about the
 * top, which is the right question for fostering and the wrong one here: inside
 * a `<td>` the top is the cell, and a stray `<td>` written there opens the next
 * cell rather than being dropped.
 */
static int Html5TableOpen(html5_parser *p)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	sxu32 n = SySetUsed(&p->sOpen);
	while( n-- > 0 ){
		/*
		 * A template is a table context of its own: the spec answers a `<tr>`
		 * or a `<td>` written inside one by pushing `in table body` or `in
		 * row` whether or not a real table is anywhere, so the row survives
		 * and is not dropped as a table-only tag written outside a table.
		 */
		if( Html5Eq((const char *)apStack[n]->name,"template") ){
			/* the innermost open template is the last one parked */
			sxu32 nT = SySetUsed(&p->sTmpl);
			return nT > 0
				&& (((int *)SySetBasePtr(&p->sTmpl))[nT - 1] & HTML5_TMPL_KIND) != 0;
		}
		if( Html5Eq((const char *)apStack[n]->name,"table") ){
			return 1;
		}
		if( apStack[n] == p->pFloor ){
			/* A fragment parsed for a table, a row group or a row is in that
			 * table's modes with nothing of it on the stack. */
			return Html5NsKind(p->pFloor) == HTML5_NSK_HTML
				&& Html5FloorIsTable((const char *)p->pFloor->name);
		}
	}
	return 0;
}
/*
 * The node the fostered content goes immediately before: the innermost open
 * table.  A table with no parent has nowhere earlier to put anything, so the
 * caller falls back to an ordinary insertion -- the spec reaches for the
 * element under the table on the stack, which under NOIMPLIED may not exist.
 */
static xmlNodePtr Html5FosterBefore(html5_parser *p)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	sxu32 n = SySetUsed(&p->sOpen);
	while( n-- > 0 ){
		if( Html5Eq((const char *)apStack[n]->name,"template") ){
			return 0;
		}
		if( Html5Eq((const char *)apStack[n]->name,"table") ){
			return apStack[n]->parent ? apStack[n] : 0;
		}
	}
	return 0;
}
/* A template open above the nearest table: fostered content is appended to
 * it, the spec's "last template lower than last table" case. */
static xmlNodePtr Html5FosterTemplate(html5_parser *p)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	sxu32 n = SySetUsed(&p->sOpen);
	while( n-- > 0 ){
		if( Html5Eq((const char *)apStack[n]->name,"template") ){
			return apStack[n];
		}
		if( Html5Eq((const char *)apStack[n]->name,"table") ){
			return 0;
		}
	}
	return 0;
}
/* Does fostering reach the fragment context before any real table or template? */
static int Html5FosterToFloor(html5_parser *p)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	sxu32 n = SySetUsed(&p->sOpen);
	while( n-- > 0 ){
		if( apStack[n] == p->pFloor ){
			return 1;
		}
		if( Html5Eq((const char *)apStack[n]->name,"template")
		 || Html5Eq((const char *)apStack[n]->name,"table") ){
			return 0;
		}
	}
	return 0;
}
/*
 * Attach `pNode` where this token's content belongs.  Fostering needs BOTH
 * halves: the token has to be one the table modes hand to `in body`, and the
 * place it would land has to still be the table itself -- a second formatting
 * clone in one reconstruction nests inside the first, which is no longer a
 * table.
 *
 * Both insertion paths owe the same invariant -- no two adjacent text nodes --
 * and only the ordinary one gets it for free.  xmlAddChild merges a text node
 * into the parent's last child; xmlAddPrevSibling merges only when the node it
 * inserts BEFORE is itself text, because it compares `cur->name` against
 * `cur->prev->name`.  The foster target is always the open TABLE element, so
 * that test never fires here and every run fostered out past a table landed as
 * its own node: `<table>a<td>b</td>c</table>` left `a` and `c` side by side
 * where the spec -- which merges on the insertion POSITION, appending to the
 * node immediately before it when that node is text -- leaves `ac`.  The text
 * already sitting before the table is the same position, so `<div>d<table>a`
 * merges into `d` rather than opening a second node beside it.
 */
static void Html5Attach(html5_parser *p,xmlNodePtr pNode)
{
	xmlNodePtr pBefore = 0;
	if( pNode == 0 ){
		return;
	}
	if( p->bFoster && Html5InTableCtx(p) ){
		xmlNodePtr pTmpl = Html5FosterTemplate(p);
		if( pTmpl ){
			/* after the template's last child; xmlAddChild merges text */
			xmlAddChild(pTmpl,pNode);
			return;
		}
		pBefore = Html5FosterBefore(p);
		if( pBefore == 0 && p->pFloor && Html5FosterToFloor(p) ){
			/* No table on the spec's stack: the foster parent is its root,
			 * whose children the stand-in collects. */
			xmlAddChild(p->pFloor,pNode);
			return;
		}
	}
	if( pBefore ){
		if( pNode->type == XML_TEXT_NODE && pBefore->prev
		 && pBefore->prev->type == XML_TEXT_NODE ){
			/* libxml's own merge, which is what xmlAddPrevSibling runs when it
			 * does decide to merge -- so the dict-allocated content case is
			 * handled the way every other text append in this tree handles it. */
			xmlNodeAddContent(pBefore->prev,pNode->content);
			xmlFreeNode(pNode);
			return;
		}
		xmlAddPrevSibling(pBefore,pNode);
	}else{
		xmlAddChild(Html5Target(p),pNode);
	}
}
/*
 * The line a node records, as php's lexbor bridge stores it: lexbor's token
 * line, which counts the newlines BEFORE the token (so the first line is 0),
 * and 0 for an element no token of its own built -- an implied html, head,
 * body or tbody.  libxml keeps an unsigned short, so a line past it is capped:
 * a TEXT node keeps the real one in psvi, where xmlGetLineNo() looks for it,
 * and a capped element answers through its first child, as libxml's own
 * big-line rule does.
 */
static void Html5SetLine(xmlNodePtr pNode,sxu32 iLine)
{
	if( pNode == 0 ){
		return;
	}
	iLine = iLine > 0 ? iLine - 1 : 0;
	if( iLine >= 65535 ){
		pNode->line = 65535;
		if( pNode->type == XML_TEXT_NODE ){
			pNode->psvi = (void *)(ptrdiff_t)iLine;
		}
	}else{
		pNode->line = (unsigned short)iLine;
	}
}
static xmlNodePtr Html5NewElemNs(html5_parser *p,const char *zName,const char *zHref)
{
	xmlNodePtr pParent = Html5Target(p);
	xmlNodePtr pEl = xmlNewDocNode(p->pDoc,0,(const xmlChar *)zName,0);
	if( pEl == 0 ){
		return 0;
	}
	if( p->iTok == HTML5_TOK_START
	 && (xmlStrcasecmp((const xmlChar *)zName,(const xmlChar *)Html5TokName(p)) == 0
	  || (Html5Eq(zName,"img") && Html5Eq(Html5TokName(p),"image"))) ){
		/* built for the start tag being processed: that token's line */
		Html5SetLine(pEl,p->iNodeLine);
	}
	if( zHref ){
		/* Attached first: the declaration in scope is only findable from a
		 * node that is already under the element that states it. */
		Html5Attach(p,pEl);
		xmlSetNs(pEl,Html5NsGet(p,pEl,zHref,0));
		return pEl;
	}
	if( (p->iFlags & HTML5_NO_DEF_NS) == 0 ){
		/*
		 * The declaration belongs to the root of the tree being built, so a
		 * document with one root states it once.  Under NOIMPLIED there can be
		 * several roots and each states its own -- there is no node above them
		 * that could hold one for all.
		 */
		if( pParent == (xmlNodePtr)p->pDoc || p->pNs == 0 ){
			p->pNs = xmlNewNs(pEl,(const xmlChar *)HTML5_NS,0);
			PH7_DomNsMarkUnspelt(p->pNs);
		}
		xmlSetNs(pEl,p->pNs);
	}
	Html5Attach(p,pEl);
	return pEl;
}
static xmlNodePtr Html5NewElem(html5_parser *p,const char *zName)
{
	return Html5NewElemNs(p,zName,0);
}
static void Html5AddAttrs(html5_parser *p,xmlNodePtr pEl)
{
	html5_attr *aAttr = (html5_attr *)SySetBasePtr(&p->sAttr);
	const char *zBuf = (const char *)SyBlobData(&p->sAttrBuf);
	sxu32 i,n = SySetUsed(&p->sAttr);
	for( i = 0 ; i < n ; ++i ){
		const char *zName = zBuf + aAttr[i].nNameOfs;
		const char *zVal = zBuf + aAttr[i].nValOfs;
		if( zName[0] == 0 ){
			continue;
		}
		/* A repeated attribute is the FIRST one; the rest are dropped. */
		if( xmlHasProp(pEl,(const xmlChar *)zName) ){
			continue;
		}
		xmlNewProp(pEl,(const xmlChar *)zName,(const xmlChar *)zVal);
	}
}
/*
 * An `<html>` or `<body>` start tag the body's rules take (every mode but the
 * first two, foreign content and a frameset's `<body>` hands them there): a
 * parse error at its name, and, outside a template, the attributes the open
 * root -- or the open body, the stack's second element -- does not have yet.
 */
static void Html5RootStart(html5_parser *p,int bBody)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	Html5Err(p,"tree","unexpected-token",p->iTokLine,p->iTokCol,p->iTokCol2);
	if( SySetUsed(&p->sTmpl) > 0 ){
		return;
	}
	if( !bBody ){
		if( p->pHtml ){
			Html5AddAttrs(p,p->pHtml);
		}
		return;
	}
	if( SySetUsed(&p->sOpen) < 2 || p->pFloor
	 || !Html5Eq((const char *)apStack[1]->name,"body") ){
		return;
	}
	p->bFramesetOk = 0;
	Html5AddAttrs(p,apStack[1]);
}
/* A tag a mode refuses: php's error at its name. */
static void Html5TagErr(html5_parser *p,const char *zName)
{
	Html5Err(p,"tree",zName,p->iTokLine,p->iTokCol,p->iTokCol2);
}
/*
 * A detached copy of a formatting element: same name, same attributes, no
 * children.  Both the reconstruction and the adoption mint one, because the
 * spec builds them from the TOKEN the original was created for and the token
 * is long gone by then -- the element it built is the only record of it.
 */
static xmlNodePtr Html5CloneFmt(html5_parser *p,xmlNodePtr pSrc)
{
	xmlNodePtr pEl = xmlNewDocNode(p->pDoc,0,pSrc->name,0);
	xmlAttrPtr pAttr;
	if( pEl == 0 ){
		return 0;
	}
	/* (no line: lexbor builds the copy from no token of its own, and php's
	 * getLineNo() answers 0 for it) */
	if( (p->iFlags & HTML5_NO_DEF_NS) == 0 && p->pNs ){
		xmlSetNs(pEl,p->pNs);
	}
	for( pAttr = pSrc->properties ; pAttr ; pAttr = pAttr->next ){
		xmlChar *zVal = xmlNodeListGetString(p->pDoc,pAttr->children,1);
		xmlNewProp(pEl,pAttr->name,zVal ? zVal : (const xmlChar *)"");
		if( zVal ){
			xmlFree(zVal);
		}
	}
	return pEl;
}
/* ------------------------------------------------------------------ *
 * The list of active formatting elements
 * ------------------------------------------------------------------ */

static int Html5FmtIndex(html5_parser *p,xmlNodePtr pEl)
{
	xmlNodePtr *apFmt = (xmlNodePtr *)SySetBasePtr(&p->sFmt);
	int i,n = (int)SySetUsed(&p->sFmt);
	for( i = 0 ; i < n ; ++i ){
		if( apFmt[i] == pEl ){
			return i;
		}
	}
	return -1;
}
static void Html5FmtRemove(html5_parser *p,xmlNodePtr pEl)
{
	Html5SetRemoveAt(&p->sFmt,Html5FmtIndex(p,pEl));
}
static void Html5FmtMarker(html5_parser *p)
{
	xmlNodePtr pNull = 0;
	SySetPut(&p->sFmt,(const void *)&pNull);
}
static void Html5FmtClearToMarker(html5_parser *p)
{
	xmlNodePtr *apFmt = (xmlNodePtr *)SySetBasePtr(&p->sFmt);
	int n = (int)SySetUsed(&p->sFmt);
	while( n-- > 0 ){
		if( apFmt[n] == 0 ){
			break;
		}
	}
	if( n >= 0 ){
		p->sFmt.nUsed = (sxu32)n;      /* the marker goes with them */
	}
}
/* The innermost entry named `zName` after the last marker, or 0. */
static xmlNodePtr Html5FmtLast(html5_parser *p,const char *zName)
{
	xmlNodePtr *apFmt = (xmlNodePtr *)SySetBasePtr(&p->sFmt);
	int n = (int)SySetUsed(&p->sFmt);
	while( n-- > 0 ){
		if( apFmt[n] == 0 ){
			break;
		}
		if( Html5Eq((const char *)apFmt[n]->name,zName) ){
			return apFmt[n];
		}
	}
	return 0;
}
/* Same name and same attributes -- the Noah's Ark clause asks both. */
static int Html5SameFmt(xmlNodePtr pLeft,xmlNodePtr pRight)
{
	xmlAttrPtr pA,pB;
	int nLeft = 0,nRight = 0;
	if( !Html5Eq((const char *)pLeft->name,(const char *)pRight->name) ){
		return 0;
	}
	for( pA = pLeft->properties ; pA ; pA = pA->next ){
		nLeft++;
	}
	for( pB = pRight->properties ; pB ; pB = pB->next ){
		nRight++;
	}
	if( nLeft != nRight ){
		return 0;
	}
	for( pA = pLeft->properties ; pA ; pA = pA->next ){
		xmlChar *zL,*zR;
		int bSame;
		if( xmlHasProp(pRight,pA->name) == 0 ){
			return 0;
		}
		zL = xmlNodeListGetString(pLeft->doc,pA->children,1);
		zR = xmlGetProp(pRight,pA->name);
		bSame = zL && zR && Html5Eq((const char *)zL,(const char *)zR);
		if( zL ){
			xmlFree(zL);
		}
		if( zR ){
			xmlFree(zR);
		}
		if( !bSame ){
			return 0;
		}
	}
	return 1;
}
/*
 * Push a formatting element, under the Noah's Ark clause: three entries that
 * agree on name and attributes are the most the list may hold after its last
 * marker, and a fourth evicts the outermost of them.
 */
static void Html5FmtPush(html5_parser *p,xmlNodePtr pEl)
{
	xmlNodePtr *apFmt = (xmlNodePtr *)SySetBasePtr(&p->sFmt);
	int i,n = (int)SySetUsed(&p->sFmt);
	int nSame = 0,iFirst = -1;
	for( i = n - 1 ; i >= 0 ; --i ){
		if( apFmt[i] == 0 ){
			break;
		}
		if( Html5SameFmt(apFmt[i],pEl) ){
			nSame++;
			iFirst = i;
		}
	}
	if( nSame >= 3 && iFirst >= 0 ){
		Html5SetRemoveAt(&p->sFmt,iFirst);
	}
	SySetPut(&p->sFmt,(const void *)&pEl);
}
/*
 * Reconstruct: every entry after the last one that is still open is reopened,
 * innermost last, as a fresh element in the current position.  This is what
 * puts the `<i>` back around the text after `<b><i>x</b>y`.
 */
static void Html5Reconstruct(html5_parser *p)
{
	xmlNodePtr *apFmt = (xmlNodePtr *)SySetBasePtr(&p->sFmt);
	int i,n = (int)SySetUsed(&p->sFmt);
	if( n < 1 ){
		return;
	}
	i = n - 1;
	if( apFmt[i] == 0 || Html5StackIndex(p,apFmt[i]) >= 0 ){
		return;
	}
	while( i > 0 ){
		i--;
		if( apFmt[i] == 0 || Html5StackIndex(p,apFmt[i]) >= 0 ){
			i++;
			break;
		}
	}
	for( ; i < n ; ++i ){
		xmlNodePtr pNew = Html5CloneFmt(p,apFmt[i]);
		if( pNew == 0 ){
			break;
		}
		Html5Attach(p,pNew);
		Html5Push(p,pNew);
		apFmt[i] = pNew;
	}
}
/* Is `pEl` open with no scope marker between it and the current node? */
static int Html5InScope(html5_parser *p,xmlNodePtr pEl)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	int n = (int)SySetUsed(&p->sOpen);
	while( n-- > 0 ){
		if( apStack[n] == p->pFloor ){
			return 0;
		}
		if( apStack[n] == pEl ){
			return 1;
		}
		if( (Html5NsKind(apStack[n]) == HTML5_NSK_HTML && HTML5_IN(azHtml5Scope,(const char *)apStack[n]->name))
		 || Html5ForeignScopeEl(apStack[n]) ){
			return 0;
		}
	}
	return 0;
}
/*
 * The adoption agency algorithm.  Answers 0 when the name is not on the list
 * at all, which is the caller's cue to treat the end tag as any other.
 *
 * The outer loop is not a formality: one pass moves ONE block out of the
 * formatting element, and a `<b><div><i>x</b>` needs two -- the first to lift
 * the `<div>` out and the second to retire the copy the first left behind.
 */
static int Html5Adoption(html5_parser *p,const char *zName)
{
	xmlNodePtr pTop = Html5Top(p);
	int iOuter;
	if( pTop && Html5Eq((const char *)pTop->name,zName)
	 && Html5FmtIndex(p,pTop) < 0 ){
		Html5Pop(p);
		return 1;
	}
	for( iOuter = 0 ; iOuter < 8 ; ++iOuter ){
		xmlNodePtr *apStack;
		xmlNodePtr pFmt,pFurthest = 0,pAncestor,pNode,pLast,pNew,pChild;
		int iFmtStack,iBookmark,iInner,iNode,i,n;
		pFmt = Html5FmtLast(p,zName);
		if( pFmt == 0 ){
			return 0;
		}
		iFmtStack = Html5StackIndex(p,pFmt);
		if( iFmtStack < 0 ){
			Html5TagErr(p,"missing-element-in-open-elements-stack");
			Html5FmtRemove(p,pFmt);
			return 1;
		}
		/* out of scope (a table or a foreign bound between; an applet,
		 * object, marquee, cell or caption left a marker the list search
		 * above already stopped at): dropped, and said so */
		if( !Html5InScope(p,pFmt) ){
			Html5TagErr(p,"missing-element-in-scope");
			return 1;
		}
		/* once per pass: a second pass finds the next clone */
		if( pFmt != Html5Top(p) ){
			Html5TagErr(p,"unexpected-element-in-open-elements-stack");
		}
		apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
		n = (int)SySetUsed(&p->sOpen);
		for( i = iFmtStack + 1 ; i < n ; ++i ){
			if( (Html5NsKind(apStack[i]) == HTML5_NSK_HTML && HTML5_IN(azHtml5Special,(const char *)apStack[i]->name))
			 || Html5ForeignScopeEl(apStack[i]) ){
				pFurthest = apStack[i];
				break;
			}
		}
		if( pFurthest == 0 ){
			/* Nothing block-level is caught inside it: just close it. */
			while( (int)SySetUsed(&p->sOpen) > iFmtStack ){
				Html5Pop(p);
			}
			Html5FmtRemove(p,pFmt);
			return 1;
		}
		pAncestor = iFmtStack > 0 ? apStack[iFmtStack - 1] : 0;
		iBookmark = Html5FmtIndex(p,pFmt);
		pLast = pFurthest;
		iNode = Html5StackIndex(p,pFurthest);
		for( iInner = 1 ; ; ++iInner ){
			if( --iNode < 0 ){
				break;
			}
			pNode = ((xmlNodePtr *)SySetBasePtr(&p->sOpen))[iNode];
			if( pNode == pFmt ){
				break;
			}
			if( iInner > 3 ){
				Html5FmtRemove(p,pNode);
			}
			if( Html5FmtIndex(p,pNode) < 0 ){
				Html5SetRemoveAt(&p->sOpen,iNode);
				continue;
			}
			pNew = Html5CloneFmt(p,pNode);
			if( pNew == 0 ){
				break;
			}
			((xmlNodePtr *)SySetBasePtr(&p->sFmt))[Html5FmtIndex(p,pNode)] = pNew;
			((xmlNodePtr *)SySetBasePtr(&p->sOpen))[iNode] = pNew;
			if( pLast == pFurthest ){
				iBookmark = Html5FmtIndex(p,pNew) + 1;
			}
			xmlUnlinkNode(pLast);
			xmlAddChild(pNew,pLast);
			pLast = pNew;
		}
		xmlUnlinkNode(pLast);
		if( pAncestor && Html5NsKind(pAncestor) == HTML5_NSK_HTML
		 && (Html5Eq((const char *)pAncestor->name,"table") || Html5Eq((const char *)pAncestor->name,"tbody")
		     || Html5Eq((const char *)pAncestor->name,"tfoot") || Html5Eq((const char *)pAncestor->name,"thead")
		     || Html5Eq((const char *)pAncestor->name,"tr")) ){
			/* a table part as the common ancestor: only a table mode gets
			 * here, whose foster parenting the insertion obeys -- into the
			 * template above the table, or just before the table */
			xmlNodePtr pTmplAt = Html5FosterTemplate(p);
			xmlNodePtr pTableAt = pTmplAt ? 0 : Html5FosterBefore(p);
			if( pTmplAt ){
				xmlAddChild(pTmplAt,pLast);
			}else if( pTableAt ){
				xmlAddPrevSibling(pTableAt,pLast);
			}else{
				xmlAddChild(pAncestor,pLast);
			}
		}else{
			xmlAddChild(pAncestor ? pAncestor : (xmlNodePtr)p->pDoc,pLast);
		}
		pNew = Html5CloneFmt(p,pFmt);
		if( pNew == 0 ){
			return 1;
		}
		pChild = pFurthest->children;
		while( pChild ){
			xmlNodePtr pNext = pChild->next;
			xmlUnlinkNode(pChild);
			xmlAddChild(pNew,pChild);
			pChild = pNext;
		}
		xmlAddChild(pFurthest,pNew);
		i = Html5FmtIndex(p,pFmt);
		if( i >= 0 ){
			Html5SetRemoveAt(&p->sFmt,i);
			if( iBookmark > i ){
				iBookmark--;
			}
		}
		Html5SetInsertAt(&p->sFmt,iBookmark,pNew);
		i = Html5StackIndex(p,pFmt);
		if( i >= 0 ){
			Html5SetRemoveAt(&p->sOpen,i);
		}
		Html5SetInsertAt(&p->sOpen,Html5StackIndex(p,pFurthest) + 1,pNew);
	}
	return 1;
}
/* Does a start tag of this name reconstruct before it is inserted? */
static int Html5Reconstructs(const char *zName)
{
	/* the ruby annotations are inserted where the stack stands: their rule
	 * has no reconstruction step, so `<b><div><rt>` keeps the b outside */
	if( Html5Eq(zName,"rb") || Html5Eq(zName,"rp") || Html5Eq(zName,"rt")
	 || Html5Eq(zName,"rtc") ){
		return 0;
	}
	return !HTML5_IN(azHtml5Special,zName)
		|| HTML5_IN(azHtml5ReconSpecial,zName);
}
/*
 * The spec's `any other end tag`, which is where a formatting name lands when
 * the list does not hold it: walk out from the current node, close the first
 * element of that name, and STOP at the first special one -- a `</b>` spelled
 * inside a `<td>` whose `<b>` is outside it closes nothing at all.
 */
static void Html5EndTagOther(html5_parser *p,const char *zName)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	int n = (int)SySetUsed(&p->sOpen);
	while( n-- > 0 ){
		if( apStack[n] == p->pFloor ){
			return;
		}
		if( Html5Eq((const char *)apStack[n]->name,zName) ){
			while( (int)SySetUsed(&p->sOpen) > n ){
				Html5Pop(p);
			}
			return;
		}
		if( (Html5NsKind(apStack[n]) == HTML5_NSK_HTML && HTML5_IN(azHtml5Special,(const char *)apStack[n]->name))
		 || Html5ForeignScopeEl(apStack[n]) ){
			return;
		}
	}
}
/*
 * Is an element of this name open, with no scope marker above it?  `bButton`
 * asks the spec's BUTTON scope instead, which is the same walk with `<button>`
 * added to what stops it.  Only the `<p>` questions ask that one, and the two
 * answers differ in exactly one shape: a `<p>` with a `<button>` open inside
 * it is out of reach, so `<p><button><div>` leaves the div in the button
 * rather than closing the paragraph, and a `</p>` there closes nothing and
 * mints instead.
 */
/* The foreign elements that bound every scope: MathML's text integration
 * points and annotation-xml, and SVG's foreignObject, desc and title. */
static int Html5LowerEq(const char *zLeft,const char *zRight);
static int Html5ForeignScopeEl(xmlNodePtr pEl)
{
	const char *z = (const char *)pEl->name;
	switch( Html5NsKind(pEl) ){
	case HTML5_NSK_MATH:
		return Html5Eq(z,"mi") || Html5Eq(z,"mo") || Html5Eq(z,"mn") || Html5Eq(z,"ms")
			|| Html5Eq(z,"mtext") || Html5Eq(z,"annotation-xml");
	case HTML5_NSK_SVG:
		return Html5LowerEq(z,"foreignobject") || Html5Eq(z,"desc") || Html5Eq(z,"title");
	default:
		return 0;
	}
}
static int Html5NameInScopeEx(html5_parser *p,const char *zName,int bButton)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	int n = (int)SySetUsed(&p->sOpen);
	while( n-- > 0 ){
		const char *zOpen = (const char *)apStack[n]->name;
		if( apStack[n] == p->pFloor ){
			return 0;
		}
		if( Html5Eq(zOpen,zName) ){
			return 1;
		}
		if( (Html5NsKind(apStack[n]) == HTML5_NSK_HTML && HTML5_IN(azHtml5Scope,zOpen))
		 || Html5ForeignScopeEl(apStack[n])
		 || (bButton && Html5Eq(zOpen,"button")) ){
			return 0;
		}
	}
	return 0;
}
static void Html5ColgroupImplied(html5_parser *p,const char *zName);
/*
 * The element the INSERTION MODE stands for when the table modes are in
 * force: the nearest table, row group, row, cell or caption down the stack,
 * past whatever content was fostered out of the table and is still open
 * above it (the mode stays the table's while it is). 0 under a template, the
 * root or a floor.
 */
static xmlNodePtr Html5TableModeEl(html5_parser *p)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	int n = (int)SySetUsed(&p->sOpen);
	while( n-- > 0 ){
		const char *z = (const char *)apStack[n]->name;
		if( apStack[n] == p->pFloor ){
			return 0;
		}
		if( Html5NsKind(apStack[n]) != HTML5_NSK_HTML ){
			continue;   /* foreign content over the mode's element */
		}
		if( Html5Eq(z,"table") || Html5Eq(z,"tbody") || Html5Eq(z,"thead")
		 || Html5Eq(z,"tfoot") || Html5Eq(z,"tr") || Html5Eq(z,"td") || Html5Eq(z,"th")
		 || Html5Eq(z,"caption") ){
			return apStack[n];
		}
		if( Html5Eq(z,"template") || Html5Eq(z,"html") || Html5Eq(z,"body")
		 || Html5Eq(z,"colgroup") ){
			/* (an open column group is its own mode: its `</colgroup>` closes
			 * it, and is no table mode's to drop) */
			return 0;
		}
	}
	return 0;
}
/* The standard's "has an element in TABLE scope": only html, table and
 * template stop the walk. */
static int Html5InTableScope(html5_parser *p,const char *zName)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	int n = (int)SySetUsed(&p->sOpen);
	while( n-- > 0 ){
		const char *zOpen = (const char *)apStack[n]->name;
		if( apStack[n] == p->pFloor ){
			return 0;
		}
		if( Html5Eq(zOpen,zName) ){
			return 1;
		}
		if( Html5Eq(zOpen,"html") || Html5Eq(zOpen,"table") || Html5Eq(zOpen,"template") ){
			return 0;
		}
	}
	return 0;
}
/*
 * The end tags the three table modes and the caption IGNORE, each with its
 * error: lexbor's names, by the mode the current node stands for. Answers 1
 * when the token was such a one (reported and dropped).
 */
/*
 * The table kind of the innermost open template when it is what the table
 * modes stand on -- nothing between it and the current node but row groups,
 * rows and fostered content -- else 0.
 */
static int Html5TmplTableKind(html5_parser *p)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	int n = (int)SySetUsed(&p->sOpen);
	while( n-- > 0 ){
		const char *z = (const char *)apStack[n]->name;
		if( apStack[n] == p->pFloor || Html5NsKind(apStack[n]) != HTML5_NSK_HTML ){
			return 0;
		}
		if( Html5Eq(z,"template") ){
			sxu32 nT = SySetUsed(&p->sTmpl);
			return nT > 0 ? (((int *)SySetBasePtr(&p->sTmpl))[nT - 1] & HTML5_TMPL_KIND) : 0;
		}
		if( Html5Eq(z,"table") || Html5Eq(z,"td") || Html5Eq(z,"th") || Html5Eq(z,"caption")
		 || Html5Eq(z,"colgroup") || Html5Eq(z,"html") || Html5Eq(z,"body") ){
			return 0;
		}
	}
	return 0;
}
static int Html5TableEndIgnored(html5_parser *p,const char *zName)
{
	static const char * const azAlways[] = { "body","caption","col","colgroup","html","td","th" };
	xmlNodePtr pTop = Html5Top(p);
	const char *zTop;
	int bGroupTag;
	if( pTop && Html5NsKind(pTop) == HTML5_NSK_HTML && Html5Eq((const char *)pTop->name,"colgroup")
	 && Html5Eq(zName,"col") ){
		/* `in column group`: `</col>` is dropped, and said so */
		Html5TagErr(p,"unexpected-closed-token");
		return 1;
	}
	if( pTop && Html5NsKind(pTop) == HTML5_NSK_HTML && Html5Eq((const char *)pTop->name,"colgroup")
	 && !Html5Eq(zName,"colgroup") && !Html5Eq(zName,"col") && !Html5Eq(zName,"template") ){
		/* `in column group`: anything else closes the group and is asked
		 * again of the table */
		Html5ColgroupImplied(p,zName);
		pTop = Html5Top(p);
	}
	if( pTop == 0 ){
		return 0;
	}
	/* the mode's element, which fostered content above the table hides --
	 * an <svg> or a <math> among it: the foreign walk handed the tag over */
	pTop = Html5TableModeEl(p);
	if( pTop && (Html5Eq((const char *)pTop->name,"td") || Html5Eq((const char *)pTop->name,"th"))
	 && (Html5Eq(zName,"body") || Html5Eq(zName,"caption") || Html5Eq(zName,"col")
	     || Html5Eq(zName,"colgroup") || Html5Eq(zName,"html")) ){
		/* `in cell`: dropped, and said so */
		Html5TagErr(p,"unexpected-closed-token");
		return 1;
	}
	if( pTop && (Html5Eq((const char *)pTop->name,"td") || Html5Eq((const char *)pTop->name,"th")) ){
		return 0;
	}
	{
		/* a template whose content is a table's: `</table>` finds no table
		 * in table scope once the rows and row groups it closes are gone,
		 * and is named by the mode the template began in */
		int iKind = Html5TmplTableKind(p);
		if( iKind && Html5Eq(zName,"table") && !Html5InTableScope(p,"table")
		 && (pTop == 0 || !Html5Eq((const char *)pTop->name,"caption")) ){
			Html5TagErr(p,iKind == HTML5_TMPL_ROW ? "unexpected-token"
				: iKind == HTML5_TMPL_TBODY ? "missing-element-in-scope"
				: "unexpected-closed-token");
			return pTop == 0;
		}
		if( pTop == 0 ){
			/* nothing of the table open: the template stands for the mode
			 * it began in */
			if( iKind == 0 ){
				return 0;
			}
			zTop = iKind == HTML5_TMPL_ROW ? "tr" : iKind == HTML5_TMPL_TBODY ? "tbody" : "table";
		}else{
			zTop = (const char *)pTop->name;
		}
	}
	bGroupTag = Html5Eq(zName,"tbody") || Html5Eq(zName,"thead") || Html5Eq(zName,"tfoot");
	if( Html5Eq(zTop,"caption") ){
		if( !Html5Eq(zName,"caption") && (HTML5_IN(azAlways,zName) || bGroupTag || Html5Eq(zName,"tr")) ){
			Html5TagErr(p,"unexpected-closed-token");
			return 1;
		}
		return 0;
	}
	if( HTML5_IN(azAlways,zName) ){
		Html5TagErr(p,"unexpected-closed-token");
		return 1;
	}
	if( Html5Eq(zTop,"table") ){
		/* `in table`: a row group or a row it has not got */
		if( bGroupTag || Html5Eq(zName,"tr") ){
			Html5TagErr(p,"unexpected-closed-token");
			return 1;
		}
		return 0;
	}
	if( Html5Eq(zTop,"tr") ){
		/* `in row`: a row group not in table scope, or a row */
		if( (bGroupTag || Html5Eq(zName,"tr")) && !Html5InTableScope(p,zName) ){
			Html5TagErr(p,"unexpected-closed-token");
			return 1;
		}
		return 0;
	}
	/* `in table body` */
	if( Html5Eq(zName,"tr") ){
		Html5TagErr(p,"unexpected-closed-token");
		return 1;
	}
	if( bGroupTag && !Html5InTableScope(p,zName) ){
		Html5TagErr(p,"missing-element-in-scope");
		return 1;
	}
	return 0;
}
/*
 * An end tag that CLOSES the open cell -- its own, or a row, row group or
 * table in table scope -- reports, as lexbor's "close the cell" does, when
 * the current node is not the cell once the implied end tags are generated;
 * a `</td>`/`</th>` naming a cell not in table scope is dropped and said so.
 * Errors only: the tree's closing is unchanged.
 */
static int Html5ImpliedTop(html5_parser *p,const char *zExcept);
static void Html5CellCloseErr(html5_parser *p,const char *zName)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	int n = (int)SySetUsed(&p->sOpen),i,iTop;
	xmlNodePtr pCell = 0;
	int bCellTag = Html5Eq(zName,"td") || Html5Eq(zName,"th");
	int bCloses;
	{
		/* `in caption`: `</caption>` and `</table>` close it, and report when
		 * the current node is not the caption once implied ends are made */
		xmlNodePtr pMode = Html5TableModeEl(p);
		if( pMode && Html5Eq((const char *)pMode->name,"caption")
		 && Html5Eq(zName,"table") && !Html5InTableScope(p,"table") ){
			Html5TagErr(p,"unexpected-closed-token");
			return;
		}
		if( pMode && Html5Eq((const char *)pMode->name,"caption")
		 && (Html5Eq(zName,"caption") || Html5Eq(zName,"table")) ){
			iTop = Html5ImpliedTop(p,0);
			if( iTop < 0 || apStack[iTop] != pMode ){
				Html5TagErr(p,"unexpected-element-in-open-elements-stack");
			}
			return;
		}
	}
	for( i = n - 1 ; i >= 0 && apStack[i] != p->pFloor ; --i ){
		const char *zOpen = (const char *)apStack[i]->name;
		if( Html5NsKind(apStack[i]) != HTML5_NSK_HTML ){
			continue;
		}
		if( Html5Eq(zOpen,"td") || Html5Eq(zOpen,"th") ){
			pCell = apStack[i];
			break;
		}
		if( Html5Eq(zOpen,"table") || Html5Eq(zOpen,"template") || Html5Eq(zOpen,"html") ){
			break;
		}
	}
	if( pCell == 0 ){
		return;
	}
	if( bCellTag ){
		if( !Html5InTableScope(p,zName) ){
			Html5TagErr(p,"unexpected-closed-token");
			return;
		}
		bCloses = 1;
	}else if( Html5Eq(zName,"table") && !Html5InTableScope(p,"table") ){
		/* `</table>` in a cell with no table in table scope (a template's
		 * cell): dropped, and said so */
		Html5TagErr(p,"unexpected-closed-token");
		return;
	}else{
		bCloses = (Html5Eq(zName,"tr") || Html5Eq(zName,"tbody") || Html5Eq(zName,"thead")
			|| Html5Eq(zName,"tfoot") || Html5Eq(zName,"table")) && Html5InTableScope(p,zName);
	}
	if( !bCloses ){
		return;
	}
	iTop = Html5ImpliedTop(p,0);
	if( iTop < 0 || apStack[iTop] != pCell ){
		Html5TagErr(p,"missing-element-in-open-elements-stack");
	}
}
/*
 * Is a table open for a `<table>` start tag to close? That is the table
 * modes' rule, run while the select php's parser fosters out of a table is the
 * current node -- the mode is still the table's -- so the select does not hide
 * the table; a cell, a caption or a template still does (their content runs
 * the body rules, where a table nests).
 */
static int Html5TableToClose(html5_parser *p)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	int n = (int)SySetUsed(&p->sOpen);
	while( n-- > 0 ){
		const char *zOpen = (const char *)apStack[n]->name;
		if( apStack[n] == p->pFloor ){
			return 0;
		}
		if( Html5Eq(zOpen,"table") ){
			return 1;
		}
		/*
		 * Only a cell, a caption or a template takes the parser out of the
		 * table's own mode: what was FOSTERED out of the table -- a
		 * <marquee>, an <object>, an <applet>, anything -- leaves it in that
		 * mode, whose table scope those three do not bound.
		 */
		if( Html5Eq(zOpen,"td") || Html5Eq(zOpen,"th") || Html5Eq(zOpen,"caption")
		 || Html5Eq(zOpen,"template") || Html5Eq(zOpen,"html") ){
			return 0;
		}
	}
	return 0;
}
static int Html5NameInScope(html5_parser *p,const char *zName)
{
	return Html5NameInScopeEx(p,zName,FALSE);
}
/* The current start tag's value for `zName`, or a NULL when it has none. */
static const char * Html5TokAttr(html5_parser *p,const char *zName)
{
	html5_attr *aAttr = (html5_attr *)SySetBasePtr(&p->sAttr);
	const char *zBuf = (const char *)SyBlobData(&p->sAttrBuf);
	sxu32 i,n = SySetUsed(&p->sAttr);
	for( i = 0 ; i < n ; ++i ){
		if( Html5Eq(zBuf + aAttr[i].nNameOfs,zName) ){
			return zBuf + aAttr[i].nValOfs;
		}
	}
	return 0;
}
/*
 * Does a table's own insertion mode handle this start tag, so that it stays
 * inside the table?  `<input>` is the one answered by an attribute: a hidden
 * one is table furniture, any other is content and leaves.
 */
static int Html5TableOwns(html5_parser *p,const char *zName)
{
	if( Html5Eq(zName,"input") ){
		/* `hidden` matched ASCII case-insensitively here (the frameset-ok
		 * question asks it case-sensitively in lexbor, and still does) */
		const char *zType = Html5TokAttr(p,"type");
		int i;
		if( zType == 0 ){
			return 0;
		}
		for( i = 0 ; "hidden"[i] ; ++i ){
			if( Html5Lower((unsigned char)zType[i]) != "hidden"[i] ){
				return 0;
			}
		}
		return zType[6] == 0;
	}
	return Html5Eq(zName,"form") || HTML5_IN(azHtml5TableOwn,zName);
}
/* Insert the current start tag, pushing it unless it takes no children. */
static xmlNodePtr Html5InsertStart(html5_parser *p)
{
	const char *zName = Html5TokName(p);
	xmlNodePtr pEl = Html5NewElem(p,zName);
	if( pEl == 0 ){
		return 0;
	}
	Html5AddAttrs(p,pEl);
	if( HTML5_IN(azHtml5Void,zName) ){
		return pEl;
	}
	Html5Push(p,pEl);
	if( Html5Eq(zName,"pre") || Html5Eq(zName,"listing") || Html5Eq(zName,"textarea") ){
		p->bSkipLf = 1;
	}
	if( HTML5_IN(azHtml5Rcdata,zName) ){
		p->iText = HTML5_TEXT_RCDATA;
		p->pTextEl = pEl;
	}else if( HTML5_IN(azHtml5Raw,zName) ){
		p->iText = HTML5_TEXT_RAW;
		p->pTextEl = pEl;
	}else if( Html5Eq(zName,"plaintext") ){
		p->iText = HTML5_TEXT_PLAIN;
	}
	return pEl;
}
/*
 * A `<template>` is the one element whose content is parsed in a mode of its
 * own.  Every mode that can meet the start tag hands it here: the element is
 * inserted where the current mode would put it, the mode that was running is
 * PARKED, and the parser switches to `in template` until the matching end tag
 * hands the parked mode back.  Templates nest, so the parked modes are a
 * stack rather than one slot -- without it a `<template>` written in the head
 * fell through `in head`'s "anything else", which pops and re-runs the token
 * in `after head`, minting a second `<body>` INSIDE the head to hold content
 * that belongs in the template.
 */
static void Html5TemplateStart(html5_parser *p)
{
	int iSave = p->iMode;
	Html5InsertStart(p);
	Html5FmtMarker(p);
	p->bFramesetOk = 0;
	SySetPut(&p->sTmpl,(const void *)&iSave);
	p->iMode = HTML5_M_IN_TEMPLATE;
}
/*
 * The matching end tag, and the only way out short of the end of the document.
 * An end tag with no template open is dropped where a bare `Html5EndTag` would
 * have popped whatever else was open -- `</template>` written in a head with no
 * template closed the HEAD and sent the rest of it into the body.
 */
/* The end tags `</template>` generates THOROUGHLY before it asks its question. */
static const char * const azHtml5ImpliedThorough[] = {
	"caption","colgroup","dd","dt","li","optgroup","option","p","rb","rp","rt","rtc",
	"tbody","td","tfoot","th","thead","tr"
};
static void Html5TemplateEnd(html5_parser *p)
{
	int *aMode;
	sxu32 n;
	int i;
	xmlNodePtr *apStack;
	if( Html5OpenDepth(p,"template") < 0 ){
		Html5TagErr(p,"template-closed-token-without-opening-in-head-mode");
		return;
	}
	/*
	 * Once every implied end tag is generated the template must be the
	 * current node; anything else still open inside it (a <div>, a <b>, a
	 * table) is a parse error. The pop below closes all of it either way.
	 */
	apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	for( i = (int)SySetUsed(&p->sOpen) - 1 ; i >= 0
	 && HTML5_IN(azHtml5ImpliedThorough,(const char *)apStack[i]->name) ; --i ){
	}
	if( i < 0 || !Html5Eq((const char *)apStack[i]->name,"template") ){
		Html5TagErr(p,"template-element-is-not-current-in-head-mode");
	}
	Html5PopTo(p,"template");
	Html5FmtClearToMarker(p);
	n = SySetUsed(&p->sTmpl);
	aMode = (int *)SySetBasePtr(&p->sTmpl);
	if( n > 0 ){
		p->iMode = aMode[n - 1] & ~HTML5_TMPL_KIND;
		SySetPop(&p->sTmpl);
	}else{
		p->iMode = HTML5_M_IN_BODY;
	}
}
static void Html5InsertText(html5_parser *p)
{
	sxu32 n = SyBlobLength(&p->sBuf);
	if( n < 1 ){
		return;
	}
	/*
	 * Html5Attach merges a text node into a preceding text sibling on BOTH of
	 * its paths, which is exactly the spec's rule, so the tree never carries
	 * two adjacent ones.
	 */
	{
		xmlNodePtr pText = xmlNewDocTextLen(p->pDoc,
			(const xmlChar *)SyBlobData(&p->sBuf),(int)n);
		/* Text the table modes take is lexbor's PENDING table text, inserted
		 * when the NEXT token arrives and stamped with that token's line --
		 * which is where this token ended, the `<` the tokenizer stopped at. */
		Html5SetLine(pText,Html5InTableCtx(p) ? p->iLine : p->iNodeLine);
		Html5Attach(p,pText);
	}
}
/*
 * The frameset modes keep the whitespace of a character run and drop the rest
 * of it, so a run that is a mixture is inserted with its other bytes removed
 * rather than kept whole or dropped whole.
 */
static void Html5InsertSpaceOnly(html5_parser *p)
{
	const unsigned char *z = (const unsigned char *)SyBlobData(&p->sBuf);
	sxu32 i,n = SyBlobLength(&p->sBuf),nKeep = 0;
	unsigned char *zKeep = (unsigned char *)SyBlobData(&p->sBuf);
	for( i = 0 ; i < n ; ++i ){
		if( Html5IsSpace(z[i]) ){
			zKeep[nKeep++] = z[i];
		}
	}
	p->sBuf.nByte = nKeep;
	Html5InsertText(p);
}
static int Html5TextIsSpace(html5_parser *p)
{
	const unsigned char *z = (const unsigned char *)SyBlobData(&p->sBuf);
	sxu32 i,n = SyBlobLength(&p->sBuf);
	for( i = 0 ; i < n ; ++i ){
		if( !Html5IsSpace(z[i]) ){
			return 0;
		}
	}
	return 1;
}
/* The same question a mode that DROPS whitespace asks -- a form feed is not. */
static int Html5TextIsIgnSpace(html5_parser *p)
{
	const unsigned char *z = (const unsigned char *)SyBlobData(&p->sBuf);
	sxu32 i,n = SyBlobLength(&p->sBuf);
	if( p->iNulAt != (sxu32)-1 ){
		return 0;   /* a NUL was in it: no run of whitespace alone */
	}
	for( i = 0 ; i < n ; ++i ){
		if( !Html5IsIgnSpace(z[i]) ){
			return 0;
		}
	}
	return 1;
}
/* Drop the leading whitespace of a text token, keeping the rest. */
static void Html5TrimLeadingSpace(html5_parser *p)
{
	unsigned char *z = (unsigned char *)SyBlobData(&p->sBuf);
	sxu32 i = 0,n = SyBlobLength(&p->sBuf);
	if( n < 1 ){
		return;
	}
	while( i < n && i < p->iNulAt && Html5IsIgnSpace(z[i]) ){
		i++;
	}
	if( i > 0 ){
		sxu32 j;
		for( j = 0 ; j < n - i ; ++j ){
			z[j] = z[j + i];
		}
		p->sBuf.nByte = n - i;
		if( p->iNulAt != (sxu32)-1 ){
			p->iNulAt -= i;
		}
	}
}
/*
 * The head modes KEEP that whitespace rather than dropping it: the leading run
 * is inserted where a run of nothing but whitespace would have gone, and only
 * the rest is handed to the mode this token is about to walk into.  `before
 * html` and `before head` ignore it instead, so they still trim without
 * inserting -- which is why this is a second helper and not a flag on the
 * first.
 */
static void Html5SplitLeadingSpace(html5_parser *p)
{
	const unsigned char *z = (const unsigned char *)SyBlobData(&p->sBuf);
	sxu32 i = 0,n = SyBlobLength(&p->sBuf);
	while( i < n && i < p->iNulAt && Html5IsIgnSpace(z[i]) ){
		i++;
	}
	if( i > 0 ){
		p->sBuf.nByte = i;
		Html5InsertText(p);
		p->sBuf.nByte = n;
	}
	Html5TrimLeadingSpace(p);
}
static void Html5InsertComment(html5_parser *p,xmlNodePtr pParent)
{
	xmlNodePtr pC;
	SyBlobNullAppend(&p->sBuf);
	pC = xmlNewDocComment(p->pDoc,(const xmlChar *)SyBlobData(&p->sBuf));
	if( pC ){
		Html5SetLine(pC,p->iNodeLine);
		xmlAddChild(pParent,pC);
	}
}
/* ------------------------------------------------------------------ *
 * Foreign content: the SVG and MathML subtrees
 * ------------------------------------------------------------------ */

/*
 * Inside a `<svg>` or a `<math>` the tokenizer still lowercases every name it
 * reads, because it has no idea what tree it is feeding.  These two tables are
 * the spec's repair: the SVG names whose real spelling is mixed-case, and the
 * SVG attributes likewise.  A name that is in neither keeps the lowercased
 * spelling -- an unknown `<unknownThing>` is an `unknownthing` there too.
 */
typedef struct html5_fix html5_fix;
struct html5_fix { const char *zLow; const char *zFix; };
static const html5_fix aHtml5SvgTag[] = {
	{"altglyph","altGlyph"},{"altglyphdef","altGlyphDef"},
	{"altglyphitem","altGlyphItem"},{"animatecolor","animateColor"},
	{"animatemotion","animateMotion"},{"animatetransform","animateTransform"},
	{"clippath","clipPath"},{"feblend","feBlend"},
	{"fecolormatrix","feColorMatrix"},
	{"fecomponenttransfer","feComponentTransfer"},
	{"fecomposite","feComposite"},{"feconvolvematrix","feConvolveMatrix"},
	{"fediffuselighting","feDiffuseLighting"},
	{"fedisplacementmap","feDisplacementMap"},
	{"fedistantlight","feDistantLight"},{"fedropshadow","feDropShadow"},
	{"feflood","feFlood"},{"fefunca","feFuncA"},{"fefuncb","feFuncB"},
	{"fefuncg","feFuncG"},{"fefuncr","feFuncR"},
	{"fegaussianblur","feGaussianBlur"},{"feimage","feImage"},
	{"femerge","feMerge"},{"femergenode","feMergeNode"},
	{"femorphology","feMorphology"},{"feoffset","feOffset"},
	{"fepointlight","fePointLight"},
	{"fespecularlighting","feSpecularLighting"},
	{"fespotlight","feSpotLight"},{"fetile","feTile"},
	{"feturbulence","feTurbulence"},{"foreignobject","foreignObject"},
	{"glyphref","glyphRef"},{"lineargradient","linearGradient"},
	{"radialgradient","radialGradient"},{"textpath","textPath"}
};
static const html5_fix aHtml5SvgAttr[] = {
	{"attributename","attributeName"},{"attributetype","attributeType"},
	{"basefrequency","baseFrequency"},{"baseprofile","baseProfile"},
	{"calcmode","calcMode"},{"clippathunits","clipPathUnits"},
	{"diffuseconstant","diffuseConstant"},{"edgemode","edgeMode"},
	{"filterunits","filterUnits"},{"glyphref","glyphRef"},
	{"gradienttransform","gradientTransform"},{"gradientunits","gradientUnits"},
	{"kernelmatrix","kernelMatrix"},{"kernelunitlength","kernelUnitLength"},
	{"keypoints","keyPoints"},{"keysplines","keySplines"},
	{"keytimes","keyTimes"},{"lengthadjust","lengthAdjust"},
	{"limitingconeangle","limitingConeAngle"},{"markerheight","markerHeight"},
	{"markerunits","markerUnits"},{"markerwidth","markerWidth"},
	{"maskcontentunits","maskContentUnits"},{"maskunits","maskUnits"},
	{"numoctaves","numOctaves"},{"pathlength","pathLength"},
	{"patterncontentunits","patternContentUnits"},
	{"patterntransform","patternTransform"},{"patternunits","patternUnits"},
	{"pointsatx","pointsAtX"},{"pointsaty","pointsAtY"},
	{"pointsatz","pointsAtZ"},{"preservealpha","preserveAlpha"},
	{"preserveaspectratio","preserveAspectRatio"},
	{"primitiveunits","primitiveUnits"},{"refx","refX"},{"refy","refY"},
	{"repeatcount","repeatCount"},{"repeatdur","repeatDur"},
	{"requiredextensions","requiredExtensions"},
	{"requiredfeatures","requiredFeatures"},
	{"specularconstant","specularConstant"},
	{"specularexponent","specularExponent"},{"spreadmethod","spreadMethod"},
	{"startoffset","startOffset"},{"stddeviation","stdDeviation"},
	{"stitchtiles","stitchTiles"},{"surfacescale","surfaceScale"},
	{"systemlanguage","systemLanguage"},{"tablevalues","tableValues"},
	{"targetx","targetX"},{"targety","targetY"},{"textlength","textLength"},
	{"viewbox","viewBox"},{"viewtarget","viewTarget"},
	{"xchannelselector","xChannelSelector"},
	{"ychannelselector","yChannelSelector"},{"zoomandpan","zoomAndPan"}
};
/*
 * The HTML start tags that give up on the foreign subtree entirely: they are
 * so much more likely to be a page that forgot to close its `<svg>` than SVG
 * content that the spec pops back out to HTML and reprocesses the tag there.
 * `<font>` joins them only when it carries one of the three attributes that
 * make it the HTML one.
 */
static const char * const azHtml5Breakout[] = {
	"b","big","blockquote","body","br","center","code","dd","div","dl","dt",
	"em","embed","h1","h2","h3","h4","h5","h6","head","hr","i","img","li",
	"listing","menu","meta","nobr","ol","p","pre","ruby","s","small","span",
	"strong","strike","sub","sup","table","tt","u","ul","var"
};
/* The local names of the attributes that carry a namespace of their own. */
static const char * const azHtml5Xlink[] = {
	"actuate","arcrole","href","role","show","title","type"
};
static const char * const azHtml5Xml[] = { "lang","space" };

static int Html5LowerEq(const char *zLeft,const char *zRight)
{
	while( *zLeft != 0 && Html5Lower(*zLeft) == Html5Lower(*zRight) ){
		zLeft++;
		zRight++;
	}
	return *zLeft == 0 && *zRight == 0;
}
/* The namespace an open element is in.  Everything that is not one of the two
 * foreign ones -- the HTML namespace, no namespace at all -- answers HTML, and
 * that is what every rule below tests for. */
static int Html5NsKind(xmlNodePtr pEl)
{
	const char *zHref;
	if( pEl == 0 || pEl->ns == 0 || pEl->ns->href == 0 ){
		return HTML5_NSK_HTML;
	}
	zHref = (const char *)pEl->ns->href;
	if( Html5Eq(zHref,HTML5_SVG_NS) ){
		return HTML5_NSK_SVG;
	}
	if( Html5Eq(zHref,HTML5_MATH_NS) ){
		return HTML5_NSK_MATH;
	}
	return HTML5_NSK_HTML;
}
static const char * Html5NsHrefOf(int iKind)
{
	if( iKind == HTML5_NSK_SVG ){
		return HTML5_SVG_NS;
	}
	return iKind == HTML5_NSK_MATH ? HTML5_MATH_NS : 0;
}
/* A MathML `<annotation-xml>` whose `encoding` names an HTML flavour, and the
 * three SVG elements that hold HTML outright: inside one of these the HTML
 * rules run again, so a `<b>` under a `<foreignObject>` is an HTML `<b>`. */
static int Html5IsHtmlIp(xmlNodePtr pEl)
{
	int iKind = Html5NsKind(pEl);
	const char *zName;
	if( iKind == HTML5_NSK_HTML ){
		return 0;
	}
	zName = (const char *)pEl->name;
	if( iKind == HTML5_NSK_SVG ){
		return Html5Eq(zName,"foreignObject") || Html5Eq(zName,"desc")
			|| Html5Eq(zName,"title");
	}
	if( Html5Eq(zName,"annotation-xml") ){
		xmlChar *zEnc = xmlGetNoNsProp(pEl,(const xmlChar *)"encoding");
		int bHit = zEnc && (Html5LowerEq((const char *)zEnc,"text/html")
			|| Html5LowerEq((const char *)zEnc,"application/xhtml+xml"));
		if( zEnc ){
			xmlFree(zEnc);
		}
		return bHit;
	}
	return 0;
}
/* The five MathML token elements: HTML rules for everything but the two tags
 * that are genuinely MathML's own. */
static int Html5IsMathIp(xmlNodePtr pEl)
{
	const char *zName = pEl ? (const char *)pEl->name : "";
	return Html5NsKind(pEl) == HTML5_NSK_MATH
		&& (Html5Eq(zName,"mi") || Html5Eq(zName,"mo") || Html5Eq(zName,"mn")
		 || Html5Eq(zName,"ms") || Html5Eq(zName,"mtext"));
}
static const char * Html5TableFix(const char *zName,const html5_fix *aTab,int nTab)
{
	int i;
	for( i = 0 ; i < nTab ; ++i ){
		if( Html5Eq(aTab[i].zLow,zName) ){
			return aTab[i].zFix;
		}
	}
	return zName;
}
/*
 * The attributes of a foreign start tag.  Three things happen to a name that
 * do not happen in HTML: the SVG table restores its case, `definitionurl`
 * becomes MathML's `definitionURL`, and the handful of `xlink:`/`xml:` names
 * move into a real namespace instead of staying a name with a colon in it.
 * Anything else -- `foo:bar` included -- is stored verbatim.
 */
/* A declaration the source SPELLS sits where it was spelled: the HTML parser
 * keeps attribute order, so it goes after the last attribute stored so far
 * (the map anchor the DOM keeps in the spare field; none is the head), and to
 * the END of the element's declaration list, so that two spelt after the same
 * attribute keep their source order too. */
static void Html5SpellDecl(xmlNodePtr pEl,xmlNsPtr pNs)
{
	xmlAttrPtr pLast = pEl->properties;
	xmlNsPtr *ppNs;
	if( pNs == 0 ){
		return;
	}
	while( pLast && pLast->next ){
		pLast = pLast->next;
	}
	pNs->_private = (void *)pLast;
	for( ppNs = &pEl->nsDef ; *ppNs ; ppNs = &(*ppNs)->next ){
		if( *ppNs == pNs ){
			*ppNs = pNs->next;
			break;
		}
	}
	for( ppNs = &pEl->nsDef ; *ppNs ; ppNs = &(*ppNs)->next ){}
	*ppNs = pNs;
	pNs->next = 0;
}
static void Html5AddAttrsForeign(html5_parser *p,xmlNodePtr pEl,int iKind)
{
	html5_attr *aAttr = (html5_attr *)SySetBasePtr(&p->sAttr);
	const char *zBuf = (const char *)SyBlobData(&p->sAttrBuf);
	sxu32 i,n = SySetUsed(&p->sAttr);
	for( i = 0 ; i < n ; ++i ){
		const char *zName = zBuf + aAttr[i].nNameOfs;
		const char *zVal = zBuf + aAttr[i].nValOfs;
		const char *zLocal = 0;
		const char *zHref = 0;
		const char *zPfx = 0;
		if( zName[0] == 0 ){
			continue;
		}
		if( xmlStrEqual((const xmlChar *)zName,(const xmlChar *)"xmlns") || xmlStrEqual((const xmlChar *)zName,(const xmlChar *)"xmlns:xlink") ){
			/* The table's last two rows put these in the xmlns namespace: a
			 * DECLARATION the source spells. One that names the binding the
			 * element already has (the minted default, or an xlink one) is that
			 * binding, now spelled; a fresh one is declared here. Anything
			 * else stays the plain attribute it was. */
			const char *zDeclPfx = zName[5] ? "xlink" : 0;
			xmlNsPtr pNs;
			for( pNs = pEl->nsDef ; pNs ; pNs = pNs->next ){
				if( (zDeclPfx == 0) ? pNs->prefix == 0
				 : (pNs->prefix && xmlStrEqual(pNs->prefix,(const xmlChar *)zDeclPfx)) ){
					break;
				}
			}
			if( pNs && pNs->href && xmlStrEqual(pNs->href,(const xmlChar *)zVal) ){
				/* spelled after all -- and where the source spelled it */
				Html5SpellDecl(pEl,pNs);
				continue;
			}
			if( pNs == 0 && zDeclPfx != 0 && xmlStrEqual((const xmlChar *)zVal,(const xmlChar *)HTML5_XLINK_NS) ){
				Html5SpellDecl(pEl,xmlNewNs(pEl,(const xmlChar *)zVal,(const xmlChar *)zDeclPfx));
				continue;
			}
			/* ...and one naming ANOTHER URI is still the table's: an
			 * attribute in the xmlns namespace (`xmlns:xlink` is prefix
			 * xmlns, local xlink; `xmlns` is local xmlns), which no element
			 * declaration can stand for beside the binding it contradicts. */
			{
				const char *zXLocal = zDeclPfx ? "xlink" : "xmlns";
				xmlAttrPtr pAttr;
				if( xmlHasNsProp(pEl,(const xmlChar *)zXLocal,(const xmlChar *)HTML5_XMLNS_NS) ){
					continue;
				}
				pAttr = xmlNewNsProp(pEl,0,(const xmlChar *)zXLocal,(const xmlChar *)zVal);
				if( pAttr ){
					xmlNsPtr pXNs = PH7_DomNsForParsedAttr((xmlNodePtr)pAttr,HTML5_XMLNS_NS,
						zDeclPfx ? "xmlns" : 0);
					if( pXNs ){
						pAttr->ns = pXNs;
					}
				}
				continue;
			}
		}
		if( SyStrncmp(zName,"xlink:",sizeof("xlink:")-1) == 0
		 && HTML5_IN(azHtml5Xlink,zName + sizeof("xlink:") - 1) ){
			zLocal = zName + sizeof("xlink:") - 1;
			zHref = HTML5_XLINK_NS;
			zPfx = "xlink";
		}else if( SyStrncmp(zName,"xml:",sizeof("xml:")-1) == 0
		 && HTML5_IN(azHtml5Xml,zName + sizeof("xml:") - 1) ){
			zLocal = zName + sizeof("xml:") - 1;
			zHref = HTML5_XML_NS;
			zPfx = "xml";
		}else if( iKind == HTML5_NSK_SVG ){
			zLocal = Html5TableFix(zName,aHtml5SvgAttr,
				(int)SX_ARRAYSIZE(aHtml5SvgAttr));
		}else if( Html5Eq(zName,"definitionurl") ){
			zLocal = "definitionURL";
		}else{
			zLocal = zName;
		}
		if( zHref ){
			xmlNsPtr pNs = Html5NsGet(p,pEl,zHref,zPfx);
			if( xmlHasNsProp(pEl,(const xmlChar *)zLocal,(const xmlChar *)zHref) ){
				continue;
			}
			xmlNewNsProp(pEl,pNs,(const xmlChar *)zLocal,(const xmlChar *)zVal);
			continue;
		}
		if( xmlHasProp(pEl,(const xmlChar *)zLocal) ){
			continue;
		}
		xmlNewProp(pEl,(const xmlChar *)zLocal,(const xmlChar *)zVal);
	}
}
/*
 * A foreign start tag.  There is no void-element list here and no armed text
 * flavour: the ONLY thing that closes an element without an end tag is the
 * `/>` the source wrote, which HTML ignores and foreign content honours.
 */
static xmlNodePtr Html5InsertForeign(html5_parser *p,int iKind)
{
	const char *zName = Html5TokName(p);
	xmlNodePtr pEl;
	if( iKind == HTML5_NSK_SVG ){
		zName = Html5TableFix(zName,aHtml5SvgTag,(int)SX_ARRAYSIZE(aHtml5SvgTag));
	}
	pEl = Html5NewElemNs(p,zName,Html5NsHrefOf(iKind));
	if( pEl == 0 ){
		return 0;
	}
	Html5AddAttrsForeign(p,pEl,iKind);
	if( !p->bSelfClose ){
		Html5Push(p,pEl);
	}
	return pEl;
}
/* Does THIS token go through the foreign rules?  The question is asked of the
 * current node for every token, which is what lets one `<b>` inside a
 * `<foreignObject>` be HTML while its `<circle>` sibling is not. */
static int Html5UseForeign(html5_parser *p)
{
	xmlNodePtr pCur = Html5Top(p);
	const char *zTok = Html5TokName(p);
	if( pCur == 0 || p->iTok == HTML5_TOK_EOF
	 || Html5NsKind(pCur) == HTML5_NSK_HTML ){
		return 0;
	}
	if( Html5IsMathIp(pCur) ){
		if( p->iTok == HTML5_TOK_TEXT ){
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && !Html5Eq(zTok,"mglyph")
		 && !Html5Eq(zTok,"malignmark") ){
			return 0;
		}
	}
	if( Html5NsKind(pCur) == HTML5_NSK_MATH
	 && Html5Eq((const char *)pCur->name,"annotation-xml")
	 && p->iTok == HTML5_TOK_START && Html5Eq(zTok,"svg") ){
		return 0;
	}
	if( Html5IsHtmlIp(pCur)
	 && (p->iTok == HTML5_TOK_START || p->iTok == HTML5_TOK_TEXT) ){
		return 0;
	}
	return 1;
}
/* Is this the HTML tag that gives up on the subtree? */
static int Html5IsBreakout(html5_parser *p,const char *zName)
{
	if( HTML5_IN(azHtml5Breakout,zName) ){
		return 1;
	}
	if( Html5Eq(zName,"font") ){
		html5_attr *aAttr = (html5_attr *)SySetBasePtr(&p->sAttr);
		const char *zBuf = (const char *)SyBlobData(&p->sAttrBuf);
		sxu32 i,n = SySetUsed(&p->sAttr);
		for( i = 0 ; i < n ; ++i ){
			const char *zAt = zBuf + aAttr[i].nNameOfs;
			if( Html5Eq(zAt,"color") || Html5Eq(zAt,"face")
			 || Html5Eq(zAt,"size") ){
				return 1;
			}
		}
	}
	return 0;
}
/*
 * The foreign tree constructor.  Answers 1 when the token has to be handed
 * back to the HTML rules -- which is how both ways out of a foreign subtree
 * work: a breakout tag pops to the nearest HTML element and reprocesses, and
 * an end tag that matches nothing foreign walks down to an HTML element and
 * lets that element's own rules answer it.
 */
/*
 * A data-state text token's NULs, which the tokenizer keeps: HTML content
 * ignores each one, and foreign content takes U+FFFD instead. Both report the
 * `null-character` tree error over the token's span -- table text twice, as
 * lexbor's two table-text checks each do; the frameset modes say nothing --
 * but only for a token that ended at a `<`: lexbor's end-of-input
 * text path loses the count. Answers 1 when nothing of the token is left.
 */
static int Html5NulText(html5_parser *p,int bForeign)
{
	const char *z = (const char *)SyBlobData(&p->sBuf);
	sxu32 i,n = SyBlobLength(&p->sBuf);
	SyBlob sOut;
	if( p->iTok != HTML5_TOK_TEXT || p->bTextTok ){
		return 0;
	}
	for( i = 0 ; i < n && z[i] != 0 ; ++i ){
	}
	if( i >= n ){
		return 0;
	}
	SyBlobInit(&sOut,p->pAlloc);
	for( i = 0 ; i < n ; ++i ){
		if( z[i] != 0 ){
			SyBlobAppend(&sOut,&z[i],1);
		}else{
			if( p->iNulAt == (sxu32)-1 ){
				p->iNulAt = SyBlobLength(&sOut);
			}
			if( bForeign ){
				SyBlobAppend(&sOut,"\xEF\xBF\xBD",3);
			}
		}
	}
	/* over the RUN's span, less the whitespace a skipping mode drops, and
	 * not at all for a run the input's end closes -- lexbor's text-run error,
	 * the shape the initial mode's unexpected token already takes */
	if( bForeign ){
		Html5RunErr(p,"null-character",TRUE);
	}else if( p->iMode != HTML5_M_IN_FRAMESET
	 && p->iMode != HTML5_M_AFTER_FRAMESET && p->iMode != HTML5_M_AFTER_AFTER_FRAMESET ){
		Html5RunErr(p,"null-character",TRUE);
		if( Html5InTableCtx(p) ){
			Html5RunErr(p,"null-character",TRUE);
		}
	}
	SyBlobReset(&p->sBuf);
	SyBlobAppend(&p->sBuf,SyBlobData(&sOut),SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
	return SyBlobLength(&p->sBuf) == 0;
}
/* A text token of nothing but NULs. */
static int Html5NulOnly(html5_parser *p)
{
	const char *z = (const char *)SyBlobData(&p->sBuf);
	sxu32 i,n = SyBlobLength(&p->sBuf);
	if( p->iTok != HTML5_TOK_TEXT || p->bTextTok || n == 0 ){
		return 0;
	}
	for( i = 0 ; i < n ; ++i ){
		if( z[i] != 0 ){
			return 0;
		}
	}
	return 1;
}
/*
 * A NUL is content to every mode before `in body` and to both after-body
 * modes: their anything-else moves the token on -- html, head and body are
 * opened around it -- and only `in body` or a table drops the NUL, with its
 * error after any the walk raised. The frameset modes keep a token's
 * whitespace only, and a NUL is what makes it an error there. So in those
 * modes the NULs stay put.
 */
static int Html5NulDefers(html5_parser *p)
{
	const char *z = (const char *)SyBlobData(&p->sBuf);
	sxu32 i,n = SyBlobLength(&p->sBuf);
	if( p->iTok != HTML5_TOK_TEXT || p->bTextTok ){
		return 0;
	}
	switch( p->iMode ){
	case HTML5_M_INITIAL:
	case HTML5_M_BEFORE_HTML:
	case HTML5_M_BEFORE_HEAD:
	case HTML5_M_IN_HEAD:
	case HTML5_M_IN_HEAD_NOSCRIPT:
	case HTML5_M_AFTER_HEAD:
	case HTML5_M_AFTER_BODY:
	case HTML5_M_AFTER_AFTER_BODY:
	case HTML5_M_IN_FRAMESET:
	case HTML5_M_AFTER_FRAMESET:
	case HTML5_M_AFTER_AFTER_FRAMESET:
	case HTML5_M_TMPL_COLGROUP:
		break;
	default:
		return 0;
	}
	for( i = 0 ; i < n ; ++i ){
		if( z[i] == 0 ){
			return 1;
		}
	}
	return 0;
}
static int Html5ForeignDispatch(html5_parser *p)
{
	const char *zName = Html5TokName(p);
	switch( p->iTok ){
	case HTML5_TOK_TEXT:
		Html5NulText(p,TRUE);
		Html5InsertText(p);
		return 0;
	case HTML5_TOK_COMMENT:
		Html5InsertComment(p,Html5Target(p));
		return 0;
	case HTML5_TOK_START:
		if( Html5IsBreakout(p,zName) ){
			/* an HTML tag breaking out of foreign content: a parse error */
			Html5TagErr(p,"unexpected-token");
			while( Html5Top(p) && Html5Top(p) != p->pFloor
			 && Html5NsKind(Html5Top(p)) != HTML5_NSK_HTML
			 && !Html5IsHtmlIp(Html5Top(p)) && !Html5IsMathIp(Html5Top(p)) ){
				Html5Pop(p);
			}
			if( Html5Top(p) && Html5Top(p) == p->pFloor ){
				/* The spec's current node is the root here, an HTML element:
				 * the token goes to the HTML rules, past the context. */
				p->bHtmlRules = 1;
			}
			return 1;
		}
		Html5InsertForeign(p,Html5NsKind(Html5Top(p)));
		return 0;
	case HTML5_TOK_END: {
		xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
		int i = (int)SySetUsed(&p->sOpen) - 1;
		/* `</br>` and `</p>` break out of foreign content like a start tag
		 * does; any other end tag that does not name the current node is the
		 * standard's first-step parse error, whatever it then closes */
		if( Html5Eq(zName,"br") || Html5Eq(zName,"p") ){
			/* popped out of the foreign subtree first, so the HTML rules
			 * they are reprocessed under (which re-run each as a START tag)
			 * do not meet foreign content again */
			Html5TagErr(p,"unexpected-token");
			while( Html5Top(p) && Html5Top(p) != p->pFloor
			 && Html5NsKind(Html5Top(p)) != HTML5_NSK_HTML
			 && !Html5IsHtmlIp(Html5Top(p)) && !Html5IsMathIp(Html5Top(p)) ){
				Html5Pop(p);
			}
			p->bHtmlRules = 1;
			return 1;
		}else if( i >= 0 && apStack[i] != p->pFloor
		 && !Html5LowerEq((const char *)apStack[i]->name,zName) ){
			Html5TagErr(p,"unexpected-element-in-open-elements-stack");
		}
		/* The comparison is case-INSENSITIVE, because the stack holds the
		 * repaired spelling and the token holds the lowercased one: `</G>`
		 * and `</clippath>` both close what they name. */
		for( ; i >= 0 ; --i ){
			if( apStack[i] == p->pFloor ){
				p->bHtmlRules = 1;
				return 1;
			}
			/* an HTML element reached on the way out hands the token over
			 * before its name is compared: `<div><svg></div>` is the body's
			 * `</div>`, not a match the walk pops to */
			if( Html5NsKind(apStack[i]) == HTML5_NSK_HTML ){
				p->bHtmlRules = 1;
				return 1;
			}
			if( Html5LowerEq((const char *)apStack[i]->name,zName) ){
				while( (int)SySetUsed(&p->sOpen) > i ){
					Html5Pop(p);
				}
				return 0;
			}
		}
		return 0;
	}
	default:
		break;
	}
	return 0;
}
/*
 * A list item's own start tag closes the one it is a sibling of -- which, with
 * a formatting element left open inside that one, is no longer the innermost
 * open element.  The walk is the spec's: out from the current node, closing
 * the first `zOne`/`zTwo` it reaches, and stopping at a special element that
 * is not one of the three a list item is allowed to sit inside.
 */
static void Html5GenImplied(html5_parser *p,const char *zExcept);
static void Html5CloseListItem(html5_parser *p,const char *zOne,const char *zTwo)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	int n = (int)SySetUsed(&p->sOpen);
	while( n-- > 0 ){
		const char *zTop = (const char *)apStack[n]->name;
		if( apStack[n] == p->pFloor ){
			return;
		}
		if( Html5Eq(zTop,zOne) || Html5Eq(zTop,zTwo) ){
			xmlNodePtr pCur;
			Html5GenImplied(p,zTop);
			pCur = Html5Top(p);
			if( pCur == 0 || !Html5Eq((const char *)pCur->name,zTop) ){
				Html5TagErr(p,"unexpected-element-in-open-elements-stack");
			}
			while( (int)SySetUsed(&p->sOpen) > n ){
				Html5Pop(p);
			}
			return;
		}
		if( Html5NsKind(apStack[n]) == HTML5_NSK_HTML
		 && HTML5_IN(azHtml5Special,zTop) && !Html5Eq(zTop,"address")
		 && !Html5Eq(zTop,"div") && !Html5Eq(zTop,"p") ){
			return;
		}
		/* the foreign special elements stop it too -- annotation-xml aside,
		 * which lexbor's walk does not count */
		if( Html5ForeignScopeEl(apStack[n]) && !Html5Eq(zTop,"annotation-xml") ){
			return;
		}
	}
}
/*
 * The two start tags a select answers for itself. A `<select>` with one in
 * scope closes it and is dropped; an `<input>` closes it and is inserted
 * beside it. In a fragment parsed for a select both are dropped. Answers 1
 * when the token is spent.
 */
static int Html5SelectImplied(html5_parser *p,const char *zName)
{
	int bSelect = Html5Eq(zName,"select");
	if( !bSelect && !Html5Eq(zName,"input") ){
		return 0;
	}
	if( p->pFloor && Html5NsKind(p->pFloor) == HTML5_NSK_HTML
	 && Html5Eq((const char *)p->pFloor->name,"select") ){
		return 1;
	}
	if( Html5NameInScope(p,"select") ){
		/* lexbor's error id for this has no name in its table */
		Html5TagErr(p,"unknown error");
		Html5PopTo(p,"select");
		return bSelect;
	}
	return 0;
}
/* Generate the implied end tags, all of them or all but one. */
static void Html5GenImplied(html5_parser *p,const char *zExcept)
{
	while( Html5Top(p) && Html5Top(p) != p->pFloor
	 && HTML5_IN(azHtml5ImpliedEnd,(const char *)Html5Top(p)->name)
	 && !(zExcept && Html5Eq((const char *)Html5Top(p)->name,zExcept)) ){
		Html5Pop(p);
	}
}
/* The `in body` start-tag rules that are about what is ALREADY open. A
 * `<select>`'s content is parsed by these same rules -- php's parser follows
 * the 2025 spec, which has no select insertion mode -- with the few select
 * questions below. */
static void Html5BodyImplied(html5_parser *p,const char *zName)
{
	/*
	 * The `<p>` being closed need not be the innermost open element: a
	 * formatting element left open inside it sits above it now, and the spec
	 * closes the p under it rather than giving up.
	 */
	if( HTML5_IN(azHtml5ClosesP,zName)
	 && !(p->bQuirks == 1 && Html5Eq(zName,"table"))
	 && Html5NameInScopeEx(p,"p",TRUE) ){
		xmlNodePtr pCur;
		Html5GenImplied(p,"p");
		pCur = Html5Top(p);
		if( pCur == 0 || !Html5Eq((const char *)pCur->name,"p") ){
			Html5TagErr(p,"unexpected-element-in-open-elements-stack");
		}
		Html5PopTo(p,"p");
	}
	/* A button does not nest in a button: one already in scope is closed,
	 * with whatever is still open inside it -- inside a select too, where
	 * php's parser takes buttons as content. */
	if( Html5Eq(zName,"button") && Html5NameInScope(p,"button") ){
		Html5TagErr(p,"unexpected-token");
		Html5PopTo(p,"button");
	}
	if( Html5Eq(zName,"li") ){
		Html5CloseListItem(p,"li","li");
	}
	if( (Html5Eq(zName,"dd") || Html5Eq(zName,"dt")) ){
		Html5CloseListItem(p,"dd","dt");
	}
	if( Html5Eq(zName,"option") || Html5Eq(zName,"optgroup") ){
		/* With a select in scope the open option (an optgroup too, for an
		 * optgroup) is closed by the implied end tags; elsewhere only an
		 * option that is the current node is. */
		if( Html5NameInScope(p,"select") ){
			Html5GenImplied(p,Html5Eq(zName,"option") ? "optgroup" : 0);
			if( Html5NameInScope(p,"option") ){
				/* an option still open past the implied ends: lexbor reports
				 * it under no name of its own */
				Html5TagErr(p,"unknown error");
			}
		}else if( Html5Top(p) && Html5Eq((const char *)Html5Top(p)->name,"option") ){
			Html5Pop(p);
		}
	}
	if( Html5Eq(zName,"hr") && Html5NameInScope(p,"select") ){
		Html5GenImplied(p,0);
		if( Html5NameInScope(p,"option") ){
			Html5TagErr(p,"unknown error");
		}
	}
	/*
	 * A ruby's annotations are siblings: with a ruby in scope, an `<rb>` or
	 * `<rtc>` closes whatever implied element is open (an `<rt>`, an `<rp>`,
	 * an `<rtc>`), and an `<rt>` or `<rp>` the same but for an `<rtc>`, which
	 * it goes inside. lexbor then asks about the current node whether or not
	 * a ruby was in scope -- and for `<rt>`/`<rp>` asks "not an rtc OR not a
	 * ruby", which no node passes -- under its own name for it.
	 */
	if( Html5Eq(zName,"rb") || Html5Eq(zName,"rtc") ){
		xmlNodePtr pTop;
		if( Html5NameInScope(p,"ruby") ){
			Html5GenImplied(p,0);
		}
		pTop = Html5Top(p);
		if( pTop == 0 || !Html5Eq((const char *)pTop->name,"ruby") ){
			Html5TagErr(p,"missing-element-in-open-elements-stack");
		}
	}
	if( Html5Eq(zName,"rt") || Html5Eq(zName,"rp") ){
		if( Html5NameInScope(p,"ruby") ){
			Html5GenImplied(p,"rtc");
		}
		Html5TagErr(p,"missing-element-in-open-elements-stack");
	}
	if( zName[0] == 'h' && zName[1] >= '1' && zName[1] <= '6'
	 && zName[2] == 0 ){
		xmlNodePtr pTop = Html5Top(p);
		if( pTop && pTop->name[0] == 'h' && pTop->name[1] >= '1'
		 && pTop->name[1] <= '6' && pTop->name[2] == 0 ){
			Html5TagErr(p,"unexpected-element-in-open-elements-stack");
			Html5Pop(p);
		}
	}
}
/*
 * The table implications, which is all the four table insertion modes decide.
 * A `<tr>` needs a row-group above it and a `<td>` needs a row; the stack says
 * which of them the source already spelled.
 */
/* The nearest table element above the innermost template, or 0. */
static const char *Html5TmplTableCtx(html5_parser *p)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	int n = (int)SySetUsed(&p->sOpen);
	while( n-- > 0 ){
		const char *z = (const char *)apStack[n]->name;
		if( Html5Eq(z,"template") ){
			return 0;
		}
		if( Html5Eq(z,"td") || Html5Eq(z,"th") || Html5Eq(z,"tr") || Html5Eq(z,"tbody")
		 || Html5Eq(z,"thead") || Html5Eq(z,"tfoot") || Html5Eq(z,"caption")
		 || Html5Eq(z,"colgroup") ){
			return z;
		}
	}
	return 0;
}
/*
 * A `<table>` start tag inside a template whose content is a table's, with
 * no cell or caption between: the table modes find no table in table scope
 * (the template bounds it) and drop the tag -- a column group the template
 * holds is popped first, as its `anything else` does. Answers 1 when dropped.
 */
static int Html5TmplTableDropped(html5_parser *p)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	int n = (int)SySetUsed(&p->sOpen);
	while( n-- > 0 ){
		const char *z = (const char *)apStack[n]->name;
		if( apStack[n] == p->pFloor || Html5NsKind(apStack[n]) != HTML5_NSK_HTML ){
			return 0;
		}
		if( Html5Eq(z,"table") || Html5Eq(z,"td") || Html5Eq(z,"th")
		 || Html5Eq(z,"caption") || Html5Eq(z,"html") || Html5Eq(z,"body") ){
			return 0;
		}
		if( Html5Eq(z,"template") ){
			sxu32 nT = SySetUsed(&p->sTmpl);
			if( nT == 0 || (((int *)SySetBasePtr(&p->sTmpl))[nT - 1] & HTML5_TMPL_KIND) == 0 ){
				return 0;
			}
			if( Html5Eq((const char *)Html5Top(p)->name,"colgroup") ){
				Html5Pop(p);
			}
			return 1;
		}
	}
	return 0;
}
/* Pop until the current node is one of the two names or the template. */
static void Html5TmplClearTo(html5_parser *p,const char *zOne,const char *zTwo,const char *zThree)
{
	while( Html5Top(p) && Html5Top(p) != p->pFloor ){
		const char *z = (const char *)Html5Top(p)->name;
		if( Html5Eq(z,"template") || Html5Eq(z,"html") || (zOne && Html5Eq(z,zOne))
		 || (zTwo && Html5Eq(z,zTwo)) || (zThree && Html5Eq(z,zThree)) ){
			return;
		}
		Html5Pop(p);
	}
}
/*
 * A table start tag inside a template whose content is a table's: the
 * table modes the spec runs there, with the template where the table would
 * be -- the bound of every table scope, and no tbody or tr implied above it
 * unless the mode the template began in asks for one. The mode is read off
 * the nearest table element above the template, or else is the template's
 * own. Answers 1 when the tag is dropped.
 */
static int Html5TmplTableStart(html5_parser *p,const char *zName,int iBase)
{
	int bCell = Html5Eq(zName,"td") || Html5Eq(zName,"th");
	int bRow = Html5Eq(zName,"tr");
	int bGroup = Html5Eq(zName,"tbody") || Html5Eq(zName,"thead") || Html5Eq(zName,"tfoot");
	int nGuard;
	if( !HTML5_IN(azHtml5NoTable,zName) ){
		return 0;
	}
	for( nGuard = 0 ; nGuard < 12 ; ++nGuard ){
		const char *zCtx = Html5TmplTableCtx(p);
		if( zCtx && (Html5Eq(zCtx,"td") || Html5Eq(zCtx,"th")) ){
			/* in cell: the cell closes and the tag is the row's */
			const char *zCell = Html5Eq(zCtx,"td") ? "td" : "th";
			Html5GenImplied(p,0);
			Html5PopTo(p,zCell);
			continue;
		}
		if( zCtx && Html5Eq(zCtx,"caption") ){
			Html5PopTo(p,"caption");
			continue;
		}
		if( zCtx && Html5Eq(zCtx,"colgroup") ){
			if( Html5Eq(zName,"col") ){
				return 0;
			}
			Html5PopTo(p,"colgroup");
			continue;
		}
		if( (zCtx && Html5Eq(zCtx,"tr")) || (!zCtx && iBase == HTML5_TMPL_ROW) ){
			/* in row */
			Html5TmplClearTo(p,"tr",0,0);
			if( bCell ){
				return 0;
			}
			if( !zCtx ){
				Html5TagErr(p,"unexpected-token");
				return 1;          /* no row in table scope */
			}
			Html5PopTo(p,"tr");
			continue;
		}
		if( zCtx || iBase == HTML5_TMPL_TBODY ){
			/* in table body */
			Html5TmplClearTo(p,"tbody","thead","tfoot");
			if( bRow ){
				return 0;
			}
			if( bCell ){
				xmlNodePtr pRow;
				Html5TagErr(p,"unexpected-token");     /* no row: one is implied */
				pRow = Html5NewElem(p,"tr");
				if( pRow == 0 ){
					return 1;
				}
				Html5Push(p,pRow);
				continue;
			}
			if( !zCtx ){
				Html5TagErr(p,"missing-element-in-scope");
				return 1;          /* no row group in table scope */
			}
			Html5Pop(p);
			continue;
		}
		/* in table */
		Html5TmplClearTo(p,0,0,0);
		if( bRow || bCell ){
			xmlNodePtr pGrp = Html5NewElem(p,"tbody");
			if( pGrp == 0 ){
				return 1;
			}
			Html5Push(p,pGrp);
			continue;
		}
		if( Html5Eq(zName,"col") ){
			xmlNodePtr pGrp = Html5NewElem(p,"colgroup");
			if( pGrp == 0 ){
				return 1;
			}
			Html5Push(p,pGrp);
			return 0;
		}
		(void)bGroup;
		return 0;
	}
	return 1;
}
static int Html5TableImplied(html5_parser *p,const char *zName)
{
	int bCell = Html5Eq(zName,"td") || Html5Eq(zName,"th");
	int bRow = Html5Eq(zName,"tr");
	int bGroup = Html5Eq(zName,"tbody") || Html5Eq(zName,"thead")
		|| Html5Eq(zName,"tfoot");
	{
		/*
		 * The stack is cleared back to a `table`, a `template` or the root, so
		 * a template written between the tag and the table under it IS the
		 * context: the row belongs to the template, no row group is implied
		 * for it, and the table below never sees it.
		 */
		xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
		sxu32 n = SySetUsed(&p->sOpen);
		int bTable = 0;
		while( n-- > 0 ){
			if( Html5Eq((const char *)apStack[n]->name,"template") ){
				sxu32 nT = SySetUsed(&p->sTmpl);
				int iKind = nT > 0
					? (((int *)SySetBasePtr(&p->sTmpl))[nT - 1] & HTML5_TMPL_KIND) : 0;
				return iKind ? Html5TmplTableStart(p,zName,iKind) : 0;
			}
			if( Html5Eq((const char *)apStack[n]->name,"table") ){
				bTable = 1;
				break;
			}
			if( apStack[n] == p->pFloor ){
				bTable = Html5NsKind(p->pFloor) == HTML5_NSK_HTML
					&& Html5FloorIsTable((const char *)p->pFloor->name);
				break;
			}
		}
		if( !bTable ){
			return 0;
		}
	}
	if( Html5Eq(zName,"col") ){
		/* A `<col>` needs a column group the way a `<td>` needs a row. */
		if( Html5Top(p) && Html5Eq((const char *)Html5Top(p)->name,"colgroup") ){
			return 0;
		}
		while( Html5Top(p) && Html5Top(p) != p->pFloor
		 && !Html5Eq((const char *)Html5Top(p)->name,"table") ){
			Html5Pop(p);
		}
		if( Html5Top(p) && Html5Eq((const char *)Html5Top(p)->name,"table") ){
			xmlNodePtr pGrp = Html5NewElem(p,"colgroup");
			if( pGrp ){
				Html5Push(p,pGrp);
			}
		}
		return 0;
	}
	if( bGroup || Html5Eq(zName,"caption") || Html5Eq(zName,"colgroup") ){
		while( Html5Top(p) && Html5Top(p) != p->pFloor
		 && !Html5Eq((const char *)Html5Top(p)->name,"table") ){
			Html5Pop(p);
		}
		return 0;
	}
	if( bRow || bCell ){
		/*
		 * `Clear the stack back to a table context`, which is also what
		 * closes a cell beside an open one.  Whatever was fostered out of the
		 * table is still stacked ABOVE it, and a row or a cell belongs to the
		 * table under all of it rather than to the content that left.
		 */
		while( Html5Top(p) && Html5Top(p) != p->pFloor ){
			const char *zTop = (const char *)Html5Top(p)->name;
			if( Html5Eq(zTop,"table") || Html5Eq(zTop,"tbody")
			 || Html5Eq(zTop,"thead") || Html5Eq(zTop,"tfoot")
			 || Html5Eq(zTop,"html") ){
				break;
			}
			if( bCell && Html5Eq(zTop,"tr") ){
				break;
			}
			Html5Pop(p);
		}
		if( Html5Top(p) && Html5Eq((const char *)Html5Top(p)->name,"table") ){
			xmlNodePtr pGrp = Html5NewElem(p,"tbody");
			if( pGrp ){
				Html5Push(p,pGrp);
			}
		}
		if( bCell && Html5Top(p)
		 && !Html5Eq((const char *)Html5Top(p)->name,"tr") ){
			/* `in table body`'s td/th: a parse error, and the row it needs
			 * is implied */
			xmlNodePtr pRow;
			Html5TagErr(p,"unexpected-token");
			pRow = Html5NewElem(p,"tr");
			if( pRow ){
				Html5Push(p,pRow);
			}
		}
	}
	return 0;
}
/*
 * A column group holds nothing but `<col>`, so anything else written while one
 * is open closes it first and is then reconsidered against the table under it
 * -- usually to be fostered straight back out.  Whitespace stays, the way it
 * does in the table itself.
 */
static void Html5ColgroupImplied(html5_parser *p,const char *zName)
{
	xmlNodePtr pTop = Html5Top(p);
	if( pTop == 0 || Html5NsKind(pTop) != HTML5_NSK_HTML
	 || !Html5Eq((const char *)pTop->name,"colgroup") ){
		return;     /* (a MathML or SVG <colgroup> is no column group) */
	}
	if( zName && (Html5Eq(zName,"col") || Html5Eq(zName,"template")) ){
		return;
	}
	Html5Pop(p);
}
/*
 * `</form>` outside a template: the form the pointer names is closed by
 * identity. The pointer is cleared whatever happens next; the form must be in
 * scope; the end tags it implies are generated; and the form alone leaves the
 * stack -- whatever the source opened inside it and left open (a `<div>`)
 * stays open, so what follows still lands inside the form's subtree.
 */
static void Html5FormEnd(html5_parser *p)
{
	xmlNodePtr pForm = p->pForm;
	int i;
	p->pForm = 0;
	if( pForm == 0 || !Html5InScope(p,pForm) ){
		return;
	}
	while( Html5Top(p) && Html5Top(p) != pForm && Html5Top(p) != p->pFloor
	 && HTML5_IN(azHtml5ImpliedEnd,(const char *)Html5Top(p)->name) ){
		Html5Pop(p);
	}
	if( Html5Top(p) == pForm ){
		Html5Pop(p);
		return;
	}
	i = Html5StackIndex(p,pForm);
	if( i >= 0 ){
		Html5SetRemoveAt(&p->sOpen,i);
	}
}
/* The block end tags, which close their element only while it is in SCOPE:
 * one left open outside a select, a table cell or the like is not reached.
 * (`</form>` reaches this list only inside a template.) */
static const char * const azHtml5BlockEnd[] = {
	"address","article","aside","blockquote","button","center","details","dialog",
	"dir","div","dl","fieldset","figcaption","figure","footer","form","header","hgroup",
	"listing","main","menu","nav","ol","pre","search","section","select","summary","ul"
};
/* The generic end tag: pop to it, or ignore it if it is not open. */
static int Html5ScopeHas(html5_parser *p,const char *zName,int bList,int bButton);
static void Html5EndTag(html5_parser *p,const char *zName)
{
	if( HTML5_IN(azHtml5Void,zName) ){
		return;
	}
	if( !HTML5_IN(azHtml5Special,zName) ){
		/* "Any other end tag": the walk out stops at the first special
		 * element, so `</option>` with a `<div>` open inside it is ignored. */
		Html5EndTagOther(p,zName);
		return;
	}
	if( Html5OpenDepth(p,zName) < 0 ){
		return;
	}
	if( HTML5_IN(azHtml5BlockEnd,zName) && !Html5NameInScope(p,zName) ){
		return;
	}
	if( Html5Eq(zName,"li") ? !Html5ScopeHas(p,zName,TRUE,FALSE)
	 : (Html5Eq(zName,"dd") || Html5Eq(zName,"dt") || Html5Eq(zName,"applet")
	    || Html5Eq(zName,"marquee") || Html5Eq(zName,"object")) && !Html5NameInScope(p,zName) ){
		return;
	}
	Html5PopTo(p,zName);
}
/* Does `pParent` already hold an element of this name? */
static xmlNodePtr Html5ChildNamed(xmlNodePtr pParent,const char *zName)
{
	xmlNodePtr pCur;
	for( pCur = pParent ? pParent->children : 0 ; pCur ; pCur = pCur->next ){
		if( pCur->type == XML_ELEMENT_NODE
		 && Html5Eq((const char *)pCur->name,zName) ){
			return pCur;
		}
	}
	return 0;
}
static void Html5OpenHtml(html5_parser *p,int bWithAttrs)
{
	xmlNodePtr pHtml;
	pHtml = Html5NewElem(p,"html");
	if( pHtml == 0 ){
		return;
	}
	if( bWithAttrs ){
		Html5AddAttrs(p,pHtml);
	}
	xmlDocSetRootElement(p->pDoc,pHtml);
	p->pHtml = pHtml;
	Html5Push(p,pHtml);
	p->iMode = HTML5_M_BEFORE_HEAD;
}
static void Html5OpenHead(html5_parser *p,int bWithAttrs)
{
	xmlNodePtr pHead;
	pHead = Html5NewElem(p,"head");
	if( pHead == 0 ){
		return;
	}
	if( bWithAttrs ){
		Html5AddAttrs(p,pHead);
	}
	p->pHead = pHead;
	Html5Push(p,pHead);
	p->iMode = HTML5_M_IN_HEAD;
}
static void Html5OpenBody(html5_parser *p,int bWithAttrs)
{
	xmlNodePtr pBody;
	pBody = Html5NewElem(p,"body");
	if( pBody == 0 ){
		return;
	}
	if( bWithAttrs ){
		/*
		 * A body the SOURCE spelled clears the frameset-ok flag; one the
		 * parser minted because content needed somewhere to go does not, and
		 * that is the whole difference between a `<frameset>` after `<body>`
		 * being dropped and one after `<p>` replacing the tree.
		 */
		Html5AddAttrs(p,pBody);
		p->bFramesetOk = 0;
	}
	Html5Push(p,pBody);
	p->iMode = HTML5_M_IN_BODY;
}
/*
 * One token through the insertion modes.  A mode that cannot take the token
 * mints what the spec says is missing and asks to be handed it again, which is
 * the `bAgain` answer.
 */
/*
 * Does this doctype put the document in quirks mode?  The identifiers are
 * compared ASCII case-insensitively, which is why the tables hold them folded
 * and this walks the source spelling through `Html5Lower` rather than folding
 * a copy.
 */
static int Html5LowerPrefix(const char *zStr,const char *zPfx)
{
	sxu32 i;
	for( i = 0 ; zPfx[i] != 0 ; ++i ){
		if( zStr[i] == 0 || Html5Lower((unsigned char)zStr[i])
		 != (unsigned char)zPfx[i] ){
			return 0;
		}
	}
	return 1;
}
static int Html5LowerSame(const char *zStr,const char *zWord)
{
	return Html5LowerPrefix(zStr,zWord) && zStr[SyStrlen(zWord)] == 0;
}
static int Html5DoctypeQuirks(html5_parser *p,const char *zName,
	const char *zPub,const char *zSys)
{
	int i;
	if( p->bForceQuirks || !Html5Eq(zName,"html") ){
		return 1;
	}
	if( p->bDocSys && Html5LowerSame(zSys,HTML5_QUIRKS_SYS) ){
		return 1;
	}
	for( i = 0 ; i < (int)SX_ARRAYSIZE(azHtml5QuirksPubEq) ; ++i ){
		if( Html5LowerSame(zPub,azHtml5QuirksPubEq[i]) ){
			return 1;
		}
	}
	for( i = 0 ; i < (int)SX_ARRAYSIZE(azHtml5QuirksPubPfx) ; ++i ){
		if( Html5LowerPrefix(zPub,azHtml5QuirksPubPfx[i]) ){
			return 1;
		}
	}
	if( !p->bDocSys ){
		for( i = 0 ; i < (int)SX_ARRAYSIZE(azHtml5QuirksPubNoSys) ; ++i ){
			if( Html5LowerPrefix(zPub,azHtml5QuirksPubNoSys[i]) ){
				return 1;
			}
		}
	}else{
		for( i = 0 ; i < (int)SX_ARRAYSIZE(azHtml5QuirksPubNoSys) ; ++i ){
			if( Html5LowerPrefix(zPub,azHtml5QuirksPubNoSys[i]) ){
				return 2;
			}
		}
	}
	/* the spec's limited-quirks prefixes, with or without a system identifier */
	if( Html5LowerPrefix(zPub,"-//w3c//dtd xhtml 1.0 frameset//")
	 || Html5LowerPrefix(zPub,"-//w3c//dtd xhtml 1.0 transitional//") ){
		return 2;
	}
	return 0;
}
/*
 * The fragment context's own insertion mode, for the contexts this parser
 * otherwise reads off the stack. The spec runs `in table`, `in table body`,
 * `in row`, `in column group` or `in select` for such a context with the ROOT
 * as the current node, and stays in it until something it inserts switches
 * the mode -- a cell, a caption or a template (a select inside, for the
 * select). Answers the context's name while that holds, or 0.
 */
static const char * Html5FloorMode(html5_parser *p)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	int n = (int)SySetUsed(&p->sOpen);
	const char *zFloor;
	if( p->pFloor == 0 || Html5NsKind(p->pFloor) != HTML5_NSK_HTML ){
		return 0;
	}
	zFloor = (const char *)p->pFloor->name;
	while( n-- > 0 ){
		const char *zOpen = (const char *)apStack[n]->name;
		if( apStack[n] == p->pFloor ){
			return zFloor;
		}
		if( Html5Eq(zOpen,"td") || Html5Eq(zOpen,"th") || Html5Eq(zOpen,"caption")
		 || Html5Eq(zOpen,"template") || Html5Eq(zOpen,"table")
		 || Html5Eq(zOpen,"select") ){
			return 0;
		}
	}
	return 0;
}
/*
 * The tokens a fragment context's mode drops where the ordinary rules here
 * would act: what the spec ignores because the element it would close or
 * clear back to is the CONTEXT, which is not on its stack. Answers 1 when the
 * token is consumed. A column group keeps whitespace, comments, `<col>` and
 * templates alone -- everything else meets "the current node is not a
 * colgroup" -- and php keeps of a text token only the whitespace it STARTS
 * with (`" lead "` leaves one space, `"a b"` nothing). A select drops an
 * `<input>` -- Html5SelectImplied's, with a `<select>`.
 */
static int Html5FloorFilter(html5_parser *p,const char *zName)
{
	const char *zFloor = Html5FloorMode(p);
	if( zFloor == 0 ){
		return 0;
	}
	if( Html5Eq(zFloor,"colgroup") && Html5Top(p) == p->pFloor ){
		if( p->iTok == HTML5_TOK_TEXT ){
			const char *z = (const char *)SyBlobData(&p->sBuf);
			sxu32 j = 0,n = SyBlobLength(&p->sBuf);
			while( j < n && Html5IsSpace((unsigned char)z[j]) ){
				j++;
			}
			p->sBuf.nByte = j;
			return j == 0;
		}
		if( p->iTok == HTML5_TOK_COMMENT || p->iTok == HTML5_TOK_DOCTYPE ){
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"col") ){
			Html5InsertStart(p);      /* void: inserted, never pushed */
			return 1;
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"template") ){
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && Html5Eq(zName,"template") ){
			return 0;
		}
		return 1;
	}
	if( p->iTok != HTML5_TOK_START || !Html5FloorIsTable(zFloor) ){
		return 0;
	}
	if( Html5Eq(zName,"table") ){
		return 1;
	}
	if( Html5Eq(zFloor,"table") ){
		return 0;
	}
	/* A row group's mode and a row's ignore what would close the group (or
	 * the row) they are; a row also ignores another row. */
	if( Html5Eq(zName,"caption") || Html5Eq(zName,"col") || Html5Eq(zName,"colgroup")
	 || Html5Eq(zName,"tbody") || Html5Eq(zName,"thead") || Html5Eq(zName,"tfoot") ){
		return 1;
	}
	return Html5Eq(zName,"tr") && Html5Eq(zFloor,"tr");
}
/*
 * A doctype past the initial mode is ignored everywhere, and lexbor names the
 * mode it was ignored in: the table modes by the open table section, foreign
 * content by itself, and its own shorthand elsewhere -- select, caption,
 * colgroup, template and both after-after modes all answer `in body`.
 */
static void Html5DoctypeMisplaced(html5_parser *p)
{
	const char *zName;
	if( Html5UseForeign(p) ){
		zName = "doctype-token-foreign-content-mode";
	}else if( Html5InTableCtx(p) ){
		zName = "doctype-token-in-table-mode";
	}else{
		switch( p->iMode ){
		case HTML5_M_BEFORE_HTML:    zName = "doctype-token-in-before-html-mode"; break;
		case HTML5_M_BEFORE_HEAD:    zName = "doctype-token-in-before-head-mode"; break;
		case HTML5_M_IN_HEAD:        zName = "doctype-token-in-head-mode"; break;
		case HTML5_M_IN_HEAD_NOSCRIPT: zName = "doctype-token-in-head-noscript-mode"; break;
		case HTML5_M_AFTER_HEAD:     zName = "doctype-token-after-head-mode"; break;
		case HTML5_M_AFTER_BODY:     zName = "doctype-token-after-body-mode"; break;
		case HTML5_M_IN_FRAMESET:    zName = "doctype-token-in-frameset-mode"; break;
		case HTML5_M_AFTER_FRAMESET: zName = "doctype-token-after-frameset-mode"; break;
		case HTML5_M_TMPL_COLGROUP:  zName = "missing-element-in-open-elements-stack"; break;
		default:                     zName = "doctype-token-in-body-mode"; break;
		}
	}
	Html5Err(p,"tree",zName,p->iTokLine,p->iTokCol,p->iTokCol2);
}
/*
 * A tag the two modes past a frameset refuse. lexbor answers a `</noframes>`
 * with none open from the head's rules, under the head's name.
 */
static void Html5FramesetPastErr(html5_parser *p,const char *zName)
{
	if( p->iTok == HTML5_TOK_END && Html5Eq(zName,"noframes") ){
		Html5TagErr(p,"unexpected-closed-token-in-head-mode");
	}else if( p->iTok == HTML5_TOK_START || p->iTok == HTML5_TOK_END ){
		Html5TagErr(p,"unexpected-token");
	}
}
/* h1 to h6 */
static int Html5IsHeading(const char *z)
{
	return z && (z[0] == 'h' || z[0] == 'H') && z[1] >= '1' && z[1] <= '6' && z[2] == 0;
}
/*
 * Is an element of this name (any heading, for a heading) in scope?
 * bList adds `ol`/`ul` to the scope's stops (list item scope), bButton adds
 * `button` (button scope).
 */
static int Html5ScopeHas(html5_parser *p,const char *zName,int bList,int bButton)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	int n = (int)SySetUsed(&p->sOpen);
	int bHead = Html5IsHeading(zName);
	while( n-- > 0 ){
		const char *zOpen = (const char *)apStack[n]->name;
		if( apStack[n] == p->pFloor ){
			return 0;
		}
		if( bHead ? Html5IsHeading(zOpen) : Html5Eq(zOpen,zName) ){
			return 1;
		}
		/* (lexbor's heading scope knows no foreign bound) */
		if( (Html5NsKind(apStack[n]) == HTML5_NSK_HTML && HTML5_IN(azHtml5Scope,zOpen))
		 || (!bHead && Html5ForeignScopeEl(apStack[n]))
		 || (bList && (Html5Eq(zOpen,"ol") || Html5Eq(zOpen,"ul")))
		 || (bButton && Html5Eq(zOpen,"button")) ){
			return 0;
		}
	}
	return 0;
}
/* Where the current node will be once the implied end tags are generated
 * (all of them but zExcept's): a stack index, or -1. */
static int Html5ImpliedTop(html5_parser *p,const char *zExcept)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	int i = (int)SySetUsed(&p->sOpen) - 1;
	while( i >= 0 && apStack[i] != p->pFloor
	 && HTML5_IN(azHtml5ImpliedEnd,(const char *)apStack[i]->name)
	 && !(zExcept && Html5Eq((const char *)apStack[i]->name,zExcept)) ){
		i--;
	}
	return i;
}
/*
 * The body's parse errors for an end tag, asked before the tree moves: an
 * element the tag names that is not in its scope -- or, for any other end
 * tag, a special element met first -- is unexpected-closed-token; one that is
 * there but would not be the current node once the implied end tags are
 * generated is unexpected-element-in-open-elements-stack. A table, a template
 * or a select open answers by rules of its own, and a formatting name is the
 * adoption agency's.
 */
static void Html5BodyEndErr(html5_parser *p,const char *zName)
{
	xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
	int n = (int)SySetUsed(&p->sOpen),i,bIn;
	const char *zExcept = 0;
	static const char * const azTableEnd[] = {
		"caption","col","colgroup","table","tbody","td","tfoot","th","thead","tr"
	};
	if( HTML5_IN(azHtml5Fmt,zName) ){
		return;
	}
	if( HTML5_IN(azTableEnd,zName) && Html5TableOpen(p) ){
		return;   /* the table's own end tags: its modes answer for them */
	}
	if( Html5Eq(zName,"form") ){
		if( Html5OpenDepth(p,"template") >= 0 ){
			/* with a template open the form pointer is never set: `</form>`
			 * asks for a form ELEMENT in scope instead */
			if( !Html5ScopeHas(p,"form",FALSE,FALSE) ){
				Html5TagErr(p,"unexpected-closed-token");
			}else if( (i = Html5ImpliedTop(p,0)) < 0
			 || !Html5Eq((const char *)apStack[i]->name,"form") ){
				Html5TagErr(p,"unexpected-element-in-open-elements-stack");
			}
			return;
		}
		if( p->pForm == 0 || !Html5InScope(p,p->pForm) ){
			Html5TagErr(p,"unexpected-closed-token");
		}else if( (i = Html5ImpliedTop(p,0)) < 0 || apStack[i] != p->pForm ){
			Html5TagErr(p,"unexpected-element-in-open-elements-stack");
		}
		return;
	}
	if( Html5Eq(zName,"p") ){
		bIn = Html5ScopeHas(p,zName,FALSE,TRUE);
		zExcept = zName;
	}else if( Html5Eq(zName,"li") ){
		bIn = Html5ScopeHas(p,zName,TRUE,FALSE);
		zExcept = zName;
	}else if( Html5Eq(zName,"dd") || Html5Eq(zName,"dt") ){
		bIn = Html5ScopeHas(p,zName,FALSE,FALSE);
		zExcept = zName;
	}else if( Html5IsHeading(zName) || HTML5_IN(azHtml5BlockEnd,zName)
	 || Html5Eq(zName,"applet") || Html5Eq(zName,"marquee") || Html5Eq(zName,"object") ){
		bIn = Html5ScopeHas(p,zName,FALSE,FALSE);
	}else{
		/* any other end tag: the walk out from the current node */
		for( i = n - 1 ; i >= 0 && apStack[i] != p->pFloor ; --i ){
			const char *zOpen = (const char *)apStack[i]->name;
			if( Html5Eq(zOpen,zName) ){
				if( Html5ImpliedTop(p,zName) != i ){
					Html5TagErr(p,"unexpected-element-in-open-elements-stack");
				}
				return;
			}
			if( (Html5NsKind(apStack[i]) == HTML5_NSK_HTML && HTML5_IN(azHtml5Special,zOpen))
			 || Html5ForeignScopeEl(apStack[i]) ){
				Html5TagErr(p,"unexpected-closed-token");
				return;
			}
		}
		return;
	}
	if( !bIn ){
		Html5TagErr(p,"unexpected-closed-token");
		return;
	}
	i = Html5ImpliedTop(p,zExcept);
	if( i < 0 || !Html5Eq((const char *)apStack[i]->name,zName) ){
		Html5TagErr(p,"unexpected-element-in-open-elements-stack");
	}
}
static int Html5Dispatch(html5_parser *p)
{
	const char *zName = Html5TokName(p);
	/*
	 * The spec's `text` insertion mode: a `<title>` or a `<script>` armed the
	 * tokenizer, so what came back is that element's content and goes into it
	 * whatever mode the tree is otherwise in.  Without this the text walks the
	 * modes, pops the element that asked for it and lands in the body.
	 */
	if( p->bTextTok ){
		xmlNodePtr pTextTop = Html5Top(p);
		if( SyBlobLength(&p->sBuf) > 0 && pTextTop && Html5NsKind(pTextTop) == HTML5_NSK_HTML
		 && (Html5Eq((const char *)pTextTop->name,"textarea")
		     || Html5Eq((const char *)pTextTop->name,"plaintext")) ){
			/* lexbor runs a textarea's and a plaintext's text through the
			 * body's character rule: the formatting reopens inside them */
			Html5Reconstruct(p);
		}
		Html5InsertText(p);
		return 0;
	}
	/*
	 * ...and the end tag the tokenizer stops that text at closes the element
	 * in every mode, the spec's `text` mode being one no other mode answers
	 * for: a template's content mode dropped it, so a `<title>` first in a
	 * template took in everything after it.
	 */
	if( p->pTextEl ){
		xmlNodePtr pEl = p->pTextEl;
		p->pTextEl = 0;
		if( p->iTok == HTML5_TOK_END && Html5Top(p) == pEl ){
			Html5Pop(p);
			return 0;
		}
	}
	/*
	 * Foreign content is decided before the insertion mode, not inside it: the
	 * mode is still `in body` all the way through an `<svg>` subtree, and it is
	 * the current node's NAMESPACE that says which set of rules this token
	 * meets.
	 */
	/*
	 * ...unless the foreign end-tag walk has just said so.  Reaching an HTML
	 * element on the way out of a foreign subtree hands THIS token to the
	 * HTML rules without popping anything, so the namespace question has to
	 * be skipped for one dispatch -- asking it again would send the token
	 * straight back to the walk it just came out of, which is what used to
	 * spin the reprocess guard and drop the token.
	 */
	if( p->bHtmlRules ){
		p->bHtmlRules = 0;
	}else if( Html5UseForeign(p) ){
		return Html5ForeignDispatch(p);
	}
	if( p->iMode == HTML5_M_INITIAL && p->iTok == HTML5_TOK_TEXT && !p->bTextTok
	 && !Html5TextIsIgnSpace(p) ){
		/* ahead of the NUL rule: a run of NULs alone still leaves this mode */
		Html5RunErr(p,"unexpected-token-in-initial-mode",TRUE);
		p->iMode = HTML5_M_BEFORE_HTML;
	}
	if( !Html5NulDefers(p) ){
		if( p->iMode == HTML5_M_IN_BODY && Html5NulOnly(p) ){
			/* An open `<colgroup>` keeps no NUL: it ends first, and the drop
			 * -- with its error -- is the table's. */
			Html5ColgroupImplied(p,0);
		}
		if( Html5NulText(p,FALSE) ){
			return 0;
		}
	}
	if( p->pFloor && Html5FloorFilter(p,zName) ){
		return 0;
	}
	switch( p->iMode ){
	case HTML5_M_INITIAL:
		if( p->iTok == HTML5_TOK_DOCTYPE ){
			const char *zPub = (const char *)SyBlobData(&p->sPubId);
			const char *zSys = (const char *)SyBlobData(&p->sSysId);
			/*
			 * php keeps both identifiers on the node, and an empty NAME stays
			 * empty there rather than becoming `html`: `<!DOCTYPE>` answers
			 * `$doctype->name === ''` and serializes as `<!DOCTYPE >`.
			 */
			/* lexbor reads an empty identifier as a missing one, and compares
			 * the legacy-compat system identifier case-sensitively */
			if( !p->bDocEof && (!Html5Eq(zName,"html") || zPub[0]
			 || (zSys[0] && !Html5Eq(zSys,"about:legacy-compat"))) ){
				Html5Err(p,"tree","bad-doctype-token-in-initial-mode",
					p->iTokLine,p->iTokCol,p->iTokCol2);
			}
			{
				/*
				 * php's document holds its doctype FIRST, before any comment
				 * the source wrote ahead of it: libxml files an HTML
				 * document's DTD in front of its children, and this tree
				 * keeps the order the source gave.
				 */
				xmlNodePtr pDtd = (xmlNodePtr)xmlCreateIntSubset(p->pDoc,(const xmlChar *)zName,
					zPub[0] ? (const xmlChar *)zPub : 0,
					p->bDocSys ? (const xmlChar *)zSys : 0);
				xmlNodePtr pFirst = p->pDoc->children;
				if( pDtd && pFirst && pFirst != pDtd ){
					if( pDtd->prev ){
						pDtd->prev->next = pDtd->next;
					}
					if( pDtd->next ){
						pDtd->next->prev = pDtd->prev;
					}
					if( p->pDoc->last == pDtd ){
						p->pDoc->last = pDtd->prev;
					}
					pDtd->prev = 0;
					pDtd->next = pFirst;
					pFirst->prev = pDtd;
					p->pDoc->children = pDtd;
				}
			}
			p->bQuirks = Html5DoctypeQuirks(p,zName,zPub,zSys);
			p->iMode = HTML5_M_BEFORE_HTML;
			return 0;
		}
		if( p->iTok == HTML5_TOK_COMMENT ){
			Html5InsertComment(p,(xmlNodePtr)p->pDoc);
			return 0;
		}
		if( p->iTok == HTML5_TOK_TEXT && Html5TextIsIgnSpace(p) ){
			p->nRunWs += SyBlobLength(&p->sBuf);
			return 0;
		}
		/*
		 * A document that states no doctype is a parse error at the first
		 * token that is not one; text has left this mode already, above.
		 */
		if( p->iTok == HTML5_TOK_START || p->iTok == HTML5_TOK_END ){
			Html5Err(p,"tree","unexpected-token-in-initial-mode",
				p->iTokLine,p->iTokCol,p->iTokCol2);
		}
		p->iMode = HTML5_M_BEFORE_HTML;
		return 1;
	case HTML5_M_BEFORE_HTML:
		if( p->iTok == HTML5_TOK_DOCTYPE ){
			return 0;
		}
		if( p->iTok == HTML5_TOK_COMMENT ){
			Html5InsertComment(p,(xmlNodePtr)p->pDoc);
			return 0;
		}
		if( p->iTok == HTML5_TOK_TEXT ){
			if( Html5TextIsIgnSpace(p) ){
				return 0;
			}
			Html5TrimLeadingSpace(p);
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"html") ){
			p->bExplHtml = 1;
			Html5OpenHtml(p,TRUE);
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && !Html5Eq(zName,"head")
		 && !Html5Eq(zName,"body") && !Html5Eq(zName,"html")
		 && !Html5Eq(zName,"br") ){
			Html5Err(p,"tree","unexpected-closed-token-in-before-html-mode",
				p->iTokLine,p->iTokCol,p->iTokCol2);
			return 0;
		}
		Html5OpenHtml(p,FALSE);
		return 1;
	case HTML5_M_BEFORE_HEAD:
		if( p->iTok == HTML5_TOK_DOCTYPE ){
			return 0;
		}
		if( p->iTok == HTML5_TOK_COMMENT ){
			Html5InsertComment(p,Html5Target(p));
			return 0;
		}
		if( p->iTok == HTML5_TOK_TEXT ){
			if( Html5TextIsIgnSpace(p) ){
				return 0;
			}
			Html5TrimLeadingSpace(p);
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"head") ){
			p->bExplHead = 1;
			Html5OpenHead(p,TRUE);
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"html") ){
			Html5RootStart(p,FALSE);
			return 0;
		}
		/*
		 * The same four names `before html` lets through, dropped here for
		 * the same reason and under php's own spelling of the diagnostic --
		 * which is not the one the neighbouring modes use.  Nothing depended
		 * on this screen while a dropped end tag did nothing anyway; a
		 * `</p>` now MINTS an element one mode further on, so the tag has to
		 * stop being handed onward.
		 */
		if( p->iTok == HTML5_TOK_END && !Html5Eq(zName,"head")
		 && !Html5Eq(zName,"body") && !Html5Eq(zName,"html")
		 && !Html5Eq(zName,"br") ){
			Html5Err(p,"tree","unexpected-closed_token-in-before-head-mode",
				p->iTokLine,p->iTokCol,p->iTokCol2);
			return 0;
		}
		Html5OpenHead(p,FALSE);
		return 1;
	case HTML5_M_IN_HEAD:
		if( p->iTok == HTML5_TOK_DOCTYPE ){
			return 0;
		}
		if( p->iTok == HTML5_TOK_COMMENT ){
			Html5InsertComment(p,Html5Target(p));
			return 0;
		}
		if( p->iTok == HTML5_TOK_TEXT ){
			if( Html5TextIsIgnSpace(p) ){
				Html5InsertText(p);
				return 0;
			}
			Html5SplitLeadingSpace(p);
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"html") ){
			Html5RootStart(p,FALSE);
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"template") ){
			Html5TemplateStart(p);
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && Html5Eq(zName,"template") ){
			Html5TemplateEnd(p);
			return 0;
		}
		/*
		 * With scripting disabled a head `<noscript>` holds MARKUP, so it
		 * gets a mode of its own rather than the RAWTEXT arming: the head
		 * elements it accepts stay inside it and everything else closes it.
		 */
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"noscript") ){
			Html5InsertStart(p);
			p->iMode = HTML5_M_IN_HEAD_NOSCRIPT;
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && HTML5_IN(azHtml5Head,zName) ){
			Html5InsertStart(p);
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && Html5Eq(zName,"head") ){
			Html5Pop(p);
			p->iMode = HTML5_M_AFTER_HEAD;
			return 0;
		}
		/* `</title>` closes the title, not the head that holds it. */
		if( p->iTok == HTML5_TOK_END && !Html5Eq(zName,"html")
		 && Html5OpenDepth(p,zName) >= 0
		 && (p->pHead == 0 || Html5Top(p) != p->pHead) ){
			Html5EndTag(p,zName);
			return 0;
		}
		/*
		 * A second `<head>`, and every end tag but `</body>`, `</html>` and
		 * `</br>`, are dropped where they stand -- the head stays open for
		 * what follows -- under lexbor's names for this mode.
		 */
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"head") ){
			Html5TagErr(p,"head-token-in-head-mode");
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && !Html5Eq(zName,"body")
		 && !Html5Eq(zName,"html") && !Html5Eq(zName,"br") ){
			Html5TagErr(p,"unexpected-closed-token-in-head-mode");
			return 0;
		}
		Html5Pop(p);
		p->iMode = HTML5_M_AFTER_HEAD;
		return 1;
	case HTML5_M_IN_HEAD_NOSCRIPT:
		if( p->iTok == HTML5_TOK_DOCTYPE ){
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && Html5Eq(zName,"noscript") ){
			Html5Pop(p);
			p->iMode = HTML5_M_IN_HEAD;
			return 0;
		}
		if( p->iTok == HTML5_TOK_COMMENT ){
			Html5InsertComment(p,Html5Target(p));
			return 0;
		}
		if( p->iTok == HTML5_TOK_TEXT ){
			if( Html5TextIsIgnSpace(p) ){
				p->nRunWs += SyBlobLength(&p->sBuf);
				Html5InsertText(p);
				return 0;
			}
			Html5RunErr(p,"unexpected-token",TRUE);
			Html5SplitLeadingSpace(p);
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"html") ){
			Html5RootStart(p,FALSE);
			return 0;
		}
		if( p->iTok == HTML5_TOK_START
		 && HTML5_IN(azHtml5HeadNoscript,zName) ){
			Html5InsertStart(p);
			return 0;
		}
		/*
		 * `</style>` closes the style this mode opened, not the noscript
		 * holding it -- the same reading `in head` gives its own end tags,
		 * and without it the close walked out of the head and minted a
		 * second `<body>` inside it.
		 */
		if( p->iTok == HTML5_TOK_END && !Html5Eq(zName,"html")
		 && Html5OpenDepth(p,zName) >= 0 && Html5Top(p)
		 && !Html5Eq((const char *)Html5Top(p)->name,"noscript") ){
			Html5EndTag(p,zName);
			return 0;
		}
		/*
		 * A `<head>`, a nested `<noscript>` and every end tag but `</br>` are
		 * what this mode DROPS, each a parse error; everything else -- a
		 * `<title>`, a `</br>`, any content at all -- is one too, and closes
		 * the noscript to be re-run one mode out.
		 */
		if( p->iTok == HTML5_TOK_START || p->iTok == HTML5_TOK_END ){
			Html5Err(p,"tree","unexpected-token",p->iTokLine,p->iTokCol,p->iTokCol2);
		}
		if( (p->iTok == HTML5_TOK_START
		  && (Html5Eq(zName,"head") || Html5Eq(zName,"noscript")))
		 || (p->iTok == HTML5_TOK_END && !Html5Eq(zName,"br")) ){
			return 0;
		}
		Html5Pop(p);
		p->iMode = HTML5_M_IN_HEAD;
		return 1;
	case HTML5_M_AFTER_HEAD:
		if( p->iTok == HTML5_TOK_DOCTYPE ){
			return 0;
		}
		if( p->iTok == HTML5_TOK_COMMENT ){
			Html5InsertComment(p,Html5Target(p));
			return 0;
		}
		if( p->iTok == HTML5_TOK_TEXT ){
			if( Html5TextIsIgnSpace(p) ){
				Html5InsertText(p);
				return 0;
			}
			Html5SplitLeadingSpace(p);
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"body") ){
			p->bExplBody = 1;
			Html5OpenBody(p,TRUE);
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"frameset") ){
			/* No body is minted at all: the frameset IS the document's. */
			Html5InsertStart(p);
			p->iMode = HTML5_M_IN_FRAMESET;
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"html") ){
			Html5RootStart(p,FALSE);
			return 0;
		}
		/*
		 * A head element spelled after the head was closed goes back INTO the
		 * head, which is the one place the tree's shape is not the source's
		 * order.
		 */
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"template") ){
			/* a head element like the rest below: it goes into the head,
			 * which then leaves the stack under the open template */
			Html5TagErr(p,"unexpected-token");
			if( p->pHead ){
				Html5Push(p,p->pHead);
				Html5TemplateStart(p);
				Html5SetRemoveAt(&p->sOpen,Html5StackIndex(p,p->pHead));
			}else{
				Html5TemplateStart(p);
			}
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && Html5Eq(zName,"template") ){
			Html5TemplateEnd(p);
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"head") ){
			Html5TagErr(p,"head-token-after-head-mode");
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && HTML5_IN(azHtml5Head,zName)
		 && p->pHead ){
			Html5TagErr(p,"unexpected-token");
			/*
			 * The head leaves the stack wherever it now sits: a `<title>`,
			 * `<style>`, `<script>` or `<noframes>` stays open above it for
			 * its text, which the tokenizer hands it next, and its end tag
			 * (below) closes it.
			 */
			Html5Push(p,p->pHead);
			Html5InsertStart(p);
			Html5SetRemoveAt(&p->sOpen,Html5StackIndex(p,p->pHead));
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && Html5Top(p) && Html5Top(p) != p->pHtml
		 && Html5Eq((const char *)Html5Top(p)->name,zName) ){
			Html5Pop(p);
			return 0;
		}
		/*
		 * The end tags `before head` drops, minus one: the head is closed
		 * already, so `</head>` is dropped with the rest and only `</body>`,
		 * `</html>` and `</br>` are handed onward.  php spells this
		 * diagnostic without naming the mode.  Nothing depended on the
		 * screen while a dropped end tag did nothing anyway; a `</p>` now
		 * MINTS an element in `in body`, so the tag has to stop here.
		 */
		if( p->iTok == HTML5_TOK_END && !Html5Eq(zName,"body")
		 && !Html5Eq(zName,"html") && !Html5Eq(zName,"br")
		 ){
			Html5Err(p,"tree","unexpected-closed-token",
				p->iTokLine,p->iTokCol,p->iTokCol2);
			return 0;
		}
		Html5OpenBody(p,FALSE);
		return 1;
	case HTML5_M_IN_TEMPLATE:
		/*
		 * The content of a template is everything the body would take, so the
		 * spec's rule for anything that is not a head element is to hand the
		 * mode over to `in body` and reprocess there; `</template>` is then
		 * reached from `in body` rather than from here.  The head elements
		 * keep `in head`'s treatment, which is what arms `<title>` and
		 * `<script>` for their raw text.
		 */
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"template") ){
			Html5TemplateStart(p);
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && Html5Eq(zName,"template") ){
			Html5TemplateEnd(p);
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && HTML5_IN(azHtml5Head,zName) ){
			Html5InsertStart(p);
			return 0;
		}
		if( p->iTok == HTML5_TOK_DOCTYPE ){
			return 0;
		}
		/*
		 * An end tag is where the handover stops: everything but
		 * `</template>` is DROPPED here rather than re-run `in body`.  Only
		 * an end tag written before the template holds an ELEMENT can reach
		 * this mode -- a start tag latches the mode to `in body` and that is
		 * where the closes of what it opened are read.
		 */
		if( p->iTok == HTML5_TOK_END ){
			Html5TagErr(p,"unexpected-closed-token");
			return 0;
		}
		/* Text and comments borrow the `in body` rules WITHOUT taking the
		 * mode: `<template>y</p>` is still in this mode at the `</p>`, which
		 * is dropped here, where latching the mode on the text minted a `<p>`
		 * for it. Only a start tag hands the mode over. */
		if( p->iTok == HTML5_TOK_TEXT || p->iTok == HTML5_TOK_COMMENT ){
			break;
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"col") ){
			p->iMode = HTML5_M_TMPL_COLGROUP;
			return 1;
		}
		/*
		 * A table tag first makes the template's content a table's, and the
		 * table modes its own; anything else makes it a body's, where table
		 * tags are dropped like anywhere else outside a table.
		 */
		if( p->iTok == HTML5_TOK_START && SySetUsed(&p->sTmpl) > 0
		 && HTML5_IN(azHtml5NoTable,zName) ){
			((int *)SySetBasePtr(&p->sTmpl))[SySetUsed(&p->sTmpl) - 1] |=
				Html5Eq(zName,"tr") ? HTML5_TMPL_TBODY
				: (Html5Eq(zName,"td") || Html5Eq(zName,"th")) ? HTML5_TMPL_ROW
				: HTML5_TMPL_TABLE;
		}
		p->iMode = HTML5_M_IN_BODY;
		return 1;
	case HTML5_M_TMPL_COLGROUP:
		/*
		 * Columns, whitespace, comments and nested templates are all such a
		 * template keeps. Anything else is what `in column group` drops when
		 * the current node is not a colgroup, under lexbor's name for it;
		 * text keeps its leading whitespace and loses the rest.
		 */
		if( p->iTok == HTML5_TOK_TEXT ){
			if( Html5TextIsIgnSpace(p) ){
				p->nRunWs += SyBlobLength(&p->sBuf);
				Html5InsertText(p);
				return 0;
			}
			Html5RunErr(p,"missing-element-in-open-elements-stack",TRUE);
			Html5SplitLeadingSpace(p);
			return 0;
		}
		if( p->iTok == HTML5_TOK_COMMENT ){
			Html5InsertComment(p,Html5Target(p));
			return 0;
		}
		if( p->iTok == HTML5_TOK_DOCTYPE ){
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"html") ){
			Html5RootStart(p,FALSE);
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"col") ){
			Html5InsertStart(p);
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"template") ){
			Html5TemplateStart(p);
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && Html5Eq(zName,"template") ){
			Html5TemplateEnd(p);
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && Html5Eq(zName,"col") ){
			Html5TagErr(p,"unexpected-closed-token");
			return 0;
		}
		Html5TagErr(p,"missing-element-in-open-elements-stack");
		return 0;
	case HTML5_M_AFTER_BODY:
		if( p->iTok == HTML5_TOK_COMMENT ){
			Html5InsertComment(p,p->pHtml ? p->pHtml : (xmlNodePtr)p->pDoc);
			return 0;
		}
		if( p->iTok == HTML5_TOK_DOCTYPE ){
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && Html5Eq(zName,"html") ){
			p->iMode = HTML5_M_AFTER_AFTER_BODY;
			return 0;
		}
		/*
		 * Whitespace here is the BODY's, not the document's.  It is handed
		 * to the `in body` rules without latching the mode -- falling out of
		 * this switch is how a mode borrows another's rules without becoming
		 * it -- so a comment written after it is still the html element's,
		 * and a run reaching an open `<table>` is still the table's.
		 */
		if( p->iTok == HTML5_TOK_TEXT && Html5TextIsSpace(p) ){
			break;
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"html") ){
			break;     /* the body's rules, and the mode stays this one */
		}
		if( p->iTok == HTML5_TOK_TEXT ){
			Html5RunErr(p,"unexpected-token",FALSE);
		}else if( p->iTok == HTML5_TOK_END
		 || (p->iTok == HTML5_TOK_START && !Html5Eq(zName,"html")) ){
			Html5TagErr(p,"unexpected-token");
		}
		p->iMode = HTML5_M_IN_BODY;
		return 1;
	case HTML5_M_AFTER_AFTER_BODY:
		/* Past `</html>`: a comment is the document's, beside the root. */
		if( p->iTok == HTML5_TOK_COMMENT ){
			Html5InsertComment(p,(xmlNodePtr)p->pDoc);
			return 0;
		}
		if( p->iTok == HTML5_TOK_DOCTYPE ){
			return 0;
		}
		if( p->iTok == HTML5_TOK_TEXT && Html5TextIsSpace(p) ){
			break;
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"html") ){
			break;     /* the body's rules, and the mode stays this one */
		}
		if( p->iTok == HTML5_TOK_TEXT ){
			Html5RunErr(p,"unexpected-token",FALSE);
		}else if( (p->iTok == HTML5_TOK_END && !Html5Eq(zName,"html"))
		 || (p->iTok == HTML5_TOK_START && !Html5Eq(zName,"html")) ){
			/* lexbor lets a second `</html>` through without one */
			Html5TagErr(p,"unexpected-token");
		}
		p->iMode = HTML5_M_IN_BODY;
		return 1;
	case HTML5_M_IN_FRAMESET:
		if( p->iTok == HTML5_TOK_TEXT ){
			if( !Html5TextIsSpace(p) ){
				Html5RunErr(p,"unexpected-token",FALSE);
			}
			Html5InsertSpaceOnly(p);
			return 0;
		}
		if( p->iTok == HTML5_TOK_COMMENT ){
			Html5InsertComment(p,Html5Target(p));
			return 0;
		}
		if( p->iTok == HTML5_TOK_START ){
			if( Html5Eq(zName,"frameset") || Html5Eq(zName,"frame")
			 || Html5Eq(zName,"noframes") ){
				/*
				 * `<frame>` is void, so `Html5InsertStart` inserts it without
				 * pushing it, and `<noframes>` is raw text the same way it is
				 * in the head.
				 */
				Html5InsertStart(p);
				return 0;
			}
			if( Html5Eq(zName,"html") ){
				Html5RootStart(p,FALSE);
				return 0;
			}
			Html5TagErr(p,"unexpected-token");
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && Html5Eq(zName,"noframes") ){
			/* The one element besides a frameset these modes leave open. */
			if( Html5Top(p) && Html5Eq((const char *)Html5Top(p)->name,
					"noframes") ){
				Html5Pop(p);
			}else{
				Html5TagErr(p,"unexpected-token");
			}
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && Html5Eq(zName,"frameset") ){
			/*
			 * The root `<html>` is never popped by an end tag, so a stray
			 * `</frameset>` past the outermost one is ignored; closing the
			 * outermost is what leaves the mode.
			 */
			if( Html5Top(p) == p->pHtml ){
				Html5TagErr(p,"unexpected-token");
				return 0;
			}
			Html5Pop(p);
			if( Html5Top(p) == 0
			 || !Html5Eq((const char *)Html5Top(p)->name,"frameset") ){
				p->iMode = HTML5_M_AFTER_FRAMESET;
			}
			return 0;
		}
		if( p->iTok == HTML5_TOK_END ){
			Html5TagErr(p,"unexpected-token");
		}
		return 0;
	case HTML5_M_AFTER_FRAMESET:
		if( p->iTok == HTML5_TOK_TEXT ){
			if( !Html5TextIsSpace(p) ){
				Html5RunErr(p,"unexpected-token",FALSE);
			}
			Html5InsertSpaceOnly(p);
			return 0;
		}
		if( p->iTok == HTML5_TOK_COMMENT ){
			Html5InsertComment(p,Html5Target(p));
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"noframes") ){
			Html5InsertStart(p);
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"html") ){
			Html5RootStart(p,FALSE);
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && Html5Eq(zName,"noframes")
		 && Html5Top(p)
		 && Html5Eq((const char *)Html5Top(p)->name,"noframes") ){
			Html5Pop(p);
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && Html5Eq(zName,"html") ){
			p->iMode = HTML5_M_AFTER_AFTER_FRAMESET;
			return 0;
		}
		Html5FramesetPastErr(p,zName);
		return 0;
	case HTML5_M_AFTER_AFTER_FRAMESET:
		/* Past `</html>`: a comment is the document's, beside the root. */
		if( p->iTok == HTML5_TOK_COMMENT ){
			Html5InsertComment(p,(xmlNodePtr)p->pDoc);
			return 0;
		}
		if( p->iTok == HTML5_TOK_TEXT && !Html5TextIsSpace(p) ){
			Html5RunErr(p,"unexpected-token",FALSE);
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"noframes") ){
			Html5InsertStart(p);
			return 0;
		}
		if( p->iTok == HTML5_TOK_START && Html5Eq(zName,"html") ){
			Html5RootStart(p,FALSE);
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && Html5Eq(zName,"noframes")
		 && Html5Top(p)
		 && Html5Eq((const char *)Html5Top(p)->name,"noframes") ){
			Html5Pop(p);
			return 0;
		}
		if( p->iTok == HTML5_TOK_END && Html5Eq(zName,"html") ){
			Html5TagErr(p,"no-body-element-in-scope");
			return 0;
		}
		Html5FramesetPastErr(p,zName);
		return 0;
	default:
		break;
	}
	/*
	 * `in body`, and every table mode with it.  Fostering is armed per token
	 * by the two cases that can be misplaced and is off for everything else,
	 * including the implied row groups and rows the table modes mint.
	 */
	p->bFoster = 0;
	switch( p->iTok ){
	case HTML5_TOK_TEXT:
		/*
		 * A run that is nothing but whitespace stays inside the table; one
		 * with any other byte in it leaves WHOLE, spaces and all.  The
		 * reconstruction runs under the same arming, so a formatting element
		 * reopened to hold the run is fostered with it.
		 */
		p->bFoster = !Html5TextIsSpace(p);
		if( p->bFoster ){
			/* Any byte that is not whitespace is content a frameset
			 * would have to throw away, so it may no longer replace it. */
			p->bFramesetOk = 0;
			if( Html5Top(p) && Html5NsKind(Html5Top(p)) == HTML5_NSK_HTML
			 && Html5Eq((const char *)Html5Top(p)->name,"colgroup") ){
				/* `in column group` keeps the whitespace the run STARTS with;
				 * the rest closes the group and is the table's */
				Html5SplitLeadingSpace(p);
			}
			Html5ColgroupImplied(p,0);
			if( Html5InTableCtx(p) ){
				/* lexbor's `in table text`: the run is pending until the next
				 * token, which is where its error is reported */
				p->bTableTextErr = 1;
			}
		}else if( !Html5TextIsIgnSpace(p) ){
			/*
			 * A run a table keeps whole can still END an open `<colgroup>`:
			 * that mode asks the IGNORABLE-space question, so a form feed
			 * closes it where a space does not.  What was written before the
			 * form feed is still the colgroup's, so the run splits.
			 */
			Html5SplitLeadingSpace(p);
			Html5ColgroupImplied(p,0);
		}
		if( SyBlobLength(&p->sBuf) > 0 ){
			/* (an empty run -- an element's text cut off by the end of the
			 * input -- reopens nothing) */
			Html5Reconstruct(p);
		}
		Html5InsertText(p);
		break;
	case HTML5_TOK_COMMENT:
		/* A comment is the one thing a table keeps wherever it is written. */
		Html5InsertComment(p,Html5Target(p));
		break;
	case HTML5_TOK_DOCTYPE:
		break;
	case HTML5_TOK_START: {
		xmlNodePtr pEl;
		if( Html5Eq(zName,"template") ){
			Html5TemplateStart(p);
			break;
		}
		{
			/* The two start-tag errors the table modes owe before they act:
			 * a `<table>` inside one, and a tag that closes the open cell
			 * while something else is still the current node. */
			static const char * const azCellCloses[] = {
				"caption","col","colgroup","tbody","td","tfoot","th","thead","tr"
			};
			xmlNodePtr pMode = Html5TableModeEl(p);
			const char *zMode = pMode ? (const char *)pMode->name : 0;
			if( zMode && Html5Eq(zName,"table")
			 && !Html5Eq(zMode,"td") && !Html5Eq(zMode,"th") && !Html5Eq(zMode,"caption") ){
				Html5TagErr(p,"unexpected-token");
			}else if( !zMode && Html5Eq(zName,"table") && Html5Top(p)
			 && Html5NsKind(Html5Top(p)) == HTML5_NSK_HTML
			 && Html5Eq((const char *)Html5Top(p)->name,"colgroup") && Html5TableToClose(p) ){
				/* an open column group closes, and the table under it meets
				 * the `<table>` */
				Html5TagErr(p,"unexpected-token");
			}else if( zMode && (Html5Eq(zMode,"td") || Html5Eq(zMode,"th")
			                     || Html5Eq(zMode,"caption"))
			 && HTML5_IN(azCellCloses,zName) ){
				int iTop = Html5ImpliedTop(p,0);
				if( iTop < 0 || ((xmlNodePtr *)SySetBasePtr(&p->sOpen))[iTop] != pMode ){
					Html5TagErr(p,Html5Eq(zMode,"caption")
						? "unexpected-element-in-open-elements-stack"
						: "missing-element-in-open-elements-stack");
				}
			}
		}
		if( Html5Eq(zName,"body") && SySetUsed(&p->sTmpl) > 0 ){
			/* A `<body>` start tag inside a template has no body to merge
			 * its attributes into and does not open one; it is dropped. */
			Html5RootStart(p,TRUE);
			break;
		}
		if( Html5Eq(zName,"frameset") ){
			/*
			 * A frameset written where content already is REPLACES the body
			 * rather than joining it -- but only while nothing has gone into
			 * the document that a frameset cannot hold.  The body is the
			 * second element on the stack; anything the source opened inside
			 * it goes away with it.
			 */
			xmlNodePtr *apStack = (xmlNodePtr *)SySetBasePtr(&p->sOpen);
			xmlNodePtr pBody;
			Html5TagErr(p,"unexpected-token");
			if( SySetUsed(&p->sOpen) < 2 || p->bFramesetOk == 0 || p->pFloor
			 || !Html5Eq((const char *)apStack[1]->name,"body") ){
				break;
			}
			pBody = apStack[1];
			/*
			 * Pop first, then free: the formatting list may still name an
			 * element inside the body, and popping past its marker is what
			 * clears it before the subtree goes.
			 */
			while( SySetUsed(&p->sOpen) > 1 ){
				Html5Pop(p);
			}
			SySetTruncate(&p->sFmt,0);
			xmlUnlinkNode(pBody);
			xmlFreeNode(pBody);
			Html5InsertStart(p);
			p->iMode = HTML5_M_IN_FRAMESET;
			break;
		}
		if( Html5Eq(zName,"html") || Html5Eq(zName,"body") ){
			/* A second `<body>` merges its attributes and shuts the door. */
			Html5RootStart(p,Html5Eq(zName,"body"));
			break;
		}
		/*
		 * A `<frame>` belongs to a frameset and nowhere else: written in the
		 * body -- which is where one written after an IGNORED `<frameset>`
		 * arrives -- it is dropped rather than inserted.
		 */
		if( Html5Eq(zName,"frame") ){
			Html5TagErr(p,"unexpected-token");
			break;
		}
		/*
		 * ...and the rest of the table furniture, which is dropped only when
		 * there is no table anywhere for it to belong to.
		 */
		if( HTML5_IN(azHtml5NoTable,zName) && !Html5TableOpen(p) ){
			Html5TagErr(p,"unexpected-token");
			break;
		}
		if( HTML5_IN(azHtml5NoFrameset,zName)
		 || (Html5Eq(zName,"input") && !(Html5TokAttr(p,"type")
		      && Html5Eq(Html5TokAttr(p,"type"),"hidden"))) ){
			p->bFramesetOk = 0;
		}
		if( Html5Eq(zName,"head") ){
			Html5TagErr(p,"unexpected-token");
			break;
		}
		if( Html5SelectImplied(p,zName) ){
			break;
		}
		/*
		 * Two formatting elements refuse to nest in themselves: a second `<a>`
		 * closes the first wherever it is on the list, and a second `<nobr>`
		 * closes the one in scope.  Both do it through the adoption, so what
		 * was caught inside the first is carried out of it.
		 */
		if( Html5Eq(zName,"a") ){
			xmlNodePtr pOpenA = Html5FmtLast(p,"a");
			if( pOpenA ){
				Html5TagErr(p,"unexpected-element-in-active-formatting-stack");
				Html5Adoption(p,"a");
				Html5FmtRemove(p,pOpenA);
				Html5SetRemoveAt(&p->sOpen,Html5StackIndex(p,pOpenA));
			}
		}else if( Html5Eq(zName,"nobr") ){
			/* reconstruct FIRST: a nobr a block closed comes back, and is
			 * then the one in scope the adoption closes; the reconstruction
			 * every start tag gets below is the spec's second one */
			p->bFoster = !Html5TableOwns(p,zName);
			Html5Reconstruct(p);
			if( Html5NameInScope(p,"nobr") ){
				Html5TagErr(p,"unexpected-element-in-scope");
				Html5Adoption(p,"nobr");
			}
		}
		/*
		 * The two tags that switch namespace.  They reconstruct the formatting
		 * elements like any other body content and then stop being HTML.
		 */
		if( Html5Eq(zName,"svg") || Html5Eq(zName,"math") ){
			Html5ColgroupImplied(p,zName);
			p->bFoster = 1;
			Html5Reconstruct(p);
			Html5InsertForeign(p,Html5Eq(zName,"svg")
				? HTML5_NSK_SVG : HTML5_NSK_MATH);
			break;
		}
		/*
		 * A `<table>` written inside one is the source forgetting the close:
		 * the open table is closed and the new one opens beside it rather
		 * than within it.  The question is asked in SCOPE, so a table inside
		 * a `<td>` is a real nested table and this does not fire.
		 */
		if( Html5Eq(zName,"table") && Html5TableToClose(p) ){
			Html5PopTo(p,"table");
		}else if( Html5Eq(zName,"table") && Html5TmplTableDropped(p) ){
			if( Html5TableModeEl(p) == 0 ){
				Html5TagErr(p,"unexpected-token");
			}
			break;
		}
		Html5ColgroupImplied(p,zName);
		/*
		 * `<image>` names no element.  The spec renames the TOKEN to `img`,
		 * so what lands is a VOID `<img>` carrying the token's attributes --
		 * misnaming it also left it OPEN, swallowing the rest of the body.
		 * The rename is an HTML rule alone: an `<image>` inside `<svg>` is an
		 * SVG image, and foreign content is dispatched before this switch.
		 * And php reaches the rename by RE-RUNNING the renamed token, which
		 * a table's foster path has no re-run to hand it, so an `<image>`
		 * written straight into a table is DROPPED there where the `<img>`
		 * it would have become is fostered out -- the implied `</colgroup>`
		 * above is why the question is asked here and not at the top.
		 */
		if( Html5Eq(zName,"image") ){
			xmlNodePtr pImgMode = Html5TableModeEl(p);
			Html5TagErr(p,"unexpected-token");
			/* any table mode drops it, fostered content above the table or a
			 * template's table content included; a cell or a caption keeps
			 * the body's rename */
			if( Html5InTableCtx(p)
			 || (pImgMode && !Html5Eq((const char *)pImgMode->name,"td")
			     && !Html5Eq((const char *)pImgMode->name,"th")
			     && !Html5Eq((const char *)pImgMode->name,"caption"))
			 || (pImgMode == 0 && Html5TmplTableKind(p)) ){
				break;
			}
			SyBlobReset(&p->sName);
			SyBlobAppend(&p->sName,"img",sizeof("img") - 1);
			Html5EndStr(&p->sName);
			zName = Html5TokName(p);
		}
		if( Html5Eq(zName,"form") && p->pForm && Html5OpenDepth(p,"template") < 0 ){
			/* A form is already open: this one is dropped, in a table too. */
			Html5TagErr(p,"unexpected-token");
			break;
		}
		if( Html5Eq(zName,"form") ){
			/* the table modes' `<form>`, fostered content above the table
			 * included: still a parse error */
			xmlNodePtr pMode = Html5TableModeEl(p);
			const char *zMode = pMode ? (const char *)pMode->name : 0;
			if( (zMode && !Html5Eq(zMode,"td") && !Html5Eq(zMode,"th") && !Html5Eq(zMode,"caption"))
			 || (zMode == 0 && Html5TmplTableKind(p)) ){
				Html5TagErr(p,"unexpected-token");
				if( Html5OpenDepth(p,"template") >= 0 ){
					/* a table mode with a template open drops it -- a
					 * template's own table content included */
					break;
				}
			}
		}
		if( Html5Eq(zName,"form") && (Html5InTableCtx(p) || Html5TableToClose(p)) ){
			/*
			 * The table modes' `<form>`, which runs while the table is the
			 * current node AND while what was fostered out of it is: the mode
			 * is still the table's. Dropped with a template open anywhere;
			 * otherwise inserted into the current node -- no `</p>` implied, no
			 * reconstruction, no fostering -- given the pointer, and popped at
			 * once, so what follows is not inside it.
			 */
			if( Html5OpenDepth(p,"template") >= 0 ){
				break;
			}
			p->bFoster = 0;
			pEl = Html5InsertStart(p);
			if( pEl ){
				p->pForm = pEl;
				Html5Pop(p);
			}
			break;
		}
		p->bFoster = !Html5TableOwns(p,zName);
		if( Html5InTableCtx(p) && Html5Eq(zName,"input") && !p->bFoster ){
			/* the hidden `<input>` a table keeps: still a parse error */
			Html5TagErr(p,"unexpected-token");
		}
		if( Html5TableImplied(p,zName) ){
			break;
		}
		Html5BodyImplied(p,zName);
		if( Html5Reconstructs(zName) ){
			Html5Reconstruct(p);
		}
		pEl = Html5InsertStart(p);
		if( pEl && Html5Eq(zName,"form") && Html5OpenDepth(p,"template") < 0 ){
			p->pForm = pEl;
		}
		if( pEl ){
			if( HTML5_IN(azHtml5Fmt,zName) ){
				Html5FmtPush(p,pEl);
			}else if( HTML5_IN(azHtml5FmtMark,zName) ){
				Html5FmtMarker(p);
			}
		}
		break;
	}
	case HTML5_TOK_END:
		if( Html5Eq(zName,"template") ){
			Html5TemplateEnd(p);
			break;
		}
		Html5CellCloseErr(p,zName);
		if( Html5TableEndIgnored(p,zName) ){
			break;
		}
		/*
		 * Both of these only SWITCH the mode: the body element stays open,
		 * and so does everything the source left open inside it, which is
		 * where the whitespace and the stray content that follow keep
		 * landing.  Popping the body here put a document's final newline
		 * BESIDE the body instead of in it -- the shape every file ending
		 * `</body>\n</html>` has -- and sent a `<div>` written after the
		 * close into the html element.  `</html>` differs by being re-run in
		 * the mode it switches to, which is what ends the document.
		 */
		if( (Html5Eq(zName,"body") || Html5Eq(zName,"html")) && !Html5NameInScope(p,"body") ){
			/* no body in scope -- a template in the head holds the content */
			Html5TagErr(p,"no-body-element-in-scope");
			break;
		}
		if( Html5Eq(zName,"body") ){
			p->iMode = HTML5_M_AFTER_BODY;
			break;
		}
		if( Html5Eq(zName,"html") ){
			p->iMode = HTML5_M_AFTER_BODY;
			return 1;
		}
		/*
		 * `</br>` is the one end tag that OPENS an element.  It is re-run as a
		 * `<br>` START tag carrying none of the attributes it was written
		 * with, so everything a `<br>` start tag owes -- the reconstruction,
		 * the frameset flag, and being FOSTERED out of a table -- is owed by
		 * this too, and asking the start tag rather than copying it is the
		 * only way that stays true.
		 */
		if( Html5Eq(zName,"br") ){
			p->iTok = HTML5_TOK_START;
			SyBlobReset(&p->sAttrBuf);
			SySetReset(&p->sAttr);
			return 1;
		}
		Html5BodyEndErr(p,zName);
		/*
		 * `</p>` is the other one, and it opens an element only when there is
		 * no `<p>` in BUTTON scope to close -- which is why `</p>` written
		 * alone leaves `<p></p>` behind, and why one written inside a
		 * `<button>` mints a second paragraph rather than closing the one
		 * outside.  The element is asked for the same way `</br>` asks, as a
		 * START tag stripped of the attributes the end tag was written with,
		 * so that the implied closes, the reconstruction and being FOSTERED
		 * out of a table are all owed by it too.  Closing it is owed once
		 * that whole token has been processed, not inside this dispatch: the
		 * element is not on the stack until the start tag's own path has
		 * run.
		 */
		if( Html5Eq(zName,"p") && !Html5NameInScopeEx(p,"p",TRUE) ){
			p->iTok = HTML5_TOK_START;
			SyBlobReset(&p->sAttrBuf);
			SySetReset(&p->sAttr);
			p->bCloseP = 1;
			return 1;
		}
		if( !Html5Eq(zName,"colgroup") ){
			Html5ColgroupImplied(p,zName);
		}
		if( HTML5_IN(azHtml5Fmt,zName) ){
			if( Html5Adoption(p,zName) == 0 ){
				Html5EndTagOther(p,zName);
			}
			break;
		}
		if( Html5Eq(zName,"form") && Html5OpenDepth(p,"template") < 0 ){
			Html5FormEnd(p);
			break;
		}
		/*
		 * A heading end tag closes whichever heading is open in scope, not
		 * only one of its own number: `<h1>a</h2>` ends the h1.
		 */
		if( Html5IsHeading(zName) ){
			if( Html5ScopeHas(p,zName,FALSE,FALSE) ){
				xmlNodePtr pTop;
				Html5GenImplied(p,0);
				while( (pTop = Html5Top(p)) != 0 && pTop != p->pFloor ){
					int bHead = Html5IsHeading((const char *)pTop->name);
					Html5Pop(p);
					if( bHead ){
						break;
					}
				}
			}
			break;
		}
		if( Html5Eq(zName,"head") || Html5Eq(zName,"noscript") ){
			/* no rule of the body mode names them: "any other end tag",
			 * whose walk a template in the head -- or a div, a p, any special
			 * element opened inside a body <noscript> -- stops */
			Html5EndTagOther(p,zName);
			break;
		}
		if( Html5Eq(zName,"table") && !Html5InTableScope(p,"table")
		 && Html5OpenDepth(p,"table") >= 0 && Html5OpenDepth(p,"template") >= 0
		 && Html5OpenDepth(p,"template") < Html5OpenDepth(p,"table") ){
			/* a template inside the table bounds its table scope: the table
			 * is never closed from in there. A cell or caption drops the tag;
			 * the template's table modes close the rows and row groups and
			 * then drop it; body content has no `</table>` rule, and the
			 * walk stops at the template */
			xmlNodePtr pMode = Html5TableModeEl(p);
			if( pMode && (Html5Eq((const char *)pMode->name,"td") || Html5Eq((const char *)pMode->name,"th")
			              || Html5Eq((const char *)pMode->name,"caption")) ){
				break;
			}
			if( Html5TmplTableKind(p) ){
				while( Html5Top(p) && Html5Top(p) != p->pFloor
				 && !Html5Eq((const char *)Html5Top(p)->name,"template") ){
					Html5Pop(p);
				}
				break;
			}
			Html5EndTagOther(p,zName);
			break;
		}
		Html5EndTag(p,zName);
		break;
	default:
		break;
	}
	return 0;
}

/* ------------------------------------------------------------------ *
 * The entry point
 * ------------------------------------------------------------------ */

/*
 * `HTML_NO_DEFAULT_NS` asks for a tree whose ELEMENTS carry no namespace, and
 * that has to happen after the parse rather than during it: the foreign rules
 * are chosen by the current node's namespace, so a `<svg>` that never got one
 * would fold its names, miss its breakout tags and never leave the subtree.
 * So the tree is built namespaced and stripped here.  An ATTRIBUTE keeps its
 * namespace -- php answers the xlink URI for an `xlink:href` either way -- and
 * so does the declaration behind it.
 */
static void Html5StripForeignNs(xmlNodePtr pNode)
{
	xmlNodePtr pCur;
	for( pCur = pNode ; pCur ; pCur = pCur->next ){
		xmlNsPtr *ppNs;
		if( pCur->type != XML_ELEMENT_NODE ){
			continue;
		}
		/* Children first: a declaration is only free to go once nothing
		 * underneath it still points at it. */
		Html5StripForeignNs(pCur->children);
		if( Html5NsKind(pCur) != HTML5_NSK_HTML ){
			pCur->ns = 0;
		}
		ppNs = &pCur->nsDef;
		while( *ppNs ){
			xmlNsPtr pNs = *ppNs;
			if( pNs->href
			 && (Html5Eq((const char *)pNs->href,HTML5_SVG_NS)
			  || Html5Eq((const char *)pNs->href,HTML5_MATH_NS)) ){
				*ppNs = pNs->next;
				pNs->next = 0;
				xmlFreeNs(pNs);
			}else{
				ppNs = &pNs->next;
			}
		}
	}
}

/*
 * Normalize the source the way the spec's input stream does: a CRLF pair and a
 * lone CR are both one LF, so nothing downstream -- including the line and
 * column a diagnostic prints -- has to know which spelling a file used.
 */
static int Html5Normalize(SyMemBackend *pAlloc,const char *zSrc,int nSrc,SyBlob *pOut)
{
	int i;
	SyBlobInit(pOut,pAlloc);
	for( i = 0 ; i < nSrc ; ++i ){
		if( zSrc[i] == '\r' ){
			SyBlobAppend(pOut,"\n",1);
			if( i + 1 < nSrc && zSrc[i + 1] == '\n' ){
				i++;
			}
			continue;
		}
		SyBlobAppend(pOut,&zSrc[i],1);
	}
	return PH7_OK;
}

/* Is pNode inside an HTML template's content? Its parent chain meets the
 * template either directly (a parse, where the content is still the
 * template's children) or through the content fragment, whose parent is the
 * template. */
static int Html5InTemplate(xmlNodePtr pNode)
{
	xmlNodePtr pUp;
	for( pUp = pNode ? pNode->parent : 0 ; pUp ; pUp = pUp->parent ){
		if( pUp->type == XML_ELEMENT_NODE && pUp->ns && pUp->ns->href
		 && xmlStrEqual(pUp->ns->href,(const xmlChar *)HTML5_NS)
		 && xmlStrEqual(pUp->name,(const xmlChar *)"template") ){
			return 1;
		}
	}
	return 0;
}
/*
 * php's tree bridge makes every `id` attribute in no namespace an ID as it
 * converts the finished tree -- in DOCUMENT order, so of two elements sharing
 * a value the first in the document is the one libxml's table answers, and the
 * later one still carries the ID flag (xmlAddID refuses a value it holds, so
 * the flag is set by hand). Inside a template's content the flag is set and
 * the table left alone (php 8.5.13, GH-23334): getElementById() and XPath id()
 * never reach a template's content. bInTemplate says the whole chain is going
 * into one (a fragment parsed for a template's innerHTML, still loose here).
 */
PH7_PRIVATE void PH7_Html5RegisterIds(xmlDocPtr pDoc,xmlNodePtr pRoot,int bInTemplate)
{
	xmlNodePtr pCur = pRoot;
	while( pCur ){
		if( pCur->type == XML_ELEMENT_NODE ){
			xmlAttrPtr pAttr;
			for( pAttr = pCur->properties ; pAttr ; pAttr = pAttr->next ){
				if( pAttr->ns == 0 && xmlStrEqual(pAttr->name,(const xmlChar *)"id") ){
					xmlChar *zVal = xmlNodeListGetString(pDoc,pAttr->children,1);
					if( bInTemplate || Html5InTemplate(pCur)
					 || xmlAddID(0,pDoc,zVal ? zVal : (const xmlChar *)"",pAttr) == 0 ){
						pAttr->atype = XML_ATTRIBUTE_ID;
					}
					if( zVal ){
						xmlFree(zVal);
					}
				}
			}
		}
		if( (pCur->type == XML_ELEMENT_NODE || pCur == pRoot) && pCur->children ){
			pCur = pCur->children;
			continue;
		}
		while( pCur && pCur != pRoot && pCur->next == 0 ){
			pCur = pCur->parent;
		}
		if( pCur == 0 || pCur == pRoot ){
			break;
		}
		pCur = pCur->next;
	}
}
/* php's dom_search_child: the first ELEMENT child of that name. */
static xmlNodePtr Html5ChildElem(xmlNodePtr pParent,const char *zName)
{
	xmlNodePtr pKid;
	for( pKid = pParent ? pParent->children : 0 ; pKid ; pKid = pKid->next ){
		if( pKid->type == XML_ELEMENT_NODE && xmlStrEqual(pKid->name,(const xmlChar *)zName) ){
			return pKid;
		}
	}
	return 0;
}
/* ...and its remove-and-hoist: the element goes, and its children are
 * APPENDED to the parent -- after whatever followed the element. */
static void Html5Unwrap(xmlNodePtr pParent,const char *zName)
{
	xmlNodePtr pEl = Html5ChildElem(pParent,zName),pKid;
	if( pEl == 0 ){
		return;
	}
	xmlUnlinkNode(pEl);
	while( (pKid = pEl->children) != 0 ){
		xmlUnlinkNode(pKid);
		xmlAddChild(pParent,pKid);
	}
	if( pEl->nsDef && pEl->doc ){
		/* The root states the XHTML binding every hoisted element points
		 * at: it moves to the document's oldNs list, which lives as long as
		 * the document, rather than going with the element it sat on. */
		xmlNsPtr pLast = pEl->nsDef;
		while( pLast->next ){
			pLast = pLast->next;
		}
		pLast->next = pEl->doc->oldNs;
		pEl->doc->oldNs = pEl->nsDef;
		pEl->nsDef = 0;
	}
	xmlFreeNode(pEl);
}
static void Html5NoImpliedPost(html5_parser *p)
{
	xmlNodePtr pHtml = Html5ChildElem((xmlNodePtr)p->pDoc,"html");
	if( !p->bExplHead ){
		Html5Unwrap(pHtml,"head");
	}
	if( !p->bExplBody ){
		Html5Unwrap(pHtml,"body");
	}
	if( !p->bExplHtml ){
		Html5Unwrap((xmlNodePtr)p->pDoc,"html");
	}
}
/* The context a fragment is parsed for: its local name and namespace URI. */
typedef struct html5_ctx html5_ctx;
struct html5_ctx {
	const char *zName;
	const char *zHref;       /* 0 or "" for no namespace */
	int bQuirks;             /* the context DOCUMENT's mode */
	xmlNodePtr *ppFloor;     /* OUT: the stand-in whose children are the result */
};
static const char * const azHtml5CtxRaw[] = {
	"iframe","noembed","noframes","script","style","xmp"
};
/*
 * The fragment parsing algorithm's setup over the root this parse opened: the
 * context goes on the stack as a detached stand-in, the tokenizer starts in
 * its text state, and the insertion mode is the one "reset the insertion mode
 * appropriately" picks with the context as the last node -- which, for the
 * modes this parser carries, is in body unless the context is a template, a
 * frameset or the root itself (a table, row, cell or select is read off the
 * stack, where the stand-in answers it).
 */
static void Html5FragmentBegin(html5_parser *p,const html5_ctx *pCtx)
{
	xmlNodePtr pFloor;
	int bHtml = pCtx->zHref && xmlStrEqual((const xmlChar *)pCtx->zHref,(const xmlChar *)HTML5_NS);
	Html5OpenHtml(p,FALSE);
	pFloor = xmlNewDocNode(p->pDoc,0,(const xmlChar *)pCtx->zName,0);
	if( pFloor == 0 ){
		return;
	}
	if( bHtml ){
		if( p->pNs ){
			xmlSetNs(pFloor,p->pNs);
		}
	}else if( pCtx->zHref && pCtx->zHref[0] ){
		xmlSetNs(pFloor,xmlNewNs(pFloor,(const xmlChar *)pCtx->zHref,0));
	}
	Html5Push(p,pFloor);
	p->pFloor = pFloor;
	*pCtx->ppFloor = pFloor;
	p->bQuirks = pCtx->bQuirks;
	p->iMode = HTML5_M_IN_BODY;
	if( !bHtml ){
		return;
	}
	if( HTML5_IN(azHtml5Rcdata,pCtx->zName) ){
		p->iCtxText = HTML5_TEXT_RCDATA;
	}else if( HTML5_IN(azHtml5CtxRaw,pCtx->zName) ){
		p->iCtxText = HTML5_TEXT_RAW;
	}else if( Html5Eq(pCtx->zName,"plaintext") ){
		p->iCtxText = HTML5_TEXT_PLAIN;
	}
	if( Html5Eq(pCtx->zName,"form") ){
		/* The form element pointer starts at the context's nearest form,
		 * itself included -- php's context has no ancestors -- so a `<form>`
		 * written into a form is dropped. */
		p->pForm = pFloor;
	}
	if( Html5Eq(pCtx->zName,"template") ){
		int iBack = HTML5_M_IN_BODY;
		SySetPut(&p->sTmpl,(const void *)&iBack);
		p->iMode = HTML5_M_IN_TEMPLATE;
	}else if( Html5Eq(pCtx->zName,"frameset") ){
		p->iMode = HTML5_M_IN_FRAMESET;
	}else if( Html5Eq(pCtx->zName,"html") ){
		/* The stand-in IS the root the skeleton is owed to. */
		p->iMode = HTML5_M_BEFORE_HEAD;
		p->pHtml = pFloor;
	}
}
static xmlDocPtr Html5Run(
	SyMemBackend *pAlloc,
	const char *zSrc,int nSrc,
	int iFlags,
	const char *zEnc,
	void (*xErr)(void *,const char *,const char *,sxu32,sxu32,sxu32),
	void *pErrUser,
	const html5_ctx *pCtx,
	int *pbQuirks
	)
{
	html5_parser sParser;
	SyBlob sIn;
	xmlDocPtr pDoc;
	pDoc = xmlNewDoc((const xmlChar *)"1.0");
	if( pDoc == 0 ){
		return 0;
	}
	pDoc->encoding = xmlStrdup((const xmlChar *)(zEnc && zEnc[0] ? zEnc : "UTF-8"));
	pDoc->standalone = 1;
	Html5Normalize(pAlloc,zSrc,nSrc,&sIn);
	SyZero(&sParser,sizeof(sParser));
	sParser.zIn = (const unsigned char *)SyBlobData(&sIn);
	sParser.nIn = SyBlobLength(&sIn);
	sParser.iLine = 1;
	sParser.iCol = 1;
	sParser.pAlloc = pAlloc;
	sParser.pDoc = pDoc;
	/* The tree builder builds the full tree either way; NOIMPLIED is a pass
	 * over the result (Html5NoImpliedPost). */
	sParser.bNoImplied = (iFlags & HTML5_NOIMPLIED) != 0;
	sParser.iFlags = iFlags & ~HTML5_NOIMPLIED;
	sParser.iMode = HTML5_M_INITIAL;
	sParser.bFramesetOk = 1;
	/* A document that states no doctype at all is in quirks mode, so the flag
	 * starts SET and only a doctype the initial mode accepts can clear it --
	 * which is also why a second doctype, reaching a later mode, changes
	 * nothing. */
	sParser.bQuirks = 1;
	sParser.xErr = xErr;
	sParser.pErrUser = pErrUser;
	SySetInit(&sParser.sOpen,pAlloc,sizeof(xmlNodePtr));
	SySetInit(&sParser.sFmt,pAlloc,sizeof(xmlNodePtr));
	SySetInit(&sParser.sTmpl,pAlloc,sizeof(int));
	SySetInit(&sParser.sAttr,pAlloc,sizeof(html5_attr));
	SyBlobInit(&sParser.sName,pAlloc);
	SyBlobInit(&sParser.sBuf,pAlloc);
	SyBlobInit(&sParser.sLastTxt,pAlloc);
	sParser.iLastTxtEnd = (sxu32)-1;
	SyBlobInit(&sParser.sAttrBuf,pAlloc);
	SyBlobInit(&sParser.sPubId,pAlloc);
	SyBlobInit(&sParser.sSysId,pAlloc);
	if( pCtx ){
		Html5FragmentBegin(&sParser,pCtx);
	}
	for(;;){
		int nGuard = 0;
		sParser.bHtmlRules = 0;
		Html5NextToken(&sParser);
		if( sParser.iTok == HTML5_TOK_EOF ){
			/* (the end of the input flushes pending table text silently) */
			break;
		}
		if( sParser.iTok != HTML5_TOK_TEXT ){
			sParser.bRunOpen = 0;
			if( sParser.bTableTextErr ){
				/* reported at the token that ends the pending run, over that
				 * token's own span, ahead of the token's own errors */
				sParser.bTableTextErr = 0;
				Html5Err(&sParser,"tree","characters-in-table-text",
					sParser.iTokLine,sParser.iTokCol,sParser.iTokCol2);
			}
		}
		if( sParser.iTok == HTML5_TOK_DOCTYPE && sParser.iMode != HTML5_M_INITIAL ){
			Html5DoctypeMisplaced(&sParser);
		}
		/*
		 * A mode may hand the token back once per mode it walks through, and
		 * there are seven of them; the guard is what turns a rule written
		 * wrong into a refusal rather than a hang.
		 */
		while( Html5Dispatch(&sParser) && ++nGuard < 16 ){
			;
		}
		if( sParser.bCloseP ){
			xmlNodePtr pTop = Html5Top(&sParser);
			sParser.bCloseP = 0;
			/*
			 * Only if the minted `<p>` is really open: the start tag it was
			 * re-run as can still be dropped -- inside a `<select>`, or by a
			 * mode that answers end tags for itself -- and there is nothing
			 * to close then.
			 */
			if( pTop && Html5Eq((const char *)pTop->name,"p") ){
				Html5Pop(&sParser);
			}
		}
	}
	/*
	 * A document that reached the end without ever leaving the initial modes
	 * still owes its skeleton: php answers `<html><head></head><body></body>`
	 * for an empty string.
	 */
	if( pCtx == 0 || (sParser.pFloor && sParser.pHtml == sParser.pFloor) ){
		if( sParser.pHtml == 0 ){
			Html5OpenHtml(&sParser,FALSE);
		}
		if( sParser.pHead == 0 ){
			while( Html5Top(&sParser) && Html5Top(&sParser) != sParser.pHtml ){
				Html5Pop(&sParser);
			}
			Html5OpenHead(&sParser,FALSE);
		}
		/*
		 * A frameset document owes no body -- it is the one shape where the
		 * root holds `head` and a sibling that is not `body`.
		 */
		if( sParser.pHtml && Html5ChildNamed(sParser.pHtml,"body") == 0
		 && Html5ChildNamed(sParser.pHtml,"frameset") == 0 ){
			while( Html5Top(&sParser) && Html5Top(&sParser) != sParser.pHtml ){
				Html5Pop(&sParser);
			}
			Html5OpenBody(&sParser,FALSE);
		}
	}
	if( sParser.bNoImplied && pCtx == 0 ){
		Html5NoImpliedPost(&sParser);
	}
	if( iFlags & HTML5_NO_DEF_NS ){
		Html5StripForeignNs(pDoc->children);
	}
	if( pCtx == 0 ){
		PH7_Html5RegisterIds(pDoc,(xmlNodePtr)pDoc,0);
	}
	if( pbQuirks ){
		*pbQuirks = sParser.bQuirks;
	}
	SyBlobRelease(&sIn);
	SyBlobRelease(&sParser.sName);
	SyBlobRelease(&sParser.sBuf);
	SyBlobRelease(&sParser.sLastTxt);
	SyBlobRelease(&sParser.sAttrBuf);
	SyBlobRelease(&sParser.sPubId);
	SyBlobRelease(&sParser.sSysId);
	SySetRelease(&sParser.sOpen);
	SySetRelease(&sParser.sFmt);
	SySetRelease(&sParser.sTmpl);
	SySetRelease(&sParser.sAttr);
	return pDoc;
}
PH7_PRIVATE xmlDocPtr PH7_Html5Parse(
	SyMemBackend *pAlloc,
	const char *zSrc,int nSrc,
	int iFlags,
	const char *zEnc,
	void (*xErr)(void *,const char *,const char *,sxu32,sxu32,sxu32),
	void *pErrUser,
	int *pbQuirks
	)
{
	return Html5Run(pAlloc,zSrc,nSrc,iFlags,zEnc,xErr,pErrUser,0,pbQuirks);
}
/*
 * php's HTML fragment parsing (innerHTML/outerHTML on an HTML document): the
 * chunk parsed for a context element given by name and namespace, with no
 * diagnostics -- php reports none here. The answer is a scratch document
 * and, through *ppFloor, the detached context stand-in holding the result;
 * the caller moves the stand-in's children out and frees both.
 */
PH7_PRIVATE xmlDocPtr PH7_Html5ParseFragment(
	SyMemBackend *pAlloc,
	const char *zSrc,int nSrc,
	const char *zCtxName,const char *zCtxHref,int bQuirks,
	xmlNodePtr *ppFloor
	)
{
	html5_ctx sCtx;
	sCtx.zName = zCtxName;
	sCtx.zHref = zCtxHref;
	sCtx.bQuirks = bQuirks;
	sCtx.ppFloor = ppFloor;
	*ppFloor = 0;
	return Html5Run(pAlloc,zSrc,nSrc,0,"UTF-8",0,0,&sCtx,0);
}
#else
/* Ensure non-empty translation unit when libxml is disabled (MSVC C4206) */
typedef int vm_dom_html5_unused;
#endif /* PH7_ENABLE_LIBXML */
