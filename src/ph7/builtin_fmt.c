/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
#include <stdio.h>   /* snprintf (printf-family float conversions — correctly
                      * rounded shortest-representation output) */
/*
 * Section:
 *    printf-style format engine and the sprintf/printf function family.
 * Status:
 *    Stable.
 */
#ifndef PH7_DISABLE_DISK_IO
#define PH7_NEED_FMT_AND_INI 1
#endif
#ifdef PH7_NEED_FMT_AND_INI
#define PH7_FMT_BUFSIZ 1024 /* Conversion buffer size */
/*
** Conversion types fall into various categories as defined by the
** following enumeration.
*/
#define PH7_FMT_RADIX       1 /* Integer types.%d, %x, %o, and so forth */
#define PH7_FMT_FLOAT       2 /* Floating point.%f */
#define PH7_FMT_EXP         3 /* Exponentional notation.%e and %E */
#define PH7_FMT_GENERIC     4 /* Floating or exponential, depending on exponent.%g */
#define PH7_FMT_SIZE        5 /* Total number of characters processed so far.%n */
#define PH7_FMT_STRING      6 /* Strings.%s */
#define PH7_FMT_PERCENT     7 /* Percent symbol.%% */
#define PH7_FMT_CHARX       8 /* Characters.%c */
#define PH7_FMT_ERROR       9 /* Used to indicate no such conversion type */

/*
** Allowed values for ph7_fmt_info.flags
*/
#define PH7_FMT_FLAG_SIGNED	  0x01
#define PH7_FMT_FLAG_UNSIGNED 0x02
/*
** Each builtin conversion character (ex: the 'd' in "%d") is described
** by an instance of the following structure
*/
typedef struct ph7_fmt_info ph7_fmt_info;
struct ph7_fmt_info
{
  char fmttype;  /* The format field code letter [i.e: 'd','s','x'] */
  sxu8 base;     /* The base for radix conversion */
  int flags;    /* One or more of PH7_FMT_FLAG_ constants below */
  sxu8 type;     /* Conversion paradigm */
  char *charset; /* The character set for conversion */
  char *prefix;  /* Prefix on non-zero values in alt format */
};
/* PH7_PhpFloatShape (php's float-shape post-processing) lives in memobj.c —
 * the default float->string cast needs it even when this whole formatting
 * region is compiled out by PH7_DISABLE_DISK_IO. */
/*
 * The following table is searched linearly, so it is good to put the most frequently
 * used conversion types first.
 */
static const ph7_fmt_info aFmt[] = {
  {  'd', 10, PH7_FMT_FLAG_SIGNED, PH7_FMT_RADIX, "0123456789",0    },
  {  's',  0, 0, PH7_FMT_STRING,     0,                  0    },
  {  'c',  0, 0, PH7_FMT_CHARX,      0,                  0    },
  {  'x', 16, 0, PH7_FMT_RADIX,      "0123456789abcdef", "x0" },
  {  'X', 16, 0, PH7_FMT_RADIX,      "0123456789ABCDEF", "X0" },
  {  'b',  2, 0, PH7_FMT_RADIX,      "01",                "b0"},
  {  'o',  8, 0, PH7_FMT_RADIX,      "01234567",         "0"  },
  {  'u', 10, 0, PH7_FMT_RADIX,      "0123456789",       0    },
  {  'f',  0, PH7_FMT_FLAG_SIGNED, PH7_FMT_FLOAT,        0,    0    },
  {  'F',  0, PH7_FMT_FLAG_SIGNED, PH7_FMT_FLOAT,        0,    0    },
  {  'e',  0, PH7_FMT_FLAG_SIGNED, PH7_FMT_EXP,        "e",    0    },
  {  'E',  0, PH7_FMT_FLAG_SIGNED, PH7_FMT_EXP,        "E",    0    },
  {  'g',  0, PH7_FMT_FLAG_SIGNED, PH7_FMT_GENERIC,    "e",    0    },
  {  'G',  0, PH7_FMT_FLAG_SIGNED, PH7_FMT_GENERIC,    "E",    0    },
  /* php's 'h'/'H' are the locale-independent twins of 'g'/'G'; PHL always
   * formats in the C locale, so they behave identically. */
  {  'h',  0, PH7_FMT_FLAG_SIGNED, PH7_FMT_GENERIC,    "e",    0    },
  {  'H',  0, PH7_FMT_FLAG_SIGNED, PH7_FMT_GENERIC,    "E",    0    },
  {  '%',  0, 0, PH7_FMT_PERCENT,    0,                  0    }
};
/*
 * Read a run of decimal digits, saturating at PH7_FMT_NUM_CAP rather than
 * wrapping: `%99999999999999999999d` must be REPORTED, and a signed overflow on
 * the way to reporting it is undefined behaviour (it used to make the width come
 * out negative, or a positional index come out as an ordinary sequential one).
 */
#define PH7_FMT_NUM_CAP 2147483647
static int FormatScanNumber(const char **pzIn,const char *zEnd)
{
	const char *zIn = *pzIn;
	int v = 0;
	while( zIn < zEnd && zIn[0]>='0' && zIn[0]<='9' ){
		int d = zIn[0]-'0';
		/* Tested BEFORE the multiply: a signed overflow is undefined, so a guard
		 * that inspects the wrapped result is one an optimiser may delete — and
		 * did, which is how `%2147483648d` slipped past the range check below. */
		if( v > (PH7_FMT_NUM_CAP - d)/10 ){
			v = PH7_FMT_NUM_CAP;
		}else{
			v = v*10 + d;
		}
		zIn++;
	}
	*pzIn = zIn;
	return v;
}
/* The bound each message quotes is PH7_FMT_NUM_CAP above; php spells it out, so
 * these do too (its two shapes differ: the positional one names the open
 * interval, the other two the closed one). */
#define PH7_FMT_BAD_ARGNUM \
	"Argument number specifier must be greater than zero and less than 2147483647"
#define PH7_FMT_BAD_WIDTH     "Width must be between 0 and 2147483647"
#define PH7_FMT_BAD_PRECISION "Precision must be between 0 and 2147483647"
#define PH7_FMT_BAD_PAD       "Missing padding character"
/*
 * The argument a '*' width or precision names, php's php_sprintf_get_argnum:
 * `*N$` is argument N (answered as its apArg index, the format's own slot
 * counted when vf is FALSE), a bare '*' the next one (-1). -2 is php's
 * argnum refusal, PH7_FMT_BAD_ARGNUM.
 */
static int FormatStarArg(const char **pzIn,const char *zEnd,int vf)
{
	const char *z = *pzIn;
	int v;
	while( z < zEnd && z[0]>='0' && z[0]<='9' ){
		z++;
	}
	if( z >= zEnd || z[0] != '$' ){
		return -1;
	}
	v = FormatScanNumber(pzIn,zEnd);
	if( v < 1 || v >= PH7_FMT_NUM_CAP ){
		return -2;
	}
	(*pzIn)++; /* the '$' */
	return vf ? v - 1 : v;
}
/*
 * PHP 8: a printf-family `$format` argument is a `string` parameter — scalars
 * (int/float/bool) and null coerce to a string, but an array/object/resource
 * raises a catchable TypeError. iArg is the 1-based argument position ($format
 * is #1 for sprintf/printf/vprintf/vsprintf, #2 for fprintf/vfprintf). Returns
 * PH7_OK when the value is string-coercible (the caller then uses
 * ph7_value_to_string, which renders scalars/null verbatim).
 */
