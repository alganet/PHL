--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A short list's targets are read for their syntax before its =
--FILE--
<?php
foreach ([
    '[ $a , & [ , $b ] ] = [1, [2, 3]];',
    '[ $a , & list ( $b ) ] = [1, [2]];',
    '[ "k" => $a => ] = [];',
    '[ $a $b ] = [1];',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
[ $a, [ , $b ] ] = [1, [2, 3]];
[ "k" => [ , $c ] ] = ["k" => [4, 5]];
$arr = [6];
[ & $r ] = $arr;
$r = 7;
echo $a, $b, $c, $arr[0], "\n";
--EXPECT--
"[ $a , & [ , $b ] ] = [1, [2, 3]];": syntax error, unexpected token "]", expecting "->" or "?->" or "[" @1
"[ $a , & list ( $b ) ] = [1, [2]];": syntax error, unexpected token "list" @1
"[ \"k\" => $a => ] = [];": syntax error, unexpected token "=>", expecting "]" @1
"[ $a $b ] = [1];": syntax error, unexpected variable "$b", expecting "]" @1
1357
