--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A yield from inside a generator declared function & refuses the program before it runs
--FILE--
<?php
echo "never\n";
function &inner() { $i = 1; yield $i; }
function plain() { yield from [1]; }
function &outer() { yield from inner(); }
?>
--EXPECTF--
%AFatal error:%ACannot use "yield from" inside a by-reference generator in %s on line 5%A
