--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A pipe returned by reference is the call it stands for
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
function &rf($x) { static $s = []; $s[] = $x; return $s; }
function id($x) { return $x; }
function &a() { return "v" |> strtoupper(...); }
function &b() { return "v" |> rf(...); }
function &c() { return "v" |> (fn($x) => $x . "!"); }
function &d() { return "v" |> id(...) |> rf(...); }
var_dump(a(), count(b()), c(), count(d()));
$r = &b(); $r[] = 'extra'; var_dump(count(b()));
function &get_ref($_): string { static $a = "original"; $a .= " " . $_; return $a; }
function &test_pipe_ref(): string { return "input" |> get_ref(...); }
$ref = &test_pipe_ref();
echo "Before: " . $ref . "\n";
$ref = "changed";
echo "After: " . test_pipe_ref() . "\n";
--EXPECTF--

Notice: Only variable references should be returned by reference in %s on line 4

Notice: Only variable references should be returned by reference in %s on line 6
string(1) "V"
int(1)
string(2) "v!"
int(2)
int(5)
Before: original input
After: changed input
