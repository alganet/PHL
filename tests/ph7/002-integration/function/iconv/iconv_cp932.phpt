--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7 / PHP: iconv's CP932 is glibc's converter, byte for byte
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
/* glibc's CP932 (Windows-31J): Shift_JIS with ASCII's backslash and tilde,
 * NEC's row 13 in 0x87, NEC's copy of the IBM extensions in 0xED/0xEE and
 * IBM's own in 0xFA..0xFC, the private-use area in 0xF0..0xF9, and six JIS
 * X 0208 cells read as fullwidth forms. 0x80, 0xA0 and 0xFD..0xFF are refused
 * alone; a bad trail or a pair between the blocks refuses its lead alone, an
 * unassigned cell inside a block refuses itself. */
$hex = fn($r) => $r === false ? 'F' : bin2hex($r);
foreach (["\x5C\x7E\xB1", "\x81\x60\x81\x61\x81\x7C", "\x87\x40", "\xED\x40", "\xFA\x40", "\xF0\x40\xF9\xFC",
          "\x80Z", "\xA0Z", "\xFDZ", "\x81\x3FZ", "\x85\x40Z", "\x87\x9D\x40", "\x88\x40Z", "\x81\xAD", "\xFC\x4CZ",
          "\xEE\xEDZ", "a\x87"] as $s) {
    $GLOBALS['m'] = '';
    set_error_handler(function ($n, $m) { $GLOBALS['m'] = $m; return true; });
    $r = iconv('CP932', 'UTF-8', $s);
    $i = iconv('CP932', 'UTF-8//IGNORE', $s);
    restore_error_handler();
    echo bin2hex($s), ": ", $hex($r), " ignore=", $hex($i), " ", $GLOBALS['m'], "\n";
}
/* a character two cells carry goes into JIS X 0208's, then row 13's, then
 * IBM's; a few characters CP932 never reads back are written anyway */
foreach (["\\", "¥", "‾", "〜", "～", "—", "¬", "￢", "∵", "Ⅰ", "ⅰ", "纊", "\u{e000}", "\u{e757}", "\u{e758}", "é"] as $u) {
    echo json_encode($u), " => ", $hex(@iconv('UTF-8', 'CP932', $u)), " translit=", $hex(@iconv('UTF-8', 'CP932//TRANSLIT', $u)), "\n";
}
foreach (['WINDOWS-31J', 'MS932', 'SJIS-WIN', 'SJIS-OPEN', 'CSWINDOWS31J'] as $n) echo "$n: ", $hex(iconv('UTF-8', $n, "①\\")), "\n";
$o = '';
for ($l = 0x80; $l < 0x100; $l++) for ($t = 0x30; $t < 0x100; $t++) { $o .= $hex(@iconv('CP932', 'UCS-4LE', chr($l) . chr($t))) . ','; }
for ($cp = 0x80; $cp < 0x10000; $cp++) { if ($cp < 0xD800 || $cp > 0xDFFF) $o .= $hex(@iconv('UCS-4LE', 'CP932', pack('V', $cp))) . ','; }
echo "table: ", md5($o), "\n";
var_dump(iconv_strlen("a\x87\x40\xB1b", 'CP932'), bin2hex(iconv_substr("a\xFA\x40b", 1, 1, 'CP932')), iconv_strpos("\xED\x40\x5C", "\\", 0, 'CP932'));
--EXPECT--
5c7eb1: 5c7eefbdb1 ignore=5c7eefbdb1 
81608161817c: efbd9ee288a5efbc8d ignore=efbd9ee288a5efbc8d 
8740: e291a0 ignore=e291a0 
ed40: e7ba8a ignore=e7ba8a 
fa40: e285b0 ignore=e285b0 
f040f9fc: ee8080ee9d97 ignore=ee8080ee9d97 
805a: F ignore=5a iconv(): Detected an illegal character in input string
a05a: F ignore=5a iconv(): Detected an illegal character in input string
fd5a: F ignore=5a iconv(): Detected an illegal character in input string
813f5a: F ignore=3f5a iconv(): Detected an illegal character in input string
85405a: F ignore=405a iconv(): Detected an illegal character in input string
879d40: F ignore=e6889e iconv(): Detected an illegal character in input string
88405a: F ignore=405a iconv(): Detected an illegal character in input string
81ad: F ignore= iconv(): Detected an illegal character in input string
fc4c5a: F ignore=4c5a iconv(): Detected an illegal character in input string
eeed5a: F ignore=5a iconv(): Detected an illegal character in input string
6187: F ignore=F iconv(): Detected an incomplete multibyte character in input string
"\\" => 5c translit=5c
"\u00a5" => 5c translit=5c
"\u203e" => 7e translit=7e
"\u301c" => 8160 translit=8160
"\uff5e" => 8160 translit=8160
"\u2014" => 815c translit=815c
"\u00ac" => 81ca translit=81ca
"\uffe2" => 81ca translit=81ca
"\u2235" => 81e6 translit=81e6
"\u2160" => 8754 translit=8754
"\u2170" => fa40 translit=fa40
"\u7e8a" => fa5c translit=fa5c
"\ue000" => f040 translit=f040
"\ue757" => f9fc translit=f9fc
"\ue758" => F translit=3f
"\u00e9" => F translit=65
WINDOWS-31J: 87405c
MS932: 87405c
SJIS-WIN: 87405c
SJIS-OPEN: 87405c
CSWINDOWS31J: 87405c
table: 10cbabdec44a846c4ea56c426e4b52f5
int(4)
string(4) "fa40"
int(1)
