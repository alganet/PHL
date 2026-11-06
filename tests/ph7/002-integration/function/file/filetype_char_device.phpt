--TEST--
filetype() names a character device "char"
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--SKIPIF--
<?php if (DIRECTORY_SEPARATOR === '\\' || !file_exists('/dev/null')) die("skip needs /dev/null\n"); ?>
--FILE--
<?php
var_dump(filetype('/dev/null'));
var_dump(filetype('/dev/zero'));
var_dump(filetype(__DIR__), filetype(__FILE__));
?>
--EXPECT--
string(4) "char"
string(4) "char"
string(3) "dir"
string(4) "file"
