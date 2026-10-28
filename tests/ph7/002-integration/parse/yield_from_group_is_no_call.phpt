--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A group after yield from is the operand's, not a call's argument list
--FILE--
<?php
foreach ([
    'function g1() { yield from ( gen ( ) ; }',
    'function g2() { yield from ( [ 3 ] ; }',
    'function g3() { yield from ( 1 , 2 ) ; }',
    'function g4() { $x = from ( 1 ; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
function g() { yield from ([1, 2]); }
foreach (g() as $v) { echo $v; }
echo "\n";
--EXPECT--
"function g1() { yield from ( gen ( ) ; }": syntax error, unexpected token ";" @1
"function g2() { yield from ( [ 3 ] ; }": syntax error, unexpected token ";" @1
"function g3() { yield from ( 1 , 2 ) ; }": syntax error, unexpected token "," @1
"function g4() { $x = from ( 1 ; }": syntax error, unexpected token ";", expecting ")" @1
12