/*
 * php 8: a stream parameter that is not a resource is a TypeError, not a warning
 * with a 0 return -- the caller never learned its write went nowhere.
 */
PH7_PRIVATE sxi32 PH7_CheckStreamArg(ph7_context *pCtx,ph7_value *pArg,int iArg,const char *zName)
{
	if( !ph7_value_is_resource(pArg) ){
		char zBuf[64];
		return PH7_VmThrowException(pCtx,"TypeError",
			"%s(): Argument #%d ($%s) must be of type resource, %s given",
			ph7_function_name(pCtx),iArg,zName,VmValueGivenName(pArg,zBuf,sizeof(zBuf)));
	}
	return PH7_OK;
}
PH7_PRIVATE sxi32 PH7_FormatCheckFormatArg(ph7_context *pCtx,ph7_value *pArg,int iArg)
{
	if( ph7_value_is_array(pArg) || ph7_value_is_resource(pArg)
	 || PH7_ArgIsUnstringableObject(pArg) ){
		char zBuf[64];
		return PH7_VmThrowException(pCtx,"TypeError",
			"%s(): Argument #%d ($format) must be of type string, %s given",
			ph7_function_name(pCtx),iArg,VmValueGivenName(pArg,zBuf,sizeof(zBuf)));
	}
	return PH7_OK;
}
/*
 * php's printf family raises nothing in the middle of a format: an exception a
 * conversion throws (a __toString(), the Error for an object with none, a user error
 * handler's throw on "Array to string conversion") is left PENDING while the format
 * runs to its end, and every object converted after it is "" without its
 * __toString() being called. The format therefore runs behind a throw fence, which
 * parks the first such exception instead of running a catch in place ahead of the
 * format's tail (see ph7_vm::nThrowFence).
 */
typedef struct FmtFence FmtFence;
struct FmtFence
{
	sxu32 nFenceIn;             /* The fence in force before this format's */
	ph7_class_instance *pExcIn; /* ...and the exception it had parked */
	sxi32 nBrcIn;               /* The boundary status before the format */
	int bOpen;
};
static void FmtFenceOpen(ph7_vm *pVm,FmtFence *pFence)
{
	pFence->nFenceIn = pVm->nThrowFence;
	pFence->pExcIn = pVm->pFencedExc;
	pFence->nBrcIn = pVm->nBoundaryRc;
	pFence->bOpen = TRUE;
	pVm->pFencedExc = 0;
	pVm->nThrowFence = SySetUsed(&pVm->aException) + 1;
}
/* Close the fence; answers the exception it parked (one reference), or 0 */
static ph7_class_instance * FmtFenceClose(ph7_vm *pVm,FmtFence *pFence)
{
	ph7_class_instance *pExc;
	if( !pFence->bOpen ){
		return 0;
	}
	pFence->bOpen = FALSE;
	pVm->nThrowFence = pFence->nFenceIn;
	pExc = pVm->pFencedExc;
	pVm->pFencedExc = pFence->pExcIn;
	if( pExc ){
		if( pVm->nBoundaryRc == PH7_ABORT && pFence->nBrcIn != PH7_ABORT ){
			/* An exit() came after: nothing is raised any more */
			PH7_ClassInstanceUnref(pExc);
			return 0;
		}
		pVm->nBoundaryRc = pFence->nBrcIn; /* nothing was caught in place yet */
	}
	return pExc;
}
/*
 * Format a given string.
 * The root program.  All variations call this core.
 * INPUTS:
 *   xConsumer   This is a pointer to a function taking four arguments
 *            1. A pointer to the call context.
 *            2. A pointer to the list of characters to be output
 *               (Note, this list is NOT null terminated.)
 *            3. An integer number of characters to be output.
 *               (Note: This number might be zero.)
 *            4. Upper layer private data.
 *   zIn       This is the format string, as in the usual print.
 *   apArg     This is a pointer to a list of arguments.
 */
