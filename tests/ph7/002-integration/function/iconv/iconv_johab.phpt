--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7 / PHP: iconv's JOHAB is glibc's converter, byte for byte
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
/* glibc's JOHAB: Hangul from three 5-bit jamo fields (a syllable, a lone
 * initial, vowel or final), KS X 1001's symbols and hanja two rows a lead,
 * and 0x5C the won sign -- so the backslash has no byte, and transliterates
 * to `?`. A field combination that is none of those refuses its lead alone. */
$hex = fn($r) => $r === false ? 'F' : bin2hex($r);
foreach (["가", "힣", "ㄱ", "ㄳ", "ㅏ", "ㆎ", "\u{3164}", "一", "\u{3000}", "€", "\u{327e}", "\\", "\u{20a9}", "\u{2216}", "\u{85}", "a"] as $u) {
    echo json_encode($u), " => ", $hex(@iconv('UTF-8', 'JOHAB', $u)), " translit=", $hex(@iconv('UTF-8', 'JOHAB//TRANSLIT', $u)), "\n";
}
foreach (["\x88\x61", "\x84\x44", "\x84\x41", "\x84\x5AZ", "\x85\x5AZ", "\x5C", "\xD9\x31", "\xDA\xA1Z", "\xD8\x31Z", "\xDF\x31Z", "\xF9\xFE", "\x88", "\x80Z"] as $s) {
    $GLOBALS['m'] = '';
    set_error_handler(function ($n, $m) { $GLOBALS['m'] = $m; return true; });
    $r = iconv('JOHAB', 'UTF-8', $s);
    $i = iconv('JOHAB', 'UTF-8//IGNORE', $s);
    restore_error_handler();
    echo bin2hex($s), ": ", $hex($r), " ignore=", $hex($i), " ", $GLOBALS['m'], "\n";
}
foreach (['CP1361', 'MSCP1361'] as $n) echo "$n: ", $hex(iconv('UTF-8', $n, "가")), "\n";
$o = '';
for ($l = 0x80; $l < 0x100; $l++) for ($t = 0; $t < 0x100; $t++) { $o .= $hex(@iconv('JOHAB', 'UCS-4LE', chr($l) . chr($t))) . ','; }
for ($cp = 0x80; $cp < 0x10000; $cp++) { if ($cp < 0xD800 || $cp > 0xDFFF) $o .= $hex(@iconv('UCS-4LE', 'JOHAB', pack('V', $cp))) . ','; }
echo "table: ", md5($o), "\n";
var_dump(iconv_strlen("a\x88\x61b", 'JOHAB'), bin2hex(iconv_substr("a\x88\x61b", 1, 1, 'JOHAB')));
--EXPECT--
"\uac00" => 8861 translit=8861
"\ud7a3" => d3bd translit=d3bd
"\u3131" => 8841 translit=8841
"\u3133" => 8444 translit=8444
"\u314f" => 8461 translit=8461
"\u318e" => dafe translit=dafe
"\u3164" => dad4 translit=dad4
"\u4e00" => f179 translit=f179
"\u3000" => d931 translit=d931
"\u20ac" => d9e6 translit=d9e6
"\u327e" => d9e8 translit=d9e8
"\\" => F translit=3f
"\u20a9" => 5c translit=5c
"\u2216" => F translit=3f
"\u0085" => F translit=3f
"a" => 61 translit=61
8861: eab080 ignore=eab080 
8444: e384b3 ignore=e384b3 
8441: F ignore=41 iconv(): Detected an illegal character in input string
845a5a: F ignore=5a iconv(): Detected an illegal character in input string
855a5a: F ignore=5a5a iconv(): Detected an illegal character in input string
5c: e282a9 ignore=e282a9 
d931: e38080 ignore=e38080 
daa15a: F ignore=eba9ac iconv(): Detected an illegal character in input string
d8315a: F ignore=315a iconv(): Detected an illegal character in input string
df315a: F ignore=315a iconv(): Detected an illegal character in input string
f9fe: e8a9b0 ignore=e8a9b0 
88: F ignore=F iconv(): Detected an incomplete multibyte character in input string
805a: F ignore=5a iconv(): Detected an illegal character in input string
CP1361: 8861
MSCP1361: 8861
table: 10084b4405e54337aa5de636cefefa2d
int(3)
string(4) "8861"
