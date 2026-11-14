--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mbstring's EUC-JP-2004 and SJIS-2004 decode, encode, measure and name as php's do
--FILE--
<?php
/* mbstring's EUC-JP-2004 and SJIS-2004 are JIS X 0213: plane 1 and the 26
 * plane-2 rows in use, some cells past the BMP, and 25 cells that read TWO
 * characters -- a kana or IPA letter and a combining mark -- which are written
 * back as their cell when the mark follows the letter. php counts and slices
 * what it decodes, so such a cell is two characters to mb_strlen() and
 * mb_substr(); mb_str_split() and mb_strcut() go by lead bytes. */
function t($f) { try { $r = $f(); return is_string($r) ? bin2hex($r) : var_export($r, true); } catch (Throwable $e) { return get_class($e) . ': ' . $e->getMessage(); } }
foreach (['EUC-JP-2004', 'SJIS-2004'] as $e) {
  echo $e, ": ", json_encode(mb_encoding_aliases($e)), " ", mb_preferred_mime_name($e), "\n";
  foreach (["\xA4\xAB\xA4\xF7\xA4\xAB", "\x82\xA9\x82\xF5", "\x8F\xA1\xA1", "\xF0\x40", "\x5C\x7E", "\x8E\xB1", "\xB1", "\xA1", "\x80\x41", "\xFF\x41"] as $s) {
    echo bin2hex($s), ": conv=", bin2hex(mb_convert_encoding($s, 'UTF-8', $e)), " len=", mb_strlen($s, $e), " check=", var_export(mb_check_encoding($s, $e), true), " sub=", bin2hex(mb_substr($s, 1, 2, $e)), " split=", implode('.', array_map('bin2hex', mb_str_split($s, 1, $e))), "\n";
  }
  foreach (["か\u{309a}", "か", "か\u{3099}", "\u{2e9}\u{2e5}", "\u{254}\u{301}", "\u{254}\u{300}", "\u{254}", "\\~¥‾", "\u{20089}", "ｱ"] as $u) echo json_encode($u), " => ", bin2hex(mb_convert_encoding($u, $e, 'UTF-8')), "\n";
  $o = ''; for ($a = 0x80; $a < 0x100; $a++) for ($b = 0; $b < 0x100; $b++) { $s = chr($a) . chr($b); $o .= bin2hex(mb_convert_encoding($s . 'A', 'UTF-8', $e)) . mb_strlen($s, $e) . (mb_check_encoding($s, $e) ? 'T' : 'F') . ','; } echo "pairs: ", md5($o), "\n";
  $o = ''; foreach ([[0x80, 0xFFFF], [0x20000, 0x2FFFF]] as [$lo, $hi]) for ($cp = $lo; $cp <= $hi; $cp++) { if ($cp < 0xD800 || $cp > 0xDFFF) $o .= bin2hex(mb_convert_encoding(mb_chr($cp), $e, 'UTF-8')) . ','; } echo "encode: ", md5($o), "\n";
  mt_srand(14); $pool = ["\xA4\xAB", "\xA4\xF7", "\x82\xA9", "\x82\xF5", "\x8F\xA1\xA1", "\xF0\x40", "\xA1", "\x8E\xB1", "\x80", "A", "\\"]; $o = '';
  for ($k = 0; $k < 2000; $k++) { $s = ''; $n = mt_rand(0, 6); for ($i = 0; $i < $n; $i++) $s .= $pool[mt_rand(0, count($pool) - 1)];
    $o .= bin2hex($s) . ':' . bin2hex(mb_convert_encoding($s, 'UTF-8', $e)) . '/' . mb_strlen($s, $e) . '/' . bin2hex(mb_substr($s, 1, 2, $e)) . '/' . bin2hex(mb_strcut($s, 1, 3, $e)) . '/' . t(fn() => mb_ucfirst($s, $e)) . '/' . t(fn() => mb_strpos($s, "A", 0, $e)) . '/' . mb_strwidth($s, $e) . "\n"; }
  echo "fuzz: ", md5($o), "\n";
  echo mb_encode_mimeheader("か\u{309a}テスト", $e, "B"), "\n";
}
$l = mb_list_encodings(); echo var_export(in_array('EUC-JP-2004', $l), true), " ", var_export(in_array('SJIS-2004', $l), true), " ", var_export(array_search('SJIS-2004', $l) > array_search('EUC-JP-2004', $l), true), "\n";
--EXPECT--
EUC-JP-2004: ["EUC_JP-2004"] EUC-JP
a4aba4f7a4ab: conv=e3818be3818be3829ae3818b len=4 check=true sub=a4f7 split=a4ab.a4f7.a4ab
82a982f5: conv=3f3f3f len=3 check=false sub=3f3f split=82.a982.f5
8fa1a1: conv=f0a08289 len=1 check=true sub= split=8fa1a1
f040: conv=3f len=1 check=false sub= split=f040
5c7e: conv=5c7e len=2 check=true sub=7e split=5c.7e
8eb1: conv=efbdb1 len=1 check=true sub= split=8eb1
b1: conv=3f len=1 check=false sub= split=b1
a1: conv=3f len=1 check=false sub= split=a1
8041: conv=3f41 len=2 check=false sub=41 split=80.41
ff41: conv=3f41 len=2 check=false sub=41 split=ff.41
"\u304b\u309a" => a4f7
"\u304b" => a4ab
"\u304b\u3099" => a4ab3f
"\u02e9\u02e5" => abe5
"\u0254\u0301" => abc9
"\u0254\u0300" => abc8
"\u0254" => abb8
"\\~\u00a5\u203e" => 5c7e5c7e
"\ud840\udc89" => 8fa1a1
"\uff71" => 8eb1
pairs: d57b50ea3b555cc11e726f712f07323d
encode: 66c30521d044a149f2f7a4329d6fb0ae
fuzz: 116104eac880ce8f030da5d5e4648679
=?EUC-JP?B?pPelxqW5pcg=?=
SJIS-2004: ["SJIS2004","Shift_JIS-2004"] Shift_JIS
a4aba4f7a4ab: conv=efbda4efbdabefbda4e7b3abefbdab len=5 check=true sub=aba4 split=a4.ab.a4.f7a4.ab
82a982f5: conv=e3818be3818be3829a len=3 check=true sub=82f5 split=82a9.82f5
8fa1a1: conv=e58d87efbda1 len=2 check=true sub=a1 split=8fa1.a1
f040: conv=f0a08289 len=1 check=true sub= split=f040
5c7e: conv=c2a5e280be len=2 check=true sub=7e split=5c.7e
8eb1: conv=e7abba len=1 check=true sub= split=8eb1
b1: conv=efbdb1 len=1 check=true sub= split=b1
a1: conv=efbda1 len=1 check=true sub= split=a1
8041: conv=3f41 len=2 check=false sub=41 split=80.41
ff41: conv=3f41 len=2 check=false sub=41 split=ff.41
"\u304b\u309a" => 82f5
"\u304b" => 82a9
"\u304b\u3099" => 82a93f
"\u02e9\u02e5" => 8685
"\u0254\u0301" => 8668
"\u0254\u0300" => 8667
"\u0254" => 8657
"\\~\u00a5\u203e" => 5c7e5c7e
"\ud840\udc89" => f040
"\uff71" => b1
pairs: 2ad4114151e236cb60b691fae442afe9
encode: d6fbb4907ae3cba9953362ab99223b16
fuzz: a9d3dfd561be971720478b8d66455f06
=?Shift_JIS?B?gvWDZYNYg2c=?=
true true true
