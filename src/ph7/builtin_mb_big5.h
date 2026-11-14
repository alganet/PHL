/**
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * php's mbstring BIG-5 and CP950. GENERATED -- do not hand-edit; re-cut it
 * with `XDEBUG_MODE=off php build-aux/gen_mb_big5.php`.
 *
 * aMbBig5Run / aMbCp950Run: index, length, first code point (0: none) over
 * the cell index (lead - 0x81) * 157 + column, in index order -- BIG-5's
 * against glibc's table, CP950's against BIG-5's. aMbBig5Exc / aMbCp950Exc:
 * code point and the bytes written for it (0: none), where the encode the
 * runs imply is not php's.
 */
#define PH7_MB_BIG5_NRUN  30
#define PH7_MB_BIG5_NEXC  0
static const sxu16 aMbBig5Run[PH7_MB_BIG5_NRUN * 3] = {
	5029,1,0x2022,5038,1,0xFF64,5050,1,0x0000,5120,1,0x203E,5121,1,0x0000,5123,1,0x0000,
	5153,1,0x223C,5168,1,0x2641,5169,1,0x2609,5180,2,0x0000,5182,1,0xFF0F,5183,1,0xFF3C,
	5187,2,0x00A2,5287,1,0x0000,5289,1,0x0000,5465,1,0x0000,10896,1,0x30FE,10897,2,0x309D,
	10899,1,0x3005,10900,83,0x3041,10983,86,0x30A1,11069,2,0x0414,11071,1,0x0401,11072,7,0x0416,
	11079,19,0x0423,11098,1,0x0451,11099,26,0x0436,11125,10,0x2460,11135,10,0x2474,11145,159,0x0000,
};
static const sxu16 aMbBig5Exc[PH7_MB_BIG5_NEXC * 2 + 2] = {
	0,0
};
#define PH7_MB_CP950_NRUN  20
#define PH7_MB_CP950_NEXC  0
static const sxu16 aMbCp950Run[PH7_MB_CP950_NRUN * 3] = {
	0,2041,0xEEB8,2041,2983,0xE311,5029,1,0x2027,5038,1,0xFE51,5050,1,0x2574,5120,1,0x00AF,
	5121,1,0xFFE3,5123,1,0x02CD,5153,1,0xFF5E,5168,1,0x2295,5169,1,0x2299,5180,1,0xFF0F,
	5181,1,0xFF3C,5182,1,0x2215,5183,1,0xFE68,5187,2,0xFFE0,5287,1,0x5341,5289,1,0x5345,
	10896,408,0xF6B1,18997,785,0xE000,
};
static const sxu16 aMbCp950Exc[PH7_MB_CP950_NEXC * 2 + 2] = {
	0,0
};
