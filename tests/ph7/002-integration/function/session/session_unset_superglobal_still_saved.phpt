--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
unset($_SESSION) on an active session still saves the session data
--DESCRIPTION--
php's session module holds the session array itself, so dropping the name
from the symbol table does not drop what session_write_close() saves.
--INI--
session.gc_probability=0
--FILE--
<?php
ini_set('session.use_cookies', '0'); ini_set('session.cache_limiter', ''); ini_set('session.save_path', sys_get_temp_dir());
set_error_handler(function ($no, $msg) { echo "[$no] $msg\n"; return true; });
session_start();
$_SESSION['k'] = 1;
unset($_SESSION);
var_dump(session_write_close());
var_dump(session_start(), $_SESSION);
session_destroy();
--EXPECT--
bool(true)
bool(true)
array(1) {
  ["k"]=>
  int(1)
}
