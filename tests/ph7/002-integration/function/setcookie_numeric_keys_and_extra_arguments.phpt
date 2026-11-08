--TEST--
setcookie() and setrawcookie() refuse numeric option keys and extra arguments after an options array as php does
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
ob_start();
foreach (['setcookie', 'setrawcookie'] as $fn) {
    try {
        $fn('name2', 'value2', [0 => 'numeric_key']);
    } catch (\ValueError $e) {
        echo get_class($e), ': ', $e->getMessage(), "\n";
    }
    try {
        $fn('name2', 'value2', ['path' => '/', 7 => 'x']);
    } catch (\ValueError $e) {
        echo get_class($e), ': ', $e->getMessage(), "\n";
    }
    try {
        $fn('name4', 'value4', [], "path", "domain.tld", true, true);
    } catch (\ArgumentCountError $e) {
        echo get_class($e), ': ', $e->getMessage(), "\n";
    }
    try {
        $fn('name4', 'value4', ['bogus' => 1], "path");
    } catch (\Error $e) {
        echo get_class($e), ': ', $e->getMessage(), "\n";
    }
}
var_dump(headers_list());
--EXPECT--
ValueError: setcookie(): option array cannot have numeric keys
ValueError: setcookie(): option array cannot have numeric keys
ArgumentCountError: setcookie(): Expects exactly 3 arguments when argument #3 ($expires_or_options) is an array
ArgumentCountError: setcookie(): Expects exactly 3 arguments when argument #3 ($expires_or_options) is an array
ValueError: setrawcookie(): option array cannot have numeric keys
ValueError: setrawcookie(): option array cannot have numeric keys
ArgumentCountError: setrawcookie(): Expects exactly 3 arguments when argument #3 ($expires_or_options) is an array
ArgumentCountError: setrawcookie(): Expects exactly 3 arguments when argument #3 ($expires_or_options) is an array
array(0) {
}
