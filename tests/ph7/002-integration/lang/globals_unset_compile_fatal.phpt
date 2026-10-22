--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
unset($GLOBALS) is refused when the script compiles, as $this is
--FILE--
<?php
echo "never printed: this is a compile error\n";
unset($GLOBALS);
--EXPECTF--
PHP Fatal error:  $GLOBALS can only be modified using the $GLOBALS[$name] = $value syntax in %s on line 3
Stack trace:
#0 {main}
