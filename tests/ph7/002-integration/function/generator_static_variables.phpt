--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A generator or fiber body shares its function's static variables
--DESCRIPTION--
php's statics belong to the function (a closure's to that closure), so every
generator a generator function returns, and every fiber running a function,
sees the same ones, initialized once. Here each such body got a fresh slot
the compiled-variable bindings never saw: `static $s = 0; $s++; yield $s;`
yielded 0 on every call, and a second static started from a stranger's value.
--FILE--
<?php
function gen() { static $s = 0; $s++; yield $s; }
foreach (gen() as $v) echo $v; foreach (gen() as $v) echo $v; echo "\n";
function mixed() { static $c = 0; return ++$c; }
function gen2() { static $t = 10; yield ++$t; yield ++$t; }
$a = gen2(); $b = gen2(); echo $a->current(), $b->current(), "\n"; $a->next(); echo $a->current(), "\n";
class G { function g() { static $k = 0; yield ++$k; } } foreach ((new G)->g() as $v) echo $v; foreach ((new G)->g() as $v) echo $v; echo "\n";
class P { public static function make() { return (function () { static $x = static::class; yield $x; })(); } }
class C extends P {} foreach (C::make() as $v) echo $v, "\n";
function fib() { static $calls = 0; $calls++; $f = Fiber::getCurrent(); Fiber::suspend($calls); return $calls; }
$a = new Fiber('fib'); echo $a->start(); $b = new Fiber('fib'); echo $b->start(), "\n";
$g = function () { static $n = 0; yield ++$n; yield ++$n; }; $x = $g(); $y = $g(); echo $x->current(), $y->current(); $x->next(); echo $x->current(), "\n";
function gref() { static $arr = []; $arr[] = count($arr); yield $arr; } foreach (gref() as $v) {} foreach (gref() as $v) { var_dump($v); }
function gs() { static $o = null; $o ??= new ArrayObject([1]); $o[] = 2; yield count($o); } foreach (gs() as $v) echo $v; foreach (gs() as $v) echo $v; echo "\n";
--EXPECT--
12
1112
13
12
C
12
123
array(2) {
  [0]=>
  int(0)
  [1]=>
  int(1)
}
23
