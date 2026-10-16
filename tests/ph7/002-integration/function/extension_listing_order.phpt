--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
date's sun functions and Core's syslog directives list in php's order
--DESCRIPTION--
An extension lists its functions and ini directives in php's registration
order: date_sunrise() and date_sunset() before date_sun_info() (the stub's
order), and the three syslog.* directives -- main.c's table -- before the
engine's error_reporting and zend.assertions.
--FILE--
<?php
$date = array_keys((new ReflectionExtension('date'))->getFunctions());
echo implode(' ', array_values(array_intersect($date, ['date_sunrise', 'date_sunset', 'date_sun_info']))), "\n";
echo implode(' ', array_values(array_intersect(get_extension_funcs('date'), ['date_sunrise', 'date_sunset', 'date_sun_info']))), "\n";
$ini = array_keys((new ReflectionExtension('Core'))->getINIEntries());
echo implode(' ', array_values(array_intersect($ini, ['allow_url_include', 'syslog.facility', 'syslog.ident', 'syslog.filter', 'error_reporting', 'zend.assertions']))), "\n";
--EXPECT--
date_sunrise date_sunset date_sun_info
date_sunrise date_sunset date_sun_info
allow_url_include syslog.facility syslog.ident syslog.filter error_reporting zend.assertions
