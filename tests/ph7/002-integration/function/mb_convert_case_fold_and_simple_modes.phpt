--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_convert_case() takes MB_CASE_FOLD and the four *_SIMPLE modes
--DESCRIPTION--
php's modes 3 to 7: full case folding (ß folds to "ss", ﬁ to "fi", Cherokee
to its upper case) and the one-character forms of upper, lower, title and
fold, which take no expanding mapping and no final sigma. They were a
ValueError here and their constants undefined. Every code point's answer
in each mode was swept against php.
--FILE--
<?php
foreach (['MB_CASE_FOLD', 'MB_CASE_UPPER_SIMPLE', 'MB_CASE_LOWER_SIMPLE', 'MB_CASE_TITLE_SIMPLE', 'MB_CASE_FOLD_SIMPLE'] as $c) {
    echo $c, '=', constant($c), "\n";
}
$s = "Straße ǅ ΣΑΣ ﬁ İstanbul ǰ ŉ ᾳ o'neil a1b ΑΣ Σ Ꭰꭰ µſ";
for ($m = 0; $m < 8; $m++) {
    echo $m, ' ', mb_convert_case($s, $m, 'UTF-8'), "\n";
}
echo bin2hex(mb_convert_case("a\xffb ΣΑΣ.", MB_CASE_FOLD, 'UTF-8')), "\n";
echo mb_convert_case("ABC", MB_CASE_FOLD_SIMPLE, 'ASCII'), ' ', bin2hex(mb_convert_case("\xC4\xDF", MB_CASE_FOLD, 'ISO-8859-1')), "\n";
try {
    mb_convert_case('x', 8);
} catch (ValueError $e) {
    echo $e->getMessage(), "\n";
}
--EXPECT--
MB_CASE_FOLD=3
MB_CASE_UPPER_SIMPLE=4
MB_CASE_LOWER_SIMPLE=5
MB_CASE_TITLE_SIMPLE=6
MB_CASE_FOLD_SIMPLE=7
0 STRASSE Ǆ ΣΑΣ FI İSTANBUL J̌ ʼN ΑΙ O'NEIL A1B ΑΣ Σ ᎠᎠ ΜS
1 straße ǆ σας ﬁ i̇stanbul ǰ ŉ ᾳ o'neil a1b ας σ ꭰꭰ µſ
2 Straße ǅ Σας Fi İstanbul J̌ ʼN ᾼ O'neil A1B Ας Σ Ꭰꭰ Μſ
3 strasse ǆ σασ fi i̇stanbul ǰ ʼn αι o'neil a1b ασ σ ᎠᎠ μs
4 STRAßE Ǆ ΣΑΣ ﬁ İSTANBUL ǰ ŉ ᾼ O'NEIL A1B ΑΣ Σ ᎠᎠ ΜS
5 straße ǆ σασ ﬁ istanbul ǰ ŉ ᾳ o'neil a1b ασ σ ꭰꭰ µſ
6 Straße ǅ Σασ ﬁ İstanbul ǰ ŉ ᾼ O'neil A1B Ασ Σ Ꭰꭰ Μſ
7 straße ǆ σασ ﬁ İstanbul ǰ ŉ ᾳ o'neil a1b ασ σ ᎠᎠ μs
613f6220cf83ceb1cf832e
abc e47373
mb_convert_case(): Argument #2 ($mode) must be one of the MB_CASE_* constants
