--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A group closed inside one still open is read before two operands side by side
--FILE--
<?php
foreach ([
    '$x = ( int ( $a . ( string ) $b . ( bool ) $c . ) float ) $d ;',
    '$x = ( f ( $a . ) $b ) ;',
    '$x = ( ( $a . ) float ) ;',
    '$x = ( f ( 1 ) $b ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = ( int ( $a . ( string ) $b . ( bool ) $c . ) float ) $d ;": syntax error, unexpected token ")" @1
"$x = ( f ( $a . ) $b ) ;": syntax error, unexpected token ")" @1
"$x = ( ( $a . ) float ) ;": syntax error, unexpected token ")" @1
"$x = ( f ( 1 ) $b ) ;": syntax error, unexpected variable "$b" @1
