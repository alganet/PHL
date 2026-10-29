--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A member operator after a number in a bracket left open is named wanting the closer
--FILE--
<?php
foreach ([
    '$r = & $a [ 0 -> ;',
    'f( 0 -> ;',
    '[ 0 -> ;',
    '( 0 -> ;',
    'f( 1, 0 :: ;',
    '[ 1.5 :: x ;',
    '[ 1, 0 -> b ;',
    'f( $a -> ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$r = & $a [ 0 -> ;": syntax error, unexpected token "->", expecting "]" @1
"f( 0 -> ;": syntax error, unexpected token "->", expecting ")" @1
"[ 0 -> ;": syntax error, unexpected token "->", expecting "]" @1
"( 0 -> ;": syntax error, unexpected token "->" @1
"f( 1, 0 :: ;": syntax error, unexpected token "::", expecting ")" @1
"[ 1.5 :: x ;": syntax error, unexpected token "::", expecting "]" @1
"[ 1, 0 -> b ;": syntax error, unexpected token "->", expecting "]" @1
"f( $a -> ;": syntax error, unexpected token ";", expecting identifier or variable or "{" or "$" @1
