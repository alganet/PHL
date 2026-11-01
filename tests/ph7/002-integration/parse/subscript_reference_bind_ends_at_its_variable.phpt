--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reference bind to an array element ends where its source variable does
--FILE--
<?php
$x = 1;
$w = 10;
$sum = ($list[0] = &$x) + ($z = &$w);
$same = $list[1] = &$x + $y = &$w;
$x = 5;
$w = 20;
var_dump($sum, $same, $list, $z, $y);
$cmp = $map['k'] = &$x == $q = &$w;
var_dump($cmp, $map, $q);
--EXPECT--
int(11)
int(11)
array(2) {
  [0]=>
  &int(5)
  [1]=>
  &int(5)
}
int(20)
int(20)
bool(false)
array(1) {
  ["k"]=>
  &int(5)
}
int(20)
