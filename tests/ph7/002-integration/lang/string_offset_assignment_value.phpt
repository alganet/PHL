--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A string-offset assignment's value is the byte it wrote
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "[$msg]\n"; return true; });
$r = "abcdef";
$b = $r[3] = "xyz";
var_dump($b, $r);
$s = "xyz";
$b = $r[1] = $r[5] = $s;      // the inner store's value is already one byte
var_dump($b, $r, $s);
var_dump($r[0] = "QQ");
$b = $r[9] = 12;              // padded, and the value is the byte "1"
var_dump($b, $r);
$b = $r[-1] = "end";
var_dump($b, $r);
$b = $r[-99] = "zz";          // nothing written, the value is null
var_dump($b, $r);
$t = "abc";
var_dump($t[5] ??= "xy", $t);
?>
--EXPECT--
[Only the first byte will be assigned to the string offset]
string(1) "x"
string(6) "abcxef"
[Only the first byte will be assigned to the string offset]
string(1) "x"
string(6) "axcxex"
string(3) "xyz"
[Only the first byte will be assigned to the string offset]
string(1) "Q"
[Only the first byte will be assigned to the string offset]
string(1) "1"
string(10) "Qxcxex   1"
[Only the first byte will be assigned to the string offset]
string(1) "e"
string(10) "Qxcxex   e"
[Illegal string offset -99]
NULL
string(10) "Qxcxex   e"
[Only the first byte will be assigned to the string offset]
string(1) "x"
string(6) "abc  x"
