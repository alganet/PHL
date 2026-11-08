--TEST--
ReflectionMethod::invoke() and invokeArgs() refuse an abstract method before they screen their arguments
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
foreach (['invoke', 'invokeArgs'] as $m) {
    $rm = new ReflectionMethod('ReflectionMethod', $m);
    foreach ($rm->getParameters() as $p) echo $m, ' ', $p->getName(), ': ', $p->getType(), "\n";
}
abstract class A { abstract function f(); function g($x = 0) { return "g$x"; } }
class B extends A { function f() {} }
$f = new ReflectionMethod('A', 'f');
$g = new ReflectionMethod('A', 'g');
foreach ([fn() => $f->invoke(true), fn() => $f->invokeArgs(true, 'x'), fn() => $f->invoke(new B),
          fn() => $g->invoke(true), fn() => $g->invokeArgs(new B, 'x'), fn() => $g->invokeArgs(1, [2]),
          fn() => $g->invoke(new B, 5), fn() => $g->invokeArgs(new B, [7])] as $c) {
    try { var_dump($c()); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
}
--EXPECT--
invoke object: ?object
invoke args: mixed
invokeArgs object: ?object
invokeArgs args: array
ReflectionException: Trying to invoke abstract method A::f()
ReflectionException: Trying to invoke abstract method A::f()
ReflectionException: Trying to invoke abstract method A::f()
TypeError: ReflectionMethod::invoke(): Argument #1 ($object) must be of type ?object, true given
TypeError: ReflectionMethod::invokeArgs(): Argument #2 ($args) must be of type array, string given
TypeError: ReflectionMethod::invokeArgs(): Argument #1 ($object) must be of type ?object, int given
string(2) "g5"
string(2) "g7"
