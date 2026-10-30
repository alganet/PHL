--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A constant named function read by self:: is no closure to the constant-expression scans
--FILE--
<?php
class C {
    const function = 3;
    const D = self::function;
    public function f() { return self::D; }
}
echo C::D, " ", (new C)->f(), "\n";
enum E: int {
    case A = 1;
    const function = 4;
    const F = self::function;
    public function g() { return self::F; }
}
echo E::F, " ", E::A->g(), "\n";
?>
--EXPECT--
3 3
4 4
