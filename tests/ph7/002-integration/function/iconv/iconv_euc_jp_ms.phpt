--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7 / PHP: iconv's EUC-JP-MS is glibc's converter, byte for byte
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
/* glibc's EUC-JP-MS: EUC-JP read as CP932 reads JIS X 0208 (six fullwidth
 * forms), NEC's row 13 in 0xAD, the private-use area in 0xF5..0xFE and
 * 0x8F 0xF5..0xFE, U+FFE4 in 0x8FA2C3 and IBM's extensions in 0x8FF3F3..
 * A lead before a bad trail is refused alone, a two-byte cell with no
 * character whole, a three-byte one whole; 0x8E before a byte over 0xDF
 * writes U+FFFD under //IGNORE. */
$hex = fn($r) => $r === false ? 'F' : bin2hex($r);
foreach (["\xA1\xC1\xA1\xC2\xA2\xCC", "\xAD\xA1\xAD\xB5", "\xF5\xA1\xFE\xFE", "\x8F\xF5\xA1\x8F\xFE\xFE", "\x8F\xA2\xC3",
          "\x8F\xF3\xF3\x8F\xF4\xFE", "\x8E\xB1", "\xA9\xF5\xA1Z", "\xA1\x41Z", "\xA0\xA1\xA1", "\x8F\xA1\xA1\xA1\xA1",
          "\x8F\x41Z", "\x8F\xB0\x41Z", "a\x8E\xE0b", "\xFFZ", "a\x8F\xA1"] as $s) {
    $GLOBALS['m'] = '';
    set_error_handler(function ($n, $m) { $GLOBALS['m'] = $m; return true; });
    $r = iconv('EUC-JP-MS', 'UTF-8', $s);
    $i = iconv('EUC-JP-MS', 'UTF-8//IGNORE', $s);
    restore_error_handler();
    echo bin2hex($s), ": ", $hex($r), " ignore=", $hex($i), " ", $GLOBALS['m'], "\n";
}
echo "fffd: ", $hex(@iconv('EUC-JP-MS', 'ISO-8859-1//IGNORE', "a\x8E\xE0b")), " ", $hex(@iconv('EUC-JP-MS', 'UTF-16LE//IGNORE', "a\x8E\xE0b")), "\n";
/* JIS X 0208 first, then row 13, JIS X 0212 and IBM's; a few characters it
 * never reads back are written anyway */
foreach (["¥", "‾", "〜", "～", "—", "¦", "￤", "¬", "∵", "Ⅰ", "№", "ⅰ", "纊", "\u{e000}", "\u{e3ac}", "\u{e758}", "é"] as $u) {
    echo json_encode($u), " => ", $hex(@iconv('UTF-8', 'EUC-JP-MS', $u)), " translit=", $hex(@iconv('UTF-8', 'EUC-JP-MS//TRANSLIT', $u)), "\n";
}
foreach (['EUCJP-MS', 'EUCJP-OPEN', 'EUCJP-WIN'] as $n) echo "$n: ", $hex(iconv('UTF-8', $n, "①～")), "\n";
$o = '';
for ($l = 0x80; $l < 0x100; $l++) for ($t = 0x30; $t < 0x100; $t++) { $o .= $hex(@iconv('EUC-JP-MS', 'UCS-4LE', chr($l) . chr($t))) . ','; }
for ($l = 0xA1; $l < 0xFF; $l++) for ($t = 0xA1; $t < 0xFF; $t++) { $o .= $hex(@iconv('EUC-JP-MS', 'UCS-4LE', "\x8F" . chr($l) . chr($t))) . ','; }
for ($cp = 0x80; $cp < 0x10000; $cp++) { if ($cp < 0xD800 || $cp > 0xDFFF) $o .= $hex(@iconv('UCS-4LE', 'EUC-JP-MS', pack('V', $cp))) . ','; }
echo "table: ", md5($o), "\n";
var_dump(iconv_strlen("a\xAD\xA1\x8F\xA2\xC3b", 'EUC-JP-MS'), bin2hex(iconv_substr("a\x8F\xF3\xF3b", 1, 1, 'EUC-JP-MS')), iconv_strpos("\xF5\xA1\x5C", "\\", 0, 'EUC-JP-MS'));
--EXPECT--
a1c1a1c2a2cc: efbd9ee288a5efbfa2 ignore=efbd9ee288a5efbfa2 
ada1adb5: e291a0e285a0 ignore=e291a0e285a0 
f5a1fefe: ee8080ee8eab ignore=ee8080ee8eab 
8ff5a18ffefe: ee8eacee9d97 ignore=ee8eacee9d97 
8fa2c3: efbfa4 ignore=efbfa4 
8ff3f38ff4fe: e285b0e9bb91 ignore=e285b0e9bb91 
8eb1: efbdb1 ignore=efbdb1 
a9f5a15a: F ignore=5a iconv(): Detected an illegal character in input string
a1415a: F ignore=415a iconv(): Detected an illegal character in input string
a0a1a1: F ignore=e38080 iconv(): Detected an illegal character in input string
8fa1a1a1a1: F ignore=e38080 iconv(): Detected an illegal character in input string
8f415a: F ignore=415a iconv(): Detected an illegal character in input string
8fb0415a: F ignore=5a iconv(): Detected an illegal character in input string
618ee062: F ignore=61efbfbd62 iconv(): Detected an illegal character in input string
ff5a: F ignore=5a iconv(): Detected an illegal character in input string
618fa1: F ignore=F iconv(): Detected an incomplete multibyte character in input string
fffd: 6162 6100fdff6200
"\u00a5" => 5c translit=5c
"\u203e" => 7e translit=7e
"\u301c" => a1c1 translit=a1c1
"\uff5e" => a1c1 translit=a1c1
"\u2014" => a1bd translit=a1bd
"\u00a6" => 8fa2c3 translit=8fa2c3
"\uffe4" => 8fa2c3 translit=8fa2c3
"\u00ac" => a2cc translit=a2cc
"\u2235" => a2e8 translit=a2e8
"\u2160" => adb5 translit=adb5
"\u2116" => ade2 translit=ade2
"\u2170" => 8ff3f3 translit=8ff3f3
"\u7e8a" => 8fd4e3 translit=8fd4e3
"\ue000" => f5a1 translit=f5a1
"\ue3ac" => 8ff5a1 translit=8ff5a1
"\ue758" => F translit=3f
"\u00e9" => 8fabb1 translit=8fabb1
EUCJP-MS: ada1a1c1
EUCJP-OPEN: ada1a1c1
EUCJP-WIN: ada1a1c1
table: 2b4ea0ac919ced20445f27e593b298a8
int(4)
string(6) "8ff3f3"
int(1)
