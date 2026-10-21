/**
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
/*
 * nl_langinfo() and its item constants (ext/standard).
 *
 * php asks the C library: the item is screened against the list php was built
 * to know, and then nl_langinfo(3) answers in the process's locale. The
 * constants are the library's own item numbers -- ABDAY_1 is 131072 under
 * glibc and something else elsewhere -- so they are bound by symbol.
 *
 * This is its own unit because glibc declares a third of the items (the
 * LC_MONETARY and LC_NUMERIC ones, ERA_YEAR, YESSTR/NOSTR) only under
 * _GNU_SOURCE, which php is built with and the rest of the engine is not. php
 * has none of this on Windows, and neither does PHL.
 */
#ifndef __WINNT__
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#endif
#include "ph7int.h"
#if defined(__UNIXES__) && !defined(PH7_DISABLE_BUILTIN_FUNC)
#include <langinfo.h>
/* The items php's switch accepts, in its own #ifdef shape: DECIMAL_POINT and
 * THOUSANDS_SEP stand in for RADIXCHAR and THOUSEP where both exist. */
static int LanginfoItemKnown(sxi64 iItem)
{
	switch( (int)iItem ){
#ifdef ABDAY_1
		case ABDAY_1:
#endif
#ifdef ABDAY_2
		case ABDAY_2:
#endif
#ifdef ABDAY_3
		case ABDAY_3:
#endif
#ifdef ABDAY_4
		case ABDAY_4:
#endif
#ifdef ABDAY_5
		case ABDAY_5:
#endif
#ifdef ABDAY_6
		case ABDAY_6:
#endif
#ifdef ABDAY_7
		case ABDAY_7:
#endif
#ifdef DAY_1
		case DAY_1:
#endif
#ifdef DAY_2
		case DAY_2:
#endif
#ifdef DAY_3
		case DAY_3:
#endif
#ifdef DAY_4
		case DAY_4:
#endif
#ifdef DAY_5
		case DAY_5:
#endif
#ifdef DAY_6
		case DAY_6:
#endif
#ifdef DAY_7
		case DAY_7:
#endif
#ifdef ABMON_1
		case ABMON_1:
#endif
#ifdef ABMON_2
		case ABMON_2:
#endif
#ifdef ABMON_3
		case ABMON_3:
#endif
#ifdef ABMON_4
		case ABMON_4:
#endif
#ifdef ABMON_5
		case ABMON_5:
#endif
#ifdef ABMON_6
		case ABMON_6:
#endif
#ifdef ABMON_7
		case ABMON_7:
#endif
#ifdef ABMON_8
		case ABMON_8:
#endif
#ifdef ABMON_9
		case ABMON_9:
#endif
#ifdef ABMON_10
		case ABMON_10:
#endif
#ifdef ABMON_11
		case ABMON_11:
#endif
#ifdef ABMON_12
		case ABMON_12:
#endif
#ifdef MON_1
		case MON_1:
#endif
#ifdef MON_2
		case MON_2:
#endif
#ifdef MON_3
		case MON_3:
#endif
#ifdef MON_4
		case MON_4:
#endif
#ifdef MON_5
		case MON_5:
#endif
#ifdef MON_6
		case MON_6:
#endif
#ifdef MON_7
		case MON_7:
#endif
#ifdef MON_8
		case MON_8:
#endif
#ifdef MON_9
		case MON_9:
#endif
#ifdef MON_10
		case MON_10:
#endif
#ifdef MON_11
		case MON_11:
#endif
#ifdef MON_12
		case MON_12:
#endif
#ifdef AM_STR
		case AM_STR:
#endif
#ifdef PM_STR
		case PM_STR:
#endif
#ifdef D_T_FMT
		case D_T_FMT:
#endif
#ifdef D_FMT
		case D_FMT:
#endif
#ifdef T_FMT
		case T_FMT:
#endif
#ifdef T_FMT_AMPM
		case T_FMT_AMPM:
#endif
#ifdef ERA
		case ERA:
#endif
#ifdef ERA_YEAR
		case ERA_YEAR:
#endif
#ifdef ERA_D_T_FMT
		case ERA_D_T_FMT:
#endif
#ifdef ERA_D_FMT
		case ERA_D_FMT:
#endif
#ifdef ERA_T_FMT
		case ERA_T_FMT:
#endif
#ifdef ALT_DIGITS
		case ALT_DIGITS:
#endif
#ifdef INT_CURR_SYMBOL
		case INT_CURR_SYMBOL:
#endif
#ifdef CURRENCY_SYMBOL
		case CURRENCY_SYMBOL:
#endif
#ifdef CRNCYSTR
		case CRNCYSTR:
#endif
#ifdef MON_DECIMAL_POINT
		case MON_DECIMAL_POINT:
#endif
#ifdef MON_THOUSANDS_SEP
		case MON_THOUSANDS_SEP:
#endif
#ifdef MON_GROUPING
		case MON_GROUPING:
#endif
#ifdef POSITIVE_SIGN
		case POSITIVE_SIGN:
#endif
#ifdef NEGATIVE_SIGN
		case NEGATIVE_SIGN:
#endif
#ifdef INT_FRAC_DIGITS
		case INT_FRAC_DIGITS:
#endif
#ifdef FRAC_DIGITS
		case FRAC_DIGITS:
#endif
#ifdef P_CS_PRECEDES
		case P_CS_PRECEDES:
#endif
#ifdef P_SEP_BY_SPACE
		case P_SEP_BY_SPACE:
#endif
#ifdef N_CS_PRECEDES
		case N_CS_PRECEDES:
#endif
#ifdef N_SEP_BY_SPACE
		case N_SEP_BY_SPACE:
#endif
#ifdef P_SIGN_POSN
		case P_SIGN_POSN:
#endif
#ifdef N_SIGN_POSN
		case N_SIGN_POSN:
#endif
#ifdef DECIMAL_POINT
		case DECIMAL_POINT:
#elif defined(RADIXCHAR)
		case RADIXCHAR:
#endif
#ifdef THOUSANDS_SEP
		case THOUSANDS_SEP:
#elif defined(THOUSEP)
		case THOUSEP:
#endif
#ifdef GROUPING
		case GROUPING:
#endif
#ifdef YESEXPR
		case YESEXPR:
#endif
#ifdef NOEXPR
		case NOEXPR:
#endif
#ifdef YESSTR
		case YESSTR:
#endif
#ifdef NOSTR
		case NOSTR:
#endif
#ifdef CODESET
		case CODESET:
#endif
		return iItem == (sxi64)(int)iItem;
	default:
		return 0;
	}
}
/*
 * string|false nl_langinfo(int $item)
 */
