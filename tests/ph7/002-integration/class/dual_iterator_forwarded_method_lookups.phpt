--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A method an IteratorIterator, CachingIterator or RecursiveIteratorIterator forwards to its inner iterator is found by every lookup php's get_method answers -- method_exists(), is_callable(), call_user_func(), array_map(), Closure::fromCallable(), $it->m(...) -- and not by ReflectionObject::hasMethod()
--FILE--
<?php
class Inner extends ArrayIterator { function hello($x = 1) { return "hello $x"; } }
$it = new IteratorIterator(new Inner([1,2]));
$t = function ($f) { try { return var_export($f(), true); } catch (\Throwable $e) { return get_class($e) . ': ' . $e->getMessage(); } };
echo $t(fn() => $it->hello(5)), "\n";
echo $t(fn() => method_exists($it, 'hello')), "\n";
echo $t(fn() => is_callable([$it, 'hello'])), "\n";
echo $t(fn() => call_user_func([$it, 'hello'], 7)), "\n";
echo $t(fn() => array_map([$it, 'hello'], [1])), "\n";
echo $t(fn() => (Closure::fromCallable([$it, 'hello']))(3)), "\n";
echo $t(fn() => ($it->hello(...))(4)), "\n";
echo $t(fn() => (new ReflectionObject($it))->hasMethod('hello')), "\n";
echo $t(fn() => $it->nope()), "\n";
echo $t(fn() => is_callable([$it, 'nope'])), "\n";
echo $t(fn() => method_exists($it, 'getArrayCopy')), "\n";
echo $t(fn() => $it->getArrayCopy()), "\n";
echo $t(fn() => is_callable([$it, 'count'])), "\n";
$r = new RecursiveIteratorIterator(new RecursiveArrayIterator([1,[2]]));
echo $t(fn() => $r->getArrayCopy()), "\n";
echo $t(fn() => is_callable([$r, 'getArrayCopy'])), "\n";
echo $t(fn() => method_exists($r, 'getArrayCopy')), "\n";
$c = new CachingIterator(new Inner([1])); echo $t(fn() => $c->hello(9)), " ", $t(fn() => is_callable([$c, 'hello'])), "\n";
echo $t(fn() => is_callable([$it, 'HELLO'])), " ", $t(fn() => $it->HELLO()), "\n";
--EXPECT--
'hello 5'
true
true
'hello 7'
array (
  0 => 'hello 1',
)
'hello 3'
'hello 4'
false
Error: Call to undefined method IteratorIterator::nope()
false
true
array (
  0 => 1,
  1 => 2,
)
true
array (
  0 => 1,
  1 => 
  array (
    0 => 2,
  ),
)
true
true
'hello 9' true
true 'hello 1'
