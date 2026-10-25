--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An arrow function with nothing after its => is refused at the token there
--FILE--
<?php
foreach ([
    '$f = fn () => ;',
    'echo fn ($n) => ;',
    'f(fn () => );',
    '$a = [fn () => ];',
    '$a = [1 => fn () => , 2];',
    '$f = static fn () => ;',
    '$f = fn () => fn () => ;',
    'echo match(1) { 1 => fn () => };',
    '$f = fn () => fn () => 5; echo $f()(), "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$f = fn () => ;": syntax error, unexpected token ";" @1
"echo fn ($n) => ;": syntax error, unexpected token ";" @1
"f(fn () => );": syntax error, unexpected token ")" @1
"$a = [fn () => ];": syntax error, unexpected token "]" @1
"$a = [1 => fn () => , 2];": syntax error, unexpected token "," @1
"$f = static fn () => ;": syntax error, unexpected token ";" @1
"$f = fn () => fn () => ;": syntax error, unexpected token ";" @1
"echo match(1) { 1 => fn () => };": syntax error, unexpected token "}" @1
5
