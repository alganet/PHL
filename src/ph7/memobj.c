/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h" /* This file handle low-level stuff related to indexed memory objects [i.e: ph7_value] */
#include <stdio.h>  /* snprintf — the default float->string conversion needs
                     * correctly-rounded digits like php (see MemObjStringValue) */
#include <stdlib.h> /* strtod — var_dump's shortest-round-trip float shape
                     * verifies each candidate by parsing it back */

#if defined(PHL_VALUE_CENSUS)
/*
 * PHL_VALUE_CENSUS -- which CALL SITE spends the engine's value primitives.
 * ---------------------------------------------------------------------------
 * Compiled out entirely unless PHL_VALUE_CENSUS is defined; see
 * build-aux/valuecensus.sh, which builds it and resolves what it prints.
 *
 * The fourth instrument, and it exists because the other three cannot see this.
 * The heap census answers "where are the bytes"; the lookup census answers "which
 * line hashes the names". PH7_MemObjRelease allocates nothing and looks nothing
 * up, so it appears in NEITHER -- and it is the most-called function in the
 * engine: 2.72 billion calls on the ecosystem gate's phpcs step, 43.1% of them on
 * a value that owned nothing. A whole-program counter said that
 * much; it could not say WHICH of the ~700 call sites made those calls, which is
 * the question a design has to answer.
 *
 * One record per (return address, primitive), so a site is a place in the SOURCE
 * and not a function: the release inside VmOperandStackRecycle's loop and the one
 * in VmPopOperand are two rows, which is what a change is aimed at. Addresses are
 * emitted relative to the PIE load base (the ADDRESS of __executable_start is that
 * base at run time), so addr2line takes them exactly as printed -- the other two
 * censuses' convention, for the same reason.
 *
 * `nWork` is the half the call-count alone cannot give: how many of a site's calls
 * had anything to DO. For a release that is the slow path (it owned a string, a
 * container reference or an AUX carrier); for a load/store it is a container
 * reference taken; for an init it is always 1. A site with a large count and a
 * near-zero nWork is the engine building and tearing down slots that never held
 * anything -- which is P10 item 1, and it is what this instrument was built to
 * find.
 *
 * The table is fixed-size and static, for the other censuses' reason: it must not
 * allocate through the allocator whose values it is counting. Nothing is ever
 * deleted (a site is a code address), so a full table refuses to record and says
 * TRUNCATED rather than under-count.
 */
#include <stdio.h>
#include <stdlib.h>

extern char __executable_start[];   /* its ADDRESS is the PIE load base */

typedef struct phl_vcensus_rec phl_vcensus_rec;
struct phl_vcensus_rec {
	void *pSite;     /* PHL_VCENSUS_SITE() at the door; 0 = free slot */
	sxu32 iKind;     /* PHL_VC_* -- which primitive was called */
	sxu64 nCall;     /* calls made from here */
	sxu64 nWork;     /* how many of them had anything to do */
};
#define PHL_VCENSUS_SLOTS 8192
static struct {
	int bReady;      /* 0 = untouched, 1 = live */
	int bFull;       /* the table filled; recording stopped */
	phl_vcensus_rec aRec[PHL_VCENSUS_SLOTS];
	sxu64 aCall[PHL_VC_KINDS],aWork[PHL_VC_KINDS];
} sVCensus;

static void VCensusDump(void)
{
	const char *zOut = getenv("PHL_VCENSUS_OUT");
	FILE *pOut = zOut ? fopen(zOut,"w") : stderr;
	sxu32 i;
	if( pOut == 0 ){
		pOut = stderr;
	}
	for( i = 0 ; i < PHL_VC_KINDS ; ++i ){
		fprintf(pOut,"# kind %u %llu %llu%s\n",i,
			(unsigned long long)sVCensus.aCall[i],(unsigned long long)sVCensus.aWork[i],
			sVCensus.bFull ? "  TRUNCATED" : "");
	}
	for( i = 0 ; i < PHL_VCENSUS_SLOTS ; ++i ){
		phl_vcensus_rec *pRec = &sVCensus.aRec[i];
		if( pRec->pSite == 0 ){
			continue;
		}
		fprintf(pOut,"SITE 0x%lx %u %llu %llu\n",
			(unsigned long)((char *)pRec->pSite - __executable_start),
			pRec->iKind,
			(unsigned long long)pRec->nCall,(unsigned long long)pRec->nWork);
	}
	if( pOut != stderr ){
		fclose(pOut);
	}
}
PH7_PRIVATE void PH7_ValueCensusNote(void *pSite,sxu32 iKind,int bWork)
{
	/* Fibonacci scramble: the low bits of a code address are not a key, and the
	 * kind has to be in it or one line's release and load share a slot. */
	sxu64 x = (sxu64)(sxuptr)pSite ^ ((sxu64)iKind * (sxu64)0x9e3779b97f4a7c15ULL);
	sxu32 i,n;
	if( !sVCensus.bReady ){
		sVCensus.bReady = 1;
		atexit(VCensusDump);
	}
	x ^= x >> 33; x *= (sxu64)0xff51afd7ed558ccdULL; x ^= x >> 29;
	i = (sxu32)x & (PHL_VCENSUS_SLOTS - 1);
	for( n = 0 ; n < PHL_VCENSUS_SLOTS ; ++n ){
		phl_vcensus_rec *pRec = &sVCensus.aRec[i];
		if( pRec->pSite == 0 ){
			pRec->pSite = pSite;
			pRec->iKind = iKind;
		}
		if( pRec->pSite == pSite && pRec->iKind == iKind ){
			pRec->nCall++;
			pRec->nWork += bWork ? 1 : 0;
			sVCensus.aCall[iKind]++;
			sVCensus.aWork[iKind] += bWork ? 1 : 0;
			return;
		}
		i = (i + 1) & (PHL_VCENSUS_SLOTS - 1);
	}
	sVCensus.bFull = 1;   /* said out loud in the dump rather than counted wrong */
}
#endif /* PHL_VALUE_CENSUS */

/* Portable 64-bit overflow-detecting arithmetic for compilers that lack the
 * GCC/Clang __builtin_*_overflow intrinsics (i.e. MSVC). The header exposes
 * these through the PH7_{ADD,SUB,MUL}_OVERFLOW64 macros; the intrinsic path
 * needs no out-of-line definition, so gate the whole block off there to avoid
 * an unused-function warning. Each sets *pR to the two's-complement wrapped
 * result and returns non-zero on overflow. The additive checks compute the
 * wrapped result via unsigned math (no signed-overflow UB) and test the sign
 * bits; the multiplicative check mirrors vm.c's proven bound-check form. */
#if !(defined(__GNUC__) || defined(__clang__))
PH7_PRIVATE int PH7_AddOverflow64(sxi64 a,sxi64 b,sxi64 *pR)
{
	*pR = (sxi64)((sxu64)a + (sxu64)b);
	/* Overflow iff the operands share a sign and the result's sign differs. */
	return ((a ^ *pR) & (b ^ *pR)) < 0;
}
PH7_PRIVATE int PH7_SubOverflow64(sxi64 a,sxi64 b,sxi64 *pR)
{
	*pR = (sxi64)((sxu64)a - (sxu64)b);
	/* Overflow iff the operands differ in sign and the result's sign differs
	 * from the minuend's. */
	return ((a ^ b) & (a ^ *pR)) < 0;
}
PH7_PRIVATE int PH7_MulOverflow64(sxi64 a,sxi64 b,sxi64 *pR)
{
	*pR = (sxi64)((sxu64)a * (sxu64)b);
	if( a == 0 || b == 0 || a == 1 || b == 1 ){
		return 0;
	}
	if( a == -1 ){
		return b == SMALLEST_INT64;
	}
	if( b == -1 ){
		return a == SMALLEST_INT64;
	}
	if( a > 0 ){
		if( b > 0 ){
			return a > LARGEST_INT64 / b;
		}else{
			return b < SMALLEST_INT64 / a;
		}
	}else{
		if( b > 0 ){
			return a < SMALLEST_INT64 / b;
		}else{
			return b < LARGEST_INT64 / a;
		}
	}
}
#endif

/* Provide PHP-style type names for values.  This utility may be reused
 * by any subsystem that works with ph7_value.
 */
PH7_PRIVATE const char *ph7_type_name(ph7_value *pVal)
{
	if( ph7_value_is_null(pVal) ) return "null";
	if( ph7_value_is_bool(pVal) ) return "bool";
	/* FLOAT before INT: ph7_value_is_int() is deliberately lenient — an
	 * integer-valued real caches an int and answers TRUE — so asking it first named
	 * a float "int" in every diagnostic that quotes a value's type
	 * (`sort(1.0)` said `must be of type array, int given` where php says `float`).
	 * A value that IS a float is a float whatever it has cached. */
	if( ph7_value_is_float(pVal) ) return "float";
	if( ph7_value_is_int(pVal) ) return "int";
	if( ph7_value_is_string(pVal) ) return "string";
	if( ph7_value_is_array(pVal) ) return "array";
	if( ph7_value_is_object(pVal) ) return "object";
	if( ph7_value_is_resource(pVal) ) return "resource";
	return "unknown";
}

/*
 * Notes on memory objects [i.e: ph7_value].
 * Internally, the PH7 virtual machine manipulates nearly all PHP values
 * [i.e: string,int,float,resource,object,bool,null..] as ph7_values structures.
 * Each ph7_values struct may cache multiple representations (string,
 * integer etc.) of the same value.
 */
/*
 * TRUE when a double is what an int64 can hold exactly -- php's
 * ZEND_DOUBLE_FITS_LONG with its non-finite screen folded in. The bounds are
 * tested in DOUBLE space and the arithmetic there is exact: -2^63 is a double
 * to the bit and so is +2^63, one past the range, with no double in between it
 * and LARGEST_INT64. Hence `>=` on the way down and `<` on the way up. NaN and
 * both infinities fail one of the two comparisons, so no libm predicate is
 * needed to screen them.
 */
PH7_PRIVATE int PH7_RealFitsInt64(double r)
{
	return r >= -9223372036854775808.0 && r < 9223372036854775808.0;
}
/*
 * Convert a 64-bit IEEE double into a 64-bit signed integer -- php's
 * zend_dval_to_lval, the answer every CAST site gives for a double no int can
 * hold: NaN and both infinities are 0, and a finite out-of-range value WRAPS
 * modulo 2^64 into the signed band (`(int)1e19` is -8446744073709551616,
 * `(int)1e30` is 5076964154930102272, `(int)1e100` is 0 because every one of
 * its low 64 bits is).
 *
 * PHL used to answer PHP_INT_MIN for all of them, in silence -- a recorded
 * divergence, and a silent wrong answer wherever a program casts a computed
 * float. The warning php prints beside the value is the cast SITE's to raise:
 * this is also the conversion an int representation is speculatively cached
 * through (MemObjTryIntger), where php says nothing at all.
 *
 * php reaches the wrap through fmod(d, 2^64); the same answer comes out of the
 * IEEE bits with no libm. A double of magnitude >= 2^63 is already an exact
 * integer -- its mantissa is scaled by 2^11 at least -- so the low 64 bits are
 * the 53-bit mantissa shifted LEFT, which is 0 once the shift reaches 64.
 */
PH7_PRIVATE sxi64 PH7_RealToInt64(double r)
{
  union { double d; sxu64 u; } bits;
  sxu64 uMag;
  int iShift;
  if( PH7_RealFitsInt64(r) ){
    /* In range: php truncates toward zero, and so does C. */
    return (sxi64)r;
  }
  if( PH7_IS_NAN(r) || PH7_IS_INF(r) ){
    return 0;
  }
  bits.d = r;
  /* Unbiased exponent, minus the 52 fraction bits: the power of two the
  ** mantissa is scaled by. |r| >= 2^63 puts it at 11 or more. */
  iShift = (int)((bits.u >> 52) & 0x7FF) - 1023 - 52;
  if( iShift >= 64 ){
    /* Every set bit sits above the 64th, so the residue is 0 -- and the shift
    ** below would be undefined. */
    return 0;
  }
  uMag = ((bits.u & 0x000FFFFFFFFFFFFFULL) | 0x0010000000000000ULL) << iShift;
  if( bits.u >> 63 ){
    /* Unsigned negation is the two's-complement residue php's `dmod += 2^64`
    ** arrives at, and is defined for every input including 0. */
    uMag = (sxu64)0 - uMag;
  }
  return (sxi64)uMag;
}
static sxi64 MemObjRealToInt(ph7_value *pObj)
{
#ifdef PH7_OMIT_FLOATING_POINT
	/* Real and 64bit integer are the same when floating point arithmetic
	 * is omitted from the build.
	 */
	return pObj->rVal;
#else
	return PH7_RealToInt64(pObj->rVal);
#endif
}
/*
 * php's `Warning: The float %s is not representable as an int, cast occurred`,
 * printed BESIDE the wrapped value MemObjRealToInt answers -- at every CAST
 * site, which is what php's zend_dval_to_lval raises it from: `(int)$f`,
 * `intval()`, `settype()`, the printf integer conversions, and a native
 * subscript that reads an int out of its offset.
 *
 * Not a DEPRECATION: php's other float->int diagnostic (`Implicit conversion
 * from float %s to int loses precision`) is the E_DEPRECATED that the scope policy refuses
 * outright with a TypeError, and it fires at the sites this one does NOT --
 * the operators, the array key, the int parameter, none of which reach a cast
 * here because the refusal comes first. An explicit cast is never lossy in
 * php's eyes, so this warning is all it says. The two other conversions that
 * read an int out of a float say nothing at all and must not call this: the
 * speculative int representation (MemObjTryIntger) and php's string-offset
 * cast, which has a message of its own.
 *
 * The value is rendered the way php's `%.*H` renders it -- the shortest
 * decimal that round-trips, the shape var_dump and serialize already share.
 */
PH7_PRIVATE void PH7_RealWarnIntCast(ph7_vm *pVm,double r)
{
	SyBlob sVal;
	char zVal[64];
	if( pVm == 0 || PH7_RealFitsInt64(r) ){
		return;
	}
	SyBlobInitFromBuf(&sVal,zVal,(sxu32)sizeof(zVal) - 1);
	PH7_AppendShortestReal(&sVal,r);
	zVal[SyBlobLength(&sVal)] = 0;   /* the blob is LOCKED: it truncates, never grows */
	VmErrorFormat(pVm,PH7_CTX_WARNING,
		"The float %s is not representable as an int, cast occurred",zVal);
}
/* The same warning asked of a VALUE: only a float can carry one, and the flag
 * test mirrors the conversion's own routing (MemObjIntValue reads MEMOBJ_REAL
 * first), so the diagnostic and the answer always describe the same branch. */
PH7_PRIVATE void PH7_MemObjWarnIntCast(ph7_value *pObj)
{
	if( pObj == 0 || (pObj->iFlags & MEMOBJ_REAL) == 0 ){
		return;
	}
	PH7_RealWarnIntCast(pObj->pVm,(double)pObj->rVal);
}
/*
 * Convert a raw token value typically a stream of digit [i.e: hex,octal,binary or decimal]
 * to a 64-bit integer.
 */
PH7_PRIVATE sxi64 PH7_TokenValueToInt64(SyString *pVal)
{
	sxi64 iVal = 0;
	if( pVal->nByte <= 0 ){
		return 0;
	}
	if( pVal->zString[0] == '0' ){
		sxi32 c;
		if( pVal->nByte == sizeof(char) ){
			return 0;
		}
		c = pVal->zString[1];
		if( c  == 'x' || c == 'X' ){
			/* Hex digit stream */
			SyHexStrToInt64(pVal->zString,pVal->nByte,(void *)&iVal,0);
		}else if( c == 'b' || c == 'B' ){
			/* Binary digit stream */
			SyBinaryStrToInt64(pVal->zString,pVal->nByte,(void *)&iVal,0);
		}else if( c == 'o' || c == 'O' ){
			/* PHP 8.1 explicit octal 0o/0O: skip the two-char prefix and parse the
			 * remaining octal digits (SyOctalStrToInt64 expects no letter prefix). */
			if( pVal->nByte > 2 ){
				SyOctalStrToInt64(pVal->zString + 2,pVal->nByte - 2,(void *)&iVal,0);
			}
		}else{
			/* Legacy octal digit stream (leading 0) */
			SyOctalStrToInt64(pVal->zString,pVal->nByte,(void *)&iVal,0);
		}
	}else{
		/* Decimal digit stream */
		SyStrToInt64(pVal->zString,pVal->nByte,(void *)&iVal,0);
	}
	return iVal;
}
/*
 * TRUE when the numeric PREFIX that ends at zTail is float-SHAPED -- it carries
 * a '.' or a complete exponent. This is php's is_numeric_string answering
 * IS_DOUBLE, and it decides which of two entirely different readings the bytes
 * get: an integer-shaped run is read from its DIGITS, a float-shaped one from
 * the double they spell.
 */
