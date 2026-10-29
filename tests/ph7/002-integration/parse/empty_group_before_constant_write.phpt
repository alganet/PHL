--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `( )` holding nothing is named before a write to a constant after it
--FILE--
<?php
foreach ([
    '$x = ( ) $b . ( bool = ) $c ;',
    '$x = ( ) + FOO = 1 ;',
    '$x = f( ( ) , A = 1 ) ;',
    '$x = f() + FOO = 1 ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = ( ) $b . ( bool = ) $c ;": syntax error, unexpected token ")" @1
"$x = ( ) + FOO = 1 ;": syntax error, unexpected token ")" @1
"$x = f( ( ) , A = 1 ) ;": syntax error, unexpected token ")" @1
"$x = f() + FOO = 1 ;": syntax error, unexpected token "=" @1
