--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A member operator with no object inside a list left open is named before the end
--FILE--
<?php
foreach ([
    'echo $a ?-> b ( ?-> c ( ) , $d :: E ;',
    'f(?-> c;',
    'f(1, -> c;',
    '[:: x;',
    '[1, -> x;',
    'f($a->b;',
    '[static::X;',
    '$o = new stdClass; $o->p = [1]; echo $o->p[0], "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"echo $a ?-> b ( ?-> c ( ) , $d :: E ;": syntax error, unexpected token "?->" @1
"f(?-> c;": syntax error, unexpected token "?->" @1
"f(1, -> c;": syntax error, unexpected token "->", expecting ")" @1
"[:: x;": syntax error, unexpected token "::", expecting "]" @1
"[1, -> x;": syntax error, unexpected token "->", expecting "]" @1
"f($a->b;": syntax error, unexpected token ";", expecting ")" @1
"[static::X;": syntax error, unexpected token ";", expecting "]" @1
1
