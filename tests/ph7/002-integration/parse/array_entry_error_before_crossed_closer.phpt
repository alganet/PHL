--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An array entry php refuses is named before a closer crossing a bracket after it
--FILE--
<?php
foreach ([
    '$x = [ $a , { $b ] ;',
    '[ $a , [ $b , $c ] ] = [ 1 , [ { 2 , 3 ] ] ;',
    '$x = [ "k" => { 1 ];',
    '$x = [ , { ];',
    'f([ $a { 1 ) ]);',
    '$x = [ ( ];',
    '$x = [ $a ) ];',
    '$x = [ [ ( ] ];',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = [ $a , { $b ] ;": syntax error, unexpected token "{", expecting "]" @1
"[ $a , [ $b , $c ] ] = [ 1 , [ { 2 , 3 ] ] ;": syntax error, unexpected token "{", expecting "]" @1
"$x = [ \"k\" => { 1 ];": syntax error, unexpected token "{" @1
"$x = [ , { ];": syntax error, unexpected token "{", expecting "]" @1
"f([ $a { 1 ) ]);": syntax error, unexpected token "{", expecting "]" @1
"$x = [ ( ];": Unclosed '(' does not match ']' @1
"$x = [ $a ) ];": Unclosed '[' does not match ')' @1
"$x = [ [ ( ] ];": Unclosed '(' does not match ']' @1
