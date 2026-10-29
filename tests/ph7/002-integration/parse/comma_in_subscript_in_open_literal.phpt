--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A comma in a subscript inside a literal left open is named wanting the ]
--FILE--
<?php
foreach ([
    '$g = [ $x [ , ... $r ] ;',
    '$a = [ 1 , "k" [ 2 , ... $b ] ;',
    '$a = [ f( 1 , 2 ) [ 3 , 4 ;',
    '$a = [ $x [ 1 2 , ] ;',
    '$a = [ [ 2 , 3 ] ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$g = [ $x [ , ... $r ] ;": syntax error, unexpected token ",", expecting "]" @1
"$a = [ 1 , \"k\" [ 2 , ... $b ] ;": syntax error, unexpected token ",", expecting "]" @1
"$a = [ f( 1 , 2 ) [ 3 , 4 ;": syntax error, unexpected token ",", expecting "]" @1
"$a = [ $x [ 1 2 , ] ;": syntax error, unexpected integer "2", expecting "]" @1
"$a = [ [ 2 , 3 ] ;": syntax error, unexpected token ";", expecting "]" @1
