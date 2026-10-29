--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group between function and its & is named
--FILE--
<?php
foreach ([
    'function #[A] & h ( ) { }',
    '$g = fn #[A] & ( $x ) => $x ;',
    '$g = function #[A] & ( $x ) { } ;',
    'class A { function #[A] & f ( ) { } }',
    'interface I { function #[A] & f ( ) ; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"function #[A] & h ( ) { }": syntax error, unexpected token "#[", expecting "(" @1
"$g = fn #[A] & ( $x ) => $x ;": syntax error, unexpected token "#[", expecting "(" @1
"$g = function #[A] & ( $x ) { } ;": syntax error, unexpected token "#[", expecting "(" @1
"class A { function #[A] & f ( ) { } }": syntax error, unexpected token "#[" @1
"interface I { function #[A] & f ( ) ; }": syntax error, unexpected token "#[" @1
