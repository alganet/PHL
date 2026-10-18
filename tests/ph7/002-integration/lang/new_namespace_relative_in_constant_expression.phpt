--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
new namespace\Foo() is a constant expression: const, default, attribute argument and static
--FILE--
<?php
namespace NS\Sub;
class Foo { public function __construct(public int $n = 0) {} }
const C = new namespace\Foo(7);
class Bar {
    public function m(Foo $f = new namespace\Foo(3), $g = new namespace\Foo()) { return [$f->n, $g->n]; }
    public Foo $p;
    public function __construct() {}
}
#[\Attribute] class At { public function __construct(public $v) {} }
#[At(new namespace\Foo(5))] class Tagged {}
var_dump(C->n, (new Bar)->m());
var_dump((new \ReflectionClass(Tagged::class))->getAttributes()[0]->newInstance()->v->n);
static $s = new namespace\Foo(9);
var_dump($s->n);
echo (new \ReflectionMethod(Bar::class, "m"))->getParameters()[0], "\n";
--EXPECT--
int(7)
array(2) {
  [0]=>
  int(3)
  [1]=>
  int(0)
}
int(5)
int(9)
Parameter #0 [ <optional> NS\Sub\Foo $f = new \NS\Sub\Foo(3) ]
