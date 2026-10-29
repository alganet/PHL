--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group where a const declaration names a constant or wants its = is named
--FILE--
<?php
foreach ([
    'const #[A] A = 1 ;',
    'const A #[A] = 1 ;',
    'const A = 1 , #[A] B = 2 ;',
    'const A = 1 , B #[A] = 2 ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"const #[A] A = 1 ;": syntax error, unexpected token "#[", expecting identifier @1
"const A #[A] = 1 ;": syntax error, unexpected token "#[", expecting "=" @1
"const A = 1 , #[A] B = 2 ;": syntax error, unexpected token "#[", expecting identifier @1
"const A = 1 , B #[A] = 2 ;": syntax error, unexpected token "#[", expecting "=" @1
