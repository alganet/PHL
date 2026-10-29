--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A `goto` the input ends after wants its label, as php says
--FILE--
<?php
foreach ([
    'goto',
    'if (1) goto',
    'function f() { goto',
    'function f() { goto }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"goto": syntax error, unexpected end of file, expecting identifier @1
"if (1) goto": syntax error, unexpected end of file, expecting identifier @1
"function f() { goto": Unclosed '{' @1
"function f() { goto }": syntax error, unexpected token "}", expecting identifier @1
