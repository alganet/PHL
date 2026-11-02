--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ReflectionParameter::getClass() answers the one class a union with builtin types holds
--FILE--
<?php
class A {}
class B {}
interface I {}
interface J {}
class C extends A {
    function m(self|array $x, parent|int $y) {}
}
function f(
    Traversable|array $a, A|B $b, ?A $c, A|null $d, int|string $e,
    I&J $g, (I&J)|A $h, A|false $i, $k = null, iterable $l = [], Missing|int $m = 0,
) {}
$params = array_merge(
    (new ReflectionFunction('f'))->getParameters(),
    (new ReflectionMethod('C', 'm'))->getParameters(),
);
foreach ($params as $p) {
    try {
        $c = @$p->getClass();
        echo $p->getName(), ': ', $c ? $c->getName() : 'null', "\n";
    } catch (ReflectionException $e) {
        echo $p->getName(), ': ', $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
a: Traversable
b: null
c: A
d: A
e: null
g: null
h: null
i: A
k: null
l: Traversable
m: Class "Missing" does not exist
x: C
y: A
