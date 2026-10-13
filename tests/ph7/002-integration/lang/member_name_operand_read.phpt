--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A member name written as an expression is a plain read in isset(), empty() and ?? contexts
--FILE--
<?php
set_error_handler(function ($n, $s, $f, $l) { echo "E$n: $s @$l\n"; return true; });
class K { public static $p = 'kp'; }
$k = 'K';
$o = new stdClass;
$o->p = 1;
var_dump(isset($o->$n));
var_dump(isset($o->{$n}));
var_dump($o->$n ?? 'd');
var_dump(empty($o->$n));
var_dump(isset($o?->$n));
var_dump(isset($k::$$n));
var_dump($k::$$n ?? 'e');
var_dump(isset($o->$n->x));
$q = 'p';
var_dump(isset($o->$q), $o->$q ?? 'f', isset($o->zz), $o->zz ?? 'g');
?>
--EXPECT--
E2: Undefined variable $n @7
bool(false)
E2: Undefined variable $n @8
bool(false)
E2: Undefined variable $n @9
string(1) "d"
E2: Undefined variable $n @10
bool(true)
E2: Undefined variable $n @11
bool(false)
E2: Undefined variable $n @12
bool(false)
E2: Undefined variable $n @13
string(1) "e"
E2: Undefined variable $n @14
bool(false)
bool(true)
int(1)
bool(false)
string(1) "g"
