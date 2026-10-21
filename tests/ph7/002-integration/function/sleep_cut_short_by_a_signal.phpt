--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A sleep a signal cuts short reports the time left
--SKIPIF--
<?php if (!function_exists('pcntl_alarm')) die('skip pcntl'); ?>
--FILE--
<?php
// A signal that ends a sleep early is reported: time_nanosleep() answers the
// time still left instead of true, and sleep() the seconds still left.
pcntl_async_signals(true);
pcntl_signal(SIGALRM, function () { echo "alarm\n"; });
pcntl_alarm(1);
$r = time_nanosleep(3, 0);
var_dump(array_keys($r), $r['seconds'] >= 1 && $r['seconds'] <= 2, is_int($r['nanoseconds']));
pcntl_alarm(1);
$r = sleep(3);
var_dump($r >= 1 && $r <= 2);
// No signal: the whole wait, and php's ordinary answers.
var_dump(time_nanosleep(0, 1000), sleep(0));
--EXPECT--
alarm
array(2) {
  [0]=>
  string(7) "seconds"
  [1]=>
  string(11) "nanoseconds"
}
bool(true)
bool(true)
alarm
bool(true)
bool(true)
int(0)
