--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An attribute group after a goto's label is php's parse error, wanting the `;`
--FILE--
<?php
foreach ([
    'a : $i ++ ; if ( $i < 3 ) goto a #[A] ;',
    'goto a #[A] ; a:',
    'goto a ; a: echo "ok\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"a : $i ++ ; if ( $i < 3 ) goto a #[A] ;": syntax error, unexpected token "#[", expecting ";" @1
"goto a #[A] ; a:": syntax error, unexpected token "#[", expecting ";" @1
ok
