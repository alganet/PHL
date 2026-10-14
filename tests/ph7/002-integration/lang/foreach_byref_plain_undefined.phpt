--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference foreach over an undefined plain variable warns and leaves it undefined, and still writes through a defined one
--FILE--
<?php
set_error_handler(function ($n, $s, $f, $l) { echo "E$n: $s @$l\n"; return true; });
foreach ($x as &$v) {}
var_dump(array_key_exists('x', get_defined_vars()));
$a = [1, 2];
foreach ($a as $k => &$v) { if ($k === 0) { $a[] = 3; } $v *= 10; }
unset($v);
echo implode(',', $a), "\n";
function f() { $l = [1]; foreach ($l as &$e) { $e = 7; } return $l; }
echo f()[0], "\n";
$r = [1, 2];
$alias = &$r;
foreach ($alias as &$v) { $v = 0; }
unset($v);
echo implode(',', $r), "\n";
?>
--EXPECT--
E2: Undefined variable $x @3
E2: foreach() argument must be of type array|object, null given @3
bool(false)
10,20,30
7
0,0
