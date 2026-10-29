--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A call's or a construct's list opening on a comma is named before a closer crossing it
--FILE--
<?php
foreach ([
    'isset ( , $b [ 0 ) ;',
    'unset ( , $b [ 0 ) ;',
    'f( 1, g( , [ ) ;',
    'f( 1 ] );',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"isset ( , $b [ 0 ) ;": syntax error, unexpected token "," @1
"unset ( , $b [ 0 ) ;": syntax error, unexpected token "," @1
"f( 1, g( , [ ) ;": syntax error, unexpected token "," @1
"f( 1 ] );": Unclosed '(' does not match ']' @1
