--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A freed object's handle is the next one handed out
--DESCRIPTION--
php's object store keeps freed handles on a list, the last one freed on top,
and a new object takes from it before minting one: `var_dump(new A)` twice
prints #1 twice. What it shows depends on the ORDER things are freed: an
object's properties before the object; a closure's captures before the
closure, which itself lives until the call made through it returns (a
generator keeps it); a call's arguments first to last. A WeakMap entry is no
object, and a key whose handle a dead key had is a new entry.
--FILE--
<?php
class K {}
var_dump(new K, new K);
var_dump(spl_object_id(new K), spl_object_id(new K));

echo "-- last freed is taken first\n";
$a = new stdClass; $b = new stdClass; $c = new stdClass;
unset($a); unset($c);
$d = new stdClass; $e = new stdClass; $f = new stdClass;
var_dump(spl_object_id($d), spl_object_id($e), spl_object_id($f));
unset($b, $d, $e, $f);

echo "-- a holder's handle goes back after what it held\n";
class Holder { public $x; function __construct() { $this->x = new stdClass; } }
$h = new Holder; $hid = spl_object_id($h); $xid = spl_object_id($h->x); unset($h);
$p = new stdClass; $q = new stdClass;
var_dump(spl_object_id($p) === $hid, spl_object_id($q) === $xid);
unset($p, $q);

echo "-- a closure lives until its call returns\n";
(function () { var_dump(spl_object_id(new stdClass)); })();
(fn() => var_dump(spl_object_id(new stdClass)))();
function f() { return spl_object_id(new stdClass); }
var_dump(f(...)());
var_dump(strlen(...)('abc'), spl_object_id(new stdClass));
$g = (function () { yield spl_object_id(new stdClass); })();
var_dump(spl_object_id($g), $g->current());
unset($g);
var_dump(spl_object_id(new stdClass));

echo "-- a closure's captures go back before the closure\n";
class A { function m() { return function () { return 1; }; } }
$a = new A; $fn = $a->m(); unset($a); unset($fn);
var_dump(spl_object_id(new stdClass));
$o = new stdClass; $fn = function () use ($o) {}; unset($o); unset($fn);
var_dump(spl_object_id(new stdClass), spl_object_id(new stdClass));

echo "-- a WeakMap entry is no object, and a dead key's handle is a new key\n";
$m = new WeakMap;
$k1 = new stdClass; $m[$k1] = 'one'; $id = spl_object_id($k1); unset($k1);
$k2 = new stdClass;
var_dump(spl_object_id($k2) === $id, isset($m[$k2]));
$m[$k2] = 'two';
$k3 = new stdClass; $m[$k3] = 'three';
var_dump(count($m), spl_object_id($k3));
foreach ($m as $k => $v) { var_dump(spl_object_id($k), $v); }
$r = WeakReference::create($k2);
var_dump(spl_object_id($r), WeakReference::create($k2) === $r);

echo "-- arguments and operands are freed first to last\n";
class Dd { function __construct(public $n) {} function __destruct() { echo "d{$this->n} "; } }
function two($a, $b) {}
two(new Dd(1), new Dd(2)); echo "\n";
$r = in_array(new Dd(3), [new Dd(4)]); echo "\n";
var_dump(new Dd(5), new Dd(6), new Dd(7)); echo "\n";
--EXPECT--
object(K)#1 (0) {
}
object(K)#2 (0) {
}
int(2)
int(2)
-- last freed is taken first
int(3)
int(2)
int(4)
-- a holder's handle goes back after what it held
bool(true)
bool(true)
-- a closure lives until its call returns
int(4)
int(4)
int(4)
int(3)
int(2)
int(4)
int(3)
int(4)
-- a closure's captures go back before the closure
int(2)
int(4)
int(4)
-- a WeakMap entry is no object, and a dead key's handle is a new key
bool(true)
bool(false)
int(2)
int(3)
int(2)
string(3) "two"
int(3)
string(5) "three"
int(1)
bool(true)
-- arguments and operands are freed first to last
d1 d2 
d3 d4 
object(Dd)#1 (1) {
  ["n"]=>
  int(5)
}
object(Dd)#5 (1) {
  ["n"]=>
  int(6)
}
object(Dd)#6 (1) {
  ["n"]=>
  int(7)
}
d5 d6 d7 
