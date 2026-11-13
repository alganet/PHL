--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7 / PHP: iconv's SJIS is glibc's converter, byte for byte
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
/* glibc's SJIS: JIS X 0201 Roman in the single bytes (0x5C is the yen sign,
 * 0x7E the overline, and both ASCII characters are written there too), its
 * katakana, JIS X 0208 in the pairs; 0x80, 0xA0 and 0xEB..0xFF refused alone,
 * a lead refused alone before a trail under 0x40 and with its trail otherwise.
 * Four characters php's mbstring folds into a neighbour's cell glibc refuses. */
$hex = fn($r) => $r === false ? 'F' : bin2hex($r);
foreach (["a\\b~c", "\x82\xA0", "\xB1", "\x88\x9F", "\xEA\xA4", "\x80Z", "\xA0Z", "\xEBZ", "\x81", "\x81\x3FZ", "\x88\x40Z",
          "\x81\x7FZ", "\x84\xBFZ", "\xEB\x81", "a\xFC"] as $s) {
    $GLOBALS['m'] = '';
    set_error_handler(function ($n, $m) { $GLOBALS['m'] = $m; return true; });
    $r = iconv('SJIS', 'UTF-8', $s);
    $i = iconv('SJIS', 'UTF-8//IGNORE', $s);
    restore_error_handler();
    echo bin2hex($s), ": ", $hex($r), " ignore=", $hex($i), " ", $GLOBALS['m'], "\n";
}
foreach (["\\", "~", "\u{a5}", "\u{203e}", "\u{ff3c}", "\u{ff5e}", "\u{301c}", "\u{ff0d}", "\u{ffe0}", "\u{af}", "\u{ffe3}", "\u{2225}", "\u{ffe2}", "\u{ff71}", "\u{1f600}"] as $u) {
    echo json_encode($u), " => ", $hex(@iconv('UTF-8', 'SJIS', $u)), " translit=", $hex(@iconv('UTF-8', 'SJIS//TRANSLIT', $u)), "\n";
}
foreach (['SHIFT_JIS', 'Shift-JIS', 'MS_KANJI', 'CSSHIFTJIS'] as $n) echo "$n: ", $hex(iconv('UTF-8', $n, "あ")), "\n";
$o = '';
for ($l = 0x80; $l < 0x100; $l++) for ($t = 0x40; $t < 0x100; $t++) { $o .= $hex(@iconv('SJIS', 'UCS-4LE', chr($l) . chr($t))) . ','; }
for ($cp = 0x80; $cp < 0x10000; $cp++) { if ($cp < 0xD800 || $cp > 0xDFFF) $o .= $hex(@iconv('UCS-4LE', 'SJIS', pack('V', $cp))) . ','; }
echo "table: ", md5($o), "\n";
var_dump(iconv_strlen("a\x82\xA0\xB1", 'SJIS'), bin2hex(iconv_substr("a\x82\xA0\\", 1, 2, 'SJIS')), iconv_strpos("\x82\xA0\x82\xA2", "\x82\xA2", 0, 'SJIS'));
--EXPECT--
615c627e63: 61c2a562e280be63 ignore=61c2a562e280be63 
82a0: e38182 ignore=e38182 
b1: efbdb1 ignore=efbdb1 
889f: e4ba9c ignore=e4ba9c 
eaa4: e78699 ignore=e78699 
805a: F ignore=5a iconv(): Detected an illegal character in input string
a05a: F ignore=5a iconv(): Detected an illegal character in input string
eb5a: F ignore=5a iconv(): Detected an illegal character in input string
81: F ignore=F iconv(): Detected an incomplete multibyte character in input string
813f5a: F ignore=3f5a iconv(): Detected an illegal character in input string
88405a: F ignore=5a iconv(): Detected an illegal character in input string
817f5a: F ignore=5a iconv(): Detected an illegal character in input string
84bf5a: F ignore=5a iconv(): Detected an illegal character in input string
eb81: F ignore=F iconv(): Detected an incomplete multibyte character in input string
61fc: F ignore=61 iconv(): Detected an illegal character in input string
"\\" => 5c translit=5c
"~" => 7e translit=7e
"\u00a5" => 5c translit=5c
"\u203e" => 7e translit=7e
"\uff3c" => 815f translit=815f
"\uff5e" => F translit=7e
"\u301c" => 8160 translit=8160
"\uff0d" => F translit=2d
"\uffe0" => 8191 translit=8191
"\u00af" => F translit=3f
"\uffe3" => 8150 translit=8150
"\u2225" => F translit=7c7c
"\uffe2" => 81ca translit=81ca
"\uff71" => b1 translit=b1
"\ud83d\ude00" => F translit=3a2d44
SHIFT_JIS: 82a0
Shift-JIS: 82a0
MS_KANJI: 82a0
CSSHIFTJIS: 82a0
table: fefe16ef18e5e69404fbeb2d4cd073cd
int(3)
string(6) "82a05c"
int(1)
