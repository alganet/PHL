--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Each closure an expression makes has its own static variables
--DESCRIPTION--
php gives every Closure object its own `static` variables: two closures one
factory returned count separately, as do closures made in a loop or by one
method. Here every closure of a declaration shared one set -- the
declaration's -- whether it captured anything or not.
--FILE--
<?php
function mk() { return function () { static $n = 0; return ++$n; }; }
$a = mk(); $b = mk(); $a(); $a();
echo $a(), ' ', $b(), "\n";
function mkUse($tag) { return function () use ($tag) { static $n = 0; return $tag . ++$n; }; }
$c = mkUse('c'); $d = mkUse('d'); $c(); echo $c(), ' ', $d(), "\n";
$fs = [];
for ($i = 0; $i < 3; $i++) { $fs[] = function () { static $c = 0; return ++$c; }; }
$fs[0](); $fs[0](); echo $fs[0](), $fs[1](), $fs[2](), "\n";
class K { function m() { return function () { static $k = 10; return ++$k; }; } }
$p = (new K)->m(); $q = (new K)->m(); $p(); echo $p(), ' ', $q(), "\n";
$r = function ($n) use (&$r) { static $depth = 0; $depth++; if ($n > 0) $r($n - 1); return $depth; };
echo $r(3), "\n";
function plain() { static $z = 0; return ++$z; } plain(); echo plain(), "\n";
var_dump((new ReflectionFunction($a))->getStaticVariables(), (new ReflectionFunction($b))->getStaticVariables());
--EXPECT--
3 1
c2 d1
311
12 11
4
2
array(1) {
  ["n"]=>
  int(3)
}
array(1) {
  ["n"]=>
  int(1)
}
