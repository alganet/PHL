--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An interface restating a hooked property over classes nothing loads cannot be checked
--DESCRIPTION--
A get-only property requirement is a get hook, so its restatement owes the
same pair a method does and is named the way php names a hook.
--FILE--
<?php
interface IvHpParent {
    public IvHpA $p { get; }
}
echo "before\n";
interface IvHpKid extends IvHpParent {
    public IvHpB $p { get; }
}
echo "unreached\n";
?>
--EXPECTF--
before
%s Fatal error:  Could not check compatibility between IvHpKid::$p::get(): IvHpB and IvHpParent::$p::get(): IvHpA, because class IvHpB is not available in %s on line 7%A
