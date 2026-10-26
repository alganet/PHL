--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Tokens after a nested destructuring level are refused at the first of them
--FILE--
<?php
foreach ([
    'list ( $a , list ( , $b ) ? ) = $arr ;',
    '[ list($b) ? ] = $a;',
    'list(list($b) -> x) = $a;',
    '["k" => list($b) ?] = $a;',
    'foreach ($a as list(list($b) ?)) {}',
    '[ $a , [ , $b ] ? ] = $arr ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
[[$b], [$c, [$d]]] = [[1], [2, [3]]];
list("k" => list($e)) = ["k" => [4]];
echo $b, $c, $d, $e, "\n";
--EXPECT--
"list ( $a , list ( , $b ) ? ) = $arr ;": syntax error, unexpected token "?", expecting ")" @1
"[ list($b) ? ] = $a;": syntax error, unexpected token "?", expecting "]" @1
"list(list($b) -> x) = $a;": syntax error, unexpected token "->", expecting ")" @1
"[\"k\" => list($b) ?] = $a;": syntax error, unexpected token "?", expecting "]" @1
"foreach ($a as list(list($b) ?)) {}": syntax error, unexpected token "?", expecting ")" @1
"[ $a , [ , $b ] ? ] = $arr ;": syntax error, unexpected token "]" @1
1234
