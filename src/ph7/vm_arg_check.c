/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
/*
 * Section:
 *    Builtin-function argument checking: the aBuiltinArity[] min-arity
 *    overrides, the aBuiltinSig[] PHP-8.5 signature table (the single
 *    source of truth for builtin arity/types and Reflection), ZPP type
 *    enforcement for host functions and the deprecation-notice machinery.
 * Status:
 *    Stable.
 */
/*
 * PHP-8 builtin minimum-arity table (band A #5, stage 1).
 *
 * Native builtins carry no formal-parameter signature, so historically each
 * one self-validated its argument count (or, worse, silently degraded to a
 * bogus false/-1/"" return on too few arguments — a PH7-ism that diverges from
 * PHP 8, which throws a catchable ArgumentCountError). This table is the single
 * source of truth for the required minimum: at VM init VmSetBuiltinArity()
 * stamps nMinArg/bAtLeast onto the matching ph7_user_func, and the OP_CALL
 * choke point throws ArgumentCountError before the C routine ever runs.
 *
 * bAtLeast mirrors PHP's ZPP wording: "expects exactly N" when the builtin has
 * no optional/variadic parameters (min == max), "expects at least N" otherwise.
 * Every entry's min count and wording is byte-verified against php 8.5.7.
 *
 * Only functions that currently mis-behave (silent wrong return) are listed;
 * builtins that already self-throw the correct message are intentionally left
 * out so there is no double-check / message drift. The batch-1 block below is
 * the original 31-function seed; the batch-2 block that follows completes the
 * sweep across every remaining silent-degrading builtin (verified against the
 * php 8.5.7 oracle).
 */
static const struct VmBuiltinArity {
	const char *zName;   /* Builtin name (short, unqualified) */
	sxi16 nMin;          /* Minimum required arguments */
	sxu8 bAtLeast;       /* 0 -> "exactly", 1 -> "at least" */
} aBuiltinArity[] = {
	/* String family */
	{ "substr",       2, 1 }, { "substr_count",  2, 1 }, { "str_repeat",     2, 0 },
	{ "str_pad",      2, 1 }, { "strpos",        2, 1 }, { "stripos",        2, 1 },
	{ "strrpos",      2, 1 }, { "strripos",      2, 1 }, { "strstr",         2, 1 },
	{ "stristr",      2, 1 }, { "strrchr",       2, 1 }, { "str_replace",    3, 1 },
	{ "str_ireplace", 3, 1 }, { "strncmp",       3, 0 }, { "strncasecmp",    3, 0 },
	{ "substr_compare",3,1 }, { "strpbrk",       2, 0 }, { "strspn",         2, 1 },
	{ "strcspn",      2, 1 }, { "hexdec",        1, 0 }, { "octdec",         1, 0 },
	{ "bindec",       1, 0 }, { "chunk_split",   1, 1 },
	/* ext/openssl. One row, and it is php's own inconsistency rather than a
	 * shape this table usually carries: openssl_cms_verify() DECLARES
	 * `int $flags = 0` -- ReflectionFunction reports one required parameter --
	 * and then refuses a one-argument call with "expects at least 2
	 * arguments". The declaration is what Reflection answers and this row is
	 * what a caller hits. */
	{ "openssl_cms_verify",        2, 1 },
	/* Math family (atan2/intdiv already self-throw the same ArgumentCountError,
	 * so they stay off the table per the disjointness rule above). */
	{ "pow",          2, 0 }, { "fmod",          2, 0 }, { "hypot",          2, 0 },
	{ "log",          1, 1 },
	/* Array family (str_split already self-throws — kept off the table). */
	{ "in_array",     2, 1 }, { "range",         2, 1 },
	{ "implode",      1, 1 }, { "join",          1, 1 },
	/*
	 * Batch 2 (band A #5 continuation) — a systematic sweep of every remaining
	 * builtin that silently degraded on too-few arguments where php 8 throws
	 * ArgumentCountError. Each row's minimum and "exactly"/"at least" wording was
	 * extracted from php 8.5.7's own ArgumentCountError message at the argument
	 * boundary (the message text is byte-identical to the one this table drives).
	 * Functions that already self-throw the correct message are still excluded per
	 * the disjointness rule above.
	 */
	/* String family */
	{ "chop",                      1, 1 },
	{ "explode",                   2, 1 },
	{ "fprintf",                   2, 1 },
	{ "html_entity_decode",        1, 1 },
	{ "htmlentities",              1, 1 },
	{ "htmlspecialchars",          1, 1 },
	{ "htmlspecialchars_decode",   1, 1 },
	{ "lcfirst",                   1, 0 },
	{ "ltrim",                     1, 1 },
	{ "mb_check_encoding",         1, 0 },
	{ "mb_chr",                    1, 1 },
	{ "mb_convert_case",           2, 1 },
	{ "mb_convert_kana",           1, 1 },
	{ "mb_convert_encoding",       2, 1 },
	{ "mb_detect_encoding",        1, 1 },
	{ "mb_encoding_aliases",       1, 0 },
	{ "mb_ord",                    1, 1 },
	{ "mb_str_split",              1, 1 },
	{ "mb_stripos",                2, 1 },
	{ "mb_strlen",                 1, 1 },
	{ "mb_strpos",                 2, 1 },
	{ "mb_strrpos",                2, 1 },
	{ "mb_strtolower",             1, 1 },
	{ "mb_strtoupper",             1, 1 },
	{ "mb_strwidth",               1, 1 },
	{ "mb_substr",                 2, 1 },
	{ "nl2br",                     1, 1 },
	{ "printf",                    1, 1 },
	{ "quotemeta",                 1, 0 },
	{ "rtrim",                     1, 1 },
	{ "soundex",                   1, 0 },
	{ "sprintf",                   1, 1 },
	{ "str_getcsv",                1, 1 },
	{ "str_shuffle",               1, 0 },
	{ "strcasecmp",                2, 0 },
	{ "strchr",                    2, 1 },
	{ "strcmp",                    2, 0 },
	{ "strnatcasecmp",             2, 0 },
	{ "strnatcmp",                 2, 0 },
	{ "nl_langinfo",               1, 0 },
	{ "strcoll",                   2, 0 },
	{ "strip_tags",                1, 1 },
	{ "stripslashes",              1, 0 },
	{ "strlen",                    1, 0 },
	{ "strrev",                    1, 0 },
	{ "strtok",                    1, 1 },
	{ "strtolower",                1, 0 },
	{ "strtoupper",                1, 0 },
	{ "strtr",                     2, 0 },
	{ "trim",                      1, 1 },
	{ "ucfirst",                   1, 0 },
	{ "ucwords",                   1, 1 },
	{ "vfprintf",                  3, 0 },
	{ "vprintf",                   2, 0 },
	{ "vsprintf",                  2, 0 },
	{ "wordwrap",                  1, 1 },
	/* Ctype family */
	{ "ctype_alnum",               1, 0 },
	{ "ctype_alpha",               1, 0 },
	{ "ctype_cntrl",               1, 0 },
	{ "ctype_digit",               1, 0 },
	{ "ctype_graph",               1, 0 },
	{ "ctype_lower",               1, 0 },
	{ "ctype_print",               1, 0 },
	{ "ctype_punct",               1, 0 },
	{ "ctype_space",               1, 0 },
	{ "ctype_upper",               1, 0 },
	{ "ctype_xdigit",              1, 0 },
	/* Math family */
	{ "base_convert",              3, 0 },
	{ "cos",                       1, 0 },
	{ "cosh",                      1, 0 },
	{ "crc32",                     1, 0 },
	{ "decbin",                    1, 0 },
	{ "dechex",                    1, 0 },
	{ "decoct",                    1, 0 },
	{ "exp",                       1, 0 },
	{ "log10",                     1, 0 },
	{ "md5",                       1, 1 },
	{ "iconv",                     3, 0 },
	{ "iconv_strlen",              1, 1 },
	{ "iconv_substr",              2, 1 },
	{ "iconv_strpos",              2, 1 },
	{ "iconv_strrpos",             2, 1 },
	{ "iconv_mime_encode",         2, 1 },
	{ "iconv_mime_decode",         1, 1 },
	{ "iconv_mime_decode_headers", 1, 1 },
	{ "round",                     1, 1 },
	{ "sha1",                      1, 1 },
	{ "sin",                       1, 0 },
	{ "sinh",                      1, 0 },
	{ "sqrt",                      1, 0 },
	{ "tan",                       1, 0 },
	{ "tanh",                      1, 0 },
	/* Type/var family */
	{ "doubleval",                 1, 0 },
	{ "floatval",                  1, 0 },
	{ "get_resource_id",           1, 0 },
	{ "get_resource_type",         1, 0 },
	{ "gettype",                   1, 0 },
	{ "intval",                    1, 1 },
	{ "is_array",                  1, 0 },
	{ "is_bool",                   1, 0 },
	{ "is_callable",               1, 1 },
	{ "is_double",                 1, 0 },
	{ "is_float",                  1, 0 },
	{ "is_int",                    1, 0 },
	{ "is_integer",                1, 0 },
	{ "is_long",                   1, 0 },
	{ "is_null",                   1, 0 },
	{ "is_numeric",                1, 0 },
	{ "is_object",                 1, 0 },
	{ "is_resource",               1, 0 },
	{ "is_scalar",                 1, 0 },
	{ "is_string",                 1, 0 },
	{ "print_r",                   1, 1 },
	{ "strval",                    1, 0 },
	{ "var_dump",                  1, 1 },
	{ "var_export",                1, 1 },
	/* Array/iterator family */
	{ "array_filter",              1, 1 },
	{ "array_product",             1, 0 },
	{ "array_rand",                1, 1 },
	{ "compact",                   1, 1 },
	{ "current",                   1, 0 },
	{ "end",                       1, 0 },
	{ "extract",                   1, 1 },
	{ "iterator_apply",            2, 1 },
	{ "iterator_count",            1, 0 },
	{ "iterator_to_array",         1, 1 },
	{ "key",                       1, 0 },
	{ "krsort",                    1, 1 },
	{ "ksort",                     1, 1 },
	{ "next",                      1, 0 },
	{ "pos",                       1, 0 },
	{ "prev",                      1, 0 },
	{ "reset",                     1, 0 },
	{ "rsort",                     1, 1 },
	{ "shuffle",                   1, 0 },
	{ "sort",                      1, 1 },
	{ "uasort",                    2, 0 },
	{ "uksort",                    2, 0 },
	{ "usort",                     2, 0 },
	/* Class/reflection family */
	{ "class_alias",               2, 1 },
	{ "class_exists",              1, 1 },
	{ "enum_exists",               1, 1 },
	{ "get_class_methods",         1, 0 },
	{ "get_class_vars",            1, 0 },
	{ "get_object_vars",           1, 0 },
	{ "interface_exists",          1, 1 },
	{ "trait_exists",              1, 1 },
	{ "is_a",                      2, 1 },
	{ "is_subclass_of",            2, 1 },
	{ "method_exists",             2, 0 },
	{ "property_exists",           2, 0 },
	{ "spl_autoload",              1, 1 },
	{ "spl_autoload_unregister",   1, 0 },
	{ "spl_object_hash",           1, 0 },
	{ "spl_object_id",             1, 0 },
	/* Filesystem/IO family */
	{ "basename",                  1, 1 },
	{ "chdir",                     1, 0 },
	{ "chgrp",                     2, 0 },
	{ "dir",                       1, 1 },
	{ "dirname",                   1, 1 },
	{ "disk_free_space",           1, 0 },
	{ "disk_total_space",          1, 0 },
	{ "diskfreespace",             1, 0 },
	{ "fclose",                    1, 0 },
	{ "feof",                      1, 0 },
	{ "fflush",                    1, 0 },
	{ "fgetc",                     1, 0 },
	{ "fgetcsv",                   1, 1 },
	{ "file",                      1, 1 },
	{ "file_exists",               1, 0 },
	{ "fileatime",                 1, 0 },
	{ "filectime",                 1, 0 },
	{ "filemtime",                 1, 0 },
	{ "filesize",                  1, 0 },
	{ "filetype",                  1, 0 },
	{ "flock",                     2, 1 },
	{ "fpassthru",                 1, 0 },
	{ "fputcsv",                   2, 1 },
	{ "fputs",                     2, 1 },
	{ "fseek",                     2, 1 },
	{ "fstat",                     1, 0 },
	/* ext/zlib's aliases of the six above; the alias needs its own row or the
	 * ArgumentCountError names the function it is an alias OF. */
	{ "gzclose",                   1, 0 },
	{ "gzeof",                     1, 0 },
	{ "gzgetc",                    1, 0 },
	{ "gzpassthru",                1, 0 },
	{ "gzputs",                    2, 1 },
	{ "gzrewind",                  1, 0 },
	{ "gzseek",                    2, 1 },
	{ "gztell",                    1, 0 },
	{ "gzwrite",                   2, 1 },
	{ "ftell",                     1, 0 },
	{ "ftruncate",                 2, 0 },
	{ "getopt",                    1, 1 },
	{ "is_dir",                    1, 0 },
	{ "is_executable",             1, 0 },
	{ "is_file",                   1, 0 },
	{ "is_link",                   1, 0 },
	{ "is_readable",               1, 0 },
	{ "is_writable",               1, 0 },
	{ "lstat",                     1, 0 },
	{ "md5_file",                  1, 1 },
	{ "opendir",                   1, 1 },
	{ "pathinfo",                  1, 1 },
	{ "pclose",                    1, 0 },
	{ "readlink",                  1, 0 },
	{ "realpath",                  1, 0 },
	{ "stream_resolve_include_path",1, 0 },
	{ "rewind",                    1, 0 },
	{ "sha1_file",                 1, 1 },
	{ "stat",                      1, 0 },
	/* Date family */
	{ "date",                      1, 1 },
	{ "date_default_timezone_set", 1, 1 },
	{ "date_sun_info",             3, 0 },
	{ "date_sunrise",              1, 1 },
	{ "date_sunset",               1, 1 },
	{ "gmdate",                    1, 1 },
	{ "gmmktime",                  1, 1 },
	{ "idate",                     1, 1 },
	{ "mktime",                    1, 1 },
	/* Encoding/URL family */
	{ "base64_decode",             1, 1 },
	{ "base64_encode",             1, 0 },
	{ "convert_uudecode",          1, 0 },
	{ "convert_uuencode",          1, 0 },
	{ "parse_ini_file",            1, 1 },
	{ "parse_ini_string",          1, 1 },
	{ "parse_url",                 1, 1 },
	{ "rawurldecode",              1, 0 },
	{ "rawurlencode",              1, 0 },
	{ "urldecode",                 1, 0 },
	{ "urlencode",                 1, 0 },
	/* JSON/serialize family */
	{ "filter_var",                1, 1 },
	{ "json_decode",               1, 1 },
	{ "json_encode",               1, 1 },
	{ "json_validate",             1, 1 },
	{ "serialize",                 1, 0 },
	{ "unserialize",               1, 1 },
	/* PCRE family */
	{ "preg_match",                2, 1 },
	{ "preg_match_all",            2, 1 },
	{ "preg_quote",                1, 1 },
	{ "preg_replace",              3, 1 },
	{ "preg_replace_callback",     3, 1 },
	{ "preg_split",                2, 1 },
	/* XML family */
	/* Constants/misc family */
	{ "call_user_func",            1, 1 },
	{ "call_user_func_array",      2, 0 },
	{ "constant",                  1, 0 },
	{ "define",                    2, 1 },
	{ "defined",                   1, 0 },
	{ "error_log",                 1, 1 },
	{ "fnmatch",                   2, 1 },
	{ "forward_static_call",       1, 1 },
	{ "forward_static_call_array", 2, 0 },
	{ "func_get_arg",              1, 0 },
	{ "function_exists",           1, 0 },
	{ "header",                    1, 1 },
	{ "password_get_info",         1, 0 },
	{ "putenv",                    1, 0 },
	{ "register_shutdown_function", 1, 1 },
	{ "register_tick_function",    1, 1 },
	{ "unregister_tick_function",  1, 0 },
	{ "set_error_handler",         1, 1 },
	{ "set_exception_handler",     1, 0 },
	{ "setcookie",                 1, 1 },
	{ "setrawcookie",              1, 1 },
	{ "trigger_error",             1, 1 },
	{ "user_error",                1, 1 },
	/*
	 * Overrides for signatures that under-report their own minimum: the callback
	 * of these three hides inside the variadic tail ("array $array, ...$rest"),
	 * so the derivation reads 1 where php requires 2.
	 */
	{ "array_udiff",               2, 1 },
	{ "array_uintersect",          2, 1 },
	{ "array_diff_uassoc",         2, 1 },
	{ "array_diff_ukey",           2, 1 },
	{ "array_intersect_ukey",      2, 1 },
	{ "array_intersect_uassoc",    2, 1 },
	{ "array_udiff_assoc",         2, 1 },
	{ "array_uintersect_assoc",    2, 1 },
	{ "array_udiff_uassoc",        3, 1 },
	{ "array_uintersect_uassoc",   3, 1 },
};
/*
 * Stamp the minimum-arity metadata from aBuiltinArity[] onto the already
 * registered host functions. Called once at VM init after every builtin family
 * has been installed into hHostFunction. A name absent from the hash (e.g. a
 * build without a given extension) is simply skipped.
 */
PH7_PRIVATE void VmSetBuiltinArity(ph7_vm *pVm)
{
	sxu32 n;
	for( n = 0 ; n < SX_ARRAYSIZE(aBuiltinArity) ; ++n ){
		const struct VmBuiltinArity *p = &aBuiltinArity[n];
		SyHashEntry *pEntry = SyHashGet(&pVm->hHostFunction,
			(const void *)p->zName,SyStrlen(p->zName));
		if( pEntry ){
			ph7_user_func *pFunc = (ph7_user_func *)pEntry->pUserData;
			pFunc->nMinArg  = p->nMin;
			pFunc->bAtLeast = p->bAtLeast;
		}
	}
}
/*
 * PHP 8.5 parameter signatures for the C builtins, generated offline from
 * a real PHP 8.5 ReflectionFunction dump over PHL's registered function
 * list (see the plan's Reflection section). "= ?" marks an optional
 * parameter whose default is not representable as a short literal.
 * Reflection parses these strings on demand; unlisted builtins degrade to
 * the min-arity data.
 */
