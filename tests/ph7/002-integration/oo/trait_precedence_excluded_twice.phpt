--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait's method excluded by two insteadof rules is refused
--DESCRIPTION--
The second rule may sit in another use statement.
--FILE--
<?php
trait TpeA { function f() {} }
trait TpeB { function f() {} }
trait TpeD { function f() {} }
class TpeC {
    use TpeA, TpeB { TpeA::f insteadof TpeB; }
    use TpeD { TpeD::f insteadof TpeB; }
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Failed to evaluate a trait precedence (f). Method of trait TpeB was defined to be excluded multiple times in %s on line 5%A
