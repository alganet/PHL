--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A variable-variable argument is read for a by-value parameter and created for a by-reference one
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
function byValue($a, $b) {}
function byRef(&$x) { $x = 7; }
function mixed($a, &$b, $c) { var_dump($b); }

$name = "zz";
byValue(0, $$name);
var_dump(isset($zz));
byRef($$name);
var_dump($zz);

$empty = "";
byValue(0, $$empty);
byRef($$empty);
var_dump(${""});

mixed(1, $$name, $$undefinedName);
later(2, $$nope);
function later($a, $b) { var_dump($b); }
--EXPECTF--

Warning: Undefined variable $zz in %s on line 7
bool(false)
int(7)

Warning: Undefined variable $ in %s on line 13
int(7)

Warning: Undefined variable $undefinedName in %s on line 17
int(7)

Warning: Undefined variable $nope in %s on line 18
int(7)
