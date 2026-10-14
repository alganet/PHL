--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
html_errors is off under the CLI
--DESCRIPTION--
php's own default for html_errors is on, and its CLI turns it off before any
php.ini is read, so a command-line run reads "0" and prints text diagnostics.
--FILE--
<?php
var_dump(ini_get('html_errors'));
?>
--EXPECT--
string(1) "0"
