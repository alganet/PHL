--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A static method called through an object binds no $this
--FILE--
<?php
class Base {
    public $v = 'inst';
    static function make() { return new static; }
    static function who() { return [static::class, get_called_class(), self::class, isset($this)]; }
    function inst() { return [static::who(), self::who(), $this->who()]; }
    static function closure() { return (function () { return isset($this) ? 'this' : 'none'; })(); }
    static function callInst($o) { return $o->inst()[2][0]; }
    static function &refStatic() { static $x = 1; return $x; }
}
class Kid extends Base {}
$k = new Kid;
var_dump(get_class($k->make()), $k->who(), $k->inst(), $k->closure(), Kid::callInst($k), $k->refStatic());
var_dump(array_map([$k, 'who'], [1])[0], call_user_func([$k, 'make']) instanceof Kid);

class Foo2 { static function bar() { return isset($this) ? 'this' : 'none'; } static function who() { return static::class; } }
class Sub2 extends Foo2 {}
$f = new Sub2;
var_dump(call_user_func([$f, 'bar']), array_map([$f, 'bar'], [1])[0], ([$f, 'bar'])(), $f->bar(), $f::bar(),
         call_user_func_array([$f, 'bar'], []), Closure::fromCallable([$f, 'bar'])(), [$f, 'bar'](...)());
var_dump(call_user_func([$f, 'who']), ([$f, 'who'])());

--EXPECT--
string(3) "Kid"
array(4) {
  [0]=>
  string(3) "Kid"
  [1]=>
  string(3) "Kid"
  [2]=>
  string(4) "Base"
  [3]=>
  bool(false)
}
array(3) {
  [0]=>
  array(4) {
    [0]=>
    string(3) "Kid"
    [1]=>
    string(3) "Kid"
    [2]=>
    string(4) "Base"
    [3]=>
    bool(false)
  }
  [1]=>
  array(4) {
    [0]=>
    string(3) "Kid"
    [1]=>
    string(3) "Kid"
    [2]=>
    string(4) "Base"
    [3]=>
    bool(false)
  }
  [2]=>
  array(4) {
    [0]=>
    string(3) "Kid"
    [1]=>
    string(3) "Kid"
    [2]=>
    string(4) "Base"
    [3]=>
    bool(false)
  }
}
string(4) "none"
string(3) "Kid"
int(1)
array(4) {
  [0]=>
  string(3) "Kid"
  [1]=>
  string(3) "Kid"
  [2]=>
  string(4) "Base"
  [3]=>
  bool(false)
}
bool(true)
string(4) "none"
string(4) "none"
string(4) "none"
string(4) "none"
string(4) "none"
string(4) "none"
string(4) "none"
string(4) "none"
string(4) "Sub2"
string(4) "Sub2"
