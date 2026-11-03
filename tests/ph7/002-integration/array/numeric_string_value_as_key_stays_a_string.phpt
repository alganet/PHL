--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A numeric-string value used as a key stays a string in its own array
--FILE--
<?php
$vals = ['7', 'x', '-3', '07'];
array_flip($vals);
var_dump($vals);
$keys = ['8', '9'];
var_dump(array_fill_keys($keys, 0), $keys);
$rows = [['id' => '3', 'n' => 'a'], ['id' => 'x', 'n' => 'b']];
var_dump(array_column($rows, null, 'id'));
var_dump($rows[0]['id']);
--EXPECT--
array(4) {
  [0]=>
  string(1) "7"
  [1]=>
  string(1) "x"
  [2]=>
  string(2) "-3"
  [3]=>
  string(2) "07"
}
array(2) {
  [8]=>
  int(0)
  [9]=>
  int(0)
}
array(2) {
  [0]=>
  string(1) "8"
  [1]=>
  string(1) "9"
}
array(2) {
  [3]=>
  array(2) {
    ["id"]=>
    string(1) "3"
    ["n"]=>
    string(1) "a"
  }
  ["x"]=>
  array(2) {
    ["id"]=>
    string(1) "x"
    ["n"]=>
    string(1) "b"
  }
}
string(1) "3"
