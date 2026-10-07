--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An interface restating a method over classes nothing loads cannot be checked
--DESCRIPTION--
php checks a restated interface method by the rule it checks an override
by, and owes the pair a class nothing has loaded leaves open where the
declaration runs: the autoloader is asked, and a class still missing is the
fatal, naming the first class the check needed.
--FILE--
<?php
interface IvUmParent {
    function f(IvUmNowhereA $a): IvUmNowhereA;
}
echo "before\n";
interface IvUmKid extends IvUmParent {
    function f(IvUmNowhereB $a): IvUmNowhereC;
}
echo "unreached\n";
?>
--EXPECTF--
before
%s Fatal error:  Could not check compatibility between IvUmKid::f(IvUmNowhereB $a): IvUmNowhereC and IvUmParent::f(IvUmNowhereA $a): IvUmNowhereA, because class IvUmNowhereA is not available in %s on line 7%A
