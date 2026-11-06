--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
SessionHandler::read() and write() refuse an id outside php's session-id alphabet before it can name a file, as php's files store does
--INI--
session.use_cookies=0
session.gc_probability=0
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
ob_start();
$dir = sys_get_temp_dir() . '/phlt-sess-badid-' . getmypid();
@mkdir("$dir/save", 0777, true);
session_save_path("$dir/save");
class H extends SessionHandler {}
session_set_save_handler(new H, false);
session_start();
$h = new SessionHandler;
var_dump($h->write('../escaped', 'x'), file_exists("$dir/escaped"), file_exists("$dir/sess_escaped"));
var_dump($h->read('bad id!'));
var_dump($h->write(str_repeat('a', 257), 'x'));
var_dump($h->write('', 'x'));
var_dump($h->write('Good-id,1', 'payload'), $h->read('Good-id,1'));
session_write_close();
array_map('unlink', glob("$dir/save/sess_*"));
rmdir("$dir/save");
rmdir($dir);
ob_end_flush();
?>
--EXPECTF--

Warning: SessionHandler::write(): Session ID is too long or contains illegal characters. Only the A-Z, a-z, 0-9, "-", and "," characters are allowed in %s on line %d
bool(false)
bool(false)
bool(false)

Warning: SessionHandler::read(): Session ID is too long or contains illegal characters. Only the A-Z, a-z, 0-9, "-", and "," characters are allowed in %s on line %d
bool(false)

Warning: SessionHandler::write(): Session ID is too long or contains illegal characters. Only the A-Z, a-z, 0-9, "-", and "," characters are allowed in %s on line %d
bool(false)

Warning: SessionHandler::write(): Session ID is too long or contains illegal characters. Only the A-Z, a-z, 0-9, "-", and "," characters are allowed in %s on line %d
bool(false)
bool(true)
string(7) "payload"
