/**
 * SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
/*
 * cli_set_process_title() and cli_get_process_title(): the title `ps` shows.
 *
 * php's CLI keeps it the way most Unix daemons do. At startup it notes how much
 * memory the program's argument strings occupy -- argv[0] onward, as long as the
 * strings lie end to end, and the environment strings that follow them -- moves
 * the environment out of the way, and hands the program a copy of its
 * arguments. A title is then written over that area and padded with NULs, which
 * is what /proc/<pid>/cmdline and `ps` read back. A title as long as the area,
 * or longer, is refused ("Too long"); the title starts out empty. On Windows the
 * title is the console's. A program that never registered its arguments (an
 * embedder that does not call ph7_ps_title_save()) has no title to set.
 *
 * The host calls ph7_ps_title_save() before anything else reads argv; this is
 * PHL's own code for that well-known technique.
 */
#include "ph7int.h"
#include <string.h>
#include <stdlib.h>
#ifdef __WINNT__
#include <windows.h>
#else
#if defined(__APPLE__)
#include <crt_externs.h>
#endif
extern char **environ;
#endif

/* php's reasons, as cli_*_process_title() print them */
#define PS_TITLE_OK              0
#define PS_TITLE_NOT_INITIALIZED 2
#define PS_TITLE_NOT_CONTIGUOUS  3
#define PS_TITLE_WINDOWS_ERROR   4
#define PS_TITLE_TOO_LONG        5

static int s_bTitleInit = 0;         /* the host registered its arguments */
#ifdef __WINNT__
#define PS_TITLE_WIN_MAX 260         /* php's ps_buffer there: MAX_PATH */
static DWORD s_nTitleErr = 0;
#else
static char *s_zTitleArea = 0;       /* the argument strings' memory, or 0 */
static size_t s_nTitleArea = 0;      /* how many bytes of it a title may use */
static size_t s_nTitleLen = 0;       /* the title in it now */
/* The two copies, each one allocation of its pointers and strings: setenv()
 * swaps entries out of the environment's, and nothing reads the arguments'
 * back, so these keep both reachable (volatile, or the store is dropped). */
static char ** volatile s_azArgvCopy = 0;
static char ** volatile s_azEnvCopy = 0;
#endif

#ifndef __WINNT__
/* A NULL-terminated copy of n strings, in one block; 0 when out of memory. */
static char ** PsTitleCopyVector(char **az,int n)
{
	char **azCopy;
	char *z;
	size_t nByte = sizeof(char *) * (size_t)(n + 1);
	int i;
	for( i = 0 ; i < n ; i++ ){
		nByte += strlen(az[i]) + 1;
	}
	azCopy = (char **)malloc(nByte);
	if( azCopy == 0 ){
		return 0;
	}
	z = (char *)&azCopy[n + 1];
	for( i = 0 ; i < n ; i++ ){
		size_t nLen = strlen(az[i]) + 1;
		memcpy(z,az[i],nLen);
		azCopy[i] = z;
		z += nLen;
	}
	azCopy[n] = 0;
	return azCopy;
}
#endif
/*
 * Register the program's arguments: answers the argv the host should go on
 * using -- a copy, since the original strings become the title's storage. On a
 * platform where the area cannot be found the original comes back untouched.
 */
