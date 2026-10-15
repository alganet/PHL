--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A use (&$x) capture holds the variable only as long as the closure does
--DESCRIPTION--
A by-reference capture is one more reference to the variable's value: the
value goes with the last of the closure and the variable, whichever that is,
and not at the end of the script. A static captured that way stays the
static's: its permanent hold is not given back with the closure.
--FILE--
<?php
class D { function __construct(public $n) {} function __destruct() { echo "d{$this->n} "; } }
function mk() { $o = new D(1); return function () use (&$o) {}; }
$f = mk(); echo "a "; unset($f); echo "| the closure outlived its frame\n";
function t() { $o = new D(1); $f = function () use (&$o) {}; unset($f); echo "x "; }
t(); echo "| the closure died first\n";
$o = new D(1); $f = function () use (&$o) {}; unset($f); unset($o); echo "| global, closure first\n";
$o = new D(1); $f = function () use (&$o) {}; unset($o); echo "p "; unset($f); echo "| global, variable first\n";
function t2() { $o = new D(1); $f = function () use (&$o) { $o = new D(2); }; $f(); echo "m "; }
t2(); echo "| written through the capture\n";
function t3() { $o = new D(1); $f = function () use (&$o) {}; $g = function () use (&$o) {}; unset($f); echo "x "; unset($g); echo "w "; }
t3(); echo "| two closures\n";
function st() { static $s = []; $g = function () use (&$s) { $s[] = 1; return count($s); }; return $g(); }
echo st(), st(), st(), " | a static captured by reference stays the static's\n";
function so() { static $o; $o ??= new D(7); $g = function () use (&$o) {}; unset($g); return $o->n; }
echo so(), so(), " | ...and keeps its object when the closure goes\n";
echo "end\n";
--EXPECT--
a d1 | the closure outlived its frame
x d1 | the closure died first
d1 | global, closure first
p d1 | global, variable first
d1 m d2 | written through the capture
x w d1 | two closures
123 | a static captured by reference stays the static's
77 | ...and keeps its object when the closure goes
end
d7 