static int MemObjNumericPrefixIsFloat(ph7_value *pObj,const char *zTail)
{
	const char *z = (const char *)SyBlobData(&pObj->sBlob);
	while( z < zTail ){
		if( z[0] == '.' || z[0] == 'e' || z[0] == 'E' ){
			return TRUE;
		}
		z++;
	}
	return FALSE;
}
#ifndef PH7_OMIT_FLOATING_POINT
/*
 * php's zend_dval_to_lval_cap: the double->int conversion a NUMERIC STRING
 * takes, which is not the one a real float takes. This one SATURATES at the
 * int64 bounds and answers 0 for a value that is not finite, where the cast of
 * an actual float answers PHP_INT_MIN for every out-of-range case
 * (MemObjRealToInt -- a recorded divergence). PHL has always
 * saturated the integer-shaped overflow, so `(int)"99999999999999999999"` is
 * PHP_INT_MAX in both engines; this is the same rule for the shapes that reach
 * it through a double.
 */
static sxi64 MemObjRealToIntCap(ph7_real r)
{
	/* NaN fails both comparisons and either infinity fails one of them, so this
	 * screens all three without a libm predicate. */
	if( !(r >= -1.7976931348623157e308 && r <= 1.7976931348623157e308) ){
		return 0;
	}
	if( r >= 9223372036854775808.0 ){    /* +2^63, exact in double space */
		return LARGEST_INT64;
	}
	if( r < -9223372036854775808.0 ){
		return SMALLEST_INT64;
	}
	return (sxi64)r;
}
#endif /* PH7_OMIT_FLOATING_POINT */
/*
 * Return some kind of 64-bit integer value which is the best we can
 * do at representing the value that pObj describes as a string
 * representation.
 */
static sxi64 MemObjStringToInt(ph7_value *pObj,int *pOverflow)
{
	sxi64 iVal = 0;
#ifndef PH7_OMIT_FLOATING_POINT
	const char *zTail = 0;
	if( PH7_MemObjStringNumericPrefix(pObj,&zTail)
	 && MemObjNumericPrefixIsFloat(pObj,zTail) ){
		/* A float-shaped string is a DOUBLE first and an int second, which is the
		 * only reading that makes `(int)"1e3"` the 1000 it says: reading its
		 * digits stops at the 'e' and answers the mantissa's integer part, so
		 * "1e3" was 1, "1.5e2" was 1 and "-2e2" was -2. The '.' forms were wrong
		 * the same way wherever the double rounds away from the digits --
		 * `(int)"0.9999999999999999999"` is 1, not 0. */
		ph7_real rVal = 0.0;
		SyStrToReal((const char *)SyBlobData(&pObj->sBlob),SyBlobLength(&pObj->sBlob),
			(void *)&rVal,0);
		if( pOverflow ){
			/* php reports no overflow for a float-shaped string however large it
			 * is: it was always going to be a double, so no digits were lost. */
			*pOverflow = 0;
		}
		return MemObjRealToIntCap(rVal);
	}
#endif /* PH7_OMIT_FLOATING_POINT */
	/* A *string* is always read in base 10 by php: "012" is 12, "0x1A" and "0b11"
	 * are 0. Only a source *literal* carries a base prefix, and that is decoded by
	 * the compiler (PH7_TokenValueToInt64) -- not here. */
	SyStrToInt64Ex((const char *)SyBlobData(&pObj->sBlob),SyBlobLength(&pObj->sBlob),(void *)&iVal,0,pOverflow);
	return iVal;
}
/*
 * Call a magic class method [i.e: __toString(),__toInt(),...]
 * Return SXRET_OK if the magic method is available and have been
 * successfully called. Any other return value indicates failure.
 */
static sxi32 MemObjCallClassCastMethod(
	ph7_vm *pVm,               /* VM that trigger the invocation */
	ph7_class_instance *pThis, /* Target class instance [i.e: Object] */
	const char *zMethod,       /* Magic method name [i.e: __toString] */
	sxu32 nLen,                /* Method name length */
	ph7_value *pResult         /* OUT: Store the return value of the magic method here */
	)
{
	ph7_class_method *pMethod;
	/* Check if the method is available */
	pMethod = PH7_ClassExtractMethod(pThis->pClass,zMethod,nLen);
	if( pMethod == 0 ){
		/* No such method */
		return SXERR_NOTFOUND;
	}
	/* Invoke the desired method and hand back ITS status: a magic cast method
	 * that threw must not be reported as a successful call, or the caller
	 * expands its fallback and the abandoned coercion produces a value (echo
	 * printed "Object" after a caught __toString() throw). */
	{
		SyString *pSavedNative = PH7_VmImplicitCallerArm(&(*pVm));
		ph7_class_instance *pFencedIn = pVm->pFencedExc;
		sxi32 rc = PH7_VmCallClassMethod(&(*pVm),&(*pThis),pMethod,&(*pResult),0,0);
		pVm->pNativeFrameName = pSavedNative;
		if( rc == SXRET_OK && pVm->pFencedExc != 0 && pVm->pFencedExc != pFencedIn ){
			/* The method threw and a throw fence parked it: a call made from the
			 * top-level code reports that as a normal return, but it threw */
			rc = PH7_EXCEPTION;
		}
		return rc;
	}
}
/*
 * The number an object's own STRING is -- php's cast_object with IS_LONG /
 * IS_DOUBLE for the one class that answers those (PH7_CLASS_NUM_AS_STRING).
 *
 * Both casts read the same text, so this answers the integer and, when the
 * caller wants it, writes the float beside it: `(int)$x` on `<c>2.5</c>` is 2
 * and `(float)$x` is 2.5, exactly as the two string conversions would give.
 * Silent: this class HAS an answer, so php raises nothing.
 */
static sxi64 MemObjIntFromClassString(ph7_vm *pVm,ph7_class_instance *pThis,ph7_real *pReal)
{
	ph7_value sText;
	sxi64 iVal = 0;
	if( pReal ){
		*pReal = 0;
	}
	if( pVm == 0 || pThis == 0 ){
		return 0;
	}
	PH7_MemObjInit(pVm,&sText);
	if( MemObjCallClassCastMethod(pVm,pThis,"__toString",sizeof("__toString")-1,&sText)
		== SXRET_OK && (sText.iFlags & MEMOBJ_STRING) ){
		iVal = MemObjStringToInt(&sText,0);
		if( pReal ){
			SyStrToReal((const char *)SyBlobData(&sText.sBlob),
				SyBlobLength(&sText.sBlob),(void *)pReal,0);
		}
	}
	PH7_MemObjRelease(&sText);
	return iVal;
}
/*
 * Return some kind of integer value which is the best we can
 * do at representing the value that pObj describes as an integer.
 * If pObj is an integer, then the value is exact. If pObj is
 * a floating-point then  the value returned is the integer part.
 * If pObj is a string, then we make an attempt to convert it into
 * a integer and return that.
 * If pObj represents a NULL value, return 0.
 */
static sxi64 MemObjIntValue(ph7_value *pObj)
{
	sxi32 iFlags;
	iFlags = pObj->iFlags;
	if (iFlags & MEMOBJ_REAL ){
		return MemObjRealToInt(&(*pObj));
	}else if( iFlags & (MEMOBJ_INT|MEMOBJ_BOOL) ){
		return pObj->x.iVal;
	}else if (iFlags & MEMOBJ_STRING) {
		/* php's (int) cast SATURATES an out-of-range numeric string, so the
		 * overflow report is deliberately dropped here. Only the string->NUMBER
		 * conversion (PH7_MemObjToNumeric) acts on it. */
		return MemObjStringToInt(&(*pObj),0);
	}else if( iFlags & MEMOBJ_NULL ){
		return 0;
	}else if( iFlags & MEMOBJ_HASHMAP ){
		/* php: (int) of an array is 0 when empty, 1 otherwise -- NOT the element
		 * count. PHL returned the count, so `(int)[1,2,3]` was 3. (bool) already
		 * followed php; int/float did not.) */
		ph7_hashmap *pMap = (ph7_hashmap *)pObj->x.pOther;
		sxu32 n = pMap->nEntry;
		PH7_HashmapUnref(pMap);
		return n > 0 ? 1 : 0;
	}else if( iFlags & MEMOBJ_OBJ ){
		/* php has NO __toInt(): casting an object to int warns and yields 1. PH7's
		 * __toInt() was an extension that changed the meaning of valid php source
		 * (the scope policy), so `(int)$obj` silently returned user data where php diagnoses.
		 *
		 * Two classes are php's own exception -- the curl easy and multi handles,
		 * which answer their OBJECT HANDLE and say nothing, because they used to be
		 * resources and `(int)$h` used to be the resource id (PH7_CLASS_HANDLE_ID).
		 * Every door that asks an int of a value comes through here, which is what
		 * makes intval(), settype(), `%d` and array_sum() agree with the cast. */
		ph7_class_instance *pInst = (ph7_class_instance *)pObj->x.pOther;
		if( pInst && pInst->pClass && PH7_ClassCastsToHandleId(pInst->pClass) ){
			sxi64 iId = (sxi64)pInst->nObjId;
			PH7_ClassInstanceUnref(pInst);
			return iId;
		}
		if( pInst && pInst->pClass && PH7_ClassNumberIsString(pInst->pClass) ){
			/* php's SimpleXMLElement casts to the NUMBER ITS TEXT IS, silently. */
			sxi64 iVal = MemObjIntFromClassString(pObj->pVm,pInst,0);
			PH7_ClassInstanceUnref(pInst);
			return iVal;
		}
		if( pInst && pInst->pClass ){
			VmErrorFormat(pObj->pVm,PH7_CTX_WARNING,
				"Object of class %z could not be converted to int",&pInst->pClass->sDisp);
		}
		PH7_ClassInstanceUnref(pInst);
		return 1;
	}else if(iFlags & MEMOBJ_RES ){
		/* php casts a resource to its ID, not to 1: two distinct resources must not
		 * compare equal, which they did while every one of them cast to 1. */
		return (sxi64)PH7_VmResourceId(pObj->pVm,pObj->x.pOther);
	}
	/* CANT HAPPEN */
	return 0;
}
/*
 * Return some kind of real value which is the best we can
 * do at representing the value that pObj describes as a real.
 * If pObj is a real, then the value is exact.If pObj is an
 * integer then the integer  is promoted to real and that value
 * is returned.
 * If pObj is a string, then we make an attempt to convert it
 * into a real and return that.
 * If pObj represents a NULL value, return 0.0
 */
static ph7_real MemObjRealValue(ph7_value *pObj)
{
	sxi32 iFlags;
	iFlags = pObj->iFlags;
	if( iFlags & MEMOBJ_REAL ){
		return pObj->rVal;
	}else if (iFlags & (MEMOBJ_INT|MEMOBJ_BOOL) ){
		return (ph7_real)pObj->x.iVal;
	}else if (iFlags & MEMOBJ_STRING){
		SyString sString;
#ifdef PH7_OMIT_FLOATING_POINT
		ph7_real rVal = 0;
#else
		ph7_real rVal = 0.0;
#endif
		SyStringInitFromBuf(&sString,SyBlobData(&pObj->sBlob),SyBlobLength(&pObj->sBlob));
		if( SyBlobLength(&pObj->sBlob) > 0 ){
			/* Convert as much as we can */
#ifdef PH7_OMIT_FLOATING_POINT
			rVal = MemObjStringToInt(&(*pObj),0);
#else
			SyStrToReal(sString.zString,sString.nByte,(void *)&rVal,0);
#endif
		}
		return rVal;
	}else if( iFlags & MEMOBJ_NULL ){
#ifdef PH7_OMIT_FLOATING_POINT
		return 0;
#else
		return 0.0;
#endif
	}else if( iFlags & MEMOBJ_HASHMAP ){
		/* php: (float) of an array is 0.0 when empty, 1.0 otherwise -- see the int
		 * branch above. */
		ph7_hashmap *pMap = (ph7_hashmap *)pObj->x.pOther;
		sxu32 n = pMap->nEntry;
		PH7_HashmapUnref(pMap);
		return n > 0 ? (ph7_real)1.0 : (ph7_real)0.0;
	}else if( iFlags & MEMOBJ_OBJ ){
		/* php has NO __toFloat(): casting an object to float warns and yields 1.0. */
		ph7_class_instance *pInst = (ph7_class_instance *)pObj->x.pOther;
		if( pInst && pInst->pClass && PH7_ClassNumberIsString(pInst->pClass) ){
			ph7_real rV = 0;
			(void)MemObjIntFromClassString(pObj->pVm,pInst,&rV);
			PH7_ClassInstanceUnref(pInst);
			return rV;
		}
		if( pInst && pInst->pClass ){
			VmErrorFormat(pObj->pVm,PH7_CTX_WARNING,
				"Object of class %z could not be converted to float",&pInst->pClass->sDisp);
		}
		PH7_ClassInstanceUnref(pInst);
		return (ph7_real)1.0;
	}else if(iFlags & MEMOBJ_RES ){
		return (ph7_real)PH7_VmResourceId(pObj->pVm,pObj->x.pOther);
	}
	/* NOT REACHED  */
	return 0;
}
#ifndef PH7_OMIT_FLOATING_POINT
/*
 * Post-process a libc-formatted float into php's exact shape (php_gcvt /
 * smart_str_append_double semantics): strip the exponent's zero padding
 * (libc's 1e+08 becomes php's 1e+8; a zero exponent stays e+0) and, when
 * bGeneric is set (%g-style output, including the default float->string
 * cast), make an exponent-form mantissa keep a fractional digit
 * (1e+20 -> 1.0e+20). zBuf must be NUL-terminated with at least two bytes
 * of spare capacity past the NUL. Returns the new length.
 * Defined here (not builtin.c) because the float->string cast below needs it
 * even when builtin.c's formatting region is compiled out
 * (PH7_DISABLE_DISK_IO); the printf family reuses it from PH7_InputFormat.
 */
PH7_PRIVATE sxi32 PH7_PhpFloatShape(char *zBuf,sxi32 nLen,int bGeneric)
{
	sxi32 iExp,i;
	iExp = nLen - 1;
	while( iExp > 0 && zBuf[iExp] != 'e' && zBuf[iExp] != 'E' ){
		iExp--;
	}
	if( iExp <= 0 ){
		return nLen; /* No exponent part (fixed notation) */
	}
	{
		sxi32 iDig = iExp + 1;
		sxi32 iFirst;
		if( zBuf[iDig] == '+' || zBuf[iDig] == '-' ){
			iDig++;
		}
		iFirst = iDig;
		while( zBuf[iFirst] == '0' && iFirst + 1 < nLen
		 && zBuf[iFirst+1] >= '0' && zBuf[iFirst+1] <= '9' ){
			iFirst++;
		}
		if( iFirst > iDig ){
			sxi32 nStrip = iFirst - iDig;
			for( i = iDig ; i + nStrip <= nLen ; i++ ){
				zBuf[i] = zBuf[i+nStrip]; /* moves the NUL too */
			}
			nLen -= nStrip;
		}
	}
	if( bGeneric ){
		int bHasDot = 0;
		for( i = 0 ; i < iExp ; i++ ){
			if( zBuf[i] == '.' ){ bHasDot = 1; break; }
		}
		if( !bHasDot ){
			for( i = nLen ; i >= iExp ; i-- ){
				zBuf[i+2] = zBuf[i]; /* moves the NUL too */
			}
			zBuf[iExp] = '.';
			zBuf[iExp+1] = '0';
			nLen += 2;
		}
	}
	return nLen;
}
#endif /* PH7_OMIT_FLOATING_POINT */
/*
 * Return the string representation of a given ph7_value.
 * Returns SXRET_OK, or the PH7_EXCEPTION/PH7_ABORT status of a __toString()
 * that threw -- the only way this can fail, and the only case in which pOut is
 * left without a rendering of pObj.
 */
