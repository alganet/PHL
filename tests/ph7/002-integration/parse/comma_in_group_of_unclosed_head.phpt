--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A comma in a grouping paren inside a control head left open is named before the head runs out
--FILE--
<?php
foreach ([
    'for ( $i = ( 0 , $j = 1 ; $i < 10 ; $i ++ , $j -- ) { }',
    'for ( ( 0 , 1 ; ; ) {}',
    'if ( ( 1, 2 ) {}',
    'while ( f(1, (2, 3) ) {}',
    'for ( f(1, 2), ( 3 ; ; ) {}',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"for ( $i = ( 0 , $j = 1 ; $i < 10 ; $i ++ , $j -- ) { }": syntax error, unexpected token "," @1
"for ( ( 0 , 1 ; ; ) {}": syntax error, unexpected token "," @1
"if ( ( 1, 2 ) {}": syntax error, unexpected token "," @1
"while ( f(1, (2, 3) ) {}": syntax error, unexpected token "," @1
"for ( f(1, 2), ( 3 ; ; ) {}": syntax error, unexpected token ";" @1
