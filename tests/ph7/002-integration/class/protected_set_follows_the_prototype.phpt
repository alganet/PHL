--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
protected(set) admits a scope related to the property's first declaration
--FILE--
<?php
class P { public protected(set) int $a = 0; public private(set) int $b = 0; public readonly int $r;
  static function setA($o) { $o->a = 1; return $o->a; } static function setB($o) { $o->b = 2; return $o->b; } static function setR($o) { $o->r = 3; return $o->r; } }
class C1 extends P { public protected(set) int $a = 10; }
class C2 extends P { static function setA2($o) { $o->a = 5; return $o->a; } static function setB2($o) { $o->b = 6; return $o->b; } static function setR2($o) { $o->r = 7; return $o->r; } }
class U { static function setA($o) { $o->a = 9; } }
foreach ([fn() => P::setA(new C1), fn() => C2::setA2(new C1), fn() => C2::setB2(new C1), fn() => P::setB(new C1), fn() => C2::setR2(new C1), fn() => P::setR(new C2), fn() => U::setA(new C1)] as $i => $f) {
  try { var_dump($f()); } catch (Error $e) { echo $i, ": ", $e->getMessage(), "\n"; }
}
--EXPECT--
int(1)
int(5)
2: Cannot modify private(set) property P::$b from scope C2
int(2)
int(7)
int(3)
6: Cannot modify protected(set) property C1::$a from scope U
