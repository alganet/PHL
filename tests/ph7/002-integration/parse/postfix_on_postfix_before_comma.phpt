--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A second postfix increment before a comma is named itself, not the comma
--FILE--
<?php
foreach ([
    'for (;; $i++ ++, $j--) {}',
    'f($i++ ++, 1);',
    'f($i-- --, 1);',
    'f($i++ --, 1);',
    '[$i++ ++, 1];',
    'for ($i++ ++, 1;;) {}',
    'f(++, 1);',
    '$i = 1; $j = 1; for (; $i < 3; $i++, $j--) {} echo $i, $j, "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"for (;; $i++ ++, $j--) {}": syntax error, unexpected token "++", expecting ")" @1
"f($i++ ++, 1);": syntax error, unexpected token "++", expecting ")" @1
"f($i-- --, 1);": syntax error, unexpected token "--", expecting ")" @1
"f($i++ --, 1);": syntax error, unexpected token "--", expecting ")" @1
"[$i++ ++, 1];": syntax error, unexpected token "++", expecting "]" @1
"for ($i++ ++, 1;;) {}": syntax error, unexpected token "++", expecting ";" @1
"f(++, 1);": syntax error, unexpected token "," @1
3-1
