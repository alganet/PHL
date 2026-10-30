--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference function returning a by-reference function's answer says nothing more
--FILE--
<?php
set_error_handler(function ($no, $msg, $file, $line) { echo "[$no] $msg @$line\n"; return true; });
function byValue() { return 100; }
function &constByRef() { return 100; }
function &varByRef() { static $s = 0; return $s; }
function &passOn($f) { return $f(); }
class K { function &m() { return 2; } }
function &method() { return (new K)->m(); }
function &arith() { return constByRef() + 1; }

echo "-- by-value callee: the outer return notices\n";
$x = &passOn('byValue');
var_dump($x);
echo "-- by-ref callee without a variable: only the callee notices\n";
$x = &passOn('constByRef');
var_dump($x);
echo "-- by-ref callee with a variable: silent, and still bound\n";
$x = &passOn('varByRef');
$x = 9;
var_dump(varByRef());
echo "-- a method declared by reference\n";
var_dump(method());
echo "-- an expression over the answer is no reference\n";
var_dump(arith());
?>
--EXPECT--
-- by-value callee: the outer return notices
[8] Only variable references should be returned by reference @6
int(100)
-- by-ref callee without a variable: only the callee notices
[8] Only variable references should be returned by reference @4
int(100)
-- by-ref callee with a variable: silent, and still bound
int(9)
-- a method declared by reference
[8] Only variable references should be returned by reference @7
int(2)
-- an expression over the answer is no reference
[8] Only variable references should be returned by reference @4
[8] Only variable references should be returned by reference @9
int(101)
