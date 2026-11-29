/**
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
#include <errno.h>
#include <stdlib.h>
/*
 * php's OnSetPrecision: the value as atol() reads it (leading whitespace and a
 * sign, then digits; anything else ends it, so "abc" is 0 and "3.7" is 3), taken
 * when it is -1 or more. Answers 0 for a refused value.
 */
PH7_PRIVATE int PH7_VmPrecisionParse(const char *zVal,sxu32 nVal,int *piPrecision)
{
	const char *z = zVal,*zEnd = &zVal[nVal];
	sxi64 iVal = 0;
	int bNeg = 0;
	while( z < zEnd && (*z == ' ' || (*z >= '\t' && *z <= '\r')) ){
		z++;
	}
	if( z < zEnd && (*z == '-' || *z == '+') ){
		bNeg = *z == '-';
		z++;
	}
	while( z < zEnd && *z >= '0' && *z <= '9' ){
		if( iVal < 1000000000 ){
			iVal = iVal * 10 + (*z - '0');
		}
		z++;
	}
	if( bNeg ){
		iVal = -iVal;
	}
	if( iVal < -1 ){
		return 0;
	}
	*piPrecision = (int)iVal;
	return 1;
}
#ifndef PH7_DISABLE_BUILTIN_FUNC
/*
 * php.ini subsystem + INI API: a lazily seeded directive table (the static
 * defaults merged with the CLI's -d/-c entries from pVm->aIniCli) behind
 * ini_get / ini_set / ini_restore / ini_get_all / get_cfg_var. Live-wired
 * directives dispatch to the real knobs (error_reporting(), the session state,
 * the default timezone, the diagnostic gates) so the INI view and the engine
 * agree.
 *
 * This was an embedded-PHP chunk over two `__ini_*` C thunks, with the table
 * parked on a private `__IniS` class and five `__ini_*` PHP helpers alongside.
 * All eight of those names are gone: the table is a SySet on the VM and the five
 * functions ARE these C routines. The thunks did not become methods -- there is
 * no class here, only php's global functions -- so, like libxml's, they collapse
 * into the functions they were serving.
 *
 * One thing the move fixes on its own: a diagnostic raised by a prelude function
 * reported the CHUNK's line, so every ini_set()/ini_get_all() warning said
 * "on line 1" regardless of the caller. A C builtin reports the caller's line,
 * which is what php prints.
 */

/* Directive access levels, as php reports them in ini_get_all()['access']. */
#define VM_INI_USER    1
#define VM_INI_PERDIR  2
#define VM_INI_SYSTEM  4
#define VM_INI_ALL     (VM_INI_USER|VM_INI_PERDIR|VM_INI_SYSTEM)

/*
 * The defaults, in the order php's ini_get_all() reports them (sorted by name).
 * Keeping this list sorted is what lets ini_get_all() skip a sort: the seed
 * inserts any CLI-only directive in its sorted position.
 */
static const struct {
	const char *zName;
	const char *zValue;   /* 0 = php's UNSET directive, which reports NULL and
	                       * is not the same thing as "" */
	sxi32 iAccess;
} aIniDefault[] = {
	{ "allow_url_fopen",          "1",          VM_INI_SYSTEM },
	/* php's default is OFF, spelled "0" (STD_PHP_INI_BOOLEAN's default string),
	 * which is what ini_get() answers. Including a remote file is the classic RFI,
	 * and this is what a STREAM_IS_URL wrapper's include is gated on. */
	{ "allow_url_include",        "0",          VM_INI_SYSTEM },
	{ "arg_separator.input",      "&",          VM_INI_PERDIR|VM_INI_SYSTEM },
	{ "arg_separator.output",     "&",          VM_INI_ALL },
	/* the two auto files are php's UNSET directives (declared with no value) */
	{ "auto_append_file",         0,            VM_INI_PERDIR|VM_INI_SYSTEM },
	{ "auto_detect_line_endings", "0",          VM_INI_ALL },
	/* whether _ENV, _REQUEST (and the server's _SERVER) wait for compiled code
	 * to name them before they join $GLOBALS (PH7_VmArrangeGlobals) */
	{ "auto_globals_jit",         "1",          VM_INI_PERDIR|VM_INI_SYSTEM },
	{ "auto_prepend_file",        0,            VM_INI_PERDIR|VM_INI_SYSTEM },
	/* ext/bcmath's only directive: the scale every bc* function defaults its
	 * $scale argument from, and the one slot bcscale() reads and writes. */
	{ "bcmath.scale",             "0",          VM_INI_ALL },
	/* the browser-capabilities file get_browser() would read: php's default
	 * is unset, and a set one needs a parser this engine does not carry */
	{ "browscap",                 0,            VM_INI_SYSTEM },
#ifdef PH7_ENABLE_CURL
	/* ext/curl's one directive: the CA bundle every new handle verifies a peer
	 * against when openssl.cafile names none (CurlSetDefaults) */
	{ "curl.cainfo",              "",           VM_INI_SYSTEM },
#endif
	{ "date.timezone",            "UTC",        VM_INI_ALL },
	/* The four the sun trio defaults from. php ships this point (Jerusalem)
	 * and this zenith (the sun's centre 50 arcminutes below the horizon,
	 * which is refraction plus its own radius) as the stock values. */
	{ "date.default_latitude",    "31.7667",    VM_INI_ALL },
	{ "date.default_longitude",   "35.2333",    VM_INI_ALL },
	{ "date.sunrise_zenith",      "90.833333",  VM_INI_ALL },
	{ "date.sunset_zenith",       "90.833333",  VM_INI_ALL },
	{ "default_charset",          "UTF-8",      VM_INI_ALL },
	/* php bounds a socket wait by this rather than waiting forever, and it is
	 * where stream_socket_accept() takes its default timeout from. */
	{ "default_socket_timeout",   "60",         VM_INI_ALL },
	{ "default_mimetype",         "text/html",  VM_INI_ALL },
	/* Read once, before the program compiles: every name it lists is taken out
	 * of the function table (PH7_VmDisableFunctions), so it is SYSTEM-only. */
	{ "disable_functions",        "",           VM_INI_SYSTEM },
	{ "display_errors",           "",           VM_INI_ALL },
	/* whether a diagnostic raised before the module is up is DISPLAYED as well
	 * as logged (PH7_VmIniStartupReport reads it); php's default is on */
	{ "display_startup_errors",   "1",          VM_INI_ALL },
	/* Directives php keeps whose effect has nothing to act on here: CGI's
	 * doc_root, user_dir and .user.ini, a debug build's zend_debug reports, the
	 * realpath cache, dl() and zend.multibyte's BOM sniffing. The value and its
	 * access level are all a script can see of them; the CLI forces
	 * implicit_flush on, and this engine's output is never held back anyway. */
	{ "doc_root",                 0,            VM_INI_SYSTEM },
	/* the manual link an internal function's diagnostic carries in html_errors
	 * mode (VmHtmlDocrefBody): docref_root + `function.<name>` + docref_ext */
	{ "docref_ext",               "",           VM_INI_ALL },
	{ "docref_root",              "",           VM_INI_ALL },
	{ "enable_dl",                "1",          VM_INI_SYSTEM },
	/* whether a server request's POST body is read as the request starts (into
	 * $_POST); off, the body waits for php://input or request_parse_body() */
	{ "enable_post_data_reading", "1",          VM_INI_PERDIR|VM_INI_SYSTEM },
	{ "error_append_string",      0,            VM_INI_ALL },
	{ "error_log",                0,            VM_INI_ALL },
	/* the mode the logger creates its file with (PH7_VmIniErrorLogMode) */
	{ "error_log_mode",           "0644",       VM_INI_ALL },
	{ "error_prepend_string",     0,            VM_INI_ALL },
	/* UNSET in php too: the level is E_ALL until something writes the directive,
	 * and the directive reads empty (NULL in ini_get_all()) until then */
	{ "error_reporting",          0,            VM_INI_ALL },
	/* where dl() looks; this engine loads no php extension from it */
	{ "extension_dir",            PH7_EXTENSION_DIR, VM_INI_SYSTEM },
	{ "expose_php",               "1",          VM_INI_SYSTEM },
	{ "fatal_error_backtraces",   "1",          VM_INI_ALL },
	/* The From: header the http:// wrapper writes. php ships it UNSET, and the
	 * difference matters: an unset directive writes no header at all, while an
	 * ini_set() to the EMPTY string writes `From: ` -- which is not how
	 * user_agent below behaves. */
	/* No default: an untouched one is the engine's own fiber stack, while an
	 * ini_set() to the empty string reads as 0 bytes (Fiber::start refuses). */
	{ "fiber.stack_size",         0,            VM_INI_ALL },
	{ "from",                     0,            VM_INI_ALL },
	{ "highlight.comment",        "#FF8000",    VM_INI_ALL },
	{ "highlight.default",        "#0000BB",    VM_INI_ALL },
	{ "highlight.html",           "#000000",    VM_INI_ALL },
	{ "highlight.keyword",        "#007700",    VM_INI_ALL },
	{ "highlight.string",         "#DD0000",    VM_INI_ALL },
	{ "html_errors",              "1",          VM_INI_ALL },
	/* ignore_user_abort(): the directive the function reads and writes. php
	 * spells its default "0" rather than the empty string every other boolean
	 * directive here uses, and ini_get() answers that byte. */
	/* php's repeat rule for a diagnostic: see VmIsRepeatedError(). */
	{ "ignore_repeated_errors",   "0",          VM_INI_ALL },
	{ "ignore_repeated_source",   "0",          VM_INI_ALL },
	{ "ignore_user_abort",        "0",          VM_INI_ALL },
	{ "implicit_flush",           "1",          VM_INI_ALL },
	{ "include_path",             ".",          VM_INI_ALL },
	/* The three encodings php derives from default_charset when they are unset,
	 * which is their default: mbstring's internal, HTTP input and HTTP output
	 * encodings follow them (PH7_MbIniEncodingChanged). */
	{ "input_encoding",           0,            VM_INI_ALL },
	{ "internal_encoding",        0,            VM_INI_ALL },
	{ "log_errors",               "1",          VM_INI_ALL },
	/* mail()'s, php's defaults and access: each is fixed once the run starts. */
	{ "mail.add_x_header",        "0",          VM_INI_PERDIR|VM_INI_SYSTEM },
	{ "mail.cr_lf_mode",          "crlf",       VM_INI_PERDIR|VM_INI_SYSTEM },
	{ "mail.force_extra_parameters", 0,         VM_INI_PERDIR|VM_INI_SYSTEM },
	{ "mail.log",                 0,            VM_INI_PERDIR|VM_INI_SYSTEM },
	{ "mail.mixed_lf_and_crlf",   "0",          VM_INI_PERDIR|VM_INI_SYSTEM },
	{ "max_execution_time",       "0",          VM_INI_ALL },
	/* php enforces it only while parsing request input, which a CLI run has none
	 * of; PERDIR|SYSTEM, so a script reads it and cannot set it. */
	{ "max_input_time",           "-1",         VM_INI_PERDIR|VM_INI_SYSTEM },
	{ "max_input_nesting_level",  "64",         VM_INI_PERDIR|VM_INI_SYSTEM },
	{ "max_input_vars",           "1000",       VM_INI_PERDIR|VM_INI_SYSTEM },
	/* ext/mbstring's own, php's defaults. detect_order is the order a run
	 * STARTS with; language is checked and kept, its detect-order defaults
	 * needing encodings PHL does not model. NOT here: http_input, http_output
	 * and internal_encoding, which php deprecates on every write -- the scope
	 * policy removes deprecated surface, as it removed the iconv.* trio. */
	{ "mbstring.detect_order",    0,            VM_INI_ALL },
	{ "mbstring.encoding_translation", "0",     VM_INI_PERDIR|VM_INI_SYSTEM },
	{ "mbstring.http_output_conv_mimetypes", "^(text/|application/xhtml\\+xml)", VM_INI_ALL },
	{ "mbstring.language",        "neutral",    VM_INI_ALL },
	{ "mbstring.regex_retry_limit", "1000000",  VM_INI_ALL },
	{ "mbstring.regex_stack_limit", "100000",   VM_INI_ALL },
	{ "mbstring.strict_detection", "0",         VM_INI_ALL },
	{ "mbstring.substitute_character", 0,       VM_INI_ALL },
	{ "max_memory_limit",         "-1",         VM_INI_SYSTEM },
	{ "memory_limit",             "-1",         VM_INI_ALL },
#ifdef PH7_ENABLE_OPENSSL
	/* ext/openssl's two path directives, php's own defaults (both UNSET, the
	 * empty string) and its access mask (PHP_INI_PERDIR for both). They are
	 * what openssl_get_cert_locations() reports as ini_cafile/ini_capath and
	 * what a TLS peer verification falls back to when a stream context names
	 * no CA of its own. Both ship UNSET rather than empty, which is what php
	 * reports and is a different thing: ini_get_all() answers NULL for an
	 * unset directive and "" for one set to the empty string. php's third, `openssl.libctx`, is not here: it picks
	 * between the default OpenSSL library context and a private one, and this
	 * build has only the default -- registering the name would report a
	 * choice that is not being made. */
	{ "openssl.cafile",           0,            VM_INI_PERDIR },
	{ "openssl.capath",           0,            VM_INI_PERDIR },
#endif
	/* Read once, when a run starts: a value other than 0 opens php's own
	 * output buffer at level 1 (PH7_VmObStartup). Neither is settable from a
	 * script. */
	/* The plain-file doors' allow-list (PH7_VmBasedirAllows). A script may only
	 * tighten it (PH7_VmBasedirTighten); the live value is the VM's. */
	{ "open_basedir",             0,            VM_INI_ALL },
	{ "output_buffering",         "0",          VM_INI_PERDIR|VM_INI_SYSTEM },
	{ "output_encoding",          0,            VM_INI_ALL },
	{ "output_handler",           0,            VM_INI_PERDIR|VM_INI_SYSTEM },
	/* ext/phar's three. `phar.readonly` is php's own default ON: every write
	 * door refuses until an installer turns it off, which is why building an
	 * archive is a `-d phar.readonly=0` job on a stock php too. */
#ifdef PH7_ENABLE_PCRE
	/* ext/pcre's three: the match context's two limits, and whether php would
	 * JIT -- its JIT ignores the depth limit, so this engine drops it too. */
	{ "pcre.backtrack_limit",     "1000000",    VM_INI_ALL },
	{ "pcre.jit",                 "1",          VM_INI_ALL },
	{ "pcre.recursion_limit",     "100000",     VM_INI_ALL },
#endif
	{ "phar.cache_list",          "",           VM_INI_SYSTEM },
	{ "phar.readonly",            "1",          VM_INI_ALL },
	{ "phar.require_hash",        "1",          VM_INI_ALL },
	{ "post_max_size",            "8M",         VM_INI_PERDIR|VM_INI_SYSTEM },
	{ "precision",                "14",         VM_INI_ALL },
	{ "realpath_cache_size",      "4096K",      VM_INI_SYSTEM },
	{ "realpath_cache_ttl",       "120",        VM_INI_SYSTEM },
	/* Whether a request's arguments become $argv/$argc. A command line always
	 * registers them, whatever this says (php's CLI ignores it too), and the one
	 * thing turning it ON does -- deriving $_SERVER['argv'] from a server
	 * request's query string -- php 8.5 deprecates: the scope policy leaves that
	 * out, so here the directive is php's default and nothing more. */
	{ "register_argc_argv",       "0",          VM_INI_PERDIR|VM_INI_SYSTEM },
	{ "report_memleaks",          "1",          VM_INI_ALL },   /* a debug build's leak report */
	{ "report_zend_debug",        "0",          VM_INI_ALL },
	/* which of G, P and C build $_REQUEST, in order; unset means variables_order's */
	{ "request_order",            0,            VM_INI_PERDIR|VM_INI_SYSTEM },
	{ "serialize_precision",      "-1",         VM_INI_ALL },
	/* php's session directives, the whole non-deprecated set: session_start()'s
	 * $options array applies its keys THROUGH this table, so a directive missing
	 * here is an option php accepts and PHL reports as failed.
	 * Six are absent on purpose: php 8.4 DEPRECATES session.sid_length,
	 * session.sid_bits_per_character, session.referer_check, session.use_trans_sid,
	 * session.trans_sid_tags and session.trans_sid_hosts, and the scope policy does not carry
	 * php's deprecated surface. The session.upload_progress.* family goes with the
	 * file uploads the scope policy excludes from a CLI-plus-`-S` engine. */
	{ "session.auto_start",       "0",          VM_INI_PERDIR },
	{ "session.cache_expire",     "180",        VM_INI_ALL },
	{ "session.cache_limiter",    "nocache",    VM_INI_ALL },
	/* The Set-Cookie the session sends is built out of these seven. */
	{ "session.cookie_domain",    "",           VM_INI_ALL },
	{ "session.cookie_httponly",  "0",          VM_INI_ALL },
	{ "session.cookie_lifetime",  "0",          VM_INI_ALL },
	{ "session.cookie_partitioned","0",         VM_INI_ALL },
	{ "session.cookie_path",      "/",          VM_INI_ALL },
	{ "session.cookie_samesite",  "",           VM_INI_ALL },
	{ "session.cookie_secure",    "0",          VM_INI_ALL },
	{ "session.gc_divisor",       "100",        VM_INI_ALL },
	{ "session.gc_maxlifetime",   "1440",       VM_INI_ALL },
	{ "session.gc_probability",   "1",          VM_INI_ALL },
	{ "session.lazy_write",       "1",          VM_INI_ALL },
	{ "session.name",             "PHPSESSID",  VM_INI_ALL },
	{ "session.save_handler",     "files",      VM_INI_ALL },
	{ "session.save_path",        "",           VM_INI_ALL },
	/* Which of php's three session serializers writes the store: `php` (the
	 * `name|<serialized>` runs a stock php install reads), `php_binary` or
	 * `php_serialize`. */
	{ "session.serialize_handler","php",        VM_INI_ALL },
	/* Whether the session sends and reads its id as a cookie at all. PHL has never
	 * read an id from anywhere ELSE, which is what use_only_cookies means. */
	{ "session.use_cookies",      "1",          VM_INI_ALL },
	{ "session.use_only_cookies", "1",          VM_INI_ALL },
	{ "session.use_strict_mode",  "0",          VM_INI_ALL },
	/* where mail() hands the message: the command on POSIX, and on Windows the
	 * SMTP server php's own client speaks to when no command is set */
	{ "sendmail_from",            0,            VM_INI_ALL },
#ifdef __WINNT__
	{ "sendmail_path",            0,            VM_INI_SYSTEM },
#else
	{ "sendmail_path",            "/usr/sbin/sendmail -t -i", VM_INI_SYSTEM },
#endif
	{ "short_open_tag",           "1",          VM_INI_PERDIR|VM_INI_SYSTEM },
	/* The temporary directory before TMPDIR: sys_get_temp_dir() and so
	 * tempnam() and tmpfile(). php.ini or -d only. */
	{ "sys_temp_dir",             0,            VM_INI_SYSTEM },
	/* php's three syslog directives, with php's defaults and php's access masks.
	 * `syslog.filter` is the one this engine READS: it decides which bytes
	 * syslog() escapes and is PHP_INI_ALL, so a script can change it. The other
	 * two are what php's own error logger uses when `error_log = syslog`, a
	 * target this build does not have -- they are declared because ini_get() and
	 * ini_get_all() answer them under php and a program can read either. */
	{ "syslog.facility",          "LOG_USER",   VM_INI_SYSTEM },
	{ "syslog.filter",            "no-ctrl",    VM_INI_ALL },
	{ "syslog.ident",             "php",        VM_INI_SYSTEM },
	{ "SMTP",                     "localhost",  VM_INI_ALL },
	{ "smtp_port",                "25",         VM_INI_ALL },
#ifdef PH7_ENABLE_SQLITE
	/* ext/sqlite3's two directives, in this sorted list's own place. `defensive`
	 * is applied to every connection SQLite3 opens (it is what makes an UPDATE of
	 * sqlite_master refuse, even behind `PRAGMA writable_schema=ON`), and
	 * `extension_dir` is the door loadExtension() is shut behind: empty means
	 * "SQLite Extensions are disabled", and php ships it empty. The access masks
	 * are php's own, which do not agree with each other. */
	{ "sqlite3.defensive",        "1",          VM_INI_USER },
	{ "sqlite3.extension_dir",    0,            VM_INI_SYSTEM },
#endif
	{ "unserialize_callback_func",0,            VM_INI_ALL },
	{ "unserialize_max_depth",    "4096",       VM_INI_ALL },
	{ "upload_max_filesize",      "2M",         VM_INI_PERDIR|VM_INI_SYSTEM },
	/* the URL rewriter's two lists (output_add_rewrite_var): which tags and
	 * attributes get the variables, and which hosts an absolute URL may name */
	{ "url_rewriter.hosts",       "",           VM_INI_ALL },
	{ "url_rewriter.tags",        "form=",      VM_INI_ALL },
	/* The User-Agent the http:// wrapper writes when the request names none.
	 * UNSET like `from` above, and for the same reason -- but the wrapper reads
	 * the two differently: an empty user_agent writes no header at all, while an
	 * empty `from` writes `From: `. */
	{ "user_agent",               0,            VM_INI_ALL },
	{ "user_dir",                 0,            VM_INI_SYSTEM },
	{ "user_ini.cache_ttl",       "300",        VM_INI_SYSTEM },
	{ "user_ini.filename",        ".user.ini",  VM_INI_SYSTEM },
	/* php's own default (no php.ini): the CLI fills $_ENV from E and $_SERVER
	 * from S (PH7_VM_CONFIG_CLI_SERVER). */
	{ "variables_order",          "EGPCS",      VM_INI_PERDIR|VM_INI_SYSTEM },
	/* php's XML-RPC fault shape for a displayed diagnostic (VmXmlrpcDisplay) */
	{ "xmlrpc_error_number",      "0",          VM_INI_ALL },
	{ "xmlrpc_errors",            "0",          VM_INI_SYSTEM },
	{ "zend.assertions",          "-1",         VM_INI_ALL },
	{ "zend.detect_unicode",      "1",          VM_INI_ALL },
	/* The collector's switch: gc_enable()/gc_disable() write it, and a write of
	 * it turns the collector on or off by php's boolean reading. */
	{ "zend.enable_gc",           "1",          VM_INI_ALL },
	/* What a trace keeps of a call's arguments. php's built-in defaults are 0 and
	 * 15; these are the values php.ini-production ships, which is the shape every
	 * trace here has always had: no `args`, and a string argument (where a frame
	 * has one) printed as `'...'`. Both are PHP_INI_ALL. */
	{ "zend.exception_ignore_args","1",         VM_INI_ALL },
	{ "zend.exception_string_param_max_len","0",VM_INI_ALL },
	{ "zend.signal_check",        "0",          VM_INI_SYSTEM },
#ifdef PH7_ENABLE_ZLIB
	/* ext/zlib's three, php's own defaults and its access mask (all three are
	 * PHP_INI_ALL). They are READ by ob_gzhandler() and zlib_get_coding_type()
	 * and by nothing else: php's output-layer compression is a SAPI feature a
	 * command line never turns on, and neither does this. */
	{ "zlib.output_compression",  "0",          VM_INI_ALL },
	{ "zlib.output_compression_level","-1",     VM_INI_ALL },
	{ "zlib.output_handler",      "",           VM_INI_ALL },
#endif
};

