--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
method_exists() and property_exists() on an object see an inherited private the way php's handlers do
--FILE--
<?php
trait T { private $tp = 1; function inT() { return [property_exists($this, 'tp'), property_exists($this, 'gp')]; } }
class G { private $gp = 1; function inG() { return [property_exists($this, 'gp'), property_exists($this, 'tp')]; } }
class P extends G { use T; private int $typed; private $gone = 1; private ?int $nul = null;
  function inP() { unset($this->gone); return [property_exists($this, 'typed'), property_exists($this, 'gone'), property_exists($this, 'nul'), property_exists($this, 'gp'), method_exists($this, 'inG')]; } }
class C extends P { private $gp = 2; }
$c = new C;
var_dump($c->inG(), $c->inT(), $c->inP());
var_dump(method_exists(new C, 'inP'), (function() { return property_exists($this, 'nul'); })->call(new C));
$f = Closure::bind(fn($o) => property_exists($o, 'nul'), null, P::class);
var_dump($f(new C));
echo "==\n";
class Base { private $foo; static protected $bar; private static $ps; private function foo() {}
  function inP() { var_dump(property_exists($this, 'foo'), property_exists($this, 'bar'), property_exists($this, 'ps'), property_exists(static::class, 'foo'), method_exists($this, 'foo'), method_exists(static::class, 'foo')); } }
class Kid extends Base { function inC() { var_dump(property_exists($this, 'foo'), property_exists($this, 'bar'), property_exists($this, 'ps'), method_exists($this, 'foo'), method_exists('Kid','foo')); } }
$c = new Kid;
echo "Base\n"; $c->inP();
echo "Kid\n"; $c->inC();
echo "G\n"; var_dump(property_exists($c, 'bar'), property_exists($c, 'ps'));

--EXPECT--
array(2) {
  [0]=>
  bool(true)
  [1]=>
  bool(false)
}
array(2) {
  [0]=>
  bool(true)
  [1]=>
  bool(true)
}
array(5) {
  [0]=>
  bool(false)
  [1]=>
  bool(false)
  [2]=>
  bool(true)
  [3]=>
  bool(true)
  [4]=>
  bool(true)
}
bool(true)
bool(false)
bool(true)
==
Base
bool(true)
bool(true)
bool(false)
bool(false)
bool(true)
bool(false)
Kid
bool(false)
bool(true)
bool(false)
bool(true)
bool(false)
G
bool(true)
bool(false)
