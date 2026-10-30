--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
get_defined_vars() keeps a reference variable a reference in the array it answers
--FILE--
<?php
function f1() { $x = 1; $y = &$x; $v = get_defined_vars(); $v["x"] = 5; echo $x, "\n"; var_dump($v); }
f1();
function f2() { static $s = 1; echo $s, "\n"; $v = get_defined_vars(); $v["s"] = 7; }
f2(); f2();
$g = 1;
function f3() { global $g; $v = get_defined_vars(); var_dump($v); $v["g"] = 7; }
f3();
echo $g, "\n";
function f4() { $a = 1; $b = [1]; $v = get_defined_vars(); $v["a"] = 2; $v["b"][] = 2; var_dump($a, $b); }
f4();
function f5(&$p) { var_dump(get_defined_vars()); }
$q = 1;
f5($q);
function f6() { $x = 1; $c = function () use (&$x) { $v = get_defined_vars(); $v["x"] = 3; }; $c(); echo $x, "\n"; }
f6();
$t1 = 1; $t2 = &$t1;
$v = get_defined_vars(); $v["t1"] = 5; echo $t1, "\n";
$t3 = 1;
$v = get_defined_vars(); $v["t3"] = 5; echo $t3, "\n";
$t4 = 1; $arr = [&$t4];
$v = get_defined_vars(); $v["t4"] = 6; echo $t4, "\n";
?>
--EXPECT--
5
array(2) {
  ["x"]=>
  &int(5)
  ["y"]=>
  &int(5)
}
1
7
array(1) {
  ["g"]=>
  &int(1)
}
7
int(1)
array(1) {
  [0]=>
  int(1)
}
array(1) {
  ["p"]=>
  &int(1)
}
3
5
1
6
