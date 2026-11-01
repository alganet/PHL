--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A promoted by-reference constructor parameter binds the property to the argument
--FILE--
<?php
class Ary { public function __construct(public array &$array, public int &$n = 0) {} }
$a = []; $x = 1;
$o = new Ary($a, $x);
$a[] = 42; $x = 9;
var_dump($o->array, $o->n);
$o->array[] = 7; $o->n = 3;
var_dump($a, $x);
try { $x = 'nope'; } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
var_dump($o->n);
class Opt { public function __construct(public ?array &$list = null) {} }
$opt = new Opt();
var_dump($opt->list);

--EXPECT--
array(1) {
  [0]=>
  int(42)
}
int(9)
array(2) {
  [0]=>
  int(42)
  [1]=>
  int(7)
}
int(3)
Cannot assign string to reference held by property Ary::$n of type int
int(3)
NULL
