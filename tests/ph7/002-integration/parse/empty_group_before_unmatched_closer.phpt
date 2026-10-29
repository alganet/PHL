--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `( )` holding nothing is named before a closer the scanner refuses after it
--FILE--
<?php
foreach ([
    '$x = 1 . ( ) bool ) $c . ( match ) ;',
    '$x = ( ) ) ( match ) ;',
    '$x = [ ( ) ) ;',
    'if ( ( ) ) ) {}',
    '$x = f() ) ( match ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = 1 . ( ) bool ) $c . ( match ) ;": syntax error, unexpected token ")" @1
"$x = ( ) ) ( match ) ;": syntax error, unexpected token ")" @1
"$x = [ ( ) ) ;": syntax error, unexpected token ")" @1
"if ( ( ) ) ) {}": syntax error, unexpected token ")" @1
"$x = f() ) ( match ) ;": Unmatched ')' @1