static sxi32 MemObjStringValue(SyBlob *pOut,ph7_value *pObj,sxu8 bStrictBool)
{
	if( pObj->iFlags & MEMOBJ_REAL ){
		/* Handle special floating-point values first */
		if( PH7_IS_NAN(pObj->rVal) ){
			SyBlobAppend(&(*pOut),"NAN",3);
		}else if( PH7_IS_INF(pObj->rVal) ){
			if( pObj->rVal < 0.0 ){
				SyBlobAppend(&(*pOut),"-INF",4);
			}else{
				SyBlobAppend(&(*pOut),"INF",3);
			}
		}else{
#ifndef PH7_OMIT_FLOATING_POINT
			/* php's float->string conversion (echo/concat/cast):
			 * zend_gcvt at EG(precision) -- the precision directive, 14 by
			 * default, 0 read as 1 -- with an uppercase exponent marker
			 * (smart_str_append_double): 1/3 -> "0.33333333333333", 1e15 ->
			 * "1.0E+15", -0.0 -> "-0". %G's fixed-vs-exponent rule is gcvt's
			 * at every precision, and libc supplies correctly-rounded digits
			 * (exact ones past 17); PH7_PhpFloatShape applies php's
			 * exponent/fraction quirks. -1 is the shortest round trip, with
			 * gcvt's threshold at 17 -- serialize_precision's shape. */
			int iPrec = pObj->pVm ? pObj->pVm->iPrecision : 14;
			if( iPrec < 0 ){
				PH7_AppendShortestReal(pOut,pObj->rVal);
			}else{
				/* A double has at most 767 significant digits, so a larger
				 * precision prints the same exact expansion. */
				char zNum[1100];
				sxi32 n;
				if( iPrec == 0 ){
					iPrec = 1;
				}else if( iPrec > 800 ){
					iPrec = 800;
				}
				n = (sxi32)snprintf(zNum,sizeof(zNum),"%.*G",iPrec,pObj->rVal);
				if( n < 0 || n >= (sxi32)sizeof(zNum) - 2 ){
					n = (sxi32)SyStrlen(zNum);
				}
				n = PH7_PhpFloatShape(zNum,n,TRUE);
				SyBlobAppend(&(*pOut),zNum,(sxu32)n);
			}
#else
			SyBlobFormat(&(*pOut),"%.15g",pObj->rVal);
#endif
		}
	}else if( pObj->iFlags & MEMOBJ_INT ){
		SyBlobFormat(&(*pOut),"%qd",pObj->x.iVal);
		/* %qd (BSD quad) is equivalent to %lld in the libc printf */
	}else if( pObj->iFlags & MEMOBJ_BOOL ){
		if( bStrictBool ){
			/* Actual string cast: true -> "1", false -> "" (like PHP) */
			if( pObj->x.iVal ){
				SyBlobAppend(&(*pOut),"1",sizeof("1")-1);
			}
			/* false produces empty string, nothing to append */
		}else{
			/* Display path (var_dump, print_r): show TRUE/FALSE */
			if( pObj->x.iVal ){
				SyBlobAppend(&(*pOut),"TRUE",sizeof("TRUE")-1);
			}else{
				SyBlobAppend(&(*pOut),"FALSE",sizeof("FALSE")-1);
			}
		}
	}else if( pObj->iFlags & MEMOBJ_HASHMAP ){
		SyBlobAppend(&(*pOut),"Array",sizeof("Array")-1);
		PH7_HashmapUnref((ph7_hashmap *)pObj->x.pOther);
	}else if( pObj->iFlags & MEMOBJ_OBJ ){
		ph7_value sResult;
		sxi32 rc;
		/* Invoke the __toString() method if available */
		PH7_MemObjInit(pObj->pVm,&sResult);
		rc = MemObjCallClassCastMethod(pObj->pVm,(ph7_class_instance *)pObj->x.pOther,
			"__toString",sizeof("__toString")-1,&sResult);
		if( rc == PH7_EXCEPTION || rc == PH7_ABORT ){
			/* __toString() threw: php abandons the coercion and propagates. Append
			 * NOTHING -- appending the placeholder here made `echo $o` print
			 * "Object" AFTER the catch had already run, and turned the `.=`
			 * lvalue and settype()'s target into that string. Return BEFORE the
			 * unref: the caller keeps pObj as it was, so it still owns this
			 * instance reference. */
			PH7_MemObjRelease(&sResult);
			return rc;
		}
		if( rc == SXRET_OK && (sResult.iFlags & MEMOBJ_STRING) ){
			/* Expand the method return value, the EMPTY string included: `""` is a
			 * value, and requiring a non-empty one sent
			 * `__toString(){ return ""; }` down the placeholder path, so `"[$o]"`
			 * read "[Object]" where php reads "[]". php's own guarantee that the
			 * result IS a string is the implicit `string` return type on
			 * __toString (installed at its declaration); the fallback below is now
			 * reachable only for a class with no __toString at all -- which only
			 * the SILENT coercions get this far with -- or a C-thunk method whose
			 * result no return-type check governs. */
			SyBlobDup(&sResult.sBlob,pOut);
		}else{
			/* Expand "Object": a PHL-internal rendering for the coercions php never
			 * performs (array keys, sort comparisons, print_r), never user-visible. */
			SyBlobAppend(&(*pOut),"Object",sizeof("Object")-1);
		}
		PH7_ClassInstanceUnref((ph7_class_instance *)pObj->x.pOther);
		PH7_MemObjRelease(&sResult);
	}else if(pObj->iFlags & MEMOBJ_RES ){
		/* php renders a resource as "Resource id #N" with its sequential id; the
		 * old "ResourceID_0x<pointer>" leaked an address and matched nothing. */
		SyBlobFormat(&(*pOut),"Resource id #%u",PH7_VmResourceId(pObj->pVm,pObj->x.pOther));
	}
	return SXRET_OK;
}
/*
 * Return some kind of boolean value which is the best we can do
 * at representing the value that pObj describes as a boolean.
 * When converting to boolean, the following values are considered FALSE
 * (php's exact set):
 * NULL
 * the boolean FALSE itself.
 * the integer 0 (zero).
 * the real 0.0 (zero).
 * the empty string "" and the string "0" (nothing else: "00", "0.0", " ",
 * and "false" are all TRUE in php — the historical PH7 zero-stream and
 * "false"/"on"/"yes" special cases changed the meaning of valid PHP source
 * and were removed under the scope policy PH7-ism policy).
 * an array with zero elements.
 */
static sxi32 MemObjIsTruthy(ph7_value *pObj)
{
	sxi32 iFlags;
	iFlags = pObj->iFlags;
	if (iFlags & MEMOBJ_REAL ){
#ifdef PH7_OMIT_FLOATING_POINT
		return pObj->rVal ? 1 : 0;
#else
		/* A NaN is neither zero nor equal to itself, so it is TRUE -- php's
		 * answer too, behind the warning PH7_MemObjToBool raises. */
		return pObj->rVal != 0.0 ? 1 : 0;
#endif
	}else if( iFlags & (MEMOBJ_INT|MEMOBJ_BOOL) ){
		/* BOOL is here for `empty()`, which asks this of a value of ANY type; the
		 * bool CONVERSION never does (it returns early when the bit is set). */
		return pObj->x.iVal ? 1 : 0;
	}else if (iFlags & MEMOBJ_STRING) {
		SyString sString;
		SyStringInitFromBuf(&sString,SyBlobData(&pObj->sBlob),SyBlobLength(&pObj->sBlob));
		/* php: a string is FALSE iff it is empty or exactly "0" */
		if( sString.nByte == 0 ){
			return 0;
		}
		if( sString.nByte == 1 && sString.zString[0] == '0' ){
			return 0;
		}
		return 1;
	}else if( iFlags & MEMOBJ_NULL ){
		return 0;
	}else if( iFlags & MEMOBJ_HASHMAP ){
		return ((ph7_hashmap *)pObj->x.pOther)->nEntry > 0 ? TRUE : FALSE;
	}else if( iFlags & MEMOBJ_OBJ ){
		/* php has NO __toBool(): an object is ALWAYS truthy, with no diagnostic.
		 * PH7's __toBool() could make `if ($obj)` take the other branch, so this
		 * extension changed control flow in valid php source.
		 *
		 * An INTERNAL class may still install php's cast_object handler for
		 * _IS_BOOL, which is a different thing entirely -- it is not reachable
		 * from PHP source and php ships exactly one: a zero BcMath\Number is
		 * falsy, so `if ($n)` and `empty($n)` read the VALUE. */
		int bNative = 1;
		if( PH7_ClassNativeBool((ph7_class_instance *)pObj->x.pOther,&bNative) ){
			return bNative;
		}
		return 1;
	}else if(iFlags & MEMOBJ_RES ){
		return pObj->x.pOther != 0;
	}
	/* NOT REACHED */
	return 0;
}
/*
 * The same question asked by a CONVERSION, which is about to overwrite the
 * payload and so owes it a reference drop. Nothing else about the answer
 * differs -- which is the point: `empty()` and `array_filter()`'s default test
 * used to carry a SECOND set of rules (PH7_MemObjIsEmpty), and it disagreed.
 */
static sxi32 MemObjBooleanValue(ph7_value *pObj)
{
	sxi32 rc = MemObjIsTruthy(&(*pObj));
	if( pObj->iFlags & MEMOBJ_HASHMAP ){
		PH7_HashmapUnref((ph7_hashmap *)pObj->x.pOther);
	}else if( pObj->iFlags & MEMOBJ_OBJ ){
		PH7_ClassInstanceUnref((ph7_class_instance *)pObj->x.pOther);
	}
	return rc;
}
/*
 * If the ph7_value is of type real,try to make it an integer also.
 */
static sxi32 MemObjTryIntger(ph7_value *pObj)
{
	pObj->x.iVal = MemObjRealToInt(&(*pObj));
  /* Only mark the value as an integer if
  **
  **    (1) the round-trip conversion real->int->real is a no-op, and
  **    (2) The integer is neither the largest nor the smallest
  **        possible integer
  **
  ** The second and third terms in the following conditional enforces
  ** the second condition under the assumption that addition overflow causes
  ** values to wrap around.  On x86 hardware, the third term is always
  ** true and could be omitted.  But we leave it in because other
  ** architectures might behave differently.
  */
	if( pObj->rVal ==(ph7_real)pObj->x.iVal && pObj->x.iVal>SMALLEST_INT64
      && pObj->x.iVal<LARGEST_INT64 ){
		  pObj->iFlags |= MEMOBJ_INT;
	}
	return SXRET_OK;
}
/*
 * Convert a ph7_value to type integer.Invalidate any prior representations.
 */
/*
 * A value converted IN PLACE stops naming its stream handle, and the count it
 * held on it goes with the mark (MemObjSetType clears both). Taken before the
 * conversion -- which may read the handle (its resource id) -- and given back
 * after it: losing it kept every handle a script had tested (`if ($f)`, `!$f`,
 * `$f == false`, `echo $f`) open, descriptor and all, until the end of the run.
 */
#define MEMOBJ_STREAM_HELD(OBJ) (((OBJ)->iFlags & MEMOBJ_STREAMRES) ? (OBJ)->x.pOther : 0)
#define MEMOBJ_STREAM_LET_GO(PTR) do{ if( PTR ){ PH7_StreamValueUnref(PTR); } }while(0)
PH7_PRIVATE sxi32 PH7_MemObjToInteger(ph7_value *pObj)
{
	if( (pObj->iFlags & MEMOBJ_INT) == 0 ){
		void *pHeld = MEMOBJ_STREAM_HELD(pObj);
		/* Preform the conversion */
		pObj->x.iVal = MemObjIntValue(&(*pObj));
		/* Invalidate any prior representations */
		SyBlobRelease(&pObj->sBlob);
		MemObjSetType(pObj,MEMOBJ_INT);
		MEMOBJ_STREAM_LET_GO(pHeld);
	}
	return SXRET_OK;
}
/*
 * Convert a ph7_value to type real (Try to get an integer representation also).
 * Invalidate any prior representations
 */
PH7_PRIVATE sxi32 PH7_MemObjToReal(ph7_value *pObj)
{
	if((pObj->iFlags & MEMOBJ_REAL) == 0 ){
		void *pHeld = MEMOBJ_STREAM_HELD(pObj);
		/* Preform the conversion */
		pObj->rVal = MemObjRealValue(&(*pObj));
		/* Invalidate any prior representations */
		SyBlobRelease(&pObj->sBlob);
		MemObjSetType(pObj,MEMOBJ_REAL);
		/* Try to get an integer representation */
		MemObjTryIntger(&(*pObj));
		MEMOBJ_STREAM_LET_GO(pHeld);
	}
	return SXRET_OK;
}
/*
 * Convert a ph7_value to type boolean.Invalidate any prior representations.
 */
static sxi32 MemObjToBoolQuiet(ph7_value *pObj)
{
	if( (pObj->iFlags & MEMOBJ_BOOL) == 0 ){
		void *pHeld = MEMOBJ_STREAM_HELD(pObj);
		/* Preform the conversion */
		pObj->x.iVal = MemObjBooleanValue(&(*pObj));
		/* Invalidate any prior representations */
		SyBlobRelease(&pObj->sBlob);
		MemObjSetType(pObj,MEMOBJ_BOOL);
		MEMOBJ_STREAM_LET_GO(pHeld);
	}
	return SXRET_OK;
}
/*
 * The same conversion where a php PROGRAM asked for it, which is every
 * truthiness site there is: `(bool)`, `if`, `!`, `&&`, the ternary, `empty()`,
 * `boolval()`, `settype()`, a `bool` parameter internal or userland,
 * `array_filter`'s default test. php 8.5 warns from all of them when the value
 * is a NaN -- `unexpected NAN value was coerced to bool` -- and answers TRUE.
 *
 * A COMPARISON is not one of them: `NAN == true` is silent in php, and it
 * reaches the same conversion, which is why the quiet form above exists.
 */
/*
 * php 8.5's warning for a NaN a cast turns into something that cannot hold it:
 * `(array) NAN`, `(object) NAN`, settype() to array, object or null
 * (zend_nan_coerced_to_type_warning). zType is the target's name.
 */
PH7_PRIVATE void PH7_MemObjNanCoercionWarn(ph7_value *pObj,const char *zType)
{
	if( (pObj->iFlags & (MEMOBJ_REAL|MEMOBJ_INT|MEMOBJ_STRING|MEMOBJ_BOOL|MEMOBJ_HASHMAP|MEMOBJ_OBJ)) == MEMOBJ_REAL
	 && pObj->pVm && PH7_IS_NAN(pObj->rVal) ){
		VmErrorFormat(pObj->pVm,PH7_CTX_WARNING,"unexpected NAN value was coerced to %s",zType);
	}
}
PH7_PRIVATE sxi32 PH7_MemObjToBool(ph7_value *pObj)
{
	if( (pObj->iFlags & (MEMOBJ_BOOL|MEMOBJ_REAL)) == MEMOBJ_REAL
	 && pObj->pVm && PH7_IS_NAN(pObj->rVal) ){
		VmErrorFormat(pObj->pVm,PH7_CTX_WARNING,
			"unexpected NAN value was coerced to bool");
	}
	return MemObjToBoolQuiet(&(*pObj));
}
/*
 * Convert a ph7_value to type string.Prior representations are NOT invalidated.
 */
PH7_PRIVATE sxi32 PH7_MemObjToString(ph7_value *pObj)
{
	sxi32 rc = SXRET_OK;
	if( (pObj->iFlags & MEMOBJ_STRING) == 0 ){
		void *pHeld = MEMOBJ_STREAM_HELD(pObj);
		/* Perform the conversion */
		SyBlobReset(&pObj->sBlob); /* Reset the internal buffer */
		rc = MemObjStringValue(&pObj->sBlob,&(*pObj),TRUE);
		if( rc == PH7_EXCEPTION || rc == PH7_ABORT ){
			/* A __toString() that threw: the coercion is abandoned, so the value
			 * keeps its own type (and its instance reference — MemObjStringValue
			 * skipped the unref for exactly this). php's `$o .= "x"` likewise
			 * leaves $o holding the object after the throw is caught. */
			return rc;
		}
		MemObjSetType(pObj,MEMOBJ_STRING);
		MEMOBJ_STREAM_LET_GO(pHeld);
	}
	return rc;
}
/*
 * php's cast_object handler with IS_STRING: an object whose class declares no
 * __toString() cannot be coerced, and php answers the CATCHABLE
 *   Error: Object of class X could not be converted to string
 * PH7 instead expanded the literal placeholder "Object" (a PH7-ism the old
 * comment attributed to the language manual), so `echo $o`, `"$o"`,
 * `(string)$o` and `"x".$o` all produced a six-byte string where php throws —
 * a silent wrong answer that survived every arity and type check. The int and
 * float casts have diagnosed php's way for a while (MemObjIntValue /
 * MemObjRealValue warn "could not be converted to int/float"); only the string
 * cast still carried the placeholder.
 *
 * The object is left UNTOUCHED: php's throw abandons the coercion, so the
 * lvalue that reached a `$o .= "x"` or a settype($o,'string') still holds its
 * object afterwards. Every caller either routes the status (the opcode sites,
 * via PH7_DISPATCH_TOSTRING_RC) or records it on its call context (the builtin
 * sites: echo/print/settype), and none of them reads the value back. The
 * settype() site then blanks its target itself, because php's
 * convert_to_string() has already done so by the time the Error escapes.
 */
static sxi32 MemObjThrowNotStringable(ph7_value *pObj)
{
	ph7_class_instance *pInst = (ph7_class_instance *)pObj->x.pOther;
	SyBlob sMsg;
	SyBlobInit(&sMsg,&pObj->pVm->sAllocator);
	SyBlobFormat(&sMsg,"Object of class %z could not be converted to string",
		&pInst->pClass->sDisp);
	/* VmThrowBuiltinError consumes (releases) sMsg */
	return VmThrowBuiltinError(pObj->pVm,"Error",sizeof("Error")-1,&sMsg);
}
/*
 * TRUE when a user-visible string coercion of pObj must throw instead: pObj is
 * an object and its class has no __toString(). Inherited and trait methods
 * count -- PH7_ClassExtractMethod walks the same chain the call would.
 */
