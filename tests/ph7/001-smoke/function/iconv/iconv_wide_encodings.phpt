--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7 / PHP: iconv() converts UTF-16, UTF-32, UCS-2 and UCS-4 -- marks, byte order, surrogates and ranges as glibc reads and writes them
--SKIPIF--
<?php
// The byte orders, the marks and the //IGNORE rules are glibc's on x86; a php
// over another iconv (libiconv on macOS and Windows) answers its library's.
if (function_exists('zend_version') && (!defined('ICONV_IMPL') || ICONV_IMPL !== 'glibc')) {
    echo 'skip the oracle iconv is not glibc';
}
?>
--FILE--
<?php
$icwHex = fn($r) => $r === false ? 'false' : bin2hex($r);
$icwNames = ['UTF-16', 'UTF-16LE', 'UTF-16BE', 'UTF-32', 'UTF-32LE', 'UTF-32BE', 'UNICODE', 'UCS-2', 'UCS-2BE', 'UCS-4', 'UCS-4LE'];
/* Writing. UTF-16, UTF-32 and UNICODE put a little-endian byte-order mark in
 * front of the first character (so an empty string stays empty); UCS-2 is
 * little-endian and UCS-4 big-endian, without one. UTF-16 and UTF-32 stop at
 * U+10FFFF, UCS-2 at the BMP, UCS-4 holds the six-byte UTF-8 range. */
foreach ($icwNames as $icwN) {
    echo str_pad($icwN, 9);
    foreach (['', 'a', "\u{FEFF}", "\u{10000}", "\u{10FFFF}", "\xF4\x90\x80\x80", "\xFC\x84\x80\x80\x80\x80"] as $icwS) {
        echo ' ', $icwHex(@iconv('UTF-8', $icwN, $icwS));
    }
    echo "\n";
}
/* Reading. A mark is read only at the very start and only by the marked
 * names (later it is U+FEFF); without one they are little-endian. A lone or
 * misordered surrogate is refused, and so is a unit past the name's range; a
 * string that ends inside a unit is an incomplete character. */
$icwIn = ["\x00a", "\xFE\xFF\x00a", "\xFF\xFEa\x00", "\xFF\xFE", "\x00a\xFE\xFF\x00b", "\x3D\xD8\x00\xDE", "\xD8\x3D\xDE\x00",
          "\x00\xD8\x00\x00", "\x00\x00\x11\x00", "\x00\x11\x00\x00", "\x7F\xFF\xFF\xFF", "abc"];
foreach ($icwNames as $icwN) {
    echo str_pad($icwN, 9);
    foreach ($icwIn as $icwS) {
        echo ' ', $icwHex(@iconv($icwN, 'UTF-8', $icwS));
    }
    echo "\n";
}
set_error_handler(function ($no, $str) { echo "  ($str)"; return true; });
foreach (["\x00", "abc", "\xD8\x3D", "\x00\xDC"] as $icwS) {
    echo bin2hex($icwS), ':';
    foreach (['UTF-16BE', 'UCS-4'] as $icwN) { echo ' ', $icwHex(iconv($icwN, 'UTF-8', $icwS)); }
    echo "\n";
}
restore_error_handler();
/* //TRANSLIT writes each replacement as a stream of its own, so a marked name
 * marks each one -- twice in a row when the string starts with one. The mark
 * goes out when a character reaches the writer, held or not. */
foreach (["\u{1F600}a", "a\u{1F600}\u{1F600}", "a\u{10400}", "a\u{E0041}b"] as $icwS) {
    echo bin2hex($icwS), ': ', bin2hex(iconv('UTF-8', 'UNICODE//TRANSLIT', $icwS)), ' ', bin2hex(iconv('UTF-8', 'UCS-2//TRANSLIT', $icwS)), "\n";
}
echo $icwHex(@iconv('UCS-4', 'UTF-16//IGNORE', "\x04\x00\xFF\x61")), ' ', $icwHex(@iconv('UNICODE', 'UNICODE//IGNORE', "\xFF\xFE")), "\n";
/* //IGNORE: a refused input unit is stepped over whole, and a drop turns a
 * truncated tail into an illegal sequence only within one conversion call. */
foreach ([["UCS-4LE", "a\0\0\0\xFF\xFF\xFF\xFFb\0\0\0"], ["UTF-16LE", "a\0\x00\xDCb\0"], ["UCS-4LE", "a\0\0\0\0\0\x11\0A"],
          ["UCS-4LE", "a\0\0\0\0\0\x11\0AB"], ["UTF-32LE", "\xDC\x3D\xFE\x72\x3D\xFE\x00"]] as [$icwN, $icwS]) {
    echo $icwN, ' ', bin2hex($icwS), ' ', $icwHex(@iconv($icwN, 'UTF-16LE//IGNORE', $icwS)), "\n";
}
/* A surrogate code point is a character only to UCS-4, which reads and
 * writes it; every other writer refuses it -- UTF-8 as a character it has no
 * room for, the UTF-16/UTF-32/UCS-2 writers as an illegal sequence even
 * //TRANSLIT leaves alone. */
