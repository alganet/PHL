--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
array_walk() follows the walked variable when its callback assigns it another array, an object or a scalar, or a write separates it
--FILE--
<?php
class AwfProps { public $p = 1; public $q = 2; }
function awf_run() {
    $a = [1, 2, 3]; $d = 0; array_walk($a, function (&$v, $k) use (&$a, &$d) { echo "$k "; if ($k == 1 && !$d++) { $a = ['x' => 7, 'y' => 8]; } $v = -$v; }); echo json_encode($a), "\n";
    $a = [1, 2, 3];
    try { array_walk($a, function (&$v, $k) use (&$a) { echo "$k "; if ($k == 1) { $a = 5; } }); } catch (TypeError $e) { echo get_class($e), ': ', $e->getMessage(), ' '; }
    echo json_encode($a), "\n";
    $a = [1, 2, 3]; $d = 0; array_walk($a, function (&$v, $k) use (&$a, &$d) { echo "$k "; if (!$d++) { $b = [5, 6]; next($b); $a = $b; } }); echo json_encode($a), "\n";
    $a = [1, 2, 3]; $d = 0; array_walk($a, function (&$v, $k) use (&$a, &$d) { echo "$k "; if (!$d++) { $a = new AwfProps; } $v = 0; }); echo json_encode($a), "\n";
    $a = [1, [2, 3]]; $d = 0; array_walk_recursive($a, function (&$v, $k) use (&$a, &$d) { echo "$k "; if (!$d++) { $a = [4, [5]]; } }); echo json_encode($a), "\n";
    $a = [1, 2]; $b = $a; array_walk($a, function (&$v, $k) use (&$a) { $v = 9; }); echo json_encode([$a, $b]), "\n";
    $a = [1, 2, 3]; array_walk($a, function (&$v, $k) use (&$a, &$b) { echo "k$k "; if ($k == 0) { $b = $a; unset($a[1]); } }); echo json_encode([$a, $b]), "\n";
    $a = [1, 2]; array_walk($a, function (&$v, $k) use (&$a, &$b) { echo "k$k "; if ($k == 0) { $b = $a; $a[] = 3; } }); echo json_encode([$a, $b]), "\n";
}
awf_run();
--EXPECT--
0 1 x y {"x":-7,"y":-8}
0 1 TypeError: Iterated value is no longer an array or object 5
0 1 [5,6]
0 p q {"p":0,"q":0}
0 0 0 [4,[5]]
[[9,9],[1,2]]
k0 k2 [{"0":1,"2":3},[1,2,3]]
k0 k1 k2 [[1,2,3],[1,2]]
