/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
/*
 * The PHL interpreter is a simple stand-alone PHP interpreter that allows
 * the user to enter and execute PHP files against a PH7 engine.
 * To start the phl program, just type "phl" followed by the name of the PHP file
 * to compile and execute. That is, the first argument is to the interpreter, the rest
 * are scripts arguments, press "Enter" and the PHP code will be executed.
 * If something goes wrong while processing the PHP script due to a compile-time error
 * your error output (STDOUT) should display the compile-time error messages.
 *
 * Usage example of the phl interpreter:
 *   phl hello_world.php
 * Running the interpreter with script arguments
 *    phl scripts/mp3_tag.php /usr/local/path/to/my_mp3s
 *
 * Command line options:
 *   -b: Dump PH7 byte-code instructions
 *   -h: Display this help message
 *
 * The PHL interpreter package includes more than 70 PHP scripts to test ranging from
 * simple hello world programs to XML processing, ZIP archive extracting, MP3 tag extracting,
 * UUID generation, JSON encoding/decoding, INI processing, Base32 encoding/decoding and many
 * more. These scripts are available in the scripts directory from the zip archive.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <locale.h>
#ifndef __WINNT__
#include <signal.h>   /* SIGPIPE — see main() */
#endif
#ifdef __UNIXES__
#include <unistd.h>
#include <sys/stat.h>  /* the -c door has to recognise a directory -- see PHL_OpenIniCandidate */
#endif
/* Make sure this header file is available.*/
#include "ph7.h"
#ifdef PHL_ENABLE_SERVER
#include "server.h"
#endif
#if defined(__WINNT__) && defined(PH7_DEBUG)
#define MINIDUMP_IMPLEMENTATION
#include "minidump.h"
#endif
/*
 * Display an error message and exit.
 */
static void FatalCode(const char *zMsg,int iCode)
{
	puts(zMsg);
	/* Shutdown the library */
	ph7_lib_shutdown();
	/* Exit immediately */
	exit(iCode);
}
/*
 * php-parity default: fatal engine/compile failures exit 255 (php exits 255
 * on a fatal compile error); usage and IO errors use FatalCode(msg, 1)
 * directly, mirroring php's exit 1 for bad invocations / unopenable input.
 */
static void Fatal(const char *zMsg)
{
	FatalCode(zMsg,255);
}
/*
 * Exit 255 without printing anything: used when the diagnostic has already been
 * emitted by the error consumer (a compile/parse error), which is exactly what
 * php does — it prints the parse error and nothing more.
 */
/* The engine this process built, so the silent-fatal exit can give it back:
 * ph7_lib_shutdown() releases the LIBRARY, and an engine instance owns a mutex
 * of its own. Without this the fatal path leaks it, which is invisible in
 * ordinary use (the process is exiting) and turns every leak-detecting run over
 * a corpus that spawns a failing child into a wall of reports. */
static ph7 *pFatalEngine = 0;
static void FatalSilentCode(int iCode)
{
	if( pFatalEngine ){
		ph7_release(pFatalEngine);
		pFatalEngine = 0;
	}
	ph7_lib_shutdown();
	exit(iCode);
}
static void FatalSilent(void)
{
	FatalSilentCode(255);
}
/*
 * Display the banner,a help message and exit.
 */
/*
 * An option's argument, php getopt's two spellings: attached (`-dfoo=bar`,
 * `-r'code'`) or the next word (`-d foo=bar`). The caller has made sure there
 * is one.
 */
static char * OptArg(char **argv,int *pn)
{
	if( argv[*pn][2] != 0 ){
		return &argv[*pn][2];
	}
	return argv[++(*pn)];
}
/*
 * Whether php's CLI could open the file it is asked to read (-w, -s, -F): it
 * refuses one it cannot with "Could not open input file" before running
 * anything. MSVC deprecates fopen() under /W4 /WX; silenced for this call, as
 * PHL_OpenIniCandidate does.
 */
static int PHL_FileReadable(const char *zPath)
{
	FILE *pFile;
#if defined(_MSC_VER) && _MSC_VER >= 1400
#pragma warning(push)
#pragma warning(disable:4996)
#endif
	pFile = fopen(zPath,"rb");
#if defined(_MSC_VER) && _MSC_VER >= 1400
#pragma warning(pop)
#endif
	if( pFile == 0 ){
		return 0;
	}
	fclose(pFile);
	return 1;
}
static void HelpExit(int iCode)
{
	puts("phl [-h|--help|-b|-i|-l|-s|-w|-v|--version|-r code|-B code|-R code|-F file|-E code|--rf name|--rc name|--re name|--ini|--ini=diff|-d name=value|-c inifile|-n] path/to/php_file [script args]");
#ifdef PHL_ENABLE_SERVER
	puts("phl -S host:port [-t docroot] [router.php]");
#endif
	puts("\t-B code / -E code: Run code before / after the lines of standard input");
	puts("\t-b: Dump PH7 byte-code instructions");
	puts("\t-i: Display interpreter information and exit");
	puts("\t-l: Syntax-check (lint) the given file and exit");
	puts("\t-n: Use no php.ini file (phl reads one only when -c names it)");
	puts("\t--ini: Show configuration file names; --ini=diff: INI entries that differ from the built-in default");
	puts("\t-R code / -F file: Run code / the file for each line of standard input ($argn, $argi)");
	puts("\t-r code: Run code from command line (no tags needed)");
	puts("\t-s: Output the given file (or standard input) highlighted as HTML");
	puts("\t-w: Output the given file (or standard input) stripped of comments and whitespace");
#ifdef PHL_ENABLE_SERVER
	puts("\t-S host:port: Start the built-in development server");
	puts("\t-t docroot: Document root for the server (default: current directory)");
#endif
	puts("\t-v, --version: Display version information and exit");
	puts("\t-h, --help: Display this message and exit");
	/* Exit immediately */
	exit(iCode);
}
static void Help(void)
{
	HelpExit(0);
}
/*
 * php getopt's refusal of the command line (php_getopt): which argument, which
 * character of it, and what was wrong -- then the usage, and exit status 1.
 */
static void UsageError(int nArg,int nChar,const char *zWhat,char c)
{
	printf("Error in argument %d, char %d: %s %c\n",nArg,nChar,zWhat,c);
	HelpExit(1);
}
/*
 * Display version information and exit.
 */
static void Version(void)
{
	puts("PHL " PH7_VERSION " (cli) (built " __DATE__ " " __TIME__ ")");
	puts("Copyright (c) 2011-2014 Symisc Systems, 2025 Alexandre Gomes Gaigalas");
	/* Exit immediately */
	exit(0);
}
/*
 * Display interpreter information (php -i) and exit. PHP's CLI -i is plain text
 * (the phpinfo() builtin emits HTML, suited to the web SAPI), so this prints a
 * concise curated subset on the terminal rather than reusing that builtin.
 */
static void Info(void)
{
	printf("phpinfo()\n");
	printf("PHP Version => %s\n\n", PHP_COMPAT_VERSION);
	printf("System => %s\n",
#ifdef __WINNT__
		"Windows NT"
#elif defined(__UNIXES__)
		"UNIX-Like"
#else
		"Other OS"
#endif
	);
	printf("Build Date => %s %s\n", __DATE__, __TIME__);
	printf("PHL Version => %s\n", PH7_VERSION);
	printf("PHP SAPI => cli\n");
	/* Exit immediately */
	exit(0);
}
#ifdef __WINNT__
#include <Windows.h>
#else
/* Assume UNIX */
#include <unistd.h>
#include <limits.h>
#endif
/* The process environment, which php CLI copies into $_SERVER and $_ENV. */
static char **PHL_Environ(void)
{
#ifdef __WINNT__
	return _environ;
#else
	extern char **environ;
	return environ;
#endif
}
/*
 * The following define is used by the UNIX built and have
 * no particular meaning on windows.
 */
#ifndef STDOUT_FILENO
#define STDOUT_FILENO	1
#endif
#ifndef STDERR_FILENO
#define STDERR_FILENO	2
#endif
#ifndef PATH_MAX
#define PATH_MAX 4096
#endif
static char zPhlBinaryPath[PATH_MAX];
/*
 * Expand callback for the PHP_BINARY constant.
 * pUserData points to the resolved binary path.
 */
static void PHL_PhpBinaryConst(ph7_value *pVal,void *pUserData)
{
	ph7_value_string(pVal,(const char *)pUserData,-1);
}
/*
 * Resolve the absolute path of the running interpreter.
 * Falls back to argv[0] verbatim (e.g. bare PATH invocation):
 * consumers spawning it again go through the shell, which re-resolves it.
 */
static const char * PHL_ResolveBinaryPath(const char *zArgv0)
{
#ifdef __WINNT__
	DWORD nLen = GetModuleFileNameA(0,zPhlBinaryPath,(DWORD)sizeof(zPhlBinaryPath));
	if( nLen > 0 && nLen < sizeof(zPhlBinaryPath) ){
		return zPhlBinaryPath;
	}
#else
	if( realpath(zArgv0,zPhlBinaryPath) != 0 ){
		return zPhlBinaryPath;
	}
#endif
	return zArgv0;
}
/*
 * VM output consumer callback.
 * Each time the virtual machine generates some outputs,the following
 * function gets called by the underlying virtual machine to consume
 * the generated output.
 * All this function does is redirecting the VM output to STDOUT.
 * This function is registered later via a call to ph7_vm_config()
 * with a configuration verb set to: PH7_VM_CONFIG_OUTPUT.
 */
static int Output_Consumer(const void *pOutput,unsigned int nOutputLen,void *pUserData /* Unused */)
{
	(void)pUserData;
#ifdef __WINNT__
	BOOL rc;
	rc = WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),pOutput,(DWORD)nOutputLen,0,0);
	if( !rc ){
		/* Abort processing */
		return PH7_ABORT;
	}
#else
	ssize_t nWr;
	nWr = write(STDOUT_FILENO,pOutput,nOutputLen);
	if( nWr < 0 ){
		/* Abort processing */
		return PH7_ABORT;
	}
#endif /* __WINT__ */
	/* All done,VM output was redirected to STDOUT */
	return PH7_OK;
}
/*
 * VM diagnostics consumer (PH7_VM_CONFIG_ERR_STREAM): the log copy of a runtime
 * warning/notice/deprecation and the uncaught-exception fatal go here — STDERR —
 * so program STDOUT stays clean, matching stock CLI php.
 */
