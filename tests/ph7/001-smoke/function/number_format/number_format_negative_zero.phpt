--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
number_format() formats -0.0 as 0 with its separators applied, as php does
--FILE--
<?php
/* php never prints a negative zero: -0.0 formats as 0, under any separators,
 * exactly as a negative value that rounds to zero does. */
foreach ([-0.0, -0.004, -0.005, -0.4, -1e-300, 0.0, -1.5] as $nfX) {
    foreach ([0, 2] as $nfD) {
        echo var_export($nfX, true), "/$nfD ", number_format($nfX, $nfD), ' ', number_format($nfX, $nfD, ',', '.'), "\n";
    }
}
echo number_format(-0.0, 3, 'd', 't'), ' ', number_format(-0), "\n";
?>
--EXPECT--
-0.0/0 0 0
-0.0/2 0.00 0,00
-0.004/0 0 0
-0.004/2 0.00 0,00
-0.005/0 0 0
-0.005/2 -0.01 -0,01
-0.4/0 0 0
-0.4/2 -0.40 -0,40
-1.0E-300/0 0 0
-1.0E-300/2 0.00 0,00
0.0/0 0 0
0.0/2 0.00 0,00
-1.5/0 -2 -2
-1.5/2 -1.50 -1,50
0d000 0
