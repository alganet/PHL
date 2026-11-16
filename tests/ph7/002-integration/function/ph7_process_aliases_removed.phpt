--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7's getpid/getuid/getgid/setenv aliases are gone: a program may declare them
--FILE--
<?php
// php has getmypid(), getmyuid(), getmygid() and putenv(); PH7's short aliases
// are gone, so a program may declare those names.
foreach (['getpid', 'getuid', 'getgid', 'setenv'] as $n) {
    echo $n, ': ', var_export(function_exists($n), true), "\n";
}
if (!function_exists('setenv')) { function setenv($k, $v) { return putenv("$k=$v"); } }
var_dump(setenv('PHL_ALIAS_PROBE', 'x'), getenv('PHL_ALIAS_PROBE'));
var_dump(is_int(getmypid()), is_int(getmyuid()), is_int(getmygid()));
var_dump(array_values(array_intersect(['getpid', 'getuid', 'getgid', 'setenv'], get_defined_functions()['internal'])));
--EXPECT--
getpid: false
getuid: false
getgid: false
setenv: false
bool(true)
string(1) "x"
bool(true)
bool(true)
bool(true)
array(0) {
}
