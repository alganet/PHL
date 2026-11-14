--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mbstring's ISO-2022-KR and HZ decode, encode, cut and name as php's do
--FILE--
<?php
/* mbstring's ISO-2022-KR shifts between ASCII and KS X 1001 with Shift Out/In
 * after one `ESC $ ) C` at the head of a text, and reads a pair as php's UHC
 * cell -- but the euro and registered signs, row 0x49 and past 0x7D; writing,
 * a character with no KS X 1001 cell whose code point falls in 0x2121..0x8080
 * goes out as that "pair". HZ puts GB 2312 pairs between `~{` and `~}` (`~~` a
 * tilde, `~` before a newline nothing) and reads 0x212C as the parallel sign.
 * Neither has a check of its own nor a cut: mb_strcut() runs php's older byte
 * filters; every other function decodes whole and writes each piece back. */
function t($f) { try { $r = $f(); return is_string($r) ? bin2hex($r) : var_export($r, true); } catch (Throwable $e) { return get_class($e) . ': ' . $e->getMessage(); } }
$cases = ['ISO-2022-KR' => ["\x1b\$)C\x0e\x30\x21\x0f", "\x1b\$)C\x0e\x22\x66\x0f", "\x1b\$)C\x0e\x49\x21\x0f", "\x0e\x30\x21", "a\x0eb", "\x1b", "\x1b\$", "\x1b\$)D", "\x1bxyz", "\x80", "\x1b\$)C\x0e\x30"],
          'HZ' => ["~{\x30\x21~}", "~{\x21\x2c~}", "a~~b", "a~\nb", "~{\x2a\x21~}", "~x", "~", "~{\x30", "\x80", "~}", "~{~{"]];
