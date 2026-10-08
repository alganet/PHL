--TEST--
A trait alias is its own method: its frame name and its static variables
--FILE--
<?php
// A trait alias is a copy of the method under its new name: a frame in it is
// named by the alias, and its static variables are its own.
trait TraitAliasOwnT {
    function h() {
        static $n = 0;
        $n++;
        $t = (new Exception)->getTrace();
        echo __FUNCTION__, " ", __METHOD__, " frame=", $t[0]['function'], " n=$n\n";
    }
    static function s() { static $k = 0; return ++$k . ':' . debug_backtrace()[0]['function']; }
    private function p() { echo "p frame=", debug_backtrace()[0]['function'], "\n"; }
}
trait TraitAliasOwnU { use TraitAliasOwnT { h as hu; } }
class TraitAliasOwnC {
    use TraitAliasOwnT { h as g; s as ss; p as public pp; h as protected hp; }
    function viaHp() { $this->hp(); }
}
class TraitAliasOwnD extends TraitAliasOwnC {}
class TraitAliasOwnE { use TraitAliasOwnU; }
$c = new TraitAliasOwnC;
$c->g(); $c->h(); $c->g(); $c->viaHp();
echo TraitAliasOwnC::ss(), " ", TraitAliasOwnC::ss(), " ", TraitAliasOwnC::s(), " ", TraitAliasOwnD::ss(), "\n";
$c->pp();
(new TraitAliasOwnD)->g();
Closure::fromCallable([$c, 'g'])();
call_user_func([$c, 'g']);
(new TraitAliasOwnE)->hu();
var_dump((new ReflectionMethod('TraitAliasOwnC', 'g'))->getStaticVariables());
var_dump((new ReflectionMethod('TraitAliasOwnC', 'h'))->getStaticVariables());
echo implode(',', get_class_methods('TraitAliasOwnC')), "\n";
function trait_alias_own_throw() { throw new Exception; }
trait TraitAliasOwnV { function boom() { trait_alias_own_throw(); } }
class TraitAliasOwnW { use TraitAliasOwnV { boom as kaboom; } }
try {
    (new TraitAliasOwnW)->kaboom();
} catch (Exception $e) {
    $t = $e->getTrace();
    echo $t[1]['class'], $t[1]['type'], $t[1]['function'], "\n";
}
--EXPECT--
h TraitAliasOwnT::h frame=g n=1
h TraitAliasOwnT::h frame=h n=1
h TraitAliasOwnT::h frame=g n=2
h TraitAliasOwnT::h frame=hp n=1
1:ss 2:ss 1:s 3:ss
p frame=pp
h TraitAliasOwnT::h frame=g n=3
h TraitAliasOwnT::h frame=g n=4
h TraitAliasOwnT::h frame=g n=5
h TraitAliasOwnT::h frame=hu n=1
array(1) {
  ["n"]=>
  int(5)
}
array(1) {
  ["n"]=>
  int(1)
}
viaHp,g,h,ss,s,pp
TraitAliasOwnW->kaboom
