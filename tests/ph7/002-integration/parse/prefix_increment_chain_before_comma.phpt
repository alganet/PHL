--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A ++ after a prefix -- before a comma is named itself
--FILE--
<?php
foreach ([
    'f(-- ++, 1);',
    'f(++ --, 1);',
    'for (;; -- ++, 1) {}',
    'f(++, 1);',
    'f($i++ ++, 1);',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"f(-- ++, 1);": syntax error, unexpected token "++" @1
"f(++ --, 1);": syntax error, unexpected token "--" @1
"for (;; -- ++, 1) {}": syntax error, unexpected token "++" @1
"f(++, 1);": syntax error, unexpected token "," @1
"f($i++ ++, 1);": syntax error, unexpected token "++", expecting ")" @1
