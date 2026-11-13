--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7 / PHP: iconv's EUC-KR and UHC are glibc's converters, byte for byte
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
/* glibc's EUC-KR and UHC (CP949). The cells are KS X 1001's and Microsoft's
 * extension of it; the byte rules are glibc's own: which lone bytes it
 * refuses, how many bytes //IGNORE steps over for each refusal, EUC-KR's C1
 * controls passing through, and its two cells beyond the shared table. */
$hex = fn($r) => $r === false ? 'F' : bin2hex($r);
foreach (['EUC-KR', 'CP949'] as $cs) {
    echo "== $cs\n";
    foreach (["\xB0\xA1", "\x81\x41", "\xA2\xE8", "\xA3\xDC", "\x85", "\xA0\xA1\xA1", "\xA1", "\xFF", "\xFE\xA1Z",
              "\xC9\xA1Z", "\xA2\xE9Z", "\xC6\x53Z", "\xC7\x41Z", "\x81\x5BZ", "\x81\x80Z", "\xA1\xFFZ", "\xA2\xE8\xA1\xA1",
              "a\xA2\xE8"] as $s) {
        $GLOBALS['m'] = '';
        set_error_handler(function ($n, $m) { $GLOBALS['m'] = $m; return true; });
        $r = iconv($cs, 'UTF-8', $s);
        $i = iconv($cs, 'UTF-8//IGNORE', $s);
        restore_error_handler();
        echo bin2hex($s), ": ", $hex($r), " ignore=", $hex($i), " ", $GLOBALS['m'], "\n";
    }
    foreach (["\u{AC00}", "\u{0085}", "\u{20A9}", "\u{327E}", "\u{FFE6}", "\u{2140}", "\u{222F}", "\u{2F3E}", "\u{1F600}"] as $u) {
        echo "U+", strtoupper(dechex(mb_ord($u))), ": ", $hex(@iconv('UTF-8', $cs, $u)), " translit=", $hex(@iconv('UTF-8', "$cs//TRANSLIT", $u)), "\n";
    }
    /* every pair, and every BMP code point, as one fingerprint */
    $o = '';
    for ($l = 0x80; $l < 0x100; $l++) for ($t = 0x40; $t < 0x100; $t++) { $o .= $hex(@iconv($cs, 'UCS-4LE', chr($l) . chr($t))) . ','; }
    for ($cp = 0x80; $cp < 0x10000; $cp++) { if ($cp < 0xD800 || $cp > 0xDFFF) $o .= $hex(@iconv('UCS-4LE', $cs, pack('V', $cp))) . ','; }
    echo "table: ", md5($o), "\n";
}
var_dump(iconv_strlen("a\xB0\xA1b", 'EUC-KR'), bin2hex(iconv_substr("a\xB0\xA1b", 1, 1, 'CP949')), iconv_strpos("\xB0\xA1\xB0\xA2", "\xB0\xA2", 0, 'UHC'));
--EXPECT--
== EUC-KR
b0a1: eab080 ignore=eab080 
8141: c28141 ignore=c28141 
a2e8: e389be ignore=e389be 
a3dc: efbfa6 ignore=efbfa6 
85: c285 ignore=c285 
a0a1a1: F ignore=e38080 iconv(): Detected an illegal character in input string
a1: F ignore=F iconv(): Detected an incomplete multibyte character in input string
ff: F ignore=F iconv(): Detected an incomplete multibyte character in input string
fea15a: F ignore=5a iconv(): Detected an illegal character in input string
c9a15a: F ignore=5a iconv(): Detected an illegal character in input string
a2e95a: F ignore=5a iconv(): Detected an illegal character in input string
c6535a: F ignore=5a iconv(): Detected an illegal character in input string
c7415a: F ignore=5a iconv(): Detected an illegal character in input string
815b5a: c2815b5a ignore=c2815b5a 
81805a: c281c2805a ignore=c281c2805a 
a1ff5a: F ignore=5a iconv(): Detected an illegal character in input string
a2e8a1a1: e389bee38080 ignore=e389bee38080 
61a2e8: 61e389be ignore=61e389be 
U+AC00: b0a1 translit=b0a1
U+85: 85 translit=85
U+20A9: a3dc translit=a3dc
U+327E: a2e8 translit=a2e8
U+FFE6: a3dc translit=a3dc
U+2140: F translit=a2b2
U+222F: F translit=a2b1a2b1
U+2F3E: F translit=fbc2
U+1F600: F translit=3a2d44
table: 094b8bf2e5f4313511cbe3aa351da03e
== CP949
b0a1: eab080 ignore=eab080 
8141: eab082 ignore=eab082 
a2e8: F ignore=F iconv(): Detected an incomplete multibyte character in input string
a3dc: efbfa6 ignore=efbfa6 
85: F ignore=F iconv(): Detected an incomplete multibyte character in input string
a0a1a1: F ignore=F iconv(): Detected an incomplete multibyte character in input string
a1: F ignore=F iconv(): Detected an incomplete multibyte character in input string
ff: F ignore= iconv(): Detected an illegal character in input string
fea15a: F ignore=eca381 iconv(): Detected an illegal character in input string
c9a15a: F ignore=eca381 iconv(): Detected an illegal character in input string
a2e95a: F ignore=5a iconv(): Detected an illegal character in input string
c6535a: F ignore=535a iconv(): Detected an illegal character in input string
c7415a: F ignore=415a iconv(): Detected an illegal character in input string
815b5a: F ignore=5b5a iconv(): Detected an illegal character in input string
81805a: F ignore=5a iconv(): Detected an illegal character in input string
a1ff5a: F ignore=5a iconv(): Detected an illegal character in input string
a2e8a1a1: F ignore= iconv(): Detected an illegal character in input string
61a2e8: F ignore=F iconv(): Detected an incomplete multibyte character in input string
U+AC00: b0a1 translit=b0a1
U+85: F translit=3f
U+20A9: F translit=4b5257
U+327E: F translit=3f
U+FFE6: a3dc translit=a3dc
U+2140: F translit=a2b2
U+222F: F translit=a2b1a2b1
U+2F3E: F translit=fbc2
U+1F600: F translit=3a2d44
table: 38120b6f1f22e1384e684d38482f89e9
int(3)
string(4) "b0a1"
int(1)
