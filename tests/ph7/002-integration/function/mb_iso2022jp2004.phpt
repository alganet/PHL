--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mbstring's ISO-2022-JP-2004 decodes, encodes, cuts and names as php's does
--FILE--
<?php
/* ISO-2022-JP-2004 is JIS X 0213 behind escapes: `ESC $ ( Q` for plane 1,
 * `ESC $ ( P` for plane 2, and `ESC $ B` JIS X 0208 read but never written.
 * A kana or IPA letter and the combining mark after it go into one cell, also
 * across the chunks mb_encode_mimeheader() measures a line with. mb_strcut()
 * runs php's older filters, whose writer has one state for both planes. */
function t($f) { try { $r = $f(); return is_string($r) ? bin2hex($r) : var_export($r, true); } catch (Throwable $e) { return get_class($e) . ': ' . $e->getMessage(); } }
$E = 'ISO-2022-JP-2004';
echo json_encode(mb_encoding_aliases($E)), " ", mb_preferred_mime_name($E), "\n";
foreach (["\e\$(Q\x24\x77\x24\x2b\e(B", "\e\$(P\x21\x21\e(B", "\e\$B\x30\x21\e(B", "\e\$(Q\x2c", "\e(J\x5c", "\e\$(X!!", "\e", "\e\$(", "\x80A", "\e\$(Q\x24\x0a"] as $s) {
  echo bin2hex($s), ": conv=", bin2hex(mb_convert_encoding($s, 'UTF-8', $E)), " len=", mb_strlen($s, $E), " check=", var_export(mb_check_encoding($s, $E), true), " sub=", bin2hex(mb_substr($s, 1, 1, $E)), " cut=", bin2hex(mb_strcut($s, 0, 8, $E)), "\n";
}
foreach (["か\u{309a}", "か", "\u{254}\u{301}", "\u{254}\u{300}", "\\~¥‾", "\u{20089}", "ｱ", "亜\u{20089}\u{4e02}", "\u{309a}か"] as $u) echo json_encode($u), " => ", bin2hex(mb_convert_encoding($u, $E, 'UTF-8')), "\n";
foreach (["\e\$B", "\e\$(Q", "\e\$(P"] as $esc) { $o = ''; for ($l = 0x21; $l <= 0x7E; $l++) for ($c = 0x20; $c <= 0x7F; $c++) { $s = $esc . chr($l) . chr($c); $o .= bin2hex(mb_convert_encoding($s . 'A', 'UTF-8', $E)) . mb_strlen($s, $E) . (mb_check_encoding($s, $E) ? 'T' : 'F') . ','; } echo bin2hex($esc), " cells: ", md5($o), "\n"; }
$o = ''; foreach ([[0x80, 0xFFFF], [0x20000, 0x2FFFF]] as [$lo, $hi]) for ($cp = $lo; $cp <= $hi; $cp++) { if ($cp < 0xD800 || $cp > 0xDFFF) $o .= bin2hex(mb_convert_encoding(mb_chr($cp), $E, 'UTF-8')) . ','; } echo "encode: ", md5($o), "\n";
mt_srand(71); $pool = ["\e\$B", "\e\$(Q", "\e\$(P", "\e(B", "\e(J", "\e\$", "\e", "\e\$(", "\x24\x2b", "\x24\x77", "\x30\x21", "\x2c\x21", "A", " ", "\x80", "\n"]; $o = '';
for ($k = 0; $k < 2000; $k++) { $s = ''; $n = mt_rand(1, 7); for ($i = 0; $i < $n; $i++) $s .= $pool[mt_rand(0, count($pool) - 1)];
  $o .= bin2hex($s) . ':' . bin2hex(mb_convert_encoding($s, 'UTF-8', $E)) . '/' . mb_strlen($s, $E) . '/' . bin2hex(mb_substr($s, 1, 2, $E)) . '/' . bin2hex(mb_strcut($s, 1, 6, $E)) . '/' . var_export(mb_check_encoding($s, $E), true) . '/' . t(fn() => mb_ucfirst($s, $E)) . '/' . mb_strwidth($s, $E) . "\n"; }
