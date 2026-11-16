--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A deprecated class constant's notice names its declaring class
--FILE--
<?php
// A #[\Deprecated] class constant's notice names the class that DECLARES it.
set_error_handler(function ($no, $msg) { echo "E$no: $msg\n"; return true; });
class A { #[\Deprecated(since: '8.3')] const X = 1; }
class B extends A {}
var_dump(B::X, A::X, constant('B::X'));
interface I { #[\Deprecated('use J')] const Y = 2; }
class C implements I {}
var_dump(C::Y, I::Y);
trait T { #[\Deprecated] const Z = 3; }
class D { use T; }
class E extends D {}
var_dump(E::Z, D::Z);
class F extends B { static function get() { return [static::X, parent::X, self::X]; } }
var_dump(F::get());
enum Suit { #[\Deprecated] case Old; }
var_dump(Suit::Old);
--EXPECT--
E16384: Constant A::X is deprecated since 8.3
E16384: Constant A::X is deprecated since 8.3
E16384: Constant A::X is deprecated since 8.3
int(1)
int(1)
int(1)
E16384: Constant I::Y is deprecated, use J
E16384: Constant I::Y is deprecated, use J
int(2)
int(2)
E16384: Constant D::Z is deprecated
E16384: Constant D::Z is deprecated
int(3)
int(3)
E16384: Constant A::X is deprecated since 8.3
E16384: Constant A::X is deprecated since 8.3
E16384: Constant A::X is deprecated since 8.3
array(3) {
  [0]=>
  int(1)
  [1]=>
  int(1)
  [2]=>
  int(1)
}
E16384: Enum case Suit::Old is deprecated
enum(Suit::Old)
