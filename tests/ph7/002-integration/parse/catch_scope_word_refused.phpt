--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
self, parent and static are no catch types: a compile-time fatal
--FILE--
<?php
echo "never\n";
class C {
    function f() {
        try {} catch (E|self $e) {}
    }
}
?>
--EXPECTF--
%AFatal error:%ABad class name in the catch statement in %s on line 5
