--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An unqualified alias of a method two traits declare is refused
--DESCRIPTION--
An insteadof rule settling which one the class gets does not settle which one the alias names.
--FILE--
<?php
trait TaaA { function f() { return 1; } }
trait TaaB { function f() { return 2; } }
class TaaC {
    use TaaA, TaaB {
        TaaA::f insteadof TaaB;
        f as protected;
    }
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  An alias was defined for method f(), which exists in both TaaA and TaaB. Use TaaA::f or TaaB::f to resolve the ambiguity in %s on line 4%A
