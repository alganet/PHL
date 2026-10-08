--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait's abstract method is checked under each alias an adaptation gives it
--DESCRIPTION--
The requirement is judged under its own name too, and an alias's sentence still names the trait's method.
--FILE--
<?php
trait TraT {
    abstract function f(int $a);
}
class TraC {
    use TraT { f as g; }
    function f(int $a) {}
    function g(string $a) {}
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Declaration of TraC::g(string $a) must be compatible with TraT::f(int $a) in %s on line 8%A
