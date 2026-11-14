--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7 / PHP: iconv's BIG5 is glibc's converter, byte for byte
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
/* glibc's BIG5: a lead 0xA1..0xF9 with a trail in 0x40..0x7E or 0xA1..0xFE,
 * 0x80 as itself, 0x81..0xA0 and 0xFA..0xFF refused alone; a trail out of range
 * refuses the lead alone, an unassigned pair refuses itself. Ten code points
 * have two cells, and glibc writes eight of them into the first. */
$hex = fn($r) => $r === false ? 'F' : bin2hex($r);
foreach (["\xA4\xA4\xA4\xE5", "\xA1\x3F\xA4\x40", "\xA1\x7F\xA4\x40", "\xA1\xA0\xA4\x40", "\xC8\xA1", "\xF9\xFE", "\xF9\xF9",
          "\xA2\xCC", "\xA4\x51", "\x80", "\x85Z", "\xFF\xA4\x40", "\xFA\x40\xA4\x40", "a\xA1", "a\xFA"] as $s) {
    $GLOBALS['m'] = '';
    set_error_handler(function ($n, $m) { $GLOBALS['m'] = $m; return true; });
    $r = iconv('BIG5', 'UTF-8', $s);
    $i = iconv('BIG5', 'UTF-8//IGNORE', $s);
    restore_error_handler();
    echo bin2hex($s), ": ", $hex($r), " ignore=", $hex($i), " ", $GLOBALS['m'], "\n";
}
foreach (["中", "\u{5341}", "\u{5345}", "\u{2550}", "\u{af}", "\u{ffe0}", "\u{a2}", "\u{2033}", "\u{33a7}", "\u{1f600}"] as $u) {
    echo json_encode($u), " => ", $hex(@iconv('UTF-8', 'BIG5', $u)), " translit=", $hex(@iconv('UTF-8', 'BIG5//TRANSLIT', $u)), "\n";
}
foreach (['BIG-5', 'big5', 'BIG-FIVE', 'BIGFIVE', 'CN-BIG5', 'CP950'] as $n) echo "$n: ", $hex(iconv('UTF-8', $n, "中")), "\n";
$o = '';
for ($l = 0x80; $l < 0x100; $l++) for ($t = 0x30; $t < 0x100; $t++) { $o .= $hex(@iconv('BIG5', 'UCS-4LE', chr($l) . chr($t))) . ','; }
for ($cp = 0x80; $cp < 0x10000; $cp++) { if ($cp < 0xD800 || $cp > 0xDFFF) $o .= $hex(@iconv('UCS-4LE', 'BIG5', pack('V', $cp))) . ','; }
echo "table: ", md5($o), "\n";
var_dump(iconv_strlen("a\xA4\xA4b", 'BIG5'), bin2hex(iconv_substr("a\xA4\xA4b", 1, 1, 'BIG5')), iconv_strpos("\xA4\xA4\xA4\xE5", "\xA4\xE5", 0, 'BIG5'));
--EXPECT--
a4a4a4e5: e4b8ade69687 ignore=e4b8ade69687 
a13fa440: F ignore=3fe4b880 iconv(): Detected an illegal character in input string
a17fa440: F ignore=7fe4b880 iconv(): Detected an illegal character in input string
a1a0a440: F ignore=e4b880 iconv(): Detected an illegal character in input string
c8a1: ef9fab ignore=ef9fab 
f9fe: e29693 ignore=e29693 
f9f9: e29590 ignore=e29590 
a2cc: e58d81 ignore=e58d81 
a451: e58d81 ignore=e58d81 
80: c280 ignore=c280 
855a: F ignore=5a iconv(): Detected an illegal character in input string
ffa440: F ignore=e4b880 iconv(): Detected an illegal character in input string
fa40a440: F ignore=40e4b880 iconv(): Detected an illegal character in input string
61a1: F ignore=F iconv(): Detected an incomplete multibyte character in input string
61fa: F ignore=61 iconv(): Detected an illegal character in input string
"\u4e2d" => a4a4 translit=a4a4
"\u5341" => a451 translit=a451
"\u5345" => a4ca translit=a4ca
"\u2550" => a2a4 translit=a2a4
"\u00af" => a1c2 translit=a1c2
"\uffe0" => a246 translit=a246
"\u00a2" => F translit=63
"\u2033" => F translit=a1aca1ac
"\u33a7" => F translit=6da24173
"\ud83d\ude00" => F translit=3a2d44
BIG-5: a4a4
big5: a4a4
BIG-FIVE: a4a4
BIGFIVE: a4a4
CN-BIG5: a4a4
CP950: a4a4
table: d862282b0af43fd5fe37094dd05cb1cf
int(3)
string(4) "a4a4"
int(1)
