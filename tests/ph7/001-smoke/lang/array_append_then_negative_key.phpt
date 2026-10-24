--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
an appended key counts as the array's first integer key, so a later negative key does not move the next index
--FILE--
<?php
/* An appended element's key is an integer key like any other: once an array
 * holds one, a later NEGATIVE key leaves the next index where it was, and
 * only an array whose first integer key is negative counts on from it. */
echo json_encode(array_keys((function () { $a = [1, 2]; $a[-5] = 'n'; $a[] = 'z'; return $a; })())), "\n";
echo json_encode(array_keys((function () { $a = []; $a[] = 1; $a[-5] = 'n'; $a[] = 'z'; return $a; })())), "\n";
echo json_encode(array_keys((function () { $a = ['k' => 1]; $a[] = 1; $a[-5] = 'n'; $a[] = 'z'; return $a; })())), "\n";
echo json_encode(array_keys((function () { $a = [1, 2]; array_pop($a); $a[-5] = 'n'; $a[] = 'z'; return $a; })())), "\n";
echo json_encode(array_keys((function () { $a = [3 => 'c', 1 => 'a']; sort($a); $a[-5] = 'n'; $a[] = 'z'; return $a; })())), "\n";
echo json_encode(array_keys((function () { $a = [1, 2, 3]; array_shift($a); $a[-5] = 'n'; $a[] = 'z'; return $a; })())), "\n";
echo json_encode(array_keys((function () { $a = []; array_push($a, 1, 2); $a[-5] = 'n'; $a[] = 'z'; return $a; })())), "\n";
/* a first int key that is negative still sets the index */
echo json_encode(array_keys((function () { $a = []; $a[-5] = 'n'; $a[] = 'z'; return $a; })())), "\n";
echo json_encode(array_keys((function () { $a = ['k' => 1]; $a[-3] = 'n'; $a[] = 'z'; return $a; })())), "\n";
?>
--EXPECT--
[0,1,-5,2]
[0,-5,1]
["k",0,-5,1]
[0,-5,1]
[0,1,-5,2]
[0,1,-5,2]
[0,1,-5,2]
[-5,-4]
["k",-3,-2]
