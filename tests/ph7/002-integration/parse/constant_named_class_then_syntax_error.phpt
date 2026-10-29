--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class constant named class loses to a syntax error in its declaration
--FILE--
<?php
foreach ([
    'class A { const int class X = = 1 ; }',
    'class A { const class = 1 2 ; }',
    'class A { const class = 1, B ; }',
    'class A { const class = 1 ; } $x = ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"class A { const int class X = = 1 ; }": syntax error, unexpected identifier "X", expecting "=" @1
"class A { const class = 1 2 ; }": syntax error, unexpected integer "2", expecting "," or ";" @1
"class A { const class = 1, B ; }": syntax error, unexpected token ";", expecting "=" @1
"class A { const class = 1 ; } $x = ;": syntax error, unexpected token ";" @1
