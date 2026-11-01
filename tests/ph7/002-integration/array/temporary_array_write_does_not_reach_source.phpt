--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A write into an array a call returned by value does not reach the array it was copied from
--FILE--
<?php
class F { public $a = [5]; public $s = []; function get() { return $this->a; } static function sg() { return F::$st; } public static $st = [7]; }
$f = new F;
$f->get()[0] = 1;
var_dump($f->a);
F::sg()[0] = 2;
var_dump(F::$st);
$g = [9];
function gg() { global $g; return $g; }
gg()[0] = 3;
var_dump($g);
$h = fn() => $f->a;
$h()[1] = 4;
var_dump($f->a);

--EXPECT--
array(1) {
  [0]=>
  int(5)
}
array(1) {
  [0]=>
  int(7)
}
array(1) {
  [0]=>
  int(9)
}
array(1) {
  [0]=>
  int(5)
}
