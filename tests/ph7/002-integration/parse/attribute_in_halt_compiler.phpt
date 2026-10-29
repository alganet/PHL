--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group in __halt_compiler's ( ) ; is named
--FILE--
<?php
foreach ([
    '__halt_compiler #[A] ( ) ;',
    '__halt_compiler ( #[A] ) ;',
    '__halt_compiler ( ) #[A] ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"__halt_compiler #[A] ( ) ;": syntax error, unexpected token "#[", expecting "(" @1
"__halt_compiler ( #[A] ) ;": syntax error, unexpected token "#[", expecting ")" @1
"__halt_compiler ( ) #[A] ;": syntax error, unexpected token "#[", expecting ";" @1
