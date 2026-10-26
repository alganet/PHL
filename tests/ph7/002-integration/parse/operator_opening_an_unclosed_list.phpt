--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An operator opening an element or an argument of an unclosed list is named there
--FILE--
<?php
foreach ([
    '$x = [ = 1 ;',
    '$x = [ 1, * 2 ;',
    '$x = array( = 1 ;',
    '$x = [ f( = 1 ;',
    '$x = [ f( 1, => 1 ;',
    '$x = [ $a[ ? 1 ;',
    'for ( $i ( = 0 ; ; ) {}',
    'while ( [ . 1 ;',
    'if ( f( 1, = {',
    'if ( array( = 1 {',
    '$x = [ - 1, ! 2 ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = [ = 1 ;": syntax error, unexpected token "=", expecting "]" @1
"$x = [ 1, * 2 ;": syntax error, unexpected token "*", expecting "]" @1
"$x = array( = 1 ;": syntax error, unexpected token "=", expecting ")" @1
"$x = [ f( = 1 ;": syntax error, unexpected token "=" @1
"$x = [ f( 1, => 1 ;": syntax error, unexpected token "=>", expecting ")" @1
"$x = [ $a[ ? 1 ;": syntax error, unexpected token "?", expecting "]" @1
"for ( $i ( = 0 ; ; ) {}": syntax error, unexpected token "=" @1
"while ( [ . 1 ;": syntax error, unexpected token ".", expecting "]" @1
"if ( f( 1, = {": syntax error, unexpected token "=", expecting ")" @1
"if ( array( = 1 {": syntax error, unexpected token "=", expecting ")" @1
"$x = [ - 1, ! 2 ;": syntax error, unexpected token ";", expecting "]" @1
