--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
max(), min(), array_pop(), array_values(), array_reverse(), array_filter(), array_map() and the cycle collector walk a list in place
--FILE--
<?php
/* max(), min(), array_pop() and array_filter() read a list in place. */
$a = [];
for ($i = 0; $i < 100000; $i++) { $a[] = $i; }
$m0 = memory_get_usage();
$hi = max($a);
$lo = min($a);
$last = array_pop($a);
$none = array_filter($a, fn($x) => false);
echo $hi, " ", $lo, " ", $last, " ", count($none), " ", count($a), " ",
    memory_get_usage() - $m0 < 100000 ? "in place" : "grew", "\n";
unset($a);

/* array_pop() gives the top index back, rewinds, and lets the element go before its
 * destructor runs. */
$s = [1, 2, 3];
next($s);
var_dump(array_pop($s), current($s));
$s[] = 'x';
echo json_encode($s), "\n";
class D { function __construct(public $n) {} function __destruct() { global $st; echo "d{$this->n} sees ", count($st), "\n"; } }
$st = [new D(1), new D(2)];
array_pop($st);
echo "popped\n";

/* Copies keep a reference a reference. */
$v = 'v';
$r = [1, &$v, 3];
array_pop($r);
$w = array_values($r);
$w[1] = 'values';
$x = array_reverse($r);
$x[0] = 'reverse';
$y = array_filter($r);
$y[1] = 'filter';
$z = array_map(null, $r);
$z[1] = 'map';
var_dump($v);

/* The answers. */
var_dump(max(['10', 9.5, '9']), min([[1], [0, 5]]));
echo json_encode(array_reverse([1, 2, 3])), json_encode(array_reverse([1, 2, 3], true)), "\n";
echo json_encode(array_filter([5, 6, 7], fn($k) => $k > 0, ARRAY_FILTER_USE_KEY)),
    json_encode(array_filter([5, 6, 7], fn($v, $k) => $v + $k > 6, ARRAY_FILTER_USE_BOTH)), "\n";
echo json_encode(array_map(fn($a, $b) => $a . $b, [1, 2], ['a', 'b'])), "\n";

/* A callback that needs the walked list's nodes: the walk goes on where it was. */
$arr = [1, 2, 3, 4];
echo json_encode(array_filter($arr, function ($x) use (&$arr) { if ($x == 2) { end($arr); } return $x != 3; })), "\n";

/* Cycles through lists are collected. */
for ($i = 0; $i < 20000; $i++) { $o = new stdClass; $o->self = [$o, 1]; }
echo gc_collect_cycles() > 0 ? "collected" : "none", "\n";
?>
--EXPECT--
99999 0 99999 0 99999 in place
int(3)
int(1)
[1,2,"x"]
d2 sees 1
popped
string(3) "map"
string(2) "10"
array(1) {
  [0]=>
  int(1)
}
[3,2,1]{"2":3,"1":2,"0":1}
{"1":6,"2":7}{"1":6,"2":7}
["1a","2b"]
{"0":1,"1":2,"3":4}
collected
d1 sees 1
