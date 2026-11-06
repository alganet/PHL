/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
#include <locale.h>
/* filter_var(FILTER_VALIDATE_FLOAT) parses with libc strtod directly because it
 * needs errno==ERANGE to reject out-of-range magnitudes; SyStrToReal (also
 * strtod-backed nowadays) exposes no range-error signal. */
#include <stdlib.h>  /* strtod */
#include <math.h>    /* HUGE_VAL */
#include <errno.h>   /* ERANGE (strtod range-error signal) */
#include <stdio.h>   /* snprintf (printf-family float conversions — correctly
                      * rounded digits like php's zend_dtoa; see PH7_InputFormat) */
/*
 * A php int argument read as a C int for a LENGTH, a LIMIT, a POSITION or a MODE:
 * the whole 64-bit value saturated onto the int range, so a value past 32 bits
 * keeps php's outcome ("too big", "invalid", "negative") instead of wrapping onto
 * a small one -- str_pad("a", 3, "-", 4294967297) is php's ValueError, not
 * STR_PAD_RIGHT. Not for BIT FLAGS, whose high bits php simply ignores.
 */
PH7_PRIVATE int PH7_ValueToIntSat(ph7_value *pVal)
{
	ph7_int64 i = ph7_value_to_int64(pVal);
	if( i > 2147483647 ){
		return 2147483647;
	}
	if( i < -2147483647 - 1 ){
		return -2147483647 - 1;
	}
	return (int)i;
}
/* Shared ZPP helper for `int` parameters — defined OUTSIDE the
 * PH7_DISABLE_BUILTIN_FUNC guard because hashmap.c (array_slice) and
 * builtin_math.c (intdiv) call it and both compile in the tiny build. */
PH7_PRIVATE sxi32 PH7_IntArgResolve(
	ph7_context *pCtx,
	ph7_value *pArg,
	const char *zFunc,
	int iArgNum,
	const char *zParamName,
	const char *zTypeStr,
	sxi64 *pOut
){
	if( pCtx->pArgMap && pCtx->pArgMap->bStrict
	 && (ph7_value_is_float(pArg) || ph7_value_is_string(pArg) || ph7_value_is_bool(pArg)) ){
		/* strict_types: no coercion at all -- what a builtin screening its own
		 * int argument meets here never passed the shared strict screen */
		char zBuf[64];
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"%s(): Argument #%d (%s) must be of type %s, %s given",
			zFunc,iArgNum,zParamName,zTypeStr,VmValueGivenName(pArg,zBuf,sizeof(zBuf))
			);
	}
	if( ph7_value_is_null(pArg) ){
		/* php only DEPRECATES passing null to a non-nullable internal param; PHL
		 * targets php's non-deprecated surface and rejects it with the TypeError
		 * php will eventually raise. */
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"%s(): Argument #%d (%s) must be of type %s, null given",
			zFunc,iArgNum,zParamName,zTypeStr
			);
	}
	if( ph7_value_is_float(pArg) ){
		double dVal = ph7_value_to_double(pArg);
		sxi64 iVal;
		/* php: NAN/INF/out-of-int64-range floats fail ZPP outright */
		if( !PH7_RealFitsInt64(dVal) ){
			return PH7_VmThrowException(pCtx,
				"TypeError",
				"%s(): Argument #%d (%s) must be of type %s, float given",
				zFunc,iArgNum,zParamName,zTypeStr
				);
		}
		iVal = (sxi64)dVal;
		if( (double)iVal != dVal ){
			/* php DEPRECATES a lossy float->int; PHL rejects it (the value is not
			 * representable as int). */
			return PH7_VmThrowException(pCtx,
				"TypeError",
				"%s(): Argument #%d (%s) must be of type %s, float given",
				zFunc,iArgNum,zParamName,zTypeStr
				);
		}
		*pOut = iVal;
		return PH7_OK;
	}
	if( ph7_value_is_string(pArg) ){
		const char *zNum;
		int nSlen;
		int i,bFloat = 0;
		if( !PH7_MemObjStringIsNumeric(pArg) ){
			return PH7_VmThrowException(pCtx,
				"TypeError",
				"%s(): Argument #%d (%s) must be of type %s, string given",
				zFunc,iArgNum,zParamName,zTypeStr
				);
		}
		zNum = ph7_value_to_string(pArg,&nSlen);
		for( i = 0 ; i < nSlen ; i++ ){
			if( zNum[i] == '.' || zNum[i] == 'e' || zNum[i] == 'E' ){
				bFloat = 1;
				break;
			}
		}
		if( bFloat ){
			double dVal = 0;
			sxi64 iVal;
			SyStrToReal(zNum,(sxu32)nSlen,(void *)&dVal,0);
			if( !PH7_RealFitsInt64(dVal) ){
				return PH7_VmThrowException(pCtx,
					"TypeError",
					"%s(): Argument #%d (%s) must be of type %s, string given",
					zFunc,iArgNum,zParamName,zTypeStr
					);
			}
			iVal = (sxi64)dVal;
			if( (double)iVal != dVal ){
				/* php DEPRECATES a lossy float-string->int; PHL rejects it. */
				return PH7_VmThrowException(pCtx,
					"TypeError",
					"%s(): Argument #%d (%s) must be of type %s, string given",
					zFunc,iArgNum,zParamName,zTypeStr
					);
			}
			*pOut = iVal;
			return PH7_OK;
		}
		*pOut = ph7_value_to_int64(pArg);
		return PH7_OK;
	}
	if( !ph7_value_is_int(pArg) && !ph7_value_is_bool(pArg) ){
		/* Arrays, resources and objects: php names the class for objects */
		const char *zType = ph7_type_name(pArg);
		if( ph7_value_is_object(pArg) ){
			ph7_class_instance *pInst = (ph7_class_instance *)pArg->x.pOther;
			if( pInst && pInst->pClass ){
				zType = SyStringData(&pInst->pClass->sName);
			}
		}
		return PH7_VmThrowException(pCtx,
			"TypeError",
			"%s(): Argument #%d (%s) must be of type %s, %s given",
			zFunc,iArgNum,zParamName,zTypeStr,zType
			);
	}
	*pOut = ph7_value_to_int64(pArg);
	return PH7_OK;
}

/* This file implement built-in 'foreign' functions for the PH7 engine */
/*
 * Section:
 *    Variable handling Functions.
 * Status:
 *    Stable.
 */
/*
 * bool is_bool($var)
 *  Finds out whether a variable is a boolean.
 * Parameters
 *   $var: The variable being evaluated.
 * Return
 *  TRUE if var is a boolean. False otherwise.
 */
static int PH7_builtin_is_bool(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int res = 0; /* Assume false by default */
	if( nArg > 0 ){
		res = ph7_value_is_bool(apArg[0]);
	}
	/* Query result */
	ph7_result_bool(pCtx,res);
	return PH7_OK;
}
/*
 * bool is_float($var)
 * bool is_double($var)
 *  Finds out whether a variable is a float.
 * Parameters
 *   $var: The variable being evaluated.
 * Return
 *  TRUE if var is a float. False otherwise.
 */
static int PH7_builtin_is_float(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int res = 0; /* Assume false by default */
	if( nArg > 0 ){
		res = ph7_value_is_float(apArg[0]);
	}
	/* Query result */
	ph7_result_bool(pCtx,res);
	return PH7_OK;
}
/*
 * bool is_int($var)
 * bool is_integer($var)
 * bool is_long($var)
 *  Finds out whether a variable is an integer.
 * Parameters
 *   $var: The variable being evaluated.
 * Return
 *  TRUE if var is an integer. False otherwise.
 */
static int PH7_builtin_is_int(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int res = 0; /* Assume false by default */
	if( nArg > 0 ){
		/* Strict PHP identity: a float is never an int, even when it holds an
		 * integer value (1.0). An integer-valued real carries both MEMOBJ_INT
		 * (cached) and MEMOBJ_REAL, so REAL must be excluded here. */
		res = ph7_value_is_int(apArg[0]) && !ph7_value_is_float(apArg[0]);
	}
	/* Query result */
	ph7_result_bool(pCtx,res);
	return PH7_OK;
}
/*
 * bool is_string($var)
 *  Finds out whether a variable is a string.
 * Parameters
 *   $var: The variable being evaluated.
 * Return
 *  TRUE if var is string. False otherwise.
 */
static int PH7_builtin_is_string(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int res = 0; /* Assume false by default */
	if( nArg > 0 ){
		res = ph7_value_is_string(apArg[0]);
	}
	/* Query result */
	ph7_result_bool(pCtx,res);
	return PH7_OK;
}
/*
 * bool is_null($var)
 *  Finds out whether a variable is NULL.
 * Parameters
 *   $var: The variable being evaluated.
 * Return
 *  TRUE if var is NULL. False otherwise.
 */
static int PH7_builtin_is_null(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int res = 0; /* Assume false by default */
	if( nArg > 0 ){
		res = ph7_value_is_null(apArg[0]);
	}
	/* Query result */
	ph7_result_bool(pCtx,res);
	return PH7_OK;
}
/*
 * bool is_numeric($var)
 *  Find out whether a variable is NULL.
 * Parameters
 *  $var: The variable being evaluated.
 * Return
 *  True if var is numeric. False otherwise.
 */
static int PH7_builtin_is_numeric(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int res = 0; /* Assume false by default */
	if( nArg > 0 ){
		/* Strict PHP semantics: only int/float and numeric strings are numeric.
		 * PHL's lenient helper also reports booleans as numeric (they coerce for
		 * arithmetic), but php's is_numeric() rejects true/false, so exclude
		 * MEMOBJ_BOOL here. */
		res = ph7_value_is_numeric(apArg[0]) && !ph7_value_is_bool(apArg[0]);
	}
	/* Query result */
	ph7_result_bool(pCtx,res);
	return PH7_OK;
}
/*
 * bool is_scalar($var)
 *  Find out whether a variable is a scalar.
 * Parameters
 *  $var: The variable being evaluated.
 * Return
 *  True if var is scalar. False otherwise.
 */
