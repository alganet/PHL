--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A ternary with no `:` names the token past its then expression, a call's `)` included
--FILE--
<?php
foreach ([
    '$y = $a ? $b ( $c ) ;',
    '$y = $a ? f ( 1 ) ;',
    '$y = $a ? $o->m(1, 2) ;',
    '$y = $a ? $b[0] ;',
    'f($a ? g(1));',
    '$y = $a ? $b ( $c ? : $d ?? $e ) ;',
    '$a = 1; $f = "strlen"; echo $a ? $f("xy") : 0, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$y = $a ? $b ( $c ) ;": syntax error, unexpected token ";" @1
"$y = $a ? f ( 1 ) ;": syntax error, unexpected token ";" @1
"$y = $a ? $o->m(1, 2) ;": syntax error, unexpected token ";" @1
"$y = $a ? $b[0] ;": syntax error, unexpected token ";" @1
"f($a ? g(1));": syntax error, unexpected token ")" @1
"$y = $a ? $b ( $c ? : $d ?? $e ) ;": syntax error, unexpected token ";" @1
2
