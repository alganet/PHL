--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A yield from inside a by-reference closure is the same compile fatal, and nothing of the file runs
--FILE--
<?php
echo "never\n";
$c = function &() { yield 1; yield from [2]; };
?>
--EXPECTF--
%AFatal error:%ACannot use "yield from" inside a by-reference generator in %s on line 3%A
