--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An => in a group, call or subscript inside a literal left open is named before the end
--FILE--
<?php
foreach ([
    'list ( ( "k" => $d ) = $x;',
    '$a = array( ( 1 => 2 );',
    '$a = array( f( 1 => 2 );',
    '$a = [1, f(2 => ), 3;',
    '$a = [1, $b[2 => ];',
    '$a = array( 1 => 2;',
    '$a = [1, $b[2] => 3;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"list ( ( \"k\" => $d ) = $x;": syntax error, unexpected token "=>" @1
"$a = array( ( 1 => 2 );": syntax error, unexpected token "=>" @1
"$a = array( f( 1 => 2 );": syntax error, unexpected token "=>", expecting ")" @1
"$a = [1, f(2 => ), 3;": syntax error, unexpected token "=>", expecting ")" @1
"$a = [1, $b[2 => ];": syntax error, unexpected token "=>", expecting "]" @1
"$a = array( 1 => 2;": syntax error, unexpected token ";", expecting ")" @1
"$a = [1, $b[2] => 3;": syntax error, unexpected token ";", expecting "]" @1
