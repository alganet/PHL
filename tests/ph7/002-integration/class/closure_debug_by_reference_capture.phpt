--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure's debug "static" array shows a by-reference capture as a reference while it is shared
--FILE--
<?php
$h = [1];
$n = 5;
$i = function () use (&$h, $n) { return $h; };
var_dump($i);

// `use (&$undefined)` creates the variable, so the capture is shared.
$j = function () use (&$undefined) {};
var_dump($j);

// Once the captured variable is gone, the capture is the only holder.
function mk() { $v = 1; return function () use (&$v) { return $v++; }; }
$k = mk();
$k();
var_dump($k);
?>
--EXPECTF--
object(Closure)#1 (4) {
  ["name"]=>
  string(%d) "{closure:%s:4}"
  ["file"]=>
  string(%d) "%s"
  ["line"]=>
  int(4)
  ["static"]=>
  array(2) {
    ["h"]=>
    &array(1) {
      [0]=>
      int(1)
    }
    ["n"]=>
    int(5)
  }
}
object(Closure)#2 (4) {
  ["name"]=>
  string(%d) "{closure:%s:8}"
  ["file"]=>
  string(%d) "%s"
  ["line"]=>
  int(8)
  ["static"]=>
  array(1) {
    ["undefined"]=>
    &NULL
  }
}
object(Closure)#3 (4) {
  ["name"]=>
  string(17) "{closure:mk():12}"
  ["file"]=>
  string(%d) "%s"
  ["line"]=>
  int(12)
  ["static"]=>
  array(1) {
    ["v"]=>
    int(2)
  }
}
