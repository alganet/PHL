--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7 / PHP: iconv's ISO-2022-KR is glibc's converter, header and shifts included
--SKIPIF--
<?php
// The rows are glibc's own tables and grammar, which PHL reproduces on every
// platform; a php over another iconv (libiconv on macOS and Windows) answers
// its library's, so only the oracle is skipped there.
if (function_exists('zend_version') && (!defined('ICONV_IMPL') || ICONV_IMPL !== 'glibc')) {
    echo 'skip the oracle iconv is not glibc';
}
?>
--FILE--
<?php
/* glibc's ISO-2022-KR: KS X 1001 in 7-bit pairs between SO and SI, under the
 * ESC $ ) C header glibc writes at the head of every output -- and again before
 * each transliterated replacement, and at the head of every MIME word, where
 * the header and SO are written ahead of a character that may not fit. */
$h = fn($r) => $r === false ? 'F' : bin2hex($r);
foreach (["", "a", "가", "a가b", "가나", "가a나", "\u{0085}", "€", "\u{327e}", "\u{20a9}", "\x0e", "\x0f", "\x1b", "\u{1f600}", "a\nb가\n"] as $u) echo json_encode($u), " => ", $h(@iconv('UTF-8', 'ISO-2022-KR', $u)), " translit=", $h(@iconv('UTF-8', 'ISO-2022-KR//TRANSLIT', $u)), " ign=", $h(@iconv('UTF-8', 'ISO-2022-KR//IGNORE', $u)), "\n";
$t = fn($s) => (($r = @iconv('ISO-2022-KR', 'UTF-8//IGNORE', $s)) === false ? 'F' : bin2hex($r));
foreach (["\x1b\$)C\x0e\x30\x21\x0fa", "\x0e\x30\x21\x0f", "\x1b\$)Ca", "a\x1b\$)Cb", "\x1b\$)C\x0e\x30\x21", "\x1b\$)C\x0e\x30", "\x1b\$)C\x0e\x30\x21\x0e\x30\x22\x0f", "\x1b\$)C\x0e\x7f\x7f\x0f", "\x1b\$)C\x0ea\x0f", "\x1b\$)C\x0e\x30\x21\x0a\x30\x21", "\x1b\$)C\x0f\x0f", "\x1b\$)C\xb0\xa1", "\x1b\$", "\x1b\$)", "\x1b(B", "\x1bx", "\x0e", "\x1b\$)C\x0e\x22\x68\x0f", "\x1b\$)C\x0e\x7e\x7e\x0f"] as $s) { $GLOBALS['m']=''; set_error_handler(function($n,$m){$GLOBALS['m']=$m;return true;}); $r = iconv('ISO-2022-KR', 'UTF-8', $s); restore_error_handler(); echo bin2hex($s), ": ", $r === false ? 'F' : bin2hex($r), " [", substr($GLOBALS['m'],18,8), "] ign=", $t($s), "\n"; }
foreach (['ISO-2022-KR','CSISO2022KR','ISO2022KR'] as $n) echo "$n: ", var_export(@iconv('UTF-8', $n, "가") !== false, true), "\n";
var_dump(iconv_strlen("\x1b\$)C\x0e\x30\x21\x30\x22\x0fab", 'ISO-2022-KR'), bin2hex(iconv_substr("\x1b\$)C\x0e\x30\x21\x30\x22\x0fab", 1, 2, 'ISO-2022-KR')));
echo iconv_mime_encode('S', "가나", ['input-charset' => 'UTF-8', 'output-charset' => 'ISO-2022-KR']), "\n";
$h = fn($r) => $r === false ? 'F' : bin2hex($r);
foreach (["가\u{20a9}", "가\u{20a9}가", "a\u{20a9}b", "\u{20a9}\u{20a9}", "가\u{0085}가", "가\u{1f600}", "\u{ff71}", "가\u{fe17}가", "가\u{2033}가", "\u{2033}"] as $u) echo json_encode($u), " translit=", $h(@iconv('UTF-8', 'ISO-2022-KR//TRANSLIT', $u)), " ign=", $h(@iconv('UTF-8', 'ISO-2022-KR//IGNORE', $u)), "\n";
echo str_replace("\r\n", '|', iconv_mime_encode('S', str_repeat("가나다라마", 6), ['input-charset' => 'UTF-8', 'output-charset' => 'ISO-2022-KR', 'line-length' => 40])), "\n";
echo str_replace("\r\n", '|', iconv_mime_encode('S', str_repeat("가나다라마", 6), ['input-charset' => 'UTF-8', 'output-charset' => 'ISO-2022-KR', 'line-length' => 40, 'scheme' => 'Q'])), "\n";
var_dump(bin2hex(iconv_mime_decode("=?ISO-2022-KR?B?GyQpQw4wITMqDw==?=", 0, 'UTF-8')));
var_dump(bin2hex(iconv_substr("\x1b\$)C\x0e\x30\x21\x0fab", 0, 1, 'ISO-2022-KR')), bin2hex(iconv_substr("ab", 0, 1, 'ISO-2022-KR')), iconv_strpos("\x1b\$)C\x0e\x30\x21\x0fab", "b", 0, 'ISO-2022-KR'));
foreach (["\x0e\x7f", "\x0e\x0a\x7f", "\x0e! ", "\x0e!", "\x0e\x0a", "\x0e\x7e", "\x0e\x49", "a\x0e\x7f", "\x0e\x7fa", "\x0e\x7f\x7f", "\xb0", "a\xb0", "\x0e\x30\x21\x7f", "\x0e\x0a\x0a", "\x0e\x20"] as $s) {
  $GLOBALS['m']=''; set_error_handler(function($n,$m){$GLOBALS['m']=$m;return true;});
  $r = iconv('ISO-2022-KR', 'UTF-8//IGNORE', $s); restore_error_handler();
  echo bin2hex($s), ": ", $r === false ? 'F' : bin2hex($r), " [", $GLOBALS['m'], "]\n";
}
$GLOBALS["msg"] = "";
mt_srand(21);
$upool = ["a","Z"," ","가","나","힣","\u{20a9}","\u{20ac}","\u{327e}","\u{ff71}","\u{2033}","日"];
foreach (['B', 'Q'] as $sch) { $o = '';
for ($k = 0; $k < 800; $k++) {
  $s = ''; $n = mt_rand(1, 12); for ($i = 0; $i < $n; $i++) $s .= $upool[mt_rand(0, count($upool) - 1)];
  $m = @iconv_mime_encode('S', $s, ['input-charset' => 'UTF-8', 'output-charset' => 'ISO-2022-KR', 'line-length' => mt_rand(24, 50), 'scheme' => $sch]);
  $o .= str_replace("\r\n", '|', var_export($m, true)) . "\n";
}
echo "$sch ", md5($o), "\n"; }
--EXPECT--
"" => 1b242943 translit=1b242943 ign=1b242943
"a" => 1b24294361 translit=1b24294361 ign=1b24294361
"\uac00" => 1b2429430e30210f translit=1b2429430e30210f ign=1b2429430e30210f
"a\uac00b" => 1b242943610e30210f62 translit=1b242943610e30210f62 ign=1b242943610e30210f62
"\uac00\ub098" => 1b2429430e3021332a0f translit=1b2429430e3021332a0f ign=1b2429430e3021332a0f
"\uac00a\ub098" => 1b2429430e30210f610e332a0f translit=1b2429430e30210f610e332a0f ign=1b2429430e30210f610e332a0f
"\u0085" => F translit=1b2429431b2429433f ign=1b242943
"\u20ac" => 1b2429430e22660f translit=1b2429430e22660f ign=1b2429430e22660f
"\u327e" => 1b2429430e22680f translit=1b2429430e22680f ign=1b2429430e22680f
"\u20a9" => F translit=1b2429431b2429434b5257 ign=1b242943
"\u000e" => 1b2429430e translit=1b2429430e ign=1b2429430e
"\u000f" => 1b2429430f translit=1b2429430f ign=1b2429430f
"\u001b" => 1b2429431b translit=1b2429431b ign=1b2429431b
"\ud83d\ude00" => F translit=1b2429431b2429433a2d44 ign=1b242943
"a\nb\uac00\n" => 1b242943610a620e30210f0a translit=1b242943610a620e30210f0a ign=1b242943610a620e30210f0a
1b2429430e30210f61: eab08061 [] ign=eab08061
0e30210f: eab080 [] ign=eab080
1b24294361: 61 [] ign=61
611b24294362: 6162 [] ign=6162
1b2429430e3021: eab080 [] ign=eab080
1b2429430e30: F [an incom] ign=F
1b2429430e30210e30220f: eab080eab081 [] ign=eab080eab081
1b2429430e7f7f0f: F [an illeg] ign=
1b2429430e610f: F [an illeg] ign=
1b2429430e30210a3021: F [an illeg] ign=eab080eab080
1b2429430f0f:  [] ign=
1b242943b0a1: F [an illeg] ign=
1b24: F [an incom] ign=F
1b2429: F [an incom] ign=F
1b2842: 1b2842 [] ign=1b2842
1b78: 1b78 [] ign=1b78
0e:  [] ign=
1b2429430e22680f: e389be [] ign=e389be
1b2429430e7e7e0f: F [an illeg] ign=
ISO-2022-KR: true
CSISO2022KR: true
ISO2022KR: true
int(4)
string(18) "1b2429430e30220f61"
S: =?ISO-2022-KR?B?GyQpQw4wITMqDw==?=
"\uac00\u20a9" translit=1b2429430e30211b2429430f4b5257 ign=1b2429430e30210f
"\uac00\u20a9\uac00" translit=1b2429430e30211b2429430f4b52570e30210f ign=1b2429430e302130210f
"a\u20a9b" translit=1b242943611b2429434b525762 ign=1b2429436162
"\u20a9\u20a9" translit=1b2429431b2429434b52571b2429434b5257 ign=1b242943
"\uac00\u0085\uac00" translit=1b2429430e30211b2429430f3f0e30210f ign=1b2429430e302130210f
"\uac00\ud83d\ude00" translit=1b2429430e30211b2429430f3a2d44 ign=1b2429430e30210f
"\uff71" translit=1b2429431b2429430e2b220f ign=1b242943
"\uac00\ufe17\uac00" translit=1b2429430e30211b2429430f3f0e30210f ign=1b2429430e302130210f
"\uac00\u2033\uac00" translit=1b2429430e3021214830210f ign=1b2429430e3021214830210f
"\u2033" translit=1b2429430e21480f ign=1b2429430e21480f
S: =?ISO-2022-KR?B?GyQpQw4wIQ8=?=| =?ISO-2022-KR?B?GyQpQw4zKjRZNnMP?=| =?ISO-2022-KR?B?GyQpQw44NjAhMyoP?=| =?ISO-2022-KR?B?GyQpQw40WTZzODYP?=| =?ISO-2022-KR?B?GyQpQw4wITMqNFkP?=| =?ISO-2022-KR?B?GyQpQw42czg2MCEP?=| =?ISO-2022-KR?B?GyQpQw4zKjRZNnMP?=| =?ISO-2022-KR?B?GyQpQw44NjAhMyoP?=| =?ISO-2022-KR?B?GyQpQw40WTZzODYP?=| =?ISO-2022-KR?B?GyQpQw4wITMqNFkP?=| =?ISO-2022-KR?B?GyQpQw42czg2Dw==?=
S: =?ISO-2022-KR?Q?0!3*4Y6s860!3*4Y=0F?=| =?ISO-2022-KR?Q?6s860!3*4Y6s860!3*=0F?=| =?ISO-2022-KR?Q?4Y6s860!3*4Y6s860!=0F?=| =?ISO-2022-KR?Q?=1B$)C=0E3*4Y6s86=0F?=
string(12) "eab080eb8298"
string(16) "1b2429430e30210f"
string(10) "1b24294361"
int(2)
0e7f: F [iconv(): Detected an incomplete multibyte character in input string]
0e0a7f: F [iconv(): Detected an incomplete multibyte character in input string]
0e2120: F [iconv(): Detected an incomplete multibyte character in input string]
0e21: F [iconv(): Detected an incomplete multibyte character in input string]
0e0a: F [iconv(): Detected an incomplete multibyte character in input string]
0e7e: F [iconv(): Detected an incomplete multibyte character in input string]
0e49: F [iconv(): Detected an incomplete multibyte character in input string]
610e7f: F [iconv(): Detected an incomplete multibyte character in input string]
0e7f61: F [iconv(): Detected an incomplete multibyte character in input string]
0e7f7f: F [iconv(): Detected an incomplete multibyte character in input string]
b0:  []
61b0: 61 []
0e30217f: F [iconv(): Detected an incomplete multibyte character in input string]
0e0a0a: F [iconv(): Detected an incomplete multibyte character in input string]
0e20: F [iconv(): Detected an incomplete multibyte character in input string]
B ae786a8a580c57c4defa4d9921b7e689
Q 2fef8badfac17e3d649be8807b2df21b
