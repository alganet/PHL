--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The same method aliased twice to one name at two access levels collides
--DESCRIPTION--
One body under one name is no conflict only at one access level.
--FILE--
<?php
trait TavA { function f() { return 1; } }
class TavC {
    use TavA { f as g; f as protected g; }
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Trait method TavA::f has not been applied as TavC::g, because of collision with TavA::g in %s on line 3%A
