--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7 / PHP: iconv's GBK (CP936) is glibc's converter, byte for byte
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
/* glibc's GBK, which its CP936 answers cell for cell: a lead 0x81..0xFE with a
 * trail 0x40..0xFE but 0x7F, the euro in 0x80, 0xFF refused alone; a trail under
 * 0x40 -- or, after 0xFE, over 0xA0 -- refuses the lead alone, an unassigned
 * pair refuses itself. */
$hex = fn($r) => $r === false ? 'F' : bin2hex($r);
foreach (["\xD6\xD0\xCE\xC4", "\x80", "\x81\x40", "\x81\x3F", "\x81\x7F", "\xA2\xE3", "\xFE\xA1", "\xFE\xA1A", "\xFE\x4F", "\xFFZ", "a\x81"] as $s) {
    $GLOBALS['m'] = '';
    set_error_handler(function ($n, $m) { $GLOBALS['m'] = $m; return true; });
    $r = iconv('GBK', 'UTF-8', $s);
    $i = iconv('GBK', 'UTF-8//IGNORE', $s);
    restore_error_handler();
    echo bin2hex($s), ": ", $hex($r), " ignore=", $hex($i), " ", $GLOBALS['m'], "\n";
}
foreach (["中", "€", "\u{e000}", "\u{1d45}", "\u{fa98}", "\u{1f600}"] as $u) {
    echo json_encode($u), " => ", $hex(@iconv('UTF-8', 'GBK', $u)), " translit=", $hex(@iconv('UTF-8', 'GBK//TRANSLIT', $u)), "\n";
}
foreach (['CP936', 'MS936', 'WINDOWS-936', 'GB13000', 'gbk'] as $n) echo "$n: ", $hex(iconv('UTF-8', $n, "中€")), "\n";
$o = '';
for ($l = 0x80; $l < 0x100; $l++) for ($t = 0x30; $t < 0x100; $t++) { $o .= $hex(@iconv('GBK', 'UCS-4LE', chr($l) . chr($t))) . ','; }
for ($cp = 0x80; $cp < 0x10000; $cp++) { if ($cp < 0xD800 || $cp > 0xDFFF) $o .= $hex(@iconv('UCS-4LE', 'GBK', pack('V', $cp))) . ','; }
echo "table: ", md5($o), "\n";
var_dump(iconv_strlen("a\xD6\xD0\x80b", 'GBK'), bin2hex(iconv_substr("a\xD6\xD0b", 1, 1, 'CP936')));
--EXPECT--
d6d0cec4: e4b8ade69687 ignore=e4b8ade69687 
80: e282ac ignore=e282ac 
8140: e4b882 ignore=e4b882 
813f: F ignore=3f iconv(): Detected an illegal character in input string
817f: F ignore= iconv(): Detected an illegal character in input string
a2e3: F ignore= iconv(): Detected an illegal character in input string
fea1: F ignore=F iconv(): Detected an incomplete multibyte character in input string
fea141: F ignore= iconv(): Detected an illegal character in input string
fe4f: efa8a9 ignore=efa8a9 
ff5a: F ignore=5a iconv(): Detected an illegal character in input string
6181: F ignore=F iconv(): Detected an incomplete multibyte character in input string
"\u4e2d" => d6d0 translit=d6d0
"\u20ac" => 80 translit=80
"\ue000" => F translit=3f
"\u1d45" => F translit=a8bb
"\ufa98" => F translit=9cf4
"\ud83d\ude00" => F translit=3a2d44
CP936: d6d080
MS936: d6d080
WINDOWS-936: d6d080
GB13000: d6d080
gbk: d6d080
table: 72c70293e8ca74e1fb26a4ee5cc52b6c
int(4)
string(4) "d6d0"
