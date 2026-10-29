--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A nested ternary php accepts: grouped, in the then branch, or a run of ?: alone
--FILE--
<?php
var_dump((1 ? 0 : 3) ? 4 : 5);
var_dump(1 ? 2 : (3 ? 4 : 5));
var_dump(1 ? 2 ? 3 : 4 : 5);
var_dump(0 ?: 0 ?: 7);
var_dump(0 ?: (0 ? 1 : 8));
?>
--EXPECT--
int(5)
int(2)
int(3)
int(7)
int(8)
