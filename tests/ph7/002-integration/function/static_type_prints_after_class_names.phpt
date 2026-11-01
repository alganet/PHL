--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
static prints after the class names of a type and in lower case
--FILE--
<?php
interface I {}
interface J {}
class Shapes {
    function a(): static|stdClass { return $this; }
    function b(): array|static|callable|ArrayObject { return []; }
    function c(): static|(I&J) { return $this; }
    function d(): Static|null|I { return null; }
    function e(): ?Static { return $this; }
    function f(): Static { return $this; }
    function g(): int|static|null { return null; }
    function bad(): static|stdClass { return 1; }
}
foreach (['a', 'b', 'c', 'd', 'e', 'f', 'g'] as $m) {
    echo $m, ': ', (new ReflectionMethod('Shapes', $m))->getReturnType(), "\n";
}
try {
    (new Shapes)->bad();
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
--EXPECT--
a: stdClass|static
b: ArrayObject|static|callable|array
c: (I&J)|static
d: I|static|null
e: ?static
f: static
g: static|int|null
Shapes::bad(): Return value must be of type stdClass|Shapes, int returned
