--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An abstract class must still implement a private abstract method it composes
--DESCRIPTION--
Nothing below the class can implement a private method, so php asks for it in
the class that holds it, and says "must implement" since the class already is
abstract. A trait's own private requirement and one an "as private" rule made
are both asked for; the public requirement beside them is not.
--FILE--
<?php
trait AcpaT {
    abstract private function f();
    abstract public function g();
    abstract public function h();
}
abstract class AcpaA {
    use AcpaT { g as private k; }
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Class AcpaA must implement 2 abstract methods (AcpaA::f, AcpaA::k) in %s on line 7%A
