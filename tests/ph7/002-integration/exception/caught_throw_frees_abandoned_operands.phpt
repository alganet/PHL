--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A caught throw frees every operand its expression left on the stack
--FILE--
<?php
class D {
    function __construct(public $n) {}
    function __destruct() { echo "destruct {$this->n}\n"; }
    function m(...$a) {}
}
function thrower() { throw new Exception('t'); }

try { (new D('throw expression'))->m(throw new Exception('x')); } catch (Exception $e) {}
echo "after the throw expression\n";

try { (new D('throwing call'))->m(thrower()); } catch (Exception $e) {}
echo "after the throwing call\n";

function inFunction() {
    try { (new D('in a function'))->m(1, thrower()); } catch (Exception $e) {}
    echo "after the call in a function\n";
}
inFunction();
echo "after the function\n";

function gen() {
    try { (new D('generator'))->m(yield 1); } catch (Exception $e) {}
    echo "after the injected throw\n";
    yield 2;
}
$g = gen();
$g->current();
$g->throw(new Exception('inject'));
echo "after Generator::throw\n";

for ($i = 0; $i < 3; $i++) {
    try { (new D("loop $i"))->m(thrower()); } catch (Exception $e) {}
}
echo "done\n";
--EXPECT--
destruct throw expression
after the throw expression
destruct throwing call
after the throwing call
destruct in a function
after the call in a function
after the function
destruct generator
after the injected throw
after Generator::throw
destruct loop 0
destruct loop 1
destruct loop 2
done
