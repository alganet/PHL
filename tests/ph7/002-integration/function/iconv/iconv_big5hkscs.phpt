--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7 / PHP: iconv's BIG5-HKSCS is glibc's converter, byte for byte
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
/* glibc's BIG5-HKSCS is BIG5 with leads from 0x81, a plane-2 half, and four
 * cells that read Ê or ê with a macron or caron. Writing, glibc holds Ê and ê
 * for the mark that may follow; php's iconv_substr() converts a character at a
 * time, so its final flush hands on the queued second character of such a
 * cell past the slice; and php's MIME encoder retries a word without resetting
 * the descriptor, so a held character a failed flush could not write is gone
 * from the next attempt. */
$msg = '';
set_error_handler(function ($no, $str) use (&$msg) { $msg = $str; return true; });
$r = function ($x) use (&$msg) { $m = $msg; $msg = ''; return ($x === false ? 'false' : bin2hex($x)) . ($m !== '' ? " [$m]" : ''); };
foreach (['BIG5-HKSCS', 'BIG5HKSCS'] as $cs) echo $cs, ": ", $r(iconv($cs, 'UTF-8', "\x88\x62\x87\x40\xa4\x40")), "\n";
foreach (["\x88\x62", "\x88\x64A", "\x87\x40", "\x81\x40", "\xfe\xfe", "\x88", "\x80", "\x88\x00A"] as $s) {
    echo bin2hex($s), ": ", $r(iconv('BIG5-HKSCS', 'UTF-8', $s)), " | ", $r(iconv('BIG5-HKSCS', 'UTF-8//IGNORE', $s)), " | len ", $r(iconv_strlen($s, 'BIG5-HKSCS')), "\n";
}
foreach (["\u{ca}\u{304}", "\u{ca}", "\u{ca}x", "\u{ea}\u{30c}", "\u{ca}\u{ca}\u{304}", "\u{ca}\u{1F600}", "\u{304}", "\u{1d44}", "\u{fa6c}"] as $u) {
    echo bin2hex($u), ": ", $r(iconv('UTF-8', 'BIG5-HKSCS', $u)), " | ", $r(iconv('UTF-8', 'BIG5-HKSCS//IGNORE', $u)), " | ", $r(iconv('UTF-8', 'BIG5-HKSCS//TRANSLIT', $u)), "\n";
}
echo $r(iconv_substr("\x88\x62", 0, 1, 'BIG5-HKSCS')), " ", $r(iconv_substr("\x88\x62", 1, 1, 'BIG5-HKSCS')), " ", $r(iconv_substr("A\x88\x64\x88\xa3", 1, 2, 'BIG5-HKSCS')), "\n";
foreach (["十ê十ê", "Aê", "十\u{ca}\u{304}x"] as $v) echo str_replace("\r\n", "|", $r(iconv_mime_encode('S', $v, ['input-charset' => 'UTF-8', 'output-charset' => 'BIG5-HKSCS', 'scheme' => 'Q', 'line-length' => 30]))), "\n";
$o = ''; for ($l = 0x80; $l <= 0xFF; $l++) for ($c = 0; $c <= 0xFF; $c++) { $s = chr($l) . chr($c); $o .= $r(iconv('BIG5-HKSCS', 'UTF-8', $s)) . $r(iconv('BIG5-HKSCS', 'UTF-8//IGNORE', $s . 'A')) . ','; } echo "pairs: ", md5($o), "\n";
$o = ''; foreach ([[0, 0xFFFF], [0x20000, 0x2FFFF]] as [$lo, $hi]) for ($c = $lo; $c <= $hi; $c++) { if ($c < 0xD800 || $c > 0xDFFF) { $u = mb_chr($c, 'UTF-8'); $o .= $r(iconv('UTF-8', 'BIG5-HKSCS', $u)) . $r(iconv('UTF-8', 'BIG5-HKSCS//TRANSLIT', $u)) . ','; } } echo "encode: ", md5($o), "\n";
--EXPECT--
BIG5-HKSCS: c38acc84e48fb0e4b880
BIG5HKSCS: c38acc84e48fb0e4b880
8862: c38acc84 | c38acc84 | len 32
886441: c38acc8c41 | c38acc8c41 | len 33
8740: e48fb0 | e48fb0 | len 31
8140: false [iconv(): Detected an illegal character in input string] | 40 | len false [iconv_strlen(): Detected an illegal character in input string]
fefe: e7a794 | e7a794 | len 31
88: false [iconv(): Detected an incomplete multibyte character in input string] | false [iconv(): Detected an incomplete multibyte character in input string] | len false [iconv_strlen(): Detected an incomplete multibyte character in input string]
80: c280 | c280 | len 31
880041: false [iconv(): Detected an illegal character in input string] | 0041 | len false [iconv_strlen(): Detected an illegal character in input string]
c38acc84: 8862 | 8862 | 8862
c38a: 8866 | 8866 | 8866
c38a78: 886678 | 886678 | 886678
c3aacc8c: 88a5 | 88a5 | 88a5
c38ac38acc84: 88668862 | 88668862 | 88668862
c38af09f9880: false [iconv(): Detected an illegal character in input string] | 8866 | 88663a2d44
cc84: false [iconv(): Detected an illegal character in input string] |  | 
e1b584: false [iconv(): Detected an illegal character in input string] |  | c8f6
efa9ac: false [iconv(): Detected an illegal character in input string] |  | 9bad
8862 false [iconv_substr(): Detected an illegal character in input string] 8864
533a203d3f424947352d484b5343533f513f3d4134513d38383d41373f3d0d0a203d3f424947352d484b5343533f513f3d4134513d38383d41373f3d
533a203d3f424947352d484b5343533f513f413d38383d41373f3d
533a203d3f424947352d484b5343533f513f3d4134513d383862783f3d
pairs: 439987231f849427f56d8cb2c2b4a449
encode: 2e163fe40f2e106c146506514406e18d
