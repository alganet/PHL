--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A yield key with no value after its => is refused at the token there
--FILE--
<?php
foreach ([
    'function g1() { yield 1 => ; }',
    '$v = yield $k => ;',
    'function g2() { $x = (yield 1 => ); }',
    'function g3() { f(yield 1 => ); }',
    'function g4() { yield 1 => 2; } foreach (g4() as $k => $v) { echo $k, $v, "\n"; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"function g1() { yield 1 => ; }": syntax error, unexpected token ";" @1
"$v = yield $k => ;": syntax error, unexpected token ";" @1
"function g2() { $x = (yield 1 => ); }": syntax error, unexpected token ")" @1
"function g3() { f(yield 1 => ); }": syntax error, unexpected token ")" @1
12
