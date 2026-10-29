--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
`null`, `true` and `false` before `::` are a class name, not the value
--FILE--
<?php
foreach (['null::E', 'TRUE::f()', 'false::$p'] as $src) {
    try {
        eval("return $src;");
    } catch (Error $e) {
        echo get_class($e), ": ", $e->getMessage(), "\n";
    }
}
echo null::class, " ", False::class, "\n";
var_dump(null, true, false);
--EXPECT--
Error: Class "null" not found
Error: Class "TRUE" not found
Error: Class "false" not found
null False
NULL
bool(true)
bool(false)
