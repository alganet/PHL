--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A missing class constant in a constant expression is named by the scope keyword written
--FILE--
<?php
#[Attribute]
class At { function __construct($a) {} }
class P {}
class C1 { const A = self::MISSING; }
class C2 extends P { const B = parent::MISSING . 'x'; }
class C3 { public $p = self::MISSING; }
class C4 { public static $s = self::MISSING; }
class C5 { function f($a = self::MISSING) {} }
class C6 { #[At(self::MISSING)] function g() {} }
class C7 { function h() { return self::MISSING; } }           // ordinary code names the class
class C8 { function i() { static $x = self::MISSING; } }       // so does a static's initializer
enum E { const X = self::MISSING; }
$tries = [
    fn() => C1::A, fn() => C2::B, fn() => new C3, fn() => C4::$s,
    fn() => (new C5)->f(),
    fn() => (new ReflectionMethod('C6', 'g'))->getAttributes()[0]->newInstance(),
    fn() => (new C7)->h(), fn() => (new C8)->i(), fn() => E::X,
];
foreach ($tries as $try) {
    try { $try(); } catch (Error $e) { echo $e->getMessage(), "\n"; }
}
?>
--EXPECT--
Undefined constant self::MISSING
Undefined constant parent::MISSING
Undefined constant self::MISSING
Undefined constant self::MISSING
Undefined constant self::MISSING
Undefined constant self::MISSING
Undefined constant C7::MISSING
Undefined constant C8::MISSING
Undefined constant self::MISSING
