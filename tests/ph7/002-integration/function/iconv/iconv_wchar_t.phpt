--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7 / PHP: iconv's WCHAR_T is glibc's unchecked 32-bit INTERNAL form
--SKIPIF--
<?php
// The rows are glibc's own tables and grammar, which PHL reproduces on every
// platform; a php over another iconv (libiconv on macOS and Windows) answers
// its library's, so only the oracle is skipped there.
if (function_exists('zend_version') && (!defined('ICONV_IMPL') || ICONV_IMPL !== 'glibc')) {
    echo 'skip the oracle iconv is not glibc';
}
?>
--FILE--
<?php
/* glibc's WCHAR_T is its INTERNAL form: native-order 32-bit units, read
 * UNCHECKED. What checks a value is the converter that writes it -- UTF-8
 * refuses a surrogate and anything past 0x7FFFFFFF, UTF-16/UTF-32 anything
 * past U+10FFFF -- while the two UCS-4 converters write whatever they get. */
set_error_handler(function ($no, $str) { echo "  W: $str\n"; return true; });
$hex = fn($r) => $r === false ? 'false' : bin2hex($r);
foreach (['WCHAR_T', 'wchar_t', 'WCHAR_T//IGNORE', 'WCHAR_T//TRANSLIT'] as $cs) {
    echo "UTF-8 -> $cs: ", $hex(iconv('UTF-8', $cs, "A\u{e9}\u{20ac}\u{1f600}")), "\n";
}
$units = ["\x00\x00\x11\x00", "\xff\xff\xff\x7f", "\x00\x00\x00\x80", "\xff\xff\xff\xff",
          "\x00\xd8\x00\x00", "\xfe\xff\x00\x00", "\x00\x00\x00\x00"];
