--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A comma with nothing before it in a `for` clause is named where it stands
--FILE--
<?php
foreach ([
    'for ( $i = 0 , $j = 1 ; $i < 10 ; $i ++ , , $j -- ) { }',
    'for ($i = 0, , $j = 1; ;) {}',
    'for (,; ;) {}',
    'for (; ; ,) {}',
    'for (; ; f(1, , 2)) {}',
    'for ($i = 0, $j = 1; $i < 2; $i++, $j--) echo $i; echo "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"for ( $i = 0 , $j = 1 ; $i < 10 ; $i ++ , , $j -- ) { }": syntax error, unexpected token "," @1
"for ($i = 0, , $j = 1; ;) {}": syntax error, unexpected token "," @1
"for (,; ;) {}": syntax error, unexpected token ",", expecting ";" @1
"for (; ; ,) {}": syntax error, unexpected token ",", expecting ")" @1
"for (; ; f(1, , 2)) {}": syntax error, unexpected token ",", expecting ")" @1
01
