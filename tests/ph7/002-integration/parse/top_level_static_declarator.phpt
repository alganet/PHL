--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A static declarator outside a function is `$name` or `$name = value`, as inside one
--FILE--
<?php
foreach ([
    'static $i ++;',
    'do { static $i ++ ; } while (0);',
    'if (1) { static $i + 1; }',
    'static $a, $b ++;',
    'static $i [0];',
    'static $c = 1, $d = 2; echo $c + $d, "\n";',
    'static $q; var_dump($q);',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"static $i ++;": syntax error, unexpected token "++", expecting "," or ";" @1
"do { static $i ++ ; } while (0);": syntax error, unexpected token "++", expecting "," or ";" @1
"if (1) { static $i + 1; }": syntax error, unexpected token "+", expecting "," or ";" @1
"static $a, $b ++;": syntax error, unexpected token "++", expecting "," or ";" @1
"static $i [0];": syntax error, unexpected token "[", expecting "," or ";" @1
3
NULL
