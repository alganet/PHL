--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A named argument with nothing after its label is refused at its comma, ahead of what follows
--FILE--
<?php
foreach ([
    'f ( b : , 2 3 ) ;',
    'f ( a : 1 , b : , 2 ... $rest ) ;',
    'f ( b : , $x $y ) ;',
    'new X( b : , 1 2 );',
    'f ( $a ? b : , 2 ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"f ( b : , 2 3 ) ;": syntax error, unexpected token "," @1
"f ( a : 1 , b : , 2 ... $rest ) ;": syntax error, unexpected token "," @1
"f ( b : , $x $y ) ;": syntax error, unexpected token "," @1
"new X( b : , 1 2 );": syntax error, unexpected token "," @1
"f ( $a ? b : , 2 ) ;": syntax error, unexpected token "," @1
