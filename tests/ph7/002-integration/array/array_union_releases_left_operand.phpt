--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The array + operator lets go of its left operand once it is copied into the result, so a union does not grow memory and the left array's objects go with its last holder
--FILE--
<?php
function flat($fn) {
    for ($i = 0; $i < 300; $i++) { $fn(); }
    $m = memory_get_usage();
    for ($i = 0; $i < 3000; $i++) { $fn(); }
    return memory_get_usage() - $m > 32768 ? 'grows' : 'flat';
}
echo 'literal + literal: ', flat(fn() => ['a' => 1] + ['b' => 2]), "\n";
echo 'variable + variable: ', flat(function () { $a = [1, 2]; $b = [3, 4, 5]; return $a + $b; }), "\n";
echo 'call result + literal: ', flat(fn() => array_values([1]) + [2, 3]), "\n";
/* the left array goes with its last holder, its objects with it */
class D { function __destruct() { echo "freed\n"; } }
function f() {
    $a = ['o' => new D];
    $c = $a + [1];
    unset($c);
    echo "result unset\n";
    unset($a);
    echo "left unset\n";
}
f();
$x = [1, 2];
$y = $x + [5 => 3];
$x[] = 9;
var_dump($x, $y);
--EXPECT--
literal + literal: flat
variable + variable: flat
call result + literal: flat
result unset
freed
left unset
array(3) {
  [0]=>
  int(1)
  [1]=>
  int(2)
  [2]=>
  int(9)
}
array(3) {
  [0]=>
  int(1)
  [1]=>
  int(2)
  [5]=>
  int(3)
}
