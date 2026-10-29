--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group in a do-while's tail is named
--FILE--
<?php
foreach ([
    'do { } #[A] while ( 0 ) ;',
    'do { } while #[A] ( 0 ) ;',
    'do { } while ( 0 ) #[A] ;',
    'do echo 1; #[A] while ( 0 ) ;',
    'do { } while ( 0 ) #[A] function f() {}',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"do { } #[A] while ( 0 ) ;": syntax error, unexpected token "#[", expecting "while" @1
"do { } while #[A] ( 0 ) ;": syntax error, unexpected token "#[", expecting "(" @1
"do { } while ( 0 ) #[A] ;": syntax error, unexpected token "#[", expecting ";" @1
"do echo 1; #[A] while ( 0 ) ;": syntax error, unexpected token "#[", expecting "while" @1
"do { } while ( 0 ) #[A] function f() {}": syntax error, unexpected token "#[", expecting ";" @1
