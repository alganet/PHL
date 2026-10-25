--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A member operator with no object before a comma is named itself
--FILE--
<?php
foreach ([
    'f( :: , $d);',
    'f( -> , 1);',
    'f( ?-> , 1);',
    'f(1, :: , 2);',
    'for (::, 1;;) {}',
    'f($c->, d);',
    'f(A::, 1);',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"f( :: , $d);": syntax error, unexpected token "::" @1
"f( -> , 1);": syntax error, unexpected token "->" @1
"f( ?-> , 1);": syntax error, unexpected token "?->" @1
"f(1, :: , 2);": syntax error, unexpected token "::", expecting ")" @1
"for (::, 1;;) {}": syntax error, unexpected token "::", expecting ";" @1
"f($c->, d);": syntax error, unexpected token ",", expecting identifier or variable or "{" or "$" @1
"f(A::, 1);": syntax error, unexpected token "," @1