static int IniNameIs(const VmIniSlot *pSlot,const char *zName)
{
	sxu32 n = (sxu32)SyStrlen(zName);
	return pSlot->sName.nByte == n && SyMemcmp(pSlot->sName.zString,zName,n) == 0;
}
/*
 * zend_ini_parse_bool semantics, matching the C-side VmIniBool the -d/-c path
 * uses: on/yes/true, else a non-zero integer parse.
 */
static int IniTruthy(const char *zVal,sxu32 nVal)
{
	while( nVal > 0 && (zVal[0] == ' ' || zVal[0] == '\t') ){ zVal++; nVal--; }
	while( nVal > 0 && (zVal[nVal-1] == ' ' || zVal[nVal-1] == '\t') ){ nVal--; }
	if( nVal == 2 && SyStrnicmp(zVal,"on",2) == 0 ){ return 1; }
	if( nVal == 3 && SyStrnicmp(zVal,"yes",3) == 0 ){ return 1; }
	if( nVal == 4 && SyStrnicmp(zVal,"true",4) == 0 ){ return 1; }
	{
		sxi32 iVal = 0;
		if( nVal > 0 && SyStrToInt32(zVal,nVal,(void *)&iVal,0) == SXRET_OK ){
			return iVal != 0;
		}
	}
	return 0;
}
/*
 * The value rules that apply to a `-d name=value` on the COMMAND LINE, which are
 * not the same set IniValueAccepted enforces on ini_set(). php runs each
 * directive's OnUpdate handler at startup too, but several of those refuse only
 * at RUNTIME -- `-d session.serialize_handler=bogus` is taken by php because the
 * serializer table it would look the name up in is still empty -- so this is a
 * per-directive list rather than a shared screen. A value refused here leaves the
 * directive at its default, which is what php reports.
 */
/* Queue one of php's STARTUP diagnostics (vm.sIniStartup). */
static void IniStartupQueue(ph7_vm *pVm,char cKind,const char *zMsg);
PH7_PRIVATE void PH7_VmIniStartupWarning(ph7_vm *pVm,const char *zMsg)
{
	IniStartupQueue(pVm,'W',zMsg);
}
/* ...and a module that refuses to start: its E_CORE_ERROR, and the script then
 * never runs */
PH7_PRIVATE void PH7_VmIniStartupAbort(ph7_vm *pVm,const char *zMsg)
{
	IniStartupQueue(pVm,'F',zMsg);
	pVm->bStartupAbort = 1;
}
/* ...and one php's ini parser writes UNBUFFERED while a module starts: `PHP:  `
 * and the message, straight to standard error, under no display or log rule
 * (zend_ini_parser's ini_error() with ini_parser_unbuffered_errors) */
PH7_PRIVATE void PH7_VmIniStartupRaw(ph7_vm *pVm,const char *zMsg)
{
	IniStartupQueue(pVm,'P',zMsg);
}
/* ...and one raised during REQUEST startup ("PHP Request Startup: ..."), which
 * php displays under the same rule but never forces into the log: the module is
 * up by then, so log_errors alone decides. */
PH7_PRIVATE void PH7_VmIniRequestStartupWarning(ph7_vm *pVm,const char *zMsg)
{
	IniStartupQueue(pVm,'R',zMsg);
}

static void IniStartupQueue(ph7_vm *pVm,char cKind,const char *zMsg)
{
	SyBlobAppend(&pVm->sIniStartup,&cKind,sizeof(char));
	SyBlobAppend(&pVm->sIniStartup,zMsg,(sxu32)SyStrlen(zMsg));
	SyBlobAppend(&pVm->sIniStartup,"\0",sizeof(char));
}
static sxi64 IqParse(const char *zStr,sxu32 nStr,SyBlob *pErr);
/*
 * The directives whose update handler reads the value as a QUANTITY
 * (zend_ini_parse_quantity_warn) -- the set php warns for with `Invalid "<name>"
 * setting. Invalid quantity ...` while still storing the value as written. Taken
 * from php: every directive here, set to "12abc". memory_limit reads an UNSIGNED
 * quantity with rules of its own and is not one of them here.
 */
static const char *const azIniQuantity[] = {
	"bcmath.scale", "default_socket_timeout", "error_log_mode", "fiber.stack_size", "max_input_nesting_level", "max_input_time",
	"max_input_vars", "mbstring.regex_retry_limit", "mbstring.regex_stack_limit",
	"output_buffering", "pcre.backtrack_limit", "pcre.recursion_limit", "post_max_size",
	"realpath_cache_size", "realpath_cache_ttl", "session.cache_expire",
	"session.cookie_lifetime", "session.gc_divisor", "session.gc_maxlifetime",
	"session.gc_probability", "unserialize_max_depth", "upload_max_filesize",
	"user_ini.cache_ttl", "zend.assertions", "zlib.output_compression",
	"zlib.output_compression_level"
};
/*
 * Raise php's quantity warning for a value one of those directives is handed:
 * queued for the startup report when the value comes from the configuration,
 * raised where the script is otherwise. zlib.output_compression takes "on" and
 * "off" before it reads a number.
 */
static void IniQuantityCheck(ph7_vm *pVm,const char *zName,sxu32 nName,const char *zVal,sxu32 nVal,
	int bStartup)
{
	SyBlob sErr;
	sxu32 i;
	for( i = 0 ; i < SX_ARRAYSIZE(azIniQuantity) ; i++ ){
		if( SyStrlen(azIniQuantity[i]) == nName && SyMemcmp(azIniQuantity[i],zName,nName) == 0 ){
			break;
		}
	}
	if( i >= SX_ARRAYSIZE(azIniQuantity) ){
		return;
	}
	if( nName == sizeof("zlib.output_compression")-1
	 && SyMemcmp(zName,"zlib.output_compression",nName) == 0
	 && ((nVal == 2 && SyStrnicmp(zVal,"on",2) == 0) || (nVal == 3 && SyStrnicmp(zVal,"off",3) == 0)) ){
		return;
	}
	SyBlobInit(&sErr,&pVm->sAllocator);
	(void)IqParse(zVal,nVal,&sErr);
	if( SyBlobLength(&sErr) > 0 ){
		SyBlob sMsg;
		SyBlobInit(&sMsg,&pVm->sAllocator);
		SyBlobFormat(&sMsg,"Invalid \"%.*s\" setting. ",(int)nName,zName);
		SyBlobAppend(&sMsg,SyBlobData(&sErr),SyBlobLength(&sErr));
		SyBlobNullAppend(&sMsg);
		if( bStartup ){
			IniStartupQueue(pVm,'W',(const char *)SyBlobData(&sMsg));
		}else{
			PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,(const char *)SyBlobData(&sMsg));
		}
		SyBlobRelease(&sMsg);
	}
	SyBlobRelease(&sErr);
}
/* php's cookie-alphabet rule for session.name (the ini_set() validator's too) */
static int IniSessionNameBad(const char *zVal,sxu32 nVal)
{
	static const char zBad[] = "=,;.[ \t\r\n\013\014";
	sxu32 i;
	sxi64 iDummy = 0;
	if( nVal < 1 ){
		return 1;
	}
	for( i = 0 ; i < nVal ; i++ ){
		if( zVal[i] == 0 || SyByteFind(zBad,sizeof(zBad)-1,zVal[i],0) == SXRET_OK ){
			return 1;
		}
	}
	return SyStrToInt64(zVal,nVal,(void *)&iDummy,0) == SXRET_OK;
}
/* A date.timezone value php's timezone check accepts: UTC, GMT or a name the
 * database resolves. */
static int IniTimezoneKnown(ph7_vm *pVm,const char *zVal,sxu32 nVal)
{
	int bOk = (nVal == 3
	        && (SyStrnicmp(zVal,"UTC",3) == 0 || SyStrnicmp(zVal,"GMT",3) == 0));
#ifdef PH7_ENABLE_TZDB
	if( !bOk ){
		bOk = nVal > 0 && nVal < sizeof(pVm->zDefTz) && PH7_TzFind(zVal,(int)nVal) >= 0;
	}
#else
	SXUNUSED(pVm);
#endif
	return bOk;
}
/* php's OnSetFacility: the facility names it knows, each with its short form.
 * Windows has neither LOG_FTP nor the eight local facilities. */
static int IniSyslogFacilityKnown(const char *zVal,sxu32 nVal)
{
	static const char *const azName[] = {
		"LOG_AUTH", "auth", "security", "LOG_AUTHPRIV", "authpriv", "LOG_CRON", "cron",
		"LOG_DAEMON", "daemon", "LOG_KERN", "kern", "LOG_LPR", "lpr", "LOG_MAIL", "mail",
		"LOG_NEWS", "news", "LOG_SYSLOG", "syslog", "user", "LOG_USER", "LOG_UUCP", "uucp",
#ifndef __WINNT__
		"LOG_FTP", "ftp",
		"LOG_LOCAL0", "local0", "LOG_LOCAL1", "local1", "LOG_LOCAL2", "local2",
		"LOG_LOCAL3", "local3", "LOG_LOCAL4", "local4", "LOG_LOCAL5", "local5",
		"LOG_LOCAL6", "local6", "LOG_LOCAL7", "local7",
#endif
	};
	sxu32 i;
	for( i = 0 ; i < SX_ARRAYSIZE(azName) ; i++ ){
		if( SyStrlen(azName[i]) == nVal && SyMemcmp(azName[i],zVal,nVal) == 0 ){
			return 1;
		}
	}
	return 0;
}
/*
 * The value rules php's update handlers apply wherever a value comes from: the
 * configuration at startup (zWho is 0) or a script's ini_set() (zWho names the
 * call). A refused value leaves the directive as it was. A handler that says
 * why words it through php_error_docref, so the startup copy reads
 * "PHP Startup: ..." and the run-time one "ini_set(): ...". Answers 0 to refuse.
 */
