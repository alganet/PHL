--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A write to a literal, constant or group inside an unclosed array or list is named before the ;
--FILE--
<?php
foreach ([
    '[ $a ] = [ 1 , [ 2 , 3 = ] ; $x ] ;',
    'list ( "k" => ( $d ) = [ "k" => 4 ] ;',
    '$x = [ 1 , FOO = 1 ;',
    '$x = [ A::K = 1 ;',
    '$x = [ $o->p = 1 ;',
    '$x = [ f() = 1 ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"[ $a ] = [ 1 , [ 2 , 3 = ] ; $x ] ;": syntax error, unexpected token "=", expecting "]" @1
"list ( \"k\" => ( $d ) = [ \"k\" => 4 ] ;": syntax error, unexpected token "=", expecting ")" @1
"$x = [ 1 , FOO = 1 ;": syntax error, unexpected token "=", expecting "]" @1
"$x = [ A::K = 1 ;": syntax error, unexpected token "=", expecting "]" @1
"$x = [ $o->p = 1 ;": syntax error, unexpected token ";", expecting "]" @1
"$x = [ f() = 1 ;": syntax error, unexpected token ";", expecting "]" @1
