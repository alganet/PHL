--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mbstring speaks UCS-2, UCS-2BE and UCS-2LE as php does
--SKIPIF--
<?php if (!extension_loaded("mbstring")) echo "skip needs ext/mbstring"; ?>
--FILE--
<?php
// UCS-2 is php's fixed-width 16-bit encoding: a length is the byte count halved,
// every unit is a character (a lone surrogate included), a trailing odd byte is
// the one error character, a code point above U+FFFF has no unit, and only the
// plain `UCS-2` name reads a leading byte-order mark when a string is converted.
$s = "\x00A\x00\xe9\xd8\x3d\x00B";   // A é <hi surrogate> B in UCS-2BE
foreach (['UCS-2BE', 'UCS-2LE', 'UCS-2'] as $e) {
    echo "== $e\n";
    $t = $e === 'UCS-2LE' ? "A\x00\xe9\x00=\xd8B\x00" : $s;
    echo bin2hex(mb_convert_encoding($t, 'UTF-8', $e)), ' ', mb_strlen($t, $e), ' ', var_export(mb_check_encoding($t, $e), true), "\n";
    echo bin2hex(mb_substr($t, 1, 2, $e)), ' ', var_export(mb_strpos($t, mb_convert_encoding('B', $e, 'UTF-8'), 0, $e), true), "\n";
    echo bin2hex(mb_convert_encoding("A\u{e9}\u{FFFF}\u{1F600}", $e, 'UTF-8')), ' ', bin2hex(mb_chr(0xe9, $e)), ' ', var_export(mb_chr(0x1F600, $e), true), ' ', mb_ord(mb_chr(0x263A, $e), $e), "\n";
    echo bin2hex(mb_strtoupper(mb_convert_encoding('ab', $e, 'UTF-8'), $e)), ' ', mb_strwidth(mb_convert_encoding("a\u{3042}", $e, 'UTF-8'), $e), ' ', count(mb_str_split($t, 1, $e)), ' ', bin2hex(mb_scrub("\x00A\x00", $e)), "\n";
    echo bin2hex(mb_convert_encoding("\x00A", 'ISO-8859-1', $e)), ' ', bin2hex(mb_convert_encoding("A\xe9", $e, 'ISO-8859-1')), "\n";
}
echo bin2hex(mb_convert_encoding("\xFE\xFF\x00A", 'UTF-8', 'UCS-2')), ' ', bin2hex(mb_convert_encoding("\xFF\xFEA\x00", 'UTF-8', 'UCS-2')), ' ', bin2hex(mb_convert_encoding("\x00\x41\xFE\xFF", 'UTF-8', 'UCS-2')), "\n";
foreach (['ucs2', 'UNICODE', 'ISO-10646-UCS-2', 'byte2be', 'BYTE2LE'] as $a) echo $a, ' ', bin2hex(mb_convert_encoding('A', $a, 'UTF-8')), "\n";
try { mb_internal_encoding('UCS-2'); echo mb_internal_encoding(), "\n"; } catch (ValueError $v) { echo $v->getMessage(), "\n"; }
var_dump(in_array("UCS-2BE", mb_list_encodings()), mb_detect_encoding("AB", ["UCS-2BE", "ASCII"]));
--EXPECT--
== UCS-2BE
41c3a9eda0bd42 4 true
00e9d83d 3
004100e9ffff003f 00e9 false 9786
00410042 3 4 0041003f
41 004100e9
== UCS-2LE
41c3a9eda0bd42 4 true
e9003dd8 3
4100e900ffff3f00 e900 false 9786
41004200 3 4 00413f00
3f 4100e900
== UCS-2
41c3a9eda0bd42 4 true
00e9d83d 3
004100e9ffff003f 00e9 false 9786
00410042 3 4 0041003f
41 004100e9
41 41 41efbbbf
ucs2 0041
UNICODE 0041
ISO-10646-UCS-2 0041
byte2be 0041
BYTE2LE 4100
UCS-2
bool(true)
string(5) "ASCII"
