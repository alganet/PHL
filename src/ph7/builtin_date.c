/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
#ifndef PH7_DISABLE_BUILTIN_FUNC
/*
 * Date/Time functions
 * Status:
 *    Devel.
 */
#include <time.h>
#include <math.h>
/* Civil-date helpers (defined with the DateTime layer below) */
#ifdef __WINNT__
#ifdef _MSC_VER
#if _MSC_VER >= 1400 /* Visual Studio 2005 and up */
#pragma warning(disable:4996) /* _CRT_SECURE_NO_WARNINGS */
#endif
#endif
#endif
#ifdef __WINNT__
/* GetSystemTime() */
#include <Windows.h>
/* GetProcessMemoryInfo(), for getrusage() */
#include <psapi.h>
#ifdef _WIN32_WCE
/* SPDX-SnippetBegin */
/* SPDX-SnippetCopyrightText: D. Richard Hipp and the SQLite authors <https://sqlite.org/> */
/* SPDX-License-Identifier: blessing */
/*
** WindowsCE does not have a localtime() function.  So create a
** substitute.
** Taken from the SQLite3 source tree.
** Status: Public domain
*/
struct tm *__cdecl localtime(const time_t *t)
{
  static struct tm y;
  FILETIME uTm, lTm;
  SYSTEMTIME pTm;
  ph7_int64 t64;
  t64 = *t;
  t64 = (t64 + 11644473600)*10000000;
  uTm.dwLowDateTime = (DWORD)(t64 & 0xFFFFFFFF);
  uTm.dwHighDateTime= (DWORD)(t64 >> 32);
  FileTimeToLocalFileTime(&uTm,&lTm);
  FileTimeToSystemTime(&lTm,&pTm);
  y.tm_year = pTm.wYear - 1900;
  y.tm_mon = pTm.wMonth - 1;
  y.tm_wday = pTm.wDayOfWeek;
  y.tm_mday = pTm.wDay;
  y.tm_hour = pTm.wHour;
  y.tm_min = pTm.wMinute;
  y.tm_sec = pTm.wSecond;
  return &y;
}
/* SPDX-SnippetEnd */
#endif /*_WIN32_WCE */
#elif defined(__UNIXES__)
#include <sys/time.h>
#include <sys/resource.h>
#endif /* __WINNT__*/
/*
 * Resolve the current wall-clock time (epoch seconds + sub-second microseconds).
 *
 * An embedder may override the platform clock via PH7_CONFIG_CLOCK (e.g. the
 * ESP32 port routes this through esp_timer); when no hook is registered we use
 * gettimeofday() on Unix and fall back to a second-resolution time() elsewhere.
 * Centralising this here gives microtime()/gettimeofday() a single sub-second
 * source instead of the old nonsensical `tt % SX_USEC_PER_SEC` off-Unix path.
 */
static void DateNow(ph7_vm *pVm,sytime *pOut)
{
	if( pVm && pVm->pEngine->xConf.xClock ){
		ph7_int64 sec = 0,usec = 0;
		if( pVm->pEngine->xConf.xClock(pVm->pEngine->xConf.pClockData,&sec,&usec) == PH7_OK ){
			pOut->tm_sec  = (long)sec;
			pOut->tm_usec = (long)usec;
			return;
		}
	}
#if defined(__UNIXES__)
	{
		struct timeval tv;
		gettimeofday(&tv,0);
		pOut->tm_sec  = (long)tv.tv_sec;
		pOut->tm_usec = (long)tv.tv_usec;
	}
#elif defined(__WINNT__)
	{
		/* FILETIME is 100-ns ticks since 1601-01-01 UTC; convert to the Unix
		 * epoch with microsecond resolution (GetSystemTime() only carries
		 * milliseconds, and time() has no sub-second part at all).
		 *
		 * GetSystemTimeAsFileTime is a FILETIME with the timer-interrupt's
		 * granularity behind it -- about 15.6ms by default -- so it does not
		 * carry microseconds at all, whatever its unit says. php reads the
		 * PRECISE call where the system has one (Windows 8 and up) for exactly
		 * this reason, and resolves it at run time so an older system still
		 * links; without it `uniqid()` answers the same id for every call inside
		 * one timer tick, and microtime() has three useful digits. */
		static void (WINAPI *xPrecise)(LPFILETIME) = 0;
		static int bPreciseResolved = 0;
		FILETIME ft;
		ph7_int64 t;
		if( !bPreciseResolved ){
			HMODULE hKernel = GetModuleHandleA("kernel32.dll");
			if( hKernel ){
				xPrecise = (void (WINAPI *)(LPFILETIME))(void *)
					GetProcAddress(hKernel,"GetSystemTimePreciseAsFileTime");
			}
			bPreciseResolved = 1;
		}
		if( xPrecise ){
			xPrecise(&ft);
		}else{
			GetSystemTimeAsFileTime(&ft);
		}
		t  = (ph7_int64)ft.dwHighDateTime << 32;
		t += ft.dwLowDateTime;
		t -= 116444736000000000LL; /* 100-ns ticks between 1601 and 1970 */
		pOut->tm_sec  = (long)(t / 10000000);
		pOut->tm_usec = (long)((t % 10000000) / 10);
	}
#else
	{
		time_t tt;
		time(&tt);
		pOut->tm_sec  = (long)tt;
		pOut->tm_usec = 0; /* no sub-second source; embedders supply one via PH7_CONFIG_CLOCK */
	}
#endif /* __UNIXES__ */
}
/*
 * ...and the same clock for a caller outside this file. php reads it in exactly
 * two places that matter to a script: the date surface, and uniqid(), whose
 * whole value is `%08x%05x` of these two numbers.
 */
PH7_PRIVATE void PH7_VmClockNow(ph7_vm *pVm,ph7_int64 *pSec,ph7_int64 *pUsec)
{
	sytime sNow;
	sNow.tm_sec = 0;
	sNow.tm_usec = 0;
	DateNow(pVm,&sNow);
	if( pSec ){
		*pSec = (ph7_int64)sNow.tm_sec;
	}
	if( pUsec ){
		*pUsec = (ph7_int64)sNow.tm_usec;
	}
}

/*
 * The current moment as the DateTime layer wants it: epoch seconds plus the
 * MICROSECONDS beside them.
 *
 * php's date classes take their base moment from the same clock microtime()
 * reads, sub-second part included -- `new DateTime()` carries the microseconds
 * of the instant it was built, which is what makes `$a->diff($b)->f` mean
 * anything for two moments a program measured. The parse layer used to read
 * `time(0)` directly, so every one of them was born on a whole second and every
 * such diff answered 0.0. Routing them through DateNow() also hands the date
 * classes the PH7_CONFIG_CLOCK hook the procedural half already had.
 */
PH7_PRIVATE void DtNowUs(ph7_vm *pVm,sxi64 *piSec,int *puSec)
{
	sytime sNow;
	DateNow(pVm,&sNow);
	if( piSec ){
		*piSec = (sxi64)sNow.tm_sec;
	}
	if( puSec ){
		*puSec = (int)sNow.tm_usec;
	}
}
/*
 * Break a Unix timestamp (or the current time) down into a Sytm the way the
 * DateTime layer does: PHL's own civil arithmetic, not the platform's gmtime().
 *
 * gmtime() keeps its year in an `int` and simply FAILS past it, and the five
 * procedural doors below then formatted the CURRENT time instead -- so
 * `date('Y', PHP_INT_MAX)` read today's year here where php reads
 * 292277026596. The engine has no tz database (date_default_timezone_set()
 * takes UTC/GMT only), so date() and gmdate() share this UTC breakdown exactly
 * as they already did through gmtime().
 */
static void DtSytmOfTimestamp(ph7_vm *pVm,sxi64 iTs,Sytm *pOut)
{
	/* A NULL tm_zone is what the date()-family fills mean by "the script's
	 * default timezone" -- DateFormat's 'e'/'T' read pVm->zDefTz through it,
	 * so naming the zone here would pin every one of them to UTC. */
	int iTz = DtDefaultTzIndex(pVm);
	int bDst = 0,nAbbr = 0;
	const char *zAbbr = 0;
	sxi32 iOff = DtTzOffsetOf(iTz,0,iTs,&bDst,&zAbbr,&nAbbr);
	DtFillSytm(iTs,iOff,0,pOut);
	/* A DATABASE default carries what a fixed one cannot: an offset that
	 * depends on the instant, the ABBREVIATION `T` prints there ("CEST", not
	 * the identifier), and the flag `I` prints. With a fixed default all three
	 * are the zero this always filled and every door answers as it did. */
	pOut->tm_isdst = bDst;
	pOut->tm_abbr = zAbbr;
	pOut->tm_nabbr = nAbbr;
}
/*
 * php's error-log timestamp, the `[d-M-Y H:i:s e] ` prefix php's own logger
 * writes in front of every line it appends to the `error_log` destination.
 *
 * It lives here because the zone token is `e`, the timezone IDENTIFIER, and
 * that is the script's current default -- `date.timezone`, or whatever
 * date_default_timezone_set() moved it to since. The breakdown is the one the
 * date() family takes, so a log line and a `date()` call in the same script
 * never disagree about what time it is. Nothing is appended after the prefix:
 * the caller owns the message and the newline.
 */
PH7_PRIVATE void PH7_VmLogTimestamp(ph7_vm *pVm,SyBlob *pOut)
{
	const char *zMon;
	Sytm sTm;
	time_t t;
	time(&t);
	DtSytmOfTimestamp(pVm,(sxi64)t,&sTm);
	zMon = SyTimeGetMonth(sTm.tm_mon);
	SyBlobFormat(pOut,"[%02d-%.3s-%04d %02d:%02d:%02d %.*s] ",
		sTm.tm_mday,zMon,sTm.tm_year,sTm.tm_hour,sTm.tm_min,sTm.tm_sec,
		(int)pVm->nDefTz,pVm->zDefTz);
}
/*
 * The same breakdown for the gm* doors, which are UTC whatever the script's
 * default zone is -- and whose zone FIELDS are not the default's either. php
 * names the zone `UTC` there and abbreviates it `GMT`, so `gmdate('e T')` is
 * "UTC GMT" under every default; PHL answered "UTC UTC" because the abbreviation
 * came from uppercasing the name, and would now have answered the default zone
 * outright if these shared the door above.
 */
static void DtSytmOfTimestampUtc(sxi64 iTs,Sytm *pOut)
{
	static char zUtc[] = "UTC";
	DtFillSytm(iTs,0,zUtc,pOut);
	pOut->tm_abbr = "GMT";
	pOut->tm_nabbr = 3;
}
 /*
  * int64 time(void)
  *  Current Unix timestamp
  * Parameters
  *  None.
  * Return
  *  Returns the current time measured in the number of seconds
  *  since the Unix Epoch (January 1 1970 00:00:00 GMT).
  */
PH7_PRIVATE int PH7_builtin_time(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	time_t tt;
	SXUNUSED(nArg); /* cc warning */
	SXUNUSED(apArg);
	/* Extract the current time */
	time(&tt);
	/* Return as 64-bit integer */
	ph7_result_int64(pCtx,(ph7_int64)tt);
	return  PH7_OK;
}
/*
 * bool time_sleep_until(float $timestamp)
 *  Sleep until a moment on the same clock microtime() reads. php refuses a target
 *  outside 0 .. UINT64_MAX/1e9 seconds (NaN included) with an argument ValueError,
 *  and one already past with a warning and false.
 */
