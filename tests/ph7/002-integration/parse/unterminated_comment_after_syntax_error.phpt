--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An unterminated block comment loses to a syntax error before it
--FILE--
<?php
foreach ([
    '$a = + ; /* abc',
    'f( 1 ; /* abc',
    'f( 1 /* abc',
    'echo 1; /* abc',
    'class C { function f() { /* abc',
    'const A = 1; const A = 2; /* abc',
    'if (1): ?>x<?php $a = + ; /* abc',
    'if (1): ?>x<?php /* abc',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$a = + ; \/* abc": syntax error, unexpected token ";" @1
"f( 1 ; \/* abc": syntax error, unexpected token ";", expecting ")" @1
"f( 1 \/* abc": Unterminated comment starting line 1 @1
"echo 1; \/* abc": Unterminated comment starting line 1 @1
"class C { function f() { \/* abc": Unterminated comment starting line 1 @1
"const A = 1; const A = 2; \/* abc": Unterminated comment starting line 1 @1
"if (1): ?>x<?php $a = + ; \/* abc": syntax error, unexpected token ";" @1
"if (1): ?>x<?php \/* abc": Unterminated comment starting line 1 @1
