--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A union holding object and a class type is refused as redundant
--DESCRIPTION--
`object` already admits every class, so php refuses a class type beside it at
compile time -- `static`, `self`, `parent` and an intersection group count as
class types, `iterable` does not -- and names the type as it prints it: class
names first, `self` and `parent` resolved to the classes they name, then the
built-ins in php's order.
--FILE--
<?php
echo "unreached\n";
class UocP {}
class UocC extends UocP {
    function ok(): iterable|object|null { return null; }
    function f(): object|parent|null|static { return $this; }
}
?>
--EXPECTF--
%AType UocP|static|object|null contains both object and a class type, which is redundant in %s on line 6%A
