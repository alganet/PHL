--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure's Reflection export lists its bound variables
--DESCRIPTION--
php's export of a closure has a `Bound Variables` section after its location:
its `use` captures (an arrow function's automatic ones) and then its statics,
the one table php keeps them in. The engine's own $this capture is not
listed, and neither a named function nor a closure's __invoke has the
section. Here no export had it.
--FILE--
<?php
$a = 1; $b = 2;
$show = function ($r) { echo str_replace(__FILE__, 'F', (string) $r); };
$show(new ReflectionFunction(function () use ($a, &$b) { static $s = 3, $t; }));
$show(new ReflectionFunction(fn() => $a + $b));
$show(new ReflectionFunction(function ($p) use ($a) { return $p; }));
function named() { static $q; }
$show(new ReflectionFunction('named'));
$show(new ReflectionMethod(function () use ($a) {}, '__invoke'));
class K { public $v = 1; function m() { $q = 2; return function () use ($q) { return $this->v; }; } }
$show(new ReflectionFunction((new K)->m()));
--EXPECT--
Closure [ <user> function {closure:F:4} ] {
  @@ F 4 - 4

  - Bound Variables [4] {
      Variable #0 [ $a ]
      Variable #1 [ $b ]
      Variable #2 [ $s ]
      Variable #3 [ $t ]
  }
}
Closure [ <user> function {closure:F:5} ] {
  @@ F 5 - 5

  - Bound Variables [2] {
      Variable #0 [ $a ]
      Variable #1 [ $b ]
  }
}
Closure [ <user> function {closure:F:6} ] {
  @@ F 6 - 6

  - Bound Variables [1] {
      Variable #0 [ $a ]
  }

  - Parameters [1] {
    Parameter #0 [ <required> $p ]
  }
}
Function [ <user> function named ] {
  @@ F 7 - 7
}
Method [ <internal> public method __invoke ] {
}
Closure [ <user> public method {closure:K::m():10} ] {
  @@ F 10 - 10

  - Bound Variables [1] {
      Variable #0 [ $q ]
  }
}
