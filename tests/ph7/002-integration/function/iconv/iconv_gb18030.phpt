--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7 / PHP: iconv's GB18030 is glibc's converter, byte for byte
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
/* glibc's GB18030: GBK's pairs, every hole given a private-use or (by the 2005
 * standard) a real character, and four bytes -- lead, digit, 0x81..0xFE, digit
 * -- for every other code point, the BMP in runs from 81308130 and the planes
 * past it linearly from 90308130. 0x80 and 0xFF are refused alone; a bad third
 * byte refuses three, a bad fourth or a sequence naming nothing refuses four,
 * and a pair with an unusable trail refuses itself. */
$hex = fn($r) => $r === false ? 'F' : bin2hex($r);
foreach (["\xD6\xD0\xCE\xC4", "\x80", "\xA6\xD9", "\xFE\x50", "\x81\x30\x81\x30", "\x84\x31\xA4\x39",
          "\x90\x30\x81\x30", "\xE3\x32\x9A\x35", "\xE3\x32\x9A\x36", "\x85\x30\x81\x30", "\x84\x31\xA5\x30",
          "\x81\x30\xFF\x30Z", "\x81\x30\x81\x40Z", "\x81\x3A\x81\x30", "\x81\x7FZ", "\xFFZ", "a\x81\x30\x81"] as $s) {
    $GLOBALS['m'] = '';
    set_error_handler(function ($n, $m) { $GLOBALS['m'] = $m; return true; });
    $r = iconv('GB18030', 'UTF-8', $s);
    $i = iconv('GB18030', 'UTF-8//IGNORE', $s);
    restore_error_handler();
    echo bin2hex($s), ": ", $hex($r), " ignore=", $hex($i), " ", $GLOBALS['m'], "\n";
}
foreach (["中", "€", "\u{80}", "\u{e5e5}", "\u{fe10}", "\u{ffff}", "\u{10000}", "\u{1f600}", "\u{10ffff}"] as $u) {
    echo json_encode($u), " => ", $hex(iconv('UTF-8', 'GB18030', $u)), "\n";
}
$o = '';
for ($l = 0x80; $l < 0x100; $l++) for ($t = 0x30; $t < 0x100; $t++) { $o .= $hex(@iconv('GB18030', 'UCS-4LE', chr($l) . chr($t))) . ','; }
for ($i = 0; $i < 39500; $i++) {
    $o .= $hex(@iconv('GB18030', 'UCS-4LE', chr(0x81 + intdiv($i, 12600)) . chr(0x30 + intdiv($i % 12600, 1260)) . chr(0x81 + intdiv($i % 1260, 10)) . chr(0x30 + $i % 10))) . ',';
}
for ($cp = 0x80; $cp < 0x10000; $cp++) { if ($cp < 0xD800 || $cp > 0xDFFF) $o .= $hex(@iconv('UCS-4LE', 'GB18030', pack('V', $cp))) . ','; }
echo "table: ", md5($o), "\n";
var_dump(iconv_strlen("a\xD6\xD0\x81\x30\x81\x30b", 'GB18030'), bin2hex(iconv_substr("a\x90\x30\x81\x30b", 1, 1, 'GB18030')),
         iconv_strpos("\x81\x30\x81\x30\xA1\xA1", "\xA1\xA1", 0, 'GB18030'));
--EXPECT--
d6d0cec4: e4b8ade69687 ignore=e4b8ade69687 
80: F ignore= iconv(): Detected an illegal character in input string
a6d9: efb890 ignore=efb890 
fe50: e2ba81 ignore=e2ba81 
81308130: c280 ignore=c280 
8431a439: efbfbf ignore=efbfbf 
90308130: f0908080 ignore=f0908080 
e3329a35: f48fbfbf ignore=f48fbfbf 
e3329a36: F ignore= iconv(): Detected an illegal character in input string
85308130: F ignore= iconv(): Detected an illegal character in input string
8431a530: F ignore= iconv(): Detected an illegal character in input string
8130ff305a: F ignore=305a iconv(): Detected an illegal character in input string
813081405a: F ignore=5a iconv(): Detected an illegal character in input string
813a8130: F ignore=F iconv(): Detected an incomplete multibyte character in input string
817f5a: F ignore=5a iconv(): Detected an illegal character in input string
ff5a: F ignore=5a iconv(): Detected an illegal character in input string
61813081: F ignore=F iconv(): Detected an incomplete multibyte character in input string
"\u4e2d" => d6d0
"\u20ac" => a2e3
"\u0080" => 81308130
"\ue5e5" => a3a0
"\ufe10" => a6d9
"\uffff" => 8431a439
"\ud800\udc00" => 90308130
"\ud83d\ude00" => 9439fc36
"\udbff\udfff" => e3329a35
table: 608dc835bdd705a14ee883b9f75177bc
int(4)
string(8) "90308130"
int(1)
