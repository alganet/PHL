--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
unset($_SESSION) on an active session takes the name, not the session's data
--DESCRIPTION--
php's session module holds the array itself: after `unset($_SESSION)` the
session still saves that array (and what a reference to it writes), while a
new $_SESSION is an unrelated global the session never sees. session_unset()
empties the held array; a later session_start() binds $_SESSION again.
--INI--
session.use_cookies=0
session.gc_probability=0
session.use_strict_mode=0
--FILE--
<?php
ob_start();
$dir = sys_get_temp_dir() . '/phlt-sess-unset-' . getmypid();
@mkdir($dir);
session_save_path($dir);
function show($id) { echo json_encode(@file_get_contents(session_save_path() . '/sess_' . $id)), "\n"; }
session_start(); $_SESSION['a'] = 1; $r = &$_SESSION; unset($_SESSION); $r['b'] = 2; $_SESSION['c'] = 3;
$id = session_id(); session_write_close(); show($id); var_dump($_SESSION);
session_start(); var_dump($_SESSION); unset($_SESSION); unset($_SESSION); session_unset(); $_SESSION['d'] = 4;
$id = session_id(); session_write_close(); show($id); var_dump($_SESSION);
session_start(); $_SESSION = ['x' => 1]; $id = session_id(); session_write_close(); show($id);
session_start(); unset($_SESSION); var_dump(session_status(), isset($_SESSION)); session_destroy(); show($id); var_dump(session_status());
session_start(); var_dump($_SESSION); unset($_SESSION); session_regenerate_id(); $_SESSION['n'] = 1; $id = session_id(); session_write_close(); show($id);
array_map('unlink', glob("$dir/sess_*"));
rmdir($dir);
ob_end_flush();
--EXPECT--
"a|i:1;b|i:2;"
array(1) {
  ["c"]=>
  int(3)
}
array(2) {
  ["a"]=>
  int(1)
  ["b"]=>
  int(2)
}
""
array(1) {
  ["d"]=>
  int(4)
}
"x|i:1;"
int(2)
bool(false)
false
int(1)
array(0) {
}
""
