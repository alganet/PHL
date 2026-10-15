--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An empty session.save_path reads back empty while the files handler stores in the temp dir
--DESCRIPTION--
php's files handler resolves an empty save path to the temporary directory
for itself. session_save_path(), ini_get() and a handler's open() still see
the configured "".
--INI--
session.save_path=
session.use_cookies=0
session.cache_limiter=
session.gc_probability=0
--FILE--
<?php
ob_start();
var_dump(session_save_path(), ini_get('session.save_path'));
session_id("phlsp" . getmypid());
var_dump(session_start());
$_SESSION['a'] = 1;
session_write_close();
$f = sys_get_temp_dir() . "/sess_phlsp" . getmypid();
var_dump(file_exists($f), file_get_contents($f), session_save_path());
session_start();
var_dump($_SESSION);
session_destroy();
var_dump(file_exists($f));
class H extends SessionHandler {
    function open($p, $n): bool { var_dump($p); return parent::open($p, $n); }
}
session_set_save_handler(new H);
session_start();
session_destroy();
ob_end_flush();
--EXPECT--
string(0) ""
string(0) ""
bool(true)
bool(true)
string(6) "a|i:1;"
string(0) ""
array(1) {
  ["a"]=>
  int(1)
}
bool(false)
string(0) ""
