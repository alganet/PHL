--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
array_replace() and array_merge() replace a referenced element instead of writing through it
--FILE--
<?php
$y = 7; $base = ['a' => &$y, 3 => 1]; $z = array_replace($base, ['a' => 8, 3 => 2]); var_dump($y, $z);
$r = 5; $x = array_replace(['a' => 1], ['a' => &$r]); $r = 6; var_dump($x);
$m = 1; $mm = array_merge(['a' => &$m, 0 => 'z'], ['a' => 2, 0 => 'q']); var_dump($m, $mm);
$n = 1; $nn = ['a' => &$n] + ['a' => 3]; var_dump($n);
$q = [1]; $qq = array_merge_recursive(['a' => &$q], ['a' => [2]]); var_dump($q, $qq);
$k = 1; $kk = array_replace([5 => &$k], [5 => 9], [5 => 10]); var_dump($k, $kk);
--EXPECT--
int(7)
array(2) {
  ["a"]=>
  int(8)
  [3]=>
  int(2)
}
array(1) {
  ["a"]=>
  &int(6)
}
int(1)
array(3) {
  ["a"]=>
  int(2)
  [0]=>
  string(1) "z"
  [1]=>
  string(1) "q"
}
int(1)
array(1) {
  [0]=>
  int(1)
}
array(1) {
  ["a"]=>
  array(2) {
    [0]=>
    int(1)
    [1]=>
    int(2)
  }
}
int(1)
array(1) {
  [5]=>
  int(10)
}
