--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An assignment to a nested list() with nothing after its = is named where the value should be
--FILE--
<?php
foreach ([
    'list ( $a , list ( , $b ) = ) $arr ;',
    'list ( $a , list ( , $b ) = , $c ) = $arr ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$x = [ list ( $b ) = [2] ];
echo $b, "\n";
--EXPECT--
"list ( $a , list ( , $b ) = ) $arr ;": syntax error, unexpected token ")" @1
"list ( $a , list ( , $b ) = , $c ) = $arr ;": syntax error, unexpected token "," @1
2
