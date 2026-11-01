--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A die(...) call is php's exit(); only a call by name says die()
--FILE--
<?php
try {
    die(new stdClass);
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
$byName = 'die';
try {
    $byName([]);
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
var_dump((new ReflectionFunction(die(...)))->getName());
--EXPECT--
exit(): Argument #1 ($status) must be of type string|int, stdClass given
die(): Argument #1 ($status) must be of type string|int, array given
string(4) "exit"