echo "fuzz: ", md5($o), "\n";
mt_srand(72); $cps = ["か", "\u{309a}", "\u{254}", "\u{301}", "亜", "\u{20089}", "A", "ｱ", "\u{4e02}"]; $o = '';
for ($k = 0; $k < 2000; $k++) { $u = ''; $n = mt_rand(1, 6); for ($i = 0; $i < $n; $i++) $u .= $cps[mt_rand(0, count($cps) - 1)]; $e = mb_convert_encoding($u, $E, 'UTF-8');
  $o .= bin2hex($e) . '/' . bin2hex(mb_strcut($e, mt_rand(0, 8), mt_rand(1, 14), $E)) . '/' . bin2hex(mb_substr($e, 1, 1, $E)) . "\n"; }
echo "encode fuzz: ", md5($o), "\n";
echo str_replace("\r\n", "|", mb_encode_mimeheader(str_repeat("か\u{309a}", 30), $E, "Q")), "\n";
echo bin2hex(mb_decode_mimeheader("=?ISO-2022-JP-2004?B?" . base64_encode("\e\$(Q\x24\x77\e(B") . "?=")), "\n";
echo t(fn() => mb_chr(0x304B, $E)), "\n", t(fn() => mb_ord("A", $E)), "\n";
echo var_export(mb_detect_encoding("\e\$(Q\x24\x2b\e(B", ['ISO-2022-JP', $E], true), true), "\n";
$l = mb_list_encodings(); echo $l[array_search($E, $l) - 1], "\n";
--EXPECT--
[] ISO-2022-JP-2004
1b2428512477242b1b2842: conv=e3818be3829ae3818b len=3 check=true sub=3f cut=
1b24285021211b2842: conv=f0a08289 len=1 check=true sub= cut=
1b244230211b2842: conv=e4ba9c len=1 check=true sub= cut=
1b2428512c: conv=3f len=1 check=false sub= cut=
1b284a5c: conv=3f5c len=2 check=false sub=5c cut=3f5c
1b2428582121: conv=3f2121 len=3 check=false sub=21 cut=3f2121
1b: conv=3f len=1 check=false sub= cut=
1b2428: conv=3f len=1 check=false sub= cut=
8041: conv=3f41 len=2 check=false sub=41 cut=3f41
1b242851240a: conv=3f len=1 check=false sub= cut=3f
"\u304b\u309a" => 1b24285124771b2842
"\u304b" => 1b242851242b1b2842
"\u0254\u0301" => 1b2428512b491b2842
"\u0254\u0300" => 1b2428512b481b2842
"\\~\u00a5\u203e" => 5c7e5c7e
"\ud840\udc89" => 1b24285021211b2842
"\uff71" => 3f
"\u4e9c\ud840\udc89\u4e02" => 1b24285130211b242850212121221b2842
"\u309a\u304b" => 3f1b242851242b1b2842
1b2442 cells: 4e06d72d402a6cb49f86b8a2685b80b6
1b242851 cells: 8f6ca7878dd3091d9de3297c52c95fe4
1b242850 cells: 3a19f6957b21cf2ec12789d311c9c482
encode: 9e349aec3a620613dcc9f8a200a52ea0
fuzz: 323b9ce2a4a39b53621b6b2e25805f80
encode fuzz: ca0c3f8fb089d6f96659db5cc2ae6a73
=?ISO-2022-JP-2004?Q?=1B=24=28Q=24w=24w=24w=24w=24w=24w=24w=24w=1B=28B?=| =?ISO-2022-JP-2004?Q?=1B=24=28Q=24w=24w=24w=24w=24w=24w=24w=24w=1B=28B?=| =?ISO-2022-JP-2004?Q?=1B=24=28Q=24w=24w=24w=24w=24w=24w=24w=24w=1B=28B?=| =?ISO-2022-JP-2004?Q?=1B=24=28Q=24w=24w=24w=24w=24w=24w=1B=28B?=
e3818be3829a
ValueError: mb_chr() does not support the "ISO-2022-JP-2004" encoding
ValueError: mb_ord() does not support the "ISO-2022-JP-2004" encoding
'ISO-2022-JP-2004'
CP850
