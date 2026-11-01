--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Resetting an object as lazy reaches only the reflected class properties
--FILE--
<?php
#[AllowDynamicProperties]
class A {
    public $a;
    private $secret = 'A default';
    public function secret() { return $this->secret; }
    public function setSecret($v) { $this->secret = $v; }
}
#[AllowDynamicProperties]
class B extends A {
    public $b;
    private $secret = 'B own';
}
class C extends A {
    public $a = 'C default';
    public $c;
}
final class F {
    public readonly int $kept;
    public int $plain;
    public function __construct() { $this->kept = 1; $this->plain = 1; }
}
class NotFinal {
    public readonly int $reset;
    public function __construct() { $this->reset = 1; }
}
$ra = new ReflectionClass(A::class);

echo "# through the parent\n";
$o = new B();
$o->a = 1; $o->b = 2; $o->setSecret('set'); $o->dyn = 'dynamic';
$ra->resetAsLazyGhost($o, function ($o) { echo "init\n"; });
var_dump($ra->isUninitializedLazyObject($o));
var_dump($o->b);
var_dump($ra->isUninitializedLazyObject($o));
var_dump($o->a, $o->secret(), $o->dyn ?? 'gone');

echo "# a redeclared property\n";
$o = new C();
$o->a = 1; $o->c = 3;
$ra->resetAsLazyGhost($o, function ($o) { echo "init\n"; });
var_dump($o->c);
var_dump($o->a);

echo "# readonly\n";
$f = new F();
(new ReflectionClass(F::class))->resetAsLazyGhost($f, function ($o) { echo "init\n"; });
var_dump($f->kept);
var_dump($f->plain ?? 'unset');
$n = new NotFinal();
(new ReflectionClass(NotFinal::class))->resetAsLazyGhost($n, function ($o) { echo "init\n"; });
var_dump($n);
--EXPECT--
# through the parent
bool(true)
int(2)
bool(true)
init
NULL
string(9) "A default"
string(4) "gone"
# a redeclared property
int(3)
init
string(9) "C default"
# readonly
int(1)
init
string(5) "unset"
lazy ghost object(NotFinal)#5 (0) {
  ["reset"]=>
  uninitialized(int)
}
