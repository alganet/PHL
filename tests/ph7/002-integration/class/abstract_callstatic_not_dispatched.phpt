--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An abstract __callStatic is not dispatched
--FILE--
<?php
interface I { public static function __callStatic($m, $a); }
try { I::z(); } catch (Error $e) { echo $e->getMessage(), "\n"; }
abstract class Foo { abstract public static function __callStatic($m, $a); }
try { Foo::bar(1, 2); } catch (Error $e) { echo $e->getMessage(), "\n"; }
class Bar extends Foo { public static function __callStatic($m, $a) { return "Bar handled $m"; } }
echo Bar::x(), "\n";
abstract class F {
    abstract public function __call($m, $a);
    abstract public static function __callStatic($m, $a);
    public function t() { return F::q(); }
}
class G extends F {
    public function __call($m, $a) { return "call $m"; }
    public static function __callStatic($m, $a) { return "static $m"; }
}
echo (new G)->t(), "\n";
--EXPECT--
Cannot call abstract method I::z()
Cannot call abstract method Foo::bar()
Bar handled x
call q
