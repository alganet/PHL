--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A skipped builtin parameter with no stated default must be passed explicitly
--FILE--
<?php
foreach ([
    fn() => array_keys([], strict: true),
    fn() => mt_rand(max: 5),
    fn() => array_keys(strict: true),
    fn() => str_pad(length: 5, string: 'x'),
] as $f) {
    try { var_dump($f()); } catch (ArgumentCountError $e) { echo $e->getMessage(), "\n"; }
}
--EXPECT--
array_keys(): Argument #2 ($filter_value) must be passed explicitly, because the default value is not known
mt_rand(): Argument #1 ($min) must be passed explicitly, because the default value is not known
array_keys(): Argument #1 ($array) not passed
string(5) "x    "
