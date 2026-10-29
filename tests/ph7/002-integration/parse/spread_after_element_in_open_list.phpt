--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `...` right after an element of a list left open is named wanting the list's closer
--FILE--
<?php
foreach ([
    '$a = [ 1 , "k" => 2 , , $b ... ; 3 , 4 ] ] ;',
    'f( $b ... ;',
    '$a = array( $b ... ;',
    '$a = ( $b ... ;',
    '$a = [ f(...) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$a = [ 1 , \"k\" => 2 , , $b ... ; 3 , 4 ] ] ;": syntax error, unexpected token "...", expecting "]" @1
"f( $b ... ;": syntax error, unexpected token "...", expecting ")" @1
"$a = array( $b ... ;": syntax error, unexpected token "...", expecting ")" @1
"$a = ( $b ... ;": syntax error, unexpected token "..." @1
"$a = [ f(...) ;": syntax error, unexpected token ";", expecting "]" @1
