--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7 / PHP: iconv's UTF-7 is glibc's converter, run for run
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
/* glibc's UTF-7 (RFC 2152): which bytes each direction takes as themselves,
 * where a base64 run closes, what may be owed when it does, and what a high
 * surrogate waiting for its low half refuses. (UTF-7-IMAP is a converter of
 * its own in glibc, not modelled here.) */
$dd = ''; $de = ''; $ed = '';
for ($c = 0; $c < 256; $c++) {
  $r = @iconv('UTF-7', 'UTF-8', chr($c) . 'a');
  $dd .= $r === false ? '.' : ($r === chr($c) . 'a' ? 'D' : '?');
}
echo "decode direct (byte+'a'):\n", chunk_split($dd, 32, "\n");
for ($c = 0; $c < 128; $c++) {
  $r = @iconv('UTF-8', 'UTF-7', chr($c));
  $ed .= $r === chr($c) ? 'D' : ($r === false ? '.' : 'B');
}
echo "encode direct:\n", chunk_split($ed, 32, "\n");
foreach (["+", "+.", "+-", "+a", "a+", "+AGE", "+2D0", "+2D3e", "+2D3eAA", "+2D3eAAB", "+2D0AYQ-", "+AGEx-", "+AGF-", "+AGE+", "+AGE+-", "+AGE.x", "+AGE\x80", "+AGE ", "+AGEA", "+AGEAYQ", "+AGEAYQB"] as $s) {
  $GLOBALS['msg'] = '';
  set_error_handler(function ($no, $str) { $GLOBALS['msg'] = $str; return true; });
  $r = iconv('UTF-7', 'UTF-8', $s);
  restore_error_handler();
  echo json_encode($s), " => ", $r === false ? 'false' : json_encode(bin2hex($r)), " ", $GLOBALS['msg'], "\n";
}
$j = fn($r) => $r === false ? 'false' : json_encode($r);
foreach (["é/", "é0", "é+", "éA", "é=", "é!", "é'", "é?", "é\t", "é\n", "é~", "é\\", "!", "!!a", "é!a", "+é", "é+é", "a\u{10000}b", "ééé", "éééé", "\u{ffff}\u{ffff}\u{ffff}"] as $s) {
  echo json_encode($s), " => ", $j(@iconv('UTF-8', 'UTF-7', $s)), "\n";
}
foreach (['UTF-7','UTF7','utf-7','UNICODE-1-1-UTF-7','CSUNICODE11UTF7','UTF7-IMAP','UTF-7//IGNORE','UTF-7//TRANSLIT'] as $n) {
  echo "$n: ", $j(@iconv('UTF-8', $n, "é&")), " / ", $j(@iconv($n, 'UTF-8', "+AOk-")), "\n";
}
foreach (["+3gA", "+3gA.", "+2D0.", "+2D0AGE", "+AAA-", "+//8-", "+2D3eAA.", "+2D3eAA-x"] as $s) {
  $r = @iconv('UTF-7', 'UTF-8', $s); echo "$s => ", $r === false ? 'false' : bin2hex($r), "\n"; }
foreach (["a+AGF-b", "a+2D0-b", "a~b", "a+AGEx-b", "a+3gA-b", "a\x80b+AGE-"] as $s) {
  foreach (['UTF-8//IGNORE', 'UTF-8//TRANSLIT'] as $to) {
  $r = @iconv('UTF-7', $to, $s); echo "$s -> $to => ", $r === false ? 'false' : bin2hex($r), "\n"; } }
echo $j(@iconv('UCS-4LE', 'UTF-7//TRANSLIT', "A\0\0\0\x00\x00\x11\x00")), " ", $j(@iconv('UCS-4LE', 'UTF-7//IGNORE', "A\0\0\0\x00\x00\x11\x00")), " ", $j(@iconv('UCS-4LE', 'UTF-7', "\x00\xdc\0\0")), "\n";
var_dump(iconv_strlen("+AOkA6Q-x", 'UTF-7'), iconv_substr("+AOkA6Q-x", 1, 2, 'UTF-7'), iconv_strpos("+AOkA6Q-x", "x", 0, 'UTF-7'));
var_dump(iconv_mime_encode('S', "éé", ['input-charset' => 'UTF-8', 'output-charset' => 'UTF-7', 'scheme' => 'Q']));
var_dump(bin2hex(iconv_mime_decode("=?UTF-7?Q?+AOk-?=", 0, 'UTF-8')));
// '2D0' -> D83D + leftover "00"; '2D3' -> D83D + leftover "11"
$b = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
foreach (['2D0', '2D3', '2D1', '2D2'] as $hi) {
  $row = '';
  for ($i = 0; $i < 64; $i++) {
    $r = @iconv('UTF-7', 'UCS-4LE', "+" . $hi . $b[$i]);
    $row .= $r === false ? '.' : ($r === '' ? 'o' : 'X');
  }
  echo "$hi: $row\n";
}
foreach (['+2D3e', '+2D3eA', '+2D3eB', '+2D3e/', '+2D3fA', '+2D3cA', '+2D3dA', '+2D3eAA', '+2D3eAB', '+2D3e3', '+2D3eAAAA', '+3gA', '+3gA-', '+3gAAGE-', '+AAA2D3eAA-', '+3fX', '+3fXb', '+3fXbJ', '+3fXbJ8'] as $s) {
  $r = @iconv('UTF-7', 'UCS-4LE', $s); echo "$s => ", $r === false ? 'false' : bin2hex($r), "\n";
}
--EXPECT--
decode direct (byte+'a'):
.........DD..D..................
DDDDDDDDDDD?DDDDDDDDDDDDDDDDDDDD
DDDDDDDDDDDDDDDDDDDDDDDDDDDD.DDD
DDDDDDDDDDDDDDDDDDDDDDDDDDDDDD..
................................
................................
................................
................................
encode direct:
BBBBBBBBBDDBBDBBBBBBBBBBBBBBBBBB
DBBBBBBDDDBBDDDDDDDDDDDDDDDBBBBD
BDDDDDDDDDDDDDDDDDDDDDDDDDDBBBBB
BDDDDDDDDDDDDDDDDDDDDDDDDDDBBBBB
"+" => false iconv(): Detected an incomplete multibyte character in input string
"+." => "2e" 
"+-" => "2b" 
"+a" => "" 
"a+" => false iconv(): Detected an incomplete multibyte character in input string
"+AGE" => "61" 
"+2D0" => "" 
"+2D3e" => "" 
"+2D3eAA" => "f09f9880" 
"+2D3eAAB" => "f09f9880" 
"+2D0AYQ-" => false iconv(): Detected an illegal character in input string
"+AGEx-" => false iconv(): Detected an illegal character in input string
"+AGF-" => false iconv(): Detected an illegal character in input string
"+AGE+" => "61" 
"+AGE+-" => false iconv(): Detected an illegal character in input string
"+AGE.x" => "612e78" 
 => false iconv(): Detected an illegal character in input string
