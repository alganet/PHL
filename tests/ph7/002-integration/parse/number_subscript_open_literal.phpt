--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `[` after a number in a literal left open is named, before the statement's end
--FILE--
<?php
foreach ([
    '$x = [ 2 [ 3 ] ;',
    '$x = [ 1 , [ 2 [ 3 ] ] ;',
    '$x = array( 2 [ 3 ] ;',
    'f( [ 1.5 [ 3 ] ;',
    '$x = [ "s"[0] ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = [ 2 [ 3 ] ;": syntax error, unexpected token "[", expecting "]" @1
"$x = [ 1 , [ 2 [ 3 ] ] ;": syntax error, unexpected token "[", expecting "]" @1
"$x = array( 2 [ 3 ] ;": syntax error, unexpected token "[", expecting ")" @1
"f( [ 1.5 [ 3 ] ;": syntax error, unexpected token "[", expecting "]" @1
"$x = [ \"s\"[0] ;": syntax error, unexpected token ";", expecting "]" @1
