--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A float property's default naming an engine constant is converted at compile time
--DESCRIPTION--
php's compiler folds the engine's own constants, so `float $a = PHP_INT_MAX`
is a folded int default, stored converted to float before the class is
ever used. Inside a namespace only a fully qualified name can be one of those.
--FILE--
<?php
namespace {
class A {
    public float $a = PHP_INT_MAX;
    public float $b = \PHP_INT_MAX;
    public float $c = 5;
    public float $d = PHP_INT_SIZE * 2;
    public ?float $e = E_ALL;
    public float|int $f = PHP_INT_SIZE;
    public static float $s = PHP_INT_SIZE;
}
$r = new ReflectionClass('A');
foreach ($r->getProperties() as $p) { echo $p->getName(), ': '; var_dump($p->getDefaultValue()); }
echo $r->getProperty('a'), "\n";
}
namespace N {
class A { public float $a = PHP_INT_SIZE; public float $b = \PHP_INT_SIZE; }
$r = new \ReflectionClass('N\A');
foreach ($r->getProperties() as $p) { echo 'N ', $p->getName(), ': '; var_dump($p->getDefaultValue()); }
}
--EXPECT--
a: float(9.223372036854776E+18)
b: float(9.223372036854776E+18)
c: float(5)
d: float(16)
e: float(30719)
f: int(8)
s: float(8)
Property [ public float $a = 9.2233720368548E+18 ]

N a: int(8)
N b: float(8)