static const struct VmBuiltinSig {
	const char *zName;
	const char *zSig;
	const char *zRet;
} aBuiltinSig[] = {
	/* The subsystems converted from embedded PHP into C (INI, libxml, sessions).
	 * A prelude function declared its parameters in PHP and Reflection read them
	 * from there; a C builtin has no declaration but this table, so without a row
	 * here the same function reports NO parameters -- and loses its arity bounds
	 * with them. */
	/* ext/curl. Signatures dumped from php 8.5's own ReflectionFunction, which
	 * is also where the parameter NAMES come from: a named argument spells the
	 * php one, so an invented name breaks valid php. */
	{ "curl_close", "CurlHandle $handle", "void" },
	{ "curl_copy_handle", "CurlHandle $handle", "CurlHandle|false" },
	{ "curl_errno", "CurlHandle $handle", "int" },
	{ "curl_error", "CurlHandle $handle", "string" },
	{ "curl_escape", "CurlHandle $handle, string $string", "string|false" },
	{ "curl_exec", "CurlHandle $handle", "string|bool" },
	{ "curl_file_create", "string $filename, ?string $mime_type = null, ?string $posted_filename = null", "CURLFile" },
	{ "curl_getinfo", "CurlHandle $handle, ?int $option = null", "mixed" },
	{ "curl_init", "?string $url = null", "CurlHandle|false" },
	{ "curl_multi_add_handle", "CurlMultiHandle $multi_handle, CurlHandle $handle", "int" },
	{ "curl_multi_close", "CurlMultiHandle $multi_handle", "void" },
	{ "curl_multi_errno", "CurlMultiHandle $multi_handle", "int" },
	{ "curl_multi_exec", "CurlMultiHandle $multi_handle, &$still_running", "int" },
	{ "curl_multi_get_handles", "CurlMultiHandle $multi_handle", "array" },
	{ "curl_multi_getcontent", "CurlHandle $handle", "?string" },
	{ "curl_multi_info_read", "CurlMultiHandle $multi_handle, &$queued_messages = NULL", "array|false" },
	{ "curl_multi_init", "", "CurlMultiHandle" },
	{ "curl_multi_remove_handle", "CurlMultiHandle $multi_handle, CurlHandle $handle", "int" },
	{ "curl_multi_select", "CurlMultiHandle $multi_handle, float $timeout = 1.0", "int" },
	{ "curl_multi_setopt", "CurlMultiHandle $multi_handle, int $option, mixed $value", "bool" },
	{ "curl_multi_strerror", "int $error_code", "?string" },
	{ "curl_pause", "CurlHandle $handle, int $flags", "int" },
	{ "curl_reset", "CurlHandle $handle", "void" },
	{ "curl_setopt", "CurlHandle $handle, int $option, mixed $value", "bool" },
	{ "curl_setopt_array", "CurlHandle $handle, array $options", "bool" },
	{ "curl_unescape", "CurlHandle $handle, string $string", "string|false" },
	{ "curl_upkeep", "CurlHandle $handle", "bool" },
	{ "curl_share_close", "CurlShareHandle $share_handle", "void" },
	{ "curl_share_errno", "CurlShareHandle $share_handle", "int" },
	{ "curl_share_init", "", "CurlShareHandle" },
	{ "curl_share_init_persistent", "array $share_options", "CurlSharePersistentHandle" },
	{ "curl_share_setopt", "CurlShareHandle $share_handle, int $option, mixed $value", "bool" },
	{ "curl_share_strerror", "int $error_code", "?string" },
	{ "curl_strerror", "int $error_code", "?string" },
	{ "curl_version", "", "array|false" },
	/* ext/openssl. Signatures dumped from php 8.5's own ReflectionFunction --
	 * the parameter NAMES included, since a named argument spells the php one.
	 * The five untyped `$key` / `$certificate` parameters are untyped in php
	 * too: each takes a handle object, a PEM string, a `file://` path or an
	 * array pair, so php declares no type and screens by hand. */
	{ "openssl_x509_export_to_file", "OpenSSLCertificate|string $certificate, string $output_filename, bool $no_text = true", "bool" },
	{ "openssl_x509_export", "OpenSSLCertificate|string $certificate, &$output, bool $no_text = true", "bool" },
	{ "openssl_x509_fingerprint", "OpenSSLCertificate|string $certificate, string $digest_algo = 'sha1', bool $binary = false", "string|false" },
	{ "openssl_x509_check_private_key", "OpenSSLCertificate|string $certificate, $private_key", "bool" },
	{ "openssl_x509_verify", "OpenSSLCertificate|string $certificate, $public_key", "int" },
	{ "openssl_x509_parse", "OpenSSLCertificate|string $certificate, bool $short_names = true", "array|false" },
	{ "openssl_x509_checkpurpose", "OpenSSLCertificate|string $certificate, int $purpose, array $ca_info = [], ?string $untrusted_certificates_file = NULL", "int|bool" },
	{ "openssl_x509_read", "OpenSSLCertificate|string $certificate", "OpenSSLCertificate|false" },
	{ "openssl_pkcs12_export_to_file", "OpenSSLCertificate|string $certificate, string $output_filename, $private_key, string $passphrase, array $options = []", "bool" },
	{ "openssl_pkcs12_export", "OpenSSLCertificate|string $certificate, &$output, $private_key, string $passphrase, array $options = []", "bool" },
	{ "openssl_pkcs12_read", "string $pkcs12, &$certificates, string $passphrase", "bool" },
	{ "openssl_csr_export_to_file", "OpenSSLCertificateSigningRequest|string $csr, string $output_filename, bool $no_text = true", "bool" },
	{ "openssl_csr_export", "OpenSSLCertificateSigningRequest|string $csr, &$output, bool $no_text = true", "bool" },
	{ "openssl_csr_sign", "OpenSSLCertificateSigningRequest|string $csr, OpenSSLCertificate|string|null $ca_certificate, $private_key, int $days, ?array $options = NULL, int $serial = 0, ?string $serial_hex = NULL", "OpenSSLCertificate|false" },
	{ "openssl_csr_new", "array $distinguished_names, &$private_key, ?array $options = NULL, ?array $extra_attributes = NULL", "OpenSSLCertificateSigningRequest|bool" },
	{ "openssl_csr_get_subject", "OpenSSLCertificateSigningRequest|string $csr, bool $short_names = true", "array|false" },
	{ "openssl_csr_get_public_key", "OpenSSLCertificateSigningRequest|string $csr, bool $short_names = true", "OpenSSLAsymmetricKey|false" },
	{ "openssl_pkcs7_verify", "string $input_filename, int $flags, ?string $signers_certificates_filename = NULL, array $ca_info = [], ?string $untrusted_certificates_filename = NULL, ?string $content = NULL, ?string $output_filename = NULL", "int|bool" },
	{ "openssl_pkcs7_encrypt", "string $input_filename, string $output_filename, $certificate, ?array $headers, int $flags = 0, int $cipher_algo = OPENSSL_CIPHER_AES_128_CBC", "bool" },
	{ "openssl_pkcs7_sign", "string $input_filename, string $output_filename, OpenSSLCertificate|string $certificate, $private_key, ?array $headers, int $flags = PKCS7_DETACHED, ?string $untrusted_certificates_filename = NULL", "bool" },
	{ "openssl_pkcs7_decrypt", "string $input_filename, string $output_filename, $certificate, $private_key = NULL", "bool" },
	{ "openssl_pkcs7_read", "string $data, &$certificates", "bool" },
	{ "openssl_cms_verify", "string $input_filename, int $flags = 0, ?string $certificates = NULL, array $ca_info = [], ?string $untrusted_certificates_filename = NULL, ?string $content = NULL, ?string $pk7 = NULL, ?string $sigfile = NULL, int $encoding = OPENSSL_ENCODING_SMIME", "bool" },
	{ "openssl_cms_encrypt", "string $input_filename, string $output_filename, $certificate, ?array $headers, int $flags = 0, int $encoding = OPENSSL_ENCODING_SMIME, string|int $cipher_algo = OPENSSL_CIPHER_AES_128_CBC", "bool" },
	{ "openssl_cms_sign", "string $input_filename, string $output_filename, OpenSSLCertificate|string $certificate, $private_key, ?array $headers, int $flags = 0, int $encoding = OPENSSL_ENCODING_SMIME, ?string $untrusted_certificates_filename = NULL", "bool" },
	{ "openssl_cms_decrypt", "string $input_filename, string $output_filename, $certificate, $private_key = NULL, int $encoding = OPENSSL_ENCODING_SMIME", "bool" },
	{ "openssl_cms_read", "string $input_filename, &$certificates", "bool" },
	{ "openssl_pbkdf2", "string $password, string $salt, int $key_length, int $iterations, string $digest_algo = 'sha1'", "string|false" },
	{ "openssl_error_string", "", "string|false" },
	{ "openssl_get_md_methods", "bool $aliases = false", "array" },
	{ "openssl_get_cipher_methods", "bool $aliases = false", "array" },
	{ "openssl_get_curve_names", "", "array|false" },
	{ "openssl_digest", "string $data, string $digest_algo, bool $binary = false", "string|false" },
	{ "openssl_encrypt", "string $data, string $cipher_algo, string $passphrase, int $options = 0, string $iv = '', &$tag = NULL, string $aad = '', int $tag_length = 16", "string|false" },
	{ "openssl_decrypt", "string $data, string $cipher_algo, string $passphrase, int $options = 0, string $iv = '', ?string $tag = NULL, string $aad = ''", "string|false" },
	{ "openssl_cipher_iv_length", "string $cipher_algo", "int|false" },
	{ "openssl_cipher_key_length", "string $cipher_algo", "int|false" },
	{ "openssl_random_pseudo_bytes", "int $length, &$strong_result = NULL", "string" },
	{ "openssl_get_cert_locations", "", "array" },
	{ "openssl_pkey_new", "?array $options = NULL", "OpenSSLAsymmetricKey|false" },
	{ "openssl_pkey_export_to_file", "$key, string $output_filename, ?string $passphrase = NULL, ?array $options = NULL", "bool" },
	{ "openssl_pkey_export", "$key, &$output, ?string $passphrase = NULL, ?array $options = NULL", "bool" },
	{ "openssl_pkey_get_public", "$public_key", "OpenSSLAsymmetricKey|false" },
	{ "openssl_get_publickey", "$public_key", "OpenSSLAsymmetricKey|false" },
	{ "openssl_pkey_get_private", "$private_key, ?string $passphrase = NULL", "OpenSSLAsymmetricKey|false" },
	{ "openssl_get_privatekey", "$private_key, ?string $passphrase = NULL", "OpenSSLAsymmetricKey|false" },
	{ "openssl_pkey_get_details", "OpenSSLAsymmetricKey $key", "array|false" },
	{ "openssl_private_encrypt", "string $data, &$encrypted_data, $private_key, int $padding = OPENSSL_PKCS1_PADDING", "bool" },
	{ "openssl_private_decrypt", "string $data, &$decrypted_data, $private_key, int $padding = OPENSSL_PKCS1_PADDING, ?string $digest_algo = NULL", "bool" },
	{ "openssl_public_encrypt", "string $data, &$encrypted_data, $public_key, int $padding = OPENSSL_PKCS1_PADDING, ?string $digest_algo = NULL", "bool" },
	{ "openssl_public_decrypt", "string $data, &$decrypted_data, $public_key, int $padding = OPENSSL_PKCS1_PADDING", "bool" },
	{ "openssl_sign", "string $data, &$signature, $private_key, string|int $algorithm = OPENSSL_ALGO_SHA1, int $padding = 0", "bool" },
	{ "openssl_verify", "string $data, string $signature, $public_key, string|int $algorithm = OPENSSL_ALGO_SHA1, int $padding = 0", "int|false" },
	{ "openssl_seal", "string $data, &$sealed_data, &$encrypted_keys, array $public_key, string $cipher_algo, &$iv = NULL", "int|false" },
	{ "openssl_open", "string $data, &$output, string $encrypted_key, $private_key, string $cipher_algo, ?string $iv = NULL", "bool" },
	{ "openssl_dh_compute_key", "string $public_key, OpenSSLAsymmetricKey $private_key", "string|false" },
	{ "openssl_pkey_derive", "$public_key, $private_key", "string|false" },
	{ "openssl_spki_new", "OpenSSLAsymmetricKey $private_key, string $challenge, int $digest_algo = OPENSSL_ALGO_MD5", "string|false" },
	{ "openssl_spki_verify", "string $spki", "bool" },
	{ "openssl_spki_export", "string $spki", "string|false" },
	{ "openssl_spki_export_challenge", "string $spki", "string|false" },
	{ "get_cfg_var", "string $option", "array|string|false" },
	{ "ini_get", "string $option", "string|false" },
	{ "ini_parse_quantity", "string $shorthand", "int" },
	{ "request_parse_body", "?array $options = null", "array" },
	{ "ini_get_all", "?string $extension = null, bool $details = true", "array|false" },
	{ "ini_restore", "string $option", "void" },
	{ "ini_alter", "string $option, ~string|int|float|bool|null $value", "string|false" },
	{ "ini_set", "string $option, ~string|int|float|bool|null $value", "string|false" },
	{ "libxml_clear_errors", "", "void" },
	{ "libxml_get_errors", "", "array" },
	{ "libxml_get_external_entity_loader", "", "?callable" },
	{ "libxml_get_last_error", "", "LibXMLError|false" },
	{ "libxml_set_external_entity_loader", "?callable $resolver_function", "true" },
	{ "libxml_set_streams_context", "$context", "void" },
	{ "libxml_use_internal_errors", "?bool $use_errors = null", "bool" },
	/* ext/simplexml's three, and ext/dom's one door into it. `object $node` is
	 * php's own declaration for both directions: the class screen is the body's,
	 * so a plain object gets the TypeError the body words and not ZPP's. */
	{ "simplexml_load_file",
	  "string $filename, ?string $class_name = SimpleXMLElement::class, int $options = 0, "
	  "string $namespace_or_prefix = '', bool $is_prefix = false", "SimpleXMLElement|false" },
	{ "simplexml_load_string",
	  "string $data, ?string $class_name = SimpleXMLElement::class, int $options = 0, "
	  "string $namespace_or_prefix = '', bool $is_prefix = false", "SimpleXMLElement|false" },
	{ "simplexml_import_dom",
	  "object $node, ?string $class_name = SimpleXMLElement::class", "?SimpleXMLElement" },
	{ "dom_import_simplexml", "object $node", "DOMAttr|DOMElement" },
	{ "doubleval", "mixed $value", "float" },
	{ "Dom\\import_simplexml", "object $node", "Dom\\Attr|Dom\\Element" },
	/* ext/pdo's one function: the procedural spelling of
	 * PDO::getAvailableDrivers(). */
	{ "pdo_drivers", "", "array" },
	{ "xml_error_string", "int $error_code", "?string" },
	{ "xml_get_current_byte_index", "XMLParser $parser", "int" },
	{ "xml_get_current_column_number", "XMLParser $parser", "int" },
	{ "xml_get_current_line_number", "XMLParser $parser", "int" },
	{ "xml_get_error_code", "XMLParser $parser", "int" },
	{ "xml_parse", "XMLParser $parser, string $data, bool $is_final = false", "int" },
	{ "xml_parse_into_struct", "XMLParser $parser, string $data, &$values, &$index = NULL", "int|false" },
	{ "xml_parser_create", "?string $encoding = NULL", "XMLParser" },
	{ "xml_parser_create_ns", "?string $encoding = NULL, string $separator = ':'", "XMLParser" },
	{ "xml_parser_get_option", "XMLParser $parser, int $option", "string|int|bool" },
	{ "xml_parser_set_option", "XMLParser $parser, int $option, $value", "bool" },
	{ "xml_set_character_data_handler", "XMLParser $parser, ~callable|string|null $handler", "true" },
	{ "xml_set_default_handler", "XMLParser $parser, ~callable|string|null $handler", "true" },
	{ "xml_set_element_handler", "XMLParser $parser, ~callable|string|null $start_handler, ~callable|string|null $end_handler", "true" },
	{ "xml_set_end_namespace_decl_handler", "XMLParser $parser, ~callable|string|null $handler", "true" },
	{ "xml_set_external_entity_ref_handler", "XMLParser $parser, ~callable|string|null $handler", "true" },
	{ "xml_set_notation_decl_handler", "XMLParser $parser, ~callable|string|null $handler", "true" },
	{ "xml_set_processing_instruction_handler", "XMLParser $parser, ~callable|string|null $handler", "true" },
	{ "xml_set_start_namespace_decl_handler", "XMLParser $parser, ~callable|string|null $handler", "true" },
	{ "xml_set_unparsed_entity_decl_handler", "XMLParser $parser, ~callable|string|null $handler", "true" },
	/* ext/xmlwriter: php presents every writer verb under a function name as
	 * well, with the writer as argument #1 -- which is the numbering its own
	 * diagnostics report from BOTH spellings (see vm_xmlwriter.c). */
	{ "xmlwriter_open_uri", "string $uri", "XMLWriter|false" },
	{ "xmlwriter_open_memory", "", "XMLWriter|false" },
	{ "xmlwriter_set_indent", "XMLWriter $writer, bool $enable", "bool" },
	{ "xmlwriter_set_indent_string", "XMLWriter $writer, string $indentation", "bool" },
	{ "xmlwriter_start_comment", "XMLWriter $writer", "bool" },
	{ "xmlwriter_end_comment", "XMLWriter $writer", "bool" },
	{ "xmlwriter_start_attribute", "XMLWriter $writer, string $name", "bool" },
	{ "xmlwriter_end_attribute", "XMLWriter $writer", "bool" },
	{ "xmlwriter_write_attribute", "XMLWriter $writer, string $name, string $value", "bool" },
	{ "xmlwriter_start_attribute_ns", "XMLWriter $writer, ?string $prefix, string $name, ?string $namespace", "bool" },
	{ "xmlwriter_write_attribute_ns", "XMLWriter $writer, ?string $prefix, string $name, ?string $namespace, string $value", "bool" },
	{ "xmlwriter_start_element", "XMLWriter $writer, string $name", "bool" },
	{ "xmlwriter_end_element", "XMLWriter $writer", "bool" },
	{ "xmlwriter_full_end_element", "XMLWriter $writer", "bool" },
	{ "xmlwriter_start_element_ns", "XMLWriter $writer, ?string $prefix, string $name, ?string $namespace", "bool" },
	{ "xmlwriter_write_element", "XMLWriter $writer, string $name, ?string $content = null", "bool" },
	{ "xmlwriter_write_element_ns", "XMLWriter $writer, ?string $prefix, string $name, ?string $namespace, ?string $content = null", "bool" },
	{ "xmlwriter_start_pi", "XMLWriter $writer, string $target", "bool" },
	{ "xmlwriter_end_pi", "XMLWriter $writer", "bool" },
	{ "xmlwriter_write_pi", "XMLWriter $writer, string $target, string $content", "bool" },
	{ "xmlwriter_start_cdata", "XMLWriter $writer", "bool" },
	{ "xmlwriter_end_cdata", "XMLWriter $writer", "bool" },
	{ "xmlwriter_write_cdata", "XMLWriter $writer, string $content", "bool" },
	{ "xmlwriter_text", "XMLWriter $writer, string $content", "bool" },
	{ "xmlwriter_write_raw", "XMLWriter $writer, string $content", "bool" },
	{ "xmlwriter_start_document", "XMLWriter $writer, ?string $version = '1.0', ?string $encoding = null, ?string $standalone = null", "bool" },
	{ "xmlwriter_end_document", "XMLWriter $writer", "bool" },
	{ "xmlwriter_write_comment", "XMLWriter $writer, string $content", "bool" },
	{ "xmlwriter_start_dtd", "XMLWriter $writer, string $qualifiedName, ?string $publicId = null, ?string $systemId = null", "bool" },
	{ "xmlwriter_end_dtd", "XMLWriter $writer", "bool" },
	{ "xmlwriter_write_dtd", "XMLWriter $writer, string $name, ?string $publicId = null, ?string $systemId = null, ?string $content = null", "bool" },
	{ "xmlwriter_start_dtd_element", "XMLWriter $writer, string $qualifiedName", "bool" },
	{ "xmlwriter_end_dtd_element", "XMLWriter $writer", "bool" },
	{ "xmlwriter_write_dtd_element", "XMLWriter $writer, string $name, string $content", "bool" },
	{ "xmlwriter_start_dtd_attlist", "XMLWriter $writer, string $name", "bool" },
	{ "xmlwriter_end_dtd_attlist", "XMLWriter $writer", "bool" },
	{ "xmlwriter_write_dtd_attlist", "XMLWriter $writer, string $name, string $content", "bool" },
	{ "xmlwriter_start_dtd_entity", "XMLWriter $writer, string $name, bool $isParam", "bool" },
	{ "xmlwriter_end_dtd_entity", "XMLWriter $writer", "bool" },
	{ "xmlwriter_write_dtd_entity", "XMLWriter $writer, string $name, string $content, bool $isParam = false, ?string $publicId = null, ?string $systemId = null, ?string $notationData = null", "bool" },
	{ "xmlwriter_output_memory", "XMLWriter $writer, bool $flush = true", "string" },
	{ "xmlwriter_flush", "XMLWriter $writer, bool $empty = true", "string|int" },
	{ "session_abort", "", "bool" },
	{ "session_cache_expire", "?int $value = null", "int|false" },
	{ "session_cache_limiter", "?string $value = null", "string|false" },
	{ "session_commit", "", "bool" },
	{ "session_create_id", "string $prefix = \"\"", "string|false" },
	{ "session_decode", "string $data", "bool" },
	{ "session_destroy", "", "bool" },
	{ "session_gc", "", "int|false" },
	{ "session_get_cookie_params", "", "array" },
	{ "session_set_save_handler", "$sessionhandler, ...$rest = ?", "bool" },
	{ "session_set_cookie_params", "array|int $lifetime_or_options, ?string $path = null, ?string $domain = null, ?bool $secure = null, ?bool $httponly = null", "bool" },
	{ "session_encode", "", "string|false" },
	{ "session_id", "?string $id = null", "string|false" },
	{ "session_module_name", "?string $module = null", "string|false" },
	{ "session_name", "?string $name = null", "string|false" },
	{ "session_regenerate_id", "bool $delete_old_session = false", "bool" },
	{ "session_register_shutdown", "", "void" },
	{ "session_reset", "", "bool" },
	{ "session_save_path", "?string $path = null", "string|false" },
	{ "session_start", "array $options = []", "bool" },
	{ "session_status", "", "int" },
	{ "session_unset", "", "bool" },
	{ "session_write_close", "", "bool" },
	{ "abs", "int|float $num", "int|float" },
	{ "acos", "float $num", "float" },
	{ "acosh", "float $num", "float" },
	{ "addcslashes", "string $string, string $characters", "string" },
	{ "addslashes", "string $string", "string" },
	{ "array_all", "array $array, callable $callback", "bool" },
	{ "array_any", "array $array, callable $callback", "bool" },
	{ "array_chunk", "array $array, int $length, bool $preserve_keys = false", "array" },
	{ "array_column", "array $array, string|int|null $column_key, string|int|null $index_key = NULL", "array" },
	{ "array_combine", "array $keys, array $values", "array" },
	{ "array_diff", "array $array, array ...$arrays = ?", "array" },
	{ "array_diff_assoc", "array $array, array ...$arrays = ?", "array" },
	{ "array_diff_key", "array $array, array ...$arrays = ?", "array" },
	{ "array_diff_uassoc", "array $array, ...$rest = ?", "array" },
	{ "array_diff_ukey", "array $array, ...$rest = ?", "array" },
	{ "array_fill", "int $start_index, int $count, mixed $value", "array" },
	{ "array_fill_keys", "array $keys, mixed $value", "array" },
	{ "array_filter", "array $array, ?callable $callback = NULL, int $mode = 0", "array" },
	{ "array_find", "array $array, callable $callback", "mixed" },
	{ "array_find_key", "array $array, callable $callback", "mixed" },
	{ "array_first", "array $array", "mixed" },
	{ "array_flip", "array $array", "array" },
	{ "array_intersect", "array $array, array ...$arrays = ?", "array" },
	{ "array_intersect_assoc", "array $array, array ...$arrays = ?", "array" },
	{ "array_intersect_key", "array $array, array ...$arrays = ?", "array" },
	{ "array_intersect_uassoc", "array $array, ...$rest = ?", "array" },
	{ "array_intersect_ukey", "array $array, ...$rest = ?", "array" },
	{ "array_is_list", "array $array", "bool" },
	{ "array_key_exists", "$key, array $array", "bool" },
	{ "array_key_first", "array $array", "string|int|null" },
	{ "array_key_last", "array $array", "string|int|null" },
	{ "array_keys", "array $array, mixed $filter_value = ?, bool $strict = false", "array" },
	{ "array_last", "array $array", "mixed" },
	{ "array_map", "?callable $callback, array $array, array ...$arrays = ?", "array" },
	{ "array_merge", "array ...$arrays = ?", "array" },
	{ "array_multisort", "&$array, &...$rest = ?", "true" },
	{ "array_merge_recursive", "array ...$arrays = ?", "array" },
	{ "array_pad", "array $array, int $length, mixed $value", "array" },
	{ "array_pop", "array &$array", "mixed" },
	{ "array_product", "array $array", "int|float" },
	{ "array_push", "array &$array, mixed ...$values = ?", "int" },
	{ "array_rand", "array $array, int $num = 1", "array|string|int" },
	{ "array_reduce", "array $array, callable $callback, mixed $initial = NULL", "mixed" },
	{ "array_replace", "array $array, array ...$replacements = ?", "array" },
	{ "array_replace_recursive", "array $array, array ...$replacements = ?", "array" },
	{ "array_reverse", "array $array, bool $preserve_keys = false", "array" },
	{ "array_search", "mixed $needle, array $haystack, bool $strict = false", "string|int|false" },
	{ "array_shift", "array &$array", "mixed" },
	{ "array_slice", "array $array, int $offset, ?int $length = NULL, bool $preserve_keys = false", "array" },
	{ "array_splice", "array &$array, int $offset, ?int $length = NULL, mixed $replacement = []", "array" },
	{ "array_sum", "array $array", "int|float" },
	{ "array_udiff", "array $array, ...$rest = ?", "array" },
	{ "array_udiff_assoc", "array $array, ...$rest = ?", "array" },
	{ "array_udiff_uassoc", "array $array, ...$rest = ?", "array" },
	{ "array_uintersect", "array $array, ...$rest = ?", "array" },
	{ "array_uintersect_assoc", "array $array, ...$rest = ?", "array" },
	{ "array_uintersect_uassoc", "array $array, ...$rest = ?", "array" },
	{ "array_unique", "array $array, int $flags = SORT_STRING", "array" },
	{ "array_unshift", "array &$array, mixed ...$values = ?", "int" },
	{ "array_values", "array $array", "array" },
	{ "array_walk", "object|array &$array, callable $callback, mixed $arg = ?", "true" },
	{ "array_walk_recursive", "object|array &$array, callable $callback, mixed $arg = ?", "true" },
	{ "arsort", "array &$array, int $flags = SORT_REGULAR", "true" },
	{ "asin", "float $num", "float" },
	{ "asinh", "float $num", "float" },
	{ "asort", "array &$array, int $flags = SORT_REGULAR", "true" },
	{ "assert", "mixed $assertion, Throwable|string|null $description = NULL", "bool" },
	{ "atan", "float $num", "float" },
	{ "atanh", "float $num", "float" },
	{ "atan2", "float $y, float $x", "float" },
	{ "base64_decode", "string $string, bool $strict = false", "string|false" },
	{ "base64_encode", "string $string", "string" },
	{ "base_convert", "string $num, int $from_base, int $to_base", "string" },
	{ "basename", "string $path, string $suffix = ''", "string" },
	{ "bcadd", "string $num1, string $num2, ?int $scale = NULL", "string" },
	{ "bcceil", "string $num", "string" },
	{ "bccomp", "string $num1, string $num2, ?int $scale = NULL", "int" },
	{ "bcdiv", "string $num1, string $num2, ?int $scale = NULL", "string" },
	{ "bcdivmod", "string $num1, string $num2, ?int $scale = NULL", "array" },
	{ "bcmod", "string $num1, string $num2, ?int $scale = NULL", "string" },
	{ "bcfloor", "string $num", "string" },
	{ "bcmul", "string $num1, string $num2, ?int $scale = NULL", "string" },
	{ "bcpow", "string $num, string $exponent, ?int $scale = NULL", "string" },
	{ "bcpowmod", "string $num, string $exponent, string $modulus, ?int $scale = NULL", "string" },
	{ "bcround", "string $num, int $precision = 0, RoundingMode $mode = RoundingMode::HalfAwayFromZero", "string" },
	{ "bcsqrt", "string $num, ?int $scale = NULL", "string" },
	{ "bcscale", "?int $scale = NULL", "int" },
	{ "bcsub", "string $num1, string $num2, ?int $scale = NULL", "string" },
	{ "bin2hex", "string $string", "string" },
	{ "bindec", "string $binary_string", "int|float" },
	{ "boolval", "mixed $value", "bool" },
	{ "call_user_func", "callable $callback, mixed ...$args = ?", "mixed" },
	{ "call_user_func_array", "callable $callback, array $args", "mixed" },
	{ "cal_days_in_month", "int $calendar, int $month, int $year", "int" },
	{ "cal_from_jd", "int $julian_day, int $calendar", "array" },
	{ "cal_info", "int $calendar = -1", "array" },
	{ "cal_to_jd", "int $calendar, int $month, int $day, int $year", "int" },
	{ "ceil", "int|float $num", "float" },
	{ "chdir", "string $directory", "bool" },
	{ "chgrp", "string $filename, string|int $group", "bool" },
	{ "chmod", "string $filename, int $permissions", "bool" },
	{ "chop", "string $string, string $characters = \" \\n\\r\\t\\v\\x00\"", "string" },
	{ "chown", "string $filename, string|int $user", "bool" },
	{ "chr", "int $codepoint", "string" },
	{ "chroot", "string $directory", "bool" },
	{ "clearstatcache", "bool $clear_realpath_cache = false, string $filename = ''", "void" },
	{ "chunk_split", "string $string, int $length = 76, string $separator = \"\\r\\n\"", "string" },
	{ "class_alias", "string $class, string $alias, bool $autoload = true", "bool" },
	{ "class_exists", "string $class, bool $autoload = true", "bool" },
	/* `$object_or_class` carries NO declared type on purpose: php screens it with
	 * Z_PARAM_OBJ_OR_STR, which refuses in the standard "must be of type
	 * object|string" wording while ReflectionParameter reports no type at all.
	 * The builtin raises that refusal itself (vm_builtin_class.c). */
	{ "class_implements", "$object_or_class, bool $autoload = true", "array|false" },
	{ "class_parents", "$object_or_class, bool $autoload = true", "array|false" },
	{ "class_uses", "$object_or_class, bool $autoload = true", "array|false" },
	{ "enum_exists", "string $enum, bool $autoload = true", "bool" },
	{ "clone", "object $object, array $withProperties = []", "object" },
	{ "closedir", "$dir_handle = NULL", "void" },
	{ "compact", "$var_name, ...$var_names = ?", "array" },
	{ "connection_aborted", "", "int" },
	{ "connection_status", "", "int" },
	{ "constant", "string $name", "mixed" },
	{ "convert_uudecode", "string $string", "string|false" },
	{ "convert_uuencode", "string $string", "string" },
	{ "copy", "string $from, string $to, $context = NULL", "bool" },
	{ "cos", "float $num", "float" },
	{ "cosh", "float $num", "float" },
	{ "count", "Countable|array $value, int $mode = COUNT_NORMAL", "int" },
	{ "count_chars", "string $string, int $mode = 0", "array|string" },
	{ "crc32", "string $string", "int" },
	{ "ctype_alnum", "mixed $text", "bool" },
	{ "ctype_alpha", "mixed $text", "bool" },
	{ "ctype_cntrl", "mixed $text", "bool" },
	{ "ctype_digit", "mixed $text", "bool" },
	{ "ctype_graph", "mixed $text", "bool" },
	{ "ctype_lower", "mixed $text", "bool" },
	{ "ctype_print", "mixed $text", "bool" },
	{ "ctype_punct", "mixed $text", "bool" },
	{ "ctype_space", "mixed $text", "bool" },
	{ "ctype_upper", "mixed $text", "bool" },
	{ "ctype_xdigit", "mixed $text", "bool" },
	{ "current", "object|array $array", "mixed" },
	{ "date", "string $format, ?int $timestamp = NULL", "string" },
	{ "date_add", "DateTime $object, DateInterval $interval", "DateTime" },
	{ "date_create", "string $datetime = 'now', ?DateTimeZone $timezone = NULL", "DateTime|false" },
	{ "date_create_from_format", "string $format, string $datetime, ?DateTimeZone $timezone = NULL", "DateTime|false" },
	{ "date_create_immutable", "string $datetime = 'now', ?DateTimeZone $timezone = NULL", "DateTimeImmutable|false" },
	{ "date_create_immutable_from_format", "string $format, string $datetime, ?DateTimeZone $timezone = NULL", "DateTimeImmutable|false" },
	{ "date_date_set", "DateTime $object, int $year, int $month, int $day", "DateTime" },
	{ "date_diff", "DateTimeInterface $baseObject, DateTimeInterface $targetObject, bool $absolute = false", "DateInterval" },
	{ "date_format", "DateTimeInterface $object, string $format", "string" },
	{ "date_get_last_errors", "", "array|false" },
	{ "date_interval_create_from_date_string", "string $datetime", "DateInterval|false" },
	{ "date_interval_format", "DateInterval $object, string $format", "string" },
	{ "date_isodate_set", "DateTime $object, int $year, int $week, int $dayOfWeek = 1", "DateTime" },
	{ "date_modify", "DateTime $object, string $modifier", "DateTime|false" },
	{ "date_offset_get", "DateTimeInterface $object", "int" },
	{ "date_parse", "string $datetime", "array" },
	{ "date_parse_from_format", "string $format, string $datetime", "array" },
	{ "date_sub", "DateTime $object, DateInterval $interval", "DateTime" },
	{ "date_time_set", "DateTime $object, int $hour, int $minute, int $second = 0, int $microsecond = 0", "DateTime" },
	{ "date_timestamp_get", "DateTimeInterface $object", "int" },
	{ "date_timestamp_set", "DateTime $object, int $timestamp", "DateTime" },
	{ "date_timezone_get", "DateTimeInterface $object", "DateTimeZone|false" },
	{ "date_timezone_set", "DateTime $object, DateTimeZone $timezone", "DateTime" },
	{ "timezone_abbreviations_list", "", "array" },
	{ "timezone_identifiers_list", "int $timezoneGroup = DateTimeZone::ALL, ?string $countryCode = null", "array" },
	{ "timezone_location_get", "DateTimeZone $object", "array|false" },
	{ "timezone_name_from_abbr", "string $abbr, int $utcOffset = -1, int $isDST = -1", "string|false" },
	{ "timezone_name_get", "DateTimeZone $object", "string" },
	{ "timezone_offset_get", "DateTimeZone $object, DateTimeInterface $datetime", "int" },
	{ "timezone_open", "string $timezone", "DateTimeZone|false" },
	{ "timezone_transitions_get", "DateTimeZone $object, int $timestampBegin = PHP_INT_MIN, int $timestampEnd = 2147483647", "array|false" },
	{ "timezone_version_get", "", "string" },
	{ "date_default_timezone_get", "", "string" },
	{ "date_default_timezone_set", "string $timezoneId", "bool" },
	{ "date_sun_info", "int $timestamp, float $latitude, float $longitude", "array" },
	{ "date_sunrise", "int $timestamp, int $returnFormat = SUNFUNCS_RET_STRING, ?float $latitude = null, ?float $longitude = null, ?float $zenith = null, ?float $utcOffset = null", "string|int|float|false" },
	{ "date_sunset", "int $timestamp, int $returnFormat = SUNFUNCS_RET_STRING, ?float $latitude = null, ?float $longitude = null, ?float $zenith = null, ?float $utcOffset = null", "string|int|float|false" },
	{ "debug_backtrace", "int $options = DEBUG_BACKTRACE_PROVIDE_OBJECT, int $limit = 0", "array" },
	{ "debug_print_backtrace", "int $options = 0, int $limit = 0", "void" },
	{ "decbin", "int $num", "string" },
	{ "dechex", "int $num", "string" },
	{ "decoct", "int $num", "string" },
	{ "define", "string $constant_name, mixed $value, bool $case_insensitive = false", "bool" },
	{ "defined", "string $constant_name", "bool" },
	{ "deg2rad", "float $num", "float" },
	{ "die", "string|int $status = 0", "never" },
	{ "dir", "string $directory, $context = NULL", "Directory|false" },
	{ "dirname", "string $path, int $levels = 1", "string" },
	{ "disk_free_space", "string $directory", "float|false" },
	{ "disk_total_space", "string $directory", "float|false" },
	{ "diskfreespace", "string $directory", "float|false" },
	{ "easter_date", "?int $year = NULL, int $mode = CAL_EASTER_DEFAULT", "int" },
	{ "easter_days", "?int $year = NULL, int $mode = CAL_EASTER_DEFAULT", "int" },
	{ "end", "object|array &$array", "mixed" },
	{ "error_get_last", "", "?array" },
	{ "error_clear_last", "", "void" },
	{ "error_log", "string $message, int $message_type = 0, ?string $destination = NULL, ?string $additional_headers = NULL", "bool" },
	{ "error_reporting", "?int $error_level = NULL", "int" },
	{ "escapeshellarg", "string $arg", "string" },
	{ "escapeshellcmd", "string $command", "string" },
	{ "exec", "string $command, &$output = NULL, &$result_code = NULL", "string|false" },
	{ "exit", "string|int $status = 0", "never" },
	{ "exp", "float $num", "float" },
	{ "expm1", "float $num", "float" },
	{ "explode", "string $separator, string $string, int $limit = PHP_INT_MAX", "array" },
	{ "extension_loaded", "string $extension", "bool" },
	{ "extract", "array &$array, int $flags = EXTR_OVERWRITE, string $prefix = ''", "int" },
	{ "fclose", "$stream", "bool" },
	{ "feof", "$stream", "bool" },
	{ "fflush", "$stream", "bool" },
	{ "fsync", "$stream", "bool" },
	{ "fdatasync", "$stream", "bool" },
	{ "fgetc", "$stream", "string|false" },
	{ "fgetcsv", "$stream, ?int $length = NULL, string $separator = ',', string $enclosure = '\"', string $escape = '\\\\'", "array|false" },
	{ "fgets", "$stream, ?int $length = NULL", "string|false" },
	{ "file", "string $filename, int $flags = 0, $context = NULL", "array|false" },
	{ "file_exists", "string $filename", "bool" },
	{ "file_get_contents", "string $filename, bool $use_include_path = false, $context = NULL, int $offset = 0, ?int $length = NULL", "string|false" },
	{ "file_put_contents", "string $filename, mixed $data, int $flags = 0, $context = NULL", "int|false" },
	{ "fileatime", "string $filename", "int|false" },
	{ "filectime", "string $filename", "int|false" },
	{ "filegroup", "string $filename", "int|false" },
	{ "fileinode", "string $filename", "int|false" },
	{ "filemtime", "string $filename", "int|false" },
	{ "fileowner", "string $filename", "int|false" },
	{ "fileperms", "string $filename", "int|false" },
	{ "filesize", "string $filename", "int|false" },
	{ "filetype", "string $filename", "string|false" },
	{ "filter_has_var", "int $input_type, string $var_name", "bool" },
	{ "filter_id", "string $name", "int|false" },
	{ "filter_input", "int $type, string $var_name, int $filter = FILTER_DEFAULT, array|int $options = 0", "mixed" },
	{ "filter_input_array", "int $type, array|int $options = FILTER_DEFAULT, bool $add_empty = true", "array|false|null" },
	{ "filter_list", "", "array" },
	{ "filter_var", "mixed $value, int $filter = FILTER_DEFAULT, array|int $options = 0", "mixed" },
	{ "filter_var_array", "array $array, array|int $options = FILTER_DEFAULT, bool $add_empty = true", "array|false|null" },
	{ "floatval", "mixed $value", "float" },
	{ "flock", "$stream, int $operation, &$would_block = NULL", "bool" },
	{ "floor", "int|float $num", "float" },
	{ "flush", "", "void" },
	{ "fmod", "float $num1, float $num2", "float" },
	{ "fnmatch", "string $pattern, string $filename, int $flags = 0", "bool" },
	{ "fopen", "string $filename, string $mode, bool $use_include_path = false, $context = NULL", "" },
	{ "forward_static_call", "callable $callback, mixed ...$args = ?", "mixed" },
	{ "forward_static_call_array", "callable $callback, array $args", "mixed" },
	{ "fpow", "float $num, float $exponent", "float" },
	{ "fpassthru", "$stream", "int" },
	/* `~string $format`: php resolves the STREAM first and refuses a closed one
	 * before it looks at the format at all, so the central screen stands aside
	 * and PH7_FormatCheckFormatArg() in the body raises the same TypeError
	 * after the handle has been accepted. */
	{ "fprintf", "$stream, ~string $format, mixed ...$values = ?", "int" },
	{ "fputcsv", "$stream, array $fields, string $separator = ',', string $enclosure = '\"', string $escape = '\\\\', string $eol = \"\n\"", "int|false" },
	{ "fputs", "$stream, string $data, ?int $length = NULL", "int|false" },
	{ "fread", "$stream, int $length", "string|false" },
	{ "frenchtojd", "int $month, int $day, int $year", "int" },
	{ "fseek", "$stream, int $offset, int $whence = SEEK_SET", "int" },
	{ "fstat", "$stream", "array|false" },
	{ "ftell", "$stream", "int|false" },
	{ "ftruncate", "$stream, int $size", "bool" },
	{ "func_get_arg", "int $position", "mixed" },
	{ "func_get_args", "", "array" },
	{ "func_num_args", "", "int" },
	{ "function_exists", "string $function", "bool" },
	{ "ftok", "string $filename, string $project_id", "int" },
	{ "fwrite", "$stream, string $data, ?int $length = NULL", "int|false" },
	{ "gc_collect_cycles", "", "int" },
	{ "gc_disable", "", "void" },
	{ "gc_enable", "", "void" },
	{ "gc_enabled", "", "bool" },
	{ "gc_mem_caches", "", "int" },
	{ "gc_status", "", "array" },
	{ "get_called_class", "", "string" },
	/* ext/fileinfo */
	{ "finfo_open", "int $flags = FILEINFO_NONE, ?string $magic_database = null", "finfo|false" },
	{ "finfo_close", "finfo $finfo", "true" },
	{ "finfo_set_flags", "finfo $finfo, int $flags", "true" },
	{ "finfo_file", "finfo $finfo, string $filename, int $flags = FILEINFO_NONE, $context = null", "string|false" },
	{ "finfo_buffer", "finfo $finfo, string $string, int $flags = FILEINFO_NONE, $context = null", "string|false" },
	{ "mime_content_type", "$filename", "string|false" },
	/* ext/zlib. The gz* handle verbs are ALIASES of the stream functions above
	 * (php registers them that way, and so does this build), but each carries
	 * its OWN signature row -- which is what makes gzread()'s ArgumentCountError
	 * and its ValueError say "gzread()" rather than "fread()". */
	{ "deflate_add", "DeflateContext $context, string $data, int $flush_mode = ZLIB_SYNC_FLUSH", "string|false" },
	{ "deflate_init", "int $encoding, object|array $options = []", "DeflateContext|false" },
	{ "gzclose", "$stream", "bool" },
	{ "gzcompress", "string $data, int $level = -1, int $encoding = ZLIB_ENCODING_DEFLATE", "string|false" },
	{ "gzdecode", "string $data, int $max_length = 0", "string|false" },
	{ "gzdeflate", "string $data, int $level = -1, int $encoding = ZLIB_ENCODING_RAW", "string|false" },
	{ "gzencode", "string $data, int $level = -1, int $encoding = ZLIB_ENCODING_GZIP", "string|false" },
	{ "gzeof", "$stream", "bool" },
	{ "gzfile", "string $filename, bool $use_include_path = false", "array|false" },
	{ "gzgetc", "$stream", "string|false" },
	{ "gzgets", "$stream, ?int $length = NULL", "string|false" },
	{ "gzinflate", "string $data, int $max_length = 0", "string|false" },
	{ "gzopen", "string $filename, string $mode, bool $use_include_path = false", "" },
	{ "gzpassthru", "$stream", "int" },
	{ "gzputs", "$stream, string $data, ?int $length = NULL", "int|false" },
	{ "gzread", "$stream, int $length", "string|false" },
	{ "gzrewind", "$stream", "bool" },
	{ "gzseek", "$stream, int $offset, int $whence = SEEK_SET", "int" },
	{ "gztell", "$stream", "int|false" },
	{ "gzuncompress", "string $data, int $max_length = 0", "string|false" },
	{ "gzwrite", "$stream, string $data, ?int $length = NULL", "int|false" },
	{ "inflate_add", "InflateContext $context, string $data, int $flush_mode = ZLIB_SYNC_FLUSH", "string|false" },
	{ "inflate_get_read_len", "InflateContext $context", "int" },
	{ "inflate_get_status", "InflateContext $context", "int" },
	{ "inflate_init", "int $encoding, object|array $options = []", "InflateContext|false" },
	{ "ob_gzhandler", "string $data, int $flags", "string|false" },
	{ "readgzfile", "string $filename, bool $use_include_path = false", "int|false" },
	{ "zlib_decode", "string $data, int $max_length = 0", "string|false" },
	{ "zlib_encode", "string $data, int $encoding, int $level = -1", "string|false" },
	{ "zlib_get_coding_type", "", "string|false" },
	/* ext/gettext */
	{ "_", "string $message", "string" },
	{ "bind_textdomain_codeset", "string $domain, ?string $codeset = NULL", "string|false" },
	{ "bindtextdomain", "string $domain, ?string $directory = NULL", "string|false" },
	{ "dcgettext", "string $domain, string $message, int $category", "string" },
	{ "dcngettext", "string $domain, string $singular, string $plural, int $count, int $category", "string" },
	{ "dgettext", "string $domain, string $message", "string" },
	{ "dngettext", "string $domain, string $singular, string $plural, int $count", "string" },
	{ "gettext", "string $message", "string" },
	{ "ngettext", "string $singular, string $plural, int $count", "string" },
	{ "textdomain", "?string $domain = NULL", "string" },
	/* ext/standard's syslog trio. All three answer `true` and nothing else --
	 * php declares the return type as the literal `true`, not `bool`. */
	{ "openlog", "string $prefix, int $flags, int $facility", "true" },
	{ "closelog", "", "true" },
	{ "syslog", "int $priority, string $message", "true" },
	/* ext/pcntl. Only reachable where the extension is built, but the table is
	 * a DECLARATION rather than a registration -- Reflection filters it against
	 * the live VM, so the rows cost nothing on Windows. */
	{ "pcntl_alarm", "int $seconds", "int" },
	{ "pcntl_async_signals", "?bool $enable = NULL", "bool" },
	{ "pcntl_errno", "", "int" },
	{ "pcntl_exec", "string $path, array $args = [], array $env_vars = []", "false" },
	{ "pcntl_fork", "", "int" },
	{ "pcntl_get_last_error", "", "int" },
	{ "pcntl_getcpu", "", "int" },
	/* ext/sockets. `socket_export_stream()` is the one row with no return type
	 * at all: php declares none for it, so Reflection answers null. */
	{ "socket_select", "?array &$read, ?array &$write, ?array &$except, ?int $seconds, int $microseconds = 0", "int|false" },
	/* SOMAXCONN, which is 4096 on Linux and 2147483647 on Windows -- so the
	 * default is stated by NAME rather than as the number php prints here. */
	{ "socket_create_listen", "int $port, int $backlog = SOMAXCONN", "Socket|false" },
	{ "socket_accept", "Socket $socket", "Socket|false" },
	{ "socket_set_nonblock", "Socket $socket", "bool" },
	{ "socket_set_block", "Socket $socket", "bool" },
	{ "socket_listen", "Socket $socket, int $backlog = 0", "bool" },
	{ "socket_close", "Socket $socket", "void" },
	{ "socket_write", "Socket $socket, string $data, ?int $length = null", "int|false" },
	{ "socket_read", "Socket $socket, int $length, int $mode = PHP_BINARY_READ", "string|false" },
	{ "socket_getsockname", "Socket $socket, &$address, &$port = null", "bool" },
	{ "socket_getpeername", "Socket $socket, &$address, &$port = null", "bool" },
	{ "socket_create", "int $domain, int $type, int $protocol", "Socket|false" },
	{ "socket_connect", "Socket $socket, string $address, ?int $port = null", "bool" },
	{ "socket_strerror", "int $error_code", "string" },
	{ "socket_bind", "Socket $socket, string $address, int $port = 0", "bool" },
	{ "socket_recv", "Socket $socket, &$data, int $length, int $flags", "int|false" },
	{ "socket_send", "Socket $socket, string $data, int $length, int $flags", "int|false" },
	{ "socket_recvfrom", "Socket $socket, &$data, int $length, int $flags, &$address, &$port = null", "int|false" },
	{ "socket_sendto", "Socket $socket, string $data, int $length, int $flags, string $address, ?int $port = null", "int|false" },
	{ "socket_get_option", "Socket $socket, int $level, int $option", "array|int|false" },
	{ "socket_getopt", "Socket $socket, int $level, int $option", "array|int|false" },
	{ "socket_set_option", "Socket $socket, int $level, int $option, $value", "bool" },
	{ "socket_setopt", "Socket $socket, int $level, int $option, $value", "bool" },
	{ "socket_create_pair", "int $domain, int $type, int $protocol, &$pair", "bool" },
	{ "socket_shutdown", "Socket $socket, int $mode = 2", "bool" },
	{ "socket_atmark", "Socket $socket", "bool" },
	{ "socket_last_error", "?Socket $socket = null", "int" },
	{ "socket_clear_error", "?Socket $socket = null", "void" },
	{ "socket_import_stream", "$stream", "Socket|false" },
	{ "socket_export_stream", "Socket $socket", "" },
	{ "socket_sendmsg", "Socket $socket, array $message, int $flags = 0", "int|false" },
	{ "socket_recvmsg", "Socket $socket, array &$message, int $flags = 0", "int|false" },
	{ "socket_cmsg_space", "int $level, int $type, int $num = 0", "?int" },
	{ "socket_addrinfo_lookup", "string $host, ?string $service = null, array $hints = []", "array|false" },
	{ "socket_addrinfo_connect", "AddressInfo $address", "Socket|false" },
	{ "socket_addrinfo_bind", "AddressInfo $address", "Socket|false" },
	{ "socket_addrinfo_explain", "AddressInfo $address", "array" },
	/* Windows only; the rows are harmless on a build that registers no such
	 * name, since the stamping pass filters against the live VM. */
	{ "socket_wsaprotocol_info_export", "Socket $socket, int $process_id", "string|false" },
	{ "socket_wsaprotocol_info_import", "string $info_id", "Socket|false" },
	{ "socket_wsaprotocol_info_release", "string $info_id", "bool" },
	{ "pcntl_getcpuaffinity", "?int $process_id = NULL", "array|false" },
	{ "pcntl_getpriority", "?int $process_id = NULL, int $mode = PRIO_PROCESS", "int|false" },
	{ "pcntl_setcpuaffinity", "?int $process_id = NULL, array $cpu_ids = []", "bool" },
	{ "pcntl_setpriority", "int $priority, ?int $process_id = NULL, int $mode = PRIO_PROCESS", "bool" },
	{ "pcntl_signal", "int $signal, $handler, bool $restart_syscalls = true", "bool" },
	{ "pcntl_signal_dispatch", "", "bool" },
	{ "pcntl_signal_get_handler", "int $signal", "" },
	{ "pcntl_sigprocmask", "int $mode, array $signals, &$old_signals = NULL", "bool" },
	{ "pcntl_sigtimedwait", "array $signals, &$info = [], int $seconds = 0, int $nanoseconds = 0", "int|false" },
	{ "pcntl_sigwaitinfo", "array $signals, &$info = []", "int|false" },
	{ "pcntl_strerror", "int $error_code", "string" },
	{ "pcntl_unshare", "int $flags", "bool" },
	{ "pcntl_wait", "&$status, int $flags = 0, &$resource_usage = []", "int" },
	{ "pcntl_waitid", "int $idtype = P_ALL, ?int $id = NULL, &$info = [], int $flags = WEXITED, &$resource_usage = []", "bool" },
	{ "pcntl_waitpid", "int $process_id, &$status, int $flags = 0, &$resource_usage = []", "int" },
	{ "pcntl_wexitstatus", "int $status", "int|false" },
	{ "pcntl_wifcontinued", "int $status", "bool" },
	{ "pcntl_wifexited", "int $status", "bool" },
	{ "pcntl_wifsignaled", "int $status", "bool" },
	{ "pcntl_wifstopped", "int $status", "bool" },
	{ "pcntl_wstopsig", "int $status", "int|false" },
	{ "pcntl_wtermsig", "int $status", "int|false" },
	/* ext/posix */
	{ "posix_access", "string $filename, int $flags = 0", "bool" },
	{ "posix_ctermid", "", "string|false" },
	{ "posix_eaccess", "string $filename, int $flags = 0", "bool" },
	{ "posix_errno", "", "int" },
	{ "posix_fpathconf", "$file_descriptor, int $name", "int|false" },
	{ "posix_get_last_error", "", "int" },
	{ "posix_getcwd", "", "string|false" },
	{ "posix_getegid", "", "int" },
	{ "posix_geteuid", "", "int" },
	{ "posix_getgid", "", "int" },
	{ "posix_getgrgid", "int $group_id", "array|false" },
	{ "posix_getgrnam", "string $name", "array|false" },
	{ "posix_getgroups", "", "array|false" },
	{ "posix_getlogin", "", "string|false" },
	{ "posix_getpgid", "int $process_id", "int|false" },
	{ "posix_getpgrp", "", "int" },
	{ "posix_getpid", "", "int" },
	{ "posix_getppid", "", "int" },
	{ "posix_getpwnam", "string $username", "array|false" },
	{ "posix_getpwuid", "int $user_id", "array|false" },
	{ "posix_getrlimit", "?int $resource = NULL", "array|false" },
	{ "posix_getsid", "int $process_id", "int|false" },
	{ "posix_getuid", "", "int" },
	{ "posix_initgroups", "string $username, int $group_id", "bool" },
	{ "posix_isatty", "$file_descriptor", "bool" },
	{ "posix_kill", "int $process_id, int $signal", "bool" },
	{ "posix_mkfifo", "string $filename, int $permissions", "bool" },
	{ "posix_mknod", "string $filename, int $flags, int $major = 0, int $minor = 0", "bool" },
	{ "posix_pathconf", "string $path, int $name", "int|false" },
	{ "posix_setegid", "int $group_id", "bool" },
	{ "posix_seteuid", "int $user_id", "bool" },
	{ "posix_setgid", "int $group_id", "bool" },
	{ "posix_setpgid", "int $process_id, int $process_group_id", "bool" },
	{ "posix_setrlimit", "int $resource, int $soft_limit, int $hard_limit", "bool" },
	{ "posix_setsid", "", "int" },
	{ "posix_setuid", "int $user_id", "bool" },
	{ "posix_strerror", "int $error_code", "string" },
	{ "posix_sysconf", "int $conf_id", "int" },
	{ "posix_times", "", "array|false" },
	{ "posix_ttyname", "$file_descriptor", "string|false" },
	{ "posix_uname", "", "array|false" },
	{ "get_class", "object $object = ?", "string" },
	{ "get_class_methods", "object|string $object_or_class", "array" },
	{ "get_class_vars", "string $class", "array" },
	{ "get_current_user", "", "string" },
	{ "get_declared_classes", "", "array" },
	{ "get_declared_interfaces", "", "array" },
	{ "get_declared_traits", "", "array" },
	{ "get_defined_constants", "bool $categorize = false", "array" },
	{ "get_defined_functions", "bool $exclude_disabled = true", "array" },
	{ "get_defined_vars", "", "array" },
	{ "get_headers", "string $url, bool $associative = false, $context = NULL", "array|false" },
	{ "get_html_translation_table", "int $table = HTML_SPECIALCHARS, int $flags = ENT_QUOTES | ENT_SUBSTITUTE | ENT_HTML401, string $encoding = 'UTF-8'", "array" },
	{ "get_include_path", "", "string|false" },
	{ "get_included_files", "", "array" },
	{ "get_required_files", "", "array" },
	{ "get_extension_funcs", "string $extension", "array|false" },
	{ "get_loaded_extensions", "bool $zend_extensions = false", "array" },
	{ "get_mangled_object_vars", "object $object", "array" },
	{ "get_object_vars", "object $object", "array" },
	{ "get_parent_class", "~object|string $object_or_class = ?", "string|false" },
	{ "get_resource_id", "$resource", "int" },
	{ "get_resources", "?string $type = null", "array" },
	{ "get_resource_type", "$resource", "string" },
	{ "get_meta_tags", "string $filename, bool $use_include_path = false", "array|false" },
	{ "get_browser", "?string $user_agent = null, bool $return_array = false", "object|array|false" },
	{ "getcwd", "", "string|false" },
	{ "getdate", "?int $timestamp = NULL", "array" },
	{ "getenv", "?string $name = NULL, bool $local_only = false", "array|string|false" },
	{ "gethostname", "", "string|false" },
	{ "gethostbyaddr", "string $ip", "string|false" },
	{ "gethostbyname", "string $hostname", "string" },
	{ "gethostbynamel", "string $hostname", "array|false" },
	{ "checkdnsrr", "string $hostname, string $type = \"MX\"", "bool" },
	{ "dns_check_record", "string $hostname, string $type = \"MX\"", "bool" },
	{ "getmxrr", "string $hostname, &$hosts, &$weights = null", "bool" },
	{ "dns_get_mx", "string $hostname, &$hosts, &$weights = null", "bool" },
	{ "dns_get_record", "string $hostname, int $type = DNS_ANY, &$authoritative_name_servers = null, &$additional_records = null, bool $raw = false", "array|false" },
	{ "getservbyname", "string $service, string $protocol", "int|false" },
	{ "getservbyport", "int $port, string $protocol", "string|false" },
	{ "getprotobyname", "string $protocol", "int|false" },
	{ "getprotobynumber", "int $protocol", "string|false" },
	{ "getimagesize", "string $filename, &$image_info = NULL", "array|false" },
	{ "getimagesizefromstring", "string $string, &$image_info = NULL", "array|false" },
	{ "getmygid", "", "int|false" },
	{ "getmypid", "", "int|false" },
	{ "getmyinode", "", "int|false" },
	{ "getlastmod", "", "int|false" },
	{ "getmyuid", "", "int|false" },
	{ "getopt", "string $short_options, array $long_options = [], &$rest_index = NULL", "array|false" },
	{ "getrandmax", "", "int" },
	{ "gettimeofday", "bool $as_float = false", "array|float" },
	{ "gettype", "mixed $value", "string" },
	{ "get_debug_type", "mixed $value", "string" },
	{ "gmdate", "string $format, ?int $timestamp = NULL", "string" },
	{ "gmmktime", "int $hour, ?int $minute = NULL, ?int $second = NULL, ?int $month = NULL, ?int $day = NULL, ?int $year = NULL", "int|false" },
	{ "hash", "string $algo, string $data, bool $binary = false, array $options = []", "string" },
	{ "hash_algos", "", "array" },
	{ "hash_equals", "string $known_string, string $user_string", "bool" },
	{ "hash_hmac", "string $algo, string $data, string $key, bool $binary = false", "string" },
	{ "hash_hmac_algos", "", "array" },
	{ "hash_init", "string $algo, int $flags = 0, string $key = \'\', array $options = []", "HashContext" },
	{ "hash_update", "HashContext $context, string $data", "true" },
	{ "hash_final", "HashContext $context, bool $binary = false", "string" },
	{ "hash_copy", "HashContext $context", "HashContext" },
	{ "hash_file", "string $algo, string $filename, bool $binary = false, array $options = []", "string|false" },
	{ "hash_hkdf", "string $algo, string $key, int $length = 0, string $info = \'\', string $salt = \'\'", "string" },
	{ "hash_pbkdf2", "string $algo, string $password, string $salt, int $iterations, int $length = 0, bool $binary = false, array $options = []", "string" },
	{ "hash_hmac_file", "string $algo, string $filename, string $key, bool $binary = false", "string|false" },
	{ "hash_update_file", "HashContext $context, string $filename, $stream_context = null", "bool" },
	{ "hash_update_stream", "HashContext $context, $stream, int $length = -1", "int" },
	{ "gregoriantojd", "int $month, int $day, int $year", "int" },
	{ "header", "string $header, bool $replace = true, int $response_code = 0", "void" },
	{ "header_register_callback", "callable $callback", "bool" },
	{ "header_remove", "?string $name = NULL", "void" },
	{ "headers_list", "", "array" },
	{ "headers_sent", "&$filename = NULL, &$line = NULL", "bool" },
	{ "hebrev", "string $string, int $max_chars_per_line = 0", "string" },
	{ "hexdec", "string $hex_string", "int|float" },
	{ "html_entity_decode", "string $string, int $flags = ENT_QUOTES | ENT_SUBSTITUTE | ENT_HTML401, ?string $encoding = NULL", "string" },
	{ "http_build_query", "object|array $data, string $numeric_prefix = '', ?string $arg_separator = null, int $encoding_type = PHP_QUERY_RFC1738", "string" },
	{ "htmlentities", "string $string, int $flags = ENT_QUOTES | ENT_SUBSTITUTE | ENT_HTML401, ?string $encoding = NULL, bool $double_encode = true", "string" },
	{ "htmlspecialchars", "string $string, int $flags = ENT_QUOTES | ENT_SUBSTITUTE | ENT_HTML401, ?string $encoding = NULL, bool $double_encode = true", "string" },
	{ "htmlspecialchars_decode", "string $string, int $flags = ENT_QUOTES | ENT_SUBSTITUTE | ENT_HTML401", "string" },
	{ "http_clear_last_response_headers", "", "void" },
	{ "http_get_last_response_headers", "", "?array" },
	{ "http_response_code", "int $response_code = 0", "int|bool" },
	{ "hypot", "float $x, float $y", "float" },
	{ "idate", "string $format, ?int $timestamp = NULL", "int|false" },
	{ "ignore_user_abort", "?bool $enable = NULL", "int" },
	{ "set_time_limit", "int $seconds", "bool" },
	{ "image_type_to_mime_type", "int $image_type", "string" },
	{ "image_type_to_extension", "int $image_type, bool $include_dot = true", "string|false" },
	{ "implode", "array|string $separator, ?array $array = NULL", "string" },
	{ "in_array", "mixed $needle, array $haystack, bool $strict = false", "bool" },
	{ "inet_ntop", "string $ip", "string|false" },
	{ "inet_pton", "string $ip", "string|false" },
	{ "intdiv", "int $num1, int $num2", "int" },
	{ "interface_exists", "string $interface, bool $autoload = true", "bool" },
	{ "trait_exists", "string $trait, bool $autoload = true", "bool" },
	{ "intval", "mixed $value, int $base = 10", "int" },
	{ "iptcembed", "string $iptc_data, string $filename, int $spool = 0", "string|bool" },
	{ "iptcparse", "string $iptc_block", "array|false" },
	{ "is_a", "mixed $object_or_class, string $class, bool $allow_string = false", "bool" },
	{ "is_array", "mixed $value", "bool" },
	{ "is_bool", "mixed $value", "bool" },
	{ "is_callable", "mixed $value, bool $syntax_only = false, &$callable_name = NULL", "bool" },
	{ "is_dir", "string $filename", "bool" },
	{ "is_uploaded_file", "string $filename", "bool" },
	{ "move_uploaded_file", "string $from, string $to", "bool" },
	{ "is_double", "mixed $value", "bool" },
	{ "is_executable", "string $filename", "bool" },
	{ "is_file", "string $filename", "bool" },
	{ "is_float", "mixed $value", "bool" },
	{ "is_int", "mixed $value", "bool" },
	{ "is_integer", "mixed $value", "bool" },
	{ "is_link", "string $filename", "bool" },
	{ "is_long", "mixed $value", "bool" },
	{ "is_null", "mixed $value", "bool" },
	{ "is_numeric", "mixed $value", "bool" },
	{ "is_object", "mixed $value", "bool" },
	{ "is_readable", "string $filename", "bool" },
	{ "is_resource", "mixed $value", "bool" },
	{ "is_scalar", "mixed $value", "bool" },
	{ "is_string", "mixed $value", "bool" },
	{ "is_subclass_of", "mixed $object_or_class, string $class, bool $allow_string = true", "bool" },
	{ "is_writable", "string $filename", "bool" },
	{ "is_writeable", "string $filename", "bool" },
	{ "iterator_apply", "Traversable $iterator, callable $callback, ?array $args = NULL", "int" },
	{ "iterator_count", "Traversable|array $iterator", "int" },
	{ "iterator_to_array", "Traversable|array $iterator, bool $preserve_keys = true", "array" },
	{ "jddayofweek", "int $julian_day, int $mode = CAL_DOW_DAYNO", "string|int" },
	{ "jdmonthname", "int $julian_day, int $mode", "string" },
	{ "jdtofrench", "int $julian_day", "string" },
	{ "jdtogregorian", "int $julian_day", "string" },
	{ "jdtojewish", "int $julian_day, bool $hebrew = false, int $flags = 0", "string" },
	{ "jdtojulian", "int $julian_day", "string" },
	{ "jdtounix", "int $julian_day", "int" },
	{ "jewishtojd", "int $month, int $day, int $year", "int" },
	{ "join", "array|string $separator, ?array $array = NULL", "string" },
	{ "juliantojd", "int $month, int $day, int $year", "int" },
	{ "json_decode", "string $json, ?bool $associative = NULL, int $depth = 512, int $flags = 0", "mixed" },
	{ "json_encode", "mixed $value, int $flags = 0, int $depth = 512", "string|false" },
	{ "json_last_error", "", "int" },
	{ "json_last_error_msg", "", "string" },
	{ "json_validate", "string $json, int $depth = 512, int $flags = 0", "bool" },
	{ "key", "object|array $array", "string|int|null" },
	{ "key_exists", "$key, array $array", "bool" },
	{ "krsort", "array &$array, int $flags = SORT_REGULAR", "true" },
	{ "ksort", "array &$array, int $flags = SORT_REGULAR", "true" },
	{ "lcfirst", "string $string", "string" },
	{ "lchgrp", "string $filename, string|int $group", "bool" },
	{ "lchown", "string $filename, string|int $user", "bool" },
	{ "levenshtein", "string $string1, string $string2, int $insertion_cost = 1, int $replacement_cost = 1, int $deletion_cost = 1", "int" },
	{ "link", "string $target, string $link", "bool" },
	{ "localtime", "?int $timestamp = NULL, bool $associative = false", "array" },
	{ "log", "float $num, float $base = M_E", "float" },
	{ "log10", "float $num", "float" },
	{ "log1p", "float $num", "float" },
	{ "lstat", "string $filename", "array|false" },
	{ "ltrim", "string $string, string $characters = \" \\n\\r\\t\\v\\x00\"", "string" },
	{ "max", "mixed $value, mixed ...$values = ?", "mixed" },
	{ "mb_chr", "int $codepoint, ?string $encoding = NULL", "string|false" },
	{ "mb_convert_encoding", "array|string $string, string $to_encoding, array|string|null $from_encoding = NULL", "array|string|false" },
	{ "mb_convert_variables", "string $to_encoding, array|string $from_encoding, mixed &$var, mixed &...$vars = ?", "string|false" },
	{ "mb_decode_mimeheader", "string $string", "string" },
	{ "mb_convert_kana", "string $string, string $mode = \"KV\", ?string $encoding = null", "string" },
	{ "mb_output_handler", "string $string, int $status", "string" },
	{ "mb_send_mail", "string $to, string $subject, string $message, array|string $additional_headers = [], ?string $additional_params = null", "bool" },
	{ "mb_encode_mimeheader", "string $string, ?string $charset = null, ?string $transfer_encoding = null, string $newline = \"\\r\\n\", int $indent = 0", "string" },
	{ "mb_ord", "string $string, ?string $encoding = NULL", "int|false" },
	{ "mb_ltrim", "string $string, ?string $characters = null, ?string $encoding = null", "string" },
	{ "mb_rtrim", "string $string, ?string $characters = null, ?string $encoding = null", "string" },
	{ "mb_lcfirst", "string $string, ?string $encoding = null", "string" },
	{ "mb_strtolower", "string $string, ?string $encoding = NULL", "string" },
	{ "mb_strtoupper", "string $string, ?string $encoding = NULL", "string" },
	{ "mb_encode_numericentity", "string $string, array $map, ?string $encoding = NULL, bool $hex = false", "string" },
	{ "mb_preferred_mime_name", "string $encoding", "string|false" },
	{ "mb_language", "?string $language = null", "string|bool" },
	{ "mb_parse_str", "string $string, &$result", "bool" },
	{ "mb_http_input", "?string $type = null", "array|string|false" },
	{ "mb_http_output", "?string $encoding = null", "string|bool" },
	{ "mb_decode_numericentity", "string $string, array $map, ?string $encoding = NULL", "string" },
	{ "mb_trim", "string $string, ?string $characters = null, ?string $encoding = null", "string" },
	{ "mb_ucfirst", "string $string, ?string $encoding = null", "string" },
	{ "iconv", "string $from_encoding, string $to_encoding, string $string", "string|false" },
	{ "iconv_strlen", "string $string, ?string $encoding = NULL", "int|false" },
	{ "iconv_substr", "string $string, int $offset, ?int $length = NULL, ?string $encoding = NULL", "string|false" },
	{ "iconv_strpos", "string $haystack, string $needle, int $offset = 0, ?string $encoding = NULL", "int|false" },
	{ "iconv_strrpos", "string $haystack, string $needle, ?string $encoding = NULL", "int|false" },
	{ "iconv_get_encoding", "string $type = \"all\"", "array|string|false" },
	{ "iconv_mime_encode", "string $field_name, string $field_value, array $options = []", "string|false" },
	{ "iconv_mime_decode", "string $string, int $mode = 0, ?string $encoding = NULL", "string|false" },
	{ "iconv_mime_decode_headers", "string $headers, int $mode = 0, ?string $encoding = NULL", "array|false" },
	{ "md5", "string $string, bool $binary = false", "string" },
	{ "md5_file", "string $filename, bool $binary = false", "string|false" },
	{ "metaphone", "string $string, int $max_phonemes = 0", "string" },
	{ "method_exists", "$object_or_class, string $method", "bool" },
	{ "memory_get_peak_usage", "bool $real_usage = false", "int" },
	{ "memory_get_usage", "bool $real_usage = false", "int" },
	{ "microtime", "bool $as_float = false", "string|float" },
	{ "min", "mixed $value, mixed ...$values = ?", "mixed" },
	{ "mkdir", "string $directory, int $permissions = 0777, bool $recursive = false, $context = NULL", "bool" },
	{ "mktime", "int $hour, ?int $minute = NULL, ?int $second = NULL, ?int $month = NULL, ?int $day = NULL, ?int $year = NULL", "int|false" },
	{ "mt_getrandmax", "", "int" },
	{ "mt_rand", "int $min = ?, int $max = ?", "int" },
	{ "mt_srand", "?int $seed = NULL, int $mode = MT_RAND_MT19937", "void" },
	{ "natcasesort", "array &$array", "true" },
	{ "natsort", "array &$array", "true" },
	{ "net_get_interfaces", "", "array|false" },
	{ "next", "object|array &$array", "mixed" },
	{ "nl2br", "string $string, bool $use_xhtml = true", "string" },
	{ "number_format", "float $num, int $decimals = 0, ?string $decimal_separator = '.', ?string $thousands_separator = ','", "string" },
	{ "ob_clean", "", "bool" },
	{ "ob_end_clean", "", "bool" },
	{ "ob_end_flush", "", "bool" },
	{ "ob_flush", "", "bool" },
	{ "ob_get_clean", "", "string|false" },
	{ "ob_get_contents", "", "string|false" },
	{ "ob_get_flush", "", "string|false" },
	{ "ob_get_length", "", "int|false" },
	{ "ob_get_level", "", "int" },
	{ "ob_get_status", "bool $full_status = false", "array" },
	{ "ob_implicit_flush", "bool $enable = true", "void" },
	{ "ob_list_handlers", "", "array" },
	{ "ob_start", "$callback = NULL, int $chunk_size = 0, int $flags = PHP_OUTPUT_HANDLER_STDFLAGS", "bool" },
	{ "octdec", "string $octal_string", "int|float" },
	{ "opendir", "string $directory, $context = NULL", "" },
	{ "ord", "string $character", "int" },
	{ "pack", "string $format, mixed ...$values = ?", "string" },
	{ "sscanf", "string $string, string $format, mixed &...$vars = ?", "array|int|null" },
	{ "fscanf", "$stream, string $format, mixed &...$vars = ?", "array|int|false|null" },
	{ "unpack", "string $format, string $string, int $offset = 0", "array|false" },
	{ "parse_ini_file", "string $filename, bool $process_sections = false, int $scanner_mode = INI_SCANNER_NORMAL", "array|false" },
	{ "parse_ini_string", "string $ini_string, bool $process_sections = false, int $scanner_mode = INI_SCANNER_NORMAL", "array|false" },
	{ "parse_str", "string $string, &$result", "void" },
	{ "parse_url", "string $url, int $component = -1", "array|string|int|false|null" },
	{ "crypt", "string $string, string $salt", "string" },
	{ "password_algos", "", "array" },
	{ "password_get_info", "string $hash", "array" },
	{ "password_hash", "string $password, string|int|null $algo, array $options = []", "string" },
	{ "password_needs_rehash", "string $hash, string|int|null $algo, array $options = []", "bool" },
	{ "password_verify", "string $password, string $hash", "bool" },
	{ "passthru", "string $command, &$result_code = NULL", "?false" },
	{ "pathinfo", "string $path, int $flags = PATHINFO_ALL", "array|string" },
	{ "pclose", "$handle", "int" },
	{ "php_sapi_name", "", "string|false" },
	{ "php_ini_loaded_file", "", "string|false" },
	{ "php_ini_scanned_files", "", "string|false" },
	{ "php_uname", "string $mode = 'a'", "string" },
	/* php spells this default `INFO_ALL`, and this engine spells the NUMBER: the
	 * INFO_* family has no consumer here, since phpinfo() ignores $flags and
	 * prints the whole page whatever it is given. The names ship with the
	 * section filter or not at all (recorded). */
	{ "phpinfo", "int $flags = INFO_ALL", "true" },
	{ "phpversion", "?string $extension = NULL", "string|false" },
	{ "pi", "", "float" },
	{ "popen", "string $command, string $mode", "" },
	{ "dl", "string $extension_filename", "bool" },
	{ "realpath_cache_get", "", "array" },
	{ "realpath_cache_size", "", "int" },
	{ "mail", "string $to, string $subject, string $message, array|string $additional_headers = [], string $additional_params = \"\"", "bool" },
	{ "pos", "object|array $array", "mixed" },
	{ "pow", "mixed $num, mixed $exponent", "object|int|float" },
	{ "preg_last_error", "", "int" },
	{ "preg_last_error_msg", "", "string" },
	{ "fsockopen", "string $hostname, int $port = -1, &$error_code = NULL, &$error_message = NULL, ?float $timeout = NULL", "" },
	{ "pfsockopen", "string $hostname, int $port = -1, &$error_code = NULL, &$error_message = NULL, ?float $timeout = NULL", "" },
	{ "stream_socket_client", "string $address, &$error_code = NULL, &$error_message = NULL, ?float $timeout = NULL, int $flags = STREAM_CLIENT_CONNECT, $context = NULL", "" },
	{ "stream_socket_enable_crypto", "$stream, bool $enable, ?int $crypto_method = NULL, $session_stream = NULL", "int|bool" },
	{ "stream_socket_server", "string $address, &$error_code = NULL, &$error_message = NULL, int $flags = STREAM_SERVER_BIND | STREAM_SERVER_LISTEN, $context = NULL", "" },
	{ "stream_socket_accept", "$socket, ?float $timeout = NULL, &$peer_name = NULL", "" },
	{ "stream_socket_get_name", "$socket, bool $remote", "string|false" },
	{ "stream_socket_pair", "int $domain, int $type, int $protocol", "array|false" },
	{ "stream_isatty", "$stream", "bool" },
	{ "stream_socket_shutdown", "$stream, int $mode", "bool" },
	{ "stream_socket_recvfrom", "$socket, int $length, int $flags = 0, &$address = NULL", "string|false" },
	{ "stream_socket_sendto", "$socket, string $data, int $flags = 0, string $address = ''", "int|false" },
	{ "preg_filter", "array|string $pattern, array|string $replacement, array|string $subject, int $limit = -1, &$count = NULL", "array|string|null" },
	{ "preg_grep", "string $pattern, array $array, int $flags = 0", "array|false" },
	{ "preg_match", "string $pattern, string $subject, &$matches = NULL, int $flags = 0, int $offset = 0", "int|false" },
	{ "preg_match_all", "string $pattern, string $subject, &$matches = NULL, int $flags = 0, int $offset = 0", "int|false" },
	{ "preg_quote", "string $str, ?string $delimiter = NULL", "string" },
	{ "preg_replace", "array|string $pattern, array|string $replacement, array|string $subject, int $limit = -1, &$count = NULL", "array|string|null" },
	{ "preg_replace_callback", "array|string $pattern, callable $callback, array|string $subject, int $limit = -1, &$count = NULL, int $flags = 0", "array|string|null" },
	{ "preg_replace_callback_array", "array $pattern, array|string $subject, int $limit = -1, &$count = NULL, int $flags = 0", "array|string|null" },
	{ "preg_split", "string $pattern, string $subject, int $limit = -1, int $flags = 0", "array|false" },
	{ "prev", "object|array &$array", "mixed" },
	{ "print_r", "mixed $value, bool $return = false", "string|true" },
	{ "printf", "string $format, mixed ...$values = ?", "int" },
	{ "property_exists", "$object_or_class, string $property", "bool" },
	{ "putenv", "string $assignment", "bool" },
	{ "quoted_printable_decode", "string $string", "string" },
	{ "quoted_printable_encode", "string $string", "string" },
	{ "quotemeta", "string $string", "string" },
	{ "rad2deg", "float $num", "float" },
	{ "rand", "int $min = ?, int $max = ?", "int" },
	{ "random_bytes", "int $length", "string" },
	{ "random_int", "int $min, int $max", "int" },
	{ "range", "string|int|float $start, string|int|float $end, int|float $step = 1", "array" },
	{ "rawurldecode", "string $string", "string" },
	{ "rawurlencode", "string $string", "string" },
	{ "readdir", "$dir_handle = NULL", "string|false" },
	{ "readfile", "string $filename, bool $use_include_path = false, $context = NULL", "int|false" },
	{ "readlink", "string $path", "string|false" },
	{ "linkinfo", "string $path", "int|false" },
	{ "realpath", "string $path", "string|false" },
	{ "stream_resolve_include_path", "string $filename", "string|false" },
	{ "register_shutdown_function", "callable $callback, mixed ...$args = ?", "void" },
	{ "register_tick_function", "callable $callback, mixed ...$args = ?", "bool" },
	{ "unregister_tick_function", "callable $callback", "void" },
	{ "rename", "string $from, string $to, $context = NULL", "bool" },
	{ "reset", "object|array &$array", "mixed" },
	{ "restore_error_handler", "", "true" },
	{ "restore_exception_handler", "", "true" },
	{ "rewind", "$stream", "bool" },
	{ "rewinddir", "$dir_handle = NULL", "void" },
	{ "rmdir", "string $directory, $context = NULL", "bool" },
	{ "round", "int|float $num, int $precision = 0, RoundingMode|int $mode = RoundingMode::HalfAwayFromZero", "float" },
	{ "rsort", "array &$array, int $flags = SORT_REGULAR", "true" },
	{ "rtrim", "string $string, string $characters = \" \\n\\r\\t\\v\\x00\"", "string" },
	{ "serialize", "mixed $value", "string" },
	{ "set_error_handler", "?callable $callback, int $error_levels = E_ALL", "" },
	{ "set_exception_handler", "?callable $callback", "" },
	{ "get_error_handler", "", "?callable" },
	{ "get_exception_handler", "", "?callable" },
	{ "hrtime", "bool $as_number = false", "array|int|float|false" },
	{ "getrusage", "int $mode = 0", "array|false" },
	/* php's own row is `int $category, mixed ...$rest` with a MINIMUM of two, so
	 * `setlocale(LC_ALL)` is its ArgumentCountError and not a query. */
	{ "setlocale", "int $category, $locales, ...$rest", "string|false" },
	{ "localeconv", "", "array" },
	{ "mb_check_encoding", "array|string|null $value = NULL, ?string $encoding = NULL", "bool" },
	{ "mb_get_info", "string $type = \"all\"", "array|string|int|false|null" },
	{ "mb_convert_case", "string $string, int $mode, ?string $encoding = NULL", "string" },
	{ "mb_detect_encoding", "string $string, array|string|null $encodings = NULL, bool $strict = false", "string|false" },
	{ "mb_detect_order", "array|string|null $encoding = NULL", "array|bool" },
	{ "mb_list_encodings", "", "array" },
	{ "mb_encoding_aliases", "string $encoding", "array" },
	{ "mb_internal_encoding", "?string $encoding = NULL", "string|bool" },
	{ "mb_scrub", "string $string, ?string $encoding = null", "string" },
	{ "mb_substitute_character", "string|int|null $substitute_character = null", "string|int|bool" },
	{ "mb_str_split", "string $string, int $length = 1, ?string $encoding = NULL", "array" },
	{ "mb_stripos", "string $haystack, string $needle, int $offset = 0, ?string $encoding = NULL", "int|false" },
	{ "mb_strlen", "string $string, ?string $encoding = NULL", "int" },
	{ "mb_ereg", "string $pattern, string $string, &$matches = NULL", "bool" },
	{ "mb_eregi", "string $pattern, string $string, &$matches = NULL", "bool" },
	{ "mb_ereg_match", "string $pattern, string $string, ?string $options = null", "bool" },
	{ "mb_ereg_replace", "string $pattern, string $replacement, string $string, ?string $options = null", "string|false|null" },
	{ "mb_eregi_replace", "string $pattern, string $replacement, string $string, ?string $options = null", "string|false|null" },
	{ "mb_ereg_replace_callback", "string $pattern, callable $callback, string $string, ?string $options = null", "string|false|null" },
	{ "mb_split", "string $pattern, string $string, int $limit = -1", "array|false" },
	{ "mb_ereg_search_init", "string $string, ?string $pattern = null, ?string $options = null", "bool" },
	{ "mb_ereg_search", "?string $pattern = null, ?string $options = null", "bool" },
	{ "mb_ereg_search_pos", "?string $pattern = null, ?string $options = null", "array|false" },
	{ "mb_ereg_search_regs", "?string $pattern = null, ?string $options = null", "array|false" },
	{ "mb_ereg_search_getregs", "", "array|false" },
	{ "mb_ereg_search_getpos", "", "int" },
	{ "mb_ereg_search_setpos", "int $offset", "bool" },
	{ "mb_regex_encoding", "?string $encoding = null", "string|bool" },
	{ "mb_regex_set_options", "?string $options = null", "string" },
	{ "mb_strpos", "string $haystack, string $needle, int $offset = 0, ?string $encoding = NULL", "int|false" },
	{ "mb_str_pad", "string $string, int $length, string $pad_string = \" \", int $pad_type = STR_PAD_RIGHT, ?string $encoding = null", "string" },
	{ "mb_strcut", "string $string, int $start, ?int $length = null, ?string $encoding = null", "string" },
	{ "mb_strimwidth", "string $string, int $start, int $width, string $trim_marker = \"\", ?string $encoding = null", "string" },
	{ "mb_strrchr", "string $haystack, string $needle, bool $before_needle = false, ?string $encoding = null", "string|false" },
	{ "mb_strrichr", "string $haystack, string $needle, bool $before_needle = false, ?string $encoding = null", "string|false" },
	{ "mb_strripos", "string $haystack, string $needle, int $offset = 0, ?string $encoding = null", "int|false" },
	{ "mb_strrpos", "string $haystack, string $needle, int $offset = 0, ?string $encoding = NULL", "int|false" },
	{ "mb_stristr", "string $haystack, string $needle, bool $before_needle = false, ?string $encoding = null", "string|false" },
	{ "mb_strstr", "string $haystack, string $needle, bool $before_needle = false, ?string $encoding = null", "string|false" },
	{ "mb_substr_count", "string $haystack, string $needle, ?string $encoding = null", "int" },
	{ "mb_strwidth", "string $string, ?string $encoding = NULL", "int" },
	{ "mb_substr", "string $string, int $start, ?int $length = NULL, ?string $encoding = NULL", "string" },
	{ "memory_reset_peak_usage", "", "void" },
	{ "proc_close", "$process", "int" },
	{ "proc_get_status", "$process", "array" },
	{ "proc_nice", "int $priority", "bool" },
	{ "proc_open", "array|string $command, array $descriptor_spec, &$pipes, ?string $cwd = NULL, ?array $env_vars = NULL, ?array $options = NULL", "" },
	{ "proc_terminate", "$process, int $signal = 15", "bool" },
	{ "set_include_path", "string $include_path", "string|false" },
	{ "setcookie", "string $name, string $value = '', array|int $expires_or_options = 0, string $path = '', string $domain = '', bool $secure = false, bool $httponly = false", "bool" },
	{ "setrawcookie", "string $name, string $value = '', array|int $expires_or_options = 0, string $path = '', string $domain = '', bool $secure = false, bool $httponly = false", "bool" },
	{ "settype", "mixed &$var, string $type", "bool" },
	{ "sha1", "string $string, bool $binary = false", "string" },
	{ "sha1_file", "string $filename, bool $binary = false", "string|false" },
	{ "shell_exec", "string $command", "string|false|null" },
	{ "shuffle", "array &$array", "true" },
	{ "similar_text", "string $string1, string $string2, &$percent = NULL", "int" },
	{ "sin", "float $num", "float" },
	{ "sinh", "float $num", "float" },
	{ "sizeof", "Countable|array $value, int $mode = COUNT_NORMAL", "int" },
	{ "sleep", "int $seconds", "int" },
	{ "sort", "array &$array, int $flags = SORT_REGULAR", "true" },
	{ "soundex", "string $string", "string" },
	{ "spl_autoload", "string $class, ?string $file_extensions = NULL", "void" },
	{ "spl_autoload_call", "string $class", "void" },
	{ "spl_autoload_extensions", "?string $file_extensions = NULL", "string" },
	{ "spl_autoload_functions", "", "array" },
	{ "spl_autoload_register", "?callable $callback = NULL, bool $throw = true, bool $prepend = false", "bool" },
	{ "spl_autoload_unregister", "callable $callback", "bool" },
	{ "spl_classes", "", "array" },
	{ "spl_object_hash", "object $object", "string" },
	{ "spl_object_id", "object $object", "int" },
	{ "sprintf", "string $format, mixed ...$values = ?", "string" },
	{ "sqrt", "float $num", "float" },
	{ "srand", "?int $seed = NULL, int $mode = MT_RAND_MT19937", "void" },
	{ "stat", "string $filename", "array|false" },
	{ "str_contains", "string $haystack, string $needle", "bool" },
	{ "str_ends_with", "string $haystack, string $needle", "bool" },
	{ "str_getcsv", "string $string, string $separator = ',', string $enclosure = '\"', string $escape = '\\\\'", "array" },
	{ "str_ireplace", "array|string $search, array|string $replace, array|string $subject, &$count = NULL", "array|string" },
	{ "str_pad", "string $string, int $length, string $pad_string = ' ', int $pad_type = STR_PAD_RIGHT", "string" },
	{ "str_repeat", "string $string, int $times", "string" },
	{ "str_replace", "array|string $search, array|string $replace, array|string $subject, &$count = NULL", "array|string" },
	{ "str_rot13", "string $string", "string" },
	{ "str_shuffle", "string $string", "string" },
	{ "str_split", "string $string, int $length = 1", "array" },
	{ "str_starts_with", "string $haystack, string $needle", "bool" },
	{ "str_word_count", "string $string, int $format = 0, ?string $characters = NULL", "array|int" },
	{ "strcasecmp", "string $string1, string $string2", "int" },
	{ "strchr", "string $haystack, string $needle, bool $before_needle = false", "string|false" },
	{ "strcmp", "string $string1, string $string2", "int" },
	{ "strnatcasecmp", "string $string1, string $string2", "int" },
	{ "strnatcmp", "string $string1, string $string2", "int" },
	{ "nl_langinfo", "int $item", "string|false" },
	{ "strcoll", "string $string1, string $string2", "int" },
	{ "strcspn", "string $string, string $characters, int $offset = 0, ?int $length = NULL", "int" },
	{ "stream_context_create", "?array $options = NULL, ?array $params = NULL", "" },
	{ "stream_context_get_options", "$stream_or_context", "array" },
	/* php's argument #2 is `array|string $wrapper_or_options` and the array form
	 * — the two-argument spelling — is DEPRECATED in 8.3; the scope policy refuses what php
	 * deprecates, so this row declares the string and the whole-array form is
	 * spelled stream_context_set_options(). The NAME stays php's: a named-argument
	 * call of the four-argument form says `wrapper_or_options:`. */
	{ "stream_context_set_option", "$context, string $wrapper_or_options, string $option_name, mixed $value", "true" },
	{ "stream_context_set_options", "$context, array $options", "true" },
	{ "stream_context_get_params", "$context", "array" },
	{ "stream_context_set_params", "$context, array $params", "true" },
	{ "stream_context_get_default", "?array $options = NULL", "" },
	{ "stream_context_set_default", "array $options", "" },
	{ "stream_get_contents", "$stream, ?int $length = NULL, int $offset = -1", "string|false" },
	{ "stream_get_line", "$stream, int $length, string $ending = ''", "string|false" },
	{ "socket_get_status", "$stream", "array" },
	{ "stream_get_meta_data", "$stream", "array" },
	{ "stream_copy_to_stream", "$from, $to, ?int $length = NULL, int $offset = 0", "int|false" },
	{ "stream_get_transports", "", "array" },
	{ "stream_is_local", "$stream", "bool" },
	{ "stream_select", "?array &$read, ?array &$write, ?array &$except, ?int $seconds, ?int $microseconds = NULL", "int|false" },
	{ "stream_set_blocking", "$stream, bool $enable", "bool" },
	{ "socket_set_blocking", "$stream, bool $enable", "bool" },
	{ "stream_set_chunk_size", "$stream, int $size", "int" },
	{ "stream_set_read_buffer", "$stream, int $size", "int" },
	{ "stream_set_timeout", "$stream, int $seconds, int $microseconds = 0", "bool" },
	{ "socket_set_timeout", "$stream, int $seconds, int $microseconds = 0", "bool" },
	{ "stream_set_write_buffer", "$stream, int $size", "int" },
	{ "set_file_buffer", "$stream, int $size", "int" },
	{ "stream_supports_lock", "$stream", "bool" },
	{ "stream_get_wrappers", "", "array" },
	{ "stream_get_filters", "", "array" },
	{ "stream_filter_append", "$stream, string $filter_name, int $mode = 0, mixed $params = ?", "" },
	{ "stream_filter_prepend", "$stream, string $filter_name, int $mode = 0, mixed $params = ?", "" },
	{ "stream_filter_remove", "$stream_filter", "bool" },
	{ "stream_filter_register", "string $filter_name, string $class", "bool" },
	{ "stream_bucket_make_writeable", "$brigade", "?StreamBucket" },
	{ "stream_bucket_append", "$brigade, StreamBucket $bucket", "void" },
	{ "stream_bucket_prepend", "$brigade, StreamBucket $bucket", "void" },
	{ "stream_bucket_new", "$stream, string $buffer", "StreamBucket" },
	{ "stream_register_wrapper", "string $protocol, string $class, int $flags = 0", "bool" },
	{ "stream_wrapper_register", "string $protocol, string $class, int $flags = 0", "bool" },
	{ "stream_wrapper_unregister", "string $protocol", "bool" },
	{ "stream_wrapper_restore", "string $protocol", "bool" },
	{ "strip_tags", "string $string, array|string|null $allowed_tags = NULL", "string" },
	{ "stripcslashes", "string $string", "string" },
	{ "stripos", "string $haystack, string $needle, int $offset = 0", "int|false" },
	{ "stripslashes", "string $string", "string" },
	{ "stristr", "string $haystack, string $needle, bool $before_needle = false", "string|false" },
	{ "strlen", "string $string", "int" },
	{ "strncasecmp", "string $string1, string $string2, int $length", "int" },
	{ "strncmp", "string $string1, string $string2, int $length", "int" },
	{ "strpbrk", "string $string, string $characters", "string|false" },
	{ "strpos", "string $haystack, string $needle, int $offset = 0", "int|false" },
	{ "strrchr", "string $haystack, string $needle, bool $before_needle = false", "string|false" },
	{ "strrev", "string $string", "string" },
	{ "strripos", "string $haystack, string $needle, int $offset = 0", "int|false" },
	{ "strrpos", "string $haystack, string $needle, int $offset = 0", "int|false" },
	{ "strspn", "string $string, string $characters, int $offset = 0, ?int $length = NULL", "int" },
	{ "strstr", "string $haystack, string $needle, bool $before_needle = false", "string|false" },
	{ "strtok", "string $string, ?string $token = NULL", "string|false" },
	{ "strtolower", "string $string", "string" },
	{ "strtotime", "string $datetime, ?int $baseTimestamp = NULL", "int|false" },
	{ "strtoupper", "string $string", "string" },
	{ "strtr", "string $string, array|string $from, ?string $to = NULL", "string" },
	{ "strval", "mixed $value", "string" },
	{ "substr", "string $string, int $offset, ?int $length = NULL", "string" },
	{ "substr_compare", "string $haystack, string $needle, int $offset, ?int $length = NULL, bool $case_insensitive = false", "int" },
	{ "substr_count", "string $haystack, string $needle, int $offset = 0, ?int $length = NULL", "int" },
	{ "substr_replace", "array|string $string, array|string $replace, array|int $offset, array|int|null $length = NULL", "array|string" },
	{ "symlink", "string $target, string $link", "bool" },
	{ "sys_get_temp_dir", "", "string" },
	{ "sys_getloadavg", "", "array|false" },
	{ "system", "string $command, &$result_code = NULL", "string|false" },
	{ "tan", "float $num", "float" },
	{ "tanh", "float $num", "float" },
	{ "time", "", "int" },
	{ "token_get_all", "string $code, int $flags = 0", "array" },
	{ "php_strip_whitespace", "string $filename", "string" },
	{ "highlight_string", "string $string, bool $return = false", "string|true" },
	{ "highlight_file", "string $filename, bool $return = false", "string|bool" },
	{ "show_source", "string $filename, bool $return = false", "string|bool" },
	{ "token_name", "int $id", "string" },
	{ "glob", "string $pattern, int $flags = 0", "array|false" },
	{ "cli_set_process_title", "string $title", "bool" },
	{ "cli_get_process_title", "", "?string" },
	{ "tempnam", "string $directory, string $prefix", "string|false" },
	{ "tmpfile", "", "" },
	{ "touch", "string $filename, ?int $mtime = NULL, ?int $atime = NULL", "bool" },
	{ "trigger_error", "string $message, int $error_level = E_USER_NOTICE", "true" },
	{ "trim", "string $string, string $characters = \" \\n\\r\\t\\v\\x00\"", "string" },
	{ "uasort", "array &$array, callable $callback", "true" },
	{ "ucfirst", "string $string", "string" },
	{ "ucwords", "string $string, string $separators = \" \\t\\r\\n\\f\\v\"", "string" },
	{ "uksort", "array &$array, callable $callback", "true" },
	{ "umask", "?int $mask = NULL", "int" },
	{ "uniqid", "string $prefix = '', bool $more_entropy = false", "string" },
	{ "unixtojd", "?int $timestamp = NULL", "int|false" },
	{ "unlink", "string $filename, $context = NULL", "bool" },
	{ "unserialize", "string $data, array $options = []", "mixed" },
	{ "urldecode", "string $string", "string" },
	{ "urlencode", "string $string", "string" },
	{ "user_error", "string $message, int $error_level = E_USER_NOTICE", "true" },
	{ "usleep", "int $microseconds", "void" },
	{ "time_nanosleep", "int $seconds, int $nanoseconds", "array|bool" },
	{ "time_sleep_until", "float $timestamp", "bool" },
	{ "usort", "array &$array, callable $callback", "true" },
	{ "var_dump", "mixed $value, mixed ...$values = ?", "void" },
	{ "var_export", "mixed $value, bool $return = false", "?string" },
	{ "version_compare", "string $version1, string $version2, ?string $operator = null", "int|bool" },
	/* Both typed parameters stand aside for the same reason as fprintf's: php
	 * refuses $stream before either of them. */
	{ "vfprintf", "$stream, ~string $format, ~array $values", "int" },
	{ "vprintf", "string $format, array $values", "int" },
	{ "vsprintf", "string $format, array $values", "string" },
	{ "wordwrap", "string $string, int $width = 75, string $break = \"\\n\", bool $cut_long_words = false", "string" },
	{ "zip_close", "$zip", "void" },
	{ "zip_entry_close", "$zip_entry", "bool" },
	{ "zip_entry_compressedsize", "$zip_entry", "int|false" },
	{ "zip_entry_compressionmethod", "$zip_entry", "string|false" },
	{ "zip_entry_filesize", "$zip_entry", "int|false" },
	{ "zip_entry_name", "$zip_entry", "string|false" },
	{ "zip_entry_open", "$zip_dp, $zip_entry, string $mode = 'rb'", "bool" },
	{ "zip_entry_read", "$zip_entry, int $len = 1024", "string|false" },
	{ "zip_open", "string $filename", "" },
	{ "zip_read", "$zip", "" },
};
/*
 * Stamp the signature strings onto the registered host functions.
 * Runs once at PH7_VmMakeReady, after the builtins are registered.
 */
