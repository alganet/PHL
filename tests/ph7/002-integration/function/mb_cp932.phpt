--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mbstring's CP932 and SJIS-win decode, encode, measure and name as php's do
--FILE--
<?php
/* mbstring's CP932 reads Microsoft's Shift_JIS as glibc's CP932 does: NEC's row
 * 13, the IBM extensions and NEC's copy of them, the private-use area in
 * 0xF0..0xF9, six JIS X 0208 cells read as fullwidth forms. It writes as
 * glibc's but for the em dash (none) and the macron (the fullwidth macron's
 * cell); SJIS-win also writes the yen sign and the overline into fullwidth
 * cells. A lead takes the byte after it, whatever it is, but after 0x80, 0xA0
 * or 0xFD..0xFF an empty cell gives the trail back. */
foreach (['CP932', 'SJIS-win'] as $e) {
  echo $e, ": ", json_encode(mb_encoding_aliases($e)), " ", mb_preferred_mime_name($e), "\n";
  foreach (["\x82\xA0", "\x81\x60", "\x87\x40", "\xED\x40", "\xFA\x40", "\xF0\x40", "\xB1", "\x81", "\x81\x30", "\x85\x40", "\x80\x41", "\xA0\x41", "\xFD\x41", "\xFC\x4C", "\\~", "A\x81"] as $s) {
    echo bin2hex($s), ": conv=", bin2hex(mb_convert_encoding($s, 'UTF-8', $e)), " len=", mb_strlen($s, $e), " check=", var_export(mb_check_encoding($s, $e), true), " split=", implode('.', array_map('bin2hex', mb_str_split($s, 1, $e))), "\n";
  }
  foreach (["\\", "¥", "‾", "¯", "—", "〜", "～", "∵", "Ⅰ", "ⅰ", "纊", "\u{e000}", "é"] as $u) echo json_encode($u), " => ", bin2hex(mb_convert_encoding($u, $e, 'UTF-8')), "\n";
  $o = ''; for ($a = 0x80; $a < 0x100; $a++) for ($t = 0; $t < 0x100; $t++) { $s = chr($a) . chr($t); $o .= bin2hex(mb_convert_encoding($s . 'A', 'UTF-8', $e)) . mb_strlen($s, $e) . (mb_check_encoding($s, $e) ? 'T' : 'F') . ','; } echo "pairs: ", md5($o), "\n";
  $o = ''; for ($cp = 0x80; $cp < 0x10000; $cp++) { if ($cp < 0xD800 || $cp > 0xDFFF) $o .= bin2hex(mb_convert_encoding(mb_chr($cp), $e, 'UTF-8')) . ','; } echo "bmp: ", md5($o), "\n";
  mt_srand(8); $pool = ["\x81", "\x81\x40", "\x87\x40", "\xED\x40", "\xFA\x40", "\xF0\x40", "\x80", "\xA0", "\xFD", "\xB1", "A", "\\", "\x85\x40", "\x81\x30", "\x82\xA0"]; $o = '';
  for ($k = 0; $k < 3000; $k++) { $s = ''; $n = mt_rand(0, 6); for ($i = 0; $i < $n; $i++) $s .= $pool[mt_rand(0, count($pool) - 1)];
    $o .= bin2hex($s) . ':' . bin2hex(mb_convert_encoding($s, 'UTF-8', $e)) . '/' . mb_strlen($s, $e) . '/' . bin2hex(mb_substr($s, 1, 2, $e)) . '/' . bin2hex(mb_scrub($s, $e)) . '/' . var_export(mb_strpos($s . "\x82\xA0", "\x82\xA0", 0, $e), true) . '/' . mb_strwidth($s, $e) . '/' . bin2hex(mb_strcut($s, 1, 3, $e)) . '/' . implode(',', array_map('bin2hex', mb_str_split($s, 2, $e))) . "\n"; }
  echo "fuzz: ", md5($o), "\n";
  echo mb_encode_mimeheader("日本語", $e, "B"), "\n";
  var_dump(mb_detect_encoding("\x93\xFA\x96\x7B", ['UTF-8', $e], true));
}
$l = mb_list_encodings(); $k = array_search("CP932", $l); echo implode(", ", array_slice($l, $k, 2)), "\n";
foreach (['ms932', 'Windows-31J', 'MS_Kanji', 'sjis-open', 'SJIS-ms', 'Shift_JIS'] as $n) echo $n, ": ", bin2hex(mb_convert_encoding("¥", $n, 'UTF-8')), "\n";
--EXPECT--
CP932: ["MS932","Windows-31J","MS_Kanji"] Shift_JIS
82a0: conv=e38182 len=1 check=true split=82a0
8160: conv=efbd9e len=1 check=true split=8160
8740: conv=e291a0 len=1 check=true split=8740
ed40: conv=e7ba8a len=1 check=true split=ed40
fa40: conv=e285b0 len=1 check=true split=fa40
f040: conv=ee8080 len=1 check=true split=f040
b1: conv=efbdb1 len=1 check=true split=b1
81: conv=3f len=1 check=false split=81
8130: conv=3f len=1 check=false split=8130
8540: conv=3f len=1 check=false split=8540
8041: conv=3f41 len=2 check=false split=80.41
a041: conv=3f41 len=2 check=false split=a0.41
fd41: conv=3f41 len=2 check=false split=fd41
fc4c: conv=3f len=1 check=false split=fc4c
5c7e: conv=5c7e len=2 check=true split=5c.7e
4181: conv=413f len=2 check=false split=41.81
"\\" => 5c
"\u00a5" => 5c
"\u203e" => 7e
"\u00af" => 8150
"\u2014" => 3f
"\u301c" => 8160
"\uff5e" => 8160
"\u2235" => 81e6
"\u2160" => 8754
"\u2170" => fa40
"\u7e8a" => fa5c
"\ue000" => f040
"\u00e9" => 3f
pairs: 99b48217c0a12d8fcf1f371c0425c842
bmp: e929dcebc7a58ba44e231a5823c970ee
fuzz: 8218874d860440cd8678ce2ecb995ad3
=?Shift_JIS?B?k/qWe4zq?=
string(5) "CP932"
SJIS-win: ["SJIS-ms","SJIS-open"] Shift_JIS
82a0: conv=e38182 len=1 check=true split=82a0
8160: conv=efbd9e len=1 check=true split=8160
8740: conv=e291a0 len=1 check=true split=8740
ed40: conv=e7ba8a len=1 check=true split=ed40
fa40: conv=e285b0 len=1 check=true split=fa40
f040: conv=ee8080 len=1 check=true split=f040
b1: conv=efbdb1 len=1 check=true split=b1
81: conv=3f len=1 check=false split=81
8130: conv=3f len=1 check=false split=8130
8540: conv=3f len=1 check=false split=8540
8041: conv=3f41 len=2 check=false split=80.41
a041: conv=3f41 len=2 check=false split=a0.41
fd41: conv=3f41 len=2 check=false split=fd41
fc4c: conv=3f len=1 check=false split=fc4c
5c7e: conv=5c7e len=2 check=true split=5c.7e
4181: conv=413f len=2 check=false split=41.81
"\\" => 5c
"\u00a5" => 818f
"\u203e" => 8150
"\u00af" => 8150
"\u2014" => 3f
"\u301c" => 8160
"\uff5e" => 8160
"\u2235" => 81e6
"\u2160" => 8754
"\u2170" => fa40
"\u7e8a" => fa5c
"\ue000" => f040
"\u00e9" => 3f
pairs: 99b48217c0a12d8fcf1f371c0425c842
bmp: 9a99a994a4bad7752d9603592ca8526e
fuzz: 8218874d860440cd8678ce2ecb995ad3
=?Shift_JIS?B?k/qWe4zq?=
string(8) "SJIS-win"
CP932, SJIS-win
ms932: 5c
Windows-31J: 5c
MS_Kanji: 5c
sjis-open: 818f
SJIS-ms: 818f
Shift_JIS: 818f
