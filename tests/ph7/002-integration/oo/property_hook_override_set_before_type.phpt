--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A hooked property's changed set type is refused as the set hook's declaration
--DESCRIPTION--
Both sides write a set hook, so the parameter types are judged as a method
override before the property type's invariance is.
--FILE--
<?php
class PhksParent {
    public int $p { set(int $v) { $this->p = $v; } }
}
class PhksKid extends PhksParent {
    public string $p { set(string $v) { $this->p = $v; } }
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Declaration of PhksKid::$p::set(string $v): void must be compatible with PhksParent::$p::set(int $v): void %s
