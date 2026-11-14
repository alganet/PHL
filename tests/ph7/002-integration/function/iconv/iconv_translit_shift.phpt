--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7 / PHP: a failed transliteration candidate leaves its shift in glibc's ISO-2022 targets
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
/* glibc tries a character's transliteration candidates in order and takes the
 * output of a failed one back -- but not the shift its converted prefix made.
 * ㎕'s list opens with μℓ: μ shifts ISO-2022-JP into JIS X 0208 before ℓ fails,
 * so the μl after it goes out with no shift in front of its μ. ㌀'s katakana
 * shifts ISO-2022-KR and -CN into their double-byte sets before its long-vowel
 * mark fails, so the `?` after it needs an SI. ㎨ and ㎯ open with m∕s² and
 * rad∕s², whose ∕ shifts ISO-2022-CN into plane 1. */
$r = function ($x) { return $x === false ? 'false' : bin2hex($x); };
foreach (['ISO-2022-JP', 'ISO-2022-KR', 'ISO-2022-CN'] as $cs) {
    foreach ([0x3395, 0x3300, 0x3303, 0x33A8, 0x33AF] as $c) {
        $u = mb_chr($c, 'UTF-8');
        printf("%s U+%04X: %s | %s\n", $cs, $c, $r(@iconv('UTF-8', "$cs//TRANSLIT", $u)), $r(@iconv('UTF-8', "$cs//TRANSLIT", "A{$u}\u{4e00}")));
    }
    $o = ''; for ($c = 0x3000; $c <= 0x33FF; $c++) $o .= $r(@iconv('UTF-8', "$cs//TRANSLIT", mb_chr($c, 'UTF-8'))) . ','; echo "$cs U+3000..U+33FF: ", md5($o), "\n";
}
--EXPECT--
ISO-2022-JP U+3395: 264c1b28426c | 41264c1b28426c1b2442306c1b2842
ISO-2022-JP U+3300: 1b244225222551213c25481b2842 | 411b244225222551213c2548306c1b2842
ISO-2022-JP U+3303: 1b24422522213c256b1b2842 | 411b24422522213c256b306c1b2842
ISO-2022-JP U+33A8: 6d2f735e32 | 416d2f735e321b2442306c1b2842
ISO-2022-JP U+33AF: 7261642f735e32 | 417261642f735e321b2442306c1b2842
ISO-2022-JP U+3000..U+33FF: d78ec10a82eb3e2262b636c75f11234d
ISO-2022-KR U+3395: 1b2429430e27210f | 1b242943410e27216c690f
ISO-2022-KR U+3300: 1b2429431b2429430f3f | 1b242943411b2429430f3f0e6c690f
ISO-2022-KR U+3303: 1b2429431b2429430f3f | 1b242943411b2429430f3f0e6c690f
ISO-2022-KR U+33A8: 1b2429430e273e0f | 1b242943410e273e6c690f
ISO-2022-KR U+33AF: 1b2429430e27630f | 1b242943410e27636c690f
ISO-2022-KR U+3000..U+33FF: f6224e9ff8d9506ccf01b7b3ee4aeb5a
ISO-2022-CN U+3395: 264c0f6c0f | 41264c0f6c0e523b0f
ISO-2022-CN U+3300: 0f3f0f | 410f3f0e523b0f
ISO-2022-CN U+3303: 0f3f0f | 410f3f0e523b0f
ISO-2022-CN U+33A8: 6d2f735e320f | 416d2f735e320e44210f
ISO-2022-CN U+33AF: 7261642f735e320f | 417261642f735e320e44210f
ISO-2022-CN U+3000..U+33FF: 235a3573687696a19e89a7624b42c18c
