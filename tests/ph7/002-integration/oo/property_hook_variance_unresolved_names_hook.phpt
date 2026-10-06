--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A hook's undecidable variance names the hook after its property
--DESCRIPTION--
When a hook's return type names a class nothing has loaded, the pair cannot be
judged and php refuses with "Could not check compatibility", naming each side
`Class::$prop::get()` rather than the method the engine compiles the hook into.
--FILE--
<?php
interface PhvuParent {
    public PhvuMissingA $p { get; }
}
class PhvuKid implements PhvuParent {
    public PhvuMissingB $p { get => new PhvuMissingB; }
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Could not check compatibility between PhvuKid::$p::get(): PhvuMissingB and PhvuParent::$p::get(): PhvuMissingA, because class PhvuMissingB is not available %s