static int IniValueRule(ph7_vm *pVm,const char *zName,sxu32 nName,const char *zVal,sxu32 nVal,
	const char *zWho)
{
	const char *zWhy = 0;
	SyBlob sIgnore;
	sxi64 iVal;
#define INI_RULE_IS(Z) (nName == sizeof(Z)-1 && SyMemcmp(zName,Z,nName) == 0)
	if( INI_RULE_IS("arg_separator.input") || INI_RULE_IS("arg_separator.output")
	 || INI_RULE_IS("variables_order") || INI_RULE_IS("include_path")
	 || INI_RULE_IS("extension_dir") ){
		/* OnUpdateStringUnempty: the empty value, in silence */
		return nVal > 0;
	}
	if( INI_RULE_IS("precision") ){
		/* below -1, in silence */
		int iPrecision;
		return PH7_VmPrecisionParse(zVal,nVal,&iPrecision);
	}
	if( INI_RULE_IS("serialize_precision") ){
		iVal = 0;
		SyStrToInt64(zVal,nVal,(void *)&iVal,0);
		return iVal >= -1;
	}
	if( INI_RULE_IS("bcmath.scale") ){
		/* 0..INT_MAX, in silence; a non-numeric value is taken and reads as 0 */
		iVal = 0;
		SyStrToInt64(zVal,nVal,(void *)&iVal,0);
		return iVal >= 0 && iVal <= 2147483647;
	}
	if( INI_RULE_IS("syslog.facility") ){
		return IniSyslogFacilityKnown(zVal,nVal);
	}
	if( INI_RULE_IS("mail.cr_lf_mode") ){
		/* OnUpdateMailCrLfMode: one of the four, or empty; a refusal is an
		 * E_ERROR at startup that does not stop it, and the default stands */
		if( nVal > 0 && !(nVal == 4 && SyMemcmp(zVal,"crlf",4) == 0) && !(nVal == 2 && SyMemcmp(zVal,"lf",2) == 0)
		 && !(nVal == 5 && SyMemcmp(zVal,"mixed",5) == 0) && !(nVal == 2 && SyMemcmp(zVal,"os",2) == 0) ){
			char zMsg[256];
			if( zWho == 0 ){
				SyBufferFormat(zMsg,sizeof(zMsg),
					"PHP Startup: Invalid value \"%.*s\" for mail.cr_lf_mode. Must be one of: \"crlf\", \"lf\", \"mixed\", \"os\"",
					(int)nVal,zVal);
				IniStartupQueue(pVm,'f',zMsg);
			}
			return 0;
		}
		return 1;
	}
	if( !INI_RULE_IS("max_input_nesting_level") && !INI_RULE_IS("max_input_vars")
	 && !INI_RULE_IS("session.cookie_lifetime") && !INI_RULE_IS("session.gc_divisor")
	 && !INI_RULE_IS("session.gc_probability") ){
		return 1;
	}
	/* The rest read the value as a quantity, as their handlers do (the warning
	 * about a bad one has already been raised). */
	SyBlobInit(&sIgnore,&pVm->sAllocator);
	iVal = IqParse(zVal,nVal,&sIgnore);
	SyBlobRelease(&sIgnore);
	if( INI_RULE_IS("max_input_nesting_level") || INI_RULE_IS("max_input_vars") ){
		/* OnUpdateLongGEZero, in silence */
		return iVal >= 0;
	}
	if( INI_RULE_IS("session.cookie_lifetime") && iVal < 0 ){
		zWhy = "CookieLifetime cannot be negative";
	}else if( INI_RULE_IS("session.gc_divisor") && iVal <= 0 ){
		zWhy = "session.gc_divisor must be greater than 0";
	}else if( INI_RULE_IS("session.gc_probability") && iVal < 0 ){
		zWhy = "session.gc_probability must be greater than or equal to 0";
	}
#undef INI_RULE_IS
	if( zWhy == 0 ){
		return 1;
	}
	if( zWho == 0 ){
		char zMsg[128];
		SyBufferFormat(zMsg,sizeof(zMsg),"PHP Startup: %s",zWhy);
		IniStartupQueue(pVm,'W',zMsg);
	}else{
		char zMsg[160];
		SyBufferFormat(zMsg,sizeof(zMsg),"%s: %s",zWho,zWhy);
		PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,zMsg);
	}
	return 0;
}
static int IniStartupValueAccepted(ph7_vm *pVm,const SyString *pName,const char *zVal,sxu32 nVal)
{
	IniQuantityCheck(pVm,pName->zString,pName->nByte,zVal,nVal,1);
	if( !IniValueRule(pVm,pName->zString,pName->nByte,zVal,nVal,0) ){
		return 0;
	}
	if( nVal == 0 && pName->nByte == sizeof("sys_temp_dir")-1
	 && SyMemcmp(pName->zString,"sys_temp_dir",sizeof("sys_temp_dir")-1) == 0 ){
		/* php's OnUpdateStringUnempty: an empty value is refused and the
		 * directive stays unset */
		return 0;
	}
#ifndef PH7_DISABLE_BUILTIN_FUNC
	if( pName->nByte > sizeof("mbstring.")-1 && SyMemcmp(pName->zString,"mbstring.",sizeof("mbstring.")-1) == 0
	 && !PH7_MbIniStartupAccepted(pVm,pName->zString,(int)pName->nByte,zVal,(int)nVal) ){
		return 0;
	}
#endif
	if( pName->nByte == sizeof("session.name")-1
	 && SyMemcmp(pName->zString,"session.name",sizeof("session.name")-1) == 0
	 && IniSessionNameBad(zVal,nVal) ){
		char zMsg[256];
		SyBufferFormat(zMsg,sizeof(zMsg),
			"PHP Startup: session.name \"%.*s\" must not be numeric, empty, contain null bytes"
			" or any of the following characters \"=,;.[ \\t\\r\\n\\013\\014\"",
			(int)nVal,zVal);
		IniStartupQueue(pVm,'W',zMsg);
		return 0;
	}
	if( pName->nByte == sizeof("session.save_handler")-1
	 && SyMemcmp(pName->zString,"session.save_handler",sizeof("session.save_handler")-1) == 0
	 && nVal == 4 && SyStrnicmp(zVal,"user",4) == 0 ){
		/* php refuses it at startup as at run time, but as an E_CORE_ERROR -- a
		 * "Fatal error" that does not stop the startup -- and keeps `files`. */
		IniStartupQueue(pVm,'F',"PHP Startup: Session save handler \"user\" cannot be set by ini_set()");
		return 0;
	}
	if( pName->nByte == sizeof("date.timezone")-1
	 && SyMemcmp(pName->zString,"date.timezone",sizeof("date.timezone")-1) == 0
	 && !IniTimezoneKnown(pVm,zVal,nVal) ){
		/* php's update handler refuses it at startup as at run time, and the
		 * directive keeps its default. No timezone has been chosen yet, so the
		 * one it names is UTC. */
		char zMsg[256];
		SyBufferFormat(zMsg,sizeof(zMsg),
			"PHP Startup: Invalid date.timezone value '%.*s', using 'UTC' instead",
			(int)nVal,zVal);
		IniStartupQueue(pVm,'W',zMsg);
		return 0;
	}
	if( pName->nByte == sizeof("syslog.filter")-1
	 && SyMemcmp(pName->zString,"syslog.filter",sizeof("syslog.filter")-1) == 0 ){
		return (nVal == 3 && SyMemcmp(zVal,"all",3) == 0)
		    || (nVal == 7 && SyMemcmp(zVal,"no-ctrl",7) == 0)
		    || (nVal == 5 && SyMemcmp(zVal,"ascii",5) == 0)
		    || (nVal == 3 && SyMemcmp(zVal,"raw",3) == 0);
	}
	if( pName->nByte == sizeof("zend.exception_string_param_max_len")-1
	 && SyMemcmp(pName->zString,"zend.exception_string_param_max_len",pName->nByte) == 0 ){
		sxi64 iVal = 0;
		SyStrToInt64(zVal,nVal,(void *)&iVal,0);
		return iVal >= 0 && iVal <= 1000000;
	}
	return 1;
}
/*
 * Build the table: the static defaults, then the CLI queue merged over them (an
 * unknown CLI name is appended as a new INI_ALL directive, as the chunk did),
 * then sorted by name so ini_get_all() can walk it in php's order without a sort.
 */
static sxu32 IniParseBytes(const char *zVal,sxu32 nVal,int *pbUnlimited);
static sxi32 IniSeed(ph7_vm *pVm)
{
	sxu32 i,j;
	VmIniEntry *aCli;
	VmIniSlot *aSlot;
	if( pVm->bIniSeeded ){
		return SXRET_OK;
	}
	pVm->bIniSeeded = 1; /* set FIRST: the live-wired writes below re-enter nothing,
	                      * but a future one must never recurse into the seed */
	for( i = 0 ; i < SX_ARRAYSIZE(aIniDefault) ; i++ ){
		VmIniSlot sSlot;
		SyStringInitFromBuf(&sSlot.sName,aIniDefault[i].zName,SyStrlen(aIniDefault[i].zName));
		sSlot.iAccess = aIniDefault[i].iAccess;
		SyBlobInit(&sSlot.sGlobal,&pVm->sAllocator);
		SyBlobInit(&sSlot.sLocal,&pVm->sAllocator);
		/* A row with no value at all is php's UNSET directive, which is not the
		 * empty string: it reports NULL everywhere the raw value is shown. */
		sSlot.bGlobalNull = sSlot.bLocalNull = aIniDefault[i].zValue ? 0 : 1;
		if( aIniDefault[i].zValue ){
			SyBlobAppend(&sSlot.sGlobal,aIniDefault[i].zValue,
				(sxu32)SyStrlen(aIniDefault[i].zValue));
			SyBlobAppend(&sSlot.sLocal,aIniDefault[i].zValue,
				(sxu32)SyStrlen(aIniDefault[i].zValue));
		}
		if( SySetPut(&pVm->aIniTab,(const void *)&sSlot) != SXRET_OK ){
			return SXERR_MEM;
		}
	}
	aCli = (VmIniEntry *)SySetBasePtr(&pVm->aIniCli);
	for( i = 0 ; i < SySetUsed(&pVm->aIniCli) ; i++ ){
		int bFound = 0;
		if( pVm->bMemStartupRefused && aCli[i].sName.nByte == sizeof("memory_limit")-1
		 && SyMemcmp(aCli[i].sName.zString,"memory_limit",sizeof("memory_limit")-1) == 0 ){
			continue;   /* refused when it was applied (PH7_VmApplyMemoryLimit) */
		}
		if( !IniStartupValueAccepted(pVm,&aCli[i].sName,aCli[i].sValue.zString,
			aCli[i].sValue.nByte) ){
			continue;   /* the directive keeps its default, as it does under php */
		}
		aSlot = (VmIniSlot *)SySetBasePtr(&pVm->aIniTab);
		for( j = 0 ; j < SySetUsed(&pVm->aIniTab) ; j++ ){
			if( aSlot[j].sName.nByte == aCli[i].sName.nByte
			 && SyMemcmp(aSlot[j].sName.zString,aCli[i].sName.zString,aCli[i].sName.nByte) == 0 ){
				SyBlobReset(&aSlot[j].sGlobal);
				SyBlobReset(&aSlot[j].sLocal);
				SyBlobAppend(&aSlot[j].sGlobal,aCli[i].sValue.zString,aCli[i].sValue.nByte);
				SyBlobAppend(&aSlot[j].sLocal,aCli[i].sValue.zString,aCli[i].sValue.nByte);
				/* `-d name=` names the directive on the command line, so what it
				 * carries is a value -- the empty one, never the unset state. */
				aSlot[j].bGlobalNull = aSlot[j].bLocalNull = 0;
				bFound = 1;
				break;
			}
		}
		if( !bFound && aCli[i].sName.nByte > sizeof("phl.")-1
		 && SyMemcmp(aCli[i].sName.zString,"phl.",sizeof("phl.")-1) == 0 ){
			/* A name php does not know is no directive there: ini_get() answers
			 * false, ini_set() refuses it, ini_get_all() leaves it out, and only
			 * get_cfg_var() reads it back. PHL's own knobs (`phl.*`, a namespace
			 * php never uses) are the exception: they become directives here. */
			VmIniSlot sSlot;
			/* aIniCli holds VM-lifetime copies already, so the name can be aliased. */
			sSlot.sName = aCli[i].sName;
			sSlot.iAccess = VM_INI_ALL;
			sSlot.bGlobalNull = sSlot.bLocalNull = 0;
			SyBlobInit(&sSlot.sGlobal,&pVm->sAllocator);
			SyBlobInit(&sSlot.sLocal,&pVm->sAllocator);
			SyBlobAppend(&sSlot.sGlobal,aCli[i].sValue.zString,aCli[i].sValue.nByte);
			SyBlobAppend(&sSlot.sLocal,aCli[i].sValue.zString,aCli[i].sValue.nByte);
			if( SySetPut(&pVm->aIniTab,(const void *)&sSlot) != SXRET_OK ){
				return SXERR_MEM;
			}
		}
	}
	if( pVm->nMaxMemLimit > 0 ){
		/* a startup memory_limit above max_memory_limit was clamped
		 * (PH7_VmApplyMemoryLimit): the directive reads the maximum */
		aSlot = (VmIniSlot *)SySetBasePtr(&pVm->aIniTab);
		for( j = 0 ; j < SySetUsed(&pVm->aIniTab) ; j++ ){
			if( IniNameIs(&aSlot[j],"memory_limit") ){
				int bUnl = 0;
				sxu32 nBytes = IniParseBytes((const char *)SyBlobData(&aSlot[j].sGlobal),
					SyBlobLength(&aSlot[j].sGlobal),&bUnl);
				if( bUnl || nBytes > pVm->nMaxMemLimit ){
					SyBlobReset(&aSlot[j].sGlobal);
					SyBlobReset(&aSlot[j].sLocal);
					SyBlobAppend(&aSlot[j].sGlobal,SyBlobData(&pVm->sMaxMemLimit),SyBlobLength(&pVm->sMaxMemLimit));
					SyBlobAppend(&aSlot[j].sLocal,SyBlobData(&pVm->sMaxMemLimit),SyBlobLength(&pVm->sMaxMemLimit));
				}
				break;
			}
		}
	}
	/* Insertion sort by name (the table is ~30 entries and already nearly sorted:
	 * only CLI-introduced directives are out of place). */
	aSlot = (VmIniSlot *)SySetBasePtr(&pVm->aIniTab);
	for( i = 1 ; i < SySetUsed(&pVm->aIniTab) ; i++ ){
		VmIniSlot sTmp = aSlot[i];
		j = i;
		while( j > 0 ){
			const VmIniSlot *pPrev = &aSlot[j-1];
			sxu32 nMin = pPrev->sName.nByte < sTmp.sName.nByte ? pPrev->sName.nByte : sTmp.sName.nByte;
			sxi32 iCmp = SyMemcmp(pPrev->sName.zString,sTmp.sName.zString,nMin);
			if( iCmp == 0 ){
				iCmp = (sxi32)pPrev->sName.nByte - (sxi32)sTmp.sName.nByte;
			}
			if( iCmp <= 0 ){
				break;
			}
			aSlot[j] = aSlot[j-1];
			j--;
		}
		aSlot[j] = sTmp;
	}
	/* Boot-apply the CLI values for the live-wired session knobs. The engine knobs
	 * (error_reporting / date.timezone) were already applied C-side by
	 * PH7_VM_CONFIG_INI_ENTRY. */
	aSlot = (VmIniSlot *)SySetBasePtr(&pVm->aIniTab);
	for( i = 0 ; i < SySetUsed(&pVm->aIniTab) ; i++ ){
		SyBlob *pDst = 0;
		if( IniNameIs(&aSlot[i],"session.name") ){
			if( SyBlobLength(&aSlot[i].sGlobal) != sizeof("PHPSESSID")-1
			 || SyMemcmp(SyBlobData(&aSlot[i].sGlobal),"PHPSESSID",sizeof("PHPSESSID")-1) != 0 ){
				pDst = &pVm->sSessName;
			}
		}else if( IniNameIs(&aSlot[i],"session.save_path") ){
			if( SyBlobLength(&aSlot[i].sGlobal) > 0 ){
				pDst = &pVm->sSessPath;
			}
		}
		if( pDst ){
			sxu32 nLen = SyBlobLength(&aSlot[i].sGlobal);
			const char *zVal = (const char *)SyBlobData(&aSlot[i].sGlobal);
			while( nLen > 0 && zVal[nLen-1] == '/' ){ nLen--; } /* rtrim('/') */
			SyBlobReset(pDst);
			SyBlobAppend(pDst,zVal,nLen);
		}
	}
	return SXRET_OK;
}
/*
 * php's own built-in default for the rows above that hold the CLI's value
 * instead: php_cli.c's HARDCODED_INI writes these two over the default at
 * startup, and `--ini=diff` compares against the default underneath. (The CLI's
 * html_errors=0 reaches this table as a command-line entry, so its row keeps
 * php's default already.)
 */
static const struct {
	const char *zName;
	const char *zValue;
} aIniBuiltin[] = {
	{ "implicit_flush",     "0" },
	{ "max_execution_time", "30" },
};
/* Append one quoted value, or php's `(none)` for an unset one. */
static void IniReportValue(SyBlob *pOut,const char *zVal,sxu32 nVal,int bNull)
{
	if( bNull ){
		SyBlobAppend(pOut,"(none)",sizeof("(none)")-1);
		return;
	}
	SyBlobAppend(pOut,"\"",sizeof(char));
	SyBlobAppend(pOut,zVal,nVal);
	SyBlobAppend(pOut,"\"",sizeof(char));
}
/* php's zend_binary_strcasecmp, for the directive names */
static int IniNameOrder(const SyString *pA,const SyString *pB)
{
	sxu32 n = pA->nByte < pB->nByte ? pA->nByte : pB->nByte, i;
	for( i = 0 ; i < n ; i++ ){
		int a = (unsigned char)pA->zString[i], b = (unsigned char)pB->zString[i];
		if( a >= 'A' && a <= 'Z' ) a += 'a' - 'A';
		if( b >= 'A' && b <= 'Z' ) b += 'a' - 'A';
		if( a != b ){
			return a - b;
		}
	}
	return (int)pA->nByte - (int)pB->nByte;
}
/*
 * php CLI's `--ini` and `--ini=diff` (php_cli.c PHP_CLI_MODE_SHOW_INI_CONFIG and
 * _DIFF), written through xOut. The configuration file path is php's compiled
 * PHP_CONFIG_FILE_PATH, the directory it searches for php.ini; PHL searches none
 * (it reads only the file `-c` names), so the path is empty, and it scans no
 * directory for more. The diff walks every directive in name order and prints
 * the ones whose startup value is not the built-in default, the way php does
 * after its php.ini and -d entries are in.
 */
