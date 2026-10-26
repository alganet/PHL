--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A bare list word inside a call in a list() element is a label, not a nested target
--FILE--
<?php
foreach ([
    'list ( $a , $b ( list ) ) = $arr ;',
    'list ( $a , $b ( , list ) ) = $arr ;',
    'list ( $a , list , $b ) = $arr ;',
    'list ( $a , list ( $b , list ) ) = $arr ;',
    'list ( $a , $b [ list ] ) = $arr ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"list ( $a , $b ( list ) ) = $arr ;": syntax error, unexpected token ")", expecting ":" @1
"list ( $a , $b ( , list ) ) = $arr ;": syntax error, unexpected token "," @1
"list ( $a , list , $b ) = $arr ;": syntax error, unexpected token ",", expecting "(" @1
"list ( $a , list ( $b , list ) ) = $arr ;": syntax error, unexpected token ")", expecting "(" @1
"list ( $a , $b [ list ] ) = $arr ;": syntax error, unexpected token "]", expecting "(" @1