PH7_PRIVATE sxi32 PH7_InputFormat(
	int (*xConsumer)(ph7_context *,const char *,int,void *), /* Format consumer */
	ph7_context *pCtx,  /* call context */
	const char *zIn,    /* Format string */
	int nByte,          /* Format string length */
	int nArg,           /* Total argument of the given arguments */
	ph7_value **apArg,  /* User arguments */
	void *pUserData,    /* Last argument to xConsumer() */
	int vf,             /* TRUE if called from vfprintf,vsprintf context */
	int nFixed          /* parameters before the values (1, fprintf's 2) that php's
	                     * ArgumentCountError counts; the vararg ValueError counts
	                     * the values array alone */
	)
{
	char spaces[] = "                                                  ";
#define etSPACESIZE ((int)sizeof(spaces)-1)
	const char *zCur,*zEnd = &zIn[nByte];
	char *zBuf,zWorker[PH7_FMT_BUFSIZ];       /* Working buffer */
	const ph7_fmt_info *pInfo;  /* Pointer to the appropriate info structure */
	int flag_alternateform; /* True if "#" flag is present */
	int flag_leftjustify;   /* True if "-" flag is present */
	int flag_plussign;      /* True if "+" flag is present */
	int flag_zeropad;       /* True if the pad character is '0' */
	/* php has ONE pad character per specifier, and the LAST pad flag wins:
	 * ' ' selects a space (the default), '0' a zero, "'<c>" any byte
	 * (php_formatted_print's single `padding` local). PH7 carried three
	 * independent flags instead — a `spaces[]` buffer, a `flag_zeropad` and a
	 * C-style `flag_blanksign` — so "%0 5d" padded with zeros where php pads with
	 * spaces, "%0'x5d" ignored the 'x', and "% d" printed C's space-for-a-positive
	 * -sign ("% d" of 5 was " 5" where php answers "5") — php has no such flag. */
	char cPad;
	ph7_value *pArg;         /* Current processed argument (the scratch COPY below) */
	ph7_value *pRawArg;      /* ...and the caller's own value it was copied from */
	int nPos;                /* apArg index a `%N$` selected, or -1 for sequential */
	/* Every conversion below extracts through ph7_value_to_int64 / _to_double /
	 * PH7_ValueToStringUV, and all three convert the value they are handed IN
	 * PLACE. Handed the caller's own slots that is a write the caller can see, and
	 * both ways in were reachable: vsprintf()/vprintf()/vfprintf() pass the
	 * ADDRESSES of the $values array's elements (PH7_HashmapValuesToSet), so
	 * `vsprintf("%o %s %b", $a)` retyped $a's elements — int(0), string, int(0) —
	 * where php leaves the array alone; and a POSITIONAL argument reused by a
	 * second specifier was read back already converted, so
	 * `sprintf('%1$d|%1$s', 3.9)` answered "3|3" for php's "3|3.9". One scratch
	 * value per call, reloaded per conversion, keeps the formatter read-only.
	 * PH7_MemObjLoad points the copy's blob at the source's bytes, so a %s of a
	 * long string still costs no copy unless something writes to it. */
	ph7_value sScratch;
	int bDropDigits;         /* php's explicit-precision-empties-%x/%X/%o/%b rule */
	/* A '0'-padded, right-aligned NUMBER puts its sign in front of the padding
	 * (php_sprintf_appendstring writes it before the pad run). Holding it here
	 * rather than building the zeros into zWorker is what lets the field be wider
	 * than the conversion buffer. Zero for every other conversion, including a
	 * `%s` — php passes appendstring `neg = false` there, which is why "%05s" of
	 * "-5" really is "000-5". */
	char cLeadSign;
	ph7_int64 iVal;
	int precision;           /* Precision of the current field */
	/* php only has a precision when a DIGIT follows the '.' (its `expprec`): a bare
	 * "%.s" is a precision of zero that nothing consults, so `sprintf("%.s","abc")`
	 * is "abc" and `sprintf("%.x",42)` is "2a". Reading the dot alone as an
	 * explicit zero truncated both to nothing. */
	int bExplicitPrec;
	/* zExtra (unused) removed to prevent compiler warning. */
	int c = 0,rc,n;
	sxi32 rcRet = SXRET_OK;   /* Status to hand back through the single exit */
	const char *zBad = 0;     /* php's message for a refused specifier (0: its unknown letter, in c) */
	int iMissing = -1;        /* highest value index the format was short of */
	int iStar;                /* apArg index a '*' width or precision reads */
	ph7_int64 iStarVal;
	FmtFence sFence;          /* holds back what a conversion throws (see FmtFenceOpen) */
	ph7_class_instance *pExc;
	int bExit = 0;            /* a __toString() called exit(): pending as well, in php */
	int length;              /* Length of the field */
	int prefix;
	sxu8 xtype;              /* Conversion paradigm */
	int width;               /* Width of the current field */
	int idx;
	n = (vf == TRUE) ? 0 : 1;
	PH7_MemObjInit(pCtx->pVm,&sScratch);
	FmtFenceOpen(pCtx->pVm,&sFence);
	/* Take the next argument as a scratch COPY: nothing below may write to the
	 * caller's value. Answers 0 exactly as the raw form did when the arguments run
	 * out (a value the format is short of is never converted: see iMissing).
	 *
	 * A `%N$` specifier reads argument N and leaves the SEQUENTIAL cursor where it
	 * was — php keeps the two apart (its `currarg` only ever advances for a
	 * specifier that carries no number). The format loop did not: a positional MOVED the one
	 * cursor, so `sprintf('%1$s|%s','a','b')` answered "a|b" for php's "a|a" and
	 * `sprintf('%3$s|%s','a','b','c')` ran off the end of the list it had just
	 * been told was long enough. */
#define NEXT_ARG	( pRawArg = (nPos >= 0 ? (nPos < nArg ? apArg[nPos] : 0) \
		: (n < nArg ? apArg[n++] : 0)), \
	pRawArg ? (PH7_MemObjRelease(&sScratch), \
		PH7_MemObjLoad(pRawArg,&sScratch), &sScratch) : 0 )
	/* This is php's ONE pass (php_formatted_print), refusals included: a
	 * specifier's bad shape or unknown letter is raised where the walk meets it,
	 * after every conversion before it has run (and warned), while a value it is
	 * short of is only noted -- the count is raised once the whole format has
	 * been walked. Either way nothing of the text goes out: the consumer is told
	 * to drop it (zInput 0, nLen -1) before the throw. */
	/* Start the format process */
	for(;;){
		if( (pCtx->iFlags & PH7_CTX_CALL_FOLDED) && pCtx->pVm->pFencedExc ){
			/* A sprintf() php's compiler made a concatenation: its first throw
			 * ends it there, nothing after it is converted (no "Array to string
			 * conversion" for a later argument) */
			break;
		}
		zCur = zIn;
		while( zIn < zEnd && zIn[0] != '%' ){
			zIn++;
		}
		if( zCur < zIn ){
			/* Consume chunk verbatim */
			rc = xConsumer(pCtx,zCur,(int)(zIn-zCur),pUserData);
			if( rc != SXRET_OK ){
				/* Callback requested an abort (e.g. an allocation failure) */
				break;
			}
		}
		if( zIn >= zEnd ){
			/* No more input to process,break immediately */
			break;
		}
		/* Find out what flags are present */
		flag_leftjustify = flag_plussign =
			flag_alternateform = flag_zeropad = 0;
		/* Reset the pad character: a custom pad ('X) from a PREVIOUS specifier must
		 * not bleed into this one. php resets it for every specifier. */
		cPad = ' ';
		bDropDigits = 0;
		cLeadSign = 0;
		nPos = -1;
		zIn++; /* Jump the precent sign */
		if( zIn < zEnd && zIn[0] == '%' ){
			/* "%%": a bare percent sign, and no argument taken */
			zIn++;
			rc = xConsumer(pCtx,"%",1,pUserData);
			if( rc != SXRET_OK ){
				break;
			}
			continue;
		}
		/* php's grammar in php's order: an argnum (digits, then '$'), the
		 * modifiers, a width, a precision and one 'l'. A flag written BEFORE the
		 * argnum leaves its '$' to be read as the specifier, so "%-1$s" is php's
		 * unknown "$"; and a leading 0 belongs to the number, not to the zero-pad
		 * flag: "%01$5s" is argument 1 padded with spaces. */
		zCur = zIn;
		while( zCur < zEnd && zCur[0]>='0' && zCur[0]<='9' ){
			zCur++;
		}
		if( zCur < zEnd && zCur[0] == '$' ){
			width = FormatScanNumber(&zIn,zEnd);
			/* php: `0 < N < 2147483647`, so `%0$s` and `%2147483647$s` are both
			 * refused */
			if( width < 1 || width >= PH7_FMT_NUM_CAP ){
				zBad = PH7_FMT_BAD_ARGNUM;
				goto Refuse;
			}
			zIn++; /* the '$' */
			nPos = vf ? width - 1 : width;
		}
		for(;;){
			c = zIn < zEnd ? zIn[0] : 0;
			if( c == '-' ){
				flag_leftjustify = 1;
			}else if( c == '+' ){
				flag_plussign = 1;
			}else if( c == ' ' || c == '0' ){
				cPad = (char)c;
			}else if( c == '\'' ){
				/* An alternate padding character can be specified by prefixing it
				 * with a single quote ('); one the string ends on is named */
				if( zEnd - zIn < 2 ){
					zBad = PH7_FMT_BAD_PAD;
					goto Refuse;
				}
				zIn++;
				cPad = zIn[0];
			}else{
				break;
			}
			zIn++;
		}
		/* Get the field width: digits (saturating — see FormatScanNumber), or a
		 * '*' that takes it from an argument, which must be an int */
		if( zIn < zEnd && zIn[0] == '*' ){
			zIn++;
			iStar = FormatStarArg(&zIn,zEnd,vf);
			if( iStar == -2 ){
				zBad = PH7_FMT_BAD_ARGNUM;
				goto Refuse;
			}
			if( iStar < 0 ){
				iStar = n++;
			}
			if( iStar >= nArg ){
				/* noted like any missing value; php reads on from here */
				if( iStar - (vf ? 0 : 1) > iMissing ){
					iMissing = iStar - (vf ? 0 : 1);
				}
				continue;
			}
			/* php's IS_LONG: an integer-valued float (2.0) is not one */
			if( !ph7_value_is_int(apArg[iStar]) || ph7_value_is_float(apArg[iStar]) ){
				zBad = "Width must be an integer";
				goto Refuse;
			}
			iStarVal = ph7_value_to_int64(apArg[iStar]);
			if( iStarVal < 0 || iStarVal > PH7_FMT_NUM_CAP ){
				zBad = PH7_FMT_BAD_WIDTH;
				goto Refuse;
			}
			width = (int)iStarVal;
		}else{
			width = FormatScanNumber(&zIn,zEnd);
			if( width >= PH7_FMT_NUM_CAP ){
				zBad = PH7_FMT_BAD_WIDTH;
				goto Refuse;
			}
		}
		/* No clamp on the WIDTH: it used to be cut to the conversion buffer
		 * (PH7_FMT_BUFSIZ-10 = 1014 bytes) because the zero padding was built
		 * INSIDE that buffer, so `sprintf("%%2000d",5)` answered 1014 characters and
		 * `%%1100s` silently dropped 86 — a fixed-width record coming out short. The
		 * padding is emitted by the output block below, which chunks it and has no
		 * such bound; the two zero-pad-into-zWorker sites are what needed the
		 * limit, and both are gone (see cLeadSign). */
		/* Get the precision */
		precision = -1;
		bExplicitPrec = 0;
		if( zIn < zEnd && zIn[0] == '.' ){
			zIn++;
			if( zIn < zEnd && zIn[0] == '*' ){
				/* from an argument, as for the width -- and -1 is allowed, php's
				 * "shortest" for the %g family */
				zIn++;
				iStar = FormatStarArg(&zIn,zEnd,vf);
				if( iStar == -2 ){
					zBad = PH7_FMT_BAD_ARGNUM;
					goto Refuse;
				}
				if( iStar < 0 ){
					iStar = n++;
				}
				if( iStar >= nArg ){
					if( iStar - (vf ? 0 : 1) > iMissing ){
						iMissing = iStar - (vf ? 0 : 1);
					}
					continue;
				}
				if( !ph7_value_is_int(apArg[iStar]) || ph7_value_is_float(apArg[iStar]) ){
					zBad = "Precision must be an integer";
					goto Refuse;
				}
				iStarVal = ph7_value_to_int64(apArg[iStar]);
				if( iStarVal < -1 || iStarVal > PH7_FMT_NUM_CAP ){
					zBad = "Precision must be between -1 and 2147483647";
					goto Refuse;
				}
				precision = (int)iStarVal;
				bExplicitPrec = 1;
			}else{
				bExplicitPrec = ( zIn < zEnd && zIn[0]>='0' && zIn[0]<='9' );
				precision = FormatScanNumber(&zIn,zEnd);
				if( precision >= PH7_FMT_NUM_CAP ){
					zBad = PH7_FMT_BAD_PRECISION;
					goto Refuse;
				}
			}
		}
		/* Consume a single 'l' length modifier (a C-ism php accepts and ignores,
		 * e.g. "%ld"). Exactly one is skipped: in "%lld" the second 'l' becomes
		 * the (unknown) specifier, just like php. */
		if( zIn < zEnd && zIn[0] == 'l' ){
			zIn++;
		}
		/* php claims the argument slot before it looks at the specifier, so a
		 * '%' written with a modifier ("%5%") takes one too, as does a '%' the
		 * string ends on. */
		if( nPos < 0 ){
			nPos = n++;
		}
		if( nPos >= nArg ){
			/* Short of a value: php notes it and reads on from the SPECIFIER byte
			 * as plain text, since it never stepped over it ("%5$s%s" goes on to
			 * write "s" and convert the %s). */
			if( nPos - (vf ? 0 : 1) > iMissing ){
				iMissing = nPos - (vf ? 0 : 1);
			}
			continue;
		}
		if( bExplicitPrec && precision == -1 && (zIn >= zEnd
		 || (zIn[0] != 'g' && zIn[0] != 'G' && zIn[0] != 'h' && zIn[0] != 'H')) ){
			/* only a '*' precision can be -1; php asks before the letter is known */
			zBad = "Precision -1 is only supported for %g, %G, %h and %H";
			goto Refuse;
		}
		if( zIn >= zEnd ){
			zBad = "Missing format specifier at end of string";
			goto Refuse;
		}
		/* Fetch the info entry for the field */
		pInfo = 0;
		xtype = PH7_FMT_ERROR;
		c = zIn[0];
		zIn++; /* Jump the format specifer */
		for(idx=0; idx< (int)SX_ARRAYSIZE(aFmt); idx++){
			if( c==aFmt[idx].fmttype ){
				pInfo = &aFmt[idx];
				xtype = pInfo->type;
				break;
			}
		}
		if( pInfo == 0 ){
			zBad = 0; /* php names the byte itself, "%\0" included */
			goto Refuse;
		}
		zBuf = zWorker; /* Point to the working buffer */
		length = 0;
		/* A '0' pad — however it was spelled, "%05d" or the custom "%'05d" — is
		 * also php's "put the sign in front of the padding" rule
		 * (php_sprintf_appendstring's `(neg || always_sign) && padding == '0'`),
		 * which is what the two zero-pad blocks below implement. */
		flag_zeropad = (cPad == '0');
		/* zExtra previously assigned here; not used anywhere, removed. */
		 /*
		  ** At this point, variables are initialized as follows:
		  **
		  **   flag_alternateform          TRUE if a '#' is present.
		  **   flag_plussign               TRUE if a '+' is present.
		  **   flag_leftjustify            TRUE if a '-' is present or if the
		  **                               field width was negative.
		  **   flag_zeropad                TRUE if the width began with 0.
		  **                               the conversion character.
		  **   flag_blanksign              TRUE if a ' ' is present.
		  **   width                       The specified field width.  This is
		  **                               always non-negative.  Zero is the default.
		  **   precision                   The specified precision.  The default
		  **                               is -1.
		  */
		switch(xtype){
		case PH7_FMT_PERCENT:
			/* A literal percent character -- and php writes it bare: a width,
			 * a pad character or a flag in front of it changes nothing, so
			 * `%05%` is "%". Those modifiers DO make it take an argument slot
			 * (claimed above), which it then ignores; a bare "%%" never gets
			 * here. */
			zWorker[0] = '%';
			length = (int)sizeof(char);
			width = 0;
			break;
		case PH7_FMT_CHARX:
			/* The argument is treated as an integer, and presented as the character
			 * with that ASCII value
			 */
			pArg = NEXT_ARG;
			if( pArg == 0 ){
				c = 0;
			}else{
				/* An integer conversion is a CAST site: php warns here for a float
				 * no int can hold, then formats the wrapped value. */
				PH7_MemObjWarnIntCast(pArg);
				c = ph7_value_to_int(pArg);
			}
			/* NUL byte is an acceptable value */
			zWorker[0] = (char)c;
			length = (int)sizeof(char);
			/* php's 'c' is the one conversion with no field: it appends the byte
			 * through php_sprintf_appendchar, which takes neither a width nor an
			 * alignment, so "%5c" and "%-5c" are both a bare one-byte string. */
			width = 0;
			break;
		case PH7_FMT_STRING:
			/* the argument is treated as and presented as a string */
			pArg = NEXT_ARG;
			if( pArg == 0 ){
				length = 0;
			}else if( (pArg->iFlags & MEMOBJ_OBJ) && (pCtx->pVm->pFencedExc || bExit) ){
				/* An exception (or an exit) is pending: php calls no __toString()
				 * and raises no Error, the object is simply "" */
				zBuf = "";
				length = 0;
			}else{
				/* An ARRAY warns and renders as "Array"; a Stringable renders; an
				 * object with no __toString() raises php's catchable "could not be
				 * converted to string" Error, which the fence holds, and is "". */
				const char *zSv;
				sxi32 rcSv = PH7_ValueToStringUV(pCtx,pArg,&zSv,&length);
				zBuf = (char *)zSv;
				if( rcSv != SXRET_OK ){
					if( rcSv == PH7_ABORT ){
						/* exit() inside __toString(): php's exit is an unwind that
						 * stays pending too, so the format still runs to its end and
						 * its output is written before the script stops */
						bExit = 1;
					}else if( pCtx->pVm->pFencedExc == 0 ){
						/* A throw nothing parked */
						rcRet = rcSv;
						goto Done;
					}else{
						/* php's exception is pending for the rest of the format, and
						 * php calls no error handler meanwhile: a later "Array to
						 * string conversion" is printed, never handled */
						pCtx->pVm->pHandlerThrew = pCtx->pVm->pNativeCall;
					}
					zBuf = "";
					length = 0;
				}
			}
			if( length < 1 ){
				/* An empty %s substitutes NOTHING in php. PH7 substituted a single
				 * SPACE here, so printf("[%s]","") printed "[ ]" and any format with an
				 * absent optional part gained a stray space. */
				zBuf = "";
				length = 0;
			}
			if( bExplicitPrec && precision<length ){
				length = precision;
			}
			break;
		case PH7_FMT_RADIX: {
			/* The digits are produced from an UNSIGNED accumulator. Two php rules
			 * ride on that, and the inherited signed one got both wrong:
			 *
			 *  - only %d is SIGNED. %u/%x/%X/%o/%b REINTERPRET the same 64 bits as
			 *    unsigned (php_sprintf_appenduint / php_sprintf_append2n cast to
			 *    zend_ulong), so sprintf("%x",-1) is "ffffffffffffffff", not the
			 *    magnitude "1" this used to print for every negative value;
			 *  - the magnitude of PHP_INT_MIN has no signed representation, so
			 *    `iVal = -iVal` was signed overflow — undefined, and the guard
			 *    testing for it afterwards (`if( iVal < 0 )`) is exactly what a
			 *    compiler may assume cannot happen. It did: the negative
			 *    accumulator reached `cset[iVal%base]`, indexing BEFORE the digit
			 *    table, so sprintf("%d",PHP_INT_MIN) printed whatever bytes sat
			 *    there. Unsigned negation is well-defined for every input.
			 */
			sxu64 uVal;
			pArg = NEXT_ARG;
			if( pArg == 0 ){
				iVal = 0;
			}else{
				/* Every radix is a CAST site: `%d`/`%x`/`%u`/`%b`/`%o` of a float
				 * no int can hold warn, then print the modular wrap of it. */
				PH7_MemObjWarnIntCast(pArg);
				iVal = ph7_value_to_int64(pArg);
			}
			/* An integer conversion has no PRECISION in php: the '.' part of the
			 * specifier never reaches the digits. `%.5d` of 42 is "42", not the
			 * "00042" C would print — php's php_sprintf_appendint simply is not
			 * handed one. For the other radices the same absence is louder:
			 * php_sprintf_append2n forwards a max_width of 0 with the
			 * "precision was given" flag set, so ANY explicit precision truncates
			 * the digits to nothing and `%.1x` of 42 is the EMPTY string (padded
			 * to $width, which is why "%5.1x" is five spaces). Reproduced rather
			 * than smoothed over — parity is binding (the scope policy). */
			bDropDigits = (bExplicitPrec && pInfo->base != 10);
			if( precision >= 0 ){
				precision = -1;
			}
			/* php's "Can't right-pad 0's on integers" (php_sprintf_appendint, which
			 * %u shares) — and only there: %x/%X/%o/%b go through append2n and %e/%f
			 * through appenddouble, which both DO right-pad with zeros, so
			 * "%-08x" of 5 really is "50000000" while "%-08d" is "5       ".
			 * base 10 is exactly the 'd'/'u' pair of the table above. */
			if( flag_leftjustify && flag_zeropad && pInfo->base == 10 ){
				flag_zeropad = 0;
				cPad = ' ';
			}
        /* For the format %#x, the value zero is printed "0" not "0x0". */
        if( iVal==0 ) flag_alternateform = 0;
        if( pInfo->flags & PH7_FMT_FLAG_SIGNED ){
          if( iVal<0 ){
            uVal = (sxu64)0 - (sxu64)iVal;
            prefix = '-';
          }else{
            uVal = (sxu64)iVal;
            /* php's ' ' is a PAD selector, not C's space-for-a-positive-sign, so
             * '+' is the only flag that prefixes a non-negative value. */
            prefix = flag_plussign ? '+' : 0;
          }
        }else{
			uVal = (sxu64)iVal;
			prefix = 0;
		}
        /* Zero padding is a RIGHT-aligned idea: it fills between the sign and the
         * first digit. Left-aligned, php pads on the far side like any other pad
         * character (append2n hands the '0' straight to appendstring's ALIGN_LEFT
         * arm), so "%-08x" of 5 is "50000000". */
        if( flag_zeropad && !flag_leftjustify ){
          cLeadSign = (char)prefix;
          prefix = 0;
        }
        zBuf = &zWorker[PH7_FMT_BUFSIZ-1];
        {
          const char *cset;
          sxu64 base;
          cset = pInfo->charset;
          base = (sxu64)pInfo->base;
          do{                                           /* Convert to ascii */
            *(--zBuf) = cset[uVal%base];
            uVal = uVal/base;
          }while( uVal>0 );
        }
		length = (int)(&zWorker[PH7_FMT_BUFSIZ-1]-zBuf);
        /* No zero fill here: a radix conversion has no precision to fill to, and
         * the '0' pad is the output block's job now (see cLeadSign). */
        if( prefix ) *(--zBuf) = (char)prefix;               /* Add sign */
        if( flag_alternateform && pInfo->prefix ){      /* Add "0" or "0x" */
          char *pre, x;
          pre = pInfo->prefix;
          if( *zBuf!=pre[0] ){
            for(pre=pInfo->prefix; (x=(*pre))!=0; pre++) *(--zBuf) = x;
          }
        }
		length = (int)(&zWorker[PH7_FMT_BUFSIZ-1]-zBuf);
		if( bDropDigits ){
			length = 0;
		}
		break;
		}
		case PH7_FMT_FLOAT:
		case PH7_FMT_EXP:
		case PH7_FMT_GENERIC:{
#ifndef PH7_OMIT_FLOATING_POINT
		double realvalue;
		char zFmt[8];
		int nOut, nFmt;
		pArg = NEXT_ARG;
		if( pArg == 0 ){
			realvalue = 0;
		}else{
			realvalue = ph7_value_to_double(pArg);
		}
		/* php prints the IEEE specials bare — NaN / INF / -INF with no width
		 * padding or precision (php_sprintf_appenddouble). Its sign-before-zero-
		 * padding rule still runs on them, and it OVERWRITES the first letter:
		 * a right-aligned "%+05f" is "+aN" / "+NF" (-INF's '-' is its own). */
		if( PH7_IS_NAN(realvalue) || PH7_IS_INF(realvalue) ){
			if( PH7_IS_NAN(realvalue) ){
				zBuf = "NaN";
				length = 3;
			}else if( realvalue < 0.0 ){
				zBuf = "-INF";
				length = 4;
			}else{
				zBuf = "INF";
				length = 3;
			}
			if( flag_plussign && flag_zeropad && !flag_leftjustify && zBuf[0] != '-' ){
				SyMemcpy(zBuf,zWorker,length);
				zWorker[0] = '+';
				zBuf = zWorker;
			}
			width = 0;
			break;
		}
		if( bExplicitPrec && precision == -1 ){
			/* php's '*' precision of -1 (the %g family only, see above): the
			 * shortest form that round-trips, serialize_precision's -1, with the
			 * letter's own exponent case */
			SyBlob sNum;
			sxu32 iNum;
			nOut = 0;
			SyBlobInit(&sNum,&pCtx->pVm->sAllocator);
			PH7_AppendShortestReal(&sNum,realvalue);
			if( flag_plussign && SyBlobLength(&sNum) > 0 && ((const char *)SyBlobData(&sNum))[0] != '-' ){
				zWorker[nOut++] = '+';
			}
			for( iNum = 0 ; iNum < SyBlobLength(&sNum) && nOut < (int)sizeof(zWorker) - 1 ; iNum++ ){
				c = ((const char *)SyBlobData(&sNum))[iNum];
				zWorker[nOut++] = (char)(c == 'E' && pInfo->charset[0] == 'e' ? 'e' : c);
			}
			SyBlobRelease(&sNum);
			zBuf = zWorker;
			length = nOut;
			if( flag_zeropad && !flag_leftjustify
			 && (zWorker[0]=='-' || zWorker[0]=='+') ){
				cLeadSign = zWorker[0];
				zBuf++;
				length--;
			}
			break;
		}
		if( precision<0 ) precision = 6;         /* Set default precision */
		if( precision > 53 ){
			/* php's FORMAT_CONV_MAX_PRECISION cap, with the same E_NOTICE
			 * (message prefixed with the active function's name, like
			 * php_error_docref). */
			char zMsg[160];
			SyBufferFormat(zMsg,sizeof(zMsg),
				"%z(): Requested precision of %d digits was truncated to PHP maximum of %d digits",
				&pCtx->pFunc->sName,precision,53);
			PH7_VmThrowError(pCtx->pVm,0,E_NOTICE,zMsg);
			precision = 53;
		}
		/* php's %f/%e extract the sign via `num < 0`, so negative zero prints
		 * unsigned there — while %g (php_gcvt on the raw value) keeps "-0". */
		if( xtype!=PH7_FMT_GENERIC && realvalue == 0.0 ){
			realvalue = 0.0;
		}
		/* php's float conversions are correctly rounded (zend_dtoa); use libc
		 * snprintf as the digit engine (the byte-exact-floats rule — the old
		 * hand-rolled vxGetdigit loop stopped at 16 significant digits, so
		 * e.g. %f of 1e308 printed zeros where php prints the exact binary64
		 * expansion), then post-process into php's exact shapes below. */
		nFmt = 0;
		zFmt[nFmt++] = '%';
		if( flag_alternateform ) zFmt[nFmt++] = '#';
		/* php's ' ' flag selects space PADDING (its default), not C's
		 * space-for-positive-sign — so flag_blanksign is NOT forwarded. */
		if( flag_plussign ) zFmt[nFmt++] = '+';
		zFmt[nFmt++] = '.';
		zFmt[nFmt++] = '*';
		zFmt[nFmt++] = (char)(xtype==PH7_FMT_FLOAT ? 'f' :
			(xtype==PH7_FMT_EXP ? ((pInfo->charset[0]=='E') ? 'E' : 'e')
			                    : ((pInfo->charset[0]=='E') ? 'G' : 'g')));
		zFmt[nFmt] = 0;
		nOut = snprintf(zWorker,sizeof(zWorker),zFmt,precision,realvalue);
		if( nOut < 0 || nOut >= (int)sizeof(zWorker) ){
			/* Cannot happen with precision capped at 53 (%f of DBL_MAX is
			 * ~365 bytes); keep the truncated output rather than overrun. */
			nOut = (int)SyStrlen(zWorker);
		}
		nOut = (int)PH7_PhpFloatShape(zWorker,(sxi32)nOut,xtype==PH7_FMT_GENERIC);
		zBuf = zWorker;
		length = nOut;
		/* The zero padding goes between the sign snprintf wrote and the first
		 * digit, so hand the sign to the output block and leave the rest here. */
		if( flag_zeropad && !flag_leftjustify
		 && (zWorker[0]=='-' || zWorker[0]=='+') ){
			cLeadSign = zWorker[0];
			zBuf++;
			length--;
		}
#else
         zBuf = " ";
		 length = (int)sizeof(char);
#endif /* PH7_OMIT_FLOATING_POINT */
		 break;
							 }
		default:
			/* Unreachable: an unknown specifier is refused where the walk meets
			 * it, above. Kept as a defensive no-op that emits nothing. */
			length = 0;
			break;
		}
		 /*
		 ** The text of the conversion is pointed to by "zBuf" and is
		 ** "length" characters long.The field width is "width".Do
		 ** the output.
		 */
    if( cLeadSign ){
      /* php writes the sign ahead of a '0' pad run; it fills one byte of the
       * field, so the padding below has that much less to do. */
      rc = xConsumer(pCtx,&cLeadSign,1,pUserData);
      if( rc != SXRET_OK ){
        rcRet = SXERR_ABORT;
        goto Done;
      }
      width--;
    }
    if( width > length ){
      /* Fill the pad buffer with THIS specifier's pad character. */
      for( idx = 0 ; idx < etSPACESIZE ; ++idx ){ spaces[idx] = cPad; }
    }
    if( !flag_leftjustify ){
      register int nspace;
      nspace = width-length;
      if( nspace>0 ){
        while( nspace>=etSPACESIZE ){
			rc = xConsumer(pCtx,spaces,etSPACESIZE,pUserData);
			if( rc != SXRET_OK ){
				rcRet = SXERR_ABORT; /* Consumer routine request an operation abort */
				goto Done;
			}
			nspace -= etSPACESIZE;
        }
        if( nspace>0 ){
			rc = xConsumer(pCtx,spaces,(unsigned int)nspace,pUserData);
			if( rc != SXRET_OK ){
				rcRet = SXERR_ABORT; /* Consumer routine request an operation abort */
				goto Done;
			}
		}
      }
    }
    if( length>0 ){
		rc = xConsumer(pCtx,zBuf,(unsigned int)length,pUserData);
		if( rc != SXRET_OK ){
		  rcRet = SXERR_ABORT; /* Consumer routine request an operation abort */
		  goto Done;
		}
    }
    if( flag_leftjustify ){
      register int nspace;
      nspace = width-length;
      if( nspace>0 ){
        while( nspace>=etSPACESIZE ){
			rc = xConsumer(pCtx,spaces,etSPACESIZE,pUserData);
			if( rc != SXRET_OK ){
				rcRet = SXERR_ABORT; /* Consumer routine request an operation abort */
				goto Done;
			}
			nspace -= etSPACESIZE;
        }
        if( nspace>0 ){
			rc = xConsumer(pCtx,spaces,(unsigned int)nspace,pUserData);
			if( rc != SXRET_OK ){
				rcRet = SXERR_ABORT; /* Consumer routine request an operation abort */
				goto Done;
			}
		}
      }
    }
 }/* for(;;) */
	pExc = FmtFenceClose(pCtx->pVm,&sFence);
	if( bExit ){
		/* Nothing is raised over a pending exit: a refusal drops the text, a
		 * finished format writes it, and the script stops either way */
		if( pExc ){
			PH7_ClassInstanceUnref(pExc);
		}
		xConsumer(pCtx,0,iMissing >= 0 ? -1 : 0,pUserData);
		PH7_MemObjRelease(&sScratch);
		pCtx->nThrowRc = PH7_ABORT;
		return PH7_ABORT;
	}
	if( iMissing >= 0 ){
		/* php's refusal replaces the pending exception, which becomes its $previous */
		xConsumer(pCtx,0,-1,pUserData);
		PH7_MemObjRelease(&sScratch);
		if( vf ){
			rc = PH7_VmThrowExceptionPrev(pCtx,pExc,"ValueError",
				"The arguments array must contain %d items, %d given",iMissing + 1,nArg);
		}else{
			rc = PH7_VmThrowExceptionPrev(pCtx,pExc,"ArgumentCountError",
				"%d arguments are required, %d given",iMissing + 1 + nFixed,nArg - 1 + nFixed);
		}
		if( pExc ){
			PH7_ClassInstanceUnref(pExc);
		}
		return rc;
	}
	if( pExc ){
		/* The format ran to completion; its output goes out and THEN the pending
		 * exception is raised. `printf("A[%s]B", new P())` prints "A[]B" and then
		 * throws, while sprintf()'s finished result is simply discarded by the
		 * unwind. A consumer that holds its text until the format is whole is told
		 * the format IS whole (zInput 0) first -- the throw runs any in-place catch,
		 * whose own output has to come after this text. */
		xConsumer(pCtx,0,0,pUserData);
		PH7_MemObjRelease(&sScratch);
		return PH7_VmThrowInstance(pCtx,pExc);
	}
