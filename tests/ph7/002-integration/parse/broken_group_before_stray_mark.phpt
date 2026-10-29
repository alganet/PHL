--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A group or call list broken inside is read before a stray closer or a stray `:` after it
--FILE--
<?php
foreach ([
    '$y = $a ? $b : ( $c ? ) : $d ?? $e ) ;',
    '$y = $a ? $b : ( 1 + ) : $d ;',
    '$y = ( $c ? ) ) ;',
    '$y = f( 1 + ) ) ;',
    '$y = f( 1, ) ) ;',
    '$y = $a ? $b : ( 1 ) : $d ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$y = $a ? $b : ( $c ? ) : $d ?? $e ) ;": syntax error, unexpected token ")" @1
"$y = $a ? $b : ( 1 + ) : $d ;": syntax error, unexpected token ")" @1
"$y = ( $c ? ) ) ;": syntax error, unexpected token ")" @1
"$y = f( 1 + ) ) ;": syntax error, unexpected token ")" @1
"$y = f( 1, ) ) ;": Unmatched ')' @1
"$y = $a ? $b : ( 1 ) : $d ;": syntax error, unexpected token ":" @1
