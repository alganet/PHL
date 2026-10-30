--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An append passed by value refuses before reading its variable
--FILE--
<?php
function byval($v) {}
function byref(&$v) {}
function run($f) {
    try {
        $f();
    } catch (Error $e) {
        echo get_class($e), ": ", $e->getMessage(), "\n";
    }
}
set_error_handler(function ($no, $msg) { echo "warning: $msg\n"; return true; });
run(function () { later($undefined[]); });
run(function () { $s = "str"; later($s[]); });
run(function () { $a = []; later($a["k"][]); });
run(function () { later($undefined[]); echo isset($undefined) ? "set\n" : "unset\n"; });
run(function () { laterref($fresh[]); var_dump($fresh); });
function later($v) {}
function laterref(&$v) {}
--EXPECT--
Error: Cannot use [] for reading
Error: Cannot use [] for reading
warning: Undefined array key "k"
Error: Cannot use [] for reading
Error: Cannot use [] for reading
array(1) {
  [0]=>
  NULL
}
