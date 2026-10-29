--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
In a bracket left open, a `:` where an element was owed, or a comma after an operator, is named first
--FILE--
<?php
foreach ([
    '$y = $a ? $b : ( $c ? [ : $d ?? $e ) ;',
    '$x = [ : 1 ) ;',
    '$x = [ 1, : 1 ;',
    '$g = [ [ $x & , 1 ] ;',
    '$g = [ $x + , 1 ;',
    '$g = [ $x ++ , 1 ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$y = $a ? $b : ( $c ? [ : $d ?? $e ) ;": syntax error, unexpected token ":", expecting "]" @1
"$x = [ : 1 ) ;": syntax error, unexpected token ":", expecting "]" @1
"$x = [ 1, : 1 ;": syntax error, unexpected token ":", expecting "]" @1
"$g = [ [ $x & , 1 ] ;": syntax error, unexpected token "," @1
"$g = [ $x + , 1 ;": syntax error, unexpected token "," @1
"$g = [ $x ++ , 1 ;": syntax error, unexpected token ";", expecting "]" @1
