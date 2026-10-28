--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A token after a nested list() inside a list or an array literal wants the closer, not an =
--FILE--
<?php
foreach ([
    'list ( $a , list ( , $b ) { ) = $arr ;',
    'list ( "k" => list ( $b ) { ) = $arr ;',
    'list ( $a , list ( list ( $c ) { ) ) = $arr ;',
    'array ( $a , list ( $b ) { ) ;',
    '[ $a , list ( $b ) { ] ;',
    '[ "k" => list ( $b ) 1 ] = $x ;',
    '$x = [ list ( $b ) + 1 ] ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$x = [ list ( $b ) = [2] ];
echo $b, "\n";
--EXPECT--
"list ( $a , list ( , $b ) { ) = $arr ;": syntax error, unexpected token "{", expecting ")" @1
"list ( \"k\" => list ( $b ) { ) = $arr ;": syntax error, unexpected token "{", expecting ")" @1
"list ( $a , list ( list ( $c ) { ) ) = $arr ;": syntax error, unexpected token "{", expecting ")" @1
"array ( $a , list ( $b ) { ) ;": syntax error, unexpected token "{", expecting ")" @1
"[ $a , list ( $b ) { ] ;": syntax error, unexpected token "{", expecting "]" @1
"[ \"k\" => list ( $b ) 1 ] = $x ;": syntax error, unexpected integer "1", expecting "]" @1
"$x = [ list ( $b ) + 1 ] ;": syntax error, unexpected token "+", expecting "]" @1
2
