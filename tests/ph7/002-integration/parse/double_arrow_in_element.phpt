--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Two `=>` in a row in an element are named at the second, wanting nothing
--FILE--
<?php
foreach ([
    'list ( "a" => $x , "b" => => $y , $z ] ) = $arr ;',
    'list ( "b" => => $y ) = $arr ;',
    '$a = [ "b" => => $y ) ;',
    '[ "a" => $x => ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"list ( \"a\" => $x , \"b\" => => $y , $z ] ) = $arr ;": syntax error, unexpected token "=>" @1
"list ( \"b\" => => $y ) = $arr ;": syntax error, unexpected token "=>" @1
"$a = [ \"b\" => => $y ) ;": syntax error, unexpected token "=>" @1
"[ \"a\" => $x => ;": syntax error, unexpected token "=>", expecting "]" @1
