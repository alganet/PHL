--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An assignment to a constant or literal is refused before a later stray token
--FILE--
<?php
foreach ([
    'enum = : string {}',
    'echo FOO = : 1;',
    'A::K = 1 2;',
    'f(1, FOO = 1 2);',
    '$a[FOO = 1 2];',
    '$a = (FOO = 1 2);',
    '$o->p = 1 2;',
    '$a = 1 2; FOO = 1;',
    'list ( $a ) = $arr $arr ;',
    '[ $a ] = 1 2 ;',
    '[ $a ] = : 1;',
    'array ( $a ) = 1 2 ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"enum = : string {}": syntax error, unexpected token "=" @1
"echo FOO = : 1;": syntax error, unexpected token "=", expecting "," or ";" @1
"A::K = 1 2;": syntax error, unexpected token "=" @1
"f(1, FOO = 1 2);": syntax error, unexpected token "=", expecting ")" @1
"$a[FOO = 1 2];": syntax error, unexpected token "=", expecting "]" @1
"$a = (FOO = 1 2);": syntax error, unexpected token "=" @1
"$o->p = 1 2;": syntax error, unexpected integer "2" @1
"$a = 1 2; FOO = 1;": syntax error, unexpected integer "2" @1
"list ( $a ) = $arr $arr ;": syntax error, unexpected variable "$arr" @1
"[ $a ] = 1 2 ;": syntax error, unexpected integer "2" @1
"[ $a ] = : 1;": syntax error, unexpected token ":" @1
"array ( $a ) = 1 2 ;": syntax error, unexpected token "=" @1
