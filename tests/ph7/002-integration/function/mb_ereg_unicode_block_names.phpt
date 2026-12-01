--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_ereg's \p{In_Block} names a Unicode block, as Oniguruma does
--FILE--
<?php
/* Oniguruma takes a Unicode BLOCK by name after `In_` -- spaces, `_` and `-`
 * ignored, any case -- negated with \P or \p{^...}, inside a class too; and
 * In_No_Block for every code point no block holds. PCRE2 has no blocks. */
mb_regex_encoding('UTF-8');
$blocks = [
    'Basic_Latin' => [0x0, 0x7F], 'Latin-1_Supplement' => [0x80, 0xFF],
    'Greek_and_Coptic' => [0x370, 0x3FF], 'Cyrillic' => [0x400, 0x4FF],
    'Combining_Diacritical_Marks_for_Symbols' => [0x20D0, 0x20FF],
    'CJK_Unified_Ideographs' => [0x4E00, 0x9FFF], 'Hangul_Syllables' => [0xAC00, 0xD7AF],
    'Private_Use_Area' => [0xE000, 0xF8FF], 'Emoticons' => [0x1F600, 0x1F64F],
    'CJK_Unified_Ideographs_Extension_I' => [0x2EBF0, 0x2EE5F],
    'Supplementary_Private_Use_Area-B' => [0x100000, 0x10FFFF],
];
foreach ($blocks as $n => [$a, $b]) {
    $r = [];
    foreach ([$a, $b, $a - 1, $b + 1] as $cp) {
        if ($cp < 0 || $cp > 0x10FFFF) { $r[] = '-'; continue; }
        $ch = mb_chr($cp, 'UTF-8');
        $r[] = (int)mb_ereg("\\p{In_$n}", $ch) . (int)mb_ereg("\\P{In_$n}", $ch)
             . (int)mb_ereg("[\\p{In_$n}]", $ch) . (int)mb_ereg("[^\\p{In_$n}x]", $ch)
             . (int)mb_ereg("[\\P{In_$n}]", $ch);
    }
    echo str_pad($n, 40), implode(',', $r), "\n";
}
foreach ([0x2FE0, 0x61, 0x10FFFF, 0xE0080] as $cp) {
    echo 'No_Block ', dechex($cp), ' ', (int)mb_ereg('\p{In_No_Block}', mb_chr($cp)),
        (int)mb_ereg('\P{In_No_Block}', mb_chr($cp)), "\n";
}
foreach (['\p{In_Basic Latin}', '\p{in-basic-latin}', '\p{INBASICLATIN}', '\p{^In_Basic_Latin}'] as $p) {
    echo $p, ' ', var_export(mb_ereg($p, 'a'), true), "\n";
}
var_dump(mb_ereg('\p{In_Greek_and_Coptic}+', 'abc αβγ x', $m), $m[0]);
--EXPECT--
Basic_Latin                             10100,10100,-,01011
Latin-1_Supplement                      10100,10100,01011,01011
Greek_and_Coptic                        10100,10100,01011,01011
Cyrillic                                10100,10100,01011,01011
Combining_Diacritical_Marks_for_Symbols 10100,10100,01011,01011
CJK_Unified_Ideographs                  10100,10100,01011,01011
Hangul_Syllables                        10100,10100,01011,01011
Private_Use_Area                        10100,10100,00000,01011
Emoticons                               10100,10100,01011,01011
CJK_Unified_Ideographs_Extension_I      10100,10100,01011,01011
Supplementary_Private_Use_Area-B        10100,10100,01011,-
No_Block 2fe0 10
No_Block 61 01
No_Block 10ffff 01
No_Block e0080 10
\p{In_Basic Latin} true
\p{in-basic-latin} true
\p{INBASICLATIN} true
\p{^In_Basic_Latin} false
bool(true)
string(6) "αβγ"
