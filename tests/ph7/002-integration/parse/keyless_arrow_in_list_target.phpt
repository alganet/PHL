--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A => with no key before it in a destructuring target wants the closer
--FILE--
<?php
foreach ([
    '[ => , [ $b , $c ] ] = [ 1 ] ;',
    '[ => ] = $x ;',
    '[ $a , => , $b ] = $x ;',
    'list ( => , $d ) = $a ;',
    '[ "k" => => $d ] = $a ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"[ => , [ $b , $c ] ] = [ 1 ] ;": syntax error, unexpected token "=>", expecting "]" @1
"[ => ] = $x ;": syntax error, unexpected token "=>", expecting "]" @1
"[ $a , => , $b ] = $x ;": syntax error, unexpected token "=>", expecting "]" @1
"list ( => , $d ) = $a ;": syntax error, unexpected token "=>", expecting ")" @1
"[ \"k\" => => $d ] = $a ;": syntax error, unexpected token "=>" @1