/*
 * Derive the minimum arity from a builtin's declared signature: a parameter is
 * optional when it carries a default ("int $length = 76") or is variadic
 * ("...$rest"), so the minimum is the count of the parameters that are neither,
 * and the ZPP wording is "at least" as soon as one optional/variadic exists.
 *
 * This makes aBuiltinSig[] the single source of truth for arity — the curated
 * aBuiltinArity[] table above stays as an OVERRIDE for the handful of builtins
 * php reports differently from their own signature (e.g. strtr(), whose 3-arg
 * form still reports "expects exactly 2", and the array_udiff() family, whose
 * variadic tail hides a second required argument). Verified against php 8.5.7
 * for all 462 signed builtins: 458 derive exactly, 4 are overridden.
 */
/*
 * A DEFAULT can contain the parameter separator: php declares
 * `string $separator = ','` and `string $enclosure = '"'`. Every scan of a
 * signature therefore has to step over a quoted run, or the comma inside one
 * splits the parameter in two — which is how fgetcsv()/fputcsv()/str_getcsv()
 * came to count SIX parameters and accept a fifth argument php refuses.
 * Answers the position of the closing quote (or of the NUL when the run is
 * unterminated); the caller advances past it.
 */
static const char *VmSigSkipQuoted(const char *zCur)
{
	char c = zCur[0];
	if( c != '\'' && c != '"' ){
		return zCur;
	}
	for( zCur++ ; zCur[0] ; zCur++ ){
		if( zCur[0] == '\\' && zCur[1] ){
			zCur++;
			continue;
		}
		if( zCur[0] == c ){
			break;
		}
	}
	return zCur;
}
PH7_PRIVATE void VmDeriveArityFromSig(const char *zSig,sxi16 *pnMin,sxu8 *pbAtLeast,sxi16 *pnMax,sxu8 *pbHasMax)
{
	const char *zCur = zSig;
	int nMin = 0, bAtLeast = 0, bSeen = 0, bOptional = 0;
	int nTotal = 0, bVariadic = 0;
	for(;;){
		if( zCur[0] == '\'' || zCur[0] == '"' ){
			bSeen = 1;
			zCur = VmSigSkipQuoted(zCur);
			if( zCur[0] != '\0' ){
				zCur++;
			}
			continue;
		}
		if( zCur[0] == '\0' || zCur[0] == ',' ){
			if( bSeen ){
				nTotal++;
				if( bOptional ){
					bAtLeast = 1;
				}else{
					nMin++;
				}
			}
			if( zCur[0] == '\0' ){
				break;
			}
			bSeen = bOptional = 0;
			zCur++;
			continue;
		}
		if( zCur[0] != ' ' ){
			bSeen = 1;
		}
		if( zCur[0] == '=' || (zCur[0] == '.' && zCur[1] == '.' && zCur[2] == '.') ){
			bOptional = 1;
		}
		if( zCur[0] == '.' && zCur[1] == '.' && zCur[2] == '.' ){
			bVariadic = 1;
		}
		zCur++;
	}
	*pnMin = (sxi16)nMin;
	*pbAtLeast = (sxu8)bAtLeast;
	/* php enforces a MAXIMUM too ("expects at most 1 argument, 2 given"); a
	 * variadic tail means there is none. The parameter COUNT is the maximum,
	 * whether or not the parameters carry defaults. */
	*pnMax = (sxi16)nTotal;
	*pbHasMax = (sxu8)(bVariadic ? 0 : 1);
}
/*
 * Does the declared type list (e.g. "array|string", "?int", "callable") contain
 * the given token? Compares against each '|'-separated alternative, ignoring a
 * leading nullable '?'.
 */