PH7_APIEXPORT char ** ph7_ps_title_save(int argc,char **argv)
{
#ifdef __WINNT__
	SXUNUSED(argc); /* the console holds the title there */
	s_bTitleInit = 1;
	return argv;
#else
	char **azArgv,**azEnv;
	char *zEnd = 0;
	int i,nEnv;
	s_bTitleInit = 1;
	if( argc < 1 || argv == 0 || argv[0] == 0 ){
		return argv;
	}
	/* The argument strings, end to end. */
	for( i = 0 ; i < argc ; i++ ){
		if( i > 0 && zEnd + 1 != argv[i] ){
			return argv;   /* not contiguous: no area, and nothing to protect */
		}
		zEnd = argv[i] + strlen(argv[i]);
	}
	/* ...and the environment strings that carry on from them. */
	for( nEnv = 0 ; environ && environ[nEnv] ; nEnv++ ){
		if( zEnd + 1 == environ[nEnv] ){
			zEnd = environ[nEnv] + strlen(environ[nEnv]);
		}
	}
	/* Move the environment out of the area, and copy the arguments too. */
	azEnv = PsTitleCopyVector(environ,nEnv);
	azArgv = PsTitleCopyVector(argv,argc);
	if( azEnv == 0 || azArgv == 0 ){
		free(azEnv);
		free(azArgv);
		return argv;   /* out of memory this early: leave everything as it was */
	}
	s_azArgvCopy = azArgv;
	s_azEnvCopy = azEnv;
	environ = azEnv;
#if defined(__APPLE__)
	/* Darwin keeps a pointer to argv of its own */
	*_NSGetArgv() = azArgv;
#endif
	s_zTitleArea = argv[0];
	s_nTitleArea = (size_t)(zEnd - argv[0]);
	s_nTitleLen = 0;
	/* the later argument slots point at the area's final NUL */
	for( i = 1 ; i < argc ; i++ ){
		argv[i] = s_zTitleArea + s_nTitleArea;
	}
	return azArgv;
#endif
}
static const char * PsTitleReason(int rc,char *zBuf,int nBuf)
{
	switch( rc ){
	case PS_TITLE_NOT_INITIALIZED: return "Not initialized correctly";
	case PS_TITLE_NOT_CONTIGUOUS:  return "Buffer not contiguous";
	case PS_TITLE_TOO_LONG:        return "Too long";
#ifdef __WINNT__
	case PS_TITLE_WINDOWS_ERROR:
		SyBufferFormat(zBuf,nBuf,"Windows error code: %u",(unsigned int)s_nTitleErr);
		return zBuf;
#endif
	default: break;
	}
	SXUNUSED(zBuf);
	SXUNUSED(nBuf);
	return "Unknown error code";
}
#ifndef __WINNT__
static int PsTitleAvailable(void)
{
	if( !s_bTitleInit ){
		return PS_TITLE_NOT_INITIALIZED;
	}
	if( s_zTitleArea == 0 ){
		return PS_TITLE_NOT_CONTIGUOUS;
	}
	return PS_TITLE_OK;
}
#endif
/* bool cli_set_process_title(string $title) */
static int PH7_builtin_cli_set_process_title(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zTitle;
	int nTitle = 0,rc;
	char zBuf[64];
	SXUNUSED(nArg); /* the signature screen counts the argument */
	zTitle = ph7_value_to_string(apArg[0],&nTitle);
#ifdef __WINNT__
	if( (size_t)nTitle >= PS_TITLE_WIN_MAX ){
		rc = PS_TITLE_TOO_LONG;
	}else if( !s_bTitleInit ){
		rc = PS_TITLE_NOT_INITIALIZED;
	}else{
		WCHAR zWide[PS_TITLE_WIN_MAX];
		int nWide = MultiByteToWideChar(CP_UTF8,0,zTitle,nTitle,zWide,PS_TITLE_WIN_MAX - 1);
		zWide[nWide > 0 ? nWide : 0] = 0;
		rc = SetConsoleTitleW(zWide) ? PS_TITLE_OK : PS_TITLE_WINDOWS_ERROR;
		if( rc != PS_TITLE_OK ){
			s_nTitleErr = GetLastError();
		}
	}
#else
	if( (size_t)nTitle >= s_nTitleArea ){
		rc = PS_TITLE_TOO_LONG;   /* php asks this first, even with no area at all */
	}else{
		rc = PsTitleAvailable();
	}
	if( rc == PS_TITLE_OK ){
		SyMemcpy(zTitle,s_zTitleArea,(sxu32)nTitle);
		/* the rest of the area is NULs, which is how ps reads one argument */
		memset(s_zTitleArea + nTitle,0,s_nTitleArea - (size_t)nTitle);
		s_nTitleLen = (size_t)nTitle;
	}
#endif
	if( rc != PS_TITLE_OK ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"cli_set_process_title had an error: %s",
			PsTitleReason(rc,zBuf,(int)sizeof(zBuf)));
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	ph7_result_bool(pCtx,1);
	return PH7_OK;
}
/* ?string cli_get_process_title() */
static int PH7_builtin_cli_get_process_title(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	char zBuf[64];
	int rc;
	SXUNUSED(nArg);
	SXUNUSED(apArg);
#ifdef __WINNT__
	if( !s_bTitleInit ){
		rc = PS_TITLE_NOT_INITIALIZED;
	}else{
		WCHAR zWide[PS_TITLE_WIN_MAX];
		DWORD nWide = GetConsoleTitleW(zWide,PS_TITLE_WIN_MAX);
		rc = PS_TITLE_OK;
		if( nWide == 0 ){
			s_nTitleErr = GetLastError();
			rc = PS_TITLE_WINDOWS_ERROR;
		}else{
			char zUtf8[PS_TITLE_WIN_MAX * 4];
			int nUtf8 = WideCharToMultiByte(CP_UTF8,0,zWide,(int)nWide,zUtf8,(int)sizeof(zUtf8),0,0);
			ph7_result_string(pCtx,zUtf8,nUtf8 > 0 ? nUtf8 : 0);
			return PH7_OK;
		}
	}
#else
	rc = PsTitleAvailable();
	if( rc == PS_TITLE_OK ){
		ph7_result_string(pCtx,s_zTitleArea,(int)s_nTitleLen);
		return PH7_OK;
	}
#endif
	ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"cli_get_process_title had an error: %s",
		PsTitleReason(rc,zBuf,(int)sizeof(zBuf)));
	ph7_result_null(pCtx);
	return PH7_OK;
}
PH7_PRIVATE void PH7_RegisterPsTitleFunctions(ph7_vm *pVm)
{
	ph7_create_function(&(*pVm),"cli_set_process_title",PH7_builtin_cli_set_process_title,0);
	ph7_create_function(&(*pVm),"cli_get_process_title",PH7_builtin_cli_get_process_title,0);
}
