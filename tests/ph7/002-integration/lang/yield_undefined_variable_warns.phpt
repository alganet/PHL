--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A yielded variable that does not exist warns
--FILE--
<?php
set_error_handler(function ($n, $s, $f, $l) { echo "W: $s @$l\n"; return true; });
function g1() { yield $a; }
foreach (g1() as $v) { var_dump($v); }
function g2() { yield $k => 0; }
foreach (g2() as $k => $v) { var_dump($k); }
function g3() { yield 1; yield $late; }
foreach (g3() as $v) { var_dump($v); }
function g4() { yield $arr["k"]; }
foreach (g4() as $v) { var_dump($v); }
function &g5() { yield $byref; }
foreach (g5() as &$v) { $v = 2; }
echo "by-reference generator: silent\n";
function g6() { $x = 1; yield $x; $x++; yield $x; }
foreach (g6() as $v) { echo $v, "\n"; }
--EXPECT--
W: Undefined variable $a @3
NULL
W: Undefined variable $k @5
NULL
int(1)
W: Undefined variable $late @7
NULL
W: Undefined variable $arr @9
W: Trying to access array offset on null @9
NULL
by-reference generator: silent
1
2
