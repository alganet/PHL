--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A ; right after an => in a foreach destructuring target is named wanting nothing
--FILE--
<?php
foreach ([
    'foreach ( $m as [ "k" => ; $v ] ) { }',
    'foreach ( $m as list( "k" => ; $v ) ) { }',
    'foreach ( $m as [ $b , ; ] ) { }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"foreach ( $m as [ \"k\" => ; $v ] ) { }": syntax error, unexpected token ";" @1
"foreach ( $m as list( \"k\" => ; $v ) ) { }": syntax error, unexpected token ";" @1
"foreach ( $m as [ $b , ; ] ) { }": syntax error, unexpected token ";", expecting "]" @1
