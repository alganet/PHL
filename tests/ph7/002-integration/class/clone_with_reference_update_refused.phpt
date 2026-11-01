--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
clone() refuses an update list element that is a live reference
--FILE--
<?php
class Box { public $v = 1; public $w = 2; }
$b = new Box;
$val = 'by-ref';
$updates = ['w' => 3, 'v' => &$val];
try { var_dump(clone($b, $updates)); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
unset($val);   // the element is a plain value again
var_dump(clone($b, $updates));

--EXPECT--
Error: Cannot assign by reference when cloning with updated properties
object(Box)#2 (2) {
  ["v"]=>
  string(6) "by-ref"
  ["w"]=>
  int(3)
}