PH7_PRIVATE int PH7_MemObjIsNotStringable(ph7_value *pObj)
{
	ph7_class_instance *pInst;
	if( (pObj->iFlags & MEMOBJ_OBJ) == 0 || pObj->pVm == 0 ){
		return FALSE;
	}
	pInst = (ph7_class_instance *)pObj->x.pOther;
	if( pInst == 0 || pInst->pClass == 0 ){
		return FALSE;
	}
	return PH7_ClassExtractMethod(pInst->pClass,"__toString",sizeof("__toString")-1) == 0;
}
/*
 * User-visible array->string coercion. php emits an E_WARNING
 * "Array to string conversion" wherever an ARRAY is coerced to a string FOR
 * THE USER -- echo/print, concatenation and `.=`, the (string) cast, string
 * interpolation "$arr", a variable-variable NAME `$$arr`, printf/sprintf %s,
 * implode(), and settype($x,'string') -- but it stays SILENT for the internal
 * coercions that merely format a value for inspection or use it as a lookup
 * key (print_r/var_export/serialize, array-key canonicalisation, sort
 * comparisons, and the `ph7_value_to_string` embedder API). Those sites keep
 * the bare PH7_MemObjToString; the user-visible ones call this instead.
 *
 * Behaviour is otherwise identical to PH7_MemObjToString: a no-op when pObj is
 * already a string. The warning routes through pObj->pVm, which every VM-owned
 * ph7_value carries.
 *
 * The OBJECT side is the other half of "user-visible": a class with no
 * __toString() throws php's catchable Error here (MemObjThrowNotStringable)
 * and the value is left alone, while the SILENT internal coercions keep
 * rendering it -- so an array key, a sort comparison or print_r never throws,
 * exactly as php never throws for them.
 *
 * Returns SXRET_OK, or the PH7_EXCEPTION/PH7_ABORT status of the throw.
 */
PH7_PRIVATE sxi32 PH7_MemObjToStringUV(ph7_value *pObj)
{
	if( pObj->iFlags & MEMOBJ_STRING ){
		return SXRET_OK;
	}
	if( (pObj->iFlags & MEMOBJ_HASHMAP) && pObj->pVm ){
		PH7_VmThrowError(pObj->pVm,0,PH7_CTX_WARNING,"Array to string conversion");
	}
	/* php 8.5's other coercion warning, and it rides HERE for the same reason
	 * that one does: this is the conversion a program asked for -- a cast, echo,
	 * concatenation, interpolation, a `string` parameter -- and not the internal
	 * one a comparison or a debug renderer makes. A NaN is the only float that
	 * warns; INF and -INF spell themselves out in silence. */
	if( (pObj->iFlags & MEMOBJ_REAL) && pObj->pVm && PH7_IS_NAN(pObj->rVal) ){
		PH7_VmThrowError(pObj->pVm,0,PH7_CTX_WARNING,
			"unexpected NAN value was coerced to string");
	}
	if( PH7_MemObjIsNotStringable(pObj) ){
		return MemObjThrowNotStringable(pObj);
	}
	return PH7_MemObjToString(pObj);
}
/*
 * Nullify a ph7_value.In other words invalidate any prior
 * representation.
 */
PH7_PRIVATE sxi32 PH7_MemObjToNull(ph7_value *pObj)
{
	return PH7_MemObjRelease(pObj);
}
/*
 * Convert a ph7_value to type array.Invalidate any prior representations.
  * According to the PHP language reference manual.
  *   For any of the types: integer, float, string, boolean converting a value
  *   to an array results in an array with a single element with index zero
  *   and the value of the scalar which was converted.
  */
PH7_PRIVATE sxi32 PH7_MemObjToHashmap(ph7_value *pObj)
{
	if( (pObj->iFlags & MEMOBJ_HASHMAP) == 0 ){
		ph7_hashmap *pMap;
		/* Allocate a new hashmap instance */
		pMap = PH7_NewHashmap(pObj->pVm,0,0);
		if( pMap == 0 ){
			return SXERR_MEM;
		}
		if( (pObj->iFlags & MEMOBJ_NULL) == 0 ){
			/*
			 * According to the PHP language reference manual.
			 *   For any of the types: integer, float, string, boolean and resource,
			 *   converting a value to an array results in an array with a single
			 *   element with index zero and the value which was converted. Only null
			 *   converts to the EMPTY array (`(array)$fp` is `[0 => $fp]`).
			 */
			if( pObj->iFlags & MEMOBJ_OBJ ){
				ph7_class_instance *pInst = (ph7_class_instance *)pObj->x.pOther;
				if( pInst && pObj->pVm->pClosureClass
				 && pInst->pClass == pObj->pVm->pClosureClass ){
					/* php's convert_to_array tests for a Closure FIRST, ahead of the
					 * property handler, and wraps it the way it wraps a scalar:
					 * `(array)$closure` is `[0 => $closure]`, not the shape
					 * var_dump shows. Closure is final, so the exact-class test is
					 * php's (Z_OBJCE_P(op) == zend_ce_closure). */
					PH7_HashmapInsert(pMap,0/* Automatic index assign */,&(*pObj));
				}else{
					/* Object cast */
					PH7_ClassInstanceToHashmap(pInst,pMap);
				}
			}else{
				/* Insert a single element */
				PH7_HashmapInsert(pMap,0/* Automatic index assign */,&(*pObj));
			}
			SyBlobRelease(&pObj->sBlob);
		}
		/* Invalidate any prior representation */
		PH7_MemObjRelease(pObj);
		MemObjSetType(pObj,MEMOBJ_HASHMAP);
		pObj->x.pOther = pMap;
	}
	return SXRET_OK;
}
/* Per-entry callback for the array branch of the (object) cast: add one dynamic
 * property to the target stdClass, named by the array key (rendered as a string,
 * matching PHP) and holding a copy of the value. */
struct VmObjCastData { ph7_vm *pVm; ph7_class_instance *pStd; };
static int VmArrayToObjectWalk(ph7_value *pKey,ph7_value *pValue,void *pUserData)
{
	struct VmObjCastData *pData = (struct VmObjCastData *)pUserData;
	ph7_value *pSlot;
	/* pKey and pValue are walk-owned temporaries (PH7_HashmapWalk passes pointers to
	 * its own stack-local sKey/sValue, not slots inside pVm->aMemObj), so they survive
	 * the slot reservation inside PH7_VmCreateDynamicAttr — no snapshot needed. pKey is
	 * safe to coerce in place. */
	PH7_MemObjToString(pKey);
	pSlot = PH7_VmCreateDynamicAttr(pData->pVm,pData->pStd,
		(const char *)SyBlobData(&pKey->sBlob),(sxu32)SyBlobLength(&pKey->sBlob),0);
	if( pSlot ){
		PH7_MemObjStore(pValue,pSlot);
	}
	return SXRET_OK;
}
/*
 * Convert a ph7_value to type object, invalidating any prior representation.
 * The new object is a (PHP-empty) stdClass populated with dynamic properties,
 * matching PHP's (object) cast:
 *   - array  -> one property per entry (key rendered as a string -> name).
 *   - scalar -> a single property named "scalar".
 *   - null   -> an empty stdClass (no properties).
 *   - object -> returned unchanged (the MEMOBJ_OBJ guard below).
 */
PH7_PRIVATE sxi32 PH7_MemObjToObject(ph7_value *pObj)
{
	if( (pObj->iFlags & MEMOBJ_OBJ) == 0 ){
		ph7_class_instance *pStd;
		ph7_class *pClass;
		ph7_vm *pVm;
		/* Point to the underlying VM + the stdClass */
		pVm = pObj->pVm;
		pClass = pVm->pStdClass ? pVm->pStdClass
			: PH7_VmExtractClass(pVm,"stdClass",sizeof("stdClass")-1,0,0);
		if( pClass == 0 ){
			/* Can't happen,load null instead */
			PH7_MemObjRelease(pObj);
			return SXRET_OK;
		}
		/* Instanciate a new (empty) stdClass object */
		pStd = PH7_NewClassInstance(pVm,pClass);
		if( pStd == 0 ){
			/* Out of memory */
			PH7_MemObjRelease(pObj);
			return SXRET_OK;
		}
		pStd->iRef = 1;
		if( pObj->iFlags & MEMOBJ_HASHMAP ){
			/* Array: one dynamic property per entry. An element that IS a reference
			 * hands the property its slot rather than a copy -- php keeps the
			 * reference, so `(object)['k' => &$v]` and $v stay one variable -- and
			 * that needs the element's own slot, which the walker's temporaries
			 * do not carry. Every other element is copied as before. */
			ph7_hashmap *pMap = (ph7_hashmap *)pObj->x.pOther;
			ph7_hashmap_node *pNode = PH7_HashmapFirst(pMap);
			sxu32 n = pMap->nEntry;
			struct VmObjCastData sData;
			sData.pVm = pVm;
			sData.pStd = pStd;
			while( n > 0 && pNode ){
				ph7_hashmap_node *pNext = pNode->pPrev; /* reverse link -- insertion order */
				if( PH7_VmSlotRefCount(pVm,pNode->nValIdx) >= 2 ){
					ph7_value sKey;
					VmClassAttr *pVmAttr = 0;
					PH7_MemObjInit(pVm,&sKey);
					PH7_HashmapExtractNodeKey(pNode,&sKey);
					PH7_MemObjToString(&sKey);
					if( PH7_VmCreateDynamicAttr(pVm,pStd,(const char *)SyBlobData(&sKey.sBlob),
						(sxu32)SyBlobLength(&sKey.sBlob),&pVmAttr) && pVmAttr ){
						PH7_VmBindAttrRef(pVm,pVmAttr,pNode->nValIdx);
					}
					PH7_MemObjRelease(&sKey);
				}else{
					ph7_value sKey,sVal;
					PH7_MemObjInit(pVm,&sKey);
					PH7_MemObjInit(pVm,&sVal);
					PH7_HashmapExtractNodeKey(pNode,&sKey);
					PH7_HashmapExtractNodeValue(pNode,&sVal,TRUE);
					VmArrayToObjectWalk(&sKey,&sVal,&sData);
					PH7_MemObjRelease(&sKey);
					PH7_MemObjRelease(&sVal);
				}
				pNode = pNext;
				n--;
			}
		}else if( (pObj->iFlags & MEMOBJ_NULL) == 0 ){
			/* Scalar (int/float/bool/string): a single "scalar" property. */
			ph7_value *pSlot = PH7_VmCreateDynamicAttr(pVm,pStd,"scalar",sizeof("scalar")-1,0);
			if( pSlot ){
				PH7_MemObjStore(pObj,pSlot);
			}
		}
		/* (A NULL source yields an empty stdClass — nothing to populate.) */
		/* Invalidate any prior representation */
		PH7_MemObjRelease(pObj);
		/* Save the new instance */
		pObj->x.pOther = pStd;
		MemObjSetType(pObj,MEMOBJ_OBJ);
	}
	return SXRET_OK;
}
/*
 * Return a pointer to the appropriate convertion method associated
 * with the given type.
 * Note on type juggling.
 * Accoding to the PHP language reference manual
 *  PHP does not require (or support) explicit type definition in variable
 *  declaration; a variable's type is determined by the context in which
 *  the variable is used. That is to say, if a string value is assigned
 *  to variable $var, $var becomes a string. If an integer value is then
 *  assigned to $var, it becomes an integer.
 */
PH7_PRIVATE ProcMemObjCast PH7_MemObjCastMethod(sxi32 iFlags)
{
	if( iFlags & MEMOBJ_STRING ){
		return PH7_MemObjToString;
	}else if( iFlags & MEMOBJ_INT ){
		return PH7_MemObjToInteger;
	}else if( iFlags & MEMOBJ_REAL ){
		return PH7_MemObjToReal;
	}else if( iFlags & MEMOBJ_BOOL ){
		return PH7_MemObjToBool;
	}else if( iFlags & MEMOBJ_HASHMAP ){
		return PH7_MemObjToHashmap;
	}else if( iFlags & MEMOBJ_OBJ ){
		return PH7_MemObjToObject;
	}else if( iFlags & MEMOBJ_NULL ){
		/* `null` is a type, not a weak-coercion target: never silently cast a
		 * value to null for a standalone `null` type hint. Return/property
		 * enforcement reject a non-null value before reaching here; this guards
		 * the parameter default-value path from quietly nulling a non-null
		 * default. */
		return 0;
	}
	/* NULL cast */
	return PH7_MemObjToNull;
}
/*
 * Return TRUE only if the entire string held by pValue (optionally surrounded
 * by whitespace, with an optional sign) is a well-formed PHP numeric string.
 * This mirrors PHP's is_numeric_string grammar used for is_numeric() and the
 * loose-comparison numeric gate:
 *
 *   [ws] [sign] ( D+ [.D*] | .D+ ) [ (e|E) [sign] D+ ] [ws]   (whole string)
 *
 * Implemented directly rather than via SyStrIsNumeric — which returns OK on any
 * numeric PREFIX (so it wrongly accepts "10abc"/"0x1A"/"0b101") and requires a
 * leading digit (so it wrongly rejects ".5"/"-.5", valid in PHP). Unlike a
 * strtod-based classifier this needs no NUL-terminated buffer. Returns FALSE for
 * a non-string value.
 */
/*
 * Scan php's numeric-string grammar and report the longest numeric PREFIX.
 * Returns 1 when the string starts with a number, 0 when nothing numeric is
 * there at all ("abc", "", ".", "e5"). On success *pzTail points just past the
 * prefix, so the caller can tell a fully numeric string ("1e3", " 5 ") from a
 * merely leading-numeric one ("5abc", "1e", "0x1A") -- php warns on the latter
 * and rejects a string with no prefix outright.
 */
PH7_PRIVATE int PH7_MemObjStringNumericPrefix(ph7_value *pValue,const char **pzTail)
{
	const char *z, *zEnd;
	sxu32 n;
	int bDigit = 0;
	if( (pValue->iFlags & MEMOBJ_STRING) == 0 ){
		return 0;
	}
	z = (const char *)SyBlobData(&pValue->sBlob);
	n = SyBlobLength(&pValue->sBlob);
	if( n == 0 ){
		return 0;
	}
	zEnd = z + n;
	while( z < zEnd && (unsigned char)z[0] < 0xc0 && SyisSpace(z[0]) ){
		z++;
	}
	if( z < zEnd && (z[0] == '+' || z[0] == '-') ){
		z++;
	}
	while( z < zEnd && (unsigned char)z[0] < 0xc0 && SyisDigit(z[0]) ){
		z++; bDigit = 1;
	}
	if( z < zEnd && z[0] == '.' ){
		z++;
		while( z < zEnd && (unsigned char)z[0] < 0xc0 && SyisDigit(z[0]) ){
			z++; bDigit = 1;
		}
	}
	/* At least one mantissa digit required (rejects "", ".", "+", "e5"). */
	if( !bDigit ){
		return 0;
	}
	/* Optional exponent — only joins the prefix if it carries a digit. "1e" has
	 * the numeric prefix "1" with the 'e' left in the tail, exactly as php reads it. */
	if( z < zEnd && (z[0] == 'e' || z[0] == 'E') ){
		const char *zExp = z;
		z++;
		if( z < zEnd && (z[0] == '+' || z[0] == '-') ){
			z++;
		}
		if( z >= zEnd || (unsigned char)z[0] >= 0xc0 || !SyisDigit(z[0]) ){
			z = zExp;
		}else{
			while( z < zEnd && (unsigned char)z[0] < 0xc0 && SyisDigit(z[0]) ){
				z++;
			}
		}
	}
	if( pzTail ){
		*pzTail = z;
	}
	return 1;
}
/*
 * TRUE only if the WHOLE string is a well-formed php numeric string
 * (trailing whitespace allowed, nothing else).
 */
PH7_PRIVATE int PH7_MemObjStringIsNumeric(ph7_value *pValue)
{
	const char *zTail = 0, *zEnd;
	if( !PH7_MemObjStringNumericPrefix(pValue,&zTail) ){
		return 0;
	}
	zEnd = (const char *)SyBlobData(&pValue->sBlob) + SyBlobLength(&pValue->sBlob);
	while( zTail < zEnd && (unsigned char)zTail[0] < 0xc0 && SyisSpace(zTail[0]) ){
		zTail++;
	}
	return zTail == zEnd ? 1 : 0;
}
/*
 * php's three-way is_numeric_string classification, which only the loose
 * string/string comparison needs to tell apart. Returns TRUE when pObj is a
 * wholly-numeric INTEGER-shaped string -- the shape php reads as a long -- and
 * then reports through *piOverflow whether its digit run ran PAST the int64
 * range (1 positive side, -1 negative, 0 fits) and through *prVal the double
 * those bytes convert to when it did.
 *
 * FALSE covers a value that is not a string, a string that is not wholly
 * numeric, and a FLOAT-shaped one -- php reports no overflow for that last case
 * however large it is, because it was always going to be a double, so making it
 * one lost no digits.
 *
 * Reads pObj without converting it: the comparison still needs the operand
 * intact when this says no.
 */
