--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `new` foreach target without its arguments is named at the token where their `(` was owed
--FILE--
<?php
foreach ([
    'foreach ( $a as new $k => $v ) ;',
    'foreach ( $a as new $k ) ;',
    'foreach ( $a as new A\B => $v ) ;',
    'foreach ( $a as $k => new $v ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"foreach ( $a as new $k => $v ) ;": syntax error, unexpected token "=>", expecting "(" @1
"foreach ( $a as new $k ) ;": syntax error, unexpected token ")", expecting "(" @1
"foreach ( $a as new A\\B => $v ) ;": syntax error, unexpected token "=>", expecting "(" @1
"foreach ( $a as $k => new $v ) ;": syntax error, unexpected token ")", expecting "(" @1
