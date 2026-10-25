--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A comma or stray colon in a grouping paren the statement never closes is named before the end
--FILE--
<?php
foreach ([
    '($i = 0, $j = 1;',
    '$x = ($a, $b;',
    'f(($a, $b);',
    '($a : 1;',
    'f((a: 1);',
    '(f(1, 2), 3;',
    '[($a, 1];',
    '(1 2, 3;',
    'f(($a ?: 1, 2);',
    'f(($a ? 1 : 2), 3;',
    'echo (1 + 2;',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"($i = 0, $j = 1;": syntax error, unexpected token "," @1
"$x = ($a, $b;": syntax error, unexpected token "," @1
"f(($a, $b);": syntax error, unexpected token "," @1
"($a : 1;": syntax error, unexpected token ":" @1
"f((a: 1);": syntax error, unexpected token ":" @1
"(f(1, 2), 3;": syntax error, unexpected token "," @1
"[($a, 1];": syntax error, unexpected token "," @1
"(1 2, 3;": syntax error, unexpected integer "2" @1
"f(($a ?: 1, 2);": syntax error, unexpected token "," @1
"f(($a ? 1 : 2), 3;": syntax error, unexpected token ";", expecting ")" @1
"echo (1 + 2;": syntax error, unexpected token ";" @1
