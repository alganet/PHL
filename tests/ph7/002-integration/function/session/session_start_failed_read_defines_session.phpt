--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A session_start() that fails reading its store still defines $_SESSION, empty
--DESCRIPTION--
php makes $_SESSION a fresh array after opening the store and before reading
it, so a start that fails on the read leaves it defined and empty, and listed
in $GLOBALS.
--INI--
session.use_cookies=0
session.gc_probability=0
--FILE--
<?php
set_error_handler(function ($no, $msg) { if (!(error_reporting() & $no)) return true; echo "[$no] ", preg_replace('~ \(path: .*\)|\(.*sess_\w+, O_RDWR\) failed: .*~', '…', $msg), "\n"; return true; });
ob_start();
session_save_path(sys_get_temp_dir() . '/phl-no-such-dir-' . getmypid());
var_dump(isset($_SESSION));
var_dump(session_start(), isset($_SESSION), $_SESSION, session_status());
echo implode(",", array_keys($GLOBALS)), "\n";
$_SESSION['x'] = 1;
var_dump(session_start(), $_SESSION);
ob_end_flush();
--EXPECT--
bool(false)
[2] session_start…
[2] session_start(): Failed to read session data: files…
bool(false)
bool(true)
array(0) {
}
int(1)
argv,argc,_GET,_POST,_COOKIE,_FILES,_SERVER,_SESSION
[2] session_start…
[2] session_start(): Failed to read session data: files…
bool(false)
array(0) {
}
