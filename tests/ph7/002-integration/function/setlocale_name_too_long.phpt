--TEST--
setlocale() refuses a candidate name of 255 bytes or more with php's warning, then tries the next
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
var_dump(setlocale(LC_ALL, str_repeat("A", 255)));
var_dump(setlocale(LC_ALL, [str_repeat("B", 300), "C"]));
var_dump(setlocale(LC_ALL, str_repeat("A", 256), "C"));
?>
--EXPECTF--
Warning: setlocale(): Specified locale name is too long in %s on line %d
bool(false)

Warning: setlocale(): Specified locale name is too long in %s on line %d
string(1) "C"

Warning: setlocale(): Specified locale name is too long in %s on line %d
string(1) "C"
