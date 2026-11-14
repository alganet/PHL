--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
EUC-JP's third code set, JIS X 0212, decodes and encodes as php's does
--FILE--
<?php
/* EUC-JP's third code set, JIS X 0212, behind the 0x8F single shift: php's
 * table, which glibc's iconv shares but for cell 2237 (the ASCII tilde here,
 * the fullwidth one there). The shift takes the two bytes after it whatever
 * they are, so a refused sequence is one character either way. */
mb_substitute_character(0x3F);
$s = "\x8f\xa2\xaf" . "AB";
var_dump(mb_strlen($s, 'EUC-JP'), mb_check_encoding($s, 'EUC-JP'));
echo bin2hex(mb_convert_encoding($s, 'UTF-8', 'EUC-JP')), "\n";
echo bin2hex(mb_scrub($s, 'EUC-JP')), "\n";
foreach (["\x8F\xB0\xA1", "\x8F\xA2\xB7", "\x8F\xA2\xA1", "\x8F\xA1", "\x8F", "a\x8F\xB0\xA1b", "\x8F\xB0\x41", "\x8F\x41\xA1"] as $s) {
    echo bin2hex($s), ": conv=", bin2hex(mb_convert_encoding($s, 'UTF-8', 'EUC-JP')), " len=", mb_strlen($s, 'EUC-JP'),
        " check=", var_export(mb_check_encoding($s, 'EUC-JP'), true), " sub=", bin2hex(mb_substr($s, 0, 1, 'EUC-JP')),
        " scrub=", bin2hex(mb_scrub($s, 'EUC-JP')), "\n";
}
foreach (["\u{4e02}", "\u{af}", "\u{2116}", "\u{ff5e}", "\u{7e}"] as $u) {
    echo json_encode($u), " => ", bin2hex(mb_convert_encoding($u, 'EUC-JP', 'UTF-8')), "\n";
}
$o = '';
for ($x = 0; $x < 256; $x++) for ($y = 0; $y < 256; $y++) {
    $s = "\x8F" . chr($x) . chr($y);
    $o .= bin2hex(mb_convert_encoding($s, 'UTF-8', 'EUC-JP')) . mb_strlen($s, 'EUC-JP') . (mb_check_encoding($s, 'EUC-JP') ? 'T' : 'F') . ',';
}
echo "every 8F sequence: ", md5($o), "\n";
$o = '';
for ($cp = 0x80; $cp < 0x10000; $cp++) { if ($cp < 0xD800 || $cp > 0xDFFF) $o .= bin2hex(mb_convert_encoding(mb_chr($cp, 'UTF-8'), 'EUC-JP', 'UTF-8')) . ','; }
echo "every BMP code point: ", md5($o), "\n";
--EXPECT--
int(3)
bool(true)
cb984142
8fa2af4142
8fb0a1: conv=e4b882 len=1 check=true sub=8fb0a1 scrub=8fb0a1
8fa2b7: conv=7e len=1 check=true sub=7e scrub=7e
8fa2a1: conv=3f len=1 check=false sub=3f scrub=3f
8fa1: conv=3f len=1 check=false sub=3f scrub=3f
8f: conv=3f len=1 check=false sub=3f scrub=3f
618fb0a162: conv=61e4b88262 len=3 check=true sub=61 scrub=618fb0a162
8fb041: conv=3f len=1 check=false sub=3f scrub=3f
8f41a1: conv=3f len=1 check=false sub=3f scrub=3f
"\u4e02" => 8fb0a1
"\u00af" => 8fa2b4
"\u2116" => 8fa2f1
"\uff5e" => a1c1
"~" => 7e
every 8F sequence: b2a0950550569a6470aff9e1865222e6
every BMP code point: ac921fb31f2e3bc8c2d0c486a1d5136a
