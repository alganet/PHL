/**
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * The Japanese legacy character sets: JIS X 0208 and the two JIS X 0201 sets,
 * both directions.
 *
 * This is the TABLE, not an encoding. ISO-2022-JP, EUC-JP and Shift_JIS are
 * three ways of putting the same 94x94 JIS X 0208 code space on the wire --
 * one escapes into it, one sets the high bit of both bytes, one folds two rows
 * into one lead byte -- and each of those framings is its own converter arm.
 * What they share is which cell means which character, and that is here, so a
 * cell is answered once and the same way whichever framing asked.
 *
 * Guarded by PH7_ENABLE_JIS, which `full` and `coverage` set and `tiny` does
 * not: the payload is ~31 KB, and the tiny build ships the scope cut its iconv
 * and mb_ already carry. With the flag off every door below is absent, and a
 * caller that names one of the Japanese encodings gets the same "wrong
 * encoding" answer it gets today.
 *
 * The table was CUT FROM php, cell by cell, and from BOTH of the faces php has
 * for it -- iconv(), which is the C library's table, and mb_convert_encoding(),
 * which is mbstring's own. They agree on all 6879 assigned cells, with no cell
 * one answers and the other does not, which is why one table can serve both
 * extensions here. It is also one-to-one, so the reverse direction is the
 * forward table inverted rather than a second sweep with its own rules about
 * which of several cells a code point should come back as. Both facts are
 * re-checked every time the table is cut: build-aux/gen_jis.php refuses to
 * write a header if either stops holding.
 *
 * The JIS X 0201 sets are not tables. The Roman set is ASCII with two cells
 * moved -- 0x5C carries U+00A5 YEN SIGN and 0x7E carries U+203E OVERLINE,
 * which is the whole reason a Japanese text file full of backslashes reads as
 * currency -- and the katakana set is the arithmetic 0xA1..0xDF ->
 * U+FF61..U+FF9F. Both are asserted against the oracle when the table is cut
 * rather than emitted into it.
 */
#include "ph7int.h"

#if defined(PH7_ENABLE_JIS) && !defined(PH7_DISABLE_BUILTIN_FUNC)

#include "builtin_jis.h"
#include "builtin_jis0212.h"
#include "builtin_gb2312.h"
#include "builtin_big5.h"
#include "builtin_gbk.h"
#include "builtin_gb18030.h"
#include "builtin_cp932.h"
#include "builtin_eucjpms.h"

/*
 * The code point cell (iRow,iCell) of JIS X 0208 stands for, or 0 when the
 * cell is unassigned. Both coordinates are the standard's own 0x21..0x7E --
 * the ku-ten numbering plus 0x20 -- because that is what every framing hands
 * over after it has stripped its own bits, and a caller that has a row outside
 * the code space gets the unassigned answer rather than a range check of its
 * own.
 */
PH7_PRIVATE sxu32 PH7_JisX0208ToUni(int iRow,int iCell)
{
	int k;
	if( iRow < 0x21 || iRow > 0x7E || iCell < 0x21 || iCell > 0x7E ){
		return 0;
	}
	k = (iRow - 0x21) * PH7_JIS_X0208_ROWS + (iCell - 0x21);
	return (sxu32)aJisX0208Uni[k];
}
/*
 * The cell that carries cp, or 0 when JIS X 0208 has no cell for it. A binary
 * search over the cells ordered by code point: the table is one-to-one, so
 * there is never a choice to make between two cells, and a hit is the answer
 * rather than the first of several.
 */
PH7_PRIVATE int PH7_JisX0208FromUni(sxu32 cp,int *piRow,int *piCell)
{
	int iLo = 0,iHi = PH7_JIS_X0208_COUNT - 1;
	if( cp > 0xFFFF ){
		/* Every assigned cell is in the BMP, so nothing above it can hit and
		 * the search need not widen to hold the comparison. */
		return 0;
	}
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		int k = (int)aJisX0208Rev[iMid];
		sxu32 u = (sxu32)aJisX0208Uni[k];
		if( u == cp ){
			*piRow  = k / PH7_JIS_X0208_ROWS + 0x21;
			*piCell = k % PH7_JIS_X0208_ROWS + 0x21;
			return 1;
		}
		if( u < cp ){
			iLo = iMid + 1;
		}else{
			iHi = iMid - 1;
		}
	}
	return 0;
}
/*
 * JIS X 0212, the supplementary set EUC-JP reaches through 0x8F: the same
 * questions as JIS X 0208's, over a table of its own (builtin_jis0212.h). No
 * code point is in both sets.
 */
