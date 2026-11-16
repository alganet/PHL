--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7's information functions are gone: a program may declare their names
--FILE--
<?php
// php has none of PH7's information functions, so a polyfill guarded by
// function_exists() declares them, and they take no listing slot.
$names = ['ph7version', 'ph7credits', 'ph7info', 'ph7_info', 'ph7copyright', 'ph7_uname'];
foreach ($names as $n) {
    echo $n, ': ', var_export(function_exists($n), true), "\n";
}
if (!function_exists('ph7version')) { function ph7version() { return 'user'; } }
if (!function_exists('ph7_uname')) { function ph7_uname() { return 'user uname'; } }
var_dump(ph7version(), ph7_uname());
var_dump(array_values(array_intersect($names, get_defined_functions()['internal'])));
var_dump(array_values(array_intersect($names, array_keys((new ReflectionExtension('standard'))->getFunctions()))));
// php's own two that shared their bodies stay
var_dump(is_string(php_uname()), function_exists('phpinfo'));
--EXPECT--
ph7version: false
ph7credits: false
ph7info: false
ph7_info: false
ph7copyright: false
ph7_uname: false
string(4) "user"
string(10) "user uname"
array(0) {
}
array(0) {
}
bool(true)
bool(true)
