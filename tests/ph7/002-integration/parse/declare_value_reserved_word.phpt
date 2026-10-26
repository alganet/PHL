--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reserved word no value opens with is refused in a declare value
--FILE--
<?php
foreach ([
    'declare ( ticks = public 1 ) { }',
    'declare ( ticks = echo ) { }',
    'declare ( ticks = 1 + if ) ;',
    'declare ( ticks = fn ) ;',
    'declare ( ticks = function ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"declare ( ticks = public 1 ) { }": syntax error, unexpected token "public" @1
"declare ( ticks = echo ) { }": syntax error, unexpected token "echo" @1
"declare ( ticks = 1 + if ) ;": syntax error, unexpected token "if" @1
"declare ( ticks = fn ) ;": syntax error, unexpected token ")", expecting "(" @1
"declare ( ticks = function ) ;": syntax error, unexpected token ")", expecting "(" @1
