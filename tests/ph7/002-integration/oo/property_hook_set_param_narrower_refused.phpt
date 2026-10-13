--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A set hook whose parameter does not accept the property's type is refused
--DESCRIPTION--
`?int $x { set(int $v) }` would turn away the null the property holds: php's
"Type of parameter $v of hook C::$x::set must be compatible with property
type", at compile time.
--FILE--
<?php
class PhnrC { public ?int $x { set(int $v) { } } }
echo "unreached\n";
?>
--EXPECTF--
%AType of parameter $v of hook PhnrC::$x::set must be compatible with property type in %s on line 2%A
