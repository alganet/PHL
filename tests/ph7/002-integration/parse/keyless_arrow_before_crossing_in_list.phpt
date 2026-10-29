--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An `=>` with no key in a list() or array() literal is named before a bracket crossing after it
--FILE--
<?php
foreach ([
    'list ( "a" => $x , => [ [ $y , $z ] ) = $arr ;',
    'list ( , => [ ) = $a;',
    '$x = array ( 1 , => [ ) ;',
    'list ( $a, [ ) = $a;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"list ( \"a\" => $x , => [ [ $y , $z ] ) = $arr ;": syntax error, unexpected token "=>", expecting ")" @1
"list ( , => [ ) = $a;": syntax error, unexpected token "=>", expecting ")" @1
"$x = array ( 1 , => [ ) ;": syntax error, unexpected token "=>", expecting ")" @1
"list ( $a, [ ) = $a;": Unclosed '[' does not match ')' @1