$icwSur = "a\0\0\0\x00\xD8\x00\x00b\0\0\0";
foreach (['UCS-4', 'UTF-16LE', 'UTF-32', 'UTF-8', 'ISO-8859-1'] as $icwN) {
    echo str_pad($icwN, 11);
    foreach (['', '//TRANSLIT', '//IGNORE'] as $icwX) { echo ' ', $icwHex(@iconv('UCS-4LE', $icwN . $icwX, $icwSur)); }
    echo "\n";
}
/* The names glibc gives them. */
foreach (['UTF16', 'utf-16le', 'UTF32BE', 'CSUNICODE', 'UNICODELITTLE', 'UNICODEBIG', 'UCS2', 'ISO-10646/UCS2',
          'UCS-4BE', 'ISO-10646', 'ISO-10646/UCS4', '10646-1:1993', '10646-1:1993/UCS4', 'CSUCS4', 'UCS4LE'] as $icwN) {
    echo str_pad($icwN, 18), $icwHex(@iconv('UTF-8', $icwN, 'a')), "\n";
}
/* The string family counts characters, not the mark, and a slice is written
 * fresh: a marked name's slice opens with a little-endian mark of its own. */
$icwS = "\xFE\xFF\x00a\x00b\xD8\x3D\xDE\x00";
var_dump(iconv_strlen($icwS, 'UTF-16'), bin2hex(iconv_substr($icwS, 1, 2, 'UTF-16')), iconv_strpos($icwS, "\x00b", 0, 'UTF-16BE'),
         iconv_strrpos(iconv('UTF-8', 'UTF-32', 'abab'), iconv('UTF-8', 'UTF-32', 'b'), 'UTF-32'), iconv_mime_decode('=?UTF-16?B?//5hAGIA?=', 0, 'UTF-8'));
?>
--EXPECT--
UTF-16     fffe6100 fffefffe fffe00d800dc fffeffdbffdf false false
UTF-16LE   6100 fffe 00d800dc ffdbffdf false false
UTF-16BE   0061 feff d800dc00 dbffdfff false false
UTF-32     fffe000061000000 fffe0000fffe0000 fffe000000000100 fffe0000ffff1000 false false
UTF-32LE   61000000 fffe0000 00000100 ffff1000 false false
UTF-32BE   00000061 0000feff 00010000 0010ffff false false
UNICODE    fffe6100 fffefffe false false false false
UCS-2      6100 fffe false false false false
UCS-2BE    0061 feff false false false false
UCS-4      00000061 0000feff 00010000 0010ffff 00110000 04000000
UCS-4LE    61000000 fffe0000 00000100 ffff1000 00001100 00000004
UTF-16    e68480 61 61  e68480efbfbee68880 f09f9880 e3b798c39e false 0011 e1848000 efbdbfefbfbf false
UTF-16LE  e68480 efbfbee68480 efbbbf61 efbbbf e68480efbfbee68880 f09f9880 e3b798c39e false 0011 e1848000 efbdbfefbfbf false
UTF-16BE  61 efbbbf61 efbfbee68480 efbfbe 61efbbbf62 e3b798c39e f09f9880 c39800 00e18480 1100 e7bfbfefbfbf false
UTF-32    false false false false false false false false false e18480 false false
UTF-32LE  false false false false false false false false false e18480 false false
UTF-32BE  false false false false false false false false e18480 false false false
UNICODE   e68480 61 61  e68480efbfbee68880 false e3b798c39e false 0011 e1848000 efbdbfefbfbf false
UCS-2     e68480 efbfbee68480 efbbbf61 efbbbf e68480efbfbee68880 false e3b798c39e false 0011 e1848000 efbdbfefbfbf false
UCS-2BE   61 efbbbf61 efbfbee68480 efbfbe 61efbbbf62 e3b798c39e false c39800 00e18480 1100 e7bfbfefbfbf false
UCS-4     false false false false false fcbdb680839e false f8b6808080 e18480 f4908080 fdbfbfbfbfbf false
UCS-4LE   false fda1808fbfbe f8989fbbbf false false false f8b7a3b798 false f4908080 e18480 false false
00:   (iconv(): Detected an incomplete multibyte character in input string)false   (iconv(): Detected an incomplete multibyte character in input string)false
616263:   (iconv(): Detected an incomplete multibyte character in input string)false   (iconv(): Detected an incomplete multibyte character in input string)false
d83d:   (iconv(): Detected an incomplete multibyte character in input string)false   (iconv(): Detected an incomplete multibyte character in input string)false
00dc: c39c   (iconv(): Detected an incomplete multibyte character in input string)false
f09f988061: fffefffe3a002d0044006100 3a002d0044006100
61f09f9880f09f9880: fffe6100fffe3a002d004400fffe3a002d004400 61003a002d0044003a002d004400
61f0909080: fffe6100fffe3f00 61003f00
61f3a0818162: fffe61006200 61006200
fffe 
UCS-4LE 61000000ffffffff62000000 61006200
UTF-16LE 610000dc6200 61006200
UCS-4LE 610000000000110041 6100
UCS-4LE 61000000000011004142 false
UTF-32LE dc3dfe723dfe00 false
UCS-4       000000610000d80000000062 000000610000d80000000062 000000610000d80000000062
UTF-16LE    false false 61006200
UTF-32      false false fffe00006100000062000000
UTF-8       false 613f62 6162
ISO-8859-1  false 613f62 6162
UTF16             fffe6100
utf-16le          6100
UTF32BE           00000061
CSUNICODE         fffe6100
UNICODELITTLE     6100
UNICODEBIG        0061
UCS2              6100
ISO-10646/UCS2    6100
UCS-4BE           00000061
ISO-10646         00000061
ISO-10646/UCS4    00000061
10646-1:1993      00000061
10646-1:1993/UCS4 00000061
CSUCS4            00000061
UCS4LE            false
int(3)
string(16) "fffe62003dd800de"
int(2)
int(3)
string(2) "ab"
