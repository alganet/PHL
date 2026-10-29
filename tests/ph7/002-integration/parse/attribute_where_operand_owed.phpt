--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group where a statement's operand was owed, and none came, wants a closure
--FILE--
<?php
foreach ([
    'while(1) { break #[A] ; }',
    'while(1) { continue #[A] ; }',
    'function f() { return #[A] ; }',
    'echo #[A] ;',
    'echo 1, #[A] ;',
    'print #[A] ;',
    'throw #[A] ;',
    '$x = clone #[A] ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"while(1) { break #[A] ; }": syntax error, unexpected token ";", expecting "function" or "fn" or "static" or "#[" @1
"while(1) { continue #[A] ; }": syntax error, unexpected token ";", expecting "function" or "fn" or "static" or "#[" @1
"function f() { return #[A] ; }": syntax error, unexpected token ";", expecting "function" or "fn" or "static" or "#[" @1
"echo #[A] ;": syntax error, unexpected token ";", expecting "function" or "fn" or "static" or "#[" @1
"echo 1, #[A] ;": syntax error, unexpected token ";", expecting "function" or "fn" or "static" or "#[" @1
"print #[A] ;": syntax error, unexpected token ";", expecting "function" or "fn" or "static" or "#[" @1
"throw #[A] ;": syntax error, unexpected token ";", expecting "function" or "fn" or "static" or "#[" @1
"$x = clone #[A] ;": syntax error, unexpected token ";", expecting "function" or "fn" or "static" or "#[" @1
