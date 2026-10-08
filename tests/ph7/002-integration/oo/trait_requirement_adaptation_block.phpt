--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait's abstract method under an adaptation block is checked against the class's own
--DESCRIPTION--
The block names another method; the requirement is judged all the same.
--FILE--
<?php
trait TrbT {
    abstract function f(int $a);
    function h() {}
}
class TrbC {
    use TrbT { h as g; }
    function f(string $a) {}
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Declaration of TrbC::f(string $a) must be compatible with TrbT::f(int $a) in %s on line 8%A