PH7_PRIVATE sxu32 PH7_JisX0212ToUni(int iRow,int iCell)
{
	if( iRow < 0x21 || iRow > 0x7E || iCell < 0x21 || iCell > 0x7E ){
		return 0;
	}
	return (sxu32)aJisX0212Uni[(iRow - 0x21) * 94 + (iCell - 0x21)];
}
PH7_PRIVATE int PH7_JisX0212FromUni(sxu32 cp,int *piRow,int *piCell)
{
	int iLo = 0,iHi = PH7_JIS_X0212_COUNT - 1;
	if( cp > 0xFFFF ){
		return 0;
	}
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		int k = (int)aJisX0212Rev[iMid];
		sxu32 u = (sxu32)aJisX0212Uni[k];
		if( u == cp ){
			*piRow  = k / 94 + 0x21;
			*piCell = k % 94 + 0x21;
			return 1;
		}
		if( u < cp ){
			iLo = iMid + 1;
		}else{
			iHi = iMid - 1;
		}
	}
	return 0;
}
/*
 * GB 2312, EUC-CN's code set -- not a Japanese table, but the same 94x94 shape
 * under the same flag, cut from php the same way (builtin_gb2312.h).
 */
PH7_PRIVATE sxu32 PH7_Gb2312ToUni(int iRow,int iCell)
{
	if( iRow < 0x21 || iRow > 0x7E || iCell < 0x21 || iCell > 0x7E ){
		return 0;
	}
	return (sxu32)aGb2312Uni[(iRow - 0x21) * 94 + (iCell - 0x21)];
}
PH7_PRIVATE int PH7_Gb2312FromUni(sxu32 cp,int *piRow,int *piCell)
{
	int iLo = 0,iHi = PH7_GB2312_COUNT - 1;
	if( cp > 0xFFFF ){
		return 0;
	}
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		int k = (int)aGb2312Rev[iMid];
		sxu32 u = (sxu32)aGb2312Uni[k];
		if( u == cp ){
			*piRow  = k / 94 + 0x21;
			*piCell = k % 94 + 0x21;
			return 1;
		}
		if( u < cp ){
			iLo = iMid + 1;
		}else{
			iHi = iMid - 1;
		}
	}
	return 0;
}
/*
 * glibc's BIG5 (builtin_big5.h): a lead 0xA1..0xF9 and a trail in 0x40..0x7E or
 * 0xA1..0xFE, 157 cells a lead. The code point a pair stands for, or 0; and the
 * pair glibc writes a code point into, or 0 -- ten code points have a second
 * cell, which decodes and is never written.
 */
PH7_PRIVATE sxu32 PH7_Big5ToUni(int iLead,int iTrail)
{
	int iCol;
	if( iLead < 0xA1 || iLead > 0xF9 ){
		return 0;
	}
	if( iTrail >= 0x40 && iTrail <= 0x7E ){
		iCol = iTrail - 0x40;
	}else if( iTrail >= 0xA1 && iTrail <= 0xFE ){
		iCol = 0x3F + iTrail - 0xA1;
	}else{
		return 0;
	}
	return (sxu32)aBig5Uni[(iLead - 0xA1) * 157 + iCol];
}
PH7_PRIVATE int PH7_Big5FromUni(sxu32 cp,int *piLead,int *piTrail)
{
	int iLo = 0,iHi = PH7_BIG5_COUNT - 1;
	if( cp > 0xFFFF ){
		return 0;
	}
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		int k = (int)aBig5Rev[iMid];
		sxu32 u = (sxu32)aBig5Uni[k];
		if( u == cp ){
			int iCol = k % 157;
			*piLead  = k / 157 + 0xA1;
			*piTrail = iCol < 0x3F ? 0x40 + iCol : 0xA1 + iCol - 0x3F;
			return 1;
		}
		if( u < cp ){
			iLo = iMid + 1;
		}else{
			iHi = iMid - 1;
		}
	}
	return 0;
}
/*
 * glibc's GBK (builtin_gbk.h): a lead 0x81..0xFE and a trail 0x40..0xFE but
 * 0x7F, 190 cells a lead, one-to-one.
 */
