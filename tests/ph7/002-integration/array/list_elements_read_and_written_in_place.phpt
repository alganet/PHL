--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
isset, ??=, compound assignment, list() and in_array() work on a list's elements in place
--FILE--
<?php
/* isset(), empty(), ??=, a compound assignment, list() and in_array() read and
 * write a list's elements in place: none of them grows it. */
$a = [];
for ($i = 0; $i < 100000; $i++) { $a[] = $i; }
$m0 = memory_get_usage();
$n = 0;
for ($i = 0; $i < 100000; $i++) {
    if (isset($a[$i]) && !empty($a[$i])) { $n++; }
    $a[$i] ??= 0;
    $a[$i] += 0;
}
[$first, $second] = $a;
$found = in_array(99999, $a, true);
echo $n, " ", $first, $second, " ", var_export($found, true), " ",
    memory_get_usage() - $m0 < 1000000 ? "in place" : "grew", "\n";
unset($a);

/* A reference taken through a subscript is a reference: a copy shares it while it
 * lasts, and it outlives the array. */
$a = [1, 2, 3];
$x = &$a[1];
$x = 'X';
$b = $a;
$b[1] = 'B';
var_dump($a[1]);
unset($x);
$c = $a;
$c[1] = 'C';
var_dump($a[1]);
$a = [1, 2, 3];
$y = &$a[0];
$a = null;
var_dump($y);
function byref(&$e) { $e = 'set'; }
$h = [1, 2];
byref($h[1]);
byref($h[3]);
var_dump($h);

/* A hold taken on an element outlives the array: a closure's capture, a static,
 * a property's reference, a by-reference return of a local array's element. */
$a = [1, 2];
$x = &$a[0];
$f = function () use (&$x) { return $x; };
$a = null;
unset($x);
var_dump($f());
function &loc() { $x = [1, 2]; return $x[0]; }
$l = &loc();
$l += 10;
$l2 = &loc();
var_dump($l, $l2);
function st() { static $s; $a = ['v']; $s = &$a[0]; return $s; }
var_dump(st(), st());
class P { public $r; }
$p = new P;
$b = [7, 8];
$p->r = &$b[1];
$b = [];
var_dump($p->r);

/* Writes through nested subscripts, and ??= on present, null and missing keys. */
$m = [[1], [2]];
$m[1][] = 3;
$m[0][0] .= 'z';
$m[2][] = 'new';
echo json_encode($m), "\n";
$i = [0, null, '', 3];
var_dump(isset($i[0]), isset($i[1]), empty($i[2]), empty($i[3]), isset($i[9]));
$i[1] ??= 'filled';
$i[3] ??= 'kept';
$i[4] ??= 'appended';
echo json_encode($i), "\n";

/* An element that is a typed property's reference keeps the property's type. */
class T { public int $n = 0; }
$o = new T;
$arr = [0, 1];
$arr[0] = &$o->n;
try { $arr[0] = 'str'; } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
$arr[0] = '42';
var_dump($o->n);

/* in_array() compares as php compares; a merge carries a reference through. */
var_dump(in_array([1, 2], [[1, 2], [3]]), in_array('1e1', [10]), in_array('1e1', [10], true), in_array(null, ['']));
$v = 5;
$refs = [1, &$v];
$mm = array_merge($refs, [3]);
$mm[1] = 'M';
var_dump($v, [...[1, 2], ...[3]]);
?>
--EXPECT--
99999 01 true in place
string(1) "B"
string(1) "C"
int(1)
array(3) {
  [0]=>
  int(1)
  [1]=>
  string(3) "set"
  [3]=>
  string(3) "set"
}
int(1)
int(11)
int(1)
string(1) "v"
string(1) "v"
int(8)
[["1z"],[2,3],["new"]]
bool(true)
bool(false)
bool(true)
bool(false)
bool(false)
[0,"filled","",3,"appended"]
Cannot assign string to reference held by property T::$n of type int
int(42)
bool(true)
bool(true)
bool(false)
bool(true)
string(1) "M"
array(3) {
  [0]=>
  int(1)
  [1]=>
  int(2)
  [2]=>
  int(3)
}
