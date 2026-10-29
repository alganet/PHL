--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group between use and a closure's import list wants the (
--FILE--
<?php
foreach ([
    '$f = function ( $a ) use #[A] ( $b ) { } ;',
    '$f = function ( $a ) use ( $b ) #[A] { } ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$f = function ( $a ) use #[A] ( $b ) { } ;": syntax error, unexpected token "#[", expecting "(" @1
"$f = function ( $a ) use ( $b ) #[A] { } ;": syntax error, unexpected token "#[", expecting "{" @1
