--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A forwarded method as a callback runs on the inner iterator (call_user_func_array, usort, a callable parameter, array_filter, a Closure bound to the inner), follows a RecursiveIteratorIterator's current depth, and gives way to a __call of the iterator's own
--FILE--
<?php
class Inner extends ArrayIterator { function hello($x = 1) { return get_class($this) . " $x"; } function cmp($a, $b) { return $b <=> $a; } }
$t = function ($f) { try { return var_export($f(), true); } catch (\Throwable $e) { return get_class($e) . ': ' . $e->getMessage(); } };
$it = new LimitIterator(new Inner([1,2,3]), 0, 2);
echo $t(fn() => call_user_func_array([$it, 'hello'], [8])), "\n";
$arr = [1, 3, 2]; usort($arr, [$it, 'cmp']); echo json_encode($arr), "\n";
function takes(callable $c) { return $c(6); }
echo $t(fn() => takes([$it, 'hello'])), "\n";
$c = Closure::fromCallable([$it, 'hello']); $rf = new ReflectionFunction($c);
echo $rf->getName(), " ", get_class($rf->getClosureThis()), " ", $rf->getClosureScopeClass()->getName(), "\n";
echo $t(fn() => is_callable([$it, 'hello'], true)), " ", "\n";
$rit = new RecursiveIteratorIterator(new RecursiveArrayIterator([1, [2, 3]]), RecursiveIteratorIterator::SELF_FIRST);
foreach ($rit as $k => $v) { echo $rit->getDepth(), ":", $t(fn() => is_callable([$rit, 'getArrayCopy'])), ":", $t(fn() => count(call_user_func([$rit, 'getArrayCopy']))), " "; } echo "\n";
class Magic extends IteratorIterator { function __call($n, $a) { return "magic $n"; } }
$m = new Magic(new Inner([1])); echo $t(fn() => call_user_func([$m, 'hello'], 1)), " ", $t(fn() => $m->hello(1)), " ", $t(fn() => method_exists($m, 'hello')), "\n";
$fn = $it->hello(...); echo $t(fn() => $fn(2)), " ", get_class((new ReflectionFunction($fn))->getClosureThis()), "\n";
echo $t(fn() => array_filter([1, 2], [$it, 'hello'])), "\n";
--EXPECT--
'Inner 8'
[3,2,1]
'Inner 6'
hello Inner Inner
true 
0:true:2 0:true:2 1:true:2 1:true:2 
'magic hello' 'magic hello' false
'Inner 2' Inner
array (
  0 => 1,
  1 => 2,
)
