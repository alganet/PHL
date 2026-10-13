--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A match() holding a yield runs its arms in order inside the generator: throws, no match, yields in the conditions, nesting and arrows
--FILE--
<?php
function a($k) {
    try {
        $r = match($k) { 1, 2, => yield 'one-two', 3 => throw new RuntimeException("three"), default => yield 'def' };
        echo "a r=", var_export($r, true), "\n";
    } catch (RuntimeException $e) { echo "caught ", $e->getMessage(), "\n"; yield 'after-catch'; }
    finally { echo "finally $k\n"; }
}
foreach ([1, 3, 9] as $k) foreach (a($k) as $v) echo "  $v\n";
function b($k) {
    try { $r = match($k) { 'x' => yield 1 }; }
    catch (\UnhandledMatchError $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
    echo "b done\n";
}
foreach (b('x') as $v) echo "b $v\n";
foreach (b(new stdClass) as $v) echo "b $v\n";
foreach (b([1]) as $v) echo "b $v\n";
foreach (b(2.5) as $v) echo "b $v\n";
function c() {
    $r = match(yield 'subj') { (yield 'c1') => 'first', (yield 'c2') => 'second', default => 'none' };
    echo "c r=$r\n";
}
$g = c(); echo $g->current(), "\n"; echo $g->send(5), "\n"; echo $g->send(4), "\n"; $g->send(5);
function d($i, $j) {
    return match($i) { 1 => match($j) { 1 => yield 'i1j1', default => yield 'i1j?' }, default => fn() => yield 'inner' };
}
foreach ([[1,1],[1,2],[2,2]] as [$i, $j]) { $g = d($i, $j); foreach ($g as $v) echo "d $v\n"; $r = $g->getReturn(); echo "d ret=", is_object($r) ? get_class($r) : var_export($r, true), "\n"; if ($r instanceof Closure) foreach ($r() as $v) echo "  $v\n"; }
$f = fn($k) => match($k) { 1 => yield 'arrow1', default => yield 'arrowd' };
foreach ([1, 2] as $k) foreach ($f($k) as $v) echo "f $v\n";
function e() { $x = 0; foreach ([1,2,3] as $i) { $x += match(true) { $i % 2 === 1 => yield $i => 'odd', default => yield $i => 'even' } ?? 0; } return $x; }
$g = e(); foreach ($g as $k => $v) echo "e $k=$v\n"; echo "e ret=", $g->getReturn(), "\n";
function h() { $o = null; $r = match($o?->p) { null => yield 'null-subj', default => 0 }; echo "h ok\n"; }
foreach (h() as $v) echo "h $v\n";
function i() { echo match(1) { 1 => 'plain' }, "\n"; yield 1; echo match(2) { 1 => 'x', 2 => yield 'two' }, "\n"; }
$g = i(); foreach ($g as $v) echo "i $v\n";
function j() { yield 0; return match(5) { 1 => yield 1 }; }
try { foreach (j() as $v) echo "j $v\n"; } catch (\UnhandledMatchError $e) { echo "j ", $e->getMessage(), "\n"; }
?>
--EXPECT--
  one-two
a r=NULL
finally 1
caught three
  after-catch
finally 3
  def
a r=NULL
finally 9
b 1
b done
UnhandledMatchError: Unhandled match case of type stdClass
b done
UnhandledMatchError: Unhandled match case of type array
b done
UnhandledMatchError: Unhandled match case of type float
b done
subj
c1
c2
c r=second
d i1j1
d ret=NULL
d i1j?
d ret=NULL
d ret=Closure
  inner
f arrow1
f arrowd
e 1=odd
e 2=even
e 3=odd
e ret=0
h null-subj
h ok
plain
i 1
i two

j 0
j Unhandled match case of type int