PH7_PRIVATE sxu32 PH7_GbkToUni(int iLead,int iTrail)
{
	if( iLead < 0x81 || iLead > 0xFE || iTrail < 0x40 || iTrail > 0xFE || iTrail == 0x7F ){
		return 0;
	}
	return (sxu32)aGbkUni[(iLead - 0x81) * 190 + (iTrail <= 0x7E ? iTrail - 0x40 : iTrail - 0x41)];
}
PH7_PRIVATE int PH7_GbkFromUni(sxu32 cp,int *piLead,int *piTrail)
{
	int iLo = 0,iHi = PH7_GBK_COUNT - 1;
	if( cp > 0xFFFF ){
		return 0;
	}
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		int k = (int)aGbkRev[iMid];
		sxu32 u = (sxu32)aGbkUni[k];
		if( u == cp ){
			int iCol = k % 190;
			*piLead  = k / 190 + 0x81;
			*piTrail = iCol < 0x3F ? 0x40 + iCol : 0x41 + iCol;
			return 1;
		}
		if( u < cp ){
			iLo = iMid + 1;
		}else{
			iHi = iMid - 1;
		}
	}
	return 0;
}
/*
 * php's mbstring CP936 gives every cell glibc's GBK leaves unassigned a private
 * use code point: the user-defined areas AAA1..AFFE and F8A1..FEFE as
 * U+E000..U+E4C5, A140..A7A0 as U+E4C6..U+E765 (arithmetic), and the 255 cells
 * left as U+E766..U+E864 in cell order (aGbkPua). The code point a cell is,
 * or 0; and the cell such a code point is, or 0.
 */
PH7_PRIVATE sxu32 PH7_GbkPuaToUni(int iLead,int iTrail)
{
	int iLo = 0,iHi = (int)(sizeof(aGbkPua) / sizeof(aGbkPua[0])) - 1,k;
	if( iLead < 0x81 || iLead > 0xFE || iTrail < 0x40 || iTrail > 0xFE || iTrail == 0x7F ){
		return 0;
	}
	if( ((iLead >= 0xAA && iLead <= 0xAF) || iLead >= 0xF8) && iTrail >= 0xA1 ){
		return (sxu32)(0xE000 + 94 * (iLead >= 0xF8 ? iLead - 0xF2 : iLead - 0xAA) + (iTrail - 0xA1));
	}
	if( iLead >= 0xA1 && iLead <= 0xA7 && iTrail < 0xA1 ){
		return (sxu32)(0xE4C6 + 96 * (iLead - 0xA1) + iTrail - (iTrail >= 0x80 ? 0x41 : 0x40));
	}
	k = (iLead - 0x81) * 190 + (iTrail <= 0x7E ? iTrail - 0x40 : iTrail - 0x41);
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		if( (int)aGbkPua[iMid] == k ){
			return (sxu32)(0xE766 + iMid);
		}
		if( (int)aGbkPua[iMid] < k ){
			iLo = iMid + 1;
		}else{
			iHi = iMid - 1;
		}
	}
	return 0;
}
PH7_PRIVATE int PH7_GbkPuaFromUni(sxu32 cp,int *piLead,int *piTrail)
{
	int k,iCol;
	if( cp >= 0xE000 && cp <= 0xE4C5 ){
		sxu32 n = cp - 0xE000;
		int iRow = (int)(n / 94);
		*piLead = iRow < 6 ? 0xAA + iRow : 0xF8 + (iRow - 6);
		*piTrail = 0xA1 + (int)(n % 94);
		return 1;
	}
	if( cp >= 0xE4C6 && cp <= 0xE765 ){
		sxu32 n = cp - 0xE4C6;
		*piLead = 0xA1 + (int)(n / 96);
		iCol = (int)(n % 96);
		*piTrail = iCol < 0x3F ? 0x40 + iCol : 0x41 + iCol;
		return 1;
	}
	if( cp < 0xE766 || cp >= 0xE766 + sizeof(aGbkPua) / sizeof(aGbkPua[0]) ){
		return 0;
	}
	k = (int)aGbkPua[cp - 0xE766];
	iCol = k % 190;
	*piLead = k / 190 + 0x81;
	*piTrail = iCol < 0x3F ? 0x40 + iCol : 0x41 + iCol;
	return 1;
}
/* ...and the code points its encoder writes into another character's cell
 * (aGbkMbFold): the cell, or 0. */