foreach ($units as $u) {
    foreach (['UTF-8', 'UCS-4LE', 'UCS-4', 'UTF-16LE', 'UTF-32LE', 'ISO-8859-1'] as $to) {
        echo bin2hex($u), " -> $to: ", $hex(@iconv('WCHAR_T', $to, $u)), "\n";
    }
}
foreach (["\x00\x00\x11\x00", "\x00\xd8\x00\x00", "\x00\x00\x00\x80"] as $u) {
    foreach (['UCS-4LE', 'UCS-4BE', 'UTF-32LE'] as $from) {
        echo "$from ", bin2hex($u), " -> WCHAR_T: ", $hex(@iconv($from, 'WCHAR_T', $u)), "\n";
    }
}
foreach (['UTF-8//TRANSLIT', 'UTF-8//IGNORE', 'ISO-8859-1//TRANSLIT', 'UTF-16LE//TRANSLIT', 'UTF-16LE//IGNORE'] as $to) {
    foreach (["A\0\0\0\x00\x00\x00\x80B\0\0\0", "A\0\0\0\x00\xd8\x00\x00B\0\0\0"] as $s) {
        echo "$to ", bin2hex($s), ": ", $hex(@iconv('WCHAR_T', $to, $s)), "\n";
    }
}
echo "truncated: ", $hex(@iconv('WCHAR_T', 'UTF-8', "A\0\0")), "\n";
echo "into itself:\n";
var_dump(iconv('WCHAR_T//IGNORE', 'wchar_t//TRANSLIT', "x\0\0\0"));
var_dump(iconv_mime_encode('S', "x\0\0\0", ['input-charset' => 'WCHAR_T', 'output-charset' => 'WCHAR_T']));
var_dump(iconv_mime_decode("=?WCHAR_T?B?" . base64_encode("x\0\0\0") . "?=", 0, 'WCHAR_T'));
echo "the string family:\n";
var_dump(iconv_strlen("A\0\0\0\x00\xd8\0\0", 'WCHAR_T'), iconv_strlen("A\0\0", 'WCHAR_T'));
var_dump(bin2hex(iconv_substr("A\0\0\0B\0\0\0C\0\0\0", 1, 1, 'WCHAR_T')));
var_dump(iconv_strpos("A\0\0\0B\0\0\0", "B\0\0\0", 0, 'WCHAR_T'));
var_dump(iconv_mime_encode('S', "x\0\0\0", ['input-charset' => 'WCHAR_T', 'output-charset' => 'UTF-8']));
var_dump(iconv_mime_decode("=?WCHAR_T?B?" . base64_encode("x\0\0\0") . "?=", 0, 'UTF-8'));
--EXPECT--
UTF-8 -> WCHAR_T: 41000000e9000000ac20000000f60100
UTF-8 -> wchar_t: 41000000e9000000ac20000000f60100
UTF-8 -> WCHAR_T//IGNORE: 41000000e9000000ac20000000f60100
UTF-8 -> WCHAR_T//TRANSLIT: 41000000e9000000ac20000000f60100
00001100 -> UTF-8: f4908080
00001100 -> UCS-4LE: 00001100
00001100 -> UCS-4: 00110000
00001100 -> UTF-16LE:   W: iconv(): Detected an illegal character in input string
false
00001100 -> UTF-32LE:   W: iconv(): Detected an illegal character in input string
false
00001100 -> ISO-8859-1:   W: iconv(): Detected an illegal character in input string
false
ffffff7f -> UTF-8: fdbfbfbfbfbf
ffffff7f -> UCS-4LE: ffffff7f
ffffff7f -> UCS-4: 7fffffff
ffffff7f -> UTF-16LE:   W: iconv(): Detected an illegal character in input string
false
ffffff7f -> UTF-32LE:   W: iconv(): Detected an illegal character in input string
false
ffffff7f -> ISO-8859-1:   W: iconv(): Detected an illegal character in input string
false
00000080 -> UTF-8:   W: iconv(): Detected an illegal character in input string
false
00000080 -> UCS-4LE: 00000080
00000080 -> UCS-4: 80000000
00000080 -> UTF-16LE:   W: iconv(): Detected an illegal character in input string
false
00000080 -> UTF-32LE:   W: iconv(): Detected an illegal character in input string
false
00000080 -> ISO-8859-1:   W: iconv(): Detected an illegal character in input string
false
ffffffff -> UTF-8:   W: iconv(): Detected an illegal character in input string
false
ffffffff -> UCS-4LE: ffffffff
ffffffff -> UCS-4: ffffffff
ffffffff -> UTF-16LE:   W: iconv(): Detected an illegal character in input string
false
ffffffff -> UTF-32LE:   W: iconv(): Detected an illegal character in input string
false
ffffffff -> ISO-8859-1:   W: iconv(): Detected an illegal character in input string
false
00d80000 -> UTF-8:   W: iconv(): Detected an illegal character in input string
false
00d80000 -> UCS-4LE: 00d80000
00d80000 -> UCS-4: 0000d800
00d80000 -> UTF-16LE:   W: iconv(): Detected an illegal character in input string
false
00d80000 -> UTF-32LE:   W: iconv(): Detected an illegal character in input string
false
00d80000 -> ISO-8859-1:   W: iconv(): Detected an illegal character in input string
false
feff0000 -> UTF-8: efbfbe
feff0000 -> UCS-4LE: feff0000
feff0000 -> UCS-4: 0000fffe
feff0000 -> UTF-16LE: feff
feff0000 -> UTF-32LE: feff0000
feff0000 -> ISO-8859-1:   W: iconv(): Detected an illegal character in input string
false
00000000 -> UTF-8: 00
00000000 -> UCS-4LE: 00000000
00000000 -> UCS-4: 00000000
00000000 -> UTF-16LE: 0000
00000000 -> UTF-32LE: 00000000
00000000 -> ISO-8859-1: 00
UCS-4LE 00001100 -> WCHAR_T: 00001100
UCS-4BE 00001100 -> WCHAR_T: 00110000
UTF-32LE 00001100 -> WCHAR_T:   W: iconv(): Detected an illegal character in input string
false
UCS-4LE 00d80000 -> WCHAR_T: 00d80000
UCS-4BE 00d80000 -> WCHAR_T: 0000d800
UTF-32LE 00d80000 -> WCHAR_T:   W: iconv(): Detected an illegal character in input string
false
UCS-4LE 00000080 -> WCHAR_T:   W: iconv(): Detected an illegal character in input string
false
UCS-4BE 00000080 -> WCHAR_T: 80000000
UTF-32LE 00000080 -> WCHAR_T:   W: iconv(): Detected an illegal character in input string
false
UTF-8//TRANSLIT 410000000000008042000000: 413f42
UTF-8//TRANSLIT 4100000000d8000042000000: 413f42
UTF-8//IGNORE 410000000000008042000000: 4142
UTF-8//IGNORE 4100000000d8000042000000: 4142
ISO-8859-1//TRANSLIT 410000000000008042000000: 413f42
ISO-8859-1//TRANSLIT 4100000000d8000042000000: 413f42
UTF-16LE//TRANSLIT 410000000000008042000000: 41003f004200
UTF-16LE//TRANSLIT 4100000000d8000042000000:   W: iconv(): Detected an illegal character in input string
false
UTF-16LE//IGNORE 410000000000008042000000: 41004200
UTF-16LE//IGNORE 4100000000d8000042000000: 41004200
truncated:   W: iconv(): Detected an incomplete multibyte character in input string
false
into itself:
  W: iconv(): Wrong encoding, conversion from "WCHAR_T//IGNORE" to "wchar_t//TRANSLIT" is not allowed
bool(false)
  W: iconv_mime_encode(): Wrong encoding, conversion from "WCHAR_T" to "WCHAR_T" is not allowed
bool(false)
  W: iconv_mime_decode(): Wrong encoding, conversion from "???" to "WCHAR_T" is not allowed
bool(false)
the string family:
  W: iconv_strlen(): Detected an incomplete multibyte character in input string
int(2)
bool(false)
string(8) "42000000"
int(1)
string(18) ": =?UTF-8?B?eA==?="
string(1) "x"
