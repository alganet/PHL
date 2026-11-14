--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7 / PHP: iconv's EUC-JP is glibc's converter, JIS X 0212 included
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
/* glibc's EUC-JP: JIS X 0208 in high-bit pairs, JIS X 0201 katakana behind the
 * 0x8E single shift and JIS X 0212 behind 0x8F, the other C1 controls as
 * themselves. 0xFF is refused alone; any other high byte leads, a trail under
 * 0xA1 refuses it, and every refusal steps one byte. The yen sign and the
 * overline are written into 0x5C and 0x7E; the fullwidth tilde, the macron and
 * the numero sign into JIS X 0212. */
$hex = fn($r) => $r === false ? 'F' : bin2hex($r);
foreach (["a\\b~c", "\xA4\xA2", "\x8E\xB1", "\x8F\xB0\xA1", "\x8F\xA2\xB7", "\x85", "\xFFZ", "\xA1Z", "\xA1",
          "\x8F\xA2", "\xF4\xA7\xA1\xA1", "\x8F\xA2\xA1\xA1\xA1", "\x8E\xE0\xA1\xA1", "\x8F\x5A\xA1\xA1", "\xA0\xA1\xA1"] as $s) {
    $GLOBALS['m'] = '';
    set_error_handler(function ($n, $m) { $GLOBALS['m'] = $m; return true; });
    $r = iconv('EUC-JP', 'UTF-8', $s);
    $i = iconv('EUC-JP', 'UTF-8//IGNORE', $s);
    restore_error_handler();
    echo bin2hex($s), ": ", $hex($r), " ignore=", $hex($i), " ", $GLOBALS['m'], "\n";
}
foreach (["\\", "~", "\u{a5}", "\u{203e}", "\u{ff5e}", "\u{af}", "\u{2116}", "\u{4e02}", "\u{85}", "\u{8e}", "\u{ff0d}", "\u{ffe0}", "\u{2225}", "\u{fe4c}", "\u{2f01}", "\u{ff71}", "\u{1f600}"] as $u) {
    echo json_encode($u), " => ", $hex(@iconv('UTF-8', 'EUC-JP', $u)), " translit=", $hex(@iconv('UTF-8', 'EUC-JP//TRANSLIT', $u)), "\n";
}
foreach (['EUCJP', 'eucJP', 'UJIS', 'CSEUCPKDFMTJAPANESE'] as $n) echo "$n: ", $hex(iconv('UTF-8', $n, "あ")), "\n";
$o = '';
for ($l = 0x80; $l < 0x100; $l++) for ($t = 0x80; $t < 0x100; $t++) { $o .= $hex(@iconv('EUC-JP', 'UCS-4LE', chr($l) . chr($t))) . ','; }
for ($l = 0xA1; $l < 0xFF; $l++) for ($t = 0xA1; $t < 0xFF; $t++) { $o .= $hex(@iconv('EUC-JP', 'UCS-4LE', "\x8F" . chr($l) . chr($t))) . ','; }
for ($cp = 0x80; $cp < 0x10000; $cp++) { if ($cp < 0xD800 || $cp > 0xDFFF) $o .= $hex(@iconv('UCS-4LE', 'EUC-JP', pack('V', $cp))) . ','; }
echo "table: ", md5($o), "\n";
var_dump(iconv_strlen("a\xA4\xA2\x8F\xB0\xA1\x8E\xB1", 'EUC-JP'), bin2hex(iconv_substr("a\x8F\xB0\xA1b", 1, 1, 'EUC-JP')), iconv_strpos("\xA4\xA2\x8F\xB0\xA1", "\x8F\xB0\xA1", 0, 'EUC-JP'));
--EXPECT--
615c627e63: 615c627e63 ignore=615c627e63 
a4a2: e38182 ignore=e38182 
8eb1: efbdb1 ignore=efbdb1 
8fb0a1: e4b882 ignore=e4b882 
8fa2b7: efbd9e ignore=efbd9e 
85: c285 ignore=c285 
ff5a: F ignore=5a iconv(): Detected an illegal character in input string
a15a: F ignore=5a iconv(): Detected an illegal character in input string
a1: F ignore=F iconv(): Detected an incomplete multibyte character in input string
8fa2: F ignore=F iconv(): Detected an incomplete multibyte character in input string
f4a7a1a1: F ignore=F iconv(): Detected an incomplete multibyte character in input string
8fa2a1a1a1: F ignore=e29786e38080 iconv(): Detected an illegal character in input string
8ee0a1a1: F ignore=F iconv(): Detected an incomplete multibyte character in input string
8f5aa1a1: F ignore=5ae38080 iconv(): Detected an illegal character in input string
a0a1a1: F ignore=e38080 iconv(): Detected an illegal character in input string
"\\" => 5c translit=5c
"~" => 7e translit=7e
"\u00a5" => 5c translit=5c
"\u203e" => 7e translit=7e
"\uff5e" => 8fa2b7 translit=8fa2b7
"\u00af" => 8fa2b4 translit=8fa2b4
"\u2116" => 8fa2f1 translit=8fa2f1
"\u4e02" => 8fb0a1 translit=8fb0a1
"\u0085" => 85 translit=85
"\u008e" => F translit=3f
"\uff0d" => F translit=2d
"\uffe0" => F translit=a1f1
"\u2225" => F translit=7c7c
"\ufe4c" => F translit=7e
"\u2f01" => F translit=8fb0a9
"\uff71" => 8eb1 translit=8eb1
"\ud83d\ude00" => F translit=3a2d44
EUCJP: a4a2
eucJP: a4a2
UJIS: a4a2
CSEUCPKDFMTJAPANESE: a4a2
table: 8953b5255969e3f9db8067aea11e7510
int(4)
string(6) "8fb0a1"
int(1)
