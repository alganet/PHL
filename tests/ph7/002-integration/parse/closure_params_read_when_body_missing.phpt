--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure's parameter list is read before php names its missing body
--FILE--
<?php
foreach ([
    '$f = function ( $a $a , & $b ) ;',
    '$f = function ( 1 ) ;',
    '$f = function ( $a ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$f = function ( $a $a , & $b ) ;": syntax error, unexpected variable "$a", expecting ")" @1
"$f = function ( 1 ) ;": syntax error, unexpected integer "1", expecting variable @1
"$f = function ( $a ) ;": syntax error, unexpected token ";", expecting "{" @1
