/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#ifndef _PH7_H_
#define _PH7_H_
/* Embedded header file for the PH7 engine: <ph7.h> */
#include <stdarg.h> /* needed for the definition of va_list */
/*
 * Compile time engine version, signature, identification in the symisc source tree
 * and copyright notice.
 * Each macro have an equivalent C interface associated with it that provide the same
 * information but are associated with the library instead of the header file.
 * Refer to [ph7_lib_version()], [ph7_lib_signature()], [ph7_lib_ident()] and
 * [ph7_lib_copyright()] for more information.
 */
/*
 * The PH7_VERSION C preprocessor macroevaluates to a string literal
 * that is the ph7 version in the format "X.Y.Z" where X is the major
 * version number and Y is the minor version number and Z is the release
 * number.
 */
#define PH7_VERSION "2.1.4"
/*
 * The PH7_VERSION_NUMBER C preprocessor macro resolves to an integer
 * with the value (X*1000000 + Y*1000 + Z) where X, Y, and Z are the same
 * numbers used in [PH7_VERSION].
 */
#define PH7_VERSION_NUMBER 2001004
/*
 * The PH7_SIG C preprocessor macro evaluates to a string
 * literal which is the public signature of the ph7 engine.
 * This signature could be included for example in a host-application
 * generated Server MIME header as follows:
 *   Server: YourWebServer/x.x PH7/x.x.x \r\n
 */
#define PH7_SIG "PH7/2.1.4"
/*
 * PHP-compatibility version reported to scripts (PHP_VERSION, phpversion(), ...).
 * PHL targets PHP 8.x semantics; these advertise that target so framework version
 * gates take the right branch. Keep the string and the numeric pieces in sync.
 */
#define PHP_COMPAT_VERSION         "8.5.0"
#define PHP_COMPAT_MAJOR_VERSION   8
#define PHP_COMPAT_MINOR_VERSION   5
#define PHP_COMPAT_RELEASE_VERSION 0
#define PHP_COMPAT_EXTRA_VERSION   ""
#define PHP_COMPAT_VERSION_ID      80500
/*
 * PH7 identification in the Symisc source tree:
 * Each particular check-in of a particular software released
 * by symisc systems have an unique identifier associated with it.
 * This macro hold the one associated with ph7.
 */
