--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
declare(ticks=1): a tick after every statement but a block, a label, an empty statement and a top-level declaration, and not after one whose last instruction already ticked (an if body, a try whose last catch ticked) -- loops, switch, match, generators, closures and eval included
--FILE--
<?php
function t($tag) { echo "    <$tag>\n"; }
register_tick_function('t', 'T');
echo "untick 1\n";
declare(ticks=1) {
    echo "blk 1\n";
    $x = 1; $y = 2;
}
echo "untick 2\n";
declare(ticks=2):
    echo "alt 1\n"; echo "alt 2\n"; echo "alt 3\n";
enddeclare;
echo "untick 3\n";
declare(ticks=1);
echo "ticked\n";
switch ($x) { case 1: echo "case1\n"; break; default: echo "def\n"; }
while ($x < 3) { $x++; }
do { $x--; } while ($x > 1);
foreach ([1, 2] as $v) { echo "fe$v\n"; }
foreach ([] as $v) { echo "never\n"; }
try { echo "try\n"; } catch (Exception $e) { echo "c\n"; } finally { echo "fin\n"; }
$m = match ($x) { 1 => 'one', default => 'other' };
if ($x) echo "if-no-braces\n"; else echo "else\n";
if (!$x) { echo "no\n"; } elseif ($x) { echo "elseif\n"; } else { echo "else2\n"; }
for ($i = 0; $i < 3; $i++) { if ($i == 1) continue; if ($i == 2) break; echo "for$i\n"; }
goto skip;
echo "skipped\n";
skip:
echo "after label\n";
class P {}
class Q extends P { public static function s() { echo "static\n"; } }
Q::s();
interface I {} class R implements I {}
$f = function () { echo "closure\n"; };
$f();
$g = fn() => print("arrow\n");
$g();
function gen() { yield 1; yield 2; }
foreach (gen() as $v) { echo "g$v\n"; }
static $st = 1;
global $gl;
unset($y);
echo "a", "b", "\n";
;;
{ echo "inner block\n"; }
eval('echo "evald\n";');
function rec() { echo "rec\n"; }
function t2() { echo "    <t2>\n"; rec(); }
register_tick_function('t2');
echo "two fns\n";
unregister_tick_function('t2');
unregister_tick_function('t');
echo "none\n";
register_tick_function(function () { static $n = 0; if (++$n == 2) throw new RuntimeException("from tick"); });
try { echo "t-a\n"; echo "t-b\n"; echo "t-c\n"; } catch (RuntimeException $e) { echo "caught ", $e->getMessage(), "\n"; }
echo "end\n";
--EXPECT--
untick 1
blk 1
    <T>
    <T>
    <T>
untick 2
alt 1
alt 2
    <T>
alt 3
untick 3
    <T>
ticked
    <T>
case1
    <T>
    <T>
    <T>
    <T>
    <T>
    <T>
    <T>
fe1
    <T>
fe2
    <T>
    <T>
    <T>
try
    <T>
fin
    <T>
    <T>
    <T>
if-no-braces
    <T>
elseif
    <T>
for0
    <T>
    <T>
after label
    <T>
static
    <T>
    <T>
    <T>
closure
    <T>
    <T>
    <T>
arrow
    <T>
g1
    <T>
    <T>
g2
    <T>
    <T>
    <T>
    <T>
    <T>
    <T>
a    <T>
b    <T>

    <T>
inner block
    <T>
evald
    <T>
    <T>
    <t2>
    <T>
rec
    <T>
    <T>
two fns
    <T>
    <t2>
    <T>
rec
    <T>
    <T>
    <T>
none
t-a
caught from tick
end
