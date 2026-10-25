--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A postfix ++ on a non-variable before a for clause's comma is named itself
--FILE--
<?php
foreach ([
    'for (;; 1 ++, $j--) {}',
    'for (1 ++, 2;;) {}',
    'for (;; "a" ++, 2) {}',
    'for (;; A::K++, 1) {}',
    'for (;; ++, 2) {}',
    'for ($i = 0, $j = 0; $i < 2; ++$i, $j++) {} echo $i, $j, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"for (;; 1 ++, $j--) {}": syntax error, unexpected token "++", expecting ")" @1
"for (1 ++, 2;;) {}": syntax error, unexpected token "++", expecting ";" @1
"for (;; \"a\" ++, 2) {}": syntax error, unexpected token "++", expecting ")" @1
"for (;; A::K++, 1) {}": syntax error, unexpected token "++", expecting ")" @1
"for (;; ++, 2) {}": syntax error, unexpected token "," @1
22
