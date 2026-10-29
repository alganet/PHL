--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A group holding nothing in a for or foreach head nothing closes is named at its `)`
--FILE--
<?php
foreach ([
    'for ( ; ; ( ) { }',
    'for ( $i = ( ) ; ;',
    'for ( ; ; f( ( ) {',
    'foreach ( ( ) as $x {',
    'for ( ; ; new ( ) {',
    'for ( ; ; f( ) {',
    'for ( ; ; $a = array( ) {',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"for ( ; ; ( ) { }": syntax error, unexpected token ")" @1
"for ( $i = ( ) ; ;": syntax error, unexpected token ")" @1
"for ( ; ; f( ( ) {": syntax error, unexpected token ")" @1
"foreach ( ( ) as $x {": syntax error, unexpected token ")" @1
"for ( ; ; new ( ) {": syntax error, unexpected token ")" @1
"for ( ; ; f( ) {": syntax error, unexpected token "{", expecting ")" @1
"for ( ; ; $a = array( ) {": syntax error, unexpected token "{", expecting ")" @1
