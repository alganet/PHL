--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A self-referencing class constant is named as php names it
--FILE--
<?php
function attempt(callable $f) {
    try { var_dump($f()); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
}
class Foo { const A = Foo::B; const B = Foo::A; }
attempt(fn() => Foo::A);
class A { const FOO = [self::BAR]; const BAR = [self::FOO]; }
attempt(fn() => A::FOO);
class B { const C = self::C; }
attempt(fn() => B::C);
attempt(fn() => new B);
class D { const C = self::E; const E = self::C; }
attempt(fn() => D::C);
attempt(fn() => D::E);
class P { const A = Q::B; } class Q { const B = P::A; }
attempt(fn() => P::A);
class Ok { const X = 1; const Y = self::X + 1; const Z = [self::Y, self::X]; }
attempt(fn() => Ok::Z);
--EXPECT--
Error: Cannot declare self-referencing constant Foo::B
Error: Cannot declare self-referencing constant self::BAR
Error: Cannot declare self-referencing constant self::C
Error: Cannot declare self-referencing constant self::C
Error: Cannot declare self-referencing constant self::E
Error: Cannot declare self-referencing constant self::C
Error: Cannot declare self-referencing constant Q::B
array(2) {
  [0]=>
  int(2)
  [1]=>
  int(1)
}
