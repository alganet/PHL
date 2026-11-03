--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
??= reads its target, and creates nothing in it until the value has been computed
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
function boom() { throw new Exception("boom"); }
function k($v) { echo "k($v) "; return $v; }
function v($v) { echo "v "; return $v; }

$a[0] ??= $a;
var_dump($a);

$b = [1];
$b[1] ??= $b;
$c[0][1] ??= count($c ?? []);
$d = null;
$d['x'] ??= gettype($d);
var_dump($b, $c, $d);

$e = ['z' => 1];
try { $e['k'] ??= boom(); } catch (Exception $ex) { echo $ex->getMessage(), "\n"; }
try { $u['k']['j'] ??= boom(); } catch (Exception $ex) { echo $ex->getMessage(), "\n"; }
$o = new stdClass;
$o->p = [];
try { $o->p['k'] ??= boom(); } catch (Exception $ex) { echo $ex->getMessage(), "\n"; }
var_dump($e, isset($u), $o);

$m = [];
$m[k(1)][k(2)] ??= v(3);
echo "\n";
$m[k(1)][k(2)] ??= v(4);
echo "\n";
var_dump($m);

class Magic {
    private $s = [];
    function __get($n) { echo "__get($n) "; return $this->s[$n] ?? null; }
    function __set($n, $v) { echo "__set($n) "; $this->s[$n] = $v; }
    function __isset($n) { echo "__isset($n) "; return isset($this->s[$n]); }
}
$g = new Magic;
$g->p ??= 5;
echo "\n";
$g->p ??= 6;
echo "\n";
$g->q['k'] ??= 7;
echo "\n";

class Stat { public static $x; }
Stat::${k('x')} ??= v(1);
echo "\n";
Stat::${k('x')} ??= v(2);
echo "\n";
function &holder() { static $h = []; echo "holder() "; return $h; }
holder()['k'] ??= v(3);
echo "\n";
holder()['k'] ??= v(4);
echo "\n";
var_dump(Stat::$x, holder());

--EXPECTF--

Warning: Undefined variable $a in %s on line 6
array(1) {
  [0]=>
  NULL
}
array(2) {
  [0]=>
  int(1)
  [1]=>
  array(1) {
    [0]=>
    int(1)
  }
}
array(1) {
  [0]=>
  array(1) {
    [1]=>
    int(0)
  }
}
array(1) {
  ["x"]=>
  string(4) "NULL"
}
boom
boom
boom
array(1) {
  ["z"]=>
  int(1)
}
bool(false)
object(stdClass)#1 (1) {
  ["p"]=>
  array(0) {
  }
}
k(1) k(2) v 
k(1) k(2) 
array(1) {
  [1]=>
  array(1) {
    [2]=>
    int(3)
  }
}
__isset(p) __set(p) 
__isset(p) __get(p) 
__isset(q) __get(q) 
Notice: Indirect modification of overloaded property Magic::$q has no effect in %s on line 42

k(x) v 
k(x) 
holder() v 
holder() 
holder() int(1)
array(1) {
  ["k"]=>
  int(3)
}
