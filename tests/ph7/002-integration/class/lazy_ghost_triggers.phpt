--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A lazy ghost runs its initializer when a property is touched, a method only when it touches one, and every door php names (isset, write, unset, foreach, clone, serialize, get_object_vars, json, var_export, ==) -- but not (array), print_r, instanceof or get_class; a throwing initializer leaves it lazy
--FILE--
<?php
class E { public int $id; public string $name = 'dflt'; protected $p = [1]; private ?E $x = null; public $untyped;
  function __construct() { echo "ctor\n"; } function hello() { return "hi {$this->name}"; } }
$r = new ReflectionClass(E::class);
$g = $r->newLazyGhost(function (E $o) { echo "init(", spl_object_id($o), ")\n"; $o->name = 'loaded'; });
echo "made\n";
var_dump($r->isUninitializedLazyObject($g));
var_dump($g);
$r->getProperty('id')->setRawValueWithoutLazyInitialization($g, 7);
var_dump($r->isUninitializedLazyObject($g), $g->id);
echo "-- read name\n"; var_dump($g->name);
var_dump($r->isUninitializedLazyObject($g));
var_dump($g);
echo "-- second ghost, method call\n";
$h = $r->newLazyGhost(function ($o) { echo "init2\n"; });
echo $h->hello(), "\n";
echo "-- isset / write / unset / foreach / clone / serialize / get_object_vars / ==\n";
foreach (['isset' => fn($o) => isset($o->name), 'write' => function ($o) { $o->name = 'w'; }, 'unset' => function ($o) { unset($o->untyped); },
  'foreach' => function ($o) { foreach ($o as $k => $v) {} }, 'clone' => fn($o) => clone $o, 'serialize' => fn($o) => serialize($o),
  'gov' => fn($o) => get_object_vars($o), 'array cast' => fn($o) => (array) $o, 'json' => fn($o) => json_encode($o), 'var_export' => fn($o) => var_export($o, true),
  'print_r' => fn($o) => print_r($o, true), 'spl_object_id' => fn($o) => spl_object_id($o), 'instanceof' => fn($o) => $o instanceof E, 'get_class' => fn($o) => get_class($o),
  'property_exists' => fn($o) => property_exists($o, 'name'), '==' => fn($o) => $o == new E] as $k => $f) {
  $o = $r->newLazyGhost(function ($o) use ($k) { echo "  [init by $k]\n"; });
  echo "$k: "; $f($o); echo " lazy=", var_export($r->isUninitializedLazyObject($o), true), "\n";
}
echo "-- initializer throws\n";
$t = $r->newLazyGhost(function ($o) { $o->name = 'partial'; throw new RuntimeException('nope'); });
try { $t->name; } catch (RuntimeException $e) { echo $e->getMessage(), "\n"; }
var_dump($r->isUninitializedLazyObject($t));
echo "-- markLazyObjectAsInitialized / initializeLazyObject / getLazyInitializer\n";
$m = $r->newLazyGhost(function ($o) { echo "never\n"; });
var_dump($r->getLazyInitializer($m) instanceof Closure);
$r->markLazyObjectAsInitialized($m); var_dump($r->isUninitializedLazyObject($m), $m->name, $r->getLazyInitializer($m));
$n = $r->newLazyGhost(function ($o) { echo "forced\n"; });
var_dump($r->initializeLazyObject($n) === $n, $r->initializeLazyObject($n) === $n);
echo "-- skipLazyInitialization / isLazy\n";
$s = $r->newLazyGhost(function ($o) { echo "s-init\n"; });
var_dump($r->getProperty('name')->isLazy($s)); $r->getProperty('name')->skipLazyInitialization($s); var_dump($r->getProperty('name')->isLazy($s), $s->name, $r->isUninitializedLazyObject($s));
echo "-- SKIP_INITIALIZATION_ON_SERIALIZE\n";
$z = $r->newLazyGhost(function ($o) { echo "z-init\n"; }, ReflectionClass::SKIP_INITIALIZATION_ON_SERIALIZE);
echo serialize($z), "\n"; var_dump($r->isUninitializedLazyObject($z));

--EXPECT--
made
bool(true)
lazy ghost object(E)#3 (0) {
  ["id"]=>
  uninitialized(int)
  ["name"]=>
  uninitialized(string)
  ["x":"E":private]=>
  uninitialized(?E)
}
bool(true)
int(7)
-- read name
init(3)
string(6) "loaded"
bool(false)
object(E)#3 (5) {
  ["id"]=>
  int(7)
  ["name"]=>
  string(6) "loaded"
  ["p":protected]=>
  array(1) {
    [0]=>
    int(1)
  }
  ["x":"E":private]=>
  NULL
  ["untyped"]=>
  NULL
}
-- second ghost, method call
init2
hi dflt
-- isset / write / unset / foreach / clone / serialize / get_object_vars / ==
isset:   [init by isset]
 lazy=false
write:   [init by write]
 lazy=false
unset:   [init by unset]
 lazy=false
foreach:   [init by foreach]
 lazy=false
clone:   [init by clone]
 lazy=false
serialize:   [init by serialize]
 lazy=false
gov:   [init by gov]
 lazy=false
array cast:  lazy=true
json:   [init by json]
 lazy=false
var_export:   [init by var_export]
 lazy=false
print_r:  lazy=true
spl_object_id:  lazy=true
instanceof:  lazy=true
get_class:  lazy=true
property_exists:  lazy=true
==: ctor
  [init by ==]
 lazy=false
-- initializer throws
nope
bool(true)
-- markLazyObjectAsInitialized / initializeLazyObject / getLazyInitializer
bool(true)
bool(false)
string(4) "dflt"
NULL
forced
bool(true)
bool(true)
-- skipLazyInitialization / isLazy
bool(true)
bool(false)
string(4) "dflt"
bool(true)
-- SKIP_INITIALIZATION_ON_SERIALIZE
O:1:"E":0:{}
bool(true)
