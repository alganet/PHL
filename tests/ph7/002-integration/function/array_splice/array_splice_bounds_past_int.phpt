--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
array_splice() offsets and lengths past 32 bits
--FILE--
<?php
$cases = [[PHP_INT_MAX, null], [PHP_INT_MIN, null], [PHP_INT_MAX, PHP_INT_MAX], [PHP_INT_MIN, PHP_INT_MAX],
          [PHP_INT_MIN, PHP_INT_MIN], [1, PHP_INT_MIN], [4294967297, 1], [0, 4294967297], [-1, -4294967296], [1, -1]];
foreach ($cases as [$off, $len]) {
    $a = ['x' => 1, 2, 3, 'y' => 4];
    $cut = array_splice($a, $off, $len, ['r']);
    echo json_encode([$off, $len]), ' cut ', json_encode($cut), ' left ', json_encode($a), "\n";
}
--EXPECT--
[9223372036854775807,null] cut [] left {"x":1,"0":2,"1":3,"y":4,"2":"r"}
[-9223372036854775808,null] cut {"x":1,"0":2,"1":3,"y":4} left ["r"]
[9223372036854775807,9223372036854775807] cut [] left {"x":1,"0":2,"1":3,"y":4,"2":"r"}
[-9223372036854775808,9223372036854775807] cut {"x":1,"0":2,"1":3,"y":4} left ["r"]
[-9223372036854775808,-9223372036854775808] cut [] left {"0":"r","x":1,"1":2,"2":3,"y":4}
[1,-9223372036854775808] cut [] left {"x":1,"0":"r","1":2,"2":3,"y":4}
[4294967297,1] cut [] left {"x":1,"0":2,"1":3,"y":4,"2":"r"}
[0,4294967297] cut {"x":1,"0":2,"1":3,"y":4} left ["r"]
[-1,-4294967296] cut [] left {"x":1,"0":2,"1":3,"2":"r","y":4}
[1,-1] cut [2,3] left {"x":1,"0":"r","y":4}
