--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait's abstract method aliased to a name nothing implements leaves the class abstract
--DESCRIPTION--
Each alias is listed ahead of the requirement's own name.
--FILE--
<?php
trait TruT {
    abstract function f();
    abstract function h();
}
class TruC {
    use TruT { f as g; h as k; }
    function f() {}
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Class TruC contains 3 abstract methods and must therefore be declared abstract or implement the remaining methods (TruC::g, TruC::k, TruC::h) in %s on line 6%A
