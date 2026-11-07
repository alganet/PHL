--TEST--
include refuses what is not a regular file -- a directory, /dev/null, /dev/zero -- as php's open does
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--SKIPIF--
<?php if (PHP_OS_FAMILY === 'Windows') die('skip POSIX device files');
--FILE--
<?php
set_include_path('.');
set_error_handler(function ($n, $m) { echo "W: $m\n"; return true; });
var_dump(include_once __DIR__);
var_dump(include_once '/dev/null');
var_dump(include '/dev/zero');
try {
    require '/dev/null';
} catch (Error $e) {
    echo get_class($e), ": ", $e->getMessage(), "\n";
}
set_include_path(dirname(__DIR__));
var_dump(include basename(__DIR__));
var_dump(count(get_included_files()));
--EXPECTF--
W: include_once(%s): Failed to open stream: Inappropriate ioctl for device
W: include_once(): Failed opening '%s' for inclusion (include_path='.')
bool(false)
W: include_once(/dev/null): Failed to open stream: Inappropriate ioctl for device
W: include_once(): Failed opening '/dev/null' for inclusion (include_path='.')
bool(false)
W: include(/dev/zero): Failed to open stream: Inappropriate ioctl for device
W: include(): Failed opening '/dev/zero' for inclusion (include_path='.')
bool(false)
W: require(/dev/null): Failed to open stream: Inappropriate ioctl for device
Error: Failed opening required '/dev/null' (include_path='.')
W: include(%s): Failed to open stream: Inappropriate ioctl for device
W: include(): Failed opening '%s' for inclusion (include_path='%s')
bool(false)
int(1)
