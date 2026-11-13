/**
 * SPDX-FileCopyrightText: 2015-2019 NGINX, Inc.
 * SPDX-FileCopyrightText: 2019-2025 F5, Inc.
 * SPDX-FileCopyrightText: 2015-2021 Igor Sysoev
 * SPDX-FileCopyrightText: 2017-2025 Dmitry Volyntsev
 * SPDX-FileCopyrightText: 2019-2022 Alexander Borisov
 * SPDX-FileCopyrightText: 2022-2025 Vadim Zhestikov
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (C) 2015-2019 NGINX, Inc.
 * Copyright (C) 2019-2025 F5, Inc.
 * Copyright (C) 2015-2021 Igor Sysoev
 * Copyright (C) 2017-2025 Dmitry Volyntsev
 * Copyright (C) 2019-2022 Alexander Borisov
 * Copyright (C) 2022-2025 Vadim Zhestikov
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */
/*
 * lexbor's two number conversions, ported step for step: lexbor_strtod_internal
 * (core/strtod.c) and lexbor_dtoa (core/dtoa.c), with the diy-fp arithmetic and
 * the cached powers of ten they share (core/diyfp.[ch]) -- lexbor's own
 * versions of NGINX NJS's, after Loitsch, "Printing floating-point numbers
 * quickly and accurately with integers" (2010).
 *
 * php's CSS selector engine is lexbor, and a selector it refuses names the
 * token it stopped on: a number token goes through BOTH of these on the way
 * into that sentence. Neither is exact, and the inexactness is php's output:
 * the strtod is the diy-fp fast path with no big-number correction, so it can
 * land one unit in the last place off (`0.30000000000000004` reads back as
 * 0.30000000000000007), and the dtoa is plain Grisu2, which is not always the
 * shortest form and is handed infinity's bits unguarded (`1e400` prints as
 * 1.797693134862316e+308). That is why these are ported rather than
 * re-derived from libc's strtod and a shortest-digits printer.
 */
#include "ph7int.h"
#ifdef PH7_ENABLE_LIBXML
#include <stdint.h>
#include <math.h>
#include <string.h>

typedef struct {
	uint64_t significand;
	int exp;
} lxb_diyfp;

#define LXB_U64_HL(h,l)          (((uint64_t)(h) << 32) + (l))
#define LXB_DBL_SIGNIFICAND_SIZE 52
#define LXB_DBL_EXPONENT_BIAS    (0x3FF + LXB_DBL_SIGNIFICAND_SIZE)
#define LXB_DBL_EXPONENT_MIN     (-LXB_DBL_EXPONENT_BIAS)
#define LXB_DBL_EXPONENT_MAX     (0x7FF - LXB_DBL_EXPONENT_BIAS)
#define LXB_DBL_EXPONENT_DENORMAL (-LXB_DBL_EXPONENT_BIAS + 1)
#define LXB_DBL_SIGNIFICAND_MASK LXB_U64_HL(0x000FFFFF,0xFFFFFFFF)
#define LXB_DBL_HIDDEN_BIT       LXB_U64_HL(0x00100000,0x00000000)
#define LXB_DBL_EXPONENT_MASK    LXB_U64_HL(0x7FF00000,0x00000000)
#define LXB_DIYFP_SIGNIFICAND_SIZE 64
#define LXB_SIGNIFICAND_SIZE     53
#define LXB_SIGNIFICAND_SHIFT    (LXB_DIYFP_SIGNIFICAND_SIZE - LXB_DBL_SIGNIFICAND_SIZE)
#define LXB_DECIMAL_EXPONENT_OFF 348
#define LXB_DECIMAL_EXPONENT_MIN (-348)
#define LXB_DECIMAL_EXPONENT_DIST 8

static lxb_diyfp LxbDiyfp(uint64_t s,int e)
{
	lxb_diyfp r;
	r.significand = s;
	r.exp = e;
	return r;
}

/* ----- diyfp.c: the cached powers of ten ----- */

