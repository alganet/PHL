--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A pcntl handler's $siginfo names the sender (pid, uid) for SIGUSR1, SIGUSR2 and the real-time signals, as php's does
--SKIPIF--
<?php
if (!extension_loaded('pcntl') || !extension_loaded('posix')) {
    die("skip needs ext/pcntl and ext/posix (php has neither on Windows)\n");
}
--FILE--
<?php
$me = getmypid();
$uid = posix_getuid();
foreach (['SIGUSR1' => SIGUSR1, 'SIGUSR2' => SIGUSR2, 'SIGRTMIN' => SIGRTMIN, 'SIGRTMAX' => SIGRTMAX, 'SIGHUP' => SIGHUP] as $name => $sig) {
    pcntl_signal($sig, function ($signo, $info) use ($name, $me, $uid) {
        echo $name, ': ', implode(',', array_keys($info));
        if (isset($info['pid'])) {
            echo ' | sender is me: ', var_export($info['pid'] === $me && $info['uid'] === $uid, true);
        }
        echo "\n";
    });
    posix_kill($me, $sig);
    pcntl_signal_dispatch();
    pcntl_signal($sig, SIG_DFL);
}
// SIGCHLD's two times are the raw clock_t counts, as floats
pcntl_signal(SIGCHLD, function ($signo, $info) {
    echo 'SIGCHLD: ', implode(',', array_keys($info)), ' | ', get_debug_type($info['utime']), ' ', get_debug_type($info['stime']), "\n";
});
$pid = pcntl_fork();
if ($pid === 0) {
    exit(0);
}
pcntl_waitpid($pid, $status);
pcntl_signal_dispatch();
?>
--EXPECT--
SIGUSR1: signo,errno,code,pid,uid | sender is me: true
SIGUSR2: signo,errno,code,pid,uid | sender is me: true
SIGRTMIN: signo,errno,code,pid,uid | sender is me: true
SIGRTMAX: signo,errno,code,pid,uid | sender is me: true
SIGHUP: signo,errno,code
SIGCHLD: signo,errno,code,status,utime,stime,pid,uid | float float
