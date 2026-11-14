--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7 / PHP: iconv's IBM943 is glibc's converter, byte for byte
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
/* glibc's IBM943 is CP932 with three control bytes rotated (0x1A, 0x1C and
 * 0x7F), a few cells and characters of its own (U+00B5, U+00A6 and the C1
 * controls written as one-way 0x7F) -- and a refused pair is skipped whole
 * under //IGNORE where CP932 skips its lead alone. A transliteration that has
 * a choice takes glibc's order: ㎂ is μA, not µA. */
$msg = '';
set_error_handler(function ($no, $str) use (&$msg) { $msg = $str; return true; });
$r = function ($x) use (&$msg) { $m = $msg; $msg = ''; return ($x === false ? 'false' : bin2hex($x)) . ($m !== '' ? " [$m]" : ''); };
foreach (['IBM943', 'IBM-943', 'CSIBM943'] as $cs) echo $cs, ": ", $r(iconv($cs, 'UTF-8', "\x1a\x1c\x7f\x81\x5c")), "\n";
foreach (["\x81\x5c", "\x81\x60", "\x81\x61", "\x81\x7c", "\xee\xfa", "\xfa\x55", "\x81\x00A", "\x80\x85A", "\x81", "\xa0"] as $s) {
    echo bin2hex($s), ": ", $r(iconv('IBM943', 'UTF-8', $s)), " | ", $r(iconv('IBM943', 'UTF-8//IGNORE', $s)), "\n";
}
foreach ([0x1A, 0x80, 0xB5, 0xA6, 0x2014, 0x2016, 0x2225, 0xFF5E, 0x3382, 0x2226, 0x1E2] as $c) {
    $u = mb_chr($c, 'UTF-8');
    printf("U+%04X: %s | %s | %s\n", $c, $r(iconv('UTF-8', 'IBM943', $u)), $r(iconv('UTF-8', 'IBM943//TRANSLIT', $u)), $r(iconv('UTF-8', 'IBM943//IGNORE', $u . 'x')));
}
$o = ''; for ($l = 0x80; $l <= 0xFF; $l++) for ($c = 0; $c <= 0xFF; $c++) { $s = chr($l) . chr($c); $o .= $r(iconv('IBM943', 'UTF-8', $s)) . $r(iconv('IBM943', 'UTF-8//IGNORE', $s . 'A')) . ','; } echo "pairs: ", md5($o), "\n";
$o = ''; for ($c = 0; $c <= 0xFFFF; $c++) { if ($c < 0xD800 || $c > 0xDFFF) { $u = mb_chr($c, 'UTF-8'); $o .= $r(iconv('UTF-8', 'IBM943', $u)) . $r(iconv('UTF-8', 'IBM943//TRANSLIT', $u)) . ','; } } echo "encode: ", md5($o), "\n";
echo $r(iconv_strlen("\x81\x5c\x1aA", 'IBM943')), " ", $r(iconv_substr("\x81\x5c\x1aA", 1, 2, 'IBM943')), " ", $r(iconv_strpos("\x81\x5c\x1aA", "A", 0, 'IBM943')), "\n";
echo $r(iconv_mime_encode('S', "\u{2014}\u{a6}x", ['input-charset' => 'UTF-8', 'output-charset' => 'IBM943', 'scheme' => 'B'])), "\n";
--EXPECT--
IBM943: 1c7f1ae28094
IBM-943: 1c7f1ae28094
CSIBM943: 1c7f1ae28094
815c: e28094 | e28094
8160: e3809c | e3809c
8161: e28096 | e28096
817c: e28892 | e28892
eefa: c2a6 | c2a6
fa55: c2a6 | c2a6
810041: false [iconv(): Detected an illegal character in input string] | 41
808541: false [iconv(): Detected an illegal character in input string] | 
81: false [iconv(): Detected an incomplete multibyte character in input string] | false [iconv(): Detected an incomplete multibyte character in input string]
a0: false [iconv(): Detected an illegal character in input string] | 
U+001A: 7f | 7f | 7f78
U+0080: 7f | 7f | 7f78
U+00B5: 7f | 7f | 7f78
U+00A6: fa55 | fa55 | fa5578
U+2014: 815c | 815c | 815c78
U+2016: 8161 | 8161 | 816178
U+2225: 8161 | 8161 | 816178
U+FF5E: 8160 | 8160 | 816078
U+3382: false [iconv(): Detected an illegal character in input string] | 83ca41 | 78
U+2226: false [iconv(): Detected an illegal character in input string] | 218161 | 78
U+01E2: false [iconv(): Detected an illegal character in input string] | 7f | 78
pairs: be27223837be737d18661c7cf29c10c4
encode: 45480f4c1afe4699100ee6f8f445a80f
33 1a41 32
533a203d3f49424d3934333f423f67567a365658673d3f3d
