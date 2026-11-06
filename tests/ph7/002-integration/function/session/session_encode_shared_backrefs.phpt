--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
session_encode() numbers back-references across every session variable, so a second reference to the same variable is R:n and a repeated object r:n
--INI--
session.use_cookies=0
session.gc_probability=0
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
ob_start();
$dir = sys_get_temp_dir() . '/phlt-sess-encrefs-' . getmypid();
@mkdir($dir);
session_save_path($dir);
session_start();
$array = [1, 2, 3];
$_SESSION['foo'] = &$array;
$_SESSION['guff'] = &$array;
$_SESSION['plain'] = $array;
$_SESSION['blah'] = &$array;
$obj = new stdClass;
$_SESSION['o1'] = $obj;
$_SESSION['o2'] = $obj;
echo session_encode(), "\n";
session_destroy();
array_map('unlink', glob("$dir/sess_*"));
rmdir($dir);
ob_end_flush();
?>
--EXPECT--
foo|a:3:{i:0;i:1;i:1;i:2;i:2;i:3;}guff|R:1;plain|a:3:{i:0;i:1;i:1;i:2;i:2;i:3;}blah|R:1;o1|O:8:"stdClass":0:{}o2|r:9;
