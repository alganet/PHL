--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A foreach short-list target nothing closes before the head's `)` is php's crossing, once its elements are read
--FILE--
<?php
foreach ([
    'foreach ($a as [$b, $c) {}',
    'foreach ($m as [ [ "k" => $v ] ) { }',
    'foreach ($a as $k => [ [ $b , $c $c ] ) : endforeach ;',
    'foreach ($a as $k => [$b $c) {}',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
foreach ([[1, [2]]] as [$x, [$y]]) {
    echo $x, $y, "\n";
}
--EXPECT--
"foreach ($a as [$b, $c) {}": Unclosed '[' does not match ')' @1
"foreach ($m as [ [ \"k\" => $v ] ) { }": Unclosed '[' does not match ')' @1
"foreach ($a as $k => [ [ $b , $c $c ] ) : endforeach ;": syntax error, unexpected variable "$c", expecting "]" @1
"foreach ($a as $k => [$b $c) {}": syntax error, unexpected variable "$c", expecting "]" @1
12
