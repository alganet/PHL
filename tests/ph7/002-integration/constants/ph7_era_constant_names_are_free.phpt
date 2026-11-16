--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7's own constants are gone: define() takes their names
--FILE--
<?php
// php has none of these names, so a program may define every one of them.
$names = ['MAXINT', 'DIR_SEP', 'UTF8', 'UTF-8', 'ISO_8859_1', 'ISO-8859-1', 'PH7_VERSION', 'PH7_ENGINE',
          '__PH7__', '__DATE__', '__TIME__', 'stdin', 'stdout', 'stderr'];
foreach ($names as $n) {
    echo $n, ': ', var_export(defined($n), true), ' ', var_export(define($n, "mine:$n"), true), ' ', constant($n), "\n";
}
var_dump(array_values(array_intersect($names, array_keys(get_defined_constants(true)['Core'] ?? []))));
// the uppercase streams are php's and stay
var_dump(is_resource(STDIN), is_resource(STDOUT), is_resource(STDERR), PHP_INT_MAX, DIRECTORY_SEPARATOR === (PHP_OS_FAMILY === 'Windows' ? '\\' : '/'));
--EXPECT--
MAXINT: false true mine:MAXINT
DIR_SEP: false true mine:DIR_SEP
UTF8: false true mine:UTF8
UTF-8: false true mine:UTF-8
ISO_8859_1: false true mine:ISO_8859_1
ISO-8859-1: false true mine:ISO-8859-1
PH7_VERSION: false true mine:PH7_VERSION
PH7_ENGINE: false true mine:PH7_ENGINE
__PH7__: false true mine:__PH7__
__DATE__: false true mine:__DATE__
__TIME__: false true mine:__TIME__
stdin: false true mine:stdin
stdout: false true mine:stdout
stderr: false true mine:stderr
array(0) {
}
bool(true)
bool(true)
bool(true)
int(9223372036854775807)
bool(true)
