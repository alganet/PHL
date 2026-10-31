--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
yield reads a plain variable key after its value
--FILE--
<?php
set_error_handler(function ($no, $str) { echo "warning: $str\n"; return true; });
function g() { yield $a => $b; }
foreach (g() as $k => $v) { var_dump($k, $v); }
function h() { yield f1() => f2(); }
function f1() { echo "key\n"; return 1; } function f2() { echo "value\n"; return 2; }
foreach (h() as $k => $v) { var_dump($k, $v); }
function i() { $k = 1; yield $k => $k = 5; }
foreach (i() as $k => $v) { var_dump($k, $v); }
function j() { $k = "kk"; $v = "vv"; $x = yield $k => $v; echo "sent $x\n"; }
$gen = j(); var_dump($gen->key(), $gen->current()); $gen->send("S");
function &r() { $v = 3; yield "k" => $v; }
foreach (r() as $k => &$v) { var_dump($k, $v); }
function m() { yield $u => f2(); }
foreach (m() as $k => $v) { var_dump($k, $v); }
--EXPECT--
warning: Undefined variable $b
warning: Undefined variable $a
NULL
NULL
key
value
int(1)
int(2)
int(5)
int(5)
string(2) "kk"
string(2) "vv"
sent S
string(1) "k"
int(3)
value
warning: Undefined variable $u
NULL
int(2)
