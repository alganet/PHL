--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An instance method may not implement an abstract static one
--DESCRIPTION--
The static-ness screen covers an abstract parent too, and is worded the other way round.
--FILE--
<?php
abstract class MisA {
    abstract static function f();
}
class MisB extends MisA {
    function f($x) {}
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Cannot make static method MisA::f() non static in class MisB in %s on line 6%A
