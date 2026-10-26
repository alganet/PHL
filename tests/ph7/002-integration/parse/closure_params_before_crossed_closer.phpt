--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure's parameters are read before a closer that crosses a bracket inside them
--FILE--
<?php
foreach ([
    '$g = static function ( $y use ( & $y ) { return ) ; } ;',
    '$g = function ( return use ( & $y ) { ) $y ; } ;',
    '$g = fn ( $y use ( & $y ) { return ) ;',
    '$g = static fn ( return { ) ;',
    '$g = function ( $y { ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$g = function ( $y = [1, 2] ) { return count($y); };
$h = fn ( $y = [1] ) => count($y);
echo $g(), $h(), "\n";
--EXPECT--
"$g = static function ( $y use ( & $y ) { return ) ; } ;": syntax error, unexpected token "use", expecting ")" @1
"$g = function ( return use ( & $y ) { ) $y ; } ;": syntax error, unexpected token "return", expecting variable @1
"$g = fn ( $y use ( & $y ) { return ) ;": syntax error, unexpected token "use", expecting ")" @1
"$g = static fn ( return { ) ;": syntax error, unexpected token "return", expecting variable @1
"$g = function ( $y { ) ;": Unclosed '{' does not match ')' @1
21
