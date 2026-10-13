--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An unimplemented method is named by the declaration the class inherited
--DESCRIPTION--
An interface inherits a method from the FIRST parent that provides it, in
`extends` order, unless it states the method itself -- and an abstract class
that states an interface's method again is the origin of it.
--FILE--
<?php
interface AmoI { function m(); function n(); }
interface AmoJ extends AmoI { function m(); }
interface AmoS { function m(); function n(); }
interface AmoB extends AmoJ, AmoS {}
abstract class AmoA implements AmoB { abstract function n(); }
class AmoC extends AmoA {}
?>
--EXPECTF--
%AClass AmoC contains 2 abstract methods and must therefore be declared abstract or implement the remaining methods (AmoA::n, AmoJ::m) in %s on line 7%A
