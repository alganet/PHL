--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A number given as a path is cast to its digits, as php casts it
--FILE--
<?php
$d = sys_get_temp_dir() . '/phl_numeric_paths_' . getmypid();
@mkdir($d);
chdir($d);
file_put_contents('123', 'hello');
@mkdir('45');
var_dump(filesize(123), is_file(123), is_dir(45), file_exists(123.0), filetype(45), is_readable(123), file_get_contents(123), stat(123)['size']);
var_dump(touch(124), unlink(124), mkdir(46), rmdir(46));
var_dump(copy(123, 127), rename(127, 128), unlink(128));
var_dump(basename("a1", 1), basename(12, 2), fnmatch(1, 1), fnmatch('1*', 123));
unlink('123');
rmdir('45');
chdir('/');
rmdir($d);
--EXPECT--
int(5)
bool(true)
bool(true)
bool(true)
string(3) "dir"
bool(true)
string(5) "hello"
int(5)
bool(true)
bool(true)
bool(true)
bool(true)
bool(true)
bool(true)
bool(true)
string(1) "a"
string(1) "1"
bool(true)
bool(true)