PH7_PRIVATE int PH7_GbkMbFold(sxu32 cp,int *piLead,int *piTrail)
{
	int iLo = 0,iHi = (int)(sizeof(aGbkMbFold) / sizeof(aGbkMbFold[0]) / 2) - 1;
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		sxu32 u = aGbkMbFold[2 * iMid];
		if( u == cp ){
			int k = (int)aGbkMbFold[2 * iMid + 1],iCol = k % 190;
			*piLead = k / 190 + 0x81;
			*piTrail = iCol < 0x3F ? 0x40 + iCol : 0x41 + iCol;
			return 1;
		}
		if( u < cp ){
			iLo = iMid + 1;
		}else{
			iHi = iMid - 1;
		}
	}
	return 0;
}
/*
 * glibc's GB18030 (builtin_gb18030.h). Its two-byte cells are GBK's, every GBK
 * hole read as mbstring's CP936 reads it, but for the cells the 2005 standard
 * gave a real character (the overrides); its four-byte BMP sequences are runs.
 */
static int Gb18030OverAt(int k)
{
	int iLo = 0,iHi = PH7_GB18030_NOVER - 1;
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		if( (int)aGb18030OverCell[iMid] == k ){
			return iMid;
		}
		if( (int)aGb18030OverCell[iMid] < k ){
			iLo = iMid + 1;
		}else{
			iHi = iMid - 1;
		}
	}
	return -1;
}
PH7_PRIVATE sxu32 PH7_Gb18030TwoToUni(int iLead,int iTrail)
{
	sxu32 cp;
	int o;
	if( iLead < 0x81 || iLead > 0xFE || iTrail < 0x40 || iTrail > 0xFE || iTrail == 0x7F ){
		return 0;
	}
	o = Gb18030OverAt((iLead - 0x81) * 190 + (iTrail <= 0x7E ? iTrail - 0x40 : iTrail - 0x41));
	if( o >= 0 ){
		return aGb18030OverCp[o];
	}
	cp = PH7_GbkToUni(iLead,iTrail);
	return cp ? cp : PH7_GbkPuaToUni(iLead,iTrail);
}
PH7_PRIVATE int PH7_Gb18030TwoFromUni(sxu32 cp,int *piLead,int *piTrail)
{
	int i;
	for( i = 0 ; i < PH7_GB18030_NOVER ; i++ ){
		if( aGb18030OverCp[i] == cp ){
			int k = (int)aGb18030OverCell[i],iCol = k % 190;
			*piLead = k / 190 + 0x81;
			*piTrail = iCol < 0x3F ? 0x40 + iCol : 0x41 + iCol;
			return 1;
		}
	}
	if( PH7_GbkFromUni(cp,piLead,piTrail) || PH7_GbkPuaFromUni(cp,piLead,piTrail) ){
		/* ...unless the 2005 standard gave that cell another character */
		int k = (*piLead - 0x81) * 190 + (*piTrail <= 0x7E ? *piTrail - 0x40 : *piTrail - 0x41);
		return Gb18030OverAt(k) < 0;
	}
	return 0;
}
/* The code point of four-byte BMP sequence number i (0 = 81308130), or 0. */
PH7_PRIVATE sxu32 PH7_Gb18030FourToUni(sxu32 i)
{
	int iLo = 0,iHi = PH7_GB18030_NRUN - 1;
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		sxu32 iFirst = aGb18030Run[3 * iMid],nLen = aGb18030Run[3 * iMid + 2];
		if( i < iFirst ){
			iHi = iMid - 1;
		}else if( i >= iFirst + nLen ){
			iLo = iMid + 1;
		}else{
			return (sxu32)aGb18030Run[3 * iMid + 1] + (i - iFirst);
		}
	}
	return 0;
}
/* ...and the sequence number of a BMP code point, or -1. */
PH7_PRIVATE sxi32 PH7_Gb18030UniToFour(sxu32 cp)
{
	int iLo = 0,iHi = PH7_GB18030_NRUN - 1;
	while( iLo <= iHi ){
		int iMid = iLo + (iHi - iLo) / 2;
		int r = aGb18030RunByCp[iMid];
		sxu32 u = aGb18030Run[3 * r + 1],nLen = aGb18030Run[3 * r + 2];
		if( cp < u ){
			iHi = iMid - 1;
		}else if( cp >= u + nLen ){
			iLo = iMid + 1;
		}else{
			return (sxi32)(aGb18030Run[3 * r] + (cp - u));
		}
	}
	return -1;
}
/*
 * A code point's GB18030 bytes (one, two or four, into zOut), or 0 for none:
 * the two-byte cells first, then the BMP's four-byte runs, then the planes
 * past it from 90308130 on.
 */
