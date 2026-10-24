--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An explicit null in a nullable int parameter is that parameter's default, not zero
--FILE--
<?php
var_dump(substr_count('aaa', 'a', 0, null), substr_count('abab', 'ab', 1, null));
// The clock fills a null month, day or year; hour, minute and second are pinned.
var_dump(mktime(12, 0, 0, null, null, null) === mktime(12, 0, 0));
var_dump(gmmktime(12, 0, 0, 6, null, 2020) === gmmktime(12, 0, 0, 6, (int)gmdate('j'), 2020));
$nlt_level = error_reporting();
var_dump(error_reporting(null) === $nlt_level, error_reporting() === $nlt_level);
--EXPECT--
int(3)
int(1)
bool(true)
bool(true)
bool(true)
bool(true)
