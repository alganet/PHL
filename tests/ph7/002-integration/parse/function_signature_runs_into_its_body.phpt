--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A function's signature and return type run into its body's `{`, a method's into it or its `;`
--FILE--
<?php
foreach ([
    'function f1() : ?array fn { }',
    'function f2() : int|string x {}',
    'function f3() : array return 1; }',
    'function f4() : array;',
    'function f5();',
    'function f6() x {}',
    'class A7 { function f() : array x {} }',
    'class A8 { abstract function f() : array x; }',
    'abstract class B9 { abstract function g(): int; } echo "ok\n";',
    'function f10(): int { return 2; } echo f10(), "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"function f1() : ?array fn { }": syntax error, unexpected token "fn", expecting "{" @1
"function f2() : int|string x {}": syntax error, unexpected identifier "x", expecting "{" @1
"function f3() : array return 1; }": syntax error, unexpected token "return", expecting "{" @1
"function f4() : array;": syntax error, unexpected token ";", expecting "{" @1
"function f5();": syntax error, unexpected token ";", expecting "{" @1
"function f6() x {}": syntax error, unexpected identifier "x", expecting "{" @1
"class A7 { function f() : array x {} }": syntax error, unexpected identifier "x", expecting ";" or "{" @1
"class A8 { abstract function f() : array x; }": syntax error, unexpected identifier "x", expecting ";" or "{" @1
ok
2
