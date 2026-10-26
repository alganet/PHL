--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A bare yield or exit is a whole operand where a list's closer is wanted
--FILE--
<?php
foreach ([
    'f( yield ; );',
    'f( 1, exit ;',
    'isset( $a, yield ;',
    '$a = [ yield ; ];',
    '$a = [ 1, die ;',
    '$a = [ f( yield ; ];',
    '$a = [ f( __LINE__ ; ];',
    'f( yield from ; );',
    '$a = [ yield from ; ];',
    '$x = ( yield ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"f( yield ; );": syntax error, unexpected token ";", expecting ")" @1
"f( 1, exit ;": syntax error, unexpected token ";", expecting ")" @1
"isset( $a, yield ;": syntax error, unexpected token ";", expecting ")" @1
"$a = [ yield ; ];": syntax error, unexpected token ";", expecting "]" @1
"$a = [ 1, die ;": syntax error, unexpected token ";", expecting "]" @1
"$a = [ f( yield ; ];": syntax error, unexpected token ";", expecting ")" @1
"$a = [ f( __LINE__ ; ];": syntax error, unexpected token ";", expecting ")" @1
"f( yield from ; );": syntax error, unexpected token ";" @1
"$a = [ yield from ; ];": syntax error, unexpected token ";" @1
"$x = ( yield ;": syntax error, unexpected token ";" @1
