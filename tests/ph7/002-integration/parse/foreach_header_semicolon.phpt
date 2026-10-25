--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A ; in a foreach header before its as is named, not the header's )
--FILE--
<?php
foreach ([
    'foreach ( $arr ; $k => $v ) {}',
    'foreach ( $arr ; ) {}',
    'foreach ( ; $arr as $v ) {}',
    'foreach ( $a + ; as $v ) {}',
    'foreach ( $a $b ; as $v ) {}',
    'foreach ([function () { foreach ([1] as $k) { echo $k; } }] as $f) { $f(); } echo "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"foreach ( $arr ; $k => $v ) {}": syntax error, unexpected token ";" @1
"foreach ( $arr ; ) {}": syntax error, unexpected token ";" @1
"foreach ( ; $arr as $v ) {}": syntax error, unexpected token ";" @1
"foreach ( $a + ; as $v ) {}": syntax error, unexpected token ";" @1
"foreach ( $a $b ; as $v ) {}": syntax error, unexpected variable "$b" @1
1