static int MemObjStringIntShape(ph7_value *pObj,int *piOverflow,ph7_real *prVal)
{
	const char *zTail = 0;
	int iOverflow = 0;
	*piOverflow = 0;
	if( (pObj->iFlags & MEMOBJ_STRING) == 0 || !PH7_MemObjStringIsNumeric(pObj) ){
		return FALSE;
	}
	if( !PH7_MemObjStringNumericPrefix(pObj,&zTail) ){
		return FALSE;
	}
	/* Integer-shaped only: a '.' or a complete exponent inside the prefix makes
	 * it a float, exactly as PH7_MemObjToNumeric decides the type. */
	if( MemObjNumericPrefixIsFloat(pObj,zTail) ){
		return FALSE;
	}
	MemObjStringToInt(pObj,&iOverflow);
	*piOverflow = iOverflow;
	if( iOverflow != 0 && prVal ){
		SyStrToReal((const char *)SyBlobData(&pObj->sBlob),SyBlobLength(&pObj->sBlob),(void *)prVal,0);
	}
	return TRUE;
}
/*
 * Check whether the ph7_value is numeric [i.e: int/float/bool] or looks
 * like a numeric number [i.e: if the ph7_value is of type string.].
 * Return TRUE if numeric.FALSE otherwise.
 */
PH7_PRIVATE sxi32 PH7_MemObjIsNumeric(ph7_value *pObj)
{
	if( pObj->iFlags & ( MEMOBJ_BOOL|MEMOBJ_INT|MEMOBJ_REAL) ){
		return TRUE;
	}else if( pObj->iFlags & (MEMOBJ_NULL|MEMOBJ_HASHMAP|MEMOBJ_OBJ|MEMOBJ_RES) ){
		return FALSE;
	}else if( pObj->iFlags & MEMOBJ_STRING ){
		/* TRUE only if the whole string is a well-formed PHP numeric string. */
		return PH7_MemObjStringIsNumeric(pObj) ? TRUE : FALSE;
	}
	/* NOT REACHED */
	return FALSE;
}
/*
 * Check whether the ph7_value is empty.Return TRUE if empty.
 * FALSE otherwise.
 * An ph7_value is considered empty if the following are true:
 * NULL value.
 * Boolean FALSE.
 * Integer/Float with a 0 (zero) value.
 * An empty string or a stream of 0 (zero) [i.e: "0","00","000",...].
 * An empty array.
 * NOTE
 *  OBJECT VALUE MUST NOT BE MODIFIED.
 */
PH7_PRIVATE sxi32 PH7_MemObjIsEmpty(ph7_value *pObj)
{
	/* php's `empty($x)` is `!zend_is_true($x)` -- the same question the bool cast
	 * asks, and this used to answer it with rules of its own. They disagreed on a
	 * string of MORE THAN ONE zero: the old walk called every `"0"` run empty, so
	 * `empty("00")` was true and `array_filter(["00"])` dropped it, where php
	 * keeps both (only `""` and the single byte `"0"` are false there). The
	 * warning php raises when a NaN is coerced rides the same door, since
	 * `empty(NAN)` warns there. */
	if( (pObj->iFlags & (MEMOBJ_BOOL|MEMOBJ_REAL)) == MEMOBJ_REAL
	 && pObj->pVm && PH7_IS_NAN(pObj->rVal) ){
		VmErrorFormat(pObj->pVm,PH7_CTX_WARNING,
			"unexpected NAN value was coerced to bool");
	}
	return !MemObjIsTruthy(&(*pObj));
}
/*
 * Convert a ph7_value so that it has types MEMOBJ_REAL or MEMOBJ_INT
 * or both.
 * Invalidate any prior representations. Every effort is made to force
 * the conversion, even if the input is a string that does not look
 * completely like a number.Convert as much of the string as we can
 * and ignore the rest.
 */
PH7_PRIVATE sxi32 PH7_MemObjToNumeric(ph7_value *pObj)
{
	if( pObj->iFlags & (MEMOBJ_INT|MEMOBJ_REAL|MEMOBJ_BOOL|MEMOBJ_NULL) ){
		if( pObj->iFlags & (MEMOBJ_BOOL|MEMOBJ_NULL) ){
			if( pObj->iFlags & MEMOBJ_NULL ){
				pObj->x.iVal = 0;
			}
			MemObjSetType(pObj,MEMOBJ_INT);
		}
		/* Already numeric */
		return  SXRET_OK;
	}
	if( pObj->iFlags & MEMOBJ_STRING ){
		const char *zTail = 0;
		int bNum, bReal = 0;
		/* php reads the longest numeric PREFIX and its shape decides the type: a
		 * '.' or a *complete* exponent inside that prefix makes it a float, else an
		 * int. Deciding from the raw string instead mistyped "1e" as float(1) --
		 * php sees the prefix "1" there and yields int(1). */
		bNum = PH7_MemObjStringNumericPrefix(pObj,&zTail);
		if( bNum ){
			const char *z = (const char *)SyBlobData(&pObj->sBlob);
			while( z < zTail ){
				if( z[0] == '.' || z[0] == 'e' || z[0] == 'E' ){
					bReal = 1;
					break;
				}
				z++;
			}
		}
		if( bReal ){
			PH7_MemObjToReal(&(*pObj));
		}else{
			if( !bNum ){
				/* The input does not look at all like a number,set the value to 0 */
				pObj->x.iVal = 0;
			}else{
				int iOverflow = 0;
				/* Convert as much as we can */
				pObj->x.iVal = MemObjStringToInt(&(*pObj),&iOverflow);
#ifndef PH7_OMIT_FLOATING_POINT
				if( iOverflow ){
					/* php: an integer-shaped numeric string whose digit run runs past
					 * the int64 range is a FLOAT, and every arithmetic operator
					 * inherits that because they all come through here. Clamping it
					 * instead answered PHP_INT_MAX for "9223372036854775808" + 0 and
					 * -- worse -- PHP_INT_MIN for "-9223372036854775809" + 0, a value
					 * with no relation to the input. The float is read from the same
					 * bytes by MemObjRealValue's SyStrToReal, which is also what the
					 * (float) cast has always answered; the (int) CAST keeps
					 * saturating, as php's does. The integer-only build has no float
					 * to promote TO, so it keeps the saturated int -- the same choice
					 * OP_ADD's overflow arm makes there. */
					PH7_MemObjToReal(&(*pObj));
					return SXRET_OK;
				}
#endif
			}
			MemObjSetType(pObj,MEMOBJ_INT);
			SyBlobRelease(&pObj->sBlob);
		}
	}else if(pObj->iFlags & (MEMOBJ_OBJ|MEMOBJ_HASHMAP|MEMOBJ_RES)){
		if( pObj->iFlags & MEMOBJ_OBJ ){
			ph7_class_instance *pInst = (ph7_class_instance *)pObj->x.pOther;
			if( pInst && pInst->pClass && PH7_ClassNumberIsString(pInst->pClass)
			 && PH7_MemObjToString(pObj) == SXRET_OK ){
				/* php's cast_object answers IS_NUMBER from the object's TEXT, and
				 * the text's own shape then decides int or float -- so
				 * `$xml->price + 0` on `<price>2.5</price>` is 2.5 and not 2. The
				 * value is a STRING now, so this recursion ends here. */
				return PH7_MemObjToNumeric(pObj);
			}
		}
		PH7_MemObjToInteger(pObj);
	}else{
		/* Perform a blind cast */
		PH7_MemObjToReal(&(*pObj));
	}
	return SXRET_OK;
}
/*
 * Apply Perl-style increment to a string ph7_value in place.
 * Walks the bytes right-to-left: digits 0-8 / letters a-y, A-Y bump in
 * place; '9' wraps to '0' with carry; 'z' to 'a'; 'Z' to 'A'. A non-
 * alphanumeric byte stops the walk without prepending. If carry survives
 * past index 0, prepend '1', 'a', or 'A' depending on the class of the
 * last carried character. Empty strings become "1".
 *
 * Caller must ensure pObj is MEMOBJ_STRING and not a numeric string;
 * this routine never reclassifies the type, so a result like "e0" stays
 * a string even though it looks numeric.
 */
PH7_PRIVATE sxi32 PH7_MemObjStringIncrement(ph7_value *pObj)
{
	enum CarryClass { CARRY_NONE = 0, CARRY_LOWER, CARRY_UPPER, CARRY_DIGIT };
	enum CarryClass last_class = CARRY_NONE;
	sxu32 nLen, pos;
	sxu8 *zStr;
	int carry = 1;
	int ch;
	/* Force ownership: the blob may be SXBLOB_RDONLY (e.g., from
	 * PH7_MemObjLoad), in which case BlobPrepareGrow copies on demand
	 * and clears the flag.  On an already-owned blob with spare capacity
	 * (the common case under PHL's growth allocator), this is a no-op
	 * append; on an exact-fit owned blob it triggers a single realloc. */
	if( SyBlobLength(&pObj->sBlob) > 0 ){
		SyBlobMakePrivate(&pObj->sBlob);
	}
	nLen = SyBlobLength(&pObj->sBlob);
	if( nLen == 0 ){
		SyBlobAppend(&pObj->sBlob,"1",sizeof(char));
		return SXRET_OK;
	}
	zStr = (sxu8 *)SyBlobData(&pObj->sBlob);
	pos = nLen;
	while( pos > 0 ){
		pos--;
		ch = zStr[pos];
		if( ch >= 'a' && ch <= 'z' ){
			if( ch == 'z' ){
				zStr[pos] = 'a';
				last_class = CARRY_LOWER;
				continue;
			}
			zStr[pos]++;
			carry = 0;
			break;
		}else if( ch >= 'A' && ch <= 'Z' ){
			if( ch == 'Z' ){
				zStr[pos] = 'A';
				last_class = CARRY_UPPER;
				continue;
			}
			zStr[pos]++;
			carry = 0;
			break;
		}else if( ch >= '0' && ch <= '9' ){
			if( ch == '9' ){
				zStr[pos] = '0';
				last_class = CARRY_DIGIT;
				continue;
			}
			zStr[pos]++;
			carry = 0;
			break;
		}else{
			/* non-alphanumeric: stop without prepending */
			carry = 0;
			break;
		}
	}
	if( carry ){
		sxu8 prepend;
		sxu32 i;
		switch( last_class ){
			case CARRY_LOWER: prepend = (sxu8)'a'; break;
			case CARRY_UPPER: prepend = (sxu8)'A'; break;
			default:          prepend = (sxu8)'1'; break;
		}
		/* Append a sentinel byte to grow nByte by 1 (capacity grows too). */
		SyBlobAppend(&pObj->sBlob,"\0",sizeof(char));
		zStr = (sxu8 *)SyBlobData(&pObj->sBlob);
		nLen = SyBlobLength(&pObj->sBlob);
		/* Shift right by 1, walking from the end so overlapping is safe. */
		for( i = nLen - 1; i > 0; i-- ){
			zStr[i] = zStr[i - 1];
		}
		zStr[0] = prepend;
	}
	return SXRET_OK;
}
/*
 * Try a get an integer representation of the given ph7_value.
 * If the ph7_value is not of type real,this function is a no-op.
 */
PH7_PRIVATE sxi32 PH7_MemObjTryInteger(ph7_value *pObj)
{
	if( pObj->iFlags & MEMOBJ_REAL ){
		/* Work only with reals */
		MemObjTryIntger(&(*pObj));
	}
	return SXRET_OK;
}
/*
 * Initialize a ph7_value to the null type.
 */
PH7_PRIVATE sxi32 PH7_MemObjInit(ph7_vm *pVm,ph7_value *pObj)
{
	PHL_VC_NOTE(PHL_VC_INIT,1);
	/* Zero the structure */
	SyZero(pObj,sizeof(ph7_value));
	/* Initialize fields */
	pObj->pVm = pVm;
	SyBlobInit(&pObj->sBlob,&pVm->sAllocator);
	/* Set the NULL type */
	pObj->iFlags = MEMOBJ_NULL;
	return SXRET_OK;
}
/*
 * Initialize a ph7_value to the integer type.
 */
PH7_PRIVATE sxi32 PH7_MemObjInitFromInt(ph7_vm *pVm,ph7_value *pObj,sxi64 iVal)
{
	/* Zero the structure */
	SyZero(pObj,sizeof(ph7_value));
	/* Initialize fields */
	pObj->pVm = pVm;
	SyBlobInit(&pObj->sBlob,&pVm->sAllocator);
	/* Set the desired type */
	pObj->x.iVal = iVal;
	pObj->iFlags = MEMOBJ_INT;
	return SXRET_OK;
}
/*
 * Initialize a ph7_value to the boolean type.
 */
PH7_PRIVATE sxi32 PH7_MemObjInitFromBool(ph7_vm *pVm,ph7_value *pObj,sxi32 iVal)
{
	/* Zero the structure */
	SyZero(pObj,sizeof(ph7_value));
	/* Initialize fields */
	pObj->pVm = pVm;
	SyBlobInit(&pObj->sBlob,&pVm->sAllocator);
	/* Set the desired type */
	pObj->x.iVal = iVal ? 1 : 0;
	pObj->iFlags = MEMOBJ_BOOL;
	return SXRET_OK;
}
/*
 * Initialize a ph7_value to the real type.
 */
PH7_PRIVATE sxi32 PH7_MemObjInitFromReal(ph7_vm *pVm,ph7_value *pObj,ph7_real rVal)
{
	/* Zero the structure */
	SyZero(pObj,sizeof(ph7_value));
	/* Initialize fields */
	pObj->pVm = pVm;
	SyBlobInit(&pObj->sBlob,&pVm->sAllocator);
	/* Set the desired type */
	pObj->rVal = rVal;
	pObj->iFlags = MEMOBJ_REAL;
	return SXRET_OK;
}
/*
 * Initialize a ph7_value to the array type.
 */
PH7_PRIVATE sxi32 PH7_MemObjInitFromArray(ph7_vm *pVm,ph7_value *pObj,ph7_hashmap *pArray)
{
	/* Zero the structure */
	SyZero(pObj,sizeof(ph7_value));
	/* Initialize fields */
	pObj->pVm = pVm;
	SyBlobInit(&pObj->sBlob,&pVm->sAllocator);
	/* Set the desired type */
	pObj->iFlags = MEMOBJ_HASHMAP;
	pObj->x.pOther = pArray;
	return SXRET_OK;
}
/*
 * Initialize a ph7_value to the string type.
 */
PH7_PRIVATE sxi32 PH7_MemObjInitFromString(ph7_vm *pVm,ph7_value *pObj,const SyString *pVal)
{
	/* Zero the structure */
	SyZero(pObj,sizeof(ph7_value));
	/* Initialize fields */
	pObj->pVm = pVm;
	SyBlobInit(&pObj->sBlob,&pVm->sAllocator);
	if( pVal ){
		/* Append contents */
		SyBlobAppend(&pObj->sBlob,(const void *)pVal->zString,pVal->nByte);
	}
	/* Set the desired type */
	pObj->iFlags = MEMOBJ_STRING;
	return SXRET_OK;
}
/*
 * Append some contents to the internal buffer of a given ph7_value.
 * If the given ph7_value is not of type string,this function
 * invalidate any prior representation and set the string type.
 * Then a simple append operation is performed.
 */
PH7_PRIVATE sxi32 PH7_MemObjStringAppend(ph7_value *pObj,const char *zData,sxu32 nLen)
{
	sxi32 rc;
	if( (pObj->iFlags & MEMOBJ_STRING) == 0 ){
		/* Invalidate any prior representation */
		PH7_MemObjRelease(pObj);
		MemObjSetType(pObj,MEMOBJ_STRING);
	}
	/* Append contents */
	rc = SyBlobAppend(&pObj->sBlob,zData,nLen);
	return rc;
}
#if 0
/*
 * Format and append some contents to the internal buffer of a given ph7_value.
 * If the given ph7_value is not of type string,this function invalidate
 * any prior representation and set the string type.
 * Then a simple format and append operation is performed.
 */
PH7_PRIVATE sxi32 PH7_MemObjStringFormat(ph7_value *pObj,const char *zFormat,va_list ap)
{
	sxi32 rc;
	if( (pObj->iFlags & MEMOBJ_STRING) == 0 ){
		/* Invalidate any prior representation */
		PH7_MemObjRelease(pObj);
		MemObjSetType(pObj,MEMOBJ_STRING);
	}
	/* Format and append contents */
	rc = SyBlobFormatAp(&pObj->sBlob,zFormat,ap);
	return rc;
}
#endif
/*
 * Duplicate the contents of a ph7_value.
 */
