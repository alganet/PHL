--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A second `=>` in an element of a literal left open is named wanting the literal's closer
--FILE--
<?php
foreach ([
    'list ( "a" => $x , "b" => [ $y , $z ] = $arr => ;',
    '[ "a" => $x => ;',
    'array ( "a" => $x => ;',
    '[ fn() => 1 => 2 ;',
    'function g() { [ yield 1 => 2 => 3 ; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"list ( \"a\" => $x , \"b\" => [ $y , $z ] = $arr => ;": syntax error, unexpected token "=>", expecting ")" @1
"[ \"a\" => $x => ;": syntax error, unexpected token "=>", expecting "]" @1
"array ( \"a\" => $x => ;": syntax error, unexpected token "=>", expecting ")" @1
"[ fn() => 1 => 2 ;": syntax error, unexpected token ";", expecting "]" @1
"function g() { [ yield 1 => 2 => 3 ; }": syntax error, unexpected token ";", expecting "]" @1
