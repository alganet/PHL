--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mail() answers the delivery command's status: 0 and 75 (try later) are true, any other exit code is a warning and false, and a command the shell cannot find is its 127
--SKIPIF--
<?php if (PHP_OS_FAMILY === 'Windows') die('skip sendmail_path is a POSIX shell command here'); ?>
--INI--
sendmail_path="exit 3"
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "warning: $msg\n"; return true; });
var_dump(mail("a", "b", "c"));
var_dump(ini_get("sendmail_path"));
--EXPECT--
warning: mail(): Sendmail exited with non-zero exit code 3
bool(false)
string(6) "exit 3"