PH7_PRIVATE sxi32 PH7_MemObjStore(ph7_value *pSrc,ph7_value *pDest)
{
	ph7_class_instance *pObj = 0;
	ph7_hashmap *pMap = 0;
	void *pRes = 0;
	sxi32 rc;
	PHL_VC_NOTE(PHL_VC_STORE,(pSrc->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_OBJ)) != 0);
	if( pSrc->iFlags & MEMOBJ_HASHMAP ){
		/* Increment reference count */
		((ph7_hashmap *)pSrc->x.pOther)->iRef++;
	}else if( pSrc->iFlags & MEMOBJ_OBJ ){
		/* Increment reference count */
		((ph7_class_instance *)pSrc->x.pOther)->iRef++;
	}else if( pSrc->iFlags & MEMOBJ_STREAMRES ){
		/* One more holder of the stream handle -- see io_private.nValRef. Taken
		 * BEFORE the destination drops its own, so `$h = $h` cannot close it. */
		PH7_StreamValueRef(pSrc->x.pOther);
	}
	if( pDest->iFlags & MEMOBJ_HASHMAP ){
		pMap = (ph7_hashmap *)pDest->x.pOther;
	}else if( pDest->iFlags & MEMOBJ_OBJ ){
		pObj = (ph7_class_instance *)pDest->x.pOther;
	}else if( pDest->iFlags & MEMOBJ_STREAMRES ){
		pRes = pDest->x.pOther;
	}
	PH7_MEMOBJ_COPY_SCALAR(pDest,pSrc);
	pDest->iFlags &= ~MEMOBJ_AUX;
	rc = SXRET_OK;
	if( SyBlobLength(&pSrc->sBlob) > 0 ){
		SyBlobReset(&pDest->sBlob);
		rc = SyBlobDup(&pSrc->sBlob,&pDest->sBlob);
	}else{
		if( SyBlobLength(&pDest->sBlob) > 0 ){
			SyBlobRelease(&pDest->sBlob);
		}
	}
	if( pMap ){
		PH7_HashmapUnref(pMap);
	}else if( pObj ){
		PH7_ClassInstanceUnref(pObj);
	}else if( pRes ){
		/* The handle the destination used to name loses this value. */
		PH7_StreamValueUnref(pRes);
	}
	if( rc == SXRET_OK && (pDest->iFlags & MEMOBJ_HASHMAP)
	 && pDest->pVm
	 && (ph7_hashmap *)pDest->x.pOther == pDest->pVm->pGlobal
	 /* Identity, not nIdx: transient values carry nIdx==0 (SyZero), which
	  * collides with a typical nGlobalIdx of 0 and would skip the snapshot
	  * for closure envs and other non-slot destinations. */
	 && pDest != (ph7_value *)PH7_MemObjAt(&pDest->pVm->aMemObj,pDest->pVm->nGlobalIdx) ){
		/* php 8.1: a COPY of $GLOBALS ($snap = $GLOBALS, $a[] = $GLOBALS,
		 * by-value argument passing, return $GLOBALS, ...) is a by-value
		 * SNAPSHOT of the symbol table with its reference entries
		 * flattened — never a live alias. Materialize it here, the one
		 * store choke point (loads/subscript access keep sharing, so
		 * $GLOBALS[$k] reads and writes stay live). */
		ph7_hashmap *pSnap = PH7_NewHashmap(pDest->pVm,0,0);
		if( pSnap && PH7_HashmapDupMaterialized((ph7_hashmap *)pDest->x.pOther,pSnap) == SXRET_OK ){
			PH7_HashmapUnref((ph7_hashmap *)pDest->x.pOther);
			pDest->x.pOther = pSnap;
		}else if( pSnap ){
			PH7_HashmapUnref(pSnap);
		}
	}
	return rc;
}
/*
 * Read a value WITHOUT converting the caller's copy of it.
 *
 * Every ph7_value_to_xxx()/PH7_MemObjToXxx() is destructive: it rewrites the
 * object it is handed and throws the prior representation away. That is right
 * for a VM operand, and wrong for an entry a builtin FETCHED out of an array
 * the script still holds — an $options member, a stream-filter parameter, a
 * proc_open descriptor — where converting in place rewrites the script's own
 * array (php's zval_get_long()/zval_get_string() family never touch theirs).
 *
 * PH7_ValuePeek loads an aliasing copy into pScratch (which the caller must
 * have PH7_MemObjInit'd and must PH7_MemObjRelease afterwards) and answers it,
 * so the destructive conversion lands on the copy. A string read through it
 * stays valid until the scratch value is released. The three scalar wrappers
 * carry their own scratch for the common case.
 */
PH7_PRIVATE ph7_value * PH7_ValuePeek(ph7_value *pVal,ph7_value *pScratch)
{
	PH7_MemObjLoad(pVal,pScratch);
	return pScratch;
}
PH7_PRIVATE sxi64 PH7_ValuePeekInt64(ph7_value *pVal)
{
	ph7_value sTmp;
	sxi64 iVal;
	PH7_MemObjInit(pVal->pVm,&sTmp);
	PH7_MemObjLoad(pVal,&sTmp);
	PH7_MemObjToInteger(&sTmp);
	iVal = sTmp.x.iVal;
	PH7_MemObjRelease(&sTmp);
	return iVal;
}
#ifndef PH7_OMIT_FLOATING_POINT
PH7_PRIVATE ph7_real PH7_ValuePeekReal(ph7_value *pVal)
{
	ph7_value sTmp;
	ph7_real rVal;
	PH7_MemObjInit(pVal->pVm,&sTmp);
	PH7_MemObjLoad(pVal,&sTmp);
	PH7_MemObjToReal(&sTmp);
	rVal = sTmp.rVal;
	PH7_MemObjRelease(&sTmp);
	return rVal;
}
#endif /* PH7_OMIT_FLOATING_POINT */
PH7_PRIVATE int PH7_ValuePeekBool(ph7_value *pVal)
{
	ph7_value sTmp;
	int bVal;
	PH7_MemObjInit(pVal->pVm,&sTmp);
	PH7_MemObjLoad(pVal,&sTmp);
	PH7_MemObjToBool(&sTmp);
	bVal = sTmp.x.iVal != 0;
	PH7_MemObjRelease(&sTmp);
	return bVal;
}
/*
 * Invalidate any prior representation of a given ph7_value.
 *
 * The SLOW half of PH7_MemObjRelease (ph7int.h), which is the door every caller
 * still writes. This body runs only for a value that actually owns something: a
 * hashmap or instance reference, a string blob, or one of the three AUX carriers.
 * The inline guard turns the other 43.1% of the engine's 2.72 billion releases
 * into a test. Nothing below may act on a value that is MEMOBJ_NULL and carries
 * no AUX bit -- that combination never reaches here.
 */
PH7_PRIVATE sxi32 PH7_MemObjReleaseSlow(ph7_value *pObj)
{
	/* The array-literal position markers die with the slot's contents: they describe
	 * where this value sat in the literal LOAD_MAP has now read, and the next value to
	 * occupy the slot sits somewhere else in some other literal. Cleared first, ahead of
	 * every early return below -- see MEMOBJ_AUX_STACKMARK. */
	pObj->iFlags &= ~MEMOBJ_AUX_STACKMARK;
	if( pObj->iFlags & MEMOBJ_AUX_COALSTROFF ){
		/* A `$s[k] ??= v` peek result OWNS the heap VmCoalStrOff holding its raw
		 * offset. Free it HERE, before the MEMOBJ_NULL short-circuit below and for
		 * the same reason as the DEFPATH carrier above: this is the universal
		 * release site every pop / abort / exception-unwind routes through, so an
		 * abandoned `??=` cannot leak the offset. */
		VmFreeCoalStrOff((VmCoalStrOff *)pObj->x.pOther);
		pObj->x.pOther = 0;
		pObj->iFlags &= ~MEMOBJ_AUX_COALSTROFF;
	}
	if( pObj->iFlags & MEMOBJ_AUX_MAGICCALL ){
		/* A __call/__callStatic carrier OWNS the heap VmMagicCall holding its receiver
		 * reference, class and original name. Freed HERE for the same reason as the two
		 * carriers below: this is the universal release site, so a routed call whose
		 * argument list threw never leaks the receiver it was holding. */
		VmFreeMagicCall((VmMagicCall *)pObj->x.pOther);
		pObj->x.pOther = 0;
		pObj->iFlags &= ~MEMOBJ_AUX_MAGICCALL;
	}
	if( pObj->iFlags & MEMOBJ_AUX_DEFPATH ){
		/* D1 commit 2: a deferred element/property lvalue carrier OWNS a heap VmDeferredPath
		 * on a NULL-typed slot. Free it HERE, before the MEMOBJ_NULL short-circuit below —
		 * this is the universal release site every pop / abort / exception-unwind path routes
		 * through, so the descriptor never leaks even when OP_CALL never consumes it. */
		VmFreeDeferredPath((VmDeferredPath *)pObj->x.pOther);
		pObj->x.pOther = 0;
		pObj->iFlags &= ~MEMOBJ_AUX_DEFPATH;
	}
	if( (pObj->iFlags & MEMOBJ_NULL) == 0 ){
		if( pObj->iFlags & MEMOBJ_HASHMAP ){
			PH7_HashmapUnref((ph7_hashmap *)pObj->x.pOther);
		}else if( pObj->iFlags & MEMOBJ_OBJ ){
			PH7_ClassInstanceUnref((ph7_class_instance *)pObj->x.pOther);
		}else if( pObj->iFlags & MEMOBJ_STREAMRES ){
			/* The last value naming a stream handle closes it, as php's does. */
			PH7_StreamValueUnref(pObj->x.pOther);
		}
		/* Release the internal buffer */
		SyBlobRelease(&pObj->sBlob);
		/* Invalidate any prior representation */
		pObj->iFlags = MEMOBJ_NULL;
	}
	return SXRET_OK;
}
/*
 * php's object-vs-scalar comparison cast: the default arm of zend_compare hands
 * the object to its class's cast_object handler with the OTHER operand's type,
 * and compares the result. Build that cast of pSelf in *pOut and answer TRUE;
 * answer FALSE when php's std handler refuses the conversion, in which case the
 * caller reports the object as greater, exactly as php does.
 *
 * The refusals are: a STRING target with no __toString(), and any null / array /
 * resource target (php's handler only knows string, bool, int and float). *pOut
 * is always initialized, so the caller can release it either way.
 *
 * The int and float targets never fail — the object becomes 1 / 1.0 — but they
 * do diagnose, and at E_NOTICE, where the `(int)`/`(float)` CASTS raise
 * E_WARNING from MemObjIntValue/MemObjRealValue. php raises the two from
 * different places with different severities, so this one is emitted here rather
 * than borrowed from the cast helpers. It names the OTHER operand's type, so
 * `$o <=> 20.0` says "float" even though 20.0 is an integral value (which in PHL
 * carries MEMOBJ_INT alongside MEMOBJ_REAL — hence testing REAL first).
 */
static int MemObjCmpCastObject(ph7_value *pSelf,ph7_value *pOther,ph7_value *pOut)
{
	ph7_class_instance *pInst = (ph7_class_instance *)pSelf->x.pOther;
	PH7_MemObjInit(pSelf->pVm,pOut);
	if( pOther->iFlags & MEMOBJ_STRING ){
		if( PH7_MemObjIsNotStringable(pSelf)
		 || (pSelf->pVm && PH7_CALLBACK_UNWOUND(pSelf->pVm->nBoundaryRc)) ){
			/* php enters no PHP function while an exception is pending
			 * (zend_call_function bails on EG(exception)), so a __toString()
			 * that already threw -- or exited -- is NOT run again: every later
			 * comparison orders this operand the way a refused cast does. A sort
			 * used to re-enter the body once per remaining pair, and where the
			 * enclosing catch had already run in place the second throw was
			 * UNCAUGHT and killed the script. */
			return FALSE;
		}
		PH7_MemObjLoad(pSelf,pOut);
		if( PH7_MemObjToString(pOut) != SXRET_OK ){
			/* __toString() threw. The throw is parked and lands at the next fetch
			 * point; until then order the operands the way a refused cast does. */
			return FALSE;
		}
		return TRUE;
	}
	if( pOther->iFlags & MEMOBJ_BOOL ){
		/* An object is always truthy, with no diagnostic (php has no __toBool). */
		PH7_MemObjInitFromBool(pSelf->pVm,pOut,1);
		return TRUE;
	}
	if( (pOther->iFlags & (MEMOBJ_INT|MEMOBJ_REAL))
	 && pInst && pInst->pClass && PH7_ClassNumberIsString(pInst->pClass) ){
		/* A class whose cast_object really answers a number: php compares against
		 * THAT, silently -- `(string)$xml->n == 5` and `$xml->n == 5` agree. */
		PH7_MemObjLoad(pSelf,pOut);
		if( PH7_MemObjToString(pOut) != SXRET_OK ){
			return FALSE;
		}
		PH7_MemObjToNumeric(pOut);
		return TRUE;
	}
	if( pOther->iFlags & (MEMOBJ_INT|MEMOBJ_REAL) ){
		int bReal = (pOther->iFlags & MEMOBJ_REAL) != 0;
		if( pInst && pInst->pClass && pSelf->pVm ){
			VmErrorFormat(pSelf->pVm,PH7_CTX_NOTICE,
				"Object of class %z could not be converted to %s",
				&pInst->pClass->sDisp,bReal ? "float" : "int");
		}
		if( bReal ){
			PH7_MemObjInitFromReal(pSelf->pVm,pOut,(ph7_real)1.0);
		}else{
			PH7_MemObjInitFromInt(pSelf->pVm,pOut,1);
		}
		return TRUE;
	}
	return FALSE;
}
/*
 * Compare two ph7_values.
 * Return 0 if the values are equals, > 0 if pObj1 is greater than pObj2
 * or < 0 if pObj2 is greater than pObj1.
 * Type comparison table taken from the PHP language reference manual.
 * Comparisons of $x with PHP functions Expression
 *              gettype() 	empty() 	is_null() 	isset() 	boolean : if($x)
 * $x = ""; 	string 	    TRUE 	FALSE 	TRUE 	FALSE
 * $x = null 	NULL 	    TRUE 	TRUE 	FALSE 	FALSE
 * var $x; 	    NULL 	TRUE 	TRUE 	FALSE 	FALSE
 * $x is undefined 	NULL 	TRUE 	TRUE 	FALSE 	FALSE
 *  $x = array(); 	array 	TRUE 	FALSE 	TRUE 	FALSE
 * $x = false; 	boolean 	TRUE 	FALSE 	TRUE 	FALSE
 * $x = true; 	boolean 	FALSE 	FALSE 	TRUE 	TRUE
 * $x = 1; 	    integer 	FALSE 	FALSE 	TRUE 	TRUE
 * $x = 42; 	integer 	FALSE 	FALSE 	TRUE 	TRUE
 * $x = 0; 	    integer 	TRUE 	FALSE 	TRUE 	FALSE
 * $x = -1; 	integer 	FALSE 	FALSE 	TRUE 	TRUE
 * $x = "1"; 	string 	FALSE 	FALSE 	TRUE 	TRUE
 * $x = "0"; 	string 	TRUE 	FALSE 	TRUE 	FALSE
 * $x = "-1"; 	string 	FALSE 	FALSE 	TRUE 	TRUE
 * $x = "php"; 	string 	FALSE 	FALSE 	TRUE 	TRUE
 * $x = "true"; string 	FALSE 	FALSE 	TRUE 	TRUE
 * $x = "false"; string 	FALSE 	FALSE 	TRUE 	TRUE
 *      Loose comparisons with ==
 * TRUE 	FALSE 	1 	0 	-1 	"1" 	"0" 	"-1" 	NULL 	array() 	"php" 	""
 * TRUE 	TRUE 	FALSE 	TRUE 	FALSE 	TRUE 	TRUE 	FALSE 	TRUE 	FALSE 	FALSE 	TRUE 	FALSE
 * FALSE 	FALSE 	TRUE 	FALSE 	TRUE 	FALSE 	FALSE 	TRUE 	FALSE 	TRUE 	TRUE 	FALSE 	TRUE
 * 1 	TRUE 	FALSE 	TRUE 	FALSE 	FALSE 	TRUE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE
 * 0 	FALSE 	TRUE 	FALSE 	TRUE 	FALSE 	FALSE 	TRUE 	FALSE 	TRUE 	FALSE 	TRUE 	TRUE
 * -1 	TRUE 	FALSE 	FALSE 	FALSE 	TRUE 	FALSE 	FALSE 	TRUE 	FALSE 	FALSE 	FALSE 	FALSE
 * "1" 	TRUE 	FALSE 	TRUE 	FALSE 	FALSE 	TRUE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE
 * "0" 	FALSE 	TRUE 	FALSE 	TRUE 	FALSE 	FALSE 	TRUE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE
 * "-1" 	TRUE 	FALSE 	FALSE 	FALSE 	TRUE 	FALSE 	FALSE 	TRUE 	FALSE 	FALSE 	FALSE 	FALSE
 * NULL 	FALSE 	TRUE 	FALSE 	TRUE 	FALSE 	FALSE 	FALSE 	FALSE 	TRUE 	TRUE 	FALSE 	TRUE
 * array() 	FALSE 	TRUE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	TRUE 	TRUE 	FALSE 	FALSE
 * "php" 	TRUE 	FALSE 	FALSE 	TRUE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	TRUE 	FALSE
 * "" 	FALSE 	TRUE 	FALSE 	TRUE 	FALSE 	FALSE 	FALSE 	FALSE 	TRUE 	FALSE 	FALSE 	TRUE
 *    Strict comparisons with ===
 * TRUE 	FALSE 	1 	0 	-1 	"1" 	"0" 	"-1" 	NULL 	array() 	"php" 	""
 * TRUE 	TRUE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE
 * FALSE 	FALSE 	TRUE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE
 * 1 	FALSE 	FALSE 	TRUE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE
 * 0 	FALSE 	FALSE 	FALSE 	TRUE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE
 * -1 	FALSE 	FALSE 	FALSE 	FALSE 	TRUE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE
 * "1" 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	TRUE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE
 * "0" 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	TRUE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE
 * "-1" 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	TRUE 	FALSE 	FALSE 	FALSE 	FALSE
 * NULL 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	TRUE 	FALSE 	FALSE 	FALSE
 * array() 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	TRUE 	FALSE 	FALSE
 * "php" 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	TRUE 	FALSE
 * "" 	    FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	FALSE 	TRUE
 */
