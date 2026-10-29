--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group where a construct's ( was wanted is named
--FILE--
<?php
foreach ([
    '$x = ( array #[A] ) $e ;',
    '$x = ( isset #[A] ) ;',
    '$x = array #[A] ;',
    '[ array #[A] ;',
    '[ isset 1 ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = ( array #[A] ) $e ;": syntax error, unexpected token "#[", expecting "(" @1
"$x = ( isset #[A] ) ;": syntax error, unexpected token "#[", expecting "(" @1
"$x = array #[A] ;": syntax error, unexpected token "#[", expecting "(" @1
"[ array #[A] ;": syntax error, unexpected token "#[", expecting "(" @1
"[ isset 1 ;": syntax error, unexpected integer "1", expecting "(" @1
