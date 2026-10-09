--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class's own abstract method keeps its name over a trait's concrete one
--FILE--
<?php
trait T { public function f() { return "T::f"; } public function g() { return "T::g"; } }
trait U { use T; }
abstract class A { use T; abstract public function f(int $a, $b); }
abstract class A2 { use U; abstract public function f(int $x); }
abstract class A3 { use T { g as h; } abstract public function h(); }
abstract class P { abstract public function f(); }
class Q extends P { use T; }
// The subclass is judged against A's signature, which the trait's would refuse.
class B extends A { public function f(int $a, $b) { return "B::f"; } }
foreach (['A' => 'f', 'A2' => 'f', 'A3' => 'h', 'Q' => 'f'] as $c => $m) {
    $r = new ReflectionMethod($c, $m);
    echo "$c::$m ", $r->isAbstract() ? "abstract" : "concrete", " in ",
        $r->getDeclaringClass()->name, ", ", $r->getNumberOfParameters(), " param(s)\n";
}
foreach ((new ReflectionClass('A'))->getMethods(ReflectionMethod::IS_ABSTRACT) as $r) {
    echo "abstract in A: ", $r->name, "\n";
}
echo (new B)->f(1, 2), "\n";
echo (new Q)->f(), "\n";
?>
--EXPECT--
A::f abstract in A, 2 param(s)
A2::f abstract in A2, 1 param(s)
A3::h abstract in A3, 0 param(s)
Q::f concrete in Q, 0 param(s)
abstract in A: f
B::f
T::f