PH7_PRIVATE sxi32 PH7_MemObjCmp(ph7_value *pObj1,ph7_value *pObj2,int bStrict,int iNest)
{
	sxi32 iComb;
	sxi32 rc;
	if( bStrict ){
		sxi32 iF1,iF2;
		/* Strict comparisons with === */
		iF1 = pObj1->iFlags&~MEMOBJ_AUX;
		iF2 = pObj2->iFlags&~MEMOBJ_AUX;
		/* MEMOBJ_INT beside MEMOBJ_REAL is not a TYPE: it is the speculative
		 * integer MemObjTryIntger leaves on a float whose value happens to be a
		 * whole number, and whether a given float carries one depends on which
		 * road it took here. A literal `1.0` is built through PH7_MemObjToReal
		 * and arrives REAL|INT; `(float)"1.0"` goes through OP_CVT_REAL, whose
		 * MemObjSetType wipes the speculation, and arrives REAL. Comparing the
		 * raw flags then made `(float)"1.0" === 1.0` FALSE while
		 * `(float)"2.5" === 2.5` was true -- the same wrong answer through
		 * in_array($x,[...],true), array_search(), an array `===` and every
		 * other door that asks this comparator for identity. php has one float
		 * type, so drop the speculation before the type test; the numeric branch
		 * below already compares as reals whenever either side is one. */
		if( iF1 & MEMOBJ_REAL ){ iF1 &= ~MEMOBJ_INT; }
		if( iF2 & MEMOBJ_REAL ){ iF2 &= ~MEMOBJ_INT; }
		if( iF1 != iF2 ){
			/* Not of the same type */
			return 1;
		}
	}
	/* Combine flag together */
	iComb = pObj1->iFlags|pObj2->iFlags;
	if( !bStrict
	 && (iComb & MEMOBJ_NULL) != 0
	 && (iComb & MEMOBJ_STRING) != 0
	 && (iComb & (MEMOBJ_BOOL|MEMOBJ_RES|MEMOBJ_HASHMAP|MEMOBJ_OBJ)) == 0 ){
		/*
		 * PHP 8 comparison table: null loosely compared with a STRING is
		 * compared as the empty string (a string comparison), not through
		 * bool coercion — so null == "0" is FALSE and null < "0" is TRUE
		 * (php 7 and the historical PH7 behavior coerced both to bool,
		 * making any non-empty non-"0"-insensitive string "equal" to null).
		 * Convert the null side to "" and let the string branch below run.
		 */
		if( pObj1->iFlags & MEMOBJ_NULL ){
			PH7_MemObjToString(pObj1);
		}else{
			PH7_MemObjToString(pObj2);
		}
		iComb = pObj1->iFlags|pObj2->iFlags;
	}
	if( (pObj1->iFlags & MEMOBJ_RES) && (pObj2->iFlags & MEMOBJ_RES) ){
		/* php compares two resources by their ID. The boolean path below would
		 * call every live resource equal to every other, since all are truthy. */
		sxu32 nId1 = PH7_VmResourceId(pObj1->pVm,pObj1->x.pOther);
		sxu32 nId2 = PH7_VmResourceId(pObj2->pVm,pObj2->x.pOther);
		return nId1 == nId2 ? 0 : (nId1 < nId2 ? -1 : 1);
	}
	if( !bStrict && ((pObj1->iFlags ^ pObj2->iFlags) & MEMOBJ_OBJ) != 0 ){
		/*
		 * An object loosely compared with a NON-object: php's zend_compare has ONE
		 * rule for this, and it is not type precedence — it casts the OBJECT to the
		 * OTHER operand's type and compares the result, answering "the object is
		 * greater" only when that cast FAILS. PHL fell through to its own branches
		 * instead, and every one of them was wrong somewhere: a Stringable object
		 * never compared as its string (`$s == "abc"` was FALSE, and
		 * sort()/in_array()/array_search()/switch inherited that), an object against
		 * an int compared as two bools (`$n < 20` was FALSE where php compares 1
		 * with 20), an ARRAY was called greater than an object, and an object
		 * equalled every open resource.
		 *
		 * `===` never arrives here: the flags differ, so the strict block above has
		 * already answered 1.
		 */
		int bObj1 = (pObj1->iFlags & MEMOBJ_OBJ) != 0;
		ph7_value *pSelf  = bObj1 ? pObj1 : pObj2;
		ph7_value *pOther = bObj1 ? pObj2 : pObj1;
		ph7_value sCast;
		{
			/* ...unless the object's class declares php's compare handler, which is
			 * asked about a scalar partner too: `Number('1.5') == '1.50'` is TRUE
			 * where the cast rule would compare two strings. A handler that does not
			 * recognize the value falls through to the cast below. */
			sxi32 iNative = 1;
			if( PH7_ClassNativeCmpValue((ph7_class_instance *)pSelf->x.pOther,pOther,
				!bObj1,&iNative) ){
				/* The hook was told which side it is on and has already flipped its
				 * ordering; the uncomparable 1 is deliberately NOT flipped, which is
				 * what leaves every relational spelling false from both directions. */
				return iNative;
			}
		}
		if( MemObjCmpCastObject(pSelf,pOther,&sCast) ){
			/* sCast is a scalar, so the recursion cannot come back through here. */
			rc = bObj1 ? PH7_MemObjCmp(&sCast,pOther,bStrict,iNest)
			           : PH7_MemObjCmp(pOther,&sCast,bStrict,iNest);
			PH7_MemObjRelease(&sCast);
			return rc;
		}
		PH7_MemObjRelease(&sCast);
		/* Cast refused (null, array, resource, or no __toString): object is greater. */
		return bObj1 ? 1 : -1;
	}
	if( iComb & (MEMOBJ_NULL|MEMOBJ_BOOL) ){
		/* Convert to boolean: Keep in mind FALSE < TRUE. php decides null and bool
		 * this way and nothing else -- a RESOURCE used to be decided here too,
		 * which made every open one equal to every other truthy value. */
		if( (pObj1->iFlags & MEMOBJ_BOOL) == 0 ){
			MemObjToBoolQuiet(pObj1);   /* php's comparison says nothing about a NaN */
		}
		if( (pObj2->iFlags & MEMOBJ_BOOL) == 0 ){
			MemObjToBoolQuiet(pObj2);
		}
		return (sxi32)((pObj1->x.iVal != 0) - (pObj2->x.iVal != 0));
	}else if ( iComb & MEMOBJ_HASHMAP ){
		/* Hashmap aka 'array' comparison */
		if( (pObj1->iFlags & MEMOBJ_HASHMAP) == 0 ){
			/* Array is always greater */
			return -1;
		}
		if( (pObj2->iFlags & MEMOBJ_HASHMAP) == 0 ){
			/* Array is always greater */
			return 1;
		}
		/* Perform the comparison */
		rc = PH7_HashmapCmp((ph7_hashmap *)pObj1->x.pOther,(ph7_hashmap *)pObj2->x.pOther,bStrict,iNest+1);
		return rc;
	}else if(iComb & MEMOBJ_OBJ ){
		/* Object comparison. Only a pair of objects can get here: a strict compare
		 * of mixed types answered 1 at the top, and a loose one went through the
		 * cast rule above — but keep the guards, so no future flag combination can
		 * hand PH7_ClassInstanceCmp something that is not an instance. */
		if( (pObj1->iFlags & MEMOBJ_OBJ) == 0 ){
			/* Object is always greater */
			return -1;
		}
		if( (pObj2->iFlags & MEMOBJ_OBJ) == 0 ){
			/* Object is always greater */
			return 1;
		}
		/* Perform the comparison */
		rc = PH7_ClassInstanceCmp((ph7_class_instance *)pObj1->x.pOther,(ph7_class_instance *)pObj2->x.pOther,bStrict,iNest);
		return rc;
	}else if( !VmIsUnorderedCmp(pObj1,pObj2) && (iComb & MEMOBJ_RES) ){
		/* php compares a resource with a NON-resource as its ID -- the number
		 * `(int)$fp` answers -- and the other side takes php's LEGACY
		 * scalar-to-number conversion, not php 8's saner string rule, because
		 * this comparison never reaches that rule: `$fp == "5abc"` is TRUE for
		 * resource #5 and `$fp > "x"` compares 5 with 0. PHL compared the pair as
		 * BOOLEANS, so an open resource equalled every non-empty string, every
		 * non-zero number and every other open resource, was GREATER than the
		 * empty array, and `max($fp, 10)` answered the resource.
		 *
		 * The two-resource case is decided above (by ID), null and bool before
		 * that (php's bool comparison), an array above this (an array is
		 * greater), an object by the cast rule, and a NaN by the unordered one --
		 * exactly php's order. */
		int bRes1 = (pObj1->iFlags & MEMOBJ_RES) != 0;
		ph7_value *pRes = bRes1 ? pObj1 : pObj2;
		ph7_value *pOther = bRes1 ? pObj2 : pObj1;
		sxi64 iId = (sxi64)PH7_VmResourceId(pRes->pVm,pRes->x.pOther);
		PH7_MemObjToNumeric(pOther);
		if( pOther->iFlags & MEMOBJ_REAL ){
			ph7_real rId = (ph7_real)iId;
			rc = rId > pOther->rVal ? 1 : (rId < pOther->rVal ? -1 : 0);
		}else{
			rc = iId > pOther->x.iVal ? 1 : (iId < pOther->x.iVal ? -1 : 0);
		}
		return bRes1 ? rc : -rc;
	}else if( VmIsUnorderedCmp(pObj1,pObj2) ){
		/* A NaN against a number or a string: php answers 1 in BOTH directions
		 * (`NAN <=> 1` and `1 <=> NAN` are both 1), which is what leaves every
		 * relational operator false at once. The rule lives HERE, not only in the
		 * operator arms, because everything else that orders values goes through
		 * this comparator with no arm of its own: `in_array(NAN, ["NAN"])` was TRUE
		 * (php: false), `array_search` found it, and a `switch` matched it -- all
		 * because the string branch below rendered the NaN as the bytes "NAN" and
		 * compared those. The precedence php gives null, bool, array and object is
		 * already spent above: VmIsUnorderedCmp screens those flags out, so
		 * `NAN == true` stays the bool comparison it is there. */
		return 1;
	}else if ( iComb & MEMOBJ_STRING ){
		SyString s1,s2;
		if( !bStrict ){
			/*
			 * PHP 8 "saner string to number comparisons" (RFC): a numeric
			 * comparison is performed only when BOTH operands are numbers or
			 * numeric strings. A number compared with a NON-numeric string is
			 * compared as strings, with the number cast to its string form —
			 * so 0 == "abc" is false, "abc" < 10 is false, and max("abc",10)
			 * is "abc". (PHP 7 cast the non-numeric string to 0 and compared
			 * numerically; comparing when EITHER side was numeric is what this
			 * replaces.) Two non-numeric strings, or one numeric and one
			 * non-numeric string, still fall through to the string comparison
			 * below, unchanged.
			 */
			if( PH7_MemObjIsNumeric(pObj1) && PH7_MemObjIsNumeric(pObj2) ){
				/*
				 * Two INTEGER-shaped numeric STRINGS past the int64 range are not
				 * compared through their doubles, because the conversion threw away
				 * the digits that tell them apart. php has two rules for them, both
				 * only for a string against a string (a string against an int VALUE
				 * really does compare as doubles, so
				 * `"9223372036854775808" == PHP_INT_MAX` is true):
				 *
				 *  - Same side, same double: compare the BYTES. So
				 *    "9223372036854775808" == "9223372036854775809" is FALSE, and it
				 *    is the RAW bytes -- sign, leading zeros and whitespace included
				 *    -- so "9223372036854775808" != "09223372036854775808" too. Two
				 *    digit runs that both overflow to infinity land here as well.
				 *  - One side past the range, the other an integer-shaped string that
				 *    FITS: the overflowing side simply IS the greater (or lesser)
				 *    one, no conversion involved -- which is why
				 *    "9223372036854775808" > "9223372036854775807" even though both
				 *    reach the same double.
				 *
				 * Everything else stays numeric: opposite sides, unequal doubles, a
				 * float-SHAPED operand, or anything that is not a string.
				 */
				int bBytes = 0;
				{
					ph7_real r1 = 0, r2 = 0;
					int iOf1 = 0, iOf2 = 0;
					int bInt1 = MemObjStringIntShape(pObj1,&iOf1,&r1);
					int bInt2 = MemObjStringIntShape(pObj2,&iOf2,&r2);
					if( iOf1 != 0 && iOf1 == iOf2 && r1 == r2 ){
						bBytes = 1;
					}else if( iOf1 != 0 && bInt2 && iOf2 == 0 ){
						return iOf1;
					}else if( iOf2 != 0 && bInt1 && iOf1 == 0 ){
						return -iOf2;
					}
				}
				if( !bBytes ){
					/* Perform a numeric comparison */
					goto Numeric;
				}
			}
		}
		/* Perform a strict string comparison.*/
		if( (pObj1->iFlags&MEMOBJ_STRING) == 0 ){
			PH7_MemObjToString(pObj1);
		}
		if( (pObj2->iFlags&MEMOBJ_STRING) == 0 ){
			PH7_MemObjToString(pObj2);
		}
		SyStringInitFromBuf(&s1,SyBlobData(&pObj1->sBlob),SyBlobLength(&pObj1->sBlob));
		SyStringInitFromBuf(&s2,SyBlobData(&pObj2->sBlob),SyBlobLength(&pObj2->sBlob));
		/*
		 * Strings are compared using memcmp(). If one value is an exact prefix of the
		 * other, then the shorter value is less than the longer value.
		 */
		rc = SyMemcmp((const void *)s1.zString,(const void *)s2.zString,SXMIN(s1.nByte,s2.nByte));
		if( rc == 0 ){
			if( s1.nByte != s2.nByte ){
				rc = s1.nByte < s2.nByte ? -1 : 1;
			}
		}
		return rc;
	}else if( iComb & (MEMOBJ_INT|MEMOBJ_REAL) ){
Numeric:
		/* Perform a numeric comparison if one of the operand is numeric(integer or real) */
		if( (pObj1->iFlags & (MEMOBJ_INT|MEMOBJ_REAL)) == 0 ){
			PH7_MemObjToNumeric(pObj1);
		}
		if( (pObj2->iFlags & (MEMOBJ_INT|MEMOBJ_REAL)) == 0 ){
			PH7_MemObjToNumeric(pObj2);
		}
		if( (pObj1->iFlags & pObj2->iFlags & MEMOBJ_INT) == 0) {
			/*
			 * Symisc eXtension to the PHP language:
			 *  Floating point comparison is introduced and works as expected.
			 */
			ph7_real r1,r2;
			/* Compare as reals */
			if( (pObj1->iFlags & MEMOBJ_REAL) == 0 ){
				PH7_MemObjToReal(pObj1);
			}
			r1 = pObj1->rVal;
			if( (pObj2->iFlags & MEMOBJ_REAL) == 0 ){
				PH7_MemObjToReal(pObj2);
			}
			r2 = pObj2->rVal;
			if( PH7_IS_NAN(r1) || PH7_IS_NAN(r2) ){
				/*
				 * php's answer for an unordered pair, from either side: 1. The
				 * branch above catches every NaN that arrives AS a float; this one
				 * is for a NaN that only appears once both operands have been
				 * converted, and it must agree with it -- an antisymmetric answer
				 * here (the old `NaN equals NaN, and is greater than everything
				 * else`) is what made `NAN === NAN` true and `1.5 > NAN` disagree
				 * with `NAN < 1.5`.
				 */
				return 1;
			}
			if( r1 > r2 ){
				return 1;
			}else if( r1 < r2 ){
				return -1;
			}
			return 0;
		}else{
			/* Integer comparison */
			if( pObj1->x.iVal > pObj2->x.iVal ){
				return 1;
			}else if( pObj1->x.iVal < pObj2->x.iVal ){
				return -1;
			}
			return 0;
		}
	}
	/* NOT REACHED */
	return 0;
}
/*
 * Perform an addition operation of two ph7_values.
 * The reason this function is implemented here rather than 'vm.c'
 * is that the '+' operator is overloaded.
 * That is,the '+' operator is used for arithmetic operation and also
 * used for operation on arrays [i.e: union]. When used with an array
 * The + operator returns the right-hand array appended to the left-hand array.
 * For keys that exist in both arrays, the elements from the left-hand array
 * will be used, and the matching elements from the right-hand array will
 * be ignored.
 * This function take care of handling all the scenarios.
 */
