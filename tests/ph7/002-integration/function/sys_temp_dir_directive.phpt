--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
sys_temp_dir names the temporary directory, and only php.ini or -d can set it
--INI--
sys_temp_dir=/phl-no-such-dir
--FILE--
<?php
// sys_temp_dir is where temporary files go before the environment is asked; it
// is a php.ini/-d directive only, so a script cannot move it.
var_dump(ini_get('sys_temp_dir'), sys_get_temp_dir());
var_dump(ini_set('sys_temp_dir', '/elsewhere'), sys_get_temp_dir());
$all = ini_get_all(null, true);
var_dump($all['sys_temp_dir']['access']);
--EXPECT--
string(16) "/phl-no-such-dir"
string(16) "/phl-no-such-dir"
bool(false)
string(16) "/phl-no-such-dir"
int(4)