Done:
	/* Single exit: the scratch copy holds a reference on an array/instance
	 * argument it was loaded from, so every way out releases it. */
	pExc = FmtFenceClose(pCtx->pVm,&sFence);
	if( pExc ){
		/* The consumer gave up (an exit(), or no memory): nothing more is raised */
		PH7_ClassInstanceUnref(pExc);
	}
	PH7_MemObjRelease(&sScratch);
	return rcRet;
Refuse:
	/* A specifier php refuses where it stands: the text so far is dropped */
	pExc = FmtFenceClose(pCtx->pVm,&sFence);
	xConsumer(pCtx,0,-1,pUserData);
	PH7_MemObjRelease(&sScratch);
	if( bExit ){
		if( pExc ){
			PH7_ClassInstanceUnref(pExc);
		}
		pCtx->nThrowRc = PH7_ABORT;
		return PH7_ABORT;
	}
	if( zBad ){
		rc = PH7_VmThrowExceptionPrev(pCtx,pExc,"ValueError","%s",zBad);
	}else{
		rc = PH7_VmThrowExceptionPrev(pCtx,pExc,"ValueError","Unknown format specifier \"%c\"",c);
	}
	if( pExc ){
		PH7_ClassInstanceUnref(pExc);
	}
	return rc;
}
/*
 * Callback [i.e: Formatted input consumer] of the sprintf function.
 */
