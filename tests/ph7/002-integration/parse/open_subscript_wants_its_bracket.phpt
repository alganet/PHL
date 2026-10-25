--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A subscript the statement ends inside wants its `]`
--FILE--
<?php
foreach ([
    '$a[;',
    '$a[1;',
    '$a[1][2;',
    '$o->p[1;',
    'echo $a[1;',
    'return $a[1;',
    'f($a[0;',
    'f(1, $a[;',
    '$a[1 + ;',
    '$a[f(1;',
    '(1;',
    'f(1, ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$a[;": syntax error, unexpected token ";", expecting "]" @1
"$a[1;": syntax error, unexpected token ";", expecting "]" @1
"$a[1][2;": syntax error, unexpected token ";", expecting "]" @1
"$o->p[1;": syntax error, unexpected token ";", expecting "]" @1
"echo $a[1;": syntax error, unexpected token ";", expecting "]" @1
"return $a[1;": syntax error, unexpected token ";", expecting "]" @1
"f($a[0;": syntax error, unexpected token ";", expecting "]" @1
"f(1, $a[;": syntax error, unexpected token ";", expecting "]" @1
"$a[1 + ;": syntax error, unexpected token ";" @1
"$a[f(1;": syntax error, unexpected token ";", expecting ")" @1
"(1;": syntax error, unexpected token ";" @1
"f(1, ;": syntax error, unexpected token ";", expecting ")" @1
