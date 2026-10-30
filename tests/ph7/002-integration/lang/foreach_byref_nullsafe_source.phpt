--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference foreach over a nullsafe chain walks a value
--FILE--
<?php
set_error_handler(function ($n, $s) { echo "W: $s\n"; return true; });
foreach ($x?->y as &$v) {}
foreach ($x?->y?->z as &$v) {}
$o = new stdClass;
$o->a = [1, 2];
foreach ($o?->a as $k => &$v) { $v *= 2; }
var_dump($o->a);
$o->b = new stdClass;
$o->b->a = [1];
foreach ($o?->b->a as &$v) { $v = 9; }
var_dump($o->b->a);
foreach ($o->a as &$v) { $v *= 10; }
var_dump($o->a);
--EXPECT--
W: Undefined variable $x
W: foreach() argument must be of type array|object, null given
W: Undefined variable $x
W: foreach() argument must be of type array|object, null given
array(2) {
  [0]=>
  int(1)
  [1]=>
  int(2)
}
array(1) {
  [0]=>
  int(1)
}
array(2) {
  [0]=>
  int(10)
  [1]=>
  &int(20)
}
