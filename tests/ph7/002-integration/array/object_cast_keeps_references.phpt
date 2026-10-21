--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The (object) cast keeps an element that is a reference as a reference
--FILE--
<?php
// `(object)` of an array hands each element that IS a reference to its property
// as that reference: writing the property writes the variable, var_dump()
// marks it, and a cast back to an array keeps it too. Other elements are copied.
$v = 1; $o = (object) ['a' => &$v, 'b' => 2, 5 => 'five'];
var_dump($o);
$o->a++; var_dump($v);
$c = clone $o; $c->a = 10; var_dump($v);
var_dump(get_object_vars($o), json_encode($o));
unset($o->a); var_dump($v); $o->a = 99; var_dump($v);
$w = 'w'; $arr = ['x' => &$w]; $o2 = (object) $arr; unset($arr); $o2->x = 'changed'; var_dump($w);
$z = 3; $o3 = (object) [&$z]; $back = (array) $o3; $back[0] = 4; var_dump($z);
function mk() { $q = 'q'; return (object) ['q' => &$q]; } $o4 = mk(); $o4->q = 'r'; var_dump($o4);
--EXPECT--
object(stdClass)#1 (3) {
  ["a"]=>
  &int(1)
  ["b"]=>
  int(2)
  ["5"]=>
  string(4) "five"
}
int(2)
int(10)
array(3) {
  ["a"]=>
  &int(10)
  ["b"]=>
  int(2)
  [5]=>
  string(4) "five"
}
string(25) "{"a":10,"b":2,"5":"five"}"
int(10)
int(10)
string(7) "changed"
int(4)
object(stdClass)#5 (1) {
  ["q"]=>
  string(1) "r"
}
