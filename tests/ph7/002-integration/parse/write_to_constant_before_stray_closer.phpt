--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An assignment to a constant is refused before a stray closer after it
--FILE--
<?php
foreach ([
    'FOO = 1 ) ;',
    'FOO = 1 ] ;',
    'FOO = 1 } ;',
    'f(FOO = 1 ) ) ;',
    '$a = 1 ) ;',
    'list ( $a ) = 1 ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"FOO = 1 ) ;": syntax error, unexpected token "=" @1
"FOO = 1 ] ;": syntax error, unexpected token "=" @1
"FOO = 1 } ;": syntax error, unexpected token "=" @1
"f(FOO = 1 ) ) ;": syntax error, unexpected token "=", expecting ")" @1
"$a = 1 ) ;": Unmatched ')' @1
"list ( $a ) = 1 ) ;": Unmatched ')' @1