PH7_PRIVATE int PH7_Gb18030Encode(sxu32 cp,unsigned char *zOut)
{
	int iLead,iTrail;
	sxi32 idx;
	if( cp < 0x80 ){
		zOut[0] = (unsigned char)cp;
		return 1;
	}
	if( PH7_Gb18030TwoFromUni(cp,&iLead,&iTrail) ){
		zOut[0] = (unsigned char)iLead;
		zOut[1] = (unsigned char)iTrail;
		return 2;
	}
	if( cp >= 0x10000 && cp <= 0x10FFFF ){
		idx = (sxi32)(cp - 0x10000 + (0x90 - 0x81) * 12600);
	}else{
		idx = cp <= 0xFFFF ? PH7_Gb18030UniToFour(cp) : -1;
	}
	if( idx < 0 ){
		return 0;
	}
	zOut[0] = (unsigned char)(0x81 + idx / 12600);
	zOut[1] = (unsigned char)(0x30 + (idx % 12600) / 1260);
	zOut[2] = (unsigned char)(0x81 + (idx % 1260) / 10);
	zOut[3] = (unsigned char)(0x30 + idx % 10);
	return 4;
}
/*
 * glibc's CP932 (builtin_cp932.h): the cells of its extension leads, the JIS
 * X 0208 cells it reads as other characters, and the characters it writes
 * into a cell that reads back as another.
 */
static const unsigned char aCp932ExtLead[6] = { 0x87,0xED,0xEE,0xFA,0xFB,0xFC };
/* The character of extension cell l,t, or 0 (none, or l no extension lead). */
PH7_PRIVATE sxu32 PH7_Cp932ExtToUni(int iLead,int iTrail)
{
	int i;
	if( iTrail < 0x40 || iTrail > 0xFC || iTrail == 0x7F ){
		return 0;
	}
	for( i = 0 ; i < 6 ; i++ ){
		if( aCp932ExtLead[i] == iLead ){
			return aCp932Ext[i * 188 + (iTrail <= 0x7E ? iTrail - 0x40 : iTrail - 0x41)];
		}
	}
	return 0;
}
/* The trail of the cell of extension lead aCp932ExtLead[iRow] carrying cp. */
static int Cp932ExtRowFind(int iRow,sxu32 cp,int *piTrail)
{
	const sxu16 *pRow = &aCp932Ext[iRow * 188];
	int c;
	if( cp == 0 || cp > 0xFFFF ){
		return 0;
	}
	for( c = 0 ; c < 188 ; c++ ){
		if( pRow[c] == cp ){
			*piTrail = c < 0x3F ? 0x40 + c : 0x41 + c;
			return 1;
		}
	}
	return 0;
}
/* ...and the cell a character is written into: row 13 first, then IBM's
 * extensions, then NEC's copy of them. */
PH7_PRIVATE int PH7_Cp932ExtFromUni(sxu32 cp,int *piLead,int *piTrail)
{
	static const unsigned char aOrder[6] = { 0,3,4,5,1,2 };
	int i;
	for( i = 0 ; i < 6 ; i++ ){
		if( Cp932ExtRowFind(aOrder[i],cp,piTrail) ){
			*piLead = aCp932ExtLead[aOrder[i]];
			return 1;
		}
	}
	return 0;
}
/* The cell of NEC's row 13 (CP932's lead 0x87) carrying cp, as its column. */
PH7_PRIVATE int PH7_NecRow13FromUni(sxu32 cp,int *piCol)
{
	int iTrail;
	if( !Cp932ExtRowFind(0,cp,&iTrail) ){
		return 0;
	}
	*piCol = iTrail <= 0x7E ? iTrail - 0x40 : iTrail - 0x41;
	return 1;
}
/*
 * glibc's EUC-JP-MS (builtin_eucjpms.h): IBM's extensions in 0x8FF3F3.. by
 * position k.
 */
