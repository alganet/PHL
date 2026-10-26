--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An array literal read before a stray closer speaks before a later bracket the comma cut short
--FILE--
<?php
foreach ([
    '[ list $b ] ] = [ 1 , 2 ] ;',
    '[ $a , list $b , $c ] ] = [ 1 , [ 2 , 3 ] ] ;',
    '$x = [fn() => a $n] ] + [1, 2];',
    '[ 1 ] ] = [ 1 , 2 ] ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"[ list $b ] ] = [ 1 , 2 ] ;": syntax error, unexpected variable "$b", expecting "(" @1
"[ $a , list $b , $c ] ] = [ 1 , [ 2 , 3 ] ] ;": syntax error, unexpected variable "$b", expecting "(" @1
"$x = [fn() => a $n] ] + [1, 2];": syntax error, unexpected variable "$n", expecting "]" @1
"[ 1 ] ] = [ 1 , 2 ] ;": Unmatched ']' @1
