--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group inside a function's, a method's or a closure's header or a parameter is php's parse error at its `#[`
--FILE--
<?php
foreach ([
    'function f1 #[A] () {}',
    'function #[A] f2() {}',
    'function f3() #[A] {}',
    'function f4(): int #[A] {}',
    'function f5(): #[A] int {}',
    'class C1 { function m #[A] () {} }',
    'interface I1 { function m(): int #[A]; }',
    '$f = function () use ($x) #[A] {};',
    '$f = fn(): int #[A] => 1;',
    'function f6(int #[A] $a) {}',
    'function f7($a #[A] = 1) {}',
    'function f8(?#[A]int $a) {}',
    'class C2 { function __construct(public int #[A] $a) {} }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
#[Attribute]
class A {}
#[A] function ok(#[A] int $x = 1): int { return $x; }
echo ok(), count((new ReflectionFunction('ok'))->getParameters()[0]->getAttributes()), "\n";
--EXPECT--
"function f1 #[A] () {}": syntax error, unexpected token "#[", expecting "(" @1
"function #[A] f2() {}": syntax error, unexpected token "#[", expecting "(" @1
"function f3() #[A] {}": syntax error, unexpected token "#[", expecting "{" @1
"function f4(): int #[A] {}": syntax error, unexpected token "#[", expecting "{" @1
"function f5(): #[A] int {}": syntax error, unexpected token "#[" @1
"class C1 { function m #[A] () {} }": syntax error, unexpected token "#[", expecting "(" @1
"interface I1 { function m(): int #[A]; }": syntax error, unexpected token "#[", expecting ";" or "{" @1
"$f = function () use ($x) #[A] {};": syntax error, unexpected token "#[", expecting "{" @1
"$f = fn(): int #[A] => 1;": syntax error, unexpected token "#[", expecting "=>" @1
"function f6(int #[A] $a) {}": syntax error, unexpected token "#[", expecting variable @1
"function f7($a #[A] = 1) {}": syntax error, unexpected token "#[", expecting ")" @1
"function f8(?#[A]int $a) {}": syntax error, unexpected token "#[" @1
"class C2 { function __construct(public int #[A] $a) {} }": syntax error, unexpected token "#[", expecting variable @1
11
