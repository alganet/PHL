--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A first-class callable in a constant expression is not made through __callStatic
--FILE--
<?php
class Foo {
    public static function __callStatic($n, $a) { return "magic $n"; }
    public static function real() { return "real"; }
    private static function hidden() { return "hidden"; }
}
const DIRECT = Foo::real(...);
echo (DIRECT)(), "\n";
$reads = [
    'global const' => function () { eval('const MAGIC = Foo::myMethod(...);'); return MAGIC; },
    'class const' => function () { eval('class K { const C = Foo::other(...); }'); return K::C; },
    'private method' => function () { eval('const PRIV = Foo::hidden(...);'); return PRIV; },
    'parameter default' => function () { eval('function f($x = Foo::q(...)) { return $x; }'); return f(); },
];
foreach ($reads as $what => $read) {
    try {
        $c = $read();
        echo "$what: ", $c(), "\n";
    } catch (Error $e) {
        echo "$what: ", $e->getMessage(), "\n";
    }
}
$plain = Foo::myMethod(...);
echo "outside a constant expression: ", $plain(), "\n";
--EXPECT--
real
global const: Creating a callable for the magic __callStatic() method is not supported in constant expressions
class const: Creating a callable for the magic __callStatic() method is not supported in constant expressions
private method: Creating a callable for the magic __callStatic() method is not supported in constant expressions
parameter default: Creating a callable for the magic __callStatic() method is not supported in constant expressions
outside a constant expression: magic myMethod
