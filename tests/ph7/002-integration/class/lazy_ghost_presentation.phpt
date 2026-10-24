--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A lazy ghost is presented as php presents unset slots: var_dump says lazy ghost and lists only typed properties as uninitialized, (array) and print_r show only what is initialized
--FILE--
<?php
class E { public int $id; public string $name = 'dflt'; protected $p = [1]; private ?E $x = null; public $untyped; public readonly int $ro;
  function __construct() { echo "ctor\n"; } }
class F extends E { public $extra = 5; }
$r = new ReflectionClass(E::class);
$g = $r->newLazyGhost(function ($o) { echo "init\n"; });
var_dump((array) $g);
print_r($g); echo "\n";
$r->getProperty('id')->setRawValueWithoutLazyInitialization($g, 3);
var_dump($g); print_r($g); echo "\n"; var_dump((array) $g);
$f = (new ReflectionClass(F::class))->newLazyGhost(function ($o) { echo "init F\n"; });
var_dump($f);
debug_zval_refcount: ;
echo json_encode(['lazy' => (new ReflectionClass(E::class))->isUninitializedLazyObject($g)]), "\n";
var_dump($r->getProperty('ro')->isLazy($g));

--EXPECT--
array(0) {
}
E Object
(
)

lazy ghost object(E)#3 (1) {
  ["id"]=>
  int(3)
  ["name"]=>
  uninitialized(string)
  ["x":"E":private]=>
  uninitialized(?E)
  ["ro"]=>
  uninitialized(int)
}
E Object
(
    [id] => 3
)

array(1) {
  ["id"]=>
  int(3)
}
lazy ghost object(F)#6 (0) {
  ["id"]=>
  uninitialized(int)
  ["name"]=>
  uninitialized(string)
  ["x":"E":private]=>
  uninitialized(?E)
  ["ro"]=>
  uninitialized(int)
}
{"lazy":true}
bool(true)
