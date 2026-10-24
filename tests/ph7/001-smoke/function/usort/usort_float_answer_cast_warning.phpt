--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
a sort callback's float answer outside the int range raises php's cast warning on each comparison
--FILE--
<?php
/* A sort callback's answer is read the way php's zval_get_long reads it: a
 * float that fits is truncated (0.5 is "equal"), and one outside the int range
 * raises the cast warning -- once per comparison -- and orders by its wrapped
 * value. */
$ucwN = 0;
set_error_handler(function ($n, $s) use (&$ucwN) { $ucwN++; return true; });
foreach ([fn($x, $y) => ($x - $y) * 0.1, fn($x, $y) => ($x <=> $y) * 1e20, fn($x, $y) => ($x <=> $y) * 2.5, fn($x, $y) => (string)($y - $x)] as $ucwI => $ucwF) {
    $ucwA = [5, 3, 8, 1];
    $ucwN = 0;
    usort($ucwA, $ucwF);
    echo $ucwI, ' ', json_encode($ucwA), ' warnings=', $ucwN, "\n";
}
restore_error_handler();
?>
--EXPECT--
0 [5,3,8,1] warnings=0
1 [1,3,5,8] warnings=6
2 [1,3,5,8] warnings=0
3 [8,5,3,1] warnings=0
