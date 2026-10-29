--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group in a declare head or right after it is named
--FILE--
<?php
foreach ([
    'declare ( #[A] strict_types = 1 ) ;',
    'declare ( strict_types #[A] = 1 ) ;',
    'declare ( strict_types = #[A] 1 ) ;',
    'declare ( strict_types = 1 #[A] ) ;',
    'declare ( strict_types = 1 ) #[A] ;',
    'declare ( ticks = 1 , #[A] x = 2 ) ;',
    'declare ( ticks = 1 ) #[A] { }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"declare ( #[A] strict_types = 1 ) ;": syntax error, unexpected token "#[", expecting identifier @1
"declare ( strict_types #[A] = 1 ) ;": syntax error, unexpected token "#[", expecting "=" @1
"declare ( strict_types = #[A] 1 ) ;": syntax error, unexpected integer "1", expecting "function" or "fn" or "static" or "#[" @1
"declare ( strict_types = 1 #[A] ) ;": syntax error, unexpected token "#[", expecting "," or ")" @1
"declare ( strict_types = 1 ) #[A] ;": syntax error, unexpected token ";", expecting "function" or "fn" or "static" or "#[" @1
"declare ( ticks = 1 , #[A] x = 2 ) ;": syntax error, unexpected token "#[", expecting identifier @1
"declare ( ticks = 1 ) #[A] { }": syntax error, unexpected token "{", expecting "function" or "fn" or "static" or "#[" @1
