--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray : before a group is named before the group's comma
--FILE--
<?php
foreach ([
    '$f = : ( $a , $b ) ;',
    'echo : ( 1, 2 );',
    '$x = 1 : ( 1 , 2 ) ;',
    '$f = $a ? : ( $a , $b ) ;',
    'f( a: ( 1, 2 ) );',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$f = : ( $a , $b ) ;": syntax error, unexpected token ":" @1
"echo : ( 1, 2 );": syntax error, unexpected token ":" @1
"$x = 1 : ( 1 , 2 ) ;": syntax error, unexpected token ":" @1
"$f = $a ? : ( $a , $b ) ;": syntax error, unexpected token "," @1
"f( a: ( 1, 2 ) );": syntax error, unexpected token "," @1
