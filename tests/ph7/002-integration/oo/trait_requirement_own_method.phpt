--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait's abstract method is checked against the class's own
--DESCRIPTION--
The access level is not part of it: an abstract public requirement takes a private method.
--FILE--
<?php
trait TrmT {
    abstract public function f(int $a);
    abstract function g(int $a);
}
class TrmC {
    use TrmT;
    private function f(int $a) {}
    function g(string $a) {}
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Declaration of TrmC::g(string $a) must be compatible with TrmT::g(int $a) in %s on line 9%A
