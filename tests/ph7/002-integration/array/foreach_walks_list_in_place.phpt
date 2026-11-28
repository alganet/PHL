--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A foreach over a list walks it in place, and goes on from where it was when the body needs its elements
--FILE--
<?php
/* A foreach over a list reads it in place: walking it costs nothing per element. */
$a = [];
for ($i = 0; $i < 100000; $i++) { $a[] = $i; }
$m0 = memory_get_usage();
$s = 0;
foreach ($a as $k => $v) { $s += $v - $k; }
echo $s, " ", memory_get_usage() - $m0 < 100000 ? "in place" : "grew", "\n";
unset($a);

/* Doors in the body that need the array's elements one by one, mid-walk: the walk
 * goes on from where it was. */
$a = [10, 20, 30, 40];
foreach ($a as $k => $v) { if ($k == 1) { end($a); } echo "$k=$v "; }
echo key($a), "\n";
$a = [10, 20, 30, 40];
foreach ($a as $k => $v) { if ($k == 1) { $r = &$a[0]; $r = 'R'; } echo "$k=$v "; }
echo $a[0], "\n";
$a = range(1, 5);
foreach ($a as $k => $v) { if ($k == 0) { rsort($a); } echo $v; }
echo " ", implode($a), "\n";
$a = [1, 2, 3];
foreach ($a as $k => $v) { if ($k == 1) { foreach ($a as &$w) { $w = 0; } unset($w); } echo $v; }
echo " ", implode($a), "\n";

/* Writes in the body go to the variable, not to the walk. */
$a = [10, 20, 30];
foreach ($a as $k => $v) { if ($k == 0) { $a[] = 40; unset($a[1]); } echo "$k=$v "; }
echo count($a), "\n";
class C {
    public $items = [1, 2, 3];
    function run() { foreach ($this->items as $i) { $this->items[] = $i; } return count($this->items); }
}
echo (new C)->run(), "\n";

/* Two walks of one list, and walks suspended in generators. */
$a = [1, 2, 3];
foreach ($a as $x) { foreach ($a as $y) { echo "$x$y "; } }
echo "\n";
function g($l) { foreach ($l as $k => $v) { yield $k => $v * 2; } }
$g1 = g([5, 6]);
$g2 = g([7, 8]);
echo $g1->current(), " ", $g2->current(), " ";
$g1->next();
$g2->next();
echo $g1->current(), " ", $g2->current(), " ", $g1->key(), "\n";
foreach ([[1, 2], [3, 4]] as [$p, $q]) { echo "$p$q "; }
echo "\n";
?>
--EXPECT--
0 in place
0=10 1=20 2=30 3=40 3
0=10 1=20 2=30 3=40 R
12345 54321
123 000
0=10 1=20 2=30 3
6
11 12 13 21 22 23 31 32 33 
10 14 12 16 1
12 34 
