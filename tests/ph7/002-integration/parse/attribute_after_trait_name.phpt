--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group after a trait use's name is named
--FILE--
<?php
foreach ([
    'class A { use T #[A] ; }',
    'class A { use T #[A] { } }',
    'class A { use T , U #[A] ; }',
    'class A { use T #[A] , U ; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"class A { use T #[A] ; }": syntax error, unexpected token "#[", expecting "," or ";" or "{" @1
"class A { use T #[A] { } }": syntax error, unexpected token "#[", expecting "," or ";" or "{" @1
"class A { use T , U #[A] ; }": syntax error, unexpected token "#[", expecting "," or ";" or "{" @1
"class A { use T #[A] , U ; }": syntax error, unexpected token "#[", expecting "," or ";" or "{" @1
