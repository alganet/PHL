--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parameter default written as new C(...) exports as the expression, its arguments as written
--FILE--
<?php
class Foo { function __construct(...$a) {} }
const K = 3;
class Bar {
    const Z = 9;
    public function m(Foo $foo = new Foo(1, 2, 3), $b = new Foo(K, self::Z, [1, 'a' => 2]), $c = new Foo(x: 1), $d = new \Foo, $e = PHP_INT_MAX, $f = [1, 2], $g = 1 + 2, $h = 'a' . K, $i = null, $j = self::Z * 2, $k = -1, $l = M_PI, $n = [K => 1], $o = 0.5, $p = "q\n", $q = true ? 1 : 2, $r = Foo::class, $s = new Foo(new Foo())) {}
}
foreach ((new ReflectionMethod('Bar', 'm'))->getParameters() as $p) {
    echo $p, "\n";
}
--EXPECT--
Parameter #0 [ <optional> Foo $foo = new \Foo(1, 2, 3) ]
Parameter #1 [ <optional> $b = new \Foo(K, self::Z, [0 => 1, 'a' => 2]) ]
Parameter #2 [ <optional> $c = new \Foo(x: 1) ]
Parameter #3 [ <optional> $d = new \Foo() ]
Parameter #4 [ <optional> $e = PHP_INT_MAX ]
Parameter #5 [ <optional> $f = [1, 2] ]
Parameter #6 [ <optional> $g = 3 ]
Parameter #7 [ <optional> $h = 'a' . K ]
Parameter #8 [ <optional> $i = NULL ]
Parameter #9 [ <optional> $j = self::Z * 2 ]
Parameter #10 [ <optional> $k = -1 ]
Parameter #11 [ <optional> $l = M_PI ]
Parameter #12 [ <optional> $n = [K => 1] ]
Parameter #13 [ <optional> $o = 0.5 ]
Parameter #14 [ <optional> $p = 'q\n' ]
Parameter #15 [ <optional> $q = 1 ]
Parameter #16 [ <optional> $r = 'Foo' ]
Parameter #17 [ <optional> $s = new \Foo(new \Foo()) ]
