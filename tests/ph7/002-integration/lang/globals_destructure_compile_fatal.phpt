--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A list()/[] destructuring target of $GLOBALS is refused when the script COMPILES, nested or keyed -- this engine used to replace $GLOBALS with the value
--FILE--
<?php
echo "never printed: this is a compile error\n";
[$a, ["k" => $GLOBALS]] = [1, ["k" => 2]];
--EXPECTF--
PHP Fatal error:  $GLOBALS can only be modified using the $GLOBALS[$name] = $value syntax in %s on line 3
Stack trace:
#0 {main}
