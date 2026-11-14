--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mbstring's ISO-2022-JP-MOBILE#KDDI decodes, encodes, cuts and names as php's does
--FILE--
<?php
/* ISO-2022-JP-MOBILE#KDDI is ISO-2022-JP with half-width katakana and KDDI's
 * emoji in the JIS X 0208 rows past 84: a keycap or a flag cell reads two
 * characters, and php writes the pair back as its cell only inside the 128
 * characters it converts at a time (its '#' keycap's cell does not read back:
 * it is outside the emoji rows). mb_strcut() runs php's older filters, whose
 * writer knows no flags and puts a held digit after its closing `ESC ( B`. */
function t($f) { try { $r = $f(); return is_string($r) ? bin2hex($r) : var_export($r, true); } catch (Throwable $e) { return get_class($e) . ': ' . $e->getMessage(); } }
$E = 'ISO-2022-JP-MOBILE#KDDI';
$u = fn($a) => implode('', array_map(fn($c) => mb_chr($c, 'UTF-8'), $a));
$RI = fn($c) => 0x1F1A5 + ord($c);
echo json_encode(mb_encoding_aliases($E)), " ", mb_preferred_mime_name($E), "\n";
foreach (["\e\$Bu}\e(B", "\e\$Bv!\e(B", "\e\$Bpt\e(B", "\e\$B0!\e(B", "\e(I1\e(B", "\xb1", "\e\$B\x7f\x21", "\e\$(X", "\eX", "\e\$"] as $s) {
  echo bin2hex($s), ": conv=", bin2hex(mb_convert_encoding($s, 'UTF-8', $E)), " len=", mb_strlen($s, $E), " check=", var_export(mb_check_encoding($s, $E), true), " cut=", bin2hex(mb_strcut($s, 0, 6, $E)), "\n";
}
foreach ([[0x23, 0x20E3], [0x31, 0x20E3], [0x31], [$RI('J'), $RI('P')], [$RI('C'), $RI('C')], [0x1F600], [0xA9, 0xAE], [0xFF71, 0x3042, 0x41]] as $v) echo json_encode($v), " => ", bin2hex(mb_convert_encoding($u($v), $E, 'UTF-8')), "\n";
echo "chunk: ", md5(mb_convert_encoding(str_repeat("a", 127) . "1\u{20e3}" . str_repeat("b", 126) . $u([$RI('J'), $RI('P')]), $E, 'UTF-8')), "\n";
$o = ''; for ($l = 0x21; $l <= 0x7F; $l++) for ($c = 0x20; $c <= 0x7F; $c++) { $s = "\e\$B" . chr($l) . chr($c); $o .= bin2hex(mb_convert_encoding($s . 'A', 'UTF-8', $E)) . mb_strlen($s, $E) . (mb_check_encoding($s, $E) ? 'T' : 'F') . ','; } echo "cells: ", md5($o), "\n";
$o = ''; foreach ([[0, 0xFFFF], [0x1F000, 0x1FFFF], [0xFE000, 0xFEFFF]] as [$lo, $hi]) for ($cp = $lo; $cp <= $hi; $cp++) { if ($cp < 0xD800 || $cp > 0xDFFF) $o .= bin2hex(mb_convert_encoding(mb_chr($cp) . 'x', $E, 'UTF-8')) . ','; } echo "encode: ", md5($o), "\n";
$cells = []; foreach ([0x75, 0x76, 0x77, 0x6f, 0x70, 0x30, 0x2d] as $l) for ($c = 0x21; $c <= 0x7e; $c += 9) $cells[] = chr($l) . chr($c);
mt_srand(79); $pool = array_merge(["A", "1", "#", " ", "\e\$B", "\e(B", "\e(I", "\e", "\xb1", "\x80"], array_slice($cells, 0, 30)); $o = '';
for ($k = 0; $k < 2000; $k++) { $s = ''; $n = mt_rand(1, 7); for ($i = 0; $i < $n; $i++) $s .= $pool[mt_rand(0, count($pool) - 1)];
  $o .= bin2hex($s) . ':' . bin2hex(mb_convert_encoding($s, 'UTF-8', $E)) . '/' . mb_strlen($s, $E) . '/' . bin2hex(mb_substr($s, 1, 2, $E)) . '/' . bin2hex(mb_strcut($s, mt_rand(0, 6), mt_rand(1, 12), $E)) . '/' . var_export(mb_check_encoding($s, $E), true) . '/' . t(fn() => mb_strimwidth($s, 0, 4, ".", $E)) . "\n"; }
echo "fuzz: ", md5($o), "\n";
mt_srand(80); $cps = [0x23, 0x30, 0x31, 0x20E3, 0x41, $RI('J'), $RI('P'), $RI('C'), $RI('N'), 0x1F600, 0xA9, 0x3042, 0xFF71]; $o = '';
for ($k = 0; $k < 2000; $k++) { $v = []; $n = mt_rand(1, 7); for ($i = 0; $i < $n; $i++) $v[] = $cps[mt_rand(0, count($cps) - 1)]; $x = $u($v); $e = mb_convert_encoding($x, $E, 'UTF-8');
  $o .= bin2hex($e) . '/' . bin2hex(mb_strcut($e, mt_rand(0, 8), mt_rand(1, 16), $E)) . '/' . str_replace("\r\n", "|", mb_encode_mimeheader("abc " . $x . $x, $E, "Q", "\r\n", 30)) . "\n"; }
echo "encode fuzz: ", md5($o), "\n";
echo t(fn() => mb_chr(0x41, $E)), "\n";
echo var_export(mb_detect_encoding("\e\$Bu}\e(B", ['ASCII', 'UTF-8', $E], true), true), "\n";
$l = mb_list_encodings(); echo implode(", ", array_slice($l, array_search($E, $l) - 1, 3)), "\n";
--EXPECT--
["ISO-2022-JP-KDDI"] ISO-2022-JP
1b2442757d1b2842: conv=f09f8d96 len=1 check=true cut=
1b244276211b2842: conv=f09f8eae len=1 check=true cut=
1b244270741b2842: conv=e9a0b8 len=1 check=true cut=
1b244230211b2842: conv=e4ba9c len=1 check=true cut=
1b2849311b2842: conv=efbdb1 len=1 check=true cut=
b1: conv=efbdb1 len=1 check=true cut=
1b24427f21: conv=3f len=1 check=false cut=3f
1b242858: conv=3f len=1 check=false cut=3f
1b58: conv=3f len=1 check=false cut=3f
1b24: conv=3f len=1 check=false cut=
[35,8419] => 1b244271691b2842
[49,8419] => 1b2442767d1b2842
[49] => 31
[127471,127477] => 1b244276271b2842
[127464,127464] => 1b2442705470541b2842
[128512] => 3f
[169,174] => 1b2442775577561b2842
[65393,12354,65] => 1b2849311b244224221b284241
chunk: 90e639c23d0f4b1226796626a6a9d93d
cells: e4bf12e5d7d3b2eb1d1f565e267efa15
encode: 31ab28b05b1235474887da09c5c86164
fuzz: ebbf2b70df301f8a8cb9047db5cdbe86
encode fuzz: 8117012d8f5e0d214dbef5b4295f76f9
ValueError: mb_chr() does not support the "ISO-2022-JP-MOBILE#KDDI" encoding
'ISO-2022-JP-MOBILE#KDDI'
ISO-2022-JP-2004, ISO-2022-JP-MOBILE#KDDI, CP50220
