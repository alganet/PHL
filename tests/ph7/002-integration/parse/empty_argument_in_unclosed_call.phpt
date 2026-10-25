--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An empty argument in a call the statement leaves open names its comma
--FILE--
<?php
foreach ([
    'f( , $d;',
    'f(1, , $d;',
    'f(g( , 1);',
    'f(a: 1, , 2;',
    'f(1, $d;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"f( , $d;": syntax error, unexpected token "," @1
"f(1, , $d;": syntax error, unexpected token ",", expecting ")" @1
"f(g( , 1);": syntax error, unexpected token "," @1
"f(a: 1, , 2;": syntax error, unexpected token ",", expecting ")" @1
"f(1, $d;": syntax error, unexpected token ";", expecting ")" @1
