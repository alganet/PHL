--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mbstring's GB18030 and GB18030-2022 decode, encode, measure and name as php's do
--FILE--
<?php
/* mbstring's GB18030-2022 is glibc's GB18030: GBK's cells, four-byte runs for the
 * rest of the BMP, 90308130.. for the planes past it. GB18030 keeps the 2000
 * standard's readings of the 19 characters the 2005 one moved, each trading
 * places with the private-use code point of its cell. A lead before a digit
 * reads four bytes; every refusal eats what it read. Neither has a lead-byte
 * table, so a split writes a refused byte back as the substitute character, and
 * the cut steps whole sequences from the head. */
foreach (['GB18030', 'GB18030-2022'] as $e) {
  echo $e, ": ", json_encode(mb_encoding_aliases($e)), " ", mb_preferred_mime_name($e), "\n";
  foreach (["\xD6\xD0", "\x80", "\x81", "\x81\x30", "\x81\x30\x81", "\x81\x30\x81\x30", "\x81\x30\xFF\x30", "\x81\x30\x81\x40", "\x85\x30\x81\x30",
            "\x84\x31\xA4\x39", "\x84\x31\xA5\x30", "\x90\x30\x81\x30", "\xE3\x32\x9A\x35", "\xE3\x32\x9A\x36", "\x81\x20", "\x81\x7F", "\xA6\xD9", "\xA8\xBC", "\x84\x31\x82\x36", "\x81\x35\xF4\x37"] as $s) {
    echo bin2hex($s), ": conv=", bin2hex(mb_convert_encoding($s, 'UTF-8', $e)), " len=", mb_strlen($s, $e), " check=", var_export(mb_check_encoding($s, $e), true), " split=", implode('.', array_map('bin2hex', mb_str_split($s, 1, $e))), "\n";
  }
  foreach (["中", "€", "\u{80}", "\u{1e3f}", "\u{fe10}", "\u{9fb4}", "\u{e78d}", "\u{e7c7}", "\u{ffff}", "\u{10000}", "\u{1f600}", "\u{10ffff}"] as $u) echo json_encode($u), " => ", bin2hex(mb_convert_encoding($u, $e, 'UTF-8')), "\n";
  $o = ''; for ($a = 0x80; $a < 0x100; $a++) for ($t = 0; $t < 0x100; $t++) { $s = chr($a) . chr($t); $o .= bin2hex(mb_convert_encoding($s, 'UTF-8', $e)) . mb_strlen($s, $e) . (mb_check_encoding($s, $e) ? 'T' : 'F') . ','; } echo "pairs: ", md5($o), "\n";
  $o = ''; for ($i = 0; $i < 39520; $i++) { $o .= bin2hex(mb_convert_encoding(chr(0x81 + intdiv($i, 12600)) . chr(0x30 + intdiv($i % 12600, 1260)) . chr(0x81 + intdiv($i % 1260, 10)) . chr(0x30 + $i % 10), 'UTF-8', $e)) . ','; } echo "four: ", md5($o), "\n";
  $o = ''; for ($cp = 0x80; $cp < 0x10000; $cp++) { if ($cp < 0xD800 || $cp > 0xDFFF) $o .= bin2hex(mb_convert_encoding(mb_chr($cp), $e, 'UTF-8')) . ','; } echo "bmp: ", md5($o), "\n";
  mt_srand(4); $pool = ["\x81","\x81\x30","\x81\x30\x81","\x81\x30\x81\x30","\xA6\xD9","\x80","\xFF","A","\x90\x30\x81\x30","\x85\x30","\x81\x7F","\xD6\xD0","\x81\x30\xFF\x30","\x81\x20"]; $o = '';
  for ($k = 0; $k < 3000; $k++) { $s = ''; $n = mt_rand(0, 6); for ($i = 0; $i < $n; $i++) $s .= $pool[mt_rand(0, count($pool) - 1)];
    $o .= bin2hex($s) . ':' . bin2hex(mb_convert_encoding($s, 'UTF-8', $e)) . '/' . mb_strlen($s, $e) . '/' . bin2hex(mb_substr($s, 1, 2, $e)) . '/' . bin2hex(mb_scrub($s, $e)) . '/' . var_export(mb_strpos($s . "\xD6\xD0", "\xD6\xD0", 0, $e), true) . '/' . mb_strwidth($s, $e) . '/' . bin2hex(mb_strcut($s, 1, 3, $e)) . '/' . implode(',', array_map('bin2hex', mb_str_split($s, 2, $e))) . "\n"; }
  echo "fuzz: ", md5($o), "\n";
  echo mb_encode_mimeheader("中文", $e, "B"), "\n";
  var_dump(mb_detect_encoding("\xD6\xD0\x81\x30\x81\x30", ['UTF-8', $e], true));
}
$l = mb_list_encodings(); $k = array_search("GB18030", $l); echo implode(", ", array_slice($l, $k, 3)), "\n";
foreach (['gb-18030', 'GB-18030-2000', 'gb18030-2022'] as $n) echo $n, ": ", bin2hex(mb_convert_encoding("\u{1e3f}", $n, 'UTF-8')), "\n";
--EXPECT--
GB18030: ["gb-18030","gb-18030-2000"] GB18030
d6d0: conv=e4b8ad len=1 check=true split=d6d0
80: conv=3f len=1 check=false split=3f
81: conv=3f len=1 check=false split=3f
8130: conv=3f len=1 check=false split=3f
813081: conv=3f len=1 check=false split=3f
81308130: conv=c280 len=1 check=true split=81308130
8130ff30: conv=3f30 len=2 check=false split=3f.30
81308140: conv=3f len=1 check=false split=3f
85308130: conv=3f3f len=2 check=false split=3f.3f
8431a439: conv=efbfbf len=1 check=true split=8431a439
8431a530: conv=3f len=1 check=false split=3f
90308130: conv=f0908080 len=1 check=true split=90308130
e3329a35: conv=f48fbfbf len=1 check=true split=e3329a35
e3329a36: conv=3f len=1 check=false split=3f
8120: conv=3f len=1 check=false split=3f
817f: conv=3f len=1 check=false split=3f
a6d9: conv=ee9e8d len=1 check=true split=a6d9
a8bc: conv=ee9f87 len=1 check=true split=a8bc
84318236: conv=efb890 len=1 check=true split=84318236
8135f437: conv=e1b8bf len=1 check=true split=8135f437
"\u4e2d" => d6d0
"\u20ac" => a2e3
"\u0080" => 81308130
"\u1e3f" => 8135f437
"\ufe10" => 84318236
"\u9fb4" => 82359037
"\ue78d" => a6d9
"\ue7c7" => a8bc
"\uffff" => 8431a439
"\ud800\udc00" => 90308130
"\ud83d\ude00" => 9439fc36
"\udbff\udfff" => e3329a35
pairs: aa3f6fb7e207acb5bf49de5bf00dad12
four: 2cff7891a11034f8f862475f441a9992
bmp: 713180872219266bc5f0945805974c69
fuzz: c97bb1b54508a6e7c8ff727a77769c77
=?GB18030?B?1tDOxA==?=
string(7) "GB18030"
GB18030-2022: [] GB18030-2022
d6d0: conv=e4b8ad len=1 check=true split=d6d0
80: conv=3f len=1 check=false split=3f
81: conv=3f len=1 check=false split=3f
8130: conv=3f len=1 check=false split=3f
813081: conv=3f len=1 check=false split=3f
81308130: conv=c280 len=1 check=true split=81308130
8130ff30: conv=3f30 len=2 check=false split=3f.30
81308140: conv=3f len=1 check=false split=3f
85308130: conv=3f3f len=2 check=false split=3f.3f
8431a439: conv=efbfbf len=1 check=true split=8431a439
8431a530: conv=3f len=1 check=false split=3f
90308130: conv=f0908080 len=1 check=true split=90308130
e3329a35: conv=f48fbfbf len=1 check=true split=e3329a35
e3329a36: conv=3f len=1 check=false split=3f
8120: conv=3f len=1 check=false split=3f
817f: conv=3f len=1 check=false split=3f
a6d9: conv=efb890 len=1 check=true split=a6d9
a8bc: conv=e1b8bf len=1 check=true split=a8bc
84318236: conv=ee9e8d len=1 check=true split=84318236
8135f437: conv=ee9f87 len=1 check=true split=8135f437
"\u4e2d" => d6d0
"\u20ac" => a2e3
"\u0080" => 81308130
"\u1e3f" => a8bc
"\ufe10" => a6d9
"\u9fb4" => fe59
"\ue78d" => 84318236
"\ue7c7" => 8135f437
"\uffff" => 8431a439
"\ud800\udc00" => 90308130
"\ud83d\ude00" => 9439fc36
"\udbff\udfff" => e3329a35
pairs: 2cd03528de855f3f2b7348021a0226a1
four: 6c5fbb5cab8ddeca40e8295c04b1b758
bmp: 1fb239876bb79679ac9c5dba4ec8c9ac
fuzz: c2320a139664a787025488f70facdb69
=?GB18030-2022?B?1tDOxA==?=
string(12) "GB18030-2022"
GB18030, GB18030-2022, Windows-1252
gb-18030: 8135f437
GB-18030-2000: 8135f437
gb18030-2022: a8bc
