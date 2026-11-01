--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An ancestor class may initialize a readonly property its child declares
--FILE--
<?php
class A { public function init(object $o) { $o->p = 1; return $o->p; } }
class B extends A { public readonly int $p; }
class C extends A { public function init2(B $b) { $b->p = 2; return $b->p; } }
class D { public function init(B $b) { $b->p = 3; } }
foreach ([fn() => (new A)->init(new B), fn() => (new C)->init2(new B), fn() => (new D)->init(new B)] as $f) {
    try {
        var_dump($f());
    } catch (Error $e) {
        echo $e->getMessage(), "\n";
    }
}
class Base {
    protected readonly int $prop;
    public function __construct() { $this->prop = 42; }
}
class Child extends Base {
    public readonly int $prop;
}
var_dump((new Child)->prop);
--EXPECT--
int(1)
Cannot modify protected(set) readonly property B::$p from scope C
Cannot modify protected(set) readonly property B::$p from scope D
int(42)
