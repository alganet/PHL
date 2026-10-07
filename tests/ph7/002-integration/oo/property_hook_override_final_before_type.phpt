--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A final property hook is refused before the property type, naming its declaring class
--DESCRIPTION--
Overriding a final hook is refused ahead of the type comparison, and the
refusal names the class that declared the hook, not the intermediate parent
the subclass extends.
--FILE--
<?php
class PhkfTop {
    public int $p { final get => 1; }
}
class PhkfMid extends PhkfTop {}
class PhkfKid extends PhkfMid {
    public string $p { get => "x"; }
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Cannot override final property hook PhkfTop::$p::get() %s
