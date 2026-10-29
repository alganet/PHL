--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A token where `yield from` wanted its operand is named wanting nothing
--FILE--
<?php
foreach ([
    'function g() { return yield from -> h ( ) ; }',
    'function g() { echo yield from -> h; }',
    'function g() { return yield -> h; }',
    'function g() { return yield from = 1; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"function g() { return yield from -> h ( ) ; }": syntax error, unexpected token "->" @1
"function g() { echo yield from -> h; }": syntax error, unexpected token "->" @1
"function g() { return yield -> h; }": syntax error, unexpected token "->", expecting ";" @1
"function g() { return yield from = 1; }": syntax error, unexpected token "=" @1
