--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A list() element cannot be a reference to a nested list
--FILE--
<?php
foreach ([
    'list ( $a , & list ( , $b ) ) = [1, [2, 3]];',
    'list ( & list ( $b ) ) = [[1]];',
    'list ( $a, & [ $b ] ) = [1, [2]];',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$arr = [1, [2]];
list ( & $r, list ( $s ) ) = $arr;
$r = 3;
echo $arr[0], $s, "\n";
--EXPECT--
"list ( $a , & list ( , $b ) ) = [1, [2, 3]];": syntax error, unexpected token "list" @1
"list ( & list ( $b ) ) = [[1]];": syntax error, unexpected token "list" @1
"list ( $a, & [ $b ] ) = [1, [2]];": syntax error, unexpected token ")", expecting "->" or "?->" or "[" @1
32
