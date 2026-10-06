--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A property hook's ReflectionMethod is named $p::get and runs over the backing store
--FILE--
<?php
// php has no method for a hook: its reflector is named `$p::get`, and the
// hook it runs -- through invoke(), invokeArgs() or getClosure() -- reads
// and writes $this->p as the backing store, exactly as the engine's own
// dispatch does, instead of running the hook again.
class A {
    public int $p = 10 {
        get => $this->p * 10;
        set(int $v) { $this->p = $v + 1; }
    }
    public int $q { get => 5; }
}
class B extends A {
    public int $p = 4 {
        get => parent::$p::get() + 1;
    }
}
$o = new A;
$rp = new ReflectionProperty(A::class, 'p');
$g = $rp->getHook(PropertyHookType::Get);
$s = $rp->getHook(PropertyHookType::Set);
var_dump($g->getName(), $g->name, $g->class, $g->getShortName(), $s->getName());
var_dump(array_map(fn($m) => $m->name, $rp->getHooks()));
var_dump($g->invoke($o), ($g->getClosure($o))());
$s->invoke($o, 5);
var_dump($rp->getRawValue($o), $o->p);
($s->getClosure($o))(7);
var_dump($rp->getRawValue($o));
$s->invokeArgs($o, [8]);
var_dump($rp->getRawValue($o));
var_dump((new ReflectionFunction($g->getClosure($o)))->getName());
echo $g;

echo "-- inherited --\n";
$b = new B;
$rb = new ReflectionProperty(B::class, 'p');
$bg = $rb->getHook(PropertyHookType::Get);
$bs = $rb->getHook(PropertyHookType::Set);
var_dump($bg->name, $bg->class, $bs->name, $bs->class);
echo $bg, $bs;
var_dump($bg->invoke($b), $bg->hasPrototype());
var_dump($bg->getPrototype()->name, $bg->getPrototype()->class);
foreach ($bs->getParameters() as $prm) {
    var_dump($prm->getName(), $prm->getDeclaringFunction()->getName(), $prm->getDeclaringClass()->name);
}
$bs->invoke($b, 3);
var_dump($b->p);

echo "-- untyped --\n";
class C { public $x { get { return $this->x ?? 'raw-null'; } set { $this->x = strtoupper($value); } } }
$c = new C;
$rc = new ReflectionProperty('C', 'x');
var_dump($rc->getHook(PropertyHookType::Get)->invoke($c));
$rc->getHook(PropertyHookType::Set)->invokeArgs($c, ['zz']);
var_dump($c->x);
$h = (new ReflectionProperty(A::class, 'q'))->getHook(PropertyHookType::Get);
var_dump($h->name, $h->invoke(new A));

echo "-- hidden names --\n";
foreach ([
    fn() => new ReflectionParameter(['A', '__phl_hook_set_p'], 0),
    fn() => new ReflectionMethod('A', '$p::get'),
    fn() => new ReflectionMethod('A', '__phl_hook_get_p'),
] as $f) {
    try { $f(); echo "built\n"; } catch (ReflectionException $e) { echo $e->getMessage(), "\n"; }
}
--EXPECTF--
string(7) "$p::get"
string(7) "$p::get"
string(1) "A"
string(7) "$p::get"
string(7) "$p::set"
array(2) {
  ["get"]=>
  string(7) "$p::get"
  ["set"]=>
  string(7) "$p::set"
}
int(100)
int(100)
int(6)
int(60)
int(8)
int(9)
string(7) "$p::get"
Method [ <user> public method $p::get ] {
  @@ %s 8 - 8

  - Parameters [0] {
  }
  - Return [ int ]
}
-- inherited --
string(7) "$p::get"
string(1) "B"
string(7) "$p::set"
string(1) "A"
Method [ <user, prototype A> public method $p::get ] {
  @@ %s 15 - 15

  - Parameters [0] {
  }
  - Return [ int ]
}
Method [ <user> public method $p::set ] {
  @@ %s 9 - 9

  - Parameters [1] {
    Parameter #0 [ <required> int $v ]
  }
  - Return [ void ]
}
int(41)
bool(true)
string(7) "$p::get"
string(1) "A"
string(1) "v"
string(7) "$p::set"
string(1) "A"
int(41)
-- untyped --
string(8) "raw-null"
string(2) "ZZ"
string(7) "$q::get"
int(5)
-- hidden names --
Method A::__phl_hook_set_p() does not exist
Method A::$p::get() does not exist
Method A::__phl_hook_get_p() does not exist
