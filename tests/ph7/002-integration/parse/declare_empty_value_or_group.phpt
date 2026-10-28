--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An empty declare value before a comma, or an empty group as one, is named where php stops
--FILE--
<?php
foreach ([
    'declare ( ticks = , 1 ) ;',
    'declare ( a = 1 , b = , c = 2 ) ;',
    'declare ( ticks = ( ) ) ;',
    'declare ( ticks = ( ) { echo 1 ; }',
    'declare ( a = ( ( ) ) ) ;',
    'declare ( a = [ ( ) ] ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
declare ( ticks = ( 1 ) ) { echo "ticked\n"; }
--EXPECT--
"declare ( ticks = , 1 ) ;": syntax error, unexpected token "," @1
"declare ( a = 1 , b = , c = 2 ) ;": syntax error, unexpected token "," @1
"declare ( ticks = ( ) ) ;": syntax error, unexpected token ")" @1
"declare ( ticks = ( ) { echo 1 ; }": syntax error, unexpected token ")" @1
"declare ( a = ( ( ) ) ) ;": syntax error, unexpected token ")" @1
"declare ( a = [ ( ) ] ) ;": syntax error, unexpected token ")" @1
ticked