static int VmSigTypeHas(const char *zType,int nType,const char *zTok)
{
	int nTok = (int)SyStrlen(zTok);
	int i = 0;
	if( zType[0] == '?' ){
		zType++;
		nType--;
	}
	while( i < nType ){
		int j = i;
		while( j < nType && zType[j] != '|' ){
			j++;
		}
		if( j - i == nTok && SyMemcmp(&zType[i],zTok,(sxu32)nTok) == 0 ){
			return 1;
		}
		i = j + 1;
	}
	return 0;
}
/*
 * Is EVERY arm of the declared type list `array` (a bare `array`, or `?array`,
 * or the `array|null` union that spells the same thing)? Such a parameter has
 * no arm a scalar can satisfy, and php refuses one outright.
 *
 * The screen used to exempt any type list carrying an `array` arm, union or
 * not, for a wording reason: php's `array|object` parameters come from ONE ZPP
 * macro (Z_PARAM_ARRAY_OR_OBJECT) that names only "array" in the refusal, so
 * the declared type is not the text php prints. That ambiguity does not exist
 * for a parameter typed exactly `array` -- there is one arm and php prints it.
 */
static int VmSigTypeIsArrayOnly(const char *zType,int nType)
{
	int i = 0, bArray = 0;
	if( zType[0] == '?' ){
		zType++;
		nType--;
	}
	while( i < nType ){
		int j = i;
		while( j < nType && zType[j] != '|' ){
			j++;
		}
		if( j > i ){
			if( j - i == (int)sizeof("array")-1
			 && SyMemcmp(&zType[i],"array",sizeof("array")-1) == 0 ){
				bArray = 1;
			}else if( !(j - i == (int)sizeof("null")-1
			         && SyMemcmp(&zType[i],"null",sizeof("null")-1) == 0) ){
				return 0;
			}
		}
		i = j + 1;
	}
	return bArray;
}
/*
 * Does the declared type list name a CLASS (anything that is not one of php's
 * builtin type keywords)? A class-typed parameter accepts an object, so it must
 * not be rejected by the array/object/resource screen below.
 */
/* Is this one arm of a declared type a BUILTIN type name rather than a class? */
static int VmSigArmIsBuiltinType(const char *zArm,int nArm)
{
	static const char *azBuiltin[] = {
		"int","float","string","bool","array","object","callable","iterable",
		"mixed","null","void","resource","false","true","never","self","static"
	};
	int k;
	for( k = 0 ; k < (int)SX_ARRAYSIZE(azBuiltin) ; ++k ){
		int nB = (int)SyStrlen(azBuiltin[k]);
		if( nArm == nB && SyMemcmp(zArm,azBuiltin[k],(sxu32)nB) == 0 ){
			return 1;
		}
	}
	return 0;
}
static int VmSigTypeHasClass(const char *zType,int nType)
{
	int i = 0;
	if( zType[0] == '?' ){
		zType++;
		nType--;
	}
	while( i < nType ){
		int j = i;
		while( j < nType && zType[j] != '|' ){
			j++;
		}
		if( j > i && !VmSigArmIsBuiltinType(&zType[i],j - i) ){
			return 1;
		}
		i = j + 1;
	}
	return 0;
}
/*
 * php's ", X given" tail: like ph7_type_name() but an object reports its CLASS,
 * which is what php prints in a TypeError.
 */
/*
 * Does pObj satisfy any CLASS arm of a declared type?
 *
 * Answers TRUE (unscreened) when an arm names something this VM has not declared:
 * the signatures describe php's surface, parts of which PHL models differently
 * (the resource-backed handles the RES branch below already excuses), and a name
 * that resolves to nothing must not turn into a rejection of a valid argument.
 */
static int VmSigObjSatisfiesClass(ph7_vm *pVm,const char *zType,int nType,
	ph7_class_instance *pObj)
{
	int i = 0;
	if( pObj == 0 || pObj->pClass == 0 ){
		return 1;
	}
	if( zType[0] == '?' ){
		zType++;
		nType--;
	}
	while( i < nType ){
		int j = i;
		while( j < nType && zType[j] != '|' ){
			j++;
		}
		if( j > i && !VmSigArmIsBuiltinType(&zType[i],j - i) ){
			ph7_class *pClass = PH7_VmExtractClass(&(*pVm),&zType[i],(sxu32)(j - i),FALSE,0);
			if( pClass == 0 ){
				/* Either a builtin type name (already excluded by the caller) or a
				 * class this build does not declare: nothing to judge. */
				return 1;
			}
			if( PH7_VmInstanceOf(pObj->pClass,pClass) ){
				return 1;
			}
		}
		i = j + 1;
	}
	return 0;
}
static const char * VmArgTypeName(ph7_value *pVal)
{
	if( (pVal->iFlags & MEMOBJ_OBJ) != 0 ){
		ph7_class_instance *pInst = (ph7_class_instance *)pVal->x.pOther;
		if( pInst && pInst->pClass ){
			return pInst->pClass->sName.zString;
		}
	}
	return ph7_type_name(pVal);
}
/*
 * Does pArg satisfy a `string` parameter? The rule VmEnforceBuiltinArgTypes()
 * below applies, factored out so a builtin that words its own overload dispatch
 * (strtr(), whose expected type depends on the ARITY and so cannot be spelled in
 * one signature) decides identically instead of forking the logic. An array never
 * satisfies one; an object does only through __toString(); a resource does not;
 * null does under php, with a deprecation, but not under PHL's the null-strictness policy
 * policy — the screen and this helper both report it as a mismatch.
 */
PH7_PRIVATE int PH7_ArgSatisfiesString(ph7_value *pArg)
{
	if( (pArg->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_NULL|MEMOBJ_RES)) != 0 ){
		return 0;
	}
	if( (pArg->iFlags & MEMOBJ_OBJ) != 0 ){
		ph7_class_instance *pInst = (ph7_class_instance *)pArg->x.pOther;
		return pInst && PH7_ClassExtractMethod(pInst->pClass,"__toString",
			sizeof("__toString")-1) != 0;
	}
	return 1;
}
/*
 * The same question asked in the CALL's mode: under strict_types only a real
 * string satisfies a `string` parameter (an int, a float, a bool or a Stringable
 * object is php's TypeError there). For the builtins that screen their own
 * arguments and so never meet the shared strict screen.
 */
PH7_PRIVATE int PH7_ArgSatisfiesStringIn(ph7_context *pCtx,ph7_value *pArg)
{
	if( pCtx->pArgMap && pCtx->pArgMap->bStrict ){
		return ph7_value_is_string(pArg) && !ph7_value_is_object(pArg);
	}
	return PH7_ArgSatisfiesString(pArg);
}
/*
 * Is pArg an OBJECT that a `string` parameter can never take -- one with no
 * __toString()? The question a builtin screening its own arguments actually has:
 * an object is the one kind whose acceptance depends on the class rather than on
 * the type tag, so a guard written as `ph7_value_is_object()` refuses the
 * Stringable php converts. str_split(), addslashes(), addcslashes(), bindec(),
 * hexdec(), octdec() and the whole printf family all made that mistake, each
 * turning three one-character strings into a TypeError.
 *
 * Says nothing about arrays, resources or null: those are the caller's, because
 * a `string` parameter's null is refused here and coerced (with a deprecation)
 * by php, and each builtin words that arm for itself.
 */
PH7_PRIVATE int PH7_ArgIsUnstringableObject(ph7_value *pArg)
{
	return (pArg->iFlags & MEMOBJ_OBJ) != 0 && !PH7_ArgSatisfiesString(pArg);
}
/*
 * Is the declared type exactly `int` — the only shape whose float argument the
 * screen below can decide? A union with a `float`, `string` or `bool` arm has its
 * own coercion rules per arm (and php words those refusals from the builtin), so
 * only the plain form and its nullable spelling qualify.
 */
static int VmSigTypeIsIntOnly(const char *zType,int nType)
{
	if( nType > 0 && zType[0] == '?' ){
		zType++;
		nType--;
	}
	if( nType == (int)sizeof("int")-1 && SyMemcmp(zType,"int",3) == 0 ){
		return 1;
	}
	/* `int|null` / `null|int`, the union spelling of `?int`. */
	return VmSigTypeHas(zType,nType,"int") && VmSigTypeHas(zType,nType,"null")
	    && !VmSigTypeHas(zType,nType,"float")
	    && !VmSigTypeHas(zType,nType,"string")
	    && !VmSigTypeHas(zType,nType,"bool")
	    && !VmSigTypeHas(zType,nType,"array")
	    && !VmSigTypeHas(zType,nType,"object")
	    && !VmSigTypeHas(zType,nType,"iterable")
	    && !VmSigTypeHas(zType,nType,"callable")
	    && !VmSigTypeHasClass(zType,nType);
}
/*
 * Can this float reach an `int` parameter without losing anything? php's rule is
 * php_parse_arg_long's: in range, and integral. NaN and the infinities are out by
 * the range test (a NaN compares false against both bounds, which is why the test
 * is written as a pair of accepts rather than a pair of rejects).
 */
static int VmDoubleFitsInt(double d)
{
	if( !PH7_RealFitsInt64(d) ){
		return 0;
	}
	return d == (double)(sxi64)d;
}
/*
 * The same question for a NUMERIC string, which php asks with the same answer:
 * `dechex("1e19")` and `dechex("99999999999999999999")` are both
 * `must be of type int, string given`. RangeStrToNumber is php's
 * is_numeric_string grammar and already reclassifies an integer too wide for an
 * sxi64 as a DOUBLE, so the two shapes converge on one test.
 */
static int VmNumStrFitsInt(ph7_value *pArg)
{
	const char *zStr;
	int nLen = 0;
	sxi64 iVal = 0;
	double dVal = 0;
	zStr = ph7_value_to_string(pArg,&nLen);
	switch( RangeStrToNumber(zStr,(sxu32)nLen,&iVal,&dVal) ){
	case RANGE_IN_LONG:   return 1;
	case RANGE_IN_DOUBLE: return VmDoubleFitsInt(dVal);
	default:              return 0;
	}
}
/*
 * PHP-8 PATH parameters: which positions carry a filesystem path, a shell
 * command or an include-path list rather than an ordinary string.
 *
 * php spells this in the ZPP macro, not in the declared type: a path parameter
 * is `Z_PARAM_PATH` where an ordinary one is `Z_PARAM_STR`, and both print as
 * `string` in the stub Reflection reads. The difference is a single rule — a
 * path may not contain a NUL byte — and php raises a catchable ValueError for
 * one that does, BEFORE the call reaches the filesystem.
 *
 * PHL had no such notion, so every one of these arguments went to the C API as
 * a NUL-terminated string and was silently TRUNCATED at the NUL. That is not a
 * missing diagnostic: the truncated path is a DIFFERENT path, and the builtin
 * then operated on it. `unlink("$dir/x\0.png")` deleted `$dir/x`,
 * `file_put_contents("$dir/x\0.txt",$d)` wrote it, `touch`/`chmod`/`copy`/
 * `rename`/`symlink`/`mkdir` all acted on the prefix, `glob` and `realpath`
 * answered for it, and `shell_exec("cmd\0; rm -rf /")` ran the prefix as a
 * command. It is the classic poison-NUL-byte shape php closed engine-wide: a
 * script that concatenates request input into a filename gets a truncation
 * where php gets a refusal, and the extension check the suffix was there to
 * perform never runs.
 *
 * The mask is positional (bit N => parameter N is a path), which is how php
 * carries it too. Only functions PHL actually registers are listed; each row's
 * positions were verified against php 8.5 argument by argument (the answer is
 * NOT derivable from the parameter name — preg_match's `$pattern` is an
 * ordinary string, glob's is a path — nor from the type, which is `string`
 * for both).
 *
 * What is deliberately NOT here: the stat family (file_exists, is_dir, stat,
 * filesize, fileperms, …), which php parses with Z_PARAM_STR and answers
 * `false` for -- with a "Filename contains null byte" warning from all but
 * the exists checks (VfsStatNulRefused in vfs.c) -- and the pure PATH-STRING
 * functions (basename, dirname, pathinfo), which php lets the NUL through
 * untouched because they never touch the filesystem.
 */
