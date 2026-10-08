--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An alias of a method an insteadof rule excluded still binds
--DESCRIPTION--
Exclusion keeps a method from its own name only; its aliases bind, and can collide.
--FILE--
<?php
trait TaxA { function f() { return 1; } }
trait TaxB { function f() { return 2; } }
class TaxC {
    use TaxA, TaxB { TaxA::f insteadof TaxB; TaxB::f as g; TaxA::f as g; }
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Trait method TaxB::f has not been applied as TaxC::g, because of collision with TaxA::g in %s on line 4%A