static int Error_Consumer(const void *pOutput,unsigned int nOutputLen,void *pUserData /* Unused */)
{
	(void)pUserData;
#ifdef __WINNT__
	BOOL rc;
	rc = WriteFile(GetStdHandle(STD_ERROR_HANDLE),pOutput,(DWORD)nOutputLen,0,0);
	if( !rc ){
		/* Abort processing */
		return PH7_ABORT;
	}
#else
	ssize_t nWr;
	nWr = write(STDERR_FILENO,pOutput,nOutputLen);
	if( nWr < 0 ){
		/* Abort processing */
		return PH7_ABORT;
	}
#endif /* __WINNT__ */
	/* All done, VM diagnostics were redirected to STDERR */
	return PH7_OK;
}
/*
 * Parse an unsigned-long testing knob from the environment (PHL_MAX_ALLOC /
 * PHL_MAX_INPUT / PHL_MAX_RECURSION / PHL_MAX_NATIVE_DEPTH). Returns 1 and writes
 * *pOut on a valid, strictly-positive, fully-numeric value clamped to
 * [uFloor, uCeil]; returns
 * 0 (leaving *pOut untouched) when the var is unset, empty, non-numeric, has
 * trailing garbage, or is zero — so a typo like "-1" or "abc" is ignored
 * rather than silently reinterpreted (strtoul would wrap "-1" to ULONG_MAX).
 */
static int PHL_EnvULong(const char *zName,unsigned long uFloor,unsigned long uCeil,unsigned long *pOut)
{
	const char *zVal = getenv(zName);
	char *zEnd = 0;
	unsigned long uMax;
	if( zVal == 0 || zVal[0] == 0 ){
		return 0;
	}
	/* Reject a leading sign outright: strtoul silently negates "-1" to
	 * ULONG_MAX, turning a typo into an effectively-unlimited cap. */
	if( zVal[0] == '-' || zVal[0] == '+' ){
		return 0;
	}
	errno = 0;
	uMax = strtoul(zVal,&zEnd,10);
	if( errno != 0 || zEnd == zVal || *zEnd != 0 || uMax == 0 ){
		return 0; /* non-numeric, trailing junk, overflow, or zero */
	}
	if( uMax < uFloor ){
		uMax = uFloor;
	}
	if( uMax > uCeil ){
		uMax = uCeil;
	}
	*pOut = uMax;
	return 1;
}
/*
 * php's ini scanner is not line-oriented, and a php.ini VALUE is not a line.
 * A quoted run is a scanner STATE that keeps going past the newline, so where
 * one directive's value ends -- and what line the next directive is on -- are
 * properties of the whole SOURCE:
 *
 *   . `x = 'a<NL>b'` is one raw string carrying a newline, and the rest of the
 *     file parses normally behind it. Reading a line at a time stored `'a` and
 *     called it a syntax error.
 *   . A quote with no partner runs to the end of the source and takes every
 *     directive behind it down with it -- silently when the value in front of
 *     it had already reduced (`x = (1)'`), as php's own parser does.
 *   . Only the double-quoted run moves the line counter over the newlines it
 *     ate; php's raw-string rule is a single regex match that never touches it.
 *     So a refusal below `x = "a<NL>b"` is dated one line lower than the same
 *     one below `x = 'a<NL>b'`.
 *
 * So walk the source once and hand the engine each directive with the line it
 * was written on. The value grammar itself lives in vm.c (VmIniEvalValue) and is
 * handed exactly the bytes php's scanner would have given its parser: the value
 * text with its quoted runs intact, without the comment or the newline that
 * closes the directive, and running to the end of the source when a quote never
 * closes.
 */
static const char * PHL_IniSkipEol(const char *z,const char *zEnd)
{
	while( z < zEnd && z[0] != '\n' && z[0] != '\r' ){
		z++;
	}
	return z;
}
static const char * PHL_IniEatEol(const char *z,const char *zEnd)
{
	if( z < zEnd && z[0] == '\r' ){
		z++;
	}
	if( z < zEnd && z[0] == '\n' ){
		z++;
	}
	return z;
}
/*
 * Hand one directive over. The value's TEXT is what travels: the engine runs
 * php's ini value grammar over it, which is what turns `E_ALL & ~E_NOTICE` into
 * a number, `On` into "1" and a quoted run into its literal bytes -- so
 * unquoting here would hand that grammar a constant name where php hands it
 * four letters.
 */
static void PHL_ApplyIniValue(ph7 *pEngine,const char *zName,size_t nName,
	const char *zVal,size_t nVal,const char *zFile,unsigned int nLine,int iStop)
{
	char zNameBuf[128];
	char zStack[512];
	char *zValue = zStack;   /* heap-backed past what the stack buffer holds */
	if( nName == 0 || nName >= sizeof(zNameBuf) ){
		return;
	}
	memcpy(zNameBuf,zName,nName);
	zNameBuf[nName] = 0;
	if( nVal + 1 > sizeof(zStack) ){
		/* php has no ceiling on an ini value, and a real one can be long:
		 * PHPUnit hands its child a ~700-byte redaction pattern. Truncating
		 * at a fixed width stored half a value, and cutting one in the
		 * middle of a quoted run made the whole directive a syntax error. */
		zValue = (char *)malloc(nVal + 1);
		if( zValue == 0 ){
			return;
		}
	}
	if( nVal > 0 ){
		memcpy(zValue,zVal,nVal);
	}
	zValue[nVal] = 0;
	ph7_config(pEngine,PH7_CONFIG_INI_ENTRY,zNameBuf,zValue,zFile,nLine,iStop);
	if( zValue != zStack ){
		free(zValue);
	}
}
/*
 * Hand over a `[` php's scanner never closes. It stands in the queue where a
 * directive would, carries no name, and takes the whole source down with it.
 */
static void PHL_RefuseIniSource(ph7 *pEngine,const char *zFile,unsigned int nLine,int iStop)
{
	ph7_config(pEngine,PH7_CONFIG_INI_ENTRY,"","",zFile,nLine,iStop);
}
/*
 * Hand over the text standing where php's scanner reads a directive NAME,
 * ahead of whatever is made of it. php's INITIAL is not "everything up to the
 * `=`": it has a rule for each of its bool words in front of the one that
 * reads a LABEL, and a dozen bytes of its punctuation are tokens no statement
 * of its grammar starts with -- so `on = 1` and `x]y = 1` refuse the source
 * from here down where `onx = 1` and `x.y = 1` are ordinary entries. The
 * engine owns that table, next to the value grammar that shares its bool
 * words; a second copy of it out here would drift away from it.
 */
static void PHL_ScreenIniStmt(ph7 *pEngine,const char *zStmt,size_t nStmt,
	const char *zFile,unsigned int nLine)
{
	char zStack[512];
	char *zText = zStack;
	if( nStmt + 1 > sizeof(zStack) ){
		zText = (char *)malloc(nStmt + 1);
		if( zText == 0 ){
			return;
		}
	}
	if( nStmt > 0 ){
		memcpy(zText,zStmt,nStmt);
	}
	zText[nStmt] = 0;
	ph7_config(pEngine,PH7_CONFIG_INI_ENTRY,zText,"",zFile,nLine,PH7_INI_STOP_STMT);
	if( zText != zStack ){
		free(zText);
	}
}
/*
 * Hand over a `${` run found inside a section NAME, from its `$` to the end of
 * the source. php's ST_VARNAME and ST_VAR_FALLBACK are reached from its section
 * state and from its value state alike -- one run, one grammar, one set of
 * refusals -- so the screen is the engine's own variable rule rather than a
 * second reading of it out here. The engine answers nothing at all when php
 * reads the substitution, and the source's refusal when it does not; either way
 * the entry stands in the queue ahead of everything the header is followed by,
 * so a refused `${` takes those down the way any other ini error does.
 */
static void PHL_ScreenIniVar(ph7 *pEngine,const char *zRun,size_t nRun,
	const char *zFile,unsigned int nLine)
{
	char zStack[512];
	char *zText = zStack;
	if( nRun + 1 > sizeof(zStack) ){
		zText = (char *)malloc(nRun + 1);
		if( zText == 0 ){
			return;
		}
	}
	if( nRun > 0 ){
		memcpy(zText,zRun,nRun);
	}
	zText[nRun] = 0;
	ph7_config(pEngine,PH7_CONFIG_INI_ENTRY,zText,"",zFile,nLine,
		PH7_INI_STOP_SECTION_VAR);
	if( zText != zStack ){
		free(zText);
	}
}
/*
 * How far one `${` run reaches, with z on its `$`. Answers the byte behind the
 * `}` that closes it, or 0 when nothing does. Only the EXTENT is decided here:
 * whether php reads the run at all is the engine's answer (PHL_ScreenIniVar),
 * and where the two readings could differ the engine has already refused the
 * source -- so the walk only has to land on the same `}` for a run php accepts.
 * That is the name run, which stops at a byte its LABEL cannot hold and carries
 * no escapes, and then the fallback behind a `:-`, which keeps a `\<byte>` pair
 * whole, takes a nested `${}` and a double-quoted run, and ends at anything
 * else. Only the double-quoted run moves *pnLine, exactly as it does in a value.
 */
static const char * PHL_IniVarRun(const char *z,const char *zEnd,unsigned int *pnLine)
{
	z += 2;   /* `${` */
	/* The name run's own end is the engine's table, but a run php ACCEPTS can
	 * only end on the `}` that closes it or on the `:-` that opens a fallback:
	 * every other byte that ends a LABEL is then standing where the grammar
	 * wants one of those two, which is a refusal the engine has already named.
	 * So the walk needs neither the table nor a copy of it. */
	while( z < zEnd && z[0] != '}' ){
		if( z[0] == ':' && &z[1] < zEnd && z[1] == '-' ){
			break;
		}
		z++;
	}
	if( z < zEnd && z[0] == ':' && &z[1] < zEnd && z[1] == '-' ){
		z += 2;
		while( z < zEnd ){
			int c = (unsigned char)z[0];
			if( c == '}' ){
				break;
			}
			if( c == '\\' && &z[1] < zEnd ){
				z += 2;
				continue;
			}
			if( c == '$' && &z[1] < zEnd && z[1] == '{' ){
				z = PHL_IniVarRun(z,zEnd,pnLine);
				if( z == 0 ){
					return 0;
				}
				continue;
			}
			if( c == '"' ){
				const char *zQ = &z[1];
				while( zQ < zEnd && zQ[0] != '"' ){
					if( zQ[0] == '\\' && &zQ[1] < zEnd ){
						zQ += 2;
						continue;
					}
					if( zQ[0] == '\n' || zQ[0] == '\r' ){
						zQ = PHL_IniEatEol(zQ,zEnd);
						(*pnLine)++;
						continue;
					}
					zQ++;
				}
				if( zQ >= zEnd ){
					return 0;
				}
				z = &zQ[1];
				continue;
			}
			if( c == '\n' || c == '\r' || c == ';' || c == '\'' ){
				break;
			}
			z++;
		}
	}
	if( z >= zEnd || z[0] != '}' ){
		return 0;
	}
	return &z[1];
}
/*
 * php's ST_SECTION_VALUE and ST_OFFSET are one run, and `[s]` and `a[s]` are
 * the two statements that open it: SECTION_VALUE_CHARS, a backslash carrying
 * whatever byte is behind it (a newline included), a raw `'` run, a
 * double-quoted run and a `${}` -- closed by `]` and by nothing else. A newline
 * does not close it and neither does a `;`: both leave the scanner with no rule
 * to match at all, which is php's end of INPUT, so a `[` that never meets its
 * bracket refuses the whole source from there down and a `]` written further
 * down does not rescue it.
 *
 * Answers the byte behind the `]`, or 0 with *piBad naming the refusal. Only a
 * double-quoted run moves *pnLine -- php's raw-string rule is one regex match
 * that never touches the counter -- and it moves it whether or not the run is
 * the thing that fails, so a refusal below a name carrying a quoted newline is
 * dated where the counter got to.
 *
 * A `${` inside the name is handed to the engine as it is walked over, in the
 * order the names hold them: php's substitution is one grammar wherever it is
 * written, and reading it out here instead would be a second copy of it.
 */
