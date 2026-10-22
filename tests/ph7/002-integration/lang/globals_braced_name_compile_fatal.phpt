--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A braced constant name ${'GLOBALS'} is $GLOBALS, and a write to it is refused at compile time even inside a function that never runs
--FILE--
<?php
echo "never printed: this is a compile error\n";
function never() { ${'GLOBALS'} .= "x"; }
--EXPECTF--
PHP Fatal error:  $GLOBALS can only be modified using the $GLOBALS[$name] = $value syntax in %s on line 3
Stack trace:
#0 {main}
