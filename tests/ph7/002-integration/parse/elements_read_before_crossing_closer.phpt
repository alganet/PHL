--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A call's or a literal's elements are read before a closer that crosses it
--FILE--
<?php
foreach ([
    'printf ( "%d" , ... , 1 ] ) ;',
    'f( $a $b ] );',
    '$a = [ 1 2 ) ;',
    'f( 1 ] );',
    '$f = strlen(...); echo $f("ab"), "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"printf ( \"%d\" , ... , 1 ] ) ;": syntax error, unexpected token "," @1
"f( $a $b ] );": syntax error, unexpected variable "$b", expecting ")" @1
"$a = [ 1 2 ) ;": syntax error, unexpected integer "2", expecting "]" @1
"f( 1 ] );": Unclosed '(' does not match ']' @1
2
