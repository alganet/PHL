--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An empty argument is named before two operands side by side after it
--FILE--
<?php
foreach ([
    'f ( , 1 2 ) ;',
    'define ( , "C" 3 ) ;',
    'f ( 1 , , 2 3 ) ;',
    'f ( g( , 1 ) 2 ) ;',
    'new ( getClass ( , ) ( 1 ) 2 ) ;',
    'f ( 1 2 , , 3 ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"f ( , 1 2 ) ;": syntax error, unexpected token "," @1
"define ( , \"C\" 3 ) ;": syntax error, unexpected token "," @1
"f ( 1 , , 2 3 ) ;": syntax error, unexpected token ",", expecting ")" @1
"f ( g( , 1 ) 2 ) ;": syntax error, unexpected token "," @1
"new ( getClass ( , ) ( 1 ) 2 ) ;": syntax error, unexpected token "," @1
"f ( 1 2 , , 3 ) ;": syntax error, unexpected integer "2", expecting ")" @1
