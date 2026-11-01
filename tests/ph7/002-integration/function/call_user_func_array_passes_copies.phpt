--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
call_user_func_array() hands a by-reference parameter a copy of a plain element
--FILE--
<?php
function f(&$x) { $x = 9; }
$args = [1]; @call_user_func_array("f", $args); var_dump($args);
$args = [[3,1,2]]; @call_user_func_array("sort", $args); var_dump($args[0][0]);
$args = [[3,1,2]]; call_user_func_array("array_multisort", $args); var_dump($args[0][0]);
$v = [3,1,2]; $args = [&$v]; call_user_func_array("array_multisort", $args); var_dump($v[0]);
--EXPECT--
array(1) {
  [0]=>
  int(1)
}
int(3)
int(3)
int(1)
