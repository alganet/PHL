--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A list is stored without a node per element, and behaves the same through every door
--FILE--
<?php
/* An array whose keys are exactly 0..n-1 keeps only its values: far under the
 * hundred bytes an element a node per element costs. */
$a = [];
$m0 = memory_get_usage();
for ($i = 0; $i < 100000; $i++) { $a[] = $i; }
$per = (memory_get_usage() - $m0) / 100000;
echo $per < 100 ? "compact\n" : "costs $per bytes an element\n";
$s = 0;
for ($i = 0; $i < 100000; $i++) { $s += $a[$i]; }
echo $s, "\n";
unset($a);

/* An element a by-reference parameter reached through a dynamic call is a
 * reference: a copy of its array shares it, and it outlives both. */
function keep(&$x) { $GLOBALS['r'] = &$x; }
$fn = 'keep';
$b = [1, 2, 3];
$fn($b[1]);
$r = 'R';
$c = $b;
$c[1] = 'C';
var_dump($b[1], $c[1]);
unset($b, $c);
var_dump($r);

/* Released elements are destroyed in order, and a destructor that looks at the
 * variable being overwritten sees it replaced. */
class D { function __construct(public $n) {} function __destruct() { echo "d{$this->n} "; } }
$d = [new D(1), new D(2), new D(3)];
unset($d);
echo "\n";
class E { function __destruct() { global $g; echo "E sees ", is_array($g) ? count($g) : gettype($g), "\n"; } }
$g = [new E, 1, 2];
$g = 'gone';

/* The internal pointer travels with a copy. */
$h = [1, 2, 3];
next($h);
$i = $h;
$i[] = 4;
var_dump(current($h), current($i));
$j = [1, 2, 3];
$k = $j;
next($k);
$k[] = 9;
var_dump(current($j), current($k), key($k));

/* Keys that are not the next position. */
$t = [1, 2];
$t[-1] = 'neg';
$t[] = 'next';
$u = [1, 2];
$u[3] = 'gap';
$u[] = 'after';
$w = [0 => 'a'];
$w["1"] = 'b';
$w[true] = 'T';
$w[] = 'c';
var_dump(array_keys($t), array_keys($u), $w);

/* Removal, then append. */
$o = [1, 2, 3];
array_pop($o);
$o[] = 'p';
$p = [1, 2, 3];
unset($p[2]);
$p[] = 'q';
var_dump($o, $p);

/* Reads that find nothing, and writes through the element. */
$q = [1, 2, 3];
$q[1] = null;
var_dump(isset($q[1]), array_key_exists(1, $q), $q[1] ?? 'default', $q['x'] ?? 'no string key', isset($q[7]));
$q[1] ??= 'set';
$q[0] .= 'x';
$q[2] += 5;
$q[2]++;
var_dump($q);

/* Copies are independent, and a list inside a list separates on write. */
$x = [[1, 2], [3]];
$y = $x;
$y[1][] = 4;
var_dump(count($x[1]), count($y[1]), count($y, COUNT_RECURSIVE));
?>
--EXPECT--
compact
4999950000
string(1) "C"
string(1) "C"
string(1) "C"
d1 d2 d3 
E sees string
int(2)
int(2)
int(1)
int(2)
int(1)
array(4) {
  [0]=>
  int(0)
  [1]=>
  int(1)
  [2]=>
  int(-1)
  [3]=>
  int(2)
}
array(4) {
  [0]=>
  int(0)
  [1]=>
  int(1)
  [2]=>
  int(3)
  [3]=>
  int(4)
}
array(3) {
  [0]=>
  string(1) "a"
  [1]=>
  string(1) "T"
  [2]=>
  string(1) "c"
}
array(3) {
  [0]=>
  int(1)
  [1]=>
  int(2)
  [2]=>
  string(1) "p"
}
array(3) {
  [0]=>
  int(1)
  [1]=>
  int(2)
  [3]=>
  string(1) "q"
}
bool(false)
bool(true)
string(7) "default"
string(13) "no string key"
bool(false)
array(3) {
  [0]=>
  string(2) "1x"
  [1]=>
  string(3) "set"
  [2]=>
  int(9)
}
int(1)
int(2)
int(6)
