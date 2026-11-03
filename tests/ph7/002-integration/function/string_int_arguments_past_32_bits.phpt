--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
String functions read a length, limit or mode past 32 bits as the whole int
--FILE--
<?php
/* A value that only fits in 64 bits is huge (or hugely negative), never the
 * small number its low 32 bits spell: 4294967297 is not 1. */
$values = [4294967296, 4294967297, -4294967295, PHP_INT_MAX];
$calls = [
    'strncmp' => fn($n) => strncmp("abc", "abd", $n),
    'strncasecmp' => fn($n) => strncasecmp("abc", "ABD", $n),
    'explode' => fn($n) => explode(",", "a,b,c", $n),
    'str_split' => fn($n) => str_split("abc", $n),
    'wordwrap' => fn($n) => wordwrap("aa bb cc", $n, "\n", true),
    'count_chars' => fn($n) => count_chars("ab", $n),
    'str_pad' => fn($n) => str_pad("a", 3, "-", $n),
];
foreach ($calls as $name => $call) {
    foreach ($values as $n) {
        try {
            echo "$name($n): ", json_encode($call($n)), "\n";
        } catch (ValueError $e) {
            echo "$name($n): ", $e->getMessage(), "\n";
        }
    }
}
--EXPECT--
strncmp(4294967296): -1
strncmp(4294967297): -1
strncmp(-4294967295): strncmp(-4294967295): strncmp(): Argument #3 ($length) must be greater than or equal to 0
strncmp(9223372036854775807): -1
strncasecmp(4294967296): -1
strncasecmp(4294967297): -1
strncasecmp(-4294967295): strncasecmp(-4294967295): strncasecmp(): Argument #3 ($length) must be greater than or equal to 0
strncasecmp(9223372036854775807): -1
explode(4294967296): ["a","b","c"]
explode(4294967297): ["a","b","c"]
explode(-4294967295): []
explode(9223372036854775807): ["a","b","c"]
str_split(4294967296): ["abc"]
str_split(4294967297): ["abc"]
str_split(-4294967295): str_split(-4294967295): str_split(): Argument #2 ($length) must be greater than 0
str_split(9223372036854775807): ["abc"]
wordwrap(4294967296): "aa bb cc"
wordwrap(4294967297): "aa bb cc"
wordwrap(-4294967295): "\na\na\n\nb\nb\n\nc\nc"
wordwrap(9223372036854775807): "aa bb cc"
count_chars(4294967296): count_chars(4294967296): count_chars(): Argument #2 ($mode) must be between 0 and 4 (inclusive)
count_chars(4294967297): count_chars(4294967297): count_chars(): Argument #2 ($mode) must be between 0 and 4 (inclusive)
count_chars(-4294967295): count_chars(-4294967295): count_chars(): Argument #2 ($mode) must be between 0 and 4 (inclusive)
count_chars(9223372036854775807): count_chars(9223372036854775807): count_chars(): Argument #2 ($mode) must be between 0 and 4 (inclusive)
str_pad(4294967296): str_pad(4294967296): str_pad(): Argument #4 ($pad_type) must be STR_PAD_LEFT, STR_PAD_RIGHT, or STR_PAD_BOTH
str_pad(4294967297): str_pad(4294967297): str_pad(): Argument #4 ($pad_type) must be STR_PAD_LEFT, STR_PAD_RIGHT, or STR_PAD_BOTH
str_pad(-4294967295): str_pad(-4294967295): str_pad(): Argument #4 ($pad_type) must be STR_PAD_LEFT, STR_PAD_RIGHT, or STR_PAD_BOTH
str_pad(9223372036854775807): str_pad(9223372036854775807): str_pad(): Argument #4 ($pad_type) must be STR_PAD_LEFT, STR_PAD_RIGHT, or STR_PAD_BOTH
