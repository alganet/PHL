--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A second `:` in a signature's tail is named before an attribute group after it
--FILE--
<?php
foreach ([
    'function g ( ) : : iterable #[A] { }',
    'function g ( ) : #[A] : iterable { }',
    '$f = function ( ) : : int #[A] { };',
    'class C { function g ( ) : : iterable #[A] { } }',
    'function g ( ) : iterable #[A] { }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"function g ( ) : : iterable #[A] { }": syntax error, unexpected token ":" @1
"function g ( ) : #[A] : iterable { }": syntax error, unexpected token "#[" @1
"$f = function ( ) : : int #[A] { };": syntax error, unexpected token ":" @1
"class C { function g ( ) : : iterable #[A] { } }": syntax error, unexpected token ":" @1
"function g ( ) : iterable #[A] { }": syntax error, unexpected token "#[", expecting "{" @1