PH7_PRIVATE sxi32 PH7_VmIniReport(ph7_vm *pVm,int bDiff,ProcIniReportOut xOut,void *pUser)
{
	SyBlob sOut;
	sxi32 rc;
	SyBlobInit(&sOut,&pVm->sAllocator);
	if( !bDiff ){
		SyString *pFile = &pVm->pEngine->xConf.sIniFile;
		SyBlobAppend(&sOut,"Configuration File (php.ini) Path: \"\"\n",
			sizeof("Configuration File (php.ini) Path: \"\"\n")-1);
		SyBlobAppend(&sOut,"Loaded Configuration File:         ",
			sizeof("Loaded Configuration File:         ")-1);
		IniReportValue(&sOut,pFile->zString,pFile->nByte,pFile->nByte < 1);
		SyBlobAppend(&sOut,"\nScan for additional .ini files in: (none)\n"
			"Additional .ini files parsed:      (none)\n",
			sizeof("\nScan for additional .ini files in: (none)\n"
			"Additional .ini files parsed:      (none)\n")-1);
	}else{
		VmIniSlot *aSlot;
		VmIniSlot **apSort;
		sxu32 i,j,nSlot;
		IniSeed(&(*pVm));
		aSlot = (VmIniSlot *)SySetBasePtr(&pVm->aIniTab);
		nSlot = SySetUsed(&pVm->aIniTab);
		SyBlobAppend(&sOut,"Non-default INI settings:\n",sizeof("Non-default INI settings:\n")-1);
		/* php sorts the names case-blind; the table is in order already but a
		 * CLI-only `phl.` directive is appended to it, so sort a view */
		apSort = nSlot > 0 ? (VmIniSlot **)SyMemBackendAlloc(&pVm->sAllocator,nSlot * sizeof(VmIniSlot *)) : 0;
		for( i = 0 ; apSort && i < nSlot ; i++ ){
			VmIniSlot *pIns = &aSlot[i];
			for( j = i ; j > 0 && IniNameOrder(&apSort[j-1]->sName,&pIns->sName) > 0 ; j-- ){
				apSort[j] = apSort[j-1];
			}
			apSort[j] = pIns;
		}
		for( i = 0 ; apSort && i < nSlot ; i++ ){
			VmIniSlot *pSlot = apSort[i];
			const char *zDef = 0;
			sxu32 nDef;
			for( j = 0 ; j < SX_ARRAYSIZE(aIniDefault) ; j++ ){
				if( IniNameIs(pSlot,aIniDefault[j].zName) ){
					zDef = aIniDefault[j].zValue;
					break;
				}
			}
			for( j = 0 ; j < SX_ARRAYSIZE(aIniBuiltin) ; j++ ){
				if( IniNameIs(pSlot,aIniBuiltin[j].zName) ){
					zDef = aIniBuiltin[j].zValue;
					break;
				}
			}
			nDef = zDef ? (sxu32)SyStrlen(zDef) : 0;
			if( pSlot->bGlobalNull && zDef == 0 ){
				continue;
			}
			if( !pSlot->bGlobalNull && zDef != 0 && nDef == SyBlobLength(&pSlot->sGlobal)
			 && (nDef == 0 || SyMemcmp(zDef,SyBlobData(&pSlot->sGlobal),nDef) == 0) ){
				continue;
			}
			SyBlobAppend(&sOut,pSlot->sName.zString,pSlot->sName.nByte);
			SyBlobAppend(&sOut,": ",sizeof(": ")-1);
			IniReportValue(&sOut,zDef,nDef,zDef == 0);
			SyBlobAppend(&sOut," -> ",sizeof(" -> ")-1);
			IniReportValue(&sOut,(const char *)SyBlobData(&pSlot->sGlobal),SyBlobLength(&pSlot->sGlobal),
				pSlot->bGlobalNull);
			SyBlobAppend(&sOut,"\n",sizeof(char));
		}
		if( apSort ){
			SyMemBackendFree(&pVm->sAllocator,apSort);
		}
	}
	rc = xOut(SyBlobData(&sOut),SyBlobLength(&sOut),pUser);
	SyBlobRelease(&sOut);
	return rc;
}
static VmIniSlot * IniFind(ph7_vm *pVm,const char *zName,sxu32 nName)
{
	VmIniSlot *aSlot = (VmIniSlot *)SySetBasePtr(&pVm->aIniTab);
	sxu32 n;
	for( n = 0 ; n < SySetUsed(&pVm->aIniTab) ; n++ ){
		if( aSlot[n].sName.nByte == nName
		 && SyMemcmp(aSlot[n].sName.zString,zName,nName) == 0 ){
			return &aSlot[n];
		}
	}
	return 0;
}
/*
 * The EFFECTIVE current value. For a live-wired directive the runtime knob is
 * the truth, not the stored local value, so that ini_get() and the knob's own
 * accessor can never disagree.
 */
static void IniLiveGet(ph7_vm *pVm,VmIniSlot *pSlot,SyBlob *pOut)
{
	SyBlobReset(pOut);
	if( IniNameIs(pSlot,"error_reporting") ){
		/* php keeps the string as it was written ("E_ALL", " 32767", "12abc")
		 * and reads its number the way strtol() does. A level set some other
		 * way -- a host's own configuration -- shows as that number. */
		sxi32 iStored = 0;
		int iLevel = pVm->bErrReport ? (int)pVm->iErrMask : 0;
		if( pSlot->bLocalNull && iLevel == PH7_E_ALL_MASK ){
			return;   /* php's unset directive (level E_ALL) reads empty */
		}
		if( SyBlobLength(&pSlot->sLocal) > 0 ){
			SyStrToInt32((const char *)SyBlobData(&pSlot->sLocal),SyBlobLength(&pSlot->sLocal),
				(void *)&iStored,0);
		}
		if( iStored != iLevel ){
			char zBuf[32];
			int nBuf = SyBufferFormat(zBuf,sizeof(zBuf),"%d",iLevel);
			SyBlobAppend(pOut,zBuf,(sxu32)nBuf);
			return;
		}
		SyBlobAppend(pOut,SyBlobData(&pSlot->sLocal),SyBlobLength(&pSlot->sLocal));
		return;
	}
	if( IniNameIs(pSlot,"session.name") ){
		SyBlobAppend(pOut,SyBlobData(&pVm->sSessName),SyBlobLength(&pVm->sSessName));
		return;
	}
	if( IniNameIs(pSlot,"session.save_path") && SyBlobLength(&pVm->sSessPath) > 0 ){
		SyBlobAppend(pOut,SyBlobData(&pVm->sSessPath),SyBlobLength(&pVm->sSessPath));
		return;
	}
	if( IniNameIs(pSlot,"include_path") ){
		/* The VM's path SET is the store; this directive is a view of it, so
		 * ini_get() and get_include_path() can never name different paths. */
		PH7_VmGetIncludePath(pVm,pOut);
		return;
	}
	SyBlobAppend(pOut,SyBlobData(&pSlot->sLocal),SyBlobLength(&pSlot->sLocal));
}
/*
 * Push a new value at the runtime knob behind a live-wired directive. The stored
 * local value is updated by the caller either way.
 */
/*
 * php's byte shorthand: a plain integer, optionally suffixed K, M or G (case
 * insensitive, no "B"). `-1` -- and any negative -- means UNLIMITED, which is the
 * CLI default. Anything unparseable reads as 0, which php also treats as
 * "allocate nothing", so it is left to say exactly that rather than being
 * silently promoted to unlimited.
 */
static sxu32 IniParseBytes(const char *zVal,sxu32 nVal,int *pbUnlimited)
{
	sxi64 iVal = 0;
	sxu32 n = 0;
	int bNeg = 0;
	*pbUnlimited = 0;
	while( n < nVal && (zVal[n] == ' ' || zVal[n] == '\t') ){ n++; }
	if( n < nVal && (zVal[n] == '-' || zVal[n] == '+') ){
		bNeg = (zVal[n] == '-');
		n++;
	}
	while( n < nVal && zVal[n] >= '0' && zVal[n] <= '9' ){
		iVal = iVal * 10 + (zVal[n] - '0');
		if( iVal > (sxi64)0x7FFFFFFF ){ iVal = (sxi64)0x7FFFFFFF; } /* clamp: the field is 32-bit */
		n++;
	}
	if( bNeg ){
		*pbUnlimited = 1;   /* php: any negative memory_limit is "no limit" */
		return 0;
	}
	if( n < nVal ){
		sxi64 nMul = 0;
		switch( zVal[n] ){
			case 'k': case 'K': nMul = 1024; break;
			case 'm': case 'M': nMul = 1024 * 1024; break;
			case 'g': case 'G': nMul = 1024 * 1024 * 1024; break;
			default: nMul = 0; break;
		}
		if( nMul > 0 ){
			iVal = (iVal > (sxi64)0x7FFFFFFF / nMul) ? (sxi64)0x7FFFFFFF : iVal * nMul;
		}
	}
	return (sxu32)iVal;
}
/*
 * Arm the allocator's total live-byte ceiling from a memory_limit value, and answer
 * whether it took. THE one place the directive is interpreted: ini_set() reaches it
 * through the validator and `-d name=value` reaches it directly, and a rule that
 * lived in only one of those would hold for one door and not the other.
 *
 * The one directive that reaches into the ALLOCATOR. php enforces a ceiling and
 * kills the script with a fatal when a request would cross it; PHL stored the
 * string and enforced nothing, so a runaway allocation -- a reference cycle nothing
 * reclaims is the usual way in -- had no ceiling below the kernel's, and
 * the OOM killer took the whole process instead of the script. On a shared box that
 * is not the script's problem any more: it is everything else's.
 *
 * Unlimited is the CLI default here as it is in php, so a plain run is unchanged.
 */
/*
 * memory_limit's two warnings come from its update handler, which php also runs
 * at STARTUP -- where there is no script to report against and no output wired
 * yet (raising it directly then called through a null consumer): those wait in
 * the startup queue, which prints them `in Unknown on line 0` as php does.
 */
static void IniMemLimitWarn(ph7_vm *pVm,const char *zMsg)
{
	if( pVm->nMagic == PH7_VM_INIT ){
		PH7_VmIniStartupWarning(pVm,zMsg);
	}else{
		PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,zMsg);
	}
}
/* php 8.5's max_memory_limit, a startup ceiling (OnChangeMaxMemoryLimit). */
PH7_PRIVATE void PH7_VmApplyMaxMemoryLimit(ph7_vm *pVm,const char *zVal,sxu32 nVal)
{
	int bUnlimited = 0;
	sxu32 nBytes = IniParseBytes(zVal,nVal,&bUnlimited);
	pVm->nMaxMemLimit = bUnlimited ? 0 : nBytes;
	SyBlobReset(&pVm->sMaxMemLimit);
	SyBlobAppend(&pVm->sMaxMemLimit,zVal,nVal);
}
PH7_PRIVATE int PH7_VmApplyMemoryLimit(ph7_vm *pVm,const char *zVal,sxu32 nVal)
{
	int bUnlimited = 0;
	sxu32 nBytes = IniParseBytes(zVal,nVal,&bUnlimited);
	pVm->bMemClamped = 0;
	if( pVm->nMaxMemLimit > 0 && (bUnlimited || nBytes > pVm->nMaxMemLimit) ){
		/* php's OnChangeMemoryLimit: a limit above max_memory_limit becomes the
		 * maximum -- with its warning, except for -1, which asks for "none" and
		 * is clamped in silence -- and the directive then reads the maximum's
		 * own spelling */
		if( !bUnlimited ){
			char zMsg[200];
			SyBufferFormat(zMsg,sizeof(zMsg),
				"Failed to set memory_limit to %u bytes. Setting to max_memory_limit instead (currently: %u bytes)",
				nBytes,pVm->nMaxMemLimit);
			IniMemLimitWarn(pVm,zMsg);
		}
		nBytes = pVm->nMaxMemLimit;
		bUnlimited = 0;
		pVm->bMemClamped = 1;
	}
	if( !bUnlimited && nBytes > 0 && nBytes < pVm->sAllocator.nMemUsed ){
		/* php REFUSES to lower the ceiling below what is already in use --
		 * zend_set_memory_limit answers FAILURE -- and it does so from the
		 * directive's own OnUpdate handler, which is why the rule holds at STARTUP
		 * (`-d memory_limit=8K` warns and runs on) exactly as it holds for
		 * ini_set(). Arming a ceiling the interpreter is already past is not a
		 * limit, it is a delayed crash: the very next allocation is fatal.
		 *
		 * Without the rule, a library that PROBES the limit by setting a small one
		 * dies instead of learning that it cannot -- monolog's StreamHandler sizes
		 * its write chunk exactly that way, and its test walks 1M, 10M, 1024M, 3G
		 * in turn, reading the false back and skipping.
		 *
		 * php prints this one WITHOUT the `ini_set(): ` prefix its other ini
		 * warnings carry, because it comes from the handler and not from the call. */
		char zMsg[160];
		SyBufferFormat(zMsg,sizeof(zMsg),
			"Failed to set memory limit to %u bytes (Current memory usage is %u bytes)",
			nBytes,pVm->sAllocator.nMemUsed);
		IniMemLimitWarn(pVm,zMsg);
		if( pVm->nMagic == PH7_VM_INIT ){
			/* php's handler answered FAILURE: the entry keeps what it had */
			pVm->bMemStartupRefused = 1;
		}
		return 0;
	}
	pVm->sAllocator.nMemLimit = bUnlimited ? 0 : nBytes;
	pVm->sAllocator.nMemLimitHit = 0;
	pVm->sAllocator.nMemTried = 0;
	return 1;
}
static void IniLiveSet(ph7_vm *pVm,VmIniSlot *pSlot,const char *zVal,sxu32 nVal,const char *zFunc)
{
#ifndef PH7_DISABLE_BUILTIN_FUNC
	if( pSlot->sName.nByte > sizeof("mbstring.")-1
	 && SyMemcmp(pSlot->sName.zString,"mbstring.",sizeof("mbstring.")-1) == 0
	 && PH7_MbIniDirectiveSet(pVm,pSlot->sName.zString,(int)pSlot->sName.nByte,zVal,(int)nVal,zFunc) ){
		return;
	}
#endif
	if( IniNameIs(pSlot,"default_charset") || IniNameIs(pSlot,"internal_encoding")
	 || IniNameIs(pSlot,"input_encoding") || IniNameIs(pSlot,"output_encoding") ){
		/* php's php_internal_encoding_changed hook: mbstring re-derives each of
		 * its three encodings that no script has set outright. zFunc names the
		 * builtin its warnings blame; 0 is the silent end-of-run restore. */
#ifndef PH7_DISABLE_BUILTIN_FUNC
		PH7_MbIniEncodingChanged(pVm,zFunc);
#else
		SXUNUSED(zFunc);
#endif
		return;
	}
	if( IniNameIs(pSlot,"precision") ){
		(void)PH7_VmPrecisionParse(zVal,nVal,&pVm->iPrecision);
		return;
	}
	if( IniNameIs(pSlot,"serialize_precision") ){
		(void)PH7_VmPrecisionParse(zVal,nVal,&pVm->iSerialPrecision);
		return;
	}
	if( IniNameIs(pSlot,"error_reporting") ){
		/* php's handler: no value at all (the unset directive ini_restore()
		 * puts back) is E_ALL; a written one, even "", is its number */
		sxi32 iVal = pSlot->bLocalNull ? PH7_E_ALL_MASK : 0;
		if( nVal > 0 ){
			SyStrToInt32(zVal,nVal,(void *)&iVal,0);
		}
		pVm->iErrMask = iVal;
		pVm->bErrReport = iVal != 0;
		pVm->bErrMaskSet = 1;
		return;
	}
	if( IniNameIs(pSlot,"memory_limit") ){
		(void)PH7_VmApplyMemoryLimit(pVm,zVal,nVal);
		return;
	}
	if( IniNameIs(pSlot,"display_errors") ){
		pVm->iDisplayErrors = PH7_VmDisplayErrorsMode(zVal,nVal);
		return;
	}
	if( IniNameIs(pSlot,"html_errors") ){
		pVm->bHtmlErrors = IniTruthy(zVal,nVal);
		return;
	}
	if( IniNameIs(pSlot,"short_open_tag") ){
		/* read by the raw-text splitter and token_get_all() (php's
		 * CG(short_tags)) for every unit compiled from here on */
		pVm->bShortTagOff = !IniTruthy(zVal,nVal);
		return;
	}
	if( IniNameIs(pSlot,"zend.enable_gc") ){
		pVm->bGcEnabled = IniTruthy(zVal,nVal);
		return;
	}
	if( IniNameIs(pSlot,"max_execution_time") ){
		/* set_time_limit() and ini_set() both: the count starts again from zero */
		sxi64 iSec = 0;
		if( nVal > 0 ){
			(void)SyStrToInt64(zVal,nVal,(void *)&iSec,0);
		}
		PH7_VmApplyTimeLimit(pVm,iSec);
		return;
	}
#ifdef PH7_ENABLE_PCRE
	if( IniNameIs(pSlot,"pcre.backtrack_limit") || IniNameIs(pSlot,"pcre.recursion_limit") ){
		sxi64 iVal = 0;
		if( nVal > 0 ){
			(void)SyStrToInt64(zVal,nVal,(void *)&iVal,0);
		}
		if( IniNameIs(pSlot,"pcre.backtrack_limit") ){
			pVm->iPcreBacktrackLimit = iVal;
		}else{
			pVm->iPcreRecursionLimit = iVal;
		}
		return;
	}
	if( IniNameIs(pSlot,"pcre.jit") ){
		pVm->bPcreJit = IniTruthy(zVal,nVal);
		return;
	}
#endif
	if( IniNameIs(pSlot,"log_errors") ){
		pVm->bLogErrors = IniTruthy(zVal,nVal);
		return;
	}
	if( IniNameIs(pSlot,"error_log") ){
		/* Where the LOG copy goes. php re-reads the directive per message rather
		 * than holding the file open, so a script that moves it mid-run moves the
		 * next line -- and clearing it hands the rest of the run back to the
		 * error stream. */
		SyBlobReset(&pVm->sErrLogPath);
		if( nVal > 0 ){
			SyBlobAppend(&pVm->sErrLogPath,zVal,nVal);
		}
		SyBlobNullAppend(&pVm->sErrLogPath);
		return;
	}
	if( IniNameIs(pSlot,"session.name") || IniNameIs(pSlot,"session.save_path") ){
		int bPath = IniNameIs(pSlot,"session.save_path");
		SyBlob *pDst = bPath ? &pVm->sSessPath : &pVm->sSessName;
		sxu32 nLen = nVal;
		if( bPath ){
			while( nLen > 0 && zVal[nLen-1] == '/' ){ nLen--; }
		}
		SyBlobReset(pDst);
		SyBlobAppend(pDst,zVal,nLen);
		return;
	}
	if( IniNameIs(pSlot,"open_basedir") ){
		/* zFunc is set for a run-time write (ini_set(), ini_restore()), which may
		 * only tighten the list; the end-of-request restore (zFunc 0) is php's
		 * DEACTIVATE stage and takes the startup value as written. */
		SyBlob sNew;
		SyBlobInit(&sNew,&pVm->sAllocator);
		if( zFunc == 0 ){
			SyBlobAppend(&sNew,zVal,nVal);
			SyBlobNullAppend(&sNew);
		}else if( PH7_VmBasedirTighten(pVm,zVal,nVal,&sNew) != 0 ){
			SyBlobRelease(&sNew);
			return;
		}
		SyBlobReset(&pVm->sOpenBasedir);
		SyBlobAppend(&pVm->sOpenBasedir,SyBlobData(&sNew),SyBlobLength(&sNew));
		SyBlobNullAppend(&pVm->sOpenBasedir);
		SyBlobRelease(&sNew);
		return;
	}
	if( IniNameIs(pSlot,"include_path") ){
		/* The one write that moves the include walk. Refused empty by the caller
		 * (php's OnUpdateStringUnempty), so nVal is never 0 on the ini_set() path;
		 * the boot/-d and ini_restore() paths carry a real value too. */
		PH7_VmSetIncludePath(pVm,zVal,nVal);
		return;
	}
	if( IniNameIs(pSlot,"date.timezone") ){
		/* Validated already (IniValueAccepted), so what arrives here is a name
		 * that resolves. It moves the default UNLESS a script has already named
		 * one outright: php latches on date_default_timezone_set(), after which
		 * the directive still records what it is handed and the default no
		 * longer follows it. The stored spelling is the caller's own bytes. */
		if( pVm->bDefTzExplicit ){
			return;
		}
		if( nVal > 0 && nVal < sizeof(pVm->zDefTz) ){
			SyMemcpy(zVal,pVm->zDefTz,nVal);
			pVm->zDefTz[nVal] = 0;
			pVm->nDefTz = nVal;
		}
		return;
	}
}
/*
 * A session directive is settable only while there is no session to disturb: not
 * once one is ACTIVE (the store is open and the cookie decided), and not once
 * headers have gone out. Answers TRUE (having raised the warning) when the write
 * must be refused.
 */