static int PH7_builtin_is_scalar(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int res = 0; /* Assume false by default */
	if( nArg > 0 ){
		/* Strict PHP semantics: scalars are int/float/string/bool. PHL's
		 * MEMOBJ_SCALAR bucket also includes NULL, but php's is_scalar(null) is
		 * false, so exclude the NULL case. */
		res = ph7_value_is_scalar(apArg[0]) && !ph7_value_is_null(apArg[0]);
	}
	/* Query result */
	ph7_result_bool(pCtx,res);
	return PH7_OK;
}
/*
 * bool is_array($var)
 *  Find out whether a variable is an array.
 * Parameters
 *  $var: The variable being evaluated.
 * Return
 *  True if var is an array. False otherwise.
 */
static int PH7_builtin_is_array(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int res = 0; /* Assume false by default */
	if( nArg > 0 ){
		res = ph7_value_is_array(apArg[0]);
	}
	/* Query result */
	ph7_result_bool(pCtx,res);
	return PH7_OK;
}
/*
 * bool is_object($var)
 *  Find out whether a variable is an object.
 * Parameters
 *  $var: The variable being evaluated.
 * Return
 *  True if var is an object. False otherwise.
 */
static int PH7_builtin_is_object(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int res = 0; /* Assume false by default */
	if( nArg > 0 ){
		res = ph7_value_is_object(apArg[0]);
	}
	/* Query result */
	ph7_result_bool(pCtx,res);
	return PH7_OK;
}
/*
 * bool is_resource($var)
 *  Find out whether a variable is a resource.
 * Parameters
 *  $var: The variable being evaluated.
 * Return
 *  True if a resource. False otherwise.
 */
static int PH7_builtin_is_resource(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int res = 0; /* Assume false by default */
	if( nArg > 0 && ph7_value_is_resource(apArg[0]) ){
		/* A handle closed via fclose()/closedir()/pclose() is no longer a
		 * live resource — php's is_resource() returns false for it. */
		res = !PH7_VfsResourceIsClosed(apArg[0]->x.pOther);
	}
	ph7_result_bool(pCtx,res);
	return PH7_OK;
}
/*
 * float floatval($var)
 *  Get float value of a variable.
 * Parameter
 *  $var: The variable being processed.
 * Return
 *  the float value of a variable.
 */
static int PH7_builtin_floatval(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	if( nArg < 1 ){
		/* return 0.0 */
		ph7_result_double(pCtx,0);
	}else{
		double dval;
		/* Perform the cast */
		dval = ph7_value_to_double(apArg[0]);
		ph7_result_double(pCtx,dval);
	}
	return PH7_OK;
}
/*
 * One C strtol() run, which is what php's intval() calls (ZEND_STRTOL in
 * ext/standard/type.c). The rules are strtol's, not php's own numeric-string
 * ones, and every one of them is observable:
 *  - leading whitespace, then at most ONE sign;
 *  - base 16 skips an optional "0x"/"0X"; base 0 PICKS the base from the same
 *    prefix ("0x" -> 16, a leading "0" -> 8, otherwise 10);
 *  - the scan stops at the first byte the base cannot spell, so "12ag" in base
 *    16 is 0x12a and "0x0x1" is 0;
 *  - a base outside 2..36 makes strtol answer 0 -- php raises nothing for it;
 *  - the result SATURATES at PHP_INT_MAX/PHP_INT_MIN instead of wrapping.
 * `iPreSign` is the sign php pastes in FRONT of the string it hands over (see
 * IntvalStrToInt64): a sign already consumed, so neither whitespace nor a
 * second sign may follow it.
 */
static sxi64 IntvalStrtol(int iPreSign,const char *zIn,int nLen,int iBase)
{
	sxu64 uLimit,uCutoff,uAcc = 0;
	int iCutlim,iSign = 1,bAny = 0,bOvf = 0;
	int i = 0;
	if( iPreSign ){
		iSign = (iPreSign == '-') ? -1 : 1;
	}else{
		while( i < nLen && SyisSpace((unsigned char)zIn[i]) ){
			i++;
		}
		if( i < nLen && (zIn[i] == '-' || zIn[i] == '+') ){
			iSign = (zIn[i] == '-') ? -1 : 1;
			i++;
		}
	}
	if( (iBase == 0 || iBase == 16) && i + 1 < nLen
	 && zIn[i] == '0' && (zIn[i+1] == 'x' || zIn[i+1] == 'X') ){
		i += 2;
		iBase = 16;
	}else if( (iBase == 0 || iBase == 2) && i + 2 < nLen
	 && zIn[i] == '0' && (zIn[i+1] == 'b' || zIn[i+1] == 'B')
	 && (zIn[i+2] == '0' || zIn[i+2] == '1') ){
		/* The conversion accepts a binary prefix of its own, on TOP of the one
		 * IntvalStrToInt64 strips -- which is why intval("0b0b1",2) is 1 and a
		 * THIRD prefix stops the scan: intval("0b0b0b1",2) is 0. It is also the
		 * only prefix reader a base that NARROWED to 0 or 2 gets, since the
		 * strip upstream reads the base at full width. */
		i += 2;
		iBase = 2;
	}else if( iBase == 0 ){
		iBase = (i < nLen && zIn[i] == '0') ? 8 : 10;
	}
	if( iBase < 2 || iBase > 36 ){
		return 0;
	}
	/* strtol's own overflow test: the magnitude a negative result may reach is
	 * one larger than a positive one, so the cutoff is computed per sign. */
	uLimit  = (iSign < 0) ? (sxu64)SXI64_HIGH + 1 : (sxu64)SXI64_HIGH;
	uCutoff = uLimit / (sxu64)iBase;
	iCutlim = (int)(uLimit % (sxu64)iBase);
	for( ; i < nLen ; ++i ){
		int c = (unsigned char)zIn[i];
		if( c >= '0' && c <= '9' ){
			c -= '0';
		}else if( c >= 'A' && c <= 'Z' ){
			c -= 'A' - 10;
		}else if( c >= 'a' && c <= 'z' ){
			c -= 'a' - 10;
		}else{
			break;
		}
		if( c >= iBase ){
			break;
		}
		bAny = 1;
		if( bOvf || uAcc > uCutoff || (uAcc == uCutoff && c > iCutlim) ){
			bOvf = 1;   /* keep consuming digits, the answer is pinned */
			continue;
		}
		uAcc = uAcc * (sxu64)iBase + (sxu64)c;
	}
	if( bOvf ){
		return (iSign < 0) ? (-(sxi64)SXI64_HIGH - 1) : (sxi64)SXI64_HIGH;
	}
	if( !bAny ){
		return 0;
	}
	if( iSign < 0 ){
		/* uAcc may be exactly 2^63 here, which no sxi64 holds: PHP_INT_MIN is
		 * its negation and negating the SIGNED value would be undefined. */
		return (uAcc == (sxu64)SXI64_HIGH + 1) ? (-(sxi64)SXI64_HIGH - 1) : -(sxi64)uAcc;
	}
	return (sxi64)uAcc;
}
/*
 * php's intval() string path. strtol() knows "0x" but not "0b", so php strips a
 * binary prefix ITSELF -- for base 2 and for base 0 -- by building a fresh
 * string out of the sign it found and the bytes past the "0b", and running
 * strtol over THAT. The rebuild is observable, because strtol then runs its
 * whole prelude again over the remainder: `intval("0b-1",2)` is -1 and
 * `intval("0b 1",0)` is 1, while a sign BEFORE the prefix is already spent, so
 * `intval("-0b-1",2)` is 0. php hands strtol() the C string, so an embedded NUL
 * truncates: intval("12\0 34",16) is 0x12. That truncation is copied too.
 */
static sxi64 IntvalStrToInt64(const char *zIn,int nLen,sxi64 iBase64,int iBase)
{
	int i = 0;
	/* An embedded NUL ends the string for strtol(). */
	while( i < nLen && zIn[i] != 0 ){
		i++;
	}
	nLen = i;
	i = 0;
	while( i < nLen && SyisSpace((unsigned char)zIn[i]) ){
		i++;
	}
	/* php's own strip reads the base at FULL width, one step before the narrowing
	 * cast the conversion below gets -- so base 2^32+2 does not strip here even
	 * though it converts in base 2. Only when something FOLLOWS the prefix, too:
	 * "0b" alone stays a base-2 zero. */
	if( (iBase64 == 0 || iBase64 == 2) && nLen - i > 2 ){
		int off = (zIn[i] == '-' || zIn[i] == '+') ? 1 : 0;
		if( zIn[i+off] == '0' && (zIn[i+off+1] == 'b' || zIn[i+off+1] == 'B') ){
			int iPreSign = off ? (unsigned char)zIn[i] : 0;
			i += off + 2;
			return IntvalStrtol(iPreSign,&zIn[i],nLen - i,2);
		}
	}
	return IntvalStrtol(0,zIn,nLen,iBase);
}
/*
 * int intval(mixed $value, int $base = 10)
 *  Get integer value of a variable.
 * Parameters
 *  $value: The variable being processed.
 *  $base: The base $value is written in -- read ONLY when $value is a string
 *   and the base is not 10. Every other value takes the ordinary int cast and
 *   ignores $base entirely, an out-of-range one included.
 * Return
 *  the int value of a variable.
 */
