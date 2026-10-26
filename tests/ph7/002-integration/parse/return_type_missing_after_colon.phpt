--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure's return type missing after its colon names the token there, wanting nothing
--FILE--
<?php
foreach ([
    'echo static fn ( int ... $n ) : : int => 1 ;',
    'echo fn () : ; => 1 ;',
    '$f = function () : : int {};',
    '$f = function () : ;',
    '$f = function () use ($a) : ;',
    'f(function () :);',
    '$f = function () : int ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$f = fn (): int => 1; $g = function (): ?int { return null; };
var_dump($f(), $g());
--EXPECT--
"echo static fn ( int ... $n ) : : int => 1 ;": syntax error, unexpected token ":" @1
"echo fn () : ; => 1 ;": syntax error, unexpected token ";" @1
"$f = function () : : int {};": syntax error, unexpected token ":" @1
"$f = function () : ;": syntax error, unexpected token ";" @1
"$f = function () use ($a) : ;": syntax error, unexpected token ";" @1
"f(function () :);": syntax error, unexpected token ")" @1
"$f = function () : int ;": syntax error, unexpected token ";", expecting "{" @1
int(1)
NULL
