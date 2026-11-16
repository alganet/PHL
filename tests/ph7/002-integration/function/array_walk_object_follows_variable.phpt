--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
array_walk() over an object follows the variable onto another object, an array, or a refusal
--DESCRIPTION--
php re-reads the variable it walks after every element, whatever it started as.
An object reassigned to another object is walked on from that object's first
property (the old one is destroyed before the walk moves on), reassigned to an
array from the array's internal pointer, and to anything else it stops with a
TypeError; a switch may follow a switch, a `&$v` write lands in the new
object, and a `global` variable is followed the same way. An array source was
followed already; an object source walked its first object to the end.
--FILE--
<?php
class D { public $a = 1; public $b = 2; public $c = 3; function __destruct() { echo "[D gone] "; } }
echo "1 object onto object: ";
$o = new D; $n = 0;
array_walk($o, function (&$v, $k) use (&$o, &$n) { echo "$k=$v "; if ($k == 'a' && $n++ == 0) { $o = (object)['x' => 10, 'y' => 20]; } });
echo "\n2 object onto array at its pointer: ";
$o = (object)['a' => 1, 'b' => 2, 'c' => 3]; $arr = [7, 8, 9]; next($arr); $n = 0;
array_walk($o, function (&$v, $k) use (&$o, &$n, $arr) { echo "$k=$v "; if ($k == 'a' && $n++ == 0) { $o = $arr; } });
echo "\n3 object onto a scalar: ";
$o = (object)['a' => 1, 'b' => 2];
try { array_walk($o, function (&$v, $k) use (&$o) { echo "$k=$v "; $o = 5; }); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(); }
echo "\n4 a switch after a switch: ";
$o = (object)['a' => 1, 'b' => 2]; $n = 0;
array_walk($o, function (&$v, $k) use (&$o, &$n) { echo "$k=$v "; if ($n++ == 0) { $o = (object)['p' => 5, 'q' => 6]; } elseif ($n == 2) { $o = (object)['z' => 9]; } });
echo "\n5 a by-reference write after the switch: ";
$o = (object)['a' => 1, 'b' => 2]; $new = (object)['x' => 10, 'y' => 20]; $n = 0;
array_walk($o, function (&$v, $k) use (&$o, &$n, $new) { if ($n++ == 0) { $o = $new; } else { $v *= 100; } });
echo json_encode($new);
echo "\n6 a global: ";
$G = (object)['a' => 1, 'b' => 2, 'c' => 3]; $GN = 0;
function gcb(&$v, $k) { global $G, $GN; echo "$k=$v "; if ($GN++ == 0) { $G = (object)['x' => 10, 'y' => 20]; } }
array_walk($G, 'gcb');
echo "\n7 array_walk_recursive: ";
$o = (object)['a' => 1, 'b' => [2, 3]]; $n = 0;
array_walk_recursive($o, function (&$v, $k) use (&$o, &$n) { echo "$k=$v "; if ($n++ == 0) { $o = (object)['m' => [4, 5], 'n' => 6]; } });
echo "\n";
?>
--EXPECT--
1 object onto object: a=1 [D gone] x=10 y=20 
2 object onto array at its pointer: a=1 1=8 2=9 
3 object onto a scalar: a=1 TypeError: Iterated value is no longer an array or object
4 a switch after a switch: a=1 p=5 z=9 
5 a by-reference write after the switch: {"x":1000,"y":2000}
6 a global: a=1 x=10 y=20 
7 array_walk_recursive: a=1 0=4 1=5 n=6 