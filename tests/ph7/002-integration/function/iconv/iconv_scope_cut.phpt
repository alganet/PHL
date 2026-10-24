--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PHL: iconv() models three code sets and names its own implementation (PHL half of the twin pair)
--SKIPIF--
<?php
if (function_exists('zend_version')) {
    echo "skip PHL-pinned half of the twin pair";
}
?>
--FILE--
<?php
/* php's iconv is a shell over the platform's iconv(3), so which code sets it
 * knows is the platform's answer -- glibc has hundreds, musl has fewer, and
 * Windows' libiconv has a different set again. PHL converts with its own code
 * so a Windows build answers what a POSIX one does, and the scope cut fixes
 * that set at UTF-8, ISO-8859-1, US-ASCII, ISO-2022-JP, the single-byte code
 * pages mbstring has (Windows-1252, KOI8-R, ISO-8859-15, CP850...) and the
 * UTF-16/UTF-32/UCS-2/UCS-4 family. Every other
 * php-VALID name gets php's own "Wrong encoding" warning, which is what php
 * itself answers for a name its platform does not have. See the _zend half for
 * what glibc converts.
 *
 * WCHAR_T is among them: it is glibc's INTERNAL form, whose conversion into
 * UCS-4LE copies units unchecked while every other one checks them, so it is a
 * per-pair answer rather than a code set. ISO-2022-JP-2 and -3 are too: glibc
 * reaches those two names with SEPARATE converters over wider set repertoires
 * -- JIS X 0212, GB 2312, KS X 1001 -- and answering them with the narrower one
 * would convert a document it cannot actually hold. */
set_error_handler(function ($no, $str) { echo "  W: $str\n"; return true; });
foreach (["SJIS", "EUC-JP", "CP1250", "CP1253", "ISO-8859-11", "UTF-7",
          "WCHAR_T", "TIS-620", "MACINTOSH", "IBM903", "ISO-2022-JP-2",
          "ISO-2022-JP-3"] as $name) {
    echo str_pad($name, 14), " ", var_export(iconv("UTF-8", $name, "abc"), true), "\n";
}
/* And //TRANSLIT takes glibc's first replacement the target holds: a halfwidth
 * katakana's fullwidth form, which JIS X 0208 has, the same answer the _zend
 * half pins. */
echo bin2hex(iconv("UTF-8", "ISO-2022-JP//TRANSLIT", "\u{ff71}")), "\n";
restore_error_handler();
/* And what the extension says it IS. php reports the C library behind it
 * (`glibc`, its version); PHL reports itself and its own version, because a
 * program that branches on these has to see something true. */
var_dump(ICONV_IMPL, ICONV_VERSION === PHP_VERSION);
/* The two $mode bits iconv_mime_decode() reads are php's numbers either way. */
var_dump(ICONV_MIME_DECODE_STRICT, ICONV_MIME_DECODE_CONTINUE_ON_ERROR);
/* And the scope policy's standing refusals reach this family's int parameters: php only
 * DEPRECATES a null in a non-nullable scalar and a lossy float→int, so PHL
 * raises the TypeError php will eventually raise. See the _zend half. */
foreach ([
    'substr null offset' => fn () => iconv_substr("abc", null),
    'strpos null offset' => fn () => iconv_strpos("abc", "b", null),
    'substr lossy float' => fn () => iconv_substr("abcdef", 1.5),
    'substr exact float' => fn () => iconv_substr("abcdef", 1.0),
] as $label => $case) {
    echo str_pad($label, 20), " ";
    try { var_export($case()); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(); }
    echo "\n";
}
?>
--EXPECT--
SJIS             W: iconv(): Wrong encoding, conversion from "UTF-8" to "SJIS" is not allowed
false
EUC-JP           W: iconv(): Wrong encoding, conversion from "UTF-8" to "EUC-JP" is not allowed
false
CP1250           W: iconv(): Wrong encoding, conversion from "UTF-8" to "CP1250" is not allowed
false
CP1253           W: iconv(): Wrong encoding, conversion from "UTF-8" to "CP1253" is not allowed
false
ISO-8859-11      W: iconv(): Wrong encoding, conversion from "UTF-8" to "ISO-8859-11" is not allowed
false
UTF-7            W: iconv(): Wrong encoding, conversion from "UTF-8" to "UTF-7" is not allowed
false
WCHAR_T          W: iconv(): Wrong encoding, conversion from "UTF-8" to "WCHAR_T" is not allowed
false
TIS-620          W: iconv(): Wrong encoding, conversion from "UTF-8" to "TIS-620" is not allowed
false
MACINTOSH        W: iconv(): Wrong encoding, conversion from "UTF-8" to "MACINTOSH" is not allowed
false
IBM903           W: iconv(): Wrong encoding, conversion from "UTF-8" to "IBM903" is not allowed
false
ISO-2022-JP-2    W: iconv(): Wrong encoding, conversion from "UTF-8" to "ISO-2022-JP-2" is not allowed
false
ISO-2022-JP-3    W: iconv(): Wrong encoding, conversion from "UTF-8" to "ISO-2022-JP-3" is not allowed
false
1b244225221b2842
string(3) "PHL"
bool(false)
int(1)
int(2)
substr null offset   TypeError: iconv_substr(): Argument #2 ($offset) must be of type int, null given
strpos null offset   TypeError: iconv_strpos(): Argument #3 ($offset) must be of type int, null given
substr lossy float   TypeError: iconv_substr(): Argument #2 ($offset) must be of type int, float given
substr exact float   'bcdef'
--CLEAN--
<?php
