--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mbstring's ISO-2022-JP-MS decodes, encodes, cuts and names as php's does
--FILE--
<?php
/* mbstring's ISO-2022-JP-MS is the ISO-2022 form of CP932: JIS X 0208 read as
 * CP51932 reads it (NEC's row 13 and NEC's copy of the IBM extensions with
 * it), katakana behind `ESC ( I`, and the private-use area behind
 * `ESC $ ( ?` -- no JIS X 0212. An unknown escape is an error that ends what
 * it read; it has no check of its own, so valid is what decodes cleanly, and
 * mb_ord()/mb_chr() refuse it as they refuse ISO-2022-JP. */
function t($f) { try { $r = $f(); return is_string($r) ? bin2hex($r) : var_export($r, true); } catch (Throwable $e) { return get_class($e) . ': ' . $e->getMessage(); } }
$e = 'ISO-2022-JP-MS';
echo json_encode(mb_encoding_aliases($e)), " ", mb_preferred_mime_name($e), "\n";
foreach (["\x1b\$B\x46\x7c\x1b(B", "\x1b\$B\x2d\x21\x1b(B", "\x1b\$B\x79\x21\x1b(B", "\x1b\$(?\x21\x21\x1b(B", "\x1b\$(?\x35\x21\x1b(B", "\x1b(I\x31\x1b(B", "\xb1", "\x1b(J\\~",
          "\x1b\$(D\x30\x21", "\x1b", "\x1b\$", "\x1bZZ", "\x1b\$B\x46", "\x0e\x31", "\x80"] as $s) {
  echo bin2hex($s), ": conv=", bin2hex(mb_convert_encoding($s, 'UTF-8', $e)), " len=", mb_strlen($s, $e), " check=", var_export(mb_check_encoding($s, $e), true), " cut=", bin2hex(mb_strcut($s, 0, 7, $e)), "\n";
}
echo "out: ", bin2hex(mb_convert_encoding("a¥b‾c日本ｱｲ丂①ⅰ纊\u{e000}\u{e757}\u{e758}é\u{1f600}", $e, 'UTF-8')), "\n";
$o = ''; for ($cp = 0x80; $cp < 0x10000; $cp++) { if ($cp < 0xD800 || $cp > 0xDFFF) $o .= bin2hex(mb_convert_encoding(mb_chr($cp), $e, 'UTF-8')) . ','; } echo "bmp: ", md5($o), "\n";
mt_srand(10); $pool = ["\x1b\$B", "\x1b(B", "\x1b(J", "\x1b(I", "\x1b\$(?", "\x1b\$(D", "\x0e", "0!", "F|", "\x2d\x21", "\x79\x21", "A", "\xb1", "\x80", "\x1b", "\x1b\$"]; $o = '';
for ($k = 0; $k < 2000; $k++) { $s = ''; $n = mt_rand(0, 8); for ($i = 0; $i < $n; $i++) $s .= $pool[mt_rand(0, count($pool) - 1)];
  $a = mt_rand(-4, 12); $b = mt_rand(-2, 12);
  $o .= bin2hex($s) . ':' . bin2hex(mb_convert_encoding($s, 'UTF-8', $e)) . '/' . mb_strlen($s, $e) . '/' . var_export(mb_check_encoding($s, $e), true) . '/' . t(fn() => mb_substr($s, 1, 2, $e)) . '/' . t(fn() => mb_strcut($s, $a, $b, $e)) . '/' . t(fn() => mb_str_pad($s, 6, "x", STR_PAD_BOTH, $e)) . '/' . t(fn() => mb_strimwidth($s, 0, $b, "..", $e)) . '/' . t(fn() => implode(',', mb_str_split($s, 2, $e))) . "\n"; }
echo "fuzz: ", md5($o), "\n";
echo str_replace("\r\n", "|", mb_encode_mimeheader("日本語のテキストです ｶﾀｶﾅ ① テスト 日本語のテキストです テスト", $e, "B")), "\n";
echo t(fn() => mb_ord("\x1b\$B0!\x1b(B", $e)), " ", t(fn() => mb_chr(0x41, $e)), "\n";
$l = mb_list_encodings(); $k = array_search($e, $l); echo implode(", ", array_slice($l, $k - 1, 3)), "\n";
--EXPECT--
["ISO2022JPMS"] ISO-2022-JP
1b2442467c1b2842: conv=e697a5 len=1 check=true cut=
1b24422d211b2842: conv=e291a0 len=1 check=true cut=
1b244279211b2842: conv=e7ba8a len=1 check=true cut=
1b24283f21211b2842: conv=ee8080 len=1 check=true cut=
1b24283f35211b2842: conv=3f len=1 check=false cut=3f
1b2849311b2842: conv=efbdb1 len=1 check=true cut=1b2849311b2842
b1: conv=efbdb1 len=1 check=true cut=
1b284a5c7e: conv=5c7e len=2 check=true cut=5c7e
1b2428443021: conv=3f3021 len=3 check=false cut=3f3021
1b: conv=3f len=1 check=false cut=
1b24: conv=3f len=1 check=false cut=
1b5a5a: conv=3f5a len=2 check=false cut=3f5a
1b244246: conv=3f len=1 check=false cut=
0e31: conv=0e31 len=2 check=true cut=0e31
80: conv=3f len=1 check=false cut=3f
out: 611b2442216f1b2842621b244221311b2842631b2442467c4b5c1b284931321b28423f1b24422d217c7179211b24283f2121347e1b28423f3f3f
bmp: 4063d57c758b22e25b7d18023e162ce6
fuzz: 6e9039bdfc15d77250fc83919538b5bb
=?ISO-2022-JP?B?GyRCRnxLXDhsJE4lRiUtJTklSCRHJDkbKEIgGyhJNkA2RRsoQiA=?=| =?ISO-2022-JP?B?GyRCLSEbKEIgGyRCJUYlOSVIGyhCIBskQkZ8S1w4bCROJUYlLSU5GyhC?=| =?ISO-2022-JP?B?GyRCJUgkRyQ5GyhCIBskQiVGJTklSBsoQg==?=
ValueError: mb_ord() does not support the "ISO-2022-JP-MS" encoding ValueError: mb_chr() does not support the "ISO-2022-JP-MS" encoding
ISO-2022-JP, ISO-2022-JP-MS, GB18030
