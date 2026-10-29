--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An `=>` with no key in list() or array() is named before an error inside a bracket opened after it
--FILE--
<?php
foreach ([
    'list ( => $x , "b" => [ $y , $z $v ) = $arr ;',
    'list ( "a" => $x , => [ [ $y , $z ] ) = $arr ;',
    'list ( $a, [ $b $c ) = $d;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"list ( => $x , \"b\" => [ $y , $z $v ) = $arr ;": syntax error, unexpected token "=>", expecting ")" @1
"list ( \"a\" => $x , => [ [ $y , $z ] ) = $arr ;": syntax error, unexpected token "=>", expecting ")" @1
"list ( $a, [ $b $c ) = $d;": syntax error, unexpected variable "$c", expecting "]" @1
