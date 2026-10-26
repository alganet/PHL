--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A subscript read of a plain variable reads it after an index that runs code
--FILE--
<?php
function g() { global $q; $q = [8]; return 0; }
function f() { echo "f;"; return 0; }
$q = [1];
echo $q[g()], "\n";
$q = [1];
echo $q[g()] + $q[g()], "\n";
set_error_handler(function ($no, $msg) { echo "[$msg]"; return true; });
echo $u[f()], "\n";
$a = [1, 2];
$i = 0;
echo $a[$i++], $i, "\n";
$a = [1];
$a[f()] = 5;
$a[f()]++;
echo $a[0], "\n";
--EXPECT--
8
16
f;[Undefined variable $u][Trying to access array offset on null]
11
f;f;6
