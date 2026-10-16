--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
php's build constants are defined, in php's place in Core and standard
--DESCRIPTION--
PHP_BUILD_DATE (`__DATE__ __TIME__`), PHP_MAXPATHLEN (PATH_MAX, 2048 on
Windows), PHP_FD_SETSIZE, PHP_CLI_PROCESS_TITLE and PASSWORD_ARGON2_PROVIDER
were undefined, so a library that sizes a path check by \PHP_MAXPATHLEN
(symfony/filesystem's exists()) died on the constant. Each is listed where
php's ReflectionExtension lists it.
--FILE--
<?php
foreach (['PHP_BUILD_DATE', 'PHP_MAXPATHLEN', 'PHP_FD_SETSIZE', 'PHP_CLI_PROCESS_TITLE', 'PASSWORD_ARGON2_PROVIDER'] as $c) {
    echo $c, ' ', var_export(defined($c), true), ' ', get_debug_type(constant($c)), "\n";
}
var_dump(PHP_MAXPATHLEN >= 1024, PHP_FD_SETSIZE >= 64, PASSWORD_ARGON2_PROVIDER, (bool)preg_match('/^[A-Z][a-z]{2} [ \d]\d \d{4} \d\d:\d\d:\d\d$/', PHP_BUILD_DATE));
$core = array_keys((new ReflectionExtension('Core'))->getConstants());
$want = ['PHP_VERSION_ID', 'PHP_BUILD_DATE', 'PHP_EOL', 'PHP_MAXPATHLEN', 'PHP_INT_SIZE', 'PHP_FD_SETSIZE', 'PHP_BINARY', 'PHP_CLI_PROCESS_TITLE'];
echo implode(' ', array_values(array_intersect($core, $want))), "\n";
$std = array_keys((new ReflectionExtension('standard'))->getConstants());
echo implode(' ', array_values(array_intersect($std, ['PASSWORD_ARGON2ID', 'PASSWORD_ARGON2_PROVIDER', 'PASSWORD_ARGON2_DEFAULT_MEMORY_COST']))), "\n";
var_dump(array_key_exists('PHP_MAXPATHLEN', get_defined_constants(true)['Core']));
--EXPECT--
PHP_BUILD_DATE true string
PHP_MAXPATHLEN true int
PHP_FD_SETSIZE true int
PHP_CLI_PROCESS_TITLE true bool
PASSWORD_ARGON2_PROVIDER true string
bool(true)
bool(true)
string(8) "standard"
bool(true)
PHP_VERSION_ID PHP_BUILD_DATE PHP_EOL PHP_MAXPATHLEN PHP_INT_SIZE PHP_FD_SETSIZE PHP_BINARY PHP_CLI_PROCESS_TITLE
PASSWORD_ARGON2ID PASSWORD_ARGON2_PROVIDER PASSWORD_ARGON2_DEFAULT_MEMORY_COST
bool(true)
