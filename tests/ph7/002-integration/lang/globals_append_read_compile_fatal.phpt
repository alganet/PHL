--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Reading through $GLOBALS[] is the append refusal, not the generic read one: php asks it while compiling the subscript, before it knows whether it reads
--FILE--
<?php
echo "never printed: this is a compile error\n";
$x = $GLOBALS[]["y"];
--EXPECTF--
PHP Fatal error:  Cannot append to $GLOBALS in %s on line 3
Stack trace:
#0 {main}
