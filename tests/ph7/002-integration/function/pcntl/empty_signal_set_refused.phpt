--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
pcntl refuses an empty signal set to wait on, block or unblock
--SKIPIF--
<?php
/* php builds no ext/pcntl on Windows, and neither does this. */
if (!extension_loaded('pcntl')) {
    die("skip this build has no ext/pcntl (php has none on Windows either)\n");
}
--FILE--
<?php
// a set of signals the call waits on, blocks or unblocks must not be empty;
// SIG_SETMASK to an empty set clears the mask
$calls = [
    'block'     => fn() => pcntl_sigprocmask(SIG_BLOCK, []),
    'unblock'   => fn() => pcntl_sigprocmask(SIG_UNBLOCK, [], $old),
    'setmask'   => fn() => pcntl_sigprocmask(SIG_SETMASK, []),
    'waitinfo'  => fn() => pcntl_sigwaitinfo([]),
    'timedwait' => fn() => pcntl_sigtimedwait([], $info, 0, 1),
];
foreach ($calls as $name => $call) {
    try {
        var_dump($call());
    } catch (ValueError $e) {
        echo "$name: ", $e->getMessage(), "\n";
    }
}
--EXPECT--
block: pcntl_sigprocmask(): Argument #2 ($signals) must not be empty
unblock: pcntl_sigprocmask(): Argument #2 ($signals) must not be empty
bool(true)
waitinfo: pcntl_sigwaitinfo(): Argument #1 ($signals) must not be empty
timedwait: pcntl_sigtimedwait(): Argument #1 ($signals) must not be empty
