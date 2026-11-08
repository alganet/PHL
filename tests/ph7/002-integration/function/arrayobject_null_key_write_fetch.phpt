--TEST--
An ArrayObject write fetch through a null key deprecates it and creates the "" element
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
display_errors=1
log_errors=0
html_errors=0
error_reporting=-1
--FILE--
<?php
$a = new ArrayObject();
$a['x']['y'] = 1;
$a[null]['z'] = 2;
$a['n'][] = 3;
$a['m']['p']['q'] = 4;
var_dump($a->getArrayCopy());
$b = new ArrayObject(['x' => 5]);
$b['x']['y'] = 6;
var_dump($b['x']);
--EXPECTF--

Deprecated: Using null as an array offset is deprecated, use an empty string instead in %s on line 4
array(4) {
  ["x"]=>
  array(1) {
    ["y"]=>
    int(1)
  }
  [""]=>
  array(1) {
    ["z"]=>
    int(2)
  }
  ["n"]=>
  array(1) {
    [0]=>
    int(3)
  }
  ["m"]=>
  array(1) {
    ["p"]=>
    array(1) {
      ["q"]=>
      int(4)
    }
  }
}

Fatal error: Uncaught Error: Cannot use a scalar value as an array in %s:9
Stack trace:
#0 {main}
  thrown in %s on line 9
