--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A word operator is no closure return type
--FILE--
<?php
foreach ([
    '$f = function () : new ? int {};',
    '$f = fn () : new ? int => 1;',
    '$f = function () use ($a) : instanceof ? int {};',
    '$f = function () : clone | int {};',
    '$f = function () : int | new {};',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$f = function () : new ? int {};": syntax error, unexpected token "new" @1
"$f = fn () : new ? int => 1;": syntax error, unexpected token "new" @1
"$f = function () use ($a) : instanceof ? int {};": syntax error, unexpected token "instanceof" @1
"$f = function () : clone | int {};": syntax error, unexpected token "clone" @1
"$f = function () : int | new {};": syntax error, unexpected token "new" @1
