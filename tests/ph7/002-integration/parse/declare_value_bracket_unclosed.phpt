--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A bracket nothing closes in a declare's value is read as php reads an expression: a crossing closer, a `;` the bracket refuses, the end
--FILE--
<?php
foreach ([
    'declare(a = [1 );',
    'declare(ticks = (1 ];',
    "declare(a = [1\n);",
    'declare(a = [1, (2 );',
    'declare(a = [f(1 ;',
    'declare(a = (1 ;',
    'declare(a = [1 2 );',
    'declare(a = [1',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"declare(a = [1 );": Unclosed '[' does not match ')' @1
"declare(ticks = (1 ];": Unclosed '(' does not match ']' @1
"declare(a = [1\n);": Unclosed '[' on line 1 does not match ')' @2
"declare(a = [1, (2 );": syntax error, unexpected token ";", expecting "]" @1
"declare(a = [f(1 ;": syntax error, unexpected token ";", expecting ")" @1
"declare(a = (1 ;": syntax error, unexpected token ";" @1
"declare(a = [1 2 );": syntax error, unexpected integer "2", expecting "]" @1
"declare(a = [1": Unclosed '[' @1
