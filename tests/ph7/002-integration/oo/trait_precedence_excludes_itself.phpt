--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An insteadof rule excluding its own trait is refused
--DESCRIPTION--
The exclusion list is read in order, so a later entry naming the winning trait is refused.
--FILE--
<?php
trait TpsA { function f() {} }
trait TpsB { function f() {} }
class TpsC {
    use TpsA, TpsB { TpsA::f insteadof TpsB, TpsA; }
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Inconsistent insteadof definition. The method f is to be used from TpsA, but TpsA is also on the exclude list in %s on line 4%A
