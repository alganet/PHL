--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
`yield from` with no iterable is php's parse error at the token there
--FILE--
<?php
foreach ([
    'function g1() { yield from; }',
    'function g2() { f(yield from); }',
    'function g3() { return yield from; }',
    'function g4() { yield from [1, 2]; } foreach (g4() as $v) echo $v; echo "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"function g1() { yield from; }": syntax error, unexpected token ";" @1
"function g2() { f(yield from); }": syntax error, unexpected token ")" @1
"function g3() { return yield from; }": syntax error, unexpected token ";" @1
12
