--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
max_execution_time stops a script with php's fatal
--INI--
max_execution_time=1
--FILE--
<?php
// The limit is enforced: php's bailing fatal at the line that was running, its
// trace, and the shutdown functions still run with it as the last error.
register_shutdown_function(function () {
    $e = error_get_last();
    echo "shutdown: ", $e['type'], " ", $e['message'], "\n";
});
function spin() {
    for ($i = 0; ; $i++) { } }
echo "start\n";
spin();
echo "unreachable\n";
--EXPECTF--
start
PHP Fatal error:  Maximum execution time of 1 second exceeded in %s on line 9
Stack trace:
#0 %s(11): spin()
#1 {main}
shutdown: 1 Maximum execution time of 1 second exceeded
