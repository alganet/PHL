--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An interface declaring __toString extends Stringable
--FILE--
<?php
interface MyS { public function __toString(): string; }
interface Sub extends MyS {}
class C { public function __toString(): string { return 'c'; } }
class D implements Sub { public function __toString(): string { return 'd'; } }
abstract class E implements MyS {}
var_dump((new ReflectionClass(MyS::class))->getInterfaceNames());
var_dump((new ReflectionClass(Sub::class))->getInterfaceNames());
var_dump((new ReflectionClass(C::class))->getInterfaceNames());
var_dump((new ReflectionClass(D::class))->getInterfaceNames());
var_dump(is_subclass_of(MyS::class, Stringable::class), MyS::class instanceof Stringable);
var_dump(new D instanceof Stringable, class_implements(D::class), class_implements(MyS::class));
var_dump((new ReflectionClass(E::class))->getInterfaceNames());
--EXPECT--
array(1) {
  [0]=>
  string(10) "Stringable"
}
array(2) {
  [0]=>
  string(3) "MyS"
  [1]=>
  string(10) "Stringable"
}
array(1) {
  [0]=>
  string(10) "Stringable"
}
array(3) {
  [0]=>
  string(3) "Sub"
  [1]=>
  string(10) "Stringable"
  [2]=>
  string(3) "MyS"
}
bool(true)
bool(false)
bool(true)
array(3) {
  ["Sub"]=>
  string(3) "Sub"
  ["Stringable"]=>
  string(10) "Stringable"
  ["MyS"]=>
  string(3) "MyS"
}
array(1) {
  ["Stringable"]=>
  string(10) "Stringable"
}
array(2) {
  [0]=>
  string(3) "MyS"
  [1]=>
  string(10) "Stringable"
}
