--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A backed property with only a get hook takes writes into its backing store
--FILE--
<?php
// A get hook that reads `$this->NAME` makes the property BACKED, and with no
// set hook to call php writes that store as it would a plain property: set
// visibility first, then the declared type. Only a VIRTUAL get-only property
// is read-only.
function t($f) { try { $f(); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; } }
class A {
    public int $n = 1 { get => $this->n + 100; }
    public ?string $s { get => $this->s ?? "none"; }
    public private(set) int $p = 0 { get => $this->p; }
    public string $c = "a" { get => $this->c; }
    public function __construct() { $this->n = 2; }
    public function bump() { $this->p = 9; }
}
$a = new A;
var_dump($a->n);
t(function() use ($a) { var_dump($a->n = "7"); var_dump($a->n); });
t(function() use ($a) { $a->n = "x"; });
t(function() use ($a) { $a->n = null; });
var_dump($a->n);
t(function() use ($a) { $a->s ??= "set"; var_dump($a->s); });
t(function() use ($a) { $a->c .= "b"; $a->c .= "c"; var_dump($a->c); });
t(function() use ($a) { $a->n += 1; var_dump($a->n); });
t(function() use ($a) { $a->n++; var_dump($a->n); });
t(function() use ($a) { $a->p = 5; });
$a->bump();
var_dump($a->p);
$r = new ReflectionProperty('A', 'n');
$r->setValue($a, 50);
var_dump($a->n, $r->getRawValue($a), $r->isVirtual());
var_dump($a);
// a child adding a get hook over its parent's plain property
class P { public int $q = 3; }
class C extends P { public int $q { get => $this->q * 10; } }
$c = new C;
$c->q = 4;
var_dump($c->q);
// a promoted one
class D { function __construct(public int $x { get => $this->x * 2; }) {} }
$d = new D(3);
$d->x = 5;
var_dump($d->x);
// an array one still refuses an element write
$o = new class { public array $l = [] { get => $this->l; } };
$o->l = [1];
var_dump(count($o->l));
t(function() use ($o) { $o->l[] = 2; });
// a VIRTUAL get-only property stays read-only through every write form
class V { public int $v { get => 4; } }
t(function() { $v = new V; $v->v = 3; });
t(function() { $v = new V; $v->v ??= 3; });
t(function() { $v = new V; $v->v .= 3; });
--EXPECT--
int(102)
int(7)
int(107)
TypeError: Cannot assign string to property A::$n of type int
TypeError: Cannot assign null to property A::$n of type int
int(107)
string(4) "none"
string(3) "abc"
int(208)
int(309)
Error: Cannot modify private(set) property A::$p from global scope
int(9)
int(150)
int(50)
bool(false)
object(A)#1 (3) {
  ["n"]=>
  int(50)
  ["s"]=>
  uninitialized(?string)
  ["p"]=>
  int(9)
  ["c"]=>
  string(3) "abc"
}
int(40)
int(10)
int(1)
Error: Indirect modification of class@anonymous::$l is not allowed
Error: Property V::$v is read-only
Error: Property V::$v is read-only
