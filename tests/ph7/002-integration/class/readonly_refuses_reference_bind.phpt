--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A readonly or asymmetric property refuses a reference bind php refuses
--FILE--
<?php
enum Foo: int { case Bar = 0; }
class R { public function __construct(public readonly int $v = 1) {} }
$r = new R;
$t = [
 fn() => $x = &$r->v,
 function() { $b = Foo::Bar; $b->value = 5; },
 function() { $b = Foo::Bar; foreach ([1] as $b->value) {} },
 function() { $b = Foo::Bar; foreach ([1] as &$b->value) {} },
 function() use ($r) { foreach ([1] as &$r->v) {} },
 function() use ($r) { foreach ([[1]] as [&$r->v]) {} },
];
foreach ($t as $i => $f) { try { $f(); echo "$i ok\n"; } catch (Error $e) { echo "$i ", $e->getMessage(), "\n"; } }
var_dump($r->v, Foo::Bar->value);
class S {
  public readonly int $v;
  public readonly array $a;
  function __construct() {
    $x = 1;
    try { $this->v = &$x; echo "bound\n"; } catch (Error $e) { echo $e->getMessage(), "\n"; }
    $this->a = [1];
    try { foreach ($this->a as &$e) {} echo "walked\n"; } catch (Error $e) { echo $e->getMessage(), "\n"; }
    try { $r = &$this->a; echo "src bound\n"; } catch (Error $e) { echo $e->getMessage(), "\n"; }
  }
}
new S;

class AA { public private(set) int $p = 1; public protected(set) int $q = 2;
 function inside() { $x = 9; $this->p = &$x; $x = 10; return $this->p; } }
class BB extends AA { function child() { $y = 7; $this->q = &$y; $y = 8; return $this->q; } }
$a = new BB; $z = 5;
foreach ([fn() => $a->p = &$z, fn() => $a->q = &$z, fn() => $a->inside(), fn() => $a->child(), function() use ($a) { foreach ([1] as &$a->p) {} }] as $i => $f) { try { var_dump($f()); } catch (Error $e) { echo "$i ", $e->getMessage(), "\n"; } }
var_dump($a->p, $a->q);

class A3 { public private(set) int $p = 1;
 function inside() { $x = 9; $this->p = &$x; $x = 10; return $this->p; } }
$a = new A3;
var_dump($a->inside());
try { foreach ([7] as &$a->p) {} } catch (Error $e) { echo $e->getMessage(), "\n"; }
var_dump($a->p);
try { $z = 3; $a->p = &$z; } catch (Error $e) { echo $e->getMessage(), "\n"; }
var_dump($a->p);
--EXPECT--
0 Cannot indirectly modify readonly property R::$v
1 Cannot modify readonly property Foo::$value
2 Cannot modify readonly property Foo::$value
3 Cannot indirectly modify readonly property Foo::$value
4 Cannot indirectly modify readonly property R::$v
5 Cannot indirectly modify readonly property R::$v
int(1)
int(0)
Cannot indirectly modify readonly property S::$v
Cannot indirectly modify readonly property S::$a
Cannot indirectly modify readonly property S::$a
0 Cannot indirectly modify private(set) property AA::$p from global scope
1 Cannot indirectly modify protected(set) property AA::$q from global scope
int(10)
int(8)
4 Cannot indirectly modify private(set) property AA::$p from global scope
int(10)
int(8)
int(10)
Cannot indirectly modify private(set) property A3::$p from global scope
int(10)
Cannot indirectly modify private(set) property A3::$p from global scope
int(10)
