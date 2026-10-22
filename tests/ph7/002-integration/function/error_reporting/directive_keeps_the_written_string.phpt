--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The error_reporting directive keeps the string it was given, and error_reporting() writes its number into it
--DESCRIPTION--
php stores an ini_set() value of error_reporting as it was written ("E_ALL",
" 32767", "12abc") and reads the level from it the way strtol() does, so
"E_ALL" written at run time is level 0. error_reporting($level) writes the
level into the directive as its number. PHL rewrote every stored value as the
number it read.
--FILE--
<?php
$keep = error_reporting();
foreach (['E_ALL', ' 32767', '12abc', '0x10', '', '-1'] as $v) {
    ini_set('error_reporting', $v);
    echo var_export($v, true), ' -> ', var_export(ini_get('error_reporting'), true), ' level ', error_reporting(), "\n";
}
error_reporting(5);
var_dump(ini_get('error_reporting'));
error_reporting($keep);
?>
--EXPECT--
'E_ALL' -> 'E_ALL' level 0
' 32767' -> ' 32767' level 32767
'12abc' -> '12abc' level 12
'0x10' -> '0x10' level 0
'' -> '' level 0
'-1' -> '-1' level -1
string(1) "5"
