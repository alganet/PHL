--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
What a proxy's factory writes to the proxy stays if the factory fails and is wiped if it succeeds
--FILE--
<?php
class C { public $a = 1; public int $b = 2; }
$r = new ReflectionClass(C::class);
$p = $r->newLazyProxy(function ($o) {
    $o->a = 3; $o->b = 4;
    throw new Exception('factory failed');
});
try { $r->initializeLazyObject($p); } catch (Exception $e) { echo $e->getMessage(), "\n"; }
unset($e);   // its trace holds the proxy
// a proxy whose factory runs is no lazy object: what it wrote stays
var_dump($p, $r->isUninitializedLazyObject($p), $p->a);

$p = $r->newLazyProxy(function ($o) {
    $o->a = 30;
    return new C;
});
var_dump($p->b);
// ...and once the factory succeeds every slot forwards: its write is gone
var_dump($p, $p->a);

--EXPECT--
factory failed
lazy proxy object(C)#3 (2) {
  ["a"]=>
  int(3)
  ["b"]=>
  int(4)
}
bool(true)
int(3)
int(2)
lazy proxy object(C)#5 (1) {
  ["instance"]=>
  object(C)#3 (2) {
    ["a"]=>
    int(1)
    ["b"]=>
    int(2)
  }
}
int(1)
