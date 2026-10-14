--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-value foreach reads its container: an undefined variable warns and is not created
--FILE--
<?php
set_error_handler(function ($n, $s, $f, $l) { echo "E$n: $s @$l\n"; return true; });
foreach ($x as $v) {}
var_dump(isset($x), array_key_exists('x', get_defined_vars()));
foreach ($y as $k => $v) {}
function f() { foreach ($z as $v) {} return array_key_exists('z', get_defined_vars()); }
var_dump(f());
foreach (@$w as $v) {}
foreach ($u ?? [] as $v) {}
$a = [1, 2];
foreach ($a as $v) { $a[] = 3; }
echo count($a), "\n";
foreach ($a as &$r) { $r *= 2; }
unset($r);
echo implode(',', $a), "\n";
?>
--EXPECT--
E2: Undefined variable $x @3
E2: foreach() argument must be of type array|object, null given @3
bool(false)
bool(false)
E2: Undefined variable $y @5
E2: foreach() argument must be of type array|object, null given @5
E2: Undefined variable $z @6
E2: foreach() argument must be of type array|object, null given @6
bool(false)
E2: Undefined variable $w @8
E2: foreach() argument must be of type array|object, null given @8
4
2,4,6,6
