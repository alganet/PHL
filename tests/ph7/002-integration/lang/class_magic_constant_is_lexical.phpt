--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
__CLASS__ is the class that lexically encloses it, folded at compile time
--DESCRIPTION--
php's compiler folds __CLASS__: a closure keeps its class when rebound to
another scope ("" outside any class), a named function declared inside a
method has none, and only a trait's is left to the run time, where it is the
using class -- so a trait's int property defaulting to it is not refused.
--FILE--
<?php
class A { function f() { return function () { return __CLASS__; }; } }
class B {}
$c = Closure::bind((new A)->f(), null, B::class);
var_dump($c());
$g = function () { return __CLASS__; };
var_dump(Closure::bind($g, null, B::class)());
trait T { function t() { return [__CLASS__, (function () { return __CLASS__; })()]; } }
class U { use T; } var_dump((new U)->t());
function h() { return __CLASS__; } var_dump(h());
class A2 { function m() { function inner() { return __CLASS__; } return inner(); } }
var_dump((new A2)->m());
class B2 { function m() { return (new class { function n() { return __CLASS__; } })->n(); } }
var_dump(str_contains((new B2)->m(), 'class@anonymous'));
class E { public $p = __CLASS__; const C = __CLASS__; function d($x = __CLASS__) { return $x; } }
var_dump((new E)->p, E::C, (new E)->d());
trait TD { public int $x = __CLASS__; } echo "trait default left to the using class\n";
--EXPECT--
string(1) "A"
string(0) ""
array(2) {
  [0]=>
  string(1) "U"
  [1]=>
  string(1) "U"
}
string(0) ""
string(0) ""
bool(true)
string(1) "E"
string(1) "E"
string(1) "E"
trait default left to the using class