PH7_PRIVATE sxu32 PH7_EucJpMsIbmToUni(int k)
{
	return k >= 0 && k < 106 ? aEucJpMsIbm[k] : 0;
}
PH7_PRIVATE int PH7_EucJpMsIbmFromUni(sxu32 cp)
{
	int k;
	for( k = 0 ; k < 106 ; k++ ){
		if( aEucJpMsIbm[k] == cp ){
			return k;
		}
	}
	return -1;
}
/* The character CP932 reads in JIS X 0208 cell l,t in place of JIS's, or 0. */
PH7_PRIVATE sxu32 PH7_Cp932OverToUni(int iLead,int iTrail)
{
	int i,k = (iLead << 8) | iTrail;
	for( i = 0 ; i < PH7_CP932_NOVER ; i++ ){
		if( aCp932Over[2 * i] == k ){
			return aCp932Over[2 * i + 1];
		}
	}
	return 0;
}
/*
 * CP932 as a whole, for iconv() and mbstring alike: what lead/trail l,t reads
 * (0 for nothing -- a bad trail, a gap, a lead that is none), and the bytes a
 * character is written as (0 for none).
 */
static void Cp932SjisToJis(int l,int t,int *piRow,int *piCell)
{
	int k = (l <= 0x9F) ? (l - 0x81) * 2 : (l - 0xC1) * 2;
	if( t >= 0x9F ){
		*piRow = k + 2 + 0x20; *piCell = t - 0x9E + 0x20;
	}else{
		*piRow = k + 1 + 0x20; *piCell = t - (t <= 0x7E ? 0x3F : 0x40) + 0x20;
	}
}
PH7_PRIVATE sxu32 PH7_Cp932Cell(int l,int t)
{
	int iRow,iCell;
	sxu32 cp;
	if( t < 0x40 || t == 0x7F || t > 0xFC || l < 0x81 || (l > 0x9F && l < 0xE0) || l > 0xFC ){
		return 0;
	}
	if( l >= 0xF0 && l <= 0xF9 ){
		return 0xE000 + (sxu32)(l - 0xF0) * 188 + (sxu32)(t <= 0x7E ? t - 0x40 : t - 0x41);
	}
	if( l == 0x87 || l >= 0xED ){
		return PH7_Cp932ExtToUni(l,t);
	}
	cp = PH7_Cp932OverToUni(l,t);
	if( cp == 0 ){
		Cp932SjisToJis(l,t,&iRow,&iCell);
		cp = PH7_JisX0208ToUni(iRow,iCell);
	}
	return cp;
}
PH7_PRIVATE int PH7_Cp932Encode(sxu32 cp,unsigned char *zOut)
{
	int iLead,iTrail,iByte,iRow,iCell;
	if( cp < 0x80 || cp == 0xA5 || cp == 0x203E ){
		/* the yen sign and the overline into ASCII's backslash and tilde */
		zOut[0] = (unsigned char)(cp == 0xA5 ? 0x5C : cp == 0x203E ? 0x7E : cp);
		return 1;
	}
	if( PH7_JisX0201KanaFromUni(cp,&iByte) ){
		zOut[0] = (unsigned char)iByte;
		return 1;
	}
	if( cp >= 0xE000 && cp <= 0xE757 ){
		int c = (int)(cp - 0xE000) % 188;
		iLead = 0xF0 + (int)(cp - 0xE000) / 188;
		iTrail = c < 0x3F ? 0x40 + c : 0x41 + c;
	}else if( !PH7_Cp932FixFromUni(cp,&iLead,&iTrail) ){
		/* a JIS X 0208 character into its cell unless CP932 reads it otherwise */
		int bJis = 0;
		if( PH7_JisX0208FromUni(cp,&iRow,&iCell) ){
			iRow -= 0x20;
			iCell -= 0x20;
			iLead = (iRow + 1) / 2 + (iRow <= 62 ? 0x80 : 0xC0);
			if( iRow & 1 ){
				iTrail = iCell + 0x3F >= 0x7F ? iCell + 0x40 : iCell + 0x3F;
			}else{
				iTrail = iCell + 0x9E;
			}
			bJis = PH7_Cp932OverToUni(iLead,iTrail) == 0;
		}
		if( !bJis && !PH7_Cp932ExtFromUni(cp,&iLead,&iTrail) ){
			return 0;
		}
	}
	zOut[0] = (unsigned char)iLead;
	zOut[1] = (unsigned char)iTrail;
	return 2;
}
/* CP51932, the EUC form of CP932: an EUC pair is read as the Shift_JIS cell of
 * the same JIS row and cell -- which brings NEC's row 13 and NEC's copy of the
 * IBM extensions (EUC rows 0xF9..0xFC) and nothing past them. */
