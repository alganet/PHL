--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Arguments collected into a variadic, or passed to a generator, are freed
--DESCRIPTION--
The variadic array takes its own copy of each argument; every element after
the first used to keep a second reference from the call's operand stack, so
its destructor never ran. A generator's arguments had the same fault for all
of them. They now go with the array, or with the generator.
--FILE--
<?php
class D { function __construct(public $n) {} function __destruct() { echo "d{$this->n} "; } }
function v1(...$r) {}
v1(new D(1), new D(2), new D(3)); echo "| variadic\n";
function v2($a, ...$r) {}
v2(new D(1), new D(2), new D(3)); echo "| after a formal\n";
function v3(...$r) { return $r; }
$x = v3(new D(1), new D(2)); echo count($x), " "; unset($x); echo "| returned\n";
function v4(&...$r) {}
$p = new D(1); $q = new D(2); v4($p, $q); unset($p, $q); echo "| by reference\n";
function g1($a, $b) { yield 1; }
function g2(...$r) { yield 1; }
$g = g1(new D(1), new D(2)); echo "made "; unset($g); echo "| generator never started\n";
$g = g2(new D(1), new D(2)); $g->current(); echo "started "; unset($g); echo "| variadic generator\n";
foreach (g1(new D(1), new D(2)) as $_) { echo "in "; } echo "| generator walked\n";
foreach (g2(new D(1), new D(2)) as $_) { echo "in "; } echo "| variadic generator walked\n";
echo "end\n";
--EXPECT--
d1 d2 d3 | variadic
d1 d2 d3 | after a formal
2 d1 d2 | returned
d1 d2 | by reference
made d1 d2 | generator never started
started d1 d2 | variadic generator
in d1 d2 | generator walked
in d1 d2 | variadic generator walked
end
