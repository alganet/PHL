--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group inside a class header, a modifier run, a property, a constant, a case or before a trait use is php's parse error
--FILE--
<?php
foreach ([
    'class #[A] C1 {}',
    'class C2 #[A] extends B {}',
    'class C3 extends #[A] B {}',
    'abstract #[A] class C4 {}',
    'enum E1: #[A] int {}',
    'class C5 { public #[A] int $p; }',
    'class C6 { public $p #[A] = 1; }',
    'class C7 { public ?#[A]int $p; }',
    'class C8 { const int X #[A] = 1; }',
    'class C9 { const X #[A] = 1; }',
    'enum E2: int { case A #[A] = 1; }',
    'class C10 { #[A] use T; }',
    'class C11 { public #[A] function m() {} }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
#[Attribute]
class A {}
#[A] final class K { #[A] public int $p = 1; #[A] const X = 2; #[A] public function m(#[A] $a = 3) { return $a; } }
#[A] enum S: string { #[A] case H = 'h'; }
echo (new K)->m() + K::X, S::H->value, count((new ReflectionClass('K'))->getAttributes()), "\n";
--EXPECT--
"class #[A] C1 {}": syntax error, unexpected token "#[", expecting identifier @1
"class C2 #[A] extends B {}": syntax error, unexpected token "#[", expecting "{" @1
"class C3 extends #[A] B {}": syntax error, unexpected token "#[" @1
"abstract #[A] class C4 {}": syntax error, unexpected token "#[", expecting "abstract" or "final" or "readonly" or "class" @1
"enum E1: #[A] int {}": syntax error, unexpected token "#[" @1
"class C5 { public #[A] int $p; }": syntax error, unexpected token "#[", expecting variable @1
"class C6 { public $p #[A] = 1; }": syntax error, unexpected token "#[", expecting "," or ";" @1
"class C7 { public ?#[A]int $p; }": syntax error, unexpected token "#[" @1
"class C8 { const int X #[A] = 1; }": syntax error, unexpected token "#[", expecting "=" @1
"class C9 { const X #[A] = 1; }": syntax error, unexpected token "#[" @1
"enum E2: int { case A #[A] = 1; }": syntax error, unexpected token "#[", expecting ";" @1
"class C10 { #[A] use T; }": syntax error, unexpected token "use", expecting "function" @1
"class C11 { public #[A] function m() {} }": syntax error, unexpected token "#[", expecting variable @1
5h1
