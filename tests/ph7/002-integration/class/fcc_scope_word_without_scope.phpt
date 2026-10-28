--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A first-class callable through a scope word with no class scope says php's Cannot access
--FILE--
<?php
foreach ([
    fn() => static::f(...),
    fn() => self::f(...),
    fn() => parent::f(...),
    fn() => Nope::f(...),
] as $make) {
    try {
        $make();
    } catch (Error $e) {
        echo get_class($e), ": ", $e->getMessage(), "\n";
    }
}
class A {
    static function f() { return "A::f"; }
    static function g() { return static::f(...); }
}
echo (A::g())(), "\n";
--EXPECT--
Error: Cannot access "static" when no class scope is active
Error: Cannot access "self" when no class scope is active
Error: Cannot access "parent" when no class scope is active
Error: Class "Nope" not found
A::f
