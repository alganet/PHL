--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A ; inside a braced name or a construct's operand left open is named, not the end of the file
--FILE--
<?php
foreach ([
    '$v = ${ 1 ;',
    '$v = ${ f ( ) ;',
    '$v = $a -> { throw 1 ;',
    '$v = $a ?-> b ( ) ?-> { c ?? throw new E ( "x" ) ;',
    '$v = $a -> { print 1 ;',
    'f( throw 1 ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$v = ${ 1 ;": syntax error, unexpected token ";" @1
"$v = ${ f ( ) ;": syntax error, unexpected token ";" @1
"$v = $a -> { throw 1 ;": syntax error, unexpected token ";" @1
"$v = $a ?-> b ( ) ?-> { c ?? throw new E ( \"x\" ) ;": syntax error, unexpected token ";" @1
"$v = $a -> { print 1 ;": syntax error, unexpected token ";" @1
"f( throw 1 ;": syntax error, unexpected token ";", expecting ")" @1
