--TEST--
Reflection names the subclass that re-composes its parent's trait as its methods' declarer
--FILE--
<?php
namespace RmTraitRecompose;

trait T1 { function t1a() {} function t1b() { static $n = 0; return ++$n; } private function t1p() {} }
trait Outer { use T1; function o() {} }
class P1 { use T1 { t1a as al; t1b as protected bl; } function p() {} }
class P2 extends P1 { use T1; function q() {} }
class P3 extends P2 { function r() {} }
class P4 extends P1 { use Outer; }
class P5 extends P1 { }
abstract class A1 { use T1; }
class A2 extends A1 { use T1 { t1a as public; } }

function short($n) { return substr($n, strlen(__NAMESPACE__) + 1); }
foreach (['P1', 'P2', 'P3', 'P4', 'P5', 'A2', 'Outer'] as $c) {
    $c = __NAMESPACE__ . '\\' . $c;
    $o = [];
    foreach ((new \ReflectionClass($c))->getMethods() as $m) {
        $o[] = short($m->class) . '::' . $m->name . '/' . short($m->getDeclaringClass()->name);
    }
    echo short($c), ': ', implode(' ', $o), "\n";
    $o = [];
    foreach (get_class_methods($c) as $n) {
        $o[] = $n . '/' . short((new \ReflectionMethod($c, $n))->class);
    }
    echo '  ', implode(' ', $o), "\n";
}
foreach ([['P2', 't1a'], ['P3', 'al'], ['P4', 't1b']] as [$c, $n]) {
    echo strtok((string) new \ReflectionMethod(__NAMESPACE__ . '\\' . $c, $n), "\n"), "\n";
}
--EXPECT--
P1: P1::p/P1 P1::al/P1 P1::t1a/P1 P1::bl/P1 P1::t1b/P1 P1::t1p/P1
  p/P1 al/P1 t1a/P1 t1b/P1
P2: P2::q/P2 P2::t1a/P2 P2::t1b/P2 P2::t1p/P2 P1::p/P1 P1::al/P1 P1::bl/P1
  q/P2 t1a/P2 t1b/P2 p/P1 al/P1
P3: P3::r/P3 P2::q/P2 P2::t1a/P2 P2::t1b/P2 P1::p/P1 P1::al/P1 P1::bl/P1
  r/P3 q/P2 t1a/P2 t1b/P2 p/P1 al/P1
P4: P4::o/P4 P4::t1a/P4 P4::t1b/P4 P4::t1p/P4 P1::p/P1 P1::al/P1 P1::bl/P1
  o/P4 t1a/P4 t1b/P4 p/P1 al/P1
P5: P1::p/P1 P1::al/P1 P1::t1a/P1 P1::bl/P1 P1::t1b/P1
  p/P1 al/P1 t1a/P1 t1b/P1
A2: A2::t1a/A2 A2::t1b/A2 A2::t1p/A2
  t1a/A2 t1b/A2
Outer: Outer::o/Outer Outer::t1a/Outer Outer::t1b/Outer Outer::t1p/Outer
  o/Outer t1a/Outer t1b/Outer
Method [ <user, overwrites RmTraitRecompose\P1, prototype RmTraitRecompose\P1> public method t1a ] {
Method [ <user, inherits RmTraitRecompose\P1> public method al ] {
Method [ <user, overwrites RmTraitRecompose\P1, prototype RmTraitRecompose\P1> public method t1b ] {
