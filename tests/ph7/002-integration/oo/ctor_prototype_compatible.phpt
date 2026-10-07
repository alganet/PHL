--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Compatible constructor overrides under an abstract prototype
--DESCRIPTION--
The root abstract constructor is the prototype, so a restatement between them does not tighten it; widened overrides compile and run.
--FILE--
<?php
abstract class CpoA {
    abstract function __construct(int $a);
}
abstract class CpoA2 extends CpoA {
    abstract function __construct(int $a, $b = 1);
}
class CpoB extends CpoA2 {
    function __construct(int $a, $b = 1) { echo "B\n"; }
}
class CpoC extends CpoB {
    function __construct(int $a) { echo "C $a\n"; }
}
class CpoD extends CpoC {
    function __construct(int|string $a, ...$rest) { echo "D $a\n"; }
}
class CpoE extends CpoA2 {
    function __construct(int $a) { echo "E $a\n"; }
}
new CpoC(1);
new CpoD("x", 2);
new CpoE(3);
var_dump((new ReflectionMethod("CpoD", "__construct"))->getPrototype()->class);
?>
--EXPECT--
C 1
D x
E 3
string(4) "CpoA"
