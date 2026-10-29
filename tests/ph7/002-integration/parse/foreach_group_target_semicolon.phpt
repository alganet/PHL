--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `;` inside a foreach target's group stops php's parser there, before the group's want
--FILE--
<?php
foreach ([
    'foreach ( $arr as ( $a ; ) ) {}',
    'foreach ( $arr as ( ; ) ) {}',
    'foreach ( $arr as $k => ( $a ; ) ) {}',
    'foreach ( $arr as ( 1 2 ; ) ) {}',
    'foreach ( $arr as ( function () { return 1; } ) ) {}',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"foreach ( $arr as ( $a ; ) ) {}": syntax error, unexpected token ";" @1
"foreach ( $arr as ( ; ) ) {}": syntax error, unexpected token ";" @1
"foreach ( $arr as $k => ( $a ; ) ) {}": syntax error, unexpected token ";" @1
"foreach ( $arr as ( 1 2 ; ) ) {}": syntax error, unexpected integer "2" @1
"foreach ( $arr as ( function () { return 1; } ) ) {}": syntax error, unexpected token ")", expecting "->" or "?->" or "[" @1
