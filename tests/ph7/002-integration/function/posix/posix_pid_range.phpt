--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A process id the C pid_t cannot hold is a ValueError for posix_kill(), posix_setpgid() and posix_getsid(), never a truncated pid
--SKIPIF--
<?php
if (!extension_loaded('posix')) {
    die("skip this build has no ext/posix (php has none on Windows either)\n");
}
--FILE--
<?php
$calls = [
    ['posix_kill', [PHP_INT_MIN, 0]],
    ['posix_kill', [-2147483649, 0]],
    ['posix_kill', [2147483648, 0]],
    ['posix_kill', [PHP_INT_MAX, 0]],
    ['posix_setpgid', [-1, 0]],
    ['posix_setpgid', [0, -1]],
    ['posix_setpgid', [2147483648, 0]],
    ['posix_getsid', [-1]],
    ['posix_getsid', [2147483648]],
];
foreach ($calls as [$f, $a]) {
    try {
        var_dump($f(...$a));
    } catch (ValueError $e) {
        echo $e->getMessage(), "\n";
    }
}
// in range, a pid nobody has: the system's answer, not a screen
var_dump(posix_kill(-2147483648, 0), posix_get_last_error() === 3);
?>
--EXPECT--
posix_kill(): Argument #1 ($process_id) must be between 2147483648 and 2147483647
posix_kill(): Argument #1 ($process_id) must be between 2147483648 and 2147483647
posix_kill(): Argument #1 ($process_id) must be between 2147483648 and 2147483647
posix_kill(): Argument #1 ($process_id) must be between 2147483648 and 2147483647
posix_setpgid(): Argument #1 ($process_id) must be between 0 and 2147483647
posix_setpgid(): Argument #2 ($process_group_id) must be between 0 and 2147483647
posix_setpgid(): Argument #1 ($process_id) must be between 0 and 2147483647
posix_getsid(): Argument #1 ($process_id) must be between 0 and 2147483647
posix_getsid(): Argument #1 ($process_id) must be between 0 and 2147483647
bool(false)
bool(true)
