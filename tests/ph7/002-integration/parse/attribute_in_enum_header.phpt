--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group in an enum's header is named as php's enum grammar wants
--FILE--
<?php
foreach ([
    'enum #[A] E { }',
    'enum E : int #[A] implements I { }',
    'enum E : string #[A] { }',
    'enum E #[A] { }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"enum #[A] E { }": syntax error, unexpected token "#[" @1
"enum E : int #[A] implements I { }": syntax error, unexpected token "#[", expecting "{" @1
"enum E : string #[A] { }": syntax error, unexpected token "#[", expecting "{" @1
"enum E #[A] { }": syntax error, unexpected token "#[", expecting "{" @1
