--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
resetAsLazyGhost() runs the destructor (unless SKIP_DESTRUCTOR), drops dynamic properties, hands the initializer the class defaults, and a ghost never initialized is never destructed
--FILE--
<?php
#[AllowDynamicProperties]
class E {
    public $a = 1;
    public int $b;
    public $c = 'c';
    function __construct() { $this->a = 10; $this->b = 20; }
    function __destruct() { echo "destruct #", spl_object_id($this), "\n"; }
}
$r = new ReflectionClass(E::class);

echo "-- the destructor runs, then the object waits\n";
$o = new E;
$o->dyn = 5;
$r->resetAsLazyGhost($o, function ($x) { echo "init sees a=", var_export($x->a, true), "\n"; $x->b = 2; });
var_dump($r->isUninitializedLazyObject($o));
echo $o->c, "\n";
var_dump($r->isUninitializedLazyObject($o), isset($o->dyn), $o->a, $o->b);

echo "-- SKIP_DESTRUCTOR, and a ghost never initialized is never destructed\n";
$p = new E;
$r->resetAsLazyGhost($p, function ($x) { echo "never\n"; }, ReflectionClass::SKIP_DESTRUCTOR);
var_dump($p);
unset($p);
echo "unset done\n";

echo "-- refusals\n";
$n = new E;
foreach ([
    fn() => $r->resetAsLazyGhost(new ArrayObject, fn($x) => null),
    fn() => $r->resetAsLazyGhost($r->newLazyGhost(fn($x) => null), fn($x) => null),
    fn() => $r->resetAsLazyGhost($n, fn($x) => null, 1),
] as $f) {
    try { $f(); } catch (Throwable $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
}

unset($n, $f);
echo "-- a reset object destructs again at the end\n";
--EXPECT--
-- the destructor runs, then the object waits
destruct #2
bool(true)
init sees a=1
c
bool(false)
bool(false)
int(1)
int(2)
-- SKIP_DESTRUCTOR, and a ghost never initialized is never destructed
lazy ghost object(E)#3 (0) {
  ["b"]=>
  uninitialized(int)
}
unset done
-- refusals
TypeError: ReflectionClass::resetAsLazyGhost(): Argument #1 ($object) must be of type E, ArrayObject given
ReflectionException: Object is already lazy
ReflectionException: ReflectionClass::resetAsLazyGhost(): Argument #3 ($options) contains invalid flags
destruct #3
-- a reset object destructs again at the end
destruct #2
