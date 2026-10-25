--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reserved word after |, & or ? in a parameter type wants another type, not the variable
--FILE--
<?php
foreach ([
    'function f(A|finally $x) {}',
    'function f(?fn $x) {}',
    'function f(A&echo $x) {}',
    'function f((A&list)|B $x) {}',
    '$f = fn(A|fn $x) => 1;',
    'class C { function m(?list $x) {} }',
    'function f(finally $x) {}',
    'function f(A|B fn $x) {}',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"function f(A|finally $x) {}": syntax error, unexpected token "finally" @1
"function f(?fn $x) {}": syntax error, unexpected token "fn" @1
"function f(A&echo $x) {}": syntax error, unexpected token "echo" @1
"function f((A&list)|B $x) {}": syntax error, unexpected token "list" @1
"$f = fn(A|fn $x) => 1;": syntax error, unexpected token "fn" @1
"class C { function m(?list $x) {} }": syntax error, unexpected token "list" @1
"function f(finally $x) {}": syntax error, unexpected token "finally", expecting variable @1
"function f(A|B fn $x) {}": syntax error, unexpected token "fn", expecting variable @1
