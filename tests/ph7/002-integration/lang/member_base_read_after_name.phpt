--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A property or method of a plain variable reads it after a computed name that runs code
--FILE--
<?php
class K { function __construct(public $v = 1) {} function m() { return $this->v; } }
function g() { global $o; $o = new K(8); return "v"; }
function h() { global $o; $o = new K(9); return "m"; }
function f() { echo "f;"; return "p"; }
$o = new K;
echo $o->{g()}, "\n";
$o = new K;
echo $o->{h()}(), "\n";
set_error_handler(function ($no, $msg) { echo "[$msg]"; return true; });
echo $u->{f()}, "\n";
$o = new K;
$o->{g() === "v" ? "v" : "x"} .= "z";
echo $o->v, "\n";
--EXPECT--
8
9
f;[Undefined variable $u][Attempt to read property "p" on null]
8z
