--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `;` inside a foreach destructuring target is php's parse error at it
--FILE--
<?php
foreach ([
    'foreach ( $a as [ $b , ; ] ) ;',
    'foreach ( $a as $k => [ $b , ; ] ) : endforeach $c',
    'foreach ( $a as list( $b , ; ) ) ;',
    'foreach ( $a as [ $b + , ; ] ) ;',
    'foreach ( [[1]] as [ $b ] ) echo $b, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"foreach ( $a as [ $b , ; ] ) ;": syntax error, unexpected token ";", expecting "]" @1
"foreach ( $a as $k => [ $b , ; ] ) : endforeach $c": syntax error, unexpected token ";", expecting "]" @1
"foreach ( $a as list( $b , ; ) ) ;": syntax error, unexpected token ";", expecting ")" @1
"foreach ( $a as [ $b + , ; ] ) ;": syntax error, unexpected token "," @1
1
