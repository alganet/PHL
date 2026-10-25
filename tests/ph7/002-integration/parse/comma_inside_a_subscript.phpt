--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A comma inside a subscript is named, wanting its `]`
--FILE--
<?php
foreach ([
    'function f($a, $b) { $b [ $a , return ] ; }',
    '$b[$a, 1];',
    '$b[1, 2] = 3;',
    '$a = [[1, 2], [3]]; $m = ["k" => [1, 2]]; echo $a[0][1], count($a[1]), $m["k"][1], [1, 2][1], $a[0][min(0, 1)], "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"function f($a, $b) { $b [ $a , return ] ; }": syntax error, unexpected token ",", expecting "]" @1
"$b[$a, 1];": syntax error, unexpected token ",", expecting "]" @1
"$b[1, 2] = 3;": syntax error, unexpected token ",", expecting "]" @1
21221
