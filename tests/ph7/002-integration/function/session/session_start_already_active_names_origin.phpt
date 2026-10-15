--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
session_start() on an active session names the session_start() that opened it
--DESCRIPTION--
php's notice ends in "(started from F on line N)", as its other refusals
for an active session do.
--INI--
session.gc_probability=0
--FILE--
<?php
ini_set('session.use_cookies', '0');
ini_set('session.save_path', sys_get_temp_dir());
set_error_handler(function ($no, $msg) {
    echo $no, ": ", str_replace(__FILE__, 'FILE', $msg), "\n";
    return true;
});
session_start();
var_dump(session_start());
eval('session_start();');
session_destroy();
--EXPECT--
8: session_start(): Ignoring session_start() because a session is already active (started from FILE on line 8)
bool(true)
8: session_start(): Ignoring session_start() because a session is already active (started from FILE on line 8)