PH7_PRIVATE sxu32 PH7_Cp51932Cell(int l,int t)
{
	int iRow = l - 0xA0,iCell = t - 0xA0,sl,st;
	if( l < 0xA1 || l > 0xFE || t < 0xA1 || t > 0xFE ){
		return 0;
	}
	sl = (iRow + 1) / 2 + (iRow <= 62 ? 0x80 : 0xC0);
	if( iRow & 1 ){
		st = iCell + 0x3F >= 0x7F ? iCell + 0x40 : iCell + 0x3F;
	}else{
		st = iCell + 0x9E;
	}
	return PH7_Cp932Cell(sl,st);
}
/* ...and the EUC pair of a character in NEC's copy of the IBM extensions. */
PH7_PRIVATE int PH7_Cp51932NecIbmFromUni(sxu32 cp,int *piLead,int *piTrail)
{
	int r,iTrail,iRow,iCell;
	for( r = 1 ; r <= 2 ; r++ ){
		if( Cp932ExtRowFind(r,cp,&iTrail) ){
			Cp932SjisToJis(aCp932ExtLead[r],iTrail,&iRow,&iCell);
			*piLead = iRow | 0x80;
			*piTrail = iCell | 0x80;
			return 1;
		}
	}
	return 0;
}
/*
 * glibc's EUC-JP-MS whole: what a two-byte and a three-byte (0x8F) cell read,
 * 0 for nothing, and the bytes a character is written as (0 for none).
 */
PH7_PRIVATE sxu32 PH7_EucJpMsCell2(int l,int t)
{
	int iRow,iCell,sl,st;
	sxu32 cp;
	if( l < 0xA1 || l > 0xFE || t < 0xA1 || t > 0xFE ){
		return 0;
	}
	if( l >= 0xF5 ){
		return 0xE000 + (sxu32)(l - 0xF5) * 94 + (sxu32)(t - 0xA1);
	}
	if( l == 0xAD ){
		return PH7_Cp932ExtToUni(0x87,t - 0xA1 < 0x3F ? t - 0xA1 + 0x40 : t - 0xA1 + 0x41);
	}
	iRow = l - 0xA0; iCell = t - 0xA0;
	sl = (iRow + 1) / 2 + (iRow <= 62 ? 0x80 : 0xC0);
	st = (iRow & 1) ? (iCell + 0x3F >= 0x7F ? iCell + 0x40 : iCell + 0x3F) : iCell + 0x9E;
	cp = PH7_Cp932OverToUni(sl,st);
	return cp ? cp : PH7_JisX0208ToUni(l - 0x80,t - 0x80);
}
PH7_PRIVATE sxu32 PH7_EucJpMsCell3(int t,int b)
{
	if( t < 0xA1 || t > 0xFE || b < 0xA1 || b > 0xFE ){
		return 0;
	}
	if( t >= 0xF5 ){
		return 0xE3AC + (sxu32)(t - 0xF5) * 94 + (sxu32)(b - 0xA1);
	}
	if( (t == 0xF3 && b >= 0xF3) || t == 0xF4 ){
		return PH7_EucJpMsIbmToUni((t - 0xF3) * 94 + b - 0xA1 - 0x52);
	}
	if( t == 0xA2 && b == 0xC3 ){
		return 0xFFE4;
	}
	return PH7_JisX0212ToUni(t - 0x80,b - 0x80);
}
PH7_PRIVATE int PH7_EucJpMsEncode(sxu32 cp,unsigned char *zOut)
{
	/* EUC-JP's single bytes; CP932's readings of the JIS X 0208 cells and its
	 * one-way encodes, then JIS X 0208, NEC's row 13, JIS X 0212 and IBM's
	 * extensions, in that order */
	int iRow,iCell,iByte,iLead,iTrail,k,n = 0;
	if( cp < 0x80 || cp == 0xA5 || cp == 0x203E || (cp >= 0x80 && cp <= 0x9F && cp != 0x8E && cp != 0x8F) ){
		zOut[0] = (unsigned char)(cp == 0xA5 ? 0x5C : cp == 0x203E ? 0x7E : cp);
		return 1;
	}
	if( PH7_JisX0201KanaFromUni(cp,&iByte) ){
		zOut[0] = 0x8E;
		zOut[1] = (unsigned char)iByte;
		return 2;
	}
	if( cp == 0xA6 || cp == 0xFFE4 ){
		zOut[0] = 0x8F; zOut[1] = 0xA2; zOut[2] = 0xC3;
		return 3;
	}
	if( cp >= 0xE000 && cp <= 0xE757 ){
		k = (int)(cp - 0xE000);
		if( k >= 940 ){
			zOut[n++] = 0x8F;
			k -= 940;
		}
		zOut[n++] = (unsigned char)(0xF5 + k / 94);
		zOut[n++] = (unsigned char)(0xA1 + k % 94);
		return n;
	}
	if( PH7_Cp932FixFromUni(cp,&iLead,&iTrail) ){
		Cp932SjisToJis(iLead,iTrail,&iRow,&iCell);
	}else if( !PH7_JisX0208FromUni(cp,&iRow,&iCell) ){
		if( PH7_NecRow13FromUni(cp,&k) ){
			zOut[0] = 0xAD;
			zOut[1] = (unsigned char)(0xA1 + k);
			return 2;
		}
		if( PH7_JisX0212FromUni(cp,&iRow,&iCell) ){
			zOut[1] = (unsigned char)(iRow | 0x80);
			zOut[2] = (unsigned char)(iCell | 0x80);
		}else if( (k = PH7_EucJpMsIbmFromUni(cp)) >= 0 ){
			k += 0x52;
			zOut[1] = (unsigned char)(0xF3 + k / 94);
			zOut[2] = (unsigned char)(0xA1 + k % 94);
		}else{
			return 0;
		}
		zOut[0] = 0x8F;
		return 3;
	}
	zOut[0] = (unsigned char)(iRow | 0x80);
	zOut[1] = (unsigned char)(iCell | 0x80);
	return 2;
}
/* The cell of a character an override reads, or a one-way encode writes. */
PH7_PRIVATE int PH7_Cp932FixFromUni(sxu32 cp,int *piLead,int *piTrail)
{
	int i,k = 0;
	for( i = 0 ; i < PH7_CP932_NOVER && !k ; i++ ){
		if( aCp932Over[2 * i + 1] == cp ){
			k = aCp932Over[2 * i];
		}
	}
	for( i = 0 ; i < PH7_CP932_NONEWAY && !k ; i++ ){
		if( aCp932OneWay[2 * i] == cp ){
			k = aCp932OneWay[2 * i + 1];
		}
	}
	if( !k ){
		return 0;
	}
	*piLead = k >> 8;
	*piTrail = k & 0xFF;
	return 1;
}
/*
 * JIS X 0201's Roman set: ASCII with 0x5C and 0x7E carrying the yen sign and
 * the overline instead of the backslash and the tilde. Answers 0 for a byte
 * the set does not hold, which is every byte above 0x7F -- the katakana half
 * is a separate set reached through a separate shift, never through this one.
 */
