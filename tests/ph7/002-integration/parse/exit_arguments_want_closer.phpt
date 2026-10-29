--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A stray token in exit's or die's arguments wants the )
--FILE--
<?php
foreach ([
    'exit ( 1 #[A] ) ;',
    'die ( 1 #[A] ) ;',
    'f( exit ( 1 #[A] ) );',
    'exit ( 1 ; ',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"exit ( 1 #[A] ) ;": syntax error, unexpected token "#[", expecting ")" @1
"die ( 1 #[A] ) ;": syntax error, unexpected token "#[", expecting ")" @1
"f( exit ( 1 #[A] ) );": syntax error, unexpected token "#[", expecting ")" @1
"exit ( 1 ; ": syntax error, unexpected token ";", expecting ")" @1
