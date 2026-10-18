--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
On Windows symlink() refuses a target that does not exist
--SKIPIF--
<?php if (PHP_OS_FAMILY !== 'Windows') die("skip Windows only: elsewhere a dangling link is legal\n"); ?>
--FILE--
<?php
// php on Windows reads a symbolic link's TARGET to choose a file or a directory link,
// so it will not make one to a target that does not exist.
set_error_handler(function ($no, $str) { if (error_reporting() & $no) { echo "  [$no] $str\n"; } return true; });
$d = sys_get_temp_dir() . DIRECTORY_SEPARATOR . 'phl_sl_' . getmypid();
@mkdir($d);
var_dump(symlink($d . DIRECTORY_SEPARATOR . 'missing', $d . DIRECTORY_SEPARATOR . 'l'));
var_dump(is_link($d . DIRECTORY_SEPARATOR . 'l'), file_exists($d . DIRECTORY_SEPARATOR . 'l'));
@unlink($d . DIRECTORY_SEPARATOR . 'l');
rmdir($d);
--EXPECT--
  [2] symlink(): No such file or directory
bool(false)
bool(false)
bool(false)
