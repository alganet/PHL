--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group in a static declaration is named
--FILE--
<?php
foreach ([
    'function f() { #[A] static $s = 1 ; }',
    'function f() { static #[A] $s = 1 ; }',
    'function f() { static $s #[A] = 1 ; }',
    'function f() { static $s , #[A] $t ; }',
    'function f() { static $s #[A] ; }',
    '#[A] static $s = 1 ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"function f() { #[A] static $s = 1 ; }": syntax error, unexpected variable "$s", expecting "function" or "fn" @1
"function f() { static #[A] $s = 1 ; }": syntax error, unexpected token "#[", expecting "::" @1
"function f() { static $s #[A] = 1 ; }": syntax error, unexpected token "#[", expecting "," or ";" @1
"function f() { static $s , #[A] $t ; }": syntax error, unexpected token "#[", expecting variable @1
"function f() { static $s #[A] ; }": syntax error, unexpected token "#[", expecting "," or ";" @1
"#[A] static $s = 1 ;": syntax error, unexpected variable "$s", expecting "function" or "fn" @1
