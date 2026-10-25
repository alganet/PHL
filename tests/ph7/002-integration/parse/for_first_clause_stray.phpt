--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray token opening a for statement's first clause wants its ;
--FILE--
<?php
foreach ([
    'for ( { $i = 0; ;) {}',
    'for ( => ;;) {}',
    'for ( : ;;) {}',
    'for ($i = 0; { ;) {}',
    'for (;; {) {}',
    'while ( { ) {}',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"for ( { $i = 0; ;) {}": syntax error, unexpected token "{", expecting ";" @1
"for ( => ;;) {}": syntax error, unexpected token "=>", expecting ";" @1
"for ( : ;;) {}": syntax error, unexpected token ":", expecting ";" @1
"for ($i = 0; { ;) {}": syntax error, unexpected token "{", expecting ";" @1
"for (;; {) {}": syntax error, unexpected token "{", expecting ")" @1
"while ( { ) {}": syntax error, unexpected token "{" @1
