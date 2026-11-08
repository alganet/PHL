--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Incrementing a missing ArrayObject key warns as a read of it does
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$y = new ArrayObject();
$y['a']['b']++;
$y[5]++;
$y['7']--;
$y[1.0] .= 'x';
$y['c']['d'] .= 'q';
$y['w']['v'] = 1;
$r = &$y['ref'];
$y['p'] ??= 3;
var_dump($y->getArrayCopy());
class S extends ArrayObject { function offsetSet($k, $v): void { echo "set $k\n"; parent::offsetSet($k, $v); } }
$s = new S; $s['z']++; $s['z2'] += 1; var_dump($s->getArrayCopy());
--EXPECTF--

Warning: Undefined array key "a" in %s on line 3

Warning: Undefined array key "b" in %s on line 3

Warning: Undefined array key 5 in %s on line 4

Warning: Undefined array key 7 in %s on line 5

Warning: Decrement on type null has no effect, this will change in the next major version of PHP in %s on line 5

Warning: Undefined array key 1 in %s on line 6

Warning: Undefined array key "c" in %s on line 7

Warning: Undefined array key "d" in %s on line 7
array(8) {
  ["a"]=>
  array(1) {
    ["b"]=>
    int(1)
  }
  [5]=>
  int(1)
  [7]=>
  NULL
  [1]=>
  string(1) "x"
  ["c"]=>
  array(1) {
    ["d"]=>
    string(1) "q"
  }
  ["w"]=>
  array(1) {
    ["v"]=>
    int(1)
  }
  ["ref"]=>
  &NULL
  ["p"]=>
  int(3)
}

Warning: Undefined array key "z" in %s on line 13

Warning: Undefined array key "z2" in %s on line 13
set z2
array(2) {
  ["z"]=>
  int(1)
  ["z2"]=>
  int(1)
}
