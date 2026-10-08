--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait requirement's self names the composing class
--DESCRIPTION--
Both sides resolve self against the class that composes them, so these are compatible.
--FILE--
<?php
trait TrsT {
    abstract function f(self $a): static;
    abstract public function g(int $a);
}
trait TrsU {
    function f(self $a): static { return $this; }
}
class TrsC {
    use TrsT, TrsU;
    private function g(int|string $a, $b = 1) {}
}
var_dump((new TrsC)->f(new TrsC) instanceof TrsC);
?>
--EXPECT--
bool(true)
