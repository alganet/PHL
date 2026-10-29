--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An array entry's key is read before its missing value is named
--FILE--
<?php
foreach ([
    '$a = [ 1 , "k" 2 => , 3 ] ;',
    '$a = [ "k" 2 => ] ;',
    '$a = array( "k" 2 => ) ;',
    '$a = [ 1 => , 2 ] ;',
    '$a = [ $x + => ] ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$a = [ 1 , \"k\" 2 => , 3 ] ;": syntax error, unexpected integer "2", expecting "]" @1
"$a = [ \"k\" 2 => ] ;": syntax error, unexpected integer "2", expecting "]" @1
"$a = array( \"k\" 2 => ) ;": syntax error, unexpected integer "2", expecting ")" @1
"$a = [ 1 => , 2 ] ;": syntax error, unexpected token "," @1
"$a = [ $x + => ] ;": syntax error, unexpected token "=>" @1
