--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A directive's default is php's declared one: "0" for a boolean, NULL for an unset one
--DESCRIPTION--
php declares allow_url_include, auto_detect_line_endings and
zlib.output_compression with the default "0", and auto_append_file,
auto_prepend_file, unserialize_callback_func and error_reporting with no value
at all -- which ini_get() reads as "" and ini_get_all() shows as NULL. Here the
booleans read "" and the unset four "" (error_reporting "30719"). An unset
error_reporting is the level E_ALL, and ini_restore() puts both back: the
level did fall to 0. The payload runs with -n, away from any php.ini.
--FILE--
<?php
// The built-in defaults, so the payload runs with no php.ini (-n).
$f = sys_get_temp_dir() . '/phlt-ini-declared-' . getmypid() . '.php';
file_put_contents($f, <<<'PHP'
<?php
$names = ['allow_url_include', 'auto_detect_line_endings', 'zlib.output_compression',
    'auto_append_file', 'auto_prepend_file', 'unserialize_callback_func', 'error_reporting'];
$all = ini_get_all(null, true);
$flat = ini_get_all(null, false);
foreach ($names as $n) {
    echo $n, ": get=", var_export(ini_get($n), true), " global=", var_export($all[$n]['global_value'], true),
        " local=", var_export($all[$n]['local_value'], true), " flat=", var_export($flat[$n], true), "\n";
}
echo "level: ", error_reporting(), "\n";
ini_set('unserialize_callback_func', 'cb');
$a = ini_get_all(null, true)['unserialize_callback_func'];
echo "written: global=", var_export($a['global_value'], true), " local=", var_export($a['local_value'], true), "\n";
ini_restore('unserialize_callback_func');
$a = ini_get_all(null, true)['unserialize_callback_func'];
echo "restored: get=", var_export(ini_get('unserialize_callback_func'), true), " local=", var_export($a['local_value'], true), "\n";
error_reporting(E_ALL & ~E_NOTICE);
$a = ini_get_all(null, true)['error_reporting'];
echo "level set: get=", var_export(ini_get('error_reporting'), true), " global=", var_export($a['global_value'], true),
    " local=", var_export($a['local_value'], true), "\n";
ini_restore('error_reporting');
$a = ini_get_all(null, true)['error_reporting'];
echo "level restored: get=", var_export(ini_get('error_reporting'), true), " local=", var_export($a['local_value'], true),
    " level=", error_reporting(), "\n";
var_dump(ini_set('error_reporting', null), error_reporting(), ini_get('error_reporting'));
PHP);
passthru(escapeshellarg(PHP_BINARY) . ' -n ' . escapeshellarg($f));
unlink($f);
?>
--EXPECT--
allow_url_include: get='0' global='0' local='0' flat='0'
auto_detect_line_endings: get='0' global='0' local='0' flat='0'
zlib.output_compression: get='0' global='0' local='0' flat='0'
auto_append_file: get='' global=NULL local=NULL flat=NULL
auto_prepend_file: get='' global=NULL local=NULL flat=NULL
unserialize_callback_func: get='' global=NULL local=NULL flat=NULL
error_reporting: get='' global=NULL local=NULL flat=NULL
level: 30719
written: global='cb' local='cb'
restored: get='' local=NULL
level set: get='30711' global='30711' local='30711'
level restored: get='' local=NULL level=30719
string(0) ""
int(0)
string(0) ""