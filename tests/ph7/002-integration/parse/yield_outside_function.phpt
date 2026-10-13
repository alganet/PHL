--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A yield in the main script refuses the program before it runs, generator functions beside it or not
--FILE--
<?php
echo "never\n";
function g() { yield 1; }
$f = fn() => yield 2;
$x = yield from g();
?>
--EXPECTF--
%AFatal error:%AThe "yield" expression can only be used inside a function in %s on line 5%A
