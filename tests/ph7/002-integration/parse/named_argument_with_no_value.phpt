--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A named argument with no value is php's parse error at the token after its colon
--FILE--
<?php
foreach ([
    'f(a:);',
    'f(a:, b: 1);',
    'f(1, a:);',
    '$o->m(a:);',
    'new A(a:);',
    'new class(a:) {};',
    'new class(a:, b: 1) {};',
    'function h($a, $b) { return $a - $b; } echo h(b: 1, a: 3), "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"f(a:);": syntax error, unexpected token ")" @1
"f(a:, b: 1);": syntax error, unexpected token "," @1
"f(1, a:);": syntax error, unexpected token ")" @1
"$o->m(a:);": syntax error, unexpected token ")" @1
"new A(a:);": syntax error, unexpected token ")" @1
"new class(a:) {};": syntax error, unexpected token ")" @1
"new class(a:, b: 1) {};": syntax error, unexpected token "," @1
2