static const char * PHL_IniBracketRun(ph7 *pEngine,const char *zFile,
	const char *z,const char *zEnd,unsigned int *pnLine,int *piBad)
{
	*piBad = PH7_INI_STOP_SECTION;
	while( z < zEnd ){
		int c = (unsigned char)z[0];
		if( c == ']' ){
			return &z[1];
		}
		if( c == '\n' || c == '\r' || c == ';' ){
			return 0;   /* out of rules, and the source with it */
		}
		if( c == '"' ){
			const char *zQ = &z[1];
			while( zQ < zEnd && zQ[0] != '"' ){
				if( zQ[0] == '\\' && &zQ[1] < zEnd ){
					zQ += 2;
					continue;
				}
				if( zQ[0] == '\n' || zQ[0] == '\r' ){
					zQ = PHL_IniEatEol(zQ,zEnd);
					(*pnLine)++;
					continue;
				}
				zQ++;
			}
			if( zQ >= zEnd ){
				/* the quote is what ran out, and php names what it wanted
				 * instead of the `]` it never reached */
				*piBad = PH7_INI_STOP_SECTION_STR;
				return 0;
			}
			z = &zQ[1];
			continue;
		}
		if( c == '\'' ){
			const char *zQ = &z[1];
			while( zQ < zEnd && zQ[0] != '\'' ){
				zQ++;
			}
			/* php's raw rule wants at least one byte inside the quotes, so an
			 * empty `''` matches nothing at all and the run dies on the quote
			 * itself -- still `expecting ']'`, on the line the counter is on. */
			if( zQ >= zEnd || zQ == &z[1] ){
				return 0;
			}
			z = &zQ[1];
			continue;
		}
		if( c == '$' && &z[1] < zEnd && z[1] == '{' ){
			unsigned int nAt = *pnLine;
			const char *zAfter = PHL_IniVarRun(z,zEnd,pnLine);
			PHL_ScreenIniVar(pEngine,z,(size_t)(zEnd - z),zFile,nAt);
			if( zAfter == 0 ){
				/* Nothing closed it, so the screen just queued is a refusal
				 * whatever else the name holds: the `]` this run will not
				 * reach is never reported, because the entry above takes the
				 * source down before that one is applied. */
				return 0;
			}
			z = zAfter;
			continue;
		}
		if( c == '\\' && &z[1] < zEnd ){
			z += 2;   /* whatever it is, a newline included, uncounted */
			continue;
		}
		z++;
	}
	return 0;
}
/*
 * Hand over an offset statement whose `]` was not followed by an `=`. zStmt is
 * what stands where php's parser wants that `=`, to the end of its line; the
 * engine owns the table that names the token in it.
 */
static void PHL_RefuseIniOffset(ph7 *pEngine,const char *zStmt,size_t nStmt,
	const char *zFile,unsigned int nLine,int bEof)
{
	char zStack[512];
	char *zText = zStack;
	if( nStmt + 1 > sizeof(zStack) ){
		nStmt = sizeof(zStack) - 1;   /* the token is at the front of it */
	}
	if( nStmt > 0 ){
		memcpy(zText,zStmt,nStmt);
	}
	zText[nStmt] = 0;
	ph7_config(pEngine,PH7_CONFIG_INI_ENTRY,zText,"",zFile,nLine,
		bEof ? PH7_INI_STOP_OFFSET_EOF : PH7_INI_STOP_OFFSET);
}
/*
 * Walk one whole php.ini source -- a -c file's bytes, or the buffer php's CLI
 * builds out of every -d -- and apply the directives it holds. nLine is the line
 * the first byte sits on: 1 for a file, and 6 for the -d buffer (see the caller).
 */
static void PHL_ScanIniSource(ph7 *pEngine,const char *zSrc,size_t nSrc,
	const char *zFile,unsigned int nLine)
{
	const char *z = zSrc;
	const char *zEnd = &zSrc[nSrc];
	while( z < zEnd ){
		const char *zName,*zNameEnd,*zVal,*zValEnd;
		unsigned int nDir;
		int bRunaway = 0;
		int iStop;
		int bTab = 0;
		int bOffset = 0;
		const char *zBlank = z;
		while( z < zEnd && (z[0] == ' ' || z[0] == '\t') ){
			bTab = bTab || z[0] == '\t';
			z++;
		}
		if( z >= zEnd ){
			break;
		}
		if( z[0] == '\n' || z[0] == '\r' ){
			z = PHL_IniEatEol(z,zEnd);
			nLine++;
			continue;
		}
		if( z[0] == ';' || z[0] == '#' ){
			/* comments: the newline behind them is counted above */
			z = PHL_IniSkipEol(z,zEnd);
			continue;
		}
		/* Which rule ate the blank run decides what statement this is. php's
		 * `{TABS_AND_SPACES}*[=]` and its comment and newline rules outrun
		 * everything, so a run in front of one of those is gone whatever it
		 * held. Failing them, only a run holding a TAB reaches the rule that
		 * throws a run away: a SPACES-only run is inside the `{LABEL}` or the
		 * `{LABEL}"["` behind it, which then trims it back off the name. So
		 * `\t[s]` is a section header and `  [s]` is the OFFSET `  `["s"] --
		 * an entry when an `=` follows it, and a syntax error when none does. */
		if( z[0] != '=' && !bTab ){
			z = zBlank;
		}
		if( z[0] == '[' ){
			/* A section NAME is one scanner run, and the only thing that closes
			 * it is the `]`. A newline does not: php's rule has none, so a `[`
			 * with no `]` behind it on its own line runs out of source and
			 * refuses the file -- `unexpected end of file, expecting ']'`,
			 * dated where the run stopped, with every directive ABOVE it still
			 * standing and every one below it inside a header that never closed.
			 * A `]` written further down does not rescue it. Inside the name a
			 * double-quoted run hides a `]` AND crosses newlines (counting
			 * them, as it does in a value); a raw `'` run and a `${}` hide one
			 * without counting; and a backslash carries the byte behind it,
			 * the newline included. */
			unsigned int nSec;
			int iBad;
			const char *zAfter;
			z++;
			nSec = nLine;
			zAfter = PHL_IniBracketRun(pEngine,zFile,z,zEnd,&nSec,&iBad);
			if( zAfter == 0 ){
				PHL_RefuseIniSource(pEngine,zFile,nSec,iBad);
				return;
			}
			nLine = nSec;
			z = zAfter;
			/* php's rule for the `]` that closes a header eats the blanks
			 * behind it, eats a newline when one is there, and counts a line
			 * either way. So a directive written on the header's own line is
			 * read like any other -- `[s] precision=9` sets precision -- and
			 * a refusal below a header that did not end its own line is dated
			 * one line lower than it was typed. */
			while( z < zEnd && (z[0] == ' ' || z[0] == '\t') ){
				z++;
			}
			if( z < zEnd && (z[0] == '\n' || z[0] == '\r') ){
				z = PHL_IniEatEol(z,zEnd);
			}
			nLine++;
			continue;
		}
		nDir = nLine;
		zName = z;
		/* php's `{LABEL}` is a run of LABEL_CHARs, and a TAB is not one: it
		 * ends the name and the statement with it, so `xx\tprecision=9` is a
		 * bare label php drops and then an ordinary entry. The bytes its
		 * operators and brackets are made of are not LABEL_CHARs either, but
		 * they travel INSIDE the text handed over below -- the engine owns the
		 * table that says which of them refuse the source -- and only the
		 * three that open a statement of their own stop the run out here. */
		while( z < zEnd && z[0] != '=' && z[0] != '\n' && z[0] != '\r'
		 && z[0] != '\t' && z[0] != ';' && z[0] != '[' ){
			z++;
		}
		if( z < zEnd && z[0] == '\t' ){
			/* `{TABS_AND_SPACES}*[=]` outruns the rule that throws a blank run
			 * away, so a TAB with nothing but blanks between it and an `=` is
			 * still this directive's; anything else behind it is a statement of
			 * its own, and this one ends here carrying no value. */
			const char *zPeek = z;
			while( zPeek < zEnd && (zPeek[0] == ' ' || zPeek[0] == '\t') ){
				zPeek++;
			}
			if( zPeek < zEnd && zPeek[0] == '=' ){
				z = zPeek;
			}
		}
		bOffset = z < zEnd && z[0] == '[';
		zNameEnd = z;
		while( zNameEnd > zName && (zNameEnd[-1] == ' ' || zNameEnd[-1] == '\t') ){
			zNameEnd--;
		}
		if( !bOffset ){
			/* ...and php's entry trims the name at BOTH ends: the spaces the
			 * label run took in front of it go too (` precision = 9` sets
			 * precision) */
			while( zName < zNameEnd && zName[0] == ' ' ){
				zName++;
			}
		}
		if( bOffset ){
			/* `{LABEL}"["` is one token, so the `[` goes to the engine WITH the
			 * run in front of it: that is how it tells `on[x] = 1`, an entry
			 * whose bool word the offset rule outran, from `x&y[z] = 1`, whose
			 * `&` ended the LABEL long before any offset could form. */
			unsigned int nOff = nLine;
			const char *zAfter;
			int iBad;
			PHL_ScreenIniStmt(pEngine,zName,(size_t)(z + 1 - zName),zFile,nDir);
			zAfter = PHL_IniBracketRun(pEngine,zFile,&z[1],zEnd,&nOff,&iBad);
			if( zAfter == 0 ){
				PHL_RefuseIniSource(pEngine,zFile,nOff,iBad);
				return;
			}
			nLine = nOff;
			z = zAfter;
			zNameEnd = z;
			/* `TC_OFFSET option_offset ']' '='` is the only statement php's
			 * grammar builds out of an offset. Its `]` eats no newline and
			 * counts no line, so what follows is read at a statement position
			 * on this very line -- and anything but an `=` there refuses the
			 * source under the token that state makes of it. */
			{
				const char *zPeek = z;
				while( zPeek < zEnd && (zPeek[0] == ' ' || zPeek[0] == '\t') ){
					zPeek++;
				}
				if( zPeek >= zEnd || zPeek[0] != '=' ){
					const char *zLine = PHL_IniSkipEol(z,zEnd);
					PHL_RefuseIniOffset(pEngine,z,(size_t)(zLine - z),
						zFile,nLine,zLine >= zEnd);
					return;
				}
				z = zPeek;
			}
		}
		/* An `=` with nothing in front of it leaves the run empty, and php's
		 * scanner has a token there all the same. An offset was screened above,
		 * with the `[` that decides how its run is read. */
		if( !bOffset ){
			PHL_ScreenIniStmt(pEngine,zName,
				zNameEnd > zName ? (size_t)(zNameEnd - zName) : (size_t)(z < zEnd ? 1 : 0),
				zFile,nDir);
		}
		if( z >= zEnd || z[0] != '=' ){
			/* php's php.ini callback ignores a statement that carries no
			 * value, so a bare name neither defines the entry nor sets it to
			 * "1" -- `parse_ini_string("precision")` is the empty array on
			 * both sides of the fence for the same reason. */
			continue;
		}
		z++;   /* past the '=' */
		zVal = z;
		while( z < zEnd ){
			int c = (unsigned char)z[0];
			if( c == '\n' || c == '\r' || c == ';' ){
				break;
			}
			if( c == '"' ){
				const char *zQ = &z[1];
				unsigned int nEat = 0;
				while( zQ < zEnd && zQ[0] != '"' ){
					if( zQ[0] == '\\' && &zQ[1] < zEnd ){
						/* a tool that has to put a quote in a value writes `\"` */
						zQ += 2;
						continue;
					}
					if( zQ[0] == '\n' || zQ[0] == '\r' ){
						zQ = PHL_IniEatEol(zQ,zEnd);
						nEat++;
						continue;
					}
					zQ++;
				}
				nLine += nEat;
				if( zQ >= zEnd ){
					bRunaway = 1;
					z = zEnd;
					break;
				}
				z = &zQ[1];
				continue;
			}
			if( c == '\'' ){
				const char *zQ = &z[1];
				while( zQ < zEnd && zQ[0] != '\'' ){
					zQ++;
				}
				if( zQ >= zEnd ){
					bRunaway = 1;
					z = zEnd;
					break;
				}
				z = &zQ[1];   /* no line counting: the raw rule is one match */
				continue;
			}
			if( c == '$' ){
				/* php's VALUE_CHARS unit `("$"[^{])` carries the byte behind
				 * the `$` whatever that byte is -- the NEWLINE included -- and
				 * one more when it is a backslash. So a value whose last byte
				 * is `$` does not end at its own line: it eats the newline and
				 * runs on into the text below, which is how `x=a$` reaches the
				 * next directive's `=` and refuses the file there. The line
				 * counter does NOT move for it: only php's own NEWLINE rule
				 * counts, and this newline went to the value scanner instead,
				 * so a refusal below a run-on is dated one line short of where
				 * it was typed. A `$` with nothing behind it matches nothing at
				 * all, and the value stops in front of it. */
				if( &z[1] >= zEnd ){
					break;
				}
				if( z[1] == '{' ){
					z++;   /* `${NAME}` is its own production, not this unit */
					continue;
				}
				z += z[1] == '\\' && &z[2] < zEnd ? 3 : 2;
				continue;
			}
			z++;
		}
		zValEnd = z;
		iStop = PH7_INI_STOP_EOF;
		if( !bRunaway ){
			/* the `;` comment, and the newline that closes the directive, are
			 * the scanner's own tokens rather than part of the value */
			int bComment = z < zEnd && z[0] == ';';
			z = PHL_IniSkipEol(z,zEnd);
			/* Which of the two php refuses a value that merely ran out under.
			 * Its NEWLINE rule counts the line it eats, so a directive closed by
			 * one is dated a line low; a source that ends without one has no
			 * newline to give, and a comment left hanging there matches nothing
			 * at all -- what the parser gets then is the end of the input. */
			iStop = z < zEnd ? PH7_INI_STOP_EOL
				: bComment ? PH7_INI_STOP_COMMENT : PH7_INI_STOP_EOF;
		}
		PHL_ApplyIniValue(pEngine,zName,(size_t)(zNameEnd - zName),
			zVal,(size_t)(zValEnd - zVal),zFile,nDir,iStop);
	}
}
/*
 * One -d, as php's ini builder writes it into that buffer: `name=value` and a
 * newline, with the value wrapped in double quotes whenever its first byte is
 * not alphanumeric and not already a quote -- php's own workaround, applied to
 * the argv text before any trimming, and what makes `-d 'x=(E_ALL) ^ E_NOTICE'`
 * and `-d 'x=~~2'` store their own text where the same lines in a -c file are
 * expressions. A bare `-d name` is written `name=1`. Returns the bytes written.
 */
