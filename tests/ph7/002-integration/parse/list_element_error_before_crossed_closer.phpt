--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An unset(), list(), array() element or match subject php refuses is named before a crossed closer after it
--FILE--
<?php
foreach ([
    'unset ( $a , $b [ 1 ( ] ) ;',
    'list ( { "k" => $d ) = $a;',
    '$x = array(1, array(2, { ));',
    '$x = match ( $y => { 1 , 2 ) "a" , default => "b" } ;',
    '$x = match($a, { ) {};',
    '$x = array({});',
    '$x = array( 1, ( ] );',
    'unset($a ( ]);',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"unset ( $a , $b [ 1 ( ] ) ;": syntax error, unexpected token "(", expecting "]" @1
"list ( { \"k\" => $d ) = $a;": syntax error, unexpected token "{", expecting ")" @1
"$x = array(1, array(2, { ));": syntax error, unexpected token "{", expecting ")" @1
"$x = match ( $y => { 1 , 2 ) \"a\" , default => \"b\" } ;": syntax error, unexpected token "=>" @1
"$x = match($a, { ) {};": syntax error, unexpected token "," @1
"$x = array({});": syntax error, unexpected token "{", expecting ")" @1
"$x = array( 1, ( ] );": Unclosed '(' does not match ']' @1
"unset($a ( ]);": Unclosed '(' does not match ']' @1