static const struct {
	uint64_t significand;
	short bin_exp;
	short dec_exp;
} aLxbCachedPowers[] = {
	{ LXB_U64_HL(0xfa8fd5a0,0x081c0288), -1220, -348 },
	{ LXB_U64_HL(0xbaaee17f,0xa23ebf76), -1193, -340 },
	{ LXB_U64_HL(0x8b16fb20,0x3055ac76), -1166, -332 },
	{ LXB_U64_HL(0xcf42894a,0x5dce35ea), -1140, -324 },
	{ LXB_U64_HL(0x9a6bb0aa,0x55653b2d), -1113, -316 },
	{ LXB_U64_HL(0xe61acf03,0x3d1a45df), -1087, -308 },
	{ LXB_U64_HL(0xab70fe17,0xc79ac6ca), -1060, -300 },
	{ LXB_U64_HL(0xff77b1fc,0xbebcdc4f), -1034, -292 },
	{ LXB_U64_HL(0xbe5691ef,0x416bd60c), -1007, -284 },
	{ LXB_U64_HL(0x8dd01fad,0x907ffc3c),  -980, -276 },
	{ LXB_U64_HL(0xd3515c28,0x31559a83),  -954, -268 },
	{ LXB_U64_HL(0x9d71ac8f,0xada6c9b5),  -927, -260 },
	{ LXB_U64_HL(0xea9c2277,0x23ee8bcb),  -901, -252 },
	{ LXB_U64_HL(0xaecc4991,0x4078536d),  -874, -244 },
	{ LXB_U64_HL(0x823c1279,0x5db6ce57),  -847, -236 },
	{ LXB_U64_HL(0xc2109436,0x4dfb5637),  -821, -228 },
	{ LXB_U64_HL(0x9096ea6f,0x3848984f),  -794, -220 },
	{ LXB_U64_HL(0xd77485cb,0x25823ac7),  -768, -212 },
	{ LXB_U64_HL(0xa086cfcd,0x97bf97f4),  -741, -204 },
	{ LXB_U64_HL(0xef340a98,0x172aace5),  -715, -196 },
	{ LXB_U64_HL(0xb23867fb,0x2a35b28e),  -688, -188 },
	{ LXB_U64_HL(0x84c8d4df,0xd2c63f3b),  -661, -180 },
	{ LXB_U64_HL(0xc5dd4427,0x1ad3cdba),  -635, -172 },
	{ LXB_U64_HL(0x936b9fce,0xbb25c996),  -608, -164 },
	{ LXB_U64_HL(0xdbac6c24,0x7d62a584),  -582, -156 },
	{ LXB_U64_HL(0xa3ab6658,0x0d5fdaf6),  -555, -148 },
	{ LXB_U64_HL(0xf3e2f893,0xdec3f126),  -529, -140 },
	{ LXB_U64_HL(0xb5b5ada8,0xaaff80b8),  -502, -132 },
	{ LXB_U64_HL(0x87625f05,0x6c7c4a8b),  -475, -124 },
	{ LXB_U64_HL(0xc9bcff60,0x34c13053),  -449, -116 },
	{ LXB_U64_HL(0x964e858c,0x91ba2655),  -422, -108 },
	{ LXB_U64_HL(0xdff97724,0x70297ebd),  -396, -100 },
	{ LXB_U64_HL(0xa6dfbd9f,0xb8e5b88f),  -369,  -92 },
	{ LXB_U64_HL(0xf8a95fcf,0x88747d94),  -343,  -84 },
	{ LXB_U64_HL(0xb9447093,0x8fa89bcf),  -316,  -76 },
	{ LXB_U64_HL(0x8a08f0f8,0xbf0f156b),  -289,  -68 },
	{ LXB_U64_HL(0xcdb02555,0x653131b6),  -263,  -60 },
	{ LXB_U64_HL(0x993fe2c6,0xd07b7fac),  -236,  -52 },
	{ LXB_U64_HL(0xe45c10c4,0x2a2b3b06),  -210,  -44 },
	{ LXB_U64_HL(0xaa242499,0x697392d3),  -183,  -36 },
	{ LXB_U64_HL(0xfd87b5f2,0x8300ca0e),  -157,  -28 },
	{ LXB_U64_HL(0xbce50864,0x92111aeb),  -130,  -20 },
	{ LXB_U64_HL(0x8cbccc09,0x6f5088cc),  -103,  -12 },
	{ LXB_U64_HL(0xd1b71758,0xe219652c),   -77,   -4 },
	{ LXB_U64_HL(0x9c400000,0x00000000),   -50,    4 },
	{ LXB_U64_HL(0xe8d4a510,0x00000000),   -24,   12 },
	{ LXB_U64_HL(0xad78ebc5,0xac620000),     3,   20 },
	{ LXB_U64_HL(0x813f3978,0xf8940984),    30,   28 },
	{ LXB_U64_HL(0xc097ce7b,0xc90715b3),    56,   36 },
	{ LXB_U64_HL(0x8f7e32ce,0x7bea5c70),    83,   44 },
	{ LXB_U64_HL(0xd5d238a4,0xabe98068),   109,   52 },
	{ LXB_U64_HL(0x9f4f2726,0x179a2245),   136,   60 },
	{ LXB_U64_HL(0xed63a231,0xd4c4fb27),   162,   68 },
	{ LXB_U64_HL(0xb0de6538,0x8cc8ada8),   189,   76 },
	{ LXB_U64_HL(0x83c7088e,0x1aab65db),   216,   84 },
	{ LXB_U64_HL(0xc45d1df9,0x42711d9a),   242,   92 },
	{ LXB_U64_HL(0x924d692c,0xa61be758),   269,  100 },
	{ LXB_U64_HL(0xda01ee64,0x1a708dea),   295,  108 },
	{ LXB_U64_HL(0xa26da399,0x9aef774a),   322,  116 },
	{ LXB_U64_HL(0xf209787b,0xb47d6b85),   348,  124 },
	{ LXB_U64_HL(0xb454e4a1,0x79dd1877),   375,  132 },
	{ LXB_U64_HL(0x865b8692,0x5b9bc5c2),   402,  140 },
	{ LXB_U64_HL(0xc83553c5,0xc8965d3d),   428,  148 },
	{ LXB_U64_HL(0x952ab45c,0xfa97a0b3),   455,  156 },
	{ LXB_U64_HL(0xde469fbd,0x99a05fe3),   481,  164 },
	{ LXB_U64_HL(0xa59bc234,0xdb398c25),   508,  172 },
	{ LXB_U64_HL(0xf6c69a72,0xa3989f5c),   534,  180 },
	{ LXB_U64_HL(0xb7dcbf53,0x54e9bece),   561,  188 },
	{ LXB_U64_HL(0x88fcf317,0xf22241e2),   588,  196 },
	{ LXB_U64_HL(0xcc20ce9b,0xd35c78a5),   614,  204 },
	{ LXB_U64_HL(0x98165af3,0x7b2153df),   641,  212 },
	{ LXB_U64_HL(0xe2a0b5dc,0x971f303a),   667,  220 },
	{ LXB_U64_HL(0xa8d9d153,0x5ce3b396),   694,  228 },
	{ LXB_U64_HL(0xfb9b7cd9,0xa4a7443c),   720,  236 },
	{ LXB_U64_HL(0xbb764c4c,0xa7a44410),   747,  244 },
	{ LXB_U64_HL(0x8bab8eef,0xb6409c1a),   774,  252 },
	{ LXB_U64_HL(0xd01fef10,0xa657842c),   800,  260 },
	{ LXB_U64_HL(0x9b10a4e5,0xe9913129),   827,  268 },
	{ LXB_U64_HL(0xe7109bfb,0xa19c0c9d),   853,  276 },
	{ LXB_U64_HL(0xac2820d9,0x623bf429),   880,  284 },
	{ LXB_U64_HL(0x80444b5e,0x7aa7cf85),   907,  292 },
	{ LXB_U64_HL(0xbf21e440,0x03acdd2d),   933,  300 },
	{ LXB_U64_HL(0x8e679c2f,0x5e44ff8f),   960,  308 },
	{ LXB_U64_HL(0xd433179d,0x9c8cb841),   986,  316 },
	{ LXB_U64_HL(0x9e19db92,0xb4e31ba9),  1013,  324 },
	{ LXB_U64_HL(0xeb96bf6e,0xbadf77d9),  1039,  332 },
	{ LXB_U64_HL(0xaf87023b,0x9bf0ee6b),  1066,  340 },
};

