--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group after a list() target, or after a nested one in it, is named
--FILE--
<?php
foreach ([
    'list ( $a , $b ) #[A] = [ 1 , 2 ] ;',
    'f( list ( $a ) #[A] = [ 1 ] );',
    'list ( $a , list ( $b ) #[A] ) = [ 1 , [ 2 ] ] ;',
    '[ $a , list ( $b ) #[A] ] = [ 1 , [ 2 ] ] ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"list ( $a , $b ) #[A] = [ 1 , 2 ] ;": syntax error, unexpected token "#[", expecting "=" @1
"f( list ( $a ) #[A] = [ 1 ] );": syntax error, unexpected token "#[", expecting "=" @1
"list ( $a , list ( $b ) #[A] ) = [ 1 , [ 2 ] ] ;": syntax error, unexpected token "#[", expecting ")" @1
"[ $a , list ( $b ) #[A] ] = [ 1 , [ 2 ] ] ;": syntax error, unexpected token "#[", expecting "]" @1
