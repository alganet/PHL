--TEST--
proc_open() casts a stream descriptor as php does: a file moves to the script's position, a pipe loses its buffer, a filtered stream is refused
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--SKIPIF--
<?php if (PHP_OS_FAMILY === 'Windows') die('skip no proc_open on Windows');
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$file = sys_get_temp_dir() . '/phl_cast_lost_' . getmypid() . '.txt';
file_put_contents($file, "first\nsecond\nthird\n");

echo "-- a file is moved to where the script is: nothing is lost\n";
$stream = fopen($file, 'r');
var_dump(fgets($stream));   // the read buffer now holds the rest of the file
$process = proc_open('cat', [0 => $stream, 1 => ['pipe', 'w']], $pipes);
var_dump(stream_get_contents($pipes[1]));
fclose($pipes[1]);
proc_close($process);

echo "-- a pipe cannot be: what it buffered is lost\n";
$pipe = popen('printf "x\ny\nz\n"', 'r');
var_dump(fgets($pipe));
$process = proc_open('cat', [0 => $pipe, 1 => ['pipe', 'w']], $pipes);
var_dump(stream_get_contents($pipes[1]));
fclose($pipes[1]);
proc_close($process);

echo "-- a filtered stream is not handed over at all\n";
$filtered = fopen($file, 'r');
stream_filter_append($filtered, 'string.toupper');
var_dump(proc_open('cat', [0 => $filtered, 1 => ['pipe', 'w']], $pipes));
unlink($file);
--EXPECTF--
-- a file is moved to where the script is: nothing is lost
string(6) "first
"
string(13) "second
third
"
-- a pipe cannot be: what it buffered is lost
string(2) "x
"

Warning: proc_open(): 4 bytes of buffered data lost during stream conversion! in %s on line 16
string(0) ""
-- a filtered stream is not handed over at all

Warning: proc_open(): Cannot cast a filtered stream on this system in %s on line 24
bool(false)
