--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
TRUE, FALSE and NULL are defined constants in any spelling
--DESCRIPTION--
php's three keyword constants are Core constants as well as literals:
defined() and constant() find them whatever their case and with a leading
backslash, get_defined_constants() lists them in Core after
DEBUG_BACKTRACE_IGNORE_ARGS, and ReflectionConstant reads them. Here they
were literals only, and constant('TRUE') was an undefined constant.
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "warning: $msg\n"; return true; });
var_dump(defined('TRUE'), defined('true'), defined('True'), defined('\TRUE'), defined('NULL'), defined('false'));
var_dump(constant('TRUE'), constant('null'), constant('False'), constant('\true'));
$c = get_defined_constants(true)['Core'];
var_dump(array_key_exists('TRUE', $c), array_key_exists('NULL', $c), $c['FALSE'], array_key_exists('true', $c));
$k = array_keys($c);
echo implode(' ', array_values(array_intersect($k, ['DEBUG_BACKTRACE_IGNORE_ARGS', 'TRUE', 'FALSE', 'NULL', 'PHP_VERSION']))), "\n";
var_dump((new ReflectionConstant('TRUE'))->getValue(), (new ReflectionConstant('null'))->getValue());
var_dump(define('true', 1), define('False', 1));
var_dump(defined('Foo\TRUE'), true, \TRUE, FALSE === false);
--EXPECT--
bool(true)
bool(true)
bool(true)
bool(true)
bool(true)
bool(true)
bool(true)
NULL
bool(false)
bool(true)
bool(true)
bool(true)
bool(false)
bool(false)
DEBUG_BACKTRACE_IGNORE_ARGS TRUE FALSE NULL PHP_VERSION
bool(true)
NULL
warning: Constant true already defined, this will be an error in PHP 9
warning: Constant False already defined, this will be an error in PHP 9
bool(false)
bool(false)
bool(false)
bool(true)
bool(true)
bool(true)
