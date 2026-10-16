--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
__PROPERTY__ names the property whose declaration or hook encloses it
--DESCRIPTION--
php 8.4 resolves __PROPERTY__ at compile time: the property in its hooks, its
default, its own attributes and its hooks' attributes; "" anywhere else. Every
function starts it empty, so a closure, arrow function or method inside a hook
answers "", while an anonymous class's constant there keeps the hook's
property. The spelling is case-insensitive, and defined() does not see it.
--FILE--
<?php
var_dump(__PROPERTY__, defined('__PROPERTY__'));
class A {
    #[Attr(__PROPERTY__)]
    public $p = [__PROPERTY__, __CLASS__];
    public static $s = __PROPERTY__;
    const C = __PROPERTY__;
    public $h {
        #[Attr(__PROPERTY__)]
        get => __Property__ . '|' . __FUNCTION__ . '|' . __METHOD__;
        set(#[Attr(__PROPERTY__)] $v) { static $once = __PROPERTY__; echo $once, "\n"; }
    }
    public $nested {
        get {
            $c = function () { return __PROPERTY__; };
            $a = fn() => __PROPERTY__;
            $o = new class { const K = __PROPERTY__; public $x = __PROPERTY__; function m($d = __PROPERTY__) { return $d . __PROPERTY__; } };
            return [$c(), $a(), $o::K, $o->x, $o->m(), match (1) { 1 => __PROPERTY__ }];
        }
    }
    function m($d = __PROPERTY__) { return [$d, __PROPERTY__]; }
    function __construct(public $q = __PROPERTY__ { get => __PROPERTY__ . $this->q; }) {}
}
$a = new A;
var_dump($a->p, A::$s, A::C, $a->h);
$a->h = 1;
var_dump($a->nested, $a->m(), $a->q);
$rp = new ReflectionProperty('A', 'p');
var_dump($rp->getAttributes()[0]->getArguments());
$rh = new ReflectionProperty('A', 'h');
var_dump($rh->getHook(PropertyHookType::Get)->getAttributes()[0]->getArguments());
var_dump($rh->getHook(PropertyHookType::Set)->getParameters()[0]->getAttributes()[0]->getArguments());
trait T { public $t { get => __PROPERTY__ . __TRAIT__; } }
class B { use T; }
var_dump((new B)->t);
--EXPECT--
string(0) ""
bool(false)
array(2) {
  [0]=>
  string(1) "p"
  [1]=>
  string(1) "A"
}
string(1) "s"
string(0) ""
string(20) "h|$h::get|A::$h::get"
h
array(6) {
  [0]=>
  string(0) ""
  [1]=>
  string(0) ""
  [2]=>
  string(6) "nested"
  [3]=>
  string(1) "x"
  [4]=>
  string(0) ""
  [5]=>
  string(6) "nested"
}
array(2) {
  [0]=>
  string(0) ""
  [1]=>
  string(0) ""
}
string(1) "q"
array(1) {
  [0]=>
  string(1) "p"
}
array(1) {
  [0]=>
  string(1) "h"
}
array(1) {
  [0]=>
  string(1) "h"
}
string(2) "tT"