static int sprintfConsumer(ph7_context *pCtx,const char *zInput,int nLen,void *pUserData)
{
	/* pUserData points to the caller's allocation-rc slot so an OOM during the
	 * result append is surfaced (the builtin raises a fatal); returning the
	 * non-OK rc also stops the format loop. */
	sxi32 *pRc = (sxi32 *)pUserData;
	if( zInput == 0 ){
		/* whole (nLen 0) or refused (-1): either way the result already holds
		 * the text, and a throw drops it */
		return PH7_OK;
	}
	*pRc = ph7_result_string(pCtx,zInput,nLen);
	return *pRc;
}
/*
 * string sprintf(string $format[,mixed $args [, mixed $... ]])
 *  Return a formatted string.
 * Parameters
 *  $format
 *    The format string (see block comment above)
 * Return
 *  A string produced according to the formatting string format.
 */
PH7_PRIVATE int PH7_builtin_sprintf(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	sxi32 rcFmt;
	const char *zFormat;
	sxi32 rc = SXRET_OK;
	int nLen;
	if( nArg < 1 ){
		/* Missing arguments,return the empty string */
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	/* PHP 8: a non-string-coercible $format (array/object/resource) is a TypeError. */
	rc = PH7_FormatCheckFormatArg(pCtx,apArg[0],1);
	if( rc != PH7_OK ){
		return rc;
	}
	/* Extract the string format (scalars/null coerce). */
	zFormat = ph7_value_to_string(apArg[0],&nLen);
	if( nLen < 1 ){
		/* Empty string */
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	/* Seed the result with the empty string: a format whose every conversion
	 * substitutes NOTHING ("%s" of "", false or null) never calls the consumer at
	 * all, and an untouched return value is NULL — so sprintf("%s","") answered
	 * NULL where php answers "". */
	ph7_result_string(pCtx,"",0);
	/* Format the string; sprintfConsumer reports an allocation failure via &rc. */
	rcFmt = PH7_InputFormat(sprintfConsumer,pCtx,zFormat,nLen,nArg,apArg,(void *)&rc,FALSE,1);
	if( rc != SXRET_OK ){
		/* The result append ran out of memory: raise a fatal rather than
		 * returning a silently-truncated string. */
		return PH7_ContextMemoryError(pCtx);
	}
	/* A %s argument that could not be coerced raised php's Error mid-format. The
	 * format still ran and the output/result still happened (php does exactly
	 * that), so report the throw last. */
	if( rcFmt != SXRET_OK ){
		pCtx->nThrowRc = rcFmt;
		return rcFmt;
	}
	return PH7_OK;
}
/*
 * Callback [i.e: Formatted input consumer] of the printf function.
 */
typedef struct printf_data printf_data;
struct printf_data {
	SyBlob sOut;          /* the formatted string, output ONCE when it is whole */
	ph7_int64 nCounter;   /* its length, printf()'s answer */
};
static int printfConsumer(ph7_context *pCtx,const char *zInput,int nLen,void *pUserData)
{
	printf_data *pData = (printf_data *)pUserData;
	if( zInput == 0 ){
		/* the format is whole: write it now, ahead of the throw that follows --
		 * unless it was refused (nLen -1), when php writes none of it */
		if( nLen >= 0 && SyBlobLength(&pData->sOut) > 0 ){
			ph7_context_output(pCtx,(const char *)SyBlobData(&pData->sOut),(int)SyBlobLength(&pData->sOut));
		}
		SyBlobReset(&pData->sOut);
		return PH7_OK;
	}
	/* php's printf() formats the whole string and only then writes it, so a
	 * warning a conversion raises ("The float NAN is not representable as an
	 * int") comes out before any of the text */
	SyBlobAppend(&pData->sOut,zInput,(sxu32)nLen);
	pData->nCounter += nLen;
	return PH7_OK;
}
static void printfFlush(ph7_context *pCtx,printf_data *pData)
{
	if( SyBlobLength(&pData->sOut) > 0 ){
		ph7_context_output(pCtx,(const char *)SyBlobData(&pData->sOut),(int)SyBlobLength(&pData->sOut));
	}
	SyBlobRelease(&pData->sOut);
}
/*
 * int64 printf(string $format[,mixed $args[,mixed $... ]])
 *  Output a formatted string.
 * Parameters
 *  $format
 *   See sprintf() for a description of format.
 * Return
 *  The length of the outputted string.
 */
PH7_PRIVATE int PH7_builtin_printf(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	sxi32 rcFmt;
	printf_data sData;
	const char *zFormat;
	int nLen;
	if( nArg < 1 ){
		/* Missing arguments,return 0 */
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	/* PHP 8: a non-string-coercible $format (array/object/resource) is a TypeError. */
	{
		sxi32 rcf = PH7_FormatCheckFormatArg(pCtx,apArg[0],1);
		if( rcf != PH7_OK ){
			return rcf;
		}
	}
	/* Extract the string format (scalars/null coerce). */
	zFormat = ph7_value_to_string(apArg[0],&nLen);
	if( nLen < 1 ){
		/* Empty string */
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	/* Format the string */
	SyBlobInit(&sData.sOut,&pCtx->pVm->sAllocator);
	sData.nCounter = 0;
	rcFmt = PH7_InputFormat(printfConsumer,pCtx,zFormat,nLen,nArg,apArg,(void *)&sData,FALSE,1);
	printfFlush(pCtx,&sData);
	/* Return the length of the outputted string */
	ph7_result_int64(pCtx,sData.nCounter);
	/* A %s argument that could not be coerced raised php's Error mid-format. The
	 * format still ran and the output/result still happened (php does exactly
	 * that), so report the throw last. */
	if( rcFmt != SXRET_OK ){
		pCtx->nThrowRc = rcFmt;
		return rcFmt;
	}
	return PH7_OK;
}
/*
 * int vprintf(string $format,array $args)
 *  Output a formatted string.
 * Parameters
 *  $format
 *   See sprintf() for a description of format.
 * Return
 *  The length of the outputted string.
 */
PH7_PRIVATE int PH7_builtin_vprintf(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	sxi32 rcFmt;
	printf_data sData;
	const char *zFormat;
	ph7_hashmap *pMap;
	SySet sArg;
	int nLen,n;
	if( nArg < 2 ){
		/* Missing arguments,return 0 */
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	/* PHP 8 checks arguments left-to-right: $format (#1) then $values (#2). */
	rcFmt = PH7_FormatCheckFormatArg(pCtx,apArg[0],1);
	if( rcFmt != PH7_OK ){
		return rcFmt;
	}
	if( !ph7_value_is_array(apArg[1]) ){
		/* PHP 8: a non-array $values is a catchable TypeError. */
		char zBuf[64];
		return PH7_VmThrowException(pCtx,"TypeError",
			"vprintf(): Argument #2 ($values) must be of type array, %s given",
			VmValueGivenName(apArg[1],zBuf,sizeof(zBuf)));
	}
	/* Extract the string format (scalars/null coerce). */
	zFormat = ph7_value_to_string(apArg[0],&nLen);
	if( nLen < 1 ){
		/* Empty string */
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	/* Point to the hashmap */
	pMap = (ph7_hashmap *)apArg[1]->x.pOther;
	/* Extract arguments from the hashmap */
	n = PH7_HashmapValuesToSet(pMap,&sArg);
	/* Format the string */
	SyBlobInit(&sData.sOut,&pCtx->pVm->sAllocator);
	sData.nCounter = 0;
	rcFmt = PH7_InputFormat(printfConsumer,pCtx,zFormat,nLen,n,(ph7_value **)SySetBasePtr(&sArg),(void *)&sData,TRUE,1);
	printfFlush(pCtx,&sData);
	/* Release the container */
	SySetRelease(&sArg);
	/* Return the length of the outputted string */
	ph7_result_int64(pCtx,sData.nCounter);
	/* A %s argument that could not be coerced raised php's Error mid-format. The
	 * format still ran and the output/result still happened (php does exactly
	 * that), so report the throw last. */
	if( rcFmt != SXRET_OK ){
		pCtx->nThrowRc = rcFmt;
		return rcFmt;
	}
	return PH7_OK;
}
/*
 * int vsprintf(string $format,array $args)
 *  Output a formatted string.
 * Parameters
 *  $format
 *   See sprintf() for a description of format.
 * Return
 *  A string produced according to the formatting string format.
 */
PH7_PRIVATE int PH7_builtin_vsprintf(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	sxi32 rcFmt;
	const char *zFormat;
	ph7_hashmap *pMap;
	SySet sArg;
	sxi32 rc = SXRET_OK;
	int nLen,n;
	if( nArg < 2 ){
		/* Missing arguments,return the empty string */
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	/* PHP 8 checks arguments left-to-right: $format (#1) then $values (#2). */
	rc = PH7_FormatCheckFormatArg(pCtx,apArg[0],1);
	if( rc != PH7_OK ){
		return rc;
	}
	if( !ph7_value_is_array(apArg[1]) ){
		/* PHP 8: a non-array $values is a catchable TypeError. */
		char zBuf[64];
		return PH7_VmThrowException(pCtx,"TypeError",
			"vsprintf(): Argument #2 ($values) must be of type array, %s given",
			VmValueGivenName(apArg[1],zBuf,sizeof(zBuf)));
	}
	/* Extract the string format (scalars/null coerce). */
	zFormat = ph7_value_to_string(apArg[0],&nLen);
	if( nLen < 1 ){
		/* Empty string */
		ph7_result_string(pCtx,"",0);
		return PH7_OK;
	}
	/* Point to hashmap */
	pMap = (ph7_hashmap *)apArg[1]->x.pOther;
	/* Extract arguments from the hashmap */
	n = PH7_HashmapValuesToSet(pMap,&sArg);
	/* Format the string; sprintfConsumer reports an allocation failure via &rc. */
	/* Empty-result seed — see PH7_builtin_sprintf. */
	ph7_result_string(pCtx,"",0);
	rcFmt = PH7_InputFormat(sprintfConsumer,pCtx,zFormat,nLen,n,(ph7_value **)SySetBasePtr(&sArg),(void *)&rc,TRUE,1);
	/* Release the container */
	SySetRelease(&sArg);
	if( rc != SXRET_OK ){
		/* The result append ran out of memory: raise a fatal. */
		return PH7_ContextMemoryError(pCtx);
	}
	/* A %s argument that could not be coerced raised php's Error mid-format. The
	 * format still ran and the output/result still happened (php does exactly
	 * that), so report the throw last. */
	if( rcFmt != SXRET_OK ){
		pCtx->nThrowRc = rcFmt;
		return rcFmt;
	}
	return PH7_OK;
}
#endif /* PH7_NEED_FMT_AND_INI */
