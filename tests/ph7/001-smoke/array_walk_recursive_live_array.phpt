--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
array_walk_recursive() walks live arrays, separates a shared nested one, and refuses a recursive one
--FILE--
<?php
class AwrLiveObj { public $p = [1, [2]]; public $q = 3; }
function awrlive_run() {
    $a = [1, 2, 3]; array_walk_recursive($a, function (&$v, $k) use (&$a) { if ($k == 0) { $a[] = 9; unset($a[2]); } $v *= 10; }); echo json_encode($a), "\n";
    $a = [1, [2, 3], 4]; array_walk_recursive($a, function (&$v, $k) use (&$a) { if ($v == 2) { $a[1][] = 5; } $v *= 10; }); echo json_encode($a), "\n";
    $a = [[1, 2], [3]]; array_walk_recursive($a, function (&$v, $k) use (&$a) { if ($v == 1) unset($a[0][1]); $v++; }); echo json_encode($a), "\n";
    $c = [1, [2, [3]]]; array_walk_recursive($c, function (&$v, $k) use (&$c) { if ($v == 2) unset($c[1]); }); echo json_encode($c), "\n";
    $a = [1, [2]]; $b = $a; array_walk_recursive($a, function (&$v) { $v = 7; }); echo json_encode([$a, $b]), "\n";
    $o = new AwrLiveObj; $arr = $o->p; array_walk_recursive($o, function (&$v) { $v = 0; }); echo json_encode([$o, $arr]), "\n";
    $a = [[1, 2]]; $r = &$a[0]; array_walk_recursive($a, function (&$v) { $v = 5; }); echo json_encode([$a, $r]), "\n";
    $a = 1; for ($i = 0; $i < 40; $i++) $a = [$a]; $n = 0; array_walk_recursive($a, function (&$v) use (&$n) { $n++; $v = 5; }); echo $n, "\n";
    $b = [1]; $b[1] = &$b;
    try { array_walk_recursive($b, function ($v) { echo "v$v "; }); } catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
    $b = null;
}
awrlive_run();
--EXPECT--
{"0":10,"1":20,"3":90}
[10,[20,30,50],40]
[[2],[4]]
[1]
[[7,[7]],[1,[2]]]
[{"p":[0,[0]],"q":0},[1,[2]]]
[[[5,5]],[5,5]]
1
v1 v1 Error: Recursion detected
