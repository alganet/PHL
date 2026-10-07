--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Two interfaces declaring one method are checked against each other
--DESCRIPTION--
With no implementation in the class, the first interface's declaration
stands in for one and is checked against every later interface's, so the
order of the implements list decides whether the pair is compatible.
--FILE--
<?php
interface AbsTwoI {
    function f(int $a);
}
interface AbsTwoJ {
    function f(int $a, $b = 1);
}
abstract class AbsTwoOk implements AbsTwoJ, AbsTwoI {}
abstract class AbsTwoBad implements AbsTwoI, AbsTwoJ {}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Declaration of AbsTwoI::f(int $a) must be compatible with AbsTwoJ::f(int $a, $b = 1) in %s on line 3%A