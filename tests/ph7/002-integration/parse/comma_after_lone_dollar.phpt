--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A comma right after a lone $ in a statement wants the variable's name
--FILE--
<?php
foreach ([
    '$b = $ , $c ;',
    'return $ , 1 ;',
    '$b = $$ , $c ;',
    'return 1, 2;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$b = $ , $c ;": syntax error, unexpected token ",", expecting variable or "{" or "$" @1
"return $ , 1 ;": syntax error, unexpected token ",", expecting variable or "{" or "$" @1
"$b = $$ , $c ;": syntax error, unexpected token ",", expecting variable or "{" or "$" @1
"return 1, 2;": syntax error, unexpected token ",", expecting ";" @1
