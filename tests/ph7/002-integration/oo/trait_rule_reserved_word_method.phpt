--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A trait adaptation rule may name a reserved-word method and alias
--FILE--
<?php
trait TA { function list() { echo "A"; } function new() { echo "N"; } function f() { echo "F"; } }
trait TB { function list() { echo "B"; } }
class R {
    use TA, TB { TA::list insteadof TB; TB::list as other; new as fresh; f as protected print; }
    function callPrint() { $this->print(); }
}
$r = new R;
$r->list(); $r->other(); $r->fresh(); $r->callPrint();
echo "\n";
--EXPECT--
ABNF
