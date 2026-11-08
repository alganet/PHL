--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Session refusals name where the session was started, until it is destroyed
--INI--
session.use_cookies=0
session.gc_probability=0
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
ob_start();
$dir = sys_get_temp_dir() . '/phlt-sess-started-' . getmypid();
@mkdir($dir);
session_save_path($dir);
ini_set('session.cache_limiter', '');
session_regenerate_id();
session_start();
session_cache_limiter('public');
session_cache_expire(5);
session_write_close();
session_regenerate_id();
session_start();
session_abort();
session_regenerate_id();
session_start();
session_reset();
session_cache_expire(7);
session_destroy();
session_regenerate_id();
array_map('unlink', glob("$dir/sess_*"));
rmdir($dir);
echo "end\n";
ob_end_flush();
--EXPECTF--

Warning: session_regenerate_id(): Session ID cannot be regenerated when there is no active session in %s on line 7

Warning: session_cache_limiter(): Session cache limiter cannot be changed when a session is active (started from %s on line 8) in %s on line 9

Warning: session_cache_expire(): Session cache expiration cannot be changed when a session is active (started from %s on line 8) in %s on line 10

Warning: session_regenerate_id(): Session ID cannot be regenerated when there is no active session (started from %s on line 8) in %s on line 12

Warning: session_regenerate_id(): Session ID cannot be regenerated when there is no active session (started from %s on line 13) in %s on line 15

Warning: session_cache_expire(): Session cache expiration cannot be changed when a session is active (started from %s on line 17) in %s on line 18

Warning: session_regenerate_id(): Session ID cannot be regenerated when there is no active session in %s on line 20
end
