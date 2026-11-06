--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A PHP Startup warning about the configuration does not begin the response: headers can still be sent and the session name still changed
--INI--
session.name=
display_errors=1
display_startup_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
ob_start();
var_dump(headers_sent($file, $line), $line);
var_dump(session_name('first'), session_name('second'));
header('X-Still: allowed');
ob_end_flush();
?>
--EXPECTF--
%AWarning: PHP Startup: session.name "" must not be numeric, empty, contain null bytes or any of the following characters "=,;.[ \t\r\n\013\014" in Unknown on line 0
bool(false)
int(0)
string(9) "PHPSESSID"
string(5) "first"
