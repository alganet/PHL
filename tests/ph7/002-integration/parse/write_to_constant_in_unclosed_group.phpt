--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An assignment to a constant inside a bracket left open is refused before what follows it
--FILE--
<?php
foreach ([
    '( ( ticks = 1 ) { echo 1 ; } ) ;',
    '( ( FOO = 1 ) $b ;',
    'f( FOO = 1 , $a $b ;',
    '( ( $a = 1 ) { echo 1 ; } ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"( ( ticks = 1 ) { echo 1 ; } ) ;": syntax error, unexpected token "=" @1
"( ( FOO = 1 ) $b ;": syntax error, unexpected token "=" @1
"f( FOO = 1 , $a $b ;": syntax error, unexpected token "=", expecting ")" @1
"( ( $a = 1 ) { echo 1 ; } ) ;": syntax error, unexpected token "{" @1
