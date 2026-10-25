--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray yield from is named as the one token php's scanner reads
--FILE--
<?php
foreach ([
    'function g1() { yield 1 => 2 yield from [3]; }',
    '$z yield from gen();',
    'function g2() { 1 YIELD FROM [3]; }',
    'function g3() { 1 yield 2; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"function g1() { yield 1 => 2 yield from [3]; }": syntax error, unexpected token "yield from" @1
"$z yield from gen();": syntax error, unexpected token "yield from" @1
"function g2() { 1 YIELD FROM [3]; }": syntax error, unexpected token "yield from" @1
"function g3() { 1 yield 2; }": syntax error, unexpected token "yield" @1
