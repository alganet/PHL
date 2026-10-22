--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A date.timezone the configuration gives that names no timezone is refused at startup, with php's warning
--DESCRIPTION--
php's update handler for date.timezone refuses a name the timezone database does
not resolve at startup just as it does at run time. The startup warning reads
"PHP Startup: Invalid date.timezone value '...', using 'UTC' instead", and the
directive keeps its default. PHL refused it only from ini_set(): a `-d` or
php.ini value was kept silently, and ini_get() reported it.
--INI--
display_errors=stderr
display_startup_errors=1
log_errors=0
date.timezone=Bogus/Zone
--FILE--
<?php
var_dump(ini_get('date.timezone'), date_default_timezone_get());
?>
--EXPECT--
Warning: PHP Startup: Invalid date.timezone value 'Bogus/Zone', using 'UTC' instead in Unknown on line 0
string(3) "UTC"
string(3) "UTC"
