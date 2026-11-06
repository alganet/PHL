/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
/*
 * round() (defined below, under PH7_DISABLE_BUILTIN_FUNC rather than the
 * math-func guard) needs floor/ceil/fabs/copysign/fmod/isfinite/pow plus the
 * libc snprintf/strtod round-trip for its high-precision branch, so pull these
 * in unconditionally here — they must be available even when
 * PH7_ENABLE_MATH_FUNC is off. abs() is also used by the guarded math builtins.
 */
#include <math.h>
#include <stdio.h>  /* snprintf: correctly-rounded high-precision round() round-trip */
#include <stdlib.h> /* strtod (round-trip inverse), abs */
#ifdef PH7_ENABLE_MATH_FUNC

/*
 * Section:
 *    Math Functions.

 * Status:
 *    Stable.
 */
/*
 * float sqrt(float $arg )
 *  Square root of the given number.
 * Parameter
 *  The number to process.
 * Return
 *  The square root of arg or the special value Nan of failure.
 */
/*
 * The libm-backed float functions php has and PH7 lacked entirely. Doing these in PHP
 * (log1p as log(1+x), acosh via logs, ...) would lose precision, so they go through libm.
 */
#define PH7_MATH_UNARY(NAME,CFUNC)                                        \
PH7_PRIVATE int PH7_builtin_##NAME(ph7_context *pCtx,int nArg,ph7_value **apArg) \
{                                                                          \
	double x;                                                              \
	if( nArg < 1 ){                                                        \
		ph7_result_int(pCtx,0);                                            \
		return PH7_OK;                                                     \
	}                                                                      \
	x = ph7_value_to_double(apArg[0]);                                     \
	ph7_result_double(pCtx,CFUNC(x));                                      \
	return PH7_OK;                                                          \
}
PH7_MATH_UNARY(acosh,acosh)
PH7_MATH_UNARY(asinh,asinh)
PH7_MATH_UNARY(atanh,atanh)
PH7_MATH_UNARY(expm1,expm1)
PH7_MATH_UNARY(log1p,log1p)
PH7_PRIVATE int PH7_builtin_deg2rad(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	double x;
	if( nArg < 1 ){
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	x = ph7_value_to_double(apArg[0]);
	/* php's own order of operations -- (x / 180) * pi -- which differs from
	 * x * (pi / 180) in the last bit for large x */
	ph7_result_double(pCtx,(x / 180.0) * 3.14159265358979323846);
	return PH7_OK;
}
PH7_PRIVATE int PH7_builtin_rad2deg(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	double x;
	if( nArg < 1 ){
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	x = ph7_value_to_double(apArg[0]);
	/* (x / pi) * 180, php's order */
	ph7_result_double(pCtx,(x / 3.14159265358979323846) * 180.0);
	return PH7_OK;
}
PH7_PRIVATE int PH7_builtin_fpow(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	double x,y;
	if( nArg < 2 ){
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	x = ph7_value_to_double(apArg[0]);
	y = ph7_value_to_double(apArg[1]);
	ph7_result_double(pCtx,pow(x,y));
	return PH7_OK;
}
PH7_PRIVATE int PH7_builtin_sqrt(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	double r,x;
	if( nArg < 1 ){
		/* Missing argument,return 0 */
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	x = ph7_value_to_double(apArg[0]);
	/* Perform the requested operation */
	r = sqrt(x);
	/* store the result back */
	ph7_result_double(pCtx,r);
	return PH7_OK;
}
/*
 * float exp(float $arg )
 *  Calculates the exponent of e.
 * Parameter
 *  The number to process.
 * Return
 *  'e' raised to the power of arg.
 */
PH7_PRIVATE int PH7_builtin_exp(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	double r,x;
	if( nArg < 1 ){
		/* Missing argument,return 0 */
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	x = ph7_value_to_double(apArg[0]);
	/* Perform the requested operation */
	r = exp(x);
	/* store the result back */
	ph7_result_double(pCtx,r);
	return PH7_OK;
}
/*
 * float floor(float $arg )
 *  Round fractions down.
 * Parameter
 *  The number to process.
 * Return
 *  Returns the next lowest integer value by rounding down value if necessary.
 */
PH7_PRIVATE int PH7_builtin_floor(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	double r,x;
	/* PHP requires exactly one argument. */
	if( nArg != 1 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"floor() expects exactly 1 argument, %d given",
			nArg
			);
	}
	/* The `int|float $num` row in aBuiltinSig[] screens this argument before the
	 * call: array, object, resource and non-numeric string are refused there,
	 * with php's wording. The hand-rolled copy that used to sit here refused a
	 * BOOL as well, which weak mode converts (php: ceil(true) is float(1)), and
	 * one of its two branches had no ", %s given" tail at all. */

	x = ph7_value_to_double(apArg[0]);
	/* Perform the requested operation */
	r = floor(x);
	/* store the result back */
	ph7_result_double(pCtx,r);
	return PH7_OK;
}
/*
 * float cos(float $arg )
 *  Cosine.
 * Parameter
 *  The number to process.
 * Return
 *  The cosine of arg.
 */
PH7_PRIVATE int PH7_builtin_cos(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	double r,x;
	if( nArg < 1 ){
		/* Missing argument,return 0 */
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	x = ph7_value_to_double(apArg[0]);
	/* Perform the requested operation */
	r = cos(x);
	/* store the result back */
	ph7_result_double(pCtx,r);
	return PH7_OK;
}
/*
 * float acos(float $arg )
 *  Arc cosine.
 * Parameter
 *  The number to process.
 * Return
 *  The arc cosine of arg.
 */
PH7_PRIVATE int PH7_builtin_acos(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	double r, x;
	/* PHP enforces exactly one argument and a floatable parameter. */
	if( nArg != 1 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"acos() expects exactly 1 argument, %d given",
			nArg
			);
	}
	/* Type checking: reject non-numeric values (arrays, objects, resources, strings)
	 * PHP8 reports a TypeError for wrong types.  Numeric strings are allowed but
	 * the float conversion will handle them. */
	if( !ph7_value_is_numeric(apArg[0]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"acos(): Argument #1 ($num) must be of type float, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	/* Convert to double now that we know it's numeric. */
	x = ph7_value_to_double(apArg[0]);
	/* Handle domain error ourselves.  PHP returns NaN for |x|>1. */
	if( x < -1.0 || x > 1.0 ){
		r = PH7_NAN_VALUE();
	}else{
		r = acos(x);
	}
	/* store the result back */
	ph7_result_double(pCtx,r);
	return PH7_OK;
}
/*
 * float cosh(float $arg )
 *  Hyperbolic cosine.
 * Parameter
 *  The number to process.
 * Return
 *  The hyperbolic cosine of arg.
 */
PH7_PRIVATE int PH7_builtin_cosh(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	double r,x;
	if( nArg < 1 ){
		/* Missing argument,return 0 */
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	x = ph7_value_to_double(apArg[0]);
	/* Perform the requested operation */
	r = cosh(x);
	/* store the result back */
	ph7_result_double(pCtx,r);
	return PH7_OK;
}
/*
 * float sin(float $arg )
 *  Sine.
 * Parameter
 *  The number to process.
 * Return
 *  The sine of arg.
 */
PH7_PRIVATE int PH7_builtin_sin(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	double r,x;
	if( nArg < 1 ){
		/* Missing argument,return 0 */
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	x = ph7_value_to_double(apArg[0]);
	/* Perform the requested operation */
	r = sin(x);
	/* store the result back */
	ph7_result_double(pCtx,r);
	return PH7_OK;
}
/*
 * float asin(float $arg )
 *  Arc sine.
 * Parameter
 *  The number to process.
 * Return
 *  The arc sine of arg.
 */
PH7_PRIVATE int PH7_builtin_asin(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	double r, x;
	/* PHP enforces exactly one argument and a floatable parameter. */
	if( nArg != 1 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"asin() expects exactly 1 argument, %d given",
			nArg
			);
	}
	/* Type checking: reject non-numeric values (arrays, objects, resources, strings)
	 * PHP8 reports a TypeError for wrong types.  Numeric strings are allowed but
	 * the float conversion will handle them. */
	if( !ph7_value_is_numeric(apArg[0]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"asin(): Argument #1 ($num) must be of type float, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	/* Convert to double now that we know it's numeric. */
	x = ph7_value_to_double(apArg[0]);
	/* Handle domain error ourselves.  PHP returns NaN for |x|>1. */
	if( x < -1.0 || x > 1.0 ){
		r = PH7_NAN_VALUE();
	}else{
		r = asin(x);
	}
	/* store the result back */
	ph7_result_double(pCtx,r);
	return PH7_OK;
}
/*
 * float sinh(float $arg )
 *  Hyperbolic sine.
 * Parameter
 *  The number to process.
 * Return
 *  The hyperbolic sine of arg.
 */
PH7_PRIVATE int PH7_builtin_sinh(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	double r,x;
	if( nArg < 1 ){
		/* Missing argument,return 0 */
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	x = ph7_value_to_double(apArg[0]);
	/* Perform the requested operation */
	r = sinh(x);
	/* store the result back */
	ph7_result_double(pCtx,r);
	return PH7_OK;
}
/*
 * float ceil(float $arg )
 *  Round fractions up.
 * Parameter
 *  The number to process.
 * Return
 *  The next highest integer value by rounding up value if necessary.
 */
PH7_PRIVATE int PH7_builtin_ceil(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	double r,x;
	/* PHP requires exactly one argument. */
	if( nArg != 1 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"ceil() expects exactly 1 argument, %d given",
			nArg
			);
	}
	/* Type screening is the aBuiltinSig[] row's -- see floor() above. */

	x = ph7_value_to_double(apArg[0]);
	/* Perform the requested operation */
	r = ceil(x);
	/* store the result back */
	ph7_result_double(pCtx,r);
	return PH7_OK;
}
/*
 * float tan(float $arg )
 *  Tangent.
 * Parameter
 *  The number to process.
 * Return
 *  The tangent of arg.
 */
PH7_PRIVATE int PH7_builtin_tan(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	double r,x;
	if( nArg < 1 ){
		/* Missing argument,return 0 */
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	x = ph7_value_to_double(apArg[0]);
	/* Perform the requested operation */
	r = tan(x);
	/* store the result back */
	ph7_result_double(pCtx,r);
	return PH7_OK;
}
/*
 * float atan(float $arg )
 *  Arc tangent.
 * Parameter
 *  The number to process.
 * Return
 *  The arc tangent of arg.
 */
PH7_PRIVATE int PH7_builtin_atan(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	double r,x;
	/* PHP enforces exactly one argument. */
	if( nArg != 1 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"atan() expects exactly 1 argument, %d given",
			nArg
			);
	}
	/* Type checking: reject non-numeric values (arrays, objects, resources, non-numeric strings).
	 * PHP 8 reports a TypeError for wrong types. */
	if( !ph7_value_is_numeric(apArg[0]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"atan(): Argument #1 ($num) must be of type float, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	x = ph7_value_to_double(apArg[0]);
	/* Perform the requested operation */
	r = atan(x);
	/* store the result back */
	ph7_result_double(pCtx,r);
	return PH7_OK;
}
/*
 * float tanh(float $arg )
 *  Hyperbolic tangent.
 * Parameter
 *  The number to process.
 * Return
 *  The Hyperbolic tangent of arg.
 */
PH7_PRIVATE int PH7_builtin_tanh(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	double r,x;
	if( nArg < 1 ){
		/* Missing argument,return 0 */
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	x = ph7_value_to_double(apArg[0]);
	/* Perform the requested operation */
	r = tanh(x);
	/* store the result back */
	ph7_result_double(pCtx,r);
	return PH7_OK;
}
/*
 * float atan2(float $y,float $x)
 *  Arc tangent of two variable.
 * Parameter
 *  $y = Dividend parameter.
 *  $x = Divisor parameter.
 * Return
 *  The arc tangent of y/x in radian.
 */
PH7_PRIVATE int PH7_builtin_atan2(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	double r,x,y;
	/* PHP enforces exactly two arguments. */
	if( nArg != 2 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"atan2() expects exactly 2 arguments, %d given",
			nArg
			);
	}
	/* Type checking: reject non-numeric values for $y (argument #1). */
	if( !ph7_value_is_numeric(apArg[0]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"atan2(): Argument #1 ($y) must be of type float, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	/* Type checking: reject non-numeric values for $x (argument #2). */
	if( !ph7_value_is_numeric(apArg[1]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"atan2(): Argument #2 ($x) must be of type float, %s given",
			VmValueGivenName(apArg[1],zGiven,sizeof(zGiven))
			);
	}
	y = ph7_value_to_double(apArg[0]);
	x = ph7_value_to_double(apArg[1]);
	/* Perform the requested operation */
	r = atan2(y,x);
	/* store the result back */
	ph7_result_double(pCtx,r);
	return PH7_OK;
}
/*
 * float/int64 abs(float/int64 $arg )
 *  Absolute value.
 * Parameter
 *  The number to process.
 * Return
 *  The absolute value of number.
 */
PH7_PRIVATE int PH7_builtin_abs(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int is_float;
	/* PHP requires exactly one argument. */
	if( nArg != 1 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"abs() expects exactly 1 argument, %d given",
			nArg
			);
	}

	if( ph7_value_is_null(apArg[0]) ){
		/* php only DEPRECATES null here; PHL rejects it. */
		return PH7_VmThrowException(pCtx,"TypeError",
			"abs(): Argument #1 ($num) must be of type int|float, null given");
	}
	/* Numeric strings with decimal/exponent are treated as real values. */
	is_float = ph7_value_is_float(apArg[0]);
	if( !is_float && ph7_value_is_string(apArg[0]) ){
		int len;
		sxu8 bReal = FALSE;
		const char *zStr = ph7_value_to_string(apArg[0], &len);
		sxi32 rcNum;
		rcNum = SyStrIsNumeric(zStr, len, &bReal, 0);
		if( rcNum != SXRET_OK ){
			return PH7_VmThrowException(pCtx,
				"TypeError",
				"abs(): Argument #1 ($num) must be of type int|float, string given"
				);
		}
		if( bReal ){
			is_float = 1;
		}
	}
	if( is_float ){
		double r,x;
		x = ph7_value_to_double(apArg[0]);
		/* Perform the requested operation */
		r = fabs(x);
		ph7_result_double(pCtx,r);
	}else{
		/* Read the full 64-bit value (the old 32-bit `int abs()` truncated any
		 * magnitude above 2^31 and was UB on INT_MIN). */
		sxi64 x = ph7_value_to_int64(apArg[0]);
		if( x == SMALLEST_INT64 ){
			/* abs(PHP_INT_MIN) has no int representation, so PHP returns a float. */
			ph7_result_double(pCtx,-(double)x);
		}else{
			ph7_result_int64(pCtx,x < 0 ? -x : x);
		}
	}
	return PH7_OK;
}
/*
 * float log(float $num, float $base = M_E)
 *  Logarithm of $num to the given base, or the natural logarithm.
 *
 *  The base used to be read with ph7_value_to_int() and compared against 10, so
 *  every base that was not exactly 10 -- 2 included -- silently answered the
 *  NATURAL logarithm instead: log(8,2) was 2.0794415416798357 where php answers
 *  3.0. A wrong number with no diagnostic on it.
 *
 *  php's rule, and the reason it is not just log(num)/log(base): the two bases
 *  people actually write have exact libm primitives, and the division does not
 *  reproduce them -- log(1e300)/log(10) is 299.99999999999994 where log10()
 *  gives 300. So 10 and 2 are taken by log10()/log2() before anything else,
 *  and that ordering is observable: base 2 and base 10 are answered even when
 *  a general base of the same value would have to pass the screens below.
 *  Then a base at or below zero is a ValueError, base 1 is NAN (the division
 *  would be x/0), and everything else -- INF and NAN included -- divides.
 */
PH7_PRIVATE int PH7_builtin_log(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	double r,x,base;
	if( nArg < 1 ){
		/* Missing argument,return 0 */
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	x = ph7_value_to_double(apArg[0]);
	if( nArg < 2 ){
		/* The default base is M_E, and log(x)/log(M_E) is log(x) exactly. */
		ph7_result_double(pCtx,log(x));
		return PH7_OK;
	}
	base = ph7_value_to_double(apArg[1]);
	if( base == 10.0 ){
		r = log10(x);
	}else if( base == 2.0 ){
		r = log2(x);
	}else if( base <= 0.0 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"log(): Argument #2 ($base) must be greater than 0");
	}else if( base == 1.0 ){
		r = PH7_NAN_VALUE();
	}else{
		r = log(x) / log(base);
	}
	/* store the result back */
	ph7_result_double(pCtx,r);
	return PH7_OK;
}
/*
 * float log10(float $arg )
 *  Base-10 logarithm.
 * Parameter
 *  The number to process.
 * Return
 *  The Base-10 logarithm of the given number.
 */
PH7_PRIVATE int PH7_builtin_log10(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	double r,x;
	if( nArg < 1 ){
		/* Missing argument,return 0 */
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	x = ph7_value_to_double(apArg[0]);
	/* Perform the requested operation */
	r = log10(x);
	/* store the result back */
	ph7_result_double(pCtx,r);
	return PH7_OK;
}
/*
 * mixed pow(mixed $num,mixed $exponent)
 *  Exponential expression.
 *
 *  php does not implement pow() separately: the function and the `**` operator
 *  are the same ZEND_API pow_function, so they share an operand contract, a
 *  result TYPE rule and every edge value. Reading the two arguments as doubles
 *  and returning pow() shared none of it -- `pow(2,3)` answered float(8) where
 *  `2 ** 3` answers int(8) (a wrong TYPE for the most ordinary call there is),
 *  and the contract `**` enforces was absent entirely: pow('abc',2) answered
 *  float(0), pow([1],2) float(1) and pow($obj,2) float(1) after a conversion
 *  warning, where every one of them is
 *  `TypeError: Unsupported operand types: … ** int`.
 *
 *  Both halves now come from the operator: VmArithOperandCheck() for the
 *  contract (including the "A non-numeric value encountered" warning a
 *  leading-numeric string gets before it computes with the prefix) and
 *  PH7_MemObjPow() for the arithmetic.
 * Return
 *  base raised to the power of exp -- int when both operands are int, the
 *  exponent is non-negative and the exact result fits in an int64; float
 *  otherwise.
 */
PH7_PRIVATE int PH7_builtin_pow(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_value sBase,sExp;
	SyBlob sMsg;
	sxi32 rc;
	/* Arity (exactly 2) is enforced from aBuiltinArity[] before the call. */
	if( nArg < 2 ){
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	SyBlobInit(&sMsg,&pVm->sAllocator);
	/* the operator's whole prologue: a class with php's do_operation handler
	 * (BcMath\Number) answers the pair itself, as it does for `**` */
	{
		const char *zCls = "TypeError";
		ph7_value *pRes = ph7_context_new_scalar(pCtx);
		int rcStep;
		if( pRes == 0 ){
			SyBlobRelease(&sMsg);
			return PH7_ContextMemoryError(pCtx);
		}
		rcStep = VmArithOperandStep(pVm,apArg[0],apArg[1],"**",pRes,&zCls,&sMsg);
		if( rcStep == PH7_ARITH_REFUSED ){
			rc = PH7_VmThrowException(pCtx,zCls,"%.*s",
				(int)SyBlobLength(&sMsg),(const char *)SyBlobData(&sMsg));
			SyBlobRelease(&sMsg);
			ph7_context_release_value(pCtx,pRes);
			return rc;
		}
		if( rcStep == PH7_ARITH_HANDLED ){
			ph7_result_value(pCtx,pRes);
			SyBlobRelease(&sMsg);
			ph7_context_release_value(pCtx,pRes);
			return PH7_OK;
		}
		ph7_context_release_value(pCtx,pRes);
	}
	SyBlobRelease(&sMsg);
	/* Work on COPIES: PH7_MemObjPow converts its operands in place, which the
	 * opcode arm may do to its stack slots but a builtin may not do to the
	 * caller's arguments. */
	PH7_MemObjInit(pVm,&sBase);
	PH7_MemObjInit(pVm,&sExp);
	PH7_MemObjLoad(apArg[0],&sBase);
	PH7_MemObjLoad(apArg[1],&sExp);
	PH7_MemObjPow(&sBase,&sExp,&sBase);
	if( (sBase.iFlags & MEMOBJ_REAL) != 0 ){
		ph7_result_double(pCtx,sBase.rVal);
	}else{
		ph7_result_int64(pCtx,sBase.x.iVal);
	}
	PH7_MemObjRelease(&sBase);
	PH7_MemObjRelease(&sExp);
	return PH7_OK;
}
/*
 * float pi(void)
 *  Returns an approximation of pi.
 * Note
 *  you can use the M_PI constant which yields identical results to pi().
 * Return
 *  The value of pi as float.
 */
PH7_PRIVATE int PH7_builtin_pi(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); /* cc warning */
	SXUNUSED(apArg);
	ph7_result_double(pCtx,PH7_PI);
	return PH7_OK;
}
/*
 * float fmod(float $x,float $y)
 *  Returns the floating point remainder (modulo) of the division of the arguments.
 * Parameters
 * $x
 *  The dividend
 * $y
 *  The divisor
 * Return
 *  The floating point remainder of x/y.
 */
PH7_PRIVATE int PH7_builtin_fmod(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	double x,y,r;
	if( nArg < 2 ){
		/* Missing arguments */
		ph7_result_double(pCtx,0);
		return PH7_OK;
	}
	/* Extract given arguments */
	x = ph7_value_to_double(apArg[0]);
	y = ph7_value_to_double(apArg[1]);
	/* Perform the requested operation */
	r = fmod(x,y);
	/* Processing result */
	ph7_result_double(pCtx,r);
	return PH7_OK;
}
/*
 * float hypot(float $x,float $y)
 *  Calculate the length of the hypotenuse of a right-angle triangle .
 * Parameters
 * $x
 *  Length of first side
 * $y
 *  Length of first side
 * Return
 *  Calculated length of the hypotenuse.
 */
PH7_PRIVATE int PH7_builtin_hypot(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	double x,y,r;
	if( nArg < 2 ){
		/* Missing arguments */
		ph7_result_double(pCtx,0);
		return PH7_OK;
	}
	/* Extract given arguments */
	x = ph7_value_to_double(apArg[0]);
	y = ph7_value_to_double(apArg[1]);
	/* Perform the requested operation */
	r = hypot(x,y);
	/* Processing result */
	ph7_result_double(pCtx,r);
	return PH7_OK;
}
#endif /* PH7_ENABLE_MATH_FUNC */
#ifndef PH7_DISABLE_BUILTIN_FUNC
/* The PH7_ROUND_* mode numbering lives in ph7int.h: bcround() rounds by the
 * same eight rules and reads the same RoundingMode cases. */
/*
 * php 8.4's `enum RoundingMode`, in php's own DECLARATION order -- which is the
 * order cases() reports and is NOT the order of the integer modes above. The two
 * numberings disagree past the four HALF_* ones: php's integer 5 is CEILING and
 * its enum's fifth case is TowardsZero, so the mapping has to be stated rather
 * than computed from an ordinal. A PURE enum (no backing value), which is why the
 * case carries its mode HERE instead of in a `case X = 5;` the script could read.
 *
 * The enum is what round()'s third argument is documented as; the integer
 * spelling stays accepted beside it because php still accepts it, which is what
 * `RoundingMode|int` in the signature says.
 */
static const struct MathRoundingModeCase {
	const char *zName;
	int iMode;
} aRoundingMode[] = {
	{ "HalfAwayFromZero", PH7_ROUND_HALF_UP        },
	{ "HalfTowardsZero",  PH7_ROUND_HALF_DOWN      },
	{ "HalfEven",         PH7_ROUND_HALF_EVEN      },
	{ "HalfOdd",          PH7_ROUND_HALF_ODD       },
	{ "TowardsZero",      PH7_ROUND_TOWARD_ZERO    },
	{ "AwayFromZero",     PH7_ROUND_AWAY_FROM_ZERO },
	{ "NegativeInfinity", PH7_ROUND_FLOOR          },
	{ "PositiveInfinity", PH7_ROUND_CEILING        },
};
/*
 * Answer TRUE (and the integer mode) when pVal is a RoundingMode CASE.
 *
 * An enum case is an ordinary object here, so the test is its class plus the
 * `name` slot every case carries -- the pure enum has no backing value to read.
 */
PH7_PRIVATE int PH7_RoundingModeCase(ph7_value *pVal,int *pMode)
{
	ph7_class_instance *pObj;
	const char *zName = 0;
	int nName = 0;
	sxu32 n;
	if( (pVal->iFlags & MEMOBJ_OBJ) == 0 || pVal->x.pOther == 0 ){
		return 0;
	}
	pObj = (ph7_class_instance *)pVal->x.pOther;
	if( pObj->pClass == 0 || pObj->pClass->sName.nByte != sizeof("RoundingMode")-1
	 || SyMemcmp(pObj->pClass->sName.zString,"RoundingMode",sizeof("RoundingMode")-1) != 0 ){
		return 0;
	}
	PH7_NativeAttrStr(pObj,"name",&zName,&nName);
	for( n = 0 ; n < SX_ARRAYSIZE(aRoundingMode) ; ++n ){
		int nCase = (int)SyStrlen(aRoundingMode[n].zName);
		if( nName == nCase && SyMemcmp(zName,aRoundingMode[n].zName,(sxu32)nCase) == 0 ){
			*pMode = aRoundingMode[n].iMode;
			return 1;
		}
	}
	return 0;
}
/*
 * Declare `enum RoundingMode` -- pure, eight cases, php's declaration order.
 */
PH7_PRIVATE sxi32 PH7_VmInstallRoundingMode(ph7_vm *pVm)
{
	/* The builder DUPLICATES each case name and, for an unbacked enum, keeps no
	 * pointer into sValue at all, so this array may live on the stack. */
	PH7_NativeEnumCase aCase[SX_ARRAYSIZE(aRoundingMode)];
	sxu32 n;
	for( n = 0 ; n < SX_ARRAYSIZE(aRoundingMode) ; ++n ){
		aCase[n].zName = aRoundingMode[n].zName;
		/* PH7_NATIVE_VAL_NULL: a pure enum's case has no backing value at all. */
		aCase[n].sValue.zName = 0;
		aCase[n].sValue.iMods = 0;
		aCase[n].sValue.iType = PH7_NATIVE_VAL_NULL;
		aCase[n].sValue.iValue = 0;
		aCase[n].sValue.zValue = 0;
		aCase[n].sValue.rValue = 0.0;
	}
	return PH7_InstallNativeEnum(&(*pVm),"RoundingMode",0,
		aCase,SX_ARRAYSIZE(aCase),0,0);
}
/*
 * 10**power via an exact lookup table for 0..22, falling back to pow()
 * otherwise. Port of php-src PHP-8.5 ext/standard/math.c php_intpow10().
 */
static double MathIntPow10(int power)
{
	static const double powers[] = {
		1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11,
		1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22
	};
	if( power < 0 || power > 22 ){
		return pow(10.0, (double)power);
	}
	return powers[power];
}
static double MathRoundBasicEdge(double integral, double exponent, int places)
{
	return (places > 0)
		? fabs((integral + copysign(0.5, integral)) / exponent)
		: fabs((integral + copysign(0.5, integral)) * exponent);
}
static double MathRoundZeroEdge(double integral, double exponent, int places)
{
	return (places > 0)
		? fabs((integral) / exponent)
		: fabs((integral) * exponent);
}
/*
 * Round the extracted integral part according to the requested mode.
 * Faithful port of php-src PHP-8.5 ext/standard/math.c php_round_helper().
 */
static double MathRoundHelper(double integral, double value, double exponent, int places, int mode)
{
	double value_abs = fabs(value);
	double edge_case;
	switch( mode ){
		case PH7_ROUND_HALF_UP:
			edge_case = MathRoundBasicEdge(integral, exponent, places);
			if( value_abs >= edge_case ){
				return integral + copysign(1.0, integral);
			}
			return integral;
		case PH7_ROUND_HALF_DOWN:
			edge_case = MathRoundBasicEdge(integral, exponent, places);
			if( value_abs > edge_case ){
				return integral + copysign(1.0, integral);
			}
			return integral;
		case PH7_ROUND_CEILING:
			edge_case = MathRoundZeroEdge(integral, exponent, places);
			if( value > 0.0 && value_abs > edge_case ){
				return integral + 1.0;
			}
			return integral;
		case PH7_ROUND_FLOOR:
			edge_case = MathRoundZeroEdge(integral, exponent, places);
			if( value < 0.0 && value_abs > edge_case ){
				return integral - 1.0;
			}
			return integral;
		case PH7_ROUND_TOWARD_ZERO:
			return integral;
		case PH7_ROUND_AWAY_FROM_ZERO:
			edge_case = MathRoundZeroEdge(integral, exponent, places);
			if( value_abs > edge_case ){
				return integral + copysign(1.0, integral);
			}
			return integral;
		case PH7_ROUND_HALF_EVEN:
			edge_case = MathRoundBasicEdge(integral, exponent, places);
			if( value_abs > edge_case ){
				return integral + copysign(1.0, integral);
			}else if( value_abs == edge_case ){
				if( fmod(integral, 2.0) != 0.0 ){ /* integral not even -> make it even */
					return integral + copysign(1.0, integral);
				}
			}
			return integral;
		case PH7_ROUND_HALF_ODD:
			edge_case = MathRoundBasicEdge(integral, exponent, places);
			if( value_abs > edge_case ){
				return integral + copysign(1.0, integral);
			}else if( value_abs == edge_case ){
				if( fmod(integral, 2.0) == 0.0 ){ /* integral even -> make it odd */
					return integral + copysign(1.0, integral);
				}
			}
			return integral;
		default:
			return integral; /* unreachable: mode validated by the caller */
	}
}
/*
 * Round `value` to `places` decimals in `mode`. Faithful port of php-src
 * PHP-8.5 ext/standard/math.c _php_math_round() — the post-8.4
 * integer-extraction algorithm with the +/-1 floating-point error
 * correction step, required for byte-exact results on cases such as
 * round(0.285, 2) == 0.29 that the old naive "+0.5" approach got wrong.
 */
static double MathRound(double value, int places, int mode)
{
	double exponent, tmp_value, tmp_value2;
	int abs_places;
	if( !isfinite(value) || value == 0.0 ){
		return value;
	}
	if( places == 0 && value == trunc(value) ){
		/* php 8.5.12 (GH-22410): an integral value is already rounded. The +1
		 * correction below would otherwise take a value past 2^53 -- where +1
		 * is the next double but not the next integer -- to its neighbour */
		return value;
	}
	/* mirror php-src's clamp away from INT_MIN */
	if( places < -2147483647 ){
		places = -2147483647;
	}
	abs_places = places < 0 ? -places : places;
	exponent = MathIntPow10(abs_places);
	/*
	 * Extracting the integer part can be off by one ULP due to float error
	 * (e.g. floor(0.285 * 1e10) == 2849999999). Try +/-1 and keep it if it
	 * divides back to exactly `value`.
	 */
	if( value >= 0.0 ){
		tmp_value = floor(places > 0 ? value * exponent : value / exponent);
		tmp_value2 = tmp_value + 1.0;
	}else{
		tmp_value = ceil(places > 0 ? value * exponent : value / exponent);
		tmp_value2 = tmp_value - 1.0;
	}
	if( (places > 0 ? tmp_value2 / exponent : tmp_value2 * exponent) == value ){
		tmp_value = tmp_value2;
	}
	/* Beyond our precision, so rounding it is pointless. */
	if( fabs(tmp_value) >= 1e16 ){
		return value;
	}
	tmp_value = MathRoundHelper(tmp_value, value, exponent, places, mode);
	if( abs_places < 23 ){
		tmp_value = (places > 0) ? tmp_value / exponent : tmp_value * exponent;
	}else{
		/*
		 * Simple division would lose precision here; round-trip through a
		 * string exactly like php-src does (snprintf "%15fe%d" + strtod).
		 * libc snprintf is used (not SyBufferFormat, which is not
		 * correctly-rounded) so the low bits match PHP. (SyStrToReal now
		 * delegates to strtod too; the direct call here simply mirrors
		 * php-src's own snprintf+strtod pairing.)
		 */
		char zBuf[64];
		snprintf(zBuf, sizeof(zBuf), "%15fe%d", tmp_value, -places);
		zBuf[sizeof(zBuf)-1] = '\0';
		tmp_value = strtod(zBuf, 0);
		if( !isfinite(tmp_value) || isnan(tmp_value) ){
			tmp_value = value;
		}
	}
	return tmp_value;
}
/*
 * float round ( int|float $num [, int $precision = 0 [, int $mode = PHP_ROUND_HALF_UP ]] )
 *  Rounds a float.
 * Parameters
 *  $num       The value to round.
 *  $precision The optional number of decimal digits to round to. May be
 *             negative (rounds to the left of the decimal point).
 *  $mode      One of PHP_ROUND_HALF_UP (default) / _HALF_DOWN / _HALF_EVEN /
 *             _HALF_ODD, or the 8.5 integer modes CEILING / FLOOR /
 *             TOWARD_ZERO / AWAY_FROM_ZERO (5..8).
 * Return
 *  The rounded value as a float.
 */
PH7_PRIVATE int PH7_builtin_round(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	double value, r;
	int places = 0;
	int mode = PH7_ROUND_HALF_UP;
	/*
	 * Legacy PHL contract: no argument -> int(0). PHP throws an
	 * ArgumentCountError here, but two PHL-only (--SKIPIF-- zend_version)
	 * tests assert round()===0, so keep the historical behavior.
	 */
	if( nArg < 1 ){
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	if( nArg > 3 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"round() expects at most 3 arguments, %d given",
			nArg
			);
	}
	/* Argument #1's type is the aBuiltinSig[] row's -- see floor() above. */
	/* Precision (arg #2). Negative values are valid; clamp to int range. */
	if( nArg > 1 ){
		sxi64 prec = ph7_value_to_int64(apArg[1]);
		if( prec > 2147483647 ){
			places = 2147483647;
		}else if( prec < -2147483647 ){
			places = -2147483647;
		}else{
			places = (int)prec;
		}
	}
	/*
	 * Mode (arg #3). php declares it `RoundingMode|int`, so an enum CASE and the
	 * raw integer both arrive here. The integer modes are 1..8; read the full
	 * 64-bit value before range-checking so a large out-of-range mode cannot
	 * alias a valid 1..8 via a truncating 32-bit cast (e.g. 0x1_0000_0003).
	 */
	if( nArg > 2 ){
		/* A RoundingMode case answers its integer mode straight into `mode`; the
		 * integer spelling is range-checked here. */
		if( !PH7_RoundingModeCase(apArg[2],&mode) ){
			sxi64 m = ph7_value_to_int64(apArg[2]);
			if( m < PH7_ROUND_HALF_UP || m > PH7_ROUND_AWAY_FROM_ZERO ){
				return PH7_VmThrowException(pCtx,
					"ValueError",
					"round(): Argument #3 ($mode) must be a valid rounding mode (RoundingMode::*)"
					);
			}
			mode = (int)m;
		}
	}
	value = ph7_value_to_double(apArg[0]);
	/* Integer input with non-negative precision needs no rounding. */
	if( ph7_value_is_int(apArg[0]) && places >= 0 ){
		ph7_result_double(pCtx,value);
		return PH7_OK;
	}
	r = MathRound(value, places, mode);
	ph7_result_double(pCtx,r);
	return PH7_OK;
}
/*
 * Assemble php's formatted number: the integer digits grouped from the right by
 * the thousands separator, then the decimal separator and exactly $decimals
 * fraction digits (right-padded with '0', since the printf may produce fewer).
 */
static int NumberFormatEmit(ph7_context *pCtx,
	const char *zDigits,int nDigits,int bNeg,
	const char *zFrac,int nFrac,int nDec,
	const char *zPoint,int nPoint,const char *zSep,int nSep)
{
	SyBlob sOut;
	int i;
	SyBlobInit(&sOut,&pCtx->pVm->sAllocator);
	if( bNeg ){
		SyBlobAppend(&sOut,"-",sizeof(char));
	}
	for( i = 0 ; i < nDigits ; ++i ){
		if( i > 0 && nSep > 0 && ((nDigits - i) % 3) == 0 ){
			SyBlobAppend(&sOut,zSep,(sxu32)nSep);
		}
		SyBlobAppend(&sOut,&zDigits[i],sizeof(char));
	}
	if( nDec > 0 ){
		if( nPoint > 0 ){
			SyBlobAppend(&sOut,zPoint,(sxu32)nPoint);
		}
		if( nFrac > nDec ){
			nFrac = nDec;
		}
		if( nFrac > 0 ){
			SyBlobAppend(&sOut,zFrac,(sxu32)nFrac);
		}
		for( i = nFrac ; i < nDec ; ++i ){
			SyBlobAppend(&sOut,"0",sizeof(char));
		}
	}
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
	return PH7_OK;
}
/*
 * _php_math_number_format_long(): an INTEGER never goes through a double, so
 * every digit of a value past 2^53 survives. A NEGATIVE $decimals rounds the
 * integer itself, half away from zero.
 */
static int NumberFormatLong(ph7_context *pCtx,sxi64 iVal,int nDec,
	const char *zPoint,int nPoint,const char *zSep,int nSep)
{
	char zBuf[32];
	sxu64 uNum;
	int bNeg = 0;
	int n = 0;
	if( iVal < 0 ){
		bNeg = 1;
		/* -PHP_INT_MIN does not fit; negate through the unsigned domain. */
		uNum = ((sxu64)-(iVal + 1)) + 1;
	}else{
		uNum = (sxu64)iVal;
	}
	if( nDec < 0 ){
		/* php keeps a table of the 20 powers of ten a 64-bit value can hold and
		 * answers 0 past it; 10^19 is the last one that fits. */
		if( nDec < -19 ){
			uNum = 0;
		}else{
			sxu64 uPow = 1;
			sxu64 uRest;
			int k;
			for( k = 0 ; k < -nDec ; ++k ){
				uPow *= 10;
			}
			uRest = uNum % uPow;
			uNum = uNum / uPow;
			uNum = (uRest >= uPow / 2) ? uNum * uPow + uPow : uNum * uPow;
		}
		if( uNum == 0 ){
			/* php never answers "-0". */
			bNeg = 0;
		}
	}
	/* Decimal digits, most significant first. */
	if( uNum == 0 ){
		zBuf[n++] = '0';
	}else{
		char zRev[32];
		int nRev = 0;
		while( uNum > 0 && nRev < (int)sizeof(zRev) ){
			zRev[nRev++] = (char)('0' + (int)(uNum % 10));
			uNum /= 10;
		}
		while( nRev > 0 ){
			zBuf[n++] = zRev[--nRev];
		}
	}
	return NumberFormatEmit(pCtx,zBuf,n,bNeg,0,0,nDec > 0 ? nDec : 0,
		zPoint,nPoint,zSep,nSep);
}
/*
 * string number_format(int|float $num,int $decimals = 0,
 *                      ?string $decimal_separator = ".",
 *                      ?string $thousands_separator = ",")
 *  Format a number with grouped thousands.
 */
PH7_PRIVATE int PH7_builtin_number_format(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zPoint = ".", *zSep = ",";
	int nPoint = 1, nSep = 1;
	int nDec = 0;
	ph7_value sNum;
	double d;
	int bNeg = 0;
	int nLen,nInt;
	char *zFmt;
	const char *zDot;
	if( nArg < 1 ){
		/* Arity is enforced from aBuiltinSig[] before the call. */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* Every refusal is worded here rather than by the shared screen: php's stub
	 * declares `float $num` (which is what Reflection prints) but the ZPP macro
	 * behind it is Z_PARAM_NUMBER, whose TypeError says `int|float`. An int stays
	 * an INT, a numeric string takes the shape it looks like, and null is the scope policy's
	 * refusal of a deprecation. */
	if( pCtx->pArgMap && pCtx->pArgMap->bStrict ){
		/* strict_types: the function screens itself, so the strict arm is here
		 * too -- a number must BE one (int or float), $decimals an int, and a
		 * separator a string or null */
		static const char *azWant[] = { "int|float", "int", "?string", "?string" };
		static const char *azName[] = { "num", "decimals", "decimal_separator", "thousands_separator" };
		int i;
		for( i = 0 ; i < nArg && i < 4 ; ++i ){
			ph7_value *pA = apArg[i];
			int bOk;
			if( ph7_value_is_bool(pA) || ph7_value_is_object(pA) ){
				bOk = 0;
			}else if( i == 0 ){
				bOk = ph7_value_is_float(pA) || ph7_value_is_int(pA);
			}else if( i == 1 ){
				bOk = !ph7_value_is_float(pA) && ph7_value_is_int(pA);
			}else{
				bOk = ph7_value_is_null(pA) || ph7_value_is_string(pA);
			}
			if( !bOk ){
				char zBuf[64];
				return PH7_VmThrowException(pCtx,"TypeError",
					"number_format(): Argument #%d ($%s) must be of type %s, %s given",
					i + 1,azName[i],azWant[i],VmValueGivenName(pA,zBuf,sizeof(zBuf)));
			}
		}
	}
	if( !PH7_MemObjIsNumeric(apArg[0]) ){
		char zBuf[64];
		return PH7_VmThrowException(pCtx,"TypeError",
			"number_format(): Argument #1 ($num) must be of type int|float, %s given",
			ph7_value_is_string(apArg[0]) ? "string"
				: VmValueGivenName(apArg[0],zBuf,sizeof(zBuf)));
	}
	if( nArg > 1 ){
		/* php declares `int $decimals`; the string and float narrowings it only
		 * DEPRECATES are rejected here (the scope policy), as they are for count_chars(). */
		if( ph7_value_is_array(apArg[1]) || ph7_value_is_object(apArg[1])
		 || ph7_value_is_resource(apArg[1]) || ph7_value_is_null(apArg[1]) ){
			char zBuf[64];
			return PH7_VmThrowException(pCtx,"TypeError",
				"number_format(): Argument #2 ($decimals) must be of type int, %s given",
				VmValueGivenName(apArg[1],zBuf,sizeof(zBuf)));
		}
		if( ph7_value_is_string(apArg[1]) ){
			/* php wants the WHOLE string to be numeric ("2abc" is a TypeError,
			 * not 2), and a float-shaped one that would LOSE something is the scope policy's
			 * refusal of a deprecation. */
			double dMode;
			if( !PH7_MemObjStringIsNumeric(apArg[1]) ){
				return PH7_VmThrowException(pCtx,"TypeError",
					"number_format(): Argument #2 ($decimals) must be of type int, string given");
			}
			dMode = ph7_value_to_double(apArg[1]);
			/* Range first: `(sxi64)dMode` is undefined outside it. */
			if( !PH7_RealFitsInt64(dMode) || dMode != (double)(sxi64)dMode ){
				return PH7_VmThrowException(pCtx,"TypeError",
					"number_format(): Argument #2 ($decimals) must be of type int, string given");
			}
		}else if( ph7_value_is_float(apArg[1]) ){
			double dMode = ph7_value_to_double(apArg[1]);
			if( !PH7_RealFitsInt64(dMode) || dMode != (double)(sxi64)dMode ){
				return PH7_VmThrowException(pCtx,"TypeError",
					"number_format(): Argument #2 ($decimals) must be of type int, float given");
			}
		}
		{
			sxi64 iDec = ph7_value_to_int64(apArg[1]);
			/* php clamps the declared long onto an int before it formats. */
			nDec = iDec > 2147483647 ? 2147483647
			     : (iDec < -2147483647 ? -2147483647 : (int)iDec);
		}
	}
	/* Both separators are `?string`: null means php's default, not the empty
	 * string. An empty string IS accepted and simply omits the separator, and an
	 * object that can stringify is coerced. */
	if( nArg > 2 && !ph7_value_is_null(apArg[2]) ){
		if( !PH7_ArgSatisfiesString(apArg[2]) ){
			char zBuf[64];
			return PH7_VmThrowException(pCtx,"TypeError",
				"number_format(): Argument #3 ($decimal_separator) must be of type ?string, %s given",
				VmValueGivenName(apArg[2],zBuf,sizeof(zBuf)));
		}
		zPoint = ph7_value_to_string(apArg[2],&nPoint);
	}
	if( nArg > 3 && !ph7_value_is_null(apArg[3]) ){
		if( !PH7_ArgSatisfiesString(apArg[3]) ){
			char zBuf[64];
			return PH7_VmThrowException(pCtx,"TypeError",
				"number_format(): Argument #4 ($thousands_separator) must be of type ?string, %s given",
				VmValueGivenName(apArg[3],zBuf,sizeof(zBuf)));
		}
		zSep = ph7_value_to_string(apArg[3],&nSep);
	}
	PH7_MemObjInit(pCtx->pVm,&sNum);
	PH7_MemObjStore(apArg[0],&sNum);
	PH7_MemObjToNumeric(&sNum);
	if( (sNum.iFlags & MEMOBJ_REAL) == 0 ){
		int rc = NumberFormatLong(pCtx,sNum.x.iVal,nDec,zPoint,nPoint,zSep,nSep);
		PH7_MemObjRelease(&sNum);
		return rc;
	}
	d = (double)sNum.rVal;
	PH7_MemObjRelease(&sNum);
	/* A double past 2^52 has no fractional digits left, so php formats it as an
	 * INTEGER when it fits one — that is what keeps 4503599627370496.0 exact. */
	if( (d >= 4503599627370496.0 || d <= -4503599627370496.0)
	 && PH7_RealFitsInt64(d) ){
		return NumberFormatLong(pCtx,(sxi64)d,nDec,zPoint,nPoint,zSep,nSep);
	}
	if( d < 0 ){
		bNeg = 1;
		d = -d;
	}
	d = MathRound(d,nDec,PH7_ROUND_HALF_UP);
	if( d == 0 ){
		/* -0.0 is not below zero, so it kept its sign bit past the test
		 * above, and libc's %f prints that sign: "-0.00", which the not-a-
		 * number branch below then handed back raw, separators unapplied.
		 * php answers "0" for it as for every value that rounds to zero. */
		d = 0;
	}
	if( nDec < 0 ){
		nDec = 0;
	}
	/* libc's %f, not the engine's formatter: php prints through its own
	 * snprintf here, so INF answers "inf" and NAN "nan" — and the engine's
	 * formatter caps the precision at 53 digits with a notice, where php
	 * honours whatever $decimals asks for. */
	nLen = snprintf(0,0,"%.*f",nDec,d);
	if( nLen < 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	zFmt = (char *)ph7_context_alloc_chunk(pCtx,(unsigned int)nLen + 1,FALSE,TRUE);
	if( zFmt == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	snprintf(zFmt,(size_t)nLen + 1,"%.*f",nDec,d);
	if( zFmt[0] < '0' || zFmt[0] > '9' ){
		/* Not a number at all (inf/nan): php hands its buffer straight back,
		 * without a sign, a separator or any padding. */
		ph7_result_string(pCtx,zFmt,nLen);
		return PH7_OK;
	}
	if( bNeg && d == 0 ){
		/* Rounded away to zero; php never answers "-0". */
		bNeg = 0;
	}
	/* php looks for '.' OR ',' — the decimal point its formatter produced. */
	zDot = 0;
	if( nDec > 0 ){
		int i;
		for( i = 0 ; i < nLen ; ++i ){
			if( zFmt[i] == '.' || zFmt[i] == ',' ){
				zDot = &zFmt[i];
				break;
			}
		}
	}
	nInt = zDot ? (int)(zDot - zFmt) : nLen;
	return NumberFormatEmit(pCtx,zFmt,nInt,bNeg,
		zDot ? zDot + 1 : 0,zDot ? nLen - nInt - 1 : 0,
		nDec,zPoint,nPoint,zSep,nSep);
}
/*
 * int intdiv(int $a, int $b)
 *  Integer division.
 * Parameters
 *  $a
 *   Number to be divided.
 *  $b
 *   Number which divides the $a.
 * Return
 *  The integer quotient of the division of $a by $b.
 */
PH7_PRIVATE int PH7_builtin_intdiv(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zGiven[64];
	sxi64 a,b;
	/* PHP requires exactly two arguments. */
	if( nArg != 2 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"intdiv() expects exactly 2 arguments, %d given",
			nArg
			);
	}
	/* Type-check argument 1 */
	if( ph7_value_is_array(apArg[0]) || ph7_value_is_object(apArg[0])
		|| ph7_value_is_resource(apArg[0]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"intdiv(): Argument #1 ($num1) must be of type int, %s given",
			VmValueGivenName(apArg[0],zGiven,sizeof(zGiven))
			);
	}
	if( ph7_value_is_string(apArg[0]) ){
		int len;
		const char *zStr = ph7_value_to_string(apArg[0], &len);
		if( SyStrIsNumeric(zStr, (sxu32)len, 0, 0) != SXRET_OK ){
			return PH7_VmThrowException(pCtx,
				"TypeError",
				"intdiv(): Argument #1 ($num1) must be of type int, string given"
				);
		}
	}
	/* Type-check argument 2 */
	if( ph7_value_is_array(apArg[1]) || ph7_value_is_object(apArg[1])
		|| ph7_value_is_resource(apArg[1]) ){
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"intdiv(): Argument #2 ($num2) must be of type int, %s given",
			VmValueGivenName(apArg[1],zGiven,sizeof(zGiven))
			);
	}
	if( ph7_value_is_string(apArg[1]) ){
		int len;
		const char *zStr = ph7_value_to_string(apArg[1], &len);
		if( SyStrIsNumeric(zStr, (sxu32)len, 0, 0) != SXRET_OK ){
			return PH7_VmThrowException(pCtx,
				"TypeError",
				"intdiv(): Argument #2 ($num2) must be of type int, string given"
				);
		}
	}
	/* Convert both arguments to int64 */
	{
		/* php's ZPP contract for the two int params (lossy float / float-string
		 * deprecations); the manual type checks above already covered arrays,
		 * objects and non-numeric strings with the same messages. */
		sxi32 rcArg = PH7_IntArgResolve(pCtx,apArg[0],"intdiv",1,"$num1","int",&a);
		if( rcArg != PH7_OK ){
			return rcArg;
		}
		rcArg = PH7_IntArgResolve(pCtx,apArg[1],"intdiv",2,"$num2","int",&b);
		if( rcArg != PH7_OK ){
			return rcArg;
		}
	}
	/* Check for division by zero */
	if( b == 0 ){
		return PH7_VmThrowException(pCtx,
			"DivisionByZeroError",
			"Division by zero"
			);
	}
	/* Check for overflow: PHP_INT_MIN / -1 */
	if( a == SMALLEST_INT64 && b == -1 ){
		return PH7_VmThrowException(pCtx,
			"ArithmeticError",
			"Division of PHP_INT_MIN by -1 is not an integer"
			);
	}
	/* Perform integer division */
	ph7_result_int64(pCtx, a / b);
	return PH7_OK;
}
/*
 * string dechex(int $number)
 *  Decimal to hexadecimal.
 * Parameters
 *  $number
 *   Decimal value to convert
 * Return
 *  Hexadecimal string representation of number
 */
PH7_PRIVATE int PH7_builtin_dechex(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_int64 iVal;
	if( nArg < 1 ){
		/* Missing arguments,return null */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* Extract the given number as a full 64-bit integer (PHP casts $num to int). */
	iVal = ph7_value_to_int64(apArg[0]);
	/* Format: the 'q' modifier emits the full unsigned 64-bit two's-complement,
	 * so a negative value prints all 16 hex digits like PHP. */
	ph7_result_string_format(pCtx,"%qx",iVal);
	return PH7_OK;
}
/*
 * string decoct(int $number)
 *  Decimal to Octal.
 * Parameters
 *  $number
 *   Decimal value to convert
 * Return
 *  Octal string representation of number
 */
PH7_PRIVATE int PH7_builtin_decoct(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_int64 iVal;
	if( nArg < 1 ){
		/* Missing arguments,return null */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* Extract the given number as a full 64-bit integer (PHP casts $num to int). */
	iVal = ph7_value_to_int64(apArg[0]);
	/* Format: the 'q' modifier emits the full unsigned 64-bit two's-complement. */
	ph7_result_string_format(pCtx,"%qo",iVal);
	return PH7_OK;
}
/*
 * string decbin(int $number)
 *  Decimal to binary.
 * Parameters
 *  $number
 *   Decimal value to convert
 * Return
 *  Binary string representation of number
 */
PH7_PRIVATE int PH7_builtin_decbin(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_int64 iVal;
	if( nArg < 1 ){
		/* Missing arguments,return null */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* Extract the given number as a full 64-bit integer (PHP casts $num to int). */
	iVal = ph7_value_to_int64(apArg[0]);
	/* Format: the 'q' modifier emits the full unsigned 64-bit two's-complement. */
	ph7_result_string_format(pCtx,"%qB",iVal);
	return PH7_OK;
}
/*
 * The three bytes php's _php_math_basetozval accepts BEFORE it starts reading
 * digits, and that no program is deprecated for writing:
 *
 *   - leading and trailing WHITESPACE, trimmed off both ends (' ', '\t', '\n',
 *     '\r', '\v', '\f' — a NUL is not whitespace and stays an invalid digit);
 *   - the base's own PREFIX, when the base is one that has one: `0x`/`0X` for 16,
 *     `0o`/`0O` for 8, `0b`/`0B` for 2. It is stripped only for the MATCHING base,
 *     which is why hexdec("0o17") still deprecates its `o` and base_convert with
 *     from_base 36 reads the `x` of "0x1f" as the digit 33.
 *
 * Both were treated as invalid characters here, so `hexdec("0xff")` — the literal
 * a program hands back to the engine after reading it out of source, and exactly
 * what nikic/php-parser passes — raised the ValueError the scope policy keeps for php's
 * DEPRECATED skipping instead of answering 255.
 *
 * On return the two out-parameters name the digit run; the caller decides what a
 * leftover non-digit means.
 */
static void MathBaseTrimPrefix(const char **pz,int *pn,int base)
{
	const char *z = *pz;
	const char *zEnd = z + *pn;
	while( z < zEnd && (z[0]==' '||z[0]=='\t'||z[0]=='\n'||z[0]=='\r'||z[0]=='\v'||z[0]=='\f') ){
		z++;
	}
	while( z < zEnd && (zEnd[-1]==' '||zEnd[-1]=='\t'||zEnd[-1]=='\n'
	                 || zEnd[-1]=='\r'||zEnd[-1]=='\v'||zEnd[-1]=='\f') ){
		zEnd--;
	}
	if( zEnd - z >= 2 && z[0] == '0' ){
		int c = z[1];
		if( (base == 16 && (c=='x'||c=='X'))
		 || (base == 8  && (c=='o'||c=='O'))
		 || (base == 2  && (c=='b'||c=='B')) ){
			z += 2;
		}
	}
	*pz = z;
	*pn = (int)(zEnd - z);
}
/*
 * Convert a base-2/8/16 digit string to a number, mirroring PHP's
 * _php_math_basetozval (ext/standard/math.c) so hexdec/octdec/bindec agree with
 * php byte-for-byte: trim the ends and the base prefix (above), then walk every
 * byte, decode a digit (0-9,a-z,A-Z) or skip any invalid one, accumulate into a
 * signed 64-bit integer and transparently promote to a double once the value
 * would overflow PHP_INT_MAX. The context result is set to an int when it fits,
 * otherwise a float — PHP returns a float for values above PHP_INT_MAX (e.g.
 * hexdec("ffffffffffffffff") == 1.8446744073709552E+19).
 * A byte >= 0x80 (e.g. a UTF-8 continuation) matches none of the digit ranges and
 * is skipped, so leading/interior multibyte junk is ignored like php.
 * Note: php also raises E_DEPRECATED for skipped invalid characters; that notice
 * is not emitted here (a deprecation-fidelity residual, value is correct).
 */
static void MathBaseToNumber(ph7_context *pCtx,const char *zStr,int nLen,int base)
{
	sxi64 num = 0;      /* Integer accumulator */
	double fnum = 0;    /* Float accumulator (used once num would overflow) */
	int mode = 0;       /* 0 -> integer accumulation, 1 -> switched to float */
	sxi64 cutoff = SXI64_HIGH / base;      /* PHP_INT_MAX / base */
	int cutlim = (int)(SXI64_HIGH % base); /* PHP_INT_MAX % base */
	int bIgnored = 0;   /* any character skipped below? php deprecates that */
	int i;
	MathBaseTrimPrefix(&zStr,&nLen,base);
	for( i = 0 ; i < nLen ; ++i ){
		int c = (unsigned char)zStr[i];
		if( c >= '0' && c <= '9' ){
			c -= '0';
		}else if( c >= 'A' && c <= 'Z' ){
			c -= 'A' - 10;
		}else if( c >= 'a' && c <= 'z' ){
			c -= 'a' - 10;
		}else{
			bIgnored = 1;
			continue; /* Not a digit character: skip */
		}
		if( c >= base ){
			bIgnored = 1;
			continue; /* Digit out of range for this base: skip */
		}
		if( mode == 0 ){
			if( num < cutoff || (num == cutoff && c <= cutlim) ){
				num = num * base + c;
				continue;
			}
			/* Adding this digit would overflow the 64-bit integer: fall back to
			 * float accumulation, seeding it with the value gathered so far. */
			fnum = (double)num;
			mode = 1;
		}
		fnum = fnum * base + c;
	}
	if( bIgnored ){
		/* php 8 skips characters that are not valid digits for this base and only
		 * DEPRECATES the skipping; the scope policy rejects the deprecated surface loudly, so this
		 * ValueError ABORTS the call (the result stored below never reaches the caller
		 * — the OP_CALL boundary reports the throw for us, VmHostFuncThrowRc).
		 * Twin-pinned by base_invalid_chars_abort{,_zend}.phpt. */
		PH7_VmThrowException(pCtx,"ValueError",
			"Invalid characters passed for attempted conversion");
		return;
	}
	if( mode == 1 ){
		ph7_result_double(pCtx,fnum);
	}else{
		ph7_result_int64(pCtx,num);
	}
}
/*
 * int64 hexdec(string $hex_string)
 *  Hexadecimal to decimal.
 * Parameters
 *  $hex_string
 *   The hexadecimal string to convert
 * Return
 *  The decimal representation of hex_string (int, or float on overflow)
 */
PH7_PRIVATE int PH7_builtin_hexdec(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zString;
	int nLen;
	if( nArg < 1 ){
		/* Missing arguments,return -1 */
		ph7_result_int(pCtx,-1);
		return PH7_OK;
	}
	if( ph7_value_is_array(apArg[0]) || ph7_value_is_resource(apArg[0])
	 || PH7_ArgIsUnstringableObject(apArg[0]) ){
		/* PHP 8 throws a catchable TypeError for a non-string-coercible argument. */
		char zBuf[64];
		return PH7_VmThrowException(pCtx,"TypeError",
			"hexdec(): Argument #1 ($hex_string) must be of type string, %s given",
			VmValueGivenName(apArg[0],zBuf,sizeof(zBuf)));
	}
	/* PHP's `string` ZPP renders scalars/null to their string form and then
	 * hex-parses that (hexdec(255) == hexdec("255") == 0x255), so route every
	 * non-throwing value through ph7_value_to_string rather than reading it as
	 * a decimal integer. */
	zString = ph7_value_to_string(apArg[0],&nLen);
	MathBaseToNumber(pCtx,zString,nLen,16);
	return PH7_OK;
}
/*
 * int64 bindec(string $bin_string)
 *  Binary to decimal.
 * Parameters
 *  $bin_string
 *   The binary string to convert
 * Return
 *  Returns the decimal equivalent of the binary number represented by the binary_string argument.
 */
PH7_PRIVATE int PH7_builtin_bindec(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zString;
	int nLen;
	if( nArg < 1 ){
		/* Missing arguments,return -1 */
		ph7_result_int(pCtx,-1);
		return PH7_OK;
	}
	if( ph7_value_is_array(apArg[0]) || ph7_value_is_resource(apArg[0])
	 || PH7_ArgIsUnstringableObject(apArg[0]) ){
		/* PHP 8 throws a catchable TypeError for a non-string-coercible argument. */
		char zBuf[64];
		return PH7_VmThrowException(pCtx,"TypeError",
			"bindec(): Argument #1 ($binary_string) must be of type string, %s given",
			VmValueGivenName(apArg[0],zBuf,sizeof(zBuf)));
	}
	/* PHP's `string` ZPP renders scalars/null to their string form and then
	 * binary-parses that (bindec(11) == bindec("11") == 3). */
	zString = ph7_value_to_string(apArg[0],&nLen);
	MathBaseToNumber(pCtx,zString,nLen,2);
	return PH7_OK;
}
/*
 * int64 octdec(string $oct_string)
 *  Octal to decimal.
 * Parameters
 *  $oct_string
 *   The octal string to convert
 * Return
 *  Returns the decimal equivalent of the octal number represented by the octal_string argument.
 */
PH7_PRIVATE int PH7_builtin_octdec(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zString;
	int nLen;
	if( nArg < 1 ){
		/* Missing arguments,return -1 */
		ph7_result_int(pCtx,-1);
		return PH7_OK;
	}
	if( ph7_value_is_array(apArg[0]) || ph7_value_is_resource(apArg[0])
	 || PH7_ArgIsUnstringableObject(apArg[0]) ){
		/* PHP 8 throws a catchable TypeError for a non-string-coercible argument. */
		char zBuf[64];
		return PH7_VmThrowException(pCtx,"TypeError",
			"octdec(): Argument #1 ($octal_string) must be of type string, %s given",
			VmValueGivenName(apArg[0],zBuf,sizeof(zBuf)));
	}
	/* PHP's `string` ZPP renders scalars/null to their string form and then
	 * octal-parses that (octdec(11) == octdec("11") == 9). */
	zString = ph7_value_to_string(apArg[0],&nLen);
	MathBaseToNumber(pCtx,zString,nLen,8);
	return PH7_OK;
}
/*
 * srand([int $seed])
 * mt_srand([int $seed])
 *  Seed the random number generator.
 * Parameters
 * $seed
 *  Optional seed value. php truncates it to 32 bits; a missing seed reseeds
 *  from OS entropy (a "random" seed), matching php's GENERATE_SEED().
 * Return
 *  null.
 * Note:
 *  srand()/mt_srand() are aliases (php 7.1+ backs both rand() and mt_rand()
 *  with the same MT19937). They reset only the userland generator, never the
 *  engine's internal RC4 entropy, so a seed makes rand()/mt_rand()/shuffle/
 *  str_shuffle/array_rand reproducible without disturbing object ids or uniqid.
 */
PH7_PRIVATE int PH7_builtin_srand(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	sxu32 nSeed;
	int bLegacy = nArg > 1 && ph7_value_to_int64(apArg[1]) == PH7_MT_RAND_PHP;
	if( bLegacy ){
		/* php 8.3 deprecated the legacy generator; the message carries no
		 * function prefix there. */
		PH7_VmThrowError(pCtx->pVm,0,8192 /* E_DEPRECATED */,
			"The MT_RAND_PHP variant of Mt19937 is deprecated");
	}
	if( nArg > 0 && (apArg[0]->iFlags & MEMOBJ_NULL) == 0 ){
		/* php truncates the (weakly int-coerced) seed to 32 bits. */
		nSeed = (sxu32)ph7_value_to_int64(apArg[0]);
	}else{
		/* NULL is the declared default and means "no seed given": php reseeds
		 * from entropy for it, where this read it as the integer 0 — so
		 * `mt_srand($cfg['seed'] ?? null)` pinned every run to one sequence. */
		/* No seed: reseed from OS entropy, like php's GENERATE_SEED(). */
		if( SyOSCSPRNG((void *)&nSeed,sizeof(nSeed)) != SXRET_OK ){
			nSeed = PH7_VmRandomNum(pCtx->pVm);
		}
	}
	/* $mode picks the GENERATOR, and php reads it as an equality test against
	 * MT_RAND_PHP alone: every other value, valid or not, is MT19937. It was
	 * declared in the signature and read by nothing, so a program that seeded
	 * with MT_RAND_PHP to reproduce a recorded sequence silently got a different
	 * one — and the constant naming it was undefined, so the call was a fatal. */
	PH7_VmMtSrand(pCtx->pVm,nSeed,bLegacy);
	ph7_result_null(pCtx);
	return PH7_OK;
}
#ifndef PH7_DISABLE_DISK_IO
/*
 * string base_convert(string $number,int $frombase,int $tobase)
 *  Convert a number between arbitrary bases.
 * Parameters
 * $number
 *  The number to convert
 * $frombase
 *  The base number is in
 * $tobase
 *  The base to convert number to
 * Return
 *  Number converted to base tobase
 */
PH7_PRIVATE int PH7_builtin_base_convert(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	static const char zDigits[] = "0123456789abcdefghijklmnopqrstuvwxyz";
	int nLen,iFbase,iTobase,i;
	int bIgnored;
	ph7_int64 iFbase64,iTobase64;
	const char *zNum;
	/* php's _php_math_basetozval: an int while the next digit keeps it at or
	 * below PHP_INT_MAX, a double from that digit on */
	sxi64 iNum = 0,iCutoff;
	int iCutlim,bReal = 0;
	double rNum = 0;
	if( nArg < 3 ){
		/* Return the empty string*/
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	/* Base numbers. Read them as 64-bit so an out-of-range base can't wrap through
	 * a 32-bit truncation back into the 2..36 window and bypass the check below. */
	iFbase64 = ph7_value_to_int64(apArg[1]);
	iTobase64 = ph7_value_to_int64(apArg[2]);
	/* PHP 8 throws a catchable ValueError for a base outside 2..36; from_base
	 * is validated before to_base, both before the string is even parsed. */
	if( iFbase64 < 2 || iFbase64 > 36 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"base_convert(): Argument #2 ($from_base) must be between 2 and 36 (inclusive)");
	}
	if( iTobase64 < 2 || iTobase64 > 36 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"base_convert(): Argument #3 ($to_base) must be between 2 and 36 (inclusive)");
	}
	/* Both bases are now known to fit in [2,36], so the int form is exact. */
	iFbase  = (int)iFbase64;
	iTobase = (int)iTobase64;
	/* Parse the input number in from_base. Every base is handled the same way:
	 * digits 0-9 then a-z/A-Z map to 0-35; a character that is not a valid digit for
	 * from_base is ignored, and php raises an E_DEPRECATED saying so. */
	if( ph7_value_is_null(apArg[0]) ){
		return PH7_VmThrowException(pCtx,"TypeError",
			"base_convert(): Argument #1 ($num) must be of type string, null given");
	}
	zNum = ph7_value_to_string(apArg[0],&nLen);
	bIgnored = 0;
	MathBaseTrimPrefix(&zNum,&nLen,iFbase);
	iCutoff = SXI64_HIGH / iFbase;
	iCutlim = (int)(SXI64_HIGH % iFbase);
	for( i = 0 ; i < nLen ; ++i ){
		int c = (unsigned char)zNum[i];
		int d;
		if( c >= '0' && c <= '9' ){
			d = c - '0';
		}else if( c >= 'a' && c <= 'z' ){
			d = c - 'a' + 10;
		}else if( c >= 'A' && c <= 'Z' ){
			d = c - 'A' + 10;
		}else{
			d = 99;
		}
		if( d >= iFbase ){
			/* Not a valid digit for this base: php skips it and deprecates the skip. */
			bIgnored = 1;
			continue;
		}
		if( !bReal ){
			if( iNum < iCutoff || (iNum == iCutoff && d <= iCutlim) ){
				iNum = iNum * iFbase + d;
				continue;
			}
			rNum = (double)iNum;
			bReal = 1;
		}
		rNum = rNum * iFbase + d;
	}
	if( bIgnored ){
		/* the scope policy rejects php's deprecated surface loudly, and a throw ABORTS the call —
		 * the conversion below is not reached. See MathBaseToNumber's twin. */
		return PH7_VmThrowException(pCtx,"ValueError",
			"Invalid characters passed for attempted conversion");
	}
	if( bReal ){
		/* php's _php_math_zvaltobase for a double: floor it, refuse an
		 * infinity, then peel digits with fmod() while the quotient is >= 1 --
		 * so the low digits are the double's, not the input's */
		char zOut[1100];
		int n = (int)sizeof(zOut);
		double rVal = floor(rNum);
		if( rVal == HUGE_VAL || rVal == -HUGE_VAL ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"An infinite value cannot be converted to base %d",iTobase);
		}
		do{
			zOut[--n] = zDigits[(int)fmod(rVal,(double)iTobase)];
			rVal /= iTobase;
		}while( n > 0 && fabs(rVal) >= 1 );
		ph7_result_string(pCtx,&zOut[n],(int)sizeof(zOut) - n);
		return PH7_OK;
	}
	/* Format the result in to_base using lowercase digits. */
	if( iNum == 0 ){
		ph7_result_string(pCtx,"0",1);
	}else{
		char zOut[70]; /* base-2 of a 64-bit value fits in 64 digits */
		int n = 0,j;
		sxu64 uNum = (sxu64)iNum;
		while( uNum > 0 ){
			zOut[n++] = zDigits[uNum % (sxu64)iTobase];
			uNum /= (sxu64)iTobase;
		}
		/* Digits were produced least-significant first: reverse in place. */
		for( j = 0 ; j < n/2 ; ++j ){
			char t = zOut[j];
			zOut[j] = zOut[n - 1 - j];
			zOut[n - 1 - j] = t;
		}
		ph7_result_string(pCtx,zOut,n);
	}
	return PH7_OK;
}
#endif /* PH7_DISABLE_DISK_IO */
#endif /* PH7_DISABLE_BUILTIN_FUNC */
