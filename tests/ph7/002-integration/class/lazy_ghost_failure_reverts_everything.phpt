--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A failed ghost initializer undoes all its effects, not only on the waiting slots
--FILE--
<?php
#[AllowDynamicProperties]
class C { public $a = 1; public int $b = 2; public int $c; }
$r = new ReflectionClass(C::class);
$g = $r->newLazyGhost(function ($o) {
    $o->a = 3; $o->b = 4; $o->c = 5; $o->d = 6;
    throw new Exception('initializer failed');
});
// set without initializing: not waiting any more, but still snapshotted
(new ReflectionProperty(C::class, 'c'))->setRawValueWithoutLazyInitialization($g, 0);
try { $r->initializeLazyObject($g); } catch (Exception $e) { echo $e->getMessage(), "\n"; }
// every effect of the failed initializer is undone: c keeps 0, d is gone
var_dump($g, $r->isUninitializedLazyObject($g));

--EXPECT--
initializer failed
lazy ghost object(C)#3 (1) {
  ["b"]=>
  uninitialized(int)
  ["c"]=>
  int(0)
}
bool(true)
