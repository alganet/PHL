--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mbstring's BIG-5 and CP950 decode, encode, measure and name as php's do
--FILE--
<?php
/* mbstring's BIG-5 is php's ETEN table: glibc's BIG5 with the kana, Cyrillic and
 * circled numbers of rows 0xC6..0xC7 and a few cells read otherwise. Its leads
 * are 0xA1..0xF9; a bad trail or an empty cell is an error two bytes long, one
 * after 0xC8. CP950 is the same table with the private-use area in the leads
 * around it and Microsoft's readings of a few cells, leads 0x81..0xFE. Both
 * report the MIME name BIG5, which also names BIG-5. */
foreach (['BIG-5', 'CP950'] as $e) {
  echo $e, ": ", json_encode(mb_encoding_aliases($e)), " ", mb_preferred_mime_name($e), "\n";
  foreach (["\xA4\x40", "\x80", "\xA4", "\x81\x40", "\xA1\x45", "\xA1\xC2", "\xA2\x41", "\xC6\xA1", "\xC7\xF3", "\xC8\x40Z", "\xC8\x7FZ", "\xA4\x30Z",
            "\xF9\xFE", "\xFA\x40", "\xFE\xFE", "\xFF", "A\xA4"] as $s) {
    echo bin2hex($s), ": conv=", bin2hex(mb_convert_encoding($s, 'UTF-8', $e)), " len=", mb_strlen($s, $e), " check=", var_export(mb_check_encoding($s, $e), true), " split=", implode('.', array_map('bin2hex', mb_str_split($s, 1, $e))), "\n";
  }
  foreach (["中", "\u{3041}", "\u{0414}", "\u{2460}", "\u{2027}", "\u{2022}", "\u{af}", "\u{203e}", "\u{e000}", "\u{eeb8}", "\u{80}", "\u{1f600}"] as $u) echo json_encode($u), " => ", bin2hex(mb_convert_encoding($u, $e, 'UTF-8')), "\n";
  $o = ''; for ($a = 0x80; $a < 0x100; $a++) for ($t = 0; $t < 0x100; $t++) { $s = chr($a) . chr($t); $o .= bin2hex(mb_convert_encoding($s . 'A', 'UTF-8', $e)) . mb_strlen($s, $e) . (mb_check_encoding($s, $e) ? 'T' : 'F') . ','; } echo "pairs: ", md5($o), "\n";
  $o = ''; for ($cp = 0x80; $cp < 0x10000; $cp++) { if ($cp < 0xD800 || $cp > 0xDFFF) $o .= bin2hex(mb_convert_encoding(mb_chr($cp), $e, 'UTF-8')) . ','; } echo "bmp: ", md5($o), "\n";
  mt_srand(5); $pool = ["\xA4","\xA4\x40","\x81","\x81\x40","\xC8\x40","\xC8\x7F","\xC8\xA1","\xF9\xFE","\xFA\x40","\x80","\xFF","A","\xA1\x45","\xA4\x30","\xC6\xA1"]; $o = '';
  for ($k = 0; $k < 3000; $k++) { $s = ''; $n = mt_rand(0, 6); for ($i = 0; $i < $n; $i++) $s .= $pool[mt_rand(0, count($pool) - 1)];
    $o .= bin2hex($s) . ':' . bin2hex(mb_convert_encoding($s, 'UTF-8', $e)) . '/' . mb_strlen($s, $e) . '/' . bin2hex(mb_substr($s, 1, 2, $e)) . '/' . bin2hex(mb_scrub($s, $e)) . '/' . var_export(mb_strpos($s . "\xA4\x40", "\xA4\x40", 0, $e), true) . '/' . mb_strwidth($s, $e) . '/' . bin2hex(mb_strcut($s, 1, 3, $e)) . '/' . implode(',', array_map('bin2hex', mb_str_split($s, 2, $e))) . "\n"; }
  echo "fuzz: ", md5($o), "\n";
  echo mb_encode_mimeheader("中文", $e, "B"), "\n";
  var_dump(mb_detect_encoding("\xA4\xA4\xA4\xE5", ['UTF-8', $e], true));
}
$l = mb_list_encodings(); $k = array_search("BIG-5", $l); echo implode(", ", array_slice($l, $k, 3)), "\n";
foreach (['big5', 'cn-big5', 'BIG-FIVE', 'bigfive', 'Shift_JIS'] as $n) echo $n, ": ", bin2hex(mb_convert_encoding("\u{3041}", $n, 'UTF-8')), "\n";
--EXPECT--
BIG-5: ["CN-BIG5","BIG-FIVE","BIGFIVE"] BIG5
a440: conv=e4b880 len=1 check=true split=a440
80: conv=3f len=1 check=false split=80
a4: conv=3f len=1 check=false split=a4
8140: conv=3f40 len=2 check=false split=8140
a145: conv=e280a2 len=1 check=true split=a145
a1c2: conv=e280be len=1 check=true split=a1c2
a241: conv=efbc8f len=1 check=true split=a241
c6a1: conv=e383be len=1 check=true split=c6a1
c7f3: conv=e291b4 len=1 check=true split=c7f3
c8405a: conv=3f405a len=3 check=false split=c840.5a
c87f5a: conv=3f5a len=2 check=false split=c87f.5a
a4305a: conv=3f5a len=2 check=false split=a430.5a
f9fe: conv=e29693 len=1 check=true split=f9fe
fa40: conv=3f40 len=2 check=false split=fa40
fefe: conv=3f3f len=2 check=false split=fefe
ff: conv=3f len=1 check=false split=ff
41a4: conv=413f len=2 check=false split=41.a4
"\u4e2d" => a4a4
"\u3041" => c6a5
"\u0414" => c7b1
"\u2460" => c7e9
"\u2027" => 3f
"\u2022" => a145
"\u00af" => 3f
"\u203e" => a1c2
"\ue000" => 3f
"\ueeb8" => 3f
"\u0080" => 3f
"\ud83d\ude00" => 3f
pairs: 1a4466f4ac54b873976062805735add4
bmp: ef3790ab0b5fbd0f70fdf027ab266da1
fuzz: 3c50304c8bf1760a11d59b4605b10b21
=?BIG5?B?pKSk5Q==?=
string(5) "BIG-5"
CP950: [] BIG5
a440: conv=e4b880 len=1 check=true split=a440
80: conv=3f len=1 check=false split=80
a4: conv=3f len=1 check=false split=a4
8140: conv=eebab8 len=1 check=true split=8140
a145: conv=e280a7 len=1 check=true split=a145
a1c2: conv=c2af len=1 check=true split=a1c2
a241: conv=e28895 len=1 check=true split=a241
c6a1: conv=ef9ab1 len=1 check=true split=c6a1
c7f3: conv=ef9ea0 len=1 check=true split=c7f3
c8405a: conv=ef9eac5a len=2 check=true split=c840.5a
c87f5a: conv=3f5a len=2 check=false split=c87f.5a
a4305a: conv=3f5a len=2 check=false split=a430.5a
f9fe: conv=e29693 len=1 check=true split=f9fe
fa40: conv=ee8080 len=1 check=true split=fa40
fefe: conv=ee8c90 len=1 check=true split=fefe
ff: conv=3f len=1 check=false split=ff
41a4: conv=413f len=2 check=false split=41.a4
"\u4e2d" => a4a4
"\u3041" => 3f
"\u0414" => 3f
"\u2460" => 3f
"\u2027" => a145
"\u2022" => 3f
"\u00af" => a1c2
"\u203e" => 3f
"\ue000" => fa40
"\ueeb8" => 8140
"\u0080" => 3f
"\ud83d\ude00" => 3f
pairs: 07d0795c9105828d31c70a9c42a5b69f
bmp: 746f831b9625497602ffab6bbbcf0e92
fuzz: 682f3161965d0d9fe14205c40148b0bb
=?BIG5?B?pKSk5Q==?=
string(5) "CP950"
BIG-5, CP950, EUC-KR
big5: c6a5
cn-big5: c6a5
BIG-FIVE: c6a5
bigfive: c6a5
Shift_JIS: 829f
