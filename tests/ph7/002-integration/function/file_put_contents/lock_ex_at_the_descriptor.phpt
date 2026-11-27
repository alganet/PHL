--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
file_put_contents(LOCK_EX) and flock() lock php://stdout and a pipe at the descriptor
--SKIPIF--
<?php if (PHP_OS_FAMILY === 'Windows') echo "skip POSIX descriptors"; ?>
--FILE--
<?php
/* php locks at the DESCRIPTOR: a stream whose device has no lock operation of
 * its own -- php://stdout, php://stderr, a pipe -- is still lockable, so
 * file_put_contents(FILE_APPEND|LOCK_EX) writes there and flock() succeeds. */
var_dump(file_put_contents('php://stdout', "appended under LOCK_EX\n", FILE_APPEND | LOCK_EX));
$f = fopen('php://stdout', 'w');
var_dump(stream_supports_lock($f), flock($f, LOCK_EX), flock($f, LOCK_UN), flock($f, LOCK_SH | LOCK_NB, $wb), $wb);
fclose($f);
$p = popen('cat', 'w');
var_dump(stream_supports_lock($p), flock($p, LOCK_EX));
pclose($p);
/* ...while LOCK_EX without FILE_APPEND refuses any wrapper path up front */
var_dump(@file_put_contents('php://stdout', "never\n", LOCK_EX), error_get_last()['message']);
$m = fopen('php://memory', 'w+');
var_dump(stream_supports_lock($m), flock($m, LOCK_EX));
--EXPECT--
appended under LOCK_EX
int(23)
bool(true)
bool(true)
bool(true)
bool(true)
int(0)
bool(true)
bool(true)
bool(false)
string(70) "file_put_contents(): Exclusive locks may only be set for regular files"
bool(false)
bool(false)
