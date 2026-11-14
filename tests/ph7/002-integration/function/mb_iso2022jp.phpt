--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mbstring's ISO-2022-JP and JIS decode, encode, cut and name as php's do
--FILE--
<?php
/* mbstring's ISO-2022-JP and JIS read the same bytes: escapes to ASCII, JIS X
 * 0201's Roman and katakana halves and JIS X 0208/0212, Shift Out/In for the
 * katakana, a GR byte 0xA1..0xDF as one in any state; an escape the decoder
 * does not know is an error and its bytes are read again. ISO-2022-JP writes
 * ASCII, the yen sign in the Roman half and JIS X 0208; JIS also writes
 * katakana, JIS X 0212 and the overline. mb_check_encoding() is stricter than
 * the decoder; mb_strcut() runs php's older byte filters; every other function
 * decodes whole and writes each piece back closed. */
function t($f) { try { $r = $f(); return is_string($r) ? bin2hex($r) : var_export($r, true); } catch (Throwable $e) { return get_class($e) . ': ' . $e->getMessage(); } }
foreach (['ISO-2022-JP', 'JIS'] as $e) {
  echo $e, ": ", json_encode(mb_encoding_aliases($e)), " ", mb_preferred_mime_name($e), "\n";
  foreach (["\x1b\$B\x46\x7c\x4b\x5c\x1b(B", "a\x1b(J\\~\x1b(B", "\x1b(I\x31\x1b(B", "\x0e\x31\x0f", "\xb1", "\x1b\$(D\x30\x21\x1b(B", "\x1b\$@0!\x1b(B",
            "\x1b", "\x1b\$", "\x1b\$(Z", "\x1b(Z", "\x1bZ", "\x1b\$B\x30", "\x1b\$B\x30\x0a\x1b(B", "\x1b\$B0!", "\x80"] as $s) {
    echo bin2hex($s), ": conv=", bin2hex(mb_convert_encoding($s, 'UTF-8', $e)), " len=", mb_strlen($s, $e), " check=", var_export(mb_check_encoding($s, $e), true), " cut=", bin2hex(mb_strcut($s, 0, 6, $e)), "\n";
  }
  echo "out: ", bin2hex(mb_convert_encoding("a¥b‾c日本ｱｲ丂é\u{1f600}", $e, 'UTF-8')), "\n";
  $o = ''; for ($cp = 0x80; $cp < 0x10000; $cp++) { if ($cp < 0xD800 || $cp > 0xDFFF) $o .= bin2hex(mb_convert_encoding(mb_chr($cp), $e, 'UTF-8')) . ','; } echo "bmp: ", md5($o), "\n";
  mt_srand(6); $pool = ["\x1b\$B", "\x1b(B", "\x1b(J", "\x1b(I", "\x1b\$(D", "\x0e", "\x0f", "0!", "F|", "A", "\\", "\xb1", "\x80", "\x1b", " "]; $o = '';
  for ($k = 0; $k < 2000; $k++) { $s = ''; $n = mt_rand(0, 8); for ($i = 0; $i < $n; $i++) $s .= $pool[mt_rand(0, count($pool) - 1)];
    $a = mt_rand(-4, 12); $b = mt_rand(-2, 12);
    $o .= bin2hex($s) . ':' . bin2hex(mb_convert_encoding($s, 'UTF-8', $e)) . '/' . mb_strlen($s, $e) . '/' . var_export(mb_check_encoding($s, $e), true) . '/' . t(fn() => mb_substr($s, 1, 2, $e)) . '/' . t(fn() => mb_strcut($s, $a, $b, $e)) . '/' . t(fn() => mb_str_pad($s, 6, "\x1b\$B0!\x1b(B", STR_PAD_BOTH, $e)) . '/' . t(fn() => mb_strimwidth($s, 0, $b, "..", $e)) . '/' . t(fn() => mb_ucfirst($s, $e)) . '/' . t(fn() => mb_strpos($s, "A", 0, $e)) . '/' . t(fn() => implode(',', mb_str_split($s, 2, $e))) . "\n"; }
  echo "fuzz: ", md5($o), "\n";
  echo mb_encode_mimeheader("日本語のテキストです abc", $e, "B"), "\n";
  echo t(fn() => mb_ord("\x1b\$B0!\x1b(B", $e)), " ", t(fn() => mb_chr(0x65E5, $e)), "\n";
}
echo mb_decode_mimeheader("=?ISO-2022-JP?B?GyRCRnxLXBsoQg==?= =?UTF-7?Q?+ZeVnLA-?="), "\n";
mb_language('Japanese'); echo mb_encode_mimeheader("日本語"), "\n";
var_dump(mb_detect_encoding("\x1b\$B\x46\x7c\x1b(B", ['ASCII', 'JIS', 'UTF-8', 'EUC-JP', 'SJIS'], true));
$l = mb_list_encodings(); $k = array_search("JIS", $l); echo implode(", ", array_slice($l, $k, 2)), "\n";
--EXPECT--
ISO-2022-JP: [] ISO-2022-JP
1b2442467c4b5c1b2842: conv=e697a5e69cac len=2 check=true cut=
611b284a5c7e1b2842: conv=61c2a5e280be len=3 check=true cut=61
1b2849311b2842: conv=efbdb1 len=1 check=false cut=
0e310f: conv=efbdb1 len=1 check=false cut=
b1: conv=efbdb1 len=1 check=false cut=
1b24284430211b2842: conv=e4b882 len=1 check=false cut=
1b244030211b2842: conv=e4ba9c len=1 check=true cut=
1b: conv=3f len=1 check=false cut=
1b24: conv=3f len=1 check=false cut=
1b24285a: conv=3f24285a len=4 check=false cut=24285a
1b285a: conv=3f285a len=3 check=false cut=285a
1b5a: conv=3f5a len=2 check=false cut=5a
1b244230: conv=3f len=1 check=false cut=
1b2442300a1b2842: conv=3f len=1 check=false cut=
1b24423021: conv=e4ba9c len=1 check=false cut=
80: conv=3f len=1 check=false cut=
out: 611b284a5c1b2842621b244221311b2842631b2442467c4b5c1b28423f3f3f3f3f
bmp: 699c04ad6681a613aa232f0747a0a20d
fuzz: 2c27cfddbdcc95f0aa25cb812815f36f
=?ISO-2022-JP?B?GyRCRnxLXDhsJE4lRiUtJTklSCRHJDkbKEIgYWJj?=
ValueError: mb_ord() does not support the "ISO-2022-JP" encoding ValueError: mb_chr() does not support the "ISO-2022-JP" encoding
JIS: [] ISO-2022-JP
1b2442467c4b5c1b2842: conv=e697a5e69cac len=2 check=true cut=
611b284a5c7e1b2842: conv=61c2a5e280be len=3 check=true cut=61
1b2849311b2842: conv=efbdb1 len=1 check=true cut=
0e310f: conv=efbdb1 len=1 check=true cut=
b1: conv=efbdb1 len=1 check=true cut=
1b24284430211b2842: conv=e4b882 len=1 check=true cut=
1b244030211b2842: conv=e4ba9c len=1 check=true cut=
1b: conv=3f len=1 check=false cut=
1b24: conv=3f len=1 check=false cut=
1b24285a: conv=3f24285a len=4 check=false cut=3f24285a
1b285a: conv=3f285a len=3 check=false cut=3f285a
1b5a: conv=3f5a len=2 check=false cut=3f5a
1b244230: conv=3f len=1 check=false cut=
1b2442300a1b2842: conv=3f len=1 check=false cut=3f
1b24423021: conv=e4ba9c len=1 check=false cut=
80: conv=3f len=1 check=false cut=3f
out: 611b284a5c1b2842621b284a7e1b2842631b2442467c4b5c1b284931321b24284430212b311b28423f
bmp: 75e9643ab66f21ae30662feb036464fe
fuzz: 7cf11ce0838e2626b0e382dad7e4cfa4
=?ISO-2022-JP?B?GyRCRnxLXDhsJE4lRiUtJTklSCRHJDkbKEIgYWJj?=
ValueError: mb_ord() does not support the "JIS" encoding ValueError: mb_chr() does not support the "JIS" encoding
日本日本
=?ISO-2022-JP?B?GyRCRnxLXDhsGyhC?=
string(3) "JIS"
JIS, ISO-2022-JP