static int PH7_builtin_intval(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	if( nArg < 1 ){
		/* return 0 */
		ph7_result_int(pCtx,0);
	}else{
		sxi64 iVal;
		sxi64 iBase = 10;
		if( nArg > 1 ){
			iBase = ph7_value_to_int64(apArg[1]);
		}
		if( iBase != 10 && ph7_value_is_string(apArg[0]) ){
			/* The only path php reads $base on -- and the "is it 10?" test above is
			 * the LAST thing to see the argument at full width. Everything past it
			 * is strtol's `int base` parameter, which php reaches through a plain
			 * narrowing cast, so a base of 2^32+16 really does read as 16 and
			 * PHP_INT_MIN really does read as 0 (auto-detect). Spelled through
			 * unsigned arithmetic because the two's-complement wrap of an
			 * out-of-range signed conversion is implementation-defined. */
			int nLen;
			const char *zVal = ph7_value_to_string(apArg[0],&nLen);
			sxu32 uB = (sxu32)((sxu64)iBase & 0xFFFFFFFF);
			int iB = (uB <= (sxu32)SXI32_HIGH)
				? (int)uB : -(int)(SXU32_HIGH - uB) - 1;
			iVal = IntvalStrToInt64(zVal,nLen,iBase,iB);
		}else{
			/* Perform the cast -- the same one the `(int)` operator performs, so
			 * a float no int can hold warns here too. */
			PH7_MemObjWarnIntCast(apArg[0]);
			iVal = ph7_value_to_int64(apArg[0]);
		}
		ph7_result_int64(pCtx,iVal);
	}
	return PH7_OK;
}
/*
 * string strval($var)
 *  Get the string representation of a variable.
 * Parameter
 *  $var: The variable being processed.
 * Return
 *  the string value of a variable.
 */
static int PH7_builtin_strval(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	if( nArg < 1 ){
		/* return NULL */
		ph7_result_null(pCtx);
	}else{
		const char *zVal;
		int iLen = 0; /* cc -O6 warning */
		/* Perform the cast. It is the USER-VISIBLE one: strval() is php's
		 * (string) cast spelled as a function, so an object with no
		 * __toString() throws there too (it used to answer "Object"). */
		sxi32 rcSv = PH7_ValueToStringUV(pCtx,apArg[0],&zVal,&iLen);
		if( rcSv != SXRET_OK ){
			return rcSv;
		}
		ph7_result_string(pCtx,zVal,iLen);
	}
	return PH7_OK;
}
/*
 * bool boolval($var)
 *  Get the boolean value of a variable.
 * Parameter
 *  $var: The variable being processed.
 * Return
 *  the bool value of a variable.
 */
static int PH7_builtin_boolval(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int bVal;
	if( nArg != 1 ){
		return PH7_VmThrowException(pCtx,
			"ArgumentCountError",
			"boolval() expects exactly 1 argument, %d given",
			nArg
			);
	}
	/* Perform the cast */
	bVal = ph7_value_to_bool(apArg[0]);
	ph7_result_bool(pCtx,bVal);
	return PH7_OK;
}
/*
 * bool empty($var)
 *  Determine whether a variable is empty.
 * Parameters
 *   $var: The variable being checked.
 * Return
 *  0 if var has a non-empty and non-zero value.1 otherwise.
 */
static int PH7_builtin_empty(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int res = 1; /* Assume empty by default */
	if( nArg > 0 ){
		res = ph7_value_is_empty(apArg[0]);
	}
	ph7_result_bool(pCtx,res);
	return PH7_OK;

}
#ifndef PH7_DISABLE_BUILTIN_FUNC
#define PH7_NEED_BUILTIN_REG 1
#endif
#ifndef PH7_DISABLE_DISK_IO
#define PH7_NEED_FMT_AND_INI 1
#endif

/* Math functions moved to builtin_math.c */

/* Table of the built-in functions */
/*
 * One candidate name applied. php reads `"0"` as a QUERY -- "the locale setting is
 * not affected, only the current setting is returned" -- which is how a script asks
 * what is in force, and is also what `setlocale(LC_ALL, 0)` spells once the integer
 * has been cast to a string. An EMPTY name asks the environment, as C does.
 */
static const char * SetLocaleApply(ph7_context *pCtx,int iCat,const char *zName,int nName)
{
	if( nName == 1 && zName[0] == '0' ){
		return setlocale(iCat,0);
	}
	if( nName >= 255 ){
		/* php refuses the candidate before asking the C library, and goes on
		 * to the next one */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Specified locale name is too long");
		return 0;
	}
	return setlocale(iCat,nName > 0 ? zName : "");
}
/* One candidate list walked for setlocale(): the first name the system accepts wins. */
typedef struct SetLocaleTry SetLocaleTry;
struct SetLocaleTry { ph7_context *pCtx; int iCat; const char *zRes; };
static int SetLocaleWalker(ph7_value *pKey,ph7_value *pData,void *pUserData)
{
	SetLocaleTry *p = (SetLocaleTry *)pUserData;
	int nName;
	const char *zName;
	SXUNUSED(pKey);
	if( p->zRes ){
		return PH7_OK;   /* already settled */
	}
	zName = ph7_value_to_string(pData,&nName);
	p->zRes = SetLocaleApply(p->pCtx,p->iCat,zName,nName);
	return PH7_OK;
}
/*
 * string|false setlocale(int $category, array|string $locales, string ...$rest)
 *
 * php's own LC_* numbering maps to the platform's <locale.h> macros here, so a
 * script keeps php's numbers whatever the C library uses. Each candidate locale is
 * tried in order and the FIRST one the system accepts wins; `""` asks the
 * environment and `"0"` (or 0) only QUERIES, changing nothing. false when none of
 * them is available -- which is php's answer too, on a box without that locale.
 *
 * Composer's `bin/composer` opens with `setlocale(LC_ALL, 'C')`, so without this
 * the tool did not reach its second line.
 *
 * PHL's own number and date formatting is its own code and does not read the C
 * locale, exactly as php 8's does not -- so this changes what the C library does
 * for the embedder, and nothing about how PHL prints.
 */
/*
 * array localeconv()
 *  The C library's own lconv for the locale setlocale() put in force, laid out the
 *  way php lays it out: the eight strings, the eight numbers (CHAR_MAX where the
 *  locale has none -- 127 in the C locale), and the two grouping strings as lists of
 *  their bytes, last.
 */
