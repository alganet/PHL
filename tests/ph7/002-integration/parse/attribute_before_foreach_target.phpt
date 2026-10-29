--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group before a foreach target is php's parse error at its `#[`
--FILE--
<?php
foreach ([
    'foreach ( $a as #[A] $k => $v ) {}',
    'foreach ( $a as $k => #[A] $v ) {}',
    'foreach ( $a as & #[A] $v ) {}',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"foreach ( $a as #[A] $k => $v ) {}": syntax error, unexpected token "#[" @1
"foreach ( $a as $k => #[A] $v ) {}": syntax error, unexpected token "#[" @1
"foreach ( $a as & #[A] $v ) {}": syntax error, unexpected token "#[" @1
