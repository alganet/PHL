--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A builtin judges a callback argument before a later argument's type
--FILE--
<?php
$cases = [
    fn() => array_map('nope', 0),
    fn() => array_map('strlen', 0),
    fn() => array_map(null, 0),
    fn() => array_map([new stdClass, 'x'], 'y'),
    fn() => array_filter(0, 'nope'),
    fn() => call_user_func_array('nope', 0),
    fn() => call_user_func_array('strlen', 0),
    fn() => array_reduce(0, 'nope'),
    fn() => iterator_apply(new ArrayIterator([]), 'nope', 5),
    fn() => usort($u, 'nope'),
];
foreach ($cases as $i => $c) {
    try { $c(); echo "$i ok\n"; } catch (Throwable $e) { echo "$i ", get_class($e), ": ", $e->getMessage(), "\n"; }
}

--EXPECT--
0 TypeError: array_map(): Argument #1 ($callback) must be a valid callback or null, function "nope" not found or invalid function name
1 TypeError: array_map(): Argument #2 ($array) must be of type array, int given
2 TypeError: array_map(): Argument #2 ($array) must be of type array, int given
3 TypeError: array_map(): Argument #1 ($callback) must be a valid callback or null, class stdClass does not have a method "x"
4 TypeError: array_filter(): Argument #1 ($array) must be of type array, int given
5 TypeError: call_user_func_array(): Argument #1 ($callback) must be a valid callback, function "nope" not found or invalid function name
6 TypeError: call_user_func_array(): Argument #2 ($args) must be of type array, int given
7 TypeError: array_reduce(): Argument #1 ($array) must be of type array, int given
8 TypeError: iterator_apply(): Argument #2 ($callback) must be a valid callback, function "nope" not found or invalid function name
9 TypeError: usort(): Argument #1 ($array) must be of type array, null given
