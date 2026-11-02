--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A builtin php compiles to its own opcode reports the line its arguments ended on
--FILE--
<?php
namespace {
    function line(callable $f) {
        try { $f(); } catch (Throwable $e) { echo get_class($e), " ", $e->getLine(), "\n"; }
    }
    set_error_handler(function ($no, $msg, $file, $line) { echo "warning $line\n"; return true; });
    line(fn() => strlen(
        []
    ));
    line(fn() => count(
        5
    ));
    line(fn() => get_class(
        1
    ));
    line(fn() => array_key_exists(
        [], []
    ));
    line(fn() => call_user_func(
        "no_such_function"
    ));
    line(fn() => call_user_func_array(
        "no_such_function", []
    ));
    line(fn() => strval(
        []
    ));
    // a builtin php does not specialize stands on its name
    line(fn() => str_repeat(
        "x", -1
    ));
    // a fully qualified name is specialized too
    line(fn() => \strlen(
        []
    ));
}
namespace N {
    // unqualified inside a namespace, the name is resolved at run time
    \line(fn() => strlen(
        []
    ));
}
?>
--EXPECT--
TypeError 8
TypeError 11
TypeError 14
TypeError 17
TypeError 20
TypeError 23
warning 26
ValueError 29
TypeError 34
TypeError 39
