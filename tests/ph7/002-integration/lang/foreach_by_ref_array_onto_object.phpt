--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference foreach over an array follows its variable onto an object
--DESCRIPTION--
By reference, php's foreach walks the VARIABLE: given another array it moves
onto that array at its internal pointer, and given an object it walks that
object's properties from the first -- a lazy ghost initialized first, a write
through the reference landing in the property, and the walk free to move on
again. Here a foreach that started on an array moved onto another array but
went on in its old array when the variable was given an object. A by-value
foreach walks its copy and follows nothing.
--FILE--
<?php
echo "1 onto an object: ";
$a = [1, 2, 3]; foreach ($a as $k => &$v) { echo "$k=$v "; if ($k === 0) { $a = (object)['x' => 10, 'y' => 20]; } } unset($v);
echo "\n2 a write after the move: ";
$a = [1, 2]; $o = (object)['x' => 10, 'y' => 20]; $n = 0;
foreach ($a as $k => &$v) { if ($n++ == 0) { $a = $o; } else { $v = $v * 100; } } unset($v); echo json_encode($o);
echo "\n3 array, object, array: ";
$a = [1, 2, 3]; $n = 0; $b = [7, 8, 9]; next($b);
foreach ($a as $k => &$v) { echo "$k=$v "; $n++; if ($n == 1) { $a = (object)['p' => 5, 'q' => 6]; } elseif ($n == 2) { $a = $b; } } unset($v);
echo "\n4 break after the move: ";
$a = [1, 2]; foreach ($a as $k => &$v) { echo "$k=$v "; if ($k === 0) { $a = (object)['x' => 1, 'y' => 2]; } elseif ($k === 'x') { break; } } unset($v);
echo "\n5 by value follows nothing: ";
$a = [1, 2, 3]; foreach ($a as $k => $v) { echo "$k=$v "; if ($k == 0) { $a = (object)['x' => 10]; } }
echo "\n6 onto a lazy ghost: ";
class L { public $m = 1; public $n = 2; }
$ghost = (new ReflectionClass(L::class))->newLazyGhost(function ($o) { echo "[init] "; });
$a = [1, 2]; foreach ($a as $k => &$v) { echo "$k=$v "; if ($k === 0) { $a = $ghost; } } unset($v);
echo "\n";
?>
--EXPECT--
1 onto an object: 0=1 x=10 y=20 
2 a write after the move: {"x":1000,"y":2000}
3 array, object, array: 0=1 p=5 1=8 2=9 
4 break after the move: 0=1 x=1 
5 by value follows nothing: 0=1 1=2 2=3 
6 onto a lazy ghost: 0=1 [init] m=1 n=2 