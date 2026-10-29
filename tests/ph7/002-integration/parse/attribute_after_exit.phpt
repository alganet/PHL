--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group after `exit` is php's parse error at its `#[`
--FILE--
<?php
foreach ([
    'exit #[A] ;',
    'die #[A] ;',
    'exit ( #[A] ) ;',
    'f( exit #[A] );',
    '[ exit #[A] ];',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"exit #[A] ;": syntax error, unexpected token "#[" @1
"die #[A] ;": syntax error, unexpected token "#[" @1
"exit ( #[A] ) ;": syntax error, unexpected token ")", expecting "function" or "fn" or "static" or "#[" @1
"f( exit #[A] );": syntax error, unexpected token "#[", expecting ")" @1
"[ exit #[A] ];": syntax error, unexpected token "#[", expecting "]" @1
