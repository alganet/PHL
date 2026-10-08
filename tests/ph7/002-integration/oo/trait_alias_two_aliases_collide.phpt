--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Two aliases of different traits' methods collide on one name
--DESCRIPTION--
Names fold, and each side of the message spells the alias as its own rule wrote it.
--FILE--
<?php
trait TatA { function f() { return 1; } }
trait TatB { function g() { return 2; } }
class TatC {
    use TatA, TatB { TatA::f as h; TatB::g as H; }
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Trait method TatB::g has not been applied as TatC::H, because of collision with TatA::h in %s on line 4%A