"+AGE " => "6120" 
"+AGEA" => "61" 
"+AGEAYQ" => "6161" 
"+AGEAYQB" => "6161" 
"\u00e9\/" => "+AOk-\/"
"\u00e90" => "+AOk-0"
"\u00e9+" => "+AOkAKw-"
"\u00e9A" => "+AOk-A"
"\u00e9=" => "+AOkAPQ-"
"\u00e9!" => "+AOkAIQ-"
"\u00e9'" => "+AOk'"
"\u00e9?" => "+AOk?"
"\u00e9\t" => "+AOk\t"
"\u00e9\n" => "+AOk\n"
"\u00e9~" => "+AOkAfg-"
"\u00e9\\" => "+AOkAXA-"
"!" => "+ACE-"
"!!a" => "+ACEAIQ-a"
"\u00e9!a" => "+AOkAIQ-a"
"+\u00e9" => "+-+AOk-"
"\u00e9+\u00e9" => "+AOkAKwDp-"
"a\ud800\udc00b" => "a+2ADcAA-b"
"\u00e9\u00e9\u00e9" => "+AOkA6QDp-"
"\u00e9\u00e9\u00e9\u00e9" => "+AOkA6QDpAOk-"
"\uffff\uffff\uffff" => "+\/\/\/\/\/\/\/\/-"
UTF-7: "+AOkAJg-" / "\u00e9"
UTF7: "+AOkAJg-" / "\u00e9"
utf-7: "+AOkAJg-" / "\u00e9"
UNICODE-1-1-UTF-7: false / false
CSUNICODE11UTF7: false / false
UTF7-IMAP: false / false
UTF-7//IGNORE: "+AOkAJg-" / "\u00e9"
UTF-7//TRANSLIT: "+AOkAJg-" / "\u00e9"
+3gA => false
+3gA. => false
+2D0. => false
+2D0AGE => false
+AAA- => 00
+//8- => efbfbf
+2D3eAA. => f09f98802e
+2D3eAA-x => f09f988078
a+AGF-b -> UTF-8//IGNORE => 616162
a+AGF-b -> UTF-8//TRANSLIT => false
a+2D0-b -> UTF-8//IGNORE => 6162
a+2D0-b -> UTF-8//TRANSLIT => false
a~b -> UTF-8//IGNORE => 6162
a~b -> UTF-8//TRANSLIT => false
a+AGEx-b -> UTF-8//IGNORE => 616162
a+AGEx-b -> UTF-8//TRANSLIT => false
a+3gA-b -> UTF-8//IGNORE => 6162
a+3gA-b -> UTF-8//TRANSLIT => 613f62
a�b+AGE- -> UTF-8//IGNORE => 616261
a�b+AGE- -> UTF-8//TRANSLIT => false
"A?" "A" "+3AA-"
int(3)
string(6) "+AOk-x"
int(2)
string(23) "S: =?UTF-7?Q?+AOkA6Q-?="
string(4) "c3a9"
2D0: ................................................................
2D3: ............................oooo................................
2D1: ................................................................
2D2: ................................................................
+2D3e => 
+2D3eA => 
+2D3eB => 
+2D3e/ => 
+2D3fA => 
+2D3cA => 
+2D3dA => 
+2D3eAA => 00f60100
+2D3eAB => 00f60100
+2D3e3 => 
+2D3eAAAA => 00f6010000000000
+3gA => 00de0000
+3gA- => 00de0000
+3gAAGE- => false
+AAA2D3eAA- => false
+3fX => f5dd0000
+3fXb => f5dd0000
+3fXbJ => f5dd0000
+3fXbJ8 => f5dd0000
