--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Functions, classes and interfaces declared in a braced namespace body (and in a plain { } inside one) are bound when the file compiles, before the body runs
--FILE--
<?php
namespace A {
    var_dump(class_exists('A\X', false), interface_exists('A\I', false), function_exists('A\f'));
    var_dump(class_exists('B\Y', false), class_exists('B\W', false), function_exists('B\g'));
    interface I {}
    class X implements I { const K = 1; }
    function f() { return 'A\f'; }
}
namespace B {
    use A\X;
    class Y extends X {}
    function g() { return 'B\g ' . Y::K; }
    { class W extends Y {} }
}
namespace {
    var_dump(class_exists('Q', false));
    { { class Q {} } }
    echo \B\g(), "\n";
}
--EXPECT--
bool(false)
bool(true)
bool(true)
bool(false)
bool(false)
bool(true)
bool(true)
B\g 1
