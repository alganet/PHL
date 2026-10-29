--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A & in the arguments of a call to a function named like a type wants the )
--FILE--
<?php
foreach ([
    '$f = int ( $a , & $b ) ;',
    'float ( 1, & ) ;',
    'true ( $a , & $b ) ;',
    '$x = ( int ) ( $a , 1 ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$f = int ( $a , & $b ) ;": syntax error, unexpected token "&", expecting ")" @1
"float ( 1, & ) ;": syntax error, unexpected token "&", expecting ")" @1
"true ( $a , & $b ) ;": syntax error, unexpected token "&", expecting ")" @1
"$x = ( int ) ( $a , 1 ) ;": syntax error, unexpected token "," @1
