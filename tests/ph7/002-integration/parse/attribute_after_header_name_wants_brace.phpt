--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group right after a name in a class header's extends/implements list is named wanting the `{`
--FILE--
<?php
foreach ([
    'class C extends P #[A] implements Q { }',
    'class C implements Q #[A] , R { }',
    'class C implements Q, #[A] R { }',
    'interface I extends J #[A] { }',
    'new class ( 1 ) extends P #[A] implements Q { } ;',
    'new class implements Q, #[A] R { } ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"class C extends P #[A] implements Q { }": syntax error, unexpected token "#[", expecting "{" @1
"class C implements Q #[A] , R { }": syntax error, unexpected token "#[", expecting "{" @1
"class C implements Q, #[A] R { }": syntax error, unexpected token "#[" @1
"interface I extends J #[A] { }": syntax error, unexpected token "#[", expecting "{" @1
"new class ( 1 ) extends P #[A] implements Q { } ;": syntax error, unexpected token "#[", expecting "{" @1
"new class implements Q, #[A] R { } ;": syntax error, unexpected token "#[" @1
