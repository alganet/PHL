--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mbstring's CP936 decodes, encodes, measures and names as php's does
--FILE--
<?php
/* mbstring's CP936: glibc's GBK table, 0x80 the euro and 0xFF U+F8F5, every cell
 * GBK leaves unassigned a private-use code point (the user-defined areas by
 * arithmetic, 255 more in cell order), and the compatibility ideographs written
 * into their unified twins' cells. A lead takes the byte after it, whatever it is. */
echo json_encode(mb_encoding_aliases('CP936')), " ", mb_preferred_mime_name('CP936'), "\n";
$l = mb_list_encodings(); $k = array_search("CP936", $l); echo implode(", ", array_slice($l, $k-2, 3)), "\n";
foreach (["\xD6\xD0", "\x80", "\x81", "\x81\x40", "\x81\x3F", "\x81\x7F", "\x81\xFF", "\xA2\xE3", "\xAA\xA1", "\xA1\x40", "\xFE\xA1", "\xFE\xFE", "\xF8\xA1", "\xFF", "a\x81", "\xA1\xA1\xA1", "\xA6\xD9"] as $s) {
  echo bin2hex($s), ": conv=", bin2hex(mb_convert_encoding($s, 'UTF-8', 'CP936')), " len=", mb_strlen($s, 'CP936'), " check=", var_export(mb_check_encoding($s, 'CP936'), true), " split=", implode('.', array_map('bin2hex', mb_str_split($s, 1, 'CP936'))), "\n";
}
foreach (["中", "€", "\u{e000}", "\u{e4c5}", "\u{e5e5}", "\u{f8ff}", "\u{80}", "\u{1f600}", "\u{ac00}", "\u{ff5e}", "\u{2014}"] as $u) echo json_encode($u), " => ", bin2hex(mb_convert_encoding($u, 'CP936', 'UTF-8')), "\n";
$o = ''; for ($a = 0x80; $a < 0x100; $a++) for ($t = 0; $t < 0x100; $t++) { $s = chr($a) . chr($t); $o .= bin2hex(mb_convert_encoding($s, 'UTF-8', 'CP936')) . mb_strlen($s, 'CP936') . (mb_check_encoding($s, 'CP936') ? 'T' : 'F') . ','; } echo "pairs: ", md5($o), "\n";
$o = ''; for ($cp = 0x80; $cp < 0x10000; $cp++) { if ($cp < 0xD800 || $cp > 0xDFFF) $o .= bin2hex(mb_convert_encoding(mb_chr($cp), 'CP936', 'UTF-8')) . ','; } echo "bmp: ", md5($o), "\n";
mt_srand(3); $pool = ["\xD6","\xD0","\x81","\x40","\x80","\xFF","\xA1","\xA2","\xFE","\x7F","Z","\xAA","\xF8"]; $o = '';
for ($k = 0; $k < 3000; $k++) { $s = ''; $n = mt_rand(0, 9); for ($i = 0; $i < $n; $i++) $s .= $pool[mt_rand(0, count($pool) - 1)];
  $o .= bin2hex($s) . ':' . bin2hex(mb_convert_encoding($s, 'UTF-8', 'CP936')) . '/' . mb_strlen($s, 'CP936') . '/' . bin2hex(mb_substr($s, 1, 2, 'CP936')) . '/' . bin2hex(mb_scrub($s, 'CP936')) . '/' . var_export(mb_strpos($s . "\xD6\xD0", "\xD6\xD0", 0, 'CP936'), true) . '/' . mb_strwidth($s, 'CP936') . '/' . bin2hex(mb_strcut($s, 1, 3, 'CP936')) . '/' . bin2hex(mb_strtoupper($s, 'CP936')) . "\n"; }
echo "fuzz: ", md5($o), "\n";
echo mb_encode_mimeheader("中文", "CP936", "B"), "\n";
var_dump(mb_detect_encoding("\xD6\xD0\xCE\xC4", ['UTF-8', 'CP936'], true), mb_detect_encoding("\xD6\xD0\xCE\xC4", ['UTF-8', 'EUC-CN', 'CP936'], true));
--EXPECT--
["CP-936","GBK"] CP936
ISO-8859-16, EUC-CN, CP936
d6d0: conv=e4b8ad len=1 check=true split=d6d0
80: conv=e282ac len=1 check=true split=80
81: conv=3f len=1 check=false split=81
8140: conv=e4b882 len=1 check=true split=8140
813f: conv=3f len=1 check=false split=813f
817f: conv=3f len=1 check=false split=817f
81ff: conv=3f len=1 check=false split=81ff
a2e3: conv=ee9dac len=1 check=true split=a2e3
aaa1: conv=ee8080 len=1 check=true split=aaa1
a140: conv=ee9386 len=1 check=true split=a140
fea1: conv=ee91a8 len=1 check=true split=fea1
fefe: conv=ee9385 len=1 check=true split=fefe
f8a1: conv=ee88b4 len=1 check=true split=f8a1
ff: conv=efa3b5 len=1 check=true split=ff
6181: conv=613f len=2 check=false split=61.81
a1a1a1: conv=e380803f len=2 check=false split=a1a1.a1
a6d9: conv=ee9e8d len=1 check=true split=a6d9
"\u4e2d" => d6d0
"\u20ac" => 80
"\ue000" => aaa1
"\ue4c5" => fefe
"\ue5e5" => a3a0
"\uf8ff" => 3f
"\u0080" => 3f
"\ud83d\ude00" => 3f
"\uac00" => 3f
"\uff5e" => a1ab
"\u2014" => a1aa
pairs: fac2e555e80b2dae5001a44e8a891c5b
bmp: 4c4f44a90577dc6bda60c3f0bfe74425
fuzz: 96fb0e0616aeb34f2115f74436827c68
=?CP936?B?1tDOxA==?=
string(5) "CP936"
string(6) "EUC-CN"
