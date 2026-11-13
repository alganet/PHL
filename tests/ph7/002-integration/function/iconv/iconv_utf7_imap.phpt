--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7 / PHP: iconv's UTF-7-IMAP is glibc's converter, run for run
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
/* glibc's UTF-7-IMAP (RFC 3501): `&` opens a run, `,` stands for `/`,
 * printable ASCII but `&` is itself (TAB, CR and LF are not), a run always
 * closes with `-` and is refused when anything else closes it; otherwise
 * UTF-7's own rules for what may be owed. */
$dd = ''; $ed = '';
for ($c = 0; $c < 256; $c++) {
  $r = @iconv('UTF-7-IMAP', 'UTF-8', chr($c) . 'a');
  $dd .= $r === false ? '.' : ($r === chr($c) . 'a' ? 'D' : '?');
}
echo "decode direct:\n", chunk_split($dd, 32, "\n");
for ($c = 0; $c < 128; $c++) {
  $r = @iconv('UTF-8', 'UTF-7-IMAP', chr($c));
  $ed .= $r === chr($c) ? 'D' : ($r === false ? '.' : 'B');
}
echo "encode direct:\n", chunk_split($ed, 32, "\n");
foreach (["&", "a&b", "é", "é.", "éa", "é-", "éé", "\u{1f600}", "\u{ffff}\u{ffff}\u{ffff}", "~\\", "\0", "\t", "é&", "&é", "日本語", "é/", "é,"] as $s) {
  $r = @iconv('UTF-8', 'UTF-7-IMAP', $s); echo json_encode($s), " => ", $r === false ? 'false' : json_encode($r), "\n";
}
foreach (["&-", "&", "a&", "&AOk-", "&AOk", "&AOk.", "&AOkA6Q-", "&AGE-", "&AOk-&AOk-", "&AOk&AOk-", "&-&-", "&2D3eAA-", "&2D0-", "&3gA-", "&2D0", "&AG", "&AGE", "&,,,,,,,,-", "&/v8-", "+AOk-", "&AOkx-", "&AOkAYQ-", "&ACY-", "&AGE,-", "&AOk-a", "&-a"] as $s) {
  $GLOBALS['m'] = ''; set_error_handler(function ($n, $m) { $GLOBALS['m'] = $m; return true; });
  $r = iconv('UTF-7-IMAP', 'UTF-8', $s); restore_error_handler();
  echo "$s => ", $r === false ? 'false' : bin2hex($r), " ", $GLOBALS['m'], "\n";
}
foreach (["a&AOk.b", "a~b", "a&AGEx-b", "a&3gA-b", "a&2D0-b"] as $s) foreach (['UTF-8//IGNORE','UTF-8//TRANSLIT','UCS-4LE'] as $to) {
  $r = @iconv('UTF-7-IMAP', $to, $s); echo "$s -> $to: ", $r === false ? 'false' : bin2hex($r), "\n"; }
echo json_encode(@iconv('UCS-4LE', 'UTF-7-IMAP', "\x00\xd8\0\0")), json_encode(@iconv('UCS-4LE', 'UTF-7-IMAP//TRANSLIT', "A\0\0\0\x00\x00\x11\x00")), "\n";
var_dump(iconv_strlen("&AOkA6Q-x", 'UTF-7-IMAP'), iconv_substr("&AOkA6Q-x", 1, 2, 'UTF-7-IMAP'));
foreach (['UTF7-IMAP', 'utf-7-imap', 'IMAP-UTF-7', 'UTF-7-IMAP//IGNORE'] as $n) echo "$n: ", json_encode(@iconv('UTF-8', $n, "é")), "\n";
--EXPECT--
decode direct:
................................
DDDDDD?DDDDDDDDDDDDDDDDDDDDDDDDD
DDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDD
DDDDDDDDDDDDDDDDDDDDDDDDDDDDDDD.
................................
................................
................................
................................
encode direct:
BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB
DDDDDDBDDDDDDDDDDDDDDDDDDDDDDDDD
DDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDD
DDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDB
"&" => "&-"
"a&b" => "a&-b"
"\u00e9" => "&AOk-"
"\u00e9." => "&AOk-."
"\u00e9a" => "&AOk-a"
"\u00e9-" => "&AOk--"
"\u00e9\u00e9" => "&AOkA6Q-"
"\ud83d\ude00" => "&2D3eAA-"
"\uffff\uffff\uffff" => "&,,,,,,,,-"
"~\\" => "~\\"
"\u0000" => "&AAA-"
"\t" => "&AAk-"
"\u00e9&" => "&AOk-&-"
"&\u00e9" => "&-&AOk-"
"\u65e5\u672c\u8a9e" => "&ZeVnLIqe-"
"\u00e9\/" => "&AOk-\/"
"\u00e9," => "&AOk-,"
&- => 26 
& => false iconv(): Detected an incomplete multibyte character in input string
a& => false iconv(): Detected an incomplete multibyte character in input string
&AOk- => c3a9 
&AOk => c3a9 
&AOk. => false iconv(): Detected an illegal character in input string
&AOkA6Q- => c3a9c3a9 
&AGE- => 61 
&AOk-&AOk- => c3a9c3a9 
&AOk&AOk- => false iconv(): Detected an illegal character in input string
&-&- => 2626 
&2D3eAA- => f09f9880 
&2D0- => false iconv(): Detected an illegal character in input string
&3gA- => false iconv(): Detected an illegal character in input string
&2D0 =>  
&AG =>  
&AGE => 61 
&,,,,,,,,- => efbfbfefbfbfefbfbf 
&/v8- => false iconv(): Detected an illegal character in input string
+AOk- => 2b414f6b2d 
&AOkx- => false iconv(): Detected an illegal character in input string
&AOkAYQ- => c3a961 
&ACY- => 26 
&AGE,- => false iconv(): Detected an illegal character in input string
&AOk-a => c3a961 
&-a => 2661 
a&AOk.b -> UTF-8//IGNORE: 61c3a962
a&AOk.b -> UTF-8//TRANSLIT: false
a&AOk.b -> UCS-4LE: false
a~b -> UTF-8//IGNORE: 617e62
a~b -> UTF-8//TRANSLIT: 617e62
a~b -> UCS-4LE: 610000007e00000062000000
a&AGEx-b -> UTF-8//IGNORE: 616162
a&AGEx-b -> UTF-8//TRANSLIT: false
a&AGEx-b -> UCS-4LE: false
a&3gA-b -> UTF-8//IGNORE: 6162
a&3gA-b -> UTF-8//TRANSLIT: 613f62
a&3gA-b -> UCS-4LE: 6100000000de000062000000
a&2D0-b -> UTF-8//IGNORE: 6162
a&2D0-b -> UTF-8//TRANSLIT: false
a&2D0-b -> UCS-4LE: false
"&2AA-""A?"
int(3)
string(6) "&AOk-x"
UTF7-IMAP: false
utf-7-imap: "&AOk-"
IMAP-UTF-7: false
UTF-7-IMAP//IGNORE: "&AOk-"
