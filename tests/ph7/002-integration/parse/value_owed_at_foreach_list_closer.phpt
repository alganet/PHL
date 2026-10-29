--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A foreach destructuring target's closer where an => owed its value is named before what follows
--FILE--
<?php
foreach ([
    'foreach ( $m as [ "k" => ] $v ] ) { }',
    'foreach ( $m as list( "k" => ) $v ) { }',
    'foreach ( $m as [ $a $b, "k" => ] $v ] ) { }',
    'foreach ( $m as $k => [ 1 => $a, "k" => ] = 1 ) { }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"foreach ( $m as [ \"k\" => ] $v ] ) { }": syntax error, unexpected token "]" @1
"foreach ( $m as list( \"k\" => ) $v ) { }": syntax error, unexpected token ")" @1
"foreach ( $m as [ $a $b, \"k\" => ] $v ] ) { }": syntax error, unexpected variable "$b", expecting "]" @1
"foreach ( $m as $k => [ 1 => $a, \"k\" => ] = 1 ) { }": syntax error, unexpected token "]" @1
