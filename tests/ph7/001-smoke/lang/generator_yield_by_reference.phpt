--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A generator declared function & yields its variables by reference to a by-reference foreach
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "[$no] $msg\n"; return true; });
function &rgt_walk(array &$a) { foreach ($a as $k => &$x) yield $k => $x; }
$rgt_a = [1, 2];
foreach (rgt_walk($rgt_a) as $rgt_k => &$rgt_v) $rgt_v *= 10;
unset($rgt_v);
echo json_encode($rgt_a), "\n";
function &rgt_locals() { $x = 1; yield $x; echo "x=$x\n"; $y = 5; yield $y; echo "y=$y\n"; }
foreach (rgt_locals() as &$rgt_v) $rgt_v += 100;
unset($rgt_v);
function rgt_four() { return 4; }
function &rgt_temps() { yield 1; yield; yield 'k' => strtoupper('a'); yield rgt_four(); }
foreach (rgt_temps() as &$rgt_v) var_dump($rgt_v);
unset($rgt_v);
foreach (rgt_locals() as $rgt_v) $rgt_v = 9;
function &rgt_dims() { $arr = ['a' => 1]; yield $arr['a']; echo json_encode($arr), "\n"; $o = new stdClass; $o->p = 1; yield $o->p; echo json_encode($o), "\n"; }
foreach (rgt_dims() as &$rgt_v) $rgt_v = 'w';
unset($rgt_v);
function &rgt_static() { static $s = 0; yield $s; echo "s=$s\n"; }
foreach (rgt_static() as &$rgt_v) $rgt_v = 3;
unset($rgt_v);
class RgtC { public $d = [1, 2]; function &it() { foreach ($this->d as &$x) yield $x; } }
$rgt_c = new RgtC;
foreach ($rgt_c->it() as &$rgt_v) $rgt_v .= '!';
unset($rgt_v);
echo json_encode($rgt_c->d), "\n";
$rgt_arr = ['a' => 1];
$rgt_cl = function &() use (&$rgt_arr) { yield 'k' => $rgt_arr['a']; };
foreach ($rgt_cl() as $rgt_k => &$rgt_v) $rgt_v = "$rgt_k-set";
unset($rgt_v);
echo json_encode($rgt_arr), "\n";
function &rgt_undef() { yield $undefined; echo "u=", var_export($undefined, true), "\n"; }
foreach (rgt_undef() as &$rgt_v) $rgt_v = 'made';
unset($rgt_v);
restore_error_handler();
--EXPECT--
[10,20]
x=101
y=105
[8] Only variable references should be yielded by reference
int(1)
NULL
[8] Only variable references should be yielded by reference
string(1) "A"
[8] Only variable references should be yielded by reference
int(4)
x=1
y=5
{"a":"w"}
{"p":"w"}
s=3
["1!","2!"]
{"a":"k-set"}
u='made'
