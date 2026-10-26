--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parameter list that never closes is read for its errors before anything after it
--FILE--
<?php
foreach ([
    'function f ( $a = 1 ; }',
    'function f ( $a , $b : static ; }',
    'function f ( $a $b ; }',
    'function f ( ; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"function f ( $a = 1 ; }": syntax error, unexpected token ";", expecting ")" @1
"function f ( $a , $b : static ; }": syntax error, unexpected token ":", expecting ")" @1
"function f ( $a $b ; }": syntax error, unexpected variable "$b", expecting ")" @1
"function f ( ; }": syntax error, unexpected token ";", expecting variable @1
