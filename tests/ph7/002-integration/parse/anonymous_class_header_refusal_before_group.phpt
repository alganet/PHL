--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An anonymous class header's refused token is named before a group after it
--FILE--
<?php
foreach ([
    'new class 1 ) extends P #[A] implements Q { } ;',
    'new class $x #[A] { } ;',
    'new class extends 1 #[A] { } ;',
    'new class #[A] 1 { } ;',
    'new class extends P #[A] ;',
    'f( new class extends P #[A] );',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"new class 1 ) extends P #[A] implements Q { } ;": syntax error, unexpected integer "1", expecting "{" @1
"new class $x #[A] { } ;": syntax error, unexpected variable "$x", expecting "{" @1
"new class extends 1 #[A] { } ;": syntax error, unexpected integer "1" @1
"new class #[A] 1 { } ;": syntax error, unexpected token "#[", expecting "{" @1
"new class extends P #[A] ;": syntax error, unexpected token "#[", expecting "{" @1
"f( new class extends P #[A] );": syntax error, unexpected token "#[", expecting "{" @1
