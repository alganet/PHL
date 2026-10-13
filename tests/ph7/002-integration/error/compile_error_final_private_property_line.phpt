--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A final private property is refused on the line its declaration starts after the modifiers
--FILE--
<?php
echo "never\n";
class A {
    private

    final
    int
    $x;
}
?>
--EXPECTF--
%AFatal error:%AProperty cannot be both final and private in %s on line 7
