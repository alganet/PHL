--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
[$closure, '__invoke'] as a callback warns for a by-reference parameter given a value
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$t = function(&$arg) {};
call_user_func($t, null);
call_user_func([$t, "__invoke"], null);
call_user_func_array([$t, "__invoke"], [1]);
call_user_func_array($t, [1]);
class K { function m(&$q) {} }
call_user_func([new K, "m"], 1);
$fill = function (&$slot) { $slot = "filled"; };
$value = "kept";
@call_user_func([$fill, '__invoke'], $value);
var_dump($value);
call_user_func_array([$fill, '__invoke'], [&$value]);
var_dump($value);
--EXPECTF--

Warning: {closure:%s:2}(): Argument #1 ($arg) must be passed by reference, value given in %s on line 3

Warning: Closure::__invoke(): Argument #1 ($arg) must be passed by reference, value given in %s on line 4

Warning: Closure::__invoke(): Argument #1 ($arg) must be passed by reference, value given in %s on line 5

Warning: {closure:%s:2}(): Argument #1 ($arg) must be passed by reference, value given in %s on line 6

Warning: K::m(): Argument #1 ($q) must be passed by reference, value given in %s on line 8
string(4) "kept"
string(6) "filled"
