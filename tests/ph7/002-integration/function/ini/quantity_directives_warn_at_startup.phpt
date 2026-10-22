--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A quantity-typed directive the configuration gives a bad number warns at startup, and keeps the value as written
--INI--
display_errors=stderr
display_startup_errors=1
log_errors=0
max_input_time=abc
--FILE--
<?php
var_dump(ini_get('max_input_time'));
?>
--EXPECT--
Warning: Invalid "max_input_time" setting. Invalid quantity "abc": no valid leading digits, interpreting as "0" for backwards compatibility in Unknown on line 0
string(3) "abc"
