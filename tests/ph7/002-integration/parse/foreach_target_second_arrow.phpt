--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A second `=>` in one foreach destructuring element is php's error at that arrow, wanting the list's closer
--FILE--
<?php
foreach ([
    'foreach ( $m as [ "k" => $v => ] ) { }',
    'foreach ( $m as list( "k" => $v => ) ) { }',
    'foreach ( $m as [ "a" => $x, "k" => $v => ] ) { }',
    'foreach ( $m as [ 1 2 => $v => ] ) { }',
    'foreach ( $m as [ "k" => ] ) { }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
"foreach ( $m as [ \"k\" => $v => ] ) { }": syntax error, unexpected token "=>", expecting "]"
"foreach ( $m as list( \"k\" => $v => ) ) { }": syntax error, unexpected token "=>", expecting ")"
"foreach ( $m as [ \"a\" => $x, \"k\" => $v => ] ) { }": syntax error, unexpected token "=>", expecting "]"
"foreach ( $m as [ 1 2 => $v => ] ) { }": syntax error, unexpected integer "2", expecting "]"
"foreach ( $m as [ \"k\" => ] ) { }": syntax error, unexpected token "]"
