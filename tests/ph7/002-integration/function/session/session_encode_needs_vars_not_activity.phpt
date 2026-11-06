--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
session_encode() asks for the session variables, not an active session: they outlive session_write_close() and go with session_destroy(), and encoding none of them answers false
--INI--
session.use_cookies=0
session.gc_probability=0
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
ob_start();
$dir = sys_get_temp_dir() . '/phlt-sess-encode-' . getmypid();
@mkdir($dir);
session_save_path($dir);
var_dump(session_encode());           // no session variables yet
session_start();
var_dump(session_encode());           // there, but empty: php's NULL encoding
$_SESSION['k'] = 1;
var_dump(session_encode());
session_write_close();
var_dump(session_encode());           // still there after the write
session_start();
session_destroy();
var_dump(session_encode());           // destroyed with the session
array_map('unlink', glob("$dir/sess_*"));
rmdir($dir);
ob_end_flush();
?>
--EXPECTF--

Warning: session_encode(): Cannot encode non-existent session in %s on line %d
bool(false)
bool(false)
string(6) "k|i:1;"
string(6) "k|i:1;"

Warning: session_encode(): Cannot encode non-existent session in %s on line %d
bool(false)
