--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An anonymous class pays for no empty tables, and no second copy of its name
--DESCRIPTION--
Every eval() of `new class {}` mints a new class, in php too (~1.2 KB each).
Here each one cost ~2.4 KB: a hash table allocated its sixteen buckets when it
was initialized, and a class initializes four (methods, properties, constants,
subclasses) that an empty class never fills; and the synthesized name was
copied once for the expression and kept after the class, its literal and its
argument map had each taken their own. Buckets now come with the first entry,
which also takes ~40 bytes off every object without properties, and the
expression's copy is freed. Tables that never held an entry must still answer
every question, and take their first entry.
--FILE--
<?php
/* every eval() of `new class {}` mints a new class; what one costs */
for ($i = 0; $i < 200; $i++) { eval('$o = new class {};'); }
$m0 = memory_get_usage();
for ($i = 0; $i < 2000; $i++) { eval('$o = new class {};'); }
$per = (memory_get_usage() - $m0) / 2000;
echo 'anonymous class: ', $per < 2000 ? 'under 2000 bytes' : "$per bytes", "\n";

/* tables that never had an entry answer every question */
class Nothing {}
interface Bare {}
$n = new Nothing;
$s = new stdClass;
var_dump(method_exists($n, 'f'), property_exists($n, 'p'), defined('Nothing::K'),
    get_class_methods($n), get_object_vars($s), (array)$s,
    (new ReflectionClass('Nothing'))->getConstants(),
    (new ReflectionClass('Bare'))->getMethods(),
    is_subclass_of($n, 'Bare'), $n instanceof Bare, isset($s->x), isset($n->x));
unset($s->x, $n->x);
foreach ($s as $k => $v) { echo "never\n"; }
try { Nothing::$p; } catch (Error $e) { echo $e->getMessage(), "\n"; }
try { Nothing::K; } catch (Error $e) { echo $e->getMessage(), "\n"; }
try { $n->f(); } catch (Error $e) { echo $e->getMessage(), "\n"; }
try { Nothing::g(); } catch (Error $e) { echo $e->getMessage(), "\n"; }
/* ...and the first entry still lands */
$s->x = 1;
var_dump($s);
unset($s->x);
var_dump($s, clone $s == $s);
$a = new class { const K = 1; public $p = 2; function f() { return 3; } };
var_dump($a::K, $a->p, $a->f(), str_contains(get_class($a), "class@anonymous"));
--EXPECT--
anonymous class: under 2000 bytes
bool(false)
bool(false)
bool(false)
array(0) {
}
array(0) {
}
array(0) {
}
array(0) {
}
array(0) {
}
bool(false)
bool(false)
bool(false)
bool(false)
Access to undeclared static property Nothing::$p
Undefined constant Nothing::K
Call to undefined method Nothing::f()
Call to undefined method Nothing::g()
object(stdClass)#3 (1) {
  ["x"]=>
  int(1)
}
object(stdClass)#3 (0) {
}
bool(true)
int(1)
int(2)
int(3)
bool(true)
