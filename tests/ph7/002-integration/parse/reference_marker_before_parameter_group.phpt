--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An `&` before an attribute group in a parameter is php's error at the `&`
--FILE--
<?php
foreach ([
    '$f = function ( $a , & #[A] $b ) {};',
    'function f( & #[A] ... $b ) {}',
    'function f( int & #[A] $b ) {}',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$f = function ( $a , & #[A] $b ) {};": syntax error, unexpected token "&", expecting variable @1
"function f( & #[A] ... $b ) {}": syntax error, unexpected token "&", expecting variable @1
"function f( int & #[A] $b ) {}": syntax error, unexpected token "#[" @1
