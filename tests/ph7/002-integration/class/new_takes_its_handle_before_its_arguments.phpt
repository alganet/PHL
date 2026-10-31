--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A new expression's object takes its handle before its arguments run
--FILE--
<?php
class A { function __construct(public $x = null, public $y = null) {} }
class B { function __construct(public $z = null) {} }
abstract class Ab {}

echo "nested:\n";
var_dump(new A(new B, new B(new A)));

echo "a function's object:\n";
function f() { return new B; }
$a = new A(f());
var_dump(spl_object_id($a), spl_object_id($a->x));

echo "unpacked and named arguments:\n";
$r = new A(...[new B, new B]);
var_dump(spl_object_id($r), spl_object_id($r->x), spl_object_id($r->y));
$s = new A(y: new B);
var_dump(spl_object_id($s), spl_object_id($s->y));

echo "anonymous classes:\n";
var_dump(new class(new B) { function __construct(public $b) {} });
var_dump(new A(new class(new A(1)) { function __construct(public $p) {} }, new class {}));

echo "a generator suspended in the arguments:\n";
function g() { $x = new A(yield 1, new B); var_dump(spl_object_id($x), spl_object_id($x->y)); }
$gen = g();
$gen->current();
$q = new B(new A);
$gen->send(new B);
var_dump(spl_object_id($q), spl_object_id($q->z));

echo "a refused new takes nothing:\n";
try { new Ab(new B); } catch (Error $e) { echo $e->getMessage(), "\n"; }
var_dump(spl_object_id(new B));

echo "an abandoned new gives its handle back:\n";
unset($e);
$k = spl_object_id(new B);
try { new A(new B, throw new Exception('x')); } catch (Exception $e) {}
var_dump(spl_object_id(new B) === $k);
--EXPECT--
nested:
object(A)#1 (2) {
  ["x"]=>
  object(B)#2 (1) {
    ["z"]=>
    NULL
  }
  ["y"]=>
  object(B)#3 (1) {
    ["z"]=>
    object(A)#4 (2) {
      ["x"]=>
      NULL
      ["y"]=>
      NULL
    }
  }
}
a function's object:
int(1)
int(3)
unpacked and named arguments:
int(4)
int(2)
int(5)
int(6)
int(7)
anonymous classes:
object(class@anonymous)#8 (1) {
  ["b"]=>
  object(B)#9 (1) {
    ["z"]=>
    NULL
  }
}
object(A)#8 (2) {
  ["x"]=>
  object(class@anonymous)#9 (1) {
    ["p"]=>
    object(A)#10 (2) {
      ["x"]=>
      int(1)
      ["y"]=>
      NULL
    }
  }
  ["y"]=>
  object(class@anonymous)#11 (0) {
  }
}
a generator suspended in the arguments:
int(11)
int(13)
int(9)
int(10)
a refused new takes nothing:
Cannot instantiate abstract class Ab
int(11)
an abandoned new gives its handle back:
bool(true)
