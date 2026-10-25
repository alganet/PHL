--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reserved word after a class constant's const is its name, and the = is wanted after it
--FILE--
<?php
foreach ([
    'class A { const const C = 1; }',
    'class A { const public final F = 2; }',
    'class A { const function f = 1; }',
    'class A { const list C = 1; }',
    'class A { const const; }',
    'class A { const C = 1, D; }',
    'class A { const C = 1, const D = 2; }',
    'class A { const C; }',
    'class A { const array C = []; }',
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": compiled\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
class CrwOk { const list = 1, match = 2; const int const = 3; const static = 4; }
echo CrwOk::list + CrwOk::match + CrwOk::const + CrwOk::static, "\n";
--EXPECT--
"class A { const const C = 1; }": syntax error, unexpected identifier "C", expecting "=" @1
"class A { const public final F = 2; }": syntax error, unexpected token "final", expecting "=" @1
"class A { const function f = 1; }": syntax error, unexpected identifier "f", expecting "=" @1
"class A { const list C = 1; }": syntax error, unexpected identifier "C", expecting "=" @1
"class A { const const; }": syntax error, unexpected token ";", expecting "=" @1
"class A { const C = 1, D; }": syntax error, unexpected token ";", expecting "=" @1
"class A { const C = 1, const D = 2; }": syntax error, unexpected identifier "D", expecting "=" @1
"class A { const C; }": syntax error, unexpected token ";" @1
"class A { const array C = []; }": compiled
10
