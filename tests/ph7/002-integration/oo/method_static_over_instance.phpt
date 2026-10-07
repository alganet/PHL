--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A static method may not override an instance one
--DESCRIPTION--
php's modifier screen runs before the signature: the static-ness of an override must match its parent's.
--FILE--
<?php
class MsoA {
    function f() {}
}
class MsoB extends MsoA {
    static function f() {}
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Cannot make non static method MsoA::f() static in class MsoB in %s on line 6%A
