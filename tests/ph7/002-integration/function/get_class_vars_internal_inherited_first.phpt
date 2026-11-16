--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
get_class_vars() lists an internal class's inherited properties first
--FILE--
<?php
// An internal class is registered with its parent before it declares its own
// properties, so the inherited ones come first; a user class lists its own first.
class A { public $a; }
class B extends A { public $b; }
class F extends ReflectionMethod { public $f; }
var_dump(array_keys(get_class_vars('ReflectionMethod')));
var_dump(array_keys(get_class_vars('B')));
var_dump(array_keys(get_class_vars('F')));
var_dump(array_keys(get_object_vars(new ReflectionMethod('ArrayObject', 'count'))));
--EXPECT--
array(2) {
  [0]=>
  string(4) "name"
  [1]=>
  string(5) "class"
}
array(2) {
  [0]=>
  string(1) "b"
  [1]=>
  string(1) "a"
}
array(3) {
  [0]=>
  string(1) "f"
  [1]=>
  string(4) "name"
  [2]=>
  string(5) "class"
}
array(2) {
  [0]=>
  string(4) "name"
  [1]=>
  string(5) "class"
}
