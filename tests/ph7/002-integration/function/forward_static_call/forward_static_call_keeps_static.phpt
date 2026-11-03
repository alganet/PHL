--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
forward_static_call() hands the caller's late static binding on to a parent class's method
--FILE--
<?php
class A {
    const NAME = 'A';
    public static function test() { echo static::NAME, ' ', implode(',', func_get_args()), "\n"; }
    public function inst() { echo 'inst ', static::class, "\n"; }
}
class B extends A {
    const NAME = 'B';
    public static function test() {
        forward_static_call(['A', 'test'], 'arr');
        forward_static_call('A::test', 'str');
        forward_static_call_array(['A', 'test'], ['arr2']);
        forward_static_call_array('A::test', ['str2']);
        forward_static_call([new A, 'inst']);
        call_user_func(['A', 'test'], 'cuf');
        forward_static_call(['C', 'test'], 'unrelated');
        forward_static_call('strtoupper', 'x');
    }
}
class C { const NAME = 'C'; public static function test() { echo static::NAME, ' ', implode(',', func_get_args()), "\n"; } }
class D extends B { const NAME = 'D'; }
B::test();
D::test();
function f() { try { forward_static_call(['A', 'test']); } catch (Error $e) { echo $e->getMessage(), "\n"; } forward_static_call_array(['A', 'test'], ['from function']); }
f();
--EXPECT--
B arr
B str
B arr2
B str2
inst A
A cuf
C unrelated
D arr
D str
D arr2
D str2
inst A
A cuf
C unrelated
Cannot call forward_static_call() when no class scope is active
A from function
