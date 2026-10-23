--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Generator and Fiber have no __destruct method -- not listed, not found, not callable -- while a generator abandoned mid-body still runs its finally when it is released and, left alive, in the shutdown pass inside the open buffer
--FILE--
<?php
function g() { yield 1; }
foreach (['Generator', 'Fiber'] as $c) {
  echo $c, " ", json_encode(get_class_methods($c)), " ", var_export(method_exists($c, '__destruct'), true), " ", var_export((new ReflectionClass($c))->hasMethod('__destruct'), true), "\n";
}
$gen = g(); echo var_export(is_callable([$gen, '__destruct']), true), "\n";
try { $gen->__destruct(); echo "called\n"; } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
$f = new Fiber(fn() => 1);
try { $f->__destruct(); echo "called\n"; } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
function gf($n) { try { yield 1; yield 2; } finally { echo "finally $n\n"; } }
$a = gf('a'); $a->current(); unset($a); echo "after unset\n";
$b = gf('b'); $b->current();
register_shutdown_function(function () { echo "shutdown fn\n"; });
ob_start(function ($s) { return strtoupper($s); });
echo "end of script\n";
--EXPECT--
Generator ["rewind","valid","current","key","next","send","throw","getReturn","__debugInfo"] false false
Fiber ["__construct","start","resume","throw","isStarted","isSuspended","isRunning","isTerminated","getReturn","getCurrent","suspend"] false false
false
Error: Call to undefined method Generator::__destruct()
Error: Call to undefined method Fiber::__destruct()
finally a
after unset
END OF SCRIPT
SHUTDOWN FN
FINALLY B
