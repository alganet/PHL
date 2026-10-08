--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait's abstract method must keep the static-ness of the method answering it
--DESCRIPTION--

--FILE--
<?php
trait TrxT {
    abstract function f(int $a);
}
class TrxC {
    use TrxT;
    static function f(int $a) {}
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Cannot make non static method TrxT::f() static in class TrxC in %s on line 7%A
