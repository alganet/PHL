--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group after a foreach target is named wanting what goes on with it
--FILE--
<?php
foreach ([
    'foreach ( $a as $k #[A] => $v ) { }',
    'foreach ( $a as $v #[A] ) { }',
    'foreach ( $a as $v [ 0 ] #[A] ) { }',
    'foreach ( $a as [ $v ] #[A] ) { }',
    'foreach ( $a as list( $v ) #[A] ) { }',
    'foreach ( $a as & $v #[A] ) { }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"foreach ( $a as $k #[A] => $v ) { }": syntax error, unexpected token "#[", expecting "->" or "?->" or "[" @1
"foreach ( $a as $v #[A] ) { }": syntax error, unexpected token "#[", expecting "->" or "?->" or "[" @1
"foreach ( $a as $v [ 0 ] #[A] ) { }": syntax error, unexpected token "#[", expecting "->" or "?->" or "[" @1
"foreach ( $a as [ $v ] #[A] ) { }": syntax error, unexpected token "#[", expecting "->" or "?->" or "[" @1
"foreach ( $a as list( $v ) #[A] ) { }": syntax error, unexpected token "#[", expecting "=>" or ")" @1
"foreach ( $a as & $v #[A] ) { }": syntax error, unexpected token "#[", expecting "->" or "?->" or "[" @1
