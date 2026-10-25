--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Each element of a global statement after a comma is a variable, or php's parse error
--FILE--
<?php
foreach ([
    'function f1() { global $a, { }; }',
    'function f2() { global $a, 1; }',
    'function f3() { global $a, b; }',
    'function f4() { global $a, ($b); }',
    'function f5() { global $a, $b, [$c]; }',
    'function f6() { global $a, &$b; }',
    '$g = 1; function f7() { global $g, $h; return $g; } echo f7(), "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"function f1() { global $a, { }; }": syntax error, unexpected token "{", expecting variable or "$" @1
"function f2() { global $a, 1; }": syntax error, unexpected integer "1", expecting variable or "$" @1
"function f3() { global $a, b; }": syntax error, unexpected identifier "b", expecting variable or "$" @1
"function f4() { global $a, ($b); }": syntax error, unexpected token "(", expecting variable or "$" @1
"function f5() { global $a, $b, [$c]; }": syntax error, unexpected token "[", expecting variable or "$" @1
"function f6() { global $a, &$b; }": syntax error, unexpected token "&", expecting variable or "$" @1
1
