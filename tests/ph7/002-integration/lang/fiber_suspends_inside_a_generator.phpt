--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Fiber::suspend() inside a generator the fiber runs suspends the fiber
--FILE--
<?php
function g() {
    echo "generator starts\n";
    $v = Fiber::suspend('suspended in the generator');
    echo "generator resumed with $v\n";
    $w = yield 1;
    echo "generator got $w\n";
    $u = Fiber::suspend('suspended again');
    echo "generator resumed with $u\n";
    yield 2;
}
$f = new Fiber(function () {
    $gen = g();
    echo "current: ", $gen->current(), "\n";
    var_dump(Fiber::getCurrent() !== null);
    echo "send answers ", $gen->send('S'), "\n";
    return 'fiber done';
});
echo "main: ", $f->start(), "\n";
echo "main: ", $f->resume('R1'), "\n";
var_dump($f->resume('R2'));
var_dump($f->isTerminated(), $f->getReturn());

function h() { Fiber::suspend(); yield; }
try {
    h()->current();
} catch (FiberError $e) {
    echo get_class($e), ": ", $e->getMessage(), "\n";
}

function g2() { try { Fiber::suspend(1); echo "back\n"; yield 'y'; } finally { echo "gen finally\n"; } }
// throw into the fiber while it is parked inside the generator
$f = new Fiber(function () { $gen = g2(); try { $gen->current(); } catch (Exception $e) { echo "fiber caught ", $e->getMessage(), "\n"; } return 'r'; });
$f->start(); $f->throw(new Exception('T')); var_dump($f->getReturn());
// fiber dropped while parked inside the generator
$f2 = new Fiber(function () { $gen = g2(); $gen->current(); echo "not reached\n"; });
$f2->start(); unset($f2); echo "dropped\n";
// a generator that drives a nested fiber
function k() { $in = new Fiber(function () { echo "inner ", Fiber::suspend('i'), "\n"; }); $x = $in->start(); yield $x; $in->resume('I'); Fiber::suspend('outer'); yield 'last'; }
$f3 = new Fiber(function () { $gen = k(); echo "k1 ", $gen->current(), "\n"; $gen->next(); echo "k2 ", $gen->current(), "\n"; });
echo "main ", $f3->start(), "\n"; $f3->resume(); var_dump($f3->isTerminated());
// the generator iterated by foreach inside the fiber
$f4 = new Fiber(function () { foreach ((function () { yield 1; Fiber::suspend('mid'); yield 2; })() as $v) echo "v$v\n"; });
echo $f4->start(), "\n"; $f4->resume(); echo "end\n";
--EXPECT--
main: current: generator starts
suspended in the generator
main: generator resumed with R1
1
bool(true)
send answers generator got S
suspended again
generator resumed with R2
2
NULL
bool(true)
string(10) "fiber done"
FiberError: Cannot suspend outside of a fiber
gen finally
fiber caught T
string(1) "r"
gen finally
dropped
main k1 inner i
I
outer
k2 last
bool(true)
v1
mid
v2
end
