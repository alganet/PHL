--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Cloning or rebinding a closure copies its static variables
--DESCRIPTION--
php's copy of a Closure -- `clone`, bind(), bindTo() -- starts from the
static values the original has now and counts on its own from there, while
Closure::call() runs the same closure under a new $this and shares them, and
fromCallable() of a Closure is that closure. Here every copy shared the
original's statics.
--FILE--
<?php
$a = function () { static $n = 0; return ++$n; };
$a(); $a();
$c = clone $a; echo $a(), $c(), "\n";
$d = $a->bindTo(null); echo $a(), $d(), "\n";
$e = Closure::fromCallable($a); echo $a(), $e(), "\n";
class K { public $v = 5; }
$b = function () { static $t = 0; return $this->v + ++$t; };
$b1 = $b->bindTo(new K); echo $b1(), $b1(), "\n";
$b2 = $b1->bindTo(new K); echo $b2(), $b1(), "\n";
$cc = function () { static $u = 0; return ++$u; }; $cc();
echo $cc->call(new K), $cc->call(new K), $cc(), "\n";
$x = 1; $f = function () use (&$x) { static $s = 0; $x++; return ++$s; };
$f(); $g = clone $f; $g(); echo $x, ' ', $f(), $g(), "\n";
$never = function () { static $nn = 10; return ++$nn; }; $copy = clone $never; echo $never(), $copy(), "\n";
$deep = function () { static $arr = ['k' => [1]]; $arr['k'][] = 2; return count($arr['k']); };
$deep(); $dc = clone $deep; echo $deep(), $dc(), "\n";
--EXPECT--
33
44
56
67
88
234
3 23
1111
33
