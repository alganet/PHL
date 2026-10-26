--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An assignment operator after no variable is named before its missing right side
--FILE--
<?php
foreach ([
    '1 = ;',
    'A::B = ;',
    'match ( 1 ) { default => 1 } =',
    '$a + 1 =',
    '( $a ) =',
    'new A =',
    '1 += ;',
    '$x = 1 = ;',
    'f() = ;',
    '!$a = ;',
    'A::$b = ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"1 = ;": syntax error, unexpected token "=" @1
"A::B = ;": syntax error, unexpected token "=" @1
"match ( 1 ) { default => 1 } =": syntax error, unexpected token "=" @1
"$a + 1 =": syntax error, unexpected token "=" @1
"( $a ) =": syntax error, unexpected token "=" @1
"new A =": syntax error, unexpected token "=" @1
"1 += ;": syntax error, unexpected token "+=" @1
"$x = 1 = ;": syntax error, unexpected token "=" @1
"f() = ;": syntax error, unexpected token ";" @1
"!$a = ;": syntax error, unexpected token ";" @1
"A::$b = ;": syntax error, unexpected token ";" @1
