--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure's parameters are read before what follows them is refused
--FILE--
<?php
foreach ([
    '$g = static function ( use ) ( & $y ) { };',
    '$g = function ( use ) public { };',
    '$g = function ( $a ) ( & $y ) { };',
    '$g = function ( $a ) public { };',
    '$g = function ( ) static { };',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$g = function ( $a, $b ) { return $a + $b; };
echo $g(1, 2), "\n";
--EXPECT--
"$g = static function ( use ) ( & $y ) { };": syntax error, unexpected token "use", expecting variable @1
"$g = function ( use ) public { };": syntax error, unexpected token "use", expecting variable @1
"$g = function ( $a ) ( & $y ) { };": syntax error, unexpected token "(", expecting "{" @1
"$g = function ( $a ) public { };": syntax error, unexpected token "public", expecting "{" @1
"$g = function ( ) static { };": syntax error, unexpected token "static", expecting "{" @1
3
