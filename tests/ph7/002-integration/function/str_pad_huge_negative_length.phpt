--TEST--
str_pad() compares the whole 64-bit length, so a huge negative one returns the input
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
foreach ([-PHP_INT_MAX, PHP_INT_MIN, -1, 0, 3, 4, 6] as $n) {
    var_dump(str_pad("abc", $n, "=", STR_PAD_BOTH), str_pad("", $n));
}
?>
--EXPECT--
string(3) "abc"
string(0) ""
string(3) "abc"
string(0) ""
string(3) "abc"
string(0) ""
string(3) "abc"
string(0) ""
string(3) "abc"
string(3) "   "
string(4) "abc="
string(4) "    "
string(6) "=abc=="
string(6) "      "
