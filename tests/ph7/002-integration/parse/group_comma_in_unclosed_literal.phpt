--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A comma in a group inside an unclosed literal is named before the literal's end
--FILE--
<?php
foreach ([
    'list ( ( $a , list ( , $b ) ) = $arr ;',
    '$x = [ ( $a , 1 ) ;',
    '$x = array( ( 1, 2 ;',
    '$x = [ 1 + ( 1, 2 ;',
    '$x = [ f( $a , 1 ;',
    '$x = [ fn ( $a, $b ) => 1 ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"list ( ( $a , list ( , $b ) ) = $arr ;": syntax error, unexpected token "," @1
"$x = [ ( $a , 1 ) ;": syntax error, unexpected token "," @1
"$x = array( ( 1, 2 ;": syntax error, unexpected token "," @1
"$x = [ 1 + ( 1, 2 ;": syntax error, unexpected token "," @1
"$x = [ f( $a , 1 ;": syntax error, unexpected token ";", expecting ")" @1
"$x = [ fn ( $a, $b ) => 1 ;": syntax error, unexpected token ";", expecting "]" @1
