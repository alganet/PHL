--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A yielded value after its key is an expression, which no `&` opens
--FILE--
<?php
foreach ([
    'function g1() { yield 1 => & 2 ; }',
    'function g2() { yield 1 => & $x ; }',
    '$f = fn() => yield 1 => & $x;',
    'function g3() { f(yield 1 => & $x); }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
function &g() { $x = 1; yield 'k' => $x; }
foreach (g() as $k => &$v) { echo $k, $v, "\n"; }
--EXPECT--
"function g1() { yield 1 => & 2 ; }": syntax error, unexpected token "&" @1
"function g2() { yield 1 => & $x ; }": syntax error, unexpected token "&" @1
"$f = fn() => yield 1 => & $x;": syntax error, unexpected token "&" @1
"function g3() { f(yield 1 => & $x); }": syntax error, unexpected token "&" @1
k1
