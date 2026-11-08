--TEST--
spl_autoload_register() refuses spl_autoload_call() named as a string
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
foreach (['spl_autoload_call', '\spl_autoload_call', 'SPL_AUTOLOAD_CALL', spl_autoload_call(...), Closure::fromCallable('spl_autoload_call'), 'spl_autoload'] as $cb) {
    try {
        var_dump(spl_autoload_register($cb));
    } catch (\ValueError $e) {
        echo get_class($e), ': ', $e->getMessage(), "\n";
    }
}
var_dump(count(spl_autoload_functions()));
--EXPECT--
ValueError: spl_autoload_register(): Argument #1 ($callback) must not be the spl_autoload_call() function
ValueError: spl_autoload_register(): Argument #1 ($callback) must not be the spl_autoload_call() function
ValueError: spl_autoload_register(): Argument #1 ($callback) must not be the spl_autoload_call() function
bool(true)
bool(true)
bool(true)
int(3)
