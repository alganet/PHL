--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mbstring's EUC-CN decodes, encodes, measures and names as php's does
--FILE--
<?php
/* mbstring's EUC-CN: GB 2312 in high-bit pairs, its leads the rows GB 2312
 * assigns (0xA1..0xA9, 0xB0..0xF7), each taking the byte after it whatever that
 * is; every other byte above ASCII an error alone. Its MIME name is CN-GB. */
echo json_encode(mb_encoding_aliases('EUC-CN')), " ", mb_preferred_mime_name('EUC-CN'), "\n";
foreach (["\xD6\xD0", "\x80", "\x81\x41", "\xA0\xA1", "\xA1", "\xA1\x41", "\xA1\xA0", "\xA2\xA1", "\xFF", "\xA1\xFF", "\xFE\xFE", "\xF8\xA1", "a\xA1", "\xA1\xA1\xA1"] as $s) {
  echo bin2hex($s), ": conv=", bin2hex(mb_convert_encoding($s, 'UTF-8', 'EUC-CN')), " len=", mb_strlen($s, 'EUC-CN'), " check=", var_export(mb_check_encoding($s, 'EUC-CN'), true), " scrub=", bin2hex(mb_scrub($s, 'EUC-CN')), " split=", implode('.', array_map('bin2hex', mb_str_split($s, 1, 'EUC-CN'))), "\n";
}
foreach (["中", "\u{80}", "\u{a5}", "\u{1f600}", "\u{ac00}"] as $u) echo json_encode($u), " => ", bin2hex(mb_convert_encoding($u, 'EUC-CN', 'UTF-8')), "\n";
$o = ''; for ($l = 0x80; $l < 0x100; $l++) for ($t = 0; $t < 0x100; $t++) { $s = chr($l) . chr($t); $o .= bin2hex(mb_convert_encoding($s, 'UTF-8', 'EUC-CN')) . mb_strlen($s, 'EUC-CN') . (mb_check_encoding($s, 'EUC-CN') ? 'T' : 'F') . ','; } echo "pairs: ", md5($o), "\n";
$o = ''; for ($cp = 0x80; $cp < 0x10000; $cp++) { if ($cp < 0xD800 || $cp > 0xDFFF) $o .= bin2hex(mb_convert_encoding(mb_chr($cp), 'EUC-CN', 'UTF-8')) . ','; } echo "bmp: ", md5($o), "\n";
mt_srand(3); $pool = ["\xD6","\xD0","\xA1","\xA2","\x80","\xFF","\xA0","Z","\x41","\xFE","\xF8"]; $o = '';
for ($k = 0; $k < 3000; $k++) { $s = ''; $n = mt_rand(0, 9); for ($i = 0; $i < $n; $i++) $s .= $pool[mt_rand(0, count($pool) - 1)];
  $o .= bin2hex($s) . ':' . bin2hex(mb_convert_encoding($s, 'UTF-8', 'EUC-CN')) . '/' . mb_strlen($s, 'EUC-CN') . '/' . bin2hex(mb_substr($s, 1, 2, 'EUC-CN')) . '/' . bin2hex(mb_scrub($s, 'EUC-CN')) . '/' . var_export(mb_strpos($s . "\xD6\xD0", "\xD6\xD0", 0, 'EUC-CN'), true) . '/' . mb_strwidth($s, 'EUC-CN') . '/' . bin2hex(mb_strcut($s, 1, 3, 'EUC-CN')) . '/' . bin2hex(mb_strtoupper($s, 'EUC-CN')) . "\n"; }
echo "fuzz: ", md5($o), "\n";
foreach (['CN-GB', 'EUC_CN', 'eucCN', 'x-euc-cn', 'gb2312', 'GB2312'] as $n) echo "$n: ", bin2hex(@mb_convert_encoding("中", $n, 'UTF-8')), "\n";
var_dump(mb_detect_encoding("\xD6\xD0\xCE\xC4", ['UTF-8', 'EUC-CN'], true), mb_check_encoding("\xD6\xD0", 'EUC-CN'));
--EXPECT--
["CN-GB","EUC_CN","eucCN","x-euc-cn","gb2312"] CN-GB
d6d0: conv=e4b8ad len=1 check=true scrub=d6d0 split=d6d0
80: conv=3f len=1 check=false scrub=3f split=80
8141: conv=3f41 len=2 check=false scrub=3f41 split=81.41
a0a1: conv=3f3f len=2 check=false scrub=3f3f split=a0.a1
a1: conv=3f len=1 check=false scrub=3f split=a1
a141: conv=3f len=1 check=false scrub=3f split=a141
a1a0: conv=3f len=1 check=false scrub=3f split=a1a0
a2a1: conv=3f len=1 check=false scrub=3f split=a2a1
ff: conv=3f len=1 check=false scrub=3f split=ff
a1ff: conv=3f len=1 check=false scrub=3f split=a1ff
fefe: conv=3f3f len=2 check=false scrub=3f3f split=fefe
f8a1: conv=3f3f len=2 check=false scrub=3f3f split=f8a1
61a1: conv=613f len=2 check=false scrub=613f split=61.a1
a1a1a1: conv=e380803f len=2 check=false scrub=a1a13f split=a1a1.a1
"\u4e2d" => d6d0
"\u0080" => 3f
"\u00a5" => 3f
"\ud83d\ude00" => 3f
"\uac00" => 3f
pairs: 018e2f29e23418aa7a055c4c37fdd254
bmp: df843d23e343cf5d37e59162e2c34841
fuzz: f9038bb660b020cb173bce310ff45997
CN-GB: d6d0
EUC_CN: d6d0
eucCN: d6d0
x-euc-cn: d6d0
gb2312: d6d0
GB2312: d6d0
string(6) "EUC-CN"
bool(true)
