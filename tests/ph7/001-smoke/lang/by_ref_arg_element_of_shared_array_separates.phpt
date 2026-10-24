--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An element of a shared array copy passed by reference is written in that copy only
--FILE--
<?php
function net_set(&$r) { $r = 5; }
function net_push(&$r) { $r[] = 9; }
$net_a = ['x' => 1];
$net_b = $net_a;
net_set($net_b['x']);
echo json_encode($net_a), json_encode($net_b), "\n";
$net_a = ['x' => [1]];
$net_b = $net_a;
net_push($net_b['x']);
echo json_encode($net_a), json_encode($net_b), "\n";
$net_a = ['x' => [3, 1, 2]];
$net_b = $net_a;
sort($net_b['x']);
echo json_encode($net_a), json_encode($net_b), "\n";
$net_b = $net_a;
array_push($net_b['x'], 9);
array_splice($net_b['x'], 0, 1);
echo json_encode($net_a), json_encode($net_b), "\n";
$net_b = $net_a;
next($net_b['x']);
echo current($net_a['x']), current($net_b['x']), "\n";
$net_a = [[3, 1]];
$net_b = $net_a;
$net_f = 'sort';
$net_f($net_b[0]);
echo json_encode($net_a), json_encode($net_b), "\n";
$net_a = ['x' => ['y' => [1, 2]]];
$net_b = $net_a;
net_push($net_b['x']['y']);
echo json_encode($net_a), json_encode($net_b), "\n";
$net_i = [1];
$net_a = ['x' => $net_i];
net_push($net_a['x']);
echo json_encode($net_i), json_encode($net_a), "\n";
--EXPECT--
{"x":1}{"x":5}
{"x":[1]}{"x":[1,9]}
{"x":[3,1,2]}{"x":[1,2,3]}
{"x":[3,1,2]}{"x":[1,2,9]}
31
[[3,1]][[1,3]]
{"x":{"y":[1,2]}}{"x":{"y":[1,2,9]}}
[1]{"x":[1,9]}
