--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A group holding nothing ahead of a stray closer is named at its own `)`, a call's empty list not
--FILE--
<?php
foreach ([
    '$s = new ( ) ( ) ) ;',
    'f( ( ) ) );',
    '$x = ( ( ) ) );',
    '$x = f( ) ) ;',
    '$x = $a ( ) ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$s = new ( ) ( ) ) ;": syntax error, unexpected token ")" @1
"f( ( ) ) );": syntax error, unexpected token ")" @1
"$x = ( ( ) ) );": syntax error, unexpected token ")" @1
"$x = f( ) ) ;": Unmatched ')' @1
"$x = $a ( ) ) ;": Unmatched ')' @1
