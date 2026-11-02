--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
array_multisort called back by value works on a copy of the caller's array
--FILE--
<?php
// array_multisort and extract take their array by reference only when the
// caller has one to give; through a by-value callback they work on a copy
$a = [3, 2, 1];
var_dump(call_user_func('array_multisort', $a));
echo implode(',', $a), "\n";

$a = [3, 1, 2];
$b = ['c', 'a', 'b'];
call_user_func('array_multisort', $a, $b);
echo implode(',', $a), ' ', implode(',', $b), "\n";

$rows = [[2, 1], [4, 3]];
var_dump(array_map('array_multisort', $rows));
echo json_encode($rows), "\n";

$rows = [[2, 1]];
array_walk($rows, 'array_multisort');
echo json_encode($rows), "\n";

// a reference element still reaches the callee as that reference
$c = [9, 8];
$args = [&$c];
call_user_func_array('array_multisort', $args);
echo implode(',', $c), "\n";

// and a direct call still sorts in place
$d = [5, 4];
array_multisort($d);
echo implode(',', $d), "\n";
--EXPECT--
bool(true)
3,2,1
3,1,2 c,a,b
array(2) {
  [0]=>
  bool(true)
  [1]=>
  bool(true)
}
[[2,1],[4,3]]
[[1,2]]
8,9
4,5
