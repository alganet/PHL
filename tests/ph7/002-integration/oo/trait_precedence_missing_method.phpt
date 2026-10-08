--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An insteadof rule naming a method its trait does not declare is refused
--DESCRIPTION--
Precedence rules are checked before any alias rule, whatever order they are written in.
--FILE--
<?php
trait TpmA { function f() {} }
trait TpmB { function f() {} }
class TpmC {
    use TpmA, TpmB {
        y as z;
        TpmA::x insteadof TpmB;
    }
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  A precedence rule was defined for TpmA::x but this method does not exist in %s on line 4%A
