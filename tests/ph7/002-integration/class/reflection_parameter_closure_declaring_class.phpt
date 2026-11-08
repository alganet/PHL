--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure parameter's declaring class is the closure's scope
--FILE--
<?php
class A { function mk() { return function (self $x) {}; } static function smk() { return static fn(int $y) => 1; } }
class B extends A {}
trait T { function tm() { return function ($z) {}; } }
class C { use T; }
$plain = function ($p) {};
foreach ([
  'plain' => $plain,
  'bound' => $plain->bindTo(new B, B::class),
  'boundNoScope' => $plain->bindTo(new B),
  'scopeOnly' => Closure::bind($plain, null, B::class),
  'unbound' => $plain->bindTo(null, null),
  'inMethod' => (new A)->mk(),
  'staticInMethod' => A::smk(),
  'inheritedMethod' => (new B)->mk(),
  'trait' => (new C)->tm(),
  'arrow' => fn($a) => $a,
  'fccMethod' => Closure::fromCallable([new B, 'mk']),
] as $k => $f) {
  $ps = (new ReflectionFunction($f))->getParameters();
  $c = $ps ? $ps[0]->getDeclaringClass() : false;
  echo $k, ': ', $c === false ? 'no params' : ($c ? $c->getName() : 'null'), "\n";
}
--EXPECT--
plain: null
bound: B
boundNoScope: Closure
scopeOnly: B
unbound: null
inMethod: A
staticInMethod: A
inheritedMethod: A
trait: C
arrow: null
fccMethod: no params
