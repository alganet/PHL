--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An array literal is read before a comma in the subscript after it is refused
--FILE--
<?php
foreach ([
    '[ $a , [ $b , $c = ] ] [ 1 , [ 2 , 3 ] ] ;',
    '[ $c = ] [ 1 , 2 ] ;',
    '$x = [ 1 + ] [ 0 , 1 ];',
    '[ 1 , 2 ] [ 1 , 2 ] ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
echo [10, 20][1], "\n";
--EXPECT--
"[ $a , [ $b , $c = ] ] [ 1 , [ 2 , 3 ] ] ;": syntax error, unexpected token "]" @1
"[ $c = ] [ 1 , 2 ] ;": syntax error, unexpected token "]" @1
"$x = [ 1 + ] [ 0 , 1 ];": syntax error, unexpected token "]" @1
"[ 1 , 2 ] [ 1 , 2 ] ;": syntax error, unexpected token ",", expecting "]" @1
20
