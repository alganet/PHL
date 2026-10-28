--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A label with nothing after it is refused at its own comma, ahead of an empty argument after it
--FILE--
<?php
foreach ([
    "f ( a : , , b : 2 ) ;",
    "f ( x , a :\n , , 2 ) ;",
    "f ( 1 , , ) ;",
    "f ( a : 1 , , ) ;",
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"f ( a : , , b : 2 ) ;": syntax error, unexpected token "," @1
"f ( x , a :\n , , 2 ) ;": syntax error, unexpected token "," @2
"f ( 1 , , ) ;": syntax error, unexpected token ",", expecting ")" @1
"f ( a : 1 , , ) ;": syntax error, unexpected token ",", expecting ")" @1