static sxu32 VmBuiltinPathMask(SyString *pName)
{
	static const struct {
		const char *zName;
		sxu32 nByte;
		sxu32 mask;
	} aPath[] = {
		/* Open / read / write */
		{ "fopen",             5, 1u<<0 },
		{ "file_get_contents", 17, 1u<<0 },
		{ "get_meta_tags",     13, 1u<<0 },
		{ "file_put_contents", 17, 1u<<0 },
		{ "file",              4, 1u<<0 },
		{ "readfile",          8, 1u<<0 },
		{ "parse_ini_file",   14, 1u<<0 },
		{ "md5_file",          8, 1u<<0 },
		{ "highlight_file",   14, 1u<<0 },
		{ "show_source",      11, 1u<<0 },
		{ "php_strip_whitespace", 20, 1u<<0 },
		{ "getimagesize",     12, 1u<<0 },
		{ "sha1_file",         9, 1u<<0 },
		{ "hash_file",         9, 1u<<1 },
		{ "hash_hmac_file",   14, 1u<<1 },
		{ "hash_update_file", 16, 1u<<1 },
		/* Metadata / mutation */
		{ "unlink",            6, 1u<<0 },
		{ "touch",             5, 1u<<0 },
		{ "clearstatcache",   14, 1u<<1 },
		{ "chmod",             5, 1u<<0 },
		{ "chgrp",             5, 1u<<0 },
		{ "chown",             5, 1u<<0 },
		{ "lchgrp",            6, 1u<<0 },
		{ "lchown",            6, 1u<<0 },
		{ "ftok",              4, 1u<<0 },
		{ "is_uploaded_file", 16, 1u<<0 },
		{ "move_uploaded_file", 18, (1u<<0)|(1u<<1) },
		{ "iptcembed",         9, 1u<<1 },
		{ "mb_http_output",   14, 1u<<0 },
		{ "rename",            6, (1u<<0)|(1u<<1) },
		{ "copy",              4, (1u<<0)|(1u<<1) },
		{ "link",              4, (1u<<0)|(1u<<1) },
		{ "symlink",           7, (1u<<0)|(1u<<1) },
		{ "readlink",          8, 1u<<0 },
		{ "linkinfo",          8, 1u<<0 },
		{ "realpath",          8, 1u<<0 },
		{ "stream_resolve_include_path", 27, 1u<<0 },
		/* Not a path at all: php reads inet_pton()'s $ip with the same
		 * NUL-refusing macro, and answers the same ValueError for a name
		 * that carries one. */
		{ "inet_pton",         9, 1u<<0 },
		/* ...and so do the host-name lookups, Z_PARAM_PATH all three */
		{ "gethostbyaddr",    13, 1u<<0 },
		{ "gethostbyname",    13, 1u<<0 },
		{ "gethostbynamel",   14, 1u<<0 },
		{ "dns_get_record",   14, 1u<<0 },
		/* The rest of php's Z_PARAM_PATH (and "p") arguments this engine
		 * defines, derived from php-src: network names, the gz/zip openers,
		 * mail's four strings, openssl's output files and digest names, the
		 * session name and id prefix, a time zone name, pcntl_exec's program */
		{ "get_headers", 11, 1u<<0 },
		{ "getprotobyname", 14, 1u<<0 },
		{ "getservbyname", 13, (1u<<0)|(1u<<1) },
		{ "getservbyport", 13, 1u<<1 },
		{ "gzfile", 6, 1u<<0 },
		{ "gzopen", 6, 1u<<0 },
		{ "readgzfile", 10, 1u<<0 },
		{ "ip2long", 7, 1u<<0 },
		{ "mail", 4, (1u<<0)|(1u<<1)|(1u<<2)|(1u<<4) },
		{ "mb_send_mail", 12, (1u<<0)|(1u<<1)|(1u<<2)|(1u<<4) },
		{ "openssl_cms_decrypt", 19, (1u<<0)|(1u<<1) },
		{ "openssl_cms_encrypt", 19, (1u<<0)|(1u<<1) },
		{ "openssl_cms_sign", 16, (1u<<0)|(1u<<1)|(1u<<7) },
		{ "openssl_cms_verify", 18, (1u<<0)|(1u<<2)|(1u<<4)|(1u<<5)|(1u<<6)|(1u<<7) },
		{ "openssl_csr_export_to_file", 26, 1u<<1 },
		{ "openssl_pkcs12_export_to_file", 29, 1u<<1 },
		{ "openssl_pkcs7_decrypt", 21, (1u<<0)|(1u<<1) },
		{ "openssl_pkcs7_encrypt", 21, (1u<<0)|(1u<<1) },
		{ "openssl_pkcs7_sign", 18, (1u<<0)|(1u<<1)|(1u<<6) },
		{ "openssl_pkcs7_verify", 20, (1u<<0)|(1u<<2)|(1u<<4)|(1u<<5)|(1u<<6) },
		{ "openssl_pkey_export_to_file", 27, 1u<<1 },
		{ "openssl_private_decrypt", 23, 1u<<4 },
		{ "openssl_public_encrypt", 22, 1u<<4 },
		{ "openssl_x509_export_to_file", 27, 1u<<1 },
		{ "pcntl_exec", 10, 1u<<0 },
		{ "session_create_id", 17, 1u<<0 },
		{ "session_name", 12, 1u<<0 },
		{ "timezone_open", 13, 1u<<0 },
		{ "zip_open", 8, 1u<<0 },
		/* ...and the NATIVE METHODS php parses with Z_PARAM_PATH (or "p"): the
		 * screen sees a method under its qualified "Class::method" name. Derived
		 * from php-src's PHP_METHOD bodies, and php's getElementsByTagName
		 * family, which reads its names the same way through a shared helper. */
		{ "DOMDocument::createAttribute", 28, 1u<<0 },
		{ "DOMDocument::getElementsByTagName", 33, 1u<<0 },
		{ "DOMDocument::getElementsByTagNameNS", 35, (1u<<0)|(1u<<1) },
		{ "DOMElement::getElementsByTagName", 32, 1u<<0 },
		{ "DOMElement::getElementsByTagNameNS", 34, (1u<<0)|(1u<<1) },
		{ "DOMXPath::quote", 15, 1u<<0 },
		{ "DOMXPath::registerPhpFunctionNS", 31, (1u<<0)|(1u<<1) },
		{ "DateTimeZone::__construct", 25, 1u<<0 },
		{ "Dom\\Document::getElementsByTagName", 34, 1u<<0 },
		{ "Dom\\Document::getElementsByTagNameNS", 36, (1u<<0)|(1u<<1) },
		{ "Dom\\Element::getElementsByTagName", 33, 1u<<0 },
		{ "Dom\\Element::getElementsByTagNameNS", 35, (1u<<0)|(1u<<1) },
		{ "Dom\\Element::getElementsByClassName", 35, 1u<<0 },
		{ "Dom\\Implementation::createDocument", 34, (1u<<0)|(1u<<1) },
		{ "Dom\\Implementation::createDocumentType", 38, (1u<<0)|(1u<<1)|(1u<<2) },
		{ "Dom\\Implementation::createHTMLDocument", 38, 1u<<0 },
		{ "Dom\\TokenList::contains", 23, 1u<<0 },
		{ "Dom\\TokenList::supports", 23, 1u<<0 },
		{ "Dom\\TokenList::toggle", 21, 1u<<0 },
		{ "Dom\\TokenList::replace", 22, (1u<<0)|(1u<<1) },
		{ "Dom\\XMLDocument::createEmpty", 28, 1u<<1 },
		{ "Dom\\HTMLDocument::createEmpty", 29, 1u<<0 },
		{ "Dom\\HTMLDocument::createFromFile", 32, (1u<<0)|(1u<<2) },
		{ "Dom\\HTMLDocument::createFromString", 34, 1u<<2 },
		{ "Dom\\HTMLDocument::saveHtmlFile", 30, 1u<<0 },
		{ "Dom\\XPath::quote", 16, 1u<<0 },
		{ "Dom\\XPath::registerPhpFunctionNS", 32, (1u<<0)|(1u<<1) },
		{ "SQLite3::open", 13, 1u<<0 },
		{ "SQLite3::openBlob", 17, 1u<<3 },
		{ "SQLite3::backup", 15, (1u<<1)|(1u<<2) },
		{ "SimpleXMLElement::asXML", 23, 1u<<0 },
		{ "SimpleXMLElement::saveXML", 25, 1u<<0 },
		{ "ZipArchive::addFile", 19, 1u<<0 },
		{ "ZipArchive::extractTo", 21, 1u<<0 },
		{ "ZipArchive::locateName", 22, 1u<<0 },
		{ "ZipArchive::open", 16, 1u<<0 },
		{ "ZipArchive::replaceFile", 23, 1u<<0 },
		{ "ZipArchive::statName", 20, 1u<<0 },
		{ "Phar::__construct", 17, 1u<<0 },
		{ "Phar::addEmptyDir", 17, 1u<<0 },
		{ "Phar::addFile", 13, 1u<<0 },
		{ "Phar::addFromString", 19, 1u<<0 },
		{ "Phar::buildFromDirectory", 24, 1u<<0 },
		{ "Phar::copy", 10, (1u<<0)|(1u<<1) },
		{ "Phar::createDefaultStub", 23, (1u<<0)|(1u<<1) },
		{ "Phar::delete", 12, 1u<<0 },
		{ "Phar::extractTo", 15, 1u<<0 },
		{ "Phar::isValidPharFilename", 25, 1u<<0 },
		{ "Phar::loadPhar", 14, 1u<<0 },
		{ "Phar::mount", 11, (1u<<0)|(1u<<1) },
		{ "Phar::offsetExists", 18, 1u<<0 },
		{ "Phar::offsetGet", 15, 1u<<0 },
		{ "Phar::offsetSet", 15, 1u<<0 },
		{ "Phar::offsetUnset", 17, 1u<<0 },
		{ "Phar::unlinkArchive", 19, 1u<<0 },
		{ "PharFileInfo::__construct", 25, 1u<<0 },
		{ "SplFileInfo::__construct", 24, 1u<<0 },
		{ "SplFileObject::__construct", 26, 1u<<0 },
		{ "XMLReader::setSchema", 20, 1u<<0 },
		{ "XMLWriter::toUri", 16, 1u<<0 },
		/* Directories */
		{ "mkdir",             5, 1u<<0 },
		{ "rmdir",             5, 1u<<0 },
		{ "opendir",           7, 1u<<0 },
		{ "dir",               3, 1u<<0 },
		{ "scandir",           7, 1u<<0 },
		{ "chdir",             5, 1u<<0 },
		{ "chroot",            6, 1u<<0 },
		{ "glob",              4, 1u<<0 },
		{ "tempnam",           7, (1u<<0)|(1u<<1) },
		{ "disk_free_space",  15, 1u<<0 },
		{ "disk_total_space", 16, 1u<<0 },
		{ "diskfreespace",    13, 1u<<0 },
		/* Not paths at all, and php screens them exactly as if they were: the
		 * datetime a FORMAT is read against is Z_PARAM_PATH_STR at every door
		 * that takes one, so a NUL inside it is the same catchable ValueError.
		 * Only these five; `new DateTime($s)`, `date_create()`, `modify()` and
		 * `date_parse()` take an ordinary string there and read up to the NUL. */
		{ "date_parse_from_format",                22, 1u<<1 },
		{ "date_create_from_format",               23, 1u<<1 },
		{ "date_create_immutable_from_format",     33, 1u<<1 },
		{ "DateTime::createFromFormat",            26, 1u<<1 },
		{ "DateTimeImmutable::createFromFormat",   35, 1u<<1 },
		/* ext/sqlite3's two doors onto a database FILE. ext/pdo's `sqlite:` DSN is
		 * not one of them: php parses a DSN before any of it becomes a path, and
		 * reads it up to the NUL. */
		{ "SQLite3::__construct",                  20, 1u<<0 },
		{ "SQLite3::open",                         13, 1u<<0 },
		/* Not a path either, and php screens it exactly as if it were: BOTH of
		 * bindtextdomain's arguments are Z_PARAM_PATH, so a NUL in the DOMAIN is
		 * the same catchable ValueError the directory gets. The other nine
		 * gettext doors take ordinary strings and read up to the NUL. */
		{ "bindtextdomain",   14, (1u<<0)|(1u<<1) },
		/* ext/posix's five path doors, which php reads with the same macro. */
		{ "posix_access",     12, 1u<<0 },
		{ "posix_eaccess",    13, 1u<<0 },
		{ "posix_mkfifo",     12, 1u<<0 },
		{ "posix_mknod",      11, 1u<<0 },
		{ "posix_pathconf",   14, 1u<<0 },
		/* ext/fileinfo: the name a type is asked about, and the database the
		 * two openers name, are php Z_PARAM_PATH arguments -- so a NUL in one
		 * is the catchable ValueError rather than a truncated read. */
		{ "finfo_file",            10, 1u<<1 },
		{ "finfo_open",            10, 1u<<1 },
		{ "finfo::file",           11, 1u<<0 },
		{ "finfo::__construct",    18, 1u<<1 },
		{ "mime_content_type",     17, 1u<<0 },
		/* ext/simplexml's file door takes a php path argument too. */
		{ "simplexml_load_file",   19, 1u<<0 },
		/* Path-shaped settings and the pattern matcher */
		{ "fnmatch",           7, (1u<<0)|(1u<<1) },
		{ "set_include_path", 16, 1u<<0 },
		{ "session_save_path", 17, 1u<<0 },
		{ "error_log",         9, 1u<<2 },
		/* Commands handed to the shell — and the two escapers, which php screens
		 * the same way even though neither of them runs anything: a NUL in what a
		 * script is about to hand a shell is refused where it is WRITTEN. */
		{ "shell_exec",       10, 1u<<0 },
		{ "popen",             5, 1u<<0 },
		{ "escapeshellarg",   14, 1u<<0 },
		{ "escapeshellcmd",   14, 1u<<0 },
		{ "exec",              4, 1u<<0 },
		{ "system",            6, 1u<<0 },
		{ "passthru",          8, 1u<<0 },
		/* The SPL path constructors, which php screens identically and reports
		 * under their QUALIFIED name (`SplFileInfo::__construct(): Argument #1
		 * ($filename) …`). They are native methods, so their signature reaches this
		 * screen the same way a builtin's does. */
		{ "SplFileInfo::__construct",                24, 1u<<0 },
		{ "DirectoryIterator::__construct",          30, 1u<<0 },
		{ "FilesystemIterator::__construct",         31, 1u<<0 },
		{ "RecursiveDirectoryIterator::__construct", 39, 1u<<0 },
		{ "GlobIterator::__construct",                25, 1u<<0 },
	};
	sxu32 i;
	if( pName == 0 || pName->zString == 0 || pName->nByte == 0 ){
		return 0;
	}
	for( i = 0 ; i < SX_ARRAYSIZE(aPath) ; ++i ){
		if( pName->nByte == aPath[i].nByte
		 && SyStrnicmp(pName->zString,aPath[i].zName,pName->nByte) == 0 ){
			return aPath[i].mask;
		}
	}
	return 0;
}
/*
 * Does this argument carry a NUL byte? Only a STRING can: every other scalar
 * renders through the number/bool formatters, which emit none. An OBJECT is
 * coerced by the caller before asking (php's ZPP order), so by the time this
 * runs a Stringable is already the string it produced.
 */
static int VmArgHasNulByte(ph7_value *pArg)
{
	const char *zStr;
	sxu32 n, nLen;
	if( (pArg->iFlags & MEMOBJ_STRING) == 0 ){
		return 0;
	}
	zStr = (const char *)SyBlobData(&pArg->sBlob);
	nLen = SyBlobLength(&pArg->sBlob);
	for( n = 0 ; n < nLen ; ++n ){
		if( zStr[n] == 0 ){
			return 1;
		}
	}
	return 0;
}
/*
 * Does php's strict_types rule refuse this argument for the declared type?
 *
 * A `declare(strict_types=1)` file gets NO scalar coercion at an internal call
 * either — php applies the same rule to a builtin, a native method and a userland
 * function, and the single exception is the int -> float widening. So `trim(5)`,
 * `sqrt("4")`, `str_repeat("a", 2.0)` and `in_array($n, $a, 1)` are all TypeErrors
 * there, where the weak-mode screen below (which is the only one PHL had) coerces
 * and computes.
 *
 * Only the arms a scalar could otherwise satisfy are decided here; an array, a
 * resource, a null and a class-typed mismatch are the weak screen's, and its
 * verdicts stand in both modes.
 */
static int VmStrictArgRefused(ph7_value *pArg,const char *zType,int nType)
{
	/* Tested in ph7_type_name()'s own order, so the branch taken and the name the
	 * refusal reports can never disagree. FLOAT comes before INT on purpose:
	 * ph7_value_is_int() is deliberately lenient — an integer-valued real caches an
	 * int and answers TRUE — and `str_repeat("a", 2.0)` is php's TypeError, not an
	 * accepted int. */
	if( ph7_value_is_bool(pArg) ){
		return !VmSigTypeHas(zType,nType,"bool")
		    && !VmSigTypeHas(zType,nType,"true")
		    && !VmSigTypeHas(zType,nType,"false");
	}
	if( ph7_value_is_float(pArg) ){
		return !VmSigTypeHas(zType,nType,"float");
	}
	if( ph7_value_is_int(pArg) ){
		/* int -> float is the one widening strict mode keeps. */
		return !VmSigTypeHas(zType,nType,"int") && !VmSigTypeHas(zType,nType,"float");
	}
	if( ph7_value_is_string(pArg) ){
		/* `callable` is not a coercion: a function-name string satisfies it in both
		 * modes (array_map('strtoupper', …) under strict is php-legal). */
		return !VmSigTypeHas(zType,nType,"string") && !VmSigTypeHas(zType,nType,"callable");
	}
	if( ph7_value_is_object(pArg) ){
		/* An object reaches a `string` parameter only through __toString(), which is
		 * a coercion strict mode does not perform. Every other arm is the weak
		 * screen's decision. */
		return VmSigTypeHas(zType,nType,"string")
		    && !VmSigTypeHas(zType,nType,"object")
		    && !VmSigTypeHas(zType,nType,"iterable")
		    && !VmSigTypeHas(zType,nType,"callable")
		    && !VmSigTypeHasClass(zType,nType);
	}
	return 0;
}
/*
 * The next parameter of a signature starting at *pzCur, or 0 when the screen must
 * STOP -- a malformed row with no '$', a variadic tail (whose type applies to every
 * argument after it), or the end of the text. Advances *pzCur past the parameter.
 *
 * This is the walk VmEnforceBuiltinArgTypes used to do inline, moved out unchanged so
 * that it has exactly ONE implementation: VmArgScreenStamp drives it once per builtin
 * to build the cached table, and the screen drives it per call when there is no table.
 * The cached form is therefore correct by construction rather than by inspection.
 */
static int VmArgScreenNext(const char **pzCur,const char *zEnd,VmArgScreenParam *pOut)
{
	const char *zCur = *pzCur;
	const char *zType,*zName,*zStop;
	int nType,nName,bByRef;
	if( zCur >= zEnd ){
		return 0;
	}
	/* Parameter = "<type> $<name>[ = <default>]"; the type is whatever
	 * precedes the '$', and an empty type means "untyped" (no screen). */
	while( zCur < zEnd && zCur[0] == ' ' ){
		zCur++;
	}
	zStop = zCur;
	while( zStop < zEnd && zStop[0] != ',' ){
		if( zStop[0] == '\'' || zStop[0] == '"' ){
			zStop = VmSigSkipQuoted(zStop);
			if( zStop >= zEnd ){
				break;
			}
		}
		zStop++;
	}
	zName = zCur;
	while( zName < zStop && zName[0] != '$' ){
		zName++;
	}
	if( zName >= zStop ){
		return 0; /* malformed / no parameter name -- stop screening */
	}
	if( zName >= zCur + 3 && SyMemcmp(zName - 3,"...",3) == 0 ){
		return 0; /* variadic tail: stop (its type applies to the rest) */
	}
	zType = zCur;
	nType = (int)(zName - zCur);
	/* A `~Type $p` row is php's stub-versus-body mismatch: the type php DECLARES
	 * (which Reflection must report) is looser than the one its C body asks for, so
	 * the screen stands aside and the builtin raises the TypeError itself.
	 * RecursiveCachingIterator::__construct is the first: it is declared
	 * `Iterator $iterator` and refuses anything that is not a RecursiveIterator. */
	pOut->bStub = (sxu8)((nType > 0 && zType[0] == '~') ? 1 : 0);
	/* Trim the trailing spaces and the by-ref marker of "array &$array" */
	bByRef = 0;
	while( nType > 0 && (zType[nType-1] == ' ' || zType[nType-1] == '&') ){
		if( zType[nType-1] == '&' ){
			bByRef = 1;
		}
		nType--;
	}
	zName++; /* skip '$' */
	nName = 0;
	while( &zName[nName] < zStop && zName[nName] != ' ' && zName[nName] != '=' ){
		nName++;
	}
	pOut->zType  = zType;
	pOut->nType  = (sxu16)nType;
	pOut->zName  = zName;
	pOut->nName  = (sxu16)nName;
	pOut->bByRef = (sxu8)bByRef;
	/* Which arms this type has, asked ONCE. Every bit is set by calling the function
	 * that used to answer it per argument, so the mask cannot say something the walk
	 * would not -- the same construction the parse above uses, for the same reason:
	 * this screen decides TypeErrors. */
	{
		sxu32 m = 0;
		if( VmSigTypeHas(zType,nType,"mixed")    ){ m |= VMSIG_MIXED;    }
		if( VmSigTypeHas(zType,nType,"array")    ){ m |= VMSIG_ARRAY;    }
		if( VmSigTypeHas(zType,nType,"iterable") ){ m |= VMSIG_ITERABLE; }
		if( VmSigTypeHas(zType,nType,"callable") ){ m |= VMSIG_CALLABLE; }
		if( VmSigTypeHas(zType,nType,"object")   ){ m |= VMSIG_OBJECT;   }
		if( VmSigTypeHas(zType,nType,"string")   ){ m |= VMSIG_STRING;   }
		if( VmSigTypeHas(zType,nType,"null")     ){ m |= VMSIG_NULL;     }
		if( VmSigTypeHas(zType,nType,"int")      ){ m |= VMSIG_INT;      }
		if( VmSigTypeHas(zType,nType,"float")    ){ m |= VMSIG_FLOAT;    }
		if( VmSigTypeHas(zType,nType,"bool")     ){ m |= VMSIG_BOOL;     }
		if( VmSigTypeHas(zType,nType,"true")     ){ m |= VMSIG_TRUE;     }
		if( VmSigTypeHas(zType,nType,"false")    ){ m |= VMSIG_FALSE;    }
		if( VmSigTypeHas(zType,nType,"resource") ){ m |= VMSIG_RESOURCE; }
		if( VmSigTypeHasClass(zType,nType)       ){ m |= VMSIG_CLASS;    }
		if( VmSigTypeIsIntOnly(zType,nType)      ){ m |= VMSIG_INTONLY;  }
		if( VmSigTypeIsArrayOnly(zType,nType)    ){ m |= VMSIG_ARRAYONLY;}
		pOut->nMask = m;
	}
	*pzCur = (zStop < zEnd) ? zStop + 1 : zEnd;
	return 1;
}
/*
 * Work out this builtin's parameter table once and keep it on its record, beside the
 * two name questions and the signature length. Two passes over the same walk: count,
 * then fill. Leaves aSigParam at 0 when the signature yields no parameters or the
 * allocation fails, and the screen then walks the text per call exactly as before --
 * the fallback is the same code, so there is no second set of answers to keep in step.
 *
 * The table lives in the VM's allocator and is reclaimed with it, the same lifetime as
 * the name strdup beside it in PH7_NewForeignFunction.
 */
static void VmArgScreenStamp(ph7_vm *pVm,ph7_user_func *pFunc,const char *zSig,sxu32 nSigLen)
{
	const char *zEnd = &zSig[nSigLen];
	const char *zCur;
	VmArgScreenParam sTmp;
	VmArgScreenParam *aParam;
	sxu32 n;
	for( n = 0, zCur = zSig ; VmArgScreenNext(&zCur,zEnd,&sTmp) ; ++n ){
		/* counting only */
	}
	if( n < 1 ){
		return;
	}
	aParam = (VmArgScreenParam *)SyMemBackendPoolAlloc(&pVm->sAllocator,
		n * (sxu32)sizeof(VmArgScreenParam));
	if( aParam == 0 ){
		return;
	}
	for( n = 0, zCur = zSig ; VmArgScreenNext(&zCur,zEnd,&aParam[n]) ; ++n ){
		/* filling */
	}
	pFunc->aSigParam = aParam;
	pFunc->nSigParam = (sxu16)n;
}
/*
 * PHP-8 ZPP type enforcement for host functions, driven by the aBuiltinSig[]
 * declaration (band A #7). Screens only the arguments that php can NEVER coerce
 * into a declared scalar parameter — arrays, resources, and objects without a
 * __toString() — and throws the catchable TypeError php throws, before the C
 * routine runs. Without this an array argument reached the builtin and was
 * stringified to the literal "Array" (strrev(['a']) returned "yarrA").
 *
 * Deliberately narrow: scalar-to-scalar coercion (and its deprecations) stays
 * with the per-builtin ZPP helpers. Those emit E_DEPRECATED, which does NOT
 * abort the call, so a central copy would double-fire — the trap that sank the
 * first central-ZPP attempt. A TypeError aborts, so there is nothing to double.
 */
