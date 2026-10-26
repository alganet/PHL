--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An as opening an argument in an unclosed foreach head is a named argument's label
--FILE--
<?php
foreach ([
    'foreach ( $arr ( as $k => & $v ) { }',
    'foreach ( $arr ( 1, as $k ) { }',
    'foreach ( array( as $k ) { }',
    'foreach ( ( [] as $v ) { }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"foreach ( $arr ( as $k => & $v ) { }": syntax error, unexpected variable "$k", expecting ":" @1
"foreach ( $arr ( 1, as $k ) { }": syntax error, unexpected variable "$k", expecting ":" @1
"foreach ( array( as $k ) { }": syntax error, unexpected token "as", expecting ")" @1
"foreach ( ( [] as $v ) { }": syntax error, unexpected token "as" @1
