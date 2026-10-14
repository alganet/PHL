--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
parent::$x::get()/set() over a parent property with no hooks reads and writes the store
--DESCRIPTION--
A parent property declared without hooks has no hook to call: php reads or
writes the property's store directly, and a set answers the value written.
A parent without the property, or with it private, refuses as a property
access from there would. The access is no call, so it leaves no trace frame.
--FILE--
<?php
class P { public $x = 1; }
class C extends P {
    public $x { get => parent::$x::get() + 10; set { parent::$x::set($value * 2); } }
}
$c = new C;
var_dump($c->x);
$c->x = 5;
var_dump($c->x);

class TP { public int $x = 1; }
class TC extends TP {
    public int $x { get => parent::$x::get() + 100; set { var_dump(parent::$x::set($value)); } }
}
$t = new TC;
try { var_dump($t->x); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
$t->x = "7";
var_dump($t->x);
var_dump($t);

class G { private $w = 9; }
class H extends G { public $w { get => parent::$w::get(); } }
try { var_dump((new H)->w); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }

class M {}
class F extends M { public $z { get => parent::$z::get(); } }
(new F)->z;
--EXPECTF--
int(10)
int(20)
Error: Typed property TC::$x must not be accessed before initialization
int(7)
int(107)
object(TC)#2 (1) {
  ["x"]=>
  int(7)
}
Error: Cannot access private property G::$w
PHP Fatal error:  Uncaught Error: Undefined property M::$z in %s:26
Stack trace:
#0 %s(27): F->$z::get()
#1 {main}
  thrown in %s on line 26