static size_t PHL_IniDefineLine(const char *zPair,char *zOut)
{
	const char *zEq = strchr(zPair,'=');
	size_t n;
	if( zEq == 0 ){
		n = strlen(zPair);
		memcpy(zOut,zPair,n);
		memcpy(&zOut[n],"=1\n",sizeof("=1\n")-1);
		return n + sizeof("=1\n") - 1;
	}
	{
		const char *zV = &zEq[1];
		size_t nHead = (size_t)(zEq - zPair) + 1;   /* the name and its '=' */
		size_t nV = strlen(zV);
		int bQuote = zV[0] != 0 && zV[0] != '"' && zV[0] != '\''
		          && !((zV[0] >= '0' && zV[0] <= '9')
		            || (zV[0] >= 'a' && zV[0] <= 'z')
		            || (zV[0] >= 'A' && zV[0] <= 'Z'));
		memcpy(zOut,zPair,nHead);
		n = nHead;
		if( bQuote ){
			zOut[n++] = '"';
		}
		if( nV > 0 ){
			memcpy(&zOut[n],zV,nV);
			n += nV;
		}
		if( bQuote ){
			zOut[n++] = '"';
		}
		zOut[n++] = '\n';
		return n;
	}
}
/*
 * Expand one path to the absolute, canonical name php would quote for it.
 * php runs the php.ini it opened through expand_filepath(), so `.`, `..` and a
 * symlink are all resolved before the name reaches a diagnostic or
 * php_ini_loaded_file(). Writes a heap string to *pzOut (caller frees) and
 * returns TRUE; on failure leaves *pzOut alone and returns FALSE, and the raw
 * argument is used instead -- the file is already open by then, so there is
 * nothing to report and php has no answer for this case either.
 */
static int PHL_ExpandPath(const char *zPath,char **pzOut)
{
	char *zReal = 0;
#ifdef __UNIXES__
	zReal = realpath(zPath,0);    /* POSIX: malloc'd result */
#endif
#ifdef __WINNT__
	zReal = _fullpath(0,zPath,0); /* MSVC CRT: malloc'd absolute path */
#endif
	if( zReal ){
		*pzOut = zReal;
		return 1;
	}
	(void)zPath;
	return 0;
}
/*
 * Open one php.ini candidate, refusing a directory the way php's loader does:
 * it stats the name first and only ever fopen()s a non-directory. Without that,
 * a `-c <dir>` would load no directives in silence -- an opened directory reads
 * zero bytes -- where php loads the php.ini inside it.
 * Returns the handle and writes the canonical name to *pzName.
 */
static FILE * PHL_OpenIniCandidate(const char *zPath,char **pzName)
{
	FILE *pFile;
#ifdef __UNIXES__
	/* Only POSIX needs asking: fopen() there OPENS a directory and then reads
	 * nothing. The Windows CRT refuses one outright, which is the same answer. */
	struct stat sBuf;
	if( stat(zPath,&sBuf) != 0 || (sBuf.st_mode & S_IFMT) == S_IFDIR ){
		return 0;
	}
#endif
	/* MSVC deprecates fopen() in favour of fopen_s() under /W4 /WX. The CRT call
	 * is what every other host here uses and its failure is handled right below,
	 * so silence the one call rather than the file (builtin_date.c's precedent). */
#if defined(_MSC_VER) && _MSC_VER >= 1400
#pragma warning(push)
#pragma warning(disable:4996)
#endif
	pFile = fopen(zPath,"rb");
#if defined(_MSC_VER) && _MSC_VER >= 1400
#pragma warning(pop)
#endif
	if( pFile == 0 ){
		return 0;
	}
	if( !PHL_ExpandPath(zPath,pzName) ){
		*pzName = 0;
	}
	return pFile;
}
/*
 * Find the php.ini a -c argument names, exactly where php looks for it. The
 * argument is first tried as a FILE; anything else -- a directory, a name that
 * is not there -- makes php fall through to its ini SEARCH PATH, which under
 * `-c` is the argument itself, and there it asks for `php-<sapi>.ini` and then
 * `php.ini`. So `-c /etc/php` reads `/etc/php/php-cli.ini` if there is one.
 * Nothing found is not an error: php starts on its built-in defaults and says
 * nothing, on either stream.
 */
static FILE * PHL_FindIniFile(const char *zPath,char **pzName)
{
	static const char * const azInDir[] = { "php-cli.ini", "php.ini" };
	size_t nPath = strlen(zPath);
	FILE *pFile;
	unsigned int i;
	if( nPath < 1 ){
		return 0;
	}
	pFile = PHL_OpenIniCandidate(zPath,pzName);
	if( pFile ){
		return pFile;
	}
	for( i = 0 ; i < sizeof(azInDir)/sizeof(azInDir[0]) ; ++i ){
		size_t nTry = nPath + 1 + strlen(azInDir[i]) + 1;
		char *zTry = (char *)malloc(nTry);
		if( zTry == 0 ){
			return 0;
		}
		snprintf(zTry,nTry,"%s/%s",zPath,azInDir[i]);
		pFile = PHL_OpenIniCandidate(zTry,pzName);
		free(zTry);
		if( pFile ){
			return pFile;
		}
	}
	return 0;
}
/*
 * Load php.ini directives from a -c argument. Read whole: a value may span lines
 * (see PHL_ScanIniSource), so no line of it can be read on its own.
 */
