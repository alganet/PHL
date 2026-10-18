--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
disable_functions removes each listed internal function from the function table
--INI--
display_errors=1
log_errors=0
display_startup_errors=1
disable_functions=strrev,,ucfirst , nosuch,LCFIRST,array_map,tempnam,exit
--FILE--
<?php
// disable_functions splits on spaces and commas and DELETES each named
// internal function by its exact lower-case key: undefined to a call, to
// function_exists(), to callables and to get_defined_functions(), and free
// for a program to declare. exit cannot go; the directive is SYSTEM-only.
var_dump(ini_get('disable_functions'));
var_dump(function_exists('strrev'), function_exists('ucfirst'), function_exists('lcfirst'),
    function_exists('tempnam'), is_callable('array_map'), function_exists('glob'));
var_dump(array_values(array_intersect(['strrev', 'ucfirst', 'array_map', 'strtoupper'],
    get_defined_functions()['internal'])));
try { strrev('ab'); } catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
try { call_user_func('array_map', 'strtoupper', ['a']); } catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
try { new ReflectionFunction('ucfirst'); } catch (ReflectionException $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
var_dump(ini_set('disable_functions', ''), ini_get_all(null, true)['disable_functions']['access']);
if (true) { function strrev($s) { return "user strrev($s)"; } }
echo strrev('ab'), "\n";
if (true) { function tempnam($d, $p) { return "user tempnam"; } }
echo tempnam('.', 'x'), "\n";
--EXPECT--

Warning: Cannot disable function exit() in Unknown on line 0
string(55) "strrev,,ucfirst , nosuch,LCFIRST,array_map,tempnam,exit"
bool(false)
bool(false)
bool(true)
bool(false)
bool(false)
bool(true)
array(1) {
  [0]=>
  string(10) "strtoupper"
}
Error: Call to undefined function strrev()
TypeError: call_user_func(): Argument #1 ($callback) must be a valid callback, function "array_map" not found or invalid function name
ReflectionException: Function ucfirst() does not exist
bool(false)
int(4)
user strrev(ab)
user tempnam
