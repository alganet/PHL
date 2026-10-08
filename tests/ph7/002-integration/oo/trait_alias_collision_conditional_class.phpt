--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An alias collision in a conditionally declared class is refused when it is declared
--DESCRIPTION--
A class inside a condition is bound when execution reaches it, so the file runs up to it.
--FILE--
<?php
trait TakA { function f() { return 1; } }
trait TakB { function g() { return 2; } }
echo "before\n";
if (true) {
    class TakC { use TakA { f as g; } use TakB; }
}
echo "unreached\n";
?>
--EXPECTF--
before
%s Fatal error:  Trait method TakB::g has not been applied as TakC::g, because of collision with TakA::g in %s on line 6%A
