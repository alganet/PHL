--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group in unset()'s list is php's parse error at its `#[`
--FILE--
<?php
foreach ([
    'unset ( #[A] $a );',
    'unset ( $b, #[A] $a );',
    'unset ( $a #[A] );',
    'unset ( $a[1] #[A] , $b );',
    'unset ( $a, #[A] );',
    'unset ( $a + 1, #[A] $b );',
    'unset ( 1, #[A] $b );',
    'unset ( $a ) #[A] ;',
    '$a = [1, 2]; unset ( $a[0], $a[1] ); echo count($a), "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"unset ( #[A] $a );": syntax error, unexpected token "#[" @1
"unset ( $b, #[A] $a );": syntax error, unexpected token "#[", expecting ")" @1
"unset ( $a #[A] );": syntax error, unexpected token "#[", expecting "->" or "?->" or "[" @1
"unset ( $a[1] #[A] , $b );": syntax error, unexpected token "#[", expecting "->" or "?->" or "[" @1
"unset ( $a, #[A] );": syntax error, unexpected token "#[", expecting ")" @1
"unset ( $a + 1, #[A] $b );": syntax error, unexpected token "+", expecting "->" or "?->" or "[" @1
"unset ( 1, #[A] $b );": syntax error, unexpected integer "1" @1
"unset ( $a ) #[A] ;": syntax error, unexpected token "#[", expecting ";" @1
0
