--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A ( ) holding nothing is named before a group's comma after it
--FILE--
<?php
foreach ([
    '$x = ( ) $a . ( string , ) $b ;',
    '$x = ( ) . ( 1 , 2 ) ;',
    '$x = ( ( ) , 1 ) ;',
    '$x = f( ) . ( 1 , 2 ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = ( ) $a . ( string , ) $b ;": syntax error, unexpected token ")" @1
"$x = ( ) . ( 1 , 2 ) ;": syntax error, unexpected token ")" @1
"$x = ( ( ) , 1 ) ;": syntax error, unexpected token ")" @1
"$x = f( ) . ( 1 , 2 ) ;": syntax error, unexpected token "," @1
