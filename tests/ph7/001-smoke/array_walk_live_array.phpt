--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
array_walk() walks the live array: what its callback appends, removes or writes through the variable is seen
--FILE--
<?php
function awlive_run() {
    $a = [1, 2, 3]; array_walk($a, function (&$v, $k) use (&$a) { if ($k == 0) { $a[] = 9; unset($a[2]); } $v *= 10; }); echo json_encode($a), "\n";
    $a = [1, 2, 3, 4]; array_walk($a, function (&$v, $k) use (&$a) { if ($k == 0) unset($a[1]); $v *= 10; }); echo json_encode($a), "\n";
    $a = [1, 2, 3]; array_walk($a, function (&$v, $k) use (&$a) { if ($k < 2) $a[] = $k + 7; $v++; }); echo json_encode($a), "\n";
    $a = [1, 2, 3]; array_walk($a, function (&$v, $k) use (&$a) { unset($a[$k]); }); echo json_encode($a), "\n";
    $a = [1, 2]; $b = $a; array_walk($a, function (&$v) { $v = 7; }); echo json_encode([$a, $b]), "\n";
    $a = [1, 2, 3]; array_walk($a, function ($v, $k) use (&$a) { echo $v; if ($k == 0) { $a[1] = 20; } }); echo json_encode($a), "\n";
    $a = [1, 2, 3];
    try { array_walk($a, function (&$v, $k) use (&$a) { $v = 0; if ($k == 1) throw new Exception('t'); }); } catch (Exception $e) { echo $e->getMessage(); }
    echo json_encode($a), "\n";
}
awlive_run();
--EXPECT--
{"0":10,"1":20,"3":90}
{"0":10,"2":30,"3":40}
[2,3,4,8,9]
[]
[[7,7],[1,2]]
1203[1,20,3]
t[0,0,3]
