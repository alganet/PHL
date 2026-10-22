--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reference to $GLOBALS is refused when the script compiles, whatever the target -- a property here, which this engine used to bind
--FILE--
<?php
echo "never printed: this is a compile error\n";
$o = new stdClass;
$o->p = &$GLOBALS;
--EXPECTF--
PHP Fatal error:  Cannot acquire reference to $GLOBALS in %s on line 4
Stack trace:
#0 {main}