static int IniSessionLocked(ph7_vm *pVm,VmIniSlot *pSlot,const char *zFunc)
{
	char zMsg[160];
	const char *zWhy;
	if( pSlot->sName.nByte < sizeof("session.")-1
	 || SyMemcmp(pSlot->sName.zString,"session.",sizeof("session.")-1) != 0 ){
		return 0;
	}
	int bActive = (pVm->iSessStatus == 2 /* PHP_SESSION_ACTIVE */);
	if( bActive ){
		zWhy = "when a session is active";
	}else if( pVm->bHeadersSent ){
		zWhy = "after headers have already been sent";
	}else{
		return 0;
	}
	SyBufferFormat(zMsg,sizeof(zMsg),
		"%s(): Session ini settings cannot be changed %s",zFunc,zWhy);
	{
		/* php names the session_start() or the output behind the refusal. */
		SyBlob sMsg;
		SyBlobInit(&sMsg,&pVm->sAllocator);
		SyBlobAppend(&sMsg,zMsg,(sxu32)SyStrlen(zMsg));
		PH7_VmAppendWhere(pVm,&sMsg,bActive);
		SyBlobNullAppend(&sMsg);
		PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,(const char *)SyBlobData(&sMsg));
		SyBlobRelease(&sMsg);
	}
	return 1;
}
/*
 * The per-directive value rules php enforces on every write, and the diagnostic
 * each one raises. zWho is the whole prefix php puts on it -- "ini_set()" or, when
 * session_start() is applying its $options array, "session_start()" -- because php
 * blames the call that made the write, not the API underneath it.
 */
static int IniValueAccepted(ph7_vm *pVm,VmIniSlot *pSlot,const char *zVal,sxu32 nVal,
	const char *zWho)
{
	char zMsg[256];
	/* php's handler reads the number before it decides anything else. */
	IniQuantityCheck(pVm,pSlot->sName.zString,pSlot->sName.nByte,zVal,nVal,0);
	if( IniNameIs(pSlot,"zend.assertions") ){
		/* php: the compiled-out state (any NEGATIVE value) is a php.ini-only
		 * switch, and so is leaving it -- a run-time change is refused whenever
		 * the two numbers differ and either is below zero. Unprefixed warning,
		 * exactly as php prints it. */
		SyBlob sIgnore;
		sxi64 iCur,iNew;
		SyBlobInit(&sIgnore,&pVm->sAllocator);
		iCur = IqParse((const char *)SyBlobData(&pSlot->sLocal),SyBlobLength(&pSlot->sLocal),&sIgnore);
		iNew = IqParse(zVal,nVal,&sIgnore);
		SyBlobRelease(&sIgnore);
		if( iCur != iNew && (iCur < 0 || iNew < 0) ){
			PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,
				"zend.assertions may be completely enabled or disabled only in php.ini");
			return 0;
		}
	}
	if( !IniValueRule(pVm,pSlot->sName.zString,pSlot->sName.nByte,zVal,nVal,zWho) ){
		return 0;
	}
	if( IniNameIs(pSlot,"open_basedir") ){
		/* php's OnUpdateBaseDir: refused in silence unless it TIGHTENS the list */
		SyBlob sNew;
		int rc;
		SyBlobInit(&sNew,&pVm->sAllocator);
		rc = PH7_VmBasedirTighten(pVm,zVal,nVal,&sNew);
		SyBlobRelease(&sNew);
		if( rc != 0 ){
			return 0;
		}
	}
	if( SyBlobLength(&pVm->sOpenBasedir) > 0 && nVal > 0
	 && (IniNameIs(pSlot,"error_log") || IniNameIs(pSlot,"mail.log") || IniNameIs(pSlot,"session.save_path")) ){
		/* php screens a run-time destination with the warning (OnUpdateErrorLog,
		 * OnUpdateMailLog, OnUpdateSaveDir); `syslog` is no file, and a save path
		 * is judged by its part after the last `;` (the N;MODE; prefix). */
		char zFn[64],zPath[4100];
		const char *zP = zVal;
		sxu32 nP = nVal,k;
		int nWho = (int)SyStrlen(zWho);
		if( IniNameIs(pSlot,"session.save_path") ){
			for( k = nVal ; k > 0 ; k-- ){
				if( zVal[k-1] == ';' ){
					zP = &zVal[k];
					nP = nVal - k;
					break;
				}
			}
		}
		if( !(IniNameIs(pSlot,"error_log") && nVal == sizeof("syslog")-1 && SyMemcmp(zVal,"syslog",nVal) == 0)
		 && nP > 0 && nP < sizeof(zPath) ){
			if( nWho > 2 && zWho[nWho-1] == ')' && zWho[nWho-2] == '(' ){
				nWho -= 2;   /* the screen writes its own "()" */
			}
			if( nWho >= (int)sizeof(zFn) ){
				nWho = (int)sizeof(zFn) - 1;
			}
			SyMemcpy(zWho,zFn,(sxu32)nWho);
			zFn[nWho] = 0;
			SyMemcpy(zP,zPath,nP);
			zPath[nP] = 0;
			if( PH7_VmBasedirRefused(pVm,zFn,zPath) ){
				return 0;
			}
		}
	}
	if( (IniNameIs(pSlot,"zlib.output_compression") || IniNameIs(pSlot,"zlib.output_handler"))
	 && pVm->bHeadersSent ){
		/* php refuses either once anything has reached the output -- held in a
		 * buffer does not count -- because the compressing handler could no
		 * longer see it all. */
		SyBufferFormat(zMsg,sizeof(zMsg),"%s: Cannot change %.*s - headers already sent",
			zWho,(int)pSlot->sName.nByte,pSlot->sName.zString);
		PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,zMsg);
		return 0;
	}
#ifndef PH7_DISABLE_BUILTIN_FUNC
	if( pSlot->sName.nByte > sizeof("mbstring.")-1
	 && SyMemcmp(pSlot->sName.zString,"mbstring.",sizeof("mbstring.")-1) == 0 ){
		int rc = PH7_MbIniValueAccepted(pVm,pSlot->sName.zString,(int)pSlot->sName.nByte,
			zVal,(int)nVal,zWho);
		if( rc >= 0 ){
			return rc;
		}
	}
#endif
	if( IniNameIs(pSlot,"memory_limit") ){
		/* One rule, one warning, one place: the applier owns both, so ini_set() and
		 * the `-d` startup path cannot drift apart. Arming from the validator is
		 * idempotent -- an ACCEPTED value is then written and re-applied through
		 * IniLiveSet with the same bytes, and a refused one is never written. */
		return PH7_VmApplyMemoryLimit(pVm,zVal,nVal);
	}
	if( IniNameIs(pSlot,"date.timezone") ){
		/* The directive and date_default_timezone_set() are one rule, and this is
		 * the place php enforces it on every write: a name neither table resolves
		 * is REFUSED, with a warning that names the value it kept instead, and
		 * the directive is left alone. The `-d` startup path asks the same
		 * question (IniStartupValueAccepted) and words it as a startup warning. */
		if( !IniTimezoneKnown(pVm,zVal,nVal) ){
			SyBufferFormat(zMsg,sizeof(zMsg),
				"%s: Invalid date.timezone value '%.*s', using '%.*s' instead",
				zWho,(int)nVal,zVal,(int)pVm->nDefTz,pVm->zDefTz);
			PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,zMsg);
			return 0;
		}
		return 1;
	}
	if( IniNameIs(pSlot,"syslog.filter")
	 && !(nVal == 3 && SyMemcmp(zVal,"all",3) == 0)
	 && !(nVal == 7 && SyMemcmp(zVal,"no-ctrl",7) == 0)
	 && !(nVal == 5 && SyMemcmp(zVal,"ascii",5) == 0)
	 && !(nVal == 3 && SyMemcmp(zVal,"raw",3) == 0) ){
		/* php names the four modes in its OnUpdate handler and refuses anything
		 * else in silence, keeping what the directive had -- so
		 * `ini_set('syslog.filter','bogus')` is false and reads back unchanged.
		 * The match is CASE-SENSITIVE there: `ASCII` is refused where `ascii` is
		 * taken, which is not what most of php's word-valued directives do. */
		return 0;
	}
	if( IniNameIs(pSlot,"fiber.stack_size") ){
		/* php's OnUpdateFiberStackSize: a negative quantity is refused, and says so
		 * unprefixed */
		SyBlob sIgnore;
		sxi64 iSize;
		SyBlobInit(&sIgnore,&pVm->sAllocator);
		iSize = IqParse(zVal,nVal,&sIgnore);
		SyBlobRelease(&sIgnore);
		if( iSize < 0 ){
			PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,"fiber.stack_size must be a positive number");
			return 0;
		}
	}
	if( IniNameIs(pSlot,"zend.exception_string_param_max_len") ){
		/* php bounds it to 0..1000000 and refuses anything outside in silence; a
		 * NON-numeric value is taken, as bcmath.scale's is, and reads as 0. */
		sxi64 iVal = 0;
		SyStrToInt64(zVal,nVal,(void *)&iVal,0);
		if( iVal < 0 || iVal > 1000000 ){
			return 0;
		}
	}
	if( IniNameIs(pSlot,"session.serialize_handler")
	 && !(nVal == 3 && SyMemcmp(zVal,"php",3) == 0)
	 && !(nVal == 10 && SyMemcmp(zVal,"php_binary",10) == 0)
	 && !(nVal == 13 && SyMemcmp(zVal,"php_serialize",13) == 0) ){
		/* php looks the name up in its registered serializer list and refuses what
		 * it cannot find, keeping the directive where it was. */
		SyBufferFormat(zMsg,sizeof(zMsg),
			"%s: Serialization handler \"%.*s\" cannot be found",zWho,(int)nVal,zVal);
		PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,zMsg);
		return 0;
	}
	if( IniNameIs(pSlot,"session.save_handler")
	 && !(SyStrlen(zWho) == sizeof("session_set_save_handler()")-1
	   && SyMemcmp(zWho,"session_set_save_handler()",sizeof("session_set_save_handler()")-1) == 0) ){
		/* php looks the module up when it is written: `files` is the one this build
		 * registers, and `user` is session_set_save_handler()'s to install -- a
		 * plain write of it is refused by name. */
		/* php's module lookup ignores case, so `User` is the user store too */
		if( nVal == 4 && SyStrnicmp(zVal,"user",4) == 0 ){
			SyBufferFormat(zMsg,sizeof(zMsg),
				"%s: Session save handler \"user\" cannot be set by ini_set()",zWho);
			PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,zMsg);
			return 0;
		}
		if( !(nVal == 5 && SyStrnicmp(zVal,"files",5) == 0) ){
			SyBufferFormat(zMsg,sizeof(zMsg),
				"%s: Session save handler \"%.*s\" cannot be found",zWho,(int)nVal,zVal);
			PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,zMsg);
			return 0;
		}
	}
	if( IniNameIs(pSlot,"session.name") ){
		/* The name goes out as a COOKIE name and comes back as one, so php holds it
		 * to the cookie alphabet -- and refuses a numeric one, which a browser would
		 * hand back as an integer array key. */
		static const char zBad[] = "=,;.[ \t\r\n\013\014";
		sxu32 i;
		int bBad = nVal < 1;
		for( i = 0 ; !bBad && i < nVal ; i++ ){
			if( zVal[i] == 0 || SyByteFind(zBad,sizeof(zBad)-1,zVal[i],0) == SXRET_OK ){
				bBad = 1;
			}
		}
		if( !bBad ){
			sxi64 iDummy = 0;
			bBad = SyStrToInt64(zVal,nVal,(void *)&iDummy,0) == SXRET_OK;
		}
		if( bBad ){
			SyBufferFormat(zMsg,sizeof(zMsg),
				"%s: session.name \"%.*s\" must not be numeric, empty, contain null bytes"
				" or any of the following characters \"=,;.[ \\t\\r\\n\\013\\014\"",
				zWho,(int)nVal,zVal);
			PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,zMsg);
			return 0;
		}
	}
	return 1;
}
/*
 * Store one written value.  A write always leaves a local value; what it does to
 * the GLOBAL one depends on whether there was ever a global to keep. php saves
 * the original at the first modification and reports THAT as global_value -- but
 * an UNSET directive has no original to save, so its global_value starts reading
 * the written value instead, and only ini_restore() puts the NULL back.
 */
static void IniWriteLocal(VmIniSlot *pSlot,const char *zVal,sxu32 nVal)
{
	SyBlobReset(&pSlot->sLocal);
	SyBlobAppend(&pSlot->sLocal,zVal,nVal);
	pSlot->bLocalNull = 0;
}
/*
 * What global_value reports: the saved original, unless there was none -- in
 * which case it is whatever the directive currently holds, NULL included.
 */
static int IniGlobalValue(VmIniSlot *pSlot,const char **pz,sxu32 *pn)
{
	if( !pSlot->bGlobalNull ){
		*pz = (const char *)SyBlobData(&pSlot->sGlobal);
		*pn = SyBlobLength(&pSlot->sGlobal);
		return 1;
	}
	if( pSlot->bLocalNull ){
		return 0;   /* still unset: php reports NULL */
	}
	*pz = (const char *)SyBlobData(&pSlot->sLocal);
	*pn = SyBlobLength(&pSlot->sLocal);
	return 1;
}
/*
 * IniSessionLocked() for a directive named from C: session_start() asks it of
 * each $options entry, as php's ini write does. An unknown or non-user directive
 * is not locked; its write simply fails.
 */
