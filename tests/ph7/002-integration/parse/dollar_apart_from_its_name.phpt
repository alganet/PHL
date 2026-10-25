--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `$` written apart from its name makes no variable
--FILE--
<?php
foreach ([
    '$ x = 1;',
    'echo $ x;',
    '$$ x;',
    '$/**/x = 1;',
    'A::$ x;',
    'echo "{$ x}";',
    'list("a" => $ b) = [];',
    'function f($ x) {}',
    'function f(int $a, ...$ x) {}',
    'fn($ x) => 1;',
    'function f() { global $a, $ x; }',
    'function f() { static $ x; }',
    'function f() { static $a, $ x; }',
    'try {} catch (E|F $ e) {}',
    '$f = function () use ($ x) {};',
    '$f = function () use ($a, $ x) {};',
    'unset($a, $ x);',
    'class A { public int $ x; }',
    'class A { function __construct(public $ x) {} }',
    '$x = "y"; $ $x = 2; echo $y, $ $x, "\n";',
    '$ {"z"} = 3; echo $z, "\n";',
    '$x = "v"; echo "$x {$x} a $ b", "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$ x = 1;": syntax error, unexpected identifier "x", expecting variable or "{" or "$" @1
"echo $ x;": syntax error, unexpected identifier "x", expecting variable or "{" or "$" @1
"$$ x;": syntax error, unexpected identifier "x", expecting variable or "{" or "$" @1
"$\/**\/x = 1;": syntax error, unexpected identifier "x", expecting variable or "{" or "$" @1
"A::$ x;": syntax error, unexpected identifier "x", expecting variable or "{" or "$" @1
"echo \"{$ x}\";": syntax error, unexpected identifier "x", expecting variable or "{" or "$" @1
"list(\"a\" => $ b) = [];": syntax error, unexpected identifier "b", expecting variable or "{" or "$" @1
"function f($ x) {}": syntax error, unexpected token "$", expecting variable @1
"function f(int $a, ...$ x) {}": syntax error, unexpected token "$", expecting variable @1
"fn($ x) => 1;": syntax error, unexpected token "$", expecting variable @1
"function f() { global $a, $ x; }": syntax error, unexpected identifier "x", expecting variable or "{" or "$" @1
"function f() { static $ x; }": syntax error, unexpected token "$", expecting "::" @1
"function f() { static $a, $ x; }": syntax error, unexpected token "$", expecting variable @1
"try {} catch (E|F $ e) {}": syntax error, unexpected token "$", expecting ")" @1
"$f = function () use ($ x) {};": syntax error, unexpected token "$", expecting variable or "&" or token "&" @1
"$f = function () use ($a, $ x) {};": syntax error, unexpected token "$", expecting ")" @1
"unset($a, $ x);": syntax error, unexpected identifier "x", expecting variable or "{" or "$" @1
"class A { public int $ x; }": syntax error, unexpected token "$", expecting variable @1
"class A { function __construct(public $ x) {} }": syntax error, unexpected token "$", expecting variable @1
22
3
v v a $ b
