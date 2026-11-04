--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Limits, sizes, modes and selectors past 32 bits are read as the whole int
--FILE--
<?php
/* 4294967297 is not 1: a value only 64 bits hold is huge (or hugely negative)
 * wherever php reads the whole int. */
function second() { return func_get_arg(4294967296); }
$values = [4294967296, 4294967297, PHP_INT_MAX];
$calls = [
    'preg_split' => fn($n) => preg_split('/,/', "a,b,c", $n),
    'preg_replace' => fn($n) => preg_replace('/a/', 'x', "aaa", $n),
    'preg_replace_callback' => fn($n) => preg_replace_callback('/a/', fn($m) => 'x', "aaa", $n),
    'count' => fn($n) => count([1, [2]], $n),
    'array_chunk' => fn($n) => array_chunk([1, 2, 3], $n),
    'parse_url' => fn($n) => parse_url("http://h/p", $n),
    'func_get_arg' => fn($n) => second(1, 2),
    'trigger_error' => fn($n) => trigger_error("m", $n + 256),
];
foreach ($calls as $name => $call) {
    foreach ($values as $n) {
        try {
            echo "$name($n): ", json_encode($call($n)), "\n";
        } catch (Error $e) {
            echo "$name($n): ", get_class($e), ": ", $e->getMessage(), "\n";
        }
    }
}
--EXPECT--
preg_split(4294967296): ["a","b","c"]
preg_split(4294967297): ["a","b","c"]
preg_split(9223372036854775807): ["a","b","c"]
preg_replace(4294967296): "xxx"
preg_replace(4294967297): "xxx"
preg_replace(9223372036854775807): "xxx"
preg_replace_callback(4294967296): "xxx"
preg_replace_callback(4294967297): "xxx"
preg_replace_callback(9223372036854775807): "xxx"
count(4294967296): count(4294967296): ValueError: count(): Argument #2 ($mode) must be either COUNT_NORMAL or COUNT_RECURSIVE
count(4294967297): count(4294967297): ValueError: count(): Argument #2 ($mode) must be either COUNT_NORMAL or COUNT_RECURSIVE
count(9223372036854775807): count(9223372036854775807): ValueError: count(): Argument #2 ($mode) must be either COUNT_NORMAL or COUNT_RECURSIVE
array_chunk(4294967296): [[1,2,3]]
array_chunk(4294967297): [[1,2,3]]
array_chunk(9223372036854775807): [[1,2,3]]
parse_url(4294967296): parse_url(4294967296): ValueError: parse_url(): Argument #2 ($component) must be a valid URL component identifier, 4294967296 given
parse_url(4294967297): parse_url(4294967297): ValueError: parse_url(): Argument #2 ($component) must be a valid URL component identifier, 4294967297 given
parse_url(9223372036854775807): parse_url(9223372036854775807): ValueError: parse_url(): Argument #2 ($component) must be a valid URL component identifier, 9223372036854775807 given
func_get_arg(4294967296): func_get_arg(4294967296): ValueError: func_get_arg(): Argument #1 ($position) must be less than the number of the arguments passed to the currently executed function
func_get_arg(4294967297): func_get_arg(4294967297): ValueError: func_get_arg(): Argument #1 ($position) must be less than the number of the arguments passed to the currently executed function
func_get_arg(9223372036854775807): func_get_arg(9223372036854775807): ValueError: func_get_arg(): Argument #1 ($position) must be less than the number of the arguments passed to the currently executed function
trigger_error(4294967296): trigger_error(4294967296): ValueError: trigger_error(): Argument #2 ($error_level) must be one of E_USER_ERROR, E_USER_WARNING, E_USER_NOTICE, or E_USER_DEPRECATED
trigger_error(4294967297): trigger_error(4294967297): ValueError: trigger_error(): Argument #2 ($error_level) must be one of E_USER_ERROR, E_USER_WARNING, E_USER_NOTICE, or E_USER_DEPRECATED
trigger_error(9223372036854775807): trigger_error(9223372036854775807): TypeError: trigger_error(): Argument #2 ($error_level) must be of type int, float given