PH7_PRIVATE sxi32 VmEnforceBuiltinArgTypes(
	ph7_context *pCtx,    /* Call context (for the throw) */
	ph7_user_func *pFunc, /* Callee */
	int nGiven,           /* Argument count */
	ph7_value **apArg     /* Arguments */
	)
{
	/*
	 * Builtins whose own argument check is php-exact and VALUE-based rather than
	 * type-based must not be pre-empted here, or their message is lost. Same rule
	 * the aBuiltinArity[] table follows: a builtin that already says what php says
	 * stays off the shared screen. get_class_vars() takes any stringifiable value
	 * and reports "must be a valid class name, Array given"; get_class_methods() is
	 * the same shape with php's other wording ("must be an object or a valid class
	 * name, int given") — the declared `object|string` never appears in either.
	 *
	 * strtr() is here for a structural reason: php declares it as two OVERLOADS
	 * dispatched on arity — strtr(string, array) and strtr(string, string, string)
	 * — so the expected type of $from is `array` with two arguments and `string`
	 * with three. One signature cannot say that (the stub's `array|string` is the
	 * union of the two, which is the wording php never uses), so the builtin does
	 * its own dispatch through PH7_ArgSatisfiesString(), the same rule as here.
	 *
	 * implode() is the same structure: `array|string $separator` is what the two
	 * ARITIES accept between them, never what one call can use. Once an $array
	 * argument is present php has resolved the overload and reports
	 * `must be of type string`, and with the array in position #1 it reports
	 * `must be of type string, array given` against #1 rather than a #2 error.
	 * PH7_builtin_implode words all of that itself.
	 *
	 * Its alias join() is here for the same reason and then some: php 8.5 does not
	 * word the two the same, so the builtin reproduces BOTH orders keyed on the
	 * invoked name (see PH7_builtin_implode's header for the value-for-value
	 * table against 8.5.8). php's own asymmetry between a target and its alias,
	 * reproduced rather than smoothed over — parity is binding (the scope policy).
	 *
	 * number_format() is here because php's DECLARED type and its REFUSAL text
	 * disagree: the stub says `float $num` (which is what Reflection prints) while
	 * the ZPP macro behind it is Z_PARAM_NUMBER, whose TypeError says
	 * `must be of type int|float`. One row cannot say both, so the row carries the
	 * declared type for Reflection and the builtin words every refusal itself.
	 *
	 * RecursiveIteratorIterator::__construct() is the first NATIVE METHOD here, and
	 * it is the same disagreement one level up: php's stub declares
	 * `Traversable $iterator` (what Reflection prints) while its ZPP is a bare "o",
	 * whose TypeError says `must be of type object`. A native method's diagnostic
	 * name is the QUALIFIED one, so the row below matches it and nothing else.
	 *
	 * The array_udiff/array_uintersect u-variant family is here for its ORDER:
	 * php validates the trailing comparison callback(s) before ANY of the
	 * arrays — array_diff_ukey(123,[1],456) names Argument #3, not #1 — and a
	 * positional screen cannot say that. HashmapUVariant performs the whole
	 * php sequence itself (callbacks, then Argument #1, then the middles).
	 */
	static const char *azSelfChecked[] = { "get_class_vars", "get_class_methods", "strtr",
		"implode", "join", "number_format", "RecursiveIteratorIterator::__construct",
		"array_udiff", "array_udiff_assoc", "array_udiff_uassoc",
		"array_uintersect", "array_uintersect_assoc", "array_uintersect_uassoc",
		"array_diff_uassoc", "array_diff_ukey",
		"array_intersect_uassoc", "array_intersect_ukey" };
	const char *zSig = pFunc->zSig;
	const char *zCur, *zEnd;
	int iArg = 0;
	/* The CALL site's file mode, stamped by the compiler onto this call's argument
	 * map (weak when there is no map — a call that carries no compile-time metadata
	 * was written in a weak-mode file, since a strict one always attaches one). */
	int bStrict = (pCtx->pArgMap && pCtx->pArgMap->bStrict) ? 1 : 0;
	sxu32 nPathMask;
	if( zSig == 0 ){
		return SXRET_OK;
	}
	/* All three of the questions below are about the DECLARATION, which cannot change:
	 * two are about the NAME -- and used to be answered by SCANNING a table on every
	 * builtin call, seventeen names here and about seventy in VmBuiltinPathMask, two
	 * SyStrlen calls per row -- and the third is the length of the signature TEXT,
	 * which zEnd below used to measure on every call. Worked out once and kept on the
	 * function's own record. */
	if( !pFunc->bScreenStamped ){
		int iSelf;
		pFunc->nPathMask = VmBuiltinPathMask(&pFunc->sName);
		pFunc->nSigLen = (sxu32)SyStrlen(zSig);
		VmArgScreenStamp(pCtx->pVm,pFunc,zSig,pFunc->nSigLen);
		for( iSelf = 0 ; iSelf < (int)SX_ARRAYSIZE(azSelfChecked) ; ++iSelf ){
			const char *zSelf = azSelfChecked[iSelf];
			if( SyStrncmp(pFunc->sName.zString,zSelf,pFunc->sName.nByte) == 0
			 && SyStrlen(zSelf) == pFunc->sName.nByte ){
				pFunc->bSelfChecked = 1;
				break;
			}
		}
		pFunc->bScreenStamped = 1;
	}
	if( pFunc->bSelfChecked ){
		return SXRET_OK;
	}
	nPathMask = pFunc->nPathMask;
	zCur = zSig;
	zEnd = &zSig[pFunc->nSigLen];   /* measured once, above -- never per call */
	for( iArg = 0 ; iArg < nGiven ; ++iArg ){
		VmArgScreenParam sParam;
		const char *zType, *zName;
		int nType, nName, bByRef;
		sxu32 nMask;
		ph7_value *pArg;
		char zGivenBuf[64];
		/* The parameter this argument is screened against. Worked out once per
		 * builtin when the table could be built, and by the same walk per call when
		 * it could not; either way the screen stops where the walk stopped. */
		if( pFunc->aSigParam ){
			if( iArg >= (int)pFunc->nSigParam ){
				break;
			}
			sParam = pFunc->aSigParam[iArg];
		}else if( !VmArgScreenNext(&zCur,zEnd,&sParam) ){
			break;
		}
		if( sParam.bStub ){
			continue; /* the builtin raises its own TypeError -- see VmArgScreenNext */
		}
		zType  = sParam.zType;
		nType  = (int)sParam.nType;
		zName  = sParam.zName;
		nName  = (int)sParam.nName;
		bByRef = sParam.bByRef;
		nMask  = sParam.nMask;   /* which arms this type has, worked out once per parameter */
		pArg = apArg[iArg];
		if( bByRef && pArg->nIdx == SXU32_HIGH
		 && !(pCtx->pArgMap && pCtx->pArgMap->bArgShapes && !pCtx->pArgMap->bHasNamed) ){
			/* A by-reference parameter handed something with no slot to write back
			 * through -- a literal, a constant, the result of a call. php settles
			 * that at the CALL, before the callee's ZPP runs, so the type screen
			 * must not speak first: `array_pop('foo')` is
			 * "could not be passed by reference" and not "must be of type array,
			 * string given".
			 *
			 * Only when this call site carries no argument SHAPES, though. When it
			 * does, PH7_VmScreenByRefArgShapes has already had its say — it refused
			 * the literal and let the call RESULT through with php's notice — and
			 * standing aside here would swallow the type error php still reports for
			 * the latter (`sort(new stdClass)` is "must be of type array, stdClass
			 * given", not a silent false). */
			continue;
		}
		if( nType > 0 && !(nMask & VMSIG_MIXED) ){
			const char *zGiven = 0;
			if( bStrict && VmStrictArgRefused(pArg,zType,nType) ){
				/* php names the VALUE for a bool here too (`true given`). */
				zGiven = VmValueGivenName(pArg,zGivenBuf,sizeof(zGivenBuf));
			}else if( (pArg->iFlags & MEMOBJ_HASHMAP) != 0 ){
				if( !(nMask & VMSIG_ARRAY)
				 && !(nMask & VMSIG_ITERABLE)
				 && !(nMask & VMSIG_CALLABLE) ){
					zGiven = "array";
				}
			}else if( (pArg->iFlags & MEMOBJ_OBJ) != 0 ){
				if( !(nMask & VMSIG_OBJECT)
				 && !(nMask & VMSIG_ITERABLE)
				 && !(nMask & VMSIG_CALLABLE)
				 && !(nMask & VMSIG_CLASS) ){
					/* An object with __toString() still satisfies a string
					 * parameter in weak mode — php coerces it. */
					int bStringable = (nMask & VMSIG_STRING)
						&& PH7_ArgSatisfiesString(pArg);
					if( !bStringable ){
						zGiven = VmArgTypeName(pArg);
					}
				}else if( (nMask & VMSIG_CLASS)
				       && !(nMask & VMSIG_OBJECT)
				       && !(nMask & VMSIG_ITERABLE)
				       && !(nMask & VMSIG_CALLABLE)
				       && !(nMask & VMSIG_STRING) ){
					/* A class-typed parameter given an object of the WRONG class.
					 * Naming a class used to be enough to let ANY object through, so
					 * `date_modify($immutable)` and `timezone_name_get($date)`
					 * answered silently where php raises. Only decided when every
					 * class arm resolves to a declared class: an arm PHL does not
					 * declare cannot be judged, so the parameter stays unscreened. */
					if( !VmSigObjSatisfiesClass(pCtx->pVm,zType,nType,
						(ph7_class_instance *)pArg->x.pOther) ){
						zGiven = VmArgTypeName(pArg);
					}
				}else if( (nMask & VMSIG_CLASS) && (nMask & VMSIG_STRING)
				       && !(nMask & VMSIG_OBJECT)
				       && !(nMask & VMSIG_ITERABLE)
				       && !(nMask & VMSIG_CALLABLE) ){
					/* `Class|string`: an object of ANOTHER class passes only through
					 * the string arm, which takes a Stringable one in weak mode --
					 * `openssl_x509_parse(new stdClass)` is php's TypeError naming
					 * stdClass, not a quiet false */
					if( !VmSigObjSatisfiesClass(pCtx->pVm,zType,nType,
						(ph7_class_instance *)pArg->x.pOther)
					 && !PH7_ArgSatisfiesString(pArg) ){
						zGiven = VmArgTypeName(pArg);
					}
				}
			}else if( (pArg->iFlags & MEMOBJ_NULL) != 0 ){
				/* php only DEPRECATES null for a non-nullable parameter; PHL rejects
				 * it (scope policy). A leading '?' or an explicit "null" arm in a
				 * union declares the parameter nullable. A "callable" parameter is
				 * left to the builtin's own callback check, which words the failure
				 * php's way ("must be a valid callback, no array or string given") —
				 * the same reason get_class_vars() sits on azSelfChecked[]. */
				if( zType[0] != '?'
				 && !(nMask & VMSIG_NULL)
				 && !(nMask & VMSIG_CALLABLE) ){
					zGiven = "null";
				}
			}else if( (pArg->iFlags & (MEMOBJ_STRING|MEMOBJ_INT|MEMOBJ_REAL|MEMOBJ_BOOL)) != 0
			       && ((nMask & VMSIG_CLASS)
			        || (nMask & VMSIG_OBJECT)) ){
				/* A SCALAR against a parameter that can only hold an INSTANCE —
				 * a named class, or the bare `object` keyword. Every other scalar
				 * pairing is left to weak-mode coercion, which is why nothing
				 * screened scalars here at all — but no coercion produces an
				 * instance, so php rejects this one. Found converting DateTime:
				 * `$d->diff('x')` and `new DateTime('now','UTC')` ran on with a
				 * string where php raises. The `object` half was still blind when
				 * WeakReference::create() declared the first such parameter, which
				 * also retires the "graceful degradation" NULL that spl_object_id(),
				 * spl_object_hash() and get_object_vars() used to answer. An arm a
				 * scalar CAN satisfy (a union with string/int/float/bool, or
				 * callable, which a string is) keeps the parameter unscreened —
				 * and so does an `array` arm, whose refusal php words from the
				 * builtin's own check rather than from the declared type
				 * (array_walk's `array|object &$array` says "must be of type
				 * array", not "of type array|object"). */
				if( !(nMask & VMSIG_STRING)
				 && !(nMask & VMSIG_INT)
				 && !(nMask & VMSIG_FLOAT)
				 && !(nMask & VMSIG_BOOL)
				 && !(nMask & VMSIG_TRUE)
				 && !(nMask & VMSIG_FALSE)
				 && !(nMask & VMSIG_ARRAY)
				 && !(nMask & VMSIG_CALLABLE) ){
					/* php's VALUE name, not the type's: a bool is reported as
					 * `true`/`false` (the rule Generator::throw()'s own check
					 * already followed, and which this screen now runs first). */
					zGiven = VmValueGivenName(pArg,zGivenBuf,sizeof(zGivenBuf));
				}else if( (pArg->iFlags & (MEMOBJ_STRING|MEMOBJ_NULL)) == MEMOBJ_STRING
				       && !(nMask & VMSIG_STRING)
				       && !(nMask & VMSIG_BOOL)
				       && !(nMask & VMSIG_TRUE)
				       && !(nMask & VMSIG_FALSE)
				       && !(nMask & VMSIG_ARRAY)
				       && !(nMask & VMSIG_CALLABLE)
				       && !PH7_MemObjStringIsNumeric(pArg) ){
					/* The one arm that let this STRING past is `int`/`float`, and it
					 * only takes a NUMERIC one — no coercion turns a string into an
					 * instance of the class arm beside it. `round(1.5, 0, "x")` is
					 * php's `must be of type RoundingMode|int, string given`; PHL
					 * narrowed it to mode 0 and reported the ValueError for an
					 * invalid MODE, which blames the wrong thing. The plain
					 * number-only spelling is screened by the STRING branch below;
					 * a class arm routes the same argument through here instead, so
					 * the rule has to be stated in both places. */
					zGiven = "string";
				}
			}else if( (pArg->iFlags & MEMOBJ_REAL) != 0
			       && (nMask & VMSIG_INTONLY)
			       && !VmDoubleFitsInt((double)pArg->rVal) ){
				/* A FLOAT against a parameter typed exactly `int` (or `?int`), and
				 * one no int can hold: a fraction, a magnitude past the signed
				 * 64-bit range, NaN or an infinity. php refuses every one of them
				 * (zend_parse_arg_long's ZEND_DOUBLE_FITS_LONG / is-integral pair,
				 * the fractional case with a deprecation PHL rejects outright by
				 * the scope policy) and the refusal is this screen's own wording.
				 *
				 * PH7_IntArgResolve has always said exactly this, but only for the
				 * builtins that CALL it from their own body — so `dechex(1.5)`
				 * answered '1', `array_fill(1.5,1,0)` filled from 1, and
				 * `strpos("abc","c",1e19)` took the offset as PHP_INT_MIN and
				 * reported a ValueError about a range it never had. Seventy-five
				 * `int` parameters across the signature table were unscreened that
				 * way, and a NATIVE METHOD has no body to call the helper from at
				 * all. Deciding it from the declared type covers both callee kinds
				 * from one place, and the per-builtin helper still stands for the
				 * message rows this screen cannot reach (the `azSelfChecked` set). */
				zGiven = "float";
			}else if( (pArg->iFlags & (MEMOBJ_STRING|MEMOBJ_NULL)) == MEMOBJ_STRING
			       && ((nMask & VMSIG_INT)
			        || (nMask & VMSIG_FLOAT))
			       && !(nMask & VMSIG_STRING)
			       && !(nMask & VMSIG_ARRAY)
			       && !(nMask & VMSIG_OBJECT)
			       && !(nMask & VMSIG_ITERABLE)
			       && !(nMask & VMSIG_CALLABLE)
			       && !(nMask & VMSIG_BOOL)
			       && !(nMask & VMSIG_CLASS) ){
				/* A STRING against a NUMBER-only parameter — `int`, `float`, or the
				 * `int|float` union, with no arm a string can satisfy. Weak mode
				 * coerces a NUMERIC one and php refuses every other — "x", "2abc"
				 * and "0x2" are all `must be of type int, string given` (rule 41: a
				 * numeric PREFIX is not enough, which is what SyStrIsNumeric would
				 * have accepted). Every BUILTIN with an int parameter already got
				 * this from PH7_IntArgResolve, called from its own body; a native
				 * METHOD has no body to call it from, so `ArrayIterator::seek('x')`
				 * seeked to 0, `DateTime::setTimestamp('abc')` set 0 and
				 * `DOMNodeList::item('zz')` answered element 0 — wrong ANSWERS,
				 * not missing errors. Screening the declared type here covers both
				 * callee kinds from one place.
				 *
				 * The FLOAT arm is the same hazard one type over, and it was the
				 * half nothing covered: PH7_IntArgResolve has no float twin, so a
				 * `float $num` builtin that did not hand-roll its own check simply
				 * converted the string to 0.0 and COMPUTED with it —
				 * `cos("nope")` answered `float(1)`, `sqrt("nope")` `float(0)`,
				 * `log("nope")` `float(-INF)`. Numbers with nothing wrong-looking
				 * about them, from input php refuses outright.
				 *
				 * The NULL rule stays where it is: PHL rejects null for a
				 * non-nullable parameter by the scope policy, where php deprecates. */
				if( !PH7_MemObjStringIsNumeric(pArg) ){
					zGiven = "string";
				}else if( (nMask & VMSIG_INTONLY) && !VmNumStrFitsInt(pArg) ){
					/* A NUMERIC string an int cannot hold — "1.5", "1e19",
					 * "99999999999999999999". php refuses all three (the fractional
					 * one after a deprecation the scope policy turns into the refusal), and PHL
					 * narrowed them silently: `dechex("1e19")` answered '1' and
					 * `str_repeat("a","99999999999999999999")` took PHP_INT_MAX as
					 * the count. Same wording, same position as the float arm above,
					 * because php reaches both through one ZPP macro. */
					zGiven = "string";
				}
			}else if( (pArg->iFlags & (MEMOBJ_STRING|MEMOBJ_INT|MEMOBJ_REAL|MEMOBJ_BOOL)) != 0
			       && (nMask & VMSIG_ARRAYONLY) ){
				/* A SCALAR against a parameter typed exactly `array`. No coercion
				 * produces one, so php refuses it -- but the screen exempted every
				 * `array` arm, union or not, and a whole family had no check of its
				 * own to fall back on: sort/rsort/ksort/krsort/shuffle and
				 * usort/uasort/uksort each answered `false` for `sort($notAnArray)`,
				 * which is also what they answer for a sort that genuinely failed.
				 * call_user_func_array('strlen', 'x') answered false too,
				 * iterator_apply RAN the callback, and getopt/hash/password_hash/
				 * password_needs_rehash/unserialize/fputcsv simply carried on with
				 * the string where an options ARRAY was declared.
				 *
				 * The builtins that DO check (array_keys, in_array, asort, ...) word
				 * it identically, so the screen only pre-empts them -- and corrects
				 * one detail on the way: their ph7_type_name() says "bool" where php
				 * names the VALUE, `true` or `false`. */
				zGiven = VmValueGivenName(pArg,zGivenBuf,sizeof(zGivenBuf));
			}else if( (pArg->iFlags & MEMOBJ_RES) != 0 ){
				/* A resource against a CLASS-typed parameter is refused too: every
				 * handle php 8 models as an object (XMLParser, CurlHandle, Socket,
				 * finfo, the zlib and hash contexts...) is one here as well, so a
				 * stream handed to deflate_add() is php's TypeError, not a quiet
				 * false. */
				if( !(nMask & VMSIG_RESOURCE)
				 && !(nMask & VMSIG_CALLABLE) ){
					/* ...and, as for a null, a callable parameter is the builtin's
					 * own callback check to refuse, in php's words ("must be a valid
					 * callback, no array or string given"). */
					zGiven = "resource";
				}
			}
			if( zGiven ){
				/* php's `object|array` parameters come from ONE ZPP macro
				 * (Z_PARAM_ARRAY_OR_OBJECT) and it names only "array" in the
				 * refusal — array_walk(null,…), current(null) and
				 * http_build_query(null) all say "must be of type array". The
				 * SCALAR branch above already encodes that rule by declining to
				 * screen at all; the null and resource branches do screen, so the
				 * reported type has to be corrected here instead. */
				if( (nMask & VMSIG_ARRAY) && (nMask & VMSIG_OBJECT) ){
					zType = "array";
					nType = (int)sizeof("array")-1;
				}
				if( pFunc->aSigParam ){
					/* php's ZPP parses the arguments IN ORDER: a `callable` parameter
					 * ahead of this one is judged first (`array_map("nope", 0)` names
					 * the callback, not the array). PHL leaves a callable to the
					 * builtin's own check, which a refusal here would never reach. */
					int iCb;
					for( iCb = 0 ; iCb < iArg && iCb < (int)pFunc->nSigParam ; ++iCb ){
						VmArgScreenParam *pCbP = &pFunc->aSigParam[iCb];
						if( (pCbP->nMask & VMSIG_CALLABLE) && !pCbP->bStub
						 && !((apArg[iCb]->iFlags & MEMOBJ_NULL)
						      && (pCbP->zType[0] == '?' || (pCbP->nMask & VMSIG_NULL))) ){
							char zCbName[64];
							sxi32 rcCb;
							int nCb = pCbP->nName < (int)sizeof(zCbName) - 1 ? pCbP->nName : (int)sizeof(zCbName) - 1;
							SyMemcpy(pCbP->zName,zCbName,(sxu32)nCb);
							zCbName[nCb] = 0;
							rcCb = PH7_CheckCallbackArg(pCtx,apArg[iCb],iCb + 1,zCbName,
								pCbP->zType[0] == '?' || (pCbP->nMask & VMSIG_NULL));
							if( rcCb != PH7_OK ){
								return rcCb;
							}
						}
					}
				}
				return PH7_VmThrowException(pCtx,"TypeError",
					"%z(): Argument #%d ($%.*s) must be of type %.*s, %s given",
					&pFunc->sName,iArg + 1,nName,zName,nType,zType,zGiven);
			}
		}
		/* A NaN reaching a parameter php declares `string`: php's ZPP coerces it
		 * (to "NAN") and warns `unexpected NAN value was coerced to string`, the
		 * same 8.5 diagnostic the cast and the concatenation raise. The builtin
		 * bodies read their argument with ph7_value_to_string, which is the SILENT
		 * conversion by design (the engine builds keys and messages with it), so
		 * the diagnostic belongs here, where the DECLARED type says a coercion is
		 * what is about to happen. A union that also accepts a NUMBER is left
		 * alone -- php keeps the float there and coerces nothing -- but
		 * `array|string`, the spelling str_replace()'s subject carries, does
		 * coerce and does warn. */
		if( (pArg->iFlags & (MEMOBJ_REAL|MEMOBJ_STRING)) == MEMOBJ_REAL
		 && PH7_IS_NAN((double)pArg->rVal)
		 && (nMask & VMSIG_STRING)
		 && !(nMask & VMSIG_FLOAT)
		 && !(nMask & VMSIG_INT)
		 && !(nMask & VMSIG_MIXED) ){
			PH7_VmThrowError(pCtx->pVm,0,PH7_CTX_WARNING,
				"unexpected NAN value was coerced to string");
		}
		/* A PATH parameter, once its type is settled: php's Z_PARAM_PATH refuses a
		 * NUL byte outright rather than letting the C API truncate at it. Raised
		 * after the type verdict because that is php's order — the coercion runs
		 * first, and only a value that could BE a path is asked whether it is a
		 * legal one. */
		if( iArg < 31 && (nPathMask & (1u<<iArg)) != 0 ){
			if( (pArg->iFlags & MEMOBJ_OBJ) != 0 && PH7_ArgSatisfiesString(pArg) ){
				/* A Stringable object: php coerces it and checks the RESULT, so
				 * `unlink($o)` with a __toString() returning a NUL-bearing name is
				 * the same ValueError. Converting IN PLACE is what keeps the
				 * accessor running exactly ONCE — the builtin then receives the
				 * string it would have produced itself. The argument a builtin sees
				 * is its own copy on every dispatch route (a direct call, a spread,
				 * both call_user_func forwards), so the caller's object is not
				 * retyped; strict mode never gets here, because a Stringable does
				 * not satisfy a `string` parameter there and the screen above has
				 * already refused it. */
				sxi32 rcConv = PH7_MemObjToStringUV(pArg);
				if( rcConv != SXRET_OK ){
					return rcConv; /* __toString() threw: php propagates it too */
				}
			}
			if( VmArgHasNulByte(pArg) ){
				return PH7_VmThrowException(pCtx,"ValueError",
					"%z(): Argument #%d ($%.*s) must not contain any null bytes",
					&pFunc->sName,iArg + 1,nName,zName);
			}
		}
	}
	return SXRET_OK;
}
/*
 * Builtins whose accepted arity is NOT a contiguous range, so the signature
 * cannot express it and the central too-many-arguments check must stay out of
 * the way: rand()/mt_rand() take 0 OR 2 arguments (never 1), and php words the
 * violation "expects exactly 2 arguments, 3 given" from their own check rather
 * than the ZPP "at most". They validate themselves; leaving bHasMaxArg at 0
 * keeps their message php-faithful.
 */
static int VmBuiltinSelfValidatesArity(const char *zName)
{
	static const char *const azSelf[] = { "rand", "mt_rand" };
	sxu32 i;
	for( i = 0 ; i < SX_ARRAYSIZE(azSelf) ; i++ ){
		sxu32 nSelf = SyStrlen(azSelf[i]);
		if( SyStrlen(zName) == nSelf && SyStrncmp(zName,azSelf[i],nSelf) == 0 ){
			return 1;
		}
	}
	return 0;
}
/*
 * One parameter of a declared signature, for the named-argument binder below.
 */
typedef struct VmSigParam VmSigParam;
struct VmSigParam
{
	const char *zName; int nName;   /* without the '$' */
	const char *zDef;  int nDef;    /* default TEXT, or 0 when the parameter is required */
	int bVariadic;
};
/*
 * Split a signature into its parameters: the NAME each one binds by and the default
 * TEXT to fall back on. The scan is VmDeriveArityFromSig's, kept apart because that one
 * only counts; a quoted default (`string $separator = ','`) hides a comma, which is why
 * both go through VmSigSkipQuoted.
 */
static int VmSigParams(const char *zSig,VmSigParam *aOut,int nMax)
{
	const char *zCur = zSig;
	const char *zStart = zSig;
	int n = 0;
	for(;;){
		if( zCur[0] == '\'' || zCur[0] == '"' ){
			zCur = VmSigSkipQuoted(zCur);
			if( zCur[0] != '\0' ){
				zCur++;
			}
			continue;
		}
		if( zCur[0] == '\0' || zCur[0] == ',' ){
			const char *z = zStart;
			const char *zEnd = zCur;
			if( n < nMax ){
				VmSigParam *p = &aOut[n];
				const char *zEq = 0;
				const char *zDollar = 0;
				p->zName = 0; p->nName = 0; p->zDef = 0; p->nDef = 0; p->bVariadic = 0;
				for( ; z < zEnd ; z++ ){
					if( z[0] == '$' && zDollar == 0 ){
						zDollar = z + 1;
					}else if( z[0] == '=' && zEq == 0 ){
						zEq = z + 1;
					}else if( z[0] == '.' && z + 2 < zEnd && z[1] == '.' && z[2] == '.' ){
						p->bVariadic = 1;
					}
				}
				if( zDollar ){
					const char *zStop = zEq ? zEq - 1 : zEnd;
					const char *zN = zDollar;
					while( zN < zStop && zN[0] != ' ' && zN[0] != '=' ){
						zN++;
					}
					p->zName = zDollar;
					p->nName = (int)(zN - zDollar);
				}
				if( zEq ){
					while( zEq < zEnd && zEq[0] == ' ' ){
						zEq++;
					}
					p->zDef = zEq;
					p->nDef = (int)(zEnd - zEq);
					while( p->nDef > 0 && p->zDef[p->nDef-1] == ' ' ){
						p->nDef--;
					}
				}
				if( p->nName > 0 ){
					n++;
				}
			}
			if( zCur[0] == '\0' ){
				break;
			}
			zCur++;
			zStart = zCur;
			continue;
		}
		zCur++;
	}
	return n;
}
/*
 * Materialize a signature default's TEXT into pOut, for a parameter a NAMED call
 * skipped.
 *
 * The reduction itself is Reflection's (PH7_VmSigDefaultToValue): a default is
 * read off the SAME signature string getDefaultValue() reads, so it has to mean
 * the same thing at both doors, and this one used to carry a smaller reader of
 * its own -- see the note over PH7_VmSigDefaultToValue for what the two
 * disagreed about. Two cases stay here: `[]`, whose value is a hashmap rather
 * than a scalar, and the `= ?` marker -- php's UNKNOWN default, every one of them
 * (isDefaultValueAvailable() is false for all, swept 1 Nov 2026) -- which answers 0
 * so the caller raises php's `must be passed explicitly` rather than inventing a
 * value.
 */
static int VmSigDefaultValue(ph7_context *pCtx,const VmSigParam *pParam,ph7_value *pOut)
{
	const char *z = pParam->zDef;
	int n = pParam->nDef;
	if( z == 0 || n < 1 || (n == 1 && z[0] == '?') ){
		return 0;
	}
	if( n == 2 && z[0] == '[' && z[1] == ']' ){
		ph7_hashmap *pMap = PH7_NewHashmap(pCtx->pVm,0,0);
		if( pMap == 0 ){
			return 0;
		}
		PH7_MemObjRelease(pOut);
		pOut->x.pOther = pMap;
		MemObjSetType(pOut,MEMOBJ_HASHMAP);
		return 1;
	}
	return PH7_VmSigDefaultToValue(pCtx,z,n,pOut);
}
/*
 * Bind a call's NAMED arguments to the callee's declared parameter POSITIONS.
 *
 * A compiled function does this from its parameter records (VmResolveNamedArgs); a host
 * function and a native method have none, so every named argument was simply passed in the
 * order it was WRITTEN. `str_pad(length: 5, string: "x")` reached the builtin as
 * ("x" at #2, 5 at #1) and reported a TypeError, and — worse, because it is silent —
 * `str_pad("x", 5, pad_type: STR_PAD_LEFT)` bound the flag as $pad_string and answered
 * "x0000" where php answers "    x". Both spellings are php 8.0 syntax, and the whole
 * ~650-builtin surface plus every native method was affected.
 *
 * The declared signature is the source of names, defaults and positions — the same string
 * Reflection prints. Rewrites pArgSet (the caller's argument vector is scratch it owns;
 * it is REBUILT rather than written in place, because a skipped default can make the
 * bound vector longer than the one written) and *pnArg, and answers SXRET_OK, or throws
 * php's Error and returns its status.
 *
 * A VARIADIC tail cannot be named: php leaves it out of the parameters a name is looked up
 * in, so a name matching no declared parameter -- the tail's own included -- is an EXTRA,
 * collected by name after the positional actuals. Those land at the end of the vector,
 * *pnExtra counts them, and pTail becomes a copy of pMap naming each slot of the bound
 * vector (its aNames is the caller's to free), so a forwarding builtin can hand them on
 * keyed. Whether the callee TAKES extras at all is its own ZPP's question in php, asked
 * at a moment of its own, so it is the caller's (PH7_VmBuiltinExtraNamedRule).
 */
PH7_PRIVATE sxi32 PH7_VmBindNamedArgsToSig(
	ph7_context *pCtx,      /* Call context (for the throws) */
	ph7_user_func *pFunc,   /* Callee: its zSig names the parameters */
	VmCallArgMap *pMap,     /* Call-site map; its aNames[] are per ACTUAL slot */
	SySet *pArgSet,         /* IN/OUT: argument vector (ph7_value *) */
	int *pnArg,             /* IN/OUT: argument count */
	int *pnExtra,           /* OUT: trailing actuals that are unknown-name extras */
	VmCallArgMap *pTail     /* OUT: the bound vector's names, when *pnExtra > 0 */
	)
{
	/* php's own stubs top out well under this; a signature with more parameters simply
	 * keeps the positional binding it had. */
#define VM_SIG_MAX_PARAM 32
	VmSigParam aParam[VM_SIG_MAX_PARAM];
	ph7_value *apBound[VM_SIG_MAX_PARAM];
	ph7_value *apTail[VM_SIG_MAX_PARAM];
	ph7_value *apExtra[VM_SIG_MAX_PARAM];
	SyString aTailName[VM_SIG_MAX_PARAM];
	ph7_value **apArg;
	int nParam,nDecl,nArg,i,nLast,nTail,nExtra,bNamedSeen,nPos,nNamedHigh;
	sxu32 nNamedRun;
	*pnExtra = 0;
	if( pFunc == 0 || pFunc->zSig == 0 || pMap == 0 || pMap->bHasNamed == 0 ){
		return SXRET_OK;
	}
	nArg = *pnArg;
	if( nArg < 1 || nArg > VM_SIG_MAX_PARAM ){
		return SXRET_OK;
	}
	nParam = VmSigParams(pFunc->zSig,aParam,VM_SIG_MAX_PARAM);
	if( nParam < 1 ){
		return SXRET_OK;
	}
	nDecl = aParam[nParam-1].bVariadic ? nParam - 1 : nParam;
	apArg = (ph7_value **)SySetBasePtr(pArgSet);
	for( i = 0 ; i < nDecl ; ++i ){
		apBound[i] = 0;
	}
	nLast = -1;
	nTail = 0;
	nExtra = 0;
	bNamedSeen = 0;
	nPos = 0;
	nNamedHigh = 0;
	nNamedRun = 0;
	for( i = 0 ; i < nArg ; ++i ){
		int p;
		if( i < (int)pMap->nTotal && pMap->aNames[i].nByte > 0 ){
			SyString *pName = &pMap->aNames[i];
			bNamedSeen = 1;
			nNamedRun = pMap->aRun ? pMap->aRun[i] : 0;
			for( p = 0 ; p < nDecl ; ++p ){
				if( (int)pName->nByte == aParam[p].nName
				 && SyMemcmp(pName->zString,aParam[p].zName,pName->nByte) == 0 ){
					break;
				}
			}
			if( p >= nDecl ){
				if( nDecl == nParam ){
					return PH7_VmThrowException(pCtx,"Error",
						"Unknown named parameter $%z",pName);
				}
				/* php's variadic collects the extras by name AFTER every positional
				 * one, whichever unpack wrote them first. */
				apExtra[nExtra] = apArg[i];
				aTailName[nExtra] = *pName;
				nExtra++;
				continue;
			}
			if( apBound[p] ){
				return PH7_VmThrowException(pCtx,"Error",
					"Named parameter $%z overwrites previous argument",pName);
			}
			if( p >= nNamedHigh ){
				nNamedHigh = p + 1;
			}
		}else if( bNamedSeen && (pMap->aRun == 0 || pMap->aRun[i] == nNamedRun) ){
			/* A positional argument after a named one inside ONE unpack (or one
			 * rebuilt array): php's Error, worded by where the list came from. */
			return PH7_VmThrowException(pCtx,"Error",pMap->bFromUnpack
				? "Cannot use positional argument after named argument during unpacking"
				: "Cannot use positional argument after named argument");
		}else{
			/* A later unpack's positional argument binds after the highest parameter
			 * a name filled (zend's num_args), not at the place it was written. */
			p = nPos > nNamedHigh ? nPos : nNamedHigh;
			nPos = p + 1;
		}
		if( p >= nDecl ){
			/* More positional arguments than the signature knows (or a variadic's
			 * tail): kept after the bound ones, so a hole a name jumped over is
			 * still php's `not passed` before the arity screen counts them. */
			apTail[nTail] = apArg[i];
			nTail++;
			continue;
		}
		apBound[p] = apArg[i];
		if( p > nLast ){
			nLast = p;
		}
	}
	for( i = 0 ; i <= nLast ; ++i ){
		if( apBound[i] == 0 ){
			ph7_value *pDef = ph7_context_new_scalar(pCtx);
			if( pDef == 0 || !VmSigDefaultValue(pCtx,&aParam[i],pDef) ){
				SyString sName;
				SyStringInitFromBuf(&sName,aParam[i].zName,(sxu32)aParam[i].nName);
				if( aParam[i].nDef == 1 && aParam[i].zDef[0] == '?' ){
					/* optional, but with no default php can state (its stub's UNKNOWN) */
					return PH7_VmThrowException(pCtx,"ArgumentCountError",
						"%z(): Argument #%d ($%z) must be passed explicitly, because the default value is not known",
						&pFunc->sName,i + 1,&sName);
				}
				return PH7_VmThrowException(pCtx,"ArgumentCountError",
					"%z(): Argument #%d ($%z) not passed",&pFunc->sName,i + 1,&sName);
			}
			apBound[i] = pDef;
		}
	}
	if( nExtra > 0 ){
		sxu32 nName = (sxu32)(nLast + 1 + nTail + nExtra);
		SyString *aName = (SyString *)SyMemBackendAlloc(&pCtx->pVm->sAllocator,
			nName * sizeof(SyString));
		if( aName == 0 ){
			return SXRET_OK;
		}
		SyZero(aName,(sxu32)((nLast + 1 + nTail) * sizeof(SyString)));
		for( i = 0 ; i < nExtra ; ++i ){
			aName[nLast + 1 + nTail + i] = aTailName[i];
		}
		*pTail = *pMap;
		pTail->bArgShapes = 0;
		pTail->nNonLvalMask = 0;
		pTail->nTempCallMask = 0;
		pTail->nTempDimMask = 0;
		pTail->nTotal = nName;
		pTail->aNames = aName;
		pTail->aRun = 0; /* the bound vector is one run: every extra is after the positionals */
		*pnExtra = nExtra;
	}
	SySetReset(pArgSet);
	for( i = 0 ; i <= nLast ; ++i ){
		SySetPut(pArgSet,(const void *)&apBound[i]);
	}
	for( i = 0 ; i < nTail ; ++i ){
		SySetPut(pArgSet,(const void *)&apTail[i]);
	}
	for( i = 0 ; i < nExtra ; ++i ){
		SySetPut(pArgSet,(const void *)&apExtra[i]);
	}
	*pnArg = (int)SySetUsed(pArgSet);
	return SXRET_OK;
}
/*
 * What a builtin does with the unknown-name EXTRAS the binder above collected past its
 * variadic signature, and WHEN -- php answers from the callee's own parameter parsing, so
 * the moment depends on how its C code parses, not on its stub. Derived from php 8.5 by
 * calling every variadic builtin with one extra, with and without a wrong-typed first
 * argument:
 *
 *   VM_XNAMED_TAKE          the forwards (Z_PARAM_VARIADIC_WITH_NAMED), which hand the
 *                           extras on keyed. forward_static_call() is NOT one. Closure's
 *                           __invoke is, but carries no signature to collect against.
 *   VM_XNAMED_BEFORE_ARITY  the old-style `zend_parse_parameters("+f")` parsers, which
 *                           refuse while reading their spec: `array_intersect(zz: 1)` is
 *                           the refusal where `sprintf(zz: 1)` is "expects at least 1".
 *   VM_XNAMED_BEFORE_TYPES  parsers that read the whole list as the variadic, so the
 *                           stub's declared `array $array` is not screened before it.
 *   VM_XNAMED_REFUSE        everything else: the declared parameters' screens first.
 */
PH7_PRIVATE int PH7_VmBuiltinExtraNamedRule(const SyString *pName)
{
	static const struct { const char *zName; int iRule; } aRule[] = {
		{ "call_user_func",              VM_XNAMED_TAKE },
		{ "Closure::call",               VM_XNAMED_TAKE },
		{ "Fiber::start",                VM_XNAMED_TAKE },
		{ "ReflectionFunction::invoke",  VM_XNAMED_TAKE },
		{ "ReflectionMethod::invoke",    VM_XNAMED_TAKE },
		{ "ReflectionClass::newInstance",VM_XNAMED_TAKE },
		{ "array_diff_assoc",            VM_XNAMED_BEFORE_ARITY },
		{ "array_diff_key",              VM_XNAMED_BEFORE_ARITY },
		{ "array_diff_uassoc",           VM_XNAMED_BEFORE_ARITY },
		{ "array_diff_ukey",             VM_XNAMED_BEFORE_ARITY },
		{ "array_intersect",             VM_XNAMED_BEFORE_ARITY },
		{ "array_intersect_assoc",       VM_XNAMED_BEFORE_ARITY },
		{ "array_intersect_key",         VM_XNAMED_BEFORE_ARITY },
		{ "array_intersect_uassoc",      VM_XNAMED_BEFORE_ARITY },
		{ "array_intersect_ukey",        VM_XNAMED_BEFORE_ARITY },
		{ "array_udiff",                 VM_XNAMED_BEFORE_ARITY },
		{ "array_udiff_assoc",           VM_XNAMED_BEFORE_ARITY },
		{ "array_udiff_uassoc",          VM_XNAMED_BEFORE_ARITY },
		{ "array_uintersect",            VM_XNAMED_BEFORE_ARITY },
		{ "array_uintersect_assoc",      VM_XNAMED_BEFORE_ARITY },
		{ "array_uintersect_uassoc",     VM_XNAMED_BEFORE_ARITY },
		{ "register_shutdown_function",  VM_XNAMED_BEFORE_ARITY },
		{ "register_tick_function",      VM_XNAMED_BEFORE_ARITY },
		{ "array_diff",                  VM_XNAMED_BEFORE_TYPES },
		{ "array_replace",               VM_XNAMED_BEFORE_TYPES },
		{ "array_replace_recursive",     VM_XNAMED_BEFORE_TYPES },
	};
	sxu32 i;
	for( i = 0 ; i < SX_ARRAYSIZE(aRule) ; ++i ){
		sxu32 nByte = SyStrlen(aRule[i].zName);
		if( pName->nByte == nByte
		 && SyStrnicmp(pName->zString,aRule[i].zName,nByte) == 0 ){
			return aRule[i].iRule;
		}
	}
	return VM_XNAMED_REFUSE;
}
/*
 * php's refusal of the extras, raised from inside the callee: the internal frame is on
 * the trace, and a native method is named with its class.
 */
PH7_PRIVATE sxi32 PH7_VmRefuseExtraNamed(ph7_context *pCtx,ph7_user_func *pFunc)
{
	return PH7_VmThrowException(pCtx,"ArgumentCountError",
		"%z() does not accept unknown named parameters",&pFunc->sName);
}
/*
 * Name the Nth (0-based) parameter of a declared signature, without the '$'.
 *
 * The signature string is the only place a host function's parameter names live, and
 * php puts them in diagnostics — `sort(): Argument #1 ($array) …`. Answers 0 when the
 * signature has no such parameter (or none with a name).
 */
PH7_PRIVATE int PH7_VmSigParamName(const char *zSig,int nPos,SyString *pOut)
{
	VmSigParam aParam[VM_SIG_MAX_PARAM];
	int nParam;
	if( zSig == 0 || nPos < 0 || nPos >= VM_SIG_MAX_PARAM ){
		return 0;
	}
	nParam = VmSigParams(zSig,aParam,VM_SIG_MAX_PARAM);
	if( nPos >= nParam || aParam[nPos].nName < 1 ){
		return 0;
	}
	if( aParam[nPos].bVariadic ){
		/* php's get_function_arg_name() answers NULL past `num_args`, which
		 * counts the non-variadic parameters alone -- so an actual absorbed by
		 * a `...` tail is named in no diagnostic (`sscanf(): Argument #3 must
		 * be passed by reference, value given`, with no ` ($vars)`). */
		return 0;
	}
	SyStringInitFromBuf(pOut,aParam[nPos].zName,(sxu32)aParam[nPos].nName);
	return 1;
}
/*
 * Where a NAME binds in a host function's signature, for the screen that refuses it at
 * its send (PH7_OP_NAMED_SEND): the 0-based position of the declared, non-variadic
 * parameter it names, or -1 when it names none. *pbVariadic says whether a `...` tail
 * would collect an unknown one instead. -2 when the signature cannot be read the way
 * PH7_VmBindNamedArgsToSig reads it, which leaves the name to the call.
 */
PH7_PRIVATE int PH7_VmSigNamedParam(const char *zSig,const SyString *pName,int *pbVariadic)
{
	VmSigParam aParam[VM_SIG_MAX_PARAM];
	int nParam,nDecl,p;
	*pbVariadic = 0;
	if( zSig == 0 ){
		return -2;
	}
	if( zSig[0] == 0 ){
		/* `time()`: a function declaring no parameter refuses every name at its send,
		 * where the binder stands down and leaves the call its arity screen. */
		return -1;
	}
	nParam = VmSigParams(zSig,aParam,VM_SIG_MAX_PARAM);
	if( nParam < 1 || nParam > VM_SIG_MAX_PARAM ){
		return -2;
	}
	nDecl = aParam[nParam-1].bVariadic ? nParam - 1 : nParam;
	*pbVariadic = nDecl < nParam;
	for( p = 0 ; p < nDecl ; ++p ){
		if( (int)pName->nByte == aParam[p].nName
		 && SyMemcmp(pName->zString,aParam[p].zName,pName->nByte) == 0 ){
			return p;
		}
	}
	return -1;
}
/*
 * A `&` in a builtin's signature is not always php's ZEND_SEND_ARG_BY_REF.
 *
 * php has a second mode, ZEND_SEND_PREFER_REF: bind by reference when the argument IS a
 * variable, and otherwise take it by value without a word. Reflection prints those
 * parameters as by-reference like any other and PHL's signature string cannot say which
 * mode a `&` means, so the two are told apart here. Probed value-for-value against php
 * 8.5 over every `&` row PHL declares (41 of them): all but extract() refuse a
 * non-variable, and extract() answers `int(1)` for `extract(['q' => 1])`.
 *
 * array_multisort() is listed with it because it is php's other prefer-ref builtin and
 * PHL will need this the day it gains one (it is a MISSING builtin today).
 */
