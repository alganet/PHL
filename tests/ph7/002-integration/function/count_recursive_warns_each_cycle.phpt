--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
count(COUNT_RECURSIVE) warns at every array it meets again
--FILE--
<?php
// php_count_recursive warns each time it reaches an array it is already
// counting, adds nothing for it, and stops at the first warning an error
// handler turns into a throw.
set_error_handler(function ($no, $str) { echo "warning: $str\n"; return true; });
$a = []; $a[0] = &$a; $a[1] = &$a; $b = $a; unset($a);
echo count($b, COUNT_RECURSIVE), "\n";
$a = [1, [2, 3]]; $a[2] = &$a; $a[1][] = &$a;
echo count($a, COUNT_RECURSIVE), "\n";
$x = [1]; $y = [&$x, &$x]; $x[] = &$y;
echo count($y, COUNT_RECURSIVE), ' ', sizeof($x, COUNT_RECURSIVE), "\n";
echo count($b), "\n";
set_error_handler(function ($no, $str) { throw new Exception($str); });
try {
    $a = []; $a[] = &$a; $a[] = &$a; $a[] = &$a;
    echo count($a, COUNT_RECURSIVE), "\n";
} catch (Exception $e) {
    echo 'caught: ', $e->getMessage(), "\n";
}
?>
--EXPECT--
warning: count(): Recursion detected
warning: count(): Recursion detected
2
warning: count(): Recursion detected
warning: count(): Recursion detected
6
warning: count(): Recursion detected
warning: count(): Recursion detected
6 warning: sizeof(): Recursion detected
warning: sizeof(): Recursion detected
4
2
caught: count(): Recursion detected
