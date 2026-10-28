--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A token after a nested list() inside a literal left open is named, wanting the enclosing closer
--FILE--
<?php
foreach ([
    'list ( $a , list ( , $b ) ( ) = $arr ;',
    'list ( $a , list ( , $b ) 1 = $arr ;',
    '[ $a , list ( $b ) ( ;',
    'array ( 1 , list ( $b ) ( ;',
    'list ( $a , list ( $b ) , $c = $arr ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"list ( $a , list ( , $b ) ( ) = $arr ;": syntax error, unexpected token "(", expecting ")" @1
"list ( $a , list ( , $b ) 1 = $arr ;": syntax error, unexpected integer "1", expecting ")" @1
"[ $a , list ( $b ) ( ;": syntax error, unexpected token "(", expecting "]" @1
"array ( 1 , list ( $b ) ( ;": syntax error, unexpected token "(", expecting ")" @1
"list ( $a , list ( $b ) , $c = $arr ;": syntax error, unexpected token ";", expecting ")" @1
