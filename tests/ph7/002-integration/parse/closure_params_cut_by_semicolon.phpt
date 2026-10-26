--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure's parameter list a ; cuts short is read for what it wanted there
--FILE--
<?php
foreach ([
    '$g = function ( ; ) { } ;',
    '$g = static function ( ; ) use ( & $y ) { return $y ; } ;',
    '$g = function ( int ; ) { } ;',
    '$g = function ( $a , ; ) {} ;',
    '$g = function ( $a ; ) { } ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$g = function ( ; ) { } ;": syntax error, unexpected token ";", expecting variable @1
"$g = static function ( ; ) use ( & $y ) { return $y ; } ;": syntax error, unexpected token ";", expecting variable @1
"$g = function ( int ; ) { } ;": syntax error, unexpected token ";", expecting variable @1
"$g = function ( $a , ; ) {} ;": syntax error, unexpected token ";", expecting variable @1
"$g = function ( $a ; ) { } ;": syntax error, unexpected token ";", expecting ")" @1
