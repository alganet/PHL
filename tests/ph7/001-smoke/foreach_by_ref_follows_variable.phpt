--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
foreach by reference walks the variable: an array assigned to it mid-loop is walked on from its internal pointer, a copy a write separates from where it was
--FILE--
<?php
function fvsrc_errors($n, $m) { echo "[$m] "; return true; }
function fvsrc_run() {
    $a = [1, 2, 3]; $d = 0; foreach ($a as $k => &$v) { if ($k == 1 && !$d++) { $a = [7, 8, 9]; } $v *= 2; } unset($v); echo json_encode($a), "\n";
    $a = [1, 2, 3]; $d = 0; foreach ($a as $k => &$v) { echo "$k "; if ($k == 1 && !$d++) { $a = ['x' => 7, 'y' => 8]; } } unset($v); echo json_encode($a), "\n";
    $a = [1, 2, 3]; $d = 0; foreach ($a as $k => &$v) { if ($k == 0 && !$d++) { $b = [5, 6]; next($b); $a = $b; } echo "$k=$v "; } unset($v); echo json_encode($b), "\n";
    $a = [1, 2]; foreach ($a as $k => &$v) { echo "$k "; if ($k == 1) { $a = [9, 9, 9]; end($a); } } unset($v); echo json_encode($a), "\n";
    $a = [1, 2, 3]; foreach ($a as $k => &$v) { echo "$k "; if ($k == 1) { $a = 5; } } unset($v); echo json_encode($a), "\n";
    $a = [1, 2, 3]; foreach ($a as $k => &$v) { echo "$k "; if ($k == 0) { unset($a); } } unset($v); echo isset($a) ? 'set' : 'unset', "\n";
    $a = [1, 2]; $x = [8, 9]; foreach ($a as $k => &$v) { echo "$k=$v "; if ($k == 0) { $a = &$x; } } unset($v); echo json_encode([$a, $x]), "\n";
    $a = [1, 2]; $f = function () use (&$a) { $a = ['p' => 1, 'q' => 2]; }; $d = 0;
    foreach ($a as $k => &$v) { echo "$k "; if (!$d++) $f(); $v = 0; } unset($v); echo json_encode($a), "\n";
    static $s = [1, 2]; $d = 0; foreach ($s as $k => &$v) { echo "$k "; if (!$d++) $s = [5, 6, 7]; } unset($v); echo json_encode($s), "\n";
    $a = [1, 2]; $d = 0; foreach ($a as $k => &$v) { foreach ($a as $k2 => &$w) { echo "$k$k2 "; if (!$d++) $a = [3, 4, 5]; } } unset($v, $w); echo json_encode($a), "\n";
    $a = [1, 2]; foreach ($a as $k => &$v) { echo "k$k "; if ($v == 1) { $b = $a; $a[] = 3; } $v *= 100; } unset($v); echo implode(",", $a), " | ", implode(",", $b), "\n";
    $a = [1, 2]; foreach ($a as $k => &$v) { echo "k$k "; if ($k == 0) { $b = $a; $a[5] = 3; } } unset($v); echo json_encode([$a, $b]), "\n";
    $a = [1, 2, 3]; foreach ($a as $k => &$v) { echo "k$k "; if ($k == 0) { $b = $a; unset($a[1]); } } unset($v); echo json_encode([$a, $b]), "\n";
    $gen = (function () { $a = [1, 2]; $d = 0; foreach ($a as $k => &$v) { yield $k; if (!$d++) $a = [7, 8, 9]; } })();
    foreach ($gen as $x) echo $x; echo "\n";
}
set_error_handler('fvsrc_errors');
fvsrc_run();
restore_error_handler();
--EXPECT--
[14,16,18]
0 1 x y {"x":7,"y":8}
0=1 1=6 [5,6]
0 1 2 [9,9,9]
0 1 [foreach() argument must be of type array|object, int given] 5
0 1 2 unset
0=1 1=2 [[8,9],[8,9]]
0 p q {"p":0,"q":0}
0 0 1 2 [5,6,7]
00 00 01 02 00 01 02 10 11 12 20 21 22 [3,4,5]
k0 k1 k2 100,200,300 | 100,2
k0 k1 k5 [{"0":1,"1":2,"5":3},[1,2]]
k0 k2 [{"0":1,"2":3},[1,2,3]]
0012