static void LocaleconvGrouping(ph7_context *pCtx,ph7_value *pArray,const char *zKey,const char *zGroup)
{
	ph7_value *pList = ph7_context_new_array(pCtx);
	ph7_value *pVal = ph7_context_new_scalar(pCtx);
	if( pList == 0 || pVal == 0 ){
		return;
	}
	while( zGroup && *zGroup ){
		ph7_value_int(pVal,(int)(signed char)*zGroup);
		ph7_array_add_elem(pList,0,pVal);
		zGroup++;
	}
	ph7_array_add_strkey_elem(pArray,zKey,pList);
}
static int PH7_builtin_localeconv(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	static const char *azStr[] = { "decimal_point","thousands_sep","int_curr_symbol",
		"currency_symbol","mon_decimal_point","mon_thousands_sep","positive_sign","negative_sign" };
	static const char *azNum[] = { "int_frac_digits","frac_digits","p_cs_precedes",
		"p_sep_by_space","n_cs_precedes","n_sep_by_space","p_sign_posn","n_sign_posn" };
	const struct lconv *pL = localeconv();
	const char *azStrVal[8];
	int aNumVal[8];
	ph7_value *pArray,*pVal;
	int i;
	SXUNUSED(nArg); SXUNUSED(apArg);
	pArray = ph7_context_new_array(pCtx);
	pVal = ph7_context_new_scalar(pCtx);
	if( pArray == 0 || pVal == 0 || pL == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	azStrVal[0] = pL->decimal_point; azStrVal[1] = pL->thousands_sep;
	azStrVal[2] = pL->int_curr_symbol; azStrVal[3] = pL->currency_symbol;
	azStrVal[4] = pL->mon_decimal_point; azStrVal[5] = pL->mon_thousands_sep;
	azStrVal[6] = pL->positive_sign; azStrVal[7] = pL->negative_sign;
	aNumVal[0] = pL->int_frac_digits; aNumVal[1] = pL->frac_digits;
	aNumVal[2] = pL->p_cs_precedes; aNumVal[3] = pL->p_sep_by_space;
	aNumVal[4] = pL->n_cs_precedes; aNumVal[5] = pL->n_sep_by_space;
	aNumVal[6] = pL->p_sign_posn; aNumVal[7] = pL->n_sign_posn;
	for( i = 0 ; i < 8 ; ++i ){
		ph7_value_string(pVal,azStrVal[i] ? azStrVal[i] : "",-1);
		ph7_array_add_strkey_elem(pArray,azStr[i],pVal);
		ph7_value_reset_string_cursor(pVal);
	}
	for( i = 0 ; i < 8 ; ++i ){
		ph7_value_int(pVal,aNumVal[i]);
		ph7_array_add_strkey_elem(pArray,azNum[i],pVal);
	}
	LocaleconvGrouping(pCtx,pArray,"grouping",pL->grouping);
	LocaleconvGrouping(pCtx,pArray,"mon_grouping",pL->mon_grouping);
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
static int PH7_builtin_setlocale(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	/* php's category number -> this platform's macro, in php's order. */
	static const int aCat[] = {
		LC_CTYPE, LC_NUMERIC, LC_TIME, LC_COLLATE, LC_MONETARY,
#ifdef LC_MESSAGES
		LC_MESSAGES,
#else
		LC_ALL,   /* Windows has no LC_MESSAGES; php maps it to LC_ALL there */
#endif
		LC_ALL
	};
	int iCat,i;
	const char *zRes = 0;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's own screen, ahead of any change: each locale is an array or what
	 * converts to a string (null included); an object with no __toString() and
	 * a resource are its TypeError -- the variadic tail named by position only.
	 * Under the caller's strict_types only an array, a string or null passes
	 * (zend_parse_arg_str): an int, a float, a bool or any object is refused. */
	for( i = 1 ; i < nArg ; i++ ){
		const char *zGiven = 0;
		char zCls[128];
		if( pCtx->pVm->bCurStrict && !ph7_value_is_array(apArg[i])
		 && !ph7_value_is_string(apArg[i]) && !ph7_value_is_null(apArg[i]) ){
			zGiven = VmValueGivenName(apArg[i],zCls,sizeof(zCls));
		}else if( ph7_value_is_resource(apArg[i]) ){
			zGiven = "resource";
		}else if( ph7_value_is_object(apArg[i]) ){
			ph7_class_instance *pObj = (ph7_class_instance *)apArg[i]->x.pOther;
			if( pObj && PH7_ClassExtractMethod(pObj->pClass,"__toString",sizeof("__toString")-1) == 0 ){
				SyBufferFormat(zCls,sizeof(zCls),"%z",&pObj->pClass->sDisp);
				zGiven = zCls;
			}
		}
		if( zGiven ){
			if( i == 1 ){
				return PH7_VmThrowException(pCtx,"TypeError",
					"setlocale(): Argument #2 ($locales) must be of type array|string|null, %s given",zGiven);
			}
			return PH7_VmThrowException(pCtx,"TypeError",
				"setlocale(): Argument #%d must be of type array|string|null, %s given",i + 1,zGiven);
		}
	}
	iCat = (int)ph7_value_to_int(apArg[0]);
	if( iCat < 0 || iCat >= (int)SX_ARRAYSIZE(aCat) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nArg < 2 ){
		/* Query only. */
		zRes = setlocale(aCat[iCat],0);
		if( zRes ){
			ph7_result_string(pCtx,zRes,-1);
		}else{
			ph7_result_bool(pCtx,0);
		}
		return PH7_OK;
	}
	for( i = 1 ; i < nArg && zRes == 0 ; i++ ){
		if( ph7_value_is_array(apArg[i]) ){
			/* php accepts ONE array of candidates in the second position. */
			SetLocaleTry sTry;
			sTry.pCtx = pCtx;
			sTry.iCat = aCat[iCat];
			sTry.zRes = 0;
			ph7_array_walk(apArg[i],SetLocaleWalker,&sTry);
			zRes = sTry.zRes;
			continue;
		}
		{
			int nName;
			const char *zName = ph7_value_to_string(apArg[i],&nName);
			zRes = SetLocaleApply(pCtx,aCat[iCat],zName,nName);
		}
	}
	if( zRes ){
		ph7_result_string(pCtx,zRes,-1);
	}else{
		ph7_result_bool(pCtx,0);
	}
	return PH7_OK;
}
/* php registers sys_getloadavg() only under its HAVE_GETLOADAVG configure test.
 * The call is a BSD one that glibc and the BSDs (macOS included) carry and neither
 * Windows nor an embedded libc does, so the same list decides it here. */
#if !defined(__WINNT__) && (defined(__linux__) || defined(__APPLE__) \
	|| defined(__FreeBSD__) || defined(__NetBSD__) || defined(__OpenBSD__) \
	|| defined(__DragonFly__))
#define PH7_HAVE_GETLOADAVG 1
#endif
#ifdef PH7_HAVE_GETLOADAVG
/*
 * array|false sys_getloadavg()
 *  The system's 1/5/15-minute load averages. php builds this one only where the
 *  C library has getloadavg(), which is not Windows -- so a program that guards
 *  its use with function_exists() (monolog's LoadAverageProcessor does) reads
 *  the same FALSE there that it reads under php.
 */
static int PH7_builtin_sys_getloadavg(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	double aLoad[3];
	ph7_value *pArray,*pVal;
	int i;
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	if( getloadavg(aLoad,3) == -1 ){
		/* php's own sentence and its own severity; the value is FALSE. */
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Failed to retrieve load average");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pArray = ph7_context_new_array(pCtx);
	pVal = ph7_context_new_scalar(pCtx);
	if( pArray == 0 || pVal == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	for( i = 0 ; i < 3 ; ++i ){
		ph7_value_double(pVal,aLoad[i]);
		ph7_array_add_elem(pArray,0,pVal);
	}
	ph7_context_release_value(pCtx,pVal);
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
#endif /* PH7_HAVE_GETLOADAVG */
/*
 * int memory_get_usage([bool $real_usage = false])
 *  Amount of memory, in bytes, currently allocated to the script through PHL's
 *  memory backend. PHL tracks the backend's real allocated bytes, so the
 *  $real_usage flag has no effect here (php's non-real figure would be smaller,
 *  reflecting Zend's emalloc bookkeeping — recorded divergence).
 */
static int PH7_builtin_memory_get_usage(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	ph7_result_int64(pCtx,(ph7_int64)pCtx->pVm->sAllocator.nMemUsed);
	return PH7_OK;
}
/*
 * int memory_get_peak_usage([bool $real_usage = false])
 *  High-water mark of memory_get_usage() over the script's lifetime.
 */
static int PH7_builtin_memory_get_peak_usage(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	ph7_result_int64(pCtx,(ph7_int64)pCtx->pVm->sAllocator.nMemPeak);
	return PH7_OK;
}
/*
 * void memory_reset_peak_usage()
 *  Reset the peak memory usage (memory_get_peak_usage) back to the current
 *  live usage — php 8.2. Frameworks call it between tests to measure per-test
 *  peaks.
 */
static int PH7_builtin_memory_reset_peak_usage(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	pCtx->pVm->sAllocator.nMemPeak = pCtx->pVm->sAllocator.nMemUsed;
	return PH7_OK;
}
/*
 * The gc_* family, over the real collector in vm_gc.c.
 *
 * PHL frees a value when the last reference to it goes, which is exact for
 * everything except a CYCLE; vm_gc.c is php's trial-deletion pass over the
 * containers whose refcount dropped without reaching zero. gc_enable()/
 * gc_disable() turn root buffering on and off, gc_collect_cycles() runs a
 * collection on demand and answers what it freed, and gc_status() reports the
 * counters the collector actually keeps.
 */
static int PH7_builtin_gc_enable(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	/* php's gc_enable() is a runtime write of zend.enable_gc, which is what
	 * ini_get() then reads back. */
	pCtx->pVm->bGcEnabled = 1;
	(void)PH7_VmIniSet(pCtx->pVm,"zend.enable_gc",sizeof("zend.enable_gc")-1,"1",1,"gc_enable");
	return PH7_OK;
}
static int PH7_builtin_gc_disable(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	pCtx->pVm->bGcEnabled = 0;
	(void)PH7_VmIniSet(pCtx->pVm,"zend.enable_gc",sizeof("zend.enable_gc")-1,"0",1,"gc_disable");
	return PH7_OK;
}
static int PH7_builtin_gc_enabled(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	ph7_result_bool(pCtx,pCtx->pVm->bGcEnabled);
	return PH7_OK;
}
static int PH7_builtin_gc_collect_cycles(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	/* php: the number of collected CYCLES. Run one now, whatever the buffer holds --
	 * an explicit call is a demand, not a hint. */
	SXUNUSED(nArg); SXUNUSED(apArg);
	ph7_result_int(pCtx,(sxi64)PH7_GcCollect(pCtx->pVm));
	return PH7_OK;
}
static int PH7_builtin_gc_mem_caches(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	SXUNUSED(nArg); SXUNUSED(apArg);
	ph7_result_int(pCtx,0);
	return PH7_OK;
}
/*
 * array gc_status(void)
 *  php 8.3 shape. The counters are the collector's own; the four timing fields are
 *  0.0 (nothing here measures them) and 'protected'/'full' are php's own internal
 *  re-entrancy states, which this collector expresses as one flag it never exposes
 *  mid-collection.
 */
static int PH7_builtin_gc_status(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_value *pArray,*pVal;
	SXUNUSED(nArg); SXUNUSED(apArg);
	pArray = ph7_context_new_array(pCtx);
	pVal = ph7_context_new_scalar(pCtx);
	if( pArray == 0 || pVal == 0 ){
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* Key order matches php 8.3's gc_status(). */
	/* php's "running" is its gc_active -- whether a collection is IN PROGRESS,
	 * not whether the collector is switched on. Outside one it is always false,
	 * and the only PHP that can see it true is a __destruct() the collector is
	 * itself running. Answering bGcEnabled here made every call say true, which
	 * is the one thing php's never says. gc_enabled() is the enabled question. */
	ph7_value_bool(pVal,pCtx->pVm->bGcRunning); ph7_array_add_strkey_elem(pArray,"running",pVal);
	ph7_value_bool(pVal,0);      ph7_array_add_strkey_elem(pArray,"protected",pVal);
	ph7_value_bool(pVal,0);      ph7_array_add_strkey_elem(pArray,"full",pVal);
	ph7_value_int(pVal,(sxi64)pCtx->pVm->nGcRuns);      ph7_array_add_strkey_elem(pArray,"runs",pVal);
	ph7_value_int(pVal,(sxi64)pCtx->pVm->nGcCollected); ph7_array_add_strkey_elem(pArray,"collected",pVal);
	ph7_value_int(pVal,(sxi64)pCtx->pVm->nGcThreshold); ph7_array_add_strkey_elem(pArray,"threshold",pVal);
	/* php's two are the buffer's CAPACITY and how much of it is used. Answering
	 * the used count twice made a full buffer indistinguishable from an empty
	 * one -- the pair only means anything as a ratio. */
	ph7_value_int(pVal,(sxi64)SySetSize(&pCtx->pVm->aGcRoot)); ph7_array_add_strkey_elem(pArray,"buffer_size",pVal);
	ph7_value_int(pVal,(sxi64)SySetUsed(&pCtx->pVm->aGcRoot)); ph7_array_add_strkey_elem(pArray,"roots",pVal);
	ph7_value_double(pVal,0.0);  ph7_array_add_strkey_elem(pArray,"application_time",pVal);
	ph7_value_double(pVal,0.0);  ph7_array_add_strkey_elem(pArray,"collector_time",pVal);
	ph7_value_double(pVal,0.0);  ph7_array_add_strkey_elem(pArray,"destructor_time",pVal);
	ph7_value_double(pVal,0.0);  ph7_array_add_strkey_elem(pArray,"free_time",pVal);
	ph7_context_release_value(pCtx,pVal);
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
static const ph7_builtin_func aBuiltInFunc[] = {
	{ "setlocale"            , PH7_builtin_setlocale             },
	{ "localeconv"           , PH7_builtin_localeconv            },
#ifdef PH7_HAVE_GETLOADAVG
	{ "sys_getloadavg"       , PH7_builtin_sys_getloadavg        },
#endif
	{ "memory_get_usage"     , PH7_builtin_memory_get_usage      },
	{ "memory_get_peak_usage", PH7_builtin_memory_get_peak_usage },
	{ "memory_reset_peak_usage", PH7_builtin_memory_reset_peak_usage },
	{ "gc_enable"            , PH7_builtin_gc_enable             },
	{ "gc_disable"           , PH7_builtin_gc_disable            },
	{ "gc_enabled"           , PH7_builtin_gc_enabled            },
	{ "gc_collect_cycles"    , PH7_builtin_gc_collect_cycles     },
	{ "gc_mem_caches"        , PH7_builtin_gc_mem_caches         },
	{ "gc_status"            , PH7_builtin_gc_status             },
	   /* Variable handling functions */
	{ "is_bool"    , PH7_builtin_is_bool     },
	{ "is_float"   , PH7_builtin_is_float    },
	{ "is_double"  , PH7_builtin_is_float    },
	{ "is_int"     , PH7_builtin_is_int      },
	{ "is_integer" , PH7_builtin_is_int      },
	{ "is_long"    , PH7_builtin_is_int      },
	{ "is_string"  , PH7_builtin_is_string   },
	{ "is_null"    , PH7_builtin_is_null     },
	{ "is_numeric" , PH7_builtin_is_numeric  },
	{ "is_scalar"  , PH7_builtin_is_scalar   },
	{ "is_array"   , PH7_builtin_is_array    },
	{ "is_object"  , PH7_builtin_is_object   },
	{ "is_resource", PH7_builtin_is_resource },
	{ "floatval"   , PH7_builtin_floatval    },
	{ "doubleval"  , PH7_builtin_floatval    },
	{ "intval"     , PH7_builtin_intval      },
	{ "strval"     , PH7_builtin_strval      },
	{ "boolval"    , PH7_builtin_boolval     },
	{ "empty"      , PH7_builtin_empty       },
#ifdef PH7_NEED_BUILTIN_REG
#ifdef PH7_ENABLE_MATH_FUNC
	   /* Math functions */
	{ "abs"  ,    PH7_builtin_abs          },
	{ "sqrt" ,    PH7_builtin_sqrt         },
	{ "acosh" ,   PH7_builtin_acosh        },
	{ "asinh" ,   PH7_builtin_asinh        },
	{ "atanh" ,   PH7_builtin_atanh        },
	{ "expm1" ,   PH7_builtin_expm1        },
	{ "log1p" ,   PH7_builtin_log1p        },
	{ "deg2rad" , PH7_builtin_deg2rad      },
	{ "rad2deg" , PH7_builtin_rad2deg      },
	{ "fpow" ,    PH7_builtin_fpow         },
	{ "exp"  ,    PH7_builtin_exp          },
	{ "floor",    PH7_builtin_floor        },
	{ "cos"  ,    PH7_builtin_cos          },
	{ "sin"  ,    PH7_builtin_sin          },
	{ "acos" ,    PH7_builtin_acos         },
	{ "asin" ,    PH7_builtin_asin         },
	{ "cosh" ,    PH7_builtin_cosh         },
	{ "sinh" ,    PH7_builtin_sinh         },
	{ "ceil" ,    PH7_builtin_ceil         },
	{ "tan"  ,    PH7_builtin_tan          },
	{ "tanh" ,    PH7_builtin_tanh         },
	{ "atan" ,    PH7_builtin_atan         },
	{ "atan2",    PH7_builtin_atan2        },
	{ "log"  ,    PH7_builtin_log          },
	{ "log10" ,   PH7_builtin_log10        },
	{ "pow"  ,    PH7_builtin_pow          },
	{ "pi",       PH7_builtin_pi           },
	{ "fmod",     PH7_builtin_fmod         },
	{ "hypot",    PH7_builtin_hypot        },
#endif /* PH7_ENABLE_MATH_FUNC */
	{ "round",    PH7_builtin_round        },
	{ "intdiv",   PH7_builtin_intdiv       },
	{ "number_format", PH7_builtin_number_format },
	{ "dechex", PH7_builtin_dechex         },
	{ "decoct", PH7_builtin_decoct         },
	{ "decbin", PH7_builtin_decbin         },
	{ "hexdec", PH7_builtin_hexdec         },
	{ "bindec", PH7_builtin_bindec         },
	{ "octdec", PH7_builtin_octdec         },
	{ "srand",  PH7_builtin_srand          },
	{ "mt_srand",PH7_builtin_srand         },
#endif /* PH7_NEED_BUILTIN_REG */
#ifdef PH7_NEED_FMT_AND_INI
	{ "base_convert", PH7_builtin_base_convert },
#endif /* PH7_NEED_FMT_AND_INI */
#ifdef PH7_NEED_BUILTIN_REG
	   /* String handling functions */

	{ "substr",          PH7_builtin_substr     },
	{ "substr_compare",  PH7_builtin_substr_compare },
	{ "substr_count",    PH7_builtin_substr_count },
	{ "substr_replace",  PH7_builtin_substr_replace },
	{ "levenshtein",     PH7_builtin_levenshtein },
	{ "similar_text",    PH7_builtin_similar_text },
	{ "str_word_count",  PH7_builtin_str_word_count },
	{ "chunk_split",     PH7_builtin_chunk_split},
	{ "addslashes" ,     PH7_builtin_addslashes },
	{ "addcslashes",     PH7_builtin_addcslashes},
	{ "quotemeta",       PH7_builtin_quotemeta  },
	{ "stripslashes",    PH7_builtin_stripslashes },
	{ "stripcslashes",   PH7_builtin_stripcslashes },
	{ "quoted_printable_encode", PH7_builtin_quoted_printable_encode },
	{ "quoted_printable_decode", PH7_builtin_quoted_printable_decode },
	{ "htmlspecialchars",PH7_builtin_htmlspecialchars },
	{ "htmlspecialchars_decode", PH7_builtin_htmlspecialchars_decode },
	{ "get_html_translation_table",PH7_builtin_get_html_translation_table },
	{ "htmlentities",PH7_builtin_htmlentities},
	{ "html_entity_decode", PH7_builtin_html_entity_decode},
	{ "strlen"     , PH7_builtin_strlen     },
	{ "strcmp"     , PH7_builtin_strcmp     },
#ifndef __WINNT__
	{ "nl_langinfo", PH7_builtin_nl_langinfo },
#endif
	{ "strcoll"    , PH7_builtin_strcoll    },
	{ "strnatcmp"  , PH7_builtin_strnatcmp  },
	{ "strnatcasecmp", PH7_builtin_strnatcmp },
	{ "version_compare", PH7_builtin_version_compare },
	{ "strncmp"    , PH7_builtin_strncmp    },
	{ "strcasecmp" , PH7_builtin_strcasecmp },
	{ "strncasecmp", PH7_builtin_strncasecmp},
	{ "implode"    , PH7_builtin_implode    },
	{ "join"       , PH7_builtin_implode    },
	{ "implode_recursive" , PH7_builtin_implode_recursive },
	{ "join_recursive"    , PH7_builtin_implode_recursive },
	{ "explode"     , PH7_builtin_explode    },
	{ "trim"        , PH7_builtin_trim       },
	{ "rtrim"       , PH7_builtin_rtrim      },
	{ "chop"        , PH7_builtin_rtrim      },
	{ "ltrim"       , PH7_builtin_ltrim      },
	{ "strtolower",   PH7_builtin_strtolower },
	{ "mb_strtolower",PH7_builtin_mb_case_f }, /* UTF-8 only (builtin_mb.c) */
	{ "strtoupper",   PH7_builtin_strtoupper },
	{ "mb_strtoupper",PH7_builtin_mb_case_f }, /* UTF-8 only (builtin_mb.c) */
	{ "mb_strlen",    PH7_builtin_mb_strlen_f },
	{ "mb_substr",    PH7_builtin_mb_substr_f },
	{ "mb_convert_case", PH7_builtin_mb_convert_case_f },
	{ "mb_strpos",    PH7_builtin_mb_strpos_f },
	{ "mb_stripos",   PH7_builtin_mb_strpos_f },
	{ "mb_strrpos",   PH7_builtin_mb_strpos_f },
	{ "mb_strripos",  PH7_builtin_mb_strpos_f },
	{ "mb_strstr",    PH7_builtin_mb_strstr_f },
	{ "mb_stristr",   PH7_builtin_mb_strstr_f },
	{ "mb_strrchr",   PH7_builtin_mb_strstr_f },
	{ "mb_strrichr",  PH7_builtin_mb_strstr_f },
	{ "mb_substr_count", PH7_builtin_mb_substr_count_f },
	{ "mb_str_pad",   PH7_builtin_mb_str_pad_f },
	{ "mb_strcut",    PH7_builtin_mb_strcut_f },
	{ "mb_strimwidth", PH7_builtin_mb_strimwidth_f },
	{ "mb_str_split", PH7_builtin_mb_str_split_f },
	{ "mb_encode_numericentity", PH7_builtin_mb_encode_numericentity_f },
	{ "mb_preferred_mime_name", PH7_builtin_mb_preferred_mime_name_f },
	{ "mb_language", PH7_builtin_mb_language_f },
	{ "mb_get_info", PH7_builtin_mb_get_info_f },
	{ "mb_parse_str", PH7_builtin_mb_parse_str_f },
	{ "mb_http_input", PH7_builtin_mb_http_input_f },
	{ "mb_http_output", PH7_builtin_mb_http_output_f },
	{ "mb_decode_numericentity", PH7_builtin_mb_decode_numericentity_f },
	{ "mb_trim",      PH7_builtin_mb_trim_f  },
	{ "mb_ltrim",     PH7_builtin_mb_trim_f  },
	{ "mb_rtrim",     PH7_builtin_mb_trim_f  },
	{ "mb_internal_encoding", PH7_builtin_mb_internal_encoding_f },
	{ "mb_substitute_character", PH7_builtin_mb_substitute_character_f },
	{ "mb_scrub",     PH7_builtin_mb_scrub_f },
	{ "mb_check_encoding",    PH7_builtin_mb_check_encoding_f },
	{ "mb_strwidth",  PH7_builtin_mb_strwidth_f },
	{ "mb_chr",       PH7_builtin_mb_chr_f   },
	{ "mb_ord",       PH7_builtin_mb_ord_f   },
	{ "mb_ucfirst",   PH7_builtin_mb_ucfirst_f },
	{ "mb_lcfirst",   PH7_builtin_mb_ucfirst_f },
	{ "mb_detect_encoding", PH7_builtin_mb_detect_encoding_f },
	{ "mb_detect_order", PH7_builtin_mb_detect_order_f },
	{ "mb_list_encodings", PH7_builtin_mb_list_encodings_f },
	{ "mb_encoding_aliases", PH7_builtin_mb_encoding_aliases_f },
	{ "mb_convert_encoding", PH7_builtin_mb_convert_encoding_f },
	{ "mb_convert_variables", PH7_builtin_mb_convert_variables_f },
	{ "mb_decode_mimeheader", PH7_builtin_mb_decode_mimeheader_f },
	{ "mb_convert_kana", PH7_builtin_mb_convert_kana_f },
	{ "mb_encode_mimeheader", PH7_builtin_mb_encode_mimeheader_f },
	{ "mb_send_mail", PH7_builtin_mb_send_mail_f },
	{ "mb_output_handler", PH7_builtin_mb_output_handler_f },
	{ "iconv",        PH7_builtin_iconv_f    }, /* builtin_iconv.c */
	{ "iconv_strlen", PH7_builtin_iconv_strlen_f },
	{ "iconv_substr", PH7_builtin_iconv_substr_f },
	{ "iconv_strpos", PH7_builtin_iconv_strpos_f },
	{ "iconv_strrpos",PH7_builtin_iconv_strrpos_f },
	{ "iconv_get_encoding", PH7_builtin_iconv_get_encoding_f },
	{ "iconv_mime_encode", PH7_builtin_iconv_mime_encode_f },
	{ "iconv_mime_decode", PH7_builtin_iconv_mime_decode_f },
	{ "iconv_mime_decode_headers", PH7_builtin_iconv_mime_decode_headers_f },
	{ "ucfirst",      PH7_builtin_ucfirst    },
	{ "lcfirst",      PH7_builtin_lcfirst    },
	{ "ord",          PH7_builtin_ord        },
	{ "chr",          PH7_builtin_chr        },
	{ "bin2hex",      PH7_builtin_bin2hex    },
	{ "strstr",       PH7_builtin_strstr     },
	{ "stristr",      PH7_builtin_stristr    },
	{ "strchr",       PH7_builtin_strstr     },
	{ "strpos",       PH7_builtin_strpos     },
	{ "stripos",      PH7_builtin_stripos    },
	{ "strrpos",      PH7_builtin_strrpos    },
	{ "strripos",     PH7_builtin_strripos   },
	{ "strrchr",      PH7_builtin_strrchr    },
	{ "strrev",       PH7_builtin_strrev     },
	{ "ucwords",      PH7_builtin_ucwords    },
	{ "str_repeat",   PH7_builtin_str_repeat },
	{ "str_contains", PH7_builtin_str_contains },
	{ "str_starts_with", PH7_builtin_str_starts_with },
	{ "str_ends_with", PH7_builtin_str_ends_with },
	{ "hebrev",       PH7_builtin_hebrev     },
	{ "nl2br",        PH7_builtin_nl2br      },
#endif /* PH7_NEED_BUILTIN_REG */
#ifdef PH7_NEED_FMT_AND_INI
	{ "sprintf",      PH7_builtin_sprintf    },
	{ "printf",       PH7_builtin_printf     },
	{ "vprintf",      PH7_builtin_vprintf    },
	{ "vsprintf",     PH7_builtin_vsprintf   },
#endif /* PH7_NEED_FMT_AND_INI */
#ifdef PH7_NEED_BUILTIN_REG
	{ "size_format",  PH7_builtin_size_format},
	     /* ext/standard's syslog trio, in php's own order. Not an extension --
	      * these are here on every platform php has them on, Windows included. */
	{ "openlog",      PH7_builtin_openlog   },
	{ "closelog",     PH7_builtin_closelog  },
	{ "syslog",       PH7_builtin_syslog    },


#ifndef PH7_DISABLE_HASH_FUNC
	{ "md5",          PH7_builtin_md5       },
	{ "sha1",         PH7_builtin_sha1      },
	{ "crc32",        PH7_builtin_crc32     },
	{ "hash",         PH7_builtin_hash      },
	{ "hash_hmac",    PH7_builtin_hash_hmac },
	{ "hash_equals",  PH7_builtin_hash_equals },
	{ "hash_algos",   PH7_builtin_hash_algos },
	{ "hash_hmac_algos", PH7_builtin_hash_hmac_algos },
	{ "hash_init",    PH7_builtin_hash_init },
	{ "hash_update",  PH7_builtin_hash_update },
	{ "hash_final",   PH7_builtin_hash_final },
	{ "hash_copy",    PH7_builtin_hash_copy },
	{ "hash_pbkdf2",  PH7_builtin_hash_pbkdf2 },
	{ "hash_hkdf",    PH7_builtin_hash_hkdf },
	{ "crypt",        PH7_builtin_crypt     },
#endif /* PH7_DISABLE_HASH_FUNC */
	{ "password_hash",         PH7_builtin_password_hash },
	{ "password_verify",       PH7_builtin_password_verify },
	{ "password_get_info",     PH7_builtin_password_get_info },
	{ "password_needs_rehash", PH7_builtin_password_needs_rehash },
	{ "password_algos",        PH7_builtin_password_algos },
	{ "filter_var",            PH7_builtin_filter_var },
	{ "filter_input",          PH7_builtin_filter_input },
	{ "filter_list",           PH7_builtin_filter_list },
	{ "filter_id",             PH7_builtin_filter_id },
	{ "filter_has_var",        PH7_builtin_filter_has_var },
	{ "filter_var_array",      PH7_builtin_filter_var_array },
	{ "filter_input_array",    PH7_builtin_filter_input_array },
#endif /* PH7_NEED_BUILTIN_REG */
#ifdef PH7_NEED_FMT_AND_INI
	{ "str_getcsv",   PH7_builtin_str_getcsv },
	{ "strip_tags",   PH7_builtin_strip_tags },
#endif /* PH7_NEED_FMT_AND_INI */
#ifdef PH7_NEED_BUILTIN_REG

	{ "str_shuffle",  PH7_builtin_str_shuffle},
	{ "str_split",    PH7_builtin_str_split  },
	{ "count_chars",  PH7_builtin_count_chars},
	{ "strspn",       PH7_builtin_strspn     },
	{ "strcspn",      PH7_builtin_strcspn    },
	{ "strpbrk",      PH7_builtin_strpbrk    },
	{ "soundex",      PH7_builtin_soundex    },
	{ "str_rot13",    PH7_builtin_str_rot13  },
	{ "metaphone",    PH7_builtin_metaphone  },
	{ "pack",         PH7_builtin_pack       },
	{ "unpack",       PH7_builtin_unpack     },
	{ "sscanf",       PH7_builtin_sscanf     },
	     /* ext/bcmath: arbitrary-precision decimal arithmetic over strings */
	{ "bcadd",        PH7_builtin_bcadd      },
	{ "bcsub",        PH7_builtin_bcsub      },
	{ "bcmul",        PH7_builtin_bcmul      },
	{ "bccomp",       PH7_builtin_bccomp     },
	{ "bcdiv",        PH7_builtin_bcdiv      },
	{ "bcmod",        PH7_builtin_bcmod      },
	{ "bcdivmod",     PH7_builtin_bcdivmod   },
	{ "bcpow",        PH7_builtin_bcpow      },
	{ "bcpowmod",     PH7_builtin_bcpowmod   },
	{ "bcsqrt",       PH7_builtin_bcsqrt     },
	{ "bcround",      PH7_builtin_bcround    },
	{ "bcfloor",      PH7_builtin_bcfloor    },
	{ "bcceil",       PH7_builtin_bcceil     },
	{ "bcscale",      PH7_builtin_bcscale    },
	     /* ext/calendar: the serial day number and its four calendars */
	{ "gregoriantojd",PH7_builtin_gregoriantojd },
	{ "jdtogregorian",PH7_builtin_jdtogregorian },
	{ "juliantojd",   PH7_builtin_juliantojd    },
	{ "jdtojulian",   PH7_builtin_jdtojulian    },
	{ "frenchtojd",   PH7_builtin_frenchtojd    },
	{ "jdtofrench",   PH7_builtin_jdtofrench    },
	{ "jewishtojd",   PH7_builtin_jewishtojd    },
	{ "jdtojewish",   PH7_builtin_jdtojewish    },
	{ "cal_info",     PH7_builtin_cal_info      },
	{ "cal_days_in_month", PH7_builtin_cal_days_in_month },
	{ "cal_to_jd",    PH7_builtin_cal_to_jd     },
	{ "cal_from_jd",  PH7_builtin_cal_from_jd   },
	{ "jddayofweek",  PH7_builtin_jddayofweek   },
	{ "jdmonthname",  PH7_builtin_jdmonthname   },
	{ "unixtojd",     PH7_builtin_unixtojd      },
	{ "jdtounix",     PH7_builtin_jdtounix      },
	{ "easter_days",  PH7_builtin_easter_days   },
	{ "easter_date",  PH7_builtin_easter_date   },
	     /* ext/gettext: php's own order for the extension */
	{ "textdomain",              PH7_builtin_textdomain              },
	{ "gettext",                 PH7_builtin_gettext                 },
	{ "_",                       PH7_builtin_gettext                 },
	{ "dgettext",                PH7_builtin_dgettext                },
	{ "dcgettext",               PH7_builtin_dcgettext               },
	{ "bindtextdomain",          PH7_builtin_bindtextdomain          },
	{ "ngettext",                PH7_builtin_ngettext                },
	{ "dngettext",               PH7_builtin_dngettext               },
	{ "dcngettext",              PH7_builtin_dcngettext              },
	{ "bind_textdomain_codeset", PH7_builtin_bind_textdomain_codeset },
	     /* ext/fileinfo: php's own order for the extension */
	{ "finfo_open",              PH7_builtin_finfo_open              },
	{ "finfo_close",             PH7_builtin_finfo_close             },
	{ "finfo_set_flags",         PH7_builtin_finfo_set_flags         },
	{ "finfo_file",              PH7_builtin_finfo_file              },
	{ "finfo_buffer",            PH7_builtin_finfo_buffer            },
	{ "mime_content_type",       PH7_builtin_mime_content_type       },
#ifndef __WINNT__
	     /* ext/posix, in php's own order. php builds none of this on Windows,
	      * so `function_exists('posix_kill')` is FALSE there -- which is what a
	      * program guarding its use of them looks for. */
	{ "posix_kill",              PH7_builtin_posix_kill              },
	{ "posix_getpid",            PH7_builtin_posix_getpid            },
	{ "posix_getppid",           PH7_builtin_posix_getppid           },
	{ "posix_getuid",            PH7_builtin_posix_getuid            },
	{ "posix_setuid",            PH7_builtin_posix_setuid            },
	{ "posix_geteuid",           PH7_builtin_posix_geteuid           },
	{ "posix_seteuid",           PH7_builtin_posix_seteuid           },
	{ "posix_getgid",            PH7_builtin_posix_getgid            },
	{ "posix_setgid",            PH7_builtin_posix_setgid            },
	{ "posix_getegid",           PH7_builtin_posix_getegid           },
	{ "posix_setegid",           PH7_builtin_posix_setegid           },
	{ "posix_getgroups",         PH7_builtin_posix_getgroups         },
	{ "posix_getlogin",          PH7_builtin_posix_getlogin          },
	{ "posix_getpgrp",           PH7_builtin_posix_getpgrp           },
	{ "posix_setsid",            PH7_builtin_posix_setsid            },
	{ "posix_setpgid",           PH7_builtin_posix_setpgid           },
	{ "posix_getpgid",           PH7_builtin_posix_getpgid           },
	{ "posix_getsid",            PH7_builtin_posix_getsid            },
	{ "posix_uname",             PH7_builtin_posix_uname             },
	{ "posix_times",             PH7_builtin_posix_times             },
	{ "posix_ctermid",           PH7_builtin_posix_ctermid           },
	{ "posix_ttyname",           PH7_builtin_posix_ttyname           },
	{ "posix_isatty",            PH7_builtin_posix_isatty            },
	{ "posix_getcwd",            PH7_builtin_posix_getcwd            },
	{ "posix_mkfifo",            PH7_builtin_posix_mkfifo            },
	{ "posix_mknod",             PH7_builtin_posix_mknod             },
	{ "posix_access",            PH7_builtin_posix_access            },
	{ "posix_eaccess",           PH7_builtin_posix_eaccess           },
	{ "posix_getgrnam",          PH7_builtin_posix_getgrnam          },
	{ "posix_getgrgid",          PH7_builtin_posix_getgrgid          },
	{ "posix_getpwnam",          PH7_builtin_posix_getpwnam          },
	{ "posix_getpwuid",          PH7_builtin_posix_getpwuid          },
	{ "posix_getrlimit",         PH7_builtin_posix_getrlimit         },
	{ "posix_setrlimit",         PH7_builtin_posix_setrlimit         },
	{ "posix_get_last_error",    PH7_builtin_posix_get_last_error    },
	{ "posix_errno",             PH7_builtin_posix_get_last_error    },
	{ "posix_strerror",          PH7_builtin_posix_strerror          },
	{ "posix_initgroups",        PH7_builtin_posix_initgroups        },
	{ "posix_sysconf",           PH7_builtin_posix_sysconf           },
	{ "posix_pathconf",          PH7_builtin_posix_pathconf          },
	{ "posix_fpathconf",         PH7_builtin_posix_fpathconf         },
	     /* ext/pcntl, in php's own order. php builds none of this on Windows
	      * either, which is exactly what monolog's SignalHandler and
	      * symfony/console's SignalRegistry check before calling anything. */
	{ "pcntl_fork",               PH7_builtin_pcntl_fork               },
	{ "pcntl_waitpid",            PH7_builtin_pcntl_waitpid            },
	{ "pcntl_waitid",             PH7_builtin_pcntl_waitid             },
	{ "pcntl_wait",               PH7_builtin_pcntl_wait               },
	{ "pcntl_signal",             PH7_builtin_pcntl_signal             },
	{ "pcntl_signal_get_handler", PH7_builtin_pcntl_signal_get_handler },
	{ "pcntl_signal_dispatch",    PH7_builtin_pcntl_signal_dispatch    },
	{ "pcntl_sigprocmask",        PH7_builtin_pcntl_sigprocmask        },
#ifndef __APPLE__
	/* php builds these two only where the system has them; macOS has neither. */
	{ "pcntl_sigwaitinfo",        PH7_builtin_pcntl_sigwaitinfo        },
	{ "pcntl_sigtimedwait",       PH7_builtin_pcntl_sigtimedwait       },
#endif
	{ "pcntl_wifexited",          PH7_builtin_pcntl_wifexited          },
	{ "pcntl_wifstopped",         PH7_builtin_pcntl_wifstopped         },
	{ "pcntl_wifcontinued",       PH7_builtin_pcntl_wifcontinued       },
	{ "pcntl_wifsignaled",        PH7_builtin_pcntl_wifsignaled        },
	{ "pcntl_wexitstatus",        PH7_builtin_pcntl_wexitstatus        },
	{ "pcntl_wtermsig",           PH7_builtin_pcntl_wtermsig           },
	{ "pcntl_wstopsig",           PH7_builtin_pcntl_wstopsig           },
	{ "pcntl_exec",               PH7_builtin_pcntl_exec               },
	{ "pcntl_alarm",              PH7_builtin_pcntl_alarm              },
	{ "pcntl_get_last_error",     PH7_builtin_pcntl_get_last_error     },
	{ "pcntl_errno",              PH7_builtin_pcntl_get_last_error     },
	{ "pcntl_getpriority",        PH7_builtin_pcntl_getpriority        },
	{ "pcntl_setpriority",        PH7_builtin_pcntl_setpriority        },
	{ "pcntl_strerror",           PH7_builtin_pcntl_strerror           },
	{ "pcntl_async_signals",      PH7_builtin_pcntl_async_signals      },
#ifdef __linux__
	/* php builds these four only where the kernel has them, so a php on a
	 * non-Linux unix answers false to function_exists('pcntl_unshare'). */
	{ "pcntl_unshare",            PH7_builtin_pcntl_unshare            },
	{ "pcntl_getcpuaffinity",     PH7_builtin_pcntl_getcpuaffinity     },
	{ "pcntl_setcpuaffinity",     PH7_builtin_pcntl_setcpuaffinity     },
	{ "pcntl_getcpu",             PH7_builtin_pcntl_getcpu             },
#endif /* __linux__ */
#endif /* __WINNT__ */
	     /* ext/standard: the image container surface */
	{ "image_type_to_mime_type", PH7_builtin_image_type_to_mime_type },
	{ "image_type_to_extension", PH7_builtin_image_type_to_extension },
	{ "getimagesize",            PH7_builtin_getimagesize            },
	{ "iptcparse",               PH7_builtin_iptcparse               },
	{ "iptcembed",               PH7_builtin_iptcembed               },
	{ "getimagesizefromstring",  PH7_builtin_getimagesizefromstring  },
	{ "wordwrap",     PH7_builtin_wordwrap   },
	{ "strtok",       PH7_builtin_strtok     },
	{ "str_pad",      PH7_builtin_str_pad    },
	{ "str_replace",  PH7_builtin_str_replace},
	{ "str_ireplace", PH7_builtin_str_replace},
	{ "strtr",        PH7_builtin_strtr      },
#endif /* PH7_NEED_BUILTIN_REG */
#ifdef PH7_NEED_FMT_AND_INI
	{ "parse_ini_string", PH7_builtin_parse_ini_string},
#endif /* PH7_NEED_FMT_AND_INI */
#ifdef PH7_NEED_BUILTIN_REG

	         /* Ctype functions */
	{ "ctype_alnum", PH7_builtin_ctype_alnum },
	{ "ctype_alpha", PH7_builtin_ctype_alpha },
	{ "ctype_cntrl", PH7_builtin_ctype_cntrl },
	{ "ctype_digit", PH7_builtin_ctype_digit },
	{ "ctype_xdigit",PH7_builtin_ctype_xdigit},
	{ "ctype_graph", PH7_builtin_ctype_graph },
	{ "ctype_print", PH7_builtin_ctype_print },
	{ "ctype_punct", PH7_builtin_ctype_punct },
	{ "ctype_space", PH7_builtin_ctype_space },
	{ "ctype_lower", PH7_builtin_ctype_lower },
	{ "ctype_upper", PH7_builtin_ctype_upper },
	         /* Time functions */
	{ "time"    ,    PH7_builtin_time         },
	{ "microtime",   PH7_builtin_microtime    },
	{ "time_sleep_until", PH7_builtin_time_sleep_until },
	{ "hrtime",      PH7_builtin_hrtime       },
	{ "getrusage",   PH7_builtin_getrusage    },
	{ "getdate" ,    PH7_builtin_getdate      },
	{ "gettimeofday",PH7_builtin_gettimeofday },
	{ "date",        PH7_builtin_date         },
	{ "idate",       PH7_builtin_idate        },
	{ "gmdate",      PH7_builtin_gmdate       },
	{ "localtime",   PH7_builtin_localtime    },
	{ "mktime",      PH7_builtin_mktime       },
	{ "gmmktime",    PH7_builtin_mktime       },
	{ "date_default_timezone_get", PH7_builtin_date_default_timezone_get },
	{ "date_default_timezone_set", PH7_builtin_date_default_timezone_set },
	{ "date_sun_info", PH7_builtin_date_sun_info },
	{ "date_sunrise",  PH7_builtin_date_sunrise  },
	{ "date_sunset",   PH7_builtin_date_sunset   },
	        /* URL functions */
	{ "base64_encode",PH7_builtin_base64_encode },
	{ "base64_decode",PH7_builtin_base64_decode },
	{ "convert_uuencode",PH7_builtin_convert_uuencode },
	{ "convert_uudecode",PH7_builtin_convert_uudecode },
	{ "urlencode",    PH7_builtin_urlencode },
	{ "urldecode",    PH7_builtin_urldecode },
	{ "rawurlencode", PH7_builtin_rawurlencode },
	{ "http_build_query", PH7_builtin_http_build_query },
	{ "parse_str",    PH7_builtin_parse_str  },
	{ "rawurldecode", PH7_builtin_rawurldecode },
#endif /* PH7_NEED_BUILTIN_REG */
};
/*
 * Register the built-in functions defined above,the array functions
 * defined in hashmap.c and the IO functions defined in vfs.c.
 */
PH7_PRIVATE void PH7_RegisterBuiltInFunction(ph7_vm *pVm)
{
	sxu32 n;
	for( n = 0 ; n < SX_ARRAYSIZE(aBuiltInFunc) ; ++n ){
		ph7_create_function(&(*pVm),aBuiltInFunc[n].zName,aBuiltInFunc[n].xFunc,0);
	}
	/* Register hashmap functions [i.e: array_merge(),sort(),count(),array_diff(),...] */
	PH7_RegisterHashmapFunctions(&(*pVm));
	/* Register IO functions [i.e: fread(),fwrite(),chdir(),mkdir(),file(),...] */
	PH7_RegisterIORoutine(&(*pVm));
}

/*
 * UTF-8 codepoint reader shared by the glob/fnmatch matcher in vfs.c.
 * Relocated here from the removed vm_xml.c when the legacy xml_* API was
 * dropped; the utf8_encode()/utf8_decode() builtins it once served were
 * removed in turn (superseded by mb_convert_encoding()),
 * leaving only this public-domain SQLite reader.
 */
/* SPDX-SnippetBegin */
/* SPDX-SnippetCopyrightText: D. Richard Hipp and the SQLite authors <https://sqlite.org/> */
/* SPDX-License-Identifier: blessing */
/*
 * UTF-8 decoding routine extracted from the sqlite3 source tree.
 * Original author: D. Richard Hipp (http://www.sqlite.org)
 * Status: Public Domain
 */
/*
** This lookup table is used to help decode the first byte of
** a multi-byte UTF8 character.
*/
static const unsigned char UtfTrans1[] = {
  0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
  0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
  0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17,
  0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x1e, 0x1f,
  0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
  0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
  0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
  0x00, 0x01, 0x02, 0x03, 0x00, 0x01, 0x00, 0x00,
};
/*
** Translate a single UTF-8 character.  Return the unicode value.
**
** During translation, assume that the byte that zTerm points
** is a 0x00.
**
** Write a pointer to the next unread byte back into *pzNext.
**
** Notes On Invalid UTF-8:
**
**  *  This routine never allows a 7-bit character (0x00 through 0x7f) to
**     be encoded as a multi-byte character.  Any multi-byte character that
**     attempts to encode a value between 0x00 and 0x7f is rendered as 0xfffd.
**
**  *  This routine never allows a UTF16 surrogate value to be encoded.
**     If a multi-byte character attempts to encode a value between
**     0xd800 and 0xe000 then it is rendered as 0xfffd.
**
**  *  Bytes in the range of 0x80 through 0xbf which occur as the first
**     byte of a character are interpreted as single-byte characters
**     and rendered as themselves even though they are technically
**     invalid characters.
**
**  *  This routine accepts an infinite number of different UTF8 encodings
**     for unicode values 0x80 and greater.  It do not change over-length
**     encodings to 0xfffd as some systems recommend.
*/
#define READ_UTF8(zIn, zTerm, c)                           \
  c = *(zIn++);                                            \
  if( c>=0xc0 ){                                           \
    c = UtfTrans1[c-0xc0];                                 \
    while( zIn!=zTerm && (*zIn & 0xc0)==0x80 ){            \
      c = (c<<6) + (0x3f & *(zIn++));                      \
    }                                                      \
    if( c<0x80                                             \
        || (c&0xFFFFF800)==0xD800                          \
        || (c&0xFFFFFFFE)==0xFFFE ){  c = 0xFFFD; }        \
  }
PH7_PRIVATE int PH7_Utf8Read(
  const unsigned char *z,         /* First byte of UTF-8 character */
  const unsigned char *zTerm,     /* Pretend this byte is 0x00 */
  const unsigned char **pzNext    /* Write first byte past UTF-8 char here */
){
  int c;
  READ_UTF8(z, zTerm, c);
  *pzNext = z;
  return c;
}
/* SPDX-SnippetEnd */
/*
 * Read one STRICTLY well-formed UTF-8 sequence from z[0..n-1].
 *
 * Unlike PH7_Utf8Read above (the lenient SQLite reader, which renders anything
 * dubious as U+FFFD and happily accepts over-long forms), this one implements
 * the RFC 3629 / Unicode "Table 3-7 well-formed byte sequences" rule php uses
 * wherever it has to decide whether a php string really is UTF-8:
 *
 *   00..7F                          one byte
 *   C2..DF  80..BF                  (C0/C1 are over-long two-byte forms)
 *   E0      A0..BF  80..BF          (E0 80..9F is over-long)
 *   E1..EC  80..BF  80..BF
 *   ED      80..9F  80..BF          (ED A0..BF is a UTF-16 surrogate)
 *   EE..EF  80..BF  80..BF
 *   F0      90..BF  80..BF  80..BF  (F0 80..8F is over-long)
 *   F1..F3  80..BF  80..BF  80..BF
 *   F4      80..8F  80..BF  80..BF  (past U+10FFFF)
 *
 * Returns the code point and writes the sequence length to *pLen. On an
 * ill-formed sequence it returns -1 and writes 1, so a caller can apply its own
 * php policy to the single offending byte (json_encode: JSON_ERROR_UTF8 or the
 * JSON_INVALID_UTF8_* substitution; mb_strtolower: '?') and resume at the next
 * byte exactly like php does. n must be >= 1.
 */
PH7_PRIVATE sxi32 PH7_Utf8ReadStrict(const unsigned char *z,sxu32 n,sxu32 *pLen)
{
	sxu32 c = z[0];
	*pLen = 1;
	if( c < 0x80 ){
		return (sxi32)c;
	}
	if( c >= 0xC2 && c <= 0xDF ){
		if( n < 2 || (z[1] & 0xC0) != 0x80 ){
			return -1;
		}
		*pLen = 2;
		return (sxi32)(((c & 0x1F) << 6) | (z[1] & 0x3F));
	}
	if( c >= 0xE0 && c <= 0xEF ){
		sxu32 iLow = (c == 0xE0) ? 0xA0 : 0x80;
		sxu32 iHigh = (c == 0xED) ? 0x9F : 0xBF;
		if( n < 3 || z[1] < iLow || z[1] > iHigh || (z[2] & 0xC0) != 0x80 ){
			return -1;
		}
		*pLen = 3;
		return (sxi32)(((c & 0x0F) << 12) | ((z[1] & 0x3F) << 6) | (z[2] & 0x3F));
	}
	if( c >= 0xF0 && c <= 0xF4 ){
		sxu32 iLow = (c == 0xF0) ? 0x90 : 0x80;
		sxu32 iHigh = (c == 0xF4) ? 0x8F : 0xBF;
		if( n < 4 || z[1] < iLow || z[1] > iHigh
		 || (z[2] & 0xC0) != 0x80 || (z[3] & 0xC0) != 0x80 ){
			return -1;
		}
		*pLen = 4;
		return (sxi32)(((c & 0x07) << 18) | ((z[1] & 0x3F) << 12)
			| ((z[2] & 0x3F) << 6) | (z[3] & 0x3F));
	}
	return -1; /* 80..C1 as a lead byte, or F5..FF */
}
