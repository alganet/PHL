--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Adaptation rules that name what the traits declare compile in every scope
--DESCRIPTION--
Qualified aliases of a method two traits declare, an exclusion list, and a class declared inside a condition and inside a function.
--FILE--
<?php
trait TrvA { function f() { return "A"; } }
trait TrvB { function f() { return "B"; } }
trait TrvD { function f() { return "D"; } function g() { return "g"; } }
class TrvC {
    use TrvA, TrvB, TrvD {
        TrvA::f insteadof TrvB, TrvD;
        TrvB::f as b;
        TrvD::f as protected d;
        G as h;
    }
    function viaD() { return $this->d(); }
}
$c = new TrvC;
echo $c->f(), $c->b(), $c->viaD(), $c->h(), "\n";
if (true) {
    class TrvE { use TrvD { f as e; } }
}
function declareTrvF() {
    class TrvF { use TrvA, TrvB { TrvB::f insteadof TrvA; TrvA::f as a; } }
}
declareTrvF();
echo (new TrvE)->e(), (new TrvF)->f(), (new TrvF)->a(), "\n";
?>
--EXPECT--
ABDg
DBA
