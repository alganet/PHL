--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
After a closure return type's `?`, `|` or `&` php names the token wanting nothing
--FILE--
<?php
foreach ([
    '$f = function () use ($c) : ? ; {};',
    '$f = function () : ? ? int {};',
    '$f = function () : int | ; {};',
    '$f = function () : int & ; {};',
    '$f = function () : int ; {};',
    '$f = function () & {};',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$f = function () use ($c) : ? ; {};": syntax error, unexpected token ";" @1
"$f = function () : ? ? int {};": syntax error, unexpected token "?" @1
"$f = function () : int | ; {};": syntax error, unexpected token ";" @1
"$f = function () : int & ; {};": syntax error, unexpected token ";" @1
"$f = function () : int ; {};": syntax error, unexpected token ";", expecting "{" @1
"$f = function () & {};": syntax error, unexpected token "&", expecting "{" @1
