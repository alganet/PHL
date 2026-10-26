--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Tokens after a nested list() are refused even when the outer list never reaches its =
--FILE--
<?php
foreach ([
    'list ( $a , list ( , $b ) $arr = ) ;',
    'list ( $a , list ( , $b ) => ) = $arr ;',
    'list ( list ( $b ) => $c ) = $d ;',
    'list ( $a , list ( , $b ) ? ) = $arr ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
list ( "k" => list ( $b ) ) = ["k" => [3]];
echo $b, "\n";
--EXPECT--
"list ( $a , list ( , $b ) $arr = ) ;": syntax error, unexpected variable "$arr", expecting ")" @1
"list ( $a , list ( , $b ) => ) = $arr ;": syntax error, unexpected token "=>", expecting ")" @1
"list ( list ( $b ) => $c ) = $d ;": syntax error, unexpected token "=>", expecting ")" @1
"list ( $a , list ( , $b ) ? ) = $arr ;": syntax error, unexpected token "?", expecting ")" @1
3
