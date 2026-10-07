--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A static method may not override a native instance method
--DESCRIPTION--
A native method's modifiers are php's, so it is screened like a user one.
--FILE--
<?php
class MsnB extends ArrayObject {
    static function count(): int { return 0; }
}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Cannot make non static method ArrayObject::count() static in class MsnB in %s on line 3%A
