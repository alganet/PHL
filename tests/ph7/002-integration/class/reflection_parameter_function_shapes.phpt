--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ReflectionParameter's constructor takes a function in each of php's shapes and refuses the rest as php does
--FILE--
<?php
class A { function m($x) {} }
class Inv { function __invoke($y) {} }
class NoInv {}
$cases = [0, null, 1.5, true, [], ['A'], [1 => 'm'], ['A', new class { function __toString() { return 'm'; } }],
  [new A, 'm'], new Inv, new NoInv, ['A', 'nope'], ['Nope', 'm'], [1, 'm']];
foreach ($cases as $i => $c) {
  try { $p = new ReflectionParameter($c, 0); echo "$i ok ", $p->getName(), "\n"; }
  catch (Throwable $e) { echo "$i ", get_class($e), ': ', $e->getMessage(), "\n"; }
}
?>
--EXPECT--
0 ReflectionException: ReflectionParameter::__construct(): Argument #1 ($function) must be a string, an array(class, method), or a callable object, int given
1 ReflectionException: ReflectionParameter::__construct(): Argument #1 ($function) must be a string, an array(class, method), or a callable object, null given
2 ReflectionException: ReflectionParameter::__construct(): Argument #1 ($function) must be a string, an array(class, method), or a callable object, float given
3 ReflectionException: ReflectionParameter::__construct(): Argument #1 ($function) must be a string, an array(class, method), or a callable object, true given
4 ReflectionException: Expected array($object, $method) or array($classname, $method)
5 ReflectionException: Expected array($object, $method) or array($classname, $method)
6 ReflectionException: Expected array($object, $method) or array($classname, $method)
7 ok x
8 ok x
9 ok y
10 ReflectionException: Method NoInv::__invoke() does not exist
11 ReflectionException: Method A::nope() does not exist
12 ReflectionException: Class "Nope" does not exist
13 ReflectionException: Class "1" does not exist