static lxb_diyfp LxbCachedPowerDec(int exp,int *pDecExp)
{
	unsigned int idx = (unsigned int)(exp + LXB_DECIMAL_EXPONENT_OFF) / LXB_DECIMAL_EXPONENT_DIST;
	*pDecExp = aLxbCachedPowers[idx].dec_exp;
	return LxbDiyfp(aLxbCachedPowers[idx].significand,aLxbCachedPowers[idx].bin_exp);
}
static lxb_diyfp LxbCachedPowerBin(int exp,int *pDecExp)
{
	int k = (int)ceil((-61 - exp) * 0.30102999566398114) + LXB_DECIMAL_EXPONENT_OFF - 1;
	unsigned int idx = (unsigned)(k >> 3) + 1;
	*pDecExp = -(LXB_DECIMAL_EXPONENT_MIN + (int)(idx << 3));
	return LxbDiyfp(aLxbCachedPowers[idx].significand,aLxbCachedPowers[idx].bin_exp);
}

/* ----- diyfp.h: the arithmetic ----- */

static int LxbLeadingZeros64(uint64_t x)
{
	int n = 0;
	if( x == 0 ){
		return 64;
	}
	while( (x & LXB_U64_HL(0x80000000,0)) == 0 ){
		n++;
		x <<= 1;
	}
	return n;
}
static lxb_diyfp LxbDiyfpFromD(double d)
{
	union { double d; uint64_t u; } u;
	int biased;
	uint64_t s;
	u.d = d;
	biased = (int)((u.u & LXB_DBL_EXPONENT_MASK) >> LXB_DBL_SIGNIFICAND_SIZE);
	s = u.u & LXB_DBL_SIGNIFICAND_MASK;
	if( biased != 0 ){
		return LxbDiyfp(s + LXB_DBL_HIDDEN_BIT,biased - LXB_DBL_EXPONENT_BIAS);
	}
	return LxbDiyfp(s,LXB_DBL_EXPONENT_MIN + 1);
}
static double LxbDiyfpToD(lxb_diyfp v)
{
	union { double d; uint64_t u; } u;
	int exp = v.exp;
	uint64_t s = v.significand,biased;
	while( s > LXB_DBL_HIDDEN_BIT + LXB_DBL_SIGNIFICAND_MASK ){
		s >>= 1;
		exp++;
	}
	if( exp >= LXB_DBL_EXPONENT_MAX ){
		return INFINITY;
	}
	if( exp < LXB_DBL_EXPONENT_DENORMAL ){
		return 0.0;
	}
	while( exp > LXB_DBL_EXPONENT_DENORMAL && (s & LXB_DBL_HIDDEN_BIT) == 0 ){
		s <<= 1;
		exp--;
	}
	if( exp == LXB_DBL_EXPONENT_DENORMAL && (s & LXB_DBL_HIDDEN_BIT) == 0 ){
		biased = 0;
	}else{
		biased = (uint64_t)(exp + LXB_DBL_EXPONENT_BIAS);
	}
	u.u = (s & LXB_DBL_SIGNIFICAND_MASK) | (biased << LXB_DBL_SIGNIFICAND_SIZE);
	return u.d;
}
static lxb_diyfp LxbShl(lxb_diyfp v,unsigned shift)
{
	return LxbDiyfp(v.significand << shift,v.exp - (int)shift);
}
static lxb_diyfp LxbShr(lxb_diyfp v,unsigned shift)
{
	return LxbDiyfp(v.significand >> shift,v.exp + (int)shift);
}
static lxb_diyfp LxbSub(lxb_diyfp a,lxb_diyfp b)
{
	return LxbDiyfp(a.significand - b.significand,a.exp);
}
/* The portable 64x64 product (lexbor's no-int128 branch): rounded on bit 63
 * of the low half -- which the int128 branch also does, so both agree. */
