--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group where a trait use names a trait is named
--FILE--
<?php
foreach ([
    'class A { use #[A] T ; }',
    'class A { use T , #[A] U ; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"class A { use #[A] T ; }": syntax error, unexpected token "#[" @1
"class A { use T , #[A] U ; }": syntax error, unexpected token "#[" @1
