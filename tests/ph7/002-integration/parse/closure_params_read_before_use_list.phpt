--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure's parameter list is read before its `use` list and return type
--FILE--
<?php
foreach ([
    '$f = function ( , & $b ) use ( yield $c ) {};',
    '$f = function ( 1 ) use $c {};',
    '$f = function ( 1 ) use ( $c )',
    '$f = function ( $a int & $b ) use ( $c ) : ? , {};',
    '$f = function ( $a ) use ( yield $c ) {};',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$f = function ( , & $b ) use ( yield $c ) {};": syntax error, unexpected token ",", expecting variable @1
"$f = function ( 1 ) use $c {};": syntax error, unexpected integer "1", expecting variable @1
"$f = function ( 1 ) use ( $c )": syntax error, unexpected integer "1", expecting variable @1
"$f = function ( $a int & $b ) use ( $c ) : ? , {};": syntax error, unexpected identifier "int", expecting ")" @1
"$f = function ( $a ) use ( yield $c ) {};": syntax error, unexpected token "yield", expecting variable or "&" or token "&" @1
