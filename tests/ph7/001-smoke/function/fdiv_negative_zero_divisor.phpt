--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
fdiv() by -0.0 is an infinity of the opposite sign, as IEEE division is
--FILE--
<?php
/* fdiv() follows IEEE division by zero, the zero's own sign included:
 * 1 / -0.0 is -INF and -1 / -0.0 is INF; 0 / 0 and NAN are NAN. */
foreach ([[1, -0.0], [-1, -0.0], [1, 0.0], [-1, 0.0], [0, -0.0], [-0.0, -0.0], [INF, -0.0], [-INF, 0.0], [NAN, -0.0], [1, -INF], [-0.0, 1], [0.0, -1]] as [$fdA, $fdB]) {
    echo var_export($fdA, true), ' / ', var_export($fdB, true), ' = ', var_export(fdiv($fdA, $fdB), true), "\n";
}
?>
--EXPECT--
1 / -0.0 = -INF
-1 / -0.0 = INF
1 / 0.0 = INF
-1 / 0.0 = -INF
0 / -0.0 = NAN
-0.0 / -0.0 = NAN
INF / -0.0 = -INF
-INF / 0.0 = -INF
NAN / -0.0 = NAN
1 / -INF = -0.0
-0.0 / 1 = -0.0
0.0 / -1 = -0.0
