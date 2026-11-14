--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mbstring's SJIS-Mobile sets decode, encode, measure and name as php's do
--FILE--
<?php
/* SJIS-Mobile#DOCOMO, #KDDI and #SOFTBANK are CP932 with each carrier's emoji.
 * A keycap cell reads a digit or '#' and U+20E3, a KDDI or SOFTBANK flag cell
 * two regional indicators, and SOFTBANK also reads its escaped emoji
 * (`ESC $ G` ... `SI`). php's writer looks ahead for the second character, and
 * writes an error marker back through itself: in long mode a marker ending in
 * a digit loses that digit at the end of the text (U+1F600 is "U+1F60"), and
 * across php's 128-character chunks writes it later. */
function t($f) { try { $r = $f(); return is_string($r) ? bin2hex($r) : var_export($r, true); } catch (Throwable $e) { return get_class($e) . ': ' . $e->getMessage(); } }
$u = fn($a) => implode('', array_map(fn($c) => mb_chr($c, 'UTF-8'), $a));
$RI = fn($c) => 0x1F1A5 + ord($c);
foreach (['SJIS-Mobile#DOCOMO', 'SJIS-Mobile#KDDI', 'SJIS-Mobile#SOFTBANK'] as $E) {
  echo $E, ": ", json_encode(mb_encoding_aliases($E)), " ", mb_preferred_mime_name($E), "\n";
  foreach (["\xf9\x9f", "\xf3\x7e", "\xf7\xb0", "\x82\xa0", "\x81", "\x80A", "\x1b\$Ga\x0f", "\x1b\$G!\x0f", "\x1b\$Ez"] as $s) {
    echo bin2hex($s), ": conv=", bin2hex(mb_convert_encoding($s, 'UTF-8', $E)), " len=", mb_strlen($s, $E), " check=", var_export(mb_check_encoding($s, $E), true), " sub=", bin2hex(mb_substr($s, 1, 1, $E)), " ord=", t(fn() => mb_ord($s, $E)), "\n";
  }
  foreach ([[0x23, 0x20E3], [0x31, 0x20E3], [0x31, 0x41], [0x31], [$RI('J'), $RI('P')], [$RI('J'), 0x41], [$RI('A'), $RI('B')], [0x1F600], [0xA9, 0xAE], [0xE000]] as $v) echo json_encode($v), " => ", bin2hex(mb_convert_encoding($u($v), $E, 'UTF-8')), "\n";
  mb_substitute_character('long');
  echo "long: ", bin2hex(mb_convert_encoding($u([0x1F600, 0x41, 0x1F601]), $E, 'UTF-8')), " ", md5(mb_convert_encoding(str_repeat("a", 126) . $u([0x1F600, 0x1F600]) . str_repeat("b", 200), $E, 'UTF-8')), "\n";
  mb_substitute_character(0x3F);
  $o = ''; for ($a = 0x80; $a < 0x100; $a++) for ($b = 0; $b < 0x100; $b++) { $s = chr($a) . chr($b); $o .= bin2hex(mb_convert_encoding($s . 'A', 'UTF-8', $E)) . mb_strlen($s, $E) . (mb_check_encoding($s, $E) ? 'T' : 'F') . ','; } echo "pairs: ", md5($o), "\n";
  $o = ''; foreach ([[0, 0xFFFF], [0x1F000, 0x1FFFF], [0xFE000, 0xFEFFF]] as [$lo, $hi]) for ($cp = $lo; $cp <= $hi; $cp++) { if ($cp < 0xD800 || $cp > 0xDFFF) $o .= bin2hex(mb_convert_encoding(mb_chr($cp) . 'x', $E, 'UTF-8')) . ','; } echo "encode: ", md5($o), "\n";
  mt_srand(75); $pool = ["A", "1", "#", " ", "\x82\xa0", "\x81", "\x80", "\xa1", "\x1b\$Ga", "\x0f", "\xf9\x9f", "\xf3\x7e", "\xf7\xb0", "\xf9\x40"]; $o = '';
  for ($k = 0; $k < 1500; $k++) { $s = ''; $n = mt_rand(1, 6); for ($i = 0; $i < $n; $i++) $s .= $pool[mt_rand(0, count($pool) - 1)];
    $o .= bin2hex($s) . ':' . bin2hex(mb_convert_encoding($s, 'UTF-8', $E)) . '/' . mb_strlen($s, $E) . '/' . bin2hex(mb_substr($s, 1, 2, $E)) . '/' . bin2hex(mb_strcut($s, 1, 4, $E)) . '/' . t(fn() => mb_strimwidth($s, 0, 4, ".", $E)) . '/' . var_export(mb_check_encoding($s, $E), true) . "\n"; }
  echo "fuzz: ", md5($o), "\n";
  mt_srand(76); $cps = [0x23, 0x30, 0x31, 0x20E3, 0x41, $RI('J'), $RI('P'), $RI('U'), $RI('S'), 0x1F600, 0xA9, 0x3042]; $o = '';
  for ($k = 0; $k < 1500; $k++) { $v = []; $n = mt_rand(1, 7); for ($i = 0; $i < $n; $i++) $v[] = $cps[mt_rand(0, count($cps) - 1)]; $x = $u($v);
    $o .= bin2hex(mb_convert_encoding($x, $E, 'UTF-8')) . '/' . str_replace("\r\n", "|", mb_encode_mimeheader("abc " . $x . $x . $x, $E, "Q", "\r\n", 30)) . "\n"; }
  echo "encode fuzz: ", md5($o), "\n";
}
$l = mb_list_encodings(); $i = array_search('SJIS-Mobile#DOCOMO', $l); echo implode(", ", array_slice($l, $i - 1, 5)), "\n";
--EXPECT--
SJIS-Mobile#DOCOMO: ["SJIS-DOCOMO","shift_jis-imode","x-sjis-emoji-docomo"] Shift_JIS
f99f: conv=e29ca8 len=1 check=true sub= ord=10024
f37e: conv=ee89b2 len=1 check=true sub= ord=57970
f7b0: conv=ee9693 len=1 check=true sub= ord=58771
82a0: conv=e38182 len=1 check=true sub= ord=12354
81: conv=3f len=1 check=false sub= ord=false
8041: conv=3f41 len=2 check=false sub=41 ord=false
1b2447610f: conv=1b2447610f len=5 check=true sub=24 ord=27
1b2447210f: conv=1b2447210f len=5 check=true sub=24 ord=27
1b24457a: conv=1b24457a len=4 check=true sub=24 ord=27
[35,8419] => f985
[49,8419] => f987
[49,65] => 3141
[49] => 31
[127471,127477] => 3f3f
[127471,65] => 3f41
[127462,127463] => 3f3f
[128512] => 3f
[169,174] => f9d6f9db
[57344] => f040
long: 552b3146363041f9f8 a0712ea50d2ce88c33e2302425cc705c
pairs: 60c173d18533191db9ef58d581fc1106
encode: c03476ac181f8691ea3c9afcf1583afb
fuzz: 8ae0614dba71cbeb66df91649ed00275
encode fuzz: 2469078ed56924a9294a69442fafee4e
SJIS-Mobile#KDDI: ["SJIS-KDDI","shift_jis-kddi","x-sjis-emoji-kddi"] Shift_JIS
f99f: conv=ee9bba len=1 check=true sub= ord=59130
f37e: conv=e29ca8 len=1 check=true sub= ord=10024
f7b0: conv=f09f93a5 len=1 check=true sub= ord=128229
82a0: conv=e38182 len=1 check=true sub= ord=12354
81: conv=3f len=1 check=false sub= ord=false
8041: conv=3f41 len=2 check=false sub=41 ord=false
1b2447610f: conv=1b2447610f len=5 check=true sub=24 ord=27
1b2447210f: conv=1b2447210f len=5 check=true sub=24 ord=27
1b24457a: conv=1b24457a len=4 check=true sub=24 ord=27
[35,8419] => f489
[49,8419] => f6fb
[49,65] => 3141
[49] => 31
[127471,127477] => f6a5
[127471,65] => 3f41
[127462,127463] => 3f3f
[128512] => 3f
[169,174] => f774f775
[57344] => f040
long: 552b3146363041f485 a0712ea50d2ce88c33e2302425cc705c
pairs: a481b2bedb2cab8aed2c07b4d4e638f4
encode: bed44a95930093b83278cc7c996df936
fuzz: 6a55add39379b6dbdd11891e9f113d05
encode fuzz: 0fd662565971e6ffaa60ff0de088172f
SJIS-Mobile#SOFTBANK: ["SJIS-SOFTBANK","shift_jis-softbank","x-sjis-emoji-softbank"] Shift_JIS
f99f: conv=ee9bba len=1 check=true sub= ord=59130
f37e: conv=ee89b2 len=1 check=true sub= ord=57970
f7b0: conv=23e283a3 len=2 check=true sub=3f ord=35
82a0: conv=e38182 len=1 check=true sub= ord=12354
81: conv=3f len=1 check=false sub= ord=false
8041: conv=3f41 len=2 check=false sub=41 ord=false
1b2447610f: conv=f09f8eb7 len=1 check=true sub= ord=127927
1b2447210f: conv=3f0f len=2 check=false sub=0f ord=false
1b24457a: conv=f09f9a8c len=1 check=true sub= ord=128652
[35,8419] => f7b0
[49,8419] => f7bc
[49,65] => 3141
[49] => 31
[127471,127477] => fbab
[127471,65] => 3f41
[127462,127463] => 3f3f
[128512] => 3f
[169,174] => f7eef7ef
[57344] => f040
long: 552b3146363041fb44 a0712ea50d2ce88c33e2302425cc705c
pairs: e84e25716dccc86de52d39d975454bbf
encode: 10524170299d6e043e4d9e168b2d2ed1
fuzz: 4978081ef2c901171f7d03e134683862
encode fuzz: cc11a4eae44bfe7eb2c0d35135bad878
EUC-JP-2004, SJIS-Mobile#DOCOMO, SJIS-Mobile#KDDI, SJIS-Mobile#SOFTBANK, SJIS-mac
