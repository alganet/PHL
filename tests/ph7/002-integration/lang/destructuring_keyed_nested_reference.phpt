--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A keyed destructuring whose nested level binds by reference binds into the source
--DESCRIPTION--
`["x" => [&$f]] = $s` is php's `$f =& $s["x"][0]`: the nested element is
fetched for writing, so a missing one is created and the bind reaches the
source itself, as the positional spelling already did.
--FILE--
<?php
["x" => [&$f]] = $s;
$f = 1;
var_dump($s);

function g() { ["x" => [&$f]] = $s; $f = 2; var_dump($s); }
g();

$t = ["x" => [1, 2], "y" => 3];
["x" => [, &$b], "y" => $c] = $t;
$b = 9;
var_dump($t, $c);

$u = ["x" => ["y" => [5]]];
["x" => ["y" => [&$d]]] = $u;
$d++;
var_dump($u);

$v = ["x" => [1]];
list("x" => list(&$e)) = $v;
$e = 7;
var_dump($v);

$w = "str";
try {
    ["x" => [&$h]] = $w;
} catch (Error $ex) {
    echo get_class($ex), ": ", $ex->getMessage(), "\n";
}
--EXPECT--
array(1) {
  ["x"]=>
  array(1) {
    [0]=>
    &int(1)
  }
}
array(1) {
  ["x"]=>
  array(1) {
    [0]=>
    &int(2)
  }
}
array(2) {
  ["x"]=>
  array(2) {
    [0]=>
    int(1)
    [1]=>
    &int(9)
  }
  ["y"]=>
  int(3)
}
int(3)
array(1) {
  ["x"]=>
  array(1) {
    ["y"]=>
    array(1) {
      [0]=>
      &int(6)
    }
  }
}
array(1) {
  ["x"]=>
  array(1) {
    [0]=>
    &int(7)
  }
}
TypeError: Cannot access offset of type string on string
