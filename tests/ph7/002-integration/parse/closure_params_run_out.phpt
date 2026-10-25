--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure or arrow function whose parameter list the input ends in reports the parameters' own error
--FILE--
<?php
foreach ([
    'echo fn (;',
    'echo fn ($a, ;',
    'echo function (;',
    'echo function ($a, ;',
    'echo static function (1;',
    'echo fn ($a $b',
    'echo fn ($a',
    'function f(;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"echo fn (;": syntax error, unexpected token ";", expecting variable @1
"echo fn ($a, ;": syntax error, unexpected token ";", expecting variable @1
"echo function (;": syntax error, unexpected token ";", expecting variable @1
"echo function ($a, ;": syntax error, unexpected token ";", expecting variable @1
"echo static function (1;": syntax error, unexpected integer "1", expecting variable @1
"echo fn ($a $b": syntax error, unexpected variable "$b", expecting ")" @1
"echo fn ($a": Unclosed '(' @1
"function f(;": syntax error, unexpected token ";", expecting variable @1
