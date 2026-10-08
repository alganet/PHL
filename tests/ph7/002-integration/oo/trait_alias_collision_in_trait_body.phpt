--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait composing traits refuses an alias collision too
--DESCRIPTION--
The trait itself is named as the composing side.
--FILE--
<?php
trait TabA { function f() { return 1; } }
trait TabB { function g() { return 2; } }
trait TabD {
    use TabA, TabB { f as g; }
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Trait method TabB::g has not been applied as TabD::g, because of collision with TabA::g in %s on line 4%A
