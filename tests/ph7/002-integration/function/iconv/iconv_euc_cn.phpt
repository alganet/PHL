--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7 / PHP: iconv's EUC-CN (GB2312) is glibc's converter, byte for byte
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
/* glibc's EUC-CN (GB2312): GB 2312 in high-bit pairs and nothing else above
 * ASCII. 0x80..0xA0 and 0xFF are refused alone; a lead refuses itself alone
 * before a trail under 0xA1, and the pair whole when it names nothing. */
$hex = fn($r) => $r === false ? 'F' : bin2hex($r);
foreach (["\xD6\xD0\xCE\xC4", "\xA1\xA1", "\xA2\xA1\xA1\xA1", "\xF8\xA1\xA1\xA1", "\xA1\x41\xA1\xA1", "\xA1\xFF\xA1\xA1",
          "\xA1Z", "\xFF\xA1\xA1", "\xA0\xA1\xA1", "\x85", "a\xA1", "a\xFF"] as $s) {
    $GLOBALS['m'] = '';
    set_error_handler(function ($n, $m) { $GLOBALS['m'] = $m; return true; });
    $r = iconv('EUC-CN', 'UTF-8', $s);
    $i = iconv('EUC-CN', 'UTF-8//IGNORE', $s);
    restore_error_handler();
    echo bin2hex($s), ": ", $hex($r), " ignore=", $hex($i), " ", $GLOBALS['m'], "\n";
}
foreach (["中", "\u{85}", "\u{222c}", "\u{2ef3}", "\u{fe17}", "\u{1f600}", "\u{ac00}"] as $u) {
    echo json_encode($u), " => ", $hex(@iconv('UTF-8', 'EUC-CN', $u)), " translit=", $hex(@iconv('UTF-8', 'EUC-CN//TRANSLIT', $u)), "\n";
}
foreach (['GB2312', 'gb2312', 'EUCCN', 'CSGB2312', 'CN-GB'] as $n) echo "$n: ", $hex(iconv('UTF-8', $n, "中")), "\n";
$o = '';
for ($l = 0x80; $l < 0x100; $l++) for ($t = 0x80; $t < 0x100; $t++) { $o .= $hex(@iconv('EUC-CN', 'UCS-4LE', chr($l) . chr($t))) . ','; }
for ($cp = 0x80; $cp < 0x10000; $cp++) { if ($cp < 0xD800 || $cp > 0xDFFF) $o .= $hex(@iconv('UCS-4LE', 'EUC-CN', pack('V', $cp))) . ','; }
echo "table: ", md5($o), "\n";
var_dump(iconv_strlen("a\xD6\xD0b", 'EUC-CN'), bin2hex(iconv_substr("a\xD6\xD0b", 1, 1, 'GB2312')), iconv_strpos("\xD6\xD0\xCE\xC4", "\xCE\xC4", 0, 'EUC-CN'));
--EXPECT--
d6d0cec4: e4b8ade69687 ignore=e4b8ade69687 
a1a1: e38080 ignore=e38080 
a2a1a1a1: F ignore=e38080 iconv(): Detected an illegal character in input string
f8a1a1a1: F ignore=e38080 iconv(): Detected an illegal character in input string
a141a1a1: F ignore=41e38080 iconv(): Detected an illegal character in input string
a1ffa1a1: F ignore=e38080 iconv(): Detected an illegal character in input string
a15a: F ignore=5a iconv(): Detected an illegal character in input string
ffa1a1: F ignore=e38080 iconv(): Detected an illegal character in input string
a0a1a1: F ignore=e38080 iconv(): Detected an illegal character in input string
85: F ignore= iconv(): Detected an illegal character in input string
61a1: F ignore=F iconv(): Detected an incomplete multibyte character in input string
61ff: F ignore=61 iconv(): Detected an illegal character in input string
"\u4e2d" => d6d0 translit=d6d0
"\u0085" => F translit=3f
"\u222c" => F translit=a1d2a1d2
"\u2ef3" => F translit=b9ea
"\ufe17" => F translit=a1bc
"\ud83d\ude00" => F translit=3a2d44
"\uac00" => F translit=3f
GB2312: d6d0
gb2312: d6d0
EUCCN: d6d0
CSGB2312: d6d0
CN-GB: d6d0
table: da21aaea69c914b124a23febc9f4a422
int(3)
string(4) "d6d0"
int(1)
