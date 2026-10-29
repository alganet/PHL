--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
unset() through a property on a non-object is silent, as php's UNSET fetch is
--FILE--
<?php
$a = null;
unset($a->b["x"]);
echo "null\n";
$a = 1;
unset($a->b["x"]);
echo "int\n";
$a = ["k" => null];
unset($a["k"]->b["x"]);
echo "element\n";
$o = new stdClass;
unset($o->b["x"]);
var_dump($o);
$o->b = ["x" => 1, "y" => 2];
unset($o->b["x"]);
var_dump($o->b);
--EXPECTF--
null
int
element
object(stdClass)#1 (1) {
  ["b"]=>
  NULL
}
array(1) {
  ["y"]=>
  int(2)
}