PH7_PRIVATE int PH7_builtin_time_sleep_until(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const double dTop = (double)(((sxu64)0xFFFFFFFFFFFFFFFFULL) / 1000000000ULL);
	double dTarget;
	sytime sNow;
	sxu64 nTarget,nNow;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	dTarget = ph7_value_to_double(apArg[0]);
	DateNow(pCtx->pVm,&sNow);
	if( !(dTarget >= 0 && dTarget <= dTop) ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"time_sleep_until(): Argument #1 ($timestamp) must be between 0 and 18446744073");
	}
	nTarget = (sxu64)(dTarget * 1000000000.0);
	nNow = (sxu64)sNow.tm_sec * 1000000000ULL + (sxu64)sNow.tm_usec * 1000ULL;
	if( nTarget < nNow ){
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,
			"Argument #1 ($timestamp) must be greater than or equal to the current time");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	PH7_VfsSleepMicro(pCtx->pVm->pEngine->pVfs,((nTarget - nNow) + 999) / 1000);
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/*
  * string/float microtime([ bool $get_as_float = false ])
  *  microtime() returns the current Unix timestamp with microseconds.
  * Parameters
  *  $get_as_float
  *   If used and set to TRUE, microtime() will return a float instead of a string
  *   as described in the return values section below.
  * Return
  *  By default, microtime() returns a string in the form "msec sec", where sec
  *  is the current time measured in the number of seconds since the Unix
  *  epoch (0:00:00 January 1, 1970 GMT), and msec is the number of microseconds
  *  that have elapsed since sec expressed in seconds.
  *  If get_as_float is set to TRUE, then microtime() returns a float, which represents
  *  the current time in seconds since the Unix epoch accurate to the nearest microsecond.
  */
PH7_PRIVATE int PH7_builtin_microtime(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int bFloat = 0;
	sytime sTime;
	DateNow(pCtx->pVm,&sTime);
	if( nArg > 0 ){
		bFloat = ph7_value_to_bool(apArg[0]);
	}
	if( bFloat ){
		/* Return as float: seconds accurate to the nearest microsecond */
		ph7_result_double(pCtx,(double)sTime.tm_sec + (double)sTime.tm_usec/(double)SX_USEC_PER_SEC);
	}else{
		/* Return PHP's "msec sec" form: the sub-second part as fractional
		 * seconds to 8 decimals, e.g. "0.50667100 1700000000". tm_usec is in
		 * microseconds (0..999999), so scaling by 100 yields the 8-digit
		 * fraction — matching PHP's "%.8F" output exactly. */
		ph7_result_string_format(pCtx,"0.%08ld %ld",sTime.tm_usec*100,sTime.tm_sec);
	}
	return PH7_OK;
}
/*
 * array|false getrusage(int $mode = 0)
 *
 * php's seventeen `getrusage(2)` fields, in php's own key ORDER (which is the
 * struct's reverse -- the two time pairs last, each with its microseconds before
 * its seconds). $mode 1 asks for RUSAGE_CHILDREN; php answers `false` for any
 * other non-zero value.
 *
 * PHPUnit's telemetry calls it for every event it emits, so without it PHPUnit 13
 * does not start at all -- `An error occurred inside PHPUnit. Call to undefined
 * function getrusage()`, before a single test runs.
 *
 * php's Windows build has its own getrusage() and keys for only the SIX fields
 * it fills: the page-fault count, the peak working set in KiB and the two
 * CPU-time pairs. RUSAGE_CHILDREN is the same number as RUSAGE_THREAD there, so
 * $mode 1 answers the calling thread's times (and 0 for the other two).
 */
