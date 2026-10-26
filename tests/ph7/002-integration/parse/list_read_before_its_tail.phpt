--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A list() is read for its own syntax before what follows it
--FILE--
<?php
foreach ([
    'list ( "k" => ) $d = 1;',
    'list ( "k" $d => ) = [ 1 ];',
    'list ( "k" => $d = ) [ "k" => 4 ] ;',
    'list ( "k" => , $a ) $b;',
    'list ( $a, list ( $b ) ) $c;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
list($a, list($b, $c)) = [1, [2, 3]];
list("x" => $d, "y" => list($e)) = ["x" => 4, "y" => [5]];
$arr = [6];
list(&$r) = $arr;
$r = 7;
echo $a, $b, $c, $d, $e, $arr[0], "\n";
--EXPECT--
"list ( \"k\" => ) $d = 1;": syntax error, unexpected token ")" @1
"list ( \"k\" $d => ) = [ 1 ];": syntax error, unexpected variable "$d", expecting ")" @1
"list ( \"k\" => $d = ) [ \"k\" => 4 ] ;": syntax error, unexpected token ")" @1
"list ( \"k\" => , $a ) $b;": syntax error, unexpected token "," @1
"list ( $a, list ( $b ) ) $c;": syntax error, unexpected variable "$c", expecting "=" @1
123457
