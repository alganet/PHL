--TEST--
A set hook result the property type refuses stops the assigning statement
--FILE--
<?php
// A `set => expr` hook whose result the property's type refuses throws a
// TypeError; the statement holding the assignment must stop there, through
// every door that writes the property.
class C { public ?int $p = null { set => $value === 7 ? "bad" : $value; } }
$c = new C;
foreach ([
 'store' => function($c){ $c->p = 7; echo "after\n"; },
 'expr' => function($c){ echo ($c->p = 7), "after\n"; },
 'add' => function($c){ $c->p = 3; $c->p += 4; echo "after\n"; },
 'inc' => function($c){ $c->p = 6; $c->p++; echo "after\n"; },
 'preinc' => function($c){ $c->p = 6; echo ++$c->p, "after\n"; },
 'nullc' => function($c){ $c->p = null; $c->p ??= 7; echo "after\n"; },
 'finally' => function($c){ try { $c->p = 7; echo "after\n"; } finally { echo "fin\n"; } echo "afterfin\n"; },
 'chain' => function($c){ $x = $c->p = 7; echo "after $x\n"; },
 'arg' => function($c){ var_dump($c->p = 7); echo "after\n"; },
] as $k => $f) {
    try { $f($c); echo "ret\n"; } catch (TypeError $e) { echo "$k: ", $e->getMessage(), "\n"; }
    var_dump($c->p);
}

// The same through a parent's set hook: the child's arrow hook returns the
// parent call's null, which the int property refuses.
class P { public int $p = 1 { set { echo "P set $value\n"; $this->p = $value; } } }
class D extends P { public int $p { set => parent::$p::set($value); } }
$d = new D;
try { $d->p = 5; echo "after\n"; } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
var_dump($d->p);
echo "done\n";
--EXPECT--
store: Cannot assign string to property C::$p of type ?int
NULL
expr: Cannot assign string to property C::$p of type ?int
NULL
add: Cannot assign string to property C::$p of type ?int
int(3)
inc: Cannot assign string to property C::$p of type ?int
int(6)
preinc: Cannot assign string to property C::$p of type ?int
int(6)
nullc: Cannot assign string to property C::$p of type ?int
NULL
fin
finally: Cannot assign string to property C::$p of type ?int
NULL
chain: Cannot assign string to property C::$p of type ?int
NULL
arg: Cannot assign string to property C::$p of type ?int
NULL
P set 5
Cannot assign null to property D::$p of type int
int(5)
done