PH7_PRIVATE int PH7_VmIniSessionLocked(ph7_vm *pVm,const char *zName,sxu32 nName,const char *zFunc)
{
	VmIniSlot *pSlot;
	if( IniSeed(pVm) != SXRET_OK ){
		return 0;
	}
	pSlot = IniFind(pVm,zName,nName);
	if( pSlot == 0 || (pSlot->iAccess & VM_INI_USER) == 0 ){
		return 0;
	}
	return IniSessionLocked(pVm,pSlot,zFunc);
}
/*
 * Write a directive from C, the way ini_set() writes it. Answers 0 when the write
 * was refused (unknown name, not user-settable, or a value the directive's own
 * rule rejects) -- which is exactly what session_start()'s $options reports as
 * `Setting option "%s" failed`.
 */
/*
 * Whether the directive holds a value at all -- php's NULL ("unset") is not
 * the empty string -- copying it into pValue when it does.
 */
PH7_PRIVATE int PH7_VmIniIsSet(ph7_vm *pVm,const char *zName,SyBlob *pValue)
{
	VmIniSlot *pSlot;
	if( IniSeed(pVm) != SXRET_OK ){
		return 0;
	}
	pSlot = IniFind(pVm,zName,(sxu32)SyStrlen(zName));
	if( pSlot == 0 || pSlot->bLocalNull ){
		return 0;
	}
	if( pValue ){
		SyBlobReset(pValue);
		SyBlobAppend(pValue,SyBlobData(&pSlot->sLocal),SyBlobLength(&pSlot->sLocal));
	}
	return 1;
}
PH7_PRIVATE int PH7_VmIniSet(ph7_vm *pVm,const char *zName,sxu32 nName,
	const char *zVal,sxu32 nVal,const char *zWho)
{
	VmIniSlot *pSlot;
	if( IniSeed(pVm) != SXRET_OK ){
		return 0;
	}
	pSlot = IniFind(pVm,zName,nName);
	if( pSlot == 0 || (pSlot->iAccess & VM_INI_USER) == 0 ){
		return 0;
	}
	if( !IniValueAccepted(pVm,pSlot,zVal,nVal,zWho) ){
		return 0;
	}
	if( IniNameIs(pSlot,"memory_limit") && pVm->bMemClamped ){
		/* clamped to max_memory_limit: the directive reads the maximum */
		zVal = (const char *)SyBlobData(&pVm->sMaxMemLimit);
		nVal = SyBlobLength(&pVm->sMaxMemLimit);
	}
	IniWriteLocal(pSlot,zVal,nVal);
	IniLiveSet(pVm,pSlot,zVal,nVal,zWho);
	return 1;
}
/*
 * php's zend_disable_functions(): the list splits on spaces and commas, and each
 * name is DELETED from the internal function table by its exact (lower-case)
 * key -- so it is undefined to a call, to function_exists() and to Reflection,
 * and a user function may then take the name. exit, die and clone cannot go;
 * php's warning prints the name from an unterminated pointer, so it runs on to
 * the end of the whole list. Runs before the program is compiled, as php's does
 * at module startup, so the declaration guard no longer sees what was removed.
 */
PH7_PRIVATE void PH7_VmDisableFunctions(ph7_vm *pVm)
{
	SyBlob sList,sName;
	const char *z,*zEnd,*zStart = 0;
	SyBlobInit(&sList,&pVm->sAllocator);
	SyBlobInit(&sName,&pVm->sAllocator);
	PH7_VmIniGetStr(pVm,"disable_functions",&sList);
	z = (const char *)SyBlobData(&sList);
	zEnd = z + SyBlobLength(&sList);
	for( ;; ){
		if( z < zEnd && *z != ' ' && *z != ',' ){
			if( zStart == 0 ){
				zStart = z;
			}
			z++;
			continue;
		}
		if( zStart ){
			sxu32 n = (sxu32)(z - zStart);
			if( (n == 4 && SyMemcmp(zStart,"exit",4) == 0)
			 || (n == 3 && SyMemcmp(zStart,"die",3) == 0)
			 || (n == 5 && SyMemcmp(zStart,"clone",5) == 0) ){
				SyBlobReset(&sName);
				SyBlobAppend(&sName,"Cannot disable function ",sizeof("Cannot disable function ")-1);
				SyBlobAppend(&sName,zStart,(sxu32)(zEnd - zStart));
				SyBlobAppend(&sName,"()",2);
				SyBlobNullAppend(&sName);
				IniStartupQueue(pVm,'W',(const char *)SyBlobData(&sName));
			}else{
				PH7_VmDisableInternalFunc(pVm,zStart,n);
			}
			zStart = 0;
		}
		if( z >= zEnd ){
			break;
		}
		z++;
	}
	SyBlobRelease(&sName);
	SyBlobRelease(&sList);
}
/*
 * Report what php's startup said about the configuration, once, before the first
 * run: there is no script frame under it, so `in Unknown on line 0`.
 */
