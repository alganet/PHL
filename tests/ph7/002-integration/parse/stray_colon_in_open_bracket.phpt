--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `:` no `?` opened, in a bracket left open, is named wanting the `]`
--FILE--
<?php
foreach ([
    'switch ( $x ) { case [ 1 : case 2 : echo 1 ; break ; }',
    '$x = [ 1 : 2 ;',
    '$x = [ A::B : 2 ;',
    '$x = [ $a ? 1 : 2 ;',
    '$x = [ $a ?: 2 ;',
    '$x = [function (): ?\A\B { return 1; };',
    '$x = [fn (): int => 1;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"switch ( $x ) { case [ 1 : case 2 : echo 1 ; break ; }": syntax error, unexpected token ":", expecting "]" @1
"$x = [ 1 : 2 ;": syntax error, unexpected token ":", expecting "]" @1
"$x = [ A::B : 2 ;": syntax error, unexpected token ":", expecting "]" @1
"$x = [ $a ? 1 : 2 ;": syntax error, unexpected token ";", expecting "]" @1
"$x = [ $a ?: 2 ;": syntax error, unexpected token ";", expecting "]" @1
"$x = [function (): ?\\A\\B { return 1; };": syntax error, unexpected token ";", expecting "]" @1
"$x = [fn (): int => 1;": syntax error, unexpected token ";", expecting "]" @1