static void PHL_LoadIniFile(ph7 *pEngine,const char *zPath)
{
	char *zSrc;
	char *zName = 0;
	long nSize;
	size_t nRead;
	FILE *pFile = PHL_FindIniFile(zPath,&zName);
	if( pFile == 0 ){
		/* php reads no file and starts on its defaults, in silence. */
		return;
	}
	if( fseek(pFile,0,SEEK_END) != 0 || (nSize = ftell(pFile)) < 0
	 || fseek(pFile,0,SEEK_SET) != 0 ){
		fclose(pFile);
		free(zName);
		return;
	}
	zSrc = (char *)malloc((size_t)nSize + 1);
	if( zSrc == 0 ){
		fclose(pFile);
		free(zName);
		return;
	}
	nRead = fread(zSrc,1,(size_t)nSize,pFile);
	fclose(pFile);
	zSrc[nRead] = 0;
	/* Every reader of this file's name -- a refusal the ini grammar dates, and
	 * php_ini_loaded_file() -- gets the same canonical string. */
	ph7_config(pEngine,PH7_CONFIG_INI_FILE,zName ? zName : zPath);
	PHL_ScanIniSource(pEngine,zSrc,nRead,zName ? zName : zPath,1);
	free(zSrc);
	free(zName);
}
/*
 * Return TRUE when standard input is a pipe/redirect rather than an interactive
 * terminal. php reads the script from stdin in exactly that case; a terminal
 * would block waiting for input, so there we keep the usage error instead.
 */
static int PHL_StdinIsPipe(void)
{
#ifdef __UNIXES__
	return !isatty(0);
#else
	return 0;
#endif
}
/*
 * Slurp all of standard input into a heap buffer (NUL-terminated). Returns the
 * buffer (caller owns it, though the process exits shortly after) and writes the
 * byte length to *pnLen, or NULL on allocation failure.
 */
static char * PHL_SlurpStdin(int *pnLen)
{
	size_t nCap = 8192, nUsed = 0;
	char *zBuf = (char *)malloc(nCap);
	if( zBuf == 0 ){ return 0; }
	for(;;){
		size_t nRd;
		if( nUsed + 4096 + 1 > nCap ){
			char *zNew;
			nCap *= 2;
			zNew = (char *)realloc(zBuf, nCap);
			if( zNew == 0 ){ free(zBuf); return 0; }
			zBuf = zNew;
		}
		nRd = fread(zBuf + nUsed, 1, 4096, stdin);
		nUsed += nRd;
		if( nRd < 4096 ){ break; }
	}
	zBuf[nUsed] = 0;
	*pnLen = (int)nUsed;
	return zBuf;
}
/*
 * The php.ini directives the command line names: the -c file first, then every
 * -d over it in CLI order (php's precedence). The CLI applies them to its engine
 * before anything is compiled; the built-in server applies the same ones to the
 * engine its request VMs are born from.
 */
static void PHL_ApplyIniSources(ph7 *pEngine,const char *zIniFile,const char **azIniDefine,int nIniDefine)
{
	if( zIniFile ){
		PHL_LoadIniFile(pEngine,zIniFile);
	}
	if( nIniDefine > 0 ){
		/* php's CLI SAPI joins every -d into ONE buffer for zend_parse_ini_string(),
		 * prefixed by five lines of its own hardcoded startup ini (php_cli.c's
		 * HARDCODED_INI: html_errors, implicit_flush, output_buffering,
		 * max_execution_time, max_input_time) -- so the first -d is on line 6 and
		 * a directive's line, in the "on line N" a refusal warns about, is 5 plus
		 * its 1-based position among every -d php was given.
		 *
		 * Join them the same way rather than applying each on its own: they are
		 * ONE scanner input, so a quoted run one -d opens keeps going into the
		 * next one's text exactly as it would inside a file. `-d "x='a" -d "y=b'"`
		 * is a single raw string spanning both, and an unterminated `"` in the
		 * first swallows every -d behind it. */
		size_t nCap = 0, nUsed = 0;
		char *zBuf;
		int i;
		for( i = 0 ; i < nIniDefine ; i++ ){
			nCap += strlen(azIniDefine[i]) + sizeof("\"\"=1\n");
		}
		zBuf = (char *)malloc(nCap);
		if( zBuf ){
			for( i = 0 ; i < nIniDefine ; i++ ){
				nUsed += PHL_IniDefineLine(azIniDefine[i],&zBuf[nUsed]);
			}
			PHL_ScanIniSource(pEngine,zBuf,nUsed,"Unknown",6);
			free(zBuf);
		}
	}
}
#ifdef PHL_ENABLE_SERVER
/* The -c/-d directives, carried to the built-in server's engine. */
typedef struct PHL_IniSources PHL_IniSources;
struct PHL_IniSources {
	const char *zIniFile;
	const char **azIniDefine;
	int nIniDefine;
};
static void PHL_ServerConfigure(ph7 *pEngine,void *pArg)
{
	PHL_IniSources *p = (PHL_IniSources *)pArg;
	PHL_ApplyIniSources(pEngine,p->zIniFile,p->azIniDefine,p->nIniDefine);
}
#endif
/*
 * Main program: Compile and execute the PHP file.
 */