PH7_PRIVATE void PH7_VmIniStartupReport(ph7_vm *pVm)
{
	const char *z,*zEnd;
	if( !pVm->bIniStartupDone ){
		(void)IniSeed(pVm);
#ifndef PH7_DISABLE_BUILTIN_FUNC
		/* mbstring reads its encodings from the configuration as it starts up,
		 * and says so here when a name is bad (PHP Startup:). */
		PH7_MbIniStartup(pVm);
		PH7_BrowscapStartup(pVm);
#endif
		pVm->bIniStartupDone = 1;
	}
	/* (a VM the server runs again reports only what ITS request queued: the
	 * request startup's own diagnostics) */
	z = (const char *)SyBlobData(&pVm->sIniStartup);
	zEnd = z + SyBlobLength(&pVm->sIniStartup);
	if( z < zEnd ){
		/* php's rule for a diagnostic raised before the module is up: it is
		 * DISPLAYED only when display_startup_errors agrees with display_errors,
		 * and LOGGED when log_errors asks or when either of those two is off,
		 * so a startup problem is never lost. */
		int iDisplay = pVm->iDisplayErrors,bLog = pVm->bLogErrors;
		/* A plain boolean, unlike display_errors: "stderr" reads as off. */
		int bStartupShown = PH7_VmIniGetBool(pVm,"display_startup_errors",1);
		while( z < zEnd ){
			char cKind = z[0];
			const char *zMsg = &z[1];
			int bSentBefore = pVm->bHeadersSent;
			pVm->iDisplayErrors = bStartupShown ? iDisplay : PH7_DISPLAY_ERRORS_OFF;
			pVm->bLogErrors = bLog || (cKind != 'R' && pVm->iDisplayErrors == PH7_DISPLAY_ERRORS_OFF);
			pVm->bNoFrameLoc = 1;
			if( cKind == 'P' ){
				ProcConsumer xErr = pVm->pEngine->xConf.xErr;
				if( xErr ){
					xErr("PHP:  ",sizeof("PHP:  ")-1,pVm->pEngine->xConf.pErrData);
					xErr(zMsg,(unsigned int)SyStrlen(zMsg),pVm->pEngine->xConf.pErrData);
				}
				pVm->iDisplayErrors = iDisplay;
				pVm->bLogErrors = bLog;
				pVm->bNoFrameLoc = 0;
				z = zMsg + SyStrlen(zMsg) + 1;
				continue;
			}
			if( cKind == 'F' || cKind == 'f' ){
				/* No trace for either kind: php 8.5.13 takes the fatal error's
				 * backtrace only while the executor is active, and at startup it
				 * is not ('f', an update handler's E_ERROR, never had one) */
				pVm->bFatalNoTrace = 1;
				PH7_VmFatalError(pVm,"%s",zMsg);
				pVm->bFatalNoTrace = 0;
				/* php's error handler sets EG(exit_status) to 255 for an error of
				 * that class even here, and the run that follows keeps it unless
				 * the script exits with a status of its own */
				pVm->iExitStatus = 255;
			}else{
				PH7_VmThrowError(pVm,0,PH7_CTX_WARNING,zMsg);
			}
			pVm->bNoFrameLoc = 0;
			if( cKind != 'R' && !bSentBefore ){
				/* php prints a MODULE startup diagnostic before its output layer
				 * exists: the response has not begun, so a session_name() or a
				 * header() in the script is still allowed */
				pVm->bHeadersSent = 0;
			}
			z = zMsg + SyStrlen(zMsg) + 1;
		}
		pVm->iDisplayErrors = iDisplay;
		pVm->bLogErrors = bLog;
	}
	if( SyBlobLength(&pVm->sIniStartup) > 0 ){
		/* ...and php's request startup then forgets them: error_get_last() in the
		 * script has not seen any. */
		pVm->nLastErrType = 0;
		pVm->nLastErrLine = 0;
		SyBlobReset(&pVm->sLastErrMsg);
		SyBlobReset(&pVm->sLastErrFile);
	}
	SyBlobRelease(&pVm->sIniStartup);
}
/* string|false ini_get(string $option) */
static int vm_builtin_ini_get(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	VmIniSlot *pSlot;
	const char *zName;
	int nName = 0;
	SyBlob sOut;
	if( nArg < 1 || IniSeed(pVm) != SXRET_OK ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zName = ph7_value_to_string(apArg[0],&nName);
	pSlot = IniFind(pVm,zName,(sxu32)nName);
	if( pSlot == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	SyBlobInit(&sOut,&pVm->sAllocator);
	IniLiveGet(pVm,pSlot,&sOut);
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOut),(int)SyBlobLength(&sOut));
	SyBlobRelease(&sOut);
	return PH7_OK;
}
/* string|false ini_set(string $option, string|int|float|bool|null $value) */
static int vm_builtin_ini_set(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	VmIniSlot *pSlot;
	const char *zName;
	const char *zVal;
	int nName = 0, nVal = 0;
	SyBlob sOld;
	char zWho[64];
	if( nArg < 2 || IniSeed(pVm) != SXRET_OK ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php takes $value as a bare zval and switches on its type: an array, any
	 * object (a Stringable one too) and a resource fall to its own refusal,
	 * which names no given type (the signature row carries `~` for that). */
	if( ph7_value_is_array(apArg[1]) || ph7_value_is_object(apArg[1])
	 || ph7_value_is_resource(apArg[1]) ){
		return PH7_VmThrowException(pCtx,"TypeError",
			"%s(): Argument #2 ($value) must be of type string|int|float|bool|null",
			ph7_function_name(pCtx));
	}
	zName = ph7_value_to_string(apArg[0],&nName);
	pSlot = IniFind(pVm,zName,(sxu32)nName);
	if( pSlot == 0 || (pSlot->iAccess & VM_INI_USER) == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( IniSessionLocked(pVm,pSlot,ph7_function_name(pCtx)) ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	/* php: phar's two guards may be raised at run time but never lowered
	 * below what the configuration started with -- the refusal is silent. */
	if( IniNameIs(pSlot,"phar.readonly") || IniNameIs(pSlot,"phar.require_hash") ){
		const char *zNew;
		int nNew = 0;
		if( ph7_value_is_bool(apArg[1]) ){
			zNew = ph7_value_to_bool(apArg[1]) ? "1" : "";
			nNew = (int)SyStrlen(zNew);
		}else{
			zNew = ph7_value_to_string(apArg[1],&nNew);
		}
		if( IniTruthy((const char *)SyBlobData(&pSlot->sGlobal),SyBlobLength(&pSlot->sGlobal))
		 && !IniTruthy(zNew,(sxu32)nNew) ){
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
	}
	/* The OLD value php answers is the effective one, read before the write. */
	SyBlobInit(&sOld,&pVm->sAllocator);
	IniLiveGet(pVm,pSlot,&sOld);
	/* php stringifies the incoming value, with a bool becoming "1"/"" . */
	if( ph7_value_is_bool(apArg[1]) ){
		zVal = ph7_value_to_bool(apArg[1]) ? "1" : "";
		nVal = (int)SyStrlen(zVal);
	}else{
		zVal = ph7_value_to_string(apArg[1],&nVal);
	}
	SyBufferFormat(zWho,sizeof(zWho),"%s()",ph7_function_name(pCtx));
	if( !IniValueAccepted(pVm,pSlot,zVal,(sxu32)nVal,zWho) ){
		SyBlobRelease(&sOld);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( IniNameIs(pSlot,"memory_limit") && pVm->bMemClamped ){
		/* clamped to max_memory_limit: the directive reads the maximum */
		zVal = (const char *)SyBlobData(&pVm->sMaxMemLimit);
		nVal = (int)SyBlobLength(&pVm->sMaxMemLimit);
	}
	IniWriteLocal(pSlot,zVal,(sxu32)nVal);
	IniLiveSet(pVm,pSlot,zVal,(sxu32)nVal,ph7_function_name(pCtx));
	ph7_result_string(pCtx,(const char *)SyBlobData(&sOld),(int)SyBlobLength(&sOld));
	SyBlobRelease(&sOld);
	return PH7_OK;
}
/* void ini_restore(string $option) */
static int vm_builtin_ini_restore(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	VmIniSlot *pSlot;
	const char *zName;
	int nName = 0;
	ph7_result_null(pCtx);
	if( nArg < 1 || IniSeed(pVm) != SXRET_OK ){
		return PH7_OK;
	}
	zName = ph7_value_to_string(apArg[0],&nName);
	pSlot = IniFind(pVm,zName,(sxu32)nName);
	if( pSlot == 0 || IniSessionLocked(pVm,pSlot,"ini_restore") ){
		return PH7_OK;
	}
	if( IniNameIs(pSlot,"open_basedir") ){
		/* a restore is a run-time write too: one that would widen the list is
		 * refused, and the directive keeps the value it has */
		SyBlob sNew;
		int rc;
		SyBlobInit(&sNew,&pVm->sAllocator);
		rc = PH7_VmBasedirTighten(pVm,(const char *)SyBlobData(&pSlot->sGlobal),SyBlobLength(&pSlot->sGlobal),&sNew);
		SyBlobRelease(&sNew);
		if( rc != 0 ){
			return PH7_OK;
		}
	}
	if( !pSlot->bGlobalNull
	 && (pSlot->bLocalNull != pSlot->bGlobalNull || SyBlobLength(&pSlot->sLocal) != SyBlobLength(&pSlot->sGlobal)
	  || SyMemcmp(SyBlobData(&pSlot->sLocal),SyBlobData(&pSlot->sGlobal),SyBlobLength(&pSlot->sLocal)) != 0) ){
		/* php restores a changed directive by running its update handler on the
		 * configured value, so a bad configured quantity warns here, at the call
		 * (PH7_VmIniShutdownReport is the same at the end of a run) */
		IniQuantityCheck(pVm,pSlot->sName.zString,pSlot->sName.nByte,
			(const char *)SyBlobData(&pSlot->sGlobal),SyBlobLength(&pSlot->sGlobal),0);
	}
	SyBlobReset(&pSlot->sLocal);
	SyBlobAppend(&pSlot->sLocal,SyBlobData(&pSlot->sGlobal),SyBlobLength(&pSlot->sGlobal));
	pSlot->bLocalNull = pSlot->bGlobalNull;   /* an unset directive goes back to unset */
	IniLiveSet(pVm,pSlot,(const char *)SyBlobData(&pSlot->sGlobal),SyBlobLength(&pSlot->sGlobal),
		ph7_function_name(pCtx));
	return PH7_OK;
}
/*
 * php's request shutdown restores every directive a run changed by running its
 * update handler again on the configured value (zend_ini_deactivate), so a
 * quantity directive configured with a value that is no valid quantity says so
 * a SECOND time, at the very end and `in Unknown on line 0`, when the script had
 * ini_set() it. This engine restores lazily (PH7_VmIniRestoreAll, on reuse), so
 * the warning is raised here at the end of the run; nothing is changed.
 */
PH7_PRIVATE void PH7_VmIniShutdownReport(ph7_vm *pVm)
{
	VmIniSlot *aSlot;
	sxu32 i;
	if( !pVm->bIniSeeded ){
		return;
	}
	aSlot = (VmIniSlot *)SySetBasePtr(&pVm->aIniTab);
	for( i = 0 ; i < SySetUsed(&pVm->aIniTab) ; ++i ){
		VmIniSlot *pSlot = &aSlot[i];
		if( pSlot->bGlobalNull
		 || (SyBlobLength(&pSlot->sLocal) == SyBlobLength(&pSlot->sGlobal) && pSlot->bLocalNull == pSlot->bGlobalNull
		  && SyMemcmp(SyBlobData(&pSlot->sLocal),SyBlobData(&pSlot->sGlobal),SyBlobLength(&pSlot->sLocal)) == 0) ){
			continue;
		}
		pVm->bNoFrameLoc = 1;
		IniQuantityCheck(pVm,pSlot->sName.zString,pSlot->sName.nByte,
			(const char *)SyBlobData(&pSlot->sGlobal),SyBlobLength(&pSlot->sGlobal),0);
		pVm->bNoFrameLoc = 0;
		aSlot = (VmIniSlot *)SySetBasePtr(&pVm->aIniTab);   /* (a handler may grow it) */
	}
}
/*
 * Every directive back to its startup value, as php's request shutdown does
 * (zend_ini_deactivate): what ini_restore() does for one name, for each one a
 * run moved. A reused VM's next run then starts where a fresh one would.
 */
PH7_PRIVATE void PH7_VmIniRestoreAll(ph7_vm *pVm)
{
	VmIniSlot *aSlot;
	SyBlob sLive;
	sxu32 i;
	if( !pVm->bIniSeeded ){
		return;
	}
	SyBlobInit(&sLive,&pVm->sAllocator);
	aSlot = (VmIniSlot *)SySetBasePtr(&pVm->aIniTab);
	for( i = 0 ; i < SySetUsed(&pVm->aIniTab) ; ++i ){
		VmIniSlot *pSlot = &aSlot[i];
		/* A live-wired directive can move without its slot (set_include_path(),
		 * session_name()), so its knob is asked too. */
		IniLiveGet(pVm,pSlot,&sLive);
		if( pSlot->bLocalNull == pSlot->bGlobalNull
		 && SyBlobLength(&pSlot->sLocal) == SyBlobLength(&pSlot->sGlobal)
		 && SyMemcmp(SyBlobData(&pSlot->sLocal),SyBlobData(&pSlot->sGlobal),
				SyBlobLength(&pSlot->sLocal)) == 0
		 && SyBlobLength(&sLive) == SyBlobLength(&pSlot->sGlobal)
		 && SyMemcmp(SyBlobData(&sLive),SyBlobData(&pSlot->sGlobal),SyBlobLength(&sLive)) == 0 ){
			continue;
		}
		SyBlobReset(&pSlot->sLocal);
		SyBlobAppend(&pSlot->sLocal,SyBlobData(&pSlot->sGlobal),SyBlobLength(&pSlot->sGlobal));
		pSlot->bLocalNull = pSlot->bGlobalNull;
		IniLiveSet(pVm,pSlot,(const char *)SyBlobData(&pSlot->sGlobal),SyBlobLength(&pSlot->sGlobal),0);
	}
	SyBlobRelease(&sLive);
}
/*
 * The extension id php's module registry would find for this name: the key it
 * stores is the extension name FOLDED, and the lookup against it is exact.
 */
static int VmIniExtensionId(const char *zName,int nName)
{
	int iExt,n;
	for( iExt = 0 ; iExt < PH7_VmExtensionCount() ; ++iExt ){
		const char *zCanon;
		if( !PH7_VmExtensionAvailable(iExt) ){
			continue;
		}
		zCanon = PH7_VmExtensionName(iExt);
		if( (int)SyStrlen(zCanon) != nName ){
			continue;
		}
		for( n = 0 ; n < nName ; ++n ){
			if( (char)SyToLower(zCanon[n]) != zName[n] ){
				break;
			}
		}
		if( n == nName ){
			return iExt;
		}
	}
	return -1;
}
/* array|false ini_get_all(?string $extension = null, bool $details = true) */
static int vm_builtin_ini_get_all(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	VmIniSlot *aSlot;
	ph7_value *pOut,*pCur;
	const char *zExt = 0;
	int nExt = 0, bDetails = 1, iExtSel = -1;
	sxu32 n;
	SyBlob sVal;
	if( IniSeed(pVm) != SXRET_OK ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	if( nArg > 0 && !ph7_value_is_null(apArg[0]) ){
		zExt = ph7_value_to_string(apArg[0],&nExt);
	}
	if( nArg > 1 ){
		bDetails = ph7_value_to_bool(apArg[1]);
	}
	if( zExt ){
		/* php looks the name up in the MODULE REGISTRY, whose key is the extension
		 * name folded down -- so the match is case-SENSITIVE against that key:
		 * `core` and `spl` are found, `Core` and `SPL` are not, and every other
		 * name is a warning and false. An extension that owns no directive is
		 * still found and answers the EMPTY array; a `phl.stub_extensions` name
		 * is no module and is not found. This engine used to accept five names
		 * spelled its own way and refuse the rest. */
		iExtSel = VmIniExtensionId(zExt,nExt);
		if( iExtSel < 0 ){
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
				"Extension \"%.*s\" cannot be found",nExt,zExt);
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
	}
	pOut = ph7_context_new_array(pCtx);
	pCur = ph7_context_new_scalar(pCtx);
	if( pOut == 0 || pCur == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	SyBlobInit(&sVal,&pVm->sAllocator);
	aSlot = (VmIniSlot *)SySetBasePtr(&pVm->aIniTab);
	/* The table is stored sorted, so this walk is already php's ksort order. */
	for( n = 0 ; n < SySetUsed(&pVm->aIniTab) ; n++ ){
		VmIniSlot *pSlot = &aSlot[n];
		char zKey[128];
		/* A directive belongs where the extension partition puts it rather than
		 * where its NAME points -- php's `standard` owns `session.trans_sid_tags`
		 * and its `Core` owns none of the `session.*` ones. `core` is php's own
		 * exception and answers EVERY directive whatever module registered it. */
		if( iExtSel >= 0 && iExtSel != PH7_EXT_CORE
		 && PH7_VmExtOfIni(pSlot->sName.zString,(int)pSlot->sName.nByte) != iExtSel ){
			continue;
		}
		if( pSlot->sName.nByte >= sizeof(zKey) ){
			continue;
		}
		SyMemcpy(pSlot->sName.zString,zKey,pSlot->sName.nByte);
		zKey[pSlot->sName.nByte] = 0;
		IniLiveGet(pVm,pSlot,&sVal);
		if( bDetails ){
			ph7_value *pRow = ph7_context_new_array(pCtx);
			if( pRow == 0 ){
				break;
			}
			{
				const char *zG = 0;
				sxu32 nG = 0;
				if( IniGlobalValue(pSlot,&zG,&nG) ){
					ph7_value_string(pCur,zG,(int)nG);
				}else{
					ph7_value_null(pCur);
				}
			}
			ph7_array_add_strkey_elem(pRow,"global_value",pCur);
			ph7_value_reset_string_cursor(pCur);
			if( pSlot->bLocalNull ){
				ph7_value_null(pCur);
			}else{
				ph7_value_string(pCur,(const char *)SyBlobData(&sVal),(int)SyBlobLength(&sVal));
			}
			ph7_array_add_strkey_elem(pRow,"local_value",pCur);
			ph7_value_reset_string_cursor(pCur);
			ph7_value_int(pCur,pSlot->iAccess);
			ph7_array_add_strkey_elem(pRow,"access",pCur);
			ph7_value_reset_string_cursor(pCur);
			ph7_array_add_strkey_elem(pOut,zKey,pRow);
		}else{
			ph7_value_reset_string_cursor(pCur);
			if( pSlot->bLocalNull ){
				ph7_value_null(pCur);
			}else{
				ph7_value_string(pCur,(const char *)SyBlobData(&sVal),(int)SyBlobLength(&sVal));
			}
			ph7_array_add_strkey_elem(pOut,zKey,pCur);
			ph7_value_reset_string_cursor(pCur);
		}
	}
	SyBlobRelease(&sVal);
	ph7_result_value(pCtx,pOut);
	return PH7_OK;
}
/* string|false get_cfg_var(string $option) — php answers the GLOBAL value */
static int vm_builtin_get_cfg_var(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	VmIniSlot *pSlot;
	const char *zName;
	int nName = 0;
	if( nArg < 1 || IniSeed(pVm) != SXRET_OK ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	zName = ph7_value_to_string(apArg[0],&nName);
	/* php reads the CONFIGURATION -- what the php.ini file and the `-d` options
	 * said, as they said it, the last one for a name winning -- and never the
	 * live directive: a directive nothing configured is false (its default is
	 * not configuration), a name no directive has is still answered, and a
	 * value php refused at startup reads as written. */
	{
		VmIniEntry *aCli = (VmIniEntry *)SySetBasePtr(&pVm->aIniCli);
		sxu32 i = SySetUsed(&pVm->aIniCli);
		while( i > 0 ){
			i--;
			if( aCli[i].sName.nByte == (sxu32)nName && SyMemcmp(aCli[i].sName.zString,zName,(sxu32)nName) == 0 ){
				ph7_result_string(pCtx,aCli[i].sValue.zString,(int)aCli[i].sValue.nByte);
				return PH7_OK;
			}
		}
	}
	(void)pSlot;
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}
/*
 * The effective value of a directive a C builtin needs to obey, as an integer.
 * parse_str() reads max_input_vars and max_input_nesting_level through this;
 * without it a builtin would have to duplicate php's default and could never
 * see an `ini_set()`/`-d` override. Answers iDefault when the directive is
 * absent or unparsable.
 */
PH7_PRIVATE sxi64 PH7_VmIniGetInt(ph7_vm *pVm,const char *zName,sxi64 iDefault)
{
	VmIniSlot *pSlot;
	SyBlob sVal;
	sxi64 iVal = iDefault;
	IniSeed(pVm);
	pSlot = IniFind(pVm,zName,(sxu32)SyStrlen(zName));
	if( pSlot == 0 ){
		return iDefault;
	}
	SyBlobInit(&sVal,&pVm->sAllocator);
	IniLiveGet(pVm,pSlot,&sVal);
	if( SyBlobLength(&sVal) > 0 ){
		SyStrToInt64((const char *)SyBlobData(&sVal),SyBlobLength(&sVal),(void *)&iVal,0);
	}
	SyBlobRelease(&sVal);
	return iVal;
}
/* The same, as a borrowed STRING (arg_separator.input). The bytes live in the
 * caller's blob, which it owns. */
/*
 * One directive as the export format needs it: php's access bitmask, the value
 * a script reads now, and the DEFAULT behind it. `pOut`/`pDef` are the
 * caller's blobs. Answers 0 when the build has no such directive.
 */
PH7_PRIVATE int PH7_VmIniDescribe(ph7_vm *pVm,const char *zName,sxu32 nName,
	sxi32 *piAccess,SyBlob *pOut,SyBlob *pDef)
{
	VmIniSlot *pSlot;
	IniSeed(&(*pVm));
	pSlot = IniFind(&(*pVm),zName,nName);
	if( pSlot == 0 ){
		return 0;
	}
	*piAccess = pSlot->iAccess;
	IniLiveGet(&(*pVm),pSlot,pOut);
	SyBlobReset(pDef);
	SyBlobAppend(pDef,SyBlobData(&pSlot->sGlobal),SyBlobLength(&pSlot->sGlobal));
	return 1;
}
PH7_PRIVATE void PH7_VmIniGetStr(ph7_vm *pVm,const char *zName,SyBlob *pOut)
{
	VmIniSlot *pSlot;
	IniSeed(pVm);
	SyBlobReset(pOut);
	pSlot = IniFind(pVm,zName,(sxu32)SyStrlen(zName));
	if( pSlot ){
		IniLiveGet(pVm,pSlot,pOut);
	}
}
/*
 * Does this directive currently hold php's UNSET value? Only the surfaces that
 * show a RAW value ask -- ini_get() answers the empty string for one either
 * way, which is why the question has to be put separately.
 */
/*
 * fiber.stack_size as php's EG(fiber_stack_size) holds it: -1 while the directive
 * has never been written (the engine's own stack), else the quantity it reads as.
 */
PH7_PRIVATE sxi64 PH7_VmIniFiberStackSize(ph7_vm *pVm)
{
	SyBlob sVal,sIgnore;
	sxi64 iSize;
	if( PH7_VmIniIsUnset(pVm,"fiber.stack_size") ){
		return -1;
	}
	SyBlobInit(&sVal,&pVm->sAllocator);
	SyBlobInit(&sIgnore,&pVm->sAllocator);
	PH7_VmIniGetStr(pVm,"fiber.stack_size",&sVal);
	iSize = IqParse((const char *)SyBlobData(&sVal),SyBlobLength(&sVal),&sIgnore);
	SyBlobRelease(&sIgnore);
	SyBlobRelease(&sVal);
	return iSize;
}
/*
 * error_log_mode as php's logger reads it (OnUpdateLong, a quantity: `0600` and
 * `0o600` are octal, `384` decimal), used only when it is 1..0777 and 0644
 * otherwise. One that is no valid quantity answers the default here: php's own
 * warning about it is LOGGED as the value is read, so the file it creates for
 * that warning is made 0644 before the bad value exists.
 */
PH7_PRIVATE int PH7_VmIniErrorLogMode(ph7_vm *pVm)
{
	SyBlob sVal,sErr;
	sxi64 iMode;
	SyBlobInit(&sVal,&pVm->sAllocator);
	SyBlobInit(&sErr,&pVm->sAllocator);
	PH7_VmIniGetStr(pVm,"error_log_mode",&sVal);
	iMode = IqParse((const char *)SyBlobData(&sVal),SyBlobLength(&sVal),&sErr);
	if( SyBlobLength(&sErr) > 0 || iMode <= 0 || iMode > 0777 ){
		iMode = 0644;
	}
	SyBlobRelease(&sErr);
	SyBlobRelease(&sVal);
	return (int)iMode;
}
PH7_PRIVATE int PH7_VmIniIsUnset(ph7_vm *pVm,const char *zName)
{
	VmIniSlot *pSlot;
	IniSeed(pVm);
	pSlot = IniFind(pVm,zName,(sxu32)SyStrlen(zName));
	return pSlot != 0 && pSlot->bLocalNull;
}
/*
 * Read a BOOLEAN directive the way zend_ini does — "on"/"yes"/"true" as well as
 * a non-zero number. Reading one through the integer parser answers 0 for
 * `On`, which is the spelling php.ini-production ships, so a directive written
 * that way reads as OFF.
 */
PH7_PRIVATE int PH7_VmIniGetBool(ph7_vm *pVm,const char *zName,int bDefault)
{
	VmIniSlot *pSlot;
	SyBlob sVal;
	int bRes;
	IniSeed(pVm);
	pSlot = IniFind(pVm,zName,(sxu32)SyStrlen(zName));
	if( pSlot == 0 ){
		return bDefault;
	}
	SyBlobInit(&sVal,&pVm->sAllocator);
	IniLiveGet(pVm,pSlot,&sVal);
	bRes = IniTruthy((const char *)SyBlobData(&sVal),SyBlobLength(&sVal));
	SyBlobRelease(&sVal);
	return bRes;
}
/*
 * int ini_parse_quantity(string $shorthand)   -- php 8.2
 *  A port of zend_ini_parse_quantity() in its SIGNED form: optional whitespace and
 *  sign, a 0x/0o/0b prefix or C's own base detection (a leading 0 is octal), the
 *  digits strtoull() takes, optional whitespace, one k/m/g multiplier. Every
 *  irregular shape still answers a number, with php's warning saying which -- the
 *  bare message, no function name in front of it, the shorthand escaped the way
 *  smart_str_append_escaped() escapes it.
 */
static int IqIsSpace(char c)
{
	return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f';
}
static void IqEscape(SyBlob *pOut,const char *z,sxu32 n)
{
	static const char zHex[] = "0123456789ABCDEF";
	sxu32 i;
	for( i = 0 ; i < n ; ++i ){
		unsigned char c = (unsigned char)z[i];
		if( c < 32 || c == '\\' || c > 126 ){
			char zEsc[4];
			sxu32 nEsc = 2;
			zEsc[0] = '\\';
			switch( c ){
			case '\n': zEsc[1] = 'n'; break;
			case '\r': zEsc[1] = 'r'; break;
			case '\t': zEsc[1] = 't'; break;
			case '\f': zEsc[1] = 'f'; break;
			case '\v': zEsc[1] = 'v'; break;
			case '\\': zEsc[1] = '\\'; break;
			case 27:   zEsc[1] = 'e'; break;
			default:
				zEsc[1] = 'x'; zEsc[2] = zHex[c >> 4]; zEsc[3] = zHex[c & 0xf]; nEsc = 4;
				break;
			}
			SyBlobAppend(pOut,zEsc,nEsc);
		}else{
			SyBlobAppend(pOut,(const char *)&z[i],1);
		}
	}
}
/* zend_ini_consume_quantity_prefix(): where strtoull() would START reading digits
 * on its own -- past whitespace, a sign and a base prefix it accepts. */
static const char * IqConsumePrefix(const char *z,const char *zEnd,int iBase)
{
	while( z < zEnd && IqIsSpace(*z) ){ ++z; }
	if( z < zEnd && (z[0] == '+' || z[0] == '-') ){ ++z; }
	if( z < zEnd && z[0] == '0' && !(z + 1 < zEnd && SyisDigit((unsigned char)z[1])) ){
		if( z + 1 == zEnd ){
			return z;
		}
		switch( z[1] ){
		case 'x': case 'X': case 'o': case 'O':
			z += 2;
			break;
		case 'b': case 'B':
			if( iBase != 16 ){ z += 2; }
			break;
		}
	}
	return z;
}
static sxi64 IqParse(const char *zStr,sxu32 nStr,SyBlob *pErr)
{
	const char *zEnd = &zStr[nStr];
	const char *zDig = zStr;
	const char *zDigEnd;
	char *zParsed = 0;
	int bNeg = 0,bOverflow = 0,iBase = 0;
	sxu64 uRet,uFactor;
	char zBuf[512];
	char *zCopy;
	while( zDig < zEnd && IqIsSpace(*zDig) ){ ++zDig; }
	while( zDig < zEnd && IqIsSpace(zEnd[-1]) ){ --zEnd; }
	if( zDig == zEnd ){
		return 0;
	}
	if( zDig[0] == '+' ){
		++zDig;
	}else if( zDig[0] == '-' ){
		bNeg = 1;
		++zDig;
	}
	if( zDig >= zEnd || !SyisDigit((unsigned char)zDig[0]) ){
		SyBlobAppend(pErr,"Invalid quantity \"",sizeof("Invalid quantity \"")-1);
		IqEscape(pErr,zStr,nStr);
		SyBlobAppend(pErr,"\": no valid leading digits, interpreting as \"0\" for backwards compatibility",
			sizeof("\": no valid leading digits, interpreting as \"0\" for backwards compatibility")-1);
		return 0;
	}
	if( zDig[0] == '0' && !(zDig + 1 < zEnd && SyisDigit((unsigned char)zDig[1])) ){
		if( zDig + 1 == zEnd ){
			return 0;
		}
		switch( zDig[1] ){
		case 'g': case 'G': case 'm': case 'M': case 'k': case 'K':
			goto evaluation;
		case 'x': case 'X': iBase = 16; break;
		case 'o': case 'O': iBase = 8; break;
		case 'b': case 'B': iBase = 2; break;
		default:
			SyBlobFormat(pErr,"Invalid prefix \"0%c\", interpreting as \"0\" for backwards compatibility",zDig[1]);
			return 0;
		}
		zDig += 2;
		if( zDig == zEnd || zDig != IqConsumePrefix(zDig,zEnd,iBase) ){
			SyBlobAppend(pErr,"Invalid quantity \"",sizeof("Invalid quantity \"")-1);
			IqEscape(pErr,zStr,nStr);
			SyBlobAppend(pErr,"\": no digits after base prefix, interpreting as \"0\" for backwards compatibility",
				sizeof("\": no digits after base prefix, interpreting as \"0\" for backwards compatibility")-1);
			return 0;
		}
	}
evaluation:
	/* strtoull() wants a C string and php hands it the zend_string's bytes, which
	 * end in a NUL: copy up to the (untrimmed) end the same way. */
	{
		sxu32 nCopy = (sxu32)(&zStr[nStr] - zDig);
		zCopy = nCopy < sizeof(zBuf) ? zBuf : (char *)malloc(nCopy + 1);
		if( zCopy == 0 ){
			return 0;
		}
		memcpy(zCopy,zDig,nCopy);
		zCopy[nCopy] = 0;
	}
	errno = 0;
	uRet = (sxu64)strtoull(zCopy,&zParsed,iBase);
	zDigEnd = zDig + (zParsed - zCopy);
	if( zCopy != zBuf ){
		free(zCopy);
	}
	if( errno == ERANGE ){
		bOverflow = 1;
	}else if( bNeg && uRet == (sxu64)SXI64_HIGH + 1 ){
		uRet = (sxu64)0 - uRet;
	}else if( (sxi64)uRet < 0 ){
		bOverflow = 1;
	}else if( bNeg ){
		uRet = (sxu64)0 - uRet;
	}
	if( zDigEnd == zDig ){
		SyBlobAppend(pErr,"Invalid quantity \"",sizeof("Invalid quantity \"")-1);
		IqEscape(pErr,zStr,nStr);
		SyBlobAppend(pErr,"\": no valid leading digits, interpreting as \"0\" for backwards compatibility",
			sizeof("\": no valid leading digits, interpreting as \"0\" for backwards compatibility")-1);
		return 0;
	}
	while( zDigEnd < zEnd && IqIsSpace(*zDigEnd) ){ ++zDigEnd; }
	if( zDigEnd == zEnd ){
		goto end;
	}
	switch( zEnd[-1] ){
	case 'g': case 'G': uFactor = (sxu64)1 << 30; break;
	case 'm': case 'M': uFactor = (sxu64)1 << 20; break;
	case 'k': case 'K': uFactor = (sxu64)1 << 10; break;
	default:
		SyBlobAppend(pErr,"Invalid quantity \"",sizeof("Invalid quantity \"")-1);
		IqEscape(pErr,zStr,nStr);
		SyBlobAppend(pErr,"\": unknown multiplier \"",sizeof("\": unknown multiplier \"")-1);
		IqEscape(pErr,&zEnd[-1],1);
		SyBlobAppend(pErr,"\", interpreting as \"",sizeof("\", interpreting as \"")-1);
		IqEscape(pErr,zStr,(sxu32)(zDigEnd - zStr));
		SyBlobAppend(pErr,"\" for backwards compatibility",sizeof("\" for backwards compatibility")-1);
		return (sxi64)uRet;
	}
	if( !bOverflow ){
		sxi64 iRet = (sxi64)uRet;
		if( iRet > 0 ){
			bOverflow = iRet > SXI64_HIGH / (sxi64)uFactor;
		}else{
			bOverflow = iRet < (-SXI64_HIGH - 1) / (sxi64)uFactor;
		}
	}
	uRet *= uFactor;
	if( zDigEnd != zEnd - 1 ){
		SyBlobAppend(pErr,"Invalid quantity \"",sizeof("Invalid quantity \"")-1);
		IqEscape(pErr,zStr,nStr);
		SyBlobAppend(pErr,"\", interpreting as \"",sizeof("\", interpreting as \"")-1);
		IqEscape(pErr,zStr,(sxu32)(zDigEnd - zStr));
		IqEscape(pErr,&zEnd[-1],1);
		SyBlobAppend(pErr,"\" for backwards compatibility",sizeof("\" for backwards compatibility")-1);
		return (sxi64)uRet;
	}
end:
	if( bOverflow ){
		SyBlobAppend(pErr,"Invalid quantity \"",sizeof("Invalid quantity \"")-1);
		IqEscape(pErr,zStr,nStr);
		SyBlobAppend(pErr,"\": value is out of range, using overflow result for backwards compatibility",
			sizeof("\": value is out of range, using overflow result for backwards compatibility")-1);
	}
	return (sxi64)uRet;
}
static int vm_builtin_ini_parse_quantity(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zStr;
	int nStr = 0;
	SyBlob sErr;
	sxi64 iRet;
	if( nArg < 1 ){
		ph7_result_int(pCtx,0);
		return PH7_OK;
	}
	zStr = ph7_value_to_string(apArg[0],&nStr);
	SyBlobInit(&sErr,&pCtx->pVm->sAllocator);
	iRet = IqParse(zStr,(sxu32)nStr,&sErr);
	ph7_result_int64(pCtx,iRet);
	if( SyBlobLength(&sErr) > 0 ){
		/* php's zend_error(E_WARNING, "%s", errstr): no function name. */
		SyBlobNullAppend(&sErr);
		PH7_VmThrowError(pCtx->pVm,0,PH7_CTX_WARNING,(const char *)SyBlobData(&sErr));
	}
	SyBlobRelease(&sErr);
	return PH7_OK;
}
/*
 * request_parse_body(?array $options = null): array
 *
 * php 8.4's door onto the SAPI's body parser, with php's own screening of
 * $options first (http.c's cache_request_parse_body_options): an integer or
 * empty key and a key that is none of the five upload directives are
 * ValueErrors, a string value is read as an ini quantity -- warning as
 * ini_parse_quantity() does -- an integer is taken, anything else is a
 * ValueError naming its type. Then the request's content type: the CLI has
 * none (the CONTENT_TYPE environment variable is not the request's), so the
 * answer is php's RequestParseBodyException; a -S request's urlencoded body
 * is parsed as php's POST handler reads it (a multipart one's fields and
 * files are not parsed here: its body is consumed and both arrays are empty).
 */
static int vm_builtin_request_parse_body(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	static const char * const azOpt[] = {
		"max_file_uploads", "max_input_vars", "max_multipart_body_parts",
		"post_max_size", "upload_max_filesize"
	};
	ph7_vm *pVm = pCtx->pVm;
	sxi64 aOpt[SX_ARRAYSIZE(azOpt)];
	int abOpt[SX_ARRAYSIZE(azOpt)] = { 0, 0, 0, 0, 0 };
	if( nArg > 0 && ph7_value_is_array(apArg[0]) ){
		ph7_hashmap *pMap = (ph7_hashmap *)apArg[0]->x.pOther;
		ph7_hashmap_node *pEntry = PH7_HashmapFirst(pMap);
		sxu32 n;
		for( n = 0 ; n < pMap->nEntry ; n++, pEntry = pEntry->pPrev ){
			ph7_value *pVal = HashmapExtractNodeValue(pEntry);
			const char *zKey;
			sxu32 nKey,k;
			int bKnown = 0;
			if( pEntry->iType != HASHMAP_BLOB_NODE ){
				return PH7_VmThrowException(pCtx,"ValueError","Invalid integer key in $options argument");
			}
			zKey = (const char *)SyBlobData(&pEntry->xKey.sKey);
			nKey = SyBlobLength(&pEntry->xKey.sKey);
			if( nKey == 0 ){
				return PH7_VmThrowException(pCtx,"ValueError","Invalid empty string key in $options argument");
			}
			for( k = 0 ; k < SX_ARRAYSIZE(azOpt) ; k++ ){
				if( SyStrlen(azOpt[k]) == nKey && SyStrnicmp(zKey,azOpt[k],nKey) == 0 ){
					bKnown = 1;
					break;
				}
			}
			if( !bKnown ){
				return PH7_VmThrowException(pCtx,"ValueError","Invalid key \"%.*s\" in $options argument",
					(int)nKey,zKey);
			}
			if( pVal == 0 ){
				continue;
			}
			if( ph7_value_is_string(pVal) ){
				int nStr = 0;
				const char *zStr = ph7_value_to_string(pVal,&nStr);
				SyBlob sErr;
				SyBlobInit(&sErr,&pCtx->pVm->sAllocator);
				aOpt[k] = IqParse(zStr,(sxu32)nStr,&sErr);
				abOpt[k] = 1;
				if( SyBlobLength(&sErr) > 0 ){
					SyBlobNullAppend(&sErr);
					PH7_VmThrowError(pCtx->pVm,0,PH7_CTX_WARNING,(const char *)SyBlobData(&sErr));
				}
				SyBlobRelease(&sErr);
			}else if( !ph7_value_is_int(pVal) ){
				char zGiven[64];
				return PH7_VmThrowException(pCtx,"ValueError","Invalid %s value in $options argument",
					VmValueGivenName(pVal,zGiven,sizeof(zGiven)));
			}else{
				aOpt[k] = ph7_value_to_int64(pVal);
				abOpt[k] = 1;
			}
		}
	}
	if( !pVm->bHttpContext || !pVm->bHttpCType ){
		/* the CLI has none (the CONTENT_TYPE environment variable is not the
		 * request's) */
		return PH7_VmThrowException(pCtx,"RequestParseBodyException","Request does not provide a content type");
	}
	{
		/* sapi_read_post_data: the type lowercased and cut at `;`, `,` or a
		 * space names the reader. The body comes from the client ONCE: a read
		 * after the first finds nothing. */
		const char *zType = (const char *)SyBlobData(&pVm->sHttpCType);
		sxu32 nType = SyBlobLength(&pVm->sHttpCType),nCut = 0;
		int bUrl,bMulti;
		ph7_value *pPost,*pFiles,*pPair;
		while( nCut < nType && zType[nCut] != ';' && zType[nCut] != ',' && zType[nCut] != ' ' ){
			nCut++;
		}
		bUrl = nCut == sizeof("application/x-www-form-urlencoded") - 1
			&& SyStrnicmp(zType,"application/x-www-form-urlencoded",nCut) == 0;
		bMulti = nCut == sizeof("multipart/form-data") - 1
			&& SyStrnicmp(zType,"multipart/form-data",nCut) == 0;
		if( bUrl ){
			/* sapi_read_standard_form_data refuses a body over post_max_size
			 * before reading it */
			sxi64 nMax;
			if( abOpt[3] ){
				nMax = aOpt[3];
			}else{
				SyBlob sMax,sErr;
				SyBlobInit(&sMax,&pVm->sAllocator);
				SyBlobInit(&sErr,&pVm->sAllocator);
				PH7_VmIniGetStr(pVm,"post_max_size",&sMax);
				nMax = IqParse((const char *)SyBlobData(&sMax),SyBlobLength(&sMax),&sErr);
				SyBlobRelease(&sMax);
				SyBlobRelease(&sErr);
			}
			if( nMax > 0 && pVm->nHttpCLen > nMax ){
				ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
					"POST Content-Length of %qd bytes exceeds the limit of %qd bytes",pVm->nHttpCLen,nMax);
			}else if( pVm->bHttpBodyTaken ){
				SyBlobReset(&pVm->sHttpBody);
			}else{
				pVm->bHttpBodyTaken = 1;
			}
		}else if( bMulti || pVm->bHttpPost ){
			/* the multipart parser reads the client itself, and a POST of any
			 * other type is swallowed whole (php_default_post_reader) */
			if( pVm->bHttpBodyTaken || bMulti ){
				SyBlobReset(&pVm->sHttpBody);
			}
			pVm->bHttpBodyTaken = 1;
		}
		if( !bUrl && !bMulti ){
			return PH7_VmThrowException(pCtx,"RequestParseBodyException","Content-Type \"%.*s\" is not supported",
				(int)nType,zType);
		}
		pPost = ph7_context_new_array(pCtx);
		pFiles = ph7_context_new_array(pCtx);
		pPair = ph7_context_new_array(pCtx);
		if( pPost == 0 || pFiles == 0 || pPair == 0 ){
			PH7_ContextMemoryError(pCtx);
			return PH7_OK;
		}
		if( bUrl && pVm->bHttpBodyTaken ){
			PH7_ParsePostBody(pCtx,(const char *)SyBlobData(&pVm->sHttpBody),(int)SyBlobLength(&pVm->sHttpBody),
				pPost,abOpt[1] ? aOpt[1] : PH7_VmIniGetInt(pVm,"max_input_vars",1000));
		}
		ph7_array_add_elem(pPair,0,pPost);
		ph7_array_add_elem(pPair,0,pFiles);
		ph7_result_value(pCtx,pPair);
	}
	return PH7_OK;
}
PH7_PRIVATE sxi32 PH7_VmInstallIni(ph7_vm *pVm)
{
	static const struct {
		const char *zName;
		ProchHostFunction xFunc;
	} aFunc[] = {
		{ "ini_get",      vm_builtin_ini_get      },
		{ "ini_set",      vm_builtin_ini_set      },
		/* php's alias for the same routine. Both of the diagnostics a write
		 * can raise name the INVOKED function, so they read the context's
		 * name rather than a literal. */
		{ "ini_alter",    vm_builtin_ini_set      },
		{ "ini_restore",  vm_builtin_ini_restore  },
		{ "ini_parse_quantity", vm_builtin_ini_parse_quantity },
		{ "request_parse_body", vm_builtin_request_parse_body },
		{ "ini_get_all",  vm_builtin_ini_get_all  },
		{ "get_cfg_var",  vm_builtin_get_cfg_var  },
	};
	sxu32 n;
	for( n = 0 ; n < SX_ARRAYSIZE(aFunc) ; n++ ){
		ph7_create_function(&(*pVm),aFunc[n].zName,aFunc[n].xFunc,0);
	}
	return SXRET_OK;
}
#else
PH7_PRIVATE sxi32 PH7_VmInstallIni(ph7_vm *pVm){ (void)pVm; return SXRET_OK; }
PH7_PRIVATE sxi64 PH7_VmIniGetInt(ph7_vm *pVm,const char *zName,sxi64 iDefault){
	(void)pVm; (void)zName; return iDefault;
}
PH7_PRIVATE int PH7_VmIniGetBool(ph7_vm *pVm,const char *zName,int bDefault){
	(void)pVm; (void)zName; return bDefault;
}
PH7_PRIVATE void PH7_VmIniShutdownReport(ph7_vm *pVm){ (void)pVm; }
PH7_PRIVATE void PH7_VmIniRestoreAll(ph7_vm *pVm){ (void)pVm; }
PH7_PRIVATE void PH7_VmIniStartupReport(ph7_vm *pVm){ (void)pVm; }
PH7_PRIVATE void PH7_VmIniRequestStartupWarning(ph7_vm *pVm,const char *zMsg){ (void)pVm; (void)zMsg; }
PH7_PRIVATE void PH7_VmDisableFunctions(ph7_vm *pVm){ (void)pVm; }
PH7_PRIVATE int PH7_VmIniErrorLogMode(ph7_vm *pVm){ (void)pVm; return 0644; }
PH7_PRIVATE void PH7_VmIniGetStr(ph7_vm *pVm,const char *zName,SyBlob *pOut){
	(void)pVm; (void)zName; SyBlobReset(pOut);
}
PH7_PRIVATE int PH7_VmIniIsUnset(ph7_vm *pVm,const char *zName){
	(void)pVm; (void)zName; return 0;
}
PH7_PRIVATE sxi64 PH7_VmIniFiberStackSize(ph7_vm *pVm){ (void)pVm; return -1; }
PH7_PRIVATE int PH7_VmIniDescribe(ph7_vm *pVm,const char *zName,sxu32 nName,
	sxi32 *piAccess,SyBlob *pOut,SyBlob *pDef){
	(void)pVm; (void)zName; (void)nName; (void)piAccess;
	SyBlobReset(pOut); SyBlobReset(pDef); return 0;
}
PH7_PRIVATE int PH7_VmIniSessionLocked(ph7_vm *pVm,const char *zName,sxu32 nName,const char *zFunc){
	(void)pVm; (void)zName; (void)nName; (void)zFunc; return 0;
}
PH7_PRIVATE int PH7_VmIniSet(ph7_vm *pVm,const char *zName,sxu32 nName,
	const char *zVal,sxu32 nVal,const char *zWho){
	(void)pVm; (void)zName; (void)nName; (void)zVal; (void)nVal; (void)zWho; return 0;
}
#endif
