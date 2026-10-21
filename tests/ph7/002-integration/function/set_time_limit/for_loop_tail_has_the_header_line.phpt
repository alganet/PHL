--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A for loop's jump back carries the loop's line
--INI--
max_execution_time=1
--FILE--
<?php
// An empty `for (;;)` is nothing but its jump back to the head, so the timeout
// always lands on it: the jump carries the loop's own line, not the line of the
// function's closing brace that follows the loop.
function spin() {
    for (;;) { }
}
spin();
--EXPECTF--
PHP Fatal error:  Maximum execution time of 1 second exceeded in %s on line 6
Stack trace:
#0 %s(8): spin()
#1 {main}