#define PH7_IDENT "ph7:c193f4d8a6b90ee60f9afad11840f1010054fdf9"
#define PH7_COPYRIGHT "Copyright (C) 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>\nCopyright (C) Alexandre Gomes Gaigalas <alganet@gmail.com>"
/* Make sure we can call this stuff from C++ */
#ifdef __cplusplus
extern "C" {
#endif
/* Forward declaration to public objects */
typedef struct ph7_io_stream ph7_io_stream;
typedef struct ph7_context ph7_context;
typedef struct ph7_value ph7_value;
typedef struct ph7_vfs ph7_vfs;
typedef struct ph7_vm ph7_vm;
typedef struct ph7 ph7;
/*
 * ------------------------------
 * Compile time directives
 * ------------------------------
 * For most purposes, PH7 can be built just fine using the default compilation options.
 * However, if required, the compile-time options documented below can be used to omit
 * PH7 features (resulting in a smaller compiled library size) or to change the default
 * values of some parameters.
 * Every effort has been made to ensure that the various combinations of compilation
 * options work harmoniously and produce a working library.
 *
 * PH7_ENABLE_THREADS
 *   This option controls whether or not code is included in PH7 to enable it to operate
 *   safely in a multithreaded environment. The default is not. That is,all mutexing code
 *   is omitted and it is unsafe to use PH7 in a multithreaded program. When compiled
 *   with the PH7_ENABLE_THREADS directive enabled, PH7 can be used in a multithreaded
 *   program and it's safe to share the same virtual machine and engine instance between
 *   two or more threads.
 *   The value of PH7_ENABLE_THREADS can be determined at run-time using the
 *   ph7_lib_is_threadsafe() interface.When PH7 has been compiled with PH7_ENABLE_THREAD
 *   then the threading mode can be altered at run-time using the ph7_lib_config()
 *   interface together with one of these verbs:
 *      PH7_LIB_CONFIG_THREAD_LEVEL_SINGLE
 *      PH7_LIB_CONFIG_THREAD_LEVEL_MULTI
 *   Also note,platforms others than Windows and UNIX systems must install their own
 *   mutex subsystem via  ph7_lib_config() with a configuration verb set to
 *   PH7_LIB_CONFIG_USER_MUTEX. Otherwise the library is not threadsafe.
 *   Note that you must link PH7 with the POSIX threads library under UNIX-like systems
 *   (i.e: -lpthread).Otherwise you will get a link time error.
 * Options To Omit/Enable Features:
 *   The following options can be used to reduce the size of the compiled library
 *   by omitting optional features. This is probably only useful in embedded systems
 *   where space is especially tight, as even with all features included the PH7 library
 *   is relatively small. Don't forget to tell your compiler to optimize for binary
 *   size! (the -Os option if using GCC).
 *   Telling your compiler to optimize for size usually has a much larger impact
 *   on library footprint than employing any of these compile-time options.
 *   PH7_DISABLE_BUILTIN_FUNC
 *     PH7 come with more than 460 built-in functions suitable for most purposes ranging
 *     from string/XML/INI processing to ZIP extracting, Base64 encoding/decoding and so on.
 *     If this directive is enabled, all the built-in functions are omitted from the build.
 *     Note that language construct functions such as is_int(), is_string(), func_get_arg(),
 *     define(), etc. are not omitted from the build and are not affected by this directive.
 *   PH7_ENABLE_MATH_FUNC
 *     If this directive is enabled, built-in math functions such as sqrt(),abs(),
 *     log(), ceil(), etc. are included in the build. Note that you may need to link
 *     PH7 with the math library in same linux/BSD flavor (i.e: -lm).Otherwise you
 *     will get a link time error.
 *  PH7_DISABLE_DISK_IO
 *     If this directive is enabled, built-in Virtual File System functions such as
 *     chdir(), mkdir(), chroot(), unlink(), delete(), etc. are omitted from the build.
 *  PH7_DISABLE_HASH_IO
 *     If this directive is enabled, built-in hash functions such as md5(), sha1(),
 *     md5_file(), crc32(), etc. are omitted from the build.
 *  PH7_OMIT_FLOATING_POINT
 *     This option is used to omit floating-point number support from the PH7 library
 *     if compiling for a processor that lacks floating point support. When specified
 *     the library will substitute 64-bit integer arithmetic for floating-point which
 *     mean that 25.e-3 and 25 are equals and are of type integer.
 */
/* Symisc public definitions */
#if !defined(SYMISC_STANDARD_DEFS)
#define SYMISC_STANDARD_DEFS
/* Include Symisc library public API */
#include "sx.h"
#endif /* SYMISC_PUBLIC_DEFS */
/* Standard PH7 return values */
#define PH7_OK      SXRET_OK      /* Successful result */
/* beginning-of-error-codes */
#define PH7_NOMEM   SXERR_MEM     /* Out of memory */
#define PH7_ABORT   SXERR_ABORT   /* Foreign Function request operation abort/Another thread have released this instance */
#define PH7_IO_ERR  SXERR_IO      /* IO error */
#define PH7_CORRUPT SXERR_CORRUPT /* Corrupt pointer/Unknown configuration option */
#define PH7_LOOKED  SXERR_LOCKED  /* Forbidden Operation */
#define PH7_COMPILE_ERR (-70)     /* Compilation error */
#define PH7_VM_ERR      (-71)     /* Virtual machine error */
/* end-of-error-codes */
/*
 * If compiling for a processor that lacks floating point
 * support, substitute integer for floating-point.
 */
#ifdef PH7_OMIT_FLOATING_POINT
typedef sxi64 ph7_real;
#else
typedef double ph7_real;
#endif
typedef sxi64 ph7_int64;
/*
 * Optional embedder clock callback (see PH7_CONFIG_CLOCK).
 * Fill *pSec with the current Unix epoch seconds and *pUsec with the
 * sub-second microseconds (0..999999). Return PH7_OK on success; any
 * other value makes the engine fall back to the platform default clock.
 */
typedef int (*ph7_clock)(void *pUserData, ph7_int64 *pSec, ph7_int64 *pUsec);
#define PH7_APIEXPORT SX_APIEXPORT
/*
 * Engine Configuration Commands.
 *
 * The following set of constants are the available configuration verbs that can
 * be used by the host-application to configure the PH7 engine.
 * These constants must be passed as the second argument to the [ph7_config()]
 * interface.
 * Each options require a variable number of arguments.
 * The [ph7_config()] interface will return PH7_OK on success, any other
 * return value indicates failure.
 * For a full discussion on the configuration verbs and their expected
 * parameters, please refer to this page:
 *      http://ph7.symisc.net/c_api_func.html#ph7_config
 */
#define PH7_CONFIG_ERR_OUTPUT    1  /* TWO ARGUMENTS: int (*xConsumer)(const void *pOut,unsigned int nLen,void *pUserData),void *pUserData */
#define PH7_CONFIG_ERR_ABORT     2  /* RESERVED FOR FUTURE USE */
#define PH7_CONFIG_ERR_LOG       3  /* TWO ARGUMENTS: const char **pzBuf,int *pLen */
#define PH7_CONFIG_MAX_ALLOC     4  /* ONE ARGUMENT: unsigned int nMaxByte (per-allocation cap in bytes; 0 = unlimited). Inherited by VMs created afterwards. */
#define PH7_CONFIG_CLOCK         5  /* TWO ARGUMENTS: ph7_clock xClock, void *pUserData. Overrides the platform wall/sub-second clock used by microtime()/gettimeofday(); xClock fills *pSec (epoch seconds) and *pUsec (0..999999). NULL restores the default. Inherited by VMs created afterwards. */
#define PH7_CONFIG_MAX_INPUT     6  /* ONE ARGUMENT: unsigned int nMaxByte (per-compile input cap in bytes; 0 = use compile-time default PH7_MAX_INPUT_SIZE). */
#define PH7_CONFIG_ERR_REPORT    7  /* NO ARGUMENTS: seed the reporting level of VMs created afterwards, so the unit's OWN compile is already gated (the VM-level PH7_VM_CONFIG_ERR_REPORT arrives too late for that). */
#define PH7_CONFIG_INI_ENTRY     8  /* FIVE ARGUMENTS: const char *zName,const char *zValue,const char *zFile,unsigned int nLine,int iStop. A php.ini directive applied to every VM at birth, BEFORE it compiles anything — which is where php reads php.ini. zFile/nLine locate a value the ini grammar refuses for php's own "syntax error, unexpected ..." warning ("Unknown" plus a virtual line for -d, the real path/line for a -c file); pass 0/0 to leave a refusal silent. iStop is one of the PH7_INI_STOP_* codes below. The VM-level PH7_VM_CONFIG_INI_ENTRY does the same for a VM that already exists. */
#define PH7_CONFIG_OUTPUT       9  /* TWO ARGUMENTS: int (*xConsumer)(const void *pOut,unsigned int nLen,void *pUserData),void *pUserData. The PROGRAM-OUTPUT stream a diagnostic raised while a VM is still being compiled writes its display copy to (php puts that copy on stdout, not on the log channel). PH7_CONFIG_ERR_OUTPUT stays the log channel. */
#define PH7_CONFIG_INI_FILE     10 /* ONE ARGUMENT: const char *zPath. The php.ini file this interpreter actually READ, under the name php would quote for it -- the argument expanded to an absolute, canonical path. It is what php_ini_loaded_file() answers; an interpreter that read no file never states it and the function answers FALSE, exactly as a php started with `-n` does. */
/*
 * How php's ini scanner stopped reading one directive -- the fifth argument to
 * PH7_CONFIG_INI_ENTRY, and the whole of what the engine needs to date a refusal
 * the way php's parser does. php's NEWLINE rule counts the line it has just
 * eaten, so a value that merely ran out is reported one line BELOW the directive
 * it was written on -- but only when there was a newline there to eat. A source
 * whose last line has none gives the scanner the end of the input instead, and
 * the same refusal stays on the directive's own line.
 */
#define PH7_INI_STOP_EOL          0  /* a newline closed the value: END_OF_LINE, one line down */
#define PH7_INI_STOP_EOF          1  /* the source ran out: END_OF_LINE, the directive's own line */
#define PH7_INI_STOP_COMMENT      2  /* ...inside a `;` comment no newline ever closed: "end of file" */
/*
 * The two shapes of `[section` php's scanner never closes. Each refuses the
 * whole source from that point down, so a host that finds one hands it over in
 * place of a directive: zName and zValue are ignored, and nLine is where the
 * refusal is dated.
 */
#define PH7_INI_STOP_SECTION      3  /* end of file, expecting ']' */
#define PH7_INI_STOP_SECTION_STR  4  /* an unclosed `"` inside the name */
/*
 * Not a refusal on its own: a `${` run written inside a section name or an
 * offset, handed over to be SCREENED. php pushes one variable state from its
 * section, offset and value states alike, so the run is read by the value
 * grammar's own rule and refused under the same tokens. zName carries the run
 * from its `$` to the end of the source -- the rule stops at the `}` that
 * closes it, and a double-quoted fallback inside it may cross newlines -- and
 * nLine is the line the `$` is on. A run php reads gets no diagnostic and
 * stores nothing; a run it refuses takes the source down from there.
 */
#define PH7_INI_STOP_SECTION_VAR  5  /* zName is a `${` run, to screen */
/*
 * Not a directive at all: the text standing where php's scanner would read a
 * directive NAME, handed over so the engine can say whether php reads a name
 * there. php's ini scanner has a rule for each of its bool words ahead of the
 * one that reads a LABEL, and a dozen bytes of its punctuation are tokens no
 * statement of its grammar starts with, so `on = 1` and `x]y = 1` are refusals
 * that take the whole source down where `onx = 1` and `x.y = 1` are entries.
 * zName carries that text, zValue is ignored, and a source whose scanner reads
 * a name there gets no diagnostic and no entry -- php's php.ini callback
 * ignores a statement that carries no value.
 */
#define PH7_INI_STOP_STMT         6  /* zName is a statement's name text, to screen */
/*
 * `TC_OFFSET option_offset ']' '='` is the only statement php's grammar builds
 * out of an offset, so the `]` that closes one puts its scanner back at a
 * statement position where nothing but an `=` is acceptable. zName carries the
 * text left standing there -- to the end of its line, blanks and all -- and the
 * engine names whatever token php would read out of it. Text that names none is
 * php's END_OF_LINE, dated one line down, unless the source ran out with no
 * newline left to eat, which is the second code.
 */
#define PH7_INI_STOP_OFFSET       7  /* zName stands where an offset's '=' must be */
#define PH7_INI_STOP_OFFSET_EOF   8  /* ...with no newline behind it */
/*
 * Virtual Machine Configuration Commands.
 *
 * The following set of constants are the available configuration verbs that can
 * be used by the host-application to configure the PH7 Virtual machine.
 * These constants must be passed as the second argument to the [ph7_vm_config()]
 * interface.
 * Each options require a variable number of arguments.
 * The [ph7_vm_config()] interface will return PH7_OK on success, any other return
 * value indicates failure.
 * There are many options but the most importants are: PH7_VM_CONFIG_OUTPUT which install
 * a VM output consumer callback, PH7_VM_CONFIG_HTTP_REQUEST which parse and register
 * a HTTP request and PH7_VM_CONFIG_ARGV_ENTRY which populate the $argv array.
 * For a full discussion on the configuration verbs and their expected parameters, please
 * refer to this page:
 *      http://ph7.symisc.net/c_api_func.html#ph7_vm_config
 */
#define PH7_VM_CONFIG_OUTPUT           1  /* TWO ARGUMENTS: int (*xConsumer)(const void *pOut,unsigned int nLen,void *pUserData),void *pUserData */
#define PH7_VM_CONFIG_IMPORT_PATH      3  /* ONE ARGUMENT: const char *zIncludePath */
#define PH7_VM_CONFIG_ERR_REPORT       4  /* NO ARGUMENTS: Report all run-time errors in the VM output */
#define PH7_VM_CONFIG_RECURSION_DEPTH  5  /* ONE ARGUMENT: int nMaxDepth (PHP call depth; 0 = unbounded; default 0 host / 512 embedded) */
#define PH7_VM_OUTPUT_LENGTH           6  /* ONE ARGUMENT: unsigned int *pLength */
#define PH7_VM_CONFIG_CREATE_SUPER     7  /* TWO ARGUMENTS: const char *zName,ph7_value *pValue */
#define PH7_VM_CONFIG_CREATE_VAR       8  /* TWO ARGUMENTS: const char *zName,ph7_value *pValue */
#define PH7_VM_CONFIG_HTTP_REQUEST     9  /* TWO ARGUMENTS: const char *zRawRequest,int nRequestLength */
#define PH7_VM_CONFIG_SERVER_ATTR     10  /* THREE ARGUMENTS: const char *zKey,const char *zValue,int nLen */
#define PH7_VM_CONFIG_ENV_ATTR        11  /* THREE ARGUMENTS: const char *zKey,const char *zValue,int nLen */
#define PH7_VM_CONFIG_SESSION_ATTR    12  /* THREE ARGUMENTS: const char *zKey,const char *zValue,int nLen */
#define PH7_VM_CONFIG_POST_ATTR       13  /* THREE ARGUMENTS: const char *zKey,const char *zValue,int nLen */
#define PH7_VM_CONFIG_GET_ATTR        14  /* THREE ARGUMENTS: const char *zKey,const char *zValue,int nLen */
#define PH7_VM_CONFIG_COOKIE_ATTR     15  /* THREE ARGUMENTS: const char *zKey,const char *zValue,int nLen */
/* 16 was PH7_VM_CONFIG_HEADER_ATTR, which filled PH7's own $_HEADER superglobal; php has none (request headers are $_SERVER's HTTP_* entries) */
#define PH7_VM_CONFIG_EXEC_VALUE      17  /* ONE ARGUMENT: ph7_value **ppValue */
#define PH7_VM_CONFIG_IO_STREAM       18  /* ONE ARGUMENT: const ph7_io_stream *pStream */
#define PH7_VM_CONFIG_ARGV_ENTRY      19  /* ONE ARGUMENT: const char *zValue */
#define PH7_VM_CONFIG_EXTRACT_OUTPUT  20  /* TWO ARGUMENTS: const void **ppOut,unsigned int *pOutputLen */
#define PH7_VM_CONFIG_ERR_LOG_HANDLER 21  /* ONE ARGUMENT: void (*xErrLog)(const char *,int,const char *,const char *) */
#define PH7_VM_CONFIG_RESPONSE_STATUS  22  /* ONE ARGUMENT: int *pStatusCode */
#define PH7_VM_CONFIG_RESPONSE_HEADERS 23  /* TWO ARGUMENTS: int (*xCallback)(const char *zName,unsigned int nName,const char *zValue,unsigned int nValue,void *pUserData), void *pUserData */
#define PH7_VM_CONFIG_NATIVE_DEPTH    24  /* ONE ARGUMENT: int nMaxNativeDepth (native VmByteCodeExec nesting: eval/include, callbacks, coroutine resume; default 256 host / 16 embedded) */
#define PH7_VM_CONFIG_INI_ENTRY       25  /* FIVE ARGUMENTS: const char *zName,const char *zValue,const char *zFile,unsigned int nLine,int iStop (a php.ini directive from -d/-c; zFile/nLine/iStop as PH7_CONFIG_INI_ENTRY) */
#define PH7_VM_CONFIG_SERVER_ARGV     26  /* NO ARGUMENTS: mirror $argv/$argc into $_SERVER['argv']/$_SERVER['argc'] */
#define PH7_VM_CONFIG_ERR_STREAM      27  /* TWO ARGUMENTS: int (*xConsumer)(const void *pOut,unsigned int nLen,void *pUserData),void *pUserData (diagnostics/stderr stream) */
#define PH7_VM_CONFIG_RESPONSE_STATUS_LINE 28 /* TWO ARGUMENTS: const char **pzLine,unsigned int *pnLine (the status line the script wrote, or an empty one) */
#define PH7_VM_CONFIG_DEFAULT_CONTENT_TYPE 29 /* TWO ARGUMENTS: const char **pzType,unsigned int *pnType (the Content-type a response gets when the script set none; empty when it set one) */
#define PH7_VM_CONFIG_RESPONSE_LINES 30 /* TWO ARGUMENTS: int (*xCallback)(const char *zLine,unsigned int nLine,void *pUserData), void *pUserData (each response header line exactly as php sends it) */
#define PH7_VM_CONFIG_CLI_SERVER     31 /* TWO ARGUMENTS: const char *zScript (as the command line gave it, or NULL for -r/stdin code), char **azEnv (the NULL-terminated environment): build php CLI's $_SERVER and $_ENV, after the PH7_VM_CONFIG_ARGV_ENTRY calls */
#define PH7_VM_CONFIG_NEXT_SCRIPT 34 /* TWO ARGUMENTS: const char *(*xNext)(ph7_vm *,void *), void *pUserData: asked once the main program has run and not ended the request, before shutdown; a path it answers is run next in the same request (php -S running the script a router declined) */
#define PH7_VM_CONFIG_CLI_STDIN_LOOP 33 /* FOUR ARGUMENTS: const char *zBegin, const char *zRun, const char *zFile, const char *zEnd (each NULL when absent; strings that outlive the VM): php CLI's -B/-R/-F/-E, run after the (empty) main program */
#define PH7_VM_CONFIG_INI_REPORT 35 /* THREE ARGUMENTS: int bDiff, int (*xOut)(const void *,unsigned int,void *), void *pUserData: write php CLI's `--ini` report (bDiff 0) or its `--ini=diff` one (bDiff 1) through xOut */
#define PH7_VM_CONFIG_HTTP_SERVER_DONE 32 /* ONE ARGUMENT: char **azEnv (the NULL-terminated environment): once the request's $_SERVER entries are set, put them in php -S's order, add REQUEST_TIME_FLOAT and REQUEST_TIME, and fill $_ENV as variables_order says */
/*
 * Global Library Configuration Commands.
 *
 * The following set of constants are the available configuration verbs that can
 * be used by the host-application to configure the whole library.
 * These constants must be passed as the first argument to the [ph7_lib_config()]
 * interface.
 * Each options require a variable number of arguments.
 * The [ph7_lib_config()] interface will return PH7_OK on success, any other return
 * value indicates failure.
 * Notes:
 * The default configuration is recommended for most applications and so the call to
 * [ph7_lib_config()] is usually not necessary. It is provided to support rare
 * applications with unusual needs.
 * The [ph7_lib_config()] interface is not threadsafe. The application must insure that
 * no other [ph7_*()] interfaces are invoked by other threads while [ph7_lib_config()]
 * is running. Furthermore, [ph7_lib_config()] may only be invoked prior to library
 * initialization using [ph7_lib_init()] or [ph7_init()] or after shutdown
 * by [ph7_lib_shutdown()]. If [ph7_lib_config()] is called after [ph7_lib_init()]
 * or [ph7_init()] and before [ph7_lib_shutdown()] then it will return PH7_LOCKED.
 * Refer to the official documentation for more information on the configuration verbs
 * and their expected parameters.
 * For a full discussion on the configuration verbs and their expected parameters,please
 * refer to this page:
 *      http://ph7.symisc.net/c_api_func.html#Global_Library_Management_Interfaces
 */
#define PH7_LIB_CONFIG_USER_MALLOC            1 /* ONE ARGUMENT: const SyMemMethods *pMemMethods */
#define PH7_LIB_CONFIG_MEM_ERR_CALLBACK       2 /* TWO ARGUMENTS: int (*xMemError)(void *),void *pUserData */
#define PH7_LIB_CONFIG_USER_MUTEX             3 /* ONE ARGUMENT: const SyMutexMethods *pMutexMethods */
#define PH7_LIB_CONFIG_THREAD_LEVEL_SINGLE    4 /* NO ARGUMENTS */
#define PH7_LIB_CONFIG_THREAD_LEVEL_MULTI     5 /* NO ARGUMENTS */
#define PH7_LIB_CONFIG_VFS                    6 /* ONE ARGUMENT: const ph7_vfs *pVfs */
/*
 * Compile-time flags.
 * The new compile interfaces [ph7_compile_v2()] and [ph7_compile_file()] takes
 * as their last argument zero or more combination of compile time flags.
 * These flags are used to control the behavior of the PH7 compiler while
 * processing the input.
 * Refer to the official documentation for additional information.
 */
#define PH7_PHP_ONLY 0x01 /* If this flag is set then the code to compile is assumed
                           * to be plain PHP only. That is, there is no need to delimit
						   * the PHP code using the standard tags such as <?php ?> or <? ?>.
						   * Everything will pass through the PH7 compiler.
						   */
#define PH7_PHP_EXPR 0x02 /* This flag is reserved for future use. */
#define PH7_SYNTAX_CHECK 0x04 /* Compile only to CHECK the syntax (phl -l): the program
                               * is never executed, so a class declaration whose
                               * parent/interface/trait is missing is compiled in place
                               * rather than deferred to its execution point, and the
                               * refusals that need a resolved one are not raised.
                               */
#define PH7_STDIN_CODE 0x08 /* The source was read from standard input: php names the
                             * unit "Standard input code" where -r code is "Command
                             * line code". */
/*
 * Call Context Error Message Serverity Level.
 *
 * The following constans are the allowed severity level that can
 * passed as the second argument to the [ph7_context_throw_error()] or
 * [ph7_context_throw_error_format()] interfaces.
 * Refer to the official documentation for additional information.
 */
#define PH7_CTX_ERR      1 /* Call context error such as unexpected number of arguments,invalid types and so on. */
#define PH7_CTX_WARNING  2 /* Call context Warning */
#define PH7_CTX_NOTICE   3 /* Call context Notice */
/* Current VFS structure version*/
#define PH7_VFS_VERSION 4
/*
 * PH7 Virtual File System (VFS).
 *
 * An instance of the ph7_vfs object defines the interface between the PH7 core
 * and the underlying operating system. The "vfs" in the name of the object stands
 * for "virtual file system". The vfs is used to implement PHP system functions
 * such as mkdir(), chdir(), stat(), get_user_name() and many more.
 * The value of the iVersion field is initially 3 but may be larger in future versions
 * of PH7.
 * Additional fields may be appended to this object when the iVersion value is increased.
 * Only a single vfs can be registered within the PH7 core. Vfs registration is done
 * using the ph7_lib_config() interface with a configuration verb set to PH7_LIB_CONFIG_VFS.
 * Note that Windows and UNIX (Linux, FreeBSD, Solaris, Mac OS X, etc.) users does not have to
 * worry about registering and installing a vfs since PH7 come with a built-in vfs for these
 * platforms which implement most the methods defined below.
 * Host-application running on exotic systems (ie: Other than Windows and UNIX systems) must
 * register their own vfs in order to be able to use and call PHP system function.
 * Also note that the ph7_compile_file() interface depend on the xMmap() method of the underlying
 * vfs which mean that this method must be available (Always the case using the built-in VFS)
 * in order to use this interface.
 * Developers wishing to implement the vfs methods can contact symisc systems to obtain
 * the PH7 VFS C/C++ Specification manual.
 */
struct ph7_vfs
{
	const char *zName;  /* Underlying VFS name [i.e: FreeBSD/Linux/Windows...] */
	int iVersion;       /* Current VFS structure version [default 4] */
	/* Directory functions */
	int (*xChdir)(const char *);                     /* Change directory */
	int (*xChroot)(const char *);                    /* Change the root directory */
	int (*xGetcwd)(ph7_context *);                   /* Get the current working directory */
	int (*xMkdir)(const char *,int,int);             /* Make directory */
	int (*xRmdir)(const char *);                     /* Remove directory */
	int (*xIsdir)(const char *);                     /* Tells whether the filename is a directory */
	int (*xRename)(const char *,const char *);       /* Renames a file or directory */
	int (*xRealpath)(const char *,ph7_context *);    /* Return canonicalized absolute pathname*/
	/* Systems functions */
	int (*xSleep)(unsigned int);                     /* Delay execution in microseconds */
	int (*xUnlink)(const char *);                    /* Deletes a file */
	int (*xFileExists)(const char *);                /* Checks whether a file or directory exists */
	int (*xChmod)(const char *,int);                 /* Changes file mode */
	int (*xChown)(const char *,const char *);        /* Changes file owner */
	int (*xChgrp)(const char *,const char *);        /* Changes file group */
	ph7_int64 (*xFreeSpace)(const char *);           /* Available space on filesystem or disk partition */
	ph7_int64 (*xTotalSpace)(const char *);          /* Total space on filesystem or disk partition */
	ph7_int64 (*xFileSize)(const char *);            /* Gets file size */
	ph7_int64 (*xFileAtime)(const char *);           /* Gets last access time of file */
	ph7_int64 (*xFileMtime)(const char *);           /* Gets file modification time */
	ph7_int64 (*xFileCtime)(const char *);           /* Gets inode change time of file */
	int (*xStat)(const char *,ph7_value *,ph7_value *);   /* Gives information about a file */
	int (*xlStat)(const char *,ph7_value *,ph7_value *);  /* Gives information about a file */
	int (*xIsfile)(const char *);                    /* Tells whether the filename is a regular file */
	int (*xIslink)(const char *);                    /* Tells whether the filename is a symbolic link */
	int (*xReadable)(const char *);                  /* Tells whether a file exists and is readable */
	int (*xWritable)(const char *);                  /* Tells whether the filename is writable */
	int (*xExecutable)(const char *);                /* Tells whether the filename is executable */
	int (*xFiletype)(const char *,ph7_context *);    /* Gets file type [i.e: fifo,dir,file..] */
	int (*xGetenv)(const char *,ph7_context *);      /* Gets the value of an environment variable */
	int (*xSetenv)(const char *,const char *);       /* Sets the value of an environment variable */
	int (*xTouch)(const char *,ph7_int64,ph7_int64); /* Sets access and modification time of file */
	int (*xMmap)(const char *,void **,ph7_int64 *);  /* Read-only memory map of the whole file */
	void (*xUnmap)(void *,ph7_int64);                /* Unmap a memory view */
	int (*xLink)(const char *,const char *,int);     /* Create hard or symbolic link */
	int (*xUmask)(int);                              /* Change the current umask */
	void (*xTempDir)(ph7_context *);                 /* Get path of the temporary directory */
	unsigned int (*xProcessId)(void);                /* Get running process ID */
	int (*xUid)(void);                               /* user ID of the process */
	int (*xGid)(void);                               /* group ID of the process */
	void (*xUsername)(ph7_context *);                /* Running username */
	int (*xExec)(const char *,ph7_context *);        /* Execute an external program */
	int (*xReadlink)(const char *,ph7_context *);    /* Read the target of a symbolic link */
	int (*xEnviron)(ph7_context *);                  /* Whole environment as a name => value array */
	/* Version 4 */
	int (*xOwner)(const char *,const char *,ph7_int64,int); /* Changes owner or group, by name or id */
	int (*xTouchEx)(const char *,ph7_int64,ph7_int64,int);   /* touch(): create if missing, then stamp */
	int (*xFtok)(const char *,int,ph7_int64 *);            /* System V IPC key of a path */
};
/*
 * xOwner() flags. The name is a user (group) NAME and nothing else; a NULL name
 * means the id, where (uid_t)-1 leaves that half unchanged. LINK changes a
 * symbolic link itself rather than its target. A name the system does not know
 * answers -2, a failed call -1 with errno set.
 */
#define PH7_VFS_OWNER_GROUP 0x01
#define PH7_VFS_OWNER_LINK  0x02
/*
 * xTouchEx() flags. NOW stamps the current time the way utime(path, NULL) does,
 * which needs only WRITE permission where an explicit stamp needs ownership.
 * A missing file is created first; a failed create answers -1, a failed stamp
 * -2, both with errno set.
 */
#define PH7_VFS_TOUCH_NOW   0x01
/* Current PH7 IO stream structure version. */
#define PH7_IO_STREAM_VERSION 1
/*
 * Possible open mode flags that can be passed to the xOpen() routine
 * of the underlying IO stream device .
 * Refer to the PH7 IO Stream C/C++ specification manual (http://ph7.symisc.net/io_stream_spec.html)
 * for additional information.
 */
#define PH7_IO_OPEN_RDONLY   0x001  /* Read-only open */
#define PH7_IO_OPEN_WRONLY   0x002  /* Write-only open */
#define PH7_IO_OPEN_RDWR     0x004  /* Read-write open. */
#define PH7_IO_OPEN_CREATE   0x008  /* If the file does not exist it will be created */
#define PH7_IO_OPEN_TRUNC    0x010  /* Truncate the file to zero length */
#define PH7_IO_OPEN_APPEND   0x020  /* Append mode.The file offset is positioned at the end of the file */
#define PH7_IO_OPEN_EXCL     0x040  /* Ensure that this call creates the file,the file must not exist before */
#define PH7_IO_OPEN_BINARY   0x080  /* Simple hint: Data is binary */
#define PH7_IO_OPEN_TEMP     0x100  /* Simple hint: Temporary file */
#define PH7_IO_OPEN_TEXT     0x200  /* Simple hint: Data is textual */
#define PH7_IO_OPEN_LOG      0x400  /* Create as php's error logger does: 0644, not 0666 */
#define PH7_IO_OPEN_CRLF     0x800  /* An explicit `t` mode: on Windows the C runtime's text mode,
                                     * \n written as \r\n and read back, a Ctrl-Z ending a read */
/*
 * PH7 IO Stream Device.
 *
 * An instance of the ph7_io_stream object defines the interface between the PH7 core
 * and the underlying stream device.
 * A stream is a smart mechanism for generalizing file, network, data compression
 * and other IO operations which share a common set of functions using an abstracted
 * unified interface.
 * A stream device is additional code which tells the stream how to handle specific
 * protocols/encodings. For example, the http device knows how to translate a URL
 * into an HTTP/1.1 request for a file on a remote server.
 * PH7 come with two built-in IO streams device:
 * The file:// stream which perform very efficient disk IO and the php:// stream
 * which is a special stream that allow access various I/O streams (See the PHP official
 * documentation for more information on this stream).
 * A stream is referenced as: scheme://target
 * scheme(string) - The name of the wrapper to be used. Examples include: file,http,https,ftp,
 * ftps, compress.zlib, compress.bz2, and php. If no wrapper is specified,the function default
 * is used (typically file://).
 * target - Depends on the device used. For filesystem related streams this is typically a path
 * and filename of the desired file.For network related streams this is typically a hostname,often
 * with a path appended.
 * IO stream devices are registered using a call to ph7_vm_config() with a configuration verb
 * set to PH7_VM_CONFIG_IO_STREAM.
 * Currently the PH7 development team is working on the implementation of the http:// and ftp://
 * IO stream protocols. These devices will be available in the next major release of the PH7 engine.
 * Developers wishing to implement their own IO stream devices must understand and follow
 * The PH7 IO Stream C/C++ specification manual (http://ph7.symisc.net/io_stream_spec.html).
 */
struct ph7_io_stream
{
	const char *zName;                                     /* Underlying stream name [i.e: file/http/zip/php,..] */
	int iVersion;                                          /* IO stream structure version [default 1]*/
	int  (*xOpen)(const char *,int,ph7_value *,void **);   /* Open handle*/
	int  (*xOpenDir)(const char *,ph7_value *,void **);    /* Open directory handle */
	void (*xClose)(void *);                                /* Close file handle */
	void (*xCloseDir)(void *);                             /* Close directory handle */
	ph7_int64 (*xRead)(void *,void *,ph7_int64);           /* Read from the open stream */
	int (*xReadDir)(void *,ph7_context *);                 /* Read entry from directory handle */
	ph7_int64 (*xWrite)(void *,const void *,ph7_int64);    /* Write to the open stream */
	int (*xSeek)(void *,ph7_int64,int);                    /* Seek on the open stream */
	int (*xLock)(void *,int);                              /* Lock/Unlock the open stream (see below) */
	void (*xRewindDir)(void *);                            /* Rewind directory handle */
	ph7_int64 (*xTell)(void *);                            /* Current position of the stream  read/write pointer */
	int (*xTrunc)(void *,ph7_int64);                       /* Truncates the open stream to a given length */
	int (*xSync)(void *);                                  /* Flush open stream data */
	int (*xStat)(void *,ph7_value *,ph7_value *);          /* Stat an open stream handle */
};
/*
 * xLock() lock_type value space (what flock() passes down):
 *   < 0                     release the lock
 *   PH7_IO_LOCK_SH   (0)    acquire a shared lock, waiting if necessary
 *   PH7_IO_LOCK_EX   (1)    acquire an exclusive lock, waiting if necessary
 *   PH7_IO_LOCK_SH_NB(2)    shared lock, fail immediately instead of waiting
 *   PH7_IO_LOCK_EX_NB(3)    exclusive lock, fail immediately instead of waiting
 *
 * The first three values are the original contract (a driver written against it
 * read "1 = exclusive, anything else = shared"), so 2 still degrades to the right
 * lock KIND on a driver that predates the non-blocking pair; only 3 degrades to a
 * shared lock there, and only when the script asked for LOCK_EX|LOCK_NB.
 *
 * Returns PH7_OK, SXERR_BUSY when a non-blocking request could not be granted
 * because another holder has the file (php's $would_block), or any other negative
 * value for a genuine lock error.
 */
#define PH7_IO_LOCK_SH     0
#define PH7_IO_LOCK_EX     1
#define PH7_IO_LOCK_SH_NB  2
#define PH7_IO_LOCK_EX_NB  3
/*
 * xSeek() and xTrunc() tell "this device cannot do it AT ALL" apart from "the
 * attempt failed", because php's callers say different things about the two:
 * an unsupported seek is `fseek(): Stream does not support seeking` and an
 * unsupported truncation is `ftruncate(): Can't truncate this stream!`, while
 * a truncation the device supports and the system refused is a SILENT false.
 *
 *   PH7_OK                success
 *   SXERR_NOTIMPLEMENTED  the device has no such operation -- the caller warns
 *   any other negative    the operation was attempted and failed -- silent
 *
 * A driver written before this split answers -1 for both, which lands on the
 * silent arm; a NULL slot is the unsupported one, as it always was.
 */
/*
 * C-API-REF: Please refer to the official documentation for interfaces
 * purpose and expected parameters.
 */
/* Engine Handling Interfaces */
PH7_APIEXPORT int ph7_init(ph7 **ppEngine);
PH7_APIEXPORT int ph7_config(ph7 *pEngine,int nConfigOp,...);
PH7_APIEXPORT int ph7_release(ph7 *pEngine);
/* Compile Interfaces */
PH7_APIEXPORT int ph7_compile(ph7 *pEngine,const char *zSource,int nLen,ph7_vm **ppOutVm);
PH7_APIEXPORT int ph7_compile_v2(ph7 *pEngine,const char *zSource,int nLen,ph7_vm **ppOutVm,int iFlags);
PH7_APIEXPORT int ph7_compile_file(ph7 *pEngine,const char *zFilePath,ph7_vm **ppOutVm,int iFlags);
/* Virtual Machine Handling Interfaces */
PH7_APIEXPORT int ph7_vm_config(ph7_vm *pVm,int iConfigOp,...);
PH7_APIEXPORT int ph7_vm_exec(ph7_vm *pVm,int *pExitStatus);
PH7_APIEXPORT int ph7_vm_reset(ph7_vm *pVm);
PH7_APIEXPORT int ph7_vm_release(ph7_vm *pVm);
PH7_APIEXPORT int ph7_vm_dump_v2(ph7_vm *pVm,int (*xConsumer)(const void *,unsigned int,void *),void *pUserData);
/* In-process Extending Interfaces */
PH7_APIEXPORT int ph7_create_function(ph7_vm *pVm,const char *zName,int (*xFunc)(ph7_context *,int,ph7_value **),void *pUserData);
/* The host's arguments as the process title's storage (cli_set_process_title):
 * call before anything reads argv, and go on with the argv it answers. */
PH7_APIEXPORT char ** ph7_ps_title_save(int argc,char **argv);
PH7_APIEXPORT int ph7_delete_function(ph7_vm *pVm,const char *zName);
PH7_APIEXPORT int ph7_create_constant(ph7_vm *pVm,const char *zName,void (*xExpand)(ph7_value *,void *),void *pUserData);
PH7_APIEXPORT int ph7_delete_constant(ph7_vm *pVm,const char *zName);
/* Foreign Function Parameter Values */
PH7_APIEXPORT int ph7_value_to_int(ph7_value *pValue);
PH7_APIEXPORT int ph7_value_to_bool(ph7_value *pValue);
PH7_APIEXPORT ph7_int64 ph7_value_to_int64(ph7_value *pValue);
PH7_APIEXPORT double ph7_value_to_double(ph7_value *pValue);
PH7_APIEXPORT const char * ph7_value_to_string(ph7_value *pValue,int *pLen);
PH7_APIEXPORT void * ph7_value_to_resource(ph7_value *pValue);
PH7_APIEXPORT int ph7_value_compare(ph7_value *pLeft,ph7_value *pRight,int bStrict);
/* Setting The Result Of A Foreign Function */
PH7_APIEXPORT int ph7_result_int(ph7_context *pCtx,int iValue);
PH7_APIEXPORT int ph7_result_int64(ph7_context *pCtx,ph7_int64 iValue);
PH7_APIEXPORT int ph7_result_bool(ph7_context *pCtx,int iBool);
PH7_APIEXPORT int ph7_result_double(ph7_context *pCtx,double Value);
PH7_APIEXPORT int ph7_result_null(ph7_context *pCtx);
PH7_APIEXPORT int ph7_result_string(ph7_context *pCtx,const char *zString,int nLen);
PH7_APIEXPORT int ph7_result_string_format(ph7_context *pCtx,const char *zFormat,...);
PH7_APIEXPORT int ph7_result_value(ph7_context *pCtx,ph7_value *pValue);
PH7_APIEXPORT int ph7_result_resource(ph7_context *pCtx,void *pUserData);
/* Call Context Handling Interfaces */
PH7_APIEXPORT int ph7_context_output(ph7_context *pCtx,const char *zString,int nLen);
PH7_APIEXPORT int ph7_context_output_format(ph7_context *pCtx,const char *zFormat,...);
PH7_APIEXPORT int ph7_context_throw_error(ph7_context *pCtx,int iErr,const char *zErr);
PH7_APIEXPORT int ph7_context_throw_error_format(ph7_context *pCtx,int iErr,const char *zFormat,...);
PH7_APIEXPORT unsigned int ph7_context_random_num(ph7_context *pCtx);
PH7_APIEXPORT int ph7_context_random_string(ph7_context *pCtx,char *zBuf,int nBuflen);
PH7_APIEXPORT void * ph7_context_user_data(ph7_context *pCtx);
PH7_APIEXPORT int    ph7_context_push_aux_data(ph7_context *pCtx,void *pUserData);
PH7_APIEXPORT void * ph7_context_peek_aux_data(ph7_context *pCtx);
PH7_APIEXPORT void * ph7_context_pop_aux_data(ph7_context *pCtx);
PH7_APIEXPORT unsigned int ph7_context_result_buf_length(ph7_context *pCtx);
PH7_APIEXPORT const char * ph7_function_name(ph7_context *pCtx);
/* Call Context Memory Management Interfaces */
PH7_APIEXPORT void * ph7_context_alloc_chunk(ph7_context *pCtx,unsigned int nByte,int ZeroChunk,int AutoRelease);
PH7_APIEXPORT void * ph7_context_realloc_chunk(ph7_context *pCtx,void *pChunk,unsigned int nByte);
PH7_APIEXPORT void ph7_context_free_chunk(ph7_context *pCtx,void *pChunk);
/* On Demand Dynamically Typed Value Object allocation interfaces */
PH7_APIEXPORT ph7_value * ph7_new_scalar(ph7_vm *pVm);
PH7_APIEXPORT ph7_value * ph7_new_array(ph7_vm *pVm);
PH7_APIEXPORT int ph7_release_value(ph7_vm *pVm,ph7_value *pValue);
PH7_APIEXPORT ph7_value * ph7_context_new_scalar(ph7_context *pCtx);
PH7_APIEXPORT ph7_value * ph7_context_new_array(ph7_context *pCtx);
PH7_APIEXPORT void ph7_context_release_value(ph7_context *pCtx,ph7_value *pValue);
/* Dynamically Typed Value Object Management Interfaces */
PH7_APIEXPORT int ph7_value_int(ph7_value *pVal,int iValue);
PH7_APIEXPORT int ph7_value_int64(ph7_value *pVal,ph7_int64 iValue);
PH7_APIEXPORT int ph7_value_bool(ph7_value *pVal,int iBool);
PH7_APIEXPORT int ph7_value_null(ph7_value *pVal);
PH7_APIEXPORT int ph7_value_double(ph7_value *pVal,double Value);
PH7_APIEXPORT int ph7_value_string(ph7_value *pVal,const char *zString,int nLen);
PH7_APIEXPORT int ph7_value_string_format(ph7_value *pVal,const char *zFormat,...);
PH7_APIEXPORT int ph7_value_reset_string_cursor(ph7_value *pVal);
PH7_APIEXPORT int ph7_value_resource(ph7_value *pVal,void *pUserData);
PH7_APIEXPORT int ph7_value_release(ph7_value *pVal);
PH7_APIEXPORT ph7_value * ph7_array_fetch(ph7_value *pArray,const char *zKey,int nByte);
PH7_APIEXPORT int ph7_array_walk(ph7_value *pArray,int (*xWalk)(ph7_value *,ph7_value *,void *),void *pUserData);
PH7_APIEXPORT int ph7_array_add_elem(ph7_value *pArray,ph7_value *pKey,ph7_value *pValue);
PH7_APIEXPORT int ph7_array_add_strkey_elem(ph7_value *pArray,const char *zKey,ph7_value *pValue);
PH7_APIEXPORT int ph7_array_add_intkey_elem(ph7_value *pArray,int iKey,ph7_value *pValue);
PH7_APIEXPORT unsigned int ph7_array_count(ph7_value *pArray);
PH7_APIEXPORT int ph7_object_walk(ph7_value *pObject,int (*xWalk)(const char *,ph7_value *,void *),void *pUserData);
PH7_APIEXPORT ph7_value * ph7_object_fetch_attr(ph7_value *pObject,const char *zAttr);
PH7_APIEXPORT const char * ph7_object_get_class_name(ph7_value *pObject,int *pLength);
PH7_APIEXPORT int ph7_value_is_int(ph7_value *pVal);
PH7_APIEXPORT int ph7_value_is_float(ph7_value *pVal);
PH7_APIEXPORT int ph7_value_is_bool(ph7_value *pVal);
PH7_APIEXPORT int ph7_value_is_string(ph7_value *pVal);
PH7_APIEXPORT int ph7_value_is_null(ph7_value *pVal);
PH7_APIEXPORT int ph7_value_is_numeric(ph7_value *pVal);
PH7_APIEXPORT int ph7_value_is_callable(ph7_value *pVal);
PH7_APIEXPORT int ph7_value_is_scalar(ph7_value *pVal);
PH7_APIEXPORT int ph7_value_is_array(ph7_value *pVal);
PH7_APIEXPORT int ph7_value_is_object(ph7_value *pVal);
PH7_APIEXPORT int ph7_value_is_resource(ph7_value *pVal);
PH7_APIEXPORT int ph7_value_is_empty(ph7_value *pVal);
/* Fiber Interfaces */
PH7_APIEXPORT int ph7_value_is_fiber(ph7_value *pVal);
PH7_APIEXPORT int ph7_fiber_start(ph7_value *pFiber,int nArg,ph7_value **apArg,ph7_value *pResult);
PH7_APIEXPORT int ph7_fiber_resume(ph7_value *pFiber,ph7_value *pSendValue,ph7_value *pResult);
PH7_APIEXPORT int ph7_fiber_is_suspended(ph7_value *pFiber);
PH7_APIEXPORT int ph7_fiber_is_terminated(ph7_value *pFiber);
PH7_APIEXPORT ph7_value * ph7_fiber_return_value(ph7_value *pFiber);
/* Global Library Management Interfaces */
PH7_APIEXPORT int ph7_lib_init(void);
PH7_APIEXPORT int ph7_lib_config(int nConfigOp,...);
PH7_APIEXPORT int ph7_lib_shutdown(void);
PH7_APIEXPORT int ph7_lib_is_threadsafe(void);
PH7_APIEXPORT const char * ph7_lib_version(void);
PH7_APIEXPORT const char * ph7_lib_signature(void);
PH7_APIEXPORT const char * ph7_lib_ident(void);
PH7_APIEXPORT const char * ph7_lib_copyright(void);
#ifdef __cplusplus
}
#endif /* __cplusplus */
#endif /* _PH7_H_ */
