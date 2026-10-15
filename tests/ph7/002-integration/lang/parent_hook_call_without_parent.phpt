--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
parent::$x::get()/set() in a class with no parent refuses when it runs
--DESCRIPTION--
php compiles a parent hook call whatever the class declares, and refuses a
missing parent with an Error only when the hook runs -- a subclass reading
the inherited hook gets the same Error, since the hook's scope is still the
parentless class.
--FILE--
<?php
class A {
    public int $y {
        get => parent::$y::get();
        set { parent::$y::set($value); }
    }
}
class B extends A {}
foreach ([new A, new B] as $o) {
    try { var_dump($o->y); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), " @", $e->getLine(), "\n"; }
    try { $o->y = 3; } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), " @", $e->getLine(), "\n"; }
}
$o = new class { public $z { get => parent::$z::get(); } };
try { var_dump($o->z); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
echo "done\n";
--EXPECT--
Error: Cannot use "parent" when current class scope has no parent @4
Error: Cannot use "parent" when current class scope has no parent @5
Error: Cannot use "parent" when current class scope has no parent @4
Error: Cannot use "parent" when current class scope has no parent @5
Error: Cannot use "parent" when current class scope has no parent
done
