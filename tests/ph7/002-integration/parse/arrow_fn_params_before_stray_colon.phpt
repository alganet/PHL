--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An arrow function's parameters are read before a stray `:` after it
--FILE--
<?php
foreach ([
    '$g = static fn ( , int $x = 1 ) ) : array => 1 ;',
    '$g = fn ( , $x ) ) : array => 1 ;',
    '$g = fn ( $x ) ) : array => 1 ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"$g = static fn ( , int $x = 1 ) ) : array => 1 ;": syntax error, unexpected token ",", expecting variable @1
"$g = fn ( , $x ) ) : array => 1 ;": syntax error, unexpected token ",", expecting variable @1
"$g = fn ( $x ) ) : array => 1 ;": Unmatched ')' @1