PH7_PRIVATE int PH7_builtin_nl_langinfo(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	sxi64 iItem = nArg > 0 ? ph7_value_to_int64(apArg[0]) : 0;
	const char *zValue;
	if( !LanginfoItemKnown(iItem) ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Item '%qd' is not valid",iItem);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zValue = nl_langinfo((nl_item)iItem);
	if( zValue == 0 ){
		ph7_result_bool(pCtx,0);
	}else{
		ph7_result_string(pCtx,zValue,-1);
	}
	return PH7_OK;
}
/* php's registration order: the stub's, which is the C library's item order. */
static const struct {
	const char *zName;
	sxi64 iValue;
} aLanginfoConst[] = {
#ifdef ABDAY_1
	{ "ABDAY_1", (sxi64)ABDAY_1 },
#endif
#ifdef ABDAY_2
	{ "ABDAY_2", (sxi64)ABDAY_2 },
#endif
#ifdef ABDAY_3
	{ "ABDAY_3", (sxi64)ABDAY_3 },
#endif
#ifdef ABDAY_4
	{ "ABDAY_4", (sxi64)ABDAY_4 },
#endif
#ifdef ABDAY_5
	{ "ABDAY_5", (sxi64)ABDAY_5 },
#endif
#ifdef ABDAY_6
	{ "ABDAY_6", (sxi64)ABDAY_6 },
#endif
#ifdef ABDAY_7
	{ "ABDAY_7", (sxi64)ABDAY_7 },
#endif
#ifdef DAY_1
	{ "DAY_1", (sxi64)DAY_1 },
#endif
#ifdef DAY_2
	{ "DAY_2", (sxi64)DAY_2 },
#endif
#ifdef DAY_3
	{ "DAY_3", (sxi64)DAY_3 },
#endif
#ifdef DAY_4
	{ "DAY_4", (sxi64)DAY_4 },
#endif
#ifdef DAY_5
	{ "DAY_5", (sxi64)DAY_5 },
#endif
#ifdef DAY_6
	{ "DAY_6", (sxi64)DAY_6 },
#endif
#ifdef DAY_7
	{ "DAY_7", (sxi64)DAY_7 },
#endif
#ifdef ABMON_1
	{ "ABMON_1", (sxi64)ABMON_1 },
#endif
#ifdef ABMON_2
	{ "ABMON_2", (sxi64)ABMON_2 },
#endif
#ifdef ABMON_3
	{ "ABMON_3", (sxi64)ABMON_3 },
#endif
#ifdef ABMON_4
	{ "ABMON_4", (sxi64)ABMON_4 },
#endif
#ifdef ABMON_5
	{ "ABMON_5", (sxi64)ABMON_5 },
#endif
#ifdef ABMON_6
	{ "ABMON_6", (sxi64)ABMON_6 },
#endif
#ifdef ABMON_7
	{ "ABMON_7", (sxi64)ABMON_7 },
#endif
#ifdef ABMON_8
	{ "ABMON_8", (sxi64)ABMON_8 },
#endif
#ifdef ABMON_9
	{ "ABMON_9", (sxi64)ABMON_9 },
#endif
#ifdef ABMON_10
	{ "ABMON_10", (sxi64)ABMON_10 },
#endif
#ifdef ABMON_11
	{ "ABMON_11", (sxi64)ABMON_11 },
#endif
#ifdef ABMON_12
	{ "ABMON_12", (sxi64)ABMON_12 },
#endif
#ifdef MON_1
	{ "MON_1", (sxi64)MON_1 },
#endif
#ifdef MON_2
	{ "MON_2", (sxi64)MON_2 },
#endif
#ifdef MON_3
	{ "MON_3", (sxi64)MON_3 },
#endif
#ifdef MON_4
	{ "MON_4", (sxi64)MON_4 },
#endif
#ifdef MON_5
	{ "MON_5", (sxi64)MON_5 },
#endif
#ifdef MON_6
	{ "MON_6", (sxi64)MON_6 },
#endif
#ifdef MON_7
	{ "MON_7", (sxi64)MON_7 },
#endif
#ifdef MON_8
	{ "MON_8", (sxi64)MON_8 },
#endif
#ifdef MON_9
	{ "MON_9", (sxi64)MON_9 },
#endif
#ifdef MON_10
	{ "MON_10", (sxi64)MON_10 },
#endif
#ifdef MON_11
	{ "MON_11", (sxi64)MON_11 },
#endif
#ifdef MON_12
	{ "MON_12", (sxi64)MON_12 },
#endif
#ifdef AM_STR
	{ "AM_STR", (sxi64)AM_STR },
#endif
#ifdef PM_STR
	{ "PM_STR", (sxi64)PM_STR },
#endif
#ifdef D_T_FMT
	{ "D_T_FMT", (sxi64)D_T_FMT },
#endif
#ifdef D_FMT
	{ "D_FMT", (sxi64)D_FMT },
#endif
#ifdef T_FMT
	{ "T_FMT", (sxi64)T_FMT },
#endif
#ifdef T_FMT_AMPM
	{ "T_FMT_AMPM", (sxi64)T_FMT_AMPM },
#endif
#ifdef ERA
	{ "ERA", (sxi64)ERA },
#endif
#ifdef ERA_YEAR
	{ "ERA_YEAR", (sxi64)ERA_YEAR },
#endif
#ifdef ERA_D_T_FMT
	{ "ERA_D_T_FMT", (sxi64)ERA_D_T_FMT },
#endif
#ifdef ERA_D_FMT
	{ "ERA_D_FMT", (sxi64)ERA_D_FMT },
#endif
#ifdef ERA_T_FMT
	{ "ERA_T_FMT", (sxi64)ERA_T_FMT },
#endif
#ifdef ALT_DIGITS
	{ "ALT_DIGITS", (sxi64)ALT_DIGITS },
#endif
#ifdef INT_CURR_SYMBOL
	{ "INT_CURR_SYMBOL", (sxi64)INT_CURR_SYMBOL },
#endif
#ifdef CURRENCY_SYMBOL
	{ "CURRENCY_SYMBOL", (sxi64)CURRENCY_SYMBOL },
#endif
#ifdef CRNCYSTR
	{ "CRNCYSTR", (sxi64)CRNCYSTR },
#endif
#ifdef MON_DECIMAL_POINT
	{ "MON_DECIMAL_POINT", (sxi64)MON_DECIMAL_POINT },
#endif
#ifdef MON_THOUSANDS_SEP
	{ "MON_THOUSANDS_SEP", (sxi64)MON_THOUSANDS_SEP },
#endif
#ifdef MON_GROUPING
	{ "MON_GROUPING", (sxi64)MON_GROUPING },
#endif
#ifdef POSITIVE_SIGN
	{ "POSITIVE_SIGN", (sxi64)POSITIVE_SIGN },
#endif
#ifdef NEGATIVE_SIGN
	{ "NEGATIVE_SIGN", (sxi64)NEGATIVE_SIGN },
#endif
#ifdef INT_FRAC_DIGITS
	{ "INT_FRAC_DIGITS", (sxi64)INT_FRAC_DIGITS },
#endif
#ifdef FRAC_DIGITS
	{ "FRAC_DIGITS", (sxi64)FRAC_DIGITS },
#endif
#ifdef P_CS_PRECEDES
	{ "P_CS_PRECEDES", (sxi64)P_CS_PRECEDES },
#endif
#ifdef P_SEP_BY_SPACE
	{ "P_SEP_BY_SPACE", (sxi64)P_SEP_BY_SPACE },
#endif
#ifdef N_CS_PRECEDES
	{ "N_CS_PRECEDES", (sxi64)N_CS_PRECEDES },
#endif
#ifdef N_SEP_BY_SPACE
	{ "N_SEP_BY_SPACE", (sxi64)N_SEP_BY_SPACE },
#endif
#ifdef P_SIGN_POSN
	{ "P_SIGN_POSN", (sxi64)P_SIGN_POSN },
#endif
#ifdef N_SIGN_POSN
	{ "N_SIGN_POSN", (sxi64)N_SIGN_POSN },
#endif
#ifdef DECIMAL_POINT
	{ "DECIMAL_POINT", (sxi64)DECIMAL_POINT },
#endif
#ifdef RADIXCHAR
	{ "RADIXCHAR", (sxi64)RADIXCHAR },
#endif
#ifdef THOUSANDS_SEP
	{ "THOUSANDS_SEP", (sxi64)THOUSANDS_SEP },
#endif
#ifdef THOUSEP
	{ "THOUSEP", (sxi64)THOUSEP },
#endif
#ifdef GROUPING
	{ "GROUPING", (sxi64)GROUPING },
#endif
#ifdef YESEXPR
	{ "YESEXPR", (sxi64)YESEXPR },
#endif
#ifdef NOEXPR
	{ "NOEXPR", (sxi64)NOEXPR },
#endif
#ifdef YESSTR
	{ "YESSTR", (sxi64)YESSTR },
#endif
#ifdef NOSTR
	{ "NOSTR", (sxi64)NOSTR },
#endif
#ifdef CODESET
	{ "CODESET", (sxi64)CODESET },
#endif
};
static void LanginfoConstExpand(ph7_value *pVal,void *pUserData)
{
	const sxi64 *pValue = (const sxi64 *)pUserData;
	ph7_value_int64(pVal,*pValue);
}
PH7_PRIVATE void PH7_RegisterLanginfoConstants(ph7_vm *pVm)
{
	sxu32 n;
	for( n = 0 ; n < SX_ARRAYSIZE(aLanginfoConst) ; ++n ){
		ph7_create_constant(&(*pVm),aLanginfoConst[n].zName,LanginfoConstExpand,
			(void *)&aLanginfoConst[n].iValue);
	}
}
#else
PH7_PRIVATE void PH7_RegisterLanginfoConstants(ph7_vm *pVm)
{
	SXUNUSED(pVm);
}
#endif
