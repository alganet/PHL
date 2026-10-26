--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A yield from operand is read before an unmatched closer after it
--FILE--
<?php
foreach ([
    'yield from gen => ) ;',
    'yield from gen $k ) ;',
    'yield from gen = ) ;',
    'f(yield from gen $k ) );',
    'echo yield from gen => ) ;',
    'yield from gen ) ;',
    'yield $a => ) ;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
function g() { yield 0; yield from [1, 2]; }
foreach (g() as $v) echo $v;
echo "\n";
--EXPECT--
"yield from gen => ) ;": syntax error, unexpected token "=>" @1
"yield from gen $k ) ;": syntax error, unexpected variable "$k" @1
"yield from gen = ) ;": syntax error, unexpected token "=" @1
"f(yield from gen $k ) );": syntax error, unexpected variable "$k", expecting ")" @1
"echo yield from gen => ) ;": syntax error, unexpected token "=>", expecting "," or ";" @1
"yield from gen ) ;": Unmatched ')' @1
"yield $a => ) ;": Unmatched ')' @1
012
