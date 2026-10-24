--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Positional destructuring fetches and assigns each entry in turn, nested lists where they are written
--FILE--
<?php
function lot_k($v) { echo "k($v) "; return $v; }
[[$lot_a, $lot_b], $lot_a] = [[1, 2], 3];
var_dump($lot_a);
$lot_arr = [];
[[$lot_arr[], $lot_arr[]], $lot_arr[]] = [[1, 2], 3];
echo json_encode($lot_arr), "\n";
$lot_x = 0;
$lot_y = [];
[$lot_x, $lot_y[$lot_x]] = [1, 2];
echo json_encode([$lot_x, $lot_y]), "\n";
$lot_c = [];
[$lot_c[lot_k(1)], $lot_c[lot_k(2)]] = [lot_k('x'), lot_k('y')];
echo json_encode($lot_c), "\n";
$lot_o = new stdClass;
$lot_o->n = 'first';
$lot_e = [];
[$lot_o->n, $lot_e[$lot_o->n]] = ['second', 'v'];
echo json_encode($lot_e), "\n";
$lot_s = 'abc';
[$lot_s[0]] = ['Z'];
echo $lot_s, "\n";
foreach ([[[1, 2], 3]] as [[$lot_p, $lot_q], $lot_p]) {}
var_dump($lot_p);
--EXPECT--
int(3)
[1,2,3]
[1,{"1":2}]
k(x) k(y) k(1) k(2) {"1":"x","2":"y"}
{"second":"v"}
Zbc
int(3)
