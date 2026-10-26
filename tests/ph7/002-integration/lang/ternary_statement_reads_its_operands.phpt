--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A ternary whose value is dropped still reads its operands
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo $msg, "\n"; return true; });
$a ? 1 : 2;
1 ? $b : 2;
0 ? 1 : $c;
$x = 1;
$x ?: $d;
$a ?: print "else\n";
($a ?: 2);
var_dump(isset($a), isset($b), isset($c));
--EXPECT--
Undefined variable $a
Undefined variable $b
Undefined variable $c
Undefined variable $a
else
Undefined variable $a
bool(false)
bool(false)
bool(false)
