--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group in a parameter list with no parameter after it is php's error at the `)`
--FILE--
<?php
foreach ([
    'function f ( #[A] ) { }',
    'function f ( $a , #[A] ) { }',
    '$f = function ( #[A] ) { };',
    '$f = fn ( #[A] ) => 1;',
    'class C { function f ( #[A] ) { } }',
    'function f ( #[A] $a ) { } echo "ok\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"function f ( #[A] ) { }": syntax error, unexpected token ")", expecting variable @1
"function f ( $a , #[A] ) { }": syntax error, unexpected token ")", expecting variable @1
"$f = function ( #[A] ) { };": syntax error, unexpected token ")", expecting variable @1
"$f = fn ( #[A] ) => 1;": syntax error, unexpected token ")", expecting variable @1
"class C { function f ( #[A] ) { } }": syntax error, unexpected token ")", expecting variable @1
ok