foreach ($cases as $e => $list) {
  echo $e, ": ", json_encode(mb_encoding_aliases($e)), " ", mb_preferred_mime_name($e), "\n";
  foreach ($list as $s) {
    echo bin2hex($s), ": conv=", bin2hex(mb_convert_encoding($s, 'UTF-8', $e)), " len=", mb_strlen($s, $e), " check=", var_export(mb_check_encoding($s, $e), true), " cut=", bin2hex(mb_strcut($s, 0, 6, $e)), " ord=", t(fn() => mb_ord($s, $e)), "\n";
  }
  echo "out: ", bin2hex(mb_convert_encoding("a~b 한국 中文\u{1f600}\u{4e02}", $e, 'UTF-8')), " empty=", bin2hex(mb_convert_encoding("", $e, 'UTF-8')), "\n";
  foreach ([0x41, 0xAC00, 0x4E02, 0x4E2D, 0x7E, 0x2016] as $c) echo dechex($c), "=", t(fn() => mb_chr($c, $e)), " ";
  echo "\n";
  $o = ''; for ($cp = 0x80; $cp < 0x10000; $cp++) { if ($cp < 0xD800 || $cp > 0xDFFF) $o .= bin2hex(mb_convert_encoding(mb_chr($cp), $e, 'UTF-8')) . ','; } echo "bmp: ", md5($o), "\n";
  mt_srand(7); $pool = $e === 'HZ' ? ["~{", "~}", "~~", "~\n", "0!", "\x21\x2c", "A", "~", "\x80", " ", "\x30"] : ["\x1b\$)C", "\x0e", "\x0f", "0!", "\x22\x66", "A", "~", " ", "\x80", "\x1b", "\x1b\$"]; $o = '';
  for ($k = 0; $k < 2000; $k++) { $s = ''; $n = mt_rand(0, 8); for ($i = 0; $i < $n; $i++) $s .= $pool[mt_rand(0, count($pool) - 1)];
    $a = mt_rand(-4, 12); $b = mt_rand(-2, 12);
    $o .= bin2hex($s) . ':' . bin2hex(mb_convert_encoding($s, 'UTF-8', $e)) . '/' . mb_strlen($s, $e) . '/' . var_export(mb_check_encoding($s, $e), true) . '/' . t(fn() => mb_substr($s, 1, 2, $e)) . '/' . t(fn() => mb_strcut($s, $a, $b, $e)) . '/' . t(fn() => mb_str_pad($s, 6, "x", STR_PAD_BOTH, $e)) . '/' . t(fn() => mb_strimwidth($s, 0, $b, "..", $e)) . '/' . t(fn() => mb_ord($s, $e)) . '/' . t(fn() => implode(',', mb_str_split($s, 2, $e))) . "\n"; }
  echo "fuzz: ", md5($o), "\n";
  echo str_replace("\r\n", "|", mb_encode_mimeheader("한국어 텍스트 中文 테스트 ~ 한국어 텍스트 中文 테스트", $e, "B")), "\n";
}
echo mb_decode_mimeheader("=?ISO-2022-KR?B?GyQpQw5sbVxiZV4P?= =?HZ-GB-2312?B?fntWUE5Efn0=?="), "\n";
foreach (['Korean', 'Simplified Chinese'] as $l) { mb_language($l); echo $l, ": ", str_replace("\r\n", "|", mb_encode_mimeheader("한국 中文 abc")), "\n"; }
$l = mb_list_encodings(); echo implode(", ", array_slice($l, array_search("ISO-2022-KR", $l), 2)), "\n";
--EXPECT--
ISO-2022-KR: [] ISO-2022-KR
1b2429430e30210f: conv=eab080 len=1 check=true cut=1b242943 ord=44032
1b2429430e22660f: conv=3f len=1 check=false cut=1b2429433f ord=false
1b2429430e49210f: conv=3f len=1 check=false cut=1b2429433f ord=false
0e3021: conv=eab080 len=1 check=true cut= ord=44032
610e62: conv=613f len=2 check=false cut= ord=97
1b: conv=3f len=1 check=false cut= ord=false
1b24: conv=3f len=1 check=false cut= ord=false
1b242944: conv=3f len=1 check=false cut= ord=false
1b78797a: conv=3f797a len=3 check=false cut= ord=false
80: conv=3f len=1 check=false cut= ord=false
1b2429430e30: conv=3f len=1 check=false cut=1b242943 ord=false
out: 1b242943617e62200e475131390f200e7169597e0f3f0e4e020f empty=
41=1b24294341 ac00=1b2429430e30210f 4e02=1b2429430e4e020f 4e2d=1b2429430e71690f 7e=1b2429437e 2016=false 
bmp: 822f37b397f704b30b1fea251375152a
fuzz: 856ea60f1e6db1cb3cdf3b57f43c248a
=?ISO-2022-KR?B?GyQpQw5HUTE5Pm4PIA5FWD06Ri4PIA5xaVl+DyAORVc9OkYuDyB+IA==?=| =?ISO-2022-KR?B?GyQpQw5HUTE5Pm4PIA5FWD06Ri4PIA5xaVl+DyAORVc9OkYuDw==?=
HZ: [] HZ-GB-2312
7e7b30217e7d: conv=e5958a len=1 check=true cut=7e7b30217e7d ord=21834
7e7b212c7e7d: conv=e288a5 len=1 check=true cut=7e7b214e7e7d ord=8741
617e7e62: conv=617e62 len=3 check=true cut=617e7e62 ord=97
617e0a62: conv=6162 len=2 check=true cut=6162 ord=97
7e7b2a217e7d: conv=3fe380933f len=3 check=false cut=3f ord=false
7e78: conv=3f len=1 check=false cut=3f ord=false
7e: conv= len=0 check=true cut= ord=false
7e7b30: conv=3f len=1 check=false cut= ord=false
80: conv=3f len=1 check=false cut=3f ord=false
7e7d: conv=3f len=1 check=false cut=3f ord=false
7e7b7e7b: conv=3f len=1 check=false cut=3f ord=false
out: 617e7e62203f3f207e7b56504e447e7d3f3f empty=
41=41 ac00=false 4e02=false 4e2d=7e7b56507e7d 7e=7e7e 2016=false 
bmp: d3eb8fdbd1899e4b55ccb027ba53228a
fuzz: 81ed72745f3fc3f7ebab0fe88d90b7da
=?HZ-GB-2312?B?Pz8/ID8/PyB+e1ZQTkR+fSA/Pz8gfn4gPz8/ID8/PyB+e1ZQTkR+fSA/?=| =?HZ-GB-2312?B?Pz8=?=
日本語中文
Korean: =?ISO-2022-KR?B?GyQpQw5HUTE5DyAOcWlZfg8gYWJj?=
Simplified Chinese: =?HZ-GB-2312?B?Pz8gfntWUE5Efn0gYWJj?=
ISO-2022-KR, Windows-1251
