--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A generator's variables are freed when it finishes, in php's order
--DESCRIPTION--
php frees a generator's (and a fiber's) frame as the body ends -- not when the
Generator object goes -- so its arguments' and locals' destructors run there.
Arguments past the declared parameters live in that frame (func_get_args()
sees them) and go after the locals; a variadic parameter's elements are held
the same way, so they too outlive the body's other variables.
--FILE--
<?php
class D { function __construct(public $n) {} function __destruct() { echo "d{$this->n} "; } }
function g1($a) { $l = new D(2); yield 1; return 'R'; }
$g = g1(new D(1)); foreach ($g as $_) {} echo "| done "; var_dump($g->getReturn()); unset($g); echo "| gone\n";
function inner() { $i = new D(3); yield 1; return 5; }
function outer() { $o = new D(4); $r = yield from inner(); echo "r=$r "; }
foreach (outer() as $_) {} echo "| yield from\n";
$f = new Fiber(function ($a) { $l = new D(2); Fiber::suspend(1); return 9; });
$f->start(new D(1)); echo "suspended "; $f->resume(); echo "| fiber done "; var_dump($f->getReturn()); unset($f); echo "\n";
function g4() { $l = new D(1); yield 1; }
$g = g4(); foreach ($g as $_) {} try { new ReflectionGenerator($g); } catch (Throwable $t) { echo get_class($t), ": ", $t->getMessage(), " "; } echo "| reflect\n";
function g5() { $l = new D(1); yield 1; yield 2; }
$g = g5(); $g->current(); unset($g); echo "| abandoned\n";
function g6(...$r) { $l = new D(9); yield count($r); }
foreach (g6(new D(1), new D(2)) as $c) { echo "c=$c "; } echo "| variadic\n";
function g7($a) { $l = new D(5); yield 1; }
$x = new D(7); $g = g7($x, new D(2)); unset($x); foreach ($g as $_) {} echo "| extra argument after the locals\n"; unset($g);
function g8($a) { yield func_get_args(); yield func_num_args(); }
foreach (g8(1, 2, 3) as $v) { echo json_encode($v), " "; } echo "| func_get_args\n";
function v1(...$r) { $l = new D(9); }
v1(new D(1), new D(2)); echo "| variadic after the locals\n";
function v2($a, ...$r) { $l = new D(9); }
v2(new D(1), new D(2)); echo "| a formal, the locals, then the variadic\n";
echo "end\n";

--EXPECT--
d1 d2 | done string(1) "R"
| gone
d3 r=5 d4 | yield from
suspended d1 d2 | fiber done int(9)

d1 | reflect
d1 | abandoned
c=2 d9 d1 d2 | variadic
d7 d5 d2 | extra argument after the locals
[1,2,3] 3 | func_get_args
d9 d1 d2 | variadic after the locals
d1 d9 d2 | a formal, the locals, then the variadic
end
