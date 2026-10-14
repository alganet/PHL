--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A global statement in the global scope still binds its name: a missing global exists afterwards as null
--FILE--
<?php
set_error_handler(function ($n, $s, $f, $l) { echo "E$n: $s @$l\n"; return true; });
global $g;
var_dump($g, isset($g), array_key_exists('g', get_defined_vars()), array_key_exists('g', $GLOBALS));
$h = 5;
global $h;
var_dump($h);
$n = 'dyn';
global $$n;
var_dump(array_key_exists('dyn', get_defined_vars()));
function f() { global $g, $late; $late = 7; return $g; }
var_dump(f(), $late);
?>
--EXPECT--
NULL
bool(false)
bool(true)
bool(true)
int(5)
bool(true)
NULL
int(7)
