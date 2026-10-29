--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group before a match's default arm wants a closure there
--FILE--
<?php
foreach ([
    '$x = match ( $a ) { 1 => 2 , #[A] default => 4 } ;',
    '$x = match ( $a ) { #[A] default => 4 } ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$x = match ( $a ) { 1 => 2 , #[A] default => 4 } ;": syntax error, unexpected token "default", expecting "function" or "fn" or "static" or "#[" @1
"$x = match ( $a ) { #[A] default => 4 } ;": syntax error, unexpected token "default", expecting "function" or "fn" or "static" or "#[" @1
