--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group in a global list is named
--FILE--
<?php
foreach ([
    'function f() { global #[A] $g ; }',
    'function f() { global $g #[A] ; }',
    'function f() { global $g , #[A] $h ; }',
    'function f() { global $g #[A] , $h ; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"function f() { global #[A] $g ; }": syntax error, unexpected token "#[", expecting variable or "$" @1
"function f() { global $g #[A] ; }": syntax error, unexpected token "#[", expecting "," or ";" @1
"function f() { global $g , #[A] $h ; }": syntax error, unexpected token "#[", expecting variable or "$" @1
"function f() { global $g #[A] , $h ; }": syntax error, unexpected token "#[", expecting "," or ";" @1