int main(int argc,char **argv)
{
	ph7 *pEngine; /* PH7 engine */
	ph7_vm *pVm;  /* Compiled PHP program */
	int dump_vm = 0;    /* Dump VM instructions if TRUE */
	int run_code = 0;    /* Run inline code if TRUE */
	int ini_report = 0;  /* php's --ini (1) / --ini=diff (2): report, run nothing */
	int lint_mode = 0;   /* Syntax-check only (-l) if TRUE */
	int src_mode = 0;    /* php's source modes: 1 strips the file (-w), 2 highlights it (-s) */
	int stdin_loop = 0;  /* php's per-line stdin mode (-B/-R/-F/-E) */
	const char *zScriptFile = 0; /* the script -f named */
	char *zPendingRest = 0;      /* a flag bundle's remainder, visited next */
	int iPendingArg = 0;
	int iBundle = 0;             /* flags of the current word already handled */
	const char *zLoopBegin = 0, *zLoopRun = 0, *zLoopFile = 0, *zLoopEnd = 0;
	const char *zRunCode = 0; /* Inline code string */
	int stdin_code = 0;       /* Execute a script read from stdin if TRUE */
	char *zStdinCode = 0;     /* Script slurped from stdin */
	int nStdinCode = 0;       /* Length of the stdin script */
	int dash_dash = 0;        /* Saw `--`: read from stdin, rest are script args */
#ifdef PHL_ENABLE_SERVER
	int server_mode = 0;        /* Start built-in server if TRUE */
	const char *zServerAddr = 0; /* host:port string */
	const char *zDocRoot = ".";  /* Document root */
#endif
	int n;              /* Script arguments */
	int rc;
	const char *azIniDefine[64]; /* -d name=value directives, in order */
	int nIniDefine = 0;
	const char *zIniFile = 0;    /* -c php.ini path */
	/* php's CLI ignores SIGPIPE for the whole process, and this is PHL's CLI: a
	 * write to a pipe or socket whose reader is gone then answers EPIPE instead of
	 * KILLING the interpreter, which is the answer every php program is written
	 * against. The disposition is inherited across fork AND exec, so it is also
	 * what a proc_open() child runs with -- `cat` writing into a pipe the script
	 * has closed exits 1 with a write error under php, where a default SIGPIPE
	 * kills it and proc_close() reports 141. The networking subsystem used to set
	 * this lazily at the first socket, so a program that opened none never had it. */
#if defined(SIGPIPE) && defined(SIG_IGN)
	signal(SIGPIPE,SIG_IGN);
#endif
	/* php's own module startup pins LC_CTYPE to C.UTF-8 and leaves every other
	 * category at C, whatever the environment says -- so `setlocale(LC_CTYPE,'0')`
	 * answers "C.UTF-8" under php on a box with the locale and "C" on one without,
	 * and never the LANG the shell exported. That is observable on its own, and it
	 * also decides the encoding ext/gettext hands an answer back in when nothing
	 * called bind_textdomain_codeset(). The engine LIBRARY does not touch the
	 * process locale; this is the CLI, which is PHL's SAPI. */
	if( setlocale(LC_CTYPE,"C.UTF-8") == 0 ){
		setlocale(LC_CTYPE,"C");
	}
	/* php's CLI keeps its process title in the memory the argument strings came
	 * in (cli_set_process_title), so from here on the program reads a copy. */
	argv = ph7_ps_title_save(argc,argv);
	/* Process interpreter arguments first*/
	for(n = 1 ; n < argc || zPendingRest ; ++n ){
		int c;
		if( zPendingRest ){
			/* the rest of a bundle (`-nq`): the same word, one flag on */
			n = iPendingArg;
			argv[n] = zPendingRest;
			zPendingRest = 0;
			iBundle++;
		}else{
			iBundle = 0;
		}
		if( argv[n][0] == '-' && argv[n][1] != 0 && argv[n][1] != '-' && argv[n][2] != 0
		 && strchr("blmnqCeHswhvi?",argv[n][1]) != 0 ){
			/* php's getopt reads `-nq` as `-n -q`: a flag that takes no argument
			 * is handled alone, and what follows it is visited next */
			size_t nWord = strlen(argv[n]);
			char *zRest = (char *)malloc(nWord);
			char *zOne = (char *)malloc(3);
			if( zRest && zOne ){
				zRest[0] = '-';
				memcpy(&zRest[1],&argv[n][2],nWord - 1);
				zOne[0] = '-';
				zOne[1] = argv[n][1];
				zOne[2] = 0;
				argv[n] = zOne;
				zPendingRest = zRest;
				iPendingArg = n;
			}
		}
		if( argv[n][0] != '-' || argv[n][1] == 0 ){
			/* No more interpreter arguments: a lone `-` is no option either --
			 * php takes it as the name of the script */
			break;
		}
		/* php's long spellings of its short options (php_cli.c OPTIONS[]), and
		 * the long aliases of the reflection ones: rewritten to the spelling the
		 * loop below reads. php's getopt also takes `--name=value`, attached the
		 * way `-dvalue` is. */
		if( argv[n][1] == '-' && argv[n][2] != 0 ){
			static const struct { const char *zLong; char cShort; const char *zAs; } aLong[] = {
				{ "interactive", 'a', 0 }, { "process-begin", 'B', 0 }, { "no-chdir", 'C', 0 },
				{ "php-ini", 'c', 0 }, { "define", 'd', 0 }, { "process-end", 'E', 0 },
				{ "profile-info", 'e', 0 }, { "process-file", 'F', 0 }, { "file", 'f', 0 },
				{ "info", 'i', 0 }, { "syntax-check", 'l', 0 }, { "modules", 'm', 0 },
				{ "no-php-ini", 'n', 0 }, { "no-header", 'q', 0 }, { "process-code", 'R', 0 },
				{ "hide-args", 'H', 0 }, { "run", 'r', 0 }, { "syntax-highlight", 's', 0 },
				{ "syntax-highlighting", 's', 0 }, { "server", 'S', 0 }, { "docroot", 't', 0 },
				{ "strip", 'w', 0 }, { "usage", 'h', 0 },
				{ "rfunction", 0, "--rf" }, { "rclass", 0, "--rc" }, { "rextension", 0, "--re" },
				{ "rzendextension", 0, "--rz" }, { "rextinfo", 0, "--ri" },
			};
			const char *zName = &argv[n][2];
			const char *zEq = strchr(zName, '=');
			size_t nName = zEq ? (size_t)(zEq - zName) : strlen(zName), k;
			for( k = 0; k < sizeof(aLong) / sizeof(aLong[0]); k++ ){
				if( strlen(aLong[k].zLong) == nName && strncmp(aLong[k].zLong, zName, nName) == 0 ){
					break;
				}
			}
			if( k < sizeof(aLong) / sizeof(aLong[0]) ){
				if( aLong[k].zAs ){
					if( zEq == 0 ){
						argv[n] = (char *)aLong[k].zAs;
					}
				}else{
					size_t nVal = zEq ? strlen(zEq + 1) : 0;
					char *zShort = (char *)malloc(nVal + 3);
					if( zShort ){
						zShort[0] = '-';
						zShort[1] = aLong[k].cShort;
						if( zEq ){
							memcpy(&zShort[2], zEq + 1, nVal);
						}
						zShort[nVal + 2] = 0;
						argv[n] = zShort;
					}
				}
			}
		}
		/* Check for long options */
		if( argv[n][1] == '-' ){
			if( argv[n][2] == 0 ){
				/* php CLI parity: a bare `--` ends interpreter options; the
				 * script is read from stdin and everything after `--` becomes
				 * the script's own arguments ($argv[1..]). */
				dash_dash = 1;
				n++;
				break;
			}
			if( strcmp(argv[n], "--version") == 0 ){
				Version();
			}else if( strcmp(argv[n], "--help") == 0 ){
				Help();
			}else if( strcmp(argv[n], "--ini") == 0 ){
				/* php CLI parity: the configuration files this run read. Nothing
				 * runs; the empty program below only builds the VM the report
				 * reads its directives from. */
				ini_report = 1;
				zRunCode = "";
				run_code = 1;
			}else if( strncmp(argv[n], "--ini=", sizeof("--ini=")-1) == 0 && argv[n][6] != 0 ){
				/* `--ini=diff`: the directives whose value is not the built-in
				 * default. Any other argument is php's refusal, on stdout. */
				if( strcmp(&argv[n][6], "diff") != 0 ){
					fputs("Unknown argument for --ini\n", stdout);
					return 1;
				}
				ini_report = 2;
				zRunCode = "";
				run_code = 1;
			}else if( strcmp(argv[n], "--rf") == 0 || strcmp(argv[n], "--rc") == 0 ){
				/* php CLI parity: `--rf <function>` / `--rc <class>` print the
				 * Reflection export (the __toString machinery is byte-exact vs
				 * php) and exit 1 with `Exception: <message>` when the target
				 * does not exist. Implemented as an inline snippet riding the
				 * -r code path; the NAME is charset-validated (identifier +
				 * namespace separators) so it embeds safely in the snippet. */
				static char zReflCode[768];
				const char *zWhat = (argv[n][3] == 'f') ? "ReflectionFunction" : "ReflectionClass";
				const char *zName;
				const char *zChk;
				if( n + 1 >= argc ){
					FatalCode("Missing name argument for --rf/--rc",1);
				}
				zName = argv[++n];
				for( zChk = zName ; *zChk ; zChk++ ){
					char ch = *zChk;
					if( !(ch == '_' || ch == '\\'
					   || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')
					   || (ch >= '0' && ch <= '9')) ){
						FatalCode("Invalid name for --rf/--rc",1);
					}
				}
				if( strlen(zName) > 250 ){
					FatalCode("Name too long for --rf/--rc",1);
				}
				{
					/* Double the namespace separators: inside the snippet's
					 * double-quoted string a lone backslash could form an
					 * escape sequence ("App\name" -> newline). */
					static char zEsc[512];
					char *pOut = zEsc;
					for( zChk = zName ; *zChk ; zChk++ ){
						if( *zChk == '\\' ){
							*pOut++ = '\\';
						}
						*pOut++ = *zChk;
					}
					*pOut = 0;
					snprintf(zReflCode,sizeof(zReflCode),
						"try { echo new %s(\"%s\"), \"\\n\"; } catch (Throwable $e) { echo \"Exception: \", $e->getMessage(), \"\\n\"; exit(1); }",
						zWhat,zEsc);
				}
				zRunCode = zReflCode;
				run_code = 1;
			}else if( strcmp(argv[n], "--re") == 0 ){
				/* php CLI parity: `--re <extension>` prints the module's whole
				 * Reflection export. An extension NAME is not an identifier --
				 * php has `Zend OPcache` and `pdo_sqlite` -- so the charset is
				 * --rz's, and the refusal is ReflectionExtension's own. */
				static char zExtCode[768];
				const char *zName;
				const char *zChk;
				if( n + 1 >= argc ){
					FatalCode("Missing name argument for --re",1);
				}
				zName = argv[++n];
				for( zChk = zName ; *zChk ; zChk++ ){
					char ch = *zChk;
					if( !(ch == '_' || ch == ' ' || ch == '.' || ch == '-'
					   || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')
					   || (ch >= '0' && ch <= '9')) ){
						FatalCode("Invalid name for --re",1);
					}
				}
				if( strlen(zName) > 250 ){
					FatalCode("Name too long for --re",1);
				}
				snprintf(zExtCode,sizeof(zExtCode),
					"try { echo new ReflectionExtension(\"%s\"), \"\n\"; }"
					" catch (Throwable $e) { echo \"Exception: \", $e->getMessage(), \"\n\"; exit(1); }",
					zName);
				zRunCode = zExtCode;
				run_code = 1;
			}else if( strcmp(argv[n], "--rz") == 0 ){
				/* php CLI parity: `--rz <name>` reflects a ZEND extension. PHL
				 * loads none, so every name is the refusal php prints for one
				 * it does not have -- which is ReflectionZendExtension's own
				 * constructor, reached the way --rf/--rc reach theirs. */
				static char zZendCode[768];
				const char *zName;
				const char *zChk;
				if( n + 1 >= argc ){
					FatalCode("Missing name argument for --rz",1);
				}
				zName = argv[++n];
				for( zChk = zName ; *zChk ; zChk++ ){
					char ch = *zChk;
					if( !(ch == '_' || ch == ' ' || ch == '.' || ch == '-'
					   || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')
					   || (ch >= '0' && ch <= '9')) ){
						FatalCode("Invalid name for --rz",1);
					}
				}
				if( strlen(zName) > 250 ){
					FatalCode("Name too long for --rz",1);
				}
				snprintf(zZendCode,sizeof(zZendCode),
					"try { echo new ReflectionZendExtension(\"%s\"), \"\n\"; }"
					" catch (Throwable $e) { echo \"Exception: \", $e->getMessage(), \"\n\"; exit(1); }",
					zName);
				zRunCode = zZendCode;
				run_code = 1;
			}else{
				/* Unknown long option: php's getopt reads it as `-` wanting an
				 * argument */
				UsageError(n,1,"no argument for option",'-');
			}
			continue;
		}
		c = argv[n][1];
		if( c == 'b' ){
			/* Dump byte-code instructions */
			dump_vm = 1;
		}else if( c == 'l' ){
			/* Syntax-check only (lint) the file arguments that follow. php
			 * takes -l only in its standard mode: after -r, -w or -s it is
			 * ignored. */
			if( !run_code && !src_mode && !stdin_loop ){
				lint_mode = 1;
			}
		}else if( c == 'w' || c == 's' ){
			/* php's source modes: the file stripped of comments and whitespace
			 * (-w, zend_strip) or highlighted (-s), never run. They replace -l,
			 * the later of the two wins, and after -r they are refused. */
			if( run_code || stdin_loop ){
				fputs(c == 'w' ? "Source stripping only works for files.\n"
					: "Source highlighting only works for files.\n",stdout);
				return 1;
			}
			src_mode = c == 'w' ? 1 : 2;
			lint_mode = 0;
		}else if( c == 'i' ){
			/* Display interpreter information and exit */
			Info();
		}else if( c == 'm' ){
			/* php CLI parity: `-m` lists the loaded modules, php's two sections
			 * and its case-insensitive order. PHL loads no Zend extension, so
			 * that section is always the header and nothing under it -- which
			 * is php's own shape for a build with none. Rides the -r code path
			 * the way --rf/--rc do. */
			zRunCode =
				"$m = get_loaded_extensions();"
				"usort($m, 'strcasecmp');"
				"echo \"[PHP Modules]\n\";"
				"foreach ($m as $x) { echo $x, \"\n\"; }"
				"echo \"\n[Zend Modules]\n\";"
				"foreach (get_loaded_extensions(true) as $x) { echo $x, \"\n\"; }"
				"echo \"\n\";";
			run_code = 1;
		}else if( c == 'f' ){
			/* `-f <file>` names the script, and the options go on after it --
			 * a `--` among them ends them and is consumed, where after a
			 * positional script name it is the script's first argument */
			if( run_code || stdin_loop ){
				fputs("Either execute direct code, process stdin or use a file.\n",stdout);
				return 1;
			}
			if( zScriptFile ){
				fputs("You can use -f only once.\n",stdout);
				return 1;
			}
			if( argv[n][2] == 0 && n + 1 >= argc ){
				UsageError(n,2 + iBundle,"no argument for option",'f');
			}
			zScriptFile = OptArg(argv,&n);
			continue;
		}else if( c == 'r' ){
			/* Run inline PHP code from next argument (php -r style) */
			if( lint_mode || src_mode || stdin_loop ){
				/* php's param_mode_conflict: -r after -l, -w, -s or the stdin
				 * loop's options is refused. */
				fputs("Either execute direct code, process stdin or use a file.\n",stdout);
				return 1;
			}
			if( argv[n][2] == 0 && n + 1 >= argc ){
				/* Missing code argument */
				UsageError(n,2 + iBundle,"no argument for option",'r');
			}
			zRunCode = OptArg(argv,&n);
			run_code = 1;
		}else if( c == 'S' ){
			/* Start built-in development server */
#ifdef PHL_ENABLE_SERVER
			if( argv[n][2] == 0 && n + 1 >= argc ){
				UsageError(n,2 + iBundle,"no argument for option",'S');
			}
			zServerAddr = OptArg(argv,&n);
			server_mode = 1;
#else
			Fatal("Built-in server not available (compiled without PHL_ENABLE_SERVER)");
#endif
		}else if( c == 't' ){
			/* Set document root for the server */
#ifdef PHL_ENABLE_SERVER
			if( argv[n][2] == 0 && n + 1 >= argc ){
				UsageError(n,2 + iBundle,"no argument for option",'t');
			}
			zDocRoot = OptArg(argv,&n);
#else
			Fatal("Built-in server not available (compiled without PHL_ENABLE_SERVER)");
#endif
		}else if( c == 'v' ){
			/* Display version */
			Version();
		}else if( c == 'd' ){
			/* php CLI parity: -d name=value defines a php.ini entry
			 * (repeatable; applied to the VM after compile, in order). */
			if( argv[n][2] == 0 && n + 1 >= argc ){
				UsageError(n,2 + iBundle,"no argument for option",'d');
			}
			if( nIniDefine < (int)(sizeof(azIniDefine)/sizeof(azIniDefine[0])) ){
				azIniDefine[nIniDefine++] = OptArg(argv,&n);
			}else{
				FatalCode("Too many -d directives",1);
			}
		}else if( c == 'n' ){
			/* php's -n: no php.ini files. phl searches for none to begin with, and
			 * php's -n still reads the one a -c names, so there is nothing to undo. */
		}else if( c == 'c' ){
			/* php CLI parity: -c file loads php.ini directives from a file
			 * (name=value lines; [sections] and ;/# comments ignored). */
			if( argv[n][2] == 0 && n + 1 >= argc ){
				UsageError(n,2 + iBundle,"no argument for option",'c');
			}
			zIniFile = OptArg(argv,&n);
		}else if( c == 'B' || c == 'R' || c == 'F' || c == 'E' ){
			/* php's per-line stdin mode: -B code before the input, -R code (or
			 * -F file) for each line, -E code after it. Each once; any other mode
			 * before them is the conflict. */
			const char **pzSlot = c == 'B' ? &zLoopBegin : c == 'E' ? &zLoopEnd
				: c == 'R' ? &zLoopRun : &zLoopFile;
			if( argv[n][2] == 0 && n + 1 >= argc ){
				UsageError(n,2 + iBundle,"no argument for option",(char)c);
			}
			if( stdin_loop ){
				if( (c == 'R' || c == 'F') ? (zLoopRun || zLoopFile) : *pzSlot != 0 ){
					fputs(c == 'B' ? "You can use -B only once.\n" : c == 'E' ? "You can use -E only once.\n"
						: "You can use -R or -F only once.\n",stdout);
					return 1;
				}
			}else if( run_code || lint_mode || src_mode ){
				fputs("Either execute direct code, process stdin or use a file.\n",stdout);
				return 1;
			}
			stdin_loop = 1;
			*pzSlot = OptArg(argv,&n);
		}else if( c == 'q' || c == 'C' || c == 'e' || c == 'H' ){
			/* php accepts these and they change nothing a script here can see:
			 * no CGI headers to drop (-q), no directory to keep (-C), no profiler
			 * to inform (-e), and the argument strings hidden from ps (-H) are
			 * the process title's copy */
			continue;
		}else if( c == 'h' || c == '?' ){
			/* Display a help message and exit */
			Help();
		}else{
			UsageError(n,2 + iBundle,"option not found",(char)c);
		}
	}
	if( zScriptFile ){
		/* the -f script takes the place a positional script name has: the
		 * words left after the options are its arguments */
		char **azNew = (char **)malloc(sizeof(char *) * (size_t)(argc + 2));
		int k;
		if( azNew == 0 ){
			FatalCode("Out of memory",1);
		}
		for( k = 0 ; k < n ; k++ ){
			azNew[k] = argv[k];
		}
		azNew[n] = (char *)zScriptFile;
		for( k = n ; k < argc ; k++ ){
			azNew[k + 1] = argv[k];
		}
		azNew[argc + 1] = 0;
		argv = azNew;
		argc++;
		dash_dash = 0;
	}
#ifdef PHL_ENABLE_SERVER
	if( server_mode ){
		/* Parse host:port from zServerAddr */
		char zHost[256];
		int iPort = 0;
		const char *zColon;
		const char *zRouter = 0;
		zColon = strrchr(zServerAddr, ':');
		if( zColon == 0 ){
			FatalCode("Invalid address format. Use host:port (e.g., localhost:8080)",1);
		}
		{
			int nHostLen = (int)(zColon - zServerAddr);
			if( nHostLen >= (int)sizeof(zHost) ) nHostLen = (int)sizeof(zHost) - 1;
			memcpy(zHost, zServerAddr, nHostLen);
			zHost[nHostLen] = 0;
		}
		iPort = atoi(zColon + 1);
		if( iPort <= 0 || iPort > 65535 ){
			FatalCode("Invalid port number",1);
		}
		/* Check for optional router script */
		if( n < argc ){
			zRouter = argv[n];
		}
		{
			PHL_IniSources sIni;
			sIni.zIniFile = zIniFile;
			sIni.azIniDefine = azIniDefine;
			sIni.nIniDefine = nIniDefine;
			return phl_serve(zHost, iPort, zDocRoot, zRouter, PHL_ResolveBinaryPath(argv[0]),
				PHL_ServerConfigure, &sIni);
		}
	}
#endif
	if( stdin_loop ){
		/* php opens a -F file before anything runs, and a file it cannot open
		 * ends the run there */
		if( zLoopFile && !PHL_FileReadable(zLoopFile) ){
			fprintf(stderr,"Could not open input file: %s\n",zLoopFile);
			return 1;
		}
		/* the main program is empty: the loop runs after it */
		zRunCode = "";
		run_code = 1;
	}
	if( src_mode ){
		/* The file named, else standard input -- which php's scanner opens like
		 * a file, so it goes through one (the two functions open a path) */
		static char zSrcCode[8448];
		const char *zFn = src_mode == 1 ? "echo php_strip_whitespace" : "highlight_file";
		if( n < argc && !dash_dash ){
			char zLit[8192];
			const char *z = argv[n];
			int k = 0;
			if( !PHL_FileReadable(argv[n]) ){
				fprintf(stderr,"Could not open input file: %s\n",argv[n]);
				return 1;
			}
			for( ; *z && k < (int)sizeof(zLit) - 3 ; z++ ){
				if( *z == '\\' || *z == '\'' ){
					zLit[k++] = '\\';
				}
				zLit[k++] = *z;
			}
			zLit[k] = 0;
			snprintf(zSrcCode,sizeof(zSrcCode),"%s('%s');",zFn,zLit);
		}else{
			snprintf(zSrcCode,sizeof(zSrcCode),
				"$f = tempnam(sys_get_temp_dir(), 'phl');"
				" file_put_contents($f, file_get_contents('php://stdin'));"
				" %s($f); unlink($f);",zFn);
		}
		zRunCode = zSrcCode;
		run_code = 1;
	}
	if( (n >= argc || dash_dash) && !run_code ){
		/* No file and no -r: php reads the script from stdin. `--` forces this
		 * (rest are script args); otherwise only when stdin is a pipe/redirect
		 * (an interactive terminal would just block). */
		if( dash_dash || PHL_StdinIsPipe() ){
			zStdinCode = PHL_SlurpStdin(&nStdinCode);
			if( zStdinCode == 0 ){
				FatalCode("IO error while reading standard input",1);
			}
			stdin_code = 1;
		}else{
			puts("Missing PHP file to compile");
			Help();
		}
	}

#if defined(__WINNT__) && defined(PH7_DEBUG)
	/* Install an unhandled exception minidump handler for Windows debug builds */
	CreateMiniDumpOnUnHandledException();
#endif
	/* Allocate a new PH7 engine instance */
	rc = ph7_init(&pEngine);
	pFatalEngine = pEngine;
	if( rc != PH7_OK ){
		/*
		 * If the supplied memory subsystem is so sick that we are unable
		 * to allocate a tiny chunk of memory,there is no much we can do here.
		 */
		Fatal("Error while allocating a new PH7 engine instance");
	}
	/* Compile-time diagnostics go to STDERR, where php's log copy goes. This used
	 * to be Output_Consumer, i.e. STDOUT -- so `phl -l bad.php` printed the parse
	 * error into program output, and anything capturing a script's stdout read
	 * php's stderr text as data. It is a FALLBACK channel: once the VM's own
	 * streams are wired below, the engine routes each copy to the right one, and
	 * this only serves the window in which the main script's own compile creates
	 * the VM. */
	ph7_config(pEngine,PH7_CONFIG_ERR_OUTPUT,
		Error_Consumer, /* Compile-time diagnostic consumer (STDERR) */
		0 /* NULL: Callback Private data */
		);
	/* ...and the program-output stream the DISPLAY copy of that same diagnostic
	 * takes, which php puts on STDOUT. Also a fallback: the VM's own output
	 * consumer is installed below, and does not exist while the main script is
	 * being compiled. */
	ph7_config(pEngine,PH7_CONFIG_OUTPUT,
		Output_Consumer, /* Compile-time DISPLAY copy consumer (STDOUT) */
		0 /* NULL: Callback Private data */
		);
	/* Report script run-time errors (now default behavior), then the php.ini
	 * directives, and all of it BEFORE anything is compiled -- which is where php
	 * reads php.ini. These used to be applied to the finished VM, i.e. after the
	 * main script's own compile had already raised every diagnostic it was going
	 * to: `-d display_errors=1` never moved a parse error onto stdout, and
	 * `-d log_errors=0` never took one off stderr, whatever php did. The -c file
	 * comes first and -d overrides it in CLI order (php's precedence), and the
	 * whole queue lands after the error-report default so `-d error_reporting=0`
	 * can still lower it. */
	ph7_config(pEngine,PH7_CONFIG_ERR_REPORT);
	/* php's CLI turns html_errors off before it reads any php.ini
	 * (php_cli.c's HARDCODED_INI); a -c file or a -d can turn it back on. The
	 * built-in server keeps php's own default, on. */
	ph7_config(pEngine,PH7_CONFIG_INI_ENTRY,"html_errors","0",(const char *)0,0u,PH7_INI_STOP_EOL);
	PHL_ApplyIniSources(pEngine,zIniFile,azIniDefine,nIniDefine);
	/* Optional per-allocation memory cap (PHL_MAX_ALLOC=bytes). Used to
	 * deterministically exercise out-of-memory paths (see tests/ph7/003-stress).
	 * Clamp to a floor above the pool bucket size (SXMEM_POOL_MAXALLOC, 32 KB)
	 * so the engine can still start; VMs inherit it at creation. */
	{
		unsigned long uMax;
		/* floor: keep above the pool bucket size; clamp: nMaxRequest is 32-bit */
		if( PHL_EnvULong("PHL_MAX_ALLOC",65536UL,0xFFFFFFFFUL,&uMax) ){
			ph7_config(pEngine,PH7_CONFIG_MAX_ALLOC,(unsigned int)uMax);
		}
	}
	/* Optional per-input byte cap (PHL_MAX_INPUT=bytes). Used to exercise the
	 * input-size rejection path at a manageable scale (see tests/ph7/003-stress). */
	{
		unsigned long uMax;
		if( PHL_EnvULong("PHL_MAX_INPUT",1UL,0xFFFFFFFFUL,&uMax) ){
			ph7_config(pEngine,PH7_CONFIG_MAX_INPUT,(unsigned int)uMax);
		}
	}
	/* Syntax-check only mode (-l): compile the target file, print PHP's summary
	 * line and exit without executing. The error consumer installed above
	 * already prints any parse error; ph7_compile_file leaves *pVm NULL on a
	 * compile/IO error, so only a successful compile owns a VM to release. */
	if( lint_mode ){
		/* php repeats its lint request once per file argument (stopping at a
		 * `--`), each in a VM of its own, and the exit status is the LAST
		 * failure's: 1 for a file it cannot open, 255 for one that does not
		 * parse, 0 only when every one passed. With no file, a script piped
		 * on stdin is linted as "Standard input code". */
		int iExit = 0;
		if( n >= argc && !stdin_code ){
			/* No file argument and nothing piped (e.g. `-l` alone). */
			ph7_release(pEngine);
			pFatalEngine = 0;
			puts("No input file specified");
			return 255;
		}
		do{
			const char *zFile;
			if( stdin_code ){
				zFile = "Standard input code";
				rc = ph7_compile_v2(pEngine,zStdinCode,nStdinCode,&pVm,
					PH7_SYNTAX_CHECK|PH7_STDIN_CODE);
			}else{
				zFile = argv[n];
				rc = ph7_compile_file(pEngine,zFile,&pVm,PH7_SYNTAX_CHECK);
			}
			if( rc == PH7_OK ){
				printf("No syntax errors detected in %s\n",zFile);
				ph7_vm_release(pVm);
				pVm = 0;
			}else if( rc == PH7_IO_ERR ){
				/* php says this on STDERR, like the run path above */
				fprintf(stderr,"Could not open input file: %s\n",zFile);
				iExit = 1;
			}else{
				printf("Errors parsing %s\n",zFile);
				iExit = 255;
			}
			fflush(stdout);
		}while( !stdin_code && ++n < argc && strcmp(argv[n],"--") != 0 );
		ph7_release(pEngine);
		pFatalEngine = 0;
		return iExit;
	}
	/* Now,it's time to compile our PHP file */
	if( run_code ){
		/* Compile inline PHP code string (PHP only - no tags needed) */
		rc = ph7_compile_v2(
			pEngine, /* PH7 Engine */
			zRunCode, /* Source code */
			-1,       /* Let API compute length */
			&pVm,     /* OUT: Compiled PHP program */
			PH7_PHP_ONLY /* Inline PHP, no tags expected */
			);
		if( rc != PH7_OK ){ /* Compile error */
			if( rc == PH7_VM_ERR ){
				Fatal("VM initialization error");
			}else{
				/* Compile-time error. The diagnostic has already been printed by the
				 * error consumer; php adds nothing else, it just exits 255. */
				FatalSilent();
			}
		}
	}else if( stdin_code ){
		/* Script read from stdin: compile it like a file (PHP tags expected). */
		rc = ph7_compile_v2(
			pEngine,     /* PH7 Engine */
			zStdinCode,  /* Source code slurped from stdin */
			nStdinCode,  /* Its byte length */
			&pVm,        /* OUT: Compiled PHP program */
			PH7_STDIN_CODE /* IN: tag mode, like a file, named as stdin */
			);
		if( rc != PH7_OK ){ /* Compile error */
			if( rc == PH7_VM_ERR ){
				Fatal("VM initialization error");
			}else{
				FatalSilent();
			}
		}
	}else{
		rc = ph7_compile_file(
			pEngine, /* PH7 Engine */
			argv[n], /* Path to the PHP file to compile */
			&pVm,    /* OUT: Compiled PHP program */
			0        /* IN: Compile flags */
			);
		if( rc != PH7_OK ){ /* Compile error */
			if( rc == PH7_IO_ERR ){
				/* php names the file it could not open, and says so on STDERR --
				 * this answered a generic "IO error while opening the target file"
				 * on stdout, which a script capturing program output then read as
				 * part of the answer. */
				fprintf(stderr,"Could not open input file: %s\n",argv[n]);
				FatalSilentCode(1);
			}else if( rc == PH7_VM_ERR ){
				Fatal("VM initialization error");
			}else{
				/* Compile-time error. The diagnostic has already been printed by the
				 * error consumer; php prints nothing further and exits 255. */
				FatalSilent();
			}
		}
	}
	/*
	 * Now we have our script compiled,it's time to configure our VM.
	 * We will install the VM output consumer callback defined above
	 * so that we can consume the VM output and redirect it to STDOUT.
	 */
	rc = ph7_vm_config(pVm,
		PH7_VM_CONFIG_OUTPUT,
		Output_Consumer,    /* Output Consumer callback */
		0                   /* Callback private data */
		);
	if( rc != PH7_OK ){
		Fatal("Error while installing the VM output consumer callback");
	}
	if( stdin_loop ){
		ph7_vm_config(pVm,PH7_VM_CONFIG_CLI_STDIN_LOOP,zLoopBegin,zLoopRun,zLoopFile,zLoopEnd);
	}
	if( ini_report ){
		/* written before anything runs, and nothing does: php reports and exits */
		rc = ph7_vm_config(pVm,PH7_VM_CONFIG_INI_REPORT,ini_report == 2,Output_Consumer,(void *)0);
		if( rc != PH7_OK ){
			fputs("phl: --ini needs the INI subsystem, which this build leaves out\n",stderr);
		}
		ph7_vm_release(pVm);
		ph7_release(pEngine);
		pFatalEngine = 0;
		return rc == PH7_OK ? 0 : 1;
	}
	/* Diagnostics stream: route the log copy of runtime warnings/notices and the
	 * uncaught-exception fatal to STDERR (gated by log_errors), so program STDOUT
	 * stays clean like stock CLI php. */
	rc = ph7_vm_config(pVm,
		PH7_VM_CONFIG_ERR_STREAM,
		Error_Consumer,     /* Diagnostics (STDERR) consumer callback */
		0                   /* Callback private data */
		);
	if( rc != PH7_OK ){
		Fatal("Error while installing the VM diagnostics consumer callback");
	}
	/* Optional recursion caps via the environment (like PHL_MAX_ALLOC). The host
	 * defaults are PHP-parity — PHP call depth is UNBOUNDED (heap-bound) and only
	 * the native VmByteCodeExec nesting is capped — so these knobs are for tests
	 * and embedders that want a tighter bound, not to raise a low default.
	 *   PHL_MAX_RECURSION   -> PH7_VM_CONFIG_RECURSION_DEPTH (PHP call depth; any
	 *                          positive value is a cap, PHL_EnvULong rejects 0)
	 *   PHL_MAX_NATIVE_DEPTH -> PH7_VM_CONFIG_NATIVE_DEPTH   (native nesting;
	 *                          floor 2) */
	{
		unsigned long uMax;
		if( PHL_EnvULong("PHL_MAX_RECURSION",1UL,0x7FFFFFFFUL,&uMax) ){
			ph7_vm_config(pVm,PH7_VM_CONFIG_RECURSION_DEPTH,(int)uMax);
		}
		if( PHL_EnvULong("PHL_MAX_NATIVE_DEPTH",2UL,0x7FFFFFFFUL,&uMax) ){
			ph7_vm_config(pVm,PH7_VM_CONFIG_NATIVE_DEPTH,(int)uMax);
		}
	}
	/* Define PHP_BINARY: absolute path of this interpreter */
	ph7_create_constant(pVm,"PHP_BINARY",PHL_PhpBinaryConst,
		(void *)PHL_ResolveBinaryPath(argv[0]));
	/* Register the script arguments as $argv[] plus the matching $argc count and
	 * the CLI $_SERVER entries, matching PHP: $argv[0] is the script path (file
	 * mode) or the literal "Standard input code" (-r mode), followed by the
	 * script's own arguments.
	 */
	{
		/* (the stdin loop's -F file is php's script_file: it names the script) */
		const char *zScriptName = zLoopFile ? zLoopFile
			: (run_code || stdin_code) ? "Standard input code" : argv[n];
		int argv_count = 0;
		ph7_value *pArgc;
		/* Count only the entries actually inserted, so $argc can never disagree
		 * with count($argv) if a registration fails. */
		if( ph7_vm_config(pVm,PH7_VM_CONFIG_ARGV_ENTRY,zScriptName) == PH7_OK ){
			argv_count++;
		}
		/* The script's own arguments follow: in file mode argv[n] is the script
		 * (registered above), so they start at n+1; in -r mode they start at n. */
		for( n = (run_code || stdin_code) ? n : n + 1; n < argc ; ++n ){
			if( ph7_vm_config(pVm,PH7_VM_CONFIG_ARGV_ENTRY,argv[n]) == PH7_OK ){
				argv_count++;
			}
		}
		/* $argc: a plain integer global equal to count($argv). */
		pArgc = ph7_new_scalar(pVm);
		if( pArgc ){
			ph7_value_int(pArgc,argv_count);
			ph7_vm_config(pVm,PH7_VM_CONFIG_CREATE_VAR,"argc",pArgc);
			ph7_release_value(pVm,pArgc);
		}
		/* php CLI's $_SERVER and $_ENV: the environment, the script's names, the
		 * request time and the arguments, as variables_order selects. */
		ph7_vm_config(pVm,PH7_VM_CONFIG_CLI_SERVER,
			(zLoopFile || !(run_code || stdin_code)) ? zScriptName : (const char *)0,PHL_Environ());
	}
	if( dump_vm ){
		/* Dump PH7 byte-code instructions */
		ph7_vm_dump_v2(pVm,
			Output_Consumer, /* Dump consumer callback */
			0
			);
	}
	/*
	 * And finally, execute our program. Note that your output (STDOUT in our case)
	 * should display the result.
	 */
	{
		int iExitStatus = 0;
		ph7_vm_exec(pVm,&iExitStatus);
		/* All done, cleanup the mess left behind.
		*/
		ph7_vm_release(pVm);
		ph7_release(pEngine);
		pFatalEngine = 0;
		/* The stdin slurp outlives compilation (the compiler keeps pointers
		 * into the source text), so it is freed only here, after the VM. */
		if( zStdinCode ){
			free(zStdinCode);
		}
		/* Propagate the script exit status (set via exit()/die()) */
		return iExitStatus;
	}
}
