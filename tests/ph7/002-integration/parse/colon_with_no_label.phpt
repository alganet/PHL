--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `:` in an argument or a group with no label before it names the colon
--FILE--
<?php
function f(...$a) { return count($a); }
$x = null; $y = 0;
foreach ([
    'f(1: 2);',
    'f($r: 1);',
    'f(a::b: 1);',
    'f(a: b: 1);',
    'f(a: 1 : 2);',
    'f(a: : 1);',
    'f(a: 1, : 2);',
    'f(: 1);',
    'f((a: 1));',
    'echo (a: 1);',
    'f(1 2: 3);',
    'echo f(a: $x ?? 0 ? 1 : 2, b: $y ?: 3, c: fn(): int => 1), "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"f(1: 2);": syntax error, unexpected token ":", expecting ")" @1
"f($r: 1);": syntax error, unexpected token ":", expecting ")" @1
"f(a::b: 1);": syntax error, unexpected token ":", expecting ")" @1
"f(a: b: 1);": syntax error, unexpected token ":", expecting ")" @1
"f(a: 1 : 2);": syntax error, unexpected token ":", expecting ")" @1
"f(a: : 1);": syntax error, unexpected token ":" @1
"f(a: 1, : 2);": syntax error, unexpected token ":", expecting ")" @1
"f(: 1);": syntax error, unexpected token ":" @1
"f((a: 1));": syntax error, unexpected token ":" @1
"echo (a: 1);": syntax error, unexpected token ":" @1
"f(1 2: 3);": syntax error, unexpected integer "2", expecting ")" @1
3