static lxb_diyfp LxbMul(lxb_diyfp lhs,lxb_diyfp rhs)
{
	uint64_t a = lhs.significand >> 32,b = lhs.significand & 0xffffffff;
	uint64_t c = rhs.significand >> 32,d = rhs.significand & 0xffffffff;
	uint64_t ac = a * c,bc = b * c,ad = a * d,bd = b * d,tmp;
	tmp = (bd >> 32) + (ad & 0xffffffff) + (bc & 0xffffffff);
	tmp += (uint64_t)1 << 31;
	return LxbDiyfp(ac + (ad >> 32) + (bc >> 32) + (tmp >> 32),lhs.exp + rhs.exp + 64);
}
static lxb_diyfp LxbNormalize(lxb_diyfp v)
{
	return LxbShl(v,(unsigned)LxbLeadingZeros64(v.significand));
}

/* ----- strtod.c ----- */

#define LXB_DECIMAL_POWER_MAX 309
#define LXB_DECIMAL_POWER_MIN (-324)
#define LXB_UINT64_DECIMAL_DIGITS_MAX 19
#define LXB_DENOM_LOG 3
#define LXB_DENOM (1 << LXB_DENOM_LOG)

static lxb_diyfp LxbAdjustPow10(int exp)
{
	switch( exp ){
	case 1: return LxbDiyfp(LXB_U64_HL(0xa0000000,0),-60);
	case 2: return LxbDiyfp(LXB_U64_HL(0xc8000000,0),-57);
	case 3: return LxbDiyfp(LXB_U64_HL(0xfa000000,0),-54);
	case 4: return LxbDiyfp(LXB_U64_HL(0x9c400000,0),-50);
	case 5: return LxbDiyfp(LXB_U64_HL(0xc3500000,0),-47);
	case 6: return LxbDiyfp(LXB_U64_HL(0xf4240000,0),-44);
	case 7: return LxbDiyfp(LXB_U64_HL(0x98968000,0),-40);
	default: return LxbDiyfp(0,0);
	}
}
static int LxbSgndSize(int order)
{
	if( order >= (LXB_DBL_EXPONENT_DENORMAL + LXB_SIGNIFICAND_SIZE) ){
		return LXB_SIGNIFICAND_SIZE;
	}
	if( order <= LXB_DBL_EXPONENT_DENORMAL ){
		return 0;
	}
	return order - LXB_DBL_EXPONENT_DENORMAL;
}
static double LxbDiyfpStrtod(const unsigned char *zStart,size_t nLen,int exp)
{
	int magnitude,prec_digits,remaining,dec_exp,adj_exp,orig_e,shift;
	int64_t error;
	uint64_t prec_bits,half_way,value_s = 0;
	lxb_diyfp value,pow,adj_pow,rounded;
	const unsigned char *p = zStart,*e = zStart + nLen;
	size_t nRead;
	/* read as many digits as fit a uint64, rounding on the next one */
	while( p < e && value_s <= (UINT64_MAX / 10 - 1) ){
		value_s = 10 * value_s + (uint64_t)(*p++ - '0');
	}
	nRead = (size_t)(p - zStart);
	if( nLen != nRead && zStart[nRead] >= '5' ){
		value_s++;
	}
	remaining = (int)(nLen - nRead);
	value = LxbDiyfp(value_s,0);
	exp += remaining;
	error = (remaining == 0 ? 0 : LXB_DENOM / 2);
	orig_e = value.exp;
	value = LxbNormalize(value);
	error <<= orig_e - value.exp;
	if( exp < LXB_DECIMAL_EXPONENT_MIN ){
		return 0.0;
	}
	pow = LxbCachedPowerDec(exp,&dec_exp);
	if( dec_exp != exp ){
		adj_exp = exp - dec_exp;
		adj_pow = LxbAdjustPow10(exp - dec_exp);
		value = LxbMul(value,adj_pow);
		if( LXB_UINT64_DECIMAL_DIGITS_MAX - (int)nLen < adj_exp ){
			error += LXB_DENOM / 2;
		}
	}
	value = LxbMul(value,pow);
	error += LXB_DENOM + (error != 0 ? 1 : 0);
	orig_e = value.exp;
	value = LxbNormalize(value);
	error <<= orig_e - value.exp;
	magnitude = LXB_DIYFP_SIGNIFICAND_SIZE + value.exp;
	prec_digits = LXB_DIYFP_SIGNIFICAND_SIZE - LxbSgndSize(magnitude);
	if( prec_digits + LXB_DENOM_LOG >= LXB_DIYFP_SIGNIFICAND_SIZE ){
		shift = prec_digits + LXB_DENOM_LOG - LXB_DIYFP_SIGNIFICAND_SIZE + 1;
		value = LxbShr(value,(unsigned)shift);
		error = (error >> shift) + 1 + LXB_DENOM;
		prec_digits -= shift;
	}
	prec_bits = value.significand & (((uint64_t)1 << prec_digits) - 1);
	prec_bits *= LXB_DENOM;
	half_way = (uint64_t)1 << (prec_digits - 1);
	half_way *= LXB_DENOM;
	rounded = LxbShr(value,(unsigned)prec_digits);
	if( prec_bits >= half_way + (uint64_t)error ){
		rounded.significand++;
	}
	return LxbDiyfpToD(rounded);
}
/*
 * lexbor_strtod_internal: zDigits holds ONLY decimal digits (the tokenizer
 * strips the point and counts the fraction into exp), the value being
 * zDigits x 10^exp.
 */
