--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class declaring __toString may narrow a Stringable return to itself
--FILE--
<?php
class Foo {
    public function make(): Stringable { return new Bar; }
    public function self(): Stringable { return new Bar; }
}
class Bar extends Foo {
    public function make(): Bar { return $this; }
    public function self(): static { return $this; }
    public function __toString(): string { return "bar"; }
}
$b = new Bar;
echo $b->make(), " ", $b->self(), "\n";
var_dump($b instanceof Stringable);
--EXPECT--
bar bar
bool(true)
