--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A throw from a callee through a generator's finally reaches the consumer
--FILE--
<?php
// An exception thrown by a function a generator body (or a fiber, or a plain
// function) calls inside `try { } finally { }` runs the finally and then keeps
// going out to whoever drives the generator -- through `yield from` too; a
// `return` in the finally still swallows it and a throw there replaces it.
function boom($m = "boom") { throw new RuntimeException($m); }
function deep() { boom("deep"); }
function c($f) { try { $f(); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; } }
function g1() { try { yield 1; yield 2; deep(); yield 3; } finally { echo "f1\n"; } }
function g2() { try { try { deep(); } finally { echo "inner\n"; } } finally { echo "outer\n"; } yield 1; }
function g3() { try { deep(); yield 1; } finally { return 5; } }
function g4() { try { deep(); yield 1; } finally { throw new LogicException("replaced"); } }
function g5() { try { yield from g1(); } finally { echo "f5\n"; } }
function g6() { try { yield 1; } finally { echo "f6\n"; } }
function g7() { try { deep(); } catch (RuntimeException $e) { echo "inner caught\n"; } finally { echo "f7\n"; } yield 9; }
function f8() { try { deep(); } finally { echo "f8\n"; } }
function f9() { try { try { deep(); } finally { echo "f9a\n"; } } finally { echo "f9b\n"; } }
c(fn() => iterator_to_array(g1()));
c(fn() => iterator_to_array(g2()));
c(function () { $g = g3(); foreach ($g as $v) {} var_dump($g->getReturn()); });
c(fn() => iterator_to_array(g4()));
c(fn() => iterator_to_array(g5(), false));
c(function () { $g = g6(); $g->current(); $g->throw(new DomainException("thrown in")); });
c(fn() => var_dump(iterator_to_array(g7())));
c('f8');
c('f9');
c(function () { $f = new Fiber(function () { try { Fiber::suspend(1); deep(); } finally { echo "fiber finally\n"; } }); $f->start(); $f->resume(); });
echo "end\n";
--EXPECT--
f1
RuntimeException: deep
inner
outer
RuntimeException: deep
int(5)
LogicException: replaced
f1
f5
RuntimeException: deep
f6
DomainException: thrown in
inner caught
f7
array(1) {
  [0]=>
  int(9)
}
f8
RuntimeException: deep
f9a
f9b
RuntimeException: deep
fiber finally
RuntimeException: deep
end
