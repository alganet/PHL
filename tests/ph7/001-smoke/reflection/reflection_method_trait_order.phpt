--TEST--
ReflectionClass::getMethods() lists a level's trait methods in the trait's order, each after its aliases
--FILE--
<?php
namespace RmTraitOrder;

function show($c) {
    $o = [];
    foreach ((new \ReflectionClass($c))->getMethods() as $m) {
        $o[] = substr($m->class, strlen(__NAMESPACE__) + 1) . '::' . $m->name;
    }
    echo substr($c, strlen(__NAMESPACE__) + 1), ': ', implode(' ', $o), "\n";
    echo '  ', implode(' ', get_class_methods($c)), "\n";
}

trait T { function h(){} function z(){} function b(){} }
trait U { function u1(){} }
class P { function pm(){} }
class C extends P { use T, U { h as hh; z as protected zz; } function own(){} function a2(){} }
class D { use T; }

trait A { function a1(){} function a2(){} static function as1(){} abstract function ab(); }
trait B { use A; function b1(){} function a1(){} }
trait X { function m(){} function n(){} }
trait Y { function m(){} function y(){} }
class Base { use X { n as nn; } function base1(){} }
class K extends Base { use B { b1 as protected bb; a2 as a22; } function ab(){} function k1(){} }
class Z { use X, Y { X::m insteadof Y; Y::m as ym; } function z(){} }
abstract class Ab { use A; private function p(){} }

trait T1 { function t1a(){} function t1b(){} }
trait T2 { use T1 { t1b as t1bb; } function t2a(){} }
trait T3 { function t3a(){} use T2; function t3b(){} }
class C3 { use T3 { t1a as x; t2a as y; } function c(){} }
interface I { function i(); }
class Q implements I { use T2; function i(){} }
enum E { use T1; case A; }

foreach (['C', 'D', 'T', 'Base', 'K', 'Z', 'Ab', 'B', 'T2', 'T3', 'C3', 'Q', 'E'] as $c) {
    show(__NAMESPACE__ . '\\' . $c);
}
$o = [];
foreach ((new \ReflectionClass(K::class))->getMethods(\ReflectionMethod::IS_STATIC | \ReflectionMethod::IS_PROTECTED) as $m) {
    $o[] = $m->name;
}
echo implode(' ', $o), "\n";
echo count((new \ReflectionObject(new K))->getMethods()), "\n";
--EXPECT--
C: C::own C::a2 C::hh C::h C::zz C::z C::b C::u1 P::pm
  own a2 hh h z b u1 pm
D: D::h D::z D::b
  h z b
T: T::h T::z T::b
  h z b
Base: Base::base1 Base::m Base::nn Base::n
  base1 m nn n
K: K::ab K::k1 K::bb K::b1 K::a1 K::a22 K::a2 K::as1 Base::base1 Base::m Base::nn Base::n
  ab k1 b1 a1 a22 a2 as1 base1 m nn n
Z: Z::z Z::m Z::n Z::ym Z::y
  z m n ym y
Ab: Ab::p Ab::a1 Ab::a2 Ab::as1 Ab::ab
  a1 a2 as1 ab
B: B::b1 B::a1 B::a2 B::as1 B::ab
  b1 a1 a2 as1 ab
T2: T2::t2a T2::t1a T2::t1bb T2::t1b
  t2a t1a t1bb t1b
T3: T3::t3a T3::t3b T3::t2a T3::t1a T3::t1bb T3::t1b
  t3a t3b t2a t1a t1bb t1b
C3: C3::c C3::t3a C3::t3b C3::y C3::t2a C3::x C3::t1a C3::t1bb C3::t1b
  c t3a t3b y t2a x t1a t1bb t1b
Q: Q::i Q::t2a Q::t1a Q::t1bb Q::t1b
  i t2a t1a t1bb t1b
E: E::cases E::t1a E::t1b
  cases t1a t1b
bb as1
12
