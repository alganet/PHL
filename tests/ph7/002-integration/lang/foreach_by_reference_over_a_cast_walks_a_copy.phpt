--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A foreach by reference over a cast walks a temporary copy and never writes into the variable
--FILE--
<?php
// a cast is a temporary: walking it by reference never writes into the variable
$r = [['a' => 1, 'b' => 2]];
foreach ((array)$r as &$x) unset($x['a']);
unset($x);
var_dump($r);
$s = [1, 2];
foreach ((array)$s as &$y) $y *= 10;
unset($y);
var_dump($s);
$v = [3];
foreach ((array)$v as $k => &$q) { $q = 9; }
unset($q);
var_dump($v);
$o = new stdClass; $o->p = 1;
foreach ((array)$o as &$z) $z = 5;
unset($z);
var_dump($o);
$n = null;
foreach ((array)$n as &$m) $m = 1;
var_dump($n);
// ...while the variable itself is still written through
$w = [1, 2];
foreach ($w as &$e) $e *= 10;
unset($e);
var_dump($w);
$t = [1, 2];
foreach ((array)$t as &$f) { $t[] = 3; $f = 0; }
unset($f);
var_dump($t);
--EXPECT--
array(1) {
  [0]=>
  array(2) {
    ["a"]=>
    int(1)
    ["b"]=>
    int(2)
  }
}
array(2) {
  [0]=>
  int(1)
  [1]=>
  int(2)
}
array(1) {
  [0]=>
  int(3)
}
object(stdClass)#1 (1) {
  ["p"]=>
  int(1)
}
NULL
array(2) {
  [0]=>
  int(10)
  [1]=>
  int(20)
}
array(4) {
  [0]=>
  int(1)
  [1]=>
  int(2)
  [2]=>
  int(3)
  [3]=>
  int(3)
}
