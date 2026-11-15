--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
display_startup_errors is a directive with php's default, on
--FILE--
<?php
// It decides whether a diagnostic raised before the module is up is displayed
// as well as logged. With no ini file a script sees php's default, its access
// level and its place in ini_get_all(); ini_set() and ini_restore() take it.
$dir = sys_get_temp_dir() . '/phl-dse-' . getmypid();
@mkdir($dir);
file_put_contents("$dir/t.php", <<<'PHP'
<?php
var_dump(ini_get('display_startup_errors'));
$all = ini_get_all();
var_dump($all['display_startup_errors']['local_value'], $all['display_startup_errors']['access']);
$keys = array_keys($all);
var_dump($keys[array_search('display_startup_errors', $keys) - 1]);
var_dump(ini_set('display_startup_errors', '0'), ini_get('display_startup_errors'));
ini_restore('display_startup_errors');
var_dump(ini_get('display_startup_errors'));
PHP);
$out = [];
exec(escapeshellarg(PHP_BINARY) . ' -n ' . escapeshellarg("$dir/t.php"), $out, $rc);
echo implode("\n", $out), "\n", $rc, "\n";
unlink("$dir/t.php");
rmdir($dir);
?>
--EXPECT--
string(1) "1"
string(1) "1"
int(7)
string(14) "display_errors"
string(1) "1"
string(1) "0"
string(1) "1"
0
