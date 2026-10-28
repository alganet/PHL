--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A keyed by-reference element makes a destructuring read its source for write
--FILE--
<?php
/* a keyed by-reference element reads its source for write: silent on an
 * undefined one, which it creates */
[ "k" => &$d ] = $x;
var_dump($x);
list( 1 => &$f ) = $z;
var_dump($z);
/* ...and binds into it */
$a = ["k" => 5];
[ "k" => &$r ] = $a;
$r = 9;
var_dump($a);
/* foreach fetches the row, so the bind reaches it */
$e = [[1, 2], [3, 4]];
foreach ($e as [ 0 => &$v ]) { $v *= 10; }
unset($v);
echo json_encode($e), "\n";
--EXPECT--
array(1) {
  ["k"]=>
  &NULL
}
array(1) {
  [1]=>
  &NULL
}
array(1) {
  ["k"]=>
  &int(9)
}
[[10,2],[30,4]]