PH7_PRIVATE double PH7_LexborStrtod(const unsigned char *zDigits,size_t nLen,int exp)
{
	const unsigned char *p = zDigits,*e = zDigits + nLen,*b;
	size_t left,right;
	while( p < e ){
		if( *p != '0' ){
			zDigits = p;
			break;
		}
		p++;
	}
	left = (size_t)(e - p);
	if( left == 0 ){
		return 0.0;   /* all zeros (lexbor's arithmetic reaches 0 too) */
	}
	b = zDigits;
	p = b + left - 1;
	while( p > b ){
		if( *p != '0' ){
			break;
		}
		p--;
	}
	right = (size_t)(p - b + 1);
	nLen = right;
	if( nLen == 0 ){
		return 0.0;
	}
	exp += (int)(left - right);
	if( exp + (int)nLen - 1 >= LXB_DECIMAL_POWER_MAX ){
		return INFINITY;
	}
	if( exp + (int)nLen <= LXB_DECIMAL_POWER_MIN ){
		return 0.0;
	}
	return LxbDiyfpStrtod(zDigits,nLen,exp);
}

/* ----- dtoa.c: Grisu2 and the ECMAScript layout ----- */

static void LxbGrisu2Round(char *zStart,size_t nLen,uint64_t delta,uint64_t rest,
	uint64_t ten_kappa,uint64_t wp_w)
{
	while( rest < wp_w && delta - rest >= ten_kappa
	    && (rest + ten_kappa < wp_w || wp_w - rest > rest + ten_kappa - wp_w) ){
		zStart[nLen - 1]--;
		rest += ten_kappa;
	}
}
static int LxbDecCount(uint32_t n)
{
	if( n < 10 ) return 1;
	if( n < 100 ) return 2;
	if( n < 1000 ) return 3;
	if( n < 10000 ) return 4;
	if( n < 100000 ) return 5;
	if( n < 1000000 ) return 6;
	if( n < 10000000 ) return 7;
	if( n < 100000000 ) return 8;
	if( n < 1000000000 ) return 9;
	return 10;
}
static size_t LxbGrisu2Gen(lxb_diyfp W,lxb_diyfp Mp,uint64_t delta,char *zBegin,
	char *zEnd,int *pDecExp)
{
	static const uint64_t aPow10[] = {
		1,10,100,1000,10000,100000,1000000,10000000,100000000,1000000000
	};
	int kappa;
	char c,*p;
	uint32_t p1,d = 0;
	uint64_t p2,tmp;
	lxb_diyfp one,wp_w;
	wp_w = LxbSub(Mp,W);
	one = LxbDiyfp((uint64_t)1 << -Mp.exp,Mp.exp);
	p1 = (uint32_t)(Mp.significand >> -one.exp);
	p2 = Mp.significand & (one.significand - 1);
	p = zBegin;
	kappa = LxbDecCount(p1);
	while( kappa > 0 ){
		switch( kappa ){
		case 10: d = p1 / 1000000000; p1 %= 1000000000; break;
		case  9: d = p1 /  100000000; p1 %=  100000000; break;
		case  8: d = p1 /   10000000; p1 %=   10000000; break;
		case  7: d = p1 /    1000000; p1 %=    1000000; break;
		case  6: d = p1 /     100000; p1 %=     100000; break;
		case  5: d = p1 /      10000; p1 %=      10000; break;
		case  4: d = p1 /       1000; p1 %=       1000; break;
		case  3: d = p1 /        100; p1 %=        100; break;
		case  2: d = p1 /         10; p1 %=         10; break;
		case  1: d = p1;              p1 =           0; break;
		default: return 0;
		}
		if( d != 0 || p != zBegin ){
			*p = (char)('0' + d);
			p += 1;
			if( p == zEnd ){
				return (size_t)(p - zBegin);
			}
		}
		kappa--;
		tmp = ((uint64_t)p1 << -one.exp) + p2;
		if( tmp <= delta ){
			*pDecExp += kappa;
			LxbGrisu2Round(zBegin,(size_t)(p - zBegin),delta,tmp,
				aPow10[kappa] << -one.exp,wp_w.significand);
			return (size_t)(p - zBegin);
		}
	}
	for( ;; ){
		p2 *= 10;
		delta *= 10;
		c = (char)(p2 >> -one.exp);
		if( c != 0 || p != zBegin ){
			*p = (char)('0' + c);
			p += 1;
			if( p == zEnd ){
				return (size_t)(p - zBegin);
			}
		}
		p2 &= one.significand - 1;
		kappa--;
		if( p2 < delta ){
			*pDecExp += kappa;
			tmp = (-kappa < 10) ? aPow10[-kappa] : 0;
			LxbGrisu2Round(zBegin,(size_t)(p - zBegin),delta,p2,one.significand,
				wp_w.significand * tmp);
			break;
		}
	}
	return (size_t)(p - zBegin);
}
static lxb_diyfp LxbNormalizeBoundary(lxb_diyfp v)
{
	while( (v.significand & (LXB_DBL_HIDDEN_BIT << 1)) == 0 ){
		v.significand <<= 1;
		v.exp--;
	}
	return LxbShl(v,LXB_SIGNIFICAND_SHIFT - 2);
}
static size_t LxbGrisu2(double value,char *zBegin,char *zEnd,int *pDecExp)
{
	lxb_diyfp v,w_m,w_p,c_mk,W,Wp,Wm,pl,mi;
	v = LxbDiyfpFromD(value);
	pl = LxbNormalizeBoundary(LxbDiyfp((v.significand << 1) + 1,v.exp - 1));
	if( v.significand == LXB_DBL_HIDDEN_BIT ){
		mi = LxbDiyfp((v.significand << 2) - 1,v.exp - 2);
	}else{
		mi = LxbDiyfp((v.significand << 1) - 1,v.exp - 1);
	}
	mi.significand <<= mi.exp - pl.exp;
	mi.exp = pl.exp;
	w_p = pl;
	w_m = mi;
	c_mk = LxbCachedPowerBin(w_p.exp,pDecExp);
	W = LxbMul(LxbNormalize(v),c_mk);
	Wp = LxbMul(w_p,c_mk);
	Wm = LxbMul(w_m,c_mk);
	Wm.significand++;
	Wp.significand--;
	return LxbGrisu2Gen(W,Wp,Wp.significand - Wm.significand,zBegin,zEnd,pDecExp);
}
static size_t LxbWriteExponent(int exp,char *zBegin,char *zEnd)
{
	char aBuf[4],*p;
	size_t len;
	uint32_t u;
	if( (zBegin + (sizeof(aBuf) - 1) + 1) >= zEnd ){
		return 0;
	}
	if( exp < 0 ){
		*zBegin++ = '-';
		exp = -exp;
	}else{
		*zBegin++ = '+';
	}
	u = (uint32_t)exp;
	p = aBuf + (sizeof(aBuf) - 1);
	do{
		*--p = (char)(u % 10 + '0');
		u /= 10;
	}while( u != 0 );
	len = (size_t)(aBuf + (sizeof(aBuf) - 1) - p);
	memcpy(zBegin,p,len);
	return len + 1;
}
static size_t LxbPrettify(char *zBegin,char *zEnd,size_t nLen,int dec_exp)
{
	int kk,offset,length = (int)nLen;
	size_t size;
	kk = length + dec_exp;
	if( length <= kk && kk <= 21 ){
		if( kk - length > 0 ){
			if( (&zBegin[length] + (kk - length)) < zEnd ){
				memset(&zBegin[length],'0',(size_t)(kk - length));
			}else{
				memset(&zBegin[length],'0',(size_t)(zEnd - &zBegin[length]));
			}
		}
		return (size_t)kk;
	}else if( 0 < kk && kk <= 21 ){
		if( (&zBegin[kk + 1] + (length - kk)) >= zEnd ){
			return (size_t)length;
		}
		memmove(&zBegin[kk + 1],&zBegin[kk],(size_t)(length - kk));
		zBegin[kk] = '.';
		return (size_t)(length + 1);
	}else if( -6 < kk && kk <= 0 ){
		offset = 2 - kk;
		if( (&zBegin[offset] + length) >= zEnd || (zBegin + 2) >= zEnd ){
			return (size_t)length;
		}
		memmove(&zBegin[offset],zBegin,(size_t)length);
		zBegin[0] = '0';
		zBegin[1] = '.';
		if( offset - 2 > 0 ){
			if( (&zBegin[2] + (offset - 2)) >= zEnd ){
				return (size_t)length;
			}
			memset(&zBegin[2],'0',(size_t)(offset - 2));
		}
		return (size_t)(length + offset);
	}else if( length == 1 ){
		if( (zBegin + 1) >= zEnd ){
			return (size_t)length;
		}
		zBegin[1] = 'e';
		size = LxbWriteExponent(kk - 1,&zBegin[2],zEnd);
		return size + 2;
	}
	if( (&zBegin[2] + (length - 1)) >= zEnd ){
		return (size_t)length;
	}
	memmove(&zBegin[2],&zBegin[1],(size_t)(length - 1));
	zBegin[1] = '.';
	zBegin[length + 1] = 'e';
	size = LxbWriteExponent(kk - 1,&zBegin[length + 2],zEnd);
	return size + (size_t)length + 2;
}
/*
 * lexbor_dtoa: the bytes into z (no terminator), at most n of them, and their
 * count. NaN and infinity are not screened -- lexbor does not -- so they come
 * out as whatever Grisu2 makes of their bits.
 */
PH7_PRIVATE size_t PH7_LexborDtoa(double value,char *z,size_t n)
{
	int dec_exp = 0,minus = 0;
	size_t length;
	char *zEnd = z + n;
	if( n == 0 ){
		return 0;
	}
	if( value == 0 ){
		*z = '0';
		return 1;
	}
	if( signbit(value) ){
		*z++ = '-';
		if( z == zEnd ){
			return 1;
		}
		value = -value;
		minus = 1;
	}
	length = LxbGrisu2(value,z,zEnd,&dec_exp);
	length = LxbPrettify(z,zEnd,length,dec_exp);
	return (size_t)minus + length;
}
#endif /* PH7_ENABLE_LIBXML */
