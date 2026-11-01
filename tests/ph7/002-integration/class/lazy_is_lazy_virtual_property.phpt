--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ReflectionProperty::isLazy() is false for a virtual property
--FILE--
<?php
class C { public static $s; public int $t; public $u; public $v { get => 'v'; } }
$r = new ReflectionClass(C::class);
foreach (['g' => $r->newLazyGhost(function () {}), 'p' => $r->newLazyProxy(fn() => new C)] as $k => $o) {
    foreach (['s', 't', 'u', 'v'] as $n) {
        printf("%s %s: %d\n", $k, $n, (new ReflectionProperty(C::class, $n))->isLazy($o));
    }
}

--EXPECT--
g s: 0
g t: 1
g u: 1
g v: 0
p s: 0
p t: 1
p u: 1
p v: 0
