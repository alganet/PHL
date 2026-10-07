--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A static method may not implement an interface's instance method
--DESCRIPTION--
The static-ness screen comes before the access level: a private static implementation is refused for being static.
--FILE--
<?php
interface MsiI {
    function f();
}
class MsiB implements MsiI {
    private static function f() {}
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Cannot make non static method MsiI::f() static in class MsiB in %s on line 6%A
