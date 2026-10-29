--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group opening yield's operand wants a closure
--FILE--
<?php
foreach ([
    'function g ( ) { yield #[A] from h ( ) ; }',
    'function g ( ) { yield from #[A] h ( ) ; }',
    'function g ( ) { yield #[A] 1 ; }',
    'function g ( ) { $x = yield #[A] $y ; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"function g ( ) { yield #[A] from h ( ) ; }": syntax error, unexpected identifier "from", expecting "function" or "fn" or "static" or "#[" @1
"function g ( ) { yield from #[A] h ( ) ; }": syntax error, unexpected identifier "h", expecting "function" or "fn" or "static" or "#[" @1
"function g ( ) { yield #[A] 1 ; }": syntax error, unexpected integer "1", expecting "function" or "fn" or "static" or "#[" @1
"function g ( ) { $x = yield #[A] $y ; }": syntax error, unexpected variable "$y", expecting "function" or "fn" or "static" or "#[" @1
