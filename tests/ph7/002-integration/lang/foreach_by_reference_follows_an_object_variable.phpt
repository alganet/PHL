--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference foreach over an object follows the variable it walks
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
#[AllowDynamicProperties]
class C { public $a = 1; public $b = 2; }
class D { public $x = 'x'; public $y = 'y'; }
$obj = new C; $n = 0;
foreach ($obj as $k => &$v) { echo "$k\n"; if ($n++ == 0) $obj = new D; if ($n > 5) break; }
echo "-- scalar\n";
$obj = new C; $n = 0;
foreach ($obj as $k => &$v) { echo "$k\n"; if ($n++ == 0) $obj = 5; if ($n > 5) break; }
echo "-- array\n";
$obj = new C; $n = 0;
foreach ($obj as $k => &$v) { echo "$k\n"; if ($n++ == 0) $obj = [7, 8]; if ($n > 5) break; }
echo "-- by value\n";
$obj = new C; $n = 0;
foreach ($obj as $k => $v) { echo "$k\n"; if ($n++ == 0) $obj = new D; if ($n > 5) break; }
echo "-- unset\n";
$obj = new C; $n = 0;
foreach ($obj as $k => &$v) { echo "$k\n"; if ($n++ == 0) unset($obj); if ($n > 5) break; }
echo "-- lazy\n";
class G { public int $a; }
$obj = new C; $r = new ReflectionClass(G::class); $n = 0;
foreach ($obj as $k => &$v) { echo "$k\n"; if ($n++ == 0) $obj = $r->newLazyGhost(function ($o) { echo "init\n"; $o->a = 5; }); if ($n > 5) break; }
echo "-- lazy throws\n";
$obj = new C; $n = 0;
try {
foreach ($obj as $k => &$v) { echo "$k\n"; if ($n++ == 0) $obj = $r->newLazyGhost(function ($o) { throw new Exception("lz"); }); if ($n > 5) break; }
} catch (Exception $e) { echo "caught ", $e->getMessage(), "\n"; }
echo "-- iterator\n";
$obj = new C; $n = 0;
foreach ($obj as $k => &$v) { echo "$k\n"; if ($n++ == 0) $obj = new ArrayIterator([1]); if ($n > 5) break; }
echo "-- same object modified\n";
$obj = new C; $n = 0;
foreach ($obj as $k => &$v) { echo "$k\n"; if ($n++ == 0) $obj->c = 3; if ($n > 5) break; }
echo "-- array then same array changed\n";
$obj = new C; $n = 0;
foreach ($obj as $k => &$v) { echo "$k\n"; if ($n++ == 0) { $obj = [7, 8, 9]; next($obj); } elseif ($n == 2) { $obj[] = 10; } if ($n > 6) break; }
echo "-- nested object walks\n";
$o1 = new C; $n = 0;
foreach ($o1 as $k => &$v) { foreach ($o1 as $k2 => &$v2) { echo "$k$k2 "; } echo "\n"; if ($n++ == 0) $o1 = new D; if ($n > 4) break; }
--EXPECTF--
a
x
y
-- scalar
a

Warning: foreach() argument must be of type array|object, int given in %s on line 9
-- array
a
0
1
-- by value
a
b
-- unset
a
b
-- lazy
a
init
a
-- lazy throws
a
caught lz
-- iterator
a
-- same object modified
a
b
c
-- array then same array changed
a
1
2
3
-- nested object walks
aa ab 
xx xy 
yx yy 
