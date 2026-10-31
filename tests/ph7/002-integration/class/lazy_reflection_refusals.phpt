--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Reflection refuses lazy operations on dynamic, static and virtual properties and on classes inheriting an internal class
--FILE--
<?php
#[AllowDynamicProperties]
class C { public $a = 1; public static $s; public $v { get => 'v'; } }
class D extends DateTime {}
class E extends ArrayObject {}
function t($f) { try { $f(); echo "ok\n"; } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; } }
$c = new C; $c->dyn = 1;
foreach (['dyn', 's', 'v', 'a'] as $p) {
    $rp = new ReflectionProperty($c, $p);
    t(fn() => $rp->skipLazyInitialization($c));
    t(fn() => $rp->setRawValueWithoutLazyInitialization($c, 2));
    var_dump($rp->isLazy($c));
}
foreach ([D::class, E::class, DateTime::class, stdClass::class] as $cls) {
    $r = new ReflectionClass($cls);
    t(fn() => $r->newLazyGhost(function () {}));
    t(fn() => $r->newLazyProxy(fn() => null));
}
$r = new ReflectionClass(D::class);
$d = new D;
t(fn() => $r->resetAsLazyGhost($d, function () {}));
// a proxy answers for its real instance
$rc = new ReflectionClass(C::class);
$p = $rc->newLazyProxy(fn() => new C);
$p->a;
$rp = new ReflectionProperty(C::class, 'a');
$rp->setRawValueWithoutLazyInitialization($p, 9);
var_dump($p->a, $rp->isLazy($p));

--EXPECT--
ReflectionException: Can not use skipLazyInitialization on dynamic property C::$dyn
ReflectionException: Can not use setRawValueWithoutLazyInitialization on dynamic property C::$dyn
bool(false)
ReflectionException: Can not use skipLazyInitialization on static property C::$s
ReflectionException: Can not use setRawValueWithoutLazyInitialization on static property C::$s
bool(false)
ReflectionException: Can not use skipLazyInitialization on virtual property C::$v
ReflectionException: Can not use setRawValueWithoutLazyInitialization on virtual property C::$v
bool(false)
ok
ok
bool(false)
Error: Cannot make instance of internal class lazy: D inherits internal class DateTime
Error: Cannot make instance of internal class lazy: D inherits internal class DateTime
Error: Cannot make instance of internal class lazy: E inherits internal class ArrayObject
Error: Cannot make instance of internal class lazy: E inherits internal class ArrayObject
Error: Cannot make instance of internal class lazy: DateTime is internal
Error: Cannot make instance of internal class lazy: DateTime is internal
ok
ok
Error: Cannot make instance of internal class lazy: D inherits internal class DateTime
int(9)
bool(false)
