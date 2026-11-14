--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mbstring's eucJP-win and CP51932 decode, encode, measure and name as php's do
--FILE--
<?php
/* mbstring's eucJP-win is glibc's EUC-JP-MS -- CP932's readings of JIS X 0208,
 * NEC's row 13, JIS X 0212, IBM's extensions, the private-use area -- but for
 * the C1 controls, errors both ways. CP51932 is the EUC form of CP932: JIS
 * X 0208, NEC's row 13 and NEC's copy of the IBM extensions in rows
 * 0xF9..0xFC, no JIS X 0212 and no private use; it writes the yen sign into
 * the fullwidth yen's cell. A lead with a byte after it takes it, 0x8F two. */
foreach (['eucJP-win', 'CP51932'] as $e) {
  echo $e, ": ", json_encode(mb_encoding_aliases($e)), " ", mb_preferred_mime_name($e), "\n";
  foreach (["\xA4\xA2", "\xA1\xC1", "\xAD\xA1", "\xF9\xAD", "\xF5\xA1", "\x8F\xA2\xC3", "\x8F\xB0\xA1", "\x8F\xF3\xF3", "\x8E\xB1", "\x8E\xE0", "\x80", "\x8F", "\x8F\xA2", "\xA4", "A\xA4\x41"] as $s) {
    echo bin2hex($s), ": conv=", bin2hex(mb_convert_encoding($s, 'UTF-8', $e)), " len=", mb_strlen($s, $e), " check=", var_export(mb_check_encoding($s, $e), true), " split=", implode('.', array_map('bin2hex', mb_str_split($s, 1, $e))), "\n";
  }
  foreach (["¥", "‾", "¯", "—", "〜", "①", "ⅰ", "纊", "丂", "\u{e000}", "\u{80}", "ｱ", "é"] as $u) echo json_encode($u), " => ", bin2hex(mb_convert_encoding($u, $e, 'UTF-8')), "\n";
  $o = ''; for ($a = 0x80; $a < 0x100; $a++) for ($t = 0; $t < 0x100; $t++) { $s = chr($a) . chr($t); $o .= bin2hex(mb_convert_encoding($s . 'A', 'UTF-8', $e)) . mb_strlen($s, $e) . (mb_check_encoding($s, $e) ? 'T' : 'F') . ','; } echo "pairs: ", md5($o), "\n";
  $o = ''; for ($a = 0xA0; $a < 0x100; $a++) for ($t = 0xA0; $t < 0x100; $t++) { $s = "\x8F" . chr($a) . chr($t); $o .= bin2hex(mb_convert_encoding($s, 'UTF-8', $e)) . (mb_check_encoding($s, $e) ? 'T' : 'F') . ','; } echo "triples: ", md5($o), "\n";
  $o = ''; for ($cp = 0x80; $cp < 0x10000; $cp++) { if ($cp < 0xD800 || $cp > 0xDFFF) $o .= bin2hex(mb_convert_encoding(mb_chr($cp), $e, 'UTF-8')) . ','; } echo "bmp: ", md5($o), "\n";
  mt_srand(9); $pool = ["\xA4", "\xA4\xA2", "\x8E", "\x8E\xB1", "\x8F", "\x8F\xA2", "\x8F\xA2\xC3", "\xAD\xA1", "\xF9\xAD", "\xF5\xA1", "\x80", "\xFF", "A", "\x8E\xE0"]; $o = '';
  for ($k = 0; $k < 3000; $k++) { $s = ''; $n = mt_rand(0, 6); for ($i = 0; $i < $n; $i++) $s .= $pool[mt_rand(0, count($pool) - 1)];
    $o .= bin2hex($s) . ':' . bin2hex(mb_convert_encoding($s, 'UTF-8', $e)) . '/' . mb_strlen($s, $e) . '/' . bin2hex(mb_substr($s, 1, 2, $e)) . '/' . bin2hex(mb_scrub($s, $e)) . '/' . var_export(mb_strpos($s . "\xA4\xA2", "\xA4\xA2", 0, $e), true) . '/' . mb_strwidth($s, $e) . '/' . bin2hex(mb_strcut($s, 1, 3, $e)) . '/' . implode(',', array_map('bin2hex', mb_str_split($s, 2, $e))) . "\n"; }
  echo "fuzz: ", md5($o), "\n";
  echo mb_encode_mimeheader("日本語", $e, "B"), "\n";
  var_dump(mb_detect_encoding("\xC6\xFC\xCB\xDC", ['UTF-8', $e], true));
}
$l = mb_list_encodings(); $k = array_search("CP51932", $l); echo implode(", ", array_slice($l, $k - 2, 3)), "\n";
foreach (['eucjp-open', 'eucJP-ms', 'cp51932'] as $n) echo $n, ": ", bin2hex(mb_convert_encoding("¥①", $n, 'UTF-8')), "\n";
--EXPECT--
eucJP-win: ["eucJP-open","eucJP-ms"] EUC-JP
a4a2: conv=e38182 len=1 check=true split=a4a2
a1c1: conv=efbd9e len=1 check=true split=a1c1
ada1: conv=e291a0 len=1 check=true split=ada1
f9ad: conv=ee8684 len=1 check=true split=f9ad
f5a1: conv=ee8080 len=1 check=true split=f5a1
8fa2c3: conv=efbfa4 len=1 check=true split=8fa2c3
8fb0a1: conv=e4b882 len=1 check=true split=8fb0a1
8ff3f3: conv=e285b0 len=1 check=true split=8ff3f3
8eb1: conv=efbdb1 len=1 check=true split=8eb1
8ee0: conv=3f len=1 check=false split=8ee0
80: conv=3f len=1 check=false split=80
8f: conv=3f len=1 check=false split=8f
8fa2: conv=3f len=1 check=false split=8fa2
a4: conv=3f len=1 check=false split=a4
41a441: conv=413f len=2 check=false split=41.a441
"\u00a5" => 5c
"\u203e" => 7e
"\u00af" => 8fa2b4
"\u2014" => a1bd
"\u301c" => a1c1
"\u2460" => ada1
"\u2170" => 8ff3f3
"\u7e8a" => 8fd4e3
"\u4e02" => 8fb0a1
"\ue000" => f5a1
"\u0080" => 3f
"\uff71" => 8eb1
"\u00e9" => 8fabb1
pairs: f42a86ad4e48c59b6a419951cf2b3408
triples: 4b1b1f0a898b474069dd60e902b51f20
bmp: 6d7278c9d4513ca3f72e28ab45e6469f
fuzz: fb81aa1aad029fbdbda19f9c4671b643
=?EUC-JP?B?xvzL3Ljs?=
string(9) "eucJP-win"
CP51932: ["cp51932"] CP51932
a4a2: conv=e38182 len=1 check=true split=a4a2
a1c1: conv=efbd9e len=1 check=true split=a1c1
ada1: conv=e291a0 len=1 check=true split=ada1
f9ad: conv=e4b8a8 len=1 check=true split=f9ad
f5a1: conv=3f len=1 check=false split=f5a1
8fa2c3: conv=3f3f len=2 check=false split=8fa2c3
8fb0a1: conv=3fe4ba9c len=2 check=false split=8fb0a1
8ff3f3: conv=3fe9bda0 len=2 check=false split=8ff3f3
8eb1: conv=efbdb1 len=1 check=true split=8eb1
8ee0: conv=3f len=1 check=false split=8ee0
80: conv=3f len=1 check=false split=80
8f: conv=3f len=1 check=false split=8f
8fa2: conv=3f3f len=2 check=false split=8fa2
a4: conv=3f len=1 check=false split=a4
41a441: conv=413f len=2 check=false split=41.a441
"\u00a5" => a1ef
"\u203e" => a1b1
"\u00af" => a1b1
"\u2014" => 3f
"\u301c" => a1c1
"\u2460" => ada1
"\u2170" => fcf1
"\u7e8a" => f9a1
"\u4e02" => 3f
"\ue000" => 3f
"\u0080" => 3f
"\uff71" => 8eb1
"\u00e9" => 3f
pairs: 31ac1579cf28f5f62963c45c7079db5c
triples: cdf6b1ea4554da411e662ad6281ff482
bmp: 0bb9b4dd19942456da4ba86f04c2f937
fuzz: 48629b821c4f756afa91cb95dfe98eda
=?CP51932?B?xvzL3Ljs?=
string(7) "CP51932"
CP932, SJIS-win, CP51932
eucjp-open: 5cada1
eucJP-ms: 5cada1
cp51932: a1efada1
