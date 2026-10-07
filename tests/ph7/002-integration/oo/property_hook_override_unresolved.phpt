--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A hook pair over an unloaded class is the hook's compatibility refusal
--DESCRIPTION--
An abstract hooked property restated over classes nothing has loaded leaves
the get hook's check open, and php refuses that pair, naming the hooks, before
it reaches the property type.
--FILE--
<?php
abstract class PhkuParent {
    abstract public PhkuMissingX $p { get; }
}
abstract class PhkuKid extends PhkuParent {
    abstract public PhkuMissingY $p { get; }
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Could not check compatibility between PhkuKid::$p::get(): PhkuMissingY and PhkuParent::$p::get(): PhkuMissingX, because class PhkuMissingY is not available %s
