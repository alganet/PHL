--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait's abstract method is checked against another trait's, in either order
--DESCRIPTION--
php binds every concrete trait method first, so the later trait in the list still answers the earlier requirement.
--FILE--
<?php
trait TrtA {
    abstract function f(int $a);
}
trait TrtB {
    function f(string $a) {}
}
class TrtC {
    use TrtA, TrtB;
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Declaration of TrtC::f(string $a) must be compatible with TrtA::f(int $a) in %s on line 6%A
