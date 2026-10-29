--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A nested `[...]` destructuring target is read for its elements before the source's compile refusals
--FILE--
<?php
foreach ([
    '[ $a , [ $b 3 $c ] ] = [ 1 , [ 2 , , ] ] ;',
    '[ "k" => [ $b 3 ] ] = [ , ];',
    '[ [ [ $b 3 ] ] ] = [ , ];',
    '[ [ => $b ] ] = 1;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
[ [ $b, $c ], $d ] = [ [1, 2], 3];
echo $b, $c, $d, "\n";
--EXPECT--
"[ $a , [ $b 3 $c ] ] = [ 1 , [ 2 , , ] ] ;": syntax error, unexpected integer "3", expecting "]" @1
"[ \"k\" => [ $b 3 ] ] = [ , ];": syntax error, unexpected integer "3", expecting "]" @1
"[ [ [ $b 3 ] ] ] = [ , ];": syntax error, unexpected integer "3", expecting "]" @1
"[ [ => $b ] ] = 1;": syntax error, unexpected token "=>", expecting "]" @1
123
