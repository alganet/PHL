--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mbstring's CP50220, CP50221 and CP50222 decode, encode, cut and name as php's do
--FILE--
<?php
/* mbstring's CP5022x are Microsoft's ISO-2022 CP932: JIS X 0208 with NEC's row
 * 13, both copies of the IBM extensions and the private-use rows past row 94
 * (leads up to 0x97), read without CP932's fullwidth readings, and JIS X 0212
 * read but never written. CP50221 writes katakana behind `ESC ( I`, CP50222
 * behind Shift Out, CP50220 turns them into fullwidth katakana first (a voiced
 * mark glued on). mb_strcut() runs php's older byte filters; mb_ord() and
 * mb_chr() refuse them. */
function t($f) { try { $r = $f(); return is_string($r) ? bin2hex($r) : var_export($r, true); } catch (Throwable $e) { return get_class($e) . ': ' . $e->getMessage(); } }
foreach (['CP50220', 'CP50221', 'CP50222'] as $e) {
  echo $e, ": ", json_encode(mb_encoding_aliases($e)), " ", mb_preferred_mime_name($e), "\n";
  foreach (["\x1b\$B\x21\x41\x1b(B", "\x1b\$B\x2d\x21\x1b(B", "\x1b\$B\x79\x21\x1b(B", "\x1b\$B\x7f\x21\x1b(B", "\x1b\$B\x93\x21\x1b(B", "\x1b\$(D\x30\x21\x1b(B", "\x0e\x31\x0f", "\x1b(I\x31\x1b(B", "\x1b(J\\~", "\xb1", "\x1b", "\x1b\$Z", "\x1b\$B\x30", "\x80"] as $s) {
    echo bin2hex($s), ": conv=", bin2hex(mb_convert_encoding($s, 'UTF-8', $e)), " len=", mb_strlen($s, $e), " check=", var_export(mb_check_encoding($s, $e), true), " cut=", bin2hex(mb_strcut($s, 0, 6, $e)), "\n";
  }
  echo "out: ", bin2hex(mb_convert_encoding("a¥b‾c日本ｱｲｶﾞﾊﾟｳﾞ｡｢ﾞ丂①ⅰ纊\u{e000}\u{e757}é\u{1f600}x", $e, 'UTF-8')), "\n";
  $o = ''; for ($cp = 0x80; $cp < 0x10000; $cp++) { if ($cp < 0xD800 || $cp > 0xDFFF) $o .= bin2hex(mb_convert_encoding(mb_chr($cp), $e, 'UTF-8')) . ','; } echo "bmp: ", md5($o), "\n";
  mt_srand(11); $pool = ["\x1b\$B", "\x1b(B", "\x1b(J", "\x1b(I", "\x1b\$(D", "\x0e", "\x0f", "0!", "F|", "\x2d\x21", "\x7f\x21", "\x93\x21", "A", "\\", "\xb1", "\x80", "\x1b", "\x21\x41"]; $o = '';
  for ($k = 0; $k < 2000; $k++) { $s = ''; $n = mt_rand(0, 8); for ($i = 0; $i < $n; $i++) $s .= $pool[mt_rand(0, count($pool) - 1)];
    $a = mt_rand(-4, 12); $b = mt_rand(-2, 12);
    $o .= bin2hex($s) . ':' . bin2hex(mb_convert_encoding($s, 'UTF-8', $e)) . '/' . mb_strlen($s, $e) . '/' . var_export(mb_check_encoding($s, $e), true) . '/' . bin2hex(mb_convert_encoding($s, $e, $e)) . '/' . t(fn() => mb_substr($s, 1, 2, $e)) . '/' . t(fn() => mb_strcut($s, $a, $b, $e)) . '/' . t(fn() => mb_strimwidth($s, 0, $b, "..", $e)) . "\n"; }
  echo "fuzz: ", md5($o), "\n";
  echo str_replace("\r\n", "|", mb_encode_mimeheader("日本語のテキストです ｶﾀｶﾅﾞ ① テスト", $e, "B")), "\n";
  echo t(fn() => mb_ord("A", $e)), "\n";
}
foreach (['cp50220raw', 'JIS-ms'] as $n) echo $n, ": ", bin2hex(mb_convert_encoding("ｱ", $n, 'UTF-8')), "\n";
echo implode(", ", array_slice(mb_list_encodings(), -3)), "\n";
--EXPECT--
CP50220: ["cp50220raw","cp50220-raw","JIS-ms"] ISO-2022-JP
1b244221411b2842: conv=e3809c len=1 check=true cut=
1b24422d211b2842: conv=e291a0 len=1 check=true cut=
1b244279211b2842: conv=e7ba8a len=1 check=true cut=
1b24427f211b2842: conv=ee8080 len=1 check=true cut=
1b244293211b2842: conv=e285b0 len=1 check=true cut=
1b24284430211b2842: conv=e4b882 len=1 check=true cut=
0e310f: conv=efbdb1 len=1 check=true cut=
1b2849311b2842: conv=efbdb1 len=1 check=true cut=
1b284a5c7e: conv=c2a5e280be len=2 check=true cut=
b1: conv=efbdb1 len=1 check=true cut=
1b: conv=3f len=1 check=false cut=
1b245a: conv=3f245a len=3 check=false cut=3f245a
1b244230: conv=3f len=1 check=false cut=
80: conv=3f len=1 check=false cut=
out: 611b284a5c1b2842621b284a7e1b2842631b2442467c4b5c25222524252c2551257421232156212b1b28423f1b24422d217c7179217f21927e1b28423f3f78
bmp: 495b1463d940fa99f8ca36e925dfb61c
fuzz: a396562da6eab85fc9cad1a34bcd48b4
=?ISO-2022-JP?B?GyRCRnxLXDhsJE4lRiUtJTklSCRHJDkbKEIgGyRCJSslPyUrJUobKEI=?=| =?ISO-2022-JP?B?GyRCISsbKEIgGyRCLSEbKEIgGyRCJUYlOSVIGyhC?=
ValueError: mb_ord() does not support the "CP50220" encoding
CP50221: [] ISO-2022-JP
1b244221411b2842: conv=e3809c len=1 check=true cut=
1b24422d211b2842: conv=e291a0 len=1 check=true cut=
1b244279211b2842: conv=e7ba8a len=1 check=true cut=
1b24427f211b2842: conv=ee8080 len=1 check=true cut=
1b244293211b2842: conv=e285b0 len=1 check=true cut=
1b24284430211b2842: conv=e4b882 len=1 check=true cut=3f
0e310f: conv=efbdb1 len=1 check=true cut=
1b2849311b2842: conv=efbdb1 len=1 check=true cut=
1b284a5c7e: conv=c2a5e280be len=2 check=true cut=
b1: conv=efbdb1 len=1 check=true cut=
1b: conv=3f len=1 check=false cut=
1b245a: conv=3f245a len=3 check=false cut=3f245a
1b244230: conv=3f len=1 check=false cut=
80: conv=3f len=1 check=false cut=3f
out: 611b284a5c1b2842621b284a7e1b2842631b2442467c4b5c1b28493132365e4a5f335e21225e1b28423f1b24422d217c7179217f21927e1b28423f3f78
bmp: fb6419daa8618d5f4ea8762679a3a155
fuzz: 59b2f5b58602d5ee4ed21a275ee3be9f
=?ISO-2022-JP?B?GyRCRnxLXDhsJE4lRiUtJTklSCRHJDkbKEIgGyhJNkA2RV4bKEIg?=| =?ISO-2022-JP?B?GyRCLSEbKEIgGyRCJUYlOSVIGyhC?=
ValueError: mb_ord() does not support the "CP50221" encoding
CP50222: [] ISO-2022-JP
1b244221411b2842: conv=e3809c len=1 check=true cut=
1b24422d211b2842: conv=e291a0 len=1 check=true cut=
1b244279211b2842: conv=e7ba8a len=1 check=true cut=
1b24427f211b2842: conv=ee8080 len=1 check=true cut=
1b244293211b2842: conv=e285b0 len=1 check=true cut=
1b24284430211b2842: conv=e4b882 len=1 check=true cut=3f
0e310f: conv=efbdb1 len=1 check=true cut=0e310f
1b2849311b2842: conv=efbdb1 len=1 check=true cut=0e310f
1b284a5c7e: conv=c2a5e280be len=2 check=true cut=
b1: conv=efbdb1 len=1 check=true cut=
1b: conv=3f len=1 check=false cut=
1b245a: conv=3f245a len=3 check=false cut=3f245a
1b244230: conv=3f len=1 check=false cut=
80: conv=3f len=1 check=false cut=3f
out: 611b284a5c1b2842621b284a7e1b2842631b2442467c4b5c0e3132365e4a5f335e21225e0f3f1b24422d217c7179217f21927e1b28423f3f78
bmp: 2dcd796bf87bd3a7fed10fcda2cae06c
fuzz: d87d1fc5dfbc2e04c04c932844f5c008
=?ISO-2022-JP?B?GyRCRnxLXDhsJE4lRiUtJTklSCRHJDkbKEIgDjZANkVeDyA=?=| =?ISO-2022-JP?B?GyRCLSEbKEIgGyRCJUYlOSVIGyhC?=
ValueError: mb_ord() does not support the "CP50222" encoding
cp50220raw: 1b244225221b2842
JIS-ms: 1b244225221b2842
CP50220, CP50221, CP50222
