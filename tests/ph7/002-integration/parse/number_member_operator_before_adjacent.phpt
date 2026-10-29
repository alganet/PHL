--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A member operator after a number is named before two adjacent operands after it
--FILE--
<?php
foreach ([
    'class C { const A = 1 :: case B ; }',
    'enum E : int { case A = 1 :: case B = 2 ; }',
    '$x = 1 :: b c ;',
    'f( 1 -> b c );',
    '$x = (1) :: b c;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"class C { const A = 1 :: case B ; }": syntax error, unexpected token "::", expecting "," or ";" @1
"enum E : int { case A = 1 :: case B = 2 ; }": syntax error, unexpected token "::", expecting ";" @1
"$x = 1 :: b c ;": syntax error, unexpected token "::" @1
"f( 1 -> b c );": syntax error, unexpected token "->", expecting ")" @1
"$x = (1) :: b c;": syntax error, unexpected identifier "c" @1
