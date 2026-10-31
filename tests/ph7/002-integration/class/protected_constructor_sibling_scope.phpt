--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A protected constructor is judged against the class declaring it, not a shared ancestor
--FILE--
<?php
class A4 { protected function __construct() { echo "A4\n"; } }
class B4 extends A4 { static function t() { new C4; } static function u() { new A4; } static function v() { $c = C4::make(); } }
class C4 extends A4 { protected function __construct() { echo "C4\n"; } static function make() { return new static; } }
class D4 extends A4 {}
class E4 extends A4 { static function t() { new D4; } }
foreach (['B4::u', 'B4::t', 'E4::t'] as $f) { try { $f(); } catch (Error $e) { echo $e->getMessage(), "\n"; } }
class A { protected function __construct() { echo "A\n"; } static function mk() { return new B; } }
class B extends A { protected function __construct() { echo "B\n"; } static function mkA() { return new A; } }
abstract class X { abstract protected function __construct(); }
class Y extends X { protected function __construct() { echo "Y\n"; } }
class Z extends X { protected function __construct() {} static function t() { return new Y; } }
trait T { protected function __construct() { echo "T\n"; } }
class U { use T; static function mk() { return new U; } }
class V { static function t() { return new U; } }
foreach (['A::mk', 'B::mkA', 'Z::t', 'U::mk', 'V::t', fn() => new A] as $f) { try { $f(); } catch (Error $e) { echo $e->getMessage(), "\n"; } }
--EXPECT--
A4
Call to protected C4::__construct() from scope B4
A4
B
A
Y
T
Call to protected U::__construct() from scope V
Call to protected A::__construct() from global scope
