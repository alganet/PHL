--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An unset() element php refuses is named reading the list left to right
--FILE--
<?php
foreach ([
    'unset(1 $a);',
    'unset ( $a , isset [ 1 ] ) ;',
    'unset ( $a , $b 1 ] ) ;',
    'unset ( $a { , $b [ 1 ] ) ;',
    'unset($a { );',
    'unset ( $a , $b [ 1 ] $c ; isset ( ) -> d ) ;',
    'unset ( $a ( , $b [ 1 ] ) ;',
    'unset($a, static fn() => 1);',
    'unset($a ; $b);',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"unset(1 $a);": syntax error, unexpected integer "1" @1
"unset ( $a , isset [ 1 ] ) ;": syntax error, unexpected token "isset", expecting ")" @1
"unset ( $a , $b 1 ] ) ;": syntax error, unexpected integer "1", expecting "->" or "?->" or "[" @1
"unset ( $a { , $b [ 1 ] ) ;": syntax error, unexpected token "{", expecting "->" or "?->" or "[" @1
"unset($a { );": syntax error, unexpected token "{", expecting "->" or "?->" or "[" @1
"unset ( $a , $b [ 1 ] $c ; isset ( ) -> d ) ;": syntax error, unexpected variable "$c", expecting "->" or "?->" or "[" @1
"unset ( $a ( , $b [ 1 ] ) ;": syntax error, unexpected token "," @1
"unset($a, static fn() => 1);": syntax error, unexpected token "fn", expecting "::" @1
"unset($a ; $b);": syntax error, unexpected token ";", expecting "->" or "?->" or "[" @1
