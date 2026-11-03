--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
array_slice() takes offsets and lengths past the int range without wrapping
--FILE--
<?php
$a = [0, 1, 2, 3, 4, 5];
foreach ([[2, 2147483645], [2, 2147483646], [2, PHP_INT_MAX], [-2, PHP_INT_MAX], [4294967298, 1],
          [-4294967296, 2], [1, -4294967296], [PHP_INT_MIN, 3], [3, PHP_INT_MIN]] as [$offset, $length]) {
    echo $offset, ", ", $length, ": ", json_encode(array_slice($a, $offset, $length)), "\n";
}
--EXPECT--
2, 2147483645: [2,3,4,5]
2, 2147483646: [2,3,4,5]
2, 9223372036854775807: [2,3,4,5]
-2, 9223372036854775807: [4,5]
4294967298, 1: []
-4294967296, 2: [0,1]
1, -4294967296: []
-9223372036854775808, 3: [0,1,2]
3, -9223372036854775808: []
