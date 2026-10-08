--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Two traits' abstract methods are checked against each other
--DESCRIPTION--
The earlier requirement stands as the child, named after its trait, with self resolved against the class.
--FILE--
<?php
trait TrrA {
    abstract function f(self $a);
}
trait TrrB {
    abstract function f(int $a);
}
abstract class TrrC {
    use TrrA, TrrB;
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Declaration of TrrA::f(TrrC $a) must be compatible with TrrB::f(int $a) in %s on line 3%A
