--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7 / PHP: iconv() drops a TAG character a target cannot hold, except into ISO-2022-JP
--SKIPIF--
<?php
// glibc's converter skeleton is what skips the block, so a php over another
// iconv (libiconv on macOS and Windows) answers its library's.
if (function_exists('zend_version') && (!defined('ICONV_IMPL') || ICONV_IMPL !== 'glibc')) {
    echo 'skip the oracle iconv is not glibc';
}
?>
--FILE--
<?php
/* U+E0000..U+E007F, the block an emoji flag spells its region in. glibc skips
 * one silently wherever the target has no room for it -- no error, with or
 * without //TRANSLIT or //IGNORE -- so the flag of England comes out of a Latin-1
 * conversion as nothing at all instead of failing it. The block's edge is exact:
 * U+E0080 is an ordinary unconvertible character. ISO-2022-JP's converter has no
 * such skip and no transliteration rule for the block, so it fails there and is
 * `?` under //TRANSLIT. */
foreach (['ASCII', 'ISO-8859-1', 'ASCII//TRANSLIT', 'ASCII//IGNORE', 'ISO-2022-JP',
          'ISO-2022-JP//TRANSLIT', 'UTF-8'] as $to) {
    foreach ([0xE0000, 0xE0001, 0xE0074, 0xE007F, 0xE0080] as $cp) {
        $r = @iconv('UTF-8', $to, "a" . mb_chr($cp) . "b");
        printf("%-22s U+%X %s\n", $to, $cp, $r === false ? 'false' : bin2hex($r));
    }
}
$flag = "\u{1F3F4}\u{E0067}\u{E0062}\u{E0065}\u{E006E}\u{E0067}\u{E007F}";
var_dump(@iconv('UTF-8', 'ISO-8859-1', $flag), iconv('UTF-8', 'ASCII//TRANSLIT', "x{$flag}y"));
var_dump(iconv_mime_encode('Subject', "a\u{E0074}b", ['output-charset' => 'ISO-8859-1', 'scheme' => 'Q']));
?>
--EXPECT--
ASCII                  U+E0000 6162
ASCII                  U+E0001 6162
ASCII                  U+E0074 6162
ASCII                  U+E007F 6162
ASCII                  U+E0080 false
ISO-8859-1             U+E0000 6162
ISO-8859-1             U+E0001 6162
ISO-8859-1             U+E0074 6162
ISO-8859-1             U+E007F 6162
ISO-8859-1             U+E0080 false
ASCII//TRANSLIT        U+E0000 6162
ASCII//TRANSLIT        U+E0001 6162
ASCII//TRANSLIT        U+E0074 6162
ASCII//TRANSLIT        U+E007F 6162
ASCII//TRANSLIT        U+E0080 613f62
ASCII//IGNORE          U+E0000 6162
ASCII//IGNORE          U+E0001 6162
ASCII//IGNORE          U+E0074 6162
ASCII//IGNORE          U+E007F 6162
ASCII//IGNORE          U+E0080 6162
ISO-2022-JP            U+E0000 false
ISO-2022-JP            U+E0001 false
ISO-2022-JP            U+E0074 false
ISO-2022-JP            U+E007F false
ISO-2022-JP            U+E0080 false
ISO-2022-JP//TRANSLIT  U+E0000 613f62
ISO-2022-JP//TRANSLIT  U+E0001 613f62
ISO-2022-JP//TRANSLIT  U+E0074 613f62
ISO-2022-JP//TRANSLIT  U+E007F 613f62
ISO-2022-JP//TRANSLIT  U+E0080 613f62
UTF-8                  U+E0000 61f3a0808062
UTF-8                  U+E0001 61f3a0808162
UTF-8                  U+E0074 61f3a081b462
UTF-8                  U+E007F 61f3a081bf62
UTF-8                  U+E0080 61f3a0828062
bool(false)
string(3) "x?y"
string(28) "Subject: =?ISO-8859-1?Q?ab?="
