--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `( )` holding nothing is named before a reserved word refused after it
--FILE--
<?php
foreach ([
    '$x = ( ) $d . ( array array ) $e ;',
    '$x = ( int ) $a . ( string ) $b . ( bool ) $c . ( ) $d . ( array array ) $e . ( object ) $f ;',
    '$x = f() . ( array array );',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = ( ) $d . ( array array ) $e ;": syntax error, unexpected token ")" @1
"$x = ( int ) $a . ( string ) $b . ( bool ) $c . ( ) $d . ( array array ) $e . ( object ) $f ;": syntax error, unexpected token ")" @1
"$x = f() . ( array array );": syntax error, unexpected token "array", expecting "(" @1
