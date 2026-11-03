--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
substr_replace() casts array elements the user-visible way, in php's order, without retyping them
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$b = [0, 1, 2]; var_dump(substr_replace("test", $b, "1"), $b);
$v = 'hello'; var_dump(substr_replace([&$v, 'x'], 'Z', 1, 1));
var_dump(substr_replace(['abc', ['n']], 'Z', 1, 1));
var_dump(substr_replace(['abc', 'def'], ['1', ['q']], [1, [2]], [0, ['r']]));
var_dump(substr_replace(['abc', 5, 1.5, true, null], 'Z', 0, 1));
var_dump(substr_replace(['k' => 'abc', 'm' => 'def'], ['X'], 1));
class W { function __toString(): string { global $reps; $reps[] = 'late'; $reps[0] = 'changed'; return 'W'; } }
$reps = [new W, 'b', 'c'];
var_dump(substr_replace(['111', '222', '333', '444'], $reps, 1, 1), $reps);
class T { function __toString(): string { global $order; $order[] = 'repl'; return 'T'; } }
$order = [];
var_dump(substr_replace(['a', 'b'], [new T, new T], 0, 0), $order);
try { var_dump(substr_replace(['a', 'b'], [new stdClass, 'q'], 0, 0)); } catch (Error $e) { echo $e->getMessage(), "\n"; }
--EXPECTF--
string(2) "t0"
array(3) {
  [0]=>
  int(0)
  [1]=>
  int(1)
  [2]=>
  int(2)
}
array(2) {
  [0]=>
  string(5) "hZllo"
  [1]=>
  string(2) "xZ"
}

Warning: Array to string conversion in %s on line 4
array(2) {
  [0]=>
  string(3) "aZc"
  [1]=>
  string(5) "AZray"
}

Warning: Array to string conversion in %s on line 5
array(2) {
  [0]=>
  string(4) "a1bc"
  [1]=>
  string(7) "dArrayf"
}
array(5) {
  [0]=>
  string(3) "Zbc"
  [1]=>
  string(1) "Z"
  [2]=>
  string(3) "Z.5"
  [3]=>
  string(1) "Z"
  [4]=>
  string(1) "Z"
}
array(2) {
  ["k"]=>
  string(2) "aX"
  ["m"]=>
  string(1) "d"
}
array(4) {
  [0]=>
  string(3) "1W1"
  [1]=>
  string(3) "2b2"
  [2]=>
  string(3) "3c3"
  [3]=>
  string(2) "44"
}
array(4) {
  [0]=>
  string(7) "changed"
  [1]=>
  string(1) "b"
  [2]=>
  string(1) "c"
  [3]=>
  string(4) "late"
}
array(2) {
  [0]=>
  string(2) "Ta"
  [1]=>
  string(2) "Tb"
}
array(2) {
  [0]=>
  string(4) "repl"
  [1]=>
  string(4) "repl"
}
Object of class stdClass could not be converted to string
