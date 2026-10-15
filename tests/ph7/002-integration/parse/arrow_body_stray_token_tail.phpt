--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray token in an arrow body names the closer of the list it sits in
--DESCRIPTION--
An arrow function's body ends where the construct around it does, so a
stray token in it is php's parse error with that construct's closer: an
argument list's `")"` (a call, a method, `new`, a spread or a named
argument), an array's `"]"`, echo's `"," or ";"`. Inside a grouping
parenthesis php still wants an operator or the `)` and names nothing.
--FILE--
<?php
foreach ([
    'f(fn() => 1 2);',
    'f(1, fn() => $a 2);',
    '$o->m(fn() => 1 2);',
    'new A(fn() => 1 2);',
    'A::m(static fn() => 1 2);',
    'f(...fn() => 1 2);',
    'f(a: fn() => 1 2);',
    'f(fn() => fn() => 1 2);',
    'f($a)(fn() => 1 2);',
    'f((fn() => 1 2));',
    '$x = (fn() => 1 2);',
    'return (fn() => 1 2);',
    'f([fn() => 1 2]);',
    'echo fn() => 1 2;',
    '$f = fn() => 1 2;',
] as $src) {
    try {
        eval($src);
        echo json_encode($src), ": ran\n";
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
"f(fn() => 1 2);": syntax error, unexpected integer "2", expecting ")"
"f(1, fn() => $a 2);": syntax error, unexpected integer "2", expecting ")"
"$o->m(fn() => 1 2);": syntax error, unexpected integer "2", expecting ")"
"new A(fn() => 1 2);": syntax error, unexpected integer "2", expecting ")"
"A::m(static fn() => 1 2);": syntax error, unexpected integer "2", expecting ")"
"f(...fn() => 1 2);": syntax error, unexpected integer "2", expecting ")"
"f(a: fn() => 1 2);": syntax error, unexpected integer "2", expecting ")"
"f(fn() => fn() => 1 2);": syntax error, unexpected integer "2", expecting ")"
"f($a)(fn() => 1 2);": syntax error, unexpected integer "2", expecting ")"
"f((fn() => 1 2));": syntax error, unexpected integer "2"
"$x = (fn() => 1 2);": syntax error, unexpected integer "2"
"return (fn() => 1 2);": syntax error, unexpected integer "2"
"f([fn() => 1 2]);": syntax error, unexpected integer "2", expecting "]"
"echo fn() => 1 2;": syntax error, unexpected integer "2", expecting "," or ";"
"$f = fn() => 1 2;": syntax error, unexpected integer "2"
