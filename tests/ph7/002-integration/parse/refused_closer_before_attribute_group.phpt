--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closer the scanner refused before an attribute group is the error
--FILE--
<?php
foreach ([
    '$b = $c } 0 ] #[A] ;',
    '$b = $c ) #[A] ;',
    'f( 1 ] #[A] );',
    '$b = $c #[A] } ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$b = $c } 0 ] #[A] ;": Unmatched '}' @1
"$b = $c ) #[A] ;": Unmatched ')' @1
"f( 1 ] #[A] );": Unclosed '(' does not match ']' @1
"$b = $c #[A] } ;": syntax error, unexpected token "#[" @1
