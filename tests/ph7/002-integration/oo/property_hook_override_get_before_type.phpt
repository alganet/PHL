--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A hooked property's widened get type is refused as the hook's declaration
--DESCRIPTION--
php judges the hooks a redeclared property shares with its parent before it
compares the property types, so widening a get-hooked property is refused as
the get hook's signature mismatch, not with the property-type sentence.
--FILE--
<?php
class PhkoParent {
    public int $p { get => 1; }
}
class PhkoKid extends PhkoParent {
    public string $p { get => "x"; }
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Declaration of PhkoKid::$p::get(): string must be compatible with PhkoParent::$p::get(): int %s
