--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A hook's variance refusal names the hook after its property
--DESCRIPTION--
An interface restating its parent's hooked property with an incompatible get
type is refused as a declaration mismatch, and php names each side
`Class::$prop::get()` -- a hook is not a method there, so the sentence must not
carry the name of the method the engine compiles it into.
--FILE--
<?php
interface PhvnParent {
    public int $p { get; }
}
interface PhvnKid extends PhvnParent {
    public string $p { get; }
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Declaration of PhvnKid::$p::get(): string must be compatible with PhvnParent::$p::get(): int %s
