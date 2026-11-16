--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Generator, Fiber, InternalIterator and Random\Randomizer are uncloneable
--FILE--
<?php
// php gives these classes no clone handler: clone refuses, isCloneable() says false.
function g() { yield 1; }
$objs = ['Fiber' => new Fiber(fn() => 1), 'Generator' => g(), 'Randomizer' => new Random\Randomizer(),
  'ArrayIterator' => (new ArrayObject([1]))->getIterator(), 'WeakMap' => new WeakMap, 'Closure' => fn() => 1,
  'WeakReference' => WeakReference::create(new stdClass), 'SplFixedArray' => new SplFixedArray(1)];
foreach ($objs as $k => $o) {
  echo $k, ' isCloneable=', var_export((new ReflectionObject($o))->isCloneable(), true), ' ';
  try { $c = clone $o; echo "cloned ", get_class($c), "\n"; } catch (Throwable $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
}
$r = new ReflectionClass('InternalIterator'); var_dump($r->isCloneable());
$it = (new DatePeriod(new DateTime('2020-01-01'), new DateInterval('P1D'), 1))->getIterator();
echo get_class($it), "\n";
try { clone $it; echo "cloned\n"; } catch (Error $e) { echo $e->getMessage(), "\n"; }
try { clone(new Random\Randomizer(), []); } catch (Error $e) { echo $e->getMessage(), "\n"; }
--EXPECT--
Fiber isCloneable=false Error: Trying to clone an uncloneable object of class Fiber
Generator isCloneable=false Error: Trying to clone an uncloneable object of class Generator
Randomizer isCloneable=false Error: Trying to clone an uncloneable object of class Random\Randomizer
ArrayIterator isCloneable=true cloned ArrayIterator
WeakMap isCloneable=true cloned WeakMap
Closure isCloneable=true cloned Closure
WeakReference isCloneable=false Error: Trying to clone an uncloneable object of class WeakReference
SplFixedArray isCloneable=true cloned SplFixedArray
bool(false)
InternalIterator
Trying to clone an uncloneable object of class InternalIterator
Trying to clone an uncloneable object of class Random\Randomizer
