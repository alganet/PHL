--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A static type with no called scope accepts no object
--FILE--
<?php
$unbound = function ($x): static {
    return $x;
};
try {
    var_dump($unbound(new stdClass));
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
class K {
    public function maker() {
        return function ($x): static { return $x; };
    }
}
echo get_class(((new K)->maker())(new K)), "\n";
$nullable = function (): ?static { return null; };
var_dump($nullable());
enum Own { case A; const static C = Own::A; }
var_dump(Own::C);
enum Other { case Foo; }
enum Holder { const static D = Other::Foo; }
try {
    var_dump(Holder::D);
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
--EXPECTF--
{closure:%s}(): Return value must be of type static, stdClass returned
K
NULL
enum(Own::A)
Cannot assign Other to class constant Holder::D of type static
