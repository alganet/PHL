--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ReflectionClass::getProperty() takes a fully qualified Base::prop name
--FILE--
<?php
spl_autoload_register(function ($n) { echo "autoload $n\n"; });
class P { public $pp = 1; private $priv = 2; }
class C extends P { public $cp = 3; }
class O { public $op; }
$rc = new ReflectionClass("C");
foreach (["UndefC::p", "P::pp", "C::cp", "O::op", "P::nope", "C::pp", "P::priv", "c::cp", "::cp", "C::", "P::pp::x", "\\P::pp"] as $n) {
    try { $p = $rc->getProperty($n); echo "$n => ", $p->class, "::", $p->name, "\n"; }
    catch (ReflectionException $e) { echo "$n => ", $e->getMessage(), "\n"; }
}
--EXPECT--
autoload UndefC
UndefC::p => Class "UndefC" does not exist
P::pp => P::pp
C::cp => C::cp
O::op => Fully qualified property name O::$op does not specify a base class of C
P::nope => Property P::$nope does not exist
C::pp => P::pp
P::priv => P::priv
c::cp => C::cp
::cp => Class "" does not exist
C:: => Property C::$ does not exist
P::pp::x => Property P::$pp::x does not exist
\P::pp => P::pp
