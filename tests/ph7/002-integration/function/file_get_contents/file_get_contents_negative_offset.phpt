--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
file_get_contents() reads a negative offset from the end of the file
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$f = sys_get_temp_dir() . '/phl_fgo_' . getmypid();
file_put_contents($f, 'abcdefghij');
foreach ([-1, -3, -10, -11, -100, 3, 10, 11, 100] as $o) { var_dump($o, file_get_contents($f, false, null, $o)); }
var_dump(file_get_contents($f, false, null, -4, 2));
var_dump(file_get_contents('php://memory', false, null, -1));
unlink($f);
--EXPECTF--
int(-1)
string(1) "j"
int(-3)
string(3) "hij"
int(-10)
string(10) "abcdefghij"

Warning: file_get_contents(): Failed to seek to position -11 in the stream in %s on line 4
int(-11)
bool(false)

Warning: file_get_contents(): Failed to seek to position -100 in the stream in %s on line 4
int(-100)
bool(false)
int(3)
string(7) "defghij"
int(10)
string(0) ""
int(11)
string(0) ""
int(100)
string(0) ""
string(2) "gh"

Warning: file_get_contents(): Failed to seek to position -1 in the stream in %s on line 6
bool(false)
