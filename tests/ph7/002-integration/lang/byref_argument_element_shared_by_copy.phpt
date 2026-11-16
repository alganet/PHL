--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An array element passed by reference stays shared when the array is copied and separated
--DESCRIPTION--
php makes an element it passes by reference a reference: a copy of the array
taken meanwhile holds the same reference, so after a write separates the two,
a write through the parameter still reaches both -- and the element stays shared
after the call returns. Here the binding was not counted as a holder: the copy
kept the element and the parameter wrote only into it, leaving the separated
original behind. array_walk()'s by-reference callback is the same binding.
--FILE--
<?php
function f(&$x) { global $a, $b; $b = $a; $a[] = 3; $x = 'W'; }
$a = [1, 2]; f($a[0]); echo json_encode([$a, $b]), "\n";
$a = [1, 2]; $cb = function (&$x) use (&$a, &$b) { $b = $a; $a[] = 3; $x = 'W'; }; $cb($a[0]); echo json_encode([$a, $b]), "\n";
$a = [1, 2]; array_walk($a, function (&$v, $k) use (&$a, &$b) { if ($k == 0) { $b = $a; $a[] = 3; $v = 'W'; } }); echo json_encode([$a, $b]), "\n";
$a = [1, 2]; array_walk($a, function (&$v, $k) use (&$a, &$b) { if ($k == 0) { $v = 'P'; $b = $a; $a[] = 3; $v = 'Q'; } }); echo json_encode([$a, $b]), "\n";
// still one reference after the walk
$a = [1, 2]; array_walk($a, function (&$v, $k) use (&$a, &$b) { if ($k == 0) { $b = $a; $a[] = 3; } }); $b[0] = 'Z'; echo json_encode([$a, $b]), "\n";
// an element the callee leaves alone is a value of each array's own
$a = [1, 2]; array_walk($a, function (&$v, $k) use (&$a, &$b) { if ($k == 0) { $b = $a; $a[] = 3; } if ($k == 1) { $v = 'X'; } }); echo json_encode([$a, $b]), "\n";
?>
--EXPECT--
[["W",2,3],["W",2]]
[["W",2,3],["W",2]]
[["W",2,3],["W",2]]
[["Q",2,3],["Q",2]]
[["Z",2,3],["Z",2]]
[[1,"X",3],[1,2]]