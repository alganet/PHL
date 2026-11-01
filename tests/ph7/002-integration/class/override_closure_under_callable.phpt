--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Closure is a subtype of callable for an override
--FILE--
<?php
class A {
    public function make(Closure $c): callable { return $c; }
    public function maybe(): ?callable { return null; }
    public function either(): callable|int { return 1; }
}
class B extends A {
    public function make(callable $c): Closure { return Closure::fromCallable($c); }
    public function maybe(): ?Closure { return fn() => 'maybe'; }
    public function either(): Closure|int { return 2; }
}
$b = new B;
var_dump(($b->make('strtoupper'))('ok'));
var_dump(($b->maybe())());
var_dump($b->either());
--EXPECT--
string(2) "OK"
string(5) "maybe"
int(2)
