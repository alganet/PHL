--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group keeps its own tokens, not a token set's opening capacity
--DESCRIPTION--
An attribute group is compiled from its own token set, which lives as long as
the program (its arguments are evaluated lazily, at ReflectionAttribute time).
The set kept the capacity it opened with (~280 bytes for a one-token `#[A]`),
so each eval() of an attributed closure cost ~400 bytes to php's ~260. It
is shrunk to the tokens it holds, before anything points into it. The groups
must still read back whole, arguments and all.
--FILE--
<?php
/* each eval() of an attributed closure compiles its group again, and keeps it */
for ($i = 0; $i < 200; $i++) { eval('$f = #[A] function() {};'); }
$m0 = memory_get_usage();
for ($i = 0; $i < 4000; $i++) { eval('$f = #[A] function() {};'); }
$per = (memory_get_usage() - $m0) / 4000;
echo 'attributed closure: ', $per < 330 ? 'under 330 bytes' : "$per bytes", "\n";
#[Attribute(Attribute::TARGET_ALL | Attribute::IS_REPEATABLE)]
class A { function __construct(public $v = null, public $w = null) {} }
#[A(1, w: [2, 3]), A("x" . "y"), A(PHP_INT_MAX, new A(5))]
class C {
    #[A(name: 'p')] public $p;
    #[A] #[A(2)] function m(#[A(['k' => 1])] $x) {}
    #[A(self::K)] const K = 7;
}
foreach ((new ReflectionClass('C'))->getAttributes() as $a) { var_dump($a->getName(), $a->getArguments(), $a->newInstance()->v); }
var_dump((new ReflectionProperty('C', 'p'))->getAttributes()[0]->getArguments());
var_dump(count((new ReflectionMethod('C', 'm'))->getAttributes()));
var_dump((new ReflectionParameter(['C', 'm'], 0))->getAttributes()[0]->getArguments());
var_dump((new ReflectionClassConstant('C', 'K'))->getAttributes()[0]->newInstance()->v);
for ($i = 0; $i < 3; $i++) { $f = eval('return #[A(3, "z")] fn() => 1;'); var_dump((new ReflectionFunction($f))->getAttributes()[0]->getArguments()); }
--EXPECT--
attributed closure: under 330 bytes
string(1) "A"
array(2) {
  [0]=>
  int(1)
  ["w"]=>
  array(2) {
    [0]=>
    int(2)
    [1]=>
    int(3)
  }
}
int(1)
string(1) "A"
array(1) {
  [0]=>
  string(2) "xy"
}
string(2) "xy"
string(1) "A"
array(2) {
  [0]=>
  int(9223372036854775807)
  [1]=>
  object(A)#1 (2) {
    ["v"]=>
    int(5)
    ["w"]=>
    NULL
  }
}
int(9223372036854775807)
array(1) {
  ["name"]=>
  string(1) "p"
}
int(2)
array(1) {
  [0]=>
  array(1) {
    ["k"]=>
    int(1)
  }
}
int(7)
array(2) {
  [0]=>
  int(3)
  [1]=>
  string(1) "z"
}
array(2) {
  [0]=>
  int(3)
  [1]=>
  string(1) "z"
}
array(2) {
  [0]=>
  int(3)
  [1]=>
  string(1) "z"
}