PH7_PRIVATE sxi32 PH7_MemObjAdd(ph7_value *pObj1,ph7_value *pObj2,int bAddStore)
{
	if( ((pObj1->iFlags|pObj2->iFlags) & MEMOBJ_HASHMAP) == 0 ){
			/* Arithemtic operation */
			PH7_MemObjToNumeric(pObj1);
			PH7_MemObjToNumeric(pObj2);
			if( (pObj1->iFlags|pObj2->iFlags) & MEMOBJ_REAL ){
				/* Floating point arithmetic */
				ph7_real a,b;
				if( (pObj1->iFlags & MEMOBJ_REAL) == 0 ){
					PH7_MemObjToReal(pObj1);
				}
				if( (pObj2->iFlags & MEMOBJ_REAL) == 0 ){
					PH7_MemObjToReal(pObj2);
				}
				a = pObj1->rVal;
				b = pObj2->rVal;
				pObj1->rVal = a+b;
				MemObjSetType(pObj1,MEMOBJ_REAL);
				/* Try to get an integer representation also */
				MemObjTryIntger(&(*pObj1));
			}else{
				/* Integer arithmetic; PHP promotes an overflowing sum to float.
				 * The integer-only build (PH7_OMIT_FLOATING_POINT) has no float
				 * type, so it wraps like OP_POW's OMIT path. */
				sxi64 a,b,r;
				a = pObj1->x.iVal;
				b = pObj2->x.iVal;
				if( PH7_ADD_OVERFLOW64(a,b,&r) ){
#ifndef PH7_OMIT_FLOATING_POINT
					pObj1->rVal = (ph7_real)a + (ph7_real)b;
					MemObjSetType(pObj1,MEMOBJ_REAL);
#else
					pObj1->x.iVal = r;
					MemObjSetType(pObj1,MEMOBJ_INT);
#endif
				}else{
					pObj1->x.iVal = r;
					MemObjSetType(pObj1,MEMOBJ_INT);
				}
			}
	}else{
		if( (pObj1->iFlags|pObj2->iFlags) & MEMOBJ_HASHMAP ){
			ph7_hashmap *pMap;
			sxi32 rc;
			if( bAddStore ){
				/* Do not duplicate the hashmap,use the left one since its an add&store operation.
				 */
				if( (pObj1->iFlags & MEMOBJ_HASHMAP) == 0 ){
					/* Force a hashmap cast */
					rc = PH7_MemObjToHashmap(pObj1);
					if( rc != SXRET_OK ){
						PH7_VmThrowError(pObj1->pVm,0,PH7_CTX_ERR,"PH7 is running out of memory while creating array");
						return rc;
					}
				}
				/* COW separate before in-place mutation */
				pMap = PH7_HashmapCowSeparate(pObj1->pVm,pObj1);
			}else{
				/* Create a new hashmap */
				pMap = PH7_NewHashmap(pObj1->pVm,0,0);
				if( pMap == 0){
					PH7_VmThrowError(pObj1->pVm,0,PH7_CTX_ERR,"PH7 is running out of memory while creating array");
					return SXERR_MEM;
				}
			}
			if( !bAddStore ){
				if(pObj1->iFlags & MEMOBJ_HASHMAP ){
					/* Perform a hashmap duplication */
					PH7_HashmapDup((ph7_hashmap *)pObj1->x.pOther,pMap);
				}else{
					if((pObj1->iFlags & MEMOBJ_NULL) == 0 ){
						/* Simple insertion */
						PH7_HashmapInsert(pMap,0,pObj1);
					}
				}
			}
			/* Perform the union */
			if(pObj2->iFlags & MEMOBJ_HASHMAP ){
				PH7_HashmapUnion(pMap,(ph7_hashmap *)pObj2->x.pOther);
			}else{
				if((pObj2->iFlags & MEMOBJ_NULL) == 0 ){
					/* Simple insertion */
					PH7_HashmapInsert(pMap,0,pObj2);
				}
			}
			/* Reflect the change */
			if( pObj1->iFlags & MEMOBJ_STRING ){
				SyBlobRelease(&pObj1->sBlob);
			}
			if( !bAddStore && (pObj1->iFlags & MEMOBJ_HASHMAP) && pObj1->x.pOther != (void *)pMap ){
				/* The left operand's array was COPIED into the result: let go of the
				 * reference this value held on it. Overwriting the pointer kept it,
				 * so every `$a + $b` leaked its left array -- a temporary was never
				 * freed, and a variable's array outlived the variable. */
				PH7_HashmapUnref((ph7_hashmap *)pObj1->x.pOther);
			}
			pObj1->x.pOther = pMap;
			MemObjSetType(pObj1,MEMOBJ_HASHMAP);
		}
	}
	return SXRET_OK;
}
/*
 * Return a printable representation of the type of a given
 * ph7_value.
 */
PH7_PRIVATE const char * PH7_MemObjTypeDump(ph7_value *pVal)
{
	const char *zType = "";
	if( pVal->iFlags & MEMOBJ_NULL ){
		zType = "null";
	}else if( pVal->iFlags & MEMOBJ_REAL ){
		/* REAL is authoritative over a cached MEMOBJ_INT: an integer-valued
		 * real (e.g. 1.0) is reported as "double", matching PHP's gettype(). */
		zType = "double";
	}else if( pVal->iFlags & MEMOBJ_INT ){
		zType = "int";
	}else if( pVal->iFlags & MEMOBJ_STRING ){
		zType = "string";
	}else if( pVal->iFlags & MEMOBJ_BOOL ){
		zType = "bool";
	}else if( pVal->iFlags & MEMOBJ_HASHMAP ){
		zType = "array";
	}else if( pVal->iFlags & MEMOBJ_OBJ ){
		zType = "object";
	}else if( pVal->iFlags & MEMOBJ_RES ){
		zType = "resource";
	}
	return zType;
}
/*
 * Dump a ph7_value [i.e: get a printable representation of it's type and contents.].
 * Store the dump in the given blob.
 */
/*
 * php's var_dump float shape (serialize_precision = -1): the SHORTEST decimal
 * string that round-trips to the same double — 0.1+0.2 dumps every digit
 * (0.30000000000000004), 1.0 dumps "1" — pushed through the same
 * exponent/fraction normalization as echo (PH7_PhpFloatShape: uppercase E,
 * "1.0E+100"). Distinct from echo/casts, which use EG(precision)=14.
 */
static void MemObjDumpRealValue(ph7_vm *pVm,SyBlob *pOut,ph7_real rVal)
{
#ifndef PH7_OMIT_FLOATING_POINT
	/* var_dump renders floats at serialize_precision = -1 — the SHORTEST decimal
	 * that round-trips, formatted by php's gcvt(ndigit=17) fixed-vs-exponential
	 * rule (exponential only when the leading-digit exponent e >= 17 or e <= -5,
	 * so 1500.0 -> "1500", 1e20 -> "1.0E+20"). That is exactly the shape serialize/
	 * var_export/json already emit, so share their helper. The old code searched
	 * "%.*G" from precision 1 upward, but %G's own exponential threshold moves with
	 * the precision, so a low-precision round-trip (1500.0 at %.2G) came back as
	 * "1.5E+3" — a rendering-only wrong answer this delegation removes. */
	PH7_AppendSerialReal(pVm,pOut,rVal,0);
#else
	SXUNUSED(pVm);
	if( PH7_IS_NAN(rVal) ){
		SyBlobAppend(&(*pOut),"NAN",3);
	}else if( PH7_IS_INF(rVal) ){
		SyBlobAppend(&(*pOut),rVal < 0.0 ? "-INF" : "INF",rVal < 0.0 ? 4 : 3);
	}else{
		SyBlobFormat(&(*pOut),"%.15g",rVal);
	}
#endif
}
/*
 * Emit a value's print_r INLINE representation (php: the echo conversion,
 * except true -> "1" and false/null -> ""). Containers never come through
 * here — the entry renderers recurse into the container dumpers instead.
 */
PH7_PRIVATE void PH7_MemObjPrintRInline(SyBlob *pOut,ph7_value *pObj)
{
	/* print_r RENDERS through the string coercion -- unlike var_dump and
	 * var_export, which describe the value instead -- so php's NaN warning
	 * belongs here too, once per value it prints. */
	if( (pObj->iFlags & (MEMOBJ_REAL|MEMOBJ_STRING)) == MEMOBJ_REAL
	 && pObj->pVm && PH7_IS_NAN(pObj->rVal) ){
		VmErrorFormat(pObj->pVm,PH7_CTX_WARNING,
			"unexpected NAN value was coerced to string");
	}
	if( pObj->iFlags & MEMOBJ_NULL ){
		return;
	}
	if( pObj->iFlags & MEMOBJ_BOOL ){
		if( pObj->x.iVal != 0 ){
			SyBlobAppend(&(*pOut),"1",sizeof(char));
		}
		return;
	}
	if( pObj->iFlags & MEMOBJ_STRING ){
		/* Strings already hold their bytes (MemObjStringValue only CONVERTS
		 * non-strings into the output) */
		if( SyBlobLength(&pObj->sBlob) > 0 ){
			SyBlobAppend(&(*pOut),SyBlobData(&pObj->sBlob),SyBlobLength(&pObj->sBlob));
		}
		return;
	}
	MemObjStringValue(&(*pOut),&(*pObj),FALSE);
}
/*
 * php's GC_PROTECT_RECURSION, read: TRUE when this value is a container the dump
 * currently walking is already INSIDE. php carries one protection bit per
 * array/object and every dumper -- var_dump, print_r, var_export -- consults the
 * same one; PHL carries HASHMAP_DUMPING and VM_INSTANCE_DUMPING for that, so this
 * is the single place that reads them.
 *
 * It is an ANCESTOR test, not a "seen before" test: an object reached twice down
 * two sibling branches renders in full both times, and only a container that
 * contains itself is replaced by the marker.
 */
PH7_PRIVATE int PH7_MemObjDumpIsRecursive(ph7_value *pObj)
{
	if( pObj->iFlags & MEMOBJ_HASHMAP ){
		return (((ph7_hashmap *)pObj->x.pOther)->iFlags & HASHMAP_DUMPING) != 0;
	}
	if( (pObj->iFlags & (MEMOBJ_OBJ|MEMOBJ_NULL)) == MEMOBJ_OBJ ){
		return (((ph7_class_instance *)pObj->x.pOther)->iFlags & VM_INSTANCE_DUMPING) != 0;
	}
	return 0;
}
PH7_PRIVATE sxi32 PH7_MemObjDump(
	SyBlob *pOut,      /* Store the dump here */
	ph7_value *pObj,   /* Dump this */
	int ShowType,      /* TRUE for var_dump; FALSE for print_r */
	int nTab,          /* Indent in SPACES: var_dump = this value's own line;
	                    * print_r = the container's parenthesis column */
	int nDepth,        /* Nesting level */
	int isRef          /* TRUE if referenced entry (var_dump prints '&') */
	)
{
	sxi32 rc = SXRET_OK;
	int i;
	if( !ShowType ){
		/* ---- print_r ---- php prints scalars inline with NO newline; only
		 * containers render the Array/Object block (which the container
		 * dumpers terminate with ")\n"). References carry no marker. */
		if( pObj->iFlags & MEMOBJ_HASHMAP ){
			return PH7_HashmapDump(&(*pOut),(ph7_hashmap *)pObj->x.pOther,FALSE,nTab,nDepth+1);
		}
		if( (pObj->iFlags & (MEMOBJ_OBJ|MEMOBJ_NULL)) == MEMOBJ_OBJ ){
			return PH7_ClassInstanceDump(&(*pOut),(ph7_class_instance *)pObj->x.pOther,FALSE,nTab,nDepth+1);
		}
		PH7_MemObjPrintRInline(&(*pOut),pObj);
		return SXRET_OK;
	}
	/* ---- var_dump ---- every value renders on its own line at nTab spaces,
	 * php's exact shapes: bool(true), NULL, int(n), float(shortest),
	 * string(N) "s", array(N) { … }, object(C)#id (n) { … }, &-references. */
	for( i = 0 ; i < nTab ; i++ ){
		SyBlobAppend(&(*pOut)," ",sizeof(char));
	}
	if( PH7_MemObjDumpIsRecursive(pObj) ){
		/* php replaces the WHOLE value -- header, body and the '&' a referenced
		 * entry would otherwise carry -- with the marker, and never descends. This
		 * is also why PH7_HashmapDump/PH7_ClassInstanceDump never see a marked
		 * container in var_dump mode: they are reached only from here. */
		SyBlobAppend(&(*pOut),"*RECURSION*\n",sizeof("*RECURSION*\n")-1);
		return SXRET_OK;
	}
	if( isRef ){
		SyBlobAppend(&(*pOut),"&",sizeof(char));
	}
	if( (pObj->iFlags & (MEMOBJ_OBJ|MEMOBJ_NULL)) == MEMOBJ_OBJ ){
		ph7_class_instance *pInst = (ph7_class_instance *)pObj->x.pOther;
		if( pInst->pClass->iFlags & PH7_CLASS_ENUM ){
			/* php 8.1: var_dump of an enum case prints `enum(S::A)` — no body */
			ph7_value *pName = PH7_EnumCaseNameValue(pInst);
			SyBlobFormat(&(*pOut),"enum(%z::",&pInst->pClass->sDisp);
			if( pName && SyBlobLength(&pName->sBlob) > 0 ){
				SyBlobAppend(&(*pOut),SyBlobData(&pName->sBlob),SyBlobLength(&pName->sBlob));
			}
			SyBlobAppend(&(*pOut),")\n",sizeof(")\n")-1);
			return SXRET_OK;
		}
		rc = PH7_ClassInstanceDump(&(*pOut),pInst,TRUE,nTab,nDepth+1);
		SyBlobAppend(&(*pOut),"\n",sizeof(char));
		return rc;
	}
	if( pObj->iFlags & MEMOBJ_NULL ){
		SyBlobAppend(&(*pOut),"NULL\n",sizeof("NULL\n")-1);
		return SXRET_OK;
	}
	if( pObj->iFlags & MEMOBJ_HASHMAP ){
		rc = PH7_HashmapDump(&(*pOut),(ph7_hashmap *)pObj->x.pOther,TRUE,nTab,nDepth+1);
		SyBlobAppend(&(*pOut),"\n",sizeof(char));
		return rc;
	}
	if( pObj->iFlags & MEMOBJ_BOOL ){
		if( pObj->x.iVal != 0 ){
			SyBlobAppend(&(*pOut),"bool(true)\n",sizeof("bool(true)\n")-1);
		}else{
			SyBlobAppend(&(*pOut),"bool(false)\n",sizeof("bool(false)\n")-1);
		}
		return SXRET_OK;
	}
	if( pObj->iFlags & MEMOBJ_REAL ){
		/* Checked BEFORE the int flag: an integer-valued real carries a cached
		 * MEMOBJ_INT view too, and php dumps it as float(1). */
		SyBlobAppend(&(*pOut),"float(",sizeof("float(")-1);
		MemObjDumpRealValue(pObj->pVm,&(*pOut),pObj->rVal);
		SyBlobAppend(&(*pOut),")\n",sizeof(")\n")-1);
		return SXRET_OK;
	}
	if( pObj->iFlags & MEMOBJ_INT ){
		SyBlobFormat(&(*pOut),"int(%qd)",pObj->x.iVal);
		SyBlobAppend(&(*pOut),"\n",sizeof(char));
		return SXRET_OK;
	}
	if( pObj->iFlags & MEMOBJ_STRING ){
		SyBlobFormat(&(*pOut),"string(%u) \"",SyBlobLength(&pObj->sBlob));
		if( SyBlobLength(&pObj->sBlob) > 0 ){
			SyBlobAppend(&(*pOut),SyBlobData(&pObj->sBlob),SyBlobLength(&pObj->sBlob));
		}
		SyBlobAppend(&(*pOut),"\"\n",sizeof("\"\n")-1);
		return SXRET_OK;
	}
	if( pObj->iFlags & MEMOBJ_RES ){
		/* php: `resource(N) of type (stream)`, and `(Unknown)` once closed —
		 * which is exactly what PH7_VfsResourceType() already reports. The old
		 * shape printed the heap pointer through the string cast instead. */
		SyBlobFormat(&(*pOut),"resource(%u) of type (%s)\n",
			PH7_VmResourceId(pObj->pVm,pObj->x.pOther),
			PH7_VfsResourceType(pObj->x.pOther));
		return SXRET_OK;
	}
	/* Anything else: the legacy `type(value)` shape. */
	{
		const char *zType = PH7_MemObjTypeDump(pObj);
		SyBlobAppend(&(*pOut),zType,SyStrlen(zType));
		SyBlobAppend(&(*pOut),"(",sizeof(char));
		MemObjStringValue(&(*pOut),&(*pObj),FALSE);
		SyBlobAppend(&(*pOut),")\n",sizeof(")\n")-1);
	}
	return rc;
}
