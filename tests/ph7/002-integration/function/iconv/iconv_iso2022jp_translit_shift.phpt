--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7 / PHP: iconv() into ISO-2022-JP//TRANSLIT writes a replacement through the converter, so JIS X 0201 Roman keeps the ASCII it spells the same way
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
/* After a yen sign or an overline the converter stands in JIS X 0201 Roman,
 * which spells ASCII the same way except for the backslash and the tilde. A
 * transliterated character is text written through the converter, so a
 * replacement Roman spells the ASCII way is written where it stands, and one
 * with a backslash or a tilde costs the shift back first. */
foreach (["\u{A5}\u{A6}", "\u{A5}\u{2033}", "\u{A5}\u{4E20}", "\u{203E}\u{2116}", "\u{A5}\u{2216}",
          "\u{A5}\u{2053}", "\u{A5}\u{A6}\u{A5}", "\u{A5}\u{A6}a", "\u{6F22}\u{A6}", "\u{6F22}\u{4E20}",
          "\u{A5}\u{300}x", "\u{A5}\u{1D400}\u{6F22}"] as $s) {
    echo bin2hex($s), ' ', bin2hex(iconv('UTF-8', 'ISO-2022-JP//TRANSLIT', $s)), "\n";
}
?>
--EXPECT--
c2a5c2a6 1b284a5c7c1b2842
c2a5e280b3 1b284a5c1b2442216d1b2842
c2a5e4b8a0 1b284a5c3f1b2842
e280bee28496 1b284a7e4e6f1b2842
c2a5e28896 1b284a5c1b28425c
c2a5e28193 1b284a5c3f1b2842
c2a5c2a6c2a5 1b284a5c7c5c1b2842
c2a5c2a661 1b284a5c7c611b2842
e6bca2c2a6 1b244234411b28427c
e6bca2e4b8a0 1b244234411b28423f
c2a5cc8078 1b284a5c781b2842
c2a5f09d9080e6bca2 1b284a5c411b244234411b2842
