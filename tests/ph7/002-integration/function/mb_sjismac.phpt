--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mbstring's SJIS-mac decodes, encodes, measures and names as php's does
--FILE--
<?php
/* SJIS-mac (MacJapanese) is Shift_JIS with Apple's rows: one cell can read up
 * to five characters -- a private-use transcoding hint and the sequence it
 * introduces, or a character and a private-use suffix -- and php's writer puts
 * them back into the cell only when the whole sequence follows, else writes an
 * error for each character it had matched. mb_strlen() counts characters, so a
 * hint cell is five; mb_substr() and mb_strimwidth() write back through the
 * same matcher, and mb_encode_mimeheader() keeps a sequence whole across the
 * chunks it measures a line with. */
function t($f) { try { $r = $f(); return is_string($r) ? bin2hex($r) : var_export($r, true); } catch (Throwable $e) { return get_class($e) . ': ' . $e->getMessage(); } }
$E = 'SJIS-mac';
$u = fn($a) => implode('', array_map(fn($c) => mb_chr($c, 'UTF-8'), $a));
echo json_encode(mb_encoding_aliases($E)), " ", mb_preferred_mime_name($E), "\n";
foreach (["\x85\xab", "\xff", "\x80\\", "\xfd\xfe", "\x81\x3f", "\x81", "\xee\x40", "\x82\xa0\xb1", "\x86\xd6", "\xeb\x40"] as $s) {
  echo bin2hex($s), ": conv=", bin2hex(mb_convert_encoding($s, 'UTF-8', $E)), " len=", mb_strlen($s, $E), " check=", var_export(mb_check_encoding($s, $E), true), " sub=", bin2hex(mb_substr($s, 1, 2, $E)), " split=", implode('.', array_map('bin2hex', mb_str_split($s, 1, $E))), "\n";
}
foreach ([[0xF862, 0x58, 0x49, 0x49, 0x49], [0xF862, 0x58, 0x49, 0x49], [0xF862, 0x58, 0x49, 0x41], [0xF862, 0x41], [0x2026, 0xF87F], [0x2026], [0x21E6, 0xF87A], [0x21E6, 0x41], [0x5C, 0xA5, 0xA9, 0x2122], [0x2460]] as $a) echo json_encode($a), " => ", bin2hex(mb_convert_encoding($u($a), $E, 'UTF-8')), "\n";
mb_substitute_character('long');
echo bin2hex(mb_convert_encoding($u([0xF862, 0x58, 0x49, 0x41, 0xF860]), $E, 'UTF-8')), "\n";
mb_substitute_character(0x3F);
$o = ''; for ($a = 0x80; $a < 0x100; $a++) for ($b = 0; $b < 0x100; $b++) { $s = chr($a) . chr($b); $o .= bin2hex(mb_convert_encoding($s . 'A', 'UTF-8', $E)) . mb_strlen($s, $E) . (mb_check_encoding($s, $E) ? 'T' : 'F') . ','; } echo "pairs: ", md5($o), "\n";
$o = ''; for ($cp = 0; $cp <= 0xFFFF; $cp++) { if ($cp < 0xD800 || $cp > 0xDFFF) $o .= bin2hex(mb_convert_encoding(mb_chr($cp) . 'x', $E, 'UTF-8')) . ','; } echo "encode: ", md5($o), "\n";
mt_srand(72); $pool = ["\x85\xab", "\x85\x40", "\xff", "\xfd", "\x80", "\\", "\x81", "\xee", "\x82\xa0", "\xa1", "A", " ", "\x86\xd6", "\xeb\x40"]; $o = '';
for ($k = 0; $k < 2000; $k++) { $s = ''; $n = mt_rand(1, 6); for ($i = 0; $i < $n; $i++) $s .= $pool[mt_rand(0, count($pool) - 1)];
  $o .= bin2hex($s) . ':' . bin2hex(mb_convert_encoding($s, 'UTF-8', $E)) . '/' . mb_strlen($s, $E) . '/' . bin2hex(mb_substr($s, 1, 2, $E)) . '/' . bin2hex(mb_strcut($s, 1, 4, $E)) . '/' . t(fn() => mb_strimwidth($s, 0, 4, ".", $E)) . '/' . t(fn() => mb_strpos($s, "A", 0, $E)) . '/' . mb_strwidth($s, $E) . "\n"; }
echo "fuzz: ", md5($o), "\n";
mt_srand(73); $cps = [0xF860, 0xF861, 0xF862, 0x2026, 0xF87F, 0xF87A, 0x20DD, 0x58, 0x49, 0x41, 0x2460, 0x21E6, 0x31, 0x2E]; $o = '';
for ($k = 0; $k < 2000; $k++) { $v = []; $n = mt_rand(1, 8); for ($i = 0; $i < $n; $i++) $v[] = $cps[mt_rand(0, count($cps) - 1)]; $x = $u($v);
  $o .= bin2hex(mb_convert_encoding($x, $E, 'UTF-8')) . '/' . str_replace("\r\n", "|", mb_encode_mimeheader("abc " . $x . $x . $x, $E, "Q", "\r\n", 30)) . "\n"; }
echo "encode fuzz: ", md5($o), "\n";
echo t(fn() => mb_chr(0x2460, $E)), " ", t(fn() => mb_chr(0xF860, $E)), " ", t(fn() => mb_ord("\x85\xab", $E)), "\n";
echo var_export(mb_detect_encoding("\x85\xab\x82\xa0", ['ASCII', 'UTF-8', $E], true), true), "\n";
$l = mb_list_encodings(); echo $l[array_search($E, $l) + 1], "\n";
--EXPECT--
["MacJapanese","x-Mac-Japanese"] Shift_JIS
85ab: conv=efa1a258494949 len=5 check=true sub=5849 split=85ab
ff: conv=e280a6efa1bf len=2 check=true sub=3f split=ff
805c: conv=5cc2a5 len=2 check=true sub=5c split=80.5c
fdfe: conv=c2a9e284a2 len=2 check=true sub=fe split=fd.fe
813f: conv=3f len=1 check=false sub= split=813f
81: conv=3f len=1 check=false sub= split=81
ee40: conv=3f40 len=2 check=false sub=40 split=ee.40
82a0b1: conv=e38182efbdb1 len=2 check=true sub=b1 split=82a0.b1
86d6: conv=e287a9efa1ba len=2 check=true sub=3f split=86d6
eb40: conv=3f len=1 check=false sub= split=eb40
[63586,88,73,73,73] => 85ab
[63586,88,73,73] => 3f3f3f3f
[63586,88,73,65] => 3f3f3f3f
[63586,65] => 3f41
[8230,63615] => ff
[8230] => 8163
[8678,63610] => 86d4
[8678,65] => 86d041
[92,165,169,8482] => 805cfdfe
[9312] => 8540
552b46383632552b3538552b3439552b3431552b46383630
pairs: 70fc1fe988d111484fd13ec01accaa23
encode: 913be448239dac1c1df9554418822917
fuzz: 4a1fd81d58692f1e3e63e02a2c53939e
encode fuzz: f0297e65267499ab9f1769debe195f83
8540 false 63586
'SJIS-mac'
SJIS-2004
