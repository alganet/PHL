--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mbstring's UTF-8-Mobile sets decode, encode, search and name as php's do
--FILE--
<?php
/* UTF-8-Mobile#DOCOMO, #KDDI-A, #KDDI-B and #SOFTBANK are UTF-8 whose carrier
 * private-use characters read as Unicode emoji -- a keycap or a flag as two
 * characters -- and are written back. php's writer looks ahead only inside the
 * 128 characters it converts at a time; it writes a surrogate from UCS-4 as
 * its three bytes. php counts the family as UTF-8 in mb_strpos()/mb_strstr()
 * (raw bytes searched, the cut then decoded) and in mb_chr(). */
function t($f) { try { $r = $f(); return is_string($r) ? bin2hex($r) : var_export($r, true); } catch (Throwable $e) { return get_class($e) . ': ' . $e->getMessage(); } }
$u = fn($a) => implode('', array_map(fn($c) => mb_chr($c, 'UTF-8'), $a));
$RI = fn($c) => 0x1F1A5 + ord($c);
foreach (['UTF-8-Mobile#DOCOMO', 'UTF-8-Mobile#KDDI-A', 'UTF-8-Mobile#KDDI-B', 'UTF-8-Mobile#SOFTBANK'] as $E) {
  echo $E, ": ", json_encode(mb_encoding_aliases($E)), " ", mb_preferred_mime_name($E), "\n";
  foreach (["\u{e63e}", "\u{e6e2}", "\u{eb89}", "\u{ec40}", "\u{e101}", "\u{e50a}", "\xe2\x82", "\x80A", "\xf0\x9f\x98"] as $s) {
    echo bin2hex($s), ": conv=", bin2hex(mb_convert_encoding($s, 'UTF-8', $E)), " len=", mb_strlen($s, $E), " check=", var_export(mb_check_encoding($s, $E), true), " sub=", bin2hex(mb_substr($s, 1, 1, $E)), "\n";
  }
  foreach ([[0x23, 0x20E3], [0x31, 0x20E3], [0x31], [$RI('J'), $RI('P')], [$RI('J'), 0x41], [0x1F600], [0xA9, 0xAE], [0x2600]] as $v) echo json_encode($v), " => ", bin2hex(mb_convert_encoding($u($v), $E, 'UTF-8')), "\n";
  echo "ucs4: ", bin2hex(mb_convert_encoding("\x00\x00\xd8\x00\x00\x11\x00\x00\x00\x01\xf1\xef", $E, 'UCS-4')), "\n";
  echo "chunk: ", md5(mb_convert_encoding(str_repeat("a", 127) . "1\u{20e3}" . str_repeat("b", 126) . $u([$RI('J'), $RI('P')]), $E, 'UTF-8')), "\n";
  $o = ''; for ($c = 0xE000; $c <= 0xF8FF; $c++) $o .= bin2hex(mb_convert_encoding(mb_chr($c), 'UTF-32BE', $E)) . ','; echo "private use: ", md5($o), "\n";
  $o = ''; foreach ([[0, 0xFFFF], [0x1F000, 0x1FFFF], [0xFE000, 0xFEFFF]] as [$lo, $hi]) for ($cp = $lo; $cp <= $hi; $cp++) { if ($cp < 0xD800 || $cp > 0xDFFF) $o .= bin2hex(mb_convert_encoding(mb_chr($cp) . 'x', $E, 'UTF-8')) . ','; } echo "encode: ", md5($o), "\n";
  mt_srand(77); $pool = ["A", "1", "#", " ", "\u{e63e}", "\u{e6e2}", "\u{eb89}", "\u{e101}", "\u{ec40}", "\xe2\x82", "\x80", "\u{3042}", "\u{20e3}"]; $o = '';
  for ($k = 0; $k < 1500; $k++) { $s = ''; $n = mt_rand(1, 6); for ($i = 0; $i < $n; $i++) $s .= $pool[mt_rand(0, count($pool) - 1)];
    $o .= bin2hex($s) . ':' . bin2hex(mb_convert_encoding($s, 'UTF-8', $E)) . '/' . mb_strlen($s, $E) . '/' . bin2hex(mb_substr($s, 1, 2, $E)) . '/' . t(fn() => mb_strpos($s, "A", 0, $E)) . '/' . t(fn() => mb_strstr($s, "1", false, $E)) . '/' . t(fn() => mb_strrchr($s, "A", true, $E)) . '/' . t(fn() => mb_strimwidth($s, 0, 4, ".", $E)) . "\n"; }
  echo "fuzz: ", md5($o), "\n";
  mt_srand(78); $cps = [0x23, 0x30, 0x31, 0x20E3, 0x41, $RI('J'), $RI('P'), $RI('U'), $RI('S'), 0x1F600, 0xA9, 0xE63E]; $o = '';
  for ($k = 0; $k < 1500; $k++) { $v = []; $n = mt_rand(1, 7); for ($i = 0; $i < $n; $i++) $v[] = $cps[mt_rand(0, count($cps) - 1)]; $x = $u($v);
    $o .= bin2hex(mb_convert_encoding($x, $E, 'UTF-8')) . '/' . str_replace("\r\n", "|", mb_encode_mimeheader("abc " . $x . $x, $E, "Q", "\r\n", 30)) . "\n"; }
  echo "encode fuzz: ", md5($o), "\n";
  echo t(fn() => mb_chr($RI('J'), $E)), " ", t(fn() => mb_chr(0xD800, $E)), " ", t(fn() => mb_ord("\u{e63e}", $E)), "\n";
}
$l = mb_list_encodings(); $i = array_search('UTF-8-Mobile#DOCOMO', $l); echo implode(", ", array_slice($l, $i - 1, 6)), "\n";
--EXPECT--
UTF-8-Mobile#DOCOMO: ["UTF-8-DOCOMO","UTF8-DOCOMO"] UTF-8
ee98be: conv=e29880 len=1 check=true sub=
ee9ba2: conv=31e283a3 len=2 check=true sub=e283a3
eeae89: conv=eeae89 len=1 check=true sub=
eeb180: conv=eeb180 len=1 check=true sub=
ee8481: conv=ee8481 len=1 check=true sub=
ee948a: conv=ee948a len=1 check=true sub=
e282: conv=3f len=1 check=false sub=
8041: conv=3f41 len=2 check=false sub=41
f09f98: conv=3f len=1 check=false sub=
[35,8419] => ee9ba0
[49,8419] => ee9ba2
[49] => 31
[127471,127477] => f09f87aff09f87b5
[127471,65] => f09f87af41
[128512] => f09f9880
[169,174] => ee9cb1ee9cb6
[9728] => ee98be
ucs4: eda0803ff09f87af
chunk: 56c0db4e7e39bc71aa902d34ef95cf49
private use: 3789af02cef4fa3d880612c20b6a5c15
encode: 78efbec7888a7380be7d92f994febdf2
fuzz: f54a59ff52209750652bb93515eff5c3
encode fuzz: 07e4ad057279a483a25c6e6fde20722b
f09f87af false 9728
UTF-8-Mobile#KDDI-A: [] UTF-8
ee98be: conv=ee98be len=1 check=true sub=
ee9ba2: conv=ee9ba2 len=1 check=true sub=
eeae89: conv=f3beb985 len=1 check=true sub=
eeb180: conv=eeb180 len=1 check=true sub=
ee8481: conv=ee8481 len=1 check=true sub=
ee948a: conv=f09f94ab len=1 check=true sub=
e282: conv=3f len=1 check=false sub=
8041: conv=3f41 len=2 check=false sub=41
f09f98: conv=3f len=1 check=false sub=
[35,8419] => eeae84
[49,8419] => ee94a2
[49] => 31
[127471,127477] => ee938c
[127471,65] => 3f41
[128512] => f09f9880
[169,174] => ee9598ee9599
[9728] => ee9288
ucs4: eda0803f3f
chunk: d8b2944a9c351719dd0cb7d14e4719a6
private use: 73425c384d5f655143f4cc860849d3fc
encode: 923bcda7f414d8e63be00f0eba092c6c
fuzz: d5c72a26aad3a1891ea949b83aa9f8d7
encode fuzz: 24395a7e56db44d405968ccff8110947
f09f87af false 58942
UTF-8-Mobile#KDDI-B: ["UTF-8-Mobile#KDDI","UTF-8-KDDI","UTF8-KDDI"] UTF-8
ee98be: conv=ee98be len=1 check=true sub=
ee9ba2: conv=ee9ba2 len=1 check=true sub=
eeae89: conv=eeae89 len=1 check=true sub=
eeb180: conv=f09f8d82 len=1 check=true sub=
ee8481: conv=ee8481 len=1 check=true sub=
ee948a: conv=ee948a len=1 check=true sub=
e282: conv=3f len=1 check=false sub=
8041: conv=3f41 len=2 check=false sub=41
f09f98: conv=3f len=1 check=false sub=
[35,8419] => eeb689
[49,8419] => eebfbb
[49] => 31
[127471,127477] => eebea5
[127471,65] => 3f41
[128512] => f09f9880
[169,174] => ef81b4ef81b5
[9728] => eebda0
ucs4: eda0803f3f
chunk: d8b2944a9c351719dd0cb7d14e4719a6
private use: 9dc89b0f997166b9f3d15b67945ee3be
encode: 756f4be0c8c8fdd9a38ac788fffe8fb6
fuzz: c04099027d20d790d171e22af4525a7c
encode fuzz: 6575f177612fac9791c3047431f98266
f09f87af false 58942
UTF-8-Mobile#SOFTBANK: ["UTF-8-SOFTBANK","UTF8-SOFTBANK"] UTF-8
ee98be: conv=ee98be len=1 check=true sub=
ee9ba2: conv=ee9ba2 len=1 check=true sub=
eeae89: conv=eeae89 len=1 check=true sub=
eeb180: conv=eeb180 len=1 check=true sub=
ee8481: conv=f09f93ab len=1 check=true sub=
ee948a: conv=f3be9385 len=1 check=true sub=
e282: conv=3f len=1 check=false sub=
8041: conv=3f41 len=2 check=false sub=41
f09f98: conv=3f len=1 check=false sub=
[35,8419] => ee8890
[49,8419] => ee889c
[49] => 31
[127471,127477] => ee948b
[127471,65] => 3f41
[128512] => f09f9880
[169,174] => ee898eee898f
[9728] => ee818a
ucs4: eda0803f3f
chunk: d8b2944a9c351719dd0cb7d14e4719a6
private use: 27826e91d18ce0891201259a4d3aec32
encode: bcc4cf8961af77e2b90745df7fa18c8d
fuzz: 4a46ac35a4d64e89e68d10049c9654ed
encode fuzz: 58cc932848b23f49d6253ffa43ec0c8d
f09f87af false 58942
SJIS-2004, UTF-8-Mobile#DOCOMO, UTF-8-Mobile#KDDI-A, UTF-8-Mobile#KDDI-B, UTF-8-Mobile#SOFTBANK, CP932
