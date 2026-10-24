--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A throw at the start of a foreach, caught by a caller, ends the function that threw
--FILE--
<?php
function fsc_closed() { $g = (function () { yield 1; })(); foreach ($g as $x) {} return $g; }
class FscAgg implements IteratorAggregate { function getIterator(): Traversable { return new FscAgg2; } }
class FscAgg2 implements IteratorAggregate { function getIterator(): Traversable { return $this; } }
function fsc_inner() { foreach (fsc_closed() as $x) {} echo "not reached\n"; }
function fsc_outer() { try { fsc_inner(); } catch (Exception $e) { echo "outer caught line ", $e->getLine(), "\n"; return 5; } }
echo fsc_outer(), "\n";
function fsc_inner2() { foreach (new FscAgg as $x) {} echo "not reached 2\n"; }
function fsc_outer2() { try { fsc_inner2(); } catch (Exception $e) { echo "outer2: ", $e->getMessage(), "\n"; return 6; } }
echo fsc_outer2(), "\n";
function fsc_same() { try { foreach (fsc_closed() as $x) {} echo "no\n"; } catch (Exception $e) { echo "same: ", $e->getMessage(), "\n"; } echo "after same\n"; }
fsc_same();
function fsc_fin() { try { foreach (fsc_closed() as $x) {} } finally { echo "[fin1]"; } echo "no\n"; }
function fsc_fin2() { try { fsc_fin(); } catch (Exception $e) { echo " fin2 caught\n"; } finally { echo "[fin2]\n"; } }
fsc_fin2();
function fsc_gen() { yield 1; foreach (fsc_closed() as $x) {} echo "no\n"; }
try { foreach (fsc_gen() as $v) echo "v=$v\n"; } catch (Exception $e) { echo "outer gen: ", $e->getMessage(), "\n"; }
$fsc_f = new Fiber(function () { Fiber::suspend(1); foreach (fsc_closed() as $x) {} echo "no\n"; });
$fsc_f->start();
try { $fsc_f->resume(); } catch (Exception $e) { echo "fiber: ", $e->getMessage(), "\n"; }
function fsc_deep($n) { if ($n) return fsc_deep($n - 1) + 1; foreach (fsc_closed() as $x) {} echo "no\n"; }
try { fsc_deep(5); } catch (Exception $e) { echo "deep: ", $e->getMessage(), "\n"; }
--EXPECT--
outer caught line 5
5
outer2: Objects returned by FscAgg2::getIterator() must be traversable or implement interface Iterator
6
same: Cannot traverse an already closed generator
after same
[fin1] fin2 caught
[fin2]
v=1
outer gen: Cannot traverse an already closed generator
fiber: Cannot traverse an already closed generator
deep: Cannot traverse an already closed generator
