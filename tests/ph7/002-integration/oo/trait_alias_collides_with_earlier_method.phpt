--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An alias collides with a method an earlier trait already bound
--DESCRIPTION--
The trait listed first binds its method under its own name; the alias of the second lands on it.
--FILE--
<?php
trait TaeA { function f() { return 1; } }
trait TaeB { function g() { return 2; } }
class TaeC {
    use TaeB, TaeA { TaeA::f as g; }
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Trait method TaeA::f has not been applied as TaeC::g, because of collision with TaeB::g in %s on line 4%A
