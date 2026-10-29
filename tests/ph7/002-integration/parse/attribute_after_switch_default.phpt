--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group after a switch's default is named
--FILE--
<?php
foreach ([
    'switch ( $a ) { default #[A] : }',
    'switch ( $a ) { default #[A] ; }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"switch ( $a ) { default #[A] : }": syntax error, unexpected token "#[", expecting ":" or ";" @1
"switch ( $a ) { default #[A] ; }": syntax error, unexpected token "#[", expecting ":" or ";" @1
