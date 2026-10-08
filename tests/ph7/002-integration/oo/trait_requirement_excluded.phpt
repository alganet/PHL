--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait's abstract method excluded by insteadof is still checked
--DESCRIPTION--
php drops the exclusions once the concrete methods are bound, before it binds the requirements.
--FILE--
<?php
trait TreT {
    abstract function f(int $a);
}
trait TreU {
    abstract function f(string $a);
}
class TreC {
    use TreT, TreU { TreT::f insteadof TreU; }
    function f(int $a) {}
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Declaration of TreC::f(int $a) must be compatible with TreU::f(string $a) in %s on line 10%A
