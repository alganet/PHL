--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An ellipsis where a member's name belongs is named itself, not the ) after it
--FILE--
<?php
foreach ([
    'f( static :: f :: ... );',
    'f( A :: ... );',
    'f( $a ?-> ... );',
    'f(1, ...);',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
class A { static function f($x) { return $x * 2; } }
$f = A::f(...);
echo $f(21), "\n";
--EXPECT--
"f( static :: f :: ... );": syntax error, unexpected token "..." @1
"f( A :: ... );": syntax error, unexpected token "..." @1
"f( $a ?-> ... );": syntax error, unexpected token "...", expecting identifier or variable or "{" or "$" @1
"f(1, ...);": syntax error, unexpected token ")" @1
42
