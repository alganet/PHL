--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group in a control structure's unbraced body can only open a closure
--FILE--
<?php
foreach ([
    'if ( 1 ) #[A] goto a ; a:',
    'if (1) #[A] echo 1;',
    'if (1) #[A] class C {}',
    'if (1) ; else #[A] echo 1;',
    'do #[A] echo 1; while(0);',
    'if (1): #[A] echo 1; endif;',
    'if (1) { #[A] echo 1; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"if ( 1 ) #[A] goto a ; a:": syntax error, unexpected token "goto", expecting "function" or "fn" or "static" or "#[" @1
"if (1) #[A] echo 1;": syntax error, unexpected token "echo", expecting "function" or "fn" or "static" or "#[" @1
"if (1) #[A] class C {}": syntax error, unexpected token "class", expecting "function" or "fn" or "static" or "#[" @1
"if (1) ; else #[A] echo 1;": syntax error, unexpected token "echo", expecting "function" or "fn" or "static" or "#[" @1
"do #[A] echo 1; while(0);": syntax error, unexpected token "echo", expecting "function" or "fn" or "static" or "#[" @1
"if (1): #[A] echo 1; endif;": syntax error, unexpected token "echo" @1
"if (1) { #[A] echo 1; }": syntax error, unexpected token "echo" @1
