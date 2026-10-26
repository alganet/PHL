--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A ( or [ after a number or an increment in an unclosed head is named there
--FILE--
<?php
foreach ([
    'for ( $i = 0 ( , $j = 1 ; $i < 10 ; $i ++ ) { }',
    'for ( $i = 0 , $j = 1 ; $i < 10 ; $i ++ , $j -- ( ) { }',
    'for ( ; 1 [ ; ) {}',
    'if ( 0 ( { }',
    'while ( $i ++ [ ;',
    'foreach ( 1 ( as $v ) {}',
    'if ( f( 1 ( ) { }',
    'if ( $a[ 1 ( ) { }',
    'if ( ( 1 ( ) { }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"for ( $i = 0 ( , $j = 1 ; $i < 10 ; $i ++ ) { }": syntax error, unexpected token "(", expecting ";" @1
"for ( $i = 0 , $j = 1 ; $i < 10 ; $i ++ , $j -- ( ) { }": syntax error, unexpected token "(", expecting ")" @1
"for ( ; 1 [ ; ) {}": syntax error, unexpected token "[", expecting ";" @1
"if ( 0 ( { }": syntax error, unexpected token "(" @1
"while ( $i ++ [ ;": syntax error, unexpected token "[" @1
"foreach ( 1 ( as $v ) {}": syntax error, unexpected token "(" @1
"if ( f( 1 ( ) { }": syntax error, unexpected token "(", expecting ")" @1
"if ( $a[ 1 ( ) { }": syntax error, unexpected token "(", expecting "]" @1
"if ( ( 1 ( ) { }": syntax error, unexpected token "(" @1
