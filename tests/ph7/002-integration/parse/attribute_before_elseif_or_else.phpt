--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group before elseif or else ends the if, and the word is named
--FILE--
<?php
foreach ([
    'if ( $a ) { } #[A] elseif ( $b ) { }',
    'if ( $a ) { } elseif ( $b ) { } #[A] else { }',
    'if ( $a ) { } #[A] else if ( $b ) { }',
    'if ( $a ) echo 1; #[A] else echo 2;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"if ( $a ) { } #[A] elseif ( $b ) { }": syntax error, unexpected token "elseif" @1
"if ( $a ) { } elseif ( $b ) { } #[A] else { }": syntax error, unexpected token "else" @1
"if ( $a ) { } #[A] else if ( $b ) { }": syntax error, unexpected token "else" @1
"if ( $a ) echo 1; #[A] else echo 2;": syntax error, unexpected token "else" @1
