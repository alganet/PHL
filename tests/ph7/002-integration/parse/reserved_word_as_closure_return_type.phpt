--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reserved word where a closure's return type was owed is named wanting nothing
--FILE--
<?php
foreach ([
    '$f = function ( $a , & $b ) use ( $c , & $d ) : ? function int { return $a + $b ; } ;',
    '$f = function () : function {};',
    '$f = function () use ($a) : int | class {};',
    '$f = function () : int echo {};',
    '$f = function () : array { return [1]; }; echo count($f()), "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$f = function ( $a , & $b ) use ( $c , & $d ) : ? function int { return $a + $b ; } ;": syntax error, unexpected token "function" @1
"$f = function () : function {};": syntax error, unexpected token "function" @1
"$f = function () use ($a) : int | class {};": syntax error, unexpected token "class" @1
"$f = function () : int echo {};": syntax error, unexpected token "echo", expecting "{" @1
1