PH7_PRIVATE int VmBuiltinPrefersRef(SyString *pName)
{
	static const char *const azPreferRef[] = { "extract", "array_multisort" };
	sxu32 i;
	for( i = 0 ; i < SX_ARRAYSIZE(azPreferRef) ; ++i ){
		sxu32 nByte = SyStrlen(azPreferRef[i]);
		if( pName->nByte == nByte
		 && SyMemcmp(pName->zString,azPreferRef[i],nByte) == 0 ){
			return 1;
		}
	}
	return 0;
}
/*
 * php refuses a by-reference argument at the CALL, before the callee's ZPP runs, and it
 * decides from the argument's SHAPE, not from its value: `sort([3,1])`, `usort('x',$cb)`
 * and `preg_match($p,$s,'lit')` are all
 * `Error: sort(): Argument #1 ($array) could not be passed by reference`.
 *
 * The call site's compile-time shape mask (VmCallArgMap.nNonLvalMask) is what says so.
 * Only five builtins raised anything before this, from their own bodies, on the runtime
 * `nIdx == SXU32_HIGH` signal — which cannot tell a literal from the result of a call, a
 * shape php ACCEPTS with a notice. The thirty other `&` rows answered `true`/`false`/an
 * int: the same answers they give for work they really did.
 *
 * Skipped when the call site has no shape mask (a spread, an indirect dispatch through
 * call_user_func, an engine-synthesized call) or uses named arguments (which rebind
 * positions the mask is indexed by). The by-ref positions come from the same declared
 * signature everything else here reads.
 */
PH7_PRIVATE sxi32 PH7_VmScreenByRefArgShapes(
	ph7_context *pCtx,     /* Call context (for the throw) */
	ph7_user_func *pFunc,  /* Callee: its zSig names and marks the parameters */
	VmCallArgMap *pMap,    /* Call-site map, or 0 */
	int nGiven,            /* Argument count */
	ph7_value **apArg      /* Arguments */
	)
{
	VmSigParam aParam[VM_SIG_MAX_PARAM];
	int nParam,n;
	/* The by-ref mask first: it is 0 for all but 41 of the ~650 host functions, so
	 * every other call leaves through one test. */
	if( pFunc == 0 || pFunc->nByRefMask == 0 || pFunc->zSig == 0 || nGiven < 1 ){
		return SXRET_OK;
	}
	if( pMap == 0 || !pMap->bArgShapes || pMap->bHasNamed ){
		return SXRET_OK;
	}
	if( (pMap->nNonLvalMask | pMap->nTempCallMask | pMap->nTempDimMask) == 0 ){
		return SXRET_OK;
	}
	if( VmBuiltinPrefersRef(&pFunc->sName) ){
		return SXRET_OK;
	}
	nParam = VmSigParams(pFunc->zSig,aParam,VM_SIG_MAX_PARAM);
	for( n = 0 ; n < nGiven && n < 31 ; ++n ){
		if( (pFunc->nByRefMask & (1u << n)) == 0 ){
			continue;
		}
		if( pMap->nTempDimMask & (1u << n) ){
			/* `sort([3, 1][0])`: an element of a temporary, fetched for writing */
			return PH7_VmThrowException(pCtx,"Error","Cannot use temporary expression in write context");
		}
		if( (pMap->nNonLvalMask & (1u << n)) == 0 ){
			/* Not a refusal — but a CALL result in this position is php's notice,
			 * and then the builtin operates on the temporary. */
			PH7_VmArgTempCallNotice(pCtx->pVm,pMap,(sxu32)n,apArg[n]);
			continue;
		}
		/* php names the parameter only when the position is a DECLARED one:
		 * get_function_arg_name() answers NULL past `num_args`, which counts
		 * the non-variadic parameters alone. So an actual absorbed by a `&...`
		 * tail (sscanf's `&...$vars`) is refused without a name. */
		if( n < nParam && aParam[n].nName > 0 && !aParam[n].bVariadic ){
			return PH7_VmThrowException(pCtx,"Error",
				"%z(): Argument #%d ($%.*s) could not be passed by reference",
				&pFunc->sName,n + 1,aParam[n].nName,aParam[n].zName);
		}
		return PH7_VmThrowException(pCtx,"Error",
			"%z(): Argument #%d could not be passed by reference",
			&pFunc->sName,n + 1);
	}
	return SXRET_OK;
}
/*
 * D1: derive a by-reference position bitmask from a php-style signature string.
 * Bit N is set when positional parameter N is declared by-reference (a `&` appears
 * anywhere in that comma-separated parameter, e.g. `&$matches`, `&...$vars`). Only
 * the first 31 positions are representable; a by-ref parameter past that is rare
 * for a builtin and simply not tracked here. The scan mirrors VmDeriveArityFromSig.
 */
PH7_PRIVATE sxu32 VmDeriveByRefMaskFromSig(const char *zSig)
{
	sxu32 mask = 0;
	int n = 0;       /* current parameter index */
	int bSeen = 0;   /* current parameter has non-space content */
	int bRef = 0;    /* current parameter carries a by-ref `&` */
	int bVar = 0;    /* current parameter is a `...` variadic */
	int bTailRef = 0;/* the LAST parameter was a by-ref variadic */
	const char *zCur = zSig;
	for(;;){
		if( zCur[0] == '\'' || zCur[0] == '"' ){
			bSeen = 1;
			zCur = VmSigSkipQuoted(zCur);
			if( zCur[0] != '\0' ){
				zCur++;
			}
			continue;
		}
		if( zCur[0] == '\0' || zCur[0] == ',' ){
			if( bSeen ){
				if( bRef && n < 31 ){
					mask |= (1u << n);
				}
				bTailRef = (bRef && bVar);
				n++;
			}
			if( zCur[0] == '\0' ){
				break;
			}
			bSeen = bRef = bVar = 0;
			zCur++;
			continue;
		}
		if( zCur[0] != ' ' ){
			bSeen = 1;
		}
		if( zCur[0] == '&' ){
			bRef = 1;
		}
		if( zCur[0] == '.' && zCur[1] == '.' && zCur[2] == '.' ){
			/* A `...` tail, not a numeric default's decimal point. */
			bVar = 1;
		}
		zCur++;
	}
	if( bTailRef && n > 0 && n <= 31 ){
		/* A by-ref `&...` tail absorbs every later actual (array_multisort's
		 * `&...$rest`): without this, the deferred-argument resolver read the
		 * tail positions as by-VALUE and warned `Undefined variable` on an
		 * undefined actual php binds silently. */
		mask |= ~((1u << (n - 1)) - 1u);
	}
	return mask;
}
PH7_PRIVATE void VmSetBuiltinSignatures(ph7_vm *pVm)
{
	sxu32 n;
	for( n = 0 ; n < SX_ARRAYSIZE(aBuiltinSig) ; n++ ){
		SyHashEntry *pEntry = SyHashGet(&pVm->hHostFunction,
			(const void *)aBuiltinSig[n].zName,(sxu32)SyStrlen(aBuiltinSig[n].zName));
		if( pEntry ){
			ph7_user_func *pFunc = (ph7_user_func *)pEntry->pUserData;
			sxi16 nMin = 0, nMax = 0;
			sxu8 bAtLeast = 0, bHasMax = 0;
			pFunc->zSig = aBuiltinSig[n].zSig;
			pFunc->zRet = aBuiltinSig[n].zRet[0] ? aBuiltinSig[n].zRet : 0;
			pFunc->nByRefMask = VmDeriveByRefMaskFromSig(pFunc->zSig);
			VmDeriveArityFromSig(pFunc->zSig,&nMin,&bAtLeast,&nMax,&bHasMax);
			/* The MAXIMUM always comes from the signature: the curated override
			 * table speaks only to the minimum (and its wording). */
			pFunc->nMaxArg = nMax;
			pFunc->bHasMaxArg = (sxu8)(VmBuiltinSelfValidatesArity(aBuiltinSig[n].zName) ? 0 : bHasMax);
			if( pFunc->nMinArg < 1 ){
				/* VmSetBuiltinArity() ran first: a non-zero minimum here means the
				 * curated override already spoke for this builtin, so leave it. */
				pFunc->nMinArg = nMin;
				pFunc->bAtLeast = bAtLeast;
			}
		}
	}
}
/*
 * Signature lookup by function name, for the reflection layer: embedded-PHP
 * builtins (max/min/Exception methods...) are ph7_vm_func instances, not
 * host functions, so they miss the VmSetBuiltinSignatures stamping and pull
 * their row on demand here. Linear scan — reflection-path only.
 */
PH7_PRIVATE const char * PH7_VmBuiltinSigLookup(const char *zName,sxu32 nLen,const char **pzRet)
{
	sxu32 n;
	if( pzRet ){
		*pzRet = 0;
	}
	for( n = 0 ; n < SX_ARRAYSIZE(aBuiltinSig) ; n++ ){
		if( SyStrlen(aBuiltinSig[n].zName) == nLen
		 && SyMemcmp(aBuiltinSig[n].zName,zName,nLen) == 0 ){
			if( pzRet && aBuiltinSig[n].zRet[0] ){
				*pzRet = aBuiltinSig[n].zRet;
			}
			return aBuiltinSig[n].zSig;
		}
	}
	return 0;
}
/*
 * Write a value back to the caller's variable through a builtin argument's
 * stack-slot nIdx — the shared write-back for builtin by-reference
 * out-parameters (preg_match $matches, preg_replace &$count, similar_text
 * &$percent, ...).
 *
 * For a positional out-param argument the call compiler auto-vivifies known
 * by-reference out-params (see GenStateByRefBuiltinMask in compile.c), so a
 * bare undefined variable, an array subscript, and a declared/untyped
 * property all arrive with a real nIdx and are written back here, matching
 * PHP's reference semantics.
 *
 * nIdx stays SXU32_HIGH and the write-back to the caller is skipped (the
 * value still lands in the local stack slot) when the argument cannot expose
 * a stable memobj slot: a literal, a function-call result, a subscript of a
 * non-lvalue parent (foo()['k']), or any variable in a call that also uses
 * named or spread arguments (compile-time positions no longer map to the
 * runtime arg slots, so the compiler conservatively does not vivify). An
 * uninitialized typed property is also not wired (it throws before the
 * write) -- see the recorded deferrals.
 */
PH7_PRIVATE void PH7_VmStoreArgByRef(ph7_vm *pVm,ph7_value *pArg,ph7_value *pNewVal)
{
	if( pArg->nIdx != SXU32_HIGH ){
		ph7_value *pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pArg->nIdx);
		if( pObj && PH7_VM_STORE_FILTERED(pVm,pArg->nIdx) ){
			/* A typed property behind the reference: php's zend_try_assign_typed_ref
			 * coerces the answer to the property's type or refuses it, and a refused
			 * answer is not stored. The builtin itself carries on, as php's does
			 * (its return value is lost to the exception). */
			ph7_value sVal;
			sxi32 rc;
			PH7_MemObjInit(pVm,&sVal);
			PH7_MemObjStore(pNewVal,&sVal);
			rc = VmEnforcePropertyTypeOnStore(&(*pVm),pArg->nIdx,&sVal,VM_TYPED_STORE_VIA_REF);
			if( rc == SXRET_OK ){
				pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pArg->nIdx);
				if( pObj ){
					PH7_MemObjStore(&sVal,pObj);
				}
			}else{
				VmBoundaryPark(&(*pVm),rc);
			}
			PH7_MemObjRelease(&sVal);
		}else if( pObj ){
			if( (pObj->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_OBJ)) && pNewVal != pArg
			 && !((pNewVal->iFlags & (MEMOBJ_HASHMAP|MEMOBJ_OBJ)) && pNewVal->x.pOther == pObj->x.pOther) ){
				/* php's ZEND_TRY_ASSIGN_REF_*: the old value goes first, and a
				 * destructor it runs reads the variable -- and the argument -- as
				 * null; the answer is stored after. */
				ph7_value sOld,sNull;
				PH7_MemObjInit(pVm,&sOld);
				PH7_MemObjStore(pObj,&sOld);
				PH7_MemObjInit(pVm,&sNull);
				PH7_MemObjStore(&sNull,pObj);
				PH7_MemObjRelease(pArg);
				PH7_MemObjRelease(&sOld);
				pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pArg->nIdx);
			}
			if( pObj ){
				PH7_MemObjStore(pNewVal,pObj);
			}
		}
	}
	PH7_MemObjStore(pNewVal,pArg);
}
/*
 * php's zend_try_array_init(): a builtin that hands back an ARRAY through a
 * by-reference parameter empties it as soon as its arguments are read, before it
 * does any work. The variable holds NULL while its old value is released -- a
 * destructor that reads it sees null -- and then an empty array, which is what a
 * caller reads back when the builtin goes on to fail. The builtin still stores its
 * answer with PH7_VmStoreArgByRef at the end.
 *
 * A typed property behind the reference takes the empty array through its type
 * check instead, and one that refuses an array refuses it HERE: the TypeError is
 * parked and the answer is FALSE, on which the builtin returns without doing its
 * work (php's RETURN_THROWS).
 */
PH7_PRIVATE int PH7_VmArrayInitArgByRef(ph7_context *pCtx,ph7_value *pArg)
{
	ph7_vm *pVm = pCtx->pVm;
	ph7_value sOld,sNull,sEmpty;
	ph7_hashmap *pMap;
	ph7_value *pObj;
	if( pArg == 0 || pArg->nIdx == SXU32_HIGH ){
		return TRUE;
	}
	pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pArg->nIdx);
	if( pObj == 0 ){
		return TRUE;
	}
	if( PH7_VM_STORE_FILTERED(pVm,pArg->nIdx) ){
		sxi32 rc;
		pMap = PH7_NewHashmap(pVm,0,0);
		if( pMap == 0 ){
			return TRUE;
		}
		PH7_MemObjInit(pVm,&sEmpty);
		sEmpty.x.pOther = pMap;
		MemObjSetType(&sEmpty,MEMOBJ_HASHMAP);
		rc = VmEnforcePropertyTypeOnStore(&(*pVm),pArg->nIdx,&sEmpty,VM_TYPED_STORE_VIA_REF);
		if( rc != SXRET_OK ){
			PH7_MemObjRelease(&sEmpty);
			VmBoundaryPark(&(*pVm),rc);
			return FALSE;
		}
		pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pArg->nIdx);
		if( pObj ){
			PH7_MemObjStore(&sEmpty,pObj);
		}
		PH7_MemObjRelease(&sEmpty);
		return TRUE;
	}
	if( pObj->iFlags & MEMOBJ_STRING ){
		/* Another argument may BORROW these bytes -- `parse_str($q, $q)` reads its
		 * query straight out of $q -- so they move to a value the call owns, freed
		 * when the builtin returns, as php's argument holds its own string. */
		ph7_value *pKeep = ph7_context_new_scalar(pCtx);
		if( pKeep ){
			pKeep->sBlob = pObj->sBlob;
			MemObjSetType(pKeep,MEMOBJ_STRING);
			SyBlobInit(&pObj->sBlob,&pVm->sAllocator);
		}
	}
	/* Hold the old value while the variable and the argument let go of it, so it
	 * is released only once the variable already reads NULL. */
	PH7_MemObjInit(pVm,&sOld);
	PH7_MemObjStore(pObj,&sOld);
	PH7_MemObjInit(pVm,&sNull);
	PH7_MemObjStore(&sNull,pObj);
	PH7_MemObjRelease(pArg);
	PH7_MemObjRelease(&sOld);
	pMap = PH7_NewHashmap(pVm,0,0);
	if( pMap == 0 ){
		return TRUE;
	}
	PH7_MemObjInit(pVm,&sEmpty);
	sEmpty.x.pOther = pMap;
	MemObjSetType(&sEmpty,MEMOBJ_HASHMAP);
	/* the destructor may have rebound the slot; re-read it */
	pObj = (ph7_value *)PH7_MemObjAt(&pVm->aMemObj,pArg->nIdx);
	if( pObj ){
		PH7_MemObjStore(&sEmpty,pObj);
	}
	PH7_MemObjStore(&sEmpty,pArg);
	PH7_MemObjRelease(&sEmpty);
	return TRUE;
}
/*
 * Raise an E_WARNING whose text is used VERBATIM.
 * ph7_context_throw_error_format() prepends "func(): " to whatever it is given, but php's
 * IO warnings put the offending path inside those parens -- "file_get_contents(/nope):
 * Failed to open stream: ..." -- so a caller that needs php's exact shape must build the
 * whole line itself and come through here.
 */
/*
 * Validate a callback argument and throw php's TypeError when it cannot be called.
 *
 * The shared dispatcher (PH7_VmCallUserFunctionWithMap) answers SXRET_OK with a NULL
 * result for an unresolvable callable, so every caller that did not check first failed
 * SILENTLY: call_user_func() returned NULL and usort() left the array sorted by nothing
 * at all. php rejects the ARGUMENT up front, naming exactly why.
 */
PH7_PRIVATE sxi32 PH7_CheckCallbackArg(
	ph7_context *pCtx,   /* Calling context (names the function in the message) */
	ph7_value *pCb,      /* The callback argument */
	int iArg,            /* Its 1-based position */
	const char *zParam,  /* Its php parameter name ("callback"), or 0 for the variadic
	                      * comparators php names by position only (array_udiff …) */
	int bNullable        /* TRUE when php's text says "or null" */
	)
{
	ph7_vm *pVm = pCtx->pVm;
	sxi32 rcDep, rc;
	PH7_VmCbScreenEnter(pVm);
	rcDep = PH7_VmCallableDeprecation(pVm,pCb);
	if( rcDep != PH7_OK ){
		rc = rcDep; /* the handler threw on the deprecation: that is the refusal */
	}else{
		rc = PH7_CheckCallbackReason(pCtx,pCb,iArg,zParam,bNullable);
	}
	PH7_VmCbScreenLeave(pVm);
	return rc;
}
/*
 * One callback screen, one autoload of a class nothing loads (see nCbScreen): php's
 * zend_is_callable_ex resolves the callable once, where PHL's screen asks twice.
 */
PH7_PRIVATE void PH7_VmCbScreenEnter(ph7_vm *pVm)
{
	if( pVm->nCbScreen++ == 0 ){
		pVm->nCbMiss = 0;
	}
}
PH7_PRIVATE void PH7_VmCbScreenLeave(ph7_vm *pVm)
{
	if( pVm->nCbScreen > 0 && --pVm->nCbScreen == 0 ){
		pVm->nCbMiss = 0;
	}
}
/*
 * The same screen, with the scope deprecation already raised by the caller.
 */
PH7_PRIVATE sxi32 PH7_CheckCallbackReason(ph7_context *pCtx,ph7_value *pCb,int iArg,
	const char *zParam,int bNullable)
{
	char zReason[256];
	const char *zWhy;
	sxi32 nBrc = pCtx->pVm->nBoundaryRc;
	const void *pRes = (const void *)pCtx->pVm->pResumeFrame;
	zWhy = PH7_VmCallableReason(pCtx->pVm,pCb,zReason,sizeof(zReason));
	if( zWhy == 0 ){
		return PH7_OK;
	}
	if( PH7_VmClassLookupRaised(pCtx->pVm,nBrc,pRes) ){
		/* an autoloader asked for the class threw: that exception is the refusal,
		 * and php's parameter screen adds no TypeError of its own */
		return PH7_EXCEPTION;
	}
	if( zParam ){
		return PH7_VmThrowException(pCtx,"TypeError",
			"%s(): Argument #%d ($%s) must be a valid callback%s, %s",
			ph7_function_name(pCtx),iArg,zParam,bNullable ? " or null" : "",zWhy);
	}
	return PH7_VmThrowException(pCtx,"TypeError",
		"%s(): Argument #%d must be a valid callback%s, %s",
		ph7_function_name(pCtx),iArg,bNullable ? " or null" : "",zWhy);
}
PH7_PRIVATE void PH7_VmThrowWarningFmt(ph7_vm *pVm,const char *zFmt,...)
{
	va_list ap;
	va_start(ap,zFmt);
	PH7_VmThrowErrorAp(pVm,0,PH7_CTX_WARNING,zFmt,ap);
	va_end(ap);
}
/*
 * Emit a formatted E_USER_WARNING with no function-name prefix: php reports
 * #[\NoDiscard] as a USER warning (512) for the same reason it reports
 * #[\Deprecated] as a USER deprecation — the attribute is userland-authored,
 * and a set_error_handler sees the number.
 */
static void VmThrowUserWarningFmt(ph7_vm *pVm,const char *zFmt,...)
{
	va_list ap;
	va_start(ap,zFmt);
	PH7_VmThrowErrorAp(pVm,0,E_USER_WARNING,zFmt,ap);
	va_end(ap);
}
/*
 * Emit a formatted E_USER_DEPRECATED diagnostic with no function-name prefix:
 * php reports #[\Deprecated] as USER-deprecated (16384, it is userland-authored),
 * not the engine's E_DEPRECATED (8192) — handler-visible errno matters.
 */
static void VmThrowUserDeprecatedFmt(ph7_vm *pVm,const char *zFmt,...)
{
	va_list ap;
	va_start(ap,zFmt);
	PH7_VmThrowErrorAp(pVm,0,E_USER_DEPRECATED,zFmt,ap);
	va_end(ap);
}
/* ...and the engine's own level, for an attribute an INTERNAL class declares */
static void VmThrowEngineDeprecatedFmt(ph7_vm *pVm,const char *zFmt,...)
{
	va_list ap;
	va_start(ap,zFmt);
	PH7_VmThrowErrorAp(pVm,0,E_DEPRECATED,zFmt,ap);
	va_end(ap);
}
/*
 * php 8.4 #[\Deprecated]: emit the E_USER_DEPRECATED notice for a call to a user
 * function/method carrying the attribute. Message shapes (php-exact):
 *   Function f() is deprecated
 *   Method C::m() is deprecated since 2.0, use g() instead
 * ("since" from the attribute's since: argument; the trailing ", msg" from
 * message:/positional #1.) The attribute arguments are compiled constant
 * expressions — evaluated via VmLocalExec, the reflection thunks' pattern.
 * Called from OP_CALL once per call, only when the callee HAS attributes;
 * pDeclClass names the method's declaring class (0 for plain functions).
 */
/*
 * Expand a global constant's value, emitting the php 8.5 #[\Deprecated]
 * E_USER_DEPRECATED notice first when the constant carries attributes
 * (`Constant GD is deprecated since 1.2` — every access re-warns).
 */
static void VmDeprecatedAttrNoticeSubject(ph7_vm *pVm,SySet *pAttrs,
	const char *zKind,const SyString *pQual,const SyString *pName,int bInternal);
/*
 * Expand a constant, emitting the php 8.5 #[\Deprecated] E_USER_DEPRECATED notice
 * first when a USERLAND constant carries the attribute (`Constant GD is deprecated
 * since 1.2` — every access re-warns). Engine constants php merely deprecates are
 * not mimicked: PHL removes them outright (see the scope policy), so there is no
 * engine-side E_DEPRECATED list here.
 *
 * Every constant is value-backed by the time it can be read: a `const` statement
 * evaluates its initializer where it runs, as define() does, so expanding one is a
 * plain copy that cannot throw.
 */
PH7_PRIVATE sxi32 VmExpandConstantOnce(ph7_vm *pVm,ph7_constant *pCons,ph7_value *pOut)
{
	SXUNUSED(pVm);
	pCons->xExpand(pOut,pCons->pUserData);
	return SXRET_OK;
}
PH7_PRIVATE void VmExpandConstantWithNotice(ph7_vm *pVm,ph7_constant *pCons,ph7_value *pOut)
{
	/* An ENGINE constant php deprecated the symbol of says so when a program
	 * names it -- five of the six were silent here. Listing the table is not
	 * naming one, which is what bConstEnum says. */
	if( pCons->zDeprecated && !pVm->bConstEnum ){
		VmErrorFormat(pVm,8192 /* E_DEPRECATED */,
			"Constant %z is deprecated since %s",&pCons->sName,pCons->zDeprecated);
	}
	if( pCons->zDeprecated == 0
	 && SySetUsed(&pCons->aAttrs) > 0 && (void *)pCons != pVm->pDeprecatingConst ){
		/* (its own message naming it does not warn a second time; and an ENGINE
		 * constant's #[\Deprecated], built for Reflection by PH7_ConstAttrs, is
		 * the deprecation the notice above already said) */
		void *pSaveDep = pVm->pDeprecatingConst;
		sxu32 nSaveLine = pVm->nCurLine;
		if( pVm->nDeprecArgLine > 0 ){
			pVm->nCurLine = pVm->nDeprecAccessLine;
		}
		pVm->pDeprecatingConst = (void *)pCons;
		VmDeprecatedAttrNoticeSubject(pVm,&pCons->aAttrs,"Constant",0,&pCons->sName,0);
		pVm->pDeprecatingConst = pSaveDep;
		pVm->nCurLine = nSaveLine;
	}
	VmExpandConstantOnce(pVm,pCons,pOut);
}
/*
 * Query a GLOBAL constant by its exact (case-sensitive) name and expand its
 * value into pOut, which the caller has initialized. Returns 1 when the
 * constant exists. The ini scanner's NORMAL/TYPED value interpretation is the
 * caller: php substitutes a defined constant's value for a bare identifier
 * token inside an unquoted ini value.
 */
PH7_PRIVATE int PH7_VmQueryConstant(ph7_vm *pVm,const char *zName,sxu32 nName,ph7_value *pOut)
{
	SyHashEntry *pEntry;
	ph7_constant *pCons;
	pEntry = PH7_VmConstantFetch(pVm,zName,nName,1);
	if( pEntry == 0 ){
		return 0;
	}
	pCons = (ph7_constant *)SyHashEntryGetUserData(pEntry);
	VmExpandConstantWithNotice(pVm,pCons,pOut);
	return 1;
}
/*
 * php builds a #[\Deprecated] / #[\NoDiscard] attribute's OBJECT before it reads
 * the message (zend_get_attribute_object calls the internal constructor), so the
 * constructor's own refusals stand in for the diagnostic: a named argument it has
 * no parameter for or that overwrites a positional one, then too many arguments.
 * Raised and parked; answers FALSE then.
 */
static int VmAttrCtorArgsScreen(ph7_vm *pVm,ph7_attribute *pAttr,const char *zClass,
	const char *const *azParam,sxu32 nParam)
{
	ph7_attr_arg *aArg = (ph7_attr_arg *)SySetBasePtr(&pAttr->aArgs);
	sxu32 i,k,nPos = 0,nGiven = 0,mFilled = 0;
	SyBlob sMsg;
	for( i = 0 ; i < SySetUsed(&pAttr->aArgs) ; ++i ){
		SyString *pName = &aArg[i].sName;
		nGiven++;
		if( SyStringLength(pName) == 0 ){
			mFilled |= 1u << (nPos < 31 ? nPos : 31);
			nPos++;
			continue;
		}
		for( k = 0 ; k < nParam ; ++k ){
			if( SyStringLength(pName) == SyStrlen(azParam[k])
			 && SyMemcmp(SyStringData(pName),azParam[k],SyStringLength(pName)) == 0 ){
				break;
			}
		}
		SyBlobInit(&sMsg,&pVm->sAllocator);
		if( k >= nParam ){
			SyBlobFormat(&sMsg,"Unknown named parameter $%z",pName);
		}else if( mFilled & (1u << k) ){
			SyBlobFormat(&sMsg,"Named parameter $%z overwrites previous argument",pName);
		}else{
			SyBlobRelease(&sMsg);
			mFilled |= 1u << k;
			continue;
		}
		VmBoundaryPark(pVm,VmThrowBuiltinError(pVm,"Error",sizeof("Error")-1,&sMsg));
		return FALSE;
	}
	if( nPos > nParam ){
		SyBlobInit(&sMsg,&pVm->sAllocator);
		SyBlobFormat(&sMsg,"%s::__construct() expects at most %u argument%s, %u given",
			zClass,nParam,nParam == 1 ? "" : "s",nGiven);
		VmBoundaryPark(pVm,VmThrowBuiltinError(pVm,"ArgumentCountError",
			sizeof("ArgumentCountError")-1,&sMsg));
		return FALSE;
	}
	return TRUE;
}
/*
 * ...and the value a `?string $zParam` parameter (#iArg) takes: a string as it
 * is, null as no clause, a scalar or a Stringable object converted, anything else
 * (an array, an enum case, another object) refused with the constructor's
 * TypeError, parked. Answers FALSE on the refusal.
 */
/* The strict_types mode of the file that WROTE the attribute: php instantiates it
 * through a call frame carrying that mode, and the argument byte-code was compiled
 * in that file, so its instructions say which. A native attribute's is weak. */
PH7_PRIVATE int VmAttrIsStrict(ph7_attribute *pAttr)
{
	ph7_attr_arg *aArg = (ph7_attr_arg *)SySetBasePtr(&pAttr->aArgs);
	sxu32 i;
	for( i = 0 ; i < SySetUsed(&pAttr->aArgs) ; ++i ){
		if( SySetUsed(&aArg[i].aByteCode) > 0 ){
			return ((VmInstr *)SySetBasePtr(&aArg[i].aByteCode))->bStrict != 0;
		}
	}
	return 0;
}
/*
 * php instantiates the attribute to read it, so a refusal of its arguments comes
 * from inside the constructor: the trace lists `NoDiscard->__construct(1234)`. The
 * record names the internal method with the arguments as evaluated; it is linked
 * for the screens below and unlinked by VmAttrCtorFramePop.
 */
static void VmAttrCtorFramePush(ph7_vm *pVm,VmNativeCall *pRec,const char *zClass,
	ph7_value **apArg,int nArg)
{
	static SyString sCtor = { "__construct", sizeof("__construct")-1 };
	SyZero(pRec,sizeof(VmNativeCall));
	pRec->pName = &sCtor;
	pRec->pClass = PH7_VmExtractClass(pVm,zClass,(sxu32)SyStrlen(zClass),FALSE,0);
	pRec->nLine = pVm->nCurLine;
	pRec->pFrame = (void *)pVm->pFrame;
	pRec->nIncDepth = SySetUsed(&pVm->aIncFrame);
	pRec->pPrev = pVm->pNativeCall;
	pRec->pCoroSide = (void *)pVm->pCoroCtx;
	pRec->apArg = apArg;
	pRec->nArg = nArg;
	pVm->pNativeCall = pRec;
}
static void VmAttrCtorFramePop(ph7_vm *pVm,VmNativeCall *pRec)
{
	if( pVm->pNativeCall == pRec ){
		pVm->pNativeCall = pRec->pPrev;
	}
}
static int VmAttrCtorStringArg(ph7_vm *pVm,ph7_value *pVal,const char *zClass,
	int iArg,const char *zParam,int bStrict)
{
	SyBlob sMsg;
	if( (pVal->iFlags & MEMOBJ_HASHMAP)
	 || ((pVal->iFlags & MEMOBJ_OBJ) && PH7_MemObjIsNotStringable(pVal))
	 /* ...and in a strict file nothing but a string or null passes at all */
	 || (bStrict && (pVal->iFlags & (MEMOBJ_STRING|MEMOBJ_NULL)) == 0) ){
		char zGiven[64];
		SyBlobInit(&sMsg,&pVm->sAllocator);
		SyBlobFormat(&sMsg,"%s::__construct(): Argument #%d ($%s) must be of type ?string, %s given",
			zClass,iArg,zParam,VmValueGivenName(pVal,zGiven,sizeof(zGiven)));
		VmBoundaryPark(pVm,VmThrowBuiltinError(pVm,"TypeError",sizeof("TypeError")-1,&sMsg));
		return FALSE;
	}
	if( (pVal->iFlags & MEMOBJ_STRING) == 0 ){
		if( pVal->iFlags & MEMOBJ_OBJ ){
			PH7_MemObjToStringUV(pVal);
		}else{
			PH7_MemObjToString(pVal);
		}
	}
	return TRUE;
}
/*
 * Scan a declared-attribute set for #[\Deprecated]; when found, evaluate its
 * message:/since: arguments (positional #0 = message, #1 = since) into the
 * caller's values and return TRUE. The base subject text ("Function f()",
 * "Constant C::K") is the caller's business.
 */
