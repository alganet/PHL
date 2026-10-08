--TEST--
Each class composing a trait counts its own static variables
--FILE--
<?php
// php copies a trait's method into every class that uses it: each composing
// class has its own static variables, and a subclass shares its parent's.
trait TrStatT {
    function h() { static $n = 0; return ++$n; }
    static function s() { static $m = 10; return ++$m; }
    private function p() { static $q = 0; return ++$q; }
    function viaP() { return $this->p(); }
}
class TrStatA { use TrStatT; }
class TrStatB { use TrStatT; }
class TrStatD extends TrStatA {}
class TrStatE extends TrStatA { use TrStatT; }
echo "h: ", (new TrStatA)->h(), (new TrStatA)->h(), (new TrStatB)->h(), (new TrStatD)->h(), (new TrStatE)->h(), "\n";
echo "s: ", TrStatA::s(), " ", TrStatB::s(), " ", TrStatD::s(), " ", TrStatE::s(), "\n";
echo "p: ", (new TrStatA)->viaP(), (new TrStatB)->viaP(), (new TrStatA)->viaP(), "\n";

trait TrStatU { use TrStatT; }
class TrStatF { use TrStatU; }
class TrStatG { use TrStatU, TrStatT; }
echo "nested: ", (new TrStatF)->h(), (new TrStatG)->h(), (new TrStatF)->h(), "\n";

trait TrStatV { function h() { static $n = 100; return ++$n; } }
class TrStatH { use TrStatT, TrStatV { TrStatV::h insteadof TrStatT; TrStatT::h as protected th; } function th2() { return $this->th(); } }
echo "insteadof: ", (new TrStatH)->h(), (new TrStatH)->th2(), (new TrStatH)->th2(), (new TrStatA)->h(), "\n";

class TrStatI { use TrStatT { h as protected; } function h2() { return $this->h(); } }
echo "vis: ", (new TrStatI)->h2(), (new TrStatI)->h2(), (new TrStatB)->h(), "\n";

$o = new class { use TrStatT; };
echo "anon: ", $o->h(), $o->h(), "\n";

enum TrStatEn { case X; use TrStatT; }
echo "enum: ", TrStatEn::X->h(), TrStatEn::X->h(), "\n";

echo "reflect: ";
var_dump((new ReflectionMethod('TrStatA', 'h'))->getStaticVariables(), (new ReflectionMethod('TrStatF', 'h'))->getStaticVariables());
echo "decl: ", (new ReflectionMethod('TrStatB', 'h'))->getDeclaringClass()->name, "\n";
trait TrStatW { function t() { static $c = 0; $c++; return __CLASS__ . $c . (new Exception)->getTrace()[0]['class']; } function tr() { return $this->t(); } }
class TrStatJ { use TrStatW; } class TrStatK { use TrStatW; }
echo (new TrStatJ)->tr(), " ", (new TrStatK)->tr(), " ", (new TrStatJ)->tr(), "\n";
--EXPECT--
h: 12131
s: 11 11 12 11
p: 112
nested: 112
insteadof: 101124
vis: 122
anon: 12
enum: 12
reflect: array(1) {
  ["n"]=>
  int(4)
}
array(1) {
  ["n"]=>
  int(2)
}
decl: TrStatB
TrStatJ1TrStatJ TrStatK1TrStatK TrStatJ2TrStatJ
