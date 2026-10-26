--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A group or a call's arguments are read before two operands side by side after them
--FILE--
<?php
foreach ([
    '$y = ( $c ? : ) ?? $e $d ;',
    '$y = $a ? $b : ( $c ? : $d ?? ) $e ) ;',
    '$y = f( 1 + ) 2;',
    '$y = f( a: 1 + ) 2;',
    '$y = f( a: 1 ) 2;',
    '$y = f( ... ) 2;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$y = ( $c ? : ) ?? $e $d ;": syntax error, unexpected token ")" @1
"$y = $a ? $b : ( $c ? : $d ?? ) $e ) ;": syntax error, unexpected token ")" @1
"$y = f( 1 + ) 2;": syntax error, unexpected token ")" @1
"$y = f( a: 1 + ) 2;": syntax error, unexpected token ")" @1
"$y = f( a: 1 ) 2;": syntax error, unexpected integer "2" @1
"$y = f( ... ) 2;": syntax error, unexpected integer "2" @1
