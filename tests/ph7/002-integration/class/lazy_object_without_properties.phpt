--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A lazy object with no property to wait is initialized at once, and resetting an initialized proxy restores its slots
--FILE--
<?php
class E { function __destruct() { echo "E destructed\n"; } }
$r = new ReflectionClass(E::class);
// nothing to wait for: php makes the object initialized from the start
$g = $r->newLazyGhost(function () { echo "never\n"; });
$p = $r->newLazyProxy(function () { echo "never\n"; return new E; });
var_dump($r->isUninitializedLazyObject($g), $r->isUninitializedLazyObject($p), $g, $p);
var_dump($r->getLazyInitializer($g));
$g = $p = null;

class A {
    public function __construct(public $a, public $proxy) {}
    public function __destruct() { echo "A destructed\n"; var_dump($this); }
}
$ra = new ReflectionClass(A::class);
$proxy = $ra->newLazyProxy(fn($p) => new A(1, $p));
$ra->initializeLazyObject($proxy);
echo "reset\n";
// resetting an initialized proxy lets its instance go first, while the proxy
// still shows no property, and then makes it lazy again
$ra->resetAsLazyProxy($proxy, fn() => new A(2, null));
var_dump($ra->isUninitializedLazyObject($proxy), $proxy);
var_dump($proxy->a);
echo "end\n";

--EXPECT--
bool(false)
bool(false)
object(E)#3 (0) {
}
object(E)#4 (0) {
}
NULL
E destructed
E destructed
reset
A destructed
object(A)#5 (2) {
  ["a"]=>
  int(1)
  ["proxy"]=>
  object(A)#2 (0) {
  }
}
bool(true)
lazy proxy object(A)#2 (0) {
}
int(2)
end
A destructed
object(A)#5 (2) {
  ["a"]=>
  int(2)
  ["proxy"]=>
  NULL
}
