--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A named argument with no value is refused at its closer before what follows the call
--FILE--
<?php
foreach ([
    'g ( ... $args , c : ) 3 ;',
    'g ( c : ) $x ;',
    'echo g ( c : ) 3 ;',
    'g ( c : , 1 ) 3 ;',
    'g ( a: 1 ) 3 ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"g ( ... $args , c : ) 3 ;": syntax error, unexpected token ")" @1
"g ( c : ) $x ;": syntax error, unexpected token ")" @1
"echo g ( c : ) 3 ;": syntax error, unexpected token ")" @1
"g ( c : , 1 ) 3 ;": syntax error, unexpected token "," @1
"g ( a: 1 ) 3 ;": syntax error, unexpected integer "3" @1
