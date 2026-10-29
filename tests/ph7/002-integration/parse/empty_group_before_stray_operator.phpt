--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `( )` holding nothing is named before a binary operator with no left operand after it
--FILE--
<?php
foreach ([
    '$x = ( int ) $a . ( string ) $b . ( ( ) $c . . ( float ) $d . bool array ) $e . ( object ) $f ;',
    '$x = ( ) . . 1;',
    '$x = f() . . 1;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = ( int ) $a . ( string ) $b . ( ( ) $c . . ( float ) $d . bool array ) $e . ( object ) $f ;": syntax error, unexpected token ")" @1
"$x = ( ) . . 1;": syntax error, unexpected token ")" @1
"$x = f() . . 1;": syntax error, unexpected token "." @1