static int VmDeprecatedAttrExtract(ph7_vm *pVm,SySet *pAttrs,
	ph7_value *pMsg,int *pbMsg,ph7_value *pSince,int *pbSince)
{
	ph7_attribute *aAttr = (ph7_attribute *)SySetBasePtr(pAttrs);
	sxu32 n;
	sxu32 nSaveLine,nSaveArgLine,nSaveAccessLine;
	sxi32 nBrc = pVm->nBoundaryRc;
	const void *pResume = (const void *)pVm->pResumeFrame;
	*pbMsg = *pbSince = 0;
	for( n = 0 ; n < SySetUsed(pAttrs) ; ++n ){
		ph7_attribute *pAttr = &aAttr[n];
		ph7_attr_arg *aArg;
		sxu32 i,nPos = 0;
		if( SyStringLength(&pAttr->sName) != sizeof("Deprecated")-1
		 || SyStrnicmp(SyStringData(&pAttr->sName),"Deprecated",sizeof("Deprecated")-1) != 0 ){
			continue;
		}
		{
			static const char *const azDepParam[] = { "message", "since" };
			if( !VmAttrCtorArgsScreen(pVm,pAttr,"Deprecated",azDepParam,2) ){
				return -1;
			}
		}
		aArg = (ph7_attr_arg *)SySetBasePtr(&pAttr->aArgs);
		/* A deprecated constant one of the arguments names warns too: a CLASS
		 * constant at the attribute's line, a global one at the access's (php) */
		nSaveLine = pVm->nCurLine;
		nSaveArgLine = pVm->nDeprecArgLine;
		nSaveAccessLine = pVm->nDeprecAccessLine;
		pVm->nDeprecArgLine = pAttr->nLine > 0 ? pAttr->nLine : nSaveLine;
		pVm->nDeprecAccessLine = nSaveLine;
		for( i = 0 ; i < SySetUsed(&pAttr->aArgs) ; ++i ){
			ph7_attr_arg *pArg = &aArg[i];
			int isMsg = 0,isSince = 0;
			if( SyStringLength(&pArg->sName) == 0 ){
				isMsg = (nPos == 0);
				isSince = (nPos == 1);
				nPos++;
			}else if( SyStringLength(&pArg->sName) == sizeof("message")-1
			 && SyMemcmp(SyStringData(&pArg->sName),"message",sizeof("message")-1) == 0 ){
				isMsg = 1;
			}else if( SyStringLength(&pArg->sName) == sizeof("since")-1
			 && SyMemcmp(SyStringData(&pArg->sName),"since",sizeof("since")-1) == 0 ){
				isSince = 1;
			}
			if( isMsg && !*pbMsg && SySetUsed(&pArg->aByteCode) > 0 ){
				if( VmLocalExec(pVm,&pArg->aByteCode,pMsg,FALSE) == SXRET_OK ){
					*pbMsg = 1;
				}
			}else if( isSince && !*pbSince && SySetUsed(&pArg->aByteCode) > 0 ){
				if( VmLocalExec(pVm,&pArg->aByteCode,pSince,FALSE) == SXRET_OK ){
					*pbSince = 1;
				}
			}else if( (isMsg || isSince) && pArg->pNativeValue ){
				/* a record a NATIVE class states (php's own declaration): a literal */
				PH7_NativeLiteralValue(pVm,pArg->pNativeValue,isMsg ? pMsg : pSince);
				*(isMsg ? pbMsg : pbSince) = 1;
			}
			if( PH7_VmClassLookupRaised(pVm,nBrc,pResume) ){
				/* an argument raised (a deprecated constant it names, turned into an
				 * exception by a handler): php's notice for this subject never comes,
				 * and the throw is the statement's -- parked for the site that asked,
				 * which the argument's own evaluation unit no longer is */
				pVm->nCurLine = nSaveLine;
				pVm->nDeprecArgLine = nSaveArgLine;
				pVm->nDeprecAccessLine = nSaveAccessLine;
				if( pVm->nBoundaryRc == nBrc ){
					VmBoundaryPark(pVm,PH7_EXCEPTION);
				}
				return -1;
			}
		}
		pVm->nCurLine = nSaveLine;
		pVm->nDeprecArgLine = nSaveArgLine;
		pVm->nDeprecAccessLine = nSaveAccessLine;
		/* the constructor takes $message first, then $since */
		{
			VmNativeCall sCtor;
			ph7_value *apCtor[2];
			int bRefused;
			apCtor[0] = pMsg;
			apCtor[1] = pSince;
			VmAttrCtorFramePush(pVm,&sCtor,"Deprecated",apCtor,*pbSince ? 2 : (*pbMsg ? 1 : 0));
			bRefused = (*pbMsg && !VmAttrCtorStringArg(pVm,pMsg,"Deprecated",1,"message",VmAttrIsStrict(pAttr)))
			 || (*pbSince && !VmAttrCtorStringArg(pVm,pSince,"Deprecated",2,"since",VmAttrIsStrict(pAttr)));
			VmAttrCtorFramePop(pVm,&sCtor);
			if( bRefused ){
				return -1;
			}
		}
		return 1;
	}
	return 0;
}
/*
 * Append php's " since X" / ", message" suffixes to a built base subject and
 * emit the E_USER_DEPRECATED notice.
 */
static void VmDeprecatedEmit(ph7_vm *pVm,SyBlob *pOut,
	ph7_value *pMsg,int bMsg,ph7_value *pSince,int bSince,int bInternal)
{
	if( bSince && SyBlobLength(&pSince->sBlob) > 0 ){
		SyBlobFormat(pOut," since %.*s",(int)SyBlobLength(&pSince->sBlob),
			(const char *)SyBlobData(&pSince->sBlob));
	}
	if( bMsg && SyBlobLength(&pMsg->sBlob) > 0 ){
		SyBlobFormat(pOut,", %.*s",(int)SyBlobLength(&pMsg->sBlob),
			(const char *)SyBlobData(&pMsg->sBlob));
	}
	if( bInternal ){
		VmThrowEngineDeprecatedFmt(pVm,"%.*s",(int)SyBlobLength(pOut),(const char *)SyBlobData(pOut));
	}else{
		VmThrowUserDeprecatedFmt(pVm,"%.*s",(int)SyBlobLength(pOut),(const char *)SyBlobData(pOut));
	}
}
/*
 * Append a #[\Deprecated] attribute's " since X" and ", message" clauses to pOut,
 * for a sentence the COMPILER says (a trait composed while its file compiles).
 */
PH7_PRIVATE void PH7_VmDeprecatedAttrClauses(ph7_vm *pVm,SySet *pAttrs,SyBlob *pOut)
{
	ph7_value sMsg,sSince;
	int bMsg = 0,bSince = 0;
	PH7_MemObjInit(pVm,&sMsg);
	PH7_MemObjInit(pVm,&sSince);
	VmDeprecatedAttrExtract(pVm,pAttrs,&sMsg,&bMsg,&sSince,&bSince);
	if( bSince && SyBlobLength(&sSince.sBlob) > 0 ){
		SyBlobFormat(pOut," since %.*s",(int)SyBlobLength(&sSince.sBlob),
			(const char *)SyBlobData(&sSince.sBlob));
	}
	if( bMsg && SyBlobLength(&sMsg.sBlob) > 0 ){
		SyBlobFormat(pOut,", %.*s",(int)SyBlobLength(&sMsg.sBlob),
			(const char *)SyBlobData(&sMsg.sBlob));
	}
	PH7_MemObjRelease(&sMsg);
	PH7_MemObjRelease(&sSince);
}
/*
 * The #[\Deprecated] notice for a subject whose sentence the caller built
 * ("Trait T used by C is deprecated"): its clauses appended, E_USER_DEPRECATED.
 */
PH7_PRIVATE void PH7_VmDeprecatedAttrNotice(ph7_vm *pVm,SySet *pAttrs,const char *zBase)
{
	ph7_value sMsg,sSince;
	SyBlob sOut;
	int bMsg = 0,bSince = 0;
	PH7_MemObjInit(pVm,&sMsg);
	PH7_MemObjInit(pVm,&sSince);
	if( VmDeprecatedAttrExtract(pVm,pAttrs,&sMsg,&bMsg,&sSince,&bSince) >= 0 ){
		SyBlobInit(&sOut,&pVm->sAllocator);
		SyBlobAppend(&sOut,zBase,(sxu32)SyStrlen(zBase));
		VmDeprecatedEmit(pVm,&sOut,&sMsg,bMsg,&sSince,bSince,0);
		SyBlobRelease(&sOut);
	}
	PH7_MemObjRelease(&sMsg);
	PH7_MemObjRelease(&sSince);
}
/*
 * Generic #[\Deprecated] notice for a named subject:
 * "<Kind> [Qual::]Name is deprecated[ since X][, message]". E_USER_DEPRECATED,
 * or E_DEPRECATED when an INTERNAL class declares the subject (bInternal).
 */
static void VmDeprecatedAttrNoticeSubject(ph7_vm *pVm,SySet *pAttrs,
	const char *zKind,const SyString *pQual,const SyString *pName,int bInternal)
{
	ph7_value sMsg,sSince;
	SyBlob sOut;
	int bMsg,bSince;
	PH7_MemObjInit(pVm,&sMsg);
	PH7_MemObjInit(pVm,&sSince);
	if( VmDeprecatedAttrExtract(pVm,pAttrs,&sMsg,&bMsg,&sSince,&bSince) > 0 ){
		SyBlobInit(&sOut,&pVm->sAllocator);
		if( pQual ){
			SyBlobFormat(&sOut,"%s %z::%z is deprecated",zKind,pQual,pName);
		}else{
			SyBlobFormat(&sOut,"%s %z is deprecated",zKind,pName);
		}
		VmDeprecatedEmit(pVm,&sOut,&sMsg,bMsg,&sSince,bSince,bInternal);
		SyBlobRelease(&sOut);
	}
	PH7_MemObjRelease(&sMsg);
	PH7_MemObjRelease(&sSince);
}
/*
 * The functions and methods php 8.x deprecated, and the clause each notice ends
 * with. Calling one raises `Function f() is deprecated since <clause>` (or
 * `Method C::m() ...`) at E_DEPRECATED, BEFORE the callee's arity and type
 * screens -- `curl_close()` with no argument warns first and throws the
 * ArgumentCountError second -- and the export format's head reads the same fact
 * as `<internal, deprecated:curl>`.
 *
 * Marked here rather than raised from each body because the notice belongs to
 * the CALL and not to what the body does (php warns and then runs it), and
 * because the subject is php's own: it names the DECLARING class even for a
 * call through a subclass, so a `MyStore extends SplObjectStorage` still reads
 * `SplObjectStorage::attach()`. The stamp runs once, after every extension has
 * installed, so a name a build does not carry is simply skipped.
 *
 * Only names this engine SHIPS are listed; php's own deprecated set is larger
 * (strftime, utf8_encode, the whole mhash family) and every one of those is a
 * name PHL does not have.
 */
static const ph7_deprecated_name aDeprecatedFunc[] = {
	PH7_DEP_MSG("curl_close", "8.5",
	  "as it has no effect since PHP 8.0"),
	/* Deprecated together in 8.1: both are the single-answer face of the one
	 * call that returns all nine. */
	PH7_DEP_MSG("date_sunrise", "8.1",
	  "use date_sun_info() instead"),
	PH7_DEP_MSG("date_sunset", "8.1",
	  "use date_sun_info() instead"),
	/* ext/zip's whole procedural half, deprecated together in 8.0. php names a
	 * replacement for seven of the ten and none for the other three. */
	PH7_DEP_MSG("zip_open", "8.0",
	  "use ZipArchive::open() instead"),
	PH7_DEP_MSG("zip_close", "8.0",
	  "use ZipArchive::close() instead"),
	PH7_DEP_MSG("zip_read", "8.0",
	  "use ZipArchive::statIndex() instead"),
	PH7_DEP_SINCE("zip_entry_open", "8.0"),
	PH7_DEP_SINCE("zip_entry_close", "8.0"),
	PH7_DEP_MSG("zip_entry_read", "8.0",
	  "use ZipArchive::getFromIndex() instead"),
	PH7_DEP_MSG("zip_entry_name", "8.0",
	  "use ZipArchive::statIndex() instead"),
	PH7_DEP_MSG("zip_entry_compressedsize", "8.0",
	  "use ZipArchive::statIndex() instead"),
	PH7_DEP_MSG("zip_entry_filesize", "8.0",
	  "use ZipArchive::statIndex() instead"),
	PH7_DEP_MSG("zip_entry_compressionmethod", "8.0",
	  "use ZipArchive::statIndex() instead"),
	PH7_DEP_MSG("finfo_close", "8.5",
	  "as finfo objects are freed automatically"),
	PH7_DEP_MSG("socket_set_timeout", "8.5",
	  "use stream_set_timeout() instead"),
	PH7_DEP_MSG("curl_share_close", "8.5",
	  "as it has no effect since PHP 8.0"),
	PH7_DEP_MSG("DateInterval::__wakeup", "8.5",
	  "this method is obsolete, as serialization hooks are provided by __unserialize() and __serialize()"),
	PH7_DEP_MSG("DatePeriod::__wakeup", "8.5",
	  "this method is obsolete, as serialization hooks are provided by __unserialize() and __serialize()"),
	PH7_DEP_MSG("DateTime::__wakeup", "8.5",
	  "this method is obsolete, as serialization hooks are provided by __unserialize() and __serialize()"),
	PH7_DEP_MSG("DateTimeInterface::__wakeup", "8.5",
	  "this method is obsolete, as serialization hooks are provided by __unserialize() and __serialize()"),
	PH7_DEP_MSG("DateTimeImmutable::__wakeup", "8.5",
	  "this method is obsolete, as serialization hooks are provided by __unserialize() and __serialize()"),
	PH7_DEP_MSG("DateTimeZone::__wakeup", "8.5",
	  "this method is obsolete, as serialization hooks are provided by __unserialize() and __serialize()"),
	PH7_DEP_MSG("SplFixedArray::__wakeup", "8.4",
	  "this method is obsolete, as serialization hooks are provided by __unserialize() and __serialize()"),
	PH7_DEP_SINCE("SplFileInfo::_bad_state_ex", "8.2"),
	PH7_DEP_MSG("SplObjectStorage::attach", "8.5",
	  "use method SplObjectStorage::offsetSet() instead"),
	PH7_DEP_MSG("SplObjectStorage::contains", "8.5",
	  "use method SplObjectStorage::offsetExists() instead"),
	PH7_DEP_MSG("SplObjectStorage::detach", "8.5",
	  "use method SplObjectStorage::offsetUnset() instead"),
	PH7_DEP_MSG("ReflectionFunction::isDisabled", "8.0",
	  "as ReflectionFunction can no longer be constructed for disabled functions"),
	PH7_DEP_MSG("ReflectionMethod::setAccessible", "8.5",
	  "as it has no effect since PHP 8.1"),
	PH7_DEP_MSG("ReflectionProperty::setAccessible", "8.5",
	  "as it has no effect since PHP 8.1"),
	PH7_DEP_MSG("ReflectionParameter::getClass", "8.0",
	  "use ReflectionParameter::getType() instead"),
	PH7_DEP_MSG("ReflectionParameter::isArray", "8.0",
	  "use ReflectionParameter::getType() instead"),
	PH7_DEP_MSG("ReflectionParameter::isCallable", "8.0",
	  "use ReflectionParameter::getType() instead"),
};
/* The ph7_user_func behind one entry: a global builtin, or a native method's
 * own C body reached through its ph7_vm_func. */
static ph7_user_func * VmDeprecatedTarget(ph7_vm *pVm,const char *zName)
{
	const char *zSep = 0;
	SyHashEntry *pEntry;
	sxu32 n;
	for( n = 0 ; zName[n] != '\0' ; ++n ){
		if( zName[n] == ':' && zName[n+1] == ':' ){
			zSep = &zName[n];
			break;
		}
	}
	if( zSep == 0 ){
		pEntry = SyHashGet(&pVm->hHostFunction,(const void *)zName,SyStrlen(zName));
		return pEntry ? (ph7_user_func *)pEntry->pUserData : 0;
	}
	{
		ph7_class *pClass = PH7_VmExtractClass(&(*pVm),zName,(sxu32)(zSep - zName),FALSE,0);
		ph7_class_method *pMeth;
		if( pClass == 0 ){
			return 0;
		}
		pEntry = SyHashGet(&pClass->hMethod,(const void *)(zSep + 2),SyStrlen(zSep + 2));
		if( pEntry == 0 ){
			return 0;
		}
		pMeth = (ph7_class_method *)pEntry->pUserData;
		return (pMeth->sFunc.iFlags & VM_FUNC_NATIVE) ? pMeth->sFunc.pNative : 0;
	}
}
/*
 * php declares each of these `#[\Deprecated(since: ..., message: ...)]`, and
 * ReflectionFunction/ReflectionMethod::getAttributes() list it. The records are
 * the VM's (an attribute is reopened by index each time its arguments are read,
 * so they must outlive the call that listed them) and are built only when
 * Reflection first asks: a run that never reflects one pays nothing.
 */
PH7_PRIVATE SySet * PH7_VmDeprecatedAttrs(ph7_vm *pVm,const ph7_deprecated_name *pDep)
{
	sxu32 i;
	for( i = 0 ; i < SX_ARRAYSIZE(aDeprecatedFunc) ; ++i ){
		if( pDep == &aDeprecatedFunc[i] ){
			break;
		}
	}
	if( i >= SX_ARRAYSIZE(aDeprecatedFunc) ){
		return 0;
	}
	if( pVm->aDepAttr == 0 ){
		sxu32 n;
		pVm->aDepAttr = (SySet *)SyMemBackendAlloc(&pVm->sAllocator,
			(sxu32)(sizeof(SySet) * SX_ARRAYSIZE(aDeprecatedFunc)));
		if( pVm->aDepAttr == 0 ){
			return 0;
		}
		for( n = 0 ; n < SX_ARRAYSIZE(aDeprecatedFunc) ; ++n ){
			SySetInit(&pVm->aDepAttr[n],&pVm->sAllocator,sizeof(ph7_attribute));
		}
	}
	if( SySetUsed(&pVm->aDepAttr[i]) == 0
	 && PH7_NativeAttrSetAdd(&(*pVm),&pVm->aDepAttr[i],"Deprecated",pDep->aArg,pDep->nArg) != SXRET_OK ){
		return 0;
	}
	return &pVm->aDepAttr[i];
}
PH7_PRIVATE void PH7_MarkDeprecatedFunctions(ph7_vm *pVm)
{
	sxu32 n;
	for( n = 0 ; n < SX_ARRAYSIZE(aDeprecatedFunc) ; ++n ){
		ph7_user_func *pTarget = VmDeprecatedTarget(&(*pVm),aDeprecatedFunc[n].zName);
		if( pTarget ){
			pTarget->pDeprecated = &aDeprecatedFunc[n];
		}
	}
}
/*
 * The notice itself, raised from the one OP_CALL block a builtin and a native
 * method share. php words a qualified subject as a METHOD and a bare one as a
 * FUNCTION, which is exactly what the "::" in the recorded name says.
 */
PH7_PRIVATE void PH7_VmDeprecatedCallNotice(ph7_vm *pVm,const ph7_deprecated_name *pDep)
{
	int bMethod = 0;
	sxu32 n;
	for( n = 0 ; pDep->zName[n] != '\0' ; ++n ){
		if( pDep->zName[n] == ':' ){
			bMethod = 1;
			break;
		}
	}
	VmErrorFormat(&(*pVm),8192 /* E_DEPRECATED */,"%s %s() is deprecated since %s",
		bMethod ? "Method" : "Function",pDep->zName,pDep->zWhy);
}
PH7_PRIVATE void VmDeprecatedAttrNotice(ph7_vm *pVm,ph7_vm_func *pFunc,ph7_class *pDeclClass)
{
	VmDeprecatedAttrNoticeAs(pVm,pFunc,pDeclClass,0);
}
/* ...naming pCalled instead of the function itself: a call __call or __callStatic
 * answered is named by the method the program asked for (`Clazz::test()`). */
PH7_PRIVATE void VmDeprecatedAttrNoticeAs(ph7_vm *pVm,ph7_vm_func *pFunc,ph7_class *pDeclClass,
	const SyString *pCalled)
{
	ph7_value sMsg,sSince;
	SyBlob sOut;
	int bMsg,bSince,iGot;
	ph7_class *pSaveCtx = pVm->pConstEvalClass;
	void *pSaveFrame = pVm->pConstEvalFrame;
	PH7_MemObjInit(pVm,&sMsg);
	PH7_MemObjInit(pVm,&sSince);
	if( pDeclClass ){
		/* a method's attribute arguments are constant expressions of its class:
		 * `#[\Deprecated(parent::WHY)]` reads the parent's constant */
		pVm->pConstEvalClass = pDeclClass;
		pVm->pConstEvalFrame = (void *)VmSkipExceptionFrames(pVm->pFrame);
	}
	iGot = VmDeprecatedAttrExtract(pVm,&pFunc->aAttrs,&sMsg,&bMsg,&sSince,&bSince);
	pVm->pConstEvalClass = pSaveCtx;
	pVm->pConstEvalFrame = pSaveFrame;
	if( iGot > 0 ){
		SyBlobInit(&sOut,&pVm->sAllocator);
		if( pDeclClass && PH7_ClassMethodIsHook(pFunc->sName.zString,pFunc->sName.nByte)
		 && pFunc->sName.nByte > sizeof("__phl_hook_get_")-1 ){
			/* A property hook is php's `C::$p::get()`. */
			SyBlobFormat(&sOut,"Method %z::$%.*s::%.3s() is deprecated",&pDeclClass->sDisp,
				(int)(pFunc->sName.nByte - (sizeof("__phl_hook_get_")-1)),
				&pFunc->sName.zString[sizeof("__phl_hook_get_")-1],
				&pFunc->sName.zString[sizeof("__phl_hook_")-1]);
		}else if( pDeclClass ){
			SyBlobFormat(&sOut,"Method %z::%z() is deprecated",&pDeclClass->sDisp,
				pCalled ? pCalled
				: SyStringLength(&pFunc->sClosureName) > 0 ? &pFunc->sClosureName : &pFunc->sName);
		}else{
			/* a closure is php's `{closure:SCOPE:LINE}`, as every diagnostic names it */
			SyBlobFormat(&sOut,"Function %z() is deprecated",
				SyStringLength(&pFunc->sClosureName) > 0 ? &pFunc->sClosureName : &pFunc->sName);
		}
		VmDeprecatedEmit(pVm,&sOut,&sMsg,bMsg,&sSince,bSince,0);
		SyBlobRelease(&sOut);
	}
	PH7_MemObjRelease(&sMsg);
	PH7_MemObjRelease(&sSince);
}
/*
 * php 8.5's #[\NoDiscard] warning, raised at the CALL, before the body runs, and
 * once per call (a loop warns every time round).
 *
 * The subject is a "function" unless the callee has a class scope, in which case
 * php names the DECLARING class -- an inherited method reports the class that
 * wrote it, and so does `parent::m()`. The tail after php's sentence is the
 * attribute's own message: a constant EXPRESSION for a compiled declaration
 * (evaluated here, where the constants it may name exist) and a fixed string for
 * an internal member, which is how php words the immutable date mutators.
 */
PH7_PRIVATE void VmNoDiscardWarn(ph7_vm *pVm,ph7_vm_func *pFunc,ph7_class *pDeclClass)
{
	VmNoDiscardWarnAs(&(*pVm),pFunc,pDeclClass,0);
}
/* ...naming pCalled instead of the function itself: a call __call or __callStatic
 * answered is named by the method the program asked for (`Clazz::test()`). */
PH7_PRIVATE void VmNoDiscardWarnAs(ph7_vm *pVm,ph7_vm_func *pFunc,ph7_class *pDeclClass,
	const SyString *pCalled)
{
	ph7_attribute *aAttr = (ph7_attribute *)SySetBasePtr(&pFunc->aAttrs);
	const SyString *pName = &pFunc->sName;
	ph7_value sMsg;
	SyBlob sOut;
	int bMsg = 0;
	sxu32 n;
	/* A closure reports php's `{closure:SCOPE:LINE}` spelling, like every other
	 * diagnostic that names one. */
	if( SyStringLength(&pFunc->sClosureName) > 0 ){
		pName = &pFunc->sClosureName;
	}
	if( pCalled ){
		pName = pCalled;
	}
	SyBlobInit(&sOut,&pVm->sAllocator);
	if( pDeclClass ){
		SyBlobFormat(&sOut,"The return value of method %z::%z() should either be used "
			"or intentionally ignored by casting it as (void)",&pDeclClass->sDisp,pName);
	}else{
		SyBlobFormat(&sOut,"The return value of function %z() should either be used "
			"or intentionally ignored by casting it as (void)",pName);
	}
	PH7_MemObjInit(pVm,&sMsg);
for( n = 0 ; !bMsg && n < SySetUsed(&pFunc->aAttrs) ; ++n ){
		ph7_attr_arg *aArg;
		sxu32 i,nPos = 0;
		if( SyStringLength(&aAttr[n].sName) != sizeof("NoDiscard")-1
		 || SyStrnicmp(SyStringData(&aAttr[n].sName),"NoDiscard",
				sizeof("NoDiscard")-1) != 0 ){
			continue;
		}
		{
			static const char *const azNdParam[] = { "message" };
			if( !VmAttrCtorArgsScreen(pVm,&aAttr[n],"NoDiscard",azNdParam,1) ){
				PH7_MemObjRelease(&sMsg);
				SyBlobRelease(&sOut);
				return;
			}
		}
		aArg = (ph7_attr_arg *)SySetBasePtr(&aAttr[n].aArgs);
		for( i = 0 ; i < SySetUsed(&aAttr[n].aArgs) ; ++i ){
			ph7_attr_arg *pArg = &aArg[i];
			int isMsg;
			if( SyStringLength(&pArg->sName) == 0 ){
				isMsg = (nPos == 0);
				nPos++;
			}else{
				isMsg = SyStringLength(&pArg->sName) == sizeof("message")-1
					&& SyMemcmp(SyStringData(&pArg->sName),"message",
						sizeof("message")-1) == 0;
			}
			if( !isMsg ){
				continue;
			}
			/* A compiled declaration holds the message as a constant
			 * EXPRESSION (evaluated here, where the constants it may name
			 * exist); a native one holds it as a literal, like every other
			 * attribute argument a C-declared class carries. */
			if( SySetUsed(&pArg->aByteCode) > 0 ){
				if( VmLocalExec(pVm,&pArg->aByteCode,&sMsg,FALSE) != SXRET_OK ){
					continue;
				}
			}else if( pArg->pNativeValue ){
				PH7_NativeLiteralValue(pVm,pArg->pNativeValue,&sMsg);
			}else{
				continue;
			}
			{
				VmNativeCall sCtor;
				ph7_value *apCtor[1];
				int bOk;
				apCtor[0] = &sMsg;
				VmAttrCtorFramePush(pVm,&sCtor,"NoDiscard",apCtor,1);
				bOk = VmAttrCtorStringArg(pVm,&sMsg,"NoDiscard",1,"message",VmAttrIsStrict(&aAttr[n]));
				VmAttrCtorFramePop(pVm,&sCtor);
				if( !bOk ){
					PH7_MemObjRelease(&sMsg);
					SyBlobRelease(&sOut);
					return;
				}
			}
			bMsg = 1;
			break;
		}
		break;
	}
	if( bMsg && SyBlobLength(&sMsg.sBlob) > 0 ){
		SyBlobFormat(&sOut,", %.*s",(int)SyBlobLength(&sMsg.sBlob),
			(const char *)SyBlobData(&sMsg.sBlob));
	}
	PH7_MemObjRelease(&sMsg);
	/* php raises it as E_USER_WARNING (512), not the engine's E_WARNING: the
	 * attribute is userland-authored, the same reason #[\Deprecated] is
	 * E_USER_DEPRECATED. A set_error_handler sees the number. */
	VmThrowUserWarningFmt(pVm,"%.*s",
		(int)SyBlobLength(&sOut),(const char *)SyBlobData(&sOut));
	SyBlobRelease(&sOut);
}
/*
 * Same notice for a #[\Deprecated] class constant, at its static-access site:
 * php's `Constant C::K is deprecated` (each access re-warns).
 */
/*
 * The class a deprecated constant's notice names: the one that DECLARES it,
 * whichever subclass or implementer the program reached it through (`B::X`
 * says `A::X`). A trait's constant is compiled into the class that USES the
 * trait, so that class is its owner: the furthest ancestor of pClass still
 * holding the trait's copy.
 */
static const SyString * VmDeprecatedConstOwner(ph7_class *pClass,ph7_class_attr *pMember)
{
	ph7_class *pOwner = pClass,*pWalk;
	if( pMember->pDeclClass == 0 ){
		return &pClass->sName;
	}
	if( (pMember->pDeclClass->iFlags & PH7_CLASS_TRAIT) == 0 ){
		return &pMember->pDeclClass->sName;
	}
	for( pWalk = pClass->pBase ; pWalk ; pWalk = pWalk->pBase ){
		SyHashEntry *pEntry = SyHashGet(&pWalk->hConst,(const void *)SyStringData(&pMember->sName),
			SyStringLength(&pMember->sName));
		if( pEntry && ((ph7_class_attr *)pEntry->pUserData)->pDeclClass == pMember->pDeclClass ){
			pOwner = pWalk;
		}
	}
	return &pOwner->sName;
}
PH7_PRIVATE void VmDeprecatedConstNotice(ph7_vm *pVm,ph7_class *pClass,ph7_class_attr *pMember)
{
	/* The attribute's arguments are constant expressions OF THE CLASS: `self::`
	 * in `#[\Deprecated(self::WHY)]` is the class declaring the constant. */
	ph7_class *pSaveCtx = pVm->pConstEvalClass;
	void *pSaveFrame = pVm->pConstEvalFrame;
	void *pSaveDep = pVm->pDeprecatingConst;
	sxu32 nSaveLine;
	if( (void *)pMember == pVm->pDeprecatingConst ){
		/* `#[\Deprecated(self::K)] const K`: the message reads the constant it
		 * is about, which php does not warn for a second time */
		return;
	}
	pVm->pConstEvalClass = pMember->pDeclClass ? pMember->pDeclClass : pClass;
	pVm->pConstEvalFrame = (void *)VmSkipExceptionFrames(pVm->pFrame);
	pVm->pDeprecatingConst = (void *)pMember;
	nSaveLine = pVm->nCurLine;
	if( pVm->nDeprecArgLine > 0 ){
		pVm->nCurLine = pVm->nDeprecArgLine;
	}
	VmDeprecatedAttrNoticeSubject(pVm,&pMember->aAttrs,
		(pMember->iFlags & PH7_CLASS_ATTR_ENUMCASE) ? "Enum case" : "Constant",
		VmDeprecatedConstOwner(pClass,pMember),&pMember->sName,
		pMember->pDeclClass && (pMember->pDeclClass->iFlags & PH7_CLASS_INTERNAL));
	pVm->nCurLine = nSaveLine;
	pVm->pDeprecatingConst = pSaveDep;
	pVm->pConstEvalClass = pSaveCtx;
	pVm->pConstEvalFrame = pSaveFrame;
}
/*
 * The USER-VISIBLE string coercion a builtin performs on a `mixed` argument or
 * array element: the builtin-side twin of PH7_MemObjToStringUV's opcode sites.
 * An ARRAY warns "Array to string conversion" and still renders as "Array"; an
 * object whose class has no __toString() -- or one whose __toString() threw --
 * is php's catchable "could not be converted to string" Error, and the builtin
 * must answer that instead of a value.
 *
 * On success pzData and pnLen receive the NUL-terminated bytes (both optional).
 * On a throw they are set to the empty string and the status is returned AND
 * recorded on the call context, so OP_CALL cannot mistake the call for a normal
 * return; a builtin that has already produced output (printf) still keeps it,
 * which is what php does.
 *
 * The public ph7_value_to_string() stays SILENT on purpose: it is the embedder
 * API, and the INTERNAL coercions behind it (array-key canonicalisation, sort
 * comparisons, print_r/var_export/serialize) must not throw -- php's do not
 * either.
 */
PH7_PRIVATE sxi32 PH7_ValueToStringUV(ph7_context *pCtx,ph7_value *pValue,const char **pzData,int *pnLen)
{
	sxi32 rc = PH7_MemObjToStringUV(pValue);
	if( rc != SXRET_OK ){
		if( pCtx ){
			pCtx->nThrowRc = rc;
		}
		if( pzData ){
			*pzData = "";
		}
		if( pnLen ){
			*pnLen = 0;
		}
		return rc;
	}
	if( pzData || pnLen ){
		const char *zData = ph7_value_to_string(pValue,pnLen);
		if( pzData ){
			*pzData = zData;
		}
	}
	return SXRET_OK;
}
/*
 * The same user-visible coercion for a builtin that php does NOT stop for.
 * zend's zval_get_string leaves the empty string behind when it throws and the
 * C function carries on, so `str_replace()`'s `&$count` still comes back written
 * from a call that threw. Only the FIRST un-stringable value raises -- a second
 * one would land two Errors for one call -- while every OTHER kind of value is
 * converted normally either way (an array still warns, a scalar still spells
 * itself out), which is what keeps the elements AFTER the failure intact.
 *
 * pzData/pnLen always come back usable, so the caller has nothing to check.
 */
PH7_PRIVATE void PH7_ValueToStringUVOnce(ph7_context *pCtx,ph7_value *pValue,
	const char **pzData,int *pnLen)
{
	if( pCtx && pCtx->nThrowRc != 0 && PH7_MemObjIsNotStringable(pValue) ){
		if( pzData ){ *pzData = ""; }
		if( pnLen ){ *pnLen = 0; }
		return;
	}
	(void)PH7_ValueToStringUV(pCtx,pValue,pzData,pnLen);
}
/*
 * The same coercion again, for a builtin that must FINISH ITS OUTPUT before the
 * Error is raised. php's C functions carry on past the throw and the bytes they
 * write reach the stream BEFORE the exception surfaces:
 * `file_put_contents($f,['A',$obj,'B'])` leaves "AB" behind and `fputcsv()`
 * writes its whole line with an empty field. A throw raised from inside a
 * builtin HERE runs the enclosing catch immediately, so raising in place would
 * put the catch's own output in front of the builtin's.
 *
 * Answers the class that could not be converted (and the empty string with it),
 * leaving the caller to raise once its writing is done; 0 when the value
 * converted, which is every other kind -- an array still warns here, in place,
 * exactly as php's does.
 */
PH7_PRIVATE ph7_class *PH7_ValueToStringUVDefer(ph7_context *pCtx,ph7_value *pValue,
	const char **pzData,int *pnLen)
{
	if( PH7_MemObjIsNotStringable(pValue) ){
		ph7_class_instance *pInst = (ph7_class_instance *)pValue->x.pOther;
		if( pzData ){ *pzData = ""; }
		if( pnLen ){ *pnLen = 0; }
		return pInst ? pInst->pClass : 0;
	}
	(void)PH7_ValueToStringUV(pCtx,pValue,pzData,pnLen);
	return 0;
}
