--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group in a closure's use list is php's parse error at its `#[`
--FILE--
<?php
foreach ([
    '$f = function () use (#[A] $c) {};',
    '$f = function () use ($a, #[A] $c) {};',
    '$f = function () use (& #[A] $c) {};',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$f = function () use (#[A] $c) {};": syntax error, unexpected token "#[", expecting variable or "&" or token "&" @1
"$f = function () use ($a, #[A] $c) {};": syntax error, unexpected token "#[", expecting ")" @1
"$f = function () use (& #[A] $c) {};": syntax error, unexpected token "#[", expecting variable @1
