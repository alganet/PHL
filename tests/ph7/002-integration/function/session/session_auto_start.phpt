--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
session.auto_start starts the session before the script runs
--DESCRIPTION--
php starts it from request startup, so $_SESSION is listed before $_SERVER,
and its refusals for an active session say "(session started automatically)"
until a session_start() of the script's own records where it was started.
--INI--
session.auto_start=1
session.save_path=
session.use_cookies=0
session.cache_limiter=
session.gc_probability=0
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "[$no] ", str_replace(__FILE__, 'FILE', $msg), "\n"; return true; });
echo implode(",", array_keys($GLOBALS)), "\n";
var_dump(session_status(), strlen(session_id()), $_SESSION);
$x = $_ENV;
session_start();
ini_set('session.use_cookies', '1');
session_write_close();
var_dump(session_start());
session_start();
session_destroy();
--EXPECT--
argv,argc,_GET,_POST,_COOKIE,_FILES,_SESSION,_SERVER,_ENV
int(2)
int(32)
array(0) {
}
[8] session_start(): Ignoring session_start() because a session is already active (session started automatically)
[2] ini_set(): Session ini settings cannot be changed when a session is active (session started automatically)
bool(true)
[8] session_start(): Ignoring session_start() because a session is already active (started from FILE on line 9)
