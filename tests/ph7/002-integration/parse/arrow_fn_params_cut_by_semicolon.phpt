--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A ; inside an arrow function's parameter list is named, not the end of the file
--FILE--
<?php
foreach ([
    '$f = fn ( $x ; ) => $x;',
    '$f = fn ( ; $x ) => $x;',
    '$f = fn ( $x , ; ) => 1;',
    '$f = static fn ( int $x ; ) => 1;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$f = fn ( $x ; ) => $x;": syntax error, unexpected token ";", expecting ")" @1
"$f = fn ( ; $x ) => $x;": syntax error, unexpected token ";", expecting variable @1
"$f = fn ( $x , ; ) => 1;": syntax error, unexpected token ";", expecting variable @1
"$f = static fn ( int $x ; ) => 1;": syntax error, unexpected token ";", expecting ")" @1
