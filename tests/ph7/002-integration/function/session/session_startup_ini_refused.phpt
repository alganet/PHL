--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
php's startup refuses a bad session.name or a `user` save handler from -d
--DESCRIPTION--
A configured session.name outside the cookie alphabet is refused at startup
with a warning, and session.save_handler=user (in any case) with an
E_CORE_ERROR fatal that does not stop the run. Both report `in Unknown on line
0` before the script starts, keep the default, and are gone from
error_get_last() by the time the script asks.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phlt-sess-startup-' . getmypid();
@mkdir($dir);
$child = $dir . '/child.php';
file_put_contents($child, '<?php
echo "body\n";
var_dump(ini_get("session.name"), ini_get("session.save_handler"), error_get_last());
');
foreach (['session.name=123', 'session.name=a.b', 'session.save_handler=user', 'session.save_handler=USER', 'session.name=fine'] as $ini) {
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' -n -d display_errors=1 -d log_errors=0 -d ' . escapeshellarg($ini)
        . ' ' . escapeshellarg($child) . ' 2>&1', $out);
    echo "-- $ini\n", trim(implode("\n", $out)), "\n";
}
unlink($child);
rmdir($dir);
?>
--EXPECT--
-- session.name=123
Warning: PHP Startup: session.name "123" must not be numeric, empty, contain null bytes or any of the following characters "=,;.[ \t\r\n\013\014" in Unknown on line 0
body
string(9) "PHPSESSID"
string(5) "files"
NULL
-- session.name=a.b
Warning: PHP Startup: session.name "a.b" must not be numeric, empty, contain null bytes or any of the following characters "=,;.[ \t\r\n\013\014" in Unknown on line 0
body
string(9) "PHPSESSID"
string(5) "files"
NULL
-- session.save_handler=user
Fatal error: PHP Startup: Session save handler "user" cannot be set by ini_set() in Unknown on line 0
Stack trace:
#0 {main}
body
string(9) "PHPSESSID"
string(5) "files"
NULL
-- session.save_handler=USER
Fatal error: PHP Startup: Session save handler "user" cannot be set by ini_set() in Unknown on line 0
Stack trace:
#0 {main}
body
string(9) "PHPSESSID"
string(5) "files"
NULL
-- session.name=fine
body
string(4) "fine"
string(5) "files"
NULL
