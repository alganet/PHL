--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
What a throw abandons on the operand stacks is released before the handler runs
--DESCRIPTION--
php unwinds before it runs a catch or a finally: the temporaries the try's own
unfinished expression had pushed (`take(new D, thrower())`), and everything the
activations between the throw and the try held, are freed first, so their
destructors print before the handler's first line -- including when the
throw comes out of a builtin, or a callback a builtin runs, while the
expression's operands wait below its call. The handler runs at the
throw site here, with those activations still standing, and their operand
stacks were drained only after it. A destructor that throws during that release
is the exception the handler meets, with the thrown one as its previous; it
used to escape uncaught.
--FILE--
<?php
class D { function __construct(public $n) {} function __destruct() { echo "destruct {$this->n}\n"; } }
function thrower() { throw new Exception("x"); }
function take(...$a) { return count($a); }

/* the try owner's own unfinished expression */
try { take(new D("argument"), thrower()); } catch (Exception $e) { echo "caught\n"; }
try { $a = [new D("element"), thrower()]; } catch (Exception $e) { echo "caught\n"; }
try { $a = [1, [new D("nested element"), thrower()]]; } catch (Exception $e) { echo "caught\n"; }
try { take(a: new D("named"), b: thrower()); } catch (Exception $e) { echo "caught\n"; }
try { take(new D("first"), new D(thrower())); } catch (Exception $e) { echo "caught\n"; }
try { take(new D("throw expression"), throw new Exception("t")); } catch (Exception $e) { echo "caught\n"; }
echo "==\n";
/* a builtin's own throw, a callback a builtin runs, a spread call */
try { take(new D("builtin"), intdiv(1, 0)); } catch (DivisionByZeroError $e) { echo "caught\n"; }
try { take(new D("outer"), take(new D("inner"), str_repeat("x", -1))); } catch (ValueError $e) { echo "caught\n"; }
$xs = [3, 1, 2];
try { take(new D("sort callback"), usort($xs, function ($a, $b) { throw new Exception("c"); })); } catch (Exception $e) { echo "caught\n"; }
try { take(new D("map callback"), array_map(fn($v) => take(new D("in callback"), intdiv($v, 0)), [1])); }
catch (DivisionByZeroError $e) { echo "caught\n"; }
try { take(...[new D("spread")], ...[thrower()]); } catch (Exception $e) { echo "caught\n"; }
echo "==\n";
/* ...and the activations between the throw and the try */
function ret() { return take(new D("callee"), thrower()); }
try { ret(); } catch (Exception $e) { echo "caught\n"; }
function rec($n) { return take(new D("depth $n"), $n ? rec($n - 1) : thrower()); }
try { rec(2); } catch (Exception $e) { echo "caught\n"; }
try { $f = function ($d, $x) {}; $f(new D("closure argument"), thrower()); } catch (Exception $e) { echo "caught\n"; }
try { array_map(fn($x) => take(new D("callback"), thrower()), [1]); } catch (Exception $e) { echo "caught\n"; }
echo "==\n";
/* before a finally too, which runs before the outer catch */
function fin() { try { return take(new D("before finally"), thrower()); } finally { echo "finally\n"; } }
try { fin(); } catch (Exception $e) { echo "caught\n"; }
/* in a generator and in a fiber */
function gen() { yield take(new D("generator"), thrower()); }
try { foreach (gen() as $v) {} } catch (Exception $e) { echo "caught\n"; }
$fiber = new Fiber(function () { try { take(new D("fiber"), thrower()); } catch (Exception $e) { echo "caught\n"; } });
$fiber->start();
echo "==\n";
/* a destructor that throws there: its exception is the one caught, the first its previous */
class DT { function __destruct() { throw new Exception("destructor"); } }
try { take(new DT, thrower()); }
catch (Exception $e) { echo "caught ", $e->getMessage(), ", previous ", $e->getPrevious()?->getMessage(), "\n"; }
for ($i = 0; $i < 2; $i++) { try { take(new D("loop $i"), thrower()); } catch (Exception $e) { echo "caught $i\n"; } }
echo "end\n";
--EXPECT--
destruct argument
caught
destruct element
caught
destruct nested element
caught
destruct named
caught
destruct first
caught
destruct throw expression
caught
==
destruct builtin
caught
destruct inner
destruct outer
caught
destruct sort callback
caught
destruct in callback
destruct map callback
caught
destruct spread
caught
==
destruct callee
caught
destruct depth 0
destruct depth 1
destruct depth 2
caught
destruct closure argument
caught
destruct callback
caught
==
destruct before finally
finally
caught
destruct generator
caught
destruct fiber
caught
==
caught destructor, previous x
destruct loop 0
caught 0
destruct loop 1
caught 1
end
