--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure's static variables die with the closure
--DESCRIPTION--
php destroys a Closure's static variables with it: an object a static holds
runs its destructor when the closure is freed, while a `use (&$s)` of that
static by another closure keeps it alive for as long as that one lives. Here
a closure's static held its value -- and its slot -- to the end of the script.
--FILE--
<?php
class D { function __construct(public $n) {} function __destruct() { echo "D{$this->n} gone\n"; } }
$b = function () { static $o = null; $o = new D(1); }; $b(); unset($b); echo "after unset\n";
for ($i = 2; $i < 5; $i++) { $z = function () use ($i) { static $q; $q = new D($i); }; $z(); echo "iter $i\n"; }
unset($z); echo "after loop\n";
$f = function () { static $s = null; $s = new D(5); return function () use (&$s) { return $s->n; }; };
$g = $f(); unset($f); echo "outer gone\n"; echo $g(), "\n"; unset($g); echo "inner gone\n";
function mk() { return function () { static $o; $o ??= new D(6); return $o; }; }
$h = mk(); $keep = $h(); unset($h); echo "closure gone, kept ", $keep->n, "\n"; unset($keep); echo "keep gone\n";
$c = function () { static $n = 0; return ++$n; }; for ($i = 0; $i < 4; $i++) { echo $c(); } echo "\n";
echo "end\n";
--EXPECT--
D1 gone
after unset
iter 2
D2 gone
iter 3
D3 gone
iter 4
D4 gone
after loop
outer gone
5
D5 gone
inner gone
closure gone, kept 6
D6 gone
keep gone
1234
end