PH7_PRIVATE int PH7_builtin_getrusage(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_value *pArray,*pVal;
	int iMode = 0;
	/* php's key order, and the field each one carries. */
	ph7_int64 aVal[17];
	static const char *const azKey[17] = {
		"ru_oublock","ru_inblock","ru_msgsnd","ru_msgrcv","ru_maxrss","ru_ixrss",
		"ru_idrss","ru_minflt","ru_majflt","ru_nsignals","ru_nvcsw","ru_nivcsw",
		"ru_nswap","ru_utime.tv_usec","ru_utime.tv_sec","ru_stime.tv_usec",
		"ru_stime.tv_sec"
	};
	int i;
	if( nArg > 0 ){
		iMode = (int)PH7_ValueToIntSat(apArg[0]);
	}
	/* php asks the OS for RUSAGE_CHILDREN on 1 and RUSAGE_SELF on everything else
	 * -- there is no refusal for an out-of-range mode, it simply is not 1. */
	for( i = 0 ; i < 17 ; i++ ){
		aVal[i] = 0;
	}
#if defined(__UNIXES__)
	{
		struct rusage sUsage;
		if( getrusage(iMode == 1 ? RUSAGE_CHILDREN : RUSAGE_SELF,&sUsage) == 0 ){
			aVal[0]  = (ph7_int64)sUsage.ru_oublock;
			aVal[1]  = (ph7_int64)sUsage.ru_inblock;
			aVal[2]  = (ph7_int64)sUsage.ru_msgsnd;
			aVal[3]  = (ph7_int64)sUsage.ru_msgrcv;
			aVal[4]  = (ph7_int64)sUsage.ru_maxrss;
			aVal[5]  = (ph7_int64)sUsage.ru_ixrss;
			aVal[6]  = (ph7_int64)sUsage.ru_idrss;
			aVal[7]  = (ph7_int64)sUsage.ru_minflt;
			aVal[8]  = (ph7_int64)sUsage.ru_majflt;
			aVal[9]  = (ph7_int64)sUsage.ru_nsignals;
			aVal[10] = (ph7_int64)sUsage.ru_nvcsw;
			aVal[11] = (ph7_int64)sUsage.ru_nivcsw;
			aVal[12] = (ph7_int64)sUsage.ru_nswap;
			aVal[13] = (ph7_int64)sUsage.ru_utime.tv_usec;
			aVal[14] = (ph7_int64)sUsage.ru_utime.tv_sec;
			aVal[15] = (ph7_int64)sUsage.ru_stime.tv_usec;
			aVal[16] = (ph7_int64)sUsage.ru_stime.tv_sec;
		}
	}
#elif defined(__WINNT__)
	{
		FILETIME sCreate,sExit,sKernel,sUser;
		BOOL bOk;
		if( iMode == 1 ){
			bOk = GetThreadTimes(GetCurrentThread(),&sCreate,&sExit,&sKernel,&sUser);
		}else{
			PROCESS_MEMORY_COUNTERS sMem = {0};
			bOk = GetProcessTimes(GetCurrentProcess(),&sCreate,&sExit,&sKernel,&sUser)
			   && GetProcessMemoryInfo(GetCurrentProcess(),&sMem,sizeof(sMem));
			if( bOk ){
				aVal[4] = (ph7_int64)(sMem.PeakWorkingSetSize / 1024);
				aVal[8] = (ph7_int64)sMem.PageFaultCount;
			}
		}
		if( !bOk ){
			/* php's own getrusage() failed, and php answers false. */
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		{
			/* Both are 100-nanosecond counts since the process started. */
			ULONGLONG uUser = ((ULONGLONG)sUser.dwHighDateTime << 32) | sUser.dwLowDateTime;
			ULONGLONG uKern = ((ULONGLONG)sKernel.dwHighDateTime << 32) | sKernel.dwLowDateTime;
			aVal[13] = (ph7_int64)((uUser / 10) % 1000000);
			aVal[14] = (ph7_int64)(uUser / 10000000);
			aVal[15] = (ph7_int64)((uKern / 10) % 1000000);
			aVal[16] = (ph7_int64)(uKern / 10000000);
		}
	}
#endif
	pArray = ph7_context_new_array(pCtx);
	pVal = ph7_context_new_scalar(pCtx);
	if( pArray == 0 || pVal == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
#if defined(__WINNT__)
	{
		/* Only the six keys php's Windows build has, in its order. */
		static const int aWin[6] = { 8, 4, 13, 14, 15, 16 };
		for( i = 0 ; i < 6 ; i++ ){
			ph7_value_int64(pVal,aVal[aWin[i]]);
			ph7_array_add_strkey_elem(pArray,azKey[aWin[i]],pVal);
		}
	}
#else
	for( i = 0 ; i < 17 ; i++ ){
		ph7_value_int64(pVal,aVal[i]);
		ph7_array_add_strkey_elem(pArray,azKey[i],pVal);
	}
#endif
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * array|int hrtime(bool $as_number = false)
 *  The system's high-resolution time, counted from an arbitrary monotonic
 *  point in nanoseconds. Returns [seconds, nanoseconds] by default, or the
 *  total nanoseconds as an int when $as_number is true.
 */
PH7_PRIVATE int PH7_builtin_hrtime(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_int64 sec = 0,nsec = 0;
	int bAsNumber = 0;
	if( nArg > 0 ){
		bAsNumber = ph7_value_to_bool(apArg[0]);
	}
#if defined(CLOCK_MONOTONIC)
	{
		struct timespec ts;
		if( clock_gettime(CLOCK_MONOTONIC,&ts) == 0 ){
			sec  = (ph7_int64)ts.tv_sec;
			nsec = (ph7_int64)ts.tv_nsec;
		}
	}
#else
	{
		/* No monotonic clock available: fall back to the wall-clock microsecond
		 * source (embedder clock / gettimeofday). Coarser and not strictly
		 * monotonic, but keeps hrtime() usable off-Unix. */
		sytime sTime;
		DateNow(pCtx->pVm,&sTime);
		sec  = (ph7_int64)sTime.tm_sec;
		nsec = (ph7_int64)sTime.tm_usec * 1000;
	}
#endif
	if( bAsNumber ){
		ph7_result_int64(pCtx,sec * 1000000000LL + nsec);
	}else{
		ph7_value *pValue,*pArray;
		pArray = ph7_context_new_array(pCtx);
		pValue = ph7_context_new_scalar(pCtx);
		if( pArray == 0 || pValue == 0 ){
			ph7_result_null(pCtx);
			return PH7_OK;
		}
		ph7_value_int64(pValue,sec);
		ph7_array_add_elem(pArray,0/* Automatic index */,pValue);
		ph7_value_int64(pValue,nsec);
		ph7_array_add_elem(pArray,0/* Automatic index */,pValue);
		ph7_result_value(pCtx,pArray);
		ph7_context_release_value(pCtx,pValue);
		ph7_context_release_value(pCtx,pArray);
	}
	return PH7_OK;
}
/*
 * array getdate ([ int $timestamp = time() ])
 *  Returns an associative array containing the date information
 *  of the timestamp, or the current local time if no timestamp is given.
 * Parameter
 *  $timestamp: The optional timestamp parameter is an integer Unix timestamp
 *     that defaults to the current local time if a timestamp is not given.
 *     In other words, it defaults to the value of time().
 * Returns
 *  Returns an associative array of information related to the timestamp.
 */
PH7_PRIVATE int PH7_builtin_getdate(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_value *pValue,*pArray;
	Sytm sTm;
	time_t t;
	if( nArg < 1 || !ph7_value_is_int(apArg[0]) ){
		time(&t);
	}else{
		/* Use the given timestamp */
		t = (time_t)ph7_value_to_int64(apArg[0]);
	}
	DtSytmOfTimestamp(pCtx->pVm,(sxi64)t,&sTm);
	/* Element value */
	pValue = ph7_context_new_scalar(pCtx);
	if( pValue == 0 ){
		/* Return NULL */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* Create a new array */
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		/* Return NULL */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* Fill the array */
	/* Seconds */
	ph7_value_int(pValue,sTm.tm_sec);
	ph7_array_add_strkey_elem(pArray,"seconds",pValue);
	/* Minutes */
	ph7_value_int(pValue,sTm.tm_min);
	ph7_array_add_strkey_elem(pArray,"minutes",pValue);
	/* Hours */
	ph7_value_int(pValue,sTm.tm_hour);
	ph7_array_add_strkey_elem(pArray,"hours",pValue);
	/* mday */
	ph7_value_int(pValue,sTm.tm_mday);
	ph7_array_add_strkey_elem(pArray,"mday",pValue);
	/* wday */
	ph7_value_int(pValue,sTm.tm_wday);
	ph7_array_add_strkey_elem(pArray,"wday",pValue);
	/* mon */
	ph7_value_int(pValue,sTm.tm_mon+1);
	ph7_array_add_strkey_elem(pArray,"mon",pValue);
	/* year */
	ph7_value_int64(pValue,sTm.tm_year);
	ph7_array_add_strkey_elem(pArray,"year",pValue);
	/* yday */
	ph7_value_int(pValue,sTm.tm_yday);
	ph7_array_add_strkey_elem(pArray,"yday",pValue);
	/* Weekday [i.e: Monday,Tuesday,...] */
	ph7_value_string(pValue,SyTimeGetDay(sTm.tm_wday),-1);
	ph7_array_add_strkey_elem(pArray,"weekday",pValue);
	/* Reset the string cursor */
	ph7_value_reset_string_cursor(pValue);
	/* Month [i.e: January,February,...] */
	ph7_value_string(pValue,SyTimeGetMonth(sTm.tm_mon),-1);
	ph7_array_add_strkey_elem(pArray,"month",pValue);
	/* php's eleventh entry, keyed by the INTEGER 0 and written last: the
	 * timestamp the other ten were derived from. It was missing, so the
	 * documented `$g[0]` read as an Undefined array key. */
	ph7_value_int64(pValue,(ph7_int64)t);
	ph7_array_add_elem(pArray,0/* Automatic index */,pValue);
	/* Return the freshly created array */
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * mixed gettimeofday([ bool $return_float = false ] )
 *  Returns an associative array containing the data returned from the system call.
 * Parameters
 *  $return_float
 *   When set to TRUE, a float instead of an array is returned.
 * Return
 *  By default an array is returned. If return_float is set, then
 *  a float is returned.
 */
PH7_PRIVATE int PH7_builtin_gettimeofday(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int bFloat = 0;
	sytime sTime;
	DateNow(pCtx->pVm,&sTime);
	if( nArg > 0 ){
		bFloat = ph7_value_to_bool(apArg[0]);
	}
	if( bFloat ){
		/* Return as float: seconds accurate to the nearest microsecond */
		ph7_result_double(pCtx,(double)sTime.tm_sec + (double)sTime.tm_usec/(double)SX_USEC_PER_SEC);
	}else{
		/* Return an associative array */
		ph7_value *pValue,*pArray;
		/* Create a new array */
		pArray = ph7_context_new_array(pCtx);
		/* Element value */
		pValue = ph7_context_new_scalar(pCtx);
		if( pArray == 0 || pValue == 0 ){
			/* Return NULL */
			ph7_result_null(pCtx);
			return PH7_OK;
		}
		/* Fill the array */
		/* sec */
		ph7_value_int64(pValue,sTime.tm_sec);
		ph7_array_add_strkey_elem(pArray,"sec",pValue);
		/* usec */
		ph7_value_int64(pValue,sTime.tm_usec);
		ph7_array_add_strkey_elem(pArray,"usec",pValue);
		{
			/* php's other two: the default timezone's offset at this instant, in
			 * minutes WEST of UTC, and whether it is on daylight time */
			Sytm sTm;
			DtSytmOfTimestamp(pCtx->pVm,(sxi64)sTime.tm_sec,&sTm);
			ph7_value_int64(pValue,(ph7_int64)(-sTm.tm_gmtoff / 60));
			ph7_array_add_strkey_elem(pArray,"minuteswest",pValue);
			ph7_value_int64(pValue,sTm.tm_isdst > 0 ? 1 : 0);
			ph7_array_add_strkey_elem(pArray,"dsttime",pValue);
		}
		/* Return the array */
		ph7_result_value(pCtx,pArray);
	}
	return PH7_OK;
}
/* Check if the given year is leap or not */
#define IS_LEAP_YEAR(YEAR)	(YEAR % 400 ? ( YEAR % 100 ? ( YEAR % 4 ? 0 : 1 ) : 0 ) : 1)
/* A year's magnitude, for the tokens php pads BEHIND the sign. Negating through
 * sxu64 keeps the arithmetic defined even at the 64-bit floor. */
#define DT_ABSYEAR(Y) ((sxi64)((Y) < 0 ? (sxu64)0 - (sxu64)(Y) : (sxu64)(Y)))
/* ISO-8601 numeric representation of the day of the week */
static const int aISO8601[] = { 7 /* Sunday */,1 /* Monday */,2,3,4,5,6 };
/*
 * Format a given date string.
 * Supported format: (Taken from PHP online docs)
 * character 	Description
 * d          Day of the month, 2 digits with leading zeros
 * D          A textual representation of a day, three letters
 * j          Day of the month without leading zeros
 * l          A full textual representation of the day of the week
 * N          ISO-8601 numeric representation of the day of the week
 * w          Numeric representation of the day of the week
 * z          The day of the year (starting from 0)
 * F          A full textual representation of a month, such as January or March
 * m          Numeric representation of a month, with leading zeros 	01 through 12
 * M          A short textual representation of a month, three letters
 * n          Numeric representation of a month, without leading zeros
 * t          Number of days in the given month
 * L          Whether it's a leap year
 * o          ISO-8601 year number. This has the same value as Y
 * Y          A full numeric representation of a year, 4 digits
 * y          A two digit representation of a year
 * a          Lowercase Ante meridiem and Post meridiem 	am or pm
 * A          Uppercase Ante meridiem and Post meridiem
 * g          12-hour format of an hour without leading zeros
 * G          24-hour format of an hour without leading zeros 	0 through 23
 * h          12-hour format of an hour with leading zeros
 * H          24-hour format of an hour with leading zeros
 * i          Minutes with leading zeros
 * s          Seconds, with leading zeros
 * u          Microseconds
 * e          Timezone identifier
 * I          Whether or not the date is in daylight saving time 	1 if Daylight Saving Time, 0 otherwise.
 * r          RFC 2822 formatted date
 * U          Seconds since the Unix Epoch (January 1 1970 00:00:00 GMT)
 * S          English ordinal suffix for the day of the month, 2 characters
 * O          Difference to Greenwich time (GMT) in hours
 * Z          Timezone offset in seconds. The offset for timezones west of UTC is always negative, and for those
 *            east of UTC is always positive.
 * c         ISO 8601 date
 */
PH7_PRIVATE sxi32 DateFormat(ph7_context *pCtx,const char *zIn,int nLen,Sytm *pTm,int uSec)
{
	return DateFormatEx(pCtx,zIn,nLen,pTm,uSec,0);
}
/*
 * ...where the fields are a WALL CLOCK the instant does not show: a date object
 * holding the fields php's setDate() left in a skipped hour (02:30 EDT) prints
 * them, while `U` is still the instant -- iUShift seconds past what the fields
 * and the offset would make it.
 */
PH7_PRIVATE sxi32 DateFormatEx(ph7_context *pCtx,const char *zIn,int nLen,Sytm *pTm,int uSec,sxi64 iUShift)
{
	const char *zEnd = &zIn[nLen];
	const char *zCur;
	/* The result is a string even when nothing is written into it: an empty
	 * format is "" (DateTime::format("") answered NULL). */
	ph7_result_string(pCtx,"",0);
	/* Start the format process */
	for(;;){
		if( zIn >= zEnd ){
			/* No more input to process */
			break;
		}
		switch(zIn[0]){
		case 'd':
			/* Day of the month, 2 digits with leading zeros */
			ph7_result_string_format(pCtx,"%02d",pTm->tm_mday);
			break;
		case 'D':
			/*A textual representation of a day, three letters*/
			zCur = SyTimeGetDay(pTm->tm_wday);
			ph7_result_string(pCtx,zCur,3);
			break;
		case 'j':
			/*	Day of the month without leading zeros */
			ph7_result_string_format(pCtx,"%d",pTm->tm_mday);
			break;
		case 'l':
			/* A full textual representation of the day of the week */
			zCur = SyTimeGetDay(pTm->tm_wday);
			ph7_result_string(pCtx,zCur,-1/*Compute length automatically*/);
			break;
		case 'N':{
			/* ISO-8601 numeric representation of the day of the week */
			ph7_result_string_format(pCtx,"%d",aISO8601[pTm->tm_wday % 7 ]);
			break;
				 }
		case 'w':
			/*Numeric representation of the day of the week*/
			ph7_result_string_format(pCtx,"%d",pTm->tm_wday);
			break;
		case 'z':
			/*The day of the year*/
			ph7_result_string_format(pCtx,"%d",pTm->tm_yday);
			break;
		case 'F':
			/*A full textual representation of a month, such as January or March*/
			zCur = SyTimeGetMonth(pTm->tm_mon);
			ph7_result_string(pCtx,zCur,-1/*Compute length automatically*/);
			break;
		case 'm':
			/*Numeric representation of a month, with leading zeros*/
			ph7_result_string_format(pCtx,"%02d",pTm->tm_mon + 1);
			break;
		case 'M':
			/*A short textual representation of a month, three letters*/
			zCur = SyTimeGetMonth(pTm->tm_mon);
			ph7_result_string(pCtx,zCur,3);
			break;
		case 'n':
			/*Numeric representation of a month, without leading zeros*/
			ph7_result_string_format(pCtx,"%d",pTm->tm_mon + 1);
			break;
		case 't':{
			static const int aMonDays[] = {31,29,31,30,31,30,31,31,30,31,30,31 };
			int nDays = aMonDays[pTm->tm_mon % 12 ];
			if( pTm->tm_mon == 1 /* 'February' */ && !IS_LEAP_YEAR(pTm->tm_year) ){
				nDays = 28;
			}
			/*Number of days in the given month*/
			ph7_result_string_format(pCtx,"%d",nDays);
			break;
				 }
		case 'L':{
			int isLeap = IS_LEAP_YEAR(pTm->tm_year);
			/* Whether it's a leap year */
			ph7_result_string_format(pCtx,"%d",isLeap);
			break;
				 }
		case 'o': case 'W': {
			/* ISO-8601 week-numbering year / week number: both belong to the
			 * year owning the Thursday of the civil week (php: 2024-12-31 is
			 * 2025-W01, 2027-01-01 is 2026-W53). php pads W but not o. */
			sxi64 days = DtDaysFromCivil(pTm->tm_year,pTm->tm_mon+1,pTm->tm_mday);
			int isoDow = (int)(((days + 3) % 7 + 7) % 7) + 1; /* Mon=1..Sun=7 */
			sxi64 thu = days + (4 - isoDow);
			sxi64 wy;
			int wm,wd;
			DtCivilFromDays(thu,&wy,&wm,&wd);
			if( zIn[0] == 'o' ){
				ph7_result_string_format(pCtx,"%qd",wy);
			}else{
				ph7_result_string_format(pCtx,"%02d",
					(int)((thu - DtDaysFromCivil(wy,1,1)) / 7) + 1);
			}
			break;
				 }
		case 'Y':
			/* A full numeric representation of a year, at least 4 digits. php pads
			 * the ABSOLUTE value behind the sign (-495 prints "-0495"); a plain
			 * "%04qd" spends one of the four columns on the '-' and printed "-495". */
			ph7_result_string_format(pCtx,"%s%04qd",
				pTm->tm_year < 0 ? "-" : "",DT_ABSYEAR(pTm->tm_year));
			break;
		case 'X':
			/* Expanded full year, always signed (php 8.2+): +2024 */
			ph7_result_string_format(pCtx,"%c%04qd",
				pTm->tm_year < 0 ? '-' : '+',DT_ABSYEAR(pTm->tm_year));
			break;
		case 'x':
			/* Expanded year, signed only past 4 digits (php 8.2+) — otherwise 'Y'. */
			if( pTm->tm_year > 9999 ){
				ph7_result_string_format(pCtx,"+%qd",pTm->tm_year);
			}else{
				ph7_result_string_format(pCtx,"%s%04qd",
					pTm->tm_year < 0 ? "-" : "",DT_ABSYEAR(pTm->tm_year));
			}
			break;
		case 'y':
			/*A two digit representation of a year*/
			ph7_result_string_format(pCtx,"%02qd",pTm->tm_year%100);
			break;
		case 'a':
			/*	Lowercase Ante meridiem and Post meridiem */
			ph7_result_string(pCtx,pTm->tm_hour >= 12 ? "pm" : "am",2);
			break;
		case 'A':
			/*	Uppercase Ante meridiem and Post meridiem */
			ph7_result_string(pCtx,pTm->tm_hour >= 12 ? "PM" : "AM",2);
			break;
		case 'B':{
			/* Swatch Internet time: thousandths of the UTC+1 day. Only the time
			 * OF DAY decides it, so take it from the clock fields rather than
			 * rebuilding the absolute timestamp -- that product overflows an
			 * int64 near the extremes of php's own clock. */
			sxi64 iBie = ((sxi64)pTm->tm_hour*3600 + (sxi64)pTm->tm_min*60 + pTm->tm_sec
				- (sxi64)pTm->tm_gmtoff + 3600) % 86400;
			if( iBie < 0 ){
				iBie += 86400;
			}
			ph7_result_string_format(pCtx,"%03d",(int)(iBie * 1000 / 86400));
			break;
				 }
		case 'g':
			/*	12-hour format of an hour without leading zeros*/
			ph7_result_string_format(pCtx,"%d",
				(pTm->tm_hour % 12) == 0 ? 12 : pTm->tm_hour % 12);
			break;
		case 'G':
			/* 24-hour format of an hour without leading zeros */
			ph7_result_string_format(pCtx,"%d",pTm->tm_hour);
			break;
		case 'h':
			/* 12-hour format of an hour with leading zeros */
			ph7_result_string_format(pCtx,"%02d",
				(pTm->tm_hour % 12) == 0 ? 12 : pTm->tm_hour % 12);
			break;
		case 'H':
			/*	24-hour format of an hour with leading zeros */
			ph7_result_string_format(pCtx,"%02d",pTm->tm_hour);
			break;
		case 'i':
			/* 	Minutes with leading zeros */
			ph7_result_string_format(pCtx,"%02d",pTm->tm_min);
			break;
		case 's':
			/* 	second with leading zeros */
			ph7_result_string_format(pCtx,"%02d",pTm->tm_sec);
			break;
		case 'u':
			/* 	Microseconds. date()/gmdate() have no sub-second part (uSec == 0);
			 * 	DateTime::format passes its stored microseconds. */
			ph7_result_string_format(pCtx,"%06d",uSec);
			break;
		case 'v':
			/* 	Milliseconds */
			ph7_result_string_format(pCtx,"%03d",uSec/1000);
			break;
		case 'S':{
			/* English ordinal suffix for the day of the month, 2 characters */
			static const char zSuffix[] = "thstndrdthththththth";
			int v = pTm->tm_mday;
			ph7_result_string(pCtx,&zSuffix[2 * (int)(v / 10 % 10 != 1 ? v % 10 : 0)],(int)sizeof(char) * 2);
			break;
				 }
		case 'e':
			/* 	Timezone identifier */
			zCur = pTm->tm_zone;
			if( zCur == 0 ){
				/* date()-family fills: the script default timezone */
				zCur = pCtx->pVm->zDefTz;
			}
			ph7_result_string(pCtx,zCur,-1);
			break;
		case 'T':{
			/* Timezone abbreviation: "GMT+0530" for a fixed offset, the name
			 * itself (uppercased) for a named zone. php decides on the zone's
			 * TYPE, not on the offset's value, so a zone whose name is an offset
			 * spelling — `new DateTime('@0')`, `new DateTimeZone('+00:00')` —
			 * prints "GMT+0000" where PHL printed the name "+00:00". PHL has no
			 * tz database, so the name path only ever sees UTC/GMT/Z.
			 *
			 * A DATABASE zone brings its own answer and neither branch below
			 * applies: the abbreviation is whatever tzdata wrote for that
			 * instant, which is a word for some zones ("EDT", "MSK") and an
			 * offset spelling for others ("+0545", "-03"). */
			const char *z;
			if( pTm->tm_abbr ){
				ph7_result_string(pCtx,pTm->tm_abbr,pTm->tm_nabbr);
				break;
			}
			if( pTm->tm_gmtoff != 0
			 || (pTm->tm_zone && (pTm->tm_zone[0] == '+' || pTm->tm_zone[0] == '-')) ){
				long a = pTm->tm_gmtoff < 0 ? -pTm->tm_gmtoff : pTm->tm_gmtoff;
				ph7_result_string_format(pCtx,"GMT%c%02d%02d",
					pTm->tm_gmtoff < 0 ? '-' : '+',(int)(a / 3600),(int)((a % 3600) / 60));
				break;
			}
			z = pTm->tm_zone ? pTm->tm_zone : pCtx->pVm->zDefTz;
			while( *z ){
				int c = (unsigned char)*z;
				if( c >= 'a' && c <= 'z' ){
					c -= 'a' - 'A';
				}
				ph7_result_string_format(pCtx,"%c",c);
				z++;
			}
			break;
				 }
		case 'I':
			/* Whether or not the date is in daylight saving time. Use the
			 * broken-down time's own tm_isdst (as every other platform does):
			 * the old Windows _get_daylight() override reported whether the
			 * timezone observes DST at all, not whether THIS date is in it. */
			ph7_result_string_format(pCtx,"%d",pTm->tm_isdst == 1);
			break;
		case 'r':{
			/* RFC 2822 formatted date 	Example: Thu, 21 Dec 2000 16:01:07 +0200 */
			long a = pTm->tm_gmtoff < 0 ? -pTm->tm_gmtoff : pTm->tm_gmtoff;
			/* php zero-pads this year to four columns INCLUDING the sign
			 * ("0050", "-001"), where a plain "%4d" space-padded every year
			 * below 1000 — an ordinary date, not just a BCE one. */
			ph7_result_string_format(pCtx,"%.3s, %02d %.3s %04qd %02d:%02d:%02d %c%02d%02d",
				SyTimeGetDay(pTm->tm_wday),
				pTm->tm_mday,
				SyTimeGetMonth(pTm->tm_mon),
				pTm->tm_year,
				pTm->tm_hour,
				pTm->tm_min,
				pTm->tm_sec,
				pTm->tm_gmtoff < 0 ? '-' : '+',
				(int)(a / 3600),(int)((a % 3600) / 60)
				);
			break;
				 }
		case 'U':
			/* Seconds since the Unix Epoch FOR THIS Sytm (php: the timestamp
			 * being formatted — pre-fix this printed time(0) regardless of the
			 * date under format). */
			ph7_result_string_format(pCtx,"%qd",(sxi64)(
				(sxu64)DtDaysFromCivil(pTm->tm_year,pTm->tm_mon+1,pTm->tm_mday) * 86400u
				+ (sxu64)((sxi64)pTm->tm_hour*3600 + (sxi64)pTm->tm_min*60
				          + (sxi64)pTm->tm_sec - (sxi64)pTm->tm_gmtoff) + (sxu64)iUShift));
			break;
		case 'O':{
			/* Difference to GMT without colon: +0530 (php) */
			long a = pTm->tm_gmtoff < 0 ? -pTm->tm_gmtoff : pTm->tm_gmtoff;
			ph7_result_string_format(pCtx,"%c%02d%02d",
				pTm->tm_gmtoff < 0 ? '-' : '+',(int)(a / 3600),(int)((a % 3600) / 60));
			break;
				 }
		case 'P':{
			/* Difference to GMT with colon: +05:30 (php) */
			long a = pTm->tm_gmtoff < 0 ? -pTm->tm_gmtoff : pTm->tm_gmtoff;
			ph7_result_string_format(pCtx,"%c%02d:%02d",
				pTm->tm_gmtoff < 0 ? '-' : '+',(int)(a / 3600),(int)((a % 3600) / 60));
			break;
				 }
		case 'p':{
			/* Like P, but "Z" for UTC (php 8.0+). Two rules PHL had wrong, both
			 * visible only once a zone can carry SECONDS or be an abbreviation:
			 * php decides on what P would have PRINTED rather than on the raw
			 * offset, so "+00:00:59" prints Z and "-00:00:59" prints "-00:00";
			 * and the GMT abbreviation is php's one exception -- it prints
			 * "+00:00" where the UTC and Z spellings of the same instant print Z. */
			/* php's rule is on the ABBREVIATION 'T' prints: "Z" for UTC, Z and
			 * GMT+0000, the offset for anything else -- so a database zone at
			 * offset 0 under another name (Europe/London's winter "GMT") prints
			 * "+00:00". The three paths are 'T''s own. */
			long a;
			int bZ;
			if( pTm->tm_abbr ){
				bZ = (pTm->tm_nabbr == 3 && SyStrnicmp(pTm->tm_abbr,"UTC",3) == 0)
				  || (pTm->tm_nabbr == 1 && (pTm->tm_abbr[0] == 'Z' || pTm->tm_abbr[0] == 'z'))
				  || (pTm->tm_nabbr == 8 && SyStrnicmp(pTm->tm_abbr,"GMT+0000",8) == 0);
			}else if( pTm->tm_gmtoff != 0
			 || (pTm->tm_zone && (pTm->tm_zone[0] == '+' || pTm->tm_zone[0] == '-')) ){
				/* a fixed offset: "GMT+0000" exactly when it rounds to +00:00 */
				bZ = pTm->tm_gmtoff >= 0 && pTm->tm_gmtoff < 60;
			}else{
				const char *z = pTm->tm_zone ? pTm->tm_zone : pCtx->pVm->zDefTz;
				sxu32 nZ = z ? SyStrlen(z) : 0;
				bZ = (nZ == 3 && SyStrnicmp(z,"UTC",3) == 0)
				  || (nZ == 1 && (z[0] == 'Z' || z[0] == 'z'))
				  || (nZ == 8 && SyStrnicmp(z,"GMT+0000",8) == 0);
			}
			if( bZ ){
				ph7_result_string(pCtx,"Z",1);
				break;
			}
			a = pTm->tm_gmtoff < 0 ? -pTm->tm_gmtoff : pTm->tm_gmtoff;
			ph7_result_string_format(pCtx,"%c%02d:%02d",
				pTm->tm_gmtoff < 0 ? '-' : '+',(int)(a / 3600),(int)((a % 3600) / 60));
			break;
				 }
		case 'Z':
			/* Timezone offset in seconds, plain integer (php) */
			ph7_result_string_format(pCtx,"%d",(int)pTm->tm_gmtoff);
			break;
		case 'c':{
			/* 	ISO 8601 date: 2004-02-12T15:19:21+00:00 (php) */
			long a = pTm->tm_gmtoff < 0 ? -pTm->tm_gmtoff : pTm->tm_gmtoff;
			/* Same four-column zero pad as 'r' (php: "0050-…", "-001-…"). */
			ph7_result_string_format(pCtx,"%04qd-%02d-%02dT%02d:%02d:%02d%c%02d:%02d",
				pTm->tm_year,
				pTm->tm_mon+1,
				pTm->tm_mday,
				pTm->tm_hour,
				pTm->tm_min,
				pTm->tm_sec,
				pTm->tm_gmtoff < 0 ? '-' : '+',(int)(a / 3600),(int)((a % 3600) / 60)
				);
			break;
				 }
		case '\\':
			zIn++;
			/* Expand verbatim. A backslash that ENDS the format escapes the
			 * format's terminating NUL in php, which writes that byte. */
			if( zIn < zEnd ){
				ph7_result_string(pCtx,zIn,(int)sizeof(char));
			}else{
				ph7_result_string(pCtx,"\0",1);
			}
			break;
		default:
			/* Unknown format specifer,expand verbatim */
			ph7_result_string(pCtx,zIn,(int)sizeof(char));
			break;
		}
		/* Point to the next character */
		zIn++;
	}
	return SXRET_OK;
}
/*
 * Resolve a date()/gmdate() $timestamp argument under php 8's ?int weak ZPP:
 *   - null            -> *pbUseNow = 1 (caller uses the current time)
 *   - int/bool/float  -> coerce to a Unix timestamp (float truncates; php's
 *                        float->int precision E_DEPRECATED is not emitted)
 *   - numeric string  -> coerce via php's is_numeric_string grammar
 *                        (RangeStrToNumber: " 100 "/"1e3"/".5"/"+5" ok)
 *   - anything else (non-numeric string, array, object, resource)
 *                     -> catchable TypeError, byte-exact with php.
 * Returns PH7_OK with *pbUseNow / *pT set, or the PH7_VmThrowException status.
 */
static int DateResolveTimestamp(ph7_context *pCtx,ph7_value *pArg,int *pbUseNow,time_t *pT)
{
	char zBuf[64];
	*pbUseNow = 0;
	if( ph7_value_is_null(pArg) ){
		*pbUseNow = 1;
		return PH7_OK;
	}
	if( ph7_value_is_int(pArg) || ph7_value_is_bool(pArg) || ph7_value_is_float(pArg) ){
		*pT = (time_t)ph7_value_to_int64(pArg);
		return PH7_OK;
	}
	if( ph7_value_is_string(pArg) ){
		int nStr;
		const char *zStr = ph7_value_to_string(pArg,&nStr);
		sxi64 iLong; double dReal;
		sxu8 iKind = RangeStrToNumber(zStr,(sxu32)nStr,&iLong,&dReal);
		if( iKind == RANGE_IN_DOUBLE ){
			*pT = (time_t)dReal;
			return PH7_OK;
		}
		if( iKind == RANGE_IN_LONG ){
			*pT = (time_t)iLong;
			return PH7_OK;
		}
		/* Not a numeric string: fall through to the TypeError. */
	}
	return PH7_VmThrowException(pCtx,"TypeError",
		"%s(): Argument #2 ($timestamp) must be of type ?int, %s given",
		ph7_function_name(pCtx),VmValueGivenName(pArg,zBuf,sizeof(zBuf)));
}
/*
 * string date(string $format [, int $timestamp = time() ] )
 *  Returns a string formatted according to the given format string using
 *  the given integer timestamp or the current time if no timestamp is given.
 *  In other words, timestamp is optional and defaults to the value of time().
 * Parameters
 *  $format
 *   The format of the outputted date string (See code above)
 * $timestamp
 *   The optional timestamp parameter is an integer Unix timestamp
 *   that defaults to the current local time if a timestamp is not given.
 *   In other words, it defaults to the value of time().
 * Return
 *  A formatted date string. If a non-numeric value is used for timestamp, FALSE is returned.
 */
PH7_PRIVATE int PH7_builtin_date(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zFormat;
	int nLen;
	Sytm sTm;
	if( nArg < 1 || !ph7_value_is_string(apArg[0]) ){
		/* Missing/Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zFormat = ph7_value_to_string(apArg[0],&nLen);
	if( nLen < 1 ){
		/* Don't bother processing return the empty string */
		ph7_result_string(pCtx,"",0);
	}
	if( nArg < 2 ){
		time_t t;
		time(&t);
		DtSytmOfTimestamp(pCtx->pVm,(sxi64)t,&sTm);
	}else{
		/* Use the given timestamp (php 8 ?int weak ZPP; TypeError otherwise) */
		time_t t = 0;
		int bUseNow;
		int rc = DateResolveTimestamp(pCtx,apArg[1],&bUseNow,&t);
		if( rc != PH7_OK ){
			return rc;
		}
		if( bUseNow ){
			time(&t);
		}
		DtSytmOfTimestamp(pCtx->pVm,(sxi64)t,&sTm);
	}
	/* Format the given string */
	DateFormat(pCtx,zFormat,nLen,&sTm,0);
	return PH7_OK;
}
/*
 * string gmdate(string $format [, int $timestamp = time() ] )
 *  Identical to the date() function except that the time returned
 *  is Greenwich Mean Time (GMT).
 * Parameters
 *  $format
 *  The format of the outputted date string (See code above)
 *  $timestamp
 *   The optional timestamp parameter is an integer Unix timestamp
 *   that defaults to the current local time if a timestamp is not given.
 *   In other words, it defaults to the value of time().
 * Return
 *  A formatted date string. If a non-numeric value is used for timestamp, FALSE is returned.
 */
PH7_PRIVATE int PH7_builtin_gmdate(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zFormat;
	int nLen;
	Sytm sTm;
	if( nArg < 1 || !ph7_value_is_string(apArg[0]) ){
		/* Missing/Invalid argument,return FALSE */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zFormat = ph7_value_to_string(apArg[0],&nLen);
	if( nLen < 1 ){
		/* Don't bother processing return the empty string */
		ph7_result_string(pCtx,"",0);
	}
	if( nArg < 2 ){
		time_t t;
		time(&t);
		DtSytmOfTimestampUtc((sxi64)t,&sTm);
	}else{
		/* Use the given timestamp (php 8 ?int weak ZPP; TypeError otherwise) */
		time_t t = 0;
		int bUseNow;
		int rc = DateResolveTimestamp(pCtx,apArg[1],&bUseNow,&t);
		if( rc != PH7_OK ){
			return rc;
		}
		if( bUseNow ){
			time(&t);
		}
		DtSytmOfTimestampUtc((sxi64)t,&sTm);
	}
	/* Format the given string */
	DateFormat(pCtx,zFormat,nLen,&sTm,0);
	return PH7_OK;
}
/*
 * array localtime([ int $timestamp = time() [, bool $is_associative = false ]])
 *  Return the local time.
 * Parameter
 *  $timestamp: The optional timestamp parameter is an integer Unix timestamp
 *     that defaults to the current local time if a timestamp is not given.
 *     In other words, it defaults to the value of time().
 * $is_associative
 *   If set to FALSE or not supplied then the array is returned as a regular, numerically
 *   indexed array. If the argument is set to TRUE then localtime() returns an associative
 *   array containing all the different elements of the structure returned by the C function
 *   call to localtime. The names of the different keys of the associative array are as follows:
 *      "tm_sec" - seconds, 0 to 59
 *      "tm_min" - minutes, 0 to 59
 *      "tm_hour" - hours, 0 to 23
 *      "tm_mday" - day of the month, 1 to 31
 *      "tm_mon" - month of the year, 0 (Jan) to 11 (Dec)
 *      "tm_year" - years since 1900
 *      "tm_wday" - day of the week, 0 (Sun) to 6 (Sat)
 *      "tm_yday" - day of the year, 0 to 365
 *      "tm_isdst" - is daylight savings time in effect? Positive if yes, 0 if not, negative if unknown.
 * Returns
 *  An associative array of information related to the timestamp.
 */
PH7_PRIVATE int PH7_builtin_localtime(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_value *pValue,*pArray;
	int isAssoc = 0;
	Sytm sTm;
	if( nArg < 1 ){
		time_t t;
		time(&t);
		DtSytmOfTimestamp(pCtx->pVm,(sxi64)t,&sTm);
	}else{
		/* Use the given timestamp */
		time_t t;
		if( ph7_value_is_int(apArg[0]) ){
			t = (time_t)ph7_value_to_int64(apArg[0]);
		}else{
			time(&t);
		}
		DtSytmOfTimestamp(pCtx->pVm,(sxi64)t,&sTm);
	}
	/* Element value */
	pValue = ph7_context_new_scalar(pCtx);
	if( pValue == 0 ){
		/* Return NULL */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	/* Create a new array */
	pArray = ph7_context_new_array(pCtx);
	if( pArray == 0 ){
		/* Return NULL */
		ph7_result_null(pCtx);
		return PH7_OK;
	}
	if( nArg > 1 ){
		isAssoc = ph7_value_to_bool(apArg[1]);
	}
	/* Fill the array */
	/* Seconds */
	ph7_value_int(pValue,sTm.tm_sec);
	if( isAssoc ){
		ph7_array_add_strkey_elem(pArray,"tm_sec",pValue);
	}else{
		ph7_array_add_elem(pArray,0/* Automatic index */,pValue);
	}
	/* Minutes */
	ph7_value_int(pValue,sTm.tm_min);
	if( isAssoc ){
		ph7_array_add_strkey_elem(pArray,"tm_min",pValue);
	}else{
		ph7_array_add_elem(pArray,0/* Automatic index */,pValue);
	}
	/* Hours */
	ph7_value_int(pValue,sTm.tm_hour);
	if( isAssoc ){
		ph7_array_add_strkey_elem(pArray,"tm_hour",pValue);
	}else{
		ph7_array_add_elem(pArray,0/* Automatic index */,pValue);
	}
	/* mday */
	ph7_value_int(pValue,sTm.tm_mday);
	if( isAssoc ){
		ph7_array_add_strkey_elem(pArray,"tm_mday",pValue);
	}else{
		ph7_array_add_elem(pArray,0/* Automatic index */,pValue);
	}
	/* mon */
	ph7_value_int(pValue,sTm.tm_mon);
	if( isAssoc ){
		ph7_array_add_strkey_elem(pArray,"tm_mon",pValue);
	}else{
		ph7_array_add_elem(pArray,0/* Automatic index */,pValue);
	}
	/* year since 1900 */
	ph7_value_int64(pValue,sTm.tm_year-1900);
	if( isAssoc ){
		ph7_array_add_strkey_elem(pArray,"tm_year",pValue);
	}else{
		ph7_array_add_elem(pArray,0/* Automatic index */,pValue);
	}
	/* wday */
	ph7_value_int(pValue,sTm.tm_wday);
	if( isAssoc ){
		ph7_array_add_strkey_elem(pArray,"tm_wday",pValue);
	}else{
		ph7_array_add_elem(pArray,0/* Automatic index */,pValue);
	}
	/* yday */
	ph7_value_int(pValue,sTm.tm_yday);
	if( isAssoc ){
		ph7_array_add_strkey_elem(pArray,"tm_yday",pValue);
	}else{
		ph7_array_add_elem(pArray,0/* Automatic index */,pValue);
	}
	/* isdst -- the broken-down time's own, which DtSytmOfTimestamp() answered
	 * from the zone. A Windows-only `_get_daylight()` override used to stand
	 * here and it asked the wrong question: whether the HOST's timezone
	 * observes daylight saving AT ALL, not whether this date is in it. Its twin
	 * in DateFormat's `I` was removed when that was found; this one and idate's
	 * survived, unseen because with no database no date was ever on daylight
	 * time and the two answers only differ when one is. */
	ph7_value_int(pValue,sTm.tm_isdst);
	if( isAssoc ){
		ph7_array_add_strkey_elem(pArray,"tm_isdst",pValue);
	}else{
		ph7_array_add_elem(pArray,0/* Automatic index */,pValue);
	}
	/* Return the array */
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * int idate(string $format [, int $timestamp = time() ])
 *  Returns a number formatted according to the given format string
 *  using the given integer timestamp or the current local time if
 *  no timestamp is given. In other words, timestamp is optional and defaults
 *  to the value of time().
 *  Unlike the function date(), idate() accepts just one char in the format
 *  parameter.
 * $Parameters
 *  Supported format
 *   d 	Day of the month
 *   h 	Hour (12 hour format)
 *   H 	Hour (24 hour format)
 *   i 	Minutes
 *   I (uppercase i)1 if DST is activated, 0 otherwise
 *   L (uppercase l) returns 1 for leap year, 0 otherwise
 *   m 	Month number
 *   s 	Seconds
 *   t 	Days in current month
 *   U 	Seconds since the Unix Epoch - January 1 1970 00:00:00 UTC - this is the same as time()
 *   w 	Day of the week (0 on Sunday)
 *   W 	ISO-8601 week number of year, weeks starting on Monday
 *   y 	Year (1 or 2 digits - check note below)
 *   Y 	Year (4 digits)
 *   z 	Day of the year
 *   Z 	Timezone offset in seconds
 * $timestamp
 *  The optional timestamp parameter is an integer Unix timestamp that defaults
 *  to the current local time if a timestamp is not given. In other words, it defaults
 *  to the value of time().
 * Return
 *  An integer.
 */
PH7_PRIVATE int PH7_builtin_idate(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zFormat;
	ph7_int64 iVal = 0;
	int nLen;
	Sytm sTm;
	time_t t = 0; /* The resolved timestamp; 'U' must report THIS, not time(0) */
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php's $format is a string (an int 1 is "1", an unrecognized token) and
	 * must be exactly ONE character: anything else is this warning and false */
	zFormat = ph7_value_to_string(apArg[0],&nLen);
	if( nLen != 1 ){
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"idate format is one char");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nArg < 2 ){
		time(&t);
		DtSytmOfTimestamp(pCtx->pVm,(sxi64)t,&sTm);
	}else{
		/* Use the given timestamp */
		if( ph7_value_is_int(apArg[1]) ){
			t = (time_t)ph7_value_to_int64(apArg[1]);
		}else{
			time(&t);
		}
		DtSytmOfTimestamp(pCtx->pVm,(sxi64)t,&sTm);
	}
	/* Perform the requested operation */
	switch(zFormat[0]){
	case 'd':
	case 'j':
		/* Day of the month ('j' differs from 'd' only in zero padding, which an
		 * integer result cannot carry) */
		iVal = sTm.tm_mday;
		break;
	case 'h':
	case 'g':
		/* Hour (12 hour format): php reports midnight and noon as 12, not 0 —
		 * `1 + hour % 12` answered 1 for both. */
		iVal = sTm.tm_hour % 12;
		if( iVal == 0 ){
			iVal = 12;
		}
		break;
	case 'H':
	case 'G':
		/* Hour (24 hour format) */
		iVal = sTm.tm_hour;
		break;
	case 'B': {
		/* Swatch Internet time: 1000 "beats" per day in UTC+1, no fractions.
		 * Integer math throughout so the tiny build (no floating point) agrees.
		 * Read the time OF DAY off the broken-down clock: `t + 3600` overflows
		 * at the top of php's timestamp range, which is undefined and answered
		 * the wrong beat. */
		ph7_int64 iSec = ((ph7_int64)sTm.tm_hour*3600 + sTm.tm_min*60 + sTm.tm_sec
			- sTm.tm_gmtoff + 3600) % 86400;
		if( iSec < 0 ){
			iSec += 86400;
		}
		iVal = iSec * 1000 / 86400;
		break;
			  }
	case 'i':
		/*Minutes*/
		iVal = sTm.tm_min;
		break;
	case 'I':
		/* returns 1 if DST is activated, 0 otherwise -- for THIS date, off the
		 * broken-down time. See the note in localtime() above for the Windows
		 * override that used to stand here. */
		iVal = sTm.tm_isdst;
		break;
	case 'L':
		/* 	returns 1 for leap year, 0 otherwise */
		iVal = IS_LEAP_YEAR(sTm.tm_year);
		break;
	case 'm':
	case 'n':
		/* Month number. Sytm keeps tm_mon 0-based (see 't' below, which tests
		 * `tm_mon == 1` for February), so July used to answer 6. */
		iVal = sTm.tm_mon + 1;
		break;
	case 's':
		/*Seconds*/
		iVal = sTm.tm_sec;
		break;
	case 't':{
		/*Days in current month*/
		static const int aMonDays[] = {31,29,31,30,31,30,31,31,30,31,30,31 };
		int nDays = aMonDays[sTm.tm_mon % 12 ];
		if( sTm.tm_mon == 1 /* 'February' */ && !IS_LEAP_YEAR(sTm.tm_year) ){
			nDays = 28;
		}
		iVal = nDays;
		break;
			 }
	case 'U':
		/* Seconds since the Unix Epoch. This used to call time(0), ignoring the
		 * $timestamp argument entirely and always answering "now". */
		iVal = (ph7_int64)t;
		break;
	case 'w':
		/*	Day of the week (0 on Sunday) */
		iVal = sTm.tm_wday;
		break;
	case 'N':
		/* ISO-8601 day of the week, 1 (Monday) to 7 (Sunday): php 8.2's addition */
		iVal = sTm.tm_wday == 0 ? 7 : sTm.tm_wday;
		break;
	case 'W':
	case 'o': {
		/* ISO-8601 week number / week-numbering year: both belong to the year
		 * owning the Thursday of the civil week, so 2021-01-01 is 2020-W53.
		 * The old code indexed a weekday table and returned a DAY number
		 * (1..7) as if it were a week number — idate("W") answered 4 in the
		 * middle of July. Same derivation as date()'s 'o'/'W' above. */
		sxi64 days = DtDaysFromCivil(sTm.tm_year,sTm.tm_mon+1,sTm.tm_mday);
		int isoDow = (int)(((days + 3) % 7 + 7) % 7) + 1; /* Mon=1..Sun=7 */
		sxi64 thu = days + (4 - isoDow);
		sxi64 wy;
		int wm,wd;
		DtCivilFromDays(thu,&wy,&wm,&wd);
		if( zFormat[0] == 'o' ){
			iVal = (ph7_int64)wy;
		}else{
			iVal = (ph7_int64)((thu - DtDaysFromCivil(wy,1,1)) / 7) + 1;
		}
		break;
			  }
	case 'y':
		/* Year (2 digits) */
		iVal = sTm.tm_year % 100;
		break;
	case 'Y':
		/* Year (4 digits) */
		iVal = sTm.tm_year;
		break;
	case 'z':
		/* Day of the year */
		iVal = sTm.tm_yday;
		break;
	case 'Z':
		/*Timezone offset in seconds*/
		iVal = sTm.tm_gmtoff;
		break;
	default:
		/* Unknown token: php's own -1, which the shared tail below reports. */
		iVal = -1;
		break;
	}
	/* php's idate answers a C `int`, so every token is narrowed to one -- and
	 * -1 is the single value it uses for "no answer": it warns about the TOKEN
	 * and answers FALSE, whatever produced the -1. That is why
	 * `idate('U', PHP_INT_MAX)` is a false with an "Unrecognized date format
	 * token" warning in front of it rather than the timestamp. `idate() === false`
	 * is the documented check, and 0 is a legitimate answer for several tokens. */
	if( (int)iVal == -1 ){
		ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Unrecognized date format token");
		ph7_result_bool(pCtx,0);
	}else{
		ph7_result_int64(pCtx,(int)iVal);
	}
	return PH7_OK;
}
/*
 * int mktime/gmmktime([ int $hour = date("H") [, int $minute = date("i") [, int $second = date("s")
 *  [, int $month = date("n") [, int $day = date("j") [, int $year = date("Y") [, int $is_dst = -1 ]]]]]]] )
 *  Returns the Unix timestamp corresponding to the arguments given. This timestamp is a 64bit integer
 *  containing the number of seconds between the Unix Epoch (January 1 1970 00:00:00 GMT) and the time
 *  specified.
 *  Arguments may be left out in order from right to left; any arguments thus omitted will be set to
 *  the current value according to the local date and time.
 * Parameters
 * $hour
 *  The number of the hour relevant to the start of the day determined by month, day and year.
 *  Negative values reference the hour before midnight of the day in question. Values greater
 *  than 23 reference the appropriate hour in the following day(s).
 * $minute
 *  The number of the minute relevant to the start of the hour. Negative values reference
 *  the minute in the previous hour. Values greater than 59 reference the appropriate minute
 *  in the following hour(s).
 * $second
 *  The number of seconds relevant to the start of the minute. Negative values reference
 *  the second in the previous minute. Values greater than 59 reference the appropriate
 * second in the following minute(s).
 * $month
 *  The number of the month relevant to the end of the previous year. Values 1 to 12 reference
 *  the normal calendar months of the year in question. Values less than 1 (including negative values)
 *  reference the months in the previous year in reverse order, so 0 is December, -1 is November)...
 * $day
 *  The number of the day relevant to the end of the previous month. Values 1 to 28, 29, 30 or 31
 *  (depending upon the month) reference the normal days in the relevant month. Values less than 1
 *  (including negative values) reference the days in the previous month, so 0 is the last day
 *  of the previous month, -1 is the day before that, etc. Values greater than the number of days
 *  in the relevant month reference the appropriate day in the following month(s).
 * $year
 *  The number of the year, may be a two or four digit value, with values between 0-69 mapping
 *  to 2000-2069 and 70-100 to 1970-2000. On systems where time_t is a 32bit signed integer, as
 *  most common today, the valid range for year is somewhere between 1901 and 2038.
 * $is_dst
 *  This parameter can be set to 1 if the time is during daylight savings time (DST), 0 if it is not,
 *  or -1 (the default) if it is unknown whether the time is within daylight savings time or not.
 * Return
 *   mktime() returns the Unix timestamp of the arguments given.
 *   If the arguments are invalid, the function returns FALSE
 */
PH7_PRIVATE int PH7_builtin_mktime(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zFunction;
	ph7_int64 iVal;
	sxi64 h,mi,s,mo,d,y,yAdj;
	int moN,bLocal,iTzDef = -1,bDstNow = 0;
	sxi32 iOffDef = 0;
	struct tm *pTm;
	time_t t;
	/* Extract function name */
	zFunction = ph7_function_name(pCtx);
	/* PHP 8 dropped the legacy $is_dst 7th parameter: mktime()/gmmktime() now
	 * accept at most 6 arguments and throw a catchable ArgumentCountError
	 * otherwise (the central aBuiltinArity table only enforces the minimum, so
	 * this maximum is checked here). */
	if( nArg > 6 ){
		return PH7_VmThrowException(pCtx,"ArgumentCountError",
			"%s() expects at most 6 arguments, %d given",zFunction,nArg);
	}
	if( nArg < 1 ){
		return PH7_VmThrowException(pCtx,"ArgumentCountError",
			"%s() expects at least 1 argument, 0 given",zFunction);
	}
	/* Missing components default from the current time IN THE ZONE THIS DOOR
	 * SPEAKS: php's default zone for mktime(), UTC for gmmktime(). With a fixed
	 * default the two agree and both read the clock straight, which is why this
	 * read gmtime() for both while there was no database. */
	bLocal = SyStrncmp(zFunction,"gm",2) != 0;
	time(&t);
	if( bLocal ){
		iTzDef = DtDefaultTzIndex(pCtx->pVm);
		if( iTzDef >= 0 ){
			int nAbbr;
			const char *zAbbr;
			iOffDef = DtTzOffsetOf(iTzDef,0,(sxi64)t,&bDstNow,&zAbbr,&nAbbr);
		}
	}
	t = (time_t)((sxi64)t + iOffDef);
	pTm = gmtime(&t);
	h  = pTm->tm_hour;
	mi = pTm->tm_min;
	s  = pTm->tm_sec;
	mo = pTm->tm_mon + 1;
	d  = pTm->tm_mday;
	y  = pTm->tm_year + 1900;
	h = ph7_value_to_int64(apArg[0]);
	/* Every component after the hour is `?int ... = null`: an explicit null is
	 * the current value, exactly as an omitted one is. */
	if( nArg > 1 && !ph7_value_is_null(apArg[1]) ){
		mi = ph7_value_to_int64(apArg[1]);
	}
	if( nArg > 2 && !ph7_value_is_null(apArg[2]) ){
		s = ph7_value_to_int64(apArg[2]);
	}
	if( nArg > 3 && !ph7_value_is_null(apArg[3]) ){
		mo = ph7_value_to_int64(apArg[3]);
	}
	if( nArg > 4 && !ph7_value_is_null(apArg[4]) ){
		d = ph7_value_to_int64(apArg[4]);
	}
	if( nArg > 5 && !ph7_value_is_null(apArg[5]) ){
		/* php's legacy two-digit mapping: 0-69 -> 2000-2069,
		 * 70-100 -> 1970-2000; anything else is verbatim */
		y = ph7_value_to_int64(apArg[5]);
		if( y >= 0 && y <= 69 ){
			y += 2000;
		}else if( y >= 70 && y <= 100 ){
			y += 1900;
		}
	}
	/* Normalize the month with floor semantics, then let day/time components
	 * overflow linearly (php: mktime(25,-30,0,1,1,2024) == Jan 2 00:30). */
	yAdj = y + DtFloorDiv(mo - 1,12);
	moN  = (int)(mo - 1 - DtFloorDiv(mo - 1,12) * 12) + 1;
	iVal = (DtDaysFromCivil(yAdj,moN,1) + (d - 1)) * 86400 + h*3600 + mi*60 + s;
	/* What the fields spell is a WALL CLOCK, and mktime() is the door that turns
	 * one into an instant -- so it owes the zone the same search a constructor
	 * does, ambiguous and skipped hours included. gmmktime() spells UTC and owes
	 * nothing. */
#ifdef PH7_ENABLE_TZDB
	if( bLocal && iTzDef >= 0 ){
		sxi64 iFixed = iVal;
		sxi32 iOffAt = iOffDef;
		/* bDstNow is php's seed: mktime() builds its struct from the CURRENT
		 * moment and that moment's daylight flag decides an ambiguous hour.
		 * See PH7_TzLocalToUtcDst(). */
		if( PH7_TzLocalToUtcSeed(iTzDef,iVal,iOffDef,bDstNow,&iFixed,&iOffAt) ){
			iVal = iFixed;
		}
	}
#endif
	/* Return the timestamp as a 64bit integer */
	ph7_result_int64(pCtx,iVal);
	return PH7_OK;
}
/*
 * string date_default_timezone_get(void)
 *  Gets the default timezone used by all date/time functions in a script.
 */
PH7_PRIVATE int PH7_builtin_date_default_timezone_get(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	ph7_result_string(pCtx,pVm->zDefTz,(int)pVm->nDefTz);
	return PH7_OK;
}
/*
 * bool date_default_timezone_set(string $timezoneId)
 *  Sets the default timezone used by all date/time functions in a script.
 *  php validates against the tz database and stores the id verbatim (get()
 *  echoes back "utc" if that's what was set). With PH7_ENABLE_TZDB off there is
 *  no database to validate against and only UTC and GMT are accepted; every
 *  other id is then rejected with php's invalid-id notice.
 */
PH7_PRIVATE int PH7_builtin_date_default_timezone_set(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	const char *zId;
	int nId;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zId = ph7_value_to_string(apArg[0],&nId);
#ifdef PH7_ENABLE_TZDB
	/* An IDENTIFIER and nothing else. This door does not share the zone grammar
	 * DateTimeZone's constructor has: it skips no leading blank, reads no
	 * `±HH:MM` and consults no abbreviation table, so `+05:00`, ` Europe/Paris`
	 * and `CEST` are all "invalid" here while `new DateTimeZone` takes all
	 * three. The ten names that are BOTH an abbreviation and a zone file are
	 * where that shows: a `CET` default is the FILE, and switches to CEST every
	 * summer, where `new DateTimeZone('CET')` is the fixed +01:00 abbreviation.
	 *
	 * The lookup folds case and the STORED name is the caller's own bytes, the
	 * same rule an identifier has everywhere else -- get() echoes back
	 * `europe/paris`. */
	if( nId > 0 && (sxu32)nId < sizeof(pVm->zDefTz) && PH7_TzFind(zId,nId) >= 0 ){
		SyMemcpy(zId,pVm->zDefTz,(sxu32)nId);
		pVm->zDefTz[nId] = 0;
		pVm->nDefTz = (sxu32)nId;
		pVm->bDefTzExplicit = 1;
		ph7_result_bool(pCtx,1);
		return PH7_OK;
	}
#endif
	if( nId == 3 && (SyStrnicmp(zId,"UTC",3) == 0 || SyStrnicmp(zId,"GMT",3) == 0) ){
		SyMemcpy(zId,pVm->zDefTz,3);
		pVm->zDefTz[3] = 0;
		pVm->nDefTz = 3;
		pVm->bDefTzExplicit = 1;
		ph7_result_bool(pCtx,1);
		return PH7_OK;
	}
	/* ph7_context_throw_error_format prepends "date_default_timezone_set(): "
	 * — exactly php's notice shape here */
	ph7_context_throw_error_format(pCtx,PH7_CTX_NOTICE,"Timezone ID '%.*s' is invalid",nId,zId);
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}

/*
 * The sun trio -- date_sun_info(), date_sunrise() and date_sunset().
 *
 * One solar model answers all three. php's is Paul Schlyter's `sunriset.c`,
 * carried into timelib and reached through `timelib_astro_rise_set_altitude()`;
 * the arithmetic below is that model, and every constant in it was FITTED
 * against /usr/bin/php rather than recalled -- 1386 oracle cases over eleven
 * points, six default zones and three eras agree to the second.
 *
 * Two things about it are not obvious and were both measured:
 *
 *   - The day is the LOCAL calendar date, but the clock the answers are
 *     expressed on is UTC. The base instant is midnight UTC of the day the
 *     script's default zone is on at $timestamp, so the same timestamp asked in
 *     Amsterdam and in Los Angeles is answered for DIFFERENT days -- that is
 *     php, not a rounding artefact.
 *   - The epoch is "2000 Jan 0.0" (JD 2451543.5) and the moment evaluated is
 *     NOON, hence the `+ 0.5`. Using J2000 proper puts every answer ~30 s out,
 *     which is exactly how far the first four fits missed.
 *
 * date_sun_info() and date_sunrise() do NOT agree, and are not supposed to:
 * both ask for the sun's upper limb, but sun_info asks at -35/60 degrees while
 * the pair asks at 90 - $zenith, which the stock directive puts at -50/60. At
 * Amsterdam in June those 15 arcminutes are 133 seconds.
 */
/* Finite in the IEEE-754 sense, without pulling in a C99 isfinite() the tiny
 * builds would have to answer for: an exponent field of all ones is NaN or an
 * infinity, and nothing else is. */
static int DtSunIsFinite(double d)
{
	union { double d; sxu64 u; } v;
	v.d = d;
	return ((v.u >> 52) & 0x7FF) != 0x7FF;
}
#define DT_SUN_DEGRAD  (PH7_PI / 180.0)
#define DT_SUN_RADEG   (180.0 / PH7_PI)
/* The two altitudes the trio asks at, in degrees above the horizon. The
 * twilights are php's own -6/-12/-18 and are asked of the sun's CENTRE. */
#define DT_SUN_RISESET (-35.0 / 60.0)

static double DtSunRev360(double r)
{
	return r - 360.0 * floor(r / 360.0);
}
/* Fold into [-180,180), which is what the hour angle south of the meridian
 * wants; `rev360` would put a pre-noon transit a whole day out. */
static double DtSunRev180(double r)
{
	return r - 360.0 * floor(r / 360.0 + 0.5);
}
/*
 * The sun's ecliptic longitude and its distance in astronomical units, at `d`
 * days from 2000 Jan 0.0. The mean anomaly is folded before the eccentric
 * anomaly is taken from it: left unfolded it grows without bound and the
 * one-term Kepler correction loses its meaning for dates far from the epoch.
 */
static void DtSunPos(double d,double *prLon,double *prDist)
{
	double M,w,e,E,x,y,v;
	M = DtSunRev360(356.0470 + 0.9856002585 * d);
	w = 282.9404 + 4.70935e-5 * d;
	e = 0.016709 - 1.151e-9 * d;
	E = M + e * DT_SUN_RADEG * sin(M * DT_SUN_DEGRAD) * (1.0 + e * cos(M * DT_SUN_DEGRAD));
	x = cos(E * DT_SUN_DEGRAD) - e;
	y = sqrt(1.0 - e * e) * sin(E * DT_SUN_DEGRAD);
	*prDist = sqrt(x * x + y * y);
	v = atan2(y,x) * DT_SUN_RADEG;
	*prLon = v + w;
	if( *prLon > 360.0 ){
		*prLon -= 360.0;
	}
}
/* The same position as a right ascension and a declination. */
static void DtSunRaDec(double d,double *prRA,double *prDec,double *prDist)
{
	double rLon,rObl,x,y,z;
	DtSunPos(d,&rLon,prDist);
	x = *prDist * cos(rLon * DT_SUN_DEGRAD);
	y = *prDist * sin(rLon * DT_SUN_DEGRAD);
	rObl = 23.4393 - 3.563e-7 * d;
	z = y * sin(rObl * DT_SUN_DEGRAD);
	y = y * cos(rObl * DT_SUN_DEGRAD);
	*prRA  = atan2(y,x) * DT_SUN_RADEG;
	*prDec = atan2(z,sqrt(x * x + y * y)) * DT_SUN_RADEG;
}
/* Greenwich mean sidereal time at 0h, degrees. */
static double DtSunGmst0(double d)
{
	return DtSunRev360((180.0 + 356.0470 + 282.9404)
		+ (0.9856002585 + 4.70935e-5) * d);
}
/*
 * The diurnal arc at one altitude. `iBase` is midnight UTC of the local day;
 * the three results come back as HOURS on that day's UTC clock and may fall
 * outside [0,24) -- a rise east of the date line legitimately lands before its
 * own base, and php keeps the timestamp that says so.
 *
 * Returns -1 when the sun never reaches the altitude that day, +1 when it never
 * drops below it, and 0 when it does both. Callers must branch on that rather
 * than on the hours: at rc != 0 the hours are the placeholders 0 and 12, which
 * are perfectly ordinary times.
 */
static int DtSunRiseSet(sxi64 iBase,double rLon,double rLat,double rAltit,
	int bUpperLimb,double *prRise,double *prSet,double *prTransit)
{
	double d,rSid,rRA,rDec,rDist,rSouth,rRadius,rCos,t;
	int rc = 0;
	/* Days from 2000 Jan 0.0 to NOON of the local day, corrected to the
	 * meridian: 2440587.5 is the Julian day of the Unix epoch and 2451543.5
	 * the epoch this model counts from. */
	d = (double)iBase / 86400.0 + (2440587.5 - 2451543.5) + 0.5 - rLon / 360.0;
	rSid = DtSunRev360(DtSunGmst0(d) + 180.0 + rLon);
	DtSunRaDec(d,&rRA,&rDec,&rDist);
	rSouth = 12.0 - DtSunRev180(rSid - rRA) / 15.0;
	/* The sun's apparent radius shrinks as the earth moves away from it, so it
	 * is taken per day and not as a constant. */
	rRadius = 0.2666 / rDist;
	if( bUpperLimb ){
		rAltit -= rRadius;
	}
	rCos = (sin(DT_SUN_DEGRAD * rAltit)
	      - sin(DT_SUN_DEGRAD * rLat) * sin(DT_SUN_DEGRAD * rDec))
	     / (cos(DT_SUN_DEGRAD * rLat) * cos(DT_SUN_DEGRAD * rDec));
	if( rCos >= 1.0 ){
		rc = -1;
		t = 0.0;
	}else if( rCos <= -1.0 ){
		rc = 1;
		t = 12.0;
	}else{
		t = (acos(rCos) * DT_SUN_RADEG) / 15.0;
	}
	*prRise = rSouth - t;
	*prSet  = rSouth + t;
	*prTransit = rSouth;
	return rc;
}
/*
 * Midnight UTC of the day the script's default zone is on at `iTs`. Every
 * answer the trio gives is measured from here, so a zone that moves the local
 * date moves all nine fields by a day -- see the note at the top.
 */
static sxi64 DtSunLocalMidnight(ph7_vm *pVm,sxi64 iTs,sxi32 *piOff)
{
	int iTz = DtDefaultTzIndex(pVm);
	int bDst = 0,nAbbr = 0;
	const char *zAbbr = 0;
	sxi64 iLocal;
	sxi32 iOff = DtTzOffsetOf(iTz,0,iTs,&bDst,&zAbbr,&nAbbr);
	if( piOff ){
		*piOff = iOff;
	}
	iLocal = iTs + iOff;
	/* A floored division: C truncates toward zero, which would put every
	 * pre-1970 instant on the FOLLOWING day. */
	if( iLocal < 0 && (iLocal % 86400) != 0 ){
		return ((iLocal / 86400) - 1) * 86400;
	}
	return (iLocal / 86400) * 86400;
}
/*
 * The hour on the base day as an absolute timestamp. php adds in DOUBLE and
 * truncates the sum, which is not the same as truncating the offset and adding
 * it: a rise east of the meridian has a NEGATIVE offset, and truncating that
 * toward zero rounds it up, putting every such answer one second late. Four of
 * date_sun_info()'s nine fields are that kind of offset, and Sydney read
 * one second late in all four before the addition moved inside the cast.
 */
static sxi64 DtSunStamp(sxi64 iBase,double rHours)
{
	return (sxi64)((double)iBase + rHours * 3600.0);
}
/*
 * A rise/set pair into the result array under php's two names, or the bool that
 * says the sun spent the whole day on one side of the altitude. php answers
 * TRUE for "never set" and FALSE for "never rose", and gives BOTH keys the same
 * bool -- so a caller that tests only one of them still learns which it was.
 */
static void DtSunInfoPair(ph7_context *pCtx,ph7_value *pArray,ph7_value *pWork,
	sxi64 iBase,double rLon,double rLat,double rAltit,int bUpperLimb,
	const char *zBegin,const char *zEnd,double *prTransit)
{
	double rRise,rSet,rTransit;
	int rc = DtSunRiseSet(iBase,rLon,rLat,rAltit,bUpperLimb,&rRise,&rSet,&rTransit);
	if( prTransit ){
		*prTransit = rTransit;
	}
	if( rc != 0 ){
		ph7_value_bool(pWork,rc > 0);
		ph7_array_add_strkey_elem(pArray,zBegin,pWork);
		ph7_value_bool(pWork,rc > 0);
		ph7_array_add_strkey_elem(pArray,zEnd,pWork);
		return;
	}
	ph7_value_int64(pWork,DtSunStamp(iBase,rRise));
	ph7_array_add_strkey_elem(pArray,zBegin,pWork);
	ph7_value_int64(pWork,DtSunStamp(iBase,rSet));
	ph7_array_add_strkey_elem(pArray,zEnd,pWork);
	SXUNUSED(pCtx);
}
/*
 * array date_sun_info(int $timestamp, float $latitude, float $longitude)
 *
 * The nine keys in php's order: the rise/set pair, the transit between them,
 * then the three twilights outward. Only the rise/set pair is asked of the
 * sun's upper limb.
 */
PH7_PRIVATE int PH7_builtin_date_sun_info(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	double rLat,rLon,rTransit = 0.0;
	ph7_value *pArray,*pWork;
	sxi64 iTs,iBase;
	if( nArg < 3 ){
		/* The arity screen has already spoken for the ordinary call; this is
		 * the belt for a direct dispatch. */
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	iTs  = ph7_value_to_int64(apArg[0]);
	rLat = ph7_value_to_double(apArg[1]);
	rLon = ph7_value_to_double(apArg[2]);
	/* php screens these two and NOT the sunrise/sunset pair's, which quietly
	 * answer false instead -- both faces were measured. */
	if( !DtSunIsFinite(rLat) ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"date_sun_info(): Argument #2 ($latitude) must be finite");
	}
	if( !DtSunIsFinite(rLon) ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"date_sun_info(): Argument #3 ($longitude) must be finite");
	}
	pArray = ph7_context_new_array(pCtx);
	pWork  = ph7_context_new_scalar(pCtx);
	if( pArray == 0 || pWork == 0 ){
		ph7_context_throw_error(pCtx,PH7_CTX_ERR,"PH7 is running out of memory");
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	iBase = DtSunLocalMidnight(pCtx->pVm,iTs,0);
	DtSunInfoPair(pCtx,pArray,pWork,iBase,rLon,rLat,DT_SUN_RISESET,1,
		"sunrise","sunset",&rTransit);
	/* The transit is the sun's meridian crossing and happens whether or not it
	 * rose, so it is a timestamp even on a polar day. */
	ph7_value_int64(pWork,DtSunStamp(iBase,rTransit));
	ph7_array_add_strkey_elem(pArray,"transit",pWork);
	DtSunInfoPair(pCtx,pArray,pWork,iBase,rLon,rLat,-6.0,0,
		"civil_twilight_begin","civil_twilight_end",0);
	DtSunInfoPair(pCtx,pArray,pWork,iBase,rLon,rLat,-12.0,0,
		"nautical_twilight_begin","nautical_twilight_end",0);
	DtSunInfoPair(pCtx,pArray,pWork,iBase,rLon,rLat,-18.0,0,
		"astronomical_twilight_begin","astronomical_twilight_end",0);
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * The `date.default_latitude` / `date.default_longitude` / `date.sunrise_zenith`
 * / `date.sunset_zenith` directives, which is where the sunrise/sunset pair
 * takes every argument the caller left null. Read as text and converted here
 * because the ini layer has no float door.
 */
static double DtSunIniFloat(ph7_vm *pVm,const char *zName,double rDefault)
{
	const char *zVal;
	SyBlob sVal;
	double r = rDefault;
	int nVal;
	SyBlobInit(&sVal,&pVm->sAllocator);
	PH7_VmIniGetStr(pVm,zName,&sVal);
	nVal = (int)SyBlobLength(&sVal);
	zVal = (const char *)SyBlobData(&sVal);
	if( nVal > 0 ){
		SyStrToReal(zVal,(sxu32)nVal,(void *)&r,0);
	}
	SyBlobRelease(&sVal);
	return r;
}
/*
 * The body behind date_sunrise() and date_sunset(), which differ only in which
 * end of the arc they return and which zenith directive they default from.
 *
 * Everything here is php's, including the parts that look like oversights and
 * were confirmed against it: a non-finite argument returns FALSE rather than
 * throwing (date_sun_info throws for the same value), the hours are folded into
 * [0,24) for the STRING and DOUBLE shapes but the TIMESTAMP shape ignores
 * $utcOffset entirely, and "the sun never rose" and "the sun never set" are the
 * same answer -- false.
 */
static int DtSunRiseSetDoor(ph7_context *pCtx,int nArg,ph7_value **apArg,
	int bSunset)
{
	double rLat,rLon,rZenith,rUtcOff,rRise,rSet,rTransit,rHours;
	const char *zZenithIni = bSunset ? "date.sunset_zenith" : "date.sunrise_zenith";
	ph7_vm *pVm = pCtx->pVm;
	sxi64 iTs,iBase;
	sxi32 iZoneOff = 0;
	int iFormat = 1 /* SUNFUNCS_RET_STRING */;
	int bUtcOff,rc;
	if( nArg < 1 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	iTs = ph7_value_to_int64(apArg[0]);
	if( nArg > 1 ){
		iFormat = PH7_ValueToIntSat(apArg[1]);
	}
	if( iFormat < 0 || iFormat > 2 ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"%s(): Argument #2 ($returnFormat) must be one of "
			"SUNFUNCS_RET_TIMESTAMP, SUNFUNCS_RET_STRING, or SUNFUNCS_RET_DOUBLE",
			bSunset ? "date_sunset" : "date_sunrise");
	}
	rLat = (nArg > 2 && !ph7_value_is_null(apArg[2]))
		? ph7_value_to_double(apArg[2])
		: DtSunIniFloat(pVm,"date.default_latitude",31.7667);
	rLon = (nArg > 3 && !ph7_value_is_null(apArg[3]))
		? ph7_value_to_double(apArg[3])
		: DtSunIniFloat(pVm,"date.default_longitude",35.2333);
	rZenith = (nArg > 4 && !ph7_value_is_null(apArg[4]))
		? ph7_value_to_double(apArg[4])
		: DtSunIniFloat(pVm,zZenithIni,90.833333);
	/* $utcOffset defaults to the SCRIPT ZONE's offset, not to zero: left null,
	 * the clock face these two answer on is the local one. Defaulting it to
	 * zero instead put every Los Angeles answer eight hours out while UTC --
	 * where the two agree -- read perfectly green. */
	bUtcOff = (nArg > 5 && !ph7_value_is_null(apArg[5]));
	rUtcOff = bUtcOff ? ph7_value_to_double(apArg[5]) : 0.0;
	if( !DtSunIsFinite(rLat) || !DtSunIsFinite(rLon)
	 || !DtSunIsFinite(rZenith) || !DtSunIsFinite(rUtcOff) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	iBase = DtSunLocalMidnight(pVm,iTs,0);
	if( !bUtcOff ){
		/* php reads the zone's offset at the EPOCH, not at $timestamp, so the
		 * clock face these answer on ignores both DST and every rule change
		 * since 1970. It shows: Pacific/Kiritimati has been UTC+14 since 1995
		 * and still defaults to the -10:40 it kept in 1970, and Lord Howe's
		 * +10:30 reads as the +10:00 it was then. Neither is a rounding
		 * artefact and both were measured -- taking the offset at $timestamp
		 * instead left every DST day an hour out. */
		int bDst = 0,nAbbr = 0;
		const char *zAbbr = 0;
		iZoneOff = DtTzOffsetOf(DtDefaultTzIndex(pVm),0,(sxi64)0,&bDst,&zAbbr,&nAbbr);
		rUtcOff = (double)iZoneOff / 3600.0;
	}
	/* Asked at the complement of the zenith and, like date_sun_info(), of the
	 * sun's UPPER LIMB. The two still disagree by ~133 seconds at one place on
	 * one day, because the stock zenith puts the centre 50 arcminutes down
	 * where sun_info asks for 35 -- so the gap is the 15 arcminutes, not a
	 * missing correction. Dropping the correction here instead moved every
	 * answer ~135 seconds the wrong way. */
	rc = DtSunRiseSet(iBase,rLon,rLat,90.0 - rZenith,1,&rRise,&rSet,&rTransit);
	if( rc != 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	rHours = bSunset ? rSet : rRise;
	if( iFormat == 0 /* SUNFUNCS_RET_TIMESTAMP */ ){
		/* $utcOffset is deliberately not applied: a timestamp is already an
		 * absolute instant, and php leaves it alone. */
		ph7_result_int64(pCtx,DtSunStamp(iBase,rHours));
		return PH7_OK;
	}
	rHours += rUtcOff;
	/* Fold into a clock face. php does this for both remaining shapes, so an
	 * offset of -8 reads 19:15 and not -4:44. */
	rHours -= 24.0 * floor(rHours / 24.0);
	if( iFormat == 2 /* SUNFUNCS_RET_DOUBLE */ ){
		ph7_result_double(pCtx,rHours);
		return PH7_OK;
	}
	/* SUNFUNCS_RET_STRING is "H:i" of the folded hour, TRUNCATED -- 3.2628 h
	 * is 03:15 and never 03:16. */
	{
		int iHour = (int)rHours;
		int iMin  = (int)((rHours - (double)iHour) * 60.0);
		if( iHour > 23 ){ iHour = 23; }
		if( iMin > 59 ){ iMin = 59; }
		ph7_result_string_format(pCtx,"%02d:%02d",iHour,iMin);
	}
	return PH7_OK;
}
/*
 * string|int|float|false date_sunrise(int $timestamp, int $returnFormat = SUNFUNCS_RET_STRING,
 *   ?float $latitude = null, ?float $longitude = null, ?float $zenith = null, ?float $utcOffset = null)
 */
PH7_PRIVATE int PH7_builtin_date_sunrise(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return DtSunRiseSetDoor(pCtx,nArg,apArg,0);
}
/* The same door, the other end of the arc. */
PH7_PRIVATE int PH7_builtin_date_sunset(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	return DtSunRiseSetDoor(pCtx,nArg,apArg,1);
}
/* The engine's clock, for the VM's own use (the CLI's REQUEST_TIME_FLOAT). */
PH7_PRIVATE double PH7_VmNowFloat(ph7_vm *pVm)
{
	sytime sTime;
	DateNow(pVm,&sTime);
	return (double)sTime.tm_sec + (double)sTime.tm_usec/(double)SX_USEC_PER_SEC;
}

#else /* PH7_DISABLE_BUILTIN_FUNC */
#include <time.h>
PH7_PRIVATE double PH7_VmNowFloat(ph7_vm *pVm)
{
	(void)pVm;
	return (double)time(0);
}
#endif /* PH7_DISABLE_BUILTIN_FUNC */
