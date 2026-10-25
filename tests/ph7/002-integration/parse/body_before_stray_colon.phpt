--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A body before a stray colon is judged first: arrow function, closure, match, anonymous class
--FILE--
<?php
foreach ([
    'echo static fn 1 ($n) : int => 1;',
    'echo fn (int ...) $n : int => 1;',
    'echo fn ($n) array_sum int => : ($n);',
    'echo fn () {} : 1;',
    'echo function () { 1 2 } : 1;',
    'echo match(1) { , } : 1;',
    'echo new class { public $x = ; } : 1;',
    'echo fn () => 1 : 2;',
    'echo match(1) { default => "m" } ? "yes" : "no", (fn () => 3)(), "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"echo static fn 1 ($n) : int => 1;": syntax error, unexpected integer "1", expecting "(" @1
"echo fn (int ...) $n : int => 1;": syntax error, unexpected token ")", expecting variable @1
"echo fn ($n) array_sum int => : ($n);": syntax error, unexpected identifier "array_sum", expecting "=>" @1
"echo fn () {} : 1;": syntax error, unexpected token "{", expecting "=>" @1
"echo function () { 1 2 } : 1;": syntax error, unexpected integer "2" @1
"echo match(1) { , } : 1;": syntax error, unexpected token ",", expecting "}" @1
"echo new class { public $x = ; } : 1;": syntax error, unexpected token ";" @1
"echo fn () => 1 : 2;": syntax error, unexpected token ":", expecting "," or ";" @1
yes3
