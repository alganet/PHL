--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parenthesised foreach target is read inside first, as an expression
--FILE--
<?php
foreach ([
    'foreach ( $arr as $k => ( & $v ) { }',
    'foreach ( $arr as ( & $v ) ) { }',
    'foreach ( $arr as ( ) ) { }',
    'foreach ( $arr as ( ) { }',
    'foreach ( $arr as ( 1 2 ) { }',
    'foreach ( $arr as ( $v ) ) { }',
    'foreach ( $arr as ( $v ) { }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"foreach ( $arr as $k => ( & $v ) { }": syntax error, unexpected token "&" @1
"foreach ( $arr as ( & $v ) ) { }": syntax error, unexpected token "&" @1
"foreach ( $arr as ( ) ) { }": syntax error, unexpected token ")" @1
"foreach ( $arr as ( ) { }": syntax error, unexpected token ")" @1
"foreach ( $arr as ( 1 2 ) { }": syntax error, unexpected integer "2" @1
"foreach ( $arr as ( $v ) ) { }": syntax error, unexpected token ")", expecting "->" or "?->" or "[" @1
"foreach ( $arr as ( $v ) { }": syntax error, unexpected token "{", expecting "->" or "?->" or "[" @1
