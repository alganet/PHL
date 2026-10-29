--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An `=>` with no key in a foreach destructuring target is named wanting the list's closer
--FILE--
<?php
foreach ([
    'foreach ( $m as [ => ; $v ] ) { }',
    'foreach ( $m as [ 1, => $v ] ) { }',
    'foreach ( $m as list( => $v ) ) { }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"foreach ( $m as [ => ; $v ] ) { }": syntax error, unexpected token "=>", expecting "]" @1
"foreach ( $m as [ 1, => $v ] ) { }": syntax error, unexpected token "=>", expecting "]" @1
"foreach ( $m as list( => $v ) ) { }": syntax error, unexpected token "=>", expecting ")" @1
