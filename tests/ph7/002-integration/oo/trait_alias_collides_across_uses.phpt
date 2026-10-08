--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An alias collides with a method another use statement's trait brings
--DESCRIPTION--
php binds the traits in order, every alias of a method before the method itself, and refuses a second trait method landing on a name a trait method already holds.
--FILE--
<?php
trait TacA { function f() { return 1; } }
trait TacB { function g() { return 2; } }
class TacC {
    use TacA { f as g; }
    use TacB { g as h; }
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Trait method TacB::g has not been applied as TacC::g, because of collision with TacA::g in %s on line 4%A
