--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Inside a list left open, an empty call argument and an operator owed its operand before a closer are named
--FILE--
<?php
foreach ([
    'list ( $a ( , $b ) = $arr ;',
    '[ $a ( , 1 ;',
    '[ f( 1, , 2 ;',
    'list ( $a , list ( , $b = ) = $arr ;',
    '[ ( 1 + ) ;',
    '[ $a + ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"list ( $a ( , $b ) = $arr ;": syntax error, unexpected token "," @1
"[ $a ( , 1 ;": syntax error, unexpected token "," @1
"[ f( 1, , 2 ;": syntax error, unexpected token ",", expecting ")" @1
"list ( $a , list ( , $b = ) = $arr ;": syntax error, unexpected token ")" @1
"[ ( 1 + ) ;": syntax error, unexpected token ")" @1
"[ $a + ) ;": Unclosed '[' does not match ')' @1
