--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A protected member redeclared over a parent's private one is out of a sibling's reach
--FILE--
<?php
class A {
    protected static function ma() { return 'A::ma'; }
    private static function mp() { return 'A::mp'; }
    protected $pa = 'A::pa';
    private $pp = 'A::pp';
}
class B1 extends A {
    protected static function ma() { return 'B1::ma'; }
    protected static function mp() { return 'B1::mp'; }
    protected static function mb() { return 'B1::mb'; }
    protected $pa = 'B1::pa';
    protected $pp = 'B1::pp';
}
class B2 extends A {
    static function test() {
        foreach (['ma', 'mp', 'mb'] as $m) {
            try { echo B1::$m(), "\n"; } catch (Error $e) { echo $e->getMessage(), "\n"; }
            var_dump(is_callable("B1::$m"));
        }
        $b = new B1;
        foreach (['pa', 'pp'] as $p) {
            try { echo $b->$p, "\n"; } catch (Error $e) { echo $e->getMessage(), "\n"; }
        }
    }
}
B2::test();

--EXPECT--
B1::ma
bool(true)
Call to protected method B1::mp() from scope B2
bool(false)
Call to protected method B1::mb() from scope B2
bool(false)
B1::pa
Cannot access protected property B1::$pp
