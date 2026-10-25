--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Empty parentheses inside a list left open are named before the end the list runs into
--FILE--
<?php
foreach ([
    'h ( ( ) ;',
    'h(1, ();',
    '$a = (();',
    'echo (();',
    '$a[();',
    'h(1 + ();',
    'h(isset();',
    'h(empty();',
    '[();',
    'array(();',
    '[1, [(), 2];',
    'h((1);',
    'h(f();',
    'h(fn() => 1;',
    '[f();',
    '[function() {};',
    '[exit();',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"h ( ( ) ;": syntax error, unexpected token ")" @1
"h(1, ();": syntax error, unexpected token ")" @1
"$a = (();": syntax error, unexpected token ")" @1
"echo (();": syntax error, unexpected token ")" @1
"$a[();": syntax error, unexpected token ")" @1
"h(1 + ();": syntax error, unexpected token ")" @1
"h(isset();": syntax error, unexpected token ")" @1
"h(empty();": syntax error, unexpected token ")" @1
"[();": syntax error, unexpected token ")" @1
"array(();": syntax error, unexpected token ")" @1
"[1, [(), 2];": syntax error, unexpected token ")" @1
"h((1);": syntax error, unexpected token ";", expecting ")" @1
"h(f();": syntax error, unexpected token ";", expecting ")" @1
"h(fn() => 1;": syntax error, unexpected token ";", expecting ")" @1
"[f();": syntax error, unexpected token ";", expecting "]" @1
"[function() {};": syntax error, unexpected token ";", expecting "]" @1
"[exit();": syntax error, unexpected token ";", expecting "]" @1
