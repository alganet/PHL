--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A member operator with nothing before it is php's parse error at the operator
--FILE--
<?php
foreach ([
    'isset ( -> d ) ;',
    '$x = -> d;',
    '$x = ?-> d;',
    '$x = :: d;',
    'echo $a ?-> b , ?-> c;',
    '[-> d];',
    'return -> d;',
    'f(1, -> d);',
    '$a + -> d;',
    '$o = new stdClass; $o->p = 1; echo $o->p, $o?->p, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"isset ( -> d ) ;": syntax error, unexpected token "->" @1
"$x = -> d;": syntax error, unexpected token "->" @1
"$x = ?-> d;": syntax error, unexpected token "?->" @1
"$x = :: d;": syntax error, unexpected token "::" @1
"echo $a ?-> b , ?-> c;": syntax error, unexpected token "?->" @1
"[-> d];": syntax error, unexpected token "->", expecting "]" @1
"return -> d;": syntax error, unexpected token "->", expecting ";" @1
"f(1, -> d);": syntax error, unexpected token "->", expecting ")" @1
"$a + -> d;": syntax error, unexpected token "->" @1
11
