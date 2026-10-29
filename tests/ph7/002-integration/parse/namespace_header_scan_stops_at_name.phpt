--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The attribute scan of a namespace header stops where its name ends
--FILE--
<?php
foreach ([
    'namespace N function f ( #[A] ) { } }',
    'namespace N $x #[A];',
    'namespace N\M #[A] ;',
    'namespace A\#[B] C;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"namespace N function f ( #[A] ) { } }": syntax error, unexpected token "function", expecting "{" @1
"namespace N $x #[A];": syntax error, unexpected variable "$x", expecting "{" @1
"namespace N\\M #[A] ;": syntax error, unexpected token "#[", expecting "{" @1
"namespace A\\#[B] C;": syntax error, unexpected token "\", expecting "{" @1
