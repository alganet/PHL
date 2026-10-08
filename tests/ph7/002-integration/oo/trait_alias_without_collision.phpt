--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Aliases that land on no other trait method's name compose
--DESCRIPTION--
The same body under the same name at the same access level, a name the class declares, an inherited name, a requirement's name, and an alias a used trait already made are all no conflict.
--FILE--
<?php
trait TanA { function f() { return "A::f"; } }
trait TanR { abstract function g(); }
trait TanB { use TanA { f as g; } }
class TanP { function g() { return "P::g"; } }
class TanC1 { use TanA { f as g; f as g; } }
class TanC2 { use TanA { f as g; } function g() { return "C2::g"; } }
class TanC3 extends TanP { use TanA { f as g; } }
class TanC4 { use TanA { f as g; } use TanR; }
class TanC5 { use TanA { TanA::f as g; } use TanB; }
class TanC6 { use TanA { f as g; } use TanA { f as g; } }
foreach (["TanC1", "TanC2", "TanC3", "TanC4", "TanC5", "TanC6"] as $c) {
    echo $c, " ", (new $c)->g(), "\n";
}
?>
--EXPECTF--
TanC1 A::f
TanC2 C2::g
TanC3 A::f
TanC4 A::f
TanC5 A::f
TanC6 A::f
