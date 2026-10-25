--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reserved word opening a `for` clause names what the clause wanted
--FILE--
<?php
foreach ([
    'for ( $i = 0 , $j = 1 ; $i < 10 ; if ++ , $j -- ) { }',
    'for (if; ;) {}',
    'for (; if; ) {}',
    'for (; ; echo) {}',
    '(if);',
    'for ($i = 0; $i < 2; $i++) echo $i; echo "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"for ( $i = 0 , $j = 1 ; $i < 10 ; if ++ , $j -- ) { }": syntax error, unexpected token "if", expecting ")" @1
"for (if; ;) {}": syntax error, unexpected token "if", expecting ";" @1
"for (; if; ) {}": syntax error, unexpected token "if", expecting ";" @1
"for (; ; echo) {}": syntax error, unexpected token "echo", expecting ")" @1
"(if);": syntax error, unexpected token "if" @1
01
