--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
unset(...) and do ... while (...) take a `;` and nothing else
--FILE--
<?php
foreach ([
    'unset($a) isset($c);',
    'unset($a) $b;',
    'unset($a) echo 1;',
    'unset($a), $b;',
    'unset($a) foo();',
    'if (1) unset($a) $b;',
    'if (1) { unset($a) }',
    'switch (1) { case 1: unset($a) case 2: }',
    'do {} while (0) $b;',
    'do echo 1; while (0) echo 2;',
    'if (1) { do {} while (0) }',
    '$a = 1; unset($a); var_dump(isset($a));',
    '$n = 0; do { $n++; } while ($n < 3); echo $n, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"unset($a) isset($c);": syntax error, unexpected token "isset", expecting ";" @1
"unset($a) $b;": syntax error, unexpected variable "$b", expecting ";" @1
"unset($a) echo 1;": syntax error, unexpected token "echo", expecting ";" @1
"unset($a), $b;": syntax error, unexpected token ",", expecting ";" @1
"unset($a) foo();": syntax error, unexpected identifier "foo", expecting ";" @1
"if (1) unset($a) $b;": syntax error, unexpected variable "$b", expecting ";" @1
"if (1) { unset($a) }": syntax error, unexpected token "}", expecting ";" @1
"switch (1) { case 1: unset($a) case 2: }": syntax error, unexpected token "case", expecting ";" @1
"do {} while (0) $b;": syntax error, unexpected variable "$b", expecting ";" @1
"do echo 1; while (0) echo 2;": syntax error, unexpected token "echo", expecting ";" @1
"if (1) { do {} while (0) }": syntax error, unexpected token "}", expecting ";" @1
bool(false)
3
