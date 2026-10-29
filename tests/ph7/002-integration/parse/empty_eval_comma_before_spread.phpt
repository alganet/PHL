--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A comma in empty() or eval() is named before a spread after it
--FILE--
<?php
foreach ([
    'empty ( "%d" , ... [ 1 ] ) ;',
    'eval ( $a , ... $b ) ;',
    'empty ( ... $b ) ;',
    'isset ( $a, ... $b ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"empty ( \"%d\" , ... [ 1 ] ) ;": syntax error, unexpected token "," @1
"eval ( $a , ... $b ) ;": syntax error, unexpected token "," @1
"empty ( ... $b ) ;": syntax error, unexpected token "..." @1
"isset ( $a, ... $b ) ;": syntax error, unexpected token "...", expecting ")" @1
