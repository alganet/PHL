--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference foreach fetches its container for writing: missing elements and properties are created silently
--FILE--
<?php
set_error_handler(function ($n, $s, $f, $l) { echo "E$n: $s @$l\n"; return true; });
foreach ($x['k']['j'] as &$v) {}
echo json_encode($x), "\n";
$y = [];
foreach ($y['k'] as &$v) {}
echo json_encode($y), "\n";
$o = new stdClass;
foreach ($o->a['k'] as &$v) {}
echo json_encode($o), "\n";
$z = null;
foreach ($z[] as &$v) {}
echo json_encode($z), "\n";
$a = ['x' => ['y' => [1, 2]]];
foreach ($a['x']['y'] as &$v) { $v *= 10; }
unset($v);
echo json_encode($a), "\n";
$s = 5;
try { foreach ($s['k'] as &$v) {} } catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
$b = ['k' => [1]];
foreach ($b['missing'] ?? [] as $v) {}
foreach ($b['k'] as $v) {}
echo json_encode($b), "\n";
?>
--EXPECT--
E2: foreach() argument must be of type array|object, null given @3
{"k":{"j":null}}
E2: foreach() argument must be of type array|object, null given @6
{"k":null}
E2: foreach() argument must be of type array|object, null given @9
{"a":{"k":null}}
E2: foreach() argument must be of type array|object, null given @12
[null]
{"x":{"y":[10,20]}}
Error: Cannot use a scalar value as an array
{"k":[1]}
