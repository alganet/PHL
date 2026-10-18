--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
max_input_time is a PERDIR|SYSTEM directive: readable, refused by ini_set()
--INI--
max_input_time=42
--FILE--
<?php
// max_input_time is PERDIR|SYSTEM: a script reads it, ini_set() refuses it,
// and the command line's -d (or a php.ini) is the only way to change it.
var_dump(ini_get('max_input_time'), @ini_set('max_input_time', '1'), ini_get('max_input_time'));
var_dump(ini_get_all(null, true)['max_input_time']);
var_dump(array_key_exists('max_input_time', ini_get_all('core', false)));
--EXPECT--
string(2) "42"
bool(false)
string(2) "42"
array(3) {
  ["global_value"]=>
  string(2) "42"
  ["local_value"]=>
  string(2) "42"
  ["access"]=>
  int(6)
}
bool(true)
