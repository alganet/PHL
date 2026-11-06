--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Under declare(ticks) a pending signal's handler runs at the next tick, ahead of the register_tick_function() callbacks, and its throw is the ticking code's
--SKIPIF--
<?php
if (!extension_loaded('pcntl') || !extension_loaded('posix')) {
    die("skip needs ext/pcntl and ext/posix (php has neither on Windows)\n");
}
--FILE--
<?php
declare(ticks=1);
$me = posix_getpid();
$log = [];
register_tick_function(function () use (&$log) { if (count($log) && end($log) !== 'tick') $log[] = 'tick'; });
pcntl_signal(SIGUSR1, function () use (&$log) { $log[] = 'usr1'; });
pcntl_signal(SIGUSR2, function () { throw new RuntimeException('from the handler'); });
echo "start\n";
posix_kill($me, SIGUSR1);
$x = 1;
echo implode(',', $log), "\n";
try {
    posix_kill($me, SIGUSR2);
    $y = 2;
    echo "not reached\n";
} catch (RuntimeException $e) {
    echo 'caught: ', $e->getMessage(), "\n";
}
echo "done\n";
?>
--EXPECT--
start
usr1,tick
caught: from the handler
done
