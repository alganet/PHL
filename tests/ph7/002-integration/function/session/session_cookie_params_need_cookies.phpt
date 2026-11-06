--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
session_set_cookie_params() refuses, before anything else, when session.use_cookies is off: there is no cookie to shape
--INI--
session.use_cookies=0
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
var_dump(session_set_cookie_params(3600, '/foo'));
var_dump(session_set_cookie_params(['lifetime' => 10]));
var_dump(session_get_cookie_params()['lifetime'], session_get_cookie_params()['path']);
?>
--EXPECTF--

Warning: session_set_cookie_params(): Session cookies cannot be used when session.use_cookies is disabled in %s on line %d
bool(false)

Warning: session_set_cookie_params(): Session cookies cannot be used when session.use_cookies is disabled in %s on line %d
bool(false)
int(0)
string(1) "/"
