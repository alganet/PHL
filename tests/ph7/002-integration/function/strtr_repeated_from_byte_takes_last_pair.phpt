--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
strtr() with three arguments: a byte $from repeats is replaced by its LAST partner, over the shorter of the two strings
--FILE--
<?php
/* php builds a byte table from the first min(strlen($from), strlen($to))
 * pairs, in order, so a later pair for the same byte overrides an earlier one.
 * This engine searched $from for the first occurrence and used that pair. */
var_dump(strtr("aab", "aa", "xy"));
var_dump(strtr("aab", "aba", "xyz"));
var_dump(strtr("abc", "aa", "12"));
var_dump(strtr("0", "00", "ab"));
var_dump(strtr("012atm", 10.1234567e10, "atm"));
var_dump(strtr("abcabc", "abca", "1234"));
var_dump(strtr("abc", "aaaa", "12"));
var_dump(strtr("\x00\xff", "\xff\x00\xff", "abc"));
?>
--EXPECT--
string(3) "yyb"
string(3) "zzy"
string(3) "2bc"
string(1) "b"
string(6) "tm2atm"
string(6) "423423"
string(3) "2bc"
string(2) "bc"
