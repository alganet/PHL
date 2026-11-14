--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mbstring's EUC-TW decodes, encodes, measures and names as php's does
--FILE--
<?php
/* mbstring's EUC-TW is the older CNS 11643: plane 1 as a bare pair, planes 1,
 * 2 and 14 behind 0x8E 0xA1 / 0xA2 / 0xAE. An error ends what it read, and
 * it measures by EUC-CN's lead table -- 0x8E is a character of its own there. */
$e = 'EUC-TW';
echo json_encode(mb_encoding_aliases($e)), " ", mb_preferred_mime_name($e), "\n";
foreach (["\xC4\xA1", "\xA4\xA1", "\x8E\xA1\xC4\xA1", "\x8E\xA2\xA1\xA1", "\x8E\xAE\xA1\xA1", "\x8E\xA2\xF3\xA1", "\x8E\xA3\xA1\xA1", "\xC3\xA1", "\x8E", "\x8E\xA2", "\x8E\xA2\xA1", "\x80", "\xA4", "A\x8E\xA2\xA1\xA1"] as $s) {
  echo bin2hex($s), ": conv=", bin2hex(mb_convert_encoding($s . 'Z', 'UTF-8', $e)), " len=", mb_strlen($s, $e), " check=", var_export(mb_check_encoding($s, $e), true), " split=", implode('.', array_map('bin2hex', mb_str_split($s, 1, $e))), "\n";
}
foreach (["中", "一", "\u{4e42}", "\u{20000}", "é"] as $u) echo json_encode($u), " => ", bin2hex(mb_convert_encoding($u, $e, 'UTF-8')), "\n";
$o = ''; for ($a = 0x80; $a < 0x100; $a++) for ($t = 0; $t < 0x100; $t++) { $s = chr($a) . chr($t); $o .= bin2hex(mb_convert_encoding($s . 'A', 'UTF-8', $e)) . mb_strlen($s, $e) . (mb_check_encoding($s, $e) ? 'T' : 'F') . ','; } echo "pairs: ", md5($o), "\n";
foreach ([0xA1, 0xA2, 0xAE] as $p) { $o = ''; for ($a = 0xA1; $a < 0xFF; $a++) for ($t = 0xA1; $t < 0xFF; $t++) { $o .= bin2hex(mb_convert_encoding("\x8E" . chr($p) . chr($a) . chr($t), 'UTF-8', $e)) . ','; } echo "plane ", $p - 0xA0, ": ", md5($o), "\n"; }
$o = ''; for ($cp = 0x80; $cp < 0x10000; $cp++) { if ($cp < 0xD800 || $cp > 0xDFFF) $o .= bin2hex(mb_convert_encoding(mb_chr($cp), $e, 'UTF-8')) . ','; } echo "bmp: ", md5($o), "\n";
mt_srand(13); $pool = ["\xA4\xA1", "\xC4\xA1", "\x8E\xA2\xA1\xA1", "\x8E\xAE\xA1\xA1", "\x8E", "\x8E\xA3", "\xC3\xA1", "A", "\x80", "\xA4", "\x8E\xA2\xA1"]; $o = '';
for ($k = 0; $k < 3000; $k++) { $s = ''; $n = mt_rand(0, 6); for ($i = 0; $i < $n; $i++) $s .= $pool[mt_rand(0, count($pool) - 1)];
  $o .= bin2hex($s) . ':' . bin2hex(mb_convert_encoding($s, 'UTF-8', $e)) . '/' . mb_strlen($s, $e) . '/' . bin2hex(mb_substr($s, 1, 2, $e)) . '/' . bin2hex(mb_scrub($s, $e)) . '/' . var_export(mb_strpos($s . "\xA4\xA1", "\xA4\xA1", 0, $e), true) . '/' . mb_strwidth($s, $e) . '/' . bin2hex(mb_strcut($s, 1, 3, $e)) . '/' . implode(',', array_map('bin2hex', mb_str_split($s, 2, $e))) . "\n"; }
echo "fuzz: ", md5($o), "\n";
echo mb_encode_mimeheader("中文", $e, "B"), "\n";
var_dump(mb_detect_encoding("\xC4\xA1\xA4\xA1", ['UTF-8', $e], true));
$l = mb_list_encodings(); $k = array_search($e, $l); echo implode(", ", array_slice($l, $k - 1, 3)), "\n";
--EXPECT--
["EUC_TW","eucTW","x-euc-tw"] EUC-TW
c4a1: conv=e4b8805a len=1 check=true split=c4a1
a4a1: conv=efbc905a len=1 check=true split=a4a1
8ea1c4a1: conv=e4b8805a len=1 check=true split=8e.a1c4.a1
8ea2a1a1: conv=e4b9825a len=1 check=true split=8e.a2a1.a1
8eaea1a1: conv=e4b8a85a len=1 check=true split=8e.aea1.a1
8ea2f3a1: conv=3f3f len=2 check=false split=8e.a2f3.a1
8ea3a1a1: conv=3fe380805a len=2 check=false split=8e.a3a1.a1
c3a1: conv=3f3f len=2 check=false split=c3a1
8e: conv=3f len=1 check=false split=8e
8ea2: conv=3f len=1 check=false split=8e.a2
8ea2a1: conv=3f len=1 check=false split=8e.a2a1
80: conv=3f5a len=1 check=false split=80
a4: conv=3f len=1 check=false split=a4
418ea2a1a1: conv=41e4b9825a len=2 check=true split=41.8e.a2a1.a1
"\u4e2d" => c4e3
"\u4e00" => c4a1
"\u4e42" => 8ea2a1a1
"\ud840\udc00" => 3f
"\u00e9" => 3f
pairs: f1c4ae200bb5c6283102f586c6b086e5
plane 1: 14362c0b25070879308f60ad1f4333be
plane 2: 58dd11924d3ecb6c09ad50de2e16094c
plane 14: 00d019846f1c50d90ec607a5f4c573f5
bmp: d7e8d97b8da3afce7ff8b6a854ff29bd
fuzz: d6766c97c0d66562b1a115cbebc639c4
=?EUC-TW?B?xOPFxg==?=
string(6) "EUC-TW"
HZ, EUC-TW, BIG-5
