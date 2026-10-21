--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_encode_numericentity() and mb_decode_numericentity()
--SKIPIF--
<?php if (!function_exists('mb_strlen')) die('skip mbstring'); ?>
--FILE--
<?php
// mb_encode_numericentity() turns each code point a range of the map covers into
// `&#N;` (or `&#xN;`), adding the offset and applying the mask; the decoder
// reverses it for an entity of 1-10 decimal or 1-8 hex digits, an optional `;`
// closing it, and copies anything else as written.
$m = [0x80, 0x10FFFF, 0, 0x1FFFFF];
foreach ([[0, 0xFFFF, 0, 0xFFFF], [0x80, 0x10ffff, 0, 0x1fffff], ["0", "65535", 0.0, true], [null, false, 0, 0xFFFF]] as $map) {
    try { echo bin2hex(mb_encode_numericentity("aé€", $map)), "\n"; } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
}
foreach ([[1, 2, 3], ["x", 1, 2, 3], [[1], 1, 2, 3]] as $map) {
    try { mb_encode_numericentity("a", $map); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
}
echo mb_encode_numericentity("aé€😀", $m), "|", mb_encode_numericentity("aé€😀", $m, null, true), "|", mb_encode_numericentity("é", [0, 0xffff, 5, 0xff]), "\n";
echo mb_encode_numericentity("\xffa\xe9", $m), "|", bin2hex(mb_encode_numericentity("\xe9", $m, "ISO-8859-1")), "\n";
foreach (['&#233;', '&#xE9;', '&#xe9', '&#233', '&#', '&#x', '&#;', '&#x;', '&amp;', '&#55296;', '&#1114112;', '&#99999999999;', '&#4294967295;', '&#x110000;', '&#XE9;', 'a&&#233;b', '&#0233;', '&#000000000233;', '&#x0000000E9;', "&#233;\xff"] as $s) {
    echo json_encode($s), ' => ', bin2hex(mb_decode_numericentity($s, $m)), "\n";
}
echo mb_decode_numericentity('&#238;', [0x80, 0xFFFF, 5, 0xFFFF]), "|", bin2hex(mb_decode_numericentity('&#233;', $m, 'ISO-8859-1')), "|", bin2hex(mb_decode_numericentity('&#8364;', $m, 'ISO-8859-1')), "\n";
try { mb_decode_numericentity('x', $m, 'nope'); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
--EXPECT--
262339373b26233233333b2623383336343b
6126233233333b2623383336343b
2623313b2623313b2623303b
61c3a9e282ac
ValueError: mb_encode_numericentity(): Argument #2 ($map) must have a multiple of 4 elements
ValueError: mb_encode_numericentity(): Argument #2 ($map) must only be composed of values of type int
ValueError: mb_encode_numericentity(): Argument #2 ($map) must only be composed of values of type int
a&#233;&#8364;&#128512;|a&#xE9;&#x20AC;&#x1F600;|&#238;
?a?|26233233333b
"&#233;" => c3a9
"&#xE9;" => c3a9
"&#xe9" => c3a9
"&#233" => c3a9
"&#" => 2623
"&#x" => 262378
"&#;" => 26233b
"&#x;" => 2623783b
"&amp;" => 26616d703b
"&#55296;" => eda080
"&#1114112;" => 2623313131343131323b
"&#99999999999;" => 262339393939393939393939393b
"&#4294967295;" => 2623343239343936373239353b
"&#x110000;" => 2623783131303030303b
"&#XE9;" => 26235845393b
"a&&#233;b" => 6126c3a962
"&#0233;" => c3a9
"&#000000000233;" => 26233030303030303030303233333b
"&#x0000000E9;" => 2623783030303030303045393b
 => c3a93f
é|e9|3f
ValueError: mb_decode_numericentity(): Argument #3 ($encoding) must be a valid encoding, "nope" given
