--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A braced name of literals joined by `.` is folded into one string while parsing, so ${"GLOB"."ALS"} is $GLOBALS and a write to it is refused at compile time
--FILE--
<?php
echo "never printed: this is a compile error\n";
function never() { ${("GLOB")."A".("L"."S")} = 1; }
--EXPECTF--
PHP Fatal error:  $GLOBALS can only be modified using the $GLOBALS[$name] = $value syntax in %s on line 3
Stack trace:
#0 {main}
