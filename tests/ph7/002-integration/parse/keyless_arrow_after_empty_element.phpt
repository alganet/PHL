--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An element opening on => after an empty element is named over the empty element's fatal
--FILE--
<?php
foreach ([
    '$a = [ 1 , , => 2 , [ 3 "k" 4 ] ] ;',
    '$a = [ , => 2 ] ;',
    '$a = [ , 1 2 , => 3 ] ;',
    '$a = [ , 1 , => 2 ] ;',
    '$a = array( , => 2 ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$a = [ 1 , , => 2 , [ 3 \"k\" 4 ] ] ;": syntax error, unexpected token "=>", expecting "]" @1
"$a = [ , => 2 ] ;": syntax error, unexpected token "=>", expecting "]" @1
"$a = [ , 1 2 , => 3 ] ;": syntax error, unexpected integer "2", expecting "]" @1
"$a = [ , 1 , => 2 ] ;": syntax error, unexpected token "=>", expecting "]" @1
"$a = array( , => 2 ) ;": syntax error, unexpected token "=>", expecting ")" @1
