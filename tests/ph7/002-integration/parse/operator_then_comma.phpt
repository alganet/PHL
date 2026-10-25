--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A comma right after an operator still owed its operand is named
--FILE--
<?php
foreach ([
    'for ( $i = , 0 , $j = 1 ; $i < 10 ; $i ++ , $j -- ) { }',
    'for (; ; $i = , 1) {}',
    'for (!, 1; ;) {}',
    'f($a = , 1);',
    'echo 1 + , 2;',
    'for ($i = 0, $j = 1; $i < 2; $i++, $j--) echo $i; for ($k = 0; $k < 2; ++$k, $m = 1) echo $k; echo "\n";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
--EXPECT--
"for ( $i = , 0 , $j = 1 ; $i < 10 ; $i ++ , $j -- ) { }": syntax error, unexpected token "," @1
"for (; ; $i = , 1) {}": syntax error, unexpected token "," @1
"for (!, 1; ;) {}": syntax error, unexpected token "," @1
"f($a = , 1);": syntax error, unexpected token "," @1
"echo 1 + , 2;": syntax error, unexpected token "," @1
0101
