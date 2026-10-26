--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A second => in one list() element is named before the list's end
--FILE--
<?php
foreach ([
    'list ( "k" => $d => ) = [ "k" => 4 ] ;',
    'list ( "k" => $d => ) $x;',
    'list ( 1 => 2 => $d ) = [];',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
list ( "a" => $a, "b" => $b ) = ["a" => 1, "b" => 2];
echo $a, $b, "\n";
--EXPECT--
"list ( \"k\" => $d => ) = [ \"k\" => 4 ] ;": syntax error, unexpected token "=>", expecting ")" @1
"list ( \"k\" => $d => ) $x;": syntax error, unexpected token "=>", expecting ")" @1
"list ( 1 => 2 => $d ) = [];": syntax error, unexpected token "=>", expecting ")" @1
12
