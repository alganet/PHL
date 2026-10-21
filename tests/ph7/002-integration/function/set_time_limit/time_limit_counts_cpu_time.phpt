--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
set_time_limit() restarts the count and a sleep does not spend it
--SKIPIF--
<?php if (PHP_OS_FAMILY === 'Windows') die('skip the limit is the wall clock on Windows'); ?>
--INI--
max_execution_time=0
--FILE--
<?php
// set_time_limit() and ini_set() restart the count, zero disarms it, and the
// clock is the process's CPU time: a sleep past the limit does not trip it.
set_time_limit(1);
usleep(1300000);
echo "slept past the limit\n";
set_time_limit(0);
$t = microtime(true);
while (microtime(true) - $t < 1.3) { }
echo "disarmed\n";
ini_set('max_execution_time', '1');
for (;;) { }
--EXPECTF--
slept past the limit
disarmed
PHP Fatal error:  Maximum execution time of 1 second exceeded in %s on line 12
Stack trace:
#0 {main}
