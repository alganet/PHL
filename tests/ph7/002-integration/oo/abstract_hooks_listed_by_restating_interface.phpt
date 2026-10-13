--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An unimplemented hook is named by the interface whose statement the class inherited
--DESCRIPTION--
An interface that states a hooked property again replaces its parent's
statement of the hooks it names, and php lists each hook under the interface
whose statement the class inherited -- one property's get before its set,
whichever interface asked for which.
--FILE--
<?php
interface AhlI { public $p { get; set; } public $q { get; } }
interface AhlJ extends AhlI { public $q { set; } public $p { get; } }
class AhlC implements AhlJ {}
?>
--EXPECTF--
%AClass AhlC contains 4 abstract methods and must therefore be declared abstract or implement the remaining methods (AhlI::$q::get, AhlJ::$q::set, AhlJ::$p::get, ...) in %s on line 4%A
