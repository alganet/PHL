--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
display_startup_errors off: a startup diagnostic goes to the log copy instead of the display, even with log_errors off
--DESCRIPTION--
php displays a diagnostic raised before the module is up only when
display_startup_errors agrees with display_errors. It logs one whenever
log_errors asks or either of those two is off, so a startup problem is never
lost. display_startup_errors is a plain boolean, unlike display_errors. PHL
displayed startup diagnostics whatever the directive said.
--INI--
display_errors=stderr
display_startup_errors=0
log_errors=0
date.timezone=Bogus/Zone
--FILE--
<?php
var_dump(ini_get('display_startup_errors'), date_default_timezone_get());
?>
--EXPECT--
PHP Warning:  PHP Startup: Invalid date.timezone value 'Bogus/Zone', using 'UTC' instead in Unknown on line 0
string(1) "0"
string(3) "UTC"
