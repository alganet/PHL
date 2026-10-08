--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An alias collides with another method of its own trait
--DESCRIPTION--
Methods bind in declaration order, so which one the message names as the loser follows the trait's declaration.
--FILE--
<?php
trait TawA {
    function g() { return 2; }
    function f() { return 1; }
}
class TawC {
    use TawA { f as g; }
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Trait method TawA::f has not been applied as TawC::g, because of collision with TawA::g in %s on line 6%A
