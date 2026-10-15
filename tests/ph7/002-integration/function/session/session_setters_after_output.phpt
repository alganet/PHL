--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
After output, session_id() is refused only when a cookie would carry it
--DESCRIPTION--
php refuses a new session name, save path or save handler module once output
has begun, and a new session id only when session.use_cookies is on.
--INI--
session.use_cookies=0
--FILE--
<?php
set_error_handler(function ($no, $msg) {
    echo "warning: ", preg_replace('~ \(sent from .*\)~', '', $msg), "\n";
    return true;
});
echo "output\n";
var_dump(session_id("abc"), session_id());
var_dump(session_save_path(sys_get_temp_dir()));
var_dump(session_name("NM"), session_name());
var_dump(session_module_name("files"));
--EXPECT--
output
string(0) ""
string(3) "abc"
warning: session_save_path(): Session save path cannot be changed after headers have already been sent
bool(false)
warning: session_name(): Session name cannot be changed after headers have already been sent
bool(false)
string(9) "PHPSESSID"
warning: session_module_name(): Session save handler module cannot be changed after headers have already been sent
bool(false)
