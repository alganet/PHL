--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A new or clone right after an operand is named before any later error in the expression
--FILE--
<?php
foreach ([
    '$v = $a new b ( ) ?-> c ?? throw ?-> E ( "x" ) ;',
    '$v = $a ?-> b ( ) ?-> c new throw ?? E ( "x" ) ;',
    '$s = new ( getClass ( ) ) ( 1 , 2 new ; $t = ) static ;',
    '$a clone $b ?-> ;',
    '$a and new A ?-> ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$v = $a new b ( ) ?-> c ?? throw ?-> E ( \"x\" ) ;": syntax error, unexpected token "new" @1
"$v = $a ?-> b ( ) ?-> c new throw ?? E ( \"x\" ) ;": syntax error, unexpected token "new" @1
"$s = new ( getClass ( ) ) ( 1 , 2 new ; $t = ) static ;": syntax error, unexpected token "new", expecting ")" @1
"$a clone $b ?-> ;": syntax error, unexpected token "clone" @1
"$a and new A ?-> ;": syntax error, unexpected token "?->" @1
