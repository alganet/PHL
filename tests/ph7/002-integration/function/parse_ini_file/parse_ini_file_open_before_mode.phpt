--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
parse_ini_file() opens the file before it judges the scanner mode, and an empty file is an empty array
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$f = sys_get_temp_dir() . '/phl_pim_' . getmypid(); file_put_contents($f, "a=1\n");
var_dump(parse_ini_file($f, true, 10), parse_ini_file('/nonexist/x', true, 10), parse_ini_string("a=1", true, 10), parse_ini_file($f, true, -1));
unlink($f);
$f = sys_get_temp_dir() . "/phl_pie_" . getmypid(); file_put_contents($f, ""); var_dump(parse_ini_file($f), parse_ini_file($f, false, 10), parse_ini_string(""), parse_ini_string("", false, 10)); try { parse_ini_file("", false, 10); } catch (ValueError $e) { echo $e->getMessage(), "\n"; } unlink($f);

--EXPECTF--

Warning: Invalid scanner mode in %s on line 3

Warning: parse_ini_file(/nonexist/x): Failed to open stream: No such file or directory in %s on line 3

Warning: Invalid scanner mode in %s on line 3

Warning: Invalid scanner mode in %s on line 3
bool(false)
bool(false)
bool(false)
bool(false)

Warning: Invalid scanner mode in %s on line 5

Warning: Invalid scanner mode in %s on line 5
array(0) {
}
bool(false)
array(0) {
}
bool(false)
parse_ini_file(): Argument #1 ($filename) must not be empty
