--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A surrogate code point written as UTF-8 is an error character; the UTF-16/32 and UCS writers keep it
--FILE--
<?php
$src = "\x00\x00\x00A\x00\x00\xD8\x00\x00\x00\xDF\xFF\x00\x00\x00B";
foreach ([0x3F, 'long', 'none', 0x2D] as $m) {
    mb_substitute_character($m);
    echo var_export($m, true), ': ', bin2hex(mb_convert_encoding($src, 'UTF-8', 'UCS-4')), "\n";
}
mb_substitute_character(0x3F);
foreach (['UTF-16BE', 'UTF-32LE', 'UCS-2', 'UCS-4LE'] as $to) {
    echo $to, ': ', bin2hex(mb_convert_encoding($src, $to, 'UCS-4')), "\n";
}
function test(string $desc, string $str) {
    echo $desc, ': ', bin2hex($str), ' ', var_export(mb_check_encoding($str, 'UTF-8'), true), "\n";
}
test('UCS-2', mb_convert_encoding("\xD8\x3D\xDE\x00", 'UTF-8', 'UCS-2'));
test('UCS-2LE', mb_convert_encoding("\x00\xDC", 'UTF-8', 'UCS-2LE'));
$vars = ["\xD8\x00"];
mb_convert_variables('UTF-8', 'UCS-2', $vars);
test('mb_convert_variables', $vars[0]);
test('mb_decode_numericentity', mb_decode_numericentity('&#55296;&#xDFFF;', [0, 0x10FFFF, 0, 0x1FFFFF], 'UTF-8'));
$haystack = "\xD8\x3D\xDE\x00\x00A\xD8\x3D\xDE\x01";
var_dump(mb_strpos($haystack, "\xD8\x3D\xDE\x01", 0, 'UCS-2'));
var_dump(mb_substr_count($haystack, "\xDE\x01", 'UCS-2'));
--EXPECT--
63: 413f3f42
'long': 41552b44383030552b4446464642
'none': 4142
45: 412d2d42
UTF-16BE: 0041d800dfff0042
UTF-32LE: 4100000000d80000ffdf000042000000
UCS-2: 0041d800dfff0042
UCS-4LE: 4100000000d80000ffdf000042000000
UCS-2: 3f3f true
UCS-2LE: 3f true
mb_convert_variables: 3f true
mb_decode_numericentity: 3f3f true
int(3)
int(1)
