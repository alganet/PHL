--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A static trait method aliased onto a requirement's name is named by the alias
--DESCRIPTION--
The static-ness screen names the method by the name it holds in the class.
--FILE--
<?php
trait TraAsT {
    abstract function g(int $a);
}
trait TraAsU {
    static function h(int $a) {}
}
class TraAsC {
    use TraAsT, TraAsU { h as g; }
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Cannot make non static method TraAsT::g() static in class TraAsC in %s on line 6%A