PH7_PRIVATE sxu32 PH7_JisX0201RomanToUni(int c)
{
	if( c < 0 || c > 0x7F ){
		return 0;
	}
	if( c == 0x5C ){
		return 0x00A5;
	}
	if( c == 0x7E ){
		return 0x203E;
	}
	return (sxu32)c;
}
/* And back. 0x00A5 and 0x203E take the two moved cells; the backslash and the
 * tilde have no cell at all in this set, which is what makes a round trip
 * through it lossy in the direction people notice. */
PH7_PRIVATE int PH7_JisX0201RomanFromUni(sxu32 cp,int *piByte)
{
	if( cp == 0x00A5 ){
		*piByte = 0x5C;
		return 1;
	}
	if( cp == 0x203E ){
		*piByte = 0x7E;
		return 1;
	}
	if( cp <= 0x7F && cp != 0x5C && cp != 0x7E ){
		*piByte = (int)cp;
		return 1;
	}
	return 0;
}
/*
 * JIS X 0201's katakana set: the halfwidth forms, contiguous in both, so the
 * mapping is arithmetic in both directions. The byte numbering here is the
 * 0xA1..0xDF one every framing uses, not the 0x21..0x5F the standard writes.
 */
PH7_PRIVATE sxu32 PH7_JisX0201KanaToUni(int c)
{
	if( c < 0xA1 || c > 0xDF ){
		return 0;
	}
	return (sxu32)(0xFF61 + (c - 0xA1));
}
PH7_PRIVATE int PH7_JisX0201KanaFromUni(sxu32 cp,int *piByte)
{
	if( cp < 0xFF61 || cp > 0xFF9F ){
		return 0;
	}
	*piByte = (int)(0xA1 + (cp - 0xFF61));
	return 1;
}

#endif /* PH7_ENABLE_JIS && !PH7_DISABLE_BUILTIN_FUNC */
