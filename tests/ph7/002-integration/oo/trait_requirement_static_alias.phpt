--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A static trait requirement is checked under its own name after its alias
--DESCRIPTION--
The alias is answered by a static method; the requirement's own name is not.
--FILE--
<?php
trait TrsT {
    abstract static function f(int $a);
}
class TrsC {
    use TrsT { f as g; }
    function f(int $a) {}
    static function g(int $a) {}
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Cannot make static method TrsT::f() non static in class TrsC in %s on line 7%A
